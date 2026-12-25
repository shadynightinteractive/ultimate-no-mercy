// lifted_overrides.h: the native overrides (ours) of converted game functions. WRITTEN BY tools/lift/lift.py from
// tools/lift/native_overrides.json (tools/lift/native_overrides.py): change that, not this.
//
// Each listed function's extern "C" entry in lifted.cpp calls native::<name> (our code, in src/main/native/), and its
// converted body is game::orig::<name>, the original as converted and proved. Our code may call the original.
#pragma once
#include <cstddef>
#include "lift_call.h"

namespace nm {
struct Vec3f {
    f32 x;
    f32 y;
    f32 z;
};
struct HudSpriteData {
    s16 x = 0;
    s16 y = 0;
    f32 scale_x = 1.0f;
    f32 scale_y = 1.0f;
    f32 anchor_x = 0.0f;
    f32 anchor_y = 0.0f;
    u8 red = 0xFFu;
    u8 green = 0xFFu;
    u8 blue = 0xFFu;
    u8 alpha = 0xFFu;
};
struct AnimDetails {
    u32 w0 = 0;
    u8 b[0x18]{};
    u8 byte_at(u32 off) const noexcept { return (off >= 4u && off < 0x1Cu) ? b[off - 4u] : 0u; }
};
struct FileInfo {
    s32 rom_start = 0;
    s32 rom_end = 0;
    s32 size = 0;
    u32 packed_size = 0;
};
struct PictureData {
    s32 picture = 0;
    s32 pixels = 0;
    s32 palette = 0;
};
struct WallQuad {
    s16 x[4]{};
    s16 y[4]{};
    s16 z[4]{};
    Vec3f normal{};
    u16 flags = 0;
    u8 kind = 0;
};
struct ObjectPlacement {
    f32 x = 0.0f;
    f32 y = 0.0f;
    f32 z = 0.0f;
    s32 rot_x = 0;
    s32 rot_y = 0;
    s32 rot_z = 0;
    s32 turn_y = 0;
};
struct BitCursor {
    u32 data = 0;
    u8 size = 0;
    u8 bit = 0;
    u16 byte = 0;
};
struct GlyphCell {
    s32 row = 0;
    s32 col = 0;
};
struct AbilityProfile {
    s8 bytes[0x1B]{};
    s16 move_word_0 = 0;
    s8 param_1e = 0;
    s8 param_1f = 0;
    s16 move_word_1 = 0;
    s8 param_22 = 0;
    s8 param_23 = 0;
    s8 param_24 = 0;
    s8 param_25 = 0;
    s8 param_26 = 0;
    s8 param_27 = 0;
    s16 ai_word[4]{};
    s8 ai_byte[4]{};
    u32 flags = 0;
    u32 extra_flags = 0;
    s16 weapon_word = 0;
    s8 extra_byte = 0;
};
struct BodyExtent {
    f32 x = 0.0f;
    f32 y = 0.0f;
    f32 z = 0.0f;
    Vec3f center{};
    s32 angle = 0;
};
struct ObjectDistanceEntry {
    s32 index = -1;
    f32 distance = 0.0f;
};
struct SlotPartState {
    u8 flags[12]{};
    u16 palettes[15]{};
};
struct PathPoint {
    f32 x = 0.0f;
    f32 y = 0.0f;
    f32 z = 0.0f;
    f32 facing_flags = 0.0f;
};
}  // namespace nm

namespace game { namespace orig {
// func_800E2388, the converted original (lifted.cpp)
void apply_menu_camera(s32 camera);
// func_80109418, the converted original (lifted.cpp)
void step_entrance_lighting(void);
// func_8010A948, the converted original (lifted.cpp)
void pick_entrance_camera_shots(void);
// func_8010EF7C, the converted original (lifted.cpp)
s32 path_point_low_flags(s32 path, s32 point);
// func_8010EFA0, the converted original (lifted.cpp)
s32 path_point_high_flags(s32 path, s32 point);
// func_8010EFC4, the converted original (lifted.cpp)
s32 read_path_point(s32 path, s32 point, P<void> out);
// func_8010F0A4, the converted original (lifted.cpp)
s32 step_actor_along_path(s32 actor);
// func_8010F794, the converted original (lifted.cpp)
void step_entrance_actor_phases(s32 actor, P<void> record);
} }  // namespace game::orig

namespace native {
// func_80000590: exe/WWFNoMercyRecomp/src/main/native/native_rom_short_helpers.cpp -- Clean native C++ add_scheduler_client
void sh_add_scheduler_client(s32 client, s32 queue);
// func_800005BC: exe/WWFNoMercyRecomp/src/main/native/native_rom_wrestler_anim.cpp -- Clean native C++ remove_scheduler_client
void wrs_remove_scheduler_client(s32 client);
// func_800005E0: exe/WWFNoMercyRecomp/src/main/native/native_rom_short_helpers.cpp -- Clean native C++ send_graphics_task
void sh_send_graphics_task(s32 task);
// func_80000614: exe/WWFNoMercyRecomp/src/main/native/native_rom_leaf_utils.cpp -- Clean native C++ scheduler_value_57404
s32 util_scheduler_vi_count(void);
// func_80000620: exe/WWFNoMercyRecomp/src/main/native/native_rom_leaf_utils.cpp -- Clean native C++ game_scheduler
s32 util_game_scheduler(void);
// func_8000062C: exe/WWFNoMercyRecomp/src/main/native/native_rom_search_loops_save.cpp -- Clean native C++ read_from_rom
void sls_read_from_rom(s32 rom_address, s32 destination, s32 length);
// func_8000071C: exe/WWFNoMercyRecomp/src/main/native/native_rom_leaf_utils.cpp -- Clean native C++ set_rom_read_piece_size
void util_set_rom_read_piece_size(s32 large);
// func_800007AC: exe/WWFNoMercyRecomp/src/main/native/native_rom_overlays_b.cpp -- Clean native C++ call_overlay_entry
void ovl_call_overlay_entry(s32 arg0, M2C_UNK arg1, M2C_UNK arg2, M2C_UNK arg3);
// func_800007D4: exe/WWFNoMercyRecomp/src/main/native/native_rom_mem_str.cpp -- Clean native C++ heap_alloc
P<M2C_UNK> mem_heap_alloc(s32 size);
// func_8000093C: exe/WWFNoMercyRecomp/src/main/native/native_rom_mem_str.cpp -- Clean native C++ heap_free
s32 mem_heap_free(P<void> block);
// func_80000A90: exe/WWFNoMercyRecomp/src/main/native/native_rom_story_scheduler_draw.cpp -- Clean native C++ create_scheduler
void ssd_create_scheduler(P<void> sc, s32 stack, s32 vi_mode, u8 retraces);
// func_80000D38: exe/WWFNoMercyRecomp/src/main/native/native_rom_engine_utils.cpp -- Clean native C++ scheduler_add_client
void eng_scheduler_add_client(P<void> sc, P<void> client, s32 queue);
// func_80000DB0: exe/WWFNoMercyRecomp/src/main/native/native_rom_quads_combat_save.cpp -- Clean native C++ scheduler_remove_client
void qcs_scheduler_remove_client(P<void> sc, s32 client);
// func_80000E30: exe/WWFNoMercyRecomp/src/main/native/native_rom_audio.cpp -- Clean native C++ scheduler_audio_queue
s32 aud_scheduler_audio_queue(void);
// func_80000E3C: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_ai_menus.cpp -- Clean native C++ scheduler_event_thread
void gam_scheduler_event_thread(P<void> scheduler);
// func_80000F8C: exe/WWFNoMercyRecomp/src/main/native/native_rom_leaf_utils.cpp -- Clean native C++ scheduler_graphics_queue
s32 util_scheduler_graphics_queue(void);
// func_80000F98: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_loops_combat.cpp -- Clean native C++ scheduler_audio_thread
void glc_scheduler_audio_thread(void);
// func_800010F4: exe/WWFNoMercyRecomp/src/main/native/native_rom_gfx_editor_ai.cpp -- Clean native C++ scheduler_graphics_thread
void gea_scheduler_graphics_thread(recomp_context* ctx);
// func_80001340: exe/WWFNoMercyRecomp/src/main/native/native_rom_ai_menus_audio.cpp -- Clean native C++ start_graphics
void ama_start_graphics(void);
// func_800015A4: exe/WWFNoMercyRecomp/src/main/native/native_rom_camera.cpp -- Clean native C++ set_camera_persp_norm
void cam_set_persp_norm(P<void> camera, s32 persp_norm);
// func_800015AC: exe/WWFNoMercyRecomp/src/main/native/native_rom_camera.cpp -- Clean native C++ empty_800015AC
void cam_empty_800015AC(void);
// func_800015B4: exe/WWFNoMercyRecomp/src/main/native/native_rom_engine_utils.cpp -- Clean native C++ init_bone
void eng_init_bone(P<void> bone, s32 flags, s32 x, s32 y, s32 z);
// func_8000161C: exe/WWFNoMercyRecomp/src/main/native/native_rom_quads_combat_save.cpp -- Clean native C++ add_to_draw_list_once
void qcs_add_to_draw_list_once(P<void> bone);
// func_80001684: exe/WWFNoMercyRecomp/src/main/native/native_rom_engine_utils.cpp -- Clean native C++ give_bone_draw_object
void eng_give_bone_draw_object(P<void> bone, s32 value);
// func_800016E4: exe/WWFNoMercyRecomp/src/main/native/native_rom_engine_utils.cpp -- Clean native C++ new_vertex_group_record
P<void> eng_new_vertex_group_record(P<void> bone);
// func_80001738: exe/WWFNoMercyRecomp/src/main/native/native_rom_core_helpers.cpp -- Clean native C++ add_bone_draw_object
void core_add_bone_draw_object(P<void> bone);
// func_8000176C: exe/WWFNoMercyRecomp/src/main/native/native_rom_engine_utils.cpp -- Clean native C++ new_scene_record
s32 eng_new_scene_record(void);
// func_800018A4: exe/WWFNoMercyRecomp/src/main/native/native_rom_core_helpers.cpp -- Clean native C++ centre_bone_draw_objects
void core_centre_bone_draw_objects(P<void> bone);
// func_800018E0: exe/WWFNoMercyRecomp/src/main/native/native_rom_hud_ui.cpp -- Clean native C++ split_tint_value
void ui_split_tint_value(P<s8> amount, P<s8> sign, s32 value);
// func_80001918: exe/WWFNoMercyRecomp/src/main/native/native_rom_arena_widgets_anim.cpp -- Clean native C++ set_colour_tint
void awa_set_colour_tint(s32 kind, s32 slot, P<void> colour);
// func_80001A04: exe/WWFNoMercyRecomp/src/main/native/native_rom_arena_widgets_anim.cpp -- Clean native C++ reset_colour_tints
void awa_reset_colour_tints(void);
// func_80001A78: exe/WWFNoMercyRecomp/src/main/native/native_rom_hud_ui.cpp -- Clean native C++ set_current_colour_tint
void ui_set_current_colour_tint(s32 slot, s32 colour);
// func_80001AA4: exe/WWFNoMercyRecomp/src/main/native/native_rom_camera.cpp -- Clean native C++ light_bone_tree
void cam_light_bone_tree(s32 bone, P<void> place, s32 strength, s32 base);
// func_80001B10: exe/WWFNoMercyRecomp/src/main/native/native_rom_combat_ai_audio.cpp -- Clean native C++ shade_bone_tree
void caa_shade_bone_tree(s32 bone);
// func_8000214C: exe/WWFNoMercyRecomp/src/main/native/native_rom_bones_rules_combat.cpp -- Clean native C++ point_is_left_of_on_screen
s32 brc_point_is_left_of_on_screen(P<void> point, P<void> point_2);
// func_800022D8: exe/WWFNoMercyRecomp/src/main/native/native_rom_pfs_menus_combat.cpp -- Clean native C++ compute_draw_object_depths
void pmc_compute_draw_object_depths(void);
// func_80002400: exe/WWFNoMercyRecomp/src/main/native/native_rom_story_scheduler_draw.cpp -- Clean native C++ sort_draw_items
void ssd_sort_draw_items(s32 arg0);
// func_800025B0: exe/WWFNoMercyRecomp/src/main/native/native_rom_story_scheduler_draw.cpp -- Clean native C++ queue_draw_objects_by_tag
void ssd_queue_draw_objects_by_tag(s32 buffer, s32 tag, s32 kind);
// func_80003044: exe/WWFNoMercyRecomp/src/main/native/native_rom_leaf_utils.cpp -- Clean native C++ clear_graphics_task
void util_clear_graphics_task(void);
// func_80003050: exe/WWFNoMercyRecomp/src/main/native/native_rom_misc_helpers.cpp -- Clean native C++ hand_frame_to_graphics_thread
void misc_hand_frame_to_graphics_thread(s32 frame_record);
// func_80003094: exe/WWFNoMercyRecomp/src/main/native/native_rom_misc_helpers.cpp -- Clean native C++ wait_for_graphics_thread_80003094
void misc_wait_for_graphics_thread_80003094(void);
// func_800030D8: exe/WWFNoMercyRecomp/src/main/native/native_rom_short_helpers.cpp -- Clean native C++ call_wait_for_graphics_thread
void sh_call_wait_for_graphics_thread(void);
// func_800030F4: exe/WWFNoMercyRecomp/src/main/native/native_rom_misc_helpers.cpp -- Clean native C++ wait_for_graphics_thread
void misc_wait_for_graphics_thread(void);
// func_80003138: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_combat_fx.cpp -- Clean native C++ graphics_thread_main
void gcf_graphics_thread_main(void);
// func_800033B8: exe/WWFNoMercyRecomp/src/main/native/native_rom_engine_utils.cpp -- Clean native C++ clear_frame_buffers
void eng_clear_frame_buffers(void);
// func_80003420: exe/WWFNoMercyRecomp/src/main/native/native_rom_gfx_editor_ai.cpp -- Clean native C++ start_sound_system
void gea_start_sound_system(void);
// func_80003644: exe/WWFNoMercyRecomp/src/main/native/native_rom_audio.cpp -- Clean native C++ start_sound_unless_off
s32 aud_start_sound_unless_off(s32 sound);
// func_8000367C: exe/WWFNoMercyRecomp/src/main/native/native_rom_audio.cpp -- Clean native C++ play_sound
s32 aud_play_sound(s32 sound, s32 volume, s32 pan, s32 reuse, s32 priority);
// func_800036DC: exe/WWFNoMercyRecomp/src/main/native/native_rom_audio.cpp -- Clean native C++ stop_sound_and_mute
void aud_stop_sound_and_mute(void);
// func_80003714: exe/WWFNoMercyRecomp/src/main/native/native_rom_short_helpers.cpp -- Clean native C++ set_stereo
void sh_set_stereo(s32 stereo);
// func_80003734: exe/WWFNoMercyRecomp/src/main/native/native_rom_audio.cpp -- Clean native C++ sound_is_playing
s32 aud_sound_is_playing(s32 handle);
// func_80003754: exe/WWFNoMercyRecomp/src/main/native/native_rom_audio.cpp -- Clean native C++ start_music
s32 aud_start_music(s32 song);
// func_80003848: exe/WWFNoMercyRecomp/src/main/native/native_rom_gfx_text_audio.cpp -- Clean native C++ start_music_from_bank
s32 gta_start_music_from_bank(s32 sound, s32 level, s32 arg2, s32 arg3, s32 arg4);
// func_8000390C: exe/WWFNoMercyRecomp/src/main/native/native_rom_audio.cpp -- Clean native C++ music_is_playing
s32 aud_music_is_playing(void);
// func_80003944: exe/WWFNoMercyRecomp/src/main/native/native_rom_engine_utils.cpp -- Clean native C++ apply_volume_setting
void eng_apply_volume_setting(s32 setting);
// func_8000399C: exe/WWFNoMercyRecomp/src/main/native/native_rom_leaf_utils.cpp -- Clean native C++ volume_setting
s32 util_volume_setting(void);
// func_800039B0: exe/WWFNoMercyRecomp/src/main/native/native_rom_audio.cpp -- Clean native C++ music_level
s32 aud_music_level(void);
// func_800039BC: exe/WWFNoMercyRecomp/src/main/native/native_rom_cards_hud_sound.cpp -- Clean native C++ set_music_volume
void chs_set_music_volume(s32 volume);
// func_80003A38: exe/WWFNoMercyRecomp/src/main/native/native_rom_engine_utils.cpp -- Clean native C++ apply_second_volume_setting
void eng_apply_second_volume_setting(s32 setting);
// func_80003A90: exe/WWFNoMercyRecomp/src/main/native/native_rom_leaf_utils.cpp -- Clean native C++ second_volume_setting
s32 util_second_volume_setting(void);
// func_80003AB0: exe/WWFNoMercyRecomp/src/main/native/native_rom_hud_flash_story.cpp -- Clean native C++ load_file_table
void hfs_load_file_table(void);
// func_80003D64: exe/WWFNoMercyRecomp/src/main/native/native_rom_mem_str.cpp -- Clean native C++ unpack_lzss
void mem_unpack_lzss(P<s32> source, P<u8> destination);
// func_80003E90: exe/WWFNoMercyRecomp/src/main/native/native_rom_save_story.cpp -- Clean native C++ flash_page_sector
u32 save_flash_page_sector(s32 page);
// func_80003EA4: exe/WWFNoMercyRecomp/src/main/native/native_rom_save_story.cpp -- Clean native C++ flash_sector_first_page
s32 save_flash_sector_first_page(s32 sector);
// func_80003EB0: exe/WWFNoMercyRecomp/src/main/native/native_rom_save_story.cpp -- Clean native C++ flash_sector_distance
s32 save_flash_sector_distance(s32 from_page, s32 to_page);
// func_80003F18: exe/WWFNoMercyRecomp/src/main/native/native_rom_save_story.cpp -- Clean native C++ set_flash_stop_page
void save_set_flash_stop_page(s32 page);
// func_80003F24: exe/WWFNoMercyRecomp/src/main/native/native_rom_save_story.cpp -- Clean native C++ set_flash_resume_page
void save_set_flash_resume_page(s32 page);
// func_80003F30: exe/WWFNoMercyRecomp/src/main/native/native_rom_save_story.cpp -- Clean native C++ set_flash_next_page
void save_set_flash_next_page(s32 page);
// func_80003F3C: exe/WWFNoMercyRecomp/src/main/native/native_rom_save_story.cpp -- Clean native C++ move_flash_write_to_next_sector
s32 save_move_flash_write_to_next_sector(void);
// func_80003F84: exe/WWFNoMercyRecomp/src/main/native/native_rom_save_story.cpp -- Clean native C++ next_flash_write_page
s32 save_next_flash_write_page(void);
// func_8000401C: exe/WWFNoMercyRecomp/src/main/native/native_rom_mem_str.cpp -- Clean native C++ block_checksum
s32 mem_block_checksum(P<s32> block);
// func_80004054: exe/WWFNoMercyRecomp/src/main/native/native_rom_bones_rules_combat.cpp -- Clean native C++ write_flash_page
s32 brc_write_flash_page(s32 page);
// func_80004148: exe/WWFNoMercyRecomp/src/main/native/native_rom_hud_flash_story.cpp -- Clean native C++ read_flash_page
s32 hfs_read_flash_page(s32 page);
// func_8000423C: exe/WWFNoMercyRecomp/src/main/native/native_rom_story_scheduler_draw.cpp -- Clean native C++ map_flash_save_blocks
s32 ssd_map_flash_save_blocks(void);
// func_80004368: exe/WWFNoMercyRecomp/src/main/native/native_rom_quads_combat_save.cpp -- Clean native C++ flash_header_is_valid
s32 qcs_flash_header_is_valid(P<void> page);
// func_800043D0: exe/WWFNoMercyRecomp/src/main/native/native_rom_bones_rules_combat.cpp -- Clean native C++ find_flash_header
s32 brc_find_flash_header(void);
// func_800044D8: exe/WWFNoMercyRecomp/src/main/native/native_rom_save_story.cpp -- Clean native C++ erase_flash_sector
s32 save_erase_flash_sector(s32 page);
// func_80004534: exe/WWFNoMercyRecomp/src/main/native/native_rom_tournament_fx_save.cpp -- Clean native C++ write_flash_header
s32 tfs_write_flash_header(s32 first_page);
// func_8000461C: exe/WWFNoMercyRecomp/src/main/native/native_rom_search_loops_save.cpp -- Clean native C++ write_save_block_to_flash
s32 sls_write_save_block_to_flash(s32 block, s32 previous, s32 oldest);
// func_80004714: exe/WWFNoMercyRecomp/src/main/native/native_rom_search_loops_save.cpp -- Clean native C++ write_save_to_flash
s32 sls_write_save_to_flash(s32 arg0);
// func_80004858: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_ai_menus.cpp -- Clean native C++ write_save_block_if_changed
s32 gam_write_save_block_if_changed(s32 block, s32 previous);
// func_800049E8: exe/WWFNoMercyRecomp/src/main/native/native_rom_gfx_editor_ai.cpp -- Clean native C++ commit_save_to_flash
s32 gea_commit_save_to_flash(void);
// func_80004B7C: exe/WWFNoMercyRecomp/src/main/native/native_rom_save_story.cpp -- Clean native C++ read_save_block_from_flash
s32 save_read_block_from_flash(s32 page, s32 block, s32 length);
// func_80004C28: exe/WWFNoMercyRecomp/src/main/native/native_rom_save_story.cpp -- Clean native C++ open_flash_save
s32 save_open_flash(s32 image, s32 size);
// func_80004CCC: exe/WWFNoMercyRecomp/src/main/native/native_rom_save_story.cpp -- Clean native C++ forget_flash_save_image
s32 save_forget_flash_image(void);
// func_80004CE4: exe/WWFNoMercyRecomp/src/main/native/native_rom_hud_flash_story.cpp -- Clean native C++ format_flash_save
s32 hfs_format_flash_save(void);
// func_80004DD8: exe/WWFNoMercyRecomp/src/main/native/native_rom_audio_gfx_menus.cpp -- Clean native C++ load_save_from_flash
s32 agm_load_save_from_flash(void);
// func_80004FE0: exe/WWFNoMercyRecomp/src/main/native/native_rom_engine_utils.cpp -- Clean native C++ gb_cart_is_ours
s32 eng_gb_cart_is_ours(void);
// func_80005034: exe/WWFNoMercyRecomp/src/main/native/native_rom_search_loops_save.cpp -- Clean native C++ open_transfer_pak
s32 sls_open_transfer_pak(s32 channel);
// func_8000512C: exe/WWFNoMercyRecomp/src/main/native/native_rom_misc_helpers.cpp -- Clean native C++ close_transfer_pak
void misc_close_transfer_pak(void);
// func_8000516C: exe/WWFNoMercyRecomp/src/main/native/native_rom_core_helpers.cpp -- Clean native C++ gb_ram_range_ok
s32 core_gb_ram_range_ok(u32 address, s32 size);
// func_800051A8: exe/WWFNoMercyRecomp/src/main/native/native_rom_core_helpers.cpp -- Clean native C++ enable_gb_cart_ram
s32 core_enable_gb_cart_ram(void);
// func_80005248: exe/WWFNoMercyRecomp/src/main/native/native_rom_ai_menus_audio.cpp -- Clean native C++ read_gb_cart_ram
s32 ama_read_gb_cart_ram(s32 channel, s32 buffer, s32 address, s32 size);
// func_80005390: exe/WWFNoMercyRecomp/src/main/native/native_rom_story_scheduler_draw.cpp -- Clean native C++ write_gb_cart_ram
s32 ssd_write_gb_cart_ram(s32 channel, s32 buffer, s32 address, s32 size);
// func_800054C0: exe/WWFNoMercyRecomp/src/main/native/native_rom_leaf_utils.cpp -- Clean native C++ transfer_pak_result
s32 util_transfer_pak_result(void);
// func_800054CC: exe/WWFNoMercyRecomp/src/main/native/native_rom_leaf_utils.cpp -- Clean native C++ transfer_pak_status
u32 util_transfer_pak_status(void);
// func_800054E0: exe/WWFNoMercyRecomp/src/main/native/native_rom_math.cpp -- Clean native C++ arc_tangent
f32 math_atanf(f32 x);
// func_800055D8: exe/WWFNoMercyRecomp/src/main/native/native_rom_math.cpp -- Clean native C++ arc_tangent_2
f32 math_atan2f(f32 y, f32 x);
// func_8000567C: exe/WWFNoMercyRecomp/src/main/native/native_rom_math.cpp -- Clean native C++ float_abs
f32 math_fabsf(f32 value);
// func_800056A4: exe/WWFNoMercyRecomp/src/main/native/native_rom_misc_helpers.cpp -- Clean native C++ absolute_value
s32 misc_absolute_value(s32 value);
// func_800056C0: exe/WWFNoMercyRecomp/src/main/native/native_rom_controllers.cpp -- Clean native C++ init_controllers
s32 ctrl_init_controllers(void);
// func_80005818: exe/WWFNoMercyRecomp/src/main/native/native_rom_controllers.cpp -- Clean native C++ update_controller_state
void ctrl_update_state(s32 arg0);
// func_80005BD8: exe/WWFNoMercyRecomp/src/main/native/native_rom_controllers.cpp -- Clean native C++ set_active_controllers
void ctrl_set_active_controllers(s32 mask);
// func_80005BE4: exe/WWFNoMercyRecomp/src/main/native/native_rom_misc_helpers.cpp -- Clean native C++ take_shared_lock
s32 misc_take_shared_lock(void);
// func_80005C28: exe/WWFNoMercyRecomp/src/main/native/native_rom_short_helpers.cpp -- Clean native C++ release_shared_lock
void sh_release_shared_lock(void);
// func_80005C54: exe/WWFNoMercyRecomp/src/main/native/native_rom_controllers.cpp -- Clean native C++ init_rumble_pak
void ctrl_init_rumble_pak(s32 channel);
// func_80005D34: exe/WWFNoMercyRecomp/src/main/native/native_rom_weapons_rules.cpp -- Clean native C++ start_rumble
void wr_start_rumble(s32 channel);
// func_80005D64: exe/WWFNoMercyRecomp/src/main/native/native_rom_weapons_rules.cpp -- Clean native C++ stop_rumble
void wr_stop_rumble(s32 channel);
// func_80005DA4: exe/WWFNoMercyRecomp/src/main/native/native_rom_weapons_rules.cpp -- Clean native C++ reset_all_rumble
void wr_reset_all_rumble(s32 value);
// func_80005DE8: exe/WWFNoMercyRecomp/src/main/native/native_rom_engine_utils.cpp -- Clean native C++ keep_pak_functions_linked
s32 eng_keep_pak_functions_linked(void);
// func_80005EC0: exe/WWFNoMercyRecomp/src/main/native/native_rom_wrestler_helpers.cpp -- Clean native C++ pack_moveset
void wh_pack_moveset(s32 moves, s32 packed, s32 arg2, s32 packed_2);
// func_80005F50: exe/WWFNoMercyRecomp/src/main/native/native_rom_gfx_editor_ai.cpp -- Clean native C++ write_bits_msb_first
s32 gea_write_bits_msb_first(s32 buffer, u32 value_hi, u32 value_lo, s32 count, s32 go);
// func_80006154: exe/WWFNoMercyRecomp/src/main/native/native_rom_menus_ai_fx_pfs.cpp -- Clean native C++ read_bits_msb_first
u64 maf_read_bits_msb_first(s32 buffer, s32 count, s32 go);
// func_800063BC: exe/WWFNoMercyRecomp/src/main/native/native_rom_story_scheduler_draw.cpp -- Clean native C++ read_ability_fields
void ssd_read_ability_fields(P<void> out, s32 packed);
// func_800067CC: exe/WWFNoMercyRecomp/src/main/native/native_rom_hud_tiles_menus_ai.cpp -- Clean native C++ pack_moveset_slots
void htm_pack_moveset_slots(s32 moves, s32 packed, P<u16> kind);
// func_80006B40: exe/WWFNoMercyRecomp/src/main/native/native_rom_clean_final_goto.cpp -- Clean native C++ pack_ability_fields
void cfg_pack_ability_fields(P<void> out, s32 packed);
// func_800078B8: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_combat_editor.cpp -- Clean native C++ unpack_abilities
void gce_unpack_abilities(s32 packed, P<u16> out);
// func_80007E40: exe/WWFNoMercyRecomp/src/main/native/native_rom_gfx_text_audio.cpp -- Clean native C++ character_index
s32 gta_character_index(s32 c);
// func_80007E7C: exe/WWFNoMercyRecomp/src/main/native/native_rom_bones_rules_combat.cpp -- Clean native C++ to_wide_characters
P<u8> brc_to_wide_characters(P<u8> destination, P<u8> text, s32 max_chars);
// func_80007F34: exe/WWFNoMercyRecomp/src/main/native/native_rom_gfx_text_audio.cpp -- Clean native C++ character_size
s32 gta_character_size(P<u8> text);
// func_80007F80: exe/WWFNoMercyRecomp/src/main/native/native_rom_leaf_utils.cpp -- Clean native C++ hex_digit_address
s32 util_hex_digit_address(s32 value);
// func_80007F94: exe/WWFNoMercyRecomp/src/main/native/native_rom_mem_str.cpp -- Clean native C++ copy_string
P<u8> str_copy(P<u8> destination, P<u8> source);
// func_80007FB8: exe/WWFNoMercyRecomp/src/main/native/native_rom_mem_str.cpp -- Clean native C++ append_string
P<u8> str_append(P<u8> destination, s32 source);
// func_80007FF8: exe/WWFNoMercyRecomp/src/main/native/native_rom_cards_hud_sound.cpp -- Clean native C++ skip_text_line
P<u8> chs_skip_text_line(P<u8> text);
// func_8000805C: exe/WWFNoMercyRecomp/src/main/native/native_rom_cards_hud_sound.cpp -- Clean native C++ count_text_lines
s32 chs_count_text_lines(P<u8> text);
// func_800080B8: exe/WWFNoMercyRecomp/src/main/native/native_rom_arena_widgets_anim.cpp -- Clean native C++ write_space_escapes
P<s8> awa_write_space_escapes(P<s8> destination, s32 pixels);
// func_80008110: exe/WWFNoMercyRecomp/src/main/native/native_rom_arena_widgets_anim.cpp -- Clean native C++ find_text_record
P<void> awa_find_text_record(s32 text, s32 style);
// func_80008184: exe/WWFNoMercyRecomp/src/main/native/native_rom_gfx_text_audio.cpp -- Clean native C++ make_text_texture
s32 gta_make_text_texture(s32 text, s32 style);
// func_80008214: exe/WWFNoMercyRecomp/src/main/native/native_rom_hud_ui.cpp -- Clean native C++ release_text_record
void ui_release_text_record(P<void> record);
// func_80008228: exe/WWFNoMercyRecomp/src/main/native/native_rom_search_loops_save.cpp -- Clean native C++ wide_character_index
s32 sls_wide_character_index(P<void> c);
// func_80008274: exe/WWFNoMercyRecomp/src/main/native/native_rom_menus_pages.cpp -- Clean native C++ wide_character_entry
s32 menu_wide_character_entry(s32 c);
// func_800082A8: exe/WWFNoMercyRecomp/src/main/native/native_rom_quads_combat_save.cpp -- Clean native C++ pack_bits
void qcs_pack_bits(s32 value, s32 bits, s32 buffer, P<s32> position);
// func_80008350: exe/WWFNoMercyRecomp/src/main/native/native_rom_gfx_text_audio.cpp -- Clean native C++ unpack_bits
s32 gta_unpack_bits(s32 bits, s32 buffer, P<s32> position);
// func_800083BC: exe/WWFNoMercyRecomp/src/main/native/native_rom_tournament_fx_save.cpp -- Clean native C++ pack_text_7bit
void tfs_pack_text_7bit(s32 packed, P<u8> text, s32 count);
// func_80008468: exe/WWFNoMercyRecomp/src/main/native/native_rom_cards_hud_sound.cpp -- Clean native C++ unpack_text_7bit
void chs_unpack_text_7bit(P<s8> text, s32 packed, s32 count);
// func_800084E0: exe/WWFNoMercyRecomp/src/main/native/native_rom_arena_widgets_anim.cpp -- Clean native C++ font_glyph
s32 awa_font_glyph(P<u8> c, s32 style);
// func_80008594: exe/WWFNoMercyRecomp/src/main/native/native_rom_audio_gfx_menus.cpp -- Clean native C++ character_pixel_width
s32 agm_character_pixel_width(s32 c, s32 style);
// func_80008630: exe/WWFNoMercyRecomp/src/main/native/native_rom_core_helpers.cpp -- Clean native C++ digit_value
s32 core_digit_value(s32 character);
// func_80008694: exe/WWFNoMercyRecomp/src/main/native/native_rom_arena_widgets_anim.cpp -- Clean native C++ hash_text_request
void awa_hash_text_request(P<void> request);
// func_80008720: exe/WWFNoMercyRecomp/src/main/native/native_rom_search_loops_save.cpp -- Clean native C++ escape_name_superstar
s32 sls_escape_name_superstar(P<void> text);
// func_80008824: exe/WWFNoMercyRecomp/src/main/native/native_rom_search_loops_save.cpp -- Clean native C++ escape_name_costume
s32 sls_escape_name_costume(P<void> escape);
// func_800088D4: exe/WWFNoMercyRecomp/src/main/native/native_rom_cards_hud_sound.cpp -- Clean native C++ escape_name_width
s32 chs_escape_name_width(s32 escape, s32 style);
// func_80008968: exe/WWFNoMercyRecomp/src/main/native/native_rom_bones_rules_combat.cpp -- Clean native C++ draw_escape_name_into_texture
s32 brc_draw_escape_name_into_texture(s32 escape, s32 arg1, s32 x, s32 arg3, s32 arg4, s32 style);
// func_80008A58: exe/WWFNoMercyRecomp/src/main/native/native_rom_hud_flash_story.cpp -- Clean native C++ text_colour_index
u32 hfs_text_colour_index(s32 letter);
// func_80008AEC: exe/WWFNoMercyRecomp/src/main/native/native_rom_menus_ai_fx_pfs.cpp -- Clean native C++ draw_glyph_into_texture
s32 maf_draw_glyph_into_texture(s32 c, s32 arg1, s32 arg2, s32 arg3, s32 arg4, s32 style);
// func_80008D50: exe/WWFNoMercyRecomp/src/main/native/native_rom_menus_widgets.cpp -- Clean native C++ entry_in_table_80063560
s32 mn_entry_in_table_80063560(s32 index);
// func_80008D6C: exe/WWFNoMercyRecomp/src/main/native/native_rom_audio_gfx_menus.cpp -- Clean native C++ draw_icon_into_texture
s32 agm_draw_icon_into_texture(s32 code, s32 image, s32 x, s32 y, s32 pitch, s32 style);
// func_80008E9C: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_combat_fx.cpp -- Clean native C++ measure_text_texture
void gcf_measure_text_texture(P<void> record, s32 arg1);
// func_800090CC: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_combat_fx.cpp -- Clean native C++ draw_text_into_texture
void gcf_draw_text_into_texture(P<void> record, s32 style);
// func_80009444: exe/WWFNoMercyRecomp/src/main/native/native_rom_search_loops_save.cpp -- Clean native C++ outline_neighbours
s32 sls_outline_neighbours(P<void> picture, s32 x, s32 y, s32 pair, s32 row_bytes);
// func_80009644: exe/WWFNoMercyRecomp/src/main/native/native_rom_leaf_utils.cpp -- Clean native C++ no_unit_suffix
s32 util_no_unit_suffix(void);
// func_8000964C: exe/WWFNoMercyRecomp/src/main/native/native_rom_leaf_utils.cpp -- Clean native C++ empty_8000964C
void util_empty_8000964C(void);
// func_80009654: exe/WWFNoMercyRecomp/src/main/native/native_rom_engine_utils.cpp -- Clean native C++ highest_digit_place
s32 eng_highest_digit_place(s32 value, s32 options);
// func_800096D0: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_loops_combat.cpp -- Clean native C++ format_number
P<u8> glc_format_number(P<u8> destination, s32 value, s32 options);
// func_80009934: exe/WWFNoMercyRecomp/src/main/native/native_rom_misc_helpers.cpp -- Clean native C++ measure_text
s32 misc_measure_text(s32 text, s32 style, s32 max_lines);
// func_80009958: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_ai_menus.cpp -- Clean native C++ measure_text_lines
s32 gam_measure_text_lines(P<void> text, s32 style, s32 widths, s32 max_lines);
// func_80009B30: exe/WWFNoMercyRecomp/src/main/native/native_rom_ai_menus_audio.cpp -- Clean native C++ slant_text_texture_lines
void ama_slant_text_texture_lines(P<void> record, s32 style);
// func_80009B80: exe/WWFNoMercyRecomp/src/main/native/native_rom_story_scheduler_draw.cpp -- Clean native C++ slant_text_texture
void ssd_slant_text_texture(P<void> picture);
// func_80009C94: exe/WWFNoMercyRecomp/src/main/native/native_rom_story_scheduler_draw.cpp -- Clean native C++ outline_text_texture_once
void ssd_outline_text_texture_once(P<void> picture, s32 scratch, u32 colour);
// func_80009DD0: exe/WWFNoMercyRecomp/src/main/native/native_rom_quads_combat_save.cpp -- Clean native C++ outline_text_texture
void qcs_outline_text_texture(s32 picture, s32 scratch, s32 mode);
// func_80009E88: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_loops_combat.cpp -- Clean native C++ find_text_texture_entry
P<s32> glc_find_text_texture_entry(s32 text, s32 style);
// func_80009F6C: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_ai_menus.cpp -- Clean native C++ build_text_texture
s32 gam_build_text_texture(s32 text, s32 style);
// func_8000A1BC: exe/WWFNoMercyRecomp/src/main/native/native_rom_arena_widgets_anim.cpp -- Clean native C++ free_text_texture
void awa_free_text_texture(P<void> record);
// func_8000A220: exe/WWFNoMercyRecomp/src/main/native/native_rom_hud_ui.cpp -- Clean native C++ release_text_texture_entry
void ui_release_text_texture_entry(P<u32> entry);
// func_8000A280: exe/WWFNoMercyRecomp/src/main/native/native_rom_cards_hud_sound.cpp -- Clean native C++ free_released_text_textures
void chs_free_released_text_textures(void);
// func_8000A2F8: exe/WWFNoMercyRecomp/src/main/native/native_rom_hud_ui.cpp -- Clean native C++ free_all_text_texture_pictures
void ui_free_all_text_texture_pictures(void);
// func_8000A358: exe/WWFNoMercyRecomp/src/main/native/native_rom_hud_ui.cpp -- Clean native C++ free_text_texture_for
s32 ui_free_text_texture_for(s32 text, s32 style);
// func_8000A388: exe/WWFNoMercyRecomp/src/main/native/native_rom_hud_ui.cpp -- Clean native C++ release_text_texture
s32 ui_release_text_texture(s32 text, s32 style);
// func_8000A3B8: exe/WWFNoMercyRecomp/src/main/native/native_rom_arena_widgets_anim.cpp -- Clean native C++ load_shared_palette
void awa_load_shared_palette(P<P<s32>> display_list);
// func_8000A4DC: exe/WWFNoMercyRecomp/src/main/native/native_rom_hud_flash_story.cpp -- Clean native C++ load_fonts
void hfs_load_fonts(s32 load);
// func_8000A5C4: exe/WWFNoMercyRecomp/src/main/native/native_rom_hud_ui.cpp -- Clean native C++ free_text_system
void ui_free_text_system(void);
// func_8000A638: exe/WWFNoMercyRecomp/src/main/native/native_rom_cards_hud_sound.cpp -- Clean native C++ count_text_texture_entries
s32 chs_count_text_texture_entries(s32 which);
// func_8000A690: exe/WWFNoMercyRecomp/src/main/native/native_rom_search_loops_save.cpp -- Clean native C++ find_superstar_record
s32 sls_find_superstar_record(s32 id, s32 costume);
// func_8000A7D0: exe/WWFNoMercyRecomp/src/main/native/native_rom_leaf_utils.cpp -- Clean native C++ always_zero_8000A7D0
s32 util_always_zero_8000A7D0(void);
// func_8000A830: exe/WWFNoMercyRecomp/src/main/native/native_rom_menus_pages.cpp -- Clean native C++ superstar_name
s32 menu_superstar_name(s32 id, s32 costume);
// func_8000A888: exe/WWFNoMercyRecomp/src/main/native/native_rom_menus_pages.cpp -- Clean native C++ superstar_short_name
s32 menu_superstar_short_name(s32 id, s32 costume);
// func_8000A8E0: exe/WWFNoMercyRecomp/src/main/native/native_rom_menus_widgets.cpp -- Clean native C++ superstar_nickname
s32 mn_superstar_nickname(s32 id, s32 costume);
// func_8000A900: exe/WWFNoMercyRecomp/src/main/native/native_rom_core_helpers.cpp -- Clean native C++ superstar_packed_looks
s32 core_superstar_packed_looks(s32 id, s32 costume);
// func_8000A958: exe/WWFNoMercyRecomp/src/main/native/native_rom_core_helpers.cpp -- Clean native C++ superstar_height
u32 core_superstar_height(s32 id, s32 costume);
// func_8000A9A8: exe/WWFNoMercyRecomp/src/main/native/native_rom_core_helpers.cpp -- Clean native C++ size_code_scale
s32 core_size_code_scale(u32 code);
// func_8000AA24: exe/WWFNoMercyRecomp/src/main/native/native_rom_core_helpers.cpp -- Clean native C++ superstar_size
u32 core_superstar_size(s32 id, s32 costume);
// func_8000AA80: exe/WWFNoMercyRecomp/src/main/native/native_rom_engine_utils.cpp -- Clean native C++ superstar_weight
u32 eng_superstar_weight(s32 id, s32 costume);
// func_8000ABC8: exe/WWFNoMercyRecomp/src/main/native/native_rom_lookup_dispatch.cpp -- Clean native C++ unpack_moveset_query
s32 lkd_unpack_moveset_query(s32 moveset, s32 which, s32 index);
// func_8000AD94: exe/WWFNoMercyRecomp/src/main/native/native_rom_misc_helpers.cpp -- Clean native C++ superstar_ability
s32 misc_superstar_ability(s32 id, s32 index);
// func_8000ADC8: exe/WWFNoMercyRecomp/src/main/native/native_entrance_taunt.cpp -- imported World Tour / VPW64 / VPW2 wrestlers with generic stage taunt play their own main taunt on stage
s32 entrance_stage_taunt_query(s32 id, s32 index);
// func_8000ADFC: exe/WWFNoMercyRecomp/src/main/native/native_rom_menus_widgets.cpp -- Clean native C++ superstar_select_page
s32 mn_superstar_select_page(s32 id);
// func_8000AEC8: exe/WWFNoMercyRecomp/src/main/native/native_rom_menus_widgets.cpp -- Clean native C++ select_page_superstar
u32 mn_select_page_superstar(s32 page, s32 position);
// func_8000AEE8: exe/WWFNoMercyRecomp/src/main/native/native_rom_menus_widgets.cpp -- Clean native C++ select_box_ordinal
u32 mn_select_box_ordinal(s32 page, s32 box);
// func_8000AF08: exe/WWFNoMercyRecomp/src/main/native/native_rom_cards_hud_sound.cpp -- Clean native C++ paired_ordinal_value
s32 chs_paired_ordinal_value(s32 id);
// func_8000AF68: exe/WWFNoMercyRecomp/src/main/native/native_rom_wrestler_anim.cpp -- Clean native C++ caw_slot_number
s32 wrs_caw_slot_number(s32 id);
// func_8000AFC4: exe/WWFNoMercyRecomp/src/main/native/native_rom_menus_widgets.cpp -- Clean native C++ is_not_edit_buffer_id
s32 mn_is_not_edit_buffer_id(s32 id);
// func_8000AFD4: exe/WWFNoMercyRecomp/src/main/native/native_rom_hud_ui.cpp -- Clean native C++ copy_names_string
void ui_copy_names_string(s32 destination, s32 name_number);
// func_8000B168: exe/WWFNoMercyRecomp/src/main/native/native_rom_menus_pages.cpp -- Clean native C++ load_roster_files
void menu_load_roster_files(void);
// func_8000B1C4: exe/WWFNoMercyRecomp/src/main/native/native_rom_menus_pages.cpp -- Clean native C++ free_roster_files
void menu_free_roster_files(void);
// func_8000B1FC: exe/WWFNoMercyRecomp/src/main/native/native_rom_menus_pages.cpp -- Clean native C++ load_names_file
void menu_load_names_file(void);
// func_8000B250: exe/WWFNoMercyRecomp/src/main/native/native_rom_menus_widgets.cpp -- Clean native C++ free_names_file
void mn_free_names_file(void);
// func_8000B280: exe/WWFNoMercyRecomp/src/main/native/native_rom_gfx_text_audio.cpp -- Clean native C++ set_up_roster
void gta_set_up_roster(void);
// func_8000B314: exe/WWFNoMercyRecomp/src/main/native/native_rom_menus_pages.cpp -- Clean native C++ free_roster
void menu_free_roster(void);
// func_8000B354: exe/WWFNoMercyRecomp/src/main/native/native_rom_pfs_menus_combat.cpp -- Clean native C++ set_up_edit_buffers
void pmc_set_up_edit_buffers(void);
// func_8000B468: exe/WWFNoMercyRecomp/src/main/native/native_rom_menus_pages.cpp -- Clean native C++ free_edit_buffers
void menu_free_edit_buffers(void);
// func_8000B530: exe/WWFNoMercyRecomp/src/main/native/native_rom_menus_widgets.cpp -- Clean native C++ superstar_roster_record
s32 mn_superstar_roster_record(s32 id, s32 costume);
// func_8000B5E8: exe/WWFNoMercyRecomp/src/main/native/native_rom_wrestler_helpers.cpp -- Clean native C++ superstar_moveset
s32 wh_superstar_moveset(s32 id);
// func_8000B60C: exe/WWFNoMercyRecomp/src/main/native/native_rom_gfx_editor_ai.cpp -- Clean native C++ pack_looks_into_record
void gea_pack_looks_into_record(s32 record, P<void> looks);
// func_8000B780: exe/WWFNoMercyRecomp/src/main/native/native_rom_cards_hud_sound.cpp -- Clean native C++ names_into_record
void chs_names_into_record(s32 record, s32 name_number);
// func_8000BA58: exe/WWFNoMercyRecomp/src/main/native/native_rom_gfx_text_audio.cpp -- Clean native C++ copy_names_to_all_costumes
void gta_copy_names_to_all_costumes(s32 id);
// func_8000BAD8: exe/WWFNoMercyRecomp/src/main/native/native_rom_gfx_text_audio.cpp -- Clean native C++ fill_match_record_from_superstar
void gta_fill_match_record_from_superstar(s32 superstar, s32 costume, P<void> record);
// func_8000BBD0: exe/WWFNoMercyRecomp/src/main/native/native_rom_misc_helpers.cpp -- Clean native C++ entrance_video
u32 misc_entrance_video(s32 id, s32 costume);
// func_8000BBF0: exe/WWFNoMercyRecomp/src/main/native/native_rom_menus_widgets.cpp -- Clean native C++ entry_in_table_80069798
s32 mn_entry_in_table_80069798(s32 index);
// func_8000BC10: exe/WWFNoMercyRecomp/src/main/native/native_rom_search_loops_save.cpp -- Clean native C++ acquire_shared_palette_file
s32 sls_acquire_shared_palette_file(s32 file);
// func_8000BD18: exe/WWFNoMercyRecomp/src/main/native/native_rom_search_loops_save.cpp -- Clean native C++ acquire_shared_file
s32 sls_acquire_shared_file(s32 file);
// func_8000BDF0: exe/WWFNoMercyRecomp/src/main/native/native_rom_bones_rules_combat.cpp -- Clean native C++ release_shared_file
void brc_release_shared_file(s32 data);
// func_8000BE8C: exe/WWFNoMercyRecomp/src/main/native/native_rom_misc_helpers.cpp -- Clean native C++ walk_shared_files
void misc_walk_shared_files(void);
// func_8000BEB0: exe/WWFNoMercyRecomp/src/main/native/native_rom_audio_gfx_menus.cpp -- Clean native C++ write_mesh_triangle_list
void agm_write_mesh_triangle_list(P<void> part, s32 mesh_file);
// func_8000C02C: exe/WWFNoMercyRecomp/src/main/native/native_rom_audio_gfx_menus.cpp -- Clean native C++ write_pose_mesh_triangle_list
void agm_write_pose_mesh_triangle_list(P<void> entry, s32 mesh_file);
// func_8000C1A8: exe/WWFNoMercyRecomp/src/main/native/native_rom_story_scheduler_draw.cpp -- Clean native C++ convert_mesh_points
void ssd_convert_mesh_points(P<s16> vertices, P<void> mesh);
// func_8000C314: exe/WWFNoMercyRecomp/src/main/native/native_rom_gfx_text_audio.cpp -- Clean native C++ allocate_part_buffers
void gta_allocate_part_buffers(P<void> part, s32 points, s32 count_a, s32 count_b);
// func_8000C398: exe/WWFNoMercyRecomp/src/main/native/native_rom_search_loops_save.cpp -- Clean native C++ load_mesh
void sls_load_mesh(P<void> part, s32 file);
// func_8000C4FC: exe/WWFNoMercyRecomp/src/main/native/native_rom_mem_str.cpp -- Clean native C++ clear_part
void mem_clear_part(P<void> part);
// func_8000C548: exe/WWFNoMercyRecomp/src/main/native/native_rom_misc_helpers.cpp -- Clean native C++ set_up_bone
void misc_set_up_bone(s32 bone, s32 part, s32 kind, s32 x, s32 y, s32 z);
// func_8000C58C: exe/WWFNoMercyRecomp/src/main/native/native_rom_bones_rules_combat.cpp -- Clean native C++ set_up_bone_part
void brc_set_up_bone_part(P<void> bone, P<void> part, s32 pool, s32 mesh, s32 parent_bone, s32 child_bone, s32 next_bone);
// func_8000C674: exe/WWFNoMercyRecomp/src/main/native/native_rom_audio_gfx_menus.cpp -- Clean native C++ palette_to_greyscale
void agm_palette_to_greyscale(P<u16> palette, s32 count);
// func_8000C7EC: exe/WWFNoMercyRecomp/src/main/native/native_rom_pfs_menus_combat.cpp -- Clean native C++ point_colours_to_greyscale
void pmc_point_colours_to_greyscale(s32 points, s32 count);
// func_8000C8CC: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_loops_combat.cpp -- Clean native C++ load_part_picture_files
void glc_load_part_picture_files(P<void> part, s32 picture, s32 palette);
// func_8000CA18: exe/WWFNoMercyRecomp/src/main/native/native_rom_misc_helpers.cpp -- Clean native C++ set_part_picture
void misc_set_part_picture(s32 part, s32 texture, s32 palette);
// func_8000CA58: exe/WWFNoMercyRecomp/src/main/native/native_rom_misc_helpers.cpp -- Clean native C++ set_part_shared_picture
void misc_set_part_shared_picture(P<void> part, s32 picture, s32 palette);
// func_8000CAA8: exe/WWFNoMercyRecomp/src/main/native/native_rom_engine_utils.cpp -- Clean native C++ release_part_shared_picture
void eng_release_part_shared_picture(P<void> part);
// func_8000CAF8: exe/WWFNoMercyRecomp/src/main/native/native_rom_hud_tiles_menus_ai.cpp -- Clean native C++ stamp_picture_on_part
void htm_stamp_picture_on_part(P<void> part, s32 picture, s32 palette, s32 first_colour, u8 colours, s32 row, s8 start_row);
// func_8000CEEC: exe/WWFNoMercyRecomp/src/main/native/native_rom_hud_tiles_menus_ai.cpp -- Clean native C++ paint_picture_onto_part
void htm_paint_picture_onto_part(P<void> part, s32 picture_file, s32 palette_file, s32 colour_offset, u8 colour_count, u8 first_colour, u8 on_top);
// func_8000D230: exe/WWFNoMercyRecomp/src/main/native/native_rom_short_helpers.cpp -- Clean native C++ mirror_part_picture
void sh_mirror_part_picture(P<void> part);
// func_8000D24C: exe/WWFNoMercyRecomp/src/main/native/native_rom_misc_helpers.cpp -- Clean native C++ set_draw_object_mesh
void misc_set_draw_object_mesh(P<void> object, s32 base, s32 count, s32 first_point);
// func_8000D284: exe/WWFNoMercyRecomp/src/main/native/native_rom_ai_menus_audio.cpp -- Clean native C++ join_part_to_bones
void ama_join_part_to_bones(P<void> bone, P<void> part, s32 first_bone, s32 second_bone);
// func_8000D3F0: exe/WWFNoMercyRecomp/src/main/native/native_rom_leaf_utils.cpp -- Clean native C++ set_word_10
void util_set_word_10(P<void> object, s32 value);
// func_8000D3F8: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_loops_combat.cpp -- Clean native C++ free_part_meshes
void glc_free_part_meshes(P<void> bone, P<void> part);
// func_8000D514: exe/WWFNoMercyRecomp/src/main/native/native_rom_bones_rules_combat.cpp -- Clean native C++ load_pose_mesh
void brc_load_pose_mesh(P<void> entry, s32 pool, s32 file);
// func_8000D610: exe/WWFNoMercyRecomp/src/main/native/native_rom_cards_hud_sound.cpp -- Clean native C++ free_mesh_holder
void chs_free_mesh_holder(P<void> holder);
// func_8000D688: exe/WWFNoMercyRecomp/src/main/native/native_rom_clean_final_goto.cpp -- Clean native C++ set_entry_picture
void cfg_set_entry_picture(P<void> entry, s32 texture, s32 palette);
// func_8000DD30: exe/WWFNoMercyRecomp/src/main/native/native_rom_cards_hud_sound.cpp -- Clean native C++ free_three_buffers
void chs_free_three_buffers(P<void> holder);
// func_8000DDA4: exe/WWFNoMercyRecomp/src/main/native/native_rom_tournament_fx_save.cpp -- Clean native C++ allocate_triple_pool
void tfs_allocate_triple_pool(P<void> pool);
// func_8000DE40: exe/WWFNoMercyRecomp/src/main/native/native_rom_tournament_fx_save.cpp -- Clean native C++ free_triple_pool
void tfs_free_triple_pool(P<void> pool);
// func_8000DEC4: exe/WWFNoMercyRecomp/src/main/native/native_rom_bones_rules_combat.cpp -- Clean native C++ draw_hand_pose
void brc_draw_hand_pose(P<void> hand, P<void> bone, P<void> pose_mesh, P<void> picture);
// func_8000E014: exe/WWFNoMercyRecomp/src/main/native/native_rom_engine_utils.cpp -- Clean native C++ restore_hand_piece
void eng_restore_hand_piece(P<void> bone, P<void> part, P<void> joint);
// func_8000E098: exe/WWFNoMercyRecomp/src/main/native/native_rom_camera.cpp -- Clean native C++ set_camera_view
void cam_set_view(s32 camera, s32 eye_x, s32 eye_y, s32 eye_z, s32 target_x, s32 target_y, s32 target_z);
// func_8000E1D8: exe/WWFNoMercyRecomp/src/main/native/native_rom_camera.cpp -- Clean native C++ set_camera_view_rolled
void cam_set_view_rolled(s32 camera, f32 roll, f32 arg2, s32 arg3, f32 arg4, f32 arg5, s32 arg6, f32 arg7, u16 flag);
// func_8000E4BC: exe/WWFNoMercyRecomp/src/main/native/native_rom_camera.cpp -- Clean native C++ set_camera_view_rolled_plain
void cam_set_view_rolled_plain(s32 camera, s32 roll, s32 arg2, s32 arg3, s32 arg4, s32 arg5, s32 arg6, s32 arg7);
// func_8000E4F8: exe/WWFNoMercyRecomp/src/main/native/native_rom_camera.cpp -- Clean native C++ set_camera_view_rolled_flag
void cam_set_view_rolled_flag(s32 camera, s32 roll, s32 arg2, s32 arg3, s32 arg4, s32 arg5, s32 arg6, s32 arg7, u16 flag);
// func_8000E538: exe/WWFNoMercyRecomp/src/main/native/native_rom_camera.cpp -- Clean native C++ set_camera_projection_and_view
void cam_set_projection_and_view(s32 camera, s32 fovy, s32 aspect, s32 near, s32 far, s32 scale, s32 eye_x, s32 eye_y, s32 eye_z, s32 target_x, s32 target_y, s32 target_z);
// func_8000E670: exe/WWFNoMercyRecomp/src/main/native/native_rom_camera.cpp -- Clean native C++ read_camera_eye
void cam_read_eye(P<f32> x, P<f32> y, P<f32> z);
// func_8000E698: exe/WWFNoMercyRecomp/src/main/native/native_rom_camera.cpp -- Clean native C++ read_camera_target
void cam_read_target(P<f32> x, P<f32> y, P<f32> z);
// func_8000E6C0: exe/WWFNoMercyRecomp/src/main/native/native_rom_camera.cpp -- Clean native C++ set_three_words
void cam_set_three_words(P<void> target, s32 x, s32 y, s32 z);
// func_8000E6D0: exe/WWFNoMercyRecomp/src/main/native/native_rom_hud_ui.cpp -- Clean native C++ set_screen_tint
void ui_set_screen_tint(s32 r, s32 g, s32 b, s32 a);
// func_8000E70C: exe/WWFNoMercyRecomp/src/main/native/native_rom_hud_ui.cpp -- Clean native C++ clear_screen_tints
void ui_clear_screen_tints(void);
// func_8000E768: exe/WWFNoMercyRecomp/src/main/native/native_rom_short_helpers.cpp -- Clean native C++ set_bone_byte_1a
void sh_set_bone_byte_1a(P<void> object, s32 mode);
// func_8000E784: exe/WWFNoMercyRecomp/src/main/native/native_rom_clean_final_goto.cpp -- Clean native C++ write_part_texture_commands
P<void> cfg_write_part_texture_commands(P<void> part, s32 arg1);
// func_8000EE30: exe/WWFNoMercyRecomp/src/main/native/native_rom_hud_tiles_menus_ai.cpp -- Clean native C++ write_part_texture_commands_prim
void htm_write_part_texture_commands_prim(P<void> part, s32 arg1);
// func_8000F278: exe/WWFNoMercyRecomp/src/main/native/native_rom_hud_flash_story.cpp -- Clean native C++ write_part_palette_commands
void hfs_write_part_palette_commands(P<void> part);
// func_8000F944: exe/WWFNoMercyRecomp/src/main/native/native_rom_search_loops_save.cpp -- Clean native C++ load_picture_and_palette
void sls_load_picture_and_palette(P<void> pair, s32 picture, s32 palette);
// func_8000FA54: exe/WWFNoMercyRecomp/src/main/native/native_rom_menus_ai_fx_pfs.cpp -- Clean native C++ build_picture_display_list
void maf_build_picture_display_list(P<void> bone, P<void> pair, f32 size, s32 flags);
// func_8000FE4C: exe/WWFNoMercyRecomp/src/main/native/native_rom_audio_gfx_menus.cpp -- Clean native C++ set_bone_screen_fill
void agm_set_bone_screen_fill(P<void> bone, s32 red, s32 green, s32 blue, u8 alpha);
// func_8000FFE4: exe/WWFNoMercyRecomp/src/main/native/native_rom_menus_pages.cpp -- Clean native C++ free_bone_mesh_and_list
void menu_free_bone_mesh_and_list(P<void> bone);
// func_80010034: exe/WWFNoMercyRecomp/src/main/native/native_rom_search_loops_save.cpp -- Clean native C++ free_part_buffers
void sls_free_part_buffers(P<void> part);
// func_80010120: exe/WWFNoMercyRecomp/src/main/native/native_rom_engine_utils.cpp -- Clean native C++ free_two_blocks
void eng_free_two_blocks(P<void> pair);
// func_80010170: exe/WWFNoMercyRecomp/src/main/native/native_rom_combat_ai_audio.cpp -- Clean native C++ mirror_picture
void caa_mirror_picture(P<void> picture);
// func_80010314: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_combat_fx.cpp -- Clean native C++ load_model_parts
P<void> gcf_load_model_parts(s32 parts, P<s16> meshes, P<u16> pictures, s32 count);
// func_800105B4: exe/WWFNoMercyRecomp/src/main/native/native_rom_cards_hud_sound.cpp -- Clean native C++ free_model_parts
void chs_free_model_parts(s32 parts, s32 display_list, s32 count);
// func_8001062C: exe/WWFNoMercyRecomp/src/main/native/native_rom_core_helpers.cpp -- Clean native C++ attach_part_mesh_to_bone
void core_attach_part_mesh_to_bone(P<void> bone, s32 parts, s32 display_list, s32 part_index);
// func_80010688: exe/WWFNoMercyRecomp/src/main/native/native_rom_gfx_text_audio.cpp -- Clean native C++ attach_part_mesh_from_pool
void gta_attach_part_mesh_from_pool(P<void> bone, s32 parts, s32 pool, s32 part_index);
// func_8001072C: exe/WWFNoMercyRecomp/src/main/native/native_rom_menus_widgets.cpp -- Clean native C++ set_screen_vertex
void mn_set_screen_vertex(P<void> vertex, s32 x, s32 y, s32 s, u16 tex_t, u8 red, u8 green, u8 blue, u8 alpha);
// func_8001076C: exe/WWFNoMercyRecomp/src/main/native/native_rom_camera.cpp -- Clean native C++ palette_channel_to_ia16_light
void cam_palette_channel_to_ia16_light(P<u16> palette, s32 channel);
// func_80010800: exe/WWFNoMercyRecomp/src/main/native/native_rom_tournament_fx_save.cpp -- Clean native C++ palette_channel_to_ia16
void tfs_palette_channel_to_ia16(P<u16> palette, s32 channel);
// func_8001089C: exe/WWFNoMercyRecomp/src/main/native/native_rom_quads_combat_save.cpp -- Clean native C++ allocate_mesh_pool
void qcs_allocate_mesh_pool(P<void> pool, s32 vertex_count, s32 command_count);
// func_8001092C: exe/WWFNoMercyRecomp/src/main/native/native_rom_short_helpers.cpp -- Clean native C++ reset_mesh_pool
void sh_reset_mesh_pool(P<void> pool);
// func_80010938: exe/WWFNoMercyRecomp/src/main/native/native_rom_engine_utils.cpp -- Clean native C++ free_mesh_pool
void eng_free_mesh_pool(P<void> pool);
// func_80010980: exe/WWFNoMercyRecomp/src/main/native/native_rom_engine_utils.cpp -- Clean native C++ alloc_pool_points
s32 eng_alloc_pool_points(P<void> pool, s32 count);
// func_800109E8: exe/WWFNoMercyRecomp/src/main/native/native_rom_engine_utils.cpp -- Clean native C++ alloc_pool_commands
s32 eng_alloc_pool_commands(P<void> pool, s32 count);
// func_80010A50: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_loops_combat.cpp -- Clean native C++ load_morph_shapes
void glc_load_morph_shapes(s32 slot, P<void> part, s32 shape_a_file, s32 shape_b_file);
// func_80010BD8: exe/WWFNoMercyRecomp/src/main/native/native_rom_bones_rules_combat.cpp -- Clean native C++ free_morph_shapes
void brc_free_morph_shapes(void);
// func_80010C84: exe/WWFNoMercyRecomp/src/main/native/native_rom_pfs_menus_combat.cpp -- Clean native C++ morph_part_points
void pmc_morph_part_points(s32 shape, P<void> part, f32 blend);
// func_80010D58: exe/WWFNoMercyRecomp/src/main/native/native_rom_engine_utils.cpp -- Clean native C++ keep_gu_functions_linked
s32 eng_keep_gu_functions_linked(void);
// func_80010E50: exe/WWFNoMercyRecomp/src/main/native/native_rom_audio_gfx_menus.cpp -- Clean native C++ make_rotation_xyz
void agm_make_rotation_xyz(P<void> matrix, f32 angle_x, f32 angle_y, f32 angle_z);
// func_80010FC4: exe/WWFNoMercyRecomp/src/main/native/native_rom_math.cpp -- Clean native C++ set_matrix_translation
void math_mtx_set_translation(P<void> matrix, s32 x, s32 y, s32 z);
// func_80010FD4: exe/WWFNoMercyRecomp/src/main/native/native_rom_arena_widgets_anim.cpp -- Clean native C++ make_rotation_y
void awa_make_rotation_y(P<void> matrix, f32 angle);
// func_8001106C: exe/WWFNoMercyRecomp/src/main/native/native_rom_math.cpp -- Clean native C++ make_perspective_matrix
void math_mtx_perspective_simple(s32 matrix, f32 fovy, f32 aspect, f32 near, f32 far);
// func_80011148: exe/WWFNoMercyRecomp/src/main/native/native_rom_math.cpp -- Clean native C++ transform_point_by_rows
void math_mtx_transform_point_rows(P<void> matrix, f32 x, f32 y, f32 z, P<f32> out_x, P<f32> out_y, P<f32> out_z);
// func_800111F4: exe/WWFNoMercyRecomp/src/main/native/native_rom_math.cpp -- Clean native C++ transform_point_xz
void math_mtx_transform_point_xz(P<void> matrix, f32 x, f32 y, f32 z, P<f32> out_x, P<f32> out_z);
// func_80011270: exe/WWFNoMercyRecomp/src/main/native/native_rom_math.cpp -- Clean native C++ wrap_degrees
f32 math_wrap_degrees(f32 degrees);
// func_80011324: exe/WWFNoMercyRecomp/src/main/native/native_rom_math.cpp -- Clean native C++ angle_from_to
f32 math_angle_from_to(f32 from_angle, f32 to_angle);
// func_80011528: exe/WWFNoMercyRecomp/src/main/native/native_rom_wrestler_helpers.cpp -- Clean native C++ set_slot_body_class
void wh_set_slot_body_class(s32 slot, s32 size);
// func_80011554: exe/WWFNoMercyRecomp/src/main/native/native_rom_clean_final_goto.cpp -- Clean native C++ bone_mesh_bounds
void cfg_bone_mesh_bounds(P<void> bone, P<void> centre, P<void> maximum, P<void> minimum);
// func_8001195C: exe/WWFNoMercyRecomp/src/main/native/native_rom_wrestler_helpers.cpp -- Clean native C++ slot_animation_file
s32 wh_slot_animation_file(s32 slot);
// func_80011980: exe/WWFNoMercyRecomp/src/main/native/native_rom_wrestler_helpers.cpp -- Clean native C++ slot_animation_value_6
s32 wh_slot_animation_value_6(s32 slot);
// func_800119A4: exe/WWFNoMercyRecomp/src/main/native/native_rom_quads_combat_save.cpp -- Clean native C++ load_animation_file_headers
void qcs_load_animation_file_headers(void);
// func_80011B68: exe/WWFNoMercyRecomp/src/main/native/native_rom_wrestler_anim.cpp -- Clean native C++ load_animation_records
void wrs_load_animation_records(void);
// func_80011BAC: exe/WWFNoMercyRecomp/src/main/native/native_rom_wrestler_helpers.cpp -- Clean native C++ free_animation_records
void wh_free_animation_records(void);
// func_80011D64: exe/WWFNoMercyRecomp/src/main/native/native_rom_audio_gfx_menus.cpp -- Clean native C++ init_animation_streams
void agm_init_animation_streams(void);
// func_80011EE0: exe/WWFNoMercyRecomp/src/main/native/native_rom_pfs_menus_combat.cpp -- Clean native C++ free_animation_streams
void pmc_free_animation_streams(void);
// func_80011FB8: exe/WWFNoMercyRecomp/src/main/native/native_rom_physics.cpp -- Clean native C++ compute_slot_bone_bounds
void phys_compute_slot_bone_bounds(s32 slot);
// func_800120DC: exe/WWFNoMercyRecomp/src/main/native/native_rom_wrestler_helpers.cpp -- Clean native C++ apply_slot_model_scale
void wh_apply_slot_model_scale(s32 slot);
// func_80012994: exe/WWFNoMercyRecomp/src/main/native/native_rom_cards_hud_sound.cpp -- Clean native C++ start_animation_stream
void chs_start_animation_stream(s32 slot, s32 file, s32 start_frame);
// func_80012A8C: exe/WWFNoMercyRecomp/src/main/native/native_rom_wrestler_anim.cpp -- Clean native C++ start_slot_animation
void wrs_start_slot_animation(s32 slot, s32 file);
// func_80012B24: exe/WWFNoMercyRecomp/src/main/native/native_rom_wrestler_anim.cpp -- Clean native C++ wait_animation_stream_read
void wrs_wait_animation_stream_read(s32 slot);
// func_800135D0: exe/WWFNoMercyRecomp/src/main/native/native_rom_menus_ai_fx_pfs.cpp -- Clean native C++ decode_bone_key
P<void> maf_decode_bone_key(P<void> source, P<void> rotation, P<void> position);
// func_80013860: exe/WWFNoMercyRecomp/src/main/native/native_rom_hud_tiles_menus_ai.cpp -- Clean native C++ run_animation_frame_events
void htm_run_animation_frame_events(s32 arg0, s32 arg1);
// func_80013E40: exe/WWFNoMercyRecomp/src/main/native/native_rom_physics.cpp -- Clean native C++ release_slot_rope_hold
void phys_release_slot_rope_hold(s32 slot, s32 hold);
// func_80013EB0: exe/WWFNoMercyRecomp/src/main/native/native_rom_physics.cpp -- Clean native C++ release_slot_rope_holds
void phys_release_slot_rope_holds(s32 slot);
// func_80013F00: exe/WWFNoMercyRecomp/src/main/native/native_rom_wrestler_helpers.cpp -- Clean native C++ slot_model_scale
f32 wh_slot_model_scale(s32 slot);
// func_80013F48: exe/WWFNoMercyRecomp/src/main/native/native_rom_wrestler_helpers.cpp -- Clean native C++ set_slot_model_size
void wh_set_slot_model_size(s32 slot, s32 value);
// func_80013F8C: exe/WWFNoMercyRecomp/src/main/native/native_rom_wrestler_helpers.cpp -- Clean native C++ slot_superstar
s32 wh_slot_superstar(s32 slot);
// func_80013FA4: exe/WWFNoMercyRecomp/src/main/native/native_rom_wrestler_helpers.cpp -- Clean native C++ slot_costume
u32 wh_slot_costume(s32 slot);
// func_80013FBC: exe/WWFNoMercyRecomp/src/main/native/native_rom_wrestler_helpers.cpp -- Clean native C++ slot_body_type
s32 wh_slot_body_type(s32 slot);
// func_80013FD4: exe/WWFNoMercyRecomp/src/main/native/native_rom_short_helpers.cpp -- Clean native C++ set_model_part_picture
void sh_set_model_part_picture(s32 part, s32 texture, s32 palette);
// func_80013FFC: exe/WWFNoMercyRecomp/src/main/native/native_rom_wrestler_anim.cpp -- Clean native C++ set_slot_fade
void wrs_set_slot_fade(s32 slot, f32 rate, s32 frames);
// func_800140B4: exe/WWFNoMercyRecomp/src/main/native/native_rom_menus_ai_fx_pfs.cpp -- Clean native C++ build_slot_model
void maf_build_slot_model(s32 slot, s32 id, s32 costume);
// func_80014678: exe/WWFNoMercyRecomp/src/main/native/native_rom_hud_flash_story.cpp -- Clean native C++ free_model_slot
void hfs_free_model_slot(s32 slot);
// func_800147DC: exe/WWFNoMercyRecomp/src/main/native/native_rom_physics.cpp -- Clean native C++ inside_area_bounds
s32 phys_inside_area_bounds(f32 x, f32 z);
// func_800148F0: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_wrestler_menus.cpp -- Clean native C++ build_model_from_looks
void gwm_build_model_from_looks(s32 slot, s32 looks, s32 size);
// func_80014D7C: exe/WWFNoMercyRecomp/src/main/native/native_rom_wrestler_helpers.cpp -- Clean native C++ run_slot_load_step
void wh_run_slot_load_step(s32 slot, s32 step);
// func_80014DC8: exe/WWFNoMercyRecomp/src/main/native/native_rom_wrestler_anim.cpp -- Clean native C++ set_slot_bones_byte_1a
void wrs_set_slot_bones_byte_1a(s32 slot, s32 mode);
// func_800151A0: exe/WWFNoMercyRecomp/src/main/native/native_rom_bones_rules_combat.cpp -- Clean native C++ set_bone_drawn_by_side
void brc_set_bone_drawn_by_side(P<void> bone, f32 x, f32 y, f32 z);
// func_80015364: exe/WWFNoMercyRecomp/src/main/native/native_rom_wrestler_helpers.cpp -- Clean native C++ mark_slot_loaded
void wh_mark_slot_loaded(s32 slot);
// func_80015378: exe/WWFNoMercyRecomp/src/main/native/native_rom_wrestler_helpers.cpp -- Clean native C++ clear_slot_loaded
void wh_clear_slot_loaded(s32 slot);
// func_80015388: exe/WWFNoMercyRecomp/src/main/native/native_rom_bones_rules_combat.cpp -- Clean native C++ set_up_slot_extra_parts
void brc_set_up_slot_extra_parts(s32 bones, s32 parts);
// func_800154E0: exe/WWFNoMercyRecomp/src/main/native/native_rom_wrestler_anim.cpp -- Clean native C++ free_slot_extra_parts
void wrs_free_slot_extra_parts(s32 bones, s32 parts);
// func_80015540: exe/WWFNoMercyRecomp/src/main/native/native_rom_lookup_dispatch.cpp -- Clean native C++ place_slot_ground_parts
void lkd_place_slot_ground_parts(s32 bones, s32 slot, f32 ring_y, f32 floor_y);
// func_800159FC: exe/WWFNoMercyRecomp/src/main/native/native_rom_gfx_text_audio.cpp -- Clean native C++ show_model
s32 gta_show_model(s32 slot, s32 on);
// func_80015AAC: exe/WWFNoMercyRecomp/src/main/native/native_rom_wrestler_anim.cpp -- Clean native C++ request_slot_superstar
u32 wrs_request_slot_superstar(s32 slot, s32 id, s32 costume);
// func_80015B68: exe/WWFNoMercyRecomp/src/main/native/native_rom_combat_ai_audio.cpp -- Clean native C++ update_slot_loading
void caa_update_slot_loading(void);
// func_80015D2C: exe/WWFNoMercyRecomp/src/main/native/native_rom_hud_ui.cpp -- Clean native C++ set_colour_mode
void ui_set_colour_mode(s32 colour);
// func_80015D54: exe/WWFNoMercyRecomp/src/main/native/native_rom_core_helpers.cpp -- Clean native C++ hide_bone
void core_hide_bone(P<void> bone);
// func_8001692C: exe/WWFNoMercyRecomp/src/main/native/native_rom_menus_ai_fx_pfs.cpp -- Clean native C++ load_hand_meshes
void maf_load_hand_meshes(s32 arg0);
// func_80016B94: exe/WWFNoMercyRecomp/src/main/native/native_rom_menus_ai_fx_pfs.cpp -- Clean native C++ free_hand_meshes
void maf_free_hand_meshes(void);
// func_80017148: exe/WWFNoMercyRecomp/src/main/native/native_rom_wrestler_helpers.cpp -- Clean native C++ set_slot_loaded_id
void wh_set_slot_loaded_id(s32 slot, s32 id);
// func_80017160: exe/WWFNoMercyRecomp/src/main/native/native_rom_short_helpers.cpp -- Clean native C++ set_hand_pose
void sh_set_hand_pose(s32 slot, s32 pose);
// func_80017190: exe/WWFNoMercyRecomp/src/main/native/native_rom_bones_rules_combat.cpp -- Clean native C++ keep_hand_pictures
void brc_keep_hand_pictures(s32 slot);
// func_800172D4: exe/WWFNoMercyRecomp/src/main/native/native_rom_tournament_fx_save.cpp -- Clean native C++ run_model_look_event
void tfs_run_model_look_event(s32 slot, s32 event);
// func_800173B8: exe/WWFNoMercyRecomp/src/main/native/native_rom_leaf_utils.cpp -- Clean native C++ always_zero_800173B8
s32 util_always_zero_800173B8(void);
// func_800173C0: exe/WWFNoMercyRecomp/src/main/native/native_rom_audio.cpp -- Clean native C++ play_menu_sound
s32 aud_play_menu_sound(s32 sound);
// func_80017444: exe/WWFNoMercyRecomp/src/main/native/native_rom_audio.cpp -- Clean native C++ stop_sound
void aud_stop_sound(s32 handle);
// func_8001747C: exe/WWFNoMercyRecomp/src/main/native/native_rom_audio.cpp -- Clean native C++ fade_out_all_sounds
void aud_fade_out_all_sounds(void);
// func_8001749C: exe/WWFNoMercyRecomp/src/main/native/native_rom_search_loops_save.cpp -- Clean native C++ keep_ambient_sound_playing
void sls_keep_ambient_sound_playing(void);
// func_80017568: exe/WWFNoMercyRecomp/src/main/native/native_crowd.cpp -- the WWE '13 crowd: No Mercy's crowd cue as a WWE '13 crowd spot; the original first, unchanged
void crowd_cue(s32 cue);
// func_800176E8: exe/WWFNoMercyRecomp/src/main/native/native_rom_tournament_fx_save.cpp -- Clean native C++ stop_tracked_sounds
void tfs_stop_tracked_sounds(void);
// func_80017780: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_combat_editor.cpp -- Clean native C++ play_wrestler_sound
void gce_play_wrestler_sound(s32 slot, u32 sound);
// func_80017C5C: exe/WWFNoMercyRecomp/src/main/native/native_rom_leaf_utils.cpp -- Clean native C++ always_zero_80017C5C
s32 util_always_zero_80017C5C(void);
// func_800181F4: exe/WWFNoMercyRecomp/src/main/native/native_rom_audio.cpp -- Clean native C++ music_volume_for_option
s32 aud_music_volume_for_option(void);
// func_80018210: exe/WWFNoMercyRecomp/src/main/native/native_rom_leaf_utils.cpp -- Clean native C++ always_zero_80018210
s32 util_always_zero_80018210(void);
// func_80018218: exe/WWFNoMercyRecomp/src/main/native/native_rom_leaf_utils.cpp -- Clean native C++ empty_80018218
void util_empty_80018218(void);
// func_80018220: exe/WWFNoMercyRecomp/src/main/native/native_rom_leaf_utils.cpp -- Clean native C++ always_minus_one_80018220
s32 util_always_minus_one_80018220(void);
// func_80018228: exe/WWFNoMercyRecomp/src/main/native/native_rom_leaf_utils.cpp -- Clean native C++ empty_80018228
void util_empty_80018228(void);
// func_80018238: exe/WWFNoMercyRecomp/src/main/native/native_rom_leaf_utils.cpp -- Clean native C++ always_minus_one_80018238
s32 util_always_minus_one_80018238(void);
// func_80018240: exe/WWFNoMercyRecomp/src/main/native/native_rom_leaf_utils.cpp -- Clean native C++ always_zero_80018240
s32 util_always_zero_80018240(void);
// func_80018248: exe/WWFNoMercyRecomp/src/main/native/native_rom_leaf_utils.cpp -- Clean native C++ empty_80018248
void util_empty_80018248(void);
// func_80018250: exe/WWFNoMercyRecomp/src/main/native/native_rom_leaf_utils.cpp -- Clean native C++ always_minus_one_80018250
s32 util_always_minus_one_80018250(void);
// func_800182C0: exe/WWFNoMercyRecomp/src/main/native/native_rom_weapons_rules.cpp -- Clean native C++ clear_rumble_queue
void wr_clear_rumble_queue(void);
// func_80018338: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_loops_combat.cpp -- Clean native C++ update_rumble
void glc_update_rumble(s32 stop);
// func_80018480: exe/WWFNoMercyRecomp/src/main/native/native_rom_weapons_rules.cpp -- Clean native C++ queue_rumble
void wr_queue_rumble(s32 port, s32 pulses, s32 on, s32 off);
// func_80018510: exe/WWFNoMercyRecomp/src/main/native/native_rom_gfx_text_audio.cpp -- Clean native C++ decode_part_link_field
s32 gta_decode_part_link_field(u32 link, s32 field);
// func_800186D4: exe/WWFNoMercyRecomp/src/main/native/native_rom_hud_flash_story.cpp -- Clean native C++ set_descriptor_head_parts
void hfs_set_descriptor_head_parts(s32 colours, s32 descriptor, P<s16> meshes, P<s16> palettes);
// func_800187B0: exe/WWFNoMercyRecomp/src/main/native/native_rom_cards_hud_sound.cpp -- Clean native C++ set_descriptor_meshes
void chs_set_descriptor_meshes(s32 descriptor, P<s16> meshes, P<s8> parts);
// func_80018808: exe/WWFNoMercyRecomp/src/main/native/native_rom_bones_rules_combat.cpp -- Clean native C++ fill_part_picture_entries
void brc_fill_part_picture_entries(P<void> colours, P<s16> entries, P<s16> pictures, P<s8> parts);
// func_80018888: exe/WWFNoMercyRecomp/src/main/native/native_rom_gfx_text_audio.cpp -- Clean native C++ set_descriptor_extra_meshes
void gta_set_descriptor_extra_meshes(s32 descriptor, P<void> looks);
// func_800188FC: exe/WWFNoMercyRecomp/src/main/native/native_rom_tournament_fx_save.cpp -- Clean native C++ set_descriptor_body_pictures
void tfs_set_descriptor_body_pictures(P<void> descriptor, P<void> looks, s32 variant, s32 kind);
// func_80019550: exe/WWFNoMercyRecomp/src/main/native/native_rom_audio_gfx_menus.cpp -- Clean native C++ set_part_colours
void agm_set_part_colours(s32 slot, P<void> colours, s32 part, s32 start);
// func_800196F0: exe/WWFNoMercyRecomp/src/main/native/native_rom_gfx_editor_ai.cpp -- Clean native C++ find_key_colours_in_palette
s32 gea_find_key_colours_in_palette(s32 palette, s32 arg1, P<u16> pairs, P<u16> best);
// func_80019890: exe/WWFNoMercyRecomp/src/main/native/native_rom_ai_menus_audio.cpp -- Clean native C++ find_key_colours_in_parts
s32 ama_find_key_colours_in_parts(P<s16> files, P<s8> parts, P<u16> out, u32 count);
// func_8001A4A4: exe/WWFNoMercyRecomp/src/main/native/native_rom_hud_flash_story.cpp -- Clean native C++ fill_preset_looks
void hfs_fill_preset_looks(s32 looks, s32 preset);
// func_8001A5C4: exe/WWFNoMercyRecomp/src/main/native/native_rom_hud_flash_story.cpp -- Clean native C++ copy_slot_part_state
void hfs_copy_slot_part_state(s32 slot, s32 out);
// func_8001A6AC: exe/WWFNoMercyRecomp/src/main/native/native_rom_wrestler_anim.cpp -- Clean native C++ start_slot_bleeding
void wrs_start_slot_bleeding(s32 slot);
// func_8001A7B0: exe/WWFNoMercyRecomp/src/main/native/native_rom_audio_gfx_menus.cpp -- Clean native C++ set_slot_blood_level
void agm_set_slot_blood_level(s32 slot, s32 index);
// func_8001A948: exe/WWFNoMercyRecomp/src/main/native/native_rom_wrestler_helpers.cpp -- Clean native C++ slot_descriptor_bit_10_clear
s32 wh_slot_descriptor_bit_10_clear(s32 slot);
// func_8001A97C: exe/WWFNoMercyRecomp/src/main/native/native_rom_wrestler_helpers.cpp -- Clean native C++ slot_record_flag_40
s32 wh_slot_record_flag_40(s32 slot);
// func_8001A9A0: exe/WWFNoMercyRecomp/src/main/native/native_rom_gfx_editor_ai.cpp -- Clean native C++ pack_looks
void gea_pack_looks(P<void> unpacked, s32 packed);
// func_8001AEE0: exe/WWFNoMercyRecomp/src/main/native/native_rom_engine_utils.cpp -- Clean native C++ write_arena_render_modes
void eng_write_arena_render_modes(P<void> commands);
// func_8001AF80: exe/WWFNoMercyRecomp/src/main/native/native_rom_arena_widgets_anim.cpp -- Clean native C++ lift_crowd_rows
void awa_lift_crowd_rows(P<void> part, s32 alpha, s32 lift);
// func_8001B018: exe/WWFNoMercyRecomp/src/main/native/native_rom_physics.cpp -- Clean native C++ bounce_ring
void phys_bounce_ring(s32 strength);
// func_8001B080: exe/WWFNoMercyRecomp/src/main/native/native_rom_leaf_utils.cpp -- Clean native C++ start_arena_shake
void util_start_arena_shake(s32 frames);
// func_8001B158: exe/WWFNoMercyRecomp/src/main/native/native_rom_weapons_rules.cpp -- Clean native C++ hide_announce_table
void wr_hide_announce_table(void);
// func_8001B190: exe/WWFNoMercyRecomp/src/main/native/native_rom_wrestler_helpers.cpp -- Clean native C++ show_stage_trio
void wh_show_stage_trio(s32 group);
// func_8001B1D8: exe/WWFNoMercyRecomp/src/main/native/native_rom_wrestler_helpers.cpp -- Clean native C++ hide_stage_trio
void wh_hide_stage_trio(s32 group);
// func_8001B320: exe/WWFNoMercyRecomp/src/main/native/native_rom_core_helpers.cpp -- Clean native C++ update_venue
void core_update_venue(void);
// func_8001B39C: exe/WWFNoMercyRecomp/src/main/native/native_rom_core_helpers.cpp -- Clean native C++ free_venue
void core_free_venue(void);
// func_8001BDDC: exe/WWFNoMercyRecomp/src/main/native/native_rom_lookup_dispatch.cpp -- Clean native C++ update_arena
void lkd_update_arena(void);
// func_8001C484: exe/WWFNoMercyRecomp/src/main/native/native_rom_ai_menus_audio.cpp -- Clean native C++ free_arena_models
void ama_free_arena_models(void);
// func_8001D21C: exe/WWFNoMercyRecomp/src/main/native/native_rom_arena_widgets_anim.cpp -- Clean native C++ animate_arena_screens
void awa_animate_arena_screens(void);
// func_8001DA04: exe/WWFNoMercyRecomp/src/main/native/native_rom_wrestler_helpers.cpp -- Clean native C++ draw_stage_set
void wh_draw_stage_set(void);
// func_8001E3A8: exe/WWFNoMercyRecomp/src/main/native/native_rom_hud_flash_story.cpp -- Clean native C++ free_announce_table_parts
void hfs_free_announce_table_parts(void);
// func_8001E7A4: exe/WWFNoMercyRecomp/src/main/native/native_entrance.cpp -- activates the full-arena stage frame once build_pending_scene_stage finishes building a remapped story place 6 arena
void scene_show_arena(s32 shown);
// func_8001EB04: exe/WWFNoMercyRecomp/src/main/native/native_rom_leaf_utils.cpp -- Clean native C++ arena_shown
s32 util_arena_shown(void);
// func_8001EB18: exe/WWFNoMercyRecomp/src/main/native/native_rom_gfx_editor_ai.cpp -- Clean native C++ build_arena_light_flares
void gea_build_arena_light_flares(void);
// func_8001ED20: exe/WWFNoMercyRecomp/src/main/native/native_arena_build.cpp -- overhead arena light flares skipped when unbuilt or on own-pieces arenas (WWE '13 stages have their own lighting)
void arena_light_flares_draw(void);
// func_8001EF40: exe/WWFNoMercyRecomp/src/main/native/native_rom_camera.cpp -- Clean native C++ free_arena_light_parts
void cam_free_arena_light_parts(void);
// func_8001EFB0: exe/WWFNoMercyRecomp/src/main/native/native_rom_tournament_fx_save.cpp -- Clean native C++ reset_backstage_break_pieces
void tfs_reset_backstage_break_pieces(void);
// func_8001F1C4: exe/WWFNoMercyRecomp/src/main/native/native_rom_wrestler_helpers.cpp -- Clean native C++ start_backstage_break
void wh_start_backstage_break(s32 slow);
// func_8001F1F0: exe/WWFNoMercyRecomp/src/main/native/native_rom_wrestler_anim.cpp -- Clean native C++ show_stage_quintet
void wrs_show_stage_quintet(s32 group);
// func_8001F264: exe/WWFNoMercyRecomp/src/main/native/native_rom_wrestler_anim.cpp -- Clean native C++ hide_stage_quintet
void wrs_hide_stage_quintet(s32 group);
// func_80021B10: exe/WWFNoMercyRecomp/src/main/native/native_rom_gfx_editor_ai.cpp -- Clean native C++ bend_side_ropes
void gea_bend_side_ropes(s32 vertices, s32 side);
// func_80021D64: exe/WWFNoMercyRecomp/src/main/native/native_rom_gfx_editor_ai.cpp -- Clean native C++ write_rope_render_modes
void gea_write_rope_render_modes(P<void> commands);
// func_80021F38: exe/WWFNoMercyRecomp/src/main/native/native_arena_build.cpp -- a ring side's ropes built: its converted original, or for an arena with its own ring art our own copy whose rope points take the arena's rope colours (No Mercy's ropes in WWE '13's rope colour)
void ring_side_ropes(s32 side, s32 colour);
// func_80022098: exe/WWFNoMercyRecomp/src/main/native/native_rom_physics.cpp -- Clean native C++ free_rope_side_buffers
void phys_free_rope_side_buffers(P<void> bone);
// func_800220D0: exe/WWFNoMercyRecomp/src/main/native/native_rom_physics.cpp -- Clean native C++ start_rope_push
void phys_start_rope_push(P<void> rope, s32 kind, s32 frames, s32 along, f32 z, f32 y);
// func_8002240C: exe/WWFNoMercyRecomp/src/main/native/native_rom_physics.cpp -- Clean native C++ set_rope_holder
void phys_set_rope_holder(s32 slot, s32 limb, s32 side, s32 rope);
// func_80022448: exe/WWFNoMercyRecomp/src/main/native/native_rom_audio_gfx_menus.cpp -- Clean native C++ pull_rope_to
void agm_pull_rope_to(s32 side, s32 rope, s32 kind, s32 frames, f32 along, f32 z, f32 y);
// func_800225BC: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_wrestler_menus.cpp -- Clean native C++ push_ropes
void gwm_push_ropes(s32 kind, s32 side, f32 along);
// func_80022B98: exe/WWFNoMercyRecomp/src/main/native/native_rom_physics.cpp -- Clean native C++ set_up_ring_ropes
void phys_set_up_ring_ropes(s32 colour);
// func_800230E4: exe/WWFNoMercyRecomp/src/main/native/native_rom_physics.cpp -- Clean native C++ free_ring_ropes
void phys_free_ring_ropes(void);
// func_8002312C: exe/WWFNoMercyRecomp/src/main/native/native_rom_physics.cpp -- Clean native C++ show_ring_ropes
void phys_show_ring_ropes(s32 shown);
// func_80023190: exe/WWFNoMercyRecomp/src/main/native/native_rom_physics.cpp -- Clean native C++ ring_ropes_shown
s32 phys_ring_ropes_shown(void);
// func_800231A4: exe/WWFNoMercyRecomp/src/main/native/native_rom_physics.cpp -- Clean native C++ build_ring_side_table
void phys_build_ring_side_table(void);
// func_80023234: exe/WWFNoMercyRecomp/src/main/native/native_rom_camera.cpp -- Clean native C++ ring_side_faces_camera
s32 cam_ring_side_faces_camera(s32 side);
// func_80023250: exe/WWFNoMercyRecomp/src/main/native/native_rom_menus_ai_fx_pfs.cpp -- Clean native C++ write_effect_texture_load
P<void> maf_write_effect_texture_load(P<void> texture, P<void> commands, s32 kind);
// func_80023598: exe/WWFNoMercyRecomp/src/main/native/native_rom_engine_utils.cpp -- Clean native C++ set_bone_mesh_direct
void eng_set_bone_mesh_direct(P<void> bone, s32 mesh, s32 pool, s32 point_count);
// func_8002360C: exe/WWFNoMercyRecomp/src/main/native/native_rom_weapons_rules.cpp -- Clean native C++ set_object_texture_animation
void wr_set_object_texture_animation(s32 object, s32 animation);
// func_8002365C: exe/WWFNoMercyRecomp/src/main/native/native_rom_combat_ai_audio.cpp -- Clean native C++ step_object_texture_animation
void caa_step_object_texture_animation(s32 object);
// func_80023A20: exe/WWFNoMercyRecomp/src/main/native/native_rom_hud_ui.cpp -- Clean native C++ effect_colour_rgba5551
s32 ui_effect_colour_rgba5551(s32 slot);
// func_80023AC4: exe/WWFNoMercyRecomp/src/main/native/native_rom_hud_tiles_menus_ai.cpp -- Clean native C++ write_textured_quad
void htm_write_textured_quad(P<void> texture, P<void> commands, s32 vertices);
// func_80023E9C: exe/WWFNoMercyRecomp/src/main/native/native_rom_clean_final_goto.cpp -- Clean native C++ load_match_object_models
void cfg_load_match_object_models(void);
// func_80024AE4: exe/WWFNoMercyRecomp/src/main/native/native_rom_hud_tiles_menus_ai.cpp -- Clean native C++ free_match_object_models
void htm_free_match_object_models(void);
// func_80024F84: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_wrestler_menus.cpp -- Clean native C++ set_match_object_model
void gwm_set_match_object_model(s32 object, s32 holder, s32 kind, P<void> place);
// func_80025674: exe/WWFNoMercyRecomp/src/main/native/native_rom_weapons_rules.cpp -- Clean native C++ set_ladder_legs_target
void wr_set_ladder_legs_target(s32 fold, s32 rate);
// func_800256D8: exe/WWFNoMercyRecomp/src/main/native/native_rom_arena_widgets_anim.cpp -- Clean native C++ step_ladder_legs
void awa_step_ladder_legs(void);
// func_8002585C: exe/WWFNoMercyRecomp/src/main/native/native_rom_gfx_editor_ai.cpp -- Clean native C++ load_ringside_objects
void gea_load_ringside_objects(void);
// func_80025B4C: exe/WWFNoMercyRecomp/src/main/native/native_rom_physics.cpp -- Clean native C++ free_ringside_objects
void phys_free_ringside_objects(void);
// func_80025BA8: exe/WWFNoMercyRecomp/src/main/native/native_rom_lookup_dispatch.cpp -- Clean native C++ note_locked_weapons
void lkd_note_locked_weapons(void);
// func_80025C48: exe/WWFNoMercyRecomp/src/main/native/native_rom_save_story.cpp -- Clean native C++ weapon_kind_unlocked
s32 save_weapon_kind_unlocked(s32 kind);
// func_80025C98: exe/WWFNoMercyRecomp/src/main/native/native_rom_story_scheduler_draw.cpp -- Clean native C++ set_belt_model
void ssd_set_belt_model(s32 belt_slot, s32 wearer, s32 belt);
// func_80025EA4: exe/WWFNoMercyRecomp/src/main/native/native_rom_wrestler_anim.cpp -- Clean native C++ set_model_shadow_state
void wrs_set_model_shadow_state(s32 slot, s32 state);
// func_80025F40: exe/WWFNoMercyRecomp/src/main/native/native_rom_clean_final_goto.cpp -- Clean native C++ update_match_object_models
void cfg_update_match_object_models(void);
// func_800266D0: exe/WWFNoMercyRecomp/src/main/native/native_rom_menus_widgets.cpp -- Clean native C++ init_bit_cursor
void mn_init_bit_cursor(P<void> cursor, s32 data, s32 size);
// func_800266E4: exe/WWFNoMercyRecomp/src/main/native/native_rom_bones_rules_combat.cpp -- Clean native C++ write_bits
s32 brc_write_bits(P<void> cursor, s32 value, s32 count);
// func_80026798: exe/WWFNoMercyRecomp/src/main/native/native_rom_arena_widgets_anim.cpp -- Clean native C++ read_bits
u32 awa_read_bits(P<void> cursor, s32 count);
// func_80026830: exe/WWFNoMercyRecomp/src/main/native/native_rom_short_helpers.cpp -- Clean native C++ start_main_thread
void sh_start_main_thread(s32 argument);
// func_80026888: exe/WWFNoMercyRecomp/src/main/native/native_rom_clean_final_goto.cpp -- Clean native C++ run_game_loop
void cfg_run_game_loop(void);
// func_80026D40: exe/WWFNoMercyRecomp/src/main/native/native_rom_ai_menus_audio.cpp -- Clean native C++ script_use_song_envelope
s32 ama_script_use_song_envelope(P<void> channel, P<void> script);
// func_80026E8C: exe/WWFNoMercyRecomp/src/main/native/native_rom_story_scheduler_draw.cpp -- Clean native C++ script_loop_end
s32 ssd_script_loop_end(P<void> channel, s32 script);
// func_800271E8: exe/WWFNoMercyRecomp/src/main/native/native_rom_audio.cpp -- Clean native C++ set_sound_levels
void aud_set_sound_levels(s32 which, s32 level);
// func_80027214: exe/WWFNoMercyRecomp/src/main/native/native_rom_audio.cpp -- Clean native C++ play_song
s32 aud_play_song(s32 song);
// func_80027244: exe/WWFNoMercyRecomp/src/main/native/native_rom_clean_final_goto.cpp -- Clean native C++ play_song_from_mark
void cfg_play_song_from_mark(s32 song, s32 mark);
// func_80027494: exe/WWFNoMercyRecomp/src/main/native/native_rom_cards_hud_sound.cpp -- Clean native C++ start_sound_from_bank
s32 chs_start_sound_from_bank(s32 sound);
// func_80027514: exe/WWFNoMercyRecomp/src/main/native/native_rom_search_loops_save.cpp -- Clean native C++ start_sound_effect
s32 sls_start_sound_effect(s32 sound, s32 volume, s32 pan, s32 reuse, s32 priority);
// func_8002762C: exe/WWFNoMercyRecomp/src/main/native/native_rom_search_loops_save.cpp -- Clean native C++ stop_all_sounds_over
void sls_stop_all_sounds_over(s32 which, s32 frames);
// func_800276F8: exe/WWFNoMercyRecomp/src/main/native/native_rom_quads_combat_save.cpp -- Clean native C++ count_playing_sounds
s32 qcs_count_playing_sounds(s32 which);
// func_80027778: exe/WWFNoMercyRecomp/src/main/native/native_rom_bones_rules_combat.cpp -- Clean native C++ stop_sound_over
s32 brc_stop_sound_over(s32 handle, s32 frames);
// func_8002782C: exe/WWFNoMercyRecomp/src/main/native/native_rom_gfx_text_audio.cpp -- Clean native C++ sound_channel_count
s32 gta_sound_channel_count(s32 handle);
// func_80027884: exe/WWFNoMercyRecomp/src/main/native/native_rom_cards_hud_sound.cpp -- Clean native C++ set_sound_volume
s32 chs_set_sound_volume(s32 handle, s32 volume);
// func_800278E4: exe/WWFNoMercyRecomp/src/main/native/native_rom_gfx_text_audio.cpp -- Clean native C++ set_sound_pan_scale
s32 gta_set_sound_pan_scale(s32 handle, s32 scale);
// func_80027954: exe/WWFNoMercyRecomp/src/main/native/native_rom_cards_hud_sound.cpp -- Clean native C++ set_sound_pitch_offset
s32 chs_set_sound_pitch_offset(s32 handle, f32 semitones);
// func_800279C4: exe/WWFNoMercyRecomp/src/main/native/native_rom_tournament_fx_save.cpp -- Clean native C++ set_sound_tempo
s32 tfs_set_sound_tempo(s32 handle, s32 scale);
// func_80027A50: exe/WWFNoMercyRecomp/src/main/native/native_rom_arena_widgets_anim.cpp -- Clean native C++ set_sound_reverb_send
s32 awa_set_sound_reverb_send(s32 handle, s32 amount);
// func_80027AD8: exe/WWFNoMercyRecomp/src/main/native/native_rom_misc_helpers.cpp -- Clean native C++ set_up_sample_bank
void misc_set_up_sample_bank(s32 bank, s32 wave_data);
// func_80027B14: exe/WWFNoMercyRecomp/src/main/native/native_rom_short_helpers.cpp -- Clean native C++ set_current_wave_data
P<void> sh_set_current_wave_data(P<void> bank);
// func_80027B3C: exe/WWFNoMercyRecomp/src/main/native/native_rom_short_helpers.cpp -- Clean native C++ set_default_sample_bank
void sh_set_default_sample_bank(P<void> bank);
// func_80027B60: exe/WWFNoMercyRecomp/src/main/native/native_rom_leaf_utils.cpp -- Clean native C++ default_sample_bank
s32 util_default_sample_bank(void);
// func_80027B6C: exe/WWFNoMercyRecomp/src/main/native/native_rom_cards_hud_sound.cpp -- Clean native C++ sound_wave_data
s32 chs_sound_wave_data(s32 handle);
// func_80027BC8: exe/WWFNoMercyRecomp/src/main/native/native_rom_audio.cpp -- Clean native C++ queue_sound_pause
s32 aud_queue_sound_pause(s32 handle);
// func_80027BEC: exe/WWFNoMercyRecomp/src/main/native/native_rom_audio.cpp -- Clean native C++ queue_sound_start
void aud_queue_sound_start(s32 handle);
// func_80027C14: exe/WWFNoMercyRecomp/src/main/native/native_rom_audio.cpp -- Clean native C++ queue_reverb_change
s32 aud_queue_reverb_change(s32 preset);
// func_80027C44: exe/WWFNoMercyRecomp/src/main/native/native_rom_engine_utils.cpp -- Clean native C++ set_script_reverb_control
void eng_set_script_reverb_control(s32 enabled);
// func_80027CA0: exe/WWFNoMercyRecomp/src/main/native/native_rom_cards_hud_sound.cpp -- Clean native C++ set_up_sound_effect_bank
void chs_set_up_sound_effect_bank(P<void> bank);
// func_80027D24: exe/WWFNoMercyRecomp/src/main/native/native_rom_menus_widgets.cpp -- Clean native C++ bank_entry_count
s32 mn_bank_entry_count(P<void> bank);
// func_80027D2C: exe/WWFNoMercyRecomp/src/main/native/native_rom_audio.cpp -- Clean native C++ set_default_sound_bank
void aud_set_default_sound_bank(s32 bank);
// func_80027D38: exe/WWFNoMercyRecomp/src/main/native/native_rom_audio.cpp -- Clean native C++ set_next_sound_bank
void aud_set_next_sound_bank(s32 bank);
// func_80027D44: exe/WWFNoMercyRecomp/src/main/native/native_rom_audio.cpp -- Clean native C++ default_sound_bank
s32 aud_default_sound_bank(void);
// func_80027D50: exe/WWFNoMercyRecomp/src/main/native/native_rom_leaf_utils.cpp -- Clean native C++ set_bank_wave_data
void util_set_bank_wave_data(P<void> bank, s32 wave_data);
// func_80027D58: exe/WWFNoMercyRecomp/src/main/native/native_rom_leaf_utils.cpp -- Clean native C++ bank_wave_data
s32 util_bank_wave_data(P<void> bank);
// func_80027D60: exe/WWFNoMercyRecomp/src/main/native/native_rom_audio.cpp -- Clean native C++ set_audio_scheduler_hooks
void aud_set_scheduler_hooks(s32 hooks);
// func_80027D6C: exe/WWFNoMercyRecomp/src/main/native/native_rom_quads_combat_save.cpp -- Clean native C++ sound_source_word_8
s32 qcs_sound_source_word_8(s32 handle);
// func_80027DD0: exe/WWFNoMercyRecomp/src/main/native/native_rom_quads_combat_save.cpp -- Clean native C++ sound_instrument_table
s32 qcs_sound_instrument_table(s32 handle);
// func_80027E48: exe/WWFNoMercyRecomp/src/main/native/native_rom_audio.cpp -- Clean native C++ set_sound_event_callback
void aud_set_event_callback(s32 callback);
// func_80027E54: exe/WWFNoMercyRecomp/src/main/native/native_rom_audio.cpp -- Clean native C++ allocate_sound_command_ring
void aud_allocate_command_ring(s32 count);
// func_80027EB8: exe/WWFNoMercyRecomp/src/main/native/native_rom_arena_widgets_anim.cpp -- Clean native C++ run_sound_command
void awa_run_sound_command(P<void> command);
// func_80027F38: exe/WWFNoMercyRecomp/src/main/native/native_rom_gfx_text_audio.cpp -- Clean native C++ queue_sound_command
s32 gta_queue_sound_command(s32 command);
// func_80027FD0: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_wrestler_menus.cpp -- Clean native C++ sound_player_tick
s32 gwm_sound_player_tick(void);
// func_800282C0: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_combat_editor.cpp -- Clean native C++ run_channel_script
void gce_run_channel_script(P<void> channel, s32 voice);
// func_8002880C: exe/WWFNoMercyRecomp/src/main/native/native_rom_audio.cpp -- Clean native C++ start_channel_voice
void aud_start_channel_voice(P<void> channel, s32 index);
// func_80028888: exe/WWFNoMercyRecomp/src/main/native/native_rom_hud_flash_story.cpp -- Clean native C++ apply_channel_volume_and_pan
void hfs_apply_channel_volume_and_pan(P<void> channel, s32 index);
// func_800289F0: exe/WWFNoMercyRecomp/src/main/native/native_rom_audio_gfx_menus.cpp -- Clean native C++ update_channel_pitch
void agm_update_channel_pitch(P<void> channel, s32 index, f32 pitch_offset);
// func_80028AFC: exe/WWFNoMercyRecomp/src/main/native/native_rom_search_loops_save.cpp -- Clean native C++ start_channel_envelope
void sls_start_channel_envelope(P<void> channel);
// func_80028B6C: exe/WWFNoMercyRecomp/src/main/native/native_rom_ai_menus_audio.cpp -- Clean native C++ channel_envelope_step
void ama_channel_envelope_step(P<void> channel);
// func_80028D48: exe/WWFNoMercyRecomp/src/main/native/native_rom_misc_helpers.cpp -- Clean native C++ reset_channel_auto_pan
void misc_reset_channel_auto_pan(P<void> channel);
// func_80028D64: exe/WWFNoMercyRecomp/src/main/native/native_rom_pfs_menus_combat.cpp -- Clean native C++ channel_auto_pan_step
void pmc_channel_auto_pan_step(P<void> channel);
// func_80028E1C: exe/WWFNoMercyRecomp/src/main/native/native_rom_engine_utils.cpp -- Clean native C++ channel_gate_step
f32 eng_channel_gate_step(P<void> channel);
// func_80028E74: exe/WWFNoMercyRecomp/src/main/native/native_rom_cards_hud_sound.cpp -- Clean native C++ channel_vibrato
f32 chs_channel_vibrato(P<void> channel);
// func_80028ED8: exe/WWFNoMercyRecomp/src/main/native/native_rom_hud_flash_story.cpp -- Clean native C++ channel_level_track_step
void hfs_channel_level_track_step(s32 channel);
// func_80028F9C: exe/WWFNoMercyRecomp/src/main/native/native_rom_audio_gfx_menus.cpp -- Clean native C++ channel_bend_track_step
void agm_channel_bend_track_step(P<void> channel);
// func_800290B0: exe/WWFNoMercyRecomp/src/main/native/native_rom_cards_hud_sound.cpp -- Clean native C++ power_of_two
f32 chs_power_of_two(f32 x);
// func_80029244: exe/WWFNoMercyRecomp/src/main/native/native_rom_ai_menus_audio.cpp -- Clean native C++ relocate_sample_bank
void ama_relocate_sample_bank(P<void> bank, s32 wave_data);
// func_800293DC: exe/WWFNoMercyRecomp/src/main/native/native_rom_audio.cpp -- Clean native C++ sound_script_random
s32 aud_script_random(s32 range);
// func_80029470: exe/WWFNoMercyRecomp/src/main/native/native_rom_audio_gfx_menus.cpp -- Clean native C++ reset_sound_channel
void agm_reset_sound_channel(P<s8> channel);
// func_80029774: exe/WWFNoMercyRecomp/src/main/native/native_rom_mem_str.cpp -- Clean native C++ add_to_nonzero_words
void mem_add_to_nonzero_words(P<s32> list, s32 amount, s32 count);
// func_800297AC: exe/WWFNoMercyRecomp/src/main/native/native_rom_arena_widgets_anim.cpp -- Clean native C++ restart_sound_on_channel
s32 awa_restart_sound_on_channel(s32 channel, P<void> bank, s32 sound, s32 volume, s32 pan, s32 priority);
// func_8002985C: exe/WWFNoMercyRecomp/src/main/native/native_rom_combat_ai_audio.cpp -- Clean native C++ start_sound_on_free_channel
s32 caa_start_sound_on_free_channel(P<void> bank, s32 sound, s32 volume, s32 pan, s32 priority);
// func_80029A04: exe/WWFNoMercyRecomp/src/main/native/native_rom_menus_ai_fx_pfs.cpp -- Clean native C++ start_song
s32 maf_start_song(P<void> song);
// func_80029C70: exe/WWFNoMercyRecomp/src/main/native/native_rom_audio.cpp -- Clean native C++ change_sound_flags
void aud_change_sound_flags(s32 handle, s32 keep, s32 set_bits);
// func_80029CC4: exe/WWFNoMercyRecomp/src/main/native/native_rom_audio.cpp -- Clean native C++ set_mono_sound
void aud_set_mono_sound(s32 mono);
// func_80029CD0: exe/WWFNoMercyRecomp/src/main/native/native_rom_misc_helpers.cpp -- Clean native C++ script_end
s32 misc_script_end(P<void> channel);
// func_80029CF0: exe/WWFNoMercyRecomp/src/main/native/native_rom_engine_utils.cpp -- Clean native C++ script_set_instrument
s32 eng_script_set_instrument(P<void> channel, P<void> script);
// func_80029D20: exe/WWFNoMercyRecomp/src/main/native/native_rom_misc_helpers.cpp -- Clean native C++ script_set_glide
P<void> misc_script_set_glide(P<void> channel, P<u8> script);
// func_80029D40: exe/WWFNoMercyRecomp/src/main/native/native_rom_short_helpers.cpp -- Clean native C++ script_glide_off
s32 sh_script_glide_off(P<void> channel, s32 script);
// func_80029D4C: exe/WWFNoMercyRecomp/src/main/native/native_rom_story_scheduler_draw.cpp -- Clean native C++ script_set_envelope
s32 ssd_script_set_envelope(P<void> channel, P<void> script);
// func_80029E74: exe/WWFNoMercyRecomp/src/main/native/native_rom_audio_gfx_menus.cpp -- Clean native C++ set_song_tempo
s32 agm_set_song_tempo(P<void> channel, P<u8> data);
// func_80029F58: exe/WWFNoMercyRecomp/src/main/native/native_rom_misc_helpers.cpp -- Clean native C++ script_set_release_gap
P<void> misc_script_set_release_gap(P<void> channel, P<u8> script);
// func_80029F6C: exe/WWFNoMercyRecomp/src/main/native/native_rom_misc_helpers.cpp -- Clean native C++ script_set_hold_time
P<void> misc_script_set_hold_time(P<void> channel, P<void> script);
// func_80029F90: exe/WWFNoMercyRecomp/src/main/native/native_rom_core_helpers.cpp -- Clean native C++ script_set_vibrato
P<void> core_script_set_vibrato(P<void> channel, P<void> script);
// func_8002A000: exe/WWFNoMercyRecomp/src/main/native/native_rom_core_helpers.cpp -- Clean native C++ script_set_inverted_vibrato
P<void> core_script_set_inverted_vibrato(P<void> channel, P<void> script);
// func_8002A074: exe/WWFNoMercyRecomp/src/main/native/native_rom_short_helpers.cpp -- Clean native C++ script_vibrato_off
s32 sh_script_vibrato_off(P<void> channel, s32 script);
// func_8002A084: exe/WWFNoMercyRecomp/src/main/native/native_rom_core_helpers.cpp -- Clean native C++ script_set_note_length
P<void> core_script_set_note_length(P<void> channel, P<void> script);
// func_8002A0B4: exe/WWFNoMercyRecomp/src/main/native/native_rom_short_helpers.cpp -- Clean native C++ script_next_note_has_length
s32 sh_script_next_note_has_length(P<void> channel, s32 script);
// func_8002A0C4: exe/WWFNoMercyRecomp/src/main/native/native_rom_short_helpers.cpp -- Clean native C++ script_set_transpose
P<void> sh_script_set_transpose(P<void> channel, P<u8> script);
// func_8002A0D4: exe/WWFNoMercyRecomp/src/main/native/native_rom_short_helpers.cpp -- Clean native C++ script_ignore_transpose
s32 sh_script_ignore_transpose(P<void> channel, s32 script);
// func_8002A0E4: exe/WWFNoMercyRecomp/src/main/native/native_rom_engine_utils.cpp -- Clean native C++ script_set_fine_tune
P<void> eng_script_set_fine_tune(P<void> channel, P<u8> script);
// func_8002A13C: exe/WWFNoMercyRecomp/src/main/native/native_rom_audio.cpp -- Clean native C++ script_envelope_hold_on
s32 aud_script_envelope_hold_on(P<void> channel, s32 script);
// func_8002A14C: exe/WWFNoMercyRecomp/src/main/native/native_rom_audio.cpp -- Clean native C++ script_envelope_hold_off
s32 aud_script_envelope_hold_off(P<void> channel, s32 script);
// func_8002A158: exe/WWFNoMercyRecomp/src/main/native/native_rom_short_helpers.cpp -- Clean native C++ script_tie_on
s32 sh_script_tie_on(P<void> channel, s32 script);
// func_8002A168: exe/WWFNoMercyRecomp/src/main/native/native_rom_short_helpers.cpp -- Clean native C++ script_tie_off
s32 sh_script_tie_off(P<void> channel, s32 script);
// func_8002A174: exe/WWFNoMercyRecomp/src/main/native/native_rom_quads_combat_save.cpp -- Clean native C++ script_loop_start
s32 qcs_script_loop_start(P<void> channel, s32 script);
// func_8002A1E0: exe/WWFNoMercyRecomp/src/main/native/native_rom_misc_helpers.cpp -- Clean native C++ script_set_gate
P<void> misc_script_set_gate(P<void> channel, P<void> script);
// func_8002A208: exe/WWFNoMercyRecomp/src/main/native/native_rom_short_helpers.cpp -- Clean native C++ script_gate_off
s32 sh_script_gate_off(P<void> channel, s32 script);
// func_8002A214: exe/WWFNoMercyRecomp/src/main/native/native_rom_short_helpers.cpp -- Clean native C++ script_velocity_per_note_on
s32 sh_script_velocity_per_note_on(P<void> channel, s32 script);
// func_8002A224: exe/WWFNoMercyRecomp/src/main/native/native_rom_short_helpers.cpp -- Clean native C++ script_velocity_per_note_off
s32 sh_script_velocity_per_note_off(P<void> channel, s32 script);
// func_8002A230: exe/WWFNoMercyRecomp/src/main/native/native_rom_misc_helpers.cpp -- Clean native C++ script_set_velocity
P<void> misc_script_set_velocity(P<void> channel, P<u8> script);
// func_8002A244: exe/WWFNoMercyRecomp/src/main/native/native_rom_misc_helpers.cpp -- Clean native C++ script_set_pan
P<void> misc_script_set_pan(P<void> channel, P<u8> script);
// func_8002A260: exe/WWFNoMercyRecomp/src/main/native/native_rom_leaf_utils.cpp -- Clean native C++ script_skip_2
s32 util_script_skip_2(s32 script);
// func_8002A268: exe/WWFNoMercyRecomp/src/main/native/native_rom_cards_hud_sound.cpp -- Clean native C++ script_set_drum_map
s32 chs_script_set_drum_map(P<void> channel, P<void> script);
// func_8002A2B0: exe/WWFNoMercyRecomp/src/main/native/native_rom_short_helpers.cpp -- Clean native C++ script_drum_map_off
s32 sh_script_drum_map_off(P<void> channel, s32 script);
// func_8002A2BC: exe/WWFNoMercyRecomp/src/main/native/native_rom_leaf_utils.cpp -- Clean native C++ script_skip_1
s32 util_script_skip_1(s32 script);
// func_8002A2C4: exe/WWFNoMercyRecomp/src/main/native/native_rom_pfs_menus_combat.cpp -- Clean native C++ script_jump_with_tracks
s32 pmc_script_jump_with_tracks(P<void> channel, P<void> script);
// func_8002A334: exe/WWFNoMercyRecomp/src/main/native/native_rom_audio.cpp -- Clean native C++ script_set_reverb_amount
P<void> aud_script_set_reverb_amount(P<void> channel, P<u8> script);
// func_8002A344: exe/WWFNoMercyRecomp/src/main/native/native_rom_core_helpers.cpp -- Clean native C++ script_random_transpose
P<void> core_script_random_transpose(P<void> channel, P<void> script);
// func_8002A394: exe/WWFNoMercyRecomp/src/main/native/native_rom_core_helpers.cpp -- Clean native C++ script_random_level
P<void> core_script_random_level(P<void> channel, P<void> script);
// func_8002A3E4: exe/WWFNoMercyRecomp/src/main/native/native_rom_core_helpers.cpp -- Clean native C++ script_random_pan
P<void> core_script_random_pan(P<void> channel, P<void> script);
// func_8002A434: exe/WWFNoMercyRecomp/src/main/native/native_rom_short_helpers.cpp -- Clean native C++ script_set_level
P<void> sh_script_set_level(P<void> channel, P<u8> script);
// func_8002A444: exe/WWFNoMercyRecomp/src/main/native/native_rom_ai_menus_audio.cpp -- Clean native C++ script_start_sub_sound
s32 ama_script_start_sub_sound(P<void> channel, P<void> script);
// func_8002A514: exe/WWFNoMercyRecomp/src/main/native/native_rom_core_helpers.cpp -- Clean native C++ script_set_bend_range
P<void> core_script_set_bend_range(P<void> channel, P<u8> script);
// func_8002A550: exe/WWFNoMercyRecomp/src/main/native/native_rom_short_helpers.cpp -- Clean native C++ script_set_auto_pan_speed
P<void> sh_script_set_auto_pan_speed(P<void> channel, P<u8> script);
// func_8002A560: exe/WWFNoMercyRecomp/src/main/native/native_rom_audio.cpp -- Clean native C++ script_select_reverb
P<void> aud_script_select_reverb(P<u8> script);
// func_8002A5A4: exe/WWFNoMercyRecomp/src/main/native/native_rom_quads_combat_save.cpp -- Clean native C++ script_sound_event
s32 qcs_script_sound_event(P<void> channel, P<void> script);
// func_8002A614: exe/WWFNoMercyRecomp/src/main/native/native_rom_short_helpers.cpp -- Clean native C++ script_note_length_off
s32 sh_script_note_length_off(P<void> channel, s32 script);
// func_8002A620: exe/WWFNoMercyRecomp/src/main/native/native_rom_engine_utils.cpp -- Clean native C++ n_al_init
void eng_n_al_init(s32 globals, s32 config);
// func_8002A688: exe/WWFNoMercyRecomp/src/main/native/native_rom_combat_ai_audio.cpp -- Clean native C++ n_al_syn_new
void caa_n_al_syn_new(P<void> config);
// func_8002A8F8: exe/WWFNoMercyRecomp/src/main/native/native_rom_misc_helpers.cpp -- Clean native C++ n_al_syn_alloc_fx
s32 misc_n_al_syn_alloc_fx(s32 bus, s32 config, s32 heap);
// func_8002A948: exe/WWFNoMercyRecomp/src/main/native/native_rom_gfx_text_audio.cpp -- Clean native C++ n_al_fx_new
void gta_n_al_fx_new(P<s32> fx, P<void> config, s32 heap);
// func_8002AA90: exe/WWFNoMercyRecomp/src/main/native/native_rom_gfx_editor_ai.cpp -- Clean native C++ load_reverb_params
void gea_load_reverb_params(P<void> params);
// func_8002AD70: exe/WWFNoMercyRecomp/src/main/native/native_rom_audio.cpp -- Clean native C++ use_custom_reverb
void aud_use_custom_reverb(P<void> config);
// func_8002AD88: exe/WWFNoMercyRecomp/src/main/native/native_rom_engine_utils.cpp -- Clean native C++ largest_first_value
s32 eng_largest_first_value(void);
// func_8002ADCC: exe/WWFNoMercyRecomp/src/main/native/native_rom_engine_utils.cpp -- Clean native C++ largest_second_value
s32 eng_largest_second_value(void);
// func_8002AE10: exe/WWFNoMercyRecomp/src/main/native/native_rom_audio.cpp -- Clean native C++ select_reverb_preset
s32 aud_select_reverb_preset(s32 preset);
// func_8002AE70: exe/WWFNoMercyRecomp/src/main/native/native_rom_audio_gfx_menus.cpp -- Clean native C++ set_up_audio_dma
s32 agm_set_up_audio_dma(s32 count, s32 size);
// func_8002AFE4: exe/WWFNoMercyRecomp/src/main/native/native_rom_hud_flash_story.cpp -- Clean native C++ clear_audio_dma
void hfs_clear_audio_dma(void);
// func_8002B0B4: exe/WWFNoMercyRecomp/src/main/native/native_rom_audio.cpp -- Clean native C++ audio_dma_new
s32 aud_dma_new(void);
// func_8002B12C: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_ai_menus.cpp -- Clean native C++ audio_dma_cache_get
P<M2C_UNK> gam_audio_dma_cache_get(u32 rom_address, s32 length);
// func_8002B2D0: exe/WWFNoMercyRecomp/src/main/native/native_rom_audio.cpp -- Clean native C++ set_audio_scheduler
void aud_set_scheduler(s32 scheduler);
// func_8002B2DC: exe/WWFNoMercyRecomp/src/main/native/native_rom_gfx_text_audio.cpp -- Clean native C++ audio_add_scheduler_client
void gta_audio_add_scheduler_client(void);
// func_8002B340: exe/WWFNoMercyRecomp/src/main/native/native_rom_cards_hud_sound.cpp -- Clean native C++ wait_for_audio_retrace
s32 chs_wait_for_audio_retrace(void);
// func_8002B3A0: exe/WWFNoMercyRecomp/src/main/native/native_rom_ai_menus_audio.cpp -- Clean native C++ run_audio_task
void ama_run_audio_task(recomp_context* ctx, P<void> task);
// func_8002B480: exe/WWFNoMercyRecomp/src/main/native/native_rom_audio_gfx_menus.cpp -- Clean native C++ create_audio_manager
void agm_create_audio_manager(P<void> settings, s32 fields, s32 flag);
// func_8002B740: exe/WWFNoMercyRecomp/src/main/native/native_rom_audio.cpp -- Clean native C++ set_up_audio_heap
void aud_set_up_heap(s32 base, s32 size);
// func_8002B78C: exe/WWFNoMercyRecomp/src/main/native/native_rom_audio.cpp -- Clean native C++ audio_alloc
s32 aud_alloc(s32 size);
// func_8002B7BC: exe/WWFNoMercyRecomp/src/main/native/native_rom_audio.cpp -- Clean native C++ audio_heap_used
s32 aud_heap_used(void);
// func_8002B7D4: exe/WWFNoMercyRecomp/src/main/native/native_rom_audio.cpp -- Clean native C++ audio_heap
s32 aud_heap(void);
// func_8002B7E0: exe/WWFNoMercyRecomp/src/main/native/native_rom_mem_str.cpp -- Clean native C++ fill_bytes
void mem_fill_bytes(P<s8> destination, s32 value, s32 count);
// func_8002B80C: exe/WWFNoMercyRecomp/src/main/native/native_rom_tournament_fx_save.cpp -- Clean native C++ move_bytes
void tfs_move_bytes(u32 destination, u32 source, s32 length);
// func_8002B880: exe/WWFNoMercyRecomp/src/main/native/native_rom_audio.cpp -- Clean native C++ set_audio_frame_sizes
s32 aud_set_frame_sizes(s32 fields, s32 rate, u32 refresh, s32 extra_percent);
// func_8002B924: exe/WWFNoMercyRecomp/src/main/native/native_rom_gfx_text_audio.cpp -- Clean native C++ next_audio_frame_size
s32 gta_next_audio_frame_size(u32 queued);
// func_8002B9B0: exe/WWFNoMercyRecomp/src/main/native/native_rom_pfs_menus_combat.cpp -- Clean native C++ n_al_aux_bus_pull
s32 pmc_n_al_aux_bus_pull(s32 sample_offset, s32 commands);
// func_8002BA50: exe/WWFNoMercyRecomp/src/main/native/native_rom_menus_ai_fx_pfs.cpp -- Clean native C++ n_al_fx_new_stock
void maf_n_al_fx_new_stock(P<s32> fx, P<void> config, s32 heap);
// func_8002BE3C: exe/WWFNoMercyRecomp/src/main/native/native_rom_ai_menus_audio.cpp -- Clean native C++ n_al_pvoice_new
void ama_n_al_pvoice_new(P<void> voice, s32 dma_new, s32 heap);
// func_8002BF70: exe/WWFNoMercyRecomp/src/main/native/native_rom_clean_final_goto.cpp -- Clean native C++ n_al_envmixer_pull
s32 cfg_n_al_envmixer_pull(P<void> voice, s32 arg1, s32 arg2);
// func_8002C4E8: exe/WWFNoMercyRecomp/src/main/native/native_rom_bones_rules_combat.cpp -- Clean native C++ n_al_envmixer_param
s32 brc_n_al_envmixer_param(P<void> filter, s32 param_id, P<M2C_UNK> param);
// func_8002C58C: exe/WWFNoMercyRecomp/src/main/native/native_rom_menus_ai_fx_pfs.cpp -- Clean native C++ n_envmixer_pull_sub_frame
s32 maf_n_envmixer_pull_sub_frame(P<void> voice, s32 in_buffer, s32 out_count, s32 commands);
// func_8002C7AC: exe/WWFNoMercyRecomp/src/main/native/native_rom_bones_rules_combat.cpp -- Clean native C++ n_envmixer_rate
s32 brc_n_envmixer_rate(f64 volume, f64 target, s32 count, P<s16> rate_fraction);
// func_8002C8EC: exe/WWFNoMercyRecomp/src/main/native/native_rom_core_helpers.cpp -- Clean native C++ n_get_vol
s32 core_n_get_vol(s32 volume, s32 samples, s32 rate_whole, s32 rate_fraction);
// func_8002C940: exe/WWFNoMercyRecomp/src/main/native/native_rom_hud_tiles_menus_ai.cpp -- Clean native C++ n_al_adpcm_pull
s32 htm_n_al_adpcm_pull(P<void> voice, P<s16> arg1, s32 arg2, P<void> arg3);
// func_8002CD88: exe/WWFNoMercyRecomp/src/main/native/native_rom_gfx_editor_ai.cpp -- Clean native C++ n_al_load_param
void gea_n_al_load_param(P<void> filter, s32 param_id, P<s32> param);
// func_8002CF14: exe/WWFNoMercyRecomp/src/main/native/native_rom_story_scheduler_draw.cpp -- Clean native C++ n_decode_chunk
s32 ssd_n_decode_chunk(s32 commands, P<void> filter, s32 samples, s32 bytes, u16 out_addr, s32 in_addr, s32 flags);
// func_8002D060: exe/WWFNoMercyRecomp/src/main/native/native_rom_audio_gfx_menus.cpp -- Clean native C++ n_al_resample_pull
P<void> agm_n_al_resample_pull(P<void> voice, P<u16> arg1, s32 arg2);
// func_8002D21C: exe/WWFNoMercyRecomp/src/main/native/native_rom_misc_helpers.cpp -- Clean native C++ n_al_resample_param
s32 misc_n_al_resample_param(s32 filter, s32 param_id, s32 param);
// func_8002D240: exe/WWFNoMercyRecomp/src/main/native/native_rom_hud_tiles_menus_ai.cpp -- Clean native C++ n_al_fx_pull
s32 htm_n_al_fx_pull(s32 sample_offset, s32 commands);
// func_8002D550: exe/WWFNoMercyRecomp/src/main/native/native_rom_story_scheduler_draw.cpp -- Clean native C++ n_al_fx_param_hdl
s32 ssd_n_al_fx_param_hdl(P<void> fx, s32 param, P<s32> value);
// func_8002D740: exe/WWFNoMercyRecomp/src/main/native/native_rom_audio_gfx_menus.cpp -- Clean native C++ n_fx_load_output_buffer
P<void> agm_n_fx_load_output_buffer(P<void> fx, P<void> delay, s32 buffer, s32 commands);
// func_8002D950: exe/WWFNoMercyRecomp/src/main/native/native_rom_hud_flash_story.cpp -- Clean native C++ n_fx_load_buffer
P<void> hfs_n_fx_load_buffer(P<void> fx, u32 position, s32 buffer, s32 count, P<void> commands);
// func_8002DA78: exe/WWFNoMercyRecomp/src/main/native/native_rom_hud_flash_story.cpp -- Clean native C++ n_fx_save_buffer
P<void> hfs_n_fx_save_buffer(P<void> fx, u32 position, s32 buffer, P<void> commands);
// func_8002DB90: exe/WWFNoMercyRecomp/src/main/native/native_rom_engine_utils.cpp -- Clean native C++ n_fx_filter_buffer
P<void> eng_n_fx_filter_buffer(P<void> filter, s32 buffer, P<void> commands);
// func_8002DC30: exe/WWFNoMercyRecomp/src/main/native/native_rom_core_helpers.cpp -- Clean native C++ n_al_init_stock
void core_n_al_init_stock(s32 globals, s32 config);
// func_8002DC74: exe/WWFNoMercyRecomp/src/main/native/native_rom_misc_helpers.cpp -- Clean native C++ n_al_close
void misc_n_al_close(void);
// func_8002DCB0: exe/WWFNoMercyRecomp/src/main/native/native_rom_core_helpers.cpp -- Clean native C++ n_al_syn_add_player
void core_n_al_syn_add_player(P<void> player);
// func_8002DD00: exe/WWFNoMercyRecomp/src/main/native/native_rom_story_scheduler_draw.cpp -- Clean native C++ n_al_syn_alloc_voice
s32 ssd_n_al_syn_alloc_voice(P<void> voice, P<void> config);
// func_8002DE18: exe/WWFNoMercyRecomp/src/main/native/native_rom_bones_rules_combat.cpp -- Clean native C++ n_allocate_pvoice
s32 brc_n_allocate_pvoice(P<P<void>> out, u32 priority);
// func_8002DEE0: exe/WWFNoMercyRecomp/src/main/native/native_rom_leaf_utils.cpp -- Clean native C++ n_al_syn_delete
void util_n_al_syn_delete(void);
// func_8002DEF0: exe/WWFNoMercyRecomp/src/main/native/native_rom_quads_combat_save.cpp -- Clean native C++ n_al_syn_set_fx_mix
void qcs_n_al_syn_set_fx_mix(P<void> voice, s32 amount);
// func_8002DF90: exe/WWFNoMercyRecomp/src/main/native/native_rom_gfx_text_audio.cpp -- Clean native C++ n_al_syn_set_pan
void gta_n_al_syn_set_pan(P<void> voice, s32 pan);
// func_8002E020: exe/WWFNoMercyRecomp/src/main/native/native_rom_gfx_text_audio.cpp -- Clean native C++ n_al_syn_set_pitch
void gta_n_al_syn_set_pitch(P<void> voice, f32 ratio);
// func_8002E0B0: exe/WWFNoMercyRecomp/src/main/native/native_rom_quads_combat_save.cpp -- Clean native C++ n_al_syn_set_vol
void qcs_n_al_syn_set_vol(P<void> voice, s32 volume, s32 duration);
// func_8002E160: exe/WWFNoMercyRecomp/src/main/native/native_rom_tournament_fx_save.cpp -- Clean native C++ n_al_syn_start_voice
void tfs_n_al_syn_start_voice(P<void> voice, s32 wave);
// func_8002E1F0: exe/WWFNoMercyRecomp/src/main/native/native_rom_gfx_text_audio.cpp -- Clean native C++ n_al_syn_stop_voice
void gta_n_al_syn_stop_voice(P<void> voice);
// func_8002E270: exe/WWFNoMercyRecomp/src/main/native/native_rom_combat_ai_audio.cpp -- Clean native C++ n_al_syn_new_stock
void caa_n_al_syn_new_stock(P<void> config);
// func_8002E4E0: exe/WWFNoMercyRecomp/src/main/native/native_rom_combat_ai_audio.cpp -- Clean native C++ n_al_audio_frame
s32 caa_n_al_audio_frame(s32 commands, P<s32> count, s32 out_buffer, s32 samples);
// func_8002E648: exe/WWFNoMercyRecomp/src/main/native/native_rom_core_helpers.cpp -- Clean native C++ n_alloc_param
P<M2C_UNK> core_n_alloc_param(void);
// func_8002E674: exe/WWFNoMercyRecomp/src/main/native/native_rom_short_helpers.cpp -- Clean native C++ n_free_param
void sh_n_free_param(P<M2C_UNK> update);
// func_8002E68C: exe/WWFNoMercyRecomp/src/main/native/native_rom_engine_utils.cpp -- Clean native C++ n_collect_pvoices
void eng_n_collect_pvoices(void);
// func_8002E6EC: exe/WWFNoMercyRecomp/src/main/native/native_rom_audio.cpp -- Clean native C++ n_free_pvoice
void aud_n_free_pvoice(s32 pvoice);
// func_8002E724: exe/WWFNoMercyRecomp/src/main/native/native_rom_leaf_utils.cpp -- Clean native C++ n_time_to_samples_no_round
s32 util_n_time_to_samples_no_round(s32 micros);
// func_8002E774: exe/WWFNoMercyRecomp/src/main/native/native_rom_leaf_utils.cpp -- Clean native C++ n_time_to_samples
s32 util_n_time_to_samples(s32 micros);
// func_8002E7D0: exe/WWFNoMercyRecomp/src/main/native/native_rom_engine_utils.cpp -- Clean native C++ n_al_save_pull
P<void> eng_n_al_save_pull(s32 arg0, s32 commands, s32 arg2, s32 arg3);
// func_8002E820: exe/WWFNoMercyRecomp/src/main/native/native_rom_misc_helpers.cpp -- Clean native C++ n_al_syn_alloc_fx_stock
s32 misc_n_al_syn_alloc_fx_stock(s32 bus, s32 config, s32 heap);
// func_8002E870: exe/WWFNoMercyRecomp/src/main/native/native_rom_tournament_fx_save.cpp -- Clean native C++ n_al_main_bus_pull
s32 tfs_n_al_main_bus_pull(P<void> commands);
// func_8002EBB0: exe/WWFNoMercyRecomp/src/main/native/native_rom_gfx_editor_ai.cpp -- Clean native C++ epi_raw_start_dma
s32 gea_epi_raw_start_dma(P<void> handle, s32 arg1, s32 arg2, s32 arg3, s32 arg4);
// func_8002EFC0: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_combat_editor.cpp -- Clean native C++ dev_mgr_main
void gce_dev_mgr_main(recomp_context* ctx, P<void> manager);
// func_8002F380: exe/WWFNoMercyRecomp/src/main/native/native_rom_misc_helpers.cpp -- Clean native C++ pi_create_access_queue
void misc_pi_create_access_queue(void);
// func_8002F3D4: exe/WWFNoMercyRecomp/src/main/native/native_rom_core_helpers.cpp -- Clean native C++ pi_get_access
void core_pi_get_access(void);
// func_8002F440: exe/WWFNoMercyRecomp/src/main/native/native_rom_short_helpers.cpp -- Clean native C++ pi_release_access
void sh_pi_release_access(void);
// func_8002F470: exe/WWFNoMercyRecomp/src/main/native/native_rom_audio_gfx_menus.cpp -- Clean native C++ voice_init
s32 agm_voice_init(s32 queue, P<void> handle, s32 channel);
// func_8002F590: exe/WWFNoMercyRecomp/src/main/native/native_rom_cards_hud_sound.cpp -- Clean native C++ voice_check_result
s32 chs_voice_check_result(P<void> handle, s32 status_out);
// func_8002F630: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_ai_menus.cpp -- Clean native C++ voice_cont_write4
u32 gam_voice_cont_write4(s32 queue, s32 channel, s32 address, s32 buffer);
// func_8002F820: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_loops_combat.cpp -- Clean native C++ voice_set_ad_converter
u32 glc_voice_set_ad_converter(s32 queue, s32 channel, s32 value);
// func_8002F9D0: exe/WWFNoMercyRecomp/src/main/native/native_rom_pfs_menus_combat.cpp -- Clean native C++ cont_data_crc_of_length
s32 pmc_cont_data_crc_of_length(P<u8> data, u32 length);
// func_8002FA50: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_ai_menus.cpp -- Clean native C++ voice_cont_read2
u32 gam_voice_cont_read2(s32 queue, s32 channel, s32 address, s32 buffer);
// func_8002FC40: exe/WWFNoMercyRecomp/src/main/native/native_rom_combat_ai_audio.cpp -- Clean native C++ voice_get_status
u32 caa_voice_get_status(s32 queue, s32 channel, P<u8> status_out);
// func_8002FE00: exe/WWFNoMercyRecomp/src/main/native/native_rom_arena_widgets_anim.cpp -- Clean native C++ cont_channel_reset
s32 awa_cont_channel_reset(s32 queue, s32 channel);
// func_800308F0: exe/WWFNoMercyRecomp/src/main/native/native_rom_tournament_fx_save.cpp -- Clean native C++ init_lpfilter
void tfs_init_lpfilter(P<void> lp);
// func_80030994: exe/WWFNoMercyRecomp/src/main/native/native_rom_hud_tiles_menus_ai.cpp -- Clean native C++ al_fx_new
void htm_al_fx_new(s32 fx, P<void> config, s32 heap);
// func_80030E2C: exe/WWFNoMercyRecomp/src/main/native/native_rom_arena_widgets_anim.cpp -- Clean native C++ al_envmixer_new
void awa_al_envmixer_new(s32 mixer, s32 heap);
// func_80030EE4: exe/WWFNoMercyRecomp/src/main/native/native_rom_pfs_menus_combat.cpp -- Clean native C++ al_load_new
void pmc_al_load_new(s32 filter, s32 dma_new, s32 heap);
// func_80030F94: exe/WWFNoMercyRecomp/src/main/native/native_rom_engine_utils.cpp -- Clean native C++ al_resample_new
void eng_al_resample_new(s32 resampler, s32 heap);
// func_80031020: exe/WWFNoMercyRecomp/src/main/native/native_rom_core_helpers.cpp -- Clean native C++ al_aux_bus_new
void core_al_aux_bus_new(s32 bus, s32 sources, s32 max_sources);
// func_8003107C: exe/WWFNoMercyRecomp/src/main/native/native_rom_core_helpers.cpp -- Clean native C++ al_main_bus_new
void core_al_main_bus_new(s32 bus, s32 sources, s32 max_sources);
// func_800310D8: exe/WWFNoMercyRecomp/src/main/native/native_rom_misc_helpers.cpp -- Clean native C++ al_save_new
void misc_al_save_new(s32 save);
// func_80031120: exe/WWFNoMercyRecomp/src/main/native/native_rom_clean_final_goto.cpp -- Clean native C++ al_adpcm_pull
s32 cfg_al_adpcm_pull(P<void> filter, P<s16> arg1, s32 arg2, P<void> arg4);
// func_80031564: exe/WWFNoMercyRecomp/src/main/native/native_rom_clean_final_goto.cpp -- Clean native C++ al_raw16_pull
s32 cfg_al_raw16_pull(P<void> filter, P<u16> out, s32 count, P<void> commands);
// func_80031900: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_combat_fx.cpp -- Clean native C++ al_load_param
void gcf_al_load_param(s32 filter, s32 param_id, P<s32> param);
// func_80031AAC: exe/WWFNoMercyRecomp/src/main/native/native_rom_ai_menus_audio.cpp -- Clean native C++ al_decode_chunk
s32 ama_al_decode_chunk(s32 commands, P<void> filter, s32 samples, s32 bytes, u16 out_addr, s32 in_addr, s32 flags);
// func_80031C30: exe/WWFNoMercyRecomp/src/main/native/native_rom_audio_gfx_menus.cpp -- Clean native C++ al_aux_bus_pull
s32 agm_al_aux_bus_pull(P<void> bus, s32 out, s32 count, s32 offset, s32 commands);
// func_80031D0C: exe/WWFNoMercyRecomp/src/main/native/native_rom_core_helpers.cpp -- Clean native C++ al_aux_bus_param
s32 core_al_aux_bus_param(P<void> bus, s32 param_id, s32 param);
// func_80031D40: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_large_a.cpp -- Clean native C++ al_envmixer_pull
s32 gla_al_envmixer_pull(P<void> filter, s32 count, s32 offset, s32 commands);
// func_80032240: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_loops_combat.cpp -- Clean native C++ al_envmixer_param
s32 glc_al_envmixer_param(P<void> filter, s32 param_id, s32 param);
// func_80032314: exe/WWFNoMercyRecomp/src/main/native/native_rom_hud_tiles_menus_ai.cpp -- Clean native C++ envmixer_pull_sub_frame
s32 htm_envmixer_pull_sub_frame(P<void> mixer, s32 in_buffer, P<s16> out_buffer, s32 out_count, s32 arg4, s32 commands);
// func_800325E8: exe/WWFNoMercyRecomp/src/main/native/native_rom_tournament_fx_save.cpp -- Clean native C++ frexp_double
f64 tfs_frexp_double(f64 value, P<s32> exponent);
// func_800326C8: exe/WWFNoMercyRecomp/src/main/native/native_rom_misc_helpers.cpp -- Clean native C++ ldexp_double
f64 misc_ldexp_double(f64 value, s32 exponent);
// func_800326EC: exe/WWFNoMercyRecomp/src/main/native/native_rom_combat_ai_audio.cpp -- Clean native C++ envmixer_rate
s32 caa_envmixer_rate(f64 volume, f64 target, s32 count, P<s16> rate_fraction);
// func_8003296C: exe/WWFNoMercyRecomp/src/main/native/native_rom_quads_combat_save.cpp -- Clean native C++ al_get_vol
f32 qcs_al_get_vol(f32 volume, s32 samples, s32 rate_m, s32 rate_l);
// func_800329F0: exe/WWFNoMercyRecomp/src/main/native/native_rom_misc_helpers.cpp -- Clean native C++ al_filter_new
void misc_al_filter_new(P<void> filter, s32 handler, s32 set_param, s32 filter_type);
// func_80032A10: exe/WWFNoMercyRecomp/src/main/native/native_rom_ai_menus_audio.cpp -- Clean native C++ al_main_bus_pull
s32 ama_al_main_bus_pull(P<void> bus, s32 out, s32 count, s32 offset, s32 commands);
// func_80032B50: exe/WWFNoMercyRecomp/src/main/native/native_rom_core_helpers.cpp -- Clean native C++ al_main_bus_param
s32 core_al_main_bus_param(P<void> bus, s32 param_id, s32 param);
// func_80032B80: exe/WWFNoMercyRecomp/src/main/native/native_rom_combat_ai_audio.cpp -- Clean native C++ al_resample_pull
s32 caa_al_resample_pull(P<void> filter, P<u16> out, s32 count, s32 commands);
// func_80032D6C: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_loops_combat.cpp -- Clean native C++ al_resample_param
s32 glc_al_resample_param(P<void> filter, s32 param_id, s32 param);
// func_80032E30: exe/WWFNoMercyRecomp/src/main/native/native_rom_hud_tiles_menus_ai.cpp -- Clean native C++ al_fx_pull
s32 htm_al_fx_pull(recomp_context* ctx, P<void> fx, s32 count, s32 commands);
// func_800331A4: exe/WWFNoMercyRecomp/src/main/native/native_rom_short_helpers.cpp -- Clean native C++ al_fx_param
s32 sh_al_fx_param(P<s32> fx, s32 param_id, s32 param);
// func_800331B8: exe/WWFNoMercyRecomp/src/main/native/native_rom_menus_ai_fx_pfs.cpp -- Clean native C++ al_fx_param_hdl
s32 maf_al_fx_param_hdl(P<void> fx, s32 param, P<s32> value);
// func_800333A8: exe/WWFNoMercyRecomp/src/main/native/native_rom_audio_gfx_menus.cpp -- Clean native C++ fx_load_output_buffer
P<void> agm_fx_load_output_buffer(P<void> fx, P<void> delay, s32 arg2, s32 arg3, s32 commands);
// func_800335C0: exe/WWFNoMercyRecomp/src/main/native/native_rom_ai_menus_audio.cpp -- Clean native C++ fx_load_buffer
P<void> ama_fx_load_buffer(P<void> fx, u32 position, s32 buffer, s32 count, P<void> commands);
// func_80033730: exe/WWFNoMercyRecomp/src/main/native/native_rom_story_scheduler_draw.cpp -- Clean native C++ fx_save_buffer
P<void> ssd_fx_save_buffer(P<void> fx, u32 position, s32 buffer, s32 count, P<void> commands);
// func_800338A0: exe/WWFNoMercyRecomp/src/main/native/native_rom_gfx_text_audio.cpp -- Clean native C++ fx_filter_buffer
P<void> gta_fx_filter_buffer(P<void> lp, s32 buffer, s32 count, P<void> commands);
// func_8003393C: exe/WWFNoMercyRecomp/src/main/native/native_rom_engine_utils.cpp -- Clean native C++ fx_mod_func
f32 eng_fx_mod_func(P<void> section, s32 samples);
// func_800339D0: exe/WWFNoMercyRecomp/src/main/native/native_rom_pfs_menus_combat.cpp -- Clean native C++ al_save_pull
s32 pmc_al_save_pull(recomp_context* ctx, P<void> filter, s32 count, s32 commands);
// func_80033A78: exe/WWFNoMercyRecomp/src/main/native/native_rom_misc_helpers.cpp -- Clean native C++ al_save_param
s32 misc_al_save_param(P<void> filter, s32 param_id, s32 param);
// func_80033AA0: exe/WWFNoMercyRecomp/src/main/native/native_rom_misc_helpers.cpp -- Clean native C++ al_init
void misc_al_init(s32 globals, s32 config);
// func_80033ACC: exe/WWFNoMercyRecomp/src/main/native/native_rom_misc_helpers.cpp -- Clean native C++ al_close
void misc_al_close(s32 globals);
// func_80033AFC: exe/WWFNoMercyRecomp/src/main/native/native_rom_core_helpers.cpp -- Clean native C++ al_link
void core_al_link(P<void> element, P<P<void>> after);
// func_80033B1C: exe/WWFNoMercyRecomp/src/main/native/native_rom_menus_pages.cpp -- Clean native C++ unlink_from_list
void menu_unlink_from_list(P<void> entry);
// func_80033B50: exe/WWFNoMercyRecomp/src/main/native/native_rom_audio.cpp -- Clean native C++ start_sound_heap
void aud_start_sound_heap(P<void> heap, s32 start, s32 length);
// func_80033B90: exe/WWFNoMercyRecomp/src/main/native/native_rom_mem_str.cpp -- Clean native C++ al_heap_alloc
s32 mem_al_heap_alloc(P<void> heap, s32 count, s32 size);
// func_80033BE0: exe/WWFNoMercyRecomp/src/main/native/native_rom_gfx_text_audio.cpp -- Clean native C++ al_copy
void gta_al_copy(P<u8> source, P<u8> destination, s32 length);
// func_80033C20: exe/WWFNoMercyRecomp/src/main/native/native_rom_combat_ai_audio.cpp -- Clean native C++ al_syn_new
void caa_al_syn_new(P<void> synth, P<void> config);
// func_80033EEC: exe/WWFNoMercyRecomp/src/main/native/native_rom_menus_ai_fx_pfs.cpp -- Clean native C++ al_audio_frame
s32 maf_al_audio_frame(P<void> commands, P<s32> count, s32 out_buffer, s32 samples);
// func_8003409C: exe/WWFNoMercyRecomp/src/main/native/native_rom_core_helpers.cpp -- Clean native C++ alloc_param
P<M2C_UNK> core_alloc_param(void);
// func_800340C8: exe/WWFNoMercyRecomp/src/main/native/native_rom_short_helpers.cpp -- Clean native C++ free_param
void sh_free_param(P<M2C_UNK> param);
// func_800340E0: exe/WWFNoMercyRecomp/src/main/native/native_rom_menus_pages.cpp -- Clean native C++ move_all_to_free_list
void menu_move_all_to_free_list(P<void> owner);
// func_80034134: exe/WWFNoMercyRecomp/src/main/native/native_rom_audio.cpp -- Clean native C++ free_physical_voice
void aud_free_physical_voice(s32 synth, s32 voice);
// func_80034174: exe/WWFNoMercyRecomp/src/main/native/native_rom_leaf_utils.cpp -- Clean native C++ time_to_samples_no_round
s32 util_time_to_samples_no_round(P<void> synth, s32 microseconds);
// func_800341BC: exe/WWFNoMercyRecomp/src/main/native/native_rom_leaf_utils.cpp -- Clean native C++ time_to_samples
s32 util_time_to_samples(P<void> synth, s32 microseconds);
// func_80034208: exe/WWFNoMercyRecomp/src/main/native/native_rom_engine_utils.cpp -- Clean native C++ next_sample_time
s32 eng_next_sample_time(P<void> synth, P<P<void>> client);
// func_80034260: exe/WWFNoMercyRecomp/src/main/native/native_rom_leaf_utils.cpp -- Clean native C++ al_syn_delete
void util_al_syn_delete(P<s32> synth);
// func_80034270: exe/WWFNoMercyRecomp/src/main/native/native_rom_engine_utils.cpp -- Clean native C++ al_syn_alloc_fx
s32 eng_al_syn_alloc_fx(P<void> synth, s32 bus, s32 config, s32 heap);
// func_800346B4: exe/WWFNoMercyRecomp/src/main/native/native_rom_hud_flash_story.cpp -- Clean native C++ cont_pack_read_data
void hfs_cont_pack_read_data(void);
// func_8003490C: exe/WWFNoMercyRecomp/src/main/native/native_rom_bones_rules_combat.cpp -- Clean native C++ cont_get_init_data
void brc_cont_get_init_data(P<s8> pattern, P<s16> data);
// func_800349C0: exe/WWFNoMercyRecomp/src/main/native/native_rom_hud_flash_story.cpp -- Clean native C++ cont_pack_request_data
void hfs_cont_pack_request_data(s32 command);
// func_80034A80: exe/WWFNoMercyRecomp/src/main/native/native_rom_core_helpers.cpp -- Clean native C++ cont_set_channels
s32 core_cont_set_channels(s32 channels);
// func_80034B40: exe/WWFNoMercyRecomp/src/main/native/native_rom_math.cpp -- Clean native C++ square_root
f32 math_sqrtf(f32 value);
// func_80034EF0: exe/WWFNoMercyRecomp/src/main/native/native_rom_math.cpp -- Clean native C++ cosine
f32 math_cosf(f32 angle);
// func_80035750: exe/WWFNoMercyRecomp/src/main/native/native_rom_math.cpp -- Clean native C++ gu_ortho_f
void math_gu_ortho_f(s32 float_matrix, f32 left, f32 right, f32 bottom, f32 top, f32 near, f32 far, f32 scale);
// func_80035880: exe/WWFNoMercyRecomp/src/main/native/native_rom_math.cpp -- Clean native C++ gu_ortho
void math_gu_ortho(s32 fixed_matrix, f32 left, f32 right, f32 bottom, f32 top, f32 near, f32 far, f32 scale);
// func_800359D0: exe/WWFNoMercyRecomp/src/main/native/native_rom_math.cpp -- Clean native C++ gu_perspective_f
void math_gu_perspective_f(s32 float_matrix, P<s16> perspective_normal, f32 fovy, f32 aspect, f32 near, f32 far, f32 scale);
// func_80035B80: exe/WWFNoMercyRecomp/src/main/native/native_rom_math.cpp -- Clean native C++ gu_perspective
void math_gu_perspective(s32 fixed_matrix, P<s16> perspective_normal, f32 fovy, f32 aspect, f32 near, f32 far, f32 scale);
// func_80035D50: exe/WWFNoMercyRecomp/src/main/native/native_rom_math.cpp -- Clean native C++ gu_position_f
void math_gu_position_f(P<void> float_matrix, f32 roll, f32 pitch, f32 heading, f32 scale, f32 x, f32 y, f32 z);
// func_80035F28: exe/WWFNoMercyRecomp/src/main/native/native_rom_math.cpp -- Clean native C++ gu_position
void math_gu_position(s32 fixed_matrix, f32 roll, f32 pitch, f32 heading, f32 scale, f32 x, f32 y, f32 z);
// func_80036110: exe/WWFNoMercyRecomp/src/main/native/native_rom_math.cpp -- Clean native C++ next_random_number
s32 math_next_random(void);
// func_80036140: exe/WWFNoMercyRecomp/src/main/native/native_rom_math.cpp -- Clean native C++ gu_rotate_rpy_f
void math_gu_rotate_rpy_f(s32 float_matrix, f32 roll, f32 pitch, f32 heading);
// func_800362C8: exe/WWFNoMercyRecomp/src/main/native/native_rom_math.cpp -- Clean native C++ gu_rotate_rpy
void math_gu_rotate_rpy(s32 fixed_matrix, f32 roll, f32 pitch, f32 heading);
// func_80036460: exe/WWFNoMercyRecomp/src/main/native/native_rom_math.cpp -- Clean native C++ sine
f32 math_sinf(f32 angle);
// func_80036600: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_combat_fx.cpp -- Clean native C++ compare_bytes
s32 gcf_compare_bytes(s32 a, s32 b, s32 length);
// func_80036710: exe/WWFNoMercyRecomp/src/main/native/native_rom_mem_str.cpp -- Clean native C++ copy_memory (bcopy)
s32 mem_copy_memory(s32 source, s32 destination, s32 length);
// func_80036A30: exe/WWFNoMercyRecomp/src/main/native/native_rom_mem_str.cpp -- Clean native C++ zero_bytes (bzero)
void mem_zero_bytes(s32 address, s32 length);
// func_80036AD0: exe/WWFNoMercyRecomp/src/main/native/native_rom_engine_utils.cpp -- Clean native C++ format_string
s32 eng_format_string(s32 buffer, s32 format, s32 first_argument, s32 second_argument);
// func_80036B28: exe/WWFNoMercyRecomp/src/main/native/native_rom_misc_helpers.cpp -- Clean native C++ sprintf_output
s32 misc_sprintf_output(s32 destination, s32 source, s32 count);
// func_80037340: exe/WWFNoMercyRecomp/src/main/native/native_rom_misc_helpers.cpp -- Clean native C++ si_create_access_queue
void misc_si_create_access_queue(void);
// func_80037394: exe/WWFNoMercyRecomp/src/main/native/native_rom_core_helpers.cpp -- Clean native C++ si_get_access
void core_si_get_access(void);
// func_80037400: exe/WWFNoMercyRecomp/src/main/native/native_rom_short_helpers.cpp -- Clean native C++ si_release_access
void sh_si_release_access(void);
// func_80037430: exe/WWFNoMercyRecomp/src/main/native/native_rom_tournament_fx_save.cpp -- Clean native C++ cont_address_crc
s32 tfs_cont_address_crc(s32 address);
// func_8003749C: exe/WWFNoMercyRecomp/src/main/native/native_rom_pfs_menus_combat.cpp -- Clean native C++ cont_data_crc
s32 pmc_cont_data_crc(P<u8> data);
// func_80037800: exe/WWFNoMercyRecomp/src/main/native/native_rom_cards_hud_sound.cpp -- Clean native C++ dequeue_thread
void chs_dequeue_thread(P<s32> queue, s32 thread);
// func_80037840: exe/WWFNoMercyRecomp/src/main/native/native_rom_misc_helpers.cpp -- Clean native C++ yield_thread
void misc_yield_thread(void);
// func_80037920: exe/WWFNoMercyRecomp/src/main/native/native_rom_audio_gfx_menus.cpp -- Clean native C++ set_timer
s32 agm_set_timer(P<void> timer, s32 countdown_high, s32 countdown_low, s32 interval_high, s32 interval_low, s32 queue, s32 message);
// func_80037A50: exe/WWFNoMercyRecomp/src/main/native/native_rom_engine_utils.cpp -- Clean native C++ timer_services_init
void eng_timer_services_init(void);
// func_80037AA4: exe/WWFNoMercyRecomp/src/main/native/native_rom_story_scheduler_draw.cpp -- Clean native C++ timer_interrupt
void ssd_timer_interrupt(void);
// func_80037BE0: exe/WWFNoMercyRecomp/src/main/native/native_rom_misc_helpers.cpp -- Clean native C++ set_timer_intr
void misc_set_timer_intr(s32 arg0, u32 arg1);
// func_80037C60: exe/WWFNoMercyRecomp/src/main/native/native_rom_audio_gfx_menus.cpp -- Clean native C++ insert_timer
u32 agm_insert_timer(P<M2C_UNK> timer);
// func_800384B0: exe/WWFNoMercyRecomp/src/main/native/native_rom_menus_ai_fx_pfs.cpp -- Clean native C++ vi_swap_context
void maf_vi_swap_context(void);
// func_80038820: exe/WWFNoMercyRecomp/src/main/native/native_rom_math.cpp -- Clean native C++ make_identity_matrix
void math_mtx_identity(P<void> matrix);
// func_80038900: exe/WWFNoMercyRecomp/src/main/native/native_rom_math.cpp -- Clean native C++ gu_mtx_cat_f
void math_mtx_cat_f(P<void> a, s32 b, P<void> result);
// func_80038A00: exe/WWFNoMercyRecomp/src/main/native/native_rom_math.cpp -- Clean native C++ make_scale_matrix
void math_mtx_scale(P<void> matrix, s32 x, s32 y, s32 z);
// func_80038A60: exe/WWFNoMercyRecomp/src/main/native/native_rom_math.cpp -- Clean native C++ gu_normalize
void math_gu_normalize(P<f32> x, P<f32> y, P<f32> z);
// func_80038AC0: exe/WWFNoMercyRecomp/src/main/native/native_rom_math.cpp -- Clean native C++ make_translation_matrix
void math_mtx_translate(P<void> matrix, s32 x, s32 y, s32 z);
// func_80038B20: exe/WWFNoMercyRecomp/src/main/native/native_rom_math.cpp -- Clean native C++ transform_point
void math_mtx_transform_point(P<void> matrix, f32 x, f32 y, f32 z, P<f32> out_x, P<f32> out_y, P<f32> out_z);
// func_80038BD0: exe/WWFNoMercyRecomp/src/main/native/native_rom_combat_ai_audio.cpp -- Clean native C++ gb_pak_init
s32 caa_gb_pak_init(s32 queue, P<void> pfs, s32 channel);
// func_80038DD0: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_ai_menus.cpp -- Clean native C++ gb_pak_get_status
s32 gam_gb_pak_get_status(P<void> pfs, P<u8> status_out);
// func_80038EF0: exe/WWFNoMercyRecomp/src/main/native/native_rom_hud_flash_story.cpp -- Clean native C++ gb_pak_power
s32 hfs_gb_pak_power(P<void> pfs, s32 on);
// func_80039010: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_combat_fx.cpp -- Clean native C++ gb_pak_read_write
s32 gcf_gb_pak_read_write(P<void> pfs, s32 flag, s32 address, s32 buffer, u16 size);
// func_800391F0: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_combat_fx.cpp -- Clean native C++ gb_pak_read_id
s32 gcf_gb_pak_read_id(s32 pfs, s32 id, s32 status_out);
// func_80039430: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_combat_editor.cpp -- Clean native C++ gb_pak_check_connector
s32 gce_gb_pak_check_connector(s32 pfs, s32 status);
// func_80039C20: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_wrestler_menus.cpp -- Clean native C++ pfs_allocate_file
s32 gwm_pfs_allocate_file(s32 pfs, u32 company, s32 game_code, s32 game_name, s32 ext_name, s32 length, s32 file_no);
// func_80039F2C: exe/WWFNoMercyRecomp/src/main/native/native_rom_audio_gfx_menus.cpp -- Clean native C++ pfs_declare_pages
s32 agm_pfs_declare_pages(P<void> pfs, s32 inode, s32 page_count, P<s32> first_page, u8 bank, P<s32> declared, P<s32> last_page);
// func_8003A050: exe/WWFNoMercyRecomp/src/main/native/native_rom_ai_menus_audio.cpp -- Clean native C++ pfs_delete_file
s32 ama_pfs_delete_file(s32 pfs, s32 company, s32 game_code, s32 note_name, s32 extension);
// func_8003A1FC: exe/WWFNoMercyRecomp/src/main/native/native_rom_engine_utils.cpp -- Clean native C++ pfs_release_pages
s32 eng_pfs_release_pages(P<void> pfs, s32 inode, s32 start_page, s32 bank, P<u16> last_page);
// func_8003A6B0: exe/WWFNoMercyRecomp/src/main/native/native_rom_gfx_editor_ai.cpp -- Clean native C++ pfs_file_state
s32 gea_pfs_file_state(P<void> pfs, u32 file_no, P<void> state);
// func_8003A850: exe/WWFNoMercyRecomp/src/main/native/native_rom_menus_ai_fx_pfs.cpp -- Clean native C++ pfs_find_file
s32 maf_pfs_find_file(P<void> pfs, s32 company_code, s32 game_code, P<u8> game_name, P<u8> ext_name, P<s32> file_no);
// func_8003AA10: exe/WWFNoMercyRecomp/src/main/native/native_rom_ai_menus_audio.cpp -- Clean native C++ pfs_is_plug
s32 ama_pfs_is_plug(s32 queue, P<s8> pattern);
// func_8003AB8C: exe/WWFNoMercyRecomp/src/main/native/native_rom_pfs_menus_combat.cpp -- Clean native C++ pfs_request_data
void pmc_pfs_request_data(s32 command);
// func_8003AC30: exe/WWFNoMercyRecomp/src/main/native/native_rom_pfs_menus_combat.cpp -- Clean native C++ pfs_get_init_data
void pmc_pfs_get_init_data(P<s8> pattern, P<s16> data);
// func_8003ACF0: exe/WWFNoMercyRecomp/src/main/native/native_rom_story_scheduler_draw.cpp -- Clean native C++ pfs_free_blocks
s32 ssd_pfs_free_blocks(P<void> pfs, P<s32> bytes_free);
// func_8003AE00: exe/WWFNoMercyRecomp/src/main/native/native_rom_search_loops_save.cpp -- Clean native C++ pfs_num_files
s32 sls_pfs_num_files(P<void> pfs, P<s32> max_files, P<s32> files_used);
// func_8003AF00: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_combat_fx.cpp -- Clean native C++ pfs_init_pak
s32 gcf_pfs_init_pak(s32 queue, P<void> pfs, s32 channel);
// func_8003B0F8: exe/WWFNoMercyRecomp/src/main/native/native_rom_hud_flash_story.cpp -- Clean native C++ pfs_check_ram_area
s32 hfs_pfs_check_ram_area(s32 pfs);
// func_8003B1D0: exe/WWFNoMercyRecomp/src/main/native/native_rom_gfx_text_audio.cpp -- Clean native C++ pfs_repair_id
s32 gta_pfs_repair_id(P<s32> pfs);
// func_8003B320: exe/WWFNoMercyRecomp/src/main/native/native_rom_bones_rules_combat.cpp -- Clean native C++ pfs_request_one_channel
void brc_pfs_request_one_channel(s32 channel, s32 command);
// func_8003B3B4: exe/WWFNoMercyRecomp/src/main/native/native_rom_tournament_fx_save.cpp -- Clean native C++ read_cont_status_reply
void tfs_read_cont_status_reply(s32 channel, P<void> cont_status);
// func_8003B440: exe/WWFNoMercyRecomp/src/main/native/native_rom_quads_combat_save.cpp -- Clean native C++ pfs_select_bank
s32 qcs_pfs_select_bank(P<void> pfs, s32 bank);
// func_8003B4B0: exe/WWFNoMercyRecomp/src/main/native/native_rom_engine_utils.cpp -- Clean native C++ sum_bytes
s32 eng_sum_bytes(P<u8> bytes, s32 count);
// func_8003B4E4: exe/WWFNoMercyRecomp/src/main/native/native_rom_mem_str.cpp -- Clean native C++ pfs_id_checksum
s32 mem_pfs_id_checksum(P<u16> id_block, P<u16> checksum, P<u16> inverted);
// func_8003B528: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_wrestler_menus.cpp -- Clean native C++ pfs_repair_pack_id
s32 gwm_pfs_repair_pack_id(P<void> pfs, P<void> arg1, P<u16> new_id);
// func_8003B814: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_ai_menus.cpp -- Clean native C++ pfs_check_pack_id
s32 gam_pfs_check_pack_id(P<void> pfs, s32 id);
// func_8003B978: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_ai_menus.cpp -- Clean native C++ pfs_get_id
s32 gam_pfs_get_id(P<void> pfs);
// func_8003BB44: exe/WWFNoMercyRecomp/src/main/native/native_rom_search_loops_save.cpp -- Clean native C++ pfs_check_id
s32 sls_pfs_check_id(P<void> pfs);
// func_8003BBFC: exe/WWFNoMercyRecomp/src/main/native/native_rom_menus_ai_fx_pfs.cpp -- Clean native C++ pfs_rw_inode
s32 maf_pfs_rw_inode(P<void> pfs, s32 inode, s32 flag, u32 bank);
// func_8003BF40: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_combat_fx.cpp -- Clean native C++ cont_ram_read
s32 gcf_cont_ram_read(s32 queue, s32 channel, s32 address, s32 buffer);
// func_8003C130: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_combat_fx.cpp -- Clean native C++ cont_ram_write
s32 gcf_cont_ram_write(s32 queue, s32 channel, s32 address, s32 buffer, s32 force);
// func_8003C3A0: exe/WWFNoMercyRecomp/src/main/native/native_rom_short_helpers.cpp -- Clean native C++ after_pre_nmi
void sh_after_pre_nmi(void);
// func_8003C3C0: exe/WWFNoMercyRecomp/src/main/native/native_rom_quads_combat_save.cpp -- Clean native C++ pi_copy_bus_timings
void qcs_pi_copy_bus_timings(void);
// func_8003C750: exe/WWFNoMercyRecomp/src/main/native/native_rom_leaf_utils.cpp -- Clean native C++ empty_8003C750
void util_empty_8003C750(void);
// func_8003CEE4: exe/WWFNoMercyRecomp/src/main/native/native_rom_engine_utils.cpp -- Clean native C++ enqueue_thread
void eng_enqueue_thread(P<M2C_UNK> queue, P<M2C_UNK> thread);
// func_8003CF2C: exe/WWFNoMercyRecomp/src/main/native/native_rom_misc_helpers.cpp -- Clean native C++ pop_thread
s32 misc_pop_thread(P<s32> queue);
// func_8003CF3C: exe/WWFNoMercyRecomp/src/main/native/native_rom_leaf_utils.cpp -- Clean native C++ empty_8003CF3C
void util_empty_8003CF3C(void);
// func_8003D0D0: exe/WWFNoMercyRecomp/src/main/native/native_rom_misc_helpers.cpp -- Clean native C++ set_global_int_mask
void misc_set_global_int_mask(s32 mask);
// func_8003D110: exe/WWFNoMercyRecomp/src/main/native/native_rom_misc_helpers.cpp -- Clean native C++ reset_global_int_mask
void misc_reset_global_int_mask(s32 mask);
// func_8003D160: exe/WWFNoMercyRecomp/src/main/native/native_rom_quads_combat_save.cpp -- Clean native C++ pi_raw_start_dma
s32 qcs_pi_raw_start_dma(s32 direction, s32 cart_address, s32 dram, s32 size);
// func_8003D230: exe/WWFNoMercyRecomp/src/main/native/native_rom_misc_helpers.cpp -- Clean native C++ pi_get_command_queue
s32 misc_pi_get_command_queue(void);
// func_8003D250: exe/WWFNoMercyRecomp/src/main/native/native_rom_story_scheduler_draw.cpp -- Clean native C++ epi_raw_read_io
s32 ssd_epi_raw_read_io(P<void> handle, s32 address, P<s32> data);
// func_8003D3C0: exe/WWFNoMercyRecomp/src/main/native/native_rom_story_scheduler_draw.cpp -- Clean native C++ epi_raw_write_io
s32 ssd_epi_raw_write_io(P<void> handle, s32 address, s32 data);
// func_8003D530: exe/WWFNoMercyRecomp/src/main/native/native_rom_core_helpers.cpp -- Clean native C++ epi_write_io
s32 core_epi_write_io(s32 handle, s32 address, s32 data);
// func_8003D590: exe/WWFNoMercyRecomp/src/main/native/native_rom_core_helpers.cpp -- Clean native C++ epi_read_io
s32 core_epi_read_io(s32 handle, s32 address, s32 data);
// func_8003D5F0: exe/WWFNoMercyRecomp/src/main/native/native_rom_core_helpers.cpp -- Clean native C++ epi_link_handle
s32 core_epi_link_handle(P<M2C_UNK> handle);
// func_8003D640: exe/WWFNoMercyRecomp/src/main/native/native_rom_misc_helpers.cpp -- Clean native C++ times_64_or_128
s32 misc_times_64_or_128(s32 count);
// func_8003D760: exe/WWFNoMercyRecomp/src/main/native/native_rom_audio.cpp -- Clean native C++ sound_chip_queue_full
s32 aud_sound_chip_queue_full(void);
// func_8003D780: exe/WWFNoMercyRecomp/src/main/native/native_rom_gfx_text_audio.cpp -- Clean native C++ find_character
P<u8> gta_find_character(P<u8> text, s32 character);
// func_8003D7C0: exe/WWFNoMercyRecomp/src/main/native/native_rom_mem_str.cpp -- Clean native C++ string_length
s32 str_length(P<s8> text);
// func_8003D7E4: exe/WWFNoMercyRecomp/src/main/native/native_rom_mem_str.cpp -- Clean native C++ copy_bytes (memcpy)
P<u8> mem_copy_bytes(P<u8> destination, P<u8> source, s32 count);
// func_8003D810: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_large_b.cpp -- Clean native C++ printf_engine
s32 glb_printf_engine(recomp_context* ctx, s32 output, s32 state, s32 format, s32 arguments);
// func_8003DD90: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_combat_editor.cpp -- Clean native C++ printf_put_field
void gce_printf_put_field(P<void> field, s32 args, s32 code, s32 buffer);
// func_8003E2D0: exe/WWFNoMercyRecomp/src/main/native/native_rom_leaf_utils.cpp -- Clean native C++ signal_processor_busy
s32 util_signal_processor_busy(void);
// func_8003E2F0: exe/WWFNoMercyRecomp/src/main/native/native_rom_leaf_utils.cpp -- Clean native C++ signal_processor_status
s32 util_signal_processor_status(void);
// func_8003E300: exe/WWFNoMercyRecomp/src/main/native/native_rom_leaf_utils.cpp -- Clean native C++ set_signal_processor_status
void util_set_signal_processor_status(s32 status);
// func_8003E310: exe/WWFNoMercyRecomp/src/main/native/native_rom_short_helpers.cpp -- Clean native C++ set_signal_processor_start
s32 sh_set_signal_processor_start(s32 address);
// func_8003E340: exe/WWFNoMercyRecomp/src/main/native/native_rom_gfx_text_audio.cpp -- Clean native C++ sp_raw_start_dma
s32 gta_sp_raw_start_dma(s32 direction, s32 rsp_address, s32 ram_address, s32 length);
// func_8003E3D0: exe/WWFNoMercyRecomp/src/main/native/native_rom_core_helpers.cpp -- Clean native C++ si_raw_read_io
s32 core_si_raw_read_io(s32 address, P<s32> data);
// func_8003E420: exe/WWFNoMercyRecomp/src/main/native/native_rom_core_helpers.cpp -- Clean native C++ si_raw_write_io
s32 core_si_raw_write_io(s32 address, s32 value);
// func_8003E600: exe/WWFNoMercyRecomp/src/main/native/native_rom_bones_rules_combat.cpp -- Clean native C++ vi_init
void brc_vi_init(void);
// func_8003E710: exe/WWFNoMercyRecomp/src/main/native/native_rom_leaf_utils.cpp -- Clean native C++ vi_get_next_context
s32 util_vi_get_next_context(void);
// func_8003E720: exe/WWFNoMercyRecomp/src/main/native/native_rom_pfs_menus_combat.cpp -- Clean native C++ gb_pak_set_bank
s32 pmc_gb_pak_set_bank(P<void> pfs, s32 bank);
// func_8003E7E0: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_combat_editor.cpp -- Clean native C++ pfs_checker
s32 gce_pfs_checker(s32 pfs);
// func_8003EC40: exe/WWFNoMercyRecomp/src/main/native/native_rom_ai_menus_audio.cpp -- Clean native C++ pfs_corrupted_init
s32 ama_pfs_corrupted_init(P<void> pfs, P<void> cache);
// func_8003ED98: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_loops_combat.cpp -- Clean native C++ pfs_corrupted
s32 glc_pfs_corrupted(P<void> pfs, s32 page, P<void> cache);
// func_8003F150: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_wrestler_menus.cpp -- Clean native C++ format_double_for_printf
void gwm_format_double_for_printf(P<void> args, s32 conversion);
// func_8003F59C: exe/WWFNoMercyRecomp/src/main/native/native_rom_cards_hud_sound.cpp -- Clean native C++ split_double_exponent
s32 chs_split_double_exponent(P<s16> exponent, P<void> value);
// func_8003F634: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_wrestler_menus.cpp -- Clean native C++ printf_gen_ld
void gwm_printf_gen_ld(P<void> field, s32 code, P<u8> digits, s32 count, s32 exponent);
// func_8003FC00: exe/WWFNoMercyRecomp/src/main/native/native_rom_gfx_text_audio.cpp -- Clean native C++ long_divide
void gta_long_divide(s32 result, s32 numerator, s32 denominator);
// func_8003FC84: exe/WWFNoMercyRecomp/src/main/native/native_rom_story_scheduler_draw.cpp -- Clean native C++ long_long_divide
s32 ssd_long_long_divide(P<void> result, s32 arg2, s32 arg3, s32 arg4, s32 arg5);
// func_8003FDC4: exe/WWFNoMercyRecomp/src/main/native/native_rom_leaf_utils.cpp -- Clean native C++ multiply_64_top_half
s32 util_multiply_64_top_half(s32 arg0, s32 arg1, s32 arg2, s32 arg3);
// func_8003FDF8: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_loops_combat.cpp -- Clean native C++ udiv64_shift_subtract
void glc_udiv64_shift_subtract(u32 arg0, u32 arg1, u32 arg2, u32 arg3);
// func_80040190: exe/WWFNoMercyRecomp/src/main/native/native_rom_pfs_menus_combat.cpp -- Clean native C++ float_to_s64
u32 pmc_float_to_s64(recomp_context* ctx, f32 arg0);
// func_80040280: exe/WWFNoMercyRecomp/src/main/native/native_rom_bones_rules_combat.cpp -- Clean native C++ s64_to_float
f32 brc_s64_to_float(u32 high, u32 low, s32 arg2);
// func_800D9960: exe/WWFNoMercyRecomp/src/main/native/native_rom_wrestler_anim.cpp -- Clean native C++ run_match_overlay
void wrs_run_match_overlay(void);
// func_800D9960_ovl_a: exe/WWFNoMercyRecomp/src/main/native/native_rom_overlays_a.cpp -- Clean native C++ front_end_overlay_entry
void ovl_front_end_overlay_entry(void);
// func_800D997C: exe/WWFNoMercyRecomp/src/main/native/native_rom_wrestler_anim.cpp -- Clean native C++ run_front_end
void wrs_run_front_end(void);
// func_800D9990: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_combat_editor.cpp -- Clean native C++ run_match
void gce_run_match(void);
// func_800D9A10: exe/WWFNoMercyRecomp/src/main/native/native_rom_core_helpers.cpp -- Clean native C++ set_flag_bit
void core_set_flag_bit(u32 bit);
// func_800D9A5C: exe/WWFNoMercyRecomp/src/main/native/native_rom_core_helpers.cpp -- Clean native C++ flag_bit_set
s32 core_flag_bit_set(u32 bit);
// func_800D9AB0_ovl_a: exe/WWFNoMercyRecomp/src/main/native/native_rom_overlays_a.cpp -- Clean native C++ item_unlock_state
s32 ovl_item_unlock_state(s32 category, s32 item, s32 second);
// func_800D9CC0: exe/WWFNoMercyRecomp/src/main/native/native_rom_menus_pages.cpp -- Clean native C++ load_item_list_file
void menu_load_item_list_file(s32 file);
// func_800D9D34: exe/WWFNoMercyRecomp/src/main/native/native_rom_mem_str.cpp -- Clean native C++ clear_flag_bit
void util_clear_flag_bit(u32 flag);
// func_800D9D84: exe/WWFNoMercyRecomp/src/main/native/native_rom_mem_str.cpp -- Clean native C++ clear_flag_bits
void util_clear_flag_bits(void);
// func_800D9DA8: exe/WWFNoMercyRecomp/src/main/native/native_rom_core_helpers.cpp -- Clean native C++ set_all_flag_bits
void core_set_all_flag_bits(void);
// func_800D9DD0: exe/WWFNoMercyRecomp/src/main/native/native_rom_misc_helpers.cpp -- Clean native C++ short_delay
void misc_short_delay(void);
// func_800D9DE8: exe/WWFNoMercyRecomp/src/main/native/native_rom_menus_ai_fx_pfs.cpp -- Clean native C++ list_unlocked_items
s32 maf_list_unlocked_items(s32 category, s32 filter, P<s16> out);
// func_800DA078: exe/WWFNoMercyRecomp/src/main/native/native_rom_short_helpers.cpp -- Clean native C++ front_end_load_settings
void sh_front_end_load_settings(void);
// func_800DA094: exe/WWFNoMercyRecomp/src/main/native/native_rom_short_helpers.cpp -- Clean native C++ front_end_store_settings
void sh_front_end_store_settings(void);
// func_800DA0B0: exe/WWFNoMercyRecomp/src/main/native/native_rom_lookup_dispatch.cpp -- Clean native C++ start_front_end
void lkd_start_front_end(void);
// func_800DA26C: exe/WWFNoMercyRecomp/src/main/native/native_rom_lookup_dispatch.cpp -- Clean native C++ close_front_end
void lkd_close_front_end(void);
// func_800DA2EC: exe/WWFNoMercyRecomp/src/main/native/native_rom_tournament_fx_save.cpp -- Clean native C++ set_up_front_end_models
void tfs_set_up_front_end_models(void);
// func_800DA2F0: exe/WWFNoMercyRecomp/src/main/native/native_rom_short_helpers.cpp -- Clean native C++ request_area_change
void sh_request_area_change(s32 area);
// func_800DA310: exe/WWFNoMercyRecomp/src/main/native/native_rom_gfx_editor_ai.cpp -- Clean native C++ draw_pause_shade
s32 gea_draw_pause_shade(P<P<s32>> display_list, s32 opening);
// func_800DA388: exe/WWFNoMercyRecomp/src/main/native/native_rom_gfx_text_audio.cpp -- Clean native C++ free_models_after_front_end
void gta_free_models_after_front_end(void);
// func_800DA3F4: exe/WWFNoMercyRecomp/src/main/native/native_rom_quads_combat_save.cpp -- Clean native C++ average_model_depth
s32 qcs_average_model_depth(void);
// func_800DA4DC: exe/WWFNoMercyRecomp/src/main/native/native_rom_bones_rules_combat.cpp -- Clean native C++ wait_graphics_count_frames
s32 brc_wait_graphics_count_frames(void);
// func_800DA568: exe/WWFNoMercyRecomp/src/main/native/native_rom_audio_gfx_menus.cpp -- Clean native C++ draw_front_end_frame
void agm_draw_front_end_frame(void);
// func_800DA630: exe/WWFNoMercyRecomp/src/main/native/native_rom_misc_helpers.cpp -- Clean native C++ draw_pause_picture
void misc_draw_pause_picture(s32 display_list, s32 picture, s32 palette);
// func_800DA6B4: exe/WWFNoMercyRecomp/src/main/native/native_rom_menus_widgets.cpp -- Clean native C++ draw_pause_cursor
void mn_draw_pause_cursor(s32 display_list, s32 beside);
// func_800DA6D8: exe/WWFNoMercyRecomp/src/main/native/native_rom_audio.cpp -- Clean native C++ set_sound_volume_clamped
void aud_set_volume_clamped(s32 handle, s32 volume);
// func_800DA710: exe/WWFNoMercyRecomp/src/main/native/native_rom_cards_hud_sound.cpp -- Clean native C++ set_menu_ambience_volume
s32 chs_set_menu_ambience_volume(s32 volume);
// func_800DA720: exe/WWFNoMercyRecomp/src/main/native/native_rom_menus_ai_fx_pfs.cpp -- Clean native C++ draw_pause_menu
s32 maf_draw_pause_menu(P<P<s32>> display_list, s32 draw);
// func_800DA7A4: exe/WWFNoMercyRecomp/src/main/native/native_rom_controllers.cpp -- Clean native C++ merge_front_end_controllers
void ctrl_merge_front_end(s32 which);
// func_800DA90C: exe/WWFNoMercyRecomp/src/main/native/native_rom_controllers.cpp -- Clean native C++ read_front_end_controllers
void ctrl_read_front_end(void);
// func_800DAAE4: exe/WWFNoMercyRecomp/src/main/native/native_rom_menus_ai_fx_pfs.cpp -- Clean native C++ set_up_pause_menu
void maf_set_up_pause_menu(void);
// func_800DAAE8: exe/WWFNoMercyRecomp/src/main/native/native_rom_lookup_dispatch.cpp -- Clean native C++ run_front_end_frame
s32 lkd_run_front_end_frame(void);
// func_800DABC0: exe/WWFNoMercyRecomp/src/main/native/native_rom_misc_helpers.cpp -- Clean native C++ wave_table_offsets
void misc_wave_table_offsets(s32 phase, P<void> first, P<void> second);
// func_800DAC40: exe/WWFNoMercyRecomp/src/main/native/native_rom_core_helpers.cpp -- Clean native C++ add_table_wobble
void core_add_table_wobble(s32 phase, P<void> first, P<void> second);
// func_800DACD8: exe/WWFNoMercyRecomp/src/main/native/native_rom_hud_tiles_menus_ai.cpp -- Clean native C++ draw_image_in_tiles
void htm_draw_image_in_tiles(P<P<void>> display_list, s32 image, s32 format, s32 x, s32 y, s32 image_width, s32 image_height, s32 width, s32 height);
// func_800DAE9C: exe/WWFNoMercyRecomp/src/main/native/native_rom_arena_widgets_anim.cpp -- Clean native C++ free_pause_menu
void awa_free_pause_menu(void);
// func_800DAF18: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_combat_fx.cpp -- Clean native C++ run_pause_menu
s32 gcf_run_pause_menu(s32 player);
// func_800DB0D0: exe/WWFNoMercyRecomp/src/main/native/native_rom_ai_menus_audio.cpp -- Clean native C++ set_quad_screen_and_texture
void ama_set_quad_screen_and_texture(P<P<s32>> display_list, s32 first, s32 left, s32 top, s32 right, s32 bottom, s32 s0, s32 t0, s32 s1, s32 t1);
// func_800DB2A4: exe/WWFNoMercyRecomp/src/main/native/native_rom_clean_final_goto.cpp -- Clean native C++ draw_image_in_tiles_rotated
void cfg_draw_image_in_tiles_rotated(P<P<void>> display_list, s32 image, s32 format_16bit, s32 centre_x, s32 centre_y, s32 image_width, s32 image_height, u32 width, u32 height, s32 arg9, s32 angle);
// func_800DB420: exe/WWFNoMercyRecomp/src/main/native/native_rom_bones_rules_combat.cpp -- Clean native C++ draw_small_picture
void brc_draw_small_picture(P<P<void>> display_list, P<void> picture, s32 palette, s32 x, s32 y);
// func_800DB560: exe/WWFNoMercyRecomp/src/main/native/native_rom_cards_hud_sound.cpp -- Clean native C++ draw_translucent_box
void chs_draw_translucent_box(P<P<s32>> display_list, s32 left, s32 top, s32 right, s32 bottom);
// func_800DB654: exe/WWFNoMercyRecomp/src/main/native/native_rom_menus_widgets.cpp -- Clean native C++ reset_lower_name_box
void mn_reset_lower_name_box(void);
// func_800DB698: exe/WWFNoMercyRecomp/src/main/native/native_rom_menus_widgets.cpp -- Clean native C++ free_lower_name_box_text
void mn_free_lower_name_box_text(void);
// func_800DB6C0: exe/WWFNoMercyRecomp/src/main/native/native_rom_ai_menus_audio.cpp -- Clean native C++ draw_lower_name_box
void ama_draw_lower_name_box(P<s32> display_list);
// func_800DB8AC: exe/WWFNoMercyRecomp/src/main/native/native_rom_arena_widgets_anim.cpp -- Clean native C++ set_name_box_superstar
void awa_set_name_box_superstar(s32 superstar, s32 costume);
// func_800DB954: exe/WWFNoMercyRecomp/src/main/native/native_rom_menus_widgets.cpp -- Clean native C++ reset_upper_name_box
void mn_reset_upper_name_box(void);
// func_800DB9A8: exe/WWFNoMercyRecomp/src/main/native/native_rom_menus_widgets.cpp -- Clean native C++ free_upper_name_box_text
void mn_free_upper_name_box_text(void);
// func_800DB9D0: exe/WWFNoMercyRecomp/src/main/native/native_rom_menus_pages.cpp -- Clean native C++ draw_upper_name_box
void menu_draw_upper_name_box(P<s32> display_list);
// func_800DBA28: exe/WWFNoMercyRecomp/src/main/native/native_rom_wrestler_helpers.cpp -- Clean native C++ copy_slot_short_name
void wh_copy_slot_short_name(s32 destination, s32 slot);
// func_800DBB80: exe/WWFNoMercyRecomp/src/main/native/native_rom_leaf_utils.cpp -- Clean native C++ empty_800DBB80
void util_empty_800DBB80(void);
// func_800DBB88: exe/WWFNoMercyRecomp/src/main/native/native_rom_pfs_menus_combat.cpp -- Clean native C++ set_up_name_boxes
void pmc_set_up_name_boxes(void);
// func_800DBD10: exe/WWFNoMercyRecomp/src/main/native/native_rom_menus_widgets.cpp -- Clean native C++ close_name_boxes
void mn_close_name_boxes(void);
// func_800DBD40: exe/WWFNoMercyRecomp/src/main/native/native_rom_pfs_menus_combat.cpp -- Clean native C++ draw_name_boxes
s32 pmc_draw_name_boxes(void);
// func_800DBE48: exe/WWFNoMercyRecomp/src/main/native/native_rom_hud_tiles_menus_ai.cpp -- Clean native C++ draw_picture_waving
void htm_draw_picture_waving(P<P<void>> list, s32 image, s32 arg2, s32 phase, s32 x, s32 y, s32 width, s32 height, s32 screen_width, s32 screen_height, s32 image_width, s32 arg11, s32 arg12, s32 frequency);
// func_800DBE60: exe/WWFNoMercyRecomp/src/main/native/native_rom_gfx_editor_ai.cpp -- Clean native C++ draw_name_box_text
void gea_draw_name_box_text(P<P<void>> display_list, P<void> box);
// func_800DC100: exe/WWFNoMercyRecomp/src/main/native/native_rom_gfx_text_audio.cpp -- Clean native C++ set_up_hidden_bone_at
void gta_set_up_hidden_bone_at(s32 bone, s32 value);
// func_800DC1B4: exe/WWFNoMercyRecomp/src/main/native/native_rom_cards_hud_sound.cpp -- Clean native C++ write_hud_quad_list_head
void chs_write_hud_quad_list_head(P<void> part);
// func_800DC260: exe/WWFNoMercyRecomp/src/main/native/native_rom_ai_menus_audio.cpp -- Clean native C++ build_hud_quad_part
void ama_build_hud_quad_part(s32 part, s32 mode);
// func_800DC3C0: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_ai_menus.cpp -- Clean native C++ draw_menu_picture_at
void gam_draw_menu_picture_at(P<P<void>> display_list, s32 text, s32 x, s32 y, s32 scale, s32 flags);
// func_800DC3F8: exe/WWFNoMercyRecomp/src/main/native/native_rom_cards_hud_sound.cpp -- Clean native C++ set_up_hud_screen_bone
void chs_set_up_hud_screen_bone(s32 bone);
// func_800DC52C: exe/WWFNoMercyRecomp/src/main/native/native_rom_arena_widgets_anim.cpp -- Clean native C++ palette_main_channel
s32 awa_palette_main_channel(P<void> part);
// func_800DC5A8: exe/WWFNoMercyRecomp/src/main/native/native_rom_story_scheduler_draw.cpp -- Clean native C++ brightest_palette_colour
void ssd_brightest_palette_colour(P<void> part, P<void> out);
// func_800DC6A4: exe/WWFNoMercyRecomp/src/main/native/native_rom_cards_hud_sound.cpp -- Clean native C++ set_hud_part_picture_tinted
void chs_set_hud_part_picture_tinted(s32 part, s32 picture, s32 palette, s32 channel);
// func_800DC6F0: exe/WWFNoMercyRecomp/src/main/native/native_rom_ai_menus_audio.cpp -- Clean native C++ draw_text_at
void ama_draw_text_at(P<P<void>> display_list, s32 text, s32 x, s32 y, s32 arg4, s32 style, s32 flags);
// func_800DC75C: exe/WWFNoMercyRecomp/src/main/native/native_rom_cards_hud_sound.cpp -- Clean native C++ set_hud_part_from_record
void chs_set_hud_part_from_record(s32 part, P<void> record);
// func_800DC818: exe/WWFNoMercyRecomp/src/main/native/native_rom_core_helpers.cpp -- Clean native C++ set_part_picture_pointers
void core_set_part_picture_pointers(P<void> part, P<void> pair);
// func_800DC85C: exe/WWFNoMercyRecomp/src/main/native/native_rom_menus_ai_fx_pfs.cpp -- Clean native C++ place_hud_quad_points
void maf_place_hud_quad_points(P<void> arg0, P<void> part, P<void> sprite);
// func_800DC8B8: exe/WWFNoMercyRecomp/src/main/native/native_rom_ai_menus_audio.cpp -- Clean native C++ draw_text_zoomed
void ama_draw_text_zoomed(P<P<void>> display_list, s32 text, s32 x, s32 y, s32 zoom, s32 style, s32 flags);
// func_800DCA68: exe/WWFNoMercyRecomp/src/main/native/native_rom_hud_flash_story.cpp -- Clean native C++ init_hud_sprites
void hfs_init_hud_sprites(void);
// func_800DCB14: exe/WWFNoMercyRecomp/src/main/native/native_rom_story_scheduler_draw.cpp -- Clean native C++ draw_text_centred_scaled
void ssd_draw_text_centred_scaled(P<P<void>> display_list, s32 text, s32 x, s32 y, s32 scale, s32 style, s32 max_w, s32 max_h);
// func_800DCBF0: exe/WWFNoMercyRecomp/src/main/native/native_rom_quads_combat_save.cpp -- Clean native C++ clear_hud_message_and_sprites
void qcs_clear_hud_message_and_sprites(void);
// func_800DCC74: exe/WWFNoMercyRecomp/src/main/native/native_rom_hud_ui.cpp -- Clean native C++ show_hud_message
void ui_show_hud_message(s32 message);
// func_800DCC9C: exe/WWFNoMercyRecomp/src/main/native/native_rom_hud_tiles_menus_ai.cpp -- Clean native C++ step_hud_message
void htm_step_hud_message(void);
// func_800DCF74: exe/WWFNoMercyRecomp/src/main/native/native_rom_pfs_menus_combat.cpp -- Clean native C++ draw_menu_text_stretched
void pmc_draw_menu_text_stretched(P<P<void>> display_list, s32 text, s32 x, s32 y, s32 level, s32 style, s32 flags);
// func_800DD094: exe/WWFNoMercyRecomp/src/main/native/native_rom_search_loops_save.cpp -- Clean native C++ draw_text_with_effect
void sls_draw_text_with_effect(P<s32> display_list, s32 text, s32 x, s32 y, s32 level, u16 style, s32 flags);
// func_800DD1EC: exe/WWFNoMercyRecomp/src/main/native/native_rom_bones_rules_combat.cpp -- Clean native C++ allocate_text_requests
void brc_allocate_text_requests(void);
// func_800DD298: exe/WWFNoMercyRecomp/src/main/native/native_rom_hud_ui.cpp -- Clean native C++ free_text_requests
void ui_free_text_requests(void);
// func_800DD2C8: exe/WWFNoMercyRecomp/src/main/native/native_rom_cards_hud_sound.cpp -- Clean native C++ text_fade_step
s32 chs_text_fade_step(s32 flags, u32 base);
// func_800DD328: exe/WWFNoMercyRecomp/src/main/native/native_rom_audio_gfx_menus.cpp -- Clean native C++ add_text_draw_request
s32 agm_add_text_draw_request(s32 item, u32 flags);
// func_800DD340: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_ai_menus.cpp -- Clean native C++ animate_hud_popup
s32 gam_animate_hud_popup(P<void> pair, f32 y, s32 step);
// func_800DD438: exe/WWFNoMercyRecomp/src/main/native/native_rom_hud_ui.cpp -- Clean native C++ drop_text_draw_request
void ui_drop_text_draw_request(P<void> request);
// func_800DD490: exe/WWFNoMercyRecomp/src/main/native/native_rom_search_loops_save.cpp -- Clean native C++ text_item_for_key
s32 sls_text_item_for_key(s32 text, s32 x, s32 y, s32 key);
// func_800DD520: exe/WWFNoMercyRecomp/src/main/native/native_rom_search_loops_save.cpp -- Clean native C++ text_item_for_text
s32 sls_text_item_for_text(s32 text, s32 x, s32 y, s32 arg3);
// func_800DD614: exe/WWFNoMercyRecomp/src/main/native/native_rom_misc_helpers.cpp -- Clean native C++ request_text
void misc_request_text(s32 text, s32 x, s32 y, s32 key, s32 flags);
// func_800DD634: exe/WWFNoMercyRecomp/src/main/native/native_rom_hud_ui.cpp -- Clean native C++ request_string
void ui_request_string(s32 text, s32 x, s32 y, s32 key, s32 flags);
// func_800DD668: exe/WWFNoMercyRecomp/src/main/native/native_rom_leaf_utils.cpp -- Clean native C++ always_zero_800DD668
s32 util_always_zero_800DD668(void);
// func_800DD670: exe/WWFNoMercyRecomp/src/main/native/native_rom_hud_ui.cpp -- Clean native C++ draw_text_id
s32 ui_draw_text_id(P<s32> display_list, s32 text_id, s32 style);
// func_800DD6C4: exe/WWFNoMercyRecomp/src/main/native/native_rom_hud_ui.cpp -- Clean native C++ text_id_picture
s32 ui_text_id_picture(s32 text_id, s32 style);
// func_800DD6F4: exe/WWFNoMercyRecomp/src/main/native/native_rom_hud_ui.cpp -- Clean native C++ text_bank_string
s32 ui_text_bank_string(s32 file, s32 index);
// func_800DD7E8: exe/WWFNoMercyRecomp/src/main/native/native_rom_hud_ui.cpp -- Clean native C++ copy_text_string
s32 ui_copy_text_string(s32 destination, s32 text_id);
// func_800DD81C: exe/WWFNoMercyRecomp/src/main/native/native_rom_arena_widgets_anim.cpp -- Clean native C++ format_minutes_seconds
void awa_format_minutes_seconds(s32 out, u32 total_seconds);
// func_800DD91C: exe/WWFNoMercyRecomp/src/main/native/native_rom_gfx_text_audio.cpp -- Clean native C++ minutes_seconds_text
s32 gta_minutes_seconds_text(s32 minutes, s32 seconds);
// func_800DD994: exe/WWFNoMercyRecomp/src/main/native/native_rom_pfs_menus_combat.cpp -- Clean native C++ format_date
void pmc_format_date(s32 out, s32 date, s32 pad);
// func_800DDA6C: exe/WWFNoMercyRecomp/src/main/native/native_rom_hud_ui.cpp -- Clean native C++ show_hud_count_message
void ui_show_hud_count_message(void);
// func_800DDAB4: exe/WWFNoMercyRecomp/src/main/native/native_rom_hud_ui.cpp -- Clean native C++ tick_hud_count_message
void ui_tick_hud_count_message(void);
// func_800DDAE4: exe/WWFNoMercyRecomp/src/main/native/native_rom_quads_combat_save.cpp -- Clean native C++ date_text
s32 qcs_date_text(s32 date, s32 pad);
// func_800DDB10: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_large_b.cpp -- Clean native C++ set_up_match_hud
void glb_set_up_match_hud(s32 area);
// func_800DDB74: exe/WWFNoMercyRecomp/src/main/native/native_rom_arena_widgets_anim.cpp -- Clean native C++ format_eighths_number
void awa_format_eighths_number(P<s8> destination, s32 value, s32 pad);
// func_800DDC50: exe/WWFNoMercyRecomp/src/main/native/native_rom_cards_hud_sound.cpp -- Clean native C++ make_eighths_text_texture
s32 chs_make_eighths_text_texture(s32 value, s32 pad);
// func_800DDE18: exe/WWFNoMercyRecomp/src/main/native/native_rom_cards_hud_sound.cpp -- Clean native C++ make_price_text_texture
s32 chs_make_price_text_texture(s32 value, s32 prefix);
// func_800DDEA4: exe/WWFNoMercyRecomp/src/main/native/native_rom_hud_flash_story.cpp -- Clean native C++ draw_screen_rectangle
void hfs_draw_screen_rectangle(P<P<s32>> display_list, s32 left, s32 top, s32 right, s32 bottom);
// func_800DDFA4: exe/WWFNoMercyRecomp/src/main/native/native_rom_hud_ui.cpp -- Clean native C++ fill_screen_with_colour
void ui_fill_screen_with_colour(P<P<void>> display_list, s32 red, s32 green, s32 blue, u8 alpha);
// func_800DE058: exe/WWFNoMercyRecomp/src/main/native/native_rom_tournament_fx_save.cpp -- Clean native C++ draw_letterbox_bars
void tfs_draw_letterbox_bars(P<P<void>> display_list, s32 level);
// func_800DE14C: exe/WWFNoMercyRecomp/src/main/native/native_rom_arena_widgets_anim.cpp -- Clean native C++ draw_screen_fade
void awa_draw_screen_fade(P<s32> display_list, s32 level);
// func_800DE1E0: exe/WWFNoMercyRecomp/src/main/native/native_rom_ai_menus_audio.cpp -- Clean native C++ draw_previous_frame_backdrop
void ama_draw_previous_frame_backdrop(P<P<void>> display_list, s32 blend);
// func_800DE424: exe/WWFNoMercyRecomp/src/main/native/native_rom_bones_rules_combat.cpp -- Clean native C++ flash_screen_colour
void brc_flash_screen_colour(P<s32> display_list, P<s16> colour);
// func_800DE4D4: exe/WWFNoMercyRecomp/src/main/native/native_rom_hud_tiles_menus_ai.cpp -- Clean native C++ draw_zooming_picture
void htm_draw_zooming_picture(P<P<s32>> display_list, s32 picture, s32 x, s32 y, s32 level);
// func_800DE58C: exe/WWFNoMercyRecomp/src/main/native/native_rom_search_loops_save.cpp -- Clean native C++ update_match_hud
void sls_update_match_hud(s32 skip);
// func_800DE6EC: exe/WWFNoMercyRecomp/src/main/native/native_rom_hud_tiles_menus_ai.cpp -- Clean native C++ free_match_hud
void htm_free_match_hud(void);
// func_800DE8F8: exe/WWFNoMercyRecomp/src/main/native/native_rom_hud_ui.cpp -- Clean native C++ set_quad_colour_from_table
void ui_set_quad_colour_from_table(s32 points, s32 colour);
// func_800DE954: exe/WWFNoMercyRecomp/src/main/native/native_rom_bones_rules_combat.cpp -- Clean native C++ palette_brightest_and_grey
s32 brc_palette_brightest_and_grey(P<u16> palette, s32 make_grey, f32 brightness);
// func_800DEA00: exe/WWFNoMercyRecomp/src/main/native/native_rom_tournament_fx_save.cpp -- Clean native C++ copy_player_hud_picture
void tfs_copy_player_hud_picture(s32 player);
// func_800DEA70: exe/WWFNoMercyRecomp/src/main/native/native_rom_lookup_dispatch.cpp -- Clean native C++ draw_front_end_extras
void lkd_draw_front_end_extras(void);
// func_800DEAAC: exe/WWFNoMercyRecomp/src/main/native/native_rom_story_scheduler_draw.cpp -- Clean native C++ init_front_end_layers
void ssd_init_front_end_layers(void);
// func_800DEAB0: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_combat_fx.cpp -- Clean native C++ place_player_hud_parts
void gcf_place_player_hud_parts(void);
// func_800DEC5C: exe/WWFNoMercyRecomp/src/main/native/native_rom_leaf_utils.cpp -- Clean native C++ empty_800DEC5C
void util_empty_800DEC5C(void);
// func_800DEC64: exe/WWFNoMercyRecomp/src/main/native/native_rom_lookup_dispatch.cpp -- Clean native C++ call_page_hook_8011E028
void lkd_call_page_hook_8011E028(s32 value);
// func_800DEC8C: exe/WWFNoMercyRecomp/src/main/native/native_rom_lookup_dispatch.cpp -- Clean native C++ call_page_hook_8011E404
void lkd_call_page_hook_8011E404(s32 value);
// func_800DECC0: exe/WWFNoMercyRecomp/src/main/native/native_rom_menus_ai_fx_pfs.cpp -- Clean native C++ fit_path_spline
void maf_fit_path_spline(P<void> points, s32 count, s32 scratch);
// func_800DEF28: exe/WWFNoMercyRecomp/src/main/native/native_rom_bones_rules_combat.cpp -- Clean native C++ path_spline_value
f32 brc_path_spline_value(s32 at_time, s32 points, s32 count, s32 scratch);
// func_800DF040: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_loops_combat.cpp -- Clean native C++ integer_atan2
s32 glc_integer_atan2(s32 across, s32 along);
// func_800DF1F0: exe/WWFNoMercyRecomp/src/main/native/native_rom_tournament_fx_save.cpp -- Clean native C++ init_sprite_cache
void tfs_init_sprite_cache(void);
// func_800DF28C: exe/WWFNoMercyRecomp/src/main/native/native_rom_hud_ui.cpp -- Clean native C++ find_sprite_cache_entry
s32 ui_find_sprite_cache_entry(s32 file);
// func_800DF344: exe/WWFNoMercyRecomp/src/main/native/native_rom_arena_widgets_anim.cpp -- Clean native C++ cached_text_picture
s32 awa_cached_text_picture(s32 text, s32 style);
// func_800DF3BC: exe/WWFNoMercyRecomp/src/main/native/native_rom_tournament_fx_save.cpp -- Clean native C++ menu_text_picture
s32 tfs_menu_text_picture(s32 text, s32 style);
// func_800DF42C: exe/WWFNoMercyRecomp/src/main/native/native_rom_wrestler_anim.cpp -- Clean native C++ vs_backdrop_tile_slot
s32 wrs_vs_backdrop_tile_slot(s32 file, s32 slot);
// func_800DF4D0: exe/WWFNoMercyRecomp/src/main/native/native_rom_hud_ui.cpp -- Clean native C++ menu_string_picture
s32 ui_menu_string_picture(s32 text, s32 style);
// func_800DF4F0: exe/WWFNoMercyRecomp/src/main/native/native_rom_quads_combat_save.cpp -- Clean native C++ keep_text_texture_in_cache
s32 qcs_keep_text_texture_in_cache(s32 texture);
// func_800DF570: exe/WWFNoMercyRecomp/src/main/native/native_rom_hud_ui.cpp -- Clean native C++ free_sprite_entry
void ui_free_sprite_entry(P<void> entry);
// func_800DF5DC: exe/WWFNoMercyRecomp/src/main/native/native_rom_hud_ui.cpp -- Clean native C++ release_sprite_file
void ui_release_sprite_file(s32 file);
// func_800DF608: exe/WWFNoMercyRecomp/src/main/native/native_rom_hud_ui.cpp -- Clean native C++ free_sprite_cache
void ui_free_sprite_cache(s32 free_buffers);
// func_800DF694: exe/WWFNoMercyRecomp/src/main/native/native_rom_tournament_fx_save.cpp -- Clean native C++ age_sprite_cache
void tfs_age_sprite_cache(void);
// func_800DF744: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_combat_fx.cpp -- Clean native C++ load_wanted_pictures
void gcf_load_wanted_pictures(void);
// func_800DF938: exe/WWFNoMercyRecomp/src/main/native/native_rom_menus_widgets.cpp -- Clean native C++ table_entry
P<void> mn_table_entry(P<void> table, u32 index);
// func_800DF994: exe/WWFNoMercyRecomp/src/main/native/native_rom_hud_tiles_menus_ai.cpp -- Clean native C++ load_ci_texture_block
void htm_load_ci_texture_block(P<P<s32>> display_list, s32 is_8bit, s32 width, s32 height, s32 pixels, s32 palette);
// func_800DFD84: exe/WWFNoMercyRecomp/src/main/native/native_rom_hud_tiles_menus_ai.cpp -- Clean native C++ load_ci_texture_block_wrapped
void htm_load_ci_texture_block_wrapped(P<P<s32>> display_list, s32 is_8bit, s32 width, s32 height, s32 pixels, s32 palette, s32 wrap_s, s32 wrap_t, s32 mask_s, s32 mask_t);
// func_800DFDCC: exe/WWFNoMercyRecomp/src/main/native/native_rom_gfx_text_audio.cpp -- Clean native C++ show_player_hud_panels
void gta_show_player_hud_panels(void);
// func_800DFE38: exe/WWFNoMercyRecomp/src/main/native/native_rom_cards_hud_sound.cpp -- Clean native C++ hide_player_huds
void chs_hide_player_huds(void);
// func_800E0158: exe/WWFNoMercyRecomp/src/main/native/native_rom_weapons_rules.cpp -- Clean native C++ hide_pin_count
void wr_hide_pin_count(void);
// func_800E01A4: exe/WWFNoMercyRecomp/src/main/native/native_rom_hud_flash_story.cpp -- Clean native C++ show_pin_count
void hfs_show_pin_count(s32 count);
// func_800E0230: exe/WWFNoMercyRecomp/src/main/native/native_rom_gfx_editor_ai.cpp -- Clean native C++ set_ci_texture_as_16bit
void gea_set_ci_texture_as_16bit(P<P<s32>> display_list, s32 is_8bit, s32 width, s32 pixels, s32 palette);
// func_800E0304: exe/WWFNoMercyRecomp/src/main/native/native_rom_hud_tiles_menus_ai.cpp -- Clean native C++ update_hud_popups_and_counts
void htm_update_hud_popups_and_counts(void);
// func_800E0454: exe/WWFNoMercyRecomp/src/main/native/native_rom_gfx_editor_ai.cpp -- Clean native C++ set_ci_texture_for_tiles
void gea_set_ci_texture_for_tiles(P<P<s32>> display_list, s32 is_8bit, s32 image_width, s32 tile_width, s32 pixels, s32 palette);
// func_800E0660: exe/WWFNoMercyRecomp/src/main/native/native_rom_misc_helpers.cpp -- Clean native C++ picture_palette_and_pixels
s32 misc_picture_palette_and_pixels(s32 picture, P<s32> pixels, P<s32> palette);
// func_800E0680: exe/WWFNoMercyRecomp/src/main/native/native_rom_menus_pages.cpp -- Clean native C++ menu_text_picture_data
s32 menu_text_picture_data(s32 text, P<s32> second_part, P<s32> data);
// func_800E06D8: exe/WWFNoMercyRecomp/src/main/native/native_rom_gfx_text_audio.cpp -- Clean native C++ load_menu_picture_block
s32 gta_load_menu_picture_block(P<s32> display_list, s32 text);
// func_800E0760: exe/WWFNoMercyRecomp/src/main/native/native_rom_wrestler_anim.cpp -- Clean native C++ streamed_picture_slot
s32 wrs_streamed_picture_slot(s32 file, s32 slot);
// func_800E07EC: exe/WWFNoMercyRecomp/src/main/native/native_rom_weapons_rules.cpp -- Clean native C++ clear_rumble_countdown
void wr_clear_rumble_countdown(void);
// func_800E07FC: exe/WWFNoMercyRecomp/src/main/native/native_rom_weapons_rules.cpp -- Clean native C++ show_rumble_countdown
void wr_show_rumble_countdown(s32 number);
// func_800E0804: exe/WWFNoMercyRecomp/src/main/native/native_rom_gfx_text_audio.cpp -- Clean native C++ load_streamed_picture
s32 gta_load_streamed_picture(P<s32> display_list, s32 file, s32 slot);
// func_800E0890: exe/WWFNoMercyRecomp/src/main/native/native_rom_cards_hud_sound.cpp -- Clean native C++ load_menu_picture_texture
s32 chs_load_menu_picture_texture(P<s32> display_list, s32 text, s32 wrap_s, s32 wrap_t, s32 mask_s, s32 mask_t);
// func_800E08C4: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_loops_combat.cpp -- Clean native C++ slide_rumble_countdown_panel
void glc_slide_rumble_countdown_panel(void);
// func_800E0958: exe/WWFNoMercyRecomp/src/main/native/native_rom_gfx_text_audio.cpp -- Clean native C++ set_menu_picture_texture
s32 gta_set_menu_picture_texture(P<s32> display_list, s32 text);
// func_800E09D8: exe/WWFNoMercyRecomp/src/main/native/native_rom_menus_pages.cpp -- Clean native C++ set_menu_picture_record_texture
P<void> menu_set_picture_record_texture(P<s32> display_list, s32 picture);
// func_800E0A0C: exe/WWFNoMercyRecomp/src/main/native/native_rom_hud_tiles_menus_ai.cpp -- Clean native C++ show_player_hud_counts
void htm_show_player_hud_counts(P<s16> counts);
// func_800E0A4C: exe/WWFNoMercyRecomp/src/main/native/native_rom_cards_hud_sound.cpp -- Clean native C++ set_menu_picture_for_tiles
s32 chs_set_menu_picture_for_tiles(P<s32> display_list, s32 tile_width, s32 text, s32 byte_offset);
// func_800E0AF0: exe/WWFNoMercyRecomp/src/main/native/native_rom_bones_rules_combat.cpp -- Clean native C++ load_menu_picture_rows
s32 brc_load_menu_picture_rows(P<s32> display_list, s32 first_row, s32 row_count, s32 text);
// func_800E0BC4: exe/WWFNoMercyRecomp/src/main/native/native_rom_tournament_fx_save.cpp -- Clean native C++ set_menu_text_texture_from_row
s32 tfs_set_menu_text_texture_from_row(P<s32> display_list, s32 row, s32 text);
// func_800E0C84: exe/WWFNoMercyRecomp/src/main/native/native_rom_ai_menus_audio.cpp -- Clean native C++ load_menu_text_palette
s32 ama_load_menu_text_palette(P<P<void>> display_list, s32 text);
// func_800E0DAC: exe/WWFNoMercyRecomp/src/main/native/native_rom_menus_widgets.cpp -- Clean native C++ add_display_list_call_f5540
void mn_add_display_list_call_f5540(P<P<s32>> display_list);
// func_800E0DD4: exe/WWFNoMercyRecomp/src/main/native/native_rom_short_helpers.cpp -- Clean native C++ stub_800E0DD4
s32 sh_stub_800E0DD4(P<s32> arg0);
// func_800E0DEC: exe/WWFNoMercyRecomp/src/main/native/native_rom_short_helpers.cpp -- Clean native C++ stub_800E0DEC
s32 sh_stub_800E0DEC(P<s32> arg0);
// func_800E0E04: exe/WWFNoMercyRecomp/src/main/native/native_rom_combat_ai_audio.cpp -- Clean native C++ draw_styled_text
s32 caa_draw_styled_text(P<P<s32>> display_list, s32 text, s32 style);
// func_800E0F14: exe/WWFNoMercyRecomp/src/main/native/native_rom_arena_widgets_anim.cpp -- Clean native C++ hide_count_out_number
void awa_hide_count_out_number(void);
// func_800E0FB4: exe/WWFNoMercyRecomp/src/main/native/native_rom_menus_ai_fx_pfs.cpp -- Clean native C++ show_count_out_number
void maf_show_count_out_number(s32 number);
// func_800E1024: exe/WWFNoMercyRecomp/src/main/native/native_rom_combat_ai_audio.cpp -- Clean native C++ load_menu_text_texture
s32 caa_load_menu_text_texture(P<P<s32>> display_list, s32 text, s32 style);
// func_800E1230: exe/WWFNoMercyRecomp/src/main/native/native_rom_cards_hud_sound.cpp -- Clean native C++ menu_text_picture_with_palette
s32 chs_menu_text_picture_with_palette(P<s32> display_list, s32 text, s32 style);
// func_800E129C: exe/WWFNoMercyRecomp/src/main/native/native_rom_audio_gfx_menus.cpp -- Clean native C++ load_text_texture_rows
s32 agm_load_text_texture_rows(P<P<void>> display_list, s32 text, s32 first, s32 count);
// func_800E1448: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_combat_fx.cpp -- Clean native C++ load_texture_tile
void gcf_load_texture_tile(P<P<s32>> display_list, s32 image, s32 format, s32 image_width, s32 left, s32 top, s32 right, s32 bottom);
// func_800E144C: exe/WWFNoMercyRecomp/src/main/native/native_rom_leaf_utils.cpp -- Clean native C++ empty_800E144C
void util_empty_800E144C(void);
// func_800E1454: exe/WWFNoMercyRecomp/src/main/native/native_rom_hud_ui.cpp -- Clean native C++ set_hud_count
void ui_set_hud_count(s32 kind, s32 value);
// func_800E14A8: exe/WWFNoMercyRecomp/src/main/native/native_crowd.cpp -- the WWE '13 crowd: the rope break as a reaction; the original first, unchanged
void crowd_rope_break(void);
// func_800E14C8: exe/WWFNoMercyRecomp/src/main/native/native_crowd.cpp -- the WWE '13 crowd: the near fall (the kick-out's HUD message) as a reaction; the original first, unchanged
void crowd_near_fall(void);
// func_800E14E8: exe/WWFNoMercyRecomp/src/main/native/native_rom_leaf_utils.cpp -- Clean native C++ empty_800E14E8
void util_empty_800E14E8(void);
// func_800E1510: exe/WWFNoMercyRecomp/src/main/native/native_rom_leaf_utils.cpp -- Clean native C++ empty_800E1510
void util_empty_800E1510(void);
// func_800E1520: exe/WWFNoMercyRecomp/src/main/native/native_rom_short_helpers.cpp -- Clean native C++ show_prize_grab_message
void sh_show_prize_grab_message(void);
// func_800E1540: exe/WWFNoMercyRecomp/src/main/native/native_rom_engine_utils.cpp -- Clean native C++ set_picture_pixel_4bit
void eng_set_picture_pixel_4bit(P<void> picture, u32 x, u32 y, s32 colour);
// func_800E15E0: exe/WWFNoMercyRecomp/src/main/native/native_rom_misc_helpers.cpp -- Clean native C++ bitmap_bit
s32 misc_bitmap_bit(s32 bitmap, s32 x, s32 y);
// func_800E161C: exe/WWFNoMercyRecomp/src/main/native/native_rom_gfx_text_audio.cpp -- Clean native C++ font_glyph_index
s32 gta_font_glyph_index(s32 character);
// func_800E1658: exe/WWFNoMercyRecomp/src/main/native/native_rom_pfs_menus_combat.cpp -- Clean native C++ draw_glyph
s32 pmc_draw_glyph(s32 picture, s32 x, s32 character);
// func_800E175C: exe/WWFNoMercyRecomp/src/main/native/native_rom_pfs_menus_combat.cpp -- Clean native C++ glyph_width
s32 pmc_glyph_width(s32 character);
// func_800E1768: exe/WWFNoMercyRecomp/src/main/native/native_rom_cards_hud_sound.cpp -- Clean native C++ count_sprite_cache_entries
s32 chs_count_sprite_cache_entries(s32 which);
// func_800E17C0: exe/WWFNoMercyRecomp/src/main/native/native_rom_core_helpers.cpp -- Clean native C++ count_path_points
s32 core_count_path_points(P<void> path);
// func_800E17EC: exe/WWFNoMercyRecomp/src/main/native/native_rom_bones_rules_combat.cpp -- Clean native C++ path_value_at
s32 brc_path_value_at(P<void> path, s32 count, s32 at_time, P<f32> out, s32 channel);
// func_800E1830: exe/WWFNoMercyRecomp/src/main/native/native_rom_hud_flash_story.cpp -- Clean native C++ draw_name_into_plate
void hfs_draw_name_into_plate(s32 slot);
// func_800E18E4: exe/WWFNoMercyRecomp/src/main/native/native_rom_camera.cpp -- Clean native C++ set_menu_camera_paths
void cam_set_menu_paths(P<P<s32>> moves);
// func_800E1930: exe/WWFNoMercyRecomp/src/main/native/native_rom_menus_widgets.cpp -- Clean native C++ set_up_entrant_name_plate
void mn_set_up_entrant_name_plate(s32 slot);
// func_800E1980: exe/WWFNoMercyRecomp/src/main/native/native_rom_clean_final_goto.cpp -- Clean native C++ set_up_match_area
void cfg_set_up_match_area(s32 area);
// func_800E19BC: exe/WWFNoMercyRecomp/src/main/native/native_rom_camera.cpp -- Clean native C++ set_front_end_cameras
void cam_set_front_end_cameras(s32 cameras);
// func_800E1A54: exe/WWFNoMercyRecomp/src/main/native/native_rom_camera.cpp -- Clean native C++ step_menu_camera
void cam_step_menu(s32 hold);
// func_800E1C2C: exe/WWFNoMercyRecomp/src/main/native/native_rom_camera.cpp -- Clean native C++ select_menu_camera_move
s32 cam_select_menu_move(s32 arg0);
// func_800E1D7C: exe/WWFNoMercyRecomp/src/main/native/native_rom_camera.cpp -- Clean native C++ reset_camera_shot_memory
void cam_reset_shot_memory(void);
// func_800E1DA8: exe/WWFNoMercyRecomp/src/main/native/native_rom_camera.cpp -- Clean native C++ move_menu_camera
s32 cam_move_menu(s32 from_page, s32 to_page);
// func_800E1FE0: exe/WWFNoMercyRecomp/src/main/native/native_rom_camera.cpp -- Clean native C++ start_menu_camera_move
void cam_start_menu_move(s32 from_page, s32 to_page);
// func_800E201C: exe/WWFNoMercyRecomp/src/main/native/native_rom_camera.cpp -- Clean native C++ get_menu_camera_values
void cam_get_menu_values(P<f32> x, P<f32> y, P<f32> z, P<f32> angle_x, P<f32> angle_y, P<f32> angle_z);
// func_800E2070: exe/WWFNoMercyRecomp/src/main/native/native_rom_camera.cpp -- Clean native C++ get_menu_camera_place
void cam_get_menu_place(P<f32> x, P<f32> y, P<f32> z, P<f32> u, P<f32> v, P<f32> w);
// func_800E20C4: exe/WWFNoMercyRecomp/src/main/native/native_rom_camera.cpp -- Clean native C++ position_at_menu_camera_target
void cam_position_at_menu_target(s32 float_matrix);
// func_800E2110: exe/WWFNoMercyRecomp/src/main/native/native_rom_weapons_rules.cpp -- Clean native C++ free_match_scene
void wr_free_match_scene(void);
// func_800E2120: exe/WWFNoMercyRecomp/src/main/native/native_rom_camera.cpp -- Clean native C++ set_menu_camera
void cam_set_menu(f32 arg0, f32 arg1, s32 arg2, s32 arg3, f32 arg4, f32 arg5);
// func_800E215C: exe/WWFNoMercyRecomp/src/main/native/native_rom_camera.cpp -- Clean native C++ set_menu_camera_focus
void cam_set_menu_focus(f32 x, f32 y, s32 z, s32 reset);
// func_800E2188: exe/WWFNoMercyRecomp/src/main/native/native_rom_audio_gfx_menus.cpp -- Clean native C++ keep_turn_toward_point
void agm_keep_turn_toward_point(P<void> turn, P<void> point, P<void> from);
// func_800E21B8: exe/WWFNoMercyRecomp/src/main/native/native_rom_gfx_text_audio.cpp -- Clean native C++ place_on_floor_turned
void gta_place_on_floor_turned(s32 bone, P<void> place);
// func_800E2230: exe/WWFNoMercyRecomp/src/main/native/native_rom_wrestler_helpers.cpp -- Clean native C++ wrestler_place_mirrored
void wh_wrestler_place_mirrored(P<void> out, s32 index);
// func_800E2284: exe/WWFNoMercyRecomp/src/main/native/native_rom_camera.cpp -- Clean native C++ set_frame_camera
void cam_set_frame(P<void> eye_and_target);
// func_800E2338: exe/WWFNoMercyRecomp/src/main/native/native_rom_audio.cpp -- Clean native C++ rumble_entrant_song
s32 aud_rumble_entrant_song(void);
// func_800E2388: exe/WWFNoMercyRecomp/src/main/native/native_entrances.cpp -- Full Entrances: WWE '13-style multi-cut ramp camera director with ring-exclusion and floor guards (sub-step 4 only)
void entrances_apply_camera(s32 camera);
// func_800E2784: exe/WWFNoMercyRecomp/src/main/native/native_rom_camera.cpp -- Clean native C++ set_light_vector
void cam_set_light_vector(s32 vector, s32 x, s32 y, s32 z);
// func_800E27A0: exe/WWFNoMercyRecomp/src/main/native/native_rom_weapons_rules.cpp -- Clean native C++ pack_rules
void wr_pack_rules(s32 packed, s32 rows, s32 kind);
// func_800E27C0: exe/WWFNoMercyRecomp/src/main/native/native_rom_gfx_text_audio.cpp -- Clean native C++ ease_toward
void gta_ease_toward(P<f32> target, P<f32> value);
// func_800E2838: exe/WWFNoMercyRecomp/src/main/native/native_rom_quads_combat_save.cpp -- Clean native C++ unpack_rules
void qcs_unpack_rules(s32 packed, P<s8> rows);
// func_800E285C: exe/WWFNoMercyRecomp/src/main/native/native_rom_pfs_menus_combat.cpp -- Clean native C++ wrap_float_fragment
void pmc_wrap_float_fragment(void);
// func_800E28C0: exe/WWFNoMercyRecomp/src/main/native/native_rom_clean_final_goto.cpp -- Clean native C++ match_camera_keep_all_in_view
void cfg_match_camera_keep_all_in_view(void);
// func_800E28C8: exe/WWFNoMercyRecomp/src/main/native/native_rom_tournament_fx_save.cpp -- Clean native C++ unpack_saved_superstar
void tfs_unpack_saved_superstar(s32 saved, s32 record);
// func_800E2A7C: exe/WWFNoMercyRecomp/src/main/native/native_rom_wrestler_helpers.cpp -- Clean native C++ copy_moveset
void wh_copy_moveset(s32 source, s32 destination);
// func_800E2B0C: exe/WWFNoMercyRecomp/src/main/native/native_rom_mem_str.cpp -- Clean native C++ copy_default_button_layout
void util_copy_default_button_layout(P<u8> destination);
// func_800E2BC0: exe/WWFNoMercyRecomp/src/main/native/native_rom_weapons_rules.cpp -- Clean native C++ apply_rules_preset
void wr_apply_rules_preset(s32 preset);
// func_800E2BE0: exe/WWFNoMercyRecomp/src/main/native/native_rom_controllers.cpp -- Clean native C++ reset_button_layout
void ctrl_reset_button_layout(s32 player);
// func_800E2C0C: exe/WWFNoMercyRecomp/src/main/native/native_rom_misc_helpers.cpp -- Clean native C++ load_all_settings_from_save
s32 misc_load_all_settings_from_save(void);
// func_800E2C44: exe/WWFNoMercyRecomp/src/main/native/native_rom_misc_helpers.cpp -- Clean native C++ store_flag_bits_in_save
void misc_store_flag_bits_in_save(void);
// func_800E2C7C: exe/WWFNoMercyRecomp/src/main/native/native_rom_short_helpers.cpp -- Clean native C++ load_flag_bits_from_save
void sh_load_flag_bits_from_save(void);
// func_800E2CAC: exe/WWFNoMercyRecomp/src/main/native/native_rom_ai_menus_audio.cpp -- Clean native C++ store_options_in_save
void ama_store_options_in_save(void);
// func_800E2E88: exe/WWFNoMercyRecomp/src/main/native/native_rom_pfs_menus_combat.cpp -- Clean native C++ load_options_from_save
void pmc_load_options_from_save(void);
// func_800E30B8: exe/WWFNoMercyRecomp/src/main/native/native_rom_menus_widgets.cpp -- Clean native C++ store_roster_pages_and_save
void mn_store_roster_pages_and_save(void);
// func_800E30D8: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_combat_editor.cpp -- Clean native C++ frame_camera_on_men
void gce_frame_camera_on_men(void);
// func_800E347C: exe/WWFNoMercyRecomp/src/main/native/native_rom_tournament_fx_save.cpp -- Clean native C++ rebuild_roster_from_save
void tfs_rebuild_roster_from_save(void);
// func_800E3534: exe/WWFNoMercyRecomp/src/main/native/native_rom_weapons_rules.cpp -- Clean native C++ load_rules_from_save
void wr_load_rules_from_save(s32 slot);
// func_800E3568: exe/WWFNoMercyRecomp/src/main/native/native_rom_weapons_rules.cpp -- Clean native C++ store_rules_in_save
void wr_store_rules_in_save(s32 slot);
// func_800E35A8: exe/WWFNoMercyRecomp/src/main/native/native_rom_weapons_rules.cpp -- Clean native C++ title_reign_entry
P<void> wr_title_reign_entry(P<void> title, s32 entry);
// func_800E35E4: exe/WWFNoMercyRecomp/src/main/native/native_rom_quads_combat_save.cpp -- Clean native C++ title_use_in_save
s32 qcs_title_use_in_save(s32 id);
// func_800E3664: exe/WWFNoMercyRecomp/src/main/native/native_rom_gfx_editor_ai.cpp -- Clean native C++ load_titles_from_save
void gea_load_titles_from_save(void);
// func_800E37D4: exe/WWFNoMercyRecomp/src/main/native/native_rom_story_scheduler_draw.cpp -- Clean native C++ write_titles_to_save
void ssd_write_titles_to_save(void);
// func_800E38A4: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_large_b.cpp -- Clean native C++ two_man_ring_camera
void glb_two_man_ring_camera(u32 mode, P<u16> pair);
// func_800E3934: exe/WWFNoMercyRecomp/src/main/native/native_rom_save_story.cpp -- Clean native C++ saved_story_record
s32 save_saved_story_record(void);
// func_800E3944: exe/WWFNoMercyRecomp/src/main/native/native_rom_save_story.cpp -- Clean native C++ write_save_now
void save_write_now(void);
// func_800E3960: exe/WWFNoMercyRecomp/src/main/native/native_rom_save_story.cpp -- Clean native C++ load_saved_progress
u32 save_load_saved_progress(void);
// func_800E39C0: exe/WWFNoMercyRecomp/src/main/native/native_rom_save_story.cpp -- Clean native C++ load_story_rules_from_save
void save_load_story_rules(void);
// func_800E39EC: exe/WWFNoMercyRecomp/src/main/native/native_rom_hud_flash_story.cpp -- Clean native C++ load_story_picks
void hfs_load_story_picks(P<u8> saved);
// func_800E3AD8: exe/WWFNoMercyRecomp/src/main/native/native_rom_audio_gfx_menus.cpp -- Clean native C++ store_story_picks
void agm_store_story_picks(P<s8> saved);
// func_800E3BC4: exe/WWFNoMercyRecomp/src/main/native/native_rom_story_scheduler_draw.cpp -- Clean native C++ unpack_story_records
void ssd_unpack_story_records(s32 packed);
// func_800E3CE0: exe/WWFNoMercyRecomp/src/main/native/native_rom_pfs_menus_combat.cpp -- Clean native C++ pack_story_records
void pmc_pack_story_records(s32 packed);
// func_800E3DD0: exe/WWFNoMercyRecomp/src/main/native/native_rom_save_story.cpp -- Clean native C++ load_story_in_progress
void save_load_story_in_progress(void);
// func_800E3E64: exe/WWFNoMercyRecomp/src/main/native/native_rom_arena_widgets_anim.cpp -- Clean native C++ write_story_and_save
void awa_write_story_and_save(void);
// func_800E3F28: exe/WWFNoMercyRecomp/src/main/native/native_rom_save_story.cpp -- Clean native C++ clear_saved_progress
void save_clear_saved_progress(void);
// func_800E3F64: exe/WWFNoMercyRecomp/src/main/native/native_rom_ai_menus_audio.cpp -- Clean native C++ unpack_preset
void ama_unpack_preset(s32 packed, P<void> preset);
// func_800E40B8: exe/WWFNoMercyRecomp/src/main/native/native_rom_story_scheduler_draw.cpp -- Clean native C++ pack_preset
void ssd_pack_preset(s32 packed, P<void> preset);
// func_800E4218: exe/WWFNoMercyRecomp/src/main/native/native_rom_pfs_menus_combat.cpp -- Clean native C++ write_presets_to_save
void pmc_write_presets_to_save(s32 names);
// func_800E430C: exe/WWFNoMercyRecomp/src/main/native/native_rom_tournament_fx_save.cpp -- Clean native C++ load_presets_from_save
void tfs_load_presets_from_save(s32 names);
// func_800E43DC: exe/WWFNoMercyRecomp/src/main/native/native_rom_misc_helpers.cpp -- Clean native C++ store_remembered_choice
void misc_store_remembered_choice(s32 slot);
// func_800E4420: exe/WWFNoMercyRecomp/src/main/native/native_rom_short_helpers.cpp -- Clean native C++ load_remembered_choices
void sh_load_remembered_choices(void);
// func_800E44C0: exe/WWFNoMercyRecomp/src/main/native/native_rom_core_helpers.cpp -- Clean native C++ free_superstar_side_tables
void core_free_superstar_side_tables(void);
// func_800E4504: exe/WWFNoMercyRecomp/src/main/native/native_rom_leaf_utils.cpp -- Clean native C++ empty_800E4504
void util_empty_800E4504(void);
// func_800E450C: exe/WWFNoMercyRecomp/src/main/native/native_rom_leaf_utils.cpp -- Clean native C++ empty_800E450C
void util_empty_800E450C(void);
// func_800E4514_ovl_a: exe/WWFNoMercyRecomp/src/main/native/native_rom_overlays_a.cpp -- Clean native C++ empty_800E4514
void ovl_empty_800E4514(void);
// func_800E451C: exe/WWFNoMercyRecomp/src/main/native/native_rom_misc_helpers.cpp -- Clean native C++ load_money_from_save
void misc_load_money_from_save(void);
// func_800E4540: exe/WWFNoMercyRecomp/src/main/native/native_rom_gfx_text_audio.cpp -- Clean native C++ store_money_in_save
void gta_store_money_in_save(void);
// func_800E45A0: exe/WWFNoMercyRecomp/src/main/native/native_rom_hud_tiles_menus_ai.cpp -- Clean native C++ fill_save_with_defaults
void htm_fill_save_with_defaults(void);
// func_800E49B0: exe/WWFNoMercyRecomp/src/main/native/native_rom_core_helpers.cpp -- Clean native C++ create_new_save
void core_create_new_save(void);
// func_800E49FC: exe/WWFNoMercyRecomp/src/main/native/native_rom_quads_combat_save.cpp -- Clean native C++ open_save_image
void qcs_open_save_image(void);
// func_800E4AC0: exe/WWFNoMercyRecomp/src/main/native/native_rom_save_story.cpp -- Clean native C++ close_save_image
void save_close_image(void);
// func_800E4AF0: exe/WWFNoMercyRecomp/src/main/native/native_rom_mem_str.cpp -- Clean native C++ save_checksum
s32 mem_save_checksum(P<u8> data, s32 length);
// func_800E4B30: exe/WWFNoMercyRecomp/src/main/native/native_rom_mem_str.cpp -- Clean native C++ store_save_checksum
void mem_store_save_checksum(P<void> destination, s32 data, s32 length);
// func_800E4B38: exe/WWFNoMercyRecomp/src/main/native/native_rom_leaf_utils.cpp -- Clean native C++ empty_800E4B38
void util_empty_800E4B38(void);
// func_800E4B48: exe/WWFNoMercyRecomp/src/main/native/native_rom_camera.cpp -- Clean native C++ set_camera_mode
void cam_set_mode(s32 mode);
// func_800E4B54: exe/WWFNoMercyRecomp/src/main/native/native_rom_camera.cpp -- Clean native C++ camera_mode
s32 cam_get_mode(void);
// func_800E4B60: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_combat_editor.cpp -- Clean native C++ special_camera_shot
void gce_special_camera_shot(s32 arg0, P<void> arg1);
// func_800E4B78: exe/WWFNoMercyRecomp/src/main/native/native_rom_leaf_utils.cpp -- Clean native C++ read_be32
s32 util_read_be32(P<void> bytes);
// func_800E4BA4: exe/WWFNoMercyRecomp/src/main/native/native_rom_save_story.cpp -- Clean native C++ take_save_lock
void save_take_lock(void);
// func_800E4BC8: exe/WWFNoMercyRecomp/src/main/native/native_rom_save_story.cpp -- Clean native C++ release_save_lock
void save_release_lock(void);
// func_800E4BEC: exe/WWFNoMercyRecomp/src/main/native/native_rom_leaf_utils.cpp -- Clean native C++ empty_800E4BEC
void util_empty_800E4BEC(void);
// func_800E4BF4: exe/WWFNoMercyRecomp/src/main/native/native_rom_cards_hud_sound.cpp -- Clean native C++ pak_text_to_text
P<void> chs_pak_text_to_text(P<u8> pak_text, P<void> out, s32 length);
// func_800E4C60: exe/WWFNoMercyRecomp/src/main/native/native_rom_leaf_utils.cpp -- Clean native C++ empty_800E4C60
void util_empty_800E4C60(void);
// func_800E4C68: exe/WWFNoMercyRecomp/src/main/native/native_rom_cards_hud_sound.cpp -- Clean native C++ read_pak_id_area
void chs_read_pak_id_area(void);
// func_800E4CE8: exe/WWFNoMercyRecomp/src/main/native/native_rom_hud_flash_story.cpp -- Clean native C++ spoil_pak_id_area
void hfs_spoil_pak_id_area(void);
// func_800E4DD8: exe/WWFNoMercyRecomp/src/main/native/native_rom_core_helpers.cpp -- Clean native C++ scramble_pak_id_area
void core_scramble_pak_id_area(void);
// func_800E4E1C: exe/WWFNoMercyRecomp/src/main/native/native_rom_controllers.cpp -- Clean native C++ select_controller_pak
s32 ctrl_select_controller_pak(s32 channel);
// func_800E4E6C: exe/WWFNoMercyRecomp/src/main/native/native_rom_pfs_menus_combat.cpp -- Clean native C++ find_game_note
s32 pmc_find_game_note(s32 channel);
// func_800E4F80: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_loops_combat.cpp -- Clean native C++ read_pak_notes
s32 glc_read_pak_notes(s32 channel);
// func_800E511C: exe/WWFNoMercyRecomp/src/main/native/native_rom_misc_helpers.cpp -- Clean native C++ free_pak_notes
void misc_free_pak_notes(void);
// func_800E514C: exe/WWFNoMercyRecomp/src/main/native/native_rom_short_helpers.cpp -- Clean native C++ pak_note_text
s32 sh_pak_note_text(s32 index);
// func_800E518C: exe/WWFNoMercyRecomp/src/main/native/native_rom_short_helpers.cpp -- Clean native C++ pak_note_size
s32 sh_pak_note_size(s32 index);
// func_800E51C8: exe/WWFNoMercyRecomp/src/main/native/native_rom_leaf_utils.cpp -- Clean native C++ pak_notes_used
s32 util_pak_notes_used(void);
// func_800E51D4: exe/WWFNoMercyRecomp/src/main/native/native_rom_leaf_utils.cpp -- Clean native C++ pak_notes_max
s32 util_pak_notes_max(void);
// func_800E51E0: exe/WWFNoMercyRecomp/src/main/native/native_rom_leaf_utils.cpp -- Clean native C++ pak_free_space
s32 util_pak_free_space(void);
// func_800E51EC: exe/WWFNoMercyRecomp/src/main/native/native_rom_core_helpers.cpp -- Clean native C++ delete_pak_note
s32 core_delete_pak_note(P<void> note);
// func_800E522C: exe/WWFNoMercyRecomp/src/main/native/native_rom_gfx_text_audio.cpp -- Clean native C++ delete_pak_note_at
s32 gta_delete_pak_note_at(s32 index);
// func_800E52A0: exe/WWFNoMercyRecomp/src/main/native/native_rom_save_story.cpp -- Clean native C++ repair_save_pak_id
s32 save_repair_pak_id(void);
// func_800E52EC: exe/WWFNoMercyRecomp/src/main/native/native_rom_controllers.cpp -- Clean native C++ check_rumble_pak
s32 ctrl_check_rumble_pak(s32 channel);
// func_800E5324: exe/WWFNoMercyRecomp/src/main/native/native_rom_controllers.cpp -- Clean native C++ init_controller_pak
s32 ctrl_init_controller_pak(s32 channel);
// func_800E5398: exe/WWFNoMercyRecomp/src/main/native/native_rom_save_story.cpp -- Clean native C++ close_save_image_800E5398
void save_close_image_2(void);
// func_800E53C8: exe/WWFNoMercyRecomp/src/main/native/native_rom_controllers.cpp -- Clean native C++ check_controller_pak
s32 ctrl_check_controller_pak(s32 channel);
// func_800E543C: exe/WWFNoMercyRecomp/src/main/native/native_rom_core_helpers.cpp -- Clean native C++ find_game_note_locked
s32 core_find_game_note_locked(s32 channel);
// func_800E547C: exe/WWFNoMercyRecomp/src/main/native/native_rom_save_story.cpp -- Clean native C++ write_save_to_pak
s32 save_write_to_pak(void);
// func_800E54D8: exe/WWFNoMercyRecomp/src/main/native/native_rom_core_helpers.cpp -- Clean native C++ allocate_game_note
s32 core_allocate_game_note(void);
// func_800E5534: exe/WWFNoMercyRecomp/src/main/native/native_rom_audio_gfx_menus.cpp -- Clean native C++ pack_default_created_superstars
void agm_pack_default_created_superstars(void);
// func_800E5660: exe/WWFNoMercyRecomp/src/main/native/native_rom_controllers.cpp -- Clean native C++ save_to_controller_pak
s32 ctrl_save_to_controller_pak(s32 unused);
// func_800E56DC: exe/WWFNoMercyRecomp/src/main/native/native_rom_save_story.cpp -- Clean native C++ read_save_from_pak
s32 save_read_from_pak(void);
// func_800E5744: exe/WWFNoMercyRecomp/src/main/native/native_rom_gfx_editor_ai.cpp -- Clean native C++ load_created_superstars_from_pak
s32 gea_load_created_superstars_from_pak(s32 channel);
// func_800E5750: exe/WWFNoMercyRecomp/src/main/native/native_rom_hud_ui.cpp -- Clean native C++ fade_in_overlay_quad
s32 ui_fade_in_overlay_quad(s32 red, s32 green, s32 blue, s32 step);
// func_800E57F8: exe/WWFNoMercyRecomp/src/main/native/native_rom_hud_ui.cpp -- Clean native C++ fade_out_overlay_quad
s32 ui_fade_out_overlay_quad(s32 red, s32 green, s32 blue, s32 step);
// func_800E5890: exe/WWFNoMercyRecomp/src/main/native/native_rom_clean_final_goto.cpp -- Clean native C++ run_wrestler_state_step
void cfg_run_wrestler_state_step(s32 slot);
// func_800E58E0: exe/WWFNoMercyRecomp/src/main/native/native_rom_gfx_editor_ai.cpp -- Clean native C++ save_created_superstars_to_pak
s32 gea_save_created_superstars_to_pak(s32 channel);
// func_800E5AF8: exe/WWFNoMercyRecomp/src/main/native/native_rom_save_story.cpp -- Clean native C++ gb_save_buffer
s32 save_gb_buffer(void);
// func_800E5B04: exe/WWFNoMercyRecomp/src/main/native/native_rom_hud_flash_story.cpp -- Clean native C++ read_gb_save
s32 hfs_read_gb_save(void);
// func_800E5BF4: exe/WWFNoMercyRecomp/src/main/native/native_rom_save_story.cpp -- Clean native C++ write_gb_save_flags
s32 save_write_gb_flags(void);
// func_800E5C30: exe/WWFNoMercyRecomp/src/main/native/native_rom_story_scheduler_draw.cpp -- Clean native C++ allocate_scene_actors
void ssd_allocate_scene_actors(void);
// func_800E5D50: exe/WWFNoMercyRecomp/src/main/native/native_rom_short_helpers.cpp -- Clean native C++ free_scene_actors
void sh_free_scene_actors(void);
// func_800E5D74: exe/WWFNoMercyRecomp/src/main/native/native_rom_search_loops_save.cpp -- Clean native C++ set_floor_height_at
void sls_set_floor_height_at(P<void> point, s32 flags);
// func_800E5DA0: exe/WWFNoMercyRecomp/src/main/native/native_rom_gfx_editor_ai.cpp -- Clean native C++ wrestler_state_0_inactive
void gea_wrestler_state_0_inactive(P<void> step);
// func_800E5EB8: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_combat_editor.cpp -- Clean native C++ wrestler_state_1_standing
void gce_wrestler_state_1_standing(P<void> step, s32 arg2, s32 arg3);
// func_800E5F3C: exe/WWFNoMercyRecomp/src/main/native/native_rom_leaf_utils.cpp -- Clean native C++ scene_actor_value_2f8
s32 util_scene_actor_value_2f8(s32 actor);
// func_800E5F64: exe/WWFNoMercyRecomp/src/main/native/native_entrance.cpp -- the point a scene shot looks at: our own copy, an actor's height on the arena's ground during a full-arena close shot
void scene_look_point(s32 who, P<void> out);
// func_800E6020: exe/WWFNoMercyRecomp/src/main/native/native_rom_wrestler_anim.cpp -- Clean native C++ copy_wrestler_ground_place
void wrs_copy_wrestler_ground_place(s32 slot, P<void> place, s32 mode);
// func_800E609C: exe/WWFNoMercyRecomp/src/main/native/native_rom_story_scheduler_draw.cpp -- Clean native C++ actor_animation_file
u32 ssd_actor_animation_file(P<void> record, s32 animation);
// func_800E61FC: exe/WWFNoMercyRecomp/src/main/native/native_rom_camera.cpp -- Clean native C++ set_actor_light
void cam_set_actor_light(s32 actor, s32 dir_x, s32 dir_y, s32 dir_z, s32 light, s32 ambient);
// func_800E6274: exe/WWFNoMercyRecomp/src/main/native/native_entrance.cpp -- a scene actor's frame: our own copy, his pose and shadow on the arena's ground during a full-arena close shot
void scene_actor_frame(s32 actor, s32 angle);
// func_800E638C: exe/WWFNoMercyRecomp/src/main/native/native_rom_pfs_menus_combat.cpp -- Clean native C++ wrestler_state_9_apron_r_or_l
void pmc_wrestler_state_9_apron_r_or_l(P<void> step);
// func_800E6424: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_combat_fx.cpp -- Clean native C++ wrestler_state_21_crash_into_wall
void gcf_wrestler_state_21_crash_into_wall(P<void> step_context);
// func_800E6540: exe/WWFNoMercyRecomp/src/main/native/native_rom_tournament_fx_save.cpp -- Clean native C++ actor_looks_changed
s32 tfs_actor_looks_changed(P<void> record, s32 with_part3);
// func_800E65E8: exe/WWFNoMercyRecomp/src/main/native/native_rom_quads_combat_save.cpp -- Clean native C++ copy_actor_looks
void qcs_copy_actor_looks(s32 record, s32 with_part3);
// func_800E6638: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_combat_fx.cpp -- Clean native C++ wrestler_state_23_staggered_into_ropes
void gcf_wrestler_state_23_staggered_into_ropes(P<void> step, s32 arg3);
// func_800E665C: exe/WWFNoMercyRecomp/src/main/native/native_rom_weapons_rules.cpp -- Clean native C++ set_title_holder
void wr_set_title_holder(s32 title, s32 champion, s32 costume, s32 partner, u8 partner_costume);
// func_800E66E4: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_loops_combat.cpp -- Clean native C++ fill_default_title_holders
void glc_fill_default_title_holders(s32 only_empty);
// func_800E67F0: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_large_d.cpp -- Clean native C++ wrestler_state_27_taunt
void gld_wrestler_state_27_taunt(P<void> step);
// func_800E6824: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_ai_menus.cpp -- Clean native C++ set_actor_belt
void gam_set_actor_belt(s32 actor);
// func_800E6AB8: exe/WWFNoMercyRecomp/src/main/native/native_rom_lookup_dispatch.cpp -- Clean native C++ step_actor_model_load
void lkd_step_actor_model_load(s32 actor);
// func_800E6DDC: exe/WWFNoMercyRecomp/src/main/native/native_rom_leaf_utils.cpp -- Clean native C++ actor_looks
s32 util_actor_looks(s32 actor);
// func_800E6E04: exe/WWFNoMercyRecomp/src/main/native/native_rom_leaf_utils.cpp -- Clean native C++ set_actor_size
void util_set_actor_size(s32 actor, s32 size);
// func_800E6E2C: exe/WWFNoMercyRecomp/src/main/native/native_rom_leaf_utils.cpp -- Clean native C++ actor_is_hidden
s32 util_actor_is_hidden(s32 actor);
// func_800E6E58: exe/WWFNoMercyRecomp/src/main/native/native_rom_core_helpers.cpp -- Clean native C++ actor_hidden_or_loading
s32 core_actor_hidden_or_loading(s32 actor);
// func_800E6EBC: exe/WWFNoMercyRecomp/src/main/native/native_rom_lookup_dispatch.cpp -- Clean native C++ update_front_end_actors
void lkd_update_front_end_actors(void);
// func_800E7180: exe/WWFNoMercyRecomp/src/main/native/native_rom_leaf_utils.cpp -- Clean native C++ always_zero_800E7180
s32 util_always_zero_800E7180(void);
// func_800E7188: exe/WWFNoMercyRecomp/src/main/native/native_rom_menus_pages.cpp -- Clean native C++ load_move_name_files
s32 menu_load_move_name_files(void);
// func_800E7238: exe/WWFNoMercyRecomp/src/main/native/native_rom_story_scheduler_draw.cpp -- Clean native C++ load_move_tables
void ssd_load_move_tables(void);
// func_800E7380: exe/WWFNoMercyRecomp/src/main/native/native_rom_combat_ai_audio.cpp -- Clean native C++ wrestler_state_28_taunt_with_man
void caa_wrestler_state_28_taunt_with_man(P<void> step);
// func_800E7404: exe/WWFNoMercyRecomp/src/main/native/native_rom_arena_widgets_anim.cpp -- Clean native C++ free_move_tables
void awa_free_move_tables(void);
// func_800E7498: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_combat_fx.cpp -- Clean native C++ wrestler_state_29_dodge_running_man
void gcf_wrestler_state_29_dodge_running_man(P<void> step);
// func_800E74B8_ovl_a: exe/WWFNoMercyRecomp/src/main/native/native_rom_overlays_b.cpp -- Clean native C++ slot_choice_position
s32 ovl_slot_choice_position(s32 arg0, s32 arg1);
// func_800E7558: exe/WWFNoMercyRecomp/src/main/native/native_rom_tournament_fx_save.cpp -- Clean native C++ slot_choice
u32 tfs_slot_choice(s32 slot, s32 index);
// func_800E75E0: exe/WWFNoMercyRecomp/src/main/native/native_rom_wrestler_helpers.cpp -- Clean native C++ slot_choice_move
u32 wh_slot_choice_move(s32 slot, s32 index);
// func_800E7610: exe/WWFNoMercyRecomp/src/main/native/native_rom_wrestler_helpers.cpp -- Clean native C++ choice_move_table_byte
u32 wh_choice_move_table_byte(s32 choice);
// func_800E7644: exe/WWFNoMercyRecomp/src/main/native/native_rom_wrestler_anim.cpp -- Clean native C++ moves_placeholder_text
s32 wrs_moves_placeholder_text(u32 index);
// func_800E7658: exe/WWFNoMercyRecomp/src/main/native/native_rom_combat_ai_audio.cpp -- Clean native C++ wrestler_state_30_after_dodge
void caa_wrestler_state_30_after_dodge(P<void> step);
// func_800E7698: exe/WWFNoMercyRecomp/src/main/native/native_rom_wrestler_helpers.cpp -- Clean native C++ slot_allowed_for_kind
s32 wh_slot_allowed_for_kind(s32 slot, s32 kind, s32 option);
// func_800E76D0_ovl_a: exe/WWFNoMercyRecomp/src/main/native/native_rom_overlays_a.cpp -- Clean native C++ build_slot_lists
void ovl_build_slot_lists(u32 arg0, s32 option);
// func_800E7778: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_combat_editor.cpp -- Clean native C++ wrestler_state_46_dazed_after_move
void gce_wrestler_state_46_dazed_after_move(P<void> step);
// func_800E77D8: exe/WWFNoMercyRecomp/src/main/native/native_rom_tournament_fx_save.cpp -- Clean native C++ pack_or_unpack_moveset_moves
void tfs_pack_or_unpack_moveset_moves(P<u16> moves, s32 packed, s32 packing);
// func_800E78BC: exe/WWFNoMercyRecomp/src/main/native/native_rom_wrestler_helpers.cpp -- Clean native C++ pack_moveset_moves
void wh_pack_moveset_moves(s32 moves, s32 packed);
// func_800E7904: exe/WWFNoMercyRecomp/src/main/native/native_rom_wrestler_helpers.cpp -- Clean native C++ unpack_moveset_moves
void wh_unpack_moveset_moves(s32 moves, s32 packed);
// func_800E7948: exe/WWFNoMercyRecomp/src/main/native/native_rom_wrestler_anim.cpp -- Clean native C++ unpacked_moveset_move
s32 wrs_unpacked_moveset_move(s32 packed, s32 slot);
// func_800E79C0: exe/WWFNoMercyRecomp/src/main/native/native_rom_wrestler_anim.cpp -- Clean native C++ pack_or_unpack_moveset_abilities
void wrs_pack_or_unpack_moveset_abilities(P<u16> values, s32 packed, s32 packing);
// func_800E7A5C: exe/WWFNoMercyRecomp/src/main/native/native_rom_wrestler_helpers.cpp -- Clean native C++ pack_moveset_abilities
void wh_pack_moveset_abilities(s32 values, s32 packed);
// func_800E7AA4: exe/WWFNoMercyRecomp/src/main/native/native_rom_wrestler_helpers.cpp -- Clean native C++ unpack_moveset_abilities
void wh_unpack_moveset_abilities(s32 values, s32 packed);
// func_800E7AD4: exe/WWFNoMercyRecomp/src/main/native/native_rom_clean_final_goto.cpp -- Clean native C++ wrestler_state_47_starts_bleeding
void cfg_wrestler_state_47_starts_bleeding(P<void> step);
// func_800E7AE8: exe/WWFNoMercyRecomp/src/main/native/native_rom_wrestler_anim.cpp -- Clean native C++ unpacked_moveset_ability
s32 wrs_unpacked_moveset_ability(s32 packed, s32 index);
// func_800E7B54_ovl_a: exe/WWFNoMercyRecomp/src/main/native/native_rom_overlays_a.cpp -- Clean native C++ fill_slot_move_animations
void ovl_fill_slot_move_animations(P<u8> slots, s32 animations);
// func_800E7BF8_ovl_a: exe/WWFNoMercyRecomp/src/main/native/native_rom_overlays_b.cpp -- Clean native C++ slot_move_animation
u32 ovl_slot_move_animation(s32 slot, s32 animations);
// func_800E7C18: exe/WWFNoMercyRecomp/src/main/native/native_rom_menus_ai_fx_pfs.cpp -- Clean native C++ load_actor_moveset
void maf_load_actor_moveset(P<void> actor);
// func_800E7CA0: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_combat_editor.cpp -- Clean native C++ wrestler_state_48_back_to_standing
void gce_wrestler_state_48_back_to_standing(P<void> step);
// func_800E7F70: exe/WWFNoMercyRecomp/src/main/native/native_rom_wrestler_anim.cpp -- Clean native C++ list_group_slots
s32 wrs_list_group_slots(s32 group);
// func_800E7FC0: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_large_a.cpp -- Clean native C++ wrestler_state_49_lying_on_mat
void gla_wrestler_state_49_lying_on_mat(P<void> step, s32 arg3);
// func_800E801C: exe/WWFNoMercyRecomp/src/main/native/native_rom_quads_combat_save.cpp -- Clean native C++ list_page_groups
P<void> qcs_list_page_groups(s32 page);
// func_800E80E0: exe/WWFNoMercyRecomp/src/main/native/native_rom_bones_rules_combat.cpp -- Clean native C++ slot_choice_row_less_lists
s32 brc_slot_choice_row_less_lists(s32 slot, s32 row);
// func_800E815C: exe/WWFNoMercyRecomp/src/main/native/native_rom_combat_ai_audio.cpp -- Clean native C++ set_slot_move
s32 caa_set_slot_move(s32 slot, s32 row);
// func_800E834C: exe/WWFNoMercyRecomp/src/main/native/native_rom_quads_combat_save.cpp -- Clean native C++ find_in_choice_list
s32 qcs_find_in_choice_list(s32 choice);
// func_800E83A0: exe/WWFNoMercyRecomp/src/main/native/native_rom_quads_combat_save.cpp -- Clean native C++ move_choice_name
s32 qcs_move_choice_name(u32 slot, u32 index);
// func_800E845C: exe/WWFNoMercyRecomp/src/main/native/native_rom_wrestler_anim.cpp -- Clean native C++ slot_choice_animation
s32 wrs_slot_choice_animation(s32 slot, s32 index);
// func_800E848C: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_combat_fx.cpp -- Clean native C++ wrestler_state_50_rising
void gcf_wrestler_state_50_rising(P<void> step);
// func_800E84CC: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_loops_combat.cpp -- Clean native C++ move_preview_staging
s32 glc_move_preview_staging(s32 choice);
// func_800E859C: exe/WWFNoMercyRecomp/src/main/native/native_rom_wrestler_anim.cpp -- Clean native C++ slot_choice_move_record
s32 wrs_slot_choice_move_record(s32 slot, s32 index);
// func_800E8608: exe/WWFNoMercyRecomp/src/main/native/native_rom_wrestler_anim.cpp -- Clean native C++ slot_choice_move_flags
s32 wrs_slot_choice_move_flags(s32 slot, s32 index);
// func_800E866C: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_loops_combat.cpp -- Clean native C++ wrestler_state_51_stagger_recover
void glc_wrestler_state_51_stagger_recover(P<void> step);
// func_800E867C: exe/WWFNoMercyRecomp/src/main/native/native_rom_quads_combat_save.cpp -- Clean native C++ find_moves_page_entry
s32 qcs_find_moves_page_entry(s32 value);
// func_800E86EC: exe/WWFNoMercyRecomp/src/main/native/native_rom_tournament_fx_save.cpp -- Clean native C++ slot_ko_blood_bits
s32 tfs_slot_ko_blood_bits(s32 slot);
// func_800E873C: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_wrestler_menus.cpp -- Clean native C++ wrestler_state_53_staggering_back
void gwm_wrestler_state_53_staggering_back(P<void> step);
// func_800E8754: exe/WWFNoMercyRecomp/src/main/native/native_rom_leaf_utils.cpp -- Clean native C++ always_zero_800E8754
s32 util_always_zero_800E8754(void);
// func_800E875C: exe/WWFNoMercyRecomp/src/main/native/native_rom_wrestler_anim.cpp -- Clean native C++ count_ko_blood_moves
void wrs_count_ko_blood_moves(void);
// func_800E87E0: exe/WWFNoMercyRecomp/src/main/native/native_rom_cards_hud_sound.cpp -- Clean native C++ step_fade_toward
s32 chs_step_fade_toward(s32 target, s32 step);
// func_800E883C: exe/WWFNoMercyRecomp/src/main/native/native_rom_gfx_text_audio.cpp -- Clean native C++ show_message_page
void gta_show_message_page(u32 page);
// func_800E88AC: exe/WWFNoMercyRecomp/src/main/native/native_rom_hud_flash_story.cpp -- Clean native C++ run_yes_no_choice
s32 hfs_run_yes_no_choice(s32 question, s32 row);
// func_800E8A60: exe/WWFNoMercyRecomp/src/main/native/native_rom_bones_rules_combat.cpp -- Clean native C++ ask_to_save_to_pak
s32 brc_ask_to_save_to_pak(void);
// func_800E8A70: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_wrestler_menus.cpp -- Clean native C++ wrestler_state_76_guarding
void gwm_wrestler_state_76_guarding(P<void> step);
// func_800E8B14: exe/WWFNoMercyRecomp/src/main/native/native_rom_arena_widgets_anim.cpp -- Clean native C++ load_settings_after_message
s32 awa_load_settings_after_message(void);
// func_800E8BA0: exe/WWFNoMercyRecomp/src/main/native/native_rom_menus_widgets.cpp -- Clean native C++ wait_message_page_2
s32 mn_wait_message_page_2(void);
// func_800E8BBC: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_combat_editor.cpp -- Clean native C++ run_save_problem_screen
s32 gce_run_save_problem_screen(void);
// func_800E8D28: exe/WWFNoMercyRecomp/src/main/native/native_rom_menus_ai_fx_pfs.cpp -- Clean native C++ wrestler_state_77_guard_hit
void maf_wrestler_state_77_guard_hit(P<void> step);
// func_800E8F1C: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_wrestler_menus.cpp -- Clean native C++ wrestler_state_85_move_attacker
void gwm_wrestler_state_85_move_attacker(s32 step);
// func_800E8F74: exe/WWFNoMercyRecomp/src/main/native/native_rom_lookup_dispatch.cpp -- Clean native C++ return_from_save_screen
void lkd_return_from_save_screen(void);
// func_800E9174: exe/WWFNoMercyRecomp/src/main/native/native_rom_clean_final_goto.cpp -- Clean native C++ wrestler_state_86_move_receiver
void cfg_wrestler_state_86_move_receiver(P<void> step);
// func_800E91A0: exe/WWFNoMercyRecomp/src/main/native/native_title.cpp -- the title's Rumble Pak notice (save-screen requests 0x401 / 0x402) is not made: Start on the title goes straight on to the main menu
void title_save_screen(s32 what, s32 kind);
// func_800E91D0: exe/WWFNoMercyRecomp/src/main/native/native_rom_combat_ai_audio.cpp -- Clean native C++ draw_pak_notes_list
void caa_draw_pak_notes_list(s32 blink);
// func_800E93D8: exe/WWFNoMercyRecomp/src/main/native/native_rom_audio_gfx_menus.cpp -- Clean native C++ wrestler_state_91_catch_running_man
void agm_wrestler_state_91_catch_running_man(P<void> step);
// func_800E947C: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_combat_fx.cpp -- Clean native C++ run_pak_notes_screen
void gcf_run_pak_notes_screen(void);
// func_800E9480: exe/WWFNoMercyRecomp/src/main/native/native_rom_audio_gfx_menus.cpp -- Clean native C++ wrestler_state_92_caught_while_running
void agm_wrestler_state_92_caught_while_running(P<void> step);
// func_800E9534: exe/WWFNoMercyRecomp/src/main/native/native_rom_story_scheduler_draw.cpp -- Clean native C++ wrestler_state_93_counterable_move_attacker
void ssd_wrestler_state_93_counterable_move_attacker(s32 step);
// func_800E95E0: exe/WWFNoMercyRecomp/src/main/native/native_rom_hud_flash_story.cpp -- Clean native C++ wrestler_state_94_counterable_move_man
void hfs_wrestler_state_94_counterable_move_man(P<void> step);
// func_800E9680: exe/WWFNoMercyRecomp/src/main/native/native_rom_audio_gfx_menus.cpp -- Clean native C++ wrestler_state_95_move_continues_attacker
void agm_wrestler_state_95_move_continues_attacker(s32 step);
// func_800E9724: exe/WWFNoMercyRecomp/src/main/native/native_rom_audio_gfx_menus.cpp -- Clean native C++ wrestler_state_96_move_continues_man
void agm_wrestler_state_96_move_continues_man(P<void> step);
// func_800E9788: exe/WWFNoMercyRecomp/src/main/native/native_rom_bones_rules_combat.cpp -- Clean native C++ ask_delete_pak_note
void brc_ask_delete_pak_note(void);
// func_800E97B8: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_wrestler_menus.cpp -- Clean native C++ wrestler_state_99_lying_man_hit
void gwm_wrestler_state_99_lying_man_hit(P<void> step);
// func_800E98A0: exe/WWFNoMercyRecomp/src/main/native/native_rom_engine_utils.cpp -- Clean native C++ ask_to_create_new_save
void eng_ask_to_create_new_save(void);
// func_800E9908: exe/WWFNoMercyRecomp/src/main/native/native_rom_pfs_menus_combat.cpp -- Clean native C++ start_move_preview_animations
s32 pmc_start_move_preview_animations(s32 choice);
// func_800E99D0: exe/WWFNoMercyRecomp/src/main/native/native_rom_combat_ai_audio.cpp -- Clean native C++ start_move_preview
void caa_start_move_preview(s32 choice);
// func_800E9A54: exe/WWFNoMercyRecomp/src/main/native/native_rom_hud_tiles_menus_ai.cpp -- Clean native C++ wrestler_state_100_strike_reversal_attacker
void htm_wrestler_state_100_strike_reversal_attacker(P<void> step, s32 arg2);
// func_800E9C44: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_ai_menus.cpp -- Clean native C++ wrestler_state_101_strike_reversed_man
void gam_wrestler_state_101_strike_reversed_man(P<void> step);
// func_800E9C50: exe/WWFNoMercyRecomp/src/main/native/native_rom_lookup_dispatch.cpp -- Clean native C++ select_move_row_and_preview
void lkd_select_move_row_and_preview(s32 row);
// func_800E9CA0: exe/WWFNoMercyRecomp/src/main/native/native_rom_lookup_dispatch.cpp -- Clean native C++ show_move_preview_men
void lkd_show_move_preview_men(void);
// func_800E9D48: exe/WWFNoMercyRecomp/src/main/native/native_rom_lookup_dispatch.cpp -- Clean native C++ place_match_men_models
void lkd_place_match_men_models(void);
// func_800E9DA8: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_ai_menus.cpp -- Clean native C++ wrestler_state_102_take_weapon_away
void gam_wrestler_state_102_take_weapon_away(P<void> step);
// func_800E9EBC: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_ai_menus.cpp -- Clean native C++ draw_league_standings
void gam_draw_league_standings(s32 tick, s32 line1, s32 line2);
// func_800E9EC8: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_loops_combat.cpp -- Clean native C++ wrestler_state_103_weapon_taken_away
void glc_wrestler_state_103_weapon_taken_away(P<void> step);
// func_800E9F90: exe/WWFNoMercyRecomp/src/main/native/native_rom_pfs_menus_combat.cpp -- Clean native C++ wrestler_state_104_evade_blow
void pmc_wrestler_state_104_evade_blow(P<void> step);
// func_800EA01C: exe/WWFNoMercyRecomp/src/main/native/native_rom_clean_final_goto.cpp -- Clean native C++ wrestler_state_105_strike_counter_attacker
void cfg_wrestler_state_105_strike_counter_attacker(P<void> step);
// func_800EA1E4: exe/WWFNoMercyRecomp/src/main/native/native_rom_clean_final_goto.cpp -- Clean native C++ wrestler_state_106_strike_countered_man
void cfg_wrestler_state_106_strike_countered_man(P<void> step);
// func_800EA1F4: exe/WWFNoMercyRecomp/src/main/native/native_rom_short_helpers.cpp -- Clean native C++ draw_league_tie_message
void sh_draw_league_tie_message(void);
// func_800EA24C: exe/WWFNoMercyRecomp/src/main/native/native_rom_pfs_menus_combat.cpp -- Clean native C++ run_league_end_question
s32 pmc_run_league_end_question(void);
// func_800EA368: exe/WWFNoMercyRecomp/src/main/native/native_rom_pfs_menus_combat.cpp -- Clean native C++ league_result
u32 pmc_league_result(void);
// func_800EA3CC: exe/WWFNoMercyRecomp/src/main/native/native_rom_story_scheduler_draw.cpp -- Clean native C++ wrestler_state_107_l_stance
void ssd_wrestler_state_107_l_stance(P<void> step);
// func_800EA46C: exe/WWFNoMercyRecomp/src/main/native/native_rom_leaf_utils.cpp -- Clean native C++ empty_800EA46C
void util_empty_800EA46C(void);
// func_800EA474: exe/WWFNoMercyRecomp/src/main/native/native_rom_bones_rules_combat.cpp -- Clean native C++ wrestler_state_108_grapple_shove
void brc_wrestler_state_108_grapple_shove(P<void> step);
// func_800EA474_ovl_a: exe/WWFNoMercyRecomp/src/main/native/native_rom_overlays_b.cpp -- Clean native C++ draw_league_playoff_names
void ovl_draw_league_playoff_names(void);
// func_800EA4F0: exe/WWFNoMercyRecomp/src/main/native/native_rom_pfs_menus_combat.cpp -- Clean native C++ wrestler_state_109_shoved_off_grapple
void pmc_wrestler_state_109_shoved_off_grapple(P<void> step);
// func_800EA504: exe/WWFNoMercyRecomp/src/main/native/native_rom_pfs_menus_combat.cpp -- Clean native C++ reveal_text_lines
void pmc_reveal_text_lines(s32 text, s32 x, s32 first);
// func_800EA574: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_combat_fx.cpp -- Clean native C++ wrestler_state_131_double_team_lead
void gcf_wrestler_state_131_double_team_lead(P<void> step, s32 turn);
// func_800EA5D0: exe/WWFNoMercyRecomp/src/main/native/native_rom_hud_ui.cpp -- Clean native C++ reveal_text_page
void ui_reveal_text_page(s32 text);
// func_800EA5F0: exe/WWFNoMercyRecomp/src/main/native/native_rom_story_scheduler_draw.cpp -- Clean native C++ entrance_match_codes
s32 ssd_entrance_match_codes(void);
// func_800EA6DC: exe/WWFNoMercyRecomp/src/main/native/native_rom_story_scheduler_draw.cpp -- Clean native C++ sequence_song_code
s32 ssd_sequence_song_code(void);
// func_800EA6E4: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_ai_menus.cpp -- Clean native C++ wrestler_state_132_double_team_partner
void gam_wrestler_state_132_double_team_partner(P<void> step, s32 turn);
// func_800EA774: exe/WWFNoMercyRecomp/src/main/native/native_rom_lookup_dispatch.cpp -- Clean native C++ run_front_end_sequence_step
void lkd_run_front_end_sequence_step(s32 arg0);
// func_800EA814: exe/WWFNoMercyRecomp/src/main/native/native_rom_ai_menus_audio.cpp -- Clean native C++ wrestler_state_133_double_teamed_man
void ama_wrestler_state_133_double_teamed_man(P<void> step);
// func_800EA8FC: exe/WWFNoMercyRecomp/src/main/native/native_rom_gfx_editor_ai.cpp -- Clean native C++ wrestler_state_136_catch_man_in_air
void gea_wrestler_state_136_catch_man_in_air(P<void> step);
// func_800EAA08: exe/WWFNoMercyRecomp/src/main/native/native_rom_ai_menus_audio.cpp -- Clean native C++ wrestler_state_137_caught_in_air
void ama_wrestler_state_137_caught_in_air(P<void> step);
// func_800EAAE4: exe/WWFNoMercyRecomp/src/main/native/native_rom_combat_ai_audio.cpp -- Clean native C++ wrestler_state_151_at_rising_man
void caa_wrestler_state_151_at_rising_man(P<void> step);
// func_800EAC40: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_loops_combat.cpp -- Clean native C++ wrestler_state_152_rising_man_stopped
void glc_wrestler_state_152_rising_man_stopped(P<void> step);
// func_800EAD70: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_ai_menus.cpp -- Clean native C++ wrestler_state_158_step_over_lying_man
void gam_wrestler_state_158_step_over_lying_man(P<void> step);
// func_800EAEDC: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_combat_fx.cpp -- Clean native C++ wrestler_state_159_hop_over_lying_man
void gcf_wrestler_state_159_hop_over_lying_man(P<void> step);
// func_800EB51C: exe/WWFNoMercyRecomp/src/main/native/native_rom_story_scheduler_draw.cpp -- Clean native C++ wrestler_state_210_ring_center_pose_test
void ssd_wrestler_state_210_ring_center_pose_test(P<void> step);
// func_800EB5E0: exe/WWFNoMercyRecomp/src/main/native/native_rom_ai_menus_audio.cpp -- Clean native C++ set_wrestler_state
void ama_set_wrestler_state(P<void> wrestler, s32 state);
// func_800EB6D4: exe/WWFNoMercyRecomp/src/main/native/native_rom_wrestler_helpers.cpp -- Clean native C++ change_state
void wh_change_state(s32 wrestler, s32 state);
// func_800EB704: exe/WWFNoMercyRecomp/src/main/native/native_rom_wrestler_helpers.cpp -- Clean native C++ set_state_letting_go
void wh_set_state_letting_go(s32 wrestler, s32 state);
// func_800EB730: exe/WWFNoMercyRecomp/src/main/native/native_rom_wrestler_helpers.cpp -- Clean native C++ change_state_letting_go
void wh_change_state_letting_go(s32 wrestler, s32 state);
// func_800EB760: exe/WWFNoMercyRecomp/src/main/native/native_rom_wrestler_helpers.cpp -- Clean native C++ clear_partner_links
void wh_clear_partner_links(P<void> wrestler);
// func_800EB77C: exe/WWFNoMercyRecomp/src/main/native/native_rom_arena_widgets_anim.cpp -- Clean native C++ set_pair_states
void awa_set_pair_states(s32 attacker, s32 attacker_state, s32 man, s32 man_state);
// func_800EB7DC: exe/WWFNoMercyRecomp/src/main/native/native_rom_wrestler_helpers.cpp -- Clean native C++ change_pair_states
void wh_change_pair_states(s32 attacker, s32 attacker_state, s32 man, s32 man_state);
// func_800EB824: exe/WWFNoMercyRecomp/src/main/native/native_rom_wrestler_anim.cpp -- Clean native C++ put_pair_in_states_linked
void wrs_put_pair_in_states_linked(s32 first, s32 first_state, s32 second, s32 second_state);
// func_800EB8B0: exe/WWFNoMercyRecomp/src/main/native/native_rom_tournament_fx_save.cpp -- Clean native C++ clear_links_to_man
void tfs_clear_links_to_man(P<void> wrestler);
// func_800EB948: exe/WWFNoMercyRecomp/src/main/native/native_rom_engine_utils.cpp -- Clean native C++ set_phase
void eng_set_phase(P<void> wrestler, s32 phase);
// func_800EB970: exe/WWFNoMercyRecomp/src/main/native/native_rom_audio_gfx_menus.cpp -- Clean native C++ within_reach
s32 agm_within_reach(s32 from, P<void> man, f32 distance, P<s32> out, s32 use_body);
// func_800EB9C0: exe/WWFNoMercyRecomp/src/main/native/native_rom_tournament_fx_save.cpp -- Clean native C++ shuffle_words
void tfs_shuffle_words(s32 words, s32 count);
// func_800EBA84: exe/WWFNoMercyRecomp/src/main/native/native_rom_pfs_menus_combat.cpp -- Clean native C++ turn_toward
s32 pmc_turn_toward(P<void> wrestler, s32 target_angle, s32 max_step, s32 done_flag);
// func_800EBA98: exe/WWFNoMercyRecomp/src/main/native/native_rom_tournament_fx_save.cpp -- Clean native C++ shuffle_bytes
void tfs_shuffle_bytes(s32 bytes, s32 count);
// func_800EBB28: exe/WWFNoMercyRecomp/src/main/native/native_rom_arena_widgets_anim.cpp -- Clean native C++ set_slide_vector
void awa_set_slide_vector(P<void> wrestler, s32 from, s32 to, s32 steps);
// func_800EBB68: exe/WWFNoMercyRecomp/src/main/native/native_rom_story_scheduler_draw.cpp -- Clean native C++ set_story_phase
void ssd_set_story_phase(s32 phase);
// func_800EBBB4: exe/WWFNoMercyRecomp/src/main/native/native_rom_wrestler_helpers.cpp -- Clean native C++ snap_position_to_body
void wh_snap_position_to_body(s32 wrestler);
// func_800EBBF4: exe/WWFNoMercyRecomp/src/main/native/native_rom_physics.cpp -- Clean native C++ snap_to_rope_line
void phys_snap_to_rope_line(P<void> wrestler, P<void> out);
// func_800EBC40: exe/WWFNoMercyRecomp/src/main/native/native_rom_lookup_dispatch.cpp -- Clean native C++ set_story_slot_extras
void lkd_set_story_slot_extras(s32 slot, u32 levels, s32 champions, s32 player);
// func_800EBCA8: exe/WWFNoMercyRecomp/src/main/native/native_rom_gfx_text_audio.cpp -- Clean native C++ side_of_man
s32 gta_side_of_man(P<void> man, s32 angle);
// func_800EBE0C: exe/WWFNoMercyRecomp/src/main/native/native_rom_save_story.cpp -- Clean native C++ set_story_participant
void save_set_story_participant(s32 id, s32 partner);
// func_800EBE94: exe/WWFNoMercyRecomp/src/main/native/native_rom_tournament_fx_save.cpp -- Clean native C++ superstar_in_story_list
s32 tfs_superstar_in_story_list(s32 id, s32 which);
// func_800EBEF8: exe/WWFNoMercyRecomp/src/main/native/native_rom_tournament_fx_save.cpp -- Clean native C++ story_substitute_superstar
u32 tfs_story_substitute_superstar(s32 id, s32 which);
// func_800EBFDC: exe/WWFNoMercyRecomp/src/main/native/native_rom_combat_ai_audio.cpp -- Clean native C++ story_match_role_man
u32 caa_story_match_role_man(s32 role, P<void> record);
// func_800EC168: exe/WWFNoMercyRecomp/src/main/native/native_rom_save_story.cpp -- Clean native C++ story_chapter_man
u32 save_story_chapter_man(s32 code);
// func_800EC1C4: exe/WWFNoMercyRecomp/src/main/native/native_rom_search_loops_save.cpp -- Clean native C++ superstar_free_for_story
s32 sls_superstar_free_for_story(s32 id);
// func_800EC238: exe/WWFNoMercyRecomp/src/main/native/native_rom_core_helpers.cpp -- Clean native C++ maybe_let_lying_man_rise
void core_maybe_let_lying_man_rise(P<void> taunter, P<void> man);
// func_800EC2B0: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_ai_menus.cpp -- Clean native C++ move_by_rope_rebound_file
void gam_move_by_rope_rebound_file(P<void> wrestler);
// func_800EC354: exe/WWFNoMercyRecomp/src/main/native/native_rom_ai_menus_audio.cpp -- Clean native C++ put_story_cast_in_slot
s32 ama_put_story_cast_in_slot(s32 slot, s32 code, s32 arg2, s32 arg3, s32 levels);
// func_800EC6B4: exe/WWFNoMercyRecomp/src/main/native/native_rom_bones_rules_combat.cpp -- Clean native C++ centre_story_chart_on_node
void brc_centre_story_chart_on_node(void);
// func_800EC76C: exe/WWFNoMercyRecomp/src/main/native/native_rom_menus_ai_fx_pfs.cpp -- Clean native C++ scroll_story_chart
void maf_scroll_story_chart(void);
// func_800EC7D8: exe/WWFNoMercyRecomp/src/main/native/native_rom_wrestler_anim.cpp -- Clean native C++ move_file_for_man
s32 wrs_move_file_for_man(P<void> attacker, P<void> man, s32 move);
// func_800EC880: exe/WWFNoMercyRecomp/src/main/native/native_rom_wrestler_anim.cpp -- Clean native C++ set_current_move
void wrs_set_current_move(P<void> wrestler, s32 move);
// func_800EC8EC: exe/WWFNoMercyRecomp/src/main/native/native_rom_wrestler_helpers.cpp -- Clean native C++ copy_move_to_other
void wh_copy_move_to_other(P<void> from, P<void> to);
// func_800EC9EC: exe/WWFNoMercyRecomp/src/main/native/native_rom_combat_ai_audio.cpp -- Clean native C++ build_story_chart
void caa_build_story_chart(void);
// func_800ECC00: exe/WWFNoMercyRecomp/src/main/native/native_rom_search_loops_save.cpp -- Clean native C++ story_chapter_of_node
s32 sls_story_chapter_of_node(s32 node);
// func_800ECC70: exe/WWFNoMercyRecomp/src/main/native/native_rom_save_story.cpp -- Clean native C++ story_chart_node
s32 save_story_chart_node(s32 row, s32 column);
// func_800ECCA0: exe/WWFNoMercyRecomp/src/main/native/native_rom_save_story.cpp -- Clean native C++ story_node_seen
s32 save_story_node_seen(s32 node);
// func_800ECCC4: exe/WWFNoMercyRecomp/src/main/native/native_rom_save_story.cpp -- Clean native C++ set_story_node_seen
void save_set_story_node_seen(s32 node);
// func_800ECE78: exe/WWFNoMercyRecomp/src/main/native/native_rom_save_story.cpp -- Clean native C++ story_node_championship
s32 save_story_node_championship(void);
// func_800ECEC8: exe/WWFNoMercyRecomp/src/main/native/native_rom_save_story.cpp -- Clean native C++ story_title_cleared
s32 save_story_title_cleared(s32 title);
// func_800ECEEC: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_combat_editor.cpp -- Clean native C++ continue_move
s32 gce_continue_move(P<void> step);
// func_800ECEF0: exe/WWFNoMercyRecomp/src/main/native/native_rom_hud_flash_story.cpp -- Clean native C++ continue_saved_story
u32 hfs_continue_saved_story(void);
// func_800ECFFC: exe/WWFNoMercyRecomp/src/main/native/native_rom_tournament_fx_save.cpp -- Clean native C++ save_story_progress
void tfs_save_story_progress(void);
// func_800ED0D8: exe/WWFNoMercyRecomp/src/main/native/native_rom_save_story.cpp -- Clean native C++ resume_story
s32 save_resume_story(void);
// func_800ED15C: exe/WWFNoMercyRecomp/src/main/native/native_rom_tournament_fx_save.cpp -- Clean native C++ cleared_title_holder
s32 tfs_cleared_title_holder(s32 title);
// func_800ED210: exe/WWFNoMercyRecomp/src/main/native/native_rom_save_story.cpp -- Clean native C++ record_story_champion
void save_record_story_champion(void);
// func_800ED28C: exe/WWFNoMercyRecomp/src/main/native/native_rom_lookup_dispatch.cpp -- Clean native C++ start_new_story
s32 lkd_start_new_story(void);
// func_800ED518: exe/WWFNoMercyRecomp/src/main/native/native_rom_wrestler_anim.cpp -- Clean native C++ may_counter_move
s32 wrs_may_counter_move(P<void> man, P<void> attacker);
// func_800ED5AC: exe/WWFNoMercyRecomp/src/main/native/native_rom_hud_flash_story.cpp -- Clean native C++ start_move_turnaround
s32 hfs_start_move_turnaround(P<void> step);
// func_800ED628: exe/WWFNoMercyRecomp/src/main/native/native_rom_gfx_editor_ai.cpp -- Clean native C++ fill_cast_names
void gea_fill_cast_names(s32 arg0);
// func_800ED6E8: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_combat_fx.cpp -- Clean native C++ state_after_animation
void gcf_state_after_animation(P<void> wrestler);
// func_800ED820: exe/WWFNoMercyRecomp/src/main/native/native_rom_wrestler_anim.cpp -- Clean native C++ slot_of_first_champion
s32 wrs_slot_of_first_champion(void);
// func_800ED844: exe/WWFNoMercyRecomp/src/main/native/native_rom_camera.cpp -- Clean native C++ camera_state_bits
s32 cam_state_bits(s32 slot);
// func_800ED860: exe/WWFNoMercyRecomp/src/main/native/native_rom_tournament_fx_save.cpp -- Clean native C++ story_tag_side_code
s32 tfs_story_tag_side_code(s32 code);
// func_800ED8F8: exe/WWFNoMercyRecomp/src/main/native/native_rom_wrestler_helpers.cpp -- Clean native C++ target_slot_of
s32 wh_target_slot_of(s32 slot);
// func_800ED91C: exe/WWFNoMercyRecomp/src/main/native/native_rom_wrestler_anim.cpp -- Clean native C++ swap_one_two_unless_participant_in_slot_0
s32 wrs_swap_one_two_unless_participant_in_slot_0(s32 value);
// func_800ED924: exe/WWFNoMercyRecomp/src/main/native/native_rom_physics.cpp -- Clean native C++ snap_to_rope_line_if_marked
s32 phys_snap_to_rope_line_if_marked(P<void> wrestler);
// func_800ED954: exe/WWFNoMercyRecomp/src/main/native/native_rom_core_helpers.cpp -- Clean native C++ still_counts_in_match
s32 core_still_counts_in_match(P<void> wrestler);
// func_800ED958: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_combat_editor.cpp -- Clean native C++ story_condition_holds
s32 gce_story_condition_holds(u32 bits, s32 rating);
// func_800ED9C4: exe/WWFNoMercyRecomp/src/main/native/native_rom_pfs_menus_combat.cpp -- Clean native C++ match_play_on_hold
s32 pmc_match_play_on_hold(void);
// func_800EDA98: exe/WWFNoMercyRecomp/src/main/native/native_rom_misc_helpers.cpp -- Clean native C++ add_file_down_time_to_lying_target
void misc_add_file_down_time_to_lying_target(P<void> step);
// func_800EDACC: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_ai_menus.cpp -- Clean native C++ special_move_available
s32 gam_special_move_available(P<void> attacker, P<void> man, s32 move);
// func_800EDC84: exe/WWFNoMercyRecomp/src/main/native/native_rom_physics.cpp -- Clean native C++ no_one_at_ring_steps
s32 phys_no_one_at_ring_steps(s32 side);
// func_800EDD84: exe/WWFNoMercyRecomp/src/main/native/native_rom_hud_flash_story.cpp -- Clean native C++ story_rank_condition
s32 hfs_story_rank_condition(u32 bits);
// func_800EDFBC: exe/WWFNoMercyRecomp/src/main/native/native_rom_cards_hud_sound.cpp -- Clean native C++ set_participant_from_chapter_match
void chs_set_participant_from_chapter_match(void);
// func_800EE064: exe/WWFNoMercyRecomp/src/main/native/native_rom_wrestler_anim.cpp -- Clean native C++ any_wrestler_changing_area
s32 wrs_any_wrestler_changing_area(void);
// func_800EE084: exe/WWFNoMercyRecomp/src/main/native/native_rom_ai_menus_audio.cpp -- Clean native C++ record_rumble_history
void ama_record_rumble_history(P<s16> record);
// func_800EE0B8: exe/WWFNoMercyRecomp/src/main/native/native_rom_search_loops_save.cpp -- Clean native C++ anyone_in_door_shove
s32 sls_anyone_in_door_shove(void);
// func_800EE1E4: exe/WWFNoMercyRecomp/src/main/native/native_rom_menus_ai_fx_pfs.cpp -- Clean native C++ break_backstage_object_at_impact
void maf_break_backstage_object_at_impact(P<void> wrestler);
// func_800EE3B0: exe/WWFNoMercyRecomp/src/main/native/native_rom_audio_gfx_menus.cpp -- Clean native C++ apply_vertical_velocity
void agm_apply_vertical_velocity(P<void> wrestler);
// func_800EE3C4: exe/WWFNoMercyRecomp/src/main/native/native_rom_save_story.cpp -- Clean native C++ story_match_place
s32 save_story_match_place(s32 arena, s32 place);
// func_800EE4D4: exe/WWFNoMercyRecomp/src/main/native/native_rom_bones_rules_combat.cpp -- Clean native C++ hit_sound_for_record
s32 brc_hit_sound_for_record(P<void> record);
// func_800EE4FC: exe/WWFNoMercyRecomp/src/main/native/native_rom_save_story.cpp -- Clean native C++ story_value_code
u32 save_story_value_code(s32 n);
// func_800EE548: exe/WWFNoMercyRecomp/src/main/native/native_rom_short_helpers.cpp -- Clean native C++ empty_800EE548
void sh_empty_800EE548(void);
// func_800EE554: exe/WWFNoMercyRecomp/src/main/native/native_rom_audio.cpp -- Clean native C++ hit_sound_for_record_tail
s32 aud_hit_sound_for_record_tail(P<void> record);
// func_800EE55C: exe/WWFNoMercyRecomp/src/main/native/native_rom_arena_widgets_anim.cpp -- Clean native C++ swap_match_slots
void awa_swap_match_slots(s32 a, s32 b);
// func_800EE594: exe/WWFNoMercyRecomp/src/main/native/native_teams.cpp -- team / Survivor Series camera framing mask leaves eliminated slots out natively (replaces bypassed RECOMP_PATCH + 800E28C0/800E30D8 patches)
s32 teams_slots_in_play_mask(void);
// func_800EE5D8: exe/WWFNoMercyRecomp/src/main/native/native_rom_wrestler_anim.cpp -- Clean native C++ slots_marked_8c_800_mask
s32 wrs_slots_marked_8c_800_mask(void);
// func_800EE640: exe/WWFNoMercyRecomp/src/main/native/native_rom_physics.cpp -- Clean native C++ slots_on_cage_wall_mask
s32 phys_slots_on_cage_wall_mask(void);
// func_800EE640_ovl_a: exe/WWFNoMercyRecomp/src/main/native/native_rom_overlays_b.cpp -- Clean native C++ set_up_story_match
void ovl_set_up_story_match(void);
// func_800EE69C: exe/WWFNoMercyRecomp/src/main/native/native_rom_search_loops_save.cpp -- Clean native C++ cage_wall_climber_in_quadrant_2
s32 sls_cage_wall_climber_in_quadrant_2(void);
// func_800EE768: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_wrestler_menus.cpp -- Clean native C++ move_on_cage_wall_by_stick
s32 gwm_move_on_cage_wall_by_stick(P<void> step, s32 stick);
// func_800EEA14: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_combat_fx.cpp -- Clean native C++ set_cage_climb_step
s32 gcf_set_cage_climb_step(P<void> wrestler, s32 direction);
// func_800EEB0C: exe/WWFNoMercyRecomp/src/main/native/native_rom_search_loops_save.cpp -- Clean native C++ story_choice_condition
s32 sls_story_choice_condition(void);
// func_800EEBAC: exe/WWFNoMercyRecomp/src/main/native/native_rom_hud_flash_story.cpp -- Clean native C++ finish_story
s32 hfs_finish_story(void);
// func_800EEC9C: exe/WWFNoMercyRecomp/src/main/native/native_rom_tournament_fx_save.cpp -- Clean native C++ try_climb_cage_from_ring
s32 tfs_try_climb_cage_from_ring(P<void> step);
// func_800EECE0: exe/WWFNoMercyRecomp/src/main/native/native_rom_ai_menus_audio.cpp -- Clean native C++ check_story_retries
s32 ama_check_story_retries(void);
// func_800EED7C: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_combat_editor.cpp -- Clean native C++ wrestler_state_194_cage_whip_corner_attacker
void gce_wrestler_state_194_cage_whip_corner_attacker(P<void> step);
// func_800EEE28: exe/WWFNoMercyRecomp/src/main/native/native_rom_lookup_dispatch.cpp -- Clean native C++ advance_story
s32 lkd_advance_story(void);
// func_800EEFE0: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_combat_fx.cpp -- Clean native C++ run_story_node
s32 gcf_run_story_node(s32 arg0);
// func_800EF0AC: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_combat_fx.cpp -- Clean native C++ wrestler_state_195_cage_whip_corner_man
void gcf_wrestler_state_195_cage_whip_corner_man(P<void> step);
// func_800EF190: exe/WWFNoMercyRecomp/src/main/native/native_rom_cards_hud_sound.cpp -- Clean native C++ story_result_screen
s32 chs_story_result_screen(void);
// func_800EF24C: exe/WWFNoMercyRecomp/src/main/native/native_rom_leaf_utils.cpp -- Clean native C++ get_word_80102B38
s32 util_get_word_80102B38(void);
// func_800EF258: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_wrestler_menus.cpp -- Clean native C++ wrestler_state_196_climb_over_cage_top
void gwm_wrestler_state_196_climb_over_cage_top(P<void> step_context);
// func_800EF258_ovl_a: exe/WWFNoMercyRecomp/src/main/native/native_rom_overlays_b.cpp -- Clean native C++ run_story_page_frame
void ovl_run_story_page_frame(void);
// func_800EF384: exe/WWFNoMercyRecomp/src/main/native/native_rom_bones_rules_combat.cpp -- Clean native C++ put_superstar_in_match_slot
void brc_put_superstar_in_match_slot(s32 slot, u32 superstar);
// func_800EF4E0: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_combat_fx.cpp -- Clean native C++ wrestler_state_197_drop_from_cage_top
void gcf_wrestler_state_197_drop_from_cage_top(P<void> step);
// func_800EF66C: exe/WWFNoMercyRecomp/src/main/native/native_rom_combat_ai_audio.cpp -- Clean native C++ wrestler_state_198_knocked_on_cage_wall
void caa_wrestler_state_198_knocked_on_cage_wall(P<void> step, s32 arg3);
// func_800EF760: exe/WWFNoMercyRecomp/src/main/native/native_rom_hud_ui.cpp -- Clean native C++ scene_text_or_empty
s32 ui_scene_text_or_empty(s32 text);
// func_800EF798: exe/WWFNoMercyRecomp/src/main/native/native_rom_hud_tiles_menus_ai.cpp -- Clean native C++ draw_text_bubble_frame
void htm_draw_text_bubble_frame(P<P<s32>> display_list, s32 x, s32 y, u32 w, s32 h, s32 grow);
// func_800EF7D4: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_ai_menus.cpp -- Clean native C++ wrestler_state_199_on_cage_wall
void gam_wrestler_state_199_on_cage_wall(P<void> step);
// func_800EF950: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_wrestler_menus.cpp -- Clean native C++ wrestler_state_200_climb_cage_from_ring
void gwm_wrestler_state_200_climb_cage_from_ring(P<void> step_context);
// func_800EFB5C: exe/WWFNoMercyRecomp/src/main/native/native_rom_audio_gfx_menus.cpp -- Clean native C++ draw_text_lines_typed
s32 agm_draw_text_lines_typed(P<s32> list, P<P<void>> lines, s32 x, s32 y, s32 count, s32 shown, s32 centre);
// func_800EFB70: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_loops_combat.cpp -- Clean native C++ wrestler_state_202_jolted_on_cage_wall
void glc_wrestler_state_202_jolted_on_cage_wall(P<void> step, s32 arg3);
// func_800EFC6C: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_ai_menus.cpp -- Clean native C++ wrestler_state_203_running_attack_at_cage_climber
void gam_wrestler_state_203_running_attack_at_cage_climber(P<void> step);
// func_800EFCC4: exe/WWFNoMercyRecomp/src/main/native/native_rom_clean_final_goto.cpp -- Clean native C++ draw_choice_lines
void cfg_draw_choice_lines(P<P<void>> display_list, s32 text, s32 x, s32 y, s32 choice, s32 centre);
// func_800EFDB4: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_loops_combat.cpp -- Clean native C++ wrestler_state_205_pull_man_off_cage
void glc_wrestler_state_205_pull_man_off_cage(P<void> step);
// func_800EFE90: exe/WWFNoMercyRecomp/src/main/native/native_rom_ai_menus_audio.cpp -- Clean native C++ wrestler_state_206_pulled_off_cage
void ama_wrestler_state_206_pulled_off_cage(P<void> step);
// func_800EFFB8: exe/WWFNoMercyRecomp/src/main/native/native_rom_hud_tiles_menus_ai.cpp -- Clean native C++ cage_climber_hit_outcome
void htm_cage_climber_hit_outcome(P<void> step, s32 hard);
// func_800EFFD4: exe/WWFNoMercyRecomp/src/main/native/native_rom_hud_flash_story.cpp -- Clean native C++ draw_text_box_lines
void hfs_draw_text_box_lines(P<s32> display_list, P<P<void>> lines, s32 count);
// func_800F00C0: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_wrestler_menus.cpp -- Clean native C++ draw_story_text_box
void gwm_draw_story_text_box(P<P<void>> list);
// func_800F01B4: exe/WWFNoMercyRecomp/src/main/native/native_rom_physics.cpp -- Clean native C++ cage_fall_file
s32 phys_cage_fall_file(P<void> wrestler);
// func_800F01E0: exe/WWFNoMercyRecomp/src/main/native/native_rom_ai_menus_audio.cpp -- Clean native C++ ai_set_up_slot
void ama_ai_set_up_slot(s32 slot);
// func_800F04B8: exe/WWFNoMercyRecomp/src/main/native/native_rom_audio_gfx_menus.cpp -- Clean native C++ step_picture_script_track
void agm_step_picture_script_track(s32 out, P<void> entry, P<void> cursor);
// func_800F068C: exe/WWFNoMercyRecomp/src/main/native/native_rom_gfx_text_audio.cpp -- Clean native C++ picture_loop_frame_data
s32 gta_picture_loop_frame_data(s32 seconds, s32 palette, s32 pixels);
// func_800F0B10: exe/WWFNoMercyRecomp/src/main/native/native_rom_gfx_text_audio.cpp -- Clean native C++ big_font_glyph_index
s32 gta_big_font_glyph_index(s32 character);
// func_800F0B4C: exe/WWFNoMercyRecomp/src/main/native/native_rom_menus_widgets.cpp -- Clean native C++ big_font_glyph
s32 mn_big_font_glyph(s32 character);
// func_800F0B84: exe/WWFNoMercyRecomp/src/main/native/native_rom_menus_widgets.cpp -- Clean native C++ big_font_glyph_width
u32 mn_big_font_glyph_width(s32 character);
// func_800F0BA4: exe/WWFNoMercyRecomp/src/main/native/native_rom_tournament_fx_save.cpp -- Clean native C++ measure_big_font_text
void tfs_measure_big_font_text(P<void> record);
// func_800F0C50: exe/WWFNoMercyRecomp/src/main/native/native_rom_hud_flash_story.cpp -- Clean native C++ draw_big_font_glyph
u32 hfs_draw_big_font_glyph(s32 character, s32 pixels, s32 x, s32 line_width);
// func_800F0D04: exe/WWFNoMercyRecomp/src/main/native/native_rom_quads_combat_save.cpp -- Clean native C++ tick_slot_clock
void qcs_tick_slot_clock(s32 slot);
// func_800F0D58: exe/WWFNoMercyRecomp/src/main/native/native_rom_gfx_text_audio.cpp -- Clean native C++ draw_big_font_text
void gta_draw_big_font_text(P<void> record);
// func_800F0DA4: exe/WWFNoMercyRecomp/src/main/native/native_rom_gfx_text_audio.cpp -- Clean native C++ remember_last_plan
void gta_remember_last_plan(s32 slot);
// func_800F0DB8: exe/WWFNoMercyRecomp/src/main/native/native_rom_audio_gfx_menus.cpp -- Clean native C++ big_font_text_picture
s32 agm_big_font_text_picture(s32 text);
// func_800F0E0C: exe/WWFNoMercyRecomp/src/main/native/native_rom_cards_hud_sound.cpp -- Clean native C++ was_recent_plan
s32 chs_was_recent_plan(s32 plan, s32 count);
// func_800F0E78: exe/WWFNoMercyRecomp/src/main/native/native_rom_quads_combat_save.cpp -- Clean native C++ count_recent_states
u32 qcs_count_recent_states(s32 slot, s32 value, s32 count, s32 mode);
// func_800F0EA0: exe/WWFNoMercyRecomp/src/main/native/native_rom_gfx_editor_ai.cpp -- Clean native C++ draw_big_font_text_at
void gea_draw_big_font_text_at(P<P<void>> display_list, s32 text, s32 x, s32 y, s32 scale, s32 flags);
// func_800F0EF0: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_large_c.cpp -- Clean native C++ ai_choose_by_place
void glc2_ai_choose_by_place(void);
// func_800F1138: exe/WWFNoMercyRecomp/src/main/native/native_rom_misc_helpers.cpp -- Clean native C++ format_prefixed_number
void misc_format_prefixed_number(s32 out, s32 value);
// func_800F117C: exe/WWFNoMercyRecomp/src/main/native/native_rom_engine_utils.cpp -- Clean native C++ prefixed_number_text
s32 eng_prefixed_number_text(s32 value);
// func_800F11E0: exe/WWFNoMercyRecomp/src/main/native/native_rom_hud_ui.cpp -- Clean native C++ draw_text_at_alpha
void ui_draw_text_at_alpha(P<s32> display_list, s32 text, s32 x, s32 y, u16 style, u16 flags);
// func_800F1240: exe/WWFNoMercyRecomp/src/main/native/native_rom_hud_flash_story.cpp -- Clean native C++ draw_text_squeezed_to_width
void hfs_draw_text_squeezed_to_width(P<P<void>> list, s32 text, s32 left, s32 y, s32 right, s32 style, s32 flags);
// func_800F13C4: exe/WWFNoMercyRecomp/src/main/native/native_rom_gfx_editor_ai.cpp -- Clean native C++ draw_thick_line
void gea_draw_thick_line(P<P<void>> list, s32 x0, s32 x1, s32 y0, s32 y1);
// func_800F1634: exe/WWFNoMercyRecomp/src/main/native/native_rom_bones_rules_combat.cpp -- Clean native C++ number_digits_text
s32 brc_number_digits_text(s32 number);
// func_800F1740: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_wrestler_menus.cpp -- Clean native C++ ai_choose_in_ring
void gwm_ai_choose_in_ring(void);
// func_800F1760: exe/WWFNoMercyRecomp/src/main/native/native_rom_menus_ai_fx_pfs.cpp -- Clean native C++ draw_story_money_panel
void maf_draw_story_money_panel(P<P<void>> list, s32 x, s32 y, s32 flags);
// func_800F1B00: exe/WWFNoMercyRecomp/src/main/native/native_rom_core_helpers.cpp -- Clean native C++ draw_story_chart_link
void core_draw_story_chart_link(P<s32> list, s32 x, s32 y, s32 link, P<void> counts);
// func_800F1B90: exe/WWFNoMercyRecomp/src/main/native/native_rom_hud_tiles_menus_ai.cpp -- Clean native C++ draw_story_chart_panel
void htm_draw_story_chart_panel(P<P<void>> list, s32 x, s32 y, s32 level);
// func_800F1EA4: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_wrestler_menus.cpp -- Clean native C++ ai_choose_by_target_situation
void gwm_ai_choose_by_target_situation(void);
// func_800F2028: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_large_b.cpp -- Clean native C++ draw_story_panels
void glb_draw_story_panels(P<s32> display_list);
// func_800F2428: exe/WWFNoMercyRecomp/src/main/native/native_rom_search_loops_save.cpp -- Clean native C++ ai_react_to_target_special
s32 sls_ai_react_to_target_special(void);
// func_800F25D4: exe/WWFNoMercyRecomp/src/main/native/native_rom_gfx_editor_ai.cpp -- Clean native C++ ai_choose_at_target_near
void gea_ai_choose_at_target_near(void);
// func_800F2860: exe/WWFNoMercyRecomp/src/main/native/native_rom_leaf_utils.cpp -- Clean native C++ set_scene_panel_set
void util_set_scene_panel_set(s32 set);
// func_800F286C: exe/WWFNoMercyRecomp/src/main/native/native_rom_core_helpers.cpp -- Clean native C++ reset_scene_overlays
void core_reset_scene_overlays(void);
// func_800F28CC: exe/WWFNoMercyRecomp/src/main/native/native_rom_gfx_text_audio.cpp -- Clean native C++ draw_scene_overlays
void gta_draw_scene_overlays(P<s32> list);
// func_800F28E0: exe/WWFNoMercyRecomp/src/main/native/native_rom_ai.cpp -- Clean native C++ ai_chance_by_target_stamina
s32 ai_chance_by_target_stamina(void);
// func_800F2968: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_combat_fx.cpp -- Clean native C++ ai_choose_running_attack_plan
void gcf_ai_choose_running_attack_plan(s32 flags);
// func_800F2B04: exe/WWFNoMercyRecomp/src/main/native/native_rom_ai.cpp -- Clean native C++ ai_defend_against_armed_target
s32 ai_defend_against_armed_target(void);
// func_800F2BBC: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_wrestler_menus.cpp -- Clean native C++ ai_choose_in_ring_target_outside
void gwm_ai_choose_in_ring_target_outside(void);
// func_800F312C: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_wrestler_menus.cpp -- Clean native C++ ai_choose_on_apron_target_outside
void gwm_ai_choose_on_apron_target_outside(void);
// func_800F356C: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_combat_editor.cpp -- Clean native C++ ai_choose_on_apron_target_in_ring
void gce_ai_choose_on_apron_target_in_ring(void);
// func_800F3D70: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_combat_fx.cpp -- Clean native C++ ai_choose_on_apron_in_tag_match
void gcf_ai_choose_on_apron_in_tag_match(void);
// func_800F4164: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_wrestler_menus.cpp -- Clean native C++ ai_choose_outside_target_in_ring
void gwm_ai_choose_outside_target_in_ring(void);
// func_800F473C: exe/WWFNoMercyRecomp/src/main/native/native_rom_search_loops_save.cpp -- Clean native C++ ai_choose_both_on_apron
void sls_ai_choose_both_on_apron(void);
// func_800F49C8: exe/WWFNoMercyRecomp/src/main/native/native_rom_ai.cpp -- Clean native C++ ai_choose_elsewhere
void ai_choose_elsewhere(void);
// func_800F4B30: exe/WWFNoMercyRecomp/src/main/native/native_rom_ai.cpp -- Clean native C++ ai_try_special_choosers
s32 ai_try_special_choosers(void);
// func_800F4BAC: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_wrestler_menus.cpp -- Clean native C++ ai_try_switch_target
s32 gwm_ai_try_switch_target(void);
// func_800F51E4: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_combat_fx.cpp -- Clean native C++ ai_try_switch_target_in_tag_match
s32 gcf_ai_try_switch_target_in_tag_match(void);
// func_800F559C: exe/WWFNoMercyRecomp/src/main/native/native_rom_ai_plans.cpp -- Clean native C++ ai_press_c_right_when_free
void ai_press_c_right_when_free(void);
// func_800F5614: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_loops_combat.cpp -- Clean native C++ ai_marked_man_check
s32 glc_ai_marked_man_check(void);
// func_800F5770: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_wrestler_menus.cpp -- Clean native C++ ai_choose_help_for_partner
s32 gwm_ai_choose_help_for_partner(void);
// func_800F5D9C: exe/WWFNoMercyRecomp/src/main/native/native_rom_ai_plans.cpp -- Clean native C++ ai_partner_is_pinning
s32 ai_partner_is_pinning(void);
// func_800F5E5C: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_ai_menus.cpp -- Clean native C++ ai_choose_at_target_in_two_man_move
s32 gam_ai_choose_at_target_in_two_man_move(void);
// func_800F609C: exe/WWFNoMercyRecomp/src/main/native/native_rom_ai_plans.cpp -- Clean native C++ ai_place_quadrant_code
s32 ai_place_quadrant_code(s32 place_mask, s32 quadrant, s32 quadrant2);
// func_800F64AC: exe/WWFNoMercyRecomp/src/main/native/native_rom_ai.cpp -- Clean native C++ ai_option_byte_is_2
s32 ai_option_byte_is_2(void);
// func_800F6524: exe/WWFNoMercyRecomp/src/main/native/native_rom_search_loops_save.cpp -- Clean native C++ ai_try_turnbuckle_dive_plan
s32 sls_ai_try_turnbuckle_dive_plan(void);
// func_800F66B8: exe/WWFNoMercyRecomp/src/main/native/native_rom_ai_menus_audio.cpp -- Clean native C++ ai_try_plan_89
s32 ama_ai_try_plan_89(void);
// func_800F6798: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_ai_menus.cpp -- Clean native C++ ai_try_dive_from_apron
s32 gam_ai_try_dive_from_apron(void);
// func_800F6B20: exe/WWFNoMercyRecomp/src/main/native/native_rom_ai_menus_audio.cpp -- Clean native C++ ai_try_dive_over_ropes
s32 ama_ai_try_dive_over_ropes(s32 kind);
// func_800F6D30: exe/WWFNoMercyRecomp/src/main/native/native_rom_ai_menus_audio.cpp -- Clean native C++ ai_answer_target_grapple
void ama_ai_answer_target_grapple(void);
// func_800F6FA4: exe/WWFNoMercyRecomp/src/main/native/native_rom_combat_ai_audio.cpp -- Clean native C++ ai_answer_target_strike
void caa_ai_answer_target_strike(void);
// func_800F7318: exe/WWFNoMercyRecomp/src/main/native/native_rom_ai_plans.cpp -- Clean native C++ ai_use_special_or_pick_b
void ai_use_special_or_pick_b(void);
// func_800F7400: exe/WWFNoMercyRecomp/src/main/native/native_rom_ai_plans.cpp -- Clean native C++ ai_use_special_or_pick_c
void ai_use_special_or_pick_c(void);
// func_800F7508: exe/WWFNoMercyRecomp/src/main/native/native_rom_ai.cpp -- Clean native C++ ai_use_special_or_pick
void ai_use_special_or_pick(void);
// func_800F75A8: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_wrestler_menus.cpp -- Clean native C++ ai_choose_at_target_in_corner
void gwm_ai_choose_at_target_in_corner(void);
// func_800F7AAC: exe/WWFNoMercyRecomp/src/main/native/native_rom_ai.cpp -- Clean native C++ ai_try_corner_plan
s32 ai_try_corner_plan(void);
// func_800F7BFC: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_loops_combat.cpp -- Clean native C++ ai_react_to_target_up_top
void glc_ai_react_to_target_up_top(void);
// func_800F7DB0: exe/WWFNoMercyRecomp/src/main/native/native_rom_ai_menus_audio.cpp -- Clean native C++ ai_choose_from_distance
s32 ama_ai_choose_from_distance(void);
// func_800F812C: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_ai_menus.cpp -- Clean native C++ ai_choose_away_from_target_outside
s32 gam_ai_choose_away_from_target_outside(void);
// func_800F847C: exe/WWFNoMercyRecomp/src/main/native/native_rom_ai_plans.cpp -- Clean native C++ ai_room_to_run_from_ropes
s32 ai_room_to_run_from_ropes(P<void> out);
// func_800F8594: exe/WWFNoMercyRecomp/src/main/native/native_rom_combat_ai_audio.cpp -- Clean native C++ ai_rope_run_lines_up
s32 caa_ai_rope_run_lines_up(P<void> out);
// func_800F87A8: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_ai_menus.cpp -- Clean native C++ ai_choose_at_down_target_far
s32 gam_ai_choose_at_down_target_far(void);
// func_800F89D0: exe/WWFNoMercyRecomp/src/main/native/native_rom_search_loops_save.cpp -- Clean native C++ ai_choose_at_lying_target
void sls_ai_choose_at_lying_target(void);
// func_800F8C04: exe/WWFNoMercyRecomp/src/main/native/native_rom_clean_final_goto.cpp -- Clean native C++ ai_use_move_kind_on_lying_target
s32 cfg_ai_use_move_kind_on_lying_target(void);
// func_800F9288: exe/WWFNoMercyRecomp/src/main/native/native_rom_gfx_editor_ai.cpp -- Clean native C++ ai_try_pin
s32 gea_ai_try_pin(void);
// func_800F95A0: exe/WWFNoMercyRecomp/src/main/native/native_rom_ai_plans.cpp -- Clean native C++ ai_ground_move_pins
s32 ai_ground_move_pins(void);
// func_800F96CC: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_ai_menus.cpp -- Clean native C++ ai_pick_from_move_list_b
s32 gam_ai_pick_from_move_list_b(s32 slot);
// func_800F9894: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_loops_combat.cpp -- Clean native C++ ai_pick_ground_move_on_lying_target
s32 glc_ai_pick_ground_move_on_lying_target(s32 slot);
// func_800F9A70: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_ai_menus.cpp -- Clean native C++ ai_pick_dive_at_lying_target
s32 gam_ai_pick_dive_at_lying_target(s32 slot);
// func_800F9C6C: exe/WWFNoMercyRecomp/src/main/native/native_rom_ai.cpp -- Clean native C++ ai_plan_19_unless_target_taken
s32 ai_plan_19_unless_target_taken(void);
// func_800F9C9C: exe/WWFNoMercyRecomp/src/main/native/native_rom_search_loops_save.cpp -- Clean native C++ ai_target_under_attack_by_other
s32 sls_ai_target_under_attack_by_other(void);
// func_800F9D70: exe/WWFNoMercyRecomp/src/main/native/native_rom_search_loops_save.cpp -- Clean native C++ ai_try_attack_on_down_target
s32 sls_ai_try_attack_on_down_target(s32 kind);
// func_800F9E40: exe/WWFNoMercyRecomp/src/main/native/native_rom_ai_plans.cpp -- Clean native C++ ai_choose_at_rising_target
void ai_choose_at_rising_target(void);
// func_800F9FB4: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_ai_menus.cpp -- Clean native C++ ai_choose_attack_kind_at_rising_target
void gam_ai_choose_attack_kind_at_rising_target(void);
// func_800FA26C: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_combat_editor.cpp -- Clean native C++ ai_choose_by_move_kind_at_rising_target
s32 gce_ai_choose_by_move_kind_at_rising_target(void);
// func_800FA5E0: exe/WWFNoMercyRecomp/src/main/native/native_rom_search_loops_save.cpp -- Clean native C++ ai_pick_strike_at_rising_target
s32 sls_ai_pick_strike_at_rising_target(void);
// func_800FA7C8: exe/WWFNoMercyRecomp/src/main/native/native_rom_search_loops_save.cpp -- Clean native C++ ai_pick_grapple_at_rising_target
s32 sls_ai_pick_grapple_at_rising_target(void);
// func_800FA920: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_combat_fx.cpp -- Clean native C++ ai_pick_attack_at_rising_target
s32 gcf_ai_pick_attack_at_rising_target(s32 slot);
// func_800FAB0C: exe/WWFNoMercyRecomp/src/main/native/native_rom_ai.cpp -- Clean native C++ ai_try_corner_plan_on_down_target
s32 ai_try_corner_plan_on_down_target(void);
// func_800FABB4: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_ai_menus.cpp -- Clean native C++ ai_pick_dive_at_lying_target_outside
s32 gam_ai_pick_dive_at_lying_target_outside(s32 slot);
// func_800FADC8: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_ai_menus.cpp -- Clean native C++ ai_pick_dive_at_rising_target_outside
s32 gam_ai_pick_dive_at_rising_target_outside(s32 slot);
// func_800FAFDC: exe/WWFNoMercyRecomp/src/main/native/native_rom_ai.cpp -- Clean native C++ ai_split_move_list
s32 ai_split_move_list(s32 count, P<s32> usable_out, P<s32> rest_out, P<void> list);
// func_800FB038: exe/WWFNoMercyRecomp/src/main/native/native_rom_ai.cpp -- Clean native C++ ai_build_move_lists
void ai_build_move_lists(s32 slot);
// func_800FB184: exe/WWFNoMercyRecomp/src/main/native/native_rom_search_loops_save.cpp -- Clean native C++ ai_collect_move_list
s32 sls_ai_collect_move_list(s32 slot, s32 count, P<s16> out, P<void> table);
// func_800FB2A4: exe/WWFNoMercyRecomp/src/main/native/native_rom_ai.cpp -- Clean native C++ ai_check_move_kind_in_moveset
void ai_check_move_kind_in_moveset(s32 slot);
// func_800FB35C: exe/WWFNoMercyRecomp/src/main/native/native_rom_menus_ai_fx_pfs.cpp -- Clean native C++ ai_choice_bits_from_move_kind
void maf_ai_choice_bits_from_move_kind(s32 slot);
// func_800FB4C0: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_loops_combat.cpp -- Clean native C++ ai_should_tag_partner
s32 glc_ai_should_tag_partner(P<void> wrestler);
// func_800FB64C: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_ai_menus.cpp -- Clean native C++ ai_choose_target_on_cage_wall
void gam_ai_choose_target_on_cage_wall(void);
// func_800FBA08: exe/WWFNoMercyRecomp/src/main/native/native_rom_ai_plans.cpp -- Clean native C++ ai_choose_on_cage_wall_target_in_ring
void ai_choose_on_cage_wall_target_in_ring(void);
// func_800FBBC0: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_loops_combat.cpp -- Clean native C++ ai_choose_both_on_cage_wall
void glc_ai_choose_both_on_cage_wall(void);
// func_800FBE54: exe/WWFNoMercyRecomp/src/main/native/native_rom_physics.cpp -- Clean native C++ nearest_wall_kind_800_flag_8
s32 phys_nearest_wall_kind_800_flag_8(P<void> wrestler);
// func_800FBE84: exe/WWFNoMercyRecomp/src/main/native/native_rom_physics.cpp -- Clean native C++ nearest_wall_kind_400_flag_4
s32 phys_nearest_wall_kind_400_flag_4(P<void> wrestler);
// func_800FBEB4: exe/WWFNoMercyRecomp/src/main/native/native_rom_ai.cpp -- Clean native C++ ai_off_own_corner
s32 ai_off_own_corner(void);
// func_800FBF54: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_wrestler_menus.cpp -- Clean native C++ ai_choose_away_from_ring
void gwm_ai_choose_away_from_ring(void);
// func_800FC5F4: exe/WWFNoMercyRecomp/src/main/native/native_rom_ai.cpp -- Clean native C++ ai_choose_with_special_ready_a
void ai_choose_with_special_ready_a(void);
// func_800FC6A8: exe/WWFNoMercyRecomp/src/main/native/native_rom_ai.cpp -- Clean native C++ ai_choose_with_special_ready_b
void ai_choose_with_special_ready_b(void);
// func_800FC75C: exe/WWFNoMercyRecomp/src/main/native/native_rom_ai.cpp -- Clean native C++ ai_choose_with_special_ready_c
void ai_choose_with_special_ready_c(void);
// func_800FC810: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_ai_menus.cpp -- Clean native C++ ai_choose_in_ladder_match
void gam_ai_choose_in_ladder_match(void);
// func_800FCA9C: exe/WWFNoMercyRecomp/src/main/native/native_rom_ai.cpp -- Clean native C++ ai_someone_on_ladder_in_ring
s32 ai_someone_on_ladder_in_ring(void);
// func_800FCAFC: exe/WWFNoMercyRecomp/src/main/native/native_rom_ai.cpp -- Clean native C++ ai_object_within_reach
s32 ai_object_within_reach(void);
// func_800FCB5C: exe/WWFNoMercyRecomp/src/main/native/native_rom_ai.cpp -- Clean native C++ ai_self_in_with_two_out
s32 ai_self_in_with_two_out(void);
// func_800FCBB0: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_combat_editor.cpp -- Clean native C++ ai_situation_code
s32 gce_ai_situation_code(P<void> man, P<void> viewer, s32 previous);
// func_800FCEB4: exe/WWFNoMercyRecomp/src/main/native/native_rom_ai.cpp -- Clean native C++ ai_set_plan
void ai_set_plan(s32 plan);
// func_800FCEFC: exe/WWFNoMercyRecomp/src/main/native/native_rom_ai.cpp -- Clean native C++ ai_set_plan_2
void ai_set_plan_2(s32 plan);
// func_800FCF44: exe/WWFNoMercyRecomp/src/main/native/native_rom_ai.cpp -- Clean native C++ ai_set_plan_and_mark
void ai_set_plan_and_mark(s32 plan);
// func_800FCF74: exe/WWFNoMercyRecomp/src/main/native/native_rom_ai.cpp -- Clean native C++ ai_set_plan_if_new
void ai_set_plan_if_new(s32 plan);
// func_800FCFA4: exe/WWFNoMercyRecomp/src/main/native/native_rom_ai_plans.cpp -- Clean native C++ ai_pick_plan_from_table
void ai_pick_plan_from_table(P<u16> table);
// func_800FD040: exe/WWFNoMercyRecomp/src/main/native/native_rom_ai_plans.cpp -- Clean native C++ ai_pick_plan_if_idle
void ai_pick_plan_if_idle(P<u16> table);
// func_800FD0F0: exe/WWFNoMercyRecomp/src/main/native/native_rom_ai.cpp -- Clean native C++ ai_set_plan_with_follow_up
void ai_set_plan_with_follow_up(s32 plan, s32 follow_up);
// func_800FD128: exe/WWFNoMercyRecomp/src/main/native/native_rom_physics.cpp -- Clean native C++ body_point_ring_quadrant
s32 phys_body_point_ring_quadrant(P<void> wrestler);
// func_800FD188: exe/WWFNoMercyRecomp/src/main/native/native_rom_hud_tiles_menus_ai.cpp -- Clean native C++ ai_update_estimates
void htm_ai_update_estimates(void);
// func_800FD5FC: exe/WWFNoMercyRecomp/src/main/native/native_rom_math.cpp -- Clean native C++ distance_to_rope_side
f32 math_distance_to_rope_side(s32 side, P<void> point);
// func_800FD684: exe/WWFNoMercyRecomp/src/main/native/native_rom_ai.cpp -- Clean native C++ ai_constant_230
f32 ai_constant_230(void);
// func_800FD68C: exe/WWFNoMercyRecomp/src/main/native/native_rom_ai.cpp -- Clean native C++ ai_empty_step
void ai_empty_step(void);
// func_800FD694: exe/WWFNoMercyRecomp/src/main/native/native_rom_misc_helpers.cpp -- Clean native C++ not_behind_him
s32 misc_not_behind_him(s32 me, P<void> him);
// func_800FD6DC: exe/WWFNoMercyRecomp/src/main/native/native_rom_ai.cpp -- Clean native C++ ai_noisy_estimate
f32 ai_noisy_estimate(f32 value, f32 spread);
// func_800FD7C0: exe/WWFNoMercyRecomp/src/main/native/native_rom_ai.cpp -- Clean native C++ ai_pick_from_weighted_table
u32 ai_pick_from_weighted_table(P<s32> table);
// func_800FD828: exe/WWFNoMercyRecomp/src/main/native/native_rom_gfx_editor_ai.cpp -- Clean native C++ ai_choose_for_second_man
void gea_ai_choose_for_second_man(void);
// func_800FD934: exe/WWFNoMercyRecomp/src/main/native/native_rom_controllers.cpp -- Clean native C++ ai_dpad_toward_target
u32 ctrl_ai_dpad_toward_target(void);
// func_800FD970: exe/WWFNoMercyRecomp/src/main/native/native_hooks.cpp -- CPU plan 0 chooser calling proved lifted.cpp original then Survivor Series dodge callback natively (replaces RECOMP_HOOK_RETURN func_800FD970)
void hooks_plan0_choose(void);
// func_800FD98C: exe/WWFNoMercyRecomp/src/main/native/native_rom_story_scheduler_draw.cpp -- Clean native C++ ai_plan_1_grapple
void ssd_ai_plan_1_grapple(void);
// func_800FDA7C: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_wrestler_menus.cpp -- Clean native C++ ai_plan_2_grapple_with_follow_up
void gwm_ai_plan_2_grapple_with_follow_up(void);
// func_800FDCD8: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_combat_fx.cpp -- Clean native C++ ai_plan_3_run_attack
void gcf_ai_plan_3_run_attack(void);
// func_800FDEB8: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_large_a.cpp -- Clean native C++ ai_plan_4_5_rope_run_attack
void gla_ai_plan_4_5_rope_run_attack(void);
// func_800FE508: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_wrestler_menus.cpp -- Clean native C++ ai_plan_6_strike
void gwm_ai_plan_6_strike(void);
// func_800FE7C8: exe/WWFNoMercyRecomp/src/main/native/native_rom_menus_ai_fx_pfs.cpp -- Clean native C++ ai_pick_strike_buttons
u32 maf_ai_pick_strike_buttons(s32 flags, u32 kind, P<s32> out_counter);
// func_800FEA94: exe/WWFNoMercyRecomp/src/main/native/native_rom_ai_plans.cpp -- Clean native C++ ai_plan_7_defend_briefly
void ai_plan_7_defend_briefly(void);
// func_800FEB14: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_ai_menus.cpp -- Clean native C++ ai_plan_8_lift_then_l
void gam_ai_plan_8_lift_then_l(void);
// func_800FEC98: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_combat_fx.cpp -- Clean native C++ ai_plan_9_strike_combo
void gcf_ai_plan_9_strike_combo(void);
// func_800FEE64: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_wrestler_menus.cpp -- Clean native C++ ai_plan_10_running_strike
void gwm_ai_plan_10_running_strike(void);
// func_800FF1B4: exe/WWFNoMercyRecomp/src/main/native/native_rom_ai_plans.cpp -- Clean native C++ ai_heading_side_or_corner
s32 ai_heading_side_or_corner(void);
// func_800FF288: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_wrestler_menus.cpp -- Clean native C++ ai_plan_11_12_running_attack
void gwm_ai_plan_11_12_running_attack(void);
// func_800FF5CC: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_large_a.cpp -- Clean native C++ ai_plan_13_14_attack_rising_target_by_kind
void gla_ai_plan_13_14_attack_rising_target_by_kind(void);
// func_800FFB98: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_wrestler_menus.cpp -- Clean native C++ ai_plan_15_answer_runner
void gwm_ai_plan_15_answer_runner(void);
// func_800FFE6C: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_combat_fx.cpp -- Clean native C++ ai_pick_running_attack
s32 gcf_ai_pick_running_attack(s32 table);
// func_80100174: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_combat_fx.cpp -- Clean native C++ ai_plan_16_17_18_grab_runner
void gcf_ai_plan_16_17_18_grab_runner(void);
// func_80100398: exe/WWFNoMercyRecomp/src/main/native/native_rom_story_scheduler_draw.cpp -- Clean native C++ ai_plan_19_pull_up_lying_target
void ssd_ai_plan_19_pull_up_lying_target(void);
// func_80100478: exe/WWFNoMercyRecomp/src/main/native/native_rom_ai_plans.cpp -- Clean native C++ ai_plan_20_pull_up_then_follow_up
void ai_plan_20_pull_up_then_follow_up(void);
// func_8010051C: exe/WWFNoMercyRecomp/src/main/native/native_rom_ai_menus_audio.cpp -- Clean native C++ ai_plan_21_l_stance_against_grapple
void ama_ai_plan_21_l_stance_against_grapple(void);
// func_80100624: exe/WWFNoMercyRecomp/src/main/native/native_rom_ai_plans.cpp -- Clean native C++ ai_plan_22_strike_lying_target
void ai_plan_22_strike_lying_target(void);
// func_801006E0: exe/WWFNoMercyRecomp/src/main/native/native_rom_combat_ai_audio.cpp -- Clean native C++ ai_plan_23_24_ground_grapple
void caa_ai_plan_23_24_ground_grapple(void);
// func_80100850: exe/WWFNoMercyRecomp/src/main/native/native_rom_ai_plans.cpp -- Clean native C++ ai_ground_move_here_pins
s32 ai_ground_move_here_pins(void);
// func_801009B0: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_large_b.cpp -- Clean native C++ ai_plan_25_in_front_grapple
void glb_ai_plan_25_in_front_grapple(void);
// func_801011E4: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_wrestler_menus.cpp -- Clean native C++ ai_pick_grapple_action
s32 gwm_ai_pick_grapple_action(void);
// func_80101590: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_combat_fx.cpp -- Clean native C++ ai_plan_26_grapple_move_input
void gcf_ai_plan_26_grapple_move_input(void);
// func_80101774: exe/WWFNoMercyRecomp/src/main/native/native_rom_ai_plans.cpp -- Clean native C++ ai_grapple_move_buttons_table
s32 ai_grapple_move_buttons_table(P<s32> table_out);
// func_8010183C: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_loops_combat.cpp -- Clean native C++ ai_try_grapple_c_up_plan
s32 glc_ai_try_grapple_c_up_plan(void);
// func_80101A94: exe/WWFNoMercyRecomp/src/main/native/native_rom_search_loops_save.cpp -- Clean native C++ ai_corner_ahead_in_reach
s32 sls_ai_corner_ahead_in_reach(void);
// func_80101BDC: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_loops_combat.cpp -- Clean native C++ ai_pick_whip_side
s32 glc_ai_pick_whip_side(void);
// func_80101D4C: exe/WWFNoMercyRecomp/src/main/native/native_rom_ai_plans.cpp -- Clean native C++ ai_direction_toward_area_exit
s32 ai_direction_toward_area_exit(void);
// func_80101E44: exe/WWFNoMercyRecomp/src/main/native/native_rom_ai_plans.cpp -- Clean native C++ ai_pick_free_direction
s32 ai_pick_free_direction(void);
// func_80101EF0: exe/WWFNoMercyRecomp/src/main/native/native_rom_ai_plans.cpp -- Clean native C++ ai_directions_of_third_men
void ai_directions_of_third_men(P<s32> out);
// func_80101FE8: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_loops_combat.cpp -- Clean native C++ ai_partner_free_for_double_team
s32 glc_ai_partner_free_for_double_team(void);
// func_80102120: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_loops_combat.cpp -- Clean native C++ ai_partner_free_for_rear_c_up_team_move
s32 glc_ai_partner_free_for_rear_c_up_team_move(void);
// func_801022F0: exe/WWFNoMercyRecomp/src/main/native/native_rom_ai.cpp -- Clean native C++ ai_double_team_roll
s32 ai_double_team_roll(void);
// func_80102360: exe/WWFNoMercyRecomp/src/main/native/native_rom_ai.cpp -- Clean native C++ ai_double_team_odds
s32 ai_double_team_odds(s32 kind);
// func_801023CC: exe/WWFNoMercyRecomp/src/main/native/native_rom_ai.cpp -- Clean native C++ ai_plan_27_choose_again
void ai_plan_27_choose_again(void);
// func_801023E8: exe/WWFNoMercyRecomp/src/main/native/native_rom_ai.cpp -- Clean native C++ ai_plan_28_choose_again
void ai_plan_28_choose_again(void);
// func_80102404: exe/WWFNoMercyRecomp/src/main/native/native_rom_combat_ai_audio.cpp -- Clean native C++ ai_plan_29_mash_buttons
void caa_ai_plan_29_mash_buttons(void);
// func_8010257C: exe/WWFNoMercyRecomp/src/main/native/native_rom_ai_plans.cpp -- Clean native C++ ai_plan_30_while_whipped
void ai_plan_30_while_whipped(void);
// func_80102660: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_wrestler_menus.cpp -- Clean native C++ ai_plan_31_mash_by_situation
void gwm_ai_plan_31_mash_by_situation(void);
// func_801028F0: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_wrestler_menus.cpp -- Clean native C++ ai_plan_32_wait_and_watch
void gwm_ai_plan_32_wait_and_watch(void);
// func_80102BDC: exe/WWFNoMercyRecomp/src/main/native/native_rom_ai.cpp -- Clean native C++ ai_partner_in_ring_near
s32 ai_partner_in_ring_near(void);
// func_80102C4C: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_large_a.cpp -- Clean native C++ ai_plan_33_34_run_off_ropes
void gla_ai_plan_33_34_run_off_ropes(void);
// func_80103120: exe/WWFNoMercyRecomp/src/main/native/native_rom_menus_ai_fx_pfs.cpp -- Clean native C++ ai_plan_35_through_ropes_from_apron
void maf_ai_plan_35_through_ropes_from_apron(void);
// func_80103310: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_combat_editor.cpp -- Clean native C++ ai_plan_36_leave_ring
void gce_ai_plan_36_leave_ring(void);
// func_80103690: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_wrestler_menus.cpp -- Clean native C++ ai_plan_37_attack_man_outside
void gwm_ai_plan_37_attack_man_outside(void);
// func_80103A5C: exe/WWFNoMercyRecomp/src/main/native/native_rom_ai.cpp -- Clean native C++ ai_plan_38_quick_taunt
void ai_plan_38_quick_taunt(void);
// func_80103AA8: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_combat_editor.cpp -- Clean native C++ ai_plan_39_walk_to_spot
void gce_ai_plan_39_walk_to_spot(void);
// func_80103F4C: exe/WWFNoMercyRecomp/src/main/native/native_rom_story_scheduler_draw.cpp -- Clean native C++ ai_plan_40_run
void ssd_ai_plan_40_run(void);
// func_80104024: exe/WWFNoMercyRecomp/src/main/native/native_rom_clean_final_goto.cpp -- Clean native C++ ai_plan_41_walk_about_target
void cfg_ai_plan_41_walk_about_target(void);
// func_801042F4: exe/WWFNoMercyRecomp/src/main/native/native_rom_ai_plans.cpp -- Clean native C++ ai_plan_42_timed_l_stance
void ai_plan_42_timed_l_stance(void);
// func_801043B4: exe/WWFNoMercyRecomp/src/main/native/native_rom_ai.cpp -- Clean native C++ ai_frames_left_in_target_grab
s32 ai_frames_left_in_target_grab(void);
// func_80104428: exe/WWFNoMercyRecomp/src/main/native/native_rom_ai_plans.cpp -- Clean native C++ ai_plan_43_timed_grapple_back
void ai_plan_43_timed_grapple_back(void);
// func_801044B8: exe/WWFNoMercyRecomp/src/main/native/native_rom_combat_ai_audio.cpp -- Clean native C++ ai_plan_44_run_away
void caa_ai_plan_44_run_away(void);
// func_80104648: exe/WWFNoMercyRecomp/src/main/native/native_rom_combat_ai_audio.cpp -- Clean native C++ ai_plan_45_back_away
void caa_ai_plan_45_back_away(void);
// func_801047C4: exe/WWFNoMercyRecomp/src/main/native/native_rom_ai_plans.cpp -- Clean native C++ ai_plan_46_guard_strike
void ai_plan_46_guard_strike(void);
// func_80104860: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_wrestler_menus.cpp -- Clean native C++ ai_plan_47_timed_r
void gwm_ai_plan_47_timed_r(void);
// func_80104B2C: exe/WWFNoMercyRecomp/src/main/native/native_rom_search_loops_save.cpp -- Clean native C++ ai_frames_left_in_target_move
s32 sls_ai_frames_left_in_target_move(void);
// func_80104BB8: exe/WWFNoMercyRecomp/src/main/native/native_rom_ai_menus_audio.cpp -- Clean native C++ ai_plan_48_walk_up_to_target
void ama_ai_plan_48_walk_up_to_target(void);
// func_80104CDC: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_ai_menus.cpp -- Clean native C++ ai_plan_49_50_taunt
void gam_ai_plan_49_50_taunt(void);
// func_80104E18: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_wrestler_menus.cpp -- Clean native C++ ai_plan_51_running_attack_into_corner
void gwm_ai_plan_51_running_attack_into_corner(void);
// func_801050D0: exe/WWFNoMercyRecomp/src/main/native/native_rom_ai.cpp -- Clean native C++ ai_plan_52_lift_lying_target
void ai_plan_52_lift_lying_target(void);
// func_80105134: exe/WWFNoMercyRecomp/src/main/native/native_rom_clean_final_goto.cpp -- Clean native C++ ai_plan_53_attack_while_rising
void cfg_ai_plan_53_attack_while_rising(void);
// func_80105354: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_combat_editor.cpp -- Clean native C++ ai_plan_54_while_knocked_down
void gce_ai_plan_54_while_knocked_down(void);
// func_801057BC: exe/WWFNoMercyRecomp/src/main/native/native_rom_ai_plans.cpp -- Clean native C++ ai_plan_55_wait_for_target
void ai_plan_55_wait_for_target(void);
// func_80105854: exe/WWFNoMercyRecomp/src/main/native/native_rom_audio_gfx_menus.cpp -- Clean native C++ ai_plan_56_back_off_from_man_up_top
void agm_ai_plan_56_back_off_from_man_up_top(void);
// func_80105934: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_combat_fx.cpp -- Clean native C++ ai_plan_57_58_run_at_man_up_top
void gcf_ai_plan_57_58_run_at_man_up_top(void);
// func_80105AD0: exe/WWFNoMercyRecomp/src/main/native/native_rom_ai_menus_audio.cpp -- Clean native C++ ai_plan_59_strike_runner
void ama_ai_plan_59_strike_runner(void);
// func_80105BDC: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_ai_menus.cpp -- Clean native C++ ai_plan_60_walk_back_along_apron
void gam_ai_plan_60_walk_back_along_apron(void);
// func_80105D14: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_combat_fx.cpp -- Clean native C++ ai_plan_61_go_tag_partner
void gcf_ai_plan_61_go_tag_partner(void);
// func_80105F14: exe/WWFNoMercyRecomp/src/main/native/native_rom_ai_plans.cpp -- Clean native C++ ai_pick_reversal_plan
s32 ai_pick_reversal_plan(void);
// func_80105FC8: exe/WWFNoMercyRecomp/src/main/native/native_rom_hud_tiles_menus_ai.cpp -- Clean native C++ ai_plan_62_dive_over_ropes
void htm_ai_plan_62_dive_over_ropes(void);
// func_80106210: exe/WWFNoMercyRecomp/src/main/native/native_rom_combat_ai_audio.cpp -- Clean native C++ ai_run_at_ropes_toward_target
s32 caa_ai_run_at_ropes_toward_target(void);
// func_80106438: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_combat_editor.cpp -- Clean native C++ ai_plan_63_64_dive_over_ropes
void gce_ai_plan_63_64_dive_over_ropes(void);
// func_80106760: exe/WWFNoMercyRecomp/src/main/native/native_rom_short_helpers.cpp -- Clean native C++ scene_overlay_start
void sh_scene_overlay_start(void);
// func_80106760_ovl_c: exe/WWFNoMercyRecomp/src/main/native/native_rom_overlays_b.cpp -- Clean native C++ menus_overlay_start
void ovl_menus_overlay_start(void);
// func_80106760_ovl_d: exe/WWFNoMercyRecomp/src/main/native/native_rom_overlays_b.cpp -- Clean native C++ editor_overlay_start
void ovl_editor_overlay_start(void);
// func_8010677C: exe/WWFNoMercyRecomp/src/main/native/native_rom_short_helpers.cpp -- Clean native C++ scene_overlay_stop
void sh_scene_overlay_stop(void);
// func_8010677C_ovl_c: exe/WWFNoMercyRecomp/src/main/native/native_rom_overlays_a.cpp -- Clean native C++ menus_overlay_stop
void ovl_menus_overlay_stop(void);
// func_8010677C_ovl_d: exe/WWFNoMercyRecomp/src/main/native/native_rom_overlays_b.cpp -- Clean native C++ editor_overlay_stop
void ovl_editor_overlay_stop(void);
// func_80106798: exe/WWFNoMercyRecomp/src/main/native/native_rom_misc_helpers.cpp -- Clean native C++ scene_overlay_frame
s32 misc_scene_overlay_frame(void);
// func_80106798_ovl_c: exe/WWFNoMercyRecomp/src/main/native/native_rom_overlays_a.cpp -- Clean native C++ menus_overlay_frame
s32 ovl_menus_overlay_frame(void);
// func_80106798_ovl_d: exe/WWFNoMercyRecomp/src/main/native/native_rom_overlays_a.cpp -- Clean native C++ editor_overlay_frame
s32 ovl_editor_overlay_frame(void);
// func_801067B4: exe/WWFNoMercyRecomp/src/main/native/native_rom_misc_helpers.cpp -- Clean native C++ init_scene_root_bone
void misc_init_scene_root_bone(void);
// func_801067B4_ovl_c: exe/WWFNoMercyRecomp/src/main/native/native_menus.cpp -- menus: Multi Play's rows of ours, its page's definitions (the game's and ours) in the mod's block before the rows are built
void menus_build_rows(void);
// func_801067B4_ovl_d: exe/WWFNoMercyRecomp/src/main/native/native_rom_overlays_b.cpp -- Clean native C++ start_editor_scene
void ovl_start_editor_scene(void);
// func_801067FC: exe/WWFNoMercyRecomp/src/main/native/native_rom_short_helpers.cpp -- Clean native C++ ovl_d_call_main
s32 sh_ovl_d_call_main(void);
// func_80106804: exe/WWFNoMercyRecomp/src/main/native/native_rom_pfs_menus_combat.cpp -- Clean native C++ start_scene_overlay
void pmc_start_scene_overlay(void);
// func_80106818: exe/WWFNoMercyRecomp/src/main/native/native_rom_leaf_utils.cpp -- Clean native C++ set_three_800A10B0
void util_set_three_800A10B0(void);
// func_80106830: exe/WWFNoMercyRecomp/src/main/native/native_rom_menus_widgets.cpp -- Clean native C++ set_editor_venue
void mn_set_editor_venue(void);
// func_8010684C_ovl_d: exe/WWFNoMercyRecomp/src/main/native/native_rom_overlays_b.cpp -- Clean native C++ update_editor_actor
void ovl_update_editor_actor(s32 actor);
// func_801068AC: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_combat_editor.cpp -- Clean native C++ ai_plan_65_66_climb_turnbuckle_and_dive
void gce_ai_plan_65_66_climb_turnbuckle_and_dive(void);
// func_801068DC: exe/WWFNoMercyRecomp/src/main/native/native_rom_short_helpers.cpp -- Clean native C++ stop_scene_overlay
void sh_stop_scene_overlay(void);
// func_801068F8: exe/WWFNoMercyRecomp/src/main/native/native_rom_misc_helpers.cpp -- Clean native C++ queue_sequence_23
void misc_queue_sequence_23(s32 value);
// func_80106944: exe/WWFNoMercyRecomp/src/main/native/native_rom_hud_flash_story.cpp -- Clean native C++ run_current_sequence
void hfs_run_current_sequence(void);
// func_80106AEC: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_loops_combat.cpp -- Clean native C++ unlock_parts_of_looks
void glc_unlock_parts_of_looks(P<void> looks);
// func_80106B14: exe/WWFNoMercyRecomp/src/main/native/native_menus.cpp -- menus: the menu system's own picture rows (labels past the game's table) drawn the game's way
void menus_draw_row(s32 display_list, P<void> row, s32 arg2, s32 arg3);
// func_80106BEC: exe/WWFNoMercyRecomp/src/main/native/native_rom_hud_tiles_menus_ai.cpp -- Clean native C++ looks_from_gb_superstar
void htm_looks_from_gb_superstar(s32 looks, P<void> entry);
// func_80106C7C: exe/WWFNoMercyRecomp/src/main/native/native_rom_search_loops_save.cpp -- Clean native C++ ai_corner_is_free
s32 sls_ai_corner_is_free(s32 corner);
// func_80106D44: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_combat_editor.cpp -- Clean native C++ ai_plan_67_attack_from_apron
void gce_ai_plan_67_attack_from_apron(void);
// func_80106E20: exe/WWFNoMercyRecomp/src/main/native/native_rom_gfx_editor_ai.cpp -- Clean native C++ draw_credits_roll
s32 gea_draw_credits_roll(void);
// func_80106FF0: exe/WWFNoMercyRecomp/src/main/native/native_rom_pfs_menus_combat.cpp -- Clean native C++ init_scene_layer_bones
s32 pmc_init_scene_layer_bones(s32 parent);
// func_80106FFC: exe/WWFNoMercyRecomp/src/main/native/native_rom_bones_rules_combat.cpp -- Clean native C++ import_gb_superstar
void brc_import_gb_superstar(s32 index, s32 record);
// func_8010711C: exe/WWFNoMercyRecomp/src/main/native/native_rom_menus_ai_fx_pfs.cpp -- Clean native C++ ai_plan_68_run_in_and_strike
void maf_ai_plan_68_run_in_and_strike(void);
// func_80107160: exe/WWFNoMercyRecomp/src/main/native/native_rom_cards_hud_sound.cpp -- Clean native C++ store_edited_looks
void chs_store_edited_looks(s32 slot, s32 all_costumes);
// func_80107194: exe/WWFNoMercyRecomp/src/main/native/native_rom_leaf_utils.cpp -- Clean native C++ empty_80107194
void util_empty_80107194(void);
// func_8010719C: exe/WWFNoMercyRecomp/src/main/native/native_rom_story_scheduler_draw.cpp -- Clean native C++ draw_split_picture_box
void ssd_draw_split_picture_box(P<P<void>> list, s32 kind);
// func_80107200: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_combat_editor.cpp -- Clean native C++ run_editor_frame
s32 gce_run_editor_frame(void);
// func_8010735C: exe/WWFNoMercyRecomp/src/main/native/native_rom_combat_ai_audio.cpp -- Clean native C++ ai_plan_69_wait_then_a_or_b
void caa_ai_plan_69_wait_then_a_or_b(void);
// func_80107368: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_ai_menus.cpp -- Clean native C++ draw_scene_text_item
void gam_draw_scene_text_item(P<P<void>> list, P<void> item, s32 level, s32 flags);
// func_801073EC: exe/WWFNoMercyRecomp/src/main/native/native_rom_search_loops_save.cpp -- Clean native C++ set_select_player_colour
void sls_set_select_player_colour(s32 screen);
// func_8010746C: exe/WWFNoMercyRecomp/src/main/native/native_rom_misc_helpers.cpp -- Clean native C++ set_env_red
void misc_set_env_red(void);
// func_80107498: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_ai_menus.cpp -- Clean native C++ place_and_draw_menu_row
void gam_place_and_draw_menu_row(P<void> row, P<void> place, s32 flags, s32 arg3, s32 arg4);
// func_801074E4: exe/WWFNoMercyRecomp/src/main/native/native_rom_ai_plans.cpp -- Clean native C++ ai_plan_70_answer_strike_counter
void ai_plan_70_answer_strike_counter(void);
// func_80107584: exe/WWFNoMercyRecomp/src/main/native/native_rom_ai.cpp -- Clean native C++ ai_mash_rate
f32 ai_mash_rate(P<void> ai);
// func_801075DC: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_combat_fx.cpp -- Clean native C++ draw_scene_front_layer
void gcf_draw_scene_front_layer(P<P<s32>> list, s32 fade, s32 entrant_no);
// func_8010761C: exe/WWFNoMercyRecomp/src/main/native/native_rom_ai.cpp -- Clean native C++ ai_plan_71_walk_down_until_z
void ai_plan_71_walk_down_until_z(void);
// func_80107668: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_ai_menus.cpp -- Clean native C++ ai_plan_72_walk_by_quadrant
void gam_ai_plan_72_walk_by_quadrant(void);
// func_801076A0: exe/WWFNoMercyRecomp/src/main/native/native_rom_story_scheduler_draw.cpp -- Clean native C++ update_preview_superstar
void ssd_update_preview_superstar(P<void> editor);
// func_801077D8: exe/WWFNoMercyRecomp/src/main/native/native_rom_gfx_text_audio.cpp -- Clean native C++ init_editor_pages
void gta_init_editor_pages(P<s32> pages);
// func_8010783C: exe/WWFNoMercyRecomp/src/main/native/native_rom_hud_tiles_menus_ai.cpp -- Clean native C++ build_page_frame_widgets
void htm_build_page_frame_widgets(u32 show);
// func_80107854: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_wrestler_menus.cpp -- Clean native C++ ai_plan_73_76_lift_for_ground_move
void gwm_ai_plan_73_76_lift_for_ground_move(void);
// func_8010791C: exe/WWFNoMercyRecomp/src/main/native/native_rom_menus_widgets.cpp -- Clean native C++ set_row_layer
void mn_set_row_layer(P<void> row, s32 add);
// func_80107964: exe/WWFNoMercyRecomp/src/main/native/native_rom_story_scheduler_draw.cpp -- Clean native C++ update_scene_layer_lists
void ssd_update_scene_layer_lists(P<s32> list);
// func_80107968: exe/WWFNoMercyRecomp/src/main/native/native_rom_menus_pages.cpp -- Clean native C++ scale_by_row_animation
s32 menu_scale_by_row_animation(P<void> row, s32 value);
// func_80107A64: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_combat_editor.cpp -- Clean native C++ ai_plan_77_81_lift_then_strike
void gce_ai_plan_77_81_lift_then_strike(void);
// func_80107C08: exe/WWFNoMercyRecomp/src/main/native/native_rom_search_loops_save.cpp -- Clean native C++ carried_belt
s32 sls_carried_belt(s32 id, s32 costume);
// func_80107D84: exe/WWFNoMercyRecomp/src/main/native/native_rom_gfx_editor_ai.cpp -- Clean native C++ draw_entrance_caption_texts
void gea_draw_entrance_caption_texts(P<P<void>> list, s32 x, s32 y, s32 level, s32 name_text, s32 partner_text, s32 style, s32 flags);
// func_80107E4C: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_combat_editor.cpp -- Clean native C++ ai_plan_82_85_ground_move
void gce_ai_plan_82_85_ground_move(void);
// func_80108038: exe/WWFNoMercyRecomp/src/main/native/native_rom_hud_tiles_menus_ai.cpp -- Clean native C++ draw_entrance_caption
void htm_draw_entrance_caption(P<P<s32>> list, s32 timer_flags, s32 name_text, s32 partner_text);
// func_80108238: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_loops_combat.cpp -- Clean native C++ ai_plan_86_sidestep
void glc_ai_plan_86_sidestep(void);
// func_8010838C: exe/WWFNoMercyRecomp/src/main/native/native_rom_clean_final_goto.cpp -- Clean native C++ ai_plan_87_dive_from_ropes_outside
void cfg_ai_plan_87_dive_from_ropes_outside(void);
// func_80108494: exe/WWFNoMercyRecomp/src/main/native/native_rom_hud_flash_story.cpp -- Clean native C++ draw_full_screen_picture_blend
void hfs_draw_full_screen_picture_blend(P<P<void>> list, s32 picture, s32 under_picture, s32 level);
// func_80108494_ovl_d: exe/WWFNoMercyRecomp/src/main/native/native_rom_overlays_a.cpp -- Clean native C++ set_editor_actor_draw_flags
void ovl_set_editor_actor_draw_flags(s32 actor);
// func_801084CC: exe/WWFNoMercyRecomp/src/main/native/native_rom_quads_combat_save.cpp -- Clean native C++ load_page_text_file
s32 qcs_load_page_text_file(s32 file);
// func_80108548: exe/WWFNoMercyRecomp/src/main/native/native_rom_menus_pages.cpp -- Clean native C++ play_menu_sound_panned
s32 menu_play_sound_panned(s32 sound, u32 pan);
// func_80108550: exe/WWFNoMercyRecomp/src/main/native/native_rom_menus_widgets.cpp -- Clean native C++ reset_menu_record_words
void mn_reset_menu_record_words(void);
// func_80108574: exe/WWFNoMercyRecomp/src/main/native/native_rom_quads_combat_save.cpp -- Clean native C++ init_menu_records
void qcs_init_menu_records(void);
// func_80108590: exe/WWFNoMercyRecomp/src/main/native/native_rom_menus_widgets.cpp -- Clean native C++ page_input_delay_over
s32 mn_page_input_delay_over(void);
// func_801085AC: exe/WWFNoMercyRecomp/src/main/native/native_rom_combat_ai_audio.cpp -- Clean native C++ draw_picture_over_screen
void caa_draw_picture_over_screen(P<P<void>> list, P<void> record, s32 pixels, s32 palette);
// func_801085BC: exe/WWFNoMercyRecomp/src/main/native/native_rom_hud_tiles_menus_ai.cpp -- Clean native C++ editor_top_page_enter
void htm_editor_top_page_enter(P<void> editor);
// func_801085D8: exe/WWFNoMercyRecomp/src/main/native/native_rom_search_loops_save.cpp -- Clean native C++ ai_plan_88_running_dive_from_apron
void sls_ai_plan_88_running_dive_from_apron(void);
// func_80108630: exe/WWFNoMercyRecomp/src/main/native/native_rom_menus_pages.cpp -- Clean native C++ count_free_row_objects
s32 menu_count_free_row_objects(void);
// func_80108664: exe/WWFNoMercyRecomp/src/main/native/native_rom_menus_pages.cpp -- Clean native C++ find_free_row_object
P<void> menu_find_free_row_object(void);
// func_8010869C: exe/WWFNoMercyRecomp/src/main/native/native_rom_ai_menus_audio.cpp -- Clean native C++ set_row_object_bounds
void ama_set_row_object_bounds(P<void> row, P<void> object);
// func_801086AC: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_wrestler_menus.cpp -- Clean native C++ ai_plan_89_rope_run_at_rising_target
void gwm_ai_plan_89_rope_run_at_rising_target(void);
// func_801087B8: exe/WWFNoMercyRecomp/src/main/native/native_rom_ai_menus_audio.cpp -- Clean native C++ give_page_row_objects
void ama_give_page_row_objects(P<void> record);
// func_801088EC: exe/WWFNoMercyRecomp/src/main/native/native_rom_menus_ai_fx_pfs.cpp -- Clean native C++ ai_plan_90_rope_run_at_runner
void maf_ai_plan_90_rope_run_at_runner(void);
// func_80108910: exe/WWFNoMercyRecomp/src/main/native/native_rom_hud_ui.cpp -- Clean native C++ step_fade_down
void ui_step_fade_down(void);
// func_80108954: exe/WWFNoMercyRecomp/src/main/native/native_rom_hud_ui.cpp -- Clean native C++ start_fade_from_full
void ui_start_fade_from_full(void);
// func_8010895C: exe/WWFNoMercyRecomp/src/main/native/native_rom_menus_pages.cpp -- Clean native C++ release_page_row_objects
void menu_release_page_row_objects(P<void> record);
// func_80108970: exe/WWFNoMercyRecomp/src/main/native/native_rom_wrestler_helpers.cpp -- Clean native C++ copy_slot_to_scene_cast
void wh_copy_slot_to_scene_cast(s32 entry, s32 slot, s32 flags);
// func_801089B0: exe/WWFNoMercyRecomp/src/main/native/native_rom_gfx_editor_ai.cpp -- Clean native C++ update_page_row_objects
s32 gea_update_page_row_objects(P<void> record, s32 flags);
// func_801089B4: exe/WWFNoMercyRecomp/src/main/native/native_rom_wrestler_helpers.cpp -- Clean native C++ slot_superstar_name
s32 wh_slot_superstar_name(s32 slot);
// func_801089E8: exe/WWFNoMercyRecomp/src/main/native/native_rom_menus_ai_fx_pfs.cpp -- Clean native C++ aim_entrance_camera_focus
void maf_aim_entrance_camera_focus(u32 target_code);
// func_80108A34: exe/WWFNoMercyRecomp/src/main/native/native_rom_ai_plans.cpp -- Clean native C++ ai_rope_run_step_count
s32 ai_rope_run_step_count(s32 out);
// func_80108A54: exe/WWFNoMercyRecomp/src/main/native/native_rom_leaf_utils.cpp -- Clean native C++ empty_80108A54
void util_empty_80108A54(void);
// func_80108A5C: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_large_a.cpp -- Clean native C++ editor_top_page_run
void gla_editor_top_page_run(s32 editor);
// func_80108B10: exe/WWFNoMercyRecomp/src/main/native/native_rom_menus_pages.cpp -- Clean native C++ start_menus
void menu_start_menus(void);
// func_80108B38: exe/WWFNoMercyRecomp/src/main/native/native_rom_hud_tiles_menus_ai.cpp -- Clean native C++ ai_plan_91_rope_dive_at_lying_target
void htm_ai_plan_91_rope_dive_at_lying_target(void);
// func_80108BB0: exe/WWFNoMercyRecomp/src/main/native/native_rom_menus_pages.cpp -- Clean native C++ free_menu_buffers
void menu_free_buffers(void);
// func_80108BF8: exe/WWFNoMercyRecomp/src/main/native/native_rom_menus_pages.cpp -- Clean native C++ row_draw_flags
s32 menu_row_draw_flags(s32 cursor, P<void> row, P<void> record, s32 flags);
// func_80108C54: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_combat_editor.cpp -- Clean native C++ run_menu_frame
s32 gce_run_menu_frame(void);
// func_80108CA8: exe/WWFNoMercyRecomp/src/main/native/native_rom_search_loops_save.cpp -- Clean native C++ entrant_entrance_song
s32 sls_entrant_entrance_song(s32 arg0);
// func_80108D8C: exe/WWFNoMercyRecomp/src/main/native/native_rom_camera.cpp -- Clean native C++ pick_unused_random_camera_shot
void cam_pick_unused_random_shot(void);
// func_80108E0C: exe/WWFNoMercyRecomp/src/main/native/native_rom_wrestler_helpers.cpp -- Clean native C++ cast_entry_from_slot
void wh_cast_entry_from_slot(s32 entry, s32 slot, s32 flags);
// func_80108E28: exe/WWFNoMercyRecomp/src/main/native/native_rom_menus_ai_fx_pfs.cpp -- Clean native C++ ai_plan_92_top_dive_at_lying_target
void maf_ai_plan_92_top_dive_at_lying_target(void);
// func_80108E28_ovl_b: exe/WWFNoMercyRecomp/src/main/native/native_rom_overlays_a.cpp -- Clean native C++ set_entrance_cast
void ovl_set_entrance_cast(s32 flags);
// func_80108FB0: exe/WWFNoMercyRecomp/src/main/native/native_rom_menus_widgets.cpp -- Clean native C++ set_scene_cast_entry
void mn_set_scene_cast_entry(s32 entry, s32 slot, s32 value, s32 flags);
// func_80108FEC: exe/WWFNoMercyRecomp/src/main/native/native_rom_ai.cpp -- Clean native C++ ai_plan_93_choose_again
void ai_plan_93_choose_again(void);
// func_80108FF4: exe/WWFNoMercyRecomp/src/main/native/native_rom_story_scheduler_draw.cpp -- Clean native C++ place_all_men_for_ring_intros
void ssd_place_all_men_for_ring_intros(s32 reset_phases);
// func_80109008: exe/WWFNoMercyRecomp/src/main/native/native_rom_ai_plans.cpp -- Clean native C++ ai_plan_94_l_at_man_in_corner
void ai_plan_94_l_at_man_in_corner(void);
// func_801090D4: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_ai_menus.cpp -- Clean native C++ ai_plan_95_guard_armed_target
void gam_ai_plan_95_guard_armed_target(void);
// func_801090DC: exe/WWFNoMercyRecomp/src/main/native/native_rom_menus_ai_fx_pfs.cpp -- Clean native C++ edit_kind_page_enter
void maf_edit_kind_page_enter(P<void> editor);
// func_80109174: exe/WWFNoMercyRecomp/src/main/native/native_rom_combat_ai_audio.cpp -- Clean native C++ step_entrance_stage_phases
void caa_step_entrance_stage_phases(void);
// func_801091F0_ovl_c: exe/WWFNoMercyRecomp/src/main/native/native_rom_overlays_b.cpp -- Clean native C++ menu_context
s32 ovl_menu_context(void);
// func_801091FC: exe/WWFNoMercyRecomp/src/main/native/native_rom_mem_str.cpp -- Clean native C++ clear_entrant_list
void util_clear_entrant_list(void);
// func_80109238_ovl_c: exe/WWFNoMercyRecomp/src/main/native/native_rom_overlays_a.cpp -- Clean native C++ reset_pick_extra
void ovl_reset_pick_extra(P<void> record);
// func_80109244: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_combat_editor.cpp -- Clean native C++ ai_plan_96_99_ground_move
void gce_ai_plan_96_99_ground_move(void);
// func_80109264: exe/WWFNoMercyRecomp/src/main/native/native_rom_engine_utils.cpp -- Clean native C++ clear_picks
void eng_clear_picks(void);
// func_801092CC: exe/WWFNoMercyRecomp/src/main/native/native_rom_engine_utils.cpp -- Clean native C++ clear_picks_after_first
void eng_clear_picks_after_first(void);
// func_80109324: exe/WWFNoMercyRecomp/src/main/native/native_rom_arena_widgets_anim.cpp -- Clean native C++ position_select_halves
void awa_position_select_halves(s32 sliding);
// func_80109418: exe/WWFNoMercyRecomp/src/main/native/native_entrances.cpp -- Full Entrances: Brood/Gangrel crimson-red lighting and Kane/Undertaker Lights-Up cue
void entrances_lighting(void);
// func_801094B8: exe/WWFNoMercyRecomp/src/main/native/native_rom_hud_flash_story.cpp -- Clean native C++ step_select_half_slide
void hfs_step_select_half_slide(void);
// func_8010955C: exe/WWFNoMercyRecomp/src/main/native/native_rom_menus_widgets.cpp -- Clean native C++ edit_kind_page_leave
void mn_edit_kind_page_leave(void);
// func_80109564: exe/WWFNoMercyRecomp/src/main/native/native_rom_clean_final_goto.cpp -- Clean native C++ edit_kind_page_run
void cfg_edit_kind_page_run(P<void> editor);
// func_80109650: exe/WWFNoMercyRecomp/src/main/native/native_rom_combat_ai_audio.cpp -- Clean native C++ ai_plan_100_l_at_rising_target
void caa_ai_plan_100_l_at_rising_target(void);
// func_8010972C: exe/WWFNoMercyRecomp/src/main/native/native_rom_quads_combat_save.cpp -- Clean native C++ start_select_half_slide
s32 qcs_start_select_half_slide(s32 page);
// func_801097A8: exe/WWFNoMercyRecomp/src/main/native/native_rom_menus_ai_fx_pfs.cpp -- Clean native C++ ai_plan_101_pick_up_weapon
void maf_ai_plan_101_pick_up_weapon(void);
// func_801097E8: exe/WWFNoMercyRecomp/src/main/native/native_rom_arena_widgets_anim.cpp -- Clean native C++ step_scroll_into_range
void awa_step_scroll_into_range(s32 lo, s32 hi, P<s16> pos, P<u16> speed);
// func_80109878: exe/WWFNoMercyRecomp/src/main/native/native_rom_cards_hud_sound.cpp -- Clean native C++ place_bracket_rows_at_scroll
void chs_place_bracket_rows_at_scroll(void);
// func_801098E0: exe/WWFNoMercyRecomp/src/main/native/native_rom_core_helpers.cpp -- Clean native C++ offset_by_entrant_count
s32 core_offset_by_entrant_count(s32 base);
// func_8010990C: exe/WWFNoMercyRecomp/src/main/native/native_rom_gfx_text_audio.cpp -- Clean native C++ pick_entrance_walk_path
void gta_pick_entrance_walk_path(void);
// func_80109928: exe/WWFNoMercyRecomp/src/main/native/native_rom_menus_pages.cpp -- Clean native C++ scroll_bracket_to_column
s32 menu_scroll_bracket_to_column(s32 column);
// func_80109980: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_combat_fx.cpp -- Clean native C++ ai_plan_102_whip_c_right
void gcf_ai_plan_102_whip_c_right(void);
// func_801099A4: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_combat_fx.cpp -- Clean native C++ scroll_bracket_to_match
s32 gcf_scroll_bracket_to_match(void);
// func_801099A8: exe/WWFNoMercyRecomp/src/main/native/native_rom_tournament_fx_save.cpp -- Clean native C++ pick_entrance_path_by_superstar
void tfs_pick_entrance_path_by_superstar(void);
// func_80109A34: exe/WWFNoMercyRecomp/src/main/native/native_rom_wrestler_anim.cpp -- Clean native C++ slot_teammate_is_set_partner
s32 wrs_slot_teammate_is_set_partner(s32 slot);
// func_80109AB8: exe/WWFNoMercyRecomp/src/main/native/native_rom_search_loops_save.cpp -- Clean native C++ match_winner_slot
s32 sls_match_winner_slot(void);
// func_80109B7C: exe/WWFNoMercyRecomp/src/main/native/native_rom_leaf_utils.cpp -- Clean native C++ always_zero_80109B7C
s32 util_always_zero_80109B7C(void);
// func_80109B84: exe/WWFNoMercyRecomp/src/main/native/native_rom_wrestler_anim.cpp -- Clean native C++ clear_scene_slots_80106438
void wrs_clear_scene_slots_80106438(void);
// func_80109BAC: exe/WWFNoMercyRecomp/src/main/native/native_rom_ai_menus_audio.cpp -- Clean native C++ reset_entrant_belt_flags
void ama_reset_entrant_belt_flags(void);
// func_80109BCC: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_wrestler_menus.cpp -- Clean native C++ ai_plan_103_whip_with_stick
void gwm_ai_plan_103_whip_with_stick(void);
// func_80109CDC: exe/WWFNoMercyRecomp/src/main/native/native_rom_quads_combat_save.cpp -- Clean native C++ set_entrant_belt_flags
void qcs_set_entrant_belt_flags(void);
// func_80109DA8: exe/WWFNoMercyRecomp/src/main/native/native_rom_arena_widgets_anim.cpp -- Clean native C++ show_entrance_caption
void awa_show_entrance_caption(void);
// func_80109EA8: exe/WWFNoMercyRecomp/src/main/native/native_rom_tournament_fx_save.cpp -- Clean native C++ map_move_query
u32 tfs_map_move_query(s32 id, s32 query, P<u16> table);
// func_80109EF8: exe/WWFNoMercyRecomp/src/main/native/native_rom_hud_flash_story.cpp -- Clean native C++ match_finish_code
s32 hfs_match_finish_code(s32 result);
// func_80109F08: exe/WWFNoMercyRecomp/src/main/native/native_rom_core_helpers.cpp -- Clean native C++ set_entrance_style
void core_set_entrance_style(void);
// func_80109F50: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_loops_combat.cpp -- Clean native C++ ai_plan_104_walk_along_apron
void glc_ai_plan_104_walk_along_apron(void);
// func_80109FF4: exe/WWFNoMercyRecomp/src/main/native/native_rom_engine_utils.cpp -- Clean native C++ fill_result_record
void eng_fill_result_record(P<void> record, s32 value);
// func_8010A05C: exe/WWFNoMercyRecomp/src/main/native/native_rom_weapons_rules.cpp -- Clean native C++ tournament_match_result
s32 wr_tournament_match_result(s32 match);
// func_8010A070: exe/WWFNoMercyRecomp/src/main/native/native_rom_misc_helpers.cpp -- Clean native C++ check_league_pair
s32 misc_check_league_pair(s32 a, u32 b);
// func_8010A0B4: exe/WWFNoMercyRecomp/src/main/native/native_rom_tournament_fx_save.cpp -- Clean native C++ set_league_pair_result
s32 tfs_set_league_pair_result(s32 a, u32 b, s32 result);
// func_8010A158: exe/WWFNoMercyRecomp/src/main/native/native_rom_save_story.cpp -- Clean native C++ save_return_screen
void save_return_screen(void);
// func_8010A19C: exe/WWFNoMercyRecomp/src/main/native/native_rom_story_scheduler_draw.cpp -- Clean native C++ award_title_after_match
s32 ssd_award_title_after_match(void);
// func_8010A1D0: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_wrestler_menus.cpp -- Clean native C++ ai_plan_105_109_running_attack
void gwm_ai_plan_105_109_running_attack(void);
// func_8010A2E8: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_loops_combat.cpp -- Clean native C++ screen_after_match
s32 glc_screen_after_match(void);
// func_8010A474: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_combat_editor.cpp -- Clean native C++ ai_plan_110_position_for_ground_move
void gce_ai_plan_110_position_for_ground_move(void);
// func_8010A7CC: exe/WWFNoMercyRecomp/src/main/native/native_rom_cards_hud_sound.cpp -- Clean native C++ advance_entrance_sequence
void chs_advance_entrance_sequence(s32 skip);
// func_8010A860: exe/WWFNoMercyRecomp/src/main/native/native_rom_bones_rules_combat.cpp -- Clean native C++ reset_entrance_sequence
void brc_reset_entrance_sequence(void);
// func_8010A894: exe/WWFNoMercyRecomp/src/main/native/native_rom_leaf_utils.cpp -- Clean native C++ empty_8010A894
void util_empty_8010A894(void);
// func_8010A89C: exe/WWFNoMercyRecomp/src/main/native/native_rom_cards_hud_sound.cpp -- Clean native C++ costume_taken
s32 chs_costume_taken(s32 id, u32 costume);
// func_8010A908: exe/WWFNoMercyRecomp/src/main/native/native_rom_gfx_text_audio.cpp -- Clean native C++ first_free_costume
s32 gta_first_free_costume(s32 id);
// func_8010A948: exe/WWFNoMercyRecomp/src/main/native/native_entrances.cpp -- Full Entrances: keep shot phase synced during sub-step 4 so stock spline shots don't fight the broadcast director
void entrances_camera_shots(void);
// func_8010A94C: exe/WWFNoMercyRecomp/src/main/native/native_rom_ai.cpp -- Clean native C++ ai_target_at_enemy_tag_corner
s32 ai_target_at_enemy_tag_corner(void);
// func_8010A960: exe/WWFNoMercyRecomp/src/main/native/native_rom_arena_widgets_anim.cpp -- Clean native C++ step_costume
s32 awa_step_costume(s32 id, s32 costume, s32 step);
// func_8010A9F4: exe/WWFNoMercyRecomp/src/main/native/native_rom_ai_plans.cpp -- Clean native C++ ai_plan_111_112_grapple_press
void ai_plan_111_112_grapple_press(void);
// func_8010AA5C: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_combat_fx.cpp -- Clean native C++ ai_plan_113_run
void gcf_ai_plan_113_run(void);
// func_8010ABA0: exe/WWFNoMercyRecomp/src/main/native/native_rom_core_helpers.cpp -- Clean native C++ count_picks
s32 core_count_picks(void);
// func_8010ABD8: exe/WWFNoMercyRecomp/src/main/native/native_rom_short_helpers.cpp -- Clean native C++ set_pick
void sh_set_pick(s32 i, s32 superstar, s32 costume);
// func_8010AC00: exe/WWFNoMercyRecomp/src/main/native/native_rom_controllers.cpp -- Clean native C++ set_pick_with_controller
void ctrl_set_pick_with_controller(s32 i, s32 superstar, s32 costume, s32 team);
// func_8010AC34: exe/WWFNoMercyRecomp/src/main/native/native_rom_short_helpers.cpp -- Clean native C++ store_pick
void sh_store_pick(s32 i, s32 superstar, s32 costume);
// func_8010AC3C: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_wrestler_menus.cpp -- Clean native C++ ai_plan_114_dodge_runner
void gwm_ai_plan_114_dodge_runner(void);
// func_8010AC5C: exe/WWFNoMercyRecomp/src/main/native/native_rom_misc_helpers.cpp -- Clean native C++ negate_pick
void misc_negate_pick(s32 i);
// func_8010AC6C: exe/WWFNoMercyRecomp/src/main/native/native_rom_menus_pages.cpp -- Clean native C++ edit_main_page_leave
s32 menu_edit_main_page_leave(void);
// func_8010AC98: exe/WWFNoMercyRecomp/src/main/native/native_rom_menus_widgets.cpp -- Clean native C++ pick_name
s32 mn_pick_name(s32 i);
// func_8010AC9C: exe/WWFNoMercyRecomp/src/main/native/native_rom_weapons_rules.cpp -- Clean native C++ send_match_kind_intro_code
void wr_send_match_kind_intro_code(s32 entrant);
// func_8010ACA0: exe/WWFNoMercyRecomp/src/main/native/native_rom_quads_combat_save.cpp -- Clean native C++ fade_out_editor_side_widgets
void qcs_fade_out_editor_side_widgets(void);
// func_8010ACD4: exe/WWFNoMercyRecomp/src/main/native/native_rom_menus_widgets.cpp -- Clean native C++ pick_short_name
s32 mn_pick_short_name(s32 i);
// func_8010AD10: exe/WWFNoMercyRecomp/src/main/native/native_rom_controllers.cpp -- Clean native C++ pick_controller
u32 ctrl_pick_controller(s32 i);
// func_8010AD20: exe/WWFNoMercyRecomp/src/main/native/native_rom_wrestler_anim.cpp -- Clean native C++ send_corner_intro_code
void wrs_send_corner_intro_code(s32 entrant);
// func_8010AD2C: exe/WWFNoMercyRecomp/src/main/native/native_rom_controllers.cpp -- Clean native C++ entry_controller
u32 ctrl_entry_controller(s32 i);
// func_8010AD64_ovl_c: exe/WWFNoMercyRecomp/src/main/native/native_rom_overlays_a.cpp -- Clean native C++ entrant_name_text
s32 ovl_entrant_name_text(s32 entrant);
// func_8010AD7C: exe/WWFNoMercyRecomp/src/main/native/native_rom_bones_rules_combat.cpp -- Clean native C++ send_match_rule_codes
s32 brc_send_match_rule_codes(void);
// func_8010ADC4: exe/WWFNoMercyRecomp/src/main/native/native_rom_short_helpers.cpp -- Clean native C++ pick_superstar
s32 sh_pick_superstar(u32 i);
// func_8010ADF4: exe/WWFNoMercyRecomp/src/main/native/native_rom_menus_widgets.cpp -- Clean native C++ pick_costume
u32 mn_pick_costume(u32 i);
// func_8010AE24: exe/WWFNoMercyRecomp/src/main/native/native_rom_leaf_utils.cpp -- Clean native C++ entrant_superstar
s32 util_entrant_superstar(s32 slot);
// func_8010AE24_ovl_d: exe/WWFNoMercyRecomp/src/main/native/native_rom_overlays_a.cpp -- Clean native C++ edit_main_page_run
void ovl_edit_main_page_run(P<void> editor);
// func_8010AE38: exe/WWFNoMercyRecomp/src/main/native/native_rom_weapons_rules.cpp -- Clean native C++ match_slot_costume_menus
s32 wr_match_slot_costume_menus(s32 slot);
// func_8010AE4C: exe/WWFNoMercyRecomp/src/main/native/native_rom_menus_widgets.cpp -- Clean native C++ entrant_name
s32 mn_entrant_name(s32 slot);
// func_8010AE7C: exe/WWFNoMercyRecomp/src/main/native/native_rom_camera.cpp -- Clean native C++ start_entrance_end_camera
void cam_start_entrance_end(s32 page);
// func_8010AE88: exe/WWFNoMercyRecomp/src/main/native/native_rom_menus_widgets.cpp -- Clean native C++ entrant_short_name
s32 mn_entrant_short_name(s32 slot);
// func_8010AEC4: exe/WWFNoMercyRecomp/src/main/native/native_rom_controllers.cpp -- Clean native C++ entrant_controller
s32 ctrl_entrant_controller(s32 slot);
// func_8010AED8: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_loops_combat.cpp -- Clean native C++ slot_win_or_loss
s32 glc_slot_win_or_loss(u32 slot);
// func_8010AEDC: exe/WWFNoMercyRecomp/src/main/native/native_rom_gfx_editor_ai.cpp -- Clean native C++ ai_plan_115_strike_man_going_over
void gea_ai_plan_115_strike_man_going_over(void);
// func_8010AEE4: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_ai_menus.cpp -- Clean native C++ set_up_after_match_screen
void gam_set_up_after_match_screen(void);
// func_8010AFD4: exe/WWFNoMercyRecomp/src/main/native/native_rom_arena_widgets_anim.cpp -- Clean native C++ step_to_filled_slot
u32 awa_step_to_filled_slot(u32 slot, s32 dir);
// func_8010B004: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_combat_fx.cpp -- Clean native C++ ai_plan_116_run_over_lying_target
void gcf_ai_plan_116_run_over_lying_target(void);
// func_8010B05C: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_ai_menus.cpp -- Clean native C++ find_title_match_winner
s32 gam_find_title_match_winner(void);
// func_8010B130: exe/WWFNoMercyRecomp/src/main/native/native_rom_tournament_fx_save.cpp -- Clean native C++ show_winner_names
void tfs_show_winner_names(s32 cast_flags, s32 highlight);
// func_8010B1C4: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_combat_editor.cpp -- Clean native C++ ai_plan_117_after_whip
void gce_ai_plan_117_after_whip(void);
// func_8010B1C8: exe/WWFNoMercyRecomp/src/main/native/native_rom_cards_hud_sound.cpp -- Clean native C++ first_pick_of_team
s32 chs_first_pick_of_team(s32 pick);
// func_8010B254_ovl_c: exe/WWFNoMercyRecomp/src/main/native/native_rom_overlays_b.cpp -- Clean native C++ set_scene_cast_superstar
s32 ovl_set_scene_cast_superstar(s32 actor, s32 superstar, s32 flags, s32 mode);
// func_8010B298: exe/WWFNoMercyRecomp/src/main/native/native_rom_ai_menus_audio.cpp -- Clean native C++ run_after_match_screen
s32 ama_run_after_match_screen(void);
// func_8010B428_ovl_c: exe/WWFNoMercyRecomp/src/main/native/native_rom_overlays_a.cpp -- Clean native C++ set_scene_cast_from_pick
void ovl_set_scene_cast_from_pick(s32 actor, s32 pick, s32 flags, s32 mode);
// func_8010B454: exe/WWFNoMercyRecomp/src/main/native/native_rom_story_scheduler_draw.cpp -- Clean native C++ finish_after_match_screen
s32 ssd_finish_after_match_screen(void);
// func_8010B468_ovl_c: exe/WWFNoMercyRecomp/src/main/native/native_rom_overlays_b.cpp -- Clean native C++ set_scene_cast_from_match_slot
s32 ovl_set_scene_cast_from_match_slot(s32 actor, s32 slot, s32 flags, s32 mode);
// func_8010B4A0: exe/WWFNoMercyRecomp/src/main/native/native_rom_pfs_menus_combat.cpp -- Clean native C++ swap_picks
void pmc_swap_picks(s32 a, s32 b);
// func_8010B544: exe/WWFNoMercyRecomp/src/main/native/native_rom_clean_final_goto.cpp -- Clean native C++ ai_plan_118_climb_in
void cfg_ai_plan_118_climb_in(void);
// func_8010B5A8: exe/WWFNoMercyRecomp/src/main/native/native_rom_save_story.cpp -- Clean native C++ clear_screen_history
void save_clear_screen_history(void);
// func_8010B5BC: exe/WWFNoMercyRecomp/src/main/native/native_crowd.cpp -- the WWE '13 crowd: a man's entrance (his song's start) as his crowd level; the original first, unchanged
void crowd_entrance_music(void);
// func_8010B5D4: exe/WWFNoMercyRecomp/src/main/native/native_rom_save_story.cpp -- Clean native C++ push_screen_history
void save_push_screen_history(s32 screen, s32 cursor);
// func_8010B63C: exe/WWFNoMercyRecomp/src/main/native/native_rom_menus_widgets.cpp -- Clean native C++ previous_screen
u32 mn_previous_screen(s32 back);
// func_8010B690: exe/WWFNoMercyRecomp/src/main/native/native_rom_clean_final_goto.cpp -- Clean native C++ appearance_page_enter
void cfg_appearance_page_enter(P<void> editor);
// func_8010B6A4: exe/WWFNoMercyRecomp/src/main/native/native_rom_bones_rules_combat.cpp -- Clean native C++ set_entrance_flag_80104CFC
void brc_set_entrance_flag_80104CFC(void);
// func_8010B6F0: exe/WWFNoMercyRecomp/src/main/native/native_rom_arena_widgets_anim.cpp -- Clean native C++ step_keyframe_track
s32 awa_step_keyframe_track(void);
// func_8010B778: exe/WWFNoMercyRecomp/src/main/native/native_entrance.cpp -- the entrance player's frame: our own copy, the close scene built only for an entrance without a stage in the arena (the close shot's frame placed on its stage instead)
void run_entrance_step(s32 entrance_step);
// func_8010B8B0: exe/WWFNoMercyRecomp/src/main/native/native_rom_ai.cpp -- Clean native C++ ai_plan_119_steer_run
void ai_plan_119_steer_run(void);
// func_8010B8F8: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_combat_editor.cpp -- Clean native C++ ai_plan_120_steer_in_grapple
void gce_ai_plan_120_steer_in_grapple(void);
// func_8010BCC4: exe/WWFNoMercyRecomp/src/main/native/native_rom_gfx_editor_ai.cpp -- Clean native C++ ai_plan_121_122_run_at_cage_wall
void gea_ai_plan_121_122_run_at_cage_wall(void);
// func_8010BDF0: exe/WWFNoMercyRecomp/src/main/native/native_rom_gfx_text_audio.cpp -- Clean native C++ split_entrant_by_team
s32 gta_split_entrant_by_team(s32 n);
// func_8010BE00: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_ai_menus.cpp -- Clean native C++ ai_plan_123_to_cage_wall
void gam_ai_plan_123_to_cage_wall(void);
// func_8010BE34: exe/WWFNoMercyRecomp/src/main/native/native_menus.cpp -- menus: LEFT / RIGHT on a setting row change its value
u32 menus_move_cursor(P<void> menu, s32 direction);
// func_8010BF14: exe/WWFNoMercyRecomp/src/main/native/native_rom_core_helpers.cpp -- Clean native C++ superstar_picked_four_times
s32 core_superstar_picked_four_times(s32 id);
// func_8010BFC8: exe/WWFNoMercyRecomp/src/main/native/native_rom_menus_ai_fx_pfs.cpp -- Clean native C++ ai_plan_124_125_126_hold_up_or_down
void maf_ai_plan_124_125_126_hold_up_or_down(void);
// func_8010C188: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_wrestler_menus.cpp -- Clean native C++ ai_plan_127_128_129_climb_onto_cage
void gwm_ai_plan_127_128_129_climb_onto_cage(void);
// func_8010C400: exe/WWFNoMercyRecomp/src/main/native/native_rom_menus_pages.cpp -- Clean native C++ appearance_page_leave
s32 menu_appearance_page_leave(void);
// func_8010C434: exe/WWFNoMercyRecomp/src/main/native/native_rom_ai.cpp -- Clean native C++ ai_plan_130_c_up_with_down
void ai_plan_130_c_up_with_down(void);
// func_8010C450: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_large_b.cpp -- Clean native C++ appearance_page_run
void glb_appearance_page_run(s32 editor);
// func_8010C48C: exe/WWFNoMercyRecomp/src/main/native/native_rom_ai_plans.cpp -- Clean native C++ ai_plan_131_guard_while_close
void ai_plan_131_guard_while_close(void);
// func_8010C51C: exe/WWFNoMercyRecomp/src/main/native/native_rom_ai_plans.cpp -- Clean native C++ ai_plan_132_strike_from_cage_wall
void ai_plan_132_strike_from_cage_wall(void);
// func_8010C58C: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_combat_editor.cpp -- Clean native C++ ai_plan_133_take_ladder
void gce_ai_plan_133_take_ladder(void);
// func_8010C71C: exe/WWFNoMercyRecomp/src/main/native/native_rom_audio_gfx_menus.cpp -- Clean native C++ scroll_menu_window
void agm_scroll_menu_window(P<void> menu, s32 row);
// func_8010C85C: exe/WWFNoMercyRecomp/src/main/native/native_rom_wrestler_anim.cpp -- Clean native C++ release_stale_screen_39_slots
void wrs_release_stale_screen_39_slots(void);
// func_8010C8D4: exe/WWFNoMercyRecomp/src/main/native/native_rom_menus_pages.cpp -- Clean native C++ clear_screen_39_slot
void menu_clear_screen_39_slot(P<void> slot, s32 i);
// func_8010C928: exe/WWFNoMercyRecomp/src/main/native/native_rom_menus_ai_fx_pfs.cpp -- Clean native C++ finish_select_and_pick_next_screen
s32 maf_finish_select_and_pick_next_screen(void);
// func_8010C9D8: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_combat_fx.cpp -- Clean native C++ ai_plan_134_place_ladder
void gcf_ai_plan_134_place_ladder(void);
// func_8010CAFC: exe/WWFNoMercyRecomp/src/main/native/native_rom_weapons_rules.cpp -- Clean native C++ match_slot_superstar
s32 wr_match_slot_superstar(s32 slot);
// func_8010CB10: exe/WWFNoMercyRecomp/src/main/native/native_rom_weapons_rules.cpp -- Clean native C++ match_slot_costume
s32 wr_match_slot_costume(s32 slot);
// func_8010CB24: exe/WWFNoMercyRecomp/src/main/native/native_rom_menus_widgets.cpp -- Clean native C++ entrant_superstar_name
s32 mn_entrant_superstar_name(s32 slot);
// func_8010CB60: exe/WWFNoMercyRecomp/src/main/native/native_rom_misc_helpers.cpp -- Clean native C++ write_with_text
void misc_write_with_text(s32 out, s32 partner_name);
// func_8010CBA0: exe/WWFNoMercyRecomp/src/main/native/native_rom_engine_utils.cpp -- Clean native C++ with_text_texture
s32 eng_with_text_texture(P<u8> partner_name);
// func_8010CC0C: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_large_c.cpp -- Clean native C++ ai_plan_135_climb_ladder
void glc2_ai_plan_135_climb_ladder(void);
// func_8010CC10: exe/WWFNoMercyRecomp/src/main/native/native_rom_hud_ui.cpp -- Clean native C++ scene_text_string
s32 ui_scene_text_string(s32 index);
// func_8010CC24: exe/WWFNoMercyRecomp/src/main/native/native_rom_combat_ai_audio.cpp -- Clean native C++ apply_remembered_match_settings
void caa_apply_remembered_match_settings(void);
// func_8010CCC8: exe/WWFNoMercyRecomp/src/main/native/native_rom_hud_ui.cpp -- Clean native C++ load_story_text_bank
void ui_load_story_text_bank(s32 championship);
// func_8010CD18: exe/WWFNoMercyRecomp/src/main/native/native_rom_audio_gfx_menus.cpp -- Clean native C++ pick_victory_scene
s32 agm_pick_victory_scene(void);
// func_8010CD78: exe/WWFNoMercyRecomp/src/main/native/native_rom_quads_combat_save.cpp -- Clean native C++ show_page_box
void qcs_show_page_box(s32 show);
// func_8010CE3C: exe/WWFNoMercyRecomp/src/main/native/native_rom_hud_ui.cpp -- Clean native C++ step_fade_down_b
void ui_step_fade_down_b(void);
// func_8010CE80: exe/WWFNoMercyRecomp/src/main/native/native_rom_hud_ui.cpp -- Clean native C++ start_fade_from_full_b
void ui_start_fade_from_full_b(void);
// func_8010CE9C: exe/WWFNoMercyRecomp/src/main/native/native_entrance.cpp -- shifts story place 6 actor/target marks (x, z) into the full-arena stage frame (leaving y = 0 for ground lift)
void scene_put_slot_on_mark(s32 slot, s32 mark);
// func_8010CED4: exe/WWFNoMercyRecomp/src/main/native/native_rom_clean_final_goto.cpp -- Clean native C++ move_categories_page_enter
void cfg_move_categories_page_enter(P<void> editor);
// func_8010CF04: exe/WWFNoMercyRecomp/src/main/native/native_rom_save_story.cpp -- Clean native C++ set_belt_carrier
s32 save_set_belt_carrier(s32 id, s32 costume, s32 entry, s32 belt);
// func_8010CFA8: exe/WWFNoMercyRecomp/src/main/native/native_rom_combat_ai_audio.cpp -- Clean native C++ start_scene_entrance
void caa_start_scene_entrance(s32 actor, s32 flags);
// func_8010D29C: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_combat_editor.cpp -- Clean native C++ run_scene_commands
s32 gce_run_scene_commands(s32 position);
// func_8010D3B0: exe/WWFNoMercyRecomp/src/main/native/native_rom_tournament_fx_save.cpp -- Clean native C++ match_kind_text_id
s32 tfs_match_kind_text_id(void);
// func_8010D57C: exe/WWFNoMercyRecomp/src/main/native/native_rom_menus_ai_fx_pfs.cpp -- Clean native C++ ai_plan_136_climb_ladder_striking
void maf_ai_plan_136_climb_ladder_striking(void);
// func_8010D6F0: exe/WWFNoMercyRecomp/src/main/native/native_rom_ai.cpp -- Clean native C++ ai_plan_137_choose_again
void ai_plan_137_choose_again(void);
// func_8010D70C: exe/WWFNoMercyRecomp/src/main/native/native_rom_clean_final_goto.cpp -- Clean native C++ ai_plan_138_climb_ladder_for_prize
void cfg_ai_plan_138_climb_ladder_for_prize(void);
// func_8010D76C: exe/WWFNoMercyRecomp/src/main/native/native_rom_menus_pages.cpp -- Clean native C++ move_categories_page_leave
void menu_move_categories_page_leave(P<void> editor);
// func_8010D7BC: exe/WWFNoMercyRecomp/src/main/native/native_rom_clean_final_goto.cpp -- Clean native C++ move_categories_page_run
void cfg_move_categories_page_run(s32 editor);
// func_8010D874: exe/WWFNoMercyRecomp/src/main/native/native_rom_menus_ai_fx_pfs.cpp -- Clean native C++ reset_remembered_choices
void maf_reset_remembered_choices(s32 which);
// func_8010D93C: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_large_a.cpp -- Clean native C++ ai_plan_139_attack_man_on_ladder
void gla_ai_plan_139_attack_man_on_ladder(void);
// func_8010D97C: exe/WWFNoMercyRecomp/src/main/native/native_rom_camera.cpp -- Clean native C++ anim_camera_height_offset
s32 cam_anim_height_offset(s32 anim);
// func_8010D9A4: exe/WWFNoMercyRecomp/src/main/native/native_rom_ai_menus_audio.cpp -- Clean native C++ frame_scene_shot
void ama_frame_scene_shot(void);
// func_8010DB64: exe/WWFNoMercyRecomp/src/main/native/native_rom_audio_gfx_menus.cpp -- Clean native C++ show_scene_cast
void agm_show_scene_cast(void);
// func_8010DC70: exe/WWFNoMercyRecomp/src/main/native/native_entrance.cpp -- story scenes on place 6 (10..19) remap onto the full arena's stage (0..9) and activate the stage frame; backstage/ring/intro stay unchanged
s32 scene_set_stage(s32 scene);
// func_8010DC80: exe/WWFNoMercyRecomp/src/main/native/native_rom_hud_tiles_menus_ai.cpp -- Clean native C++ build_fighting_style_rows
void htm_build_fighting_style_rows(s32 editor_state, s32 arg1, s32 arg2);
// func_8010DDCC: exe/WWFNoMercyRecomp/src/main/native/native_rom_search_loops_save.cpp -- Clean native C++ set_shown_scene_text
void sls_set_shown_scene_text(void);
// func_8010DE5C: exe/WWFNoMercyRecomp/src/main/native/native_rom_camera.cpp -- Clean native C++ update_scene_view
void cam_update_scene_view(void);
// func_8010DEB0: exe/WWFNoMercyRecomp/src/main/native/native_rom_hud_flash_story.cpp -- Clean native C++ scene_fade_for_next_place
s32 hfs_scene_fade_for_next_place(s32 position);
// func_8010DED4: exe/WWFNoMercyRecomp/src/main/native/native_rom_ai.cpp -- Clean native C++ ai_unreferenced_plan_reset_a
void ai_unreferenced_plan_reset_a(void);
// func_8010DEF0: exe/WWFNoMercyRecomp/src/main/native/native_rom_clean_final_goto.cpp -- Clean native C++ ai_unreferenced_fetch_weapon_step
void cfg_ai_unreferenced_fetch_weapon_step(void);
// func_8010DF98: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_combat_editor.cpp -- Clean native C++ wait_scene_command
s32 gce_wait_scene_command(s32 skippable);
// func_8010E208: exe/WWFNoMercyRecomp/src/main/native/native_rom_clean_final_goto.cpp -- Clean native C++ fighting_style_page_enter
void cfg_fighting_style_page_enter(P<void> editor);
// func_8010E250: exe/WWFNoMercyRecomp/src/main/native/native_rom_ai.cpp -- Clean native C++ ai_unreferenced_plan_reset_b
void ai_unreferenced_plan_reset_b(void);
// func_8010E26C: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_loops_combat.cpp -- Clean native C++ ai_unreferenced_go_to_ally_step
void glc_ai_unreferenced_go_to_ally_step(void);
// func_8010E3F4: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_ai_menus.cpp -- Clean native C++ ai_unreferenced_go_to_next_man_step
void gam_ai_unreferenced_go_to_next_man_step(void);
// func_8010E550: exe/WWFNoMercyRecomp/src/main/native/native_rom_pfs_menus_combat.cpp -- Clean native C++ wrestler_state_2_round_apron_corner
void pmc_wrestler_state_2_round_apron_corner(P<void> step);
// func_8010E5C8: exe/WWFNoMercyRecomp/src/main/native/native_rom_audio_gfx_menus.cpp -- Clean native C++ wrestler_state_58_r_at_man_in_corner
void agm_wrestler_state_58_r_at_man_in_corner(P<void> step);
// func_8010E604: exe/WWFNoMercyRecomp/src/main/native/native_rom_engine_utils.cpp -- Clean native C++ play_scene_music
void eng_play_scene_music(void);
// func_8010E648: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_large_a.cpp -- Clean native C++ play_scene_script
void gla_play_scene_script(s32 arg0);
// func_8010E660: exe/WWFNoMercyRecomp/src/main/native/native_rom_bones_rules_combat.cpp -- Clean native C++ wrestler_state_59_61_65_man_in_corner_answer
void brc_wrestler_state_59_61_65_man_in_corner_answer(P<void> step);
// func_8010E6D0: exe/WWFNoMercyRecomp/src/main/native/native_rom_audio_gfx_menus.cpp -- Clean native C++ wrestler_state_60_l_at_man_in_corner
void agm_wrestler_state_60_l_at_man_in_corner(P<void> step);
// func_8010E768: exe/WWFNoMercyRecomp/src/main/native/native_rom_pfs_menus_combat.cpp -- Clean native C++ wrestler_state_62_seat_man_in_corner
void pmc_wrestler_state_62_seat_man_in_corner(P<void> step);
// func_8010E7F4: exe/WWFNoMercyRecomp/src/main/native/native_rom_combat_ai_audio.cpp -- Clean native C++ wrestler_state_63_being_seated_in_corner
void caa_wrestler_state_63_being_seated_in_corner(P<void> step);
// func_8010E928: exe/WWFNoMercyRecomp/src/main/native/native_rom_pfs_menus_combat.cpp -- Clean native C++ wrestler_state_64_at_man_seated_in_corner
void pmc_wrestler_state_64_at_man_seated_in_corner(P<void> step);
// func_8010E9AC: exe/WWFNoMercyRecomp/src/main/native/native_rom_wrestler_helpers.cpp -- Clean native C++ wrestler_state_22_crash_by_ring_post
void wh_state_22_crash_by_ring_post(P<void> step);
// func_8010E9E8: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_wrestler_menus.cpp -- Clean native C++ wrestler_state_24_in_corner
void gwm_wrestler_state_24_in_corner(P<void> step, s32 arg3);
// func_8010EC30: exe/WWFNoMercyRecomp/src/main/native/native_rom_quads_combat_save.cpp -- Clean native C++ fighting_style_page_leave
void qcs_fighting_style_page_leave(void);
// func_8010EC90: exe/WWFNoMercyRecomp/src/main/native/native_rom_hud_flash_story.cpp -- Clean native C++ wrestler_state_25_corner_bump
void hfs_wrestler_state_25_corner_bump(P<void> step);
// func_8010ECC4: exe/WWFNoMercyRecomp/src/main/native/native_rom_clean_final_goto.cpp -- Clean native C++ fighting_style_page_run
void cfg_fighting_style_page_run(s32 editor);
// func_8010ED30: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_combat_fx.cpp -- Clean native C++ wrestler_state_52_seated_in_corner
void gcf_wrestler_state_52_seated_in_corner(P<void> step, s32 arg3);
// func_8010EEE8: exe/WWFNoMercyRecomp/src/main/native/native_rom_bones_rules_combat.cpp -- Clean native C++ place_at_fixed_spot
s32 brc_place_at_fixed_spot(P<void> wrestler, s32 spot, s32 set_facing);
// func_8010EF20: exe/WWFNoMercyRecomp/src/main/native/native_rom_engine_utils.cpp -- Clean native C++ atan2_or_default
s32 eng_atan2_or_default(s32 fallback, s32 across, s32 along);
// func_8010EF5C: exe/WWFNoMercyRecomp/src/main/native/native_entrance.cpp -- a scene path's point: the close shot's frame's own copy of the paths during a full-arena close shot, else the game's
s32 scene_path_point(s32 path, s32 point);
// func_8010EF7C: exe/WWFNoMercyRecomp/src/main/native/native_entrances.cpp -- Full Entrances: native multi-corner turnbuckle path low flags (paths 10/11/12)
s32 entrances_path_low_flags(s32 path, s32 point);
// func_8010EFA0: exe/WWFNoMercyRecomp/src/main/native/native_entrances.cpp -- Full Entrances: native multi-corner turnbuckle path high flags (paths 10/11/12)
s32 entrances_path_high_flags(s32 path, s32 point);
// func_8010EFB0: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_large_a.cpp -- Clean native C++ wrestler_state_3_running
void gla_wrestler_state_3_running(P<void> step);
// func_8010EFC4: exe/WWFNoMercyRecomp/src/main/native/native_entrances.cpp -- Full Entrances: native multi-corner paths (10/11/12) and continuous stage->ramp hand-off coordinates on point 0
s32 entrances_read_path_point(s32 path, s32 point, P<void> out);
// func_8010F058: exe/WWFNoMercyRecomp/src/main/native/native_rom_math.cpp -- Clean native C++ turn_angle_toward_by
s32 math_turn_angle_toward_by(s32 angle, s32 target, s32 step);
// func_8010F0A4: exe/WWFNoMercyRecomp/src/main/native/native_entrances.cpp -- Full Entrances: per-walk-anim speed scaling and tag-team/valet paired ramp spacing
s32 entrances_step_path(s32 actor);
// func_8010F170: exe/WWFNoMercyRecomp/src/main/native/native_rom_controllers.cpp -- Clean native C++ winner_slot_controller
s32 ctrl_winner_slot_controller(void);
// func_8010F194: exe/WWFNoMercyRecomp/src/main/native/native_rom_controllers.cpp -- Clean native C++ set_menu_input_controller
void ctrl_set_menu_input_controller(void);
// func_8010F2E4: exe/WWFNoMercyRecomp/src/main/native/native_rom_hud_flash_story.cpp -- Clean native C++ winner_entrance_song
s32 hfs_winner_entrance_song(void);
// func_8010F3FC: exe/WWFNoMercyRecomp/src/main/native/native_rom_ai_menus_audio.cpp -- Clean native C++ play_menu_screen_music
void ama_play_menu_screen_music(void);
// func_8010F478: exe/WWFNoMercyRecomp/src/main/native/native_rom_clean_final_goto.cpp -- Clean native C++ parameters_page_enter
void cfg_parameters_page_enter(P<void> editor);
// func_8010F558: exe/WWFNoMercyRecomp/src/main/native/native_rom_engine_utils.cpp -- Clean native C++ step_result_reveal_progress
s32 eng_step_result_reveal_progress(s32 hold);
// func_8010F570: exe/WWFNoMercyRecomp/src/main/native/native_rom_wrestler_helpers.cpp -- Clean native C++ place_actor_at_wrestler
void wh_place_actor_at_wrestler(s32 actor, s32 mode);
// func_8010F5A0: exe/WWFNoMercyRecomp/src/main/native/native_rom_pfs_menus_combat.cpp -- Clean native C++ apply_league_match_result
u32 pmc_apply_league_match_result(P<void> match);
// func_8010F5C0: exe/WWFNoMercyRecomp/src/main/native/native_rom_gfx_text_audio.cpp -- Clean native C++ place_actor_on_mark
void gta_place_actor_on_mark(s32 actor, s32 mode);
// func_8010F624: exe/WWFNoMercyRecomp/src/main/native/native_teams.cpp -- team matches (>3 a side) spare own waiting teammates on the apron during rope rebound natively (replaces RECOMP_HOOK func_8010F624)
void teams_rope_rebound(P<void> step);
// func_8010F688: exe/WWFNoMercyRecomp/src/main/native/native_rom_wrestler_helpers.cpp -- Clean native C++ copy_pick_extras_to_slot
void wh_copy_pick_extras_to_slot(s32 pick, s32 slot);
// func_8010F6CC: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_ai_menus.cpp -- Clean native C++ apply_two_sides_match_result
s32 gam_apply_two_sides_match_result(P<void> match);
// func_8010F6EC: exe/WWFNoMercyRecomp/src/main/native/native_rom_arena_widgets_anim.cpp -- Clean native C++ move_entrance_actor_by_mode
void awa_move_entrance_actor_by_mode(s32 actor);
// func_8010F794: exe/WWFNoMercyRecomp/src/main/native/native_entrances.cpp -- Full Entrances: 4/2/1-corner turnbuckle taunts, agile slide-in, tag partner fixes, Kane ringpost fire & Lights-Up
void entrances_actor_phases(s32 actor, P<void> record);
// func_8010F900: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_combat_fx.cpp -- Clean native C++ apply_ranking_match_result
s32 gcf_apply_ranking_match_result(void);
// func_8010FB2C: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_combat_fx.cpp -- Clean native C++ wrestler_state_5_running_collision
void gcf_wrestler_state_5_running_collision(P<void> step);
// func_8010FBE4: exe/WWFNoMercyRecomp/src/main/native/native_rom_ai_menus_audio.cpp -- Clean native C++ bracket_advance_line_points
s32 ama_bracket_advance_line_points(P<void> points, s32 arg3);
// func_8010FCB4: exe/WWFNoMercyRecomp/src/main/native/native_rom_core_helpers.cpp -- Clean native C++ finish_actor_model_load
void core_finish_actor_model_load(s32 actor);
// func_8010FCDC: exe/WWFNoMercyRecomp/src/main/native/native_rom_pfs_menus_combat.cpp -- Clean native C++ wrestler_state_6_running_roll
void pmc_wrestler_state_6_running_roll(P<void> step);
// func_8010FD18: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_wrestler_menus.cpp -- Clean native C++ update_entrance_actor
void gwm_update_entrance_actor(s32 actor, s32 superstar, s32 costume);
// func_8010FD48: exe/WWFNoMercyRecomp/src/main/native/native_rom_hud_flash_story.cpp -- Clean native C++ move_bracket_marker_along_line
void hfs_move_bracket_marker_along_line(P<void> line);
// func_8010FD74: exe/WWFNoMercyRecomp/src/main/native/native_rom_hud_tiles_menus_ai.cpp -- Clean native C++ wrestler_state_165_turn_into_run
void htm_wrestler_state_165_turn_into_run(P<void> step);
// func_8010FE8C: exe/WWFNoMercyRecomp/src/main/native/native_rom_combat_ai_audio.cpp -- Clean native C++ advance_bracket_winner
s32 caa_advance_bracket_winner(P<void> match, s32 arg2, s32 arg3);
// func_8010FE8C_ovl_d: exe/WWFNoMercyRecomp/src/main/native/native_rom_overlays_a.cpp -- Clean native C++ parameters_page_leave
s32 ovl_parameters_page_leave(void);
// func_8010FEFC: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_large_d.cpp -- Clean native C++ parameter_points_page_run
void gld_parameter_points_page_run(s32 editor);
// func_8010FF78: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_combat_editor.cpp -- Clean native C++ choose_run_heading
s32 gce_choose_run_heading(P<void> step, P<s32> heading_out);
// func_801100B4_ovl_c: exe/WWFNoMercyRecomp/src/main/native/native_rom_overlays_b.cpp -- Clean native C++ put_winner_in_first_slots
void ovl_put_winner_in_first_slots(s32 entrant);
// func_80110200: exe/WWFNoMercyRecomp/src/main/native/native_rom_hud_flash_story.cpp -- Clean native C++ place_other_entrance_actors
void hfs_place_other_entrance_actors(s32 first);
// func_80110254: exe/WWFNoMercyRecomp/src/main/native/native_rom_combat_ai_audio.cpp -- Clean native C++ advance_tournament_after_result
void caa_advance_tournament_after_result(void);
// func_80110308: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_loops_combat.cpp -- Clean native C++ reached_rope_side_facing
s32 glc_reached_rope_side_facing(P<void> wrestler);
// func_80110340: exe/WWFNoMercyRecomp/src/main/native/native_rom_engine_utils.cpp -- Clean native C++ load_actor_looks_b
void eng_load_actor_looks_b(P<void> record);
// func_80110398: exe/WWFNoMercyRecomp/src/main/native/native_rom_story_scheduler_draw.cpp -- Clean native C++ set_intro_actor_carried_items
void ssd_set_intro_actor_carried_items(s32 actor);
// func_80110410: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_combat_fx.cpp -- Clean native C++ try_running_action
s32 gcf_try_running_action(P<void> step);
// func_801104A0: exe/WWFNoMercyRecomp/src/main/native/native_rom_gfx_text_audio.cpp -- Clean native C++ show_text_read_page_turn
s32 gta_show_text_read_page_turn(s32 text, s32 side);
// func_801104E8: exe/WWFNoMercyRecomp/src/main/native/native_rom_audio_gfx_menus.cpp -- Clean native C++ update_intro_actors
void agm_update_intro_actors(void);
// func_80110504: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_combat_fx.cpp -- Clean native C++ menu_row_step_allowed
s32 gcf_menu_row_step_allowed(P<void> row);
// func_80110620: exe/WWFNoMercyRecomp/src/main/native/native_rom_bones_rules_combat.cpp -- Clean native C++ touch_picture_cache_slot
void brc_touch_picture_cache_slot(s32 slot, s32 large);
// func_80110698: exe/WWFNoMercyRecomp/src/main/native/native_rom_ai_menus_audio.cpp -- Clean native C++ cached_picture_file
s32 ama_cached_picture_file(s32 file, s32 large);
// func_801106C4: exe/WWFNoMercyRecomp/src/main/native/native_rom_ai_menus_audio.cpp -- Clean native C++ step_profile_number_field
s32 ama_step_profile_number_field(s32 value, s32 field, s32 clamp);
// func_80110788: exe/WWFNoMercyRecomp/src/main/native/native_menus.cpp -- menus: a kind's page to open and mode to ask for, then the game's own flow
s32 menus_confirm_match_setup(P<void> record, s32 pressed);
// func_80110880: exe/WWFNoMercyRecomp/src/main/native/native_rom_bones_rules_combat.cpp -- Clean native C++ whipped_corner_counter_input
s32 brc_whipped_corner_counter_input(P<void> runner, P<void> whipper, s32 buttons);
// func_801108A8: exe/WWFNoMercyRecomp/src/main/native/native_rom_engine_utils.cpp -- Clean native C++ picture_file_palette_and_pixels
s32 eng_picture_file_palette_and_pixels(s32 file, s32 pixels, s32 palette);
// func_801108F8: exe/WWFNoMercyRecomp/src/main/native/native_rom_hud_tiles_menus_ai.cpp -- Clean native C++ load_picture_file_texture
s32 htm_load_picture_file_texture(P<P<void>> dl, s32 file);
// func_801109D8: exe/WWFNoMercyRecomp/src/main/native/native_rom_bones_rules_combat.cpp -- Clean native C++ try_running_ground_strike
s32 brc_try_running_ground_strike(P<void> step);
// func_80110A90: exe/WWFNoMercyRecomp/src/main/native/native_rom_gfx_editor_ai.cpp -- Clean native C++ try_running_through_ropes
s32 gea_try_running_through_ropes(P<void> step, s32 heading);
// func_80110C20: exe/WWFNoMercyRecomp/src/main/native/native_menus.cpp -- menus: A / Start on a setting row changes its value
s32 menus_confirm_item(s32 arg0, P<void> menu_row);
// func_80110CE8: exe/WWFNoMercyRecomp/src/main/native/native_rom_hud_tiles_menus_ai.cpp -- Clean native C++ load_picture_file_texture_wrapped
s32 htm_load_picture_file_texture_wrapped(P<P<void>> dl, s32 file, s32 cms, s32 cmt, s32 masks, s32 maskt);
// func_80110DF4: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_loops_combat.cpp -- Clean native C++ pick_title_holders
void glc_pick_title_holders(s32 count_them);
// func_80110F58: exe/WWFNoMercyRecomp/src/main/native/native_rom_cards_hud_sound.cpp -- Clean native C++ fill_label_pairs_8015B828
void chs_fill_label_pairs_8015B828(s32 side);
// func_801111C0: exe/WWFNoMercyRecomp/src/main/native/native_rom_story_scheduler_draw.cpp -- Clean native C++ draw_intro_featured_names
void ssd_draw_intro_featured_names(P<P<void>> list, P<void> layer);
// func_801112F0: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_wrestler_menus.cpp -- Clean native C++ resolve_running_contact
s32 gwm_resolve_running_contact(s32 runner, s32 mode, s32 buttons);
// func_80111650: exe/WWFNoMercyRecomp/src/main/native/native_rom_menus_ai_fx_pfs.cpp -- Clean native C++ draw_intro_target_lines
void maf_draw_intro_target_lines(P<P<s32>> list, P<void> layer);
// func_801117E4: exe/WWFNoMercyRecomp/src/main/native/native_rom_bones_rules_combat.cpp -- Clean native C++ try_hop_over_lying_man
s32 brc_try_hop_over_lying_man(P<void> runner, P<void> man, s32 buttons);
// func_801118D8: exe/WWFNoMercyRecomp/src/main/native/native_rom_core_helpers.cpp -- Clean native C++ may_springboard_now
s32 core_may_springboard_now(s32 step);
// func_80111910: exe/WWFNoMercyRecomp/src/main/native/native_rom_menus_pages.cpp -- Clean native C++ copy_short_name
s32 menu_copy_short_name(s32 id, s32 costume, s32 out);
// func_80111918: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_ai_menus.cpp -- Clean native C++ at_springboard_spot
s32 gam_at_springboard_spot(P<void> wrestler, s32 snap);
// func_80111960: exe/WWFNoMercyRecomp/src/main/native/native_rom_hud_tiles_menus_ai.cpp -- Clean native C++ draw_intro_roster_roll
void htm_draw_intro_roster_roll(P<P<s32>> list, P<void> layer);
// func_80111978: exe/WWFNoMercyRecomp/src/main/native/native_rom_menus_pages.cpp -- Clean native C++ ally_enemy_page_leave
s32 menu_ally_enemy_page_leave(void);
// func_801119AC: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_large_a.cpp -- Clean native C++ ally_enemy_page_run
void gla_ally_enemy_page_run(P<void> editor);
// func_80111AF0: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_wrestler_menus.cpp -- Clean native C++ wrestler_state_54_lift_attacker
void gwm_wrestler_state_54_lift_attacker(P<void> step);
// func_80111CCC: exe/WWFNoMercyRecomp/src/main/native/native_rom_gfx_editor_ai.cpp -- Clean native C++ draw_intro_picture_loop
void gea_draw_intro_picture_loop(P<P<void>> list, P<void> layer);
// func_80111DA8: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_ai_menus.cpp -- Clean native C++ wrestler_state_55_lifted_man
void gam_wrestler_state_55_lifted_man(P<void> step);
// func_80111EC0: exe/WWFNoMercyRecomp/src/main/native/native_rom_wrestler_anim.cpp -- Clean native C++ reset_move_tally
void wrs_reset_move_tally(P<void> wrestler);
// func_80111EF4: exe/WWFNoMercyRecomp/src/main/native/native_rom_gfx_text_audio.cpp -- Clean native C++ shift_letter
s32 gta_shift_letter(s32 character, P<s8> out, s32 shift);
// func_80111F18: exe/WWFNoMercyRecomp/src/main/native/native_rom_quads_combat_save.cpp -- Clean native C++ advance_move_tallies
void qcs_advance_move_tallies(void);
// func_80111F74: exe/WWFNoMercyRecomp/src/main/native/native_rom_hud_flash_story.cpp -- Clean native C++ build_name_ticker_text
void hfs_build_name_ticker_text(s32 out, s32 tick, s32 start);
// func_80111F90: exe/WWFNoMercyRecomp/src/main/native/native_rom_wrestler_helpers.cpp -- Clean native C++ tally_move_hit
void wh_tally_move_hit(P<void> wrestler, s32 amount, s32 skip);
// func_80112074: exe/WWFNoMercyRecomp/src/main/native/native_rom_clean_final_goto.cpp -- Clean native C++ apply_move_damage
s32 cfg_apply_move_damage(s32 attacker, P<void> victim);
// func_8011209C: exe/WWFNoMercyRecomp/src/main/native/native_rom_combat_ai_audio.cpp -- Clean native C++ draw_name_ticker
void caa_draw_name_ticker(P<P<void>> dl, P<void> layer);
// func_8011217C: exe/WWFNoMercyRecomp/src/main/native/native_rom_clean_final_goto.cpp -- Clean native C++ name_entry_page_enter
void cfg_name_entry_page_enter(P<void> editor);
// func_80112308: exe/WWFNoMercyRecomp/src/main/native/native_rom_story_scheduler_draw.cpp -- Clean native C++ build_title_reveal_text
s32 ssd_build_title_reveal_text(s32 tick);
// func_8011241C: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_combat_editor.cpp -- Clean native C++ compute_down_time
s32 gce_compute_down_time(P<void> wrestler, P<void> other, u32 kind, s32 a3_in);
// func_80112454: exe/WWFNoMercyRecomp/src/main/native/native_rom_audio_gfx_menus.cpp -- Clean native C++ draw_title_reveal
void agm_draw_title_reveal(P<P<void>> dl, P<void> layer);
// func_801125E8: exe/WWFNoMercyRecomp/src/main/native/native_rom_ai_menus_audio.cpp -- Clean native C++ draw_intro_static_tiles
void ama_draw_intro_static_tiles(P<P<void>> list);
// func_801127B0: exe/WWFNoMercyRecomp/src/main/native/native_rom_audio_gfx_menus.cpp -- Clean native C++ turned_quad_corners
void agm_turned_quad_corners(s32 x, s32 y, s32 angle, P<void> xs, P<void> ys, s32 half_w, s32 half_h);
// func_801128C8: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_large_a.cpp -- Clean native C++ roll_chance_by_kind
s32 gla_roll_chance_by_kind(s32 wrestler, P<void> other, u32 kind);
// func_8011290C: exe/WWFNoMercyRecomp/src/main/native/native_rom_leaf_utils.cpp -- Clean native C++ empty_8011290C
void util_empty_8011290C(void);
// func_80112920: exe/WWFNoMercyRecomp/src/main/native/native_rom_menus_pages.cpp -- Clean native C++ write_name_and_partner_text
P<s8> menu_write_name_and_partner_text(s32 dest, s32 superstar_name_text, P<u8> partner);
// func_8011294C: exe/WWFNoMercyRecomp/src/main/native/native_rom_story_scheduler_draw.cpp -- Clean native C++ name_entry_page_leave
void ssd_name_entry_page_leave(void);
// func_80112960: exe/WWFNoMercyRecomp/src/main/native/native_rom_audio_gfx_menus.cpp -- Clean native C++ draw_turned_screen_quad
void agm_draw_turned_screen_quad(P<P<void>> list, s32 x, s32 y, s32 angle, s32 width, s32 height, s32 tex_w, s32 tex_h);
// func_8011298C: exe/WWFNoMercyRecomp/src/main/native/native_rom_menus_pages.cpp -- Clean native C++ name_and_partner_text
s32 menu_name_and_partner_text(P<u8> first_name, s32 partner);
// func_80112A0C: exe/WWFNoMercyRecomp/src/main/native/native_rom_misc_helpers.cpp -- Clean native C++ write_w_prefixed_text
void misc_write_w_prefixed_text(s32 dest, s32 text);
// func_80112A4C: exe/WWFNoMercyRecomp/src/main/native/native_rom_engine_utils.cpp -- Clean native C++ w_prefixed_text
s32 eng_w_prefixed_text(P<u8> text);
// func_80112ABC: exe/WWFNoMercyRecomp/src/main/native/native_rom_misc_helpers.cpp -- Clean native C++ write_ampersand_prefixed_text
void misc_write_ampersand_prefixed_text(s32 dest, s32 text);
// func_80112ADC: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_large_d.cpp -- Clean native C++ name_entry_page_run
void gld_name_entry_page_run(P<void> editor);
// func_80112AFC: exe/WWFNoMercyRecomp/src/main/native/native_rom_engine_utils.cpp -- Clean native C++ ampersand_prefixed_text
s32 eng_ampersand_prefixed_text(s32 text);
// func_80112B60: exe/WWFNoMercyRecomp/src/main/native/native_rom_menus_pages.cpp -- Clean native C++ write_number_and_bracket_text
P<s8> menu_write_number_and_bracket_text(s32 dest, u32 packed);
// func_80112BD0: exe/WWFNoMercyRecomp/src/main/native/native_rom_menus_pages.cpp -- Clean native C++ number_and_bracket_text
s32 menu_number_and_bracket_text(s32 packed);
// func_80112C34: exe/WWFNoMercyRecomp/src/main/native/native_rom_hud_ui.cpp -- Clean native C++ text_for_code
s32 ui_text_for_code(s32 code);
// func_80112DD8: exe/WWFNoMercyRecomp/src/main/native/native_rom_gfx_text_audio.cpp -- Clean native C++ record_stats_text
s32 gta_record_stats_text(P<void> record, s32 all);
// func_80112EB4: exe/WWFNoMercyRecomp/src/main/native/native_rom_core_helpers.cpp -- Clean native C++ write_reign_number_text
void core_write_reign_number_text(s32 dest, s32 n);
// func_80112F1C: exe/WWFNoMercyRecomp/src/main/native/native_rom_cards_hud_sound.cpp -- Clean native C++ reign_number_text
s32 chs_reign_number_text(s32 n);
// func_80112FA0: exe/WWFNoMercyRecomp/src/main/native/native_rom_cards_hud_sound.cpp -- Clean native C++ write_letter_number_text
s32 chs_write_letter_number_text(P<s8> dest, s32 value);
// func_80112FBC: exe/WWFNoMercyRecomp/src/main/native/native_rom_combat_ai_audio.cpp -- Clean native C++ draw_intro_letterbox
void caa_draw_intro_letterbox(P<P<void>> list);
// func_80112FE0: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_wrestler_menus.cpp -- Clean native C++ wrestler_state_66_pin_attacker
void gwm_wrestler_state_66_pin_attacker(P<void> step);
// func_80112FF4: exe/WWFNoMercyRecomp/src/main/native/native_rom_engine_utils.cpp -- Clean native C++ letter_number_text
s32 eng_letter_number_text(s32 value);
// func_80113064: exe/WWFNoMercyRecomp/src/main/native/native_rom_core_helpers.cpp -- Clean native C++ write_entrant_ordinal_text
void core_write_entrant_ordinal_text(s32 dest, s32 n);
// func_801130B8: exe/WWFNoMercyRecomp/src/main/native/native_rom_engine_utils.cpp -- Clean native C++ entrant_ordinal_text
s32 eng_entrant_ordinal_text(s32 n);
// func_801131CC: exe/WWFNoMercyRecomp/src/main/native/native_rom_engine_utils.cpp -- Clean native C++ place_text
s32 eng_place_text(s32 n);
// func_80113238: exe/WWFNoMercyRecomp/src/main/native/native_rom_search_loops_save.cpp -- Clean native C++ copy_match_title_text
P<s8> sls_copy_match_title_text(P<s8> out, s32 label);
// func_801132F4: exe/WWFNoMercyRecomp/src/main/native/native_rom_clean_final_goto.cpp -- Clean native C++ draw_intro_picture_ring
void cfg_draw_intro_picture_ring(P<P<void>> list, P<void> layer);
// func_80113308: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_combat_fx.cpp -- Clean native C++ wrestler_state_67_pinned_man
void gcf_wrestler_state_67_pinned_man(P<void> step);
// func_80113314: exe/WWFNoMercyRecomp/src/main/native/native_rom_quads_combat_save.cpp -- Clean native C++ match_title_text
s32 qcs_match_title_text(s32 label);
// func_80113394: exe/WWFNoMercyRecomp/src/main/native/native_rom_engine_utils.cpp -- Clean native C++ write_time_limit_caption
void eng_write_time_limit_caption(P<s8> out);
// func_801133F4: exe/WWFNoMercyRecomp/src/main/native/native_rom_engine_utils.cpp -- Clean native C++ time_limit_caption_texture
s32 eng_time_limit_caption_texture(void);
// func_8011345C: exe/WWFNoMercyRecomp/src/main/native/native_rom_quads_combat_save.cpp -- Clean native C++ write_short_name_from_digits
P<u8> qcs_write_short_name_from_digits(P<u8> dest, P<void> digits);
// func_80113474: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_combat_editor.cpp -- Clean native C++ wrestler_state_68_74_pin_count_attacker
void gce_wrestler_state_68_74_pin_count_attacker(P<void> step);
// func_801134C8: exe/WWFNoMercyRecomp/src/main/native/native_rom_gfx_text_audio.cpp -- Clean native C++ two_character_text
s32 gta_two_character_text(P<void> chars);
// func_80113540: exe/WWFNoMercyRecomp/src/main/native/native_rom_hud_ui.cpp -- Clean native C++ text_width_plain
s32 ui_text_width_plain(s32 text);
// func_80113568: exe/WWFNoMercyRecomp/src/main/native/native_rom_leaf_utils.cpp -- Clean native C++ get_word_80155660
s32 util_get_word_80155660(void);
// func_80113574: exe/WWFNoMercyRecomp/src/main/native/native_rom_leaf_utils.cpp -- Clean native C++ always_zero_80113574
s32 util_always_zero_80113574(void);
// func_8011357C: exe/WWFNoMercyRecomp/src/main/native/native_rom_leaf_utils.cpp -- Clean native C++ always_zero_8011357C
s32 util_always_zero_8011357C(void);
// func_80113584: exe/WWFNoMercyRecomp/src/main/native/native_rom_hud_ui.cpp -- Clean native C++ text_grid_buffer
s32 ui_text_grid_buffer(void);
// func_80113590: exe/WWFNoMercyRecomp/src/main/native/native_rom_bones_rules_combat.cpp -- Clean native C++ format_signed_number_padded
s32 brc_format_signed_number_padded(s32 out, s32 value, s32 sign, s32 max_lines, s32 width);
// func_80113644: exe/WWFNoMercyRecomp/src/main/native/native_rom_arena_widgets_anim.cpp -- Clean native C++ build_number_grid_lines
s32 awa_build_number_grid_lines(s32 set);
// func_80113700: exe/WWFNoMercyRecomp/src/main/native/native_rom_search_loops_save.cpp -- Clean native C++ build_text_grid_lines
s32 sls_build_text_grid_lines(s32 list, s32 which);
// func_80113814: exe/WWFNoMercyRecomp/src/main/native/native_rom_hud_flash_story.cpp -- Clean native C++ build_text_grid_for_label
s32 hfs_build_text_grid_for_label(s32 label, s32 which);
// func_80113860: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_large_a.cpp -- Clean native C++ wrestler_state_69_75_pin_count_man
void gla_wrestler_state_69_75_pin_count_man(P<void> step);
// func_8011388C: exe/WWFNoMercyRecomp/src/main/native/native_rom_pfs_menus_combat.cpp -- Clean native C++ build_menu_bone_chain
s32 pmc_build_menu_bone_chain(s32 root, s32 draw_list);
// func_80113A30: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_ai_menus.cpp -- Clean native C++ draw_superstar_profile
void gam_draw_superstar_profile(P<P<void>> list, s32 superstar, s32 costume, s32 alpha);
// func_80113A90: exe/WWFNoMercyRecomp/src/main/native/native_rom_hud_tiles_menus_ai.cpp -- Clean native C++ draw_intro_lightning_flash
void htm_draw_intro_lightning_flash(P<P<s32>> list, P<void> layer);
// func_80113B2C: exe/WWFNoMercyRecomp/src/main/native/native_rom_menus_pages.cpp -- Clean native C++ start_name_entry
void menu_start_name_entry(s32 format, s32 field_id, s32 max_length, s32 count, s32 next);
// func_80113BA4: exe/WWFNoMercyRecomp/src/main/native/native_rom_menus_pages.cpp -- Clean native C++ trimmed_name_length
s32 menu_trimmed_name_length(s32 text);
// func_80113BDC: exe/WWFNoMercyRecomp/src/main/native/native_rom_quads_combat_save.cpp -- Clean native C++ copy_trimmed_name
void qcs_copy_trimmed_name(P<u8> out, s32 text);
// func_80113C3C: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_combat_editor.cpp -- Clean native C++ height_weight_page_enter
void gce_height_weight_page_enter(P<void> editor);
// func_80113D90: exe/WWFNoMercyRecomp/src/main/native/native_rom_leaf_utils.cpp -- Clean native C++ add_sixty
s32 util_add_sixty(s32 value);
// func_80113D98: exe/WWFNoMercyRecomp/src/main/native/native_rom_core_helpers.cpp -- Clean native C++ set_quad_vertex_alpha
void core_set_quad_vertex_alpha(P<void> vertices, s32 alpha);
// func_80113DB4: exe/WWFNoMercyRecomp/src/main/native/native_rom_hud_tiles_menus_ai.cpp -- Clean native C++ draw_tinted_picture_tiles
void htm_draw_tinted_picture_tiles(P<P<void>> display_list, s32 vertices, s32 picture, s32 arg3, s32 arg4, s32 arg5, s32 arg6, s32 arg7, s32 colour, u8 alpha);
// func_80113DE0: exe/WWFNoMercyRecomp/src/main/native/native_rom_clean_final_goto.cpp -- Clean native C++ draw_intro_burning_logo
void cfg_draw_intro_burning_logo(P<P<s32>> list, P<void> layer);
// func_80114294: exe/WWFNoMercyRecomp/src/main/native/native_rom_gfx_editor_ai.cpp -- Clean native C++ draw_screen_picture
void gea_draw_screen_picture(P<P<s32>> display_list, s32 file, s32 left, s32 top, s32 right, s32 bottom, u8 alpha);
// func_80114348: exe/WWFNoMercyRecomp/src/main/native/native_crowd.cpp -- the WWE '13 crowd's signs (wwe13crowd step 12): who the match's men are, as the match sets them up; the original first, unchanged
void crowd_unpack_match_movesets(void);
// func_8011449C: exe/WWFNoMercyRecomp/src/main/native/native_rom_cards_hud_sound.cpp -- Clean native C++ height_weight_page_leave
s32 chs_height_weight_page_leave(void);
// func_801144E4: exe/WWFNoMercyRecomp/src/main/native/native_rom_weapons_rules.cpp -- Clean native C++ free_match_memory
void wr_free_match_memory(void);
// func_80114568: exe/WWFNoMercyRecomp/src/main/native/native_rom_engine_utils.cpp -- Clean native C++ height_to_model_scale
s32 eng_height_to_model_scale(s32 height);
// func_801145E4: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_combat_editor.cpp -- Clean native C++ height_weight_page_run
void gce_height_weight_page_run(P<void> editor);
// func_80114674: exe/WWFNoMercyRecomp/src/main/native/native_rom_hud_tiles_menus_ai.cpp -- Clean native C++ draw_intro_scrolling_bands
void htm_draw_intro_scrolling_bands(P<P<void>> list, P<void> layer);
// func_80114798: exe/WWFNoMercyRecomp/src/main/native/native_rom_clean_final_goto.cpp -- Clean native C++ draw_mode_header_panel
void cfg_draw_mode_header_panel(P<s32> display_list);
// func_80114A8C: exe/WWFNoMercyRecomp/src/main/native/native_rom_hud_tiles_menus_ai.cpp -- Clean native C++ weapon_page_enter
void htm_weapon_page_enter(P<void> editor);
// func_80114AB8: exe/WWFNoMercyRecomp/src/main/native/native_rom_clean_final_goto.cpp -- Clean native C++ draw_intro_picture_flip
void cfg_draw_intro_picture_flip(P<P<void>> list, P<void> layer);
// func_80114CC4: exe/WWFNoMercyRecomp/src/main/native/native_rom_pfs_menus_combat.cpp -- Clean native C++ set_weight_class
void pmc_set_weight_class(P<void> wrestler, s32 id, s32 costume);
// func_80114D54: exe/WWFNoMercyRecomp/src/main/native/native_rom_lookup_dispatch.cpp -- Clean native C++ build_weapon_list_row
s32 lkd_build_weapon_list_row(s32 widget, s32 row, s32 editor);
// func_80114DBC: exe/WWFNoMercyRecomp/src/main/native/native_rom_gfx_editor_ai.cpp -- Clean native C++ set_up_wrestler_slot
void gea_set_up_wrestler_slot(s32 slot, s32 superstar, s32 keep);
// func_80114E50: exe/WWFNoMercyRecomp/src/main/native/native_rom_combat_ai_audio.cpp -- Clean native C++ weapon_entry_at
void caa_weapon_entry_at(u32 n, P<u8> out, s32 count, P<s16> unlocked);
// func_80114FD0: exe/WWFNoMercyRecomp/src/main/native/native_rom_combat_ai_audio.cpp -- Clean native C++ weapon_list_entry
s32 caa_weapon_list_entry(s32 weapon, P<s8> out, s32 count, P<s16> unlocked);
// func_80115164: exe/WWFNoMercyRecomp/src/main/native/native_rom_arena_widgets_anim.cpp -- Clean native C++ weapon_page_leave
void awa_weapon_page_leave(P<void> editor);
// func_801151E0: exe/WWFNoMercyRecomp/src/main/native/native_rom_menus_ai_fx_pfs.cpp -- Clean native C++ weapon_page_run
void maf_weapon_page_run(P<void> editor);
// func_801152E8: exe/WWFNoMercyRecomp/src/main/native/native_rom_combat_ai_audio.cpp -- Clean native C++ draw_intro_stink_spiral
void caa_draw_intro_stink_spiral(P<P<void>> list, P<void> layer);
// func_80115338: exe/WWFNoMercyRecomp/src/main/native/native_rom_menus_ai_fx_pfs.cpp -- Clean native C++ music_video_page_enter
void maf_music_video_page_enter(P<void> editor);
// func_8011556C: exe/WWFNoMercyRecomp/src/main/native/native_rom_lookup_dispatch.cpp -- Clean native C++ build_music_list_row
s32 lkd_build_music_list_row(s32 widget, s32 row, s32 editor);
// func_80115598: exe/WWFNoMercyRecomp/src/main/native/native_rom_menus_ai_fx_pfs.cpp -- Clean native C++ draw_intro_ppv_calendar
void maf_draw_intro_ppv_calendar(P<P<s32>> list, P<void> layer);
// func_80115668: exe/WWFNoMercyRecomp/src/main/native/native_rom_lookup_dispatch.cpp -- Clean native C++ build_video_list_row
s32 lkd_build_video_list_row(s32 widget, s32 row, s32 editor);
// func_80115764: exe/WWFNoMercyRecomp/src/main/native/native_rom_audio.cpp -- Clean native C++ music_video_page_leave
void aud_music_video_page_leave(void);
// func_801157C4: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_combat_fx.cpp -- Clean native C++ music_video_page_run
void gcf_music_video_page_run(P<void> editor);
// func_801158A8: exe/WWFNoMercyRecomp/src/main/native/native_rom_combat_ai_audio.cpp -- Clean native C++ draw_menu_text_id_at
s32 caa_draw_menu_text_id_at(P<P<void>> display_list, s32 text, s32 x, s32 y, s32 arg4, s32 flags);
// func_801159A8: exe/WWFNoMercyRecomp/src/main/native/native_rom_quads_combat_save.cpp -- Clean native C++ split_option_number
void qcs_split_option_number(P<s32> number, P<s32> group);
// func_801159AC: exe/WWFNoMercyRecomp/src/main/native/native_rom_clean_final_goto.cpp -- Clean native C++ draw_rock_catchphrase
void cfg_draw_rock_catchphrase(P<P<s32>> list, P<void> layer);
// func_80115A38: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_large_c.cpp -- Clean native C++ part_edit_page_enter
void glc2_part_edit_page_enter(P<void> editor);
// func_80115B34: exe/WWFNoMercyRecomp/src/main/native/native_rom_quads_combat_save.cpp -- Clean native C++ draw_picture_band
void qcs_draw_picture_band(P<P<void>> display_list, s32 band, s32 x, s32 y);
// func_80115C28: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_loops_combat.cpp -- Clean native C++ draw_vs_card_match_title
void glc_draw_vs_card_match_title(P<s32> display_list, s32 x, s32 y);
// func_80115E0C: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_ai_menus.cpp -- Clean native C++ draw_vs_card_names
void gam_draw_vs_card_names(P<s32> display_list, s32 x, s32 y);
// func_80115E54: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_ai_menus.cpp -- Clean native C++ place_wrestler_at_match_start
void gam_place_wrestler_at_match_start(P<void> wrestler);
// func_801161E8: exe/WWFNoMercyRecomp/src/main/native/native_rom_wrestler_anim.cpp -- Clean native C++ wrestler_is_weak
s32 wrs_wrestler_is_weak(s32 slot);
// func_80116328: exe/WWFNoMercyRecomp/src/main/native/native_rom_origtier_final.cpp -- Clean native C++ end_match_from_pause_menu
void otf_end_match_from_pause_menu(void);
// func_80116378: exe/WWFNoMercyRecomp/src/main/native/native_rom_weapons_rules.cpp -- Clean native C++ stop_pin_count
void wr_stop_pin_count(s32 slot);
// func_80116394: exe/WWFNoMercyRecomp/src/main/native/native_rom_clean_final_goto.cpp -- Clean native C++ draw_intro_layer_effect
void cfg_draw_intro_layer_effect(P<P<void>> dl, P<void> layer, s32 before);
// func_801163C4: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_loops_combat.cpp -- Clean native C++ run_pin_count
void glc_run_pin_count(void);
// func_801166B0: exe/WWFNoMercyRecomp/src/main/native/native_rom_audio_gfx_menus.cpp -- Clean native C++ part_edit_page_leave
void agm_part_edit_page_leave(void);
// func_801166BC: exe/WWFNoMercyRecomp/src/main/native/native_rom_bones_rules_combat.cpp -- Clean native C++ load_results_box_texture
void brc_load_results_box_texture(P<s32> display_list);
// func_80116774: exe/WWFNoMercyRecomp/src/main/native/native_rom_pfs_menus_combat.cpp -- Clean native C++ draw_results_box
void pmc_draw_results_box(P<P<void>> display_list, s32 x, s32 y);
// func_80116830: exe/WWFNoMercyRecomp/src/main/native/native_rom_hud_flash_story.cpp -- Clean native C++ show_gender_change_question
void hfs_show_gender_change_question(s32 show);
// func_801168C4: exe/WWFNoMercyRecomp/src/main/native/native_rom_engine_utils.cpp -- Clean native C++ draw_result_word
void eng_draw_result_word(P<s32> display_list, s32 word, s32 slot, s32 y);
// func_80116950: exe/WWFNoMercyRecomp/src/main/native/native_rom_hud_flash_story.cpp -- Clean native C++ result_words_for_code
void hfs_result_words_for_code(P<void> words, s32 code, s32 show);
// func_80116A18: exe/WWFNoMercyRecomp/src/main/native/native_rom_clean_final_goto.cpp -- Clean native C++ draw_results_panel
void cfg_draw_results_panel(P<P<void>> display_list, s32 x, s32 y, u32 flags);
// func_80116AC4: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_ai_menus.cpp -- Clean native C++ tick_match_clock
s32 gam_tick_match_clock(void);
// func_80116ADC: exe/WWFNoMercyRecomp/src/main/native/native_rom_clean_final_goto.cpp -- Clean native C++ draw_intro_layer_wipe
void cfg_draw_intro_layer_wipe(P<P<void>> list, P<void> layer);
// func_80116F40: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_combat_editor.cpp -- Clean native C++ draw_intro_layer
void gce_draw_intro_layer(P<P<void>> dl, P<void> layer);
// func_801171AC: exe/WWFNoMercyRecomp/src/main/native/native_rom_cards_hud_sound.cpp -- Clean native C++ write_team_or_pair_name
void chs_write_team_or_pair_name(s32 out, P<void> team, s32 a, s32 b);
// func_80117230: exe/WWFNoMercyRecomp/src/main/native/native_rom_tournament_fx_save.cpp -- Clean native C++ team_name_text
s32 tfs_team_name_text(P<void> pair);
// func_8011733C: exe/WWFNoMercyRecomp/src/main/native/native_rom_leaf_utils.cpp -- Clean native C++ empty_8011733C
void util_empty_8011733C(void);
// func_80117344: exe/WWFNoMercyRecomp/src/main/native/native_rom_story_scheduler_draw.cpp -- Clean native C++ draw_results_backdrop
void ssd_draw_results_backdrop(P<P<void>> display_list, s32 x, s32 y);
// func_8011750C: exe/WWFNoMercyRecomp/src/main/native/native_rom_quads_combat_save.cpp -- Clean native C++ draw_league_table_line
void qcs_draw_league_table_line(P<s32> display_list, s32 n, s32 y, s32 colour);
// func_80117630: exe/WWFNoMercyRecomp/src/main/native/native_rom_pfs_menus_combat.cpp -- Clean native C++ draw_blink_prompt
void pmc_draw_blink_prompt(P<s32> arg0);
// func_801177C8: exe/WWFNoMercyRecomp/src/main/native/native_rom_quads_combat_save.cpp -- Clean native C++ reset_picture_cache
void qcs_reset_picture_cache(void);
// func_80117830: exe/WWFNoMercyRecomp/src/main/native/native_rom_cards_hud_sound.cpp -- Clean native C++ draw_intro_layers
void chs_draw_intro_layers(P<s32> dl);
// func_801178A0: exe/WWFNoMercyRecomp/src/main/native/native_entrance.cpp -- restores CAMERA_MOVES and clears the full-arena stage frame cleanly on story exit
void scene_reset_state(void);
// func_80117A3C: exe/WWFNoMercyRecomp/src/main/native/native_rom_story_scheduler_draw.cpp -- Clean native C++ step_intro_man_motion
void ssd_step_intro_man_motion(P<void> record, P<void> man);
// func_80117CCC: exe/WWFNoMercyRecomp/src/main/native/native_rom_hud_tiles_menus_ai.cpp -- Clean native C++ draw_vs_backdrop
void htm_draw_vs_backdrop(P<P<void>> arg0, s32 arg1, s32 arg2, s32 arg3);
// func_80117D04: exe/WWFNoMercyRecomp/src/main/native/native_rom_gfx_text_audio.cpp -- Clean native C++ update_intro_man_actor
void gta_update_intro_man_actor(s32 actor, P<void> record, P<void> man, s32 placed);
// func_80117DA8: exe/WWFNoMercyRecomp/src/main/native/native_rom_menus_ai_fx_pfs.cpp -- Clean native C++ update_intro_men
void maf_update_intro_men(void);
// func_80117EB0: exe/WWFNoMercyRecomp/src/main/native/native_rom_engine_utils.cpp -- Clean native C++ award_fall
void eng_award_fall(P<void> loser, s32 scorer_slot);
// func_80117F14: exe/WWFNoMercyRecomp/src/main/native/native_rom_wrestler_helpers.cpp -- Clean native C++ slot_fall_count
s32 wh_slot_fall_count(s32 slot);
// func_80117F28: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_large_a.cpp -- Clean native C++ update_match_wrestlers_step
void gla_update_match_wrestlers_step(s32 phase);
// func_80118064_ovl_c: exe/WWFNoMercyRecomp/src/main/native/native_rom_overlays_a.cpp -- Clean native C++ unwritten_flag_80149FA8
s32 ovl_unwritten_flag_80149FA8(void);
// func_80118070: exe/WWFNoMercyRecomp/src/main/native/native_rom_hud_tiles_menus_ai.cpp -- Clean native C++ draw_frame_picture
void htm_draw_frame_picture(P<P<s32>> display_list, P<void> frame_entry);
// func_80118094: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_loops_combat.cpp -- Clean native C++ set_intro_light
void glc_set_intro_light(s32 step);
// func_801181EC: exe/WWFNoMercyRecomp/src/main/native/native_rom_search_loops_save.cpp -- Clean native C++ update_intro_logo_card
void sls_update_intro_logo_card(s32 now, P<void> entry);
// func_801182BC: exe/WWFNoMercyRecomp/src/main/native/native_rom_audio.cpp -- Clean native C++ play_intro_sound
void aud_play_intro_sound(s32 sound);
// func_80118324: exe/WWFNoMercyRecomp/src/main/native/native_rom_audio.cpp -- Clean native C++ tick_intro_sound
void aud_tick_intro_sound(s32 entry, s32 now, s32 start);
// func_80118368: exe/WWFNoMercyRecomp/src/main/native/native_rom_hud_tiles_menus_ai.cpp -- Clean native C++ read_slot_controls
void htm_read_slot_controls(s32 slot, s32 arg2);
// func_80118390: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_combat_editor.cpp -- Clean native C++ play_intro_script
void gce_play_intro_script(void);
// func_80118424: exe/WWFNoMercyRecomp/src/main/native/native_rom_core_helpers.cpp -- Clean native C++ draw_frame_kind
void core_draw_frame_kind(P<s32> display_list, s32 kind);
// func_8011846C: exe/WWFNoMercyRecomp/src/main/native/native_rom_arena_widgets_anim.cpp -- Clean native C++ draw_mode_header
void awa_draw_mode_header(P<s32> display_list, s32 kind);
// func_801189A8: exe/WWFNoMercyRecomp/src/main/native/native_rom_clean_final_goto.cpp -- Clean native C++ draw_frame_panel_picture
void cfg_draw_frame_panel_picture(P<s32> display_list, s32 kind);
// func_80118D58: exe/WWFNoMercyRecomp/src/main/native/native_rom_engine_utils.cpp -- Clean native C++ set_intro_layer_frame
void eng_set_intro_layer_frame(P<void> layer, s32 row, s32 tick, s32 start, s32 hold);
// func_80118E4C: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_loops_combat.cpp -- Clean native C++ draw_page_tabs
void glc_draw_page_tabs(P<s32> display_list, s32 tab);
// func_80118E54: exe/WWFNoMercyRecomp/src/main/native/native_rom_quads_combat_save.cpp -- Clean native C++ place_intro_layer_rotated
void qcs_place_intro_layer_rotated(P<void> layer, s32 x, s32 y, s32 dx, s32 dy);
// func_80118F74: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_loops_combat.cpp -- Clean native C++ set_intro_layer_motion
void glc_set_intro_layer_motion(P<void> layer, s32 tick);
// func_80118F78: exe/WWFNoMercyRecomp/src/main/native/native_rom_clean_final_goto.cpp -- Clean native C++ draw_tab_pictures
void cfg_draw_tab_pictures(P<P<void>> display_list, s32 tab, u32 flags);
// func_80119240: exe/WWFNoMercyRecomp/src/main/native/native_rom_wrestler_helpers.cpp -- Clean native C++ slot0_result_tally_sum
s32 wh_slot0_result_tally_sum(void);
// func_80119258: exe/WWFNoMercyRecomp/src/main/native/native_rom_gfx_text_audio.cpp -- Clean native C++ men_left_to_enter_count
s32 gta_men_left_to_enter_count(s32 slot);
// func_80119328: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_wrestler_menus.cpp -- Clean native C++ tally_match_result
void gwm_tally_match_result(P<s32> first_slots, P<s32> second_slots, s32 how);
// func_80119624: exe/WWFNoMercyRecomp/src/main/native/native_rom_menus_pages.cpp -- Clean native C++ stables_name_page_leave
s32 menu_stables_name_page_leave(void);
// func_80119C20: exe/WWFNoMercyRecomp/src/main/native/native_rom_weapons_rules.cpp -- Clean native C++ empty_match_end_hook
void wr_empty_match_end_hook(void);
// func_80119E00: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_wrestler_menus.cpp -- Clean native C++ wrestler_state_127_hold_from_grapple
void gwm_wrestler_state_127_hold_from_grapple(s32 step);
// func_80119F1C: exe/WWFNoMercyRecomp/src/main/native/native_rom_menus_ai_fx_pfs.cpp -- Clean native C++ draw_page_frame
void maf_draw_page_frame(P<P<void>> display_list, u32 kind, s32 screen);
// func_8011A050: exe/WWFNoMercyRecomp/src/main/native/native_rom_menus_widgets.cpp -- Clean native C++ item_gallery_page_enter
void mn_item_gallery_page_enter(void);
// func_8011A06C: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_wrestler_menus.cpp -- Clean native C++ wrestler_state_128_held_struggling
void gwm_wrestler_state_128_held_struggling(s32 step, s32 arg2, s32 arg3);
// func_8011A078: exe/WWFNoMercyRecomp/src/main/native/native_rom_gfx_text_audio.cpp -- Clean native C++ item_gallery_hide_frame
void gta_item_gallery_hide_frame(P<void> editor);
// func_8011A1B0: exe/WWFNoMercyRecomp/src/main/native/native_rom_hud_tiles_menus_ai.cpp -- Clean native C++ build_item_gallery
void htm_build_item_gallery(P<void> editor);
// func_8011A2E4: exe/WWFNoMercyRecomp/src/main/native/native_rom_menus_ai_fx_pfs.cpp -- Clean native C++ walk_with_held_man
void maf_walk_with_held_man(P<void> wrestler, P<void> man, s32 buttons, f32 turn_speed);
// func_8011A428: exe/WWFNoMercyRecomp/src/main/native/native_rom_combat_ai_audio.cpp -- Clean native C++ step_intro_timeline
void caa_step_intro_timeline(void);
// func_8011A580: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_large_b.cpp -- Clean native C++ wrestler_state_11_whipper
void glb_wrestler_state_11_whipper(P<void> step_context);
// func_8011A704: exe/WWFNoMercyRecomp/src/main/native/native_rom_gfx_text_audio.cpp -- Clean native C++ close_item_gallery
void gta_close_item_gallery(void);
// func_8011A714: exe/WWFNoMercyRecomp/src/main/native/native_rom_audio_gfx_menus.cpp -- Clean native C++ init_intro_layers
s32 agm_init_intro_layers(s32 layer_word_0);
// func_8011A81C: exe/WWFNoMercyRecomp/src/main/native/native_rom_hud_tiles_menus_ai.cpp -- Clean native C++ draw_menu_page_decoration
void htm_draw_menu_page_decoration(P<P<void>> display_list, s32 screen);
// func_8011A878: exe/WWFNoMercyRecomp/src/main/native/native_rom_cards_hud_sound.cpp -- Clean native C++ item_gallery_rebuild_frame
void chs_item_gallery_rebuild_frame(void);
// func_8011A8A4: exe/WWFNoMercyRecomp/src/main/native/native_rom_wrestler_anim.cpp -- Clean native C++ animate_intro_at
s32 wrs_animate_intro_at(s32 frame_no);
// func_8011A918: exe/WWFNoMercyRecomp/src/main/native/native_rom_gfx_text_audio.cpp -- Clean native C++ note_next_intro_men
void gta_note_next_intro_men(s32 entry);
// func_8011A980: exe/WWFNoMercyRecomp/src/main/native/native_rom_story_scheduler_draw.cpp -- Clean native C++ set_up_intro_men
void ssd_set_up_intro_men(void);
// func_8011A9C0: exe/WWFNoMercyRecomp/src/main/native/native_rom_menus_widgets.cpp -- Clean native C++ item_gallery_page_leave
void mn_item_gallery_page_leave(void);
// func_8011A9C8: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_combat_editor.cpp -- Clean native C++ item_gallery_page_run
void gce_item_gallery_page_run(s32 editor);
// func_8011AB30: exe/WWFNoMercyRecomp/src/main/native/native_rom_quads_combat_save.cpp -- Clean native C++ place_intro_set_object
void qcs_place_intro_set_object(s32 placement);
// func_8011AB80: exe/WWFNoMercyRecomp/src/main/native/native_rom_engine_utils.cpp -- Clean native C++ integer_atan2_or_default
s32 eng_integer_atan2_or_default(s32 fallback, s32 a, s32 b);
// func_8011ABBC: exe/WWFNoMercyRecomp/src/main/native/native_rom_math.cpp -- Clean native C++ turn_menu_angle_toward
s32 math_turn_menu_angle_toward(s32 angle, s32 target, s32 step);
// func_8011ABC8: exe/WWFNoMercyRecomp/src/main/native/native_rom_wrestler_anim.cpp -- Clean native C++ start_stage_effect
void wrs_start_stage_effect(s32 effect);
// func_8011ABF0: exe/WWFNoMercyRecomp/src/main/native/native_rom_arena_widgets_anim.cpp -- Clean native C++ set_intro_set
void awa_set_intro_set(u32 set);
// func_8011AC08: exe/WWFNoMercyRecomp/src/main/native/native_rom_menus_widgets.cpp -- Clean native C++ update_preview_actor_place
void mn_update_preview_actor_place(s32 actor, s32 flag);
// func_8011AC58: exe/WWFNoMercyRecomp/src/main/native/native_rom_bones_rules_combat.cpp -- Clean native C++ move_point_toward
void brc_move_point_toward(P<void> point, P<void> target, s32 step_length);
// func_8011AC94: exe/WWFNoMercyRecomp/src/main/native/native_rom_clean_final_goto.cpp -- Clean native C++ wrestler_state_12_whipped
void cfg_wrestler_state_12_whipped(P<void> step);
// func_8011ACBC: exe/WWFNoMercyRecomp/src/main/native/native_rom_combat_ai_audio.cpp -- Clean native C++ start_intro_entry
void caa_start_intro_entry(s32 entry);
// func_8011AD70: exe/WWFNoMercyRecomp/src/main/native/native_rom_audio_gfx_menus.cpp -- Clean native C++ place_preview_actor_by_camera
void agm_place_preview_actor_by_camera(s32 actor, s32 slot);
// func_8011AF08: exe/WWFNoMercyRecomp/src/main/native/native_rom_menus_widgets.cpp -- Clean native C++ set_preview_actor_angle
void mn_set_preview_actor_angle(s32 actor);
// func_8011AF2C: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_combat_fx.cpp -- Clean native C++ spawn_page_streak
void gcf_spawn_page_streak(s32 x, s32 y, s32 vertical, s32 direction);
// func_8011AF4C: exe/WWFNoMercyRecomp/src/main/native/native_rom_hud_flash_story.cpp -- Clean native C++ place_preview_actor_on_turn
void hfs_place_preview_actor_on_turn(s32 actor, s32 slot);
// func_8011AFE8: exe/WWFNoMercyRecomp/src/main/native/native_rom_ai_menus_audio.cpp -- Clean native C++ run_intro_frame
void ama_run_intro_frame(s32 paused);
// func_8011B168: exe/WWFNoMercyRecomp/src/main/native/native_rom_menus_ai_fx_pfs.cpp -- Clean native C++ pick_whip_direction
s32 maf_pick_whip_direction(P<void> step);
// func_8011B190: exe/WWFNoMercyRecomp/src/main/native/native_rom_arena_widgets_anim.cpp -- Clean native C++ reset_effect_texture_cache
void awa_reset_effect_texture_cache(void);
// func_8011B190_ovl_c: exe/WWFNoMercyRecomp/src/main/native/native_rom_overlays_b.cpp -- Clean native C++ step_move_preview_actor
void ovl_step_move_preview_actor(s32 actor);
// func_8011B224: exe/WWFNoMercyRecomp/src/main/native/native_rom_gfx_editor_ai.cpp -- Clean native C++ init_effect_particle_objects
void gea_init_effect_particle_objects(s32 parent);
// func_8011B2CC: exe/WWFNoMercyRecomp/src/main/native/native_rom_pfs_menus_combat.cpp -- Clean native C++ copy_superstar_list_name
s32 pmc_copy_superstar_list_name(s32 index, s32 out);
// func_8011B320: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_loops_combat.cpp -- Clean native C++ try_whip_into_wall_or_corner
s32 glc_try_whip_into_wall_or_corner(P<void> step, u32 direction);
// func_8011B38C: exe/WWFNoMercyRecomp/src/main/native/native_rom_arena_widgets_anim.cpp -- Clean native C++ format_height_text
s32 awa_format_height_text(u32 height, s32 out, s32 a, s32 b);
// func_8011B40C: exe/WWFNoMercyRecomp/src/main/native/native_rom_tournament_fx_save.cpp -- Clean native C++ set_spin_matrix
void tfs_set_spin_matrix(P<void> matrix, s32 angle);
// func_8011B46C: exe/WWFNoMercyRecomp/src/main/native/native_rom_tournament_fx_save.cpp -- Clean native C++ format_weight_text
s32 tfs_format_weight_text(u32 weight, s32 out, s32 arg3);
// func_8011B518: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_loops_combat.cpp -- Clean native C++ music_entry_at
s32 glc_music_entry_at(s32 n, s32 out, s32 count, P<s16> unlocked);
// func_8011B524: exe/WWFNoMercyRecomp/src/main/native/native_rom_wrestler_anim.cpp -- Clean native C++ line_up_whipped_man
void wrs_line_up_whipped_man(P<void> step);
// func_8011B5E8: exe/WWFNoMercyRecomp/src/main/native/native_rom_engine_utils.cpp -- Clean native C++ reset_effect_particles
void eng_reset_effect_particles(void);
// func_8011B62C: exe/WWFNoMercyRecomp/src/main/native/native_rom_core_helpers.cpp -- Clean native C++ prewarm_effect_particles
void core_prewarm_effect_particles(void);
// func_8011B63C: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_loops_combat.cpp -- Clean native C++ video_entry_at
s32 glc_video_entry_at(s32 n, s32 out, s32 count, P<s16> unlocked);
// func_8011B674: exe/WWFNoMercyRecomp/src/main/native/native_rom_misc_helpers.cpp -- Clean native C++ restart_effect_particles
void misc_restart_effect_particles(void);
// func_8011B6A8: exe/WWFNoMercyRecomp/src/main/native/native_rom_tournament_fx_save.cpp -- Clean native C++ start_effect_particle
s32 tfs_start_effect_particle(s32 x, s32 y, s32 z, s32 kind, s32 rate, s32 speed, s32 life, s32 fade);
// func_8011B738: exe/WWFNoMercyRecomp/src/main/native/native_rom_search_loops_save.cpp -- Clean native C++ set_particle_colour
void sls_set_particle_colour(P<void> command, P<void> particle);
// func_8011B760: exe/WWFNoMercyRecomp/src/main/native/native_rom_gfx_editor_ai.cpp -- Clean native C++ music_entry_by_id
s32 gea_music_entry_by_id(s32 id, P<u8> out, s32 count, P<s16> unlocked);
// func_8011B83C: exe/WWFNoMercyRecomp/src/main/native/native_rom_menus_ai_fx_pfs.cpp -- Clean native C++ step_effect_particles
void maf_step_effect_particles(s32 bank, s32 skip_draw);
// func_8011B87C: exe/WWFNoMercyRecomp/src/main/native/native_rom_gfx_editor_ai.cpp -- Clean native C++ video_entry_by_id
s32 gea_video_entry_by_id(s32 id, P<u8> out, s32 count, P<s16> unlocked);
// func_8011B934: exe/WWFNoMercyRecomp/src/main/native/native_rom_hud_tiles_menus_ai.cpp -- Clean native C++ wrestler_state_14_16_slammed_into_prop
void htm_wrestler_state_14_16_slammed_into_prop(P<void> step);
// func_8011B998: exe/WWFNoMercyRecomp/src/main/native/native_rom_menus_ai_fx_pfs.cpp -- Clean native C++ part_option_info
s32 maf_part_option_info(s32 part, s32 n, P<u8> out);
// func_8011BAC4: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_combat_editor.cpp -- Clean native C++ wrestler_state_17_19_grapple_walk_along_ropes
void gce_wrestler_state_17_19_grapple_walk_along_ropes(P<void> step);
// func_8011BB20: exe/WWFNoMercyRecomp/src/main/native/native_rom_pfs_menus_combat.cpp -- Clean native C++ part_option_byte
u32 pmc_part_option_byte(s32 part, s32 n, s32 which);
// func_8011BBD0: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_wrestler_menus.cpp -- Clean native C++ part_option_entry
P<void> gwm_part_option_entry(s32 part, s32 n, s32 arg2, s32 arg3, P<void> arg4, s32 arg5, P<s16> arg6);
// func_8011BC40: exe/WWFNoMercyRecomp/src/main/native/native_rom_camera.cpp -- Clean native C++ place_effects_facing_camera
void cam_place_effects_facing(void);
// func_8011BD60: exe/WWFNoMercyRecomp/src/main/native/native_rom_hud_ui.cpp -- Clean native C++ write_grey_prim_colour
void ui_write_grey_prim_colour(P<void> cmd, s32 level, s32 alpha);
// func_8011BD90: exe/WWFNoMercyRecomp/src/main/native/native_rom_hud_ui.cpp -- Clean native C++ write_prim_colour
void ui_write_prim_colour(P<void> cmd, s32 r, s32 g, s32 b, u8 a);
// func_8011BDC4: exe/WWFNoMercyRecomp/src/main/native/native_rom_quads_combat_save.cpp -- Clean native C++ fill_red_quad_vertices
void qcs_fill_red_quad_vertices(P<void> vtx, s32 arg1, s32 arg2, s32 arg3, u16 arg4);
// func_8011BDC8: exe/WWFNoMercyRecomp/src/main/native/native_rom_menus_widgets.cpp -- Clean native C++ add_display_list_80131398
void mn_add_display_list_80131398(P<P<s32>> dl);
// func_8011BDD8: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_combat_fx.cpp -- Clean native C++ wrestler_state_18_20_walked_along_ropes
void gcf_wrestler_state_18_20_walked_along_ropes(P<void> step);
// func_8011BDF0: exe/WWFNoMercyRecomp/src/main/native/native_rom_menus_widgets.cpp -- Clean native C++ add_display_list_80131360
void mn_add_display_list_80131360(P<P<s32>> dl);
// func_8011BE18: exe/WWFNoMercyRecomp/src/main/native/native_rom_wrestler_anim.cpp -- Clean native C++ touch_effect_texture_slot
void wrs_touch_effect_texture_slot(s32 slot);
// func_8011BE40: exe/WWFNoMercyRecomp/src/main/native/native_rom_misc_helpers.cpp -- Clean native C++ fill_white_vertex
void misc_fill_white_vertex(P<void> vtx, s32 x, s32 y);
// func_8011BE64: exe/WWFNoMercyRecomp/src/main/native/native_rom_quads_combat_save.cpp -- Clean native C++ fill_white_green_quad_vertices
void qcs_fill_white_green_quad_vertices(P<void> vtx, s32 arg1, s32 arg2, s32 arg3, u16 arg4);
// func_8011BE74: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_ai_menus.cpp -- Clean native C++ find_part_option
void gam_find_part_option(s32 part, s32 id, P<void> out);
// func_8011BE78: exe/WWFNoMercyRecomp/src/main/native/native_rom_arena_widgets_anim.cpp -- Clean native C++ cached_effect_texture_file
s32 awa_cached_effect_texture_file(s32 file);
// func_8011BEE4: exe/WWFNoMercyRecomp/src/main/native/native_rom_quads_combat_save.cpp -- Clean native C++ fill_white_quad_vertices
void qcs_fill_white_quad_vertices(P<void> vtx, s32 arg1, s32 arg2, s32 arg3, s32 arg4, s32 arg5, s32 arg6);
// func_8011BF34: exe/WWFNoMercyRecomp/src/main/native/native_rom_misc_helpers.cpp -- Clean native C++ effect_texture_file
s32 misc_effect_texture_file(s32 file);
// func_8011BF68: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_ai_menus.cpp -- Clean native C++ rope_walk_direction
s32 gam_rope_walk_direction(P<void> wrestler, s32 other, P<u16> dpad);
// func_8011BF68_ovl_b: exe/WWFNoMercyRecomp/src/main/native/native_rom_overlays_a.cpp -- Clean native C++ effect_frame_texture
s32 ovl_effect_frame_texture(s32 file);
// func_8011BF68_ovl_c: exe/WWFNoMercyRecomp/src/main/native/native_rom_overlays_b.cpp -- Clean native C++ init_sprite_rect
void ovl_init_sprite_rect(P<void> rect, s32 x, s32 y, s32 tex_s, s32 tex_t);
// func_8011BF8C: exe/WWFNoMercyRecomp/src/main/native/native_rom_arena_widgets_anim.cpp -- Clean native C++ fill_quad_vertices
void awa_fill_quad_vertices(P<void> vtx, s32 x0, s32 y0, s32 x1, u16 y1, s32 s0, s32 t0, s32 s1, s32 t1);
// func_8011BF94: exe/WWFNoMercyRecomp/src/main/native/native_rom_clean_final_goto.cpp -- Clean native C++ fill_part_option_rows
void cfg_fill_part_option_rows(s32 part, s32 arg1, s32 arg2, s32 arg3, P<void> arg4);
// func_8011C004: exe/WWFNoMercyRecomp/src/main/native/native_rom_bones_rules_combat.cpp -- Clean native C++ fill_quad_vertices_from_spans
void brc_fill_quad_vertices_from_spans(P<void> vtx, P<void> xs, P<void> ys, s32 s0, s32 t0, s32 s1, s32 t1);
// func_8011C03C: exe/WWFNoMercyRecomp/src/main/native/native_rom_combat_ai_audio.cpp -- Clean native C++ load_effect_sprite_texture
s32 caa_load_effect_sprite_texture(s32 list, P<void> sprite, s32 frame_index);
// func_8011C084: exe/WWFNoMercyRecomp/src/main/native/native_rom_bones_rules_combat.cpp -- Clean native C++ fill_quad_vertices_from_spans_copy
void brc_fill_quad_vertices_from_spans_copy(P<void> vtx, P<void> xs, P<void> ys, s32 arg3, s32 arg4, s32 arg5, s32 arg6);
// func_8011C104: exe/WWFNoMercyRecomp/src/main/native/native_rom_misc_helpers.cpp -- Clean native C++ fill_grey_vertex
void misc_fill_grey_vertex(P<void> vtx, s32 x, s32 y, s32 level);
// func_8011C128: exe/WWFNoMercyRecomp/src/main/native/native_rom_quads_combat_save.cpp -- Clean native C++ fill_diagonal_grey_quad_vertices
void qcs_fill_diagonal_grey_quad_vertices(P<void> vtx, s32 arg1, s32 arg2, s32 arg3, u16 arg4, u8 level_b, u8 level_a);
// func_8011C1AC: exe/WWFNoMercyRecomp/src/main/native/native_rom_misc_helpers.cpp -- Clean native C++ fill_rgb_vertex
void misc_fill_rgb_vertex(P<void> vtx, s32 x, s32 y, s32 r, s32 g, s32 b);
// func_8011C1D8: exe/WWFNoMercyRecomp/src/main/native/native_rom_misc_helpers.cpp -- Clean native C++ fill_grey_alpha_vertex
void misc_fill_grey_alpha_vertex(P<void> vtx, s32 x, s32 y, s32 level, s32 alpha);
// func_8011C1FC: exe/WWFNoMercyRecomp/src/main/native/native_rom_engine_utils.cpp -- Clean native C++ fill_grey_vertex_pair
void eng_fill_grey_vertex_pair(P<void> vtx, s32 arg1, s32 arg2, s32 arg3, s32 arg4, u8 level, u8 alpha);
// func_8011C244: exe/WWFNoMercyRecomp/src/main/native/native_rom_quads_combat_save.cpp -- Clean native C++ fill_diagonal_shaded_quad_vertices
void qcs_fill_diagonal_shaded_quad_vertices(P<void> vtx, s32 arg1, s32 arg2, s32 arg3, u16 arg4, u8 arg5, u8 arg6, u8 arg7, u8 arg8);
// func_8011C274: exe/WWFNoMercyRecomp/src/main/native/native_rom_arena_widgets_anim.cpp -- Clean native C++ draw_effect_sprite_frame
void awa_draw_effect_sprite_frame(P<P<void>> list, u32 frame_index, P<void> sprite);
// func_8011C2CC: exe/WWFNoMercyRecomp/src/main/native/native_rom_pfs_menus_combat.cpp -- Clean native C++ fill_grey_strip_vertices
void pmc_fill_grey_strip_vertices(P<void> vtx, s32 arg1, s32 arg2, s32 arg3, s32 arg4, u8 arg5, u8 arg6, u8 arg7, u8 arg8);
// func_8011C328: exe/WWFNoMercyRecomp/src/main/native/native_rom_lookup_dispatch.cpp -- Clean native C++ build_part_option_row
s32 lkd_build_part_option_row(s32 widget, s32 row, P<void> editor);
// func_8011C32C: exe/WWFNoMercyRecomp/src/main/native/native_rom_arena_widgets_anim.cpp -- Clean native C++ draw_effect_sprite_80131930
void awa_draw_effect_sprite_80131930(P<P<void>> list);
// func_8011C39C: exe/WWFNoMercyRecomp/src/main/native/native_rom_misc_helpers.cpp -- Clean native C++ fill_grey_textured_vertex
void misc_fill_grey_textured_vertex(P<void> vtx, s32 arg1, s32 arg2, s32 arg3, s32 arg4, u8 level);
// func_8011C3D8: exe/WWFNoMercyRecomp/src/main/native/native_rom_audio_gfx_menus.cpp -- Clean native C++ fill_white_black_quad_from_spans
void agm_fill_white_black_quad_from_spans(P<void> vtx, P<void> xs, P<void> ys, s32 arg3, s32 arg4, s32 arg5, s32 arg6);
// func_8011C3E4: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_loops_combat.cpp -- Clean native C++ rope_walk_at_end
s32 glc_rope_walk_at_end(P<void> wrestler, s32 other, s32 dpad);
// func_8011C3E4_ovl_b: exe/WWFNoMercyRecomp/src/main/native/native_rom_overlays_b.cpp -- Clean native C++ draw_burst_sprite_frame
void ovl_draw_burst_sprite_frame(P<s32> arg0, s32 arg1);
// func_8011C440: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_combat_editor.cpp -- Clean native C++ draw_effect_burst
void gce_draw_effect_burst(P<P<void>> list, P<void> record);
// func_8011C458: exe/WWFNoMercyRecomp/src/main/native/native_rom_pfs_menus_combat.cpp -- Clean native C++ bone_screen_position
void pmc_bone_screen_position(s32 bone, s32 alternate, P<f32> x, P<f32> y);
// func_8011C49C: exe/WWFNoMercyRecomp/src/main/native/native_rom_quads_combat_save.cpp -- Clean native C++ fill_coloured_quad_vertices
void qcs_fill_coloured_quad_vertices(P<void> vtx, s32 arg1, s32 arg2, s32 arg3, u16 arg4, u8 r, u8 g, u8 b, u8 a);
// func_8011C510: exe/WWFNoMercyRecomp/src/main/native/native_rom_engine_utils.cpp -- Clean native C++ blocked_ahead
s32 eng_blocked_ahead(s32 wrestler, P<void> arg1);
// func_8011C524: exe/WWFNoMercyRecomp/src/main/native/native_rom_quads_combat_save.cpp -- Clean native C++ fill_top_tinted_quad_vertices
void qcs_fill_top_tinted_quad_vertices(P<void> vtx, s32 arg1, s32 arg2, s32 arg3, u16 arg4, u8 r, u8 g, u8 b, u8 a);
// func_8011C5AC: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_combat_editor.cpp -- Clean native C++ pick_whip_target
s32 gce_pick_whip_target(s32 step);
// func_8011C5B0: exe/WWFNoMercyRecomp/src/main/native/native_rom_menus_widgets.cpp -- Clean native C++ clear_screen_39_slots
void mn_clear_screen_39_slots(void);
// func_8011C5D4: exe/WWFNoMercyRecomp/src/main/native/native_rom_hud_tiles_menus_ai.cpp -- Clean native C++ draw_label_quad
s32 htm_draw_label_quad(P<P<s32>> display_list, s32 points, P<void> picture, P<void> wobble_x, P<void> wobble_y, s32 corner_mode, s32 lit);
// func_8011C638: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_combat_fx.cpp -- Clean native C++ set_preview_part_colours
s32 gcf_set_preview_part_colours(P<void> editor, s32 part, s32 first, s32 second, u8 which);
// func_8011C858: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_ai_menus.cpp -- Clean native C++ place_part_colour_markers
s32 gam_place_part_colour_markers(s32 part, s32 first, s32 second, s32 which);
// func_8011C8C0: exe/WWFNoMercyRecomp/src/main/native/native_rom_engine_utils.cpp -- Clean native C++ draw_row_wobbling_quad
void eng_draw_row_wobbling_quad(P<s32> display_list, P<void> row, s32 row_style_point, s32 point_b);
// func_8011C948: exe/WWFNoMercyRecomp/src/main/native/native_rom_pfs_menus_combat.cpp -- Clean native C++ draw_quad
void pmc_draw_quad(P<P<s32>> display_list, s32 x0, s32 arg2, s32 arg3, s32 arg4, s32 s0, s32 t0, s32 s1, s32 t1);
// func_8011C9CC: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_wrestler_menus.cpp -- Clean native C++ wrestler_state_208_shove_through_door
void gwm_wrestler_state_208_shove_through_door(P<void> step);
// func_8011CA60: exe/WWFNoMercyRecomp/src/main/native/native_rom_tournament_fx_save.cpp -- Clean native C++ draw_quad_from_spans
void tfs_draw_quad_from_spans(P<P<s32>> display_list, s32 xs, s32 ys, s32 s0, s32 t0, s32 s1, s32 t1);
// func_8011CB64: exe/WWFNoMercyRecomp/src/main/native/native_rom_story_scheduler_draw.cpp -- Clean native C++ draw_coloured_quad
void ssd_draw_coloured_quad(P<P<s32>> display_list, s32 arg1, s32 arg2, s32 arg3, s32 arg4, s32 r, s32 g, s32 b, s32 arg8, s32 arg9);
// func_8011CB7C: exe/WWFNoMercyRecomp/src/main/native/native_rom_clean_final_goto.cpp -- Clean native C++ update_part_colour_bars
s32 cfg_update_part_colour_bars(s32 editor, s32 part, s32 first, s32 second, s32 in_a, s32 in_b);
// func_8011CB80: exe/WWFNoMercyRecomp/src/main/native/native_rom_combat_ai_audio.cpp -- Clean native C++ draw_effect_record_sprite
void caa_draw_effect_record_sprite(s32 list, P<void> record, s32 frame_index);
// func_8011CC08: exe/WWFNoMercyRecomp/src/main/native/native_rom_bones_rules_combat.cpp -- Clean native C++ wrestler_state_209_shoved_through_door
void brc_wrestler_state_209_shoved_through_door(P<void> step);
// func_8011CC80: exe/WWFNoMercyRecomp/src/main/native/native_rom_wrestler_helpers.cpp -- Clean native C++ body_part_health
f32 wh_body_part_health(P<void> wrestler, s32 part);
// func_8011CCAC: exe/WWFNoMercyRecomp/src/main/native/native_rom_wrestler_helpers.cpp -- Clean native C++ add_to_body_part_health
void wh_add_to_body_part_health(s32 wrestler, s32 part, f32 amount);
// func_8011CCF0: exe/WWFNoMercyRecomp/src/main/native/native_rom_wrestler_anim.cpp -- Clean native C++ tick_meter_bit_5_timer
void wrs_tick_meter_bit_5_timer(P<void> wrestler, s32 mode);
// func_8011CD3C: exe/WWFNoMercyRecomp/src/main/native/native_rom_wrestler_helpers.cpp -- Clean native C++ effective_stamina
s32 wh_effective_stamina(P<void> wrestler);
// func_8011CD58: exe/WWFNoMercyRecomp/src/main/native/native_rom_quads_combat_save.cpp -- Clean native C++ narrow_span_to_width
s32 qcs_narrow_span_to_width(P<void> picture, P<void> span, s32 full);
// func_8011CD60: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_loops_combat.cpp -- Clean native C++ add_to_stamina
void glc_add_to_stamina(P<void> wrestler, s32 amount, s32 mode);
// func_8011CDE4: exe/WWFNoMercyRecomp/src/main/native/native_rom_story_scheduler_draw.cpp -- Clean native C++ pick_effect_colour
void ssd_pick_effect_colour(P<void> record);
// func_8011CDF8: exe/WWFNoMercyRecomp/src/main/native/native_rom_gfx_text_audio.cpp -- Clean native C++ narrow_span_to_width_right
s32 gta_narrow_span_to_width_right(P<void> picture, P<void> span, s32 full);
// func_8011CF14: exe/WWFNoMercyRecomp/src/main/native/native_rom_quads_combat_save.cpp -- Clean native C++ tick_rest_recovery
void qcs_tick_rest_recovery(P<void> wrestler, s32 mode);
// func_8011CF50: exe/WWFNoMercyRecomp/src/main/native/native_rom_bones_rules_combat.cpp -- Clean native C++ draw_effect_record
void brc_draw_effect_record(P<P<void>> list, P<void> record);
// func_8011CF9C: exe/WWFNoMercyRecomp/src/main/native/native_crowd.cpp -- the WWE '13 crowd: a landed move's excitement (its spirit) as a WWE '13 reaction; the original first, unchanged
void crowd_move(P<void> attacker, P<void> man, P<void> holder);
// func_8011CFD8: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_ai_menus.cpp -- Clean native C++ preview_part_state
s32 gam_preview_part_state(P<void> editor, s32 kind);
// func_8011D05C: exe/WWFNoMercyRecomp/src/main/native/native_crowd.cpp -- the WWE '13 crowd: SPECIAL lit as a reaction and that man's crowd level; the original first, unchanged
void crowd_add_to_spirit(P<void> wrestler, s32 amount);
// func_8011D05C_ovl_b: exe/WWFNoMercyRecomp/src/main/native/native_rom_overlays_a.cpp -- Clean native C++ add_effect_records_from_set
s32 ovl_add_effect_records_from_set(P<void> arg0, P<P<u8>> arg1, s32 arg2, s32 arg3);
// func_8011D100: exe/WWFNoMercyRecomp/src/main/native/native_rom_gfx_editor_ai.cpp -- Clean native C++ update_spirit_meter
s32 gea_update_spirit_meter(P<void> wrestler, u32 mode);
// func_8011D194: exe/WWFNoMercyRecomp/src/main/native/native_rom_menus_widgets.cpp -- Clean native C++ set_part_edit_recheck_flag
void mn_set_part_edit_recheck_flag(void);
// func_8011D1A4: exe/WWFNoMercyRecomp/src/main/native/native_rom_hud_flash_story.cpp -- Clean native C++ glide_page_box_to
void hfs_glide_page_box_to(s32 x, s32 y, s32 width, s32 height);
// func_8011D328: exe/WWFNoMercyRecomp/src/main/native/native_rom_wrestler_anim.cpp -- Clean native C++ hud_spirit_values
s32 wrs_hud_spirit_values(s32 slot, P<u16> meter_out, P<u16> timer_out);
// func_8011D36C: exe/WWFNoMercyRecomp/src/main/native/native_rom_menus_pages.cpp -- Clean native C++ hide_page_for_preview
void menu_hide_page_for_preview(P<void> editor, P<s8> step);
// func_8011D3C0: exe/WWFNoMercyRecomp/src/main/native/native_rom_wrestler_helpers.cpp -- Clean native C++ slot_special_lit
s32 wh_slot_special_lit(s32 slot);
// func_8011D4CC: exe/WWFNoMercyRecomp/src/main/native/native_rom_gfx_text_audio.cpp -- Clean native C++ restore_page_after_preview
void gta_restore_page_after_preview(P<void> editor, P<s8> step);
// func_8011D4F8: exe/WWFNoMercyRecomp/src/main/native/native_rom_hud_flash_story.cpp -- Clean native C++ init_effect_record_objects
void hfs_init_effect_record_objects(void);
// func_8011D5C8: exe/WWFNoMercyRecomp/src/main/native/native_rom_quads_combat_save.cpp -- Clean native C++ draw_styled_text_in_span
void qcs_draw_styled_text_in_span(P<s32> display_list, s32 text, s32 style, s32 xs, s32 ys, s32 flags, s32 width);
// func_8011D5D0: exe/WWFNoMercyRecomp/src/main/native/native_rom_audio_gfx_menus.cpp -- Clean native C++ try_bring_in_run_in
s32 agm_try_bring_in_run_in(s32 slot, s32 side);
// func_8011D630: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_large_a.cpp -- Clean native C++ run_editor_question
s32 gla_run_editor_question(u32 mode, s32 editor);
// func_8011D640: exe/WWFNoMercyRecomp/src/main/native/native_rom_tournament_fx_save.cpp -- Clean native C++ init_scene_effects
void tfs_init_scene_effects(void);
// func_8011D694: exe/WWFNoMercyRecomp/src/main/native/native_rom_ai_menus_audio.cpp -- Clean native C++ draw_row_gradient_quad
void ama_draw_row_gradient_quad(P<P<s32>> list, P<void> row, P<void> top_left, P<void> bottom_right, s32 first, s32 restore);
// func_8011D728: exe/WWFNoMercyRecomp/src/main/native/native_rom_menus_widgets.cpp -- Clean native C++ clear_effect_list
void mn_clear_effect_list(void);
// func_8011D7EC: exe/WWFNoMercyRecomp/src/main/native/native_rom_wrestler_helpers.cpp -- Clean native C++ clear_run_in_bit_f1_2
void wh_clear_run_in_bit_f1_2(P<void> wrestler);
// func_8011D848: exe/WWFNoMercyRecomp/src/main/native/native_rrcam.cpp -- Royal Rumble ENTRANT CAMERA: MATCH VIEW keeps the match camera and lifts the hold of play on the entrant's walk
void rrcam_walk_in(P<void> step);
// func_8011D894: exe/WWFNoMercyRecomp/src/main/native/native_rom_clean_final_goto.cpp -- Clean native C++ load_tinted_menu_picture
s32 cfg_load_tinted_menu_picture(P<P<void>> display_list, s32 points, s32 file, P<s32> arg3, P<s32> arg4, u8 palette, u8 arg6, s32 tint);
// func_8011DAFC: exe/WWFNoMercyRecomp/src/main/native/native_rom_audio_gfx_menus.cpp -- Clean native C++ run_effect_records
void agm_run_effect_records(s32 arg0);
// func_8011DC30: exe/WWFNoMercyRecomp/src/main/native/native_rom_tournament_fx_save.cpp -- Clean native C++ trigger_effect_group
void tfs_trigger_effect_group(s32 group);
// func_8011DCD8: exe/WWFNoMercyRecomp/src/main/native/native_rom_combat_ai_audio.cpp -- Clean native C++ emit_effect_particles
void caa_emit_effect_particles(s32 frame_number);
// func_8011E028: exe/WWFNoMercyRecomp/src/main/native/native_rom_ai_menus_audio.cpp -- Clean native C++ build_scene_effects_frame
void ama_build_scene_effects_frame(s32 frame_number);
// func_8011E128: exe/WWFNoMercyRecomp/src/main/native/native_ringstage.cpp -- floor height under a wrestler (Rumble entrants and run-ins on the ramp): for a folder arena with its own walk map, return its walk map ground height instead of the stock venue's static floor table
f32 ringstage_floor_height(s32 slot);
// func_8011E274: exe/WWFNoMercyRecomp/src/main/native/native_rom_search_loops_save.cpp -- Clean native C++ ease_colour_channels
void sls_ease_colour_channels(P<s32> targets, s32 step);
// func_8011E274_ovl_d: exe/WWFNoMercyRecomp/src/main/native/native_rom_overlays_b.cpp -- Clean native C++ reload_roster_record_into_editor
void ovl_reload_roster_record_into_editor(P<void> editor, s32 parts);
// func_8011E2F0: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_combat_editor.cpp -- Clean native C++ wrestler_state_112_over_top_rope
void gce_wrestler_state_112_over_top_rope(P<void> step);
// func_8011E304: exe/WWFNoMercyRecomp/src/main/native/native_rom_camera.cpp -- Clean native C++ ease_light_colour
void cam_ease_light_colour(s32 r, s32 g, s32 b, s32 step);
// func_8011E33C: exe/WWFNoMercyRecomp/src/main/native/native_rom_camera.cpp -- Clean native C++ add_light_colour
void cam_add_light_colour(s32 dr, s32 dg, s32 db);
// func_8011E3AC: exe/WWFNoMercyRecomp/src/main/native/native_rom_camera.cpp -- Clean native C++ set_scene_light
void cam_set_scene_light(s32 on, s32 step);
// func_8011E404: exe/WWFNoMercyRecomp/src/main/native/native_rom_hud_flash_story.cpp -- Clean native C++ set_effect_draw_flags
void hfs_set_effect_draw_flags(s32 depth);
// func_8011E510: exe/WWFNoMercyRecomp/src/main/native/native_rom_core_helpers.cpp -- Clean native C++ load_actor_looks
void core_load_actor_looks(P<void> record);
// func_8011E558: exe/WWFNoMercyRecomp/src/main/native/native_rom_engine_utils.cpp -- Clean native C++ load_actor_looks_cleared
void eng_load_actor_looks_cleared(s32 record);
// func_8011E5A4: exe/WWFNoMercyRecomp/src/main/native/native_rom_misc_helpers.cpp -- Clean native C++ load_actor_looks_for_scene
void misc_load_actor_looks_for_scene(s32 record);
// func_8011E5D8: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_ai_menus.cpp -- Clean native C++ walk_scene_actor_to_target
void gam_walk_scene_actor_to_target(s32 actor);
// func_8011E624: exe/WWFNoMercyRecomp/src/main/native/native_rom_hud_flash_story.cpp -- Clean native C++ draw_scroll_bar_row
void hfs_draw_scroll_bar_row(P<P<void>> display_list, P<void> row);
// func_8011E748_ovl_c: exe/WWFNoMercyRecomp/src/main/native/native_rom_overlays_a.cpp -- Clean native C++ field_box_rect
void ovl_field_box_rect(s32 box, s32 field, P<void> out);
// func_8011E804: exe/WWFNoMercyRecomp/src/main/native/native_rom_menus_widgets.cpp -- Clean native C++ menu_box_rect
void mn_menu_box_rect(s32 n, P<void> rect);
// func_8011E83C: exe/WWFNoMercyRecomp/src/main/native/native_rom_gfx_editor_ai.cpp -- Clean native C++ draw_menu_frame
void gea_draw_menu_frame(P<P<void>> display_list, P<void> rect, s32 phase);
// func_8011E888: exe/WWFNoMercyRecomp/src/main/native/native_rom_gfx_text_audio.cpp -- Clean native C++ place_or_walk_scene_actor
void gta_place_or_walk_scene_actor(s32 actor);
// func_8011E8E0: exe/WWFNoMercyRecomp/src/main/native/native_rom_menus_widgets.cpp -- Clean native C++ remember_select_superstar
void mn_remember_select_superstar(s32 id, s32 costume);
// func_8011E900: exe/WWFNoMercyRecomp/src/main/native/native_rom_menus_widgets.cpp -- Clean native C++ set_select_held_pick
void mn_set_select_held_pick(s32 box, s32 row);
// func_8011E914: exe/WWFNoMercyRecomp/src/main/native/native_rom_menus_widgets.cpp -- Clean native C++ superstar_select_page_enter
void mn_superstar_select_page_enter(void);
// func_8011E91C: exe/WWFNoMercyRecomp/src/main/native/native_rom_wrestler_anim.cpp -- Clean native C++ start_actor_animation
void wrs_start_actor_animation(s32 actor);
// func_8011E93C: exe/WWFNoMercyRecomp/src/main/native/native_rom_cards_hud_sound.cpp -- Clean native C++ select_hide_frame
void chs_select_hide_frame(P<void> editor);
// func_8011E988: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_ai_menus.cpp -- Clean native C++ update_story_scene_actor
void gam_update_story_scene_actor(s32 actor);
// func_8011E9C0: exe/WWFNoMercyRecomp/src/main/native/native_rom_gfx_editor_ai.cpp -- Clean native C++ draw_framed_row
void gea_draw_framed_row(P<P<void>> display_list, P<void> row);
// func_8011EA7C: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_combat_editor.cpp -- Clean native C++ build_superstar_select
void gce_build_superstar_select(P<void> editor);
// func_8011EBB0: exe/WWFNoMercyRecomp/src/main/native/native_rom_hud_flash_story.cpp -- Clean native C++ draw_framed_box
void hfs_draw_framed_box(P<P<void>> display_list, s32 box, s32 field_label, s32 phase, s32 arg4, s32 arg5);
// func_8011ECC0: exe/WWFNoMercyRecomp/src/main/native/native_rom_tournament_fx_save.cpp -- Clean native C++ draw_frame_round_spans
void tfs_draw_frame_round_spans(P<P<void>> display_list, s32 phase, P<void> second_span, P<void> first_span);
// func_8011ED80: exe/WWFNoMercyRecomp/src/main/native/native_rom_hud_tiles_menus_ai.cpp -- Clean native C++ draw_row_number
void htm_draw_row_number(P<P<void>> display_list, P<void> menu_row);
// func_8011F22C: exe/WWFNoMercyRecomp/src/main/native/native_rom_hud_flash_story.cpp -- Clean native C++ close_superstar_select
void hfs_close_superstar_select(void);
// func_8011F2D0: exe/WWFNoMercyRecomp/src/main/native/native_rom_ai_menus_audio.cpp -- Clean native C++ wrestler_state_126_walk_to_ring_to_climb
void ama_wrestler_state_126_walk_to_ring_to_climb(P<void> step);
// func_8011F304: exe/WWFNoMercyRecomp/src/main/native/native_rom_hud_flash_story.cpp -- Clean native C++ draw_number_caption_row
void hfs_draw_number_caption_row(P<s32> display_list, P<void> row);
// func_8011F3A4: exe/WWFNoMercyRecomp/src/main/native/native_rom_ai_menus_audio.cpp -- Clean native C++ wrestler_state_150_walk_to_ropes_to_leave
void ama_wrestler_state_150_walk_to_ropes_to_leave(P<void> step);
// func_8011F3BC: exe/WWFNoMercyRecomp/src/main/native/native_rom_menus_pages.cpp -- Clean native C++ select_rebuild_frame
void menu_select_rebuild_frame(P<void> editor);
// func_8011F404: exe/WWFNoMercyRecomp/src/main/native/native_rom_menus_widgets.cpp -- Clean native C++ superstar_select_page_leave
void mn_superstar_select_page_leave(void);
// func_8011F470: exe/WWFNoMercyRecomp/src/main/native/native_rom_gfx_editor_ai.cpp -- Clean native C++ wrestler_state_164_tag_man_walk_out
void gea_wrestler_state_164_tag_man_walk_out(P<void> step);
// func_8011F590: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_wrestler_menus.cpp -- Clean native C++ wrestler_state_153_roll_away
void gwm_wrestler_state_153_roll_away(P<void> step);
// func_8011F60C: exe/WWFNoMercyRecomp/src/main/native/native_rom_menus_ai_fx_pfs.cpp -- Clean native C++ draw_select_cursor_row
void maf_draw_select_cursor_row(P<P<void>> display_list, P<void> row, s32 low_byte);
// func_8011F8D8: exe/WWFNoMercyRecomp/src/main/native/native_rom_clean_final_goto.cpp -- Clean native C++ wrestler_state_146_tag_man_back_to_apron
void cfg_wrestler_state_146_tag_man_back_to_apron(P<void> step);
// func_8011FA20: exe/WWFNoMercyRecomp/src/main/native/native_rom_quads_combat_save.cpp -- Clean native C++ draw_vs_card_title_row
void qcs_draw_vs_card_title_row(P<P<void>> display_list, P<void> row);
// func_8011FADC: exe/WWFNoMercyRecomp/src/main/native/native_rom_menus_widgets.cpp -- Clean native C++ draw_row_kind_24
void mn_draw_row_kind_24(P<s32> display_list);
// func_8011FAF0: exe/WWFNoMercyRecomp/src/main/native/native_rom_menus_ai_fx_pfs.cpp -- Clean native C++ draw_results_table_cell
void maf_draw_results_table_cell(P<s32> arg0, s32 value, s32 column, P<void> row_style_point);
// func_8011FD1C: exe/WWFNoMercyRecomp/src/main/native/native_rom_clean_final_goto.cpp -- Clean native C++ draw_results_table_row
void cfg_draw_results_table_row(P<P<void>> display_list, P<void> row);
// func_8011FD20: exe/WWFNoMercyRecomp/src/main/native/native_rom_quads_combat_save.cpp -- Clean native C++ walk_toward_angle
s32 qcs_walk_toward_angle(P<void> step, s32 angle);
// func_80120024: exe/WWFNoMercyRecomp/src/main/native/native_rom_gfx_editor_ai.cpp -- Clean native C++ select_pick_and_edit
s32 gea_select_pick_and_edit(P<void> editor);
// func_80120170: exe/WWFNoMercyRecomp/src/main/native/native_rom_menus_ai_fx_pfs.cpp -- Clean native C++ select_pick_ally
s32 maf_select_pick_ally(P<void> editor);
// func_80120288: exe/WWFNoMercyRecomp/src/main/native/native_rom_hud_tiles_menus_ai.cpp -- Clean native C++ draw_results_heading_row
s32 htm_draw_results_heading_row(P<s32> display_list, P<void> row);
// func_801202F4: exe/WWFNoMercyRecomp/src/main/native/native_rom_physics.cpp -- Clean native C++ at_ropes_back_square
s32 phys_at_ropes_back_square(P<void> wrestler);
// func_80120398: exe/WWFNoMercyRecomp/src/main/native/native_rom_weapons_rules.cpp -- Clean native C++ exempt_from_rule_400
s32 wr_exempt_from_rule_400(P<void> wrestler);
// func_801203C0: exe/WWFNoMercyRecomp/src/main/native/native_rom_gfx_editor_ai.cpp -- Clean native C++ select_pick_new_superstar
s32 gea_select_pick_new_superstar(s32 editor);
// func_801203D0: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_combat_fx.cpp -- Clean native C++ may_enter_ring
s32 gcf_may_enter_ring(P<void> wrestler);
// func_80120530: exe/WWFNoMercyRecomp/src/main/native/native_rom_tournament_fx_save.cpp -- Clean native C++ draw_row_kind_75
void tfs_draw_row_kind_75(P<P<void>> display_list, P<void> row);
// func_80120550: exe/WWFNoMercyRecomp/src/main/native/native_rom_hud_tiles_menus_ai.cpp -- Clean native C++ select_pick_for_clone
s32 htm_select_pick_for_clone(P<void> editor);
// func_80120560: exe/WWFNoMercyRecomp/src/main/native/native_rom_bones_rules_combat.cpp -- Clean native C++ compute_body_part_radii
void brc_compute_body_part_radii(P<void> wrestler);
// func_8012060C: exe/WWFNoMercyRecomp/src/main/native/native_rom_hud_flash_story.cpp -- Clean native C++ draw_title_reign_line
void hfs_draw_title_reign_line(P<s32> arg0, P<void> arg1, s32 ys, P<void> entry, s32 reign);
// func_8012069C: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_large_a.cpp -- Clean native C++ find_strike_target
s32 gla_find_strike_target(P<void> wrestler, s32 object, s32 kind);
// func_8012073C: exe/WWFNoMercyRecomp/src/main/native/native_rom_gfx_editor_ai.cpp -- Clean native C++ draw_title_history_entry
void gea_draw_title_history_entry(P<P<void>> display_list, P<void> arg1, P<void> arg2, s32 entry, s32 arg4, s32 reign, s32 arg6);
// func_80120918: exe/WWFNoMercyRecomp/src/main/native/native_rom_cards_hud_sound.cpp -- Clean native C++ draw_row_kind_79
void chs_draw_row_kind_79(P<s32> display_list, P<void> row);
// func_8012096C: exe/WWFNoMercyRecomp/src/main/native/native_rom_gfx_editor_ai.cpp -- Clean native C++ draw_pictures_across_span
void gea_draw_pictures_across_span(P<s32> list, s32 kind, P<void> span, s32 ys);
// func_80120B48: exe/WWFNoMercyRecomp/src/main/native/native_rom_engine_utils.cpp -- Clean native C++ two_column_line_places
void eng_two_column_line_places(P<void> origins, P<void> x, P<void> y, s32 line, s32 flags);
// func_80120C00: exe/WWFNoMercyRecomp/src/main/native/native_rom_hud_flash_story.cpp -- Clean native C++ draw_row_kind_7b
void hfs_draw_row_kind_7b(P<P<void>> display_list, P<void> row);
// func_80120D18: exe/WWFNoMercyRecomp/src/main/native/native_rom_arena_widgets_anim.cpp -- Clean native C++ draw_row_kind_83
void awa_draw_row_kind_83(P<P<void>> display_list, P<void> row);
// func_80120D1C: exe/WWFNoMercyRecomp/src/main/native/native_rom_clean_final_goto.cpp -- Clean native C++ select_pick_change_stable
s32 cfg_select_pick_change_stable(s32 editor);
// func_80120D98: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_combat_editor.cpp -- Clean native C++ build_action_target_list
void gce_build_action_target_list(P<void> wrestler, s32 arg1, u32 kind, s32 list);
// func_80121080: exe/WWFNoMercyRecomp/src/main/native/native_rom_menus_pages.cpp -- Clean native C++ draw_row_kind_31
void menu_draw_row_kind_31(P<s32> display_list, P<void> row);
// func_801210C4: exe/WWFNoMercyRecomp/src/main/native/native_rom_gfx_editor_ai.cpp -- Clean native C++ draw_row_kind_33
void gea_draw_row_kind_33(P<s32> display_list, P<void> row);
// func_801211D4: exe/WWFNoMercyRecomp/src/main/native/native_rom_gfx_editor_ai.cpp -- Clean native C++ draw_row_kind_34
void gea_draw_row_kind_34(P<s32> display_list, P<void> row);
// func_801211F8: exe/WWFNoMercyRecomp/src/main/native/native_rom_hud_flash_story.cpp -- Clean native C++ knock_men_off_apron
void hfs_knock_men_off_apron(P<void> wrestler, s32 hit_flags);
// func_801212D8: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_combat_editor.cpp -- Clean native C++ draw_keyboard_keys_row
void gce_draw_keyboard_keys_row(P<P<s32>> display_list, P<void> row);
// func_80121330: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_large_b.cpp -- Clean native C++ apply_strike_to_target
void glb_apply_strike_to_target(P<void> attacker, s32 target, s32 hit_flags);
// func_80121A6C: exe/WWFNoMercyRecomp/src/main/native/native_rom_audio_gfx_menus.cpp -- Clean native C++ fill_select_record
void agm_fill_select_record(P<void> editor, s32 id, s32 costume, s32 arg3);
// func_80121B5C: exe/WWFNoMercyRecomp/src/main/native/native_rom_search_loops_save.cpp -- Clean native C++ find_select_box_of_id
void sls_find_select_box_of_id(s32 id, P<s32> box, P<s32> row, s32 box_count, P<void> boxes);
// func_80121BD0: exe/WWFNoMercyRecomp/src/main/native/native_rom_search_loops_save.cpp -- Clean native C++ select_cursor_glide
void sls_select_cursor_glide(s32 which);
// func_80121CE4: exe/WWFNoMercyRecomp/src/main/native/native_rom_quads_combat_save.cpp -- Clean native C++ select_backdrop_widgets
void qcs_select_backdrop_widgets(s32 show);
// func_80121E68: exe/WWFNoMercyRecomp/src/main/native/native_rom_menus_ai_fx_pfs.cpp -- Clean native C++ select_title_widgets
void maf_select_title_widgets(s32 show);
// func_8012201C: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_combat_editor.cpp -- Clean native C++ resolve_strike_reversal
s32 gce_resolve_strike_reversal(P<void> man, P<void> attacker);
// func_80122410: exe/WWFNoMercyRecomp/src/main/native/native_rom_clean_final_goto.cpp -- Clean native C++ draw_button_layout_row
void cfg_draw_button_layout_row(P<P<void>> display_list, P<void> row);
// func_80122480: exe/WWFNoMercyRecomp/src/main/native/native_rom_weapons_rules.cpp -- Clean native C++ call_weapon_disqualification
void wr_call_weapon_disqualification(P<void> attacker, P<void> man);
// func_8012253C: exe/WWFNoMercyRecomp/src/main/native/native_rom_arena_widgets_anim.cpp -- Clean native C++ spirit_chance_roll
s32 awa_spirit_chance_roll(P<void> wrestler);
// func_801225CC: exe/WWFNoMercyRecomp/src/main/native/native_rom_pfs_menus_combat.cpp -- Clean native C++ mark_attacker_side
void pmc_mark_attacker_side(P<void> man, s32 attacker);
// func_8012265C: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_ai_menus.cpp -- Clean native C++ mark_dive_from_behind
void gam_mark_dive_from_behind(P<void> diver, P<void> man, s32 skip_back_moves);
// func_801227A4: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_ai_menus.cpp -- Clean native C++ roll_move_aftermath
s32 gam_roll_move_aftermath(P<void> mover, P<void> attacker, P<void> man, s32 kind);
// func_80122978: exe/WWFNoMercyRecomp/src/main/native/native_rom_hud_flash_story.cpp -- Clean native C++ draw_label_text_picture
void hfs_draw_label_text_picture(P<s32> arg0, P<void> arg2, s32 text, s32 style, s32 wobble);
// func_80122AB0: exe/WWFNoMercyRecomp/src/main/native/native_rom_engine_utils.cpp -- Clean native C++ tick_e3_timer
void eng_tick_e3_timer(P<void> wrestler, s32 mode);
// func_80122ABC: exe/WWFNoMercyRecomp/src/main/native/native_rom_quads_combat_save.cpp -- Clean native C++ draw_row_text_label
void qcs_draw_row_text_label(P<s32> display_list, s32 arg1, s32 arg2, s32 text_id, s32 style, s32 wobble);
// func_80122B18: exe/WWFNoMercyRecomp/src/main/native/native_rom_core_helpers.cpp -- Clean native C++ push_out_of_walls_striking
void core_push_out_of_walls_striking(P<void> wrestler);
// func_80122B40: exe/WWFNoMercyRecomp/src/main/native/native_rom_menus_pages.cpp -- Clean native C++ draw_row_text_from_table
void menu_draw_row_text_from_table(P<s32> dl, s32 row, s32 quads, s32 index, s32 style);
// func_80122B6C: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_combat_fx.cpp -- Clean native C++ wrestler_state_26_running_corner_attack
void gcf_wrestler_state_26_running_corner_attack(P<void> step);
// func_80122BA4: exe/WWFNoMercyRecomp/src/main/native/native_rom_gfx_text_audio.cpp -- Clean native C++ draw_row_text_by_label_table
s32 gta_draw_row_text_by_label_table(P<s32> dl, s32 row, s32 quads, s32 index, s32 style);
// func_80122BF8: exe/WWFNoMercyRecomp/src/main/native/native_rom_story_scheduler_draw.cpp -- Clean native C++ draw_wavy_button_label
u32 ssd_draw_wavy_button_label(P<P<s32>> arg0, s32 row_style_point, s32 arg2, s32 index);
// func_80122D24: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_combat_editor.cpp -- Clean native C++ wrestler_state_7_running_strike
void gce_wrestler_state_7_running_strike(P<void> step);
// func_80122D88: exe/WWFNoMercyRecomp/src/main/native/native_rom_engine_utils.cpp -- Clean native C++ draw_picture_in_quad
void eng_draw_picture_in_quad(P<s32> display_list, s32 picture, s32 xs, s32 ys);
// func_80122E08: exe/WWFNoMercyRecomp/src/main/native/native_rom_menus_ai_fx_pfs.cpp -- Clean native C++ draw_text_button_row
s32 maf_draw_text_button_row(P<s32> display_list, P<void> row, s32 low_byte);
// func_80122FBC: exe/WWFNoMercyRecomp/src/main/native/native_rom_menus_ai_fx_pfs.cpp -- Clean native C++ draw_pulsing_row_frame
void maf_draw_pulsing_row_frame(P<P<void>> display_list, P<void> row, P<void> rect);
// func_80123058: exe/WWFNoMercyRecomp/src/main/native/native_rom_clean_final_goto.cpp -- Clean native C++ wrestler_state_31_32_33_apron_attack
void cfg_wrestler_state_31_32_33_apron_attack(P<void> step, s32 arg2);
// func_80123074: exe/WWFNoMercyRecomp/src/main/native/native_rom_gfx_editor_ai.cpp -- Clean native C++ select_box_highlight
void gea_select_box_highlight(s32 box, s32 half, s32 on, s32 id);
// func_80123288: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_combat_editor.cpp -- Clean native C++ wrestler_state_34_striking
void gce_wrestler_state_34_striking(P<void> step);
// func_801232A4: exe/WWFNoMercyRecomp/src/main/native/native_rom_combat_ai_audio.cpp -- Clean native C++ draw_screen_39_slot_row
void caa_draw_screen_39_slot_row(P<s32> display_list, P<void> row, s32 slot);
// func_80123318: exe/WWFNoMercyRecomp/src/main/native/native_rom_hud_tiles_menus_ai.cpp -- Clean native C++ show_select_info
void htm_show_select_info(P<void> editor, u32 extra);
// func_801237A4: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_combat_fx.cpp -- Clean native C++ wrestler_state_35_strike_follow_up
void gcf_wrestler_state_35_strike_follow_up(P<void> step);
// func_8012394C: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_loops_combat.cpp -- Clean native C++ wrestler_state_36_strike_running_man
void glc_wrestler_state_36_strike_running_man(P<void> step);
// func_80123A78: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_ai_menus.cpp -- Clean native C++ wrestler_state_37_getting_up_from_knockdown
void gam_wrestler_state_37_getting_up_from_knockdown(P<void> step);
// func_80123BD4: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_combat_editor.cpp -- Clean native C++ wrestler_state_40_97_98_strike_lying_man
void gce_wrestler_state_40_97_98_strike_lying_man(P<void> step);
// func_80123E40: exe/WWFNoMercyRecomp/src/main/native/native_rom_pfs_menus_combat.cpp -- Clean native C++ select_picture_widgets
void pmc_select_picture_widgets(s32 show);
// func_80123FDC: exe/WWFNoMercyRecomp/src/main/native/native_rom_gfx_editor_ai.cpp -- Clean native C++ wrestler_state_38_39_weapon_strike
void gea_wrestler_state_38_39_weapon_strike(P<void> step);
// func_80124060: exe/WWFNoMercyRecomp/src/main/native/native_rom_cards_hud_sound.cpp -- Clean native C++ load_superstar_into_editor
void chs_load_superstar_into_editor(s32 edit, s32 id, s32 costume);
// func_801240AC: exe/WWFNoMercyRecomp/src/main/native/native_rom_quads_combat_save.cpp -- Clean native C++ cursor_row_title_index
s32 qcs_cursor_row_title_index(void);
// func_801240D4: exe/WWFNoMercyRecomp/src/main/native/native_rom_menus_pages.cpp -- Clean native C++ load_editor_record_and_moves
void menu_load_editor_record_and_moves(s32 editor, s32 id, s32 costume);
// func_801240F4: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_loops_combat.cpp -- Clean native C++ wrestler_state_8_running_weapon_strike
void glc_wrestler_state_8_running_weapon_strike(P<void> step);
// func_8012412C: exe/WWFNoMercyRecomp/src/main/native/native_rom_hud_tiles_menus_ai.cpp -- Clean native C++ draw_option_row
void htm_draw_option_row(P<P<void>> display_list, P<void> row, s32 low_byte);
// func_80124148: exe/WWFNoMercyRecomp/src/main/native/native_rom_story_scheduler_draw.cpp -- Clean native C++ list_stable_boxes
void ssd_list_stable_boxes(P<void> editor, P<u8> out);
// func_801241E0: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_wrestler_menus.cpp -- Clean native C++ wrestler_state_41_42_stomp_downed_man
void gwm_wrestler_state_41_42_stomp_downed_man(P<void> step);
// func_8012422C: exe/WWFNoMercyRecomp/src/main/native/native_rom_hud_tiles_menus_ai.cpp -- Clean native C++ reset_move_slots_from_moveset
void htm_reset_move_slots_from_moveset(P<void> editor);
// func_801244B0: exe/WWFNoMercyRecomp/src/main/native/native_rom_menus_ai_fx_pfs.cpp -- Clean native C++ abilities_to_move_slot_fields
void maf_abilities_to_move_slot_fields(P<void> editor);
// func_801244C0: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_loops_combat.cpp -- Clean native C++ wrestler_state_43_strike_man_in_corner
void glc_wrestler_state_43_strike_man_in_corner(P<void> step);
// func_801245F0: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_loops_combat.cpp -- Clean native C++ wrestler_state_44_strike_man_seated_in_corner
void glc_wrestler_state_44_strike_man_seated_in_corner(P<void> step);
// func_8012460C: exe/WWFNoMercyRecomp/src/main/native/native_rom_menus_ai_fx_pfs.cpp -- Clean native C++ move_slots_from_record
void maf_move_slots_from_record(P<void> editor);
// func_80124688: exe/WWFNoMercyRecomp/src/main/native/native_rom_short_helpers.cpp -- Clean native C++ empty_80124688
void sh_empty_80124688(void);
// func_80124690: exe/WWFNoMercyRecomp/src/main/native/native_rom_menus_widgets.cpp -- Clean native C++ draw_nothing_row
void mn_draw_nothing_row(void);
// func_80124698: exe/WWFNoMercyRecomp/src/main/native/native_rom_gfx_editor_ai.cpp -- Clean native C++ draw_arena_row
void gea_draw_arena_row(P<P<void>> display_list, P<void> row, s32 index);
// func_80124720: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_loops_combat.cpp -- Clean native C++ wrestler_state_191_strike_down_at_man_outside
void glc_wrestler_state_191_strike_down_at_man_outside(P<void> step);
// func_801247B4: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_combat_fx.cpp -- Clean native C++ move_slot_fields_to_abilities
void gcf_move_slot_fields_to_abilities(P<void> editor);
// func_80124850: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_loops_combat.cpp -- Clean native C++ wrestler_state_201_strike_man_on_cage_wall
void glc_wrestler_state_201_strike_man_on_cage_wall(P<void> step);
// func_80124914: exe/WWFNoMercyRecomp/src/main/native/native_rom_wrestler_anim.cpp -- Clean native C++ wobble_plate_corners
void wrs_wobble_plate_corners(s32 phase, P<void> top, P<void> bottom);
// func_80124974: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_ai_menus.cpp -- Clean native C++ wrestler_state_204_strike_from_cage_wall
void gam_wrestler_state_204_strike_from_cage_wall(P<void> step);
// func_8012499C: exe/WWFNoMercyRecomp/src/main/native/native_rom_quads_combat_save.cpp -- Clean native C++ new_superstar_defaults
void qcs_new_superstar_defaults(P<void> editor);
// func_801249AC: exe/WWFNoMercyRecomp/src/main/native/native_rom_hud_tiles_menus_ai.cpp -- Clean native C++ draw_entrant_name_plate
void htm_draw_entrant_name_plate(P<P<void>> arg0, P<void> menu_row, P<void> arg2, s32 arg3, s32 arg4, s32 arg6, s32 arg7, s32 arg8);
// func_80124AA4: exe/WWFNoMercyRecomp/src/main/native/native_rom_clean_final_goto.cpp -- Clean native C++ costume_copy_page_enter
void cfg_costume_copy_page_enter(P<void> editor);
// func_80124AE4: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_large_b.cpp -- Clean native C++ wrestler_state_45_hit_reaction
void glb_wrestler_state_45_hit_reaction(P<void> step);
// func_80124E50: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_ai_menus.cpp -- Clean native C++ draw_entrant_menu_row
void gam_draw_entrant_menu_row(P<P<void>> list, P<void> entrant);
// func_801250C4: exe/WWFNoMercyRecomp/src/main/native/native_rom_pfs_menus_combat.cpp -- Clean native C++ hit_reaction_file
s32 pmc_hit_reaction_file(P<void> wrestler, s32 file);
// func_801250D0: exe/WWFNoMercyRecomp/src/main/native/native_rom_ai_menus_audio.cpp -- Clean native C++ draw_league_result_cells
void ama_draw_league_result_cells(P<P<void>> display_list, s32 arg1, s32 arg2, s32 arg3, s32 arg4);
// func_80125190: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_wrestler_menus.cpp -- Clean native C++ wrestler_state_129_grapple_reversed_attacker
void gwm_wrestler_state_129_grapple_reversed_attacker(P<void> step);
// func_80125270: exe/WWFNoMercyRecomp/src/main/native/native_rom_arena_widgets_anim.cpp -- Clean native C++ costume_copy_page_leave
s32 awa_costume_copy_page_leave(void);
// func_801252B0: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_combat_editor.cpp -- Clean native C++ draw_league_table_row
void gce_draw_league_table_row(P<P<void>> display_list, P<void> row);
// func_80125314: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_combat_editor.cpp -- Clean native C++ costume_copy_page_run
void gce_costume_copy_page_run(P<void> editor);
// func_801254C4: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_wrestler_menus.cpp -- Clean native C++ wrestler_state_130_grapple_reverser
void gwm_wrestler_state_130_grapple_reverser(P<void> step);
// func_80125748: exe/WWFNoMercyRecomp/src/main/native/native_rom_combat_ai_audio.cpp -- Clean native C++ steer_reversed_grapple_pair
void caa_steer_reversed_grapple_pair(P<void> wrestler, P<void> man, s32 buttons);
// func_80125864: exe/WWFNoMercyRecomp/src/main/native/native_rom_clean_final_goto.cpp -- Clean native C++ draw_row_kind_14
void cfg_draw_row_kind_14(P<P<void>> display_list, P<void> row);
// func_80125900: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_combat_editor.cpp -- Clean native C++ wrestler_state_80_front_grapple_attempt
void gce_wrestler_state_80_front_grapple_attempt(P<void> step);
// func_80125B90: exe/WWFNoMercyRecomp/src/main/native/native_rom_hud_tiles_menus_ai.cpp -- Clean native C++ moves_subcategory_page_enter
void htm_moves_subcategory_page_enter(P<void> editor);
// func_80125D44: exe/WWFNoMercyRecomp/src/main/native/native_rom_combat_ai_audio.cpp -- Clean native C++ start_grab_animation
void caa_start_grab_animation(P<void> step);
// func_80125DF4: exe/WWFNoMercyRecomp/src/main/native/native_rom_menus_ai_fx_pfs.cpp -- Clean native C++ draw_order_row_marker
void maf_draw_order_row_marker(P<P<void>> display_list, P<void> row);
// func_80125F5C: exe/WWFNoMercyRecomp/src/main/native/native_rom_quads_combat_save.cpp -- Clean native C++ grab_blocked_by_wall
s32 qcs_grab_blocked_by_wall(P<void> step);
// func_801260A4: exe/WWFNoMercyRecomp/src/main/native/native_rom_hud_tiles_menus_ai.cpp -- Clean native C++ try_double_team_catch_runner
s32 htm_try_double_team_catch_runner(P<void> step);
// func_801260FC: exe/WWFNoMercyRecomp/src/main/native/native_rom_arena_widgets_anim.cpp -- Clean native C++ moves_subcategory_page_leave
s32 awa_moves_subcategory_page_leave(void);
// func_80126178: exe/WWFNoMercyRecomp/src/main/native/native_rom_hud_tiles_menus_ai.cpp -- Clean native C++ moves_subcategory_page_run
void htm_moves_subcategory_page_run(s32 editor);
// func_801262C4: exe/WWFNoMercyRecomp/src/main/native/native_rom_audio_gfx_menus.cpp -- Clean native C++ draw_grey_strip
void agm_draw_grey_strip(P<P<s32>> display_list, s32 arg1, s32 arg2, s32 arg3, s32 arg4);
// func_80126384: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_large_c.cpp -- Clean native C++ find_grab_target
s32 glc2_find_grab_target(P<void> grabber);
// func_80126400: exe/WWFNoMercyRecomp/src/main/native/native_rom_hud_tiles_menus_ai.cpp -- Clean native C++ move_slots_page_enter
void htm_move_slots_page_enter(s32 editor);
// func_80126418: exe/WWFNoMercyRecomp/src/main/native/native_rom_bones_rules_combat.cpp -- Clean native C++ draw_bracket_match_entrant
void brc_draw_bracket_match_entrant(P<s32> arg0, s32 menu_row, P<void> line, P<void> points, P<void> match, s32 flags);
// func_801264E8: exe/WWFNoMercyRecomp/src/main/native/native_rom_tournament_fx_save.cpp -- Clean native C++ draw_bracket_final_plates
void tfs_draw_bracket_final_plates(P<s32> arg0, s32 menu_row, s32 match, s32 flags);
// func_80126624: exe/WWFNoMercyRecomp/src/main/native/native_rom_combat_ai_audio.cpp -- Clean native C++ draw_bracket_row
void caa_draw_bracket_row(P<P<s32>> display_list, P<void> row);
// func_80126864: exe/WWFNoMercyRecomp/src/main/native/native_rom_wrestler_anim.cpp -- Clean native C++ move_slots_page_leave
s32 wrs_move_slots_page_leave(void);
// func_801268F0: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_combat_editor.cpp -- Clean native C++ move_slots_page_run
void gce_move_slots_page_run(s32 editor);
// func_80126904: exe/WWFNoMercyRecomp/src/main/native/native_rom_clean_final_goto.cpp -- Clean native C++ draw_two_sides_row
void cfg_draw_two_sides_row(P<P<s32>> display_list, P<void> row);
// func_801269DC: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_large_a.cpp -- Clean native C++ pick_grab_outcome
s32 gla_pick_grab_outcome(s32 grabber, s32 man);
// func_80126D88: exe/WWFNoMercyRecomp/src/main/native/native_rom_menus_ai_fx_pfs.cpp -- Clean native C++ show_favorite_mark
void maf_show_favorite_mark(s32 arg0, s32 arg1, s32 arg2);
// func_80126EEC: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_ai_menus.cpp -- Clean native C++ start_grapple_by_place
void gam_start_grapple_by_place(s32 grabber, P<void> man);
// func_80126FFC: exe/WWFNoMercyRecomp/src/main/native/native_rom_quads_combat_save.cpp -- Clean native C++ subcategory_first_slot
s32 qcs_subcategory_first_slot(s32 category, s32 sub, s32 unused_a2);
// func_80127048: exe/WWFNoMercyRecomp/src/main/native/native_rom_search_loops_save.cpp -- Clean native C++ find_move_slot
s32 sls_find_move_slot(s32 category, s32 sub, s32 slot);
// func_801270BC: exe/WWFNoMercyRecomp/src/main/native/native_rom_ai_menus_audio.cpp -- Clean native C++ move_slot_files
void ama_move_slot_files(P<s16> out, s32 category, s32 sub, s32 slot);
// func_80127108: exe/WWFNoMercyRecomp/src/main/native/native_rom_hud_ui.cpp -- Clean native C++ two_digit_number_string
s32 ui_two_digit_number_string(s32 number);
// func_80127120: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_loops_combat.cpp -- Clean native C++ card_info_text
s32 glc_card_info_text(s32 label);
// func_8012712C: exe/WWFNoMercyRecomp/src/main/native/native_rom_quads_combat_save.cpp -- Clean native C++ try_join_double_team
s32 qcs_try_join_double_team(P<void> partner, P<void> man);
// func_801271D4: exe/WWFNoMercyRecomp/src/main/native/native_rom_story_scheduler_draw.cpp -- Clean native C++ move_slot_files_at
void ssd_move_slot_files_at(P<s16> out, s32 index);
// func_80127214: exe/WWFNoMercyRecomp/src/main/native/native_rom_audio_gfx_menus.cpp -- Clean native C++ start_double_team_move
void agm_start_double_team_move(P<void> lead, P<void> partner, s32 man, s32 flags);
// func_80127274: exe/WWFNoMercyRecomp/src/main/native/native_rom_story_scheduler_draw.cpp -- Clean native C++ draw_field_box_text
void ssd_draw_field_box_text(P<s32> arg0, P<void> arg1, P<void> arg2, s32 arg3, s32 arg4, s32 picture, s32 arg6, s32 min_width, s32 mode);
// func_801272A4: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_loops_combat.cpp -- Clean native C++ move_list_entry
void glc_move_list_entry(P<void> out, s32 n, P<s16> files);
// func_80127390: exe/WWFNoMercyRecomp/src/main/native/native_rom_clean_final_goto.cpp -- Clean native C++ wrestler_state_81_grapple_attacker
void cfg_wrestler_state_81_grapple_attacker(s32 step);
// func_80127428: exe/WWFNoMercyRecomp/src/main/native/native_rom_menus_pages.cpp -- Clean native C++ choice_list_slot_of_value
s32 menu_choice_list_slot_of_value(s32 value);
// func_8012743C: exe/WWFNoMercyRecomp/src/main/native/native_rom_hud_tiles_menus_ai.cpp -- Clean native C++ show_move_info
void htm_show_move_info(P<u8> move, s32 index, u32 arg2);
// func_80127478: exe/WWFNoMercyRecomp/src/main/native/native_rom_hud_tiles_menus_ai.cpp -- Clean native C++ draw_field_choice_cell
void htm_draw_field_choice_cell(P<s32> arg0, P<void> arg1, s32 arg2, s32 value, s32 arg4, s32 arg5, s32 min_width, s32 mode);
// func_801277E0: exe/WWFNoMercyRecomp/src/main/native/native_rom_menus_ai_fx_pfs.cpp -- Clean native C++ show_move_rating
void maf_show_move_rating(P<u8> move, s32 index, s32 arg3);
// func_80127880: exe/WWFNoMercyRecomp/src/main/native/native_rom_hud_ui.cpp -- Clean native C++ profile_choice_text_id
u32 ui_profile_choice_text_id(s32 kind, s32 index);
// func_801278B0: exe/WWFNoMercyRecomp/src/main/native/native_rom_hud_ui.cpp -- Clean native C++ listed_choice_text_id
u32 ui_listed_choice_text_id(s32 index);
// func_801278C4: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_large_a.cpp -- Clean native C++ wrestler_state_82_grappled_man
void gla_wrestler_state_82_grappled_man(P<void> step);
// func_801278DC: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_combat_fx.cpp -- Clean native C++ draw_profile_field_row
void gcf_draw_profile_field_row(P<s32> arg0, P<void> menu_row, s32 arg2, s32 kind, s32 arg4, s32 arg5);
// func_80127AD0: exe/WWFNoMercyRecomp/src/main/native/native_rom_arena_widgets_anim.cpp -- Clean native C++ fade_move_info
void awa_fade_move_info(s32 index, s32 fade);
// func_80127BD0: exe/WWFNoMercyRecomp/src/main/native/native_rom_hud_tiles_menus_ai.cpp -- Clean native C++ move_choice_page_enter
void htm_move_choice_page_enter(P<void> editor);
// func_80127DCC: exe/WWFNoMercyRecomp/src/main/native/native_rom_combat_ai_audio.cpp -- Clean native C++ start_grapple_tie_up_attacker
void caa_start_grapple_tie_up_attacker(P<void> wrestler, P<void> man);
// func_80127DCC_ovl_c: exe/WWFNoMercyRecomp/src/main/native/native_rom_overlays_b.cpp -- Clean native C++ draw_profile_row
void ovl_draw_profile_row(P<P<s32>> gfx, P<void> row);
// func_80127FD4: exe/WWFNoMercyRecomp/src/main/native/native_rom_wrestler_anim.cpp -- Clean native C++ move_choice_page_leave
void wrs_move_choice_page_leave(void);
// func_80128014: exe/WWFNoMercyRecomp/src/main/native/native_rom_gfx_editor_ai.cpp -- Clean native C++ start_grapple_tie_up_man
void gea_start_grapple_tie_up_man(P<void> wrestler, P<void> attacker);
// func_80128074: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_combat_fx.cpp -- Clean native C++ move_choice_page_run
void gcf_move_choice_page_run(s32 editor);
// func_801281FC: exe/WWFNoMercyRecomp/src/main/native/native_rom_quads_combat_save.cpp -- Clean native C++ step_grapple_tie_up_attacker
s32 qcs_step_grapple_tie_up_attacker(P<void> step);
// func_80128274: exe/WWFNoMercyRecomp/src/main/native/native_rom_lookup_dispatch.cpp -- Clean native C++ build_move_choice_row
s32 lkd_build_move_choice_row(s32 widget, s32 row);
// func_801282BC: exe/WWFNoMercyRecomp/src/main/native/native_rom_wrestler_anim.cpp -- Clean native C++ step_grapple_tie_up_man
s32 wrs_step_grapple_tie_up_man(P<void> wrestler, P<void> attacker);
// func_80128328: exe/WWFNoMercyRecomp/src/main/native/native_rom_wrestler_helpers.cpp -- Clean native C++ grapple_tie_up_steps
s32 wh_grapple_tie_up_steps(P<void> attacker, P<void> man);
// func_8012835C: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_wrestler_menus.cpp -- Clean native C++ steer_grapple_pair_by_stick
void gwm_steer_grapple_pair_by_stick(P<void> step, P<void> offset);
// func_80128384: exe/WWFNoMercyRecomp/src/main/native/native_rom_menus_ai_fx_pfs.cpp -- Clean native C++ draw_row_kind_88
void maf_draw_row_kind_88(P<P<s32>> display_list, P<void> row);
// func_8012845C: exe/WWFNoMercyRecomp/src/main/native/native_rom_arena_widgets_anim.cpp -- Clean native C++ find_move_in_files
s32 awa_find_move_in_files(s32 n, P<s16> files, P<s32> file, P<s32> index);
// func_801284EC: exe/WWFNoMercyRecomp/src/main/native/native_rom_lookup_dispatch.cpp -- Clean native C++ build_move_choice_list
s32 lkd_build_move_choice_list(P<s16> list, s32 files);
// func_8012865C: exe/WWFNoMercyRecomp/src/main/native/native_rom_wrestler_helpers.cpp -- Clean native C++ move_choice_at
s32 wh_move_choice_at(s32 row);
// func_801286A4: exe/WWFNoMercyRecomp/src/main/native/native_rom_wrestler_anim.cpp -- Clean native C++ move_choice_row
s32 wrs_move_choice_row(s32 move);
// func_801286E0: exe/WWFNoMercyRecomp/src/main/native/native_rom_wrestler_anim.cpp -- Clean native C++ move_files_total
s32 wrs_move_files_total(P<s16> files);
// func_8012872C: exe/WWFNoMercyRecomp/src/main/native/native_rom_arena_widgets_anim.cpp -- Clean native C++ draw_letter_number_label
void awa_draw_letter_number_label(P<s32> display_list, P<void> row, P<void> entry, s32 value);
// func_80128750: exe/WWFNoMercyRecomp/src/main/native/native_rom_wrestler_helpers.cpp -- Clean native C++ move_file_count
u32 wh_move_file_count(s32 file);
// func_80128770: exe/WWFNoMercyRecomp/src/main/native/native_rom_gfx_editor_ai.cpp -- Clean native C++ count_down_grapple_tie_up
s32 gea_count_down_grapple_tie_up(P<void> step);
// func_8012878C: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_large_d.cpp -- Clean native C++ stage_move_preview
void gld_stage_move_preview(s32 editor, u32 slot, P<void> move);
// func_80128800: exe/WWFNoMercyRecomp/src/main/native/native_rom_arena_widgets_anim.cpp -- Clean native C++ draw_list_string_picture
void awa_draw_list_string_picture(P<s32> display_list, P<void> row, s32 text, s32 offset);
// func_8012888C: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_large_b.cpp -- Clean native C++ pick_front_grapple_action
s32 glb_pick_front_grapple_action(P<void> step);
// func_801288B4: exe/WWFNoMercyRecomp/src/main/native/native_rom_tournament_fx_save.cpp -- Clean native C++ find_list_entry
s32 tfs_find_list_entry(P<void> list, s32 value);
// func_801288F8: exe/WWFNoMercyRecomp/src/main/native/native_rom_hud_flash_story.cpp -- Clean native C++ draw_list_highlight_bar
void hfs_draw_list_highlight_bar(P<s32> display_list, P<void> menu_row);
// func_80128A3C: exe/WWFNoMercyRecomp/src/main/native/native_rom_gfx_editor_ai.cpp -- Clean native C++ draw_text_list_row
void gea_draw_text_list_row(P<P<void>> display_list, P<void> row, s32 index);
// func_80128D2C: exe/WWFNoMercyRecomp/src/main/native/native_rom_menus_ai_fx_pfs.cpp -- Clean native C++ draw_text_list_box_row
void maf_draw_text_list_box_row(P<P<void>> display_list, P<void> row, s32 low_byte);
// func_80128F5C: exe/WWFNoMercyRecomp/src/main/native/native_rom_search_loops_save.cpp -- Clean native C++ grapple_move_starts_now
s32 sls_grapple_move_starts_now(P<void> wrestler, P<void> man, s32 move);
// func_8012906C: exe/WWFNoMercyRecomp/src/main/native/native_rom_wrestler_anim.cpp -- Clean native C++ roll_grapple_struggle
void wrs_roll_grapple_struggle(P<void> wrestler, P<void> other, s32 buttons);
// func_80129128: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_large_a.cpp -- Clean native C++ wrestler_state_89_move_turnaround_attacker
void gla_wrestler_state_89_move_turnaround_attacker(P<void> step);
// func_80129144: exe/WWFNoMercyRecomp/src/main/native/native_rom_combat_ai_audio.cpp -- Clean native C++ draw_move_row_cell_text
void caa_draw_move_row_cell_text(P<P<void>> display_list, P<s16> cells, s32 cell, s32 text, s32 width, s32 arg5, s32 flags);
// func_80129320: exe/WWFNoMercyRecomp/src/main/native/native_rom_wrestler_anim.cpp -- Clean native C++ draw_move_category_cell
void wrs_draw_move_category_cell(P<s32> arg0, P<void> menu_row, s32 index, s32 category, s32 arg4, s32 arg5);
// func_801293BC: exe/WWFNoMercyRecomp/src/main/native/native_rom_hud_ui.cpp -- Clean native C++ move_icon_string
s32 ui_move_icon_string(P<void> move);
// func_801293F4: exe/WWFNoMercyRecomp/src/main/native/native_rom_search_loops_save.cpp -- Clean native C++ move_damage_grade
s32 sls_move_damage_grade(s32 damage);
// func_80129438: exe/WWFNoMercyRecomp/src/main/native/native_rom_clean_final_goto.cpp -- Clean native C++ draw_move_slot_details
void cfg_draw_move_slot_details(P<s32> arg0, P<void> menu_row, s32 arg2, s32 arg3, s32 arg4, s32 arg5);
// func_80129750: exe/WWFNoMercyRecomp/src/main/native/native_rom_hud_flash_story.cpp -- Clean native C++ draw_move_choice_details
void hfs_draw_move_choice_details(P<s32> arg0, P<void> menu_row, s32 arg2, s32 arg3, s32 arg4);
// func_801297E0: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_combat_editor.cpp -- Clean native C++ wrestler_state_90_move_turnaround_man
void gce_wrestler_state_90_move_turnaround_man(P<void> step);
// func_8012990C: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_ai_menus.cpp -- Clean native C++ draw_move_row_bar
void gam_draw_move_row_bar(P<P<void>> display_list, P<void> menu_row, s32 label, s32 arg3, s32 arg4);
// func_80129B10: exe/WWFNoMercyRecomp/src/main/native/native_rom_hud_tiles_menus_ai.cpp -- Clean native C++ aim_move_carry
s32 htm_aim_move_carry(P<void> attacker, P<void> man);
// func_80129B2C: exe/WWFNoMercyRecomp/src/main/native/native_rom_combat_ai_audio.cpp -- Clean native C++ draw_move_list_scroll_bar
void caa_draw_move_list_scroll_bar(P<s32> display_list, P<void> menu_row, s32 arg2);
// func_80129C90: exe/WWFNoMercyRecomp/src/main/native/native_rom_story_scheduler_draw.cpp -- Clean native C++ set_move_row_colour
s32 ssd_set_move_row_colour(P<P<void>> display_list, P<void> menu_row, s32 mode);
// func_80129E08: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_combat_editor.cpp -- Clean native C++ draw_moves_page_row
void gce_draw_moves_page_row(P<s32> display_list, P<void> row, s32 row_index);
// func_80129E30: exe/WWFNoMercyRecomp/src/main/native/native_rom_quads_combat_save.cpp -- Clean native C++ walk_pair_with_move
void qcs_walk_pair_with_move(P<void> attacker, s32 man);
// func_80129F04: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_ai_menus.cpp -- Clean native C++ wrestler_state_160_running_grapple_attacker
void gam_wrestler_state_160_running_grapple_attacker(P<void> step);
// func_8012A034: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_loops_combat.cpp -- Clean native C++ wrestler_state_161_running_grappled_man
void glc_wrestler_state_161_running_grappled_man(P<void> step);
// func_8012A114: exe/WWFNoMercyRecomp/src/main/native/native_rom_gfx_editor_ai.cpp -- Clean native C++ start_double_team_join
void gea_start_double_team_join(P<void> step, s32 turn);
// func_8012A308: exe/WWFNoMercyRecomp/src/main/native/native_rom_bones_rules_combat.cpp -- Clean native C++ step_double_team_join
s32 brc_step_double_team_join(P<void> step);
// func_8012A400: exe/WWFNoMercyRecomp/src/main/native/native_rom_menus_ai_fx_pfs.cpp -- Clean native C++ attach_to_ladder
s32 maf_attach_to_ladder(P<void> wrestler);
// func_8012A4E4: exe/WWFNoMercyRecomp/src/main/native/native_rom_audio_gfx_menus.cpp -- Clean native C++ draw_label_and_value_texts
void agm_draw_label_and_value_texts(P<s32> arg0, P<void> menu_row, s32 arg2, s32 label, s32 value, s32 flags, s32 arg6);
// func_8012A648: exe/WWFNoMercyRecomp/src/main/native/native_rom_hud_tiles_menus_ai.cpp -- Clean native C++ wrestler_state_174_177_on_ladder
void htm_wrestler_state_174_177_on_ladder(P<void> step);
// func_8012A648_ovl_c: exe/WWFNoMercyRecomp/src/main/native/native_rom_overlays_a.cpp -- Clean native C++ draw_parameter_group_row
void ovl_draw_parameter_group_row(P<s32> gfx, P<void> row);
// func_8012A888: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_wrestler_menus.cpp -- Clean native C++ wrestler_state_170_mount_ladder
void gwm_wrestler_state_170_mount_ladder(P<void> step);
// func_8012A964: exe/WWFNoMercyRecomp/src/main/native/native_rom_bones_rules_combat.cpp -- Clean native C++ draw_wobbling_text_picture
void brc_draw_wobbling_text_picture(P<P<void>> display_list, s32 text, s32 arg2, s32 arg3, s32 style);
// func_8012AA4C: exe/WWFNoMercyRecomp/src/main/native/native_rom_engine_utils.cpp -- Clean native C++ player_setup_box_spans
void eng_player_setup_box_spans(P<void> def, P<void> xs, P<void> ys, s32 big);
// func_8012AAF8: exe/WWFNoMercyRecomp/src/main/native/native_rom_clean_final_goto.cpp -- Clean native C++ draw_player_setup_row
void cfg_draw_player_setup_row(P<P<void>> display_list, P<void> row);
// func_8012ABD4: exe/WWFNoMercyRecomp/src/main/native/native_rom_hud_flash_story.cpp -- Clean native C++ wrestler_state_171_step_off_ladder
void hfs_wrestler_state_171_step_off_ladder(P<void> step);
// func_8012AC9C: exe/WWFNoMercyRecomp/src/main/native/native_rom_weapons_rules.cpp -- Clean native C++ wrestler_state_172_climb_ladder_rung
void wr_state_172_climb_ladder_rung(P<void> step);
// func_8012ACFC: exe/WWFNoMercyRecomp/src/main/native/native_rom_weapons_rules.cpp -- Clean native C++ wrestler_state_173_descend_ladder_rung
void wr_state_173_descend_ladder_rung(P<void> step);
// func_8012AD00: exe/WWFNoMercyRecomp/src/main/native/native_rom_menus_pages.cpp -- Clean native C++ place_preview_actor
void menu_place_preview_actor(P<void> editor, s32 actor, s32 state, f32 x, f32 y, f32 z, s32 angle, u16 animation);
// func_8012AD5C: exe/WWFNoMercyRecomp/src/main/native/native_rom_tournament_fx_save.cpp -- Clean native C++ wrestler_state_175_climb_to_ladder_top
void tfs_wrestler_state_175_climb_to_ladder_top(P<void> step);
// func_8012ADBC: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_large_d.cpp -- Clean native C++ update_preview_scene
void gld_update_preview_scene(P<void> editor);
// func_8012ADCC: exe/WWFNoMercyRecomp/src/main/native/native_rom_tournament_fx_save.cpp -- Clean native C++ wrestler_state_176_leave_ladder_top
void tfs_wrestler_state_176_leave_ladder_top(P<void> step);
// func_8012AE3C: exe/WWFNoMercyRecomp/src/main/native/native_rom_combat_ai_audio.cpp -- Clean native C++ wrestler_state_178_hit_on_ladder
void caa_wrestler_state_178_hit_on_ladder(P<void> step);
// func_8012AF68: exe/WWFNoMercyRecomp/src/main/native/native_rom_menus_ai_fx_pfs.cpp -- Clean native C++ wrestler_state_179_181_falling_off_ladder
void maf_wrestler_state_179_181_falling_off_ladder(P<void> step, s32 arg3);
// func_8012AFB0: exe/WWFNoMercyRecomp/src/main/native/native_rom_hud_tiles_menus_ai.cpp -- Clean native C++ draw_team_size_row
void htm_draw_team_size_row(P<P<void>> display_list, P<void> row);
// func_8012B17C: exe/WWFNoMercyRecomp/src/main/native/native_rom_tournament_fx_save.cpp -- Clean native C++ wrestler_state_180_grab_man_on_ladder
void tfs_wrestler_state_180_grab_man_on_ladder(P<void> step);
// func_8012B1EC: exe/WWFNoMercyRecomp/src/main/native/native_rom_combat_ai_audio.cpp -- Clean native C++ wrestler_state_182_jump_from_ladder
void caa_wrestler_state_182_jump_from_ladder(P<void> step);
// func_8012B3D8: exe/WWFNoMercyRecomp/src/main/native/native_rom_ai_menus_audio.cpp -- Clean native C++ wrestler_state_183_strike_from_ladder_top
void ama_wrestler_state_183_strike_from_ladder_top(P<void> step);
// func_8012B4B0: exe/WWFNoMercyRecomp/src/main/native/native_rom_combat_ai_audio.cpp -- Clean native C++ wrestler_state_185_strike_on_ladder
void caa_wrestler_state_185_strike_on_ladder(P<void> step);
// func_8012B4F0: exe/WWFNoMercyRecomp/src/main/native/native_rom_menus_ai_fx_pfs.cpp -- Clean native C++ draw_row_kind_68
void maf_draw_row_kind_68(P<P<void>> display_list, P<void> row);
// func_8012B5DC: exe/WWFNoMercyRecomp/src/main/native/native_rom_weapons_rules.cpp -- Clean native C++ wrestler_state_186_reverses_ladder_top_strike
void wr_state_186_reverses_ladder_top_strike(P<void> step);
// func_8012B638: exe/WWFNoMercyRecomp/src/main/native/native_rom_weapons_rules.cpp -- Clean native C++ wrestler_state_187_ladder_top_strike_reversed
void wr_state_187_ladder_top_strike_reversed(P<void> step);
// func_8012B680: exe/WWFNoMercyRecomp/src/main/native/native_rom_clean_final_goto.cpp -- Clean native C++ wrestler_state_184_dive_from_ladder_top
void cfg_wrestler_state_184_dive_from_ladder_top(P<void> step);
// func_8012B86C: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_ai_menus.cpp -- Clean native C++ wrestler_state_188_falling_with_ladder
void gam_wrestler_state_188_falling_with_ladder(P<void> step);
// func_8012B894: exe/WWFNoMercyRecomp/src/main/native/native_rom_hud_flash_story.cpp -- Clean native C++ draw_card_match_winner
void hfs_draw_card_match_winner(P<s32> arg0, P<void> arg1, P<void> match);
// func_8012B9E8: exe/WWFNoMercyRecomp/src/main/native/native_rom_gfx_editor_ai.cpp -- Clean native C++ draw_card_match_names
void gea_draw_card_match_names(P<s32> arg0, s32 row_style_point, P<void> match);
// func_8012BA50: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_combat_editor.cpp -- Clean native C++ wrestler_state_189_grab_prize_atop_ladder
void gce_wrestler_state_189_grab_prize_atop_ladder(P<void> step_context);
// func_8012BE50: exe/WWFNoMercyRecomp/src/main/native/native_rom_audio_gfx_menus.cpp -- Clean native C++ ring_corner_near
s32 agm_ring_corner_near(s32 point, s32 size);
// func_8012BF50: exe/WWFNoMercyRecomp/src/main/native/native_rom_pfs_menus_combat.cpp -- Clean native C++ probe_contact_moved_by
s32 pmc_probe_contact_moved_by(s32 wrestler, s32 delta, s32 kind);
// func_8012C00C: exe/WWFNoMercyRecomp/src/main/native/native_rom_wrestler_helpers.cpp -- Clean native C++ find_touching_wrestler
s32 wh_find_touching_wrestler(s32 wrestler, s32 radius);
// func_8012C044: exe/WWFNoMercyRecomp/src/main/native/native_rom_wrestler_helpers.cpp -- Clean native C++ find_touching_wrestler_except
s32 wh_find_touching_wrestler_except(s32 wrestler, s32 except_slot, s32 radius);
// func_8012C070: exe/WWFNoMercyRecomp/src/main/native/native_rom_short_helpers.cpp -- Clean native C++ keep_apart_from_others_masked
s32 sh_keep_apart_from_others_masked(s32 wrestler, s32 sides, s32 radius);
// func_8012C0A0: exe/WWFNoMercyRecomp/src/main/native/native_rom_short_helpers.cpp -- Clean native C++ keep_apart_from_others
s32 sh_keep_apart_from_others(s32 wrestler, s32 radius);
// func_8012C0D8: exe/WWFNoMercyRecomp/src/main/native/native_rom_physics.cpp -- Clean native C++ keep_apart_during_move
void phys_keep_apart_during_move(P<void> wrestler);
// func_8012C164: exe/WWFNoMercyRecomp/src/main/native/native_rom_bones_rules_combat.cpp -- Clean native C++ keep_apart_by_state
void brc_keep_apart_by_state(P<void> step);
// func_8012C244: exe/WWFNoMercyRecomp/src/main/native/native_rom_gfx_editor_ai.cpp -- Clean native C++ keep_apart_for_phase
void gea_keep_apart_for_phase(P<void> step_context, s32 paired_state, s32 mode, s32 flags);
// func_8012C420: exe/WWFNoMercyRecomp/src/main/native/native_rom_engine_utils.cpp -- Clean native C++ touch_and_push_man_until_frame
void eng_touch_and_push_man_until_frame(P<void> wrestler, P<void> man, s32 radius, s32 mask);
// func_8012C474: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_combat_editor.cpp -- Clean native C++ touch_and_push_worker
s32 gce_touch_and_push_worker(s32 wrestler, s32 man, f32 radius, s32 side_mask, s32 except, s32 mode);
// func_8012C6BC: exe/WWFNoMercyRecomp/src/main/native/native_rom_tournament_fx_save.cpp -- Clean native C++ preview_animation_done
s32 tfs_preview_animation_done(P<void> editor, s32 actor);
// func_8012C794: exe/WWFNoMercyRecomp/src/main/native/native_rom_clean_final_goto.cpp -- Clean native C++ step_preview_animation
void cfg_step_preview_animation(P<void> editor, s32 actor);
// func_8012C85C: exe/WWFNoMercyRecomp/src/main/native/native_rom_hud_tiles_menus_ai.cpp -- Clean native C++ draw_card_match_entry
void htm_draw_card_match_entry(s32 arg0, s32 menu_row, s32 arg2);
// func_8012C884: exe/WWFNoMercyRecomp/src/main/native/native_rom_physics.cpp -- Clean native C++ wall_hit_at_offset
s32 phys_wall_hit_at_offset(s32 wrestler, s32 mode, s32 offset);
// func_8012C928: exe/WWFNoMercyRecomp/src/main/native/native_rom_engine_utils.cpp -- Clean native C++ push_out_of_walls
s32 eng_push_out_of_walls(s32 wrestler, s32 softness, s32 wall_mask, s32 mode);
// func_8012C974: exe/WWFNoMercyRecomp/src/main/native/native_rom_core_helpers.cpp -- Clean native C++ push_out_of_walls_carrying
s32 core_push_out_of_walls_carrying(s32 wrestler, s32 carry_a, s32 carry_b, s32 softness, s32 mode);
// func_8012C9B0: exe/WWFNoMercyRecomp/src/main/native/native_rom_misc_helpers.cpp -- Clean native C++ push_out_of_walls_carrying_until_frame
s32 misc_push_out_of_walls_carrying_until_frame(s32 wrestler, s32 carry_a, s32 carry_b, s32 softness, u16 wall_mask, s32 mode);
// func_8012C9F4: exe/WWFNoMercyRecomp/src/main/native/native_rom_misc_helpers.cpp -- Clean native C++ push_out_of_walls_with_point
s32 misc_push_out_of_walls_with_point(s32 wrestler, s32 carry_a, s32 carry_b, s32 softness, s32 point, s32 mode);
// func_8012CA34: exe/WWFNoMercyRecomp/src/main/native/native_rom_misc_helpers.cpp -- Clean native C++ push_out_of_walls_with_points
s32 misc_push_out_of_walls_with_points(s32 wrestler, s32 carry_a, s32 softness, s32 points3, s32 mode);
// func_8012CA7C: exe/WWFNoMercyRecomp/src/main/native/native_rom_ai_menus_audio.cpp -- Clean native C++ push_out_of_walls_with_partners
s32 ama_push_out_of_walls_with_partners(P<void> wrestler, P<void> other, P<void> third_man, s32 wall_mask);
// func_8012CC20: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_loops_combat.cpp -- Clean native C++ preview_move_reaction
s32 glc_preview_move_reaction(P<void> editor, s32 actor);
// func_8012CD2C: exe/WWFNoMercyRecomp/src/main/native/native_rom_audio_gfx_menus.cpp -- Clean native C++ draw_place_row
void agm_draw_place_row(P<P<void>> display_list, P<void> row);
// func_8012CE3C: exe/WWFNoMercyRecomp/src/main/native/native_rom_menus_widgets.cpp -- Clean native C++ start_preview_idle
void mn_start_preview_idle(P<void> editor, s32 actor);
// func_8012CE80: exe/WWFNoMercyRecomp/src/main/native/native_rom_menus_pages.cpp -- Clean native C++ note_preview_animation_kind
void menu_note_preview_animation_kind(P<void> editor, s32 actor);
// func_8012CED4: exe/WWFNoMercyRecomp/src/main/native/native_rom_menus_widgets.cpp -- Clean native C++ draw_row_kind_6d
void mn_draw_row_kind_6d(P<s32> display_list);
// func_8012CED4_ovl_d: exe/WWFNoMercyRecomp/src/main/native/native_rom_overlays_b.cpp -- Clean native C++ preview_actor_at_event_frame
s32 ovl_preview_actor_at_event_frame(P<void> editor, s32 actor);
// func_8012CEE0: exe/WWFNoMercyRecomp/src/main/native/native_rom_menus_widgets.cpp -- Clean native C++ draw_row_kind_6b
void mn_draw_row_kind_6b(void);
// func_8012CEE8: exe/WWFNoMercyRecomp/src/main/native/native_rom_hud_tiles_menus_ai.cpp -- Clean native C++ draw_title_logo_row
void htm_draw_title_logo_row(P<P<s32>> display_list);
// func_8012CF58: exe/WWFNoMercyRecomp/src/main/native/native_rom_menus_pages.cpp -- Clean native C++ animation_in_preview_ranges
s32 menu_animation_in_preview_ranges(s32 anim);
// func_8012CFA0: exe/WWFNoMercyRecomp/src/main/native/native_rom_bones_rules_combat.cpp -- Clean native C++ move_preview_actor_during
void brc_move_preview_actor_during(P<void> editor, s32 actor, f32 dx, f32 dy, f32 dz);
// func_8012D0E8: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_ai_menus.cpp -- Clean native C++ keep_preview_actors_in_view
void gam_keep_preview_actors_in_view(P<void> editor, s32 count, s32 wide);
// func_8012D2A0: exe/WWFNoMercyRecomp/src/main/native/native_rom_menus_pages.cpp -- Clean native C++ start_row_slide
void menu_start_row_slide(P<void> row, s32 kind, s32 set, M2C_UNK clear);
// func_8012D314: exe/WWFNoMercyRecomp/src/main/native/native_rom_search_loops_save.cpp -- Clean native C++ preview_actor_slot_ready
s32 sls_preview_actor_slot_ready(P<void> editor, s32 step);
// func_8012D404: exe/WWFNoMercyRecomp/src/main/native/native_rom_physics.cpp -- Clean native C++ collide_with_wall_records
s32 phys_collide_with_wall_records(s32 arg0, s32 arg1, f32 arg2, P<f32> arg3);
// func_8012D408: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_large_a.cpp -- Clean native C++ set_up_move_preview
void gla_set_up_move_preview(s32 category, u32 sub, s32 extra, P<void> editor);
// func_8012D5A4: exe/WWFNoMercyRecomp/src/main/native/native_rom_weapons_rules.cpp -- Clean native C++ all_titles_have_holders
s32 wr_all_titles_have_holders(void);
// func_8012D614: exe/WWFNoMercyRecomp/src/main/native/native_rom_lookup_dispatch.cpp -- Clean native C++ build_arena_rows
void lkd_build_arena_rows(void);
// func_8012D720: exe/WWFNoMercyRecomp/src/main/native/native_menus.cpp -- menus (docs/MENUS.md): the MATCH page's rows from the menu system's kinds and row lists
void menus_init_match_page(void);
// func_8012D918: exe/WWFNoMercyRecomp/src/main/native/native_menus.cpp -- menus: a row's match type from its kind's meaning (stock kinds: the game's own)
void menus_set_match_type(void);
// func_8012DAF0: exe/WWFNoMercyRecomp/src/main/native/native_rom_story_scheduler_draw.cpp -- Clean native C++ link_collision_walls
void ssd_link_collision_walls(void);
// func_8012DCA0: exe/WWFNoMercyRecomp/src/main/native/native_rom_gfx_text_audio.cpp -- Clean native C++ set_row_pair_choice
void gta_set_row_pair_choice(P<void> row_a, P<void> row_b, s32 mode);
// func_8012DD2C: exe/WWFNoMercyRecomp/src/main/native/native_rom_audio_gfx_menus.cpp -- Clean native C++ disable_rows_needing_more_controllers
void agm_disable_rows_needing_more_controllers(s32 screen, s32 remember);
// func_8012DE88: exe/WWFNoMercyRecomp/src/main/native/native_rom_audio_gfx_menus.cpp -- Clean native C++ set_player_rows_from_list
void agm_set_player_rows_from_list(s32 rows, P<s8> list, s32 count);
// func_8012DF70: exe/WWFNoMercyRecomp/src/main/native/native_rom_math.cpp -- Clean native C++ seed_match_random
void math_seed_match_random(s32 skip);
// func_8012DF98: exe/WWFNoMercyRecomp/src/main/native/native_rom_audio_gfx_menus.cpp -- Clean native C++ init_player_page
s32 agm_init_player_page(void);
// func_8012DFF4: exe/WWFNoMercyRecomp/src/main/native/native_rom_math.cpp -- Clean native C++ random_0_to_999
s32 math_random_0_to_999(void);
// func_8012E040: exe/WWFNoMercyRecomp/src/main/native/native_rom_core_helpers.cpp -- Clean native C++ chance_in_1000
s32 core_chance_in_1000(s32 chance);
// func_8012E07C: exe/WWFNoMercyRecomp/src/main/native/native_rom_math.cpp -- Clean native C++ lcg_random_below_1000
u32 math_lcg_below_1000(void);
// func_8012E0A8: exe/WWFNoMercyRecomp/src/main/native/native_rom_ai_menus_audio.cpp -- Clean native C++ apply_player_choice
void ama_apply_player_choice(s32 choice);
// func_8012E0DC: exe/WWFNoMercyRecomp/src/main/native/native_rom_math.cpp -- Clean native C++ int_abs
s32 math_iabs(s32 value);
// func_8012E0F0: exe/WWFNoMercyRecomp/src/main/native/native_rom_misc_helpers.cpp -- Clean native C++ abs_float
f32 misc_abs_float(f32 value);
// func_8012E11C: exe/WWFNoMercyRecomp/src/main/native/native_rom_math.cpp -- Clean native C++ wrap_angle
s32 math_wrap_angle(s32 angle);
// func_8012E13C: exe/WWFNoMercyRecomp/src/main/native/native_rom_math.cpp -- Clean native C++ add_angles
s32 math_add_angles(s32 angle, s32 delta);
// func_8012E158: exe/WWFNoMercyRecomp/src/main/native/native_rom_math.cpp -- Clean native C++ angle_to_radians
f32 math_angle_to_radians(s32 angle);
// func_8012E178: exe/WWFNoMercyRecomp/src/main/native/native_rom_math.cpp -- Clean native C++ radians_to_angle
s32 math_radians_to_angle(f32 radians);
// func_8012E198: exe/WWFNoMercyRecomp/src/main/native/native_rom_short_helpers.cpp -- Clean native C++ opposite_direction_index
s32 sh_opposite_direction_index(s32 angle);
// func_8012E1B4: exe/WWFNoMercyRecomp/src/main/native/native_rom_math.cpp -- Clean native C++ angle_quadrant
s32 math_angle_quadrant(s32 angle);
// func_8012E1CC: exe/WWFNoMercyRecomp/src/main/native/native_rom_math.cpp -- Clean native C++ angle_octant
s32 math_angle_octant(s32 angle);
// func_8012E1E4: exe/WWFNoMercyRecomp/src/main/native/native_rom_short_helpers.cpp -- Clean native C++ direction_to
s32 sh_direction_to(s32 a, s32 b);
// func_8012E208: exe/WWFNoMercyRecomp/src/main/native/native_rom_math.cpp -- Clean native C++ turn_angle_toward
s32 math_turn_angle_toward(P<s32> angle, s32 target, s32 step);
// func_8012E218: exe/WWFNoMercyRecomp/src/main/native/native_rom_controllers.cpp -- Clean native C++ set_pick_controllers
void ctrl_set_pick_controllers(s32 option);
// func_8012E270: exe/WWFNoMercyRecomp/src/main/native/native_rom_weapons_rules.cpp -- Clean native C++ next_page_after_title_choice
s32 wr_next_page_after_title_choice(void);
// func_8012E294: exe/WWFNoMercyRecomp/src/main/native/native_rom_math.cpp -- Clean native C++ angle_difference
s32 math_angle_difference(s32 a, s32 b);
// func_8012E2D0: exe/WWFNoMercyRecomp/src/main/native/native_rom_controllers.cpp -- Clean native C++ set_pick_controllers_and_reset_select
void ctrl_set_pick_controllers_and_reset_select(s32 option);
// func_8012E2D8: exe/WWFNoMercyRecomp/src/main/native/native_rom_quads_combat_save.cpp -- Clean native C++ relative_facing_flags
s32 qcs_relative_facing_flags(P<void> a, P<void> b);
// func_8012E2F4: exe/WWFNoMercyRecomp/src/main/native/native_rom_ai_menus_audio.cpp -- Clean native C++ init_team_size_rows
s32 ama_init_team_size_rows(s32 lay_out);
// func_8012E374: exe/WWFNoMercyRecomp/src/main/native/native_rom_math.cpp -- Clean native C++ rotate_offset_xz
void math_rotate_offset_xz(P<void> origin, P<void> offset, s32 angle, P<void> out);
// func_8012E434: exe/WWFNoMercyRecomp/src/main/native/native_rom_pfs_menus_combat.cpp -- Clean native C++ ellipse_radius_toward
f32 pmc_ellipse_radius_toward(P<void> ellipse, s32 point);
// func_8012E4D0: exe/WWFNoMercyRecomp/src/main/native/native_rom_ai_menus_audio.cpp -- Clean native C++ team_size_page_run
s32 ama_team_size_page_run(void);
// func_8012E550: exe/WWFNoMercyRecomp/src/main/native/native_rom_menus_pages.cpp -- Clean native C++ preview_stand_file
s32 menu_preview_stand_file(s32 n);
// func_8012E578: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_wrestler_menus.cpp -- Clean native C++ wrestler_body_extent
void gwm_wrestler_body_extent(P<void> wrestler, P<void> out);
// func_8012E5AC: exe/WWFNoMercyRecomp/src/main/native/native_rom_menus_pages.cpp -- Clean native C++ preview_table_8014D408
s32 menu_preview_movement_file(s32 n);
// func_8012E610: exe/WWFNoMercyRecomp/src/main/native/native_rom_menus_widgets.cpp -- Clean native C++ mall_page_enter
void mn_mall_page_enter(void);
// func_8012E640: exe/WWFNoMercyRecomp/src/main/native/native_rom_gfx_text_audio.cpp -- Clean native C++ mall_hide_frame
void gta_mall_hide_frame(P<void> editor);
// func_8012E670: exe/WWFNoMercyRecomp/src/main/native/native_rom_search_loops_save.cpp -- Clean native C++ store_team_sizes
s32 sls_store_team_sizes(s32 from_rows);
// func_8012E778: exe/WWFNoMercyRecomp/src/main/native/native_rom_clean_final_goto.cpp -- Clean native C++ build_mall
void cfg_build_mall(P<void> editor);
// func_8012E784: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_loops_combat.cpp -- Clean native C++ init_number_row
void glc_init_number_row(P<void> row, s32 count);
// func_8012EA74: exe/WWFNoMercyRecomp/src/main/native/native_rom_math.cpp -- Clean native C++ distance_xz
f32 math_distance_xz(s32 a, s32 b);
// func_8012EA9C: exe/WWFNoMercyRecomp/src/main/native/native_rom_math.cpp -- Clean native C++ angle_to
s32 math_angle_to(s32 a, s32 b);
// func_8012EAC4: exe/WWFNoMercyRecomp/src/main/native/native_rom_math.cpp -- Clean native C++ vector_from_angle
void math_vector_from_angle(s32 angle, f32 length, P<void> out);
// func_8012EB34: exe/WWFNoMercyRecomp/src/main/native/native_rom_math.cpp -- Clean native C++ measure_between_points
f32 math_measure_between_points(s32 from, s32 to, P<f32> out);
// func_8012EB48: exe/WWFNoMercyRecomp/src/main/native/native_rom_pfs_menus_combat.cpp -- Clean native C++ open_options_page
s32 pmc_open_options_page(s32 kind);
// func_8012EC18: exe/WWFNoMercyRecomp/src/main/native/native_rom_menus_pages.cpp -- Clean native C++ commit_options_page
void menu_commit_options_page(void);
// func_8012EC28: exe/WWFNoMercyRecomp/src/main/native/native_rom_math.cpp -- Clean native C++ quadrant_of_vector
s32 math_quadrant_of_vector(P<void> v);
// func_8012EC5C: exe/WWFNoMercyRecomp/src/main/native/native_rom_math.cpp -- Clean native C++ short_vector_to_float
s32 math_short_vec_to_float(P<void> src, s32 out);
// func_8012EC60: exe/WWFNoMercyRecomp/src/main/native/native_rom_tournament_fx_save.cpp -- Clean native C++ set_button_row_labels
void tfs_set_button_row_labels(s32 set);
// func_8012ECA0: exe/WWFNoMercyRecomp/src/main/native/native_rom_math.cpp -- Clean native C++ vec3_difference
void math_vec3_sub(P<void> start_point, P<void> end_point, P<void> out);
// func_8012ECD4: exe/WWFNoMercyRecomp/src/main/native/native_rom_math.cpp -- Clean native C++ vector_length
f32 math_vec3_length(P<void> v);
// func_8012ED0C: exe/WWFNoMercyRecomp/src/main/native/native_rom_math.cpp -- Clean native C++ length_xz
f32 math_length_xz(f32 x, f32 z);
// func_8012ED34: exe/WWFNoMercyRecomp/src/main/native/native_rom_math.cpp -- Clean native C++ angle_of_vector
s32 math_angle_of_vector(f32 x, f32 z);
// func_8012ED50: exe/WWFNoMercyRecomp/src/main/native/native_rom_bones_rules_combat.cpp -- Clean native C++ copy_picks_to_entry_records
void brc_copy_picks_to_entry_records(void);
// func_8012ED58: exe/WWFNoMercyRecomp/src/main/native/native_rom_physics.cpp -- Clean native C++ wall_side_mask_for_direction
s32 phys_wall_side_mask_for_direction(s32 direction);
// func_8012EDCC: exe/WWFNoMercyRecomp/src/main/native/native_rom_math.cpp -- Clean native C++ normalize_vector
void math_vec3_normalize(s32 v);
// func_8012EE14: exe/WWFNoMercyRecomp/src/main/native/native_rom_math.cpp -- Clean native C++ vector_add
s32 math_vec3_add(P<void> a, P<void> b, s32 out);
// func_8012EE3C: exe/WWFNoMercyRecomp/src/main/native/native_rom_gfx_text_audio.cpp -- Clean native C++ start_one_on_one_select
s32 gta_start_one_on_one_select(void);
// func_8012EE4C: exe/WWFNoMercyRecomp/src/main/native/native_rom_math.cpp -- Clean native C++ vector_scale
s32 math_vec3_scale(P<void> v, f32 scale, s32 out);
// func_8012EE80: exe/WWFNoMercyRecomp/src/main/native/native_rom_math.cpp -- Clean native C++ vec3_cross
void math_vec3_cross(P<void> a, P<void> b, P<void> out);
// func_8012EEB4: exe/WWFNoMercyRecomp/src/main/native/native_rom_bones_rules_combat.cpp -- Clean native C++ begin_tournament_from_picks
s32 brc_begin_tournament_from_picks(void);
// func_8012EEE4: exe/WWFNoMercyRecomp/src/main/native/native_rom_math.cpp -- Clean native C++ vec3_dot
f32 math_vec3_dot(P<void> a, P<void> b);
// func_8012EF14: exe/WWFNoMercyRecomp/src/main/native/native_rom_math.cpp -- Clean native C++ cosine_between
f32 math_vec3_cos_between(P<void> a, P<void> b);
// func_8012EF7C: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_wrestler_menus.cpp -- Clean native C++ init_tournament_entrants
void gwm_init_tournament_entrants(void);
// func_8012EF94: exe/WWFNoMercyRecomp/src/main/native/native_rom_math.cpp -- Clean native C++ triangle_normal
void math_triangle_normal(s32 a, s32 b, s32 c, s32 out);
// func_8012F000: exe/WWFNoMercyRecomp/src/main/native/native_rom_core_helpers.cpp -- Clean native C++ projection_along
f32 core_projection_along(s32 a, s32 dir, s32 b);
// func_8012F050: exe/WWFNoMercyRecomp/src/main/native/native_rom_menus_ai_fx_pfs.cpp -- Clean native C++ segment_hits_wall_quad
s32 maf_segment_hits_wall_quad(s32 from, s32 to, P<void> wall, s32 push_out, P<f32> dist_out, s32 mode);
// func_8012F328: exe/WWFNoMercyRecomp/src/main/native/native_rom_combat_ai_audio.cpp -- Clean native C++ point_in_wall_quad
s32 caa_point_in_wall_quad(s32 wall, s32 point);
// func_8012F344: exe/WWFNoMercyRecomp/src/main/native/native_rom_bones_rules_combat.cpp -- Clean native C++ award_tournament_places
void brc_award_tournament_places(P<void> winner);
// func_8012F34C: exe/WWFNoMercyRecomp/src/main/native/native_rom_pfs_menus_combat.cpp -- Clean native C++ close_mall
void pmc_close_mall(P<void> editor);
// func_8012F47C: exe/WWFNoMercyRecomp/src/main/native/native_rom_arena_widgets_anim.cpp -- Clean native C++ set_seeding_page_labels
void awa_set_seeding_page_labels(s32 set);
// func_8012F48C: exe/WWFNoMercyRecomp/src/main/native/native_rom_audio_gfx_menus.cpp -- Clean native C++ mall_rebuild_frame
void agm_mall_rebuild_frame(P<void> editor);
// func_8012F518: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_wrestler_menus.cpp -- Clean native C++ layout_seeding_page_rows
s32 gwm_layout_seeding_page_rows(void);
// func_8012F5D4: exe/WWFNoMercyRecomp/src/main/native/native_rom_menus_widgets.cpp -- Clean native C++ mall_page_leave
void mn_mall_page_leave(void);
// func_8012F5DC: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_large_a.cpp -- Clean native C++ mall_page_run
void gla_mall_page_run(s32 editor);
// func_8012F660: exe/WWFNoMercyRecomp/src/main/native/native_rom_menus_ai_fx_pfs.cpp -- Clean native C++ on_animation_ending
s32 maf_on_animation_ending(P<void> step, s32 flags);
// func_8012F83C: exe/WWFNoMercyRecomp/src/main/native/native_rom_wrestler_helpers.cpp -- Clean native C++ clear_animation_file
void wh_clear_animation_file(P<void> wrestler);
// func_8012F848: exe/WWFNoMercyRecomp/src/main/native/native_rom_ai_menus_audio.cpp -- Clean native C++ start_animation
void ama_start_animation(P<void> wrestler, u32 file, s32 kind);
// func_8012F910: exe/WWFNoMercyRecomp/src/main/native/native_rom_cards_hud_sound.cpp -- Clean native C++ slide_in_seeding_rows
void chs_slide_in_seeding_rows(void);
// func_8012F980: exe/WWFNoMercyRecomp/src/main/native/native_rom_wrestler_helpers.cpp -- Clean native C++ restart_animation
void wh_restart_animation(s32 wrestler, s32 file, s32 mode);
// func_8012F9A8: exe/WWFNoMercyRecomp/src/main/native/native_rom_pfs_menus_combat.cpp -- Clean native C++ mark_seeding_targets
s32 pmc_mark_seeding_targets(s32 value);
// func_8012FA78: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_loops_combat.cpp -- Clean native C++ pose_all_wrestlers
void glc_pose_all_wrestlers(void);
// func_8012FABC: exe/WWFNoMercyRecomp/src/main/native/native_rom_combat_ai_audio.cpp -- Clean native C++ seeding_page_action
s32 caa_seeding_page_action(s32 action);
// func_8012FBD0: exe/WWFNoMercyRecomp/src/main/native/native_rom_combat_ai_audio.cpp -- Clean native C++ aim_head_at_target
s32 caa_aim_head_at_target(s32 slot, P<void> look);
// func_8012FCF8: exe/WWFNoMercyRecomp/src/main/native/native_rom_pfs_menus_combat.cpp -- Clean native C++ fill_round_robin_matches
void pmc_fill_round_robin_matches(s32 first);
// func_8012FD8C: exe/WWFNoMercyRecomp/src/main/native/native_rom_short_helpers.cpp -- Clean native C++ always_minus_one_8012FD8C
s32 sh_always_minus_one_8012FD8C(void);
// func_8012FD9C: exe/WWFNoMercyRecomp/src/main/native/native_rom_combat_ai_audio.cpp -- Clean native C++ layout_league_table_page
void caa_layout_league_table_page(void);
// func_8012FEFC: exe/WWFNoMercyRecomp/src/main/native/native_rom_story_scheduler_draw.cpp -- Clean native C++ copy_body_points_fragment
void ssd_copy_body_points_fragment(void);
// func_8012FF2C: exe/WWFNoMercyRecomp/src/main/native/native_rom_ai_menus_audio.cpp -- Clean native C++ set_mall_category
void ama_set_mall_category(s32 category, s32 arg1);
// func_8012FFF0: exe/WWFNoMercyRecomp/src/main/native/native_rom_wrestler_anim.cpp -- Clean native C++ finish_animation_file
void wrs_finish_animation_file(P<void> wrestler);
// func_80130004: exe/WWFNoMercyRecomp/src/main/native/native_rom_menus_widgets.cpp -- Clean native C++ bracket_layout_entry
s32 mn_bracket_layout_entry(s32 count, s32 n);
// func_80130028: exe/WWFNoMercyRecomp/src/main/native/native_rom_audio_gfx_menus.cpp -- Clean native C++ init_tournament_matches
void agm_init_tournament_matches(void);
// func_80130038: exe/WWFNoMercyRecomp/src/main/native/native_rom_hud_flash_story.cpp -- Clean native C++ settle_height_after_animation
void hfs_settle_height_after_animation(P<void> wrestler);
// func_801300F0: exe/WWFNoMercyRecomp/src/main/native/native_rom_quads_combat_save.cpp -- Clean native C++ set_place_from_end_level
void qcs_set_place_from_end_level(P<void> wrestler);
// func_801300F8: exe/WWFNoMercyRecomp/src/main/native/native_rom_menus_widgets.cpp -- Clean native C++ bracket_entry_byte_2
u32 mn_bracket_entry_byte_2(s32 n);
// func_80130108: exe/WWFNoMercyRecomp/src/main/native/native_rom_arena_widgets_anim.cpp -- Clean native C++ show_mall_item_text
void awa_show_mall_item_text(s32 item);
// func_80130124: exe/WWFNoMercyRecomp/src/main/native/native_rom_menus_widgets.cpp -- Clean native C++ bracket_entry_byte_3
u32 mn_bracket_entry_byte_3(s32 n);
// func_80130150: exe/WWFNoMercyRecomp/src/main/native/native_rom_combat_ai_audio.cpp -- Clean native C++ layout_bracket_page
void caa_layout_bracket_page(s32 keep_scroll);
// func_80130170: exe/WWFNoMercyRecomp/src/main/native/native_rom_short_helpers.cpp -- Clean native C++ end_pose_is_lying
s32 sh_end_pose_is_lying(P<void> wrestler);
// func_80130180: exe/WWFNoMercyRecomp/src/main/native/native_rom_gfx_text_audio.cpp -- Clean native C++ apply_lying_end_pose
s32 gta_apply_lying_end_pose(P<void> wrestler);
// func_801301F4: exe/WWFNoMercyRecomp/src/main/native/native_rom_arena_widgets_anim.cpp -- Clean native C++ facing_after_turning_file
s32 awa_facing_after_turning_file(P<void> wrestler, P<s32> out_facing);
// func_80130234: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_combat_editor.cpp -- Clean native C++ preview_mall_item
void gce_preview_mall_item(P<void> editor, s32 item);
// func_8013026C: exe/WWFNoMercyRecomp/src/main/native/native_rom_wrestler_anim.cpp -- Clean native C++ advance_animation
void wrs_advance_animation(s32 wrestler);
// func_801302E0: exe/WWFNoMercyRecomp/src/main/native/native_rom_search_loops_save.cpp -- Clean native C++ early_in_walk_file
s32 sls_early_in_walk_file(P<void> wrestler);
// func_8013035C: exe/WWFNoMercyRecomp/src/main/native/native_rom_menus_pages.cpp -- Clean native C++ clear_tournament_matches
void menu_clear_tournament_matches(void);
// func_80130364: exe/WWFNoMercyRecomp/src/main/native/native_rom_clean_final_goto.cpp -- Clean native C++ pick_movement_file
s32 cfg_pick_movement_file(P<void> step, s32 kind, s32 heading);
// func_801303B0: exe/WWFNoMercyRecomp/src/main/native/native_rom_combat_ai_audio.cpp -- Clean native C++ layout_two_sides_page
void caa_layout_two_sides_page(void);
// func_801305D4: exe/WWFNoMercyRecomp/src/main/native/native_rom_audio_gfx_menus.cpp -- Clean native C++ set_bracket_final_rows
void agm_set_bracket_final_rows(void);
// func_8013061C: exe/WWFNoMercyRecomp/src/main/native/native_rom_hud_flash_story.cpp -- Clean native C++ movement_style
s32 hfs_movement_style(P<void> wrestler, s32 fallback);
// func_80130690: exe/WWFNoMercyRecomp/src/main/native/native_rom_gfx_editor_ai.cpp -- Clean native C++ pick_walk_file
s32 gea_pick_walk_file(s32 wrestler, s32 style_fallback, s32 heading);
// func_80130718: exe/WWFNoMercyRecomp/src/main/native/native_rom_tournament_fx_save.cpp -- Clean native C++ start_tournament
s32 tfs_start_tournament(void);
// func_801307B8: exe/WWFNoMercyRecomp/src/main/native/native_rom_audio_gfx_menus.cpp -- Clean native C++ pick_stand_file
s32 agm_pick_stand_file(s32 wrestler, s32 style_fallback, s32 which);
// func_80130814: exe/WWFNoMercyRecomp/src/main/native/native_rom_menus_pages.cpp -- Clean native C++ set_bracket_button_labels
void menu_set_bracket_button_labels(void);
// func_8013086C: exe/WWFNoMercyRecomp/src/main/native/native_rom_combat_ai_audio.cpp -- Clean native C++ apply_mall_item_looks
void caa_apply_mall_item_looks(P<void> editor, P<void> looks, s32 item);
// func_80130888: exe/WWFNoMercyRecomp/src/main/native/native_rom_combat_ai_audio.cpp -- Clean native C++ next_tournament_match
s32 caa_next_tournament_match(void);
// func_80130898: exe/WWFNoMercyRecomp/src/main/native/native_rom_arena_widgets_anim.cpp -- Clean native C++ animation_event_frame
u32 awa_animation_event_frame(s32 file, s32 event);
// func_801309B4: exe/WWFNoMercyRecomp/src/main/native/native_rom_menus_ai_fx_pfs.cpp -- Clean native C++ mall_item_row
s32 maf_mall_item_row(s32 index, s32 item);
// func_80130ACC: exe/WWFNoMercyRecomp/src/main/native/native_rom_menus_pages.cpp -- Clean native C++ start_tournament_or_match
s32 menu_start_tournament_or_match(void);
// func_80130B38: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_combat_fx.cpp -- Clean native C++ start_league_playoff
s32 gcf_start_league_playoff(P<u8> standings);
// func_80130C6C: exe/WWFNoMercyRecomp/src/main/native/native_rom_gfx_editor_ai.cpp -- Clean native C++ mall_item_entry
u32 gea_mall_item_entry(s32 file, s32 item, P<s32> price, P<u8> flag, P<u8> item_name, P<u8> text, P<u8> kind, P<s16> value_a, P<s16> value_b);
// func_80130D54: exe/WWFNoMercyRecomp/src/main/native/native_rom_hud_flash_story.cpp -- Clean native C++ refresh_tournament_page
s32 hfs_refresh_tournament_page(void);
// func_80130E98: exe/WWFNoMercyRecomp/src/main/native/native_rom_ai_menus_audio.cpp -- Clean native C++ step_tournament_match
s32 ama_step_tournament_match(s32 step);
// func_80130EB8: exe/WWFNoMercyRecomp/src/main/native/native_rom_core_helpers.cpp -- Clean native C++ money_count_step
s32 core_money_count_step(s32 difference);
// func_80130F08: exe/WWFNoMercyRecomp/src/main/native/native_rom_arena_widgets_anim.cpp -- Clean native C++ mall_money_tick
void awa_mall_money_tick(P<void> editor);
// func_8013105C: exe/WWFNoMercyRecomp/src/main/native/native_rom_search_loops_save.cpp -- Clean native C++ next_bracket_match_with_entrants
s32 sls_next_bracket_match_with_entrants(s32 step);
// func_801310A8: exe/WWFNoMercyRecomp/src/main/native/native_rom_menus_ai_fx_pfs.cpp -- Clean native C++ mall_purchase_question
s32 maf_mall_purchase_question(P<void> editor, s32 question);
// func_801310C8: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_loops_combat.cpp -- Clean native C++ bracket_row_input
s32 glc_bracket_row_input(P<void> row);
// func_8013111C: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_ai_menus.cpp -- Clean native C++ start_finish_replay
void gam_start_finish_replay(s32 first_slot, s32 second_slot, u32 how);
// func_801311F4: exe/WWFNoMercyRecomp/src/main/native/native_rom_hud_flash_story.cpp -- Clean native C++ tournament_half_range
s32 hfs_tournament_half_range(s32 n);
// func_801312C4: exe/WWFNoMercyRecomp/src/main/native/native_rom_short_helpers.cpp -- Clean native C++ always_minus_one_801312C4
s32 sh_always_minus_one_801312C4(void);
// func_801312CC: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_wrestler_menus.cpp -- Clean native C++ bracket_phase_input
s32 gwm_bracket_phase_input(s32 action);
// func_80131710: exe/WWFNoMercyRecomp/src/main/native/native_rom_gfx_text_audio.cpp -- Clean native C++ pak_page_hide_frame
void gta_pak_page_hide_frame(P<void> editor);
// func_80131848: exe/WWFNoMercyRecomp/src/main/native/native_rom_clean_final_goto.cpp -- Clean native C++ build_controller_pak_menu
void cfg_build_controller_pak_menu(P<void> arg0);
// func_801318E0: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_large_a.cpp -- Clean native C++ team_phase_input
s32 gla_team_phase_input(s32 action);
// func_80131BA0: exe/WWFNoMercyRecomp/src/main/native/native_rom_short_helpers.cpp -- Clean native C++ scene_word_bit_1_set
s32 sh_scene_word_bit_1_set(void);
// func_80131BB4: exe/WWFNoMercyRecomp/src/main/native/native_rom_weapons_rules.cpp -- Clean native C++ match_scene_bit_18
s32 wr_match_scene_bit_18(void);
// func_80131BD0: exe/WWFNoMercyRecomp/src/main/native/native_rom_quads_combat_save.cpp -- Clean native C++ move_wrestler_by
void qcs_move_wrestler_by(s32 wrestler, s32 delta);
// func_80131C40: exe/WWFNoMercyRecomp/src/main/native/native_rom_combat_ai_audio.cpp -- Clean native C++ walk_step_length
f32 caa_walk_step_length(P<void> wrestler, s32 flags);
// func_80131DC8: exe/WWFNoMercyRecomp/src/main/native/native_rom_controllers.cpp -- Clean native C++ apron_stick_direction
s32 ctrl_apron_stick_direction(P<void> wrestler, s32 buttons);
// func_80131E08: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_large_a.cpp -- Clean native C++ walk_by_stick
s32 gla_walk_by_stick(P<void> step, s32 dpad, s32 mode);
// func_80131ED8: exe/WWFNoMercyRecomp/src/main/native/native_rom_story_scheduler_draw.cpp -- Clean native C++ finish_entrant_swap
void ssd_finish_entrant_swap(s32 a, s32 b);
// func_801320B0: exe/WWFNoMercyRecomp/src/main/native/native_rom_hud_tiles_menus_ai.cpp -- Clean native C++ tournament_page_run
s32 htm_tournament_page_run(s32 action);
// func_80132374: exe/WWFNoMercyRecomp/src/main/native/native_rom_menus_ai_fx_pfs.cpp -- Clean native C++ walk_toward_spot
s32 maf_walk_toward_spot(P<void> step, s32 spot, s32 arg2);
// func_80132430: exe/WWFNoMercyRecomp/src/main/native/native_rom_controllers.cpp -- Clean native C++ set_bracket_pick_controllers
void ctrl_set_bracket_pick_controllers(s32 all, s32 value);
// func_801324E8: exe/WWFNoMercyRecomp/src/main/native/native_rom_hud_flash_story.cpp -- Clean native C++ mark_bracket_row
s32 hfs_mark_bracket_row(s32 mode, s32 row);
// func_80132628: exe/WWFNoMercyRecomp/src/main/native/native_rom_weapons_rules.cpp -- Clean native C++ store_remembered_match_settings
void wr_store_remembered_match_settings(void);
// func_801326E0: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_combat_editor.cpp -- Clean native C++ tournament_page_action
s32 gce_tournament_page_action(s32 action);
// func_80132700: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_ai_menus.cpp -- Clean native C++ ray_to_ropes
s32 gam_ray_to_ropes(P<void> point, s32 angle, P<void> out);
// func_80132940: exe/WWFNoMercyRecomp/src/main/native/native_rom_controllers.cpp -- Clean native C++ remap_buttons_by_layout
void ctrl_remap_buttons_by_layout(s32 port, P<u16> buttons, s32 pad_button_in);
// func_80132A48: exe/WWFNoMercyRecomp/src/main/native/native_rom_tournament_fx_save.cpp -- Clean native C++ push_control_history
void tfs_push_control_history(s32 slot);
// func_80132AC0: exe/WWFNoMercyRecomp/src/main/native/native_rom_short_helpers.cpp -- Clean native C++ clear_previous_controls
void sh_clear_previous_controls(s32 slot);
// func_80132AE8: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_loops_combat.cpp -- Clean native C++ read_attack_input
void glc_read_attack_input(s32 slot, P<u8> out);
// func_80132C30: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_combat_fx.cpp -- Clean native C++ track_mash_presses
s32 gcf_track_mash_presses(P<void> wrestler, s32 buttons, s32 mode, s32 arg3);
// func_80132D88: exe/WWFNoMercyRecomp/src/main/native/native_rom_cards_hud_sound.cpp -- Clean native C++ store_screen_17_19_options
void chs_store_screen_17_19_options(void);
// func_80132E10: exe/WWFNoMercyRecomp/src/main/native/native_rom_menus_pages.cpp -- Clean native C++ load_screen_17_19_options
void menu_load_screen_17_19_options(void);
// func_80132E24: exe/WWFNoMercyRecomp/src/main/native/native_rom_core_helpers.cpp -- Clean native C++ count_down_timer_mashing
u32 core_count_down_timer_mashing(P<void> wrestler, s32 buttons, s32 arg3);
// func_80132E6C: exe/WWFNoMercyRecomp/src/main/native/native_rom_menus_pages.cpp -- Clean native C++ init_option_slider_row
void menu_init_option_slider_row(P<void> row);
// func_80132E7C: exe/WWFNoMercyRecomp/src/main/native/native_rom_wrestler_anim.cpp -- Clean native C++ count_down_ground_grapple_escape
s32 wrs_count_down_ground_grapple_escape(s32 man, s32 buttons, s32 hold, s32 arg3);
// func_80132EB4: exe/WWFNoMercyRecomp/src/main/native/native_rom_menus_ai_fx_pfs.cpp -- Clean native C++ init_menu_screen_17
void maf_init_menu_screen_17(void);
// func_80132EEC: exe/WWFNoMercyRecomp/src/main/native/native_rom_controllers.cpp -- Clean native C++ dpad_side
s32 ctrl_dpad_side(s32 buttons);
// func_80132F28: exe/WWFNoMercyRecomp/src/main/native/native_rom_controllers.cpp -- Clean native C++ dpad_direction_8
s32 ctrl_dpad_direction_8(s32 buttons);
// func_80132F90: exe/WWFNoMercyRecomp/src/main/native/native_rom_controllers.cpp -- Clean native C++ dpad_diagonal_corner
s32 ctrl_dpad_diagonal_corner(s32 buttons);
// func_80132F9C: exe/WWFNoMercyRecomp/src/main/native/native_rom_audio_gfx_menus.cpp -- Clean native C++ close_pak_page
void agm_close_pak_page(P<void> editor);
// func_80132FCC: exe/WWFNoMercyRecomp/src/main/native/native_rom_controllers.cpp -- Clean native C++ dpad_vertical_code
s32 ctrl_dpad_vertical_code(s32 buttons);
// func_80132FFC: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_wrestler_menus.cpp -- Clean native C++ track_reversal_buttons
s32 gwm_track_reversal_buttons(P<void> wrestler, s32 held, s32 pressed, u32 mode);
// func_80133120: exe/WWFNoMercyRecomp/src/main/native/native_rom_menus_pages.cpp -- Clean native C++ reset_screen_19_rows
s32 menu_reset_screen_19_rows(void);
// func_80133170: exe/WWFNoMercyRecomp/src/main/native/native_rom_pfs_menus_combat.cpp -- Clean native C++ screen_19_run
s32 pmc_screen_19_run(void);
// func_80133270: exe/WWFNoMercyRecomp/src/main/native/native_rom_arena_widgets_anim.cpp -- Clean native C++ rules_leave_no_way_to_win
s32 awa_rules_leave_no_way_to_win(P<void> rules);
// func_80133278: exe/WWFNoMercyRecomp/src/main/native/native_rom_tournament_fx_save.cpp -- Clean native C++ pak_page_back
void tfs_pak_page_back(P<void> editor);
// func_801332F0: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_loops_combat.cpp -- Clean native C++ wrestler_state_134_grapple_from_outside
void glc_wrestler_state_134_grapple_from_outside(P<void> step);
// func_80133308: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_ai_menus.cpp -- Clean native C++ rules_set_for_match_type
s32 gam_rules_set_for_match_type(void);
// func_801333C0: exe/WWFNoMercyRecomp/src/main/native/native_rom_pfs_menus_combat.cpp -- Clean native C++ close_pak_page_to_editor
void pmc_close_pak_page_to_editor(P<void> editor);
// func_801333E4: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_combat_fx.cpp -- Clean native C++ wrestler_state_135_grappled_from_outside
void gcf_wrestler_state_135_grappled_from_outside(P<void> step);
// func_80133434: exe/WWFNoMercyRecomp/src/main/native/native_rom_menus_pages.cpp -- Clean native C++ set_option_row_label
u32 menu_set_option_row_label(P<void> row, s32 label);
// func_80133478: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_loops_combat.cpp -- Clean native C++ open_row_choice_list
void glc_open_row_choice_list(s32 screen);
// func_80133584: exe/WWFNoMercyRecomp/src/main/native/native_rom_search_loops_save.cpp -- Clean native C++ wrestler_state_156_grapple_man_on_apron
void sls_wrestler_state_156_grapple_man_on_apron(P<void> step);
// func_80133624: exe/WWFNoMercyRecomp/src/main/native/native_rom_search_loops_save.cpp -- Clean native C++ wrestler_state_157_grappled_on_apron
void sls_wrestler_state_157_grappled_on_apron(P<void> step);
// func_8013364C: exe/WWFNoMercyRecomp/src/main/native/native_rom_story_scheduler_draw.cpp -- Clean native C++ pak_page_to_editor
void ssd_pak_page_to_editor(P<void> editor);
// func_80133668: exe/WWFNoMercyRecomp/src/main/native/native_rom_bones_rules_combat.cpp -- Clean native C++ step_option_row_choice
s32 brc_step_option_row_choice(P<void> row);
// func_801336D4: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_wrestler_menus.cpp -- Clean native C++ place_ringside_grapple_pair
void gwm_place_ringside_grapple_pair(P<void> step);
// func_801337A8: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_loops_combat.cpp -- Clean native C++ load_rules_for_context
void glc_load_rules_for_context(s32 mode);
// func_801337B0: exe/WWFNoMercyRecomp/src/main/native/native_rom_controllers.cpp -- Clean native C++ controller_pak_page_enter
void ctrl_pak_page_enter(void);
// func_801337D8: exe/WWFNoMercyRecomp/src/main/native/native_rom_controllers.cpp -- Clean native C++ controller_pak_page_leave
void ctrl_pak_page_leave(void);
// func_801337E0: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_large_d.cpp -- Clean native C++ controller_pak_page_run
void gld_controller_pak_page_run(s32 editor);
// func_80133988: exe/WWFNoMercyRecomp/src/main/native/native_rom_gfx_editor_ai.cpp -- Clean native C++ layout_rules_rows
s32 gea_layout_rules_rows(s32 mode);
// func_80133ABC: exe/WWFNoMercyRecomp/src/main/native/native_rom_weapons_rules.cpp -- Clean native C++ flag_unwinnable_rules
s32 wr_flag_unwinnable_rules(void);
// func_80133B34: exe/WWFNoMercyRecomp/src/main/native/native_rom_ai_menus_audio.cpp -- Clean native C++ rules_page_kind
s32 ama_rules_page_kind(void);
// func_80133C44: exe/WWFNoMercyRecomp/src/main/native/native_rom_arena_widgets_anim.cpp -- Clean native C++ rules_page_has_back_row
s32 awa_rules_page_has_back_row(void);
// func_80133C58: exe/WWFNoMercyRecomp/src/main/native/native_rom_gfx_text_audio.cpp -- Clean native C++ step_short_slide
s32 gta_step_short_slide(P<void> step);
// func_80133CC0: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_combat_editor.cpp -- Clean native C++ wrestler_state_56_pull_up_lying_man
void gce_wrestler_state_56_pull_up_lying_man(P<void> step);
// func_80133CD8: exe/WWFNoMercyRecomp/src/main/native/native_rom_hud_flash_story.cpp -- Clean native C++ init_championship_list
void hfs_init_championship_list(void);
// func_80133DF8: exe/WWFNoMercyRecomp/src/main/native/native_rom_combat_ai_audio.cpp -- Clean native C++ init_rules_page
void caa_init_rules_page(void);
// func_80133FBC: exe/WWFNoMercyRecomp/src/main/native/native_rom_weapons_rules.cpp -- Clean native C++ reinit_rules_page
void wr_reinit_rules_page(void);
// func_80133FD8: exe/WWFNoMercyRecomp/src/main/native/native_rom_short_helpers.cpp -- Clean native C++ empty_80133FD8
void sh_empty_80133FD8(void);
// func_80133FE0: exe/WWFNoMercyRecomp/src/main/native/native_rom_bones_rules_combat.cpp -- Clean native C++ apply_changed_rule_rows
s32 brc_apply_changed_rule_rows(void);
// func_801340A0: exe/WWFNoMercyRecomp/src/main/native/native_rom_weapons_rules.cpp -- Clean native C++ close_rules_choice_list
void wr_close_rules_choice_list(void);
// func_80134114: exe/WWFNoMercyRecomp/src/main/native/native_rom_clean_final_goto.cpp -- Clean native C++ wrestler_state_57_pulled_up
void cfg_wrestler_state_57_pulled_up(P<void> step);
// func_80134280: exe/WWFNoMercyRecomp/src/main/native/native_rom_controllers.cpp -- Clean native C++ pressed_layout_button
s32 ctrl_pressed_layout_button(P<void> pad);
// func_801342C0: exe/WWFNoMercyRecomp/src/main/native/native_rom_controllers.cpp -- Clean native C++ assign_button_in_layout
void ctrl_assign_button_in_layout(s32 player, s32 slot, u32 value);
// func_80134314: exe/WWFNoMercyRecomp/src/main/native/native_rom_controllers.cpp -- Clean native C++ build_button_layout_rows
void ctrl_build_button_layout_rows(s32 player);
// func_8013437C: exe/WWFNoMercyRecomp/src/main/native/native_rom_controllers.cpp -- Clean native C++ init_button_layout_page
void ctrl_init_button_layout_page(void);
// func_801343D4: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_combat_fx.cpp -- Clean native C++ button_layout_page_run
s32 gcf_button_layout_page_run(void);
// func_80134420: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_large_c.cpp -- Clean native C++ start_placement_slide
void glc2_start_placement_slide(P<void> wrestler, P<void> other, s32 dpad);
// func_801345FC: exe/WWFNoMercyRecomp/src/main/native/native_rom_arena_widgets_anim.cpp -- Clean native C++ clear_match_slots
void awa_clear_match_slots(void);
// func_80134698: exe/WWFNoMercyRecomp/src/main/native/native_rom_wrestler_anim.cpp -- Clean native C++ put_pick_in_slot
void wrs_put_pick_in_slot(s32 slot, s32 pick, s32 extra);
// func_8013471C: exe/WWFNoMercyRecomp/src/main/native/native_rom_wrestler_helpers.cpp -- Clean native C++ copy_pick_extra_to_slot
void wh_copy_pick_extra_to_slot(s32 pick, s32 slot);
// func_80134760: exe/WWFNoMercyRecomp/src/main/native/native_rom_wrestler_helpers.cpp -- Clean native C++ put_pick_in_slot_as
void wh_put_pick_in_slot_as(s32 slot, s32 pick, s32 controller);
// func_801347B0: exe/WWFNoMercyRecomp/src/main/native/native_rom_wrestler_helpers.cpp -- Clean native C++ put_player_1_superstar_in_slot
void wh_put_player_1_superstar_in_slot(s32 slot, s32 id, s32 costume);
// func_80134800: exe/WWFNoMercyRecomp/src/main/native/native_rom_wrestler_helpers.cpp -- Clean native C++ put_cpu_superstar_in_slot
void wh_put_cpu_superstar_in_slot(s32 slot, s32 id, s32 costume);
// func_80134830: exe/WWFNoMercyRecomp/src/main/native/native_rom_weapons_rules.cpp -- Clean native C++ rumble_eligible
s32 wr_rumble_eligible(s32 id);
// func_801350D4: exe/WWFNoMercyRecomp/src/main/native/native_rom_quads_combat_save.cpp -- Clean native C++ copy_all_costumes
void qcs_copy_all_costumes(s32 to_id, s32 from_id);
// func_80135168: exe/WWFNoMercyRecomp/src/main/native/native_rom_cards_hud_sound.cpp -- Clean native C++ swap_superstar_records
void chs_swap_superstar_records(s32 first, s32 second);
// func_80135178: exe/WWFNoMercyRecomp/src/main/native/native_rom_short_helpers.cpp -- Clean native C++ always_zero_80135178
s32 sh_always_zero_80135178(void);
// func_80135180: exe/WWFNoMercyRecomp/src/main/native/native_rom_controllers.cpp -- Clean native C++ set_vs_card_controller_rows
void ctrl_set_vs_card_rows(s32 off);
// func_801351E4: exe/WWFNoMercyRecomp/src/main/native/native_rom_pfs_menus_combat.cpp -- Clean native C++ start_slide_off_wall
void pmc_start_slide_off_wall(P<void> wrestler, s32 steps, s32 turn, s32 distance);
// func_80135274: exe/WWFNoMercyRecomp/src/main/native/native_rom_menus_widgets.cpp -- Clean native C++ game_boy_page_enter
void mn_game_boy_page_enter(void);
// func_8013529C: exe/WWFNoMercyRecomp/src/main/native/native_rom_menus_widgets.cpp -- Clean native C++ game_boy_page_leave
void mn_game_boy_page_leave(void);
// func_801352A4: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_large_b.cpp -- Clean native C++ game_boy_page_run
void glb_game_boy_page_run(s32 editor);
// func_801352AC: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_loops_combat.cpp -- Clean native C++ vs_card_ready_input
s32 glc_vs_card_ready_input(void);
// func_8013533C: exe/WWFNoMercyRecomp/src/main/native/native_rom_combat_ai_audio.cpp -- Clean native C++ start_slide_off_cage_wall
void caa_start_slide_off_cage_wall(P<void> wrestler, P<void> other);
// func_801353F8: exe/WWFNoMercyRecomp/src/main/native/native_rom_controllers.cpp -- Clean native C++ set_slot_controllers_from_player_option
void ctrl_set_slot_controllers_from_player_option(s32 option);
// func_80135534: exe/WWFNoMercyRecomp/src/main/native/native_rom_gfx_editor_ai.cpp -- Clean native C++ init_vs_card
void gea_init_vs_card(s32 arg0);
// func_801356A4: exe/WWFNoMercyRecomp/src/main/native/native_rom_cards_hud_sound.cpp -- Clean native C++ step_timed_slide
s32 chs_step_timed_slide(P<void> wrestler, s32 other);
// func_80135720: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_combat_editor.cpp -- Clean native C++ wrestler_state_166_partner_save_166
void gce_wrestler_state_166_partner_save_166(P<void> step);
// func_80135728: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_combat_editor.cpp -- Clean native C++ set_up_match_slots
void gce_set_up_match_slots(s32 clear);
// func_80135C1C: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_combat_editor.cpp -- Clean native C++ wrestler_state_167_partner_save_167
void gce_wrestler_state_167_partner_save_167(P<void> step);
// func_80135DF8: exe/WWFNoMercyRecomp/src/main/native/native_rom_gfx_text_audio.cpp -- Clean native C++ signed_count_step
s32 gta_signed_count_step(s32 difference);
// func_80135E4C: exe/WWFNoMercyRecomp/src/main/native/native_rom_gfx_editor_ai.cpp -- Clean native C++ show_gb_superstar
s32 gea_show_gb_superstar(P<void> editor, s32 save, s32 index, s32 arg3);
// func_80135E74: exe/WWFNoMercyRecomp/src/main/native/native_rom_short_helpers.cpp -- Clean native C++ empty_80135E74
void sh_empty_80135E74(void);
// func_80135E7C: exe/WWFNoMercyRecomp/src/main/native/native_rom_cards_hud_sound.cpp -- Clean native C++ apply_difficulty_to_entrants
void chs_apply_difficulty_to_entrants(void);
// func_80135EE8: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_combat_editor.cpp -- Clean native C++ set_match_flags_from_kind
void gce_set_match_flags_from_kind(void);
// func_80136094: exe/WWFNoMercyRecomp/src/main/native/native_rom_story_scheduler_draw.cpp -- Clean native C++ wrestler_state_168_reach_for_tag
void ssd_wrestler_state_168_reach_for_tag(P<void> step);
// func_801361C0: exe/WWFNoMercyRecomp/src/main/native/native_rom_quads_combat_save.cpp -- Clean native C++ wrestler_state_169_tag_partner
void qcs_wrestler_state_169_tag_partner(P<void> step);
// func_80136240: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_large_c.cpp -- Clean native C++ wrestler_state_70_ground_grapple_set_up
void glc2_wrestler_state_70_ground_grapple_set_up(P<void> step);
// func_801362BC: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_combat_fx.cpp -- Clean native C++ superstar_in_saved_story
s32 gcf_superstar_in_saved_story(s32 id);
// func_80136508: exe/WWFNoMercyRecomp/src/main/native/native_rom_save_story.cpp -- Clean native C++ story_uses_special_superstar
s32 save_story_uses_special_superstar(void);
// func_8013655C: exe/WWFNoMercyRecomp/src/main/native/native_rom_ai_menus_audio.cpp -- Clean native C++ clear_removed_ally_refs
void ama_clear_removed_ally_refs(P<s32> ids, s32 count);
// func_80136934: exe/WWFNoMercyRecomp/src/main/native/native_rom_weapons_rules.cpp -- Clean native C++ superstar_not_in_match_slots
s32 wr_superstar_not_in_match_slots(s32 id);
// func_80136AA8: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_combat_editor.cpp -- Clean native C++ wrestler_state_71_ground_grappled_man
void gce_wrestler_state_71_ground_grappled_man(P<void> step, s32 arg3);
// func_80136C70: exe/WWFNoMercyRecomp/src/main/native/native_rom_menus_widgets.cpp -- Clean native C++ page_dialog_result
s32 mn_page_dialog_result(void);
// func_80136C7C: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_large_c.cpp -- Clean native C++ show_page_dialog
void glc2_show_page_dialog(s32 message, s32 kind);
// func_80136D90: exe/WWFNoMercyRecomp/src/main/native/native_rom_ai_menus_audio.cpp -- Clean native C++ pick_ground_grapple_move
s32 ama_pick_ground_grapple_move(P<void> wrestler, P<void> wrestler_2);
// func_80136FBC: exe/WWFNoMercyRecomp/src/main/native/native_rom_wrestler_anim.cpp -- Clean native C++ roll_ground_grapple_reversal
void wrs_roll_ground_grapple_reversal(P<void> man, P<void> attacker, s32 pressed);
// func_8013702C: exe/WWFNoMercyRecomp/src/main/native/native_rom_menus_widgets.cpp -- Clean native C++ select_id_not_edit_buffer
s32 mn_select_id_not_edit_buffer(s32 id);
// func_80137044: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_wrestler_menus.cpp -- Clean native C++ wrestler_state_72_hold
void gwm_wrestler_state_72_hold(P<void> step);
// func_80137064: exe/WWFNoMercyRecomp/src/main/native/native_rom_menus_pages.cpp -- Clean native C++ select_state_allows_id
s32 menu_select_state_allows_id(s32 id);
// func_801370A4: exe/WWFNoMercyRecomp/src/main/native/native_rom_save_story.cpp -- Clean native C++ any_category_8_unlocked
s32 save_any_category_8_unlocked(void);
// func_801370FC: exe/WWFNoMercyRecomp/src/main/native/native_rom_lookup_dispatch.cpp -- Clean native C++ superstar_offered
s32 lkd_superstar_offered(s32 id);
// func_80137160: exe/WWFNoMercyRecomp/src/main/native/native_rom_core_helpers.cpp -- Clean native C++ superstar_exists
s32 core_superstar_exists(s32 id);
// func_80137198: exe/WWFNoMercyRecomp/src/main/native/native_rom_engine_utils.cpp -- Clean native C++ count_paired_superstars
s32 eng_count_paired_superstars(void);
// func_801372D8: exe/WWFNoMercyRecomp/src/main/native/native_rom_menus_pages.cpp -- Clean native C++ first_picks_costume_of
u32 menu_first_picks_costume_of(s32 id);
// func_80137364: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_large_b.cpp -- Clean native C++ wrestler_state_73_held
void glb_wrestler_state_73_held(P<void> step, s32 arg2, s32 arg3);
// func_801373E4: exe/WWFNoMercyRecomp/src/main/native/native_rom_quads_combat_save.cpp -- Clean native C++ not_current_title_holder
s32 qcs_not_current_title_holder(s32 id);
// func_80137468: exe/WWFNoMercyRecomp/src/main/native/native_rom_combat_ai_audio.cpp -- Clean native C++ fill_select_page_rows
void caa_fill_select_page_rows(s32 screen);
// func_8013765C: exe/WWFNoMercyRecomp/src/main/native/native_rom_bones_rules_combat.cpp -- Clean native C++ nearest_selectable_row
s32 brc_nearest_selectable_row(s32 row, P<void> record);
// func_80137714: exe/WWFNoMercyRecomp/src/main/native/native_rom_story_scheduler_draw.cpp -- Clean native C++ enter_select_page
void ssd_enter_select_page(s32 screen);
// func_80137B34: exe/WWFNoMercyRecomp/src/main/native/native_rom_search_loops_save.cpp -- Clean native C++ select_page_list_input
s32 sls_select_page_list_input(s32 screen);
// func_80137B6C: exe/WWFNoMercyRecomp/src/main/native/native_rom_gfx_editor_ai.cpp -- Clean native C++ move_hold_pair_toward_ropes
void gea_move_hold_pair_toward_ropes(P<void> held, P<void> holder, s32 buttons);
// func_80137C28: exe/WWFNoMercyRecomp/src/main/native/native_rom_story_scheduler_draw.cpp -- Clean native C++ toggle_select_page_list
void ssd_toggle_select_page_list(s32 screen);
// func_80137D84: exe/WWFNoMercyRecomp/src/main/native/native_rom_cards_hud_sound.cpp -- Clean native C++ clamp_record_counts
void chs_clamp_record_counts(P<void> record);
// func_80137D90: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_loops_combat.cpp -- Clean native C++ tag_man_may_roam
s32 glc_tag_man_may_roam(P<void> wrestler);
// func_80137E40: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_wrestler_menus.cpp -- Clean native C++ set_up_rumble_slots
void gwm_set_up_rumble_slots(void);
// func_80137E74: exe/WWFNoMercyRecomp/src/main/native/native_rom_wrestler_anim.cpp -- Clean native C++ tag_man_must_return
s32 wrs_tag_man_must_return(s32 wrestler);
// func_80137F24: exe/WWFNoMercyRecomp/src/main/native/native_rom_wrestler_anim.cpp -- Clean native C++ count_tag_man_out_of_place
void wrs_count_tag_man_out_of_place(P<void> wrestler);
// func_80137F84: exe/WWFNoMercyRecomp/src/main/native/native_rom_short_helpers.cpp -- Clean native C++ count_legal_man_time
void sh_count_legal_man_time(P<void> wrestler);
// func_80137FD0: exe/WWFNoMercyRecomp/src/main/native/native_rom_physics.cpp -- Clean native C++ mark_tag_man_apron_bits
void phys_mark_tag_man_apron_bits(P<void> wrestler);
// func_801380F8: exe/WWFNoMercyRecomp/src/main/native/native_rom_pfs_menus_combat.cpp -- Clean native C++ try_tag_corner_wait
s32 pmc_try_tag_corner_wait(P<void> wrestler);
// func_801381E0: exe/WWFNoMercyRecomp/src/main/native/native_rom_physics.cpp -- Clean native C++ at_own_tag_corner
s32 phys_at_own_tag_corner(P<void> wrestler);
// func_801382BC: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_ai_menus.cpp -- Clean native C++ try_corner_tag
s32 gam_try_corner_tag(P<void> step);
// func_80138360: exe/WWFNoMercyRecomp/src/main/native/native_rom_story_scheduler_draw.cpp -- Clean native C++ story_match_rating
s32 ssd_story_match_rating(void);
// func_801384A0: exe/WWFNoMercyRecomp/src/main/native/native_rom_core_helpers.cpp -- Clean native C++ bodies_within_range
s32 core_bodies_within_range(s32 a, s32 b);
// func_801384E4: exe/WWFNoMercyRecomp/src/main/native/native_rom_physics.cpp -- Clean native C++ set_corner_tag_states
void phys_set_corner_tag_states(P<void> wrestler, s32 partner, s32 skip_ahead);
// func_80138588: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_combat_fx.cpp -- Clean native C++ wrestler_state_149_tag_corner_wait
void gcf_wrestler_state_149_tag_corner_wait(P<void> step);
// func_801386E0: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_ai_menus.cpp -- Clean native C++ run_page_dialog
s32 gam_run_page_dialog(P<void> editor);
// func_8013874C: exe/WWFNoMercyRecomp/src/main/native/native_teams.cpp -- team tag handover preserves active hold/move pairs on other slots natively (replaces RECOMP_HOOK func_8013874C)
void teams_tagged_in(P<void> step);
// func_801388B0: exe/WWFNoMercyRecomp/src/main/native/native_rom_search_loops_save.cpp -- Clean native C++ wrestler_state_148_tagging_out_at_corner
void sls_wrestler_state_148_tagging_out_at_corner(P<void> step);
// func_801388D0: exe/WWFNoMercyRecomp/src/main/native/native_rom_short_helpers.cpp -- Clean native C++ empty_801388D0
void sh_empty_801388D0(void);
// func_801388E0: exe/WWFNoMercyRecomp/src/main/native/native_rom_hud_tiles_menus_ai.cpp -- Clean native C++ init_menu_widgets
void htm_init_menu_widgets(void);
// func_80138994: exe/WWFNoMercyRecomp/src/main/native/native_rom_gfx_editor_ai.cpp -- Clean native C++ hand_over_legal_man
void gea_hand_over_legal_man(P<void> wrestler);
// func_80138B14: exe/WWFNoMercyRecomp/src/main/native/native_rom_pfs_menus_combat.cpp -- Clean native C++ non_legal_man_free_to_act
s32 pmc_non_legal_man_free_to_act(s32 slot);
// func_80138BE0: exe/WWFNoMercyRecomp/src/main/native/native_rom_bones_rules_combat.cpp -- Clean native C++ tag_man_entry_check
s32 brc_tag_man_entry_check(P<void> wrestler);
// func_80138C54: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_loops_combat.cpp -- Clean native C++ non_legal_man_already_in_ring
s32 glc_non_legal_man_already_in_ring(P<void> wrestler);
// func_80138CC0: exe/WWFNoMercyRecomp/src/main/native/native_rom_gfx_editor_ai.cpp -- Clean native C++ free_menu_widgets
void gea_free_menu_widgets(void);
// func_80138D10: exe/WWFNoMercyRecomp/src/main/native/native_rom_menus_ai_fx_pfs.cpp -- Clean native C++ fill_results_table_stats
void maf_fill_results_table_stats(void);
// func_80138D40: exe/WWFNoMercyRecomp/src/main/native/native_rom_cards_hud_sound.cpp -- Clean native C++ retarget_from_paired_man
void chs_retarget_from_paired_man(P<void> wrestler);
// func_80138E10: exe/WWFNoMercyRecomp/src/main/native/native_rom_gfx_editor_ai.cpp -- Clean native C++ any_menu_widget_shown
s32 gea_any_menu_widget_shown(void);
// func_80138E30: exe/WWFNoMercyRecomp/src/main/native/native_rom_gfx_text_audio.cpp -- Clean native C++ tick_clock
s32 gta_tick_clock(P<void> clock, s32 rate);
// func_80138E80: exe/WWFNoMercyRecomp/src/main/native/native_rom_short_helpers.cpp -- Clean native C++ set_clock
void sh_set_clock(P<void> clock, s32 minutes, s32 seconds);
// func_80138E90: exe/WWFNoMercyRecomp/src/main/native/native_rom_arena_widgets_anim.cpp -- Clean native C++ mark_dive_at_lying_man
s32 awa_mark_dive_at_lying_man(P<void> wrestler);
// func_80138EF8: exe/WWFNoMercyRecomp/src/main/native/native_rom_arena_widgets_anim.cpp -- Clean native C++ wait_menu_widgets_gone
s32 awa_wait_menu_widgets_gone(void);
// func_80138F54: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_combat_editor.cpp -- Clean native C++ start_dive_flight
void gce_start_dive_flight(P<void> diver, s32 man);
// func_80138FBC: exe/WWFNoMercyRecomp/src/main/native/native_rom_pfs_menus_combat.cpp -- Clean native C++ set_card_rows_y
s32 pmc_set_card_rows_y(s32 row, s32 y);
// func_80138FD8: exe/WWFNoMercyRecomp/src/main/native/native_rom_menus_widgets.cpp -- Clean native C++ widgets_closing
s32 mn_widgets_closing(void);
// func_80138FE8: exe/WWFNoMercyRecomp/src/main/native/native_rom_menus_widgets.cpp -- Clean native C++ set_widget_close_frames
void mn_set_widget_close_frames(s32 frames);
// func_80138FF4: exe/WWFNoMercyRecomp/src/main/native/native_rom_bones_rules_combat.cpp -- Clean native C++ flip_widget_pool
void brc_flip_widget_pool(void);
// func_801390A8: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_large_a.cpp -- Clean native C++ make_picture_widget
void gla_make_picture_widget(s32 pool, s32 index, s32 x, s32 y, s32 width, s32 height, u16 picture_file, u16 palette_file, s32 parent, s32 after, s32 flags);
// func_801390AC: exe/WWFNoMercyRecomp/src/main/native/native_rom_menus_pages.cpp -- Clean native C++ count_card_matches
s32 menu_count_card_matches(void);
// func_801390FC: exe/WWFNoMercyRecomp/src/main/native/native_rom_menus_pages.cpp -- Clean native C++ first_unplayed_card_match
s32 menu_first_unplayed_card_match(s32 limit);
// func_8013913C: exe/WWFNoMercyRecomp/src/main/native/native_rom_menus_pages.cpp -- Clean native C++ set_current_card_match
void menu_set_current_card_match(s32 n);
// func_801391B0: exe/WWFNoMercyRecomp/src/main/native/native_rom_cards_hud_sound.cpp -- Clean native C++ select_card_match
s32 chs_select_card_match(s32 n);
// func_8013922C: exe/WWFNoMercyRecomp/src/main/native/native_rom_cards_hud_sound.cpp -- Clean native C++ clear_card
void chs_clear_card(s32 card);
// func_801392F0: exe/WWFNoMercyRecomp/src/main/native/native_rom_gfx_editor_ai.cpp -- Clean native C++ init_card_page
s32 gea_init_card_page(void);
// func_801394BC: exe/WWFNoMercyRecomp/src/main/native/native_rom_bones_rules_combat.cpp -- Clean native C++ choose_belt_and_go_to_select
s32 brc_choose_belt_and_go_to_select(u32 choice);
// func_80139554: exe/WWFNoMercyRecomp/src/main/native/native_rom_weapons_rules.cpp -- Clean native C++ record_card_match_result
void wr_record_card_match_result(s32 result);
// func_80139608: exe/WWFNoMercyRecomp/src/main/native/native_rom_arena_widgets_anim.cpp -- Clean native C++ set_card_page_buttons
void awa_set_card_page_buttons(void);
// func_801396C8: exe/WWFNoMercyRecomp/src/main/native/native_rom_cards_hud_sound.cpp -- Clean native C++ update_card_audience
void chs_update_card_audience(void);
// func_8013977C: exe/WWFNoMercyRecomp/src/main/native/native_rom_lookup_dispatch.cpp -- Clean native C++ award_match_money
s32 lkd_award_match_money(s32 award);
// func_8013998C: exe/WWFNoMercyRecomp/src/main/native/native_rom_weapons_rules.cpp -- Clean native C++ match_money_earned
s32 wr_match_money_earned(void);
// func_801399B0: exe/WWFNoMercyRecomp/src/main/native/native_rom_menus_ai_fx_pfs.cpp -- Clean native C++ step_dive_flight
void maf_step_dive_flight(P<void> diver, s32 man, s32 aim);
// func_80139A44: exe/WWFNoMercyRecomp/src/main/native/native_rom_pfs_menus_combat.cpp -- Clean native C++ return_to_card_after_match
s32 pmc_return_to_card_after_match(s32 result);
// func_80139B48: exe/WWFNoMercyRecomp/src/main/native/native_rom_tournament_fx_save.cpp -- Clean native C++ set_card_progress_buttons
void tfs_set_card_progress_buttons(void);
// func_80139B90: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_large_a.cpp -- Clean native C++ make_picture_part_widget
void gla_make_picture_part_widget(s32 pool, s32 index, s32 x, s32 y, s32 width, s32 height, u16 picture_file, u16 palette_file, s32 u, s32 arg9, s32 arg10, s32 arg11, s32 parent, s32 after, s32 flags);
// func_80139C28: exe/WWFNoMercyRecomp/src/main/native/native_rom_pfs_menus_combat.cpp -- Clean native C++ place_card_rows
void pmc_place_card_rows(s32 slide);
// func_80139D24: exe/WWFNoMercyRecomp/src/main/native/native_rom_weapons_rules.cpp -- Clean native C++ go_to_after_match_screen
s32 wr_go_to_after_match_screen(s32 kind, s32 screen, s32 value);
// func_80139DCC: exe/WWFNoMercyRecomp/src/main/native/native_rom_menus_pages.cpp -- Clean native C++ new_card
void menu_new_card(void);
// func_80139E1C: exe/WWFNoMercyRecomp/src/main/native/native_rom_cards_hud_sound.cpp -- Clean native C++ card_audience_level
s32 chs_card_audience_level(void);
// func_80139E74: exe/WWFNoMercyRecomp/src/main/native/native_rom_tournament_fx_save.cpp -- Clean native C++ finish_dive
void tfs_finish_dive(P<void> diver);
// func_80139E90: exe/WWFNoMercyRecomp/src/main/native/native_rom_combat_ai_audio.cpp -- Clean native C++ card_page_action
s32 caa_card_page_action(s32 action);
// func_80139F10: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_combat_fx.cpp -- Clean native C++ check_dive_contact
s32 gcf_check_dive_contact(P<void> diver, P<void> target, s32 radius);
// func_8013A0A4: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_combat_editor.cpp -- Clean native C++ card_page_edit_action
s32 gce_card_page_edit_action(s32 action);
// func_8013A1A4: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_loops_combat.cpp -- Clean native C++ man_meets_dive
s32 glc_man_meets_dive(s32 man, s32 diver);
// func_8013A2F0: exe/WWFNoMercyRecomp/src/main/native/native_rom_hud_tiles_menus_ai.cpp -- Clean native C++ dive_lands_on_man
void htm_dive_lands_on_man(P<void> diver, P<void> man);
// func_8013A63C: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_loops_combat.cpp -- Clean native C++ check_dive_reach_contact
void glc_check_dive_reach_contact(P<void> wrestler, s32 airborne);
// func_8013A690: exe/WWFNoMercyRecomp/src/main/native/native_rom_clean_final_goto.cpp -- Clean native C++ make_backdrop_widget
void cfg_make_backdrop_widget(s32 pool, s32 index, s32 picture_file, s32 palette_file);
// func_8013A738: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_combat_fx.cpp -- Clean native C++ pick_turnbuckle_move
s32 gcf_pick_turnbuckle_move(P<void> climber, P<void> target);
// func_8013A8B0: exe/WWFNoMercyRecomp/src/main/native/native_rom_ai_menus_audio.cpp -- Clean native C++ card_page_run
s32 ama_card_page_run(void);
// func_8013A9D4: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_large_b.cpp -- Clean native C++ wrestler_state_10_up_on_turnbuckle
void glb_wrestler_state_10_up_on_turnbuckle(s32 step_context);
// func_8013AA48: exe/WWFNoMercyRecomp/src/main/native/native_rom_story_scheduler_draw.cpp -- Clean native C++ start_card_match
s32 ssd_start_card_match(s32 n);
// func_8013AB54: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_wrestler_menus.cpp -- Clean native C++ make_text_widget
s32 gwm_make_text_widget(s32 pool, s32 index, s32 x, s32 y, s32 spacing, s32 height, s32 text, u32 flags, s32 parent, s32 after);
// func_8013ABD0: exe/WWFNoMercyRecomp/src/main/native/native_rom_menus_ai_fx_pfs.cpp -- Clean native C++ store_card_match
s32 maf_store_card_match(void);
// func_8013AE64: exe/WWFNoMercyRecomp/src/main/native/native_rom_pfs_menus_combat.cpp -- Clean native C++ lacks_ability_2
s32 pmc_lacks_ability_2(s32 id);
// func_8013AF04: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_loops_combat.cpp -- Clean native C++ byte_list_matches_pair
s32 glc_byte_list_matches_pair(P<void> list, P<void> pair);
// func_8013AF70: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_loops_combat.cpp -- Clean native C++ make_symbol_text_widget
void glc_make_symbol_text_widget(s32 pool, s32 index, s32 x, s32 y, s32 arg4, s32 arg5, s32 text, s32 parent, s32 after);
// func_8013B034: exe/WWFNoMercyRecomp/src/main/native/native_rom_cards_hud_sound.cpp -- Clean native C++ text_reaches_width
s32 chs_text_reaches_width(s32 width, P<u8> text);
// func_8013B09C: exe/WWFNoMercyRecomp/src/main/native/native_rom_short_helpers.cpp -- Clean native C++ always_minus_one_8013B09C
s32 sh_always_minus_one_8013B09C(void);
// func_8013B0A4: exe/WWFNoMercyRecomp/src/main/native/native_rom_weapons_rules.cpp -- Clean native C++ find_special_match_entry
P<u8> wr_find_special_match_entry(s32 key);
// func_8013B0B4: exe/WWFNoMercyRecomp/src/main/native/native_teams.cpp -- team matches (>3 a side) spare own waiting teammates on the apron during state-114 outside dive natively (replaces RECOMP_HOOK func_8013B0B4)
void teams_outside_dive(P<void> step, s32 radius);
// func_8013B0D8: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_large_a.cpp -- Clean native C++ make_text_and_picture_widget
void gla_make_text_and_picture_widget(s32 pool, s32 index, s32 widget_x, s32 widget_y, s32 text_size, s32 text_height, s32 text, u32 flags, s32 box_x, s32 box_y, s32 box_width, s32 box_height, u16 picture_file, u16 palette_file, s32 parent, s32 after);
// func_8013B0E4: exe/WWFNoMercyRecomp/src/main/native/native_rom_weapons_rules.cpp -- Clean native C++ special_match_entry_for_slot_0
s32 wr_special_match_entry_for_slot_0(void);
// func_8013B14C: exe/WWFNoMercyRecomp/src/main/native/native_rom_audio_gfx_menus.cpp -- Clean native C++ start_special_superstar_match
s32 agm_start_special_superstar_match(s32 key);
// func_8013B34C: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_combat_fx.cpp -- Clean native C++ wrestler_state_115_116_rope_dive_at_lying_man
void gcf_wrestler_state_115_116_rope_dive_at_lying_man(P<void> step, s32 radius);
// func_8013B44C: exe/WWFNoMercyRecomp/src/main/native/native_rom_weapons_rules.cpp -- Clean native C++ reload_titles
void wr_reload_titles(void);
// func_8013B478: exe/WWFNoMercyRecomp/src/main/native/native_rom_hud_flash_story.cpp -- Clean native C++ title_state
s32 hfs_title_state(s32 title, s32 strict);
// func_8013B538: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_combat_fx.cpp -- Clean native C++ wrestler_state_117_118_192_dive_at_man_outside
void gcf_wrestler_state_117_118_192_dive_at_man_outside(P<void> step, s32 arg2);
// func_8013B57C: exe/WWFNoMercyRecomp/src/main/native/native_rom_short_helpers.cpp -- Clean native C++ empty_8013B57C
void sh_empty_8013B57C(void);
// func_8013B584: exe/WWFNoMercyRecomp/src/main/native/native_rom_controllers.cpp -- Clean native C++ set_title_page_buttons
void ctrl_set_title_page_buttons(s32 set);
// func_8013B5F8: exe/WWFNoMercyRecomp/src/main/native/native_rom_lookup_dispatch.cpp -- Clean native C++ layout_title_page_rows
s32 lkd_layout_title_page_rows(s32 arg0);
// func_8013B704: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_combat_fx.cpp -- Clean native C++ wrestler_state_119_springboard_attack
void gcf_wrestler_state_119_springboard_attack(P<void> step, s32 radius);
// func_8013B884: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_loops_combat.cpp -- Clean native C++ pick_a_at_ropes_move
s32 glc_pick_a_at_ropes_move(s32 wrestler, P<void> target);
// func_8013B988: exe/WWFNoMercyRecomp/src/main/native/native_rom_weapons_rules.cpp -- Clean native C++ set_match_title_from_label
s32 wr_set_match_title_from_label(s32 label);
// func_8013B9E0: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_combat_fx.cpp -- Clean native C++ wrestler_state_120_springboard_attack_b
void gcf_wrestler_state_120_springboard_attack_b(P<void> step, s32 radius);
// func_8013BA00: exe/WWFNoMercyRecomp/src/main/native/native_rom_weapons_rules.cpp -- Clean native C++ continue_without_title
s32 wr_continue_without_title(void);
// func_8013BA38: exe/WWFNoMercyRecomp/src/main/native/native_rom_weapons_rules.cpp -- Clean native C++ vacate_current_title
void wr_vacate_current_title(void);
// func_8013BABC: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_large_a.cpp -- Clean native C++ title_history_action
s32 gla_title_history_action(s32 action);
// func_8013BB54: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_wrestler_menus.cpp -- Clean native C++ make_shaded_box_widget
void gwm_make_shaded_box_widget(s32 pool, s32 index, s32 x, s32 y, s32 width, s32 height, P<void> colours, s32 parent, s32 after);
// func_8013BB78: exe/WWFNoMercyRecomp/src/main/native/native_teams.cpp -- team matches (>3 a side) spare own waiting teammates on the apron during state-113 dive over ropes natively (replaces RECOMP_HOOK func_8013BB78)
void teams_dive_over_ropes(P<void> step, s32 radius);
// func_8013BE70: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_wrestler_menus.cpp -- Clean native C++ wrestler_state_207_dive_off_cage_wall
void gwm_wrestler_state_207_dive_off_cage_wall(P<void> step, s32 radius);
// func_8013C164: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_large_b.cpp -- Clean native C++ wrestler_state_121_125_dive_from_turnbuckle
void glb_wrestler_state_121_125_dive_from_turnbuckle(P<void> step_context);
// func_8013C174: exe/WWFNoMercyRecomp/src/main/native/native_rom_weapons_rules.cpp -- Clean native C++ pick_title_reign_entry
s32 wr_pick_title_reign_entry(s32 entry);
// func_8013C200: exe/WWFNoMercyRecomp/src/main/native/native_rom_search_loops_save.cpp -- Clean native C++ store_title_reign_edit
void sls_store_title_reign_edit(void);
// func_8013C30C: exe/WWFNoMercyRecomp/src/main/native/native_rom_tournament_fx_save.cpp -- Clean native C++ set_data_page_tab_rows
void tfs_set_data_page_tab_rows(s32 tab);
// func_8013C400: exe/WWFNoMercyRecomp/src/main/native/native_rom_tournament_fx_save.cpp -- Clean native C++ show_data_page_title_panels
s32 tfs_show_data_page_title_panels(void);
// func_8013C4B4: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_wrestler_menus.cpp -- Clean native C++ make_path_widget
void gwm_make_path_widget(s32 pool, s32 index, s32 count, P<s32> points, P<void> colours, s32 thickness, s32 parent, s32 after);
// func_8013C4D4: exe/WWFNoMercyRecomp/src/main/native/native_rom_bones_rules_combat.cpp -- Clean native C++ show_data_page_panels_tab_1
s32 brc_show_data_page_panels_tab_1(void);
// func_8013C80C: exe/WWFNoMercyRecomp/src/main/native/native_rom_quads_combat_save.cpp -- Clean native C++ show_data_page_tab_2_list
s32 qcs_show_data_page_tab_2_list(void);
// func_8013C88C: exe/WWFNoMercyRecomp/src/main/native/native_rom_bones_rules_combat.cpp -- Clean native C++ show_data_page_card_list
s32 brc_show_data_page_card_list(void);
// func_8013C91C: exe/WWFNoMercyRecomp/src/main/native/native_rom_gfx_text_audio.cpp -- Clean native C++ switch_data_page_tab
s32 gta_switch_data_page_tab(s32 tab);
// func_8013C98C: exe/WWFNoMercyRecomp/src/main/native/native_rom_story_scheduler_draw.cpp -- Clean native C++ copy_superstar_data
void ssd_copy_superstar_data(s32 source, s32 destination);
// func_8013CA58: exe/WWFNoMercyRecomp/src/main/native/native_rom_clean_final_goto.cpp -- Clean native C++ make_title_bar_widgets
void cfg_make_title_bar_widgets(s32 pool, s32 index, s32 child, s32 x, s32 arg4, u16 arg5, u16 arg6, s32 arg7, u32 colour, u16 picture_file, u16 palette_file);
// func_8013CAE4: exe/WWFNoMercyRecomp/src/main/native/native_rom_audio_gfx_menus.cpp -- Clean native C++ copy_or_swap_edit_superstars
void agm_copy_or_swap_edit_superstars(s32 a, s32 b, s32 action);
// func_8013CAF0: exe/WWFNoMercyRecomp/src/main/native/native_rom_core_helpers.cpp -- Clean native C++ read_ability_fields_from_file
void core_read_ability_fields_from_file(s32 index, s32 file);
// func_8013CB38: exe/WWFNoMercyRecomp/src/main/native/native_rom_wrestler_helpers.cpp -- Clean native C++ unpack_moveset_entry
void wh_unpack_moveset_entry(s32 index, s32 src);
// func_8013CB60: exe/WWFNoMercyRecomp/src/main/native/native_rom_wrestler_helpers.cpp -- Clean native C++ load_file_and_unpack_slot_moveset
void wh_load_file_and_unpack_slot_moveset(s32 which, s32 file, s32 abilities);
// func_8013CC1C: exe/WWFNoMercyRecomp/src/main/native/native_rom_menus_widgets.cpp -- Clean native C++ data_page_leave_code
s32 mn_data_page_leave_code(void);
// func_8013CC3C: exe/WWFNoMercyRecomp/src/main/native/native_rom_bones_rules_combat.cpp -- Clean native C++ copy_or_swap_titles
void brc_copy_or_swap_titles(s32 a, s32 b, s32 action);
// func_8013CD50: exe/WWFNoMercyRecomp/src/main/native/native_rom_weapons_rules.cpp -- Clean native C++ erase_title
s32 wr_erase_title(s32 title);
// func_8013CDC0: exe/WWFNoMercyRecomp/src/main/native/native_rom_lookup_dispatch.cpp -- Clean native C++ data_page_action
s32 lkd_data_page_action(s32 action);
// func_8013D534: exe/WWFNoMercyRecomp/src/main/native/native_rom_clean_final_goto.cpp -- Clean native C++ make_picture_widget_own_size
void cfg_make_picture_widget_own_size(s32 pool, s32 index, s32 x, s32 y, u16 picture_file, u16 palette_file, s32 mirror);
// func_8013D5A0: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_combat_fx.cpp -- Clean native C++ refresh_data_page
s32 gcf_refresh_data_page(s32 flags);
// func_8013D630: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_ai_menus.cpp -- Clean native C++ try_a_at_ropes
s32 gam_try_a_at_ropes(P<void> step);
// func_8013D8BC: exe/WWFNoMercyRecomp/src/main/native/native_rom_ai_menus_audio.cpp -- Clean native C++ try_turn_apron_corner
s32 ama_try_turn_apron_corner(P<void> step);
// func_8013D8BC_ovl_c: exe/WWFNoMercyRecomp/src/main/native/native_rom_overlays_a.cpp -- Clean native C++ mask_bit_allowed
s32 ovl_mask_bit_allowed(s32 mask, s32 bit);
// func_8013D8F0: exe/WWFNoMercyRecomp/src/main/native/native_rom_ai_menus_audio.cpp -- Clean native C++ fill_screen_14_rows
s32 ama_fill_screen_14_rows(s32 count);
// func_8013D9FC: exe/WWFNoMercyRecomp/src/main/native/native_rom_physics.cpp -- Clean native C++ apron_walk_not_blocked
s32 phys_apron_walk_not_blocked(s32 wrestler);
// func_8013DA18: exe/WWFNoMercyRecomp/src/main/native/native_rom_gfx_text_audio.cpp -- Clean native C++ init_menu_screen_14
void gta_init_menu_screen_14(void);
// func_8013DA8C: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_combat_editor.cpp -- Clean native C++ try_c_up_at_ropes
s32 gce_try_c_up_at_ropes(P<void> step);
// func_8013DAB4: exe/WWFNoMercyRecomp/src/main/native/native_rom_audio_gfx_menus.cpp -- Clean native C++ screen_14_run
s32 agm_screen_14_run(void);
// func_8013DBD0: exe/WWFNoMercyRecomp/src/main/native/native_rom_cards_hud_sound.cpp -- Clean native C++ days_in_month
u32 chs_days_in_month(s32 year, s32 month);
// func_8013DC74: exe/WWFNoMercyRecomp/src/main/native/native_rom_audio_gfx_menus.cpp -- Clean native C++ field_value_pointer
s32 agm_field_value_pointer(s32 label);
// func_8013DCA4: exe/WWFNoMercyRecomp/src/main/native/native_rom_clean_final_goto.cpp -- Clean native C++ make_slanted_bar_widget
void cfg_make_slanted_bar_widget(s32 pool, s32 index, s32 x, s32 y, u8 narrow);
// func_8013DD9C: exe/WWFNoMercyRecomp/src/main/native/native_rom_short_helpers.cpp -- Clean native C++ field_kind
u32 sh_field_kind(s32 label);
// func_8013DDB8: exe/WWFNoMercyRecomp/src/main/native/native_rom_short_helpers.cpp -- Clean native C++ field_max_length
u32 sh_field_max_length(s32 label);
// func_8013DDD4: exe/WWFNoMercyRecomp/src/main/native/native_rom_short_helpers.cpp -- Clean native C++ field_extra
u32 sh_field_extra(s32 label);
// func_8013DDF0: exe/WWFNoMercyRecomp/src/main/native/native_rom_hud_flash_story.cpp -- Clean native C++ keyboard_key_place
void hfs_keyboard_key_place(P<void> row);
// func_8013DEE4: exe/WWFNoMercyRecomp/src/main/native/native_rom_hud_tiles_menus_ai.cpp -- Clean native C++ make_field_text
s32 htm_make_field_text(s32 label);
// func_8013E054: exe/WWFNoMercyRecomp/src/main/native/native_rom_menus_ai_fx_pfs.cpp -- Clean native C++ make_small_slanted_bar_widget
void maf_make_small_slanted_bar_widget(s32 pool, s32 index, s32 x, s32 y);
// func_8013E108: exe/WWFNoMercyRecomp/src/main/native/native_rom_story_scheduler_draw.cpp -- Clean native C++ try_c_down_run
s32 ssd_try_c_down_run(P<void> step);
// func_8013E280: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_ai_menus.cpp -- Clean native C++ try_climb_turnbuckle
s32 gam_try_climb_turnbuckle(P<void> step);
// func_8013E30C: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_wrestler_menus.cpp -- Clean native C++ make_marker_row_widget
void gwm_make_marker_row_widget(s32 pool, s32 index, s32 x, s32 y, s32 count, s32 parent, s32 after);
// func_8013E384: exe/WWFNoMercyRecomp/src/main/native/native_rom_menus_widgets.cpp -- Clean native C++ keyboard_key_label
s32 mn_keyboard_key_label(s32 fallback);
// func_8013E3CC: exe/WWFNoMercyRecomp/src/main/native/native_rom_engine_utils.cpp -- Clean native C++ place_key_cursor_on_char
void eng_place_key_cursor_on_char(void);
// func_8013E47C: exe/WWFNoMercyRecomp/src/main/native/native_rom_arena_widgets_anim.cpp -- Clean native C++ keyboard_char_at_cursor
s32 awa_keyboard_char_at_cursor(void);
// func_8013E4C4: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_loops_combat.cpp -- Clean native C++ try_b_strike
s32 glc_try_b_strike(P<void> step);
// func_8013E500: exe/WWFNoMercyRecomp/src/main/native/native_rom_short_helpers.cpp -- Clean native C++ release_field_text
void sh_release_field_text(s32 text);
// func_8013E51C: exe/WWFNoMercyRecomp/src/main/native/native_rom_ai_menus_audio.cpp -- Clean native C++ layout_keyboard_rows
void ama_layout_keyboard_rows(void);
// func_8013E6C0: exe/WWFNoMercyRecomp/src/main/native/native_rom_ai_menus_audio.cpp -- Clean native C++ start_apron_attack
void ama_start_apron_attack(P<void> step);
// func_8013E6C4: exe/WWFNoMercyRecomp/src/main/native/native_rom_search_loops_save.cpp -- Clean native C++ update_keyboard_value
void sls_update_keyboard_value(void);
// func_8013E798: exe/WWFNoMercyRecomp/src/main/native/native_rom_search_loops_save.cpp -- Clean native C++ try_a_button_action
s32 sls_try_a_button_action(P<void> step);
// func_8013E7D8: exe/WWFNoMercyRecomp/src/main/native/native_rom_clean_final_goto.cpp -- Clean native C++ make_quad_row_widget
void cfg_make_quad_row_widget(s32 pool, s32 index, s32 x, s32 y, s32 width, s32 height, s32 count);
// func_8013E86C: exe/WWFNoMercyRecomp/src/main/native/native_rom_menus_pages.cpp -- Clean native C++ wrap_calendar_cursor
void menu_wrap_calendar_cursor(s32 step);
// func_8013E870: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_loops_combat.cpp -- Clean native C++ start_ground_grapple
s32 glc_start_ground_grapple(P<void> attacker, P<void> man, s32 input);
// func_8013E924: exe/WWFNoMercyRecomp/src/main/native/native_rom_menus_pages.cpp -- Clean native C++ keyboard_cursor_from_value
void menu_keyboard_cursor_from_value(void);
// func_8013E9B4: exe/WWFNoMercyRecomp/src/main/native/native_rom_quads_combat_save.cpp -- Clean native C++ commit_measure_entry
void qcs_commit_measure_entry(void);
// func_8013E9C4: exe/WWFNoMercyRecomp/src/main/native/native_rom_gfx_editor_ai.cpp -- Clean native C++ try_r_button_action
s32 gea_try_r_button_action(P<void> step);
// func_8013EAD4: exe/WWFNoMercyRecomp/src/main/native/native_rom_pfs_menus_combat.cpp -- Clean native C++ keyboard_insert_char
void pmc_keyboard_insert_char(void);
// func_8013EB58: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_wrestler_menus.cpp -- Clean native C++ try_l_button_action
s32 gwm_try_l_button_action(P<void> step);
// func_8013EB98: exe/WWFNoMercyRecomp/src/main/native/native_rom_arena_widgets_anim.cpp -- Clean native C++ keyboard_backspace
void awa_keyboard_backspace(void);
// func_8013EC58: exe/WWFNoMercyRecomp/src/main/native/native_rom_cards_hud_sound.cpp -- Clean native C++ keyboard_delete_char
void chs_keyboard_delete_char(void);
// func_8013EC90: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_large_a.cpp -- Clean native C++ make_panel_widget
void gla_make_panel_widget(s32 pool, s32 index, s32 x, s32 y, s32 width, s32 height, s32 parent, s32 after, s32 style);
// func_8013ECF0: exe/WWFNoMercyRecomp/src/main/native/native_rom_core_helpers.cpp -- Clean native C++ keyboard_can_step_right
s32 core_keyboard_can_step_right(void);
// func_8013ED40: exe/WWFNoMercyRecomp/src/main/native/native_rom_engine_utils.cpp -- Clean native C++ load_field_into_keyboard
void eng_load_field_into_keyboard(s32 label);
// func_8013EDB0: exe/WWFNoMercyRecomp/src/main/native/native_rom_quads_combat_save.cpp -- Clean native C++ text_is_not_blank
s32 qcs_text_is_not_blank(P<u8> text);
// func_8013EE00: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_combat_editor.cpp -- Clean native C++ try_c_left_action
s32 gce_try_c_left_action(P<void> step);
// func_8013EE04: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_combat_fx.cpp -- Clean native C++ field_entry_done
s32 gcf_field_entry_done(s32 action);
// func_8013F064: exe/WWFNoMercyRecomp/src/main/native/native_rom_pfs_menus_combat.cpp -- Clean native C++ field_entry_cancelled
s32 pmc_field_entry_cancelled(void);
// func_8013F0F0: exe/WWFNoMercyRecomp/src/main/native/native_rom_controllers.cpp -- Clean native C++ keyboard_cursor_to_buttons
void ctrl_keyboard_cursor_to_buttons(s32 down);
// func_8013F18C: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_wrestler_menus.cpp -- Clean native C++ keyboard_button_column_input
s32 gwm_keyboard_button_column_input(s32 result);
// func_8013F2B4: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_wrestler_menus.cpp -- Clean native C++ try_tag_partner_save
s32 gwm_try_tag_partner_save(P<void> step);
// func_8013F450: exe/WWFNoMercyRecomp/src/main/native/native_rom_bones_rules_combat.cpp -- Clean native C++ rules_page_run
s32 brc_rules_page_run(void);
// func_8013F538: exe/WWFNoMercyRecomp/src/main/native/native_rom_arena_widgets_anim.cpp -- Clean native C++ try_taunt
s32 awa_try_taunt(P<void> step);
// func_8013F53C: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_wrestler_menus.cpp -- Clean native C++ make_outline_widget
void gwm_make_outline_widget(s32 pool, s32 index, s32 x, s32 y, s32 width, s32 height, s32 arg6, u32 colour, s32 parent, s32 after);
// func_8013F584: exe/WWFNoMercyRecomp/src/main/native/native_rom_hud_tiles_menus_ai.cpp -- Clean native C++ options_page_run
s32 htm_options_page_run(void);
// func_8013F5D4: exe/WWFNoMercyRecomp/src/main/native/native_rom_wrestler_helpers.cpp -- Clean native C++ try_c_up_tag
s32 wh_try_c_up_tag(P<void> step);
// func_8013F60C: exe/WWFNoMercyRecomp/src/main/native/native_rom_story_scheduler_draw.cpp -- Clean native C++ try_mount_ladder
s32 ssd_try_mount_ladder(P<void> step);
// func_8013F7F0: exe/WWFNoMercyRecomp/src/main/native/native_rom_wrestler_helpers.cpp -- Clean native C++ drop_special_with_z
void wh_drop_special_with_z(P<void> wrestler, s32 pressed);
// func_8013F8C4: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_large_a.cpp -- Clean native C++ keyboard_page_run
s32 gla_keyboard_page_run(void);
// func_8013F8E4: exe/WWFNoMercyRecomp/src/main/native/native_rom_physics.cpp -- Clean native C++ snap_to_apron_side
void phys_snap_to_apron_side(P<void> wrestler);
// func_8013F9DC: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_combat_fx.cpp -- Clean native C++ wrestler_state_78_recovering
void gcf_wrestler_state_78_recovering(P<void> step);
// func_8013FAC8: exe/WWFNoMercyRecomp/src/main/native/native_rom_clean_final_goto.cpp -- Clean native C++ make_file_picture_widget
void cfg_make_file_picture_widget(s32 pool, s32 index, s32 file);
// func_8013FBB8: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_wrestler_menus.cpp -- Clean native C++ wrestler_state_79_knocked_down
void gwm_wrestler_state_79_knocked_down(P<void> step, s32 arg2, s32 arg3);
// func_8013FE48: exe/WWFNoMercyRecomp/src/main/native/native_rom_tournament_fx_save.cpp -- Clean native C++ end_knockdown_by_input
void tfs_end_knockdown_by_input(P<void> step);
// func_80140000: exe/WWFNoMercyRecomp/src/main/native/native_rom_pfs_menus_combat.cpp -- Clean native C++ sync_match_object_model
void pmc_sync_match_object_model(s32 object);
// func_8014000C: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_loops_combat.cpp -- Clean native C++ init_results_page
s32 glc_init_results_page(void);
// func_801400C4: exe/WWFNoMercyRecomp/src/main/native/native_rom_weapons_rules.cpp -- Clean native C++ reset_match_object
void wr_reset_match_object(s32 index);
// func_80140104: exe/WWFNoMercyRecomp/src/main/native/native_rom_hud_flash_story.cpp -- Clean native C++ init_results_table_page
s32 hfs_init_results_table_page(s32 rematch);
// func_8014012C: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_combat_editor.cpp -- Clean native C++ set_up_match_objects
void gce_set_up_match_objects(s32 sync);
// func_801401BC: exe/WWFNoMercyRecomp/src/main/native/native_rom_menus_ai_fx_pfs.cpp -- Clean native C++ reveal_results_table_cell
void maf_reveal_results_table_cell(u32 n);
// func_801404D8: exe/WWFNoMercyRecomp/src/main/native/native_rom_wrestler_anim.cpp -- Clean native C++ results_table_page_run
s32 wrs_results_table_page_run(void);
// func_801404F4: exe/WWFNoMercyRecomp/src/main/native/native_rom_gfx_editor_ai.cpp -- Clean native C++ init_widget_root
void gea_init_widget_root(void);
// func_8014056C: exe/WWFNoMercyRecomp/src/main/native/native_rom_menus_widgets.cpp -- Clean native C++ cursor_pick
s32 mn_cursor_pick(void);
// func_80140590: exe/WWFNoMercyRecomp/src/main/native/native_rom_menus_pages.cpp -- Clean native C++ cursor_pick_not_edit_buffer
s32 menu_cursor_pick_not_edit_buffer(void);
// func_80140730: exe/WWFNoMercyRecomp/src/main/native/native_rom_cards_hud_sound.cpp -- Clean native C++ load_widget_file_picture
s32 chs_load_widget_file_picture(P<void> handle, s32 file, s32 slot);
// func_801407C0: exe/WWFNoMercyRecomp/src/main/native/native_rom_short_helpers.cpp -- Clean native C++ empty_801407C0
void sh_empty_801407C0(void);
// func_801407C8: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_loops_combat.cpp -- Clean native C++ get_widget_picture
void glc_get_widget_picture(s32 picture_file, s32 palette_file, P<void> handle, s32 flags);
// func_80140918: exe/WWFNoMercyRecomp/src/main/native/native_rom_search_loops_save.cpp -- Clean native C++ release_widget_picture
void sls_release_widget_picture(P<void> handle);
// func_80140950: exe/WWFNoMercyRecomp/src/main/native/native_rom_cards_hud_sound.cpp -- Clean native C++ show_edit_costume
void chs_show_edit_costume(s32 step);
// func_801409B8: exe/WWFNoMercyRecomp/src/main/native/native_rom_tournament_fx_save.cpp -- Clean native C++ find_free_match_object
s32 tfs_find_free_match_object(void);
// func_801409D4: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_wrestler_menus.cpp -- Clean native C++ menu_widget_command
s32 gwm_menu_widget_command(s32 pool, s32 index, s32 command, s32 a, s32 b, s32 scope);
// func_801409E0: exe/WWFNoMercyRecomp/src/main/native/native_rom_menus_pages.cpp -- Clean native C++ set_model_costume_looks
void menu_set_model_costume_looks(s32 model, s32 id, s32 costume);
// func_80140A84: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_combat_editor.cpp -- Clean native C++ move_match_objects
void gce_move_match_objects(void);
// func_80140A90: exe/WWFNoMercyRecomp/src/main/native/native_rom_gfx_editor_ai.cpp -- Clean native C++ open_superstar_editor
s32 gea_open_superstar_editor(s32 pick);
// func_80140D08: exe/WWFNoMercyRecomp/src/main/native/native_rom_arena_widgets_anim.cpp -- Clean native C++ free_superstar_editor
void awa_free_superstar_editor(void);
// func_80140D48: exe/WWFNoMercyRecomp/src/main/native/native_rom_combat_ai_audio.cpp -- Clean native C++ step_menu_widget
void caa_step_menu_widget(P<void> widget);
// func_80140D98: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_combat_fx.cpp -- Clean native C++ superstar_editor_menu_action
s32 gcf_superstar_editor_menu_action(s32 action);
// func_80140ED8: exe/WWFNoMercyRecomp/src/main/native/native_rom_audio_gfx_menus.cpp -- Clean native C++ step_menu_widgets
void agm_step_menu_widgets(void);
// func_80140FB4: exe/WWFNoMercyRecomp/src/main/native/native_rom_menus_pages.cpp -- Clean native C++ widget_tree_command
s32 menu_widget_tree_command(s32 widget, s32 command, s32 a, s32 b);
// func_80141034: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_large_b.cpp -- Clean native C++ do_widget_command
s32 glb_do_widget_command(s32 widget, s32 command, s32 a, s32 b);
// func_8014110C: exe/WWFNoMercyRecomp/src/main/native/native_rom_combat_ai_audio.cpp -- Clean native C++ edited_superstar_changed
s32 caa_edited_superstar_changed(void);
// func_80141284: exe/WWFNoMercyRecomp/src/main/native/native_rom_menus_pages.cpp -- Clean native C++ set_list_row_position
void menu_set_list_row_position(P<void> row, s32 visible, s32 index);
// func_801412DC: exe/WWFNoMercyRecomp/src/main/native/native_rom_menus_pages.cpp -- Clean native C++ list_top_for_cursor
s32 menu_list_top_for_cursor(P<void> row);
// func_8014130C: exe/WWFNoMercyRecomp/src/main/native/native_rom_menus_ai_fx_pfs.cpp -- Clean native C++ open_profile_page
s32 maf_open_profile_page(void);
// func_80141520: exe/WWFNoMercyRecomp/src/main/native/native_rom_bones_rules_combat.cpp -- Clean native C++ start_profile_preview
s32 brc_start_profile_preview(s32 which);
// func_801415C0: exe/WWFNoMercyRecomp/src/main/native/native_rom_menus_pages.cpp -- Clean native C++ stop_profile_preview
void menu_stop_profile_preview(void);
// func_80141608: exe/WWFNoMercyRecomp/src/main/native/native_rom_tournament_fx_save.cpp -- Clean native C++ step_choice_list
void tfs_step_choice_list(s32 buttons, u32 value, s32 current);
// func_801416A0: exe/WWFNoMercyRecomp/src/main/native/native_rom_gfx_text_audio.cpp -- Clean native C++ store_profile_page
void gta_store_profile_page(void);
// func_8014175C: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_ai_menus.cpp -- Clean native C++ profile_page_run
s32 gam_profile_page_run(s32 buttons);
// func_80141880: exe/WWFNoMercyRecomp/src/main/native/native_rom_clean_final_goto.cpp -- Clean native C++ release_held_object
void cfg_release_held_object(P<void> wrestler, s32 how);
// func_8014194C: exe/WWFNoMercyRecomp/src/main/native/native_rom_search_loops_save.cpp -- Clean native C++ open_field_editor
s32 sls_open_field_editor(s32 label);
// func_80141A78: exe/WWFNoMercyRecomp/src/main/native/native_rom_menus_widgets.cpp -- Clean native C++ looks_part_entry
s32 mn_looks_part_entry(s32 part, s32 looks);
// func_80141AA0: exe/WWFNoMercyRecomp/src/main/native/native_rom_menus_widgets.cpp -- Clean native C++ edited_part_choice
s32 mn_edited_part_choice(s32 part);
// func_80141AC8: exe/WWFNoMercyRecomp/src/main/native/native_rom_menus_widgets.cpp -- Clean native C++ set_edited_part_choice
void mn_set_edited_part_choice(s32 part, s32 choice);
// func_80141AFC: exe/WWFNoMercyRecomp/src/main/native/native_rom_hud_ui.cpp -- Clean native C++ colour_table_index
s32 ui_colour_table_index(s32 value);
// func_80141B30: exe/WWFNoMercyRecomp/src/main/native/native_rom_menus_widgets.cpp -- Clean native C++ edited_part_13_byte_2
s32 mn_edited_part_13_byte_2(void);
// func_80141B58: exe/WWFNoMercyRecomp/src/main/native/native_rom_search_loops_save.cpp -- Clean native C++ edited_part_colours
s32 sls_edited_part_colours(s32 part, P<void> out);
// func_80141C38: exe/WWFNoMercyRecomp/src/main/native/native_rom_search_loops_save.cpp -- Clean native C++ set_edited_part_colours
void sls_set_edited_part_colours(s32 part, s32 a, s32 b);
// func_80141D0C: exe/WWFNoMercyRecomp/src/main/native/native_rom_misc_helpers.cpp -- Clean native C++ set_model_part_choice
void misc_set_model_part_choice(s32 part, s32 choice);
// func_80141D34: exe/WWFNoMercyRecomp/src/main/native/native_rom_pfs_menus_combat.cpp -- Clean native C++ menu_widget_pointer
s32 pmc_menu_widget_pointer(s32 pool, s32 index);
// func_80141D50: exe/WWFNoMercyRecomp/src/main/native/native_rom_search_loops_save.cpp -- Clean native C++ set_model_part_colours
void sls_set_model_part_colours(s32 part, s32 mask, P<u8> colours);
// func_80141D70: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_wrestler_menus.cpp -- Clean native C++ knock_match_object
void gwm_knock_match_object(s32 object, u32 strength, P<void> direction, s32 arg3);
// func_80141E30: exe/WWFNoMercyRecomp/src/main/native/native_rom_menus_pages.cpp -- Clean native C++ add_widget_child
void menu_add_widget_child(P<s32> parent, s32 child);
// func_80141E64: exe/WWFNoMercyRecomp/src/main/native/native_rom_menus_pages.cpp -- Clean native C++ append_widget_sibling
s32 menu_append_widget_sibling(s32 first, s32 widget);
// func_80141E98: exe/WWFNoMercyRecomp/src/main/native/native_rom_cards_hud_sound.cpp -- Clean native C++ make_widget_matrix
void chs_make_widget_matrix(s32 out, f32 x, f32 y, f32 angle, f32 scale_x, f32 scale_y);
// func_80141EA4: exe/WWFNoMercyRecomp/src/main/native/native_rom_menus_widgets.cpp -- Clean native C++ set_cursor_part_choice
void mn_set_cursor_part_choice(s32 choice);
// func_80141ECC: exe/WWFNoMercyRecomp/src/main/native/native_rom_hud_ui.cpp -- Clean native C++ copy_edited_part_colours_to_model
void ui_copy_edited_part_colours_to_model(s32 part);
// func_80141F04: exe/WWFNoMercyRecomp/src/main/native/native_rom_menus_widgets.cpp -- Clean native C++ copy_edited_part_choice_to_model
void mn_copy_edited_part_choice_to_model(s32 part);
// func_80141F34: exe/WWFNoMercyRecomp/src/main/native/native_rom_hud_flash_story.cpp -- Clean native C++ clamp_part_choices
s32 hfs_clamp_part_choices(void);
// func_80141FFC: exe/WWFNoMercyRecomp/src/main/native/native_rom_quads_combat_save.cpp -- Clean native C++ apply_part_choices_to_model
void qcs_apply_part_choices_to_model(void);
// func_80142098: exe/WWFNoMercyRecomp/src/main/native/native_rom_gfx_text_audio.cpp -- Clean native C++ grey_palette
void gta_grey_palette(P<void> picture);
// func_801420F0: exe/WWFNoMercyRecomp/src/main/native/native_rom_story_scheduler_draw.cpp -- Clean native C++ load_parts_from_looks
void ssd_load_parts_from_looks(void);
// func_8014216C: exe/WWFNoMercyRecomp/src/main/native/native_rom_gfx_text_audio.cpp -- Clean native C++ step_widget_spin
void gta_step_widget_spin(P<void> widget);
// func_80142190: exe/WWFNoMercyRecomp/src/main/native/native_rom_hud_tiles_menus_ai.cpp -- Clean native C++ move_ladder
void htm_move_ladder(s32 object);
// func_801421D8: exe/WWFNoMercyRecomp/src/main/native/native_rom_search_loops_save.cpp -- Clean native C++ step_widget_glide
void sls_step_widget_glide(P<void> widget);
// func_8014227C: exe/WWFNoMercyRecomp/src/main/native/native_rom_gfx_editor_ai.cpp -- Clean native C++ init_parts_page
void gea_init_parts_page(void);
// func_801422D8: exe/WWFNoMercyRecomp/src/main/native/native_rom_hud_flash_story.cpp -- Clean native C++ step_widget_fade
void hfs_step_widget_fade(P<void> widget);
// func_80142404: exe/WWFNoMercyRecomp/src/main/native/native_rom_hud_flash_story.cpp -- Clean native C++ set_part_on_shown_rows
void hfs_set_part_on_shown_rows(s32 part, s32 value);
// func_8014241C: exe/WWFNoMercyRecomp/src/main/native/native_rom_cards_hud_sound.cpp -- Clean native C++ step_widget_pulse
void chs_step_widget_pulse(P<void> widget);
// func_801424D4: exe/WWFNoMercyRecomp/src/main/native/native_rom_search_loops_save.cpp -- Clean native C++ step_widget_scale
void sls_step_widget_scale(P<void> widget);
// func_801424FC: exe/WWFNoMercyRecomp/src/main/native/native_rom_arena_widgets_anim.cpp -- Clean native C++ part_saved_choice
u32 awa_part_saved_choice(u32 kind);
// func_801425B0: exe/WWFNoMercyRecomp/src/main/native/native_rom_short_helpers.cpp -- Clean native C++ always_zero_801425B0
s32 sh_always_zero_801425B0(void);
// func_801425B8: exe/WWFNoMercyRecomp/src/main/native/native_rom_hud_flash_story.cpp -- Clean native C++ update_part_row
void hfs_update_part_row(P<void> row);
// func_801425D4: exe/WWFNoMercyRecomp/src/main/native/native_rom_ai_menus_audio.cpp -- Clean native C++ step_widget_dissolve
void ama_step_widget_dissolve(P<void> widget);
// func_80142620: exe/WWFNoMercyRecomp/src/main/native/native_rom_arena_widgets_anim.cpp -- Clean native C++ free_spent_effects_and_sync_objects
void awa_free_spent_effects_and_sync_objects(void);
// func_801426CC: exe/WWFNoMercyRecomp/src/main/native/native_rom_weapons_rules.cpp -- Clean native C++ take_held_object
void wr_take_held_object(P<void> taker, P<void> holder);
// func_801426D8: exe/WWFNoMercyRecomp/src/main/native/native_rom_hud_ui.cpp -- Clean native C++ apply_part_row_colours
void ui_apply_part_row_colours(P<void> row);
// func_80142700: exe/WWFNoMercyRecomp/src/main/native/native_rom_arena_widgets_anim.cpp -- Clean native C++ unpack_part_row_colours
void awa_unpack_part_row_colours(P<void> row);
// func_80142730: exe/WWFNoMercyRecomp/src/main/native/native_rom_combat_ai_audio.cpp -- Clean native C++ object_span_from_wrestler
f32 caa_object_span_from_wrestler(s32 wrestler, s32 object, P<void> out);
// func_80142770: exe/WWFNoMercyRecomp/src/main/native/native_rom_arena_widgets_anim.cpp -- Clean native C++ step_widget_orbit
void awa_step_widget_orbit(P<void> widget);
// func_80142780: exe/WWFNoMercyRecomp/src/main/native/native_rom_menus_ai_fx_pfs.cpp -- Clean native C++ parts_page_action
void maf_parts_page_action(s32 action);
// func_80142834: exe/WWFNoMercyRecomp/src/main/native/native_rom_bones_rules_combat.cpp -- Clean native C++ step_widget_glow
void brc_step_widget_glow(P<void> widget);
// func_8014291C: exe/WWFNoMercyRecomp/src/main/native/native_rom_ai_menus_audio.cpp -- Clean native C++ spawn_move_effect_object
s32 ama_spawn_move_effect_object(P<void> attacker, P<void> man, s32 skip);
// func_8014292C: exe/WWFNoMercyRecomp/src/main/native/native_rom_pfs_menus_combat.cpp -- Clean native C++ step_widget_green_flash
void pmc_step_widget_green_flash(P<void> widget);
// func_80142A10: exe/WWFNoMercyRecomp/src/main/native/native_rom_pfs_menus_combat.cpp -- Clean native C++ step_widget_blue_flash
void pmc_step_widget_blue_flash(P<void> widget);
// func_80142AE4: exe/WWFNoMercyRecomp/src/main/native/native_rom_wrestler_helpers.cpp -- Clean native C++ mark_man_after_move_effect
void wh_mark_man_after_move_effect(P<void> attacker, P<void> man);
// func_80142B08: exe/WWFNoMercyRecomp/src/main/native/native_rom_pfs_menus_combat.cpp -- Clean native C++ step_widget_flicker
void pmc_step_widget_flicker(P<void> widget);
// func_80142B48: exe/WWFNoMercyRecomp/src/main/native/native_rom_menus_pages.cpp -- Clean native C++ refresh_part_preview
s32 menu_refresh_part_preview(void);
// func_80142BA0: exe/WWFNoMercyRecomp/src/main/native/native_rom_audio_gfx_menus.cpp -- Clean native C++ scroll_list_row_input
s32 agm_scroll_list_row_input(P<void> row, s32 count);
// func_80142BE8: exe/WWFNoMercyRecomp/src/main/native/native_rom_gfx_text_audio.cpp -- Clean native C++ step_widget_palette_cycle
void gta_step_widget_palette_cycle(P<void> widget);
// func_80142C60: exe/WWFNoMercyRecomp/src/main/native/native_rom_combat_ai_audio.cpp -- Clean native C++ init_menu_fonts
void caa_init_menu_fonts(void);
// func_80142CAC: exe/WWFNoMercyRecomp/src/main/native/native_rom_hud_tiles_menus_ai.cpp -- Clean native C++ parts_page_run
s32 htm_parts_page_run(void);
// func_80142E24: exe/WWFNoMercyRecomp/src/main/native/native_rom_pfs_menus_combat.cpp -- Clean native C++ held_weapon_kind
s32 pmc_held_weapon_kind(P<void> wrestler);
// func_80142E80: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_ai_menus.cpp -- Clean native C++ try_object_wall_action
s32 gam_try_object_wall_action(P<void> step);
// func_80142F24: exe/WWFNoMercyRecomp/src/main/native/native_rom_story_scheduler_draw.cpp -- Clean native C++ free_menu_fonts
void ssd_free_menu_fonts(void);
// func_80143060: exe/WWFNoMercyRecomp/src/main/native/native_rom_ai_menus_audio.cpp -- Clean native C++ try_c_left_at_object_wall
s32 ama_try_c_left_at_object_wall(P<void> step);
// func_80143070: exe/WWFNoMercyRecomp/src/main/native/native_rom_clean_final_goto.cpp -- Clean native C++ build_small_font_text
s32 cfg_build_small_font_text(P<void> text_object, s32 size, s32 height, s32 text, s32 proportional);
// func_801430DC: exe/WWFNoMercyRecomp/src/main/native/native_rom_combat_ai_audio.cpp -- Clean native C++ open_parts_page
void caa_open_parts_page(s32 action);
// func_8014310C: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_wrestler_menus.cpp -- Clean native C++ wrestler_state_138_weapon_pull
void gwm_wrestler_state_138_weapon_pull(s32 step);
// func_80143378: exe/WWFNoMercyRecomp/src/main/native/native_rom_arena_widgets_anim.cpp -- Clean native C++ wrestler_state_139_drop_weapon
void awa_wrestler_state_139_drop_weapon(P<void> step);
// func_80143390: exe/WWFNoMercyRecomp/src/main/native/native_rom_lookup_dispatch.cpp -- Clean native C++ init_moves_page
void lkd_init_moves_page(void);
// func_801433E8: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_combat_editor.cpp -- Clean native C++ wrestler_state_140_weapon_pull_b
void gce_wrestler_state_140_weapon_pull_b(P<void> step);
// func_80143628: exe/WWFNoMercyRecomp/src/main/native/native_rom_clean_final_goto.cpp -- Clean native C++ build_big_font_text
s32 cfg_build_big_font_text(P<void> text_object, s32 size, s32 height, s32 text, s32 proportional);
// func_8014365C: exe/WWFNoMercyRecomp/src/main/native/native_rom_menus_pages.cpp -- Clean native C++ store_edited_moves
void menu_store_edited_moves(void);
// func_80143698: exe/WWFNoMercyRecomp/src/main/native/native_rom_clean_final_goto.cpp -- Clean native C++ moves_page_action
s32 cfg_moves_page_action(s32 action);
// func_80143750: exe/WWFNoMercyRecomp/src/main/native/native_rom_story_scheduler_draw.cpp -- Clean native C++ wrestler_state_141_set_up_ladder
void ssd_wrestler_state_141_set_up_ladder(P<void> step);
// func_80143840: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_loops_combat.cpp -- Clean native C++ wrestler_state_142_put_held_object_down
void glc_wrestler_state_142_put_held_object_down(P<void> step);
// func_8014391C: exe/WWFNoMercyRecomp/src/main/native/native_rom_audio_gfx_menus.cpp -- Clean native C++ wrestler_state_143_throw_weapon
void agm_wrestler_state_143_throw_weapon(P<void> step);
// func_801439C0: exe/WWFNoMercyRecomp/src/main/native/native_rom_tournament_fx_save.cpp -- Clean native C++ wrestler_state_144_catch_thrown_weapon
void tfs_wrestler_state_144_catch_thrown_weapon(P<void> step);
// func_80143A34: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_ai_menus.cpp -- Clean native C++ wrestler_state_145_pick_up_object
void gam_wrestler_state_145_pick_up_object(P<void> step);
// func_80143B94: exe/WWFNoMercyRecomp/src/main/native/native_rom_clean_final_goto.cpp -- Clean native C++ build_object_wall_quads
void cfg_build_object_wall_quads(s32 object, s32 out);
// func_80143C00: exe/WWFNoMercyRecomp/src/main/native/native_rom_combat_ai_audio.cpp -- Clean native C++ add_symbol_quad
void caa_add_symbol_quad(P<P<void>> cursor, s32 kind, s32 index, f32 shift, u8 variant);
// func_80143EA0: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_ai_menus.cpp -- Clean native C++ moves_page_run
s32 gam_moves_page_run(void);
// func_80144098: exe/WWFNoMercyRecomp/src/main/native/native_rom_story_scheduler_draw.cpp -- Clean native C++ find_object_to_pick_up
s32 ssd_find_object_to_pick_up(P<void> point, f32 range);
// func_8014419C: exe/WWFNoMercyRecomp/src/main/native/native_rom_story_scheduler_draw.cpp -- Clean native C++ open_move_list
void ssd_open_move_list(s32 open);
// func_80144260: exe/WWFNoMercyRecomp/src/main/native/native_rom_tournament_fx_save.cpp -- Clean native C++ play_object_bump_sound
void tfs_play_object_bump_sound(P<void> wrestler);
// func_801442F8: exe/WWFNoMercyRecomp/src/main/native/native_rom_hud_tiles_menus_ai.cpp -- Clean native C++ check_landing_on_objects
void htm_check_landing_on_objects(void);
// func_80144318: exe/WWFNoMercyRecomp/src/main/native/native_rom_wrestler_anim.cpp -- Clean native C++ parameter_points_left
s32 wrs_parameter_points_left(void);
// func_8014434C: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_combat_fx.cpp -- Clean native C++ parameters_page_run
s32 gcf_parameters_page_run(void);
// func_8014457C: exe/WWFNoMercyRecomp/src/main/native/native_rom_search_loops_save.cpp -- Clean native C++ find_small_font_glyph
P<void> sls_find_small_font_glyph(P<void> out, s32 character);
// func_801445CC: exe/WWFNoMercyRecomp/src/main/native/native_rom_hud_tiles_menus_ai.cpp -- Clean native C++ parameters_page_action
void htm_parameters_page_action(s32 action);
// func_801445F8: exe/WWFNoMercyRecomp/src/main/native/native_rom_weapons_rules.cpp -- Clean native C++ play_object_sound
s32 wr_play_object_sound(u32 slot, s32 object, s32 which);
// func_8014461C: exe/WWFNoMercyRecomp/src/main/native/native_rom_search_loops_save.cpp -- Clean native C++ find_big_font_glyph
P<void> sls_find_big_font_glyph(P<void> out, s32 character);
// func_801446C4: exe/WWFNoMercyRecomp/src/main/native/native_rom_hud_flash_story.cpp -- Clean native C++ add_small_glyph_quad
void hfs_add_small_glyph_quad(s32 row, s32 column, P<s16> out, s32 x, s32 y, s32 width, s32 height, s32 colour);
// func_801447D8: exe/WWFNoMercyRecomp/src/main/native/native_rom_hud_flash_story.cpp -- Clean native C++ add_big_glyph_quad
void hfs_add_big_glyph_quad(s32 row, s32 column, P<s16> out, s32 x, s32 y, s32 width, s32 height, s32 colour);
// func_80144904: exe/WWFNoMercyRecomp/src/main/native/native_rom_misc_helpers.cpp -- Clean native C++ get_4bit_pixel
u32 misc_get_4bit_pixel(s32 pixels, s32 x, s32 y);
// func_80144938: exe/WWFNoMercyRecomp/src/main/native/native_rom_core_helpers.cpp -- Clean native C++ set_4bit_pixel
void core_set_4bit_pixel(s32 pixels, s32 x, s32 y, s32 value);
// func_80144994: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_ai_menus.cpp -- Clean native C++ outline_font_picture
void gam_outline_font_picture(P<void> picture, s32 width, s32 height);
// func_80144A38: exe/WWFNoMercyRecomp/src/main/native/native_rom_ai_menus_audio.cpp -- Clean native C++ pick_superstar_from_choice_list
s32 ama_pick_superstar_from_choice_list(s32 n);
// func_80144BA4: exe/WWFNoMercyRecomp/src/main/native/native_rom_ai_menus_audio.cpp -- Clean native C++ measure_small_font_glyphs
void ama_measure_small_font_glyphs(s32 pixels, s32 row);
// func_80144BB8: exe/WWFNoMercyRecomp/src/main/native/native_rom_gfx_editor_ai.cpp -- Clean native C++ move_choice_page_action
s32 gea_move_choice_page_action(void);
// func_80144CC4: exe/WWFNoMercyRecomp/src/main/native/native_rom_gfx_editor_ai.cpp -- Clean native C++ measure_big_font_glyphs
void gea_measure_big_font_glyphs(P<s32> picture);
// func_80144E40: exe/WWFNoMercyRecomp/src/main/native/native_rom_audio_gfx_menus.cpp -- Clean native C++ even_small_font_digits
void agm_even_small_font_digits(void);
// func_80144E74: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_loops_combat.cpp -- Clean native C++ menu_move_choice_page_run
s32 glc_menu_move_choice_page_run(void);
// func_80144F14: exe/WWFNoMercyRecomp/src/main/native/native_rom_gfx_editor_ai.cpp -- Clean native C++ even_big_font_digits
void gea_even_big_font_digits(void);
// func_80144FE0: exe/WWFNoMercyRecomp/src/main/native/native_rom_menus_widgets.cpp -- Clean native C++ go_to_screen_40
s32 mn_go_to_screen_40(s32 value);
// func_80144FE0_ovl_d: exe/WWFNoMercyRecomp/src/main/native/native_rom_overlays_b.cpp -- Clean native C++ empty_80144FE0
void ovl_empty_80144FE0(void);
// func_80144FE8: exe/WWFNoMercyRecomp/src/main/native/native_rom_cards_hud_sound.cpp -- Clean native C++ count_visible_characters
s32 chs_count_visible_characters(s32 text);
// func_80144FF0: exe/WWFNoMercyRecomp/src/main/native/native_rom_menus_pages.cpp -- Clean native C++ hide_frame_overlay_rows
void menu_hide_frame_overlay_rows(void);
// func_80145030: exe/WWFNoMercyRecomp/src/main/native/native_rom_arena_widgets_anim.cpp -- Clean native C++ copy_row_into_overlay_row
void awa_copy_row_into_overlay_row(P<void> dst, P<void> src);
// func_80145050: exe/WWFNoMercyRecomp/src/main/native/native_rom_short_helpers.cpp -- Clean native C++ empty_80145050
void sh_empty_80145050(void);
// func_80145058: exe/WWFNoMercyRecomp/src/main/native/native_rom_short_helpers.cpp -- Clean native C++ empty_80145058
void sh_empty_80145058(void);
// func_80145060: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_large_a.cpp -- Clean native C++ set_up_scroll_list
void gla_set_up_scroll_list(P<s32> spec);
// func_801450E4: exe/WWFNoMercyRecomp/src/main/native/native_rom_menus_ai_fx_pfs.cpp -- Clean native C++ start_match_transition
void maf_start_match_transition(P<void> row, s32 a, s32 b);
// func_801453D4: exe/WWFNoMercyRecomp/src/main/native/native_rom_bones_rules_combat.cpp -- Clean native C++ slide_frame_overlay_rows
void brc_slide_frame_overlay_rows(void);
// func_801454E0: exe/WWFNoMercyRecomp/src/main/native/native_rom_core_helpers.cpp -- Clean native C++ swap_words
void core_swap_words(s32 words, s32 i, s32 j);
// func_80145504: exe/WWFNoMercyRecomp/src/main/native/native_rom_audio_gfx_menus.cpp -- Clean native C++ sort_entrants_by_points
void agm_sort_entrants_by_points(P<s32> order, P<s32> points, s32 n);
// func_80145620: exe/WWFNoMercyRecomp/src/main/native/native_rom_story_scheduler_draw.cpp -- Clean native C++ tally_league_points
void ssd_tally_league_points(void);
// func_801456FC: exe/WWFNoMercyRecomp/src/main/native/native_rom_search_loops_save.cpp -- Clean native C++ count_head_to_head_wins
void sls_count_head_to_head_wins(s32 results, P<s32> group);
// func_80145754: exe/WWFNoMercyRecomp/src/main/native/native_rom_pfs_menus_combat.cpp -- Clean native C++ close_scroll_list_widgets
void pmc_close_scroll_list_widgets(void);
// func_801457E8: exe/WWFNoMercyRecomp/src/main/native/native_rom_tournament_fx_save.cpp -- Clean native C++ count_head_to_head_losses
void tfs_count_head_to_head_losses(s32 results, P<s32> group);
// func_80145880: exe/WWFNoMercyRecomp/src/main/native/native_rom_menus_widgets.cpp -- Clean native C++ count_down_list_delay
void mn_count_down_list_delay(void);
// func_801458A0: exe/WWFNoMercyRecomp/src/main/native/native_rom_search_loops_save.cpp -- Clean native C++ scroll_list_input
s32 sls_scroll_list_input(u32 action);
// func_801458B4: exe/WWFNoMercyRecomp/src/main/native/native_rom_tournament_fx_save.cpp -- Clean native C++ head_to_head_result
s32 tfs_head_to_head_result(s32 results, s32 a, s32 b, s32 flag);
// func_8014590C: exe/WWFNoMercyRecomp/src/main/native/native_rom_core_helpers.cpp -- Clean native C++ swap_16_bytes
void core_swap_16_bytes(s32 a, s32 b);
// func_80145964: exe/WWFNoMercyRecomp/src/main/native/native_rom_tournament_fx_save.cpp -- Clean native C++ sort_standings_descending
void tfs_sort_standings_descending(s32 field, s32 records);
// func_80145994: exe/WWFNoMercyRecomp/src/main/native/native_rom_clean_final_goto.cpp -- Clean native C++ scroll_list_cursor_down
s32 cfg_scroll_list_cursor_down(void);
// func_80145A48: exe/WWFNoMercyRecomp/src/main/native/native_rom_tournament_fx_save.cpp -- Clean native C++ sort_standings_ascending
void tfs_sort_standings_ascending(s32 field, s32 records);
// func_80145B2C: exe/WWFNoMercyRecomp/src/main/native/native_rom_hud_tiles_menus_ai.cpp -- Clean native C++ break_league_ties
s32 htm_break_league_ties(s32 results, s32 count);
// func_80145D98: exe/WWFNoMercyRecomp/src/main/native/native_rom_tournament_fx_save.cpp -- Clean native C++ league_has_unplayed_match
s32 tfs_league_has_unplayed_match(void);
// func_80145DA8: exe/WWFNoMercyRecomp/src/main/native/native_rom_clean_final_goto.cpp -- Clean native C++ scroll_list_cursor_up
s32 cfg_scroll_list_cursor_up(void);
// func_80145E38: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_ai_menus.cpp -- Clean native C++ league_standings
s32 gam_league_standings(void);
// func_80145F80: exe/WWFNoMercyRecomp/src/main/native/native_rom_engine_utils.cpp -- Clean native C++ count_entrant_bits
s32 eng_count_entrant_bits(s32 mask);
// func_80145FC4: exe/WWFNoMercyRecomp/src/main/native/native_rom_bones_rules_combat.cpp -- Clean native C++ rank_entrants_by_points
void brc_rank_entrants_by_points(P<void> places);
// func_80146060: exe/WWFNoMercyRecomp/src/main/native/native_rom_story_scheduler_draw.cpp -- Clean native C++ league_leaders_after_result
s32 ssd_league_leaders_after_result(s32 a, s32 b);
// func_80146154: exe/WWFNoMercyRecomp/src/main/native/native_rom_hud_tiles_menus_ai.cpp -- Clean native C++ scroll_list_page_up
void htm_scroll_list_page_up(void);
// func_80146180: exe/WWFNoMercyRecomp/src/main/native/native_rom_story_scheduler_draw.cpp -- Clean native C++ load_menu_backdrop
void ssd_load_menu_backdrop(void);
// func_801463F0: exe/WWFNoMercyRecomp/src/main/native/native_rom_bones_rules_combat.cpp -- Clean native C++ step_menu_backdrop
void brc_step_menu_backdrop(void);
// func_801463FC: exe/WWFNoMercyRecomp/src/main/native/native_rom_hud_tiles_menus_ai.cpp -- Clean native C++ scroll_list_page_down
void htm_scroll_list_page_down(void);
// func_80146574: exe/WWFNoMercyRecomp/src/main/native/native_rom_arena_widgets_anim.cpp -- Clean native C++ free_menu_backdrop
void awa_free_menu_backdrop(void);
// func_80146610: exe/WWFNoMercyRecomp/src/main/native/native_rom_menus_pages.cpp -- Clean native C++ show_menu_backdrop
void menu_show_backdrop(s32 show);
// func_80146690: exe/WWFNoMercyRecomp/src/main/native/native_rom_story_scheduler_draw.cpp -- Clean native C++ draw_bracket_row_effect
void ssd_draw_bracket_row_effect(P<P<void>> display_list, P<s32> vertices, s32 row);
// func_801466BC: exe/WWFNoMercyRecomp/src/main/native/native_rom_gfx_editor_ai.cpp -- Clean native C++ rebuild_scroll_list_cursor_row
void gea_rebuild_scroll_list_cursor_row(void);
// func_801467F8: exe/WWFNoMercyRecomp/src/main/native/native_rom_menus_pages.cpp -- Clean native C++ scroll_list_item
s32 menu_scroll_list_item(void);
// func_80146800: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_combat_fx.cpp -- Clean native C++ build_effect_strip_vertices
void gcf_build_effect_strip_vertices(P<s32> arg0, P<P<void>> arg1, P<void> arg2, s32 arg3, s32 arg4, s32 arg6);
// func_80146844: exe/WWFNoMercyRecomp/src/main/native/native_rom_gfx_editor_ai.cpp -- Clean native C++ update_scroll_list_arrows
void gea_update_scroll_list_arrows(void);
// func_801469D0: exe/WWFNoMercyRecomp/src/main/native/native_rom_camera.cpp -- Clean native C++ set_edit_camera_mode
void cam_set_edit_mode(s32 mode);
// func_80146A14: exe/WWFNoMercyRecomp/src/main/native/native_rom_camera.cpp -- Clean native C++ push_edit_camera
void cam_push_edit(f32 eye_x, f32 eye_y, f32 eye_z, f32 at_x, f32 at_y, f32 at_z);
// func_80146AF0: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_wrestler_menus.cpp -- Clean native C++ step_effect_segments
void gwm_step_effect_segments(P<s32> arg0, P<s32> arg1, P<void> arg2);
// func_80146B30: exe/WWFNoMercyRecomp/src/main/native/native_rom_camera.cpp -- Clean native C++ update_edit_camera
void cam_update_edit(void);
// func_80146B50: exe/WWFNoMercyRecomp/src/main/native/native_rom_camera.cpp -- Clean native C++ orbit_edit_camera
void cam_orbit_edit(f32 turn, f32 zoom);
// func_80146D54: exe/WWFNoMercyRecomp/src/main/native/native_rom_camera.cpp -- Clean native C++ set_editor_camera
void cam_set_editor(void);
// func_80146E04: exe/WWFNoMercyRecomp/src/main/native/native_rom_camera.cpp -- Clean native C++ default_edit_camera
void cam_default_edit(P<void> camera);
// func_80146E38: exe/WWFNoMercyRecomp/src/main/native/native_rom_camera.cpp -- Clean native C++ get_edit_camera
void cam_get_edit(s32 camera);
// func_80146EC0: exe/WWFNoMercyRecomp/src/main/native/native_rom_controllers.cpp -- Clean native C++ read_edit_pad
void ctrl_read_edit_pad(s32 pad);
// func_80146FE8: exe/WWFNoMercyRecomp/src/main/native/native_rom_tournament_fx_save.cpp -- Clean native C++ reset_effect_segments
void tfs_reset_effect_segments(P<void> segments, P<void> points, s32 count, s32 mode);
// func_80147040: exe/WWFNoMercyRecomp/src/main/native/native_rom_arena_widgets_anim.cpp -- Clean native C++ shift_records_down
void awa_shift_records_down(P<void> destination, P<void> source, s32 count);
// func_80147098: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_combat_fx.cpp -- Clean native C++ grow_effect_segment
void gcf_grow_effect_segment(s32 arg0, s32 arg1, s32 arg3, s32 arg4, s32 arg5, s32 arg6, s32 arg7, s32 arg8, s32 arg9, s32 arg10);
// func_801472C4: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_large_a.cpp -- Clean native C++ draw_effect_segment
void gla_draw_effect_segment(P<s32> display_list, P<s32> vertex_cursor, s32 total_nodes, s32 nodes_a_count, s32 pieces_a, s32 pieces_b, s32 nodes_a, s32 nodes_b, s32 links, s32 side, s32 link_value, s32 offsets_a_kind_01, s32 offsets_a_kind_23, s32 offsets_b_kind_01, s32 offsets_b_kind_23, s32 progress);
// func_80147A20: exe/WWFNoMercyRecomp/src/main/native/native_rom_goto_combat_editor.cpp -- Clean native C++ bracket_match_points
s32 gce_bracket_match_points(P<void> bracket, s32 match, P<void> points, s32 arg3);
// rw_800EDCF4: exe/WWFNoMercyRecomp/src/main/native/native_ringstage.cpp -- the area change (func_800EDCF4's six-man tail): its original, then the way back from backstage to the ring's world its stage is one area with
s32 ringstage_area_change(P<void> wrestler, s32 partner);
// rw_80118A20: exe/WWFNoMercyRecomp/src/main/native/native_crowd.cpp -- the WWE '13 crowd: the match's end (its result put up) as the whole crowd's reaction and the winner's level; the original first, unchanged
void crowd_match_end(s32 winners, s32 losers, s32 how, s32 tally);
// rw_cam_sel_a0: exe/WWFNoMercyRecomp/src/main/native/native_rrcam.cpp -- Royal Rumble RING CAMERA: FOLLOW PLAYERS frames the players' men (frame_camera_on_men's set)
s32 rrcam_framing_mask(s32 arg0);
void rrcam_framing_set_a0(recomp_context* ctx, s32 arg0);
// rw_cam_sel_a3: exe/WWFNoMercyRecomp/src/main/native/native_rrcam.cpp -- Royal Rumble RING CAMERA: FOLLOW PLAYERS frames the players' men (match_camera_keep_all_in_view's set)
void rrcam_framing_set_a3(recomp_context* ctx, s32 arg0);
// func_80000450: exe/WWFNoMercyRecomp/src/main/native/native_rom_os.cpp -- Native C++ 1-instruction nop stub
void rom_nop_80000450(void);
// func_800004D0: exe/WWFNoMercyRecomp/src/main/native/native_rom_os.cpp -- Native C++ boot idle thread (PI/VI/main thread init)
void rom_boot_idle_thread(recomp_context* ctx);
// func_80001580: exe/WWFNoMercyRecomp/src/main/native/native_aki_mods.cpp -- frame camera matrix build applying QA/Lumberjack camera and aki_camera free-fly override natively (replaces mod/gen/patches.py func_80001580 and aki_camera hooks)
void hooks_camera_build(s32 arg1, s32 arg2);
// func_800017D0: exe/WWFNoMercyRecomp/src/main/native/native_rom_gfx_ui.cpp -- Native C++ centre_draw_object_on_mesh (func_800017D0)
void rom_centre_draw_object_on_mesh(P<void> arg0);
// func_80002268: exe/WWFNoMercyRecomp/src/main/native/native_gameplay.cpp -- scene graph world matrix NaN/overflow guard and wrestler position sanitizer natively (replaces RECOMP_PATCH func_80002268)
void gameplay_scene_world_matrices(s32 arg0);
// func_800024F8: exe/WWFNoMercyRecomp/src/main/native/native_rom_os.cpp -- Native C++ frustum visibility cull with widescreen horizontal scale
s32 rom_draw_node_in_view(u32 node);
// func_800028B4: exe/WWFNoMercyRecomp/src/main/native/native_gameplay.cpp -- scene draw-item display list emitter calling arcade_scene_emit_native and mod scene hooks natively (replaces RECOMP_PATCH func_800028B4)
s32 gameplay_scene_emit(P<P<void>> arg0, s32 arg1, s32 arg2);
// func_80002BB4: exe/WWFNoMercyRecomp/src/main/native/native_hooks.cpp -- frame display list begin calling view/dl_big/draw/tron begin and emitting F3DEX2 prologue natively (replaces RECOMP_HOOK func_80002BB4)
s32 hooks_frame_list_begin(u32 picture, s32 clear);
// func_80002DE4: exe/WWFNoMercyRecomp/src/main/native/native_hooks.cpp -- frame display list end calling view_frame/dl_big_end/dl_big_done around proved body natively (replaces RECOMP_HOOK/RETURN func_80002DE4)
void hooks_frame_list_end(P<s32> arg0, s32 arg1, s32 arg2, s32 arg3);
// func_80002FA4: exe/WWFNoMercyRecomp/src/main/native/native_rom_gfx_ui.cpp -- Native C++ build_frame (func_80002FA4)
s32 rom_build_frame(s32 arg0, s32 arg1, s32 arg2);
// func_800037EC: exe/WWFNoMercyRecomp/src/main/native/native_media.cpp -- music bank sound player with native entrance theme/video dispatch and extended sound bank natively (replaces RECOMP_PATCH func_800037EC)
s32 media_play_sound(s32 arg0);
// func_80003BD0: exe/WWFNoMercyRecomp/src/main/native/native_files.cpp -- ROM and extended/pool file metadata lookup migrated natively from mod/src/files.c (replaces RECOMP_PATCH func_80003BD0)
// func_80003C94: exe/WWFNoMercyRecomp/src/main/native/native_files.cpp -- ROM and extended file loader with stock folder photo overlay and Titantron carrier frame swap natively (replaces RECOMP_PATCH func_80003C94)
void files_info(P<void> info, u32 index);
P<void> files_read(P<void> arg0, s32 arg1, s32 arg2);
// func_80004EE8: exe/WWFNoMercyRecomp/src/main/native/native_gameplay.cpp -- save image writer wrapping save_sanitize and save_restore natively (replaces mod/gen/patches.py func_80004EE8)
s32 gameplay_save_write(void);
// func_800075DC: exe/WWFNoMercyRecomp/src/main/native/native_rom_match.cpp -- Native C++ unpack_moveset_slots (func_800075DC)
void rom_unpack_moveset_slots(s32 moves, s32 slots, P<s16> kind);
// func_80009594: exe/WWFNoMercyRecomp/src/main/native/native_rom_gfx_ui.cpp -- Native C++ number_unit_suffix (func_80009594)
s32 rom_number_unit_suffix(s32 arg0);
// func_8000A470: exe/WWFNoMercyRecomp/src/main/native/native_arena_copies.cpp -- the entrances' nameplate font: our own copy, the font from the arena's own table
void nameplate_font(s32 arg0);
// func_8000A6DC: exe/WWFNoMercyRecomp/src/main/native/native_roster.cpp -- Superstar Select forward page/box lookup over expanded page table natively (replaces RECOMP_PATCH func_8000A6DC)
s32 roster_page_of_fwd(s32 arg0);
// func_8000A758: exe/WWFNoMercyRecomp/src/main/native/native_roster.cpp -- Superstar Select backward page/box lookup over expanded page table natively (replaces RECOMP_PATCH func_8000A758)
s32 roster_page_of_back(s32 arg0);
// func_8000A7D8: exe/WWFNoMercyRecomp/src/main/native/native_roster.cpp -- Superstar Select page box entry pointer lookup over expanded page table natively (replaces RECOMP_PATCH func_8000A7D8)
s32 roster_page_box(u32 arg0, s32 arg1);
// func_8000AAF4: exe/WWFNoMercyRecomp/src/main/native/native_media.cpp -- Superstar entrance song resolver across user, folder, extended slot, and native folder themes natively (replaces RECOMP_PATCH func_8000AAF4)
s32 media_entrance_song(s32 arg0, s32 arg1);
// func_8000AB64: exe/WWFNoMercyRecomp/src/main/native/native_media.cpp -- Superstar entrance effects resolver with Revenge/WM2000 white-stage lighting rule natively (replaces RECOMP_PATCH func_8000AB64)
s32 media_entrance_fx(s32 arg0, s32 arg1);
// func_8000AB9C: exe/WWFNoMercyRecomp/src/main/native/native_roster.cpp -- Superstar photo number read unsigned 0..255 natively (replaces mod/gen/patches.py func_8000AB9C)
s32 roster_photo_unsigned(s32 arg0, s32 arg1);
// func_8000AE38: exe/WWFNoMercyRecomp/src/main/native/native_roster.cpp -- map roster ordinal to Superstar ID across stock, CAW, built-in extra, and folder wrestlers natively (replaces RECOMP_PATCH func_8000AE38)
u32 roster_ord_to_id(s32 arg0);
// func_8000AE78: exe/WWFNoMercyRecomp/src/main/native/native_roster.cpp -- Superstar ID-to-ordinal lookup with staging-seat allocation migrated natively from mod/src/roster.c (replaces RECOMP_PATCH func_8000AE78)
s32 roster_id_to_ord(s32 arg0);
// func_8000B004: exe/WWFNoMercyRecomp/src/main/native/native_roster.cpp -- Superstar Select default page builder invoked natively via arcade_on_share bridge (replaces RECOMP_PATCH func_8000B004)
void roster_build_pages_native(void);
// func_8000B4B8: exe/WWFNoMercyRecomp/src/main/native/native_roster.cpp -- costume record pointer getter across stock, CAW, built-in extra, and folder wrestlers natively (replaces RECOMP_PATCH func_8000B4B8)
s32 roster_record(s32 arg0, s32 arg1);
// func_8000B560: exe/WWFNoMercyRecomp/src/main/native/native_roster.cpp -- moveset pointer getter across stock, CAW, built-in extra, and folder wrestlers natively (replaces RECOMP_PATCH func_8000B560)
s32 roster_moves(s32 arg0);
// func_8000B834: exe/WWFNoMercyRecomp/src/main/native/native_roster.cpp -- build Superstar costume record across ROM, extended ports, folder wrestlers, and stock folder overrides natively (replaces RECOMP_PATCH func_8000B834)
void roster_build_record(s32 arg0, s32 arg1, s32 arg2);
// func_8000B914: exe/WWFNoMercyRecomp/src/main/native/native_roster.cpp -- load Superstar moveset across ROM, extended ports, folder wrestlers, stock folders, and removed-man relation clearing natively (replaces RECOMP_PATCH func_8000B914)
void roster_load_moves(s32 arg0, s32 arg1);
// func_8000B9B0: exe/WWFNoMercyRecomp/src/main/native/native_roster.cpp -- build entire Superstar roster from ROM, extended ports, folder wrestlers, stock folders, and rivals natively (replaces RECOMP_PATCH func_8000B9B0)
void roster_build_all(void);
// func_8000F3B0: exe/WWFNoMercyRecomp/src/main/native/native_rom_gfx_ui.cpp -- Native C++ draw_picture_tiled (func_8000F3B0)
void rom_draw_picture_tiled(P<s32> arg0, s32 arg1, s32 arg2, s32 arg3, u32 arg4, s32 arg6, s32 arg7, s32 arg8, s32 arg9, s32 arg10, s32 arg11, f32 arg12, f32 arg13);
// func_80011340: exe/WWFNoMercyRecomp/src/main/native/native_movex.cpp -- animation chunk streamer for ROM, wmport pack, and folder animations natively (replaces RECOMP_PATCH func_80011340)
void movex_anim_stream(s32 arg0, s32 arg1);
// func_80011A54: exe/WWFNoMercyRecomp/src/main/native/native_movex.cpp -- animation frame count reader for stock and library/folder animations natively (replaces RECOMP_PATCH func_80011A54)
s32 movex_anim_frames(s32 arg0);
// func_80011A78: exe/WWFNoMercyRecomp/src/main/native/native_movex.cpp -- animation playback speed reader for stock and library/folder animations natively (replaces RECOMP_PATCH func_80011A78)
f32 movex_anim_speed(s32 arg0);
// func_80011AC0: exe/WWFNoMercyRecomp/src/main/native/native_movex.cpp -- animation end pose reader for stock and library/folder animations natively (replaces RECOMP_PATCH func_80011AC0)
u32 movex_anim_endpose(s32 arg0);
// func_80011AE8: exe/WWFNoMercyRecomp/src/main/native/native_movex.cpp -- active animation player current pose reader natively (replaces RECOMP_PATCH func_80011AE8)
u32 movex_anim_pose_now(s32 arg0);
// func_80011BD8: exe/WWFNoMercyRecomp/src/main/native/native_movex.cpp -- animation details unpacker with floor end-level guard natively (replaces RECOMP_PATCH func_80011BD8)
void movex_anim_details(P<void> arg0, s32 arg1);
// func_80011D30: exe/WWFNoMercyRecomp/src/main/native/native_movex.cpp -- animation record sound/event tail lookup natively (replaces RECOMP_PATCH func_80011D30)
s32 movex_anim_recpart(s32 arg0);
// func_80012130: exe/WWFNoMercyRecomp/src/main/native/native_bones.cpp -- per-frame wrestler animation driver routed natively without MIPS trampoline (replaces RECOMP_PATCH func_80012130)
void bones_anim_drive(u32 arg0, s32 arg1, u32 arg2, P<void> arg3, P<void> arg4, u8 arg5, s32 arg6, s32 arg7);
// func_80012BE0: exe/WWFNoMercyRecomp/src/main/native/native_bones.cpp -- per-frame 19-bone wrestler skeleton builder routed natively without MIPS trampoline (replaces RECOMP_PATCH func_80012BE0)
void bones_build_skeleton(s32 arg0);
// func_80012F48: exe/WWFNoMercyRecomp/src/main/native/native_bones.cpp -- move-start bone settling routed natively without MIPS trampoline (replaces RECOMP_PATCH func_80012F48)
void bones_anim_settle(s32 arg0, s32 arg1, s32 arg2);
// func_80013234: exe/WWFNoMercyRecomp/src/main/native/native_bones.cpp -- per-frame animation keyframe step routed natively without MIPS trampoline (replaces RECOMP_PATCH func_80013234)
void bones_anim_step(s32 arg0);
// func_800132D8: exe/WWFNoMercyRecomp/src/main/native/native_bones.cpp -- per-frame animation keyframe blend routed natively without MIPS trampoline (replaces RECOMP_PATCH func_800132D8)
void bones_anim_blend(s32 arg0, s32 arg1);
// func_80014494: exe/WWFNoMercyRecomp/src/main/native/native_ringstage.cpp -- a man's shadow: our own copy, on the ramp and the stage the ground he's lifted by
void ringstage_place_shadow(s32 arg0, s32 arg1, s32 arg2);
// func_80014E44: exe/WWFNoMercyRecomp/src/main/native/native_skel.cpp -- whole-model visibility for menus and shadows natively (replaces RECOMP_PATCH func_80014E44)
void skel_show(s32 arg0, s32 arg1);
// func_80014F5C: exe/WWFNoMercyRecomp/src/main/native/native_skel.cpp -- per-frame bone visibility culling and split-part flags natively (replaces RECOMP_PATCH func_80014F5C)
void skel_visible(s32 arg0);
// func_80015D8C: exe/WWFNoMercyRecomp/src/main/native/native_skel.cpp -- wrestler 28-bone skeleton builder for No Mercy and WM2000/Revenge models natively (replaces RECOMP_PATCH func_80015D8C)
void skel_setup(P<void> arg0, u32 arg1);
// func_80016464: exe/WWFNoMercyRecomp/src/main/native/native_skel.cpp -- two-phase part texture loader and folder model lease release natively (replaces RECOMP_PATCH func_80016464)
void skel_textures(P<void> arg0, s32 arg1, s32 arg2);
// func_80016D2C: exe/WWFNoMercyRecomp/src/main/native/native_hands.cpp -- per-frame hand pose updater for No Mercy and WM2000/Revenge models natively (replaces RECOMP_PATCH func_80016D2C)
void hands_frame(void);
// func_80017C64: exe/WWFNoMercyRecomp/src/main/native/native_media.cpp -- song player uses expanded media_songs table and SONGS_N + 64 count natively (replaces mod/gen/patches.py func_80017C64)
void media_play_song(s32 arg0, s32 arg1, s32 arg2);
// func_80018258: exe/WWFNoMercyRecomp/src/main/native/native_six_rw.cpp -- six-man entry forwarder calling rw_80018258 natively
void six_fwd_80018258(void);
// func_8001858C: exe/WWFNoMercyRecomp/src/main/native/native_parts.cpp -- body part param colour resolver uses expanded parts_param_kind and parts_param_files tables natively (replaces mod/gen/patches.py func_8001858C)
void parts_param_colours(P<void> arg0, s32 arg1, s32 arg2, s32 arg3);
// func_80018A3C: exe/WWFNoMercyRecomp/src/main/native/native_parts.cpp -- costume-to-model builder over expanded parts tables and parts_model_post natively (replaces mod/gen/patches.py func_80018A3C)
void parts_build_model(s32 arg0, P<void> arg1);
// func_800199CC: exe/WWFNoMercyRecomp/src/main/native/native_skel.cpp -- palette group loader guarded by heap palette room check natively (replaces mod/gen/patches.py func_800199CC)
void skel_pal_group_a(s32 arg0, P<s16> arg1, P<u8> arg2, s32 arg3, s32 arg4);
// func_80019B38: exe/WWFNoMercyRecomp/src/main/native/native_skel.cpp -- palette group loader guarded by heap palette room check natively (replaces mod/gen/patches.py func_80019B38)
void skel_pal_group_b(s32 arg0, P<s16> arg1, P<s8> arg2, s32 arg3);
// func_80019C54: exe/WWFNoMercyRecomp/src/main/native/native_skel.cpp -- palette group loader guarded by heap palette room check natively (replaces mod/gen/patches.py func_80019C54)
void skel_pal_group_c(s32 arg0, P<s16> arg1, P<s8> arg2, s32 arg3);
// func_80019D88: exe/WWFNoMercyRecomp/src/main/native/native_skel.cpp -- face and skin palette group builder guarded by heap palette room check natively (replaces mod/gen/patches.py func_80019D88)
void skel_build_face_textures(s32 arg0, P<void> arg1);
// func_8001AC44: exe/WWFNoMercyRecomp/src/main/native/native_parts.cpp -- costume looks unpacker for stock, folder, builtin, and extended keys natively (replaces RECOMP_PATCH func_8001AC44)
void parts_unpack(s32 arg0, P<void> arg1);
// func_8001B08C: exe/WWFNoMercyRecomp/src/main/native/native_arena_copies.cpp -- the announce table's break started: its proved original; nothing in an arena without a table
void table_break_start(s32 arg0);
// func_8001B0B8: exe/WWFNoMercyRecomp/src/main/native/native_arena_copies.cpp -- the announce table put back: its proved original with the table through the arena's base; nothing in an arena without a table
void table_back(void);
void table2_show(bool show);
void table2_free_parts(void);
bool table2_is_intact(void);
void table2_reset_intact(void);
void table2_break_start(s32 slow);
u32 arena_table2_zone_top(void);
u32 arena_table2_zone_t28(void);
u32 arena_table2_rec_top(void);
void arena_table2_relink_broken(void);
nm::FileInfo files_read_host(s32 file_arg, u8* dst, size_t cap);
void table_leap_set_slot(s32 slot, bool active);
bool table_leap_slot_active(s32 slot);
u32 table_leap_ensure_anim_rom(u32* out_size);
bool table_leap_read_chunk(u32 rom, u32 dst_buf, u32 len);
// Native In-Crowd Fighting helpers (native_arena_walls.cpp, native_movex.cpp)
bool arena_crowd_brawl_active(void);
bool arena_point_on_wrong_side_of_barricade(f32 x, f32 z, bool w_on_crowd);
bool arena_find_nearby_vault_barricade(f32 wx, f32 wz, f32 fx, f32 fz, f32 max_dist, u32* out_wall, f32* out_nx, f32* out_nz);
bool arena_find_barricade_portal_toward(f32 sx, f32 sz, f32 tx, f32 tz, bool from_crowd, f32* out_x, f32* out_z, f32* out_nx, f32* out_nz);
enum class CrowdAnimKind : u8 { kNone = 0, kVault = 1, kFlip = 2, kVaultRun = 3, kThrowBackAttacker = 4, kThrowBackVictim = 5 };
inline bool crowd_anim_is_vault(CrowdAnimKind k) { return k == CrowdAnimKind::kVault || k == CrowdAnimKind::kVaultRun; }
void crowd_anim_set_slot(s32 slot, CrowdAnimKind kind);
CrowdAnimKind crowd_anim_slot_kind(s32 slot);
u32 crowd_anim_slot_wall(s32 slot);
u32 crowd_anim_ensure_rom(CrowdAnimKind kind, u32* out_size);
bool crowd_slot_on_crowd_side(s32 slot);
void crowd_slot_set_crowd_side(s32 slot, bool on_crowd);
bool crowd_any_other_in_crowd(s32 self_slot);
void crowd_groggy_mark(s32 slot, u32 wall_addr);
bool crowd_groggy_active(s32 slot, u32* out_wall);
void crowd_groggy_clear(s32 slot);
void crowd_running_hit_mark(s32 slot, u32 attacker_rec);
bool crowd_running_hit_recent(s32 slot, u32 attacker_rec);
void crowd_notify_recoil(f32 nm_gx, f32 nm_gz, f32 dir_gx, f32 dir_gz, f32 strength);
void crowd_recoil_from_wall_hit(s32 slot, f32 nm_gx, f32 nm_gz, f32 dir_gx, f32 dir_gz, f32 strength);
bool crowd_try_start_barricade_vault(P<void> step, u32 wall_addr);
bool crowd_try_clothesline_over_barricade(u32 victim_rec, u32 wall_addr);
// func_8001B220: exe/WWFNoMercyRecomp/src/main/native/native_arena_copies.cpp -- arena build entry calling arena_on_build and running proved original through lift_bases.arena_close natively (replaces arena.c hook + patches.py func_8001B220)
void arena_build_entry(s32 arg0);
// func_8001B3E4: exe/WWFNoMercyRecomp/src/main/native/native_arena_copies.cpp -- arena scene entry calling arena_on_scene and running proved original through lift_bases.arena_close natively (replaces arena.c hook + patches.py func_8001B3E4)
void arena_scene_entry(s32 arg0);
// func_8001B548: exe/WWFNoMercyRecomp/src/main/native/native_arena_build.cpp -- the ring arena built: its proved original with the lists through the arena's base, or an arena's own ring path (its mat, aprons, floor, barricade its own)
void ring_build(s32 arg0);
// func_8001C62C: exe/WWFNoMercyRecomp/src/main/native/native_arena_build.cpp -- the ring made again in place: its proved original with the lists through the arena's base, or an arena's own ring path
void ring_rebuild(u32 arg0);
// func_8001CD34: exe/WWFNoMercyRecomp/src/main/native/native_arena_build.cpp -- the crowd built: its proved original with the lists through the arena's base, or an arena's own crowd on the game's crowd nodes
void arena_crowd_build(void);
// func_8001D354: exe/WWFNoMercyRecomp/src/main/native/native_arena_copies.cpp -- the crowd freed: its proved original with the lists through the arena's base
void crowd_free(void);
// func_8001D4D4: exe/WWFNoMercyRecomp/src/main/native/native_arena_build.cpp -- the crowd made again in place: its proved original with the lists through the arena's base, or an arena's own crowd again
void arena_crowd_rebuild(s32 arg0);
// func_8001D8EC: exe/WWFNoMercyRecomp/src/main/native/native_arena_build.cpp -- the stage set built: our own copy, the arena's set as the mod had it (its lists, count, z, parts), or an arena's own set piece
void stage_set_build(void);
// func_8001DA24: exe/WWFNoMercyRecomp/src/main/native/native_arena_copies.cpp -- the stage set freed: our own copy, the arena's parts array and the count built
void stage_set_free(void);
// func_8001DA6C: exe/WWFNoMercyRecomp/src/main/native/native_arena_build.cpp -- the stage set made again in place: our own copy, as stage_set_build
void stage_set_rebuild(s32 arg0);
// func_8001DB4C: exe/WWFNoMercyRecomp/src/main/native/native_announce.cpp -- the announce table set up with the arena (our own copy: the game's no-table test true for an arena without one), then JR and King made for the scene
void table_setup(void);
// func_8001DF38: exe/WWFNoMercyRecomp/src/main/native/native_announce.cpp -- the announce table every frame (our own copy, the same way), then JR and King: their pose, their look, their draw order against the table
void table_frame(void);
// func_8001E488: exe/WWFNoMercyRecomp/src/main/native/native_arena_copies.cpp -- the announce table put right for the ring made again: our own copy, the game's no-table test true for an arena without one
void table_again(void);
// func_8001F088: exe/WWFNoMercyRecomp/src/main/native/native_arena_copies.cpp -- the close scene's breakable pieces put back: its proved original with the close scene through the arena's base
void close_scene_pieces_back(void);
// func_8001F2D8: exe/WWFNoMercyRecomp/src/main/native/native_arena_copies.cpp -- the entrances' close scene built: our own copy, its tables the arena's (each literal placed by the address it reads)
void close_scene_build(s32 arg0, s32 arg1, P<void> arg2);
// func_8001FFA8: exe/WWFNoMercyRecomp/src/main/native/native_arena_copies.cpp -- the close scene's per-frame work: our own copy, its tables the arena's (each literal placed by the address it reads)
void close_scene_frame(void);
// func_80020940: exe/WWFNoMercyRecomp/src/main/native/native_arena_copies.cpp -- the close scene freed: its proved original with the close scene through the arena's base
void close_scene_free(void);
// func_80020B58: exe/WWFNoMercyRecomp/src/main/native/native_arena_copies.cpp -- the close scene built over one already built: our own copy, its tables the arena's (each literal placed by the address it reads)
void close_scene_rebuild(u32 arg0, s32 arg1, P<void> arg2);
// func_8002173C: exe/WWFNoMercyRecomp/src/main/native/native_arena_copies.cpp -- the close scene shown or hidden: its proved original with the close scene through the arena's base
void close_scene_show(s32 arg0);
// func_80021980: exe/WWFNoMercyRecomp/src/main/native/native_arena_copies.cpp -- a ring side's rope points: our own copy, the ropes' colour sets the arena's (each literal placed by the address it reads)
void ring_side_rope_points(P<void> arg0, s32 arg1);
// func_80022178: exe/WWFNoMercyRecomp/src/main/native/native_rom_match.cpp -- Native C++ pull_ropes_to_holders (func_80022178)
void rom_pull_ropes_to_holders(void);
// func_80026F60: exe/WWFNoMercyRecomp/src/main/native/native_rom_match.cpp -- Native C++ init_sound_driver (func_80026F60)
void rom_init_sound_driver(P<void> arg0);
// func_800295AC: exe/WWFNoMercyRecomp/src/main/native/native_rom_match.cpp -- Native C++ find_channel_for_track (func_800295AC)
s32 rom_find_channel_for_track(P<void> arg0, s32 arg1);
// func_8002B0C0: exe/WWFNoMercyRecomp/src/main/native/native_audio_dma.cpp -- libultra audio DMA callback for ROM, content pack, folder theme packs, and silent stream natively (replaces RECOMP_PATCH func_8002B0C0)
s32 themes_audio_dma(s32 arg0, s32 arg1);
// func_8002B5B8: exe/WWFNoMercyRecomp/src/main/native/native_rom_os.cpp -- Native C++ audio synthesis & AI buffer submission thread
void rom_audio_manager_thread(recomp_context* ctx);
// func_80034310: exe/WWFNoMercyRecomp/src/main/native/native_rom_os.cpp -- Native C++ libultra osInvalDCache stub
void rom_os_inval_dcache(void);
// func_800343C0: exe/WWFNoMercyRecomp/src/main/native/native_rom_os.cpp -- Native C++ libultra osInvalICache stub
void rom_os_inval_icache(void);
// func_80034440: exe/WWFNoMercyRecomp/src/main/native/native_rom_os.cpp -- Native C++ libultra osWritebackDCache stub
void rom_os_writeback_dcache(void);
// func_800344C0: exe/WWFNoMercyRecomp/src/main/native/native_rom_os.cpp -- Native C++ libultra osWritebackDCacheAll stub
void rom_os_writeback_dcache_all(void);
// func_800344F0: exe/WWFNoMercyRecomp/src/main/native/native_input.cpp -- osContStartReadData routed natively to PC input (replaces RECOMP_PATCH func_800344F0)
s32 input_cont_start_read(s32 arg0);
// func_80034570: exe/WWFNoMercyRecomp/src/main/native/native_input.cpp -- osContGetQuery routed natively to PC controller status (replaces RECOMP_PATCH func_80034570)
void input_cont_get_query(s32 arg0);
// func_80034590: exe/WWFNoMercyRecomp/src/main/native/native_input.cpp -- osContStartQuery routed natively to PC input (replaces RECOMP_PATCH func_80034590)
s32 input_cont_start_query(s32 arg0);
// func_80034618: exe/WWFNoMercyRecomp/src/main/native/native_input.cpp -- osContGetReadData calling arcade_cont_read and per-frame mod heap/roster/pad services natively (replaces RECOMP_PATCH func_80034618)
void input_cont_get_read(P<u16> arg0);
// func_80034B50: exe/WWFNoMercyRecomp/src/main/native/native_rom_gfx_ui.cpp -- Native C++ gu_align_f (func_80034B50)
void rom_gu_align_f(s32 arg0, f32 arg1, f32 arg2, f32 arg3, f32 arg4);
// func_80034D1C: exe/WWFNoMercyRecomp/src/main/native/native_rom_gfx_ui.cpp -- Native C++ gu_rotate_f (func_80034D1C)
void rom_gu_rotate_f(s32 arg0, f32 arg1, f32 arg2, f32 arg3, f32 arg4);
// func_80035040: exe/WWFNoMercyRecomp/src/main/native/native_rom_gfx_ui.cpp -- Native C++ gu_look_at_f (func_80035040)
void rom_gu_look_at_f(s32 arg0, f32 arg1, f32 arg2, f32 arg3, f32 arg4, f32 arg5, f32 arg6, f32 arg7, f32 arg8, f32 arg9);
// func_800353C0: exe/WWFNoMercyRecomp/src/main/native/native_rom_gfx_ui.cpp -- Native C++ gu_look_at (func_800353C0)
void rom_gu_look_at(s32 arg0, f32 arg1, f32 arg2, f32 arg3, f32 arg4, f32 arg5, f32 arg6, f32 arg7, f32 arg8, f32 arg9);
// func_80037D70: exe/WWFNoMercyRecomp/src/main/native/native_rom_os.cpp -- Native C++ libultra 0-instruction OS stub
void rom_os_stub_80037D70(void);
// func_80038050: exe/WWFNoMercyRecomp/src/main/native/native_rom_match.cpp -- Native C++ vi_manager_thread (func_80038050)
void rom_vi_manager_thread(P<void> arg0);
// func_80039890: exe/WWFNoMercyRecomp/src/main/native/native_input.cpp -- osMotorStart/Stop rumble routed natively to PC input (replaces RECOMP_PATCH func_80039890)
s32 input_motor_control(P<void> arg0, s32 arg1);
// func_800399D4: exe/WWFNoMercyRecomp/src/main/native/native_input.cpp -- osMotorInit OSPfs initialization handled natively (replaces RECOMP_PATCH func_800399D4)
s32 input_motor_init(s32 arg0, P<void> arg1, s32 arg2);
// func_8003A270: exe/WWFNoMercyRecomp/src/main/native/native_rom_os.cpp -- Native C++ libultra osPfsReadWriteFile
s32 rom_pfs_read_write_file(u32 pfs, s32 file_no, u8 flag, s32 offset, s32 size, u32 data_buf);
// func_8003B230: exe/WWFNoMercyRecomp/src/main/native/native_rom_os.cpp -- Native C++ libultra __osPfsGetStatus
s32 rom_pfs_get_status(u32 queue, s32 channel);
// func_8003C760: exe/WWFNoMercyRecomp/src/main/native/native_rom_os.cpp -- Native C++ libultra 0-instruction OS stub
void rom_os_stub_8003C760(void);
// func_8003CCA4: exe/WWFNoMercyRecomp/src/main/native/native_rom_os.cpp -- Native C++ libultra 0-instruction OS stub
void rom_os_stub_8003CCA4(void);
// func_8003CCBC: exe/WWFNoMercyRecomp/src/main/native/native_rom_os.cpp -- Native C++ libultra 0-instruction OS stub
void rom_os_stub_8003CCBC(void);
// func_8003CCEC: exe/WWFNoMercyRecomp/src/main/native/native_rom_os.cpp -- Native C++ libultra __osDispatchEvent helper
void rom_os_dispatch_event(recomp_context* ctx);
// func_8003CDDC: exe/WWFNoMercyRecomp/src/main/native/native_rom_os.cpp -- Native C++ libultra __osEnqueueAndYield stub
void rom_os_enqueue_and_yield(void);
// func_8003CF44: exe/WWFNoMercyRecomp/src/main/native/native_rom_os.cpp -- Native C++ libultra 0-instruction OS stub
void rom_os_stub_8003CF44(void);
// func_8003E260: exe/WWFNoMercyRecomp/src/main/native/native_rom_os.cpp -- Native C++ libultra 0-instruction OS stub
void rom_os_stub_8003E260(void);
// func_8003E280: exe/WWFNoMercyRecomp/src/main/native/native_rom_os.cpp -- Native C++ libultra 0-instruction OS stub
void rom_os_stub_8003E280(void);
// func_8003E290: exe/WWFNoMercyRecomp/src/main/native/native_rom_os.cpp -- Native C++ libultra __osSetCompare stub
void rom_os_set_compare(void);
// func_8003E2A0: exe/WWFNoMercyRecomp/src/main/native/native_rom_os.cpp -- Native C++ libultra __osSetFpcCsr
void rom_os_set_fpc_csr(recomp_context* ctx);
// func_8003E2B0: exe/WWFNoMercyRecomp/src/main/native/native_rom_os.cpp -- Native C++ libultra 0-instruction OS stub
void rom_os_stub_8003E2B0(void);
// func_8003E2C0: exe/WWFNoMercyRecomp/src/main/native/native_rom_os.cpp -- Native C++ libultra 0-instruction OS stub
void rom_os_stub_8003E2C0(void);
// func_8003E550: exe/WWFNoMercyRecomp/src/main/native/native_rom_os.cpp -- Native C++ libultra 0-instruction OS stub
void rom_os_stub_8003E550(void);
// func_8003E5B0: exe/WWFNoMercyRecomp/src/main/native/native_rom_os.cpp -- Native C++ libultra 0-instruction OS stub
void rom_os_stub_8003E5B0(void);
// func_8003EF00: exe/WWFNoMercyRecomp/src/main/native/native_rom_os.cpp -- Native C++ libultra _Litob integer formatter
void rom_printf_integer_to_text(u32 pft, s8 type);
// func_8003FEF4: exe/WWFNoMercyRecomp/src/main/native/native_rom_os.cpp -- Native C++ unsigned 64-by-32 division helper
void rom_ull_div_u32(recomp_context* ctx);
// func_8003FFC0: exe/WWFNoMercyRecomp/src/main/native/native_rom_os.cpp -- Native C++ signed 64-bit integer division
void rom_signed_divide_64(recomp_context* ctx);
// func_80040130: exe/WWFNoMercyRecomp/src/main/native/native_rom_os.cpp -- Native C++ unsigned 64-bit integer division
void rom_unsigned_divide_64(recomp_context* ctx);
// func_80040150: exe/WWFNoMercyRecomp/src/main/native/native_rom_os.cpp -- Native C++ unsigned 64-bit integer modulo
void rom_unsigned_mod_64(recomp_context* ctx);
// func_800DA494: exe/WWFNoMercyRecomp/src/main/native/native_rom_os.cpp -- Native C++ microsecond clock reader
void rom_read_microsecond_clock(recomp_context* ctx);
// func_800DB9E8: exe/WWFNoMercyRecomp/src/main/native/native_rom_gfx_ui.cpp -- Native C++ draw_image_in_tiles_scaled (func_800DB9E8)
void rom_draw_image_in_tiles_scaled(P<P<void>> arg0, s32 arg1, s32 arg2, s32 arg3, s32 arg4, s32 arg5, s32 arg6, s32 arg7, s32 arg8, s32 arg9);
// func_800DBA88: exe/WWFNoMercyRecomp/src/main/native/native_media.cpp -- match winner theme resolution for up to 32 slots migrated natively from mod/src/media.c (replaces RECOMP_PATCH func_800DBA88)
s32 media_winner_song(void);
// func_800DCD28: exe/WWFNoMercyRecomp/src/main/native/native_rom_gfx_ui.cpp -- Native C++ draw_text_texture_stretched (func_800DCD28)
void rom_draw_text_texture_stretched(P<s32> arg0, s32 arg1, s32 arg2, s32 arg3, s32 arg4, s32 arg5, s32 arg6, s32 arg7, s32 arg8, s32 arg9);
// func_800DD5F4: exe/WWFNoMercyRecomp/src/main/native/native_rom_gfx_ui.cpp -- Native C++ draw_count_out_digit (func_800DD5F4)
s32 rom_draw_count_out_digit(P<void> arg0, f32 arg1, s32 arg2, s32 arg3);
// func_800DD740: exe/WWFNoMercyRecomp/src/main/native/native_story.cpp -- Story Mode match card, menu label, Lumberjack/Survivor captions, and custom story string lookup natively (replaces RECOMP_PATCH func_800DD740)
s32 story_card_text(s32 arg0);
// func_800DDCE8: exe/WWFNoMercyRecomp/src/main/native/native_rom_gfx_ui.cpp -- Native C++ format_price (func_800DDCE8)
void rom_format_price(s32 arg0, s32 arg1, s32 arg2);
// func_800DF2C8: exe/WWFNoMercyRecomp/src/main/native/native_files.cpp -- sprite cache file ID check widened to 0x7FFF natively (replaces mod/gen/patches.py func_800DF2C8)
s32 files_sprite_cache_slot(u32 arg0);
// func_800DFED0: exe/WWFNoMercyRecomp/src/main/native/native_six_rw.cpp -- six-man entry forwarder calling rw_800DFED0 natively
void six_fwd_800DFED0(recomp_context* ctx);
// func_800E0D20: exe/WWFNoMercyRecomp/src/main/native/native_six_rw.cpp -- six-man entry forwarder calling rw_800E0D20 natively
void six_fwd_800E0D20(recomp_context* ctx);
// func_800E12F8: exe/WWFNoMercyRecomp/src/main/native/native_rom_match.cpp -- Native C++ note_match_end_reason (func_800E12F8)
void rom_note_match_end_reason(s32 arg0);
// func_800E1E60: exe/WWFNoMercyRecomp/src/main/native/native_ringstage.cpp -- the frame's men: our own copy, the camera blended into the stage area's up the ramp, the shadow's height his lift
void ringstage_match_frame(s32 arg0);
// func_800E22D8: exe/WWFNoMercyRecomp/src/main/native/native_media.cpp -- Royal Rumble run-in entrant song resolver supporting extended and folder themes natively (replaces RECOMP_PATCH func_800E22D8)
s32 media_entrant_song(s32 arg0, s32 arg1);
// func_800E2344: exe/WWFNoMercyRecomp/src/main/native/native_rom_match.cpp -- Native C++ update_match_camera (func_800E2344)
void rom_update_match_camera(s32 arg0);
// func_800E284C: exe/WWFNoMercyRecomp/src/main/native/native_rom_match.cpp -- Native C++ wrap_radians (func_800E284C)
f32 rom_wrap_radians(f32 arg0);
// func_800E3020: exe/WWFNoMercyRecomp/src/main/native/native_roster.cpp -- serialize stock 12 Superstar Select pages into save image restoring removed boxes and Benoit slot natively (replaces RECOMP_PATCH func_800E3020)
void roster_pages_to_save(void);
// func_800E30DC: exe/WWFNoMercyRecomp/src/main/native/native_roster.cpp -- Superstar Select save-image page loader invoked natively via arcade_on_share bridge (replaces RECOMP_PATCH func_800E30DC)
void roster_pages_from_save_native(void);
// func_800E31C4: exe/WWFNoMercyRecomp/src/main/native/native_roster.cpp -- pack and save one stock/CAW Superstar into save image leaving added Superstars out natively (replaces RECOMP_PATCH func_800E31C4)
void roster_save_one(s32 arg0);
// func_800E3330: exe/WWFNoMercyRecomp/src/main/native/native_roster.cpp -- pack one stock/CAW Superstar into save image without writing leaving added Superstars out natively (replaces RECOMP_PATCH func_800E3330)
void roster_pack_one(s32 arg0);
// func_800E4450: exe/WWFNoMercyRecomp/src/main/native/native_roster.cpp -- expanded per-ordinal menu stats table allocator and initializer natively (replaces RECOMP_PATCH func_800E4450)
void roster_stats_alloc(void);
// func_800E5A44: exe/WWFNoMercyRecomp/src/main/native/native_roster.cpp -- copy edit slot 83 saved data onto stock/CAW Superstar and save natively (replaces RECOMP_PATCH func_800E5A44)
void roster_copy_saved(s32 arg0);
// func_800EB0DC: exe/WWFNoMercyRecomp/src/main/native/native_rom_origtier_final.cpp -- Clean native C++ wrestler_state_190_change_area
void otf_wrestler_state_190_change_area(P<void> arg0, s32 arg3);
// func_800EB334: exe/WWFNoMercyRecomp/src/main/native/native_rom_origtier_final.cpp -- Clean native C++ wrestler_state_193_teeter_at_edge
void otf_wrestler_state_193_teeter_at_edge(P<void> arg0);
// func_800EBD2C: exe/WWFNoMercyRecomp/src/main/native/native_rom_final.cpp -- Native C++ fill_contact_list (match wrestler & prop contact list builder and sorter)
void rom_fill_contact_list(u32 self, u32 list);
// func_800EC484: exe/WWFNoMercyRecomp/src/main/native/native_teams.cpp -- target switch filtering teammates and eliminated slots migrated natively from mod/src/teams.c (replaces RECOMP_PATCH func_800EC484)
s32 teams_retarget(u32 self, u32 flags);
// func_800EC698: exe/WWFNoMercyRecomp/src/main/native/native_gameplay.cpp -- wrestler moveset entry start routing through qa_move_entry and movex_chain_pick natively (replaces mod/gen/patches.py func_800EC698)
void gameplay_wrestler_set_move(s32 arg0, s32 arg1, s32 arg2);
// func_800EC940: exe/WWFNoMercyRecomp/src/main/native/native_six_rw.cpp -- six-man entry forwarder calling rw_800EC940 natively
void six_fwd_800EC940(recomp_context* ctx);
// func_800EC990: exe/WWFNoMercyRecomp/src/main/native/native_six_rw.cpp -- six-man entry forwarder calling rw_800EC990 natively
void six_fwd_800EC990(recomp_context* ctx);
// func_800ECA54: exe/WWFNoMercyRecomp/src/main/native/native_rom_match.cpp -- Native C++ measure_move_reach_step (func_800ECA54)
s32 rom_measure_move_reach_step(s32 slot);
// func_800ECCF4: exe/WWFNoMercyRecomp/src/main/native/native_rom_menus.cpp -- Native C++ story_championship_percent_seen (func_800ECCF4)
s32 rom_story_championship_percent_seen(s32 arg0);
// func_800ECDCC: exe/WWFNoMercyRecomp/src/main/native/native_rom_menus.cpp -- Native C++ story_node_chapter (func_800ECDCC)
s32 rom_story_node_chapter(s32 arg0);
// func_800ED130: exe/WWFNoMercyRecomp/src/main/native/native_story.cpp -- Story Mode node setup, custom story cast init, removed-wrestler stand-ins, and slot resolution migrated natively from mod/src/story.c (replaces RECOMP_PATCH func_800ED130)
void story_set_node(s32 arg0);
// func_800EDCF4: exe/WWFNoMercyRecomp/src/main/native/native_six_rw.cpp -- six-man entry forwarder calling rw_800EDCF4 natively
void six_fwd_800EDCF4(recomp_context* ctx);
// func_800EDE48: exe/WWFNoMercyRecomp/src/main/native/native_six_rw.cpp -- six-man entry forwarder calling rw_800EDE48 natively
void six_fwd_800EDE48(recomp_context* ctx);
// func_800EE130: exe/WWFNoMercyRecomp/src/main/native/native_six_rw.cpp -- six-man entry forwarder calling rw_800EE130 natively
void six_fwd_800EE130(recomp_context* ctx);
// func_800EE1F0: exe/WWFNoMercyRecomp/src/main/native/native_story.cpp -- Story Mode post-match branch evaluation, custom story conditions/sets, and retry logic migrated natively from mod/src/story.c (replaces RECOMP_PATCH func_800EE1F0)
u32 story_branch(void);
// func_800EE3EC: exe/WWFNoMercyRecomp/src/main/native/native_bigshow.cpp -- Story Mode Royal Rumble entrant setup with Big Show and removed-Superstar stand-ins natively (replaces RECOMP_PATCH func_800EE3EC)
u32 bigshow_story_rumble(s32 arg0);
// func_800F03F0: exe/WWFNoMercyRecomp/src/main/native/native_ringstage.cpp -- CPU wrestler step calling ringstage AI think/after and mod CPU pre/post callbacks natively (replaces hooks_recomp.c + patches.py func_800F03F0)
void ringstage_cpu_step(s32 arg0);
// func_800F0748: exe/WWFNoMercyRecomp/src/main/native/native_rom_gfx_ui.cpp -- Native C++ draw_picture_script (func_800F0748)
void rom_draw_picture_script(P<P<s32>> arg0);
// func_800F6154: exe/WWFNoMercyRecomp/src/main/native/native_ringstage.cpp -- the CPU's back-to-the-ring: our own copy, not with his man up the aisle
s32 ringstage_ai_back_to_ring(void);
// func_800F8F48: exe/WWFNoMercyRecomp/src/main/native/native_rom_match.cpp -- Native C++ ai_choose_attack_kind_at_lying_target (func_800F8F48)
void rom_ai_choose_attack_kind_at_lying_target(void);
// func_80107AD0: exe/WWFNoMercyRecomp/src/main/native/native_rom_gfx_ui.cpp -- Native C++ draw_text_picture_fitted (func_80107AD0)
void rom_draw_text_picture_fitted(P<s32> arg0, P<void> arg1, s32 arg2, s32 arg3, s32 arg4, u32 arg5);
// func_8010958C: exe/WWFNoMercyRecomp/src/main/native/native_roster.cpp -- Superstar Select L/R page stepping across all roster_pages_n pages natively (replaces mod/gen/patches.py func_8010958C)
s32 roster_select_step_page(s32 arg0);
// func_80109954: exe/WWFNoMercyRecomp/src/main/native/native_photos.cpp -- CAW main preview resolves extended photo range and CI4/TLUT files natively (replaces mod/gen/patches.py func_80109954)
void photos_caw_main_preview(P<void> arg0);
// func_80109F88: exe/WWFNoMercyRecomp/src/main/native/native_entrance.cpp -- the entrance's next step picked and set up: our own copy, the video step's test answered through FULL SCREEN TITANTRONS, the close shot's byte from the arena's own table; the close shot in the full arena where it has a stage
s32 pick_entrance_step(s32 arg0, s32 arg1);
// func_8010A084: exe/WWFNoMercyRecomp/src/main/native/native_rom_match.cpp -- Native C++ ai_pick_taunt_stick_direction (func_8010A084)
void rom_ai_pick_taunt_stick_direction(void);
// func_8010A458: exe/WWFNoMercyRecomp/src/main/native/native_rom_origtier_final.cpp -- Clean native C++ reset_menu_state
void otf_reset_menu_state(void);
// func_8010A9E8: exe/WWFNoMercyRecomp/src/main/native/native_roster.cpp -- Superstar Select Random over roster_pages_n, roster_random_ord, and variant_random_pick natively (replaces mod/gen/patches.py func_8010A9E8)
s32 roster_select_random(void);
// func_8010B66C: exe/WWFNoMercyRecomp/src/main/native/native_roster.cpp -- Superstar Select back navigation reads roster_pages_tab natively (replaces mod/gen/patches.py func_8010B66C)
s32 roster_select_back(P<void> arg0);
// func_8010BF54: exe/WWFNoMercyRecomp/src/main/native/native_roster.cpp -- Superstar Select cursor movement and next-page wrap across all roster_pages_n pages natively (replaces mod/gen/patches.py func_8010BF54)
s32 roster_select_move_cursor(P<void> arg0, s32 arg1);
// func_8010C650: exe/WWFNoMercyRecomp/src/main/native/native_rom_origtier_final.cpp -- Clean native C++ count_pickable_on_select_page
s32 otf_count_pickable_on_select_page(s32 arg0);
// func_8010C998: exe/WWFNoMercyRecomp/src/main/native/native_media.cpp -- entrance video selection and frame stepping for stock, port, and folder Titantrons migrated natively from mod/src/media.c (replaces RECOMP_PATCH func_8010C998)
s32 media_video_select(s32 arg0);
// func_8010CC38: exe/WWFNoMercyRecomp/src/main/native/native_story.cpp -- Story Mode scene dialogue lookup with custom story variant and voice token expansion natively (replaces RECOMP_PATCH func_8010CC38)
s32 story_scene_text(s32 arg0);
// func_8010D1E0: exe/WWFNoMercyRecomp/src/main/native/native_story.cpp -- Story Mode scene op 0x7F conditions, variable sets, Titantron/announcer camera cuts migrated natively from mod/src/story.c (replaces RECOMP_PATCH func_8010D1E0)
s32 story_scene_cond(P<void> arg0);
// func_8010D44C: exe/WWFNoMercyRecomp/src/main/native/native_rom_menus.cpp -- Native C++ menu_back_action (func_8010D44C)
s32 rom_menu_back_action(P<void> arg0, P<void> arg1);
// func_8010DAF8: exe/WWFNoMercyRecomp/src/main/native/native_rom_menus.cpp -- Native C++ do_menu_action (func_8010DAF8)
s32 rom_do_menu_action(P<void> arg0, s32 arg1, s32 arg2);
// func_80110820: exe/WWFNoMercyRecomp/src/main/native/native_files.cpp -- ovl_b picture file ID check widened to 0x7FFF natively (replaces mod/gen/patches.py func_80110820)
s32 files_ovlb_pic_load(s32 arg0);
// func_80110B30: exe/WWFNoMercyRecomp/src/main/native/native_photos.cpp -- Edit slot preview resolves extended 100..255 photo CI4/TLUT files natively (replaces mod/gen/patches.py func_80110B30)
void photos_edit_slot_preview(P<void> arg0);
// func_80110D7C: exe/WWFNoMercyRecomp/src/main/native/native_ringstage.cpp -- a whipped man at a wall: our own copy, the door at the back of the stage opens only with someone else on the stage
s32 ringstage_running_wall_step(P<void> arg0, s32 arg1);
// func_80110FD0_ovl_c: exe/WWFNoMercyRecomp/src/main/native/native_roster.cpp -- Superstar Select initial page selection across all roster_pages_n pages natively (replaces mod/gen/patches.py func_80110FD0_ovl_c)
void roster_select_init_page(s32 arg0, s32 arg1);
// func_80111158: exe/WWFNoMercyRecomp/src/main/native/native_menu_loop.cpp -- menu main state loop reading roster_pages_tab, calling native sel_type_step, and running aki_quickmatch title hook natively (replaces mod/gen/patches.py func_80111158 and aki_quickmatch hook)
void menus_main_loop(void);
// func_801113B4: exe/WWFNoMercyRecomp/src/main/native/native_rom_gfx_ui.cpp -- Native C++ draw_intro_feature_picture (func_801113B4)
void rom_draw_intro_feature_picture(P<P<void>> arg0, s32 arg1, s32 arg2);
// func_801118E0: exe/WWFNoMercyRecomp/src/main/native/native_roster.cpp -- Superstar photo number kept unsigned 0..255 natively (replaces mod/gen/patches.py func_801118E0)
s32 roster_photo_clamp(s32 arg0, s32 arg1);
// func_80111FE0: exe/WWFNoMercyRecomp/src/main/native/native_rom_menus.cpp -- Native C++ sum_move_tally (func_80111FE0)
void rom_sum_move_tally(P<void> arg0, P<s32> arg1, P<s32> arg2);
void rom_sum_move_tally_native(P<void> arg0, s32& out_hits, s32& out_avg);
// func_80112B40: exe/WWFNoMercyRecomp/src/main/native/native_rom_gfx_ui.cpp -- Native C++ draw_intro_picture_echo (func_80112B40)
void rom_draw_intro_picture_echo(P<P<void>> arg0, P<void> arg1);
// func_80112C6C: exe/WWFNoMercyRecomp/src/main/native/native_rom_gfx_ui.cpp -- Native C++ write_record_stats_text (func_80112C6C)
s32 rom_write_record_stats_text(s32 arg0, P<void> arg1, s32 arg2);
// func_80113124: exe/WWFNoMercyRecomp/src/main/native/native_rom_gfx_ui.cpp -- Native C++ write_place_text (func_80113124)
s32 rom_write_place_text(s32 arg0, s32 arg1);
// func_801144EC: exe/WWFNoMercyRecomp/src/main/native/native_roster.cpp -- Superstar Select name panel treats extended ordinals 102+ as Superstars natively (replaces mod/gen/patches.py func_801144EC)
void roster_select_name_panel(P<s32> arg0, s32 arg1, s32 arg2);
// func_80114514: exe/WWFNoMercyRecomp/src/main/native/native_hooks.cpp -- match frame logic step calling arcade_match_step on every return natively (replaces RECOMP_HOOK_RETURN func_80114514)
void hooks_match_step(void);
// func_80114CBC: exe/WWFNoMercyRecomp/src/main/native/native_roster.cpp -- Story Mode HUD photo resolves unsigned 0..255 extended photo TEX files natively (replaces mod/gen/patches.py func_80114CBC)
void roster_story_hud_photo(P<P<s32>> arg0, s32 arg1);
// func_80114FBC: exe/WWFNoMercyRecomp/src/main/native/native_teams.cpp -- Superstar Select match mode panel routing through sv_panel_args and extended photo TEX files natively (replaces mod/gen/patches.py func_80114FBC)
void teams_draw_match_mode_panel(P<s32> arg0, s32 arg1, u32 arg2, u32 arg3, P<s32> arg4, P<s32> arg5, P<s32> arg6, P<void> arg7);
// func_80115000: exe/WWFNoMercyRecomp/src/main/native/native_ringstage.cpp -- area arrival setup reading native arena arrival spots and calling arcade_rr_match_setup natively (replaces hooks_recomp.c + patches.py func_80115000)
void ringstage_match_arrive(void);
// func_80116130: exe/WWFNoMercyRecomp/src/main/native/native_six_rw.cpp -- six-man entry forwarder calling rw_80116130 natively
void six_fwd_80116130(recomp_context* ctx);
// func_80116194: exe/WWFNoMercyRecomp/src/main/native/native_arena_copies.cpp -- the VS screen's venue pieces: our own copy, the pieces from the arena's own table
s32 vs_screen_pieces(P<P<s32>> arg0, s32 arg1, s32 arg2);
// func_801162C8: exe/WWFNoMercyRecomp/src/main/native/native_six_rw.cpp -- six-man entry forwarder calling rw_801162C8 natively
void six_fwd_801162C8(recomp_context* ctx);
// func_8011649C: exe/WWFNoMercyRecomp/src/main/native/native_arena_copies.cpp -- the VS card: our own copy, its venue values from the arena's own tables
void vs_screen_card(P<P<void>> arg0, s32 arg2, s32 arg3);
// func_801166B8: exe/WWFNoMercyRecomp/src/main/native/native_ringstage.cpp -- the count-out: our own copy, none past the old door line (as in the stage area)
s32 ringstage_count_out(s32 arg0);
// func_80116CC4: exe/WWFNoMercyRecomp/src/main/native/native_rom_menus.cpp -- Native C++ part_edit_page_run (func_80116CC4)
void rom_part_edit_page_run(P<void> arg0);
// func_80116CDC: exe/WWFNoMercyRecomp/src/main/native/native_story.cpp -- match end and count-out dispatcher routing count-outs through story_co_call natively (replaces mod/gen/patches.py func_80116CDC)
s32 story_count_out_check(s32 arg0);
// func_8011723C: exe/WWFNoMercyRecomp/src/main/native/native_rumble.cpp -- Royal Rumble and Survivor Series elimination check migrated natively from mod/src/logic.c and teams.c (replaces RECOMP_PATCH func_8011723C)
s32 rumble_elim_check(s32 arg0);
// func_80117438: exe/WWFNoMercyRecomp/src/main/native/native_six_rw.cpp -- six-man entry forwarder calling rw_80117438 natively
void six_fwd_80117438(recomp_context* ctx);
// func_8011851C: exe/WWFNoMercyRecomp/src/main/native/native_rom_gfx_ui.cpp -- Native C++ draw_header_picture (func_8011851C)
void rom_draw_header_picture(P<P<s32>> arg0, u32 arg1, u32 arg2, s32 arg3);
// func_80118A20: exe/WWFNoMercyRecomp/src/main/native/native_six_rw.cpp -- six-man entry forwarder calling rw_80118A20 natively
void six_fwd_80118A20(recomp_context* ctx);
// func_80118C2C: exe/WWFNoMercyRecomp/src/main/native/native_rom_gfx_ui.cpp -- Native C++ slide_intro_layer (func_80118C2C)
void rom_slide_intro_layer(P<void> arg0, s32 arg1);
// func_80118DC0: exe/WWFNoMercyRecomp/src/main/native/native_rom_gfx_ui.cpp -- Native C++ time_in_window (func_80118DC0)
s32 rom_time_in_window(P<void> arg0, s32 arg1, s32 arg2, s32 arg3, s32 arg4);
// func_801190D4: exe/WWFNoMercyRecomp/src/main/native/native_rom_gfx_ui.cpp -- Native C++ animate_intro_layers (func_801190D4)
void rom_animate_intro_layers(s32 arg0);
// func_8011929C: exe/WWFNoMercyRecomp/src/main/native/native_rom_origtier_final.cpp -- Clean native C++ stables_name_page_enter
void otf_stables_name_page_enter(s32 arg0);
// func_80119658: exe/WWFNoMercyRecomp/src/main/native/native_rom_origtier_final.cpp -- Clean native C++ stables_name_page_run
void otf_stables_name_page_run(P<void> arg0);
// func_801196E8: exe/WWFNoMercyRecomp/src/main/native/native_rom_gfx_ui.cpp -- Native C++ draw_card_page_panel (func_801196E8)
void rom_draw_card_page_panel(P<P<void>> arg0);
// func_801199F0: exe/WWFNoMercyRecomp/src/main/native/native_rumble.cpp -- Royal Rumble next-entrant slot manager honoring arcade/F2 clock and player slot holds natively (replaces RECOMP_PATCH func_801199F0)
s32 rumble_next_entrant(s32 arg0);
// func_80119A60: exe/WWFNoMercyRecomp/src/main/native/native_roster.cpp -- CAW photo grid resolves extended 100..255 photo CI4/TLUT files natively (replaces mod/gen/patches.py func_80119A60)
s32 roster_caw_photo_grid(s32 arg0, s32 arg1, s32 arg2);
// func_80119C28: exe/WWFNoMercyRecomp/src/main/native/native_six_rw.cpp -- six-man entry forwarder calling rw_80119C28 natively
void six_fwd_80119C28(recomp_context* ctx);
// func_80119CB8: exe/WWFNoMercyRecomp/src/main/native/native_roster.cpp -- CAW photo preview resolves extended 100..255 photo CI4/TLUT files natively (replaces mod/gen/patches.py func_80119CB8)
void roster_caw_photo_preview(s32 arg0, s32 arg1, s32 arg2);
// func_8011A250: exe/WWFNoMercyRecomp/src/main/native/native_roster.cpp -- Survival result screen resolves unsigned 0..255 extended photo TEX files natively (replaces mod/gen/patches.py func_8011A250)
void roster_survival_result_photo(P<P<void>> arg0);
// func_8011B47C: exe/WWFNoMercyRecomp/src/main/native/native_rom_menus.cpp -- Native C++ place_menu_actor (func_8011B47C)
void rom_place_menu_actor(s32 arg0);
// func_8011B5B0: exe/WWFNoMercyRecomp/src/main/native/native_rom_origtier_final.cpp -- Clean native C++ wrestler_state_13_15_slam_man_into_prop
void otf_wrestler_state_13_15_slam_man_into_prop(P<void> arg0);
// func_8011B9E8_ovl_c: exe/WWFNoMercyRecomp/src/main/native/native_rom_menus.cpp -- Native C++ update_menu_actor (func_8011B9E8_ovl_c)
void rom_update_menu_actor(s32 arg0, s32 arg1, s32 arg2);
// func_8011C1C8: exe/WWFNoMercyRecomp/src/main/native/native_rom_match.cpp -- Native C++ directions_to_men_along_side (func_8011C1C8)
s32 rom_directions_to_men_along_side(P<void> arg0, P<void> arg1);
// func_8011CE80: exe/WWFNoMercyRecomp/src/main/native/native_rom_gfx_ui.cpp -- Native C++ draw_menu_picture_in_span (func_8011CE80)
s32 rom_draw_menu_picture_in_span(P<P<s32>> arg0, P<void> arg1, s32 arg2, s32 arg3, s32 arg4, s32 arg5);
// func_8011D2F8: exe/WWFNoMercyRecomp/src/main/native/native_arena_copies.cpp -- the entrance close shots' effect sets: our own copy, the sets from the arena's own table
void entrance_effect_sets(s32 arg0, s32 arg1, s32 arg2);
// func_8011D734: exe/WWFNoMercyRecomp/src/main/native/native_rom_match.cpp -- Native C++ place_effect_records (func_8011D734)
void rom_place_effect_records(f32 arg0, f32 arg1, f32 arg2);
// func_8011DCC4: exe/WWFNoMercyRecomp/src/main/native/native_photos.cpp -- VS screen portrait and name panel resolving unsigned 0..255 extended photo TEX files and expanded Superstar check natively (replaces mod/gen/patches.py func_8011DCC4)
void photos_vs_screen_panel(u32 arg0, u32 arg1, s32 arg2, s32 arg3);
// func_8011E2B4: exe/WWFNoMercyRecomp/src/main/native/native_rom_gfx_ui.cpp -- Native C++ draw_scroll_bar (func_8011E2B4)
void rom_draw_scroll_bar(P<P<void>> arg0, s32 arg1, s32 arg2, s32 arg3, P<void> arg4, P<void> arg5);
// func_8011E748: exe/WWFNoMercyRecomp/src/main/native/native_rom_origtier_final.cpp -- Clean native C++ wrestler_state_110_go_through_ropes
void otf_wrestler_state_110_go_through_ropes(P<void> arg0, s32 arg3);
// func_8011EBC0: exe/WWFNoMercyRecomp/src/main/native/native_rom_origtier_final.cpp -- Clean native C++ wrestler_state_111_climb_into_ring
void otf_wrestler_state_111_climb_into_ring(s32 arg0, s32 arg3);
// func_8011F40C: exe/WWFNoMercyRecomp/src/main/native/native_rom_final.cpp -- Native C++ ovl_d page 2 CAW/Edit Superstar Select run handler
void rom_ovl_d_superstar_select_run(u32 page);
// func_8011F4AC: exe/WWFNoMercyRecomp/src/main/native/native_rom_origtier_final.cpp -- Clean native C++ draw_select_page_name
void otf_draw_select_page_name(P<s32> arg0, P<void> arg1, s32 arg3, s32 arg4, s32 arg5);
// func_8011FDE8: exe/WWFNoMercyRecomp/src/main/native/native_rom_origtier_final.cpp -- Clean native C++ wrestler_state_154_155_through_ropes_running
void otf_wrestler_state_154_155_through_ropes_running(P<void> arg0);
// func_80120A74: exe/WWFNoMercyRecomp/src/main/native/native_roster.cpp -- Page Editor Superstar swap and compact over roster_pages_tab natively (replaces mod/gen/patches.py func_80120A74)
void roster_page_editor_swap(P<void> arg0);
// func_80120D98_ovl_c: exe/WWFNoMercyRecomp/src/main/native/native_rom_origtier_final.cpp -- Clean native C++ draw_select_superstar_card_ovl_c
void otf_draw_select_superstar_card_ovl_c(P<s32> arg0, P<void> arg1, s32 arg2, s32 arg3, s32 arg4);
// func_801213A0: exe/WWFNoMercyRecomp/src/main/native/native_rom_origtier_final.cpp -- Clean native C++ select_pick_rename_stable
s32 otf_select_pick_rename_stable(P<void> arg0);
// func_801214C8: exe/WWFNoMercyRecomp/src/main/native/native_roster.cpp -- Page Editor page list builder reads roster_pages_tab natively (replaces mod/gen/patches.py func_801214C8)
s32 roster_page_editor_build(P<void> arg0, s32 arg1, s32 arg2);
// func_80121BA0: exe/WWFNoMercyRecomp/src/main/native/native_rom_gfx_ui.cpp -- Native C++ draw_keyboard_panel_row (func_80121BA0)
void rom_draw_keyboard_panel_row(P<P<void>> arg0, P<void> arg1);
// func_801221C4: exe/WWFNoMercyRecomp/src/main/native/native_rom_origtier_final.cpp -- Clean native C++ make_select_box_title
void otf_make_select_box_title(s32 arg0, s32 arg1, s32 arg2, s32 arg3);
// func_80122660: exe/WWFNoMercyRecomp/src/main/native/native_roster.cpp -- edit screen photo grid tile resolves unsigned 0..255 extended photo CI4/TLUT files natively (replaces mod/gen/patches.py func_80122660)
void roster_edit_photo_tile(s32 arg0, s32 arg1, s32 arg2, s32 arg3, u8 arg4, s32 arg5);
// func_80122C40: exe/WWFNoMercyRecomp/src/main/native/native_roster.cpp -- edit screen large photo preview resolves unsigned 0..255 extended photo CI4/TLUT files natively (replaces mod/gen/patches.py func_80122C40)
void roster_edit_photo_big(s32 arg0, s32 arg1, s32 arg2, s32 arg3, s32 arg4, u8 arg5);
// func_80123588: exe/WWFNoMercyRecomp/src/main/native/native_photos.cpp -- Championship panel resolves unsigned 0..255 extended photo TEX files natively (replaces mod/gen/patches.py func_80123588)
void photos_championship_panel(P<s32> arg0, P<void> arg1, s32 arg2);
// func_801256FC: exe/WWFNoMercyRecomp/src/main/native/native_rom_menus.cpp -- Native C++ copy_superstar_costume (func_801256FC)
void rom_copy_superstar_costume(s32 arg0, s32 arg1, s32 arg2, s32 arg3, P<void> arg4);
// func_80126124: exe/WWFNoMercyRecomp/src/main/native/native_rom_gfx_ui.cpp -- Native C++ draw_bracket_entrant_plate (func_80126124)
void rom_draw_bracket_entrant_plate(P<s32> arg0, P<void> arg1, P<void> arg2, s32 arg3, u32 arg4);
// func_8012BBB0: exe/WWFNoMercyRecomp/src/main/native/native_photos.cpp -- Match card row resolves unsigned 0..255 extended photo TEX files natively (replaces mod/gen/patches.py func_8012BBB0)
void photos_match_card_row(P<P<s32>> arg0, P<void> arg1, P<void> arg2, s32 arg3);
// func_8012CB8C: exe/WWFNoMercyRecomp/src/main/native/native_rom_origtier_final.cpp -- Clean native C++ push_out_of_walls_worker
s32 otf_push_out_of_walls_worker(P<void> arg0, s32 arg1, s32 arg2, f32 arg3, P<void> arg4, s32 arg5, s32 arg6, u16 arg7, s32 arg8, s32 arg9);
// func_8012D2EC: exe/WWFNoMercyRecomp/src/main/native/native_rom_origtier_final.cpp -- Clean native C++ open_main_menu_page
void otf_open_main_menu_page(s32 arg0);
// func_8012D58C: exe/WWFNoMercyRecomp/src/main/native/native_rom_origtier_final.cpp -- Clean native C++ find_wall_at_body_offset
s32 otf_find_wall_at_body_offset(P<void> arg0, s32 arg1);
// func_8012D82C: exe/WWFNoMercyRecomp/src/main/native/native_arena_walls.cpp -- the CPU's look ahead: our own copy, row 0 of its table the arena's look list in play
s32 walls_look_ahead(P<void> arg0, s32 arg1, P<f32> arg2, P<s32> arg3);
// func_8012DCC0: exe/WWFNoMercyRecomp/src/main/native/native_rom_origtier_final.cpp -- Clean native C++ relink_walls_for_broken_object
void otf_relink_walls_for_broken_object(u32 arg0);
// func_8012DDD8: exe/WWFNoMercyRecomp/src/main/native/native_arena_walls.cpp -- the floor zone under a point: our own copy, row 0 of its table the arena's floor zones in play
f32 floor_zone_at(f32 arg0, f32 arg1, P<s32> arg2);
// func_8012F9CC: exe/WWFNoMercyRecomp/src/main/native/native_ringstage.cpp -- a man's pose: our own copy, lifted by the ground under him (y stays the game's 0 / 90) -- the ring and stage one area
void ringstage_pose(P<void> arg0, s32 arg1, s32 arg2);
// func_8012FEDC: exe/WWFNoMercyRecomp/src/main/native/native_six_rw.cpp -- six-man entry forwarder calling rw_8012FEDC natively
void six_fwd_8012FEDC(void);
// func_80130878: exe/WWFNoMercyRecomp/src/main/native/native_movex.cpp -- wrestler move animation file resolver for custom/library moves natively (replaces RECOMP_PATCH func_80130878)
s32 movex_anim(P<void> arg0, s32 arg1);
// func_801308FC: exe/WWFNoMercyRecomp/src/main/native/native_six_rw.cpp -- six-man entry forwarder calling rw_801308FC natively
void six_fwd_801308FC(void);
// func_8013092C: exe/WWFNoMercyRecomp/src/main/native/native_six_rw.cpp -- six-man entry forwarder calling rw_8013092C natively
void six_fwd_8013092C(void);
// func_80130DF0: exe/WWFNoMercyRecomp/src/main/native/native_rom_gfx_ui.cpp -- Native C++ format_money (func_80130DF0)
u32 rom_format_money(s32 arg0, u32 arg1);
// func_8013140C: exe/WWFNoMercyRecomp/src/main/native/native_ringstage.cpp -- the replay's pose: our own copy, the recorded place lifted the same way
void ringstage_replay_pose(void);
// func_80131860: exe/WWFNoMercyRecomp/src/main/native/native_rom_match.cpp -- Native C++ step_team_slot (func_80131860)
s32 rom_step_team_slot(s32 arg0, s32 arg1, s32 arg2, s32 arg3);
// func_8013486C: exe/WWFNoMercyRecomp/src/main/native/native_roster.cpp -- Royal Rumble entrant field fill across all roster_pages_n pages with stall termination natively (replaces mod/gen/patches.py func_8013486C)
void roster_rumble_fill_field(void);
// func_80134C74: exe/WWFNoMercyRecomp/src/main/native/native_rom_menus.cpp -- Native C++ build_hundred_opponent_list (func_80134C74)
void rom_build_hundred_opponent_list(void);
// func_80136244: exe/WWFNoMercyRecomp/src/main/native/native_rom_origtier_final.cpp -- Clean native C++ select_page_name_of_superstar
P<void> otf_select_page_name_of_superstar(s32 arg0);
// func_801366E4: exe/WWFNoMercyRecomp/src/main/native/native_rom_menus.cpp -- Native C++ import_gb_superstar_as_c00 (func_801366E4)
void rom_import_gb_superstar_as_c00(P<void> arg0, s32 arg1, P<void> arg2);
// func_8013697C: exe/WWFNoMercyRecomp/src/main/native/native_rom_match.cpp -- Native C++ fill_extra_slots_with_allies (func_8013697C)
void rom_fill_extra_slots_with_allies(void);
// func_801371EC: exe/WWFNoMercyRecomp/src/main/native/native_rom_origtier_final.cpp -- Clean native C++ select_page_has_pick
s32 otf_select_page_has_pick(s32 arg0);
// func_80137318: exe/WWFNoMercyRecomp/src/main/native/native_rom_origtier_final.cpp -- Clean native C++ offered_index_on_page
s32 otf_offered_index_on_page(s32 arg0, s32 arg1);
// func_801378B8: exe/WWFNoMercyRecomp/src/main/native/native_roster.cpp -- Superstar Select page list popup across all roster_pages_n pages natively (replaces mod/gen/patches.py func_801378B8)
void roster_select_page_list(s32 arg0);
// func_8013843C: exe/WWFNoMercyRecomp/src/main/native/native_rom_match.cpp -- Native C++ simulate_match_result (func_8013843C)
s32 rom_simulate_match_result(void);
// func_80139D80: exe/WWFNoMercyRecomp/src/main/native/native_rom_origtier_final.cpp -- Clean native C++ dive_lands_on_table_top
s32 otf_dive_lands_on_table_top(P<void> arg0, P<void> arg1);
// func_8013B24C: exe/WWFNoMercyRecomp/src/main/native/native_rom_menus.cpp -- Native C++ after_match_next_screen (func_8013B24C)
s32 rom_after_match_next_screen(s32 arg0, s32 arg1, s32 arg2, s32 arg3, s32 arg4);
// func_8013C5B0: exe/WWFNoMercyRecomp/src/main/native/native_roster.cpp -- Superstars stats list collected across all roster_pages_n pages natively (replaces mod/gen/patches.py func_8013C5B0)
s32 roster_superstars_list(s32 arg0);
// func_8013CBAC: exe/WWFNoMercyRecomp/src/main/native/native_hooks.cpp -- match moveset unpacker calling roster_match_moves_pre/post around proved body natively (replaces RECOMP_HOOK/RETURN func_8013CBAC)
void hooks_match_moves_unpack(s32 arg0, s32 arg1, P<void> arg2);
// func_8013F820: exe/WWFNoMercyRecomp/src/main/native/native_six_rw.cpp -- six-man entry forwarder calling rw_8013F820 natively
void six_fwd_8013F820(recomp_context* ctx);
// func_8013FEF4: exe/WWFNoMercyRecomp/src/main/native/native_gameplay.cpp -- FAST GET UP knockdown animation override natively (replaces RECOMP_PATCH func_8013FEF4)
s32 gameplay_knocked_down_animation(P<void> arg0);
// func_80140400: exe/WWFNoMercyRecomp/src/main/native/native_rom_gfx_ui.cpp -- Native C++ step_results_table_reveal (func_80140400)
s32 rom_step_results_table_reveal(s32 arg0);
// func_801405C8: exe/WWFNoMercyRecomp/src/main/native/native_rom_menus.cpp -- Native C++ restore_editor_parts (func_801405C8)
void rom_restore_editor_parts(s32 arg0, s32 arg1, s32 arg2, s32 arg3);
// func_80140694: exe/WWFNoMercyRecomp/src/main/native/native_rom_match.cpp -- Native C++ give_wrestler_object (func_80140694)
s32 rom_give_wrestler_object(P<void> arg0, s32 arg1);
// func_80140FD4: exe/WWFNoMercyRecomp/src/main/native/native_rom_origtier_final.cpp -- Clean native C++ collide_object_with_walls
void otf_collide_object_with_walls(s32 arg0, s32 arg1);
// func_80141508: exe/WWFNoMercyRecomp/src/main/native/native_ringstage.cpp -- a thrown object: our own copy, its height against the man's real height (his lift)
s32 ringstage_thrown_object_hits(s32 arg0);
// func_80141F58: exe/WWFNoMercyRecomp/src/main/native/native_rom_gfx_ui.cpp -- Native C++ palette_to_alpha_mask (func_80141F58)
s32 rom_palette_to_alpha_mask(P<void> arg0, s32 arg1);
// func_80142B28: exe/WWFNoMercyRecomp/src/main/native/native_ringstage.cpp -- a weapon in reach: our own copy, its height against the man's real height (his lift)
s32 ringstage_weapon_pull(P<void> arg0);
// func_80142CB4: exe/WWFNoMercyRecomp/src/main/native/native_rom_match.cpp -- Native C++ list_objects_by_distance (func_80142CB4)
void rom_list_objects_by_distance(s32 arg0, P<void> arg1);
// func_80143EF0: exe/WWFNoMercyRecomp/src/main/native/native_rom_gfx_ui.cpp -- Native C++ build_symbol_text (func_80143EF0)
void rom_build_symbol_text(P<void> arg0, s32 arg3);
// recomp_entrypoint: exe/WWFNoMercyRecomp/src/main/native/native_rom_os.cpp -- Native C++ ROM boot entrypoint (BSS clear & jump to 0x80000460)
void rom_recomp_entrypoint(recomp_context* ctx);
// rw_80117438: exe/WWFNoMercyRecomp/src/main/native/native_six_rw.cpp -- six-man match result decision for up to 32 slots ported natively (0-diff over 200k fuzz tests)
s32 six_rw_80117438(s32 arg0, s32 arg1);
// rw_80119C28: exe/WWFNoMercyRecomp/src/main/native/native_six_rw.cpp -- six-man winner-to-show selection for up to 32 slots ported natively
s32 six_rw_80119C28(void);
// rw_cam_view_a1: exe/WWFNoMercyRecomp/src/main/native/native_six_rw.cpp -- six-man wide camera view mask stub (a1) ported natively
void six_rw_cam_view_a1(recomp_context* ctx);
// rw_cam_view_s5: exe/WWFNoMercyRecomp/src/main/native/native_six_rw.cpp -- six-man wide camera view mask stub (s5) ported natively
void six_rw_cam_view_s5(recomp_context* ctx);
// rw_colrec_fill_s: exe/WWFNoMercyRecomp/src/main/native/native_six_rw.cpp -- six-man results table column record fill stub ported natively
void six_rw_colrec_fill_s(recomp_context* ctx);
// rw_contacts_s0: exe/WWFNoMercyRecomp/src/main/native/native_six_rw.cpp -- six-man contact list pointer stub ported natively
void six_rw_contacts_s0(recomp_context* ctx);
// rw_dlbase_s2: exe/WWFNoMercyRecomp/src/main/native/native_six_rw.cpp -- six-man display list base register stub ported natively
void six_rw_dlbase_s2(recomp_context* ctx);
// rw_namebuf_s1: exe/WWFNoMercyRecomp/src/main/native/native_six_rw.cpp -- six-man HUD name buffer address stub ported natively
u32 six_rw_namebuf_addr(void);
void six_rw_namebuf_s1(recomp_context* ctx);
// rw_prop_append: exe/WWFNoMercyRecomp/src/main/native/native_six_rw.cpp -- six-man capped prop append stub ported natively
void six_rw_prop_append(recomp_context* ctx);
// rw_run_overlay: exe/WWFNoMercyRecomp/src/main/native/native_six_rw.cpp -- six-man overlay runner setting main-thread wrestler count ported natively
void six_rw_run_overlay(recomp_context* ctx);
void six_rw_run_overlay(recomp_context* ctx, s32 arg0);
// rw_tl_call: exe/WWFNoMercyRecomp/src/main/native/native_teams.cpp -- action target list filtering teammates in N-on-N team matches migrated natively from mod/src/teams.c (replaces RECOMP_PATCH rw_tl_call)
void teams_target_list(u32 w, s32 arg1, u32 kind, u32 list);
// rw_wrap_s1_v0: exe/WWFNoMercyRecomp/src/main/native/native_six_rw.cpp -- six-man round-robin wrap stub ported natively
void six_rw_wrap_s1_v0(recomp_context* ctx);
// func_8000073C: exe/WWFNoMercyRecomp/src/main/native/native_hooks.cpp -- overlay loader calling proved original then arcade_overlay_loaded natively (replaces RECOMP_HOOK_RETURN func_8000073C)
void hooks_load_overlay(s32 rom_start, s32 rom_end, s32 ram_start, s32 arg3, s32 arg4, s32 arg5, s32 arg6, s32 bss_start, s32 bss_end);
// func_800012B0: exe/WWFNoMercyRecomp/src/main/native/native_hooks.cpp -- frame task submit calling arcade_frame, aki_camera, aki_cheats, aki_quickmatch and proved original natively (replaces RECOMP_HOOK func_800012B0)
void hooks_frame_submit(P<void> task);
// func_80002730: exe/WWFNoMercyRecomp/src/main/native/native_hooks.cpp -- graphics frame pass queue calling arcade_frame_take_pre, proved original, and hd_frame_done natively (replaces RECOMP_HOOK/RETURN func_80002730)
void hooks_frame_take(s32 frame_index);
// func_800037BC: exe/WWFNoMercyRecomp/src/main/native/native_hooks.cpp -- music stop / fade-out calling tron music stop callback and proved original natively (replaces RECOMP_HOOK func_800037BC)
void hooks_music_stop(s32 frames);
// func_80005EFC: exe/WWFNoMercyRecomp/src/main/native/native_hooks.cpp -- menu moveset unpacker calling roster_moves_pre/post and proved original natively (replaces RECOMP_HOOK/RETURN func_80005EFC)
void hooks_roster_unpack(s32 moves, s32 slots, s32 abilities, s32 abilities_out);
// func_800DD5A4: exe/WWFNoMercyRecomp/src/main/native/native_hooks.cpp -- menu sprite request calling qa sprite request observer and proved original natively (replaces RECOMP_HOOK func_800DD5A4)
s32 hooks_sprite_request(s32 text, s32 x, s32 y, s32 key, s32 flags);
// func_800DEDE0: exe/WWFNoMercyRecomp/src/main/native/native_hooks.cpp -- match HUD panel update calling proved original then arcade_rr_hud natively (replaces RECOMP_HOOK_RETURN func_800DEDE0)
void hooks_update_hud(void);
// func_800E299C: exe/WWFNoMercyRecomp/src/main/native/native_hooks.cpp -- save costume record packer calling bigshow_pack_pre/post and proved original natively (replaces RECOMP_HOOK/RETURN func_800E299C)
void hooks_pack_record(s32 destination, s32 record);
// func_800E2AC0: exe/WWFNoMercyRecomp/src/main/native/native_hooks.cpp -- save moveset packer calling bigshow_pack_pre/post and proved original natively (replaces RECOMP_HOOK/RETURN func_800E2AC0)
void hooks_pack_moves(s32 destination, s32 moveset);
// func_800E2B44: exe/WWFNoMercyRecomp/src/main/native/native_hooks.cpp -- rules preset loader calling Survivor Series and Rumble defaults callbacks and proved original natively (replaces RECOMP_HOOK/RETURN func_800E2B44)
void hooks_load_rules_preset(s32 preset, s32 rows);
// func_800E8A14: exe/WWFNoMercyRecomp/src/main/native/native_hooks.cpp -- story page wait calling arcade abbreviated-menu auto-confirm and proved original natively (replaces RECOMP_HOOK func_800E8A14)
s32 hooks_page_wait(s32 page);
// func_800EBF70: exe/WWFNoMercyRecomp/src/main/native/native_hooks.cpp -- Story Mode belt rival lookup updating bigshow_story_tables and calling proved original natively (replaces RECOMP_HOOK func_800EBF70)
u32 hooks_story_rival(s32 belt);
// func_800EC268: exe/WWFNoMercyRecomp/src/main/native/native_hooks.cpp -- Story Mode random pick updating bigshow_story_tables and calling proved original natively (replaces RECOMP_HOOK func_800EC268)
u32 hooks_story_pick(s32 code);
// func_800EC554: exe/WWFNoMercyRecomp/src/main/native/native_hooks.cpp -- Story Mode part slot assignment updating bigshow_story_tables and calling proved original natively (replaces RECOMP_HOOK func_800EC554)
void hooks_story_part(s32 part, s32 slot);
// func_800EF478: exe/WWFNoMercyRecomp/src/main/native/native_hooks.cpp -- attract demo setup calling proved original then arcade_demo_setup_done, qa_demo_flags, and aki_quickmatch venue override natively (replaces RECOMP_HOOK_RETURN func_800EF478)
s32 hooks_demo_setup(s32 demo);
// func_80106AB0: exe/WWFNoMercyRecomp/src/main/native/native_hooks.cpp -- intro frame handler calling aki_quickmatch intro skip and proved original natively (replaces aki_quickmatch hook on func_80106AB0)
s32 hooks_intro_frame(void);
// func_801079B4: exe/WWFNoMercyRecomp/src/main/native/native_hooks.cpp -- menu row per-frame update calling arcade_row_update/done around proved original natively (replaces RECOMP_HOOK/RETURN func_801079B4)
void hooks_update_menu_row(P<void> row, s32 flags, P<void> place, f32 scale, P<void> style);
// func_8010CE74: exe/WWFNoMercyRecomp/src/main/native/native_hooks.cpp -- menu Start skip-ahead calling arcade_number_setup then proved original natively (replaces RECOMP_HOOK func_8010CE74)
s32 hooks_pages_skip(P<void> record, s32 action);
// func_8010DD38: exe/WWFNoMercyRecomp/src/main/native/native_hooks.cpp -- pending scene builder with 100% native invalid-scene >= 25 guard calling proved original (replaces RECOMP_HOOK func_8010DD38)
void hooks_scene_request(s32 keep_hidden);
// func_8010F0A8: exe/WWFNoMercyRecomp/src/main/native/native_hooks.cpp -- menu action interpreter calling proved original then arcade_menu_action_done natively (replaces RECOMP_HOOK/RETURN func_8010F0A8)
s32 hooks_menu_action(s32 action, s32 record, s32 item);
// func_80113E30: exe/WWFNoMercyRecomp/src/main/native/native_hooks.cpp -- match memory setup calling proved original then match_slots_on_memory and aki_quickmatch demo length override natively (replaces RECOMP_HOOK_RETURN func_80113E30)
void hooks_match_memory_setup(s32 again);
// func_80117714: exe/WWFNoMercyRecomp/src/main/native/native_hooks.cpp -- menu text request drawer calling qa_sprite_draw observer then proved original natively (replaces RECOMP_HOOK func_80117714)
void hooks_sprite_draw(P<P<void>> display_list, P<void> request, s32 level, s32 flags);
// func_80117A84: exe/WWFNoMercyRecomp/src/main/native/native_hooks.cpp -- menu text queue drawer calling arcade_menu_sprites then proved original natively (replaces RECOMP_HOOK func_80117A84)
void hooks_menu_sprites(s32 display_list, s32 fade);
// func_8011D400: exe/WWFNoMercyRecomp/src/main/native/native_hooks.cpp -- Rumble entrance manager calling ring_void_guard and arcade_rr_frame then proved original natively (replaces RECOMP_HOOK func_8011D400)
void hooks_rumble_frame(void);
// func_8011E488: exe/WWFNoMercyRecomp/src/main/native/native_hooks.cpp -- menu video preview calling media_video_picked then proved original natively (replaces RECOMP_HOOK func_8011E488)
void hooks_menu_video(s32 video);
// func_8012E934: exe/WWFNoMercyRecomp/src/main/native/native_hooks.cpp -- Rumble NUMBER page setup calling arcade_number_setup/done around proved original natively (replaces RECOMP_HOOK/RETURN func_8012E934)
s32 hooks_number_setup(void);
// func_8012E9F0: exe/WWFNoMercyRecomp/src/main/native/native_hooks.cpp -- Rumble NUMBER page confirm calling proved original then arcade_number_confirm_done natively (replaces RECOMP_HOOK_RETURN func_8012E9F0)
s32 hooks_number_confirm(void);
// func_80134140: exe/WWFNoMercyRecomp/src/main/native/native_hooks.cpp -- match type rules apply calling survivor_rules_apply_pre, proved original, and rules preset post natively (replaces RECOMP_HOOK/RETURN func_80134140)
void hooks_rules_apply(s32 apply);
// func_80136784: exe/WWFNoMercyRecomp/src/main/native/native_hooks.cpp -- match setup from menu picks calling arcade_rr_finalize_pre/post around proved original natively (replaces RECOMP_HOOK/RETURN func_80136784)
s32 hooks_match_finalize(s32 keep_slots);
// func_80136CC8: exe/WWFNoMercyRecomp/src/main/native/native_hooks.cpp -- match records builder calling proved original then match_slots_on_records_cb natively (replaces RECOMP_HOOK_RETURN func_80136CC8)
void hooks_build_match_records(void);
// Wave 1 native hook originals (native_rom_hook_orig_core.cpp + native_rom_hook_orig_match.cpp)
s32 orig_superstar_move_query(s32 id, s32 index);
void orig_play_crowd_cue(s32 cue);
void orig_build_ring_side_ropes(s32 side, s32 colour);
void orig_show_rope_break_message(void);
void orig_show_hud_message_801448E4(void);
void orig_start_save_screen(s32 what, s32 kind);
s32 orig_slots_in_play_mask(void);
void orig_ai_plan_0_choose(void);
u32 orig_move_menu_cursor(P<void> menu, s32 direction);
void orig_put_scene_slot_on_mark(s32 slot, s32 mark);
s32 orig_set_scene_stage(s32 scene);
s32 orig_path_point(s32 path, s32 point);
void orig_reset_scene_state(void);
void orig_award_move_spirit(P<void> attacker, P<void> man, P<void> holder);
void orig_add_to_spirit(P<void> wrestler, s32 amount);
s32 orig_camera_framing_mask(s32 arg0);
void orig_camera_framing_set_a0(recomp_context* ctx, s32 arg0);
void orig_camera_framing_set_a3(recomp_context* ctx, s32 arg0);
void orig_func_8001B08C(s32 arg0);
void orig_func_8001B0B8(void);
void orig_func_8001B220(s32 arg0);
void orig_func_8001B3E4(s32 arg0);
void orig_func_8001F088(void);
s32 orig_func_8013FEF4(P<void> arg0);
void orig_load_overlay(s32 rom_start, s32 rom_end, s32 ram_start, s32 arg3, s32 arg4, s32 arg5, s32 arg6, s32 bss_start, s32 bss_end);
void orig_wait_framebuffer_free(P<void> task);
void orig_queue_frame_draw_passes(s32 frame_index);
void orig_stop_music(s32 frames);
void orig_unpack_moveset(s32 moves, s32 slots, s32 abilities, s32 abilities_out);
s32 orig_request_text_item(s32 text, s32 x, s32 y, s32 key, s32 flags);
void orig_pack_costume_for_save(s32 destination, s32 record);
void orig_copy_moveset_to_save(s32 destination, s32 moveset);
void orig_load_rules_preset(s32 preset, s32 rows);
s32 orig_show_message_and_read_answer(s32 page);
u32 orig_pick_belt_challenger(s32 belt);
u32 orig_pick_free_story_superstar(s32 code);
void orig_build_pending_scene_stage(s32 keep_hidden);
s32 orig_run_menu_action(s32 action, s32 record, s32 item);
s32 orig_set_up_number_page(void);
s32 orig_confirm_number_page(void);
void orig_apply_match_type_rules(s32 apply);
// Wave 2A native hook originals (native_rom_hook_orig_arena/menus/states.cpp)
void orig_show_arena(s32 shown);
void orig_draw_arena_light_flares(void);
void orig_build_menu_rows(void);
void orig_play_entrance_music(void);
s32 orig_confirm_match_setup_item(P<void> record, s32 pressed);
s32 orig_confirm_menu_item(s32 arg0, P<void> menu_row);
void orig_unpack_match_movesets(void);
f32 orig_floor_height_under_wrestler(s32 slot);
void orig_init_exhibition_page(void);
void orig_set_match_type_from_row(void);
void orig_wrestler_state_147_tagged_in_at_corner(P<void> step);
void orig_wrestler_state_114_outside_dive(P<void> step, s32 radius);
void orig_wrestler_state_113_dive_over_ropes(P<void> step, s32 radius);
s32 orig_start_area_change_any_count(P<void> wrestler, s32 partner);
void orig_func_8001CD34(void);
void orig_func_8001D354(void);
void orig_func_8001D4D4(s32 arg0);
void orig_func_80020940(void);
void orig_func_8002173C(s32 arg0);
void orig_cast_story_part(s32 part, s32 slot);
void orig_draw_text_request(P<P<void>> display_list, P<void> request, s32 level, s32 flags);
void orig_draw_menu_text_queue(s32 display_list, s32 fade);
void orig_start_run_ins_and_rumble_entrances(void);
s32 orig_set_up_match_from_picks(s32 keep_slots);
void orig_build_match_records(void);
// Wave 2B native hook originals (native_rom_hook_orig_demo/ring/rows/hud.cpp)
void orig_draw_menu_row(s32 display_list, P<void> row, s32 arg2, s32 arg3);
void orig_wrestler_state_4_rope_rebound(P<void> step);
void orig_wrestler_state_163_rumble_entrant_walk_in(P<void> step);
void orig_eliminate_wrestlers(s32 winners, s32 losers, s32 how, s32 tally);
void orig_func_8001B548(s32 arg0);
void orig_func_8001C62C(u32 arg0);
void orig_update_hud_panels(void);
s32 orig_set_up_demo_match(s32 demo);
s32 orig_run_scene_overlay_frame(void);
void orig_update_menu_row(P<void> row, s32 flags, P<void> place, f32 scale, P<void> style);
s32 orig_menu_start_skip_ahead(P<void> record, s32 action);
void orig_set_up_match_memory(s32 again);
void orig_show_menu_video_preview(s32 video);

// Native C++ vector/matrix math & wrestler translation helpers (no RDRAM LiftFrame scratch).
nm::Vec3f math_read_vec3(u32 addr);
void math_write_vec3(u32 addr, const nm::Vec3f& v);
void math_gu_perspective_f_native(s32 float_matrix, s16* perspective_normal, f32 fovy, f32 aspect, f32 near_p, f32 far_p, f32 scale);
void math_gu_position_f_native(f32 m[4][4], f32 roll, f32 pitch, f32 heading, f32 scale, f32 x, f32 y, f32 z);
void math_gu_rotate_rpy_f_native(f32 m[4][4], f32 roll, f32 pitch, f32 heading);
void math_mtx_cat_f_native(const f32 a[4][4], const f32 b[4][4], f32 result[4][4]);
void math_mtx_transform_point_native(const f32 m[4][4], f32 x, f32 y, f32 z, f32& out_x, f32& out_y, f32& out_z);
void math_mtx_transform_point_out(P<void> matrix, f32 x, f32 y, f32 z, f32& out_x, f32& out_y, f32& out_z);
void math_rotate_offset_xz_native(const nm::Vec3f* origin, const nm::Vec3f& offset, s32 angle, nm::Vec3f& out);
f32 math_measure_between_points_native(const nm::Vec3f& from, const nm::Vec3f& to, f32 out[9]);
f32 math_distance_xz_native(const nm::Vec3f& a, const nm::Vec3f& b);
nm::Vec3f math_vec3_sub_native(const nm::Vec3f& start_point, const nm::Vec3f& end_point);
void math_gu_normalize_native(f32& x, f32& y, f32& z);
s32 math_angle_to_native(const nm::Vec3f& a, const nm::Vec3f& b);
s32 math_quadrant_of_vector_native(const nm::Vec3f& v);
nm::Vec3f math_short_vec_to_float_native(P<void> src);
f32 math_vec3_dot_native(const nm::Vec3f& a, const nm::Vec3f& b);
nm::Vec3f math_vector_from_angle_native(s32 angle, f32 length);
nm::Vec3f math_vec3_add_native(const nm::Vec3f& a, const nm::Vec3f& b);
f32 math_vec3_cos_between_native(const nm::Vec3f& a, const nm::Vec3f& b);
nm::Vec3f math_vec3_scale_native(const nm::Vec3f& v, f32 scale);
void qcs_move_wrestler_by_vec(s32 wrestler, const nm::Vec3f& delta);
void math_mtx_identity_native(f32 m[4][4]);
void math_mtx_scale_native(f32 m[4][4], f32 x, f32 y, f32 z);
void math_mtx_f2l_native(const f32 m[4][4], P<void> fixed_matrix);
f32 math_vec3_length_native(const nm::Vec3f& v);
nm::Vec3f math_vec3_cross_native(const nm::Vec3f& a, const nm::Vec3f& b);
f32 core_projection_along_native(const nm::Vec3f& a, const nm::Vec3f& dir, const nm::Vec3f& b);
s32 gta_unpack_bits_native(s32 bits, s32 buffer, s32& position);
void qcs_pack_bits_native(s32 value, s32 bits, s32 buffer, s32& position);
void maf_place_hud_quad_points_native(P<void> arg0, P<void> part, const nm::HudSpriteData& sprite);
void awa_make_rotation_y_native(f32 m[4][4], f32 angle);
void awa_set_slide_vector_vec(P<void> wrestler, const nm::Vec3f& from, const nm::Vec3f& to, s32 steps);
void gwm_knock_match_object_vec(s32 object, u32 strength, const nm::Vec3f& direction, s32 arg3);
s32 ai_split_move_list_native(s32 count, s32* usable_out, s32* rest_out, P<void> list);
void movex_anim_details_native(nm::AnimDetails& out, s32 file);
s32 caa_point_in_wall_quad_native(const nm::Vec3f corners[4], const nm::Vec3f& point);
s32 maf_segment_hits_wall_quad_native(const nm::Vec3f& from, const nm::Vec3f& to, P<void> wall, nm::Vec3f* push_out, f32* dist_out, s32 mode);
nm::FileInfo files_info_native(u32 file_arg);
nm::FileInfo files_read_native(s32 file_arg, s32 dest_arg);
nm::PictureData misc_picture_palette_and_pixels_native(s32 picture);
nm::PictureData menu_text_picture_data_native(s32 text);
nm::PictureData eng_picture_file_palette_and_pixels_native(s32 file);
void awa_load_shared_palette_dl(u32& dl);
void htm_load_ci_texture_block_dl(u32& dl, s32 is_8bit, s32 width, s32 height, s32 pixels, s32 palette);
void gea_set_ci_texture_as_16bit_dl(u32& dl, s32 is_8bit, s32 width, s32 pixels, s32 palette);
s32 gta_load_menu_picture_block_dl(u32& dl, s32 text);
s32 gta_load_streamed_picture_dl(u32& dl, s32 file, s32 slot);
void chs_make_widget_matrix_native(f32 out[4][4], f32 x, f32 y, f32 angle, f32 scale_x, f32 scale_y);
void math_mtx_read_f(u32 addr, f32 out[4][4]);
void math_mtx_write_f(u32 addr, const f32 m[4][4]);
void math_mtx_mul_f_to_rdram(const f32 a[4][4], u32 b_rdram, u32 dst_rdram);
s32 glb_widget_set_pos_f(s32 widget, f32 x, f32 y);
s32 glb_widget_set_scale(s32 widget, f32 sx, f32 sy);
s32 glb_widget_glide_to(s32 widget, s32 frames, f32 tx, f32 ty);
s32 glb_widget_glide_by(s32 widget, s32 frames, f32 dx, f32 dy);
s32 glb_widget_scale_to(s32 widget, s32 frames, f32 tsx, f32 tsy);
s32 glb_widget_set_palette_colors(s32 widget, const u16* colors, s32 count);
s32 glb_widget_get_pos(s32 widget, f32* out_x, f32* out_y);
s32 gwm_widget_set_pos_f(s32 pool, s32 index, f32 x, f32 y, s32 scope);
s32 gwm_widget_set_scale(s32 pool, s32 index, f32 sx, f32 sy, s32 scope);
s32 gwm_widget_glide_to(s32 pool, s32 index, s32 frames, f32 tx, f32 ty, s32 scope);
s32 gwm_widget_glide_by(s32 pool, s32 index, s32 frames, f32 dx, f32 dy, s32 scope);
s32 gwm_widget_scale_to(s32 pool, s32 index, s32 frames, f32 tsx, f32 tsy, s32 scope);
s32 gwm_widget_set_palette_colors(s32 pool, s32 index, const u16* colors, s32 count, s32 scope);
s32 gwm_widget_get_pos(s32 pool, s32 index, f32* out_x, f32* out_y, s32 scope = 0);
void gcf_load_texture_tile_dl(u32& dl, s32 image, s32 format, s32 image_width, s32 left, s32 top, s32 right, s32 bottom);
void htm_draw_image_in_tiles_dl(u32& dl, s32 image, s32 format, s32 x, s32 y, s32 image_width, s32 image_height, s32 width, s32 height);
void rom_draw_image_in_tiles_scaled_dl(u32& dl, s32 arg1, s32 arg2, s32 arg3, s32 arg4, s32 arg5, s32 arg6, s32 arg7, s32 arg8, s32 arg9);
s32 caa_draw_styled_text_dl(u32& dl, s32 text, s32 style);
void agm_turned_quad_corners_native(s32 x, s32 y, s32 angle, s32 xs[4], s32 ys[4], s32 half_w, s32 half_h);
void agm_draw_turned_screen_quad_dl(u32& dl, s32 x, s32 y, s32 angle, s32 width, s32 height, s32 tex_w, s32 tex_h);
s32 gta_queue_sound_command_native(s8 opcode, s32 param);
void cfg_build_object_wall_quads_native(s32 object, nm::WallQuad out_quads[2]);
s32 maf_segment_hits_wall_quad_wall(const nm::Vec3f& from, const nm::Vec3f& to, const nm::WallQuad& wall, nm::Vec3f* push_out, f32* dist_out, s32 mode);
s32 maf_walk_toward_spot_vec(P<void> step, const nm::Vec3f& spot, s32 arg2);
void dispatch_ai_plan(u32 fn_addr);
void dispatch_wrestler_state(u32 fn_addr, s32 step);
void dispatch_editor_page(u32 fn_addr, P<void> editor);
s32 dispatch_sound_script_cmd(u32 fn_addr, P<void> channel, P<void> script);
s32 dispatch_scroll_list_row_builder(u32 fn_addr, s32 a0, s32 a1, s32 a2);
s32 dispatch_al_filter_pull(u32 fn_addr, P<void> filter, s32 a1, s32 a2, s32 a3, s32 a4);
s32 dispatch_al_filter_param_native(u32 fn_addr, P<void> filter, s32 param_id, s32 param);
s32 dispatch_al_dma_callback(u32 fn_addr, s32 a0, s32 a1, s32 a2);
s32 dispatch_al_dma_new_native(u32 fn_addr, s32 a0);
s32 dispatch_n_al_syn_pull(u32 fn_addr, s32 sample_offset, s32 commands);
s32 dispatch_printf_output(recomp_context* ctx, u32 fn_addr, s32 dst, s32 src, s32 count);
void tfs_draw_quad_from_spans_dl(u32& dl, s32 x0, s32 x1, s32 y0, s32 y1, s32 s0, s32 t0, s32 s1, s32 t1);
s32 rom_draw_menu_picture_in_span_dl(u32& dl, P<void> picture, s32 x0, s32 x1, s32 y0, s32 y1, s32 arg4, s32 arg5);
s32 qcs_narrow_span_to_width_native(P<void> picture, s32& x0, s32& x1, s32 full);
void qcs_draw_styled_text_in_span_dl(u32& dl, s32 text, s32 style, s32 x0, s32 x1, s32 y0, s32 y1, s32 flags, s32 width);
void hfs_draw_screen_rectangle_dl(u32& dl, s32 left, s32 top, s32 right, s32 bottom);
void ui_fill_screen_with_colour_dl(u32& dl, s32 red, s32 green, s32 blue, u8 alpha);
void rom_draw_scroll_bar_dl(u32& dl, s32 arg1, s32 arg2, s32 arg3, s32 x0, s32 x1, s32 y0, s32 y1);
s32 caa_draw_menu_text_id_at_dl(u32& dl, s32 text, s32 x, s32 y, s32 arg4, s32 flags);
void caa_draw_move_row_cell_text_dl(u32& dl, P<s16> cells, s32 cell, s32 text, s32 width, s32 arg5, s32 flags);
s32 brc_load_menu_picture_rows_dl(u32& dl, s32 first_row, s32 row_count, s32 text);
void ssd_draw_coloured_quad_dl(u32& dl, s32 arg1, s32 arg2, s32 arg3, s32 arg4, s32 r, s32 g, s32 b, s32 arg8, s32 arg9);
void gea_draw_screen_picture_dl(u32& dl, s32 file, s32 left, s32 top, s32 right, s32 bottom, u8 alpha);
void rom_draw_picture_tiled_dl(u32& dl, s32 arg1, s32 arg2, s32 arg3, u32 arg4, s32 arg6, s32 arg7, s32 arg8, s32 arg9, s32 arg10, s32 arg11, f32 arg12, f32 arg13);
s32 caa_load_effect_sprite_texture_dl(u32& dl, P<void> sprite, s32 frame_index);
u32 maf_ai_pick_strike_buttons_native(s32 flags, u32 kind, s32& out_counter);
nm::Vec3f cam_read_eye_native(void);
s32 gcf_cont_ram_read_host(s32 queue, s32 channel, s32 address, u8* buffer);
s32 gcf_cont_ram_write_host(s32 queue, s32 channel, s32 address, const u8* buffer, s32 force);
u32 caa_voice_get_status_native(s32 queue, s32 channel, u8& status_out);
s32 maf_pfs_rw_inode_host(P<void> pfs, u8* inode, s32 flag, u32 bank);
s32 glc_format_number_host(u8* destination, s32 value, s32 options);
s32 rom_format_money_host(s32 amount, u8* destination);
void gwm_set_match_object_model_native(s32 object, s32 holder, s32 kind, nm::ObjectPlacement* place);
s32 gce_bracket_match_points_native(P<void> bracket, s32 match, s16 points_out[6], s32 arg3);
void agm_sort_entrants_by_points_native(s32* order, s32* points, s32 n);
void gwm_tally_match_result_native(const s32* first_slots, const s32* second_slots, s32 how);
void orig_eliminate_wrestlers_native(const s32* winners, const s32* losers, s32 how, s32 tally);
void crowd_match_end_native(const s32* winners, const s32* losers, s32 how, s32 tally);
s32 gta_narrow_span_to_width_right_native(P<void> picture, s32& x0, s32& x1, s32 full);
void core_add_table_wobble_native(s32 phase, s32& x0, s32& x1, s32& y0, s32& y1);
void eng_draw_picture_in_quad_dl(u32& dl, s32 picture, s32 x0, s32 x1, s32 y0, s32 y1);
void htm_draw_tinted_picture_tiles_dl(u32& dl, s32 vertices, s32 picture, s32 arg3, s32 arg4, s32 arg5, s32 arg6, s32 arg7, s32 colour, u8 alpha);
void htm_load_ci_texture_block_wrapped_dl(u32& dl, s32 is_8bit, s32 width, s32 height, s32 pixels, s32 palette, s32 wrap_s, s32 wrap_t, s32 mask_s, s32 mask_t);
s32 htm_load_picture_file_texture_wrapped_dl(u32& dl, s32 file, s32 cms, s32 cmt, s32 masks, s32 maskt);
s32 chs_load_menu_picture_texture_dl(u32& dl, s32 text, s32 wrap_s, s32 wrap_t, s32 mask_s, s32 mask_t);
void chs_draw_translucent_box_dl(u32& dl, s32 left, s32 top, s32 right, s32 bottom);
void hfs_draw_label_text_picture_dl(u32& dl, P<void> arg2, s32 text, s32 style, s32 wobble);
void qcs_draw_row_text_label_dl(u32& dl, s32 arg1, s32 arg2, s32 text_id, s32 style, s32 wobble);
void menu_draw_row_text_from_table_dl(u32& dl, s32 row, s32 quads, s32 index, s32 style);
void ama_draw_text_at_dl(u32& dl, s32 text, s32 x, s32 y, s32 arg4, s32 style, s32 flags);
void ama_draw_text_zoomed_dl(u32& dl, s32 text, s32 x, s32 y, s32 zoom, s32 style, s32 flags);
void rom_draw_text_texture_stretched_dl(u32& dl, s32 arg1, s32 arg2, s32 arg3, s32 arg4, s32 arg5, s32 arg6, s32 arg7, s32 arg8, s32 arg9);
void pmc_draw_menu_text_stretched_dl(u32& dl, s32 text, s32 x, s32 y, s32 level, s32 style, s32 flags);
void sls_draw_text_with_effect_dl(u32& dl, s32 text, s32 x, s32 y, s32 level, u16 style, s32 flags);
void awa_draw_effect_sprite_frame_dl(u32& dl, u32 frame_index, P<void> sprite);
void ssd_draw_text_centred_scaled_dl(u32& dl, s32 text, s32 x, s32 y, s32 scale, s32 style, s32 max_w, s32 max_h);
void gea_draw_name_box_text_dl(u32& dl, P<void> box);
void ama_draw_lower_name_box_dl(u32& dl);
void menu_draw_upper_name_box_dl(u32& dl);
void otf_draw_select_superstar_card_ovl_c_dl(u32& dl, P<void> arg1, s32 arg2, s32 arg3, s32 arg4);
void mn_init_bit_cursor_native(nm::BitCursor& cursor, s32 data, s32 size);
s32 brc_write_bits_native(nm::BitCursor& cursor, s32 value, s32 count);
u32 awa_read_bits_native(nm::BitCursor& cursor, s32 count);
void parts_unpack_host(s32 src, u8 dst[0x40]);
void gea_pack_looks_host(const u8* unpacked, s32 packed);
void gea_pack_looks_into_record_host(s32 record, const u8* app_buf);
void awa_hash_text_request_native(s32 text, u16 flags, s32& out_hash, u16& out_len);
s32 awa_font_glyph_char(u8 ch, s32 style);
s32 agm_character_pixel_width_char(u8 ch, s32 style);
s32 maf_draw_glyph_into_texture_char(u8 ch, s32 tex, s32 x, s32 y, s32 width, s32 style);
void gcf_measure_text_texture_host(P<void> record, s32 style, const u8* host_str);
void gcf_draw_text_into_texture_host(P<void> record, s32 style, const u8* host_str);
s32 phys_collide_with_wall_records_vec(s32 wall, const nm::Vec3f& point, f32 radius, f32& out_penetration);
nm::GlyphCell sls_find_big_font_glyph_native(s32 character);
nm::GlyphCell sls_find_small_font_glyph_native(s32 character);
void sls_ease_colour_channels_native(s32 r, s32 g, s32 b, s32 step);
void ssd_read_ability_fields_native(nm::AbilityProfile& out, s32 packed);
s32 gam_measure_text_lines_host(P<void> text, s32 style, s32* widths, s32 max_lines);
s32 gea_find_key_colours_in_palette_native(s32 palette, s32 arg1, u16 pairs[2], u16 best[2]);
void tfs_shuffle_bytes_host(u8* bytes, s32 count);
nm::Vec3f cam_read_target_native(void);
void ai_directions_of_third_men_native(s32 out[2]);
f32 math_ellipse_radius_toward_native(nm::BodyExtent& ellipse, const nm::Vec3f& point);
void gwm_wrestler_body_extent_native(P<void> wrestler, nm::BodyExtent& out);
s32 agm_within_reach_native(s32 from, P<void> man, f32 distance, s32* out_angle, s32 use_body);
void rom_list_objects_by_distance_native(s32 pos_addr, nm::ObjectDistanceEntry out[8]);
void hfs_copy_slot_part_state_native(s32 slot, nm::SlotPartState& out);
s32 entrances_read_path_point_native(s32 path, s32 point, nm::PathPoint& out);
void agm_set_part_colours_native(s32 slot, s8 col0, s8 col1, s32 part, s32 start);
void tfs_shuffle_words_host(s32* words, s32 count);
void rom_draw_bracket_entrant_plate_xy(P<s32> arg0, P<void> arg1, s16 off_x, s16 off_y, s32 arg3, u32 arg4);
s32 gcf_measure_text_stride_native(s32 text, s32 style);
s32 gcf_ray_to_ropes_native(const nm::Vec3f& pt, s32 angle, nm::Vec3f* out);
void tfs_read_cont_status_reply_host(s32 channel, u8 out[4]);
u64 rom_read_microsecond_clock_native(void);
u32 six_rw_contacts_base_addr(void);
u32 six_rw_prop_append_at(u32 list, u32 cursor, s32 entry);
void math_vec3_normalize_native(nm::Vec3f& v);
s32 chs_split_double_exponent_native(s16& exponent, f64& value);
s32 input_motor_init_native(s32 queue, s32 channel);
void gce_build_action_target_list_host(P<void> wrestler, s32 arg1, u32 kind, s32* out_list, s32 max_entries);
void teams_target_list_host(u32 w, s32 arg1, u32 kind, s32* out_list, s32 max_entries);
void roster_build_record_host(s32 id, s32 costume, u8 out_record[0x4E]);
s32 eng_format_string_host(u8* dst, size_t cap, s32 format, s32 first_argument, s32 second_argument);
s32 cfg_build_small_font_text_host(P<void> text_object, s32 size, s32 height, const u8* text, s32 proportional);
s32 cfg_build_big_font_text_host(P<void> text_object, s32 size, s32 height, const u8* text, s32 proportional);
s32 gwm_make_text_widget_host(s32 pool, s32 index, s32 x, s32 y, s32 spacing, s32 height, const u8* text, u32 flags, s32 parent, s32 after);
void glc_make_symbol_text_widget_host(s32 pool, s32 index, s32 x, s32 y, s32 arg4, s32 arg5, const u8* text, s32 parent, s32 after);
void gla_make_text_and_picture_widget_host(s32 pool, s32 index, s32 widget_x, s32 widget_y, s32 text_size, s32 text_height, const u8* text, u32 flags, s32 box_x, s32 box_y, s32 box_width, s32 box_height, u16 picture_file, u16 palette_file, s32 parent, s32 after);
s32 awa_format_height_text_host(u32 height, u8* out, size_t cap, s32 a, s32 b);
s32 tfs_format_weight_text_host(u32 weight, u8* out, size_t cap, s32 arg3);
s32 htm_n_al_adpcm_pull_host(P<void> voice, s16& out_offset, s32 count, P<void> commands);
P<void> agm_n_al_resample_pull_host(P<void> voice, u16 in_offset, s32 commands);
s32 maf_n_envmixer_pull_sub_frame_host(P<void> voice, s16& in_offset, s32 out_count, s32 commands);
s32 dispatch_al_filter_pull_host(u32 fn_addr, P<void> filter, s16& outp, s32 count, s32 offset, s32 commands);
s32 cfg_al_adpcm_pull_host(P<void> filter, s16& outp, s32 count, s32 commands);
s32 cfg_al_raw16_pull_host(P<void> filter, s16& outp, s32 count, s32 commands);
s32 agm_al_aux_bus_pull_host(P<void> bus, s16& outp, s32 count, s32 offset, s32 commands);
s32 htm_al_fx_pull_host(P<void> fx, s16& outp, s32 count, s32 offset, s32 commands);
s32 htm_envmixer_pull_sub_frame_host(P<void> mixer, s16& in_off, u16& out_off, s32 out_count, s32 arg4, s32 commands);
void gla_set_up_scroll_list_host(const u32 spec[13]);
s32 ama_al_main_bus_pull_host(P<void> bus, s16& outp, s32 count, s32 offset, s32 commands);
f32 floor_zone_at_vec(f32 x, f32 z, s32* out_zone);
s32 walls_look_ahead_vec(P<void> arg0, s32 arg1, f32* out_dist, s32* out_wall);
u32 gam_voice_cont_write4_host(s32 queue, s32 channel, s32 address, const u8 in_bytes[4]);
u32 gam_voice_cont_read2_host(s32 queue, s32 channel, s32 address, u8 out_bytes[2]);
s32 gea_draw_pause_shade_dl(u32& dl, s32 opening);
s32 maf_draw_pause_menu_dl(u32& dl, s32 draw);
void htm_show_move_info_host(const u8* move, s32 index, u32 arg2);
void gld_stage_move_preview_host(s32 editor, u32 slot, const u8* move);
s32 tfs_head_to_head_result_host(const u16* results, s32 a, s32 b, s32 flag);
s32 htm_break_league_ties_host(u16* results, s32 count);
void parts_build_model_host(const u8 looks_buf[0x40], P<void> arg1);
void gwm_build_model_from_looks_host(s32 slot, const u8 looks[0x40], s32 size);
}  // namespace native

namespace game {
void draw_match_clock_any_count(s32 seconds, s32 minutes);
void draw_rumble_count_any_count(s32 count);
void clear_hit_stat_row(s32 model);
void count_hit_stat(recomp_context* ctx, P<void> wrestler, P<void> other, u32 matrix);
s32 challenge_hits_condition(s32 flags);
s32 camera_slot_mask_any_count(void);
void results_columns_fill(void);
void copy_body_points_from_models(void);
void start_replay_rings(void);
void record_replay_frame_any_count(void);
s32 group_free_of_blocking_states(P<void> wrestler);
s32 results_column_outcome(s32 column);
void update_ring_ropes(void);
void mark_replay_worthy_wide_slot(recomp_context* ctx, s32 slot);
s32 mark_replay_worthy_wide_slot_native(s32 slot_offset);
void wrap_slot_index(recomp_context* ctx);
s32 below_slot_count_x8(void);
s32 pad1_has_other_slot(void);
void multiply_matrices(P<void> left, P<void> right, P<void> result);
void gu_mtx_float_to_fixed(P<void> float_matrix, P<void> fixed_matrix);
void game_main(recomp_context* ctx, s32 arg);
void clear_pad_rumble_and_slot_bytes(void);
s32 result_music_any_count(void);
s32 retarget_nearest_wrestler(P<void> wrestler, s32 flags);
s32 slots_in_states_c4_bd_mask(void);
s32 slots_in_view_mask(void);
void contact_list_cap(recomp_context* ctx);
s32 frame_display_list_base(u32 frame_entry);
void fill_rumble_slots_past_four(void);
void release_sequence_lock_any_count(recomp_context* ctx, s32 arg0, s32 arg1);
void take_sequence_lock_any_count(recomp_context* ctx, s32 his_bit, s32 arg1);
s32 below_wrestler_records_end(s32 offset);
s32 replay_snap_bits_any_count(s32 scene_word);
void slot_table_end_0x20(recomp_context* ctx, s32 arg1);
void empty_800EE554(void);
void add_env_color_command(recomp_context* ctx, s32 color);
void empty_801278D4(void);
bool contact_list_has_room(s32 count);
void count_hit_stat_native(P<void> wrestler, P<void> other, u32 matrix);
}  // namespace game
