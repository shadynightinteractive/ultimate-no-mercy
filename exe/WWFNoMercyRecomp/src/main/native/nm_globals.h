// nm_globals.h -- Typed inline accessors for named game memory globals.
// Pure address constants and Ref<T> views over RDRAM (no game data tables).
//
// OVERVIEW
// The single place where a raw RDRAM address becomes a name. The file has two
// halves that list the same globals in the same order:
//
//   PART 1  namespace nm::addr   constexpr u32 <name> = 0x80xxxxxx;
//   PART 2  namespace nm         inline Ref<T> <name>()  -- typed read / write access
//
//     if (nm::match_paused()) ...          // typed accessor
//     lift_read32(nm::addr::heap_base)     // address only
//
// HOW IT IS ORGANISED
// Most entries are sorted by address, so the section banners below are address
// bands. Each banner names the subsystem that dominates its band and lists what
// is found there; the game interleaves data from different subsystems, so a band
// can also hold a few neighbours that belong elsewhere. After the sorted bands
// come the floating-point constants and several supplementary blocks that were
// named later and are not all in address order. PART 2 repeats the same banners
// for every section that has typed accessors.
//
// NAMING NOTES
//   - <thing>_0, <thing>_1 ... are elements or fields of one table or record.
//   - f32_ / f64_ names spell the constant's value (p = decimal point).
//   - fn_ names are code addresses, not data.
//   - To find an address, search PART 1 for the hex value; to find who uses a
//     global, search the code base for its accessor name.
//
// SECTIONS (same order in both parts)
//    1. Boot / OS
//    2. Moveset & Ability Packing Tables
//    3. Front-End / Menus: core state
//    4. Wrestler Models & Appearance
//    5. Arena & Models: static tables
//    6. Boot / OS: libultra runtime
//    7. Display Lists & Video: graphics client
//    8. Sound ROM Blocks, Flash Save & Paks
//    9. Text, Fonts & Camera Work Data
//   10. Animation, Rumble Queue & Hand Meshes
//   11. Arena & Models: live arena
//   12. Arena & Models: ropes, ringside, ladder, object pools
//   13. Sound Driver & Audio DMA
//   14. Match Flags & Rules: winner, money, move variants
//   15. Story & Championships
//   16. Match Flags & Rules: setup, results, brackets
//   17. Front-End / Menus: overlay state and tables
//   18. Story & Championships: story script data
//   19. Front-End / Menus: camera, pak, previews, part editing
//   20. Scene / Camera / Lighting
//   21. HUD Tables & Special Shots
//   22. AI Plan & Chance Tables
//   23. Match Flags & Rules: move and position tables
//   24. Front-End / Menus: editor and menu data
//   25. Arena & Models: collision and movement tables
//   26. Front-End / Menus: editor, select and shop state
//   27. Front-End / Menus: option rows, effects, bracket layout
//   28. Match Flags & Rules: run state and pause
//   29. HUD: name boxes, clock, counts, popups
//   30. Front-End / Menus: display lists, rows and screens
//   31. Scene / Camera / Lighting: match camera and step context
//   32. Front-End / Menus: per-screen records
//   33. Scene / Camera / Lighting: editor looks, scene actors, intro scene
//   34. Arena & Models: match objects, ladder, player HUD slots
//   35. Front-End / Menus: widgets, fonts, scroll lists
//   36. HUD: player HUD assets
//   37. Per-Slot Tables: placement, input and AI lists
//   38. AI & Wrestler Records
//   39. Per-Slot Tables: match helpers
//   40. Arena & Models: heap, animation stream, model slots
//   41. Per-Slot Tables: high memory
//   42. Display Lists & Video
//   43. Six-Man Engine: work area
//   44. Floating-Point Constants
//   45. Supplementary Addresses: record tables, arena zones and walls, parts tables
//   46. Supplementary Addresses: ROM text, labels and tuning constants
//   47. Boot / OS: boot values and thread entry points
//   48. Supplementary Addresses: later additions
//   49. Six-Man Engine & QA / Diagnostics
//   50. Overlay & Runtime Dispatch Entries
#pragma once
#include "lift_mem.h"
#include "nm_cell.h"
#include "nm_native_state.h"
#include "nm_tier2_state.h"

namespace nm {

// Generic escape hatches for addresses that have no name yet:
// ref<T>(address) gives typed read / write access to one value.
template <class T>
inline Ref<T> ref(u32 address) { return *P<T>(address); }

// ptr<T>(address) gives a typed pointer for indexing or pointer arithmetic.
template <class T>
inline P<T> ptr(u32 address) { return P<T>(address); }

// =============================================================================
// PART 1 -- nm::addr: named RDRAM addresses
// =============================================================================
namespace addr {

// === Boot / OS [0x80000300 - 0x80043660] ===
//     TV type, RSP boot code, heap free list, reset and first-frame flags, sound handle, flash header strings, pak probes
constexpr u32 tv_type = 0x80000300u;
constexpr u32 rsp_boot_code = 0x80040380u;
constexpr u32 rsp_boot_code_end = 0x80040450u;
constexpr u32 heap_free_list = 0x800435F0u;
constexpr u32 rom_read_piece_sizes = 0x800435F4u;
constexpr u32 video_first_swap_pending = 0x80043600u;
constexpr u32 colour_tint_frame = 0x80043610u;
constexpr u32 colour_tint_kind = 0x80043611u;
constexpr u32 reset_pre_nmi_seen = 0x80043612u;
constexpr u32 graphics_first_start = 0x80043614u;
constexpr u32 draw_kind1_tag_map = 0x80043618u;
constexpr u32 sound_handle = 0x80043620u;
constexpr u32 music_level = 0x80043624u;
constexpr u32 sound_off = 0x80043626u;
constexpr u32 flash_header_string_a = 0x80043630u;
constexpr u32 flash_header_string_b = 0x80043638u;
constexpr u32 flash_first_open = 0x80043640u;
constexpr u32 gb_cart_expected_title = 0x80043650u;
constexpr u32 transfer_pak_lock = 0x8004365Cu;
constexpr u32 rumble_pak_probe_channel = 0x80043660u;

// === Moveset & Ability Packing Tables [0x800442DC - 0x80045798] ===
//     moveset slot lists and choice bit widths, ability field bit tables
constexpr u32 moveset_slot_lists = 0x800442DCu;
constexpr u32 moveset_choice_bit_widths = 0x800442E4u;
constexpr u32 moveset_choice_range_starts = 0x800443F8u;
constexpr u32 moveset_choice_range_ends = 0x800443FAu;
constexpr u32 moveset_choice_tables = 0x80045500u;
constexpr u32 ability_field_0_bit_table = 0x80045728u;
constexpr u32 ability_field_1_bit_table = 0x80045730u;
constexpr u32 ability_field_2_bit_table = 0x80045744u;
constexpr u32 ability_field_5_bit_table = 0x80045750u;
constexpr u32 ability_field_11_codes = 0x80045758u;
constexpr u32 ability_field_12_codes = 0x8004575Cu;
constexpr u32 ability_field_8_bit_table = 0x80045760u;
constexpr u32 ability_field_9_bit_table = 0x80045778u;
constexpr u32 ability_field_15_bit_table = 0x80045788u;
constexpr u32 ability_field_16_bit_table = 0x80045790u;
constexpr u32 ability_field_39_bit_table = 0x80045798u;

// === Front-End / Menus: core state [0x800457A0 - 0x80047E98] ===
//     front-end mode, current and return screen, save image block, fonts, current player, roster and moveset lookups
constexpr u32 front_end_mode = 0x800457A0u;
constexpr u32 menu_screen = 0x800457A4u;
constexpr u32 return_screen = 0x800457A6u;
constexpr u32 return_screen_cursor = 0x800457A8u;
constexpr u32 front_end_started = 0x800457ABu;
constexpr u32 entrant_list_count = 0x800457ACu;
constexpr u32 save_image_block = 0x800457B0u;
constexpr u32 pak_channel = 0x800457B4u;
constexpr u32 font_character_order = 0x800457C0u;
constexpr u32 fixed_font_blank_glyph = 0x80045880u;
constexpr u32 proportional_font_blank_glyph = 0x800458C0u;
constexpr u32 hex_digits = 0x80045964u;
constexpr u32 number_decimal_point = 0x80045974u;
constexpr u32 text_texture_total = 0x80045978u;
constexpr u32 current_player = 0x8004597Cu;
constexpr u32 paired_ordinal_list = 0x800477E4u;
constexpr u32 paired_ordinal_list_values = 0x800477E5u;
constexpr u32 caw_slot_ordinals = 0x800477E8u;
constexpr u32 moveset_query_slot_of_move = 0x800477FCu;
constexpr u32 moveset_query_move_ids = 0x8004795Cu;
constexpr u32 menu_sound_map_base = 0x80047B8Cu;
constexpr u32 costume_records = 0x80047E90u;
constexpr u32 movesets = 0x80047E94u;
constexpr u32 edit_records = 0x80047E98u;

// === Wrestler Models & Appearance [0x80047E9C - 0x80050030] ===
//     edit records, shared files, bone maps, head morphs, hands, body pictures, part and costume descriptors, key colours
constexpr u32 edit_movesets = 0x80047E9Cu;
constexpr u32 appearance_file = 0x80047EA0u;
constexpr u32 names_file = 0x80047EA4u;
constexpr u32 greyscale_mode = 0x80047EB0u;
constexpr u32 tint_flag = 0x80047EB2u;
constexpr u32 shared_files = 0x80047EB4u;
constexpr u32 morph_shapes_off = 0x80047EB8u;
constexpr u32 camera_rolled_view_count = 0x80047EBCu;
constexpr u32 degrees_to_radians = 0x80047EC0u;
constexpr u32 anim_rope_event_kinds = 0x80047F20u;
constexpr u32 rope_hold_hand_bones = 0x80047F38u;
constexpr u32 body_class_by_size = 0x80047FE8u;
constexpr u32 anim_headers_need_load = 0x80047FF4u;
constexpr u32 head_morph_face_ids = 0x8004803Cu;
constexpr u32 head_morph_entries = 0x80048040u;
constexpr u32 head_morph_shape_a_files = 0x80048042u;
constexpr u32 head_morph_shape_b_files = 0x80048044u;
constexpr u32 extra_part_kinds = 0x8004804Cu;
constexpr u32 extra_part_parent_bones = 0x80048060u;
constexpr u32 extra_part_min_stretch = 0x80048074u;
constexpr u32 extra_part_stretch_factors = 0x80048088u;
constexpr u32 music_volume_levels = 0x80048178u;
constexpr u32 crowd_cue_sounds = 0x80048238u;
constexpr u32 wrestler_rumble_on_frames = 0x80048338u;
constexpr u32 wrestler_rumble_off_frames = 0x80048340u;
constexpr u32 wrestler_rumble_pulses = 0x80048348u;
constexpr u32 wrestler_sound_rumble_patterns = 0x80048350u;
constexpr u32 hand_mesh_file_lists = 0x80048418u;
constexpr u32 hand_pose_mesh_file_lists = 0x80048460u;
constexpr u32 hand_mesh_picture_files = 0x80048468u;
constexpr u32 hand_picture_part_ids = 0x800484E0u;
constexpr u32 ambient_sound_handle = 0x800484E4u;
constexpr u32 crowd_cue_repeat_timer = 0x800484E8u;
constexpr u32 hand_meshes_loaded = 0x800484ECu;
constexpr u32 slot_models_first_build = 0x800484F0u;
constexpr u32 ambient_sound_level = 0x800484F2u;
constexpr u32 crowd_cue_handle_turn = 0x800484F4u;
constexpr u32 looks_body_type_entries = 0x80048A48u;
constexpr u32 looks_body_type_sizes = 0x80048A49u;
constexpr u32 slot_flag_record_ptrs = 0x8004918Cu;
constexpr u32 part_colour_kind_variants = 0x8004955Cu;
constexpr u32 part_colour_kind_counts = 0x8004958Cu;
constexpr u32 part_colour_kind_entries = 0x80049598u;
constexpr u32 body_picture_kind_map = 0x8004A040u;
constexpr u32 body_picture_head_map_alt = 0x8004A045u;
constexpr u32 body_picture_head_map = 0x8004A04Cu;
constexpr u32 body_picture_hair_map = 0x8004A058u;
constexpr u32 body_picture_hair_map_alt = 0x8004A05Au;
constexpr u32 body_picture_tables = 0x8004A07Cu;
constexpr u32 body_part_picture_lists = 0x8004A0A0u;
constexpr u32 tattoo_mesh_lists = 0x8004FC48u;
constexpr u32 key_colour_part_flags = 0x8004FCFCu;
constexpr u32 part_link_bone_map = 0x8004FD18u;
constexpr u32 descriptor_head_part_map = 0x8004FD28u;
constexpr u32 descriptor_head_part_map_end = 0x8004FD3Cu;
constexpr u32 descriptor_body_picture_parts = 0x8004FD90u;
constexpr u32 descriptor_extra_mesh_parts = 0x8004FD94u;
constexpr u32 part_link_field0_bone_map = 0x8004FDE8u;
constexpr u32 key_colour_masks = 0x8005002Cu;
constexpr u32 key_colour_shifts = 0x80050030u;

// === Arena & Models: static tables [0x80050034 - 0x80053124] ===
//     arena flares, crowd, ring and rope geometry, match-object model meshes and pictures, effect colours, overlay descriptors
constexpr u32 shared_part_palette_unloaded = 0x80050034u;
constexpr u32 arena_flare_pictures = 0x80050860u;
constexpr u32 arena_flare_prim_colour_cmd = 0x80050878u;
constexpr u32 arena_flare_prim_colour = 0x8005087Cu;
constexpr u32 ring_bounce_targets = 0x80050890u;
constexpr u32 crowd_lift_a = 0x8005089Cu;
constexpr u32 crowd_lift_b = 0x8005089Du;
constexpr u32 backstage_piece_places = 0x80051C7Cu;
constexpr u32 backstage_piece_places_y = 0x80051C80u;
constexpr u32 backstage_piece_places_z = 0x80051C84u;
constexpr u32 rope_section_y_offsets = 0x80052848u;
constexpr u32 rope_section_z_offsets = 0x8005284Cu;
constexpr u32 rope_side_flip_map = 0x80052884u;
constexpr u32 rope_heights = 0x80052888u;
constexpr u32 ring_side_edge_points_b = 0x8005288Cu;
constexpr u32 ring_side_edge_points_a = 0x800528BCu;
constexpr u32 match_object_point_counts = 0x800528F0u;
constexpr u32 ladder_object_point_count = 0x80052909u;
constexpr u32 match_object_points_x = 0x80052914u;
constexpr u32 match_object_points_y = 0x800529E4u;
constexpr u32 match_object_points_z = 0x80052AB4u;
constexpr u32 object_model_meshes_0 = 0x80052B84u;
constexpr u32 object_model_meshes_0_alt = 0x80052B88u;
constexpr u32 object_model_pictures_0 = 0x80052B8Cu;
constexpr u32 object_model_meshes_1 = 0x80052B90u;
constexpr u32 object_model_meshes_1_alt = 0x80052B94u;
constexpr u32 object_model_pictures_1 = 0x80052B98u;
constexpr u32 object_model_meshes_2 = 0x80052B9Cu;
constexpr u32 object_model_meshes_2_alt = 0x80052BA0u;
constexpr u32 object_model_pictures_2 = 0x80052BA4u;
constexpr u32 object_model_meshes_3 = 0x80052BA8u;
constexpr u32 object_model_meshes_3_alt = 0x80052BACu;
constexpr u32 object_model_pictures_3 = 0x80052BB0u;
constexpr u32 object_model_meshes_4 = 0x80052BB4u;
constexpr u32 object_model_meshes_4_alt = 0x80052BB8u;
constexpr u32 object_model_pictures_4 = 0x80052BBCu;
constexpr u32 object_model_meshes_5 = 0x80052BC0u;
constexpr u32 object_model_meshes_5_alt = 0x80052BC4u;
constexpr u32 object_model_pictures_5 = 0x80052BC8u;
constexpr u32 object_model_meshes_6 = 0x80052BCCu;
constexpr u32 object_model_meshes_6_alt = 0x80052BD0u;
constexpr u32 object_model_pictures_6 = 0x80052BD4u;
constexpr u32 object_model_meshes_7 = 0x80052BD8u;
constexpr u32 object_model_meshes_7_alt = 0x80052BDCu;
constexpr u32 object_model_pictures_7 = 0x80052BE0u;
constexpr u32 object_model_meshes_8 = 0x80052BE4u;
constexpr u32 object_model_meshes_8_alt = 0x80052BE8u;
constexpr u32 object_model_pictures_8 = 0x80052BECu;
constexpr u32 object_model_meshes_9 = 0x80052BF0u;
constexpr u32 object_model_meshes_9_alt = 0x80052BF4u;
constexpr u32 object_model_pictures_9 = 0x80052BF8u;
constexpr u32 object_model_meshes_10 = 0x80052BFCu;
constexpr u32 object_model_meshes_10_alt = 0x80052C00u;
constexpr u32 object_model_pictures_10 = 0x80052C04u;
constexpr u32 object_model_meshes_11 = 0x80052C08u;
constexpr u32 object_model_pictures_11 = 0x80052C0Cu;
constexpr u32 object_model_meshes_12 = 0x80052C10u;
constexpr u32 object_model_pictures_12 = 0x80052C14u;
constexpr u32 object_model_meshes_13 = 0x80052C18u;
constexpr u32 object_model_pictures_13 = 0x80052C1Cu;
constexpr u32 object_model_meshes_14 = 0x80052C20u;
constexpr u32 object_model_pictures_14 = 0x80052C24u;
constexpr u32 object_model_meshes_15 = 0x80052C28u;
constexpr u32 object_model_pictures_15 = 0x80052C2Cu;
constexpr u32 object_model_meshes_16 = 0x80052C30u;
constexpr u32 object_model_pictures_16 = 0x80052C34u;
constexpr u32 object_model_meshes_17 = 0x80052C38u;
constexpr u32 object_model_pictures_17 = 0x80052C3Cu;
constexpr u32 object_model_meshes_18 = 0x80052C40u;
constexpr u32 object_model_pictures_18 = 0x80052C44u;
constexpr u32 object_model_meshes_19 = 0x80052C48u;
constexpr u32 object_model_pictures_19 = 0x80052C4Cu;
constexpr u32 object_model_meshes_20 = 0x80052C50u;
constexpr u32 object_model_pictures_20 = 0x80052C54u;
constexpr u32 object_model_meshes_21 = 0x80052C58u;
constexpr u32 object_model_meshes_21_alt = 0x80052C5Cu;
constexpr u32 object_model_pictures_21 = 0x80052C60u;
constexpr u32 belt_model_meshes = 0x80052C64u;
constexpr u32 belt_model_pictures = 0x80052C68u;
constexpr u32 object_model_meshes_23 = 0x80052C6Cu;
constexpr u32 object_model_pictures_23 = 0x80052C70u;
constexpr u32 object_model_meshes_24 = 0x80052C74u;
constexpr u32 object_model_pictures_24 = 0x80052C78u;
constexpr u32 ringside_pool_meshes = 0x80052C7Cu;
constexpr u32 ringside_pool_pictures = 0x80052C84u;
constexpr u32 object_model_meshes_26 = 0x80052C8Cu;
constexpr u32 object_model_pictures_26 = 0x80052C90u;
constexpr u32 object_model_meshes_27 = 0x80052C94u;
constexpr u32 object_model_pictures_27 = 0x80052C98u;
constexpr u32 object_model_meshes_28 = 0x80052C9Cu;
constexpr u32 object_model_pictures_28 = 0x80052CA0u;
constexpr u32 object_model_meshes_29 = 0x80052CA4u;
constexpr u32 object_model_pictures_29 = 0x80052CA8u;
constexpr u32 ringside_single_meshes = 0x80052CACu;
constexpr u32 ringside_single_pictures = 0x80052CB0u;
constexpr u32 object_texture_anim_frame_counts = 0x80052CB4u;
constexpr u32 object_texture_anim_first_frames = 0x80052CBCu;
constexpr u32 effect_colour_red = 0x80052CC4u;
constexpr u32 effect_colour_green = 0x80052CCCu;
constexpr u32 effect_colour_blue = 0x80052CD4u;
constexpr u32 effect_colour_alpha = 0x80052CDCu;
constexpr u32 object_texture_variant_anims = 0x80052CE4u;
constexpr u32 belt_pictures = 0x80052CECu;
constexpr u32 belt_meshes_by_body_type = 0x80052D00u;
constexpr u32 locked_weapon_kinds = 0x80052D18u;
constexpr u32 match_object_kind_meshes = 0x80052D24u;
constexpr u32 overlay_descriptor_0_word_4 = 0x80052DB0u;
constexpr u32 overlay_descriptor_1_word_4 = 0x80052DD4u;
constexpr u32 overlay_descriptor_2_word_4 = 0x80052DF8u;
constexpr u32 overlay_descriptor_3_word_4 = 0x80052E1Cu;
constexpr u32 overlay_descriptor_4_word_4 = 0x80052E40u;
constexpr u32 sound_mono = 0x80052E70u;
constexpr u32 sound_script_command_handlers = 0x80052E74u;
constexpr u32 custom_reverb_params = 0x80052F98u;
constexpr u32 reverb_preset_count = 0x80053120u;
constexpr u32 value_pointer_list = 0x80053124u;

// === Boot / OS: libultra runtime [0x8005314C - 0x8005E8F0] ===
//     audio synthesis presets and globals, PI handles, VI modes and contexts, printf tables, pak tables, threads and schedulers
constexpr u32 audio_scheduler_hooks = 0x8005314Cu;
constexpr u32 audio_frame_in_range = 0x80053160u;
constexpr u32 n_al_fx_small_room_params = 0x80053170u;
constexpr u32 n_al_fx_big_room_params = 0x800531D8u;
constexpr u32 n_al_fx_echo_params = 0x80053260u;
constexpr u32 n_al_fx_chorus_params = 0x80053288u;
constexpr u32 n_al_fx_flange_params = 0x800532B0u;
constexpr u32 n_al_fx_null_params = 0x800532D8u;
constexpr u32 n_pan_table = 0x80053300u;
constexpr u32 n_al_globals = 0x80053410u;
constexpr u32 n_synth = 0x80053414u;
constexpr u32 pi_device_manager_active = 0x80053420u;
constexpr u32 pi_device_manager_queue = 0x80053428u;
constexpr u32 pi_handle_list = 0x8005343Cu;
constexpr u32 pi_current_handles = 0x80053440u;
constexpr u32 pi_access_queue_made = 0x80053460u;
constexpr u32 voice_ad_converter_commands = 0x80053470u;
constexpr u32 al_fx_small_room_params = 0x80053490u;
constexpr u32 al_fx_big_room_params = 0x800534F8u;
constexpr u32 al_fx_echo_params = 0x80053580u;
constexpr u32 al_fx_chorus_params = 0x800535A8u;
constexpr u32 al_fx_flange_params = 0x800535D0u;
constexpr u32 al_fx_null_params = 0x800535F8u;
constexpr u32 pan_table = 0x80053620u;
constexpr u32 al_globals = 0x80053740u;
constexpr u32 game_random = 0x80053780u;
constexpr u32 si_access_queue_created = 0x800537B0u;
constexpr u32 os_running_thread = 0x800537D0u;
constexpr u32 vi_additional_scanline = 0x8005380Cu;
constexpr u32 vi_mode_table = 0x80053810u;
constexpr u32 graphics_vi_mode_ntsc = 0x80054990u;
constexpr u32 graphics_vi_mode_mpal = 0x800549E0u;
constexpr u32 graphics_vi_mode_pal = 0x80054A30u;
constexpr u32 gb_cart_logo = 0x80054A80u;
constexpr u32 gb_cart_type_versions = 0x80054AB0u;
constexpr u32 pfs_inode_cache_channel = 0x80054AD0u;
constexpr u32 pfs_inode_cache_bank = 0x80054AD4u;
constexpr u32 pfs_last_channel = 0x80054AE0u;
constexpr u32 global_int_mask = 0x80054B00u;
constexpr u32 printf_padding_spaces = 0x80054B40u;
constexpr u32 printf_zero_padding = 0x80054B64u;
constexpr u32 vi_contexts_0_retrace_count = 0x80054B92u;
constexpr u32 vi_contexts_0_frame_buffer = 0x80054B94u;
constexpr u32 vi_contexts_1 = 0x80054BC0u;
constexpr u32 vi_contexts_1_retrace_count = 0x80054BC2u;
constexpr u32 vi_contexts_1_frame_buffer = 0x80054BC4u;
constexpr u32 vi_contexts_1_mode = 0x80054BC8u;
constexpr u32 vi_current_context = 0x80054BF0u;
constexpr u32 vi_next_context = 0x80054BF4u;
constexpr u32 vi_init_mode_ntsc = 0x80054C00u;
constexpr u32 vi_init_mode_pal = 0x80054C50u;
constexpr u32 vi_init_mode_mpal = 0x80054CA0u;
constexpr u32 number_no_unit_suffix = 0x80055B24u;
constexpr u32 gu_link_dummy_format = 0x80055B88u;
constexpr u32 envmixer_rate_table = 0x800561C0u;
constexpr u32 envmixer_rate_one = 0x80056200u;
constexpr u32 libm_quiet_nan_f32 = 0x80056470u;
constexpr u32 printf_flag_letters = 0x80056480u;
constexpr u32 printf_flag_bits = 0x80056488u;
constexpr u32 printf_size_letters = 0x800564A0u;
constexpr u32 printf_powers_of_ten = 0x80056600u;
constexpr u32 printf_inf_text = 0x80056648u;
constexpr u32 printf_nan_text = 0x8005664Cu;
constexpr u32 printf_zero_text = 0x80056660u;
constexpr u32 game_thread_1 = 0x80056670u;
constexpr u32 game_thread_1_stack_top = 0x80057020u;
constexpr u32 rom_read_io_message = 0x800570F8u;
constexpr u32 rom_read_io_reply_queue = 0x800570FCu;
constexpr u32 rom_read_piece_size = 0x80057184u;
constexpr u32 main_scheduler = 0x80057188u;
constexpr u32 vi_count = 0x80057404u;
constexpr u32 scheduler_audio_thread_stack_top = 0x8005B410u;
constexpr u32 scheduler_audio_task_queue = 0x8005D410u;
constexpr u32 scheduler_audio_task_messages = 0x8005D428u;
constexpr u32 scheduler_gfx_task_queue = 0x8005D448u;
constexpr u32 scheduler_gfx_task_messages = 0x8005D460u;
constexpr u32 scheduler_rsp_event_queue = 0x8005D480u;
constexpr u32 scheduler_rsp_event_messages = 0x8005D498u;
constexpr u32 scheduler_dp_event_queue = 0x8005D4B8u;
constexpr u32 scheduler_dp_event_messages = 0x8005D4D0u;
constexpr u32 scheduler_gfx_wait_queue = 0x8005D4F0u;
constexpr u32 scheduler_gfx_wait_messages = 0x8005D508u;
constexpr u32 graphics_retrace_queue = 0x8005D528u;
constexpr u32 graphics_retrace_messages = 0x8005D540u;
constexpr u32 scheduler_audio_thread_obj = 0x8005D560u;
constexpr u32 scheduler_gfx_thread_obj = 0x8005D710u;
constexpr u32 sched_running_graphics_task = 0x8005D8C0u;
constexpr u32 scheduler_running_audio_task = 0x8005D8C4u;
constexpr u32 scheduler_running_gfx_task = 0x8005D8C8u;
constexpr u32 frame_scheduler_ptr = 0x8005D8D0u;
constexpr u32 scheduler_reset_state = 0x8005D8D4u;
constexpr u32 frame_budget = 0x8005D8D6u;
constexpr u32 graphics_task_record_ptrs = 0x8005D8E0u;
constexpr u32 graphics_main_thread_obj = 0x8005E8F0u;

// === Display Lists & Video: graphics client [0x80060AA0 - 0x80062BE0] ===
//     graphics scheduler client and queues, VI mode copy, draw lists, point light, camera matrix
constexpr u32 graphics_scheduler_client = 0x80060AA0u;
constexpr u32 graphics_client_queue = 0x80060AA8u;
constexpr u32 graphics_client_messages = 0x80060AC0u;
constexpr u32 graphics_request_queue = 0x80060B00u;
constexpr u32 graphics_request_message = 0x80060B18u;
constexpr u32 graphics_reply_queue = 0x80060B20u;
constexpr u32 graphics_reply_message = 0x80060B38u;
constexpr u32 graphics_task_frame = 0x80060B3Cu;
constexpr u32 vi_mode_copy = 0x80060B40u;
constexpr u32 vi_mode_copy_width = 0x80060B48u;
constexpr u32 vi_mode_copy_x_scale = 0x80060B60u;
constexpr u32 vi_mode_copy_field1_origin = 0x80060B68u;
constexpr u32 vi_mode_copy_field2_origin = 0x80060B7Cu;
constexpr u32 scene_record_block = 0x80060B90u;
constexpr u32 draw_list_counts = 0x800619B0u;
constexpr u32 draw_list_count = 0x800619B2u;
constexpr u32 draw_group_count = 0x800619B4u;
constexpr u32 frame_draw_object_tags = 0x800619B8u;
constexpr u32 point_light_strength = 0x80062B50u;
constexpr u32 point_light_base = 0x80062B54u;
constexpr u32 point_light_x = 0x80062B58u;
constexpr u32 point_light_y = 0x80062B5Cu;
constexpr u32 point_light_z = 0x80062B60u;
constexpr u32 colour_tint_amounts = 0x80062B68u;
constexpr u32 colour_tint_signs = 0x80062B88u;
constexpr u32 camera_matrix = 0x80062BA8u;
constexpr u32 camera_matrix_2 = 0x80062BB0u;
constexpr u32 camera_matrix_4 = 0x80062BB8u;
constexpr u32 camera_matrix_6 = 0x80062BC0u;
constexpr u32 camera_matrix_8 = 0x80062BC8u;
constexpr u32 camera_matrix_10 = 0x80062BD0u;
constexpr u32 camera_matrix_12 = 0x80062BD8u;
constexpr u32 camera_matrix_14 = 0x80062BE0u;

// === Sound ROM Blocks, Flash Save & Paks [0x80062BF0 - 0x80063544] ===
//     sound ROM blocks, volume levels, ROM file table, flash header and page buffers, Transfer Pak, SI queues, Rumble Pak state
constexpr u32 sound_rom_block_1 = 0x80062BF0u;
constexpr u32 sound_rom_block_2 = 0x80062BF4u;
constexpr u32 sound_rom_block_3 = 0x80062BF8u;
constexpr u32 music_bank = 0x80062BFCu;
constexpr u32 sound_rom_block_5 = 0x80062C00u;
constexpr u32 volume_level = 0x80062C04u;
constexpr u32 second_volume_level = 0x80062C06u;
constexpr u32 rom_file_table = 0x80062C10u;
constexpr u32 rom_file_sizes = 0x80062C14u;
constexpr u32 flash_save_image = 0x80062C20u;
constexpr u32 flash_save_size = 0x80062C24u;
constexpr u32 flash_header_last_page = 0x80062CA8u;
constexpr u32 flash_header_kind = 0x80062CAAu;
constexpr u32 flash_header_generation = 0x80062CB0u;
constexpr u32 flash_header_write_count = 0x80062CB4u;
constexpr u32 flash_header_format_id = 0x80062CC0u;
constexpr u32 flash_header_first_block_page = 0x80062CC4u;
constexpr u32 flash_header_resume_page = 0x80062CC6u;
constexpr u32 flash_header_block_count = 0x80062CD0u;
constexpr u32 flash_read_buffer = 0x80062DA8u;
constexpr u32 flash_read_page_kind = 0x80062DAAu;
constexpr u32 flash_read_page_checksum = 0x80062DACu;
constexpr u32 flash_read_page_data = 0x80062DB0u;
constexpr u32 flash_read_page_write_count = 0x80062DB4u;
constexpr u32 flash_write_buffer = 0x80062EA8u;
constexpr u32 flash_write_page_block = 0x80062EAAu;
constexpr u32 flash_write_page_checksum = 0x80062EACu;
constexpr u32 flash_write_page_data = 0x80062EB0u;
constexpr u32 flash_io_message = 0x80062FA8u;
constexpr u32 flash_queue_message = 0x80062FC0u;
constexpr u32 flash_message_queue = 0x80062FC8u;
constexpr u32 flash_received_message = 0x80062FE0u;
constexpr u32 flash_oldest_page = 0x80062FE4u;
constexpr u32 flash_resume_page = 0x80062FE6u;
constexpr u32 flash_next_page = 0x80062FE8u;
constexpr u32 flash_block_map = 0x80062FF0u;
constexpr u32 transfer_pak_cart_id = 0x800632D8u;
constexpr u32 transfer_pak_cart_title = 0x8006330Cu;
constexpr u32 transfer_pak_cart_company = 0x8006331Cu;
constexpr u32 transfer_pak_result = 0x80063328u;
constexpr u32 transfer_pak_status = 0x8006332Cu;
constexpr u32 gb_cart_ram_command = 0x80063330u;
constexpr u32 gb_pak_write_last_byte = 0x8006334Fu;
constexpr u32 controller_read_pads = 0x80063350u;
constexpr u32 controller_read_stick_x = 0x80063352u;
constexpr u32 controller_read_stick_y = 0x80063353u;
constexpr u32 controller_read_error = 0x80063354u;
constexpr u32 si_event_queue = 0x80063368u;
constexpr u32 si_event_message = 0x80063380u;
constexpr u32 controller_statuses = 0x80063388u;
constexpr u32 active_controllers = 0x80063538u;
constexpr u32 wanted_controllers = 0x80063539u;
constexpr u32 shared_lock_taken = 0x8006353Au;
constexpr u32 rumble_paks_found = 0x8006353Bu;
constexpr u32 rumble_states = 0x8006353Cu;
constexpr u32 rumble_motor_reinit = 0x80063540u;
constexpr u32 rumble_timers = 0x80063544u;

// === Text, Fonts & Camera Work Data [0x80063550 - 0x80069F00] ===
//     bit reader / writer, text escapes and colour, fixed font glyphs, camera eye, mesh headers, morph points
constexpr u32 bit_writer_byte = 0x80063550u;
constexpr u32 bit_writer_bit = 0x80063552u;
constexpr u32 bit_reader_byte = 0x80063554u;
constexpr u32 bit_reader_bit = 0x80063556u;
constexpr u32 text_escape_icons = 0x80063560u;
constexpr u32 fixed_font_glyphs = 0x80064260u;
constexpr u32 fixed_font_glyphs_alt = 0x80065060u;
constexpr u32 proportional_font_glyphs = 0x80065E60u;
constexpr u32 wide_character_table = 0x80067C60u;
constexpr u32 wide_character_second_bytes = 0x80067C61u;
constexpr u32 text_current_colour = 0x80069660u;
constexpr u32 text_glyph_colour = 0x80069661u;
constexpr u32 text_outline_colour = 0x80069662u;
constexpr u32 text_slant_rows = 0x80069664u;
constexpr u32 roster_dummy_costume_record = 0x80069670u;
constexpr u32 roster_dummy_moveset = 0x800696C0u;
constexpr u32 camera_perspective_matrix = 0x80069850u;
constexpr u32 camera_look_at_matrix = 0x80069890u;
constexpr u32 camera_eye_x = 0x800698D0u;
constexpr u32 camera_eye_y = 0x800698D4u;
constexpr u32 camera_eye_z = 0x800698D8u;
constexpr u32 camera_target_x = 0x800698DCu;
constexpr u32 camera_target_y = 0x800698E0u;
constexpr u32 camera_target_z = 0x800698E4u;
constexpr u32 mesh_file_buffer = 0x800698F0u;
constexpr u32 mesh_header_point_count = 0x800698F1u;
constexpr u32 mesh_header_triangle_count = 0x800698F2u;
constexpr u32 mesh_header_group_sizes = 0x800698F3u;
constexpr u32 morph_points_a = 0x80069EF0u;
constexpr u32 morph_points_b = 0x80069F00u;

// === Animation, Rumble Queue & Hand Meshes [0x80069F10 - 0x80076D20] ===
//     bone keys, animation headers and records, rumble queue, hand mesh pools, shared part palette
constexpr u32 bone_key_last_x = 0x80069F10u;
constexpr u32 bone_key_last_y = 0x80069F14u;
constexpr u32 bone_key_last_z = 0x80069F18u;
constexpr u32 anim_headers = 0x8006A220u;
constexpr u32 anim_records = 0x8006A224u;
constexpr u32 rumble_last_stop = 0x80070D00u;
constexpr u32 sound_handles = 0x80076280u;
constexpr u32 sound_handles_46 = 0x80076338u;
constexpr u32 crowd_cue_rotating_handles = 0x80076558u;
constexpr u32 rumble_queue = 0x80076568u;
constexpr u32 rumble_queue_on_frames = 0x80076569u;
constexpr u32 rumble_queue_off_frames = 0x8007656Au;
constexpr u32 rumble_queue_countdown = 0x8007656Bu;
constexpr u32 rumble_queue_pulses_1 = 0x8007656Cu;
constexpr u32 rumble_queue_on_frames_1 = 0x8007656Du;
constexpr u32 rumble_queue_off_frames_1 = 0x8007656Eu;
constexpr u32 rumble_queue_countdown_1 = 0x8007656Fu;
constexpr u32 rumble_queue_pulses_2 = 0x80076570u;
constexpr u32 rumble_queue_on_frames_2 = 0x80076571u;
constexpr u32 rumble_queue_off_frames_2 = 0x80076572u;
constexpr u32 rumble_queue_countdown_2 = 0x80076573u;
constexpr u32 rumble_queue_pulses_3 = 0x80076574u;
constexpr u32 rumble_queue_on_frames_3 = 0x80076575u;
constexpr u32 rumble_queue_off_frames_3 = 0x80076576u;
constexpr u32 rumble_queue_countdown_3 = 0x80076577u;
constexpr u32 hand_mesh_pool = 0x80076578u;
constexpr u32 rumble_queue_countdown_end = 0x8007657Bu;
constexpr u32 hand_pose_meshes_b = 0x80076920u;
constexpr u32 hand_mesh_holders_b = 0x80076A60u;
constexpr u32 shared_part_palette = 0x80076D20u;

// === Arena & Models: live arena [0x80077C20 - 0x80082D58] ===
//     light flares, arena screens, ring object and parts, crowd, announce table, stage set, backstage pieces
constexpr u32 arena_light_flare_parts = 0x80077C20u;
constexpr u32 arena_light_flare_heights = 0x80077E90u;
constexpr u32 arena_light_flares_built = 0x80077EC0u;
constexpr u32 arena_screen_root_bone = 0x80077ED0u;
constexpr u32 arena_screen_bones_hidden = 0x80077EE8u;
constexpr u32 arena_screen_bone_1_hidden = 0x80077FC4u;
constexpr u32 arena_screen_bone_4 = 0x80078240u;
constexpr u32 arena_screen_bone_5 = 0x8007831Cu;
constexpr u32 arena_screen_bone_6 = 0x800783F8u;
constexpr u32 arena_screen_bone_7 = 0x800784D4u;
constexpr u32 ring_object = 0x800785C4u;
constexpr u32 arena_stage_hidden = 0x800785C8u;
constexpr u32 arena_ring_bone_matrix = 0x800785CCu;
constexpr u32 arena_ring_bone_3_hidden = 0x8007885Cu;
constexpr u32 arena_ring_bones_15 = 0x80079294u;
constexpr u32 arena_ring_parts = 0x80079B30u;
constexpr u32 arena_one_part_group_list = 0x8007A044u;
constexpr u32 arena_one_part_group = 0x8007A048u;
constexpr u32 arena_eight_part_group_list = 0x8007A07Cu;
constexpr u32 arena_eight_part_group = 0x8007A080u;
constexpr u32 arena_two_part_group_list = 0x8007A220u;
constexpr u32 arena_two_part_group = 0x8007A228u;
constexpr u32 arena_extra_piece_bone = 0x8007A290u;
constexpr u32 arena_extra_piece_hidden = 0x8007A2A8u;
constexpr u32 arena_extra_piece_pool = 0x8007A36Cu;
constexpr u32 arena_extra_piece_group = 0x8007A370u;
constexpr u32 stage_set_bones = 0x8007A3B0u;
constexpr u32 arena_stage_set_bone_flags = 0x8007A3C8u;
constexpr u32 stage_set_bone_matrix = 0x8007A3CCu;
constexpr u32 stage_set_parts = 0x8007A9B8u;
constexpr u32 arena_crowd_bone = 0x8007AB28u;
constexpr u32 arena_crowd_bone_hidden = 0x8007AB40u;
constexpr u32 arena_stage_objects_pool = 0x8007AC04u;
constexpr u32 arena_stage_set_parts_group = 0x8007AC08u;
constexpr u32 announce_table_bones = 0x8007AC40u;
constexpr u32 announce_table_bone_flags = 0x8007AC58u;
constexpr u32 announce_table_parts = 0x8007AFB0u;
constexpr u32 stage_trio_bones = 0x8007B080u;
constexpr u32 stage_trio_bone_flags = 0x8007B098u;
constexpr u32 stage_trio_parts = 0x8007B5A8u;
constexpr u32 stage_set_root_bone = 0x8007B6E0u;
constexpr u32 stage_set_root_bone_hidden = 0x8007B6F8u;
constexpr u32 arena_screen_pairs_1 = 0x8007C098u;
constexpr u32 arena_screen_pairs_2 = 0x8007C1D8u;
constexpr u32 arena_screen_pairs_3 = 0x8007C588u;
constexpr u32 arena_screen_pairs_4 = 0x8007CE80u;
constexpr u32 ring_bounce_target = 0x8007D780u;
constexpr u32 ring_bounce_current = 0x8007D784u;
constexpr u32 ring_bounce_step = 0x8007D788u;
constexpr u32 break_table_state = 0x8007D78Cu;
constexpr u32 ring_bone_count = 0x8007D790u;
constexpr u32 arena_shake_frames = 0x8007D794u;
constexpr u32 arena_models_built = 0x8007D796u;
constexpr u32 close_scene_built = 0x8007D797u;
constexpr u32 arena_area = 0x8007D798u;
constexpr u32 announce_table_loaded = 0x8007D79Au;
constexpr u32 arena_frame_count = 0x8007D7A0u;
constexpr u32 stage_quintet_bones = 0x8007EC60u;
constexpr u32 backstage_break_piece_bones = 0x80082D40u;
constexpr u32 backstage_break_piece_hidden = 0x80082D58u;

// === Arena & Models: ropes, ringside, ladder, object pools [0x80083FD8 - 0x80089040] ===
//     break state, ring rope bones and rope push, ringside objects, object model pools and parts, texture animation, shadows, ladder legs
constexpr u32 break_frame_count = 0x80083FD8u;
constexpr u32 break_phase = 0x80083FDCu;
constexpr u32 closeup_scene_index = 0x80083FDEu;
constexpr u32 break_slow = 0x80083FE0u;
constexpr u32 break_slow_countdown = 0x80083FE2u;
constexpr u32 ring_rope_bone_flags = 0x80084018u;
constexpr u32 ring_rope_bone_matrix = 0x8008401Cu;
constexpr u32 ring_side_rope_objects = 0x80084370u;
constexpr u32 ring_side_rope_bends = 0x80084388u;
constexpr u32 ring_side_rope_bends_1 = 0x8008438Au;
constexpr u32 rope_push_kind = 0x80084410u;
constexpr u32 rope_bounce_countdown = 0x80084412u;
constexpr u32 rope_push_place = 0x80084414u;
constexpr u32 rope_bounce_offset = 0x80084418u;
constexpr u32 rope_push_current_z = 0x8008441Cu;
constexpr u32 rope_swing = 0x80084424u;
constexpr u32 rope_swing_z = 0x80084428u;
constexpr u32 rope_bounce_speed = 0x80084430u;
constexpr u32 rope_bounce_speed_b = 0x80084434u;
constexpr u32 middle_rope_push_record = 0x80084438u;
constexpr u32 rope_push_rope_2 = 0x80084460u;
constexpr u32 rope_holder_slot = 0x800845F0u;
constexpr u32 rope_holder_limb = 0x800845F2u;
constexpr u32 ring_side_faces_camera_table = 0x80084620u;
constexpr u32 ringside_objects_root_bone = 0x80084B58u;
constexpr u32 ringside_objects_root_child = 0x80084B5Cu;
constexpr u32 ladder_piece_a_bone = 0x80084C34u;
constexpr u32 ladder_piece_a_bone_next = 0x80084C3Cu;
constexpr u32 ladder_piece_a = 0x80084C48u;
constexpr u32 ladder_piece_a_matrix = 0x80084C50u;
constexpr u32 ringside_bone_b = 0x80084D10u;
constexpr u32 ringside_bone_b_next = 0x80084D18u;
constexpr u32 ladder_piece_b = 0x80084D24u;
constexpr u32 ladder_leg_matrix_b = 0x80084D2Cu;
constexpr u32 object_model_pools = 0x80084DF0u;
constexpr u32 object_model_pool_1 = 0x80084DF4u;
constexpr u32 object_model_pool_2 = 0x80084DF8u;
constexpr u32 object_model_pool_3 = 0x80084DFCu;
constexpr u32 object_model_pool_4 = 0x80084E00u;
constexpr u32 object_model_pool_5 = 0x80084E04u;
constexpr u32 object_model_pool_6 = 0x80084E08u;
constexpr u32 object_model_pool_7 = 0x80084E0Cu;
constexpr u32 object_model_pool_8 = 0x80084E10u;
constexpr u32 object_model_pool_9 = 0x80084E14u;
constexpr u32 object_model_pools_10 = 0x80084E18u;
constexpr u32 object_model_pools_last = 0x80084E1Cu;
constexpr u32 object_model_pools_12 = 0x80084E20u;
constexpr u32 object_model_pools_13 = 0x80084E24u;
constexpr u32 object_model_pools_14 = 0x80084E28u;
constexpr u32 object_model_pools_15 = 0x80084E2Cu;
constexpr u32 object_model_pools_16 = 0x80084E30u;
constexpr u32 object_model_pools_17 = 0x80084E34u;
constexpr u32 object_model_pools_18 = 0x80084E38u;
constexpr u32 object_model_pools_19 = 0x80084E3Cu;
constexpr u32 object_model_pools_20 = 0x80084E40u;
constexpr u32 object_model_pool_b = 0x80084E44u;
constexpr u32 object_model_pool_c = 0x80084E48u;
constexpr u32 object_model_pools_23 = 0x80084E4Cu;
constexpr u32 object_model_pools_24 = 0x80084E50u;
constexpr u32 ringside_pool_handle = 0x80084E54u;
constexpr u32 object_model_pools_26 = 0x80084E58u;
constexpr u32 object_model_pools_27 = 0x80084E5Cu;
constexpr u32 object_model_pools_28 = 0x80084E60u;
constexpr u32 object_model_pools_29 = 0x80084E64u;
constexpr u32 object_model_parts = 0x80084E78u;
constexpr u32 object_model_parts_1 = 0x80084EE0u;
constexpr u32 object_model_parts_2 = 0x80084F48u;
constexpr u32 object_model_parts_3 = 0x80084F80u;
constexpr u32 object_model_parts_4 = 0x80084FE8u;
constexpr u32 object_model_parts_5 = 0x80085020u;
constexpr u32 object_model_parts_6 = 0x80085058u;
constexpr u32 object_model_parts_7 = 0x80085090u;
constexpr u32 object_model_parts_8 = 0x800850C8u;
constexpr u32 object_model_parts_9 = 0x80085100u;
constexpr u32 object_model_parts_10 = 0x80085138u;
constexpr u32 object_model_parts_11 = 0x80085170u;
constexpr u32 object_model_parts_12 = 0x800851A8u;
constexpr u32 object_model_parts_13 = 0x80085210u;
constexpr u32 object_model_parts_14 = 0x80085248u;
constexpr u32 object_model_parts_15 = 0x80085280u;
constexpr u32 object_model_parts_16 = 0x800852B8u;
constexpr u32 object_model_parts_17 = 0x800852F0u;
constexpr u32 object_model_parts_18 = 0x80085328u;
constexpr u32 object_model_parts_20 = 0x80085360u;
constexpr u32 object_model_parts_21 = 0x80085398u;
constexpr u32 object_model_parts_19 = 0x800853D0u;
constexpr u32 belt_model_parts = 0x80085408u;
constexpr u32 object_model_parts_23 = 0x80085440u;
constexpr u32 object_model_parts_24 = 0x800854A8u;
constexpr u32 ringside_pool_parts = 0x80085510u;
constexpr u32 object_model_parts_26 = 0x800855E0u;
constexpr u32 object_model_parts_27 = 0x80085618u;
constexpr u32 object_model_parts_28 = 0x80085680u;
constexpr u32 object_model_parts_29 = 0x800856B8u;
constexpr u32 object_anim_display_lists = 0x80085720u;
constexpr u32 object_texture_anim_list_index = 0x80085D20u;
constexpr u32 object_texture_anim_number = 0x80085D21u;
constexpr u32 object_texture_anim_frame = 0x80085D22u;
constexpr u32 match_object_texture_timer = 0x80085D23u;
constexpr u32 object_texture_quad_vertices = 0x80088158u;
constexpr u32 object_texture_quad_vertices_1 = 0x80088168u;
constexpr u32 object_texture_quad_vertices_2 = 0x80088178u;
constexpr u32 object_texture_quad_vertices_3 = 0x80088188u;
constexpr u32 object_texture_frame_loads = 0x80088198u;
constexpr u32 object_texture_frame_palettes = 0x8008819Cu;
constexpr u32 match_object_texture_variant = 0x80088268u;
constexpr u32 match_object_texture_variant_6 = 0x8008826Eu;
constexpr u32 model_shadow_picture_a = 0x80088AB8u;
constexpr u32 model_shadow_picture_b = 0x80088AC0u;
constexpr u32 model_shadow_quad_lists = 0x80088AD0u;
constexpr u32 model_shadow_quad_list_2 = 0x80088CD0u;
constexpr u32 match_object_quad_vertices = 0x80088ED0u;
constexpr u32 match_object_quad_vertices_1 = 0x80088EE0u;
constexpr u32 match_object_quad_vertices_2 = 0x80088EF0u;
constexpr u32 match_object_quad_vertices_3 = 0x80088F00u;
constexpr u32 ringside_single_bone = 0x80088F18u;
constexpr u32 ringside_single_draw_object = 0x80088F2Cu;
constexpr u32 ladder_match_piece_matrix = 0x80088F34u;
constexpr u32 ringside_single_parts = 0x80088FF8u;
constexpr u32 ringside_pool_handle_2 = 0x8008902Cu;
constexpr u32 ladder_legs_angle = 0x80089030u;
constexpr u32 ladder_legs_fold = 0x80089034u;
constexpr u32 ladder_legs_rate = 0x80089036u;
constexpr u32 ladder_legs_swinging = 0x80089037u;
constexpr u32 main_game_thread = 0x80089040u;

// === Sound Driver & Audio DMA [0x8008D1F0 - 0x8008E730] ===
//     sound channels and voices, default banks, command ring, audio DMA requests, audio buffers, PI / SI access buffers
constexpr u32 main_game_thread_stack_top = 0x8008D1F0u;
constexpr u32 sound_channel_count = 0x8008D284u;
constexpr u32 sound_voices = 0x8008D288u;
constexpr u32 sound_channels = 0x8008D28Cu;
constexpr u32 sound_channels_b = 0x8008D290u;
constexpr u32 sound_frame_rate = 0x8008D294u;
constexpr u32 sound_frame_microseconds = 0x8008D298u;
constexpr u32 sound_master_level_1 = 0x8008D29Cu;
constexpr u32 sound_master_level_2 = 0x8008D29Eu;
constexpr u32 sound_handle_counter = 0x8008D2A0u;
constexpr u32 sound_random_state = 0x8008D2A4u;
constexpr u32 wave_data_now = 0x8008D2A8u;
constexpr u32 default_sample_bank = 0x8008D2ACu;
constexpr u32 sound_script_reverb_allowed = 0x8008D2B0u;
constexpr u32 remembered_reverb_preset = 0x8008D2B4u;
constexpr u32 default_sound_bank = 0x8008D2B8u;
constexpr u32 next_sound_bank = 0x8008D2BCu;
constexpr u32 sound_event_callback = 0x8008D2C0u;
constexpr u32 sound_command_read = 0x8008D2C4u;
constexpr u32 sound_command_write = 0x8008D2C8u;
constexpr u32 sound_command_ring_size = 0x8008D2CCu;
constexpr u32 sound_command_ring = 0x8008D2D0u;
constexpr u32 audio_dma_used = 0x8008D2E0u;
constexpr u32 audio_dma_free = 0x8008D2E4u;
constexpr u32 audio_dma_records = 0x8008D2E8u;
constexpr u32 audio_dma_requests = 0x8008D2ECu;
constexpr u32 audio_dma_messages = 0x8008D2F0u;
constexpr u32 audio_dma_length = 0x8008D2F4u;
constexpr u32 audio_dma_done_count = 0x8008D2F8u;
constexpr u32 audio_dma_message_queue = 0x8008D300u;
constexpr u32 audio_dma_cart_handle = 0x8008D318u;
constexpr u32 audio_scheduler = 0x8008D320u;
constexpr u32 audio_manager = 0x8008D324u;
constexpr u32 audio_thread = 0x8008D330u;
constexpr u32 audio_thread_stack = 0x8008D4E0u;
constexpr u32 audio_info_buffers = 0x8008D4E4u;
constexpr u32 audio_command_lists = 0x8008D4E8u;
constexpr u32 audio_heap_record = 0x8008D4F0u;
constexpr u32 audio_heap_current = 0x8008D4F4u;
constexpr u32 audio_frame_samples = 0x8008D500u;
constexpr u32 audio_frame_samples_small = 0x8008D504u;
constexpr u32 audio_frame_samples_large = 0x8008D508u;
constexpr u32 audio_frame_extra_samples = 0x8008D50Cu;
constexpr u32 pi_access_message_buffer = 0x8008E6E0u;
constexpr u32 si_access_message_buffer = 0x8008E730u;

// === Match Flags & Rules: winner, money, move variants [0x8008FA60 - 0x80091C84] ===
//     winner slot, money, move variant bits, timer base, text textures
constexpr u32 winner_slot = 0x8008FA60u;
constexpr u32 money = 0x80090B94u;
constexpr u32 move_variant_bits = 0x80090BA0u;
constexpr u32 move_variant_bits_1 = 0x80090E70u;
constexpr u32 move_variant_bits_2 = 0x80091140u;
constexpr u32 move_variant_bits_3 = 0x80091410u;
constexpr u32 move_variant_bits_4 = 0x800916E0u;
constexpr u32 move_variant_bits_5 = 0x800919B0u;
constexpr u32 os_timer_base_counter = 0x80091C80u;
constexpr u32 text_textures = 0x80091C84u;

// === Story & Championships [0x80091C88 - 0x8009EDD4] ===
//     tournament venue, rule choices, belt carriers, story chapter / phase / scene and cast, venue mode, entrant records, PIF buffer, PI handles
constexpr u32 tournament_venue = 0x80091C88u;
constexpr u32 rule_choices = 0x80091CA8u;
constexpr u32 hats_off = 0x80091CB4u;
constexpr u32 belt_carrier_titles = 0x80091CB5u;
constexpr u32 belt_carrier_titles_1 = 0x80091CB6u;
constexpr u32 belt_carrier_titles_2 = 0x80091CB7u;
constexpr u32 belt_carrier_titles_3 = 0x80091CB8u;
constexpr u32 belt_carrier_costumes = 0x80097EB8u;
constexpr u32 match_flags = 0x80097EC0u;
constexpr u32 saved_progress_kind = 0x80097EC8u;
constexpr u32 story_chapter = 0x80097ED0u;
constexpr u32 story_championship = 0x80097ED1u;
constexpr u32 scene_choice = 0x80097ED2u;
constexpr u32 story_retries_used = 0x80097ED3u;
constexpr u32 story_node = 0x80097ED4u;
constexpr u32 story_phase = 0x80097ED6u;
constexpr u32 story_money = 0x80097ED8u;
constexpr u32 story_money_won = 0x80097EDCu;
constexpr u32 story_money_before = 0x80097EE0u;
constexpr u32 story_next_node = 0x80097EE4u;
constexpr u32 story_scene = 0x80097EE8u;
constexpr u32 story_scene_victory_scene = 0x80097EEAu;
constexpr u32 story_champion = 0x80097EECu;
constexpr u32 story_partner = 0x80097EEEu;
constexpr u32 story_participant = 0x80097EF0u;
constexpr u32 story_partner_participant = 0x80097EF2u;
constexpr u32 story_previous_participant = 0x80097EF4u;
constexpr u32 story_cast_costumes = 0x80097EFCu;
constexpr u32 story_partner_costume = 0x80097EFDu;
constexpr u32 story_participant_costume = 0x80097EFEu;
constexpr u32 story_partner_participant_costume = 0x80097EFFu;
constexpr u32 story_previous_participant_costume = 0x80097F00u;
constexpr u32 story_champion_slot_extras = 0x80097F04u;
constexpr u32 story_champion_slot_extras_1 = 0x80097F0Cu;
constexpr u32 story_node_now = 0x80097F14u;
constexpr u32 story_chapter_men = 0x80097F18u;
constexpr u32 story_chart_links_by_chapter = 0x80097F7Bu;
constexpr u32 story_chart_links = 0x80097F7Cu;
constexpr u32 story_chart_links_9 = 0x80097F85u;
constexpr u32 story_nodes_seen = 0x80097F86u;
constexpr u32 venue_mode = 0x80097FD8u;
constexpr u32 entrant_match_records = 0x80097FE0u;
constexpr u32 entrant_record_size = 0x80097FE1u;
constexpr u32 entrant_record_weight = 0x80097FE2u;
constexpr u32 slot_moveset_source_records = 0x80097FE4u;
constexpr u32 entrant_record_movesets = 0x8009809Cu;
constexpr u32 entrant_record_name = 0x800980BCu;
constexpr u32 entrant_record_short_name = 0x800980D1u;
constexpr u32 entrant_record_packed_looks = 0x800980DCu;
constexpr u32 pif_ram_buffer = 0x8009ECD0u;
constexpr u32 pif_buffer_last_word = 0x8009ED08u;
constexpr u32 pif_buffer_status = 0x8009ED0Cu;
constexpr u32 front_end_timer = 0x8009ED18u;
constexpr u32 front_end_actor_mode = 0x8009ED1Cu;
constexpr u32 pi_domain2_handle_type = 0x8009ED2Cu;
constexpr u32 pi_domain2_handle_latency = 0x8009ED2Du;
constexpr u32 pi_domain2_handle_page_size = 0x8009ED2Eu;
constexpr u32 pi_domain2_handle_release = 0x8009ED2Fu;
constexpr u32 pi_domain2_handle_pulse = 0x8009ED30u;
constexpr u32 animation_sound_events = 0x8009EDD4u;

// === Match Flags & Rules: setup, results, brackets [0x8009EDD8 - 0x800BD929] ===
//     text records, last-match stats, result bits, brackets, card, button layouts, tournament entries, options, select picks, match rules, object shapes, entrant ids, card matches
constexpr u32 text_records = 0x8009EDD8u;
constexpr u32 audio_dma_alt_pi_handle = 0x8009FDE4u;
constexpr u32 locked_weapon_bits = 0x8009FDEAu;
constexpr u32 os_vi_interrupt_count = 0x8009FDECu;
constexpr u32 match_finish_area = 0x8009FDF1u;
constexpr u32 last_match_minutes = 0x8009FDF2u;
constexpr u32 last_match_seconds = 0x8009FDF3u;
constexpr u32 match_event_bits = 0x8009FE68u;
constexpr u32 time_limit = 0x8009FE6Cu;
constexpr u32 gb_pak_timer_message = 0x8009FE70u;
constexpr u32 object_texture_animations = 0x8009FF78u;
constexpr u32 game_loop_route_flags = 0x800A10B0u;
constexpr u32 save_screen_kind = 0x800A10D4u;
constexpr u32 kept_rumble_last_entrant = 0x800A10E0u;
constexpr u32 controller_channels = 0x800A10E4u;
constexpr u32 match_result_bits = 0x800A10ECu;
constexpr u32 match_song = 0x800A10F0u;
constexpr u32 match_venue = 0x800A10F1u;
constexpr u32 tournament_phase = 0x800A10F8u;
constexpr u32 bracket_half_b = 0x800A10FCu;
constexpr u32 bracket_half_a = 0x800A1100u;
constexpr u32 result_reveal_phase = 0x800A1108u;
constexpr u32 result_reveal_progress = 0x800A110Cu;
constexpr u32 result_reveal_progress_low_byte = 0x800A110Fu;
constexpr u32 result_reveal_step = 0x800A1110u;
constexpr u32 bracket_match = 0x800A1114u;
constexpr u32 bracket_match_low_byte = 0x800A1117u;
constexpr u32 tournament_current_match_record = 0x800A1118u;
constexpr u32 os_current_time_high = 0x800A1120u;
constexpr u32 os_current_time_low = 0x800A1124u;
constexpr u32 page_colour = 0x800A3E31u;
constexpr u32 title_0_holder = 0x800A3EB2u;
constexpr u32 title_reign_count = 0x800A3EE0u;
constexpr u32 title_0_state = 0x800A3EE2u;
constexpr u32 pi_access_queue = 0x800A4020u;
constexpr u32 card_current_match = 0x800A5710u;
constexpr u32 pi_domain1_handle_type = 0x800A5FB4u;
constexpr u32 pi_domain1_handle_latency = 0x800A5FB5u;
constexpr u32 pi_domain1_handle_page_size = 0x800A5FB6u;
constexpr u32 pi_domain1_handle_release = 0x800A5FB7u;
constexpr u32 pi_domain1_handle_pulse = 0x800A5FB8u;
constexpr u32 match_move_records = 0x800A6040u;
constexpr u32 match_kind_class = 0x800A8440u;
constexpr u32 match_result_entries = 0x800A84B4u;
constexpr u32 result_time_minutes = 0x800A84C0u;
constexpr u32 result_time_seconds = 0x800A84C2u;
constexpr u32 result_finish_move = 0x800A84C4u;
constexpr u32 match_result_entry_bits = 0x800A84C8u;
constexpr u32 tournament_match_records = 0x800A84F8u;
constexpr u32 tournament_match_seconds = 0x800A84F9u;
constexpr u32 bracket_match_result = 0x800A84FAu;
constexpr u32 tournament_match_text_code = 0x800A84FCu;
constexpr u32 bracket_match_entrant_a = 0x800A84FEu;
constexpr u32 bracket_match_entrant_b = 0x800A84FFu;
constexpr u32 front_end_sequence = 0x800A872Cu;
constexpr u32 entrance_match_code_word = 0x800A8730u;
constexpr u32 entrance_match_standing_code = 0x800A8731u;
constexpr u32 gb_pak_timer = 0x800A8738u;
constexpr u32 pif_last_command = 0x800A8758u;
constexpr u32 button_layouts = 0x800A8760u;
constexpr u32 button_layout_value_1 = 0x800A8761u;
constexpr u32 button_layout_value_2 = 0x800A8762u;
constexpr u32 button_layout_value_3 = 0x800A8763u;
constexpr u32 button_layout_value_4 = 0x800A8764u;
constexpr u32 button_layout_value_5 = 0x800A8765u;
constexpr u32 button_layout_value_6 = 0x800A8766u;
constexpr u32 button_layout_value_7 = 0x800A8767u;
constexpr u32 result_entry = 0x800A8784u;
constexpr u32 tournament_name_text = 0x800A87B0u;
constexpr u32 entrant_team_names = 0x800A87CAu;
constexpr u32 tournament_entry_superstars = 0x800A87D8u;
constexpr u32 tournament_entry_partner_superstars = 0x800A87DAu;
constexpr u32 tournament_entry_costumes = 0x800A87DCu;
constexpr u32 tournament_entry_partner_costumes = 0x800A87DDu;
constexpr u32 tournament_kind = 0x800A894Cu;
constexpr u32 os_timer_counter = 0x800A8950u;
constexpr u32 audio_dma_rom_off_flags = 0x800A8954u;
constexpr u32 camera_area = 0x800A8968u;
constexpr u32 model_build_area_change = 0x800A8970u;
constexpr u32 after_match_kind_queue = 0x800A9344u;
constexpr u32 after_match_kind_queue_1 = 0x800A9345u;
constexpr u32 mall_discount_level = 0x800A9350u;
constexpr u32 arena_shake_offset = 0x800A9352u;
constexpr u32 entrant_costumes = 0x800A9358u;
constexpr u32 save_request = 0x800A93C4u;
constexpr u32 save_request_low_byte = 0x800A93C7u;
constexpr u32 n_audio_globals = 0x800A93C8u;
constexpr u32 save_state = 0x800A9418u;
constexpr u32 heap_blocks_in_use = 0x800A945Cu;
constexpr u32 pending_page_change = 0x800A9460u;
constexpr u32 menu_byte_9461 = 0x800A9461u;
constexpr u32 count_out_kind = 0x800A9462u;
constexpr u32 option_9468 = 0x800A9468u;
constexpr u32 option_9469 = 0x800A9469u;
constexpr u32 option_946a = 0x800A946Au;
constexpr u32 camera_mode_option = 0x800A946Bu;
constexpr u32 sound_mode_option = 0x800A946Cu;
constexpr u32 sound_screen_middle_option = 0x800A946Du;
constexpr u32 music_volume_option = 0x800A946Eu;
constexpr u32 select_arena = 0x800A946Fu;
constexpr u32 option_byte_8 = 0x800A9470u;
constexpr u32 pfs_inode_cache = 0x800A9478u;
constexpr u32 menu_context = 0x800A9578u;
constexpr u32 story_belt = 0x800A9579u;
constexpr u32 match_type = 0x800A957Cu;
constexpr u32 wobble_counter = 0x800A9580u;
constexpr u32 picks_wanted = 0x800A9582u;
constexpr u32 select_cursor = 0x800A9584u;
constexpr u32 select_shown_page = 0x800A9586u;
constexpr u32 select_costume = 0x800A9588u;
constexpr u32 entrant_count = 0x800A958Au;
constexpr u32 entrant_count_low_byte = 0x800A958Bu;
constexpr u32 mode_number = 0x800A958Cu;
constexpr u32 bracket_entrant_a = 0x800A958Eu;
constexpr u32 bracket_entrant_b = 0x800A9590u;
constexpr u32 select_slide_offset = 0x800A9592u;
constexpr u32 bracket_scroll_y = 0x800A9594u;
constexpr u32 select_slide_speed = 0x800A9596u;
constexpr u32 bracket_scroll_speed = 0x800A9598u;
constexpr u32 select_picks = 0x800A95A0u;
constexpr u32 select_pick_costume = 0x800A95A2u;
constexpr u32 select_pick_controller = 0x800A95A3u;
constexpr u32 select_pick_extras = 0x800A95A4u;
constexpr u32 select_pick_1 = 0x800A95ACu;
constexpr u32 select_pick_costume_1 = 0x800A95AEu;
constexpr u32 select_pick_controller_1 = 0x800A95AFu;
constexpr u32 select_pick_extras_1 = 0x800A95B0u;
constexpr u32 select_pick_controller_4 = 0x800A95D3u;
constexpr u32 select_pick_controller_5 = 0x800A95DFu;
constexpr u32 entrant_standings = 0x800A97F8u;
constexpr u32 select_picks_controller_end = 0x800A97FBu;
constexpr u32 entrant_order = 0x800A9808u;
constexpr u32 entrant_order_1 = 0x800A9809u;
constexpr u32 gb_pak_timer_queue = 0x800A98C8u;
constexpr u32 entrant_difficulty = 0x800A98E0u;
constexpr u32 match_rules = 0x800A9950u;
constexpr u32 audio_globals = 0x800A9958u;
constexpr u32 reverb_sections_buffer = 0x800A9968u;
constexpr u32 reverb_delay_line_buffer = 0x800A996Cu;
constexpr u32 reverb_resampler = 0x800A9970u;
constexpr u32 reverb_resampler_state = 0x800A9974u;
constexpr u32 reverb_low_pass = 0x800A9978u;
constexpr u32 reverb_low_pass_state = 0x800A997Cu;
constexpr u32 belt_carrier_superstars = 0x800A9984u;
constexpr u32 pak_pif_buffer = 0x800A9C30u;
constexpr u32 pak_pif_status = 0x800A9C6Cu;
constexpr u32 object_shape_kind_entry = 0x800A9C71u;
constexpr u32 object_shape_holder = 0x800A9C72u;
constexpr u32 object_shape_turn_y = 0x800A9C8Cu;
constexpr u32 object_shape_world_x = 0x800A9C90u;
constexpr u32 object_shape_release_y = 0x800A9C94u;
constexpr u32 object_shape_release_z = 0x800A9C98u;
constexpr u32 object_shape_points = 0x800A9C9Cu;
constexpr u32 object_shape_point_y = 0x800A9CA0u;
constexpr u32 object_shape_point_z = 0x800A9CA4u;
constexpr u32 object_shape_3_x = 0x800A9E18u;
constexpr u32 object_shape_3_z = 0x800A9E20u;
constexpr u32 object_shape_6_done = 0x800A9FB8u;
constexpr u32 object_shape_6_kind_entry = 0x800A9FB9u;
constexpr u32 object_shape_6_holder = 0x800A9FBAu;
constexpr u32 object_shape_6_kind = 0x800A9FBBu;
constexpr u32 object_shape_6_x = 0x800A9FBCu;
constexpr u32 object_shape_6_y = 0x800A9FC0u;
constexpr u32 object_shape_6_z = 0x800A9FC4u;
constexpr u32 object_shape_6_angle_1 = 0x800A9FC8u;
constexpr u32 object_shape_6_angle_2 = 0x800A9FCCu;
constexpr u32 object_shape_6_angle_3 = 0x800A9FD0u;
constexpr u32 object_shape_6_turn_y = 0x800A9FD4u;
constexpr u32 rules_page_choices = 0x800AA044u;
constexpr u32 rules_page_choice_1 = 0x800AA045u;
constexpr u32 rules_page_choice_2 = 0x800AA046u;
constexpr u32 rules_page_choice_3 = 0x800AA047u;
constexpr u32 rules_page_choice_4 = 0x800AA048u;
constexpr u32 rules_page_choice_5 = 0x800AA049u;
constexpr u32 rules_page_choice_6 = 0x800AA04Au;
constexpr u32 rules_page_choice_7 = 0x800AA04Bu;
constexpr u32 rules_page_choice_8 = 0x800AA04Cu;
constexpr u32 rules_page_choice_9 = 0x800AA04Du;
constexpr u32 rules_page_choice_10 = 0x800AA04Eu;
constexpr u32 rules_page_choice_11 = 0x800AA04Fu;
constexpr u32 kept_elimination_bits_w0 = 0x800AA068u;
constexpr u32 kept_elimination_bits_w1 = 0x800AA06Cu;
constexpr u32 kept_elimination_bits_w2 = 0x800AA070u;
constexpr u32 kept_elimination_bits_w3 = 0x800AA074u;
constexpr u32 card = 0x800AA088u;
constexpr u32 entrant_ids = 0x800BD4D0u;
constexpr u32 entrant_ids_4 = 0x800BD4D8u;
constexpr u32 entrant_ids_100 = 0x800BD598u;
constexpr u32 venue = 0x800BD5A0u;
constexpr u32 card_preset = 0x800BD5A1u;
constexpr u32 story_cast_belts = 0x800BD5A2u;
constexpr u32 story_cast_belts_1 = 0x800BD5A3u;
constexpr u32 story_cast_belts_2 = 0x800BD5A4u;
constexpr u32 story_cast_belts_3 = 0x800BD5A5u;
constexpr u32 card_entries = 0x800BD5A8u;
constexpr u32 card_matches_in_use = 0x800BD5AAu;
constexpr u32 card_match_superstar_1 = 0x800BD5ACu;
constexpr u32 card_match_superstar_2 = 0x800BD5AEu;
constexpr u32 card_match_superstar_3 = 0x800BD5B0u;
constexpr u32 card_match_costume_0 = 0x800BD5B2u;
constexpr u32 card_match_costume_1 = 0x800BD5B3u;
constexpr u32 card_match_costume_2 = 0x800BD5B4u;
constexpr u32 card_match_costume_3 = 0x800BD5B5u;
constexpr u32 card_entry_rules = 0x800BD5B7u;
constexpr u32 card_match_result = 0x800BD5C6u;
constexpr u32 text_cast_names = 0x800BD900u;
constexpr u32 text_cast_names_7 = 0x800BD90Eu;
constexpr u32 flag_bits = 0x800BD910u;
constexpr u32 flag_bits_last_byte = 0x800BD928u;
constexpr u32 tag_out_of_place_limit_choice = 0x800BD929u;

// === Front-End / Menus: overlay state and tables [0x800BD930 - 0x800F8B90] ===
//     front-end frame and clock, scene layers, letterbox, tint quads, rules / preset / save field widths, pak note, actor stances, move pages and names
constexpr u32 si_access_queue = 0x800BD930u;
constexpr u32 picks_placed = 0x800BD948u;
constexpr u32 graphics_rom_block = 0x800BD94Cu;
constexpr u32 page_colour_frames = 0x800BD950u;
constexpr u32 audio_heap_memory = 0x800BD960u;
constexpr u32 front_end_frame_count = 0x800F2950u;
constexpr u32 connected_controllers = 0x800F2954u;
constexpr u32 backdrop_border = 0x800F2958u;
constexpr u32 scene_fade_value = 0x800F295Cu;
constexpr u32 scene_fade_level_byte = 0x800F295Fu;
constexpr u32 front_end_clock_high = 0x800F2960u;
constexpr u32 front_end_clock_low = 0x800F2964u;
constexpr u32 front_end_clock_before_high = 0x800F2968u;
constexpr u32 front_end_clock_before_low = 0x800F296Cu;
constexpr u32 menu_backdrop_shown = 0x800F2970u;
constexpr u32 front_end_frame_buffer = 0x800F2974u;
constexpr u32 front_end_frames_drawn = 0x800F2978u;
constexpr u32 menu_ambience_handle = 0x800F297Cu;
constexpr u32 menu_ambience_volume = 0x800F2980u;
constexpr u32 front_end_empty_text = 0x800F3684u;
constexpr u32 scene_layer_bone_vertices = 0x800F3688u;
constexpr u32 scene_layer_bone_display_list = 0x800F36C8u;
constexpr u32 scene_shared_display_list = 0x800F3840u;
constexpr u32 menu_row_object_vertices = 0x800F38C0u;
constexpr u32 menu_row_bone_display_list = 0x800F3930u;
constexpr u32 letterbox_bar_edges = 0x800F3994u;
constexpr u32 date_text_unset = 0x800F399Cu;
constexpr u32 eighths_text_unset = 0x800F39A8u;
constexpr u32 price_text_unset = 0x800F39B4u;
constexpr u32 menu_tint_palettes = 0x800F39C0u;
constexpr u32 tint_quad_colours = 0x800F3B20u;
constexpr u32 tint_quad_colour_red = 0x800F3B21u;
constexpr u32 tint_quad_colour_green = 0x800F3B22u;
constexpr u32 wobble_table = 0x800F3B3Cu;
constexpr u32 front_end_layer_vertices = 0x800F3BC0u;
constexpr u32 front_end_sprite_display_list = 0x800F3DA0u;
constexpr u32 editor_preview_video_list = 0x800F50CCu;
constexpr u32 profile_choice_text_ids = 0x800F50D2u;
constexpr u32 profile_choice_rows = 0x800F5384u;
constexpr u32 entrance_style_query_7f_map = 0x800F53C0u;
constexpr u32 entrance_style_query_80_map = 0x800F54DCu;
constexpr u32 effects_flag = 0x800F5510u;
constexpr u32 menu_camera_fov = 0x800F5590u;
constexpr u32 camera_shot_memory = 0x800F5594u;
constexpr u32 menu_start_camera_moves = 0x800F5CF0u;
constexpr u32 rules_field_lists = 0x800F5DECu;
constexpr u32 rules_slot_kinds = 0x800F5E04u;
constexpr u32 default_option_bytes = 0x800F5E14u;
constexpr u32 story_record_bit_widths = 0x800F5E1Cu;
constexpr u32 card_entry_rules_kinds = 0x800F5E24u;
constexpr u32 preset_field_widths = 0x800F5E38u;
constexpr u32 preset_bit_width_9 = 0x800F5E41u;
constexpr u32 preset_bit_width_10 = 0x800F5E42u;
constexpr u32 preset_bit_width_11 = 0x800F5E43u;
constexpr u32 preset_bit_width_12 = 0x800F5E44u;
constexpr u32 title_save_bit_widths = 0x800F5E48u;
constexpr u32 costume_save_bit_width_0 = 0x800F5E50u;
constexpr u32 costume_save_bit_width_1 = 0x800F5E51u;
constexpr u32 costume_save_bit_width_2 = 0x800F5E52u;
constexpr u32 costume_save_bit_width_3 = 0x800F5E53u;
constexpr u32 pak_note_name = 0x800F5E54u;
constexpr u32 pak_note_extension = 0x800F5E64u;
constexpr u32 rules_presets = 0x800F5E78u;
constexpr u32 default_button_layout = 0x800F6124u;
constexpr u32 superstar_extra_data_block = 0x800F612Cu;
constexpr u32 superstar_side_table_b = 0x800F6130u;
constexpr u32 save_image = 0x800F6134u;
constexpr u32 save_lock_queue = 0x800F6138u;
constexpr u32 pak_notes = 0x800F613Cu;
constexpr u32 pak_char_to_text_table = 0x800F6140u;
constexpr u32 actor_stance_animations = 0x800F6250u;
constexpr u32 actor_stance_animations_flag_10 = 0x800F6260u;
constexpr u32 actor_stance_animations_flag_20 = 0x800F6270u;
constexpr u32 actor_stance_animations_flag_40 = 0x800F6280u;
constexpr u32 actor_stance_animations_flag_80 = 0x800F6290u;
constexpr u32 actor_stance_animations_flag_100 = 0x800F62A0u;
constexpr u32 actor_stance_animations_flag_200 = 0x800F62B0u;
constexpr u32 actor_after_end_pose_animations = 0x800F62C0u;
constexpr u32 scene_weapon_object_kinds = 0x800F6330u;
constexpr u32 actors_load_at_once = 0x800F6350u;
constexpr u32 actor_load_lock = 0x800F6364u;
constexpr u32 actor_mode_last_frame = 0x800F6368u;
constexpr u32 title_default_holders = 0x800F6370u;
constexpr u32 title_default_partners = 0x800F6372u;
constexpr u32 moveset_ability_widths = 0x800F6390u;
constexpr u32 moveset_ability_widths_end = 0x800F63C6u;
constexpr u32 move_group_slot_counts = 0x800F6602u;
constexpr u32 move_group_slot_lists = 0x800F6604u;
constexpr u32 moves_page_entry_count = 0x800F6702u;
constexpr u32 move_page_first_groups = 0x800F6708u;
constexpr u32 move_page_group_counts = 0x800F6709u;
constexpr u32 moves_page_category_texts = 0x800F670Au;
constexpr u32 moves_slot_pair_list = 0x800F6724u;
constexpr u32 moves_slot_pair_partners = 0x800F6725u;
constexpr u32 move_preview_staging_words = 0x800F6734u;
constexpr u32 move_preview_list_classes = 0x800F6768u;
constexpr u32 moves_slots_without_marks = 0x800F67F0u;
constexpr u32 slot_move_positions = 0x800F6850u;
constexpr u32 actor_moveset_slot_list = 0x800F69B0u;
constexpr u32 moveset_slot_list_numbers = 0x800F6B68u;
constexpr u32 moveset_move_slot_widths = 0x800F6B6Cu;
constexpr u32 moveset_kind_slot_lists = 0x800F6ED8u;
constexpr u32 moveset_move_slot_widths_end = 0x800F6EDCu;
constexpr u32 move_animation_table = 0x800F6EE4u;
constexpr u32 move_name_banks = 0x800F87ECu;
constexpr u32 move_name_bank_1 = 0x800F87F0u;
constexpr u32 move_name_bank_2 = 0x800F87F4u;
constexpr u32 move_name_bank_3 = 0x800F87F8u;
constexpr u32 move_name_bank_4 = 0x800F87FCu;
constexpr u32 move_slot_names_file = 0x800F8800u;
constexpr u32 choice_moves = 0x800F8804u;
constexpr u32 slot_choice_lists = 0x800F8808u;
constexpr u32 move_records_8 = 0x800F880Cu;
constexpr u32 message_page_texts = 0x800F8B28u;
constexpr u32 league_tie_second_lines = 0x800F8B90u;

// === Story & Championships: story script data [0x800F8BA0 - 0x80103860] ===
//     story value codes, substitutes, championship nodes, branches, demo sets, panel scripts, rumble history, story text
constexpr u32 story_value_codes = 0x800F8BA0u;
constexpr u32 story_level_first_extras = 0x800F8BC4u;
constexpr u32 story_level_part_healths = 0x800F8BCCu;
constexpr u32 belt_challenger_casts = 0x800F8BD4u;
constexpr u32 story_substitute_ids = 0x800F8C04u;
constexpr u32 story_substitute_replacements = 0x800F8C06u;
constexpr u32 story_free_pick_pools = 0x800F8D84u;
constexpr u32 story_match_kind_man_counts = 0x800F8D98u;
constexpr u32 story_branch_flag_bits = 0x800F8DACu;
constexpr u32 story_title_cleared_flag_bits = 0x800F8DBCu;
constexpr u32 story_championship_first_nodes = 0x800F8E90u;
constexpr u32 story_championship_defence_nodes = 0x800F8E92u;
constexpr u32 story_chapter_starts = 0x800F8E94u;
constexpr u32 story_phase_button_labels = 0x800F8F70u;
constexpr u32 story_node_branch_index = 0x800F8FACu;
constexpr u32 story_branches = 0x800FA720u;
constexpr u32 story_cast_parts = 0x800FBE68u;
constexpr u32 story_cast_part_words = 0x800FBE72u;
constexpr u32 scene_cast_part_starts = 0x80102030u;
constexpr u32 demo_match_records = 0x80102998u;
constexpr u32 title_demo_set_first = 0x80102AE4u;
constexpr u32 title_demo_set_end = 0x80102AE5u;
constexpr u32 demo_rumble_entrants = 0x80102AF8u;
constexpr u32 story_page_word = 0x80102B38u;
constexpr u32 story_empty_text = 0x80102B40u;
constexpr u32 story_panel_set_scripts = 0x80102BDCu;
constexpr u32 big_font_characters = 0x80103164u;
constexpr u32 date_separator_text = 0x80103280u;
constexpr u32 pak_note_empty_text = 0x801032D0u;
constexpr u32 story_role_man_defaults = 0x80103660u;
constexpr u32 rumble_history_order_start = 0x801036C0u;
constexpr u32 story_page_phase_jump_table = 0x801037A8u;
constexpr u32 choice_cursor_text = 0x80103800u;
constexpr u32 story_money_plus_text = 0x80103818u;
constexpr u32 item_list_loaded_file = 0x80103860u;

// === Front-End / Menus: camera, pak, previews, part editing [0x80103870 - 0x801066DC] ===
//     unlock list, menu camera, pak notes, league standings, story panels and chart, sprite cache, light colour, rematch, preview men, part choices, entrance actors, pads
constexpr u32 unlock_list_file_buffer = 0x80103870u;
constexpr u32 menu_camera_moves = 0x80104470u;
constexpr u32 menu_camera = 0x80104478u;
constexpr u32 menu_camera_y = 0x8010447Cu;
constexpr u32 menu_camera_z = 0x80104480u;
constexpr u32 menu_camera_angles = 0x80104484u;
constexpr u32 menu_camera_angle_2 = 0x80104488u;
constexpr u32 menu_camera_angle_3 = 0x8010448Cu;
constexpr u32 menu_camera_eye = 0x80104490u;
constexpr u32 menu_camera_eye_y = 0x80104494u;
constexpr u32 menu_camera_eye_z = 0x80104498u;
constexpr u32 menu_camera_target = 0x8010449Cu;
constexpr u32 menu_camera_target_y = 0x801044A0u;
constexpr u32 menu_camera_target_z = 0x801044A4u;
constexpr u32 menu_camera_kept_turn = 0x801044A8u;
constexpr u32 menu_camera_kept_turn_1 = 0x801044ACu;
constexpr u32 menu_camera_kept_turn_2 = 0x801044B0u;
constexpr u32 menu_camera_focus = 0x801044B4u;
constexpr u32 menu_camera_focus_y = 0x801044B8u;
constexpr u32 menu_camera_focus_z = 0x801044BCu;
constexpr u32 menu_camera_angles_copy = 0x801044C0u;
constexpr u32 menu_camera_angles_copy_1 = 0x801044C4u;
constexpr u32 menu_camera_angles_copy_2 = 0x801044C8u;
constexpr u32 menu_camera_move = 0x801044D4u;
constexpr u32 menu_camera_focus_state = 0x801044D8u;
constexpr u32 menu_camera_path_times = 0x801044F8u;
constexpr u32 menu_camera_path_counts = 0x80104510u;
constexpr u32 menu_camera_path_directions = 0x80104528u;
constexpr u32 menu_camera_path_direction_5 = 0x8010453Cu;
constexpr u32 menu_camera_values = 0x80104540u;
constexpr u32 menu_camera_value_y = 0x80104544u;
constexpr u32 menu_camera_value_z = 0x80104548u;
constexpr u32 menu_camera_value_angle_x = 0x8010454Cu;
constexpr u32 menu_camera_value_angle_y = 0x80104550u;
constexpr u32 menu_camera_value_angle_z = 0x80104554u;
constexpr u32 menu_camera_path_points = 0x80104560u;
constexpr u32 pfs_result = 0x80104BC8u;
constexpr u32 pak_note_number = 0x80104BCCu;
constexpr u32 pak_buffer = 0x80104BD0u;
constexpr u32 gb_save_buffer = 0x80104BD4u;
constexpr u32 pak_free_space_last = 0x80104BD8u;
constexpr u32 pak_notes_used = 0x80104BDCu;
constexpr u32 pak_note_table_size = 0x80104BE0u;
constexpr u32 yes_no_choice = 0x80104BF0u;
constexpr u32 pak_notes_state = 0x80104BF4u;
constexpr u32 pak_notes_pak = 0x80104BF8u;
constexpr u32 save_problem_bit9_kept = 0x80104BFCu;
constexpr u32 yes_no_sound = 0x80104C00u;
constexpr u32 message_shown = 0x80104C04u;
constexpr u32 league_standings_rows = 0x80104C08u;
constexpr u32 league_standings_entrant = 0x80104C09u;
constexpr u32 league_standings_row_1_place = 0x80104C0Au;
constexpr u32 league_standings_row_2_place = 0x80104C0Cu;
constexpr u32 story_result_money_counted = 0x80104C20u;
constexpr u32 big_font_picture = 0x80104C48u;
constexpr u32 story_panels = 0x80104C50u;
constexpr u32 story_panel_targets = 0x80104C52u;
constexpr u32 story_panel_counters = 0x80104C56u;
constexpr u32 number_digits_buffer = 0x80104CB8u;
constexpr u32 menu_camera_angle = 0x80104CD0u;
constexpr u32 scene_cast_values = 0x80104CD8u;
constexpr u32 scene_cast_value_1 = 0x80104CDCu;
constexpr u32 story_chart_row_link_starts = 0x80104CF0u;
constexpr u32 story_chart_row_link_starts_end = 0x80104CFAu;
constexpr u32 front_end_controller = 0x80104CFCu;
constexpr u32 choice_list_kept_choice = 0x80104D08u;
constexpr u32 choice_list_value_1 = 0x80104D0Au;
constexpr u32 choice_list_value_2 = 0x80104D0Cu;
constexpr u32 choice_list_value_3 = 0x80104D0Eu;
constexpr u32 choice_list_value_4 = 0x80104D10u;
constexpr u32 parameters_page_points_left = 0x80104D12u;
constexpr u32 entrance_fade_target = 0x80104D24u;
constexpr u32 unpacked_slots = 0x80104D28u;
constexpr u32 sprite_cache_pictures = 0x80104D34u;
constexpr u32 sprite_cache_keeps = 0x80104D38u;
constexpr u32 sprite_cache_flags = 0x80104D3Cu;
constexpr u32 story_chart_widest = 0x80105530u;
constexpr u32 profile_field_text_buffer = 0x80105538u;
constexpr u32 keyboard_buffer = 0x8010555Au;
constexpr u32 front_end_root_bone = 0x801055C0u;
constexpr u32 effect_group_bone_child = 0x801055C4u;
constexpr u32 effect_group_bone_matrix = 0x801055DCu;
constexpr u32 preview_man_animation = 0x801056A8u;
constexpr u32 preview_man_animation_2 = 0x801056ACu;
constexpr u32 moves_page_used_groups = 0x801056B8u;
constexpr u32 story_chart_scroll_step_2 = 0x801056C8u;
constexpr u32 effect_group = 0x801056CCu;
constexpr u32 screen_fade = 0x801056D0u;
constexpr u32 light_colour_red = 0x801056D4u;
constexpr u32 light_colour_green = 0x801056D6u;
constexpr u32 light_colour_blue = 0x801056D8u;
constexpr u32 light_colour_excess = 0x801056DAu;
constexpr u32 editor_preview_flags = 0x801056DCu;
constexpr u32 actor_mode = 0x801056E0u;
constexpr u32 actor_light_strength = 0x801056E8u;
constexpr u32 streamed_picture_slot_files = 0x801056F0u;
constexpr u32 streamed_picture_slot_pictures = 0x801056F4u;
constexpr u32 streamed_picture_slot_flags = 0x801056FCu;
constexpr u32 move_preview_flags = 0x80105814u;
constexpr u32 moveset_query_move_list_ptr = 0x80105818u;
constexpr u32 sprite_fades = 0x8010581Cu;
constexpr u32 menu_chain_bone_middle = 0x80105820u;
constexpr u32 menu_chain_bone_middle_next = 0x80105828u;
constexpr u32 menu_chain_bone_middle_vertices = 0x8010582Cu;
constexpr u32 menu_chain_bone_middle_display_list = 0x80105830u;
constexpr u32 menu_chain_bone_middle_draw_object = 0x80105834u;
constexpr u32 menu_chain_bone_middle_matrix = 0x8010583Cu;
constexpr u32 menu_root_bone = 0x80105900u;
constexpr u32 scene_root_bone_child = 0x80105904u;
constexpr u32 front_end_frame_records = 0x801059E0u;
constexpr u32 story_chart_rows = 0x801059F0u;
constexpr u32 last_front_end_controller = 0x801059F4u;
constexpr u32 part_choices = 0x80105A00u;
constexpr u32 part_choice_13 = 0x80105A0Du;
constexpr u32 part_choice_14 = 0x80105A0Eu;
constexpr u32 part_choice_15 = 0x80105A0Fu;
constexpr u32 part_choice_16 = 0x80105A10u;
constexpr u32 superstar_editor_heap_copy_6 = 0x80105A18u;
constexpr u32 story_chart_scroll_step = 0x80105A20u;
constexpr u32 rematch_costumes = 0x80105A30u;
constexpr u32 rematch_costume_1 = 0x80105A31u;
constexpr u32 rematch_costume_2 = 0x80105A32u;
constexpr u32 rematch_costume_3 = 0x80105A33u;
constexpr u32 menu_chain_bone_outer = 0x80105A38u;
constexpr u32 menu_chain_bone_outer_next = 0x80105A40u;
constexpr u32 menu_chain_bone_outer_vertices = 0x80105A44u;
constexpr u32 menu_chain_bone_outer_display_list = 0x80105A48u;
constexpr u32 menu_chain_bone_outer_draw_object = 0x80105A4Cu;
constexpr u32 menu_chain_bone_outer_matrix = 0x80105A54u;
constexpr u32 preview_man_turned_x = 0x80105B18u;
constexpr u32 preview_man_turned_y = 0x80105B1Au;
constexpr u32 preview_man_turned_z = 0x80105B1Cu;
constexpr u32 preview_actor_angles = 0x80105B1Eu;
constexpr u32 preview_man_places = 0x80105B20u;
constexpr u32 preview_man_0_y = 0x80105B22u;
constexpr u32 preview_man_0_z = 0x80105B24u;
constexpr u32 preview_man_angles = 0x80105B26u;
constexpr u32 preview_man_1_x = 0x80105B30u;
constexpr u32 preview_man_1_y = 0x80105B32u;
constexpr u32 preview_man_1_z = 0x80105B34u;
constexpr u32 preview_man_1_angle = 0x80105B36u;
constexpr u32 preview_man_2_x = 0x80105B40u;
constexpr u32 preview_man_2_y = 0x80105B42u;
constexpr u32 preview_man_2_z = 0x80105B44u;
constexpr u32 preview_man_2_angle = 0x80105B46u;
constexpr u32 preview_place_distance = 0x80105B48u;
constexpr u32 preview_place_angle = 0x80105B4Au;
constexpr u32 preview_place_distance_2 = 0x80105B4Cu;
constexpr u32 chart_scroll_target_x = 0x80105B58u;
constexpr u32 group_slots = 0x80105B64u;
constexpr u32 part_row_colour_choices = 0x80105B68u;
constexpr u32 streamed_picture_buffer = 0x80105B70u;
constexpr u32 front_end_layer_bones = 0x80105B80u;
constexpr u32 front_end_layer_bones_next = 0x80105B88u;
constexpr u32 scene_effects_slot_bone_list = 0x80105B90u;
constexpr u32 profile_name_buffer = 0x80105E18u;
constexpr u32 profile_short_name_text = 0x80105E3Au;
constexpr u32 rematch_superstars = 0x80105EA0u;
constexpr u32 rematch_superstar_1 = 0x80105EA2u;
constexpr u32 rematch_superstar_2 = 0x80105EA4u;
constexpr u32 rematch_superstar_3 = 0x80105EA6u;
constexpr u32 vs_backdrop_tile_files = 0x80105EA8u;
constexpr u32 vs_backdrop_tile_pictures = 0x80105EACu;
constexpr u32 vs_backdrop_tile_flags = 0x80105EB4u;
constexpr u32 scene_actors = 0x80106128u;
constexpr u32 front_end_level = 0x8010612Cu;
constexpr u32 camera_focus_blend = 0x80106138u;
constexpr u32 vs_tile_buffer = 0x80106140u;
constexpr u32 chart_scroll_target_y = 0x80106144u;
constexpr u32 moveset_copy = 0x80106148u;
constexpr u32 scene_frame_count = 0x80106158u;
constexpr u32 story_chart_branch_links = 0x80106160u;
constexpr u32 entrant_word = 0x80106260u;
constexpr u32 entrant_word_low_byte = 0x80106263u;
constexpr u32 cursor_part_choices = 0x80106268u;
constexpr u32 title_record_backup = 0x801062F0u;
constexpr u32 front_end_button_repeat_timers = 0x80106328u;
constexpr u32 entrance_partner_count = 0x80106370u;
constexpr u32 story_chart_row_nodes = 0x80106374u;
constexpr u32 scene_actor_part_states = 0x80106380u;
constexpr u32 part_saved_choice_1 = 0x80106381u;
constexpr u32 part_saved_choice_2 = 0x80106382u;
constexpr u32 part_saved_choice_3 = 0x80106383u;
constexpr u32 part_saved_choice_4 = 0x80106384u;
constexpr u32 part_saved_choice_5 = 0x80106385u;
constexpr u32 part_saved_choice_6 = 0x80106386u;
constexpr u32 part_saved_choice_7 = 0x80106387u;
constexpr u32 part_saved_choice_8 = 0x80106388u;
constexpr u32 part_saved_choice_9 = 0x80106389u;
constexpr u32 front_end_half_ticks = 0x80106428u;
constexpr u32 sorted_choice_list = 0x8010642Cu;
constexpr u32 group_slot_count = 0x80106430u;
constexpr u32 chart_scroll_x = 0x80106434u;
constexpr u32 entrance_other_actor_superstar_0 = 0x80106438u;
constexpr u32 entrance_other_actor_superstar_1 = 0x8010643Cu;
constexpr u32 entrance_other_actor_superstar_2 = 0x80106440u;
constexpr u32 entrance_other_actor_superstar_3 = 0x80106444u;
constexpr u32 sorted_choice_list_count = 0x80106448u;
constexpr u32 slot_lists = 0x8010644Cu;
constexpr u32 entrance_walk_path = 0x80106450u;
constexpr u32 entrance_walk_direction = 0x80106454u;
constexpr u32 entrance_walk_word_2 = 0x80106458u;
constexpr u32 entrance_walk_word_3 = 0x8010645Cu;
constexpr u32 match_men_layout = 0x80106460u;
constexpr u32 entrance_style = 0x80106464u;
constexpr u32 entrance_style_speed_byte = 0x80106465u;
constexpr u32 moves_page_group_count = 0x80106484u;
constexpr u32 front_end_effects_ready = 0x8010648Cu;
constexpr u32 text_items = 0x80106490u;
constexpr u32 slot_lists_saved_copy = 0x80106494u;
constexpr u32 scene_actor_light_vector = 0x8010649Cu;
constexpr u32 edited_moveset = 0x801064A8u;
constexpr u32 ko_move_count = 0x801064ACu;
constexpr u32 blood_move_count = 0x801064ADu;
constexpr u32 actor_modes = 0x801064B0u;
constexpr u32 actor_mode_1 = 0x801064B4u;
constexpr u32 actor_mode_2 = 0x801064B8u;
constexpr u32 actor_mode_3 = 0x801064BCu;
constexpr u32 front_end_frame_ticks = 0x801064C0u;
constexpr u32 story_match_extra_flags = 0x801064C4u;
constexpr u32 part_row_colour_bgr555 = 0x801064C6u;
constexpr u32 chart_scroll_y = 0x801064D8u;
constexpr u32 part_colours = 0x801064E0u;
constexpr u32 part_second_colours = 0x801064E1u;
constexpr u32 part_colours_part_13 = 0x801064FAu;
constexpr u32 part_second_colour_part_13 = 0x801064FBu;
constexpr u32 part_colours_part_15 = 0x801064FEu;
constexpr u32 part_colours_part_16 = 0x80106500u;
constexpr u32 edit_costume_record = 0x80106510u;
constexpr u32 scene_arena = 0x80106518u;
constexpr u32 previous_frame_image = 0x8010651Cu;
constexpr u32 unpacked_abilities = 0x80106520u;
constexpr u32 menu_chain_bone_inner = 0x80106530u;
constexpr u32 menu_chain_bone_inner_next = 0x80106538u;
constexpr u32 menu_chain_bone_inner_vertices = 0x8010653Cu;
constexpr u32 menu_chain_bone_inner_display_list = 0x80106540u;
constexpr u32 menu_chain_bone_inner_draw_object = 0x80106544u;
constexpr u32 menu_chain_bone_inner_matrix = 0x8010654Cu;
constexpr u32 scene_panel_set = 0x8010660Cu;
constexpr u32 league_end_question_done = 0x80106610u;
constexpr u32 intro_set = 0x80106614u;
constexpr u32 costume_copies = 0x80106618u;
constexpr u32 entrance_actor_phases = 0x80106620u;
constexpr u32 entrance_actor_phase_1 = 0x80106624u;
constexpr u32 entrance_actor_phase_2 = 0x80106628u;
constexpr u32 story_text_bank = 0x80106630u;
constexpr u32 front_end_pad_record = 0x80106638u;
constexpr u32 pad_held = 0x8010663Cu;
constexpr u32 pad_pressed = 0x8010663Eu;
constexpr u32 pad_repeat = 0x80106640u;
constexpr u32 pad_stick_x = 0x80106642u;
constexpr u32 pad_stick_y = 0x80106643u;
constexpr u32 button_row_label_set = 0x80106644u;
constexpr u32 front_end_pad_repeats = 0x80106646u;
constexpr u32 pak_reinit_flags = 0x80106658u;
constexpr u32 slot_move_list = 0x8010665Cu;
constexpr u32 scene_cast_costumes = 0x80106660u;
constexpr u32 scene_cast_costume_1 = 0x80106664u;
constexpr u32 scene_cast_costume_2 = 0x80106668u;
constexpr u32 scene_cast_costume_3 = 0x8010666Cu;
constexpr u32 picture_script_now = 0x80106674u;
constexpr u32 move_choice_list = 0x80106678u;
constexpr u32 scene_light_ambient = 0x80106680u;
constexpr u32 text_box_kind = 0x80106682u;
constexpr u32 actor_marks = 0x80106688u;
constexpr u32 actor_mark_1 = 0x8010668Cu;
constexpr u32 actor_mark_2 = 0x80106690u;
constexpr u32 field_choice_texts = 0x80106698u;
constexpr u32 text_box_state = 0x801066D8u;
constexpr u32 scene_men_count = 0x801066DCu;

// === Scene / Camera / Lighting [0x801066E0 - 0x80144733] ===
//     scene text and camera moves, entrance captions and walks, ring intros, scene scripts, intro sequence, effects, scene layers, video list, scene shots and fades, pause menu
constexpr u32 scene_text = 0x801066E0u;
constexpr u32 parameters_page_preset_values = 0x80106712u;
constexpr u32 parameters_page_preset_values_13 = 0x8010672Cu;
constexpr u32 scene_fixed_text_ids = 0x8010C494u;
constexpr u32 scene_fixed_text_styles = 0x8010C496u;
constexpr u32 scene_camera_moves = 0x80124148u;
constexpr u32 credits_roll_rows = 0x80124C18u;
constexpr u32 credits_roll_row_0_right_text = 0x80124C1Au;
constexpr u32 entrance_caption_frame_list = 0x80125150u;
constexpr u32 entrance_caption_venue_frames = 0x801254ACu;
constexpr u32 entrance_caption_belt_texts = 0x801254F0u;
constexpr u32 entrance_special_walk_paths = 0x801257DCu;
constexpr u32 ring_intro_codes_by_rule_byte = 0x801257E0u;
constexpr u32 ring_intro_codes_by_match_kind = 0x801257F0u;
constexpr u32 ring_intro_codes_by_time_limit = 0x801257F8u;
constexpr u32 ring_intro_codes = 0x80125808u;
constexpr u32 with_text_blank_texture = 0x8012581Cu;
constexpr u32 entrance_held_sound = 0x80125820u;
constexpr u32 video_time = 0x80125824u;
constexpr u32 entrance_phase_frames = 0x8012582Cu;
constexpr u32 entrance_walk_superstar_list = 0x80125830u;
constexpr u32 entrance_walk_superstar_list_path = 0x80125834u;
constexpr u32 scene_stage_by_scene = 0x80125870u;
constexpr u32 scene_animation_values = 0x8012588Cu;
constexpr u32 scene_animation_flags = 0x8012588Eu;
constexpr u32 scene_anim_camera_height_offsets = 0x80125980u;
constexpr u32 victory_scene_table = 0x80125988u;
constexpr u32 victory_scene_entry_3_superstar = 0x8012599Au;
constexpr u32 scene_marks = 0x801259ACu;
constexpr u32 championship_scene_text_files = 0x80125CC8u;
constexpr u32 scene_script_commands = 0x80125CF8u;
constexpr u32 scene_path_pointers = 0x8012E038u;
constexpr u32 actor_mark_table_x = 0x8012E060u;
constexpr u32 actor_mark_table_z = 0x8012E062u;
constexpr u32 actor_mark_table_facing = 0x8012E064u;
constexpr u32 intro_featured_name_texts = 0x8012E450u;
constexpr u32 intro_featured_name_styles = 0x8012E46Cu;
constexpr u32 name_ticker_vertices = 0x8012E560u;
constexpr u32 name_ticker_letters_base = 0x8012EB60u;
constexpr u32 name_ticker_text_end = 0x8012ECAEu;
constexpr u32 intro_layer_pictures_by_file = 0x8012ED20u;
constexpr u32 rock_catchphrase_pieces = 0x8012ED3Cu;
constexpr u32 rock_catchphrase_piece_1 = 0x8012ED40u;
constexpr u32 rock_catchphrase_piece_2 = 0x8012ED44u;
constexpr u32 intro_step_3_sound_cues = 0x8012FAF4u;
constexpr u32 intro_step_5_sound_cues = 0x8012FB7Cu;
constexpr u32 intro_scene_animations = 0x80130360u;
constexpr u32 intro_set_stages = 0x80130410u;
constexpr u32 intro_set_object_placements = 0x80130448u;
constexpr u32 intro_set_stage_effects = 0x80130468u;
constexpr u32 intro_logo_card_table = 0x8013111Cu;
constexpr u32 intro_entry_tick_counts = 0x801311F0u;
constexpr u32 intro_layer_vertices = 0x80131208u;
constexpr u32 intro_layer_display_list = 0x80131218u;
constexpr u32 effect_sprite_quad_vertices = 0x80131230u;
constexpr u32 effect_texture_file_runs = 0x8013134Eu;
constexpr u32 effect_finish_display_list = 0x80131360u;
constexpr u32 effect_colour_table = 0x80131408u;
constexpr u32 effect_colour_table_g = 0x80131409u;
constexpr u32 effect_colour_table_b = 0x8013140Au;
constexpr u32 effect_sprite_records = 0x801318A0u;
constexpr u32 effect_kind_3_sprite = 0x801318D0u;
constexpr u32 effect_kind_4_sprite = 0x801318E0u;
constexpr u32 effect_kind_5_sprite = 0x801318F0u;
constexpr u32 effect_burst_sprite = 0x80131930u;
constexpr u32 effect_burst_sprite_vertices = 0x80131934u;
constexpr u32 effect_burst_sprite_vertex_count = 0x80131938u;
constexpr u32 effect_kind_10_sprite = 0x80131940u;
constexpr u32 effect_kind_11_sprite = 0x80131950u;
constexpr u32 scene_effects_default_emitter = 0x80132DB0u;
constexpr u32 effect_particle_spin_angle = 0x80132DBCu;
constexpr u32 scene_effects_bank = 0x80132DC0u;
constexpr u32 cleared_looks_byte_3_by_superstar = 0x80132DD0u;
constexpr u32 scene_front_layer_bone = 0x801338E0u;
constexpr u32 scene_front_layer_bone_next = 0x801338E8u;
constexpr u32 scene_front_layer_bone_vertices = 0x801338ECu;
constexpr u32 scene_front_layer_bone_list = 0x801338F0u;
constexpr u32 scene_front_layer_bone_draw_object = 0x801338F4u;
constexpr u32 scene_front_layer_bone_matrix = 0x801338FCu;
constexpr u32 scene_middle_layer_bone = 0x801339C0u;
constexpr u32 scene_middle_layer_bone_next = 0x801339C8u;
constexpr u32 scene_middle_layer_bone_vertices = 0x801339CCu;
constexpr u32 scene_middle_layer_bone_list = 0x801339D0u;
constexpr u32 scene_middle_layer_bone_draw_object = 0x801339D4u;
constexpr u32 scene_middle_layer_bone_matrix = 0x801339DCu;
constexpr u32 scene_back_layer_bone = 0x80133AA0u;
constexpr u32 scene_back_layer_bone_next = 0x80133AA8u;
constexpr u32 scene_back_layer_bone_vertices = 0x80133AACu;
constexpr u32 scene_back_layer_bone_list = 0x80133AB0u;
constexpr u32 scene_back_layer_bone_draw_object = 0x80133AB4u;
constexpr u32 scene_back_layer_bone_matrix = 0x80133ABCu;
constexpr u32 entrance_frame_sound = 0x80133B80u;
constexpr u32 after_match_song = 0x80133B84u;
constexpr u32 entrance_step_time = 0x80133B88u;
constexpr u32 used_camera_shots = 0x80133B8Cu;
constexpr u32 entering_entrant = 0x80133B94u;
constexpr u32 entrance_shot_phase = 0x80133B98u;
constexpr u32 entrance_caption_sound_played = 0x80133B9Cu;
constexpr u32 after_match_flags = 0x80133BA0u;
constexpr u32 entrance_camera_focus_x = 0x80133BA8u;
constexpr u32 entrance_camera_focus_y = 0x80133BACu;
constexpr u32 entrance_camera_focus_z = 0x80133BB0u;
constexpr u32 entrance_camera_blend_left = 0x80133BB8u;
constexpr u32 fade_step = 0x80133BBCu;
constexpr u32 entrance_caption_text = 0x80133BC0u;
constexpr u32 entrance_caption_second_text = 0x80133BD1u;
constexpr u32 after_match_saved_names = 0x80133BE8u;
constexpr u32 after_match_saved_name_2 = 0x80133BFEu;
constexpr u32 after_match_table_entry_index = 0x80133C14u;
constexpr u32 video_entry = 0x80133C20u;
constexpr u32 video_list = 0x80133C28u;
constexpr u32 entrance_stage_style_bits = 0x80133C2Cu;
constexpr u32 entrance_stage_step_frames = 0x80133C30u;
constexpr u32 victory_scene = 0x80133C40u;
constexpr u32 scene_wait_count = 0x80133C42u;
constexpr u32 scene_waiting_command = 0x80133C44u;
constexpr u32 scene_skipped = 0x80133C46u;
constexpr u32 scene_onscreen_mask = 0x80133C48u;
constexpr u32 scene_shot_focus_x = 0x80133C50u;
constexpr u32 scene_shot_focus_y = 0x80133C54u;
constexpr u32 scene_shot_focus_z = 0x80133C58u;
constexpr u32 scene_shot_camera_arg = 0x80133C60u;
constexpr u32 scene_shot = 0x80133C68u;
constexpr u32 fade_step_b = 0x80133C70u;
constexpr u32 scene_fade_target = 0x80133C74u;
constexpr u32 scene_fade_step = 0x80133C78u;
constexpr u32 light_ease_step = 0x80133C7Cu;
constexpr u32 scene_question_text = 0x80133C80u;
constexpr u32 scene_entrance_sequence = 0x80133C84u;
constexpr u32 scene_song = 0x80133C88u;
constexpr u32 scene_running_effect = 0x80133C8Au;
constexpr u32 scene_command_frames = 0x80133C8Cu;
constexpr u32 scene_men_superstars = 0x80133C8Eu;
constexpr u32 scene_man_1_superstar = 0x80133C90u;
constexpr u32 scene_man_2_superstar = 0x80133C92u;
constexpr u32 scene_man_3_superstar = 0x80133C94u;
constexpr u32 scene_men_costumes = 0x80133C96u;
constexpr u32 scene_winner_extras_byte_6 = 0x80133C9Eu;
constexpr u32 scene_text_bank = 0x80133CA0u;
constexpr u32 picture_cache_small_slots = 0x80143CA0u;
constexpr u32 pause_picture_x = 0x80143CE6u;
constexpr u32 pause_picture_y = 0x80143D32u;
constexpr u32 pause_row_lit_pictures = 0x80144708u;
constexpr u32 pause_cursor_row_places = 0x80144714u;
constexpr u32 pause_shade_sizes = 0x80144720u;
constexpr u32 pause_shade_step = 0x80144727u;
constexpr u32 pause_player_counts = 0x80144728u;
constexpr u32 pause_list_index = 0x80144731u;
constexpr u32 pause_shade_up = 0x80144732u;
constexpr u32 pause_end_countdown = 0x80144733u;

// === HUD Tables & Special Shots [0x80144800 - 0x80145204] ===
//     name box palettes, HUD messages, count-out digits, palette shifts, special camera shots, rebound steps, hit sounds, cage climbing
constexpr u32 name_box_palettes = 0x80144800u;
constexpr u32 name_band_width = 0x80144818u;
constexpr u32 name_box_buffer_half = 0x8014481Au;
constexpr u32 small_font_characters = 0x80144820u;
constexpr u32 hud_count_message_script = 0x80144890u;
constexpr u32 hud_rope_break_message = 0x801448BCu;
constexpr u32 hud_prize_grab_message = 0x80144AC0u;
constexpr u32 hud_count_messages = 0x80144B14u;
constexpr u32 hud_count_messages_alt = 0x80144B34u;
constexpr u32 rw_clock_glyph_x = 0x80144B54u;
constexpr u32 count_out_digit_x_table = 0x80144B60u;
constexpr u32 count_out_digit_x_2 = 0x80144B64u;
constexpr u32 hud_panel_picture_files = 0x80144B68u;
constexpr u32 hud_panel_picture_files_alt = 0x80144B70u;
constexpr u32 hud_count_x_places = 0x80144B88u;
constexpr u32 hud_count_x_place_1 = 0x80144B8Au;
constexpr u32 hud_palette_table = 0x80144B98u;
constexpr u32 hud_panel_picture_by_pad_a = 0x80144BC0u;
constexpr u32 hud_panel_picture_by_pad_b = 0x80144BC8u;
constexpr u32 hud_special_blink_periods = 0x80144C18u;
constexpr u32 palette_channel_shifts = 0x80144C1Cu;
constexpr u32 pin_count_sounds = 0x80144C1Eu;
constexpr u32 rumble_countdown_sounds = 0x80144C28u;
constexpr u32 rumble_countdown_offset_placed = 0x80144C30u;
constexpr u32 count_out_sounds = 0x80144C32u;
constexpr u32 special_shot_distances = 0x80144C38u;
constexpr u32 special_shot_eye_heights = 0x80144C5Cu;
constexpr u32 two_man_camera_last_shot = 0x80144CB2u;
constexpr u32 two_man_camera_shot = 0x80144CB4u;
constexpr u32 two_man_camera_view_chosen = 0x80144CB6u;
constexpr u32 special_shot_side_angles = 0x80144CB8u;
constexpr u32 special_shot_side_quarter_turns = 0x80144CD8u;
constexpr u32 special_camera_last_shot = 0x80144CDCu;
constexpr u32 special_camera_shot_variant = 0x80144CDEu;
constexpr u32 camera_pair_height_flag = 0x80144CE0u;
constexpr u32 special_shot_side = 0x80144CE2u;
constexpr u32 wrestler_state_step_handlers = 0x80144CF0u;
constexpr u32 dazed_after_move_file_kinds = 0x8014503Cu;
constexpr u32 lying_hit_total_thresholds = 0x80145048u;
constexpr u32 lying_hit_total_chances = 0x8014504Au;
constexpr u32 rebound_step_distances = 0x80145060u;
constexpr u32 rebound_step_distances_2 = 0x80145078u;
constexpr u32 reach_measure_step = 0x8014513Cu;
constexpr u32 door_area_table = 0x80145140u;
constexpr u32 door_area_table_1 = 0x80145144u;
constexpr u32 hit_sound_record_values = 0x801451BCu;
constexpr u32 cage_climb_steps_dir0 = 0x801451D0u;
constexpr u32 cage_climb_steps_dir2 = 0x801451D8u;
constexpr u32 cage_climb_steps_dir1 = 0x801451E0u;
constexpr u32 cage_climb_steps_dir3 = 0x801451E8u;
constexpr u32 cage_climber_knock_off_chances = 0x801451F0u;
constexpr u32 cage_climber_jolt_chances = 0x801451F8u;
constexpr u32 cage_climber_hold_on_chances = 0x80145200u;
constexpr u32 cage_climber_hold_on_chances_2 = 0x80145204u;

// === AI Plan & Chance Tables [0x8014526C - 0x801460A8] ===
//     plan tables, chances, factors, button rows and move-list sources used by the CPU AI
constexpr u32 ai_outside_plan_36_men_limits = 0x8014526Cu;
constexpr u32 ai_outside_plan_36_men_limits_2 = 0x80145278u;
constexpr u32 ai_skill_chances = 0x80145284u;
constexpr u32 ai_in_ring_plan_9_chances = 0x801452D4u;
constexpr u32 ai_in_ring_plan_36_chances = 0x801452E0u;
constexpr u32 ai_in_ring_plan_127_down_times = 0x801452ECu;
constexpr u32 ai_target_situation_skill_plan_table = 0x801452F4u;
constexpr u32 ai_target_far_plan_table = 0x80145318u;
constexpr u32 ai_on_apron_plan_table = 0x80145330u;
constexpr u32 ai_target_far_meter_plan_table = 0x80145348u;
constexpr u32 ai_target_far_running_chances = 0x80145354u;
constexpr u32 ai_target_special_plan_45_chances = 0x80145360u;
constexpr u32 ai_target_special_plan_101_chances = 0x8014536Cu;
constexpr u32 ai_target_special_plan_34_chances = 0x80145378u;
constexpr u32 ai_target_special_weapon_factors = 0x80145384u;
constexpr u32 ai_target_near_chances = 0x80145394u;
constexpr u32 ai_target_near_skill_factors = 0x801453A0u;
constexpr u32 ai_running_attack_a_moves = 0x801453B4u;
constexpr u32 ai_running_attack_b_moves = 0x801453BCu;
constexpr u32 ai_running_attack_chances = 0x801453C0u;
constexpr u32 ai_armed_target_defence_plan_table = 0x801453CCu;
constexpr u32 ai_ring_target_outside_plan_table = 0x801453E0u;
constexpr u32 ai_ring_target_outside_chances_2 = 0x801453F4u;
constexpr u32 ai_ring_target_outside_chances = 0x80145400u;
constexpr u32 ai_ring_target_outside_plan_44_chances = 0x8014540Cu;
constexpr u32 ai_ring_target_outside_plan_49_chances = 0x80145414u;
constexpr u32 ai_apron_target_outside_attack_chances = 0x8014541Cu;
constexpr u32 ai_apron_target_outside_run_chances = 0x80145428u;
constexpr u32 ai_apron_target_outside_plan_49_chances = 0x80145434u;
constexpr u32 ai_apron_target_in_ring_near_plan_table = 0x8014543Cu;
constexpr u32 profile_fixed_name_texts = 0x80145448u;
constexpr u32 ai_apron_target_in_ring_plan_table = 0x80145450u;
constexpr u32 ai_apron_target_in_ring_near_chances = 0x80145470u;
constexpr u32 ai_apron_target_in_ring_plan_49_chances = 0x8014547Cu;
constexpr u32 ai_tag_apron_plan_table = 0x80145484u;
constexpr u32 ai_tag_apron_plan_49_chances = 0x80145498u;
constexpr u32 ai_tag_apron_grapple_plan_7_chances = 0x801454A0u;
constexpr u32 ai_tag_apron_strike_plan_7_chances = 0x801454A8u;
constexpr u32 ai_tag_apron_plan_6_chances = 0x801454B0u;
constexpr u32 ai_tag_apron_plan_6_chances_2 = 0x801454BCu;
constexpr u32 ai_outside_to_ring_plan_table = 0x801454C8u;
constexpr u32 ai_outside_to_ring_near_plan_table = 0x801454E8u;
constexpr u32 ai_outside_to_ring_plan_101_chances = 0x801454F4u;
constexpr u32 ai_outside_to_ring_chances = 0x80145500u;
constexpr u32 ai_outside_to_ring_plan_9_chances = 0x8014550Cu;
constexpr u32 ai_outside_to_ring_strike_chances = 0x80145518u;
constexpr u32 ai_outside_to_ring_plan_9_chances_2 = 0x80145524u;
constexpr u32 ai_outside_to_ring_plan_38_chances = 0x80145530u;
constexpr u32 ai_outside_to_ring_weapon_factors = 0x80145538u;
constexpr u32 apron_retreat_chances = 0x80145548u;
constexpr u32 ai_plan_89_down_time_limits = 0x80145574u;
constexpr u32 ai_grapple_answer_far_plan_table = 0x80145580u;
constexpr u32 ai_grapple_answer_mid_plan_table = 0x801455A0u;
constexpr u32 ai_grapple_answer_mid_roll_plan_table = 0x801455CCu;
constexpr u32 ai_grapple_answer_near_plan_table = 0x801455F8u;
constexpr u32 ai_grapple_answer_near_roll_plan_table = 0x8014560Cu;
constexpr u32 ai_grapple_answer_level_5_plan_table = 0x80145620u;
constexpr u32 ai_grapple_answer_factors = 0x80145634u;
constexpr u32 ai_grapple_answer_chances = 0x80145648u;
constexpr u32 ai_strike_answer_plan_table = 0x80145650u;
constexpr u32 ai_strike_answer_roll_plan_table = 0x80145668u;
constexpr u32 ai_strike_answer_factors = 0x80145688u;
constexpr u32 runner_answer_chances = 0x8014569Cu;
constexpr u32 ai_strike_answer_chances = 0x801456A4u;
constexpr u32 ai_special_or_pick_b_plan_table = 0x801456ACu;
constexpr u32 ai_special_or_pick_b_plan_table_2 = 0x801456B8u;
constexpr u32 ai_special_or_pick_b_chances = 0x801456C4u;
constexpr u32 ai_special_or_pick_c_plan_table = 0x801456D0u;
constexpr u32 ai_special_or_pick_c_plan_table_2 = 0x801456DCu;
constexpr u32 ai_special_or_pick_c_chances = 0x801456E8u;
constexpr u32 ai_special_or_pick_plan_table = 0x801456F4u;
constexpr u32 ai_special_or_pick_near_plan_table = 0x80145708u;
constexpr u32 ai_corner_target_near_plan_table = 0x8014571Cu;
constexpr u32 ai_corner_target_close_alt_plan_table = 0x80145728u;
constexpr u32 ai_corner_target_far_plan_table = 0x80145734u;
constexpr u32 ai_corner_target_far_alt_plan_table = 0x80145740u;
constexpr u32 ai_corner_target_down_limits = 0x80145758u;
constexpr u32 ai_corner_whipped_walk_chances = 0x80145764u;
constexpr u32 ai_corner_target_combo_chances = 0x80145770u;
constexpr u32 ai_corner_target_taunt_chances = 0x8014577Cu;
constexpr u32 ai_up_top_taunt_chances = 0x80145784u;
constexpr u32 ai_up_top_timed_r_chances = 0x8014578Cu;
constexpr u32 ai_from_distance_fallback_plan_table = 0x80145794u;
constexpr u32 weight_class_chances = 0x801457A8u;
constexpr u32 ai_from_distance_taunt_chances = 0x801457B0u;
constexpr u32 ai_away_from_target_plan_table = 0x801457B8u;
constexpr u32 ai_away_pick_up_chances = 0x801457CCu;
constexpr u32 ai_away_plan_33_34_chances = 0x801457D8u;
constexpr u32 ai_away_run_chances = 0x801457E4u;
constexpr u32 ai_away_plan_38_chances = 0x801457F0u;
constexpr u32 ai_away_pick_up_weight_factors = 0x801457F8u;
constexpr u32 ai_lying_target_wait_chances = 0x80145808u;
constexpr u32 ai_lying_target_taunt_chances = 0x80145814u;
constexpr u32 ai_ground_pin_position_move_slots = 0x8014581Cu;
constexpr u32 ai_lying_move_follow_up_rows = 0x8014582Cu;
constexpr u32 ai_lying_move_follow_up_rows_0_plan = 0x8014582Eu;
constexpr u32 ai_rising_target_taunt_chances = 0x8014585Cu;
constexpr u32 ai_rising_target_run_strike_chances = 0x80145864u;
constexpr u32 ai_move_kind_moveset_rows = 0x80145870u;
constexpr u32 ai_move_kind_moveset_rows_0_mask = 0x80145874u;
constexpr u32 ai_choice_bits_by_kind_group = 0x80145924u;
constexpr u32 ai_cage_wall_target_plan_table = 0x80145958u;
constexpr u32 ai_cage_wall_grapple_chances = 0x8014596Cu;
constexpr u32 ai_cage_wall_climb_chances = 0x80145978u;
constexpr u32 ai_cage_wall_target_guard_chances = 0x80145984u;
constexpr u32 ai_cage_wall_target_guard_factors = 0x8014598Cu;
constexpr u32 ai_cage_wall_strike_chances = 0x801459A0u;
constexpr u32 ai_cage_wall_strike_factors = 0x801459ACu;
constexpr u32 ai_both_on_wall_attack_chances = 0x801459C0u;
constexpr u32 ai_both_on_wall_defend_chances = 0x801459CCu;
constexpr u32 ai_both_on_wall_attack_factors = 0x801459D4u;
constexpr u32 ai_off_ring_combo_chances = 0x801459E8u;
constexpr u32 ai_off_ring_leave_chances = 0x801459F4u;
constexpr u32 ai_ladder_match_action_chances = 0x80145A00u;
constexpr u32 rope_run_sticks_a = 0x80145C54u;
constexpr u32 rope_run_sticks_b = 0x80145C5Cu;
constexpr u32 ai_rope_run_rope_sides = 0x80145C64u;
constexpr u32 ai_strike_button_rows_0 = 0x80145C74u;
constexpr u32 ai_strike_button_rows_1 = 0x80145C94u;
constexpr u32 ai_strike_button_rows_2 = 0x80145CACu;
constexpr u32 ai_strike_button_rows_3 = 0x80145CBCu;
constexpr u32 ai_strike_button_rows_4 = 0x80145CDCu;
constexpr u32 ai_strike_button_rows_5 = 0x80145CECu;
constexpr u32 ai_strike_button_rows_6 = 0x80145CFCu;
constexpr u32 ai_strike_button_rows_7 = 0x80145D0Cu;
constexpr u32 ai_quadrant_stick_buttons = 0x80145D14u;
constexpr u32 ai_rising_attack_spot_sticks = 0x80145D1Cu;
constexpr u32 ai_rising_attack_rope_sides = 0x80145D24u;
constexpr u32 ai_running_attack_rows_a = 0x80145D34u;
constexpr u32 ai_running_attack_rows_b = 0x80145D54u;
constexpr u32 ai_ground_position_move_slots = 0x80145D74u;
constexpr u32 ai_front_grapple_wait_bases = 0x80145D84u;
constexpr u32 ai_front_grapple_wait_spreads = 0x80145D90u;
constexpr u32 ai_front_grapple_buttons = 0x80145D9Cu;
constexpr u32 ai_rear_grapple_buttons = 0x80145DBCu;
constexpr u32 ai_front_grapple_buttons_flag_4 = 0x80145DCCu;
constexpr u32 ai_front_grapple_buttons_flag_4_ability = 0x80145DECu;
constexpr u32 ai_rear_grapple_buttons_flag_4 = 0x80145E10u;
constexpr u32 ai_corner_grapple_buttons = 0x80145E20u;
constexpr u32 ai_corner_grapple_buttons_flag_4 = 0x80145E28u;
constexpr u32 ai_corner_rear_grapple_buttons = 0x80145E30u;
constexpr u32 ai_corner_rear_grapple_buttons_flag_4 = 0x80145E38u;
constexpr u32 ai_grapple_c_up_ring_chances = 0x80145E40u;
constexpr u32 ai_grapple_c_up_elsewhere_chances = 0x80145E4Cu;
constexpr u32 ai_whip_side_candidates = 0x80145E58u;
constexpr u32 ai_free_direction_octant_rows = 0x80145EA0u;
constexpr u32 ai_mash_chance_factors = 0x80145EB8u;
constexpr u32 ai_mash_level_factors = 0x80145ECCu;
constexpr u32 ai_timed_r_dive_state_phases = 0x80145ED8u;
constexpr u32 ai_timed_r_dive_state_phases_0_phase = 0x80145EDAu;
constexpr u32 ai_reversal_plan_chances = 0x80145EF0u;
constexpr u32 ai_plan_69_wait_bases = 0x80145EF8u;
constexpr u32 ai_plan_69_wait_spreads = 0x80145F00u;
constexpr u32 ai_guard_armed_target_chances = 0x80145F08u;
constexpr u32 ai_pick_up_weapon_chances = 0x80145F10u;
constexpr u32 ai_plan_105_109_rows = 0x80145F20u;
constexpr u32 ai_follow_up_plan_move_slots = 0x80145F38u;
constexpr u32 ai_climb_in_zone_sticks = 0x80145F58u;
constexpr u32 ai_steer_grapple_octant_sticks = 0x80145F60u;
constexpr u32 ai_steer_grapple_octant_sticks_alt = 0x80145F70u;
constexpr u32 ai_place_ladder_estimate_spreads = 0x80145F80u;
constexpr u32 ai_ladder_man_attack_factors = 0x80145F94u;
constexpr u32 ai_fetch_weapon_chances = 0x80145FA8u;
constexpr u32 ai_move_list_a_sources = 0x80145FB0u;
constexpr u32 ai_move_list_b_sources = 0x80146010u;
constexpr u32 ai_move_list_c_sources = 0x80146050u;
constexpr u32 ai_move_list_d_sources = 0x80146070u;
constexpr u32 ai_move_list_e_sources = 0x80146088u;
constexpr u32 ai_move_list_f_sources = 0x801460A8u;

// === Match Flags & Rules: move and position tables [0x801460D0 - 0x80146DC0] ===
//     seated and fixed spots, hold damage, roll chances, walk-in and run-in spots, tag rule spots, strike targets and outcome weights, moveset entry lists, dive zones
constexpr u32 seated_corner_spot_x = 0x801460D0u;
constexpr u32 seated_corner_spot_y = 0x801460D4u;
constexpr u32 seated_corner_spot_z = 0x801460D8u;
constexpr u32 fixed_spot_x = 0x80146100u;
constexpr u32 fixed_spot_y = 0x80146104u;
constexpr u32 fixed_spot_z = 0x80146108u;
constexpr u32 fixed_spot_alt_x = 0x80146130u;
constexpr u32 fixed_spot_alt_y = 0x80146134u;
constexpr u32 fixed_spot_alt_z = 0x80146138u;
constexpr u32 lift_side_spot_x = 0x80146190u;
constexpr u32 lift_side_spot_z = 0x80146194u;
constexpr u32 lift_side_spot_angle = 0x80146198u;
constexpr u32 hold_part_damage_by_class = 0x801461C0u;
constexpr u32 down_time_punishment_rows = 0x801461E4u;
constexpr u32 down_time_punishment_rows_0_time = 0x801461E6u;
constexpr u32 roll_chance_kind_0_rows = 0x801461F4u;
constexpr u32 roll_chance_kind_0_rows_0_chance = 0x801461F6u;
constexpr u32 roll_chance_kind_1_rows = 0x8014620Cu;
constexpr u32 roll_chance_kind_1_rows_0_chance = 0x8014620Eu;
constexpr u32 roll_chance_kind_2_rows = 0x80146224u;
constexpr u32 roll_chance_kind_3_rows = 0x8014624Cu;
constexpr u32 roll_chance_kind_3_rows_0_chance = 0x8014624Eu;
constexpr u32 roll_chance_kind_7_rows = 0x80146264u;
constexpr u32 roll_chance_kind_7_rows_0_factor = 0x80146268u;
constexpr u32 roll_chance_kind_5_move_chances = 0x80146270u;
constexpr u32 roll_chance_kind_6_bonuses = 0x80146288u;
constexpr u32 roll_chance_weight_gap_rows = 0x8014628Cu;
constexpr u32 roll_chance_weight_gap_rows_0_chance = 0x8014628Eu;
constexpr u32 roll_chance_kind_11_rows = 0x801462F0u;
constexpr u32 roll_chance_kind_11_rows_0_chance = 0x801462F2u;
constexpr u32 roll_chance_kind_12_rows = 0x80146304u;
constexpr u32 roll_chance_kind_12_rows_0_chance = 0x80146306u;
constexpr u32 roll_chance_ladder_rung_bonuses = 0x8014631Cu;
constexpr u32 pin_cover_side_spot_x = 0x80146330u;
constexpr u32 pin_cover_side_spot_z = 0x80146334u;
constexpr u32 pin_count_calls = 0x8014635Eu;
constexpr u32 walk_in_area_start_x = 0x8014638Cu;
constexpr u32 walk_in_area_start_z = 0x8014638Eu;
constexpr u32 walk_in_area_start_facing = 0x80146390u;
constexpr u32 backstage_start_spot_x = 0x80146474u;
constexpr u32 backstage_start_spot_z = 0x80146476u;
constexpr u32 run_in_start_spot_x = 0x80146528u;
constexpr u32 run_in_start_spot_z = 0x8014652Au;
constexpr u32 handicap_slot_2_start_x = 0x8014652Cu;
constexpr u32 handicap_slot_2_start_z = 0x8014652Eu;
constexpr u32 tag_start_spot_x = 0x80146538u;
constexpr u32 tag_start_spot_z = 0x8014653Au;
constexpr u32 tag_rule_40_start_spot_x = 0x80146548u;
constexpr u32 tag_rule_40_start_spot_z = 0x8014654Au;
constexpr u32 match_time_limit_minutes = 0x80146574u;
constexpr u32 held_walk_apron_masks_a = 0x80146590u;
constexpr u32 held_walk_apron_masks_b = 0x80146592u;
constexpr u32 rope_walk_directions_a = 0x801465A0u;
constexpr u32 rope_walk_directions_b = 0x801465A8u;
constexpr u32 stamina_out_lock_bits = 0x801465B0u;
constexpr u32 spirit_bonus_by_personality = 0x801465B4u;
constexpr u32 run_in_side_bits = 0x801465C0u;
constexpr u32 walk_in_ring_area_z = 0x801465D0u;
constexpr u32 arena_floor_piece_lists = 0x8014675Cu;
constexpr u32 body_part_radius_scales = 0x801467A0u;
constexpr u32 strike_body_point_lists = 0x80146844u;
constexpr u32 strike_outcome_weights_std_b0 = 0x80146898u;
constexpr u32 strike_target_points = 0x8014689Cu;
constexpr u32 strike_outcome_stamina_limits = 0x801468A0u;
constexpr u32 strike_outcome_weights_std_b100202 = 0x801468E8u;
constexpr u32 strike_outcome_weights_std_b2 = 0x801468F8u;
constexpr u32 strike_outcome_weights_std_plain = 0x801468FCu;
constexpr u32 strike_outcome_weights_f80_b0 = 0x80146900u;
constexpr u32 strike_outcome_weights_f80_b100202 = 0x80146910u;
constexpr u32 strike_outcome_weights_f80_b2 = 0x80146920u;
constexpr u32 strike_outcome_weights_f80_plain = 0x80146924u;
constexpr u32 strike_outcome_weights_state_51_b0 = 0x80146928u;
constexpr u32 strike_outcome_weights_state_51_b100202 = 0x80146938u;
constexpr u32 strike_outcome_weights_state_51_b2 = 0x80146948u;
constexpr u32 strike_outcome_weights_state_51_plain = 0x8014694Cu;
constexpr u32 strike_outcome_weights_state_50_b0 = 0x80146950u;
constexpr u32 strike_outcome_weights_state_50_b100202 = 0x80146968u;
constexpr u32 strike_outcome_weights_state_50_b2 = 0x80146978u;
constexpr u32 strike_outcome_weights_state_50_plain = 0x8014697Cu;
constexpr u32 strike_outcome_weights_flag_40 = 0x80146980u;
constexpr u32 spirit_chance_table = 0x80146990u;
constexpr u32 spirit_chance_table_0_chance = 0x80146992u;
constexpr u32 lying_strike_moveset_entries = 0x801469B0u;
constexpr u32 running_lying_strike_entries = 0x801469B8u;
constexpr u32 grapple_rope_slide_masks_a = 0x801469C0u;
constexpr u32 grapple_rope_slide_masks_b = 0x801469C8u;
constexpr u32 front_grapple_moveset_entries = 0x801469D0u;
constexpr u32 rear_grapple_moveset_entries = 0x801469F0u;
constexpr u32 corner_grapple_moveset_entries = 0x80146A00u;
constexpr u32 ladder_rung_offset_x = 0x80146A10u;
constexpr u32 ladder_rung_offset_y = 0x80146A11u;
constexpr u32 dive_zone_override_sides_a = 0x80146C28u;
constexpr u32 dive_zone_override_sides_b = 0x80146C30u;
constexpr u32 picture_cache_large_slots = 0x80146DC0u;

// === Front-End / Menus: editor and menu data [0x801470B0 - 0x8014CDA8] ===
//     GB import maps, part-edit lists, appearance colours, name entry, move pages, font layout, page cameras, match card, VS card, mode panels, frame panels, row styles, menu text
constexpr u32 editor_actor_load_finishing = 0x801470B0u;
constexpr u32 gb_import_skin_codes = 0x801470B4u;
constexpr u32 gb_import_colour_codes = 0x801470BCu;
constexpr u32 gb_import_skin_tones = 0x801470CCu;
constexpr u32 gb_import_hair_colours = 0x801470D0u;
constexpr u32 gb_looks_colour_map = 0x801470D8u;
constexpr u32 editor_weapon_hold_kinds = 0x801470E0u;
constexpr u32 editor_started = 0x80147100u;
constexpr u32 editor_close_frames = 0x80147101u;
constexpr u32 editor_heap_block = 0x80147104u;
constexpr u32 editor_page_handlers = 0x80147108u;
constexpr u32 editor_page_handlers_leave = 0x8014710Cu;
constexpr u32 editor_page_handlers_run = 0x80147110u;
constexpr u32 part_edit_upper_body_choice_lists = 0x801472C8u;
constexpr u32 part_edit_ring_attire_choice_lists = 0x80147378u;
constexpr u32 part_edit_entrance_attire_choice_lists = 0x8014741Cu;
constexpr u32 part_4_colour_bar_colours = 0x80147454u;
constexpr u32 part_7_colour_bar_colours = 0x80147464u;
constexpr u32 appearance_costume_colours = 0x80147474u;
constexpr u32 appearance_marker_stale = 0x80147488u;
constexpr u32 part_edit_row_parts = 0x8014748Cu;
constexpr u32 tag_apron_wall_zone_0 = 0x801475D0u;
constexpr u32 appearance_row_next_screen_words = 0x801475E0u;
constexpr u32 tag_apron_wall_zone_1 = 0x80147660u;
constexpr u32 tag_apron_wall_zone_2 = 0x801476F0u;
constexpr u32 appearance_row_marker_bones = 0x80147734u;
constexpr u32 appearance_row_marker_alternates = 0x80147738u;
constexpr u32 tag_apron_wall_zone_3 = 0x80147780u;
constexpr u32 part_edit_actor_place_x = 0x80147790u;
constexpr u32 part_edit_actor_place_y = 0x80147794u;
constexpr u32 part_edit_actor_place_z = 0x80147798u;
constexpr u32 part_edit_actor_place_facing = 0x8014779Cu;
constexpr u32 appearance_marker_line_colours = 0x801477BCu;
constexpr u32 name_entry_next_page = 0x801477C8u;
constexpr u32 music_previewing = 0x801477CCu;
constexpr u32 page_streak_next_vertical = 0x80147954u;
constexpr u32 editor_question_mode = 0x80147986u;
constexpr u32 editor_preview_video_shown = 0x80147988u;
constexpr u32 select_ally_picked = 0x801479A4u;
constexpr u32 select_info_superstar = 0x801479A8u;
constexpr u32 select_info_costume = 0x801479ACu;
constexpr u32 move_category_title_texts = 0x801479B0u;
constexpr u32 preview_reaction_animations_base = 0x801479BCu;
constexpr u32 move_pages_went_back = 0x801479D8u;
constexpr u32 move_slots_first_slot = 0x801479DCu;
constexpr u32 move_choice_last_cursor = 0x801479E0u;
constexpr u32 mall_text_widget_half = 0x80147A30u;
constexpr u32 pak_box_blank_name_text = 0x80147A40u;
constexpr u32 gb_page_superstar_shown = 0x80147A44u;
constexpr u32 page_dialog_up = 0x80147AACu;
constexpr u32 widget_pool_0_display_list_sizes = 0x80147AB0u;
constexpr u32 widget_close_frames = 0x80147BF0u;
constexpr u32 small_font_layout = 0x80147C00u;
constexpr u32 big_font_layout = 0x80147C78u;
constexpr u32 edit_camera_refill = 0x80147D00u;
constexpr u32 edit_pad_last = 0x80147D10u;
constexpr u32 move_subcategories = 0x80147D20u;
constexpr u32 move_subcategory_0_sub = 0x80147D21u;
constexpr u32 menu_page_change_camera_from = 0x80147EE0u;
constexpr u32 menu_page_change_camera_to = 0x80147EE2u;
constexpr u32 menu_pending_change_camera_from = 0x80147EFCu;
constexpr u32 menu_pending_change_camera_to = 0x80147EFEu;
constexpr u32 menu_page_colour_camera_from = 0x80147F10u;
constexpr u32 menu_page_colour_camera_to = 0x80147F12u;
constexpr u32 select_half_sliding = 0x80147F20u;
constexpr u32 menu_main_page_change_ready = 0x80147F2Cu;
constexpr u32 bracket_column_scroll_places = 0x80147F30u;
constexpr u32 menu_music_after_match_frames = 0x80147F40u;
constexpr u32 text_item_pictures = 0x80147F60u;
constexpr u32 player_number_pictures = 0x80147F62u;
constexpr u32 frame_picture = 0x80147F76u;
constexpr u32 player_setup_row_picture = 0x80147F78u;
constexpr u32 two_sides_picture = 0x80147F7Au;
constexpr u32 menu_row_picture_alt_index = 0x80147F82u;
constexpr u32 arena_row_pictures = 0x80148044u;
constexpr u32 arena_row_texts = 0x80148058u;
constexpr u32 option_row_label_texts = 0x801480D0u;
constexpr u32 card_match_entry_pictures = 0x8014810Cu;
constexpr u32 match_card_row_pictures = 0x8014811Cu;
constexpr u32 card_match_kind_pictures = 0x80148124u;
constexpr u32 button_label_texts = 0x80148168u;
constexpr u32 button_label_row_text_indexes = 0x8014816Au;
constexpr u32 button_label_row_text_index_low = 0x8014816Bu;
constexpr u32 move_slot_table = 0x80148390u;
constexpr u32 move_slot_table_sub = 0x80148391u;
constexpr u32 move_slot_table_slot = 0x80148392u;
constexpr u32 menu_row_text_label_ids = 0x80148494u;
constexpr u32 menu_row_text_label_styles = 0x80148496u;
constexpr u32 text_grid_line_lists = 0x80148804u;
constexpr u32 menu_empty_text = 0x801488B8u;
constexpr u32 reign_number_dashes_text = 0x80148B80u;
constexpr u32 ampersand_prefix_text = 0x80148B84u;
constexpr u32 w_slash_prefix_text = 0x80148B8Cu;
constexpr u32 match_title_label_texts = 0x80148B94u;
constexpr u32 title_label_400_text_ids = 0x80148BB8u;
constexpr u32 title_label_200_text_ids = 0x80148BC8u;
constexpr u32 result_word_slot_x = 0x80148BD8u;
constexpr u32 result_word_slot_y = 0x80148BDAu;
constexpr u32 vs_card_name_places_bits_11 = 0x80148CF8u;
constexpr u32 vs_card_name_places_bit_4 = 0x80148D04u;
constexpr u32 vs_card_name_places_bit_8 = 0x80148D14u;
constexpr u32 vs_card_name_places_tag = 0x80148D24u;
constexpr u32 vs_card_name_places_other = 0x80148D38u;
constexpr u32 vs_card_name_offsets = 0x80148D4Cu;
constexpr u32 vs_card_name_places_referee_1 = 0x80148D58u;
constexpr u32 vs_card_name_places_referee = 0x80148D6Cu;
constexpr u32 vs_card_name_places_referee_8 = 0x80148D84u;
constexpr u32 time_limit_text_ids = 0x80148D9Cu;
constexpr u32 vs_backdrop_files = 0x80148DE0u;
constexpr u32 page_frame_kind_records = 0x80149030u;
constexpr u32 mode_panel_pair_frame_boxes = 0x80149058u;
constexpr u32 mode_panel_pair_mark_boxes = 0x80149098u;
constexpr u32 mode_panel_pair_idle_mark_boxes = 0x801490B8u;
constexpr u32 mode_panel_four_frame_boxes = 0x801490D8u;
constexpr u32 mode_panel_four_photo_boxes = 0x80149118u;
constexpr u32 mode_panel_four_mark_boxes = 0x80149158u;
constexpr u32 mode_panel_four_idle_mark_boxes = 0x80149198u;
constexpr u32 mode_panel_type_4_frame_boxes = 0x801491D8u;
constexpr u32 mode_panel_type_4_photo_boxes = 0x80149208u;
constexpr u32 mode_panel_type_4_mark_boxes = 0x80149238u;
constexpr u32 mode_panel_type_4_idle_mark_boxes = 0x80149268u;
constexpr u32 mode_panel_type_8_frame_boxes = 0x80149298u;
constexpr u32 mode_panel_type_8_photo_boxes = 0x801492C8u;
constexpr u32 mode_panel_type_8_mark_boxes = 0x801492F8u;
constexpr u32 mode_panel_type_8_idle_mark_boxes = 0x80149328u;
constexpr u32 mode_panel_referee_frame_boxes = 0x80149358u;
constexpr u32 mode_panel_referee_photo_boxes = 0x80149388u;
constexpr u32 mode_panel_referee_mark_boxes = 0x801493B8u;
constexpr u32 mode_panel_referee_idle_mark_boxes = 0x801493E8u;
constexpr u32 mode_panel_referee_4_frame_boxes = 0x80149418u;
constexpr u32 mode_panel_referee_4_photo_boxes = 0x80149458u;
constexpr u32 mode_panel_referee_4_mark_boxes = 0x80149498u;
constexpr u32 mode_panel_referee_4_idle_mark_boxes = 0x801494D8u;
constexpr u32 mode_panel_referee_8_frame_boxes = 0x80149518u;
constexpr u32 mode_panel_referee_8_photo_boxes = 0x80149558u;
constexpr u32 mode_panel_referee_8_mark_boxes = 0x80149598u;
constexpr u32 mode_panel_referee_8_idle_mark_boxes = 0x801495D8u;
constexpr u32 mode_panel_single_frame_box = 0x80149618u;
constexpr u32 mode_panel_single_photo_box = 0x80149628u;
constexpr u32 mode_panel_single_mark_box = 0x80149638u;
constexpr u32 mode_panel_single_idle_mark_box = 0x80149648u;
constexpr u32 front_end_skip_step_flag = 0x80149FA8u;
constexpr u32 menu_vertex_buffer_flip = 0x80149FB0u;
constexpr u32 mode_header_pulse = 0x80149FB4u;
constexpr u32 mode_header_pulse_rising = 0x80149FB8u;
constexpr u32 menu_frame_quad_vertices = 0x8014A2A0u;
constexpr u32 number_text_zero_record = 0x8014A3E0u;
constexpr u32 text_grid_built = 0x8014A3E4u;
constexpr u32 select_name_panel_flash_timer = 0x8014A4E0u;
constexpr u32 blink_prompt_counter = 0x8014A5ACu;
constexpr u32 blink_prompt_direction = 0x8014A5B0u;
constexpr u32 mode_header_records = 0x8014A5B8u;
constexpr u32 mode_header_record_context_12 = 0x8014A5D0u;
constexpr u32 frame_panel_picture_texts = 0x8014A62Cu;
constexpr u32 frame_panel_records = 0x8014A638u;
constexpr u32 frame_panel_wide_texcoord_a = 0x8014A660u;
constexpr u32 frame_panel_wide_texcoord_b = 0x8014A664u;
constexpr u32 frame_panel_small_texcoord_a = 0x8014A668u;
constexpr u32 frame_panel_small_texcoord_b = 0x8014A66Cu;
constexpr u32 tab_bar_picture_entries = 0x8014A670u;
constexpr u32 tab_bar_end_pictures = 0x8014A690u;
constexpr u32 picture_cache_small_files = 0x8014B650u;
constexpr u32 picture_cache_large_files = 0x8014B65Cu;
constexpr u32 picture_cache_small_use_order = 0x8014B662u;
constexpr u32 picture_cache_large_use_order = 0x8014B66Eu;
constexpr u32 name_ticker_text_buffer = 0x8014B678u;
constexpr u32 title_reveal_text = 0x8014B690u;
constexpr u32 title_reveal_text_style_letter = 0x8014B691u;
constexpr u32 intro_entry_index = 0x8014B6A0u;
constexpr u32 intro_entry_started = 0x8014B6A4u;
constexpr u32 intro_next_entry = 0x8014B6A8u;
constexpr u32 intro_set_now = 0x8014B6ACu;
constexpr u32 intro_set_stage = 0x8014B6B0u;
constexpr u32 intro_man_0_facing = 0x8014B6C8u;
constexpr u32 intro_man_0_frame = 0x8014B6CEu;
constexpr u32 intro_song_choice = 0x8014B728u;
constexpr u32 intro_fade_step = 0x8014B72Au;
constexpr u32 intro_logo_card_file = 0x8014B72Cu;
constexpr u32 intro_credits_level = 0x8014B72Eu;
constexpr u32 effect_particle_0_bone_hidden = 0x8014B748u;
constexpr u32 effect_particle_0_rate = 0x8014B896u;
constexpr u32 effect_particle_0_z = 0x8014B89Eu;
constexpr u32 menu_row_styles = 0x8014BA98u;
constexpr u32 menu_row_style_0_layer = 0x8014BAA2u;
constexpr u32 menu_row_style_5 = 0x8014BAD4u;
constexpr u32 menu_row_style_33 = 0x8014BC24u;
constexpr u32 page_streak_colours = 0x8014BCD8u;
constexpr u32 page_frame_box_colours = 0x8014BCE8u;
constexpr u32 text_yes = 0x8014BCF8u;
constexpr u32 text_no = 0x8014BCFCu;
constexpr u32 editor_top_menu_pages = 0x8014BD50u;
constexpr u32 edit_kind_next_pages = 0x8014BD60u;
constexpr u32 menu_row_style_60 = 0x8014BD68u;
constexpr u32 menu_row_style_61 = 0x8014BD74u;
constexpr u32 menu_row_style_62 = 0x8014BD80u;
constexpr u32 menu_row_style_70 = 0x8014BDE0u;
constexpr u32 menu_row_style_76 = 0x8014BE04u;
constexpr u32 superstar_photo_row_frame_rect = 0x8014BE6Cu;
constexpr u32 card_number_row_frame_rect = 0x8014BE90u;
constexpr u32 text_tattoo = 0x8014BE94u;
constexpr u32 player_setup_row_frame_rect = 0x8014BE98u;
constexpr u32 fighting_style_row_lines = 0x8014BF58u;
constexpr u32 fighting_style_row_choice_counts = 0x8014BF68u;
constexpr u32 fighting_style_row_first_choice_widgets = 0x8014BF78u;
constexpr u32 fighting_style_first_choice_widget_12 = 0x8014BFA8u;
constexpr u32 fighting_style_row_choice_widths = 0x8014BFACu;
constexpr u32 fighting_style_row_choice_width_12 = 0x8014BFDCu;
constexpr u32 fighting_style_row_label_texts = 0x8014C0B0u;
constexpr u32 fighting_style_row_label_text_12 = 0x8014C0E0u;
constexpr u32 fighting_style_choice_texts = 0x8014C1F4u;
constexpr u32 fighting_style_choice_text_76 = 0x8014C324u;
constexpr u32 parameter_row_bones = 0x8014C38Cu;
constexpr u32 parameter_row_bones_10 = 0x8014C3DCu;
constexpr u32 name_entry_grid_rows = 0x8014C49Cu;
constexpr u32 name_entry_box_colours = 0x8014C4B4u;
constexpr u32 name_entry_placeholder_text = 0x8014C4C4u;
constexpr u32 name_entry_blank_text = 0x8014C4CCu;
constexpr u32 name_entry_space_text = 0x8014C560u;
constexpr u32 weapon_page_counted_ids = 0x8014C5A4u;
constexpr u32 weapon_list_ids = 0x8014C5B8u;
constexpr u32 weapon_name_pointers = 0x8014C6B4u;
constexpr u32 weapon_name_pointer_20 = 0x8014C704u;
constexpr u32 part_edit_part_name_texts = 0x8014C74Cu;
constexpr u32 part_edit_part_name_text_20 = 0x8014C79Cu;
constexpr u32 part_edit_looks_slot_table = 0x8014C7A8u;
constexpr u32 part_edit_looks_slot_table_tail = 0x8014C7F8u;
constexpr u32 part_edit_box_colours = 0x8014C804u;
constexpr u32 height_special_formats = 0x8014CA08u;
constexpr u32 text_height_dashes = 0x8014CA20u;
constexpr u32 weight_special_formats = 0x8014CA30u;
constexpr u32 text_weight_dashes = 0x8014CA48u;
constexpr u32 editor_question_mode_texts = 0x8014CB70u;
constexpr u32 editor_question_mode_text_12 = 0x8014CBA0u;
constexpr u32 new_superstar_default_name = 0x8014CC64u;
constexpr u32 new_superstar_default_nickname = 0x8014CC6Cu;
constexpr u32 costume_copy_choice_texts = 0x8014CCBCu;
constexpr u32 move_mark_texts = 0x8014CD98u;
constexpr u32 move_info_mark_text = 0x8014CDA8u;

// === Arena & Models: collision and movement tables [0x8014D06C - 0x8014E0CC] ===
//     collision wall lists, corner points, stick-direction bits, wall push, getting-up files, walk steps, apron and tag zones, rope exits, backstage props, object landing data
constexpr u32 collision_wall_lists = 0x8014D06Cu;
constexpr u32 wall_side_mask_axis = 0x8014D19Cu;
constexpr u32 corner_points = 0x8014D1A8u;
constexpr u32 corner_points_y = 0x8014D1ACu;
constexpr u32 corner_points_z = 0x8014D1B0u;
constexpr u32 side_angles = 0x8014D1D8u;
constexpr u32 side_angles_2 = 0x8014D1E8u;
constexpr u32 corner_angles = 0x8014D1F8u;
constexpr u32 corner_angles_2 = 0x8014D208u;
constexpr u32 side_stick_bits = 0x8014D218u;
constexpr u32 side_stick_bits_2 = 0x8014D220u;
constexpr u32 corner_stick_bits = 0x8014D228u;
constexpr u32 ai_quadrant_side_sticks = 0x8014D230u;
constexpr u32 stick_angles = 0x8014D234u;
constexpr u32 whip_side_angles = 0x8014D238u;
constexpr u32 direction_stick_bits = 0x8014D258u;
constexpr u32 keep_apart_push_by_mode = 0x8014D268u;
constexpr u32 standing_zone_nearest_walls = 0x8014D3B0u;
constexpr u32 keep_apart_state_words = 0x8014D3C0u;
constexpr u32 preview_stand_files = 0x8014D3FCu;
constexpr u32 preview_movement_files = 0x8014D408u;
constexpr u32 mall_box_shades = 0x8014D418u;
constexpr u32 mall_bar_offsets = 0x8014D428u;
constexpr u32 pak_menu_box_shades = 0x8014D4D8u;
constexpr u32 copy_all_costumes_flags = 0x8014D5B0u;
constexpr u32 wall_push_partner_states = 0x8014D70Cu;
constexpr u32 wall_push_partner_states_0_other = 0x8014D70Eu;
constexpr u32 wall_push_partner_states_0_third = 0x8014D710u;
constexpr u32 wall_push_partner_states_0_mode = 0x8014D718u;
constexpr u32 wall_push_partner_states_0_soft = 0x8014D71Cu;
constexpr u32 getting_up_files = 0x8014DA98u;
constexpr u32 body_extent_point_indexes = 0x8014DAB0u;
constexpr u32 turning_animation_files = 0x8014DAC0u;
constexpr u32 animation_end_reaction_moves = 0x8014DB00u;
constexpr u32 movement_kind_3_style_files = 0x8014DB50u;
constexpr u32 walk_step_thresholds_1 = 0x8014DB90u;
constexpr u32 walk_step_thresholds_2 = 0x8014DB98u;
constexpr u32 dialog_gbc_plugged_first_line = 0x8014DBA4u;
constexpr u32 walk_step_length_pairs = 0x8014DBB0u;
constexpr u32 walk_step_length_pairs_0_second = 0x8014DBB4u;
constexpr u32 apron_stick_first_masks = 0x8014DBD0u;
constexpr u32 apron_stick_second_masks = 0x8014DBD8u;
constexpr u32 text_ok = 0x8014DBFCu;
constexpr u32 text_yes_2 = 0x8014DC00u;
constexpr u32 page_dialog_message_jump_table = 0x8014DC08u;
constexpr u32 button_layout_game_buttons = 0x8014DC30u;
constexpr u32 button_layout_other_button = 0x8014DC40u;
constexpr u32 pull_up_step_rows = 0x8014DC50u;
constexpr u32 pull_up_step_rows_flag_10 = 0x8014DC78u;
constexpr u32 ground_grapple_moves = 0x8014DC90u;
constexpr u32 tag_apron_zones = 0x8014DCA0u;
constexpr u32 tag_apron_zones_second = 0x8014DCA1u;
constexpr u32 tag_out_of_place_limits = 0x8014DCA4u;
constexpr u32 dive_reach_weight_factors = 0x8014DCC0u;
constexpr u32 page_dialog_message_jump_table_2 = 0x8014DD08u;
constexpr u32 page_dialog_transfer_pak_jump_table = 0x8014DD48u;
constexpr u32 quad_row_texture_corners = 0x8014DDA0u;
constexpr u32 widget_default_colours = 0x8014DDDCu;
constexpr u32 symbol_quad_tex_coords = 0x8014DF00u;
constexpr u32 rope_exit_steps_sticks_zone_0 = 0x8014DF60u;
constexpr u32 rope_exit_steps_sticks_zone_2 = 0x8014DF66u;
constexpr u32 apron_turnbuckle_climb_masks = 0x8014DF6Cu;
constexpr u32 menu_screen_row_definitions = 0x8014DFC8u;
constexpr u32 menu_screen_row_def_counts = 0x8014DFCCu;
constexpr u32 backstage_prop_kind_lists = 0x8014DFECu;
constexpr u32 backstage_prop_count = 0x8014DFFCu;
constexpr u32 backstage_prop_choice_counts = 0x8014E000u;
constexpr u32 backstage_prop_spot_lists = 0x8014E04Cu;
constexpr u32 weapon_pull_face_points_a = 0x8014E07Cu;
constexpr u32 weapon_pull_face_points_b = 0x8014E094u;
constexpr u32 glyph_unit_square = 0x8014E098u;
constexpr u32 font_outline_palette = 0x8014E0A8u;
constexpr u32 object_bump_body_points = 0x8014E0ACu;
constexpr u32 match_object_landing_weights = 0x8014E0B0u;
constexpr u32 object_landing_body_point_pairs = 0x8014E0CCu;

// === Front-End / Menus: editor, select and shop state [0x8014E0D8 - 0x80150A88] ===
//     previews, editor pages and state, card layouts, player setup and options, exhibition rows, part palettes, name entry, gallery, superstar select, move preview, mall, pak dialogs
constexpr u32 match_object_sound_rows = 0x8014E0D8u;
constexpr u32 preview_shown_superstar = 0x8014E0F0u;
constexpr u32 preview_shown_costume = 0x8014E0F4u;
constexpr u32 preview_wait_frames = 0x8014E0F8u;
constexpr u32 editor_input_pad = 0x8014E104u;
constexpr u32 editor_page = 0x8014E118u;
constexpr u32 editor_page_number = 0x8014E11Cu;
constexpr u32 editor_state_pages = 0x8014E120u;
constexpr u32 parameter_group_entries = 0x8014E194u;
constexpr u32 parameter_group_2_entry = 0x8014E1A4u;
constexpr u32 moves_page_heading_text_ids = 0x8014E1ACu;
constexpr u32 move_slot_pow_text = 0x8014E1BCu;
constexpr u32 hud_panels_f64_1_over_60 = 0x8014E1C0u;
constexpr u32 move_choice_flag_mark_text = 0x8014E1C4u;
constexpr u32 hud_panels_f64_1_over_60_2 = 0x8014E1C8u;
constexpr u32 move_icon_text_bg = 0x8014E1D0u;
constexpr u32 move_icon_text_gh = 0x8014E1D4u;
constexpr u32 move_icon_text_blank = 0x8014E1D8u;
constexpr u32 move_damage_grade_strings = 0x8014E1F4u;
constexpr u32 menu_box_rects = 0x8014E224u;
constexpr u32 editor_state_music = 0x8014E350u;
constexpr u32 colour_table = 0x8014E3DCu;
constexpr u32 button_layout_text_ids = 0x8014E40Cu;
constexpr u32 card_names_layout_two = 0x8014E448u;
constexpr u32 card_names_layout_kind_2 = 0x8014E450u;
constexpr u32 card_names_layout_three = 0x8014E460u;
constexpr u32 card_names_layout_kind_10 = 0x8014E46Cu;
constexpr u32 card_names_layout_kind_11 = 0x8014E478u;
constexpr u32 card_names_layout_kind_12 = 0x8014E488u;
constexpr u32 card_names_layout_four = 0x8014E498u;
constexpr u32 special_shot_f64_pi_over_180 = 0x8014E4C0u;
constexpr u32 special_shot_f64_pi_over_180_2 = 0x8014E4D8u;
constexpr u32 special_shot_f64_pi = 0x8014E4E8u;
constexpr u32 special_shot_f64_minus_pi = 0x8014E4F8u;
constexpr u32 profile_number_field_limits = 0x8014E570u;
constexpr u32 editor_actors = 0x8014E5BCu;
constexpr u32 editor_next_screen_words = 0x8014E5C0u;
constexpr u32 editor_actor_draw_flags = 0x8014E5C4u;
constexpr u32 editor_state_money = 0x8014E5D4u;
constexpr u32 editor_state_mall_discount = 0x8014E5D8u;
constexpr u32 effect_particle_emitter = 0x8014E630u;
constexpr u32 scene_effects_state = 0x8014E634u;
constexpr u32 scene_effects_list_cursor = 0x8014E638u;
constexpr u32 scene_effects_list_banks = 0x8014E640u;
constexpr u32 page_text_file = 0x8014EDD0u;
constexpr u32 page_text_file_size = 0x8014EDD4u;
constexpr u32 parts_page_text_list_entries = 0x8014F664u;
constexpr u32 parts_page_part_table = 0x8014F7ACu;
constexpr u32 parts_page_part_colour_index = 0x8014F7B2u;
constexpr u32 parts_page_part_colour_count = 0x8014F7B3u;
constexpr u32 parts_page_part_looks_slot = 0x8014F7B4u;
constexpr u32 parts_page_part_kind = 0x8014F7B5u;
constexpr u32 player_setup_box_places_3 = 0x8014F874u;
constexpr u32 player_setup_box_places_5 = 0x8014F87Au;
constexpr u32 player_setup_box_places_7 = 0x8014F884u;
constexpr u32 player_setup_box_places_4 = 0x8014F892u;
constexpr u32 player_setup_box_places_6 = 0x8014F89Au;
constexpr u32 player_setup_row_layouts = 0x8014F8C8u;
constexpr u32 player_option_controllers_needed = 0x8014FA0Cu;
constexpr u32 player_option_row_layout = 0x8014FA0Du;
constexpr u32 player_option_pick_controllers = 0x8014FA0Eu;
constexpr u32 player_option_pick_1_controller = 0x8014FA0Fu;
constexpr u32 player_option_pick_2_controller = 0x8014FA10u;
constexpr u32 player_option_pick_3_controller = 0x8014FA11u;
constexpr u32 option_row_table = 0x8014FB4Cu;
constexpr u32 option_row_table_choices = 0x8014FB4Eu;
constexpr u32 option_row_rule_index = 0x8014FB50u;
constexpr u32 option_row_overlay_label = 0x8014FB54u;
constexpr u32 menu_frame_tex_coords = 0x8014FCC8u;
constexpr u32 keyboard_keys_frame_counter = 0x8014FCF8u;
constexpr u32 row_frame_pulse = 0x8014FCFCu;
constexpr u32 row_frame_pulse_rising = 0x8014FD00u;
constexpr u32 title_belt_row_labels = 0x8014FD04u;
constexpr u32 two_digit_number_strings = 0x8014FD14u;
constexpr u32 tournament_place_table_base = 0x8014FD38u;
constexpr u32 seeding_value_range_min = 0x8014FD90u;
constexpr u32 seeding_value_range_max = 0x8014FD91u;
constexpr u32 exhibition_match_type_labels = 0x8014FDB0u;
constexpr u32 exhibition_match_type_help = 0x8014FDB2u;
constexpr u32 exhibition_rows_context_0 = 0x8014FE08u;
constexpr u32 exhibition_rows_context_4 = 0x8014FE10u;
constexpr u32 exhibition_rows_context_5_6 = 0x8014FE14u;
constexpr u32 exhibition_rows_context_3 = 0x8014FE1Cu;
constexpr u32 exhibition_rows_context_1 = 0x8014FE24u;
constexpr u32 exhibition_rows_context_15 = 0x8014FE28u;
constexpr u32 exhibition_rows_context_2 = 0x8014FE2Cu;
constexpr u32 exhibition_rows_default = 0x8014FE40u;
constexpr u32 button_layout_button_masks = 0x8014FE44u;
constexpr u32 button_row_label_sets = 0x8014FE54u;
constexpr u32 button_row_label_sets_high = 0x8014FEC0u;
constexpr u32 ai_plan_32_jump_table = 0x8014FED0u;
constexpr u32 title_page_button_sets = 0x8014FEF8u;
constexpr u32 data_page_tab_row_labels = 0x8014FF10u;
constexpr u32 seeding_page_label_sets = 0x8014FF70u;
constexpr u32 screen_17_row_7_label_sets = 0x8014FF84u;
constexpr u32 card_match_kind_types = 0x8014FFACu;
constexpr u32 ai_plan_33_34_jump_table = 0x8014FFB8u;
constexpr u32 player_options_list_default = 0x8014FFF0u;
constexpr u32 player_options_list_type_4 = 0x8014FFF8u;
constexpr u32 player_options_list_ctx4_type_1 = 0x80150008u;
constexpr u32 player_options_list_ctx4_type_4 = 0x80150010u;
constexpr u32 player_options_list_ctx4_default = 0x80150018u;
constexpr u32 player_options_list_type_2 = 0x80150020u;
constexpr u32 player_options_list_rumble = 0x8015002Cu;
constexpr u32 vs_card_options_default = 0x80150038u;
constexpr u32 vs_card_options_tag = 0x80150040u;
constexpr u32 vs_card_options_two_entrants = 0x801500A4u;
constexpr u32 vs_card_options_two_entrants_tag = 0x801500ACu;
constexpr u32 difficulty_option_entrant_levels = 0x801500B4u;
constexpr u32 time_limit_by_rule_choice = 0x801500BCu;
constexpr u32 tag_out_of_place_by_rule_choice = 0x801500CCu;
constexpr u32 bracket_match_slot_table = 0x8015010Cu;
constexpr u32 edit_main_video_preview_on = 0x801502E0u;
constexpr u32 appearance_marker_screen_x = 0x801502E4u;
constexpr u32 appearance_marker_screen_y = 0x801502E8u;
constexpr u32 edit_field_max_lengths = 0x801502E9u;
constexpr u32 edit_field_extras = 0x801502EAu;
constexpr u32 parameter_marker_screen_x = 0x801502ECu;
constexpr u32 parameter_marker_screen_y = 0x801502F0u;
constexpr u32 ai_plan_65_66_f64_50 = 0x801502F8u;
constexpr u32 ai_plan_65_66_f64_130 = 0x80150300u;
constexpr u32 editor_question_choice = 0x80150301u;
constexpr u32 video_preview_frame_entry = 0x80150302u;
constexpr u32 menu_video_next_frame = 0x80150304u;
constexpr u32 menu_video_frame_timer = 0x80150306u;
constexpr u32 video_preview_frame_widget = 0x80150308u;
constexpr u32 video_preview_depth = 0x8015030Cu;
constexpr u32 page_list_widget = 0x80150310u;
constexpr u32 page_list_last_widget = 0x80150314u;
constexpr u32 parameter_points_left = 0x80150318u;
constexpr u32 page_kind = 0x8015031Cu;
constexpr u32 name_entry_page_text = 0x80150320u;
constexpr u32 name_entry_field = 0x80150330u;
constexpr u32 name_entry_count = 0x80150334u;
constexpr u32 name_entry_max_length = 0x80150338u;
constexpr u32 editor_roster_superstar = 0x8015033Cu;
constexpr u32 part_palette_a = 0x80150340u;
constexpr u32 part_palette_a_1 = 0x80150342u;
constexpr u32 days_in_month_table = 0x80150357u;
constexpr u32 part_palette_a_31 = 0x8015037Eu;
constexpr u32 part_palette_b = 0x80150380u;
constexpr u32 card_row_places_x = 0x80150388u;
constexpr u32 card_row_places_y = 0x8015038Au;
constexpr u32 card_venue_classes = 0x8015039Cu;
constexpr u32 card_venue_class_capacity = 0x801503A6u;
constexpr u32 part_palette_b_31 = 0x801503BEu;
constexpr u32 reset_choice = 0x801503C0u;
constexpr u32 appearance_line_ease_frames = 0x801503C4u;
constexpr u32 appearance_body_option_kind = 0x801503C8u;
constexpr u32 name_entry_letters_shift_base = 0x801503CAu;
constexpr u32 name_entry_letters_base = 0x801503CBu;
constexpr u32 style_row_cursor = 0x801503CCu;
constexpr u32 line_ease_frames = 0x801503D0u;
constexpr u32 parameters_points_overspent = 0x801503D4u;
constexpr u32 name_entry_text_buffer = 0x801503D8u;
constexpr u32 name_entry_text_cursor = 0x801503F8u;
constexpr u32 name_entry_button_pressed = 0x801503FCu;
constexpr u32 height_weight_value = 0x80150400u;
constexpr u32 weapon_page_start_weapon = 0x80150404u;
constexpr u32 weapon_page_saved_weapon = 0x80150408u;
constexpr u32 weapon_preview_delay = 0x8015040Cu;
constexpr u32 ai_plan_72_x_f64_330 = 0x80150410u;
constexpr u32 part_option_rows_part = 0x80150414u;
constexpr u32 part_option_rows_group = 0x80150418u;
constexpr u32 part_edit_body_option_kind = 0x8015041Cu;
constexpr u32 part_edit_body_option_kind_low = 0x8015041Fu;
constexpr u32 part_edit_part = 0x80150420u;
constexpr u32 part_edit_looks_value = 0x8015042Cu;
constexpr u32 part_edit_second_colour = 0x80150430u;
constexpr u32 part_edit_option_first = 0x80150434u;
constexpr u32 part_edit_option_second = 0x80150438u;
constexpr u32 part_edit_colour_bars_shown = 0x8015043Cu;
constexpr u32 part_edit_marker_row_widget = 0x80150440u;
constexpr u32 part_edit_second_marker_row_widget = 0x80150444u;
constexpr u32 part_edit_recheck_flag = 0x80150448u;
constexpr u32 part_edit_upper_body_choice_list = 0x8015044Cu;
constexpr u32 part_edit_ring_attire_choice_list = 0x80150450u;
constexpr u32 part_edit_entrance_attire_choice_list = 0x80150454u;
constexpr u32 profile_field_value_min = 0x8015045Cu;
constexpr u32 profile_field_value_end = 0x8015045Eu;
constexpr u32 gallery_page = 0x80150468u;
constexpr u32 gallery_cursor_item = 0x8015046Cu;
constexpr u32 profile_field_value_end_4 = 0x8015046Eu;
constexpr u32 gallery_turn_delay = 0x80150470u;
constexpr u32 gallery_page_count = 0x80150471u;
constexpr u32 gallery_item_slots = 0x80150478u;
constexpr u32 vs_card_slot_layouts = 0x8015047Cu;
constexpr u32 vs_card_slot_layout_y = 0x8015047Eu;
constexpr u32 keyboard_key_chars = 0x801504BCu;
constexpr u32 gallery_item_slot_99 = 0x801504DBu;
constexpr u32 gallery_item_slots_end = 0x801504DCu;
constexpr u32 gallery_page_step = 0x801504E0u;
constexpr u32 select_info_refresh_step = 0x801504F4u;
constexpr u32 editor_cursor_limit = 0x801504FCu;
constexpr u32 select_box = 0x80150500u;
constexpr u32 select_box_count = 0x80150504u;
constexpr u32 select_boxes = 0x80150508u;
constexpr u32 select_box_entry_count = 0x8015050Au;
constexpr u32 select_box_ids = 0x8015050Cu;
constexpr u32 special_match_table = 0x8015051Cu;
constexpr u32 special_match_table_ordinal = 0x8015051Du;
constexpr u32 ai_plan_103_f64_230 = 0x80150520u;
constexpr u32 ai_plan_105_109_jump_table = 0x80150540u;
constexpr u32 select_box_half = 0x80150610u;
constexpr u32 superstar_select_info_flag = 0x80150611u;
constexpr u32 select_held_box_entry = 0x80150614u;
constexpr u32 select_held_id = 0x80150618u;
constexpr u32 select_held_costume = 0x8015061Cu;
constexpr u32 select_confirmed = 0x80150620u;
constexpr u32 select_confirmed_low_byte = 0x80150623u;
constexpr u32 select_pick_made = 0x80150624u;
constexpr u32 select_ally_saved_superstar = 0x80150626u;
constexpr u32 select_ally_saved_costume = 0x80150628u;
constexpr u32 select_ally_saved_size = 0x8015062Au;
constexpr u32 remembered_superstar_set = 0x8015062Cu;
constexpr u32 remembered_superstar = 0x80150630u;
constexpr u32 remembered_costume = 0x80150634u;
constexpr u32 select_held_box = 0x80150638u;
constexpr u32 select_held_row = 0x8015063Cu;
constexpr u32 superstar_select_step = 0x80150640u;
constexpr u32 superstar_select_next_page = 0x80150644u;
constexpr u32 superstar_select_back_page = 0x80150648u;
constexpr u32 costume_copy_rows = 0x8015064Cu;
constexpr u32 costume_copy_row_5 = 0x80150651u;
constexpr u32 costume_copy_no_choice = 0x80150652u;
constexpr u32 move_choice_settle = 0x80150660u;
constexpr u32 move_subcategory = 0x80150664u;
constexpr u32 move_slots_chosen_slot = 0x80150668u;
constexpr u32 ai_plan_123_f64_180_2 = 0x80150670u;
constexpr u32 move_subcategory_count = 0x80150674u;
constexpr u32 ai_plan_127_129_f64_180 = 0x80150680u;
constexpr u32 move_slot_file_ids = 0x801506A0u;
constexpr u32 move_slots_list_cursor = 0x801506ACu;
constexpr u32 move_choice_entries = 0x801506B0u;
constexpr u32 preview_actor_count = 0x801506B4u;
constexpr u32 move_preview_slot = 0x801506B8u;
constexpr u32 move_preview_entry = 0x801506C0u;
constexpr u32 preview_anim_flags = 0x801506C2u;
constexpr u32 move_preview_move_id = 0x801506C4u;
constexpr u32 preview_anim_base = 0x801506C6u;
constexpr u32 preview_move_entry = 0x80150710u;
constexpr u32 preview_move_entry_kind = 0x80150712u;
constexpr u32 preview_idle_base = 0x80150716u;
constexpr u32 preview_move_second_anim_base = 0x80150718u;
constexpr u32 effect_records_timer = 0x8015072Cu;
constexpr u32 preview_anim_states = 0x8015075Cu;
constexpr u32 preview_anim_state_1 = 0x8015075Eu;
constexpr u32 preview_animation_kinds = 0x80150762u;
constexpr u32 preview_anim_one_short = 0x80150768u;
constexpr u32 preview_actor_kept_place_x = 0x80150770u;
constexpr u32 preview_actor_kept_place_y = 0x80150774u;
constexpr u32 match_unlock_records = 0x80150780u;
constexpr u32 match_unlock_flag_bits = 0x80150787u;
constexpr u32 preview_actor_reaction_states = 0x801507A0u;
constexpr u32 preview_actor_reaction_state_2 = 0x801507A4u;
constexpr u32 move_preview_restage_timer = 0x801507A6u;
constexpr u32 move_preview_fixed_staging = 0x801507A8u;
constexpr u32 mall_category = 0x801507B0u;
constexpr u32 mall_discount_percent = 0x801507B2u;
constexpr u32 mall_question = 0x801507B3u;
constexpr u32 mall_shown_money = 0x801507B4u;
constexpr u32 mall_coin_still = 0x801507B8u;
constexpr u32 mall_preview_delay = 0x801507B9u;
constexpr u32 mall_page_step = 0x801507BCu;
constexpr u32 mall_previewed_item = 0x801507C0u;
constexpr u32 mall_preview_animation = 0x801507C2u;
constexpr u32 mall_preview_anim_step = 0x801507C4u;
constexpr u32 mall_tab_cursor = 0x801507C5u;
constexpr u32 mall_coin_frame = 0x801507C6u;
constexpr u32 parts_page_preview_delay = 0x801507C8u;
constexpr u32 parts_page_last_choice_key = 0x801507CCu;
constexpr u32 row_slide_table = 0x801507D0u;
constexpr u32 pak_menu_has_choice = 0x801507D1u;
constexpr u32 pak_menu_story_group_count = 0x801507D2u;
constexpr u32 pak_menu_focus_row = 0x801507D3u;
constexpr u32 pak_menu_chosen_id = 0x801507D4u;
constexpr u32 pak_menu_target_id = 0x801507D8u;
constexpr u32 pak_menu_superstar_loaded = 0x801507DCu;
constexpr u32 pak_page_step = 0x801507E0u;
constexpr u32 gb_page_save_pointer = 0x801507E4u;
constexpr u32 gb_amount_target = 0x801507E8u;
constexpr u32 gb_shown_amount = 0x801507ECu;
constexpr u32 gb_transfer_count = 0x801507F0u;
constexpr u32 gb_superstar_index = 0x801507F1u;
constexpr u32 gb_transfer_count_step = 0x801507F2u;
constexpr u32 gb_shown_money = 0x801507F4u;
constexpr u32 gb_shown_count = 0x801507F8u;
constexpr u32 gb_shown_medals = 0x801507F9u;
constexpr u32 page_dialog_message = 0x801507FCu;
constexpr u32 dialog_kind = 0x80150800u;
constexpr u32 page_dialog_choice = 0x80150801u;
constexpr u32 page_dialog_pak_fix_question = 0x80150802u;
constexpr u32 keyboard_blank_char = 0x80150810u;
constexpr u32 menu_backdrop_mesh_ids = 0x80150820u;
constexpr u32 menu_backdrop_picture_ids = 0x801508BCu;
constexpr u32 menu_backdrop_part_mesh_list = 0x80150958u;
constexpr u32 menu_backdrop_part_picture_lists = 0x80150984u;
constexpr u32 menu_backdrop_frame_sequence = 0x801509ACu;
constexpr u32 collision_record_count = 0x80150A60u;
constexpr u32 match_end_margin_f64_100_over_255 = 0x80150A88u;

// === Front-End / Menus: option rows, effects, bracket layout [0x80150AA0 - 0x80151CD4] ===
//     option row texts, rule labels, row effects, effect segments, bracket split and layout tables
constexpr u32 option_row_choice_texts = 0x80150AA0u;
constexpr u32 options_choice_count = 0x80150AA4u;
constexpr u32 options_choice_count_byte = 0x80150AA5u;
constexpr u32 strike_target_kind_jump_table = 0x80150C90u;
constexpr u32 match_picture_table = 0x80150CECu;
constexpr u32 rule_index_by_label = 0x80150CF4u;
constexpr u32 rule_index_by_label_8 = 0x80150CFCu;
constexpr u32 rules_page_kind_label_lists = 0x80150D0Cu;
constexpr u32 menu_row_page_offset_x = 0x80150D44u;
constexpr u32 menu_row_page_offset_y = 0x80150D48u;
constexpr u32 menu_row_page_offset_z = 0x80150D4Cu;
constexpr u32 row_effect_colours_kind_0_1 = 0x80150DF0u;
constexpr u32 row_effect_colours_kind_2_3 = 0x80150E70u;
constexpr u32 state_80_grapple_phase_jump_table = 0x80150EB0u;
constexpr u32 row_effect_alt_colours_kind_4_up = 0x80150EF0u;
constexpr u32 row_effect_alt_colours_kind_0_3 = 0x80150F70u;
constexpr u32 row_effect_piece_kind_tables = 0x80151070u;
constexpr u32 body_points_f64_0p5 = 0x80151188u;
constexpr u32 effect_segment_records = 0x801511D4u;
constexpr u32 effect_segment_shift_sources = 0x801511F8u;
constexpr u32 effect_segment_lists = 0x8015123Cu;
constexpr u32 bracket_effect_offsets_b_01 = 0x801513C0u;
constexpr u32 bracket_effect_offsets_a_23 = 0x80151454u;
constexpr u32 bracket_effect_offsets_b_23 = 0x801514DCu;
constexpr u32 effect_segments_a = 0x80151508u;
constexpr u32 effect_segments_b = 0x8015152Cu;
constexpr u32 bracket_effect_toggle = 0x80151550u;
constexpr u32 effect_segment_total = 0x80151558u;
constexpr u32 effect_segment_count_a = 0x8015155Cu;
constexpr u32 effect_segment_count_b = 0x80151560u;
constexpr u32 effect_segment_stage = 0x80151564u;
constexpr u32 effect_segment_stage_frame = 0x80151568u;
constexpr u32 effect_segment_shift_mode = 0x8015156Cu;
constexpr u32 bracket_split_9_side = 0x80151574u;
constexpr u32 bracket_split_9_row = 0x80151575u;
constexpr u32 bracket_split_10_side = 0x80151584u;
constexpr u32 bracket_split_10_row = 0x80151585u;
constexpr u32 bracket_split_11_side = 0x80151594u;
constexpr u32 bracket_split_11_row = 0x80151595u;
constexpr u32 bracket_split_12_side = 0x801515A8u;
constexpr u32 bracket_split_12_row = 0x801515A9u;
constexpr u32 bracket_split_13_side = 0x801515BCu;
constexpr u32 bracket_split_13_row = 0x801515BDu;
constexpr u32 bracket_split_14_side = 0x801515D4u;
constexpr u32 bracket_split_14_row = 0x801515D5u;
constexpr u32 bracket_split_15_side = 0x801515ECu;
constexpr u32 bracket_split_15_row = 0x801515EDu;
constexpr u32 bracket_split_16_side = 0x80151608u;
constexpr u32 bracket_split_16_row = 0x80151609u;
constexpr u32 bracket_layout_3_entrants = 0x80151630u;
constexpr u32 bracket_layout_4_entrants = 0x801516E4u;
constexpr u32 bracket_layout_5_entrants = 0x801517E8u;
constexpr u32 bracket_layout_6_entrants = 0x8015193Cu;
constexpr u32 bracket_layout_7_entrants = 0x80151AE0u;
constexpr u32 bracket_layout_8_entrants = 0x80151CD4u;

// === Match Flags & Rules: run state and pause [0x80151ED0 - 0x80152750] ===
//     fade-in, quit, paused, kept song, area change, pause menu, bracket side layouts, name box bones, effect colour mode and texture cache
constexpr u32 match_fading_in = 0x80151ED0u;
constexpr u32 match_fade_in_delay = 0x80151ED1u;
constexpr u32 match_music_started = 0x80151ED2u;
constexpr u32 match_song_fade_frames = 0x80151ED3u;
constexpr u32 match_winner_song_delay = 0x80151ED4u;
constexpr u32 match_quit = 0x80151ED5u;
constexpr u32 match_done = 0x80151ED6u;
constexpr u32 hud_player_count = 0x80151ED7u;
constexpr u32 match_base_song = 0x80151ED8u;
constexpr u32 match_music_song = 0x80151EDAu;
constexpr u32 match_paused = 0x80151EDCu;
constexpr u32 match_pause_requester = 0x80151EDEu;
constexpr u32 hud_player_pads = 0x80151EE0u;
constexpr u32 match_leave_frames = 0x80151EE2u;
constexpr u32 area_change_fading = 0x80151EE6u;
constexpr u32 match_kept_entrant_song = 0x80151EE8u;
constexpr u32 rumble_entrant_song_frames = 0x80151EEAu;
constexpr u32 door_shove_fade_delay = 0x80151EECu;
constexpr u32 match_restart = 0x80151EF0u;
constexpr u32 area_change_target = 0x80151EF4u;
constexpr u32 area_change_pending = 0x80151EF8u;
constexpr u32 pause_menu_screen_bone = 0x80151F00u;
constexpr u32 pause_menu_display_list = 0x80151F10u;
constexpr u32 pause_flags = 0x80151F14u;
constexpr u32 bracket_side2_layout_4 = 0x80151F18u;
constexpr u32 pause_bone_own_display_list = 0x80151F19u;
constexpr u32 pause_menu_screen_matrix = 0x80151F9Cu;
constexpr u32 pause_display_lists = 0x80151FDCu;
constexpr u32 pause_question = 0x80151FE8u;
constexpr u32 pause_menu_cursor = 0x80151FEAu;
constexpr u32 pause_row_unavailable = 0x80151FECu;
constexpr u32 pause_row_1_unavailable = 0x80151FEDu;
constexpr u32 pause_row_2_unavailable = 0x80151FEEu;
constexpr u32 pause_row_4_unavailable = 0x80151FF0u;
constexpr u32 pause_row_5_unavailable = 0x80151FF1u;
constexpr u32 pause_player_count_2 = 0x80151FF2u;
constexpr u32 pause_player_count = 0x80151FF4u;
constexpr u32 pause_player = 0x80151FF6u;
constexpr u32 pause_camera_mode = 0x80151FF8u;
constexpr u32 pause_menu_pictures = 0x80152000u;
constexpr u32 bracket_side2_layout_5 = 0x8015201Cu;
constexpr u32 pause_cursor_picture = 0x8015202Cu;
constexpr u32 name_box_bone = 0x801520B0u;
constexpr u32 name_box_display_list = 0x801520C0u;
constexpr u32 name_box_screen_bone = 0x801520C4u;
constexpr u32 name_box_bone_own_display_list = 0x801520C9u;
constexpr u32 name_box_screen_matrix = 0x8015214Cu;
constexpr u32 bracket_side2_layout_6 = 0x80152170u;
constexpr u32 name_box_list_buffers = 0x80152190u;
constexpr u32 bracket_side2_layout_7 = 0x80152314u;
constexpr u32 bracket_side2_layout_8 = 0x80152508u;
constexpr u32 effect_record_count = 0x801525B4u;
constexpr u32 effect_sound = 0x801525B6u;
constexpr u32 effect_group_set = 0x801525B8u;
constexpr u32 effect_highest_flag7_group = 0x801525BAu;
constexpr u32 effect_colour_mode = 0x801525BCu;
constexpr u32 effect_particle_spin_matrices = 0x801525C0u;
constexpr u32 effect_particle_spin_matrix_1 = 0x80152600u;
constexpr u32 effect_particle_spin_matrix_2 = 0x80152640u;
constexpr u32 effect_texture_cache_blocks = 0x801526C0u;
constexpr u32 effect_resident_texture_ptr = 0x80152700u;
constexpr u32 effect_texture_files = 0x80152708u;
constexpr u32 effect_texture_use_order = 0x80152728u;
constexpr u32 effect_texture_lru_slot = 0x80152746u;
constexpr u32 effect_texture_cache_slots = 0x80152750u;

// === HUD: name boxes, clock, counts, popups [0x80153194 - 0x801555EC] ===
//     lower / upper name boxes, match clock glyphs, pin count, popups, count-out digits, HUD layout palettes, player HUD pictures
constexpr u32 lower_name_box_state = 0x80153194u;
constexpr u32 lower_name_box_shown = 0x80153196u;
constexpr u32 lower_name_box_x = 0x80153198u;
constexpr u32 lower_name_box_y = 0x8015319Au;
constexpr u32 lower_name_box_text = 0x8015319Cu;
constexpr u32 name_box_pending = 0x801531A0u;
constexpr u32 name_box_ready = 0x801531A2u;
constexpr u32 upper_name_box_record = 0x801531A4u;
constexpr u32 upper_name_box_shown = 0x801531A6u;
constexpr u32 upper_name_box_x = 0x801531A8u;
constexpr u32 upper_name_box_y = 0x801531AAu;
constexpr u32 upper_name_box_text = 0x801531ACu;
constexpr u32 upper_name_box_drawn = 0x801532B0u;
constexpr u32 upper_name_box_state = 0x801532B2u;
constexpr u32 match_frames = 0x801532C0u;
constexpr u32 hud_panel_frame_counter = 0x801532C4u;
constexpr u32 rw_clock_shown_minute_tens = 0x801532C8u;
constexpr u32 rw_clock_shown_minute_units = 0x801532C9u;
constexpr u32 rw_clock_shown_colon = 0x801532CAu;
constexpr u32 rw_clock_shown_second_tens = 0x801532CBu;
constexpr u32 rw_clock_shown_second_units = 0x801532CCu;
constexpr u32 plate_name_text = 0x801532D0u;
constexpr u32 hud_extra_bones = 0x801532E0u;
constexpr u32 hud_extra_bone_draw_object = 0x801532F4u;
constexpr u32 match_clock_glyph_1 = 0x801533BCu;
constexpr u32 match_clock_glyph_1_draw_object = 0x801533D0u;
constexpr u32 match_clock_glyph_2 = 0x80153498u;
constexpr u32 match_clock_glyph_2_draw_object = 0x801534ACu;
constexpr u32 match_clock_glyph_3 = 0x80153574u;
constexpr u32 match_clock_glyph_3_draw_object = 0x80153588u;
constexpr u32 match_clock_glyph_4 = 0x80153650u;
constexpr u32 match_clock_glyph_4_draw_object = 0x80153664u;
constexpr u32 hud_digit_pictures = 0x80153730u;
constexpr u32 hud_digit_colon_picture = 0x80153780u;
constexpr u32 hud_popup_1_bone = 0x80153788u;
constexpr u32 hud_pin_count_object = 0x8015379Cu;
constexpr u32 hud_popup_2_bone = 0x80153868u;
constexpr u32 hud_popup_2 = 0x8015387Cu;
constexpr u32 pin_count_sprites = 0x80153914u;
constexpr u32 pin_count_sprite_1 = 0x80153948u;
constexpr u32 pin_count_sprites_b = 0x801539B4u;
constexpr u32 pin_count_sprite_b_1 = 0x801539E8u;
constexpr u32 referee_count = 0x80153A84u;
constexpr u32 referee_count_frames = 0x80153A86u;
constexpr u32 hud_popup_3_bone = 0x80153A88u;
constexpr u32 hud_popup_3 = 0x80153A9Cu;
constexpr u32 count_out_ones_bone = 0x80153B64u;
constexpr u32 count_out_ones_object = 0x80153B78u;
constexpr u32 hud_popup_4_bone = 0x80153C40u;
constexpr u32 hud_popup_4 = 0x80153C54u;
constexpr u32 count_out_ones_red_bone = 0x80153D1Cu;
constexpr u32 count_out_ones_red_object = 0x80153D30u;
constexpr u32 count_out_first_digit_parts = 0x80153E00u;
constexpr u32 count_out_ones_sprites = 0x80154008u;
constexpr u32 count_out_digit_parts_b = 0x80154210u;
constexpr u32 count_out_ones_red_sprites = 0x80154418u;
constexpr u32 count_out_popup_frames = 0x80154620u;
constexpr u32 count_out_number = 0x80154622u;
constexpr u32 count_out_digit_places = 0x80154624u;
constexpr u32 count_out_ones_place = 0x80154626u;
constexpr u32 count_out_digit_styles = 0x80154628u;
constexpr u32 count_out_digit_1 = 0x8015462Au;
constexpr u32 hud_queued_count_message = 0x8015462Cu;
constexpr u32 hud_queued_message_delay = 0x8015462Eu;
constexpr u32 hud_count_message_frames = 0x80154630u;
constexpr u32 hud_count_value = 0x80154632u;
constexpr u32 hud_count_shown = 0x80154634u;
constexpr u32 player_hud_source_pictures = 0x801549F8u;
constexpr u32 player_hud_source_pictures_1 = 0x80154A00u;
constexpr u32 hud_palette_pairs = 0x80154A08u;
constexpr u32 hud_layout_palette_lists = 0x80154A0Cu;
constexpr u32 tag_team_name_and_text = 0x80154A50u;
constexpr u32 tag_team_name_suffix_text = 0x80154A54u;
constexpr u32 reign_first_text = 0x80154A58u;
constexpr u32 reign_ordinal_prefix_text = 0x80154A5Cu;
constexpr u32 reign_ordinal_suffix_text = 0x80154A60u;
constexpr u32 entrant_ordinal_team_text = 0x80154A64u;
constexpr u32 entrant_ordinal_person_text = 0x80154A70u;
constexpr u32 profile_special_measure_text_1 = 0x80154AB0u;
constexpr u32 profile_special_measure_text_2 = 0x80154AB8u;
constexpr u32 profile_special_measure_text_3 = 0x80154AC0u;
constexpr u32 team_name_separator_text = 0x80154B38u;
constexpr u32 results_table_mark_text = 0x80154E20u;
constexpr u32 results_table_dash_text = 0x80154E24u;
constexpr u32 player_hud_mark_picture = 0x80154EF0u;
constexpr u32 player_hud_special_picture = 0x80154EF8u;
constexpr u32 player_hud_danger_picture = 0x80154F00u;
constexpr u32 set_up_match_slots_jump_table = 0x80155240u;
constexpr u32 rumble_sim_start_entrants = 0x80155280u;
constexpr u32 rumble_sim_start_cpu_flags = 0x80155290u;
constexpr u32 hud_extra_quad_bone = 0x801555D8u;
constexpr u32 hud_extra_quad_draw_object = 0x801555ECu;

// === Front-End / Menus: display lists, rows and screens [0x80155620 - 0x80158E96] ===
//     menu rows and display lists, name panels, results table, card matches, backdrops, rumble countdown, page memory, screen history, menu screens, HUD sprites
constexpr u32 menu_screen_after_camera_move = 0x80155620u;
constexpr u32 menu_rows = 0x80155624u;
constexpr u32 row_object_pool = 0x80155628u;
constexpr u32 menu_display_lists = 0x8015562Cu;
constexpr u32 menu_display_list = 0x80155630u;
constexpr u32 menu_buffer_bank = 0x80155634u;
constexpr u32 menu_vertices = 0x80155638u;
constexpr u32 menu_row_count = 0x8015563Cu;
constexpr u32 menu_row_scale = 0x80155640u;
constexpr u32 select_name_panel_vertex_buffer = 0x80155650u;
constexpr u32 select_name_panel_vertex_index = 0x80155654u;
constexpr u32 mode_header_vertices = 0x80155658u;
constexpr u32 mode_header_vertex_index = 0x8015565Cu;
constexpr u32 select_name_panel_vertex_banks = 0x80155668u;
constexpr u32 hud_top_left_quad_part = 0x801556B8u;
constexpr u32 mode_header_vertex_banks = 0x80155770u;
constexpr u32 small_font_glyph_sheet = 0x80155F90u;
constexpr u32 text_grid_lines = 0x80156770u;
constexpr u32 text_grid_line_2_cut = 0x80156800u;
constexpr u32 hud_name_plate_palette = 0x80156860u;
constexpr u32 move_preview_men_count = 0x80156950u;
constexpr u32 select_picks_backup = 0x801569A0u;
constexpr u32 widget_double_pool_records = 0x80156AD0u;
constexpr u32 results_table_records = 0x80156B80u;
constexpr u32 results_record_points = 0x80156BACu;
constexpr u32 results_record_minus_points = 0x80156BAEu;
constexpr u32 results_record_bonus_points = 0x80156BB0u;
constexpr u32 card_match_filled = 0x80156C48u;
constexpr u32 card_match_filled_14 = 0x80156C56u;
constexpr u32 menu_backdrop_object_b = 0x80156C60u;
constexpr u32 menu_backdrop_object_b_draw_object = 0x80156C74u;
constexpr u32 backdrop_object_b_hidden = 0x80156C78u;
constexpr u32 menu_backdrop_object_b_matrix = 0x80156C7Cu;
constexpr u32 menu_backdrop_part_pools = 0x80156D40u;
constexpr u32 menu_backdrop_part_meshes = 0x80156D68u;
constexpr u32 menu_backdrop_object_a = 0x80156F70u;
constexpr u32 menu_backdrop_object_a_draw_object = 0x80156F84u;
constexpr u32 backdrop_object_a_hidden = 0x80156F88u;
constexpr u32 menu_backdrop_object_a_matrix = 0x80156F8Cu;
constexpr u32 menu_backdrop_pool = 0x8015704Cu;
constexpr u32 menu_backdrop_model_parts = 0x80157050u;
constexpr u32 rumble_entrant_name_plate = 0x801578C0u;
constexpr u32 rumble_countdown_pictures = 0x80157CD0u;
constexpr u32 rumble_countdown_pictures_11 = 0x80157D28u;
constexpr u32 rumble_countdown_number_bone = 0x80157D30u;
constexpr u32 rumble_countdown_number_object = 0x80157D44u;
constexpr u32 rumble_countdown_part = 0x80157E10u;
constexpr u32 rumble_countdown_panel_bone = 0x80157E48u;
constexpr u32 rumble_countdown_panel_object = 0x80157E5Cu;
constexpr u32 rumble_countdown_frame_part = 0x80157F28u;
constexpr u32 rumble_countdown_shown = 0x80157F5Cu;
constexpr u32 rumble_countdown_offset = 0x80157F5Du;
constexpr u32 backdrop_object_c_bone = 0x80158028u;
constexpr u32 backdrop_object_c_hidden = 0x80158040u;
constexpr u32 backdrop_object_c_matrix = 0x80158044u;
constexpr u32 menu_backdrop_object_c_part = 0x80158108u;
constexpr u32 backdrop_turn_flags = 0x8015813Cu;
constexpr u32 backdrop_turn_frames = 0x8015813Eu;
constexpr u32 backdrop_turn_step = 0x80158140u;
constexpr u32 backdrop_frame_counter = 0x80158144u;
constexpr u32 title_idle = 0x80158150u;
constexpr u32 remembered_choices = 0x80158154u;
constexpr u32 remembered_player = 0x80158155u;
constexpr u32 page_memory = 0x80158156u;
constexpr u32 remembered_choice_3 = 0x80158157u;
constexpr u32 remembered_title = 0x80158158u;
constexpr u32 pages_number = 0x80158159u;
constexpr u32 match_stats_money = 0x80158160u;
constexpr u32 card_audience_change_index = 0x80158164u;
constexpr u32 page_editable = 0x80158168u;
constexpr u32 card_presets = 0x80158170u;
constexpr u32 card_preset_subtitle = 0x80158186u;
constexpr u32 card_venue = 0x8015819Cu;
constexpr u32 card_match_count = 0x8015819Du;
constexpr u32 card_price = 0x801581A0u;
constexpr u32 card_preset_date = 0x801581A2u;
constexpr u32 card_measure = 0x801581A4u;
constexpr u32 menu_cursor_row = 0x801581A8u;
constexpr u32 menu_music_song = 0x801581B0u;
constexpr u32 card_match_history_count = 0x801581B4u;
constexpr u32 page_to_open = 0x801581C0u;
constexpr u32 menu_pulse_level = 0x801581C2u;
constexpr u32 screen_14_list_count = 0x801581C8u;
constexpr u32 card_page_set_up = 0x801581E8u;
constexpr u32 keyboard_grid_column = 0x801581F0u;
constexpr u32 keyboard_grid_row = 0x801581F4u;
constexpr u32 entrant_swap_row_x = 0x801581F8u;
constexpr u32 entrant_swap_target_y = 0x801581FCu;
constexpr u32 menu_pulse = 0x80158200u;
constexpr u32 title_reign_entry = 0x80158208u;
constexpr u32 seeding_choice = 0x8015820Cu;
constexpr u32 screen_history_screen_bytes = 0x80158217u;
constexpr u32 screen_history = 0x80158218u;
constexpr u32 screen_history_last = 0x80158296u;
constexpr u32 remembered_settings_slot = 0x80158298u;
constexpr u32 match_stats_rating = 0x8015829Cu;
constexpr u32 page_word_a = 0x801582A0u;
constexpr u32 page_word_b = 0x801582A4u;
constexpr u32 field_label = 0x801582A8u;
constexpr u32 keyboard_mode = 0x801582ACu;
constexpr u32 results_panel_end_code = 0x801582C0u;
constexpr u32 saved_remembered_choices = 0x801582C8u;
constexpr u32 menu_vertex_cursor = 0x80158328u;
constexpr u32 screen_history_count = 0x8015832Cu;
constexpr u32 profile_preview_state = 0x80158330u;
constexpr u32 editor_abilities = 0x80158334u;
constexpr u32 menu_cursor_direction = 0x80158338u;
constexpr u32 select_name_panel_flash_on = 0x8015833Cu;
constexpr u32 match_result = 0x80158344u;
constexpr u32 options_working_copy = 0x8015834Cu;
constexpr u32 menu_screen_cursor = 0x80158364u;
constexpr u32 menu_screen_cleared_at_start = 0x80158366u;
constexpr u32 menu_screen_rows = 0x80158374u;
constexpr u32 menu_screen_0_bone = 0x801583B8u;
constexpr u32 menu_screen_0_draw_state = 0x801583BCu;
constexpr u32 menu_screen_next_bone = 0x801583C0u;
constexpr u32 menu_screen_1_bone = 0x801584F0u;
constexpr u32 page_cursor = 0x8015897Cu;
constexpr u32 page_rows = 0x8015898Cu;
constexpr u32 hud_sprite_bones = 0x801589C0u;
constexpr u32 hud_message_sprite_draw_objects = 0x801589D4u;
constexpr u32 player_page_screen_record = 0x80158AB0u;
constexpr u32 player_page_rows = 0x80158AC4u;
constexpr u32 exhibition_screen_record = 0x80158BE8u;
constexpr u32 match_type_cursor = 0x80158BECu;
constexpr u32 exhibition_screen_rows = 0x80158BFCu;
constexpr u32 team_size_screen = 0x80158D20u;
constexpr u32 team_size_screen_cursor = 0x80158D24u;
constexpr u32 hud_sprite_parts = 0x80158D30u;
constexpr u32 team_size_rows = 0x80158D34u;
constexpr u32 hud_sprite_records = 0x80158E00u;
constexpr u32 hud_message_sprite_files = 0x80158E04u;
constexpr u32 hud_message_sprite_frames = 0x80158E06u;
constexpr u32 hud_sprite_target_alpha = 0x80158E07u;
constexpr u32 hud_sprite_target_x = 0x80158E08u;
constexpr u32 hud_sprite_target_y = 0x80158E0Au;
constexpr u32 hud_message_sprite_level = 0x80158E0Cu;
constexpr u32 hud_sprite_x = 0x80158E10u;
constexpr u32 hud_sprite_y = 0x80158E14u;
constexpr u32 hud_sprite_scale_x = 0x80158E18u;
constexpr u32 hud_sprite_scale_y = 0x80158E1Cu;
constexpr u32 hud_sprite_red = 0x80158E20u;
constexpr u32 hud_sprite_green = 0x80158E21u;
constexpr u32 hud_sprite_blue = 0x80158E22u;
constexpr u32 number_screen_rows = 0x80158E6Cu;
constexpr u32 hud_message = 0x80158E90u;
constexpr u32 hud_message_timer = 0x80158E94u;
constexpr u32 hud_men_in_view_bits = 0x80158E96u;

// === Scene / Camera / Lighting: match camera and step context [0x80158E98 - 0x80159414] ===
//     placed players, area cameras, final camera, camera shots, step context, match end and elimination bits, rumble entrances, random state, replay
constexpr u32 hud_placed_players = 0x80158E98u;
constexpr u32 two_man_camera_view_frames = 0x80158EA2u;
constexpr u32 camera_pair_angle = 0x80158EA4u;
constexpr u32 special_shot_angle = 0x80158EA8u;
constexpr u32 match_area_camera_0 = 0x80158EB0u;
constexpr u32 match_area_camera_1 = 0x80158EB8u;
constexpr u32 men_in_match = 0x80158F10u;
constexpr u32 men_in_match_low_byte = 0x80158F11u;
constexpr u32 overlay_quad_level = 0x80158F12u;
constexpr u32 overlay_quad_alpha = 0x80158F13u;
constexpr u32 overlay_quad_bone = 0x80158F18u;
constexpr u32 overlay_quad_draw_object = 0x80158F2Cu;
constexpr u32 tournament_screen_record = 0x80158F90u;
constexpr u32 bracket_cursor = 0x80158F94u;
constexpr u32 bracket_widgets = 0x80158FA4u;
constexpr u32 camera_final = 0x80158FF4u;
constexpr u32 camera_final_eye_y = 0x80158FF8u;
constexpr u32 camera_final_eye_z = 0x80158FFCu;
constexpr u32 camera_final_target_x = 0x80159000u;
constexpr u32 camera_final_target_y = 0x80159004u;
constexpr u32 camera_final_target_z = 0x80159008u;
constexpr u32 match_camera_start_vector = 0x8015900Cu;
constexpr u32 special_shot_random_offset = 0x80159018u;
constexpr u32 camera_zoom = 0x80159020u;
constexpr u32 camera_state = 0x80159024u;
constexpr u32 match_camera_eye_y = 0x80159028u;
constexpr u32 match_camera_eye_z = 0x8015902Cu;
constexpr u32 match_camera_at_x = 0x80159030u;
constexpr u32 match_camera_at_y = 0x80159034u;
constexpr u32 match_camera_at_z = 0x80159038u;
constexpr u32 camera_shot_eye = 0x8015903Cu;
constexpr u32 match_camera_shot_eye_y = 0x80159040u;
constexpr u32 match_camera_shot_eye_z = 0x80159044u;
constexpr u32 match_camera_shot_at_x = 0x80159048u;
constexpr u32 match_camera_shot_at_y = 0x8015904Cu;
constexpr u32 match_camera_shot_at_z = 0x80159050u;
constexpr u32 camera_copy = 0x80159058u;
constexpr u32 camera_copy_eye_y = 0x8015905Cu;
constexpr u32 camera_copy_eye_z = 0x80159060u;
constexpr u32 camera_copy_at_x = 0x80159064u;
constexpr u32 camera_copy_at_y = 0x80159068u;
constexpr u32 camera_copy_at_z = 0x8015906Cu;
constexpr u32 rumble_entrant_song_id = 0x80159070u;
constexpr u32 camera_mode = 0x80159074u;
constexpr u32 kept_pause_option_row5 = 0x80159076u;
constexpr u32 step_slot = 0x80159080u;
constexpr u32 step_target_slot = 0x80159084u;
constexpr u32 step_team_mate_slot = 0x80159088u;
constexpr u32 step_link_slot = 0x8015908Cu;
constexpr u32 step_partner_slot = 0x80159090u;
constexpr u32 step_taunt_input = 0x80159094u;
constexpr u32 step_stick_x = 0x80159098u;
constexpr u32 step_stick_y = 0x8015909Cu;
constexpr u32 step_controls_held = 0x801590A0u;
constexpr u32 step_controls_pressed = 0x801590A2u;
constexpr u32 step_controls_held_recent = 0x801590A4u;
constexpr u32 step_controls_pressed_recent = 0x801590A6u;
constexpr u32 step_controls_held_previous = 0x801590A8u;
constexpr u32 step_his_record = 0x801590ACu;
constexpr u32 step_target_record = 0x801590B0u;
constexpr u32 step_other_record_1 = 0x801590B4u;
constexpr u32 step_other_record_2 = 0x801590B8u;
constexpr u32 step_other_record_3 = 0x801590BCu;
constexpr u32 title_history_screen_record = 0x801590C8u;
constexpr u32 title_history_screen_cursor = 0x801590CCu;
constexpr u32 screen_record_now = 0x801590DCu;
constexpr u32 wrestler_step_start_slot = 0x801591F8u;
constexpr u32 pin_count = 0x80159200u;
constexpr u32 pin_count_man = 0x80159204u;
constexpr u32 pin_count_man_low_half = 0x80159206u;
constexpr u32 match_end_stamina_margin = 0x80159208u;
constexpr u32 match_ended_from_pause = 0x8015920Cu;
constexpr u32 rumble_entrant_count = 0x80159210u;
constexpr u32 rumble_next_entrant = 0x80159214u;
constexpr u32 rumble_out_bits_low = 0x80159228u;
constexpr u32 match_elimination_bits_w1 = 0x8015922Cu;
constexpr u32 rumble_out_bits_high = 0x80159230u;
constexpr u32 match_elimination_bits_w3 = 0x80159234u;
constexpr u32 slot_dpad = 0x80159250u;
constexpr u32 rumble_walk_in_clock = 0x80159260u;
constexpr u32 rumble_entrance_count = 0x80159264u;
constexpr u32 data_page_screen_record = 0x80159338u;
constexpr u32 data_page_cursor = 0x8015933Cu;
constexpr u32 data_page_tab = 0x80159342u;
constexpr u32 data_page_rows = 0x8015934Cu;
constexpr u32 match_random_state = 0x80159350u;
constexpr u32 match_random_increment = 0x80159354u;
constexpr u32 match_random_pool = 0x80159358u;
constexpr u32 replay_wrestler_rings = 0x801593E8u;
constexpr u32 replay_prop_rings = 0x801593ECu;
constexpr u32 replay_slot_a = 0x801593F0u;
constexpr u32 replay_slot_b = 0x801593F4u;
constexpr u32 replay_frame = 0x801593F8u;
constexpr u32 replay_length = 0x801593FCu;
constexpr u32 finish_replay_frames_back = 0x80159400u;
constexpr u32 replay_ring_position = 0x80159404u;
constexpr u32 replay_start_position = 0x80159408u;
constexpr u32 replay_end_position = 0x8015940Cu;
constexpr u32 replay_camera_word = 0x80159410u;
constexpr u32 replay_kind = 0x80159414u;

// === Front-End / Menus: per-screen records [0x80159470 - 0x8015B84C] ===
//     records, cursors and rows for the card, seeding, rules, story, stats, select, results, editor, profile, moves and parameters screens; keyboard
constexpr u32 screen_14_record = 0x80159470u;
constexpr u32 screen_14_cursor = 0x80159474u;
constexpr u32 screen_14_top = 0x8015947Au;
constexpr u32 screen_14_rows = 0x80159484u;
constexpr u32 result_up = 0x801594D0u;
constexpr u32 camera_shot = 0x801594D2u;
constexpr u32 hud_count_message_pending = 0x801594D4u;
constexpr u32 match_area_changed = 0x801594D8u;
constexpr u32 hud_panels_enabled = 0x801594DCu;
constexpr u32 ai_kind_chance_standing = 0x80159510u;
constexpr u32 card_screen = 0x801595A8u;
constexpr u32 card_page_cursor = 0x801595ACu;
constexpr u32 card_mode = 0x801595B2u;
constexpr u32 card_screen_rows = 0x801595BCu;
constexpr u32 match_clock = 0x801595F8u;
constexpr u32 match_clock_seconds_low_half = 0x801595FEu;
constexpr u32 ai_target_now = 0x80159618u;
constexpr u32 rumble_winner_costume_bytes = 0x8015961Du;
constexpr u32 ai_kind_chance_standing_strong = 0x80159624u;
constexpr u32 match_area = 0x80159628u;
constexpr u32 match_wanted_area = 0x80159670u;
constexpr u32 ai_own_x = 0x80159674u;
constexpr u32 ai_own_y = 0x80159678u;
constexpr u32 ai_own_z = 0x8015967Cu;
constexpr u32 seeding_page_screen = 0x801596E0u;
constexpr u32 seeding_screen_cursor = 0x801596E4u;
constexpr u32 seeding_first_pick_made = 0x801596EAu;
constexpr u32 seeding_page_rows = 0x801596F4u;
constexpr u32 menu_screen_17 = 0x80159818u;
constexpr u32 screen_17_cursor = 0x8015981Cu;
constexpr u32 screen_17_rows = 0x8015982Cu;
constexpr u32 options_cursor = 0x80159954u;
constexpr u32 options_screen_rows = 0x80159964u;
constexpr u32 ai_difficulty = 0x80159980u;
constexpr u32 screen_19_state = 0x80159A8Cu;
constexpr u32 screen_19_moving = 0x80159A92u;
constexpr u32 screen_19_rows = 0x80159A9Cu;
constexpr u32 button_layout_screen_rows = 0x80159BD4u;
constexpr u32 rules_screen_record = 0x80159CF8u;
constexpr u32 rules_screen_cursor = 0x80159CFCu;
constexpr u32 rules_screen_moving = 0x80159D02u;
constexpr u32 rules_page_rows = 0x80159D0Cu;
constexpr u32 championship_list_screen = 0x80159E30u;
constexpr u32 championship_list_cursor = 0x80159E34u;
constexpr u32 championship_list_rows = 0x80159E44u;
constexpr u32 story_page_screen = 0x80159F68u;
constexpr u32 story_page_cursor = 0x80159F6Cu;
constexpr u32 story_page_moving = 0x80159F72u;
constexpr u32 story_page_rows = 0x80159F7Cu;
constexpr u32 match_stats_screen_cursor = 0x8015A0A4u;
constexpr u32 match_stats_screen_rows = 0x8015A0B4u;
constexpr u32 vs_card_screen = 0x8015A1D8u;
constexpr u32 vs_card_cursor = 0x8015A1DCu;
constexpr u32 vs_card_moving = 0x8015A1E2u;
constexpr u32 vs_card_rows = 0x8015A1ECu;
constexpr u32 select_screen_26_moving = 0x8015A31Au;
constexpr u32 select_screen_26_x = 0x8015A31Cu;
constexpr u32 select_screen_26_matrix = 0x8015A384u;
constexpr u32 select_screen_27_moving = 0x8015A452u;
constexpr u32 select_screen_27_x = 0x8015A454u;
constexpr u32 select_screen_27_matrix = 0x8015A4BCu;
constexpr u32 results_table_screen_cursor = 0x8015A584u;
constexpr u32 results_table_rows = 0x8015A594u;
constexpr u32 results_page_screen = 0x8015A6B8u;
constexpr u32 results_page_cursor = 0x8015A6BCu;
constexpr u32 results_page_moving = 0x8015A6C2u;
constexpr u32 results_page_rows = 0x8015A6CCu;
constexpr u32 ai_record_now = 0x8015A6F0u;
constexpr u32 ai_kind_chance_lying = 0x8015A6F4u;
constexpr u32 match_move_id_table = 0x8015A700u;
constexpr u32 effect_resident_texture_buffer = 0x8015A750u;
constexpr u32 keyboard_screen_record = 0x8015A7F0u;
constexpr u32 keyboard_button_row = 0x8015A7F4u;
constexpr u32 calendar_mode = 0x8015A7FAu;
constexpr u32 keyboard_page_rows = 0x8015A804u;
constexpr u32 superstar_editor_screen_record = 0x8015A928u;
constexpr u32 superstar_editor_screen_cursor = 0x8015A92Cu;
constexpr u32 select_cursor_pick = 0x8015A932u;
constexpr u32 superstar_editor_screen_rows = 0x8015A93Cu;
constexpr u32 profile_page_screen = 0x8015AA60u;
constexpr u32 profile_page_cursor = 0x8015AA64u;
constexpr u32 profile_page_rows = 0x8015AA74u;
constexpr u32 parts_page_screen_record = 0x8015AB98u;
constexpr u32 parts_page_cursor_row = 0x8015AB9Cu;
constexpr u32 part_page_rows = 0x8015ABACu;
constexpr u32 moves_page_screen_record = 0x8015ACD0u;
constexpr u32 moves_page_cursor = 0x8015ACD4u;
constexpr u32 moves_page_move = 0x8015ACDAu;
constexpr u32 move_page_rows = 0x8015ACE4u;
constexpr u32 parameters_screen_record = 0x8015AE08u;
constexpr u32 parameters_screen_cursor = 0x8015AE0Cu;
constexpr u32 parameters_page_rows = 0x8015AE1Cu;
constexpr u32 move_choice_screen_record = 0x8015AF40u;
constexpr u32 move_choice_screen_cursor = 0x8015AF44u;
constexpr u32 move_choice_screen_rows = 0x8015AF54u;
constexpr u32 frame_overlay_rows = 0x8015B1C4u;
constexpr u32 screen_39_rows = 0x8015B2FCu;
constexpr u32 screen_40_kept_step = 0x8015B42Au;
constexpr u32 screen_changed = 0x8015B7C8u;
constexpr u32 screen_39_slots = 0x8015B7D0u;
constexpr u32 screen_39_slot_direction = 0x8015B7D6u;
constexpr u32 select_state = 0x8015B80Cu;
constexpr u32 match_winner = 0x8015B810u;
constexpr u32 measure_whole_cursor = 0x8015B818u;
constexpr u32 measure_tenths_cursor = 0x8015B81Cu;
constexpr u32 keyboard_value = 0x8015B820u;
constexpr u32 measure_value = 0x8015B824u;
constexpr u32 select_label_pair_ids = 0x8015B828u;
constexpr u32 select_label_pair_values = 0x8015B82Au;
constexpr u32 select_label_pair_count = 0x8015B84Cu;

// === Scene / Camera / Lighting: editor looks, scene actors, intro scene [0x8015B898 - 0x80162DE0] ===
//     editor looks and moves, results table stats, edited reigns, scene actor targets and animations, intro scene, entrant belt flags, match scene bits
constexpr u32 editor_looks = 0x8015B898u;
constexpr u32 button_layout_rows = 0x8015B8A0u;
constexpr u32 editor_moves = 0x8015B924u;
constexpr u32 match_type_settings = 0x8015B928u;
constexpr u32 results_table_slot_stats = 0x8015B930u;
constexpr u32 results_table_slot_last_cell = 0x8015B958u;
constexpr u32 menu_sound = 0x8015B9E0u;
constexpr u32 select_current_team_first_pick = 0x8015B9E4u;
constexpr u32 edited_reign_record = 0x8015B9E8u;
constexpr u32 edited_reign_champion = 0x8015B9EAu;
constexpr u32 edited_reign_partner = 0x8015B9EBu;
constexpr u32 edited_reign_costume = 0x8015B9ECu;
constexpr u32 edited_reign_partner_costume = 0x8015B9EDu;
constexpr u32 edited_reign_count = 0x8015B9EEu;
constexpr u32 widget_pool_2_records = 0x8015BB0Cu;
constexpr u32 scene_actor_walk_targets = 0x8015C890u;
constexpr u32 intro_tick_count = 0x8015C8D8u;
constexpr u32 scene_stage = 0x8015C8E0u;
constexpr u32 intro_skippable = 0x8015C8E4u;
constexpr u32 victory_scene_looks = 0x8015C8ECu;
constexpr u32 actor_stream_restart = 0x8015C8F8u;
constexpr u32 intro_entry_end = 0x8015C904u;
constexpr u32 intro_layer_0_y = 0x8015C9EAu;
constexpr u32 intro_layer_1 = 0x8015C9F8u;
constexpr u32 intro_frame = 0x8015CCC8u;
constexpr u32 scene_actor_animations = 0x8015CCCCu;
constexpr u32 stage_pending = 0x8015CCD4u;
constexpr u32 intro_time = 0x8015CCE0u;
constexpr u32 credits_start_time = 0x8015CCE8u;
constexpr u32 intro_fade_level = 0x8015CCF0u;
constexpr u32 intro_scene = 0x8015CCF8u;
constexpr u32 scene_display_list_bank = 0x8015CD04u;
constexpr u32 intro_start = 0x8015CD10u;
constexpr u32 video_alpha = 0x8015CD14u;
constexpr u32 built_stage = 0x8015CD30u;
constexpr u32 scene_overlay_list_cursor = 0x8015CD38u;
constexpr u32 intro_animated_scene = 0x8015CD3Cu;
constexpr u32 intro_entry_frames = 0x8015CD44u;
constexpr u32 video_frame_file = 0x8015CD4Cu;
constexpr u32 video_next_file = 0x8015CD50u;
constexpr u32 entrant_belt_flags = 0x8015CD60u;
constexpr u32 entrant_belt_flags_2 = 0x8015CD68u;
constexpr u32 entrant_belt_flags_3 = 0x8015CD6Cu;
constexpr u32 built_stage_cage = 0x8015CD78u;
constexpr u32 intro_fade_rate = 0x8015CD80u;
constexpr u32 scene_actor_frames_left = 0x8015CD90u;
constexpr u32 scene_overlay_display_lists = 0x8015CDA0u;
constexpr u32 widget_pool_3_records = 0x80160B48u;
constexpr u32 widget_pool_4_records = 0x80162A24u;
constexpr u32 ai_remembered_attack_kind = 0x80162A78u;
constexpr u32 scene_word = 0x80162A7Cu;
constexpr u32 match_scene_bits = 0x80162A80u;
constexpr u32 match_winner_slot = 0x80162A84u;
constexpr u32 match_setup_file_buffer = 0x80162A90u;
constexpr u32 widget_pool_3_display_lists = 0x80162DE0u;

// === Arena & Models: match objects, ladder, player HUD slots [0x801667C0 - 0x8016BB84] ===
//     match objects by id, positions and angles, ladder object, record buffer, match start flags, current AI wrestler and target, player HUD slots
constexpr u32 match_objects_by_id_base = 0x801667C0u;
constexpr u32 match_object_x_by_target = 0x80166804u;
constexpr u32 match_object_0_kind = 0x8016AE14u;
constexpr u32 match_object_0_climber_side_0 = 0x8016AE24u;
constexpr u32 match_object_flags_list = 0x8016AE30u;
constexpr u32 match_object_positions = 0x8016AE54u;
constexpr u32 match_object_3 = 0x8016B02Cu;
constexpr u32 match_object_3_kind = 0x8016B030u;
constexpr u32 match_object_3_y = 0x8016B074u;
constexpr u32 match_object_3_angle_50 = 0x8016B07Cu;
constexpr u32 match_object_3_angle_54 = 0x8016B080u;
constexpr u32 match_object_3_angle_58 = 0x8016B084u;
constexpr u32 ladder_match_object = 0x8016B248u;
constexpr u32 ladder_object_kind = 0x8016B24Cu;
constexpr u32 ladder_object_held_by = 0x8016B250u;
constexpr u32 ladder_object_tip_count = 0x8016B264u;
constexpr u32 ladder_object_flags = 0x8016B268u;
constexpr u32 ladder_object_x = 0x8016B28Cu;
constexpr u32 ladder_object_y = 0x8016B290u;
constexpr u32 ladder_object_z = 0x8016B294u;
constexpr u32 ladder_object_angle_50 = 0x8016B298u;
constexpr u32 ladder_object_angle_54 = 0x8016B29Cu;
constexpr u32 ladder_object_angle_58 = 0x8016B2A0u;
constexpr u32 ladder_object_angle_5c = 0x8016B2A4u;
constexpr u32 match_start_venue = 0x8016B340u;
constexpr u32 record_buffer = 0x8016B344u;
constexpr u32 match_previous_area = 0x8016B348u;
constexpr u32 match_big_block = 0x8016B57Cu;
constexpr u32 ai_difficulty_index = 0x8016B590u;
constexpr u32 taking_part_count = 0x8016B594u;
constexpr u32 match_start_flags = 0x8016B598u;
constexpr u32 match_fade_flags = 0x8016B599u;
constexpr u32 match_lock_bits = 0x8016B650u;
constexpr u32 ai_partner = 0x8016B71Cu;
constexpr u32 ai_other_man = 0x8016B720u;
constexpr u32 ai_wrestler_now = 0x8016B8E8u;
constexpr u32 first_wrestler = 0x8016B8ECu;
constexpr u32 backstage_intact_bits = 0x8016B928u;
constexpr u32 ai_partner_now = 0x8016B92Cu;
constexpr u32 match_minutes = 0x8016B930u;
constexpr u32 match_minutes_low_half = 0x8016B932u;
constexpr u32 match_seconds = 0x8016B934u;
constexpr u32 match_seconds_low_half = 0x8016B936u;
constexpr u32 ai_chance_index = 0x8016B93Cu;
constexpr u32 ai_target_x = 0x8016B9C0u;
constexpr u32 ai_target_y = 0x8016B9C4u;
constexpr u32 ai_target_z = 0x8016B9C8u;
constexpr u32 ai_personality_2 = 0x8016B9CEu;
constexpr u32 ai_personality = 0x8016B9E0u;
constexpr u32 ai_mash_level = 0x8016B9E1u;
constexpr u32 player_hud_slots = 0x8016B9F0u;
constexpr u32 player_hud_special_blink = 0x8016B9F1u;
constexpr u32 player_hud_slot_pulse = 0x8016B9F2u;
constexpr u32 player_hud_spirit_flash = 0x8016B9F3u;
constexpr u32 hud_shown_spirit = 0x8016B9F4u;
constexpr u32 hud_slot_special_time = 0x8016B9F6u;
constexpr u32 player_hud_panel_x = 0x8016B9F8u;
constexpr u32 player_hud_panel_y = 0x8016B9FAu;
constexpr u32 player_hud_slot_1 = 0x8016B9FCu;
constexpr u32 player_hud_slot_2 = 0x8016BA08u;
constexpr u32 player_hud_slot_3 = 0x8016BA14u;
constexpr u32 player_hud_panel_bones = 0x8016BB70u;
constexpr u32 player_hud_panel_draw_objects = 0x8016BB84u;

// === Front-End / Menus: widgets, fonts, scroll lists [0x8016CA20 - 0x8016DA2C] ===
//     widget pools and root, picture cache, small font glyphs, menu picture handles, scroll list, edit camera history, edit pad repeat
constexpr u32 widget_pool_0 = 0x8016CA20u;
constexpr u32 widget_double_pool = 0x8016CA24u;
constexpr u32 widget_pool_2 = 0x8016CA28u;
constexpr u32 widget_pool_3 = 0x8016CA2Cu;
constexpr u32 widget_pool_4 = 0x8016CA30u;
constexpr u32 widget_pool_half = 0x8016CA34u;
constexpr u32 widget_base_matrix = 0x8016CA38u;
constexpr u32 widget_root_sprite = 0x8016CA78u;
constexpr u32 menu_widget_root_bone = 0x8016CA80u;
constexpr u32 widget_root_vertices = 0x8016CA8Cu;
constexpr u32 widget_root_display_list = 0x8016CA90u;
constexpr u32 widget_root_mode = 0x8016CA98u;
constexpr u32 widget_root_made = 0x8016CA99u;
constexpr u32 widget_root_vertex_count = 0x8016CA9Bu;
constexpr u32 widget_root_matrix = 0x8016CB1Cu;
constexpr u32 widget_root_x = 0x8016CB64u;
constexpr u32 widget_root_y = 0x8016CB68u;
constexpr u32 widget_root_angle = 0x8016CB6Cu;
constexpr u32 widget_root_scale_x = 0x8016CB70u;
constexpr u32 widget_root_scale_y = 0x8016CB74u;
constexpr u32 widget_close_limit = 0x8016CBB4u;
constexpr u32 menu_widget_pool3_pictures = 0x8016CBB8u;
constexpr u32 widget_picture_cache = 0x8016CBD0u;
constexpr u32 widget_picture_cache_palette_file = 0x8016CBD2u;
constexpr u32 widget_picture_cache_picture = 0x8016CBD8u;
constexpr u32 intro_entry_now = 0x8016CDB8u;
constexpr u32 small_font_glyph_margins = 0x8016D0D0u;
constexpr u32 small_font_glyph_second_margins = 0x8016D0D4u;
constexpr u32 big_font_glyph_margins = 0x8016D450u;
constexpr u32 big_font_glyph_second_margins = 0x8016D454u;
constexpr u32 hud_player_picture_copies = 0x8016D6F0u;
constexpr u32 player_hud_picture_palettes = 0x8016D6F4u;
constexpr u32 small_font_glyph_blocks = 0x8016D7C0u;
constexpr u32 small_font_palette = 0x8016D7DCu;
constexpr u32 big_font_glyph_blocks = 0x8016D7E0u;
constexpr u32 player_hud_panel_parts = 0x8016D7F0u;
constexpr u32 big_font_palette = 0x8016D838u;
constexpr u32 menu_picture_handle_0 = 0x8016D83Cu;
constexpr u32 menu_picture_handle_1 = 0x8016D844u;
constexpr u32 menu_picture_handle_2 = 0x8016D84Cu;
constexpr u32 menu_picture_handle_3 = 0x8016D854u;
constexpr u32 menu_picture_handle_4 = 0x8016D85Cu;
constexpr u32 menu_picture_handle_5 = 0x8016D864u;
constexpr u32 menu_picture_handle_6 = 0x8016D86Cu;
constexpr u32 menu_picture_handle_7 = 0x8016D874u;
constexpr u32 menu_picture_handle_8 = 0x8016D87Cu;
constexpr u32 menu_picture_handle_9 = 0x8016D884u;
constexpr u32 menu_picture_handle_10 = 0x8016D88Cu;
constexpr u32 menu_picture_handle_11 = 0x8016D894u;
constexpr u32 scroll_list_items = 0x8016D8A0u;
constexpr u32 scroll_list_rows = 0x8016D8A4u;
constexpr u32 scroll_list_x = 0x8016D8A8u;
constexpr u32 scroll_list_y = 0x8016D8ACu;
constexpr u32 scroll_list_start_cursor = 0x8016D8B8u;
constexpr u32 scroll_list_bar_x = 0x8016D8BCu;
constexpr u32 scroll_list_bar_y = 0x8016D8C0u;
constexpr u32 scroll_list_bar_width = 0x8016D8C4u;
constexpr u32 scroll_list_bar_track_length = 0x8016D8C8u;
constexpr u32 scroll_list_row_builder_arg = 0x8016D8CCu;
constexpr u32 scroll_list_row_builder = 0x8016D8D0u;
constexpr u32 scroll_list_cursor = 0x8016D8D4u;
constexpr u32 scroll_list_top = 0x8016D8D8u;
constexpr u32 scroll_list_bottom = 0x8016D8DCu;
constexpr u32 scroll_list_ring_offset = 0x8016D8E0u;
constexpr u32 scroll_list_repeat_delay = 0x8016D8E4u;
constexpr u32 scroll_list_overflows = 0x8016D8E8u;
constexpr u32 scroll_list_row_locks = 0x8016D8E9u;
constexpr u32 scroll_list_row_lock_5 = 0x8016D8EEu;
constexpr u32 edit_view_camera = 0x8016D8F0u;
constexpr u32 edit_camera_mode = 0x8016D8F8u;
constexpr u32 edit_camera_blend = 0x8016D8FCu;
constexpr u32 edit_camera_history = 0x8016D900u;
constexpr u32 edit_camera_history_0_eye_y = 0x8016D904u;
constexpr u32 edit_camera_history_0_eye_z = 0x8016D908u;
constexpr u32 edit_camera_history_0_at_x = 0x8016D90Cu;
constexpr u32 edit_camera_history_0_at_y = 0x8016D910u;
constexpr u32 edit_camera_history_0_at_z = 0x8016D914u;
constexpr u32 edit_camera_history_1 = 0x8016D918u;
constexpr u32 edit_camera_history_2 = 0x8016D930u;
constexpr u32 edit_camera_turn = 0x8016D948u;
constexpr u32 edit_camera_distance = 0x8016D94Cu;
constexpr u32 edit_pad_slow_repeat_counts = 0x8016D950u;
constexpr u32 edit_pad_repeat_counts = 0x8016D990u;
constexpr u32 ally_result_superstar = 0x8016D9D0u;
constexpr u32 select_mode = 0x8016D9D4u;
constexpr u32 editor_view_only = 0x8016D9D8u;
constexpr u32 ally_result_costume = 0x8016D9DCu;
constexpr u32 page_streaks_off = 0x8016D9E0u;
constexpr u32 select_saved_preview_looks = 0x8016D9E8u;
constexpr u32 select_saved_preview_looks_end = 0x8016DA18u;
constexpr u32 move_category = 0x8016DA28u;
constexpr u32 page_input_delay = 0x8016DA2Cu;

// === HUD: player HUD assets [0x8016DE70 - 0x8017C810] ===
//     palette choice, special quads, mark / special / danger parts, markers, name plates, number bones, count digits
constexpr u32 player_hud_palette_choice = 0x8016DE70u;
constexpr u32 hud_special_quad_bones = 0x8016DE90u;
constexpr u32 hud_special_quad_object = 0x8016DEA4u;
constexpr u32 player_hud_mark_parts = 0x8016FA10u;
constexpr u32 player_hud_special_parts = 0x80170090u;
constexpr u32 player_hud_danger_parts = 0x80170710u;
constexpr u32 hud_panel_picture_pairs = 0x80170D90u;
constexpr u32 hud_panel_picture_pairs_1 = 0x80170D98u;
constexpr u32 hud_panel_picture_pairs_2 = 0x80170DA0u;
constexpr u32 player_hud_icon_bones = 0x80170E90u;
constexpr u32 player_hud_marker_objects = 0x80170EA4u;
constexpr u32 hud_player_quad3_parts = 0x80172A10u;
constexpr u32 player_hud_spirit_bar_bones = 0x80173090u;
constexpr u32 player_hud_spirit_bar_draw_objects = 0x801730A4u;
constexpr u32 player_hud_spirit_bar_parts = 0x80174C10u;
constexpr u32 rumble_name_plate_pictures = 0x80175290u;
constexpr u32 rumble_name_plate_palettes = 0x80175294u;
constexpr u32 player_hud_name_plate_bones = 0x80175390u;
constexpr u32 player_hud_name_plate_draw_objects = 0x801753A4u;
constexpr u32 player_hud_name_plate_parts = 0x80176F10u;
constexpr u32 player_hud_number_bones = 0x80177590u;
constexpr u32 hud_number_draw_objects = 0x801775A4u;
constexpr u32 player_hud_number_bone_1 = 0x8017766Cu;
constexpr u32 player_hud_number_bone_1_draw_object = 0x80177680u;
constexpr u32 player_hud_number_bone_2 = 0x80177748u;
constexpr u32 rw_rumble_count_digits = 0x8017C810u;

// === Per-Slot Tables: placement, input and AI lists [0x8017C870 - 0x8017E6F0] ===
//     slot places, move tallies, falls, grapple steer, mash counts, AI move lists, slot input and control history
constexpr u32 slot_place_x = 0x8017C870u;
constexpr u32 slot_place_y = 0x8017C874u;
constexpr u32 slot_place_z = 0x8017C878u;
constexpr u32 slot_place_angle = 0x8017C87Cu;
constexpr u32 slot_1_place_x = 0x8017C884u;
constexpr u32 slot_1_place_y = 0x8017C888u;
constexpr u32 slot_1_place_z = 0x8017C88Cu;
constexpr u32 move_tallies = 0x8017CAF0u;
constexpr u32 pin_hold_damage_timer = 0x8017D270u;
constexpr u32 slot_falls = 0x8017D2F0u;
constexpr u32 e3_timers = 0x8017D370u;
constexpr u32 grapple_steer_records = 0x8017D3F0u;
constexpr u32 grapple_steer_offset_y = 0x8017D3F4u;
constexpr u32 grapple_steer_offset_z = 0x8017D3F8u;
constexpr u32 grapple_steer_angle = 0x8017D400u;
constexpr u32 slot_last_anim_file = 0x8017D6F0u;
constexpr u32 slot_look_angles = 0x8017D730u;
constexpr u32 slot_animation_start_kind = 0x8017D8B0u;
constexpr u32 mash_presses = 0x8017D930u;
constexpr u32 mash_counts = 0x8017D9B0u;
constexpr u32 mash_steps_since = 0x8017DA30u;
constexpr u32 reversal_counts = 0x8017DAB0u;
constexpr u32 reversal_button_bits = 0x8017DAF0u;
constexpr u32 held_damage_step_count = 0x8017DB30u;
constexpr u32 ai_move_list_counts = 0x8017DBB0u;
constexpr u32 ai_move_list_b_count = 0x8017DBB2u;
constexpr u32 ai_move_list_c_count = 0x8017DBB4u;
constexpr u32 ai_move_list_d_count = 0x8017DBB6u;
constexpr u32 ai_move_list_e_count = 0x8017DBB8u;
constexpr u32 ai_move_list_f_count = 0x8017DBBAu;
constexpr u32 control_history_held_1 = 0x8017DD32u;
constexpr u32 control_history_pressed_1 = 0x8017DD46u;
constexpr u32 control_history_held = 0x8017DD58u;
constexpr u32 control_history_pressed = 0x8017DD5Au;
constexpr u32 slot_input_stick_x = 0x8017DD5Cu;
constexpr u32 slot_input_stick_y = 0x8017DD5Eu;
constexpr u32 control_history_taunt = 0x8017DD60u;
constexpr u32 control_history_held_recent = 0x8017DD62u;
constexpr u32 control_history_pressed_recent = 0x8017DD64u;
constexpr u32 control_history_held_previous = 0x8017DD66u;
constexpr u32 area_change_slot_order = 0x8017E430u;
constexpr u32 match_slot_model_costumes = 0x8017E4B0u;
constexpr u32 ai_move_list_c = 0x8017E4F0u;
constexpr u32 ai_move_list_f = 0x8017E6F0u;

// === AI & Wrestler Records [0x8017E902 - 0x80188330] ===
//     AI record fields and the wrestler record array (state, flags, timers, position, animation), state histories, AI move lists
constexpr u32 ai_record_0_stick_x = 0x8017E902u;
constexpr u32 wrestler_0_partner_slot = 0x8017FEF4u;
constexpr u32 wrestler_target_slot = 0x8017FEF8u;
constexpr u32 wrestler_0_team_mate_slot = 0x8017FEFCu;
constexpr u32 wrestler_states = 0x8017FF04u;
constexpr u32 wrestler_0_team_partner_slot = 0x8017FF20u;
constexpr u32 wrestler_0_team_man_slot = 0x8017FF24u;
constexpr u32 wrestler_0_move_tally_index = 0x8017FF28u;
constexpr u32 wrestler_flags_80 = 0x8017FF70u;
constexpr u32 wrestler_0_area_bits = 0x8017FF72u;
constexpr u32 wrestlers_0_state_counter = 0x8017FF74u;
constexpr u32 wrestler_0_run_flags = 0x8017FF76u;
constexpr u32 wrestler_0_flags_88 = 0x8017FF78u;
constexpr u32 wrestler_0_flags_8a = 0x8017FF7Au;
constexpr u32 wrestler_0_flags_8c = 0x8017FF7Cu;
constexpr u32 wrestler_0_flags_8e = 0x8017FF7Eu;
constexpr u32 wrestler_match_flags = 0x8017FF84u;
constexpr u32 wrestler_break_flags = 0x8017FF8Cu;
constexpr u32 wrestler_0_superstar = 0x8017FF90u;
constexpr u32 wrestler_0_anim_frames_left = 0x8017FF92u;
constexpr u32 wrestler_0_down_timer = 0x8017FFA4u;
constexpr u32 wrestler_corner = 0x8017FFBCu;
constexpr u32 wrestler_control_flags = 0x8017FFD9u;
constexpr u32 wrestler_0_dive_flags = 0x8017FFDAu;
constexpr u32 rw_wrestler_0_posture = 0x8017FFDCu;
constexpr u32 wrestlers_0_run_in_bits = 0x8017FFE1u;
constexpr u32 wrestler_0_tag_flags = 0x8017FFE2u;
constexpr u32 wrestler_0_state_bits_f6 = 0x8017FFE6u;
constexpr u32 wrestler_0_rumble_index = 0x8017FFE8u;
constexpr u32 wrestler_0_team_entrant_end = 0x8017FFE9u;
constexpr u32 wrestler_0_x = 0x8017FFECu;
constexpr u32 wrestler_0_y = 0x8017FFF0u;
constexpr u32 rw_wrestler_0_facing = 0x8017FFFCu;
constexpr u32 wrestler_0_body_points = 0x80180004u;
constexpr u32 wrestler_0_body_x = 0x80180010u;
constexpr u32 wrestler_0_body_y = 0x80180014u;
constexpr u32 wrestler_0_body_z = 0x80180018u;
constexpr u32 wrestler_0_body_part_health = 0x801801B4u;
constexpr u32 wrestler_0_anim_restart = 0x801801DDu;
constexpr u32 wrestler_0_anim_event_frame = 0x801801E2u;
constexpr u32 wrestler_0_flag_window_start = 0x801801E6u;
constexpr u32 wrestler_0_flag_window_end = 0x801801E7u;
constexpr u32 wrestler_0_anim_mark_frame = 0x801801ECu;
constexpr u32 wrestler_0_move_tally = 0x80180234u;
constexpr u32 ai_move_list_e = 0x801869F0u;
constexpr u32 match_memory_slot_superstars = 0x80187CF0u;
constexpr u32 ai_slot_move_kind = 0x80187D30u;
constexpr u32 wrestler_state_histories = 0x80187DB0u;
constexpr u32 ai_move_list_d = 0x801881B0u;
constexpr u32 ai_move_list_a = 0x80188330u;

// === Per-Slot Tables: match helpers [0x80188930 - 0x80194330] ===
//     AI move preferences, body part radii, pin count clocks, controllers in match, run headings, turnaround and ground grapple offsets
constexpr u32 ai_slot_prefers_move_kind = 0x80188930u;
constexpr u32 wrestler_body_part_radii = 0x80188950u;
constexpr u32 body_part_radii_part_1 = 0x80188954u;
constexpr u32 body_part_radii_part_3 = 0x8018895Cu;
constexpr u32 body_part_radii_0_height = 0x801889A0u;
constexpr u32 pin_count_clocks = 0x80189750u;
constexpr u32 pin_count_clock_seconds = 0x80189754u;
constexpr u32 pin_count_clock_sub_steps = 0x80189758u;
constexpr u32 match_slot_entrants = 0x801898D0u;
constexpr u32 ai_move_list_b = 0x80189910u;
constexpr u32 slot_controllers_in_match = 0x80189D10u;
constexpr u32 slot_controller_in_match_byte = 0x80189D13u;
constexpr u32 ai_plan_history = 0x80189D90u;
constexpr u32 ai_plan_history_1 = 0x80189D92u;
constexpr u32 slot_clocks = 0x8018A010u;
constexpr u32 slot_run_headings = 0x8018A070u;
constexpr u32 taunt_turn_angles = 0x8018A170u;
constexpr u32 hold_grapple_distances = 0x8018A1F0u;
constexpr u32 grapple_rope_walk_heading = 0x8018A270u;
constexpr u32 grapple_reversal_target_slot = 0x8018A2B0u;
constexpr u32 turnaround_partner_offset = 0x8018A330u;
constexpr u32 turnaround_pair_distance = 0x8018A338u;
constexpr u32 turnaround_turn_angle = 0x8018A340u;
constexpr u32 ground_grapple_offset_records = 0x8018A630u;
constexpr u32 ground_grapple_offset_y = 0x8018A634u;
constexpr u32 ground_grapple_offset_z = 0x8018A638u;
constexpr u32 ground_grapple_turn_angle = 0x8018A640u;
constexpr u32 rw_hit_stat_matrices = 0x80192B30u;
constexpr u32 rw_wide_winner_bits = 0x80194330u;

// === Arena & Models: heap, animation stream, model slots [0x80196000 - 0x804ECF0C] ===
//     heap base, animation stream, model slot matrices / parts / ids, hand mesh buffers, picture blocks, belt pools, shadows, model bones
constexpr u32 heap_base = 0x80196000u;
constexpr u32 heap_first_block_units = 0x80196004u;
constexpr u32 heap_first_block_tag = 0x8019600Cu;
constexpr u32 anim_stream_buffer_index = 0x804B0002u;
constexpr u32 anim_stream_read_pending = 0x804B0003u;
constexpr u32 animation_stream_file = 0x804B0004u;
constexpr u32 anim_stream_value_6 = 0x804B0006u;
constexpr u32 anim_stream_buffer_a = 0x804B0008u;
constexpr u32 anim_stream_buffer_b = 0x804B000Cu;
constexpr u32 anim_stream_read_pos = 0x804B0010u;
constexpr u32 anim_stream_bytes_left = 0x804B0014u;
constexpr u32 model_slot_scale_matrix = 0x804B0018u;
constexpr u32 anim_stream_queues = 0x804B0058u;
constexpr u32 anim_stream_queue_messages = 0x804B00B8u;
constexpr u32 slot_rope_hold_ropes = 0x804B1800u;
constexpr u32 slot_rope_hold_sides = 0x804B1900u;
constexpr u32 model_slot_body_class = 0x804B1A00u;
constexpr u32 model_slot_size = 0x804B1A20u;
constexpr u32 model_slot_body_type = 0x804B1A60u;
constexpr u32 model_slot_requested_costumes = 0x804B1AA0u;
constexpr u32 model_slot_mesh_pools = 0x804B1AE0u;
constexpr u32 model_slot_extra_parts = 0x804B1CE0u;
constexpr u32 model_slot_extra_bones = 0x804B9EE0u;
constexpr u32 model_slot_loaded = 0x804DC4E0u;
constexpr u32 model_slot_superstars = 0x804DC500u;
constexpr u32 model_slot_costumes = 0x804DC540u;
constexpr u32 model_slot_ids = 0x804DC560u;
constexpr u32 model_slot_load_states = 0x804DC5A0u;
constexpr u32 model_slot_hand_pose = 0x804DC5C0u;
constexpr u32 model_slot_hand_part_marks = 0x804DC5E0u;
constexpr u32 hand_mesh_triple_pools = 0x804DC660u;
constexpr u32 hand_mesh_buffers = 0x804DD860u;
constexpr u32 hand_picture_copy_lengths = 0x804DD864u;
constexpr u32 hand_picture_copy_targets = 0x804DD86Cu;
constexpr u32 hand_kept_pictures = 0x804DD870u;
constexpr u32 model_slot_fade_level = 0x804DEA60u;
constexpr u32 model_slot_fade_rate = 0x804DEAE0u;
constexpr u32 model_slot_fade_frames_a = 0x804DEB60u;
constexpr u32 model_slot_fade_frames_b = 0x804DEBA0u;
constexpr u32 model_slot_morph_scaled = 0x804DEBE0u;
constexpr u32 model_slot_picture_blocks = 0x804DEC00u;
constexpr u32 model_slot_picture_blocks_second = 0x804DEC04u;
constexpr u32 model_slot_part_states = 0x804DED00u;
constexpr u32 slot_belt_wearer = 0x804DF240u;
constexpr u32 slot_belt_wearer_bone = 0x804DF241u;
constexpr u32 belt_models = 0x804DF280u;
constexpr u32 belt_slot_triple_pools = 0x804E0E00u;
constexpr u32 belt_slot_pose_meshes = 0x804E1280u;
constexpr u32 belt_slot_picture_entries = 0x804E1480u;
constexpr u32 belt_slot_mesh_pools = 0x804E1700u;
constexpr u32 model_shadow_objects = 0x804E1900u;
constexpr u32 model_shadow_frame_counters = 0x804E3480u;
constexpr u32 model_shadow_states = 0x804E3481u;
constexpr u32 slot_moveset_move_ids = 0x804E34C0u;
constexpr u32 slot_move_table_entry_105 = 0x804E3592u;
constexpr u32 slot_move_table_entry_232 = 0x804E3690u;
constexpr u32 slot_move_table_entry_236 = 0x804E3698u;
constexpr u32 model_slot_bones = 0x804EBDC0u;
constexpr u32 model_slot_bone_draw_objects = 0x804EBDD4u;
constexpr u32 model_slot_bone_hidden = 0x804EBDD8u;
constexpr u32 model_slot_bone_matrices = 0x804EBE1Cu;
constexpr u32 model_slot_extra_part_bones = 0x804EBE9Cu;
constexpr u32 model_slot_draw_flags = 0x804EBEB4u;
constexpr u32 model_slot_bone_3 = 0x804EC054u;
constexpr u32 model_slot_hand_bone = 0x804ECC5Cu;
constexpr u32 model_slot_hand_bone_hidden = 0x804ECC74u;
constexpr u32 model_slot_head_bone_scale = 0x804ECF0Cu;

// === Per-Slot Tables: high memory [0x8051BFC0 - 0x805507C0] ===
//     slot extras, team sizes, controller state, match-end targets, move variant tables, slot bone extents, tallies, match slot ids and costumes, slot move tables
constexpr u32 slot_extras = 0x8051BFC0u;
constexpr u32 slot_extras_part_health_a = 0x8051BFC1u;
constexpr u32 slot_extras_part_health_b = 0x8051BFC2u;
constexpr u32 slot_extras_part_health_c = 0x8051BFC3u;
constexpr u32 slot_extras_part_health_d = 0x8051BFC4u;
constexpr u32 slot_extras_part_health_e = 0x8051BFC5u;
constexpr u32 slot_extras_byte_6 = 0x8051BFC6u;
constexpr u32 slot_extras_hurt_part = 0x8051BFC7u;
constexpr u32 slot_extras_1 = 0x8051BFC8u;
constexpr u32 slot_extras_2 = 0x8051BFD0u;
constexpr u32 slot_extras_3 = 0x8051BFD8u;
constexpr u32 slot_difficulty = 0x8051C0C0u;
constexpr u32 slot_human_flags = 0x8051C100u;
constexpr u32 team_sizes = 0x8051C120u;
constexpr u32 team_sizes_1 = 0x8051C121u;
constexpr u32 team_sizes_2 = 0x8051C122u;
constexpr u32 team_sizes_3 = 0x8051C123u;
constexpr u32 controller_records = 0x8051C140u;
constexpr u32 controller_held = 0x8051C144u;
constexpr u32 controller_pressed = 0x8051C146u;
constexpr u32 controller_stick_x = 0x8051C14Au;
constexpr u32 controller_stick_y = 0x8051C14Bu;
constexpr u32 controller_1_held = 0x8051C150u;
constexpr u32 controller_3_pressed = 0x8051C16Au;
constexpr u32 match_end_target_slots = 0x8051C2C0u;
constexpr u32 slot_elimination_seconds = 0x8051C2E0u;
constexpr u32 unpacked_movesets = 0x8051C360u;
constexpr u32 unpacked_moveset_superstar = 0x8051C38Eu;
constexpr u32 unpacked_moveset_costume = 0x8051C393u;
constexpr u32 slot_move_variant_table = 0x8051CB60u;
constexpr u32 slot_model_flag = 0x80525460u;
constexpr u32 slot_bone_bounds = 0x805254A0u;
constexpr u32 slot_bone_max_x = 0x805254D0u;
constexpr u32 slot_bone_max_y = 0x805254D4u;
constexpr u32 slot_bone_max_z = 0x805254D8u;
constexpr u32 slot_bone_min_x = 0x805254DCu;
constexpr u32 slot_bone_min_z = 0x805254E4u;
constexpr u32 slot_bone_centre_x = 0x805254E8u;
constexpr u32 slot_bone_centre_y = 0x805254ECu;
constexpr u32 slot_bone_centre_z = 0x805254F0u;
constexpr u32 model_bone_world_x = 0x805254F4u;
constexpr u32 model_bone_world_y = 0x805254F8u;
constexpr u32 model_bone_world_z = 0x805254FCu;
constexpr u32 slot_bone_top_point = 0x80525500u;
constexpr u32 slot_bone_top_point_y = 0x80525504u;
constexpr u32 slot_bone_top_point_z = 0x80525508u;
constexpr u32 slot_bone_second_place_x = 0x8052550Cu;
constexpr u32 slot_bone_second_place_z = 0x80525514u;
constexpr u32 wrestler_model_heading = 0x80525518u;
constexpr u32 slot_model_place_block = 0x8052551Cu;
constexpr u32 wrestler_place_x = 0x80525570u;
constexpr u32 wrestler_place_y = 0x80525574u;
constexpr u32 wrestler_place_z = 0x80525578u;
constexpr u32 slot_bone_3_second_place_x = 0x80525680u;
constexpr u32 slot_bone_3_second_place_z = 0x80525688u;
constexpr u32 slot_hand_bone_angle_x = 0x80525CDCu;
constexpr u32 slot_hand_bone_angle_y = 0x80525CE0u;
constexpr u32 slot_hand_bone_angle_z = 0x80525CE4u;
constexpr u32 model_bone_22_world_x = 0x80525F9Cu;
constexpr u32 model_bone_22_world_y = 0x80525FA0u;
constexpr u32 model_bone_22_world_z = 0x80525FA4u;
constexpr u32 slot_result_records = 0x8053B920u;
constexpr u32 match_slot_record_cpu_ran = 0x8053B921u;
constexpr u32 slot_tally_cpu_count = 0x8053B922u;
constexpr u32 slot_tally_cpu_losses = 0x8053B923u;
constexpr u32 slot_tally_player_beat_slots = 0x8053B924u;
constexpr u32 slot_tally_player_beat_slot_1 = 0x8053B925u;
constexpr u32 slot_tally_player_beat_slot_2 = 0x8053B926u;
constexpr u32 slot_tally_player_beat_slot_3 = 0x8053B927u;
constexpr u32 slot_tally_cpu_beat_slots = 0x8053B928u;
constexpr u32 slot_tally_cpu_beat_slot_1 = 0x8053B929u;
constexpr u32 slot_tally_cpu_beat_slot_2 = 0x8053B92Au;
constexpr u32 slot_tally_cpu_beat_slot_3 = 0x8053B92Bu;
constexpr u32 match_bonus_count_1 = 0x8053B92Cu;
constexpr u32 match_bonus_count_2 = 0x8053B92Du;
constexpr u32 match_bonus_count_3 = 0x8053B92Eu;
constexpr u32 match_bonus_count_4 = 0x8053B92Fu;
constexpr u32 match_cpu_bonus_count_1 = 0x8053B930u;
constexpr u32 match_cpu_bonus_count_2 = 0x8053B931u;
constexpr u32 match_cpu_bonus_count_3 = 0x8053B932u;
constexpr u32 match_cpu_bonus_count_4 = 0x8053B933u;
constexpr u32 match_bonus_count_4_extra = 0x8053B934u;
constexpr u32 match_cpu_bonus_count_4_extra = 0x8053B935u;
constexpr u32 match_rating = 0x8053B936u;
constexpr u32 slot_tally_player_losses = 0x8053B937u;
constexpr u32 slot_result_entrant = 0x8053B938u;
constexpr u32 match_slot_superstars = 0x8053BCA0u;
constexpr u32 match_slot_superstar_ids = 0x8053BCA2u;
constexpr u32 match_slot_superstar_1 = 0x8053BCA4u;
constexpr u32 match_slot_superstar_id_1 = 0x8053BCA6u;
constexpr u32 match_slot_superstar_2 = 0x8053BCA8u;
constexpr u32 match_slot_superstar_3 = 0x8053BCACu;
constexpr u32 match_slot_superstar_4 = 0x8053BCB0u;
constexpr u32 model_slot_parts = 0x8053BD20u;
constexpr u32 model_slot_part_pictures = 0x8053BD40u;
constexpr u32 model_part_picture_data = 0x8053BD44u;
constexpr u32 model_slot_part_3 = 0x8053BDBCu;
constexpr u32 model_slot_head_part = 0x8053C130u;
constexpr u32 model_slot_head_part_picture = 0x8053C150u;
constexpr u32 slot_move_records = 0x80547320u;
constexpr u32 match_slot_controllers = 0x8054B7A0u;
constexpr u32 match_slot_controller_1 = 0x8054B7A4u;
constexpr u32 match_slot_controller_2 = 0x8054B7A8u;
constexpr u32 match_slot_controller_3 = 0x8054B7ACu;
constexpr u32 match_slot_controller_4 = 0x8054B7B0u;
constexpr u32 model_slot_spirit = 0x8054B820u;
constexpr u32 match_slot_costumes = 0x8054B840u;
constexpr u32 match_slot_costume_bytes = 0x8054B843u;
constexpr u32 match_slot_costume_1 = 0x8054B844u;
constexpr u32 match_slot_costume_byte_1 = 0x8054B847u;
constexpr u32 match_slot_costume_2 = 0x8054B848u;
constexpr u32 match_slot_costume_3 = 0x8054B84Cu;
constexpr u32 match_slot_costume_4 = 0x8054B850u;
constexpr u32 model_slot_records = 0x8054B8C0u;
constexpr u32 model_slot_head_morph_file_b = 0x8054B960u;
constexpr u32 model_slot_head_morph_next = 0x8054B962u;
constexpr u32 model_slot_head_morph_entry = 0x8054B964u;
constexpr u32 model_slot_flags = 0x8054BB14u;
constexpr u32 model_slot_blood_level = 0x805506C0u;
constexpr u32 match_area_build_costumes = 0x805506E0u;
constexpr u32 story_man_run_in_conditions = 0x80550718u;
constexpr u32 run_in_conditions = 0x80550720u;
constexpr u32 run_in_condition_side_1 = 0x80550724u;
constexpr u32 title_on_the_line = 0x8055072Cu;
constexpr u32 slot_move_tables = 0x805507C0u;

// === Display Lists & Video [0x805EA9A0 - 0x80638400] ===
//     frame draw list, draw list entries, draw build queue, frame buffer
constexpr u32 frame_draw_list = 0x805EA9A0u;
constexpr u32 draw_list_entries_1 = 0x805EA9A4u;
constexpr u32 draw_build_queue = 0x805EF4A0u;
constexpr u32 frame_buffer_a = 0x80638400u;

// === Six-Man Engine: work area [0x807846C0 - 0x80784D2C] ===
//     rw_ clock and count placement, slot end events, replay scales and camera words, player HUD placement by player, results columns
constexpr u32 rw_clock_y = 0x807846C0u;
constexpr u32 rw_rumble_count_y = 0x807846C4u;
constexpr u32 rw_slot_end_event_bits = 0x80784748u;
constexpr u32 replay_angle_scale = 0x807847C8u;
constexpr u32 replay_position_scale = 0x807847D0u;
constexpr u32 player_hud_icon_x = 0x807847D8u;
constexpr u32 player_hud_count_places_2p = 0x807847E4u;
constexpr u32 player_hud_panel_start_x = 0x807847F0u;
constexpr u32 player_hud_panel_start_y = 0x807847FCu;
constexpr u32 player_hud_name_plate_x = 0x80784808u;
constexpr u32 player_hud_name_plate_y = 0x80784814u;
constexpr u32 hud_panel_place_x = 0x80784820u;
constexpr u32 hud_spirit_bar_x_offset = 0x8078482Cu;
constexpr u32 hud_spirit_bar_anchor_x = 0x80784838u;
constexpr u32 hud_panel_place_y = 0x80784850u;
constexpr u32 player_hud_count_y_by_player = 0x8078485Cu;
constexpr u32 multi_man_start_spot_x = 0x80784A28u;
constexpr u32 multi_man_start_spot_z = 0x80784A2Au;
constexpr u32 rumble_walk_in_shot_bits = 0x80784AA8u;
constexpr u32 rw_slot_replay_bits = 0x80784B28u;
constexpr u32 rw_replay_camera_words = 0x80784BA8u;
constexpr u32 rw_replay_slot_snap_bits = 0x80784BE8u;
constexpr u32 rw_slot_sequence_lock_bits = 0x80784C68u;
constexpr u32 six_rumble_ring = 0x80784CB0u;
constexpr u32 rw_results_column_slots = 0x80784CC0u;
constexpr u32 rw_rp_worthy = 0x80784CD0u;
constexpr u32 rw_seq_lock = 0x80784CD4u;
constexpr u32 rw_last_match_count = 0x80784CD8u;
constexpr u32 six_match_count = 0x80784CE4u;
constexpr u32 six_current_count = 0x80784CECu;
constexpr u32 rw_cam_view = 0x80784D00u;
constexpr u32 rw_cam_play = 0x80784D04u;
constexpr u32 rw_results_columns_remapped = 0x80784D10u;
constexpr u32 rw_results_columns = 0x80784D14u;
constexpr u32 rw_column_cpu_ran_too = 0x80784D15u;
constexpr u32 rw_results_column_entrant = 0x80784D2Cu;

// === Floating-Point Constants ===
//     f32_ / f64_ literals embedded in the game data, named by value and sorted by address
constexpr u32 f32_pi_over_180 = 0x80053770u;
constexpr u32 f32_pi_over_180_2 = 0x80053790u;
constexpr u32 f64_255 = 0x80055810u;
constexpr u32 f64_1000 = 0x80055818u;
constexpr u32 f64_1024 = 0x80055820u;
constexpr u32 f64_1 = 0x80055830u;
constexpr u32 f64_minus_1 = 0x80055838u;
constexpr u32 f64_pi_over_2 = 0x80055840u;
constexpr u32 f64_minus_1p5707963267948966 = 0x80055848u;
constexpr u32 f64_pi_over_2_2 = 0x80055850u;
constexpr u32 f64_pi_over_2_3 = 0x80055858u;
constexpr u32 f64_0p7 = 0x80055B30u;
constexpr u32 f64_2_pow_31 = 0x80055B38u;
constexpr u32 f64_0p4 = 0x80055B40u;
constexpr u32 f64_0p3333333333333333 = 0x80055B48u;
constexpr u32 f64_0p7_2 = 0x80055B50u;
constexpr u32 f64_0p4_2 = 0x80055B58u;
constexpr u32 f64_0p3333333333333333_2 = 0x80055B60u;
constexpr u32 f64_minus_1280 = 0x80055B68u;
constexpr u32 f64_minus_1_2 = 0x80055B70u;
constexpr u32 f64_120 = 0x80055B78u;
constexpr u32 f64_1_2 = 0x80055B90u;
constexpr u32 f64_180 = 0x80055BA0u;
constexpr u32 f64_360 = 0x80055BA8u;
constexpr u32 f64_minus_180 = 0x80055BB0u;
constexpr u32 f64_360_2 = 0x80055BB8u;
constexpr u32 f64_2_pow_32 = 0x80055BC0u;
constexpr u32 f64_1_3 = 0x80055BC8u;
constexpr u32 f64_0p3515625 = 0x80055BF8u;
constexpr u32 f64_0p5 = 0x80055C00u;
constexpr u32 f64_280 = 0x80055C08u;
constexpr u32 f64_45 = 0x80055C10u;
constexpr u32 f64_0p011111111111111112 = 0x80055C18u;
constexpr u32 f64_0p3333333333333333_3 = 0x80055C20u;
constexpr u32 f64_0p3333333333333333_4 = 0x80055C28u;
constexpr u32 f64_0p0004705882352941176 = 0x80055C30u;
constexpr u32 f64_0p97 = 0x80055C38u;
constexpr u32 f64_280_2 = 0x80055C40u;
constexpr u32 f64_280_3 = 0x80055C48u;
constexpr u32 f64_90 = 0x80055C70u;
constexpr u32 f64_90_2 = 0x80055C78u;
constexpr u32 f64_180_over_pi = 0x80055C80u;
constexpr u32 f64_0p015625 = 0x80055C88u;
constexpr u32 f64_500 = 0x80055C90u;
constexpr u32 f64_0p0004 = 0x80055C98u;
constexpr u32 f64_1_4 = 0x80055CA0u;
constexpr u32 f64_32 = 0x80055CA8u;
constexpr u32 f64_0p5_2 = 0x80055D10u;
constexpr u32 f64_0p3333333333333333_5 = 0x80055D18u;
constexpr u32 f64_0p1 = 0x80055D30u;
constexpr u32 f64_0p3 = 0x80055D38u;
constexpr u32 f64_0p16666666666666666 = 0x80055D40u;
constexpr u32 f64_400 = 0x80055D48u;
constexpr u32 f64_1_5 = 0x80055D50u;
constexpr u32 f64_0p2 = 0x80055D58u;
constexpr u32 f64_5 = 0x80055D60u;
constexpr u32 f64_128 = 0x80055D68u;
constexpr u32 f64_2_pow_31_2 = 0x80055D70u;
constexpr u32 f64_0p5_3 = 0x80055DC0u;
constexpr u32 f64_1_6 = 0x80055DC8u;
constexpr u32 f64_1_7 = 0x80055DD8u;
constexpr u32 f64_0p6 = 0x80055DE0u;
constexpr u32 f64_90_3 = 0x80055E18u;
constexpr u32 f64_0p6_2 = 0x80055E20u;
constexpr u32 f64_0p1_2 = 0x80055E28u;
constexpr u32 f64_0p16666666666666666_2 = 0x80055E30u;
constexpr u32 f64_0p7_3 = 0x80055E38u;
constexpr u32 f64_0p07692307692307693 = 0x80055E40u;
constexpr u32 f64_11p377777777777778 = 0x80055E50u;
constexpr u32 f64_0p087890625 = 0x80055E58u;
constexpr u32 f64_90_4 = 0x80055E60u;
constexpr u32 f64_90_5 = 0x80055E68u;
constexpr u32 f64_1_8 = 0x80055E70u;
constexpr u32 f64_1_9 = 0x80055E78u;
constexpr u32 f64_0p08333333333333333 = 0x80055E80u;
constexpr u32 f64_2 = 0x80055E88u;
constexpr u32 f64_64 = 0x80055E90u;
constexpr u32 f64_0p693147180559945 = 0x80055E98u;
constexpr u32 f64_0p240226506959101 = 0x80055EA0u;
constexpr u32 f64_0p0555041086648216 = 0x80055EA8u;
constexpr u32 f64_0p00961812910762848 = 0x80055EB0u;
constexpr u32 f64_1_10 = 0x80055EB8u;
constexpr u32 f64_0p00133335581464284 = 0x80055EC0u;
constexpr u32 f64_0p000154035303933816 = 0x80055EC8u;
constexpr u32 f64_0p693147180559945_2 = 0x80055ED0u;
constexpr u32 f64_0p240226506959101_2 = 0x80055ED8u;
constexpr u32 f64_0p0555041086648216_2 = 0x80055EE0u;
constexpr u32 f64_0p00961812910762848_2 = 0x80055EE8u;
constexpr u32 f64_1_11 = 0x80055EF0u;
constexpr u32 f64_0p00133335581464284_2 = 0x80055EF8u;
constexpr u32 f64_0p000154035303933816_2 = 0x80055F00u;
constexpr u32 f64_100 = 0x80055F08u;
constexpr u32 f64_1_12 = 0x80055F10u;
constexpr u32 f64_50 = 0x80055F18u;
constexpr u32 f64_6p2831852 = 0x80055F20u;
constexpr u32 f64_6p2831852_2 = 0x80055F28u;
constexpr u32 f64_50_2 = 0x80055F30u;
constexpr u32 f64_100_2 = 0x80055F38u;
constexpr u32 f64_0p015625_2 = 0x80055F40u;
constexpr u32 f64_173123p404906676 = 0x80055F50u;
constexpr u32 f64_2_pow_32_2 = 0x80055F58u;
constexpr u32 f64_173123p404906676_2 = 0x80055F78u;
constexpr u32 f64_2_pow_32_3 = 0x80055F80u;
constexpr u32 f64_1_13 = 0x80055FD8u;
constexpr u32 f64_8 = 0x80055FE0u;
constexpr u32 f64_65535 = 0x80055FE8u;
constexpr u32 f64_2_pow_31_3 = 0x80055FF0u;
constexpr u32 f64_1p99996 = 0x80056000u;
constexpr u32 f64_173123p404906676_3 = 0x80056030u;
constexpr u32 f64_2_pow_32_4 = 0x80056038u;
constexpr u32 f64_1_14 = 0x80056040u;
constexpr u32 f64_1000000 = 0x80056050u;
constexpr u32 f64_0p5_4 = 0x80056058u;
constexpr u32 f64_1000000_2 = 0x80056060u;
constexpr u32 f64_0p5_5 = 0x80056068u;
constexpr u32 f64_16384 = 0x80056120u;
constexpr u32 f64_16384_2 = 0x80056140u;
constexpr u32 f64_173123p404906676_4 = 0x80056148u;
constexpr u32 f64_2_pow_32_5 = 0x80056150u;
constexpr u32 f64_1_15 = 0x800561A8u;
constexpr u32 f64_0p5_6 = 0x800561B0u;
constexpr u32 f64_0p5_7 = 0x800561B8u;
constexpr u32 f64_1073741824 = 0x80056208u;
constexpr u32 f64_1_16 = 0x80056210u;
constexpr u32 f64_0p5_8 = 0x80056218u;
constexpr u32 f64_0p5_9 = 0x80056220u;
constexpr u32 f64_16 = 0x80056228u;
constexpr u32 f64_0p6931471805599453 = 0x80056230u;
constexpr u32 f64_1073741824_2 = 0x80056238u;
constexpr u32 f64_1_17 = 0x80056240u;
constexpr u32 f64_65535_2 = 0x80056248u;
constexpr u32 f64_1p99996_2 = 0x80056250u;
constexpr u32 f64_173123p404906676_5 = 0x800562A0u;
constexpr u32 f64_2_pow_32_6 = 0x800562A8u;
constexpr u32 f64_1_18 = 0x800562B0u;
constexpr u32 f64_2_2 = 0x800562B8u;
constexpr u32 f64_4 = 0x800562C0u;
constexpr u32 f64_1_19 = 0x800562C8u;
constexpr u32 f64_1000000_3 = 0x800562D0u;
constexpr u32 f64_0p5_10 = 0x800562D8u;
constexpr u32 f64_1000000_4 = 0x800562E0u;
constexpr u32 f64_0p5_11 = 0x800562E8u;
constexpr u32 f64_minus_0p16666659550427756 = 0x800562F8u;
constexpr u32 f64_0p008333066246082155 = 0x80056300u;
constexpr u32 f64_minus_0p0001980960290193795 = 0x80056308u;
constexpr u32 f64_2p605780637968037_e_minus_06 = 0x80056310u;
constexpr u32 f64_0p3183098861837907 = 0x80056318u;
constexpr u32 f64_3p1415926218032837 = 0x80056320u;
constexpr u32 f64_3p178650954705639_e_minus_08 = 0x80056328u;
constexpr u32 f32_0 = 0x80056330u;
constexpr u32 f64_0p5_12 = 0x80056338u;
constexpr u32 f64_0p5_13 = 0x80056340u;
constexpr u32 f64_0p017453292222222222 = 0x80056370u;
constexpr u32 f64_2_3 = 0x80056378u;
constexpr u32 f64_131072 = 0x80056380u;
constexpr u32 f64_2_pow_31_4 = 0x80056388u;
constexpr u32 f64_0p017453292222222222_2 = 0x80056390u;
constexpr u32 f64_2_4 = 0x80056398u;
constexpr u32 f64_131072_2 = 0x800563A0u;
constexpr u32 f64_2_pow_31_5 = 0x800563A8u;
constexpr u32 f64_minus_0p16666659550427756_2 = 0x800563B8u;
constexpr u32 f64_0p008333066246082155_2 = 0x800563C0u;
constexpr u32 f64_minus_0p0001980960290193795_2 = 0x800563C8u;
constexpr u32 f64_2p605780637968037_e_minus_06_2 = 0x800563D0u;
constexpr u32 f64_0p3183098861837907_2 = 0x800563D8u;
constexpr u32 f64_3p1415926218032837_2 = 0x800563E0u;
constexpr u32 f64_3p178650954705639_e_minus_08_2 = 0x800563E8u;
constexpr u32 f32_0_2 = 0x800563F0u;
constexpr u32 f64_0p5_14 = 0x800563F8u;
constexpr u32 f64_0p5_15 = 0x80056400u;
constexpr u32 f64_2_pow_32_7 = 0x80056410u;
constexpr u32 f64_1_20 = 0x80056650u;
constexpr u32 f64_100000000 = 0x80056658u;
constexpr u32 f64_1_21 = 0x80103260u;
constexpr u32 f64_0p0017453277777777778 = 0x80103268u;
constexpr u32 f64_3p4088433159722225_e_minus_05 = 0x80103270u;
constexpr u32 f64_3p4088433159722225_e_minus_05_2 = 0x80103278u;
constexpr u32 f64_3 = 0x80103290u;
constexpr u32 f64_1p570795 = 0x80103298u;
constexpr u32 f64_minus_1p570795 = 0x801032A0u;
constexpr u32 f64_0p15915507752443828 = 0x801032A8u;
constexpr u32 f64_minus_0p087890625 = 0x801032B0u;
constexpr u32 f64_0p087890625_2 = 0x801032B8u;
constexpr u32 f64_0p01745327777777778 = 0x801032C0u;
constexpr u32 f64_0p16 = 0x80103300u;
constexpr u32 f64_0p024543671875 = 0x80103308u;
constexpr u32 f64_0p01745327777777778_2 = 0x80103810u;
constexpr u32 f64_0p087890625_3 = 0x80133340u;
constexpr u32 f64_0p0017453277777777778_2 = 0x80133410u;
constexpr u32 f64_0p0017453277777777778_3 = 0x80133418u;
constexpr u32 f64_0p0017453277777777778_4 = 0x80133420u;
constexpr u32 f64_0p0017453277777777778_5 = 0x80133428u;
constexpr u32 f64_0p087890625_4 = 0x80133480u;
constexpr u32 f64_0p0017453277777777778_6 = 0x801336A0u;
constexpr u32 f64_0p01745327777777778_3 = 0x801337A0u;
constexpr u32 f64_144 = 0x801337A8u;
constexpr u32 f64_1_22 = 0x801337B0u;
constexpr u32 f64_0p5_16 = 0x801337B8u;
constexpr u32 f64_1p5 = 0x801337C0u;
constexpr u32 f64_0p5_17 = 0x801337C8u;
constexpr u32 f64_196 = 0x801337D0u;
constexpr u32 f64_0p001953125 = 0x801337D8u;
constexpr u32 f64_1p5_2 = 0x801337E0u;
constexpr u32 f64_0p5_18 = 0x801337E8u;
constexpr u32 f64_0p00390625 = 0x801337F0u;
constexpr u32 f64_0p01171875 = 0x801338B0u;
constexpr u32 f64_0p024543671875_2 = 0x801338B8u;
constexpr u32 f64_0p024543671875_3 = 0x801338C0u;
constexpr u32 f64_0p087890625_5 = 0x801338D0u;
constexpr u32 f32_3p90625 = 0x80146228u;
constexpr u32 f64_2_pow_32_8 = 0x8014DEA0u;
constexpr u32 f64_2_pow_32_9 = 0x8014DEA8u;
constexpr u32 f64_2_pow_32_10 = 0x8014DEB0u;
constexpr u32 f64_2_pow_32_11 = 0x8014DEB8u;
constexpr u32 f64_2_pow_32_12 = 0x8014DEC0u;
constexpr u32 f64_2_pi = 0x8014DEC8u;
constexpr u32 f64_0p3141592741012573 = 0x8014DED0u;
constexpr u32 f64_0p12566370964050294 = 0x8014DED8u;
constexpr u32 f64_0p3141592741012573_2 = 0x8014DEE0u;
constexpr u32 f64_0p3141592741012573_3 = 0x8014DEE8u;
constexpr u32 f64_0p06283185482025147 = 0x8014DEF0u;
constexpr u32 f64_0p5_19 = 0x8014E160u;
constexpr u32 f64_2_pow_32_13 = 0x8014E170u;
constexpr u32 f64_1_23 = 0x8014E178u;
constexpr u32 f64_2_5 = 0x8014E180u;
constexpr u32 f64_1p5_3 = 0x8014E188u;
constexpr u32 f64_7 = 0x8014E190u;
constexpr u32 f64_1_24 = 0x8014E1A0u;
constexpr u32 f64_2_pow_31_6 = 0x8014E1A8u;
constexpr u32 f64_0p025 = 0x8014E1B0u;
constexpr u32 f64_0p025_2 = 0x8014E1B8u;
constexpr u32 f64_3_2 = 0x8014E1E0u;
constexpr u32 f64_0p15 = 0x8014E1E8u;
constexpr u32 f64_0p85 = 0x8014E1F0u;
constexpr u32 f64_0p02 = 0x8014E1F8u;
constexpr u32 f64_0p7_4 = 0x8014E200u;
constexpr u32 f64_1p1 = 0x8014E208u;
constexpr u32 f64_0p04 = 0x8014E210u;
constexpr u32 f64_0p02_2 = 0x8014E218u;
constexpr u32 f64_1p4 = 0x8014E220u;
constexpr u32 f64_0p8 = 0x8014E228u;
constexpr u32 f64_0p02_3 = 0x8014E230u;
constexpr u32 f64_1p1_2 = 0x8014E238u;
constexpr u32 f64_0p7_5 = 0x8014E240u;
constexpr u32 f64_5_2 = 0x8014E248u;
constexpr u32 f64_0p1_3 = 0x8014E260u;
constexpr u32 f64_2_pi_2 = 0x8014E268u;
constexpr u32 f64_2_pi_3 = 0x8014E270u;
constexpr u32 f64_0p5_20 = 0x8014E278u;
constexpr u32 f64_1p4_2 = 0x8014E280u;
constexpr u32 f64_0p01 = 0x8014E288u;
constexpr u32 f64_minus_280 = 0x8014E290u;
constexpr u32 f64_0p1_4 = 0x8014E298u;
constexpr u32 f64_0p5_21 = 0x8014E320u;
constexpr u32 f64_0p8_2 = 0x8014E328u;
constexpr u32 f64_1p2 = 0x8014E330u;
constexpr u32 f64_1p2_2 = 0x8014E338u;
constexpr u32 f64_1p4_3 = 0x8014E340u;
constexpr u32 f64_1p2_3 = 0x8014E348u;
constexpr u32 f64_1p1_3 = 0x8014E358u;
constexpr u32 f64_0p02_4 = 0x8014E360u;
constexpr u32 f64_0p5_22 = 0x8014E368u;
constexpr u32 f64_5_3 = 0x8014E370u;
constexpr u32 f64_150 = 0x8014E378u;
constexpr u32 f64_minus_280_2 = 0x8014E380u;
constexpr u32 f64_12 = 0x8014E388u;
constexpr u32 f64_19 = 0x8014E390u;
constexpr u32 f64_0p8_3 = 0x8014E398u;
constexpr u32 f64_0p1_5 = 0x8014E3A0u;
constexpr u32 f64_180_2 = 0x8014E3A8u;
constexpr u32 f64_0p9 = 0x8014E3F8u;
constexpr u32 f64_280_4 = 0x8014E400u;
constexpr u32 f64_280_5 = 0x8014E408u;
constexpr u32 f64_400_2 = 0x8014E410u;
constexpr u32 f64_1p3 = 0x8014E418u;
constexpr u32 f64_pi = 0x8014E420u;
constexpr u32 f64_2_pi_4 = 0x8014E428u;
constexpr u32 f64_minus_3p141592653589793 = 0x8014E430u;
constexpr u32 f64_2_pi_5 = 0x8014E438u;
constexpr u32 f64_pi_over_2_4 = 0x8014E440u;
constexpr u32 f64_0p005 = 0x8014E458u;
constexpr u32 f64_0p5_23 = 0x8014E468u;
constexpr u32 f64_pi_over_180 = 0x8014E470u;
constexpr u32 f64_50_3 = 0x8014E4B8u;
constexpr u32 f64_30 = 0x8014E4C8u;
constexpr u32 f64_pi_over_180_2 = 0x8014E4D0u;
constexpr u32 f64_pi_over_180_3 = 0x8014E4E0u;
constexpr u32 f64_2_pi_6 = 0x8014E4F0u;
constexpr u32 f64_2_pi_7 = 0x8014E500u;
constexpr u32 f64_0p5_24 = 0x8014E508u;
constexpr u32 f64_120_2 = 0x8014E510u;
constexpr u32 f64_250 = 0x8014E518u;
constexpr u32 f64_280_6 = 0x8014E520u;
constexpr u32 f64_280_7 = 0x8014E528u;
constexpr u32 f64_280_8 = 0x8014E530u;
constexpr u32 f64_0p9_2 = 0x8014E588u;
constexpr u32 f64_0p9_3 = 0x8014E590u;
constexpr u32 f64_0p93969262 = 0x8014E770u;
constexpr u32 f64_0p707106781 = 0x8014E778u;
constexpr u32 f64_0p37 = 0x8014E990u;
constexpr u32 f64_0p5_25 = 0x8014E998u;
constexpr u32 f64_50_4 = 0x8014E9A0u;
constexpr u32 f64_0p01_2 = 0x8014E9A8u;
constexpr u32 f64_100_3 = 0x8014E9B0u;
constexpr u32 f64_350 = 0x8014E9B8u;
constexpr u32 f64_149 = 0x8014E9D8u;
constexpr u32 f64_218 = 0x8014E9F8u;
constexpr u32 f64_minus_3 = 0x8014EA00u;
constexpr u32 f64_100_4 = 0x8014EA08u;
constexpr u32 f64_308 = 0x8014EA28u;
constexpr u32 f64_300 = 0x8014EC68u;
constexpr u32 f64_120_3 = 0x8014EC70u;
constexpr u32 f64_120_4 = 0x8014EC78u;
constexpr u32 f64_170 = 0x8014EC80u;
constexpr u32 f64_170_2 = 0x8014EC88u;
constexpr u32 f64_170_3 = 0x8014EC90u;
constexpr u32 f64_130 = 0x8014EC98u;
constexpr u32 f64_130_2 = 0x8014ECA0u;
constexpr u32 f64_160 = 0x8014ECA8u;
constexpr u32 f64_160_2 = 0x8014ECB0u;
constexpr u32 f64_160_3 = 0x8014ECB8u;
constexpr u32 f64_170_4 = 0x8014ECC0u;
constexpr u32 f64_0p8_4 = 0x8014ED78u;
constexpr u32 f64_1p2_4 = 0x8014ED80u;
constexpr u32 f64_0p8_5 = 0x8014EDE8u;
constexpr u32 f64_1p2_5 = 0x8014EDF0u;
constexpr u32 f64_200 = 0x8014EDF8u;
constexpr u32 f64_1p2_6 = 0x8014EE00u;
constexpr u32 f64_1p75 = 0x8014EE08u;
constexpr u32 f64_1p5_4 = 0x8014EE10u;
constexpr u32 f64_1p25 = 0x8014EE18u;
constexpr u32 f64_1p15 = 0x8014EE20u;
constexpr u32 f64_1p3_2 = 0x8014EE28u;
constexpr u32 f64_1p5_5 = 0x8014EE30u;
constexpr u32 f64_100_5 = 0x8014EE38u;
constexpr u32 f64_1p5_6 = 0x8014EE40u;
constexpr u32 f64_0p5_26 = 0x8014EE48u;
constexpr u32 f64_160_4 = 0x8014EE78u;
constexpr u32 f64_160_5 = 0x8014EF00u;
constexpr u32 f64_200_2 = 0x8014EF08u;
constexpr u32 f64_160_6 = 0x8014EF10u;
constexpr u32 f64_160_7 = 0x8014EF18u;
constexpr u32 f64_250_2 = 0x8014EF20u;
constexpr u32 f64_160_8 = 0x8014EF28u;
constexpr u32 f64_130_3 = 0x8014EF30u;
constexpr u32 f64_160_9 = 0x8014EF38u;
constexpr u32 f64_220 = 0x8014EF40u;
constexpr u32 f64_170_5 = 0x8014EF48u;
constexpr u32 f64_130_4 = 0x8014EF50u;
constexpr u32 f64_160_10 = 0x8014EF58u;
constexpr u32 f64_160_11 = 0x8014EF60u;
constexpr u32 f64_160_12 = 0x8014EF68u;
constexpr u32 f64_200_3 = 0x8014EF70u;
constexpr u32 f64_160_13 = 0x8014EF78u;
constexpr u32 f64_160_14 = 0x8014EF80u;
constexpr u32 f64_160_15 = 0x8014EF88u;
constexpr u32 f64_160_16 = 0x8014EF90u;
constexpr u32 f64_160_17 = 0x8014EF98u;
constexpr u32 f64_170_6 = 0x8014EFA0u;
constexpr u32 f64_170_7 = 0x8014EFA8u;
constexpr u32 f64_170_8 = 0x8014EFB0u;
constexpr u32 f64_130_5 = 0x8014EFB8u;
constexpr u32 f64_170_9 = 0x8014EFC0u;
constexpr u32 f64_170_10 = 0x8014F058u;
constexpr u32 f64_530 = 0x8014F070u;
constexpr u32 f64_50_5 = 0x8014F0A0u;
constexpr u32 f64_530_2 = 0x8014F0A8u;
constexpr u32 f64_300_2 = 0x8014F0B0u;
constexpr u32 f64_0p1_6 = 0x8014F0B8u;
constexpr u32 f64_150_2 = 0x8014F0C0u;
constexpr u32 f64_215 = 0x8014F0C8u;
constexpr u32 f64_0p2_2 = 0x8014F0D0u;
constexpr u32 f64_300_3 = 0x8014F0D8u;
constexpr u32 f64_150_3 = 0x8014F0E0u;
constexpr u32 f64_215_2 = 0x8014F0E8u;
constexpr u32 f64_215_3 = 0x8014F0F0u;
constexpr u32 f64_230 = 0x8014F0F8u;
constexpr u32 f64_530_3 = 0x8014F100u;
constexpr u32 f64_170_11 = 0x8014F108u;
constexpr u32 f64_200_4 = 0x8014F110u;
constexpr u32 f64_175 = 0x8014F118u;
constexpr u32 f64_1p2_7 = 0x8014F120u;
constexpr u32 f64_1p15_2 = 0x8014F128u;
constexpr u32 f64_1p3_3 = 0x8014F130u;
constexpr u32 f64_200_5 = 0x8014F138u;
constexpr u32 f64_1p2_8 = 0x8014F140u;
constexpr u32 f64_1p35 = 0x8014F148u;
constexpr u32 f64_170_12 = 0x8014F150u;
constexpr u32 f64_160_18 = 0x8014F158u;
constexpr u32 f64_170_13 = 0x8014F160u;
constexpr u32 f64_160_19 = 0x8014F168u;
constexpr u32 f64_160_20 = 0x8014F170u;
constexpr u32 f64_170_14 = 0x8014F178u;
constexpr u32 f64_130_6 = 0x8014F180u;
constexpr u32 f64_170_15 = 0x8014F188u;
constexpr u32 f64_130_7 = 0x8014F190u;
constexpr u32 f64_170_16 = 0x8014F198u;
constexpr u32 f64_160_21 = 0x8014F1A0u;
constexpr u32 f64_170_17 = 0x8014F1A8u;
constexpr u32 f64_130_8 = 0x8014F1B0u;
constexpr u32 f64_170_18 = 0x8014F1B8u;
constexpr u32 f64_130_9 = 0x8014F1C0u;
constexpr u32 f64_50_6 = 0x8014F1C8u;
constexpr u32 f64_380 = 0x8014F1D0u;
constexpr u32 f64_200_6 = 0x8014F1D8u;
constexpr u32 f64_200_7 = 0x8014F1E0u;
constexpr u32 f64_250_3 = 0x8014F1E8u;
constexpr u32 f64_250_4 = 0x8014F1F0u;
constexpr u32 f64_200_8 = 0x8014F1F8u;
constexpr u32 f64_250_5 = 0x8014F200u;
constexpr u32 f64_60 = 0x8014F208u;
constexpr u32 f64_250_6 = 0x8014F210u;
constexpr u32 f64_60_2 = 0x8014F218u;
constexpr u32 f64_50_7 = 0x8014F220u;
constexpr u32 f64_60_3 = 0x8014F228u;
constexpr u32 f64_90_6 = 0x8014F290u;
constexpr u32 f64_1p5_7 = 0x8014F298u;
constexpr u32 f64_1p5_8 = 0x8014F2A0u;
constexpr u32 f64_130_10 = 0x8014F2E8u;
constexpr u32 f64_130_11 = 0x8014F2F0u;
constexpr u32 f64_130_12 = 0x8014F2F8u;
constexpr u32 f64_130_13 = 0x8014F300u;
constexpr u32 f64_200_9 = 0x8014F308u;
constexpr u32 f64_200_10 = 0x8014F310u;
constexpr u32 f64_200_11 = 0x8014F318u;
constexpr u32 f64_160_22 = 0x8014F320u;
constexpr u32 f64_130_14 = 0x8014F328u;
constexpr u32 f64_200_12 = 0x8014F778u;
constexpr u32 f64_160_23 = 0x8014F780u;
constexpr u32 f64_180_3 = 0x8014F788u;
constexpr u32 f64_130_15 = 0x8014F790u;
constexpr u32 f64_160_24 = 0x8014F798u;
constexpr u32 f64_180_4 = 0x8014F7A0u;
constexpr u32 f64_130_16 = 0x8014F7A8u;
constexpr u32 f64_130_17 = 0x8014F7B0u;
constexpr u32 f64_130_18 = 0x8014F7B8u;
constexpr u32 f64_250_7 = 0x8014F7C0u;
constexpr u32 f64_140 = 0x8014F7C8u;
constexpr u32 f64_180_5 = 0x8014F7D0u;
constexpr u32 f64_180_6 = 0x8014F7D8u;
constexpr u32 f64_170_19 = 0x8014F7E0u;
constexpr u32 f64_170_20 = 0x8014F7E8u;
constexpr u32 f64_170_21 = 0x8014F7F0u;
constexpr u32 f64_130_19 = 0x8014F7F8u;
constexpr u32 f64_130_20 = 0x8014F800u;
constexpr u32 f64_160_25 = 0x8014F808u;
constexpr u32 f64_160_26 = 0x8014F810u;
constexpr u32 f64_160_27 = 0x8014F818u;
constexpr u32 f64_130_21 = 0x8014F820u;
constexpr u32 f64_130_22 = 0x8014F828u;
constexpr u32 f64_130_23 = 0x8014F830u;
constexpr u32 f64_30_2 = 0x8014F838u;
constexpr u32 f64_100_6 = 0x8014F840u;
constexpr u32 f64_230_2 = 0x8014FC10u;
constexpr u32 f64_230_3 = 0x8014FC18u;
constexpr u32 f64_0p001 = 0x8014FC20u;
constexpr u32 f64_1_25 = 0x8014FC28u;
constexpr u32 f64_0p5_27 = 0x8014FC30u;
constexpr u32 f64_200_13 = 0x8014FC38u;
constexpr u32 f64_530_4 = 0x8014FC40u;
constexpr u32 f64_160_28 = 0x8014FC48u;
constexpr u32 f64_170_22 = 0x8014FC50u;
constexpr u32 f64_160_29 = 0x8014FC58u;
constexpr u32 f64_170_23 = 0x8014FC80u;
constexpr u32 f64_15 = 0x8014FC88u;
constexpr u32 f64_170_24 = 0x8014FC90u;
constexpr u32 f64_130_24 = 0x8014FC98u;
constexpr u32 f64_170_25 = 0x8014FCA0u;
constexpr u32 f64_160_30 = 0x8014FCA8u;
constexpr u32 f64_170_26 = 0x8014FCE8u;
constexpr u32 f64_170_27 = 0x8014FCF0u;
constexpr u32 f64_185 = 0x8014FD08u;
constexpr u32 f64_170_28 = 0x8014FD10u;
constexpr u32 f64_25 = 0x8014FD18u;
constexpr u32 f64_170_29 = 0x8014FD40u;
constexpr u32 f64_15_2 = 0x8014FD48u;
constexpr u32 f64_170_30 = 0x8014FD50u;
constexpr u32 f64_25_2 = 0x8014FD58u;
constexpr u32 f64_260 = 0x8014FD60u;
constexpr u32 f64_210 = 0x8014FD68u;
constexpr u32 f64_210_2 = 0x8014FD70u;
constexpr u32 f64_200_14 = 0x8014FD78u;
constexpr u32 f64_150_4 = 0x8014FD80u;
constexpr u32 f64_130_25 = 0x8014FD88u;
constexpr u32 f64_510 = 0x8014FDA8u;
constexpr u32 f64_230_4 = 0x8014FDB8u;
constexpr u32 f64_280_9 = 0x8014FDC0u;
constexpr u32 f64_1p15_3 = 0x8014FDC8u;
constexpr u32 f64_1p2_9 = 0x8014FDD0u;
constexpr u32 f64_1p25_2 = 0x8014FDD8u;
constexpr u32 f64_1p3_4 = 0x8014FDE0u;
constexpr u32 f64_1p2_10 = 0x8014FDE8u;
constexpr u32 f64_170_31 = 0x8014FF88u;
constexpr u32 f64_100_7 = 0x8014FF90u;
constexpr u32 f64_170_32 = 0x8014FFB0u;
constexpr u32 f64_170_33 = 0x80150078u;
constexpr u32 f64_160_31 = 0x80150080u;
constexpr u32 f64_160_32 = 0x80150088u;
constexpr u32 f64_180_7 = 0x801500A8u;
constexpr u32 f64_160_33 = 0x801500B0u;
constexpr u32 f64_160_34 = 0x801500B8u;
constexpr u32 f64_230_5 = 0x801500C0u;
constexpr u32 f64_530_5 = 0x801500C8u;
constexpr u32 f64_30_3 = 0x801500D0u;
constexpr u32 f64_30_4 = 0x801500D8u;
constexpr u32 f64_180_8 = 0x801500E0u;
constexpr u32 f64_180_9 = 0x801500E8u;
constexpr u32 f64_100_8 = 0x801500F0u;
constexpr u32 f64_170_34 = 0x801500F8u;
constexpr u32 f64_100_9 = 0x80150100u;
constexpr u32 f64_100_10 = 0x80150108u;
constexpr u32 f64_50_8 = 0x80150110u;
constexpr u32 f64_75 = 0x80150118u;
constexpr u32 f64_220_2 = 0x80150120u;
constexpr u32 f64_20 = 0x80150128u;
constexpr u32 f64_160_35 = 0x80150130u;
constexpr u32 f64_1p2_11 = 0x80150138u;
constexpr u32 f64_1p15_4 = 0x80150140u;
constexpr u32 f64_160_36 = 0x80150148u;
constexpr u32 f64_130_26 = 0x80150190u;
constexpr u32 f64_160_37 = 0x80150198u;
constexpr u32 f64_160_38 = 0x801501A0u;
constexpr u32 f64_380_2 = 0x801501A8u;
constexpr u32 f64_160_39 = 0x801501B0u;
constexpr u32 f64_10 = 0x801501B8u;
constexpr u32 f64_160_40 = 0x801501C0u;
constexpr u32 f64_80 = 0x801501C8u;
constexpr u32 f64_260_2 = 0x801501E8u;
constexpr u32 f64_50_9 = 0x80150210u;
constexpr u32 f64_minus_50 = 0x80150218u;
constexpr u32 f64_50_10 = 0x80150220u;
constexpr u32 f64_minus_50_2 = 0x80150228u;
constexpr u32 f64_minus_100 = 0x80150230u;
constexpr u32 f64_minus_100_2 = 0x80150238u;
constexpr u32 f64_100_11 = 0x80150240u;
constexpr u32 f64_100_12 = 0x80150248u;
constexpr u32 f64_150_5 = 0x801503E8u;
constexpr u32 f64_0p01_3 = 0x801503F0u;
constexpr u32 f64_120_5 = 0x801504A0u;
constexpr u32 f64_0p2_3 = 0x801504A8u;
constexpr u32 f64_30_5 = 0x801504B0u;
constexpr u32 f64_50_11 = 0x801504B8u;
constexpr u32 f64_100_13 = 0x801504C0u;
constexpr u32 f64_30_6 = 0x801504C8u;
constexpr u32 f64_460 = 0x801504D0u;
constexpr u32 f64_60_4 = 0x801504D8u;
constexpr u32 f64_200_15 = 0x80150510u;
constexpr u32 f64_560 = 0x80150518u;
constexpr u32 f64_minus_230 = 0x80150528u;
constexpr u32 f64_230_6 = 0x80150530u;
constexpr u32 f64_minus_230_2 = 0x80150538u;
constexpr u32 f64_170_35 = 0x80150568u;
constexpr u32 f64_100_14 = 0x80150570u;
constexpr u32 f64_60_5 = 0x80150578u;
constexpr u32 f64_60_6 = 0x80150580u;
constexpr u32 f64_60_7 = 0x80150588u;
constexpr u32 f64_100_15 = 0x80150590u;
constexpr u32 f64_200_16 = 0x80150598u;
constexpr u32 f64_260_3 = 0x801505A0u;
constexpr u32 f64_130_27 = 0x801505A8u;
constexpr u32 f64_0p29454545454545455 = 0x801505E0u;
constexpr u32 f64_185_2 = 0x801505E8u;
constexpr u32 f64_175_2 = 0x801505F0u;
constexpr u32 f64_175_3 = 0x801505F8u;
constexpr u32 f64_175_4 = 0x80150600u;
constexpr u32 f64_175_5 = 0x80150608u;
constexpr u32 f64_75_2 = 0x80150650u;
constexpr u32 f64_130_28 = 0x80150658u;
constexpr u32 f64_minus_180_2 = 0x80150678u;
constexpr u32 f64_minus_180_3 = 0x80150688u;
constexpr u32 f64_180_10 = 0x80150690u;
constexpr u32 f64_minus_180_4 = 0x80150698u;
constexpr u32 f64_280_10 = 0x801506A8u;
constexpr u32 f64_100_16 = 0x801506C8u;
constexpr u32 f64_70 = 0x801506D0u;
constexpr u32 f64_70_2 = 0x801506D8u;
constexpr u32 f64_150_6 = 0x80150700u;
constexpr u32 f64_140_2 = 0x80150708u;
constexpr u32 f64_120_6 = 0x80150720u;
constexpr u32 f64_70_3 = 0x80150728u;
constexpr u32 f64_70_4 = 0x80150730u;
constexpr u32 f64_170_36 = 0x80150738u;
constexpr u32 f64_200_17 = 0x80150740u;
constexpr u32 f64_560_2 = 0x80150748u;
constexpr u32 f64_170_37 = 0x80150750u;
constexpr u32 f64_160_41 = 0x80150758u;
constexpr u32 f64_180_11 = 0x80150760u;
constexpr u32 f64_120_7 = 0x80150838u;
constexpr u32 f64_minus_0p642787609 = 0x80150860u;
constexpr u32 f64_150_7 = 0x80150868u;
constexpr u32 f64_150_8 = 0x80150870u;
constexpr u32 f64_minus_150 = 0x80150878u;
constexpr u32 f64_12_2 = 0x80150880u;
constexpr u32 f64_75p26911943162372 = 0x80150888u;
constexpr u32 f64_175p26911943162372 = 0x80150890u;
constexpr u32 f64_minus_0p999390827 = 0x80150898u;
constexpr u32 f64_minus_0p642787609_2 = 0x801508A0u;
constexpr u32 f64_130_29 = 0x801508C0u;
constexpr u32 f64_180_12 = 0x801508C8u;
constexpr u32 f64_130_30 = 0x801508D0u;
constexpr u32 f64_180_13 = 0x801508D8u;
constexpr u32 f64_minus_130 = 0x801508E0u;
constexpr u32 f64_minus_180_5 = 0x801508E8u;
constexpr u32 f64_180_14 = 0x801508F0u;
constexpr u32 f64_50_12 = 0x80150920u;
constexpr u32 f64_0p01_4 = 0x80150928u;
constexpr u32 f64_1p2_12 = 0x80150930u;
constexpr u32 f64_1p5_9 = 0x80150968u;
constexpr u32 f64_0p65 = 0x80150970u;
constexpr u32 f64_1_26 = 0x801509C8u;
constexpr u32 f64_1_27 = 0x801509D0u;
constexpr u32 f64_1000_2 = 0x801509D8u;
constexpr u32 f64_1000_3 = 0x801509E0u;
constexpr u32 f64_1_28 = 0x801509E8u;
constexpr u32 f64_1000_4 = 0x801509F0u;
constexpr u32 f64_1p25_3 = 0x80150A50u;
constexpr u32 f64_10_2 = 0x80150A80u;
constexpr u32 f64_0p707106781_2 = 0x80150AC0u;
constexpr u32 f64_100_17 = 0x80150B10u;
constexpr u32 f64_minus_0p707106781 = 0x80150B18u;
constexpr u32 f64_minus_125 = 0x80150B60u;
constexpr u32 f64_minus_125_2 = 0x80150B68u;
constexpr u32 f64_125 = 0x80150B70u;
constexpr u32 f64_minus_0p707106781_2 = 0x80150B78u;
constexpr u32 f64_1p25_4 = 0x80150BE8u;
constexpr u32 f64_320 = 0x80150BF0u;
constexpr u32 f64_400_3 = 0x80150BF8u;
constexpr u32 f64_1000_5 = 0x80150C00u;
constexpr u32 f64_minus_140 = 0x80150C10u;
constexpr u32 f64_140_3 = 0x80150C18u;
constexpr u32 f64_185_3 = 0x80150C50u;
constexpr u32 f64_185_4 = 0x80150C58u;
constexpr u32 f64_minus_185 = 0x80150C60u;
constexpr u32 f64_minus_185_2 = 0x80150C68u;
constexpr u32 f64_10_3 = 0x80150C70u;
constexpr u32 f64_0p5_28 = 0x80150C80u;
constexpr u32 f64_126 = 0x80150C88u;
constexpr u32 f64_460_2 = 0x80150D10u;
constexpr u32 f64_460_3 = 0x80150D18u;
constexpr u32 f32_minus_100 = 0x80150D50u;
constexpr u32 f32_150 = 0x80150D54u;
constexpr u32 f32_1800 = 0x80150D58u;
constexpr u32 f64_150_9 = 0x80150DA0u;
constexpr u32 f64_66 = 0x80150DA8u;
constexpr u32 f64_200_18 = 0x80150DE8u;
constexpr u32 f64_160_42 = 0x80150DF8u;
constexpr u32 f64_180_15 = 0x80150E00u;
constexpr u32 f64_180_16 = 0x80150E08u;
constexpr u32 f64_100_18 = 0x80150E10u;
constexpr u32 f64_0p75 = 0x80150E50u;
constexpr u32 f64_0p707106781_3 = 0x80150EA0u;
constexpr u32 f64_180_17 = 0x80150ED8u;
constexpr u32 f64_90_7 = 0x80150EE0u;
constexpr u32 f64_320_2 = 0x80150EE8u;
constexpr u32 f64_0p8_6 = 0x80150EF8u;
constexpr u32 f64_0p087890625_6 = 0x80150F80u;
constexpr u32 f64_minus_3_2 = 0x80150F88u;
constexpr u32 f64_10_4 = 0x80150F90u;
constexpr u32 f64_minus_3_3 = 0x80150F98u;
constexpr u32 f64_10_5 = 0x80150FA0u;
constexpr u32 f64_minus_3_4 = 0x80151010u;
constexpr u32 f64_10_6 = 0x80151018u;
constexpr u32 f64_30_7 = 0x80151038u;
constexpr u32 f64_20_2 = 0x80151040u;
constexpr u32 f64_minus_1_3 = 0x80151048u;
constexpr u32 f64_15_3 = 0x80151050u;
constexpr u32 f64_0p98 = 0x80151078u;
constexpr u32 f64_0p0015339807878856412 = 0x801510C0u;
constexpr u32 f64_651p8986469044033 = 0x801510C8u;
constexpr u32 f64_1_29 = 0x801510D0u;
constexpr u32 f64_0p25 = 0x801510D8u;
constexpr u32 f64_29p7 = 0x801510E0u;
constexpr u32 f64_0p5_29 = 0x801510E8u;
constexpr u32 f64_0p25_2 = 0x801510F0u;
constexpr u32 f64_29p7_2 = 0x801510F8u;
constexpr u32 f64_0p5_30 = 0x80151100u;
constexpr u32 f64_0p999390827 = 0x80151108u;
constexpr u32 f64_0p034899496 = 0x80151110u;
constexpr u32 f64_1p02 = 0x80151118u;
constexpr u32 f64_1_30 = 0x80151120u;
constexpr u32 f64_0p087890625_7 = 0x80151130u;
constexpr u32 f64_8_2 = 0x80151138u;
constexpr u32 f64_minus_8 = 0x80151140u;
constexpr u32 f64_67p5 = 0x80151148u;
constexpr u32 f64_minus_67p5 = 0x80151150u;
constexpr u32 f64_1p25_5 = 0x80151158u;
constexpr u32 f64_0p087890625_8 = 0x80151160u;
constexpr u32 f64_4_2 = 0x80151168u;
constexpr u32 f64_minus_4 = 0x80151170u;
constexpr u32 f64_30_8 = 0x80151178u;
constexpr u32 f64_minus_30 = 0x80151180u;
constexpr u32 f64_15_4 = 0x801511D0u;
constexpr u32 f64_15_5 = 0x801511D8u;
constexpr u32 f64_15_6 = 0x801511E0u;
constexpr u32 f64_15_7 = 0x801511E8u;
constexpr u32 f64_0p707106781_4 = 0x80151240u;
constexpr u32 f64_0p125 = 0x80151248u;
constexpr u32 f64_0p5_31 = 0x80151250u;
constexpr u32 f64_0p5_32 = 0x80151258u;
constexpr u32 f64_0p16666666666666666_3 = 0x80151260u;
constexpr u32 f64_1_31 = 0x80151268u;
constexpr u32 f64_1_32 = 0x80151270u;
constexpr u32 f64_0p5_33 = 0x80151278u;
constexpr u32 f64_minus_230_3 = 0x80151280u;
constexpr u32 f64_230_7 = 0x80151288u;
constexpr u32 f64_125_2 = 0x80151638u;
constexpr u32 f64_minus_125_3 = 0x80151640u;
constexpr u32 f64_125_3 = 0x80151648u;
constexpr u32 f64_1_33 = 0x80151650u;
constexpr u32 f64_0p016666666666666666 = 0x80151658u;
constexpr u32 f64_1_34 = 0x80151660u;
constexpr u32 f64_400_4 = 0x80151668u;
constexpr u32 f64_25_3 = 0x80151670u;
constexpr u32 f64_185_5 = 0x80151678u;
constexpr u32 f64_50_13 = 0x80151680u;
constexpr u32 f64_50_14 = 0x80151688u;
constexpr u32 f64_185_6 = 0x80151690u;
constexpr u32 f64_50_15 = 0x80151698u;
constexpr u32 f64_50_16 = 0x801516A0u;
constexpr u32 f64_230_8 = 0x80151740u;
constexpr u32 f64_20_3 = 0x80151750u;
constexpr u32 f64_minus_20 = 0x80151758u;
constexpr u32 f64_130_31 = 0x80151760u;
constexpr u32 f64_23p7 = 0x801519B0u;
constexpr u32 f64_90_8 = 0x801519B8u;
constexpr u32 f64_23p7_2 = 0x801519C0u;
constexpr u32 f64_minus_90 = 0x801519C8u;
constexpr u32 f64_280_11 = 0x801519E8u;
constexpr u32 f64_23p7_3 = 0x801519F0u;
constexpr u32 f64_230_9 = 0x801519F8u;
constexpr u32 f64_23p7_4 = 0x80151A00u;
constexpr u32 f64_230_10 = 0x80151A08u;
constexpr u32 f64_280_12 = 0x80151A10u;
constexpr u32 f64_23p7_5 = 0x80151A18u;
constexpr u32 f64_90_9 = 0x80151A20u;
constexpr u32 f64_0p5_34 = 0x80151A28u;
constexpr u32 f64_1p25_6 = 0x80151A40u;
constexpr u32 f64_1p25_7 = 0x80151A68u;
constexpr u32 f64_8_3 = 0x80151A70u;
constexpr u32 f64_6 = 0x80151A78u;
constexpr u32 f64_8_4 = 0x80151A80u;
constexpr u32 f64_6_2 = 0x80151A88u;
constexpr u32 f64_minus_3_5 = 0x80151C60u;
constexpr u32 f64_161p5 = 0x80151C68u;
constexpr u32 f64_1p25_8 = 0x80151CB0u;
constexpr u32 f64_1p25_9 = 0x80151CB8u;
constexpr u32 f64_1p25_10 = 0x80151CC0u;
constexpr u32 f64_minus_0p173648177 = 0x80151CD0u;
constexpr u32 f64_175_6 = 0x80151CD8u;
constexpr u32 f64_175_7 = 0x80151CE0u;
constexpr u32 f64_minus_175 = 0x80151CE8u;
constexpr u32 f64_minus_175_2 = 0x80151CF0u;
constexpr u32 f64_120_8 = 0x80151CF8u;
constexpr u32 f64_120_9 = 0x80151D00u;
constexpr u32 f64_85 = 0x80151D08u;
constexpr u32 f64_120_10 = 0x80151D10u;
constexpr u32 f64_120_11 = 0x80151D18u;
constexpr u32 f64_85_2 = 0x80151D20u;
constexpr u32 f64_120_12 = 0x80151D28u;
constexpr u32 f64_20_4 = 0x80151D60u;
constexpr u32 f64_50_17 = 0x80151D68u;
constexpr u32 f64_1_35 = 0x80151D70u;
constexpr u32 f64_1p5_10 = 0x80151D78u;
constexpr u32 f64_153 = 0x80151D80u;
constexpr u32 f64_minus_20_2 = 0x80151D88u;
constexpr u32 f64_225 = 0x80151DC0u;
constexpr u32 f64_minus_225 = 0x80151DC8u;
constexpr u32 f64_16_2 = 0x80151DD0u;
constexpr u32 f64_11p377777777777778_2 = 0x80151DD8u;
constexpr u32 f64_11p377777777777778_3 = 0x80151DE0u;
constexpr u32 f64_0p65_2 = 0x80151DE8u;
constexpr u32 f64_17 = 0x80151DF0u;
constexpr u32 f64_0p013333333333333334 = 0x80151DF8u;
constexpr u32 f64_0p025_3 = 0x80151E30u;
constexpr u32 f64_0p16666666666666666_4 = 0x80151E38u;
constexpr u32 f64_153_2 = 0x80151E40u;
constexpr u32 f64_1p25_11 = 0x80151E48u;
constexpr u32 f64_0p087890625_9 = 0x80151E50u;
constexpr u32 f64_90_10 = 0x80151E58u;
constexpr u32 f64_0p5_35 = 0x80151E60u;
constexpr u32 f64_0p5_36 = 0x80151E68u;
constexpr u32 f64_0p12121212121212122 = 0x80151E70u;
constexpr u32 f64_0p01_5 = 0x80151E78u;
constexpr u32 f64_0p03333333333333333 = 0x80151E80u;
constexpr u32 f64_0p5_37 = 0x80151EA8u;
constexpr u32 f64_90_11 = 0x80151EB0u;
constexpr u32 f64_10_7 = 0x80151EB8u;
constexpr u32 f64_90_12 = 0x80151EC0u;
constexpr u32 f64_45_2 = 0x80151EC8u;
constexpr u32 f64_26 = 0x80153F80u;
constexpr u32 f64_28 = 0x80153F88u;
constexpr u32 f64_minus_30_2 = 0x80153F90u;
constexpr u32 f64_minus_28 = 0x80153F98u;
constexpr u32 f64_minus_21 = 0x80153FA0u;
constexpr u32 f64_24 = 0x801546E0u;
constexpr u32 f64_1p5_11 = 0x80154AD8u;
constexpr u32 f64_48 = 0x80154AE0u;
constexpr u32 f64_0p000244140625 = 0x80154D40u;
constexpr u32 f64_3_3 = 0x80154DB0u;
constexpr u32 f64_6_3 = 0x80154DB8u;
constexpr u32 f64_0p05 = 0x80154DC0u;
constexpr u32 f64_minus_12 = 0x80154DC8u;
constexpr u32 f64_180_18 = 0x80154DD0u;
constexpr u32 f64_minus_132 = 0x80154DD8u;
constexpr u32 f64_132 = 0x80154DE0u;
constexpr u32 f64_0p007874015748031496 = 0x80154DE8u;
constexpr u32 f64_0p007874015748031496_2 = 0x80154DF0u;
constexpr u32 f64_131p6 = 0x80154DF8u;
constexpr u32 f64_16_3 = 0x80154E00u;
constexpr u32 f64_131p6_2 = 0x80154E08u;
constexpr u32 f64_16_4 = 0x80154E10u;
constexpr u32 f64_0p007874015748031496_3 = 0x80154E18u;
constexpr u32 f64_1p5_12 = 0x80154E88u;
constexpr u32 f64_0p5_38 = 0x80154E90u;
constexpr u32 f64_3_4 = 0x80154E98u;
constexpr u32 f64_1_36 = 0x80154EA0u;
constexpr u32 f64_0p5_39 = 0x80154EA8u;
constexpr u32 f64_21 = 0x80154EB0u;
constexpr u32 f64_0p5_40 = 0x80154EB8u;
constexpr u32 f64_21_2 = 0x80154EC0u;
constexpr u32 f64_0p5_41 = 0x80154EC8u;
constexpr u32 f64_21_3 = 0x80154ED0u;
constexpr u32 f64_14 = 0x80154ED8u;
constexpr u32 f64_0p25_3 = 0x80154EE0u;
constexpr u32 f64_1p5_13 = 0x80154EE8u;
constexpr u32 f64_17p5 = 0x80154F08u;
constexpr u32 f64_0p007874015748031496_4 = 0x80154F10u;
constexpr u32 f64_14_2 = 0x80154F18u;
constexpr u32 f64_0p007874015748031496_5 = 0x80154F20u;
constexpr u32 f64_14_3 = 0x80154F28u;
constexpr u32 f64_0p007874015748031496_6 = 0x80154F30u;
constexpr u32 f64_0p7716535433070866 = 0x80154F38u;
constexpr u32 f64_7_2 = 0x80154F40u;
constexpr u32 f64_0p12598425196850394 = 0x80154F78u;
constexpr u32 f64_16_5 = 0x80154F80u;
constexpr u32 f64_0p007874015748031496_7 = 0x80154F88u;
constexpr u32 f64_16_6 = 0x80154F90u;
constexpr u32 f64_0p007874015748031496_8 = 0x80154F98u;
constexpr u32 f64_0p5625 = 0x80154FA0u;
constexpr u32 f64_0p6000000000000001 = 0x80154FA8u;
constexpr u32 f64_0p9_4 = 0x801550C0u;
constexpr u32 f64_64_2 = 0x80155198u;
constexpr u32 f64_64_3 = 0x801551A0u;
constexpr u32 f64_minus_30_3 = 0x801551A8u;
constexpr u32 f64_28_2 = 0x801551B0u;
constexpr u32 f64_minus_28_2 = 0x801551B8u;
constexpr u32 f64_40 = 0x801551C0u;
constexpr u32 f64_minus_21_2 = 0x801551C8u;
constexpr u32 f64_1p5_14 = 0x801551D0u;
constexpr u32 f64_52 = 0x801551D8u;
constexpr u32 f64_0p5_42 = 0x801551E0u;
constexpr u32 f64_21_4 = 0x801551E8u;
constexpr u32 wrestler_records = 0x8017FEF0u;

// === Supplementary Addresses: record tables, arena zones and walls, parts tables ===
//     bases of the main record arrays plus later-named arena, object, music, descriptor and announce-table entries (not address-sorted)
constexpr u32 ai_records = 0x8017E8F0u;
constexpr u32 match_objects = 0x8016AE10u;
constexpr u32 menu_records = 0x80158360u;
constexpr u32 title_records = 0x800A3EB0u;
constexpr u32 roster_pages_table = 0x800A9990u;
constexpr u32 object_shapes = 0x800A9C70u;
constexpr u32 save_pak_pfs = 0x80104B60u;
constexpr u32 gb_pak_pfs = 0x80063270u;
constexpr u32 attract_counter = 0x800457AAu;
constexpr u32 ring_zone_table = 0x8014D290u;
constexpr u32 current_roster_page_ptr = 0x800A959Cu;
constexpr u32 sprite_cache_entries = 0x80104D30u;
constexpr u32 intro_first_flag = 0x8013046Cu;
constexpr u32 match_phase_counter = 0x801591FCu;
constexpr u32 match_phase_timer = 0x801591E0u;
constexpr u32 match_phase_delay = 0x801591E4u;
constexpr u32 bgm_current_song = 0x80048504u;
constexpr u32 bgm_fade_counter = 0x80048508u;
constexpr u32 editor_scratch_buf = 0x8014E100u;
constexpr u32 menu_scroll_counter = 0x80150458u;
constexpr u32 menu_scroll_state = 0x80150424u;
constexpr u32 menu_selected_slot = 0x80104CE8u;
constexpr u32 menu_loop_flag = 0x801581ACu;
constexpr u32 arena_zone_top_default = 0x80147E20u;
constexpr u32 arena_zone_t28_default = 0x80147E28u;
constexpr u32 arena_zone_t30_default = 0x80147E30u;
constexpr u32 roster_pages_table_name = 0x800A99B6u;
constexpr u32 entrant_ids_extra_slot = 0x800BD4D4u;
constexpr u32 object_shape_kind = 0x800A9C73u;
constexpr u32 object_shape_pos_x = 0x800A9C74u;
constexpr u32 object_shape_pos_y = 0x800A9C78u;
constexpr u32 object_shape_pos_z = 0x800A9C7Cu;
constexpr u32 object_shape_rot_x = 0x800A9C80u;
constexpr u32 object_shape_rot_y = 0x800A9C84u;
constexpr u32 object_shape_rot_z = 0x800A9C88u;
constexpr u32 match_object_bones = 0x80084630u;
constexpr u32 control_histories = 0x8017DD30u;
constexpr u32 slot_bone_world_y = 0x805254B0u;
constexpr u32 slot_move_record_table = 0x805507A0u;
constexpr u32 effect_particles = 0x8014B730u;
constexpr u32 intro_layers = 0x8015C908u;
constexpr u32 arena_light_flare_bones = 0x800771D0u;
constexpr u32 stage_set_child_bone = 0x8007B7BCu;
constexpr u32 stage_set_parts_count = 0x8007B898u;
constexpr u32 stage_set_parts_default = 0x8007B8A0u;
constexpr u32 arena_effect_sets = 0x80132CC0u;
constexpr u32 arena_ring_wall_list = 0x80146BF0u;
constexpr u32 arena_rope_exit_zone_a = 0x801470E8u;
constexpr u32 arena_rope_exit_zone_b = 0x801470F0u;
constexpr u32 arena_brk_wall_slot = 0x80147214u;
constexpr u32 arena_brk_wall_value = 0x80147218u;
constexpr u32 arena_zone_aisle_default = 0x80147408u;
constexpr u32 arena_zone_plane_default = 0x80147B7Cu;
constexpr u32 arena_zone_fix0_default = 0x80147BB4u;
constexpr u32 arena_zone_fix1_default = 0x80147BC4u;
constexpr u32 arena_zone_fix2_default = 0x80147BD4u;
constexpr u32 arena_zone_fix3_default = 0x80147BE4u;
constexpr u32 arena_zone_fix4_default = 0x80147BF4u;
constexpr u32 arena_zone_fix5_default = 0x80147C04u;
constexpr u32 arena_zone_fix6_default = 0x80147C14u;
constexpr u32 arena_zone_fix7_default = 0x80147C24u;
constexpr u32 arena_rec_top_default = 0x80147E38u;
constexpr u32 arena_backstage_wall_list_b = 0x8014B704u;
constexpr u32 arena_backstage_wall_list_a = 0x8014BC8Cu;
constexpr u32 arena_broken_wall_list = 0x8014C2B8u;
constexpr u32 arena_backstage_wall_list_c = 0x8014C500u;
constexpr u32 arena_brk_zone_default = 0x8014CACCu;
constexpr u32 page_streak_widget_files = 0x80147950u;
constexpr u32 menu_row_picture_table = 0x80147F80u;
constexpr u32 scroll_list_row_step = 0x8016D8B4u;
constexpr u32 frontend_screen_bone_state = 0x80106470u;
constexpr u32 camera_special_shot_mode = 0x80158EA0u;
constexpr u32 camera_shot_height_offset = 0x8015901Cu;
constexpr u32 editor_gender_choice = 0x801502FCu;
constexpr u32 part_edit_looks_ptr = 0x80150428u;
constexpr u32 part_edit_auto_step_flag = 0x80150449u;
constexpr u32 roster_edit_photo_slot_mask = 0x801504F0u;
constexpr u32 entrance_stream_extra_flag = 0x801056ECu;
constexpr u32 title_screen_sig_addr = 0x80111158u;
constexpr u32 champ_free_mode_def = 0x8014C06Eu;
constexpr u32 champ_survival_mode_def = 0x8014C09Au;
constexpr u32 anim_stream_pause_flag = 0x800A98C0u;
constexpr u32 vi_retrace_countdown = 0x8008E740u;
constexpr u32 audio_active_mask = 0x8009FDE0u;
constexpr u32 os_timer_list_head = 0x800537E0u;
constexpr u32 bgm_song_volume_table = 0x80048180u;
constexpr u32 bgm_player_busy = 0x80048500u;
constexpr u32 bgm_current_group = 0x80048506u;
constexpr u32 bgm_track_fade_flags = 0x8004850Au;
constexpr u32 bgm_track_active_mask = 0x8004850Bu;
constexpr u32 bgm_track_handles = 0x8004850Cu;
constexpr u32 bgm_track_buffers = 0x80070CF0u;
constexpr u32 descriptor_body_colour_table = 0x8004F89Cu;
constexpr u32 descriptor_face_part_map = 0x8004FD50u;
constexpr u32 descriptor_torso_part_map = 0x8004FD70u;
constexpr u32 descriptor_body_mesh_table = 0x8004FD7Cu;
constexpr u32 descriptor_extra_part_map = 0x8004FDACu;
constexpr u32 descriptor_arm_part_map_a = 0x8004FDB4u;
constexpr u32 descriptor_arm_part_map_b = 0x8004FDB8u;
constexpr u32 descriptor_layer_part_map = 0x8004FDBCu;
constexpr u32 descriptor_leg_part_map_a = 0x8004FDC4u;
constexpr u32 descriptor_leg_part_map_b = 0x8004FDC8u;
constexpr u32 descriptor_foot_part_map = 0x8004FDD0u;
constexpr u32 descriptor_accessory_part_map = 0x8004FDD8u;
constexpr u32 rom_fmt_string = 0x8014BDC4u;
constexpr u32 rom_fmt_int = 0x8014C358u;
constexpr u32 rom_fmt_char = 0x8014C4ECu;
constexpr u32 rom_fmt_count = 0x8014D560u;
constexpr u32 rom_fmt_type = 0x8014BDBCu;
constexpr u32 rom_label_error = 0x8014C708u;
constexpr u32 rom_label_no_data = 0x8014D504u;
constexpr u32 rom_label_random = 0x8014C410u;
constexpr u32 rom_label_preview = 0x8014BD0Cu;
constexpr u32 rom_label_none = 0x8014BE10u;
constexpr u32 rom_label_decision = 0x8014C4F0u;
constexpr u32 rom_msg_overwrite_superstar = 0x8014DBE0u;
constexpr u32 rom_msg_pak_damaged = 0x8014DB40u;
constexpr u32 rom_msg_repair_failed = 0x8014DB30u;
constexpr u32 scene_overlay_flag = 0x80104C30u;
constexpr u32 intro_men = 0x8014B6B8u;
constexpr u32 mode_panel_pair_frame_texts = 0x80149078u;
constexpr u32 menu_panel_rect_table = 0x8014A6A0u;
constexpr u32 roster_edit_panel_rect = 0x8014A6C0u;
constexpr u32 vs_screen_rect_table = 0x8014A4E4u;
constexpr u32 match_hud_suppress_flags = 0x8016B9CCu;
constexpr u32 arena_venue_mode = 0x8007D79Cu;
constexpr u32 match_init_scratch = 0x8008D270u;
constexpr u32 match_camera_fade_counter = 0x80144CB0u;
constexpr u32 entrant_costumes_extra_slot = 0x800A935Au;
constexpr u32 arena_zone_b784 = 0x8014B784u;
constexpr u32 arena_zone_b804 = 0x8014B804u;
constexpr u32 arena_zone_c6d8 = 0x8014C6D8u;
constexpr u32 arena_zone_c658 = 0x8014C658u;
constexpr u32 arena_broken_wall_list_b = 0x8014B530u;
constexpr u32 arena_broken_wall_slot_b = 0x8014B5D8u;
constexpr u32 ring_rope_side_bones = 0x80084000u;
constexpr u32 scene_places = 0x8015C850u;
constexpr u32 font_table_base = 0x80045980u;
constexpr u32 arena_vs_pieces = 0x801497FCu;
constexpr u32 arena_vs_table_a = 0x80149D68u;
constexpr u32 arena_vs_table_b = 0x80149E80u;
constexpr u32 arena_close_scene_table = 0x801257B8u;
constexpr u32 nm_tab_table = 0x80149900u;
constexpr u32 nm_tab_table_end = 0x80149E00u;
constexpr u32 champ_custom_mode_def = 0x8014C084u;
constexpr u32 six_display_list_table = 0x80784CDCu;
constexpr u32 six_hand_joints = 0x804DE260u;
constexpr u32 stage_set_child_bone_next = 0x8007B7C4u;
constexpr u32 stage_set_child_bone_draw_obj = 0x8007B7D0u;
constexpr u32 announce_table_handle_table = 0x80076CF8u;
constexpr u32 announce_table_skel_table = 0x800A8980u;
constexpr u32 hand_pose_table_ptrs = 0x800484CCu;
constexpr u32 intro_layer_frame_cap = 0x8015CD8Cu;
constexpr u32 sound_bank_ready = 0x8015CD64u;
constexpr u32 deg_to_rad_factor = 0x80053760u;
constexpr u32 select_costume_color_table = 0x80147990u;
constexpr u32 menu_sound_state = 0x80158340u;
constexpr u32 menu_dialog_flag = 0x8015B694u;
constexpr u32 intro_track_state = 0x80104C38u;
constexpr u32 scene_cast_work = 0x80106740u;
constexpr u32 story_dialog_flag = 0x8014A5A8u;
constexpr u32 scene_audio_flag = 0x80156960u;
constexpr u32 announce_head_offset_x = 0x80047ED0u;
constexpr u32 announce_head_offset_y = 0x80047ED1u;
constexpr u32 announce_head_scale_x = 0x80047F54u;
constexpr u32 audio_rom_copy_buf = 0x8006A270u;
constexpr u32 media_ring_count = 0x807F33ACu;
constexpr u32 credits_picture_table = 0x8014BD8Cu;
constexpr u32 pak_note_state_table = 0x8009ED24u;
constexpr u32 menu_mode_override_16 = 0x801311BEu;
constexpr u32 match_fx_slot_flags = 0x8018A334u;
constexpr u32 reach_state_entries = 0x80186BF0u;
constexpr u32 reach_state_flags = 0x80186BF4u;
constexpr u32 reach_state_distance = 0x80186C48u;
constexpr u32 reach_state_counter = 0x80186C4Cu;
constexpr u32 limb_bone_indices = 0x80052840u;
constexpr u32 face_key_colour_slots = 0x804DED02u;
constexpr u32 menu_screen_flags = 0x8015836Cu;
constexpr u32 count_out_slot_flags = 0x8017FF80u;
constexpr u32 wall_list_by_zone_a = 0x8014D390u;
constexpr u32 wall_list_by_zone_b = 0x8014D3A0u;
constexpr u32 wall_list_by_area = 0x8014DA2Cu;
constexpr u32 floor_zone_table_by_area = 0x8014DA6Cu;
constexpr u32 part_mesh_slot_28_table = 0x8004913Cu;
constexpr u32 part_mesh_slot_a0_table = 0x80049148u;
constexpr u32 part_picture_table_lower = 0x8004D234u;
constexpr u32 part_picture_table_upper = 0x8004EE4Cu;
constexpr u32 outfit_hat_disable_flags = 0x8004FFD0u;
constexpr u32 outfit_hat_remove_flags = 0x8004FF90u;
constexpr u32 body_type_head_mesh_descs = 0x80048A78u;
constexpr u32 body_type_mesh_index_table = 0x80048AA4u;
constexpr u32 body_type_body_mesh_descs = 0x80048AD4u;
constexpr u32 arena_ring_mesh_slots = 0x800785B0u;
constexpr u32 part_picture_table_face = 0x8004FDE0u;
constexpr u32 menu_name_suffix_str = 0x80154A84u;
constexpr u32 scene_cast_work_slot_id = 0x80106746u;
constexpr u32 model_desc_default_head = 0x80052E0Cu;
constexpr u32 part_head_tex_table = 0x800490ACu;
constexpr u32 part_head_pal_table = 0x8004912Cu;
constexpr u32 part_lower_mesh_table = 0x8004CF64u;
constexpr u32 part_body_mesh_kind_table = 0x8004D4DCu;
constexpr u32 part_body_mesh_ptr_table = 0x8004D4E8u;
constexpr u32 part_body_picture_table = 0x8004D508u;
constexpr u32 part_upper_mesh_table = 0x8004EB60u;
constexpr u32 part_boots_mesh_kind_table = 0x8004F26Cu;
constexpr u32 part_boots_mesh_ptr_table = 0x8004F278u;
constexpr u32 part_boots_style_table = 0x8004F288u;
constexpr u32 part_boots_picture_table = 0x8004F2C8u;
constexpr u32 part_outfit_body_mesh_a = 0x8004F824u;
constexpr u32 part_outfit_body_mesh_b = 0x8004F85Cu;
constexpr u32 part_attire_picture_table = 0x8004FCDCu;
constexpr u32 part_upper_clip_index_table = 0x8004FE58u;
constexpr u32 part_attire_clip_flags_table = 0x8004FE68u;
constexpr u32 part_outfit_clip_flags_table = 0x8004FFB0u;
constexpr u32 title_0_holder_2 = 0x800A3EB3u;
constexpr u32 title_0_costume = 0x800A3EB4u;
constexpr u32 title_0_costume_2 = 0x800A3EB5u;
constexpr u32 entrant_costumes_prev = 0x800A9357u;
constexpr u32 entrant_difficulty_prev = 0x800A98DFu;
constexpr u32 picture_script_tables = 0x80103148u;
constexpr u32 ui_picture_file_table = 0x8012E400u;
constexpr u32 reach_step_move_ids = 0x80145118u;
constexpr u32 part_edit_hint_texts = 0x801478E4u;
constexpr u32 gb_ability_stat_0 = 0x80147A4Cu;
constexpr u32 gb_ability_stat_1 = 0x80147A4Eu;
constexpr u32 gb_ability_stat_2 = 0x80147A50u;
constexpr u32 gb_ability_stat_3 = 0x80147A52u;
constexpr u32 gb_ability_stat_4 = 0x80147A54u;
constexpr u32 gb_ability_stat_5 = 0x80147A56u;
constexpr u32 gb_ability_stat_6 = 0x80147A58u;
constexpr u32 gb_ability_stat_7 = 0x80147A5Au;
constexpr u32 belt_picture_ids = 0x801480FCu;
constexpr u32 match_mode_hover_pics = 0x80149FC8u;
constexpr u32 menu_badge_picture_table = 0x8014A60Cu;
constexpr u32 tag_icon_picture_table = 0x8014A694u;
constexpr u32 menu_icon_picture_table = 0x8014A69Cu;
constexpr u32 scene_actor_layout_x = 0x8014A6E0u;
constexpr u32 scene_actor_layout_y = 0x8014A6E2u;
constexpr u32 scene_actor_layout_z = 0x8014A6E4u;
constexpr u32 scene_actor_layout_facing = 0x8014A6E6u;
constexpr u32 variant_quads = 0x8014BE64u;
constexpr u32 object_kind_wrestler_flags = 0x8014DF80u;
constexpr u32 favorite_weapon_kinds = 0x8014E05Bu;
constexpr u32 random_weapon_kinds = 0x8014E064u;
constexpr u32 bracket_mode_cursor_start = 0x8014E20Cu;
constexpr u32 bracket_mode_cursor_x1 = 0x8014E20Du;
constexpr u32 time_limit_minutes = 0x801500C4u;
constexpr u32 screen_history_prev = 0x80158219u;
constexpr u32 menu_screen_sub_flags = 0x8015836Eu;
constexpr u32 match_object_0_holder_a = 0x8016AE18u;
constexpr u32 match_object_0_holder_b = 0x8016AE1Cu;
constexpr u32 match_object_0_climber_side_1 = 0x8016AE28u;
constexpr u32 face_key_colour_slot_1 = 0x804DED01u;
constexpr u32 face_key_colour_slot_3 = 0x804DED03u;
constexpr u32 face_key_colour_slot_4 = 0x804DED04u;
constexpr u32 face_key_colour_slot_5 = 0x804DED05u;
constexpr u32 face_key_colour_slot_6 = 0x804DED06u;
constexpr u32 face_key_colour_slot_7 = 0x804DED07u;
constexpr u32 face_key_colour_slot_8 = 0x804DED08u;
constexpr u32 face_key_colour_slot_9 = 0x804DED09u;
constexpr u32 face_key_colour_slot_a = 0x804DED0Au;
constexpr u32 face_key_colour_target_flag = 0x804DED14u;
constexpr u32 arena_list_count_a = 0x80052738u;
constexpr u32 arena_list_count_b = 0x800527CCu;
constexpr u32 match_ally_fill_record_base = 0x80098208u;
constexpr u32 pending_menu_target_screen = 0x8009FDE8u;
constexpr u32 pending_menu_screen_param_1 = 0x800A8444u;
constexpr u32 pending_menu_screen_param_2 = 0x800A87A8u;
constexpr u32 roster_selected_slot_id = 0x800BD4D6u;
constexpr u32 unlock_list_file_ids = 0x80103240u;
constexpr u32 arena_wall_zone_ptr_0 = 0x80147C40u;
constexpr u32 profile_row_button_table = 0x801487CCu;
constexpr u32 select_card_frame_x0 = 0x80149088u;
constexpr u32 select_card_frame_y0 = 0x8014908Cu;
constexpr u32 select_card_frame_x1 = 0x80149090u;
constexpr u32 select_card_frame_y1 = 0x80149094u;
constexpr u32 team_select_badge_pics = 0x80149FBCu;
constexpr u32 arena_wall_zone_ptr_1 = 0x8014B5DCu;
constexpr u32 arena_wall_zone_ptr_2 = 0x8014B61Cu;
constexpr u32 label_text_name = 0x8014BDC8u;
constexpr u32 label_text_short_name = 0x8014BDD0u;
constexpr u32 label_text_alias = 0x8014BDDCu;
constexpr u32 multi_play_mode_defs = 0x8014BEE0u;
constexpr u32 champ_womens_def = 0x8014C058u;
constexpr u32 arena_wall_list_slot_0 = 0x8014C39Cu;
constexpr u32 arena_wall_list_slot_1 = 0x8014C3A0u;
constexpr u32 arena_wall_list_slot_2 = 0x8014C3A4u;
constexpr u32 arena_wall_list_slot_3 = 0x8014C3A8u;
constexpr u32 arena_wall_list_slot_4 = 0x8014C3ACu;
constexpr u32 arena_wall_list_slot_5 = 0x8014C3B0u;
constexpr u32 fmt_page_counter = 0x8014C9D0u;
constexpr u32 arena_wall_zone_ptr_3 = 0x8014CB94u;
constexpr u32 arena_wall_zone_ptr_4 = 0x8014CBD0u;
constexpr u32 fmt_swap_slot_title = 0x8014CCD4u;
constexpr u32 fmt_swap_slot_name = 0x8014CCDCu;
constexpr u32 fmt_remaining_count = 0x8014CD74u;
constexpr u32 fmt_single_char = 0x8014CDA4u;
constexpr u32 moveset_derived_table = 0x8014DD34u;
constexpr u32 editor_prev_hint_part = 0x801502F4u;
constexpr u32 roster_page_header_text = 0x80154BE4u;
constexpr u32 stable_select_page_index = 0x8016D9E4u;
constexpr u32 cpu_same_plan_timers = 0x8018A130u;
constexpr u32 announce_slot_id_a = 0x80076264u;
constexpr u32 announce_slot_id_b = 0x80076270u;
constexpr u32 announce_slot_costume_byte = 0x8007626Cu;
constexpr u32 announce_slot_costume_word = 0x80070D12u;
constexpr u32 announce_slot_active_flag = 0x80076260u;
constexpr u32 announce_slot_state = 0x80069F20u;
constexpr u32 announce_slot_class = 0x8006A268u;
constexpr u32 announce_bone_order = 0x80047EF8u;
constexpr u32 announce_bone_parent = 0x80047F0Cu;
constexpr u32 announce_bone_part_flag = 0x80047F40u;
constexpr u32 announce_head_scale_y = 0x80047F68u;
constexpr u32 announce_head_scale_z = 0x80047F7Cu;
constexpr u32 announce_bone_offset_x_ptrs = 0x80047FE0u;
constexpr u32 announce_bone_offset_y = 0x80047FB8u;
constexpr u32 announce_bone_offset_z = 0x80047FCCu;
constexpr u32 arena_screen_bone_0 = 0x80077FACu;
constexpr u32 arena_screen_mesh_0 = 0x8007BCB8u;
constexpr u32 arena_screen_verts_0 = 0x8007BCB4u;
constexpr u32 arena_screen_bone_1 = 0x80078088u;
constexpr u32 arena_screen_mesh_1 = 0x8007BFC8u;
constexpr u32 arena_screen_verts_1 = 0x8007BFC4u;
constexpr u32 arena_screen_bone_2 = 0x80078164u;
constexpr u32 arena_screen_mesh_2 = 0x8007BBB0u;
constexpr u32 arena_screen_verts_2 = 0x8007BBACu;
constexpr u32 arena_screen_mesh_4 = 0x8007C0A0u;
constexpr u32 arena_screen_mesh_5 = 0x8007C1E0u;
constexpr u32 arena_screen_mesh_6 = 0x8007C590u;
constexpr u32 arena_screen_mesh_7 = 0x8007CE90u;
constexpr u32 arena_rope_uv_table = 0x80052850u;
constexpr u32 stage_set_root_child_ptr = 0x8007B6E4u;
constexpr u32 hand_bone_side_table = 0x800484DCu;
constexpr u32 hand_pose_mesh_base_alt = 0x80076A50u;
constexpr u32 hand_type_by_slot_table = 0x80048470u;
constexpr u32 hand_pose_mesh_base_std = 0x800768D0u;

// === Supplementary Addresses: ROM text, labels and tuning constants ===
//     menu and pak message strings, format strings, row labels, named f64 tuning values (not address-sorted)
constexpr u32 text_empty = 0x8014CC28u;
constexpr u32 text_data_pct_d = 0x8014CC30u;
constexpr u32 menu_camera_extra0 = 0x801044CCu;
constexpr u32 menu_camera_extra1 = 0x801044D0u;
constexpr u32 text_item = 0x8014D440u;
constexpr u32 text_x_pct_d = 0x8014D448u;
constexpr u32 text_hello_can_i_help_you_sir = 0x8014D450u;
constexpr u32 text_all_items_at_pct2d_pct = 0x8014D46Cu;
constexpr u32 text_match = 0x80149924u;
constexpr u32 text_order = 0x80149A28u;
constexpr u32 text_match2 = 0x80149B60u;
constexpr u32 text_match3 = 0x80149BFCu;
constexpr u32 text_arena = 0x80149D00u;
constexpr u32 text_body = 0x8014BE38u;
constexpr u32 text_head = 0x8014BE40u;
constexpr u32 text_offensive_strength = 0x8014C32Cu;
constexpr u32 text_arms = 0x8014C340u;
constexpr u32 text_legs = 0x8014C348u;
constexpr u32 text_flying = 0x8014C350u;
constexpr u32 text_defensive_strength = 0x8014C35Cu;
constexpr u32 text_remaining_points = 0x8014C370u;
constexpr u32 text_up_down = 0x8014C384u;
constexpr u32 text_cancel = 0x8014C4FCu;
constexpr u32 rumble_pak_pfs = 0x80063398u;
constexpr u32 front_end_clear_flag = 0x80106498u;
constexpr u32 text_error2 = 0x8014CA50u;
constexpr u32 text8_9_type = 0x80154AC8u;
constexpr u32 text_a_new_note_now = 0x8014D668u;
constexpr u32 text_abcdefghijklmnopqrstuvwxyz = 0x8014C504u;
constexpr u32 text_accessing_again = 0x8014D8F8u;
constexpr u32 text_accessing_again2 = 0x8014DA40u;
constexpr u32 text_an_unsupported_device = 0x8014D6A4u;
constexpr u32 text_and1_note_to_save = 0x8014D63Cu;
constexpr u32 text_and_try_again = 0x8014D8D8u;
constexpr u32 text_are_you_sure = 0x8014DA50u;
constexpr u32 text_brightness = 0x8014C814u;
constexpr u32 text_cartridge_is_abnormal = 0x8014D92Cu;
constexpr u32 text_controller_pak_detected = 0x8014D5E4u;
constexpr u32 text_controller_pak_is = 0x8014D678u;
constexpr u32 text_controller_pak_is_corrupt = 0x8014D75Cu;
constexpr u32 text_controller_pak_is_full = 0x8014D72Cu;
constexpr u32 text_controller_pak_to_save = 0x8014D714u;
constexpr u32 text_controller_transfer_pak_being = 0x8014DA04u;
constexpr u32 text_data_may_be_lost = 0x8014D6E8u;
constexpr u32 text_disconnected_during_access = 0x8014DA24u;
constexpr u32 text_do_you_want_to_overwrite = 0x8014DB60u;
constexpr u32 text_do_you_wish_to_create = 0x8014D650u;
constexpr u32 text_due_to_possibility_of_the = 0x8014D9E8u;
constexpr u32 text_game_cannot_be_saved = 0x8014D744u;
constexpr u32 text_if_you_want_to_overwrite_it = 0x8014DAD4u;
constexpr u32 text_in_a_championship_mode = 0x8014DAA0u;
constexpr u32 text_inserted_again = 0x8014D8E8u;
constexpr u32 text_inserted_properly = 0x8014D848u;
constexpr u32 text_into_the_controller = 0x8014D7DCu;
constexpr u32 text_into_the_transfer_pak = 0x8014D97Cu;
constexpr u32 text_is_attached = 0x8014D6BCu;
constexpr u32 text_no_controller_pak_detected = 0x8014D5C8u;
constexpr u32 text_no_mercy_gbc_is_not_plugged = 0x8014D9C8u;
constexpr u32 text_no_mercy_gbc_is_plugged = 0x8014DBC4u;
constexpr u32 text_no_mercy_requires35_pages = 0x8014D61Cu;
constexpr u32 text_no_no_mercy_note_found = 0x8014D600u;
constexpr u32 text_not_enough_pages_on_the = 0x8014D6FCu;
constexpr u32 text_or_start_another_cource = 0x8014DB14u;
constexpr u32 text_physically_damaged_or = 0x8014D68Cu;
constexpr u32 text_please_finish_your_gbc_course = 0x8014DAF4u;
constexpr u32 text_please_insert_a_controller_pak = 0x8014D790u;
constexpr u32 text_please_insert_the_gameboy = 0x8014D944u;
constexpr u32 text_please_insert_the_transfer_pak = 0x8014D7BCu;
constexpr u32 text_please_re_insert_the = 0x8014D85Cu;
constexpr u32 text_please_re_insert_the_cartridge = 0x8014D8B8u;
constexpr u32 text_removed_during_access = 0x8014D8A0u;
constexpr u32 text_rumble_pak_detected = 0x8014D778u;
constexpr u32 text_so_it_can_not_be_overwrote = 0x8014DAB8u;
constexpr u32 text_the_connection_of_the_gameboy = 0x8014D90Cu;
constexpr u32 text_the_existing_file = 0x8014DB7Cu;
constexpr u32 text_the_gameboy_cartridge_was = 0x8014D884u;
constexpr u32 text_the_gameboy_version_of = 0x8014D9B0u;
constexpr u32 text_the_transfer_pak_in_not = 0x8014D830u;
constexpr u32 text_the_transfer_pak_inserted = 0x8014D814u;
constexpr u32 text_there_is_something_other_than = 0x8014D7F4u;
constexpr u32 text_this_superstar_is_being_used = 0x8014DA80u;
constexpr u32 text_to_save = 0x8014D7B0u;
constexpr u32 text_transfer_pak = 0x8014D874u;
constexpr u32 text_version_of_no_mercy_gbc = 0x8014D960u;
constexpr u32 text_versionof_no_mercy_gbc = 0x8014D994u;
constexpr u32 text_would_you_like_to_repair = 0x8014D6CCu;
constexpr u32 text_you_want_to_delete_the_file = 0x8014DA60u;
constexpr u32 text_change_superstar_gender = 0x8014C910u;
constexpr u32 text_chris_jericho = 0x8012EB61u;
constexpr u32 text_decide_change_gender = 0x8014C96Cu;
constexpr u32 text_options_previously_made = 0x8014C94Cu;
constexpr u32 text_would_you_like_to = 0x8014C8FCu;
constexpr u32 text_wwf_wm_the_rock = 0x801032D4u;
constexpr u32 text_you_will_have_to_reselect = 0x8014C92Cu;
constexpr u32 word80155660 = 0x80155660u;
constexpr u32 table80069798 = 0x80069798u;
constexpr u32 effect_start_dl = 0x80131398u;
constexpr u32 upper_name_box_buf = 0x801531B0u;
constexpr u32 shift64_or128_flag = 0x80090B90u;
constexpr u32 text_chapter = 0x80103804u;
constexpr u32 text4_with = 0x80125864u;
constexpr u32 moves_page_entry_bytes = 0x800F65A8u;
constexpr u32 text_no_mercy = 0x8012ED5Cu;
constexpr u32 choice_move_byte_table = 0x800F7F94u;
constexpr u32 caw_profile_label_0 = 0x8014C3E8u;
constexpr u32 caw_profile_label_1 = 0x8014C3F0u;
constexpr u32 caw_profile_label_2 = 0x8014C3F8u;
constexpr u32 caw_profile_label_3 = 0x8014C400u;
constexpr u32 caw_profile_label_4 = 0x8014C418u;
constexpr u32 caw_profile_label_5 = 0x8014C41Cu;
constexpr u32 caw_profile_label_6 = 0x8014C420u;
constexpr u32 match_card_layout_b = 0x8014E4B0u;
constexpr u32 match_card_layout_c = 0x8014E4CCu;
constexpr u32 match_card_layout_a = 0x8014E4A8u;
constexpr u32 profile_label_height = 0x8014BDE4u;
constexpr u32 profile_label_weight = 0x8014BDECu;
constexpr u32 profile_label_music = 0x8014BDF4u;
constexpr u32 profile_label_titan = 0x8014BDFCu;
constexpr u32 title_save_bit_width_1 = 0x800F5E49u;
constexpr u32 title_save_bit_width_2 = 0x800F5E4Au;
constexpr u32 title_save_bit_width_3 = 0x800F5E4Bu;
constexpr u32 title_save_bit_width_4 = 0x800F5E4Cu;
constexpr u32 editor_cursor_reset_word = 0x801581D8u;
constexpr u32 fmt_slot_number_label = 0x8014D5B8u;
constexpr u32 stable_name_entry_prompt_a = 0x8014C9C4u;
constexpr u32 arena_dive_zone_override_a = 0x8014CFE4u;
constexpr u32 arena_dive_zone_override_b = 0x8014D064u;
constexpr u32 dive_contact_offset_table = 0x80146790u;
constexpr u32 stable_name_entry_prompt_b = 0x8014CC1Cu;
constexpr u32 fmt_title_card_header = 0x8014CC54u;
constexpr u32 f64_center_y_offset = 0x80151058u;
constexpr u32 f64_wall_pad_margin = 0x80151060u;
constexpr u32 f64_wall_half_extent = 0x80151068u;
constexpr u32 menu_screen_rows_ptr_a = 0x8015A324u;
constexpr u32 menu_screen_rows_ptr_b = 0x8015A45Cu;
constexpr u32 menu_screen_cursor_a = 0x8015A314u;
constexpr u32 menu_screen_cursor_b = 0x8015A44Cu;
constexpr u32 f64_seg_start_y_offset_a = 0x80151080u;
constexpr u32 f64_seg_start_y_offset_b = 0x80151088u;
constexpr u32 wall_zone_slot_ptr_0 = 0x8014762Cu;
constexpr u32 wall_zone_default_0 = 0x801475A0u;
constexpr u32 wall_zone_slot_ptr_1 = 0x8014765Cu;
constexpr u32 wall_zone_slot_ptr_2 = 0x8014774Cu;
constexpr u32 wall_zone_default_2 = 0x801476C0u;
constexpr u32 wall_zone_slot_ptr_3 = 0x8014777Cu;
constexpr u32 arena_active_wall_root_ptr = 0x80147A48u;
constexpr u32 f64_dive_table_base_y = 0x80151A30u;
constexpr u32 f64_dive_table_target_h = 0x80151A38u;
constexpr u32 f64_wall_push_damp = 0x80151D90u;
constexpr u32 f64_match_half_scale = 0x80055DD0u;
constexpr u32 match_tick_callback_ptr = 0x8008D278u;
constexpr u32 match_tick_callback_fn = 0x80027FD0u;
constexpr u32 match_scratch_buffer_ptr = 0x8008D274u;
constexpr u32 hud_message_ring_out = 0x80144AF4u;
constexpr u32 f64_cam_lerp_factor = 0x8014E258u;
constexpr u32 taunt_anim_id_table = 0x80145F18u;
constexpr u32 f64_match_pos_bound = 0x80150B50u;
constexpr u32 f64_match_neg_bound = 0x80150B58u;
constexpr u32 f64_fx_phase_scale = 0x80133848u;
constexpr u32 f64_fx_scale_factor_a = 0x80133850u;
constexpr u32 f64_fx_scale_factor_b = 0x80133858u;
constexpr u32 match_effect_records_base = 0x801506A4u;
constexpr u32 f64_fx_pulse_scale = 0x80133888u;
constexpr u32 f64_fx_rot_step = 0x80133890u;
constexpr u32 f64_fx_rot_to_rad = 0x80133898u;
constexpr u32 f64_fx_cos_scale = 0x801338A0u;
constexpr u32 f64_fx_cos_bias = 0x801338A8u;
constexpr u32 entrant_extra_flag_byte = 0x800A935Bu;
constexpr u32 sim_match_stat_c_table = 0x8009FE38u;
constexpr u32 sim_match_stat_b_table = 0x8009FE18u;
constexpr u32 sim_match_stat_a_table = 0x8009FDF8u;
constexpr u32 f64_ui_count_bias = 0x80055800u;
constexpr u32 f64_ui_unit_one = 0x80055808u;
constexpr u32 unit_suffix_st = 0x80055B08u;
constexpr u32 unit_suffix_th = 0x80055B00u;
constexpr u32 unit_suffix_nd = 0x80055B18u;
constexpr u32 unit_suffix_rd = 0x80055B14u;
constexpr u32 unit_suffix_alt_a = 0x80055B1Cu;
constexpr u32 unit_suffix_alt_b = 0x80055B0Cu;
constexpr u32 f64_ui_half_pixel = 0x80055B80u;
constexpr u32 f64_lookat_inv_fwd_a = 0x80056350u;
constexpr u32 f64_lookat_one_hi_a = 0x80056358u;
constexpr u32 f64_lookat_one_lo_a = 0x8005635Cu;
constexpr u32 f64_lookat_inv_fwd_b = 0x80056360u;
constexpr u32 f64_lookat_one_hi_b = 0x80056368u;
constexpr u32 f64_lookat_one_lo_b = 0x8005636Cu;
constexpr u32 styled_text_color_1 = 0x8014DDA4u;
constexpr u32 styled_text_color_2 = 0x8014DDA8u;
constexpr u32 styled_text_color_3 = 0x8014DDACu;
constexpr u32 menu_effect_callback_addr = 0x8011C328u;
constexpr u32 mode_label_0 = 0x8014BEF0u;
constexpr u32 mode_label_1 = 0x8014BEFCu;
constexpr u32 mode_label_2 = 0x8014BF08u;
constexpr u32 mode_label_3 = 0x8014BF10u;
constexpr u32 mode_label_4 = 0x8014BF18u;
constexpr u32 mode_label_5 = 0x8014BF24u;
constexpr u32 mode_label_6 = 0x8014BF30u;
constexpr u32 mode_label_7 = 0x8014BF38u;
constexpr u32 mode_label_8 = 0x8014BF44u;
constexpr u32 mode_label_9 = 0x8014BF4Cu;
constexpr u32 overlay_desc_common = 0x80052DA0u;
constexpr u32 overlay_desc_match = 0x80052DC4u;
constexpr u32 overlay_desc_menu = 0x80052DE8u;
constexpr u32 overlay_desc_editor = 0x80052E30u;
constexpr u32 edit_row_label_2 = 0x8014BE48u;
constexpr u32 edit_row_label_3 = 0x8014BE50u;
constexpr u32 edit_row_label_4 = 0x8014BE58u;
constexpr u32 edit_row_label_5 = 0x8014BE70u;
constexpr u32 edit_row_label_6 = 0x8014BE7Cu;
constexpr u32 edit_row_label_7 = 0x8014BE88u;
constexpr u32 edit_row_label_8 = 0x8014BE9Cu;
constexpr u32 edit_row_label_9 = 0x8014BEA4u;
constexpr u32 edit_row_label_10 = 0x8014BEB0u;
constexpr u32 edit_row_label_11 = 0x8014BEBCu;
constexpr u32 edit_row_label_12 = 0x8014BEC8u;
constexpr u32 edit_row_label_13 = 0x8014BED0u;
constexpr u32 fmt_pak_slot_header = 0x8014CCE0u;
constexpr u32 fmt_pak_slot_empty = 0x8014CCECu;
constexpr u32 pak_swap_button_label = 0x8014CCF4u;
constexpr u32 pak_menu_title_label = 0x8014D4E8u;
constexpr u32 pak_col_a_label = 0x8014D4F8u;
constexpr u32 pak_col_b_label = 0x8014D50Cu;
constexpr u32 pak_action_label_0 = 0x8014D51Cu;
constexpr u32 pak_action_label_1 = 0x8014D524u;
constexpr u32 pak_action_label_2 = 0x8014D52Cu;
constexpr u32 pak_action_label_3 = 0x8014D534u;
constexpr u32 pak_action_label_4 = 0x8014D53Cu;
constexpr u32 pak_transfer_title_label = 0x8014D548u;
constexpr u32 pak_transfer_left_label = 0x8014D550u;
constexpr u32 pak_transfer_right_label = 0x8014D568u;
constexpr u32 pak_transfer_opt_0 = 0x8014D574u;
constexpr u32 pak_transfer_opt_1 = 0x8014D57Cu;
constexpr u32 pak_transfer_opt_2 = 0x8014D58Cu;
constexpr u32 slot_place_clear_table = 0x8017C880u;
constexpr u32 rule_label_ko = 0x8014E1CCu;
constexpr u32 set_meshes = 0x800507FCu;
constexpr u32 set_pals = 0x80050824u;
constexpr u32 set_count = 0x8005084Cu;
constexpr u32 pg_backdrop = 0x80148E08u;
constexpr u32 pg_defs = 0x8014C10Cu;
constexpr u32 aud_dma_off = 0x80098954u;
constexpr u32 st_rumbles = 0x800F8CB0u;
constexpr u32 menu_dl_base = 0x807C4000u;
constexpr u32 flight_badmtx = 0x807F206Cu;
constexpr u32 nm_slot_wrestler = 0x800D7968u;
constexpr u32 hd_stubs = 0x806CC000u;
constexpr u32 sig_intro_addr = 0x80106AB0u;
constexpr u32 nm_legal_page = 0x801BB7F0u;
constexpr u32 flight = 0x807F2000u;
constexpr u32 champ_tag_def = 0x8014BFEAu;
constexpr u32 champ_world_def = 0x8014BFD4u;
constexpr u32 champ_hardcore_def = 0x8014C02Cu;
constexpr u32 qa_state = 0x807F3000u;
constexpr u32 np_defs_rom = 0x8014CCA0u;
constexpr u32 nm_entrances = 0x800F50D0u;
constexpr u32 vid_num = 0x80133C24u;
constexpr u32 match_defs = 0x8014CAA4u;
constexpr u32 text_pct_d_pct_d = 0x8014CA18u;
constexpr u32 vi_contexts = 0x80054B90u;
constexpr u32 text_req_extra_6154 = 0x80106154u;
constexpr u32 text_req_extra_6514 = 0x80106514u;
constexpr u32 used_camera_shots_extra = 0x80133B90u;
constexpr u32 text_pct_dlbs = 0x8014CA40u;
constexpr u32 empty_box_addr = 0x800459A0u;
constexpr u32 roster_table = 0x80047124u;
constexpr u32 page_lists = 0x80047784u;
constexpr u32 mu_fixed = 0x8014DCE0u;
constexpr u32 mu_bits16 = 0x8014DE2Cu;
constexpr u32 mu_bits32 = 0x8014DEB4u;
constexpr u32 kres6lose = 0x80194334u;
constexpr u32 nm_vi_count = 0x80045770u;
constexpr u32 nodes = 0x800F8FA4u;
constexpr u32 nm_cull_k = 0x80055828u;
constexpr u32 tron_frame = 0x806E8100u;
constexpr u32 tron_frame_b = 0x806EA000u;
constexpr u32 panel_copy = 0x806B9000u;
constexpr u32 hc_vport = 0x806B8000u;
constexpr u32 vid_dl = 0x806BC000u;
constexpr u32 sel_model_wait = 0x8015B1ACu;

// === Boot / OS: boot values and thread entry points ===
//     boot parameters and the addresses of scheduler, graphics, game and audio thread / filter routines
constexpr u32 os_rom_base = 0x80000308u;
constexpr u32 os_reset_type = 0x8000030Cu;
constexpr u32 rdram_min = 0x80000400u;
constexpr u32 fn_sched_event_thread = 0x80000E3Cu;
constexpr u32 fn_sched_audio_thread = 0x80000F98u;
constexpr u32 fn_sched_gfx_thread = 0x800010F4u;
constexpr u32 fn_graphics_main_thread = 0x80003138u;
constexpr u32 fn_main_game_thread = 0x80026888u;
constexpr u32 fn_aud_dma_callback_a = 0x8002B0B4u;
constexpr u32 fn_aud_dma_callback_b = 0x8002B0C0u;
constexpr u32 fn_audio_manager_thread = 0x8002B5B8u;
constexpr u32 fn_n_al_syn_set_param = 0x8002B9B0u;
constexpr u32 fn_n_al_syn_pull_param = 0x8002D240u;
constexpr u32 fn_al_load_pull = 0x80031120u;
constexpr u32 fn_al_load_pull_raw = 0x80031564u;
constexpr u32 fn_al_load_param = 0x80031900u;
constexpr u32 fn_al_aux_bus_pull = 0x80031C30u;
constexpr u32 fn_al_aux_bus_param = 0x80031D0Cu;
constexpr u32 fn_al_envmixer_pull = 0x80031D40u;
constexpr u32 fn_al_envmixer_param = 0x80032240u;
constexpr u32 fn_al_main_bus_pull = 0x80032A10u;
constexpr u32 fn_al_main_bus_param = 0x80032B50u;
constexpr u32 fn_al_resample_pull = 0x80032B80u;
constexpr u32 fn_al_resample_param = 0x80032D6Cu;
constexpr u32 fn_al_fx_pull = 0x80032E30u;
constexpr u32 fn_al_fx_param_init = 0x800331A4u;
constexpr u32 fn_al_fx_param = 0x800331B8u;
constexpr u32 fn_al_save_pull = 0x800339D0u;
constexpr u32 fn_al_save_param = 0x80033A78u;
constexpr u32 fn_printf_put_char = 0x80036B28u;

// === Supplementary Addresses: later additions ===
//     stock parts tables, OS queues, story and menu tables, arena wall targets, labels; sorted by address
constexpr u32 roster_page_name_ids = 0x8004709Cu;
constexpr u32 skel_texture_slot_order = 0x80048020u;
constexpr u32 media_song_table_stock = 0x800480D8u;
constexpr u32 media_song_group_ptrs = 0x80048230u;
constexpr u32 parts_param_files_stock = 0x800496E4u;
constexpr u32 parts_param_kind_stock = 0x80049804u;
constexpr u32 parts_lower_kind_stock = 0x8004CF98u;
constexpr u32 parts_lower_desc_stock = 0x8004D018u;
constexpr u32 parts_face_tex_stock = 0x8004D254u;
constexpr u32 parts_face_b1_stock = 0x8004D354u;
constexpr u32 parts_face_b2_stock = 0x8004D3CCu;
constexpr u32 parts_fh_tex_stock = 0x8004D528u;
constexpr u32 parts_fh_b_stock = 0x8004D568u;
constexpr u32 parts_upper_kind_stock = 0x8004EB98u;
constexpr u32 parts_upper_desc_stock = 0x8004EC18u;
constexpr u32 parts_mask_desc_stock = 0x8004EF84u;
constexpr u32 parts_mask_b_stock = 0x8004F004u;
constexpr u32 parts_lower_body_mesh_ptrs = 0x8004FD40u;
constexpr u32 parts_upper_body_mesh_ptrs = 0x8004FD64u;
constexpr u32 parts_body_mesh_ptrs = 0x8004FDA4u;
constexpr u32 skel_face_pal_group_table = 0x8004FDC0u;
constexpr u32 parts_boots_mesh_ptrs = 0x8004FDCCu;
constexpr u32 skel_face_layer_order_table = 0x8004FDF8u;
constexpr u32 parts_attire_clip_table = 0x8004FE78u;
constexpr u32 parts_face_tv_stock = 0x8004FE8Cu;
constexpr u32 parts_lower_fem_stock = 0x8004FFAAu;
constexpr u32 arena_raw_anim_list_0 = 0x800526FCu;
constexpr u32 arena_raw_anim_list_1 = 0x80052790u;
constexpr u32 arena_raw_anim_rate = 0x80052828u;
constexpr u32 audio_mgr_prev_slot = 0x80053150u;
constexpr u32 os_run_queue_head = 0x800537C8u;
constexpr u32 printf_hex_digits_lower = 0x80054CF0u;
constexpr u32 printf_hex_digits_upper = 0x80054D04u;
constexpr u32 audio_mgr_heap_tag = 0x80054D20u;
constexpr u32 f64_skel_vis_y_min = 0x80055C50u;
constexpr u32 f64_skel_vis_z_max = 0x80055C58u;
constexpr u32 f64_skel_vis_x_max = 0x80055C60u;
constexpr u32 f64_skel_vis_z_near = 0x80055C68u;
constexpr u32 pi_mgr_cmd_queue = 0x800570E0u;
constexpr u32 rom_dma_req_priority = 0x800570FAu;
constexpr u32 rom_dma_req_dst = 0x80057100u;
constexpr u32 rom_dma_req_src = 0x80057104u;
constexpr u32 rom_dma_req_len = 0x80057108u;
constexpr u32 pi_boot_flag = 0x8005711Cu;
constexpr u32 main_sched_stack_top = 0x80059410u;
constexpr u32 face_key_colour_target_alt = 0x800771C8u;
constexpr u32 tron_anim_node_0 = 0x800836D8u;
constexpr u32 tron_anim_frames_0 = 0x800837B8u;
constexpr u32 tron_anim_node_1 = 0x80083B78u;
constexpr u32 tron_anim_frames_1 = 0x80083C58u;
constexpr u32 font_load_state_flag = 0x8009EDD0u;
constexpr u32 bracket_row_alpha_mirror = 0x800A1104u;
constexpr u32 winner_song_id_table = 0x800A4034u;
constexpr u32 story_card_skip_flag = 0x800A9444u;
constexpr u32 os_event_state_table = 0x800A9848u;
constexpr u32 hundred_opponent_clear_buf = 0x800A9944u;
constexpr u32 hundred_entrant_shift_base = 0x800BD4CEu;
constexpr u32 rumble_field_exclude_id = 0x800BD4D2u;
constexpr u32 hundred_milestone_ids = 0x800BD4F8u;
constexpr u32 overlay_e_vram = 0x800D9960u;
constexpr u32 story_card_text_entries = 0x800F3938u;
constexpr u32 preset_unpack_width_a = 0x800F5E39u;
constexpr u32 preset_unpack_width_b = 0x800F5E3Au;
constexpr u32 row_kind_7b_flag_table = 0x800F612Fu;
constexpr u32 scene_actor_pool_start = 0x800F6354u;
constexpr u32 story_branch_cond_table = 0x800F8DC4u;
constexpr u32 story_championship_end = 0x800F8EA8u;
constexpr u32 price_fmt_prefix_str = 0x80103284u;
constexpr u32 price_fmt_suffix_str = 0x80103288u;
constexpr u32 story_match_role_arg_0 = 0x80103664u;
constexpr u32 story_match_role_arg_1 = 0x80103668u;
constexpr u32 story_match_role_arg_2 = 0x8010366Cu;
constexpr u32 scene_front_layer_flag = 0x801056A0u;
constexpr u32 overlay_c_vram = 0x80106760u;
constexpr u32 fn_row_builder_weapon = 0x80114D54u;
constexpr u32 fn_row_builder_music = 0x8011556Cu;
constexpr u32 fn_row_builder_video = 0x80115668u;
constexpr u32 entrance_stage_phase_mode = 0x80125828u;
constexpr u32 story_scene_text_entries = 0x80125CC4u;
constexpr u32 story_scene_text_fallback = 0x80125CF4u;
constexpr u32 fn_row_builder_move_slots = 0x80126D88u;
constexpr u32 fn_row_builder_move_choice = 0x80128274u;
constexpr u32 entrance_path_points_table = 0x8012DEC0u;
constexpr u32 fn_row_builder_mall_cat = 0x801309B4u;
constexpr u32 intro_layer_entry_ids = 0x801311B4u;
constexpr u32 f64_intro_wave1_freq = 0x80133750u;
constexpr u32 f64_intro_wave1_amp = 0x80133758u;
constexpr u32 f64_intro_wave2_freq = 0x80133760u;
constexpr u32 f64_intro_wave2_amp = 0x80133768u;
constexpr u32 f64_intro_wave2_bias = 0x80133770u;
constexpr u32 hud_message_near_fall = 0x801448E4u;
constexpr u32 special_shot_rand_offsets = 0x80144CC8u;
constexpr u32 arena_wall_flag_word = 0x80147120u;
constexpr u32 move_slots_page_reset_flag = 0x801479D9u;
constexpr u32 arena_brk_zone_target = 0x80147E74u;
constexpr u32 menu_right_page_table = 0x80147F44u;
constexpr u32 menu_left_page_table = 0x80147F50u;
constexpr u32 story_hud_photo_rect_x = 0x8014907Cu;
constexpr u32 story_hud_photo_rect_y = 0x80149080u;
constexpr u32 story_hud_photo_rect_z = 0x80149084u;
constexpr u32 header_pic_rect_y_a = 0x8014A5DCu;
constexpr u32 header_pic_rect_tbl_a = 0x8014A5E8u;
constexpr u32 header_pic_rect_y_c = 0x8014A5ECu;
constexpr u32 header_pic_rect_tbl_c = 0x8014A5F8u;
constexpr u32 header_pic_rect_y_b = 0x8014A5FCu;
constexpr u32 header_pic_rect_tbl_b = 0x8014A608u;
constexpr u32 menu_actor_cam_preset_end = 0x8014A7C8u;
constexpr u32 arena_broken_wall_target_b = 0x8014B470u;
constexpr u32 arena_wall_zone_target_1 = 0x8014B500u;
constexpr u32 arena_wall_zone_target_3 = 0x8014B88Cu;
constexpr u32 bracket_plate_rect_ptr = 0x8014BBD4u;
constexpr u32 page_frame_label_a = 0x8014BD00u;
constexpr u32 page_frame_label_b = 0x8014BD14u;
constexpr u32 page_frame_label_c = 0x8014BD1Cu;
constexpr u32 editor_top_param_0 = 0x8014BD54u;
constexpr u32 editor_top_param_1 = 0x8014BD58u;
constexpr u32 editor_top_param_2 = 0x8014BD5Cu;
constexpr u32 fighting_style_base_x = 0x8014BFE0u;
constexpr u32 arena_wall_list_target_2 = 0x8014C078u;
constexpr u32 arena_wall_list_target_3 = 0x8014C108u;
constexpr u32 arena_wall_list_target_4 = 0x8014C138u;
constexpr u32 height_weight_label_5 = 0x8014C14Cu;
constexpr u32 arena_wall_list_target_5 = 0x8014C1C8u;
constexpr u32 arena_wall_list_target_0 = 0x8014C1F8u;
constexpr u32 arena_wall_list_target_1 = 0x8014C288u;
constexpr u32 name_entry_source_end = 0x8014C554u;
constexpr u32 height_weight_label_0 = 0x8014C564u;
constexpr u32 height_weight_label_1 = 0x8014C56Cu;
constexpr u32 height_weight_label_2 = 0x8014C574u;
constexpr u32 height_weight_label_3 = 0x8014C580u;
constexpr u32 arena_wall_zone_target_4 = 0x8014C588u;
constexpr u32 height_weight_label_4 = 0x8014C58Cu;
constexpr u32 height_weight_label_6 = 0x8014C598u;
constexpr u32 superstar_select_hint_str = 0x8014CBE0u;
constexpr u32 select_info_costume_fmt = 0x8014CC60u;
constexpr u32 move_slots_hint_label = 0x8014CD68u;
constexpr u32 move_fav_symbol_fmt = 0x8014CD78u;
constexpr u32 move_rating_grades_str = 0x8014CD7Cu;
constexpr u32 move_rating_marks_y = 0x8014CD9Cu;
constexpr u32 move_rating_marks_z = 0x8014CDA0u;
constexpr u32 mall_confirm_prompt_a = 0x8014D48Cu;
constexpr u32 mall_confirm_prompt_b = 0x8014D4A0u;
constexpr u32 mall_confirm_prompt_c = 0x8014D4BCu;
constexpr u32 money_digit_glyph_table = 0x8014D4CCu;
constexpr u32 walk_file_limit_table = 0x8014DB28u;
constexpr u32 f64_count_out_fade_step = 0x8014E198u;
constexpr u32 f64_contact_prop_y_bias = 0x8014E820u;
constexpr u32 f64_contact_dist_limit = 0x8014E828u;
constexpr u32 weapon_saved_looks_3a = 0x80150409u;
constexpr u32 weapon_saved_looks_3b = 0x8015040Au;
constexpr u32 costume_copy_widget_id = 0x801504F8u;
constexpr u32 moves_subcat_entered_flag = 0x8015066Cu;
constexpr u32 hundred_milestone_entries = 0x80150786u;
constexpr u32 f64_wall_ray_y_offset_a = 0x80151090u;
constexpr u32 f64_wall_ray_y_offset_b = 0x80151098u;
constexpr u32 effect_seg_width_ref = 0x801511C0u;
constexpr u32 run_match_reset_short = 0x80151EE4u;
constexpr u32 name_boxes_reset_short = 0x80153190u;
constexpr u32 place_suffix_str_a = 0x80154A78u;
constexpr u32 place_suffix_str_c = 0x80154A7Cu;
constexpr u32 place_suffix_str_b = 0x80154A80u;
constexpr u32 story_hud_photo_caption = 0x80154B0Cu;
constexpr u32 surv_result_label_0 = 0x80154BD4u;
constexpr u32 surv_result_label_1 = 0x80154BDCu;
constexpr u32 surv_result_label_2 = 0x80154BE8u;
constexpr u32 surv_result_label_3 = 0x80154BF0u;
constexpr u32 surv_result_label_4 = 0x80154BFCu;
constexpr u32 surv_result_label_5 = 0x80154C04u;
constexpr u32 surv_result_label_6 = 0x80154C0Cu;
constexpr u32 f64_menu_actor_zoom_scale = 0x80154D98u;
constexpr u32 f64_menu_actor_y_scale = 0x80154DA0u;
constexpr u32 team_size_row_label = 0x80154FB0u;
constexpr u32 roster_select_slot_flags = 0x8015836Au;
constexpr u32 media_entrant_song_id = 0x80159072u;
constexpr u32 options_page_cursor_state = 0x80159950u;
constexpr u32 roster_select_page_table = 0x8015B278u;
constexpr u32 ladder_prize_z_table = 0x8016AE5Cu;
constexpr u32 teams_count_shown_flag = 0x8016B578u;
constexpr u32 six_rw_name_buffer = 0x8018A930u;
constexpr u32 arena_header_default_buf = 0x801C0800u;
constexpr u32 anim_stream_init_flags = 0x804B0001u;
constexpr u32 slot_model_clear_words = 0x804B1AE8u;
constexpr u32 face_key_colour_src_0 = 0x804DED0Cu;
constexpr u32 face_key_colour_src_1 = 0x804DED10u;
constexpr u32 face_key_colour_src_3 = 0x804DED18u;
constexpr u32 face_key_colour_src_4 = 0x804DED1Cu;
constexpr u32 face_key_colour_src_5 = 0x804DED1Eu;
constexpr u32 face_key_colour_src_6 = 0x804DED20u;
constexpr u32 face_key_colour_src_7 = 0x804DED22u;
constexpr u32 face_key_colour_src_8 = 0x804DED24u;
constexpr u32 face_key_colour_src_9 = 0x804DED26u;
constexpr u32 face_key_colour_src_a = 0x804DED28u;
constexpr u32 slot_model_clear_bytes = 0x80525480u;
constexpr u32 slot_looks_model_mode = 0x8054BB15u;

// === Six-Man Engine & QA / Diagnostics ===
//     six-man work values, palette guard ring, QA watch slots, announce diagnostics, sound log ring, scan end
constexpr u32 six_rw_team_mask_base = 0x807846C8u;
constexpr u32 six_rw_saved_ra = 0x80784CE8u;
constexpr u32 six_rw_contacts_base = 0x80784D90u;
constexpr u32 pal_group_guard_ring = 0x807F2C80u;
constexpr u32 qa_watch_magic = 0x807F2F10u;
constexpr u32 qa_watch_slots = 0x807F2F14u;
constexpr u32 announce_diag_state = 0x807F3240u;
constexpr u32 media_sound_log_ring = 0x807F33B0u;
constexpr u32 rdram_qa_scan_end = 0x807FFC00u;


// === Overlay & Runtime Dispatch Entries ===
//     entry points reached through the function lookup table, plus two values those entries share
// Overlay & runtime dispatch entry addresses
constexpr u32 os_boot_entry = 0x80000460u;
constexpr u32 fn_superstar_entrance_effects = 0x8000AB64u;
constexpr u32 fn_superstar_ability = 0x8000AD94u;
constexpr u32 fn_entrance_stage_taunt_query = 0x8000ADC8u;
constexpr u32 fn_set_cam_proj_and_view = 0x8000E538u;
constexpr u32 fn_item_unlock_state = 0x800D9AB0u;
constexpr u32 fn_draw_entrance_name_plate = 0x800DD5A4u;
constexpr u32 fn_ui_text_bank_string = 0x800DD6F4u;
constexpr u32 fn_write_titles_to_save = 0x800E37D4u;
constexpr u32 fn_pack_preset = 0x800E40B8u;
constexpr u32 fn_load_presets_from_save = 0x800E430Cu;
constexpr u32 fn_ovl_empty_800e4514 = 0x800E4514u;
constexpr u32 fn_slot_choice_position = 0x800E74B8u;
constexpr u32 fn_build_slot_lists = 0x800E76D0u;
constexpr u32 fn_fill_slot_move_animations = 0x800E7B54u;
constexpr u32 fn_slot_move_animation = 0x800E7BF8u;
constexpr u32 fn_entrance_skip_requested = 0x800E8A14u;
constexpr u32 fn_slots_on_cage_wall_mask = 0x800EE640u;
constexpr u32 fn_cage_wall_climber_quadrant_2 = 0x800EE69Cu;
constexpr u32 fn_menu_update_rows_ovl = 0x800EF258u;
constexpr u32 fn_scene_overlay_stop = 0x8010677Cu;
constexpr u32 fn_scene_overlay_frame = 0x80106798u;
constexpr u32 fn_update_editor_actor = 0x8010684Cu;
constexpr u32 fn_slot_superstar_name = 0x801089B4u;
constexpr u32 fn_place_all_men_for_ring_intros = 0x80108FF4u;
constexpr u32 fn_menu_context_ovl = 0x801091F0u;
constexpr u32 fn_reset_pick_extra = 0x80109238u;
constexpr u32 fn_step_entrance_lighting = 0x80109418u;
constexpr u32 fn_entrant_name_text = 0x8010AD64u;
constexpr u32 fn_set_scene_cast_superstar = 0x8010B254u;
constexpr u32 fn_set_scene_cast_from_pick = 0x8010B428u;
constexpr u32 fn_set_scene_cast_from_match_slot = 0x8010B468u;
constexpr u32 fn_story_text_bank_lookup = 0x8010CC38u;
constexpr u32 fn_run_scene_commands = 0x8010D29Cu;
constexpr u32 fn_read_path_point = 0x8010EFC4u;
constexpr u32 fn_place_actor_at_wrestler = 0x8010F570u;
constexpr u32 fn_update_entrance_actor = 0x8010FD18u;
constexpr u32 fn_put_winner_in_first_slots = 0x801100B4u;
constexpr u32 fn_place_other_entrance_actors = 0x80110200u;
constexpr u32 fn_load_actor_looks_b = 0x80110340u;
constexpr u32 fn_update_intro_actors = 0x801104E8u;
constexpr u32 fn_enter_select_mode_ovl = 0x80110FD0u;
constexpr u32 fn_ovl_unwritten_flag = 0x80118064u;
constexpr u32 fn_update_menu_actor = 0x8011B9E8u;
constexpr u32 fn_place_effects_facing = 0x8011BC40u;
constexpr u32 fn_setup_entrance_effects = 0x8011D2F8u;
constexpr u32 fn_trigger_effect_group = 0x8011DC30u;
constexpr u32 fn_build_scene_effects_frame = 0x8011E028u;
constexpr u32 fn_ease_light_colour = 0x8011E304u;
constexpr u32 fn_set_effect_draw_flags = 0x8011E404u;
constexpr u32 fn_load_actor_looks_cleared = 0x8011E558u;
constexpr u32 fn_load_actor_looks_for_scene = 0x8011E5A4u;
constexpr u32 fn_update_story_scene_actor = 0x8011E988u;
constexpr u32 fn_reset_menu_audio_state = 0x8012D2ECu;
constexpr u32 fn_ring_match_metric = 0x8012DDD8u;
constexpr u32 fn_init_team_size_rows = 0x8012E2F4u;
constexpr u32 fn_start_league_playoff = 0x80130B38u;
constexpr u32 fn_reinit_rules_page = 0x80133FBCu;
constexpr u32 fn_set_up_match_slots = 0x80135728u;
constexpr u32 fn_enter_select_page = 0x80137714u;
constexpr u32 fn_init_card_page = 0x801392F0u;
constexpr u32 fn_menu_new_card = 0x80139DCCu;
constexpr u32 fn_enter_card_results_screen = 0x8013B24Cu;
constexpr u32 fn_vacate_current_title = 0x8013BA38u;
constexpr u32 fn_erase_title = 0x8013CD50u;
constexpr u32 fn_set_model_costume_looks = 0x801409E0u;
constexpr u32 fn_set_list_row_position = 0x80141284u;
constexpr u32 fn_open_move_list = 0x8014419Cu;
constexpr u32 fn_go_to_screen_40 = 0x80144FE0u;
constexpr u32 fn_slide_frame_overlay_rows = 0x801453D4u;
constexpr u32 fn_rank_entrants_by_points = 0x80145FC4u;
constexpr u32 menu_overlay_active_slot = 0x80147F28u;
constexpr u32 match_winner_override = 0x801591E8u;

} // namespace addr

// =============================================================================
// PART 2 -- nm: typed accessors (same order and sections as PART 1)
// =============================================================================

// === Boot / OS [0x80000300 - 0x80043660] ===
//     TV type, RSP boot code, heap free list, reset and first-frame flags, sound handle, flash header strings, pak probes
inline Ref<s32> tv_type() { return *P<s32>(addr::tv_type); }
inline Ref<s32> rsp_boot_code() { return *P<s32>(addr::rsp_boot_code); }
inline Ref<s32> rsp_boot_code_end() { return *P<s32>(addr::rsp_boot_code_end); }
inline Ref<P<void>> heap_free_list() { return *P<P<void>>(addr::heap_free_list); }
inline Ref<s32> rom_read_piece_sizes() { return *P<s32>(addr::rom_read_piece_sizes); }
inline Ref<s32> video_first_swap_pending() { return *P<s32>(addr::video_first_swap_pending); }
inline Ref<s16> colour_tint_frame() { return *P<s16>(addr::colour_tint_frame); }
inline Ref<u8> colour_tint_kind() { return *P<u8>(addr::colour_tint_kind); }
inline Ref<s16> reset_pre_nmi_seen() { return *P<s16>(addr::reset_pre_nmi_seen); }
inline Ref<u8> graphics_first_start() { return *P<u8>(addr::graphics_first_start); }
inline Ref<u8> draw_kind1_tag_map() { return *P<u8>(addr::draw_kind1_tag_map); }
inline Ref<s32> sound_handle() { return *P<s32>(addr::sound_handle); }
inline Ref<s16> music_level() { return *P<s16>(addr::music_level); }
inline Ref<s16> sound_off() { return *P<s16>(addr::sound_off); }
inline Ref<u8> flash_header_string_a() { return *P<u8>(addr::flash_header_string_a); }
inline Ref<u8> flash_header_string_b() { return *P<u8>(addr::flash_header_string_b); }
inline Ref<u8> flash_first_open() { return *P<u8>(addr::flash_first_open); }
inline Ref<u8> gb_cart_expected_title() { return *P<u8>(addr::gb_cart_expected_title); }
inline Ref<s32> transfer_pak_lock() { return *P<s32>(addr::transfer_pak_lock); }
inline Ref<s8> rumble_pak_probe_channel() { return *P<s8>(addr::rumble_pak_probe_channel); }

// === Moveset & Ability Packing Tables [0x800442DC - 0x80045798] ===
//     moveset slot lists and choice bit widths, ability field bit tables
inline Ref<P<s16>> moveset_slot_lists() { return *P<P<s16>>(addr::moveset_slot_lists); }
inline Ref<s32> moveset_choice_bit_widths() { return *P<s32>(addr::moveset_choice_bit_widths); }
inline Ref<s32> moveset_choice_range_starts() { return *P<s32>(addr::moveset_choice_range_starts); }
inline Ref<s32> moveset_choice_tables() { return *P<s32>(addr::moveset_choice_tables); }
inline Ref<s16> ability_field_0_bit_table() { return *P<s16>(addr::ability_field_0_bit_table); }
inline Ref<s16> ability_field_1_bit_table() { return *P<s16>(addr::ability_field_1_bit_table); }
inline Ref<s16> ability_field_2_bit_table() { return *P<s16>(addr::ability_field_2_bit_table); }
inline Ref<s16> ability_field_5_bit_table() { return *P<s16>(addr::ability_field_5_bit_table); }
inline Ref<s16> ability_field_11_codes() { return *P<s16>(addr::ability_field_11_codes); }
inline Ref<s16> ability_field_12_codes() { return *P<s16>(addr::ability_field_12_codes); }
inline Ref<s16> ability_field_8_bit_table() { return *P<s16>(addr::ability_field_8_bit_table); }
inline Ref<s16> ability_field_9_bit_table() { return *P<s16>(addr::ability_field_9_bit_table); }
inline Ref<s16> ability_field_15_bit_table() { return *P<s16>(addr::ability_field_15_bit_table); }
inline Ref<s16> ability_field_16_bit_table() { return *P<s16>(addr::ability_field_16_bit_table); }
inline Ref<s16> ability_field_39_bit_table() { return *P<s16>(addr::ability_field_39_bit_table); }

// === Front-End / Menus: core state [0x800457A0 - 0x80047E98] ===
//     front-end mode, current and return screen, save image block, fonts, current player, roster and moveset lookups
inline Cell<s32, CellMode::Native> front_end_mode() { return Cell<s32, CellMode::Native>(&state::tier1().menu.front_end_mode); }
inline Cell<s16, CellMode::Native> menu_screen() { return Cell<s16, CellMode::Native>(&state::tier1().menu.menu_screen); }
inline Cell<s16, CellMode::Native> return_screen() { return native_cell(&state::tier1().menu.return_screen); }
inline Cell<u16, CellMode::Native> return_screen_cursor() { return native_cell(&state::tier1().menu.return_screen_cursor); }
inline Cell<u8, CellMode::Native> front_end_started() { return native_cell(&state::tier1().menu.front_end_started); }
inline Cell<s32, CellMode::Native> entrant_list_count() { return native_cell(&state::tier1().menu.entrant_list_count); }
inline Ref<s32> save_image_block() { return *P<s32>(addr::save_image_block); }
inline Ref<s8> pak_channel() { return *P<s8>(addr::pak_channel); }
inline Ref<u8> font_character_order() { return *P<u8>(addr::font_character_order); }
inline Ref<s32> fixed_font_blank_glyph() { return *P<s32>(addr::fixed_font_blank_glyph); }
inline Ref<s32> proportional_font_blank_glyph() { return *P<s32>(addr::proportional_font_blank_glyph); }
inline Ref<u8> hex_digits() { return *P<u8>(addr::hex_digits); }
inline Ref<u8> number_decimal_point() { return *P<u8>(addr::number_decimal_point); }
inline Ref<s32> text_texture_total() { return *P<s32>(addr::text_texture_total); }
inline Cell<s32, CellMode::Native> current_player() { return native_cell(&state::tier1().menu.current_player); }
inline Ref<u8> paired_ordinal_list() { return *P<u8>(addr::paired_ordinal_list); }
inline Ref<u8> caw_slot_ordinals() { return *P<u8>(addr::caw_slot_ordinals); }
inline Ref<s32> moveset_query_slot_of_move() { return *P<s32>(addr::moveset_query_slot_of_move); }
inline Ref<s32> moveset_query_move_ids() { return *P<s32>(addr::moveset_query_move_ids); }
inline Ref<u16> menu_sound_map_base() { return *P<u16>(addr::menu_sound_map_base); }
inline Cell<s32, CellMode::Native> costume_records() { return Cell<s32, CellMode::Native>(&state::tier1().wave5_perm.costume_records); }
inline Cell<s32, CellMode::Native> movesets() { return Cell<s32, CellMode::Native>(&state::tier1().wave5_perm.movesets); }
inline Cell<s32, CellMode::Native> edit_records() { return Cell<s32, CellMode::Native>(&state::tier1().wave5_perm.edit_records); }

// === Wrestler Models & Appearance [0x80047E9C - 0x80050030] ===
//     edit records, shared files, bone maps, head morphs, hands, body pictures, part and costume descriptors, key colours
inline Cell<s32, CellMode::Native> edit_movesets() { return Cell<s32, CellMode::Native>(&state::tier1().wave5_perm.edit_movesets); }
inline Cell<s32, CellMode::Native> appearance_file() { return Cell<s32, CellMode::Native>(&state::tier1().wave5_perm.appearance_file); }
inline Cell<s32, CellMode::Native> names_file() { return Cell<s32, CellMode::Native>(&state::tier1().wave5_perm.names_file); }
inline Cell<u16, CellMode::Native> greyscale_mode() { return Cell<u16, CellMode::Native>(&state::tier1().wave5_perm.greyscale_mode); }
inline Cell<u16, CellMode::Native> tint_flag() { return Cell<u16, CellMode::Native>(&state::tier1().wave5_perm.tint_flag); }
inline Ref<P<void>> shared_files() { return *P<P<void>>(addr::shared_files); }
inline Ref<s32> morph_shapes_off() { return *P<s32>(addr::morph_shapes_off); }
inline Ref<u16> camera_rolled_view_count() { return *P<u16>(addr::camera_rolled_view_count); }
inline Ref<f32> degrees_to_radians() { return *P<f32>(addr::degrees_to_radians); }
inline Ref<u8> anim_rope_event_kinds() { return *P<u8>(addr::anim_rope_event_kinds); }
inline Ref<s8> rope_hold_hand_bones() { return *P<s8>(addr::rope_hold_hand_bones); }
inline Ref<u8> body_class_by_size() { return *P<u8>(addr::body_class_by_size); }
inline Ref<s32> anim_headers_need_load() { return *P<s32>(addr::anim_headers_need_load); }
inline Ref<u8> head_morph_face_ids() { return *P<u8>(addr::head_morph_face_ids); }
inline Ref<u16> head_morph_entries() { return *P<u16>(addr::head_morph_entries); }
inline Ref<s16> head_morph_shape_a_files() { return *P<s16>(addr::head_morph_shape_a_files); }
inline Ref<u16> head_morph_shape_b_files() { return *P<u16>(addr::head_morph_shape_b_files); }
inline Ref<u8> extra_part_kinds() { return *P<u8>(addr::extra_part_kinds); }
inline Ref<u8> extra_part_parent_bones() { return *P<u8>(addr::extra_part_parent_bones); }
inline Ref<u8> extra_part_min_stretch() { return *P<u8>(addr::extra_part_min_stretch); }
inline Ref<f32> extra_part_stretch_factors() { return *P<f32>(addr::extra_part_stretch_factors); }
inline Ref<s16> music_volume_levels() { return *P<s16>(addr::music_volume_levels); }
inline Ref<s16> crowd_cue_sounds() { return *P<s16>(addr::crowd_cue_sounds); }
inline Ref<s8> wrestler_rumble_on_frames() { return *P<s8>(addr::wrestler_rumble_on_frames); }
inline Ref<s8> wrestler_rumble_off_frames() { return *P<s8>(addr::wrestler_rumble_off_frames); }
inline Ref<s8> wrestler_rumble_pulses() { return *P<s8>(addr::wrestler_rumble_pulses); }
inline Ref<u8> wrestler_sound_rumble_patterns() { return *P<u8>(addr::wrestler_sound_rumble_patterns); }
inline Ref<s32> hand_mesh_file_lists() { return *P<s32>(addr::hand_mesh_file_lists); }
inline Ref<s32> hand_pose_mesh_file_lists() { return *P<s32>(addr::hand_pose_mesh_file_lists); }
inline Ref<s32> hand_mesh_picture_files() { return *P<s32>(addr::hand_mesh_picture_files); }
inline Ref<s32> hand_picture_part_ids() { return *P<s32>(addr::hand_picture_part_ids); }
inline Ref<s32> ambient_sound_handle() { return *P<s32>(addr::ambient_sound_handle); }
inline Ref<s32> crowd_cue_repeat_timer() { return *P<s32>(addr::crowd_cue_repeat_timer); }
inline Ref<s32> hand_meshes_loaded() { return *P<s32>(addr::hand_meshes_loaded); }
inline Ref<u16> slot_models_first_build() { return *P<u16>(addr::slot_models_first_build); }
inline Ref<s16> ambient_sound_level() { return *P<s16>(addr::ambient_sound_level); }
inline Ref<s16> crowd_cue_handle_turn() { return *P<s16>(addr::crowd_cue_handle_turn); }
inline Ref<u16> looks_body_type_entries() { return *P<u16>(addr::looks_body_type_entries); }
inline Ref<s8> looks_body_type_sizes() { return *P<s8>(addr::looks_body_type_sizes); }
inline Ref<P<void>> slot_flag_record_ptrs() { return *P<P<void>>(addr::slot_flag_record_ptrs); }
inline Ref<s32> part_colour_kind_variants() { return *P<s32>(addr::part_colour_kind_variants); }
inline Ref<s8> part_colour_kind_counts() { return *P<s8>(addr::part_colour_kind_counts); }
inline Ref<s32> part_colour_kind_entries() { return *P<s32>(addr::part_colour_kind_entries); }
inline Ref<u8> body_picture_kind_map() { return *P<u8>(addr::body_picture_kind_map); }
inline Ref<u8> body_picture_head_map_alt() { return *P<u8>(addr::body_picture_head_map_alt); }
inline Ref<u8> body_picture_head_map() { return *P<u8>(addr::body_picture_head_map); }
inline Ref<u8> body_picture_hair_map() { return *P<u8>(addr::body_picture_hair_map); }
inline Ref<u8> body_picture_hair_map_alt() { return *P<u8>(addr::body_picture_hair_map_alt); }
inline Ref<s32> body_picture_tables() { return *P<s32>(addr::body_picture_tables); }
inline Ref<s32> body_part_picture_lists() { return *P<s32>(addr::body_part_picture_lists); }
inline Ref<P<s16>> tattoo_mesh_lists() { return *P<P<s16>>(addr::tattoo_mesh_lists); }
inline Ref<s8> key_colour_part_flags() { return *P<s8>(addr::key_colour_part_flags); }
inline Ref<u8> part_link_bone_map() { return *P<u8>(addr::part_link_bone_map); }
inline Ref<s8> descriptor_head_part_map() { return *P<s8>(addr::descriptor_head_part_map); }
inline Ref<s32> descriptor_head_part_map_end() { return *P<s32>(addr::descriptor_head_part_map_end); }
inline Ref<s32> descriptor_body_picture_parts() { return *P<s32>(addr::descriptor_body_picture_parts); }
inline Ref<s8> descriptor_extra_mesh_parts() { return *P<s8>(addr::descriptor_extra_mesh_parts); }
inline Ref<s8> part_link_field0_bone_map() { return *P<s8>(addr::part_link_field0_bone_map); }
inline Ref<s32> key_colour_masks() { return *P<s32>(addr::key_colour_masks); }
inline Ref<u8> key_colour_shifts() { return *P<u8>(addr::key_colour_shifts); }

// === Arena & Models: static tables [0x80050034 - 0x80053124] ===
//     arena flares, crowd, ring and rope geometry, match-object model meshes and pictures, effect colours, overlay descriptors
inline Ref<s32> shared_part_palette_unloaded() { return *P<s32>(addr::shared_part_palette_unloaded); }
inline Ref<u16> arena_flare_pictures() { return *P<u16>(addr::arena_flare_pictures); }
inline Ref<s32> arena_flare_prim_colour_cmd() { return *P<s32>(addr::arena_flare_prim_colour_cmd); }
inline Ref<s32> arena_flare_prim_colour() { return *P<s32>(addr::arena_flare_prim_colour); }
inline Ref<s32> ring_bounce_targets() { return *P<s32>(addr::ring_bounce_targets); }
inline Ref<u8> crowd_lift_a() { return *P<u8>(addr::crowd_lift_a); }
inline Ref<s8> crowd_lift_b() { return *P<s8>(addr::crowd_lift_b); }
inline Ref<s32> backstage_piece_places() { return *P<s32>(addr::backstage_piece_places); }
inline Ref<s32> backstage_piece_places_y() { return *P<s32>(addr::backstage_piece_places_y); }
inline Ref<s32> backstage_piece_places_z() { return *P<s32>(addr::backstage_piece_places_z); }
inline Ref<s8> rope_section_y_offsets() { return *P<s8>(addr::rope_section_y_offsets); }
inline Ref<s8> rope_section_z_offsets() { return *P<s8>(addr::rope_section_z_offsets); }
inline Ref<u8> rope_side_flip_map() { return *P<u8>(addr::rope_side_flip_map); }
inline Ref<u8> rope_heights() { return *P<u8>(addr::rope_heights); }
inline Ref<s32> ring_side_edge_points_b() { return *P<s32>(addr::ring_side_edge_points_b); }
inline Ref<s32> ring_side_edge_points_a() { return *P<s32>(addr::ring_side_edge_points_a); }
inline Ref<u8> match_object_point_counts() { return *P<u8>(addr::match_object_point_counts); }
inline Ref<u8> ladder_object_point_count() { return *P<u8>(addr::ladder_object_point_count); }
inline Ref<s32> match_object_points_x() { return *P<s32>(addr::match_object_points_x); }
inline Ref<s32> match_object_points_y() { return *P<s32>(addr::match_object_points_y); }
inline Ref<s32> match_object_points_z() { return *P<s32>(addr::match_object_points_z); }
inline Ref<s32> object_model_meshes_0() { return *P<s32>(addr::object_model_meshes_0); }
inline Ref<s32> object_model_meshes_0_alt() { return *P<s32>(addr::object_model_meshes_0_alt); }
inline Ref<s32> object_model_pictures_0() { return *P<s32>(addr::object_model_pictures_0); }
inline Ref<s32> object_model_meshes_1() { return *P<s32>(addr::object_model_meshes_1); }
inline Ref<s32> object_model_meshes_1_alt() { return *P<s32>(addr::object_model_meshes_1_alt); }
inline Ref<s32> object_model_pictures_1() { return *P<s32>(addr::object_model_pictures_1); }
inline Ref<s32> object_model_meshes_2() { return *P<s32>(addr::object_model_meshes_2); }
inline Ref<s32> object_model_meshes_2_alt() { return *P<s32>(addr::object_model_meshes_2_alt); }
inline Ref<s32> object_model_pictures_2() { return *P<s32>(addr::object_model_pictures_2); }
inline Ref<s32> object_model_meshes_3() { return *P<s32>(addr::object_model_meshes_3); }
inline Ref<s32> object_model_meshes_3_alt() { return *P<s32>(addr::object_model_meshes_3_alt); }
inline Ref<s32> object_model_pictures_3() { return *P<s32>(addr::object_model_pictures_3); }
inline Ref<s32> object_model_meshes_4() { return *P<s32>(addr::object_model_meshes_4); }
inline Ref<s32> object_model_meshes_4_alt() { return *P<s32>(addr::object_model_meshes_4_alt); }
inline Ref<s32> object_model_pictures_4() { return *P<s32>(addr::object_model_pictures_4); }
inline Ref<s32> object_model_meshes_5() { return *P<s32>(addr::object_model_meshes_5); }
inline Ref<s32> object_model_meshes_5_alt() { return *P<s32>(addr::object_model_meshes_5_alt); }
inline Ref<s32> object_model_pictures_5() { return *P<s32>(addr::object_model_pictures_5); }
inline Ref<s32> object_model_meshes_6() { return *P<s32>(addr::object_model_meshes_6); }
inline Ref<s32> object_model_meshes_6_alt() { return *P<s32>(addr::object_model_meshes_6_alt); }
inline Ref<s32> object_model_pictures_6() { return *P<s32>(addr::object_model_pictures_6); }
inline Ref<s32> object_model_meshes_7() { return *P<s32>(addr::object_model_meshes_7); }
inline Ref<s32> object_model_meshes_7_alt() { return *P<s32>(addr::object_model_meshes_7_alt); }
inline Ref<s32> object_model_pictures_7() { return *P<s32>(addr::object_model_pictures_7); }
inline Ref<s32> object_model_meshes_8() { return *P<s32>(addr::object_model_meshes_8); }
inline Ref<s32> object_model_meshes_8_alt() { return *P<s32>(addr::object_model_meshes_8_alt); }
inline Ref<s32> object_model_pictures_8() { return *P<s32>(addr::object_model_pictures_8); }
inline Ref<s32> object_model_meshes_9() { return *P<s32>(addr::object_model_meshes_9); }
inline Ref<s32> object_model_meshes_9_alt() { return *P<s32>(addr::object_model_meshes_9_alt); }
inline Ref<s32> object_model_pictures_9() { return *P<s32>(addr::object_model_pictures_9); }
inline Ref<s32> object_model_meshes_10() { return *P<s32>(addr::object_model_meshes_10); }
inline Ref<s32> object_model_meshes_10_alt() { return *P<s32>(addr::object_model_meshes_10_alt); }
inline Ref<s32> object_model_pictures_10() { return *P<s32>(addr::object_model_pictures_10); }
inline Ref<s32> object_model_meshes_11() { return *P<s32>(addr::object_model_meshes_11); }
inline Ref<s32> object_model_pictures_11() { return *P<s32>(addr::object_model_pictures_11); }
inline Ref<s32> object_model_meshes_12() { return *P<s32>(addr::object_model_meshes_12); }
inline Ref<s32> object_model_pictures_12() { return *P<s32>(addr::object_model_pictures_12); }
inline Ref<s32> object_model_meshes_13() { return *P<s32>(addr::object_model_meshes_13); }
inline Ref<s32> object_model_pictures_13() { return *P<s32>(addr::object_model_pictures_13); }
inline Ref<s32> object_model_meshes_14() { return *P<s32>(addr::object_model_meshes_14); }
inline Ref<s32> object_model_pictures_14() { return *P<s32>(addr::object_model_pictures_14); }
inline Ref<s32> object_model_meshes_15() { return *P<s32>(addr::object_model_meshes_15); }
inline Ref<s32> object_model_pictures_15() { return *P<s32>(addr::object_model_pictures_15); }
inline Ref<s32> object_model_meshes_16() { return *P<s32>(addr::object_model_meshes_16); }
inline Ref<s32> object_model_pictures_16() { return *P<s32>(addr::object_model_pictures_16); }
inline Ref<s32> object_model_meshes_17() { return *P<s32>(addr::object_model_meshes_17); }
inline Ref<s32> object_model_pictures_17() { return *P<s32>(addr::object_model_pictures_17); }
inline Ref<s32> object_model_meshes_18() { return *P<s32>(addr::object_model_meshes_18); }
inline Ref<s32> object_model_pictures_18() { return *P<s32>(addr::object_model_pictures_18); }
inline Ref<s32> object_model_meshes_19() { return *P<s32>(addr::object_model_meshes_19); }
inline Ref<s32> object_model_pictures_19() { return *P<s32>(addr::object_model_pictures_19); }
inline Ref<s32> object_model_meshes_20() { return *P<s32>(addr::object_model_meshes_20); }
inline Ref<s32> object_model_pictures_20() { return *P<s32>(addr::object_model_pictures_20); }
inline Ref<s32> object_model_meshes_21() { return *P<s32>(addr::object_model_meshes_21); }
inline Ref<s32> object_model_meshes_21_alt() { return *P<s32>(addr::object_model_meshes_21_alt); }
inline Ref<s32> object_model_pictures_21() { return *P<s32>(addr::object_model_pictures_21); }
inline Ref<s32> belt_model_meshes() { return *P<s32>(addr::belt_model_meshes); }
inline Ref<s32> belt_model_pictures() { return *P<s32>(addr::belt_model_pictures); }
inline Ref<s32> object_model_meshes_23() { return *P<s32>(addr::object_model_meshes_23); }
inline Ref<s32> object_model_pictures_23() { return *P<s32>(addr::object_model_pictures_23); }
inline Ref<s32> object_model_meshes_24() { return *P<s32>(addr::object_model_meshes_24); }
inline Ref<s32> object_model_pictures_24() { return *P<s32>(addr::object_model_pictures_24); }
inline Ref<s32> ringside_pool_meshes() { return *P<s32>(addr::ringside_pool_meshes); }
inline Ref<s32> ringside_pool_pictures() { return *P<s32>(addr::ringside_pool_pictures); }
inline Ref<s32> object_model_meshes_26() { return *P<s32>(addr::object_model_meshes_26); }
inline Ref<s32> object_model_pictures_26() { return *P<s32>(addr::object_model_pictures_26); }
inline Ref<s32> object_model_meshes_27() { return *P<s32>(addr::object_model_meshes_27); }
inline Ref<s32> object_model_pictures_27() { return *P<s32>(addr::object_model_pictures_27); }
inline Ref<s32> object_model_meshes_28() { return *P<s32>(addr::object_model_meshes_28); }
inline Ref<s32> object_model_pictures_28() { return *P<s32>(addr::object_model_pictures_28); }
inline Ref<s32> object_model_meshes_29() { return *P<s32>(addr::object_model_meshes_29); }
inline Ref<s32> object_model_pictures_29() { return *P<s32>(addr::object_model_pictures_29); }
inline Ref<s32> ringside_single_meshes() { return *P<s32>(addr::ringside_single_meshes); }
inline Ref<s32> ringside_single_pictures() { return *P<s32>(addr::ringside_single_pictures); }
inline Ref<u8> object_texture_anim_frame_counts() { return *P<u8>(addr::object_texture_anim_frame_counts); }
inline Ref<u8> object_texture_anim_first_frames() { return *P<u8>(addr::object_texture_anim_first_frames); }
inline Ref<u8> effect_colour_red() { return *P<u8>(addr::effect_colour_red); }
inline Ref<u8> effect_colour_green() { return *P<u8>(addr::effect_colour_green); }
inline Ref<u8> effect_colour_blue() { return *P<u8>(addr::effect_colour_blue); }
inline Ref<u8> effect_colour_alpha() { return *P<u8>(addr::effect_colour_alpha); }
inline Ref<u8> object_texture_variant_anims() { return *P<u8>(addr::object_texture_variant_anims); }
inline Ref<u16> belt_pictures() { return *P<u16>(addr::belt_pictures); }
inline Ref<u16> belt_meshes_by_body_type() { return *P<u16>(addr::belt_meshes_by_body_type); }
inline Ref<u8> locked_weapon_kinds() { return *P<u8>(addr::locked_weapon_kinds); }
inline Ref<s32> match_object_kind_meshes() { return *P<s32>(addr::match_object_kind_meshes); }
inline Ref<s32> overlay_descriptor_0_word_4() { return *P<s32>(addr::overlay_descriptor_0_word_4); }
inline Ref<s32> overlay_descriptor_1_word_4() { return *P<s32>(addr::overlay_descriptor_1_word_4); }
inline Ref<s32> overlay_descriptor_2_word_4() { return *P<s32>(addr::overlay_descriptor_2_word_4); }
inline Ref<s32> overlay_descriptor_3_word_4() { return *P<s32>(addr::overlay_descriptor_3_word_4); }
inline Ref<s32> overlay_descriptor_4_word_4() { return *P<s32>(addr::overlay_descriptor_4_word_4); }
inline Ref<s32> sound_mono() { return *P<s32>(addr::sound_mono); }
inline Ref<s32> sound_script_command_handlers() { return *P<s32>(addr::sound_script_command_handlers); }
inline Ref<s32> custom_reverb_params() { return *P<s32>(addr::custom_reverb_params); }
inline Ref<s32> reverb_preset_count() { return *P<s32>(addr::reverb_preset_count); }
inline Ref<s32> value_pointer_list() { return *P<s32>(addr::value_pointer_list); }

// === Boot / OS: libultra runtime [0x8005314C - 0x8005E8F0] ===
//     audio synthesis presets and globals, PI handles, VI modes and contexts, printf tables, pak tables, threads and schedulers
inline Ref<s32> audio_scheduler_hooks() { return *P<s32>(addr::audio_scheduler_hooks); }
inline Ref<s32> audio_frame_in_range() { return *P<s32>(addr::audio_frame_in_range); }
inline Ref<s32> n_al_fx_small_room_params() { return *P<s32>(addr::n_al_fx_small_room_params); }
inline Ref<s32> n_al_fx_big_room_params() { return *P<s32>(addr::n_al_fx_big_room_params); }
inline Ref<s32> n_al_fx_echo_params() { return *P<s32>(addr::n_al_fx_echo_params); }
inline Ref<s32> n_al_fx_chorus_params() { return *P<s32>(addr::n_al_fx_chorus_params); }
inline Ref<s32> n_al_fx_flange_params() { return *P<s32>(addr::n_al_fx_flange_params); }
inline Ref<s32> n_al_fx_null_params() { return *P<s32>(addr::n_al_fx_null_params); }
inline Ref<s16> n_pan_table() { return *P<s16>(addr::n_pan_table); }
inline Ref<s32> n_al_globals() { return *P<s32>(addr::n_al_globals); }
inline Ref<P<void>> n_synth() { return *P<P<void>>(addr::n_synth); }
inline Ref<s32> pi_device_manager_active() { return *P<s32>(addr::pi_device_manager_active); }
inline Ref<s32> pi_device_manager_queue() { return *P<s32>(addr::pi_device_manager_queue); }
inline Ref<P<s32>> pi_handle_list() { return *P<P<s32>>(addr::pi_handle_list); }
inline Ref<P<void>> pi_current_handles() { return *P<P<void>>(addr::pi_current_handles); }
inline Ref<s32> pi_access_queue_made() { return *P<s32>(addr::pi_access_queue_made); }
inline Ref<u8> voice_ad_converter_commands() { return *P<u8>(addr::voice_ad_converter_commands); }
inline Ref<s32> al_fx_small_room_params() { return *P<s32>(addr::al_fx_small_room_params); }
inline Ref<s32> al_fx_big_room_params() { return *P<s32>(addr::al_fx_big_room_params); }
inline Ref<s32> al_fx_echo_params() { return *P<s32>(addr::al_fx_echo_params); }
inline Ref<s32> al_fx_chorus_params() { return *P<s32>(addr::al_fx_chorus_params); }
inline Ref<s32> al_fx_flange_params() { return *P<s32>(addr::al_fx_flange_params); }
inline Ref<s32> al_fx_null_params() { return *P<s32>(addr::al_fx_null_params); }
inline Ref<s16> pan_table() { return *P<s16>(addr::pan_table); }
inline Ref<s32> al_globals() { return *P<s32>(addr::al_globals); }
inline Ref<u32> game_random() { return *P<u32>(addr::game_random); }
inline Ref<s32> si_access_queue_created() { return *P<s32>(addr::si_access_queue_created); }
inline Ref<P<void>> os_running_thread() { return *P<P<void>>(addr::os_running_thread); }
inline Ref<s32> vi_additional_scanline() { return *P<s32>(addr::vi_additional_scanline); }
inline Ref<s32> vi_mode_table() { return *P<s32>(addr::vi_mode_table); }
inline Ref<s32> graphics_vi_mode_ntsc() { return *P<s32>(addr::graphics_vi_mode_ntsc); }
inline Ref<s32> graphics_vi_mode_mpal() { return *P<s32>(addr::graphics_vi_mode_mpal); }
inline Ref<s32> graphics_vi_mode_pal() { return *P<s32>(addr::graphics_vi_mode_pal); }
inline Ref<s32> gb_cart_logo() { return *P<s32>(addr::gb_cart_logo); }
inline Ref<u8> gb_cart_type_versions() { return *P<u8>(addr::gb_cart_type_versions); }
inline Ref<s32> pfs_inode_cache_channel() { return *P<s32>(addr::pfs_inode_cache_channel); }
inline Ref<u8> pfs_inode_cache_bank() { return *P<u8>(addr::pfs_inode_cache_bank); }
inline Ref<s32> pfs_last_channel() { return *P<s32>(addr::pfs_last_channel); }
inline Ref<s32> global_int_mask() { return *P<s32>(addr::global_int_mask); }
inline Ref<s32> printf_padding_spaces() { return *P<s32>(addr::printf_padding_spaces); }
inline Ref<s32> printf_zero_padding() { return *P<s32>(addr::printf_zero_padding); }
inline Ref<s16> vi_contexts_0_retrace_count() { return *P<s16>(addr::vi_contexts_0_retrace_count); }
inline Ref<s32> vi_contexts_0_frame_buffer() { return *P<s32>(addr::vi_contexts_0_frame_buffer); }
inline Ref<s32> vi_contexts_1() { return *P<s32>(addr::vi_contexts_1); }
inline Ref<s16> vi_contexts_1_retrace_count() { return *P<s16>(addr::vi_contexts_1_retrace_count); }
inline Ref<s32> vi_contexts_1_frame_buffer() { return *P<s32>(addr::vi_contexts_1_frame_buffer); }
inline Ref<s32> vi_contexts_1_mode() { return *P<s32>(addr::vi_contexts_1_mode); }
inline Ref<P<void>> vi_current_context() { return *P<P<void>>(addr::vi_current_context); }
inline Ref<P<void>> vi_next_context() { return *P<P<void>>(addr::vi_next_context); }
inline Ref<s32> vi_init_mode_ntsc() { return *P<s32>(addr::vi_init_mode_ntsc); }
inline Ref<s32> vi_init_mode_pal() { return *P<s32>(addr::vi_init_mode_pal); }
inline Ref<s32> vi_init_mode_mpal() { return *P<s32>(addr::vi_init_mode_mpal); }
inline Ref<s32> number_no_unit_suffix() { return *P<s32>(addr::number_no_unit_suffix); }
inline Ref<s32> gu_link_dummy_format() { return *P<s32>(addr::gu_link_dummy_format); }
inline Ref<s32> envmixer_rate_table() { return *P<s32>(addr::envmixer_rate_table); }
inline constexpr f64 envmixer_rate_one() noexcept { return 1.0; }
inline Ref<f32> libm_quiet_nan_f32() { return *P<f32>(addr::libm_quiet_nan_f32); }
inline Ref<s32> printf_flag_letters() { return *P<s32>(addr::printf_flag_letters); }
inline Ref<s32> printf_flag_bits() { return *P<s32>(addr::printf_flag_bits); }
inline Ref<s32> printf_size_letters() { return *P<s32>(addr::printf_size_letters); }
inline Ref<s32> printf_powers_of_ten() { return *P<s32>(addr::printf_powers_of_ten); }
inline Ref<s32> printf_inf_text() { return *P<s32>(addr::printf_inf_text); }
inline Ref<s32> printf_nan_text() { return *P<s32>(addr::printf_nan_text); }
inline Ref<s32> printf_zero_text() { return *P<s32>(addr::printf_zero_text); }
inline Ref<s32> game_thread_1() { return *P<s32>(addr::game_thread_1); }
inline Ref<s32> game_thread_1_stack_top() { return *P<s32>(addr::game_thread_1_stack_top); }
inline Ref<s32> rom_read_io_message() { return *P<s32>(addr::rom_read_io_message); }
inline Ref<P<s32>> rom_read_io_reply_queue() { return *P<P<s32>>(addr::rom_read_io_reply_queue); }
inline Ref<s32> rom_read_piece_size() { return *P<s32>(addr::rom_read_piece_size); }
inline Ref<s32> main_scheduler() { return *P<s32>(addr::main_scheduler); }
inline Ref<s32> vi_count() { return *P<s32>(addr::vi_count); }
inline Ref<s32> scheduler_audio_thread_stack_top() { return *P<s32>(addr::scheduler_audio_thread_stack_top); }
inline Ref<s32> scheduler_audio_task_queue() { return *P<s32>(addr::scheduler_audio_task_queue); }
inline Ref<s32> scheduler_audio_task_messages() { return *P<s32>(addr::scheduler_audio_task_messages); }
inline Ref<s32> scheduler_gfx_task_queue() { return *P<s32>(addr::scheduler_gfx_task_queue); }
inline Ref<s32> scheduler_gfx_task_messages() { return *P<s32>(addr::scheduler_gfx_task_messages); }
inline Ref<s32> scheduler_rsp_event_queue() { return *P<s32>(addr::scheduler_rsp_event_queue); }
inline Ref<s32> scheduler_rsp_event_messages() { return *P<s32>(addr::scheduler_rsp_event_messages); }
inline Ref<s32> scheduler_dp_event_queue() { return *P<s32>(addr::scheduler_dp_event_queue); }
inline Ref<s32> scheduler_dp_event_messages() { return *P<s32>(addr::scheduler_dp_event_messages); }
inline Ref<s32> scheduler_gfx_wait_queue() { return *P<s32>(addr::scheduler_gfx_wait_queue); }
inline Ref<s32> scheduler_gfx_wait_messages() { return *P<s32>(addr::scheduler_gfx_wait_messages); }
inline Ref<s32> graphics_retrace_queue() { return *P<s32>(addr::graphics_retrace_queue); }
inline Ref<s32> graphics_retrace_messages() { return *P<s32>(addr::graphics_retrace_messages); }
inline Ref<s32> scheduler_audio_thread_obj() { return *P<s32>(addr::scheduler_audio_thread_obj); }
inline Ref<s32> scheduler_gfx_thread_obj() { return *P<s32>(addr::scheduler_gfx_thread_obj); }
inline Ref<s32> sched_running_graphics_task() { return *P<s32>(addr::sched_running_graphics_task); }
inline Ref<s32> scheduler_running_audio_task() { return *P<s32>(addr::scheduler_running_audio_task); }
inline Ref<P<void>> scheduler_running_gfx_task() { return *P<P<void>>(addr::scheduler_running_gfx_task); }
inline Ref<P<void>> frame_scheduler_ptr() { return *P<P<void>>(addr::frame_scheduler_ptr); }
inline Cell<u16, CellMode::Native> scheduler_reset_state() { return Cell<u16, CellMode::Native>(&state::tier1().wave5_perm.scheduler_reset_state); }
inline Cell<u16, CellMode::Native> frame_budget() { return Cell<u16, CellMode::Native>(&state::tier1().wave5_perm.frame_budget); }
inline Ref<s32> graphics_task_record_ptrs() { return *P<s32>(addr::graphics_task_record_ptrs); }
inline Ref<s32> graphics_main_thread_obj() { return *P<s32>(addr::graphics_main_thread_obj); }

// === Display Lists & Video: graphics client [0x80060AA0 - 0x80062BE0] ===
//     graphics scheduler client and queues, VI mode copy, draw lists, point light, camera matrix
inline Ref<s32> graphics_scheduler_client() { return *P<s32>(addr::graphics_scheduler_client); }
inline Ref<s32> graphics_client_queue() { return *P<s32>(addr::graphics_client_queue); }
inline Ref<s32> graphics_client_messages() { return *P<s32>(addr::graphics_client_messages); }
inline Ref<s32> graphics_request_queue() { return *P<s32>(addr::graphics_request_queue); }
inline Ref<s32> graphics_request_message() { return *P<s32>(addr::graphics_request_message); }
inline Ref<s32> graphics_reply_queue() { return *P<s32>(addr::graphics_reply_queue); }
inline Ref<s32> graphics_reply_message() { return *P<s32>(addr::graphics_reply_message); }
inline Ref<s32> graphics_task_frame() { return *P<s32>(addr::graphics_task_frame); }
inline Ref<s32> vi_mode_copy() { return *P<s32>(addr::vi_mode_copy); }
inline Ref<s32> vi_mode_copy_width() { return *P<s32>(addr::vi_mode_copy_width); }
inline Ref<s32> vi_mode_copy_x_scale() { return *P<s32>(addr::vi_mode_copy_x_scale); }
inline Ref<s32> vi_mode_copy_field1_origin() { return *P<s32>(addr::vi_mode_copy_field1_origin); }
inline Ref<s32> vi_mode_copy_field2_origin() { return *P<s32>(addr::vi_mode_copy_field2_origin); }
inline Cell<s32, CellMode::Native> scene_record_block() { return Cell<s32, CellMode::Native>(&state::tier1().wave5_perm.scene_record_block); }
inline Cell<s16, CellMode::Native> draw_list_counts() { return Cell<s16, CellMode::Native>(&state::tier1().wave5_perm.draw_list_counts); }
inline Cell<s16, CellMode::Native> draw_list_count() { return Cell<s16, CellMode::Native>(&state::tier1().wave5_perm.draw_list_count); }
inline Ref<s16> draw_group_count() { return *P<s16>(addr::draw_group_count); }
inline Ref<s32> frame_draw_object_tags() { return *P<s32>(addr::frame_draw_object_tags); }
inline Cell<f32, CellMode::Native> point_light_strength() { return Cell<f32, CellMode::Native>(&state::tier1().wave5_perm.point_light_strength); }
inline Cell<f32, CellMode::Native> point_light_base() { return Cell<f32, CellMode::Native>(&state::tier1().wave5_perm.point_light_base); }
inline Ref<f32> point_light_x() { return *P<f32>(addr::point_light_x); }
inline Ref<f32> point_light_y() { return *P<f32>(addr::point_light_y); }
inline Ref<f32> point_light_z() { return *P<f32>(addr::point_light_z); }
inline Ref<s32> colour_tint_amounts() { return *P<s32>(addr::colour_tint_amounts); }
inline Ref<s32> colour_tint_signs() { return *P<s32>(addr::colour_tint_signs); }
inline Ref<f32> camera_matrix() { return *P<f32>(addr::camera_matrix); }
inline Ref<f32> camera_matrix_2() { return *P<f32>(addr::camera_matrix_2); }
inline Ref<f32> camera_matrix_4() { return *P<f32>(addr::camera_matrix_4); }
inline Ref<f32> camera_matrix_6() { return *P<f32>(addr::camera_matrix_6); }
inline Ref<f32> camera_matrix_8() { return *P<f32>(addr::camera_matrix_8); }
inline Ref<f32> camera_matrix_10() { return *P<f32>(addr::camera_matrix_10); }
inline Ref<f32> camera_matrix_12() { return *P<f32>(addr::camera_matrix_12); }
inline Ref<f32> camera_matrix_14() { return *P<f32>(addr::camera_matrix_14); }

// === Sound ROM Blocks, Flash Save & Paks [0x80062BF0 - 0x80063544] ===
//     sound ROM blocks, volume levels, ROM file table, flash header and page buffers, Transfer Pak, SI queues, Rumble Pak state
inline Ref<s32> sound_rom_block_1() { return *P<s32>(addr::sound_rom_block_1); }
inline Ref<s32> sound_rom_block_2() { return *P<s32>(addr::sound_rom_block_2); }
inline Ref<s32> sound_rom_block_3() { return *P<s32>(addr::sound_rom_block_3); }
inline Cell<s32, CellMode::Native> music_bank() { return Cell<s32, CellMode::Native>(&state::tier1().wave5_perm.music_bank); }
inline Ref<s32> sound_rom_block_5() { return *P<s32>(addr::sound_rom_block_5); }
inline Cell<s16, CellMode::Native> volume_level() { return Cell<s16, CellMode::Native>(&state::tier1().wave5_perm.volume_level); }
inline Cell<s16, CellMode::Native> second_volume_level() { return Cell<s16, CellMode::Native>(&state::tier1().wave5_perm.second_volume_level); }
inline Cell<s32, CellMode::Native> rom_file_table() { return Cell<s32, CellMode::Native>(&state::tier1().wave5_perm.rom_file_table); }
inline Cell<s32, CellMode::Native> rom_file_sizes() { return Cell<s32, CellMode::Native>(&state::tier1().wave5_perm.rom_file_sizes); }
inline Cell<s32, CellMode::Native> flash_save_image() { return Cell<s32, CellMode::Native>(&state::tier1().wave5_perm.flash_save_image); }
inline Cell<s32, CellMode::Native> flash_save_size() { return Cell<s32, CellMode::Native>(&state::tier1().wave5_perm.flash_save_size); }
inline Ref<s16> flash_header_last_page() { return *P<s16>(addr::flash_header_last_page); }
inline Ref<s16> flash_header_kind() { return *P<s16>(addr::flash_header_kind); }
inline Ref<s32> flash_header_generation() { return *P<s32>(addr::flash_header_generation); }
inline Ref<u32> flash_header_write_count() { return *P<u32>(addr::flash_header_write_count); }
inline Ref<s32> flash_header_format_id() { return *P<s32>(addr::flash_header_format_id); }
inline Ref<s16> flash_header_first_block_page() { return *P<s16>(addr::flash_header_first_block_page); }
inline Ref<s16> flash_header_resume_page() { return *P<s16>(addr::flash_header_resume_page); }
inline Ref<s16> flash_header_block_count() { return *P<s16>(addr::flash_header_block_count); }
inline Ref<s16> flash_read_buffer() { return *P<s16>(addr::flash_read_buffer); }
inline Ref<s16> flash_read_page_kind() { return *P<s16>(addr::flash_read_page_kind); }
inline Ref<s32> flash_read_page_checksum() { return *P<s32>(addr::flash_read_page_checksum); }
inline Ref<u32> flash_read_page_data() { return *P<u32>(addr::flash_read_page_data); }
inline Ref<u32> flash_read_page_write_count() { return *P<u32>(addr::flash_read_page_write_count); }
inline Ref<s16> flash_write_buffer() { return *P<s16>(addr::flash_write_buffer); }
inline Ref<s16> flash_write_page_block() { return *P<s16>(addr::flash_write_page_block); }
inline Ref<s32> flash_write_page_checksum() { return *P<s32>(addr::flash_write_page_checksum); }
inline Ref<s32> flash_write_page_data() { return *P<s32>(addr::flash_write_page_data); }
inline Ref<s32> flash_io_message() { return *P<s32>(addr::flash_io_message); }
inline Ref<s32> flash_queue_message() { return *P<s32>(addr::flash_queue_message); }
inline Ref<s32> flash_message_queue() { return *P<s32>(addr::flash_message_queue); }
inline Ref<s32> flash_received_message() { return *P<s32>(addr::flash_received_message); }
inline Ref<s16> flash_oldest_page() { return *P<s16>(addr::flash_oldest_page); }
inline Ref<s16> flash_resume_page() { return *P<s16>(addr::flash_resume_page); }
inline Ref<u16> flash_next_page() { return *P<u16>(addr::flash_next_page); }
inline Ref<s16> flash_block_map() { return *P<s16>(addr::flash_block_map); }
inline Ref<s32> transfer_pak_cart_id() { return *P<s32>(addr::transfer_pak_cart_id); }
inline Ref<u8> transfer_pak_cart_title() { return *P<u8>(addr::transfer_pak_cart_title); }
inline Ref<u16> transfer_pak_cart_company() { return *P<u16>(addr::transfer_pak_cart_company); }
inline Ref<s32> transfer_pak_result() { return *P<s32>(addr::transfer_pak_result); }
inline Ref<u8> transfer_pak_status() { return *P<u8>(addr::transfer_pak_status); }
inline Ref<s32> gb_cart_ram_command() { return *P<s32>(addr::gb_cart_ram_command); }
inline Ref<s8> gb_pak_write_last_byte() { return *P<s8>(addr::gb_pak_write_last_byte); }
inline Ref<s32> controller_read_pads() { return *P<s32>(addr::controller_read_pads); }
inline Ref<u8> controller_read_stick_x() { return *P<u8>(addr::controller_read_stick_x); }
inline Ref<u8> controller_read_stick_y() { return *P<u8>(addr::controller_read_stick_y); }
inline Ref<u8> controller_read_error() { return *P<u8>(addr::controller_read_error); }
inline Ref<s32> si_event_queue() { return *P<s32>(addr::si_event_queue); }
inline Ref<s32> si_event_message() { return *P<s32>(addr::si_event_message); }
inline Ref<u16> controller_statuses() { return *P<u16>(addr::controller_statuses); }
inline Ref<u8> active_controllers() { return *P<u8>(addr::active_controllers); }
inline Ref<u8> wanted_controllers() { return *P<u8>(addr::wanted_controllers); }
inline Ref<s8> shared_lock_taken() { return *P<s8>(addr::shared_lock_taken); }
inline Ref<u8> rumble_paks_found() { return *P<u8>(addr::rumble_paks_found); }
inline Ref<s8> rumble_states() { return *P<s8>(addr::rumble_states); }
inline Ref<s8> rumble_motor_reinit() { return *P<s8>(addr::rumble_motor_reinit); }
inline Ref<s8> rumble_timers() { return *P<s8>(addr::rumble_timers); }

// === Text, Fonts & Camera Work Data [0x80063550 - 0x80069F00] ===
//     bit reader / writer, text escapes and colour, fixed font glyphs, camera eye, mesh headers, morph points
inline Ref<s16> bit_writer_byte() { return *P<s16>(addr::bit_writer_byte); }
inline Ref<u16> bit_writer_bit() { return *P<u16>(addr::bit_writer_bit); }
inline Ref<s16> bit_reader_byte() { return *P<s16>(addr::bit_reader_byte); }
inline Ref<u16> bit_reader_bit() { return *P<u16>(addr::bit_reader_bit); }
inline Ref<s32> text_escape_icons() { return *P<s32>(addr::text_escape_icons); }
inline Ref<s32> fixed_font_glyphs() { return *P<s32>(addr::fixed_font_glyphs); }
inline Ref<s32> fixed_font_glyphs_alt() { return *P<s32>(addr::fixed_font_glyphs_alt); }
inline Ref<s32> proportional_font_glyphs() { return *P<s32>(addr::proportional_font_glyphs); }
inline Ref<s32> wide_character_table() { return *P<s32>(addr::wide_character_table); }
inline Cell<u8, CellMode::Native> text_current_colour() { return Cell<u8, CellMode::Native>(&state::tier1().wave5_perm.text_current_colour); }
inline Cell<u8, CellMode::Native> text_glyph_colour() { return Cell<u8, CellMode::Native>(&state::tier1().wave5_perm.text_glyph_colour); }
inline Cell<u8, CellMode::Native> text_outline_colour() { return Cell<u8, CellMode::Native>(&state::tier1().wave5_perm.text_outline_colour); }
inline Cell<s32, CellMode::Native> text_slant_rows() { return Cell<s32, CellMode::Native>(&state::tier1().wave5_perm.text_slant_rows); }
inline Ref<s32> roster_dummy_costume_record() { return *P<s32>(addr::roster_dummy_costume_record); }
inline Ref<s32> roster_dummy_moveset() { return *P<s32>(addr::roster_dummy_moveset); }
inline Ref<s32> camera_perspective_matrix() { return *P<s32>(addr::camera_perspective_matrix); }
inline Ref<s32> camera_look_at_matrix() { return *P<s32>(addr::camera_look_at_matrix); }
inline Cell<f32, CellMode::Native> camera_eye_x() { return native_cell(&state::tier1().camera_mode.rendered_eye[0]); }
inline Cell<f32, CellMode::Native> camera_eye_y() { return native_cell(&state::tier1().camera_mode.rendered_eye[1]); }
inline Cell<f32, CellMode::Native> camera_eye_z() { return native_cell(&state::tier1().camera_mode.rendered_eye[2]); }
inline Cell<f32, CellMode::Native> camera_target_x() { return native_cell(&state::tier1().camera_mode.rendered_target[0]); }
inline Cell<f32, CellMode::Native> camera_target_y() { return native_cell(&state::tier1().camera_mode.rendered_target[1]); }
inline Cell<f32, CellMode::Native> camera_target_z() { return native_cell(&state::tier1().camera_mode.rendered_target[2]); }
inline Ref<s32> mesh_file_buffer() { return *P<s32>(addr::mesh_file_buffer); }
inline Ref<u8> mesh_header_point_count() { return *P<u8>(addr::mesh_header_point_count); }
inline Ref<u8> mesh_header_triangle_count() { return *P<u8>(addr::mesh_header_triangle_count); }
inline Ref<u8> mesh_header_group_sizes() { return *P<u8>(addr::mesh_header_group_sizes); }
inline Ref<P<s16>> morph_points_a() { return *P<P<s16>>(addr::morph_points_a); }
inline Ref<P<s16>> morph_points_b() { return *P<P<s16>>(addr::morph_points_b); }

// === Animation, Rumble Queue & Hand Meshes [0x80069F10 - 0x80076D20] ===
//     bone keys, animation headers and records, rumble queue, hand mesh pools, shared part palette
inline Ref<f32> bone_key_last_x() { return *P<f32>(addr::bone_key_last_x); }
inline Ref<f32> bone_key_last_y() { return *P<f32>(addr::bone_key_last_y); }
inline Ref<f32> bone_key_last_z() { return *P<f32>(addr::bone_key_last_z); }
inline Cell<s32, CellMode::Native> anim_headers() { return Cell<s32, CellMode::Native>(&state::tier1().wave5_perm.anim_headers); }
inline Cell<s32, CellMode::Native> anim_records() { return Cell<s32, CellMode::Native>(&state::tier1().wave5_perm.anim_records); }
inline Ref<s16> rumble_last_stop() { return *P<s16>(addr::rumble_last_stop); }
inline Ref<s32> sound_handles() { return *P<s32>(addr::sound_handles); }
inline Ref<s32> sound_handles_46() { return *P<s32>(addr::sound_handles_46); }
inline Ref<s32> crowd_cue_rotating_handles() { return *P<s32>(addr::crowd_cue_rotating_handles); }
inline Ref<s8> rumble_queue() { return *P<s8>(addr::rumble_queue); }
inline Ref<s8> rumble_queue_on_frames() { return *P<s8>(addr::rumble_queue_on_frames); }
inline Ref<s8> rumble_queue_off_frames() { return *P<s8>(addr::rumble_queue_off_frames); }
inline Ref<s8> rumble_queue_countdown() { return *P<s8>(addr::rumble_queue_countdown); }
inline Ref<s8> rumble_queue_pulses_1() { return *P<s8>(addr::rumble_queue_pulses_1); }
inline Ref<s8> rumble_queue_on_frames_1() { return *P<s8>(addr::rumble_queue_on_frames_1); }
inline Ref<s8> rumble_queue_off_frames_1() { return *P<s8>(addr::rumble_queue_off_frames_1); }
inline Ref<s8> rumble_queue_countdown_1() { return *P<s8>(addr::rumble_queue_countdown_1); }
inline Ref<s8> rumble_queue_pulses_2() { return *P<s8>(addr::rumble_queue_pulses_2); }
inline Ref<s8> rumble_queue_on_frames_2() { return *P<s8>(addr::rumble_queue_on_frames_2); }
inline Ref<s8> rumble_queue_off_frames_2() { return *P<s8>(addr::rumble_queue_off_frames_2); }
inline Ref<s8> rumble_queue_countdown_2() { return *P<s8>(addr::rumble_queue_countdown_2); }
inline Ref<s8> rumble_queue_pulses_3() { return *P<s8>(addr::rumble_queue_pulses_3); }
inline Ref<s8> rumble_queue_on_frames_3() { return *P<s8>(addr::rumble_queue_on_frames_3); }
inline Ref<s8> rumble_queue_off_frames_3() { return *P<s8>(addr::rumble_queue_off_frames_3); }
inline Ref<s8> rumble_queue_countdown_3() { return *P<s8>(addr::rumble_queue_countdown_3); }
inline Ref<s32> hand_mesh_pool() { return *P<s32>(addr::hand_mesh_pool); }
inline Ref<s32> hand_pose_meshes_b() { return *P<s32>(addr::hand_pose_meshes_b); }
inline Ref<s32> hand_mesh_holders_b() { return *P<s32>(addr::hand_mesh_holders_b); }
inline Ref<s32> shared_part_palette() { return *P<s32>(addr::shared_part_palette); }

// === Arena & Models: live arena [0x80077C20 - 0x80082D58] ===
//     light flares, arena screens, ring object and parts, crowd, announce table, stage set, backstage pieces
inline Ref<s32> arena_light_flare_parts() { return *P<s32>(addr::arena_light_flare_parts); }
inline Ref<s32> arena_light_flare_heights() { return *P<s32>(addr::arena_light_flare_heights); }
inline Ref<s32> arena_light_flares_built() { return *P<s32>(addr::arena_light_flares_built); }
inline Ref<s32> arena_screen_root_bone() { return *P<s32>(addr::arena_screen_root_bone); }
inline Ref<s32> arena_screen_bones_hidden() { return *P<s32>(addr::arena_screen_bones_hidden); }
inline Ref<s32> arena_screen_bone_1_hidden() { return *P<s32>(addr::arena_screen_bone_1_hidden); }
inline Ref<s32> arena_screen_bone_4() { return *P<s32>(addr::arena_screen_bone_4); }
inline Ref<s32> arena_screen_bone_5() { return *P<s32>(addr::arena_screen_bone_5); }
inline Ref<s32> arena_screen_bone_6() { return *P<s32>(addr::arena_screen_bone_6); }
inline Ref<s32> arena_screen_bone_7() { return *P<s32>(addr::arena_screen_bone_7); }
inline Ref<P<void>> ring_object() { return *P<P<void>>(addr::ring_object); }
inline Ref<s8> arena_stage_hidden() { return *P<s8>(addr::arena_stage_hidden); }
inline Ref<s32> arena_ring_bone_matrix() { return *P<s32>(addr::arena_ring_bone_matrix); }
inline Ref<u8> arena_ring_bone_3_hidden() { return *P<u8>(addr::arena_ring_bone_3_hidden); }
inline Ref<s32> arena_ring_bones_15() { return *P<s32>(addr::arena_ring_bones_15); }
inline Ref<s32> arena_ring_parts() { return *P<s32>(addr::arena_ring_parts); }
inline Cell<s32, CellMode::Native> arena_one_part_group_list() { return Cell<s32, CellMode::Native>(&state::tier1().wave5_perm.arena_one_part_group_list); }
inline Ref<s32> arena_one_part_group() { return *P<s32>(addr::arena_one_part_group); }
inline Ref<s32> arena_eight_part_group_list() { return *P<s32>(addr::arena_eight_part_group_list); }
inline Ref<s32> arena_eight_part_group() { return *P<s32>(addr::arena_eight_part_group); }
inline Cell<s32, CellMode::Native> arena_two_part_group_list() { return Cell<s32, CellMode::Native>(&state::tier1().wave5_perm.arena_two_part_group_list); }
inline Ref<s32> arena_two_part_group() { return *P<s32>(addr::arena_two_part_group); }
inline Ref<s32> arena_extra_piece_bone() { return *P<s32>(addr::arena_extra_piece_bone); }
inline Ref<u8> arena_extra_piece_hidden() { return *P<u8>(addr::arena_extra_piece_hidden); }
inline Cell<s32, CellMode::Native> arena_extra_piece_pool() { return Cell<s32, CellMode::Native>(&state::tier1().wave5_perm.arena_extra_piece_pool); }
inline Ref<s32> arena_extra_piece_group() { return *P<s32>(addr::arena_extra_piece_group); }
inline Ref<s32> stage_set_bones() { return *P<s32>(addr::stage_set_bones); }
inline Ref<s32> arena_stage_set_bone_flags() { return *P<s32>(addr::arena_stage_set_bone_flags); }
inline Ref<s32> stage_set_bone_matrix() { return *P<s32>(addr::stage_set_bone_matrix); }
inline Ref<s32> stage_set_parts() { return *P<s32>(addr::stage_set_parts); }
inline Ref<s32> arena_crowd_bone() { return *P<s32>(addr::arena_crowd_bone); }
inline Ref<u8> arena_crowd_bone_hidden() { return *P<u8>(addr::arena_crowd_bone_hidden); }
inline Cell<s32, CellMode::Native> arena_stage_objects_pool() { return Cell<s32, CellMode::Native>(&state::tier1().wave5_perm.arena_stage_objects_pool); }
inline Ref<s32> arena_stage_set_parts_group() { return *P<s32>(addr::arena_stage_set_parts_group); }
inline Ref<s32> announce_table_bones() { return *P<s32>(addr::announce_table_bones); }
inline Ref<s32> announce_table_bone_flags() { return *P<s32>(addr::announce_table_bone_flags); }
inline Ref<s32> announce_table_parts() { return *P<s32>(addr::announce_table_parts); }
inline Ref<s32> stage_trio_bones() { return *P<s32>(addr::stage_trio_bones); }
inline Ref<s32> stage_trio_bone_flags() { return *P<s32>(addr::stage_trio_bone_flags); }
inline Ref<s32> stage_trio_parts() { return *P<s32>(addr::stage_trio_parts); }
inline Ref<s32> stage_set_root_bone() { return *P<s32>(addr::stage_set_root_bone); }
inline Ref<s32> stage_set_root_bone_hidden() { return *P<s32>(addr::stage_set_root_bone_hidden); }
inline Ref<s32> arena_screen_pairs_1() { return *P<s32>(addr::arena_screen_pairs_1); }
inline Ref<s32> arena_screen_pairs_2() { return *P<s32>(addr::arena_screen_pairs_2); }
inline Ref<s32> arena_screen_pairs_3() { return *P<s32>(addr::arena_screen_pairs_3); }
inline Ref<s32> arena_screen_pairs_4() { return *P<s32>(addr::arena_screen_pairs_4); }
inline Cell<f32, CellMode::Native> ring_bounce_target() { return Cell<f32, CellMode::Native>(&state::tier1().wave5_perm.ring_bounce_target); }
inline Cell<f32, CellMode::Native> ring_bounce_current() { return Cell<f32, CellMode::Native>(&state::tier1().wave5_perm.ring_bounce_current); }
inline Cell<f32, CellMode::Native> ring_bounce_step() { return Cell<f32, CellMode::Native>(&state::tier1().wave5_perm.ring_bounce_step); }
inline Ref<s8> break_table_state() { return *P<s8>(addr::break_table_state); }
inline Ref<u32> ring_bone_count() { return *P<u32>(addr::ring_bone_count); }
inline Ref<s16> arena_shake_frames() { return *P<s16>(addr::arena_shake_frames); }
inline Ref<s8> arena_models_built() { return *P<s8>(addr::arena_models_built); }
inline Ref<s8> close_scene_built() { return *P<s8>(addr::close_scene_built); }
inline Cell<s16, CellMode::Native> arena_area() { return native_cell(&state::tier1().match_progress.arena_area); }
inline Ref<u16> announce_table_loaded() { return *P<u16>(addr::announce_table_loaded); }
inline Ref<u32> arena_frame_count() { return *P<u32>(addr::arena_frame_count); }
inline Ref<s32> stage_quintet_bones() { return *P<s32>(addr::stage_quintet_bones); }
inline Ref<s32> backstage_break_piece_bones() { return *P<s32>(addr::backstage_break_piece_bones); }
inline Ref<s32> backstage_break_piece_hidden() { return *P<s32>(addr::backstage_break_piece_hidden); }

// === Arena & Models: ropes, ringside, ladder, object pools [0x80083FD8 - 0x80089040] ===
//     break state, ring rope bones and rope push, ringside objects, object model pools and parts, texture animation, shadows, ladder legs
inline Ref<u32> break_frame_count() { return *P<u32>(addr::break_frame_count); }
inline Ref<u16> break_phase() { return *P<u16>(addr::break_phase); }
inline Ref<s16> closeup_scene_index() { return *P<s16>(addr::closeup_scene_index); }
inline Ref<s16> break_slow() { return *P<s16>(addr::break_slow); }
inline Ref<s16> break_slow_countdown() { return *P<s16>(addr::break_slow_countdown); }
inline Ref<u8> ring_rope_bone_flags() { return *P<u8>(addr::ring_rope_bone_flags); }
inline Ref<s32> ring_rope_bone_matrix() { return *P<s32>(addr::ring_rope_bone_matrix); }
inline Ref<s32> ring_side_rope_objects() { return *P<s32>(addr::ring_side_rope_objects); }
inline Ref<s32> ring_side_rope_bends() { return *P<s32>(addr::ring_side_rope_bends); }
inline Cell<s16, CellMode::Native> rope_push_kind() { return Cell<s16, CellMode::Native>(&state::rope_push_ref(addr::rope_push_kind).kind); }
inline Cell<s16, CellMode::Native> rope_bounce_countdown() { return Cell<s16, CellMode::Native>(&state::rope_push_ref(addr::rope_push_kind).frames); }
inline BitCastCell<f32, s32> rope_push_place() { return BitCastCell<f32, s32>(&state::rope_push_ref(addr::rope_push_kind).place); }
inline Cell<f32, CellMode::Native> rope_bounce_offset() { return Cell<f32, CellMode::Native>(&state::rope_push_ref(addr::rope_push_kind).current_y); }
inline Cell<f32, CellMode::Native> rope_push_current_z() { return Cell<f32, CellMode::Native>(&state::rope_push_ref(addr::rope_push_kind).current_z); }
inline Cell<f32, CellMode::Native> rope_swing() { return Cell<f32, CellMode::Native>(&state::rope_push_ref(addr::rope_push_kind).target_y); }
inline Cell<f32, CellMode::Native> rope_swing_z() { return Cell<f32, CellMode::Native>(&state::rope_push_ref(addr::rope_push_kind).target_z); }
inline Cell<f32, CellMode::Native> rope_bounce_speed() { return Cell<f32, CellMode::Native>(&state::rope_push_ref(addr::rope_push_kind).step_y); }
inline Cell<f32, CellMode::Native> rope_bounce_speed_b() { return Cell<f32, CellMode::Native>(&state::rope_push_ref(addr::rope_push_kind).step_z); }
inline Ref<s16> rope_holder_slot() { return *P<s16>(addr::rope_holder_slot); }
inline Ref<s16> rope_holder_limb() { return *P<s16>(addr::rope_holder_limb); }
inline Ref<s32> ring_side_faces_camera_table() { return *P<s32>(addr::ring_side_faces_camera_table); }
inline Ref<s32> ringside_objects_root_bone() { return *P<s32>(addr::ringside_objects_root_bone); }
inline Ref<s32> ringside_objects_root_child() { return *P<s32>(addr::ringside_objects_root_child); }
inline Ref<s32> ladder_piece_a_bone() { return *P<s32>(addr::ladder_piece_a_bone); }
inline Ref<s32> ladder_piece_a_bone_next() { return *P<s32>(addr::ladder_piece_a_bone_next); }
inline Ref<P<void>> ladder_piece_a() { return *P<P<void>>(addr::ladder_piece_a); }
inline Ref<s32> ladder_piece_a_matrix() { return *P<s32>(addr::ladder_piece_a_matrix); }
inline Ref<s32> ringside_bone_b() { return *P<s32>(addr::ringside_bone_b); }
inline Ref<s32> ringside_bone_b_next() { return *P<s32>(addr::ringside_bone_b_next); }
inline Ref<P<void>> ladder_piece_b() { return *P<P<void>>(addr::ladder_piece_b); }
inline Ref<s32> ladder_leg_matrix_b() { return *P<s32>(addr::ladder_leg_matrix_b); }
inline Ref<s32> object_model_pools() { return *P<s32>(addr::object_model_pools); }
inline Ref<s32> object_model_pool_1() { return *P<s32>(addr::object_model_pool_1); }
inline Ref<s32> object_model_pool_2() { return *P<s32>(addr::object_model_pool_2); }
inline Ref<s32> object_model_pool_3() { return *P<s32>(addr::object_model_pool_3); }
inline Ref<s32> object_model_pool_4() { return *P<s32>(addr::object_model_pool_4); }
inline Ref<s32> object_model_pool_5() { return *P<s32>(addr::object_model_pool_5); }
inline Ref<s32> object_model_pool_6() { return *P<s32>(addr::object_model_pool_6); }
inline Ref<s32> object_model_pool_7() { return *P<s32>(addr::object_model_pool_7); }
inline Ref<s32> object_model_pool_8() { return *P<s32>(addr::object_model_pool_8); }
inline Ref<s32> object_model_pool_9() { return *P<s32>(addr::object_model_pool_9); }
inline Ref<s32> object_model_pools_10() { return *P<s32>(addr::object_model_pools_10); }
inline Ref<s32> object_model_pools_last() { return *P<s32>(addr::object_model_pools_last); }
inline Ref<s32> object_model_pools_12() { return *P<s32>(addr::object_model_pools_12); }
inline Ref<s32> object_model_pools_13() { return *P<s32>(addr::object_model_pools_13); }
inline Ref<s32> object_model_pools_14() { return *P<s32>(addr::object_model_pools_14); }
inline Ref<s32> object_model_pools_15() { return *P<s32>(addr::object_model_pools_15); }
inline Ref<s32> object_model_pools_16() { return *P<s32>(addr::object_model_pools_16); }
inline Ref<s32> object_model_pools_17() { return *P<s32>(addr::object_model_pools_17); }
inline Ref<s32> object_model_pools_18() { return *P<s32>(addr::object_model_pools_18); }
inline Ref<s32> object_model_pools_19() { return *P<s32>(addr::object_model_pools_19); }
inline Ref<s32> object_model_pools_20() { return *P<s32>(addr::object_model_pools_20); }
inline Ref<s32> object_model_pool_b() { return *P<s32>(addr::object_model_pool_b); }
inline Ref<s32> object_model_pool_c() { return *P<s32>(addr::object_model_pool_c); }
inline Ref<s32> object_model_pools_23() { return *P<s32>(addr::object_model_pools_23); }
inline Ref<s32> object_model_pools_24() { return *P<s32>(addr::object_model_pools_24); }
inline Ref<s32> ringside_pool_handle() { return *P<s32>(addr::ringside_pool_handle); }
inline Ref<s32> object_model_pools_26() { return *P<s32>(addr::object_model_pools_26); }
inline Ref<s32> object_model_pools_27() { return *P<s32>(addr::object_model_pools_27); }
inline Ref<s32> object_model_pools_28() { return *P<s32>(addr::object_model_pools_28); }
inline Ref<s32> object_model_pools_29() { return *P<s32>(addr::object_model_pools_29); }
inline Ref<s32> object_model_parts() { return *P<s32>(addr::object_model_parts); }
inline Ref<s32> object_model_parts_1() { return *P<s32>(addr::object_model_parts_1); }
inline Ref<s32> object_model_parts_2() { return *P<s32>(addr::object_model_parts_2); }
inline Ref<s32> object_model_parts_3() { return *P<s32>(addr::object_model_parts_3); }
inline Ref<s32> object_model_parts_4() { return *P<s32>(addr::object_model_parts_4); }
inline Ref<s32> object_model_parts_5() { return *P<s32>(addr::object_model_parts_5); }
inline Ref<s32> object_model_parts_6() { return *P<s32>(addr::object_model_parts_6); }
inline Ref<s32> object_model_parts_7() { return *P<s32>(addr::object_model_parts_7); }
inline Ref<s32> object_model_parts_8() { return *P<s32>(addr::object_model_parts_8); }
inline Ref<s32> object_model_parts_9() { return *P<s32>(addr::object_model_parts_9); }
inline Ref<s32> object_model_parts_10() { return *P<s32>(addr::object_model_parts_10); }
inline Ref<s32> object_model_parts_11() { return *P<s32>(addr::object_model_parts_11); }
inline Ref<s32> object_model_parts_12() { return *P<s32>(addr::object_model_parts_12); }
inline Ref<s32> object_model_parts_13() { return *P<s32>(addr::object_model_parts_13); }
inline Ref<s32> object_model_parts_14() { return *P<s32>(addr::object_model_parts_14); }
inline Ref<s32> object_model_parts_15() { return *P<s32>(addr::object_model_parts_15); }
inline Ref<s32> object_model_parts_16() { return *P<s32>(addr::object_model_parts_16); }
inline Ref<s32> object_model_parts_17() { return *P<s32>(addr::object_model_parts_17); }
inline Ref<s32> object_model_parts_18() { return *P<s32>(addr::object_model_parts_18); }
inline Ref<s32> object_model_parts_20() { return *P<s32>(addr::object_model_parts_20); }
inline Ref<s32> object_model_parts_21() { return *P<s32>(addr::object_model_parts_21); }
inline Ref<s32> object_model_parts_19() { return *P<s32>(addr::object_model_parts_19); }
inline Ref<s32> belt_model_parts() { return *P<s32>(addr::belt_model_parts); }
inline Ref<s32> object_model_parts_23() { return *P<s32>(addr::object_model_parts_23); }
inline Ref<s32> object_model_parts_24() { return *P<s32>(addr::object_model_parts_24); }
inline Ref<s32> ringside_pool_parts() { return *P<s32>(addr::ringside_pool_parts); }
inline Ref<s32> object_model_parts_26() { return *P<s32>(addr::object_model_parts_26); }
inline Ref<s32> object_model_parts_27() { return *P<s32>(addr::object_model_parts_27); }
inline Ref<s32> object_model_parts_28() { return *P<s32>(addr::object_model_parts_28); }
inline Ref<s32> object_model_parts_29() { return *P<s32>(addr::object_model_parts_29); }
inline Ref<s32> object_anim_display_lists() { return *P<s32>(addr::object_anim_display_lists); }
inline Ref<s8> object_texture_anim_list_index() { return *P<s8>(addr::object_texture_anim_list_index); }
inline Ref<u8> object_texture_anim_number() { return *P<u8>(addr::object_texture_anim_number); }
inline Ref<s8> object_texture_anim_frame() { return *P<s8>(addr::object_texture_anim_frame); }
inline Ref<s8> match_object_texture_timer() { return *P<s8>(addr::match_object_texture_timer); }
inline Ref<s32> object_texture_quad_vertices() { return *P<s32>(addr::object_texture_quad_vertices); }
inline Ref<s32> object_texture_quad_vertices_1() { return *P<s32>(addr::object_texture_quad_vertices_1); }
inline Ref<s32> object_texture_quad_vertices_2() { return *P<s32>(addr::object_texture_quad_vertices_2); }
inline Ref<s32> object_texture_quad_vertices_3() { return *P<s32>(addr::object_texture_quad_vertices_3); }
inline Ref<s32> object_texture_frame_loads() { return *P<s32>(addr::object_texture_frame_loads); }
inline Ref<s32> object_texture_frame_palettes() { return *P<s32>(addr::object_texture_frame_palettes); }
inline Ref<s8> match_object_texture_variant() { return *P<s8>(addr::match_object_texture_variant); }
inline Ref<s8> match_object_texture_variant_6() { return *P<s8>(addr::match_object_texture_variant_6); }
inline Ref<s32> model_shadow_picture_a() { return *P<s32>(addr::model_shadow_picture_a); }
inline Ref<s32> model_shadow_picture_b() { return *P<s32>(addr::model_shadow_picture_b); }
inline Ref<s32> model_shadow_quad_lists() { return *P<s32>(addr::model_shadow_quad_lists); }
inline Ref<s32> model_shadow_quad_list_2() { return *P<s32>(addr::model_shadow_quad_list_2); }
inline Ref<s32> match_object_quad_vertices() { return *P<s32>(addr::match_object_quad_vertices); }
inline Ref<s32> match_object_quad_vertices_1() { return *P<s32>(addr::match_object_quad_vertices_1); }
inline Ref<s32> match_object_quad_vertices_2() { return *P<s32>(addr::match_object_quad_vertices_2); }
inline Ref<s32> match_object_quad_vertices_3() { return *P<s32>(addr::match_object_quad_vertices_3); }
inline Ref<s32> ringside_single_bone() { return *P<s32>(addr::ringside_single_bone); }
inline Ref<s32> ringside_single_draw_object() { return *P<s32>(addr::ringside_single_draw_object); }
inline Ref<s32> ladder_match_piece_matrix() { return *P<s32>(addr::ladder_match_piece_matrix); }
inline Ref<s32> ringside_single_parts() { return *P<s32>(addr::ringside_single_parts); }
inline Ref<s32> ringside_pool_handle_2() { return *P<s32>(addr::ringside_pool_handle_2); }
inline Ref<f32> ladder_legs_angle() { return *P<f32>(addr::ladder_legs_angle); }
inline Ref<s16> ladder_legs_fold() { return *P<s16>(addr::ladder_legs_fold); }
inline Ref<u8> ladder_legs_rate() { return *P<u8>(addr::ladder_legs_rate); }
inline Ref<s8> ladder_legs_swinging() { return *P<s8>(addr::ladder_legs_swinging); }
inline Ref<s32> main_game_thread() { return *P<s32>(addr::main_game_thread); }

// === Sound Driver & Audio DMA [0x8008D1F0 - 0x8008E730] ===
//     sound channels and voices, default banks, command ring, audio DMA requests, audio buffers, PI / SI access buffers
inline Ref<s32> main_game_thread_stack_top() { return *P<s32>(addr::main_game_thread_stack_top); }
inline Ref<s32> sound_channel_count() { return *P<s32>(addr::sound_channel_count); }
inline Ref<s32> sound_voices() { return *P<s32>(addr::sound_voices); }
inline Ref<s32> sound_channels() { return *P<s32>(addr::sound_channels); }
inline Ref<P<void>> sound_channels_b() { return *P<P<void>>(addr::sound_channels_b); }
inline Ref<s32> sound_frame_rate() { return *P<s32>(addr::sound_frame_rate); }
inline Ref<s32> sound_frame_microseconds() { return *P<s32>(addr::sound_frame_microseconds); }
inline Ref<s16> sound_master_level_1() { return *P<s16>(addr::sound_master_level_1); }
inline Ref<s16> sound_master_level_2() { return *P<s16>(addr::sound_master_level_2); }
inline Ref<s32> sound_handle_counter() { return *P<s32>(addr::sound_handle_counter); }
inline Ref<s32> sound_random_state() { return *P<s32>(addr::sound_random_state); }
inline Ref<s32> wave_data_now() { return *P<s32>(addr::wave_data_now); }
inline Ref<s32> default_sample_bank() { return *P<s32>(addr::default_sample_bank); }
inline Ref<s32> sound_script_reverb_allowed() { return *P<s32>(addr::sound_script_reverb_allowed); }
inline Ref<s32> remembered_reverb_preset() { return *P<s32>(addr::remembered_reverb_preset); }
inline Ref<P<void>> default_sound_bank() { return *P<P<void>>(addr::default_sound_bank); }
inline Ref<P<void>> next_sound_bank() { return *P<P<void>>(addr::next_sound_bank); }
inline Ref<s32> sound_event_callback() { return *P<s32>(addr::sound_event_callback); }
inline Ref<s32> sound_command_read() { return *P<s32>(addr::sound_command_read); }
inline Ref<s32> sound_command_write() { return *P<s32>(addr::sound_command_write); }
inline Ref<s32> sound_command_ring_size() { return *P<s32>(addr::sound_command_ring_size); }
inline Ref<s32> sound_command_ring() { return *P<s32>(addr::sound_command_ring); }
inline Ref<s32> audio_dma_used() { return *P<s32>(addr::audio_dma_used); }
inline Cell<s32, CellMode::Native> audio_dma_free() { return Cell<s32, CellMode::Native>(&state::tier1().wave5_perm.audio_dma_free); }
inline Cell<s32, CellMode::Native> audio_dma_records() { return Cell<s32, CellMode::Native>(&state::tier1().wave5_perm.audio_dma_records); }
inline Cell<s32, CellMode::Native> audio_dma_requests() { return Cell<s32, CellMode::Native>(&state::tier1().wave5_perm.audio_dma_requests); }
inline Cell<s32, CellMode::Native> audio_dma_messages() { return Cell<s32, CellMode::Native>(&state::tier1().wave5_perm.audio_dma_messages); }
inline Cell<s32, CellMode::Native> audio_dma_length() { return Cell<s32, CellMode::Native>(&state::tier1().wave5_perm.audio_dma_length); }
inline Cell<s32, CellMode::Native> audio_dma_done_count() { return Cell<s32, CellMode::Native>(&state::tier1().wave5_perm.audio_dma_done_count); }
inline Ref<s32> audio_dma_message_queue() { return *P<s32>(addr::audio_dma_message_queue); }
inline Ref<s32> audio_dma_cart_handle() { return *P<s32>(addr::audio_dma_cart_handle); }
inline Ref<s32> audio_scheduler() { return *P<s32>(addr::audio_scheduler); }
inline Ref<s32> audio_manager() { return *P<s32>(addr::audio_manager); }
inline Ref<s32> audio_thread() { return *P<s32>(addr::audio_thread); }
inline Ref<s32> audio_thread_stack() { return *P<s32>(addr::audio_thread_stack); }
inline Cell<s32, CellMode::Native> audio_info_buffers() { return Cell<s32, CellMode::Native>(&state::tier1().wave5_perm.audio_info_buffers); }
inline Cell<s32, CellMode::Native> audio_command_lists() { return Cell<s32, CellMode::Native>(&state::tier1().wave5_perm.audio_command_lists); }
inline Ref<s32> audio_heap_record() { return *P<s32>(addr::audio_heap_record); }
inline Ref<s32> audio_heap_current() { return *P<s32>(addr::audio_heap_current); }
inline Ref<s32> audio_frame_samples() { return *P<s32>(addr::audio_frame_samples); }
inline Ref<s32> audio_frame_samples_small() { return *P<s32>(addr::audio_frame_samples_small); }
inline Ref<s32> audio_frame_samples_large() { return *P<s32>(addr::audio_frame_samples_large); }
inline Ref<u32> audio_frame_extra_samples() { return *P<u32>(addr::audio_frame_extra_samples); }
inline Ref<s32> pi_access_message_buffer() { return *P<s32>(addr::pi_access_message_buffer); }
inline Ref<s32> si_access_message_buffer() { return *P<s32>(addr::si_access_message_buffer); }

// === Match Flags & Rules: winner, money, move variants [0x8008FA60 - 0x80091C84] ===
//     winner slot, money, move variant bits, timer base, text textures
inline Cell<s32, CellMode::Native> winner_slot() { return native_cell(&state::tier1().match_progress.winner_slot); }
inline Cell<s32, CellMode::Native> money() { return Cell<s32, CellMode::Native>(&state::tier1().wave5_perm.money); }
inline Ref<s32> move_variant_bits() { return *P<s32>(addr::move_variant_bits); }
inline Ref<s32> move_variant_bits_1() { return *P<s32>(addr::move_variant_bits_1); }
inline Ref<s32> move_variant_bits_2() { return *P<s32>(addr::move_variant_bits_2); }
inline Ref<s32> move_variant_bits_3() { return *P<s32>(addr::move_variant_bits_3); }
inline Ref<s32> move_variant_bits_4() { return *P<s32>(addr::move_variant_bits_4); }
inline Ref<s32> move_variant_bits_5() { return *P<s32>(addr::move_variant_bits_5); }
inline Ref<s32> os_timer_base_counter() { return *P<s32>(addr::os_timer_base_counter); }
inline Cell<s32, CellMode::Native> text_textures() { return Cell<s32, CellMode::Native>(&state::tier1().wave5_perm.text_textures); }

// === Story & Championships [0x80091C88 - 0x8009EDD4] ===
//     tournament venue, rule choices, belt carriers, story chapter / phase / scene and cast, venue mode, entrant records, PIF buffer, PI handles
inline Ref<s32> tournament_venue() { return *P<s32>(addr::tournament_venue); }
inline Ref<s8> rule_choices() { return *P<s8>(addr::rule_choices); }
inline Ref<s8> hats_off() { return *P<s8>(addr::hats_off); }
inline Ref<s8> belt_carrier_titles() { return *P<s8>(addr::belt_carrier_titles); }
inline Ref<s8> belt_carrier_titles_1() { return *P<s8>(addr::belt_carrier_titles_1); }
inline Ref<s8> belt_carrier_titles_2() { return *P<s8>(addr::belt_carrier_titles_2); }
inline Ref<s8> belt_carrier_titles_3() { return *P<s8>(addr::belt_carrier_titles_3); }
inline Ref<u8> belt_carrier_costumes() { return *P<u8>(addr::belt_carrier_costumes); }
inline Cell<s32, CellMode::Native> match_flags() { return Cell<s32, CellMode::Native>(&state::tier1().match_setup.match_flags); }
inline Ref<s32> saved_progress_kind() { return *P<s32>(addr::saved_progress_kind); }
inline Ref<u8> story_chapter() { return *P<u8>(addr::story_chapter); }
inline Ref<u8> story_championship() { return *P<u8>(addr::story_championship); }
inline Ref<u8> scene_choice() { return *P<u8>(addr::scene_choice); }
inline Ref<u8> story_retries_used() { return *P<u8>(addr::story_retries_used); }
inline Ref<u16> story_node() { return *P<u16>(addr::story_node); }
inline Ref<u16> story_phase() { return *P<u16>(addr::story_phase); }
inline Ref<s32> story_money() { return *P<s32>(addr::story_money); }
inline Ref<s32> story_money_won() { return *P<s32>(addr::story_money_won); }
inline Ref<s32> story_money_before() { return *P<s32>(addr::story_money_before); }
inline Ref<u16> story_next_node() { return *P<u16>(addr::story_next_node); }
inline Ref<u16> story_scene() { return *P<u16>(addr::story_scene); }
inline Ref<u16> story_scene_victory_scene() { return *P<u16>(addr::story_scene_victory_scene); }
inline Ref<u16> story_champion() { return *P<u16>(addr::story_champion); }
inline Ref<u16> story_partner() { return *P<u16>(addr::story_partner); }
inline Ref<u16> story_participant() { return *P<u16>(addr::story_participant); }
inline Ref<u16> story_partner_participant() { return *P<u16>(addr::story_partner_participant); }
inline Ref<u16> story_previous_participant() { return *P<u16>(addr::story_previous_participant); }
inline Ref<u8> story_cast_costumes() { return *P<u8>(addr::story_cast_costumes); }
inline Ref<u8> story_partner_costume() { return *P<u8>(addr::story_partner_costume); }
inline Ref<u8> story_participant_costume() { return *P<u8>(addr::story_participant_costume); }
inline Ref<u8> story_partner_participant_costume() { return *P<u8>(addr::story_partner_participant_costume); }
inline Ref<u8> story_previous_participant_costume() { return *P<u8>(addr::story_previous_participant_costume); }
inline Ref<s32> story_champion_slot_extras() { return *P<s32>(addr::story_champion_slot_extras); }
inline Ref<s32> story_champion_slot_extras_1() { return *P<s32>(addr::story_champion_slot_extras_1); }
inline Ref<s32> story_node_now() { return *P<s32>(addr::story_node_now); }
inline Ref<s32> story_chapter_men() { return *P<s32>(addr::story_chapter_men); }
inline Ref<s8> story_chart_links_by_chapter() { return *P<s8>(addr::story_chart_links_by_chapter); }
inline Ref<u8> story_chart_links() { return *P<u8>(addr::story_chart_links); }
inline Ref<u8> story_nodes_seen() { return *P<u8>(addr::story_nodes_seen); }
inline Cell<u8, CellMode::Native> venue_mode() { return native_cell(&state::tier1().match_setup.venue_mode); }
inline Ref<s32> entrant_match_records() { return *P<s32>(addr::entrant_match_records); }
inline Ref<u8> entrant_record_size() { return *P<u8>(addr::entrant_record_size); }
inline Ref<u16> entrant_record_weight() { return *P<u16>(addr::entrant_record_weight); }
inline Ref<s32> slot_moveset_source_records() { return *P<s32>(addr::slot_moveset_source_records); }
inline Ref<s32> entrant_record_movesets() { return *P<s32>(addr::entrant_record_movesets); }
inline Ref<s32> entrant_record_name() { return *P<s32>(addr::entrant_record_name); }
inline Ref<s32> entrant_record_packed_looks() { return *P<s32>(addr::entrant_record_packed_looks); }
inline Ref<s32> pif_ram_buffer() { return *P<s32>(addr::pif_ram_buffer); }
inline Ref<s32> pif_buffer_last_word() { return *P<s32>(addr::pif_buffer_last_word); }
inline Ref<s32> pif_buffer_status() { return *P<s32>(addr::pif_buffer_status); }
inline Ref<s32> front_end_timer() { return *P<s32>(addr::front_end_timer); }
inline Ref<s32> front_end_actor_mode() { return *P<s32>(addr::front_end_actor_mode); }
inline Ref<s8> pi_domain2_handle_type() { return *P<s8>(addr::pi_domain2_handle_type); }
inline Ref<s8> pi_domain2_handle_latency() { return *P<s8>(addr::pi_domain2_handle_latency); }
inline Ref<s8> pi_domain2_handle_page_size() { return *P<s8>(addr::pi_domain2_handle_page_size); }
inline Ref<s8> pi_domain2_handle_release() { return *P<s8>(addr::pi_domain2_handle_release); }
inline Ref<s8> pi_domain2_handle_pulse() { return *P<s8>(addr::pi_domain2_handle_pulse); }
inline Ref<s16> animation_sound_events() { return *P<s16>(addr::animation_sound_events); }

// === Match Flags & Rules: setup, results, brackets [0x8009EDD8 - 0x800BD929] ===
//     text records, last-match stats, result bits, brackets, card, button layouts, tournament entries, options, select picks, match rules, object shapes, entrant ids, card matches
inline Ref<s32> text_records() { return *P<s32>(addr::text_records); }
inline Ref<s32> audio_dma_alt_pi_handle() { return *P<s32>(addr::audio_dma_alt_pi_handle); }
inline Cell<u16, CellMode::Native> locked_weapon_bits() { return native_cell(&state::tier1().match_setup.locked_weapon_bits); }
inline Ref<s32> os_vi_interrupt_count() { return *P<s32>(addr::os_vi_interrupt_count); }
inline Ref<u8> match_finish_area() { return *P<u8>(addr::match_finish_area); }
inline Ref<u8> last_match_minutes() { return *P<u8>(addr::last_match_minutes); }
inline Ref<s8> last_match_seconds() { return *P<s8>(addr::last_match_seconds); }
inline Cell<s32, CellMode::Native> match_event_bits() { return native_cell(&state::tier1().match_progress.match_event_bits); }
inline Cell<s8, CellMode::Native> time_limit() { return Cell<s8, CellMode::Native>(&state::tier1().match_setup.time_limit); }
inline Ref<s32> gb_pak_timer_message() { return *P<s32>(addr::gb_pak_timer_message); }
inline Ref<u8> object_texture_animations() { return *P<u8>(addr::object_texture_animations); }
inline Ref<s32> game_loop_route_flags() { return *P<s32>(addr::game_loop_route_flags); }
inline Ref<s32> save_screen_kind() { return *P<s32>(addr::save_screen_kind); }
inline Ref<s32> kept_rumble_last_entrant() { return *P<s32>(addr::kept_rumble_last_entrant); }
inline Ref<u8> controller_channels() { return *P<u8>(addr::controller_channels); }
inline Cell<s32, CellMode::Native> match_result_bits() { return native_cell(&state::tier1().match_progress.match_result_bits); }
inline Ref<s8> match_song() { return *P<s8>(addr::match_song); }
inline Cell<u8, CellMode::Native> match_venue() { return Cell<u8, CellMode::Native>(&state::tier1().match_setup.match_venue); }
inline Ref<s32> tournament_phase() { return *P<s32>(addr::tournament_phase); }
inline Ref<s32> bracket_half_b() { return *P<s32>(addr::bracket_half_b); }
inline Ref<s32> bracket_half_a() { return *P<s32>(addr::bracket_half_a); }
inline Ref<s32> result_reveal_phase() { return *P<s32>(addr::result_reveal_phase); }
inline Ref<s32> result_reveal_progress() { return *P<s32>(addr::result_reveal_progress); }
inline Ref<u8> result_reveal_progress_low_byte() { return *P<u8>(addr::result_reveal_progress_low_byte); }
inline Ref<s32> result_reveal_step() { return *P<s32>(addr::result_reveal_step); }
inline Ref<s32> bracket_match() { return *P<s32>(addr::bracket_match); }
inline Ref<s8> bracket_match_low_byte() { return *P<s8>(addr::bracket_match_low_byte); }
inline Ref<s32> tournament_current_match_record() { return *P<s32>(addr::tournament_current_match_record); }
inline Ref<s32> os_current_time_high() { return *P<s32>(addr::os_current_time_high); }
inline Ref<s32> os_current_time_low() { return *P<s32>(addr::os_current_time_low); }
inline Cell<s8, CellMode::Native> page_colour() { return Cell<s8, CellMode::Native>(&state::tier1().wave5_perm.page_colour); }
inline Cell<u8, CellMode::Native> title_0_holder() { return Cell<u8, CellMode::Native>(&state::tier2().titles[0].entries[0].b2); }
inline Cell<u16, CellMode::Native> title_reign_count() { return Cell<u16, CellMode::Native>(&state::tier2().titles[0].holder_u); }
inline Ref<s32> pi_access_queue() { return *P<s32>(addr::pi_access_queue); }
inline Ref<s8> card_current_match() { return *P<s8>(addr::card_current_match); }
inline Ref<s8> pi_domain1_handle_type() { return *P<s8>(addr::pi_domain1_handle_type); }
inline Ref<s8> pi_domain1_handle_latency() { return *P<s8>(addr::pi_domain1_handle_latency); }
inline Ref<s8> pi_domain1_handle_page_size() { return *P<s8>(addr::pi_domain1_handle_page_size); }
inline Ref<s8> pi_domain1_handle_release() { return *P<s8>(addr::pi_domain1_handle_release); }
inline Ref<s8> pi_domain1_handle_pulse() { return *P<s8>(addr::pi_domain1_handle_pulse); }
inline Ref<s32> match_move_records() { return *P<s32>(addr::match_move_records); }
inline Cell<s32, CellMode::Native> match_kind_class() { return Cell<s32, CellMode::Native>(&state::tier1().wave5_perm.match_kind_class); }
inline Ref<s32> match_result_entries() { return *P<s32>(addr::match_result_entries); }
inline Ref<s16> result_time_minutes() { return *P<s16>(addr::result_time_minutes); }
inline Ref<s16> result_time_seconds() { return *P<s16>(addr::result_time_seconds); }
inline Ref<u16> result_finish_move() { return *P<u16>(addr::result_finish_move); }
inline Ref<s32> match_result_entry_bits() { return *P<s32>(addr::match_result_entry_bits); }
inline Ref<u8> tournament_match_records() { return *P<u8>(addr::tournament_match_records); }
inline Ref<u8> tournament_match_seconds() { return *P<u8>(addr::tournament_match_seconds); }
inline Ref<s8> bracket_match_result() { return *P<s8>(addr::bracket_match_result); }
inline Ref<u16> tournament_match_text_code() { return *P<u16>(addr::tournament_match_text_code); }
inline Ref<s8> bracket_match_entrant_a() { return *P<s8>(addr::bracket_match_entrant_a); }
inline Ref<s8> bracket_match_entrant_b() { return *P<s8>(addr::bracket_match_entrant_b); }
inline Cell<s32, CellMode::Native> front_end_sequence() { return Cell<s32, CellMode::Native>(&state::tier1().menu.front_end_sequence); }
inline Ref<u16> entrance_match_code_word() { return *P<u16>(addr::entrance_match_code_word); }
inline Ref<u8> entrance_match_standing_code() { return *P<u8>(addr::entrance_match_standing_code); }
inline Ref<s32> gb_pak_timer() { return *P<s32>(addr::gb_pak_timer); }
inline Ref<u8> pif_last_command() { return *P<u8>(addr::pif_last_command); }
inline Ref<u8> button_layouts() { return *P<u8>(addr::button_layouts); }
inline Ref<u8> button_layout_value_1() { return *P<u8>(addr::button_layout_value_1); }
inline Ref<u8> button_layout_value_2() { return *P<u8>(addr::button_layout_value_2); }
inline Ref<u8> button_layout_value_3() { return *P<u8>(addr::button_layout_value_3); }
inline Ref<u8> button_layout_value_4() { return *P<u8>(addr::button_layout_value_4); }
inline Ref<u8> button_layout_value_5() { return *P<u8>(addr::button_layout_value_5); }
inline Ref<u8> button_layout_value_6() { return *P<u8>(addr::button_layout_value_6); }
inline Ref<u8> button_layout_value_7() { return *P<u8>(addr::button_layout_value_7); }
inline Ref<s16> result_entry() { return *P<s16>(addr::result_entry); }
inline Ref<s32> tournament_name_text() { return *P<s32>(addr::tournament_name_text); }
inline Ref<u16> tournament_entry_superstars() { return *P<u16>(addr::tournament_entry_superstars); }
inline Ref<u16> tournament_entry_partner_superstars() { return *P<u16>(addr::tournament_entry_partner_superstars); }
inline Ref<u8> tournament_entry_costumes() { return *P<u8>(addr::tournament_entry_costumes); }
inline Ref<u8> tournament_entry_partner_costumes() { return *P<u8>(addr::tournament_entry_partner_costumes); }
inline Ref<s32> tournament_kind() { return *P<s32>(addr::tournament_kind); }
inline Ref<s32> os_timer_counter() { return *P<s32>(addr::os_timer_counter); }
inline Ref<s32> audio_dma_rom_off_flags() { return *P<s32>(addr::audio_dma_rom_off_flags); }
inline Cell<s16, CellMode::Native> camera_area() { return native_cell(&state::tier1().camera_mode.camera_area); }
inline Ref<s8> model_build_area_change() { return *P<s8>(addr::model_build_area_change); }
inline Ref<s8> after_match_kind_queue() { return *P<s8>(addr::after_match_kind_queue); }
inline Ref<s8> after_match_kind_queue_1() { return *P<s8>(addr::after_match_kind_queue_1); }
inline Ref<u8> mall_discount_level() { return *P<u8>(addr::mall_discount_level); }
inline Cell<s16, CellMode::Native> arena_shake_offset() { return native_cell(&state::tier1().match_progress.arena_shake_offset); }
inline Ref<u8> entrant_costumes() { return *P<u8>(addr::entrant_costumes); }
inline Ref<s32> save_request() { return *P<s32>(addr::save_request); }
inline Ref<u8> save_request_low_byte() { return *P<u8>(addr::save_request_low_byte); }
inline Ref<s32> n_audio_globals() { return *P<s32>(addr::n_audio_globals); }
inline Ref<s32> save_state() { return *P<s32>(addr::save_state); }
inline Cell<s32, CellMode::Native> heap_blocks_in_use() { return Cell<s32, CellMode::Native>(&state::tier1().wave5_perm.heap_blocks_in_use); }
inline Cell<s8, CellMode::Native> pending_page_change() { return Cell<s8, CellMode::Native>(&state::tier1().wave5_perm.pending_page_change); }
inline Cell<s8, CellMode::Native> menu_byte_9461() { return Cell<s8, CellMode::Native>(&state::tier1().wave5_perm.menu_byte_9461); }
inline Cell<s8, CellMode::Native> count_out_kind() { return Cell<s8, CellMode::Native>(&state::tier1().match_setup.count_out_kind); }
inline Ref<u8> option_9468() { return *P<u8>(addr::option_9468); }
inline Ref<u8> option_9469() { return *P<u8>(addr::option_9469); }
inline Ref<u8> option_946a() { return *P<u8>(addr::option_946a); }
inline Cell<u8, CellMode::Native> camera_mode_option() { return native_cell(&state::tier1().camera_mode.camera_mode_option); }
inline Ref<u8> sound_mode_option() { return *P<u8>(addr::sound_mode_option); }
inline Ref<u8> sound_screen_middle_option() { return *P<u8>(addr::sound_screen_middle_option); }
inline Ref<u8> music_volume_option() { return *P<u8>(addr::music_volume_option); }
inline Ref<u8> select_arena() { return *P<u8>(addr::select_arena); }
inline Ref<s8> option_byte_8() { return *P<s8>(addr::option_byte_8); }
inline Ref<s32> pfs_inode_cache() { return *P<s32>(addr::pfs_inode_cache); }
inline Cell<s8, CellMode::Native> menu_context() { return native_cell(&state::tier1().menu.menu_context); }
inline Ref<u8> story_belt() { return *P<u8>(addr::story_belt); }
inline Cell<s32, CellMode::Native> match_type() { return Cell<s32, CellMode::Native>(&state::tier1().match_setup.match_type); }
inline Ref<s16> wobble_counter() { return *P<s16>(addr::wobble_counter); }
inline Cell<s16, CellMode::Native> picks_wanted() { return native_cell(&state::tier1().match_setup.picks_wanted); }
inline Ref<s16> select_cursor() { return *P<s16>(addr::select_cursor); }
inline Ref<s16> select_shown_page() { return *P<s16>(addr::select_shown_page); }
inline Ref<s16> select_costume() { return *P<s16>(addr::select_costume); }
inline Ref<s16> entrant_count() { return *P<s16>(addr::entrant_count); }
inline Ref<u8> entrant_count_low_byte() { return *P<u8>(addr::entrant_count_low_byte); }
inline Cell<s16, CellMode::Native> mode_number() { return Cell<s16, CellMode::Native>(&state::tier1().match_setup.mode_number); }
inline Ref<s16> bracket_entrant_a() { return *P<s16>(addr::bracket_entrant_a); }
inline Ref<s16> bracket_entrant_b() { return *P<s16>(addr::bracket_entrant_b); }
inline Ref<s16> select_slide_offset() { return *P<s16>(addr::select_slide_offset); }
inline Ref<s16> bracket_scroll_y() { return *P<s16>(addr::bracket_scroll_y); }
inline Ref<s16> select_slide_speed() { return *P<s16>(addr::select_slide_speed); }
inline Ref<s16> bracket_scroll_speed() { return *P<s16>(addr::bracket_scroll_speed); }
inline Ref<u16> select_picks() { return *P<u16>(addr::select_picks); }
inline Ref<u8> select_pick_costume() { return *P<u8>(addr::select_pick_costume); }
inline Ref<u8> select_pick_controller() { return *P<u8>(addr::select_pick_controller); }
inline Ref<s32> select_pick_extras() { return *P<s32>(addr::select_pick_extras); }
inline Ref<u16> select_pick_1() { return *P<u16>(addr::select_pick_1); }
inline Ref<u8> select_pick_costume_1() { return *P<u8>(addr::select_pick_costume_1); }
inline Ref<u8> select_pick_controller_1() { return *P<u8>(addr::select_pick_controller_1); }
inline Ref<s32> select_pick_extras_1() { return *P<s32>(addr::select_pick_extras_1); }
inline Ref<u8> select_pick_controller_5() { return *P<u8>(addr::select_pick_controller_5); }
inline Ref<u8> entrant_standings() { return *P<u8>(addr::entrant_standings); }
inline Ref<u8> entrant_order() { return *P<u8>(addr::entrant_order); }
inline Ref<u8> entrant_order_1() { return *P<u8>(addr::entrant_order_1); }
inline Ref<s32> gb_pak_timer_queue() { return *P<s32>(addr::gb_pak_timer_queue); }
inline Ref<s8> entrant_difficulty() { return *P<s8>(addr::entrant_difficulty); }
inline Cell<s32, CellMode::Native> match_rules() { return Cell<s32, CellMode::Native>(&state::tier1().match_setup.match_rules); }
inline Ref<P<void>> audio_globals() { return *P<P<void>>(addr::audio_globals); }
inline Ref<s32> reverb_sections_buffer() { return *P<s32>(addr::reverb_sections_buffer); }
inline Ref<s32> reverb_delay_line_buffer() { return *P<s32>(addr::reverb_delay_line_buffer); }
inline Ref<s32> reverb_resampler() { return *P<s32>(addr::reverb_resampler); }
inline Ref<s32> reverb_resampler_state() { return *P<s32>(addr::reverb_resampler_state); }
inline Ref<s32> reverb_low_pass() { return *P<s32>(addr::reverb_low_pass); }
inline Ref<s32> reverb_low_pass_state() { return *P<s32>(addr::reverb_low_pass_state); }
inline Ref<s16> belt_carrier_superstars() { return *P<s16>(addr::belt_carrier_superstars); }
inline Ref<s32> pak_pif_buffer() { return *P<s32>(addr::pak_pif_buffer); }
inline Ref<s32> pak_pif_status() { return *P<s32>(addr::pak_pif_status); }
inline Ref<s8> object_shape_kind_entry() { return *P<s8>(addr::object_shape_kind_entry); }
inline Ref<s8> object_shape_holder() { return *P<s8>(addr::object_shape_holder); }
inline Ref<s32> object_shape_turn_y() { return *P<s32>(addr::object_shape_turn_y); }
inline Ref<s32> object_shape_world_x() { return *P<s32>(addr::object_shape_world_x); }
inline Ref<s32> object_shape_release_y() { return *P<s32>(addr::object_shape_release_y); }
inline Ref<s32> object_shape_release_z() { return *P<s32>(addr::object_shape_release_z); }
inline Ref<f32> object_shape_points() { return *P<f32>(addr::object_shape_points); }
inline Ref<f32> object_shape_point_y() { return *P<f32>(addr::object_shape_point_y); }
inline Ref<f32> object_shape_point_z() { return *P<f32>(addr::object_shape_point_z); }
inline Ref<s32> object_shape_3_x() { return *P<s32>(addr::object_shape_3_x); }
inline Ref<s32> object_shape_3_z() { return *P<s32>(addr::object_shape_3_z); }
inline Ref<s8> object_shape_6_done() { return *P<s8>(addr::object_shape_6_done); }
inline Ref<u8> object_shape_6_kind_entry() { return *P<u8>(addr::object_shape_6_kind_entry); }
inline Ref<s8> object_shape_6_holder() { return *P<s8>(addr::object_shape_6_holder); }
inline Ref<s8> object_shape_6_kind() { return *P<s8>(addr::object_shape_6_kind); }
inline Ref<f32> object_shape_6_x() { return *P<f32>(addr::object_shape_6_x); }
inline Ref<f32> object_shape_6_y() { return *P<f32>(addr::object_shape_6_y); }
inline Ref<f32> object_shape_6_z() { return *P<f32>(addr::object_shape_6_z); }
inline Ref<s32> object_shape_6_angle_1() { return *P<s32>(addr::object_shape_6_angle_1); }
inline Ref<s32> object_shape_6_angle_2() { return *P<s32>(addr::object_shape_6_angle_2); }
inline Ref<s32> object_shape_6_angle_3() { return *P<s32>(addr::object_shape_6_angle_3); }
inline Ref<s32> object_shape_6_turn_y() { return *P<s32>(addr::object_shape_6_turn_y); }
inline Ref<u8> rules_page_choices() { return *P<u8>(addr::rules_page_choices); }
inline Ref<u8> rules_page_choice_1() { return *P<u8>(addr::rules_page_choice_1); }
inline Ref<u8> rules_page_choice_2() { return *P<u8>(addr::rules_page_choice_2); }
inline Ref<u8> rules_page_choice_3() { return *P<u8>(addr::rules_page_choice_3); }
inline Ref<u8> rules_page_choice_4() { return *P<u8>(addr::rules_page_choice_4); }
inline Ref<u8> rules_page_choice_5() { return *P<u8>(addr::rules_page_choice_5); }
inline Ref<u8> rules_page_choice_6() { return *P<u8>(addr::rules_page_choice_6); }
inline Ref<u8> rules_page_choice_7() { return *P<u8>(addr::rules_page_choice_7); }
inline Ref<u8> rules_page_choice_8() { return *P<u8>(addr::rules_page_choice_8); }
inline Ref<u8> rules_page_choice_9() { return *P<u8>(addr::rules_page_choice_9); }
inline Ref<u8> rules_page_choice_10() { return *P<u8>(addr::rules_page_choice_10); }
inline Ref<u8> rules_page_choice_11() { return *P<u8>(addr::rules_page_choice_11); }
inline Ref<u32> kept_elimination_bits_w0() { return *P<u32>(addr::kept_elimination_bits_w0); }
inline Ref<u32> kept_elimination_bits_w1() { return *P<u32>(addr::kept_elimination_bits_w1); }
inline Ref<u32> kept_elimination_bits_w2() { return *P<u32>(addr::kept_elimination_bits_w2); }
inline Ref<u32> kept_elimination_bits_w3() { return *P<u32>(addr::kept_elimination_bits_w3); }
inline Ref<s8> card() { return *P<s8>(addr::card); }
inline Ref<u16> entrant_ids() { return *P<u16>(addr::entrant_ids); }
inline Ref<s32> entrant_ids_4() { return *P<s32>(addr::entrant_ids_4); }
inline Ref<s32> entrant_ids_100() { return *P<s32>(addr::entrant_ids_100); }
inline Cell<u8, CellMode::Native> venue() { return Cell<u8, CellMode::Native>(&state::tier1().match_setup.venue); }
inline Ref<s8> card_preset() { return *P<s8>(addr::card_preset); }
inline Ref<s8> story_cast_belts() { return *P<s8>(addr::story_cast_belts); }
inline Ref<s8> story_cast_belts_1() { return *P<s8>(addr::story_cast_belts_1); }
inline Ref<s8> story_cast_belts_2() { return *P<s8>(addr::story_cast_belts_2); }
inline Ref<s8> story_cast_belts_3() { return *P<s8>(addr::story_cast_belts_3); }
inline Cell<s8, CellMode::Native> card_entries() { return Cell<s8, CellMode::Native>(&state::tier2().presets[0].title_slot); }
inline Cell<s16, CellMode::Native> card_matches_in_use() { return Cell<s16, CellMode::Native>(&state::tier2().presets[0].superstars[0]); }
inline Cell<s16, CellMode::Native> card_match_superstar_1() { return Cell<s16, CellMode::Native>(&state::tier2().presets[0].superstars[1]); }
inline Cell<s16, CellMode::Native> card_match_superstar_2() { return Cell<s16, CellMode::Native>(&state::tier2().presets[0].superstars[2]); }
inline Cell<s16, CellMode::Native> card_match_superstar_3() { return Cell<s16, CellMode::Native>(&state::tier2().presets[0].superstars[3]); }
inline Cell<u8, CellMode::Native> card_match_costume_0() { return Cell<u8, CellMode::Native>(&state::tier2().presets[0].costumes[0]); }
inline Cell<u8, CellMode::Native> card_match_costume_1() { return Cell<u8, CellMode::Native>(&state::tier2().presets[0].costumes[1]); }
inline Cell<u8, CellMode::Native> card_match_costume_2() { return Cell<u8, CellMode::Native>(&state::tier2().presets[0].costumes[2]); }
inline Cell<u8, CellMode::Native> card_match_costume_3() { return Cell<u8, CellMode::Native>(&state::tier2().presets[0].costumes[3]); }
inline Cell<u8, CellMode::Native> card_match_result() { return Cell<u8, CellMode::Native>(&state::tier2().presets[0].kind); }
inline Ref<u16> text_cast_names() { return *P<u16>(addr::text_cast_names); }
inline Ref<u8> flag_bits() { return *P<u8>(addr::flag_bits); }
inline Ref<u8> flag_bits_last_byte() { return *P<u8>(addr::flag_bits_last_byte); }
inline Cell<u8, CellMode::Native> tag_out_of_place_limit_choice() { return native_cell(&state::tier1().match_setup.tag_out_of_place_limit_choice); }

// === Front-End / Menus: overlay state and tables [0x800BD930 - 0x800F8B90] ===
//     front-end frame and clock, scene layers, letterbox, tint quads, rules / preset / save field widths, pak note, actor stances, move pages and names
inline Ref<s32> si_access_queue() { return *P<s32>(addr::si_access_queue); }
inline Cell<s32, CellMode::Native> picks_placed() { return native_cell(&state::tier1().match_setup.picks_placed); }
inline Ref<s32> graphics_rom_block() { return *P<s32>(addr::graphics_rom_block); }
inline Ref<s32> page_colour_frames() { return *P<s32>(addr::page_colour_frames); }
inline Ref<s32> audio_heap_memory() { return *P<s32>(addr::audio_heap_memory); }
inline Cell<s32, CellMode::Native> front_end_frame_count() { return Cell<s32, CellMode::Native>(&state::tier1().wave5_ovl.front_end_frame_count); }
inline Cell<s32, CellMode::Native> connected_controllers() { return Cell<s32, CellMode::Native>(&state::tier1().wave5_ovl.connected_controllers); }
inline Cell<s32, CellMode::Native> backdrop_border() { return Cell<s32, CellMode::Native>(&state::tier1().wave5_ovl.backdrop_border); }
inline Ref<s32> scene_fade_value() { return *P<s32>(addr::scene_fade_value); }
inline Ref<u8> scene_fade_level_byte() { return *P<u8>(addr::scene_fade_level_byte); }
inline Ref<s32> front_end_clock_high() { return *P<s32>(addr::front_end_clock_high); }
inline Ref<s32> front_end_clock_low() { return *P<s32>(addr::front_end_clock_low); }
inline Ref<s32> front_end_clock_before_high() { return *P<s32>(addr::front_end_clock_before_high); }
inline Ref<s32> front_end_clock_before_low() { return *P<s32>(addr::front_end_clock_before_low); }
inline Ref<s8> menu_backdrop_shown() { return *P<s8>(addr::menu_backdrop_shown); }
inline Ref<s32> front_end_frame_buffer() { return *P<s32>(addr::front_end_frame_buffer); }
inline Ref<s32> front_end_frames_drawn() { return *P<s32>(addr::front_end_frames_drawn); }
inline Ref<s32> menu_ambience_handle() { return *P<s32>(addr::menu_ambience_handle); }
inline Ref<s32> menu_ambience_volume() { return *P<s32>(addr::menu_ambience_volume); }
inline Ref<s32> front_end_empty_text() { return *P<s32>(addr::front_end_empty_text); }
inline Ref<s32> scene_layer_bone_vertices() { return *P<s32>(addr::scene_layer_bone_vertices); }
inline Ref<s32> scene_layer_bone_display_list() { return *P<s32>(addr::scene_layer_bone_display_list); }
inline Ref<s32> scene_shared_display_list() { return *P<s32>(addr::scene_shared_display_list); }
inline Ref<s32> menu_row_object_vertices() { return *P<s32>(addr::menu_row_object_vertices); }
inline Ref<s32> menu_row_bone_display_list() { return *P<s32>(addr::menu_row_bone_display_list); }
inline Ref<u8> letterbox_bar_edges() { return *P<u8>(addr::letterbox_bar_edges); }
inline Ref<s32> date_text_unset() { return *P<s32>(addr::date_text_unset); }
inline Ref<s32> eighths_text_unset() { return *P<s32>(addr::eighths_text_unset); }
inline Ref<s32> price_text_unset() { return *P<s32>(addr::price_text_unset); }
inline Ref<s32> menu_tint_palettes() { return *P<s32>(addr::menu_tint_palettes); }
inline Ref<s32> tint_quad_colours() { return *P<s32>(addr::tint_quad_colours); }
inline Ref<u8> tint_quad_colour_red() { return *P<u8>(addr::tint_quad_colour_red); }
inline Ref<u8> tint_quad_colour_green() { return *P<u8>(addr::tint_quad_colour_green); }
inline Ref<s32> wobble_table() { return *P<s32>(addr::wobble_table); }
inline Ref<s32> front_end_layer_vertices() { return *P<s32>(addr::front_end_layer_vertices); }
inline Ref<s32> front_end_sprite_display_list() { return *P<s32>(addr::front_end_sprite_display_list); }
inline Ref<P<void>> editor_preview_video_list() { return *P<P<void>>(addr::editor_preview_video_list); }
inline Ref<u16> profile_choice_text_ids() { return *P<u16>(addr::profile_choice_text_ids); }
inline Ref<u8> profile_choice_rows() { return *P<u8>(addr::profile_choice_rows); }
inline Ref<s32> entrance_style_query_7f_map() { return *P<s32>(addr::entrance_style_query_7f_map); }
inline Ref<s32> entrance_style_query_80_map() { return *P<s32>(addr::entrance_style_query_80_map); }
inline Ref<s32> effects_flag() { return *P<s32>(addr::effects_flag); }
inline Cell<s32, CellMode::Native> menu_camera_fov() { return Cell<s32, CellMode::Native>(&state::tier1().wave5_ovl.menu_camera_fov); }
inline Cell<s32, CellMode::Native> camera_shot_memory() { return Cell<s32, CellMode::Native>(&state::tier1().wave5_ovl.camera_shot_memory); }
inline Ref<s32> menu_start_camera_moves() { return *P<s32>(addr::menu_start_camera_moves); }
inline Ref<P<void>> rules_field_lists() { return *P<P<void>>(addr::rules_field_lists); }
inline Ref<u8> rules_slot_kinds() { return *P<u8>(addr::rules_slot_kinds); }
inline Ref<u8> default_option_bytes() { return *P<u8>(addr::default_option_bytes); }
inline Ref<u8> story_record_bit_widths() { return *P<u8>(addr::story_record_bit_widths); }
inline Ref<u8> card_entry_rules_kinds() { return *P<u8>(addr::card_entry_rules_kinds); }
inline Ref<u8> preset_field_widths() { return *P<u8>(addr::preset_field_widths); }
inline Ref<u8> preset_bit_width_9() { return *P<u8>(addr::preset_bit_width_9); }
inline Ref<u8> preset_bit_width_10() { return *P<u8>(addr::preset_bit_width_10); }
inline Ref<u8> preset_bit_width_11() { return *P<u8>(addr::preset_bit_width_11); }
inline Ref<u8> preset_bit_width_12() { return *P<u8>(addr::preset_bit_width_12); }
inline Ref<u8> title_save_bit_widths() { return *P<u8>(addr::title_save_bit_widths); }
inline Ref<u8> costume_save_bit_width_0() { return *P<u8>(addr::costume_save_bit_width_0); }
inline Ref<u8> costume_save_bit_width_1() { return *P<u8>(addr::costume_save_bit_width_1); }
inline Ref<u8> costume_save_bit_width_2() { return *P<u8>(addr::costume_save_bit_width_2); }
inline Ref<u8> costume_save_bit_width_3() { return *P<u8>(addr::costume_save_bit_width_3); }
inline Ref<s32> pak_note_name() { return *P<s32>(addr::pak_note_name); }
inline Ref<s32> pak_note_extension() { return *P<s32>(addr::pak_note_extension); }
inline Ref<s32> rules_presets() { return *P<s32>(addr::rules_presets); }
inline Ref<u8> default_button_layout() { return *P<u8>(addr::default_button_layout); }
inline Ref<s32> superstar_extra_data_block() { return *P<s32>(addr::superstar_extra_data_block); }
inline Ref<s32> superstar_side_table_b() { return *P<s32>(addr::superstar_side_table_b); }
inline Ref<P<void>> save_image() { return *P<P<void>>(addr::save_image); }
inline Ref<s32> save_lock_queue() { return *P<s32>(addr::save_lock_queue); }
inline Ref<s32> pak_notes() { return *P<s32>(addr::pak_notes); }
inline Ref<u8> pak_char_to_text_table() { return *P<u8>(addr::pak_char_to_text_table); }
inline Ref<s16> actor_stance_animations() { return *P<s16>(addr::actor_stance_animations); }
inline Ref<s16> actor_stance_animations_flag_10() { return *P<s16>(addr::actor_stance_animations_flag_10); }
inline Ref<s16> actor_stance_animations_flag_20() { return *P<s16>(addr::actor_stance_animations_flag_20); }
inline Ref<s16> actor_stance_animations_flag_40() { return *P<s16>(addr::actor_stance_animations_flag_40); }
inline Ref<s16> actor_stance_animations_flag_80() { return *P<s16>(addr::actor_stance_animations_flag_80); }
inline Ref<s16> actor_stance_animations_flag_100() { return *P<s16>(addr::actor_stance_animations_flag_100); }
inline Ref<s16> actor_stance_animations_flag_200() { return *P<s16>(addr::actor_stance_animations_flag_200); }
inline Ref<u16> actor_after_end_pose_animations() { return *P<u16>(addr::actor_after_end_pose_animations); }
inline Ref<s8> scene_weapon_object_kinds() { return *P<s8>(addr::scene_weapon_object_kinds); }
inline Ref<s32> actors_load_at_once() { return *P<s32>(addr::actors_load_at_once); }
inline Ref<s32> actor_load_lock() { return *P<s32>(addr::actor_load_lock); }
inline Ref<s32> actor_mode_last_frame() { return *P<s32>(addr::actor_mode_last_frame); }
inline Ref<s32> title_default_holders() { return *P<s32>(addr::title_default_holders); }
inline Ref<s32> moveset_ability_widths() { return *P<s32>(addr::moveset_ability_widths); }
inline Ref<u16> move_group_slot_counts() { return *P<u16>(addr::move_group_slot_counts); }
inline Ref<P<u8>> move_group_slot_lists() { return *P<P<u8>>(addr::move_group_slot_lists); }
inline Ref<u16> moves_page_entry_count() { return *P<u16>(addr::moves_page_entry_count); }
inline Ref<u8> move_page_first_groups() { return *P<u8>(addr::move_page_first_groups); }
inline Ref<u8> move_page_group_counts() { return *P<u8>(addr::move_page_group_counts); }
inline Ref<u16> moves_page_category_texts() { return *P<u16>(addr::moves_page_category_texts); }
inline Ref<u8> moves_slot_pair_list() { return *P<u8>(addr::moves_slot_pair_list); }
inline Ref<u8> moves_slot_pair_partners() { return *P<u8>(addr::moves_slot_pair_partners); }
inline Ref<u16> move_preview_staging_words() { return *P<u16>(addr::move_preview_staging_words); }
inline Ref<u8> move_preview_list_classes() { return *P<u8>(addr::move_preview_list_classes); }
inline Ref<u8> moves_slots_without_marks() { return *P<u8>(addr::moves_slots_without_marks); }
inline Ref<u16> slot_move_positions() { return *P<u16>(addr::slot_move_positions); }
inline Ref<s32> actor_moveset_slot_list() { return *P<s32>(addr::actor_moveset_slot_list); }
inline Ref<s32> moveset_slot_list_numbers() { return *P<s32>(addr::moveset_slot_list_numbers); }
inline Ref<s32> moveset_move_slot_widths() { return *P<s32>(addr::moveset_move_slot_widths); }
inline Ref<P<u8>> moveset_kind_slot_lists() { return *P<P<u8>>(addr::moveset_kind_slot_lists); }
inline Ref<s32> moveset_move_slot_widths_end() { return *P<s32>(addr::moveset_move_slot_widths_end); }
inline Ref<u16> move_animation_table() { return *P<u16>(addr::move_animation_table); }
inline Ref<s32> move_name_banks() { return *P<s32>(addr::move_name_banks); }
inline Ref<s32> move_name_bank_1() { return *P<s32>(addr::move_name_bank_1); }
inline Ref<s32> move_name_bank_2() { return *P<s32>(addr::move_name_bank_2); }
inline Ref<s32> move_name_bank_3() { return *P<s32>(addr::move_name_bank_3); }
inline Ref<s32> move_name_bank_4() { return *P<s32>(addr::move_name_bank_4); }
inline Ref<s32> move_slot_names_file() { return *P<s32>(addr::move_slot_names_file); }
inline Ref<s32> choice_moves() { return *P<s32>(addr::choice_moves); }
inline Ref<s32> slot_choice_lists() { return *P<s32>(addr::slot_choice_lists); }
inline Ref<s32> move_records_8() { return *P<s32>(addr::move_records_8); }
inline Ref<P<u16>> message_page_texts() { return *P<P<u16>>(addr::message_page_texts); }
inline Ref<u16> league_tie_second_lines() { return *P<u16>(addr::league_tie_second_lines); }

// === Story & Championships: story script data [0x800F8BA0 - 0x80103860] ===
//     story value codes, substitutes, championship nodes, branches, demo sets, panel scripts, rumble history, story text
inline Ref<u16> story_value_codes() { return *P<u16>(addr::story_value_codes); }
inline Ref<u8> story_level_first_extras() { return *P<u8>(addr::story_level_first_extras); }
inline Ref<u8> story_level_part_healths() { return *P<u8>(addr::story_level_part_healths); }
inline Ref<s32> belt_challenger_casts() { return *P<s32>(addr::belt_challenger_casts); }
inline Ref<s32> story_substitute_ids() { return *P<s32>(addr::story_substitute_ids); }
inline Ref<P<u16>> story_free_pick_pools() { return *P<P<u16>>(addr::story_free_pick_pools); }
inline Ref<u8> story_match_kind_man_counts() { return *P<u8>(addr::story_match_kind_man_counts); }
inline Ref<u8> story_branch_flag_bits() { return *P<u8>(addr::story_branch_flag_bits); }
inline Ref<u8> story_title_cleared_flag_bits() { return *P<u8>(addr::story_title_cleared_flag_bits); }
inline Ref<u16> story_championship_first_nodes() { return *P<u16>(addr::story_championship_first_nodes); }
inline Ref<u16> story_championship_defence_nodes() { return *P<u16>(addr::story_championship_defence_nodes); }
inline Ref<u16> story_chapter_starts() { return *P<u16>(addr::story_chapter_starts); }
inline Ref<u16> story_phase_button_labels() { return *P<u16>(addr::story_phase_button_labels); }
inline Ref<u16> story_node_branch_index() { return *P<u16>(addr::story_node_branch_index); }
inline Ref<s32> story_branches() { return *P<s32>(addr::story_branches); }
inline Ref<s32> story_cast_parts() { return *P<s32>(addr::story_cast_parts); }
inline Ref<s32> scene_cast_part_starts() { return *P<s32>(addr::scene_cast_part_starts); }
inline Ref<s32> demo_match_records() { return *P<s32>(addr::demo_match_records); }
inline Ref<u8> title_demo_set_first() { return *P<u8>(addr::title_demo_set_first); }
inline Ref<u8> title_demo_set_end() { return *P<u8>(addr::title_demo_set_end); }
inline Ref<s32> demo_rumble_entrants() { return *P<s32>(addr::demo_rumble_entrants); }
inline Ref<s32> story_page_word() { return *P<s32>(addr::story_page_word); }
inline Ref<s32> story_empty_text() { return *P<s32>(addr::story_empty_text); }
inline Ref<s32> story_panel_set_scripts() { return *P<s32>(addr::story_panel_set_scripts); }
inline Ref<u8> big_font_characters() { return *P<u8>(addr::big_font_characters); }
inline Ref<s32> date_separator_text() { return *P<s32>(addr::date_separator_text); }
inline Ref<s32> pak_note_empty_text() { return *P<s32>(addr::pak_note_empty_text); }
inline Ref<s32> story_role_man_defaults() { return *P<s32>(addr::story_role_man_defaults); }
inline Ref<s32> rumble_history_order_start() { return *P<s32>(addr::rumble_history_order_start); }
inline Ref<s32> story_page_phase_jump_table() { return *P<s32>(addr::story_page_phase_jump_table); }
inline Ref<s32> choice_cursor_text() { return *P<s32>(addr::choice_cursor_text); }
inline Ref<s32> story_money_plus_text() { return *P<s32>(addr::story_money_plus_text); }
inline Cell<s16, CellMode::Native> item_list_loaded_file() { return Cell<s16, CellMode::Native>(&state::tier1().wave5_ovl.item_list_loaded_file); }

// === Front-End / Menus: camera, pak, previews, part editing [0x80103870 - 0x801066DC] ===
//     unlock list, menu camera, pak notes, league standings, story panels and chart, sprite cache, light colour, rematch, preview men, part choices, entrance actors, pads
inline Ref<s32> unlock_list_file_buffer() { return *P<s32>(addr::unlock_list_file_buffer); }
inline Ref<P<s32>> menu_camera_moves() { return *P<P<s32>>(addr::menu_camera_moves); }
inline Ref<f32> menu_camera() { return *P<f32>(addr::menu_camera); }
inline Ref<f32> menu_camera_y() { return *P<f32>(addr::menu_camera_y); }
inline Ref<s32> menu_camera_z() { return *P<s32>(addr::menu_camera_z); }
inline Ref<s32> menu_camera_angles() { return *P<s32>(addr::menu_camera_angles); }
inline Ref<f32> menu_camera_angle_2() { return *P<f32>(addr::menu_camera_angle_2); }
inline Ref<f32> menu_camera_angle_3() { return *P<f32>(addr::menu_camera_angle_3); }
inline BitCastCell<s32, f32> menu_camera_eye() { return BitCastCell<s32, f32>(&state::tier1().camera_mode.menu_eye[0]); }
inline BitCastCell<s32, f32> menu_camera_eye_y() { return BitCastCell<s32, f32>(&state::tier1().camera_mode.menu_eye[1]); }
inline BitCastCell<s32, f32> menu_camera_eye_z() { return BitCastCell<s32, f32>(&state::tier1().camera_mode.menu_eye[2]); }
inline Cell<f32, CellMode::Native> menu_camera_target() { return native_cell(&state::tier1().camera_mode.menu_target[0]); }
inline Cell<f32, CellMode::Native> menu_camera_target_y() { return native_cell(&state::tier1().camera_mode.menu_target[1]); }
inline Cell<f32, CellMode::Native> menu_camera_target_z() { return native_cell(&state::tier1().camera_mode.menu_target[2]); }
inline Ref<f32> menu_camera_kept_turn() { return *P<f32>(addr::menu_camera_kept_turn); }
inline Ref<s32> menu_camera_kept_turn_1() { return *P<s32>(addr::menu_camera_kept_turn_1); }
inline Ref<s32> menu_camera_kept_turn_2() { return *P<s32>(addr::menu_camera_kept_turn_2); }
inline Ref<f32> menu_camera_focus() { return *P<f32>(addr::menu_camera_focus); }
inline Ref<f32> menu_camera_focus_y() { return *P<f32>(addr::menu_camera_focus_y); }
inline Ref<s32> menu_camera_focus_z() { return *P<s32>(addr::menu_camera_focus_z); }
inline Ref<f32> menu_camera_angles_copy() { return *P<f32>(addr::menu_camera_angles_copy); }
inline Ref<f32> menu_camera_angles_copy_1() { return *P<f32>(addr::menu_camera_angles_copy_1); }
inline Ref<f32> menu_camera_angles_copy_2() { return *P<f32>(addr::menu_camera_angles_copy_2); }
inline Ref<s32> menu_camera_move() { return *P<s32>(addr::menu_camera_move); }
inline Ref<s32> menu_camera_focus_state() { return *P<s32>(addr::menu_camera_focus_state); }
inline Ref<s32> menu_camera_path_times() { return *P<s32>(addr::menu_camera_path_times); }
inline Ref<s32> menu_camera_path_counts() { return *P<s32>(addr::menu_camera_path_counts); }
inline Ref<s32> menu_camera_path_directions() { return *P<s32>(addr::menu_camera_path_directions); }
inline Ref<s32> menu_camera_path_direction_5() { return *P<s32>(addr::menu_camera_path_direction_5); }
inline Ref<f32> menu_camera_values() { return *P<f32>(addr::menu_camera_values); }
inline Ref<f32> menu_camera_value_y() { return *P<f32>(addr::menu_camera_value_y); }
inline Ref<s32> menu_camera_value_z() { return *P<s32>(addr::menu_camera_value_z); }
inline Ref<s32> menu_camera_value_angle_x() { return *P<s32>(addr::menu_camera_value_angle_x); }
inline Ref<s32> menu_camera_value_angle_y() { return *P<s32>(addr::menu_camera_value_angle_y); }
inline Ref<s32> menu_camera_value_angle_z() { return *P<s32>(addr::menu_camera_value_angle_z); }
inline Ref<s32> menu_camera_path_points() { return *P<s32>(addr::menu_camera_path_points); }
inline Cell<s32, CellMode::Native> pfs_result() { return Cell<s32, CellMode::Native>(&state::tier1().wave5_ovl.pfs_result); }
inline Ref<s32> pak_note_number() { return *P<s32>(addr::pak_note_number); }
inline Ref<s32> pak_buffer() { return *P<s32>(addr::pak_buffer); }
inline Ref<s32> gb_save_buffer() { return *P<s32>(addr::gb_save_buffer); }
inline Ref<s32> pak_free_space_last() { return *P<s32>(addr::pak_free_space_last); }
inline Ref<s32> pak_notes_used() { return *P<s32>(addr::pak_notes_used); }
inline Ref<s32> pak_note_table_size() { return *P<s32>(addr::pak_note_table_size); }
inline Ref<s32> yes_no_choice() { return *P<s32>(addr::yes_no_choice); }
inline Ref<s32> pak_notes_state() { return *P<s32>(addr::pak_notes_state); }
inline Ref<s32> pak_notes_pak() { return *P<s32>(addr::pak_notes_pak); }
inline Ref<s32> save_problem_bit9_kept() { return *P<s32>(addr::save_problem_bit9_kept); }
inline Ref<s32> yes_no_sound() { return *P<s32>(addr::yes_no_sound); }
inline Ref<s32> message_shown() { return *P<s32>(addr::message_shown); }
inline Ref<s32> league_standings_rows() { return *P<s32>(addr::league_standings_rows); }
inline Ref<u8> league_standings_entrant() { return *P<u8>(addr::league_standings_entrant); }
inline Ref<u8> league_standings_row_1_place() { return *P<u8>(addr::league_standings_row_1_place); }
inline Ref<u8> league_standings_row_2_place() { return *P<u8>(addr::league_standings_row_2_place); }
inline Ref<s32> story_result_money_counted() { return *P<s32>(addr::story_result_money_counted); }
inline Ref<s32> big_font_picture() { return *P<s32>(addr::big_font_picture); }
inline Ref<u8> story_panels() { return *P<u8>(addr::story_panels); }
inline Ref<s16> story_panel_counters() { return *P<s16>(addr::story_panel_counters); }
inline Ref<s32> number_digits_buffer() { return *P<s32>(addr::number_digits_buffer); }
inline Ref<s32> menu_camera_angle() { return *P<s32>(addr::menu_camera_angle); }
inline Ref<s32> scene_cast_values() { return *P<s32>(addr::scene_cast_values); }
inline Ref<s32> scene_cast_value_1() { return *P<s32>(addr::scene_cast_value_1); }
inline Ref<s32> story_chart_row_link_starts() { return *P<s32>(addr::story_chart_row_link_starts); }
inline Ref<s32> front_end_controller() { return *P<s32>(addr::front_end_controller); }
inline Ref<u16> choice_list_kept_choice() { return *P<u16>(addr::choice_list_kept_choice); }
inline Ref<u16> choice_list_value_1() { return *P<u16>(addr::choice_list_value_1); }
inline Ref<u16> choice_list_value_2() { return *P<u16>(addr::choice_list_value_2); }
inline Ref<u16> choice_list_value_3() { return *P<u16>(addr::choice_list_value_3); }
inline Ref<u16> choice_list_value_4() { return *P<u16>(addr::choice_list_value_4); }
inline Ref<s16> parameters_page_points_left() { return *P<s16>(addr::parameters_page_points_left); }
inline Ref<s32> entrance_fade_target() { return *P<s32>(addr::entrance_fade_target); }
inline Ref<s32> unpacked_slots() { return *P<s32>(addr::unpacked_slots); }
inline HybridNativeBitCastCell<s32, u32> sprite_cache_pictures() { auto* s = state::sprite_cache_slot(0u); return {s ? &s->picture.addr : nullptr, addr::sprite_cache_pictures}; }
inline HybridNativeCell<s32> sprite_cache_keeps() { auto* s = state::sprite_cache_slot(0u); return {s ? &s->keep : nullptr, addr::sprite_cache_keeps}; }
inline HybridNativeCell<s32> sprite_cache_flags() { auto* s = state::sprite_cache_slot(0u); return {s ? &s->flags : nullptr, addr::sprite_cache_flags}; }
inline Cell<u8, CellMode::Native> story_chart_widest() { return Cell<u8, CellMode::Native>(&state::tier1().wave5_ovl.story_chart_widest); }
inline Ref<s32> profile_field_text_buffer() { return *P<s32>(addr::profile_field_text_buffer); }
inline Ref<u8> keyboard_buffer() { return *P<u8>(addr::keyboard_buffer); }
inline Ref<s32> front_end_root_bone() { return *P<s32>(addr::front_end_root_bone); }
inline Ref<s32> effect_group_bone_child() { return *P<s32>(addr::effect_group_bone_child); }
inline Ref<s32> effect_group_bone_matrix() { return *P<s32>(addr::effect_group_bone_matrix); }
inline Ref<s32> preview_man_animation() { return *P<s32>(addr::preview_man_animation); }
inline Ref<s32> preview_man_animation_2() { return *P<s32>(addr::preview_man_animation_2); }
inline Ref<u8> moves_page_used_groups() { return *P<u8>(addr::moves_page_used_groups); }
inline Ref<u16> story_chart_scroll_step_2() { return *P<u16>(addr::story_chart_scroll_step_2); }
inline Ref<s32> effect_group() { return *P<s32>(addr::effect_group); }
inline Ref<s32> screen_fade() { return *P<s32>(addr::screen_fade); }
inline Ref<s16> light_colour_red() { return *P<s16>(addr::light_colour_red); }
inline Ref<s16> light_colour_green() { return *P<s16>(addr::light_colour_green); }
inline Ref<s16> light_colour_blue() { return *P<s16>(addr::light_colour_blue); }
inline Ref<u16> light_colour_excess() { return *P<u16>(addr::light_colour_excess); }
inline Ref<s32> editor_preview_flags() { return *P<s32>(addr::editor_preview_flags); }
inline Ref<s32> actor_mode() { return *P<s32>(addr::actor_mode); }
inline Ref<u8> actor_light_strength() { return *P<u8>(addr::actor_light_strength); }
inline Ref<s32> streamed_picture_slot_files() { return *P<s32>(addr::streamed_picture_slot_files); }
inline Ref<s32> streamed_picture_slot_pictures() { return *P<s32>(addr::streamed_picture_slot_pictures); }
inline Ref<s32> streamed_picture_slot_flags() { return *P<s32>(addr::streamed_picture_slot_flags); }
inline Ref<s32> move_preview_flags() { return *P<s32>(addr::move_preview_flags); }
inline Ref<s32> moveset_query_move_list_ptr() { return *P<s32>(addr::moveset_query_move_list_ptr); }
inline Ref<s32> sprite_fades() { return *P<s32>(addr::sprite_fades); }
inline Ref<s32> menu_chain_bone_middle() { return *P<s32>(addr::menu_chain_bone_middle); }
inline Ref<s32> menu_chain_bone_middle_next() { return *P<s32>(addr::menu_chain_bone_middle_next); }
inline Ref<s32> menu_chain_bone_middle_vertices() { return *P<s32>(addr::menu_chain_bone_middle_vertices); }
inline Ref<s32> menu_chain_bone_middle_display_list() { return *P<s32>(addr::menu_chain_bone_middle_display_list); }
inline Ref<P<void>> menu_chain_bone_middle_draw_object() { return *P<P<void>>(addr::menu_chain_bone_middle_draw_object); }
inline Ref<s32> menu_chain_bone_middle_matrix() { return *P<s32>(addr::menu_chain_bone_middle_matrix); }
inline Ref<s32> menu_root_bone() { return *P<s32>(addr::menu_root_bone); }
inline Ref<s32> scene_root_bone_child() { return *P<s32>(addr::scene_root_bone_child); }
inline Ref<s32> front_end_frame_records() { return *P<s32>(addr::front_end_frame_records); }
inline Ref<u8> story_chart_rows() { return *P<u8>(addr::story_chart_rows); }
inline Ref<s32> last_front_end_controller() { return *P<s32>(addr::last_front_end_controller); }
inline Ref<u8> part_choices() { return *P<u8>(addr::part_choices); }
inline Ref<s8> part_choice_13() { return *P<s8>(addr::part_choice_13); }
inline Ref<s8> part_choice_14() { return *P<s8>(addr::part_choice_14); }
inline Ref<s8> part_choice_15() { return *P<s8>(addr::part_choice_15); }
inline Ref<s8> part_choice_16() { return *P<s8>(addr::part_choice_16); }
inline Ref<s32> superstar_editor_heap_copy_6() { return *P<s32>(addr::superstar_editor_heap_copy_6); }
inline Ref<u16> story_chart_scroll_step() { return *P<u16>(addr::story_chart_scroll_step); }
inline Ref<u8> rematch_costumes() { return *P<u8>(addr::rematch_costumes); }
inline Ref<u8> rematch_costume_1() { return *P<u8>(addr::rematch_costume_1); }
inline Ref<u8> rematch_costume_2() { return *P<u8>(addr::rematch_costume_2); }
inline Ref<u8> rematch_costume_3() { return *P<u8>(addr::rematch_costume_3); }
inline Ref<s32> menu_chain_bone_outer() { return *P<s32>(addr::menu_chain_bone_outer); }
inline Ref<s32> menu_chain_bone_outer_next() { return *P<s32>(addr::menu_chain_bone_outer_next); }
inline Ref<s32> menu_chain_bone_outer_vertices() { return *P<s32>(addr::menu_chain_bone_outer_vertices); }
inline Ref<s32> menu_chain_bone_outer_display_list() { return *P<s32>(addr::menu_chain_bone_outer_display_list); }
inline Ref<P<void>> menu_chain_bone_outer_draw_object() { return *P<P<void>>(addr::menu_chain_bone_outer_draw_object); }
inline Ref<s32> menu_chain_bone_outer_matrix() { return *P<s32>(addr::menu_chain_bone_outer_matrix); }
inline Ref<s16> preview_man_turned_x() { return *P<s16>(addr::preview_man_turned_x); }
inline Ref<s16> preview_man_turned_y() { return *P<s16>(addr::preview_man_turned_y); }
inline Ref<s16> preview_man_turned_z() { return *P<s16>(addr::preview_man_turned_z); }
inline Ref<s16> preview_actor_angles() { return *P<s16>(addr::preview_actor_angles); }
inline Ref<s16> preview_man_places() { return *P<s16>(addr::preview_man_places); }
inline Ref<s16> preview_man_0_y() { return *P<s16>(addr::preview_man_0_y); }
inline Ref<s16> preview_man_0_z() { return *P<s16>(addr::preview_man_0_z); }
inline Ref<s16> preview_man_angles() { return *P<s16>(addr::preview_man_angles); }
inline Ref<s16> preview_man_1_x() { return *P<s16>(addr::preview_man_1_x); }
inline Ref<s16> preview_man_1_y() { return *P<s16>(addr::preview_man_1_y); }
inline Ref<s16> preview_man_1_z() { return *P<s16>(addr::preview_man_1_z); }
inline Ref<s16> preview_man_1_angle() { return *P<s16>(addr::preview_man_1_angle); }
inline Ref<s16> preview_man_2_x() { return *P<s16>(addr::preview_man_2_x); }
inline Ref<s16> preview_man_2_y() { return *P<s16>(addr::preview_man_2_y); }
inline Ref<s16> preview_man_2_z() { return *P<s16>(addr::preview_man_2_z); }
inline Ref<s16> preview_man_2_angle() { return *P<s16>(addr::preview_man_2_angle); }
inline Ref<s16> preview_place_distance() { return *P<s16>(addr::preview_place_distance); }
inline Ref<s16> preview_place_angle() { return *P<s16>(addr::preview_place_angle); }
inline Ref<s16> preview_place_distance_2() { return *P<s16>(addr::preview_place_distance_2); }
inline Ref<s16> chart_scroll_target_x() { return *P<s16>(addr::chart_scroll_target_x); }
inline Ref<s32> group_slots() { return *P<s32>(addr::group_slots); }
inline Ref<u8> part_row_colour_choices() { return *P<u8>(addr::part_row_colour_choices); }
inline Ref<s32> streamed_picture_buffer() { return *P<s32>(addr::streamed_picture_buffer); }
inline Ref<s32> front_end_layer_bones() { return *P<s32>(addr::front_end_layer_bones); }
inline Ref<s32> front_end_layer_bones_next() { return *P<s32>(addr::front_end_layer_bones_next); }
inline Ref<s32> scene_effects_slot_bone_list() { return *P<s32>(addr::scene_effects_slot_bone_list); }
inline Ref<s32> profile_name_buffer() { return *P<s32>(addr::profile_name_buffer); }
inline Ref<u16> rematch_superstars() { return *P<u16>(addr::rematch_superstars); }
inline Ref<u16> rematch_superstar_1() { return *P<u16>(addr::rematch_superstar_1); }
inline Ref<u16> rematch_superstar_2() { return *P<u16>(addr::rematch_superstar_2); }
inline Ref<u16> rematch_superstar_3() { return *P<u16>(addr::rematch_superstar_3); }
inline Ref<s32> vs_backdrop_tile_files() { return *P<s32>(addr::vs_backdrop_tile_files); }
inline Ref<s32> vs_backdrop_tile_pictures() { return *P<s32>(addr::vs_backdrop_tile_pictures); }
inline Ref<s32> vs_backdrop_tile_flags() { return *P<s32>(addr::vs_backdrop_tile_flags); }
inline Ref<P<void>> scene_actors() { return *P<P<void>>(addr::scene_actors); }
inline Ref<s32> front_end_level() { return *P<s32>(addr::front_end_level); }
inline Ref<s32> camera_focus_blend() { return *P<s32>(addr::camera_focus_blend); }
inline Ref<s32> vs_tile_buffer() { return *P<s32>(addr::vs_tile_buffer); }
inline Ref<s16> chart_scroll_target_y() { return *P<s16>(addr::chart_scroll_target_y); }
inline Ref<s32> moveset_copy() { return *P<s32>(addr::moveset_copy); }
inline Ref<s16> scene_frame_count() { return *P<s16>(addr::scene_frame_count); }
inline Ref<s32> story_chart_branch_links() { return *P<s32>(addr::story_chart_branch_links); }
inline Ref<s32> entrant_word() { return *P<s32>(addr::entrant_word); }
inline Ref<u8> entrant_word_low_byte() { return *P<u8>(addr::entrant_word_low_byte); }
inline Ref<u8> cursor_part_choices() { return *P<u8>(addr::cursor_part_choices); }
inline Ref<s32> title_record_backup() { return *P<s32>(addr::title_record_backup); }
inline Ref<s32> front_end_button_repeat_timers() { return *P<s32>(addr::front_end_button_repeat_timers); }
inline Ref<s32> entrance_partner_count() { return *P<s32>(addr::entrance_partner_count); }
inline Ref<u8> story_chart_row_nodes() { return *P<u8>(addr::story_chart_row_nodes); }
inline Ref<s32> scene_actor_part_states() { return *P<s32>(addr::scene_actor_part_states); }
inline Ref<u8> part_saved_choice_1() { return *P<u8>(addr::part_saved_choice_1); }
inline Ref<u8> part_saved_choice_2() { return *P<u8>(addr::part_saved_choice_2); }
inline Ref<u8> part_saved_choice_3() { return *P<u8>(addr::part_saved_choice_3); }
inline Ref<u8> part_saved_choice_4() { return *P<u8>(addr::part_saved_choice_4); }
inline Ref<u8> part_saved_choice_5() { return *P<u8>(addr::part_saved_choice_5); }
inline Ref<u8> part_saved_choice_6() { return *P<u8>(addr::part_saved_choice_6); }
inline Ref<u8> part_saved_choice_7() { return *P<u8>(addr::part_saved_choice_7); }
inline Ref<u8> part_saved_choice_8() { return *P<u8>(addr::part_saved_choice_8); }
inline Ref<u8> part_saved_choice_9() { return *P<u8>(addr::part_saved_choice_9); }
inline Ref<s32> front_end_half_ticks() { return *P<s32>(addr::front_end_half_ticks); }
inline Ref<s32> sorted_choice_list() { return *P<s32>(addr::sorted_choice_list); }
inline Ref<s32> group_slot_count() { return *P<s32>(addr::group_slot_count); }
inline Ref<s16> chart_scroll_x() { return *P<s16>(addr::chart_scroll_x); }
inline Ref<s32> entrance_other_actor_superstar_0() { return *P<s32>(addr::entrance_other_actor_superstar_0); }
inline Ref<s32> entrance_other_actor_superstar_1() { return *P<s32>(addr::entrance_other_actor_superstar_1); }
inline Ref<s32> entrance_other_actor_superstar_2() { return *P<s32>(addr::entrance_other_actor_superstar_2); }
inline Ref<s32> entrance_other_actor_superstar_3() { return *P<s32>(addr::entrance_other_actor_superstar_3); }
inline Ref<u16> sorted_choice_list_count() { return *P<u16>(addr::sorted_choice_list_count); }
inline Ref<s32> slot_lists() { return *P<s32>(addr::slot_lists); }
inline Ref<s32> entrance_walk_path() { return *P<s32>(addr::entrance_walk_path); }
inline Ref<s32> entrance_walk_direction() { return *P<s32>(addr::entrance_walk_direction); }
inline Ref<s32> entrance_walk_word_2() { return *P<s32>(addr::entrance_walk_word_2); }
inline Ref<s32> entrance_walk_word_3() { return *P<s32>(addr::entrance_walk_word_3); }
inline Ref<s32> match_men_layout() { return *P<s32>(addr::match_men_layout); }
inline Ref<s32> entrance_style() { return *P<s32>(addr::entrance_style); }
inline Ref<u8> entrance_style_speed_byte() { return *P<u8>(addr::entrance_style_speed_byte); }
inline Ref<P<void>> moves_page_group_count() { return *P<P<void>>(addr::moves_page_group_count); }
inline Ref<s16> front_end_effects_ready() { return *P<s16>(addr::front_end_effects_ready); }
inline Ref<s32> text_items() { return *P<s32>(addr::text_items); }
inline Ref<s32> slot_lists_saved_copy() { return *P<s32>(addr::slot_lists_saved_copy); }
inline Ref<s32> scene_actor_light_vector() { return *P<s32>(addr::scene_actor_light_vector); }
inline Ref<s32> edited_moveset() { return *P<s32>(addr::edited_moveset); }
inline Ref<u8> ko_move_count() { return *P<u8>(addr::ko_move_count); }
inline Ref<u8> blood_move_count() { return *P<u8>(addr::blood_move_count); }
inline Ref<s32> actor_modes() { return *P<s32>(addr::actor_modes); }
inline Ref<s32> actor_mode_1() { return *P<s32>(addr::actor_mode_1); }
inline Ref<s32> actor_mode_2() { return *P<s32>(addr::actor_mode_2); }
inline Ref<s32> actor_mode_3() { return *P<s32>(addr::actor_mode_3); }
inline Ref<s32> front_end_frame_ticks() { return *P<s32>(addr::front_end_frame_ticks); }
inline Ref<u16> story_match_extra_flags() { return *P<u16>(addr::story_match_extra_flags); }
inline Ref<s16> chart_scroll_y() { return *P<s16>(addr::chart_scroll_y); }
inline Ref<u8> part_colours() { return *P<u8>(addr::part_colours); }
inline Ref<u8> part_second_colours() { return *P<u8>(addr::part_second_colours); }
inline Ref<u8> part_colours_part_13() { return *P<u8>(addr::part_colours_part_13); }
inline Ref<s8> part_second_colour_part_13() { return *P<s8>(addr::part_second_colour_part_13); }
inline Ref<u8> part_colours_part_15() { return *P<u8>(addr::part_colours_part_15); }
inline Ref<u8> part_colours_part_16() { return *P<u8>(addr::part_colours_part_16); }
inline Ref<s32> edit_costume_record() { return *P<s32>(addr::edit_costume_record); }
inline Ref<s32> scene_arena() { return *P<s32>(addr::scene_arena); }
inline Ref<s32> previous_frame_image() { return *P<s32>(addr::previous_frame_image); }
inline Ref<s32> unpacked_abilities() { return *P<s32>(addr::unpacked_abilities); }
inline Ref<s32> menu_chain_bone_inner() { return *P<s32>(addr::menu_chain_bone_inner); }
inline Ref<s32> menu_chain_bone_inner_next() { return *P<s32>(addr::menu_chain_bone_inner_next); }
inline Ref<s32> menu_chain_bone_inner_vertices() { return *P<s32>(addr::menu_chain_bone_inner_vertices); }
inline Ref<s32> menu_chain_bone_inner_display_list() { return *P<s32>(addr::menu_chain_bone_inner_display_list); }
inline Ref<P<void>> menu_chain_bone_inner_draw_object() { return *P<P<void>>(addr::menu_chain_bone_inner_draw_object); }
inline Ref<s32> menu_chain_bone_inner_matrix() { return *P<s32>(addr::menu_chain_bone_inner_matrix); }
inline Cell<s16, CellMode::Native> scene_panel_set() { return Cell<s16, CellMode::Native>(&state::tier1().wave5_ovl.scene_panel_set); }
inline Cell<s32, CellMode::Native> league_end_question_done() { return Cell<s32, CellMode::Native>(&state::tier1().wave5_ovl.league_end_question_done); }
inline Ref<s32> intro_set() { return *P<s32>(addr::intro_set); }
inline Ref<s32> costume_copies() { return *P<s32>(addr::costume_copies); }
inline Ref<s32> entrance_actor_phases() { return *P<s32>(addr::entrance_actor_phases); }
inline Ref<s32> entrance_actor_phase_1() { return *P<s32>(addr::entrance_actor_phase_1); }
inline Ref<s32> entrance_actor_phase_2() { return *P<s32>(addr::entrance_actor_phase_2); }
inline Ref<s16> story_text_bank() { return *P<s16>(addr::story_text_bank); }
inline Ref<s32> front_end_pad_record() { return *P<s32>(addr::front_end_pad_record); }
inline Ref<u16> pad_held() { return *P<u16>(addr::pad_held); }
inline Ref<u16> pad_pressed() { return *P<u16>(addr::pad_pressed); }
inline Ref<u16> pad_repeat() { return *P<u16>(addr::pad_repeat); }
inline Ref<s8> pad_stick_x() { return *P<s8>(addr::pad_stick_x); }
inline Ref<s8> pad_stick_y() { return *P<s8>(addr::pad_stick_y); }
inline Ref<u16> button_row_label_set() { return *P<u16>(addr::button_row_label_set); }
inline Ref<u16> front_end_pad_repeats() { return *P<u16>(addr::front_end_pad_repeats); }
inline Ref<s32> pak_reinit_flags() { return *P<s32>(addr::pak_reinit_flags); }
inline Ref<s32> slot_move_list() { return *P<s32>(addr::slot_move_list); }
inline Ref<s32> scene_cast_costumes() { return *P<s32>(addr::scene_cast_costumes); }
inline Ref<s32> scene_cast_costume_1() { return *P<s32>(addr::scene_cast_costume_1); }
inline Ref<s32> scene_cast_costume_2() { return *P<s32>(addr::scene_cast_costume_2); }
inline Ref<s32> scene_cast_costume_3() { return *P<s32>(addr::scene_cast_costume_3); }
inline Ref<s16> picture_script_now() { return *P<s16>(addr::picture_script_now); }
inline Ref<s32> move_choice_list() { return *P<s32>(addr::move_choice_list); }
inline Ref<u8> scene_light_ambient() { return *P<u8>(addr::scene_light_ambient); }
inline Ref<u16> text_box_kind() { return *P<u16>(addr::text_box_kind); }
inline Ref<s32> actor_marks() { return *P<s32>(addr::actor_marks); }
inline Ref<s32> actor_mark_1() { return *P<s32>(addr::actor_mark_1); }
inline Ref<s32> actor_mark_2() { return *P<s32>(addr::actor_mark_2); }
inline Ref<s32> field_choice_texts() { return *P<s32>(addr::field_choice_texts); }
inline Ref<s16> text_box_state() { return *P<s16>(addr::text_box_state); }
inline Cell<s32, CellMode::Native> scene_men_count() { return Cell<s32, CellMode::Native>(&state::tier1().wave5_ovl.scene_men_count); }

// === Scene / Camera / Lighting [0x801066E0 - 0x80144733] ===
//     scene text and camera moves, entrance captions and walks, ring intros, scene scripts, intro sequence, effects, scene layers, video list, scene shots and fades, pause menu
inline Cell<u16, CellMode::Native> scene_text() { return Cell<u16, CellMode::Native>(&state::tier1().wave5_ovl.scene_text); }
inline Ref<u16> parameters_page_preset_values_13() { return *P<u16>(addr::parameters_page_preset_values_13); }
inline Ref<s32> scene_fixed_text_ids() { return *P<s32>(addr::scene_fixed_text_ids); }
inline Ref<s32> scene_camera_moves() { return *P<s32>(addr::scene_camera_moves); }
inline Ref<u16> credits_roll_rows() { return *P<u16>(addr::credits_roll_rows); }
inline Ref<u16> credits_roll_row_0_right_text() { return *P<u16>(addr::credits_roll_row_0_right_text); }
inline Ref<s32> entrance_caption_frame_list() { return *P<s32>(addr::entrance_caption_frame_list); }
inline Ref<P<u16>> entrance_caption_venue_frames() { return *P<P<u16>>(addr::entrance_caption_venue_frames); }
inline Ref<u16> entrance_caption_belt_texts() { return *P<u16>(addr::entrance_caption_belt_texts); }
inline Ref<u8> entrance_special_walk_paths() { return *P<u8>(addr::entrance_special_walk_paths); }
inline Ref<u8> ring_intro_codes_by_rule_byte() { return *P<u8>(addr::ring_intro_codes_by_rule_byte); }
inline Ref<u8> ring_intro_codes_by_match_kind() { return *P<u8>(addr::ring_intro_codes_by_match_kind); }
inline Ref<u8> ring_intro_codes_by_time_limit() { return *P<u8>(addr::ring_intro_codes_by_time_limit); }
inline Ref<u8> ring_intro_codes() { return *P<u8>(addr::ring_intro_codes); }
inline Ref<s32> with_text_blank_texture() { return *P<s32>(addr::with_text_blank_texture); }
inline Ref<s32> entrance_held_sound() { return *P<s32>(addr::entrance_held_sound); }
inline Ref<s32> video_time() { return *P<s32>(addr::video_time); }
inline Ref<s32> entrance_phase_frames() { return *P<s32>(addr::entrance_phase_frames); }
inline Ref<s32> entrance_walk_superstar_list() { return *P<s32>(addr::entrance_walk_superstar_list); }
inline Ref<s32> entrance_walk_superstar_list_path() { return *P<s32>(addr::entrance_walk_superstar_list_path); }
inline Ref<u8> scene_stage_by_scene() { return *P<u8>(addr::scene_stage_by_scene); }
inline Ref<s32> scene_animation_values() { return *P<s32>(addr::scene_animation_values); }
inline Ref<u16> scene_animation_flags() { return *P<u16>(addr::scene_animation_flags); }
inline Ref<s16> scene_anim_camera_height_offsets() { return *P<s16>(addr::scene_anim_camera_height_offsets); }
inline Ref<s32> victory_scene_table() { return *P<s32>(addr::victory_scene_table); }
inline Ref<s32> scene_marks() { return *P<s32>(addr::scene_marks); }
inline Ref<u16> championship_scene_text_files() { return *P<u16>(addr::championship_scene_text_files); }
inline Ref<s32> scene_script_commands() { return *P<s32>(addr::scene_script_commands); }
inline Ref<s32> scene_path_pointers() { return *P<s32>(addr::scene_path_pointers); }
inline Ref<s16> actor_mark_table_x() { return *P<s16>(addr::actor_mark_table_x); }
inline Ref<s16> actor_mark_table_z() { return *P<s16>(addr::actor_mark_table_z); }
inline Ref<u16> actor_mark_table_facing() { return *P<u16>(addr::actor_mark_table_facing); }
inline Ref<s32> intro_featured_name_texts() { return *P<s32>(addr::intro_featured_name_texts); }
inline Ref<u16> intro_featured_name_styles() { return *P<u16>(addr::intro_featured_name_styles); }
inline Ref<s32> name_ticker_vertices() { return *P<s32>(addr::name_ticker_vertices); }
inline Ref<u8> name_ticker_letters_base() { return *P<u8>(addr::name_ticker_letters_base); }
inline Ref<s32> intro_layer_pictures_by_file() { return *P<s32>(addr::intro_layer_pictures_by_file); }
inline Ref<s32> rock_catchphrase_pieces() { return *P<s32>(addr::rock_catchphrase_pieces); }
inline Ref<s32> rock_catchphrase_piece_1() { return *P<s32>(addr::rock_catchphrase_piece_1); }
inline Ref<s32> rock_catchphrase_piece_2() { return *P<s32>(addr::rock_catchphrase_piece_2); }
inline Ref<u16> intro_step_3_sound_cues() { return *P<u16>(addr::intro_step_3_sound_cues); }
inline Ref<u16> intro_step_5_sound_cues() { return *P<u16>(addr::intro_step_5_sound_cues); }
inline Ref<P<void>> intro_scene_animations() { return *P<P<void>>(addr::intro_scene_animations); }
inline Ref<u16> intro_set_stages() { return *P<u16>(addr::intro_set_stages); }
inline Ref<s32> intro_set_object_placements() { return *P<s32>(addr::intro_set_object_placements); }
inline Ref<s8> intro_set_stage_effects() { return *P<s8>(addr::intro_set_stage_effects); }
inline Ref<u16> intro_logo_card_table() { return *P<u16>(addr::intro_logo_card_table); }
inline Ref<s32> intro_entry_tick_counts() { return *P<s32>(addr::intro_entry_tick_counts); }
inline Ref<s32> intro_layer_vertices() { return *P<s32>(addr::intro_layer_vertices); }
inline Ref<s32> intro_layer_display_list() { return *P<s32>(addr::intro_layer_display_list); }
inline Ref<s32> effect_sprite_quad_vertices() { return *P<s32>(addr::effect_sprite_quad_vertices); }
inline Ref<s32> effect_finish_display_list() { return *P<s32>(addr::effect_finish_display_list); }
inline Ref<u8> effect_colour_table() { return *P<u8>(addr::effect_colour_table); }
inline Ref<u8> effect_colour_table_g() { return *P<u8>(addr::effect_colour_table_g); }
inline Ref<u8> effect_colour_table_b() { return *P<u8>(addr::effect_colour_table_b); }
inline Ref<s32> effect_sprite_records() { return *P<s32>(addr::effect_sprite_records); }
inline Ref<s32> effect_kind_3_sprite() { return *P<s32>(addr::effect_kind_3_sprite); }
inline Ref<s32> effect_kind_4_sprite() { return *P<s32>(addr::effect_kind_4_sprite); }
inline Ref<s32> effect_kind_5_sprite() { return *P<s32>(addr::effect_kind_5_sprite); }
inline Ref<s32> effect_burst_sprite() { return *P<s32>(addr::effect_burst_sprite); }
inline Ref<s32> effect_burst_sprite_vertices() { return *P<s32>(addr::effect_burst_sprite_vertices); }
inline Ref<u16> effect_burst_sprite_vertex_count() { return *P<u16>(addr::effect_burst_sprite_vertex_count); }
inline Ref<s32> effect_kind_10_sprite() { return *P<s32>(addr::effect_kind_10_sprite); }
inline Ref<s32> effect_kind_11_sprite() { return *P<s32>(addr::effect_kind_11_sprite); }
inline Ref<s32> scene_effects_default_emitter() { return *P<s32>(addr::scene_effects_default_emitter); }
inline Ref<s32> effect_particle_spin_angle() { return *P<s32>(addr::effect_particle_spin_angle); }
inline Ref<s32> scene_effects_bank() { return *P<s32>(addr::scene_effects_bank); }
inline Ref<u8> cleared_looks_byte_3_by_superstar() { return *P<u8>(addr::cleared_looks_byte_3_by_superstar); }
inline Ref<s32> scene_front_layer_bone() { return *P<s32>(addr::scene_front_layer_bone); }
inline Ref<s32> scene_front_layer_bone_next() { return *P<s32>(addr::scene_front_layer_bone_next); }
inline Ref<s32> scene_front_layer_bone_vertices() { return *P<s32>(addr::scene_front_layer_bone_vertices); }
inline Ref<s32> scene_front_layer_bone_list() { return *P<s32>(addr::scene_front_layer_bone_list); }
inline Ref<P<void>> scene_front_layer_bone_draw_object() { return *P<P<void>>(addr::scene_front_layer_bone_draw_object); }
inline Ref<s32> scene_front_layer_bone_matrix() { return *P<s32>(addr::scene_front_layer_bone_matrix); }
inline Ref<s32> scene_middle_layer_bone() { return *P<s32>(addr::scene_middle_layer_bone); }
inline Ref<s32> scene_middle_layer_bone_next() { return *P<s32>(addr::scene_middle_layer_bone_next); }
inline Ref<s32> scene_middle_layer_bone_vertices() { return *P<s32>(addr::scene_middle_layer_bone_vertices); }
inline Ref<s32> scene_middle_layer_bone_list() { return *P<s32>(addr::scene_middle_layer_bone_list); }
inline Ref<P<void>> scene_middle_layer_bone_draw_object() { return *P<P<void>>(addr::scene_middle_layer_bone_draw_object); }
inline Ref<s32> scene_middle_layer_bone_matrix() { return *P<s32>(addr::scene_middle_layer_bone_matrix); }
inline Ref<s32> scene_back_layer_bone() { return *P<s32>(addr::scene_back_layer_bone); }
inline Ref<s32> scene_back_layer_bone_next() { return *P<s32>(addr::scene_back_layer_bone_next); }
inline Ref<s32> scene_back_layer_bone_vertices() { return *P<s32>(addr::scene_back_layer_bone_vertices); }
inline Ref<s32> scene_back_layer_bone_list() { return *P<s32>(addr::scene_back_layer_bone_list); }
inline Ref<P<void>> scene_back_layer_bone_draw_object() { return *P<P<void>>(addr::scene_back_layer_bone_draw_object); }
inline Ref<s32> scene_back_layer_bone_matrix() { return *P<s32>(addr::scene_back_layer_bone_matrix); }
inline Cell<s32, CellMode::Native> entrance_frame_sound() { return Cell<s32, CellMode::Native>(&state::tier1().wave5_ovl.entrance_frame_sound); }
inline Cell<s32, CellMode::Native> after_match_song() { return Cell<s32, CellMode::Native>(&state::tier1().wave5_ovl.after_match_song); }
inline Cell<s32, CellMode::Native> entrance_step_time() { return Cell<s32, CellMode::Native>(&state::tier1().wave5_ovl.entrance_step_time); }
inline Ref<s32> used_camera_shots() { return *P<s32>(addr::used_camera_shots); }
inline Ref<s32> entering_entrant() { return *P<s32>(addr::entering_entrant); }
inline Ref<s32> entrance_shot_phase() { return *P<s32>(addr::entrance_shot_phase); }
inline Ref<s32> entrance_caption_sound_played() { return *P<s32>(addr::entrance_caption_sound_played); }
inline Ref<s32> after_match_flags() { return *P<s32>(addr::after_match_flags); }
inline Ref<f32> entrance_camera_focus_x() { return *P<f32>(addr::entrance_camera_focus_x); }
inline Ref<f32> entrance_camera_focus_y() { return *P<f32>(addr::entrance_camera_focus_y); }
inline Ref<f32> entrance_camera_focus_z() { return *P<f32>(addr::entrance_camera_focus_z); }
inline Ref<s32> entrance_camera_blend_left() { return *P<s32>(addr::entrance_camera_blend_left); }
inline Ref<s32> fade_step() { return *P<s32>(addr::fade_step); }
inline Ref<s32> entrance_caption_text() { return *P<s32>(addr::entrance_caption_text); }
inline Ref<u8> entrance_caption_second_text() { return *P<u8>(addr::entrance_caption_second_text); }
inline Ref<s32> after_match_saved_names() { return *P<s32>(addr::after_match_saved_names); }
inline Ref<u8> after_match_table_entry_index() { return *P<u8>(addr::after_match_table_entry_index); }
inline Ref<s32> video_entry() { return *P<s32>(addr::video_entry); }
inline Ref<s32> video_list() { return *P<s32>(addr::video_list); }
inline Ref<s32> entrance_stage_style_bits() { return *P<s32>(addr::entrance_stage_style_bits); }
inline Ref<s32> entrance_stage_step_frames() { return *P<s32>(addr::entrance_stage_step_frames); }
inline Ref<s16> victory_scene() { return *P<s16>(addr::victory_scene); }
inline Ref<s16> scene_wait_count() { return *P<s16>(addr::scene_wait_count); }
inline Ref<s16> scene_waiting_command() { return *P<s16>(addr::scene_waiting_command); }
inline Ref<s16> scene_skipped() { return *P<s16>(addr::scene_skipped); }
inline Ref<u16> scene_onscreen_mask() { return *P<u16>(addr::scene_onscreen_mask); }
inline Ref<f32> scene_shot_focus_x() { return *P<f32>(addr::scene_shot_focus_x); }
inline Ref<f32> scene_shot_focus_y() { return *P<f32>(addr::scene_shot_focus_y); }
inline Ref<f32> scene_shot_focus_z() { return *P<f32>(addr::scene_shot_focus_z); }
inline Ref<s32> scene_shot_camera_arg() { return *P<s32>(addr::scene_shot_camera_arg); }
inline Ref<s32> scene_shot() { return *P<s32>(addr::scene_shot); }
inline Cell<s32, CellMode::Native> fade_step_b() { return Cell<s32, CellMode::Native>(&state::tier1().wave5_ovl.fade_step_b); }
inline Cell<s32, CellMode::Native> scene_fade_target() { return Cell<s32, CellMode::Native>(&state::tier1().wave5_ovl.scene_fade_target); }
inline Cell<s32, CellMode::Native> scene_fade_step() { return Cell<s32, CellMode::Native>(&state::tier1().wave5_ovl.scene_fade_step); }
inline Cell<s32, CellMode::Native> light_ease_step() { return Cell<s32, CellMode::Native>(&state::tier1().wave5_ovl.light_ease_step); }
inline Cell<u16, CellMode::Native> scene_question_text() { return Cell<u16, CellMode::Native>(&state::tier1().wave5_ovl.scene_question_text); }
inline Cell<s32, CellMode::Native> scene_entrance_sequence() { return Cell<s32, CellMode::Native>(&state::tier1().wave5_ovl.scene_entrance_sequence); }
inline Cell<s16, CellMode::Native> scene_song() { return Cell<s16, CellMode::Native>(&state::tier1().wave5_ovl.scene_song); }
inline Cell<s16, CellMode::Native> scene_running_effect() { return Cell<s16, CellMode::Native>(&state::tier1().wave5_ovl.scene_running_effect); }
inline Cell<u16, CellMode::Native> scene_command_frames() { return Cell<u16, CellMode::Native>(&state::tier1().wave5_ovl.scene_command_frames); }
inline Ref<s16> scene_men_superstars() { return *P<s16>(addr::scene_men_superstars); }
inline Ref<s16> scene_man_1_superstar() { return *P<s16>(addr::scene_man_1_superstar); }
inline Ref<s16> scene_man_2_superstar() { return *P<s16>(addr::scene_man_2_superstar); }
inline Ref<s16> scene_man_3_superstar() { return *P<s16>(addr::scene_man_3_superstar); }
inline Ref<s16> scene_men_costumes() { return *P<s16>(addr::scene_men_costumes); }
inline Ref<u16> scene_winner_extras_byte_6() { return *P<u16>(addr::scene_winner_extras_byte_6); }
inline Ref<u16> scene_text_bank() { return *P<u16>(addr::scene_text_bank); }
inline Ref<s32> picture_cache_small_slots() { return *P<s32>(addr::picture_cache_small_slots); }
inline Ref<u16> pause_picture_y() { return *P<u16>(addr::pause_picture_y); }
inline Ref<s16> pause_row_lit_pictures() { return *P<s16>(addr::pause_row_lit_pictures); }
inline Ref<s16> pause_cursor_row_places() { return *P<s16>(addr::pause_cursor_row_places); }
inline Ref<s8> pause_shade_sizes() { return *P<s8>(addr::pause_shade_sizes); }
inline Ref<s8> pause_shade_step() { return *P<s8>(addr::pause_shade_step); }
inline Ref<u8> pause_player_counts() { return *P<u8>(addr::pause_player_counts); }
inline Ref<s8> pause_list_index() { return *P<s8>(addr::pause_list_index); }
inline Ref<s8> pause_shade_up() { return *P<s8>(addr::pause_shade_up); }
inline Ref<s8> pause_end_countdown() { return *P<s8>(addr::pause_end_countdown); }

// === HUD Tables & Special Shots [0x80144800 - 0x80145204] ===
//     name box palettes, HUD messages, count-out digits, palette shifts, special camera shots, rebound steps, hit sounds, cage climbing
inline Ref<s16> name_box_palettes() { return *P<s16>(addr::name_box_palettes); }
inline Ref<s16> name_band_width() { return *P<s16>(addr::name_band_width); }
inline Ref<u8> name_box_buffer_half() { return *P<u8>(addr::name_box_buffer_half); }
inline Ref<u8> small_font_characters() { return *P<u8>(addr::small_font_characters); }
inline Ref<s32> hud_count_message_script() { return *P<s32>(addr::hud_count_message_script); }
inline Ref<s32> hud_rope_break_message() { return *P<s32>(addr::hud_rope_break_message); }
inline Ref<s32> hud_prize_grab_message() { return *P<s32>(addr::hud_prize_grab_message); }
inline Ref<s32> hud_count_messages() { return *P<s32>(addr::hud_count_messages); }
inline Ref<s32> hud_count_messages_alt() { return *P<s32>(addr::hud_count_messages_alt); }
inline Ref<u16> rw_clock_glyph_x() { return *P<u16>(addr::rw_clock_glyph_x); }
inline Ref<u16> count_out_digit_x_table() { return *P<u16>(addr::count_out_digit_x_table); }
inline Ref<u16> count_out_digit_x_2() { return *P<u16>(addr::count_out_digit_x_2); }
inline Ref<s32> hud_panel_picture_files() { return *P<s32>(addr::hud_panel_picture_files); }
inline Ref<s32> hud_panel_picture_files_alt() { return *P<s32>(addr::hud_panel_picture_files_alt); }
inline Ref<u16> hud_count_x_places() { return *P<u16>(addr::hud_count_x_places); }
inline Ref<u16> hud_count_x_place_1() { return *P<u16>(addr::hud_count_x_place_1); }
inline Ref<s32> hud_palette_table() { return *P<s32>(addr::hud_palette_table); }
inline Ref<s32> hud_panel_picture_by_pad_a() { return *P<s32>(addr::hud_panel_picture_by_pad_a); }
inline Ref<s32> hud_panel_picture_by_pad_b() { return *P<s32>(addr::hud_panel_picture_by_pad_b); }
inline Ref<u8> hud_special_blink_periods() { return *P<u8>(addr::hud_special_blink_periods); }
inline Ref<s8> palette_channel_shifts() { return *P<s8>(addr::palette_channel_shifts); }
inline Ref<s16> pin_count_sounds() { return *P<s16>(addr::pin_count_sounds); }
inline Ref<s16> rumble_countdown_sounds() { return *P<s16>(addr::rumble_countdown_sounds); }
inline Ref<s8> rumble_countdown_offset_placed() { return *P<s8>(addr::rumble_countdown_offset_placed); }
inline Ref<s16> count_out_sounds() { return *P<s16>(addr::count_out_sounds); }
inline Ref<s16> special_shot_distances() { return *P<s16>(addr::special_shot_distances); }
inline Ref<s16> special_shot_eye_heights() { return *P<s16>(addr::special_shot_eye_heights); }
inline Ref<s16> two_man_camera_last_shot() { return *P<s16>(addr::two_man_camera_last_shot); }
inline Ref<s16> two_man_camera_shot() { return *P<s16>(addr::two_man_camera_shot); }
inline Ref<u16> two_man_camera_view_chosen() { return *P<u16>(addr::two_man_camera_view_chosen); }
inline Ref<f32> special_shot_side_angles() { return *P<f32>(addr::special_shot_side_angles); }
inline Ref<u8> special_shot_side_quarter_turns() { return *P<u8>(addr::special_shot_side_quarter_turns); }
inline Ref<s16> special_camera_last_shot() { return *P<s16>(addr::special_camera_last_shot); }
inline Ref<s16> special_camera_shot_variant() { return *P<s16>(addr::special_camera_shot_variant); }
inline Ref<s16> camera_pair_height_flag() { return *P<s16>(addr::camera_pair_height_flag); }
inline Ref<u16> special_shot_side() { return *P<u16>(addr::special_shot_side); }
inline Ref<s32> wrestler_state_step_handlers() { return *P<s32>(addr::wrestler_state_step_handlers); }
inline Ref<s8> dazed_after_move_file_kinds() { return *P<s8>(addr::dazed_after_move_file_kinds); }
inline Ref<s16> lying_hit_total_thresholds() { return *P<s16>(addr::lying_hit_total_thresholds); }
inline Ref<s16> lying_hit_total_chances() { return *P<s16>(addr::lying_hit_total_chances); }
inline Ref<f32> rebound_step_distances() { return *P<f32>(addr::rebound_step_distances); }
inline Ref<f32> rebound_step_distances_2() { return *P<f32>(addr::rebound_step_distances_2); }
inline Ref<s32> reach_measure_step() { return *P<s32>(addr::reach_measure_step); }
inline Ref<u16> door_area_table() { return *P<u16>(addr::door_area_table); }
inline Ref<s32> door_area_table_1() { return *P<s32>(addr::door_area_table_1); }
inline Ref<s16> hit_sound_record_values() { return *P<s16>(addr::hit_sound_record_values); }
inline Ref<f32> cage_climb_steps_dir0() { return *P<f32>(addr::cage_climb_steps_dir0); }
inline Ref<f32> cage_climb_steps_dir2() { return *P<f32>(addr::cage_climb_steps_dir2); }
inline Ref<f32> cage_climb_steps_dir1() { return *P<f32>(addr::cage_climb_steps_dir1); }
inline Ref<f32> cage_climb_steps_dir3() { return *P<f32>(addr::cage_climb_steps_dir3); }
inline Ref<s16> cage_climber_knock_off_chances() { return *P<s16>(addr::cage_climber_knock_off_chances); }
inline Ref<s16> cage_climber_jolt_chances() { return *P<s16>(addr::cage_climber_jolt_chances); }
inline Ref<s16> cage_climber_hold_on_chances() { return *P<s16>(addr::cage_climber_hold_on_chances); }
inline Ref<s16> cage_climber_hold_on_chances_2() { return *P<s16>(addr::cage_climber_hold_on_chances_2); }

// === AI Plan & Chance Tables [0x8014526C - 0x801460A8] ===
//     plan tables, chances, factors, button rows and move-list sources used by the CPU AI
inline Ref<s16> ai_outside_plan_36_men_limits() { return *P<s16>(addr::ai_outside_plan_36_men_limits); }
inline Ref<s16> ai_outside_plan_36_men_limits_2() { return *P<s16>(addr::ai_outside_plan_36_men_limits_2); }
inline Ref<s32> ai_skill_chances() { return *P<s32>(addr::ai_skill_chances); }
inline Ref<s16> ai_in_ring_plan_9_chances() { return *P<s16>(addr::ai_in_ring_plan_9_chances); }
inline Ref<s16> ai_in_ring_plan_36_chances() { return *P<s16>(addr::ai_in_ring_plan_36_chances); }
inline Ref<s8> ai_in_ring_plan_127_down_times() { return *P<s8>(addr::ai_in_ring_plan_127_down_times); }
inline Ref<s32> ai_target_situation_skill_plan_table() { return *P<s32>(addr::ai_target_situation_skill_plan_table); }
inline Ref<s32> ai_target_far_plan_table() { return *P<s32>(addr::ai_target_far_plan_table); }
inline Ref<s32> ai_on_apron_plan_table() { return *P<s32>(addr::ai_on_apron_plan_table); }
inline Ref<s32> ai_target_far_meter_plan_table() { return *P<s32>(addr::ai_target_far_meter_plan_table); }
inline Ref<s16> ai_target_far_running_chances() { return *P<s16>(addr::ai_target_far_running_chances); }
inline Ref<s16> ai_target_special_plan_45_chances() { return *P<s16>(addr::ai_target_special_plan_45_chances); }
inline Ref<s16> ai_target_special_plan_101_chances() { return *P<s16>(addr::ai_target_special_plan_101_chances); }
inline Ref<s16> ai_target_special_plan_34_chances() { return *P<s16>(addr::ai_target_special_plan_34_chances); }
inline Ref<f32> ai_target_special_weapon_factors() { return *P<f32>(addr::ai_target_special_weapon_factors); }
inline Ref<s16> ai_target_near_chances() { return *P<s16>(addr::ai_target_near_chances); }
inline Ref<f32> ai_target_near_skill_factors() { return *P<f32>(addr::ai_target_near_skill_factors); }
inline Ref<s32> ai_running_attack_a_moves() { return *P<s32>(addr::ai_running_attack_a_moves); }
inline Ref<s32> ai_running_attack_b_moves() { return *P<s32>(addr::ai_running_attack_b_moves); }
inline Ref<s16> ai_running_attack_chances() { return *P<s16>(addr::ai_running_attack_chances); }
inline Ref<s32> ai_armed_target_defence_plan_table() { return *P<s32>(addr::ai_armed_target_defence_plan_table); }
inline Ref<s32> ai_ring_target_outside_plan_table() { return *P<s32>(addr::ai_ring_target_outside_plan_table); }
inline Ref<s16> ai_ring_target_outside_chances_2() { return *P<s16>(addr::ai_ring_target_outside_chances_2); }
inline Ref<s16> ai_ring_target_outside_chances() { return *P<s16>(addr::ai_ring_target_outside_chances); }
inline Ref<s16> ai_ring_target_outside_plan_44_chances() { return *P<s16>(addr::ai_ring_target_outside_plan_44_chances); }
inline Ref<s16> ai_ring_target_outside_plan_49_chances() { return *P<s16>(addr::ai_ring_target_outside_plan_49_chances); }
inline Ref<s16> ai_apron_target_outside_attack_chances() { return *P<s16>(addr::ai_apron_target_outside_attack_chances); }
inline Ref<s16> ai_apron_target_outside_run_chances() { return *P<s16>(addr::ai_apron_target_outside_run_chances); }
inline Ref<s16> ai_apron_target_outside_plan_49_chances() { return *P<s16>(addr::ai_apron_target_outside_plan_49_chances); }
inline Ref<s32> ai_apron_target_in_ring_near_plan_table() { return *P<s32>(addr::ai_apron_target_in_ring_near_plan_table); }
inline Ref<s32> profile_fixed_name_texts() { return *P<s32>(addr::profile_fixed_name_texts); }
inline Ref<s32> ai_apron_target_in_ring_plan_table() { return *P<s32>(addr::ai_apron_target_in_ring_plan_table); }
inline Ref<s16> ai_apron_target_in_ring_near_chances() { return *P<s16>(addr::ai_apron_target_in_ring_near_chances); }
inline Ref<s16> ai_apron_target_in_ring_plan_49_chances() { return *P<s16>(addr::ai_apron_target_in_ring_plan_49_chances); }
inline Ref<s32> ai_tag_apron_plan_table() { return *P<s32>(addr::ai_tag_apron_plan_table); }
inline Ref<s16> ai_tag_apron_plan_49_chances() { return *P<s16>(addr::ai_tag_apron_plan_49_chances); }
inline Ref<s16> ai_tag_apron_grapple_plan_7_chances() { return *P<s16>(addr::ai_tag_apron_grapple_plan_7_chances); }
inline Ref<s16> ai_tag_apron_strike_plan_7_chances() { return *P<s16>(addr::ai_tag_apron_strike_plan_7_chances); }
inline Ref<s16> ai_tag_apron_plan_6_chances() { return *P<s16>(addr::ai_tag_apron_plan_6_chances); }
inline Ref<s16> ai_tag_apron_plan_6_chances_2() { return *P<s16>(addr::ai_tag_apron_plan_6_chances_2); }
inline Ref<s32> ai_outside_to_ring_plan_table() { return *P<s32>(addr::ai_outside_to_ring_plan_table); }
inline Ref<s32> ai_outside_to_ring_near_plan_table() { return *P<s32>(addr::ai_outside_to_ring_near_plan_table); }
inline Ref<s16> ai_outside_to_ring_plan_101_chances() { return *P<s16>(addr::ai_outside_to_ring_plan_101_chances); }
inline Ref<s16> ai_outside_to_ring_chances() { return *P<s16>(addr::ai_outside_to_ring_chances); }
inline Ref<s16> ai_outside_to_ring_plan_9_chances() { return *P<s16>(addr::ai_outside_to_ring_plan_9_chances); }
inline Ref<s16> ai_outside_to_ring_strike_chances() { return *P<s16>(addr::ai_outside_to_ring_strike_chances); }
inline Ref<s16> ai_outside_to_ring_plan_9_chances_2() { return *P<s16>(addr::ai_outside_to_ring_plan_9_chances_2); }
inline Ref<s16> ai_outside_to_ring_plan_38_chances() { return *P<s16>(addr::ai_outside_to_ring_plan_38_chances); }
inline Ref<f32> ai_outside_to_ring_weapon_factors() { return *P<f32>(addr::ai_outside_to_ring_weapon_factors); }
inline Ref<s16> apron_retreat_chances() { return *P<s16>(addr::apron_retreat_chances); }
inline Ref<s16> ai_plan_89_down_time_limits() { return *P<s16>(addr::ai_plan_89_down_time_limits); }
inline Ref<s32> ai_grapple_answer_far_plan_table() { return *P<s32>(addr::ai_grapple_answer_far_plan_table); }
inline Ref<s32> ai_grapple_answer_mid_plan_table() { return *P<s32>(addr::ai_grapple_answer_mid_plan_table); }
inline Ref<s32> ai_grapple_answer_mid_roll_plan_table() { return *P<s32>(addr::ai_grapple_answer_mid_roll_plan_table); }
inline Ref<s32> ai_grapple_answer_near_plan_table() { return *P<s32>(addr::ai_grapple_answer_near_plan_table); }
inline Ref<s32> ai_grapple_answer_near_roll_plan_table() { return *P<s32>(addr::ai_grapple_answer_near_roll_plan_table); }
inline Ref<s32> ai_grapple_answer_level_5_plan_table() { return *P<s32>(addr::ai_grapple_answer_level_5_plan_table); }
inline Ref<f32> ai_grapple_answer_factors() { return *P<f32>(addr::ai_grapple_answer_factors); }
inline Ref<s16> ai_grapple_answer_chances() { return *P<s16>(addr::ai_grapple_answer_chances); }
inline Ref<s32> ai_strike_answer_plan_table() { return *P<s32>(addr::ai_strike_answer_plan_table); }
inline Ref<s32> ai_strike_answer_roll_plan_table() { return *P<s32>(addr::ai_strike_answer_roll_plan_table); }
inline Ref<f32> ai_strike_answer_factors() { return *P<f32>(addr::ai_strike_answer_factors); }
inline Ref<s16> runner_answer_chances() { return *P<s16>(addr::runner_answer_chances); }
inline Ref<s16> ai_strike_answer_chances() { return *P<s16>(addr::ai_strike_answer_chances); }
inline Ref<s32> ai_special_or_pick_b_plan_table() { return *P<s32>(addr::ai_special_or_pick_b_plan_table); }
inline Ref<s32> ai_special_or_pick_b_plan_table_2() { return *P<s32>(addr::ai_special_or_pick_b_plan_table_2); }
inline Ref<s16> ai_special_or_pick_b_chances() { return *P<s16>(addr::ai_special_or_pick_b_chances); }
inline Ref<s32> ai_special_or_pick_c_plan_table() { return *P<s32>(addr::ai_special_or_pick_c_plan_table); }
inline Ref<s32> ai_special_or_pick_c_plan_table_2() { return *P<s32>(addr::ai_special_or_pick_c_plan_table_2); }
inline Ref<s16> ai_special_or_pick_c_chances() { return *P<s16>(addr::ai_special_or_pick_c_chances); }
inline Ref<s32> ai_special_or_pick_plan_table() { return *P<s32>(addr::ai_special_or_pick_plan_table); }
inline Ref<s32> ai_special_or_pick_near_plan_table() { return *P<s32>(addr::ai_special_or_pick_near_plan_table); }
inline Ref<s32> ai_corner_target_near_plan_table() { return *P<s32>(addr::ai_corner_target_near_plan_table); }
inline Ref<s32> ai_corner_target_close_alt_plan_table() { return *P<s32>(addr::ai_corner_target_close_alt_plan_table); }
inline Ref<s32> ai_corner_target_far_plan_table() { return *P<s32>(addr::ai_corner_target_far_plan_table); }
inline Ref<s32> ai_corner_target_far_alt_plan_table() { return *P<s32>(addr::ai_corner_target_far_alt_plan_table); }
inline Ref<s16> ai_corner_target_down_limits() { return *P<s16>(addr::ai_corner_target_down_limits); }
inline Ref<s16> ai_corner_whipped_walk_chances() { return *P<s16>(addr::ai_corner_whipped_walk_chances); }
inline Ref<s16> ai_corner_target_combo_chances() { return *P<s16>(addr::ai_corner_target_combo_chances); }
inline Ref<s16> ai_corner_target_taunt_chances() { return *P<s16>(addr::ai_corner_target_taunt_chances); }
inline Ref<s16> ai_up_top_taunt_chances() { return *P<s16>(addr::ai_up_top_taunt_chances); }
inline Ref<s16> ai_up_top_timed_r_chances() { return *P<s16>(addr::ai_up_top_timed_r_chances); }
inline Ref<s32> ai_from_distance_fallback_plan_table() { return *P<s32>(addr::ai_from_distance_fallback_plan_table); }
inline Ref<s16> weight_class_chances() { return *P<s16>(addr::weight_class_chances); }
inline Ref<s16> ai_from_distance_taunt_chances() { return *P<s16>(addr::ai_from_distance_taunt_chances); }
inline Ref<s32> ai_away_from_target_plan_table() { return *P<s32>(addr::ai_away_from_target_plan_table); }
inline Ref<s16> ai_away_pick_up_chances() { return *P<s16>(addr::ai_away_pick_up_chances); }
inline Ref<s16> ai_away_plan_33_34_chances() { return *P<s16>(addr::ai_away_plan_33_34_chances); }
inline Ref<s16> ai_away_run_chances() { return *P<s16>(addr::ai_away_run_chances); }
inline Ref<s16> ai_away_plan_38_chances() { return *P<s16>(addr::ai_away_plan_38_chances); }
inline Ref<P<void>> ai_away_pick_up_weight_factors() { return *P<P<void>>(addr::ai_away_pick_up_weight_factors); }
inline Ref<s16> ai_lying_target_wait_chances() { return *P<s16>(addr::ai_lying_target_wait_chances); }
inline Ref<u16> ai_lying_target_taunt_chances() { return *P<u16>(addr::ai_lying_target_taunt_chances); }
inline Ref<s16> ai_ground_pin_position_move_slots() { return *P<s16>(addr::ai_ground_pin_position_move_slots); }
inline Ref<s16> ai_lying_move_follow_up_rows() { return *P<s16>(addr::ai_lying_move_follow_up_rows); }
inline Ref<s16> ai_lying_move_follow_up_rows_0_plan() { return *P<s16>(addr::ai_lying_move_follow_up_rows_0_plan); }
inline Ref<s16> ai_rising_target_taunt_chances() { return *P<s16>(addr::ai_rising_target_taunt_chances); }
inline Ref<s16> ai_rising_target_run_strike_chances() { return *P<s16>(addr::ai_rising_target_run_strike_chances); }
inline Ref<s32> ai_move_kind_moveset_rows() { return *P<s32>(addr::ai_move_kind_moveset_rows); }
inline Ref<s32> ai_move_kind_moveset_rows_0_mask() { return *P<s32>(addr::ai_move_kind_moveset_rows_0_mask); }
inline Ref<u16> ai_choice_bits_by_kind_group() { return *P<u16>(addr::ai_choice_bits_by_kind_group); }
inline Ref<s32> ai_cage_wall_target_plan_table() { return *P<s32>(addr::ai_cage_wall_target_plan_table); }
inline Ref<s16> ai_cage_wall_grapple_chances() { return *P<s16>(addr::ai_cage_wall_grapple_chances); }
inline Ref<u16> ai_cage_wall_climb_chances() { return *P<u16>(addr::ai_cage_wall_climb_chances); }
inline Ref<s16> ai_cage_wall_target_guard_chances() { return *P<s16>(addr::ai_cage_wall_target_guard_chances); }
inline Ref<f32> ai_cage_wall_target_guard_factors() { return *P<f32>(addr::ai_cage_wall_target_guard_factors); }
inline Ref<s16> ai_cage_wall_strike_chances() { return *P<s16>(addr::ai_cage_wall_strike_chances); }
inline Ref<f32> ai_cage_wall_strike_factors() { return *P<f32>(addr::ai_cage_wall_strike_factors); }
inline Ref<s16> ai_both_on_wall_attack_chances() { return *P<s16>(addr::ai_both_on_wall_attack_chances); }
inline Ref<s16> ai_both_on_wall_defend_chances() { return *P<s16>(addr::ai_both_on_wall_defend_chances); }
inline Ref<f32> ai_both_on_wall_attack_factors() { return *P<f32>(addr::ai_both_on_wall_attack_factors); }
inline Ref<s16> ai_off_ring_combo_chances() { return *P<s16>(addr::ai_off_ring_combo_chances); }
inline Ref<s16> ai_off_ring_leave_chances() { return *P<s16>(addr::ai_off_ring_leave_chances); }
inline Ref<u8> ai_ladder_match_action_chances() { return *P<u8>(addr::ai_ladder_match_action_chances); }
inline Ref<u16> rope_run_sticks_a() { return *P<u16>(addr::rope_run_sticks_a); }
inline Ref<u16> rope_run_sticks_b() { return *P<u16>(addr::rope_run_sticks_b); }
inline Ref<s32> ai_rope_run_rope_sides() { return *P<s32>(addr::ai_rope_run_rope_sides); }
inline Ref<s32> ai_strike_button_rows_0() { return *P<s32>(addr::ai_strike_button_rows_0); }
inline Ref<s32> ai_strike_button_rows_1() { return *P<s32>(addr::ai_strike_button_rows_1); }
inline Ref<s32> ai_strike_button_rows_2() { return *P<s32>(addr::ai_strike_button_rows_2); }
inline Ref<s32> ai_strike_button_rows_3() { return *P<s32>(addr::ai_strike_button_rows_3); }
inline Ref<s32> ai_strike_button_rows_4() { return *P<s32>(addr::ai_strike_button_rows_4); }
inline Ref<s32> ai_strike_button_rows_5() { return *P<s32>(addr::ai_strike_button_rows_5); }
inline Ref<s32> ai_strike_button_rows_6() { return *P<s32>(addr::ai_strike_button_rows_6); }
inline Ref<s32> ai_strike_button_rows_7() { return *P<s32>(addr::ai_strike_button_rows_7); }
inline Ref<u16> ai_quadrant_stick_buttons() { return *P<u16>(addr::ai_quadrant_stick_buttons); }
inline Ref<u16> ai_rising_attack_spot_sticks() { return *P<u16>(addr::ai_rising_attack_spot_sticks); }
inline Ref<s32> ai_rising_attack_rope_sides() { return *P<s32>(addr::ai_rising_attack_rope_sides); }
inline Ref<s32> ai_running_attack_rows_a() { return *P<s32>(addr::ai_running_attack_rows_a); }
inline Ref<s32> ai_running_attack_rows_b() { return *P<s32>(addr::ai_running_attack_rows_b); }
inline Ref<s16> ai_ground_position_move_slots() { return *P<s16>(addr::ai_ground_position_move_slots); }
inline Ref<s16> ai_front_grapple_wait_bases() { return *P<s16>(addr::ai_front_grapple_wait_bases); }
inline Ref<s16> ai_front_grapple_wait_spreads() { return *P<s16>(addr::ai_front_grapple_wait_spreads); }
inline Ref<s32> ai_front_grapple_buttons() { return *P<s32>(addr::ai_front_grapple_buttons); }
inline Ref<s32> ai_rear_grapple_buttons() { return *P<s32>(addr::ai_rear_grapple_buttons); }
inline Ref<s32> ai_front_grapple_buttons_flag_4() { return *P<s32>(addr::ai_front_grapple_buttons_flag_4); }
inline Ref<s32> ai_front_grapple_buttons_flag_4_ability() { return *P<s32>(addr::ai_front_grapple_buttons_flag_4_ability); }
inline Ref<s32> ai_rear_grapple_buttons_flag_4() { return *P<s32>(addr::ai_rear_grapple_buttons_flag_4); }
inline Ref<s32> ai_corner_grapple_buttons() { return *P<s32>(addr::ai_corner_grapple_buttons); }
inline Ref<s32> ai_corner_grapple_buttons_flag_4() { return *P<s32>(addr::ai_corner_grapple_buttons_flag_4); }
inline Ref<s32> ai_corner_rear_grapple_buttons() { return *P<s32>(addr::ai_corner_rear_grapple_buttons); }
inline Ref<s32> ai_corner_rear_grapple_buttons_flag_4() { return *P<s32>(addr::ai_corner_rear_grapple_buttons_flag_4); }
inline Ref<s16> ai_grapple_c_up_ring_chances() { return *P<s16>(addr::ai_grapple_c_up_ring_chances); }
inline Ref<u16> ai_grapple_c_up_elsewhere_chances() { return *P<u16>(addr::ai_grapple_c_up_elsewhere_chances); }
inline Ref<s32> ai_whip_side_candidates() { return *P<s32>(addr::ai_whip_side_candidates); }
inline Ref<s32> ai_free_direction_octant_rows() { return *P<s32>(addr::ai_free_direction_octant_rows); }
inline Ref<f32> ai_mash_chance_factors() { return *P<f32>(addr::ai_mash_chance_factors); }
inline Ref<f32> ai_mash_level_factors() { return *P<f32>(addr::ai_mash_level_factors); }
inline Ref<s16> ai_timed_r_dive_state_phases() { return *P<s16>(addr::ai_timed_r_dive_state_phases); }
inline Ref<s16> ai_timed_r_dive_state_phases_0_phase() { return *P<s16>(addr::ai_timed_r_dive_state_phases_0_phase); }
inline Ref<s16> ai_reversal_plan_chances() { return *P<s16>(addr::ai_reversal_plan_chances); }
inline Ref<s16> ai_plan_69_wait_bases() { return *P<s16>(addr::ai_plan_69_wait_bases); }
inline Ref<s16> ai_plan_69_wait_spreads() { return *P<s16>(addr::ai_plan_69_wait_spreads); }
inline Ref<s16> ai_guard_armed_target_chances() { return *P<s16>(addr::ai_guard_armed_target_chances); }
inline Ref<s16> ai_pick_up_weapon_chances() { return *P<s16>(addr::ai_pick_up_weapon_chances); }
inline Ref<s32> ai_plan_105_109_rows() { return *P<s32>(addr::ai_plan_105_109_rows); }
inline Ref<s32> ai_follow_up_plan_move_slots() { return *P<s32>(addr::ai_follow_up_plan_move_slots); }
inline Ref<u16> ai_climb_in_zone_sticks() { return *P<u16>(addr::ai_climb_in_zone_sticks); }
inline Ref<u16> ai_steer_grapple_octant_sticks() { return *P<u16>(addr::ai_steer_grapple_octant_sticks); }
inline Ref<u16> ai_steer_grapple_octant_sticks_alt() { return *P<u16>(addr::ai_steer_grapple_octant_sticks_alt); }
inline Ref<f32> ai_place_ladder_estimate_spreads() { return *P<f32>(addr::ai_place_ladder_estimate_spreads); }
inline Ref<f32> ai_ladder_man_attack_factors() { return *P<f32>(addr::ai_ladder_man_attack_factors); }
inline Ref<s16> ai_fetch_weapon_chances() { return *P<s16>(addr::ai_fetch_weapon_chances); }
inline Ref<s32> ai_move_list_a_sources() { return *P<s32>(addr::ai_move_list_a_sources); }
inline Ref<s32> ai_move_list_b_sources() { return *P<s32>(addr::ai_move_list_b_sources); }
inline Ref<s32> ai_move_list_c_sources() { return *P<s32>(addr::ai_move_list_c_sources); }
inline Ref<s32> ai_move_list_d_sources() { return *P<s32>(addr::ai_move_list_d_sources); }
inline Ref<s32> ai_move_list_e_sources() { return *P<s32>(addr::ai_move_list_e_sources); }
inline Ref<s32> ai_move_list_f_sources() { return *P<s32>(addr::ai_move_list_f_sources); }

// === Match Flags & Rules: move and position tables [0x801460D0 - 0x80146DC0] ===
//     seated and fixed spots, hold damage, roll chances, walk-in and run-in spots, tag rule spots, strike targets and outcome weights, moveset entry lists, dive zones
inline Ref<s32> seated_corner_spot_x() { return *P<s32>(addr::seated_corner_spot_x); }
inline Ref<s32> seated_corner_spot_y() { return *P<s32>(addr::seated_corner_spot_y); }
inline Ref<s32> seated_corner_spot_z() { return *P<s32>(addr::seated_corner_spot_z); }
inline Ref<s32> fixed_spot_x() { return *P<s32>(addr::fixed_spot_x); }
inline Ref<s32> fixed_spot_y() { return *P<s32>(addr::fixed_spot_y); }
inline Ref<s32> fixed_spot_z() { return *P<s32>(addr::fixed_spot_z); }
inline Ref<s32> fixed_spot_alt_x() { return *P<s32>(addr::fixed_spot_alt_x); }
inline Ref<s32> fixed_spot_alt_y() { return *P<s32>(addr::fixed_spot_alt_y); }
inline Ref<s32> fixed_spot_alt_z() { return *P<s32>(addr::fixed_spot_alt_z); }
inline Ref<f32> lift_side_spot_x() { return *P<f32>(addr::lift_side_spot_x); }
inline Ref<f32> lift_side_spot_z() { return *P<f32>(addr::lift_side_spot_z); }
inline Ref<s32> lift_side_spot_angle() { return *P<s32>(addr::lift_side_spot_angle); }
inline Ref<s32> hold_part_damage_by_class() { return *P<s32>(addr::hold_part_damage_by_class); }
inline Ref<s16> down_time_punishment_rows() { return *P<s16>(addr::down_time_punishment_rows); }
inline Ref<s16> down_time_punishment_rows_0_time() { return *P<s16>(addr::down_time_punishment_rows_0_time); }
inline Ref<s16> roll_chance_kind_0_rows() { return *P<s16>(addr::roll_chance_kind_0_rows); }
inline Ref<s16> roll_chance_kind_0_rows_0_chance() { return *P<s16>(addr::roll_chance_kind_0_rows_0_chance); }
inline Ref<s16> roll_chance_kind_1_rows() { return *P<s16>(addr::roll_chance_kind_1_rows); }
inline Ref<s16> roll_chance_kind_1_rows_0_chance() { return *P<s16>(addr::roll_chance_kind_1_rows_0_chance); }
inline Ref<s16> roll_chance_kind_2_rows() { return *P<s16>(addr::roll_chance_kind_2_rows); }
inline Ref<s16> roll_chance_kind_3_rows() { return *P<s16>(addr::roll_chance_kind_3_rows); }
inline Ref<s16> roll_chance_kind_3_rows_0_chance() { return *P<s16>(addr::roll_chance_kind_3_rows_0_chance); }
inline Ref<s16> roll_chance_kind_7_rows() { return *P<s16>(addr::roll_chance_kind_7_rows); }
inline Ref<f32> roll_chance_kind_7_rows_0_factor() { return *P<f32>(addr::roll_chance_kind_7_rows_0_factor); }
inline Ref<f32> roll_chance_kind_5_move_chances() { return *P<f32>(addr::roll_chance_kind_5_move_chances); }
inline Ref<s8> roll_chance_kind_6_bonuses() { return *P<s8>(addr::roll_chance_kind_6_bonuses); }
inline Ref<s16> roll_chance_weight_gap_rows() { return *P<s16>(addr::roll_chance_weight_gap_rows); }
inline Ref<s16> roll_chance_weight_gap_rows_0_chance() { return *P<s16>(addr::roll_chance_weight_gap_rows_0_chance); }
inline Ref<s16> roll_chance_kind_11_rows() { return *P<s16>(addr::roll_chance_kind_11_rows); }
inline Ref<s16> roll_chance_kind_11_rows_0_chance() { return *P<s16>(addr::roll_chance_kind_11_rows_0_chance); }
inline Ref<s16> roll_chance_kind_12_rows() { return *P<s16>(addr::roll_chance_kind_12_rows); }
inline Ref<s16> roll_chance_kind_12_rows_0_chance() { return *P<s16>(addr::roll_chance_kind_12_rows_0_chance); }
inline Ref<s8> roll_chance_ladder_rung_bonuses() { return *P<s8>(addr::roll_chance_ladder_rung_bonuses); }
inline Ref<f32> pin_cover_side_spot_x() { return *P<f32>(addr::pin_cover_side_spot_x); }
inline Ref<f32> pin_cover_side_spot_z() { return *P<f32>(addr::pin_cover_side_spot_z); }
inline Ref<s16> pin_count_calls() { return *P<s16>(addr::pin_count_calls); }
inline Ref<s16> walk_in_area_start_x() { return *P<s16>(addr::walk_in_area_start_x); }
inline Ref<s16> walk_in_area_start_z() { return *P<s16>(addr::walk_in_area_start_z); }
inline Ref<s16> walk_in_area_start_facing() { return *P<s16>(addr::walk_in_area_start_facing); }
inline Ref<s16> backstage_start_spot_x() { return *P<s16>(addr::backstage_start_spot_x); }
inline Ref<s16> backstage_start_spot_z() { return *P<s16>(addr::backstage_start_spot_z); }
inline Ref<s16> run_in_start_spot_x() { return *P<s16>(addr::run_in_start_spot_x); }
inline Ref<s16> run_in_start_spot_z() { return *P<s16>(addr::run_in_start_spot_z); }
inline Ref<s16> handicap_slot_2_start_x() { return *P<s16>(addr::handicap_slot_2_start_x); }
inline Ref<s16> handicap_slot_2_start_z() { return *P<s16>(addr::handicap_slot_2_start_z); }
inline Ref<s16> tag_start_spot_x() { return *P<s16>(addr::tag_start_spot_x); }
inline Ref<s16> tag_start_spot_z() { return *P<s16>(addr::tag_start_spot_z); }
inline Ref<s16> tag_rule_40_start_spot_x() { return *P<s16>(addr::tag_rule_40_start_spot_x); }
inline Ref<s16> tag_rule_40_start_spot_z() { return *P<s16>(addr::tag_rule_40_start_spot_z); }
inline Ref<s8> match_time_limit_minutes() { return *P<s8>(addr::match_time_limit_minutes); }
inline Ref<u16> held_walk_apron_masks_a() { return *P<u16>(addr::held_walk_apron_masks_a); }
inline Ref<u16> held_walk_apron_masks_b() { return *P<u16>(addr::held_walk_apron_masks_b); }
inline Ref<u16> rope_walk_directions_a() { return *P<u16>(addr::rope_walk_directions_a); }
inline Ref<u16> rope_walk_directions_b() { return *P<u16>(addr::rope_walk_directions_b); }
inline Ref<u16> stamina_out_lock_bits() { return *P<u16>(addr::stamina_out_lock_bits); }
inline Ref<s8> spirit_bonus_by_personality() { return *P<s8>(addr::spirit_bonus_by_personality); }
inline Ref<u16> run_in_side_bits() { return *P<u16>(addr::run_in_side_bits); }
inline Ref<s16> walk_in_ring_area_z() { return *P<s16>(addr::walk_in_ring_area_z); }
inline Ref<P<s32>> arena_floor_piece_lists() { return *P<P<s32>>(addr::arena_floor_piece_lists); }
inline Ref<f32> body_part_radius_scales() { return *P<f32>(addr::body_part_radius_scales); }
inline Ref<s32> strike_body_point_lists() { return *P<s32>(addr::strike_body_point_lists); }
inline Ref<s32> strike_outcome_weights_std_b0() { return *P<s32>(addr::strike_outcome_weights_std_b0); }
inline Ref<s8> strike_target_points() { return *P<s8>(addr::strike_target_points); }
inline Ref<s32> strike_outcome_stamina_limits() { return *P<s32>(addr::strike_outcome_stamina_limits); }
inline Ref<s32> strike_outcome_weights_std_b100202() { return *P<s32>(addr::strike_outcome_weights_std_b100202); }
inline Ref<s32> strike_outcome_weights_std_b2() { return *P<s32>(addr::strike_outcome_weights_std_b2); }
inline Ref<s32> strike_outcome_weights_std_plain() { return *P<s32>(addr::strike_outcome_weights_std_plain); }
inline Ref<s32> strike_outcome_weights_f80_b0() { return *P<s32>(addr::strike_outcome_weights_f80_b0); }
inline Ref<s32> strike_outcome_weights_f80_b100202() { return *P<s32>(addr::strike_outcome_weights_f80_b100202); }
inline Ref<s32> strike_outcome_weights_f80_b2() { return *P<s32>(addr::strike_outcome_weights_f80_b2); }
inline Ref<s32> strike_outcome_weights_f80_plain() { return *P<s32>(addr::strike_outcome_weights_f80_plain); }
inline Ref<s32> strike_outcome_weights_state_51_b0() { return *P<s32>(addr::strike_outcome_weights_state_51_b0); }
inline Ref<s32> strike_outcome_weights_state_51_b100202() { return *P<s32>(addr::strike_outcome_weights_state_51_b100202); }
inline Ref<s32> strike_outcome_weights_state_51_b2() { return *P<s32>(addr::strike_outcome_weights_state_51_b2); }
inline Ref<s32> strike_outcome_weights_state_51_plain() { return *P<s32>(addr::strike_outcome_weights_state_51_plain); }
inline Ref<s32> strike_outcome_weights_state_50_b0() { return *P<s32>(addr::strike_outcome_weights_state_50_b0); }
inline Ref<s32> strike_outcome_weights_state_50_b100202() { return *P<s32>(addr::strike_outcome_weights_state_50_b100202); }
inline Ref<s32> strike_outcome_weights_state_50_b2() { return *P<s32>(addr::strike_outcome_weights_state_50_b2); }
inline Ref<s32> strike_outcome_weights_state_50_plain() { return *P<s32>(addr::strike_outcome_weights_state_50_plain); }
inline Ref<s32> strike_outcome_weights_flag_40() { return *P<s32>(addr::strike_outcome_weights_flag_40); }
inline Ref<s16> spirit_chance_table() { return *P<s16>(addr::spirit_chance_table); }
inline Ref<s16> spirit_chance_table_0_chance() { return *P<s16>(addr::spirit_chance_table_0_chance); }
inline Ref<s32> lying_strike_moveset_entries() { return *P<s32>(addr::lying_strike_moveset_entries); }
inline Ref<s32> running_lying_strike_entries() { return *P<s32>(addr::running_lying_strike_entries); }
inline Ref<u16> grapple_rope_slide_masks_a() { return *P<u16>(addr::grapple_rope_slide_masks_a); }
inline Ref<u16> grapple_rope_slide_masks_b() { return *P<u16>(addr::grapple_rope_slide_masks_b); }
inline Ref<s32> front_grapple_moveset_entries() { return *P<s32>(addr::front_grapple_moveset_entries); }
inline Ref<s32> rear_grapple_moveset_entries() { return *P<s32>(addr::rear_grapple_moveset_entries); }
inline Ref<s32> corner_grapple_moveset_entries() { return *P<s32>(addr::corner_grapple_moveset_entries); }
inline Ref<s8> ladder_rung_offset_x() { return *P<s8>(addr::ladder_rung_offset_x); }
inline Ref<s8> ladder_rung_offset_y() { return *P<s8>(addr::ladder_rung_offset_y); }
inline Ref<s32> dive_zone_override_sides_a() { return *P<s32>(addr::dive_zone_override_sides_a); }
inline Ref<s32> dive_zone_override_sides_b() { return *P<s32>(addr::dive_zone_override_sides_b); }
inline Ref<s32> picture_cache_large_slots() { return *P<s32>(addr::picture_cache_large_slots); }

// === Front-End / Menus: editor and menu data [0x801470B0 - 0x8014CDA8] ===
//     GB import maps, part-edit lists, appearance colours, name entry, move pages, font layout, page cameras, match card, VS card, mode panels, frame panels, row styles, menu text
inline Ref<s32> editor_actor_load_finishing() { return *P<s32>(addr::editor_actor_load_finishing); }
inline Ref<s32> gb_import_skin_codes() { return *P<s32>(addr::gb_import_skin_codes); }
inline Ref<s32> gb_import_colour_codes() { return *P<s32>(addr::gb_import_colour_codes); }
inline Ref<u8> gb_import_skin_tones() { return *P<u8>(addr::gb_import_skin_tones); }
inline Ref<u8> gb_import_hair_colours() { return *P<u8>(addr::gb_import_hair_colours); }
inline Ref<u8> gb_looks_colour_map() { return *P<u8>(addr::gb_looks_colour_map); }
inline Ref<s8> editor_weapon_hold_kinds() { return *P<s8>(addr::editor_weapon_hold_kinds); }
inline Ref<u8> editor_started() { return *P<u8>(addr::editor_started); }
inline Ref<u8> editor_close_frames() { return *P<u8>(addr::editor_close_frames); }
inline Ref<s32> editor_heap_block() { return *P<s32>(addr::editor_heap_block); }
inline Ref<s32> editor_page_handlers() { return *P<s32>(addr::editor_page_handlers); }
inline Ref<s32> editor_page_handlers_leave() { return *P<s32>(addr::editor_page_handlers_leave); }
inline Ref<s32> editor_page_handlers_run() { return *P<s32>(addr::editor_page_handlers_run); }
inline Ref<s32> part_edit_upper_body_choice_lists() { return *P<s32>(addr::part_edit_upper_body_choice_lists); }
inline Ref<s32> part_edit_ring_attire_choice_lists() { return *P<s32>(addr::part_edit_ring_attire_choice_lists); }
inline Ref<s32> part_edit_entrance_attire_choice_lists() { return *P<s32>(addr::part_edit_entrance_attire_choice_lists); }
inline Ref<s32> part_4_colour_bar_colours() { return *P<s32>(addr::part_4_colour_bar_colours); }
inline Ref<s32> part_7_colour_bar_colours() { return *P<s32>(addr::part_7_colour_bar_colours); }
inline Ref<s32> appearance_costume_colours() { return *P<s32>(addr::appearance_costume_colours); }
inline Ref<u8> appearance_marker_stale() { return *P<u8>(addr::appearance_marker_stale); }
inline Ref<s32> part_edit_row_parts() { return *P<s32>(addr::part_edit_row_parts); }
inline Ref<s32> tag_apron_wall_zone_0() { return *P<s32>(addr::tag_apron_wall_zone_0); }
inline Ref<s32> appearance_row_next_screen_words() { return *P<s32>(addr::appearance_row_next_screen_words); }
inline Ref<s32> tag_apron_wall_zone_1() { return *P<s32>(addr::tag_apron_wall_zone_1); }
inline Ref<s32> tag_apron_wall_zone_2() { return *P<s32>(addr::tag_apron_wall_zone_2); }
inline Ref<s32> appearance_row_marker_bones() { return *P<s32>(addr::appearance_row_marker_bones); }
inline Ref<s32> appearance_row_marker_alternates() { return *P<s32>(addr::appearance_row_marker_alternates); }
inline Ref<s32> tag_apron_wall_zone_3() { return *P<s32>(addr::tag_apron_wall_zone_3); }
inline Ref<s32> part_edit_actor_place_x() { return *P<s32>(addr::part_edit_actor_place_x); }
inline Ref<s32> part_edit_actor_place_y() { return *P<s32>(addr::part_edit_actor_place_y); }
inline Ref<s32> part_edit_actor_place_z() { return *P<s32>(addr::part_edit_actor_place_z); }
inline Ref<s32> part_edit_actor_place_facing() { return *P<s32>(addr::part_edit_actor_place_facing); }
inline Ref<s32> appearance_marker_line_colours() { return *P<s32>(addr::appearance_marker_line_colours); }
inline Ref<s32> name_entry_next_page() { return *P<s32>(addr::name_entry_next_page); }
inline Ref<u8> music_previewing() { return *P<u8>(addr::music_previewing); }
inline Ref<s32> page_streak_next_vertical() { return *P<s32>(addr::page_streak_next_vertical); }
inline Ref<u8> editor_question_mode() { return *P<u8>(addr::editor_question_mode); }
inline Ref<s16> editor_preview_video_shown() { return *P<s16>(addr::editor_preview_video_shown); }
inline Ref<u8> select_ally_picked() { return *P<u8>(addr::select_ally_picked); }
inline Ref<s32> select_info_superstar() { return *P<s32>(addr::select_info_superstar); }
inline Ref<s32> select_info_costume() { return *P<s32>(addr::select_info_costume); }
inline Ref<s32> move_category_title_texts() { return *P<s32>(addr::move_category_title_texts); }
inline Ref<u16> preview_reaction_animations_base() { return *P<u16>(addr::preview_reaction_animations_base); }
inline Ref<u8> move_pages_went_back() { return *P<u8>(addr::move_pages_went_back); }
inline Ref<s32> move_slots_first_slot() { return *P<s32>(addr::move_slots_first_slot); }
inline Ref<s32> move_choice_last_cursor() { return *P<s32>(addr::move_choice_last_cursor); }
inline Ref<u8> mall_text_widget_half() { return *P<u8>(addr::mall_text_widget_half); }
inline Ref<s32> pak_box_blank_name_text() { return *P<s32>(addr::pak_box_blank_name_text); }
inline Ref<u8> gb_page_superstar_shown() { return *P<u8>(addr::gb_page_superstar_shown); }
inline Cell<u8, CellMode::Native> page_dialog_up() { return Cell<u8, CellMode::Native>(&state::tier1().wave5_ovl.page_dialog_up); }
inline Ref<s32> widget_pool_0_display_list_sizes() { return *P<s32>(addr::widget_pool_0_display_list_sizes); }
inline Ref<s32> widget_close_frames() { return *P<s32>(addr::widget_close_frames); }
inline Ref<s32> small_font_layout() { return *P<s32>(addr::small_font_layout); }
inline Ref<s32> big_font_layout() { return *P<s32>(addr::big_font_layout); }
inline Cell<u8, CellMode::Native> edit_camera_refill() { return Cell<u8, CellMode::Native>(&state::tier1().wave5_ovl.edit_camera_refill); }
inline Cell<u16, CellMode::Native> edit_pad_last() { return Cell<u16, CellMode::Native>(&state::tier1().wave5_ovl.edit_pad_last); }
inline Ref<u8> move_subcategories() { return *P<u8>(addr::move_subcategories); }
inline Ref<u8> move_subcategory_0_sub() { return *P<u8>(addr::move_subcategory_0_sub); }
inline Ref<s16> menu_page_change_camera_from() { return *P<s16>(addr::menu_page_change_camera_from); }
inline Ref<s16> menu_page_change_camera_to() { return *P<s16>(addr::menu_page_change_camera_to); }
inline Ref<s16> menu_pending_change_camera_from() { return *P<s16>(addr::menu_pending_change_camera_from); }
inline Ref<s16> menu_pending_change_camera_to() { return *P<s16>(addr::menu_pending_change_camera_to); }
inline Ref<s16> menu_page_colour_camera_from() { return *P<s16>(addr::menu_page_colour_camera_from); }
inline Ref<s16> menu_page_colour_camera_to() { return *P<s16>(addr::menu_page_colour_camera_to); }
inline Ref<s32> select_half_sliding() { return *P<s32>(addr::select_half_sliding); }
inline Ref<s32> menu_main_page_change_ready() { return *P<s32>(addr::menu_main_page_change_ready); }
inline Ref<s16> bracket_column_scroll_places() { return *P<s16>(addr::bracket_column_scroll_places); }
inline Ref<s32> menu_music_after_match_frames() { return *P<s32>(addr::menu_music_after_match_frames); }
inline Ref<u16> text_item_pictures() { return *P<u16>(addr::text_item_pictures); }
inline Ref<u16> player_number_pictures() { return *P<u16>(addr::player_number_pictures); }
inline Ref<u16> frame_picture() { return *P<u16>(addr::frame_picture); }
inline Ref<u16> player_setup_row_picture() { return *P<u16>(addr::player_setup_row_picture); }
inline Ref<u16> two_sides_picture() { return *P<u16>(addr::two_sides_picture); }
inline Ref<u16> menu_row_picture_alt_index() { return *P<u16>(addr::menu_row_picture_alt_index); }
inline Ref<u16> arena_row_pictures() { return *P<u16>(addr::arena_row_pictures); }
inline Ref<s32> arena_row_texts() { return *P<s32>(addr::arena_row_texts); }
inline Ref<u16> option_row_label_texts() { return *P<u16>(addr::option_row_label_texts); }
inline Ref<u16> card_match_entry_pictures() { return *P<u16>(addr::card_match_entry_pictures); }
inline Ref<u16> match_card_row_pictures() { return *P<u16>(addr::match_card_row_pictures); }
inline Ref<u8> card_match_kind_pictures() { return *P<u8>(addr::card_match_kind_pictures); }
inline Ref<u16> button_label_texts() { return *P<u16>(addr::button_label_texts); }
inline Ref<u16> button_label_row_text_indexes() { return *P<u16>(addr::button_label_row_text_indexes); }
inline Ref<u8> button_label_row_text_index_low() { return *P<u8>(addr::button_label_row_text_index_low); }
inline Ref<u8> move_slot_table() { return *P<u8>(addr::move_slot_table); }
inline Ref<u8> move_slot_table_sub() { return *P<u8>(addr::move_slot_table_sub); }
inline Ref<u8> move_slot_table_slot() { return *P<u8>(addr::move_slot_table_slot); }
inline Ref<u16> menu_row_text_label_ids() { return *P<u16>(addr::menu_row_text_label_ids); }
inline Ref<u16> menu_row_text_label_styles() { return *P<u16>(addr::menu_row_text_label_styles); }
inline Ref<s32> text_grid_line_lists() { return *P<s32>(addr::text_grid_line_lists); }
inline Ref<s32> menu_empty_text() { return *P<s32>(addr::menu_empty_text); }
inline Ref<s32> reign_number_dashes_text() { return *P<s32>(addr::reign_number_dashes_text); }
inline Ref<s32> ampersand_prefix_text() { return *P<s32>(addr::ampersand_prefix_text); }
inline Ref<s32> w_slash_prefix_text() { return *P<s32>(addr::w_slash_prefix_text); }
inline Ref<u16> match_title_label_texts() { return *P<u16>(addr::match_title_label_texts); }
inline Ref<u16> title_label_400_text_ids() { return *P<u16>(addr::title_label_400_text_ids); }
inline Ref<u16> title_label_200_text_ids() { return *P<u16>(addr::title_label_200_text_ids); }
inline Ref<s16> result_word_slot_x() { return *P<s16>(addr::result_word_slot_x); }
inline Ref<s16> result_word_slot_y() { return *P<s16>(addr::result_word_slot_y); }
inline Ref<s32> vs_card_name_places_bits_11() { return *P<s32>(addr::vs_card_name_places_bits_11); }
inline Ref<s32> vs_card_name_places_bit_4() { return *P<s32>(addr::vs_card_name_places_bit_4); }
inline Ref<s32> vs_card_name_places_bit_8() { return *P<s32>(addr::vs_card_name_places_bit_8); }
inline Ref<s32> vs_card_name_places_tag() { return *P<s32>(addr::vs_card_name_places_tag); }
inline Ref<s32> vs_card_name_places_other() { return *P<s32>(addr::vs_card_name_places_other); }
inline Ref<s8> vs_card_name_offsets() { return *P<s8>(addr::vs_card_name_offsets); }
inline Ref<s32> vs_card_name_places_referee_1() { return *P<s32>(addr::vs_card_name_places_referee_1); }
inline Ref<s32> vs_card_name_places_referee() { return *P<s32>(addr::vs_card_name_places_referee); }
inline Ref<s32> vs_card_name_places_referee_8() { return *P<s32>(addr::vs_card_name_places_referee_8); }
inline Ref<u16> time_limit_text_ids() { return *P<u16>(addr::time_limit_text_ids); }
inline Ref<s32> vs_backdrop_files() { return *P<s32>(addr::vs_backdrop_files); }
inline Ref<s32> page_frame_kind_records() { return *P<s32>(addr::page_frame_kind_records); }
inline Ref<s32> mode_panel_pair_frame_boxes() { return *P<s32>(addr::mode_panel_pair_frame_boxes); }
inline Ref<s32> mode_panel_pair_mark_boxes() { return *P<s32>(addr::mode_panel_pair_mark_boxes); }
inline Ref<s32> mode_panel_pair_idle_mark_boxes() { return *P<s32>(addr::mode_panel_pair_idle_mark_boxes); }
inline Ref<s32> mode_panel_four_frame_boxes() { return *P<s32>(addr::mode_panel_four_frame_boxes); }
inline Ref<s32> mode_panel_four_photo_boxes() { return *P<s32>(addr::mode_panel_four_photo_boxes); }
inline Ref<s32> mode_panel_four_mark_boxes() { return *P<s32>(addr::mode_panel_four_mark_boxes); }
inline Ref<s32> mode_panel_four_idle_mark_boxes() { return *P<s32>(addr::mode_panel_four_idle_mark_boxes); }
inline Ref<s32> mode_panel_type_4_frame_boxes() { return *P<s32>(addr::mode_panel_type_4_frame_boxes); }
inline Ref<s32> mode_panel_type_4_photo_boxes() { return *P<s32>(addr::mode_panel_type_4_photo_boxes); }
inline Ref<s32> mode_panel_type_4_mark_boxes() { return *P<s32>(addr::mode_panel_type_4_mark_boxes); }
inline Ref<s32> mode_panel_type_4_idle_mark_boxes() { return *P<s32>(addr::mode_panel_type_4_idle_mark_boxes); }
inline Ref<s32> mode_panel_type_8_frame_boxes() { return *P<s32>(addr::mode_panel_type_8_frame_boxes); }
inline Ref<s32> mode_panel_type_8_photo_boxes() { return *P<s32>(addr::mode_panel_type_8_photo_boxes); }
inline Ref<s32> mode_panel_type_8_mark_boxes() { return *P<s32>(addr::mode_panel_type_8_mark_boxes); }
inline Ref<s32> mode_panel_type_8_idle_mark_boxes() { return *P<s32>(addr::mode_panel_type_8_idle_mark_boxes); }
inline Ref<s32> mode_panel_referee_frame_boxes() { return *P<s32>(addr::mode_panel_referee_frame_boxes); }
inline Ref<s32> mode_panel_referee_photo_boxes() { return *P<s32>(addr::mode_panel_referee_photo_boxes); }
inline Ref<s32> mode_panel_referee_mark_boxes() { return *P<s32>(addr::mode_panel_referee_mark_boxes); }
inline Ref<s32> mode_panel_referee_idle_mark_boxes() { return *P<s32>(addr::mode_panel_referee_idle_mark_boxes); }
inline Ref<s32> mode_panel_referee_4_frame_boxes() { return *P<s32>(addr::mode_panel_referee_4_frame_boxes); }
inline Ref<s32> mode_panel_referee_4_photo_boxes() { return *P<s32>(addr::mode_panel_referee_4_photo_boxes); }
inline Ref<s32> mode_panel_referee_4_mark_boxes() { return *P<s32>(addr::mode_panel_referee_4_mark_boxes); }
inline Ref<s32> mode_panel_referee_4_idle_mark_boxes() { return *P<s32>(addr::mode_panel_referee_4_idle_mark_boxes); }
inline Ref<s32> mode_panel_referee_8_frame_boxes() { return *P<s32>(addr::mode_panel_referee_8_frame_boxes); }
inline Ref<s32> mode_panel_referee_8_photo_boxes() { return *P<s32>(addr::mode_panel_referee_8_photo_boxes); }
inline Ref<s32> mode_panel_referee_8_mark_boxes() { return *P<s32>(addr::mode_panel_referee_8_mark_boxes); }
inline Ref<s32> mode_panel_referee_8_idle_mark_boxes() { return *P<s32>(addr::mode_panel_referee_8_idle_mark_boxes); }
inline Ref<s32> mode_panel_single_frame_box() { return *P<s32>(addr::mode_panel_single_frame_box); }
inline Ref<s32> mode_panel_single_photo_box() { return *P<s32>(addr::mode_panel_single_photo_box); }
inline Ref<s32> mode_panel_single_mark_box() { return *P<s32>(addr::mode_panel_single_mark_box); }
inline Ref<s32> mode_panel_single_idle_mark_box() { return *P<s32>(addr::mode_panel_single_idle_mark_box); }
inline Ref<s32> front_end_skip_step_flag() { return *P<s32>(addr::front_end_skip_step_flag); }
inline Cell<s32, CellMode::Native> menu_vertex_buffer_flip() { return Cell<s32, CellMode::Native>(&state::tier1().wave5_ovl.menu_vertex_buffer_flip); }
inline Cell<s32, CellMode::Native> mode_header_pulse() { return Cell<s32, CellMode::Native>(&state::tier1().wave5_ovl.mode_header_pulse); }
inline Cell<s32, CellMode::Native> mode_header_pulse_rising() { return Cell<s32, CellMode::Native>(&state::tier1().wave5_ovl.mode_header_pulse_rising); }
inline Ref<s32> menu_frame_quad_vertices() { return *P<s32>(addr::menu_frame_quad_vertices); }
inline Ref<s32> number_text_zero_record() { return *P<s32>(addr::number_text_zero_record); }
inline Ref<s32> text_grid_built() { return *P<s32>(addr::text_grid_built); }
inline Cell<s32, CellMode::Native> select_name_panel_flash_timer() { return Cell<s32, CellMode::Native>(&state::tier1().wave5_ovl.select_name_panel_flash_timer); }
inline Cell<s32, CellMode::Native> blink_prompt_counter() { return Cell<s32, CellMode::Native>(&state::tier1().wave5_ovl.blink_prompt_counter); }
inline Cell<s32, CellMode::Native> blink_prompt_direction() { return Cell<s32, CellMode::Native>(&state::tier1().wave5_ovl.blink_prompt_direction); }
inline Ref<s32> mode_header_records() { return *P<s32>(addr::mode_header_records); }
inline Ref<s32> mode_header_record_context_12() { return *P<s32>(addr::mode_header_record_context_12); }
inline Ref<u16> frame_panel_picture_texts() { return *P<u16>(addr::frame_panel_picture_texts); }
inline Ref<s32> frame_panel_records() { return *P<s32>(addr::frame_panel_records); }
inline Ref<s32> frame_panel_wide_texcoord_a() { return *P<s32>(addr::frame_panel_wide_texcoord_a); }
inline Ref<s32> frame_panel_wide_texcoord_b() { return *P<s32>(addr::frame_panel_wide_texcoord_b); }
inline Ref<s32> frame_panel_small_texcoord_a() { return *P<s32>(addr::frame_panel_small_texcoord_a); }
inline Ref<s32> frame_panel_small_texcoord_b() { return *P<s32>(addr::frame_panel_small_texcoord_b); }
inline Ref<s32> tab_bar_picture_entries() { return *P<s32>(addr::tab_bar_picture_entries); }
inline Ref<u16> tab_bar_end_pictures() { return *P<u16>(addr::tab_bar_end_pictures); }
inline Ref<s32> picture_cache_small_files() { return *P<s32>(addr::picture_cache_small_files); }
inline Ref<s32> picture_cache_large_files() { return *P<s32>(addr::picture_cache_large_files); }
inline Ref<s32> name_ticker_text_buffer() { return *P<s32>(addr::name_ticker_text_buffer); }
inline Ref<s8> title_reveal_text() { return *P<s8>(addr::title_reveal_text); }
inline Ref<s8> title_reveal_text_style_letter() { return *P<s8>(addr::title_reveal_text_style_letter); }
inline Ref<s32> intro_entry_index() { return *P<s32>(addr::intro_entry_index); }
inline Ref<s32> intro_entry_started() { return *P<s32>(addr::intro_entry_started); }
inline Ref<s32> intro_next_entry() { return *P<s32>(addr::intro_next_entry); }
inline Ref<s32> intro_set_now() { return *P<s32>(addr::intro_set_now); }
inline Ref<s32> intro_set_stage() { return *P<s32>(addr::intro_set_stage); }
inline Ref<s32> intro_man_0_facing() { return *P<s32>(addr::intro_man_0_facing); }
inline Ref<s16> intro_song_choice() { return *P<s16>(addr::intro_song_choice); }
inline Ref<s16> intro_fade_step() { return *P<s16>(addr::intro_fade_step); }
inline Ref<s16> intro_logo_card_file() { return *P<s16>(addr::intro_logo_card_file); }
inline Ref<u16> intro_credits_level() { return *P<u16>(addr::intro_credits_level); }
inline Ref<s32> effect_particle_0_bone_hidden() { return *P<s32>(addr::effect_particle_0_bone_hidden); }
inline Ref<s32> menu_row_styles() { return *P<s32>(addr::menu_row_styles); }
inline Ref<u16> menu_row_style_0_layer() { return *P<u16>(addr::menu_row_style_0_layer); }
inline Ref<s32> menu_row_style_5() { return *P<s32>(addr::menu_row_style_5); }
inline Ref<s32> menu_row_style_33() { return *P<s32>(addr::menu_row_style_33); }
inline Ref<s32> page_streak_colours() { return *P<s32>(addr::page_streak_colours); }
inline Ref<s32> page_frame_box_colours() { return *P<s32>(addr::page_frame_box_colours); }
inline Ref<s32> text_yes() { return *P<s32>(addr::text_yes); }
inline Ref<s32> text_no() { return *P<s32>(addr::text_no); }
inline Ref<s32> editor_top_menu_pages() { return *P<s32>(addr::editor_top_menu_pages); }
inline Ref<s32> edit_kind_next_pages() { return *P<s32>(addr::edit_kind_next_pages); }
inline Ref<s32> menu_row_style_60() { return *P<s32>(addr::menu_row_style_60); }
inline Ref<s32> menu_row_style_61() { return *P<s32>(addr::menu_row_style_61); }
inline Ref<s32> menu_row_style_62() { return *P<s32>(addr::menu_row_style_62); }
inline Ref<s32> menu_row_style_70() { return *P<s32>(addr::menu_row_style_70); }
inline Ref<s32> menu_row_style_76() { return *P<s32>(addr::menu_row_style_76); }
inline Ref<s32> superstar_photo_row_frame_rect() { return *P<s32>(addr::superstar_photo_row_frame_rect); }
inline Ref<s32> card_number_row_frame_rect() { return *P<s32>(addr::card_number_row_frame_rect); }
inline Ref<s32> text_tattoo() { return *P<s32>(addr::text_tattoo); }
inline Ref<s32> player_setup_row_frame_rect() { return *P<s32>(addr::player_setup_row_frame_rect); }
inline Ref<s32> fighting_style_row_lines() { return *P<s32>(addr::fighting_style_row_lines); }
inline Ref<s32> fighting_style_row_choice_counts() { return *P<s32>(addr::fighting_style_row_choice_counts); }
inline Ref<s32> fighting_style_row_first_choice_widgets() { return *P<s32>(addr::fighting_style_row_first_choice_widgets); }
inline Ref<s32> fighting_style_first_choice_widget_12() { return *P<s32>(addr::fighting_style_first_choice_widget_12); }
inline Ref<s32> fighting_style_row_choice_widths() { return *P<s32>(addr::fighting_style_row_choice_widths); }
inline Ref<s32> fighting_style_row_choice_width_12() { return *P<s32>(addr::fighting_style_row_choice_width_12); }
inline Ref<s32> fighting_style_row_label_texts() { return *P<s32>(addr::fighting_style_row_label_texts); }
inline Ref<s32> fighting_style_row_label_text_12() { return *P<s32>(addr::fighting_style_row_label_text_12); }
inline Ref<s32> fighting_style_choice_texts() { return *P<s32>(addr::fighting_style_choice_texts); }
inline Ref<s32> fighting_style_choice_text_76() { return *P<s32>(addr::fighting_style_choice_text_76); }
inline Ref<s32> parameter_row_bones() { return *P<s32>(addr::parameter_row_bones); }
inline Ref<s32> parameter_row_bones_10() { return *P<s32>(addr::parameter_row_bones_10); }
inline Ref<s32> name_entry_grid_rows() { return *P<s32>(addr::name_entry_grid_rows); }
inline Ref<s32> name_entry_box_colours() { return *P<s32>(addr::name_entry_box_colours); }
inline Ref<s32> name_entry_placeholder_text() { return *P<s32>(addr::name_entry_placeholder_text); }
inline Ref<s32> name_entry_blank_text() { return *P<s32>(addr::name_entry_blank_text); }
inline Ref<s32> name_entry_space_text() { return *P<s32>(addr::name_entry_space_text); }
inline Ref<s32> weapon_page_counted_ids() { return *P<s32>(addr::weapon_page_counted_ids); }
inline Ref<s32> weapon_list_ids() { return *P<s32>(addr::weapon_list_ids); }
inline Ref<s32> weapon_name_pointers() { return *P<s32>(addr::weapon_name_pointers); }
inline Ref<s32> weapon_name_pointer_20() { return *P<s32>(addr::weapon_name_pointer_20); }
inline Ref<s32> part_edit_part_name_texts() { return *P<s32>(addr::part_edit_part_name_texts); }
inline Ref<s32> part_edit_part_name_text_20() { return *P<s32>(addr::part_edit_part_name_text_20); }
inline Ref<s32> part_edit_looks_slot_table() { return *P<s32>(addr::part_edit_looks_slot_table); }
inline Ref<s32> part_edit_looks_slot_table_tail() { return *P<s32>(addr::part_edit_looks_slot_table_tail); }
inline Ref<s32> part_edit_box_colours() { return *P<s32>(addr::part_edit_box_colours); }
inline Ref<s32> height_special_formats() { return *P<s32>(addr::height_special_formats); }
inline Ref<s32> text_height_dashes() { return *P<s32>(addr::text_height_dashes); }
inline Ref<s32> weight_special_formats() { return *P<s32>(addr::weight_special_formats); }
inline Ref<s32> text_weight_dashes() { return *P<s32>(addr::text_weight_dashes); }
inline Ref<s32> editor_question_mode_texts() { return *P<s32>(addr::editor_question_mode_texts); }
inline Ref<s32> editor_question_mode_text_12() { return *P<s32>(addr::editor_question_mode_text_12); }
inline Ref<s32> new_superstar_default_name() { return *P<s32>(addr::new_superstar_default_name); }
inline Ref<s32> new_superstar_default_nickname() { return *P<s32>(addr::new_superstar_default_nickname); }
inline Ref<s32> costume_copy_choice_texts() { return *P<s32>(addr::costume_copy_choice_texts); }
inline Ref<s32> move_mark_texts() { return *P<s32>(addr::move_mark_texts); }
inline Ref<s32> move_info_mark_text() { return *P<s32>(addr::move_info_mark_text); }

// === Arena & Models: collision and movement tables [0x8014D06C - 0x8014E0CC] ===
//     collision wall lists, corner points, stick-direction bits, wall push, getting-up files, walk steps, apron and tag zones, rope exits, backstage props, object landing data
inline Ref<s32> collision_wall_lists() { return *P<s32>(addr::collision_wall_lists); }
inline Ref<s32> wall_side_mask_axis() { return *P<s32>(addr::wall_side_mask_axis); }
inline Ref<f32> corner_points() { return *P<f32>(addr::corner_points); }
inline Ref<s32> corner_points_y() { return *P<s32>(addr::corner_points_y); }
inline Ref<s32> corner_points_z() { return *P<s32>(addr::corner_points_z); }
inline Ref<s32> side_angles() { return *P<s32>(addr::side_angles); }
inline Ref<s32> side_angles_2() { return *P<s32>(addr::side_angles_2); }
inline Ref<s32> corner_angles() { return *P<s32>(addr::corner_angles); }
inline Ref<s32> corner_angles_2() { return *P<s32>(addr::corner_angles_2); }
inline Ref<u16> side_stick_bits() { return *P<u16>(addr::side_stick_bits); }
inline Ref<u16> side_stick_bits_2() { return *P<u16>(addr::side_stick_bits_2); }
inline Ref<u16> corner_stick_bits() { return *P<u16>(addr::corner_stick_bits); }
inline Ref<u16> ai_quadrant_side_sticks() { return *P<u16>(addr::ai_quadrant_side_sticks); }
inline Ref<s32> stick_angles() { return *P<s32>(addr::stick_angles); }
inline Ref<s32> whip_side_angles() { return *P<s32>(addr::whip_side_angles); }
inline Ref<u16> direction_stick_bits() { return *P<u16>(addr::direction_stick_bits); }
inline Ref<s32> keep_apart_push_by_mode() { return *P<s32>(addr::keep_apart_push_by_mode); }
inline Ref<s32> standing_zone_nearest_walls() { return *P<s32>(addr::standing_zone_nearest_walls); }
inline Ref<s32> keep_apart_state_words() { return *P<s32>(addr::keep_apart_state_words); }
inline Ref<s32> preview_stand_files() { return *P<s32>(addr::preview_stand_files); }
inline Ref<s32> preview_movement_files() { return *P<s32>(addr::preview_movement_files); }
inline Ref<s32> mall_box_shades() { return *P<s32>(addr::mall_box_shades); }
inline Ref<s32> mall_bar_offsets() { return *P<s32>(addr::mall_bar_offsets); }
inline Ref<s32> pak_menu_box_shades() { return *P<s32>(addr::pak_menu_box_shades); }
inline Ref<s32> copy_all_costumes_flags() { return *P<s32>(addr::copy_all_costumes_flags); }
inline Ref<s16> wall_push_partner_states() { return *P<s16>(addr::wall_push_partner_states); }
inline Ref<s16> wall_push_partner_states_0_other() { return *P<s16>(addr::wall_push_partner_states_0_other); }
inline Ref<s16> wall_push_partner_states_0_third() { return *P<s16>(addr::wall_push_partner_states_0_third); }
inline Ref<s32> wall_push_partner_states_0_mode() { return *P<s32>(addr::wall_push_partner_states_0_mode); }
inline Ref<s32> wall_push_partner_states_0_soft() { return *P<s32>(addr::wall_push_partner_states_0_soft); }
inline Ref<s16> getting_up_files() { return *P<s16>(addr::getting_up_files); }
inline Ref<s8> body_extent_point_indexes() { return *P<s8>(addr::body_extent_point_indexes); }
inline Ref<s32> turning_animation_files() { return *P<s32>(addr::turning_animation_files); }
inline Ref<u8> animation_end_reaction_moves() { return *P<u8>(addr::animation_end_reaction_moves); }
inline Ref<s16> movement_kind_3_style_files() { return *P<s16>(addr::movement_kind_3_style_files); }
inline Ref<s32> walk_step_thresholds_1() { return *P<s32>(addr::walk_step_thresholds_1); }
inline Ref<s32> walk_step_thresholds_2() { return *P<s32>(addr::walk_step_thresholds_2); }
inline Ref<s32> dialog_gbc_plugged_first_line() { return *P<s32>(addr::dialog_gbc_plugged_first_line); }
inline Ref<f32> walk_step_length_pairs() { return *P<f32>(addr::walk_step_length_pairs); }
inline Ref<f32> walk_step_length_pairs_0_second() { return *P<f32>(addr::walk_step_length_pairs_0_second); }
inline Ref<u16> apron_stick_first_masks() { return *P<u16>(addr::apron_stick_first_masks); }
inline Ref<u16> apron_stick_second_masks() { return *P<u16>(addr::apron_stick_second_masks); }
inline Ref<s32> text_ok() { return *P<s32>(addr::text_ok); }
inline Ref<s32> text_yes_2() { return *P<s32>(addr::text_yes_2); }
inline Ref<s32> page_dialog_message_jump_table() { return *P<s32>(addr::page_dialog_message_jump_table); }
inline Ref<s32> button_layout_game_buttons() { return *P<s32>(addr::button_layout_game_buttons); }
inline Ref<u16> button_layout_other_button() { return *P<u16>(addr::button_layout_other_button); }
inline Ref<s32> pull_up_step_rows() { return *P<s32>(addr::pull_up_step_rows); }
inline Ref<s32> pull_up_step_rows_flag_10() { return *P<s32>(addr::pull_up_step_rows_flag_10); }
inline Ref<s16> ground_grapple_moves() { return *P<s16>(addr::ground_grapple_moves); }
inline Ref<s8> tag_apron_zones() { return *P<s8>(addr::tag_apron_zones); }
inline Ref<s8> tag_apron_zones_second() { return *P<s8>(addr::tag_apron_zones_second); }
inline Ref<s16> tag_out_of_place_limits() { return *P<s16>(addr::tag_out_of_place_limits); }
inline Ref<s8> dive_reach_weight_factors() { return *P<s8>(addr::dive_reach_weight_factors); }
inline Ref<s32> page_dialog_message_jump_table_2() { return *P<s32>(addr::page_dialog_message_jump_table_2); }
inline Ref<s32> page_dialog_transfer_pak_jump_table() { return *P<s32>(addr::page_dialog_transfer_pak_jump_table); }
inline Ref<s32> quad_row_texture_corners() { return *P<s32>(addr::quad_row_texture_corners); }
inline Ref<s32> widget_default_colours() { return *P<s32>(addr::widget_default_colours); }
inline Ref<s32> symbol_quad_tex_coords() { return *P<s32>(addr::symbol_quad_tex_coords); }
inline Ref<s32> rope_exit_steps_sticks_zone_0() { return *P<s32>(addr::rope_exit_steps_sticks_zone_0); }
inline Ref<u16> apron_turnbuckle_climb_masks() { return *P<u16>(addr::apron_turnbuckle_climb_masks); }
inline Ref<s32> menu_screen_row_definitions() { return *P<s32>(addr::menu_screen_row_definitions); }
inline Ref<s32> menu_screen_row_def_counts() { return *P<s32>(addr::menu_screen_row_def_counts); }
inline Ref<P<void>> backstage_prop_kind_lists() { return *P<P<void>>(addr::backstage_prop_kind_lists); }
inline Ref<u8> backstage_prop_count() { return *P<u8>(addr::backstage_prop_count); }
inline Ref<s8> backstage_prop_choice_counts() { return *P<s8>(addr::backstage_prop_choice_counts); }
inline Ref<s32> backstage_prop_spot_lists() { return *P<s32>(addr::backstage_prop_spot_lists); }
inline Ref<s32> weapon_pull_face_points_a() { return *P<s32>(addr::weapon_pull_face_points_a); }
inline Ref<s32> weapon_pull_face_points_b() { return *P<s32>(addr::weapon_pull_face_points_b); }
inline Ref<s32> glyph_unit_square() { return *P<s32>(addr::glyph_unit_square); }
inline Ref<s32> font_outline_palette() { return *P<s32>(addr::font_outline_palette); }
inline Ref<s8> object_bump_body_points() { return *P<s8>(addr::object_bump_body_points); }
inline Ref<u8> match_object_landing_weights() { return *P<u8>(addr::match_object_landing_weights); }
inline Ref<s8> object_landing_body_point_pairs() { return *P<s8>(addr::object_landing_body_point_pairs); }

// === Front-End / Menus: editor, select and shop state [0x8014E0D8 - 0x80150A88] ===
//     previews, editor pages and state, card layouts, player setup and options, exhibition rows, part palettes, name entry, gallery, superstar select, move preview, mall, pak dialogs
inline Ref<s32> match_object_sound_rows() { return *P<s32>(addr::match_object_sound_rows); }
inline Ref<s32> preview_shown_superstar() { return *P<s32>(addr::preview_shown_superstar); }
inline Ref<s32> preview_shown_costume() { return *P<s32>(addr::preview_shown_costume); }
inline Ref<s32> preview_wait_frames() { return *P<s32>(addr::preview_wait_frames); }
inline Ref<s32> editor_input_pad() { return *P<s32>(addr::editor_input_pad); }
inline HybridNativeCell<s32> editor_page() { auto* e = state::editor_state_ptr(); return { e ? &e->page : nullptr, addr::editor_page }; }
inline HybridNativeCell<s32> editor_page_number() { auto* e = state::editor_state_ptr(); return { e ? &e->page_number : nullptr, addr::editor_page_number }; }
inline HybridNativeCell<s32> editor_state_pages() { auto* e = state::editor_state_ptr(); return { e ? &e->pages[0].cursor : nullptr, addr::editor_state_pages }; }
inline Ref<s32> parameter_group_entries() { return *P<s32>(addr::parameter_group_entries); }
inline Ref<s32> parameter_group_2_entry() { return *P<s32>(addr::parameter_group_2_entry); }
inline Ref<u16> moves_page_heading_text_ids() { return *P<u16>(addr::moves_page_heading_text_ids); }
inline Ref<s32> move_slot_pow_text() { return *P<s32>(addr::move_slot_pow_text); }
inline Ref<f64> hud_panels_f64_1_over_60() { return *P<f64>(addr::hud_panels_f64_1_over_60); }
inline Ref<s32> move_choice_flag_mark_text() { return *P<s32>(addr::move_choice_flag_mark_text); }
inline Ref<f64> hud_panels_f64_1_over_60_2() { return *P<f64>(addr::hud_panels_f64_1_over_60_2); }
inline Ref<s32> move_icon_text_bg() { return *P<s32>(addr::move_icon_text_bg); }
inline Ref<s32> move_icon_text_gh() { return *P<s32>(addr::move_icon_text_gh); }
inline Ref<s32> move_icon_text_blank() { return *P<s32>(addr::move_icon_text_blank); }
inline Ref<s32> move_damage_grade_strings() { return *P<s32>(addr::move_damage_grade_strings); }
inline Ref<s32> menu_box_rects() { return *P<s32>(addr::menu_box_rects); }
inline HybridNativeCell<s16> editor_state_music() { auto* e = state::editor_state_ptr(); return { e ? &e->music : nullptr, addr::editor_state_music }; }
inline Ref<u8> colour_table() { return *P<u8>(addr::colour_table); }
inline Ref<s32> button_layout_text_ids() { return *P<s32>(addr::button_layout_text_ids); }
inline Ref<s32> card_names_layout_two() { return *P<s32>(addr::card_names_layout_two); }
inline Ref<s32> card_names_layout_kind_2() { return *P<s32>(addr::card_names_layout_kind_2); }
inline Ref<s32> card_names_layout_three() { return *P<s32>(addr::card_names_layout_three); }
inline Ref<s32> card_names_layout_kind_10() { return *P<s32>(addr::card_names_layout_kind_10); }
inline Ref<s32> card_names_layout_kind_11() { return *P<s32>(addr::card_names_layout_kind_11); }
inline Ref<s32> card_names_layout_kind_12() { return *P<s32>(addr::card_names_layout_kind_12); }
inline Ref<s32> card_names_layout_four() { return *P<s32>(addr::card_names_layout_four); }
inline Ref<f64> special_shot_f64_pi_over_180() { return *P<f64>(addr::special_shot_f64_pi_over_180); }
inline Ref<f64> special_shot_f64_pi_over_180_2() { return *P<f64>(addr::special_shot_f64_pi_over_180_2); }
inline Ref<f64> special_shot_f64_pi() { return *P<f64>(addr::special_shot_f64_pi); }
inline Ref<f64> special_shot_f64_minus_pi() { return *P<f64>(addr::special_shot_f64_minus_pi); }
inline Ref<s32> profile_number_field_limits() { return *P<s32>(addr::profile_number_field_limits); }
inline HybridNativeBitCastCell<s32, u32> editor_actors() { auto* e = state::editor_state_ptr(); return { e ? &e->actors : nullptr, addr::editor_actors }; }
inline HybridNativeBitCastCell<s32, u32> editor_next_screen_words() { auto* e = state::editor_state_ptr(); return { e ? &e->next_screen_words : nullptr, addr::editor_next_screen_words }; }
inline HybridNativeCell<s32> editor_actor_draw_flags() { auto* e = state::editor_state_ptr(); return { e ? &e->actor_draw_flags_arr[0] : nullptr, addr::editor_actor_draw_flags }; }
inline HybridNativeCell<s32> editor_state_money() { auto* e = state::editor_state_ptr(); return { e ? &e->money : nullptr, addr::editor_state_money }; }
inline HybridNativeBitCastCell<u8, s8> editor_state_mall_discount() { auto* e = state::editor_state_ptr(); return { e ? &e->mall_discount : nullptr, addr::editor_state_mall_discount }; }
inline Ref<s32> effect_particle_emitter() { return *P<s32>(addr::effect_particle_emitter); }
inline Ref<s32> scene_effects_state() { return *P<s32>(addr::scene_effects_state); }
inline Ref<P<void>> scene_effects_list_cursor() { return *P<P<void>>(addr::scene_effects_list_cursor); }
inline Ref<s32> scene_effects_list_banks() { return *P<s32>(addr::scene_effects_list_banks); }
inline Ref<s16> page_text_file() { return *P<s16>(addr::page_text_file); }
inline Ref<s32> page_text_file_size() { return *P<s32>(addr::page_text_file_size); }
inline Ref<s32> parts_page_text_list_entries() { return *P<s32>(addr::parts_page_text_list_entries); }
inline Ref<s32> parts_page_part_table() { return *P<s32>(addr::parts_page_part_table); }
inline Ref<s8> parts_page_part_colour_index() { return *P<s8>(addr::parts_page_part_colour_index); }
inline Ref<s8> parts_page_part_colour_count() { return *P<s8>(addr::parts_page_part_colour_count); }
inline Ref<u8> parts_page_part_looks_slot() { return *P<u8>(addr::parts_page_part_looks_slot); }
inline Ref<u8> parts_page_part_kind() { return *P<u8>(addr::parts_page_part_kind); }
inline Ref<s32> player_setup_box_places_3() { return *P<s32>(addr::player_setup_box_places_3); }
inline Ref<s32> player_setup_box_places_7() { return *P<s32>(addr::player_setup_box_places_7); }
inline Ref<s32> player_setup_row_layouts() { return *P<s32>(addr::player_setup_row_layouts); }
inline Ref<u8> player_option_controllers_needed() { return *P<u8>(addr::player_option_controllers_needed); }
inline Ref<u8> player_option_row_layout() { return *P<u8>(addr::player_option_row_layout); }
inline Ref<u8> player_option_pick_controllers() { return *P<u8>(addr::player_option_pick_controllers); }
inline Ref<u8> player_option_pick_1_controller() { return *P<u8>(addr::player_option_pick_1_controller); }
inline Ref<u8> player_option_pick_2_controller() { return *P<u8>(addr::player_option_pick_2_controller); }
inline Ref<u8> player_option_pick_3_controller() { return *P<u8>(addr::player_option_pick_3_controller); }
inline Ref<s32> option_row_table() { return *P<s32>(addr::option_row_table); }
inline Ref<u16> option_row_table_choices() { return *P<u16>(addr::option_row_table_choices); }
inline Ref<u16> option_row_rule_index() { return *P<u16>(addr::option_row_rule_index); }
inline Ref<u16> option_row_overlay_label() { return *P<u16>(addr::option_row_overlay_label); }
inline Ref<u8> menu_frame_tex_coords() { return *P<u8>(addr::menu_frame_tex_coords); }
inline Ref<s32> keyboard_keys_frame_counter() { return *P<s32>(addr::keyboard_keys_frame_counter); }
inline Ref<s32> row_frame_pulse() { return *P<s32>(addr::row_frame_pulse); }
inline Ref<s32> row_frame_pulse_rising() { return *P<s32>(addr::row_frame_pulse_rising); }
inline Ref<s32> title_belt_row_labels() { return *P<s32>(addr::title_belt_row_labels); }
inline Ref<s32> two_digit_number_strings() { return *P<s32>(addr::two_digit_number_strings); }
inline Ref<P<void>> tournament_place_table_base() { return *P<P<void>>(addr::tournament_place_table_base); }
inline Ref<s32> seeding_value_range_min() { return *P<s32>(addr::seeding_value_range_min); }
inline Ref<s32> exhibition_match_type_labels() { return *P<s32>(addr::exhibition_match_type_labels); }
inline Ref<s32> exhibition_rows_context_0() { return *P<s32>(addr::exhibition_rows_context_0); }
inline Ref<s32> exhibition_rows_context_4() { return *P<s32>(addr::exhibition_rows_context_4); }
inline Ref<s32> exhibition_rows_context_5_6() { return *P<s32>(addr::exhibition_rows_context_5_6); }
inline Ref<s32> exhibition_rows_context_3() { return *P<s32>(addr::exhibition_rows_context_3); }
inline Ref<s32> exhibition_rows_context_1() { return *P<s32>(addr::exhibition_rows_context_1); }
inline Ref<s32> exhibition_rows_context_15() { return *P<s32>(addr::exhibition_rows_context_15); }
inline Ref<s32> exhibition_rows_context_2() { return *P<s32>(addr::exhibition_rows_context_2); }
inline Ref<s32> exhibition_rows_default() { return *P<s32>(addr::exhibition_rows_default); }
inline Ref<s32> button_layout_button_masks() { return *P<s32>(addr::button_layout_button_masks); }
inline Ref<s32> button_row_label_sets() { return *P<s32>(addr::button_row_label_sets); }
inline Ref<s32> button_row_label_sets_high() { return *P<s32>(addr::button_row_label_sets_high); }
inline Ref<s32> ai_plan_32_jump_table() { return *P<s32>(addr::ai_plan_32_jump_table); }
inline Ref<s32> title_page_button_sets() { return *P<s32>(addr::title_page_button_sets); }
inline Ref<s32> data_page_tab_row_labels() { return *P<s32>(addr::data_page_tab_row_labels); }
inline Ref<s32> seeding_page_label_sets() { return *P<s32>(addr::seeding_page_label_sets); }
inline Ref<s32> screen_17_row_7_label_sets() { return *P<s32>(addr::screen_17_row_7_label_sets); }
inline Ref<u8> card_match_kind_types() { return *P<u8>(addr::card_match_kind_types); }
inline Ref<s32> ai_plan_33_34_jump_table() { return *P<s32>(addr::ai_plan_33_34_jump_table); }
inline Ref<s32> player_options_list_default() { return *P<s32>(addr::player_options_list_default); }
inline Ref<s32> player_options_list_type_4() { return *P<s32>(addr::player_options_list_type_4); }
inline Ref<s32> player_options_list_ctx4_type_1() { return *P<s32>(addr::player_options_list_ctx4_type_1); }
inline Ref<s32> player_options_list_ctx4_type_4() { return *P<s32>(addr::player_options_list_ctx4_type_4); }
inline Ref<s32> player_options_list_ctx4_default() { return *P<s32>(addr::player_options_list_ctx4_default); }
inline Ref<s32> player_options_list_type_2() { return *P<s32>(addr::player_options_list_type_2); }
inline Ref<s32> player_options_list_rumble() { return *P<s32>(addr::player_options_list_rumble); }
inline Ref<s32> vs_card_options_default() { return *P<s32>(addr::vs_card_options_default); }
inline Ref<s32> vs_card_options_tag() { return *P<s32>(addr::vs_card_options_tag); }
inline Ref<s32> vs_card_options_two_entrants() { return *P<s32>(addr::vs_card_options_two_entrants); }
inline Ref<s32> vs_card_options_two_entrants_tag() { return *P<s32>(addr::vs_card_options_two_entrants_tag); }
inline Ref<u8> difficulty_option_entrant_levels() { return *P<u8>(addr::difficulty_option_entrant_levels); }
inline Ref<u8> time_limit_by_rule_choice() { return *P<u8>(addr::time_limit_by_rule_choice); }
inline Ref<u8> tag_out_of_place_by_rule_choice() { return *P<u8>(addr::tag_out_of_place_by_rule_choice); }
inline Ref<s32> bracket_match_slot_table() { return *P<s32>(addr::bracket_match_slot_table); }
inline Cell<u8, CellMode::Native> edit_main_video_preview_on() { return Cell<u8, CellMode::Native>(&state::tier1().wave5_ovl.edit_main_video_preview_on); }
inline Ref<f32> appearance_marker_screen_x() { return *P<f32>(addr::appearance_marker_screen_x); }
inline Ref<f32> appearance_marker_screen_y() { return *P<f32>(addr::appearance_marker_screen_y); }
inline Ref<u8> edit_field_max_lengths() { return *P<u8>(addr::edit_field_max_lengths); }
inline Ref<u8> edit_field_extras() { return *P<u8>(addr::edit_field_extras); }
inline Ref<f32> parameter_marker_screen_x() { return *P<f32>(addr::parameter_marker_screen_x); }
inline Ref<f32> parameter_marker_screen_y() { return *P<f32>(addr::parameter_marker_screen_y); }
inline Ref<f64> ai_plan_65_66_f64_50() { return *P<f64>(addr::ai_plan_65_66_f64_50); }
inline Ref<f64> ai_plan_65_66_f64_130() { return *P<f64>(addr::ai_plan_65_66_f64_130); }
inline Ref<u8> editor_question_choice() { return *P<u8>(addr::editor_question_choice); }
inline Ref<s16> video_preview_frame_entry() { return *P<s16>(addr::video_preview_frame_entry); }
inline Ref<s16> menu_video_next_frame() { return *P<s16>(addr::menu_video_next_frame); }
inline Ref<s16> menu_video_frame_timer() { return *P<s16>(addr::menu_video_frame_timer); }
inline Ref<u8> video_preview_frame_widget() { return *P<u8>(addr::video_preview_frame_widget); }
inline Ref<s32> video_preview_depth() { return *P<s32>(addr::video_preview_depth); }
inline Ref<s32> page_list_widget() { return *P<s32>(addr::page_list_widget); }
inline Ref<s32> page_list_last_widget() { return *P<s32>(addr::page_list_last_widget); }
inline Ref<s32> parameter_points_left() { return *P<s32>(addr::parameter_points_left); }
inline Ref<s32> page_kind() { return *P<s32>(addr::page_kind); }
inline Ref<s32> name_entry_page_text() { return *P<s32>(addr::name_entry_page_text); }
inline Ref<s32> name_entry_field() { return *P<s32>(addr::name_entry_field); }
inline Ref<s32> name_entry_count() { return *P<s32>(addr::name_entry_count); }
inline Ref<s32> name_entry_max_length() { return *P<s32>(addr::name_entry_max_length); }
inline Ref<u8> editor_roster_superstar() { return *P<u8>(addr::editor_roster_superstar); }
inline Ref<u16> part_palette_a() { return *P<u16>(addr::part_palette_a); }
inline Ref<u16> part_palette_a_1() { return *P<u16>(addr::part_palette_a_1); }
inline Ref<u8> days_in_month_table() { return *P<u8>(addr::days_in_month_table); }
inline Ref<u16> part_palette_a_31() { return *P<u16>(addr::part_palette_a_31); }
inline Ref<u16> part_palette_b() { return *P<u16>(addr::part_palette_b); }
inline Ref<s32> card_row_places_x() { return *P<s32>(addr::card_row_places_x); }
inline Ref<u16> card_venue_classes() { return *P<u16>(addr::card_venue_classes); }
inline Ref<u8> card_venue_class_capacity() { return *P<u8>(addr::card_venue_class_capacity); }
inline Ref<u16> part_palette_b_31() { return *P<u16>(addr::part_palette_b_31); }
inline Ref<u8> reset_choice() { return *P<u8>(addr::reset_choice); }
inline Ref<s32> appearance_line_ease_frames() { return *P<s32>(addr::appearance_line_ease_frames); }
inline Ref<s32> appearance_body_option_kind() { return *P<s32>(addr::appearance_body_option_kind); }
inline Ref<u8> name_entry_letters_shift_base() { return *P<u8>(addr::name_entry_letters_shift_base); }
inline Ref<u8> name_entry_letters_base() { return *P<u8>(addr::name_entry_letters_base); }
inline Ref<u8> style_row_cursor() { return *P<u8>(addr::style_row_cursor); }
inline Ref<s32> line_ease_frames() { return *P<s32>(addr::line_ease_frames); }
inline Ref<u8> parameters_points_overspent() { return *P<u8>(addr::parameters_points_overspent); }
inline Ref<s8> name_entry_text_buffer() { return *P<s8>(addr::name_entry_text_buffer); }
inline Ref<s32> name_entry_text_cursor() { return *P<s32>(addr::name_entry_text_cursor); }
inline Ref<u8> name_entry_button_pressed() { return *P<u8>(addr::name_entry_button_pressed); }
inline Ref<s32> height_weight_value() { return *P<s32>(addr::height_weight_value); }
inline Ref<s32> weapon_page_start_weapon() { return *P<s32>(addr::weapon_page_start_weapon); }
inline Ref<s8> weapon_page_saved_weapon() { return *P<s8>(addr::weapon_page_saved_weapon); }
inline Ref<s32> weapon_preview_delay() { return *P<s32>(addr::weapon_preview_delay); }
inline Ref<f64> ai_plan_72_x_f64_330() { return *P<f64>(addr::ai_plan_72_x_f64_330); }
inline Ref<s32> part_option_rows_part() { return *P<s32>(addr::part_option_rows_part); }
inline Ref<s32> part_option_rows_group() { return *P<s32>(addr::part_option_rows_group); }
inline Ref<s32> part_edit_body_option_kind() { return *P<s32>(addr::part_edit_body_option_kind); }
inline Ref<u8> part_edit_body_option_kind_low() { return *P<u8>(addr::part_edit_body_option_kind_low); }
inline Ref<s32> part_edit_part() { return *P<s32>(addr::part_edit_part); }
inline Ref<s32> part_edit_looks_value() { return *P<s32>(addr::part_edit_looks_value); }
inline Ref<s32> part_edit_second_colour() { return *P<s32>(addr::part_edit_second_colour); }
inline Ref<s32> part_edit_option_first() { return *P<s32>(addr::part_edit_option_first); }
inline Ref<s32> part_edit_option_second() { return *P<s32>(addr::part_edit_option_second); }
inline Ref<s8> part_edit_colour_bars_shown() { return *P<s8>(addr::part_edit_colour_bars_shown); }
inline Ref<s32> part_edit_marker_row_widget() { return *P<s32>(addr::part_edit_marker_row_widget); }
inline Ref<s32> part_edit_second_marker_row_widget() { return *P<s32>(addr::part_edit_second_marker_row_widget); }
inline Ref<s8> part_edit_recheck_flag() { return *P<s8>(addr::part_edit_recheck_flag); }
inline Ref<P<u8>> part_edit_upper_body_choice_list() { return *P<P<u8>>(addr::part_edit_upper_body_choice_list); }
inline Ref<P<u8>> part_edit_ring_attire_choice_list() { return *P<P<u8>>(addr::part_edit_ring_attire_choice_list); }
inline Ref<P<u8>> part_edit_entrance_attire_choice_list() { return *P<P<u8>>(addr::part_edit_entrance_attire_choice_list); }
inline Ref<s16> profile_field_value_min() { return *P<s16>(addr::profile_field_value_min); }
inline Ref<s16> profile_field_value_end() { return *P<s16>(addr::profile_field_value_end); }
inline Ref<s8> gallery_page() { return *P<s8>(addr::gallery_page); }
inline Ref<s32> gallery_cursor_item() { return *P<s32>(addr::gallery_cursor_item); }
inline Ref<s8> gallery_turn_delay() { return *P<s8>(addr::gallery_turn_delay); }
inline Ref<u8> gallery_page_count() { return *P<u8>(addr::gallery_page_count); }
inline Ref<s8> gallery_item_slots() { return *P<s8>(addr::gallery_item_slots); }
inline Ref<s32> vs_card_slot_layouts() { return *P<s32>(addr::vs_card_slot_layouts); }
inline Ref<s8> keyboard_key_chars() { return *P<s8>(addr::keyboard_key_chars); }
inline Ref<s8> gallery_item_slots_end() { return *P<s8>(addr::gallery_item_slots_end); }
inline Ref<s32> gallery_page_step() { return *P<s32>(addr::gallery_page_step); }
inline Ref<s32> select_info_refresh_step() { return *P<s32>(addr::select_info_refresh_step); }
inline Ref<s32> editor_cursor_limit() { return *P<s32>(addr::editor_cursor_limit); }
inline Ref<s32> select_box() { return *P<s32>(addr::select_box); }
inline Ref<s32> select_box_count() { return *P<s32>(addr::select_box_count); }
inline Ref<s8> select_boxes() { return *P<s8>(addr::select_boxes); }
inline Ref<s16> select_box_entry_count() { return *P<s16>(addr::select_box_entry_count); }
inline Ref<s16> select_box_ids() { return *P<s16>(addr::select_box_ids); }
inline Ref<s32> special_match_table() { return *P<s32>(addr::special_match_table); }
inline Ref<u8> special_match_table_ordinal() { return *P<u8>(addr::special_match_table_ordinal); }
inline Ref<f64> ai_plan_103_f64_230() { return *P<f64>(addr::ai_plan_103_f64_230); }
inline Ref<s32> ai_plan_105_109_jump_table() { return *P<s32>(addr::ai_plan_105_109_jump_table); }
inline Ref<u8> select_box_half() { return *P<u8>(addr::select_box_half); }
inline Cell<s8, CellMode::Native> superstar_select_info_flag() { return Cell<s8, CellMode::Native>(&state::tier1().wave5_ovl.superstar_select_info_flag); }
inline Cell<s32, CellMode::Native> select_held_box_entry() { return Cell<s32, CellMode::Native>(&state::tier1().wave5_ovl.select_held_box_entry); }
inline Ref<s32> select_held_id() { return *P<s32>(addr::select_held_id); }
inline Cell<s32, CellMode::Native> select_held_costume() { return Cell<s32, CellMode::Native>(&state::tier1().wave5_ovl.select_held_costume); }
inline Ref<s32> select_confirmed() { return *P<s32>(addr::select_confirmed); }
inline Ref<u8> select_confirmed_low_byte() { return *P<u8>(addr::select_confirmed_low_byte); }
inline Cell<s8, CellMode::Native> select_pick_made() { return Cell<s8, CellMode::Native>(&state::tier1().wave5_ovl.select_pick_made); }
inline Cell<s16, CellMode::Native> select_ally_saved_superstar() { return Cell<s16, CellMode::Native>(&state::tier1().wave5_ovl.select_ally_saved_superstar); }
inline Cell<s16, CellMode::Native> select_ally_saved_costume() { return Cell<s16, CellMode::Native>(&state::tier1().wave5_ovl.select_ally_saved_costume); }
inline Cell<u16, CellMode::Native> select_ally_saved_size() { return Cell<u16, CellMode::Native>(&state::tier1().wave5_ovl.select_ally_saved_size); }
inline Cell<s8, CellMode::Native> remembered_superstar_set() { return Cell<s8, CellMode::Native>(&state::tier1().wave5_ovl.remembered_superstar_set); }
inline Cell<s32, CellMode::Native> remembered_superstar() { return Cell<s32, CellMode::Native>(&state::tier1().wave5_ovl.remembered_superstar); }
inline Cell<s32, CellMode::Native> remembered_costume() { return Cell<s32, CellMode::Native>(&state::tier1().wave5_ovl.remembered_costume); }
inline Cell<s32, CellMode::Native> select_held_box() { return Cell<s32, CellMode::Native>(&state::tier1().wave5_ovl.select_held_box); }
inline Cell<s32, CellMode::Native> select_held_row() { return Cell<s32, CellMode::Native>(&state::tier1().wave5_ovl.select_held_row); }
inline Ref<s32> superstar_select_step() { return *P<s32>(addr::superstar_select_step); }
inline Ref<s32> superstar_select_next_page() { return *P<s32>(addr::superstar_select_next_page); }
inline Ref<s32> superstar_select_back_page() { return *P<s32>(addr::superstar_select_back_page); }
inline Ref<s8> costume_copy_rows() { return *P<s8>(addr::costume_copy_rows); }
inline Ref<u8> costume_copy_no_choice() { return *P<u8>(addr::costume_copy_no_choice); }
inline Ref<s32> move_choice_settle() { return *P<s32>(addr::move_choice_settle); }
inline Ref<s32> move_subcategory() { return *P<s32>(addr::move_subcategory); }
inline Ref<s32> move_slots_chosen_slot() { return *P<s32>(addr::move_slots_chosen_slot); }
inline Ref<f64> ai_plan_123_f64_180_2() { return *P<f64>(addr::ai_plan_123_f64_180_2); }
inline Ref<s32> move_subcategory_count() { return *P<s32>(addr::move_subcategory_count); }
inline Ref<f64> ai_plan_127_129_f64_180() { return *P<f64>(addr::ai_plan_127_129_f64_180); }
inline Ref<s16> move_slot_file_ids() { return *P<s16>(addr::move_slot_file_ids); }
inline Ref<s32> move_slots_list_cursor() { return *P<s32>(addr::move_slots_list_cursor); }
inline Ref<s32> move_choice_entries() { return *P<s32>(addr::move_choice_entries); }
inline Ref<s32> preview_actor_count() { return *P<s32>(addr::preview_actor_count); }
inline Ref<s32> move_preview_slot() { return *P<s32>(addr::move_preview_slot); }
inline Ref<u8> move_preview_entry() { return *P<u8>(addr::move_preview_entry); }
inline Ref<u16> preview_anim_flags() { return *P<u16>(addr::preview_anim_flags); }
inline Ref<s16> move_preview_move_id() { return *P<s16>(addr::move_preview_move_id); }
inline Ref<u16> preview_anim_base() { return *P<u16>(addr::preview_anim_base); }
inline Ref<s32> preview_move_entry() { return *P<s32>(addr::preview_move_entry); }
inline Ref<u16> preview_move_entry_kind() { return *P<u16>(addr::preview_move_entry_kind); }
inline Ref<u16> preview_idle_base() { return *P<u16>(addr::preview_idle_base); }
inline Ref<s16> preview_move_second_anim_base() { return *P<s16>(addr::preview_move_second_anim_base); }
inline Ref<s16> preview_anim_states() { return *P<s16>(addr::preview_anim_states); }
inline Ref<s16> preview_anim_state_1() { return *P<s16>(addr::preview_anim_state_1); }
inline Ref<s16> preview_animation_kinds() { return *P<s16>(addr::preview_animation_kinds); }
inline Ref<s8> preview_anim_one_short() { return *P<s8>(addr::preview_anim_one_short); }
inline Ref<s32> preview_actor_kept_place_x() { return *P<s32>(addr::preview_actor_kept_place_x); }
inline Ref<s32> preview_actor_kept_place_y() { return *P<s32>(addr::preview_actor_kept_place_y); }
inline Ref<s32> match_unlock_records() { return *P<s32>(addr::match_unlock_records); }
inline Ref<s16> preview_actor_reaction_states() { return *P<s16>(addr::preview_actor_reaction_states); }
inline Ref<s32> preview_actor_reaction_state_2() { return *P<s32>(addr::preview_actor_reaction_state_2); }
inline Ref<s16> move_preview_restage_timer() { return *P<s16>(addr::move_preview_restage_timer); }
inline Ref<s8> move_preview_fixed_staging() { return *P<s8>(addr::move_preview_fixed_staging); }
inline Ref<s16> mall_category() { return *P<s16>(addr::mall_category); }
inline Ref<u8> mall_discount_percent() { return *P<u8>(addr::mall_discount_percent); }
inline Ref<u8> mall_question() { return *P<u8>(addr::mall_question); }
inline Ref<s32> mall_shown_money() { return *P<s32>(addr::mall_shown_money); }
inline Ref<u8> mall_coin_still() { return *P<u8>(addr::mall_coin_still); }
inline Ref<s8> mall_preview_delay() { return *P<s8>(addr::mall_preview_delay); }
inline Ref<s32> mall_page_step() { return *P<s32>(addr::mall_page_step); }
inline Ref<s16> mall_previewed_item() { return *P<s16>(addr::mall_previewed_item); }
inline Ref<s16> mall_preview_animation() { return *P<s16>(addr::mall_preview_animation); }
inline Ref<s8> mall_preview_anim_step() { return *P<s8>(addr::mall_preview_anim_step); }
inline Ref<u8> mall_tab_cursor() { return *P<u8>(addr::mall_tab_cursor); }
inline Ref<u8> mall_coin_frame() { return *P<u8>(addr::mall_coin_frame); }
inline Ref<s32> parts_page_preview_delay() { return *P<s32>(addr::parts_page_preview_delay); }
inline Ref<s32> parts_page_last_choice_key() { return *P<s32>(addr::parts_page_last_choice_key); }
inline Ref<u8> row_slide_table() { return *P<u8>(addr::row_slide_table); }
inline Ref<u8> pak_menu_has_choice() { return *P<u8>(addr::pak_menu_has_choice); }
inline Ref<u8> pak_menu_story_group_count() { return *P<u8>(addr::pak_menu_story_group_count); }
inline Ref<s8> pak_menu_focus_row() { return *P<s8>(addr::pak_menu_focus_row); }
inline Ref<s32> pak_menu_chosen_id() { return *P<s32>(addr::pak_menu_chosen_id); }
inline Ref<s32> pak_menu_target_id() { return *P<s32>(addr::pak_menu_target_id); }
inline Ref<u8> pak_menu_superstar_loaded() { return *P<u8>(addr::pak_menu_superstar_loaded); }
inline Ref<s32> pak_page_step() { return *P<s32>(addr::pak_page_step); }
inline Ref<s32> gb_page_save_pointer() { return *P<s32>(addr::gb_page_save_pointer); }
inline Ref<s32> gb_amount_target() { return *P<s32>(addr::gb_amount_target); }
inline Ref<s32> gb_shown_amount() { return *P<s32>(addr::gb_shown_amount); }
inline Ref<s8> gb_transfer_count() { return *P<s8>(addr::gb_transfer_count); }
inline Ref<u8> gb_superstar_index() { return *P<u8>(addr::gb_superstar_index); }
inline Ref<s8> gb_transfer_count_step() { return *P<s8>(addr::gb_transfer_count_step); }
inline Ref<s32> gb_shown_money() { return *P<s32>(addr::gb_shown_money); }
inline Ref<s8> gb_shown_count() { return *P<s8>(addr::gb_shown_count); }
inline Ref<s8> gb_shown_medals() { return *P<s8>(addr::gb_shown_medals); }
inline Ref<s32> page_dialog_message() { return *P<s32>(addr::page_dialog_message); }
inline Ref<u8> dialog_kind() { return *P<u8>(addr::dialog_kind); }
inline Ref<u8> page_dialog_choice() { return *P<u8>(addr::page_dialog_choice); }
inline Ref<s8> page_dialog_pak_fix_question() { return *P<s8>(addr::page_dialog_pak_fix_question); }
inline Ref<u8> keyboard_blank_char() { return *P<u8>(addr::keyboard_blank_char); }
inline Ref<s32> menu_backdrop_mesh_ids() { return *P<s32>(addr::menu_backdrop_mesh_ids); }
inline Ref<s32> menu_backdrop_picture_ids() { return *P<s32>(addr::menu_backdrop_picture_ids); }
inline Ref<s32> menu_backdrop_part_mesh_list() { return *P<s32>(addr::menu_backdrop_part_mesh_list); }
inline Ref<s32> menu_backdrop_part_picture_lists() { return *P<s32>(addr::menu_backdrop_part_picture_lists); }
inline Ref<u8> menu_backdrop_frame_sequence() { return *P<u8>(addr::menu_backdrop_frame_sequence); }
inline Ref<s32> collision_record_count() { return *P<s32>(addr::collision_record_count); }
inline constexpr f64 match_end_margin_f64_100_over_255() noexcept { return 100.0 / 255.0; }

// === Front-End / Menus: option rows, effects, bracket layout [0x80150AA0 - 0x80151CD4] ===
//     option row texts, rule labels, row effects, effect segments, bracket split and layout tables
inline Ref<s32> option_row_choice_texts() { return *P<s32>(addr::option_row_choice_texts); }
inline Ref<s16> options_choice_count() { return *P<s16>(addr::options_choice_count); }
inline Ref<u8> options_choice_count_byte() { return *P<u8>(addr::options_choice_count_byte); }
inline Ref<s32> strike_target_kind_jump_table() { return *P<s32>(addr::strike_target_kind_jump_table); }
inline Ref<s32> match_picture_table() { return *P<s32>(addr::match_picture_table); }
inline Ref<s8> rule_index_by_label() { return *P<s8>(addr::rule_index_by_label); }
inline Ref<s8> rule_index_by_label_8() { return *P<s8>(addr::rule_index_by_label_8); }
inline Ref<P<u16>> rules_page_kind_label_lists() { return *P<P<u16>>(addr::rules_page_kind_label_lists); }
inline Ref<f32> menu_row_page_offset_x() { return *P<f32>(addr::menu_row_page_offset_x); }
inline Ref<f32> menu_row_page_offset_y() { return *P<f32>(addr::menu_row_page_offset_y); }
inline Ref<f32> menu_row_page_offset_z() { return *P<f32>(addr::menu_row_page_offset_z); }
inline Ref<s32> row_effect_colours_kind_0_1() { return *P<s32>(addr::row_effect_colours_kind_0_1); }
inline Ref<s32> row_effect_colours_kind_2_3() { return *P<s32>(addr::row_effect_colours_kind_2_3); }
inline Ref<s32> state_80_grapple_phase_jump_table() { return *P<s32>(addr::state_80_grapple_phase_jump_table); }
inline Ref<s32> row_effect_alt_colours_kind_4_up() { return *P<s32>(addr::row_effect_alt_colours_kind_4_up); }
inline Ref<s32> row_effect_alt_colours_kind_0_3() { return *P<s32>(addr::row_effect_alt_colours_kind_0_3); }
inline Ref<P<s32>> row_effect_piece_kind_tables() { return *P<P<s32>>(addr::row_effect_piece_kind_tables); }
inline constexpr f64 body_points_f64_0p5() noexcept { return 0.5; }
inline Ref<s32> effect_segment_records() { return *P<s32>(addr::effect_segment_records); }
inline Ref<s32> effect_segment_shift_sources() { return *P<s32>(addr::effect_segment_shift_sources); }
inline Ref<s32> effect_segment_lists() { return *P<s32>(addr::effect_segment_lists); }
inline Ref<s32> bracket_effect_offsets_b_01() { return *P<s32>(addr::bracket_effect_offsets_b_01); }
inline Ref<s32> bracket_effect_offsets_a_23() { return *P<s32>(addr::bracket_effect_offsets_a_23); }
inline Ref<s32> bracket_effect_offsets_b_23() { return *P<s32>(addr::bracket_effect_offsets_b_23); }
inline Ref<s32> effect_segments_a() { return *P<s32>(addr::effect_segments_a); }
inline Ref<s32> effect_segments_b() { return *P<s32>(addr::effect_segments_b); }
inline Ref<s32> bracket_effect_toggle() { return *P<s32>(addr::bracket_effect_toggle); }
inline Ref<s32> effect_segment_total() { return *P<s32>(addr::effect_segment_total); }
inline Ref<s32> effect_segment_count_a() { return *P<s32>(addr::effect_segment_count_a); }
inline Ref<s32> effect_segment_count_b() { return *P<s32>(addr::effect_segment_count_b); }
inline Ref<s32> effect_segment_stage() { return *P<s32>(addr::effect_segment_stage); }
inline Ref<s32> effect_segment_stage_frame() { return *P<s32>(addr::effect_segment_stage_frame); }
inline Ref<s32> effect_segment_shift_mode() { return *P<s32>(addr::effect_segment_shift_mode); }
inline Ref<s8> bracket_split_9_side() { return *P<s8>(addr::bracket_split_9_side); }
inline Ref<u8> bracket_split_9_row() { return *P<u8>(addr::bracket_split_9_row); }
inline Ref<s8> bracket_split_10_side() { return *P<s8>(addr::bracket_split_10_side); }
inline Ref<u8> bracket_split_10_row() { return *P<u8>(addr::bracket_split_10_row); }
inline Ref<s8> bracket_split_11_side() { return *P<s8>(addr::bracket_split_11_side); }
inline Ref<u8> bracket_split_11_row() { return *P<u8>(addr::bracket_split_11_row); }
inline Ref<s8> bracket_split_12_side() { return *P<s8>(addr::bracket_split_12_side); }
inline Ref<u8> bracket_split_12_row() { return *P<u8>(addr::bracket_split_12_row); }
inline Ref<s8> bracket_split_13_side() { return *P<s8>(addr::bracket_split_13_side); }
inline Ref<u8> bracket_split_13_row() { return *P<u8>(addr::bracket_split_13_row); }
inline Ref<s8> bracket_split_14_side() { return *P<s8>(addr::bracket_split_14_side); }
inline Ref<u8> bracket_split_14_row() { return *P<u8>(addr::bracket_split_14_row); }
inline Ref<s8> bracket_split_15_side() { return *P<s8>(addr::bracket_split_15_side); }
inline Ref<u8> bracket_split_15_row() { return *P<u8>(addr::bracket_split_15_row); }
inline Ref<s8> bracket_split_16_side() { return *P<s8>(addr::bracket_split_16_side); }
inline Ref<u8> bracket_split_16_row() { return *P<u8>(addr::bracket_split_16_row); }
inline Ref<s32> bracket_layout_3_entrants() { return *P<s32>(addr::bracket_layout_3_entrants); }
inline Ref<s32> bracket_layout_4_entrants() { return *P<s32>(addr::bracket_layout_4_entrants); }
inline Ref<s32> bracket_layout_5_entrants() { return *P<s32>(addr::bracket_layout_5_entrants); }
inline Ref<s32> bracket_layout_6_entrants() { return *P<s32>(addr::bracket_layout_6_entrants); }
inline Ref<s32> bracket_layout_7_entrants() { return *P<s32>(addr::bracket_layout_7_entrants); }
inline Ref<s32> bracket_layout_8_entrants() { return *P<s32>(addr::bracket_layout_8_entrants); }

// === Match Flags & Rules: run state and pause [0x80151ED0 - 0x80152750] ===
//     fade-in, quit, paused, kept song, area change, pause menu, bracket side layouts, name box bones, effect colour mode and texture cache
inline Cell<s8, CellMode::Native> match_fading_in() { return Cell<s8, CellMode::Native>(&state::tier1().match_lifecycle.match_fading_in); }
inline Cell<s8, CellMode::Native> match_fade_in_delay() { return Cell<s8, CellMode::Native>(&state::tier1().match_lifecycle.match_fade_in_delay); }
inline Cell<s8, CellMode::Native> match_music_started() { return Cell<s8, CellMode::Native>(&state::tier1().match_lifecycle.match_music_started); }
inline Cell<s8, CellMode::Native> match_song_fade_frames() { return Cell<s8, CellMode::Native>(&state::tier1().match_lifecycle.match_song_fade_frames); }
inline Cell<s8, CellMode::Native> match_winner_song_delay() { return Cell<s8, CellMode::Native>(&state::tier1().match_lifecycle.match_winner_song_delay); }
inline Cell<s8, CellMode::Native> match_quit() { return Cell<s8, CellMode::Native>(&state::tier1().match_lifecycle.match_quit); }
inline Cell<s8, CellMode::Native> match_done() { return Cell<s8, CellMode::Native>(&state::tier1().match_lifecycle.match_done); }
inline Ref<u8> hud_player_count() { return *P<u8>(addr::hud_player_count); }
inline Cell<u16, CellMode::Native> match_base_song() { return Cell<u16, CellMode::Native>(&state::tier1().match_lifecycle.match_base_song); }
inline Ref<u16> match_music_song() { return *P<u16>(addr::match_music_song); }
inline Cell<s16, CellMode::Native> match_paused() { return Cell<s16, CellMode::Native>(&state::tier1().match_lifecycle.match_paused); }
inline Cell<s16, CellMode::Native> match_pause_requester() { return Cell<s16, CellMode::Native>(&state::tier1().match_lifecycle.match_pause_requester); }
inline Ref<u16> hud_player_pads() { return *P<u16>(addr::hud_player_pads); }
inline Cell<s16, CellMode::Native> match_leave_frames() { return Cell<s16, CellMode::Native>(&state::tier1().match_lifecycle.match_leave_frames); }
inline Cell<s16, CellMode::Native> area_change_fading() { return Cell<s16, CellMode::Native>(&state::tier1().match_lifecycle.area_change_fading); }
inline Cell<u16, CellMode::Native> match_kept_entrant_song() { return Cell<u16, CellMode::Native>(&state::tier1().match_lifecycle.match_kept_entrant_song); }
inline Cell<s16, CellMode::Native> rumble_entrant_song_frames() { return Cell<s16, CellMode::Native>(&state::tier1().match_lifecycle.rumble_entrant_song_frames); }
inline Cell<u16, CellMode::Native> door_shove_fade_delay() { return Cell<u16, CellMode::Native>(&state::tier1().match_lifecycle.door_shove_fade_delay); }
inline Ref<s32> match_restart() { return *P<s32>(addr::match_restart); }
inline Ref<s32> area_change_target() { return *P<s32>(addr::area_change_target); }
inline Cell<s16, CellMode::Native> area_change_pending() { return Cell<s16, CellMode::Native>(&state::tier1().match_lifecycle.area_change_pending); }
inline Ref<s32> pause_menu_screen_bone() { return *P<s32>(addr::pause_menu_screen_bone); }
inline Ref<s32> pause_menu_display_list() { return *P<s32>(addr::pause_menu_display_list); }
inline Ref<P<s32>> pause_flags() { return *P<P<s32>>(addr::pause_flags); }
inline Ref<s32> bracket_side2_layout_4() { return *P<s32>(addr::bracket_side2_layout_4); }
inline Ref<s8> pause_bone_own_display_list() { return *P<s8>(addr::pause_bone_own_display_list); }
inline Ref<s32> pause_menu_screen_matrix() { return *P<s32>(addr::pause_menu_screen_matrix); }
inline Ref<P<s32>> pause_display_lists() { return *P<P<s32>>(addr::pause_display_lists); }
inline Ref<s16> pause_question() { return *P<s16>(addr::pause_question); }
inline Ref<u16> pause_menu_cursor() { return *P<u16>(addr::pause_menu_cursor); }
inline Ref<s8> pause_row_unavailable() { return *P<s8>(addr::pause_row_unavailable); }
inline Ref<s8> pause_row_1_unavailable() { return *P<s8>(addr::pause_row_1_unavailable); }
inline Ref<s8> pause_row_2_unavailable() { return *P<s8>(addr::pause_row_2_unavailable); }
inline Ref<s8> pause_row_4_unavailable() { return *P<s8>(addr::pause_row_4_unavailable); }
inline Ref<s8> pause_row_5_unavailable() { return *P<s8>(addr::pause_row_5_unavailable); }
inline Ref<u16> pause_player_count_2() { return *P<u16>(addr::pause_player_count_2); }
inline Ref<u16> pause_player_count() { return *P<u16>(addr::pause_player_count); }
inline Ref<u16> pause_player() { return *P<u16>(addr::pause_player); }
inline Cell<s16, CellMode::Native> pause_camera_mode() { return native_cell(&state::tier1().camera_mode.pause_camera_mode); }
inline Ref<s32> pause_menu_pictures() { return *P<s32>(addr::pause_menu_pictures); }
inline Ref<s32> bracket_side2_layout_5() { return *P<s32>(addr::bracket_side2_layout_5); }
inline Ref<s32> pause_cursor_picture() { return *P<s32>(addr::pause_cursor_picture); }
inline Ref<s32> name_box_bone() { return *P<s32>(addr::name_box_bone); }
inline Ref<s32> name_box_display_list() { return *P<s32>(addr::name_box_display_list); }
inline Ref<P<s32>> name_box_screen_bone() { return *P<P<s32>>(addr::name_box_screen_bone); }
inline Ref<s8> name_box_bone_own_display_list() { return *P<s8>(addr::name_box_bone_own_display_list); }
inline Ref<s32> name_box_screen_matrix() { return *P<s32>(addr::name_box_screen_matrix); }
inline Ref<s32> bracket_side2_layout_6() { return *P<s32>(addr::bracket_side2_layout_6); }
inline Ref<s32> name_box_list_buffers() { return *P<s32>(addr::name_box_list_buffers); }
inline Ref<s32> bracket_side2_layout_7() { return *P<s32>(addr::bracket_side2_layout_7); }
inline Ref<s32> bracket_side2_layout_8() { return *P<s32>(addr::bracket_side2_layout_8); }
inline Ref<s16> effect_record_count() { return *P<s16>(addr::effect_record_count); }
inline Cell<s16, CellMode::Native> effect_sound() { return Cell<s16, CellMode::Native>(&state::tier1().match_runtime.effect_sound); }
inline Ref<s16> effect_group_set() { return *P<s16>(addr::effect_group_set); }
inline Cell<s16, CellMode::Native> effect_highest_flag7_group() { return Cell<s16, CellMode::Native>(&state::tier1().match_runtime.effect_highest_flag7_group); }
inline Ref<s16> effect_colour_mode() { return *P<s16>(addr::effect_colour_mode); }
inline Ref<s32> effect_particle_spin_matrices() { return *P<s32>(addr::effect_particle_spin_matrices); }
inline Ref<s32> effect_particle_spin_matrix_1() { return *P<s32>(addr::effect_particle_spin_matrix_1); }
inline Ref<s32> effect_particle_spin_matrix_2() { return *P<s32>(addr::effect_particle_spin_matrix_2); }
inline Ref<s32> effect_texture_cache_blocks() { return *P<s32>(addr::effect_texture_cache_blocks); }
inline Ref<s32> effect_resident_texture_ptr() { return *P<s32>(addr::effect_resident_texture_ptr); }
inline Ref<s16> effect_texture_files() { return *P<s16>(addr::effect_texture_files); }
inline Ref<s32> effect_texture_use_order() { return *P<s32>(addr::effect_texture_use_order); }
inline Ref<s16> effect_texture_lru_slot() { return *P<s16>(addr::effect_texture_lru_slot); }
inline Ref<s32> effect_texture_cache_slots() { return *P<s32>(addr::effect_texture_cache_slots); }

// === HUD: name boxes, clock, counts, popups [0x80153194 - 0x801555EC] ===
//     lower / upper name boxes, match clock glyphs, pin count, popups, count-out digits, HUD layout palettes, player HUD pictures
inline Ref<s16> lower_name_box_state() { return *P<s16>(addr::lower_name_box_state); }
inline Ref<s16> lower_name_box_shown() { return *P<s16>(addr::lower_name_box_shown); }
inline Ref<s16> lower_name_box_x() { return *P<s16>(addr::lower_name_box_x); }
inline Ref<s16> lower_name_box_y() { return *P<s16>(addr::lower_name_box_y); }
inline Ref<s32> lower_name_box_text() { return *P<s32>(addr::lower_name_box_text); }
inline Ref<s16> name_box_pending() { return *P<s16>(addr::name_box_pending); }
inline Ref<s16> name_box_ready() { return *P<s16>(addr::name_box_ready); }
inline Ref<s16> upper_name_box_record() { return *P<s16>(addr::upper_name_box_record); }
inline Ref<s16> upper_name_box_shown() { return *P<s16>(addr::upper_name_box_shown); }
inline Ref<s16> upper_name_box_x() { return *P<s16>(addr::upper_name_box_x); }
inline Ref<s16> upper_name_box_y() { return *P<s16>(addr::upper_name_box_y); }
inline Ref<s32> upper_name_box_text() { return *P<s32>(addr::upper_name_box_text); }
inline Ref<s16> upper_name_box_drawn() { return *P<s16>(addr::upper_name_box_drawn); }
inline Ref<s16> upper_name_box_state() { return *P<s16>(addr::upper_name_box_state); }
inline Cell<u16, CellMode::Native> match_frames() { return native_cell(&state::tier1().match_progress.match_frames); }
inline Cell<u32, CellMode::Native> hud_panel_frame_counter() { return Cell<u32, CellMode::Native>(&state::tier1().match_runtime.hud_panel_frame_counter); }
inline Cell<u8, CellMode::Native> rw_clock_shown_minute_tens() { return Cell<u8, CellMode::Native>(&state::tier1().match_runtime.rw_clock_shown_minute_tens); }
inline Cell<u8, CellMode::Native> rw_clock_shown_minute_units() { return Cell<u8, CellMode::Native>(&state::tier1().match_runtime.rw_clock_shown_minute_units); }
inline Cell<u8, CellMode::Native> rw_clock_shown_colon() { return Cell<u8, CellMode::Native>(&state::tier1().match_runtime.rw_clock_shown_colon); }
inline Cell<u8, CellMode::Native> rw_clock_shown_second_tens() { return Cell<u8, CellMode::Native>(&state::tier1().match_runtime.rw_clock_shown_second_tens); }
inline Cell<u8, CellMode::Native> rw_clock_shown_second_units() { return Cell<u8, CellMode::Native>(&state::tier1().match_runtime.rw_clock_shown_second_units); }
inline Ref<u8> plate_name_text() { return *P<u8>(addr::plate_name_text); }
inline Ref<s32> hud_extra_bones() { return *P<s32>(addr::hud_extra_bones); }
inline Ref<P<s32>> hud_extra_bone_draw_object() { return *P<P<s32>>(addr::hud_extra_bone_draw_object); }
inline Ref<s32> match_clock_glyph_1() { return *P<s32>(addr::match_clock_glyph_1); }
inline Ref<P<s32>> match_clock_glyph_1_draw_object() { return *P<P<s32>>(addr::match_clock_glyph_1_draw_object); }
inline Ref<s32> match_clock_glyph_2() { return *P<s32>(addr::match_clock_glyph_2); }
inline Ref<P<s32>> match_clock_glyph_2_draw_object() { return *P<P<s32>>(addr::match_clock_glyph_2_draw_object); }
inline Ref<s32> match_clock_glyph_3() { return *P<s32>(addr::match_clock_glyph_3); }
inline Ref<P<s32>> match_clock_glyph_3_draw_object() { return *P<P<s32>>(addr::match_clock_glyph_3_draw_object); }
inline Ref<s32> match_clock_glyph_4() { return *P<s32>(addr::match_clock_glyph_4); }
inline Ref<P<s32>> match_clock_glyph_4_draw_object() { return *P<P<s32>>(addr::match_clock_glyph_4_draw_object); }
inline Ref<s32> hud_digit_pictures() { return *P<s32>(addr::hud_digit_pictures); }
inline Ref<s32> hud_digit_colon_picture() { return *P<s32>(addr::hud_digit_colon_picture); }
inline Ref<s32> hud_popup_1_bone() { return *P<s32>(addr::hud_popup_1_bone); }
inline Ref<P<s32>> hud_pin_count_object() { return *P<P<s32>>(addr::hud_pin_count_object); }
inline Ref<s32> hud_popup_2_bone() { return *P<s32>(addr::hud_popup_2_bone); }
inline Ref<P<s32>> hud_popup_2() { return *P<P<s32>>(addr::hud_popup_2); }
inline Ref<s32> pin_count_sprites() { return *P<s32>(addr::pin_count_sprites); }
inline Ref<s32> pin_count_sprite_1() { return *P<s32>(addr::pin_count_sprite_1); }
inline Ref<s32> pin_count_sprites_b() { return *P<s32>(addr::pin_count_sprites_b); }
inline Ref<s32> pin_count_sprite_b_1() { return *P<s32>(addr::pin_count_sprite_b_1); }
inline Cell<s16, CellMode::Native> referee_count() { return Cell<s16, CellMode::Native>(&state::tier1().match_runtime.referee_count); }
inline Ref<s16> referee_count_frames() { return *P<s16>(addr::referee_count_frames); }
inline Ref<s32> hud_popup_3_bone() { return *P<s32>(addr::hud_popup_3_bone); }
inline Ref<P<s32>> hud_popup_3() { return *P<P<s32>>(addr::hud_popup_3); }
inline Ref<s32> count_out_ones_bone() { return *P<s32>(addr::count_out_ones_bone); }
inline Ref<P<s32>> count_out_ones_object() { return *P<P<s32>>(addr::count_out_ones_object); }
inline Ref<s32> hud_popup_4_bone() { return *P<s32>(addr::hud_popup_4_bone); }
inline Ref<P<s32>> hud_popup_4() { return *P<P<s32>>(addr::hud_popup_4); }
inline Ref<s32> count_out_ones_red_bone() { return *P<s32>(addr::count_out_ones_red_bone); }
inline Ref<P<s32>> count_out_ones_red_object() { return *P<P<s32>>(addr::count_out_ones_red_object); }
inline Ref<s32> count_out_first_digit_parts() { return *P<s32>(addr::count_out_first_digit_parts); }
inline Ref<s32> count_out_ones_sprites() { return *P<s32>(addr::count_out_ones_sprites); }
inline Ref<s32> count_out_digit_parts_b() { return *P<s32>(addr::count_out_digit_parts_b); }
inline Ref<s32> count_out_ones_red_sprites() { return *P<s32>(addr::count_out_ones_red_sprites); }
inline Ref<s16> count_out_popup_frames() { return *P<s16>(addr::count_out_popup_frames); }
inline Ref<s16> count_out_number() { return *P<s16>(addr::count_out_number); }
inline Ref<s16> count_out_digit_places() { return *P<s16>(addr::count_out_digit_places); }
inline Ref<s16> count_out_ones_place() { return *P<s16>(addr::count_out_ones_place); }
inline Ref<s16> count_out_digit_styles() { return *P<s16>(addr::count_out_digit_styles); }
inline Ref<s16> count_out_digit_1() { return *P<s16>(addr::count_out_digit_1); }
inline Ref<u16> hud_queued_count_message() { return *P<u16>(addr::hud_queued_count_message); }
inline Ref<s16> hud_queued_message_delay() { return *P<s16>(addr::hud_queued_message_delay); }
inline Ref<s16> hud_count_message_frames() { return *P<s16>(addr::hud_count_message_frames); }
inline Ref<s16> hud_count_value() { return *P<s16>(addr::hud_count_value); }
inline Ref<s16> hud_count_shown() { return *P<s16>(addr::hud_count_shown); }
inline Ref<s32> player_hud_source_pictures() { return *P<s32>(addr::player_hud_source_pictures); }
inline Ref<s32> player_hud_source_pictures_1() { return *P<s32>(addr::player_hud_source_pictures_1); }
inline Ref<s32> hud_palette_pairs() { return *P<s32>(addr::hud_palette_pairs); }
inline Ref<P<s32>> hud_layout_palette_lists() { return *P<P<s32>>(addr::hud_layout_palette_lists); }
inline Ref<s32> tag_team_name_and_text() { return *P<s32>(addr::tag_team_name_and_text); }
inline Ref<s32> tag_team_name_suffix_text() { return *P<s32>(addr::tag_team_name_suffix_text); }
inline Ref<s32> reign_first_text() { return *P<s32>(addr::reign_first_text); }
inline Ref<s32> reign_ordinal_prefix_text() { return *P<s32>(addr::reign_ordinal_prefix_text); }
inline Ref<s32> reign_ordinal_suffix_text() { return *P<s32>(addr::reign_ordinal_suffix_text); }
inline Ref<s32> entrant_ordinal_team_text() { return *P<s32>(addr::entrant_ordinal_team_text); }
inline Ref<s32> entrant_ordinal_person_text() { return *P<s32>(addr::entrant_ordinal_person_text); }
inline Ref<s32> profile_special_measure_text_1() { return *P<s32>(addr::profile_special_measure_text_1); }
inline Ref<s32> profile_special_measure_text_2() { return *P<s32>(addr::profile_special_measure_text_2); }
inline Ref<s32> profile_special_measure_text_3() { return *P<s32>(addr::profile_special_measure_text_3); }
inline Ref<s32> team_name_separator_text() { return *P<s32>(addr::team_name_separator_text); }
inline Ref<s32> results_table_mark_text() { return *P<s32>(addr::results_table_mark_text); }
inline Ref<s32> results_table_dash_text() { return *P<s32>(addr::results_table_dash_text); }
inline Ref<s32> player_hud_mark_picture() { return *P<s32>(addr::player_hud_mark_picture); }
inline Ref<s32> player_hud_special_picture() { return *P<s32>(addr::player_hud_special_picture); }
inline Ref<s32> player_hud_danger_picture() { return *P<s32>(addr::player_hud_danger_picture); }
inline Ref<s32> set_up_match_slots_jump_table() { return *P<s32>(addr::set_up_match_slots_jump_table); }
inline Ref<s32> rumble_sim_start_entrants() { return *P<s32>(addr::rumble_sim_start_entrants); }
inline Ref<s32> rumble_sim_start_cpu_flags() { return *P<s32>(addr::rumble_sim_start_cpu_flags); }
inline Ref<s32> hud_extra_quad_bone() { return *P<s32>(addr::hud_extra_quad_bone); }
inline Ref<P<s32>> hud_extra_quad_draw_object() { return *P<P<s32>>(addr::hud_extra_quad_draw_object); }

// === Front-End / Menus: display lists, rows and screens [0x80155620 - 0x80158E96] ===
//     menu rows and display lists, name panels, results table, card matches, backdrops, rumble countdown, page memory, screen history, menu screens, HUD sprites
inline Cell<u16, CellMode::Native> menu_screen_after_camera_move() { return Cell<u16, CellMode::Native>(&state::tier1().menu_flow.menu_screen_after_camera_move); }
inline Ref<s32> menu_rows() { return *P<s32>(addr::menu_rows); }
inline Ref<s32> row_object_pool() { return *P<s32>(addr::row_object_pool); }
inline Ref<s32> menu_display_lists() { return *P<s32>(addr::menu_display_lists); }
inline Ref<P<void>> menu_display_list() { return *P<P<void>>(addr::menu_display_list); }
inline Ref<s32> menu_buffer_bank() { return *P<s32>(addr::menu_buffer_bank); }
inline Ref<s32> menu_vertices() { return *P<s32>(addr::menu_vertices); }
inline Ref<s16> menu_row_count() { return *P<s16>(addr::menu_row_count); }
inline Ref<f32> menu_row_scale() { return *P<f32>(addr::menu_row_scale); }
inline Ref<s32> select_name_panel_vertex_buffer() { return *P<s32>(addr::select_name_panel_vertex_buffer); }
inline Ref<s32> select_name_panel_vertex_index() { return *P<s32>(addr::select_name_panel_vertex_index); }
inline Ref<s32> mode_header_vertices() { return *P<s32>(addr::mode_header_vertices); }
inline Ref<s32> mode_header_vertex_index() { return *P<s32>(addr::mode_header_vertex_index); }
inline Ref<s32> select_name_panel_vertex_banks() { return *P<s32>(addr::select_name_panel_vertex_banks); }
inline Ref<s32> hud_top_left_quad_part() { return *P<s32>(addr::hud_top_left_quad_part); }
inline Ref<s32> mode_header_vertex_banks() { return *P<s32>(addr::mode_header_vertex_banks); }
inline Ref<s32> small_font_glyph_sheet() { return *P<s32>(addr::small_font_glyph_sheet); }
inline Ref<s8> text_grid_lines() { return *P<s8>(addr::text_grid_lines); }
inline Ref<s8> text_grid_line_2_cut() { return *P<s8>(addr::text_grid_line_2_cut); }
inline Ref<s32> hud_name_plate_palette() { return *P<s32>(addr::hud_name_plate_palette); }
inline Ref<s32> move_preview_men_count() { return *P<s32>(addr::move_preview_men_count); }
inline Ref<s32> select_picks_backup() { return *P<s32>(addr::select_picks_backup); }
inline Ref<s32> widget_double_pool_records() { return *P<s32>(addr::widget_double_pool_records); }
inline Ref<s32> results_table_records() { return *P<s32>(addr::results_table_records); }
inline Ref<u16> results_record_points() { return *P<u16>(addr::results_record_points); }
inline Ref<u16> results_record_minus_points() { return *P<u16>(addr::results_record_minus_points); }
inline Ref<u16> results_record_bonus_points() { return *P<u16>(addr::results_record_bonus_points); }
inline Ref<s8> card_match_filled() { return *P<s8>(addr::card_match_filled); }
inline Ref<s32> menu_backdrop_object_b() { return *P<s32>(addr::menu_backdrop_object_b); }
inline Ref<P<void>> menu_backdrop_object_b_draw_object() { return *P<P<void>>(addr::menu_backdrop_object_b_draw_object); }
inline Ref<u8> backdrop_object_b_hidden() { return *P<u8>(addr::backdrop_object_b_hidden); }
inline Ref<s32> menu_backdrop_object_b_matrix() { return *P<s32>(addr::menu_backdrop_object_b_matrix); }
inline Ref<s32> menu_backdrop_part_pools() { return *P<s32>(addr::menu_backdrop_part_pools); }
inline Ref<s32> menu_backdrop_part_meshes() { return *P<s32>(addr::menu_backdrop_part_meshes); }
inline Ref<s32> menu_backdrop_object_a() { return *P<s32>(addr::menu_backdrop_object_a); }
inline Ref<P<void>> menu_backdrop_object_a_draw_object() { return *P<P<void>>(addr::menu_backdrop_object_a_draw_object); }
inline Ref<u8> backdrop_object_a_hidden() { return *P<u8>(addr::backdrop_object_a_hidden); }
inline Ref<s32> menu_backdrop_object_a_matrix() { return *P<s32>(addr::menu_backdrop_object_a_matrix); }
inline Ref<s32> menu_backdrop_pool() { return *P<s32>(addr::menu_backdrop_pool); }
inline Ref<s32> menu_backdrop_model_parts() { return *P<s32>(addr::menu_backdrop_model_parts); }
inline Ref<s32> rumble_entrant_name_plate() { return *P<s32>(addr::rumble_entrant_name_plate); }
inline Ref<s32> rumble_countdown_pictures() { return *P<s32>(addr::rumble_countdown_pictures); }
inline Ref<s32> rumble_countdown_pictures_11() { return *P<s32>(addr::rumble_countdown_pictures_11); }
inline Ref<s32> rumble_countdown_number_bone() { return *P<s32>(addr::rumble_countdown_number_bone); }
inline Ref<P<s32>> rumble_countdown_number_object() { return *P<P<s32>>(addr::rumble_countdown_number_object); }
inline Ref<s32> rumble_countdown_part() { return *P<s32>(addr::rumble_countdown_part); }
inline Ref<s32> rumble_countdown_panel_bone() { return *P<s32>(addr::rumble_countdown_panel_bone); }
inline Ref<P<s32>> rumble_countdown_panel_object() { return *P<P<s32>>(addr::rumble_countdown_panel_object); }
inline Ref<s32> rumble_countdown_frame_part() { return *P<s32>(addr::rumble_countdown_frame_part); }
inline Cell<s8, CellMode::Native> rumble_countdown_shown() { return Cell<s8, CellMode::Native>(&state::tier1().match_runtime.rumble_countdown_shown); }
inline Ref<s8> rumble_countdown_offset() { return *P<s8>(addr::rumble_countdown_offset); }
inline Ref<s32> backdrop_object_c_bone() { return *P<s32>(addr::backdrop_object_c_bone); }
inline Ref<u8> backdrop_object_c_hidden() { return *P<u8>(addr::backdrop_object_c_hidden); }
inline Ref<s32> backdrop_object_c_matrix() { return *P<s32>(addr::backdrop_object_c_matrix); }
inline Ref<s32> menu_backdrop_object_c_part() { return *P<s32>(addr::menu_backdrop_object_c_part); }
inline Ref<u16> backdrop_turn_flags() { return *P<u16>(addr::backdrop_turn_flags); }
inline Ref<u16> backdrop_turn_frames() { return *P<u16>(addr::backdrop_turn_frames); }
inline Ref<u16> backdrop_turn_step() { return *P<u16>(addr::backdrop_turn_step); }
inline Ref<u32> backdrop_frame_counter() { return *P<u32>(addr::backdrop_frame_counter); }
inline Cell<s32, CellMode::Native> title_idle() { return Cell<s32, CellMode::Native>(&state::tier1().menu_flow.title_idle); }
inline Ref<s8> remembered_choices() { return *P<s8>(addr::remembered_choices); }
inline Ref<s8> remembered_player() { return *P<s8>(addr::remembered_player); }
inline Ref<s8> page_memory() { return *P<s8>(addr::page_memory); }
inline Ref<s8> remembered_choice_3() { return *P<s8>(addr::remembered_choice_3); }
inline Ref<s8> remembered_title() { return *P<s8>(addr::remembered_title); }
inline Ref<s8> pages_number() { return *P<s8>(addr::pages_number); }
inline Ref<s32> match_stats_money() { return *P<s32>(addr::match_stats_money); }
inline Ref<s32> card_audience_change_index() { return *P<s32>(addr::card_audience_change_index); }
inline Ref<s8> page_editable() { return *P<s8>(addr::page_editable); }
inline Ref<u8> card_presets() { return *P<u8>(addr::card_presets); }
inline Ref<u8> card_preset_subtitle() { return *P<u8>(addr::card_preset_subtitle); }
inline Ref<u8> card_venue() { return *P<u8>(addr::card_venue); }
inline Ref<u8> card_match_count() { return *P<u8>(addr::card_match_count); }
inline Ref<u16> card_price() { return *P<u16>(addr::card_price); }
inline Ref<u16> card_preset_date() { return *P<u16>(addr::card_preset_date); }
inline Ref<u8> card_measure() { return *P<u8>(addr::card_measure); }
inline Ref<s32> menu_cursor_row() { return *P<s32>(addr::menu_cursor_row); }
inline Ref<s32> menu_music_song() { return *P<s32>(addr::menu_music_song); }
inline Ref<u16> card_match_history_count() { return *P<u16>(addr::card_match_history_count); }
inline Ref<s16> page_to_open() { return *P<s16>(addr::page_to_open); }
inline Ref<s8> menu_pulse_level() { return *P<s8>(addr::menu_pulse_level); }
inline Ref<s32> screen_14_list_count() { return *P<s32>(addr::screen_14_list_count); }
inline Ref<s8> card_page_set_up() { return *P<s8>(addr::card_page_set_up); }
inline Ref<s32> keyboard_grid_column() { return *P<s32>(addr::keyboard_grid_column); }
inline Ref<s32> keyboard_grid_row() { return *P<s32>(addr::keyboard_grid_row); }
inline Ref<s32> entrant_swap_row_x() { return *P<s32>(addr::entrant_swap_row_x); }
inline Ref<s32> entrant_swap_target_y() { return *P<s32>(addr::entrant_swap_target_y); }
inline Ref<u8> menu_pulse() { return *P<u8>(addr::menu_pulse); }
inline Ref<s32> title_reign_entry() { return *P<s32>(addr::title_reign_entry); }
inline Ref<s32> seeding_choice() { return *P<s32>(addr::seeding_choice); }
inline Ref<u8> screen_history_screen_bytes() { return *P<u8>(addr::screen_history_screen_bytes); }
inline Ref<s16> screen_history() { return *P<s16>(addr::screen_history); }
inline Cell<s8, CellMode::Native> remembered_settings_slot() { return Cell<s8, CellMode::Native>(&state::tier1().wave5_ovl.remembered_settings_slot); }
inline Cell<s32, CellMode::Native> match_stats_rating() { return Cell<s32, CellMode::Native>(&state::tier1().wave5_ovl.match_stats_rating); }
inline Ref<s32> page_word_a() { return *P<s32>(addr::page_word_a); }
inline Ref<s32> page_word_b() { return *P<s32>(addr::page_word_b); }
inline Ref<s32> field_label() { return *P<s32>(addr::field_label); }
inline Ref<s32> keyboard_mode() { return *P<s32>(addr::keyboard_mode); }
inline Ref<s32> results_panel_end_code() { return *P<s32>(addr::results_panel_end_code); }
inline Ref<s32> saved_remembered_choices() { return *P<s32>(addr::saved_remembered_choices); }
inline Ref<s32> menu_vertex_cursor() { return *P<s32>(addr::menu_vertex_cursor); }
inline Ref<s16> screen_history_count() { return *P<s16>(addr::screen_history_count); }
inline Ref<s32> profile_preview_state() { return *P<s32>(addr::profile_preview_state); }
inline Ref<s32> editor_abilities() { return *P<s32>(addr::editor_abilities); }
inline Ref<s16> menu_cursor_direction() { return *P<s16>(addr::menu_cursor_direction); }
inline Ref<s32> select_name_panel_flash_on() { return *P<s32>(addr::select_name_panel_flash_on); }
inline Ref<s32> match_result() { return *P<s32>(addr::match_result); }
inline Ref<s8> options_working_copy() { return *P<s8>(addr::options_working_copy); }
inline HybridNativeCell<s16> menu_screen_cursor() { auto* s = state::menu_screen_slot(0u); return { s ? &s->cursor : nullptr, addr::menu_screen_cursor }; }
inline HybridNativeCell<s16> menu_screen_cleared_at_start() { auto* s = state::menu_screen_slot(0u); return { s ? &s->cleared_at_start : nullptr, addr::menu_screen_cleared_at_start }; }
inline HybridNativeBitCastCell<s32, u32> menu_screen_rows() { auto* s = state::menu_screen_slot(0u); return { s ? &s->rows.addr : nullptr, addr::menu_screen_rows }; }
inline Ref<s32> menu_screen_0_bone() { return *P<s32>(addr::menu_screen_0_bone); }
inline HybridMirrorCell<s32> menu_screen_0_draw_state() { auto* s = state::menu_screen_slot(0u); return { s ? &s->draw_state : nullptr, addr::menu_screen_0_draw_state }; }
inline Ref<s32> menu_screen_next_bone() { return *P<s32>(addr::menu_screen_next_bone); }
inline Ref<s32> menu_screen_1_bone() { return *P<s32>(addr::menu_screen_1_bone); }
inline HybridNativeCell<s16> page_cursor() { auto* s = state::menu_screen_slot(5u); return { s ? &s->cursor : nullptr, addr::page_cursor }; }
inline HybridNativeBitCastCell<s32, u32> page_rows() { auto* s = state::menu_screen_slot(5u); return { s ? &s->rows.addr : nullptr, addr::page_rows }; }
inline Ref<s32> hud_sprite_bones() { return *P<s32>(addr::hud_sprite_bones); }
inline Ref<P<s32>> hud_message_sprite_draw_objects() { return *P<P<s32>>(addr::hud_message_sprite_draw_objects); }
inline HybridNativeBitCastCell<s32, u32> player_page_screen_record() { auto* s = state::menu_screen_slot(6u); return { s ? &s->page_entry.addr : nullptr, addr::player_page_screen_record }; }
inline HybridNativeBitCastCell<s32, u32> player_page_rows() { auto* s = state::menu_screen_slot(6u); return { s ? &s->rows.addr : nullptr, addr::player_page_rows }; }
inline HybridNativeBitCastCell<s32, u32> exhibition_screen_record() { auto* s = state::menu_screen_slot(7u); return { s ? &s->page_entry.addr : nullptr, addr::exhibition_screen_record }; }
inline HybridNativeCell<s16> match_type_cursor() { auto* s = state::menu_screen_slot(7u); return { s ? &s->cursor : nullptr, addr::match_type_cursor }; }
inline HybridNativeBitCastCell<s32, u32> exhibition_screen_rows() { auto* s = state::menu_screen_slot(7u); return { s ? &s->rows.addr : nullptr, addr::exhibition_screen_rows }; }
inline HybridNativeBitCastCell<s32, u32> team_size_screen() { auto* s = state::menu_screen_slot(8u); return { s ? &s->page_entry.addr : nullptr, addr::team_size_screen }; }
inline HybridNativeCell<s16> team_size_screen_cursor() { auto* s = state::menu_screen_slot(8u); return { s ? &s->cursor : nullptr, addr::team_size_screen_cursor }; }
inline Ref<s32> hud_sprite_parts() { return *P<s32>(addr::hud_sprite_parts); }
inline HybridNativeGuestPtrCell team_size_rows() { auto* s = state::menu_screen_slot(8u); return { s ? &s->rows.addr : nullptr, addr::team_size_rows }; }
inline Ref<u32> hud_sprite_records() { return *P<u32>(addr::hud_sprite_records); }
inline Ref<s16> hud_message_sprite_files() { return *P<s16>(addr::hud_message_sprite_files); }
inline Ref<s8> hud_message_sprite_frames() { return *P<s8>(addr::hud_message_sprite_frames); }
inline Ref<s8> hud_sprite_target_alpha() { return *P<s8>(addr::hud_sprite_target_alpha); }
inline Ref<s16> hud_sprite_target_x() { return *P<s16>(addr::hud_sprite_target_x); }
inline Ref<s16> hud_sprite_target_y() { return *P<s16>(addr::hud_sprite_target_y); }
inline Ref<f32> hud_message_sprite_level() { return *P<f32>(addr::hud_message_sprite_level); }
inline Ref<f32> hud_sprite_x() { return *P<f32>(addr::hud_sprite_x); }
inline Ref<f32> hud_sprite_y() { return *P<f32>(addr::hud_sprite_y); }
inline Ref<f32> hud_sprite_scale_x() { return *P<f32>(addr::hud_sprite_scale_x); }
inline Ref<f32> hud_sprite_scale_y() { return *P<f32>(addr::hud_sprite_scale_y); }
inline Ref<s8> hud_sprite_red() { return *P<s8>(addr::hud_sprite_red); }
inline Ref<s8> hud_sprite_green() { return *P<s8>(addr::hud_sprite_green); }
inline Ref<s8> hud_sprite_blue() { return *P<s8>(addr::hud_sprite_blue); }
inline HybridNativeBitCastCell<s32, u32> number_screen_rows() { auto* s = state::menu_screen_slot(9u); return { s ? &s->rows.addr : nullptr, addr::number_screen_rows }; }
inline Cell<s32, CellMode::Native> hud_message() { return Cell<s32, CellMode::Native>(&state::tier1().wave5_ovl.hud_message); }
inline Cell<s16, CellMode::Native> hud_message_timer() { return Cell<s16, CellMode::Native>(&state::tier1().wave5_ovl.hud_message_timer); }
inline Cell<u16, CellMode::Native> hud_men_in_view_bits() { return Cell<u16, CellMode::Native>(&state::tier1().wave5_ovl.hud_men_in_view_bits); }

// === Scene / Camera / Lighting: match camera and step context [0x80158E98 - 0x80159414] ===
//     placed players, area cameras, final camera, camera shots, step context, match end and elimination bits, rumble entrances, random state, replay
inline Cell<u16, CellMode::Native> hud_placed_players() { return Cell<u16, CellMode::Native>(&state::tier1().match_runtime.hud_placed_players); }
inline Cell<u16, CellMode::Native> two_man_camera_view_frames() { return Cell<u16, CellMode::Native>(&state::tier1().match_runtime.two_man_camera_view_frames); }
inline Cell<f32, CellMode::Native> camera_pair_angle() { return Cell<f32, CellMode::Native>(&state::tier1().match_runtime.camera_pair_angle); }
inline Ref<f32> special_shot_angle() { return *P<f32>(addr::special_shot_angle); }
inline Ref<s32> match_area_camera_0() { return *P<s32>(addr::match_area_camera_0); }
inline Ref<s32> match_area_camera_1() { return *P<s32>(addr::match_area_camera_1); }
inline Ref<u16> men_in_match() { return *P<u16>(addr::men_in_match); }
inline Ref<u8> men_in_match_low_byte() { return *P<u8>(addr::men_in_match_low_byte); }
inline Ref<s16> overlay_quad_level() { return *P<s16>(addr::overlay_quad_level); }
inline Ref<u8> overlay_quad_alpha() { return *P<u8>(addr::overlay_quad_alpha); }
inline Ref<s32> overlay_quad_bone() { return *P<s32>(addr::overlay_quad_bone); }
inline Ref<P<s32>> overlay_quad_draw_object() { return *P<P<s32>>(addr::overlay_quad_draw_object); }
inline HybridNativeBitCastCell<s32, u32> tournament_screen_record() { auto* s = state::menu_screen_slot(10u); return { s ? &s->page_entry.addr : nullptr, addr::tournament_screen_record }; }
inline HybridNativeCell<s16> bracket_cursor() { auto* s = state::menu_screen_slot(10u); return { s ? &s->cursor : nullptr, addr::bracket_cursor }; }
inline HybridNativeGuestPtrCell bracket_widgets() { auto* s = state::menu_screen_slot(10u); return { s ? &s->rows.addr : nullptr, addr::bracket_widgets }; }
inline Cell<f32, CellMode::Native> camera_final() { return native_cell(&state::tier1().camera_mode.final_cam[0]); }
inline BitCastCell<s32, f32> camera_final_eye_y() { return BitCastCell<s32, f32>(&state::tier1().camera_mode.final_cam[1]); }
inline BitCastCell<s32, f32> camera_final_eye_z() { return BitCastCell<s32, f32>(&state::tier1().camera_mode.final_cam[2]); }
inline BitCastCell<s32, f32> camera_final_target_x() { return BitCastCell<s32, f32>(&state::tier1().camera_mode.final_cam[3]); }
inline BitCastCell<s32, f32> camera_final_target_y() { return BitCastCell<s32, f32>(&state::tier1().camera_mode.final_cam[4]); }
inline BitCastCell<s32, f32> camera_final_target_z() { return BitCastCell<s32, f32>(&state::tier1().camera_mode.final_cam[5]); }
inline Ref<s32> match_camera_start_vector() { return *P<s32>(addr::match_camera_start_vector); }
inline Ref<f32> special_shot_random_offset() { return *P<f32>(addr::special_shot_random_offset); }
inline Cell<f32, CellMode::Native> camera_zoom() { return Cell<f32, CellMode::Native>(&state::tier1().match_runtime.camera_zoom); }
inline Cell<f32, CellMode::Native> camera_state() { return native_cell(&state::tier1().camera_mode.state[0]); }
inline Cell<f32, CellMode::Native> match_camera_eye_y() { return native_cell(&state::tier1().camera_mode.state[1]); }
inline Cell<f32, CellMode::Native> match_camera_eye_z() { return native_cell(&state::tier1().camera_mode.state[2]); }
inline Cell<f32, CellMode::Native> match_camera_at_x() { return native_cell(&state::tier1().camera_mode.state[3]); }
inline Cell<f32, CellMode::Native> match_camera_at_y() { return native_cell(&state::tier1().camera_mode.state[4]); }
inline Cell<f32, CellMode::Native> match_camera_at_z() { return native_cell(&state::tier1().camera_mode.state[5]); }
inline Cell<f32, CellMode::Native> camera_shot_eye() { return native_cell(&state::tier1().camera_mode.state[6]); }
inline Cell<f32, CellMode::Native> match_camera_shot_eye_y() { return native_cell(&state::tier1().camera_mode.state[7]); }
inline Cell<f32, CellMode::Native> match_camera_shot_eye_z() { return native_cell(&state::tier1().camera_mode.state[8]); }
inline Cell<f32, CellMode::Native> match_camera_shot_at_x() { return native_cell(&state::tier1().camera_mode.state[9]); }
inline Cell<f32, CellMode::Native> match_camera_shot_at_y() { return native_cell(&state::tier1().camera_mode.state[10]); }
inline Cell<f32, CellMode::Native> match_camera_shot_at_z() { return native_cell(&state::tier1().camera_mode.state[11]); }
inline Cell<f32, CellMode::Native> camera_copy() { return native_cell(&state::tier1().camera_mode.copy[0]); }
inline Cell<f32, CellMode::Native> camera_copy_eye_y() { return native_cell(&state::tier1().camera_mode.copy[1]); }
inline Cell<f32, CellMode::Native> camera_copy_eye_z() { return native_cell(&state::tier1().camera_mode.copy[2]); }
inline Cell<f32, CellMode::Native> camera_copy_at_x() { return native_cell(&state::tier1().camera_mode.copy[3]); }
inline Cell<f32, CellMode::Native> camera_copy_at_y() { return native_cell(&state::tier1().camera_mode.copy[4]); }
inline Cell<f32, CellMode::Native> camera_copy_at_z() { return native_cell(&state::tier1().camera_mode.copy[5]); }
inline Ref<s16> rumble_entrant_song_id() { return *P<s16>(addr::rumble_entrant_song_id); }
inline Cell<s16, CellMode::Native> camera_mode() { return native_cell(&state::tier1().camera_mode.camera_mode); }
inline Ref<u16> kept_pause_option_row5() { return *P<u16>(addr::kept_pause_option_row5); }
inline HybridNativeCell<s32> step_slot() { return { &state::tier2().step_ctx.slot, addr::step_slot }; }
inline HybridNativeCell<s32> step_target_slot() { return { &state::tier2().step_ctx.target_slot, addr::step_target_slot }; }
inline HybridNativeCell<s32> step_team_mate_slot() { return { &state::tier2().step_extra.team_mate_slot, addr::step_team_mate_slot }; }
inline HybridNativeCell<s32> step_link_slot() { return { &state::tier2().step_extra.link_slot, addr::step_link_slot }; }
inline HybridNativeCell<s32> step_partner_slot() { return { &state::tier2().step_extra.partner_slot, addr::step_partner_slot }; }
inline HybridNativeCell<s32> step_taunt_input() { return { &state::tier2().step_ctx.taunt_input, addr::step_taunt_input }; }
inline HybridNativeCell<s32> step_stick_x() { return { &state::tier2().step_extra.stick_x, addr::step_stick_x }; }
inline HybridNativeCell<s32> step_stick_y() { return { &state::tier2().step_extra.stick_y, addr::step_stick_y }; }
inline HybridNativeCell<u16> step_controls_held() { return { &state::tier2().step_ctx.controls_held, addr::step_controls_held }; }
inline HybridNativeCell<u16> step_controls_pressed() { return { &state::tier2().step_ctx.controls_pressed, addr::step_controls_pressed }; }
inline HybridNativeBeHighHalfCell<u16, s32> step_controls_held_recent() { return { &state::tier2().step_ctx.stick_heading, addr::step_controls_held_recent }; }
inline HybridNativeBeLowHalfCell<u16, s32> step_controls_pressed_recent() { return { &state::tier2().step_ctx.stick_heading, addr::step_controls_pressed_recent }; }
inline HybridNativeCell<u16> step_controls_held_previous() { return { &state::tier2().step_ctx.word_28, addr::step_controls_held_previous }; }
inline HybridNativeBitCastCell<s32, u32> step_his_record() { return { &state::tier2().step_ctx.his_record.addr, addr::step_his_record }; }
inline HybridNativeBitCastCell<s32, u32> step_target_record() { return { &state::tier2().step_ctx.target_record.addr, addr::step_target_record }; }
inline HybridNativeBitCastCell<s32, u32> step_other_record_1() { return { &state::tier2().step_ctx.other_record_1.addr, addr::step_other_record_1 }; }
inline HybridNativeBitCastCell<s32, u32> step_other_record_2() { return { &state::tier2().step_ctx.other_record_2.addr, addr::step_other_record_2 }; }
inline HybridNativeBitCastCell<s32, u32> step_other_record_3() { return { &state::tier2().step_ctx.other_record_3.addr, addr::step_other_record_3 }; }
inline HybridNativeBitCastCell<s32, u32> title_history_screen_record() { auto* s = state::menu_screen_slot(11u); return { s ? &s->page_entry.addr : nullptr, addr::title_history_screen_record }; }
inline HybridNativeBitCastCell<u16, s16> title_history_screen_cursor() { auto* s = state::menu_screen_slot(11u); return { s ? &s->cursor : nullptr, addr::title_history_screen_cursor }; }
inline HybridNativeGuestPtrCell screen_record_now() { auto* s = state::menu_screen_slot(11u); return { s ? &s->rows.addr : nullptr, addr::screen_record_now }; }
inline Ref<s32> wrestler_step_start_slot() { return *P<s32>(addr::wrestler_step_start_slot); }
inline Ref<s32> pin_count() { return *P<s32>(addr::pin_count); }
inline Ref<s32> pin_count_man() { return *P<s32>(addr::pin_count_man); }
inline Ref<s16> pin_count_man_low_half() { return *P<s16>(addr::pin_count_man_low_half); }
inline Ref<s32> match_end_stamina_margin() { return *P<s32>(addr::match_end_stamina_margin); }
inline Cell<s32, CellMode::Native> match_ended_from_pause() { return Cell<s32, CellMode::Native>(&state::tier1().match_runtime.match_ended_from_pause); }
inline Ref<s32> rumble_entrant_count() { return *P<s32>(addr::rumble_entrant_count); }
inline Ref<s32> rumble_next_entrant() { return *P<s32>(addr::rumble_next_entrant); }
inline Ref<s32> rumble_out_bits_low() { return *P<s32>(addr::rumble_out_bits_low); }
inline Ref<s32> match_elimination_bits_w1() { return *P<s32>(addr::match_elimination_bits_w1); }
inline Ref<s32> rumble_out_bits_high() { return *P<s32>(addr::rumble_out_bits_high); }
inline Ref<s32> match_elimination_bits_w3() { return *P<s32>(addr::match_elimination_bits_w3); }
inline Ref<u16> slot_dpad() { return *P<u16>(addr::slot_dpad); }
inline Ref<s32> rumble_walk_in_clock() { return *P<s32>(addr::rumble_walk_in_clock); }
inline Ref<s32> rumble_entrance_count() { return *P<s32>(addr::rumble_entrance_count); }
inline HybridNativeBitCastCell<s32, u32> data_page_screen_record() { auto* s = state::menu_screen_slot(13u); return { s ? &s->page_entry.addr : nullptr, addr::data_page_screen_record }; }
inline HybridNativeCell<s16> data_page_cursor() { auto* s = state::menu_screen_slot(13u); return { s ? &s->cursor : nullptr, addr::data_page_cursor }; }
inline HybridNativeCell<u16> data_page_tab() { auto* s = state::menu_screen_slot(13u); return { s ? &s->moving : nullptr, addr::data_page_tab }; }
inline HybridNativeGuestPtrCell data_page_rows() { auto* s = state::menu_screen_slot(13u); return { s ? &s->rows.addr : nullptr, addr::data_page_rows }; }
inline Cell<s32, CellMode::Native> match_random_state() { return Cell<s32, CellMode::Native>(&state::tier1().match_runtime.match_random_state); }
inline Cell<s32, CellMode::Native> match_random_increment() { return Cell<s32, CellMode::Native>(&state::tier1().match_runtime.match_random_increment); }
inline Ref<s32> match_random_pool() { return *P<s32>(addr::match_random_pool); }
inline Cell<s32, CellMode::Native> replay_wrestler_rings() { return Cell<s32, CellMode::Native>(&state::tier1().wave5_ovl.replay_wrestler_rings); }
inline Cell<s32, CellMode::Native> replay_prop_rings() { return Cell<s32, CellMode::Native>(&state::tier1().wave5_ovl.replay_prop_rings); }
inline Cell<u32, CellMode::Native> replay_slot_a() { return native_cell(&state::tier1().replay.replay_slot_a); }
inline Cell<s32, CellMode::Native> replay_slot_b() { return native_cell(&state::tier1().replay.replay_slot_b); }
inline Cell<s32, CellMode::Native> replay_frame() { return native_cell(&state::tier1().replay.replay_frame); }
inline Cell<s32, CellMode::Native> replay_length() { return native_cell(&state::tier1().replay.replay_length); }
inline Cell<s32, CellMode::Native> finish_replay_frames_back() { return native_cell(&state::tier1().replay.finish_replay_frames_back); }
inline Cell<s32, CellMode::Native> replay_ring_position() { return native_cell(&state::tier1().replay.replay_ring_position); }
inline Cell<s32, CellMode::Native> replay_start_position() { return native_cell(&state::tier1().replay.replay_start_position); }
inline Cell<s32, CellMode::Native> replay_end_position() { return native_cell(&state::tier1().replay.replay_end_position); }
inline Cell<s32, CellMode::Native> replay_camera_word() { return native_cell(&state::tier1().replay.replay_camera_word); }
inline Cell<s32, CellMode::Native> replay_kind() { return native_cell(&state::tier1().replay.replay_kind); }

// === Front-End / Menus: per-screen records [0x80159470 - 0x8015B84C] ===
//     records, cursors and rows for the card, seeding, rules, story, stats, select, results, editor, profile, moves and parameters screens; keyboard
inline HybridNativeBitCastCell<s32, u32> screen_14_record() { auto* s = state::menu_screen_slot(14u); return { s ? &s->page_entry.addr : nullptr, addr::screen_14_record }; }
inline HybridNativeCell<s16> screen_14_cursor() { auto* s = state::menu_screen_slot(14u); return { s ? &s->cursor : nullptr, addr::screen_14_cursor }; }
inline HybridNativeCell<u16> screen_14_top() { auto* s = state::menu_screen_slot(14u); return { s ? &s->moving : nullptr, addr::screen_14_top }; }
inline HybridNativeGuestPtrCell screen_14_rows() { auto* s = state::menu_screen_slot(14u); return { s ? &s->rows.addr : nullptr, addr::screen_14_rows }; }
inline Cell<s16, CellMode::Native> result_up() { return Cell<s16, CellMode::Native>(&state::tier1().wave5_ovl.result_up); }
inline Cell<s16, CellMode::Native> camera_shot() { return native_cell(&state::tier1().camera_mode.camera_shot); }
inline Cell<s16, CellMode::Native> hud_count_message_pending() { return Cell<s16, CellMode::Native>(&state::tier1().match_runtime.hud_count_message_pending); }
inline Ref<s32> match_area_changed() { return *P<s32>(addr::match_area_changed); }
inline Ref<s16> hud_panels_enabled() { return *P<s16>(addr::hud_panels_enabled); }
inline Ref<s8> ai_kind_chance_standing() { return *P<s8>(addr::ai_kind_chance_standing); }
inline HybridNativeBitCastCell<s32, u32> card_screen() { auto* s = state::menu_screen_slot(15u); return { s ? &s->page_entry.addr : nullptr, addr::card_screen }; }
inline HybridNativeCell<s16> card_page_cursor() { auto* s = state::menu_screen_slot(15u); return { s ? &s->cursor : nullptr, addr::card_page_cursor }; }
inline HybridNativeCell<u16> card_mode() { auto* s = state::menu_screen_slot(15u); return { s ? &s->moving : nullptr, addr::card_mode }; }
inline HybridNativeGuestPtrCell card_screen_rows() { auto* s = state::menu_screen_slot(15u); return { s ? &s->rows.addr : nullptr, addr::card_screen_rows }; }
inline Ref<s32> match_clock() { return *P<s32>(addr::match_clock); }
inline Ref<s16> match_clock_seconds_low_half() { return *P<s16>(addr::match_clock_seconds_low_half); }
inline Ref<P<void>> ai_target_now() { return *P<P<void>>(addr::ai_target_now); }
inline Ref<s8> rumble_winner_costume_bytes() { return *P<s8>(addr::rumble_winner_costume_bytes); }
inline Ref<s8> ai_kind_chance_standing_strong() { return *P<s8>(addr::ai_kind_chance_standing_strong); }
inline Cell<s32, CellMode::Native> match_area() { return native_cell(&state::tier1().match_progress.match_area); }
inline Cell<s32, CellMode::Native> match_wanted_area() { return Cell<s32, CellMode::Native>(&state::tier1().wave5_ovl.match_wanted_area); }
inline Ref<f32> ai_own_x() { return *P<f32>(addr::ai_own_x); }
inline Ref<f32> ai_own_y() { return *P<f32>(addr::ai_own_y); }
inline Ref<f32> ai_own_z() { return *P<f32>(addr::ai_own_z); }
inline HybridNativeBitCastCell<s32, u32> seeding_page_screen() { auto* s = state::menu_screen_slot(16u); return { s ? &s->page_entry.addr : nullptr, addr::seeding_page_screen }; }
inline HybridNativeCell<s16> seeding_screen_cursor() { auto* s = state::menu_screen_slot(16u); return { s ? &s->cursor : nullptr, addr::seeding_screen_cursor }; }
inline HybridNativeCell<u16> seeding_first_pick_made() { auto* s = state::menu_screen_slot(16u); return { s ? &s->moving : nullptr, addr::seeding_first_pick_made }; }
inline HybridNativeGuestPtrCell seeding_page_rows() { auto* s = state::menu_screen_slot(16u); return { s ? &s->rows.addr : nullptr, addr::seeding_page_rows }; }
inline HybridNativeBitCastCell<s32, u32> menu_screen_17() { auto* s = state::menu_screen_slot(17u); return { s ? &s->page_entry.addr : nullptr, addr::menu_screen_17 }; }
inline HybridNativeCell<s16> screen_17_cursor() { auto* s = state::menu_screen_slot(17u); return { s ? &s->cursor : nullptr, addr::screen_17_cursor }; }
inline HybridNativeGuestPtrCell screen_17_rows() { auto* s = state::menu_screen_slot(17u); return { s ? &s->rows.addr : nullptr, addr::screen_17_rows }; }
inline HybridNativeCell<s16> options_cursor() { auto* s = state::menu_screen_slot(18u); return { s ? &s->cursor : nullptr, addr::options_cursor }; }
inline HybridNativeBitCastCell<s32, u32> options_screen_rows() { auto* s = state::menu_screen_slot(18u); return { s ? &s->rows.addr : nullptr, addr::options_screen_rows }; }
inline Ref<s8> ai_difficulty() { return *P<s8>(addr::ai_difficulty); }
inline HybridNativeCell<s16> screen_19_state() { auto* s = state::menu_screen_slot(19u); return { s ? &s->cursor : nullptr, addr::screen_19_state }; }
inline HybridNativeBitCastCell<s16, u16> screen_19_moving() { auto* s = state::menu_screen_slot(19u); return { s ? &s->moving : nullptr, addr::screen_19_moving }; }
inline HybridNativeGuestPtrCell screen_19_rows() { auto* s = state::menu_screen_slot(19u); return { s ? &s->rows.addr : nullptr, addr::screen_19_rows }; }
inline HybridNativeGuestPtrCell button_layout_screen_rows() { auto* s = state::menu_screen_slot(20u); return { s ? &s->rows.addr : nullptr, addr::button_layout_screen_rows }; }
inline HybridNativeBitCastCell<s32, u32> rules_screen_record() { auto* s = state::menu_screen_slot(21u); return { s ? &s->page_entry.addr : nullptr, addr::rules_screen_record }; }
inline HybridNativeCell<s16> rules_screen_cursor() { auto* s = state::menu_screen_slot(21u); return { s ? &s->cursor : nullptr, addr::rules_screen_cursor }; }
inline HybridNativeCell<u16> rules_screen_moving() { auto* s = state::menu_screen_slot(21u); return { s ? &s->moving : nullptr, addr::rules_screen_moving }; }
inline HybridNativeGuestPtrCell rules_page_rows() { auto* s = state::menu_screen_slot(21u); return { s ? &s->rows.addr : nullptr, addr::rules_page_rows }; }
inline HybridNativeBitCastCell<s32, u32> championship_list_screen() { auto* s = state::menu_screen_slot(22u); return { s ? &s->page_entry.addr : nullptr, addr::championship_list_screen }; }
inline HybridNativeCell<s16> championship_list_cursor() { auto* s = state::menu_screen_slot(22u); return { s ? &s->cursor : nullptr, addr::championship_list_cursor }; }
inline HybridNativeBitCastCell<s32, u32> championship_list_rows() { auto* s = state::menu_screen_slot(22u); return { s ? &s->rows.addr : nullptr, addr::championship_list_rows }; }
inline HybridNativeBitCastCell<s32, u32> story_page_screen() { auto* s = state::menu_screen_slot(23u); return { s ? &s->page_entry.addr : nullptr, addr::story_page_screen }; }
inline HybridNativeCell<s16> story_page_cursor() { auto* s = state::menu_screen_slot(23u); return { s ? &s->cursor : nullptr, addr::story_page_cursor }; }
inline HybridNativeCell<u16> story_page_moving() { auto* s = state::menu_screen_slot(23u); return { s ? &s->moving : nullptr, addr::story_page_moving }; }
inline HybridNativeBitCastCell<s32, u32> story_page_rows() { auto* s = state::menu_screen_slot(23u); return { s ? &s->rows.addr : nullptr, addr::story_page_rows }; }
inline HybridNativeCell<s16> match_stats_screen_cursor() { auto* s = state::menu_screen_slot(24u); return { s ? &s->cursor : nullptr, addr::match_stats_screen_cursor }; }
inline HybridNativeGuestPtrCell match_stats_screen_rows() { auto* s = state::menu_screen_slot(24u); return { s ? &s->rows.addr : nullptr, addr::match_stats_screen_rows }; }
inline HybridNativeBitCastCell<s32, u32> vs_card_screen() { auto* s = state::menu_screen_slot(25u); return { s ? &s->page_entry.addr : nullptr, addr::vs_card_screen }; }
inline HybridNativeCell<s16> vs_card_cursor() { auto* s = state::menu_screen_slot(25u); return { s ? &s->cursor : nullptr, addr::vs_card_cursor }; }
inline HybridNativeBitCastCell<s16, u16> vs_card_moving() { auto* s = state::menu_screen_slot(25u); return { s ? &s->moving : nullptr, addr::vs_card_moving }; }
inline HybridNativeGuestPtrCell vs_card_rows() { auto* s = state::menu_screen_slot(25u); return { s ? &s->rows.addr : nullptr, addr::vs_card_rows }; }
inline HybridNativeBitCastCell<s16, u16> select_screen_26_moving() { auto* s = state::menu_screen_slot(26u); return { s ? &s->moving : nullptr, addr::select_screen_26_moving }; }
inline HybridNativeCell<s16> select_screen_26_x() { auto* s = state::menu_screen_slot(26u); return { s ? &s->x_offset : nullptr, addr::select_screen_26_x }; }
inline Ref<s32> select_screen_26_matrix() { return *P<s32>(addr::select_screen_26_matrix); }
inline HybridNativeBitCastCell<s16, u16> select_screen_27_moving() { auto* s = state::menu_screen_slot(27u); return { s ? &s->moving : nullptr, addr::select_screen_27_moving }; }
inline HybridNativeCell<s16> select_screen_27_x() { auto* s = state::menu_screen_slot(27u); return { s ? &s->x_offset : nullptr, addr::select_screen_27_x }; }
inline Ref<s32> select_screen_27_matrix() { return *P<s32>(addr::select_screen_27_matrix); }
inline HybridNativeCell<s16> results_table_screen_cursor() { auto* s = state::menu_screen_slot(28u); return { s ? &s->cursor : nullptr, addr::results_table_screen_cursor }; }
inline HybridNativeGuestPtrCell results_table_rows() { auto* s = state::menu_screen_slot(28u); return { s ? &s->rows.addr : nullptr, addr::results_table_rows }; }
inline HybridNativeBitCastCell<s32, u32> results_page_screen() { auto* s = state::menu_screen_slot(29u); return { s ? &s->page_entry.addr : nullptr, addr::results_page_screen }; }
inline HybridNativeCell<s16> results_page_cursor() { auto* s = state::menu_screen_slot(29u); return { s ? &s->cursor : nullptr, addr::results_page_cursor }; }
inline HybridNativeBitCastCell<s16, u16> results_page_moving() { auto* s = state::menu_screen_slot(29u); return { s ? &s->moving : nullptr, addr::results_page_moving }; }
inline HybridNativeGuestPtrCell results_page_rows() { auto* s = state::menu_screen_slot(29u); return { s ? &s->rows.addr : nullptr, addr::results_page_rows }; }
inline Ref<P<void>> ai_record_now() { return *P<P<void>>(addr::ai_record_now); }
inline Ref<s8> ai_kind_chance_lying() { return *P<s8>(addr::ai_kind_chance_lying); }
inline Ref<s16> match_move_id_table() { return *P<s16>(addr::match_move_id_table); }
inline Ref<s32> effect_resident_texture_buffer() { return *P<s32>(addr::effect_resident_texture_buffer); }
inline HybridNativeBitCastCell<s32, u32> keyboard_screen_record() { auto* s = state::menu_screen_slot(30u); return { s ? &s->page_entry.addr : nullptr, addr::keyboard_screen_record }; }
inline HybridNativeCell<s16> keyboard_button_row() { auto* s = state::menu_screen_slot(30u); return { s ? &s->cursor : nullptr, addr::keyboard_button_row }; }
inline HybridNativeCell<u16> calendar_mode() { auto* s = state::menu_screen_slot(30u); return { s ? &s->moving : nullptr, addr::calendar_mode }; }
inline HybridNativeGuestPtrCell keyboard_page_rows() { auto* s = state::menu_screen_slot(30u); return { s ? &s->rows.addr : nullptr, addr::keyboard_page_rows }; }
inline HybridNativeBitCastCell<s32, u32> superstar_editor_screen_record() { auto* s = state::menu_screen_slot(31u); return { s ? &s->page_entry.addr : nullptr, addr::superstar_editor_screen_record }; }
inline HybridNativeCell<s16> superstar_editor_screen_cursor() { auto* s = state::menu_screen_slot(31u); return { s ? &s->cursor : nullptr, addr::superstar_editor_screen_cursor }; }
inline HybridNativeCell<u16> select_cursor_pick() { auto* s = state::menu_screen_slot(31u); return { s ? &s->moving : nullptr, addr::select_cursor_pick }; }
inline HybridNativeGuestPtrCell superstar_editor_screen_rows() { auto* s = state::menu_screen_slot(31u); return { s ? &s->rows.addr : nullptr, addr::superstar_editor_screen_rows }; }
inline HybridNativeBitCastCell<s32, u32> profile_page_screen() { auto* s = state::menu_screen_slot(32u); return { s ? &s->page_entry.addr : nullptr, addr::profile_page_screen }; }
inline HybridNativeCell<s16> profile_page_cursor() { auto* s = state::menu_screen_slot(32u); return { s ? &s->cursor : nullptr, addr::profile_page_cursor }; }
inline HybridNativeGuestPtrCell profile_page_rows() { auto* s = state::menu_screen_slot(32u); return { s ? &s->rows.addr : nullptr, addr::profile_page_rows }; }
inline HybridNativeBitCastCell<s32, u32> parts_page_screen_record() { auto* s = state::menu_screen_slot(33u); return { s ? &s->page_entry.addr : nullptr, addr::parts_page_screen_record }; }
inline HybridNativeCell<s16> parts_page_cursor_row() { auto* s = state::menu_screen_slot(33u); return { s ? &s->cursor : nullptr, addr::parts_page_cursor_row }; }
inline HybridNativeGuestPtrCell part_page_rows() { auto* s = state::menu_screen_slot(33u); return { s ? &s->rows.addr : nullptr, addr::part_page_rows }; }
inline HybridNativeBitCastCell<s32, u32> moves_page_screen_record() { auto* s = state::menu_screen_slot(34u); return { s ? &s->page_entry.addr : nullptr, addr::moves_page_screen_record }; }
inline HybridNativeCell<s16> moves_page_cursor() { auto* s = state::menu_screen_slot(34u); return { s ? &s->cursor : nullptr, addr::moves_page_cursor }; }
inline HybridNativeCell<u16> moves_page_move() { auto* s = state::menu_screen_slot(34u); return { s ? &s->moving : nullptr, addr::moves_page_move }; }
inline HybridNativeGuestPtrCell move_page_rows() { auto* s = state::menu_screen_slot(34u); return { s ? &s->rows.addr : nullptr, addr::move_page_rows }; }
inline HybridNativeBitCastCell<s32, u32> parameters_screen_record() { auto* s = state::menu_screen_slot(35u); return { s ? &s->page_entry.addr : nullptr, addr::parameters_screen_record }; }
inline HybridNativeCell<s16> parameters_screen_cursor() { auto* s = state::menu_screen_slot(35u); return { s ? &s->cursor : nullptr, addr::parameters_screen_cursor }; }
inline HybridNativeBitCastCell<s32, u32> parameters_page_rows() { auto* s = state::menu_screen_slot(35u); return { s ? &s->rows.addr : nullptr, addr::parameters_page_rows }; }
inline HybridNativeBitCastCell<s32, u32> move_choice_screen_record() { auto* s = state::menu_screen_slot(36u); return { s ? &s->page_entry.addr : nullptr, addr::move_choice_screen_record }; }
inline HybridNativeCell<s16> move_choice_screen_cursor() { auto* s = state::menu_screen_slot(36u); return { s ? &s->cursor : nullptr, addr::move_choice_screen_cursor }; }
inline HybridNativeBitCastCell<s32, u32> move_choice_screen_rows() { auto* s = state::menu_screen_slot(36u); return { s ? &s->rows.addr : nullptr, addr::move_choice_screen_rows }; }
inline HybridNativeCell<s32> sel_model_wait() { auto* s = state::menu_screen_slot(37u); return { s ? &s->draw_state_134 : nullptr, addr::sel_model_wait }; }
inline HybridNativeGuestPtrCell frame_overlay_rows() { auto* s = state::menu_screen_slot(38u); return { s ? &s->rows.addr : nullptr, addr::frame_overlay_rows }; }
inline HybridNativeBitCastCell<s32, u32> screen_39_rows() { auto* s = state::menu_screen_slot(39u); return { s ? &s->rows.addr : nullptr, addr::screen_39_rows }; }
inline HybridNativeBitCastCell<s16, u16> screen_40_kept_step() { auto* s = state::menu_screen_slot(40u); return { s ? &s->moving : nullptr, addr::screen_40_kept_step }; }
inline Cell<s16, CellMode::Native> screen_changed() { return Cell<s16, CellMode::Native>(&state::tier1().menu_flow.screen_changed); }
inline Ref<u8> screen_39_slots() { return *P<u8>(addr::screen_39_slots); }
inline Ref<s32> select_state() { return *P<s32>(addr::select_state); }
inline Cell<s32, CellMode::Native> match_winner() { return Cell<s32, CellMode::Native>(&state::tier1().menu_flow.match_winner); }
inline Ref<s32> measure_whole_cursor() { return *P<s32>(addr::measure_whole_cursor); }
inline Ref<s32> measure_tenths_cursor() { return *P<s32>(addr::measure_tenths_cursor); }
inline Cell<s32, CellMode::Native> keyboard_value() { return Cell<s32, CellMode::Native>(&state::tier1().menu_flow.keyboard_value); }
inline Cell<s32, CellMode::Native> measure_value() { return Cell<s32, CellMode::Native>(&state::tier1().menu_flow.measure_value); }
inline Ref<s16> select_label_pair_ids() { return *P<s16>(addr::select_label_pair_ids); }
inline Ref<s16> select_label_pair_values() { return *P<s16>(addr::select_label_pair_values); }
inline Ref<s16> select_label_pair_count() { return *P<s16>(addr::select_label_pair_count); }

// === Scene / Camera / Lighting: editor looks, scene actors, intro scene [0x8015B898 - 0x80162DE0] ===
//     editor looks and moves, results table stats, edited reigns, scene actor targets and animations, intro scene, entrant belt flags, match scene bits
inline Ref<P<void>> editor_looks() { return *P<P<void>>(addr::editor_looks); }
inline Ref<u16> button_layout_rows() { return *P<u16>(addr::button_layout_rows); }
inline Ref<s32> editor_moves() { return *P<s32>(addr::editor_moves); }
inline Ref<P<void>> match_type_settings() { return *P<P<void>>(addr::match_type_settings); }
inline Ref<s32> results_table_slot_stats() { return *P<s32>(addr::results_table_slot_stats); }
inline Ref<s32> results_table_slot_last_cell() { return *P<s32>(addr::results_table_slot_last_cell); }
inline Ref<s32> menu_sound() { return *P<s32>(addr::menu_sound); }
inline Cell<s32, CellMode::Native> select_current_team_first_pick() { return Cell<s32, CellMode::Native>(&state::tier1().menu_flow.select_current_team_first_pick); }
inline Ref<s16> edited_reign_record() { return *P<s16>(addr::edited_reign_record); }
inline Ref<s8> edited_reign_champion() { return *P<s8>(addr::edited_reign_champion); }
inline Ref<s8> edited_reign_partner() { return *P<s8>(addr::edited_reign_partner); }
inline Ref<u8> edited_reign_costume() { return *P<u8>(addr::edited_reign_costume); }
inline Ref<s8> edited_reign_partner_costume() { return *P<s8>(addr::edited_reign_partner_costume); }
inline Ref<u16> edited_reign_count() { return *P<u16>(addr::edited_reign_count); }
inline Ref<s32> widget_pool_2_records() { return *P<s32>(addr::widget_pool_2_records); }
inline Ref<s32> scene_actor_walk_targets() { return *P<s32>(addr::scene_actor_walk_targets); }
inline Ref<s32> intro_tick_count() { return *P<s32>(addr::intro_tick_count); }
inline Cell<s16, CellMode::Native> scene_stage() { return Cell<s16, CellMode::Native>(&state::tier1().intro_scene.scene_stage); }
inline Cell<s32, CellMode::Native> intro_skippable() { return Cell<s32, CellMode::Native>(&state::tier1().intro_scene.intro_skippable); }
inline Cell<s16, CellMode::Native> victory_scene_looks() { return Cell<s16, CellMode::Native>(&state::tier1().intro_scene.victory_scene_looks); }
inline Ref<s16> actor_stream_restart() { return *P<s16>(addr::actor_stream_restart); }
inline Ref<s32> intro_entry_end() { return *P<s32>(addr::intro_entry_end); }
inline Ref<s32> intro_layer_1() { return *P<s32>(addr::intro_layer_1); }
inline Cell<s32, CellMode::Native> intro_frame() { return Cell<s32, CellMode::Native>(&state::tier1().intro_scene.intro_frame); }
inline Ref<s16> scene_actor_animations() { return *P<s16>(addr::scene_actor_animations); }
inline Ref<s16> stage_pending() { return *P<s16>(addr::stage_pending); }
inline Ref<s32> intro_time() { return *P<s32>(addr::intro_time); }
inline Ref<s32> credits_start_time() { return *P<s32>(addr::credits_start_time); }
inline Cell<s32, CellMode::Native> intro_fade_level() { return Cell<s32, CellMode::Native>(&state::tier1().intro_scene.intro_fade_level); }
inline Ref<s32> intro_scene() { return *P<s32>(addr::intro_scene); }
inline Cell<s32, CellMode::Native> scene_display_list_bank() { return Cell<s32, CellMode::Native>(&state::tier1().intro_scene.scene_display_list_bank); }
inline Cell<s32, CellMode::Native> intro_start() { return Cell<s32, CellMode::Native>(&state::tier1().intro_scene.intro_start); }
inline Cell<s32, CellMode::Native> video_alpha() { return Cell<s32, CellMode::Native>(&state::tier1().intro_scene.video_alpha); }
inline Cell<s16, CellMode::Native> built_stage() { return Cell<s16, CellMode::Native>(&state::tier1().intro_scene.built_stage); }
inline Ref<s32> scene_overlay_list_cursor() { return *P<s32>(addr::scene_overlay_list_cursor); }
inline Ref<s32> intro_animated_scene() { return *P<s32>(addr::intro_animated_scene); }
inline Ref<s32> intro_entry_frames() { return *P<s32>(addr::intro_entry_frames); }
inline Ref<s32> video_frame_file() { return *P<s32>(addr::video_frame_file); }
inline Ref<s32> video_next_file() { return *P<s32>(addr::video_next_file); }
inline Ref<s32> entrant_belt_flags() { return *P<s32>(addr::entrant_belt_flags); }
inline Ref<s32> entrant_belt_flags_2() { return *P<s32>(addr::entrant_belt_flags_2); }
inline Ref<s32> entrant_belt_flags_3() { return *P<s32>(addr::entrant_belt_flags_3); }
inline Ref<s16> built_stage_cage() { return *P<s16>(addr::built_stage_cage); }
inline Ref<s32> intro_fade_rate() { return *P<s32>(addr::intro_fade_rate); }
inline Ref<s16> scene_actor_frames_left() { return *P<s16>(addr::scene_actor_frames_left); }
inline Ref<s32> scene_overlay_display_lists() { return *P<s32>(addr::scene_overlay_display_lists); }
inline Ref<s32> widget_pool_3_records() { return *P<s32>(addr::widget_pool_3_records); }
inline Ref<s32> widget_pool_4_records() { return *P<s32>(addr::widget_pool_4_records); }
inline Cell<s8, CellMode::Native> ai_remembered_attack_kind() { return Cell<s8, CellMode::Native>(&state::tier1().wave5_ovl.ai_remembered_attack_kind); }
inline Cell<s32, CellMode::Native> scene_word() { return Cell<s32, CellMode::Native>(&state::tier1().match_progress.scene_word); }
inline Ref<u8> match_scene_bits() { return *P<u8>(addr::match_scene_bits); }
inline Cell<s32, CellMode::Native> match_winner_slot() { return Cell<s32, CellMode::Native>(&state::tier1().match_runtime.match_winner_slot); }
inline Ref<s32> match_setup_file_buffer() { return *P<s32>(addr::match_setup_file_buffer); }
inline Ref<s32> widget_pool_3_display_lists() { return *P<s32>(addr::widget_pool_3_display_lists); }

// === Arena & Models: match objects, ladder, player HUD slots [0x801667C0 - 0x8016BB84] ===
//     match objects by id, positions and angles, ladder object, record buffer, match start flags, current AI wrestler and target, player HUD slots
inline Ref<s32> match_objects_by_id_base() { return *P<s32>(addr::match_objects_by_id_base); }
inline Ref<s32> match_object_x_by_target() { return *P<s32>(addr::match_object_x_by_target); }
inline HybridNativeCell<s32> match_object_0_kind() { return { &state::tier2().match_objects[0].kind, addr::match_object_0_kind }; }
inline HybridNativeCell<s32> match_object_0_climber_side_0() { return { &state::tier2().match_objects[0].climber_side_0, addr::match_object_0_climber_side_0 }; }
inline HybridNativeCell<u16> match_object_flags_list() { return { &state::tier2().match_objects[0].flags, addr::match_object_flags_list }; }
inline HybridNativeBitCastCell<s32, f32> match_object_positions() { return { &state::tier2().match_objects[0].x, addr::match_object_positions }; }
inline HybridNativeCell<s32> match_object_3() { return { &state::tier2().match_objects[3].holder, addr::match_object_3 }; }
inline HybridNativeCell<s32> match_object_3_kind() { return { &state::tier2().match_objects[3].kind, addr::match_object_3_kind }; }
inline HybridNativeCell<f32> match_object_3_y() { return { &state::tier2().match_objects[3].y, addr::match_object_3_y }; }
inline HybridNativeCell<s32> match_object_3_angle_50() { return { &state::tier2().match_objects[3].angle_50, addr::match_object_3_angle_50 }; }
inline HybridNativeCell<s32> match_object_3_angle_54() { return { &state::tier2().match_objects[3].angle_54, addr::match_object_3_angle_54 }; }
inline HybridNativeCell<s32> match_object_3_angle_58() { return { &state::tier2().match_objects[3].angle_58, addr::match_object_3_angle_58 }; }
inline HybridNativeCell<s32> ladder_match_object() { return { &state::tier2().match_objects[6].holder, addr::ladder_match_object }; }
inline HybridNativeCell<s32> ladder_object_kind() { return { &state::tier2().match_objects[6].kind, addr::ladder_object_kind }; }
inline HybridNativeCell<s32> ladder_object_held_by() { return { &state::tier2().match_objects[6].held_by, addr::ladder_object_held_by }; }
inline HybridNativeCell<s32> ladder_object_tip_count() { return { &state::tier2().match_objects[6].tip_count, addr::ladder_object_tip_count }; }
inline HybridNativeCell<u16> ladder_object_flags() { return { &state::tier2().match_objects[6].flags, addr::ladder_object_flags }; }
inline HybridNativeCell<f32> ladder_object_x() { return { &state::tier2().match_objects[6].x, addr::ladder_object_x }; }
inline HybridNativeCell<f32> ladder_object_y() { return { &state::tier2().match_objects[6].y, addr::ladder_object_y }; }
inline HybridNativeCell<f32> ladder_object_z() { return { &state::tier2().match_objects[6].z, addr::ladder_object_z }; }
inline HybridNativeCell<s32> ladder_object_angle_50() { return { &state::tier2().match_objects[6].angle_50, addr::ladder_object_angle_50 }; }
inline HybridNativeCell<s32> ladder_object_angle_54() { return { &state::tier2().match_objects[6].angle_54, addr::ladder_object_angle_54 }; }
inline HybridNativeCell<s32> ladder_object_angle_58() { return { &state::tier2().match_objects[6].angle_58, addr::ladder_object_angle_58 }; }
inline HybridNativeCell<s32> ladder_object_angle_5c() { return { &state::tier2().match_objects[6].angle_5c, addr::ladder_object_angle_5c }; }
inline Cell<s32, CellMode::Native> match_start_venue() { return Cell<s32, CellMode::Native>(&state::tier1().wave5_ovl.match_start_venue); }
inline Cell<s32, CellMode::Native> record_buffer() { return Cell<s32, CellMode::Native>(&state::tier1().wave5_ovl.record_buffer); }
inline Cell<s32, CellMode::Native> match_previous_area() { return Cell<s32, CellMode::Native>(&state::tier1().wave5_ovl.match_previous_area); }
inline Cell<s32, CellMode::Native> match_big_block() { return Cell<s32, CellMode::Native>(&state::tier1().wave5_ovl.match_big_block); }
inline Cell<s8, CellMode::Native> ai_difficulty_index() { return Cell<s8, CellMode::Native>(&state::tier1().wave5_ovl.ai_difficulty_index); }
inline Ref<s32> taking_part_count() { return *P<s32>(addr::taking_part_count); }
inline Cell<u8, CellMode::Native> match_start_flags() { return native_cell(&state::tier1().match_progress.match_start_flags); }
inline Cell<u8, CellMode::Native> match_fade_flags() { return native_cell(&state::tier1().match_progress.match_fade_flags); }
inline Cell<u16, CellMode::Native> match_lock_bits() { return native_cell(&state::tier1().match_progress.match_lock_bits); }
inline Cell<s32, CellMode::Native> ai_partner() { return Cell<s32, CellMode::Native>(&state::tier1().wave5_ovl.ai_partner); }
inline Ref<P<void>> ai_other_man() { return *P<P<void>>(addr::ai_other_man); }
inline Ref<P<void>> ai_wrestler_now() { return *P<P<void>>(addr::ai_wrestler_now); }
inline Cell<s32, CellMode::Native> first_wrestler() { return Cell<s32, CellMode::Native>(&state::tier1().wave5_ovl.first_wrestler); }
inline Ref<u8> backstage_intact_bits() { return *P<u8>(addr::backstage_intact_bits); }
inline Ref<P<void>> ai_partner_now() { return *P<P<void>>(addr::ai_partner_now); }
inline Ref<s32> match_minutes() { return *P<s32>(addr::match_minutes); }
inline Ref<s16> match_minutes_low_half() { return *P<s16>(addr::match_minutes_low_half); }
inline Ref<s32> match_seconds() { return *P<s32>(addr::match_seconds); }
inline Ref<s16> match_seconds_low_half() { return *P<s16>(addr::match_seconds_low_half); }
inline Ref<s8> ai_chance_index() { return *P<s8>(addr::ai_chance_index); }
inline Ref<f32> ai_target_x() { return *P<f32>(addr::ai_target_x); }
inline Ref<f32> ai_target_y() { return *P<f32>(addr::ai_target_y); }
inline Ref<f32> ai_target_z() { return *P<f32>(addr::ai_target_z); }
inline Ref<s8> ai_personality_2() { return *P<s8>(addr::ai_personality_2); }
inline Ref<s8> ai_personality() { return *P<s8>(addr::ai_personality); }
inline Ref<s8> ai_mash_level() { return *P<s8>(addr::ai_mash_level); }
inline Ref<s8> player_hud_slots() { return *P<s8>(addr::player_hud_slots); }
inline Ref<s8> player_hud_special_blink() { return *P<s8>(addr::player_hud_special_blink); }
inline Ref<u8> player_hud_slot_pulse() { return *P<u8>(addr::player_hud_slot_pulse); }
inline Ref<s8> player_hud_spirit_flash() { return *P<s8>(addr::player_hud_spirit_flash); }
inline Ref<s16> hud_shown_spirit() { return *P<s16>(addr::hud_shown_spirit); }
inline Ref<s16> hud_slot_special_time() { return *P<s16>(addr::hud_slot_special_time); }
inline Ref<s32> player_hud_panel_x() { return *P<s32>(addr::player_hud_panel_x); }
inline Ref<s8> player_hud_slot_1() { return *P<s8>(addr::player_hud_slot_1); }
inline Ref<s8> player_hud_slot_2() { return *P<s8>(addr::player_hud_slot_2); }
inline Ref<s8> player_hud_slot_3() { return *P<s8>(addr::player_hud_slot_3); }
inline Ref<s32> player_hud_panel_bones() { return *P<s32>(addr::player_hud_panel_bones); }
inline Ref<P<s32>> player_hud_panel_draw_objects() { return *P<P<s32>>(addr::player_hud_panel_draw_objects); }

// === Front-End / Menus: widgets, fonts, scroll lists [0x8016CA20 - 0x8016DA2C] ===
//     widget pools and root, picture cache, small font glyphs, menu picture handles, scroll list, edit camera history, edit pad repeat
inline Ref<s32> widget_pool_0() { return *P<s32>(addr::widget_pool_0); }
inline Ref<s32> widget_double_pool() { return *P<s32>(addr::widget_double_pool); }
inline Ref<s32> widget_pool_2() { return *P<s32>(addr::widget_pool_2); }
inline Ref<s32> widget_pool_3() { return *P<s32>(addr::widget_pool_3); }
inline Ref<s32> widget_pool_4() { return *P<s32>(addr::widget_pool_4); }
inline Ref<u8> widget_pool_half() { return *P<u8>(addr::widget_pool_half); }
inline Ref<s32> widget_base_matrix() { return *P<s32>(addr::widget_base_matrix); }
inline Ref<s32> widget_root_sprite() { return *P<s32>(addr::widget_root_sprite); }
inline Ref<s32> menu_widget_root_bone() { return *P<s32>(addr::menu_widget_root_bone); }
inline Ref<s32> widget_root_vertices() { return *P<s32>(addr::widget_root_vertices); }
inline Ref<s32> widget_root_display_list() { return *P<s32>(addr::widget_root_display_list); }
inline Ref<s8> widget_root_mode() { return *P<s8>(addr::widget_root_mode); }
inline Ref<s8> widget_root_made() { return *P<s8>(addr::widget_root_made); }
inline Ref<s8> widget_root_vertex_count() { return *P<s8>(addr::widget_root_vertex_count); }
inline Ref<s32> widget_root_matrix() { return *P<s32>(addr::widget_root_matrix); }
inline Ref<f32> widget_root_x() { return *P<f32>(addr::widget_root_x); }
inline Ref<f32> widget_root_y() { return *P<f32>(addr::widget_root_y); }
inline Ref<s32> widget_root_angle() { return *P<s32>(addr::widget_root_angle); }
inline Ref<f32> widget_root_scale_x() { return *P<f32>(addr::widget_root_scale_x); }
inline Ref<f32> widget_root_scale_y() { return *P<f32>(addr::widget_root_scale_y); }
inline Ref<s8> widget_close_limit() { return *P<s8>(addr::widget_close_limit); }
inline Ref<s32> menu_widget_pool3_pictures() { return *P<s32>(addr::menu_widget_pool3_pictures); }
inline Ref<s32> widget_picture_cache() { return *P<s32>(addr::widget_picture_cache); }
inline Ref<s32> widget_picture_cache_picture() { return *P<s32>(addr::widget_picture_cache_picture); }
inline Cell<s32, CellMode::Native> intro_entry_now() { return Cell<s32, CellMode::Native>(&state::tier1().wave5_ovl.intro_entry_now); }
inline Ref<s32> small_font_glyph_margins() { return *P<s32>(addr::small_font_glyph_margins); }
inline Ref<s32> small_font_glyph_second_margins() { return *P<s32>(addr::small_font_glyph_second_margins); }
inline Ref<s32> big_font_glyph_margins() { return *P<s32>(addr::big_font_glyph_margins); }
inline Ref<s32> big_font_glyph_second_margins() { return *P<s32>(addr::big_font_glyph_second_margins); }
inline Ref<s32> hud_player_picture_copies() { return *P<s32>(addr::hud_player_picture_copies); }
inline Ref<P<s32>> player_hud_picture_palettes() { return *P<P<s32>>(addr::player_hud_picture_palettes); }
inline Ref<s32> small_font_glyph_blocks() { return *P<s32>(addr::small_font_glyph_blocks); }
inline Ref<s32> small_font_palette() { return *P<s32>(addr::small_font_palette); }
inline Ref<s32> big_font_glyph_blocks() { return *P<s32>(addr::big_font_glyph_blocks); }
inline Ref<s32> player_hud_panel_parts() { return *P<s32>(addr::player_hud_panel_parts); }
inline Cell<s32, CellMode::Native> big_font_palette() { return Cell<s32, CellMode::Native>(&state::tier1().wave5_ovl.big_font_palette); }
inline Ref<s32> menu_picture_handle_0() { return *P<s32>(addr::menu_picture_handle_0); }
inline Ref<s32> menu_picture_handle_1() { return *P<s32>(addr::menu_picture_handle_1); }
inline Ref<s32> menu_picture_handle_2() { return *P<s32>(addr::menu_picture_handle_2); }
inline Ref<s32> menu_picture_handle_3() { return *P<s32>(addr::menu_picture_handle_3); }
inline Ref<s32> menu_picture_handle_4() { return *P<s32>(addr::menu_picture_handle_4); }
inline Ref<s32> menu_picture_handle_5() { return *P<s32>(addr::menu_picture_handle_5); }
inline Ref<s32> menu_picture_handle_6() { return *P<s32>(addr::menu_picture_handle_6); }
inline Ref<s32> menu_picture_handle_7() { return *P<s32>(addr::menu_picture_handle_7); }
inline Ref<s32> menu_picture_handle_8() { return *P<s32>(addr::menu_picture_handle_8); }
inline Ref<s32> menu_picture_handle_9() { return *P<s32>(addr::menu_picture_handle_9); }
inline Ref<s32> menu_picture_handle_10() { return *P<s32>(addr::menu_picture_handle_10); }
inline Ref<s32> menu_picture_handle_11() { return *P<s32>(addr::menu_picture_handle_11); }
inline Ref<s32> scroll_list_items() { return *P<s32>(addr::scroll_list_items); }
inline Ref<s32> scroll_list_rows() { return *P<s32>(addr::scroll_list_rows); }
inline Ref<s32> scroll_list_x() { return *P<s32>(addr::scroll_list_x); }
inline Ref<s32> scroll_list_y() { return *P<s32>(addr::scroll_list_y); }
inline Ref<s32> scroll_list_start_cursor() { return *P<s32>(addr::scroll_list_start_cursor); }
inline Ref<s32> scroll_list_bar_x() { return *P<s32>(addr::scroll_list_bar_x); }
inline Ref<s32> scroll_list_bar_y() { return *P<s32>(addr::scroll_list_bar_y); }
inline Ref<s32> scroll_list_bar_width() { return *P<s32>(addr::scroll_list_bar_width); }
inline Ref<s32> scroll_list_bar_track_length() { return *P<s32>(addr::scroll_list_bar_track_length); }
inline Ref<s32> scroll_list_row_builder_arg() { return *P<s32>(addr::scroll_list_row_builder_arg); }
inline Ref<s32> scroll_list_row_builder() { return *P<s32>(addr::scroll_list_row_builder); }
inline Ref<s32> scroll_list_cursor() { return *P<s32>(addr::scroll_list_cursor); }
inline Ref<s32> scroll_list_top() { return *P<s32>(addr::scroll_list_top); }
inline Ref<s32> scroll_list_bottom() { return *P<s32>(addr::scroll_list_bottom); }
inline Ref<s32> scroll_list_ring_offset() { return *P<s32>(addr::scroll_list_ring_offset); }
inline Cell<s32, CellMode::Native> scroll_list_repeat_delay() { return Cell<s32, CellMode::Native>(&state::tier1().wave5_ovl.scroll_list_repeat_delay); }
inline Cell<s8, CellMode::Native> scroll_list_overflows() { return Cell<s8, CellMode::Native>(&state::tier1().wave5_ovl.scroll_list_overflows); }
inline Ref<u8> scroll_list_row_locks() { return *P<u8>(addr::scroll_list_row_locks); }
inline Ref<s32> edit_view_camera() { return *P<s32>(addr::edit_view_camera); }
inline Ref<s8> edit_camera_mode() { return *P<s8>(addr::edit_camera_mode); }
inline Ref<f32> edit_camera_blend() { return *P<f32>(addr::edit_camera_blend); }
inline Ref<f32> edit_camera_history() { return *P<f32>(addr::edit_camera_history); }
inline Ref<f32> edit_camera_history_0_eye_y() { return *P<f32>(addr::edit_camera_history_0_eye_y); }
inline Ref<f32> edit_camera_history_0_eye_z() { return *P<f32>(addr::edit_camera_history_0_eye_z); }
inline Ref<f32> edit_camera_history_0_at_x() { return *P<f32>(addr::edit_camera_history_0_at_x); }
inline Ref<f32> edit_camera_history_0_at_y() { return *P<f32>(addr::edit_camera_history_0_at_y); }
inline Ref<f32> edit_camera_history_0_at_z() { return *P<f32>(addr::edit_camera_history_0_at_z); }
inline Ref<s32> edit_camera_history_1() { return *P<s32>(addr::edit_camera_history_1); }
inline Ref<s32> edit_camera_history_2() { return *P<s32>(addr::edit_camera_history_2); }
inline Cell<f32, CellMode::Native> edit_camera_turn() { return Cell<f32, CellMode::Native>(&state::tier1().wave5_ovl.edit_camera_turn); }
inline Cell<f32, CellMode::Native> edit_camera_distance() { return Cell<f32, CellMode::Native>(&state::tier1().wave5_ovl.edit_camera_distance); }
inline Ref<s32> edit_pad_slow_repeat_counts() { return *P<s32>(addr::edit_pad_slow_repeat_counts); }
inline Ref<s32> edit_pad_repeat_counts() { return *P<s32>(addr::edit_pad_repeat_counts); }
inline Ref<P<void>> ally_result_superstar() { return *P<P<void>>(addr::ally_result_superstar); }
inline Cell<s32, CellMode::Native> select_mode() { return Cell<s32, CellMode::Native>(&state::tier1().wave5_ovl.select_mode); }
inline Cell<u8, CellMode::Native> editor_view_only() { return Cell<u8, CellMode::Native>(&state::tier1().wave5_ovl.editor_view_only); }
inline Ref<P<void>> ally_result_costume() { return *P<P<void>>(addr::ally_result_costume); }
inline Cell<s8, CellMode::Native> page_streaks_off() { return Cell<s8, CellMode::Native>(&state::tier1().wave5_ovl.page_streaks_off); }
inline Ref<s32> select_saved_preview_looks() { return *P<s32>(addr::select_saved_preview_looks); }
inline Ref<s32> select_saved_preview_looks_end() { return *P<s32>(addr::select_saved_preview_looks_end); }
inline Ref<s32> move_category() { return *P<s32>(addr::move_category); }
inline Cell<s32, CellMode::Native> page_input_delay() { return Cell<s32, CellMode::Native>(&state::tier1().wave5_ovl.page_input_delay); }

// === HUD: player HUD assets [0x8016DE70 - 0x8017C810] ===
//     palette choice, special quads, mark / special / danger parts, markers, name plates, number bones, count digits
inline Ref<s8> player_hud_palette_choice() { return *P<s8>(addr::player_hud_palette_choice); }
inline Ref<s32> hud_special_quad_bones() { return *P<s32>(addr::hud_special_quad_bones); }
inline Ref<P<s32>> hud_special_quad_object() { return *P<P<s32>>(addr::hud_special_quad_object); }
inline Ref<s32> player_hud_mark_parts() { return *P<s32>(addr::player_hud_mark_parts); }
inline Ref<s32> player_hud_special_parts() { return *P<s32>(addr::player_hud_special_parts); }
inline Ref<s32> player_hud_danger_parts() { return *P<s32>(addr::player_hud_danger_parts); }
inline Ref<s32> hud_panel_picture_pairs() { return *P<s32>(addr::hud_panel_picture_pairs); }
inline Ref<s32> hud_panel_picture_pairs_1() { return *P<s32>(addr::hud_panel_picture_pairs_1); }
inline Ref<s32> hud_panel_picture_pairs_2() { return *P<s32>(addr::hud_panel_picture_pairs_2); }
inline Ref<s32> player_hud_icon_bones() { return *P<s32>(addr::player_hud_icon_bones); }
inline Ref<P<s32>> player_hud_marker_objects() { return *P<P<s32>>(addr::player_hud_marker_objects); }
inline Ref<s32> hud_player_quad3_parts() { return *P<s32>(addr::hud_player_quad3_parts); }
inline Ref<s32> player_hud_spirit_bar_bones() { return *P<s32>(addr::player_hud_spirit_bar_bones); }
inline Ref<P<s32>> player_hud_spirit_bar_draw_objects() { return *P<P<s32>>(addr::player_hud_spirit_bar_draw_objects); }
inline Ref<s32> player_hud_spirit_bar_parts() { return *P<s32>(addr::player_hud_spirit_bar_parts); }
inline Ref<s32> rumble_name_plate_pictures() { return *P<s32>(addr::rumble_name_plate_pictures); }
inline Ref<s32> rumble_name_plate_palettes() { return *P<s32>(addr::rumble_name_plate_palettes); }
inline Ref<s32> player_hud_name_plate_bones() { return *P<s32>(addr::player_hud_name_plate_bones); }
inline Ref<P<s32>> player_hud_name_plate_draw_objects() { return *P<P<s32>>(addr::player_hud_name_plate_draw_objects); }
inline Ref<s32> player_hud_name_plate_parts() { return *P<s32>(addr::player_hud_name_plate_parts); }
inline Ref<s32> player_hud_number_bones() { return *P<s32>(addr::player_hud_number_bones); }
inline Ref<P<s32>> hud_number_draw_objects() { return *P<P<s32>>(addr::hud_number_draw_objects); }
inline Ref<s32> player_hud_number_bone_1() { return *P<s32>(addr::player_hud_number_bone_1); }
inline Ref<s32> player_hud_number_bone_1_draw_object() { return *P<s32>(addr::player_hud_number_bone_1_draw_object); }
inline Ref<s32> player_hud_number_bone_2() { return *P<s32>(addr::player_hud_number_bone_2); }
inline Ref<s8> rw_rumble_count_digits() { return *P<s8>(addr::rw_rumble_count_digits); }

// === Per-Slot Tables: placement, input and AI lists [0x8017C870 - 0x8017E6F0] ===
//     slot places, move tallies, falls, grapple steer, mash counts, AI move lists, slot input and control history
inline Ref<f32> slot_place_x() { return *P<f32>(addr::slot_place_x); }
inline Ref<f32> slot_place_y() { return *P<f32>(addr::slot_place_y); }
inline Ref<f32> slot_place_z() { return *P<f32>(addr::slot_place_z); }
inline Ref<s32> slot_place_angle() { return *P<s32>(addr::slot_place_angle); }
inline Ref<f32> slot_1_place_x() { return *P<f32>(addr::slot_1_place_x); }
inline Ref<f32> slot_1_place_y() { return *P<f32>(addr::slot_1_place_y); }
inline Ref<f32> slot_1_place_z() { return *P<f32>(addr::slot_1_place_z); }
inline Ref<s32> move_tallies() { return *P<s32>(addr::move_tallies); }
inline Ref<s32> pin_hold_damage_timer() { return *P<s32>(addr::pin_hold_damage_timer); }
inline Ref<s32> slot_falls() { return *P<s32>(addr::slot_falls); }
inline Ref<s32> e3_timers() { return *P<s32>(addr::e3_timers); }
inline Ref<s32> grapple_steer_records() { return *P<s32>(addr::grapple_steer_records); }
inline Ref<s32> grapple_steer_offset_y() { return *P<s32>(addr::grapple_steer_offset_y); }
inline Ref<f32> grapple_steer_offset_z() { return *P<f32>(addr::grapple_steer_offset_z); }
inline Ref<s32> grapple_steer_angle() { return *P<s32>(addr::grapple_steer_angle); }
inline Ref<u16> slot_last_anim_file() { return *P<u16>(addr::slot_last_anim_file); }
inline Ref<s32> slot_look_angles() { return *P<s32>(addr::slot_look_angles); }
inline Ref<s32> slot_animation_start_kind() { return *P<s32>(addr::slot_animation_start_kind); }
inline Ref<s32> mash_presses() { return *P<s32>(addr::mash_presses); }
inline Ref<s32> mash_counts() { return *P<s32>(addr::mash_counts); }
inline Ref<s32> mash_steps_since() { return *P<s32>(addr::mash_steps_since); }
inline Ref<s16> reversal_counts() { return *P<s16>(addr::reversal_counts); }
inline Ref<u16> reversal_button_bits() { return *P<u16>(addr::reversal_button_bits); }
inline Ref<s32> held_damage_step_count() { return *P<s32>(addr::held_damage_step_count); }
inline Ref<s16> ai_move_list_counts() { return *P<s16>(addr::ai_move_list_counts); }
inline Ref<s16> ai_move_list_b_count() { return *P<s16>(addr::ai_move_list_b_count); }
inline Ref<s16> ai_move_list_c_count() { return *P<s16>(addr::ai_move_list_c_count); }
inline Ref<s16> ai_move_list_d_count() { return *P<s16>(addr::ai_move_list_d_count); }
inline Ref<s16> ai_move_list_e_count() { return *P<s16>(addr::ai_move_list_e_count); }
inline Ref<s16> ai_move_list_f_count() { return *P<s16>(addr::ai_move_list_f_count); }
inline HybridNativeBitCastCell<s16, u16> control_history_held_1() { auto* c = state::control_history_slot(0u); return {c ? &c->held_ring[1] : nullptr, addr::control_history_held_1}; }
inline HybridNativeBitCastCell<s16, u16> control_history_pressed_1() { auto* c = state::control_history_slot(0u); return {c ? &c->pressed_ring[1] : nullptr, addr::control_history_pressed_1}; }
inline HybridNativeCell<u16> control_history_held() { auto* c = state::control_history_slot(0u); return {c ? &c->held : nullptr, addr::control_history_held}; }
inline HybridNativeCell<u16> control_history_pressed() { auto* c = state::control_history_slot(0u); return {c ? &c->pressed : nullptr, addr::control_history_pressed}; }
inline HybridNativeCell<s16> slot_input_stick_x() { auto* c = state::control_history_slot(0u); return {c ? &c->input_stick_x : nullptr, addr::slot_input_stick_x}; }
inline HybridNativeCell<s16> slot_input_stick_y() { auto* c = state::control_history_slot(0u); return {c ? &c->input_stick_y : nullptr, addr::slot_input_stick_y}; }
inline HybridNativeCell<s8> control_history_taunt() { auto* c = state::control_history_slot(0u); return {c ? &c->taunt : nullptr, addr::control_history_taunt}; }
inline HybridNativeBitCastCell<u16, s16> control_history_held_recent() { auto* c = state::control_history_slot(0u); return {c ? &c->stick_x : nullptr, addr::control_history_held_recent}; }
inline HybridNativeBitCastCell<u16, s16> control_history_pressed_recent() { auto* c = state::control_history_slot(0u); return {c ? &c->stick_y : nullptr, addr::control_history_pressed_recent}; }
inline HybridNativeCell<u16> control_history_held_previous() { auto* c = state::control_history_slot(0u); return {c ? &c->w36 : nullptr, addr::control_history_held_previous}; }
inline Ref<s32> area_change_slot_order() { return *P<s32>(addr::area_change_slot_order); }
inline Ref<s16> match_slot_model_costumes() { return *P<s16>(addr::match_slot_model_costumes); }
inline Ref<s32> ai_move_list_c() { return *P<s32>(addr::ai_move_list_c); }
inline Ref<s32> ai_move_list_f() { return *P<s32>(addr::ai_move_list_f); }

// === AI & Wrestler Records [0x8017E902 - 0x80188330] ===
//     AI record fields and the wrestler record array (state, flags, timers, position, animation), state histories, AI move lists
inline HybridNativeCell<u8> ai_record_0_stick_x() { auto* r = state::ai_record_at(addr::ai_records); return { r ? &r->gap_012[0] : nullptr, addr::ai_record_0_stick_x }; }
inline HybridNativeCell<s32> wrestler_0_partner_slot() { auto* w = state::wrestler_slot(0u); return { w ? &w->partner_slot : nullptr, addr::wrestler_0_partner_slot }; }
inline HybridNativeCell<s32> wrestler_target_slot() { auto* w = state::wrestler_slot(0u); return { w ? &w->target_slot : nullptr, addr::wrestler_target_slot }; }
inline HybridNativeCell<s32> wrestler_0_team_mate_slot() { auto* w = state::wrestler_slot(0u); return { w ? &w->partner_slot_c : nullptr, addr::wrestler_0_team_mate_slot }; }
inline HybridNativeCell<s32> wrestler_states() { auto* w = state::wrestler_slot(0u); return { w ? &w->state : nullptr, addr::wrestler_states }; }
inline HybridNativeCell<s32> wrestler_0_team_partner_slot() { auto* w = state::wrestler_slot(0u); return { w ? &w->team_partner_slot : nullptr, addr::wrestler_0_team_partner_slot }; }
inline HybridNativeCell<s32> wrestler_0_team_man_slot() { auto* w = state::wrestler_slot(0u); return { w ? &w->team_man_slot : nullptr, addr::wrestler_0_team_man_slot }; }
inline HybridNativeCell<s32> wrestler_0_move_tally_index() { auto* w = state::wrestler_slot(0u); return { w ? &w->move_tally_index : nullptr, addr::wrestler_0_move_tally_index }; }
inline HybridNativeCell<u16> wrestler_flags_80() { auto* w = state::wrestler_slot(0u); return { w ? &w->flags_80 : nullptr, addr::wrestler_flags_80 }; }
inline HybridNativeCell<u16> wrestler_0_area_bits() { auto* w = state::wrestler_slot(0u); return { w ? &w->area_bits : nullptr, addr::wrestler_0_area_bits }; }
inline HybridNativeCell<u16> wrestlers_0_state_counter() { auto* w = state::wrestler_slot(0u); return { w ? &w->state_counter : nullptr, addr::wrestlers_0_state_counter }; }
inline HybridNativeCell<u16> wrestler_0_run_flags() { auto* w = state::wrestler_slot(0u); return { w ? &w->run_flags : nullptr, addr::wrestler_0_run_flags }; }
inline HybridNativeCell<u16> wrestler_0_flags_88() { auto* w = state::wrestler_slot(0u); return { w ? &w->flags_88 : nullptr, addr::wrestler_0_flags_88 }; }
inline HybridNativeCell<u16> wrestler_0_flags_8a() { auto* w = state::wrestler_slot(0u); return { w ? &w->flags_8a : nullptr, addr::wrestler_0_flags_8a }; }
inline HybridNativeCell<u16> wrestler_0_flags_8c() { auto* w = state::wrestler_slot(0u); return { w ? &w->flags_8c : nullptr, addr::wrestler_0_flags_8c }; }
inline HybridNativeCell<u16> wrestler_match_flags() { auto* w = state::wrestler_slot(0u); return { w ? &w->match_flags : nullptr, addr::wrestler_match_flags }; }
inline HybridNativeCell<u16> wrestler_break_flags() { auto* w = state::wrestler_slot(0u); return { w ? &w->break_flags : nullptr, addr::wrestler_break_flags }; }
inline HybridNativeBitCastCell<s16, u16> wrestler_0_superstar() { auto* w = state::wrestler_slot(0u); return { w ? &w->superstar : nullptr, addr::wrestler_0_superstar }; }
inline HybridNativeBitCastCell<u16, s16> wrestler_0_down_timer() { auto* w = state::wrestler_slot(0u); return { w ? &w->down_timer : nullptr, addr::wrestler_0_down_timer }; }
inline HybridNativeCell<s16> wrestler_corner() { auto* w = state::wrestler_slot(0u); return { w ? &w->corner : nullptr, addr::wrestler_corner }; }
inline HybridNativeCell<u8> wrestler_control_flags() { auto* w = state::wrestler_slot(0u); return { w ? &w->control_flags : nullptr, addr::wrestler_control_flags }; }
inline HybridNativeCell<u8> rw_wrestler_0_posture() { auto* w = state::wrestler_slot(0u); return { w ? &w->posture : nullptr, addr::rw_wrestler_0_posture }; }
inline HybridNativeCell<u8> wrestlers_0_run_in_bits() { auto* w = state::wrestler_slot(0u); return { w ? &w->run_in_bits : nullptr, addr::wrestlers_0_run_in_bits }; }
inline HybridNativeCell<u8> wrestler_0_tag_flags() { auto* w = state::wrestler_slot(0u); return { w ? &w->tag_flags : nullptr, addr::wrestler_0_tag_flags }; }
inline HybridNativeCell<u8> wrestler_0_state_bits_f6() { auto* w = state::wrestler_slot(0u); return { w ? &w->state_bits_f6 : nullptr, addr::wrestler_0_state_bits_f6 }; }
inline HybridNativeCell<u8> wrestler_0_rumble_index() { auto* w = state::wrestler_slot(0u); return { w ? &w->rumble_index : nullptr, addr::wrestler_0_rumble_index }; }
inline HybridNativeBitCastCell<s8, u8> wrestler_0_team_entrant_end() { auto* w = state::wrestler_slot(0u); return { w ? &w->byte_f9 : nullptr, addr::wrestler_0_team_entrant_end }; }
inline HybridNativeBitCastCell<s32, f32> wrestler_0_x() { auto* w = state::wrestler_slot(0u); return { w ? &w->x : nullptr, addr::wrestler_0_x }; }
inline HybridNativeCell<f32> wrestler_0_y() { auto* w = state::wrestler_slot(0u); return { w ? &w->y : nullptr, addr::wrestler_0_y }; }
inline HybridNativeCell<s32> rw_wrestler_0_facing() { auto* w = state::wrestler_slot(0u); return { w ? &w->facing : nullptr, addr::rw_wrestler_0_facing }; }
inline HybridNativeBitCastCell<s32, f32> wrestler_0_body_points() { auto* w = state::wrestler_slot(0u); return { w ? &w->body_quad_x : nullptr, addr::wrestler_0_body_points }; }
inline HybridNativeCell<f32> wrestler_0_body_x() { auto* w = state::wrestler_slot(0u); return { w ? &w->body_pts[0] : nullptr, addr::wrestler_0_body_x }; }
inline HybridNativeCell<f32> wrestler_0_body_y() { auto* w = state::wrestler_slot(0u); return { w ? &w->body_pts[1] : nullptr, addr::wrestler_0_body_y }; }
inline HybridNativeCell<f32> wrestler_0_body_z() { auto* w = state::wrestler_slot(0u); return { w ? &w->body_pts[2] : nullptr, addr::wrestler_0_body_z }; }
inline HybridNativeBitCastCell<s32, f32> wrestler_0_body_part_health() { auto* w = state::wrestler_slot(0u); return { w ? &w->body_part_health[0] : nullptr, addr::wrestler_0_body_part_health }; }
inline HybridNativeCell<u8> wrestler_0_anim_restart() { auto* w = state::wrestler_slot(0u); return { w ? &w->anim_rec[5] : nullptr, addr::wrestler_0_anim_restart }; }
inline HybridNativeCell<u8> wrestler_0_anim_event_frame() { auto* w = state::wrestler_slot(0u); return { w ? &w->anim_rec[10] : nullptr, addr::wrestler_0_anim_event_frame }; }
inline HybridNativeCell<u8> wrestler_0_flag_window_start() { auto* w = state::wrestler_slot(0u); return { w ? &w->anim_rec[14] : nullptr, addr::wrestler_0_flag_window_start }; }
inline HybridNativeCell<u8> wrestler_0_flag_window_end() { auto* w = state::wrestler_slot(0u); return { w ? &w->anim_rec[15] : nullptr, addr::wrestler_0_flag_window_end }; }
inline HybridNativeCell<u8> wrestler_0_anim_mark_frame() { auto* w = state::wrestler_slot(0u); return { w ? &w->anim_rec[20] : nullptr, addr::wrestler_0_anim_mark_frame }; }
inline HybridNativeCell<s32> wrestler_0_move_tally() { auto* w = state::wrestler_slot(0u); return { w ? &w->move_tally : nullptr, addr::wrestler_0_move_tally }; }
inline Ref<s32> ai_move_list_e() { return *P<s32>(addr::ai_move_list_e); }
inline Ref<s16> match_memory_slot_superstars() { return *P<s16>(addr::match_memory_slot_superstars); }
inline Ref<s32> ai_slot_move_kind() { return *P<s32>(addr::ai_slot_move_kind); }
inline Ref<s32> wrestler_state_histories() { return *P<s32>(addr::wrestler_state_histories); }
inline Ref<s32> ai_move_list_d() { return *P<s32>(addr::ai_move_list_d); }
inline Ref<s16> ai_move_list_a() { return *P<s16>(addr::ai_move_list_a); }

// === Per-Slot Tables: match helpers [0x80188930 - 0x80194330] ===
//     AI move preferences, body part radii, pin count clocks, controllers in match, run headings, turnaround and ground grapple offsets
inline Ref<s8> ai_slot_prefers_move_kind() { return *P<s8>(addr::ai_slot_prefers_move_kind); }
inline Ref<s32> wrestler_body_part_radii() { return *P<s32>(addr::wrestler_body_part_radii); }
inline Ref<f32> body_part_radii_part_1() { return *P<f32>(addr::body_part_radii_part_1); }
inline Ref<f32> body_part_radii_part_3() { return *P<f32>(addr::body_part_radii_part_3); }
inline Ref<f32> body_part_radii_0_height() { return *P<f32>(addr::body_part_radii_0_height); }
inline Ref<s32> pin_count_clocks() { return *P<s32>(addr::pin_count_clocks); }
inline Ref<s32> pin_count_clock_seconds() { return *P<s32>(addr::pin_count_clock_seconds); }
inline Ref<s32> pin_count_clock_sub_steps() { return *P<s32>(addr::pin_count_clock_sub_steps); }
inline Ref<u16> match_slot_entrants() { return *P<u16>(addr::match_slot_entrants); }
inline Ref<s32> ai_move_list_b() { return *P<s32>(addr::ai_move_list_b); }
inline Ref<s32> slot_controllers_in_match() { return *P<s32>(addr::slot_controllers_in_match); }
inline Ref<s8> slot_controller_in_match_byte() { return *P<s8>(addr::slot_controller_in_match_byte); }
inline Ref<s32> ai_plan_history() { return *P<s32>(addr::ai_plan_history); }
inline Ref<s16> ai_plan_history_1() { return *P<s16>(addr::ai_plan_history_1); }
inline HybridNativeCell<u8> slot_clocks() { auto* sc = state::slot_clock_slot(0u); return {sc ? &sc->minutes : nullptr, addr::slot_clocks}; }
inline Ref<s32> slot_run_headings() { return *P<s32>(addr::slot_run_headings); }
inline Ref<s32> taunt_turn_angles() { return *P<s32>(addr::taunt_turn_angles); }
inline Ref<f32> hold_grapple_distances() { return *P<f32>(addr::hold_grapple_distances); }
inline Ref<u16> grapple_rope_walk_heading() { return *P<u16>(addr::grapple_rope_walk_heading); }
inline Ref<s32> grapple_reversal_target_slot() { return *P<s32>(addr::grapple_reversal_target_slot); }
inline Ref<s32> turnaround_partner_offset() { return *P<s32>(addr::turnaround_partner_offset); }
inline Ref<f32> turnaround_pair_distance() { return *P<f32>(addr::turnaround_pair_distance); }
inline Ref<s32> turnaround_turn_angle() { return *P<s32>(addr::turnaround_turn_angle); }
inline Ref<s32> ground_grapple_offset_records() { return *P<s32>(addr::ground_grapple_offset_records); }
inline Ref<s32> ground_grapple_offset_y() { return *P<s32>(addr::ground_grapple_offset_y); }
inline Ref<f32> ground_grapple_offset_z() { return *P<f32>(addr::ground_grapple_offset_z); }
inline Ref<s32> ground_grapple_turn_angle() { return *P<s32>(addr::ground_grapple_turn_angle); }
inline Ref<s32> rw_hit_stat_matrices() { return *P<s32>(addr::rw_hit_stat_matrices); }
inline Cell<s32, CellMode::Native> rw_wide_winner_bits() { return native_cell(&state::tier1().six_man.rw_wide_winner_bits); }

// === Arena & Models: heap, animation stream, model slots [0x80196000 - 0x804ECF0C] ===
//     heap base, animation stream, model slot matrices / parts / ids, hand mesh buffers, picture blocks, belt pools, shadows, model bones
inline Ref<s32> heap_base() { return *P<s32>(addr::heap_base); }
inline Ref<s32> heap_first_block_units() { return *P<s32>(addr::heap_first_block_units); }
inline Ref<s32> heap_first_block_tag() { return *P<s32>(addr::heap_first_block_tag); }
inline Ref<s8> anim_stream_buffer_index() { return *P<s8>(addr::anim_stream_buffer_index); }
inline Ref<s8> anim_stream_read_pending() { return *P<s8>(addr::anim_stream_read_pending); }
inline Ref<s16> animation_stream_file() { return *P<s16>(addr::animation_stream_file); }
inline Ref<s16> anim_stream_value_6() { return *P<s16>(addr::anim_stream_value_6); }
inline Ref<s32> anim_stream_buffer_a() { return *P<s32>(addr::anim_stream_buffer_a); }
inline Ref<s32> anim_stream_buffer_b() { return *P<s32>(addr::anim_stream_buffer_b); }
inline Ref<s32> anim_stream_read_pos() { return *P<s32>(addr::anim_stream_read_pos); }
inline Ref<s32> anim_stream_bytes_left() { return *P<s32>(addr::anim_stream_bytes_left); }
inline Ref<s32> model_slot_scale_matrix() { return *P<s32>(addr::model_slot_scale_matrix); }
inline Ref<s32> anim_stream_queues() { return *P<s32>(addr::anim_stream_queues); }
inline Ref<s32> anim_stream_queue_messages() { return *P<s32>(addr::anim_stream_queue_messages); }
inline Ref<s32> slot_rope_hold_ropes() { return *P<s32>(addr::slot_rope_hold_ropes); }
inline Ref<s32> slot_rope_hold_sides() { return *P<s32>(addr::slot_rope_hold_sides); }
inline Ref<u8> model_slot_body_class() { return *P<u8>(addr::model_slot_body_class); }
inline Ref<s16> model_slot_size() { return *P<s16>(addr::model_slot_size); }
inline Ref<s16> model_slot_body_type() { return *P<s16>(addr::model_slot_body_type); }
inline Ref<s16> model_slot_requested_costumes() { return *P<s16>(addr::model_slot_requested_costumes); }
inline Ref<s32> model_slot_mesh_pools() { return *P<s32>(addr::model_slot_mesh_pools); }
inline Ref<s32> model_slot_extra_parts() { return *P<s32>(addr::model_slot_extra_parts); }
inline Ref<s32> model_slot_extra_bones() { return *P<s32>(addr::model_slot_extra_bones); }
inline Ref<s8> model_slot_loaded() { return *P<s8>(addr::model_slot_loaded); }
inline Ref<s16> model_slot_superstars() { return *P<s16>(addr::model_slot_superstars); }
inline Ref<s8> model_slot_costumes() { return *P<s8>(addr::model_slot_costumes); }
inline Ref<s16> model_slot_ids() { return *P<s16>(addr::model_slot_ids); }
inline Ref<s8> model_slot_load_states() { return *P<s8>(addr::model_slot_load_states); }
inline Ref<s8> model_slot_hand_pose() { return *P<s8>(addr::model_slot_hand_pose); }
inline Ref<s32> model_slot_hand_part_marks() { return *P<s32>(addr::model_slot_hand_part_marks); }
inline Ref<s32> hand_mesh_triple_pools() { return *P<s32>(addr::hand_mesh_triple_pools); }
inline Ref<s32> hand_mesh_buffers() { return *P<s32>(addr::hand_mesh_buffers); }
inline Ref<s32> hand_picture_copy_lengths() { return *P<s32>(addr::hand_picture_copy_lengths); }
inline Ref<s32> hand_picture_copy_targets() { return *P<s32>(addr::hand_picture_copy_targets); }
inline Ref<s32> hand_kept_pictures() { return *P<s32>(addr::hand_kept_pictures); }
inline Ref<f32> model_slot_fade_level() { return *P<f32>(addr::model_slot_fade_level); }
inline Ref<s32> model_slot_fade_rate() { return *P<s32>(addr::model_slot_fade_rate); }
inline Ref<s16> model_slot_fade_frames_a() { return *P<s16>(addr::model_slot_fade_frames_a); }
inline Ref<s16> model_slot_fade_frames_b() { return *P<s16>(addr::model_slot_fade_frames_b); }
inline Ref<s8> model_slot_morph_scaled() { return *P<s8>(addr::model_slot_morph_scaled); }
inline Ref<s32> model_slot_picture_blocks() { return *P<s32>(addr::model_slot_picture_blocks); }
inline Ref<s32> model_slot_picture_blocks_second() { return *P<s32>(addr::model_slot_picture_blocks_second); }
inline Ref<s32> model_slot_part_states() { return *P<s32>(addr::model_slot_part_states); }
inline Ref<s8> slot_belt_wearer() { return *P<s8>(addr::slot_belt_wearer); }
inline Ref<s8> slot_belt_wearer_bone() { return *P<s8>(addr::slot_belt_wearer_bone); }
inline Ref<s32> belt_models() { return *P<s32>(addr::belt_models); }
inline Ref<s32> belt_slot_triple_pools() { return *P<s32>(addr::belt_slot_triple_pools); }
inline Ref<s32> belt_slot_pose_meshes() { return *P<s32>(addr::belt_slot_pose_meshes); }
inline Ref<s32> belt_slot_picture_entries() { return *P<s32>(addr::belt_slot_picture_entries); }
inline Ref<s32> belt_slot_mesh_pools() { return *P<s32>(addr::belt_slot_mesh_pools); }
inline Ref<s32> model_shadow_objects() { return *P<s32>(addr::model_shadow_objects); }
inline Ref<u8> model_shadow_frame_counters() { return *P<u8>(addr::model_shadow_frame_counters); }
inline Ref<s8> model_shadow_states() { return *P<s8>(addr::model_shadow_states); }
inline Ref<s32> slot_moveset_move_ids() { return *P<s32>(addr::slot_moveset_move_ids); }
inline Ref<s16> slot_move_table_entry_105() { return *P<s16>(addr::slot_move_table_entry_105); }
inline Ref<s16> slot_move_table_entry_232() { return *P<s16>(addr::slot_move_table_entry_232); }
inline Ref<s16> slot_move_table_entry_236() { return *P<s16>(addr::slot_move_table_entry_236); }
inline Ref<s32> model_slot_bones() { return *P<s32>(addr::model_slot_bones); }
inline Ref<s32> model_slot_bone_draw_objects() { return *P<s32>(addr::model_slot_bone_draw_objects); }
inline Ref<u8> model_slot_bone_hidden() { return *P<u8>(addr::model_slot_bone_hidden); }
inline Ref<s32> model_slot_bone_matrices() { return *P<s32>(addr::model_slot_bone_matrices); }
inline Ref<s32> model_slot_extra_part_bones() { return *P<s32>(addr::model_slot_extra_part_bones); }
inline Ref<u8> model_slot_draw_flags() { return *P<u8>(addr::model_slot_draw_flags); }
inline Ref<s32> model_slot_bone_3() { return *P<s32>(addr::model_slot_bone_3); }
inline Ref<s32> model_slot_hand_bone() { return *P<s32>(addr::model_slot_hand_bone); }
inline Ref<u8> model_slot_hand_bone_hidden() { return *P<u8>(addr::model_slot_hand_bone_hidden); }
inline Ref<s32> model_slot_head_bone_scale() { return *P<s32>(addr::model_slot_head_bone_scale); }

// === Per-Slot Tables: high memory [0x8051BFC0 - 0x805507C0] ===
//     slot extras, team sizes, controller state, match-end targets, move variant tables, slot bone extents, tallies, match slot ids and costumes, slot move tables
inline Ref<u8> slot_extras() { return *P<u8>(addr::slot_extras); }
inline Ref<u8> slot_extras_part_health_a() { return *P<u8>(addr::slot_extras_part_health_a); }
inline Ref<u8> slot_extras_part_health_b() { return *P<u8>(addr::slot_extras_part_health_b); }
inline Ref<u8> slot_extras_part_health_c() { return *P<u8>(addr::slot_extras_part_health_c); }
inline Ref<u8> slot_extras_part_health_d() { return *P<u8>(addr::slot_extras_part_health_d); }
inline Ref<u8> slot_extras_part_health_e() { return *P<u8>(addr::slot_extras_part_health_e); }
inline Ref<u8> slot_extras_byte_6() { return *P<u8>(addr::slot_extras_byte_6); }
inline Ref<u8> slot_extras_hurt_part() { return *P<u8>(addr::slot_extras_hurt_part); }
inline Ref<s32> slot_extras_1() { return *P<s32>(addr::slot_extras_1); }
inline Ref<s32> slot_extras_2() { return *P<s32>(addr::slot_extras_2); }
inline Ref<s32> slot_extras_3() { return *P<s32>(addr::slot_extras_3); }
inline Ref<s16> slot_difficulty() { return *P<s16>(addr::slot_difficulty); }
inline Ref<u8> slot_human_flags() { return *P<u8>(addr::slot_human_flags); }
inline Ref<s8> team_sizes() { return *P<s8>(addr::team_sizes); }
inline Ref<s8> team_sizes_1() { return *P<s8>(addr::team_sizes_1); }
inline Ref<s8> team_sizes_2() { return *P<s8>(addr::team_sizes_2); }
inline Ref<s8> team_sizes_3() { return *P<s8>(addr::team_sizes_3); }
inline Ref<P<void>> controller_records() { return *P<P<void>>(addr::controller_records); }
inline Ref<u16> controller_held() { return *P<u16>(addr::controller_held); }
inline Ref<u16> controller_pressed() { return *P<u16>(addr::controller_pressed); }
inline Ref<s8> controller_stick_x() { return *P<s8>(addr::controller_stick_x); }
inline Ref<u8> controller_stick_y() { return *P<u8>(addr::controller_stick_y); }
inline Ref<u16> controller_1_held() { return *P<u16>(addr::controller_1_held); }
inline Ref<u16> controller_3_pressed() { return *P<u16>(addr::controller_3_pressed); }
inline Ref<s32> match_end_target_slots() { return *P<s32>(addr::match_end_target_slots); }
inline Ref<s32> slot_elimination_seconds() { return *P<s32>(addr::slot_elimination_seconds); }
inline HybridNativeBitCastCell<s16, u16> unpacked_moveset_superstar() { return { &state::tier2().match_info[0].ai_word_3, addr::unpacked_moveset_superstar }; }
inline HybridNativeCell<u8> unpacked_moveset_costume() { return { &state::tier2().match_info[0].ai_byte_3, addr::unpacked_moveset_costume }; }
inline Ref<s32> slot_move_variant_table() { return *P<s32>(addr::slot_move_variant_table); }
inline Ref<s8> slot_model_flag() { return *P<s8>(addr::slot_model_flag); }
inline Ref<s32> slot_bone_bounds() { return *P<s32>(addr::slot_bone_bounds); }
inline Ref<s32> slot_bone_max_x() { return *P<s32>(addr::slot_bone_max_x); }
inline Ref<f32> slot_bone_max_y() { return *P<f32>(addr::slot_bone_max_y); }
inline Ref<s32> slot_bone_max_z() { return *P<s32>(addr::slot_bone_max_z); }
inline Ref<f32> slot_bone_min_x() { return *P<f32>(addr::slot_bone_min_x); }
inline Ref<f32> slot_bone_min_z() { return *P<f32>(addr::slot_bone_min_z); }
inline Ref<f32> slot_bone_centre_x() { return *P<f32>(addr::slot_bone_centre_x); }
inline Ref<s32> slot_bone_centre_y() { return *P<s32>(addr::slot_bone_centre_y); }
inline Ref<f32> slot_bone_centre_z() { return *P<f32>(addr::slot_bone_centre_z); }
inline Ref<f32> model_bone_world_x() { return *P<f32>(addr::model_bone_world_x); }
inline Ref<f32> model_bone_world_y() { return *P<f32>(addr::model_bone_world_y); }
inline Ref<f32> model_bone_world_z() { return *P<f32>(addr::model_bone_world_z); }
inline Ref<f32> slot_bone_top_point() { return *P<f32>(addr::slot_bone_top_point); }
inline Ref<f32> slot_bone_top_point_y() { return *P<f32>(addr::slot_bone_top_point_y); }
inline Ref<f32> slot_bone_top_point_z() { return *P<f32>(addr::slot_bone_top_point_z); }
inline Ref<f32> slot_bone_second_place_x() { return *P<f32>(addr::slot_bone_second_place_x); }
inline Ref<f32> slot_bone_second_place_z() { return *P<f32>(addr::slot_bone_second_place_z); }
inline Ref<f32> wrestler_model_heading() { return *P<f32>(addr::wrestler_model_heading); }
inline Ref<s32> slot_model_place_block() { return *P<s32>(addr::slot_model_place_block); }
inline Ref<f32> wrestler_place_x() { return *P<f32>(addr::wrestler_place_x); }
inline Ref<f32> wrestler_place_y() { return *P<f32>(addr::wrestler_place_y); }
inline Ref<f32> wrestler_place_z() { return *P<f32>(addr::wrestler_place_z); }
inline Ref<f32> slot_bone_3_second_place_x() { return *P<f32>(addr::slot_bone_3_second_place_x); }
inline Ref<f32> slot_bone_3_second_place_z() { return *P<f32>(addr::slot_bone_3_second_place_z); }
inline Ref<f32> slot_hand_bone_angle_x() { return *P<f32>(addr::slot_hand_bone_angle_x); }
inline Ref<f32> slot_hand_bone_angle_y() { return *P<f32>(addr::slot_hand_bone_angle_y); }
inline Ref<f32> slot_hand_bone_angle_z() { return *P<f32>(addr::slot_hand_bone_angle_z); }
inline Ref<f32> model_bone_22_world_x() { return *P<f32>(addr::model_bone_22_world_x); }
inline Ref<f32> model_bone_22_world_y() { return *P<f32>(addr::model_bone_22_world_y); }
inline Ref<f32> model_bone_22_world_z() { return *P<f32>(addr::model_bone_22_world_z); }
inline Ref<s8> slot_result_records() { return *P<s8>(addr::slot_result_records); }
inline Ref<s8> match_slot_record_cpu_ran() { return *P<s8>(addr::match_slot_record_cpu_ran); }
inline Ref<u8> slot_tally_cpu_count() { return *P<u8>(addr::slot_tally_cpu_count); }
inline Ref<u8> slot_tally_cpu_losses() { return *P<u8>(addr::slot_tally_cpu_losses); }
inline Ref<s8> slot_tally_player_beat_slots() { return *P<s8>(addr::slot_tally_player_beat_slots); }
inline Ref<s8> slot_tally_player_beat_slot_1() { return *P<s8>(addr::slot_tally_player_beat_slot_1); }
inline Ref<s8> slot_tally_player_beat_slot_2() { return *P<s8>(addr::slot_tally_player_beat_slot_2); }
inline Ref<s8> slot_tally_player_beat_slot_3() { return *P<s8>(addr::slot_tally_player_beat_slot_3); }
inline Ref<s8> slot_tally_cpu_beat_slots() { return *P<s8>(addr::slot_tally_cpu_beat_slots); }
inline Ref<s8> slot_tally_cpu_beat_slot_1() { return *P<s8>(addr::slot_tally_cpu_beat_slot_1); }
inline Ref<s8> slot_tally_cpu_beat_slot_2() { return *P<s8>(addr::slot_tally_cpu_beat_slot_2); }
inline Ref<s8> slot_tally_cpu_beat_slot_3() { return *P<s8>(addr::slot_tally_cpu_beat_slot_3); }
inline Ref<u8> match_bonus_count_1() { return *P<u8>(addr::match_bonus_count_1); }
inline Ref<u8> match_bonus_count_2() { return *P<u8>(addr::match_bonus_count_2); }
inline Ref<u8> match_bonus_count_3() { return *P<u8>(addr::match_bonus_count_3); }
inline Ref<u8> match_bonus_count_4() { return *P<u8>(addr::match_bonus_count_4); }
inline Ref<s8> match_cpu_bonus_count_1() { return *P<s8>(addr::match_cpu_bonus_count_1); }
inline Ref<s8> match_cpu_bonus_count_2() { return *P<s8>(addr::match_cpu_bonus_count_2); }
inline Ref<s8> match_cpu_bonus_count_3() { return *P<s8>(addr::match_cpu_bonus_count_3); }
inline Ref<s8> match_cpu_bonus_count_4() { return *P<s8>(addr::match_cpu_bonus_count_4); }
inline Ref<u8> match_bonus_count_4_extra() { return *P<u8>(addr::match_bonus_count_4_extra); }
inline Ref<u8> match_cpu_bonus_count_4_extra() { return *P<u8>(addr::match_cpu_bonus_count_4_extra); }
inline Ref<u8> match_rating() { return *P<u8>(addr::match_rating); }
inline Ref<u8> slot_tally_player_losses() { return *P<u8>(addr::slot_tally_player_losses); }
inline Ref<s32> slot_result_entrant() { return *P<s32>(addr::slot_result_entrant); }
inline Ref<s32> match_slot_superstars() { return *P<s32>(addr::match_slot_superstars); }
inline Ref<u16> match_slot_superstar_ids() { return *P<u16>(addr::match_slot_superstar_ids); }
inline Ref<s32> match_slot_superstar_1() { return *P<s32>(addr::match_slot_superstar_1); }
inline Ref<u16> match_slot_superstar_id_1() { return *P<u16>(addr::match_slot_superstar_id_1); }
inline Ref<s32> match_slot_superstar_2() { return *P<s32>(addr::match_slot_superstar_2); }
inline Ref<s32> match_slot_superstar_3() { return *P<s32>(addr::match_slot_superstar_3); }
inline Ref<s32> match_slot_superstar_4() { return *P<s32>(addr::match_slot_superstar_4); }
inline Ref<s32> model_slot_parts() { return *P<s32>(addr::model_slot_parts); }
inline Ref<s32> model_slot_part_pictures() { return *P<s32>(addr::model_slot_part_pictures); }
inline Ref<s32> model_part_picture_data() { return *P<s32>(addr::model_part_picture_data); }
inline Ref<s32> model_slot_part_3() { return *P<s32>(addr::model_slot_part_3); }
inline Ref<s32> model_slot_head_part() { return *P<s32>(addr::model_slot_head_part); }
inline Ref<s32> model_slot_head_part_picture() { return *P<s32>(addr::model_slot_head_part_picture); }
inline Ref<s32> slot_move_records() { return *P<s32>(addr::slot_move_records); }
inline Ref<s32> match_slot_controllers() { return *P<s32>(addr::match_slot_controllers); }
inline Ref<s32> match_slot_controller_1() { return *P<s32>(addr::match_slot_controller_1); }
inline Ref<s32> match_slot_controller_2() { return *P<s32>(addr::match_slot_controller_2); }
inline Ref<s32> match_slot_controller_3() { return *P<s32>(addr::match_slot_controller_3); }
inline Ref<s32> match_slot_controller_4() { return *P<s32>(addr::match_slot_controller_4); }
inline Ref<s8> model_slot_spirit() { return *P<s8>(addr::model_slot_spirit); }
inline Ref<s32> match_slot_costumes() { return *P<s32>(addr::match_slot_costumes); }
inline Ref<s8> match_slot_costume_bytes() { return *P<s8>(addr::match_slot_costume_bytes); }
inline Ref<s32> match_slot_costume_1() { return *P<s32>(addr::match_slot_costume_1); }
inline Ref<s8> match_slot_costume_byte_1() { return *P<s8>(addr::match_slot_costume_byte_1); }
inline Ref<s32> match_slot_costume_2() { return *P<s32>(addr::match_slot_costume_2); }
inline Ref<s32> match_slot_costume_3() { return *P<s32>(addr::match_slot_costume_3); }
inline Ref<s32> match_slot_costume_4() { return *P<s32>(addr::match_slot_costume_4); }
inline Ref<s32> model_slot_records() { return *P<s32>(addr::model_slot_records); }
inline Ref<u16> model_slot_head_morph_file_b() { return *P<u16>(addr::model_slot_head_morph_file_b); }
inline Ref<s16> model_slot_head_morph_next() { return *P<s16>(addr::model_slot_head_morph_next); }
inline Ref<u16> model_slot_head_morph_entry() { return *P<u16>(addr::model_slot_head_morph_entry); }
inline Ref<u8> model_slot_flags() { return *P<u8>(addr::model_slot_flags); }
inline Ref<s8> model_slot_blood_level() { return *P<s8>(addr::model_slot_blood_level); }
inline Ref<s32> match_area_build_costumes() { return *P<s32>(addr::match_area_build_costumes); }
inline Ref<s32> story_man_run_in_conditions() { return *P<s32>(addr::story_man_run_in_conditions); }
inline Ref<s32> run_in_conditions() { return *P<s32>(addr::run_in_conditions); }
inline Ref<s32> run_in_condition_side_1() { return *P<s32>(addr::run_in_condition_side_1); }
inline Ref<s32> title_on_the_line() { return *P<s32>(addr::title_on_the_line); }
inline Ref<s32> slot_move_tables() { return *P<s32>(addr::slot_move_tables); }

// === Display Lists & Video [0x805EA9A0 - 0x80638400] ===
//     frame draw list, draw list entries, draw build queue, frame buffer
inline Ref<s32> frame_draw_list() { return *P<s32>(addr::frame_draw_list); }
inline Ref<s32> draw_list_entries_1() { return *P<s32>(addr::draw_list_entries_1); }
inline Ref<s32> draw_build_queue() { return *P<s32>(addr::draw_build_queue); }
inline Ref<s32> frame_buffer_a() { return *P<s32>(addr::frame_buffer_a); }

// === Six-Man Engine: work area [0x807846C0 - 0x80784D2C] ===
//     rw_ clock and count placement, slot end events, replay scales and camera words, player HUD placement by player, results columns
inline Cell<s32, CellMode::Native> rw_clock_y() { return native_cell(&state::tier1().six_man.rw_clock_y); }
inline Cell<s32, CellMode::Native> rw_rumble_count_y() { return native_cell(&state::tier1().six_man.rw_rumble_count_y); }
inline Ref<s32> rw_slot_end_event_bits() { return *P<s32>(addr::rw_slot_end_event_bits); }
inline Ref<f64> replay_angle_scale() { return *P<f64>(addr::replay_angle_scale); }
inline Ref<f64> replay_position_scale() { return *P<f64>(addr::replay_position_scale); }
inline Ref<u16> player_hud_icon_x() { return *P<u16>(addr::player_hud_icon_x); }
inline Ref<s32> player_hud_count_places_2p() { return *P<s32>(addr::player_hud_count_places_2p); }
inline Ref<s32> player_hud_panel_start_x() { return *P<s32>(addr::player_hud_panel_start_x); }
inline Ref<s32> player_hud_panel_start_y() { return *P<s32>(addr::player_hud_panel_start_y); }
inline Ref<u16> player_hud_name_plate_x() { return *P<u16>(addr::player_hud_name_plate_x); }
inline Ref<u16> player_hud_name_plate_y() { return *P<u16>(addr::player_hud_name_plate_y); }
inline Ref<u16> hud_panel_place_x() { return *P<u16>(addr::hud_panel_place_x); }
inline Ref<u16> hud_spirit_bar_x_offset() { return *P<u16>(addr::hud_spirit_bar_x_offset); }
inline Ref<f32> hud_spirit_bar_anchor_x() { return *P<f32>(addr::hud_spirit_bar_anchor_x); }
inline Ref<u16> hud_panel_place_y() { return *P<u16>(addr::hud_panel_place_y); }
inline Ref<u16> player_hud_count_y_by_player() { return *P<u16>(addr::player_hud_count_y_by_player); }
inline Ref<s16> multi_man_start_spot_x() { return *P<s16>(addr::multi_man_start_spot_x); }
inline Ref<s16> multi_man_start_spot_z() { return *P<s16>(addr::multi_man_start_spot_z); }
inline Ref<s32> rumble_walk_in_shot_bits() { return *P<s32>(addr::rumble_walk_in_shot_bits); }
inline Ref<s32> rw_slot_replay_bits() { return *P<s32>(addr::rw_slot_replay_bits); }
inline Ref<s32> rw_replay_camera_words() { return *P<s32>(addr::rw_replay_camera_words); }
inline Ref<s32> rw_replay_slot_snap_bits() { return *P<s32>(addr::rw_replay_slot_snap_bits); }
inline Ref<u16> rw_slot_sequence_lock_bits() { return *P<u16>(addr::rw_slot_sequence_lock_bits); }
inline Ref<u8> six_rumble_ring() { return *P<u8>(addr::six_rumble_ring); }
inline Ref<s8> rw_results_column_slots() { return *P<s8>(addr::rw_results_column_slots); }
inline Cell<s32, CellMode::Native> rw_rp_worthy() { return native_cell(&state::tier1().six_man.rw_rp_worthy); }
inline Cell<s32, CellMode::Native> rw_seq_lock() { return native_cell(&state::tier1().six_man.rw_seq_lock); }
inline Cell<s32, CellMode::Native> rw_last_match_count() { return native_cell(&state::tier1().six_man.rw_last_match_count); }
inline Cell<s32, CellMode::Native> six_match_count() { return native_cell(&state::tier1().six_man.six_match_count); }
inline Cell<s32, CellMode::Native> six_current_count() { return native_cell(&state::tier1().six_man.six_current_count); }
inline Cell<s32, CellMode::Native> rw_cam_view() { return native_cell(&state::tier1().six_man.rw_cam_view); }
inline Cell<s32, CellMode::Native> rw_cam_play() { return native_cell(&state::tier1().six_man.rw_cam_play); }
inline Cell<s8, CellMode::Native> rw_results_columns_remapped() { return native_cell(&state::tier1().six_man.rw_results_columns_remapped); }
inline Ref<u8> rw_results_columns() { return *P<u8>(addr::rw_results_columns); }
inline Ref<u8> rw_column_cpu_ran_too() { return *P<u8>(addr::rw_column_cpu_ran_too); }
inline Ref<s32> rw_results_column_entrant() { return *P<s32>(addr::rw_results_column_entrant); }

// === Floating-Point Constants ===
//     f32_ / f64_ literals embedded in the game data, named by value and sorted by address
inline Ref<f32> f32_pi_over_180() { return *P<f32>(addr::f32_pi_over_180); }
inline Ref<f32> f32_pi_over_180_2() { return *P<f32>(addr::f32_pi_over_180_2); }
inline constexpr f64 f64_255() noexcept { return 255.0; }
inline constexpr f64 f64_1000() noexcept { return 1000.0; }
inline constexpr f64 f64_1024() noexcept { return 1024.0; }
inline constexpr f64 f64_1() noexcept { return 1.0; }
inline constexpr f64 f64_minus_1() noexcept { return -1.0; }
inline constexpr f64 f64_pi_over_2() noexcept { return 3.14159265358979323846 / 2.0; }
inline constexpr f64 f64_minus_1p5707963267948966() noexcept { return -1.5707963267948966; }
inline constexpr f64 f64_pi_over_2_2() noexcept { return 3.14159265358979323846 / 2.0; }
inline constexpr f64 f64_pi_over_2_3() noexcept { return 3.14159265358979323846 / 2.0; }
inline constexpr f64 f64_0p7() noexcept { return 0.7; }
inline constexpr f64 f64_2_pow_31() noexcept { return 2147483648.0; }
inline constexpr f64 f64_0p4() noexcept { return 0.4; }
inline constexpr f64 f64_0p3333333333333333() noexcept { return 0.3333333333333333; }
inline constexpr f64 f64_0p7_2() noexcept { return 0.7; }
inline constexpr f64 f64_0p4_2() noexcept { return 0.4; }
inline constexpr f64 f64_0p3333333333333333_2() noexcept { return 0.3333333333333333; }
inline constexpr f64 f64_minus_1280() noexcept { return -1280.0; }
inline constexpr f64 f64_minus_1_2() noexcept { return -1.0; }
inline constexpr f64 f64_120() noexcept { return 120.0; }
inline constexpr f64 f64_1_2() noexcept { return 1.0; }
inline constexpr f64 f64_180() noexcept { return 180.0; }
inline constexpr f64 f64_360() noexcept { return 360.0; }
inline constexpr f64 f64_minus_180() noexcept { return -180.0; }
inline constexpr f64 f64_360_2() noexcept { return 360.0; }
inline constexpr f64 f64_2_pow_32() noexcept { return 4294967296.0; }
inline constexpr f64 f64_1_3() noexcept { return 1.0; }
inline constexpr f64 f64_0p3515625() noexcept { return 0.3515625; }
inline constexpr f64 f64_0p5() noexcept { return 0.5; }
inline constexpr f64 f64_280() noexcept { return 280.0; }
inline constexpr f64 f64_45() noexcept { return 45.0; }
inline constexpr f64 f64_0p011111111111111112() noexcept { return 0.011111111111111112; }
inline constexpr f64 f64_0p3333333333333333_3() noexcept { return 0.3333333333333333; }
inline constexpr f64 f64_0p3333333333333333_4() noexcept { return 0.3333333333333333; }
inline constexpr f64 f64_0p0004705882352941176() noexcept { return 0.0004705882352941176; }
inline constexpr f64 f64_0p97() noexcept { return 0.97; }
inline constexpr f64 f64_280_2() noexcept { return 280.0; }
inline constexpr f64 f64_280_3() noexcept { return 280.0; }
inline constexpr f64 f64_90() noexcept { return 90.0; }
inline constexpr f64 f64_90_2() noexcept { return 90.0; }
inline constexpr f64 f64_180_over_pi() noexcept { return 180.0 / 3.14159265358979323846; }
inline constexpr f64 f64_0p015625() noexcept { return 0.015625; }
inline constexpr f64 f64_500() noexcept { return 500.0; }
inline constexpr f64 f64_0p0004() noexcept { return 0.0004; }
inline constexpr f64 f64_1_4() noexcept { return 1.0; }
inline constexpr f64 f64_32() noexcept { return 32.0; }
inline constexpr f64 f64_0p5_2() noexcept { return 0.5; }
inline constexpr f64 f64_0p3333333333333333_5() noexcept { return 0.3333333333333333; }
inline constexpr f64 f64_0p1() noexcept { return 0.1; }
inline constexpr f64 f64_0p3() noexcept { return 0.3; }
inline constexpr f64 f64_0p16666666666666666() noexcept { return 0.16666666666666666; }
inline constexpr f64 f64_400() noexcept { return 400.0; }
inline constexpr f64 f64_1_5() noexcept { return 1.0; }
inline constexpr f64 f64_0p2() noexcept { return 0.2; }
inline constexpr f64 f64_5() noexcept { return 5.0; }
inline constexpr f64 f64_128() noexcept { return 128.0; }
inline constexpr f64 f64_2_pow_31_2() noexcept { return 2147483648.0; }
inline constexpr f64 f64_0p5_3() noexcept { return 0.5; }
inline constexpr f64 f64_1_6() noexcept { return 1.0; }
inline constexpr f64 f64_1_7() noexcept { return 1.0; }
inline constexpr f64 f64_0p6() noexcept { return 0.6; }
inline constexpr f64 f64_90_3() noexcept { return 90.0; }
inline constexpr f64 f64_0p6_2() noexcept { return 0.6; }
inline constexpr f64 f64_0p1_2() noexcept { return 0.1; }
inline constexpr f64 f64_0p16666666666666666_2() noexcept { return 0.16666666666666666; }
inline constexpr f64 f64_0p7_3() noexcept { return 0.7; }
inline constexpr f64 f64_0p07692307692307693() noexcept { return 0.07692307692307693; }
inline constexpr f64 f64_11p377777777777778() noexcept { return 11.377777777777778; }
inline constexpr f64 f64_0p087890625() noexcept { return 0.087890625; }
inline constexpr f64 f64_90_4() noexcept { return 90.0; }
inline constexpr f64 f64_90_5() noexcept { return 90.0; }
inline constexpr f64 f64_1_8() noexcept { return 1.0; }
inline constexpr f64 f64_1_9() noexcept { return 1.0; }
inline constexpr f64 f64_0p08333333333333333() noexcept { return 0.08333333333333333; }
inline constexpr f64 f64_2() noexcept { return 2.0; }
inline constexpr f64 f64_64() noexcept { return 64.0; }
inline constexpr f64 f64_0p693147180559945() noexcept { return 0.693147180559945; }
inline constexpr f64 f64_0p240226506959101() noexcept { return 0.240226506959101; }
inline constexpr f64 f64_0p0555041086648216() noexcept { return 0.0555041086648216; }
inline constexpr f64 f64_0p00961812910762848() noexcept { return 0.00961812910762848; }
inline constexpr f64 f64_1_10() noexcept { return 1.0; }
inline constexpr f64 f64_0p00133335581464284() noexcept { return 0.00133335581464284; }
inline constexpr f64 f64_0p000154035303933816() noexcept { return 0.000154035303933816; }
inline constexpr f64 f64_0p693147180559945_2() noexcept { return 0.693147180559945; }
inline constexpr f64 f64_0p240226506959101_2() noexcept { return 0.240226506959101; }
inline constexpr f64 f64_0p0555041086648216_2() noexcept { return 0.0555041086648216; }
inline constexpr f64 f64_0p00961812910762848_2() noexcept { return 0.00961812910762848; }
inline constexpr f64 f64_1_11() noexcept { return 1.0; }
inline constexpr f64 f64_0p00133335581464284_2() noexcept { return 0.00133335581464284; }
inline constexpr f64 f64_0p000154035303933816_2() noexcept { return 0.000154035303933816; }
inline constexpr f64 f64_100() noexcept { return 100.0; }
inline constexpr f64 f64_1_12() noexcept { return 1.0; }
inline constexpr f64 f64_50() noexcept { return 50.0; }
inline constexpr f64 f64_6p2831852() noexcept { return 6.2831852; }
inline constexpr f64 f64_6p2831852_2() noexcept { return 6.2831852; }
inline constexpr f64 f64_50_2() noexcept { return 50.0; }
inline constexpr f64 f64_100_2() noexcept { return 100.0; }
inline constexpr f64 f64_0p015625_2() noexcept { return 0.015625; }
inline constexpr f64 f64_173123p404906676() noexcept { return 173123.404906676; }
inline constexpr f64 f64_2_pow_32_2() noexcept { return 4294967296.0; }
inline constexpr f64 f64_173123p404906676_2() noexcept { return 173123.404906676; }
inline constexpr f64 f64_2_pow_32_3() noexcept { return 4294967296.0; }
inline constexpr f64 f64_1_13() noexcept { return 1.0; }
inline constexpr f64 f64_8() noexcept { return 8.0; }
inline constexpr f64 f64_65535() noexcept { return 65535.0; }
inline constexpr f64 f64_2_pow_31_3() noexcept { return 2147483648.0; }
inline constexpr f64 f64_1p99996() noexcept { return 1.99996; }
inline constexpr f64 f64_173123p404906676_3() noexcept { return 173123.404906676; }
inline constexpr f64 f64_2_pow_32_4() noexcept { return 4294967296.0; }
inline constexpr f64 f64_1_14() noexcept { return 1.0; }
inline constexpr f64 f64_1000000() noexcept { return 1000000.0; }
inline constexpr f64 f64_0p5_4() noexcept { return 0.5; }
inline constexpr f64 f64_1000000_2() noexcept { return 1000000.0; }
inline constexpr f64 f64_0p5_5() noexcept { return 0.5; }
inline constexpr f64 f64_16384() noexcept { return 16384.0; }
inline constexpr f64 f64_16384_2() noexcept { return 16384.0; }
inline constexpr f64 f64_173123p404906676_4() noexcept { return 173123.404906676; }
inline constexpr f64 f64_2_pow_32_5() noexcept { return 4294967296.0; }
inline constexpr f64 f64_1_15() noexcept { return 1.0; }
inline constexpr f64 f64_0p5_6() noexcept { return 0.5; }
inline constexpr f64 f64_0p5_7() noexcept { return 0.5; }
inline constexpr f64 f64_1073741824() noexcept { return 1073741824.0; }
inline constexpr f64 f64_1_16() noexcept { return 1.0; }
inline constexpr f64 f64_0p5_8() noexcept { return 0.5; }
inline constexpr f64 f64_0p5_9() noexcept { return 0.5; }
inline constexpr f64 f64_16() noexcept { return 16.0; }
inline constexpr f64 f64_0p6931471805599453() noexcept { return 0.6931471805599453; }
inline constexpr f64 f64_1073741824_2() noexcept { return 1073741824.0; }
inline constexpr f64 f64_1_17() noexcept { return 1.0; }
inline constexpr f64 f64_65535_2() noexcept { return 65535.0; }
inline constexpr f64 f64_1p99996_2() noexcept { return 1.99996; }
inline constexpr f64 f64_173123p404906676_5() noexcept { return 173123.404906676; }
inline constexpr f64 f64_2_pow_32_6() noexcept { return 4294967296.0; }
inline constexpr f64 f64_1_18() noexcept { return 1.0; }
inline constexpr f64 f64_2_2() noexcept { return 2.0; }
inline constexpr f64 f64_4() noexcept { return 4.0; }
inline constexpr f64 f64_1_19() noexcept { return 1.0; }
inline constexpr f64 f64_1000000_3() noexcept { return 1000000.0; }
inline constexpr f64 f64_0p5_10() noexcept { return 0.5; }
inline constexpr f64 f64_1000000_4() noexcept { return 1000000.0; }
inline constexpr f64 f64_0p5_11() noexcept { return 0.5; }
inline constexpr f64 f64_minus_0p16666659550427756() noexcept { return -0.16666659550427756; }
inline constexpr f64 f64_0p008333066246082155() noexcept { return 0.008333066246082155; }
inline constexpr f64 f64_minus_0p0001980960290193795() noexcept { return -0.0001980960290193795; }
inline constexpr f64 f64_2p605780637968037_e_minus_06() noexcept { return 2.605780637968037e-06; }
inline constexpr f64 f64_0p3183098861837907() noexcept { return 0.3183098861837907; }
inline constexpr f64 f64_3p1415926218032837() noexcept { return 3.1415926218032837; }
inline constexpr f64 f64_3p178650954705639_e_minus_08() noexcept { return 3.178650954705639e-08; }
inline Ref<f32> f32_0() { return *P<f32>(addr::f32_0); }
inline constexpr f64 f64_0p5_12() noexcept { return 0.5; }
inline constexpr f64 f64_0p5_13() noexcept { return 0.5; }
inline constexpr f64 f64_0p017453292222222222() noexcept { return 0.017453292222222222; }
inline constexpr f64 f64_2_3() noexcept { return 2.0; }
inline constexpr f64 f64_131072() noexcept { return 131072.0; }
inline constexpr f64 f64_2_pow_31_4() noexcept { return 2147483648.0; }
inline constexpr f64 f64_0p017453292222222222_2() noexcept { return 0.017453292222222222; }
inline constexpr f64 f64_2_4() noexcept { return 2.0; }
inline constexpr f64 f64_131072_2() noexcept { return 131072.0; }
inline constexpr f64 f64_2_pow_31_5() noexcept { return 2147483648.0; }
inline constexpr f64 f64_minus_0p16666659550427756_2() noexcept { return -0.16666659550427756; }
inline constexpr f64 f64_0p008333066246082155_2() noexcept { return 0.008333066246082155; }
inline constexpr f64 f64_minus_0p0001980960290193795_2() noexcept { return -0.0001980960290193795; }
inline constexpr f64 f64_2p605780637968037_e_minus_06_2() noexcept { return 2.605780637968037e-06; }
inline constexpr f64 f64_0p3183098861837907_2() noexcept { return 0.3183098861837907; }
inline constexpr f64 f64_3p1415926218032837_2() noexcept { return 3.1415926218032837; }
inline constexpr f64 f64_3p178650954705639_e_minus_08_2() noexcept { return 3.178650954705639e-08; }
inline Ref<f32> f32_0_2() { return *P<f32>(addr::f32_0_2); }
inline constexpr f64 f64_0p5_14() noexcept { return 0.5; }
inline constexpr f64 f64_0p5_15() noexcept { return 0.5; }
inline constexpr f64 f64_2_pow_32_7() noexcept { return 4294967296.0; }
inline constexpr f64 f64_1_20() noexcept { return 1.0; }
inline constexpr f64 f64_100000000() noexcept { return 100000000.0; }
inline constexpr f64 f64_1_21() noexcept { return 1.0; }
inline constexpr f64 f64_0p0017453277777777778() noexcept { return 0.0017453277777777778; }
inline constexpr f64 f64_3p4088433159722225_e_minus_05() noexcept { return 3.4088433159722225e-05; }
inline constexpr f64 f64_3p4088433159722225_e_minus_05_2() noexcept { return 3.4088433159722225e-05; }
inline Ref<f64> f64_3() { return *P<f64>(addr::f64_3); }
inline constexpr f64 f64_1p570795() noexcept { return 1.570795; }
inline constexpr f64 f64_minus_1p570795() noexcept { return -1.570795; }
inline constexpr f64 f64_0p15915507752443828() noexcept { return 0.15915507752443828; }
inline constexpr f64 f64_minus_0p087890625() noexcept { return -0.087890625; }
inline constexpr f64 f64_0p087890625_2() noexcept { return 0.087890625; }
inline constexpr f64 f64_0p01745327777777778() noexcept { return 0.01745327777777778; }
inline constexpr f64 f64_0p16() noexcept { return 0.16; }
inline constexpr f64 f64_0p024543671875() noexcept { return 0.024543671875; }
inline constexpr f64 f64_0p01745327777777778_2() noexcept { return 0.01745327777777778; }
inline constexpr f64 f64_0p087890625_3() noexcept { return 0.087890625; }
inline constexpr f64 f64_0p0017453277777777778_2() noexcept { return 0.0017453277777777778; }
inline constexpr f64 f64_0p0017453277777777778_3() noexcept { return 0.0017453277777777778; }
inline constexpr f64 f64_0p0017453277777777778_4() noexcept { return 0.0017453277777777778; }
inline constexpr f64 f64_0p0017453277777777778_5() noexcept { return 0.0017453277777777778; }
inline constexpr f64 f64_0p087890625_4() noexcept { return 0.087890625; }
inline constexpr f64 f64_0p0017453277777777778_6() noexcept { return 0.0017453277777777778; }
inline constexpr f64 f64_0p01745327777777778_3() noexcept { return 0.01745327777777778; }
inline constexpr f64 f64_144() noexcept { return 144.0; }
inline constexpr f64 f64_1_22() noexcept { return 1.0; }
inline constexpr f64 f64_0p5_16() noexcept { return 0.5; }
inline constexpr f64 f64_1p5() noexcept { return 1.5; }
inline constexpr f64 f64_0p5_17() noexcept { return 0.5; }
inline constexpr f64 f64_196() noexcept { return 196.0; }
inline constexpr f64 f64_0p001953125() noexcept { return 0.001953125; }
inline constexpr f64 f64_1p5_2() noexcept { return 1.5; }
inline constexpr f64 f64_0p5_18() noexcept { return 0.5; }
inline constexpr f64 f64_0p00390625() noexcept { return 0.00390625; }
inline constexpr f64 f64_0p01171875() noexcept { return 0.01171875; }
inline constexpr f64 f64_0p024543671875_2() noexcept { return 0.024543671875; }
inline constexpr f64 f64_0p024543671875_3() noexcept { return 0.024543671875; }
inline constexpr f64 f64_0p087890625_5() noexcept { return 0.087890625; }
inline Ref<f32> f32_3p90625() { return *P<f32>(addr::f32_3p90625); }
inline constexpr f64 f64_2_pow_32_8() noexcept { return 4294967296.0; }
inline constexpr f64 f64_2_pow_32_9() noexcept { return 4294967296.0; }
inline constexpr f64 f64_2_pow_32_10() noexcept { return 4294967296.0; }
inline constexpr f64 f64_2_pow_32_11() noexcept { return 4294967296.0; }
inline constexpr f64 f64_2_pow_32_12() noexcept { return 4294967296.0; }
inline constexpr f64 f64_2_pi() noexcept { return 6.28318530717958647692; }
inline constexpr f64 f64_0p3141592741012573() noexcept { return 0.3141592741012573; }
inline constexpr f64 f64_0p12566370964050294() noexcept { return 0.12566370964050294; }
inline constexpr f64 f64_0p3141592741012573_2() noexcept { return 0.3141592741012573; }
inline constexpr f64 f64_0p3141592741012573_3() noexcept { return 0.3141592741012573; }
inline constexpr f64 f64_0p06283185482025147() noexcept { return 0.06283185482025147; }
inline constexpr f64 f64_0p5_19() noexcept { return 0.5; }
inline constexpr f64 f64_2_pow_32_13() noexcept { return 4294967296.0; }
inline constexpr f64 f64_1_23() noexcept { return 1.0; }
inline constexpr f64 f64_2_5() noexcept { return 2.0; }
inline constexpr f64 f64_1p5_3() noexcept { return 1.5; }
inline Ref<f64> f64_7() { return *P<f64>(addr::f64_7); }
inline Ref<f64> f64_1_24() { return *P<f64>(addr::f64_1_24); }
inline Ref<f64> f64_2_pow_31_6() { return *P<f64>(addr::f64_2_pow_31_6); }
inline constexpr f64 f64_0p025() noexcept { return 0.025; }
inline Ref<f64> f64_0p025_2() { return *P<f64>(addr::f64_0p025_2); }
inline constexpr f64 f64_3_2() noexcept { return 3.0; }
inline constexpr f64 f64_0p15() noexcept { return 0.15; }
inline Ref<f64> f64_0p85() { return *P<f64>(addr::f64_0p85); }
inline constexpr f64 f64_0p02() noexcept { return 0.02; }
inline constexpr f64 f64_0p7_4() noexcept { return 0.7; }
inline Ref<f64> f64_1p1() { return *P<f64>(addr::f64_1p1); }
inline constexpr f64 f64_0p04() noexcept { return 0.04; }
inline constexpr f64 f64_0p02_2() noexcept { return 0.02; }
inline Ref<f64> f64_1p4() { return *P<f64>(addr::f64_1p4); }
inline constexpr f64 f64_0p8() noexcept { return 0.8; }
inline constexpr f64 f64_0p02_3() noexcept { return 0.02; }
inline constexpr f64 f64_1p1_2() noexcept { return 1.1; }
inline constexpr f64 f64_0p7_5() noexcept { return 0.7; }
inline constexpr f64 f64_5_2() noexcept { return 5.0; }
inline constexpr f64 f64_0p1_3() noexcept { return 0.1; }
inline constexpr f64 f64_2_pi_2() noexcept { return 6.28318530717958647692; }
inline constexpr f64 f64_2_pi_3() noexcept { return 6.28318530717958647692; }
inline constexpr f64 f64_0p5_20() noexcept { return 0.5; }
inline constexpr f64 f64_1p4_2() noexcept { return 1.4; }
inline constexpr f64 f64_0p01() noexcept { return 0.01; }
inline constexpr f64 f64_minus_280() noexcept { return -280.0; }
inline constexpr f64 f64_0p1_4() noexcept { return 0.1; }
inline constexpr f64 f64_0p5_21() noexcept { return 0.5; }
inline constexpr f64 f64_0p8_2() noexcept { return 0.8; }
inline constexpr f64 f64_1p2() noexcept { return 1.2; }
inline constexpr f64 f64_1p2_2() noexcept { return 1.2; }
inline constexpr f64 f64_1p4_3() noexcept { return 1.4; }
inline constexpr f64 f64_1p2_3() noexcept { return 1.2; }
inline constexpr f64 f64_1p1_3() noexcept { return 1.1; }
inline constexpr f64 f64_0p02_4() noexcept { return 0.02; }
inline constexpr f64 f64_0p5_22() noexcept { return 0.5; }
inline constexpr f64 f64_5_3() noexcept { return 5.0; }
inline constexpr f64 f64_150() noexcept { return 150.0; }
inline constexpr f64 f64_minus_280_2() noexcept { return -280.0; }
inline constexpr f64 f64_12() noexcept { return 12.0; }
inline constexpr f64 f64_19() noexcept { return 19.0; }
inline constexpr f64 f64_0p8_3() noexcept { return 0.8; }
inline constexpr f64 f64_0p1_5() noexcept { return 0.1; }
inline constexpr f64 f64_180_2() noexcept { return 180.0; }
inline constexpr f64 f64_0p9() noexcept { return 0.9; }
inline constexpr f64 f64_280_4() noexcept { return 280.0; }
inline Ref<f64> f64_280_5() { return *P<f64>(addr::f64_280_5); }
inline constexpr f64 f64_400_2() noexcept { return 400.0; }
inline constexpr f64 f64_1p3() noexcept { return 1.3; }
inline Ref<f64> f64_pi() { return *P<f64>(addr::f64_pi); }
inline constexpr f64 f64_2_pi_4() noexcept { return 6.28318530717958647692; }
inline Ref<f64> f64_minus_3p141592653589793() { return *P<f64>(addr::f64_minus_3p141592653589793); }
inline constexpr f64 f64_2_pi_5() noexcept { return 6.28318530717958647692; }
inline constexpr f64 f64_pi_over_2_4() noexcept { return 3.14159265358979323846 / 2.0; }
inline constexpr f64 f64_0p005() noexcept { return 0.005; }
inline Ref<f64> f64_0p5_23() { return *P<f64>(addr::f64_0p5_23); }
inline constexpr f64 f64_pi_over_180() noexcept { return 3.14159265358979323846 / 180.0; }
inline constexpr f64 f64_50_3() noexcept { return 50.0; }
inline Ref<f64> f64_30() { return *P<f64>(addr::f64_30); }
inline constexpr f64 f64_pi_over_180_2() noexcept { return 3.14159265358979323846 / 180.0; }
inline constexpr f64 f64_pi_over_180_3() noexcept { return 3.14159265358979323846 / 180.0; }
inline constexpr f64 f64_2_pi_6() noexcept { return 6.28318530717958647692; }
inline constexpr f64 f64_2_pi_7() noexcept { return 6.28318530717958647692; }
inline Ref<f64> f64_0p5_24() { return *P<f64>(addr::f64_0p5_24); }
inline constexpr f64 f64_120_2() noexcept { return 120.0; }
inline constexpr f64 f64_250() noexcept { return 250.0; }
inline constexpr f64 f64_280_6() noexcept { return 280.0; }
inline constexpr f64 f64_280_7() noexcept { return 280.0; }
inline constexpr f64 f64_280_8() noexcept { return 280.0; }
inline constexpr f64 f64_0p9_2() noexcept { return 0.9; }
inline constexpr f64 f64_0p9_3() noexcept { return 0.9; }
inline constexpr f64 f64_0p93969262() noexcept { return 0.93969262; }
inline constexpr f64 f64_0p707106781() noexcept { return 0.707106781; }
inline constexpr f64 f64_0p37() noexcept { return 0.37; }
inline constexpr f64 f64_0p5_25() noexcept { return 0.5; }
inline constexpr f64 f64_50_4() noexcept { return 50.0; }
inline constexpr f64 f64_0p01_2() noexcept { return 0.01; }
inline constexpr f64 f64_100_3() noexcept { return 100.0; }
inline constexpr f64 f64_350() noexcept { return 350.0; }
inline constexpr f64 f64_149() noexcept { return 149.0; }
inline constexpr f64 f64_218() noexcept { return 218.0; }
inline constexpr f64 f64_minus_3() noexcept { return -3.0; }
inline constexpr f64 f64_100_4() noexcept { return 100.0; }
inline constexpr f64 f64_308() noexcept { return 308.0; }
inline constexpr f64 f64_300() noexcept { return 300.0; }
inline constexpr f64 f64_120_3() noexcept { return 120.0; }
inline constexpr f64 f64_120_4() noexcept { return 120.0; }
inline constexpr f64 f64_170() noexcept { return 170.0; }
inline constexpr f64 f64_170_2() noexcept { return 170.0; }
inline constexpr f64 f64_170_3() noexcept { return 170.0; }
inline constexpr f64 f64_130() noexcept { return 130.0; }
inline constexpr f64 f64_130_2() noexcept { return 130.0; }
inline constexpr f64 f64_160() noexcept { return 160.0; }
inline constexpr f64 f64_160_2() noexcept { return 160.0; }
inline constexpr f64 f64_160_3() noexcept { return 160.0; }
inline constexpr f64 f64_170_4() noexcept { return 170.0; }
inline constexpr f64 f64_0p8_4() noexcept { return 0.8; }
inline constexpr f64 f64_1p2_4() noexcept { return 1.2; }
inline constexpr f64 f64_0p8_5() noexcept { return 0.8; }
inline constexpr f64 f64_1p2_5() noexcept { return 1.2; }
inline constexpr f64 f64_200() noexcept { return 200.0; }
inline constexpr f64 f64_1p2_6() noexcept { return 1.2; }
inline constexpr f64 f64_1p75() noexcept { return 1.75; }
inline constexpr f64 f64_1p5_4() noexcept { return 1.5; }
inline constexpr f64 f64_1p25() noexcept { return 1.25; }
inline constexpr f64 f64_1p15() noexcept { return 1.15; }
inline constexpr f64 f64_1p3_2() noexcept { return 1.3; }
inline constexpr f64 f64_1p5_5() noexcept { return 1.5; }
inline constexpr f64 f64_100_5() noexcept { return 100.0; }
inline constexpr f64 f64_1p5_6() noexcept { return 1.5; }
inline constexpr f64 f64_0p5_26() noexcept { return 0.5; }
inline constexpr f64 f64_160_4() noexcept { return 160.0; }
inline constexpr f64 f64_160_5() noexcept { return 160.0; }
inline constexpr f64 f64_200_2() noexcept { return 200.0; }
inline constexpr f64 f64_160_6() noexcept { return 160.0; }
inline constexpr f64 f64_160_7() noexcept { return 160.0; }
inline constexpr f64 f64_250_2() noexcept { return 250.0; }
inline constexpr f64 f64_160_8() noexcept { return 160.0; }
inline constexpr f64 f64_130_3() noexcept { return 130.0; }
inline constexpr f64 f64_160_9() noexcept { return 160.0; }
inline constexpr f64 f64_220() noexcept { return 220.0; }
inline constexpr f64 f64_170_5() noexcept { return 170.0; }
inline constexpr f64 f64_130_4() noexcept { return 130.0; }
inline constexpr f64 f64_160_10() noexcept { return 160.0; }
inline constexpr f64 f64_160_11() noexcept { return 160.0; }
inline constexpr f64 f64_160_12() noexcept { return 160.0; }
inline constexpr f64 f64_200_3() noexcept { return 200.0; }
inline constexpr f64 f64_160_13() noexcept { return 160.0; }
inline constexpr f64 f64_160_14() noexcept { return 160.0; }
inline constexpr f64 f64_160_15() noexcept { return 160.0; }
inline constexpr f64 f64_160_16() noexcept { return 160.0; }
inline constexpr f64 f64_160_17() noexcept { return 160.0; }
inline constexpr f64 f64_170_6() noexcept { return 170.0; }
inline constexpr f64 f64_170_7() noexcept { return 170.0; }
inline constexpr f64 f64_170_8() noexcept { return 170.0; }
inline constexpr f64 f64_130_5() noexcept { return 130.0; }
inline constexpr f64 f64_170_9() noexcept { return 170.0; }
inline constexpr f64 f64_170_10() noexcept { return 170.0; }
inline constexpr f64 f64_530() noexcept { return 530.0; }
inline constexpr f64 f64_50_5() noexcept { return 50.0; }
inline constexpr f64 f64_530_2() noexcept { return 530.0; }
inline constexpr f64 f64_300_2() noexcept { return 300.0; }
inline constexpr f64 f64_0p1_6() noexcept { return 0.1; }
inline constexpr f64 f64_150_2() noexcept { return 150.0; }
inline constexpr f64 f64_215() noexcept { return 215.0; }
inline constexpr f64 f64_0p2_2() noexcept { return 0.2; }
inline constexpr f64 f64_300_3() noexcept { return 300.0; }
inline constexpr f64 f64_150_3() noexcept { return 150.0; }
inline constexpr f64 f64_215_2() noexcept { return 215.0; }
inline constexpr f64 f64_215_3() noexcept { return 215.0; }
inline constexpr f64 f64_230() noexcept { return 230.0; }
inline constexpr f64 f64_530_3() noexcept { return 530.0; }
inline constexpr f64 f64_170_11() noexcept { return 170.0; }
inline constexpr f64 f64_200_4() noexcept { return 200.0; }
inline constexpr f64 f64_175() noexcept { return 175.0; }
inline constexpr f64 f64_1p2_7() noexcept { return 1.2; }
inline constexpr f64 f64_1p15_2() noexcept { return 1.15; }
inline constexpr f64 f64_1p3_3() noexcept { return 1.3; }
inline constexpr f64 f64_200_5() noexcept { return 200.0; }
inline constexpr f64 f64_1p2_8() noexcept { return 1.2; }
inline constexpr f64 f64_1p35() noexcept { return 1.35; }
inline constexpr f64 f64_170_12() noexcept { return 170.0; }
inline constexpr f64 f64_160_18() noexcept { return 160.0; }
inline constexpr f64 f64_170_13() noexcept { return 170.0; }
inline constexpr f64 f64_160_19() noexcept { return 160.0; }
inline constexpr f64 f64_160_20() noexcept { return 160.0; }
inline constexpr f64 f64_170_14() noexcept { return 170.0; }
inline constexpr f64 f64_130_6() noexcept { return 130.0; }
inline constexpr f64 f64_170_15() noexcept { return 170.0; }
inline constexpr f64 f64_130_7() noexcept { return 130.0; }
inline constexpr f64 f64_170_16() noexcept { return 170.0; }
inline constexpr f64 f64_160_21() noexcept { return 160.0; }
inline constexpr f64 f64_170_17() noexcept { return 170.0; }
inline constexpr f64 f64_130_8() noexcept { return 130.0; }
inline constexpr f64 f64_170_18() noexcept { return 170.0; }
inline constexpr f64 f64_130_9() noexcept { return 130.0; }
inline constexpr f64 f64_50_6() noexcept { return 50.0; }
inline constexpr f64 f64_380() noexcept { return 380.0; }
inline constexpr f64 f64_200_6() noexcept { return 200.0; }
inline constexpr f64 f64_200_7() noexcept { return 200.0; }
inline constexpr f64 f64_250_3() noexcept { return 250.0; }
inline constexpr f64 f64_250_4() noexcept { return 250.0; }
inline constexpr f64 f64_200_8() noexcept { return 200.0; }
inline constexpr f64 f64_250_5() noexcept { return 250.0; }
inline constexpr f64 f64_60() noexcept { return 60.0; }
inline constexpr f64 f64_250_6() noexcept { return 250.0; }
inline constexpr f64 f64_60_2() noexcept { return 60.0; }
inline constexpr f64 f64_50_7() noexcept { return 50.0; }
inline constexpr f64 f64_60_3() noexcept { return 60.0; }
inline constexpr f64 f64_90_6() noexcept { return 90.0; }
inline constexpr f64 f64_1p5_7() noexcept { return 1.5; }
inline constexpr f64 f64_1p5_8() noexcept { return 1.5; }
inline constexpr f64 f64_130_10() noexcept { return 130.0; }
inline constexpr f64 f64_130_11() noexcept { return 130.0; }
inline constexpr f64 f64_130_12() noexcept { return 130.0; }
inline constexpr f64 f64_130_13() noexcept { return 130.0; }
inline constexpr f64 f64_200_9() noexcept { return 200.0; }
inline constexpr f64 f64_200_10() noexcept { return 200.0; }
inline constexpr f64 f64_200_11() noexcept { return 200.0; }
inline constexpr f64 f64_160_22() noexcept { return 160.0; }
inline constexpr f64 f64_130_14() noexcept { return 130.0; }
inline constexpr f64 f64_200_12() noexcept { return 200.0; }
inline constexpr f64 f64_160_23() noexcept { return 160.0; }
inline constexpr f64 f64_180_3() noexcept { return 180.0; }
inline constexpr f64 f64_130_15() noexcept { return 130.0; }
inline constexpr f64 f64_160_24() noexcept { return 160.0; }
inline constexpr f64 f64_180_4() noexcept { return 180.0; }
inline Ref<f64> f64_130_16() { return *P<f64>(addr::f64_130_16); }
inline Ref<f64> f64_130_17() { return *P<f64>(addr::f64_130_17); }
inline constexpr f64 f64_130_18() noexcept { return 130.0; }
inline constexpr f64 f64_250_7() noexcept { return 250.0; }
inline constexpr f64 f64_140() noexcept { return 140.0; }
inline constexpr f64 f64_180_5() noexcept { return 180.0; }
inline constexpr f64 f64_180_6() noexcept { return 180.0; }
inline constexpr f64 f64_170_19() noexcept { return 170.0; }
inline constexpr f64 f64_170_20() noexcept { return 170.0; }
inline constexpr f64 f64_170_21() noexcept { return 170.0; }
inline constexpr f64 f64_130_19() noexcept { return 130.0; }
inline constexpr f64 f64_130_20() noexcept { return 130.0; }
inline constexpr f64 f64_160_25() noexcept { return 160.0; }
inline constexpr f64 f64_160_26() noexcept { return 160.0; }
inline constexpr f64 f64_160_27() noexcept { return 160.0; }
inline constexpr f64 f64_130_21() noexcept { return 130.0; }
inline constexpr f64 f64_130_22() noexcept { return 130.0; }
inline constexpr f64 f64_130_23() noexcept { return 130.0; }
inline constexpr f64 f64_30_2() noexcept { return 30.0; }
inline constexpr f64 f64_100_6() noexcept { return 100.0; }
inline constexpr f64 f64_230_2() noexcept { return 230.0; }
inline Ref<f64> f64_230_3() { return *P<f64>(addr::f64_230_3); }
inline constexpr f64 f64_0p001() noexcept { return 0.001; }
inline constexpr f64 f64_1_25() noexcept { return 1.0; }
inline constexpr f64 f64_0p5_27() noexcept { return 0.5; }
inline constexpr f64 f64_200_13() noexcept { return 200.0; }
inline constexpr f64 f64_530_4() noexcept { return 530.0; }
inline Ref<f64> f64_160_28() { return *P<f64>(addr::f64_160_28); }
inline constexpr f64 f64_170_22() noexcept { return 170.0; }
inline constexpr f64 f64_160_29() noexcept { return 160.0; }
inline constexpr f64 f64_170_23() noexcept { return 170.0; }
inline constexpr f64 f64_15() noexcept { return 15.0; }
inline constexpr f64 f64_170_24() noexcept { return 170.0; }
inline constexpr f64 f64_130_24() noexcept { return 130.0; }
inline constexpr f64 f64_170_25() noexcept { return 170.0; }
inline constexpr f64 f64_160_30() noexcept { return 160.0; }
inline constexpr f64 f64_170_26() noexcept { return 170.0; }
inline constexpr f64 f64_170_27() noexcept { return 170.0; }
inline constexpr f64 f64_185() noexcept { return 185.0; }
inline constexpr f64 f64_170_28() noexcept { return 170.0; }
inline constexpr f64 f64_25() noexcept { return 25.0; }
inline constexpr f64 f64_170_29() noexcept { return 170.0; }
inline constexpr f64 f64_15_2() noexcept { return 15.0; }
inline constexpr f64 f64_170_30() noexcept { return 170.0; }
inline constexpr f64 f64_25_2() noexcept { return 25.0; }
inline constexpr f64 f64_260() noexcept { return 260.0; }
inline constexpr f64 f64_210() noexcept { return 210.0; }
inline constexpr f64 f64_210_2() noexcept { return 210.0; }
inline constexpr f64 f64_200_14() noexcept { return 200.0; }
inline constexpr f64 f64_150_4() noexcept { return 150.0; }
inline constexpr f64 f64_130_25() noexcept { return 130.0; }
inline constexpr f64 f64_510() noexcept { return 510.0; }
inline constexpr f64 f64_230_4() noexcept { return 230.0; }
inline constexpr f64 f64_280_9() noexcept { return 280.0; }
inline constexpr f64 f64_1p15_3() noexcept { return 1.15; }
inline constexpr f64 f64_1p2_9() noexcept { return 1.2; }
inline constexpr f64 f64_1p25_2() noexcept { return 1.25; }
inline constexpr f64 f64_1p3_4() noexcept { return 1.3; }
inline constexpr f64 f64_1p2_10() noexcept { return 1.2; }
inline constexpr f64 f64_170_31() noexcept { return 170.0; }
inline constexpr f64 f64_100_7() noexcept { return 100.0; }
inline constexpr f64 f64_170_32() noexcept { return 170.0; }
inline constexpr f64 f64_170_33() noexcept { return 170.0; }
inline constexpr f64 f64_160_31() noexcept { return 160.0; }
inline constexpr f64 f64_160_32() noexcept { return 160.0; }
inline constexpr f64 f64_180_7() noexcept { return 180.0; }
inline constexpr f64 f64_160_33() noexcept { return 160.0; }
inline constexpr f64 f64_160_34() noexcept { return 160.0; }
inline constexpr f64 f64_230_5() noexcept { return 230.0; }
inline constexpr f64 f64_530_5() noexcept { return 530.0; }
inline constexpr f64 f64_30_3() noexcept { return 30.0; }
inline constexpr f64 f64_30_4() noexcept { return 30.0; }
inline Ref<f64> f64_180_8() { return *P<f64>(addr::f64_180_8); }
inline constexpr f64 f64_180_9() noexcept { return 180.0; }
inline constexpr f64 f64_100_8() noexcept { return 100.0; }
inline Ref<f64> f64_170_34() { return *P<f64>(addr::f64_170_34); }
inline constexpr f64 f64_100_9() noexcept { return 100.0; }
inline constexpr f64 f64_100_10() noexcept { return 100.0; }
inline constexpr f64 f64_50_8() noexcept { return 50.0; }
inline constexpr f64 f64_75() noexcept { return 75.0; }
inline constexpr f64 f64_220_2() noexcept { return 220.0; }
inline constexpr f64 f64_20() noexcept { return 20.0; }
inline constexpr f64 f64_160_35() noexcept { return 160.0; }
inline constexpr f64 f64_1p2_11() noexcept { return 1.2; }
inline constexpr f64 f64_1p15_4() noexcept { return 1.15; }
inline constexpr f64 f64_160_36() noexcept { return 160.0; }
inline constexpr f64 f64_130_26() noexcept { return 130.0; }
inline constexpr f64 f64_160_37() noexcept { return 160.0; }
inline constexpr f64 f64_160_38() noexcept { return 160.0; }
inline constexpr f64 f64_380_2() noexcept { return 380.0; }
inline constexpr f64 f64_160_39() noexcept { return 160.0; }
inline constexpr f64 f64_10() noexcept { return 10.0; }
inline constexpr f64 f64_160_40() noexcept { return 160.0; }
inline constexpr f64 f64_80() noexcept { return 80.0; }
inline constexpr f64 f64_260_2() noexcept { return 260.0; }
inline constexpr f64 f64_50_9() noexcept { return 50.0; }
inline constexpr f64 f64_minus_50() noexcept { return -50.0; }
inline constexpr f64 f64_50_10() noexcept { return 50.0; }
inline constexpr f64 f64_minus_50_2() noexcept { return -50.0; }
inline constexpr f64 f64_minus_100() noexcept { return -100.0; }
inline constexpr f64 f64_minus_100_2() noexcept { return -100.0; }
inline constexpr f64 f64_100_11() noexcept { return 100.0; }
inline constexpr f64 f64_100_12() noexcept { return 100.0; }
inline constexpr f64 f64_150_5() noexcept { return 150.0; }
inline constexpr f64 f64_0p01_3() noexcept { return 0.01; }
inline constexpr f64 f64_120_5() noexcept { return 120.0; }
inline constexpr f64 f64_0p2_3() noexcept { return 0.2; }
inline constexpr f64 f64_30_5() noexcept { return 30.0; }
inline constexpr f64 f64_50_11() noexcept { return 50.0; }
inline constexpr f64 f64_100_13() noexcept { return 100.0; }
inline constexpr f64 f64_30_6() noexcept { return 30.0; }
inline constexpr f64 f64_460() noexcept { return 460.0; }
inline constexpr f64 f64_60_4() noexcept { return 60.0; }
inline constexpr f64 f64_200_15() noexcept { return 200.0; }
inline Ref<f64> f64_560() { return *P<f64>(addr::f64_560); }
inline constexpr f64 f64_minus_230() noexcept { return -230.0; }
inline constexpr f64 f64_230_6() noexcept { return 230.0; }
inline constexpr f64 f64_minus_230_2() noexcept { return -230.0; }
inline constexpr f64 f64_170_35() noexcept { return 170.0; }
inline constexpr f64 f64_100_14() noexcept { return 100.0; }
inline constexpr f64 f64_60_5() noexcept { return 60.0; }
inline constexpr f64 f64_60_6() noexcept { return 60.0; }
inline constexpr f64 f64_60_7() noexcept { return 60.0; }
inline constexpr f64 f64_100_15() noexcept { return 100.0; }
inline constexpr f64 f64_200_16() noexcept { return 200.0; }
inline constexpr f64 f64_260_3() noexcept { return 260.0; }
inline constexpr f64 f64_130_27() noexcept { return 130.0; }
inline constexpr f64 f64_0p29454545454545455() noexcept { return 0.29454545454545455; }
inline constexpr f64 f64_185_2() noexcept { return 185.0; }
inline constexpr f64 f64_175_2() noexcept { return 175.0; }
inline constexpr f64 f64_175_3() noexcept { return 175.0; }
inline constexpr f64 f64_175_4() noexcept { return 175.0; }
inline constexpr f64 f64_175_5() noexcept { return 175.0; }
inline Ref<f64> f64_75_2() { return *P<f64>(addr::f64_75_2); }
inline constexpr f64 f64_130_28() noexcept { return 130.0; }
inline Ref<f64> f64_minus_180_2() { return *P<f64>(addr::f64_minus_180_2); }
inline constexpr f64 f64_minus_180_3() noexcept { return -180.0; }
inline constexpr f64 f64_180_10() noexcept { return 180.0; }
inline constexpr f64 f64_minus_180_4() noexcept { return -180.0; }
inline Ref<f64> f64_280_10() { return *P<f64>(addr::f64_280_10); }
inline Ref<f64> f64_100_16() { return *P<f64>(addr::f64_100_16); }
inline constexpr f64 f64_70() noexcept { return 70.0; }
inline constexpr f64 f64_70_2() noexcept { return 70.0; }
inline constexpr f64 f64_150_6() noexcept { return 150.0; }
inline constexpr f64 f64_140_2() noexcept { return 140.0; }
inline constexpr f64 f64_120_6() noexcept { return 120.0; }
inline Ref<f64> f64_70_3() { return *P<f64>(addr::f64_70_3); }
inline constexpr f64 f64_70_4() noexcept { return 70.0; }
inline constexpr f64 f64_170_36() noexcept { return 170.0; }
inline constexpr f64 f64_200_17() noexcept { return 200.0; }
inline constexpr f64 f64_560_2() noexcept { return 560.0; }
inline constexpr f64 f64_170_37() noexcept { return 170.0; }
inline Ref<f64> f64_160_41() { return *P<f64>(addr::f64_160_41); }
inline Ref<f64> f64_180_11() { return *P<f64>(addr::f64_180_11); }
inline constexpr f64 f64_120_7() noexcept { return 120.0; }
inline constexpr f64 f64_minus_0p642787609() noexcept { return -0.642787609; }
inline constexpr f64 f64_150_7() noexcept { return 150.0; }
inline constexpr f64 f64_150_8() noexcept { return 150.0; }
inline constexpr f64 f64_minus_150() noexcept { return -150.0; }
inline constexpr f64 f64_12_2() noexcept { return 12.0; }
inline constexpr f64 f64_75p26911943162372() noexcept { return 75.26911943162372; }
inline constexpr f64 f64_175p26911943162372() noexcept { return 175.26911943162372; }
inline constexpr f64 f64_minus_0p999390827() noexcept { return -0.999390827; }
inline constexpr f64 f64_minus_0p642787609_2() noexcept { return -0.642787609; }
inline constexpr f64 f64_130_29() noexcept { return 130.0; }
inline constexpr f64 f64_180_12() noexcept { return 180.0; }
inline constexpr f64 f64_130_30() noexcept { return 130.0; }
inline constexpr f64 f64_180_13() noexcept { return 180.0; }
inline constexpr f64 f64_minus_130() noexcept { return -130.0; }
inline constexpr f64 f64_minus_180_5() noexcept { return -180.0; }
inline constexpr f64 f64_180_14() noexcept { return 180.0; }
inline constexpr f64 f64_50_12() noexcept { return 50.0; }
inline constexpr f64 f64_0p01_4() noexcept { return 0.01; }
inline constexpr f64 f64_1p2_12() noexcept { return 1.2; }
inline constexpr f64 f64_1p5_9() noexcept { return 1.5; }
inline constexpr f64 f64_0p65() noexcept { return 0.65; }
inline constexpr f64 f64_1_26() noexcept { return 1.0; }
inline constexpr f64 f64_1_27() noexcept { return 1.0; }
inline constexpr f64 f64_1000_2() noexcept { return 1000.0; }
inline constexpr f64 f64_1000_3() noexcept { return 1000.0; }
inline constexpr f64 f64_1_28() noexcept { return 1.0; }
inline constexpr f64 f64_1000_4() noexcept { return 1000.0; }
inline constexpr f64 f64_1p25_3() noexcept { return 1.25; }
inline constexpr f64 f64_10_2() noexcept { return 10.0; }
inline constexpr f64 f64_0p707106781_2() noexcept { return 0.707106781; }
inline constexpr f64 f64_100_17() noexcept { return 100.0; }
inline constexpr f64 f64_minus_0p707106781() noexcept { return -0.707106781; }
inline constexpr f64 f64_minus_125() noexcept { return -125.0; }
inline constexpr f64 f64_minus_125_2() noexcept { return -125.0; }
inline constexpr f64 f64_125() noexcept { return 125.0; }
inline constexpr f64 f64_minus_0p707106781_2() noexcept { return -0.707106781; }
inline constexpr f64 f64_1p25_4() noexcept { return 1.25; }
inline constexpr f64 f64_320() noexcept { return 320.0; }
inline constexpr f64 f64_400_3() noexcept { return 400.0; }
inline constexpr f64 f64_1000_5() noexcept { return 1000.0; }
inline constexpr f64 f64_minus_140() noexcept { return -140.0; }
inline constexpr f64 f64_140_3() noexcept { return 140.0; }
inline constexpr f64 f64_185_3() noexcept { return 185.0; }
inline constexpr f64 f64_185_4() noexcept { return 185.0; }
inline constexpr f64 f64_minus_185() noexcept { return -185.0; }
inline constexpr f64 f64_minus_185_2() noexcept { return -185.0; }
inline constexpr f64 f64_10_3() noexcept { return 10.0; }
inline constexpr f64 f64_0p5_28() noexcept { return 0.5; }
inline constexpr f64 f64_126() noexcept { return 126.0; }
inline constexpr f64 f64_460_2() noexcept { return 460.0; }
inline constexpr f64 f64_460_3() noexcept { return 460.0; }
inline Ref<f32> f32_minus_100() { return *P<f32>(addr::f32_minus_100); }
inline Ref<f32> f32_150() { return *P<f32>(addr::f32_150); }
inline Ref<f32> f32_1800() { return *P<f32>(addr::f32_1800); }
inline constexpr f64 f64_150_9() noexcept { return 150.0; }
inline constexpr f64 f64_66() noexcept { return 66.0; }
inline constexpr f64 f64_200_18() noexcept { return 200.0; }
inline constexpr f64 f64_160_42() noexcept { return 160.0; }
inline constexpr f64 f64_180_15() noexcept { return 180.0; }
inline constexpr f64 f64_180_16() noexcept { return 180.0; }
inline constexpr f64 f64_100_18() noexcept { return 100.0; }
inline constexpr f64 f64_0p75() noexcept { return 0.75; }
inline constexpr f64 f64_0p707106781_3() noexcept { return 0.707106781; }
inline constexpr f64 f64_180_17() noexcept { return 180.0; }
inline constexpr f64 f64_90_7() noexcept { return 90.0; }
inline constexpr f64 f64_320_2() noexcept { return 320.0; }
inline constexpr f64 f64_0p8_6() noexcept { return 0.8; }
inline constexpr f64 f64_0p087890625_6() noexcept { return 0.087890625; }
inline constexpr f64 f64_minus_3_2() noexcept { return -3.0; }
inline constexpr f64 f64_10_4() noexcept { return 10.0; }
inline constexpr f64 f64_minus_3_3() noexcept { return -3.0; }
inline constexpr f64 f64_10_5() noexcept { return 10.0; }
inline constexpr f64 f64_minus_3_4() noexcept { return -3.0; }
inline constexpr f64 f64_10_6() noexcept { return 10.0; }
inline constexpr f64 f64_30_7() noexcept { return 30.0; }
inline constexpr f64 f64_20_2() noexcept { return 20.0; }
inline constexpr f64 f64_minus_1_3() noexcept { return -1.0; }
inline constexpr f64 f64_15_3() noexcept { return 15.0; }
inline constexpr f64 f64_0p98() noexcept { return 0.98; }
inline constexpr f64 f64_0p0015339807878856412() noexcept { return 0.0015339807878856412; }
inline constexpr f64 f64_651p8986469044033() noexcept { return 651.8986469044033; }
inline constexpr f64 f64_1_29() noexcept { return 1.0; }
inline constexpr f64 f64_0p25() noexcept { return 0.25; }
inline constexpr f64 f64_29p7() noexcept { return 29.7; }
inline constexpr f64 f64_0p5_29() noexcept { return 0.5; }
inline constexpr f64 f64_0p25_2() noexcept { return 0.25; }
inline constexpr f64 f64_29p7_2() noexcept { return 29.7; }
inline constexpr f64 f64_0p5_30() noexcept { return 0.5; }
inline constexpr f64 f64_0p999390827() noexcept { return 0.999390827; }
inline constexpr f64 f64_0p034899496() noexcept { return 0.034899496; }
inline constexpr f64 f64_1p02() noexcept { return 1.02; }
inline constexpr f64 f64_1_30() noexcept { return 1.0; }
inline constexpr f64 f64_0p087890625_7() noexcept { return 0.087890625; }
inline constexpr f64 f64_8_2() noexcept { return 8.0; }
inline constexpr f64 f64_minus_8() noexcept { return -8.0; }
inline constexpr f64 f64_67p5() noexcept { return 67.5; }
inline constexpr f64 f64_minus_67p5() noexcept { return -67.5; }
inline constexpr f64 f64_1p25_5() noexcept { return 1.25; }
inline constexpr f64 f64_0p087890625_8() noexcept { return 0.087890625; }
inline constexpr f64 f64_4_2() noexcept { return 4.0; }
inline constexpr f64 f64_minus_4() noexcept { return -4.0; }
inline constexpr f64 f64_30_8() noexcept { return 30.0; }
inline constexpr f64 f64_minus_30() noexcept { return -30.0; }
inline Ref<f64> f64_15_4() { return *P<f64>(addr::f64_15_4); }
inline constexpr f64 f64_15_5() noexcept { return 15.0; }
inline constexpr f64 f64_15_6() noexcept { return 15.0; }
inline constexpr f64 f64_15_7() noexcept { return 15.0; }
inline constexpr f64 f64_0p707106781_4() noexcept { return 0.707106781; }
inline constexpr f64 f64_0p125() noexcept { return 0.125; }
inline constexpr f64 f64_0p5_31() noexcept { return 0.5; }
inline constexpr f64 f64_0p5_32() noexcept { return 0.5; }
inline constexpr f64 f64_0p16666666666666666_3() noexcept { return 0.16666666666666666; }
inline constexpr f64 f64_1_31() noexcept { return 1.0; }
inline constexpr f64 f64_1_32() noexcept { return 1.0; }
inline constexpr f64 f64_0p5_33() noexcept { return 0.5; }
inline constexpr f64 f64_minus_230_3() noexcept { return -230.0; }
inline constexpr f64 f64_230_7() noexcept { return 230.0; }
inline constexpr f64 f64_125_2() noexcept { return 125.0; }
inline constexpr f64 f64_minus_125_3() noexcept { return -125.0; }
inline constexpr f64 f64_125_3() noexcept { return 125.0; }
inline constexpr f64 f64_1_33() noexcept { return 1.0; }
inline constexpr f64 f64_0p016666666666666666() noexcept { return 0.016666666666666666; }
inline constexpr f64 f64_1_34() noexcept { return 1.0; }
inline constexpr f64 f64_400_4() noexcept { return 400.0; }
inline constexpr f64 f64_25_3() noexcept { return 25.0; }
inline constexpr f64 f64_185_5() noexcept { return 185.0; }
inline constexpr f64 f64_50_13() noexcept { return 50.0; }
inline constexpr f64 f64_50_14() noexcept { return 50.0; }
inline constexpr f64 f64_185_6() noexcept { return 185.0; }
inline constexpr f64 f64_50_15() noexcept { return 50.0; }
inline constexpr f64 f64_50_16() noexcept { return 50.0; }
inline constexpr f64 f64_230_8() noexcept { return 230.0; }
inline Ref<f64> f64_20_3() { return *P<f64>(addr::f64_20_3); }
inline Ref<f64> f64_minus_20() { return *P<f64>(addr::f64_minus_20); }
inline constexpr f64 f64_130_31() noexcept { return 130.0; }
inline constexpr f64 f64_23p7() noexcept { return 23.7; }
inline constexpr f64 f64_90_8() noexcept { return 90.0; }
inline constexpr f64 f64_23p7_2() noexcept { return 23.7; }
inline constexpr f64 f64_minus_90() noexcept { return -90.0; }
inline constexpr f64 f64_280_11() noexcept { return 280.0; }
inline constexpr f64 f64_23p7_3() noexcept { return 23.7; }
inline constexpr f64 f64_230_9() noexcept { return 230.0; }
inline constexpr f64 f64_23p7_4() noexcept { return 23.7; }
inline constexpr f64 f64_230_10() noexcept { return 230.0; }
inline constexpr f64 f64_280_12() noexcept { return 280.0; }
inline constexpr f64 f64_23p7_5() noexcept { return 23.7; }
inline constexpr f64 f64_90_9() noexcept { return 90.0; }
inline constexpr f64 f64_0p5_34() noexcept { return 0.5; }
inline constexpr f64 f64_1p25_6() noexcept { return 1.25; }
inline constexpr f64 f64_1p25_7() noexcept { return 1.25; }
inline constexpr f64 f64_8_3() noexcept { return 8.0; }
inline constexpr f64 f64_6() noexcept { return 6.0; }
inline constexpr f64 f64_8_4() noexcept { return 8.0; }
inline constexpr f64 f64_6_2() noexcept { return 6.0; }
inline constexpr f64 f64_minus_3_5() noexcept { return -3.0; }
inline constexpr f64 f64_161p5() noexcept { return 161.5; }
inline constexpr f64 f64_1p25_8() noexcept { return 1.25; }
inline constexpr f64 f64_1p25_9() noexcept { return 1.25; }
inline constexpr f64 f64_1p25_10() noexcept { return 1.25; }
inline Ref<f64> f64_minus_0p173648177() { return *P<f64>(addr::f64_minus_0p173648177); }
inline constexpr f64 f64_175_6() noexcept { return 175.0; }
inline constexpr f64 f64_175_7() noexcept { return 175.0; }
inline constexpr f64 f64_minus_175() noexcept { return -175.0; }
inline constexpr f64 f64_minus_175_2() noexcept { return -175.0; }
inline constexpr f64 f64_120_8() noexcept { return 120.0; }
inline constexpr f64 f64_120_9() noexcept { return 120.0; }
inline constexpr f64 f64_85() noexcept { return 85.0; }
inline constexpr f64 f64_120_10() noexcept { return 120.0; }
inline constexpr f64 f64_120_11() noexcept { return 120.0; }
inline constexpr f64 f64_85_2() noexcept { return 85.0; }
inline constexpr f64 f64_120_12() noexcept { return 120.0; }
inline constexpr f64 f64_20_4() noexcept { return 20.0; }
inline constexpr f64 f64_50_17() noexcept { return 50.0; }
inline constexpr f64 f64_1_35() noexcept { return 1.0; }
inline constexpr f64 f64_1p5_10() noexcept { return 1.5; }
inline constexpr f64 f64_153() noexcept { return 153.0; }
inline constexpr f64 f64_minus_20_2() noexcept { return -20.0; }
inline constexpr f64 f64_225() noexcept { return 225.0; }
inline constexpr f64 f64_minus_225() noexcept { return -225.0; }
inline constexpr f64 f64_16_2() noexcept { return 16.0; }
inline constexpr f64 f64_11p377777777777778_2() noexcept { return 11.377777777777778; }
inline constexpr f64 f64_11p377777777777778_3() noexcept { return 11.377777777777778; }
inline constexpr f64 f64_0p65_2() noexcept { return 0.65; }
inline constexpr f64 f64_17() noexcept { return 17.0; }
inline constexpr f64 f64_0p013333333333333334() noexcept { return 0.013333333333333334; }
inline constexpr f64 f64_0p025_3() noexcept { return 0.025; }
inline constexpr f64 f64_0p16666666666666666_4() noexcept { return 0.16666666666666666; }
inline constexpr f64 f64_153_2() noexcept { return 153.0; }
inline constexpr f64 f64_1p25_11() noexcept { return 1.25; }
inline constexpr f64 f64_0p087890625_9() noexcept { return 0.087890625; }
inline constexpr f64 f64_90_10() noexcept { return 90.0; }
inline constexpr f64 f64_0p5_35() noexcept { return 0.5; }
inline constexpr f64 f64_0p5_36() noexcept { return 0.5; }
inline constexpr f64 f64_0p12121212121212122() noexcept { return 0.12121212121212122; }
inline constexpr f64 f64_0p01_5() noexcept { return 0.01; }
inline constexpr f64 f64_0p03333333333333333() noexcept { return 0.03333333333333333; }
inline constexpr f64 f64_0p5_37() noexcept { return 0.5; }
inline constexpr f64 f64_90_11() noexcept { return 90.0; }
inline constexpr f64 f64_10_7() noexcept { return 10.0; }
inline constexpr f64 f64_90_12() noexcept { return 90.0; }
inline constexpr f64 f64_45_2() noexcept { return 45.0; }
inline constexpr f64 f64_26() noexcept { return 26.0; }
inline constexpr f64 f64_28() noexcept { return 28.0; }
inline constexpr f64 f64_minus_30_2() noexcept { return -30.0; }
inline constexpr f64 f64_minus_28() noexcept { return -28.0; }
inline constexpr f64 f64_minus_21() noexcept { return -21.0; }
inline constexpr f64 f64_24() noexcept { return 24.0; }
inline constexpr f64 f64_1p5_11() noexcept { return 1.5; }
inline constexpr f64 f64_48() noexcept { return 48.0; }
inline constexpr f64 f64_0p000244140625() noexcept { return 0.000244140625; }
inline constexpr f64 f64_3_3() noexcept { return 3.0; }
inline constexpr f64 f64_6_3() noexcept { return 6.0; }
inline constexpr f64 f64_0p05() noexcept { return 0.05; }
inline constexpr f64 f64_minus_12() noexcept { return -12.0; }
inline constexpr f64 f64_180_18() noexcept { return 180.0; }
inline constexpr f64 f64_minus_132() noexcept { return -132.0; }
inline constexpr f64 f64_132() noexcept { return 132.0; }
inline constexpr f64 f64_0p007874015748031496() noexcept { return 0.007874015748031496; }
inline constexpr f64 f64_0p007874015748031496_2() noexcept { return 0.007874015748031496; }
inline constexpr f64 f64_131p6() noexcept { return 131.6; }
inline constexpr f64 f64_16_3() noexcept { return 16.0; }
inline constexpr f64 f64_131p6_2() noexcept { return 131.6; }
inline constexpr f64 f64_16_4() noexcept { return 16.0; }
inline constexpr f64 f64_0p007874015748031496_3() noexcept { return 0.007874015748031496; }
inline constexpr f64 f64_1p5_12() noexcept { return 1.5; }
inline constexpr f64 f64_0p5_38() noexcept { return 0.5; }
inline constexpr f64 f64_3_4() noexcept { return 3.0; }
inline constexpr f64 f64_1_36() noexcept { return 1.0; }
inline constexpr f64 f64_0p5_39() noexcept { return 0.5; }
inline constexpr f64 f64_21() noexcept { return 21.0; }
inline constexpr f64 f64_0p5_40() noexcept { return 0.5; }
inline constexpr f64 f64_21_2() noexcept { return 21.0; }
inline constexpr f64 f64_0p5_41() noexcept { return 0.5; }
inline constexpr f64 f64_21_3() noexcept { return 21.0; }
inline constexpr f64 f64_14() noexcept { return 14.0; }
inline constexpr f64 f64_0p25_3() noexcept { return 0.25; }
inline constexpr f64 f64_1p5_13() noexcept { return 1.5; }
inline constexpr f64 f64_17p5() noexcept { return 17.5; }
inline constexpr f64 f64_0p007874015748031496_4() noexcept { return 0.007874015748031496; }
inline constexpr f64 f64_14_2() noexcept { return 14.0; }
inline constexpr f64 f64_0p007874015748031496_5() noexcept { return 0.007874015748031496; }
inline constexpr f64 f64_14_3() noexcept { return 14.0; }
inline constexpr f64 f64_0p007874015748031496_6() noexcept { return 0.007874015748031496; }
inline constexpr f64 f64_0p7716535433070866() noexcept { return 0.7716535433070866; }
inline constexpr f64 f64_7_2() noexcept { return 7.0; }
inline constexpr f64 f64_0p12598425196850394() noexcept { return 0.12598425196850394; }
inline constexpr f64 f64_16_5() noexcept { return 16.0; }
inline constexpr f64 f64_0p007874015748031496_7() noexcept { return 0.007874015748031496; }
inline constexpr f64 f64_16_6() noexcept { return 16.0; }
inline constexpr f64 f64_0p007874015748031496_8() noexcept { return 0.007874015748031496; }
inline constexpr f64 f64_0p5625() noexcept { return 0.5625; }
inline constexpr f64 f64_0p6000000000000001() noexcept { return 0.6000000000000001; }
inline constexpr f64 f64_0p9_4() noexcept { return 0.9; }
inline constexpr f64 f64_64_2() noexcept { return 64.0; }
inline constexpr f64 f64_64_3() noexcept { return 64.0; }
inline constexpr f64 f64_minus_30_3() noexcept { return -30.0; }
inline constexpr f64 f64_28_2() noexcept { return 28.0; }
inline constexpr f64 f64_minus_28_2() noexcept { return -28.0; }
inline constexpr f64 f64_40() noexcept { return 40.0; }
inline constexpr f64 f64_minus_21_2() noexcept { return -21.0; }
inline constexpr f64 f64_1p5_14() noexcept { return 1.5; }
inline constexpr f64 f64_52() noexcept { return 52.0; }
inline constexpr f64 f64_0p5_42() noexcept { return 0.5; }
inline constexpr f64 f64_21_4() noexcept { return 21.0; }


// Phase B Wave 3: newly exposed Native Tier 1 scalar accessors (previously addr-only).
inline Cell<u8, CellMode::Native> attract_counter() { return Cell<u8, CellMode::Native>(&state::tier1().menu.attract_counter); }
inline Cell<s32, CellMode::Native> menu_overlay_active_slot() { return Cell<s32, CellMode::Native>(&state::tier1().menu.menu_overlay_active_slot); }
inline Cell<u32, CellMode::Native> match_phase_counter() { return Cell<u32, CellMode::Native>(&state::tier1().match_progress.match_phase_counter); }
inline Cell<s32, CellMode::Native> match_winner_override() { return Cell<s32, CellMode::Native>(&state::tier1().match_progress.match_winner_override); }
inline Cell<u16, CellMode::Native> audio_active_mask() { return Cell<u16, CellMode::Native>(&state::tier1().match_progress.audio_active_mask); }

} // namespace nm
