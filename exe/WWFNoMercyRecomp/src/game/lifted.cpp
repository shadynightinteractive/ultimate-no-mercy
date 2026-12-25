// lifted.cpp: game functions converted to C++. WRITTEN BY tools/lift/lift.py: change that, not this.
// Native overrides (ours): 3111 converted functions' entries run our code (src/main/native/), not the converted original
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
// has the limits. In-play twin checks (the converted and the translated function side by side in real play) have
// compared some of them (tools/lift/inplay, from the twin runs by inplay_from_twin.py): a note gives an in-play count only
// where there is one, and only while the function is converted exactly as it was when it was compared. The translated
// original stays in RecompiledFuncs until the whole program is converted.
//
// Caller twin v11 (headless lockstep, sampled: the first 300 calls, then 1 in 256): the original ran for real; the converted
// body ran on the side with each call matched in order and the callee's recorded effects replayed -- callees were not run
// against it. Compared at each call: the callee, every register of its explained read set, $sp, the stack words it reads,
// and the bytes its call tree read. Compared at the end: memory written outside the function's own frame, the result, the
// saved registers and $sp. NOT compared: its own frame; registers only in the raw read set (counted); bytes read by native
// C++ through raw pointers (arcade_bones, arcade_view, arcade_stories, main exports, the mod's native private bytes) and by
// the runtime's queue / thread code; callee reads in the 64 KB below the call's stack pointer (on the game thread this band
// holds globals); unjournaled writes on a 4 KB page that also holds a journaled write, or above the first 8 MB. Only the
// paths reached. Checks given up (caps, 50 ms, untracked writer) or yielded are not counted.
// The converted functions use N64 arithmetic: a signed add, subtract or multiply that overflows wraps. C++ only
// promises that with -fwrapv. Without it GCC changed 17 tested functions and clang 94 (the Linux check, 2026-11-13;
// tools/lift/fuzz tests them with -fwrapv -fno-strict-aliasing -ffp-contract=off, and only with those). The build
// passes those three flags for this file and says so with -DLIFT_BUILT_WITH_FWRAPV; GCC is also told here.
#ifndef LIFT_BUILT_WITH_FWRAPV
#error "lifted.cpp must be compiled with -fwrapv -fno-strict-aliasing -ffp-contract=off (and -DLIFT_BUILT_WITH_FWRAPV)"
#endif
#if defined(__GNUC__) && !defined(__clang__)
#pragma GCC optimize ("wrapv")
#endif
#include "lift_call.h"
#include <cstring>

uint8_t* lift_rdram;

extern "C" void wcw_interp_invalidate_local_matrix(uint32_t destAddr);
extern "C" void wcw_interp_process_multiply(uint32_t destAddr, uint32_t opBAddr, uint32_t srcAddr, const float* aMatrix16, const float* bMatrix16);
extern "C" void wcw_interp_forward_local_matrix(uint32_t srcAddr, uint32_t dstAddr);

// All game functions (including all 86 original-tier hook fallbacks and all 36 six-man helpers)
// now live in clean native C++ under src/main/native/*.cpp. This translation unit provides only
// the thin extern "C" N64 ABI entrypoints that dispatch into native:: / game::.

#include "lifted_overrides.h"   // (native overrides: tools/lift/native_overrides.json)

// The way in from code that's still translated: from the N64's registers to parameters, and the result back.

extern "C" void func_80000590(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::sh_add_scheduler_client(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5));   // (native override: the original is game::orig::add_scheduler_client)
}

extern "C" void func_800005BC(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::wrs_remove_scheduler_client(lift_arg<s32>(ctx->r4));   // (native override: the original is game::orig::remove_scheduler_client)
}

extern "C" void func_800005E0(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::sh_send_graphics_task(lift_arg<s32>(ctx->r4));   // (native override: the original is game::orig::send_graphics_task)
}

extern "C" void func_80000614(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::util_scheduler_vi_count());   // (native override: the original is game::orig::scheduler_value_57404)
}

extern "C" void func_80000620(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::util_game_scheduler());   // (native override: the original is game::orig::game_scheduler)
}

extern "C" void func_8000062C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::sls_read_from_rom(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<s32>(ctx->r6));   // (native override: the original is game::orig::read_from_rom)
}

extern "C" void func_8000071C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::util_set_rom_read_piece_size(lift_arg<s32>(ctx->r4));   // (native override: the original is game::orig::set_rom_read_piece_size)
}

extern "C" void func_800007AC(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::ovl_call_overlay_entry(lift_arg<s32>(ctx->r4), lift_arg<M2C_UNK>(ctx->r5), lift_arg<M2C_UNK>(ctx->r6), lift_arg<M2C_UNK>(ctx->r7));   // (native override: the original is game::orig::call_overlay_entry)
}

extern "C" void func_800007D4(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<P<M2C_UNK>>(native::mem_heap_alloc(lift_arg<s32>(ctx->r4)));   // (native override: the original is game::orig::heap_alloc)
}

extern "C" void func_8000093C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::mem_heap_free(lift_arg<P<void>>(ctx->r4)));   // (native override: the original is game::orig::heap_free)
}

extern "C" void func_80000A90(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::ssd_create_scheduler(lift_arg<P<void>>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<s32>(ctx->r7), lift_arg<u8>((u32)*P<u32>((u32)ctx->r29 + 16)));   // (native override: the original is game::orig::create_scheduler)
}

extern "C" void func_80000D38(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::eng_scheduler_add_client(lift_arg<P<void>>(ctx->r4), lift_arg<P<void>>(ctx->r5), lift_arg<s32>(ctx->r6));   // (native override: the original is game::orig::scheduler_add_client)
}

extern "C" void func_80000DB0(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::qcs_scheduler_remove_client(lift_arg<P<void>>(ctx->r4), lift_arg<s32>(ctx->r5));   // (native override: the original is game::orig::scheduler_remove_client)
}

extern "C" void func_80000E30(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::aud_scheduler_audio_queue());   // (native override: the original is game::orig::scheduler_audio_queue)
}

extern "C" void func_80000E3C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::gam_scheduler_event_thread(lift_arg<P<void>>(ctx->r4));   // (native override: the original is game::orig::scheduler_event_thread)
}

extern "C" void func_80000F8C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::util_scheduler_graphics_queue());   // (native override: the original is game::orig::scheduler_graphics_queue)
}

extern "C" void func_80000F98(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::glc_scheduler_audio_thread();   // (native override: the original is game::orig::scheduler_audio_thread)
}

extern "C" void func_800010F4(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::gea_scheduler_graphics_thread(ctx);   // (native override: the original is game::orig::scheduler_graphics_thread)
}

extern "C" void func_80001340(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::ama_start_graphics();   // (native override: the original is game::orig::start_graphics)
}

extern "C" void func_800015A4(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::cam_set_persp_norm(lift_arg<P<void>>(ctx->r4), lift_arg<s32>(ctx->r5));   // (native override: the original is game::orig::set_camera_persp_norm)
}

extern "C" void func_800015AC(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::cam_empty_800015AC();   // (native override: the original is game::orig::empty_800015AC)
}

extern "C" void func_800015B4(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::eng_init_bone(lift_arg<P<void>>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<s32>(ctx->r6), lift_arg<s32>(ctx->r7), lift_arg<s32>((u32)*P<u32>((u32)ctx->r29 + 16)));   // (native override: the original is game::orig::init_bone)
}

extern "C" void func_8000161C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::qcs_add_to_draw_list_once(lift_arg<P<void>>(ctx->r4));   // (native override: the original is game::orig::add_to_draw_list_once)
}

extern "C" void func_80001684(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::eng_give_bone_draw_object(lift_arg<P<void>>(ctx->r4), lift_arg<s32>(ctx->r5));   // (native override: the original is game::orig::give_bone_draw_object)
}

extern "C" void func_800016E4(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<P<void>>(native::eng_new_vertex_group_record(lift_arg<P<void>>(ctx->r4)));   // (native override: the original is game::orig::new_vertex_group_record)
}

extern "C" void func_80001738(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::core_add_bone_draw_object(lift_arg<P<void>>(ctx->r4));   // (native override: the original is game::orig::add_bone_draw_object)
}

extern "C" void func_8000176C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = (gpr)(int64_t)(s32)native::eng_new_scene_record();   // (native override: the original is game::orig::new_scene_record)
}

extern "C" void func_800018A4(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::core_centre_bone_draw_objects(lift_arg<P<void>>(ctx->r4));   // (native override: the original is game::orig::centre_bone_draw_objects)
}

extern "C" void func_800018E0(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::ui_split_tint_value(lift_arg<P<s8>>(ctx->r4), lift_arg<P<s8>>(ctx->r5), lift_arg<s32>(ctx->r6));   // (native override: the original is game::orig::split_tint_value)
}

extern "C" void func_80001918(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::awa_set_colour_tint(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<P<void>>(ctx->r6));   // (native override: the original is game::orig::set_colour_tint)
}

extern "C" void func_80001A04(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::awa_reset_colour_tints();   // (native override: the original is game::orig::reset_colour_tints)
}

extern "C" void func_80001A78(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::ui_set_current_colour_tint(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5));   // (native override: the original is game::orig::set_current_colour_tint)
}

extern "C" void func_80001AA4(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::cam_light_bone_tree(lift_arg<s32>(ctx->r4), lift_arg<P<void>>(ctx->r5), lift_arg<s32>(ctx->r6), lift_arg<s32>(ctx->r7));   // (native override: the original is game::orig::light_bone_tree)
}

extern "C" void func_80001B10(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::caa_shade_bone_tree(lift_arg<s32>(ctx->r4));   // (native override: the original is game::orig::shade_bone_tree)
}

extern "C" void func_80001E08(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    // [port addition] what the port runs at the start of its translated func_80001E08 (before its first instruction):
    { /* [wcw fix] 60Hz: func_80001E08 is a 4x4 multiply (out = A * B). When B is the camera
         matrix (0x80062BA8), pass A (the object's camera-independent matrix) and B to RT64,
         keyed by the output address; otherwise drop any stale entry for that address. */
        uint32_t wcw_dst = (uint32_t)ctx->r6;
        if ((uint32_t)ctx->r5 == 0x80062BA8u) {
            float wcw_a[16], wcw_b[16];
            for (int wcw_i = 0; wcw_i < 16; wcw_i++) {
                uint32_t wcw_abits = (uint32_t)MEM_W(ctx->r4, wcw_i * 4);
                uint32_t wcw_bbits = (uint32_t)MEM_W(ctx->r5, wcw_i * 4);
                memcpy(&wcw_a[wcw_i], &wcw_abits, sizeof(float));
                memcpy(&wcw_b[wcw_i], &wcw_bbits, sizeof(float));
            }
            wcw_interp_process_multiply(wcw_dst, (uint32_t)ctx->r5, (uint32_t)ctx->r4, wcw_a, wcw_b);
        }
        else {
            wcw_interp_invalidate_local_matrix(wcw_dst);
        }
    }
    { /* [nomercy][rt] camera latch: a0 = V, a1 = P, a2 = product (the camera matrix when called from the camera builder) */
      extern void wcw_rt_latch_camera_multiply(uint8_t* rdram, uint32_t view_vaddr, uint32_t proj_vaddr, uint32_t dest_vaddr);
      wcw_rt_latch_camera_multiply(rdram, (uint32_t)ctx->r4, (uint32_t)ctx->r5, (uint32_t)ctx->r6); }
    game::multiply_matrices(lift_arg<P<void>>(ctx->r4), lift_arg<P<void>>(ctx->r5), lift_arg<P<void>>(ctx->r6));
}

extern "C" void func_8000214C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::brc_point_is_left_of_on_screen(lift_arg<P<void>>(ctx->r4), lift_arg<P<void>>(ctx->r5)));   // (native override: the original is game::orig::point_is_left_of_on_screen)
}

extern "C" void func_800022D8(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::pmc_compute_draw_object_depths();   // (native override: the original is game::orig::compute_draw_object_depths)
}

extern "C" void func_80002400(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::ssd_sort_draw_items(lift_arg<s32>(ctx->r4));   // (native override: the original is game::orig::sort_draw_items)
}

extern "C" void func_800025B0(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::ssd_queue_draw_objects_by_tag(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<s32>(ctx->r6));   // (native override: the original is game::orig::queue_draw_objects_by_tag)
}

extern "C" void func_80003044(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::util_clear_graphics_task();   // (native override: the original is game::orig::clear_graphics_task)
}

extern "C" void func_80003050(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::misc_hand_frame_to_graphics_thread(lift_arg<s32>(ctx->r4));   // (native override: the original is game::orig::hand_frame_to_graphics_thread)
}

extern "C" void func_80003094(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::misc_wait_for_graphics_thread_80003094();   // (native override: the original is game::orig::wait_for_graphics_thread_80003094)
}

extern "C" void func_800030D8(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::sh_call_wait_for_graphics_thread();   // (native override: the original is game::orig::call_wait_for_graphics_thread)
}

extern "C" void func_800030F4(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::misc_wait_for_graphics_thread();   // (native override: the original is game::orig::wait_for_graphics_thread)
}

extern "C" void func_80003138(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::gcf_graphics_thread_main();   // (native override: the original is game::orig::graphics_thread_main)
}

extern "C" void func_800033B8(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::eng_clear_frame_buffers();   // (native override: the original is game::orig::clear_frame_buffers)
}

extern "C" void func_80003420(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::gea_start_sound_system();   // (native override: the original is game::orig::start_sound_system)
}

extern "C" void func_80003644(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::aud_start_sound_unless_off(lift_arg<s32>(ctx->r4)));   // (native override: the original is game::orig::start_sound_unless_off)
}

extern "C" void func_8000367C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::aud_play_sound(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<s32>(ctx->r6), lift_arg<s32>(ctx->r7), lift_arg<s32>((u32)*P<u32>((u32)ctx->r29 + 16))));   // (native override: the original is game::orig::play_sound)
}

extern "C" void func_800036DC(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::aud_stop_sound_and_mute();   // (native override: the original is game::orig::stop_sound_and_mute)
}

extern "C" void func_80003714(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::sh_set_stereo(lift_arg<s32>(ctx->r4));   // (native override: the original is game::orig::set_stereo)
}

extern "C" void func_80003734(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::aud_sound_is_playing(lift_arg<s32>(ctx->r4)));   // (native override: the original is game::orig::sound_is_playing)
}

extern "C" void func_80003754(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::aud_start_music(lift_arg<s32>(ctx->r4)));   // (native override: the original is game::orig::start_music)
}

extern "C" void func_80003848(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::gta_start_music_from_bank(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<s32>(ctx->r6), lift_arg<s32>(ctx->r7), lift_arg<s32>((u32)*P<u32>((u32)ctx->r29 + 16))));   // (native override: the original is game::orig::start_music_from_bank)
}

extern "C" void func_8000390C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::aud_music_is_playing());   // (native override: the original is game::orig::music_is_playing)
}

extern "C" void func_80003944(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::eng_apply_volume_setting(lift_arg<s32>(ctx->r4));   // (native override: the original is game::orig::apply_volume_setting)
}

extern "C" void func_8000399C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::util_volume_setting());   // (native override: the original is game::orig::volume_setting)
}

extern "C" void func_800039B0(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::aud_music_level());   // (native override: the original is game::orig::music_level)
}

extern "C" void func_800039BC(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::chs_set_music_volume(lift_arg<s32>(ctx->r4));   // (native override: the original is game::orig::set_music_volume)
}

extern "C" void func_80003A38(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::eng_apply_second_volume_setting(lift_arg<s32>(ctx->r4));   // (native override: the original is game::orig::apply_second_volume_setting)
}

extern "C" void func_80003A90(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::util_second_volume_setting());   // (native override: the original is game::orig::second_volume_setting)
}

extern "C" void func_80003AB0(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::hfs_load_file_table();   // (native override: the original is game::orig::load_file_table)
}

extern "C" void func_80003D64(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::mem_unpack_lzss(lift_arg<P<s32>>(ctx->r4), lift_arg<P<u8>>(ctx->r5));   // (native override: the original is game::orig::unpack_lzss)
}

extern "C" void func_80003E90(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<u32>(native::save_flash_page_sector(lift_arg<s32>(ctx->r4)));   // (native override: the original is game::orig::flash_page_sector)
}

extern "C" void func_80003EA4(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::save_flash_sector_first_page(lift_arg<s32>(ctx->r4)));   // (native override: the original is game::orig::flash_sector_first_page)
}

extern "C" void func_80003EB0(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::save_flash_sector_distance(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5)));   // (native override: the original is game::orig::flash_sector_distance)
}

extern "C" void func_80003F18(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::save_set_flash_stop_page(lift_arg<s32>(ctx->r4));   // (native override: the original is game::orig::set_flash_stop_page)
}

extern "C" void func_80003F24(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::save_set_flash_resume_page(lift_arg<s32>(ctx->r4));   // (native override: the original is game::orig::set_flash_resume_page)
}

extern "C" void func_80003F30(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::save_set_flash_next_page(lift_arg<s32>(ctx->r4));   // (native override: the original is game::orig::set_flash_next_page)
}

extern "C" void func_80003F3C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::save_move_flash_write_to_next_sector());   // (native override: the original is game::orig::move_flash_write_to_next_sector)
}

extern "C" void func_80003F84(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::save_next_flash_write_page());   // (native override: the original is game::orig::next_flash_write_page)
}

extern "C" void func_8000401C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::mem_block_checksum(lift_arg<P<s32>>(ctx->r4)));   // (native override: the original is game::orig::block_checksum)
}

extern "C" void func_80004054(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = (gpr)(int64_t)(s32)native::brc_write_flash_page(lift_arg<s32>(ctx->r4));   // (native override: the original is game::orig::write_flash_page)
}

extern "C" void func_80004148(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::hfs_read_flash_page(lift_arg<s32>(ctx->r4)));   // (native override: the original is game::orig::read_flash_page)
}

extern "C" void func_8000423C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::ssd_map_flash_save_blocks());   // (native override: the original is game::orig::map_flash_save_blocks)
}

extern "C" void func_80004368(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::qcs_flash_header_is_valid(lift_arg<P<void>>(ctx->r4)));   // (native override: the original is game::orig::flash_header_is_valid)
}

extern "C" void func_800043D0(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::brc_find_flash_header());   // (native override: the original is game::orig::find_flash_header)
}

extern "C" void func_800044D8(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::save_erase_flash_sector(lift_arg<s32>(ctx->r4)));   // (native override: the original is game::orig::erase_flash_sector)
}

extern "C" void func_80004534(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::tfs_write_flash_header(lift_arg<s32>(ctx->r4)));   // (native override: the original is game::orig::write_flash_header)
}

extern "C" void func_8000461C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::sls_write_save_block_to_flash(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<s32>(ctx->r6)));   // (native override: the original is game::orig::write_save_block_to_flash)
}

extern "C" void func_80004714(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::sls_write_save_to_flash(lift_arg<s32>(ctx->r4)));   // (native override: the original is game::orig::write_save_to_flash)
}

extern "C" void func_80004858(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::gam_write_save_block_if_changed(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5)));   // (native override: the original is game::orig::write_save_block_if_changed)
}

extern "C" void func_800049E8(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::gea_commit_save_to_flash());   // (native override: the original is game::orig::commit_save_to_flash)
}

extern "C" void func_80004B7C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::save_read_block_from_flash(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<s32>(ctx->r6)));   // (native override: the original is game::orig::read_save_block_from_flash)
}

extern "C" void func_80004C28(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::save_open_flash(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5)));   // (native override: the original is game::orig::open_flash_save)
}

extern "C" void func_80004CCC(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::save_forget_flash_image());   // (native override: the original is game::orig::forget_flash_save_image)
}

extern "C" void func_80004CE4(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::hfs_format_flash_save());   // (native override: the original is game::orig::format_flash_save)
}

extern "C" void func_80004DD8(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::agm_load_save_from_flash());   // (native override: the original is game::orig::load_save_from_flash)
}

extern "C" void func_80004FE0(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::eng_gb_cart_is_ours());   // (native override: the original is game::orig::gb_cart_is_ours)
}

extern "C" void func_80005034(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::sls_open_transfer_pak(lift_arg<s32>(ctx->r4)));   // (native override: the original is game::orig::open_transfer_pak)
}

extern "C" void func_8000512C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::misc_close_transfer_pak();   // (native override: the original is game::orig::close_transfer_pak)
}

extern "C" void func_8000516C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::core_gb_ram_range_ok(lift_arg<u32>(ctx->r4), lift_arg<s32>(ctx->r5)));   // (native override: the original is game::orig::gb_ram_range_ok)
}

extern "C" void func_800051A8(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::core_enable_gb_cart_ram());   // (native override: the original is game::orig::enable_gb_cart_ram)
}

extern "C" void func_80005248(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = (gpr)(int64_t)(s32)native::ama_read_gb_cart_ram(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<s32>(ctx->r6), lift_arg<s32>(ctx->r7));   // (native override: the original is game::orig::read_gb_cart_ram)
}

extern "C" void func_80005390(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::ssd_write_gb_cart_ram(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<s32>(ctx->r6), lift_arg<s32>(ctx->r7)));   // (native override: the original is game::orig::write_gb_cart_ram)
}

extern "C" void func_800054C0(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::util_transfer_pak_result());   // (native override: the original is game::orig::transfer_pak_result)
}

extern "C" void func_800054CC(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<u32>(native::util_transfer_pak_status());   // (native override: the original is game::orig::transfer_pak_status)
}

extern "C" void func_800054E0(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->f0.fl = native::math_atanf(ctx->f12.fl);   // (native override: the original is game::orig::arc_tangent)
}

extern "C" void func_800055D8(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->f0.fl = native::math_atan2f(ctx->f12.fl, ctx->f14.fl);   // (native override: the original is game::orig::arc_tangent_2)
}

extern "C" void func_8000567C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->f0.fl = native::math_fabsf(ctx->f12.fl);   // (native override: the original is game::orig::float_abs)
}

extern "C" void func_800056A4(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::misc_absolute_value(lift_arg<s32>(ctx->r4)));   // (native override: the original is game::orig::absolute_value)
}

extern "C" void func_800056C0(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::ctrl_init_controllers());   // (native override: the original is game::orig::init_controllers)
}

extern "C" void func_80005818(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::ctrl_update_state(lift_arg<s32>(ctx->r4));   // (native override: the original is game::orig::update_controller_state)
}

extern "C" void func_80005BD8(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::ctrl_set_active_controllers(lift_arg<s32>(ctx->r4));   // (native override: the original is game::orig::set_active_controllers)
}

extern "C" void func_80005BE4(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::misc_take_shared_lock());   // (native override: the original is game::orig::take_shared_lock)
}

extern "C" void func_80005C28(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::sh_release_shared_lock();   // (native override: the original is game::orig::release_shared_lock)
}

extern "C" void func_80005C54(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::ctrl_init_rumble_pak(lift_arg<s32>(ctx->r4));   // (native override: the original is game::orig::init_rumble_pak)
}

extern "C" void func_80005D34(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::wr_start_rumble(lift_arg<s32>(ctx->r4));   // (native override: the original is game::orig::start_rumble)
}

extern "C" void func_80005D64(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::wr_stop_rumble(lift_arg<s32>(ctx->r4));   // (native override: the original is game::orig::stop_rumble)
}

extern "C" void func_80005DA4(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::wr_reset_all_rumble(lift_arg<s32>(ctx->r4));   // (native override: the original is game::orig::reset_all_rumble)
}

extern "C" void func_80005DE8(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = (gpr)(int64_t)(s32)native::eng_keep_pak_functions_linked();   // (native override: the original is game::orig::keep_pak_functions_linked)
}

extern "C" void func_80005EC0(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::wh_pack_moveset(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<s32>(ctx->r6), lift_arg<s32>(ctx->r7));   // (native override: the original is game::orig::pack_moveset)
}

extern "C" void func_80005F50(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::gea_write_bits_msb_first(lift_arg<s32>(ctx->r4), lift_arg<u32>(ctx->r6), lift_arg<u32>(ctx->r7), lift_arg<s32>((u32)*P<u32>((u32)ctx->r29 + 16)), lift_arg<s32>((u32)*P<u32>((u32)ctx->r29 + 20))));   // (native override: the original is game::orig::write_bits_msb_first)
}

extern "C" void func_80006154(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    const u64 bits_res = native::maf_read_bits_msb_first(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<s32>(ctx->r6));   // (native override: the original is game::orig::read_bits_msb_first)
    ctx->r2 = lift_ret<s32>(static_cast<s32>(bits_res >> 32));
    ctx->r3 = lift_ret<s32>(static_cast<s32>(static_cast<u32>(bits_res)));
}

extern "C" void func_800063BC(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::ssd_read_ability_fields(lift_arg<P<void>>(ctx->r4), lift_arg<s32>(ctx->r5));   // (native override: the original is game::orig::read_ability_fields)
}

extern "C" void func_800067CC(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::htm_pack_moveset_slots(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<P<u16>>(ctx->r6));   // (native override: the original is game::orig::pack_moveset_slots)
}

extern "C" void func_80006B40(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::cfg_pack_ability_fields(lift_arg<P<void>>(ctx->r4), lift_arg<s32>(ctx->r5));   // (native override: the original is game::orig::pack_ability_fields)
}

extern "C" void func_800078B8(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::gce_unpack_abilities(lift_arg<s32>(ctx->r4), lift_arg<P<u16>>(ctx->r5));   // (native override: the original is game::orig::unpack_abilities)
}

extern "C" void func_80007E40(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::gta_character_index(lift_arg<s32>(ctx->r4)));   // (native override: the original is game::orig::character_index)
}

extern "C" void func_80007E7C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<P<u8>>(native::brc_to_wide_characters(lift_arg<P<u8>>(ctx->r4), lift_arg<P<u8>>(ctx->r5), lift_arg<s32>(ctx->r6)));   // (native override: the original is game::orig::to_wide_characters)
}

extern "C" void func_80007F34(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::gta_character_size(lift_arg<P<u8>>(ctx->r4)));   // (native override: the original is game::orig::character_size)
}

extern "C" void func_80007F80(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::util_hex_digit_address(lift_arg<s32>(ctx->r4)));   // (native override: the original is game::orig::hex_digit_address)
}

extern "C" void func_80007F94(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<P<u8>>(native::str_copy(lift_arg<P<u8>>(ctx->r4), lift_arg<P<u8>>(ctx->r5)));   // (native override: the original is game::orig::copy_string)
}

extern "C" void func_80007FB8(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<P<u8>>(native::str_append(lift_arg<P<u8>>(ctx->r4), lift_arg<s32>(ctx->r5)));   // (native override: the original is game::orig::append_string)
}

extern "C" void func_80007FF8(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<P<u8>>(native::chs_skip_text_line(lift_arg<P<u8>>(ctx->r4)));   // (native override: the original is game::orig::skip_text_line)
}

extern "C" void func_8000805C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::chs_count_text_lines(lift_arg<P<u8>>(ctx->r4)));   // (native override: the original is game::orig::count_text_lines)
}

extern "C" void func_800080B8(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<P<s8>>(native::awa_write_space_escapes(lift_arg<P<s8>>(ctx->r4), lift_arg<s32>(ctx->r5)));   // (native override: the original is game::orig::write_space_escapes)
}

extern "C" void func_80008110(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<P<void>>(native::awa_find_text_record(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5)));   // (native override: the original is game::orig::find_text_record)
}

extern "C" void func_80008184(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::gta_make_text_texture(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5)));   // (native override: the original is game::orig::make_text_texture)
}

extern "C" void func_80008214(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::ui_release_text_record(lift_arg<P<void>>(ctx->r4));   // (native override: the original is game::orig::release_text_record)
}

extern "C" void func_80008228(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::sls_wide_character_index(lift_arg<P<void>>(ctx->r4)));   // (native override: the original is game::orig::wide_character_index)
}

extern "C" void func_80008274(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::menu_wide_character_entry(lift_arg<s32>(ctx->r4)));   // (native override: the original is game::orig::wide_character_entry)
}

extern "C" void func_800082A8(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::qcs_pack_bits(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<s32>(ctx->r6), lift_arg<P<s32>>(ctx->r7));   // (native override: the original is game::orig::pack_bits)
}

extern "C" void func_80008350(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::gta_unpack_bits(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<P<s32>>(ctx->r6)));   // (native override: the original is game::orig::unpack_bits)
}

extern "C" void func_800083BC(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::tfs_pack_text_7bit(lift_arg<s32>(ctx->r4), lift_arg<P<u8>>(ctx->r5), lift_arg<s32>(ctx->r6));   // (native override: the original is game::orig::pack_text_7bit)
}

extern "C" void func_80008468(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::chs_unpack_text_7bit(lift_arg<P<s8>>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<s32>(ctx->r6));   // (native override: the original is game::orig::unpack_text_7bit)
}

extern "C" void func_800084E0(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::awa_font_glyph(lift_arg<P<u8>>(ctx->r4), lift_arg<s32>(ctx->r5)));   // (native override: the original is game::orig::font_glyph)
}

extern "C" void func_80008594(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::agm_character_pixel_width(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5)));   // (native override: the original is game::orig::character_pixel_width)
}

extern "C" void func_80008630(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::core_digit_value(lift_arg<s32>(ctx->r4)));   // (native override: the original is game::orig::digit_value)
}

extern "C" void func_80008694(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::awa_hash_text_request(lift_arg<P<void>>(ctx->r4));   // (native override: the original is game::orig::hash_text_request)
}

extern "C" void func_80008720(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::sls_escape_name_superstar(lift_arg<P<void>>(ctx->r4)));   // (native override: the original is game::orig::escape_name_superstar)
}

extern "C" void func_80008824(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::sls_escape_name_costume(lift_arg<P<void>>(ctx->r4)));   // (native override: the original is game::orig::escape_name_costume)
}

extern "C" void func_800088D4(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::chs_escape_name_width(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5)));   // (native override: the original is game::orig::escape_name_width)
}

extern "C" void func_80008968(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::brc_draw_escape_name_into_texture(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<s32>(ctx->r6), lift_arg<s32>(ctx->r7), lift_arg<s32>((u32)*P<u32>((u32)ctx->r29 + 16)), lift_arg<s32>((u32)*P<u32>((u32)ctx->r29 + 20))));   // (native override: the original is game::orig::draw_escape_name_into_texture)
}

extern "C" void func_80008A58(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<u32>(native::hfs_text_colour_index(lift_arg<s32>(ctx->r4)));   // (native override: the original is game::orig::text_colour_index)
}

extern "C" void func_80008AEC(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::maf_draw_glyph_into_texture(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<s32>(ctx->r6), lift_arg<s32>(ctx->r7), lift_arg<s32>((u32)*P<u32>((u32)ctx->r29 + 16)), lift_arg<s32>((u32)*P<u32>((u32)ctx->r29 + 20))));   // (native override: the original is game::orig::draw_glyph_into_texture)
}

extern "C" void func_80008D50(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::mn_entry_in_table_80063560(lift_arg<s32>(ctx->r4)));   // (native override: the original is game::orig::entry_in_table_80063560)
}

extern "C" void func_80008D6C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::agm_draw_icon_into_texture(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<s32>(ctx->r6), lift_arg<s32>(ctx->r7), lift_arg<s32>((u32)*P<u32>((u32)ctx->r29 + 16)), lift_arg<s32>((u32)*P<u32>((u32)ctx->r29 + 20))));   // (native override: the original is game::orig::draw_icon_into_texture)
}

extern "C" void func_80008E9C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::gcf_measure_text_texture(lift_arg<P<void>>(ctx->r4), lift_arg<s32>(ctx->r5));   // (native override: the original is game::orig::measure_text_texture)
}

extern "C" void func_800090CC(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::gcf_draw_text_into_texture(lift_arg<P<void>>(ctx->r4), lift_arg<s32>(ctx->r5));   // (native override: the original is game::orig::draw_text_into_texture)
}

extern "C" void func_80009444(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::sls_outline_neighbours(lift_arg<P<void>>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<s32>(ctx->r6), lift_arg<s32>(ctx->r7), lift_arg<s32>((u32)*P<u32>((u32)ctx->r29 + 16))));   // (native override: the original is game::orig::outline_neighbours)
}

extern "C" void func_80009644(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::util_no_unit_suffix());   // (native override: the original is game::orig::no_unit_suffix)
}

extern "C" void func_8000964C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::util_empty_8000964C();   // (native override: the original is game::orig::empty_8000964C)
}

extern "C" void func_80009654(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::eng_highest_digit_place(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5)));   // (native override: the original is game::orig::highest_digit_place)
}

extern "C" void func_800096D0(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<P<u8>>(native::glc_format_number(lift_arg<P<u8>>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<s32>(ctx->r6)));   // (native override: the original is game::orig::format_number)
}

extern "C" void func_80009934(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = (gpr)(int64_t)(s32)native::misc_measure_text(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<s32>(ctx->r6));   // (native override: the original is game::orig::measure_text)
}

extern "C" void func_80009958(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::gam_measure_text_lines(lift_arg<P<void>>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<s32>(ctx->r6), lift_arg<s32>(ctx->r7)));   // (native override: the original is game::orig::measure_text_lines)
}

extern "C" void func_80009B30(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::ama_slant_text_texture_lines(lift_arg<P<void>>(ctx->r4), lift_arg<s32>(ctx->r5));   // (native override: the original is game::orig::slant_text_texture_lines)
}

extern "C" void func_80009B80(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::ssd_slant_text_texture(lift_arg<P<void>>(ctx->r4));   // (native override: the original is game::orig::slant_text_texture)
}

extern "C" void func_80009C94(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::ssd_outline_text_texture_once(lift_arg<P<void>>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<u32>(ctx->r6));   // (native override: the original is game::orig::outline_text_texture_once)
}

extern "C" void func_80009DD0(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::qcs_outline_text_texture(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<s32>(ctx->r6));   // (native override: the original is game::orig::outline_text_texture)
}

extern "C" void func_80009E88(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<P<s32>>(native::glc_find_text_texture_entry(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5)));   // (native override: the original is game::orig::find_text_texture_entry)
}

extern "C" void func_80009F6C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::gam_build_text_texture(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5)));   // (native override: the original is game::orig::build_text_texture)
}

extern "C" void func_8000A1BC(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::awa_free_text_texture(lift_arg<P<void>>(ctx->r4));   // (native override: the original is game::orig::free_text_texture)
}

extern "C" void func_8000A220(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::ui_release_text_texture_entry(lift_arg<P<u32>>(ctx->r4));   // (native override: the original is game::orig::release_text_texture_entry)
}

extern "C" void func_8000A280(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::chs_free_released_text_textures();   // (native override: the original is game::orig::free_released_text_textures)
}

extern "C" void func_8000A2F8(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::ui_free_all_text_texture_pictures();   // (native override: the original is game::orig::free_all_text_texture_pictures)
}

extern "C" void func_8000A358(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::ui_free_text_texture_for(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5)));   // (native override: the original is game::orig::free_text_texture_for)
}

extern "C" void func_8000A388(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::ui_release_text_texture(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5)));   // (native override: the original is game::orig::release_text_texture)
}

extern "C" void func_8000A3B8(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::awa_load_shared_palette(lift_arg<P<P<s32>>>(ctx->r4));   // (native override: the original is game::orig::load_shared_palette)
}

extern "C" void func_8000A4DC(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::hfs_load_fonts(lift_arg<s32>(ctx->r4));   // (native override: the original is game::orig::load_fonts)
}

extern "C" void func_8000A5C4(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::ui_free_text_system();   // (native override: the original is game::orig::free_text_system)
}

extern "C" void func_8000A638(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::chs_count_text_texture_entries(lift_arg<s32>(ctx->r4)));   // (native override: the original is game::orig::count_text_texture_entries)
}

extern "C" void func_8000A690(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::sls_find_superstar_record(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5)));   // (native override: the original is game::orig::find_superstar_record)
}

extern "C" void func_8000A7D0(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::util_always_zero_8000A7D0());   // (native override: the original is game::orig::always_zero_8000A7D0)
}

extern "C" void func_8000A830(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::menu_superstar_name(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5)));   // (native override: the original is game::orig::superstar_name)
}

extern "C" void func_8000A888(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::menu_superstar_short_name(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5)));   // (native override: the original is game::orig::superstar_short_name)
}

extern "C" void func_8000A8E0(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::mn_superstar_nickname(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5)));   // (native override: the original is game::orig::superstar_nickname)
}

extern "C" void func_8000A900(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::core_superstar_packed_looks(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5)));   // (native override: the original is game::orig::superstar_packed_looks)
}

extern "C" void func_8000A958(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<u32>(native::core_superstar_height(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5)));   // (native override: the original is game::orig::superstar_height)
}

extern "C" void func_8000A9A8(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::core_size_code_scale(lift_arg<u32>(ctx->r4)));   // (native override: the original is game::orig::size_code_scale)
}

extern "C" void func_8000AA24(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<u32>(native::core_superstar_size(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5)));   // (native override: the original is game::orig::superstar_size)
}

extern "C" void func_8000AA80(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<u32>(native::eng_superstar_weight(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5)));   // (native override: the original is game::orig::superstar_weight)
}

extern "C" void func_8000ABC8(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::lkd_unpack_moveset_query(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<s32>(ctx->r6)));   // (native override: the original is game::orig::unpack_moveset_query)
}

extern "C" void func_8000AD94(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = (gpr)(int64_t)(s32)native::misc_superstar_ability(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5));   // (native override: the original is game::orig::superstar_ability)
}

extern "C" void func_8000ADC8(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::entrance_stage_taunt_query(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5)));   // (native override: the original is game::orig::superstar_move_query)
}

extern "C" void func_8000ADFC(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::mn_superstar_select_page(lift_arg<s32>(ctx->r4)));   // (native override: the original is game::orig::superstar_select_page)
}

extern "C" void func_8000AEC8(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<u32>(native::mn_select_page_superstar(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5)));   // (native override: the original is game::orig::select_page_superstar)
}

extern "C" void func_8000AEE8(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<u32>(native::mn_select_box_ordinal(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5)));   // (native override: the original is game::orig::select_box_ordinal)
}

extern "C" void func_8000AF08(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::chs_paired_ordinal_value(lift_arg<s32>(ctx->r4)));   // (native override: the original is game::orig::paired_ordinal_value)
}

extern "C" void func_8000AF68(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::wrs_caw_slot_number(lift_arg<s32>(ctx->r4)));   // (native override: the original is game::orig::caw_slot_number)
}

extern "C" void func_8000AFC4(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::mn_is_not_edit_buffer_id(lift_arg<s32>(ctx->r4)));   // (native override: the original is game::orig::is_not_edit_buffer_id)
}

extern "C" void func_8000AFD4(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::ui_copy_names_string(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5));   // (native override: the original is game::orig::copy_names_string)
}

extern "C" void func_8000B168(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::menu_load_roster_files();   // (native override: the original is game::orig::load_roster_files)
}

extern "C" void func_8000B1C4(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::menu_free_roster_files();   // (native override: the original is game::orig::free_roster_files)
}

extern "C" void func_8000B1FC(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::menu_load_names_file();   // (native override: the original is game::orig::load_names_file)
}

extern "C" void func_8000B250(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::mn_free_names_file();   // (native override: the original is game::orig::free_names_file)
}

extern "C" void func_8000B280(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::gta_set_up_roster();   // (native override: the original is game::orig::set_up_roster)
}

extern "C" void func_8000B314(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::menu_free_roster();   // (native override: the original is game::orig::free_roster)
}

extern "C" void func_8000B354(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::pmc_set_up_edit_buffers();   // (native override: the original is game::orig::set_up_edit_buffers)
}

extern "C" void func_8000B468(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::menu_free_edit_buffers();   // (native override: the original is game::orig::free_edit_buffers)
}

extern "C" void func_8000B530(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = (gpr)(int64_t)(s32)native::mn_superstar_roster_record(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5));   // (native override: the original is game::orig::superstar_roster_record)
}

extern "C" void func_8000B5E8(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = (gpr)(int64_t)(s32)native::wh_superstar_moveset(lift_arg<s32>(ctx->r4));   // (native override: the original is game::orig::superstar_moveset)
}

extern "C" void func_8000B60C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::gea_pack_looks_into_record(lift_arg<s32>(ctx->r4), lift_arg<P<void>>(ctx->r5));   // (native override: the original is game::orig::pack_looks_into_record)
}

extern "C" void func_8000B780(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::chs_names_into_record(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5));   // (native override: the original is game::orig::names_into_record)
}

extern "C" void func_8000BA58(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::gta_copy_names_to_all_costumes(lift_arg<s32>(ctx->r4));   // (native override: the original is game::orig::copy_names_to_all_costumes)
}

extern "C" void func_8000BAD8(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::gta_fill_match_record_from_superstar(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<P<void>>(ctx->r6));   // (native override: the original is game::orig::fill_match_record_from_superstar)
}

extern "C" void func_8000BBD0(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<u32>(native::misc_entrance_video(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5)));   // (native override: the original is game::orig::entrance_video)
}

extern "C" void func_8000BBF0(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::mn_entry_in_table_80069798(lift_arg<s32>(ctx->r4)));   // (native override: the original is game::orig::entry_in_table_80069798)
}

extern "C" void func_8000BC10(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::sls_acquire_shared_palette_file(lift_arg<s32>(ctx->r4)));   // (native override: the original is game::orig::acquire_shared_palette_file)
}

extern "C" void func_8000BD18(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::sls_acquire_shared_file(lift_arg<s32>(ctx->r4)));   // (native override: the original is game::orig::acquire_shared_file)
}

extern "C" void func_8000BDF0(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::brc_release_shared_file(lift_arg<s32>(ctx->r4));   // (native override: the original is game::orig::release_shared_file)
}

extern "C" void func_8000BE8C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::misc_walk_shared_files();   // (native override: the original is game::orig::walk_shared_files)
}

extern "C" void func_8000BEB0(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::agm_write_mesh_triangle_list(lift_arg<P<void>>(ctx->r4), lift_arg<s32>(ctx->r5));   // (native override: the original is game::orig::write_mesh_triangle_list)
}

extern "C" void func_8000C02C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::agm_write_pose_mesh_triangle_list(lift_arg<P<void>>(ctx->r4), lift_arg<s32>(ctx->r5));   // (native override: the original is game::orig::write_pose_mesh_triangle_list)
}

extern "C" void func_8000C1A8(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::ssd_convert_mesh_points(lift_arg<P<s16>>(ctx->r4), lift_arg<P<void>>(ctx->r5));   // (native override: the original is game::orig::convert_mesh_points)
}

extern "C" void func_8000C314(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::gta_allocate_part_buffers(lift_arg<P<void>>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<s32>(ctx->r6), lift_arg<s32>(ctx->r7));   // (native override: the original is game::orig::allocate_part_buffers)
}

extern "C" void func_8000C398(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::sls_load_mesh(lift_arg<P<void>>(ctx->r4), lift_arg<s32>(ctx->r5));   // (native override: the original is game::orig::load_mesh)
}

extern "C" void func_8000C4FC(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::mem_clear_part(lift_arg<P<void>>(ctx->r4));   // (native override: the original is game::orig::clear_part)
}

extern "C" void func_8000C548(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::misc_set_up_bone(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<s32>(ctx->r6), lift_arg<s32>(ctx->r7), lift_arg<s32>((u32)*P<u32>((u32)ctx->r29 + 16)), lift_arg<s32>((u32)*P<u32>((u32)ctx->r29 + 20)));   // (native override: the original is game::orig::set_up_bone)
}

extern "C" void func_8000C58C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::brc_set_up_bone_part(lift_arg<P<void>>(ctx->r4), lift_arg<P<void>>(ctx->r5), lift_arg<s32>(ctx->r6), lift_arg<s32>(ctx->r7), lift_arg<s32>((u32)*P<u32>((u32)ctx->r29 + 16)), lift_arg<s32>((u32)*P<u32>((u32)ctx->r29 + 20)), lift_arg<s32>((u32)*P<u32>((u32)ctx->r29 + 24)));   // (native override: the original is game::orig::set_up_bone_part)
}

extern "C" void func_8000C674(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::agm_palette_to_greyscale(lift_arg<P<u16>>(ctx->r4), lift_arg<s32>(ctx->r5));   // (native override: the original is game::orig::palette_to_greyscale)
}

extern "C" void func_8000C7EC(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::pmc_point_colours_to_greyscale(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5));   // (native override: the original is game::orig::point_colours_to_greyscale)
}

extern "C" void func_8000C8CC(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::glc_load_part_picture_files(lift_arg<P<void>>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<s32>(ctx->r6));   // (native override: the original is game::orig::load_part_picture_files)
}

extern "C" void func_8000CA18(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::misc_set_part_picture(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<s32>(ctx->r6));   // (native override: the original is game::orig::set_part_picture)
}

extern "C" void func_8000CA58(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::misc_set_part_shared_picture(lift_arg<P<void>>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<s32>(ctx->r6));   // (native override: the original is game::orig::set_part_shared_picture)
}

extern "C" void func_8000CAA8(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::eng_release_part_shared_picture(lift_arg<P<void>>(ctx->r4));   // (native override: the original is game::orig::release_part_shared_picture)
}

extern "C" void func_8000CAF8(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::htm_stamp_picture_on_part(lift_arg<P<void>>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<s32>(ctx->r6), lift_arg<s32>(ctx->r7), lift_arg<u8>((u32)*P<u32>((u32)ctx->r29 + 16)), lift_arg<s32>((u32)*P<u32>((u32)ctx->r29 + 20)), lift_arg<s8>((u32)*P<u32>((u32)ctx->r29 + 24)));   // (native override: the original is game::orig::stamp_picture_on_part)
}

extern "C" void func_8000CEEC(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::htm_paint_picture_onto_part(lift_arg<P<void>>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<s32>(ctx->r6), lift_arg<s32>(ctx->r7), lift_arg<u8>((u32)*P<u32>((u32)ctx->r29 + 16)), lift_arg<u8>((u32)*P<u32>((u32)ctx->r29 + 20)), lift_arg<u8>((u32)*P<u32>((u32)ctx->r29 + 24)));   // (native override: the original is game::orig::paint_picture_onto_part)
}

extern "C" void func_8000D230(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::sh_mirror_part_picture(lift_arg<P<void>>(ctx->r4));   // (native override: the original is game::orig::mirror_part_picture)
}

extern "C" void func_8000D24C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::misc_set_draw_object_mesh(lift_arg<P<void>>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<s32>(ctx->r6), lift_arg<s32>(ctx->r7));   // (native override: the original is game::orig::set_draw_object_mesh)
}

extern "C" void func_8000D284(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::ama_join_part_to_bones(lift_arg<P<void>>(ctx->r4), lift_arg<P<void>>(ctx->r5), lift_arg<s32>(ctx->r6), lift_arg<s32>(ctx->r7));   // (native override: the original is game::orig::join_part_to_bones)
}

extern "C" void func_8000D3F0(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::util_set_word_10(lift_arg<P<void>>(ctx->r4), lift_arg<s32>(ctx->r5));   // (native override: the original is game::orig::set_word_10)
}

extern "C" void func_8000D3F8(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::glc_free_part_meshes(lift_arg<P<void>>(ctx->r4), lift_arg<P<void>>(ctx->r5));   // (native override: the original is game::orig::free_part_meshes)
}

extern "C" void func_8000D514(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::brc_load_pose_mesh(lift_arg<P<void>>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<s32>(ctx->r6));   // (native override: the original is game::orig::load_pose_mesh)
}

extern "C" void func_8000D610(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::chs_free_mesh_holder(lift_arg<P<void>>(ctx->r4));   // (native override: the original is game::orig::free_mesh_holder)
}

extern "C" void func_8000D688(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::cfg_set_entry_picture(lift_arg<P<void>>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<s32>(ctx->r6));   // (native override: the original is game::orig::set_entry_picture)
}

extern "C" void func_8000DD30(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::chs_free_three_buffers(lift_arg<P<void>>(ctx->r4));   // (native override: the original is game::orig::free_three_buffers)
}

extern "C" void func_8000DDA4(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::tfs_allocate_triple_pool(lift_arg<P<void>>(ctx->r4));   // (native override: the original is game::orig::allocate_triple_pool)
}

extern "C" void func_8000DE40(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::tfs_free_triple_pool(lift_arg<P<void>>(ctx->r4));   // (native override: the original is game::orig::free_triple_pool)
}

extern "C" void func_8000DEC4(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::brc_draw_hand_pose(lift_arg<P<void>>(ctx->r4), lift_arg<P<void>>(ctx->r5), lift_arg<P<void>>(ctx->r6), lift_arg<P<void>>(ctx->r7));   // (native override: the original is game::orig::draw_hand_pose)
}

extern "C" void func_8000E014(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::eng_restore_hand_piece(lift_arg<P<void>>(ctx->r4), lift_arg<P<void>>(ctx->r5), lift_arg<P<void>>(ctx->r6));   // (native override: the original is game::orig::restore_hand_piece)
}

extern "C" void func_8000E098(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::cam_set_view(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<s32>(ctx->r6), lift_arg<s32>(ctx->r7), lift_arg<s32>((u32)*P<u32>((u32)ctx->r29 + 16)), lift_arg<s32>((u32)*P<u32>((u32)ctx->r29 + 20)), lift_arg<s32>((u32)*P<u32>((u32)ctx->r29 + 24)));   // (native override: the original is game::orig::set_camera_view)
}

extern "C" void func_8000E1D8(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::cam_set_view_rolled(lift_arg<s32>(ctx->r4), __builtin_bit_cast(f32, (u32)ctx->r5), __builtin_bit_cast(f32, (u32)ctx->r6), lift_arg<s32>(ctx->r7), __builtin_bit_cast(f32, (u32)*P<u32>((u32)ctx->r29 + 16)), __builtin_bit_cast(f32, (u32)*P<u32>((u32)ctx->r29 + 20)), lift_arg<s32>((u32)*P<u32>((u32)ctx->r29 + 24)), __builtin_bit_cast(f32, (u32)*P<u32>((u32)ctx->r29 + 28)), lift_arg<u16>((u32)*P<u32>((u32)ctx->r29 + 32)));   // (native override: the original is game::orig::set_camera_view_rolled)
}

extern "C" void func_8000E4BC(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::cam_set_view_rolled_plain(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<s32>(ctx->r6), lift_arg<s32>(ctx->r7), lift_arg<s32>((u32)*P<u32>((u32)ctx->r29 + 16)), lift_arg<s32>((u32)*P<u32>((u32)ctx->r29 + 20)), lift_arg<s32>((u32)*P<u32>((u32)ctx->r29 + 24)), lift_arg<s32>((u32)*P<u32>((u32)ctx->r29 + 28)));   // (native override: the original is game::orig::set_camera_view_rolled_plain)
}

extern "C" void func_8000E4F8(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::cam_set_view_rolled_flag(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<s32>(ctx->r6), lift_arg<s32>(ctx->r7), lift_arg<s32>((u32)*P<u32>((u32)ctx->r29 + 16)), lift_arg<s32>((u32)*P<u32>((u32)ctx->r29 + 20)), lift_arg<s32>((u32)*P<u32>((u32)ctx->r29 + 24)), lift_arg<s32>((u32)*P<u32>((u32)ctx->r29 + 28)), lift_arg<u16>((u32)*P<u32>((u32)ctx->r29 + 32)));   // (native override: the original is game::orig::set_camera_view_rolled_flag)
}

extern "C" void func_8000E538(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::cam_set_projection_and_view(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<s32>(ctx->r6), lift_arg<s32>(ctx->r7), lift_arg<s32>((u32)*P<u32>((u32)ctx->r29 + 16)), lift_arg<s32>((u32)*P<u32>((u32)ctx->r29 + 20)), lift_arg<s32>((u32)*P<u32>((u32)ctx->r29 + 24)), lift_arg<s32>((u32)*P<u32>((u32)ctx->r29 + 28)), lift_arg<s32>((u32)*P<u32>((u32)ctx->r29 + 32)), lift_arg<s32>((u32)*P<u32>((u32)ctx->r29 + 36)), lift_arg<s32>((u32)*P<u32>((u32)ctx->r29 + 40)), lift_arg<s32>((u32)*P<u32>((u32)ctx->r29 + 44)));   // (native override: the original is game::orig::set_camera_projection_and_view)
}

extern "C" void func_8000E670(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::cam_read_eye(lift_arg<P<f32>>(ctx->r4), lift_arg<P<f32>>(ctx->r5), lift_arg<P<f32>>(ctx->r6));   // (native override: the original is game::orig::read_camera_eye)
}

extern "C" void func_8000E698(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::cam_read_target(lift_arg<P<f32>>(ctx->r4), lift_arg<P<f32>>(ctx->r5), lift_arg<P<f32>>(ctx->r6));   // (native override: the original is game::orig::read_camera_target)
}

extern "C" void func_8000E6C0(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::cam_set_three_words(lift_arg<P<void>>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<s32>(ctx->r6), lift_arg<s32>(ctx->r7));   // (native override: the original is game::orig::set_three_words)
}

extern "C" void func_8000E6D0(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::ui_set_screen_tint(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<s32>(ctx->r6), lift_arg<s32>(ctx->r7));   // (native override: the original is game::orig::set_screen_tint)
}

extern "C" void func_8000E70C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::ui_clear_screen_tints();   // (native override: the original is game::orig::clear_screen_tints)
}

extern "C" void func_8000E768(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::sh_set_bone_byte_1a(lift_arg<P<void>>(ctx->r4), lift_arg<s32>(ctx->r5));   // (native override: the original is game::orig::set_bone_byte_1a)
}

extern "C" void func_8000E784(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<P<void>>(native::cfg_write_part_texture_commands(lift_arg<P<void>>(ctx->r4), lift_arg<s32>(ctx->r5)));   // (native override: the original is game::orig::write_part_texture_commands)
}

extern "C" void func_8000EE30(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::htm_write_part_texture_commands_prim(lift_arg<P<void>>(ctx->r4), lift_arg<s32>(ctx->r5));   // (native override: the original is game::orig::write_part_texture_commands_prim)
}

extern "C" void func_8000F278(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::hfs_write_part_palette_commands(lift_arg<P<void>>(ctx->r4));   // (native override: the original is game::orig::write_part_palette_commands)
}

extern "C" void func_8000F944(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::sls_load_picture_and_palette(lift_arg<P<void>>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<s32>(ctx->r6));   // (native override: the original is game::orig::load_picture_and_palette)
}

extern "C" void func_8000FA54(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::maf_build_picture_display_list(lift_arg<P<void>>(ctx->r4), lift_arg<P<void>>(ctx->r5), __builtin_bit_cast(f32, (u32)ctx->r6), lift_arg<s32>(ctx->r7));   // (native override: the original is game::orig::build_picture_display_list)
}

extern "C" void func_8000FE4C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::agm_set_bone_screen_fill(lift_arg<P<void>>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<s32>(ctx->r6), lift_arg<s32>(ctx->r7), lift_arg<u8>((u32)*P<u32>((u32)ctx->r29 + 16)));   // (native override: the original is game::orig::set_bone_screen_fill)
}

extern "C" void func_8000FFE4(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::menu_free_bone_mesh_and_list(lift_arg<P<void>>(ctx->r4));   // (native override: the original is game::orig::free_bone_mesh_and_list)
}

extern "C" void func_80010034(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::sls_free_part_buffers(lift_arg<P<void>>(ctx->r4));   // (native override: the original is game::orig::free_part_buffers)
}

extern "C" void func_80010120(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::eng_free_two_blocks(lift_arg<P<void>>(ctx->r4));   // (native override: the original is game::orig::free_two_blocks)
}

extern "C" void func_80010170(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::caa_mirror_picture(lift_arg<P<void>>(ctx->r4));   // (native override: the original is game::orig::mirror_picture)
}

extern "C" void func_80010314(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<P<void>>(native::gcf_load_model_parts(lift_arg<s32>(ctx->r4), lift_arg<P<s16>>(ctx->r5), lift_arg<P<u16>>(ctx->r6), lift_arg<s32>(ctx->r7)));   // (native override: the original is game::orig::load_model_parts)
}

extern "C" void func_800105B4(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::chs_free_model_parts(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<s32>(ctx->r6));   // (native override: the original is game::orig::free_model_parts)
}

extern "C" void func_8001062C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::core_attach_part_mesh_to_bone(lift_arg<P<void>>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<s32>(ctx->r6), lift_arg<s32>(ctx->r7));   // (native override: the original is game::orig::attach_part_mesh_to_bone)
}

extern "C" void func_80010688(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::gta_attach_part_mesh_from_pool(lift_arg<P<void>>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<s32>(ctx->r6), lift_arg<s32>(ctx->r7));   // (native override: the original is game::orig::attach_part_mesh_from_pool)
}

extern "C" void func_8001072C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::mn_set_screen_vertex(lift_arg<P<void>>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<s32>(ctx->r6), lift_arg<s32>(ctx->r7), lift_arg<u16>((u32)*P<u32>((u32)ctx->r29 + 16)), lift_arg<u8>((u32)*P<u32>((u32)ctx->r29 + 20)), lift_arg<u8>((u32)*P<u32>((u32)ctx->r29 + 24)), lift_arg<u8>((u32)*P<u32>((u32)ctx->r29 + 28)), lift_arg<u8>((u32)*P<u32>((u32)ctx->r29 + 32)));   // (native override: the original is game::orig::set_screen_vertex)
}

extern "C" void func_8001076C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::cam_palette_channel_to_ia16_light(lift_arg<P<u16>>(ctx->r4), lift_arg<s32>(ctx->r5));   // (native override: the original is game::orig::palette_channel_to_ia16_light)
}

extern "C" void func_80010800(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::tfs_palette_channel_to_ia16(lift_arg<P<u16>>(ctx->r4), lift_arg<s32>(ctx->r5));   // (native override: the original is game::orig::palette_channel_to_ia16)
}

extern "C" void func_8001089C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::qcs_allocate_mesh_pool(lift_arg<P<void>>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<s32>(ctx->r6));   // (native override: the original is game::orig::allocate_mesh_pool)
}

extern "C" void func_8001092C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::sh_reset_mesh_pool(lift_arg<P<void>>(ctx->r4));   // (native override: the original is game::orig::reset_mesh_pool)
}

extern "C" void func_80010938(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::eng_free_mesh_pool(lift_arg<P<void>>(ctx->r4));   // (native override: the original is game::orig::free_mesh_pool)
}

extern "C" void func_80010980(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::eng_alloc_pool_points(lift_arg<P<void>>(ctx->r4), lift_arg<s32>(ctx->r5)));   // (native override: the original is game::orig::alloc_pool_points)
}

extern "C" void func_800109E8(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::eng_alloc_pool_commands(lift_arg<P<void>>(ctx->r4), lift_arg<s32>(ctx->r5)));   // (native override: the original is game::orig::alloc_pool_commands)
}

extern "C" void func_80010A50(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::glc_load_morph_shapes(lift_arg<s32>(ctx->r4), lift_arg<P<void>>(ctx->r5), lift_arg<s32>(ctx->r6), lift_arg<s32>(ctx->r7));   // (native override: the original is game::orig::load_morph_shapes)
}

extern "C" void func_80010BD8(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::brc_free_morph_shapes();   // (native override: the original is game::orig::free_morph_shapes)
}

extern "C" void func_80010C84(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::pmc_morph_part_points(lift_arg<s32>(ctx->r4), lift_arg<P<void>>(ctx->r5), __builtin_bit_cast(f32, (u32)ctx->r6));   // (native override: the original is game::orig::morph_part_points)
}

extern "C" void func_80010D58(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = (gpr)(int64_t)(s32)native::eng_keep_gu_functions_linked();   // (native override: the original is game::orig::keep_gu_functions_linked)
}

extern "C" void func_80010E50(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::agm_make_rotation_xyz(lift_arg<P<void>>(ctx->r4), __builtin_bit_cast(f32, (u32)ctx->r5), __builtin_bit_cast(f32, (u32)ctx->r6), __builtin_bit_cast(f32, (u32)ctx->r7));   // (native override: the original is game::orig::make_rotation_xyz)
}

extern "C" void func_80010FC4(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::math_mtx_set_translation(lift_arg<P<void>>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<s32>(ctx->r6), lift_arg<s32>(ctx->r7));   // (native override: the original is game::orig::set_matrix_translation)
}

extern "C" void func_80010FD4(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::awa_make_rotation_y(lift_arg<P<void>>(ctx->r4), __builtin_bit_cast(f32, (u32)ctx->r5));   // (native override: the original is game::orig::make_rotation_y)
}

extern "C" void func_8001106C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::math_mtx_perspective_simple(lift_arg<s32>(ctx->r4), __builtin_bit_cast(f32, (u32)ctx->r5), __builtin_bit_cast(f32, (u32)ctx->r6), __builtin_bit_cast(f32, (u32)ctx->r7), __builtin_bit_cast(f32, (u32)*P<u32>((u32)ctx->r29 + 16)));   // (native override: the original is game::orig::make_perspective_matrix)
}

extern "C" void func_80011148(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::math_mtx_transform_point_rows(lift_arg<P<void>>(ctx->r4), __builtin_bit_cast(f32, (u32)ctx->r5), __builtin_bit_cast(f32, (u32)ctx->r6), __builtin_bit_cast(f32, (u32)ctx->r7), lift_arg<P<f32>>((u32)*P<u32>((u32)ctx->r29 + 16)), lift_arg<P<f32>>((u32)*P<u32>((u32)ctx->r29 + 20)), lift_arg<P<f32>>((u32)*P<u32>((u32)ctx->r29 + 24)));   // (native override: the original is game::orig::transform_point_by_rows)
}

extern "C" void func_800111F4(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::math_mtx_transform_point_xz(lift_arg<P<void>>(ctx->r4), __builtin_bit_cast(f32, (u32)ctx->r5), __builtin_bit_cast(f32, (u32)ctx->r6), __builtin_bit_cast(f32, (u32)ctx->r7), lift_arg<P<f32>>((u32)*P<u32>((u32)ctx->r29 + 16)), lift_arg<P<f32>>((u32)*P<u32>((u32)ctx->r29 + 20)));   // (native override: the original is game::orig::transform_point_xz)
}

extern "C" void func_80011270(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->f0.fl = native::math_wrap_degrees(ctx->f12.fl);   // (native override: the original is game::orig::wrap_degrees)
}

extern "C" void func_80011324(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->f0.fl = native::math_angle_from_to(ctx->f12.fl, ctx->f14.fl);   // (native override: the original is game::orig::angle_from_to)
}

extern "C" void func_80011528(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::wh_set_slot_body_class(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5));   // (native override: the original is game::orig::set_slot_body_class)
}

extern "C" void func_80011554(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::cfg_bone_mesh_bounds(lift_arg<P<void>>(ctx->r4), lift_arg<P<void>>(ctx->r5), lift_arg<P<void>>(ctx->r6), lift_arg<P<void>>(ctx->r7));   // (native override: the original is game::orig::bone_mesh_bounds)
}

extern "C" void func_8001195C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::wh_slot_animation_file(lift_arg<s32>(ctx->r4)));   // (native override: the original is game::orig::slot_animation_file)
}

extern "C" void func_80011980(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::wh_slot_animation_value_6(lift_arg<s32>(ctx->r4)));   // (native override: the original is game::orig::slot_animation_value_6)
}

extern "C" void func_800119A4(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::qcs_load_animation_file_headers();   // (native override: the original is game::orig::load_animation_file_headers)
}

extern "C" void func_80011B68(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::wrs_load_animation_records();   // (native override: the original is game::orig::load_animation_records)
}

extern "C" void func_80011BAC(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::wh_free_animation_records();   // (native override: the original is game::orig::free_animation_records)
}

extern "C" void func_80011D64(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::agm_init_animation_streams();   // (native override: the original is game::orig::init_animation_streams)
}

extern "C" void func_80011EE0(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::pmc_free_animation_streams();   // (native override: the original is game::orig::free_animation_streams)
}

extern "C" void func_80011FB8(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::phys_compute_slot_bone_bounds(lift_arg<s32>(ctx->r4));   // (native override: the original is game::orig::compute_slot_bone_bounds)
}

extern "C" void func_800120DC(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::wh_apply_slot_model_scale(lift_arg<s32>(ctx->r4));   // (native override: the original is game::orig::apply_slot_model_scale)
}

extern "C" void func_80012994(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::chs_start_animation_stream(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<s32>(ctx->r6));   // (native override: the original is game::orig::start_animation_stream)
}

extern "C" void func_80012A8C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::wrs_start_slot_animation(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5));   // (native override: the original is game::orig::start_slot_animation)
}

extern "C" void func_80012B24(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::wrs_wait_animation_stream_read(lift_arg<s32>(ctx->r4));   // (native override: the original is game::orig::wait_animation_stream_read)
}

extern "C" void func_800135D0(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<P<void>>(native::maf_decode_bone_key(lift_arg<P<void>>(ctx->r4), lift_arg<P<void>>(ctx->r5), lift_arg<P<void>>(ctx->r6)));   // (native override: the original is game::orig::decode_bone_key)
}

extern "C" void func_80013860(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::htm_run_animation_frame_events(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5));   // (native override: the original is game::orig::run_animation_frame_events)
}

extern "C" void func_80013E40(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::phys_release_slot_rope_hold(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5));   // (native override: the original is game::orig::release_slot_rope_hold)
}

extern "C" void func_80013EB0(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::phys_release_slot_rope_holds(lift_arg<s32>(ctx->r4));   // (native override: the original is game::orig::release_slot_rope_holds)
}

extern "C" void func_80013F00(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->f0.fl = native::wh_slot_model_scale(lift_arg<s32>(ctx->r4));   // (native override: the original is game::orig::slot_model_scale)
}

extern "C" void func_80013F48(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::wh_set_slot_model_size(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5));   // (native override: the original is game::orig::set_slot_model_size)
}

extern "C" void func_80013F8C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::wh_slot_superstar(lift_arg<s32>(ctx->r4)));   // (native override: the original is game::orig::slot_superstar)
}

extern "C" void func_80013FA4(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<u32>(native::wh_slot_costume(lift_arg<s32>(ctx->r4)));   // (native override: the original is game::orig::slot_costume)
}

extern "C" void func_80013FBC(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::wh_slot_body_type(lift_arg<s32>(ctx->r4)));   // (native override: the original is game::orig::slot_body_type)
}

extern "C" void func_80013FD4(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::sh_set_model_part_picture(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<s32>(ctx->r6));   // (native override: the original is game::orig::set_model_part_picture)
}

extern "C" void func_80013FFC(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::wrs_set_slot_fade(lift_arg<s32>(ctx->r4), __builtin_bit_cast(f32, (u32)ctx->r5), lift_arg<s32>(ctx->r6));   // (native override: the original is game::orig::set_slot_fade)
}

extern "C" void func_800140B4(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::maf_build_slot_model(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<s32>(ctx->r6));   // (native override: the original is game::orig::build_slot_model)
}

extern "C" void func_80014678(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::hfs_free_model_slot(lift_arg<s32>(ctx->r4));   // (native override: the original is game::orig::free_model_slot)
}

extern "C" void func_800147DC(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::phys_inside_area_bounds(ctx->f12.fl, ctx->f14.fl));   // (native override: the original is game::orig::inside_area_bounds)
}

extern "C" void func_800148F0(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::gwm_build_model_from_looks(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<s32>(ctx->r6));   // (native override: the original is game::orig::build_model_from_looks)
}

extern "C" void func_80014D7C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::wh_run_slot_load_step(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5));   // (native override: the original is game::orig::run_slot_load_step)
}

extern "C" void func_80014DC8(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::wrs_set_slot_bones_byte_1a(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5));   // (native override: the original is game::orig::set_slot_bones_byte_1a)
}

extern "C" void func_800151A0(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::brc_set_bone_drawn_by_side(lift_arg<P<void>>(ctx->r4), __builtin_bit_cast(f32, (u32)ctx->r5), __builtin_bit_cast(f32, (u32)ctx->r6), __builtin_bit_cast(f32, (u32)ctx->r7));   // (native override: the original is game::orig::set_bone_drawn_by_side)
}

extern "C" void func_80015364(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::wh_mark_slot_loaded(lift_arg<s32>(ctx->r4));   // (native override: the original is game::orig::mark_slot_loaded)
}

extern "C" void func_80015378(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::wh_clear_slot_loaded(lift_arg<s32>(ctx->r4));   // (native override: the original is game::orig::clear_slot_loaded)
}

extern "C" void func_80015388(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::brc_set_up_slot_extra_parts(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5));   // (native override: the original is game::orig::set_up_slot_extra_parts)
}

extern "C" void func_800154E0(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::wrs_free_slot_extra_parts(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5));   // (native override: the original is game::orig::free_slot_extra_parts)
}

extern "C" void func_80015540(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::lkd_place_slot_ground_parts(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5), __builtin_bit_cast(f32, (u32)ctx->r6), __builtin_bit_cast(f32, (u32)ctx->r7));   // (native override: the original is game::orig::place_slot_ground_parts)
}

extern "C" void func_800159FC(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::gta_show_model(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5)));   // (native override: the original is game::orig::show_model)
}

extern "C" void func_80015AAC(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<u32>(native::wrs_request_slot_superstar(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<s32>(ctx->r6)));   // (native override: the original is game::orig::request_slot_superstar)
}

extern "C" void func_80015B68(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::caa_update_slot_loading();   // (native override: the original is game::orig::update_slot_loading)
}

extern "C" void func_80015D2C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::ui_set_colour_mode(lift_arg<s32>(ctx->r4));   // (native override: the original is game::orig::set_colour_mode)
}

extern "C" void func_80015D54(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::core_hide_bone(lift_arg<P<void>>(ctx->r4));   // (native override: the original is game::orig::hide_bone)
}

extern "C" void func_8001692C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::maf_load_hand_meshes(lift_arg<s32>(ctx->r4));   // (native override: the original is game::orig::load_hand_meshes)
}

extern "C" void func_80016B94(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::maf_free_hand_meshes();   // (native override: the original is game::orig::free_hand_meshes)
}

extern "C" void func_80017148(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::wh_set_slot_loaded_id(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5));   // (native override: the original is game::orig::set_slot_loaded_id)
}

extern "C" void func_80017160(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::sh_set_hand_pose(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5));   // (native override: the original is game::orig::set_hand_pose)
}

extern "C" void func_80017190(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::brc_keep_hand_pictures(lift_arg<s32>(ctx->r4));   // (native override: the original is game::orig::keep_hand_pictures)
}

extern "C" void func_800172D4(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::tfs_run_model_look_event(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5));   // (native override: the original is game::orig::run_model_look_event)
}

extern "C" void func_800173B8(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::util_always_zero_800173B8());   // (native override: the original is game::orig::always_zero_800173B8)
}

extern "C" void func_800173C0(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::aud_play_menu_sound(lift_arg<s32>(ctx->r4)));   // (native override: the original is game::orig::play_menu_sound)
}

extern "C" void func_80017444(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::aud_stop_sound(lift_arg<s32>(ctx->r4));   // (native override: the original is game::orig::stop_sound)
}

extern "C" void func_8001747C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::aud_fade_out_all_sounds();   // (native override: the original is game::orig::fade_out_all_sounds)
}

extern "C" void func_8001749C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::sls_keep_ambient_sound_playing();   // (native override: the original is game::orig::keep_ambient_sound_playing)
}

extern "C" void func_80017568(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::crowd_cue(lift_arg<s32>(ctx->r4));   // (native override: the original is game::orig::play_crowd_cue)
}

extern "C" void func_800176E8(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::tfs_stop_tracked_sounds();   // (native override: the original is game::orig::stop_tracked_sounds)
}

extern "C" void func_80017780(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::gce_play_wrestler_sound(lift_arg<s32>(ctx->r4), lift_arg<u32>(ctx->r5));   // (native override: the original is game::orig::play_wrestler_sound)
}

extern "C" void func_80017C5C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::util_always_zero_80017C5C());   // (native override: the original is game::orig::always_zero_80017C5C)
}

extern "C" void func_800181F4(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::aud_music_volume_for_option());   // (native override: the original is game::orig::music_volume_for_option)
}

extern "C" void func_80018210(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::util_always_zero_80018210());   // (native override: the original is game::orig::always_zero_80018210)
}

extern "C" void func_80018218(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::util_empty_80018218();   // (native override: the original is game::orig::empty_80018218)
}

extern "C" void func_80018220(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::util_always_minus_one_80018220());   // (native override: the original is game::orig::always_minus_one_80018220)
}

extern "C" void func_80018228(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::util_empty_80018228();   // (native override: the original is game::orig::empty_80018228)
}

extern "C" void func_80018238(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::util_always_minus_one_80018238());   // (native override: the original is game::orig::always_minus_one_80018238)
}

extern "C" void func_80018240(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::util_always_zero_80018240());   // (native override: the original is game::orig::always_zero_80018240)
}

extern "C" void func_80018248(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::util_empty_80018248();   // (native override: the original is game::orig::empty_80018248)
}

extern "C" void func_80018250(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::util_always_minus_one_80018250());   // (native override: the original is game::orig::always_minus_one_80018250)
}

extern "C" void func_800182C0(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::wr_clear_rumble_queue();   // (native override: the original is game::orig::clear_rumble_queue)
}

extern "C" void func_80018338(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::glc_update_rumble(lift_arg<s32>(ctx->r4));   // (native override: the original is game::orig::update_rumble)
}

extern "C" void func_80018480(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::wr_queue_rumble(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<s32>(ctx->r6), lift_arg<s32>(ctx->r7));   // (native override: the original is game::orig::queue_rumble)
}

extern "C" void func_80018510(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::gta_decode_part_link_field(lift_arg<u32>(ctx->r4), lift_arg<s32>(ctx->r5)));   // (native override: the original is game::orig::decode_part_link_field)
}

extern "C" void func_800186D4(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::hfs_set_descriptor_head_parts(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<P<s16>>(ctx->r6), lift_arg<P<s16>>(ctx->r7));   // (native override: the original is game::orig::set_descriptor_head_parts)
}

extern "C" void func_800187B0(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::chs_set_descriptor_meshes(lift_arg<s32>(ctx->r4), lift_arg<P<s16>>(ctx->r5), lift_arg<P<s8>>(ctx->r6));   // (native override: the original is game::orig::set_descriptor_meshes)
}

extern "C" void func_80018808(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::brc_fill_part_picture_entries(lift_arg<P<void>>(ctx->r4), lift_arg<P<s16>>(ctx->r5), lift_arg<P<s16>>(ctx->r6), lift_arg<P<s8>>(ctx->r7));   // (native override: the original is game::orig::fill_part_picture_entries)
}

extern "C" void func_80018888(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::gta_set_descriptor_extra_meshes(lift_arg<s32>(ctx->r4), lift_arg<P<void>>(ctx->r5));   // (native override: the original is game::orig::set_descriptor_extra_meshes)
}

extern "C" void func_800188FC(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::tfs_set_descriptor_body_pictures(lift_arg<P<void>>(ctx->r4), lift_arg<P<void>>(ctx->r5), lift_arg<s32>(ctx->r6), lift_arg<s32>(ctx->r7));   // (native override: the original is game::orig::set_descriptor_body_pictures)
}

extern "C" void func_80019550(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::agm_set_part_colours(lift_arg<s32>(ctx->r4), lift_arg<P<void>>(ctx->r5), lift_arg<s32>(ctx->r6), lift_arg<s32>(ctx->r7));   // (native override: the original is game::orig::set_part_colours)
}

extern "C" void func_800196F0(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::gea_find_key_colours_in_palette(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<P<u16>>(ctx->r6), lift_arg<P<u16>>(ctx->r7)));   // (native override: the original is game::orig::find_key_colours_in_palette)
}

extern "C" void func_80019890(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::ama_find_key_colours_in_parts(lift_arg<P<s16>>(ctx->r5), lift_arg<P<s8>>(ctx->r6), lift_arg<P<u16>>(ctx->r7), lift_arg<u32>((u32)*P<u32>((u32)ctx->r29 + 16))));   // (native override: the original is game::orig::find_key_colours_in_parts)
}

extern "C" void func_8001A4A4(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::hfs_fill_preset_looks(lift_arg<s32>(ctx->r6), lift_arg<s32>(ctx->r7));   // (native override: the original is game::orig::fill_preset_looks)
}

extern "C" void func_8001A5C4(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::hfs_copy_slot_part_state(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5));   // (native override: the original is game::orig::copy_slot_part_state)
}

extern "C" void func_8001A6AC(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::wrs_start_slot_bleeding(lift_arg<s32>(ctx->r4));   // (native override: the original is game::orig::start_slot_bleeding)
}

extern "C" void func_8001A7B0(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::agm_set_slot_blood_level(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5));   // (native override: the original is game::orig::set_slot_blood_level)
}

extern "C" void func_8001A948(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::wh_slot_descriptor_bit_10_clear(lift_arg<s32>(ctx->r4)));   // (native override: the original is game::orig::slot_descriptor_bit_10_clear)
}

extern "C" void func_8001A97C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::wh_slot_record_flag_40(lift_arg<s32>(ctx->r4)));   // (native override: the original is game::orig::slot_record_flag_40)
}

extern "C" void func_8001A9A0(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::gea_pack_looks(lift_arg<P<void>>(ctx->r4), lift_arg<s32>(ctx->r5));   // (native override: the original is game::orig::pack_looks)
}

extern "C" void func_8001AEE0(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::eng_write_arena_render_modes(lift_arg<P<void>>(ctx->r4));   // (native override: the original is game::orig::write_arena_render_modes)
}

extern "C" void func_8001AF80(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::awa_lift_crowd_rows(lift_arg<P<void>>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<s32>(ctx->r6));   // (native override: the original is game::orig::lift_crowd_rows)
}

extern "C" void func_8001B018(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::phys_bounce_ring(lift_arg<s32>(ctx->r4));   // (native override: the original is game::orig::bounce_ring)
}

extern "C" void func_8001B080(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::util_start_arena_shake(lift_arg<s32>(ctx->r4));   // (native override: the original is game::orig::start_arena_shake)
}

extern "C" void func_8001B158(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::wr_hide_announce_table();   // (native override: the original is game::orig::hide_announce_table)
}

extern "C" void func_8001B190(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::wh_show_stage_trio(lift_arg<s32>(ctx->r4));   // (native override: the original is game::orig::show_stage_trio)
}

extern "C" void func_8001B1D8(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::wh_hide_stage_trio(lift_arg<s32>(ctx->r4));   // (native override: the original is game::orig::hide_stage_trio)
}

extern "C" void func_8001B320(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::core_update_venue();   // (native override: the original is game::orig::update_venue)
}

extern "C" void func_8001B39C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::core_free_venue();   // (native override: the original is game::orig::free_venue)
}

extern "C" void func_8001BDDC(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::lkd_update_arena();   // (native override: the original is game::orig::update_arena)
}

extern "C" void func_8001C484(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::ama_free_arena_models();   // (native override: the original is game::orig::free_arena_models)
}

extern "C" void func_8001D21C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::awa_animate_arena_screens();   // (native override: the original is game::orig::animate_arena_screens)
}

extern "C" void func_8001DA04(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::wh_draw_stage_set();   // (native override: the original is game::orig::draw_stage_set)
}

extern "C" void func_8001E3A8(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::hfs_free_announce_table_parts();   // (native override: the original is game::orig::free_announce_table_parts)
}

extern "C" void func_8001E7A4(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::scene_show_arena(lift_arg<s32>(ctx->r4));   // (native override: the original is game::orig::show_arena)
}

extern "C" void func_8001EB04(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::util_arena_shown());   // (native override: the original is game::orig::arena_shown)
}

extern "C" void func_8001EB18(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::gea_build_arena_light_flares();   // (native override: the original is game::orig::build_arena_light_flares)
}

extern "C" void func_8001ED20(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::arena_light_flares_draw();   // (native override: the original is game::orig::draw_arena_light_flares)
}

extern "C" void func_8001EF40(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::cam_free_arena_light_parts();   // (native override: the original is game::orig::free_arena_light_parts)
}

extern "C" void func_8001EFB0(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::tfs_reset_backstage_break_pieces();   // (native override: the original is game::orig::reset_backstage_break_pieces)
}

extern "C" void func_8001F1C4(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::wh_start_backstage_break(lift_arg<s32>(ctx->r4));   // (native override: the original is game::orig::start_backstage_break)
}

extern "C" void func_8001F1F0(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::wrs_show_stage_quintet(lift_arg<s32>(ctx->r4));   // (native override: the original is game::orig::show_stage_quintet)
}

extern "C" void func_8001F264(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::wrs_hide_stage_quintet(lift_arg<s32>(ctx->r4));   // (native override: the original is game::orig::hide_stage_quintet)
}

extern "C" void func_80021B10(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::gea_bend_side_ropes(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5));   // (native override: the original is game::orig::bend_side_ropes)
}

extern "C" void func_80021D64(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::gea_write_rope_render_modes(lift_arg<P<void>>(ctx->r4));   // (native override: the original is game::orig::write_rope_render_modes)
}

extern "C" void func_80021F38(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::ring_side_ropes(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5));   // (native override: the original is game::orig::build_ring_side_ropes)
}

extern "C" void func_80022098(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::phys_free_rope_side_buffers(lift_arg<P<void>>(ctx->r4));   // (native override: the original is game::orig::free_rope_side_buffers)
}

extern "C" void func_800220D0(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::phys_start_rope_push(lift_arg<P<void>>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<s32>(ctx->r6), lift_arg<s32>(ctx->r7), __builtin_bit_cast(f32, (u32)*P<u32>((u32)ctx->r29 + 16)), __builtin_bit_cast(f32, (u32)*P<u32>((u32)ctx->r29 + 20)));   // (native override: the original is game::orig::start_rope_push)
}

extern "C" void func_8002240C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::phys_set_rope_holder(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<s32>(ctx->r6), lift_arg<s32>(ctx->r7));   // (native override: the original is game::orig::set_rope_holder)
}

extern "C" void func_80022448(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::agm_pull_rope_to(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<s32>(ctx->r6), lift_arg<s32>(ctx->r7), __builtin_bit_cast(f32, (u32)*P<u32>((u32)ctx->r29 + 16)), __builtin_bit_cast(f32, (u32)*P<u32>((u32)ctx->r29 + 20)), __builtin_bit_cast(f32, (u32)*P<u32>((u32)ctx->r29 + 24)));   // (native override: the original is game::orig::pull_rope_to)
}

extern "C" void func_800225BC(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::gwm_push_ropes(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5), __builtin_bit_cast(f32, (u32)ctx->r6));   // (native override: the original is game::orig::push_ropes)
}

extern "C" void func_80022B98(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::phys_set_up_ring_ropes(lift_arg<s32>(ctx->r4));   // (native override: the original is game::orig::set_up_ring_ropes)
}

extern "C" void func_80022CEC(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    game::update_ring_ropes();
}

extern "C" void func_800230E4(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::phys_free_ring_ropes();   // (native override: the original is game::orig::free_ring_ropes)
}

extern "C" void func_8002312C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::phys_show_ring_ropes(lift_arg<s32>(ctx->r4));   // (native override: the original is game::orig::show_ring_ropes)
}

extern "C" void func_80023190(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::phys_ring_ropes_shown());   // (native override: the original is game::orig::ring_ropes_shown)
}

extern "C" void func_800231A4(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::phys_build_ring_side_table();   // (native override: the original is game::orig::build_ring_side_table)
}

extern "C" void func_80023234(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::cam_ring_side_faces_camera(lift_arg<s32>(ctx->r4)));   // (native override: the original is game::orig::ring_side_faces_camera)
}

extern "C" void func_80023250(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<P<void>>(native::maf_write_effect_texture_load(lift_arg<P<void>>(ctx->r4), lift_arg<P<void>>(ctx->r5), lift_arg<s32>(ctx->r6)));   // (native override: the original is game::orig::write_effect_texture_load)
}

extern "C" void func_80023598(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::eng_set_bone_mesh_direct(lift_arg<P<void>>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<s32>(ctx->r6), lift_arg<s32>(ctx->r7));   // (native override: the original is game::orig::set_bone_mesh_direct)
}

extern "C" void func_8002360C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::wr_set_object_texture_animation(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5));   // (native override: the original is game::orig::set_object_texture_animation)
}

extern "C" void func_8002365C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::caa_step_object_texture_animation(lift_arg<s32>(ctx->r4));   // (native override: the original is game::orig::step_object_texture_animation)
}

extern "C" void func_80023A20(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::ui_effect_colour_rgba5551(lift_arg<s32>(ctx->r4)));   // (native override: the original is game::orig::effect_colour_rgba5551)
}

extern "C" void func_80023AC4(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::htm_write_textured_quad(lift_arg<P<void>>(ctx->r4), lift_arg<P<void>>(ctx->r5), lift_arg<s32>(ctx->r6));   // (native override: the original is game::orig::write_textured_quad)
}

extern "C" void func_80023E9C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::cfg_load_match_object_models();   // (native override: the original is game::orig::load_match_object_models)
}

extern "C" void func_80024AE4(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::htm_free_match_object_models();   // (native override: the original is game::orig::free_match_object_models)
}

extern "C" void func_80024F84(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::gwm_set_match_object_model(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<s32>(ctx->r6), lift_arg<P<void>>(ctx->r7));   // (native override: the original is game::orig::set_match_object_model)
}

extern "C" void func_80025674(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::wr_set_ladder_legs_target(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5));   // (native override: the original is game::orig::set_ladder_legs_target)
}

extern "C" void func_800256D8(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::awa_step_ladder_legs();   // (native override: the original is game::orig::step_ladder_legs)
}

extern "C" void func_8002585C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::gea_load_ringside_objects();   // (native override: the original is game::orig::load_ringside_objects)
}

extern "C" void func_80025B4C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::phys_free_ringside_objects();   // (native override: the original is game::orig::free_ringside_objects)
}

extern "C" void func_80025BA8(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::lkd_note_locked_weapons();   // (native override: the original is game::orig::note_locked_weapons)
}

extern "C" void func_80025C48(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::save_weapon_kind_unlocked(lift_arg<s32>(ctx->r4)));   // (native override: the original is game::orig::weapon_kind_unlocked)
}

extern "C" void func_80025C98(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::ssd_set_belt_model(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<s32>(ctx->r6));   // (native override: the original is game::orig::set_belt_model)
}

extern "C" void func_80025EA4(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::wrs_set_model_shadow_state(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5));   // (native override: the original is game::orig::set_model_shadow_state)
}

extern "C" void func_80025F40(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::cfg_update_match_object_models();   // (native override: the original is game::orig::update_match_object_models)
}

extern "C" void func_800266D0(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::mn_init_bit_cursor(lift_arg<P<void>>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<s32>(ctx->r6));   // (native override: the original is game::orig::init_bit_cursor)
}

extern "C" void func_800266E4(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::brc_write_bits(lift_arg<P<void>>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<s32>(ctx->r6)));   // (native override: the original is game::orig::write_bits)
}

extern "C" void func_80026798(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<u32>(native::awa_read_bits(lift_arg<P<void>>(ctx->r4), lift_arg<s32>(ctx->r5)));   // (native override: the original is game::orig::read_bits)
}

extern "C" void func_80026830(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::sh_start_main_thread(lift_arg<s32>(ctx->r4));   // (native override: the original is game::orig::start_main_thread)
}

extern "C" void func_80026888(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::cfg_run_game_loop();   // (native override: the original is game::orig::run_game_loop)
}

extern "C" void func_80026D40(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = (gpr)(int64_t)(s32)native::ama_script_use_song_envelope(lift_arg<P<void>>(ctx->r4), lift_arg<P<void>>(ctx->r5));   // (native override: the original is game::orig::script_use_song_envelope)
}

extern "C" void func_80026E8C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::ssd_script_loop_end(lift_arg<P<void>>(ctx->r4), lift_arg<s32>(ctx->r5)));   // (native override: the original is game::orig::script_loop_end)
}

extern "C" void func_800271E8(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::aud_set_sound_levels(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5));   // (native override: the original is game::orig::set_sound_levels)
}

extern "C" void func_80027214(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::aud_play_song(lift_arg<s32>(ctx->r4)));   // (native override: the original is game::orig::play_song)
}

extern "C" void func_80027244(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::cfg_play_song_from_mark(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5));   // (native override: the original is game::orig::play_song_from_mark)
}

extern "C" void func_80027494(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::chs_start_sound_from_bank(lift_arg<s32>(ctx->r4)));   // (native override: the original is game::orig::start_sound_from_bank)
}

extern "C" void func_80027514(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::sls_start_sound_effect(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<s32>(ctx->r6), lift_arg<s32>(ctx->r7), lift_arg<s32>((u32)*P<u32>((u32)ctx->r29 + 16))));   // (native override: the original is game::orig::start_sound_effect)
}

extern "C" void func_8002762C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::sls_stop_all_sounds_over(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5));   // (native override: the original is game::orig::stop_all_sounds_over)
}

extern "C" void func_800276F8(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::qcs_count_playing_sounds(lift_arg<s32>(ctx->r4)));   // (native override: the original is game::orig::count_playing_sounds)
}

extern "C" void func_80027778(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::brc_stop_sound_over(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5)));   // (native override: the original is game::orig::stop_sound_over)
}

extern "C" void func_8002782C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::gta_sound_channel_count(lift_arg<s32>(ctx->r4)));   // (native override: the original is game::orig::sound_channel_count)
}

extern "C" void func_80027884(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::chs_set_sound_volume(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5)));   // (native override: the original is game::orig::set_sound_volume)
}

extern "C" void func_800278E4(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::gta_set_sound_pan_scale(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5)));   // (native override: the original is game::orig::set_sound_pan_scale)
}

extern "C" void func_80027954(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::chs_set_sound_pitch_offset(lift_arg<s32>(ctx->r4), __builtin_bit_cast(f32, (u32)ctx->r5)));   // (native override: the original is game::orig::set_sound_pitch_offset)
}

extern "C" void func_800279C4(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::tfs_set_sound_tempo(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5)));   // (native override: the original is game::orig::set_sound_tempo)
}

extern "C" void func_80027A50(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::awa_set_sound_reverb_send(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5)));   // (native override: the original is game::orig::set_sound_reverb_send)
}

extern "C" void func_80027AD8(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::misc_set_up_sample_bank(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5));   // (native override: the original is game::orig::set_up_sample_bank)
}

extern "C" void func_80027B14(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<P<void>>(native::sh_set_current_wave_data(lift_arg<P<void>>(ctx->r4)));   // (native override: the original is game::orig::set_current_wave_data)
}

extern "C" void func_80027B3C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::sh_set_default_sample_bank(lift_arg<P<void>>(ctx->r4));   // (native override: the original is game::orig::set_default_sample_bank)
}

extern "C" void func_80027B60(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::util_default_sample_bank());   // (native override: the original is game::orig::default_sample_bank)
}

extern "C" void func_80027B6C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::chs_sound_wave_data(lift_arg<s32>(ctx->r4)));   // (native override: the original is game::orig::sound_wave_data)
}

extern "C" void func_80027BC8(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = (gpr)(int64_t)(s32)native::aud_queue_sound_pause(lift_arg<s32>(ctx->r4));   // (native override: the original is game::orig::queue_sound_pause)
}

extern "C" void func_80027BEC(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::aud_queue_sound_start(lift_arg<s32>(ctx->r4));   // (native override: the original is game::orig::queue_sound_start)
}

extern "C" void func_80027C14(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = (gpr)(int64_t)(s32)native::aud_queue_reverb_change(lift_arg<s32>(ctx->r4));   // (native override: the original is game::orig::queue_reverb_change)
}

extern "C" void func_80027C44(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::eng_set_script_reverb_control(lift_arg<s32>(ctx->r4));   // (native override: the original is game::orig::set_script_reverb_control)
}

extern "C" void func_80027CA0(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::chs_set_up_sound_effect_bank(lift_arg<P<void>>(ctx->r4));   // (native override: the original is game::orig::set_up_sound_effect_bank)
}

extern "C" void func_80027D24(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::mn_bank_entry_count(lift_arg<P<void>>(ctx->r4)));   // (native override: the original is game::orig::bank_entry_count)
}

extern "C" void func_80027D2C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::aud_set_default_sound_bank(lift_arg<s32>(ctx->r4));   // (native override: the original is game::orig::set_default_sound_bank)
}

extern "C" void func_80027D38(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::aud_set_next_sound_bank(lift_arg<s32>(ctx->r4));   // (native override: the original is game::orig::set_next_sound_bank)
}

extern "C" void func_80027D44(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::aud_default_sound_bank());   // (native override: the original is game::orig::default_sound_bank)
}

extern "C" void func_80027D50(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::util_set_bank_wave_data(lift_arg<P<void>>(ctx->r4), lift_arg<s32>(ctx->r5));   // (native override: the original is game::orig::set_bank_wave_data)
}

extern "C" void func_80027D58(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::util_bank_wave_data(lift_arg<P<void>>(ctx->r4)));   // (native override: the original is game::orig::bank_wave_data)
}

extern "C" void func_80027D60(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::aud_set_scheduler_hooks(lift_arg<s32>(ctx->r4));   // (native override: the original is game::orig::set_audio_scheduler_hooks)
}

extern "C" void func_80027D6C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::qcs_sound_source_word_8(lift_arg<s32>(ctx->r4)));   // (native override: the original is game::orig::sound_source_word_8)
}

extern "C" void func_80027DD0(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::qcs_sound_instrument_table(lift_arg<s32>(ctx->r4)));   // (native override: the original is game::orig::sound_instrument_table)
}

extern "C" void func_80027E48(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::aud_set_event_callback(lift_arg<s32>(ctx->r4));   // (native override: the original is game::orig::set_sound_event_callback)
}

extern "C" void func_80027E54(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::aud_allocate_command_ring(lift_arg<s32>(ctx->r4));   // (native override: the original is game::orig::allocate_sound_command_ring)
}

extern "C" void func_80027EB8(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::awa_run_sound_command(lift_arg<P<void>>(ctx->r4));   // (native override: the original is game::orig::run_sound_command)
}

extern "C" void func_80027F38(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::gta_queue_sound_command(lift_arg<s32>(ctx->r4)));   // (native override: the original is game::orig::queue_sound_command)
}

extern "C" void func_80027FD0(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::gwm_sound_player_tick());   // (native override: the original is game::orig::sound_player_tick)
}

extern "C" void func_800282C0(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::gce_run_channel_script(lift_arg<P<void>>(ctx->r4), lift_arg<s32>(ctx->r5));   // (native override: the original is game::orig::run_channel_script)
}

extern "C" void func_8002880C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::aud_start_channel_voice(lift_arg<P<void>>(ctx->r4), lift_arg<s32>(ctx->r5));   // (native override: the original is game::orig::start_channel_voice)
}

extern "C" void func_80028888(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::hfs_apply_channel_volume_and_pan(lift_arg<P<void>>(ctx->r4), lift_arg<s32>(ctx->r5));   // (native override: the original is game::orig::apply_channel_volume_and_pan)
}

extern "C" void func_800289F0(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::agm_update_channel_pitch(lift_arg<P<void>>(ctx->r4), lift_arg<s32>(ctx->r5), __builtin_bit_cast(f32, (u32)ctx->r6));   // (native override: the original is game::orig::update_channel_pitch)
}

extern "C" void func_80028AFC(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::sls_start_channel_envelope(lift_arg<P<void>>(ctx->r4));   // (native override: the original is game::orig::start_channel_envelope)
}

extern "C" void func_80028B6C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::ama_channel_envelope_step(lift_arg<P<void>>(ctx->r4));   // (native override: the original is game::orig::channel_envelope_step)
}

extern "C" void func_80028D48(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::misc_reset_channel_auto_pan(lift_arg<P<void>>(ctx->r4));   // (native override: the original is game::orig::reset_channel_auto_pan)
}

extern "C" void func_80028D64(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::pmc_channel_auto_pan_step(lift_arg<P<void>>(ctx->r4));   // (native override: the original is game::orig::channel_auto_pan_step)
}

extern "C" void func_80028E1C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->f0.fl = native::eng_channel_gate_step(lift_arg<P<void>>(ctx->r4));   // (native override: the original is game::orig::channel_gate_step)
}

extern "C" void func_80028E74(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->f0.fl = native::chs_channel_vibrato(lift_arg<P<void>>(ctx->r4));   // (native override: the original is game::orig::channel_vibrato)
}

extern "C" void func_80028ED8(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::hfs_channel_level_track_step(lift_arg<s32>(ctx->r4));   // (native override: the original is game::orig::channel_level_track_step)
}

extern "C" void func_80028F9C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::agm_channel_bend_track_step(lift_arg<P<void>>(ctx->r4));   // (native override: the original is game::orig::channel_bend_track_step)
}

extern "C" void func_800290B0(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->f0.fl = native::chs_power_of_two(ctx->f12.fl);   // (native override: the original is game::orig::power_of_two)
}

extern "C" void func_80029244(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::ama_relocate_sample_bank(lift_arg<P<void>>(ctx->r4), lift_arg<s32>(ctx->r5));   // (native override: the original is game::orig::relocate_sample_bank)
}

extern "C" void func_800293DC(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::aud_script_random(lift_arg<s32>(ctx->r4)));   // (native override: the original is game::orig::sound_script_random)
}

extern "C" void func_80029470(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::agm_reset_sound_channel(lift_arg<P<s8>>(ctx->r4));   // (native override: the original is game::orig::reset_sound_channel)
}

extern "C" void func_80029774(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::mem_add_to_nonzero_words(lift_arg<P<s32>>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<s32>(ctx->r6));   // (native override: the original is game::orig::add_to_nonzero_words)
}

extern "C" void func_800297AC(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::awa_restart_sound_on_channel(lift_arg<s32>(ctx->r4), lift_arg<P<void>>(ctx->r5), lift_arg<s32>(ctx->r6), lift_arg<s32>(ctx->r7), lift_arg<s32>((u32)*P<u32>((u32)ctx->r29 + 16)), lift_arg<s32>((u32)*P<u32>((u32)ctx->r29 + 20))));   // (native override: the original is game::orig::restart_sound_on_channel)
}

extern "C" void func_8002985C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::caa_start_sound_on_free_channel(lift_arg<P<void>>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<s32>(ctx->r6), lift_arg<s32>(ctx->r7), lift_arg<s32>((u32)*P<u32>((u32)ctx->r29 + 16))));   // (native override: the original is game::orig::start_sound_on_free_channel)
}

extern "C" void func_80029A04(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::maf_start_song(lift_arg<P<void>>(ctx->r4)));   // (native override: the original is game::orig::start_song)
}

extern "C" void func_80029C70(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::aud_change_sound_flags(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<s32>(ctx->r6));   // (native override: the original is game::orig::change_sound_flags)
}

extern "C" void func_80029CC4(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::aud_set_mono_sound(lift_arg<s32>(ctx->r4));   // (native override: the original is game::orig::set_mono_sound)
}

extern "C" void func_80029CD0(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::misc_script_end(lift_arg<P<void>>(ctx->r4)));   // (native override: the original is game::orig::script_end)
}

extern "C" void func_80029CF0(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = (gpr)(int64_t)(s32)native::eng_script_set_instrument(lift_arg<P<void>>(ctx->r4), lift_arg<P<void>>(ctx->r5));   // (native override: the original is game::orig::script_set_instrument)
}

extern "C" void func_80029D20(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<P<void>>(native::misc_script_set_glide(lift_arg<P<void>>(ctx->r4), lift_arg<P<u8>>(ctx->r5)));   // (native override: the original is game::orig::script_set_glide)
}

extern "C" void func_80029D40(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::sh_script_glide_off(lift_arg<P<void>>(ctx->r4), lift_arg<s32>(ctx->r5)));   // (native override: the original is game::orig::script_glide_off)
}

extern "C" void func_80029D4C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = (gpr)(int64_t)(s32)native::ssd_script_set_envelope(lift_arg<P<void>>(ctx->r4), lift_arg<P<void>>(ctx->r5));   // (native override: the original is game::orig::script_set_envelope)
}

extern "C" void func_80029E74(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = (gpr)(int64_t)(s32)native::agm_set_song_tempo(lift_arg<P<void>>(ctx->r4), lift_arg<P<u8>>(ctx->r5));   // (native override: the original is game::orig::set_song_tempo)
}

extern "C" void func_80029F58(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<P<void>>(native::misc_script_set_release_gap(lift_arg<P<void>>(ctx->r4), lift_arg<P<u8>>(ctx->r5)));   // (native override: the original is game::orig::script_set_release_gap)
}

extern "C" void func_80029F6C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<P<void>>(native::misc_script_set_hold_time(lift_arg<P<void>>(ctx->r4), lift_arg<P<void>>(ctx->r5)));   // (native override: the original is game::orig::script_set_hold_time)
}

extern "C" void func_80029F90(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<P<void>>(native::core_script_set_vibrato(lift_arg<P<void>>(ctx->r4), lift_arg<P<void>>(ctx->r5)));   // (native override: the original is game::orig::script_set_vibrato)
}

extern "C" void func_8002A000(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<P<void>>(native::core_script_set_inverted_vibrato(lift_arg<P<void>>(ctx->r4), lift_arg<P<void>>(ctx->r5)));   // (native override: the original is game::orig::script_set_inverted_vibrato)
}

extern "C" void func_8002A074(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::sh_script_vibrato_off(lift_arg<P<void>>(ctx->r4), lift_arg<s32>(ctx->r5)));   // (native override: the original is game::orig::script_vibrato_off)
}

extern "C" void func_8002A084(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<P<void>>(native::core_script_set_note_length(lift_arg<P<void>>(ctx->r4), lift_arg<P<void>>(ctx->r5)));   // (native override: the original is game::orig::script_set_note_length)
}

extern "C" void func_8002A0B4(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::sh_script_next_note_has_length(lift_arg<P<void>>(ctx->r4), lift_arg<s32>(ctx->r5)));   // (native override: the original is game::orig::script_next_note_has_length)
}

extern "C" void func_8002A0C4(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<P<void>>(native::sh_script_set_transpose(lift_arg<P<void>>(ctx->r4), lift_arg<P<u8>>(ctx->r5)));   // (native override: the original is game::orig::script_set_transpose)
}

extern "C" void func_8002A0D4(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::sh_script_ignore_transpose(lift_arg<P<void>>(ctx->r4), lift_arg<s32>(ctx->r5)));   // (native override: the original is game::orig::script_ignore_transpose)
}

extern "C" void func_8002A0E4(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<P<void>>(native::eng_script_set_fine_tune(lift_arg<P<void>>(ctx->r4), lift_arg<P<u8>>(ctx->r5)));   // (native override: the original is game::orig::script_set_fine_tune)
}

extern "C" void func_8002A13C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::aud_script_envelope_hold_on(lift_arg<P<void>>(ctx->r4), lift_arg<s32>(ctx->r5)));   // (native override: the original is game::orig::script_envelope_hold_on)
}

extern "C" void func_8002A14C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::aud_script_envelope_hold_off(lift_arg<P<void>>(ctx->r4), lift_arg<s32>(ctx->r5)));   // (native override: the original is game::orig::script_envelope_hold_off)
}

extern "C" void func_8002A158(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::sh_script_tie_on(lift_arg<P<void>>(ctx->r4), lift_arg<s32>(ctx->r5)));   // (native override: the original is game::orig::script_tie_on)
}

extern "C" void func_8002A168(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::sh_script_tie_off(lift_arg<P<void>>(ctx->r4), lift_arg<s32>(ctx->r5)));   // (native override: the original is game::orig::script_tie_off)
}

extern "C" void func_8002A174(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = (gpr)(int64_t)(s32)native::qcs_script_loop_start(lift_arg<P<void>>(ctx->r4), lift_arg<s32>(ctx->r5));   // (native override: the original is game::orig::script_loop_start)
}

extern "C" void func_8002A1E0(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<P<void>>(native::misc_script_set_gate(lift_arg<P<void>>(ctx->r4), lift_arg<P<void>>(ctx->r5)));   // (native override: the original is game::orig::script_set_gate)
}

extern "C" void func_8002A208(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::sh_script_gate_off(lift_arg<P<void>>(ctx->r4), lift_arg<s32>(ctx->r5)));   // (native override: the original is game::orig::script_gate_off)
}

extern "C" void func_8002A214(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::sh_script_velocity_per_note_on(lift_arg<P<void>>(ctx->r4), lift_arg<s32>(ctx->r5)));   // (native override: the original is game::orig::script_velocity_per_note_on)
}

extern "C" void func_8002A224(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::sh_script_velocity_per_note_off(lift_arg<P<void>>(ctx->r4), lift_arg<s32>(ctx->r5)));   // (native override: the original is game::orig::script_velocity_per_note_off)
}

extern "C" void func_8002A230(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<P<void>>(native::misc_script_set_velocity(lift_arg<P<void>>(ctx->r4), lift_arg<P<u8>>(ctx->r5)));   // (native override: the original is game::orig::script_set_velocity)
}

extern "C" void func_8002A244(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<P<void>>(native::misc_script_set_pan(lift_arg<P<void>>(ctx->r4), lift_arg<P<u8>>(ctx->r5)));   // (native override: the original is game::orig::script_set_pan)
}

extern "C" void func_8002A260(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::util_script_skip_2(lift_arg<s32>(ctx->r5)));   // (native override: the original is game::orig::script_skip_2)
}

extern "C" void func_8002A268(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = (gpr)(int64_t)(s32)native::chs_script_set_drum_map(lift_arg<P<void>>(ctx->r4), lift_arg<P<void>>(ctx->r5));   // (native override: the original is game::orig::script_set_drum_map)
}

extern "C" void func_8002A2B0(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::sh_script_drum_map_off(lift_arg<P<void>>(ctx->r4), lift_arg<s32>(ctx->r5)));   // (native override: the original is game::orig::script_drum_map_off)
}

extern "C" void func_8002A2BC(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::util_script_skip_1(lift_arg<s32>(ctx->r5)));   // (native override: the original is game::orig::script_skip_1)
}

extern "C" void func_8002A2C4(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = (gpr)(int64_t)(s32)native::pmc_script_jump_with_tracks(lift_arg<P<void>>(ctx->r4), lift_arg<P<void>>(ctx->r5));   // (native override: the original is game::orig::script_jump_with_tracks)
}

extern "C" void func_8002A334(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<P<void>>(native::aud_script_set_reverb_amount(lift_arg<P<void>>(ctx->r4), lift_arg<P<u8>>(ctx->r5)));   // (native override: the original is game::orig::script_set_reverb_amount)
}

extern "C" void func_8002A344(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<P<void>>(native::core_script_random_transpose(lift_arg<P<void>>(ctx->r4), lift_arg<P<void>>(ctx->r5)));   // (native override: the original is game::orig::script_random_transpose)
}

extern "C" void func_8002A394(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<P<void>>(native::core_script_random_level(lift_arg<P<void>>(ctx->r4), lift_arg<P<void>>(ctx->r5)));   // (native override: the original is game::orig::script_random_level)
}

extern "C" void func_8002A3E4(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<P<void>>(native::core_script_random_pan(lift_arg<P<void>>(ctx->r4), lift_arg<P<void>>(ctx->r5)));   // (native override: the original is game::orig::script_random_pan)
}

extern "C" void func_8002A434(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<P<void>>(native::sh_script_set_level(lift_arg<P<void>>(ctx->r4), lift_arg<P<u8>>(ctx->r5)));   // (native override: the original is game::orig::script_set_level)
}

extern "C" void func_8002A444(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = (gpr)(int64_t)(s32)native::ama_script_start_sub_sound(lift_arg<P<void>>(ctx->r4), lift_arg<P<void>>(ctx->r5));   // (native override: the original is game::orig::script_start_sub_sound)
}

extern "C" void func_8002A514(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<P<void>>(native::core_script_set_bend_range(lift_arg<P<void>>(ctx->r4), lift_arg<P<u8>>(ctx->r5)));   // (native override: the original is game::orig::script_set_bend_range)
}

extern "C" void func_8002A550(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<P<void>>(native::sh_script_set_auto_pan_speed(lift_arg<P<void>>(ctx->r4), lift_arg<P<u8>>(ctx->r5)));   // (native override: the original is game::orig::script_set_auto_pan_speed)
}

extern "C" void func_8002A560(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<P<void>>(native::aud_script_select_reverb(lift_arg<P<u8>>(ctx->r5)));   // (native override: the original is game::orig::script_select_reverb)
}

extern "C" void func_8002A5A4(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = (gpr)(int64_t)(s32)native::qcs_script_sound_event(lift_arg<P<void>>(ctx->r4), lift_arg<P<void>>(ctx->r5));   // (native override: the original is game::orig::script_sound_event)
}

extern "C" void func_8002A614(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::sh_script_note_length_off(lift_arg<P<void>>(ctx->r4), lift_arg<s32>(ctx->r5)));   // (native override: the original is game::orig::script_note_length_off)
}

extern "C" void func_8002A620(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::eng_n_al_init(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5));   // (native override: the original is game::orig::n_al_init)
}

extern "C" void func_8002A688(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::caa_n_al_syn_new(lift_arg<P<void>>(ctx->r4));   // (native override: the original is game::orig::n_al_syn_new)
}

extern "C" void func_8002A8F8(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::misc_n_al_syn_alloc_fx(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<s32>(ctx->r6)));   // (native override: the original is game::orig::n_al_syn_alloc_fx)
}

extern "C" void func_8002A948(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::gta_n_al_fx_new(lift_arg<P<s32>>(ctx->r4), lift_arg<P<void>>(ctx->r5), lift_arg<s32>(ctx->r6));   // (native override: the original is game::orig::n_al_fx_new)
}

extern "C" void func_8002AA90(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::gea_load_reverb_params(lift_arg<P<void>>(ctx->r4));   // (native override: the original is game::orig::load_reverb_params)
}

extern "C" void func_8002AD70(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::aud_use_custom_reverb(lift_arg<P<void>>(ctx->r4));   // (native override: the original is game::orig::use_custom_reverb)
}

extern "C" void func_8002AD88(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::eng_largest_first_value());   // (native override: the original is game::orig::largest_first_value)
}

extern "C" void func_8002ADCC(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::eng_largest_second_value());   // (native override: the original is game::orig::largest_second_value)
}

extern "C" void func_8002AE10(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::aud_select_reverb_preset(lift_arg<s32>(ctx->r4)));   // (native override: the original is game::orig::select_reverb_preset)
}

extern "C" void func_8002AE70(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::agm_set_up_audio_dma(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5)));   // (native override: the original is game::orig::set_up_audio_dma)
}

extern "C" void func_8002AFE4(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::hfs_clear_audio_dma();   // (native override: the original is game::orig::clear_audio_dma)
}

extern "C" void func_8002B0B4(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::aud_dma_new());   // (native override: the original is game::orig::audio_dma_new)
}

extern "C" void func_8002B12C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<P<M2C_UNK>>(native::gam_audio_dma_cache_get(lift_arg<u32>(ctx->r4), lift_arg<s32>(ctx->r5)));   // (native override: the original is game::orig::audio_dma_cache_get)
}

extern "C" void func_8002B2D0(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::aud_set_scheduler(lift_arg<s32>(ctx->r4));   // (native override: the original is game::orig::set_audio_scheduler)
}

extern "C" void func_8002B2DC(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::gta_audio_add_scheduler_client();   // (native override: the original is game::orig::audio_add_scheduler_client)
}

extern "C" void func_8002B340(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = (gpr)(int64_t)(s32)native::chs_wait_for_audio_retrace();   // (native override: the original is game::orig::wait_for_audio_retrace)
}

extern "C" void func_8002B3A0(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::ama_run_audio_task(ctx, lift_arg<P<void>>(ctx->r4));   // (native override: the original is game::orig::run_audio_task)
}

extern "C" void func_8002B480(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::agm_create_audio_manager(lift_arg<P<void>>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<s32>(ctx->r6));   // (native override: the original is game::orig::create_audio_manager)
}

extern "C" void func_8002B740(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::aud_set_up_heap(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5));   // (native override: the original is game::orig::set_up_audio_heap)
}

extern "C" void func_8002B78C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = (gpr)(int64_t)(s32)native::aud_alloc(lift_arg<s32>(ctx->r4));   // (native override: the original is game::orig::audio_alloc)
}

extern "C" void func_8002B7BC(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::aud_heap_used());   // (native override: the original is game::orig::audio_heap_used)
}

extern "C" void func_8002B7D4(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::aud_heap());   // (native override: the original is game::orig::audio_heap)
}

extern "C" void func_8002B7E0(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::mem_fill_bytes(lift_arg<P<s8>>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<s32>(ctx->r6));   // (native override: the original is game::orig::fill_bytes)
}

extern "C" void func_8002B80C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::tfs_move_bytes(lift_arg<u32>(ctx->r4), lift_arg<u32>(ctx->r5), lift_arg<s32>(ctx->r6));   // (native override: the original is game::orig::move_bytes)
}

extern "C" void func_8002B880(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::aud_set_frame_sizes(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<u32>(ctx->r6), lift_arg<s32>(ctx->r7)));   // (native override: the original is game::orig::set_audio_frame_sizes)
}

extern "C" void func_8002B924(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::gta_next_audio_frame_size(lift_arg<u32>(ctx->r4)));   // (native override: the original is game::orig::next_audio_frame_size)
}

extern "C" void func_8002B9B0(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = (gpr)(int64_t)(s32)native::pmc_n_al_aux_bus_pull(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5));   // (native override: the original is game::orig::n_al_aux_bus_pull)
}

extern "C" void func_8002BA50(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::maf_n_al_fx_new_stock(lift_arg<P<s32>>(ctx->r4), lift_arg<P<void>>(ctx->r5), lift_arg<s32>(ctx->r6));   // (native override: the original is game::orig::n_al_fx_new_stock)
}

extern "C" void func_8002BE3C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::ama_n_al_pvoice_new(lift_arg<P<void>>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<s32>(ctx->r6));   // (native override: the original is game::orig::n_al_pvoice_new)
}

extern "C" void func_8002BF70(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::cfg_n_al_envmixer_pull(lift_arg<P<void>>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<s32>(ctx->r6)));   // (native override: the original is game::orig::n_al_envmixer_pull)
}

extern "C" void func_8002C4E8(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::brc_n_al_envmixer_param(lift_arg<P<void>>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<P<M2C_UNK>>(ctx->r6)));   // (native override: the original is game::orig::n_al_envmixer_param)
}

extern "C" void func_8002C58C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = (gpr)(int64_t)(s32)native::maf_n_envmixer_pull_sub_frame(lift_arg<P<void>>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<s32>(ctx->r7), lift_arg<s32>((u32)*P<u32>((u32)ctx->r29 + 16)));   // (native override: the original is game::orig::n_envmixer_pull_sub_frame)
}

extern "C" void func_8002C7AC(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::brc_n_envmixer_rate(ctx->f12.d, ctx->f14.d, lift_arg<s32>((u32)*P<u32>((u32)ctx->r29 + 16)), lift_arg<P<s16>>((u32)*P<u32>((u32)ctx->r29 + 20))));   // (native override: the original is game::orig::n_envmixer_rate)
}

extern "C" void func_8002C8EC(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::core_n_get_vol(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<s32>(ctx->r6), lift_arg<s32>(ctx->r7)));   // (native override: the original is game::orig::n_get_vol)
}

extern "C" void func_8002C940(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::htm_n_al_adpcm_pull(lift_arg<P<void>>(ctx->r4), lift_arg<P<s16>>(ctx->r5), lift_arg<s32>(ctx->r6), lift_arg<P<void>>(ctx->r7)));   // (native override: the original is game::orig::n_al_adpcm_pull)
}

extern "C" void func_8002CD88(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::gea_n_al_load_param(lift_arg<P<void>>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<P<s32>>(ctx->r6));   // (native override: the original is game::orig::n_al_load_param)
}

extern "C" void func_8002CF14(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::ssd_n_decode_chunk(lift_arg<s32>(ctx->r4), lift_arg<P<void>>(ctx->r5), lift_arg<s32>(ctx->r6), lift_arg<s32>(ctx->r7), lift_arg<u16>((u32)*P<u32>((u32)ctx->r29 + 16)), lift_arg<s32>((u32)*P<u32>((u32)ctx->r29 + 20)), lift_arg<s32>((u32)*P<u32>((u32)ctx->r29 + 24))));   // (native override: the original is game::orig::n_decode_chunk)
}

extern "C" void func_8002D060(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<P<void>>(native::agm_n_al_resample_pull(lift_arg<P<void>>(ctx->r4), lift_arg<P<u16>>(ctx->r5), lift_arg<s32>(ctx->r6)));   // (native override: the original is game::orig::n_al_resample_pull)
}

extern "C" void func_8002D21C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::misc_n_al_resample_param(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<s32>(ctx->r6)));   // (native override: the original is game::orig::n_al_resample_param)
}

extern "C" void func_8002D240(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = (gpr)(int64_t)(s32)native::htm_n_al_fx_pull(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5));   // (native override: the original is game::orig::n_al_fx_pull)
}

extern "C" void func_8002D550(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::ssd_n_al_fx_param_hdl(lift_arg<P<void>>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<P<s32>>(ctx->r6)));   // (native override: the original is game::orig::n_al_fx_param_hdl)
}

extern "C" void func_8002D740(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<P<void>>(native::agm_n_fx_load_output_buffer(lift_arg<P<void>>(ctx->r4), lift_arg<P<void>>(ctx->r5), lift_arg<s32>(ctx->r6), lift_arg<s32>(ctx->r7)));   // (native override: the original is game::orig::n_fx_load_output_buffer)
}

extern "C" void func_8002D950(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<P<void>>(native::hfs_n_fx_load_buffer(lift_arg<P<void>>(ctx->r4), lift_arg<u32>(ctx->r5), lift_arg<s32>(ctx->r6), lift_arg<s32>(ctx->r7), lift_arg<P<void>>((u32)*P<u32>((u32)ctx->r29 + 16))));   // (native override: the original is game::orig::n_fx_load_buffer)
}

extern "C" void func_8002DA78(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<P<void>>(native::hfs_n_fx_save_buffer(lift_arg<P<void>>(ctx->r4), lift_arg<u32>(ctx->r5), lift_arg<s32>(ctx->r6), lift_arg<P<void>>(ctx->r7)));   // (native override: the original is game::orig::n_fx_save_buffer)
}

extern "C" void func_8002DB90(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<P<void>>(native::eng_n_fx_filter_buffer(lift_arg<P<void>>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<P<void>>(ctx->r6)));   // (native override: the original is game::orig::n_fx_filter_buffer)
}

extern "C" void func_8002DC30(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::core_n_al_init_stock(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5));   // (native override: the original is game::orig::n_al_init_stock)
}

extern "C" void func_8002DC74(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::misc_n_al_close();   // (native override: the original is game::orig::n_al_close)
}

extern "C" void func_8002DCB0(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::core_n_al_syn_add_player(lift_arg<P<void>>(ctx->r4));   // (native override: the original is game::orig::n_al_syn_add_player)
}

extern "C" void func_8002DD00(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::ssd_n_al_syn_alloc_voice(lift_arg<P<void>>(ctx->r4), lift_arg<P<void>>(ctx->r5)));   // (native override: the original is game::orig::n_al_syn_alloc_voice)
}

extern "C" void func_8002DE18(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::brc_n_allocate_pvoice(lift_arg<P<P<void>>>(ctx->r4), lift_arg<u32>(ctx->r5)));   // (native override: the original is game::orig::n_allocate_pvoice)
}

extern "C" void func_8002DEE0(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::util_n_al_syn_delete();   // (native override: the original is game::orig::n_al_syn_delete)
}

extern "C" void func_8002DEF0(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::qcs_n_al_syn_set_fx_mix(lift_arg<P<void>>(ctx->r4), lift_arg<s32>(ctx->r5));   // (native override: the original is game::orig::n_al_syn_set_fx_mix)
}

extern "C" void func_8002DF90(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::gta_n_al_syn_set_pan(lift_arg<P<void>>(ctx->r4), lift_arg<s32>(ctx->r5));   // (native override: the original is game::orig::n_al_syn_set_pan)
}

extern "C" void func_8002E020(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::gta_n_al_syn_set_pitch(lift_arg<P<void>>(ctx->r4), __builtin_bit_cast(f32, (u32)ctx->r5));   // (native override: the original is game::orig::n_al_syn_set_pitch)
}

extern "C" void func_8002E0B0(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::qcs_n_al_syn_set_vol(lift_arg<P<void>>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<s32>(ctx->r6));   // (native override: the original is game::orig::n_al_syn_set_vol)
}

extern "C" void func_8002E160(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::tfs_n_al_syn_start_voice(lift_arg<P<void>>(ctx->r4), lift_arg<s32>(ctx->r5));   // (native override: the original is game::orig::n_al_syn_start_voice)
}

extern "C" void func_8002E1F0(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::gta_n_al_syn_stop_voice(lift_arg<P<void>>(ctx->r4));   // (native override: the original is game::orig::n_al_syn_stop_voice)
}

extern "C" void func_8002E270(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::caa_n_al_syn_new_stock(lift_arg<P<void>>(ctx->r4));   // (native override: the original is game::orig::n_al_syn_new_stock)
}

extern "C" void func_8002E4E0(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::caa_n_al_audio_frame(lift_arg<s32>(ctx->r4), lift_arg<P<s32>>(ctx->r5), lift_arg<s32>(ctx->r6), lift_arg<s32>(ctx->r7)));   // (native override: the original is game::orig::n_al_audio_frame)
}

extern "C" void func_8002E648(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<P<M2C_UNK>>(native::core_n_alloc_param());   // (native override: the original is game::orig::n_alloc_param)
}

extern "C" void func_8002E674(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::sh_n_free_param(lift_arg<P<M2C_UNK>>(ctx->r4));   // (native override: the original is game::orig::n_free_param)
}

extern "C" void func_8002E68C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::eng_n_collect_pvoices();   // (native override: the original is game::orig::n_collect_pvoices)
}

extern "C" void func_8002E6EC(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::aud_n_free_pvoice(lift_arg<s32>(ctx->r4));   // (native override: the original is game::orig::n_free_pvoice)
}

extern "C" void func_8002E724(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::util_n_time_to_samples_no_round(lift_arg<s32>(ctx->r4)));   // (native override: the original is game::orig::n_time_to_samples_no_round)
}

extern "C" void func_8002E774(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::util_n_time_to_samples(lift_arg<s32>(ctx->r4)));   // (native override: the original is game::orig::n_time_to_samples)
}

extern "C" void func_8002E7D0(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<P<void>>(native::eng_n_al_save_pull(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<s32>(ctx->r6), lift_arg<s32>(ctx->r7)));   // (native override: the original is game::orig::n_al_save_pull)
}

extern "C" void func_8002E820(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::misc_n_al_syn_alloc_fx_stock(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<s32>(ctx->r6)));   // (native override: the original is game::orig::n_al_syn_alloc_fx_stock)
}

extern "C" void func_8002E870(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::tfs_n_al_main_bus_pull(lift_arg<P<void>>(ctx->r5)));   // (native override: the original is game::orig::n_al_main_bus_pull)
}

extern "C" void func_8002EBB0(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::gea_epi_raw_start_dma(lift_arg<P<void>>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<s32>(ctx->r6), lift_arg<s32>(ctx->r7), lift_arg<s32>((u32)*P<u32>((u32)ctx->r29 + 16))));   // (native override: the original is game::orig::epi_raw_start_dma)
}

extern "C" void func_8002EFC0(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::gce_dev_mgr_main(ctx, lift_arg<P<void>>(ctx->r4));   // (native override: the original is game::orig::dev_mgr_main)
}

extern "C" void func_8002F380(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::misc_pi_create_access_queue();   // (native override: the original is game::orig::pi_create_access_queue)
}

extern "C" void func_8002F3D4(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::core_pi_get_access();   // (native override: the original is game::orig::pi_get_access)
}

extern "C" void func_8002F440(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::sh_pi_release_access();   // (native override: the original is game::orig::pi_release_access)
}

extern "C" void func_8002F470(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::agm_voice_init(lift_arg<s32>(ctx->r4), lift_arg<P<void>>(ctx->r5), lift_arg<s32>(ctx->r6)));   // (native override: the original is game::orig::voice_init)
}

extern "C" void func_8002F590(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::chs_voice_check_result(lift_arg<P<void>>(ctx->r4), lift_arg<s32>(ctx->r5)));   // (native override: the original is game::orig::voice_check_result)
}

extern "C" void func_8002F630(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<u32>(native::gam_voice_cont_write4(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<s32>(ctx->r6), lift_arg<s32>(ctx->r7)));   // (native override: the original is game::orig::voice_cont_write4)
}

extern "C" void func_8002F820(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<u32>(native::glc_voice_set_ad_converter(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<s32>(ctx->r6)));   // (native override: the original is game::orig::voice_set_ad_converter)
}

extern "C" void func_8002F9D0(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::pmc_cont_data_crc_of_length(lift_arg<P<u8>>(ctx->r4), lift_arg<u32>(ctx->r5)));   // (native override: the original is game::orig::cont_data_crc_of_length)
}

extern "C" void func_8002FA50(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<u32>(native::gam_voice_cont_read2(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<s32>(ctx->r6), lift_arg<s32>(ctx->r7)));   // (native override: the original is game::orig::voice_cont_read2)
}

extern "C" void func_8002FC40(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<u32>(native::caa_voice_get_status(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<P<u8>>(ctx->r6)));   // (native override: the original is game::orig::voice_get_status)
}

extern "C" void func_8002FE00(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::awa_cont_channel_reset(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5)));   // (native override: the original is game::orig::cont_channel_reset)
}

extern "C" void func_800308F0(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::tfs_init_lpfilter(lift_arg<P<void>>(ctx->r4));   // (native override: the original is game::orig::init_lpfilter)
}

extern "C" void func_80030994(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::htm_al_fx_new(lift_arg<s32>(ctx->r4), lift_arg<P<void>>(ctx->r5), lift_arg<s32>(ctx->r6));   // (native override: the original is game::orig::al_fx_new)
}

extern "C" void func_80030E2C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::awa_al_envmixer_new(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5));   // (native override: the original is game::orig::al_envmixer_new)
}

extern "C" void func_80030EE4(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::pmc_al_load_new(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<s32>(ctx->r6));   // (native override: the original is game::orig::al_load_new)
}

extern "C" void func_80030F94(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::eng_al_resample_new(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5));   // (native override: the original is game::orig::al_resample_new)
}

extern "C" void func_80031020(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::core_al_aux_bus_new(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<s32>(ctx->r6));   // (native override: the original is game::orig::al_aux_bus_new)
}

extern "C" void func_8003107C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::core_al_main_bus_new(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<s32>(ctx->r6));   // (native override: the original is game::orig::al_main_bus_new)
}

extern "C" void func_800310D8(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::misc_al_save_new(lift_arg<s32>(ctx->r4));   // (native override: the original is game::orig::al_save_new)
}

extern "C" void func_80031120(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::cfg_al_adpcm_pull(lift_arg<P<void>>(ctx->r4), lift_arg<P<s16>>(ctx->r5), lift_arg<s32>(ctx->r6), lift_arg<P<void>>((u32)*P<u32>((u32)ctx->r29 + 16))));   // (native override: the original is game::orig::al_adpcm_pull)
}

extern "C" void func_80031564(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::cfg_al_raw16_pull(lift_arg<P<void>>(ctx->r4), lift_arg<P<u16>>(ctx->r5), lift_arg<s32>(ctx->r6), lift_arg<P<void>>((u32)*P<u32>((u32)ctx->r29 + 16))));   // (native override: the original is game::orig::al_raw16_pull)
}

extern "C" void func_80031900(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::gcf_al_load_param(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<P<s32>>(ctx->r6));   // (native override: the original is game::orig::al_load_param)
}

extern "C" void func_80031AAC(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = (gpr)(int64_t)(s32)native::ama_al_decode_chunk(lift_arg<s32>(ctx->r4), lift_arg<P<void>>(ctx->r5), lift_arg<s32>(ctx->r6), lift_arg<s32>(ctx->r7), lift_arg<u16>((u32)*P<u32>((u32)ctx->r29 + 16)), lift_arg<s32>((u32)*P<u32>((u32)ctx->r29 + 20)), lift_arg<s32>((u32)*P<u32>((u32)ctx->r29 + 24)));   // (native override: the original is game::orig::al_decode_chunk)
}

extern "C" void func_80031C30(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::agm_al_aux_bus_pull(lift_arg<P<void>>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<s32>(ctx->r6), lift_arg<s32>(ctx->r7), lift_arg<s32>((u32)*P<u32>((u32)ctx->r29 + 16))));   // (native override: the original is game::orig::al_aux_bus_pull)
}

extern "C" void func_80031D0C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::core_al_aux_bus_param(lift_arg<P<void>>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<s32>(ctx->r6)));   // (native override: the original is game::orig::al_aux_bus_param)
}

extern "C" void func_80031D40(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::gla_al_envmixer_pull(lift_arg<P<void>>(ctx->r4), lift_arg<s32>(ctx->r6), lift_arg<s32>(ctx->r7), lift_arg<s32>((u32)*P<u32>((u32)ctx->r29 + 16))));   // (native override: the original is game::orig::al_envmixer_pull)
}

extern "C" void func_80032240(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::glc_al_envmixer_param(lift_arg<P<void>>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<s32>(ctx->r6)));   // (native override: the original is game::orig::al_envmixer_param)
}

extern "C" void func_80032314(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::htm_envmixer_pull_sub_frame(lift_arg<P<void>>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<P<s16>>(ctx->r6), lift_arg<s32>(ctx->r7), lift_arg<s32>((u32)*P<u32>((u32)ctx->r29 + 16)), lift_arg<s32>((u32)*P<u32>((u32)ctx->r29 + 20))));   // (native override: the original is game::orig::envmixer_pull_sub_frame)
}

extern "C" void func_800325E8(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->f0.d = native::tfs_frexp_double(ctx->f12.d, lift_arg<P<s32>>(ctx->r6));   // (native override: the original is game::orig::frexp_double)
}

extern "C" void func_800326C8(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->f0.d = native::misc_ldexp_double(ctx->f12.d, lift_arg<s32>(ctx->r6));   // (native override: the original is game::orig::ldexp_double)
}

extern "C" void func_800326EC(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::caa_envmixer_rate(ctx->f12.d, ctx->f14.d, lift_arg<s32>((u32)*P<u32>((u32)ctx->r29 + 16)), lift_arg<P<s16>>((u32)*P<u32>((u32)ctx->r29 + 20))));   // (native override: the original is game::orig::envmixer_rate)
}

extern "C" void func_8003296C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->f0.fl = native::qcs_al_get_vol(ctx->f12.fl, lift_arg<s32>(ctx->r5), lift_arg<s32>(ctx->r6), lift_arg<s32>(ctx->r7));   // (native override: the original is game::orig::al_get_vol)
}

extern "C" void func_800329F0(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::misc_al_filter_new(lift_arg<P<void>>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<s32>(ctx->r6), lift_arg<s32>(ctx->r7));   // (native override: the original is game::orig::al_filter_new)
}

extern "C" void func_80032A10(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = (gpr)(int64_t)(s32)native::ama_al_main_bus_pull(lift_arg<P<void>>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<s32>(ctx->r6), lift_arg<s32>(ctx->r7), lift_arg<s32>((u32)*P<u32>((u32)ctx->r29 + 16)));   // (native override: the original is game::orig::al_main_bus_pull)
}

extern "C" void func_80032B50(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::core_al_main_bus_param(lift_arg<P<void>>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<s32>(ctx->r6)));   // (native override: the original is game::orig::al_main_bus_param)
}

extern "C" void func_80032B80(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::caa_al_resample_pull(lift_arg<P<void>>(ctx->r4), lift_arg<P<u16>>(ctx->r5), lift_arg<s32>(ctx->r6), lift_arg<s32>((u32)*P<u32>((u32)ctx->r29 + 16))));   // (native override: the original is game::orig::al_resample_pull)
}

extern "C" void func_80032D6C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::glc_al_resample_param(lift_arg<P<void>>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<s32>(ctx->r6)));   // (native override: the original is game::orig::al_resample_param)
}

extern "C" void func_80032E30(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::htm_al_fx_pull(ctx, lift_arg<P<void>>(ctx->r4), lift_arg<s32>(ctx->r6), lift_arg<s32>((u32)*P<u32>((u32)ctx->r29 + 16))));   // (native override: the original is game::orig::al_fx_pull)
}

extern "C" void func_800331A4(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::sh_al_fx_param(lift_arg<P<s32>>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<s32>(ctx->r6)));   // (native override: the original is game::orig::al_fx_param)
}

extern "C" void func_800331B8(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = (gpr)(int64_t)(s32)native::maf_al_fx_param_hdl(lift_arg<P<void>>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<P<s32>>(ctx->r6));   // (native override: the original is game::orig::al_fx_param_hdl)
}

extern "C" void func_800333A8(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<P<void>>(native::agm_fx_load_output_buffer(lift_arg<P<void>>(ctx->r4), lift_arg<P<void>>(ctx->r5), lift_arg<s32>(ctx->r6), lift_arg<s32>(ctx->r7), lift_arg<s32>((u32)*P<u32>((u32)ctx->r29 + 16))));   // (native override: the original is game::orig::fx_load_output_buffer)
}

extern "C" void func_800335C0(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<P<void>>(native::ama_fx_load_buffer(lift_arg<P<void>>(ctx->r4), lift_arg<u32>(ctx->r5), lift_arg<s32>(ctx->r6), lift_arg<s32>(ctx->r7), lift_arg<P<void>>((u32)*P<u32>((u32)ctx->r29 + 16))));   // (native override: the original is game::orig::fx_load_buffer)
}

extern "C" void func_80033730(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<P<void>>(native::ssd_fx_save_buffer(lift_arg<P<void>>(ctx->r4), lift_arg<u32>(ctx->r5), lift_arg<s32>(ctx->r6), lift_arg<s32>(ctx->r7), lift_arg<P<void>>((u32)*P<u32>((u32)ctx->r29 + 16))));   // (native override: the original is game::orig::fx_save_buffer)
}

extern "C" void func_800338A0(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<P<void>>(native::gta_fx_filter_buffer(lift_arg<P<void>>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<s32>(ctx->r6), lift_arg<P<void>>(ctx->r7)));   // (native override: the original is game::orig::fx_filter_buffer)
}

extern "C" void func_8003393C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->f0.fl = native::eng_fx_mod_func(lift_arg<P<void>>(ctx->r4), lift_arg<s32>(ctx->r5));   // (native override: the original is game::orig::fx_mod_func)
}

extern "C" void func_800339D0(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::pmc_al_save_pull(ctx, lift_arg<P<void>>(ctx->r4), lift_arg<s32>(ctx->r6), lift_arg<s32>((u32)*P<u32>((u32)ctx->r29 + 16))));   // (native override: the original is game::orig::al_save_pull)
}

extern "C" void func_80033A78(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::misc_al_save_param(lift_arg<P<void>>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<s32>(ctx->r6)));   // (native override: the original is game::orig::al_save_param)
}

extern "C" void func_80033AA0(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::misc_al_init(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5));   // (native override: the original is game::orig::al_init)
}

extern "C" void func_80033ACC(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::misc_al_close(lift_arg<s32>(ctx->r4));   // (native override: the original is game::orig::al_close)
}

extern "C" void func_80033AFC(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::core_al_link(lift_arg<P<void>>(ctx->r4), lift_arg<P<P<void>>>(ctx->r5));   // (native override: the original is game::orig::al_link)
}

extern "C" void func_80033B1C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::menu_unlink_from_list(lift_arg<P<void>>(ctx->r4));   // (native override: the original is game::orig::unlink_from_list)
}

extern "C" void func_80033B50(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::aud_start_sound_heap(lift_arg<P<void>>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<s32>(ctx->r6));   // (native override: the original is game::orig::start_sound_heap)
}

extern "C" void func_80033B90(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = (gpr)(int64_t)(s32)native::mem_al_heap_alloc(lift_arg<P<void>>(ctx->r6), lift_arg<s32>(ctx->r7), lift_arg<s32>((u32)*P<u32>((u32)ctx->r29 + 16)));   // (native override: the original is game::orig::al_heap_alloc)
}

extern "C" void func_80033BE0(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::gta_al_copy(lift_arg<P<u8>>(ctx->r4), lift_arg<P<u8>>(ctx->r5), lift_arg<s32>(ctx->r6));   // (native override: the original is game::orig::al_copy)
}

extern "C" void func_80033C20(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::caa_al_syn_new(lift_arg<P<void>>(ctx->r4), lift_arg<P<void>>(ctx->r5));   // (native override: the original is game::orig::al_syn_new)
}

extern "C" void func_80033EEC(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::maf_al_audio_frame(lift_arg<P<void>>(ctx->r4), lift_arg<P<s32>>(ctx->r5), lift_arg<s32>(ctx->r6), lift_arg<s32>(ctx->r7)));   // (native override: the original is game::orig::al_audio_frame)
}

extern "C" void func_8003409C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<P<M2C_UNK>>(native::core_alloc_param());   // (native override: the original is game::orig::alloc_param)
}

extern "C" void func_800340C8(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::sh_free_param(lift_arg<P<M2C_UNK>>(ctx->r4));   // (native override: the original is game::orig::free_param)
}

extern "C" void func_800340E0(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::menu_move_all_to_free_list(lift_arg<P<void>>(ctx->r4));   // (native override: the original is game::orig::move_all_to_free_list)
}

extern "C" void func_80034134(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::aud_free_physical_voice(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5));   // (native override: the original is game::orig::free_physical_voice)
}

extern "C" void func_80034174(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::util_time_to_samples_no_round(lift_arg<P<void>>(ctx->r4), lift_arg<s32>(ctx->r5)));   // (native override: the original is game::orig::time_to_samples_no_round)
}

extern "C" void func_800341BC(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::util_time_to_samples(lift_arg<P<void>>(ctx->r4), lift_arg<s32>(ctx->r5)));   // (native override: the original is game::orig::time_to_samples)
}

extern "C" void func_80034208(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::eng_next_sample_time(lift_arg<P<void>>(ctx->r4), lift_arg<P<P<void>>>(ctx->r5)));   // (native override: the original is game::orig::next_sample_time)
}

extern "C" void func_80034260(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::util_al_syn_delete(lift_arg<P<s32>>(ctx->r4));   // (native override: the original is game::orig::al_syn_delete)
}

extern "C" void func_80034270(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::eng_al_syn_alloc_fx(lift_arg<P<void>>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<s32>(ctx->r6), lift_arg<s32>(ctx->r7)));   // (native override: the original is game::orig::al_syn_alloc_fx)
}

extern "C" void func_800346B4(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::hfs_cont_pack_read_data();   // (native override: the original is game::orig::cont_pack_read_data)
}

extern "C" void func_8003490C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::brc_cont_get_init_data(lift_arg<P<s8>>(ctx->r4), lift_arg<P<s16>>(ctx->r5));   // (native override: the original is game::orig::cont_get_init_data)
}

extern "C" void func_800349C0(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::hfs_cont_pack_request_data(lift_arg<s32>(ctx->r4));   // (native override: the original is game::orig::cont_pack_request_data)
}

extern "C" void func_80034A80(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::core_cont_set_channels(lift_arg<s32>(ctx->r4)));   // (native override: the original is game::orig::cont_set_channels)
}

extern "C" void func_80034B40(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->f0.fl = native::math_sqrtf(ctx->f12.fl);   // (native override: the original is game::orig::square_root)
}

extern "C" void func_80034EF0(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->f0.fl = native::math_cosf(ctx->f12.fl);   // (native override: the original is game::orig::cosine)
}

extern "C" void func_80035750(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::math_gu_ortho_f(lift_arg<s32>(ctx->r4), __builtin_bit_cast(f32, (u32)ctx->r5), __builtin_bit_cast(f32, (u32)ctx->r6), __builtin_bit_cast(f32, (u32)ctx->r7), __builtin_bit_cast(f32, (u32)*P<u32>((u32)ctx->r29 + 16)), __builtin_bit_cast(f32, (u32)*P<u32>((u32)ctx->r29 + 20)), __builtin_bit_cast(f32, (u32)*P<u32>((u32)ctx->r29 + 24)), __builtin_bit_cast(f32, (u32)*P<u32>((u32)ctx->r29 + 28)));   // (native override: the original is game::orig::gu_ortho_f)
}

extern "C" void func_80035880(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::math_gu_ortho(lift_arg<s32>(ctx->r4), __builtin_bit_cast(f32, (u32)ctx->r5), __builtin_bit_cast(f32, (u32)ctx->r6), __builtin_bit_cast(f32, (u32)ctx->r7), __builtin_bit_cast(f32, (u32)*P<u32>((u32)ctx->r29 + 16)), __builtin_bit_cast(f32, (u32)*P<u32>((u32)ctx->r29 + 20)), __builtin_bit_cast(f32, (u32)*P<u32>((u32)ctx->r29 + 24)), __builtin_bit_cast(f32, (u32)*P<u32>((u32)ctx->r29 + 28)));   // (native override: the original is game::orig::gu_ortho)
}

extern "C" void func_800359D0(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::math_gu_perspective_f(lift_arg<s32>(ctx->r4), lift_arg<P<s16>>(ctx->r5), __builtin_bit_cast(f32, (u32)ctx->r6), __builtin_bit_cast(f32, (u32)ctx->r7), __builtin_bit_cast(f32, (u32)*P<u32>((u32)ctx->r29 + 16)), __builtin_bit_cast(f32, (u32)*P<u32>((u32)ctx->r29 + 20)), __builtin_bit_cast(f32, (u32)*P<u32>((u32)ctx->r29 + 24)));   // (native override: the original is game::orig::gu_perspective_f)
}

extern "C" void func_80035B80(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::math_gu_perspective(lift_arg<s32>(ctx->r4), lift_arg<P<s16>>(ctx->r5), __builtin_bit_cast(f32, (u32)ctx->r6), __builtin_bit_cast(f32, (u32)ctx->r7), __builtin_bit_cast(f32, (u32)*P<u32>((u32)ctx->r29 + 16)), __builtin_bit_cast(f32, (u32)*P<u32>((u32)ctx->r29 + 20)), __builtin_bit_cast(f32, (u32)*P<u32>((u32)ctx->r29 + 24)));   // (native override: the original is game::orig::gu_perspective)
}

extern "C" void func_80035D50(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::math_gu_position_f(lift_arg<P<void>>(ctx->r4), __builtin_bit_cast(f32, (u32)ctx->r5), __builtin_bit_cast(f32, (u32)ctx->r6), __builtin_bit_cast(f32, (u32)ctx->r7), __builtin_bit_cast(f32, (u32)*P<u32>((u32)ctx->r29 + 16)), __builtin_bit_cast(f32, (u32)*P<u32>((u32)ctx->r29 + 20)), __builtin_bit_cast(f32, (u32)*P<u32>((u32)ctx->r29 + 24)), __builtin_bit_cast(f32, (u32)*P<u32>((u32)ctx->r29 + 28)));   // (native override: the original is game::orig::gu_position_f)
}

extern "C" void func_80035F28(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::math_gu_position(lift_arg<s32>(ctx->r4), __builtin_bit_cast(f32, (u32)ctx->r5), __builtin_bit_cast(f32, (u32)ctx->r6), __builtin_bit_cast(f32, (u32)ctx->r7), __builtin_bit_cast(f32, (u32)*P<u32>((u32)ctx->r29 + 16)), __builtin_bit_cast(f32, (u32)*P<u32>((u32)ctx->r29 + 20)), __builtin_bit_cast(f32, (u32)*P<u32>((u32)ctx->r29 + 24)), __builtin_bit_cast(f32, (u32)*P<u32>((u32)ctx->r29 + 28)));   // (native override: the original is game::orig::gu_position)
}

extern "C" void func_80036110(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = (gpr)(int64_t)(s32)native::math_next_random();   // (native override: the original is game::orig::next_random_number)
}

extern "C" void func_80036140(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::math_gu_rotate_rpy_f(lift_arg<s32>(ctx->r4), __builtin_bit_cast(f32, (u32)ctx->r5), __builtin_bit_cast(f32, (u32)ctx->r6), __builtin_bit_cast(f32, (u32)ctx->r7));   // (native override: the original is game::orig::gu_rotate_rpy_f)
}

extern "C" void func_800362C8(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::math_gu_rotate_rpy(lift_arg<s32>(ctx->r4), __builtin_bit_cast(f32, (u32)ctx->r5), __builtin_bit_cast(f32, (u32)ctx->r6), __builtin_bit_cast(f32, (u32)ctx->r7));   // (native override: the original is game::orig::gu_rotate_rpy)
}

extern "C" void func_80036460(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->f0.fl = native::math_sinf(ctx->f12.fl);   // (native override: the original is game::orig::sine)
}

extern "C" void func_80036600(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::gcf_compare_bytes(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<s32>(ctx->r6)));   // (native override: the original is game::orig::compare_bytes)
}

extern "C" void func_80036710(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::mem_copy_memory(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<s32>(ctx->r6)));   // (native override: the original is game::orig::copy_memory)
}

extern "C" void func_80036A30(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::mem_zero_bytes(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5));   // (native override: the original is game::orig::zero_bytes)
}

extern "C" void func_80036AD0(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::eng_format_string(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<s32>(ctx->r6), lift_arg<s32>(ctx->r7)));   // (native override: the original is game::orig::format_string)
}

extern "C" void func_80036B28(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::misc_sprintf_output(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<s32>(ctx->r6)));   // (native override: the original is game::orig::sprintf_output)
}

extern "C" void func_80037340(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::misc_si_create_access_queue();   // (native override: the original is game::orig::si_create_access_queue)
}

extern "C" void func_80037394(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::core_si_get_access();   // (native override: the original is game::orig::si_get_access)
}

extern "C" void func_80037400(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::sh_si_release_access();   // (native override: the original is game::orig::si_release_access)
}

extern "C" void func_80037430(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::tfs_cont_address_crc(lift_arg<s32>(ctx->r4)));   // (native override: the original is game::orig::cont_address_crc)
}

extern "C" void func_8003749C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::pmc_cont_data_crc(lift_arg<P<u8>>(ctx->r4)));   // (native override: the original is game::orig::cont_data_crc)
}

extern "C" void func_80037800(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::chs_dequeue_thread(lift_arg<P<s32>>(ctx->r4), lift_arg<s32>(ctx->r5));   // (native override: the original is game::orig::dequeue_thread)
}

extern "C" void func_80037840(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::misc_yield_thread();   // (native override: the original is game::orig::yield_thread)
}

extern "C" void func_80037920(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::agm_set_timer(lift_arg<P<void>>(ctx->r4), lift_arg<s32>(ctx->r6), lift_arg<s32>(ctx->r7), lift_arg<s32>((u32)*P<u32>((u32)ctx->r29 + 16)), lift_arg<s32>((u32)*P<u32>((u32)ctx->r29 + 20)), lift_arg<s32>((u32)*P<u32>((u32)ctx->r29 + 24)), lift_arg<s32>((u32)*P<u32>((u32)ctx->r29 + 28))));   // (native override: the original is game::orig::set_timer)
}

extern "C" void func_80037A50(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::eng_timer_services_init();   // (native override: the original is game::orig::timer_services_init)
}

extern "C" void func_80037AA4(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::ssd_timer_interrupt();   // (native override: the original is game::orig::timer_interrupt)
}

extern "C" void func_80037BE0(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::misc_set_timer_intr(lift_arg<s32>(ctx->r4), lift_arg<u32>(ctx->r5));   // (native override: the original is game::orig::set_timer_intr)
}

extern "C" void func_80037C60(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<u32>(native::agm_insert_timer(lift_arg<P<M2C_UNK>>(ctx->r4)));   // (native override: the original is game::orig::insert_timer)
}

extern "C" void func_800384B0(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::maf_vi_swap_context();   // (native override: the original is game::orig::vi_swap_context)
}

extern "C" void func_80038820(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::math_mtx_identity(lift_arg<P<void>>(ctx->r4));   // (native override: the original is game::orig::make_identity_matrix)
}

extern "C" void func_80038880(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    // [port addition] what the port runs at the start of its translated func_80038880 (before its first instruction):
    /* [wcw fix] 60Hz: func_80038880 is guMtxF2L. Move the matrix hook's entry from the float
       source (a0) to the fixed-point destination (a1) that gSPForceMatrix uploads. */
    wcw_interp_forward_local_matrix((uint32_t)ctx->r4, (uint32_t)ctx->r5);
    game::gu_mtx_float_to_fixed(lift_arg<P<void>>(ctx->r4), lift_arg<P<void>>(ctx->r5));
}

extern "C" void func_80038900(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::math_mtx_cat_f(lift_arg<P<void>>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<P<void>>(ctx->r6));   // (native override: the original is game::orig::gu_mtx_cat_f)
}

extern "C" void func_80038A00(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::math_mtx_scale(lift_arg<P<void>>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<s32>(ctx->r6), lift_arg<s32>(ctx->r7));   // (native override: the original is game::orig::make_scale_matrix)
}

extern "C" void func_80038A60(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::math_gu_normalize(lift_arg<P<f32>>(ctx->r4), lift_arg<P<f32>>(ctx->r5), lift_arg<P<f32>>(ctx->r6));   // (native override: the original is game::orig::gu_normalize)
}

extern "C" void func_80038AC0(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::math_mtx_translate(lift_arg<P<void>>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<s32>(ctx->r6), lift_arg<s32>(ctx->r7));   // (native override: the original is game::orig::make_translation_matrix)
}

extern "C" void func_80038B20(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::math_mtx_transform_point(lift_arg<P<void>>(ctx->r4), __builtin_bit_cast(f32, (u32)ctx->r5), __builtin_bit_cast(f32, (u32)ctx->r6), __builtin_bit_cast(f32, (u32)ctx->r7), lift_arg<P<f32>>((u32)*P<u32>((u32)ctx->r29 + 16)), lift_arg<P<f32>>((u32)*P<u32>((u32)ctx->r29 + 20)), lift_arg<P<f32>>((u32)*P<u32>((u32)ctx->r29 + 24)));   // (native override: the original is game::orig::transform_point)
}

extern "C" void func_80038BD0(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::caa_gb_pak_init(lift_arg<s32>(ctx->r4), lift_arg<P<void>>(ctx->r5), lift_arg<s32>(ctx->r6)));   // (native override: the original is game::orig::gb_pak_init)
}

extern "C" void func_80038DD0(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::gam_gb_pak_get_status(lift_arg<P<void>>(ctx->r4), lift_arg<P<u8>>(ctx->r5)));   // (native override: the original is game::orig::gb_pak_get_status)
}

extern "C" void func_80038EF0(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::hfs_gb_pak_power(lift_arg<P<void>>(ctx->r4), lift_arg<s32>(ctx->r5)));   // (native override: the original is game::orig::gb_pak_power)
}

extern "C" void func_80039010(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::gcf_gb_pak_read_write(lift_arg<P<void>>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<s32>(ctx->r6), lift_arg<s32>(ctx->r7), lift_arg<u16>((u32)*P<u32>((u32)ctx->r29 + 16))));   // (native override: the original is game::orig::gb_pak_read_write)
}

extern "C" void func_800391F0(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::gcf_gb_pak_read_id(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<s32>(ctx->r6)));   // (native override: the original is game::orig::gb_pak_read_id)
}

extern "C" void func_80039430(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::gce_gb_pak_check_connector(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5)));   // (native override: the original is game::orig::gb_pak_check_connector)
}

extern "C" void func_80039C20(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::gwm_pfs_allocate_file(lift_arg<s32>(ctx->r4), lift_arg<u32>(ctx->r5), lift_arg<s32>(ctx->r6), lift_arg<s32>(ctx->r7), lift_arg<s32>((u32)*P<u32>((u32)ctx->r29 + 16)), lift_arg<s32>((u32)*P<u32>((u32)ctx->r29 + 20)), lift_arg<s32>((u32)*P<u32>((u32)ctx->r29 + 24))));   // (native override: the original is game::orig::pfs_allocate_file)
}

extern "C" void func_80039F2C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::agm_pfs_declare_pages(lift_arg<P<void>>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<s32>(ctx->r6), lift_arg<P<s32>>(ctx->r7), lift_arg<u8>((u32)*P<u32>((u32)ctx->r29 + 16)), lift_arg<P<s32>>((u32)*P<u32>((u32)ctx->r29 + 20)), lift_arg<P<s32>>((u32)*P<u32>((u32)ctx->r29 + 24))));   // (native override: the original is game::orig::pfs_declare_pages)
}

extern "C" void func_8003A050(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::ama_pfs_delete_file(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<s32>(ctx->r6), lift_arg<s32>(ctx->r7), lift_arg<s32>((u32)*P<u32>((u32)ctx->r29 + 16))));   // (native override: the original is game::orig::pfs_delete_file)
}

extern "C" void func_8003A1FC(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::eng_pfs_release_pages(lift_arg<P<void>>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<s32>(ctx->r6), lift_arg<s32>(ctx->r7), lift_arg<P<u16>>((u32)*P<u32>((u32)ctx->r29 + 16))));   // (native override: the original is game::orig::pfs_release_pages)
}

extern "C" void func_8003A6B0(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::gea_pfs_file_state(lift_arg<P<void>>(ctx->r4), lift_arg<u32>(ctx->r5), lift_arg<P<void>>(ctx->r6)));   // (native override: the original is game::orig::pfs_file_state)
}

extern "C" void func_8003A850(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::maf_pfs_find_file(lift_arg<P<void>>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<s32>(ctx->r6), lift_arg<P<u8>>(ctx->r7), lift_arg<P<u8>>((u32)*P<u32>((u32)ctx->r29 + 16)), lift_arg<P<s32>>((u32)*P<u32>((u32)ctx->r29 + 20))));   // (native override: the original is game::orig::pfs_find_file)
}

extern "C" void func_8003AA10(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::ama_pfs_is_plug(lift_arg<s32>(ctx->r4), lift_arg<P<s8>>(ctx->r5)));   // (native override: the original is game::orig::pfs_is_plug)
}

extern "C" void func_8003AB8C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::pmc_pfs_request_data(lift_arg<s32>(ctx->r4));   // (native override: the original is game::orig::pfs_request_data)
}

extern "C" void func_8003AC30(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::pmc_pfs_get_init_data(lift_arg<P<s8>>(ctx->r4), lift_arg<P<s16>>(ctx->r5));   // (native override: the original is game::orig::pfs_get_init_data)
}

extern "C" void func_8003ACF0(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::ssd_pfs_free_blocks(lift_arg<P<void>>(ctx->r4), lift_arg<P<s32>>(ctx->r5)));   // (native override: the original is game::orig::pfs_free_blocks)
}

extern "C" void func_8003AE00(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::sls_pfs_num_files(lift_arg<P<void>>(ctx->r4), lift_arg<P<s32>>(ctx->r5), lift_arg<P<s32>>(ctx->r6)));   // (native override: the original is game::orig::pfs_num_files)
}

extern "C" void func_8003AF00(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::gcf_pfs_init_pak(lift_arg<s32>(ctx->r4), lift_arg<P<void>>(ctx->r5), lift_arg<s32>(ctx->r6)));   // (native override: the original is game::orig::pfs_init_pak)
}

extern "C" void func_8003B0F8(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = (gpr)(int64_t)(s32)native::hfs_pfs_check_ram_area(lift_arg<s32>(ctx->r4));   // (native override: the original is game::orig::pfs_check_ram_area)
}

extern "C" void func_8003B1D0(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::gta_pfs_repair_id(lift_arg<P<s32>>(ctx->r4)));   // (native override: the original is game::orig::pfs_repair_id)
}

extern "C" void func_8003B320(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::brc_pfs_request_one_channel(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5));   // (native override: the original is game::orig::pfs_request_one_channel)
}

extern "C" void func_8003B3B4(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::tfs_read_cont_status_reply(lift_arg<s32>(ctx->r4), lift_arg<P<void>>(ctx->r5));   // (native override: the original is game::orig::read_cont_status_reply)
}

extern "C" void func_8003B440(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = (gpr)(int64_t)(s32)native::qcs_pfs_select_bank(lift_arg<P<void>>(ctx->r4), lift_arg<s32>(ctx->r5));   // (native override: the original is game::orig::pfs_select_bank)
}

extern "C" void func_8003B4B0(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::eng_sum_bytes(lift_arg<P<u8>>(ctx->r4), lift_arg<s32>(ctx->r5)));   // (native override: the original is game::orig::sum_bytes)
}

extern "C" void func_8003B4E4(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::mem_pfs_id_checksum(lift_arg<P<u16>>(ctx->r4), lift_arg<P<u16>>(ctx->r5), lift_arg<P<u16>>(ctx->r6)));   // (native override: the original is game::orig::pfs_id_checksum)
}

extern "C" void func_8003B528(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::gwm_pfs_repair_pack_id(lift_arg<P<void>>(ctx->r4), lift_arg<P<void>>(ctx->r5), lift_arg<P<u16>>(ctx->r6)));   // (native override: the original is game::orig::pfs_repair_pack_id)
}

extern "C" void func_8003B814(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::gam_pfs_check_pack_id(lift_arg<P<void>>(ctx->r4), lift_arg<s32>(ctx->r5)));   // (native override: the original is game::orig::pfs_check_pack_id)
}

extern "C" void func_8003B978(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::gam_pfs_get_id(lift_arg<P<void>>(ctx->r4)));   // (native override: the original is game::orig::pfs_get_id)
}

extern "C" void func_8003BB44(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::sls_pfs_check_id(lift_arg<P<void>>(ctx->r4)));   // (native override: the original is game::orig::pfs_check_id)
}

extern "C" void func_8003BBFC(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::maf_pfs_rw_inode(lift_arg<P<void>>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<s32>(ctx->r6), lift_arg<u32>(ctx->r7)));   // (native override: the original is game::orig::pfs_rw_inode)
}

extern "C" void func_8003BF40(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::gcf_cont_ram_read(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<s32>(ctx->r6), lift_arg<s32>(ctx->r7)));   // (native override: the original is game::orig::cont_ram_read)
}

extern "C" void func_8003C130(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::gcf_cont_ram_write(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<s32>(ctx->r6), lift_arg<s32>(ctx->r7), lift_arg<s32>((u32)*P<u32>((u32)ctx->r29 + 16))));   // (native override: the original is game::orig::cont_ram_write)
}

extern "C" void func_8003C3A0(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::sh_after_pre_nmi();   // (native override: the original is game::orig::after_pre_nmi)
}

extern "C" void func_8003C3C0(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::qcs_pi_copy_bus_timings();   // (native override: the original is game::orig::pi_copy_bus_timings)
}

extern "C" void func_8003C750(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::util_empty_8003C750();   // (native override: the original is game::orig::empty_8003C750)
}

extern "C" void func_8003CEE4(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::eng_enqueue_thread(lift_arg<P<M2C_UNK>>(ctx->r4), lift_arg<P<M2C_UNK>>(ctx->r5));   // (native override: the original is game::orig::enqueue_thread)
}

extern "C" void func_8003CF2C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::misc_pop_thread(lift_arg<P<s32>>(ctx->r4)));   // (native override: the original is game::orig::pop_thread)
}

extern "C" void func_8003CF3C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::util_empty_8003CF3C();   // (native override: the original is game::orig::empty_8003CF3C)
}

extern "C" void func_8003D0D0(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::misc_set_global_int_mask(lift_arg<s32>(ctx->r4));   // (native override: the original is game::orig::set_global_int_mask)
}

extern "C" void func_8003D110(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::misc_reset_global_int_mask(lift_arg<s32>(ctx->r4));   // (native override: the original is game::orig::reset_global_int_mask)
}

extern "C" void func_8003D160(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::qcs_pi_raw_start_dma(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<s32>(ctx->r6), lift_arg<s32>(ctx->r7)));   // (native override: the original is game::orig::pi_raw_start_dma)
}

extern "C" void func_8003D230(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::misc_pi_get_command_queue());   // (native override: the original is game::orig::pi_get_command_queue)
}

extern "C" void func_8003D250(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::ssd_epi_raw_read_io(lift_arg<P<void>>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<P<s32>>(ctx->r6)));   // (native override: the original is game::orig::epi_raw_read_io)
}

extern "C" void func_8003D3C0(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::ssd_epi_raw_write_io(lift_arg<P<void>>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<s32>(ctx->r6)));   // (native override: the original is game::orig::epi_raw_write_io)
}

extern "C" void func_8003D530(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::core_epi_write_io(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<s32>(ctx->r6)));   // (native override: the original is game::orig::epi_write_io)
}

extern "C" void func_8003D590(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::core_epi_read_io(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<s32>(ctx->r6)));   // (native override: the original is game::orig::epi_read_io)
}

extern "C" void func_8003D5F0(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::core_epi_link_handle(lift_arg<P<M2C_UNK>>(ctx->r4)));   // (native override: the original is game::orig::epi_link_handle)
}

extern "C" void func_8003D640(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::misc_times_64_or_128(lift_arg<s32>(ctx->r4)));   // (native override: the original is game::orig::times_64_or_128)
}

extern "C" void func_8003D760(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::aud_sound_chip_queue_full());   // (native override: the original is game::orig::sound_chip_queue_full)
}

extern "C" void func_8003D780(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<P<u8>>(native::gta_find_character(lift_arg<P<u8>>(ctx->r4), lift_arg<s32>(ctx->r5)));   // (native override: the original is game::orig::find_character)
}

extern "C" void func_8003D7C0(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::str_length(lift_arg<P<s8>>(ctx->r4)));   // (native override: the original is game::orig::string_length)
}

extern "C" void func_8003D7E4(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<P<u8>>(native::mem_copy_bytes(lift_arg<P<u8>>(ctx->r4), lift_arg<P<u8>>(ctx->r5), lift_arg<s32>(ctx->r6)));   // (native override: the original is game::orig::copy_bytes)
}

extern "C" void func_8003D810(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::glb_printf_engine(ctx, lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<s32>(ctx->r6), lift_arg<s32>(ctx->r7)));   // (native override: the original is game::orig::printf_engine)
}

extern "C" void func_8003DD90(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::gce_printf_put_field(lift_arg<P<void>>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<s32>(ctx->r6), lift_arg<s32>(ctx->r7));   // (native override: the original is game::orig::printf_put_field)
}

extern "C" void func_8003E2D0(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::util_signal_processor_busy());   // (native override: the original is game::orig::signal_processor_busy)
}

extern "C" void func_8003E2F0(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::util_signal_processor_status());   // (native override: the original is game::orig::signal_processor_status)
}

extern "C" void func_8003E300(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::util_set_signal_processor_status(lift_arg<s32>(ctx->r4));   // (native override: the original is game::orig::set_signal_processor_status)
}

extern "C" void func_8003E310(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::sh_set_signal_processor_start(lift_arg<s32>(ctx->r4)));   // (native override: the original is game::orig::set_signal_processor_start)
}

extern "C" void func_8003E340(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::gta_sp_raw_start_dma(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<s32>(ctx->r6), lift_arg<s32>(ctx->r7)));   // (native override: the original is game::orig::sp_raw_start_dma)
}

extern "C" void func_8003E3D0(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::core_si_raw_read_io(lift_arg<s32>(ctx->r4), lift_arg<P<s32>>(ctx->r5)));   // (native override: the original is game::orig::si_raw_read_io)
}

extern "C" void func_8003E420(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::core_si_raw_write_io(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5)));   // (native override: the original is game::orig::si_raw_write_io)
}

extern "C" void func_8003E600(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::brc_vi_init();   // (native override: the original is game::orig::vi_init)
}

extern "C" void func_8003E710(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::util_vi_get_next_context());   // (native override: the original is game::orig::vi_get_next_context)
}

extern "C" void func_8003E720(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::pmc_gb_pak_set_bank(lift_arg<P<void>>(ctx->r4), lift_arg<s32>(ctx->r5)));   // (native override: the original is game::orig::gb_pak_set_bank)
}

extern "C" void func_8003E7E0(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::gce_pfs_checker(lift_arg<s32>(ctx->r4)));   // (native override: the original is game::orig::pfs_checker)
}

extern "C" void func_8003EC40(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::ama_pfs_corrupted_init(lift_arg<P<void>>(ctx->r4), lift_arg<P<void>>(ctx->r5)));   // (native override: the original is game::orig::pfs_corrupted_init)
}

extern "C" void func_8003ED98(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::glc_pfs_corrupted(lift_arg<P<void>>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<P<void>>(ctx->r6)));   // (native override: the original is game::orig::pfs_corrupted)
}

extern "C" void func_8003F150(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::gwm_format_double_for_printf(lift_arg<P<void>>(ctx->r4), lift_arg<s32>(ctx->r5));   // (native override: the original is game::orig::format_double_for_printf)
}

extern "C" void func_8003F59C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::chs_split_double_exponent(lift_arg<P<s16>>(ctx->r4), lift_arg<P<void>>(ctx->r5)));   // (native override: the original is game::orig::split_double_exponent)
}

extern "C" void func_8003F634(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::gwm_printf_gen_ld(lift_arg<P<void>>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<P<u8>>(ctx->r6), lift_arg<s32>(ctx->r7), lift_arg<s32>((u32)*P<u32>((u32)ctx->r29 + 16)));   // (native override: the original is game::orig::printf_gen_ld)
}

extern "C" void func_8003FC00(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::gta_long_divide(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<s32>(ctx->r6));   // (native override: the original is game::orig::long_divide)
}

extern "C" void func_8003FC84(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::ssd_long_long_divide(lift_arg<P<void>>(ctx->r4), lift_arg<s32>(ctx->r6), lift_arg<s32>(ctx->r7), lift_arg<s32>((u32)*P<u32>((u32)ctx->r29 + 16)), lift_arg<s32>((u32)*P<u32>((u32)ctx->r29 + 20))));   // (native override: the original is game::orig::long_long_divide)
}

extern "C" void func_8003FDC4(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::util_multiply_64_top_half(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<s32>(ctx->r6), lift_arg<s32>(ctx->r7)));   // (native override: the original is game::orig::multiply_64_top_half)
}

extern "C" void func_8003FDF8(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::glc_udiv64_shift_subtract(lift_arg<u32>(ctx->r4), lift_arg<u32>(ctx->r5), lift_arg<u32>(ctx->r6), lift_arg<u32>(ctx->r7));   // (native override: the original is game::orig::udiv64_shift_subtract)
}

extern "C" void func_80040190(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<u32>(native::pmc_float_to_s64(ctx, ctx->f12.fl));   // (native override: the original is game::orig::float_to_s64)
}

extern "C" void func_80040280(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->f0.fl = native::brc_s64_to_float(lift_arg<u32>(ctx->r4), lift_arg<u32>(ctx->r5), lift_arg<s32>(ctx->r6));   // (native override: the original is game::orig::s64_to_float)
}

extern "C" void func_800D9960(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::wrs_run_match_overlay();   // (native override: the original is game::orig::run_match_overlay)
}

extern "C" void func_800D9960_ovl_a(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::ovl_front_end_overlay_entry();   // (native override: the original is game::orig::front_end_overlay_entry)
}

extern "C" void func_800D997C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::wrs_run_front_end();   // (native override: the original is game::orig::run_front_end)
}

extern "C" void func_800D9990(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::gce_run_match();   // (native override: the original is game::orig::run_match)
}

extern "C" void func_800D9A10(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::core_set_flag_bit(lift_arg<u32>(ctx->r4));   // (native override: the original is game::orig::set_flag_bit)
}

extern "C" void func_800D9A5C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::core_flag_bit_set(lift_arg<u32>(ctx->r4)));   // (native override: the original is game::orig::flag_bit_set)
}

extern "C" void func_800D9AB0_ovl_a(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::ovl_item_unlock_state(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<s32>(ctx->r6)));   // (native override: the original is game::orig::item_unlock_state)
}

extern "C" void func_800D9CC0(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::menu_load_item_list_file(lift_arg<s32>(ctx->r4));   // (native override: the original is game::orig::load_item_list_file)
}

extern "C" void func_800D9D34(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::util_clear_flag_bit(lift_arg<u32>(ctx->r4));   // (native override: the original is game::orig::clear_flag_bit)
}

extern "C" void func_800D9D84(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::util_clear_flag_bits();   // (native override: the original is game::orig::clear_flag_bits)
}

extern "C" void func_800D9DA8(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::core_set_all_flag_bits();   // (native override: the original is game::orig::set_all_flag_bits)
}

extern "C" void func_800D9DD0(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::misc_short_delay();   // (native override: the original is game::orig::short_delay)
}

extern "C" void func_800D9DE8(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::maf_list_unlocked_items(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<P<s16>>(ctx->r6)));   // (native override: the original is game::orig::list_unlocked_items)
}

extern "C" void func_800DA078(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::sh_front_end_load_settings();   // (native override: the original is game::orig::front_end_load_settings)
}

extern "C" void func_800DA094(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::sh_front_end_store_settings();   // (native override: the original is game::orig::front_end_store_settings)
}

extern "C" void func_800DA0B0(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::lkd_start_front_end();   // (native override: the original is game::orig::start_front_end)
}

extern "C" void func_800DA26C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::lkd_close_front_end();   // (native override: the original is game::orig::close_front_end)
}

extern "C" void func_800DA2EC(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::tfs_set_up_front_end_models();   // (native override: the original is game::orig::set_up_front_end_models)
}

extern "C" void func_800DA2F0(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::sh_request_area_change(lift_arg<s32>(ctx->r4));   // (native override: the original is game::orig::request_area_change)
}

extern "C" void func_800DA310(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::gea_draw_pause_shade(lift_arg<P<P<s32>>>(ctx->r4), lift_arg<s32>(ctx->r5)));   // (native override: the original is game::orig::draw_pause_shade)
}

extern "C" void func_800DA388(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::gta_free_models_after_front_end();   // (native override: the original is game::orig::free_models_after_front_end)
}

extern "C" void func_800DA3F4(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::qcs_average_model_depth());   // (native override: the original is game::orig::average_model_depth)
}

extern "C" void func_800DA4DC(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::brc_wait_graphics_count_frames());   // (native override: the original is game::orig::wait_graphics_count_frames)
}

extern "C" void func_800DA568(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::agm_draw_front_end_frame();   // (native override: the original is game::orig::draw_front_end_frame)
}

extern "C" void func_800DA630(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::misc_draw_pause_picture(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<s32>(ctx->r6));   // (native override: the original is game::orig::draw_pause_picture)
}

extern "C" void func_800DA6B4(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::mn_draw_pause_cursor(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5));   // (native override: the original is game::orig::draw_pause_cursor)
}

extern "C" void func_800DA6D8(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::aud_set_volume_clamped(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5));   // (native override: the original is game::orig::set_sound_volume_clamped)
}

extern "C" void func_800DA710(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::chs_set_menu_ambience_volume(lift_arg<s32>(ctx->r4)));   // (native override: the original is game::orig::set_menu_ambience_volume)
}

extern "C" void func_800DA720(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::maf_draw_pause_menu(lift_arg<P<P<s32>>>(ctx->r4), lift_arg<s32>(ctx->r5)));   // (native override: the original is game::orig::draw_pause_menu)
}

extern "C" void func_800DA7A4(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::ctrl_merge_front_end(lift_arg<s32>(ctx->r4));   // (native override: the original is game::orig::merge_front_end_controllers)
}

extern "C" void func_800DA90C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::ctrl_read_front_end();   // (native override: the original is game::orig::read_front_end_controllers)
}

extern "C" void func_800DAAE4(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::maf_set_up_pause_menu();   // (native override: the original is game::orig::set_up_pause_menu)
}

extern "C" void func_800DAAE8(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::lkd_run_front_end_frame());   // (native override: the original is game::orig::run_front_end_frame)
}

extern "C" void func_800DABC0(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::misc_wave_table_offsets(lift_arg<s32>(ctx->r4), lift_arg<P<void>>(ctx->r5), lift_arg<P<void>>(ctx->r6));   // (native override: the original is game::orig::wave_table_offsets)
}

extern "C" void func_800DAC40(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::core_add_table_wobble(lift_arg<s32>(ctx->r4), lift_arg<P<void>>(ctx->r5), lift_arg<P<void>>(ctx->r6));   // (native override: the original is game::orig::add_table_wobble)
}

extern "C" void func_800DACD8(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::htm_draw_image_in_tiles(lift_arg<P<P<void>>>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<s32>(ctx->r6), lift_arg<s32>(ctx->r7), lift_arg<s32>((u32)*P<u32>((u32)ctx->r29 + 16)), lift_arg<s32>((u32)*P<u32>((u32)ctx->r29 + 20)), lift_arg<s32>((u32)*P<u32>((u32)ctx->r29 + 24)), lift_arg<s32>((u32)*P<u32>((u32)ctx->r29 + 28)), lift_arg<s32>((u32)*P<u32>((u32)ctx->r29 + 32)));   // (native override: the original is game::orig::draw_image_in_tiles)
}

extern "C" void func_800DAE9C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::awa_free_pause_menu();   // (native override: the original is game::orig::free_pause_menu)
}

extern "C" void func_800DAF18(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::gcf_run_pause_menu(lift_arg<s32>(ctx->r4)));   // (native override: the original is game::orig::run_pause_menu)
}

extern "C" void func_800DB0D0(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::ama_set_quad_screen_and_texture(lift_arg<P<P<s32>>>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<s32>(ctx->r6), lift_arg<s32>(ctx->r7), lift_arg<s32>((u32)*P<u32>((u32)ctx->r29 + 16)), lift_arg<s32>((u32)*P<u32>((u32)ctx->r29 + 20)), lift_arg<s32>((u32)*P<u32>((u32)ctx->r29 + 24)), lift_arg<s32>((u32)*P<u32>((u32)ctx->r29 + 28)), lift_arg<s32>((u32)*P<u32>((u32)ctx->r29 + 32)), lift_arg<s32>((u32)*P<u32>((u32)ctx->r29 + 36)));   // (native override: the original is game::orig::set_quad_screen_and_texture)
}

extern "C" void func_800DB2A4(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::cfg_draw_image_in_tiles_rotated(lift_arg<P<P<void>>>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<s32>(ctx->r6), lift_arg<s32>(ctx->r7), lift_arg<s32>((u32)*P<u32>((u32)ctx->r29 + 16)), lift_arg<s32>((u32)*P<u32>((u32)ctx->r29 + 20)), lift_arg<s32>((u32)*P<u32>((u32)ctx->r29 + 24)), lift_arg<u32>((u32)*P<u32>((u32)ctx->r29 + 28)), lift_arg<u32>((u32)*P<u32>((u32)ctx->r29 + 32)), lift_arg<s32>((u32)*P<u32>((u32)ctx->r29 + 36)), lift_arg<s32>((u32)*P<u32>((u32)ctx->r29 + 40)));   // (native override: the original is game::orig::draw_image_in_tiles_rotated)
}

extern "C" void func_800DB420(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::brc_draw_small_picture(lift_arg<P<P<void>>>(ctx->r4), lift_arg<P<void>>(ctx->r5), lift_arg<s32>(ctx->r6), lift_arg<s32>(ctx->r7), lift_arg<s32>((u32)*P<u32>((u32)ctx->r29 + 16)));   // (native override: the original is game::orig::draw_small_picture)
}

extern "C" void func_800DB560(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::chs_draw_translucent_box(lift_arg<P<P<s32>>>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<s32>(ctx->r6), lift_arg<s32>(ctx->r7), lift_arg<s32>((u32)*P<u32>((u32)ctx->r29 + 16)));   // (native override: the original is game::orig::draw_translucent_box)
}

extern "C" void func_800DB654(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::mn_reset_lower_name_box();   // (native override: the original is game::orig::reset_lower_name_box)
}

extern "C" void func_800DB698(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::mn_free_lower_name_box_text();   // (native override: the original is game::orig::free_lower_name_box_text)
}

extern "C" void func_800DB6C0(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::ama_draw_lower_name_box(lift_arg<P<s32>>(ctx->r4));   // (native override: the original is game::orig::draw_lower_name_box)
}

extern "C" void func_800DB8AC(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::awa_set_name_box_superstar(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5));   // (native override: the original is game::orig::set_name_box_superstar)
}

extern "C" void func_800DB954(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::mn_reset_upper_name_box();   // (native override: the original is game::orig::reset_upper_name_box)
}

extern "C" void func_800DB9A8(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::mn_free_upper_name_box_text();   // (native override: the original is game::orig::free_upper_name_box_text)
}

extern "C" void func_800DB9D0(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::menu_draw_upper_name_box(lift_arg<P<s32>>(ctx->r4));   // (native override: the original is game::orig::draw_upper_name_box)
}

extern "C" void func_800DBA28(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::wh_copy_slot_short_name(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5));   // (native override: the original is game::orig::copy_slot_short_name)
}

extern "C" void func_800DBB80(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::util_empty_800DBB80();   // (native override: the original is game::orig::empty_800DBB80)
}

extern "C" void func_800DBB88(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::pmc_set_up_name_boxes();   // (native override: the original is game::orig::set_up_name_boxes)
}

extern "C" void func_800DBD10(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::mn_close_name_boxes();   // (native override: the original is game::orig::close_name_boxes)
}

extern "C" void func_800DBD40(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::pmc_draw_name_boxes());   // (native override: the original is game::orig::draw_name_boxes)
}

extern "C" void func_800DBE48(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::htm_draw_picture_waving(lift_arg<P<P<void>>>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<s32>(ctx->r6), lift_arg<s32>(ctx->r7), lift_arg<s32>((u32)*P<u32>((u32)ctx->r29 + 16)), lift_arg<s32>((u32)*P<u32>((u32)ctx->r29 + 20)), lift_arg<s32>((u32)*P<u32>((u32)ctx->r29 + 24)), lift_arg<s32>((u32)*P<u32>((u32)ctx->r29 + 28)), lift_arg<s32>((u32)*P<u32>((u32)ctx->r29 + 32)), lift_arg<s32>((u32)*P<u32>((u32)ctx->r29 + 36)), lift_arg<s32>((u32)*P<u32>((u32)ctx->r29 + 40)), lift_arg<s32>((u32)*P<u32>((u32)ctx->r29 + 44)), lift_arg<s32>((u32)*P<u32>((u32)ctx->r29 + 48)), lift_arg<s32>((u32)*P<u32>((u32)ctx->r29 + 52)));   // (native override: the original is game::orig::draw_picture_waving)
}

extern "C" void func_800DBE60(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::gea_draw_name_box_text(lift_arg<P<P<void>>>(ctx->r4), lift_arg<P<void>>(ctx->r5));   // (native override: the original is game::orig::draw_name_box_text)
}

extern "C" void func_800DC100(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::gta_set_up_hidden_bone_at(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5));   // (native override: the original is game::orig::set_up_hidden_bone_at)
}

extern "C" void func_800DC1B4(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::chs_write_hud_quad_list_head(lift_arg<P<void>>(ctx->r4));   // (native override: the original is game::orig::write_hud_quad_list_head)
}

extern "C" void func_800DC260(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::ama_build_hud_quad_part(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5));   // (native override: the original is game::orig::build_hud_quad_part)
}

extern "C" void func_800DC3C0(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::gam_draw_menu_picture_at(lift_arg<P<P<void>>>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<s32>(ctx->r6), lift_arg<s32>(ctx->r7), lift_arg<s32>((u32)*P<u32>((u32)ctx->r29 + 16)), lift_arg<s32>((u32)*P<u32>((u32)ctx->r29 + 24)));   // (native override: the original is game::orig::draw_menu_picture_at)
}

extern "C" void func_800DC3F8(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::chs_set_up_hud_screen_bone(lift_arg<s32>(ctx->r4));   // (native override: the original is game::orig::set_up_hud_screen_bone)
}

extern "C" void func_800DC52C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::awa_palette_main_channel(lift_arg<P<void>>(ctx->r4)));   // (native override: the original is game::orig::palette_main_channel)
}

extern "C" void func_800DC5A8(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::ssd_brightest_palette_colour(lift_arg<P<void>>(ctx->r4), lift_arg<P<void>>(ctx->r5));   // (native override: the original is game::orig::brightest_palette_colour)
}

extern "C" void func_800DC6A4(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::chs_set_hud_part_picture_tinted(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<s32>(ctx->r6), lift_arg<s32>(ctx->r7));   // (native override: the original is game::orig::set_hud_part_picture_tinted)
}

extern "C" void func_800DC6F0(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::ama_draw_text_at(lift_arg<P<P<void>>>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<s32>(ctx->r6), lift_arg<s32>(ctx->r7), lift_arg<s32>((u32)*P<u32>((u32)ctx->r29 + 16)), lift_arg<s32>((u32)*P<u32>((u32)ctx->r29 + 20)), lift_arg<s32>((u32)*P<u32>((u32)ctx->r29 + 24)));   // (native override: the original is game::orig::draw_text_at)
}

extern "C" void func_800DC75C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::chs_set_hud_part_from_record(lift_arg<s32>(ctx->r4), lift_arg<P<void>>(ctx->r5));   // (native override: the original is game::orig::set_hud_part_from_record)
}

extern "C" void func_800DC818(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::core_set_part_picture_pointers(lift_arg<P<void>>(ctx->r4), lift_arg<P<void>>(ctx->r5));   // (native override: the original is game::orig::set_part_picture_pointers)
}

extern "C" void func_800DC85C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::maf_place_hud_quad_points(lift_arg<P<void>>(ctx->r4), lift_arg<P<void>>(ctx->r5), lift_arg<P<void>>(ctx->r6));   // (native override: the original is game::orig::place_hud_quad_points)
}

extern "C" void func_800DC8B8(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::ama_draw_text_zoomed(lift_arg<P<P<void>>>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<s32>(ctx->r6), lift_arg<s32>(ctx->r7), lift_arg<s32>((u32)*P<u32>((u32)ctx->r29 + 16)), lift_arg<s32>((u32)*P<u32>((u32)ctx->r29 + 20)), lift_arg<s32>((u32)*P<u32>((u32)ctx->r29 + 24)));   // (native override: the original is game::orig::draw_text_zoomed)
}

extern "C" void func_800DCA68(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::hfs_init_hud_sprites();   // (native override: the original is game::orig::init_hud_sprites)
}

extern "C" void func_800DCB14(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::ssd_draw_text_centred_scaled(lift_arg<P<P<void>>>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<s32>(ctx->r6), lift_arg<s32>(ctx->r7), lift_arg<s32>((u32)*P<u32>((u32)ctx->r29 + 16)), lift_arg<s32>((u32)*P<u32>((u32)ctx->r29 + 20)), lift_arg<s32>((u32)*P<u32>((u32)ctx->r29 + 24)), lift_arg<s32>((u32)*P<u32>((u32)ctx->r29 + 28)));   // (native override: the original is game::orig::draw_text_centred_scaled)
}

extern "C" void func_800DCBF0(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::qcs_clear_hud_message_and_sprites();   // (native override: the original is game::orig::clear_hud_message_and_sprites)
}

extern "C" void func_800DCC74(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::ui_show_hud_message(lift_arg<s32>(ctx->r4));   // (native override: the original is game::orig::show_hud_message)
}

extern "C" void func_800DCC9C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::htm_step_hud_message();   // (native override: the original is game::orig::step_hud_message)
}

extern "C" void func_800DCF74(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::pmc_draw_menu_text_stretched(lift_arg<P<P<void>>>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<s32>(ctx->r6), lift_arg<s32>(ctx->r7), lift_arg<s32>((u32)*P<u32>((u32)ctx->r29 + 16)), lift_arg<s32>((u32)*P<u32>((u32)ctx->r29 + 20)), lift_arg<s32>((u32)*P<u32>((u32)ctx->r29 + 24)));   // (native override: the original is game::orig::draw_menu_text_stretched)
}

extern "C" void func_800DD094(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::sls_draw_text_with_effect(lift_arg<P<s32>>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<s32>(ctx->r6), lift_arg<s32>(ctx->r7), lift_arg<s32>((u32)*P<u32>((u32)ctx->r29 + 16)), lift_arg<u16>((u32)*P<u32>((u32)ctx->r29 + 20)), lift_arg<s32>((u32)*P<u32>((u32)ctx->r29 + 24)));   // (native override: the original is game::orig::draw_text_with_effect)
}

extern "C" void func_800DD1EC(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::brc_allocate_text_requests();   // (native override: the original is game::orig::allocate_text_requests)
}

extern "C" void func_800DD298(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::ui_free_text_requests();   // (native override: the original is game::orig::free_text_requests)
}

extern "C" void func_800DD2C8(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::chs_text_fade_step(lift_arg<s32>(ctx->r4), lift_arg<u32>(ctx->r5)));   // (native override: the original is game::orig::text_fade_step)
}

extern "C" void func_800DD328(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::agm_add_text_draw_request(lift_arg<s32>(ctx->r4), lift_arg<u32>(ctx->r5)));   // (native override: the original is game::orig::add_text_draw_request)
}

extern "C" void func_800DD340(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::gam_animate_hud_popup(lift_arg<P<void>>(ctx->r4), __builtin_bit_cast(f32, (u32)ctx->r5), lift_arg<s32>(ctx->r6)));   // (native override: the original is game::orig::animate_hud_popup)
}

extern "C" void func_800DD438(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::ui_drop_text_draw_request(lift_arg<P<void>>(ctx->r4));   // (native override: the original is game::orig::drop_text_draw_request)
}

extern "C" void func_800DD490(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::sls_text_item_for_key(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<s32>(ctx->r6), lift_arg<s32>(ctx->r7)));   // (native override: the original is game::orig::text_item_for_key)
}

extern "C" void func_800DD520(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::sls_text_item_for_text(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<s32>(ctx->r6), lift_arg<s32>(ctx->r7)));   // (native override: the original is game::orig::text_item_for_text)
}

extern "C" void func_800DD614(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::misc_request_text(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<s32>(ctx->r6), lift_arg<s32>(ctx->r7), lift_arg<s32>((u32)*P<u32>((u32)ctx->r29 + 16)));   // (native override: the original is game::orig::request_text)
}

extern "C" void func_800DD634(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::ui_request_string(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<s32>(ctx->r6), lift_arg<s32>(ctx->r7), lift_arg<s32>((u32)*P<u32>((u32)ctx->r29 + 16)));   // (native override: the original is game::orig::request_string)
}

extern "C" void func_800DD668(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::util_always_zero_800DD668());   // (native override: the original is game::orig::always_zero_800DD668)
}

extern "C" void func_800DD670(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::ui_draw_text_id(lift_arg<P<s32>>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<s32>(ctx->r6)));   // (native override: the original is game::orig::draw_text_id)
}

extern "C" void func_800DD6C4(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::ui_text_id_picture(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5)));   // (native override: the original is game::orig::text_id_picture)
}

extern "C" void func_800DD6F4(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::ui_text_bank_string(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5)));   // (native override: the original is game::orig::text_bank_string)
}

extern "C" void func_800DD7E8(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::ui_copy_text_string(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5)));   // (native override: the original is game::orig::copy_text_string)
}

extern "C" void func_800DD81C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::awa_format_minutes_seconds(lift_arg<s32>(ctx->r4), lift_arg<u32>(ctx->r5));   // (native override: the original is game::orig::format_minutes_seconds)
}

extern "C" void func_800DD91C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::gta_minutes_seconds_text(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5)));   // (native override: the original is game::orig::minutes_seconds_text)
}

extern "C" void func_800DD994(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::pmc_format_date(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<s32>(ctx->r6));   // (native override: the original is game::orig::format_date)
}

extern "C" void func_800DDA6C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::ui_show_hud_count_message();   // (native override: the original is game::orig::show_hud_count_message)
}

extern "C" void func_800DDAB4(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::ui_tick_hud_count_message();   // (native override: the original is game::orig::tick_hud_count_message)
}

extern "C" void func_800DDAE4(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::qcs_date_text(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5)));   // (native override: the original is game::orig::date_text)
}

extern "C" void func_800DDB10(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::glb_set_up_match_hud(lift_arg<s32>(ctx->r4));   // (native override: the original is game::orig::set_up_match_hud)
}

extern "C" void func_800DDB74(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::awa_format_eighths_number(lift_arg<P<s8>>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<s32>(ctx->r6));   // (native override: the original is game::orig::format_eighths_number)
}

extern "C" void func_800DDC50(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::chs_make_eighths_text_texture(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5)));   // (native override: the original is game::orig::make_eighths_text_texture)
}

extern "C" void func_800DDE18(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::chs_make_price_text_texture(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5)));   // (native override: the original is game::orig::make_price_text_texture)
}

extern "C" void func_800DDEA4(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::hfs_draw_screen_rectangle(lift_arg<P<P<s32>>>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<s32>(ctx->r6), lift_arg<s32>(ctx->r7), lift_arg<s32>((u32)*P<u32>((u32)ctx->r29 + 16)));   // (native override: the original is game::orig::draw_screen_rectangle)
}

extern "C" void func_800DDFA4(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::ui_fill_screen_with_colour(lift_arg<P<P<void>>>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<s32>(ctx->r6), lift_arg<s32>(ctx->r7), lift_arg<u8>((u32)*P<u32>((u32)ctx->r29 + 16)));   // (native override: the original is game::orig::fill_screen_with_colour)
}

extern "C" void func_800DE058(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::tfs_draw_letterbox_bars(lift_arg<P<P<void>>>(ctx->r4), lift_arg<s32>(ctx->r5));   // (native override: the original is game::orig::draw_letterbox_bars)
}

extern "C" void func_800DE14C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::awa_draw_screen_fade(lift_arg<P<s32>>(ctx->r4), lift_arg<s32>(ctx->r5));   // (native override: the original is game::orig::draw_screen_fade)
}

extern "C" void func_800DE1E0(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::ama_draw_previous_frame_backdrop(lift_arg<P<P<void>>>(ctx->r4), lift_arg<s32>(ctx->r5));   // (native override: the original is game::orig::draw_previous_frame_backdrop)
}

extern "C" void func_800DE424(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::brc_flash_screen_colour(lift_arg<P<s32>>(ctx->r4), lift_arg<P<s16>>(ctx->r6));   // (native override: the original is game::orig::flash_screen_colour)
}

extern "C" void func_800DE4D4(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::htm_draw_zooming_picture(lift_arg<P<P<s32>>>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<s32>(ctx->r6), lift_arg<s32>(ctx->r7), lift_arg<s32>((u32)*P<u32>((u32)ctx->r29 + 16)));   // (native override: the original is game::orig::draw_zooming_picture)
}

extern "C" void func_800DE58C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::sls_update_match_hud(lift_arg<s32>(ctx->r4));   // (native override: the original is game::orig::update_match_hud)
}

extern "C" void func_800DE6EC(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::htm_free_match_hud();   // (native override: the original is game::orig::free_match_hud)
}

extern "C" void func_800DE8F8(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::ui_set_quad_colour_from_table(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5));   // (native override: the original is game::orig::set_quad_colour_from_table)
}

extern "C" void func_800DE954(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::brc_palette_brightest_and_grey(lift_arg<P<u16>>(ctx->r4), lift_arg<s32>(ctx->r5), __builtin_bit_cast(f32, (u32)ctx->r6)));   // (native override: the original is game::orig::palette_brightest_and_grey)
}

extern "C" void func_800DEA00(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::tfs_copy_player_hud_picture(lift_arg<s32>(ctx->r4));   // (native override: the original is game::orig::copy_player_hud_picture)
}

extern "C" void func_800DEA70(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::lkd_draw_front_end_extras();   // (native override: the original is game::orig::draw_front_end_extras)
}

extern "C" void func_800DEAAC(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::ssd_init_front_end_layers();   // (native override: the original is game::orig::init_front_end_layers)
}

extern "C" void func_800DEAB0(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::gcf_place_player_hud_parts();   // (native override: the original is game::orig::place_player_hud_parts)
}

extern "C" void func_800DEC5C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::util_empty_800DEC5C();   // (native override: the original is game::orig::empty_800DEC5C)
}

extern "C" void func_800DEC64(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::lkd_call_page_hook_8011E028(lift_arg<s32>(ctx->r4));   // (native override: the original is game::orig::call_page_hook_8011E028)
}

extern "C" void func_800DEC8C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::lkd_call_page_hook_8011E404(lift_arg<s32>(ctx->r4));   // (native override: the original is game::orig::call_page_hook_8011E404)
}

extern "C" void func_800DECC0(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::maf_fit_path_spline(lift_arg<P<void>>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<s32>(ctx->r6));   // (native override: the original is game::orig::fit_path_spline)
}

extern "C" void func_800DEF28(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->f0.fl = native::brc_path_spline_value(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<s32>(ctx->r6), lift_arg<s32>(ctx->r7));   // (native override: the original is game::orig::path_spline_value)
}

extern "C" void func_800DF040(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::glc_integer_atan2(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5)));   // (native override: the original is game::orig::integer_atan2)
}

extern "C" void func_800DF1F0(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::tfs_init_sprite_cache();   // (native override: the original is game::orig::init_sprite_cache)
}

extern "C" void func_800DF28C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::ui_find_sprite_cache_entry(lift_arg<s32>(ctx->r4)));   // (native override: the original is game::orig::find_sprite_cache_entry)
}

extern "C" void func_800DF344(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::awa_cached_text_picture(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5)));   // (native override: the original is game::orig::cached_text_picture)
}

extern "C" void func_800DF3BC(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::tfs_menu_text_picture(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5)));   // (native override: the original is game::orig::menu_text_picture)
}

extern "C" void func_800DF42C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::wrs_vs_backdrop_tile_slot(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5)));   // (native override: the original is game::orig::vs_backdrop_tile_slot)
}

extern "C" void func_800DF4D0(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::ui_menu_string_picture(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5)));   // (native override: the original is game::orig::menu_string_picture)
}

extern "C" void func_800DF4F0(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::qcs_keep_text_texture_in_cache(lift_arg<s32>(ctx->r4)));   // (native override: the original is game::orig::keep_text_texture_in_cache)
}

extern "C" void func_800DF570(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::ui_free_sprite_entry(lift_arg<P<void>>(ctx->r4));   // (native override: the original is game::orig::free_sprite_entry)
}

extern "C" void func_800DF5DC(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::ui_release_sprite_file(lift_arg<s32>(ctx->r4));   // (native override: the original is game::orig::release_sprite_file)
}

extern "C" void func_800DF608(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::ui_free_sprite_cache(lift_arg<s32>(ctx->r4));   // (native override: the original is game::orig::free_sprite_cache)
}

extern "C" void func_800DF694(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::tfs_age_sprite_cache();   // (native override: the original is game::orig::age_sprite_cache)
}

extern "C" void func_800DF744(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::gcf_load_wanted_pictures();   // (native override: the original is game::orig::load_wanted_pictures)
}

extern "C" void func_800DF938(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<P<void>>(native::mn_table_entry(lift_arg<P<void>>(ctx->r4), lift_arg<u32>(ctx->r5)));   // (native override: the original is game::orig::table_entry)
}

extern "C" void func_800DF994(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::htm_load_ci_texture_block(lift_arg<P<P<s32>>>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<s32>(ctx->r6), lift_arg<s32>(ctx->r7), lift_arg<s32>((u32)*P<u32>((u32)ctx->r29 + 16)), lift_arg<s32>((u32)*P<u32>((u32)ctx->r29 + 20)));   // (native override: the original is game::orig::load_ci_texture_block)
}

extern "C" void func_800DFD84(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::htm_load_ci_texture_block_wrapped(lift_arg<P<P<s32>>>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<s32>(ctx->r6), lift_arg<s32>(ctx->r7), lift_arg<s32>((u32)*P<u32>((u32)ctx->r29 + 16)), lift_arg<s32>((u32)*P<u32>((u32)ctx->r29 + 20)), lift_arg<s32>((u32)*P<u32>((u32)ctx->r29 + 24)), lift_arg<s32>((u32)*P<u32>((u32)ctx->r29 + 28)), lift_arg<s32>((u32)*P<u32>((u32)ctx->r29 + 32)), lift_arg<s32>((u32)*P<u32>((u32)ctx->r29 + 36)));   // (native override: the original is game::orig::load_ci_texture_block_wrapped)
}

extern "C" void func_800DFDCC(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::gta_show_player_hud_panels();   // (native override: the original is game::orig::show_player_hud_panels)
}

extern "C" void func_800DFE38(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::chs_hide_player_huds();   // (native override: the original is game::orig::hide_player_huds)
}

extern "C" void func_800E0158(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::wr_hide_pin_count();   // (native override: the original is game::orig::hide_pin_count)
}

extern "C" void func_800E01A4(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::hfs_show_pin_count(lift_arg<s32>(ctx->r4));   // (native override: the original is game::orig::show_pin_count)
}

extern "C" void func_800E0230(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::gea_set_ci_texture_as_16bit(lift_arg<P<P<s32>>>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<s32>(ctx->r6), lift_arg<s32>(ctx->r7), lift_arg<s32>((u32)*P<u32>((u32)ctx->r29 + 16)));   // (native override: the original is game::orig::set_ci_texture_as_16bit)
}

extern "C" void func_800E0304(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::htm_update_hud_popups_and_counts();   // (native override: the original is game::orig::update_hud_popups_and_counts)
}

extern "C" void func_800E0454(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::gea_set_ci_texture_for_tiles(lift_arg<P<P<s32>>>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<s32>(ctx->r6), lift_arg<s32>(ctx->r7), lift_arg<s32>((u32)*P<u32>((u32)ctx->r29 + 16)), lift_arg<s32>((u32)*P<u32>((u32)ctx->r29 + 20)));   // (native override: the original is game::orig::set_ci_texture_for_tiles)
}

extern "C" void func_800E0660(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::misc_picture_palette_and_pixels(lift_arg<s32>(ctx->r4), lift_arg<P<s32>>(ctx->r5), lift_arg<P<s32>>(ctx->r6)));   // (native override: the original is game::orig::picture_palette_and_pixels)
}

extern "C" void func_800E0680(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::menu_text_picture_data(lift_arg<s32>(ctx->r4), lift_arg<P<s32>>(ctx->r5), lift_arg<P<s32>>(ctx->r6)));   // (native override: the original is game::orig::menu_text_picture_data)
}

extern "C" void func_800E06D8(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::gta_load_menu_picture_block(lift_arg<P<s32>>(ctx->r4), lift_arg<s32>(ctx->r5)));   // (native override: the original is game::orig::load_menu_picture_block)
}

extern "C" void func_800E0760(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::wrs_streamed_picture_slot(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5)));   // (native override: the original is game::orig::streamed_picture_slot)
}

extern "C" void func_800E07EC(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::wr_clear_rumble_countdown();   // (native override: the original is game::orig::clear_rumble_countdown)
}

extern "C" void func_800E07FC(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::wr_show_rumble_countdown(lift_arg<s32>(ctx->r4));   // (native override: the original is game::orig::show_rumble_countdown)
}

extern "C" void func_800E0804(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::gta_load_streamed_picture(lift_arg<P<s32>>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<s32>(ctx->r6)));   // (native override: the original is game::orig::load_streamed_picture)
}

extern "C" void func_800E0890(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::chs_load_menu_picture_texture(lift_arg<P<s32>>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<s32>(ctx->r6), lift_arg<s32>(ctx->r7), lift_arg<s32>((u32)*P<u32>((u32)ctx->r29 + 16)), lift_arg<s32>((u32)*P<u32>((u32)ctx->r29 + 20))));   // (native override: the original is game::orig::load_menu_picture_texture)
}

extern "C" void func_800E08C4(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::glc_slide_rumble_countdown_panel();   // (native override: the original is game::orig::slide_rumble_countdown_panel)
}

extern "C" void func_800E0958(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::gta_set_menu_picture_texture(lift_arg<P<s32>>(ctx->r4), lift_arg<s32>(ctx->r5)));   // (native override: the original is game::orig::set_menu_picture_texture)
}

extern "C" void func_800E09D8(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<P<void>>(native::menu_set_picture_record_texture(lift_arg<P<s32>>(ctx->r4), lift_arg<s32>(ctx->r5)));   // (native override: the original is game::orig::set_menu_picture_record_texture)
}

extern "C" void func_800E0A0C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::htm_show_player_hud_counts(lift_arg<P<s16>>(ctx->r4));   // (native override: the original is game::orig::show_player_hud_counts)
}

extern "C" void func_800E0A4C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::chs_set_menu_picture_for_tiles(lift_arg<P<s32>>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<s32>(ctx->r6), lift_arg<s32>(ctx->r7)));   // (native override: the original is game::orig::set_menu_picture_for_tiles)
}

extern "C" void func_800E0AF0(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::brc_load_menu_picture_rows(lift_arg<P<s32>>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<s32>(ctx->r6), lift_arg<s32>(ctx->r7)));   // (native override: the original is game::orig::load_menu_picture_rows)
}

extern "C" void func_800E0BC4(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::tfs_set_menu_text_texture_from_row(lift_arg<P<s32>>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<s32>(ctx->r6)));   // (native override: the original is game::orig::set_menu_text_texture_from_row)
}

extern "C" void func_800E0C84(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::ama_load_menu_text_palette(lift_arg<P<P<void>>>(ctx->r4), lift_arg<s32>(ctx->r5)));   // (native override: the original is game::orig::load_menu_text_palette)
}

extern "C" void func_800E0DAC(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::mn_add_display_list_call_f5540(lift_arg<P<P<s32>>>(ctx->r4));   // (native override: the original is game::orig::add_display_list_call_f5540)
}

extern "C" void func_800E0DD4(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::sh_stub_800E0DD4(lift_arg<P<s32>>(ctx->r4)));   // (native override: the original is game::orig::stub_800E0DD4)
}

extern "C" void func_800E0DEC(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::sh_stub_800E0DEC(lift_arg<P<s32>>(ctx->r4)));   // (native override: the original is game::orig::stub_800E0DEC)
}

extern "C" void func_800E0E04(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::caa_draw_styled_text(lift_arg<P<P<s32>>>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<s32>(ctx->r6)));   // (native override: the original is game::orig::draw_styled_text)
}

extern "C" void func_800E0F14(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::awa_hide_count_out_number();   // (native override: the original is game::orig::hide_count_out_number)
}

extern "C" void func_800E0FB4(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::maf_show_count_out_number(lift_arg<s32>(ctx->r4));   // (native override: the original is game::orig::show_count_out_number)
}

extern "C" void func_800E1024(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::caa_load_menu_text_texture(lift_arg<P<P<s32>>>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<s32>(ctx->r6)));   // (native override: the original is game::orig::load_menu_text_texture)
}

extern "C" void func_800E1230(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::chs_menu_text_picture_with_palette(lift_arg<P<s32>>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<s32>(ctx->r7)));   // (native override: the original is game::orig::menu_text_picture_with_palette)
}

extern "C" void func_800E129C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::agm_load_text_texture_rows(lift_arg<P<P<void>>>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<s32>(ctx->r6), lift_arg<s32>(ctx->r7)));   // (native override: the original is game::orig::load_text_texture_rows)
}

extern "C" void func_800E1448(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::gcf_load_texture_tile(lift_arg<P<P<s32>>>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<s32>(ctx->r6), lift_arg<s32>(ctx->r7), lift_arg<s32>((u32)*P<u32>((u32)ctx->r29 + 20)), lift_arg<s32>((u32)*P<u32>((u32)ctx->r29 + 24)), lift_arg<s32>((u32)*P<u32>((u32)ctx->r29 + 28)), lift_arg<s32>((u32)*P<u32>((u32)ctx->r29 + 32)));   // (native override: the original is game::orig::load_texture_tile)
}

extern "C" void func_800E144C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::util_empty_800E144C();   // (native override: the original is game::orig::empty_800E144C)
}

extern "C" void func_800E1454(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::ui_set_hud_count(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5));   // (native override: the original is game::orig::set_hud_count)
}

extern "C" void func_800E14A8(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::crowd_rope_break();   // (native override: the original is game::orig::show_rope_break_message)
}

extern "C" void func_800E14C8(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::crowd_near_fall();   // (native override: the original is game::orig::show_hud_message_801448E4)
}

extern "C" void func_800E14E8(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::util_empty_800E14E8();   // (native override: the original is game::orig::empty_800E14E8)
}

extern "C" void func_800E1510(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::util_empty_800E1510();   // (native override: the original is game::orig::empty_800E1510)
}

extern "C" void func_800E1520(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::sh_show_prize_grab_message();   // (native override: the original is game::orig::show_prize_grab_message)
}

extern "C" void func_800E1540(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::eng_set_picture_pixel_4bit(lift_arg<P<void>>(ctx->r4), lift_arg<u32>(ctx->r5), lift_arg<u32>(ctx->r6), lift_arg<s32>(ctx->r7));   // (native override: the original is game::orig::set_picture_pixel_4bit)
}

extern "C" void func_800E15E0(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::misc_bitmap_bit(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<s32>(ctx->r6)));   // (native override: the original is game::orig::bitmap_bit)
}

extern "C" void func_800E161C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::gta_font_glyph_index(lift_arg<s32>(ctx->r4)));   // (native override: the original is game::orig::font_glyph_index)
}

extern "C" void func_800E1658(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::pmc_draw_glyph(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<s32>(ctx->r6)));   // (native override: the original is game::orig::draw_glyph)
}

extern "C" void func_800E175C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::pmc_glyph_width(lift_arg<s32>(ctx->r4)));   // (native override: the original is game::orig::glyph_width)
}

extern "C" void func_800E1768(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::chs_count_sprite_cache_entries(lift_arg<s32>(ctx->r4)));   // (native override: the original is game::orig::count_sprite_cache_entries)
}

extern "C" void func_800E17C0(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::core_count_path_points(lift_arg<P<void>>(ctx->r4)));   // (native override: the original is game::orig::count_path_points)
}

extern "C" void func_800E17EC(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::brc_path_value_at(lift_arg<P<void>>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<s32>(ctx->r6), lift_arg<P<f32>>(ctx->r7), lift_arg<s32>((u32)*P<u32>((u32)ctx->r29 + 16))));   // (native override: the original is game::orig::path_value_at)
}

extern "C" void func_800E1830(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::hfs_draw_name_into_plate(lift_arg<s32>(ctx->r4));   // (native override: the original is game::orig::draw_name_into_plate)
}

extern "C" void func_800E18E4(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::cam_set_menu_paths(lift_arg<P<P<s32>>>(ctx->r4));   // (native override: the original is game::orig::set_menu_camera_paths)
}

extern "C" void func_800E1930(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::mn_set_up_entrant_name_plate(lift_arg<s32>(ctx->r4));   // (native override: the original is game::orig::set_up_entrant_name_plate)
}

extern "C" void func_800E1980(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::cfg_set_up_match_area(lift_arg<s32>(ctx->r4));   // (native override: the original is game::orig::set_up_match_area)
}

extern "C" void func_800E19BC(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::cam_set_front_end_cameras(lift_arg<s32>(ctx->r4));   // (native override: the original is game::orig::set_front_end_cameras)
}

extern "C" void func_800E1A54(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::cam_step_menu(lift_arg<s32>(ctx->r4));   // (native override: the original is game::orig::step_menu_camera)
}

extern "C" void func_800E1C2C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::cam_select_menu_move(lift_arg<s32>(ctx->r4)));   // (native override: the original is game::orig::select_menu_camera_move)
}

extern "C" void func_800E1D7C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::cam_reset_shot_memory();   // (native override: the original is game::orig::reset_camera_shot_memory)
}

extern "C" void func_800E1DA8(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::cam_move_menu(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5)));   // (native override: the original is game::orig::move_menu_camera)
}

extern "C" void func_800E1FE0(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::cam_start_menu_move(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5));   // (native override: the original is game::orig::start_menu_camera_move)
}

extern "C" void func_800E201C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::cam_get_menu_values(lift_arg<P<f32>>(ctx->r4), lift_arg<P<f32>>(ctx->r5), lift_arg<P<f32>>(ctx->r6), lift_arg<P<f32>>(ctx->r7), lift_arg<P<f32>>((u32)*P<u32>((u32)ctx->r29 + 16)), lift_arg<P<f32>>((u32)*P<u32>((u32)ctx->r29 + 20)));   // (native override: the original is game::orig::get_menu_camera_values)
}

extern "C" void func_800E2070(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::cam_get_menu_place(lift_arg<P<f32>>(ctx->r4), lift_arg<P<f32>>(ctx->r5), lift_arg<P<f32>>(ctx->r6), lift_arg<P<f32>>(ctx->r7), lift_arg<P<f32>>((u32)*P<u32>((u32)ctx->r29 + 16)), lift_arg<P<f32>>((u32)*P<u32>((u32)ctx->r29 + 20)));   // (native override: the original is game::orig::get_menu_camera_place)
}

extern "C" void func_800E20C4(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::cam_position_at_menu_target(lift_arg<s32>(ctx->r4));   // (native override: the original is game::orig::position_at_menu_camera_target)
}

extern "C" void func_800E2110(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::wr_free_match_scene();   // (native override: the original is game::orig::free_match_scene)
}

extern "C" void func_800E2120(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::cam_set_menu(ctx->f12.fl, ctx->f14.fl, lift_arg<s32>(ctx->r6), lift_arg<s32>(ctx->r7), __builtin_bit_cast(f32, (u32)*P<u32>((u32)ctx->r29 + 16)), __builtin_bit_cast(f32, (u32)*P<u32>((u32)ctx->r29 + 20)));   // (native override: the original is game::orig::set_menu_camera)
}

extern "C" void func_800E215C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::cam_set_menu_focus(ctx->f12.fl, ctx->f14.fl, lift_arg<s32>(ctx->r6), lift_arg<s32>(ctx->r7));   // (native override: the original is game::orig::set_menu_camera_focus)
}

extern "C" void func_800E2188(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::agm_keep_turn_toward_point(lift_arg<P<void>>(ctx->r4), lift_arg<P<void>>(ctx->r5), lift_arg<P<void>>(ctx->r6));   // (native override: the original is game::orig::keep_turn_toward_point)
}

extern "C" void func_800E21B8(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::gta_place_on_floor_turned(lift_arg<s32>(ctx->r4), lift_arg<P<void>>(ctx->r5));   // (native override: the original is game::orig::place_on_floor_turned)
}

extern "C" void func_800E2230(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::wh_wrestler_place_mirrored(lift_arg<P<void>>(ctx->r4), lift_arg<s32>(ctx->r5));   // (native override: the original is game::orig::wrestler_place_mirrored)
}

extern "C" void func_800E2284(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::cam_set_frame(lift_arg<P<void>>(ctx->r4));   // (native override: the original is game::orig::set_frame_camera)
}

extern "C" void func_800E2338(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::aud_rumble_entrant_song());   // (native override: the original is game::orig::rumble_entrant_song)
}

extern "C" void func_800E2388(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::entrances_apply_camera(lift_arg<s32>(ctx->r4));   // (native override: the original is game::orig::apply_menu_camera)
}

extern "C" void func_800E2784(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::cam_set_light_vector(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<s32>(ctx->r6), lift_arg<s32>(ctx->r7));   // (native override: the original is game::orig::set_light_vector)
}

extern "C" void func_800E27A0(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::wr_pack_rules(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<s32>(ctx->r6));   // (native override: the original is game::orig::pack_rules)
}

extern "C" void func_800E27C0(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::gta_ease_toward(lift_arg<P<f32>>(ctx->r4), lift_arg<P<f32>>(ctx->r5));   // (native override: the original is game::orig::ease_toward)
}

extern "C" void func_800E2838(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::qcs_unpack_rules(lift_arg<s32>(ctx->r4), lift_arg<P<s8>>(ctx->r5));   // (native override: the original is game::orig::unpack_rules)
}

extern "C" void func_800E285C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::pmc_wrap_float_fragment();   // (native override: the original is game::orig::wrap_float_fragment)
}

extern "C" void func_800E28C0(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::cfg_match_camera_keep_all_in_view();   // (native override: the original is game::orig::match_camera_keep_all_in_view)
}

extern "C" void func_800E28C8(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::tfs_unpack_saved_superstar(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5));   // (native override: the original is game::orig::unpack_saved_superstar)
}

extern "C" void func_800E2A7C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::wh_copy_moveset(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5));   // (native override: the original is game::orig::copy_moveset)
}

extern "C" void func_800E2B0C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::util_copy_default_button_layout(lift_arg<P<u8>>(ctx->r4));   // (native override: the original is game::orig::copy_default_button_layout)
}

extern "C" void func_800E2BC0(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::wr_apply_rules_preset(lift_arg<s32>(ctx->r4));   // (native override: the original is game::orig::apply_rules_preset)
}

extern "C" void func_800E2BE0(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::ctrl_reset_button_layout(lift_arg<s32>(ctx->r4));   // (native override: the original is game::orig::reset_button_layout)
}

extern "C" void func_800E2C0C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::misc_load_all_settings_from_save());   // (native override: the original is game::orig::load_all_settings_from_save)
}

extern "C" void func_800E2C44(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::misc_store_flag_bits_in_save();   // (native override: the original is game::orig::store_flag_bits_in_save)
}

extern "C" void func_800E2C7C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::sh_load_flag_bits_from_save();   // (native override: the original is game::orig::load_flag_bits_from_save)
}

extern "C" void func_800E2CAC(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::ama_store_options_in_save();   // (native override: the original is game::orig::store_options_in_save)
}

extern "C" void func_800E2E88(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::pmc_load_options_from_save();   // (native override: the original is game::orig::load_options_from_save)
}

extern "C" void func_800E30B8(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::mn_store_roster_pages_and_save();   // (native override: the original is game::orig::store_roster_pages_and_save)
}

extern "C" void func_800E30D8(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::gce_frame_camera_on_men();   // (native override: the original is game::orig::frame_camera_on_men)
}

extern "C" void func_800E347C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::tfs_rebuild_roster_from_save();   // (native override: the original is game::orig::rebuild_roster_from_save)
}

extern "C" void func_800E3534(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::wr_load_rules_from_save(lift_arg<s32>(ctx->r4));   // (native override: the original is game::orig::load_rules_from_save)
}

extern "C" void func_800E3568(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::wr_store_rules_in_save(lift_arg<s32>(ctx->r4));   // (native override: the original is game::orig::store_rules_in_save)
}

extern "C" void func_800E35A8(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<P<void>>(native::wr_title_reign_entry(lift_arg<P<void>>(ctx->r4), lift_arg<s32>(ctx->r5)));   // (native override: the original is game::orig::title_reign_entry)
}

extern "C" void func_800E35E4(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::qcs_title_use_in_save(lift_arg<s32>(ctx->r4)));   // (native override: the original is game::orig::title_use_in_save)
}

extern "C" void func_800E3664(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::gea_load_titles_from_save();   // (native override: the original is game::orig::load_titles_from_save)
}

extern "C" void func_800E37D4(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::ssd_write_titles_to_save();   // (native override: the original is game::orig::write_titles_to_save)
}

extern "C" void func_800E38A4(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::glb_two_man_ring_camera(lift_arg<u32>(ctx->r4), lift_arg<P<u16>>(ctx->r5));   // (native override: the original is game::orig::two_man_ring_camera)
}

extern "C" void func_800E3934(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::save_saved_story_record());   // (native override: the original is game::orig::saved_story_record)
}

extern "C" void func_800E3944(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::save_write_now();   // (native override: the original is game::orig::write_save_now)
}

extern "C" void func_800E3960(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<u32>(native::save_load_saved_progress());   // (native override: the original is game::orig::load_saved_progress)
}

extern "C" void func_800E39C0(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::save_load_story_rules();   // (native override: the original is game::orig::load_story_rules_from_save)
}

extern "C" void func_800E39EC(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::hfs_load_story_picks(lift_arg<P<u8>>(ctx->r4));   // (native override: the original is game::orig::load_story_picks)
}

extern "C" void func_800E3AD8(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::agm_store_story_picks(lift_arg<P<s8>>(ctx->r4));   // (native override: the original is game::orig::store_story_picks)
}

extern "C" void func_800E3BC4(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::ssd_unpack_story_records(lift_arg<s32>(ctx->r4));   // (native override: the original is game::orig::unpack_story_records)
}

extern "C" void func_800E3CE0(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::pmc_pack_story_records(lift_arg<s32>(ctx->r4));   // (native override: the original is game::orig::pack_story_records)
}

extern "C" void func_800E3DD0(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::save_load_story_in_progress();   // (native override: the original is game::orig::load_story_in_progress)
}

extern "C" void func_800E3E64(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::awa_write_story_and_save();   // (native override: the original is game::orig::write_story_and_save)
}

extern "C" void func_800E3F28(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::save_clear_saved_progress();   // (native override: the original is game::orig::clear_saved_progress)
}

extern "C" void func_800E3F64(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::ama_unpack_preset(lift_arg<s32>(ctx->r4), lift_arg<P<void>>(ctx->r5));   // (native override: the original is game::orig::unpack_preset)
}

extern "C" void func_800E40B8(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::ssd_pack_preset(lift_arg<s32>(ctx->r4), lift_arg<P<void>>(ctx->r5));   // (native override: the original is game::orig::pack_preset)
}

extern "C" void func_800E4218(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::pmc_write_presets_to_save(lift_arg<s32>(ctx->r4));   // (native override: the original is game::orig::write_presets_to_save)
}

extern "C" void func_800E430C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::tfs_load_presets_from_save(lift_arg<s32>(ctx->r4));   // (native override: the original is game::orig::load_presets_from_save)
}

extern "C" void func_800E43DC(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::misc_store_remembered_choice(lift_arg<s32>(ctx->r4));   // (native override: the original is game::orig::store_remembered_choice)
}

extern "C" void func_800E4420(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::sh_load_remembered_choices();   // (native override: the original is game::orig::load_remembered_choices)
}

extern "C" void func_800E44C0(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::core_free_superstar_side_tables();   // (native override: the original is game::orig::free_superstar_side_tables)
}

extern "C" void func_800E4504(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::util_empty_800E4504();   // (native override: the original is game::orig::empty_800E4504)
}

extern "C" void func_800E450C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::util_empty_800E450C();   // (native override: the original is game::orig::empty_800E450C)
}

extern "C" void func_800E4514_ovl_a(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::ovl_empty_800E4514();   // (native override: the original is game::orig::empty_800E4514)
}

extern "C" void func_800E451C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::misc_load_money_from_save();   // (native override: the original is game::orig::load_money_from_save)
}

extern "C" void func_800E4540(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::gta_store_money_in_save();   // (native override: the original is game::orig::store_money_in_save)
}

extern "C" void func_800E45A0(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::htm_fill_save_with_defaults();   // (native override: the original is game::orig::fill_save_with_defaults)
}

extern "C" void func_800E49B0(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::core_create_new_save();   // (native override: the original is game::orig::create_new_save)
}

extern "C" void func_800E49FC(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::qcs_open_save_image();   // (native override: the original is game::orig::open_save_image)
}

extern "C" void func_800E4AC0(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::save_close_image();   // (native override: the original is game::orig::close_save_image)
}

extern "C" void func_800E4AF0(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::mem_save_checksum(lift_arg<P<u8>>(ctx->r4), lift_arg<s32>(ctx->r5)));   // (native override: the original is game::orig::save_checksum)
}

extern "C" void func_800E4B30(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::mem_store_save_checksum(lift_arg<P<void>>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<s32>(ctx->r6));   // (native override: the original is game::orig::store_save_checksum)
}

extern "C" void func_800E4B38(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::util_empty_800E4B38();   // (native override: the original is game::orig::empty_800E4B38)
}

extern "C" void func_800E4B48(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::cam_set_mode(lift_arg<s32>(ctx->r4));   // (native override: the original is game::orig::set_camera_mode)
}

extern "C" void func_800E4B54(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::cam_get_mode());   // (native override: the original is game::orig::camera_mode)
}

extern "C" void func_800E4B60(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::gce_special_camera_shot(lift_arg<s32>(ctx->r4), lift_arg<P<void>>(ctx->r5));   // (native override: the original is game::orig::special_camera_shot)
}

extern "C" void func_800E4B78(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::util_read_be32(lift_arg<P<void>>(ctx->r4)));   // (native override: the original is game::orig::read_be32)
}

extern "C" void func_800E4BA4(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::save_take_lock();   // (native override: the original is game::orig::take_save_lock)
}

extern "C" void func_800E4BC8(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::save_release_lock();   // (native override: the original is game::orig::release_save_lock)
}

extern "C" void func_800E4BEC(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::util_empty_800E4BEC();   // (native override: the original is game::orig::empty_800E4BEC)
}

extern "C" void func_800E4BF4(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<P<void>>(native::chs_pak_text_to_text(lift_arg<P<u8>>(ctx->r4), lift_arg<P<void>>(ctx->r5), lift_arg<s32>(ctx->r6)));   // (native override: the original is game::orig::pak_text_to_text)
}

extern "C" void func_800E4C60(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::util_empty_800E4C60();   // (native override: the original is game::orig::empty_800E4C60)
}

extern "C" void func_800E4C68(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::chs_read_pak_id_area();   // (native override: the original is game::orig::read_pak_id_area)
}

extern "C" void func_800E4CE8(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::hfs_spoil_pak_id_area();   // (native override: the original is game::orig::spoil_pak_id_area)
}

extern "C" void func_800E4DD8(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::core_scramble_pak_id_area();   // (native override: the original is game::orig::scramble_pak_id_area)
}

extern "C" void func_800E4E1C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::ctrl_select_controller_pak(lift_arg<s32>(ctx->r4)));   // (native override: the original is game::orig::select_controller_pak)
}

extern "C" void func_800E4E6C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = (gpr)(int64_t)(s32)native::pmc_find_game_note(lift_arg<s32>(ctx->r4));   // (native override: the original is game::orig::find_game_note)
}

extern "C" void func_800E4F80(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::glc_read_pak_notes(lift_arg<s32>(ctx->r4)));   // (native override: the original is game::orig::read_pak_notes)
}

extern "C" void func_800E511C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::misc_free_pak_notes();   // (native override: the original is game::orig::free_pak_notes)
}

extern "C" void func_800E514C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::sh_pak_note_text(lift_arg<s32>(ctx->r4)));   // (native override: the original is game::orig::pak_note_text)
}

extern "C" void func_800E518C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::sh_pak_note_size(lift_arg<s32>(ctx->r4)));   // (native override: the original is game::orig::pak_note_size)
}

extern "C" void func_800E51C8(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::util_pak_notes_used());   // (native override: the original is game::orig::pak_notes_used)
}

extern "C" void func_800E51D4(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::util_pak_notes_max());   // (native override: the original is game::orig::pak_notes_max)
}

extern "C" void func_800E51E0(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::util_pak_free_space());   // (native override: the original is game::orig::pak_free_space)
}

extern "C" void func_800E51EC(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::core_delete_pak_note(lift_arg<P<void>>(ctx->r4)));   // (native override: the original is game::orig::delete_pak_note)
}

extern "C" void func_800E522C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::gta_delete_pak_note_at(lift_arg<s32>(ctx->r4)));   // (native override: the original is game::orig::delete_pak_note_at)
}

extern "C" void func_800E52A0(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::save_repair_pak_id());   // (native override: the original is game::orig::repair_save_pak_id)
}

extern "C" void func_800E52EC(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::ctrl_check_rumble_pak(lift_arg<s32>(ctx->r4)));   // (native override: the original is game::orig::check_rumble_pak)
}

extern "C" void func_800E5324(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::ctrl_init_controller_pak(lift_arg<s32>(ctx->r4)));   // (native override: the original is game::orig::init_controller_pak)
}

extern "C" void func_800E5398(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::save_close_image_2();   // (native override: the original is game::orig::close_save_image_800E5398)
}

extern "C" void func_800E53C8(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = (gpr)(int64_t)(s32)native::ctrl_check_controller_pak(lift_arg<s32>(ctx->r4));   // (native override: the original is game::orig::check_controller_pak)
}

extern "C" void func_800E543C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = (gpr)(int64_t)(s32)native::core_find_game_note_locked(lift_arg<s32>(ctx->r4));   // (native override: the original is game::orig::find_game_note_locked)
}

extern "C" void func_800E547C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::save_write_to_pak());   // (native override: the original is game::orig::write_save_to_pak)
}

extern "C" void func_800E54D8(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::core_allocate_game_note());   // (native override: the original is game::orig::allocate_game_note)
}

extern "C" void func_800E5534(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::agm_pack_default_created_superstars();   // (native override: the original is game::orig::pack_default_created_superstars)
}

extern "C" void func_800E5660(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = (gpr)(int64_t)(s32)native::ctrl_save_to_controller_pak(lift_arg<s32>(ctx->r4));   // (native override: the original is game::orig::save_to_controller_pak)
}

extern "C" void func_800E56DC(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::save_read_from_pak());   // (native override: the original is game::orig::read_save_from_pak)
}

extern "C" void func_800E5744(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = (gpr)(int64_t)(s32)native::gea_load_created_superstars_from_pak(lift_arg<s32>(ctx->r4));   // (native override: the original is game::orig::load_created_superstars_from_pak)
}

extern "C" void func_800E5750(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::ui_fade_in_overlay_quad(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<s32>(ctx->r6), lift_arg<s32>(ctx->r7)));   // (native override: the original is game::orig::fade_in_overlay_quad)
}

extern "C" void func_800E57F8(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::ui_fade_out_overlay_quad(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<s32>(ctx->r6), lift_arg<s32>(ctx->r7)));   // (native override: the original is game::orig::fade_out_overlay_quad)
}

extern "C" void func_800E5890(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::cfg_run_wrestler_state_step(lift_arg<s32>(ctx->r4));   // (native override: the original is game::orig::run_wrestler_state_step)
}

extern "C" void func_800E58E0(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = (gpr)(int64_t)(s32)native::gea_save_created_superstars_to_pak(lift_arg<s32>(ctx->r4));   // (native override: the original is game::orig::save_created_superstars_to_pak)
}

extern "C" void func_800E5AF8(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::save_gb_buffer());   // (native override: the original is game::orig::gb_save_buffer)
}

extern "C" void func_800E5B04(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::hfs_read_gb_save());   // (native override: the original is game::orig::read_gb_save)
}

extern "C" void func_800E5BF4(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::save_write_gb_flags());   // (native override: the original is game::orig::write_gb_save_flags)
}

extern "C" void func_800E5C30(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::ssd_allocate_scene_actors();   // (native override: the original is game::orig::allocate_scene_actors)
}

extern "C" void func_800E5D50(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::sh_free_scene_actors();   // (native override: the original is game::orig::free_scene_actors)
}

extern "C" void func_800E5D74(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::sls_set_floor_height_at(lift_arg<P<void>>(ctx->r4), lift_arg<s32>(ctx->r5));   // (native override: the original is game::orig::set_floor_height_at)
}

extern "C" void func_800E5DA0(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::gea_wrestler_state_0_inactive(lift_arg<P<void>>(ctx->r4));   // (native override: the original is game::orig::wrestler_state_0_inactive)
}

extern "C" void func_800E5EB8(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::gce_wrestler_state_1_standing(lift_arg<P<void>>(ctx->r4), lift_arg<s32>(ctx->r6), lift_arg<s32>(ctx->r7));   // (native override: the original is game::orig::wrestler_state_1_standing)
}

extern "C" void func_800E5F3C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::util_scene_actor_value_2f8(lift_arg<s32>(ctx->r4)));   // (native override: the original is game::orig::scene_actor_value_2f8)
}

extern "C" void func_800E5F64(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::scene_look_point(lift_arg<s32>(ctx->r4), lift_arg<P<void>>(ctx->r5));   // (native override: the original is game::orig::scene_look_point)
}

extern "C" void func_800E6020(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::wrs_copy_wrestler_ground_place(lift_arg<s32>(ctx->r4), lift_arg<P<void>>(ctx->r5), lift_arg<s32>(ctx->r6));   // (native override: the original is game::orig::copy_wrestler_ground_place)
}

extern "C" void func_800E609C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<u32>(native::ssd_actor_animation_file(lift_arg<P<void>>(ctx->r4), lift_arg<s32>(ctx->r5)));   // (native override: the original is game::orig::actor_animation_file)
}

extern "C" void func_800E61FC(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::cam_set_actor_light(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<s32>(ctx->r6), lift_arg<s32>(ctx->r7), lift_arg<s32>((u32)*P<u32>((u32)ctx->r29 + 16)), lift_arg<s32>((u32)*P<u32>((u32)ctx->r29 + 20)));   // (native override: the original is game::orig::set_actor_light)
}

extern "C" void func_800E6274(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::scene_actor_frame(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5));   // (native override: the original is game::orig::pose_and_light_scene_actor)
}

extern "C" void func_800E638C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::pmc_wrestler_state_9_apron_r_or_l(lift_arg<P<void>>(ctx->r4));   // (native override: the original is game::orig::wrestler_state_9_apron_r_or_l)
}

extern "C" void func_800E6424(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::gcf_wrestler_state_21_crash_into_wall(lift_arg<P<void>>(ctx->r4));   // (native override: the original is game::orig::wrestler_state_21_crash_into_wall)
}

extern "C" void func_800E6540(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::tfs_actor_looks_changed(lift_arg<P<void>>(ctx->r4), lift_arg<s32>(ctx->r5)));   // (native override: the original is game::orig::actor_looks_changed)
}

extern "C" void func_800E65E8(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::qcs_copy_actor_looks(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5));   // (native override: the original is game::orig::copy_actor_looks)
}

extern "C" void func_800E6638(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::gcf_wrestler_state_23_staggered_into_ropes(lift_arg<P<void>>(ctx->r4), lift_arg<s32>(ctx->r7));   // (native override: the original is game::orig::wrestler_state_23_staggered_into_ropes)
}

extern "C" void func_800E665C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::wr_set_title_holder(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<s32>(ctx->r6), lift_arg<s32>(ctx->r7), lift_arg<u8>((u32)*P<u32>((u32)ctx->r29 + 16)));   // (native override: the original is game::orig::set_title_holder)
}

extern "C" void func_800E66E4(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::glc_fill_default_title_holders(lift_arg<s32>(ctx->r4));   // (native override: the original is game::orig::fill_default_title_holders)
}

extern "C" void func_800E67F0(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::gld_wrestler_state_27_taunt(lift_arg<P<void>>(ctx->r4));   // (native override: the original is game::orig::wrestler_state_27_taunt)
}

extern "C" void func_800E6824(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::gam_set_actor_belt(lift_arg<s32>(ctx->r4));   // (native override: the original is game::orig::set_actor_belt)
}

extern "C" void func_800E6AB8(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::lkd_step_actor_model_load(lift_arg<s32>(ctx->r4));   // (native override: the original is game::orig::step_actor_model_load)
}

extern "C" void func_800E6DDC(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::util_actor_looks(lift_arg<s32>(ctx->r4)));   // (native override: the original is game::orig::actor_looks)
}

extern "C" void func_800E6E04(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::util_set_actor_size(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5));   // (native override: the original is game::orig::set_actor_size)
}

extern "C" void func_800E6E2C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::util_actor_is_hidden(lift_arg<s32>(ctx->r4)));   // (native override: the original is game::orig::actor_is_hidden)
}

extern "C" void func_800E6E58(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::core_actor_hidden_or_loading(lift_arg<s32>(ctx->r4)));   // (native override: the original is game::orig::actor_hidden_or_loading)
}

extern "C" void func_800E6EBC(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::lkd_update_front_end_actors();   // (native override: the original is game::orig::update_front_end_actors)
}

extern "C" void func_800E7180(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::util_always_zero_800E7180());   // (native override: the original is game::orig::always_zero_800E7180)
}

extern "C" void func_800E7188(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::menu_load_move_name_files());   // (native override: the original is game::orig::load_move_name_files)
}

extern "C" void func_800E7238(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::ssd_load_move_tables();   // (native override: the original is game::orig::load_move_tables)
}

extern "C" void func_800E7380(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::caa_wrestler_state_28_taunt_with_man(lift_arg<P<void>>(ctx->r4));   // (native override: the original is game::orig::wrestler_state_28_taunt_with_man)
}

extern "C" void func_800E7404(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::awa_free_move_tables();   // (native override: the original is game::orig::free_move_tables)
}

extern "C" void func_800E7498(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::gcf_wrestler_state_29_dodge_running_man(lift_arg<P<void>>(ctx->r4));   // (native override: the original is game::orig::wrestler_state_29_dodge_running_man)
}

extern "C" void func_800E74B8_ovl_a(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::ovl_slot_choice_position(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5)));   // (native override: the original is game::orig::slot_choice_position)
}

extern "C" void func_800E7558(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<u32>(native::tfs_slot_choice(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5)));   // (native override: the original is game::orig::slot_choice)
}

extern "C" void func_800E75E0(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<u32>(native::wh_slot_choice_move(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5)));   // (native override: the original is game::orig::slot_choice_move)
}

extern "C" void func_800E7610(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<u32>(native::wh_choice_move_table_byte(lift_arg<s32>(ctx->r4)));   // (native override: the original is game::orig::choice_move_table_byte)
}

extern "C" void func_800E7644(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::wrs_moves_placeholder_text(lift_arg<u32>(ctx->r4)));   // (native override: the original is game::orig::moves_placeholder_text)
}

extern "C" void func_800E7658(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::caa_wrestler_state_30_after_dodge(lift_arg<P<void>>(ctx->r4));   // (native override: the original is game::orig::wrestler_state_30_after_dodge)
}

extern "C" void func_800E7698(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::wh_slot_allowed_for_kind(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<s32>(ctx->r6)));   // (native override: the original is game::orig::slot_allowed_for_kind)
}

extern "C" void func_800E76D0_ovl_a(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::ovl_build_slot_lists(lift_arg<u32>(ctx->r4), lift_arg<s32>(ctx->r5));   // (native override: the original is game::orig::build_slot_lists)
}

extern "C" void func_800E7778(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::gce_wrestler_state_46_dazed_after_move(lift_arg<P<void>>(ctx->r4));   // (native override: the original is game::orig::wrestler_state_46_dazed_after_move)
}

extern "C" void func_800E77D8(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::tfs_pack_or_unpack_moveset_moves(lift_arg<P<u16>>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<s32>(ctx->r6));   // (native override: the original is game::orig::pack_or_unpack_moveset_moves)
}

extern "C" void func_800E78BC(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::wh_pack_moveset_moves(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5));   // (native override: the original is game::orig::pack_moveset_moves)
}

extern "C" void func_800E7904(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::wh_unpack_moveset_moves(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5));   // (native override: the original is game::orig::unpack_moveset_moves)
}

extern "C" void func_800E7948(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::wrs_unpacked_moveset_move(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5)));   // (native override: the original is game::orig::unpacked_moveset_move)
}

extern "C" void func_800E79C0(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::wrs_pack_or_unpack_moveset_abilities(lift_arg<P<u16>>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<s32>(ctx->r6));   // (native override: the original is game::orig::pack_or_unpack_moveset_abilities)
}

extern "C" void func_800E7A5C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::wh_pack_moveset_abilities(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5));   // (native override: the original is game::orig::pack_moveset_abilities)
}

extern "C" void func_800E7AA4(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::wh_unpack_moveset_abilities(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5));   // (native override: the original is game::orig::unpack_moveset_abilities)
}

extern "C" void func_800E7AD4(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::cfg_wrestler_state_47_starts_bleeding(lift_arg<P<void>>(ctx->r4));   // (native override: the original is game::orig::wrestler_state_47_starts_bleeding)
}

extern "C" void func_800E7AE8(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::wrs_unpacked_moveset_ability(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5)));   // (native override: the original is game::orig::unpacked_moveset_ability)
}

extern "C" void func_800E7B54_ovl_a(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::ovl_fill_slot_move_animations(lift_arg<P<u8>>(ctx->r4), lift_arg<s32>(ctx->r5));   // (native override: the original is game::orig::fill_slot_move_animations)
}

extern "C" void func_800E7BF8_ovl_a(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<u32>(native::ovl_slot_move_animation(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5)));   // (native override: the original is game::orig::slot_move_animation)
}

extern "C" void func_800E7C18(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::maf_load_actor_moveset(lift_arg<P<void>>(ctx->r4));   // (native override: the original is game::orig::load_actor_moveset)
}

extern "C" void func_800E7CA0(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::gce_wrestler_state_48_back_to_standing(lift_arg<P<void>>(ctx->r4));   // (native override: the original is game::orig::wrestler_state_48_back_to_standing)
}

extern "C" void func_800E7F70(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::wrs_list_group_slots(lift_arg<s32>(ctx->r4)));   // (native override: the original is game::orig::list_group_slots)
}

extern "C" void func_800E7FC0(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::gla_wrestler_state_49_lying_on_mat(lift_arg<P<void>>(ctx->r4), lift_arg<s32>(ctx->r7));   // (native override: the original is game::orig::wrestler_state_49_lying_on_mat)
}

extern "C" void func_800E801C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<P<void>>(native::qcs_list_page_groups(lift_arg<s32>(ctx->r4)));   // (native override: the original is game::orig::list_page_groups)
}

extern "C" void func_800E80E0(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::brc_slot_choice_row_less_lists(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5)));   // (native override: the original is game::orig::slot_choice_row_less_lists)
}

extern "C" void func_800E815C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::caa_set_slot_move(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5)));   // (native override: the original is game::orig::set_slot_move)
}

extern "C" void func_800E834C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::qcs_find_in_choice_list(lift_arg<s32>(ctx->r4)));   // (native override: the original is game::orig::find_in_choice_list)
}

extern "C" void func_800E83A0(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::qcs_move_choice_name(lift_arg<u32>(ctx->r4), lift_arg<u32>(ctx->r5)));   // (native override: the original is game::orig::move_choice_name)
}

extern "C" void func_800E845C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::wrs_slot_choice_animation(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5)));   // (native override: the original is game::orig::slot_choice_animation)
}

extern "C" void func_800E848C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::gcf_wrestler_state_50_rising(lift_arg<P<void>>(ctx->r4));   // (native override: the original is game::orig::wrestler_state_50_rising)
}

extern "C" void func_800E84CC(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = (gpr)(int64_t)(s32)native::glc_move_preview_staging(lift_arg<s32>(ctx->r4));   // (native override: the original is game::orig::move_preview_staging)
}

extern "C" void func_800E859C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::wrs_slot_choice_move_record(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5)));   // (native override: the original is game::orig::slot_choice_move_record)
}

extern "C" void func_800E8608(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::wrs_slot_choice_move_flags(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5)));   // (native override: the original is game::orig::slot_choice_move_flags)
}

extern "C" void func_800E866C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::glc_wrestler_state_51_stagger_recover(lift_arg<P<void>>(ctx->r4));   // (native override: the original is game::orig::wrestler_state_51_stagger_recover)
}

extern "C" void func_800E867C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::qcs_find_moves_page_entry(lift_arg<s32>(ctx->r4)));   // (native override: the original is game::orig::find_moves_page_entry)
}

extern "C" void func_800E86EC(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::tfs_slot_ko_blood_bits(lift_arg<s32>(ctx->r4)));   // (native override: the original is game::orig::slot_ko_blood_bits)
}

extern "C" void func_800E873C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::gwm_wrestler_state_53_staggering_back(lift_arg<P<void>>(ctx->r4));   // (native override: the original is game::orig::wrestler_state_53_staggering_back)
}

extern "C" void func_800E8754(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::util_always_zero_800E8754());   // (native override: the original is game::orig::always_zero_800E8754)
}

extern "C" void func_800E875C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::wrs_count_ko_blood_moves();   // (native override: the original is game::orig::count_ko_blood_moves)
}

extern "C" void func_800E87E0(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::chs_step_fade_toward(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5)));   // (native override: the original is game::orig::step_fade_toward)
}

extern "C" void func_800E883C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::gta_show_message_page(lift_arg<u32>(ctx->r4));   // (native override: the original is game::orig::show_message_page)
}

extern "C" void func_800E88AC(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::hfs_run_yes_no_choice(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5)));   // (native override: the original is game::orig::run_yes_no_choice)
}

extern "C" void func_800E8A60(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::brc_ask_to_save_to_pak());   // (native override: the original is game::orig::ask_to_save_to_pak)
}

extern "C" void func_800E8A70(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::gwm_wrestler_state_76_guarding(lift_arg<P<void>>(ctx->r4));   // (native override: the original is game::orig::wrestler_state_76_guarding)
}

extern "C" void func_800E8B14(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::awa_load_settings_after_message());   // (native override: the original is game::orig::load_settings_after_message)
}

extern "C" void func_800E8BA0(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = (gpr)(int64_t)(s32)native::mn_wait_message_page_2();   // (native override: the original is game::orig::wait_message_page_2)
}

extern "C" void func_800E8BBC(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::gce_run_save_problem_screen());   // (native override: the original is game::orig::run_save_problem_screen)
}

extern "C" void func_800E8D28(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::maf_wrestler_state_77_guard_hit(lift_arg<P<void>>(ctx->r4));   // (native override: the original is game::orig::wrestler_state_77_guard_hit)
}

extern "C" void func_800E8F1C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::gwm_wrestler_state_85_move_attacker(lift_arg<s32>(ctx->r4));   // (native override: the original is game::orig::wrestler_state_85_move_attacker)
}

extern "C" void func_800E8F74(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::lkd_return_from_save_screen();   // (native override: the original is game::orig::return_from_save_screen)
}

extern "C" void func_800E9174(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::cfg_wrestler_state_86_move_receiver(lift_arg<P<void>>(ctx->r4));   // (native override: the original is game::orig::wrestler_state_86_move_receiver)
}

extern "C" void func_800E91A0(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::title_save_screen(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5));   // (native override: the original is game::orig::start_save_screen)
}

extern "C" void func_800E91D0(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::caa_draw_pak_notes_list(lift_arg<s32>(ctx->r4));   // (native override: the original is game::orig::draw_pak_notes_list)
}

extern "C" void func_800E93D8(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::agm_wrestler_state_91_catch_running_man(lift_arg<P<void>>(ctx->r4));   // (native override: the original is game::orig::wrestler_state_91_catch_running_man)
}

extern "C" void func_800E947C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::gcf_run_pak_notes_screen();   // (native override: the original is game::orig::run_pak_notes_screen)
}

extern "C" void func_800E9480(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::agm_wrestler_state_92_caught_while_running(lift_arg<P<void>>(ctx->r4));   // (native override: the original is game::orig::wrestler_state_92_caught_while_running)
}

extern "C" void func_800E9534(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::ssd_wrestler_state_93_counterable_move_attacker(lift_arg<s32>(ctx->r4));   // (native override: the original is game::orig::wrestler_state_93_counterable_move_attacker)
}

extern "C" void func_800E95E0(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::hfs_wrestler_state_94_counterable_move_man(lift_arg<P<void>>(ctx->r4));   // (native override: the original is game::orig::wrestler_state_94_counterable_move_man)
}

extern "C" void func_800E9680(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::agm_wrestler_state_95_move_continues_attacker(lift_arg<s32>(ctx->r4));   // (native override: the original is game::orig::wrestler_state_95_move_continues_attacker)
}

extern "C" void func_800E9724(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::agm_wrestler_state_96_move_continues_man(lift_arg<P<void>>(ctx->r4));   // (native override: the original is game::orig::wrestler_state_96_move_continues_man)
}

extern "C" void func_800E9788(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::brc_ask_delete_pak_note();   // (native override: the original is game::orig::ask_delete_pak_note)
}

extern "C" void func_800E97B8(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::gwm_wrestler_state_99_lying_man_hit(lift_arg<P<void>>(ctx->r4));   // (native override: the original is game::orig::wrestler_state_99_lying_man_hit)
}

extern "C" void func_800E98A0(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::eng_ask_to_create_new_save();   // (native override: the original is game::orig::ask_to_create_new_save)
}

extern "C" void func_800E9908(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = (gpr)(int64_t)(s32)native::pmc_start_move_preview_animations(lift_arg<s32>(ctx->r4));   // (native override: the original is game::orig::start_move_preview_animations)
}

extern "C" void func_800E99D0(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::caa_start_move_preview(lift_arg<s32>(ctx->r4));   // (native override: the original is game::orig::start_move_preview)
}

extern "C" void func_800E9A54(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::htm_wrestler_state_100_strike_reversal_attacker(lift_arg<P<void>>(ctx->r4), lift_arg<s32>(ctx->r6));   // (native override: the original is game::orig::wrestler_state_100_strike_reversal_attacker)
}

extern "C" void func_800E9C44(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::gam_wrestler_state_101_strike_reversed_man(lift_arg<P<void>>(ctx->r4));   // (native override: the original is game::orig::wrestler_state_101_strike_reversed_man)
}

extern "C" void func_800E9C50(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::lkd_select_move_row_and_preview(lift_arg<s32>(ctx->r4));   // (native override: the original is game::orig::select_move_row_and_preview)
}

extern "C" void func_800E9CA0(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::lkd_show_move_preview_men();   // (native override: the original is game::orig::show_move_preview_men)
}

extern "C" void func_800E9D48(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::lkd_place_match_men_models();   // (native override: the original is game::orig::place_match_men_models)
}

extern "C" void func_800E9DA8(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::gam_wrestler_state_102_take_weapon_away(lift_arg<P<void>>(ctx->r4));   // (native override: the original is game::orig::wrestler_state_102_take_weapon_away)
}

extern "C" void func_800E9EBC(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::gam_draw_league_standings(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<s32>(ctx->r6));   // (native override: the original is game::orig::draw_league_standings)
}

extern "C" void func_800E9EC8(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::glc_wrestler_state_103_weapon_taken_away(lift_arg<P<void>>(ctx->r4));   // (native override: the original is game::orig::wrestler_state_103_weapon_taken_away)
}

extern "C" void func_800E9F90(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::pmc_wrestler_state_104_evade_blow(lift_arg<P<void>>(ctx->r4));   // (native override: the original is game::orig::wrestler_state_104_evade_blow)
}

extern "C" void func_800EA01C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::cfg_wrestler_state_105_strike_counter_attacker(lift_arg<P<void>>(ctx->r4));   // (native override: the original is game::orig::wrestler_state_105_strike_counter_attacker)
}

extern "C" void func_800EA1E4(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::cfg_wrestler_state_106_strike_countered_man(lift_arg<P<void>>(ctx->r4));   // (native override: the original is game::orig::wrestler_state_106_strike_countered_man)
}

extern "C" void func_800EA1F4(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::sh_draw_league_tie_message();   // (native override: the original is game::orig::draw_league_tie_message)
}

extern "C" void func_800EA24C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::pmc_run_league_end_question());   // (native override: the original is game::orig::run_league_end_question)
}

extern "C" void func_800EA368(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<u32>(native::pmc_league_result());   // (native override: the original is game::orig::league_result)
}

extern "C" void func_800EA3CC(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::ssd_wrestler_state_107_l_stance(lift_arg<P<void>>(ctx->r4));   // (native override: the original is game::orig::wrestler_state_107_l_stance)
}

extern "C" void func_800EA46C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::util_empty_800EA46C();   // (native override: the original is game::orig::empty_800EA46C)
}

extern "C" void func_800EA474(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::brc_wrestler_state_108_grapple_shove(lift_arg<P<void>>(ctx->r4));   // (native override: the original is game::orig::wrestler_state_108_grapple_shove)
}

extern "C" void func_800EA474_ovl_a(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::ovl_draw_league_playoff_names();   // (native override: the original is game::orig::draw_league_playoff_names)
}

extern "C" void func_800EA4F0(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::pmc_wrestler_state_109_shoved_off_grapple(lift_arg<P<void>>(ctx->r4));   // (native override: the original is game::orig::wrestler_state_109_shoved_off_grapple)
}

extern "C" void func_800EA504(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::pmc_reveal_text_lines(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<s32>(ctx->r6));   // (native override: the original is game::orig::reveal_text_lines)
}

extern "C" void func_800EA574(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::gcf_wrestler_state_131_double_team_lead(lift_arg<P<void>>(ctx->r4), lift_arg<s32>(ctx->r5));   // (native override: the original is game::orig::wrestler_state_131_double_team_lead)
}

extern "C" void func_800EA5D0(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::ui_reveal_text_page(lift_arg<s32>(ctx->r4));   // (native override: the original is game::orig::reveal_text_page)
}

extern "C" void func_800EA5F0(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::ssd_entrance_match_codes());   // (native override: the original is game::orig::entrance_match_codes)
}

extern "C" void func_800EA6DC(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::ssd_sequence_song_code());   // (native override: the original is game::orig::sequence_song_code)
}

extern "C" void func_800EA6E4(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::gam_wrestler_state_132_double_team_partner(lift_arg<P<void>>(ctx->r4), lift_arg<s32>(ctx->r5));   // (native override: the original is game::orig::wrestler_state_132_double_team_partner)
}

extern "C" void func_800EA774(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::lkd_run_front_end_sequence_step(lift_arg<s32>(ctx->r4));   // (native override: the original is game::orig::run_front_end_sequence_step)
}

extern "C" void func_800EA814(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::ama_wrestler_state_133_double_teamed_man(lift_arg<P<void>>(ctx->r4));   // (native override: the original is game::orig::wrestler_state_133_double_teamed_man)
}

extern "C" void func_800EA8FC(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::gea_wrestler_state_136_catch_man_in_air(lift_arg<P<void>>(ctx->r4));   // (native override: the original is game::orig::wrestler_state_136_catch_man_in_air)
}

extern "C" void func_800EAA08(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::ama_wrestler_state_137_caught_in_air(lift_arg<P<void>>(ctx->r4));   // (native override: the original is game::orig::wrestler_state_137_caught_in_air)
}

extern "C" void func_800EAAE4(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::caa_wrestler_state_151_at_rising_man(lift_arg<P<void>>(ctx->r4));   // (native override: the original is game::orig::wrestler_state_151_at_rising_man)
}

extern "C" void func_800EAC40(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::glc_wrestler_state_152_rising_man_stopped(lift_arg<P<void>>(ctx->r4));   // (native override: the original is game::orig::wrestler_state_152_rising_man_stopped)
}

extern "C" void func_800EAD70(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::gam_wrestler_state_158_step_over_lying_man(lift_arg<P<void>>(ctx->r4));   // (native override: the original is game::orig::wrestler_state_158_step_over_lying_man)
}

extern "C" void func_800EAEDC(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::gcf_wrestler_state_159_hop_over_lying_man(lift_arg<P<void>>(ctx->r4));   // (native override: the original is game::orig::wrestler_state_159_hop_over_lying_man)
}

extern "C" void func_800EB51C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::ssd_wrestler_state_210_ring_center_pose_test(lift_arg<P<void>>(ctx->r4));   // (native override: the original is game::orig::wrestler_state_210_ring_center_pose_test)
}

extern "C" void func_800EB5E0(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::ama_set_wrestler_state(lift_arg<P<void>>(ctx->r4), lift_arg<s32>(ctx->r5));   // (native override: the original is game::orig::set_wrestler_state)
}

extern "C" void func_800EB6D4(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::wh_change_state(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5));   // (native override: the original is game::orig::change_state)
}

extern "C" void func_800EB704(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::wh_set_state_letting_go(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5));   // (native override: the original is game::orig::set_state_letting_go)
}

extern "C" void func_800EB730(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::wh_change_state_letting_go(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5));   // (native override: the original is game::orig::change_state_letting_go)
}

extern "C" void func_800EB760(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::wh_clear_partner_links(lift_arg<P<void>>(ctx->r4));   // (native override: the original is game::orig::clear_partner_links)
}

extern "C" void func_800EB77C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::awa_set_pair_states(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<s32>(ctx->r6), lift_arg<s32>(ctx->r7));   // (native override: the original is game::orig::set_pair_states)
}

extern "C" void func_800EB7DC(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::wh_change_pair_states(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<s32>(ctx->r6), lift_arg<s32>(ctx->r7));   // (native override: the original is game::orig::change_pair_states)
}

extern "C" void func_800EB824(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::wrs_put_pair_in_states_linked(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<s32>(ctx->r6), lift_arg<s32>(ctx->r7));   // (native override: the original is game::orig::put_pair_in_states_linked)
}

extern "C" void func_800EB8B0(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::tfs_clear_links_to_man(lift_arg<P<void>>(ctx->r4));   // (native override: the original is game::orig::clear_links_to_man)
}

extern "C" void func_800EB948(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::eng_set_phase(lift_arg<P<void>>(ctx->r4), lift_arg<s32>(ctx->r5));   // (native override: the original is game::orig::set_phase)
}

extern "C" void func_800EB970(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::agm_within_reach(lift_arg<s32>(ctx->r4), lift_arg<P<void>>(ctx->r5), __builtin_bit_cast(f32, (u32)ctx->r6), lift_arg<P<s32>>(ctx->r7), lift_arg<s32>((u32)*P<u32>((u32)ctx->r29 + 16))));   // (native override: the original is game::orig::within_reach)
}

extern "C" void func_800EB9C0(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::tfs_shuffle_words(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5));   // (native override: the original is game::orig::shuffle_words)
}

extern "C" void func_800EBA84(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::pmc_turn_toward(lift_arg<P<void>>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<s32>(ctx->r6), lift_arg<s32>(ctx->r7)));   // (native override: the original is game::orig::turn_toward)
}

extern "C" void func_800EBA98(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::tfs_shuffle_bytes(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5));   // (native override: the original is game::orig::shuffle_bytes)
}

extern "C" void func_800EBB28(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::awa_set_slide_vector(lift_arg<P<void>>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<s32>(ctx->r6), lift_arg<s32>(ctx->r7));   // (native override: the original is game::orig::set_slide_vector)
}

extern "C" void func_800EBB68(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::ssd_set_story_phase(lift_arg<s32>(ctx->r4));   // (native override: the original is game::orig::set_story_phase)
}

extern "C" void func_800EBBB4(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::wh_snap_position_to_body(lift_arg<s32>(ctx->r4));   // (native override: the original is game::orig::snap_position_to_body)
}

extern "C" void func_800EBBF4(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::phys_snap_to_rope_line(lift_arg<P<void>>(ctx->r4), lift_arg<P<void>>(ctx->r5));   // (native override: the original is game::orig::snap_to_rope_line)
}

extern "C" void func_800EBC40(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::lkd_set_story_slot_extras(lift_arg<s32>(ctx->r4), lift_arg<u32>(ctx->r5), lift_arg<s32>(ctx->r6), lift_arg<s32>(ctx->r7));   // (native override: the original is game::orig::set_story_slot_extras)
}

extern "C" void func_800EBCA8(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::gta_side_of_man(lift_arg<P<void>>(ctx->r4), lift_arg<s32>(ctx->r5)));   // (native override: the original is game::orig::side_of_man)
}

extern "C" void func_800EBE0C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::save_set_story_participant(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5));   // (native override: the original is game::orig::set_story_participant)
}

extern "C" void func_800EBE94(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::tfs_superstar_in_story_list(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5)));   // (native override: the original is game::orig::superstar_in_story_list)
}

extern "C" void func_800EBEF8(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<u32>(native::tfs_story_substitute_superstar(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5)));   // (native override: the original is game::orig::story_substitute_superstar)
}

extern "C" void func_800EBFDC(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<u32>(native::caa_story_match_role_man(lift_arg<s32>(ctx->r4), lift_arg<P<void>>(ctx->r5)));   // (native override: the original is game::orig::story_match_role_man)
}

extern "C" void func_800EC168(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<u32>(native::save_story_chapter_man(lift_arg<s32>(ctx->r4)));   // (native override: the original is game::orig::story_chapter_man)
}

extern "C" void func_800EC1C4(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::sls_superstar_free_for_story(lift_arg<s32>(ctx->r4)));   // (native override: the original is game::orig::superstar_free_for_story)
}

extern "C" void func_800EC238(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::core_maybe_let_lying_man_rise(lift_arg<P<void>>(ctx->r4), lift_arg<P<void>>(ctx->r5));   // (native override: the original is game::orig::maybe_let_lying_man_rise)
}

extern "C" void func_800EC2B0(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::gam_move_by_rope_rebound_file(lift_arg<P<void>>(ctx->r4));   // (native override: the original is game::orig::move_by_rope_rebound_file)
}

extern "C" void func_800EC354(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::ama_put_story_cast_in_slot(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<s32>(ctx->r6), lift_arg<s32>(ctx->r7), lift_arg<s32>((u32)*P<u32>((u32)ctx->r29 + 16))));   // (native override: the original is game::orig::put_story_cast_in_slot)
}

extern "C" void func_800EC6B4(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::brc_centre_story_chart_on_node();   // (native override: the original is game::orig::centre_story_chart_on_node)
}

extern "C" void func_800EC76C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::maf_scroll_story_chart();   // (native override: the original is game::orig::scroll_story_chart)
}

extern "C" void func_800EC7D8(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::wrs_move_file_for_man(lift_arg<P<void>>(ctx->r4), lift_arg<P<void>>(ctx->r5), lift_arg<s32>(ctx->r6)));   // (native override: the original is game::orig::move_file_for_man)
}

extern "C" void func_800EC880(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::wrs_set_current_move(lift_arg<P<void>>(ctx->r4), lift_arg<s32>(ctx->r5));   // (native override: the original is game::orig::set_current_move)
}

extern "C" void func_800EC8EC(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::wh_copy_move_to_other(lift_arg<P<void>>(ctx->r4), lift_arg<P<void>>(ctx->r5));   // (native override: the original is game::orig::copy_move_to_other)
}

extern "C" void func_800EC9EC(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::caa_build_story_chart();   // (native override: the original is game::orig::build_story_chart)
}

extern "C" void func_800ECC00(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::sls_story_chapter_of_node(lift_arg<s32>(ctx->r4)));   // (native override: the original is game::orig::story_chapter_of_node)
}

extern "C" void func_800ECC70(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::save_story_chart_node(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5)));   // (native override: the original is game::orig::story_chart_node)
}

extern "C" void func_800ECCA0(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::save_story_node_seen(lift_arg<s32>(ctx->r4)));   // (native override: the original is game::orig::story_node_seen)
}

extern "C" void func_800ECCC4(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::save_set_story_node_seen(lift_arg<s32>(ctx->r4));   // (native override: the original is game::orig::set_story_node_seen)
}

extern "C" void func_800ECE78(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::save_story_node_championship());   // (native override: the original is game::orig::story_node_championship)
}

extern "C" void func_800ECEC8(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::save_story_title_cleared(lift_arg<s32>(ctx->r4)));   // (native override: the original is game::orig::story_title_cleared)
}

extern "C" void func_800ECEEC(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::gce_continue_move(lift_arg<P<void>>(ctx->r4)));   // (native override: the original is game::orig::continue_move)
}

extern "C" void func_800ECEF0(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<u32>(native::hfs_continue_saved_story());   // (native override: the original is game::orig::continue_saved_story)
}

extern "C" void func_800ECFFC(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::tfs_save_story_progress();   // (native override: the original is game::orig::save_story_progress)
}

extern "C" void func_800ED0D8(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = (gpr)(int64_t)(s32)native::save_resume_story();   // (native override: the original is game::orig::resume_story)
}

extern "C" void func_800ED15C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::tfs_cleared_title_holder(lift_arg<s32>(ctx->r4)));   // (native override: the original is game::orig::cleared_title_holder)
}

extern "C" void func_800ED210(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::save_record_story_champion();   // (native override: the original is game::orig::record_story_champion)
}

extern "C" void func_800ED28C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::lkd_start_new_story());   // (native override: the original is game::orig::start_new_story)
}

extern "C" void func_800ED518(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::wrs_may_counter_move(lift_arg<P<void>>(ctx->r4), lift_arg<P<void>>(ctx->r5)));   // (native override: the original is game::orig::may_counter_move)
}

extern "C" void func_800ED5AC(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::hfs_start_move_turnaround(lift_arg<P<void>>(ctx->r4)));   // (native override: the original is game::orig::start_move_turnaround)
}

extern "C" void func_800ED628(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::gea_fill_cast_names(lift_arg<s32>(ctx->r4));   // (native override: the original is game::orig::fill_cast_names)
}

extern "C" void func_800ED6E8(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::gcf_state_after_animation(lift_arg<P<void>>(ctx->r4));   // (native override: the original is game::orig::state_after_animation)
}

extern "C" void func_800ED820(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::wrs_slot_of_first_champion());   // (native override: the original is game::orig::slot_of_first_champion)
}

extern "C" void func_800ED844(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::cam_state_bits(lift_arg<s32>(ctx->r4)));   // (native override: the original is game::orig::camera_state_bits)
}

extern "C" void func_800ED860(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::tfs_story_tag_side_code(lift_arg<s32>(ctx->r4)));   // (native override: the original is game::orig::story_tag_side_code)
}

extern "C" void func_800ED8F8(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::wh_target_slot_of(lift_arg<s32>(ctx->r4)));   // (native override: the original is game::orig::target_slot_of)
}

extern "C" void func_800ED91C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::wrs_swap_one_two_unless_participant_in_slot_0(lift_arg<s32>(ctx->r4)));   // (native override: the original is game::orig::swap_one_two_unless_participant_in_slot_0)
}

extern "C" void func_800ED924(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::phys_snap_to_rope_line_if_marked(lift_arg<P<void>>(ctx->r4)));   // (native override: the original is game::orig::snap_to_rope_line_if_marked)
}

extern "C" void func_800ED954(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::core_still_counts_in_match(lift_arg<P<void>>(ctx->r4)));   // (native override: the original is game::orig::still_counts_in_match)
}

extern "C" void func_800ED958(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::gce_story_condition_holds(lift_arg<u32>(ctx->r4), lift_arg<s32>(ctx->r5)));   // (native override: the original is game::orig::story_condition_holds)
}

extern "C" void func_800ED9C4(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::pmc_match_play_on_hold());   // (native override: the original is game::orig::match_play_on_hold)
}

extern "C" void func_800EDA98(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::misc_add_file_down_time_to_lying_target(lift_arg<P<void>>(ctx->r4));   // (native override: the original is game::orig::add_file_down_time_to_lying_target)
}

extern "C" void func_800EDACC(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::gam_special_move_available(lift_arg<P<void>>(ctx->r4), lift_arg<P<void>>(ctx->r5), lift_arg<s32>(ctx->r6)));   // (native override: the original is game::orig::special_move_available)
}

extern "C" void func_800EDC84(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::phys_no_one_at_ring_steps(lift_arg<s32>(ctx->r4)));   // (native override: the original is game::orig::no_one_at_ring_steps)
}

extern "C" void func_800EDD84(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::hfs_story_rank_condition(lift_arg<u32>(ctx->r4)));   // (native override: the original is game::orig::story_rank_condition)
}

extern "C" void func_800EDFBC(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::chs_set_participant_from_chapter_match();   // (native override: the original is game::orig::set_participant_from_chapter_match)
}

extern "C" void func_800EE064(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::wrs_any_wrestler_changing_area());   // (native override: the original is game::orig::any_wrestler_changing_area)
}

extern "C" void func_800EE084(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::ama_record_rumble_history(lift_arg<P<s16>>(ctx->r4));   // (native override: the original is game::orig::record_rumble_history)
}

extern "C" void func_800EE0B8(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::sls_anyone_in_door_shove());   // (native override: the original is game::orig::anyone_in_door_shove)
}

extern "C" void func_800EE1E4(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::maf_break_backstage_object_at_impact(lift_arg<P<void>>(ctx->r4));   // (native override: the original is game::orig::break_backstage_object_at_impact)
}

extern "C" void func_800EE3B0(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::agm_apply_vertical_velocity(lift_arg<P<void>>(ctx->r4));   // (native override: the original is game::orig::apply_vertical_velocity)
}

extern "C" void func_800EE3C4(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::save_story_match_place(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5)));   // (native override: the original is game::orig::story_match_place)
}

extern "C" void func_800EE4D4(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::brc_hit_sound_for_record(lift_arg<P<void>>(ctx->r4)));   // (native override: the original is game::orig::hit_sound_for_record)
}

extern "C" void func_800EE4FC(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<u32>(native::save_story_value_code(lift_arg<s32>(ctx->r4)));   // (native override: the original is game::orig::story_value_code)
}

extern "C" void func_800EE548(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::sh_empty_800EE548();   // (native override: the original is game::orig::empty_800EE548)
}

extern "C" void func_800EE554(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::aud_hit_sound_for_record_tail(lift_arg<P<void>>(ctx->r4)));   // (native override: the original is game::orig::hit_sound_for_record_tail)
}

extern "C" void func_800EE55C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::awa_swap_match_slots(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5));   // (native override: the original is game::orig::swap_match_slots)
}

extern "C" void func_800EE594(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::teams_slots_in_play_mask());   // (native override: the original is game::orig::slots_in_play_mask)
}

extern "C" void func_800EE5D8(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::wrs_slots_marked_8c_800_mask());   // (native override: the original is game::orig::slots_marked_8c_800_mask)
}

extern "C" void func_800EE640(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::phys_slots_on_cage_wall_mask());   // (native override: the original is game::orig::slots_on_cage_wall_mask)
}

extern "C" void func_800EE640_ovl_a(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::ovl_set_up_story_match();   // (native override: the original is game::orig::set_up_story_match)
}

extern "C" void func_800EE69C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::sls_cage_wall_climber_in_quadrant_2());   // (native override: the original is game::orig::cage_wall_climber_in_quadrant_2)
}

extern "C" void func_800EE768(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = (gpr)(int64_t)(s32)native::gwm_move_on_cage_wall_by_stick(lift_arg<P<void>>(ctx->r4), lift_arg<s32>(ctx->r5));   // (native override: the original is game::orig::move_on_cage_wall_by_stick)
}

extern "C" void func_800EEA14(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = (gpr)(int64_t)(s32)native::gcf_set_cage_climb_step(lift_arg<P<void>>(ctx->r4), lift_arg<s32>(ctx->r5));   // (native override: the original is game::orig::set_cage_climb_step)
}

extern "C" void func_800EEB0C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::sls_story_choice_condition());   // (native override: the original is game::orig::story_choice_condition)
}

extern "C" void func_800EEBAC(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::hfs_finish_story());   // (native override: the original is game::orig::finish_story)
}

extern "C" void func_800EEC9C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::tfs_try_climb_cage_from_ring(lift_arg<P<void>>(ctx->r4)));   // (native override: the original is game::orig::try_climb_cage_from_ring)
}

extern "C" void func_800EECE0(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = (gpr)(int64_t)(s32)native::ama_check_story_retries();   // (native override: the original is game::orig::check_story_retries)
}

extern "C" void func_800EED7C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::gce_wrestler_state_194_cage_whip_corner_attacker(lift_arg<P<void>>(ctx->r4));   // (native override: the original is game::orig::wrestler_state_194_cage_whip_corner_attacker)
}

extern "C" void func_800EEE28(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::lkd_advance_story());   // (native override: the original is game::orig::advance_story)
}

extern "C" void func_800EEFE0(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = (gpr)(int64_t)(s32)native::gcf_run_story_node(lift_arg<s32>(ctx->r4));   // (native override: the original is game::orig::run_story_node)
}

extern "C" void func_800EF0AC(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::gcf_wrestler_state_195_cage_whip_corner_man(lift_arg<P<void>>(ctx->r4));   // (native override: the original is game::orig::wrestler_state_195_cage_whip_corner_man)
}

extern "C" void func_800EF190(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::chs_story_result_screen());   // (native override: the original is game::orig::story_result_screen)
}

extern "C" void func_800EF24C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::util_get_word_80102B38());   // (native override: the original is game::orig::get_word_80102B38)
}

extern "C" void func_800EF258(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::gwm_wrestler_state_196_climb_over_cage_top(lift_arg<P<void>>(ctx->r4));   // (native override: the original is game::orig::wrestler_state_196_climb_over_cage_top)
}

extern "C" void func_800EF258_ovl_a(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::ovl_run_story_page_frame();   // (native override: the original is game::orig::run_story_page_frame)
}

extern "C" void func_800EF384(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::brc_put_superstar_in_match_slot(lift_arg<s32>(ctx->r4), lift_arg<u32>(ctx->r5));   // (native override: the original is game::orig::put_superstar_in_match_slot)
}

extern "C" void func_800EF4E0(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::gcf_wrestler_state_197_drop_from_cage_top(lift_arg<P<void>>(ctx->r4));   // (native override: the original is game::orig::wrestler_state_197_drop_from_cage_top)
}

extern "C" void func_800EF66C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::caa_wrestler_state_198_knocked_on_cage_wall(lift_arg<P<void>>(ctx->r4), lift_arg<s32>(ctx->r7));   // (native override: the original is game::orig::wrestler_state_198_knocked_on_cage_wall)
}

extern "C" void func_800EF760(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::ui_scene_text_or_empty(lift_arg<s32>(ctx->r4)));   // (native override: the original is game::orig::scene_text_or_empty)
}

extern "C" void func_800EF798(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::htm_draw_text_bubble_frame(lift_arg<P<P<s32>>>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<s32>(ctx->r6), lift_arg<u32>(ctx->r7), lift_arg<s32>((u32)*P<u32>((u32)ctx->r29 + 16)), lift_arg<s32>((u32)*P<u32>((u32)ctx->r29 + 20)));   // (native override: the original is game::orig::draw_text_bubble_frame)
}

extern "C" void func_800EF7D4(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::gam_wrestler_state_199_on_cage_wall(lift_arg<P<void>>(ctx->r4));   // (native override: the original is game::orig::wrestler_state_199_on_cage_wall)
}

extern "C" void func_800EF950(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::gwm_wrestler_state_200_climb_cage_from_ring(lift_arg<P<void>>(ctx->r4));   // (native override: the original is game::orig::wrestler_state_200_climb_cage_from_ring)
}

extern "C" void func_800EFB5C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::agm_draw_text_lines_typed(lift_arg<P<s32>>(ctx->r4), lift_arg<P<P<void>>>(ctx->r5), lift_arg<s32>(ctx->r6), lift_arg<s32>(ctx->r7), lift_arg<s32>((u32)*P<u32>((u32)ctx->r29 + 16)), lift_arg<s32>((u32)*P<u32>((u32)ctx->r29 + 20)), lift_arg<s32>((u32)*P<u32>((u32)ctx->r29 + 24))));   // (native override: the original is game::orig::draw_text_lines_typed)
}

extern "C" void func_800EFB70(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::glc_wrestler_state_202_jolted_on_cage_wall(lift_arg<P<void>>(ctx->r4), lift_arg<s32>(ctx->r7));   // (native override: the original is game::orig::wrestler_state_202_jolted_on_cage_wall)
}

extern "C" void func_800EFC6C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::gam_wrestler_state_203_running_attack_at_cage_climber(lift_arg<P<void>>(ctx->r4));   // (native override: the original is game::orig::wrestler_state_203_running_attack_at_cage_climber)
}

extern "C" void func_800EFCC4(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::cfg_draw_choice_lines(lift_arg<P<P<void>>>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<s32>(ctx->r6), lift_arg<s32>(ctx->r7), lift_arg<s32>((u32)*P<u32>((u32)ctx->r29 + 16)), lift_arg<s32>((u32)*P<u32>((u32)ctx->r29 + 20)));   // (native override: the original is game::orig::draw_choice_lines)
}

extern "C" void func_800EFDB4(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::glc_wrestler_state_205_pull_man_off_cage(lift_arg<P<void>>(ctx->r4));   // (native override: the original is game::orig::wrestler_state_205_pull_man_off_cage)
}

extern "C" void func_800EFE90(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::ama_wrestler_state_206_pulled_off_cage(lift_arg<P<void>>(ctx->r4));   // (native override: the original is game::orig::wrestler_state_206_pulled_off_cage)
}

extern "C" void func_800EFFB8(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::htm_cage_climber_hit_outcome(lift_arg<P<void>>(ctx->r4), lift_arg<s32>(ctx->r5));   // (native override: the original is game::orig::cage_climber_hit_outcome)
}

extern "C" void func_800EFFD4(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::hfs_draw_text_box_lines(lift_arg<P<s32>>(ctx->r4), lift_arg<P<P<void>>>(ctx->r5), lift_arg<s32>(ctx->r6));   // (native override: the original is game::orig::draw_text_box_lines)
}

extern "C" void func_800F00C0(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::gwm_draw_story_text_box(lift_arg<P<P<void>>>(ctx->r4));   // (native override: the original is game::orig::draw_story_text_box)
}

extern "C" void func_800F01B4(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::phys_cage_fall_file(lift_arg<P<void>>(ctx->r4)));   // (native override: the original is game::orig::cage_fall_file)
}

extern "C" void func_800F01E0(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::ama_ai_set_up_slot(lift_arg<s32>(ctx->r4));   // (native override: the original is game::orig::ai_set_up_slot)
}

extern "C" void func_800F04B8(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::agm_step_picture_script_track(lift_arg<s32>(ctx->r4), lift_arg<P<void>>(ctx->r5), lift_arg<P<void>>(ctx->r6));   // (native override: the original is game::orig::step_picture_script_track)
}

extern "C" void func_800F068C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = (gpr)(int64_t)(s32)native::gta_picture_loop_frame_data(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<s32>(ctx->r6));   // (native override: the original is game::orig::picture_loop_frame_data)
}

extern "C" void func_800F0B10(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::gta_big_font_glyph_index(lift_arg<s32>(ctx->r4)));   // (native override: the original is game::orig::big_font_glyph_index)
}

extern "C" void func_800F0B4C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::mn_big_font_glyph(lift_arg<s32>(ctx->r4)));   // (native override: the original is game::orig::big_font_glyph)
}

extern "C" void func_800F0B84(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<u32>(native::mn_big_font_glyph_width(lift_arg<s32>(ctx->r4)));   // (native override: the original is game::orig::big_font_glyph_width)
}

extern "C" void func_800F0BA4(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::tfs_measure_big_font_text(lift_arg<P<void>>(ctx->r4));   // (native override: the original is game::orig::measure_big_font_text)
}

extern "C" void func_800F0C50(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<u32>(native::hfs_draw_big_font_glyph(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<s32>(ctx->r6), lift_arg<s32>(ctx->r7)));   // (native override: the original is game::orig::draw_big_font_glyph)
}

extern "C" void func_800F0D04(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::qcs_tick_slot_clock(lift_arg<s32>(ctx->r4));   // (native override: the original is game::orig::tick_slot_clock)
}

extern "C" void func_800F0D58(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::gta_draw_big_font_text(lift_arg<P<void>>(ctx->r4));   // (native override: the original is game::orig::draw_big_font_text)
}

extern "C" void func_800F0DA4(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::gta_remember_last_plan(lift_arg<s32>(ctx->r4));   // (native override: the original is game::orig::remember_last_plan)
}

extern "C" void func_800F0DB8(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::agm_big_font_text_picture(lift_arg<s32>(ctx->r4)));   // (native override: the original is game::orig::big_font_text_picture)
}

extern "C" void func_800F0E0C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::chs_was_recent_plan(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5)));   // (native override: the original is game::orig::was_recent_plan)
}

extern "C" void func_800F0E78(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<u32>(native::qcs_count_recent_states(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<s32>(ctx->r6), lift_arg<s32>(ctx->r7)));   // (native override: the original is game::orig::count_recent_states)
}

extern "C" void func_800F0EA0(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::gea_draw_big_font_text_at(lift_arg<P<P<void>>>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<s32>(ctx->r6), lift_arg<s32>(ctx->r7), lift_arg<s32>((u32)*P<u32>((u32)ctx->r29 + 16)), lift_arg<s32>((u32)*P<u32>((u32)ctx->r29 + 20)));   // (native override: the original is game::orig::draw_big_font_text_at)
}

extern "C" void func_800F0EF0(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::glc2_ai_choose_by_place();   // (native override: the original is game::orig::ai_choose_by_place)
}

extern "C" void func_800F1138(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::misc_format_prefixed_number(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5));   // (native override: the original is game::orig::format_prefixed_number)
}

extern "C" void func_800F117C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::eng_prefixed_number_text(lift_arg<s32>(ctx->r4)));   // (native override: the original is game::orig::prefixed_number_text)
}

extern "C" void func_800F11E0(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::ui_draw_text_at_alpha(lift_arg<P<s32>>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<s32>(ctx->r6), lift_arg<s32>(ctx->r7), lift_arg<u16>((u32)*P<u32>((u32)ctx->r29 + 16)), lift_arg<u16>((u32)*P<u32>((u32)ctx->r29 + 20)));   // (native override: the original is game::orig::draw_text_at_alpha)
}

extern "C" void func_800F1240(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::hfs_draw_text_squeezed_to_width(lift_arg<P<P<void>>>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<s32>(ctx->r6), lift_arg<s32>(ctx->r7), lift_arg<s32>((u32)*P<u32>((u32)ctx->r29 + 16)), lift_arg<s32>((u32)*P<u32>((u32)ctx->r29 + 20)), lift_arg<s32>((u32)*P<u32>((u32)ctx->r29 + 24)));   // (native override: the original is game::orig::draw_text_squeezed_to_width)
}

extern "C" void func_800F13C4(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::gea_draw_thick_line(lift_arg<P<P<void>>>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<s32>(ctx->r6), lift_arg<s32>(ctx->r7), lift_arg<s32>((u32)*P<u32>((u32)ctx->r29 + 16)));   // (native override: the original is game::orig::draw_thick_line)
}

extern "C" void func_800F1634(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::brc_number_digits_text(lift_arg<s32>(ctx->r4)));   // (native override: the original is game::orig::number_digits_text)
}

extern "C" void func_800F1740(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::gwm_ai_choose_in_ring();   // (native override: the original is game::orig::ai_choose_in_ring)
}

extern "C" void func_800F1760(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::maf_draw_story_money_panel(lift_arg<P<P<void>>>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<s32>(ctx->r6), lift_arg<s32>(ctx->r7));   // (native override: the original is game::orig::draw_story_money_panel)
}

extern "C" void func_800F1B00(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::core_draw_story_chart_link(lift_arg<P<s32>>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<s32>(ctx->r6), lift_arg<s32>(ctx->r7), lift_arg<P<void>>((u32)*P<u32>((u32)ctx->r29 + 16)));   // (native override: the original is game::orig::draw_story_chart_link)
}

extern "C" void func_800F1B90(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::htm_draw_story_chart_panel(lift_arg<P<P<void>>>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<s32>(ctx->r6), lift_arg<s32>(ctx->r7));   // (native override: the original is game::orig::draw_story_chart_panel)
}

extern "C" void func_800F1EA4(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::gwm_ai_choose_by_target_situation();   // (native override: the original is game::orig::ai_choose_by_target_situation)
}

extern "C" void func_800F2028(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::glb_draw_story_panels(lift_arg<P<s32>>(ctx->r4));   // (native override: the original is game::orig::draw_story_panels)
}

extern "C" void func_800F2428(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::sls_ai_react_to_target_special());   // (native override: the original is game::orig::ai_react_to_target_special)
}

extern "C" void func_800F25D4(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::gea_ai_choose_at_target_near();   // (native override: the original is game::orig::ai_choose_at_target_near)
}

extern "C" void func_800F2860(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::util_set_scene_panel_set(lift_arg<s32>(ctx->r4));   // (native override: the original is game::orig::set_scene_panel_set)
}

extern "C" void func_800F286C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::core_reset_scene_overlays();   // (native override: the original is game::orig::reset_scene_overlays)
}

extern "C" void func_800F28CC(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::gta_draw_scene_overlays(lift_arg<P<s32>>(ctx->r4));   // (native override: the original is game::orig::draw_scene_overlays)
}

extern "C" void func_800F28E0(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::ai_chance_by_target_stamina());   // (native override: the original is game::orig::ai_chance_by_target_stamina)
}

extern "C" void func_800F2968(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::gcf_ai_choose_running_attack_plan(lift_arg<s32>(ctx->r4));   // (native override: the original is game::orig::ai_choose_running_attack_plan)
}

extern "C" void func_800F2B04(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::ai_defend_against_armed_target());   // (native override: the original is game::orig::ai_defend_against_armed_target)
}

extern "C" void func_800F2BBC(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::gwm_ai_choose_in_ring_target_outside();   // (native override: the original is game::orig::ai_choose_in_ring_target_outside)
}

extern "C" void func_800F312C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::gwm_ai_choose_on_apron_target_outside();   // (native override: the original is game::orig::ai_choose_on_apron_target_outside)
}

extern "C" void func_800F356C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::gce_ai_choose_on_apron_target_in_ring();   // (native override: the original is game::orig::ai_choose_on_apron_target_in_ring)
}

extern "C" void func_800F3D70(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::gcf_ai_choose_on_apron_in_tag_match();   // (native override: the original is game::orig::ai_choose_on_apron_in_tag_match)
}

extern "C" void func_800F4164(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::gwm_ai_choose_outside_target_in_ring();   // (native override: the original is game::orig::ai_choose_outside_target_in_ring)
}

extern "C" void func_800F473C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::sls_ai_choose_both_on_apron();   // (native override: the original is game::orig::ai_choose_both_on_apron)
}

extern "C" void func_800F49C8(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::ai_choose_elsewhere();   // (native override: the original is game::orig::ai_choose_elsewhere)
}

extern "C" void func_800F4B30(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::ai_try_special_choosers());   // (native override: the original is game::orig::ai_try_special_choosers)
}

extern "C" void func_800F4BAC(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::gwm_ai_try_switch_target());   // (native override: the original is game::orig::ai_try_switch_target)
}

extern "C" void func_800F51E4(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::gcf_ai_try_switch_target_in_tag_match());   // (native override: the original is game::orig::ai_try_switch_target_in_tag_match)
}

extern "C" void func_800F559C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::ai_press_c_right_when_free();   // (native override: the original is game::orig::ai_press_c_right_when_free)
}

extern "C" void func_800F5614(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::glc_ai_marked_man_check());   // (native override: the original is game::orig::ai_marked_man_check)
}

extern "C" void func_800F5770(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::gwm_ai_choose_help_for_partner());   // (native override: the original is game::orig::ai_choose_help_for_partner)
}

extern "C" void func_800F5D9C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::ai_partner_is_pinning());   // (native override: the original is game::orig::ai_partner_is_pinning)
}

extern "C" void func_800F5E5C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::gam_ai_choose_at_target_in_two_man_move());   // (native override: the original is game::orig::ai_choose_at_target_in_two_man_move)
}

extern "C" void func_800F609C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::ai_place_quadrant_code(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<s32>(ctx->r6)));   // (native override: the original is game::orig::ai_place_quadrant_code)
}

extern "C" void func_800F64AC(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::ai_option_byte_is_2());   // (native override: the original is game::orig::ai_option_byte_is_2)
}

extern "C" void func_800F6524(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::sls_ai_try_turnbuckle_dive_plan());   // (native override: the original is game::orig::ai_try_turnbuckle_dive_plan)
}

extern "C" void func_800F66B8(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = (gpr)(int64_t)(s32)native::ama_ai_try_plan_89();   // (native override: the original is game::orig::ai_try_plan_89)
}

extern "C" void func_800F6798(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::gam_ai_try_dive_from_apron());   // (native override: the original is game::orig::ai_try_dive_from_apron)
}

extern "C" void func_800F6B20(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::ama_ai_try_dive_over_ropes(lift_arg<s32>(ctx->r4)));   // (native override: the original is game::orig::ai_try_dive_over_ropes)
}

extern "C" void func_800F6D30(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::ama_ai_answer_target_grapple();   // (native override: the original is game::orig::ai_answer_target_grapple)
}

extern "C" void func_800F6FA4(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::caa_ai_answer_target_strike();   // (native override: the original is game::orig::ai_answer_target_strike)
}

extern "C" void func_800F7318(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::ai_use_special_or_pick_b();   // (native override: the original is game::orig::ai_use_special_or_pick_b)
}

extern "C" void func_800F7400(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::ai_use_special_or_pick_c();   // (native override: the original is game::orig::ai_use_special_or_pick_c)
}

extern "C" void func_800F7508(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::ai_use_special_or_pick();   // (native override: the original is game::orig::ai_use_special_or_pick)
}

extern "C" void func_800F75A8(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::gwm_ai_choose_at_target_in_corner();   // (native override: the original is game::orig::ai_choose_at_target_in_corner)
}

extern "C" void func_800F7AAC(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::ai_try_corner_plan());   // (native override: the original is game::orig::ai_try_corner_plan)
}

extern "C" void func_800F7BFC(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::glc_ai_react_to_target_up_top();   // (native override: the original is game::orig::ai_react_to_target_up_top)
}

extern "C" void func_800F7DB0(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::ama_ai_choose_from_distance());   // (native override: the original is game::orig::ai_choose_from_distance)
}

extern "C" void func_800F812C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::gam_ai_choose_away_from_target_outside());   // (native override: the original is game::orig::ai_choose_away_from_target_outside)
}

extern "C" void func_800F847C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::ai_room_to_run_from_ropes(lift_arg<P<void>>(ctx->r4)));   // (native override: the original is game::orig::ai_room_to_run_from_ropes)
}

extern "C" void func_800F8594(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::caa_ai_rope_run_lines_up(lift_arg<P<void>>(ctx->r4)));   // (native override: the original is game::orig::ai_rope_run_lines_up)
}

extern "C" void func_800F87A8(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::gam_ai_choose_at_down_target_far());   // (native override: the original is game::orig::ai_choose_at_down_target_far)
}

extern "C" void func_800F89D0(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::sls_ai_choose_at_lying_target();   // (native override: the original is game::orig::ai_choose_at_lying_target)
}

extern "C" void func_800F8C04(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::cfg_ai_use_move_kind_on_lying_target());   // (native override: the original is game::orig::ai_use_move_kind_on_lying_target)
}

extern "C" void func_800F9288(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::gea_ai_try_pin());   // (native override: the original is game::orig::ai_try_pin)
}

extern "C" void func_800F95A0(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::ai_ground_move_pins());   // (native override: the original is game::orig::ai_ground_move_pins)
}

extern "C" void func_800F96CC(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::gam_ai_pick_from_move_list_b(lift_arg<s32>(ctx->r4)));   // (native override: the original is game::orig::ai_pick_from_move_list_b)
}

extern "C" void func_800F9894(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::glc_ai_pick_ground_move_on_lying_target(lift_arg<s32>(ctx->r4)));   // (native override: the original is game::orig::ai_pick_ground_move_on_lying_target)
}

extern "C" void func_800F9A70(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::gam_ai_pick_dive_at_lying_target(lift_arg<s32>(ctx->r4)));   // (native override: the original is game::orig::ai_pick_dive_at_lying_target)
}

extern "C" void func_800F9C6C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::ai_plan_19_unless_target_taken());   // (native override: the original is game::orig::ai_plan_19_unless_target_taken)
}

extern "C" void func_800F9C9C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::sls_ai_target_under_attack_by_other());   // (native override: the original is game::orig::ai_target_under_attack_by_other)
}

extern "C" void func_800F9D70(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::sls_ai_try_attack_on_down_target(lift_arg<s32>(ctx->r4)));   // (native override: the original is game::orig::ai_try_attack_on_down_target)
}

extern "C" void func_800F9E40(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::ai_choose_at_rising_target();   // (native override: the original is game::orig::ai_choose_at_rising_target)
}

extern "C" void func_800F9FB4(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::gam_ai_choose_attack_kind_at_rising_target();   // (native override: the original is game::orig::ai_choose_attack_kind_at_rising_target)
}

extern "C" void func_800FA26C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::gce_ai_choose_by_move_kind_at_rising_target());   // (native override: the original is game::orig::ai_choose_by_move_kind_at_rising_target)
}

extern "C" void func_800FA5E0(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::sls_ai_pick_strike_at_rising_target());   // (native override: the original is game::orig::ai_pick_strike_at_rising_target)
}

extern "C" void func_800FA7C8(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::sls_ai_pick_grapple_at_rising_target());   // (native override: the original is game::orig::ai_pick_grapple_at_rising_target)
}

extern "C" void func_800FA920(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::gcf_ai_pick_attack_at_rising_target(lift_arg<s32>(ctx->r4)));   // (native override: the original is game::orig::ai_pick_attack_at_rising_target)
}

extern "C" void func_800FAB0C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::ai_try_corner_plan_on_down_target());   // (native override: the original is game::orig::ai_try_corner_plan_on_down_target)
}

extern "C" void func_800FABB4(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::gam_ai_pick_dive_at_lying_target_outside(lift_arg<s32>(ctx->r4)));   // (native override: the original is game::orig::ai_pick_dive_at_lying_target_outside)
}

extern "C" void func_800FADC8(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::gam_ai_pick_dive_at_rising_target_outside(lift_arg<s32>(ctx->r4)));   // (native override: the original is game::orig::ai_pick_dive_at_rising_target_outside)
}

extern "C" void func_800FAFDC(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::ai_split_move_list(lift_arg<s32>(ctx->r4), lift_arg<P<s32>>(ctx->r5), lift_arg<P<s32>>(ctx->r6), lift_arg<P<void>>(ctx->r7)));   // (native override: the original is game::orig::ai_split_move_list)
}

extern "C" void func_800FB038(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::ai_build_move_lists(lift_arg<s32>(ctx->r4));   // (native override: the original is game::orig::ai_build_move_lists)
}

extern "C" void func_800FB184(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::sls_ai_collect_move_list(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<P<s16>>(ctx->r6), lift_arg<P<void>>(ctx->r7)));   // (native override: the original is game::orig::ai_collect_move_list)
}

extern "C" void func_800FB2A4(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::ai_check_move_kind_in_moveset(lift_arg<s32>(ctx->r4));   // (native override: the original is game::orig::ai_check_move_kind_in_moveset)
}

extern "C" void func_800FB35C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::maf_ai_choice_bits_from_move_kind(lift_arg<s32>(ctx->r4));   // (native override: the original is game::orig::ai_choice_bits_from_move_kind)
}

extern "C" void func_800FB4C0(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::glc_ai_should_tag_partner(lift_arg<P<void>>(ctx->r4)));   // (native override: the original is game::orig::ai_should_tag_partner)
}

extern "C" void func_800FB64C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::gam_ai_choose_target_on_cage_wall();   // (native override: the original is game::orig::ai_choose_target_on_cage_wall)
}

extern "C" void func_800FBA08(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::ai_choose_on_cage_wall_target_in_ring();   // (native override: the original is game::orig::ai_choose_on_cage_wall_target_in_ring)
}

extern "C" void func_800FBBC0(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::glc_ai_choose_both_on_cage_wall();   // (native override: the original is game::orig::ai_choose_both_on_cage_wall)
}

extern "C" void func_800FBE54(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::phys_nearest_wall_kind_800_flag_8(lift_arg<P<void>>(ctx->r4)));   // (native override: the original is game::orig::nearest_wall_kind_800_flag_8)
}

extern "C" void func_800FBE84(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::phys_nearest_wall_kind_400_flag_4(lift_arg<P<void>>(ctx->r4)));   // (native override: the original is game::orig::nearest_wall_kind_400_flag_4)
}

extern "C" void func_800FBEB4(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::ai_off_own_corner());   // (native override: the original is game::orig::ai_off_own_corner)
}

extern "C" void func_800FBF54(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::gwm_ai_choose_away_from_ring();   // (native override: the original is game::orig::ai_choose_away_from_ring)
}

extern "C" void func_800FC5F4(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::ai_choose_with_special_ready_a();   // (native override: the original is game::orig::ai_choose_with_special_ready_a)
}

extern "C" void func_800FC6A8(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::ai_choose_with_special_ready_b();   // (native override: the original is game::orig::ai_choose_with_special_ready_b)
}

extern "C" void func_800FC75C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::ai_choose_with_special_ready_c();   // (native override: the original is game::orig::ai_choose_with_special_ready_c)
}

extern "C" void func_800FC810(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::gam_ai_choose_in_ladder_match();   // (native override: the original is game::orig::ai_choose_in_ladder_match)
}

extern "C" void func_800FCA9C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::ai_someone_on_ladder_in_ring());   // (native override: the original is game::orig::ai_someone_on_ladder_in_ring)
}

extern "C" void func_800FCAFC(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::ai_object_within_reach());   // (native override: the original is game::orig::ai_object_within_reach)
}

extern "C" void func_800FCB5C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::ai_self_in_with_two_out());   // (native override: the original is game::orig::ai_self_in_with_two_out)
}

extern "C" void func_800FCBB0(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::gce_ai_situation_code(lift_arg<P<void>>(ctx->r4), lift_arg<P<void>>(ctx->r5), lift_arg<s32>(ctx->r6)));   // (native override: the original is game::orig::ai_situation_code)
}

extern "C" void func_800FCEB4(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::ai_set_plan(lift_arg<s32>(ctx->r4));   // (native override: the original is game::orig::ai_set_plan)
}

extern "C" void func_800FCEFC(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::ai_set_plan_2(lift_arg<s32>(ctx->r4));   // (native override: the original is game::orig::ai_set_plan_2)
}

extern "C" void func_800FCF44(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::ai_set_plan_and_mark(lift_arg<s32>(ctx->r4));   // (native override: the original is game::orig::ai_set_plan_and_mark)
}

extern "C" void func_800FCF74(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::ai_set_plan_if_new(lift_arg<s32>(ctx->r4));   // (native override: the original is game::orig::ai_set_plan_if_new)
}

extern "C" void func_800FCFA4(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::ai_pick_plan_from_table(lift_arg<P<u16>>(ctx->r4));   // (native override: the original is game::orig::ai_pick_plan_from_table)
}

extern "C" void func_800FD040(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::ai_pick_plan_if_idle(lift_arg<P<u16>>(ctx->r4));   // (native override: the original is game::orig::ai_pick_plan_if_idle)
}

extern "C" void func_800FD0F0(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::ai_set_plan_with_follow_up(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5));   // (native override: the original is game::orig::ai_set_plan_with_follow_up)
}

extern "C" void func_800FD128(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::phys_body_point_ring_quadrant(lift_arg<P<void>>(ctx->r4)));   // (native override: the original is game::orig::body_point_ring_quadrant)
}

extern "C" void func_800FD188(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::htm_ai_update_estimates();   // (native override: the original is game::orig::ai_update_estimates)
}

extern "C" void func_800FD5FC(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->f0.fl = native::math_distance_to_rope_side(lift_arg<s32>(ctx->r4), lift_arg<P<void>>(ctx->r5));   // (native override: the original is game::orig::distance_to_rope_side)
}

extern "C" void func_800FD684(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->f0.fl = native::ai_constant_230();   // (native override: the original is game::orig::ai_constant_230)
}

extern "C" void func_800FD68C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::ai_empty_step();   // (native override: the original is game::orig::ai_empty_step)
}

extern "C" void func_800FD694(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::misc_not_behind_him(lift_arg<s32>(ctx->r4), lift_arg<P<void>>(ctx->r5)));   // (native override: the original is game::orig::not_behind_him)
}

extern "C" void func_800FD6DC(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->f0.fl = native::ai_noisy_estimate(ctx->f12.fl, ctx->f14.fl);   // (native override: the original is game::orig::ai_noisy_estimate)
}

extern "C" void func_800FD7C0(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<u32>(native::ai_pick_from_weighted_table(lift_arg<P<s32>>(ctx->r4)));   // (native override: the original is game::orig::ai_pick_from_weighted_table)
}

extern "C" void func_800FD828(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::gea_ai_choose_for_second_man();   // (native override: the original is game::orig::ai_choose_for_second_man)
}

extern "C" void func_800FD934(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<u32>(native::ctrl_ai_dpad_toward_target());   // (native override: the original is game::orig::ai_dpad_toward_target)
}

extern "C" void func_800FD970(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::hooks_plan0_choose();   // (native override: the original is game::orig::ai_plan_0_choose)
}

extern "C" void func_800FD98C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::ssd_ai_plan_1_grapple();   // (native override: the original is game::orig::ai_plan_1_grapple)
}

extern "C" void func_800FDA7C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::gwm_ai_plan_2_grapple_with_follow_up();   // (native override: the original is game::orig::ai_plan_2_grapple_with_follow_up)
}

extern "C" void func_800FDCD8(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::gcf_ai_plan_3_run_attack();   // (native override: the original is game::orig::ai_plan_3_run_attack)
}

extern "C" void func_800FDEB8(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::gla_ai_plan_4_5_rope_run_attack();   // (native override: the original is game::orig::ai_plan_4_5_rope_run_attack)
}

extern "C" void func_800FE508(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::gwm_ai_plan_6_strike();   // (native override: the original is game::orig::ai_plan_6_strike)
}

extern "C" void func_800FE7C8(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<u32>(native::maf_ai_pick_strike_buttons(lift_arg<s32>(ctx->r4), lift_arg<u32>(ctx->r5), lift_arg<P<s32>>(ctx->r6)));   // (native override: the original is game::orig::ai_pick_strike_buttons)
}

extern "C" void func_800FEA94(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::ai_plan_7_defend_briefly();   // (native override: the original is game::orig::ai_plan_7_defend_briefly)
}

extern "C" void func_800FEB14(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::gam_ai_plan_8_lift_then_l();   // (native override: the original is game::orig::ai_plan_8_lift_then_l)
}

extern "C" void func_800FEC98(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::gcf_ai_plan_9_strike_combo();   // (native override: the original is game::orig::ai_plan_9_strike_combo)
}

extern "C" void func_800FEE64(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::gwm_ai_plan_10_running_strike();   // (native override: the original is game::orig::ai_plan_10_running_strike)
}

extern "C" void func_800FF1B4(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::ai_heading_side_or_corner());   // (native override: the original is game::orig::ai_heading_side_or_corner)
}

extern "C" void func_800FF288(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::gwm_ai_plan_11_12_running_attack();   // (native override: the original is game::orig::ai_plan_11_12_running_attack)
}

extern "C" void func_800FF5CC(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::gla_ai_plan_13_14_attack_rising_target_by_kind();   // (native override: the original is game::orig::ai_plan_13_14_attack_rising_target_by_kind)
}

extern "C" void func_800FFB98(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::gwm_ai_plan_15_answer_runner();   // (native override: the original is game::orig::ai_plan_15_answer_runner)
}

extern "C" void func_800FFE6C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::gcf_ai_pick_running_attack(lift_arg<s32>(ctx->r4)));   // (native override: the original is game::orig::ai_pick_running_attack)
}

extern "C" void func_80100174(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::gcf_ai_plan_16_17_18_grab_runner();   // (native override: the original is game::orig::ai_plan_16_17_18_grab_runner)
}

extern "C" void func_80100398(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::ssd_ai_plan_19_pull_up_lying_target();   // (native override: the original is game::orig::ai_plan_19_pull_up_lying_target)
}

extern "C" void func_80100478(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::ai_plan_20_pull_up_then_follow_up();   // (native override: the original is game::orig::ai_plan_20_pull_up_then_follow_up)
}

extern "C" void func_8010051C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::ama_ai_plan_21_l_stance_against_grapple();   // (native override: the original is game::orig::ai_plan_21_l_stance_against_grapple)
}

extern "C" void func_80100624(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::ai_plan_22_strike_lying_target();   // (native override: the original is game::orig::ai_plan_22_strike_lying_target)
}

extern "C" void func_801006E0(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::caa_ai_plan_23_24_ground_grapple();   // (native override: the original is game::orig::ai_plan_23_24_ground_grapple)
}

extern "C" void func_80100850(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::ai_ground_move_here_pins());   // (native override: the original is game::orig::ai_ground_move_here_pins)
}

extern "C" void func_801009B0(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::glb_ai_plan_25_in_front_grapple();   // (native override: the original is game::orig::ai_plan_25_in_front_grapple)
}

extern "C" void func_801011E4(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::gwm_ai_pick_grapple_action());   // (native override: the original is game::orig::ai_pick_grapple_action)
}

extern "C" void func_80101590(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::gcf_ai_plan_26_grapple_move_input();   // (native override: the original is game::orig::ai_plan_26_grapple_move_input)
}

extern "C" void func_80101774(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::ai_grapple_move_buttons_table(lift_arg<P<s32>>(ctx->r4)));   // (native override: the original is game::orig::ai_grapple_move_buttons_table)
}

extern "C" void func_8010183C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::glc_ai_try_grapple_c_up_plan());   // (native override: the original is game::orig::ai_try_grapple_c_up_plan)
}

extern "C" void func_80101A94(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::sls_ai_corner_ahead_in_reach());   // (native override: the original is game::orig::ai_corner_ahead_in_reach)
}

extern "C" void func_80101BDC(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::glc_ai_pick_whip_side());   // (native override: the original is game::orig::ai_pick_whip_side)
}

extern "C" void func_80101D4C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::ai_direction_toward_area_exit());   // (native override: the original is game::orig::ai_direction_toward_area_exit)
}

extern "C" void func_80101E44(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::ai_pick_free_direction());   // (native override: the original is game::orig::ai_pick_free_direction)
}

extern "C" void func_80101EF0(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::ai_directions_of_third_men(lift_arg<P<s32>>(ctx->r4));   // (native override: the original is game::orig::ai_directions_of_third_men)
}

extern "C" void func_80101FE8(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::glc_ai_partner_free_for_double_team());   // (native override: the original is game::orig::ai_partner_free_for_double_team)
}

extern "C" void func_80102120(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::glc_ai_partner_free_for_rear_c_up_team_move());   // (native override: the original is game::orig::ai_partner_free_for_rear_c_up_team_move)
}

extern "C" void func_801022F0(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::ai_double_team_roll());   // (native override: the original is game::orig::ai_double_team_roll)
}

extern "C" void func_80102360(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::ai_double_team_odds(lift_arg<s32>(ctx->r4)));   // (native override: the original is game::orig::ai_double_team_odds)
}

extern "C" void func_801023CC(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::ai_plan_27_choose_again();   // (native override: the original is game::orig::ai_plan_27_choose_again)
}

extern "C" void func_801023E8(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::ai_plan_28_choose_again();   // (native override: the original is game::orig::ai_plan_28_choose_again)
}

extern "C" void func_80102404(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::caa_ai_plan_29_mash_buttons();   // (native override: the original is game::orig::ai_plan_29_mash_buttons)
}

extern "C" void func_8010257C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::ai_plan_30_while_whipped();   // (native override: the original is game::orig::ai_plan_30_while_whipped)
}

extern "C" void func_80102660(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::gwm_ai_plan_31_mash_by_situation();   // (native override: the original is game::orig::ai_plan_31_mash_by_situation)
}

extern "C" void func_801028F0(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::gwm_ai_plan_32_wait_and_watch();   // (native override: the original is game::orig::ai_plan_32_wait_and_watch)
}

extern "C" void func_80102BDC(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::ai_partner_in_ring_near());   // (native override: the original is game::orig::ai_partner_in_ring_near)
}

extern "C" void func_80102C4C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::gla_ai_plan_33_34_run_off_ropes();   // (native override: the original is game::orig::ai_plan_33_34_run_off_ropes)
}

extern "C" void func_80103120(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::maf_ai_plan_35_through_ropes_from_apron();   // (native override: the original is game::orig::ai_plan_35_through_ropes_from_apron)
}

extern "C" void func_80103310(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::gce_ai_plan_36_leave_ring();   // (native override: the original is game::orig::ai_plan_36_leave_ring)
}

extern "C" void func_80103690(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::gwm_ai_plan_37_attack_man_outside();   // (native override: the original is game::orig::ai_plan_37_attack_man_outside)
}

extern "C" void func_80103A5C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::ai_plan_38_quick_taunt();   // (native override: the original is game::orig::ai_plan_38_quick_taunt)
}

extern "C" void func_80103AA8(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::gce_ai_plan_39_walk_to_spot();   // (native override: the original is game::orig::ai_plan_39_walk_to_spot)
}

extern "C" void func_80103F4C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::ssd_ai_plan_40_run();   // (native override: the original is game::orig::ai_plan_40_run)
}

extern "C" void func_80104024(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::cfg_ai_plan_41_walk_about_target();   // (native override: the original is game::orig::ai_plan_41_walk_about_target)
}

extern "C" void func_801042F4(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::ai_plan_42_timed_l_stance();   // (native override: the original is game::orig::ai_plan_42_timed_l_stance)
}

extern "C" void func_801043B4(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::ai_frames_left_in_target_grab());   // (native override: the original is game::orig::ai_frames_left_in_target_grab)
}

extern "C" void func_80104428(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::ai_plan_43_timed_grapple_back();   // (native override: the original is game::orig::ai_plan_43_timed_grapple_back)
}

extern "C" void func_801044B8(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::caa_ai_plan_44_run_away();   // (native override: the original is game::orig::ai_plan_44_run_away)
}

extern "C" void func_80104648(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::caa_ai_plan_45_back_away();   // (native override: the original is game::orig::ai_plan_45_back_away)
}

extern "C" void func_801047C4(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::ai_plan_46_guard_strike();   // (native override: the original is game::orig::ai_plan_46_guard_strike)
}

extern "C" void func_80104860(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::gwm_ai_plan_47_timed_r();   // (native override: the original is game::orig::ai_plan_47_timed_r)
}

extern "C" void func_80104B2C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::sls_ai_frames_left_in_target_move());   // (native override: the original is game::orig::ai_frames_left_in_target_move)
}

extern "C" void func_80104BB8(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::ama_ai_plan_48_walk_up_to_target();   // (native override: the original is game::orig::ai_plan_48_walk_up_to_target)
}

extern "C" void func_80104CDC(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::gam_ai_plan_49_50_taunt();   // (native override: the original is game::orig::ai_plan_49_50_taunt)
}

extern "C" void func_80104E18(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::gwm_ai_plan_51_running_attack_into_corner();   // (native override: the original is game::orig::ai_plan_51_running_attack_into_corner)
}

extern "C" void func_801050D0(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::ai_plan_52_lift_lying_target();   // (native override: the original is game::orig::ai_plan_52_lift_lying_target)
}

extern "C" void func_80105134(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::cfg_ai_plan_53_attack_while_rising();   // (native override: the original is game::orig::ai_plan_53_attack_while_rising)
}

extern "C" void func_80105354(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::gce_ai_plan_54_while_knocked_down();   // (native override: the original is game::orig::ai_plan_54_while_knocked_down)
}

extern "C" void func_801057BC(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::ai_plan_55_wait_for_target();   // (native override: the original is game::orig::ai_plan_55_wait_for_target)
}

extern "C" void func_80105854(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::agm_ai_plan_56_back_off_from_man_up_top();   // (native override: the original is game::orig::ai_plan_56_back_off_from_man_up_top)
}

extern "C" void func_80105934(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::gcf_ai_plan_57_58_run_at_man_up_top();   // (native override: the original is game::orig::ai_plan_57_58_run_at_man_up_top)
}

extern "C" void func_80105AD0(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::ama_ai_plan_59_strike_runner();   // (native override: the original is game::orig::ai_plan_59_strike_runner)
}

extern "C" void func_80105BDC(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::gam_ai_plan_60_walk_back_along_apron();   // (native override: the original is game::orig::ai_plan_60_walk_back_along_apron)
}

extern "C" void func_80105D14(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::gcf_ai_plan_61_go_tag_partner();   // (native override: the original is game::orig::ai_plan_61_go_tag_partner)
}

extern "C" void func_80105F14(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::ai_pick_reversal_plan());   // (native override: the original is game::orig::ai_pick_reversal_plan)
}

extern "C" void func_80105FC8(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::htm_ai_plan_62_dive_over_ropes();   // (native override: the original is game::orig::ai_plan_62_dive_over_ropes)
}

extern "C" void func_80106210(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::caa_ai_run_at_ropes_toward_target());   // (native override: the original is game::orig::ai_run_at_ropes_toward_target)
}

extern "C" void func_80106438(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::gce_ai_plan_63_64_dive_over_ropes();   // (native override: the original is game::orig::ai_plan_63_64_dive_over_ropes)
}

extern "C" void func_80106760(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::sh_scene_overlay_start();   // (native override: the original is game::orig::scene_overlay_start)
}

extern "C" void func_80106760_ovl_c(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::ovl_menus_overlay_start();   // (native override: the original is game::orig::menus_overlay_start)
}

extern "C" void func_80106760_ovl_d(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::ovl_editor_overlay_start();   // (native override: the original is game::orig::editor_overlay_start)
}

extern "C" void func_8010677C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::sh_scene_overlay_stop();   // (native override: the original is game::orig::scene_overlay_stop)
}

extern "C" void func_8010677C_ovl_c(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::ovl_menus_overlay_stop();   // (native override: the original is game::orig::menus_overlay_stop)
}

extern "C" void func_8010677C_ovl_d(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::ovl_editor_overlay_stop();   // (native override: the original is game::orig::editor_overlay_stop)
}

extern "C" void func_80106798(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::misc_scene_overlay_frame());   // (native override: the original is game::orig::scene_overlay_frame)
}

extern "C" void func_80106798_ovl_c(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::ovl_menus_overlay_frame());   // (native override: the original is game::orig::menus_overlay_frame)
}

extern "C" void func_80106798_ovl_d(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::ovl_editor_overlay_frame());   // (native override: the original is game::orig::editor_overlay_frame)
}

extern "C" void func_801067B4(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::misc_init_scene_root_bone();   // (native override: the original is game::orig::init_scene_root_bone)
}

extern "C" void func_801067B4_ovl_c(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::menus_build_rows();   // (native override: the original is game::orig::build_menu_rows)
}

extern "C" void func_801067B4_ovl_d(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::ovl_start_editor_scene();   // (native override: the original is game::orig::start_editor_scene)
}

extern "C" void func_801067FC(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::sh_ovl_d_call_main());   // (native override: the original is game::orig::ovl_d_call_main)
}

extern "C" void func_80106804(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::pmc_start_scene_overlay();   // (native override: the original is game::orig::start_scene_overlay)
}

extern "C" void func_80106818(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::util_set_three_800A10B0();   // (native override: the original is game::orig::set_three_800A10B0)
}

extern "C" void func_80106830(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::mn_set_editor_venue();   // (native override: the original is game::orig::set_editor_venue)
}

extern "C" void func_8010684C_ovl_d(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::ovl_update_editor_actor(lift_arg<s32>(ctx->r4));   // (native override: the original is game::orig::update_editor_actor)
}

extern "C" void func_801068AC(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::gce_ai_plan_65_66_climb_turnbuckle_and_dive();   // (native override: the original is game::orig::ai_plan_65_66_climb_turnbuckle_and_dive)
}

extern "C" void func_801068DC(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::sh_stop_scene_overlay();   // (native override: the original is game::orig::stop_scene_overlay)
}

extern "C" void func_801068F8(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::misc_queue_sequence_23(lift_arg<s32>(ctx->r4));   // (native override: the original is game::orig::queue_sequence_23)
}

extern "C" void func_80106944(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::hfs_run_current_sequence();   // (native override: the original is game::orig::run_current_sequence)
}

extern "C" void func_80106AEC(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::glc_unlock_parts_of_looks(lift_arg<P<void>>(ctx->r4));   // (native override: the original is game::orig::unlock_parts_of_looks)
}

extern "C" void func_80106B14(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::menus_draw_row(lift_arg<s32>(ctx->r4), lift_arg<P<void>>(ctx->r5), lift_arg<s32>(ctx->r6), lift_arg<s32>(ctx->r7));   // (native override: the original is game::orig::draw_menu_row)
}

extern "C" void func_80106BEC(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::htm_looks_from_gb_superstar(lift_arg<s32>(ctx->r4), lift_arg<P<void>>(ctx->r5));   // (native override: the original is game::orig::looks_from_gb_superstar)
}

extern "C" void func_80106C7C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::sls_ai_corner_is_free(lift_arg<s32>(ctx->r4)));   // (native override: the original is game::orig::ai_corner_is_free)
}

extern "C" void func_80106D44(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::gce_ai_plan_67_attack_from_apron();   // (native override: the original is game::orig::ai_plan_67_attack_from_apron)
}

extern "C" void func_80106E20(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::gea_draw_credits_roll());   // (native override: the original is game::orig::draw_credits_roll)
}

extern "C" void func_80106FF0(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::pmc_init_scene_layer_bones(lift_arg<s32>(ctx->r4)));   // (native override: the original is game::orig::init_scene_layer_bones)
}

extern "C" void func_80106FFC(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::brc_import_gb_superstar(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5));   // (native override: the original is game::orig::import_gb_superstar)
}

extern "C" void func_8010711C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::maf_ai_plan_68_run_in_and_strike();   // (native override: the original is game::orig::ai_plan_68_run_in_and_strike)
}

extern "C" void func_80107160(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::chs_store_edited_looks(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5));   // (native override: the original is game::orig::store_edited_looks)
}

extern "C" void func_80107194(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::util_empty_80107194();   // (native override: the original is game::orig::empty_80107194)
}

extern "C" void func_8010719C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::ssd_draw_split_picture_box(lift_arg<P<P<void>>>(ctx->r4), lift_arg<s32>(ctx->r5));   // (native override: the original is game::orig::draw_split_picture_box)
}

extern "C" void func_80107200(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::gce_run_editor_frame());   // (native override: the original is game::orig::run_editor_frame)
}

extern "C" void func_8010735C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::caa_ai_plan_69_wait_then_a_or_b();   // (native override: the original is game::orig::ai_plan_69_wait_then_a_or_b)
}

extern "C" void func_80107368(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::gam_draw_scene_text_item(lift_arg<P<P<void>>>(ctx->r4), lift_arg<P<void>>(ctx->r5), lift_arg<s32>(ctx->r6), lift_arg<s32>(ctx->r7));   // (native override: the original is game::orig::draw_scene_text_item)
}

extern "C" void func_801073EC(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::sls_set_select_player_colour(lift_arg<s32>(ctx->r5));   // (native override: the original is game::orig::set_select_player_colour)
}

extern "C" void func_8010746C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::misc_set_env_red();   // (native override: the original is game::orig::set_env_red)
}

extern "C" void func_80107498(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::gam_place_and_draw_menu_row(lift_arg<P<void>>(ctx->r4), lift_arg<P<void>>(ctx->r5), lift_arg<s32>(ctx->r6), lift_arg<s32>(ctx->r7), lift_arg<s32>((u32)*P<u32>((u32)ctx->r29 + 16)));   // (native override: the original is game::orig::place_and_draw_menu_row)
}

extern "C" void func_801074E4(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::ai_plan_70_answer_strike_counter();   // (native override: the original is game::orig::ai_plan_70_answer_strike_counter)
}

extern "C" void func_80107584(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->f0.fl = native::ai_mash_rate(lift_arg<P<void>>(ctx->r4));   // (native override: the original is game::orig::ai_mash_rate)
}

extern "C" void func_801075DC(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::gcf_draw_scene_front_layer(lift_arg<P<P<s32>>>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<s32>(ctx->r6));   // (native override: the original is game::orig::draw_scene_front_layer)
}

extern "C" void func_8010761C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::ai_plan_71_walk_down_until_z();   // (native override: the original is game::orig::ai_plan_71_walk_down_until_z)
}

extern "C" void func_80107668(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::gam_ai_plan_72_walk_by_quadrant();   // (native override: the original is game::orig::ai_plan_72_walk_by_quadrant)
}

extern "C" void func_801076A0(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::ssd_update_preview_superstar(lift_arg<P<void>>(ctx->r4));   // (native override: the original is game::orig::update_preview_superstar)
}

extern "C" void func_801077D8(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::gta_init_editor_pages(lift_arg<P<s32>>(ctx->r4));   // (native override: the original is game::orig::init_editor_pages)
}

extern "C" void func_8010783C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::htm_build_page_frame_widgets(lift_arg<u32>(ctx->r4));   // (native override: the original is game::orig::build_page_frame_widgets)
}

extern "C" void func_80107854(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::gwm_ai_plan_73_76_lift_for_ground_move();   // (native override: the original is game::orig::ai_plan_73_76_lift_for_ground_move)
}

extern "C" void func_8010791C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::mn_set_row_layer(lift_arg<P<void>>(ctx->r4), lift_arg<s32>(ctx->r5));   // (native override: the original is game::orig::set_row_layer)
}

extern "C" void func_80107964(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::ssd_update_scene_layer_lists(lift_arg<P<s32>>(ctx->r4));   // (native override: the original is game::orig::update_scene_layer_lists)
}

extern "C" void func_80107968(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::menu_scale_by_row_animation(lift_arg<P<void>>(ctx->r4), lift_arg<s32>(ctx->r5)));   // (native override: the original is game::orig::scale_by_row_animation)
}

extern "C" void func_80107A64(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::gce_ai_plan_77_81_lift_then_strike();   // (native override: the original is game::orig::ai_plan_77_81_lift_then_strike)
}

extern "C" void func_80107C08(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::sls_carried_belt(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5)));   // (native override: the original is game::orig::carried_belt)
}

extern "C" void func_80107D84(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::gea_draw_entrance_caption_texts(lift_arg<P<P<void>>>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<s32>(ctx->r6), lift_arg<s32>(ctx->r7), lift_arg<s32>((u32)*P<u32>((u32)ctx->r29 + 16)), lift_arg<s32>((u32)*P<u32>((u32)ctx->r29 + 20)), lift_arg<s32>((u32)*P<u32>((u32)ctx->r29 + 24)), lift_arg<s32>((u32)*P<u32>((u32)ctx->r29 + 28)));   // (native override: the original is game::orig::draw_entrance_caption_texts)
}

extern "C" void func_80107E4C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::gce_ai_plan_82_85_ground_move();   // (native override: the original is game::orig::ai_plan_82_85_ground_move)
}

extern "C" void func_80108038(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::htm_draw_entrance_caption(lift_arg<P<P<s32>>>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<s32>(ctx->r6), lift_arg<s32>(ctx->r7));   // (native override: the original is game::orig::draw_entrance_caption)
}

extern "C" void func_80108238(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::glc_ai_plan_86_sidestep();   // (native override: the original is game::orig::ai_plan_86_sidestep)
}

extern "C" void func_8010838C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::cfg_ai_plan_87_dive_from_ropes_outside();   // (native override: the original is game::orig::ai_plan_87_dive_from_ropes_outside)
}

extern "C" void func_80108494(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::hfs_draw_full_screen_picture_blend(lift_arg<P<P<void>>>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<s32>(ctx->r6), lift_arg<s32>(ctx->r7));   // (native override: the original is game::orig::draw_full_screen_picture_blend)
}

extern "C" void func_80108494_ovl_d(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::ovl_set_editor_actor_draw_flags(lift_arg<s32>(ctx->r4));   // (native override: the original is game::orig::set_editor_actor_draw_flags)
}

extern "C" void func_801084CC(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = (gpr)(int64_t)(s32)native::qcs_load_page_text_file(lift_arg<s32>(ctx->r4));   // (native override: the original is game::orig::load_page_text_file)
}

extern "C" void func_80108548(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::menu_play_sound_panned(lift_arg<s32>(ctx->r4), lift_arg<u32>(ctx->r5)));   // (native override: the original is game::orig::play_menu_sound_panned)
}

extern "C" void func_80108550(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::mn_reset_menu_record_words();   // (native override: the original is game::orig::reset_menu_record_words)
}

extern "C" void func_80108574(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::qcs_init_menu_records();   // (native override: the original is game::orig::init_menu_records)
}

extern "C" void func_80108590(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::mn_page_input_delay_over());   // (native override: the original is game::orig::page_input_delay_over)
}

extern "C" void func_801085AC(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::caa_draw_picture_over_screen(lift_arg<P<P<void>>>(ctx->r4), lift_arg<P<void>>(ctx->r5), lift_arg<s32>(ctx->r6), lift_arg<s32>(ctx->r7));   // (native override: the original is game::orig::draw_picture_over_screen)
}

extern "C" void func_801085BC(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::htm_editor_top_page_enter(lift_arg<P<void>>(ctx->r4));   // (native override: the original is game::orig::editor_top_page_enter)
}

extern "C" void func_801085D8(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::sls_ai_plan_88_running_dive_from_apron();   // (native override: the original is game::orig::ai_plan_88_running_dive_from_apron)
}

extern "C" void func_80108630(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::menu_count_free_row_objects());   // (native override: the original is game::orig::count_free_row_objects)
}

extern "C" void func_80108664(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<P<void>>(native::menu_find_free_row_object());   // (native override: the original is game::orig::find_free_row_object)
}

extern "C" void func_8010869C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::ama_set_row_object_bounds(lift_arg<P<void>>(ctx->r4), lift_arg<P<void>>(ctx->r5));   // (native override: the original is game::orig::set_row_object_bounds)
}

extern "C" void func_801086AC(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::gwm_ai_plan_89_rope_run_at_rising_target();   // (native override: the original is game::orig::ai_plan_89_rope_run_at_rising_target)
}

extern "C" void func_801087B8(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::ama_give_page_row_objects(lift_arg<P<void>>(ctx->r4));   // (native override: the original is game::orig::give_page_row_objects)
}

extern "C" void func_801088EC(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::maf_ai_plan_90_rope_run_at_runner();   // (native override: the original is game::orig::ai_plan_90_rope_run_at_runner)
}

extern "C" void func_80108910(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::ui_step_fade_down();   // (native override: the original is game::orig::step_fade_down)
}

extern "C" void func_80108954(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::ui_start_fade_from_full();   // (native override: the original is game::orig::start_fade_from_full)
}

extern "C" void func_8010895C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::menu_release_page_row_objects(lift_arg<P<void>>(ctx->r4));   // (native override: the original is game::orig::release_page_row_objects)
}

extern "C" void func_80108970(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::wh_copy_slot_to_scene_cast(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<s32>(ctx->r6));   // (native override: the original is game::orig::copy_slot_to_scene_cast)
}

extern "C" void func_801089B0(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::gea_update_page_row_objects(lift_arg<P<void>>(ctx->r4), lift_arg<s32>(ctx->r5)));   // (native override: the original is game::orig::update_page_row_objects)
}

extern "C" void func_801089B4(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = (gpr)(int64_t)(s32)native::wh_slot_superstar_name(lift_arg<s32>(ctx->r4));   // (native override: the original is game::orig::slot_superstar_name)
}

extern "C" void func_801089E8(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::maf_aim_entrance_camera_focus(lift_arg<u32>(ctx->r4));   // (native override: the original is game::orig::aim_entrance_camera_focus)
}

extern "C" void func_80108A34(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::ai_rope_run_step_count(lift_arg<s32>(ctx->r4)));   // (native override: the original is game::orig::ai_rope_run_step_count)
}

extern "C" void func_80108A54(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::util_empty_80108A54();   // (native override: the original is game::orig::empty_80108A54)
}

extern "C" void func_80108A5C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::gla_editor_top_page_run(lift_arg<s32>(ctx->r4));   // (native override: the original is game::orig::editor_top_page_run)
}

extern "C" void func_80108B10(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::menu_start_menus();   // (native override: the original is game::orig::start_menus)
}

extern "C" void func_80108B38(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::htm_ai_plan_91_rope_dive_at_lying_target();   // (native override: the original is game::orig::ai_plan_91_rope_dive_at_lying_target)
}

extern "C" void func_80108BB0(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::menu_free_buffers();   // (native override: the original is game::orig::free_menu_buffers)
}

extern "C" void func_80108BF8(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::menu_row_draw_flags(lift_arg<s32>(ctx->r4), lift_arg<P<void>>(ctx->r5), lift_arg<P<void>>(ctx->r6), lift_arg<s32>(ctx->r7)));   // (native override: the original is game::orig::row_draw_flags)
}

extern "C" void func_80108C54(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::gce_run_menu_frame());   // (native override: the original is game::orig::run_menu_frame)
}

extern "C" void func_80108CA8(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::sls_entrant_entrance_song(lift_arg<s32>(ctx->r4)));   // (native override: the original is game::orig::entrant_entrance_song)
}

extern "C" void func_80108D8C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::cam_pick_unused_random_shot();   // (native override: the original is game::orig::pick_unused_random_camera_shot)
}

extern "C" void func_80108E0C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::wh_cast_entry_from_slot(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<s32>(ctx->r6));   // (native override: the original is game::orig::cast_entry_from_slot)
}

extern "C" void func_80108E28(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::maf_ai_plan_92_top_dive_at_lying_target();   // (native override: the original is game::orig::ai_plan_92_top_dive_at_lying_target)
}

extern "C" void func_80108E28_ovl_b(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::ovl_set_entrance_cast(lift_arg<s32>(ctx->r4));   // (native override: the original is game::orig::set_entrance_cast)
}

extern "C" void func_80108FB0(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::mn_set_scene_cast_entry(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<s32>(ctx->r6), lift_arg<s32>(ctx->r7));   // (native override: the original is game::orig::set_scene_cast_entry)
}

extern "C" void func_80108FEC(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::ai_plan_93_choose_again();   // (native override: the original is game::orig::ai_plan_93_choose_again)
}

extern "C" void func_80108FF4(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::ssd_place_all_men_for_ring_intros(lift_arg<s32>(ctx->r4));   // (native override: the original is game::orig::place_all_men_for_ring_intros)
}

extern "C" void func_80109008(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::ai_plan_94_l_at_man_in_corner();   // (native override: the original is game::orig::ai_plan_94_l_at_man_in_corner)
}

extern "C" void func_801090D4(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::gam_ai_plan_95_guard_armed_target();   // (native override: the original is game::orig::ai_plan_95_guard_armed_target)
}

extern "C" void func_801090DC(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::maf_edit_kind_page_enter(lift_arg<P<void>>(ctx->r4));   // (native override: the original is game::orig::edit_kind_page_enter)
}

extern "C" void func_80109174(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::caa_step_entrance_stage_phases();   // (native override: the original is game::orig::step_entrance_stage_phases)
}

extern "C" void func_801091F0_ovl_c(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::ovl_menu_context());   // (native override: the original is game::orig::menu_context)
}

extern "C" void func_801091FC(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::util_clear_entrant_list();   // (native override: the original is game::orig::clear_entrant_list)
}

extern "C" void func_80109238_ovl_c(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::ovl_reset_pick_extra(lift_arg<P<void>>(ctx->r4));   // (native override: the original is game::orig::reset_pick_extra)
}

extern "C" void func_80109244(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::gce_ai_plan_96_99_ground_move();   // (native override: the original is game::orig::ai_plan_96_99_ground_move)
}

extern "C" void func_80109264(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::eng_clear_picks();   // (native override: the original is game::orig::clear_picks)
}

extern "C" void func_801092CC(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::eng_clear_picks_after_first();   // (native override: the original is game::orig::clear_picks_after_first)
}

extern "C" void func_80109324(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::awa_position_select_halves(lift_arg<s32>(ctx->r4));   // (native override: the original is game::orig::position_select_halves)
}

extern "C" void func_80109418(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::entrances_lighting();   // (native override: the original is game::orig::step_entrance_lighting)
}

extern "C" void func_801094B8(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::hfs_step_select_half_slide();   // (native override: the original is game::orig::step_select_half_slide)
}

extern "C" void func_8010955C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::mn_edit_kind_page_leave();   // (native override: the original is game::orig::edit_kind_page_leave)
}

extern "C" void func_80109564(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::cfg_edit_kind_page_run(lift_arg<P<void>>(ctx->r4));   // (native override: the original is game::orig::edit_kind_page_run)
}

extern "C" void func_80109650(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::caa_ai_plan_100_l_at_rising_target();   // (native override: the original is game::orig::ai_plan_100_l_at_rising_target)
}

extern "C" void func_8010972C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::qcs_start_select_half_slide(lift_arg<s32>(ctx->r4)));   // (native override: the original is game::orig::start_select_half_slide)
}

extern "C" void func_801097A8(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::maf_ai_plan_101_pick_up_weapon();   // (native override: the original is game::orig::ai_plan_101_pick_up_weapon)
}

extern "C" void func_801097E8(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::awa_step_scroll_into_range(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<P<s16>>(ctx->r6), lift_arg<P<u16>>(ctx->r7));   // (native override: the original is game::orig::step_scroll_into_range)
}

extern "C" void func_80109878(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::chs_place_bracket_rows_at_scroll();   // (native override: the original is game::orig::place_bracket_rows_at_scroll)
}

extern "C" void func_801098E0(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::core_offset_by_entrant_count(lift_arg<s32>(ctx->r4)));   // (native override: the original is game::orig::offset_by_entrant_count)
}

extern "C" void func_8010990C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::gta_pick_entrance_walk_path();   // (native override: the original is game::orig::pick_entrance_walk_path)
}

extern "C" void func_80109928(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::menu_scroll_bracket_to_column(lift_arg<s32>(ctx->r4)));   // (native override: the original is game::orig::scroll_bracket_to_column)
}

extern "C" void func_80109980(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::gcf_ai_plan_102_whip_c_right();   // (native override: the original is game::orig::ai_plan_102_whip_c_right)
}

extern "C" void func_801099A4(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::gcf_scroll_bracket_to_match());   // (native override: the original is game::orig::scroll_bracket_to_match)
}

extern "C" void func_801099A8(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::tfs_pick_entrance_path_by_superstar();   // (native override: the original is game::orig::pick_entrance_path_by_superstar)
}

extern "C" void func_80109A34(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::wrs_slot_teammate_is_set_partner(lift_arg<s32>(ctx->r4)));   // (native override: the original is game::orig::slot_teammate_is_set_partner)
}

extern "C" void func_80109AB8(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::sls_match_winner_slot());   // (native override: the original is game::orig::match_winner_slot)
}

extern "C" void func_80109B7C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::util_always_zero_80109B7C());   // (native override: the original is game::orig::always_zero_80109B7C)
}

extern "C" void func_80109B84(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::wrs_clear_scene_slots_80106438();   // (native override: the original is game::orig::clear_scene_slots_80106438)
}

extern "C" void func_80109BAC(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::ama_reset_entrant_belt_flags();   // (native override: the original is game::orig::reset_entrant_belt_flags)
}

extern "C" void func_80109BCC(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::gwm_ai_plan_103_whip_with_stick();   // (native override: the original is game::orig::ai_plan_103_whip_with_stick)
}

extern "C" void func_80109CDC(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::qcs_set_entrant_belt_flags();   // (native override: the original is game::orig::set_entrant_belt_flags)
}

extern "C" void func_80109DA8(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::awa_show_entrance_caption();   // (native override: the original is game::orig::show_entrance_caption)
}

extern "C" void func_80109EA8(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<u32>(native::tfs_map_move_query(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<P<u16>>(ctx->r6)));   // (native override: the original is game::orig::map_move_query)
}

extern "C" void func_80109EF8(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::hfs_match_finish_code(lift_arg<s32>(ctx->r4)));   // (native override: the original is game::orig::match_finish_code)
}

extern "C" void func_80109F08(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::core_set_entrance_style();   // (native override: the original is game::orig::set_entrance_style)
}

extern "C" void func_80109F50(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::glc_ai_plan_104_walk_along_apron();   // (native override: the original is game::orig::ai_plan_104_walk_along_apron)
}

extern "C" void func_80109FF4(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::eng_fill_result_record(lift_arg<P<void>>(ctx->r4), lift_arg<s32>(ctx->r5));   // (native override: the original is game::orig::fill_result_record)
}

extern "C" void func_8010A05C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::wr_tournament_match_result(lift_arg<s32>(ctx->r4)));   // (native override: the original is game::orig::tournament_match_result)
}

extern "C" void func_8010A070(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::misc_check_league_pair(lift_arg<s32>(ctx->r4), lift_arg<u32>(ctx->r5)));   // (native override: the original is game::orig::check_league_pair)
}

extern "C" void func_8010A0B4(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::tfs_set_league_pair_result(lift_arg<s32>(ctx->r4), lift_arg<u32>(ctx->r5), lift_arg<s32>(ctx->r6)));   // (native override: the original is game::orig::set_league_pair_result)
}

extern "C" void func_8010A158(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::save_return_screen();   // (native override: the original is game::orig::save_return_screen)
}

extern "C" void func_8010A19C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::ssd_award_title_after_match());   // (native override: the original is game::orig::award_title_after_match)
}

extern "C" void func_8010A1D0(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::gwm_ai_plan_105_109_running_attack();   // (native override: the original is game::orig::ai_plan_105_109_running_attack)
}

extern "C" void func_8010A2E8(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::glc_screen_after_match());   // (native override: the original is game::orig::screen_after_match)
}

extern "C" void func_8010A474(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::gce_ai_plan_110_position_for_ground_move();   // (native override: the original is game::orig::ai_plan_110_position_for_ground_move)
}

extern "C" void func_8010A7CC(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::chs_advance_entrance_sequence(lift_arg<s32>(ctx->r4));   // (native override: the original is game::orig::advance_entrance_sequence)
}

extern "C" void func_8010A860(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::brc_reset_entrance_sequence();   // (native override: the original is game::orig::reset_entrance_sequence)
}

extern "C" void func_8010A894(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::util_empty_8010A894();   // (native override: the original is game::orig::empty_8010A894)
}

extern "C" void func_8010A89C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::chs_costume_taken(lift_arg<s32>(ctx->r4), lift_arg<u32>(ctx->r5)));   // (native override: the original is game::orig::costume_taken)
}

extern "C" void func_8010A908(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::gta_first_free_costume(lift_arg<s32>(ctx->r4)));   // (native override: the original is game::orig::first_free_costume)
}

extern "C" void func_8010A948(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::entrances_camera_shots();   // (native override: the original is game::orig::pick_entrance_camera_shots)
}

extern "C" void func_8010A94C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::ai_target_at_enemy_tag_corner());   // (native override: the original is game::orig::ai_target_at_enemy_tag_corner)
}

extern "C" void func_8010A960(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::awa_step_costume(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<s32>(ctx->r6)));   // (native override: the original is game::orig::step_costume)
}

extern "C" void func_8010A9F4(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::ai_plan_111_112_grapple_press();   // (native override: the original is game::orig::ai_plan_111_112_grapple_press)
}

extern "C" void func_8010AA5C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::gcf_ai_plan_113_run();   // (native override: the original is game::orig::ai_plan_113_run)
}

extern "C" void func_8010ABA0(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::core_count_picks());   // (native override: the original is game::orig::count_picks)
}

extern "C" void func_8010ABD8(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::sh_set_pick(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<s32>(ctx->r6));   // (native override: the original is game::orig::set_pick)
}

extern "C" void func_8010AC00(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::ctrl_set_pick_with_controller(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<s32>(ctx->r6), lift_arg<s32>(ctx->r7));   // (native override: the original is game::orig::set_pick_with_controller)
}

extern "C" void func_8010AC34(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::sh_store_pick(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<s32>(ctx->r6));   // (native override: the original is game::orig::store_pick)
}

extern "C" void func_8010AC3C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::gwm_ai_plan_114_dodge_runner();   // (native override: the original is game::orig::ai_plan_114_dodge_runner)
}

extern "C" void func_8010AC5C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::misc_negate_pick(lift_arg<s32>(ctx->r4));   // (native override: the original is game::orig::negate_pick)
}

extern "C" void func_8010AC6C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = (gpr)(int64_t)(s32)native::menu_edit_main_page_leave();   // (native override: the original is game::orig::edit_main_page_leave)
}

extern "C" void func_8010AC98(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = (gpr)(int64_t)(s32)native::mn_pick_name(lift_arg<s32>(ctx->r4));   // (native override: the original is game::orig::pick_name)
}

extern "C" void func_8010AC9C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::wr_send_match_kind_intro_code(lift_arg<s32>(ctx->r4));   // (native override: the original is game::orig::send_match_kind_intro_code)
}

extern "C" void func_8010ACA0(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::qcs_fade_out_editor_side_widgets();   // (native override: the original is game::orig::fade_out_editor_side_widgets)
}

extern "C" void func_8010ACD4(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = (gpr)(int64_t)(s32)native::mn_pick_short_name(lift_arg<s32>(ctx->r4));   // (native override: the original is game::orig::pick_short_name)
}

extern "C" void func_8010AD10(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<u32>(native::ctrl_pick_controller(lift_arg<s32>(ctx->r4)));   // (native override: the original is game::orig::pick_controller)
}

extern "C" void func_8010AD20(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::wrs_send_corner_intro_code(lift_arg<s32>(ctx->r4));   // (native override: the original is game::orig::send_corner_intro_code)
}

extern "C" void func_8010AD2C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<u32>(native::ctrl_entry_controller(lift_arg<s32>(ctx->r4)));   // (native override: the original is game::orig::entry_controller)
}

extern "C" void func_8010AD64_ovl_c(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::ovl_entrant_name_text(lift_arg<s32>(ctx->r4)));   // (native override: the original is game::orig::entrant_name_text)
}

extern "C" void func_8010AD7C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::brc_send_match_rule_codes());   // (native override: the original is game::orig::send_match_rule_codes)
}

extern "C" void func_8010ADC4(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::sh_pick_superstar(lift_arg<u32>(ctx->r4)));   // (native override: the original is game::orig::pick_superstar)
}

extern "C" void func_8010ADF4(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<u32>(native::mn_pick_costume(lift_arg<u32>(ctx->r4)));   // (native override: the original is game::orig::pick_costume)
}

extern "C" void func_8010AE24(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::util_entrant_superstar(lift_arg<s32>(ctx->r4)));   // (native override: the original is game::orig::entrant_superstar)
}

extern "C" void func_8010AE24_ovl_d(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::ovl_edit_main_page_run(lift_arg<P<void>>(ctx->r4));   // (native override: the original is game::orig::edit_main_page_run)
}

extern "C" void func_8010AE38(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::wr_match_slot_costume_menus(lift_arg<s32>(ctx->r4)));   // (native override: the original is game::orig::match_slot_costume_menus)
}

extern "C" void func_8010AE4C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = (gpr)(int64_t)(s32)native::mn_entrant_name(lift_arg<s32>(ctx->r4));   // (native override: the original is game::orig::entrant_name)
}

extern "C" void func_8010AE7C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::cam_start_entrance_end(lift_arg<s32>(ctx->r4));   // (native override: the original is game::orig::start_entrance_end_camera)
}

extern "C" void func_8010AE88(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = (gpr)(int64_t)(s32)native::mn_entrant_short_name(lift_arg<s32>(ctx->r4));   // (native override: the original is game::orig::entrant_short_name)
}

extern "C" void func_8010AEC4(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::ctrl_entrant_controller(lift_arg<s32>(ctx->r4)));   // (native override: the original is game::orig::entrant_controller)
}

extern "C" void func_8010AED8(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::glc_slot_win_or_loss(lift_arg<u32>(ctx->r4)));   // (native override: the original is game::orig::slot_win_or_loss)
}

extern "C" void func_8010AEDC(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::gea_ai_plan_115_strike_man_going_over();   // (native override: the original is game::orig::ai_plan_115_strike_man_going_over)
}

extern "C" void func_8010AEE4(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::gam_set_up_after_match_screen();   // (native override: the original is game::orig::set_up_after_match_screen)
}

extern "C" void func_8010AFD4(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<u32>(native::awa_step_to_filled_slot(lift_arg<u32>(ctx->r4), lift_arg<s32>(ctx->r5)));   // (native override: the original is game::orig::step_to_filled_slot)
}

extern "C" void func_8010B004(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::gcf_ai_plan_116_run_over_lying_target();   // (native override: the original is game::orig::ai_plan_116_run_over_lying_target)
}

extern "C" void func_8010B05C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::gam_find_title_match_winner());   // (native override: the original is game::orig::find_title_match_winner)
}

extern "C" void func_8010B130(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::tfs_show_winner_names(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5));   // (native override: the original is game::orig::show_winner_names)
}

extern "C" void func_8010B1C4(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::gce_ai_plan_117_after_whip();   // (native override: the original is game::orig::ai_plan_117_after_whip)
}

extern "C" void func_8010B1C8(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::chs_first_pick_of_team(lift_arg<s32>(ctx->r4)));   // (native override: the original is game::orig::first_pick_of_team)
}

extern "C" void func_8010B254_ovl_c(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::ovl_set_scene_cast_superstar(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<s32>(ctx->r6), lift_arg<s32>(ctx->r7)));   // (native override: the original is game::orig::set_scene_cast_superstar)
}

extern "C" void func_8010B298(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::ama_run_after_match_screen());   // (native override: the original is game::orig::run_after_match_screen)
}

extern "C" void func_8010B428_ovl_c(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::ovl_set_scene_cast_from_pick(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<s32>(ctx->r6), lift_arg<s32>(ctx->r7));   // (native override: the original is game::orig::set_scene_cast_from_pick)
}

extern "C" void func_8010B454(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::ssd_finish_after_match_screen());   // (native override: the original is game::orig::finish_after_match_screen)
}

extern "C" void func_8010B468_ovl_c(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = (gpr)(int64_t)(s32)native::ovl_set_scene_cast_from_match_slot(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<s32>(ctx->r6), lift_arg<s32>(ctx->r7));   // (native override: the original is game::orig::set_scene_cast_from_match_slot)
}

extern "C" void func_8010B4A0(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::pmc_swap_picks(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5));   // (native override: the original is game::orig::swap_picks)
}

extern "C" void func_8010B544(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::cfg_ai_plan_118_climb_in();   // (native override: the original is game::orig::ai_plan_118_climb_in)
}

extern "C" void func_8010B5A8(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::save_clear_screen_history();   // (native override: the original is game::orig::clear_screen_history)
}

extern "C" void func_8010B5BC(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::crowd_entrance_music();   // (native override: the original is game::orig::play_entrance_music)
}

extern "C" void func_8010B5D4(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::save_push_screen_history(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5));   // (native override: the original is game::orig::push_screen_history)
}

extern "C" void func_8010B63C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<u32>(native::mn_previous_screen(lift_arg<s32>(ctx->r4)));   // (native override: the original is game::orig::previous_screen)
}

extern "C" void func_8010B690(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::cfg_appearance_page_enter(lift_arg<P<void>>(ctx->r4));   // (native override: the original is game::orig::appearance_page_enter)
}

extern "C" void func_8010B6A4(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::brc_set_entrance_flag_80104CFC();   // (native override: the original is game::orig::set_entrance_flag_80104CFC)
}

extern "C" void func_8010B6F0(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::awa_step_keyframe_track());   // (native override: the original is game::orig::step_keyframe_track)
}

extern "C" void func_8010B778(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::run_entrance_step(lift_arg<s32>(ctx->r4));   // (native override: the original is game::orig::run_entrance_step)
}

extern "C" void func_8010B8B0(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::ai_plan_119_steer_run();   // (native override: the original is game::orig::ai_plan_119_steer_run)
}

extern "C" void func_8010B8F8(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::gce_ai_plan_120_steer_in_grapple();   // (native override: the original is game::orig::ai_plan_120_steer_in_grapple)
}

extern "C" void func_8010BCC4(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::gea_ai_plan_121_122_run_at_cage_wall();   // (native override: the original is game::orig::ai_plan_121_122_run_at_cage_wall)
}

extern "C" void func_8010BDF0(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::gta_split_entrant_by_team(lift_arg<s32>(ctx->r4)));   // (native override: the original is game::orig::split_entrant_by_team)
}

extern "C" void func_8010BE00(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::gam_ai_plan_123_to_cage_wall();   // (native override: the original is game::orig::ai_plan_123_to_cage_wall)
}

extern "C" void func_8010BE34(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<u32>(native::menus_move_cursor(lift_arg<P<void>>(ctx->r4), lift_arg<s32>(ctx->r5)));   // (native override: the original is game::orig::move_menu_cursor)
}

extern "C" void func_8010BF14(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::core_superstar_picked_four_times(lift_arg<s32>(ctx->r4)));   // (native override: the original is game::orig::superstar_picked_four_times)
}

extern "C" void func_8010BFC8(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::maf_ai_plan_124_125_126_hold_up_or_down();   // (native override: the original is game::orig::ai_plan_124_125_126_hold_up_or_down)
}

extern "C" void func_8010C188(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::gwm_ai_plan_127_128_129_climb_onto_cage();   // (native override: the original is game::orig::ai_plan_127_128_129_climb_onto_cage)
}

extern "C" void func_8010C400(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = (gpr)(int64_t)(s32)native::menu_appearance_page_leave();   // (native override: the original is game::orig::appearance_page_leave)
}

extern "C" void func_8010C434(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::ai_plan_130_c_up_with_down();   // (native override: the original is game::orig::ai_plan_130_c_up_with_down)
}

extern "C" void func_8010C450(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::glb_appearance_page_run(lift_arg<s32>(ctx->r4));   // (native override: the original is game::orig::appearance_page_run)
}

extern "C" void func_8010C48C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::ai_plan_131_guard_while_close();   // (native override: the original is game::orig::ai_plan_131_guard_while_close)
}

extern "C" void func_8010C51C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::ai_plan_132_strike_from_cage_wall();   // (native override: the original is game::orig::ai_plan_132_strike_from_cage_wall)
}

extern "C" void func_8010C58C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::gce_ai_plan_133_take_ladder();   // (native override: the original is game::orig::ai_plan_133_take_ladder)
}

extern "C" void func_8010C71C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::agm_scroll_menu_window(lift_arg<P<void>>(ctx->r4), lift_arg<s32>(ctx->r5));   // (native override: the original is game::orig::scroll_menu_window)
}

extern "C" void func_8010C85C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::wrs_release_stale_screen_39_slots();   // (native override: the original is game::orig::release_stale_screen_39_slots)
}

extern "C" void func_8010C8D4(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::menu_clear_screen_39_slot(lift_arg<P<void>>(ctx->r4), lift_arg<s32>(ctx->r5));   // (native override: the original is game::orig::clear_screen_39_slot)
}

extern "C" void func_8010C928(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::maf_finish_select_and_pick_next_screen());   // (native override: the original is game::orig::finish_select_and_pick_next_screen)
}

extern "C" void func_8010C9D8(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::gcf_ai_plan_134_place_ladder();   // (native override: the original is game::orig::ai_plan_134_place_ladder)
}

extern "C" void func_8010CAFC(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::wr_match_slot_superstar(lift_arg<s32>(ctx->r4)));   // (native override: the original is game::orig::match_slot_superstar)
}

extern "C" void func_8010CB10(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::wr_match_slot_costume(lift_arg<s32>(ctx->r4)));   // (native override: the original is game::orig::match_slot_costume)
}

extern "C" void func_8010CB24(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = (gpr)(int64_t)(s32)native::mn_entrant_superstar_name(lift_arg<s32>(ctx->r4));   // (native override: the original is game::orig::entrant_superstar_name)
}

extern "C" void func_8010CB60(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::misc_write_with_text(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5));   // (native override: the original is game::orig::write_with_text)
}

extern "C" void func_8010CBA0(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::eng_with_text_texture(lift_arg<P<u8>>(ctx->r4)));   // (native override: the original is game::orig::with_text_texture)
}

extern "C" void func_8010CC0C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::glc2_ai_plan_135_climb_ladder();   // (native override: the original is game::orig::ai_plan_135_climb_ladder)
}

extern "C" void func_8010CC10(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::ui_scene_text_string(lift_arg<s32>(ctx->r5)));   // (native override: the original is game::orig::scene_text_string)
}

extern "C" void func_8010CC24(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::caa_apply_remembered_match_settings();   // (native override: the original is game::orig::apply_remembered_match_settings)
}

extern "C" void func_8010CCC8(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::ui_load_story_text_bank(lift_arg<s32>(ctx->r4));   // (native override: the original is game::orig::load_story_text_bank)
}

extern "C" void func_8010CD18(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::agm_pick_victory_scene());   // (native override: the original is game::orig::pick_victory_scene)
}

extern "C" void func_8010CD78(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::qcs_show_page_box(lift_arg<s32>(ctx->r4));   // (native override: the original is game::orig::show_page_box)
}

extern "C" void func_8010CE3C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::ui_step_fade_down_b();   // (native override: the original is game::orig::step_fade_down_b)
}

extern "C" void func_8010CE80(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::ui_start_fade_from_full_b();   // (native override: the original is game::orig::start_fade_from_full_b)
}

extern "C" void func_8010CE9C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::scene_put_slot_on_mark(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5));   // (native override: the original is game::orig::put_scene_slot_on_mark)
}

extern "C" void func_8010CED4(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::cfg_move_categories_page_enter(lift_arg<P<void>>(ctx->r4));   // (native override: the original is game::orig::move_categories_page_enter)
}

extern "C" void func_8010CF04(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::save_set_belt_carrier(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<s32>(ctx->r6), lift_arg<s32>(ctx->r7)));   // (native override: the original is game::orig::set_belt_carrier)
}

extern "C" void func_8010CFA8(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::caa_start_scene_entrance(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5));   // (native override: the original is game::orig::start_scene_entrance)
}

extern "C" void func_8010D29C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::gce_run_scene_commands(lift_arg<s32>(ctx->r4)));   // (native override: the original is game::orig::run_scene_commands)
}

extern "C" void func_8010D3B0(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::tfs_match_kind_text_id());   // (native override: the original is game::orig::match_kind_text_id)
}

extern "C" void func_8010D57C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::maf_ai_plan_136_climb_ladder_striking();   // (native override: the original is game::orig::ai_plan_136_climb_ladder_striking)
}

extern "C" void func_8010D6F0(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::ai_plan_137_choose_again();   // (native override: the original is game::orig::ai_plan_137_choose_again)
}

extern "C" void func_8010D70C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::cfg_ai_plan_138_climb_ladder_for_prize();   // (native override: the original is game::orig::ai_plan_138_climb_ladder_for_prize)
}

extern "C" void func_8010D76C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::menu_move_categories_page_leave(lift_arg<P<void>>(ctx->r4));   // (native override: the original is game::orig::move_categories_page_leave)
}

extern "C" void func_8010D7BC(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::cfg_move_categories_page_run(lift_arg<s32>(ctx->r4));   // (native override: the original is game::orig::move_categories_page_run)
}

extern "C" void func_8010D874(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::maf_reset_remembered_choices(lift_arg<s32>(ctx->r4));   // (native override: the original is game::orig::reset_remembered_choices)
}

extern "C" void func_8010D93C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::gla_ai_plan_139_attack_man_on_ladder();   // (native override: the original is game::orig::ai_plan_139_attack_man_on_ladder)
}

extern "C" void func_8010D97C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::cam_anim_height_offset(lift_arg<s32>(ctx->r4)));   // (native override: the original is game::orig::anim_camera_height_offset)
}

extern "C" void func_8010D9A4(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::ama_frame_scene_shot();   // (native override: the original is game::orig::frame_scene_shot)
}

extern "C" void func_8010DB64(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::agm_show_scene_cast();   // (native override: the original is game::orig::show_scene_cast)
}

extern "C" void func_8010DC70(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::scene_set_stage(lift_arg<s32>(ctx->r4)));   // (native override: the original is game::orig::set_scene_stage)
}

extern "C" void func_8010DC80(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::htm_build_fighting_style_rows(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<s32>(ctx->r6));   // (native override: the original is game::orig::build_fighting_style_rows)
}

extern "C" void func_8010DDCC(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::sls_set_shown_scene_text();   // (native override: the original is game::orig::set_shown_scene_text)
}

extern "C" void func_8010DE5C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::cam_update_scene_view();   // (native override: the original is game::orig::update_scene_view)
}

extern "C" void func_8010DEB0(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::hfs_scene_fade_for_next_place(lift_arg<s32>(ctx->r4)));   // (native override: the original is game::orig::scene_fade_for_next_place)
}

extern "C" void func_8010DED4(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::ai_unreferenced_plan_reset_a();   // (native override: the original is game::orig::ai_unreferenced_plan_reset_a)
}

extern "C" void func_8010DEF0(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::cfg_ai_unreferenced_fetch_weapon_step();   // (native override: the original is game::orig::ai_unreferenced_fetch_weapon_step)
}

extern "C" void func_8010DF98(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::gce_wait_scene_command(lift_arg<s32>(ctx->r4)));   // (native override: the original is game::orig::wait_scene_command)
}

extern "C" void func_8010E208(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::cfg_fighting_style_page_enter(lift_arg<P<void>>(ctx->r4));   // (native override: the original is game::orig::fighting_style_page_enter)
}

extern "C" void func_8010E250(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::ai_unreferenced_plan_reset_b();   // (native override: the original is game::orig::ai_unreferenced_plan_reset_b)
}

extern "C" void func_8010E26C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::glc_ai_unreferenced_go_to_ally_step();   // (native override: the original is game::orig::ai_unreferenced_go_to_ally_step)
}

extern "C" void func_8010E3F4(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::gam_ai_unreferenced_go_to_next_man_step();   // (native override: the original is game::orig::ai_unreferenced_go_to_next_man_step)
}

extern "C" void func_8010E550(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::pmc_wrestler_state_2_round_apron_corner(lift_arg<P<void>>(ctx->r4));   // (native override: the original is game::orig::wrestler_state_2_round_apron_corner)
}

extern "C" void func_8010E5C8(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::agm_wrestler_state_58_r_at_man_in_corner(lift_arg<P<void>>(ctx->r4));   // (native override: the original is game::orig::wrestler_state_58_r_at_man_in_corner)
}

extern "C" void func_8010E604(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::eng_play_scene_music();   // (native override: the original is game::orig::play_scene_music)
}

extern "C" void func_8010E648(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::gla_play_scene_script(lift_arg<s32>(ctx->r4));   // (native override: the original is game::orig::play_scene_script)
}

extern "C" void func_8010E660(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::brc_wrestler_state_59_61_65_man_in_corner_answer(lift_arg<P<void>>(ctx->r4));   // (native override: the original is game::orig::wrestler_state_59_61_65_man_in_corner_answer)
}

extern "C" void func_8010E6D0(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::agm_wrestler_state_60_l_at_man_in_corner(lift_arg<P<void>>(ctx->r4));   // (native override: the original is game::orig::wrestler_state_60_l_at_man_in_corner)
}

extern "C" void func_8010E768(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::pmc_wrestler_state_62_seat_man_in_corner(lift_arg<P<void>>(ctx->r4));   // (native override: the original is game::orig::wrestler_state_62_seat_man_in_corner)
}

extern "C" void func_8010E7F4(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::caa_wrestler_state_63_being_seated_in_corner(lift_arg<P<void>>(ctx->r4));   // (native override: the original is game::orig::wrestler_state_63_being_seated_in_corner)
}

extern "C" void func_8010E928(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::pmc_wrestler_state_64_at_man_seated_in_corner(lift_arg<P<void>>(ctx->r4));   // (native override: the original is game::orig::wrestler_state_64_at_man_seated_in_corner)
}

extern "C" void func_8010E9AC(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::wh_state_22_crash_by_ring_post(lift_arg<P<void>>(ctx->r4));   // (native override: the original is game::orig::wrestler_state_22_crash_by_ring_post)
}

extern "C" void func_8010E9E8(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::gwm_wrestler_state_24_in_corner(lift_arg<P<void>>(ctx->r4), lift_arg<s32>(ctx->r7));   // (native override: the original is game::orig::wrestler_state_24_in_corner)
}

extern "C" void func_8010EC30(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::qcs_fighting_style_page_leave();   // (native override: the original is game::orig::fighting_style_page_leave)
}

extern "C" void func_8010EC90(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::hfs_wrestler_state_25_corner_bump(lift_arg<P<void>>(ctx->r4));   // (native override: the original is game::orig::wrestler_state_25_corner_bump)
}

extern "C" void func_8010ECC4(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::cfg_fighting_style_page_run(lift_arg<s32>(ctx->r4));   // (native override: the original is game::orig::fighting_style_page_run)
}

extern "C" void func_8010ED30(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::gcf_wrestler_state_52_seated_in_corner(lift_arg<P<void>>(ctx->r4), lift_arg<s32>(ctx->r7));   // (native override: the original is game::orig::wrestler_state_52_seated_in_corner)
}

extern "C" void func_8010EEE8(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::brc_place_at_fixed_spot(lift_arg<P<void>>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<s32>(ctx->r6)));   // (native override: the original is game::orig::place_at_fixed_spot)
}

extern "C" void func_8010EF20(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::eng_atan2_or_default(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<s32>(ctx->r6)));   // (native override: the original is game::orig::atan2_or_default)
}

extern "C" void func_8010EF5C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::scene_path_point(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5)));   // (native override: the original is game::orig::path_point)
}

extern "C" void func_8010EF7C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::entrances_path_low_flags(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5)));   // (native override: the original is game::orig::path_point_low_flags)
}

extern "C" void func_8010EFA0(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::entrances_path_high_flags(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5)));   // (native override: the original is game::orig::path_point_high_flags)
}

extern "C" void func_8010EFB0(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::gla_wrestler_state_3_running(lift_arg<P<void>>(ctx->r4));   // (native override: the original is game::orig::wrestler_state_3_running)
}

extern "C" void func_8010EFC4(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::entrances_read_path_point(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<P<void>>(ctx->r6)));   // (native override: the original is game::orig::read_path_point)
}

extern "C" void func_8010F058(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::math_turn_angle_toward_by(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<s32>(ctx->r6)));   // (native override: the original is game::orig::turn_angle_toward_by)
}

extern "C" void func_8010F0A4(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::entrances_step_path(lift_arg<s32>(ctx->r4)));   // (native override: the original is game::orig::step_actor_along_path)
}

extern "C" void func_8010F170(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::ctrl_winner_slot_controller());   // (native override: the original is game::orig::winner_slot_controller)
}

extern "C" void func_8010F194(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::ctrl_set_menu_input_controller();   // (native override: the original is game::orig::set_menu_input_controller)
}

extern "C" void func_8010F2E4(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::hfs_winner_entrance_song());   // (native override: the original is game::orig::winner_entrance_song)
}

extern "C" void func_8010F3FC(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::ama_play_menu_screen_music();   // (native override: the original is game::orig::play_menu_screen_music)
}

extern "C" void func_8010F478(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::cfg_parameters_page_enter(lift_arg<P<void>>(ctx->r4));   // (native override: the original is game::orig::parameters_page_enter)
}

extern "C" void func_8010F558(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::eng_step_result_reveal_progress(lift_arg<s32>(ctx->r4)));   // (native override: the original is game::orig::step_result_reveal_progress)
}

extern "C" void func_8010F570(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::wh_place_actor_at_wrestler(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5));   // (native override: the original is game::orig::place_actor_at_wrestler)
}

extern "C" void func_8010F5A0(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<u32>(native::pmc_apply_league_match_result(lift_arg<P<void>>(ctx->r4)));   // (native override: the original is game::orig::apply_league_match_result)
}

extern "C" void func_8010F5C0(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::gta_place_actor_on_mark(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5));   // (native override: the original is game::orig::place_actor_on_mark)
}

extern "C" void func_8010F624(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::teams_rope_rebound(lift_arg<P<void>>(ctx->r4));   // (native override: the original is game::orig::wrestler_state_4_rope_rebound)
}

extern "C" void func_8010F688(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::wh_copy_pick_extras_to_slot(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5));   // (native override: the original is game::orig::copy_pick_extras_to_slot)
}

extern "C" void func_8010F6CC(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::gam_apply_two_sides_match_result(lift_arg<P<void>>(ctx->r4)));   // (native override: the original is game::orig::apply_two_sides_match_result)
}

extern "C" void func_8010F6EC(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::awa_move_entrance_actor_by_mode(lift_arg<s32>(ctx->r4));   // (native override: the original is game::orig::move_entrance_actor_by_mode)
}

extern "C" void func_8010F794(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::entrances_actor_phases(lift_arg<s32>(ctx->r4), lift_arg<P<void>>(ctx->r5));   // (native override: the original is game::orig::step_entrance_actor_phases)
}

extern "C" void func_8010F900(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = (gpr)(int64_t)(s32)native::gcf_apply_ranking_match_result();   // (native override: the original is game::orig::apply_ranking_match_result)
}

extern "C" void func_8010FB2C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::gcf_wrestler_state_5_running_collision(lift_arg<P<void>>(ctx->r4));   // (native override: the original is game::orig::wrestler_state_5_running_collision)
}

extern "C" void func_8010FBE4(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::ama_bracket_advance_line_points(lift_arg<P<void>>(ctx->r4), lift_arg<s32>(ctx->r7)));   // (native override: the original is game::orig::bracket_advance_line_points)
}

extern "C" void func_8010FCB4(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::core_finish_actor_model_load(lift_arg<s32>(ctx->r4));   // (native override: the original is game::orig::finish_actor_model_load)
}

extern "C" void func_8010FCDC(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::pmc_wrestler_state_6_running_roll(lift_arg<P<void>>(ctx->r4));   // (native override: the original is game::orig::wrestler_state_6_running_roll)
}

extern "C" void func_8010FD18(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::gwm_update_entrance_actor(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<s32>(ctx->r6));   // (native override: the original is game::orig::update_entrance_actor)
}

extern "C" void func_8010FD48(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::hfs_move_bracket_marker_along_line(lift_arg<P<void>>(ctx->r4));   // (native override: the original is game::orig::move_bracket_marker_along_line)
}

extern "C" void func_8010FD74(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::htm_wrestler_state_165_turn_into_run(lift_arg<P<void>>(ctx->r4));   // (native override: the original is game::orig::wrestler_state_165_turn_into_run)
}

extern "C" void func_8010FE8C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::caa_advance_bracket_winner(lift_arg<P<void>>(ctx->r4), lift_arg<s32>(ctx->r6), lift_arg<s32>(ctx->r7)));   // (native override: the original is game::orig::advance_bracket_winner)
}

extern "C" void func_8010FE8C_ovl_d(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = (gpr)(int64_t)(s32)native::ovl_parameters_page_leave();   // (native override: the original is game::orig::parameters_page_leave)
}

extern "C" void func_8010FEFC(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::gld_parameter_points_page_run(lift_arg<s32>(ctx->r4));   // (native override: the original is game::orig::parameter_points_page_run)
}

extern "C" void func_8010FF78(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::gce_choose_run_heading(lift_arg<P<void>>(ctx->r4), lift_arg<P<s32>>(ctx->r5)));   // (native override: the original is game::orig::choose_run_heading)
}

extern "C" void func_801100B4_ovl_c(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::ovl_put_winner_in_first_slots(lift_arg<s32>(ctx->r4));   // (native override: the original is game::orig::put_winner_in_first_slots)
}

extern "C" void func_80110200(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::hfs_place_other_entrance_actors(lift_arg<s32>(ctx->r4));   // (native override: the original is game::orig::place_other_entrance_actors)
}

extern "C" void func_80110254(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::caa_advance_tournament_after_result();   // (native override: the original is game::orig::advance_tournament_after_result)
}

extern "C" void func_80110308(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = (gpr)(int64_t)(s32)native::glc_reached_rope_side_facing(lift_arg<P<void>>(ctx->r4));   // (native override: the original is game::orig::reached_rope_side_facing)
}

extern "C" void func_80110340(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::eng_load_actor_looks_b(lift_arg<P<void>>(ctx->r4));   // (native override: the original is game::orig::load_actor_looks_b)
}

extern "C" void func_80110398(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::ssd_set_intro_actor_carried_items(lift_arg<s32>(ctx->r4));   // (native override: the original is game::orig::set_intro_actor_carried_items)
}

extern "C" void func_80110410(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::gcf_try_running_action(lift_arg<P<void>>(ctx->r4)));   // (native override: the original is game::orig::try_running_action)
}

extern "C" void func_801104A0(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::gta_show_text_read_page_turn(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r6)));   // (native override: the original is game::orig::show_text_read_page_turn)
}

extern "C" void func_801104E8(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::agm_update_intro_actors();   // (native override: the original is game::orig::update_intro_actors)
}

extern "C" void func_80110504(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::gcf_menu_row_step_allowed(lift_arg<P<void>>(ctx->r4)));   // (native override: the original is game::orig::menu_row_step_allowed)
}

extern "C" void func_80110620(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::brc_touch_picture_cache_slot(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5));   // (native override: the original is game::orig::touch_picture_cache_slot)
}

extern "C" void func_80110698(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::ama_cached_picture_file(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5)));   // (native override: the original is game::orig::cached_picture_file)
}

extern "C" void func_801106C4(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = (gpr)(int64_t)(s32)native::ama_step_profile_number_field(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<s32>(ctx->r6));   // (native override: the original is game::orig::step_profile_number_field)
}

extern "C" void func_80110788(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::menus_confirm_match_setup(lift_arg<P<void>>(ctx->r4), lift_arg<s32>(ctx->r5)));   // (native override: the original is game::orig::confirm_match_setup_item)
}

extern "C" void func_80110880(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::brc_whipped_corner_counter_input(lift_arg<P<void>>(ctx->r4), lift_arg<P<void>>(ctx->r5), lift_arg<s32>(ctx->r6)));   // (native override: the original is game::orig::whipped_corner_counter_input)
}

extern "C" void func_801108A8(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::eng_picture_file_palette_and_pixels(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<s32>(ctx->r6)));   // (native override: the original is game::orig::picture_file_palette_and_pixels)
}

extern "C" void func_801108F8(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::htm_load_picture_file_texture(lift_arg<P<P<void>>>(ctx->r4), lift_arg<s32>(ctx->r5)));   // (native override: the original is game::orig::load_picture_file_texture)
}

extern "C" void func_801109D8(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::brc_try_running_ground_strike(lift_arg<P<void>>(ctx->r4)));   // (native override: the original is game::orig::try_running_ground_strike)
}

extern "C" void func_80110A90(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::gea_try_running_through_ropes(lift_arg<P<void>>(ctx->r4), lift_arg<s32>(ctx->r5)));   // (native override: the original is game::orig::try_running_through_ropes)
}

extern "C" void func_80110C20(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::menus_confirm_item(lift_arg<s32>(ctx->r4), lift_arg<P<void>>(ctx->r5)));   // (native override: the original is game::orig::confirm_menu_item)
}

extern "C" void func_80110CE8(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::htm_load_picture_file_texture_wrapped(lift_arg<P<P<void>>>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<s32>(ctx->r6), lift_arg<s32>(ctx->r7), lift_arg<s32>((u32)*P<u32>((u32)ctx->r29 + 16)), lift_arg<s32>((u32)*P<u32>((u32)ctx->r29 + 20))));   // (native override: the original is game::orig::load_picture_file_texture_wrapped)
}

extern "C" void func_80110DF4(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::glc_pick_title_holders(lift_arg<s32>(ctx->r4));   // (native override: the original is game::orig::pick_title_holders)
}

extern "C" void func_80110F58(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::chs_fill_label_pairs_8015B828(lift_arg<s32>(ctx->r4));   // (native override: the original is game::orig::fill_label_pairs_8015B828)
}

extern "C" void func_801111C0(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::ssd_draw_intro_featured_names(lift_arg<P<P<void>>>(ctx->r4), lift_arg<P<void>>(ctx->r5));   // (native override: the original is game::orig::draw_intro_featured_names)
}

extern "C" void func_801112F0(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::gwm_resolve_running_contact(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<s32>(ctx->r6)));   // (native override: the original is game::orig::resolve_running_contact)
}

extern "C" void func_80111650(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::maf_draw_intro_target_lines(lift_arg<P<P<s32>>>(ctx->r4), lift_arg<P<void>>(ctx->r5));   // (native override: the original is game::orig::draw_intro_target_lines)
}

extern "C" void func_801117E4(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::brc_try_hop_over_lying_man(lift_arg<P<void>>(ctx->r4), lift_arg<P<void>>(ctx->r5), lift_arg<s32>(ctx->r6)));   // (native override: the original is game::orig::try_hop_over_lying_man)
}

extern "C" void func_801118D8(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::core_may_springboard_now(lift_arg<s32>(ctx->r4)));   // (native override: the original is game::orig::may_springboard_now)
}

extern "C" void func_80111910(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::menu_copy_short_name(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<s32>(ctx->r6)));   // (native override: the original is game::orig::copy_short_name)
}

extern "C" void func_80111918(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::gam_at_springboard_spot(lift_arg<P<void>>(ctx->r4), lift_arg<s32>(ctx->r5)));   // (native override: the original is game::orig::at_springboard_spot)
}

extern "C" void func_80111960(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::htm_draw_intro_roster_roll(lift_arg<P<P<s32>>>(ctx->r4), lift_arg<P<void>>(ctx->r5));   // (native override: the original is game::orig::draw_intro_roster_roll)
}

extern "C" void func_80111978(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = (gpr)(int64_t)(s32)native::menu_ally_enemy_page_leave();   // (native override: the original is game::orig::ally_enemy_page_leave)
}

extern "C" void func_801119AC(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::gla_ally_enemy_page_run(lift_arg<P<void>>(ctx->r4));   // (native override: the original is game::orig::ally_enemy_page_run)
}

extern "C" void func_80111AF0(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::gwm_wrestler_state_54_lift_attacker(lift_arg<P<void>>(ctx->r4));   // (native override: the original is game::orig::wrestler_state_54_lift_attacker)
}

extern "C" void func_80111CCC(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::gea_draw_intro_picture_loop(lift_arg<P<P<void>>>(ctx->r4), lift_arg<P<void>>(ctx->r5));   // (native override: the original is game::orig::draw_intro_picture_loop)
}

extern "C" void func_80111DA8(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::gam_wrestler_state_55_lifted_man(lift_arg<P<void>>(ctx->r4));   // (native override: the original is game::orig::wrestler_state_55_lifted_man)
}

extern "C" void func_80111EC0(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::wrs_reset_move_tally(lift_arg<P<void>>(ctx->r4));   // (native override: the original is game::orig::reset_move_tally)
}

extern "C" void func_80111EF4(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::gta_shift_letter(lift_arg<s32>(ctx->r4), lift_arg<P<s8>>(ctx->r5), lift_arg<s32>(ctx->r6)));   // (native override: the original is game::orig::shift_letter)
}

extern "C" void func_80111F18(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::qcs_advance_move_tallies();   // (native override: the original is game::orig::advance_move_tallies)
}

extern "C" void func_80111F74(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::hfs_build_name_ticker_text(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<s32>(ctx->r6));   // (native override: the original is game::orig::build_name_ticker_text)
}

extern "C" void func_80111F90(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::wh_tally_move_hit(lift_arg<P<void>>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<s32>(ctx->r6));   // (native override: the original is game::orig::tally_move_hit)
}

extern "C" void func_80112074(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::cfg_apply_move_damage(lift_arg<s32>(ctx->r4), lift_arg<P<void>>(ctx->r5)));   // (native override: the original is game::orig::apply_move_damage)
}

extern "C" void func_8011209C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::caa_draw_name_ticker(lift_arg<P<P<void>>>(ctx->r4), lift_arg<P<void>>(ctx->r5));   // (native override: the original is game::orig::draw_name_ticker)
}

extern "C" void func_8011217C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::cfg_name_entry_page_enter(lift_arg<P<void>>(ctx->r4));   // (native override: the original is game::orig::name_entry_page_enter)
}

extern "C" void func_80112308(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::ssd_build_title_reveal_text(lift_arg<s32>(ctx->r4)));   // (native override: the original is game::orig::build_title_reveal_text)
}

extern "C" void func_8011241C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::gce_compute_down_time(lift_arg<P<void>>(ctx->r4), lift_arg<P<void>>(ctx->r5), lift_arg<u32>(ctx->r6), lift_arg<s32>(ctx->r7)));   // (native override: the original is game::orig::compute_down_time)
}

extern "C" void func_80112454(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::agm_draw_title_reveal(lift_arg<P<P<void>>>(ctx->r4), lift_arg<P<void>>(ctx->r5));   // (native override: the original is game::orig::draw_title_reveal)
}

extern "C" void func_801125E8(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::ama_draw_intro_static_tiles(lift_arg<P<P<void>>>(ctx->r4));   // (native override: the original is game::orig::draw_intro_static_tiles)
}

extern "C" void func_801127B0(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::agm_turned_quad_corners(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<s32>(ctx->r6), lift_arg<P<void>>(ctx->r7), lift_arg<P<void>>((u32)*P<u32>((u32)ctx->r29 + 16)), lift_arg<s32>((u32)*P<u32>((u32)ctx->r29 + 20)), lift_arg<s32>((u32)*P<u32>((u32)ctx->r29 + 24)));   // (native override: the original is game::orig::turned_quad_corners)
}

extern "C" void func_801128C8(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::gla_roll_chance_by_kind(lift_arg<s32>(ctx->r4), lift_arg<P<void>>(ctx->r5), lift_arg<u32>(ctx->r6)));   // (native override: the original is game::orig::roll_chance_by_kind)
}

extern "C" void func_8011290C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::util_empty_8011290C();   // (native override: the original is game::orig::empty_8011290C)
}

extern "C" void func_80112920(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<P<s8>>(native::menu_write_name_and_partner_text(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<P<u8>>(ctx->r6)));   // (native override: the original is game::orig::write_name_and_partner_text)
}

extern "C" void func_8011294C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::ssd_name_entry_page_leave();   // (native override: the original is game::orig::name_entry_page_leave)
}

extern "C" void func_80112960(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::agm_draw_turned_screen_quad(lift_arg<P<P<void>>>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<s32>(ctx->r6), lift_arg<s32>(ctx->r7), lift_arg<s32>((u32)*P<u32>((u32)ctx->r29 + 16)), lift_arg<s32>((u32)*P<u32>((u32)ctx->r29 + 20)), lift_arg<s32>((u32)*P<u32>((u32)ctx->r29 + 24)), lift_arg<s32>((u32)*P<u32>((u32)ctx->r29 + 28)));   // (native override: the original is game::orig::draw_turned_screen_quad)
}

extern "C" void func_8011298C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::menu_name_and_partner_text(lift_arg<P<u8>>(ctx->r4), lift_arg<s32>(ctx->r5)));   // (native override: the original is game::orig::name_and_partner_text)
}

extern "C" void func_80112A0C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::misc_write_w_prefixed_text(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5));   // (native override: the original is game::orig::write_w_prefixed_text)
}

extern "C" void func_80112A4C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::eng_w_prefixed_text(lift_arg<P<u8>>(ctx->r4)));   // (native override: the original is game::orig::w_prefixed_text)
}

extern "C" void func_80112ABC(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::misc_write_ampersand_prefixed_text(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5));   // (native override: the original is game::orig::write_ampersand_prefixed_text)
}

extern "C" void func_80112ADC(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::gld_name_entry_page_run(lift_arg<P<void>>(ctx->r4));   // (native override: the original is game::orig::name_entry_page_run)
}

extern "C" void func_80112AFC(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::eng_ampersand_prefixed_text(lift_arg<s32>(ctx->r4)));   // (native override: the original is game::orig::ampersand_prefixed_text)
}

extern "C" void func_80112B60(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<P<s8>>(native::menu_write_number_and_bracket_text(lift_arg<s32>(ctx->r4), lift_arg<u32>(ctx->r5)));   // (native override: the original is game::orig::write_number_and_bracket_text)
}

extern "C" void func_80112BD0(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::menu_number_and_bracket_text(lift_arg<s32>(ctx->r4)));   // (native override: the original is game::orig::number_and_bracket_text)
}

extern "C" void func_80112C34(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::ui_text_for_code(lift_arg<s32>(ctx->r4)));   // (native override: the original is game::orig::text_for_code)
}

extern "C" void func_80112DD8(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::gta_record_stats_text(lift_arg<P<void>>(ctx->r4), lift_arg<s32>(ctx->r5)));   // (native override: the original is game::orig::record_stats_text)
}

extern "C" void func_80112EB4(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::core_write_reign_number_text(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5));   // (native override: the original is game::orig::write_reign_number_text)
}

extern "C" void func_80112F1C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::chs_reign_number_text(lift_arg<s32>(ctx->r4)));   // (native override: the original is game::orig::reign_number_text)
}

extern "C" void func_80112FA0(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::chs_write_letter_number_text(lift_arg<P<s8>>(ctx->r4), lift_arg<s32>(ctx->r5)));   // (native override: the original is game::orig::write_letter_number_text)
}

extern "C" void func_80112FBC(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::caa_draw_intro_letterbox(lift_arg<P<P<void>>>(ctx->r4));   // (native override: the original is game::orig::draw_intro_letterbox)
}

extern "C" void func_80112FE0(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::gwm_wrestler_state_66_pin_attacker(lift_arg<P<void>>(ctx->r4));   // (native override: the original is game::orig::wrestler_state_66_pin_attacker)
}

extern "C" void func_80112FF4(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::eng_letter_number_text(lift_arg<s32>(ctx->r4)));   // (native override: the original is game::orig::letter_number_text)
}

extern "C" void func_80113064(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::core_write_entrant_ordinal_text(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5));   // (native override: the original is game::orig::write_entrant_ordinal_text)
}

extern "C" void func_801130B8(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::eng_entrant_ordinal_text(lift_arg<s32>(ctx->r4)));   // (native override: the original is game::orig::entrant_ordinal_text)
}

extern "C" void func_801131CC(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::eng_place_text(lift_arg<s32>(ctx->r4)));   // (native override: the original is game::orig::place_text)
}

extern "C" void func_80113238(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<P<s8>>(native::sls_copy_match_title_text(lift_arg<P<s8>>(ctx->r4), lift_arg<s32>(ctx->r5)));   // (native override: the original is game::orig::copy_match_title_text)
}

extern "C" void func_801132F4(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::cfg_draw_intro_picture_ring(lift_arg<P<P<void>>>(ctx->r4), lift_arg<P<void>>(ctx->r5));   // (native override: the original is game::orig::draw_intro_picture_ring)
}

extern "C" void func_80113308(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::gcf_wrestler_state_67_pinned_man(lift_arg<P<void>>(ctx->r4));   // (native override: the original is game::orig::wrestler_state_67_pinned_man)
}

extern "C" void func_80113314(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = (gpr)(int64_t)(s32)native::qcs_match_title_text(lift_arg<s32>(ctx->r4));   // (native override: the original is game::orig::match_title_text)
}

extern "C" void func_80113394(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::eng_write_time_limit_caption(lift_arg<P<s8>>(ctx->r4));   // (native override: the original is game::orig::write_time_limit_caption)
}

extern "C" void func_801133F4(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::eng_time_limit_caption_texture());   // (native override: the original is game::orig::time_limit_caption_texture)
}

extern "C" void func_8011345C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<P<u8>>(native::qcs_write_short_name_from_digits(lift_arg<P<u8>>(ctx->r4), lift_arg<P<void>>(ctx->r5)));   // (native override: the original is game::orig::write_short_name_from_digits)
}

extern "C" void func_80113474(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::gce_wrestler_state_68_74_pin_count_attacker(lift_arg<P<void>>(ctx->r4));   // (native override: the original is game::orig::wrestler_state_68_74_pin_count_attacker)
}

extern "C" void func_801134C8(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::gta_two_character_text(lift_arg<P<void>>(ctx->r4)));   // (native override: the original is game::orig::two_character_text)
}

extern "C" void func_80113540(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::ui_text_width_plain(lift_arg<s32>(ctx->r4)));   // (native override: the original is game::orig::text_width_plain)
}

extern "C" void func_80113568(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::util_get_word_80155660());   // (native override: the original is game::orig::get_word_80155660)
}

extern "C" void func_80113574(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::util_always_zero_80113574());   // (native override: the original is game::orig::always_zero_80113574)
}

extern "C" void func_8011357C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::util_always_zero_8011357C());   // (native override: the original is game::orig::always_zero_8011357C)
}

extern "C" void func_80113584(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::ui_text_grid_buffer());   // (native override: the original is game::orig::text_grid_buffer)
}

extern "C" void func_80113590(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::brc_format_signed_number_padded(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<s32>(ctx->r6), lift_arg<s32>(ctx->r7), lift_arg<s32>((u32)*P<u32>((u32)ctx->r29 + 16))));   // (native override: the original is game::orig::format_signed_number_padded)
}

extern "C" void func_80113644(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::awa_build_number_grid_lines(lift_arg<s32>(ctx->r5)));   // (native override: the original is game::orig::build_number_grid_lines)
}

extern "C" void func_80113700(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::sls_build_text_grid_lines(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5)));   // (native override: the original is game::orig::build_text_grid_lines)
}

extern "C" void func_80113814(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::hfs_build_text_grid_for_label(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5)));   // (native override: the original is game::orig::build_text_grid_for_label)
}

extern "C" void func_80113860(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::gla_wrestler_state_69_75_pin_count_man(lift_arg<P<void>>(ctx->r4));   // (native override: the original is game::orig::wrestler_state_69_75_pin_count_man)
}

extern "C" void func_8011388C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::pmc_build_menu_bone_chain(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5)));   // (native override: the original is game::orig::build_menu_bone_chain)
}

extern "C" void func_80113A30(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::gam_draw_superstar_profile(lift_arg<P<P<void>>>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<s32>(ctx->r6), lift_arg<s32>(ctx->r7));   // (native override: the original is game::orig::draw_superstar_profile)
}

extern "C" void func_80113A90(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::htm_draw_intro_lightning_flash(lift_arg<P<P<s32>>>(ctx->r4), lift_arg<P<void>>(ctx->r5));   // (native override: the original is game::orig::draw_intro_lightning_flash)
}

extern "C" void func_80113B2C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::menu_start_name_entry(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<s32>(ctx->r6), lift_arg<s32>(ctx->r7), lift_arg<s32>((u32)*P<u32>((u32)ctx->r29 + 16)));   // (native override: the original is game::orig::start_name_entry)
}

extern "C" void func_80113BA4(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::menu_trimmed_name_length(lift_arg<s32>(ctx->r4)));   // (native override: the original is game::orig::trimmed_name_length)
}

extern "C" void func_80113BDC(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::qcs_copy_trimmed_name(lift_arg<P<u8>>(ctx->r4), lift_arg<s32>(ctx->r5));   // (native override: the original is game::orig::copy_trimmed_name)
}

extern "C" void func_80113C3C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::gce_height_weight_page_enter(lift_arg<P<void>>(ctx->r4));   // (native override: the original is game::orig::height_weight_page_enter)
}

extern "C" void func_80113D90(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::util_add_sixty(lift_arg<s32>(ctx->r4)));   // (native override: the original is game::orig::add_sixty)
}

extern "C" void func_80113D98(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::core_set_quad_vertex_alpha(lift_arg<P<void>>(ctx->r4), lift_arg<s32>(ctx->r5));   // (native override: the original is game::orig::set_quad_vertex_alpha)
}

extern "C" void func_80113DB4(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::htm_draw_tinted_picture_tiles(lift_arg<P<P<void>>>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<s32>(ctx->r6), lift_arg<s32>(ctx->r7), lift_arg<s32>((u32)*P<u32>((u32)ctx->r29 + 16)), lift_arg<s32>((u32)*P<u32>((u32)ctx->r29 + 20)), lift_arg<s32>((u32)*P<u32>((u32)ctx->r29 + 24)), lift_arg<s32>((u32)*P<u32>((u32)ctx->r29 + 28)), lift_arg<s32>((u32)*P<u32>((u32)ctx->r29 + 32)), lift_arg<u8>((u32)*P<u32>((u32)ctx->r29 + 36)));   // (native override: the original is game::orig::draw_tinted_picture_tiles)
}

extern "C" void func_80113DE0(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::cfg_draw_intro_burning_logo(lift_arg<P<P<s32>>>(ctx->r4), lift_arg<P<void>>(ctx->r5));   // (native override: the original is game::orig::draw_intro_burning_logo)
}

extern "C" void func_80114294(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::gea_draw_screen_picture(lift_arg<P<P<s32>>>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<s32>(ctx->r6), lift_arg<s32>(ctx->r7), lift_arg<s32>((u32)*P<u32>((u32)ctx->r29 + 16)), lift_arg<s32>((u32)*P<u32>((u32)ctx->r29 + 20)), lift_arg<u8>((u32)*P<u32>((u32)ctx->r29 + 24)));   // (native override: the original is game::orig::draw_screen_picture)
}

extern "C" void func_80114348(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::crowd_unpack_match_movesets();   // (native override: the original is game::orig::unpack_match_movesets)
}

extern "C" void func_8011449C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = (gpr)(int64_t)(s32)native::chs_height_weight_page_leave();   // (native override: the original is game::orig::height_weight_page_leave)
}

extern "C" void func_801144E4(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::wr_free_match_memory();   // (native override: the original is game::orig::free_match_memory)
}

extern "C" void func_80114568(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::eng_height_to_model_scale(lift_arg<s32>(ctx->r4)));   // (native override: the original is game::orig::height_to_model_scale)
}

extern "C" void func_801145E4(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::gce_height_weight_page_run(lift_arg<P<void>>(ctx->r4));   // (native override: the original is game::orig::height_weight_page_run)
}

extern "C" void func_80114674(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::htm_draw_intro_scrolling_bands(lift_arg<P<P<void>>>(ctx->r4), lift_arg<P<void>>(ctx->r5));   // (native override: the original is game::orig::draw_intro_scrolling_bands)
}

extern "C" void func_80114798(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::cfg_draw_mode_header_panel(lift_arg<P<s32>>(ctx->r4));   // (native override: the original is game::orig::draw_mode_header_panel)
}

extern "C" void func_80114A8C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::htm_weapon_page_enter(lift_arg<P<void>>(ctx->r4));   // (native override: the original is game::orig::weapon_page_enter)
}

extern "C" void func_80114AB8(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::cfg_draw_intro_picture_flip(lift_arg<P<P<void>>>(ctx->r4), lift_arg<P<void>>(ctx->r5));   // (native override: the original is game::orig::draw_intro_picture_flip)
}

extern "C" void func_80114CC4(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::pmc_set_weight_class(lift_arg<P<void>>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<s32>(ctx->r6));   // (native override: the original is game::orig::set_weight_class)
}

extern "C" void func_80114D54(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::lkd_build_weapon_list_row(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<s32>(ctx->r6)));   // (native override: the original is game::orig::build_weapon_list_row)
}

extern "C" void func_80114DBC(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::gea_set_up_wrestler_slot(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<s32>(ctx->r6));   // (native override: the original is game::orig::set_up_wrestler_slot)
}

extern "C" void func_80114E50(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::caa_weapon_entry_at(lift_arg<u32>(ctx->r4), lift_arg<P<u8>>(ctx->r5), lift_arg<s32>(ctx->r6), lift_arg<P<s16>>(ctx->r7));   // (native override: the original is game::orig::weapon_entry_at)
}

extern "C" void func_80114FD0(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::caa_weapon_list_entry(lift_arg<s32>(ctx->r4), lift_arg<P<s8>>(ctx->r5), lift_arg<s32>(ctx->r6), lift_arg<P<s16>>(ctx->r7)));   // (native override: the original is game::orig::weapon_list_entry)
}

extern "C" void func_80115164(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::awa_weapon_page_leave(lift_arg<P<void>>(ctx->r4));   // (native override: the original is game::orig::weapon_page_leave)
}

extern "C" void func_801151E0(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::maf_weapon_page_run(lift_arg<P<void>>(ctx->r4));   // (native override: the original is game::orig::weapon_page_run)
}

extern "C" void func_801152E8(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::caa_draw_intro_stink_spiral(lift_arg<P<P<void>>>(ctx->r4), lift_arg<P<void>>(ctx->r5));   // (native override: the original is game::orig::draw_intro_stink_spiral)
}

extern "C" void func_80115338(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::maf_music_video_page_enter(lift_arg<P<void>>(ctx->r4));   // (native override: the original is game::orig::music_video_page_enter)
}

extern "C" void func_8011556C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::lkd_build_music_list_row(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<s32>(ctx->r6)));   // (native override: the original is game::orig::build_music_list_row)
}

extern "C" void func_80115598(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::maf_draw_intro_ppv_calendar(lift_arg<P<P<s32>>>(ctx->r4), lift_arg<P<void>>(ctx->r5));   // (native override: the original is game::orig::draw_intro_ppv_calendar)
}

extern "C" void func_80115668(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::lkd_build_video_list_row(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<s32>(ctx->r6)));   // (native override: the original is game::orig::build_video_list_row)
}

extern "C" void func_80115764(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::aud_music_video_page_leave();   // (native override: the original is game::orig::music_video_page_leave)
}

extern "C" void func_801157C4(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::gcf_music_video_page_run(lift_arg<P<void>>(ctx->r4));   // (native override: the original is game::orig::music_video_page_run)
}

extern "C" void func_801158A8(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::caa_draw_menu_text_id_at(lift_arg<P<P<void>>>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<s32>(ctx->r6), lift_arg<s32>(ctx->r7), lift_arg<s32>((u32)*P<u32>((u32)ctx->r29 + 16)), lift_arg<s32>((u32)*P<u32>((u32)ctx->r29 + 20))));   // (native override: the original is game::orig::draw_menu_text_id_at)
}

extern "C" void func_801159A8(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::qcs_split_option_number(lift_arg<P<s32>>(ctx->r4), lift_arg<P<s32>>(ctx->r5));   // (native override: the original is game::orig::split_option_number)
}

extern "C" void func_801159AC(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::cfg_draw_rock_catchphrase(lift_arg<P<P<s32>>>(ctx->r4), lift_arg<P<void>>(ctx->r5));   // (native override: the original is game::orig::draw_rock_catchphrase)
}

extern "C" void func_80115A38(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::glc2_part_edit_page_enter(lift_arg<P<void>>(ctx->r4));   // (native override: the original is game::orig::part_edit_page_enter)
}

extern "C" void func_80115B34(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::qcs_draw_picture_band(lift_arg<P<P<void>>>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<s32>(ctx->r6), lift_arg<s32>(ctx->r7));   // (native override: the original is game::orig::draw_picture_band)
}

extern "C" void func_80115C28(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::glc_draw_vs_card_match_title(lift_arg<P<s32>>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<s32>(ctx->r6));   // (native override: the original is game::orig::draw_vs_card_match_title)
}

extern "C" void func_80115E0C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::gam_draw_vs_card_names(lift_arg<P<s32>>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<s32>(ctx->r6));   // (native override: the original is game::orig::draw_vs_card_names)
}

extern "C" void func_80115E54(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::gam_place_wrestler_at_match_start(lift_arg<P<void>>(ctx->r4));   // (native override: the original is game::orig::place_wrestler_at_match_start)
}

extern "C" void func_801161E8(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::wrs_wrestler_is_weak(lift_arg<s32>(ctx->r4)));   // (native override: the original is game::orig::wrestler_is_weak)
}

extern "C" void func_80116328(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::otf_end_match_from_pause_menu();   // (native override: the original is game::orig::end_match_from_pause_menu)
}

extern "C" void func_80116378(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::wr_stop_pin_count(lift_arg<s32>(ctx->r4));   // (native override: the original is game::orig::stop_pin_count)
}

extern "C" void func_80116394(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::cfg_draw_intro_layer_effect(lift_arg<P<P<void>>>(ctx->r4), lift_arg<P<void>>(ctx->r5), lift_arg<s32>(ctx->r6));   // (native override: the original is game::orig::draw_intro_layer_effect)
}

extern "C" void func_801163C4(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::glc_run_pin_count();   // (native override: the original is game::orig::run_pin_count)
}

extern "C" void func_801166B0(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::agm_part_edit_page_leave();   // (native override: the original is game::orig::part_edit_page_leave)
}

extern "C" void func_801166BC(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::brc_load_results_box_texture(lift_arg<P<s32>>(ctx->r4));   // (native override: the original is game::orig::load_results_box_texture)
}

extern "C" void func_80116774(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::pmc_draw_results_box(lift_arg<P<P<void>>>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<s32>(ctx->r6));   // (native override: the original is game::orig::draw_results_box)
}

extern "C" void func_80116830(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::hfs_show_gender_change_question(lift_arg<s32>(ctx->r4));   // (native override: the original is game::orig::show_gender_change_question)
}

extern "C" void func_801168C4(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::eng_draw_result_word(lift_arg<P<s32>>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<s32>(ctx->r6), lift_arg<s32>(ctx->r7));   // (native override: the original is game::orig::draw_result_word)
}

extern "C" void func_80116950(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::hfs_result_words_for_code(lift_arg<P<void>>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<s32>(ctx->r6));   // (native override: the original is game::orig::result_words_for_code)
}

extern "C" void func_80116A18(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::cfg_draw_results_panel(lift_arg<P<P<void>>>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<s32>(ctx->r6), lift_arg<u32>(ctx->r7));   // (native override: the original is game::orig::draw_results_panel)
}

extern "C" void func_80116AC4(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::gam_tick_match_clock());   // (native override: the original is game::orig::tick_match_clock)
}

extern "C" void func_80116ADC(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::cfg_draw_intro_layer_wipe(lift_arg<P<P<void>>>(ctx->r4), lift_arg<P<void>>(ctx->r5));   // (native override: the original is game::orig::draw_intro_layer_wipe)
}

extern "C" void func_80116F40(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::gce_draw_intro_layer(lift_arg<P<P<void>>>(ctx->r4), lift_arg<P<void>>(ctx->r5));   // (native override: the original is game::orig::draw_intro_layer)
}

extern "C" void func_801171AC(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::chs_write_team_or_pair_name(lift_arg<s32>(ctx->r4), lift_arg<P<void>>(ctx->r5), lift_arg<s32>(ctx->r6), lift_arg<s32>(ctx->r7));   // (native override: the original is game::orig::write_team_or_pair_name)
}

extern "C" void func_80117230(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::tfs_team_name_text(lift_arg<P<void>>(ctx->r4)));   // (native override: the original is game::orig::team_name_text)
}

extern "C" void func_8011733C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::util_empty_8011733C();   // (native override: the original is game::orig::empty_8011733C)
}

extern "C" void func_80117344(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::ssd_draw_results_backdrop(lift_arg<P<P<void>>>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<s32>(ctx->r6));   // (native override: the original is game::orig::draw_results_backdrop)
}

extern "C" void func_8011750C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::qcs_draw_league_table_line(lift_arg<P<s32>>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<s32>(ctx->r6), lift_arg<s32>(ctx->r7));   // (native override: the original is game::orig::draw_league_table_line)
}

extern "C" void func_80117630(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::pmc_draw_blink_prompt(lift_arg<P<s32>>(ctx->r4));   // (native override: the original is game::orig::draw_blink_prompt)
}

extern "C" void func_801177C8(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::qcs_reset_picture_cache();   // (native override: the original is game::orig::reset_picture_cache)
}

extern "C" void func_80117830(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::chs_draw_intro_layers(lift_arg<P<s32>>(ctx->r4));   // (native override: the original is game::orig::draw_intro_layers)
}

extern "C" void func_801178A0(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::scene_reset_state();   // (native override: the original is game::orig::reset_scene_state)
}

extern "C" void func_80117A3C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::ssd_step_intro_man_motion(lift_arg<P<void>>(ctx->r4), lift_arg<P<void>>(ctx->r5));   // (native override: the original is game::orig::step_intro_man_motion)
}

extern "C" void func_80117CCC(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::htm_draw_vs_backdrop(lift_arg<P<P<void>>>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<s32>(ctx->r6), lift_arg<s32>(ctx->r7));   // (native override: the original is game::orig::draw_vs_backdrop)
}

extern "C" void func_80117D04(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::gta_update_intro_man_actor(lift_arg<s32>(ctx->r4), lift_arg<P<void>>(ctx->r5), lift_arg<P<void>>(ctx->r6), lift_arg<s32>(ctx->r7));   // (native override: the original is game::orig::update_intro_man_actor)
}

extern "C" void func_80117DA8(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::maf_update_intro_men();   // (native override: the original is game::orig::update_intro_men)
}

extern "C" void func_80117EB0(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::eng_award_fall(lift_arg<P<void>>(ctx->r4), lift_arg<s32>(ctx->r5));   // (native override: the original is game::orig::award_fall)
}

extern "C" void func_80117F14(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::wh_slot_fall_count(lift_arg<s32>(ctx->r4)));   // (native override: the original is game::orig::slot_fall_count)
}

extern "C" void func_80117F28(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::gla_update_match_wrestlers_step(lift_arg<s32>(ctx->r4));   // (native override: the original is game::orig::update_match_wrestlers_step)
}

extern "C" void func_80118064_ovl_c(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::ovl_unwritten_flag_80149FA8());   // (native override: the original is game::orig::unwritten_flag_80149FA8)
}

extern "C" void func_80118070(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::htm_draw_frame_picture(lift_arg<P<P<s32>>>(ctx->r4), lift_arg<P<void>>(ctx->r5));   // (native override: the original is game::orig::draw_frame_picture)
}

extern "C" void func_80118094(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::glc_set_intro_light(lift_arg<s32>(ctx->r4));   // (native override: the original is game::orig::set_intro_light)
}

extern "C" void func_801181EC(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::sls_update_intro_logo_card(lift_arg<s32>(ctx->r4), lift_arg<P<void>>(ctx->r5));   // (native override: the original is game::orig::update_intro_logo_card)
}

extern "C" void func_801182BC(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::aud_play_intro_sound(lift_arg<s32>(ctx->r4));   // (native override: the original is game::orig::play_intro_sound)
}

extern "C" void func_80118324(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::aud_tick_intro_sound(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<s32>(ctx->r6));   // (native override: the original is game::orig::tick_intro_sound)
}

extern "C" void func_80118368(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::htm_read_slot_controls(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r6));   // (native override: the original is game::orig::read_slot_controls)
}

extern "C" void func_80118390(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::gce_play_intro_script();   // (native override: the original is game::orig::play_intro_script)
}

extern "C" void func_80118424(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::core_draw_frame_kind(lift_arg<P<s32>>(ctx->r4), lift_arg<s32>(ctx->r5));   // (native override: the original is game::orig::draw_frame_kind)
}

extern "C" void func_8011846C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::awa_draw_mode_header(lift_arg<P<s32>>(ctx->r4), lift_arg<s32>(ctx->r5));   // (native override: the original is game::orig::draw_mode_header)
}

extern "C" void func_801189A8(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::cfg_draw_frame_panel_picture(lift_arg<P<s32>>(ctx->r4), lift_arg<s32>(ctx->r5));   // (native override: the original is game::orig::draw_frame_panel_picture)
}

extern "C" void func_80118D58(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::eng_set_intro_layer_frame(lift_arg<P<void>>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<s32>(ctx->r6), lift_arg<s32>(ctx->r7), lift_arg<s32>((u32)*P<u32>((u32)ctx->r29 + 16)));   // (native override: the original is game::orig::set_intro_layer_frame)
}

extern "C" void func_80118E4C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::glc_draw_page_tabs(lift_arg<P<s32>>(ctx->r4), lift_arg<s32>(ctx->r5));   // (native override: the original is game::orig::draw_page_tabs)
}

extern "C" void func_80118E54(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::qcs_place_intro_layer_rotated(lift_arg<P<void>>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<s32>(ctx->r6), lift_arg<s32>(ctx->r7), lift_arg<s32>((u32)*P<u32>((u32)ctx->r29 + 16)));   // (native override: the original is game::orig::place_intro_layer_rotated)
}

extern "C" void func_80118F74(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::glc_set_intro_layer_motion(lift_arg<P<void>>(ctx->r4), lift_arg<s32>(ctx->r5));   // (native override: the original is game::orig::set_intro_layer_motion)
}

extern "C" void func_80118F78(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::cfg_draw_tab_pictures(lift_arg<P<P<void>>>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<u32>(ctx->r6));   // (native override: the original is game::orig::draw_tab_pictures)
}

extern "C" void func_80119240(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::wh_slot0_result_tally_sum());   // (native override: the original is game::orig::slot0_result_tally_sum)
}

extern "C" void func_80119258(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::gta_men_left_to_enter_count(lift_arg<s32>(ctx->r4)));   // (native override: the original is game::orig::men_left_to_enter_count)
}

extern "C" void func_80119328(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::gwm_tally_match_result(lift_arg<P<s32>>(ctx->r4), lift_arg<P<s32>>(ctx->r5), lift_arg<s32>(ctx->r6));   // (native override: the original is game::orig::tally_match_result)
}

extern "C" void func_80119624(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = (gpr)(int64_t)(s32)native::menu_stables_name_page_leave();   // (native override: the original is game::orig::stables_name_page_leave)
}

extern "C" void func_80119C20(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::wr_empty_match_end_hook();   // (native override: the original is game::orig::empty_match_end_hook)
}

extern "C" void func_80119E00(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::gwm_wrestler_state_127_hold_from_grapple(lift_arg<s32>(ctx->r4));   // (native override: the original is game::orig::wrestler_state_127_hold_from_grapple)
}

extern "C" void func_80119F1C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::maf_draw_page_frame(lift_arg<P<P<void>>>(ctx->r4), lift_arg<u32>(ctx->r5), lift_arg<s32>(ctx->r6));   // (native override: the original is game::orig::draw_page_frame)
}

extern "C" void func_8011A050(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::mn_item_gallery_page_enter();   // (native override: the original is game::orig::item_gallery_page_enter)
}

extern "C" void func_8011A06C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::gwm_wrestler_state_128_held_struggling(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r6), lift_arg<s32>(ctx->r7));   // (native override: the original is game::orig::wrestler_state_128_held_struggling)
}

extern "C" void func_8011A078(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::gta_item_gallery_hide_frame(lift_arg<P<void>>(ctx->r4));   // (native override: the original is game::orig::item_gallery_hide_frame)
}

extern "C" void func_8011A1B0(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::htm_build_item_gallery(lift_arg<P<void>>(ctx->r4));   // (native override: the original is game::orig::build_item_gallery)
}

extern "C" void func_8011A2E4(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::maf_walk_with_held_man(lift_arg<P<void>>(ctx->r4), lift_arg<P<void>>(ctx->r5), lift_arg<s32>(ctx->r6), __builtin_bit_cast(f32, (u32)ctx->r7));   // (native override: the original is game::orig::walk_with_held_man)
}

extern "C" void func_8011A428(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::caa_step_intro_timeline();   // (native override: the original is game::orig::step_intro_timeline)
}

extern "C" void func_8011A580(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::glb_wrestler_state_11_whipper(lift_arg<P<void>>(ctx->r4));   // (native override: the original is game::orig::wrestler_state_11_whipper)
}

extern "C" void func_8011A704(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::gta_close_item_gallery();   // (native override: the original is game::orig::close_item_gallery)
}

extern "C" void func_8011A714(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::agm_init_intro_layers(lift_arg<s32>(ctx->r4)));   // (native override: the original is game::orig::init_intro_layers)
}

extern "C" void func_8011A81C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::htm_draw_menu_page_decoration(lift_arg<P<P<void>>>(ctx->r4), lift_arg<s32>(ctx->r5));   // (native override: the original is game::orig::draw_menu_page_decoration)
}

extern "C" void func_8011A878(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::chs_item_gallery_rebuild_frame();   // (native override: the original is game::orig::item_gallery_rebuild_frame)
}

extern "C" void func_8011A8A4(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::wrs_animate_intro_at(lift_arg<s32>(ctx->r4)));   // (native override: the original is game::orig::animate_intro_at)
}

extern "C" void func_8011A918(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::gta_note_next_intro_men(lift_arg<s32>(ctx->r4));   // (native override: the original is game::orig::note_next_intro_men)
}

extern "C" void func_8011A980(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::ssd_set_up_intro_men();   // (native override: the original is game::orig::set_up_intro_men)
}

extern "C" void func_8011A9C0(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::mn_item_gallery_page_leave();   // (native override: the original is game::orig::item_gallery_page_leave)
}

extern "C" void func_8011A9C8(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::gce_item_gallery_page_run(lift_arg<s32>(ctx->r4));   // (native override: the original is game::orig::item_gallery_page_run)
}

extern "C" void func_8011AB30(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::qcs_place_intro_set_object(lift_arg<s32>(ctx->r4));   // (native override: the original is game::orig::place_intro_set_object)
}

extern "C" void func_8011AB80(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::eng_integer_atan2_or_default(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<s32>(ctx->r6)));   // (native override: the original is game::orig::integer_atan2_or_default)
}

extern "C" void func_8011ABBC(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::math_turn_menu_angle_toward(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<s32>(ctx->r6)));   // (native override: the original is game::orig::turn_menu_angle_toward)
}

extern "C" void func_8011ABC8(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::wrs_start_stage_effect(lift_arg<s32>(ctx->r4));   // (native override: the original is game::orig::start_stage_effect)
}

extern "C" void func_8011ABF0(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::awa_set_intro_set(lift_arg<u32>(ctx->r4));   // (native override: the original is game::orig::set_intro_set)
}

extern "C" void func_8011AC08(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::mn_update_preview_actor_place(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5));   // (native override: the original is game::orig::update_preview_actor_place)
}

extern "C" void func_8011AC58(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::brc_move_point_toward(lift_arg<P<void>>(ctx->r4), lift_arg<P<void>>(ctx->r5), lift_arg<s32>(ctx->r6));   // (native override: the original is game::orig::move_point_toward)
}

extern "C" void func_8011AC94(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::cfg_wrestler_state_12_whipped(lift_arg<P<void>>(ctx->r4));   // (native override: the original is game::orig::wrestler_state_12_whipped)
}

extern "C" void func_8011ACBC(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::caa_start_intro_entry(lift_arg<s32>(ctx->r4));   // (native override: the original is game::orig::start_intro_entry)
}

extern "C" void func_8011AD70(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::agm_place_preview_actor_by_camera(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5));   // (native override: the original is game::orig::place_preview_actor_by_camera)
}

extern "C" void func_8011AF08(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::mn_set_preview_actor_angle(lift_arg<s32>(ctx->r4));   // (native override: the original is game::orig::set_preview_actor_angle)
}

extern "C" void func_8011AF2C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::gcf_spawn_page_streak(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<s32>(ctx->r6), lift_arg<s32>(ctx->r7));   // (native override: the original is game::orig::spawn_page_streak)
}

extern "C" void func_8011AF4C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::hfs_place_preview_actor_on_turn(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5));   // (native override: the original is game::orig::place_preview_actor_on_turn)
}

extern "C" void func_8011AFE8(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::ama_run_intro_frame(lift_arg<s32>(ctx->r4));   // (native override: the original is game::orig::run_intro_frame)
}

extern "C" void func_8011B168(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = (gpr)(int64_t)(s32)native::maf_pick_whip_direction(lift_arg<P<void>>(ctx->r4));   // (native override: the original is game::orig::pick_whip_direction)
}

extern "C" void func_8011B190(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::awa_reset_effect_texture_cache();   // (native override: the original is game::orig::reset_effect_texture_cache)
}

extern "C" void func_8011B190_ovl_c(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::ovl_step_move_preview_actor(lift_arg<s32>(ctx->r4));   // (native override: the original is game::orig::step_move_preview_actor)
}

extern "C" void func_8011B224(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::gea_init_effect_particle_objects(lift_arg<s32>(ctx->r4));   // (native override: the original is game::orig::init_effect_particle_objects)
}

extern "C" void func_8011B2CC(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::pmc_copy_superstar_list_name(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5)));   // (native override: the original is game::orig::copy_superstar_list_name)
}

extern "C" void func_8011B320(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::glc_try_whip_into_wall_or_corner(lift_arg<P<void>>(ctx->r4), lift_arg<u32>(ctx->r5)));   // (native override: the original is game::orig::try_whip_into_wall_or_corner)
}

extern "C" void func_8011B38C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::awa_format_height_text(lift_arg<u32>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<s32>(ctx->r6), lift_arg<s32>(ctx->r7)));   // (native override: the original is game::orig::format_height_text)
}

extern "C" void func_8011B40C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::tfs_set_spin_matrix(lift_arg<P<void>>(ctx->r4), lift_arg<s32>(ctx->r5));   // (native override: the original is game::orig::set_spin_matrix)
}

extern "C" void func_8011B46C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::tfs_format_weight_text(lift_arg<u32>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<s32>(ctx->r7)));   // (native override: the original is game::orig::format_weight_text)
}

extern "C" void func_8011B518(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::glc_music_entry_at(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<s32>(ctx->r6), lift_arg<P<s16>>(ctx->r7)));   // (native override: the original is game::orig::music_entry_at)
}

extern "C" void func_8011B524(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::wrs_line_up_whipped_man(lift_arg<P<void>>(ctx->r4));   // (native override: the original is game::orig::line_up_whipped_man)
}

extern "C" void func_8011B5E8(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::eng_reset_effect_particles();   // (native override: the original is game::orig::reset_effect_particles)
}

extern "C" void func_8011B62C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::core_prewarm_effect_particles();   // (native override: the original is game::orig::prewarm_effect_particles)
}

extern "C" void func_8011B63C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::glc_video_entry_at(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<s32>(ctx->r6), lift_arg<P<s16>>(ctx->r7)));   // (native override: the original is game::orig::video_entry_at)
}

extern "C" void func_8011B674(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::misc_restart_effect_particles();   // (native override: the original is game::orig::restart_effect_particles)
}

extern "C" void func_8011B6A8(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::tfs_start_effect_particle(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<s32>(ctx->r6), lift_arg<s32>(ctx->r7), lift_arg<s32>((u32)*P<u32>((u32)ctx->r29 + 16)), lift_arg<s32>((u32)*P<u32>((u32)ctx->r29 + 20)), lift_arg<s32>((u32)*P<u32>((u32)ctx->r29 + 24)), lift_arg<s32>((u32)*P<u32>((u32)ctx->r29 + 28))));   // (native override: the original is game::orig::start_effect_particle)
}

extern "C" void func_8011B738(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::sls_set_particle_colour(lift_arg<P<void>>(ctx->r4), lift_arg<P<void>>(ctx->r5));   // (native override: the original is game::orig::set_particle_colour)
}

extern "C" void func_8011B760(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::gea_music_entry_by_id(lift_arg<s32>(ctx->r4), lift_arg<P<u8>>(ctx->r5), lift_arg<s32>(ctx->r6), lift_arg<P<s16>>(ctx->r7)));   // (native override: the original is game::orig::music_entry_by_id)
}

extern "C" void func_8011B83C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::maf_step_effect_particles(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r6));   // (native override: the original is game::orig::step_effect_particles)
}

extern "C" void func_8011B87C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::gea_video_entry_by_id(lift_arg<s32>(ctx->r4), lift_arg<P<u8>>(ctx->r5), lift_arg<s32>(ctx->r6), lift_arg<P<s16>>(ctx->r7)));   // (native override: the original is game::orig::video_entry_by_id)
}

extern "C" void func_8011B934(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::htm_wrestler_state_14_16_slammed_into_prop(lift_arg<P<void>>(ctx->r4));   // (native override: the original is game::orig::wrestler_state_14_16_slammed_into_prop)
}

extern "C" void func_8011B998(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = (gpr)(int64_t)(s32)native::maf_part_option_info(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<P<u8>>(ctx->r6));   // (native override: the original is game::orig::part_option_info)
}

extern "C" void func_8011BAC4(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::gce_wrestler_state_17_19_grapple_walk_along_ropes(lift_arg<P<void>>(ctx->r4));   // (native override: the original is game::orig::wrestler_state_17_19_grapple_walk_along_ropes)
}

extern "C" void func_8011BB20(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<u32>(native::pmc_part_option_byte(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<s32>(ctx->r6)));   // (native override: the original is game::orig::part_option_byte)
}

extern "C" void func_8011BBD0(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<P<void>>(native::gwm_part_option_entry(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<s32>(ctx->r6), lift_arg<s32>(ctx->r7), lift_arg<P<void>>((u32)*P<u32>((u32)ctx->r29 + 16)), lift_arg<s32>((u32)*P<u32>((u32)ctx->r29 + 20)), lift_arg<P<s16>>((u32)*P<u32>((u32)ctx->r29 + 24))));   // (native override: the original is game::orig::part_option_entry)
}

extern "C" void func_8011BC40(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::cam_place_effects_facing();   // (native override: the original is game::orig::place_effects_facing_camera)
}

extern "C" void func_8011BD60(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::ui_write_grey_prim_colour(lift_arg<P<void>>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<s32>(ctx->r6));   // (native override: the original is game::orig::write_grey_prim_colour)
}

extern "C" void func_8011BD90(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::ui_write_prim_colour(lift_arg<P<void>>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<s32>(ctx->r6), lift_arg<s32>(ctx->r7), lift_arg<u8>((u32)*P<u32>((u32)ctx->r29 + 16)));   // (native override: the original is game::orig::write_prim_colour)
}

extern "C" void func_8011BDC4(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::qcs_fill_red_quad_vertices(lift_arg<P<void>>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<s32>(ctx->r6), lift_arg<s32>(ctx->r7), lift_arg<u16>((u32)*P<u32>((u32)ctx->r29 + 16)));   // (native override: the original is game::orig::fill_red_quad_vertices)
}

extern "C" void func_8011BDC8(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::mn_add_display_list_80131398(lift_arg<P<P<s32>>>(ctx->r4));   // (native override: the original is game::orig::add_display_list_80131398)
}

extern "C" void func_8011BDD8(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::gcf_wrestler_state_18_20_walked_along_ropes(lift_arg<P<void>>(ctx->r4));   // (native override: the original is game::orig::wrestler_state_18_20_walked_along_ropes)
}

extern "C" void func_8011BDF0(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::mn_add_display_list_80131360(lift_arg<P<P<s32>>>(ctx->r4));   // (native override: the original is game::orig::add_display_list_80131360)
}

extern "C" void func_8011BE18(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::wrs_touch_effect_texture_slot(lift_arg<s32>(ctx->r4));   // (native override: the original is game::orig::touch_effect_texture_slot)
}

extern "C" void func_8011BE40(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::misc_fill_white_vertex(lift_arg<P<void>>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<s32>(ctx->r6));   // (native override: the original is game::orig::fill_white_vertex)
}

extern "C" void func_8011BE64(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::qcs_fill_white_green_quad_vertices(lift_arg<P<void>>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<s32>(ctx->r6), lift_arg<s32>(ctx->r7), lift_arg<u16>((u32)*P<u32>((u32)ctx->r29 + 16)));   // (native override: the original is game::orig::fill_white_green_quad_vertices)
}

extern "C" void func_8011BE74(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::gam_find_part_option(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<P<void>>(ctx->r6));   // (native override: the original is game::orig::find_part_option)
}

extern "C" void func_8011BE78(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::awa_cached_effect_texture_file(lift_arg<s32>(ctx->r4)));   // (native override: the original is game::orig::cached_effect_texture_file)
}

extern "C" void func_8011BEE4(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::qcs_fill_white_quad_vertices(lift_arg<P<void>>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<s32>(ctx->r6), lift_arg<s32>(ctx->r7), lift_arg<s32>((u32)*P<u32>((u32)ctx->r29 + 16)), lift_arg<s32>((u32)*P<u32>((u32)ctx->r29 + 20)), lift_arg<s32>((u32)*P<u32>((u32)ctx->r29 + 24)));   // (native override: the original is game::orig::fill_white_quad_vertices)
}

extern "C" void func_8011BF34(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::misc_effect_texture_file(lift_arg<s32>(ctx->r4)));   // (native override: the original is game::orig::effect_texture_file)
}

extern "C" void func_8011BF68(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::gam_rope_walk_direction(lift_arg<P<void>>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<P<u16>>(ctx->r6)));   // (native override: the original is game::orig::rope_walk_direction)
}

extern "C" void func_8011BF68_ovl_b(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::ovl_effect_frame_texture(lift_arg<s32>(ctx->r4)));   // (native override: the original is game::orig::effect_frame_texture)
}

extern "C" void func_8011BF68_ovl_c(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::ovl_init_sprite_rect(lift_arg<P<void>>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<s32>(ctx->r6), lift_arg<s32>(ctx->r7), lift_arg<s32>((u32)*P<u32>((u32)ctx->r29 + 16)));   // (native override: the original is game::orig::init_sprite_rect)
}

extern "C" void func_8011BF8C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::awa_fill_quad_vertices(lift_arg<P<void>>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<s32>(ctx->r6), lift_arg<s32>(ctx->r7), lift_arg<u16>((u32)*P<u32>((u32)ctx->r29 + 16)), lift_arg<s32>((u32)*P<u32>((u32)ctx->r29 + 20)), lift_arg<s32>((u32)*P<u32>((u32)ctx->r29 + 24)), lift_arg<s32>((u32)*P<u32>((u32)ctx->r29 + 28)), lift_arg<s32>((u32)*P<u32>((u32)ctx->r29 + 32)));   // (native override: the original is game::orig::fill_quad_vertices)
}

extern "C" void func_8011BF94(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::cfg_fill_part_option_rows(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<s32>(ctx->r6), lift_arg<s32>(ctx->r7), lift_arg<P<void>>((u32)*P<u32>((u32)ctx->r29 + 16)));   // (native override: the original is game::orig::fill_part_option_rows)
}

extern "C" void func_8011C004(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::brc_fill_quad_vertices_from_spans(lift_arg<P<void>>(ctx->r4), lift_arg<P<void>>(ctx->r5), lift_arg<P<void>>(ctx->r6), lift_arg<s32>(ctx->r7), lift_arg<s32>((u32)*P<u32>((u32)ctx->r29 + 16)), lift_arg<s32>((u32)*P<u32>((u32)ctx->r29 + 20)), lift_arg<s32>((u32)*P<u32>((u32)ctx->r29 + 24)));   // (native override: the original is game::orig::fill_quad_vertices_from_spans)
}

extern "C" void func_8011C03C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::caa_load_effect_sprite_texture(lift_arg<s32>(ctx->r4), lift_arg<P<void>>(ctx->r5), lift_arg<s32>(ctx->r6)));   // (native override: the original is game::orig::load_effect_sprite_texture)
}

extern "C" void func_8011C084(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::brc_fill_quad_vertices_from_spans_copy(lift_arg<P<void>>(ctx->r4), lift_arg<P<void>>(ctx->r5), lift_arg<P<void>>(ctx->r6), lift_arg<s32>(ctx->r7), lift_arg<s32>((u32)*P<u32>((u32)ctx->r29 + 16)), lift_arg<s32>((u32)*P<u32>((u32)ctx->r29 + 20)), lift_arg<s32>((u32)*P<u32>((u32)ctx->r29 + 24)));   // (native override: the original is game::orig::fill_quad_vertices_from_spans_copy)
}

extern "C" void func_8011C104(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::misc_fill_grey_vertex(lift_arg<P<void>>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<s32>(ctx->r6), lift_arg<s32>(ctx->r7));   // (native override: the original is game::orig::fill_grey_vertex)
}

extern "C" void func_8011C128(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::qcs_fill_diagonal_grey_quad_vertices(lift_arg<P<void>>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<s32>(ctx->r6), lift_arg<s32>(ctx->r7), lift_arg<u16>((u32)*P<u32>((u32)ctx->r29 + 16)), lift_arg<u8>((u32)*P<u32>((u32)ctx->r29 + 20)), lift_arg<u8>((u32)*P<u32>((u32)ctx->r29 + 24)));   // (native override: the original is game::orig::fill_diagonal_grey_quad_vertices)
}

extern "C" void func_8011C1AC(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::misc_fill_rgb_vertex(lift_arg<P<void>>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<s32>(ctx->r6), lift_arg<s32>(ctx->r7), lift_arg<s32>((u32)*P<u32>((u32)ctx->r29 + 16)), lift_arg<s32>((u32)*P<u32>((u32)ctx->r29 + 20)));   // (native override: the original is game::orig::fill_rgb_vertex)
}

extern "C" void func_8011C1D8(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::misc_fill_grey_alpha_vertex(lift_arg<P<void>>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<s32>(ctx->r6), lift_arg<s32>(ctx->r7), lift_arg<s32>((u32)*P<u32>((u32)ctx->r29 + 16)));   // (native override: the original is game::orig::fill_grey_alpha_vertex)
}

extern "C" void func_8011C1FC(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::eng_fill_grey_vertex_pair(lift_arg<P<void>>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<s32>(ctx->r6), lift_arg<s32>(ctx->r7), lift_arg<s32>((u32)*P<u32>((u32)ctx->r29 + 16)), lift_arg<u8>((u32)*P<u32>((u32)ctx->r29 + 20)), lift_arg<u8>((u32)*P<u32>((u32)ctx->r29 + 24)));   // (native override: the original is game::orig::fill_grey_vertex_pair)
}

extern "C" void func_8011C244(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::qcs_fill_diagonal_shaded_quad_vertices(lift_arg<P<void>>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<s32>(ctx->r6), lift_arg<s32>(ctx->r7), lift_arg<u16>((u32)*P<u32>((u32)ctx->r29 + 16)), lift_arg<u8>((u32)*P<u32>((u32)ctx->r29 + 20)), lift_arg<u8>((u32)*P<u32>((u32)ctx->r29 + 24)), lift_arg<u8>((u32)*P<u32>((u32)ctx->r29 + 28)), lift_arg<u8>((u32)*P<u32>((u32)ctx->r29 + 32)));   // (native override: the original is game::orig::fill_diagonal_shaded_quad_vertices)
}

extern "C" void func_8011C274(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::awa_draw_effect_sprite_frame(lift_arg<P<P<void>>>(ctx->r4), lift_arg<u32>(ctx->r5), lift_arg<P<void>>(ctx->r6));   // (native override: the original is game::orig::draw_effect_sprite_frame)
}

extern "C" void func_8011C2CC(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::pmc_fill_grey_strip_vertices(lift_arg<P<void>>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<s32>(ctx->r6), lift_arg<s32>(ctx->r7), lift_arg<s32>((u32)*P<u32>((u32)ctx->r29 + 16)), lift_arg<u8>((u32)*P<u32>((u32)ctx->r29 + 20)), lift_arg<u8>((u32)*P<u32>((u32)ctx->r29 + 24)), lift_arg<u8>((u32)*P<u32>((u32)ctx->r29 + 28)), lift_arg<u8>((u32)*P<u32>((u32)ctx->r29 + 32)));   // (native override: the original is game::orig::fill_grey_strip_vertices)
}

extern "C" void func_8011C328(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::lkd_build_part_option_row(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<P<void>>(ctx->r6)));   // (native override: the original is game::orig::build_part_option_row)
}

extern "C" void func_8011C32C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::awa_draw_effect_sprite_80131930(lift_arg<P<P<void>>>(ctx->r4));   // (native override: the original is game::orig::draw_effect_sprite_80131930)
}

extern "C" void func_8011C39C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::misc_fill_grey_textured_vertex(lift_arg<P<void>>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<s32>(ctx->r6), lift_arg<s32>(ctx->r7), lift_arg<s32>((u32)*P<u32>((u32)ctx->r29 + 16)), lift_arg<u8>((u32)*P<u32>((u32)ctx->r29 + 20)));   // (native override: the original is game::orig::fill_grey_textured_vertex)
}

extern "C" void func_8011C3D8(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::agm_fill_white_black_quad_from_spans(lift_arg<P<void>>(ctx->r4), lift_arg<P<void>>(ctx->r5), lift_arg<P<void>>(ctx->r6), lift_arg<s32>(ctx->r7), lift_arg<s32>((u32)*P<u32>((u32)ctx->r29 + 16)), lift_arg<s32>((u32)*P<u32>((u32)ctx->r29 + 20)), lift_arg<s32>((u32)*P<u32>((u32)ctx->r29 + 24)));   // (native override: the original is game::orig::fill_white_black_quad_from_spans)
}

extern "C" void func_8011C3E4(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::glc_rope_walk_at_end(lift_arg<P<void>>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<s32>(ctx->r6)));   // (native override: the original is game::orig::rope_walk_at_end)
}

extern "C" void func_8011C3E4_ovl_b(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::ovl_draw_burst_sprite_frame(lift_arg<P<s32>>(ctx->r4), lift_arg<s32>(ctx->r5));   // (native override: the original is game::orig::draw_burst_sprite_frame)
}

extern "C" void func_8011C440(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::gce_draw_effect_burst(lift_arg<P<P<void>>>(ctx->r4), lift_arg<P<void>>(ctx->r5));   // (native override: the original is game::orig::draw_effect_burst)
}

extern "C" void func_8011C458(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::pmc_bone_screen_position(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<P<f32>>(ctx->r6), lift_arg<P<f32>>(ctx->r7));   // (native override: the original is game::orig::bone_screen_position)
}

extern "C" void func_8011C49C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::qcs_fill_coloured_quad_vertices(lift_arg<P<void>>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<s32>(ctx->r6), lift_arg<s32>(ctx->r7), lift_arg<u16>((u32)*P<u32>((u32)ctx->r29 + 16)), lift_arg<u8>((u32)*P<u32>((u32)ctx->r29 + 20)), lift_arg<u8>((u32)*P<u32>((u32)ctx->r29 + 24)), lift_arg<u8>((u32)*P<u32>((u32)ctx->r29 + 28)), lift_arg<u8>((u32)*P<u32>((u32)ctx->r29 + 32)));   // (native override: the original is game::orig::fill_coloured_quad_vertices)
}

extern "C" void func_8011C510(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::eng_blocked_ahead(lift_arg<s32>(ctx->r4), lift_arg<P<void>>(ctx->r5)));   // (native override: the original is game::orig::blocked_ahead)
}

extern "C" void func_8011C524(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::qcs_fill_top_tinted_quad_vertices(lift_arg<P<void>>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<s32>(ctx->r6), lift_arg<s32>(ctx->r7), lift_arg<u16>((u32)*P<u32>((u32)ctx->r29 + 16)), lift_arg<u8>((u32)*P<u32>((u32)ctx->r29 + 20)), lift_arg<u8>((u32)*P<u32>((u32)ctx->r29 + 24)), lift_arg<u8>((u32)*P<u32>((u32)ctx->r29 + 28)), lift_arg<u8>((u32)*P<u32>((u32)ctx->r29 + 32)));   // (native override: the original is game::orig::fill_top_tinted_quad_vertices)
}

extern "C" void func_8011C5AC(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::gce_pick_whip_target(lift_arg<s32>(ctx->r4)));   // (native override: the original is game::orig::pick_whip_target)
}

extern "C" void func_8011C5B0(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::mn_clear_screen_39_slots();   // (native override: the original is game::orig::clear_screen_39_slots)
}

extern "C" void func_8011C5D4(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::htm_draw_label_quad(lift_arg<P<P<s32>>>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<P<void>>(ctx->r6), lift_arg<P<void>>(ctx->r7), lift_arg<P<void>>((u32)*P<u32>((u32)ctx->r29 + 16)), lift_arg<s32>((u32)*P<u32>((u32)ctx->r29 + 20)), lift_arg<s32>((u32)*P<u32>((u32)ctx->r29 + 24))));   // (native override: the original is game::orig::draw_label_quad)
}

extern "C" void func_8011C638(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::gcf_set_preview_part_colours(lift_arg<P<void>>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<s32>(ctx->r6), lift_arg<s32>(ctx->r7), lift_arg<u8>((u32)*P<u32>((u32)ctx->r29 + 16))));   // (native override: the original is game::orig::set_preview_part_colours)
}

extern "C" void func_8011C858(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::gam_place_part_colour_markers(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<s32>(ctx->r6), lift_arg<s32>(ctx->r7)));   // (native override: the original is game::orig::place_part_colour_markers)
}

extern "C" void func_8011C8C0(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::eng_draw_row_wobbling_quad(lift_arg<P<s32>>(ctx->r4), lift_arg<P<void>>(ctx->r5), lift_arg<s32>(ctx->r6), lift_arg<s32>(ctx->r7));   // (native override: the original is game::orig::draw_row_wobbling_quad)
}

extern "C" void func_8011C948(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::pmc_draw_quad(lift_arg<P<P<s32>>>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<s32>(ctx->r6), lift_arg<s32>(ctx->r7), lift_arg<s32>((u32)*P<u32>((u32)ctx->r29 + 16)), lift_arg<s32>((u32)*P<u32>((u32)ctx->r29 + 20)), lift_arg<s32>((u32)*P<u32>((u32)ctx->r29 + 24)), lift_arg<s32>((u32)*P<u32>((u32)ctx->r29 + 28)), lift_arg<s32>((u32)*P<u32>((u32)ctx->r29 + 32)));   // (native override: the original is game::orig::draw_quad)
}

extern "C" void func_8011C9CC(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::gwm_wrestler_state_208_shove_through_door(lift_arg<P<void>>(ctx->r4));   // (native override: the original is game::orig::wrestler_state_208_shove_through_door)
}

extern "C" void func_8011CA60(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::tfs_draw_quad_from_spans(lift_arg<P<P<s32>>>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<s32>(ctx->r6), lift_arg<s32>(ctx->r7), lift_arg<s32>((u32)*P<u32>((u32)ctx->r29 + 16)), lift_arg<s32>((u32)*P<u32>((u32)ctx->r29 + 20)), lift_arg<s32>((u32)*P<u32>((u32)ctx->r29 + 24)));   // (native override: the original is game::orig::draw_quad_from_spans)
}

extern "C" void func_8011CB64(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::ssd_draw_coloured_quad(lift_arg<P<P<s32>>>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<s32>(ctx->r6), lift_arg<s32>(ctx->r7), lift_arg<s32>((u32)*P<u32>((u32)ctx->r29 + 16)), lift_arg<s32>((u32)*P<u32>((u32)ctx->r29 + 20)), lift_arg<s32>((u32)*P<u32>((u32)ctx->r29 + 24)), lift_arg<s32>((u32)*P<u32>((u32)ctx->r29 + 28)), lift_arg<s32>((u32)*P<u32>((u32)ctx->r29 + 32)), lift_arg<s32>((u32)*P<u32>((u32)ctx->r29 + 36)));   // (native override: the original is game::orig::draw_coloured_quad)
}

extern "C" void func_8011CB7C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::cfg_update_part_colour_bars(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<s32>(ctx->r6), lift_arg<s32>(ctx->r7), lift_arg<s32>((u32)*P<u32>((u32)ctx->r29 + 16)), lift_arg<s32>((u32)*P<u32>((u32)ctx->r29 + 20))));   // (native override: the original is game::orig::update_part_colour_bars)
}

extern "C" void func_8011CB80(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::caa_draw_effect_record_sprite(lift_arg<s32>(ctx->r4), lift_arg<P<void>>(ctx->r5), lift_arg<s32>(ctx->r6));   // (native override: the original is game::orig::draw_effect_record_sprite)
}

extern "C" void func_8011CC08(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::brc_wrestler_state_209_shoved_through_door(lift_arg<P<void>>(ctx->r4));   // (native override: the original is game::orig::wrestler_state_209_shoved_through_door)
}

extern "C" void func_8011CC80(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->f0.fl = native::wh_body_part_health(lift_arg<P<void>>(ctx->r4), lift_arg<s32>(ctx->r5));   // (native override: the original is game::orig::body_part_health)
}

extern "C" void func_8011CCAC(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::wh_add_to_body_part_health(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5), __builtin_bit_cast(f32, (u32)ctx->r6));   // (native override: the original is game::orig::add_to_body_part_health)
}

extern "C" void func_8011CCF0(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::wrs_tick_meter_bit_5_timer(lift_arg<P<void>>(ctx->r4), lift_arg<s32>(ctx->r5));   // (native override: the original is game::orig::tick_meter_bit_5_timer)
}

extern "C" void func_8011CD3C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::wh_effective_stamina(lift_arg<P<void>>(ctx->r4)));   // (native override: the original is game::orig::effective_stamina)
}

extern "C" void func_8011CD58(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::qcs_narrow_span_to_width(lift_arg<P<void>>(ctx->r4), lift_arg<P<void>>(ctx->r5), lift_arg<s32>(ctx->r6)));   // (native override: the original is game::orig::narrow_span_to_width)
}

extern "C" void func_8011CD60(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::glc_add_to_stamina(lift_arg<P<void>>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<s32>(ctx->r6));   // (native override: the original is game::orig::add_to_stamina)
}

extern "C" void func_8011CDE4(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::ssd_pick_effect_colour(lift_arg<P<void>>(ctx->r4));   // (native override: the original is game::orig::pick_effect_colour)
}

extern "C" void func_8011CDF8(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::gta_narrow_span_to_width_right(lift_arg<P<void>>(ctx->r4), lift_arg<P<void>>(ctx->r5), lift_arg<s32>(ctx->r6)));   // (native override: the original is game::orig::narrow_span_to_width_right)
}

extern "C" void func_8011CF14(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::qcs_tick_rest_recovery(lift_arg<P<void>>(ctx->r4), lift_arg<s32>(ctx->r5));   // (native override: the original is game::orig::tick_rest_recovery)
}

extern "C" void func_8011CF50(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::brc_draw_effect_record(lift_arg<P<P<void>>>(ctx->r4), lift_arg<P<void>>(ctx->r5));   // (native override: the original is game::orig::draw_effect_record)
}

extern "C" void func_8011CF9C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::crowd_move(lift_arg<P<void>>(ctx->r4), lift_arg<P<void>>(ctx->r5), lift_arg<P<void>>(ctx->r6));   // (native override: the original is game::orig::award_move_spirit)
}

extern "C" void func_8011CFD8(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::gam_preview_part_state(lift_arg<P<void>>(ctx->r4), lift_arg<s32>(ctx->r5)));   // (native override: the original is game::orig::preview_part_state)
}

extern "C" void func_8011D05C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::crowd_add_to_spirit(lift_arg<P<void>>(ctx->r4), lift_arg<s32>(ctx->r5));   // (native override: the original is game::orig::add_to_spirit)
}

extern "C" void func_8011D05C_ovl_b(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::ovl_add_effect_records_from_set(lift_arg<P<void>>(ctx->r4), lift_arg<P<P<u8>>>(ctx->r5), lift_arg<s32>(ctx->r6), lift_arg<s32>(ctx->r7)));   // (native override: the original is game::orig::add_effect_records_from_set)
}

extern "C" void func_8011D100(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::gea_update_spirit_meter(lift_arg<P<void>>(ctx->r4), lift_arg<u32>(ctx->r5)));   // (native override: the original is game::orig::update_spirit_meter)
}

extern "C" void func_8011D194(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::mn_set_part_edit_recheck_flag();   // (native override: the original is game::orig::set_part_edit_recheck_flag)
}

extern "C" void func_8011D1A4(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::hfs_glide_page_box_to(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<s32>(ctx->r6), lift_arg<s32>(ctx->r7));   // (native override: the original is game::orig::glide_page_box_to)
}

extern "C" void func_8011D328(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::wrs_hud_spirit_values(lift_arg<s32>(ctx->r4), lift_arg<P<u16>>(ctx->r5), lift_arg<P<u16>>(ctx->r6)));   // (native override: the original is game::orig::hud_spirit_values)
}

extern "C" void func_8011D36C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::menu_hide_page_for_preview(lift_arg<P<void>>(ctx->r4), lift_arg<P<s8>>(ctx->r5));   // (native override: the original is game::orig::hide_page_for_preview)
}

extern "C" void func_8011D3C0(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::wh_slot_special_lit(lift_arg<s32>(ctx->r4)));   // (native override: the original is game::orig::slot_special_lit)
}

extern "C" void func_8011D4CC(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::gta_restore_page_after_preview(lift_arg<P<void>>(ctx->r4), lift_arg<P<s8>>(ctx->r5));   // (native override: the original is game::orig::restore_page_after_preview)
}

extern "C" void func_8011D4F8(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::hfs_init_effect_record_objects();   // (native override: the original is game::orig::init_effect_record_objects)
}

extern "C" void func_8011D5C8(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::qcs_draw_styled_text_in_span(lift_arg<P<s32>>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<s32>(ctx->r6), lift_arg<s32>(ctx->r7), lift_arg<s32>((u32)*P<u32>((u32)ctx->r29 + 16)), lift_arg<s32>((u32)*P<u32>((u32)ctx->r29 + 20)), lift_arg<s32>((u32)*P<u32>((u32)ctx->r29 + 24)));   // (native override: the original is game::orig::draw_styled_text_in_span)
}

extern "C" void func_8011D5D0(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::agm_try_bring_in_run_in(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5)));   // (native override: the original is game::orig::try_bring_in_run_in)
}

extern "C" void func_8011D630(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::gla_run_editor_question(lift_arg<u32>(ctx->r4), lift_arg<s32>(ctx->r5)));   // (native override: the original is game::orig::run_editor_question)
}

extern "C" void func_8011D640(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::tfs_init_scene_effects();   // (native override: the original is game::orig::init_scene_effects)
}

extern "C" void func_8011D694(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::ama_draw_row_gradient_quad(lift_arg<P<P<s32>>>(ctx->r4), lift_arg<P<void>>(ctx->r5), lift_arg<P<void>>(ctx->r6), lift_arg<P<void>>(ctx->r7), lift_arg<s32>((u32)*P<u32>((u32)ctx->r29 + 16)), lift_arg<s32>((u32)*P<u32>((u32)ctx->r29 + 20)));   // (native override: the original is game::orig::draw_row_gradient_quad)
}

extern "C" void func_8011D728(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::mn_clear_effect_list();   // (native override: the original is game::orig::clear_effect_list)
}

extern "C" void func_8011D7EC(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::wh_clear_run_in_bit_f1_2(lift_arg<P<void>>(ctx->r4));   // (native override: the original is game::orig::clear_run_in_bit_f1_2)
}

extern "C" void func_8011D848(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::rrcam_walk_in(lift_arg<P<void>>(ctx->r4));   // (native override: the original is game::orig::wrestler_state_163_rumble_entrant_walk_in)
}

extern "C" void func_8011D894(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::cfg_load_tinted_menu_picture(lift_arg<P<P<void>>>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<s32>(ctx->r6), lift_arg<P<s32>>(ctx->r7), lift_arg<P<s32>>((u32)*P<u32>((u32)ctx->r29 + 16)), lift_arg<u8>((u32)*P<u32>((u32)ctx->r29 + 20)), lift_arg<u8>((u32)*P<u32>((u32)ctx->r29 + 24)), lift_arg<s32>((u32)*P<u32>((u32)ctx->r29 + 28))));   // (native override: the original is game::orig::load_tinted_menu_picture)
}

extern "C" void func_8011DAFC(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::agm_run_effect_records(lift_arg<s32>(ctx->r4));   // (native override: the original is game::orig::run_effect_records)
}

extern "C" void func_8011DC30(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::tfs_trigger_effect_group(lift_arg<s32>(ctx->r4));   // (native override: the original is game::orig::trigger_effect_group)
}

extern "C" void func_8011DCD8(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::caa_emit_effect_particles(lift_arg<s32>(ctx->r4));   // (native override: the original is game::orig::emit_effect_particles)
}

extern "C" void func_8011E028(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::ama_build_scene_effects_frame(lift_arg<s32>(ctx->r4));   // (native override: the original is game::orig::build_scene_effects_frame)
}

extern "C" void func_8011E128(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->f0.fl = native::ringstage_floor_height(lift_arg<s32>(ctx->r4));   // (native override: the original is game::orig::floor_height_under_wrestler)
}

extern "C" void func_8011E274(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::sls_ease_colour_channels(lift_arg<P<s32>>(ctx->r4), lift_arg<s32>(ctx->r5));   // (native override: the original is game::orig::ease_colour_channels)
}

extern "C" void func_8011E274_ovl_d(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::ovl_reload_roster_record_into_editor(lift_arg<P<void>>(ctx->r4), lift_arg<s32>(ctx->r5));   // (native override: the original is game::orig::reload_roster_record_into_editor)
}

extern "C" void func_8011E2F0(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::gce_wrestler_state_112_over_top_rope(lift_arg<P<void>>(ctx->r4));   // (native override: the original is game::orig::wrestler_state_112_over_top_rope)
}

extern "C" void func_8011E304(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::cam_ease_light_colour(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<s32>(ctx->r6), lift_arg<s32>(ctx->r7));   // (native override: the original is game::orig::ease_light_colour)
}

extern "C" void func_8011E33C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::cam_add_light_colour(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<s32>(ctx->r6));   // (native override: the original is game::orig::add_light_colour)
}

extern "C" void func_8011E3AC(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::cam_set_scene_light(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5));   // (native override: the original is game::orig::set_scene_light)
}

extern "C" void func_8011E404(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::hfs_set_effect_draw_flags(lift_arg<s32>(ctx->r4));   // (native override: the original is game::orig::set_effect_draw_flags)
}

extern "C" void func_8011E510(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::core_load_actor_looks(lift_arg<P<void>>(ctx->r4));   // (native override: the original is game::orig::load_actor_looks)
}

extern "C" void func_8011E558(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::eng_load_actor_looks_cleared(lift_arg<s32>(ctx->r4));   // (native override: the original is game::orig::load_actor_looks_cleared)
}

extern "C" void func_8011E5A4(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::misc_load_actor_looks_for_scene(lift_arg<s32>(ctx->r4));   // (native override: the original is game::orig::load_actor_looks_for_scene)
}

extern "C" void func_8011E5D8(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::gam_walk_scene_actor_to_target(lift_arg<s32>(ctx->r4));   // (native override: the original is game::orig::walk_scene_actor_to_target)
}

extern "C" void func_8011E624(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::hfs_draw_scroll_bar_row(lift_arg<P<P<void>>>(ctx->r4), lift_arg<P<void>>(ctx->r5));   // (native override: the original is game::orig::draw_scroll_bar_row)
}

extern "C" void func_8011E748_ovl_c(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::ovl_field_box_rect(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<P<void>>(ctx->r6));   // (native override: the original is game::orig::field_box_rect)
}

extern "C" void func_8011E804(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::mn_menu_box_rect(lift_arg<s32>(ctx->r4), lift_arg<P<void>>(ctx->r5));   // (native override: the original is game::orig::menu_box_rect)
}

extern "C" void func_8011E83C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::gea_draw_menu_frame(lift_arg<P<P<void>>>(ctx->r4), lift_arg<P<void>>(ctx->r5), lift_arg<s32>(ctx->r6));   // (native override: the original is game::orig::draw_menu_frame)
}

extern "C" void func_8011E888(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::gta_place_or_walk_scene_actor(lift_arg<s32>(ctx->r4));   // (native override: the original is game::orig::place_or_walk_scene_actor)
}

extern "C" void func_8011E8E0(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::mn_remember_select_superstar(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5));   // (native override: the original is game::orig::remember_select_superstar)
}

extern "C" void func_8011E900(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::mn_set_select_held_pick(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5));   // (native override: the original is game::orig::set_select_held_pick)
}

extern "C" void func_8011E914(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::mn_superstar_select_page_enter();   // (native override: the original is game::orig::superstar_select_page_enter)
}

extern "C" void func_8011E91C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::wrs_start_actor_animation(lift_arg<s32>(ctx->r4));   // (native override: the original is game::orig::start_actor_animation)
}

extern "C" void func_8011E93C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::chs_select_hide_frame(lift_arg<P<void>>(ctx->r4));   // (native override: the original is game::orig::select_hide_frame)
}

extern "C" void func_8011E988(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::gam_update_story_scene_actor(lift_arg<s32>(ctx->r4));   // (native override: the original is game::orig::update_story_scene_actor)
}

extern "C" void func_8011E9C0(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::gea_draw_framed_row(lift_arg<P<P<void>>>(ctx->r4), lift_arg<P<void>>(ctx->r5));   // (native override: the original is game::orig::draw_framed_row)
}

extern "C" void func_8011EA7C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::gce_build_superstar_select(lift_arg<P<void>>(ctx->r4));   // (native override: the original is game::orig::build_superstar_select)
}

extern "C" void func_8011EBB0(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::hfs_draw_framed_box(lift_arg<P<P<void>>>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<s32>(ctx->r6), lift_arg<s32>(ctx->r7), lift_arg<s32>((u32)*P<u32>((u32)ctx->r29 + 16)), lift_arg<s32>((u32)*P<u32>((u32)ctx->r29 + 20)));   // (native override: the original is game::orig::draw_framed_box)
}

extern "C" void func_8011ECC0(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::tfs_draw_frame_round_spans(lift_arg<P<P<void>>>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<P<void>>(ctx->r6), lift_arg<P<void>>(ctx->r7));   // (native override: the original is game::orig::draw_frame_round_spans)
}

extern "C" void func_8011ED80(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::htm_draw_row_number(lift_arg<P<P<void>>>(ctx->r4), lift_arg<P<void>>(ctx->r5));   // (native override: the original is game::orig::draw_row_number)
}

extern "C" void func_8011F22C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::hfs_close_superstar_select();   // (native override: the original is game::orig::close_superstar_select)
}

extern "C" void func_8011F2D0(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::ama_wrestler_state_126_walk_to_ring_to_climb(lift_arg<P<void>>(ctx->r4));   // (native override: the original is game::orig::wrestler_state_126_walk_to_ring_to_climb)
}

extern "C" void func_8011F304(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::hfs_draw_number_caption_row(lift_arg<P<s32>>(ctx->r4), lift_arg<P<void>>(ctx->r5));   // (native override: the original is game::orig::draw_number_caption_row)
}

extern "C" void func_8011F3A4(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::ama_wrestler_state_150_walk_to_ropes_to_leave(lift_arg<P<void>>(ctx->r4));   // (native override: the original is game::orig::wrestler_state_150_walk_to_ropes_to_leave)
}

extern "C" void func_8011F3BC(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::menu_select_rebuild_frame(lift_arg<P<void>>(ctx->r4));   // (native override: the original is game::orig::select_rebuild_frame)
}

extern "C" void func_8011F404(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::mn_superstar_select_page_leave();   // (native override: the original is game::orig::superstar_select_page_leave)
}

extern "C" void func_8011F470(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::gea_wrestler_state_164_tag_man_walk_out(lift_arg<P<void>>(ctx->r4));   // (native override: the original is game::orig::wrestler_state_164_tag_man_walk_out)
}

extern "C" void func_8011F590(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::gwm_wrestler_state_153_roll_away(lift_arg<P<void>>(ctx->r4));   // (native override: the original is game::orig::wrestler_state_153_roll_away)
}

extern "C" void func_8011F60C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::maf_draw_select_cursor_row(lift_arg<P<P<void>>>(ctx->r4), lift_arg<P<void>>(ctx->r5), lift_arg<s32>(ctx->r6));   // (native override: the original is game::orig::draw_select_cursor_row)
}

extern "C" void func_8011F8D8(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::cfg_wrestler_state_146_tag_man_back_to_apron(lift_arg<P<void>>(ctx->r4));   // (native override: the original is game::orig::wrestler_state_146_tag_man_back_to_apron)
}

extern "C" void func_8011FA20(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::qcs_draw_vs_card_title_row(lift_arg<P<P<void>>>(ctx->r4), lift_arg<P<void>>(ctx->r5));   // (native override: the original is game::orig::draw_vs_card_title_row)
}

extern "C" void func_8011FADC(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::mn_draw_row_kind_24(lift_arg<P<s32>>(ctx->r4));   // (native override: the original is game::orig::draw_row_kind_24)
}

extern "C" void func_8011FAF0(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::maf_draw_results_table_cell(lift_arg<P<s32>>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<s32>(ctx->r6), lift_arg<P<void>>(ctx->r7));   // (native override: the original is game::orig::draw_results_table_cell)
}

extern "C" void func_8011FD1C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::cfg_draw_results_table_row(lift_arg<P<P<void>>>(ctx->r4), lift_arg<P<void>>(ctx->r5));   // (native override: the original is game::orig::draw_results_table_row)
}

extern "C" void func_8011FD20(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = (gpr)(int64_t)(s32)native::qcs_walk_toward_angle(lift_arg<P<void>>(ctx->r4), lift_arg<s32>(ctx->r5));   // (native override: the original is game::orig::walk_toward_angle)
}

extern "C" void func_80120024(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = (gpr)(int64_t)(s32)native::gea_select_pick_and_edit(lift_arg<P<void>>(ctx->r4));   // (native override: the original is game::orig::select_pick_and_edit)
}

extern "C" void func_80120170(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::maf_select_pick_ally(lift_arg<P<void>>(ctx->r4)));   // (native override: the original is game::orig::select_pick_ally)
}

extern "C" void func_80120288(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = (gpr)(int64_t)(s32)native::htm_draw_results_heading_row(lift_arg<P<s32>>(ctx->r4), lift_arg<P<void>>(ctx->r5));   // (native override: the original is game::orig::draw_results_heading_row)
}

extern "C" void func_801202F4(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::phys_at_ropes_back_square(lift_arg<P<void>>(ctx->r4)));   // (native override: the original is game::orig::at_ropes_back_square)
}

extern "C" void func_80120398(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::wr_exempt_from_rule_400(lift_arg<P<void>>(ctx->r4)));   // (native override: the original is game::orig::exempt_from_rule_400)
}

extern "C" void func_801203C0(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = (gpr)(int64_t)(s32)native::gea_select_pick_new_superstar(lift_arg<s32>(ctx->r4));   // (native override: the original is game::orig::select_pick_new_superstar)
}

extern "C" void func_801203D0(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::gcf_may_enter_ring(lift_arg<P<void>>(ctx->r4)));   // (native override: the original is game::orig::may_enter_ring)
}

extern "C" void func_80120530(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::tfs_draw_row_kind_75(lift_arg<P<P<void>>>(ctx->r4), lift_arg<P<void>>(ctx->r5));   // (native override: the original is game::orig::draw_row_kind_75)
}

extern "C" void func_80120550(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::htm_select_pick_for_clone(lift_arg<P<void>>(ctx->r4)));   // (native override: the original is game::orig::select_pick_for_clone)
}

extern "C" void func_80120560(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::brc_compute_body_part_radii(lift_arg<P<void>>(ctx->r4));   // (native override: the original is game::orig::compute_body_part_radii)
}

extern "C" void func_8012060C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::hfs_draw_title_reign_line(lift_arg<P<s32>>(ctx->r4), lift_arg<P<void>>(ctx->r5), lift_arg<s32>(ctx->r6), lift_arg<P<void>>(ctx->r7), lift_arg<s32>((u32)*P<u32>((u32)ctx->r29 + 16)));   // (native override: the original is game::orig::draw_title_reign_line)
}

extern "C" void func_8012069C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::gla_find_strike_target(lift_arg<P<void>>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<s32>(ctx->r6)));   // (native override: the original is game::orig::find_strike_target)
}

extern "C" void func_8012073C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::gea_draw_title_history_entry(lift_arg<P<P<void>>>(ctx->r4), lift_arg<P<void>>(ctx->r5), lift_arg<P<void>>(ctx->r6), lift_arg<s32>(ctx->r7), lift_arg<s32>((u32)*P<u32>((u32)ctx->r29 + 16)), lift_arg<s32>((u32)*P<u32>((u32)ctx->r29 + 20)), lift_arg<s32>((u32)*P<u32>((u32)ctx->r29 + 24)));   // (native override: the original is game::orig::draw_title_history_entry)
}

extern "C" void func_80120918(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::chs_draw_row_kind_79(lift_arg<P<s32>>(ctx->r4), lift_arg<P<void>>(ctx->r5));   // (native override: the original is game::orig::draw_row_kind_79)
}

extern "C" void func_8012096C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::gea_draw_pictures_across_span(lift_arg<P<s32>>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<P<void>>(ctx->r6), lift_arg<s32>(ctx->r7));   // (native override: the original is game::orig::draw_pictures_across_span)
}

extern "C" void func_80120B48(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::eng_two_column_line_places(lift_arg<P<void>>(ctx->r4), lift_arg<P<void>>(ctx->r5), lift_arg<P<void>>(ctx->r6), lift_arg<s32>(ctx->r7), lift_arg<s32>((u32)*P<u32>((u32)ctx->r29 + 16)));   // (native override: the original is game::orig::two_column_line_places)
}

extern "C" void func_80120C00(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::hfs_draw_row_kind_7b(lift_arg<P<P<void>>>(ctx->r4), lift_arg<P<void>>(ctx->r5));   // (native override: the original is game::orig::draw_row_kind_7b)
}

extern "C" void func_80120D18(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::awa_draw_row_kind_83(lift_arg<P<P<void>>>(ctx->r4), lift_arg<P<void>>(ctx->r5));   // (native override: the original is game::orig::draw_row_kind_83)
}

extern "C" void func_80120D1C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::cfg_select_pick_change_stable(lift_arg<s32>(ctx->r4)));   // (native override: the original is game::orig::select_pick_change_stable)
}

extern "C" void func_80120D98(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::gce_build_action_target_list(lift_arg<P<void>>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<u32>(ctx->r6), lift_arg<s32>(ctx->r7));   // (native override: the original is game::orig::build_action_target_list)
}

extern "C" void func_80121080(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::menu_draw_row_kind_31(lift_arg<P<s32>>(ctx->r4), lift_arg<P<void>>(ctx->r5));   // (native override: the original is game::orig::draw_row_kind_31)
}

extern "C" void func_801210C4(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::gea_draw_row_kind_33(lift_arg<P<s32>>(ctx->r4), lift_arg<P<void>>(ctx->r5));   // (native override: the original is game::orig::draw_row_kind_33)
}

extern "C" void func_801211D4(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::gea_draw_row_kind_34(lift_arg<P<s32>>(ctx->r4), lift_arg<P<void>>(ctx->r5));   // (native override: the original is game::orig::draw_row_kind_34)
}

extern "C" void func_801211F8(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::hfs_knock_men_off_apron(lift_arg<P<void>>(ctx->r4), lift_arg<s32>(ctx->r5));   // (native override: the original is game::orig::knock_men_off_apron)
}

extern "C" void func_801212D8(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::gce_draw_keyboard_keys_row(lift_arg<P<P<s32>>>(ctx->r4), lift_arg<P<void>>(ctx->r5));   // (native override: the original is game::orig::draw_keyboard_keys_row)
}

extern "C" void func_80121330(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::glb_apply_strike_to_target(lift_arg<P<void>>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<s32>(ctx->r6));   // (native override: the original is game::orig::apply_strike_to_target)
}

extern "C" void func_80121A6C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::agm_fill_select_record(lift_arg<P<void>>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<s32>(ctx->r6), lift_arg<s32>(ctx->r7));   // (native override: the original is game::orig::fill_select_record)
}

extern "C" void func_80121B5C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::sls_find_select_box_of_id(lift_arg<s32>(ctx->r4), lift_arg<P<s32>>(ctx->r5), lift_arg<P<s32>>(ctx->r6), lift_arg<s32>(ctx->r7), lift_arg<P<void>>((u32)*P<u32>((u32)ctx->r29 + 16)));   // (native override: the original is game::orig::find_select_box_of_id)
}

extern "C" void func_80121BD0(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::sls_select_cursor_glide(lift_arg<s32>(ctx->r4));   // (native override: the original is game::orig::select_cursor_glide)
}

extern "C" void func_80121CE4(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::qcs_select_backdrop_widgets(lift_arg<s32>(ctx->r4));   // (native override: the original is game::orig::select_backdrop_widgets)
}

extern "C" void func_80121E68(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::maf_select_title_widgets(lift_arg<s32>(ctx->r4));   // (native override: the original is game::orig::select_title_widgets)
}

extern "C" void func_8012201C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::gce_resolve_strike_reversal(lift_arg<P<void>>(ctx->r4), lift_arg<P<void>>(ctx->r5)));   // (native override: the original is game::orig::resolve_strike_reversal)
}

extern "C" void func_80122410(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::cfg_draw_button_layout_row(lift_arg<P<P<void>>>(ctx->r4), lift_arg<P<void>>(ctx->r5));   // (native override: the original is game::orig::draw_button_layout_row)
}

extern "C" void func_80122480(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::wr_call_weapon_disqualification(lift_arg<P<void>>(ctx->r4), lift_arg<P<void>>(ctx->r5));   // (native override: the original is game::orig::call_weapon_disqualification)
}

extern "C" void func_8012253C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::awa_spirit_chance_roll(lift_arg<P<void>>(ctx->r4)));   // (native override: the original is game::orig::spirit_chance_roll)
}

extern "C" void func_801225CC(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::pmc_mark_attacker_side(lift_arg<P<void>>(ctx->r4), lift_arg<s32>(ctx->r5));   // (native override: the original is game::orig::mark_attacker_side)
}

extern "C" void func_8012265C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::gam_mark_dive_from_behind(lift_arg<P<void>>(ctx->r4), lift_arg<P<void>>(ctx->r5), lift_arg<s32>(ctx->r6));   // (native override: the original is game::orig::mark_dive_from_behind)
}

extern "C" void func_801227A4(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::gam_roll_move_aftermath(lift_arg<P<void>>(ctx->r4), lift_arg<P<void>>(ctx->r5), lift_arg<P<void>>(ctx->r6), lift_arg<s32>(ctx->r7)));   // (native override: the original is game::orig::roll_move_aftermath)
}

extern "C" void func_80122978(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::hfs_draw_label_text_picture(lift_arg<P<s32>>(ctx->r4), lift_arg<P<void>>(ctx->r6), lift_arg<s32>(ctx->r7), lift_arg<s32>((u32)*P<u32>((u32)ctx->r29 + 16)), lift_arg<s32>((u32)*P<u32>((u32)ctx->r29 + 20)));   // (native override: the original is game::orig::draw_label_text_picture)
}

extern "C" void func_80122AB0(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::eng_tick_e3_timer(lift_arg<P<void>>(ctx->r4), lift_arg<s32>(ctx->r5));   // (native override: the original is game::orig::tick_e3_timer)
}

extern "C" void func_80122ABC(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::qcs_draw_row_text_label(lift_arg<P<s32>>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<s32>(ctx->r6), lift_arg<s32>(ctx->r7), lift_arg<s32>((u32)*P<u32>((u32)ctx->r29 + 16)), lift_arg<s32>((u32)*P<u32>((u32)ctx->r29 + 20)));   // (native override: the original is game::orig::draw_row_text_label)
}

extern "C" void func_80122B18(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::core_push_out_of_walls_striking(lift_arg<P<void>>(ctx->r4));   // (native override: the original is game::orig::push_out_of_walls_striking)
}

extern "C" void func_80122B40(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::menu_draw_row_text_from_table(lift_arg<P<s32>>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<s32>(ctx->r6), lift_arg<s32>(ctx->r7), lift_arg<s32>((u32)*P<u32>((u32)ctx->r29 + 16)));   // (native override: the original is game::orig::draw_row_text_from_table)
}

extern "C" void func_80122B6C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::gcf_wrestler_state_26_running_corner_attack(lift_arg<P<void>>(ctx->r4));   // (native override: the original is game::orig::wrestler_state_26_running_corner_attack)
}

extern "C" void func_80122BA4(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = (gpr)(int64_t)(s32)native::gta_draw_row_text_by_label_table(lift_arg<P<s32>>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<s32>(ctx->r6), lift_arg<s32>(ctx->r7), lift_arg<s32>((u32)*P<u32>((u32)ctx->r29 + 16)));   // (native override: the original is game::orig::draw_row_text_by_label_table)
}

extern "C" void func_80122BF8(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<u32>(native::ssd_draw_wavy_button_label(lift_arg<P<P<s32>>>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<s32>(ctx->r6), lift_arg<s32>(ctx->r7)));   // (native override: the original is game::orig::draw_wavy_button_label)
}

extern "C" void func_80122D24(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::gce_wrestler_state_7_running_strike(lift_arg<P<void>>(ctx->r4));   // (native override: the original is game::orig::wrestler_state_7_running_strike)
}

extern "C" void func_80122D88(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::eng_draw_picture_in_quad(lift_arg<P<s32>>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<s32>(ctx->r6), lift_arg<s32>(ctx->r7));   // (native override: the original is game::orig::draw_picture_in_quad)
}

extern "C" void func_80122E08(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = (gpr)(int64_t)(s32)native::maf_draw_text_button_row(lift_arg<P<s32>>(ctx->r4), lift_arg<P<void>>(ctx->r5), lift_arg<s32>(ctx->r6));   // (native override: the original is game::orig::draw_text_button_row)
}

extern "C" void func_80122FBC(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::maf_draw_pulsing_row_frame(lift_arg<P<P<void>>>(ctx->r4), lift_arg<P<void>>(ctx->r5), lift_arg<P<void>>(ctx->r6));   // (native override: the original is game::orig::draw_pulsing_row_frame)
}

extern "C" void func_80123058(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::cfg_wrestler_state_31_32_33_apron_attack(lift_arg<P<void>>(ctx->r4), lift_arg<s32>(ctx->r6));   // (native override: the original is game::orig::wrestler_state_31_32_33_apron_attack)
}

extern "C" void func_80123074(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::gea_select_box_highlight(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<s32>(ctx->r6), lift_arg<s32>(ctx->r7));   // (native override: the original is game::orig::select_box_highlight)
}

extern "C" void func_80123288(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::gce_wrestler_state_34_striking(lift_arg<P<void>>(ctx->r4));   // (native override: the original is game::orig::wrestler_state_34_striking)
}

extern "C" void func_801232A4(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::caa_draw_screen_39_slot_row(lift_arg<P<s32>>(ctx->r4), lift_arg<P<void>>(ctx->r5), lift_arg<s32>(ctx->r6));   // (native override: the original is game::orig::draw_screen_39_slot_row)
}

extern "C" void func_80123318(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::htm_show_select_info(lift_arg<P<void>>(ctx->r4), lift_arg<u32>(ctx->r5));   // (native override: the original is game::orig::show_select_info)
}

extern "C" void func_801237A4(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::gcf_wrestler_state_35_strike_follow_up(lift_arg<P<void>>(ctx->r4));   // (native override: the original is game::orig::wrestler_state_35_strike_follow_up)
}

extern "C" void func_8012394C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::glc_wrestler_state_36_strike_running_man(lift_arg<P<void>>(ctx->r4));   // (native override: the original is game::orig::wrestler_state_36_strike_running_man)
}

extern "C" void func_80123A78(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::gam_wrestler_state_37_getting_up_from_knockdown(lift_arg<P<void>>(ctx->r4));   // (native override: the original is game::orig::wrestler_state_37_getting_up_from_knockdown)
}

extern "C" void func_80123BD4(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::gce_wrestler_state_40_97_98_strike_lying_man(lift_arg<P<void>>(ctx->r4));   // (native override: the original is game::orig::wrestler_state_40_97_98_strike_lying_man)
}

extern "C" void func_80123E40(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::pmc_select_picture_widgets(lift_arg<s32>(ctx->r4));   // (native override: the original is game::orig::select_picture_widgets)
}

extern "C" void func_80123FDC(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::gea_wrestler_state_38_39_weapon_strike(lift_arg<P<void>>(ctx->r4));   // (native override: the original is game::orig::wrestler_state_38_39_weapon_strike)
}

extern "C" void func_80124060(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::chs_load_superstar_into_editor(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<s32>(ctx->r6));   // (native override: the original is game::orig::load_superstar_into_editor)
}

extern "C" void func_801240AC(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::qcs_cursor_row_title_index());   // (native override: the original is game::orig::cursor_row_title_index)
}

extern "C" void func_801240D4(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::menu_load_editor_record_and_moves(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<s32>(ctx->r6));   // (native override: the original is game::orig::load_editor_record_and_moves)
}

extern "C" void func_801240F4(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::glc_wrestler_state_8_running_weapon_strike(lift_arg<P<void>>(ctx->r4));   // (native override: the original is game::orig::wrestler_state_8_running_weapon_strike)
}

extern "C" void func_8012412C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::htm_draw_option_row(lift_arg<P<P<void>>>(ctx->r4), lift_arg<P<void>>(ctx->r5), lift_arg<s32>(ctx->r6));   // (native override: the original is game::orig::draw_option_row)
}

extern "C" void func_80124148(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::ssd_list_stable_boxes(lift_arg<P<void>>(ctx->r4), lift_arg<P<u8>>(ctx->r5));   // (native override: the original is game::orig::list_stable_boxes)
}

extern "C" void func_801241E0(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::gwm_wrestler_state_41_42_stomp_downed_man(lift_arg<P<void>>(ctx->r4));   // (native override: the original is game::orig::wrestler_state_41_42_stomp_downed_man)
}

extern "C" void func_8012422C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::htm_reset_move_slots_from_moveset(lift_arg<P<void>>(ctx->r4));   // (native override: the original is game::orig::reset_move_slots_from_moveset)
}

extern "C" void func_801244B0(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::maf_abilities_to_move_slot_fields(lift_arg<P<void>>(ctx->r4));   // (native override: the original is game::orig::abilities_to_move_slot_fields)
}

extern "C" void func_801244C0(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::glc_wrestler_state_43_strike_man_in_corner(lift_arg<P<void>>(ctx->r4));   // (native override: the original is game::orig::wrestler_state_43_strike_man_in_corner)
}

extern "C" void func_801245F0(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::glc_wrestler_state_44_strike_man_seated_in_corner(lift_arg<P<void>>(ctx->r4));   // (native override: the original is game::orig::wrestler_state_44_strike_man_seated_in_corner)
}

extern "C" void func_8012460C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::maf_move_slots_from_record(lift_arg<P<void>>(ctx->r4));   // (native override: the original is game::orig::move_slots_from_record)
}

extern "C" void func_80124688(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::sh_empty_80124688();   // (native override: the original is game::orig::empty_80124688)
}

extern "C" void func_80124690(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::mn_draw_nothing_row();   // (native override: the original is game::orig::draw_nothing_row)
}

extern "C" void func_80124698(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::gea_draw_arena_row(lift_arg<P<P<void>>>(ctx->r4), lift_arg<P<void>>(ctx->r5), lift_arg<s32>(ctx->r6));   // (native override: the original is game::orig::draw_arena_row)
}

extern "C" void func_80124720(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::glc_wrestler_state_191_strike_down_at_man_outside(lift_arg<P<void>>(ctx->r4));   // (native override: the original is game::orig::wrestler_state_191_strike_down_at_man_outside)
}

extern "C" void func_801247B4(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::gcf_move_slot_fields_to_abilities(lift_arg<P<void>>(ctx->r4));   // (native override: the original is game::orig::move_slot_fields_to_abilities)
}

extern "C" void func_80124850(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::glc_wrestler_state_201_strike_man_on_cage_wall(lift_arg<P<void>>(ctx->r4));   // (native override: the original is game::orig::wrestler_state_201_strike_man_on_cage_wall)
}

extern "C" void func_80124914(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::wrs_wobble_plate_corners(lift_arg<s32>(ctx->r4), lift_arg<P<void>>(ctx->r5), lift_arg<P<void>>(ctx->r6));   // (native override: the original is game::orig::wobble_plate_corners)
}

extern "C" void func_80124974(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::gam_wrestler_state_204_strike_from_cage_wall(lift_arg<P<void>>(ctx->r4));   // (native override: the original is game::orig::wrestler_state_204_strike_from_cage_wall)
}

extern "C" void func_8012499C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::qcs_new_superstar_defaults(lift_arg<P<void>>(ctx->r4));   // (native override: the original is game::orig::new_superstar_defaults)
}

extern "C" void func_801249AC(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::htm_draw_entrant_name_plate(lift_arg<P<P<void>>>(ctx->r4), lift_arg<P<void>>(ctx->r5), lift_arg<P<void>>(ctx->r6), lift_arg<s32>(ctx->r7), lift_arg<s32>((u32)*P<u32>((u32)ctx->r29 + 16)), lift_arg<s32>((u32)*P<u32>((u32)ctx->r29 + 24)), lift_arg<s32>((u32)*P<u32>((u32)ctx->r29 + 28)), lift_arg<s32>((u32)*P<u32>((u32)ctx->r29 + 32)));   // (native override: the original is game::orig::draw_entrant_name_plate)
}

extern "C" void func_80124AA4(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::cfg_costume_copy_page_enter(lift_arg<P<void>>(ctx->r4));   // (native override: the original is game::orig::costume_copy_page_enter)
}

extern "C" void func_80124AE4(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::glb_wrestler_state_45_hit_reaction(lift_arg<P<void>>(ctx->r4));   // (native override: the original is game::orig::wrestler_state_45_hit_reaction)
}

extern "C" void func_80124E50(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::gam_draw_entrant_menu_row(lift_arg<P<P<void>>>(ctx->r4), lift_arg<P<void>>(ctx->r5));   // (native override: the original is game::orig::draw_entrant_menu_row)
}

extern "C" void func_801250C4(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::pmc_hit_reaction_file(lift_arg<P<void>>(ctx->r4), lift_arg<s32>(ctx->r5)));   // (native override: the original is game::orig::hit_reaction_file)
}

extern "C" void func_801250D0(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::ama_draw_league_result_cells(lift_arg<P<P<void>>>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<s32>(ctx->r6), lift_arg<s32>(ctx->r7), lift_arg<s32>((u32)*P<u32>((u32)ctx->r29 + 16)));   // (native override: the original is game::orig::draw_league_result_cells)
}

extern "C" void func_80125190(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::gwm_wrestler_state_129_grapple_reversed_attacker(lift_arg<P<void>>(ctx->r4));   // (native override: the original is game::orig::wrestler_state_129_grapple_reversed_attacker)
}

extern "C" void func_80125270(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = (gpr)(int64_t)(s32)native::awa_costume_copy_page_leave();   // (native override: the original is game::orig::costume_copy_page_leave)
}

extern "C" void func_801252B0(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::gce_draw_league_table_row(lift_arg<P<P<void>>>(ctx->r4), lift_arg<P<void>>(ctx->r5));   // (native override: the original is game::orig::draw_league_table_row)
}

extern "C" void func_80125314(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::gce_costume_copy_page_run(lift_arg<P<void>>(ctx->r4));   // (native override: the original is game::orig::costume_copy_page_run)
}

extern "C" void func_801254C4(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::gwm_wrestler_state_130_grapple_reverser(lift_arg<P<void>>(ctx->r4));   // (native override: the original is game::orig::wrestler_state_130_grapple_reverser)
}

extern "C" void func_80125748(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::caa_steer_reversed_grapple_pair(lift_arg<P<void>>(ctx->r4), lift_arg<P<void>>(ctx->r5), lift_arg<s32>(ctx->r6));   // (native override: the original is game::orig::steer_reversed_grapple_pair)
}

extern "C" void func_80125864(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::cfg_draw_row_kind_14(lift_arg<P<P<void>>>(ctx->r4), lift_arg<P<void>>(ctx->r5));   // (native override: the original is game::orig::draw_row_kind_14)
}

extern "C" void func_80125900(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::gce_wrestler_state_80_front_grapple_attempt(lift_arg<P<void>>(ctx->r4));   // (native override: the original is game::orig::wrestler_state_80_front_grapple_attempt)
}

extern "C" void func_80125B90(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::htm_moves_subcategory_page_enter(lift_arg<P<void>>(ctx->r4));   // (native override: the original is game::orig::moves_subcategory_page_enter)
}

extern "C" void func_80125D44(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::caa_start_grab_animation(lift_arg<P<void>>(ctx->r4));   // (native override: the original is game::orig::start_grab_animation)
}

extern "C" void func_80125DF4(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::maf_draw_order_row_marker(lift_arg<P<P<void>>>(ctx->r4), lift_arg<P<void>>(ctx->r5));   // (native override: the original is game::orig::draw_order_row_marker)
}

extern "C" void func_80125F5C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::qcs_grab_blocked_by_wall(lift_arg<P<void>>(ctx->r4)));   // (native override: the original is game::orig::grab_blocked_by_wall)
}

extern "C" void func_801260A4(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = (gpr)(int64_t)(s32)native::htm_try_double_team_catch_runner(lift_arg<P<void>>(ctx->r4));   // (native override: the original is game::orig::try_double_team_catch_runner)
}

extern "C" void func_801260FC(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = (gpr)(int64_t)(s32)native::awa_moves_subcategory_page_leave();   // (native override: the original is game::orig::moves_subcategory_page_leave)
}

extern "C" void func_80126178(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::htm_moves_subcategory_page_run(lift_arg<s32>(ctx->r4));   // (native override: the original is game::orig::moves_subcategory_page_run)
}

extern "C" void func_801262C4(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::agm_draw_grey_strip(lift_arg<P<P<s32>>>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<s32>(ctx->r6), lift_arg<s32>(ctx->r7), lift_arg<s32>((u32)*P<u32>((u32)ctx->r29 + 16)));   // (native override: the original is game::orig::draw_grey_strip)
}

extern "C" void func_80126384(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::glc2_find_grab_target(lift_arg<P<void>>(ctx->r4)));   // (native override: the original is game::orig::find_grab_target)
}

extern "C" void func_80126400(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::htm_move_slots_page_enter(lift_arg<s32>(ctx->r4));   // (native override: the original is game::orig::move_slots_page_enter)
}

extern "C" void func_80126418(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::brc_draw_bracket_match_entrant(lift_arg<P<s32>>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<P<void>>(ctx->r6), lift_arg<P<void>>(ctx->r7), lift_arg<P<void>>((u32)*P<u32>((u32)ctx->r29 + 16)), lift_arg<s32>((u32)*P<u32>((u32)ctx->r29 + 20)));   // (native override: the original is game::orig::draw_bracket_match_entrant)
}

extern "C" void func_801264E8(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::tfs_draw_bracket_final_plates(lift_arg<P<s32>>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<s32>(ctx->r6), lift_arg<s32>(ctx->r7));   // (native override: the original is game::orig::draw_bracket_final_plates)
}

extern "C" void func_80126624(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::caa_draw_bracket_row(lift_arg<P<P<s32>>>(ctx->r4), lift_arg<P<void>>(ctx->r5));   // (native override: the original is game::orig::draw_bracket_row)
}

extern "C" void func_80126864(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = (gpr)(int64_t)(s32)native::wrs_move_slots_page_leave();   // (native override: the original is game::orig::move_slots_page_leave)
}

extern "C" void func_801268F0(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::gce_move_slots_page_run(lift_arg<s32>(ctx->r4));   // (native override: the original is game::orig::move_slots_page_run)
}

extern "C" void func_80126904(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::cfg_draw_two_sides_row(lift_arg<P<P<s32>>>(ctx->r4), lift_arg<P<void>>(ctx->r5));   // (native override: the original is game::orig::draw_two_sides_row)
}

extern "C" void func_801269DC(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::gla_pick_grab_outcome(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5)));   // (native override: the original is game::orig::pick_grab_outcome)
}

extern "C" void func_80126D88(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::maf_show_favorite_mark(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<s32>(ctx->r6));   // (native override: the original is game::orig::show_favorite_mark)
}

extern "C" void func_80126EEC(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::gam_start_grapple_by_place(lift_arg<s32>(ctx->r4), lift_arg<P<void>>(ctx->r5));   // (native override: the original is game::orig::start_grapple_by_place)
}

extern "C" void func_80126FFC(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = (gpr)(int64_t)(s32)native::qcs_subcategory_first_slot(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<s32>(ctx->r6));   // (native override: the original is game::orig::subcategory_first_slot)
}

extern "C" void func_80127048(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::sls_find_move_slot(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<s32>(ctx->r6)));   // (native override: the original is game::orig::find_move_slot)
}

extern "C" void func_801270BC(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::ama_move_slot_files(lift_arg<P<s16>>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<s32>(ctx->r6), lift_arg<s32>(ctx->r7));   // (native override: the original is game::orig::move_slot_files)
}

extern "C" void func_80127108(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::ui_two_digit_number_string(lift_arg<s32>(ctx->r4)));   // (native override: the original is game::orig::two_digit_number_string)
}

extern "C" void func_80127120(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::glc_card_info_text(lift_arg<s32>(ctx->r4)));   // (native override: the original is game::orig::card_info_text)
}

extern "C" void func_8012712C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::qcs_try_join_double_team(lift_arg<P<void>>(ctx->r4), lift_arg<P<void>>(ctx->r5)));   // (native override: the original is game::orig::try_join_double_team)
}

extern "C" void func_801271D4(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::ssd_move_slot_files_at(lift_arg<P<s16>>(ctx->r4), lift_arg<s32>(ctx->r5));   // (native override: the original is game::orig::move_slot_files_at)
}

extern "C" void func_80127214(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::agm_start_double_team_move(lift_arg<P<void>>(ctx->r4), lift_arg<P<void>>(ctx->r5), lift_arg<s32>(ctx->r6), lift_arg<s32>(ctx->r7));   // (native override: the original is game::orig::start_double_team_move)
}

extern "C" void func_80127274(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::ssd_draw_field_box_text(lift_arg<P<s32>>(ctx->r4), lift_arg<P<void>>(ctx->r5), lift_arg<P<void>>(ctx->r6), lift_arg<s32>(ctx->r7), lift_arg<s32>((u32)*P<u32>((u32)ctx->r29 + 16)), lift_arg<s32>((u32)*P<u32>((u32)ctx->r29 + 20)), lift_arg<s32>((u32)*P<u32>((u32)ctx->r29 + 24)), lift_arg<s32>((u32)*P<u32>((u32)ctx->r29 + 28)), lift_arg<s32>((u32)*P<u32>((u32)ctx->r29 + 32)));   // (native override: the original is game::orig::draw_field_box_text)
}

extern "C" void func_801272A4(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::glc_move_list_entry(lift_arg<P<void>>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<P<s16>>(ctx->r6));   // (native override: the original is game::orig::move_list_entry)
}

extern "C" void func_80127390(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::cfg_wrestler_state_81_grapple_attacker(lift_arg<s32>(ctx->r4));   // (native override: the original is game::orig::wrestler_state_81_grapple_attacker)
}

extern "C" void func_80127428(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::menu_choice_list_slot_of_value(lift_arg<s32>(ctx->r4)));   // (native override: the original is game::orig::choice_list_slot_of_value)
}

extern "C" void func_8012743C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::htm_show_move_info(lift_arg<P<u8>>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<u32>(ctx->r6));   // (native override: the original is game::orig::show_move_info)
}

extern "C" void func_80127478(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::htm_draw_field_choice_cell(lift_arg<P<s32>>(ctx->r4), lift_arg<P<void>>(ctx->r5), lift_arg<s32>(ctx->r6), lift_arg<s32>(ctx->r7), lift_arg<s32>((u32)*P<u32>((u32)ctx->r29 + 16)), lift_arg<s32>((u32)*P<u32>((u32)ctx->r29 + 20)), lift_arg<s32>((u32)*P<u32>((u32)ctx->r29 + 24)), lift_arg<s32>((u32)*P<u32>((u32)ctx->r29 + 28)));   // (native override: the original is game::orig::draw_field_choice_cell)
}

extern "C" void func_801277E0(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::maf_show_move_rating(lift_arg<P<u8>>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<s32>(ctx->r7));   // (native override: the original is game::orig::show_move_rating)
}

extern "C" void func_80127880(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<u32>(native::ui_profile_choice_text_id(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5)));   // (native override: the original is game::orig::profile_choice_text_id)
}

extern "C" void func_801278B0(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<u32>(native::ui_listed_choice_text_id(lift_arg<s32>(ctx->r5)));   // (native override: the original is game::orig::listed_choice_text_id)
}

extern "C" void func_801278C4(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::gla_wrestler_state_82_grappled_man(lift_arg<P<void>>(ctx->r4));   // (native override: the original is game::orig::wrestler_state_82_grappled_man)
}

extern "C" void func_801278DC(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::gcf_draw_profile_field_row(lift_arg<P<s32>>(ctx->r4), lift_arg<P<void>>(ctx->r5), lift_arg<s32>(ctx->r6), lift_arg<s32>(ctx->r7), lift_arg<s32>((u32)*P<u32>((u32)ctx->r29 + 16)), lift_arg<s32>((u32)*P<u32>((u32)ctx->r29 + 20)));   // (native override: the original is game::orig::draw_profile_field_row)
}

extern "C" void func_80127AD0(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::awa_fade_move_info(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5));   // (native override: the original is game::orig::fade_move_info)
}

extern "C" void func_80127BD0(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::htm_move_choice_page_enter(lift_arg<P<void>>(ctx->r4));   // (native override: the original is game::orig::move_choice_page_enter)
}

extern "C" void func_80127DCC(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::caa_start_grapple_tie_up_attacker(lift_arg<P<void>>(ctx->r4), lift_arg<P<void>>(ctx->r5));   // (native override: the original is game::orig::start_grapple_tie_up_attacker)
}

extern "C" void func_80127DCC_ovl_c(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::ovl_draw_profile_row(lift_arg<P<P<s32>>>(ctx->r4), lift_arg<P<void>>(ctx->r5));   // (native override: the original is game::orig::draw_profile_row)
}

extern "C" void func_80127FD4(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::wrs_move_choice_page_leave();   // (native override: the original is game::orig::move_choice_page_leave)
}

extern "C" void func_80128014(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::gea_start_grapple_tie_up_man(lift_arg<P<void>>(ctx->r4), lift_arg<P<void>>(ctx->r5));   // (native override: the original is game::orig::start_grapple_tie_up_man)
}

extern "C" void func_80128074(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::gcf_move_choice_page_run(lift_arg<s32>(ctx->r4));   // (native override: the original is game::orig::move_choice_page_run)
}

extern "C" void func_801281FC(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::qcs_step_grapple_tie_up_attacker(lift_arg<P<void>>(ctx->r4)));   // (native override: the original is game::orig::step_grapple_tie_up_attacker)
}

extern "C" void func_80128274(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::lkd_build_move_choice_row(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5)));   // (native override: the original is game::orig::build_move_choice_row)
}

extern "C" void func_801282BC(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::wrs_step_grapple_tie_up_man(lift_arg<P<void>>(ctx->r4), lift_arg<P<void>>(ctx->r5)));   // (native override: the original is game::orig::step_grapple_tie_up_man)
}

extern "C" void func_80128328(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::wh_grapple_tie_up_steps(lift_arg<P<void>>(ctx->r4), lift_arg<P<void>>(ctx->r5)));   // (native override: the original is game::orig::grapple_tie_up_steps)
}

extern "C" void func_8012835C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::gwm_steer_grapple_pair_by_stick(lift_arg<P<void>>(ctx->r4), lift_arg<P<void>>(ctx->r5));   // (native override: the original is game::orig::steer_grapple_pair_by_stick)
}

extern "C" void func_80128384(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::maf_draw_row_kind_88(lift_arg<P<P<s32>>>(ctx->r4), lift_arg<P<void>>(ctx->r5));   // (native override: the original is game::orig::draw_row_kind_88)
}

extern "C" void func_8012845C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::awa_find_move_in_files(lift_arg<s32>(ctx->r4), lift_arg<P<s16>>(ctx->r5), lift_arg<P<s32>>(ctx->r6), lift_arg<P<s32>>(ctx->r7)));   // (native override: the original is game::orig::find_move_in_files)
}

extern "C" void func_801284EC(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::lkd_build_move_choice_list(lift_arg<P<s16>>(ctx->r4), lift_arg<s32>(ctx->r5)));   // (native override: the original is game::orig::build_move_choice_list)
}

extern "C" void func_8012865C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::wh_move_choice_at(lift_arg<s32>(ctx->r4)));   // (native override: the original is game::orig::move_choice_at)
}

extern "C" void func_801286A4(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::wrs_move_choice_row(lift_arg<s32>(ctx->r4)));   // (native override: the original is game::orig::move_choice_row)
}

extern "C" void func_801286E0(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::wrs_move_files_total(lift_arg<P<s16>>(ctx->r4)));   // (native override: the original is game::orig::move_files_total)
}

extern "C" void func_8012872C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::awa_draw_letter_number_label(lift_arg<P<s32>>(ctx->r4), lift_arg<P<void>>(ctx->r5), lift_arg<P<void>>(ctx->r6), lift_arg<s32>(ctx->r7));   // (native override: the original is game::orig::draw_letter_number_label)
}

extern "C" void func_80128750(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<u32>(native::wh_move_file_count(lift_arg<s32>(ctx->r4)));   // (native override: the original is game::orig::move_file_count)
}

extern "C" void func_80128770(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = (gpr)(int64_t)(s32)native::gea_count_down_grapple_tie_up(lift_arg<P<void>>(ctx->r4));   // (native override: the original is game::orig::count_down_grapple_tie_up)
}

extern "C" void func_8012878C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::gld_stage_move_preview(lift_arg<s32>(ctx->r4), lift_arg<u32>(ctx->r5), lift_arg<P<void>>(ctx->r6));   // (native override: the original is game::orig::stage_move_preview)
}

extern "C" void func_80128800(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::awa_draw_list_string_picture(lift_arg<P<s32>>(ctx->r4), lift_arg<P<void>>(ctx->r5), lift_arg<s32>(ctx->r6), lift_arg<s32>(ctx->r7));   // (native override: the original is game::orig::draw_list_string_picture)
}

extern "C" void func_8012888C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::glb_pick_front_grapple_action(lift_arg<P<void>>(ctx->r4)));   // (native override: the original is game::orig::pick_front_grapple_action)
}

extern "C" void func_801288B4(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = (gpr)(int64_t)(s32)native::tfs_find_list_entry(lift_arg<P<void>>(ctx->r4), lift_arg<s32>(ctx->r5));   // (native override: the original is game::orig::find_list_entry)
}

extern "C" void func_801288F8(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::hfs_draw_list_highlight_bar(lift_arg<P<s32>>(ctx->r4), lift_arg<P<void>>(ctx->r5));   // (native override: the original is game::orig::draw_list_highlight_bar)
}

extern "C" void func_80128A3C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::gea_draw_text_list_row(lift_arg<P<P<void>>>(ctx->r4), lift_arg<P<void>>(ctx->r5), lift_arg<s32>(ctx->r6));   // (native override: the original is game::orig::draw_text_list_row)
}

extern "C" void func_80128D2C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::maf_draw_text_list_box_row(lift_arg<P<P<void>>>(ctx->r4), lift_arg<P<void>>(ctx->r5), lift_arg<s32>(ctx->r6));   // (native override: the original is game::orig::draw_text_list_box_row)
}

extern "C" void func_80128F5C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::sls_grapple_move_starts_now(lift_arg<P<void>>(ctx->r4), lift_arg<P<void>>(ctx->r5), lift_arg<s32>(ctx->r6)));   // (native override: the original is game::orig::grapple_move_starts_now)
}

extern "C" void func_8012906C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::wrs_roll_grapple_struggle(lift_arg<P<void>>(ctx->r4), lift_arg<P<void>>(ctx->r5), lift_arg<s32>(ctx->r6));   // (native override: the original is game::orig::roll_grapple_struggle)
}

extern "C" void func_80129128(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::gla_wrestler_state_89_move_turnaround_attacker(lift_arg<P<void>>(ctx->r4));   // (native override: the original is game::orig::wrestler_state_89_move_turnaround_attacker)
}

extern "C" void func_80129144(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::caa_draw_move_row_cell_text(lift_arg<P<P<void>>>(ctx->r4), lift_arg<P<s16>>(ctx->r5), lift_arg<s32>(ctx->r6), lift_arg<s32>(ctx->r7), lift_arg<s32>((u32)*P<u32>((u32)ctx->r29 + 16)), lift_arg<s32>((u32)*P<u32>((u32)ctx->r29 + 20)), lift_arg<s32>((u32)*P<u32>((u32)ctx->r29 + 24)));   // (native override: the original is game::orig::draw_move_row_cell_text)
}

extern "C" void func_80129320(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::wrs_draw_move_category_cell(lift_arg<P<s32>>(ctx->r4), lift_arg<P<void>>(ctx->r5), lift_arg<s32>(ctx->r6), lift_arg<s32>(ctx->r7), lift_arg<s32>((u32)*P<u32>((u32)ctx->r29 + 16)), lift_arg<s32>((u32)*P<u32>((u32)ctx->r29 + 20)));   // (native override: the original is game::orig::draw_move_category_cell)
}

extern "C" void func_801293BC(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::ui_move_icon_string(lift_arg<P<void>>(ctx->r4)));   // (native override: the original is game::orig::move_icon_string)
}

extern "C" void func_801293F4(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::sls_move_damage_grade(lift_arg<s32>(ctx->r4)));   // (native override: the original is game::orig::move_damage_grade)
}

extern "C" void func_80129438(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::cfg_draw_move_slot_details(lift_arg<P<s32>>(ctx->r4), lift_arg<P<void>>(ctx->r5), lift_arg<s32>(ctx->r6), lift_arg<s32>(ctx->r7), lift_arg<s32>((u32)*P<u32>((u32)ctx->r29 + 16)), lift_arg<s32>((u32)*P<u32>((u32)ctx->r29 + 20)));   // (native override: the original is game::orig::draw_move_slot_details)
}

extern "C" void func_80129750(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::hfs_draw_move_choice_details(lift_arg<P<s32>>(ctx->r4), lift_arg<P<void>>(ctx->r5), lift_arg<s32>(ctx->r6), lift_arg<s32>(ctx->r7), lift_arg<s32>((u32)*P<u32>((u32)ctx->r29 + 16)));   // (native override: the original is game::orig::draw_move_choice_details)
}

extern "C" void func_801297E0(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::gce_wrestler_state_90_move_turnaround_man(lift_arg<P<void>>(ctx->r4));   // (native override: the original is game::orig::wrestler_state_90_move_turnaround_man)
}

extern "C" void func_8012990C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::gam_draw_move_row_bar(lift_arg<P<P<void>>>(ctx->r4), lift_arg<P<void>>(ctx->r5), lift_arg<s32>(ctx->r6), lift_arg<s32>(ctx->r7), lift_arg<s32>((u32)*P<u32>((u32)ctx->r29 + 16)));   // (native override: the original is game::orig::draw_move_row_bar)
}

extern "C" void func_80129B10(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::htm_aim_move_carry(lift_arg<P<void>>(ctx->r4), lift_arg<P<void>>(ctx->r5)));   // (native override: the original is game::orig::aim_move_carry)
}

extern "C" void func_80129B2C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::caa_draw_move_list_scroll_bar(lift_arg<P<s32>>(ctx->r4), lift_arg<P<void>>(ctx->r5), lift_arg<s32>(ctx->r6));   // (native override: the original is game::orig::draw_move_list_scroll_bar)
}

extern "C" void func_80129C90(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::ssd_set_move_row_colour(lift_arg<P<P<void>>>(ctx->r4), lift_arg<P<void>>(ctx->r5), lift_arg<s32>(ctx->r6)));   // (native override: the original is game::orig::set_move_row_colour)
}

extern "C" void func_80129E08(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::gce_draw_moves_page_row(lift_arg<P<s32>>(ctx->r4), lift_arg<P<void>>(ctx->r5), lift_arg<s32>(ctx->r6));   // (native override: the original is game::orig::draw_moves_page_row)
}

extern "C" void func_80129E30(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::qcs_walk_pair_with_move(lift_arg<P<void>>(ctx->r4), lift_arg<s32>(ctx->r5));   // (native override: the original is game::orig::walk_pair_with_move)
}

extern "C" void func_80129F04(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::gam_wrestler_state_160_running_grapple_attacker(lift_arg<P<void>>(ctx->r4));   // (native override: the original is game::orig::wrestler_state_160_running_grapple_attacker)
}

extern "C" void func_8012A034(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::glc_wrestler_state_161_running_grappled_man(lift_arg<P<void>>(ctx->r4));   // (native override: the original is game::orig::wrestler_state_161_running_grappled_man)
}

extern "C" void func_8012A114(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::gea_start_double_team_join(lift_arg<P<void>>(ctx->r4), lift_arg<s32>(ctx->r5));   // (native override: the original is game::orig::start_double_team_join)
}

extern "C" void func_8012A308(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::brc_step_double_team_join(lift_arg<P<void>>(ctx->r4)));   // (native override: the original is game::orig::step_double_team_join)
}

extern "C" void func_8012A400(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = (gpr)(int64_t)(s32)native::maf_attach_to_ladder(lift_arg<P<void>>(ctx->r4));   // (native override: the original is game::orig::attach_to_ladder)
}

extern "C" void func_8012A4E4(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::agm_draw_label_and_value_texts(lift_arg<P<s32>>(ctx->r4), lift_arg<P<void>>(ctx->r5), lift_arg<s32>(ctx->r6), lift_arg<s32>(ctx->r7), lift_arg<s32>((u32)*P<u32>((u32)ctx->r29 + 16)), lift_arg<s32>((u32)*P<u32>((u32)ctx->r29 + 20)), lift_arg<s32>((u32)*P<u32>((u32)ctx->r29 + 24)));   // (native override: the original is game::orig::draw_label_and_value_texts)
}

extern "C" void func_8012A648(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::htm_wrestler_state_174_177_on_ladder(lift_arg<P<void>>(ctx->r4));   // (native override: the original is game::orig::wrestler_state_174_177_on_ladder)
}

extern "C" void func_8012A648_ovl_c(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::ovl_draw_parameter_group_row(lift_arg<P<s32>>(ctx->r4), lift_arg<P<void>>(ctx->r5));   // (native override: the original is game::orig::draw_parameter_group_row)
}

extern "C" void func_8012A888(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::gwm_wrestler_state_170_mount_ladder(lift_arg<P<void>>(ctx->r4));   // (native override: the original is game::orig::wrestler_state_170_mount_ladder)
}

extern "C" void func_8012A964(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::brc_draw_wobbling_text_picture(lift_arg<P<P<void>>>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<s32>(ctx->r6), lift_arg<s32>(ctx->r7), lift_arg<s32>((u32)*P<u32>((u32)ctx->r29 + 16)));   // (native override: the original is game::orig::draw_wobbling_text_picture)
}

extern "C" void func_8012AA4C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::eng_player_setup_box_spans(lift_arg<P<void>>(ctx->r4), lift_arg<P<void>>(ctx->r5), lift_arg<P<void>>(ctx->r6), lift_arg<s32>(ctx->r7));   // (native override: the original is game::orig::player_setup_box_spans)
}

extern "C" void func_8012AAF8(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::cfg_draw_player_setup_row(lift_arg<P<P<void>>>(ctx->r4), lift_arg<P<void>>(ctx->r5));   // (native override: the original is game::orig::draw_player_setup_row)
}

extern "C" void func_8012ABD4(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::hfs_wrestler_state_171_step_off_ladder(lift_arg<P<void>>(ctx->r4));   // (native override: the original is game::orig::wrestler_state_171_step_off_ladder)
}

extern "C" void func_8012AC9C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::wr_state_172_climb_ladder_rung(lift_arg<P<void>>(ctx->r4));   // (native override: the original is game::orig::wrestler_state_172_climb_ladder_rung)
}

extern "C" void func_8012ACFC(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::wr_state_173_descend_ladder_rung(lift_arg<P<void>>(ctx->r4));   // (native override: the original is game::orig::wrestler_state_173_descend_ladder_rung)
}

extern "C" void func_8012AD00(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::menu_place_preview_actor(lift_arg<P<void>>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<s32>(ctx->r6), __builtin_bit_cast(f32, (u32)*P<u32>((u32)ctx->r29 + 16)), __builtin_bit_cast(f32, (u32)*P<u32>((u32)ctx->r29 + 20)), __builtin_bit_cast(f32, (u32)*P<u32>((u32)ctx->r29 + 24)), lift_arg<s32>((u32)*P<u32>((u32)ctx->r29 + 28)), lift_arg<u16>((u32)*P<u32>((u32)ctx->r29 + 32)));   // (native override: the original is game::orig::place_preview_actor)
}

extern "C" void func_8012AD5C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::tfs_wrestler_state_175_climb_to_ladder_top(lift_arg<P<void>>(ctx->r4));   // (native override: the original is game::orig::wrestler_state_175_climb_to_ladder_top)
}

extern "C" void func_8012ADBC(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::gld_update_preview_scene(lift_arg<P<void>>(ctx->r4));   // (native override: the original is game::orig::update_preview_scene)
}

extern "C" void func_8012ADCC(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::tfs_wrestler_state_176_leave_ladder_top(lift_arg<P<void>>(ctx->r4));   // (native override: the original is game::orig::wrestler_state_176_leave_ladder_top)
}

extern "C" void func_8012AE3C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::caa_wrestler_state_178_hit_on_ladder(lift_arg<P<void>>(ctx->r4));   // (native override: the original is game::orig::wrestler_state_178_hit_on_ladder)
}

extern "C" void func_8012AF68(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::maf_wrestler_state_179_181_falling_off_ladder(lift_arg<P<void>>(ctx->r4), lift_arg<s32>(ctx->r7));   // (native override: the original is game::orig::wrestler_state_179_181_falling_off_ladder)
}

extern "C" void func_8012AFB0(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::htm_draw_team_size_row(lift_arg<P<P<void>>>(ctx->r4), lift_arg<P<void>>(ctx->r5));   // (native override: the original is game::orig::draw_team_size_row)
}

extern "C" void func_8012B17C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::tfs_wrestler_state_180_grab_man_on_ladder(lift_arg<P<void>>(ctx->r4));   // (native override: the original is game::orig::wrestler_state_180_grab_man_on_ladder)
}

extern "C" void func_8012B1EC(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::caa_wrestler_state_182_jump_from_ladder(lift_arg<P<void>>(ctx->r4));   // (native override: the original is game::orig::wrestler_state_182_jump_from_ladder)
}

extern "C" void func_8012B3D8(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::ama_wrestler_state_183_strike_from_ladder_top(lift_arg<P<void>>(ctx->r4));   // (native override: the original is game::orig::wrestler_state_183_strike_from_ladder_top)
}

extern "C" void func_8012B4B0(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::caa_wrestler_state_185_strike_on_ladder(lift_arg<P<void>>(ctx->r4));   // (native override: the original is game::orig::wrestler_state_185_strike_on_ladder)
}

extern "C" void func_8012B4F0(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::maf_draw_row_kind_68(lift_arg<P<P<void>>>(ctx->r4), lift_arg<P<void>>(ctx->r5));   // (native override: the original is game::orig::draw_row_kind_68)
}

extern "C" void func_8012B5DC(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::wr_state_186_reverses_ladder_top_strike(lift_arg<P<void>>(ctx->r4));   // (native override: the original is game::orig::wrestler_state_186_reverses_ladder_top_strike)
}

extern "C" void func_8012B638(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::wr_state_187_ladder_top_strike_reversed(lift_arg<P<void>>(ctx->r4));   // (native override: the original is game::orig::wrestler_state_187_ladder_top_strike_reversed)
}

extern "C" void func_8012B680(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::cfg_wrestler_state_184_dive_from_ladder_top(lift_arg<P<void>>(ctx->r4));   // (native override: the original is game::orig::wrestler_state_184_dive_from_ladder_top)
}

extern "C" void func_8012B86C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::gam_wrestler_state_188_falling_with_ladder(lift_arg<P<void>>(ctx->r4));   // (native override: the original is game::orig::wrestler_state_188_falling_with_ladder)
}

extern "C" void func_8012B894(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::hfs_draw_card_match_winner(lift_arg<P<s32>>(ctx->r4), lift_arg<P<void>>(ctx->r5), lift_arg<P<void>>(ctx->r6));   // (native override: the original is game::orig::draw_card_match_winner)
}

extern "C" void func_8012B9E8(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::gea_draw_card_match_names(lift_arg<P<s32>>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<P<void>>(ctx->r6));   // (native override: the original is game::orig::draw_card_match_names)
}

extern "C" void func_8012BA50(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::gce_wrestler_state_189_grab_prize_atop_ladder(lift_arg<P<void>>(ctx->r4));   // (native override: the original is game::orig::wrestler_state_189_grab_prize_atop_ladder)
}

extern "C" void func_8012BE50(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::agm_ring_corner_near(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5)));   // (native override: the original is game::orig::ring_corner_near)
}

extern "C" void func_8012BF50(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = (gpr)(int64_t)(s32)native::pmc_probe_contact_moved_by(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<s32>(ctx->r6));   // (native override: the original is game::orig::probe_contact_moved_by)
}

extern "C" void func_8012C00C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::wh_find_touching_wrestler(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5)));   // (native override: the original is game::orig::find_touching_wrestler)
}

extern "C" void func_8012C044(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::wh_find_touching_wrestler_except(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<s32>(ctx->r6)));   // (native override: the original is game::orig::find_touching_wrestler_except)
}

extern "C" void func_8012C070(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::sh_keep_apart_from_others_masked(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<s32>(ctx->r6)));   // (native override: the original is game::orig::keep_apart_from_others_masked)
}

extern "C" void func_8012C0A0(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::sh_keep_apart_from_others(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5)));   // (native override: the original is game::orig::keep_apart_from_others)
}

extern "C" void func_8012C0D8(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::phys_keep_apart_during_move(lift_arg<P<void>>(ctx->r4));   // (native override: the original is game::orig::keep_apart_during_move)
}

extern "C" void func_8012C164(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::brc_keep_apart_by_state(lift_arg<P<void>>(ctx->r4));   // (native override: the original is game::orig::keep_apart_by_state)
}

extern "C" void func_8012C244(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::gea_keep_apart_for_phase(lift_arg<P<void>>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<s32>(ctx->r6), lift_arg<s32>(ctx->r7));   // (native override: the original is game::orig::keep_apart_for_phase)
}

extern "C" void func_8012C420(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::eng_touch_and_push_man_until_frame(lift_arg<P<void>>(ctx->r4), lift_arg<P<void>>(ctx->r5), lift_arg<s32>(ctx->r6), lift_arg<s32>(ctx->r7));   // (native override: the original is game::orig::touch_and_push_man_until_frame)
}

extern "C" void func_8012C474(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::gce_touch_and_push_worker(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5), __builtin_bit_cast(f32, (u32)ctx->r6), lift_arg<s32>(ctx->r7), lift_arg<s32>((u32)*P<u32>((u32)ctx->r29 + 16)), lift_arg<s32>((u32)*P<u32>((u32)ctx->r29 + 20))));   // (native override: the original is game::orig::touch_and_push_worker)
}

extern "C" void func_8012C6BC(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::tfs_preview_animation_done(lift_arg<P<void>>(ctx->r4), lift_arg<s32>(ctx->r5)));   // (native override: the original is game::orig::preview_animation_done)
}

extern "C" void func_8012C794(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::cfg_step_preview_animation(lift_arg<P<void>>(ctx->r4), lift_arg<s32>(ctx->r5));   // (native override: the original is game::orig::step_preview_animation)
}

extern "C" void func_8012C85C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::htm_draw_card_match_entry(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<s32>(ctx->r6));   // (native override: the original is game::orig::draw_card_match_entry)
}

extern "C" void func_8012C884(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::phys_wall_hit_at_offset(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<s32>(ctx->r6)));   // (native override: the original is game::orig::wall_hit_at_offset)
}

extern "C" void func_8012C928(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::eng_push_out_of_walls(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<s32>(ctx->r6), lift_arg<s32>(ctx->r7)));   // (native override: the original is game::orig::push_out_of_walls)
}

extern "C" void func_8012C974(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::core_push_out_of_walls_carrying(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<s32>(ctx->r6), lift_arg<s32>(ctx->r7), lift_arg<s32>((u32)*P<u32>((u32)ctx->r29 + 16))));   // (native override: the original is game::orig::push_out_of_walls_carrying)
}

extern "C" void func_8012C9B0(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::misc_push_out_of_walls_carrying_until_frame(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<s32>(ctx->r6), lift_arg<s32>(ctx->r7), lift_arg<u16>((u32)*P<u32>((u32)ctx->r29 + 16)), lift_arg<s32>((u32)*P<u32>((u32)ctx->r29 + 20))));   // (native override: the original is game::orig::push_out_of_walls_carrying_until_frame)
}

extern "C" void func_8012C9F4(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::misc_push_out_of_walls_with_point(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<s32>(ctx->r6), lift_arg<s32>(ctx->r7), lift_arg<s32>((u32)*P<u32>((u32)ctx->r29 + 16)), lift_arg<s32>((u32)*P<u32>((u32)ctx->r29 + 20))));   // (native override: the original is game::orig::push_out_of_walls_with_point)
}

extern "C" void func_8012CA34(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::misc_push_out_of_walls_with_points(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<s32>(ctx->r6), lift_arg<s32>(ctx->r7), lift_arg<s32>((u32)*P<u32>((u32)ctx->r29 + 16))));   // (native override: the original is game::orig::push_out_of_walls_with_points)
}

extern "C" void func_8012CA7C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::ama_push_out_of_walls_with_partners(lift_arg<P<void>>(ctx->r4), lift_arg<P<void>>(ctx->r5), lift_arg<P<void>>(ctx->r6), lift_arg<s32>(ctx->r7)));   // (native override: the original is game::orig::push_out_of_walls_with_partners)
}

extern "C" void func_8012CC20(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::glc_preview_move_reaction(lift_arg<P<void>>(ctx->r4), lift_arg<s32>(ctx->r5)));   // (native override: the original is game::orig::preview_move_reaction)
}

extern "C" void func_8012CD2C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::agm_draw_place_row(lift_arg<P<P<void>>>(ctx->r4), lift_arg<P<void>>(ctx->r5));   // (native override: the original is game::orig::draw_place_row)
}

extern "C" void func_8012CE3C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::mn_start_preview_idle(lift_arg<P<void>>(ctx->r4), lift_arg<s32>(ctx->r5));   // (native override: the original is game::orig::start_preview_idle)
}

extern "C" void func_8012CE80(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::menu_note_preview_animation_kind(lift_arg<P<void>>(ctx->r4), lift_arg<s32>(ctx->r5));   // (native override: the original is game::orig::note_preview_animation_kind)
}

extern "C" void func_8012CED4(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::mn_draw_row_kind_6d(lift_arg<P<s32>>(ctx->r4));   // (native override: the original is game::orig::draw_row_kind_6d)
}

extern "C" void func_8012CED4_ovl_d(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::ovl_preview_actor_at_event_frame(lift_arg<P<void>>(ctx->r4), lift_arg<s32>(ctx->r5)));   // (native override: the original is game::orig::preview_actor_at_event_frame)
}

extern "C" void func_8012CEE0(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::mn_draw_row_kind_6b();   // (native override: the original is game::orig::draw_row_kind_6b)
}

extern "C" void func_8012CEE8(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::htm_draw_title_logo_row(lift_arg<P<P<s32>>>(ctx->r4));   // (native override: the original is game::orig::draw_title_logo_row)
}

extern "C" void func_8012CF58(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::menu_animation_in_preview_ranges(lift_arg<s32>(ctx->r4)));   // (native override: the original is game::orig::animation_in_preview_ranges)
}

extern "C" void func_8012CFA0(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::brc_move_preview_actor_during(lift_arg<P<void>>(ctx->r4), lift_arg<s32>(ctx->r5), __builtin_bit_cast(f32, (u32)ctx->r6), __builtin_bit_cast(f32, (u32)ctx->r7), __builtin_bit_cast(f32, (u32)*P<u32>((u32)ctx->r29 + 16)));   // (native override: the original is game::orig::move_preview_actor_during)
}

extern "C" void func_8012D0E8(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::gam_keep_preview_actors_in_view(lift_arg<P<void>>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<s32>(ctx->r6));   // (native override: the original is game::orig::keep_preview_actors_in_view)
}

extern "C" void func_8012D2A0(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::menu_start_row_slide(lift_arg<P<void>>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<s32>(ctx->r6), lift_arg<M2C_UNK>(ctx->r7));   // (native override: the original is game::orig::start_row_slide)
}

extern "C" void func_8012D314(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::sls_preview_actor_slot_ready(lift_arg<P<void>>(ctx->r4), lift_arg<s32>(ctx->r5)));   // (native override: the original is game::orig::preview_actor_slot_ready)
}

extern "C" void func_8012D404(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::phys_collide_with_wall_records(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5), __builtin_bit_cast(f32, (u32)ctx->r6), lift_arg<P<f32>>(ctx->r7)));   // (native override: the original is game::orig::collide_with_wall_records)
}

extern "C" void func_8012D408(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::gla_set_up_move_preview(lift_arg<s32>(ctx->r4), lift_arg<u32>(ctx->r5), lift_arg<s32>(ctx->r6), lift_arg<P<void>>(ctx->r7));   // (native override: the original is game::orig::set_up_move_preview)
}

extern "C" void func_8012D5A4(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::wr_all_titles_have_holders());   // (native override: the original is game::orig::all_titles_have_holders)
}

extern "C" void func_8012D614(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::lkd_build_arena_rows();   // (native override: the original is game::orig::build_arena_rows)
}

extern "C" void func_8012D720(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::menus_init_match_page();   // (native override: the original is game::orig::init_exhibition_page)
}

extern "C" void func_8012D918(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::menus_set_match_type();   // (native override: the original is game::orig::set_match_type_from_row)
}

extern "C" void func_8012DAF0(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::ssd_link_collision_walls();   // (native override: the original is game::orig::link_collision_walls)
}

extern "C" void func_8012DCA0(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::gta_set_row_pair_choice(lift_arg<P<void>>(ctx->r4), lift_arg<P<void>>(ctx->r5), lift_arg<s32>(ctx->r6));   // (native override: the original is game::orig::set_row_pair_choice)
}

extern "C" void func_8012DD2C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::agm_disable_rows_needing_more_controllers(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5));   // (native override: the original is game::orig::disable_rows_needing_more_controllers)
}

extern "C" void func_8012DE88(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::agm_set_player_rows_from_list(lift_arg<s32>(ctx->r4), lift_arg<P<s8>>(ctx->r5), lift_arg<s32>(ctx->r6));   // (native override: the original is game::orig::set_player_rows_from_list)
}

extern "C" void func_8012DF70(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::math_seed_match_random(lift_arg<s32>(ctx->r4));   // (native override: the original is game::orig::seed_match_random)
}

extern "C" void func_8012DF98(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::agm_init_player_page());   // (native override: the original is game::orig::init_player_page)
}

extern "C" void func_8012DFF4(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::math_random_0_to_999());   // (native override: the original is game::orig::random_0_to_999)
}

extern "C" void func_8012E040(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::core_chance_in_1000(lift_arg<s32>(ctx->r4)));   // (native override: the original is game::orig::chance_in_1000)
}

extern "C" void func_8012E07C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<u32>(native::math_lcg_below_1000());   // (native override: the original is game::orig::lcg_random_below_1000)
}

extern "C" void func_8012E0A8(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::ama_apply_player_choice(lift_arg<s32>(ctx->r4));   // (native override: the original is game::orig::apply_player_choice)
}

extern "C" void func_8012E0DC(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::math_iabs(lift_arg<s32>(ctx->r4)));   // (native override: the original is game::orig::int_abs)
}

extern "C" void func_8012E0F0(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->f0.fl = native::misc_abs_float(ctx->f12.fl);   // (native override: the original is game::orig::abs_float)
}

extern "C" void func_8012E11C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::math_wrap_angle(lift_arg<s32>(ctx->r4)));   // (native override: the original is game::orig::wrap_angle)
}

extern "C" void func_8012E13C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = (gpr)(int64_t)(s32)native::math_add_angles(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5));   // (native override: the original is game::orig::add_angles)
}

extern "C" void func_8012E158(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->f0.fl = native::math_angle_to_radians(lift_arg<s32>(ctx->r4));   // (native override: the original is game::orig::angle_to_radians)
}

extern "C" void func_8012E178(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::math_radians_to_angle(ctx->f12.fl));   // (native override: the original is game::orig::radians_to_angle)
}

extern "C" void func_8012E198(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = (gpr)(int64_t)(s32)native::sh_opposite_direction_index(lift_arg<s32>(ctx->r4));   // (native override: the original is game::orig::opposite_direction_index)
}

extern "C" void func_8012E1B4(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::math_angle_quadrant(lift_arg<s32>(ctx->r4)));   // (native override: the original is game::orig::angle_quadrant)
}

extern "C" void func_8012E1CC(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::math_angle_octant(lift_arg<s32>(ctx->r4)));   // (native override: the original is game::orig::angle_octant)
}

extern "C" void func_8012E1E4(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = (gpr)(int64_t)(s32)native::sh_direction_to(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5));   // (native override: the original is game::orig::direction_to)
}

extern "C" void func_8012E208(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::math_turn_angle_toward(lift_arg<P<s32>>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<s32>(ctx->r6)));   // (native override: the original is game::orig::turn_angle_toward)
}

extern "C" void func_8012E218(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::ctrl_set_pick_controllers(lift_arg<s32>(ctx->r4));   // (native override: the original is game::orig::set_pick_controllers)
}

extern "C" void func_8012E270(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::wr_next_page_after_title_choice());   // (native override: the original is game::orig::next_page_after_title_choice)
}

extern "C" void func_8012E294(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::math_angle_difference(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5)));   // (native override: the original is game::orig::angle_difference)
}

extern "C" void func_8012E2D0(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::ctrl_set_pick_controllers_and_reset_select(lift_arg<s32>(ctx->r4));   // (native override: the original is game::orig::set_pick_controllers_and_reset_select)
}

extern "C" void func_8012E2D8(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::qcs_relative_facing_flags(lift_arg<P<void>>(ctx->r4), lift_arg<P<void>>(ctx->r5)));   // (native override: the original is game::orig::relative_facing_flags)
}

extern "C" void func_8012E2F4(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::ama_init_team_size_rows(lift_arg<s32>(ctx->r4)));   // (native override: the original is game::orig::init_team_size_rows)
}

extern "C" void func_8012E374(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::math_rotate_offset_xz(lift_arg<P<void>>(ctx->r4), lift_arg<P<void>>(ctx->r5), lift_arg<s32>(ctx->r6), lift_arg<P<void>>(ctx->r7));   // (native override: the original is game::orig::rotate_offset_xz)
}

extern "C" void func_8012E434(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->f0.fl = native::pmc_ellipse_radius_toward(lift_arg<P<void>>(ctx->r4), lift_arg<s32>(ctx->r5));   // (native override: the original is game::orig::ellipse_radius_toward)
}

extern "C" void func_8012E4D0(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::ama_team_size_page_run());   // (native override: the original is game::orig::team_size_page_run)
}

extern "C" void func_8012E550(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::menu_preview_stand_file(lift_arg<s32>(ctx->r4)));   // (native override: the original is game::orig::preview_stand_file)
}

extern "C" void func_8012E578(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::gwm_wrestler_body_extent(lift_arg<P<void>>(ctx->r4), lift_arg<P<void>>(ctx->r5));   // (native override: the original is game::orig::wrestler_body_extent)
}

extern "C" void func_8012E5AC(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::menu_preview_movement_file(lift_arg<s32>(ctx->r4)));   // (native override: the original is game::orig::preview_table_8014D408)
}

extern "C" void func_8012E610(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::mn_mall_page_enter();   // (native override: the original is game::orig::mall_page_enter)
}

extern "C" void func_8012E640(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::gta_mall_hide_frame(lift_arg<P<void>>(ctx->r4));   // (native override: the original is game::orig::mall_hide_frame)
}

extern "C" void func_8012E670(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::sls_store_team_sizes(lift_arg<s32>(ctx->r4)));   // (native override: the original is game::orig::store_team_sizes)
}

extern "C" void func_8012E778(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::cfg_build_mall(lift_arg<P<void>>(ctx->r4));   // (native override: the original is game::orig::build_mall)
}

extern "C" void func_8012E784(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::glc_init_number_row(lift_arg<P<void>>(ctx->r4), lift_arg<s32>(ctx->r5));   // (native override: the original is game::orig::init_number_row)
}

extern "C" void func_8012EA74(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->f0.fl = native::math_distance_xz(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5));   // (native override: the original is game::orig::distance_xz)
}

extern "C" void func_8012EA9C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = (gpr)(int64_t)(s32)native::math_angle_to(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5));   // (native override: the original is game::orig::angle_to)
}

extern "C" void func_8012EAC4(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::math_vector_from_angle(lift_arg<s32>(ctx->r4), __builtin_bit_cast(f32, (u32)ctx->r5), lift_arg<P<void>>(ctx->r6));   // (native override: the original is game::orig::vector_from_angle)
}

extern "C" void func_8012EB34(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->f0.fl = native::math_measure_between_points(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<P<f32>>(ctx->r6));   // (native override: the original is game::orig::measure_between_points)
}

extern "C" void func_8012EB48(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::pmc_open_options_page(lift_arg<s32>(ctx->r4)));   // (native override: the original is game::orig::open_options_page)
}

extern "C" void func_8012EC18(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::menu_commit_options_page();   // (native override: the original is game::orig::commit_options_page)
}

extern "C" void func_8012EC28(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::math_quadrant_of_vector(lift_arg<P<void>>(ctx->r4)));   // (native override: the original is game::orig::quadrant_of_vector)
}

extern "C" void func_8012EC5C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::math_short_vec_to_float(lift_arg<P<void>>(ctx->r4), lift_arg<s32>(ctx->r5)));   // (native override: the original is game::orig::short_vector_to_float)
}

extern "C" void func_8012EC60(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::tfs_set_button_row_labels(lift_arg<s32>(ctx->r4));   // (native override: the original is game::orig::set_button_row_labels)
}

extern "C" void func_8012ECA0(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::math_vec3_sub(lift_arg<P<void>>(ctx->r4), lift_arg<P<void>>(ctx->r5), lift_arg<P<void>>(ctx->r6));   // (native override: the original is game::orig::vec3_difference)
}

extern "C" void func_8012ECD4(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->f0.fl = native::math_vec3_length(lift_arg<P<void>>(ctx->r4));   // (native override: the original is game::orig::vector_length)
}

extern "C" void func_8012ED0C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->f0.fl = native::math_length_xz(ctx->f12.fl, ctx->f14.fl);   // (native override: the original is game::orig::length_xz)
}

extern "C" void func_8012ED34(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = (gpr)(int64_t)(s32)native::math_angle_of_vector(ctx->f12.fl, ctx->f14.fl);   // (native override: the original is game::orig::angle_of_vector)
}

extern "C" void func_8012ED50(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::brc_copy_picks_to_entry_records();   // (native override: the original is game::orig::copy_picks_to_entry_records)
}

extern "C" void func_8012ED58(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::phys_wall_side_mask_for_direction(lift_arg<s32>(ctx->r4)));   // (native override: the original is game::orig::wall_side_mask_for_direction)
}

extern "C" void func_8012EDCC(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::math_vec3_normalize(lift_arg<s32>(ctx->r4));   // (native override: the original is game::orig::normalize_vector)
}

extern "C" void func_8012EE14(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::math_vec3_add(lift_arg<P<void>>(ctx->r4), lift_arg<P<void>>(ctx->r5), lift_arg<s32>(ctx->r6)));   // (native override: the original is game::orig::vector_add)
}

extern "C" void func_8012EE3C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::gta_start_one_on_one_select());   // (native override: the original is game::orig::start_one_on_one_select)
}

extern "C" void func_8012EE4C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::math_vec3_scale(lift_arg<P<void>>(ctx->r4), __builtin_bit_cast(f32, (u32)ctx->r5), lift_arg<s32>(ctx->r6)));   // (native override: the original is game::orig::vector_scale)
}

extern "C" void func_8012EE80(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::math_vec3_cross(lift_arg<P<void>>(ctx->r4), lift_arg<P<void>>(ctx->r5), lift_arg<P<void>>(ctx->r6));   // (native override: the original is game::orig::vec3_cross)
}

extern "C" void func_8012EEB4(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::brc_begin_tournament_from_picks());   // (native override: the original is game::orig::begin_tournament_from_picks)
}

extern "C" void func_8012EEE4(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->f0.fl = native::math_vec3_dot(lift_arg<P<void>>(ctx->r4), lift_arg<P<void>>(ctx->r5));   // (native override: the original is game::orig::vec3_dot)
}

extern "C" void func_8012EF14(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->f0.fl = native::math_vec3_cos_between(lift_arg<P<void>>(ctx->r4), lift_arg<P<void>>(ctx->r5));   // (native override: the original is game::orig::cosine_between)
}

extern "C" void func_8012EF7C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::gwm_init_tournament_entrants();   // (native override: the original is game::orig::init_tournament_entrants)
}

extern "C" void func_8012EF94(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::math_triangle_normal(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<s32>(ctx->r6), lift_arg<s32>(ctx->r7));   // (native override: the original is game::orig::triangle_normal)
}

extern "C" void func_8012F000(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->f0.fl = native::core_projection_along(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<s32>(ctx->r6));   // (native override: the original is game::orig::projection_along)
}

extern "C" void func_8012F050(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::maf_segment_hits_wall_quad(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<P<void>>(ctx->r6), lift_arg<s32>(ctx->r7), lift_arg<P<f32>>((u32)*P<u32>((u32)ctx->r29 + 16)), lift_arg<s32>((u32)*P<u32>((u32)ctx->r29 + 20))));   // (native override: the original is game::orig::segment_hits_wall_quad)
}

extern "C" void func_8012F328(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::caa_point_in_wall_quad(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5)));   // (native override: the original is game::orig::point_in_wall_quad)
}

extern "C" void func_8012F344(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::brc_award_tournament_places(lift_arg<P<void>>(ctx->r4));   // (native override: the original is game::orig::award_tournament_places)
}

extern "C" void func_8012F34C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::pmc_close_mall(lift_arg<P<void>>(ctx->r4));   // (native override: the original is game::orig::close_mall)
}

extern "C" void func_8012F47C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::awa_set_seeding_page_labels(lift_arg<s32>(ctx->r4));   // (native override: the original is game::orig::set_seeding_page_labels)
}

extern "C" void func_8012F48C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::agm_mall_rebuild_frame(lift_arg<P<void>>(ctx->r4));   // (native override: the original is game::orig::mall_rebuild_frame)
}

extern "C" void func_8012F518(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::gwm_layout_seeding_page_rows());   // (native override: the original is game::orig::layout_seeding_page_rows)
}

extern "C" void func_8012F5D4(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::mn_mall_page_leave();   // (native override: the original is game::orig::mall_page_leave)
}

extern "C" void func_8012F5DC(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::gla_mall_page_run(lift_arg<s32>(ctx->r4));   // (native override: the original is game::orig::mall_page_run)
}

extern "C" void func_8012F660(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::maf_on_animation_ending(lift_arg<P<void>>(ctx->r4), lift_arg<s32>(ctx->r5)));   // (native override: the original is game::orig::on_animation_ending)
}

extern "C" void func_8012F83C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::wh_clear_animation_file(lift_arg<P<void>>(ctx->r4));   // (native override: the original is game::orig::clear_animation_file)
}

extern "C" void func_8012F848(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::ama_start_animation(lift_arg<P<void>>(ctx->r4), lift_arg<u32>(ctx->r5), lift_arg<s32>(ctx->r6));   // (native override: the original is game::orig::start_animation)
}

extern "C" void func_8012F910(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::chs_slide_in_seeding_rows();   // (native override: the original is game::orig::slide_in_seeding_rows)
}

extern "C" void func_8012F980(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::wh_restart_animation(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<s32>(ctx->r6));   // (native override: the original is game::orig::restart_animation)
}

extern "C" void func_8012F9A8(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::pmc_mark_seeding_targets(lift_arg<s32>(ctx->r4)));   // (native override: the original is game::orig::mark_seeding_targets)
}

extern "C" void func_8012FA78(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::glc_pose_all_wrestlers();   // (native override: the original is game::orig::pose_all_wrestlers)
}

extern "C" void func_8012FABC(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::caa_seeding_page_action(lift_arg<s32>(ctx->r4)));   // (native override: the original is game::orig::seeding_page_action)
}

extern "C" void func_8012FBD0(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::caa_aim_head_at_target(lift_arg<s32>(ctx->r4), lift_arg<P<void>>(ctx->r5)));   // (native override: the original is game::orig::aim_head_at_target)
}

extern "C" void func_8012FCF8(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::pmc_fill_round_robin_matches(lift_arg<s32>(ctx->r4));   // (native override: the original is game::orig::fill_round_robin_matches)
}

extern "C" void func_8012FD8C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::sh_always_minus_one_8012FD8C());   // (native override: the original is game::orig::always_minus_one_8012FD8C)
}

extern "C" void func_8012FD9C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::caa_layout_league_table_page();   // (native override: the original is game::orig::layout_league_table_page)
}

extern "C" void func_8012FEFC(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::ssd_copy_body_points_fragment();   // (native override: the original is game::orig::copy_body_points_fragment)
}

extern "C" void func_8012FF2C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::ama_set_mall_category(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5));   // (native override: the original is game::orig::set_mall_category)
}

extern "C" void func_8012FFF0(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::wrs_finish_animation_file(lift_arg<P<void>>(ctx->r4));   // (native override: the original is game::orig::finish_animation_file)
}

extern "C" void func_80130004(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::mn_bracket_layout_entry(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5)));   // (native override: the original is game::orig::bracket_layout_entry)
}

extern "C" void func_80130028(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::agm_init_tournament_matches();   // (native override: the original is game::orig::init_tournament_matches)
}

extern "C" void func_80130038(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::hfs_settle_height_after_animation(lift_arg<P<void>>(ctx->r4));   // (native override: the original is game::orig::settle_height_after_animation)
}

extern "C" void func_801300F0(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::qcs_set_place_from_end_level(lift_arg<P<void>>(ctx->r4));   // (native override: the original is game::orig::set_place_from_end_level)
}

extern "C" void func_801300F8(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<u32>(native::mn_bracket_entry_byte_2(lift_arg<s32>(ctx->r4)));   // (native override: the original is game::orig::bracket_entry_byte_2)
}

extern "C" void func_80130108(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::awa_show_mall_item_text(lift_arg<s32>(ctx->r4));   // (native override: the original is game::orig::show_mall_item_text)
}

extern "C" void func_80130124(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<u32>(native::mn_bracket_entry_byte_3(lift_arg<s32>(ctx->r4)));   // (native override: the original is game::orig::bracket_entry_byte_3)
}

extern "C" void func_80130150(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::caa_layout_bracket_page(lift_arg<s32>(ctx->r4));   // (native override: the original is game::orig::layout_bracket_page)
}

extern "C" void func_80130170(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::sh_end_pose_is_lying(lift_arg<P<void>>(ctx->r4)));   // (native override: the original is game::orig::end_pose_is_lying)
}

extern "C" void func_80130180(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::gta_apply_lying_end_pose(lift_arg<P<void>>(ctx->r4)));   // (native override: the original is game::orig::apply_lying_end_pose)
}

extern "C" void func_801301F4(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::awa_facing_after_turning_file(lift_arg<P<void>>(ctx->r4), lift_arg<P<s32>>(ctx->r5)));   // (native override: the original is game::orig::facing_after_turning_file)
}

extern "C" void func_80130234(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::gce_preview_mall_item(lift_arg<P<void>>(ctx->r4), lift_arg<s32>(ctx->r5));   // (native override: the original is game::orig::preview_mall_item)
}

extern "C" void func_8013026C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::wrs_advance_animation(lift_arg<s32>(ctx->r4));   // (native override: the original is game::orig::advance_animation)
}

extern "C" void func_801302E0(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = (gpr)(int64_t)(s32)native::sls_early_in_walk_file(lift_arg<P<void>>(ctx->r4));   // (native override: the original is game::orig::early_in_walk_file)
}

extern "C" void func_8013035C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::menu_clear_tournament_matches();   // (native override: the original is game::orig::clear_tournament_matches)
}

extern "C" void func_80130364(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::cfg_pick_movement_file(lift_arg<P<void>>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<s32>(ctx->r6)));   // (native override: the original is game::orig::pick_movement_file)
}

extern "C" void func_801303B0(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::caa_layout_two_sides_page();   // (native override: the original is game::orig::layout_two_sides_page)
}

extern "C" void func_801305D4(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::agm_set_bracket_final_rows();   // (native override: the original is game::orig::set_bracket_final_rows)
}

extern "C" void func_8013061C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = (gpr)(int64_t)(s32)native::hfs_movement_style(lift_arg<P<void>>(ctx->r4), lift_arg<s32>(ctx->r5));   // (native override: the original is game::orig::movement_style)
}

extern "C" void func_80130690(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::gea_pick_walk_file(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<s32>(ctx->r6)));   // (native override: the original is game::orig::pick_walk_file)
}

extern "C" void func_80130718(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::tfs_start_tournament());   // (native override: the original is game::orig::start_tournament)
}

extern "C" void func_801307B8(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::agm_pick_stand_file(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<s32>(ctx->r6)));   // (native override: the original is game::orig::pick_stand_file)
}

extern "C" void func_80130814(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::menu_set_bracket_button_labels();   // (native override: the original is game::orig::set_bracket_button_labels)
}

extern "C" void func_8013086C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::caa_apply_mall_item_looks(lift_arg<P<void>>(ctx->r4), lift_arg<P<void>>(ctx->r5), lift_arg<s32>(ctx->r6));   // (native override: the original is game::orig::apply_mall_item_looks)
}

extern "C" void func_80130888(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::caa_next_tournament_match());   // (native override: the original is game::orig::next_tournament_match)
}

extern "C" void func_80130898(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<u32>(native::awa_animation_event_frame(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5)));   // (native override: the original is game::orig::animation_event_frame)
}

extern "C" void func_801309B4(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = (gpr)(int64_t)(s32)native::maf_mall_item_row(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5));   // (native override: the original is game::orig::mall_item_row)
}

extern "C" void func_80130ACC(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::menu_start_tournament_or_match());   // (native override: the original is game::orig::start_tournament_or_match)
}

extern "C" void func_80130B38(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::gcf_start_league_playoff(lift_arg<P<u8>>(ctx->r5)));   // (native override: the original is game::orig::start_league_playoff)
}

extern "C" void func_80130C6C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<u32>(native::gea_mall_item_entry(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<P<s32>>(ctx->r6), lift_arg<P<u8>>(ctx->r7), lift_arg<P<u8>>((u32)*P<u32>((u32)ctx->r29 + 16)), lift_arg<P<u8>>((u32)*P<u32>((u32)ctx->r29 + 20)), lift_arg<P<u8>>((u32)*P<u32>((u32)ctx->r29 + 24)), lift_arg<P<s16>>((u32)*P<u32>((u32)ctx->r29 + 28)), lift_arg<P<s16>>((u32)*P<u32>((u32)ctx->r29 + 32))));   // (native override: the original is game::orig::mall_item_entry)
}

extern "C" void func_80130D54(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::hfs_refresh_tournament_page());   // (native override: the original is game::orig::refresh_tournament_page)
}

extern "C" void func_80130E98(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::ama_step_tournament_match(lift_arg<s32>(ctx->r4)));   // (native override: the original is game::orig::step_tournament_match)
}

extern "C" void func_80130EB8(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::core_money_count_step(lift_arg<s32>(ctx->r4)));   // (native override: the original is game::orig::money_count_step)
}

extern "C" void func_80130F08(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::awa_mall_money_tick(lift_arg<P<void>>(ctx->r4));   // (native override: the original is game::orig::mall_money_tick)
}

extern "C" void func_8013105C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::sls_next_bracket_match_with_entrants(lift_arg<s32>(ctx->r4)));   // (native override: the original is game::orig::next_bracket_match_with_entrants)
}

extern "C" void func_801310A8(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::maf_mall_purchase_question(lift_arg<P<void>>(ctx->r4), lift_arg<s32>(ctx->r5)));   // (native override: the original is game::orig::mall_purchase_question)
}

extern "C" void func_801310C8(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::glc_bracket_row_input(lift_arg<P<void>>(ctx->r4)));   // (native override: the original is game::orig::bracket_row_input)
}

extern "C" void func_8013111C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::gam_start_finish_replay(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<u32>(ctx->r6));   // (native override: the original is game::orig::start_finish_replay)
}

extern "C" void func_801311F4(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::hfs_tournament_half_range(lift_arg<s32>(ctx->r4)));   // (native override: the original is game::orig::tournament_half_range)
}

extern "C" void func_801312C4(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::sh_always_minus_one_801312C4());   // (native override: the original is game::orig::always_minus_one_801312C4)
}

extern "C" void func_801312CC(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::gwm_bracket_phase_input(lift_arg<s32>(ctx->r4)));   // (native override: the original is game::orig::bracket_phase_input)
}

extern "C" void func_80131710(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::gta_pak_page_hide_frame(lift_arg<P<void>>(ctx->r4));   // (native override: the original is game::orig::pak_page_hide_frame)
}

extern "C" void func_80131848(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::cfg_build_controller_pak_menu(lift_arg<P<void>>(ctx->r4));   // (native override: the original is game::orig::build_controller_pak_menu)
}

extern "C" void func_801318E0(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::gla_team_phase_input(lift_arg<s32>(ctx->r4)));   // (native override: the original is game::orig::team_phase_input)
}

extern "C" void func_80131BA0(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::sh_scene_word_bit_1_set());   // (native override: the original is game::orig::scene_word_bit_1_set)
}

extern "C" void func_80131BB4(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::wr_match_scene_bit_18());   // (native override: the original is game::orig::match_scene_bit_18)
}

extern "C" void func_80131BD0(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::qcs_move_wrestler_by(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5));   // (native override: the original is game::orig::move_wrestler_by)
}

extern "C" void func_80131C40(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->f0.fl = native::caa_walk_step_length(lift_arg<P<void>>(ctx->r4), lift_arg<s32>(ctx->r5));   // (native override: the original is game::orig::walk_step_length)
}

extern "C" void func_80131DC8(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::ctrl_apron_stick_direction(lift_arg<P<void>>(ctx->r4), lift_arg<s32>(ctx->r5)));   // (native override: the original is game::orig::apron_stick_direction)
}

extern "C" void func_80131E08(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::gla_walk_by_stick(lift_arg<P<void>>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<s32>(ctx->r6)));   // (native override: the original is game::orig::walk_by_stick)
}

extern "C" void func_80131ED8(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::ssd_finish_entrant_swap(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5));   // (native override: the original is game::orig::finish_entrant_swap)
}

extern "C" void func_801320B0(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::htm_tournament_page_run(lift_arg<s32>(ctx->r4)));   // (native override: the original is game::orig::tournament_page_run)
}

extern "C" void func_80132374(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::maf_walk_toward_spot(lift_arg<P<void>>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<s32>(ctx->r6)));   // (native override: the original is game::orig::walk_toward_spot)
}

extern "C" void func_80132430(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::ctrl_set_bracket_pick_controllers(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5));   // (native override: the original is game::orig::set_bracket_pick_controllers)
}

extern "C" void func_801324E8(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::hfs_mark_bracket_row(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5)));   // (native override: the original is game::orig::mark_bracket_row)
}

extern "C" void func_80132628(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::wr_store_remembered_match_settings();   // (native override: the original is game::orig::store_remembered_match_settings)
}

extern "C" void func_801326E0(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::gce_tournament_page_action(lift_arg<s32>(ctx->r4)));   // (native override: the original is game::orig::tournament_page_action)
}

extern "C" void func_80132700(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::gam_ray_to_ropes(lift_arg<P<void>>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<P<void>>(ctx->r6)));   // (native override: the original is game::orig::ray_to_ropes)
}

extern "C" void func_80132940(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::ctrl_remap_buttons_by_layout(lift_arg<s32>(ctx->r4), lift_arg<P<u16>>(ctx->r5), lift_arg<s32>(ctx->r6));   // (native override: the original is game::orig::remap_buttons_by_layout)
}

extern "C" void func_80132A48(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::tfs_push_control_history(lift_arg<s32>(ctx->r4));   // (native override: the original is game::orig::push_control_history)
}

extern "C" void func_80132AC0(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::sh_clear_previous_controls(lift_arg<s32>(ctx->r4));   // (native override: the original is game::orig::clear_previous_controls)
}

extern "C" void func_80132AE8(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::glc_read_attack_input(lift_arg<s32>(ctx->r4), lift_arg<P<u8>>(ctx->r5));   // (native override: the original is game::orig::read_attack_input)
}

extern "C" void func_80132C30(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::gcf_track_mash_presses(lift_arg<P<void>>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<s32>(ctx->r6), lift_arg<s32>(ctx->r7)));   // (native override: the original is game::orig::track_mash_presses)
}

extern "C" void func_80132D88(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::chs_store_screen_17_19_options();   // (native override: the original is game::orig::store_screen_17_19_options)
}

extern "C" void func_80132E10(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::menu_load_screen_17_19_options();   // (native override: the original is game::orig::load_screen_17_19_options)
}

extern "C" void func_80132E24(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<u32>(native::core_count_down_timer_mashing(lift_arg<P<void>>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<s32>(ctx->r7)));   // (native override: the original is game::orig::count_down_timer_mashing)
}

extern "C" void func_80132E6C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::menu_init_option_slider_row(lift_arg<P<void>>(ctx->r4));   // (native override: the original is game::orig::init_option_slider_row)
}

extern "C" void func_80132E7C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::wrs_count_down_ground_grapple_escape(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<s32>(ctx->r6), lift_arg<s32>(ctx->r7)));   // (native override: the original is game::orig::count_down_ground_grapple_escape)
}

extern "C" void func_80132EB4(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::maf_init_menu_screen_17();   // (native override: the original is game::orig::init_menu_screen_17)
}

extern "C" void func_80132EEC(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::ctrl_dpad_side(lift_arg<s32>(ctx->r4)));   // (native override: the original is game::orig::dpad_side)
}

extern "C" void func_80132F28(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::ctrl_dpad_direction_8(lift_arg<s32>(ctx->r4)));   // (native override: the original is game::orig::dpad_direction_8)
}

extern "C" void func_80132F90(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::ctrl_dpad_diagonal_corner(lift_arg<s32>(ctx->r4)));   // (native override: the original is game::orig::dpad_diagonal_corner)
}

extern "C" void func_80132F9C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::agm_close_pak_page(lift_arg<P<void>>(ctx->r4));   // (native override: the original is game::orig::close_pak_page)
}

extern "C" void func_80132FCC(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::ctrl_dpad_vertical_code(lift_arg<s32>(ctx->r4)));   // (native override: the original is game::orig::dpad_vertical_code)
}

extern "C" void func_80132FFC(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::gwm_track_reversal_buttons(lift_arg<P<void>>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<s32>(ctx->r6), lift_arg<u32>(ctx->r7)));   // (native override: the original is game::orig::track_reversal_buttons)
}

extern "C" void func_80133120(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::menu_reset_screen_19_rows());   // (native override: the original is game::orig::reset_screen_19_rows)
}

extern "C" void func_80133170(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::pmc_screen_19_run());   // (native override: the original is game::orig::screen_19_run)
}

extern "C" void func_80133270(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::awa_rules_leave_no_way_to_win(lift_arg<P<void>>(ctx->r4)));   // (native override: the original is game::orig::rules_leave_no_way_to_win)
}

extern "C" void func_80133278(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::tfs_pak_page_back(lift_arg<P<void>>(ctx->r4));   // (native override: the original is game::orig::pak_page_back)
}

extern "C" void func_801332F0(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::glc_wrestler_state_134_grapple_from_outside(lift_arg<P<void>>(ctx->r4));   // (native override: the original is game::orig::wrestler_state_134_grapple_from_outside)
}

extern "C" void func_80133308(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = (gpr)(int64_t)(s32)native::gam_rules_set_for_match_type();   // (native override: the original is game::orig::rules_set_for_match_type)
}

extern "C" void func_801333C0(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::pmc_close_pak_page_to_editor(lift_arg<P<void>>(ctx->r4));   // (native override: the original is game::orig::close_pak_page_to_editor)
}

extern "C" void func_801333E4(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::gcf_wrestler_state_135_grappled_from_outside(lift_arg<P<void>>(ctx->r4));   // (native override: the original is game::orig::wrestler_state_135_grappled_from_outside)
}

extern "C" void func_80133434(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<u32>(native::menu_set_option_row_label(lift_arg<P<void>>(ctx->r4), lift_arg<s32>(ctx->r5)));   // (native override: the original is game::orig::set_option_row_label)
}

extern "C" void func_80133478(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::glc_open_row_choice_list(lift_arg<s32>(ctx->r4));   // (native override: the original is game::orig::open_row_choice_list)
}

extern "C" void func_80133584(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::sls_wrestler_state_156_grapple_man_on_apron(lift_arg<P<void>>(ctx->r4));   // (native override: the original is game::orig::wrestler_state_156_grapple_man_on_apron)
}

extern "C" void func_80133624(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::sls_wrestler_state_157_grappled_on_apron(lift_arg<P<void>>(ctx->r4));   // (native override: the original is game::orig::wrestler_state_157_grappled_on_apron)
}

extern "C" void func_8013364C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::ssd_pak_page_to_editor(lift_arg<P<void>>(ctx->r4));   // (native override: the original is game::orig::pak_page_to_editor)
}

extern "C" void func_80133668(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::brc_step_option_row_choice(lift_arg<P<void>>(ctx->r4)));   // (native override: the original is game::orig::step_option_row_choice)
}

extern "C" void func_801336D4(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::gwm_place_ringside_grapple_pair(lift_arg<P<void>>(ctx->r4));   // (native override: the original is game::orig::place_ringside_grapple_pair)
}

extern "C" void func_801337A8(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::glc_load_rules_for_context(lift_arg<s32>(ctx->r4));   // (native override: the original is game::orig::load_rules_for_context)
}

extern "C" void func_801337B0(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::ctrl_pak_page_enter();   // (native override: the original is game::orig::controller_pak_page_enter)
}

extern "C" void func_801337D8(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::ctrl_pak_page_leave();   // (native override: the original is game::orig::controller_pak_page_leave)
}

extern "C" void func_801337E0(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::gld_controller_pak_page_run(lift_arg<s32>(ctx->r4));   // (native override: the original is game::orig::controller_pak_page_run)
}

extern "C" void func_80133988(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = (gpr)(int64_t)(s32)native::gea_layout_rules_rows(lift_arg<s32>(ctx->r4));   // (native override: the original is game::orig::layout_rules_rows)
}

extern "C" void func_80133ABC(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::wr_flag_unwinnable_rules());   // (native override: the original is game::orig::flag_unwinnable_rules)
}

extern "C" void func_80133B34(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::ama_rules_page_kind());   // (native override: the original is game::orig::rules_page_kind)
}

extern "C" void func_80133C44(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::awa_rules_page_has_back_row());   // (native override: the original is game::orig::rules_page_has_back_row)
}

extern "C" void func_80133C58(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::gta_step_short_slide(lift_arg<P<void>>(ctx->r4)));   // (native override: the original is game::orig::step_short_slide)
}

extern "C" void func_80133CC0(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::gce_wrestler_state_56_pull_up_lying_man(lift_arg<P<void>>(ctx->r4));   // (native override: the original is game::orig::wrestler_state_56_pull_up_lying_man)
}

extern "C" void func_80133CD8(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::hfs_init_championship_list();   // (native override: the original is game::orig::init_championship_list)
}

extern "C" void func_80133DF8(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::caa_init_rules_page();   // (native override: the original is game::orig::init_rules_page)
}

extern "C" void func_80133FBC(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::wr_reinit_rules_page();   // (native override: the original is game::orig::reinit_rules_page)
}

extern "C" void func_80133FD8(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::sh_empty_80133FD8();   // (native override: the original is game::orig::empty_80133FD8)
}

extern "C" void func_80133FE0(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = (gpr)(int64_t)(s32)native::brc_apply_changed_rule_rows();   // (native override: the original is game::orig::apply_changed_rule_rows)
}

extern "C" void func_801340A0(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::wr_close_rules_choice_list();   // (native override: the original is game::orig::close_rules_choice_list)
}

extern "C" void func_80134114(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::cfg_wrestler_state_57_pulled_up(lift_arg<P<void>>(ctx->r4));   // (native override: the original is game::orig::wrestler_state_57_pulled_up)
}

extern "C" void func_80134280(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::ctrl_pressed_layout_button(lift_arg<P<void>>(ctx->r4)));   // (native override: the original is game::orig::pressed_layout_button)
}

extern "C" void func_801342C0(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::ctrl_assign_button_in_layout(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<u32>(ctx->r6));   // (native override: the original is game::orig::assign_button_in_layout)
}

extern "C" void func_80134314(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::ctrl_build_button_layout_rows(lift_arg<s32>(ctx->r4));   // (native override: the original is game::orig::build_button_layout_rows)
}

extern "C" void func_8013437C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::ctrl_init_button_layout_page();   // (native override: the original is game::orig::init_button_layout_page)
}

extern "C" void func_801343D4(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::gcf_button_layout_page_run());   // (native override: the original is game::orig::button_layout_page_run)
}

extern "C" void func_80134420(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::glc2_start_placement_slide(lift_arg<P<void>>(ctx->r4), lift_arg<P<void>>(ctx->r5), lift_arg<s32>(ctx->r6));   // (native override: the original is game::orig::start_placement_slide)
}

extern "C" void func_801345FC(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::awa_clear_match_slots();   // (native override: the original is game::orig::clear_match_slots)
}

extern "C" void func_80134698(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::wrs_put_pick_in_slot(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<s32>(ctx->r6));   // (native override: the original is game::orig::put_pick_in_slot)
}

extern "C" void func_8013471C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::wh_copy_pick_extra_to_slot(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5));   // (native override: the original is game::orig::copy_pick_extra_to_slot)
}

extern "C" void func_80134760(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::wh_put_pick_in_slot_as(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<s32>(ctx->r6));   // (native override: the original is game::orig::put_pick_in_slot_as)
}

extern "C" void func_801347B0(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::wh_put_player_1_superstar_in_slot(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<s32>(ctx->r6));   // (native override: the original is game::orig::put_player_1_superstar_in_slot)
}

extern "C" void func_80134800(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::wh_put_cpu_superstar_in_slot(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<s32>(ctx->r6));   // (native override: the original is game::orig::put_cpu_superstar_in_slot)
}

extern "C" void func_80134830(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::wr_rumble_eligible(lift_arg<s32>(ctx->r4)));   // (native override: the original is game::orig::rumble_eligible)
}

extern "C" void func_801350D4(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::qcs_copy_all_costumes(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5));   // (native override: the original is game::orig::copy_all_costumes)
}

extern "C" void func_80135168(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::chs_swap_superstar_records(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5));   // (native override: the original is game::orig::swap_superstar_records)
}

extern "C" void func_80135178(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::sh_always_zero_80135178());   // (native override: the original is game::orig::always_zero_80135178)
}

extern "C" void func_80135180(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::ctrl_set_vs_card_rows(lift_arg<s32>(ctx->r4));   // (native override: the original is game::orig::set_vs_card_controller_rows)
}

extern "C" void func_801351E4(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::pmc_start_slide_off_wall(lift_arg<P<void>>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<s32>(ctx->r6), lift_arg<s32>(ctx->r7));   // (native override: the original is game::orig::start_slide_off_wall)
}

extern "C" void func_80135274(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::mn_game_boy_page_enter();   // (native override: the original is game::orig::game_boy_page_enter)
}

extern "C" void func_8013529C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::mn_game_boy_page_leave();   // (native override: the original is game::orig::game_boy_page_leave)
}

extern "C" void func_801352A4(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::glb_game_boy_page_run(lift_arg<s32>(ctx->r4));   // (native override: the original is game::orig::game_boy_page_run)
}

extern "C" void func_801352AC(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::glc_vs_card_ready_input());   // (native override: the original is game::orig::vs_card_ready_input)
}

extern "C" void func_8013533C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::caa_start_slide_off_cage_wall(lift_arg<P<void>>(ctx->r4), lift_arg<P<void>>(ctx->r5));   // (native override: the original is game::orig::start_slide_off_cage_wall)
}

extern "C" void func_801353F8(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::ctrl_set_slot_controllers_from_player_option(lift_arg<s32>(ctx->r4));   // (native override: the original is game::orig::set_slot_controllers_from_player_option)
}

extern "C" void func_80135534(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::gea_init_vs_card(lift_arg<s32>(ctx->r4));   // (native override: the original is game::orig::init_vs_card)
}

extern "C" void func_801356A4(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::chs_step_timed_slide(lift_arg<P<void>>(ctx->r4), lift_arg<s32>(ctx->r5)));   // (native override: the original is game::orig::step_timed_slide)
}

extern "C" void func_80135720(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::gce_wrestler_state_166_partner_save_166(lift_arg<P<void>>(ctx->r4));   // (native override: the original is game::orig::wrestler_state_166_partner_save_166)
}

extern "C" void func_80135728(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::gce_set_up_match_slots(lift_arg<s32>(ctx->r4));   // (native override: the original is game::orig::set_up_match_slots)
}

extern "C" void func_80135C1C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::gce_wrestler_state_167_partner_save_167(lift_arg<P<void>>(ctx->r4));   // (native override: the original is game::orig::wrestler_state_167_partner_save_167)
}

extern "C" void func_80135DF8(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::gta_signed_count_step(lift_arg<s32>(ctx->r4)));   // (native override: the original is game::orig::signed_count_step)
}

extern "C" void func_80135E4C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::gea_show_gb_superstar(lift_arg<P<void>>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<s32>(ctx->r6), lift_arg<s32>(ctx->r7)));   // (native override: the original is game::orig::show_gb_superstar)
}

extern "C" void func_80135E74(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::sh_empty_80135E74();   // (native override: the original is game::orig::empty_80135E74)
}

extern "C" void func_80135E7C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::chs_apply_difficulty_to_entrants();   // (native override: the original is game::orig::apply_difficulty_to_entrants)
}

extern "C" void func_80135EE8(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::gce_set_match_flags_from_kind();   // (native override: the original is game::orig::set_match_flags_from_kind)
}

extern "C" void func_80136094(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::ssd_wrestler_state_168_reach_for_tag(lift_arg<P<void>>(ctx->r4));   // (native override: the original is game::orig::wrestler_state_168_reach_for_tag)
}

extern "C" void func_801361C0(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::qcs_wrestler_state_169_tag_partner(lift_arg<P<void>>(ctx->r4));   // (native override: the original is game::orig::wrestler_state_169_tag_partner)
}

extern "C" void func_80136240(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::glc2_wrestler_state_70_ground_grapple_set_up(lift_arg<P<void>>(ctx->r4));   // (native override: the original is game::orig::wrestler_state_70_ground_grapple_set_up)
}

extern "C" void func_801362BC(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::gcf_superstar_in_saved_story(lift_arg<s32>(ctx->r4)));   // (native override: the original is game::orig::superstar_in_saved_story)
}

extern "C" void func_80136508(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::save_story_uses_special_superstar());   // (native override: the original is game::orig::story_uses_special_superstar)
}

extern "C" void func_8013655C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::ama_clear_removed_ally_refs(lift_arg<P<s32>>(ctx->r4), lift_arg<s32>(ctx->r5));   // (native override: the original is game::orig::clear_removed_ally_refs)
}

extern "C" void func_80136934(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::wr_superstar_not_in_match_slots(lift_arg<s32>(ctx->r4)));   // (native override: the original is game::orig::superstar_not_in_match_slots)
}

extern "C" void func_80136AA8(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::gce_wrestler_state_71_ground_grappled_man(lift_arg<P<void>>(ctx->r4), lift_arg<s32>(ctx->r7));   // (native override: the original is game::orig::wrestler_state_71_ground_grappled_man)
}

extern "C" void func_80136C70(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::mn_page_dialog_result());   // (native override: the original is game::orig::page_dialog_result)
}

extern "C" void func_80136C7C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::glc2_show_page_dialog(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5));   // (native override: the original is game::orig::show_page_dialog)
}

extern "C" void func_80136D90(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::ama_pick_ground_grapple_move(lift_arg<P<void>>(ctx->r4), lift_arg<P<void>>(ctx->r5)));   // (native override: the original is game::orig::pick_ground_grapple_move)
}

extern "C" void func_80136FBC(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::wrs_roll_ground_grapple_reversal(lift_arg<P<void>>(ctx->r4), lift_arg<P<void>>(ctx->r5), lift_arg<s32>(ctx->r6));   // (native override: the original is game::orig::roll_ground_grapple_reversal)
}

extern "C" void func_8013702C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::mn_select_id_not_edit_buffer(lift_arg<s32>(ctx->r4)));   // (native override: the original is game::orig::select_id_not_edit_buffer)
}

extern "C" void func_80137044(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::gwm_wrestler_state_72_hold(lift_arg<P<void>>(ctx->r4));   // (native override: the original is game::orig::wrestler_state_72_hold)
}

extern "C" void func_80137064(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::menu_select_state_allows_id(lift_arg<s32>(ctx->r4)));   // (native override: the original is game::orig::select_state_allows_id)
}

extern "C" void func_801370A4(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::save_any_category_8_unlocked());   // (native override: the original is game::orig::any_category_8_unlocked)
}

extern "C" void func_801370FC(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::lkd_superstar_offered(lift_arg<s32>(ctx->r4)));   // (native override: the original is game::orig::superstar_offered)
}

extern "C" void func_80137160(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::core_superstar_exists(lift_arg<s32>(ctx->r4)));   // (native override: the original is game::orig::superstar_exists)
}

extern "C" void func_80137198(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::eng_count_paired_superstars());   // (native override: the original is game::orig::count_paired_superstars)
}

extern "C" void func_801372D8(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<u32>(native::menu_first_picks_costume_of(lift_arg<s32>(ctx->r4)));   // (native override: the original is game::orig::first_picks_costume_of)
}

extern "C" void func_80137364(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::glb_wrestler_state_73_held(lift_arg<P<void>>(ctx->r4), lift_arg<s32>(ctx->r6), lift_arg<s32>(ctx->r7));   // (native override: the original is game::orig::wrestler_state_73_held)
}

extern "C" void func_801373E4(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::qcs_not_current_title_holder(lift_arg<s32>(ctx->r4)));   // (native override: the original is game::orig::not_current_title_holder)
}

extern "C" void func_80137468(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::caa_fill_select_page_rows(lift_arg<s32>(ctx->r4));   // (native override: the original is game::orig::fill_select_page_rows)
}

extern "C" void func_8013765C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::brc_nearest_selectable_row(lift_arg<s32>(ctx->r4), lift_arg<P<void>>(ctx->r5)));   // (native override: the original is game::orig::nearest_selectable_row)
}

extern "C" void func_80137714(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::ssd_enter_select_page(lift_arg<s32>(ctx->r4));   // (native override: the original is game::orig::enter_select_page)
}

extern "C" void func_80137B34(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::sls_select_page_list_input(lift_arg<s32>(ctx->r4)));   // (native override: the original is game::orig::select_page_list_input)
}

extern "C" void func_80137B6C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::gea_move_hold_pair_toward_ropes(lift_arg<P<void>>(ctx->r4), lift_arg<P<void>>(ctx->r5), lift_arg<s32>(ctx->r6));   // (native override: the original is game::orig::move_hold_pair_toward_ropes)
}

extern "C" void func_80137C28(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::ssd_toggle_select_page_list(lift_arg<s32>(ctx->r4));   // (native override: the original is game::orig::toggle_select_page_list)
}

extern "C" void func_80137D84(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::chs_clamp_record_counts(lift_arg<P<void>>(ctx->r4));   // (native override: the original is game::orig::clamp_record_counts)
}

extern "C" void func_80137D90(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = (gpr)(int64_t)(s32)native::glc_tag_man_may_roam(lift_arg<P<void>>(ctx->r4));   // (native override: the original is game::orig::tag_man_may_roam)
}

extern "C" void func_80137E40(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::gwm_set_up_rumble_slots();   // (native override: the original is game::orig::set_up_rumble_slots)
}

extern "C" void func_80137E74(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::wrs_tag_man_must_return(lift_arg<s32>(ctx->r4)));   // (native override: the original is game::orig::tag_man_must_return)
}

extern "C" void func_80137F24(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::wrs_count_tag_man_out_of_place(lift_arg<P<void>>(ctx->r4));   // (native override: the original is game::orig::count_tag_man_out_of_place)
}

extern "C" void func_80137F84(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::sh_count_legal_man_time(lift_arg<P<void>>(ctx->r4));   // (native override: the original is game::orig::count_legal_man_time)
}

extern "C" void func_80137FD0(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::phys_mark_tag_man_apron_bits(lift_arg<P<void>>(ctx->r4));   // (native override: the original is game::orig::mark_tag_man_apron_bits)
}

extern "C" void func_801380F8(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::pmc_try_tag_corner_wait(lift_arg<P<void>>(ctx->r4)));   // (native override: the original is game::orig::try_tag_corner_wait)
}

extern "C" void func_801381E0(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::phys_at_own_tag_corner(lift_arg<P<void>>(ctx->r4)));   // (native override: the original is game::orig::at_own_tag_corner)
}

extern "C" void func_801382BC(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::gam_try_corner_tag(lift_arg<P<void>>(ctx->r4)));   // (native override: the original is game::orig::try_corner_tag)
}

extern "C" void func_80138360(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::ssd_story_match_rating());   // (native override: the original is game::orig::story_match_rating)
}

extern "C" void func_801384A0(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::core_bodies_within_range(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5)));   // (native override: the original is game::orig::bodies_within_range)
}

extern "C" void func_801384E4(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::phys_set_corner_tag_states(lift_arg<P<void>>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<s32>(ctx->r6));   // (native override: the original is game::orig::set_corner_tag_states)
}

extern "C" void func_80138588(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::gcf_wrestler_state_149_tag_corner_wait(lift_arg<P<void>>(ctx->r4));   // (native override: the original is game::orig::wrestler_state_149_tag_corner_wait)
}

extern "C" void func_801386E0(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::gam_run_page_dialog(lift_arg<P<void>>(ctx->r4)));   // (native override: the original is game::orig::run_page_dialog)
}

extern "C" void func_8013874C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::teams_tagged_in(lift_arg<P<void>>(ctx->r4));   // (native override: the original is game::orig::wrestler_state_147_tagged_in_at_corner)
}

extern "C" void func_801388B0(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::sls_wrestler_state_148_tagging_out_at_corner(lift_arg<P<void>>(ctx->r4));   // (native override: the original is game::orig::wrestler_state_148_tagging_out_at_corner)
}

extern "C" void func_801388D0(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::sh_empty_801388D0();   // (native override: the original is game::orig::empty_801388D0)
}

extern "C" void func_801388E0(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::htm_init_menu_widgets();   // (native override: the original is game::orig::init_menu_widgets)
}

extern "C" void func_80138994(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::gea_hand_over_legal_man(lift_arg<P<void>>(ctx->r4));   // (native override: the original is game::orig::hand_over_legal_man)
}

extern "C" void func_80138B14(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::pmc_non_legal_man_free_to_act(lift_arg<s32>(ctx->r4)));   // (native override: the original is game::orig::non_legal_man_free_to_act)
}

extern "C" void func_80138BE0(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = (gpr)(int64_t)(s32)native::brc_tag_man_entry_check(lift_arg<P<void>>(ctx->r4));   // (native override: the original is game::orig::tag_man_entry_check)
}

extern "C" void func_80138C54(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = (gpr)(int64_t)(s32)native::glc_non_legal_man_already_in_ring(lift_arg<P<void>>(ctx->r4));   // (native override: the original is game::orig::non_legal_man_already_in_ring)
}

extern "C" void func_80138CC0(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::gea_free_menu_widgets();   // (native override: the original is game::orig::free_menu_widgets)
}

extern "C" void func_80138D10(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::maf_fill_results_table_stats();   // (native override: the original is game::orig::fill_results_table_stats)
}

extern "C" void func_80138D40(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::chs_retarget_from_paired_man(lift_arg<P<void>>(ctx->r4));   // (native override: the original is game::orig::retarget_from_paired_man)
}

extern "C" void func_80138E10(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::gea_any_menu_widget_shown());   // (native override: the original is game::orig::any_menu_widget_shown)
}

extern "C" void func_80138E30(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::gta_tick_clock(lift_arg<P<void>>(ctx->r4), lift_arg<s32>(ctx->r5)));   // (native override: the original is game::orig::tick_clock)
}

extern "C" void func_80138E80(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::sh_set_clock(lift_arg<P<void>>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<s32>(ctx->r6));   // (native override: the original is game::orig::set_clock)
}

extern "C" void func_80138E90(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::awa_mark_dive_at_lying_man(lift_arg<P<void>>(ctx->r4)));   // (native override: the original is game::orig::mark_dive_at_lying_man)
}

extern "C" void func_80138EF8(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::awa_wait_menu_widgets_gone());   // (native override: the original is game::orig::wait_menu_widgets_gone)
}

extern "C" void func_80138F54(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::gce_start_dive_flight(lift_arg<P<void>>(ctx->r4), lift_arg<s32>(ctx->r5));   // (native override: the original is game::orig::start_dive_flight)
}

extern "C" void func_80138FBC(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::pmc_set_card_rows_y(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5)));   // (native override: the original is game::orig::set_card_rows_y)
}

extern "C" void func_80138FD8(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::mn_widgets_closing());   // (native override: the original is game::orig::widgets_closing)
}

extern "C" void func_80138FE8(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::mn_set_widget_close_frames(lift_arg<s32>(ctx->r4));   // (native override: the original is game::orig::set_widget_close_frames)
}

extern "C" void func_80138FF4(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::brc_flip_widget_pool();   // (native override: the original is game::orig::flip_widget_pool)
}

extern "C" void func_801390A8(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::gla_make_picture_widget(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<s32>(ctx->r6), lift_arg<s32>(ctx->r7), lift_arg<s32>((u32)*P<u32>((u32)ctx->r29 + 16)), lift_arg<s32>((u32)*P<u32>((u32)ctx->r29 + 20)), lift_arg<u16>((u32)*P<u32>((u32)ctx->r29 + 24)), lift_arg<u16>((u32)*P<u32>((u32)ctx->r29 + 28)), lift_arg<s32>((u32)*P<u32>((u32)ctx->r29 + 32)), lift_arg<s32>((u32)*P<u32>((u32)ctx->r29 + 36)), lift_arg<s32>((u32)*P<u32>((u32)ctx->r29 + 40)));   // (native override: the original is game::orig::make_picture_widget)
}

extern "C" void func_801390AC(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::menu_count_card_matches());   // (native override: the original is game::orig::count_card_matches)
}

extern "C" void func_801390FC(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::menu_first_unplayed_card_match(lift_arg<s32>(ctx->r4)));   // (native override: the original is game::orig::first_unplayed_card_match)
}

extern "C" void func_8013913C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::menu_set_current_card_match(lift_arg<s32>(ctx->r4));   // (native override: the original is game::orig::set_current_card_match)
}

extern "C" void func_801391B0(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::chs_select_card_match(lift_arg<s32>(ctx->r4)));   // (native override: the original is game::orig::select_card_match)
}

extern "C" void func_8013922C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::chs_clear_card(lift_arg<s32>(ctx->r4));   // (native override: the original is game::orig::clear_card)
}

extern "C" void func_801392F0(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::gea_init_card_page());   // (native override: the original is game::orig::init_card_page)
}

extern "C" void func_801394BC(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::brc_choose_belt_and_go_to_select(lift_arg<u32>(ctx->r4)));   // (native override: the original is game::orig::choose_belt_and_go_to_select)
}

extern "C" void func_80139554(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::wr_record_card_match_result(lift_arg<s32>(ctx->r4));   // (native override: the original is game::orig::record_card_match_result)
}

extern "C" void func_80139608(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::awa_set_card_page_buttons();   // (native override: the original is game::orig::set_card_page_buttons)
}

extern "C" void func_801396C8(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::chs_update_card_audience();   // (native override: the original is game::orig::update_card_audience)
}

extern "C" void func_8013977C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::lkd_award_match_money(lift_arg<s32>(ctx->r4)));   // (native override: the original is game::orig::award_match_money)
}

extern "C" void func_8013998C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::wr_match_money_earned());   // (native override: the original is game::orig::match_money_earned)
}

extern "C" void func_801399B0(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::maf_step_dive_flight(lift_arg<P<void>>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<s32>(ctx->r6));   // (native override: the original is game::orig::step_dive_flight)
}

extern "C" void func_80139A44(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::pmc_return_to_card_after_match(lift_arg<s32>(ctx->r4)));   // (native override: the original is game::orig::return_to_card_after_match)
}

extern "C" void func_80139B48(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::tfs_set_card_progress_buttons();   // (native override: the original is game::orig::set_card_progress_buttons)
}

extern "C" void func_80139B90(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::gla_make_picture_part_widget(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<s32>(ctx->r6), lift_arg<s32>(ctx->r7), lift_arg<s32>((u32)*P<u32>((u32)ctx->r29 + 16)), lift_arg<s32>((u32)*P<u32>((u32)ctx->r29 + 20)), lift_arg<u16>((u32)*P<u32>((u32)ctx->r29 + 24)), lift_arg<u16>((u32)*P<u32>((u32)ctx->r29 + 28)), lift_arg<s32>((u32)*P<u32>((u32)ctx->r29 + 32)), lift_arg<s32>((u32)*P<u32>((u32)ctx->r29 + 36)), lift_arg<s32>((u32)*P<u32>((u32)ctx->r29 + 40)), lift_arg<s32>((u32)*P<u32>((u32)ctx->r29 + 44)), lift_arg<s32>((u32)*P<u32>((u32)ctx->r29 + 48)), lift_arg<s32>((u32)*P<u32>((u32)ctx->r29 + 52)), lift_arg<s32>((u32)*P<u32>((u32)ctx->r29 + 56)));   // (native override: the original is game::orig::make_picture_part_widget)
}

extern "C" void func_80139C28(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::pmc_place_card_rows(lift_arg<s32>(ctx->r4));   // (native override: the original is game::orig::place_card_rows)
}

extern "C" void func_80139D24(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = (gpr)(int64_t)(s32)native::wr_go_to_after_match_screen(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<s32>(ctx->r6));   // (native override: the original is game::orig::go_to_after_match_screen)
}

extern "C" void func_80139DCC(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::menu_new_card();   // (native override: the original is game::orig::new_card)
}

extern "C" void func_80139E1C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::chs_card_audience_level());   // (native override: the original is game::orig::card_audience_level)
}

extern "C" void func_80139E74(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::tfs_finish_dive(lift_arg<P<void>>(ctx->r4));   // (native override: the original is game::orig::finish_dive)
}

extern "C" void func_80139E90(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::caa_card_page_action(lift_arg<s32>(ctx->r4)));   // (native override: the original is game::orig::card_page_action)
}

extern "C" void func_80139F10(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::gcf_check_dive_contact(lift_arg<P<void>>(ctx->r4), lift_arg<P<void>>(ctx->r5), lift_arg<s32>(ctx->r6)));   // (native override: the original is game::orig::check_dive_contact)
}

extern "C" void func_8013A0A4(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::gce_card_page_edit_action(lift_arg<s32>(ctx->r4)));   // (native override: the original is game::orig::card_page_edit_action)
}

extern "C" void func_8013A1A4(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = (gpr)(int64_t)(s32)native::glc_man_meets_dive(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5));   // (native override: the original is game::orig::man_meets_dive)
}

extern "C" void func_8013A2F0(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::htm_dive_lands_on_man(lift_arg<P<void>>(ctx->r4), lift_arg<P<void>>(ctx->r5));   // (native override: the original is game::orig::dive_lands_on_man)
}

extern "C" void func_8013A63C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::glc_check_dive_reach_contact(lift_arg<P<void>>(ctx->r4), lift_arg<s32>(ctx->r5));   // (native override: the original is game::orig::check_dive_reach_contact)
}

extern "C" void func_8013A690(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::cfg_make_backdrop_widget(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<s32>(ctx->r6), lift_arg<s32>(ctx->r7));   // (native override: the original is game::orig::make_backdrop_widget)
}

extern "C" void func_8013A738(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::gcf_pick_turnbuckle_move(lift_arg<P<void>>(ctx->r4), lift_arg<P<void>>(ctx->r5)));   // (native override: the original is game::orig::pick_turnbuckle_move)
}

extern "C" void func_8013A8B0(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::ama_card_page_run());   // (native override: the original is game::orig::card_page_run)
}

extern "C" void func_8013A9D4(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::glb_wrestler_state_10_up_on_turnbuckle(lift_arg<s32>(ctx->r4));   // (native override: the original is game::orig::wrestler_state_10_up_on_turnbuckle)
}

extern "C" void func_8013AA48(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::ssd_start_card_match(lift_arg<s32>(ctx->r4)));   // (native override: the original is game::orig::start_card_match)
}

extern "C" void func_8013AB54(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::gwm_make_text_widget(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<s32>(ctx->r6), lift_arg<s32>(ctx->r7), lift_arg<s32>((u32)*P<u32>((u32)ctx->r29 + 16)), lift_arg<s32>((u32)*P<u32>((u32)ctx->r29 + 20)), lift_arg<s32>((u32)*P<u32>((u32)ctx->r29 + 24)), lift_arg<u32>((u32)*P<u32>((u32)ctx->r29 + 28)), lift_arg<s32>((u32)*P<u32>((u32)ctx->r29 + 32)), lift_arg<s32>((u32)*P<u32>((u32)ctx->r29 + 36))));   // (native override: the original is game::orig::make_text_widget)
}

extern "C" void func_8013ABD0(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::maf_store_card_match());   // (native override: the original is game::orig::store_card_match)
}

extern "C" void func_8013AE64(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::pmc_lacks_ability_2(lift_arg<s32>(ctx->r4)));   // (native override: the original is game::orig::lacks_ability_2)
}

extern "C" void func_8013AF04(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::glc_byte_list_matches_pair(lift_arg<P<void>>(ctx->r4), lift_arg<P<void>>(ctx->r5)));   // (native override: the original is game::orig::byte_list_matches_pair)
}

extern "C" void func_8013AF70(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::glc_make_symbol_text_widget(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<s32>(ctx->r6), lift_arg<s32>(ctx->r7), lift_arg<s32>((u32)*P<u32>((u32)ctx->r29 + 16)), lift_arg<s32>((u32)*P<u32>((u32)ctx->r29 + 20)), lift_arg<s32>((u32)*P<u32>((u32)ctx->r29 + 24)), lift_arg<s32>((u32)*P<u32>((u32)ctx->r29 + 28)), lift_arg<s32>((u32)*P<u32>((u32)ctx->r29 + 32)));   // (native override: the original is game::orig::make_symbol_text_widget)
}

extern "C" void func_8013B034(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::chs_text_reaches_width(lift_arg<s32>(ctx->r4), lift_arg<P<u8>>(ctx->r5)));   // (native override: the original is game::orig::text_reaches_width)
}

extern "C" void func_8013B09C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::sh_always_minus_one_8013B09C());   // (native override: the original is game::orig::always_minus_one_8013B09C)
}

extern "C" void func_8013B0A4(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<P<u8>>(native::wr_find_special_match_entry(lift_arg<s32>(ctx->r4)));   // (native override: the original is game::orig::find_special_match_entry)
}

extern "C" void func_8013B0B4(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::teams_outside_dive(lift_arg<P<void>>(ctx->r4), lift_arg<s32>(ctx->r6));   // (native override: the original is game::orig::wrestler_state_114_outside_dive)
}

extern "C" void func_8013B0D8(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::gla_make_text_and_picture_widget(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<s32>(ctx->r6), lift_arg<s32>(ctx->r7), lift_arg<s32>((u32)*P<u32>((u32)ctx->r29 + 16)), lift_arg<s32>((u32)*P<u32>((u32)ctx->r29 + 20)), lift_arg<s32>((u32)*P<u32>((u32)ctx->r29 + 24)), lift_arg<u32>((u32)*P<u32>((u32)ctx->r29 + 28)), lift_arg<s32>((u32)*P<u32>((u32)ctx->r29 + 32)), lift_arg<s32>((u32)*P<u32>((u32)ctx->r29 + 36)), lift_arg<s32>((u32)*P<u32>((u32)ctx->r29 + 40)), lift_arg<s32>((u32)*P<u32>((u32)ctx->r29 + 44)), lift_arg<u16>((u32)*P<u32>((u32)ctx->r29 + 48)), lift_arg<u16>((u32)*P<u32>((u32)ctx->r29 + 52)), lift_arg<s32>((u32)*P<u32>((u32)ctx->r29 + 56)), lift_arg<s32>((u32)*P<u32>((u32)ctx->r29 + 60)));   // (native override: the original is game::orig::make_text_and_picture_widget)
}

extern "C" void func_8013B0E4(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::wr_special_match_entry_for_slot_0());   // (native override: the original is game::orig::special_match_entry_for_slot_0)
}

extern "C" void func_8013B14C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::agm_start_special_superstar_match(lift_arg<s32>(ctx->r4)));   // (native override: the original is game::orig::start_special_superstar_match)
}

extern "C" void func_8013B34C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::gcf_wrestler_state_115_116_rope_dive_at_lying_man(lift_arg<P<void>>(ctx->r4), lift_arg<s32>(ctx->r6));   // (native override: the original is game::orig::wrestler_state_115_116_rope_dive_at_lying_man)
}

extern "C" void func_8013B44C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::wr_reload_titles();   // (native override: the original is game::orig::reload_titles)
}

extern "C" void func_8013B478(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::hfs_title_state(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5)));   // (native override: the original is game::orig::title_state)
}

extern "C" void func_8013B538(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::gcf_wrestler_state_117_118_192_dive_at_man_outside(lift_arg<P<void>>(ctx->r4), lift_arg<s32>(ctx->r6));   // (native override: the original is game::orig::wrestler_state_117_118_192_dive_at_man_outside)
}

extern "C" void func_8013B57C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::sh_empty_8013B57C();   // (native override: the original is game::orig::empty_8013B57C)
}

extern "C" void func_8013B584(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::ctrl_set_title_page_buttons(lift_arg<s32>(ctx->r4));   // (native override: the original is game::orig::set_title_page_buttons)
}

extern "C" void func_8013B5F8(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::lkd_layout_title_page_rows(lift_arg<s32>(ctx->r4)));   // (native override: the original is game::orig::layout_title_page_rows)
}

extern "C" void func_8013B704(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::gcf_wrestler_state_119_springboard_attack(lift_arg<P<void>>(ctx->r4), lift_arg<s32>(ctx->r6));   // (native override: the original is game::orig::wrestler_state_119_springboard_attack)
}

extern "C" void func_8013B884(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::glc_pick_a_at_ropes_move(lift_arg<s32>(ctx->r4), lift_arg<P<void>>(ctx->r5)));   // (native override: the original is game::orig::pick_a_at_ropes_move)
}

extern "C" void func_8013B988(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::wr_set_match_title_from_label(lift_arg<s32>(ctx->r4)));   // (native override: the original is game::orig::set_match_title_from_label)
}

extern "C" void func_8013B9E0(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::gcf_wrestler_state_120_springboard_attack_b(lift_arg<P<void>>(ctx->r4), lift_arg<s32>(ctx->r6));   // (native override: the original is game::orig::wrestler_state_120_springboard_attack_b)
}

extern "C" void func_8013BA00(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::wr_continue_without_title());   // (native override: the original is game::orig::continue_without_title)
}

extern "C" void func_8013BA38(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::wr_vacate_current_title();   // (native override: the original is game::orig::vacate_current_title)
}

extern "C" void func_8013BABC(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::gla_title_history_action(lift_arg<s32>(ctx->r4)));   // (native override: the original is game::orig::title_history_action)
}

extern "C" void func_8013BB54(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::gwm_make_shaded_box_widget(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<s32>(ctx->r6), lift_arg<s32>(ctx->r7), lift_arg<s32>((u32)*P<u32>((u32)ctx->r29 + 16)), lift_arg<s32>((u32)*P<u32>((u32)ctx->r29 + 20)), lift_arg<P<void>>((u32)*P<u32>((u32)ctx->r29 + 24)), lift_arg<s32>((u32)*P<u32>((u32)ctx->r29 + 28)), lift_arg<s32>((u32)*P<u32>((u32)ctx->r29 + 32)));   // (native override: the original is game::orig::make_shaded_box_widget)
}

extern "C" void func_8013BB78(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::teams_dive_over_ropes(lift_arg<P<void>>(ctx->r4), lift_arg<s32>(ctx->r6));   // (native override: the original is game::orig::wrestler_state_113_dive_over_ropes)
}

extern "C" void func_8013BE70(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::gwm_wrestler_state_207_dive_off_cage_wall(lift_arg<P<void>>(ctx->r4), lift_arg<s32>(ctx->r6));   // (native override: the original is game::orig::wrestler_state_207_dive_off_cage_wall)
}

extern "C" void func_8013C164(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::glb_wrestler_state_121_125_dive_from_turnbuckle(lift_arg<P<void>>(ctx->r4));   // (native override: the original is game::orig::wrestler_state_121_125_dive_from_turnbuckle)
}

extern "C" void func_8013C174(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::wr_pick_title_reign_entry(lift_arg<s32>(ctx->r4)));   // (native override: the original is game::orig::pick_title_reign_entry)
}

extern "C" void func_8013C200(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::sls_store_title_reign_edit();   // (native override: the original is game::orig::store_title_reign_edit)
}

extern "C" void func_8013C30C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::tfs_set_data_page_tab_rows(lift_arg<s32>(ctx->r4));   // (native override: the original is game::orig::set_data_page_tab_rows)
}

extern "C" void func_8013C400(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::tfs_show_data_page_title_panels());   // (native override: the original is game::orig::show_data_page_title_panels)
}

extern "C" void func_8013C4B4(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::gwm_make_path_widget(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<s32>(ctx->r6), lift_arg<P<s32>>(ctx->r7), lift_arg<P<void>>((u32)*P<u32>((u32)ctx->r29 + 16)), lift_arg<s32>((u32)*P<u32>((u32)ctx->r29 + 20)), lift_arg<s32>((u32)*P<u32>((u32)ctx->r29 + 24)), lift_arg<s32>((u32)*P<u32>((u32)ctx->r29 + 28)));   // (native override: the original is game::orig::make_path_widget)
}

extern "C" void func_8013C4D4(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::brc_show_data_page_panels_tab_1());   // (native override: the original is game::orig::show_data_page_panels_tab_1)
}

extern "C" void func_8013C80C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = (gpr)(int64_t)(s32)native::qcs_show_data_page_tab_2_list();   // (native override: the original is game::orig::show_data_page_tab_2_list)
}

extern "C" void func_8013C88C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::brc_show_data_page_card_list());   // (native override: the original is game::orig::show_data_page_card_list)
}

extern "C" void func_8013C91C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = (gpr)(int64_t)(s32)native::gta_switch_data_page_tab(lift_arg<s32>(ctx->r4));   // (native override: the original is game::orig::switch_data_page_tab)
}

extern "C" void func_8013C98C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::ssd_copy_superstar_data(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5));   // (native override: the original is game::orig::copy_superstar_data)
}

extern "C" void func_8013CA58(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::cfg_make_title_bar_widgets(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<s32>(ctx->r6), lift_arg<s32>(ctx->r7), lift_arg<s32>((u32)*P<u32>((u32)ctx->r29 + 16)), lift_arg<u16>((u32)*P<u32>((u32)ctx->r29 + 20)), lift_arg<u16>((u32)*P<u32>((u32)ctx->r29 + 24)), lift_arg<s32>((u32)*P<u32>((u32)ctx->r29 + 28)), lift_arg<u32>((u32)*P<u32>((u32)ctx->r29 + 32)), lift_arg<u16>((u32)*P<u32>((u32)ctx->r29 + 36)), lift_arg<u16>((u32)*P<u32>((u32)ctx->r29 + 40)));   // (native override: the original is game::orig::make_title_bar_widgets)
}

extern "C" void func_8013CAE4(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::agm_copy_or_swap_edit_superstars(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<s32>(ctx->r6));   // (native override: the original is game::orig::copy_or_swap_edit_superstars)
}

extern "C" void func_8013CAF0(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::core_read_ability_fields_from_file(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5));   // (native override: the original is game::orig::read_ability_fields_from_file)
}

extern "C" void func_8013CB38(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::wh_unpack_moveset_entry(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5));   // (native override: the original is game::orig::unpack_moveset_entry)
}

extern "C" void func_8013CB60(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::wh_load_file_and_unpack_slot_moveset(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<s32>(ctx->r6));   // (native override: the original is game::orig::load_file_and_unpack_slot_moveset)
}

extern "C" void func_8013CC1C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::mn_data_page_leave_code());   // (native override: the original is game::orig::data_page_leave_code)
}

extern "C" void func_8013CC3C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::brc_copy_or_swap_titles(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<s32>(ctx->r6));   // (native override: the original is game::orig::copy_or_swap_titles)
}

extern "C" void func_8013CD50(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::wr_erase_title(lift_arg<s32>(ctx->r4)));   // (native override: the original is game::orig::erase_title)
}

extern "C" void func_8013CDC0(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::lkd_data_page_action(lift_arg<s32>(ctx->r4)));   // (native override: the original is game::orig::data_page_action)
}

extern "C" void func_8013D534(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::cfg_make_picture_widget_own_size(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<s32>(ctx->r6), lift_arg<s32>(ctx->r7), lift_arg<u16>((u32)*P<u32>((u32)ctx->r29 + 16)), lift_arg<u16>((u32)*P<u32>((u32)ctx->r29 + 20)), lift_arg<s32>((u32)*P<u32>((u32)ctx->r29 + 24)));   // (native override: the original is game::orig::make_picture_widget_own_size)
}

extern "C" void func_8013D5A0(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::gcf_refresh_data_page(lift_arg<s32>(ctx->r4)));   // (native override: the original is game::orig::refresh_data_page)
}

extern "C" void func_8013D630(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::gam_try_a_at_ropes(lift_arg<P<void>>(ctx->r4)));   // (native override: the original is game::orig::try_a_at_ropes)
}

extern "C" void func_8013D8BC(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::ama_try_turn_apron_corner(lift_arg<P<void>>(ctx->r4)));   // (native override: the original is game::orig::try_turn_apron_corner)
}

extern "C" void func_8013D8BC_ovl_c(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::ovl_mask_bit_allowed(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5)));   // (native override: the original is game::orig::mask_bit_allowed)
}

extern "C" void func_8013D8F0(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::ama_fill_screen_14_rows(lift_arg<s32>(ctx->r4)));   // (native override: the original is game::orig::fill_screen_14_rows)
}

extern "C" void func_8013D9FC(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::phys_apron_walk_not_blocked(lift_arg<s32>(ctx->r4)));   // (native override: the original is game::orig::apron_walk_not_blocked)
}

extern "C" void func_8013DA18(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::gta_init_menu_screen_14();   // (native override: the original is game::orig::init_menu_screen_14)
}

extern "C" void func_8013DA8C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::gce_try_c_up_at_ropes(lift_arg<P<void>>(ctx->r4)));   // (native override: the original is game::orig::try_c_up_at_ropes)
}

extern "C" void func_8013DAB4(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::agm_screen_14_run());   // (native override: the original is game::orig::screen_14_run)
}

extern "C" void func_8013DBD0(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<u32>(native::chs_days_in_month(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5)));   // (native override: the original is game::orig::days_in_month)
}

extern "C" void func_8013DC74(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::agm_field_value_pointer(lift_arg<s32>(ctx->r4)));   // (native override: the original is game::orig::field_value_pointer)
}

extern "C" void func_8013DCA4(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::cfg_make_slanted_bar_widget(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<s32>(ctx->r6), lift_arg<s32>(ctx->r7), lift_arg<u8>((u32)*P<u32>((u32)ctx->r29 + 16)));   // (native override: the original is game::orig::make_slanted_bar_widget)
}

extern "C" void func_8013DD9C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<u32>(native::sh_field_kind(lift_arg<s32>(ctx->r4)));   // (native override: the original is game::orig::field_kind)
}

extern "C" void func_8013DDB8(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<u32>(native::sh_field_max_length(lift_arg<s32>(ctx->r4)));   // (native override: the original is game::orig::field_max_length)
}

extern "C" void func_8013DDD4(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<u32>(native::sh_field_extra(lift_arg<s32>(ctx->r4)));   // (native override: the original is game::orig::field_extra)
}

extern "C" void func_8013DDF0(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::hfs_keyboard_key_place(lift_arg<P<void>>(ctx->r4));   // (native override: the original is game::orig::keyboard_key_place)
}

extern "C" void func_8013DEE4(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::htm_make_field_text(lift_arg<s32>(ctx->r4)));   // (native override: the original is game::orig::make_field_text)
}

extern "C" void func_8013E054(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::maf_make_small_slanted_bar_widget(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<s32>(ctx->r6), lift_arg<s32>(ctx->r7));   // (native override: the original is game::orig::make_small_slanted_bar_widget)
}

extern "C" void func_8013E108(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::ssd_try_c_down_run(lift_arg<P<void>>(ctx->r4)));   // (native override: the original is game::orig::try_c_down_run)
}

extern "C" void func_8013E280(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::gam_try_climb_turnbuckle(lift_arg<P<void>>(ctx->r4)));   // (native override: the original is game::orig::try_climb_turnbuckle)
}

extern "C" void func_8013E30C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::gwm_make_marker_row_widget(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<s32>(ctx->r6), lift_arg<s32>(ctx->r7), lift_arg<s32>((u32)*P<u32>((u32)ctx->r29 + 16)), lift_arg<s32>((u32)*P<u32>((u32)ctx->r29 + 20)), lift_arg<s32>((u32)*P<u32>((u32)ctx->r29 + 24)));   // (native override: the original is game::orig::make_marker_row_widget)
}

extern "C" void func_8013E384(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::mn_keyboard_key_label(lift_arg<s32>(ctx->r4)));   // (native override: the original is game::orig::keyboard_key_label)
}

extern "C" void func_8013E3CC(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::eng_place_key_cursor_on_char();   // (native override: the original is game::orig::place_key_cursor_on_char)
}

extern "C" void func_8013E47C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::awa_keyboard_char_at_cursor());   // (native override: the original is game::orig::keyboard_char_at_cursor)
}

extern "C" void func_8013E4C4(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::glc_try_b_strike(lift_arg<P<void>>(ctx->r4)));   // (native override: the original is game::orig::try_b_strike)
}

extern "C" void func_8013E500(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::sh_release_field_text(lift_arg<s32>(ctx->r4));   // (native override: the original is game::orig::release_field_text)
}

extern "C" void func_8013E51C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::ama_layout_keyboard_rows();   // (native override: the original is game::orig::layout_keyboard_rows)
}

extern "C" void func_8013E6C0(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::ama_start_apron_attack(lift_arg<P<void>>(ctx->r4));   // (native override: the original is game::orig::start_apron_attack)
}

extern "C" void func_8013E6C4(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::sls_update_keyboard_value();   // (native override: the original is game::orig::update_keyboard_value)
}

extern "C" void func_8013E798(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::sls_try_a_button_action(lift_arg<P<void>>(ctx->r4)));   // (native override: the original is game::orig::try_a_button_action)
}

extern "C" void func_8013E7D8(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::cfg_make_quad_row_widget(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<s32>(ctx->r6), lift_arg<s32>(ctx->r7), lift_arg<s32>((u32)*P<u32>((u32)ctx->r29 + 16)), lift_arg<s32>((u32)*P<u32>((u32)ctx->r29 + 20)), lift_arg<s32>((u32)*P<u32>((u32)ctx->r29 + 24)));   // (native override: the original is game::orig::make_quad_row_widget)
}

extern "C" void func_8013E86C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::menu_wrap_calendar_cursor(lift_arg<s32>(ctx->r4));   // (native override: the original is game::orig::wrap_calendar_cursor)
}

extern "C" void func_8013E870(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::glc_start_ground_grapple(lift_arg<P<void>>(ctx->r4), lift_arg<P<void>>(ctx->r5), lift_arg<s32>(ctx->r6)));   // (native override: the original is game::orig::start_ground_grapple)
}

extern "C" void func_8013E924(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::menu_keyboard_cursor_from_value();   // (native override: the original is game::orig::keyboard_cursor_from_value)
}

extern "C" void func_8013E9B4(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::qcs_commit_measure_entry();   // (native override: the original is game::orig::commit_measure_entry)
}

extern "C" void func_8013E9C4(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::gea_try_r_button_action(lift_arg<P<void>>(ctx->r4)));   // (native override: the original is game::orig::try_r_button_action)
}

extern "C" void func_8013EAD4(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::pmc_keyboard_insert_char();   // (native override: the original is game::orig::keyboard_insert_char)
}

extern "C" void func_8013EB58(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = (gpr)(int64_t)(s32)native::gwm_try_l_button_action(lift_arg<P<void>>(ctx->r4));   // (native override: the original is game::orig::try_l_button_action)
}

extern "C" void func_8013EB98(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::awa_keyboard_backspace();   // (native override: the original is game::orig::keyboard_backspace)
}

extern "C" void func_8013EC58(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::chs_keyboard_delete_char();   // (native override: the original is game::orig::keyboard_delete_char)
}

extern "C" void func_8013EC90(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::gla_make_panel_widget(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<s32>(ctx->r6), lift_arg<s32>(ctx->r7), lift_arg<s32>((u32)*P<u32>((u32)ctx->r29 + 16)), lift_arg<s32>((u32)*P<u32>((u32)ctx->r29 + 20)), lift_arg<s32>((u32)*P<u32>((u32)ctx->r29 + 24)), lift_arg<s32>((u32)*P<u32>((u32)ctx->r29 + 28)), lift_arg<s32>((u32)*P<u32>((u32)ctx->r29 + 32)));   // (native override: the original is game::orig::make_panel_widget)
}

extern "C" void func_8013ECF0(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::core_keyboard_can_step_right());   // (native override: the original is game::orig::keyboard_can_step_right)
}

extern "C" void func_8013ED40(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::eng_load_field_into_keyboard(lift_arg<s32>(ctx->r4));   // (native override: the original is game::orig::load_field_into_keyboard)
}

extern "C" void func_8013EDB0(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::qcs_text_is_not_blank(lift_arg<P<u8>>(ctx->r4)));   // (native override: the original is game::orig::text_is_not_blank)
}

extern "C" void func_8013EE00(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::gce_try_c_left_action(lift_arg<P<void>>(ctx->r4)));   // (native override: the original is game::orig::try_c_left_action)
}

extern "C" void func_8013EE04(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::gcf_field_entry_done(lift_arg<s32>(ctx->r4)));   // (native override: the original is game::orig::field_entry_done)
}

extern "C" void func_8013F064(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = (gpr)(int64_t)(s32)native::pmc_field_entry_cancelled();   // (native override: the original is game::orig::field_entry_cancelled)
}

extern "C" void func_8013F0F0(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::ctrl_keyboard_cursor_to_buttons(lift_arg<s32>(ctx->r4));   // (native override: the original is game::orig::keyboard_cursor_to_buttons)
}

extern "C" void func_8013F18C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = (gpr)(int64_t)(s32)native::gwm_keyboard_button_column_input(lift_arg<s32>(ctx->r4));   // (native override: the original is game::orig::keyboard_button_column_input)
}

extern "C" void func_8013F2B4(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::gwm_try_tag_partner_save(lift_arg<P<void>>(ctx->r4)));   // (native override: the original is game::orig::try_tag_partner_save)
}

extern "C" void func_8013F450(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::brc_rules_page_run());   // (native override: the original is game::orig::rules_page_run)
}

extern "C" void func_8013F538(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::awa_try_taunt(lift_arg<P<void>>(ctx->r4)));   // (native override: the original is game::orig::try_taunt)
}

extern "C" void func_8013F53C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::gwm_make_outline_widget(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<s32>(ctx->r6), lift_arg<s32>(ctx->r7), lift_arg<s32>((u32)*P<u32>((u32)ctx->r29 + 16)), lift_arg<s32>((u32)*P<u32>((u32)ctx->r29 + 20)), lift_arg<s32>((u32)*P<u32>((u32)ctx->r29 + 24)), lift_arg<u32>((u32)*P<u32>((u32)ctx->r29 + 28)), lift_arg<s32>((u32)*P<u32>((u32)ctx->r29 + 32)), lift_arg<s32>((u32)*P<u32>((u32)ctx->r29 + 36)));   // (native override: the original is game::orig::make_outline_widget)
}

extern "C" void func_8013F584(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::htm_options_page_run());   // (native override: the original is game::orig::options_page_run)
}

extern "C" void func_8013F5D4(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::wh_try_c_up_tag(lift_arg<P<void>>(ctx->r4)));   // (native override: the original is game::orig::try_c_up_tag)
}

extern "C" void func_8013F60C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::ssd_try_mount_ladder(lift_arg<P<void>>(ctx->r4)));   // (native override: the original is game::orig::try_mount_ladder)
}

extern "C" void func_8013F7F0(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::wh_drop_special_with_z(lift_arg<P<void>>(ctx->r4), lift_arg<s32>(ctx->r5));   // (native override: the original is game::orig::drop_special_with_z)
}

extern "C" void func_8013F8C4(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::gla_keyboard_page_run());   // (native override: the original is game::orig::keyboard_page_run)
}

extern "C" void func_8013F8E4(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::phys_snap_to_apron_side(lift_arg<P<void>>(ctx->r4));   // (native override: the original is game::orig::snap_to_apron_side)
}

extern "C" void func_8013F9DC(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::gcf_wrestler_state_78_recovering(lift_arg<P<void>>(ctx->r4));   // (native override: the original is game::orig::wrestler_state_78_recovering)
}

extern "C" void func_8013FAC8(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::cfg_make_file_picture_widget(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<s32>(ctx->r6));   // (native override: the original is game::orig::make_file_picture_widget)
}

extern "C" void func_8013FBB8(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::gwm_wrestler_state_79_knocked_down(lift_arg<P<void>>(ctx->r4), lift_arg<s32>(ctx->r6), lift_arg<s32>(ctx->r7));   // (native override: the original is game::orig::wrestler_state_79_knocked_down)
}

extern "C" void func_8013FE48(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::tfs_end_knockdown_by_input(lift_arg<P<void>>(ctx->r4));   // (native override: the original is game::orig::end_knockdown_by_input)
}

extern "C" void func_80140000(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::pmc_sync_match_object_model(lift_arg<s32>(ctx->r4));   // (native override: the original is game::orig::sync_match_object_model)
}

extern "C" void func_8014000C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = (gpr)(int64_t)(s32)native::glc_init_results_page();   // (native override: the original is game::orig::init_results_page)
}

extern "C" void func_801400C4(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::wr_reset_match_object(lift_arg<s32>(ctx->r4));   // (native override: the original is game::orig::reset_match_object)
}

extern "C" void func_80140104(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::hfs_init_results_table_page(lift_arg<s32>(ctx->r4)));   // (native override: the original is game::orig::init_results_table_page)
}

extern "C" void func_8014012C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::gce_set_up_match_objects(lift_arg<s32>(ctx->r4));   // (native override: the original is game::orig::set_up_match_objects)
}

extern "C" void func_801401BC(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::maf_reveal_results_table_cell(lift_arg<u32>(ctx->r4));   // (native override: the original is game::orig::reveal_results_table_cell)
}

extern "C" void func_801404D8(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::wrs_results_table_page_run());   // (native override: the original is game::orig::results_table_page_run)
}

extern "C" void func_801404F4(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::gea_init_widget_root();   // (native override: the original is game::orig::init_widget_root)
}

extern "C" void func_8014056C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::mn_cursor_pick());   // (native override: the original is game::orig::cursor_pick)
}

extern "C" void func_80140590(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = (gpr)(int64_t)(s32)native::menu_cursor_pick_not_edit_buffer();   // (native override: the original is game::orig::cursor_pick_not_edit_buffer)
}

extern "C" void func_80140730(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::chs_load_widget_file_picture(lift_arg<P<void>>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<s32>(ctx->r6)));   // (native override: the original is game::orig::load_widget_file_picture)
}

extern "C" void func_801407C0(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::sh_empty_801407C0();   // (native override: the original is game::orig::empty_801407C0)
}

extern "C" void func_801407C8(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::glc_get_widget_picture(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<P<void>>(ctx->r6), lift_arg<s32>(ctx->r7));   // (native override: the original is game::orig::get_widget_picture)
}

extern "C" void func_80140918(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::sls_release_widget_picture(lift_arg<P<void>>(ctx->r4));   // (native override: the original is game::orig::release_widget_picture)
}

extern "C" void func_80140950(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::chs_show_edit_costume(lift_arg<s32>(ctx->r4));   // (native override: the original is game::orig::show_edit_costume)
}

extern "C" void func_801409B8(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::tfs_find_free_match_object());   // (native override: the original is game::orig::find_free_match_object)
}

extern "C" void func_801409D4(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::gwm_menu_widget_command(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<s32>(ctx->r6), lift_arg<s32>(ctx->r7), lift_arg<s32>((u32)*P<u32>((u32)ctx->r29 + 16)), lift_arg<s32>((u32)*P<u32>((u32)ctx->r29 + 20))));   // (native override: the original is game::orig::menu_widget_command)
}

extern "C" void func_801409E0(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::menu_set_model_costume_looks(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<s32>(ctx->r6));   // (native override: the original is game::orig::set_model_costume_looks)
}

extern "C" void func_80140A84(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::gce_move_match_objects();   // (native override: the original is game::orig::move_match_objects)
}

extern "C" void func_80140A90(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::gea_open_superstar_editor(lift_arg<s32>(ctx->r4)));   // (native override: the original is game::orig::open_superstar_editor)
}

extern "C" void func_80140D08(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::awa_free_superstar_editor();   // (native override: the original is game::orig::free_superstar_editor)
}

extern "C" void func_80140D48(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::caa_step_menu_widget(lift_arg<P<void>>(ctx->r4));   // (native override: the original is game::orig::step_menu_widget)
}

extern "C" void func_80140D98(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::gcf_superstar_editor_menu_action(lift_arg<s32>(ctx->r4)));   // (native override: the original is game::orig::superstar_editor_menu_action)
}

extern "C" void func_80140ED8(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::agm_step_menu_widgets();   // (native override: the original is game::orig::step_menu_widgets)
}

extern "C" void func_80140FB4(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::menu_widget_tree_command(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<s32>(ctx->r6), lift_arg<s32>(ctx->r7)));   // (native override: the original is game::orig::widget_tree_command)
}

extern "C" void func_80141034(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::glb_do_widget_command(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<s32>(ctx->r6), lift_arg<s32>(ctx->r7)));   // (native override: the original is game::orig::do_widget_command)
}

extern "C" void func_8014110C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::caa_edited_superstar_changed());   // (native override: the original is game::orig::edited_superstar_changed)
}

extern "C" void func_80141284(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::menu_set_list_row_position(lift_arg<P<void>>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<s32>(ctx->r6));   // (native override: the original is game::orig::set_list_row_position)
}

extern "C" void func_801412DC(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::menu_list_top_for_cursor(lift_arg<P<void>>(ctx->r4)));   // (native override: the original is game::orig::list_top_for_cursor)
}

extern "C" void func_8014130C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::maf_open_profile_page());   // (native override: the original is game::orig::open_profile_page)
}

extern "C" void func_80141520(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::brc_start_profile_preview(lift_arg<s32>(ctx->r4)));   // (native override: the original is game::orig::start_profile_preview)
}

extern "C" void func_801415C0(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::menu_stop_profile_preview();   // (native override: the original is game::orig::stop_profile_preview)
}

extern "C" void func_80141608(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::tfs_step_choice_list(lift_arg<s32>(ctx->r4), lift_arg<u32>(ctx->r5), lift_arg<s32>(ctx->r7));   // (native override: the original is game::orig::step_choice_list)
}

extern "C" void func_801416A0(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::gta_store_profile_page();   // (native override: the original is game::orig::store_profile_page)
}

extern "C" void func_8014175C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::gam_profile_page_run(lift_arg<s32>(ctx->r7)));   // (native override: the original is game::orig::profile_page_run)
}

extern "C" void func_80141880(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::cfg_release_held_object(lift_arg<P<void>>(ctx->r4), lift_arg<s32>(ctx->r5));   // (native override: the original is game::orig::release_held_object)
}

extern "C" void func_8014194C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::sls_open_field_editor(lift_arg<s32>(ctx->r4)));   // (native override: the original is game::orig::open_field_editor)
}

extern "C" void func_80141A78(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::mn_looks_part_entry(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5)));   // (native override: the original is game::orig::looks_part_entry)
}

extern "C" void func_80141AA0(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::mn_edited_part_choice(lift_arg<s32>(ctx->r4)));   // (native override: the original is game::orig::edited_part_choice)
}

extern "C" void func_80141AC8(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::mn_set_edited_part_choice(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5));   // (native override: the original is game::orig::set_edited_part_choice)
}

extern "C" void func_80141AFC(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::ui_colour_table_index(lift_arg<s32>(ctx->r4)));   // (native override: the original is game::orig::colour_table_index)
}

extern "C" void func_80141B30(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::mn_edited_part_13_byte_2());   // (native override: the original is game::orig::edited_part_13_byte_2)
}

extern "C" void func_80141B58(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::sls_edited_part_colours(lift_arg<s32>(ctx->r4), lift_arg<P<void>>(ctx->r5)));   // (native override: the original is game::orig::edited_part_colours)
}

extern "C" void func_80141C38(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::sls_set_edited_part_colours(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<s32>(ctx->r6));   // (native override: the original is game::orig::set_edited_part_colours)
}

extern "C" void func_80141D0C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::misc_set_model_part_choice(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5));   // (native override: the original is game::orig::set_model_part_choice)
}

extern "C" void func_80141D34(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::pmc_menu_widget_pointer(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5)));   // (native override: the original is game::orig::menu_widget_pointer)
}

extern "C" void func_80141D50(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::sls_set_model_part_colours(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<P<u8>>(ctx->r6));   // (native override: the original is game::orig::set_model_part_colours)
}

extern "C" void func_80141D70(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::gwm_knock_match_object(lift_arg<s32>(ctx->r4), lift_arg<u32>(ctx->r5), lift_arg<P<void>>(ctx->r6), lift_arg<s32>(ctx->r7));   // (native override: the original is game::orig::knock_match_object)
}

extern "C" void func_80141E30(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::menu_add_widget_child(lift_arg<P<s32>>(ctx->r4), lift_arg<s32>(ctx->r5));   // (native override: the original is game::orig::add_widget_child)
}

extern "C" void func_80141E64(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::menu_append_widget_sibling(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5)));   // (native override: the original is game::orig::append_widget_sibling)
}

extern "C" void func_80141E98(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::chs_make_widget_matrix(lift_arg<s32>(ctx->r4), __builtin_bit_cast(f32, (u32)ctx->r5), __builtin_bit_cast(f32, (u32)ctx->r6), __builtin_bit_cast(f32, (u32)ctx->r7), __builtin_bit_cast(f32, (u32)*P<u32>((u32)ctx->r29 + 16)), __builtin_bit_cast(f32, (u32)*P<u32>((u32)ctx->r29 + 20)));   // (native override: the original is game::orig::make_widget_matrix)
}

extern "C" void func_80141EA4(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::mn_set_cursor_part_choice(lift_arg<s32>(ctx->r4));   // (native override: the original is game::orig::set_cursor_part_choice)
}

extern "C" void func_80141ECC(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::ui_copy_edited_part_colours_to_model(lift_arg<s32>(ctx->r4));   // (native override: the original is game::orig::copy_edited_part_colours_to_model)
}

extern "C" void func_80141F04(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::mn_copy_edited_part_choice_to_model(lift_arg<s32>(ctx->r4));   // (native override: the original is game::orig::copy_edited_part_choice_to_model)
}

extern "C" void func_80141F34(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::hfs_clamp_part_choices());   // (native override: the original is game::orig::clamp_part_choices)
}

extern "C" void func_80141FFC(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::qcs_apply_part_choices_to_model();   // (native override: the original is game::orig::apply_part_choices_to_model)
}

extern "C" void func_80142098(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::gta_grey_palette(lift_arg<P<void>>(ctx->r4));   // (native override: the original is game::orig::grey_palette)
}

extern "C" void func_801420F0(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::ssd_load_parts_from_looks();   // (native override: the original is game::orig::load_parts_from_looks)
}

extern "C" void func_8014216C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::gta_step_widget_spin(lift_arg<P<void>>(ctx->r4));   // (native override: the original is game::orig::step_widget_spin)
}

extern "C" void func_80142190(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::htm_move_ladder(lift_arg<s32>(ctx->r4));   // (native override: the original is game::orig::move_ladder)
}

extern "C" void func_801421D8(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::sls_step_widget_glide(lift_arg<P<void>>(ctx->r4));   // (native override: the original is game::orig::step_widget_glide)
}

extern "C" void func_8014227C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::gea_init_parts_page();   // (native override: the original is game::orig::init_parts_page)
}

extern "C" void func_801422D8(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::hfs_step_widget_fade(lift_arg<P<void>>(ctx->r4));   // (native override: the original is game::orig::step_widget_fade)
}

extern "C" void func_80142404(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::hfs_set_part_on_shown_rows(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5));   // (native override: the original is game::orig::set_part_on_shown_rows)
}

extern "C" void func_8014241C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::chs_step_widget_pulse(lift_arg<P<void>>(ctx->r4));   // (native override: the original is game::orig::step_widget_pulse)
}

extern "C" void func_801424D4(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::sls_step_widget_scale(lift_arg<P<void>>(ctx->r4));   // (native override: the original is game::orig::step_widget_scale)
}

extern "C" void func_801424FC(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<u32>(native::awa_part_saved_choice(lift_arg<u32>(ctx->r4)));   // (native override: the original is game::orig::part_saved_choice)
}

extern "C" void func_801425B0(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::sh_always_zero_801425B0());   // (native override: the original is game::orig::always_zero_801425B0)
}

extern "C" void func_801425B8(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::hfs_update_part_row(lift_arg<P<void>>(ctx->r4));   // (native override: the original is game::orig::update_part_row)
}

extern "C" void func_801425D4(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::ama_step_widget_dissolve(lift_arg<P<void>>(ctx->r4));   // (native override: the original is game::orig::step_widget_dissolve)
}

extern "C" void func_80142620(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::awa_free_spent_effects_and_sync_objects();   // (native override: the original is game::orig::free_spent_effects_and_sync_objects)
}

extern "C" void func_801426CC(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::wr_take_held_object(lift_arg<P<void>>(ctx->r4), lift_arg<P<void>>(ctx->r5));   // (native override: the original is game::orig::take_held_object)
}

extern "C" void func_801426D8(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::ui_apply_part_row_colours(lift_arg<P<void>>(ctx->r4));   // (native override: the original is game::orig::apply_part_row_colours)
}

extern "C" void func_80142700(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::awa_unpack_part_row_colours(lift_arg<P<void>>(ctx->r4));   // (native override: the original is game::orig::unpack_part_row_colours)
}

extern "C" void func_80142730(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->f0.fl = native::caa_object_span_from_wrestler(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<P<void>>(ctx->r6));   // (native override: the original is game::orig::object_span_from_wrestler)
}

extern "C" void func_80142770(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::awa_step_widget_orbit(lift_arg<P<void>>(ctx->r4));   // (native override: the original is game::orig::step_widget_orbit)
}

extern "C" void func_80142780(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::maf_parts_page_action(lift_arg<s32>(ctx->r4));   // (native override: the original is game::orig::parts_page_action)
}

extern "C" void func_80142834(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::brc_step_widget_glow(lift_arg<P<void>>(ctx->r4));   // (native override: the original is game::orig::step_widget_glow)
}

extern "C" void func_8014291C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::ama_spawn_move_effect_object(lift_arg<P<void>>(ctx->r4), lift_arg<P<void>>(ctx->r5), lift_arg<s32>(ctx->r6)));   // (native override: the original is game::orig::spawn_move_effect_object)
}

extern "C" void func_8014292C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::pmc_step_widget_green_flash(lift_arg<P<void>>(ctx->r4));   // (native override: the original is game::orig::step_widget_green_flash)
}

extern "C" void func_80142A10(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::pmc_step_widget_blue_flash(lift_arg<P<void>>(ctx->r4));   // (native override: the original is game::orig::step_widget_blue_flash)
}

extern "C" void func_80142AE4(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::wh_mark_man_after_move_effect(lift_arg<P<void>>(ctx->r4), lift_arg<P<void>>(ctx->r5));   // (native override: the original is game::orig::mark_man_after_move_effect)
}

extern "C" void func_80142B08(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::pmc_step_widget_flicker(lift_arg<P<void>>(ctx->r4));   // (native override: the original is game::orig::step_widget_flicker)
}

extern "C" void func_80142B48(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = (gpr)(int64_t)(s32)native::menu_refresh_part_preview();   // (native override: the original is game::orig::refresh_part_preview)
}

extern "C" void func_80142BA0(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::agm_scroll_list_row_input(lift_arg<P<void>>(ctx->r4), lift_arg<s32>(ctx->r5)));   // (native override: the original is game::orig::scroll_list_row_input)
}

extern "C" void func_80142BE8(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::gta_step_widget_palette_cycle(lift_arg<P<void>>(ctx->r4));   // (native override: the original is game::orig::step_widget_palette_cycle)
}

extern "C" void func_80142C60(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::caa_init_menu_fonts();   // (native override: the original is game::orig::init_menu_fonts)
}

extern "C" void func_80142CAC(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::htm_parts_page_run());   // (native override: the original is game::orig::parts_page_run)
}

extern "C" void func_80142E24(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = (gpr)(int64_t)(s32)native::pmc_held_weapon_kind(lift_arg<P<void>>(ctx->r4));   // (native override: the original is game::orig::held_weapon_kind)
}

extern "C" void func_80142E80(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::gam_try_object_wall_action(lift_arg<P<void>>(ctx->r4)));   // (native override: the original is game::orig::try_object_wall_action)
}

extern "C" void func_80142F24(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::ssd_free_menu_fonts();   // (native override: the original is game::orig::free_menu_fonts)
}

extern "C" void func_80143060(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = (gpr)(int64_t)(s32)native::ama_try_c_left_at_object_wall(lift_arg<P<void>>(ctx->r4));   // (native override: the original is game::orig::try_c_left_at_object_wall)
}

extern "C" void func_80143070(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::cfg_build_small_font_text(lift_arg<P<void>>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<s32>(ctx->r6), lift_arg<s32>(ctx->r7), lift_arg<s32>((u32)*P<u32>((u32)ctx->r29 + 16))));   // (native override: the original is game::orig::build_small_font_text)
}

extern "C" void func_801430DC(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::caa_open_parts_page(lift_arg<s32>(ctx->r4));   // (native override: the original is game::orig::open_parts_page)
}

extern "C" void func_8014310C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::gwm_wrestler_state_138_weapon_pull(lift_arg<s32>(ctx->r4));   // (native override: the original is game::orig::wrestler_state_138_weapon_pull)
}

extern "C" void func_80143378(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::awa_wrestler_state_139_drop_weapon(lift_arg<P<void>>(ctx->r4));   // (native override: the original is game::orig::wrestler_state_139_drop_weapon)
}

extern "C" void func_80143390(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::lkd_init_moves_page();   // (native override: the original is game::orig::init_moves_page)
}

extern "C" void func_801433E8(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::gce_wrestler_state_140_weapon_pull_b(lift_arg<P<void>>(ctx->r4));   // (native override: the original is game::orig::wrestler_state_140_weapon_pull_b)
}

extern "C" void func_80143628(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::cfg_build_big_font_text(lift_arg<P<void>>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<s32>(ctx->r6), lift_arg<s32>(ctx->r7), lift_arg<s32>((u32)*P<u32>((u32)ctx->r29 + 16))));   // (native override: the original is game::orig::build_big_font_text)
}

extern "C" void func_8014365C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::menu_store_edited_moves();   // (native override: the original is game::orig::store_edited_moves)
}

extern "C" void func_80143698(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::cfg_moves_page_action(lift_arg<s32>(ctx->r4)));   // (native override: the original is game::orig::moves_page_action)
}

extern "C" void func_80143750(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::ssd_wrestler_state_141_set_up_ladder(lift_arg<P<void>>(ctx->r4));   // (native override: the original is game::orig::wrestler_state_141_set_up_ladder)
}

extern "C" void func_80143840(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::glc_wrestler_state_142_put_held_object_down(lift_arg<P<void>>(ctx->r4));   // (native override: the original is game::orig::wrestler_state_142_put_held_object_down)
}

extern "C" void func_8014391C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::agm_wrestler_state_143_throw_weapon(lift_arg<P<void>>(ctx->r4));   // (native override: the original is game::orig::wrestler_state_143_throw_weapon)
}

extern "C" void func_801439C0(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::tfs_wrestler_state_144_catch_thrown_weapon(lift_arg<P<void>>(ctx->r4));   // (native override: the original is game::orig::wrestler_state_144_catch_thrown_weapon)
}

extern "C" void func_80143A34(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::gam_wrestler_state_145_pick_up_object(lift_arg<P<void>>(ctx->r4));   // (native override: the original is game::orig::wrestler_state_145_pick_up_object)
}

extern "C" void func_80143B94(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::cfg_build_object_wall_quads(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5));   // (native override: the original is game::orig::build_object_wall_quads)
}

extern "C" void func_80143C00(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::caa_add_symbol_quad(lift_arg<P<P<void>>>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<s32>(ctx->r6), __builtin_bit_cast(f32, (u32)ctx->r7), lift_arg<u8>((u32)*P<u32>((u32)ctx->r29 + 16)));   // (native override: the original is game::orig::add_symbol_quad)
}

extern "C" void func_80143EA0(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::gam_moves_page_run());   // (native override: the original is game::orig::moves_page_run)
}

extern "C" void func_80144098(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::ssd_find_object_to_pick_up(lift_arg<P<void>>(ctx->r4), __builtin_bit_cast(f32, (u32)ctx->r5)));   // (native override: the original is game::orig::find_object_to_pick_up)
}

extern "C" void func_8014419C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::ssd_open_move_list(lift_arg<s32>(ctx->r4));   // (native override: the original is game::orig::open_move_list)
}

extern "C" void func_80144260(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::tfs_play_object_bump_sound(lift_arg<P<void>>(ctx->r4));   // (native override: the original is game::orig::play_object_bump_sound)
}

extern "C" void func_801442F8(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::htm_check_landing_on_objects();   // (native override: the original is game::orig::check_landing_on_objects)
}

extern "C" void func_80144318(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::wrs_parameter_points_left());   // (native override: the original is game::orig::parameter_points_left)
}

extern "C" void func_8014434C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::gcf_parameters_page_run());   // (native override: the original is game::orig::parameters_page_run)
}

extern "C" void func_8014457C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<P<void>>(native::sls_find_small_font_glyph(lift_arg<P<void>>(ctx->r4), lift_arg<s32>(ctx->r5)));   // (native override: the original is game::orig::find_small_font_glyph)
}

extern "C" void func_801445CC(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::htm_parameters_page_action(lift_arg<s32>(ctx->r4));   // (native override: the original is game::orig::parameters_page_action)
}

extern "C" void func_801445F8(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::wr_play_object_sound(lift_arg<u32>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<s32>(ctx->r6)));   // (native override: the original is game::orig::play_object_sound)
}

extern "C" void func_8014461C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<P<void>>(native::sls_find_big_font_glyph(lift_arg<P<void>>(ctx->r4), lift_arg<s32>(ctx->r5)));   // (native override: the original is game::orig::find_big_font_glyph)
}

extern "C" void func_801446C4(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::hfs_add_small_glyph_quad(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<P<s16>>(ctx->r6), lift_arg<s32>(ctx->r7), lift_arg<s32>((u32)*P<u32>((u32)ctx->r29 + 16)), lift_arg<s32>((u32)*P<u32>((u32)ctx->r29 + 20)), lift_arg<s32>((u32)*P<u32>((u32)ctx->r29 + 24)), lift_arg<s32>((u32)*P<u32>((u32)ctx->r29 + 28)));   // (native override: the original is game::orig::add_small_glyph_quad)
}

extern "C" void func_801447D8(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::hfs_add_big_glyph_quad(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<P<s16>>(ctx->r6), lift_arg<s32>(ctx->r7), lift_arg<s32>((u32)*P<u32>((u32)ctx->r29 + 16)), lift_arg<s32>((u32)*P<u32>((u32)ctx->r29 + 20)), lift_arg<s32>((u32)*P<u32>((u32)ctx->r29 + 24)), lift_arg<s32>((u32)*P<u32>((u32)ctx->r29 + 28)));   // (native override: the original is game::orig::add_big_glyph_quad)
}

extern "C" void func_80144904(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<u32>(native::misc_get_4bit_pixel(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<s32>(ctx->r6)));   // (native override: the original is game::orig::get_4bit_pixel)
}

extern "C" void func_80144938(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::core_set_4bit_pixel(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<s32>(ctx->r6), lift_arg<s32>(ctx->r7));   // (native override: the original is game::orig::set_4bit_pixel)
}

extern "C" void func_80144994(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::gam_outline_font_picture(lift_arg<P<void>>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<s32>(ctx->r6));   // (native override: the original is game::orig::outline_font_picture)
}

extern "C" void func_80144A38(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::ama_pick_superstar_from_choice_list(lift_arg<s32>(ctx->r4)));   // (native override: the original is game::orig::pick_superstar_from_choice_list)
}

extern "C" void func_80144BA4(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::ama_measure_small_font_glyphs(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5));   // (native override: the original is game::orig::measure_small_font_glyphs)
}

extern "C" void func_80144BB8(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::gea_move_choice_page_action());   // (native override: the original is game::orig::move_choice_page_action)
}

extern "C" void func_80144CC4(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::gea_measure_big_font_glyphs(lift_arg<P<s32>>(ctx->r4));   // (native override: the original is game::orig::measure_big_font_glyphs)
}

extern "C" void func_80144E40(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::agm_even_small_font_digits();   // (native override: the original is game::orig::even_small_font_digits)
}

extern "C" void func_80144E74(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::glc_menu_move_choice_page_run());   // (native override: the original is game::orig::menu_move_choice_page_run)
}

extern "C" void func_80144F14(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::gea_even_big_font_digits();   // (native override: the original is game::orig::even_big_font_digits)
}

extern "C" void func_80144FE0(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::mn_go_to_screen_40(lift_arg<s32>(ctx->r4)));   // (native override: the original is game::orig::go_to_screen_40)
}

extern "C" void func_80144FE0_ovl_d(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::ovl_empty_80144FE0();   // (native override: the original is game::orig::empty_80144FE0)
}

extern "C" void func_80144FE8(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::chs_count_visible_characters(lift_arg<s32>(ctx->r4)));   // (native override: the original is game::orig::count_visible_characters)
}

extern "C" void func_80144FF0(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::menu_hide_frame_overlay_rows();   // (native override: the original is game::orig::hide_frame_overlay_rows)
}

extern "C" void func_80145030(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::awa_copy_row_into_overlay_row(lift_arg<P<void>>(ctx->r4), lift_arg<P<void>>(ctx->r5));   // (native override: the original is game::orig::copy_row_into_overlay_row)
}

extern "C" void func_80145050(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::sh_empty_80145050();   // (native override: the original is game::orig::empty_80145050)
}

extern "C" void func_80145058(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::sh_empty_80145058();   // (native override: the original is game::orig::empty_80145058)
}

extern "C" void func_80145060(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::gla_set_up_scroll_list(lift_arg<P<s32>>(ctx->r4));   // (native override: the original is game::orig::set_up_scroll_list)
}

extern "C" void func_801450E4(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::maf_start_match_transition(lift_arg<P<void>>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<s32>(ctx->r6));   // (native override: the original is game::orig::start_match_transition)
}

extern "C" void func_801453D4(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::brc_slide_frame_overlay_rows();   // (native override: the original is game::orig::slide_frame_overlay_rows)
}

extern "C" void func_801454E0(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::core_swap_words(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<s32>(ctx->r6));   // (native override: the original is game::orig::swap_words)
}

extern "C" void func_80145504(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::agm_sort_entrants_by_points(lift_arg<P<s32>>(ctx->r4), lift_arg<P<s32>>(ctx->r5), lift_arg<s32>(ctx->r6));   // (native override: the original is game::orig::sort_entrants_by_points)
}

extern "C" void func_80145620(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::ssd_tally_league_points();   // (native override: the original is game::orig::tally_league_points)
}

extern "C" void func_801456FC(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::sls_count_head_to_head_wins(lift_arg<s32>(ctx->r4), lift_arg<P<s32>>(ctx->r5));   // (native override: the original is game::orig::count_head_to_head_wins)
}

extern "C" void func_80145754(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::pmc_close_scroll_list_widgets();   // (native override: the original is game::orig::close_scroll_list_widgets)
}

extern "C" void func_801457E8(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::tfs_count_head_to_head_losses(lift_arg<s32>(ctx->r4), lift_arg<P<s32>>(ctx->r5));   // (native override: the original is game::orig::count_head_to_head_losses)
}

extern "C" void func_80145880(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::mn_count_down_list_delay();   // (native override: the original is game::orig::count_down_list_delay)
}

extern "C" void func_801458A0(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::sls_scroll_list_input(lift_arg<u32>(ctx->r4)));   // (native override: the original is game::orig::scroll_list_input)
}

extern "C" void func_801458B4(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::tfs_head_to_head_result(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<s32>(ctx->r6), lift_arg<s32>(ctx->r7)));   // (native override: the original is game::orig::head_to_head_result)
}

extern "C" void func_8014590C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::core_swap_16_bytes(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5));   // (native override: the original is game::orig::swap_16_bytes)
}

extern "C" void func_80145964(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::tfs_sort_standings_descending(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5));   // (native override: the original is game::orig::sort_standings_descending)
}

extern "C" void func_80145994(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::cfg_scroll_list_cursor_down());   // (native override: the original is game::orig::scroll_list_cursor_down)
}

extern "C" void func_80145A48(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::tfs_sort_standings_ascending(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5));   // (native override: the original is game::orig::sort_standings_ascending)
}

extern "C" void func_80145B2C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = (gpr)(int64_t)(s32)native::htm_break_league_ties(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5));   // (native override: the original is game::orig::break_league_ties)
}

extern "C" void func_80145D98(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::tfs_league_has_unplayed_match());   // (native override: the original is game::orig::league_has_unplayed_match)
}

extern "C" void func_80145DA8(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::cfg_scroll_list_cursor_up());   // (native override: the original is game::orig::scroll_list_cursor_up)
}

extern "C" void func_80145E38(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = (gpr)(int64_t)(s32)native::gam_league_standings();   // (native override: the original is game::orig::league_standings)
}

extern "C" void func_80145F80(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::eng_count_entrant_bits(lift_arg<s32>(ctx->r4)));   // (native override: the original is game::orig::count_entrant_bits)
}

extern "C" void func_80145FC4(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::brc_rank_entrants_by_points(lift_arg<P<void>>(ctx->r4));   // (native override: the original is game::orig::rank_entrants_by_points)
}

extern "C" void func_80146060(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = (gpr)(int64_t)(s32)native::ssd_league_leaders_after_result(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5));   // (native override: the original is game::orig::league_leaders_after_result)
}

extern "C" void func_80146154(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::htm_scroll_list_page_up();   // (native override: the original is game::orig::scroll_list_page_up)
}

extern "C" void func_80146180(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::ssd_load_menu_backdrop();   // (native override: the original is game::orig::load_menu_backdrop)
}

extern "C" void func_801463F0(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::brc_step_menu_backdrop();   // (native override: the original is game::orig::step_menu_backdrop)
}

extern "C" void func_801463FC(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::htm_scroll_list_page_down();   // (native override: the original is game::orig::scroll_list_page_down)
}

extern "C" void func_80146574(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::awa_free_menu_backdrop();   // (native override: the original is game::orig::free_menu_backdrop)
}

extern "C" void func_80146610(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::menu_show_backdrop(lift_arg<s32>(ctx->r4));   // (native override: the original is game::orig::show_menu_backdrop)
}

extern "C" void func_80146690(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::ssd_draw_bracket_row_effect(lift_arg<P<P<void>>>(ctx->r4), lift_arg<P<s32>>(ctx->r5), lift_arg<s32>(ctx->r6));   // (native override: the original is game::orig::draw_bracket_row_effect)
}

extern "C" void func_801466BC(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::gea_rebuild_scroll_list_cursor_row();   // (native override: the original is game::orig::rebuild_scroll_list_cursor_row)
}

extern "C" void func_801467F8(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::menu_scroll_list_item());   // (native override: the original is game::orig::scroll_list_item)
}

extern "C" void func_80146800(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::gcf_build_effect_strip_vertices(lift_arg<P<s32>>(ctx->r4), lift_arg<P<P<void>>>(ctx->r5), lift_arg<P<void>>(ctx->r6), lift_arg<s32>(ctx->r7), lift_arg<s32>((u32)*P<u32>((u32)ctx->r29 + 16)), lift_arg<s32>((u32)*P<u32>((u32)ctx->r29 + 24)));   // (native override: the original is game::orig::build_effect_strip_vertices)
}

extern "C" void func_80146844(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::gea_update_scroll_list_arrows();   // (native override: the original is game::orig::update_scroll_list_arrows)
}

extern "C" void func_801469D0(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::cam_set_edit_mode(lift_arg<s32>(ctx->r4));   // (native override: the original is game::orig::set_edit_camera_mode)
}

extern "C" void func_80146A14(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::cam_push_edit(ctx->f12.fl, ctx->f14.fl, __builtin_bit_cast(f32, (u32)ctx->r6), __builtin_bit_cast(f32, (u32)ctx->r7), __builtin_bit_cast(f32, (u32)*P<u32>((u32)ctx->r29 + 16)), __builtin_bit_cast(f32, (u32)*P<u32>((u32)ctx->r29 + 20)));   // (native override: the original is game::orig::push_edit_camera)
}

extern "C" void func_80146AF0(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::gwm_step_effect_segments(lift_arg<P<s32>>(ctx->r4), lift_arg<P<s32>>(ctx->r5), lift_arg<P<void>>(ctx->r6));   // (native override: the original is game::orig::step_effect_segments)
}

extern "C" void func_80146B30(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::cam_update_edit();   // (native override: the original is game::orig::update_edit_camera)
}

extern "C" void func_80146B50(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::cam_orbit_edit(ctx->f12.fl, ctx->f14.fl);   // (native override: the original is game::orig::orbit_edit_camera)
}

extern "C" void func_80146D54(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::cam_set_editor();   // (native override: the original is game::orig::set_editor_camera)
}

extern "C" void func_80146E04(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::cam_default_edit(lift_arg<P<void>>(ctx->r4));   // (native override: the original is game::orig::default_edit_camera)
}

extern "C" void func_80146E38(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::cam_get_edit(lift_arg<s32>(ctx->r4));   // (native override: the original is game::orig::get_edit_camera)
}

extern "C" void func_80146EC0(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::ctrl_read_edit_pad(lift_arg<s32>(ctx->r4));   // (native override: the original is game::orig::read_edit_pad)
}

extern "C" void func_80146FE8(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::tfs_reset_effect_segments(lift_arg<P<void>>(ctx->r4), lift_arg<P<void>>(ctx->r5), lift_arg<s32>(ctx->r6), lift_arg<s32>(ctx->r7));   // (native override: the original is game::orig::reset_effect_segments)
}

extern "C" void func_80147040(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::awa_shift_records_down(lift_arg<P<void>>(ctx->r4), lift_arg<P<void>>(ctx->r5), lift_arg<s32>(ctx->r6));   // (native override: the original is game::orig::shift_records_down)
}

extern "C" void func_80147098(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::gcf_grow_effect_segment(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<s32>(ctx->r7), lift_arg<s32>((u32)*P<u32>((u32)ctx->r29 + 16)), lift_arg<s32>((u32)*P<u32>((u32)ctx->r29 + 20)), lift_arg<s32>((u32)*P<u32>((u32)ctx->r29 + 24)), lift_arg<s32>((u32)*P<u32>((u32)ctx->r29 + 28)), lift_arg<s32>((u32)*P<u32>((u32)ctx->r29 + 32)), lift_arg<s32>((u32)*P<u32>((u32)ctx->r29 + 36)), lift_arg<s32>((u32)*P<u32>((u32)ctx->r29 + 40)));   // (native override: the original is game::orig::grow_effect_segment)
}

extern "C" void func_801472C4(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::gla_draw_effect_segment(lift_arg<P<s32>>(ctx->r4), lift_arg<P<s32>>(ctx->r5), lift_arg<s32>(ctx->r6), lift_arg<s32>(ctx->r7), lift_arg<s32>((u32)*P<u32>((u32)ctx->r29 + 20)), lift_arg<s32>((u32)*P<u32>((u32)ctx->r29 + 24)), lift_arg<s32>((u32)*P<u32>((u32)ctx->r29 + 28)), lift_arg<s32>((u32)*P<u32>((u32)ctx->r29 + 32)), lift_arg<s32>((u32)*P<u32>((u32)ctx->r29 + 36)), lift_arg<s32>((u32)*P<u32>((u32)ctx->r29 + 40)), lift_arg<s32>((u32)*P<u32>((u32)ctx->r29 + 44)), lift_arg<s32>((u32)*P<u32>((u32)ctx->r29 + 48)), lift_arg<s32>((u32)*P<u32>((u32)ctx->r29 + 52)), lift_arg<s32>((u32)*P<u32>((u32)ctx->r29 + 56)), lift_arg<s32>((u32)*P<u32>((u32)ctx->r29 + 60)), lift_arg<s32>((u32)*P<u32>((u32)ctx->r29 + 68)));   // (native override: the original is game::orig::draw_effect_segment)
}

extern "C" void func_80147A20(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::gce_bracket_match_points(lift_arg<P<void>>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<P<void>>(ctx->r6), lift_arg<s32>(ctx->r7)));   // (native override: the original is game::orig::bracket_match_points)
}

extern "C" void game_main(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    game::game_main(ctx, lift_arg<s32>(ctx->r4));
}

extern "C" void rw_80018258(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    game::clear_pad_rumble_and_slot_bytes();
}

extern "C" void rw_800DBA88(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(game::result_music_any_count());
}

extern "C" void rw_800DFED0(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    game::draw_match_clock_any_count(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5));
}

extern "C" void rw_800E0D20(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    game::draw_rumble_count_any_count(lift_arg<s32>(ctx->r4));
}

extern "C" void rw_800EC484(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(game::retarget_nearest_wrestler(lift_arg<P<void>>(ctx->r4), lift_arg<s32>(ctx->r5)));
}

extern "C" void rw_800EC940(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    game::clear_hit_stat_row(lift_arg<s32>(ctx->r4));
}

extern "C" void rw_800EC990(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    game::count_hit_stat(ctx, lift_arg<P<void>>(ctx->r4), lift_arg<P<void>>(ctx->r5), lift_arg<u32>(ctx->r6));
}

extern "C" void rw_800EDCF4(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::ringstage_area_change(lift_arg<P<void>>(ctx->r4), lift_arg<s32>(ctx->r5)));   // (native override: the original is game::orig::start_area_change_any_count)
}

extern "C" void rw_800EDE48(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(game::challenge_hits_condition(lift_arg<s32>(ctx->r4)));
}

extern "C" void rw_800EE130(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(game::slots_in_states_c4_bd_mask());
}

extern "C" void rw_80116130(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(game::camera_slot_mask_any_count());
}

extern "C" void rw_801162C8(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(game::slots_in_view_mask());
}

extern "C" void rw_80118A20(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::crowd_match_end(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<s32>(ctx->r6), lift_arg<s32>(ctx->r7));   // (native override: the original is game::orig::eliminate_wrestlers)
}

extern "C" void rw_8012FEDC(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    game::copy_body_points_from_models();
}

extern "C" void rw_801308FC(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    game::start_replay_rings();
}

extern "C" void rw_8013092C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    game::record_replay_frame_any_count();
}

extern "C" void rw_8013F820(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(game::group_free_of_blocking_states(lift_arg<P<void>>(ctx->r4)));
}

extern "C" void rw_cam_sel_a0(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::rrcam_framing_set_a0(ctx, lift_arg<s32>(ctx->r4));   // (native override: the original is game::orig::camera_framing_set_a0)
}

extern "C" void rw_cam_sel_a3(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::rrcam_framing_set_a3(ctx, lift_arg<s32>(ctx->r4));   // (native override: the original is game::orig::camera_framing_set_a3)
}

extern "C" void rw_col_result(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(game::results_column_outcome(lift_arg<s32>(ctx->r4)));
}

extern "C" void rw_colrec_fill(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    game::results_columns_fill();
}

extern "C" void rw_contact_cap(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    game::contact_list_cap(ctx);
}

extern "C" void rw_dlbase_v0_v1(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(game::frame_display_list_base(static_cast<u32>(ctx->r3)));
}

extern "C" void rw_p1_other_v0(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(game::pad1_has_other_slot());
}

extern "C" void rw_rp_set_a0(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    game::mark_replay_worthy_wide_slot(ctx, lift_arg<s32>(ctx->r4));
}

extern "C" void rw_rumble_fill(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    game::fill_rumble_slots_past_four();
}

extern "C" void rw_seq_release(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    game::release_sequence_lock_any_count(ctx, lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5));
}

extern "C" void rw_seq_take(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    game::take_sequence_lock_any_count(ctx, lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5));
}

extern "C" void rw_slt_v0_a0_k358(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(game::below_wrestler_records_end(lift_arg<s32>(ctx->r4)));
}

extern "C" void rw_sltu_v0_v1_k8(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(game::below_slot_count_x8());
}

extern "C" void rw_snap_v0(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(game::replay_snap_bits_any_count(static_cast<s32>(ctx->r2)));
}

extern "C" void rw_t1_a1_n20(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    game::slot_table_end_0x20(ctx, lift_arg<s32>(ctx->r5));
}

extern "C" void rw_wrap_v0_v0(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    game::wrap_slot_index(ctx);
}

extern "C" void static_3_800EE554(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    game::empty_800EE554();
}

extern "C" void static_5_8010747C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    game::add_env_color_command(ctx, lift_arg<s32>(ctx->r4));
}

extern "C" void static_5_801278D4(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    game::empty_801278D4();
}

// The converted functions the mod (Ultimate No Mercy) changes or adds, with the mod loader's tables: in a file of
// their own, included here so the compiler sees one translation unit (tools/lift/lift.py CHANGED_FILE).
#include "lifted_changed.inc"
#include "lifted_origtier.inc"   // (the originals tier: tools/lift/lift.py origtier-release)

