// nm_native_state.h -- Zero-initialized Tier 1 native host state aggregates (Step A1).
//
// Each field mirrors the exact scalar type declared in nm_globals.h (cross-checked at compile time
// in native_struct_checks.cpp). All Tier 1 scalars live exclusively in native host storage
// (CellMode::Native) and are read directly by host subsystems via nm::host::*().
#pragma once

#include <cstdint>
#include <type_traits>

namespace nm::state {

using s8 = std::int8_t;
using u8 = std::uint8_t;
using s16 = std::int16_t;
using u16 = std::uint16_t;
using s32 = std::int32_t;
using u32 = std::uint32_t;
using f32 = float;

// Phase B2: six-man engine counters and bookkeeping (0x807846C0..0x80784D15, 0x80194330).
// Note: six_display_list_table (0x80784CDC = SIX_RW_DLTAB) is Tier 3 (arcade_view.cpp) and stays
// outside Tier 1 until Phase E3.
struct SixManState {
    // 0x80784CEC: Native (Phase B Wave 1; initialized to 4 matching stock slot count).
    s32 six_current_count = 4;
    // Active overlay wrestler slot count (previously carried in MIPS $gp / ctx->r28).
    // Kept separate from six_current_count because dl_big_begin() temporarily overrides
    // six_current_count to 6 for large display-list buffers without changing the live
    // match slot count. Updated by six_rw_run_overlay alongside ctx->r28.
    s32 active_slot_count = 0;
    // 0x80784CE4: Native (Phase B Wave 1; initialized to 4 matching stock slot count).
    s32 six_match_count = 4;
    // 0x80784CD8: Native (Phase B Wave 1; initialized to 4 matching stock slot count).
    s32 rw_last_match_count = 4;
    // 0x80784CD4: Native (Phase B Wave 1).
    s32 rw_seq_lock = 0;
    // 0x80784D04: Native (Phase B Wave 1).
    s32 rw_cam_play = 0;
    // 0x80784D00: Native (Phase B Wave 1).
    s32 rw_cam_view = 0;
    // 0x80784CD0: Native-ready (0 outside host readers).
    s32 rw_rp_worthy = 0;
    // 0x80194330: Native-ready (0 outside host readers).
    s32 rw_wide_winner_bits = 0;
    // 0x807846C0: Native (Phase B Wave 1; 208.0f IEEE-754 bits = 0x43500000).
    s32 rw_clock_y = 0x43500000;
    // 0x807846C4: Native (Phase B Wave 1; 18.0f IEEE-754 bits = 0x41900000).
    s32 rw_rumble_count_y = 0x41900000;
    // 0x80784D10: Native-ready (0 outside host readers).
    s8 rw_results_columns_remapped = 0;
    // 0x80784D14: Native-ready (0 outside host readers).
    u8 rw_results_columns = 0;
    // 0x80784D15: Native-ready (0 outside host readers).
    u8 rw_column_cpu_ran_too = 0;
};

// Phase B3: menu navigation and front-end state.
struct MenuState {
    // 0x800457A0: Native (host readers use nm::host::front_end_mode()).
    s32 front_end_mode = 0;
    // 0x800457A4: Native (host readers use nm::host::menu_screen()).
    s16 menu_screen = 0;
    // 0x800457A6: Native-ready (0 outside host readers).
    s16 return_screen = 0;
    // 0x800457A8: Native-ready (0 outside host readers).
    u16 return_screen_cursor = 0;
    // 0x800457AA: Native-ready (0 outside host readers; addr-only u8 in nm_globals.h).
    u8 attract_counter = 0;
    // 0x800457AB: Native-ready (0 outside host readers).
    u8 front_end_started = 0;
    // 0x800457AC: Native-ready (0 outside host readers).
    s32 entrant_list_count = 0;
    // 0x8004597C: Native-ready (0 outside host readers).
    s32 current_player = 0;
    // 0x800A9578: Native-ready (0 outside host readers).
    s8 menu_context = 0;
    // 0x800A872C: Native (host readers use nm::host::front_end_sequence()).
    s32 front_end_sequence = 0;
    // 0x80147F28: Native-ready (0 outside host readers; addr-only s32 in nm_globals.h).
    s32 menu_overlay_active_slot = 0;
};

// Phase B4: match rules and setup scalars.
struct MatchSetupState {
    // 0x80097EC0: Native-ready (0 outside host readers; convert raw lift_read32 sites in Step A2 first).
    s32 match_flags = 0;
    // 0x800A957C: Native-ready (0 outside host readers).
    s32 match_type = 0;
    // 0x800A9950: Native-ready (0 outside host readers).
    s32 match_rules = 0;
    // 0x800BD5A0: Native-ready (0 outside host readers).
    u8 venue = 0;
    // 0x800A10F1: Native (host readers use nm::host::match_venue()).
    u8 match_venue = 0;
    // 0x800A9582: Native-ready (0 outside host readers).
    s16 picks_wanted = 0;
    // 0x800A958C: Native-ready (0 outside host readers).
    s16 mode_number = 0;
    // 0x8009FE6C: Native-ready (0 outside host readers).
    s8 time_limit = 0;
    // 0x800A9462: Native-ready (0 outside host readers).
    s8 count_out_kind = 0;
    // 0x8009FDEA: Native-ready (0 outside host readers).
    u16 locked_weapon_bits = 0;
    // 0x80097FD8: Native-ready (0 outside host readers).
    u8 venue_mode = 0;
    // 0x800BD948: Native-ready (0 outside host readers).
    s32 picks_placed = 0;
    // 0x800BD929: Native-ready (0 outside host readers).
    u8 tag_out_of_place_limit_choice = 0;
};

// Phase B5: match progress words and live match-state flags.
struct MatchProgressState {
    // 0x801591FC: Native-ready (0 outside host readers; addr-only u32 matching nm::consts::MatchPhase; convert raw sites in Step A2 first).
    u32 match_phase_counter = 0;
    // 0x80159628: Native-ready (0 outside host readers).
    s32 match_area = 0;
    // 0x800A10EC: Native-ready (0 outside host readers).
    s32 match_result_bits = 0;
    // 0x8016B650: Native-ready (0 outside host readers).
    u16 match_lock_bits = 0;
    // 0x8016B598: Native-ready (0 outside host readers).
    u8 match_start_flags = 0;
    // 0x8016B599: Native-ready (0 outside host readers).
    u8 match_fade_flags = 0;
    // 0x8009FE68: Native-ready (0 outside host readers).
    s32 match_event_bits = 0;
    // 0x801532C0: Native (host readers use nm::host::match_frames()).
    // Sentinel 0xFFFF outside a live match (ovl_e) so match_slots_after / teams_after run cleanly on exit.
    u16 match_frames = 0xFFFFu;
    // 0x80162A7C: Native (host readers use nm::host::scene_word()).
    s32 scene_word = 0;
    // 0x801591E8: Native-ready (0 outside host readers; addr-only s32 in nm_globals.h).
    s32 match_winner_override = 0;
    // 0x8008FA60: Native-ready (0 outside host readers).
    s32 winner_slot = 0;
    // 0x8007D798: Native-ready (0 outside host readers).
    s16 arena_area = 0;
    // 0x8009FDE0: Native (host readers use nm::host::audio_active_mask()).
    u16 audio_active_mask = 0;
    // 0x800A9352: Native (host readers use nm::host::arena_shake_offset()).
    s16 arena_shake_offset = 0;
};

// Phase B6a / Phase 104 Batch 1: camera mode selection words and pure-native camera float state.
// camera_perspective_matrix (0x80069850) and camera_look_at_matrix (0x80069890) remain in RDRAM.
struct CameraModeState {
    // 0x80159074: Native-ready (0 outside host readers).
    s16 camera_mode = 0;
    // 0x80151FF8: Native-ready (0 outside host readers).
    s16 pause_camera_mode = 0;
    // 0x800A946B: Native-ready (0 outside host readers).
    u8 camera_mode_option = 0;
    // 0x800A8968: Native-ready (0 outside host readers).
    s16 camera_area = 0;
    // 0x801594D2: Native-ready (0 outside host readers).
    s16 camera_shot = 0;
    // 0x80158FF4..0x8015900B: final per-frame match camera (eye_x..eye_z, target_x..target_z).
    f32 final_cam[6] = {};
    // 0x80159024..0x80159053: live camera state (0..5: eye/at) + shot target (6..11: shot_eye/shot_at).
    // 0x80159054..0x80159057 is a 4-byte gap before copy at 0x80159058.
    f32 state[12] = {};
    // 0x80159058..0x8015906F: staged camera copy (copy_eye_x..copy_at_z).
    f32 copy[6] = {};
    // 0x800698D0..0x800698E7: rendered eye & target written by view builders.
    f32 rendered_eye[3] = {};
    f32 rendered_target[3] = {};
    // 0x80104490..0x801044A7: front-end / entrance menu camera eye & target.
    f32 menu_eye[3] = {};
    f32 menu_target[3] = {};
};

// Phase B6b: instant-replay bookkeeping cursors (sample rings move in Phase C7).
struct ReplayBookkeepingState {
    // 0x801593F0: Native-ready (0 outside host readers).
    u32 replay_slot_a = 0;
    // 0x801593F4: Native-ready (0 outside host readers).
    s32 replay_slot_b = 0;
    // 0x801593F8: Native-ready (0 outside host readers).
    s32 replay_frame = 0;
    // 0x801593FC: Native-ready (0 outside host readers).
    s32 replay_length = 0;
    // 0x80159400: Native-ready (0 outside host readers).
    s32 finish_replay_frames_back = 0;
    // 0x80159404: Native-ready (0 outside host readers).
    s32 replay_ring_position = 0;
    // 0x80159408: Native-ready (0 outside host readers).
    s32 replay_start_position = 0;
    // 0x8015940C: Native-ready (0 outside host readers).
    s32 replay_end_position = 0;
    // 0x80159410: Native-ready (0 outside host readers).
    s32 replay_camera_word = 0;
    // 0x80159414: Native-ready (0 outside host readers).
    s32 replay_kind = 0;
};

// Phase B Wave 4: MatchLifecycleState (16 standalone overlay-BSS scalars).
struct MatchLifecycleState {
    // 0x80151ED0: Native (Phase B Wave 4).
    s8 match_fading_in = 0;
    // 0x80151ED1: Native (Phase B Wave 4).
    s8 match_fade_in_delay = 0;
    // 0x80151ED2: Native (Phase B Wave 4).
    s8 match_music_started = 0;
    // 0x80151ED3: Native (Phase B Wave 4).
    s8 match_song_fade_frames = 0;
    // 0x80151ED4: Native (Phase B Wave 4).
    s8 match_winner_song_delay = 0;
    // 0x80151ED5: Native (Phase B Wave 4).
    s8 match_quit = 0;
    // 0x80151ED6: Native (Phase B Wave 4).
    s8 match_done = 0;
    // 0x80151ED8: Native (Phase B Wave 4).
    u16 match_base_song = 0;
    // 0x80151EDC: Native (Phase B Wave 4).
    s16 match_paused = 0;
    // 0x80151EDE: Native (Phase B Wave 4).
    s16 match_pause_requester = 0;
    // 0x80151EE2: Native (Phase B Wave 4).
    s16 match_leave_frames = 0;
    // 0x80151EE6: Native (Phase B Wave 4).
    s16 area_change_fading = 0;
    // 0x80151EE8: Native (Phase B Wave 4).
    u16 match_kept_entrant_song = 0;
    // 0x80151EEA: Native (Phase B Wave 4).
    s16 rumble_entrant_song_frames = 0;
    // 0x80151EEC: Native (Phase B Wave 4).
    u16 door_shove_fade_delay = 0;
    // 0x80151EF8: Native (Phase B Wave 4).
    s16 area_change_pending = 0;
};

// Phase B Wave 4: MatchRuntimeState (20 standalone overlay-BSS scalars).
struct MatchRuntimeState {
    // 0x801525B6: Native (Phase B Wave 4).
    s16 effect_sound = 0;
    // 0x801525BA: Native (Phase B Wave 4).
    s16 effect_highest_flag7_group = 0;
    // 0x801532C4: Native (Phase B Wave 4).
    u32 hud_panel_frame_counter = 0;
    // 0x801532C8: Native (Phase B Wave 4).
    u8 rw_clock_shown_minute_tens = 0;
    // 0x801532C9: Native (Phase B Wave 4).
    u8 rw_clock_shown_minute_units = 0;
    // 0x801532CA: Native (Phase B Wave 4).
    u8 rw_clock_shown_colon = 0;
    // 0x801532CB: Native (Phase B Wave 4).
    u8 rw_clock_shown_second_tens = 0;
    // 0x801532CC: Native (Phase B Wave 4).
    u8 rw_clock_shown_second_units = 0;
    // 0x80153A84: Native (Phase B Wave 4).
    s16 referee_count = 0;
    // 0x80157F5C: Native (Phase B Wave 4).
    s8 rumble_countdown_shown = 0;
    // 0x80158E98: Native (Phase B Wave 4).
    u16 hud_placed_players = 0;
    // 0x80158EA2: Native (Phase B Wave 4).
    u16 two_man_camera_view_frames = 0;
    // 0x80158EA4: Native (Phase B Wave 4).
    f32 camera_pair_angle = 0.0f;
    // 0x80159020: Native (Phase B Wave 4).
    f32 camera_zoom = 0.0f;
    // 0x8015920C: Native (Phase B Wave 4).
    s32 match_ended_from_pause = 0;
    // 0x80159350: Native (Phase B Wave 4).
    s32 match_random_state = 0;
    // 0x80159354: Native (Phase B Wave 4).
    s32 match_random_increment = 0;
    // 0x801594D4: Native (Phase B Wave 4).
    s16 hud_count_message_pending = 0;
    // 0x80162A84: Native (Phase B Wave 4).
    s32 match_winner_slot = 0;
};

// Phase B Wave 4: IntroSceneState (9 standalone overlay-BSS scalars).
struct IntroSceneState {
    // 0x8015C8E0: Native (Phase B Wave 4).
    s16 scene_stage = 0;
    // 0x8015C8E4: Native (Phase B Wave 4).
    s32 intro_skippable = 0;
    // 0x8015C8EC: Native (Phase B Wave 4).
    s16 victory_scene_looks = 0;
    // 0x8015CCC8: Native (Phase B Wave 4).
    s32 intro_frame = 0;
    // 0x8015CCF0: Native (Phase B Wave 4).
    s32 intro_fade_level = 0;
    // 0x8015CD04: Native (Phase B Wave 4).
    s32 scene_display_list_bank = 0;
    // 0x8015CD10: Native (Phase B Wave 4).
    s32 intro_start = 0;
    // 0x8015CD14: Native (Phase B Wave 4).
    s32 video_alpha = 0;
    // 0x8015CD30: Native (Phase B Wave 4).
    s16 built_stage = 0;
};

// Phase B Wave 4: MenuFlowState (7 standalone overlay-BSS scalars).
struct MenuFlowState {
    // 0x80155620: Native (Phase B Wave 4).
    u16 menu_screen_after_camera_move = 0;
    // 0x80158150: Native (Phase B Wave 4).
    s32 title_idle = 0;
    // 0x8015B7C8: Native (Phase B Wave 4).
    s16 screen_changed = 0;
    // 0x8015B810: Native (Phase B Wave 4).
    s32 match_winner = 0;
    // 0x8015B820: Native (Phase B Wave 4).
    s32 keyboard_value = 0;
    // 0x8015B824: Native (Phase B Wave 4).
    s32 measure_value = 0;
    // 0x8015B9E4: Native (Phase B Wave 4).
    s32 select_current_team_first_pick = 0;
};

// Phase B Wave 5: permanent standalone scalars (zero-initialized BSS).
struct Wave5PermanentState {
    // 0x80047E90: Native (Phase B Wave 5).
    s32 costume_records = 0;
    // 0x80047E94: Native (Phase B Wave 5).
    s32 movesets = 0;
    // 0x80047E98: Native (Phase B Wave 5).
    s32 edit_records = 0;
    // 0x80047E9C: Native (Phase B Wave 5).
    s32 edit_movesets = 0;
    // 0x80047EA0: Native (Phase B Wave 5).
    s32 appearance_file = 0;
    // 0x80047EA4: Native (Phase B Wave 5).
    s32 names_file = 0;
    // 0x80047EB0: Native (Phase B Wave 5).
    u16 greyscale_mode = 0;
    // 0x80047EB2: Native (Phase B Wave 5).
    u16 tint_flag = 0;
    // 0x8005D8D4: Native (Phase B Wave 5).
    u16 scheduler_reset_state = 0;
    // 0x8005D8D6: Native (Phase B Wave 5).
    u16 frame_budget = 0;
    // 0x80060B90: Native (Phase B Wave 5).
    s32 scene_record_block = 0;
    // 0x800619B0: Native (Phase B Wave 5).
    s16 draw_list_counts = 0;
    // 0x800619B2: Native (Phase B Wave 5).
    s16 draw_list_count = 0;
    // 0x80062B50: Native (Phase B Wave 5).
    f32 point_light_strength = 0.0f;
    // 0x80062B54: Native (Phase B Wave 5).
    f32 point_light_base = 0.0f;
    // 0x80062BFC: Native (Phase B Wave 5).
    s32 music_bank = 0;
    // 0x80062C04: Native (Phase B Wave 5).
    s16 volume_level = 0;
    // 0x80062C06: Native (Phase B Wave 5).
    s16 second_volume_level = 0;
    // 0x80062C10: Native (Phase B Wave 5).
    s32 rom_file_table = 0;
    // 0x80062C14: Native (Phase B Wave 5).
    s32 rom_file_sizes = 0;
    // 0x80062C20: Native (Phase B Wave 5).
    s32 flash_save_image = 0;
    // 0x80062C24: Native (Phase B Wave 5).
    s32 flash_save_size = 0;
    // 0x80069660: Native (Phase B Wave 5).
    u8 text_current_colour = 0;
    // 0x80069661: Native (Phase B Wave 5).
    u8 text_glyph_colour = 0;
    // 0x80069662: Native (Phase B Wave 5).
    u8 text_outline_colour = 0;
    // 0x80069664: Native (Phase B Wave 5).
    s32 text_slant_rows = 0;
    // 0x8006A220: Native (Phase B Wave 5).
    s32 anim_headers = 0;
    // 0x8006A224: Native (Phase B Wave 5).
    s32 anim_records = 0;
    // 0x8007A044: Native (Phase B Wave 5).
    s32 arena_one_part_group_list = 0;
    // 0x8007A220: Native (Phase B Wave 5).
    s32 arena_two_part_group_list = 0;
    // 0x8007A36C: Native (Phase B Wave 5).
    s32 arena_extra_piece_pool = 0;
    // 0x8007AC04: Native (Phase B Wave 5).
    s32 arena_stage_objects_pool = 0;
    // 0x8007D780: Native (Phase B Wave 5).
    f32 ring_bounce_target = 0.0f;
    // 0x8007D784: Native (Phase B Wave 5).
    f32 ring_bounce_current = 0.0f;
    // 0x8007D788: Native (Phase B Wave 5).
    f32 ring_bounce_step = 0.0f;
    // 0x8008D2E4: Native (Phase B Wave 5).
    s32 audio_dma_free = 0;
    // 0x8008D2E8: Native (Phase B Wave 5).
    s32 audio_dma_records = 0;
    // 0x8008D2EC: Native (Phase B Wave 5).
    s32 audio_dma_requests = 0;
    // 0x8008D2F0: Native (Phase B Wave 5).
    s32 audio_dma_messages = 0;
    // 0x8008D2F4: Native (Phase B Wave 5).
    s32 audio_dma_length = 0;
    // 0x8008D2F8: Native (Phase B Wave 5).
    s32 audio_dma_done_count = 0;
    // 0x8008D4E4: Native (Phase B Wave 5).
    s32 audio_info_buffers = 0;
    // 0x8008D4E8: Native (Phase B Wave 5).
    s32 audio_command_lists = 0;
    // 0x80090B94: Native (Phase B Wave 5).
    s32 money = 0;
    // 0x80091C84: Native (Phase B Wave 5).
    s32 text_textures = 0;
    // 0x800A3E31: Native (Phase B Wave 5).
    s8 page_colour = 0;
    // 0x800A8440: Native (Phase B Wave 5).
    s32 match_kind_class = 0;
    // 0x800A945C: Native (Phase B Wave 5).
    s32 heap_blocks_in_use = 0;
    // 0x800A9460: Native (Phase B Wave 5).
    s8 pending_page_change = 0;
    // 0x800A9461: Native (Phase B Wave 5).
    s8 menu_byte_9461 = 0;
};

// Phase B Wave 5: overlay-resident standalone scalars (reset/reloaded on overlay load).
struct Wave5OverlayState {
    // 0x800F2950 (ovl_0): Native (Phase B Wave 5).
    s32 front_end_frame_count = 0;
    // 0x800F2954 (ovl_0): Native (Phase B Wave 5).
    s32 connected_controllers = 0;
    // 0x800F2958 (ovl_0): Native (Phase B Wave 5).
    s32 backdrop_border = 0;
    // 0x800F5590 (ovl_0): Native (Phase B Wave 5).
    s32 menu_camera_fov = 0;
    // 0x800F5594 (ovl_0): Native (Phase B Wave 5).
    s32 camera_shot_memory = 0;
    // 0x80103860 (ovl_0): Native (Phase B Wave 5).
    s16 item_list_loaded_file = 0;
    // 0x80104BC8 (ovl_0): Native (Phase B Wave 5).
    s32 pfs_result = 0;
    // 0x80105530 (ovl_0): Native (Phase B Wave 5).
    u8 story_chart_widest = 0;
    // 0x8010660C (ovl_0): Native (Phase B Wave 5).
    s16 scene_panel_set = 0;
    // 0x80106610 (ovl_0): Native (Phase B Wave 5).
    s32 league_end_question_done = 0;
    // 0x801066DC (ovl_0): Native (Phase B Wave 5).
    s32 scene_men_count = 0;
    // 0x801066E0 (ovl_0): Native (Phase B Wave 5).
    u16 scene_text = 0;
    // 0x80133B80 (ovl_1): Native (Phase B Wave 5).
    s32 entrance_frame_sound = 0;
    // 0x80133B84 (ovl_1): Native (Phase B Wave 5).
    s32 after_match_song = 0;
    // 0x80133B88 (ovl_1): Native (Phase B Wave 5).
    s32 entrance_step_time = 0;
    // 0x80133C70 (ovl_1): Native (Phase B Wave 5).
    s32 fade_step_b = 0;
    // 0x80133C74 (ovl_1): Native (Phase B Wave 5).
    s32 scene_fade_target = 0;
    // 0x80133C78 (ovl_1): Native (Phase B Wave 5).
    s32 scene_fade_step = 0;
    // 0x80133C7C (ovl_1): Native (Phase B Wave 5).
    s32 light_ease_step = 0;
    // 0x80133C80 (ovl_1): Native (Phase B Wave 5).
    u16 scene_question_text = 0;
    // 0x80133C84 (ovl_1): Native (Phase B Wave 5).
    s32 scene_entrance_sequence = 0;
    // 0x80133C88 (ovl_1): Native (Phase B Wave 5).
    s16 scene_song = 0;
    // 0x80133C8A (ovl_1): Native (Phase B Wave 5).
    s16 scene_running_effect = 0;
    // 0x80133C8C (ovl_1): Native (Phase B Wave 5).
    u16 scene_command_frames = 0;
    // 0x80147AAC (ovl_1): Native (Phase B Wave 5).
    u8 page_dialog_up = 0;
    // 0x80147D00 (ovl_3_editor): Native (Phase B Wave 5).
    u8 edit_camera_refill = 0;
    // 0x80147D10 (ovl_3_editor): Native (Phase B Wave 5).
    u16 edit_pad_last = 0;
    // 0x80149FB0 (ovl_1): Native (Phase B Wave 5).
    s32 menu_vertex_buffer_flip = 0;
    // 0x80149FB4 (ovl_1): Native (Phase B Wave 5).
    s32 mode_header_pulse = 0;
    // 0x80149FB8 (ovl_1): Native (Phase B Wave 5).
    s32 mode_header_pulse_rising = 0;
    // 0x8014A4E0 (ovl_1): Native (Phase B Wave 5).
    s32 select_name_panel_flash_timer = 0;
    // 0x8014A5AC (ovl_1): Native (Phase B Wave 5).
    s32 blink_prompt_counter = 0;
    // 0x8014A5B0 (ovl_1): Native (Phase B Wave 5).
    s32 blink_prompt_direction = 0;
    // 0x801502E0 (ovl_3_editor): Native (Phase B Wave 5).
    u8 edit_main_video_preview_on = 0;
    // 0x80150611 (ovl_1): Native (Phase B Wave 5).
    s8 superstar_select_info_flag = 0;
    // 0x80150614 (ovl_1): Native (Phase B Wave 5).
    s32 select_held_box_entry = 0;
    // 0x8015061C (ovl_3_editor): Native (Phase B Wave 5).
    s32 select_held_costume = 0;
    // 0x80150624 (ovl_1): Native (Phase B Wave 5).
    s8 select_pick_made = 0;
    // 0x80150626 (ovl_1): Native (Phase B Wave 5).
    s16 select_ally_saved_superstar = 0;
    // 0x80150628 (ovl_3_editor): Native (Phase B Wave 5).
    s16 select_ally_saved_costume = 0;
    // 0x8015062A (ovl_1): Native (Phase B Wave 5).
    u16 select_ally_saved_size = 0;
    // 0x8015062C (ovl_1): Native (Phase B Wave 5).
    s8 remembered_superstar_set = 0;
    // 0x80150630 (ovl_1): Native (Phase B Wave 5).
    s32 remembered_superstar = 0;
    // 0x80150634 (ovl_3_editor): Native (Phase B Wave 5).
    s32 remembered_costume = 0;
    // 0x80150638 (ovl_1): Native (Phase B Wave 5).
    s32 select_held_box = 0;
    // 0x8015063C (ovl_1): Native (Phase B Wave 5).
    s32 select_held_row = 0;
    // 0x80158298 (ovl_1): Native (Phase B Wave 5).
    s8 remembered_settings_slot = 0;
    // 0x8015829C (ovl_2_ovle): Native (Phase B Wave 5).
    s32 match_stats_rating = 0;
    // 0x80158E90 (ovl_2_ovle): Native (Phase B Wave 5).
    s32 hud_message = 0;
    // 0x80158E94 (ovl_2_ovle): Native (Phase B Wave 5).
    s16 hud_message_timer = 0;
    // 0x80158E96 (ovl_2_ovle): Native (Phase B Wave 5).
    u16 hud_men_in_view_bits = 0;
    // 0x801593E8 (ovl_2_ovle): Native (Phase B Wave 5).
    s32 replay_wrestler_rings = 0;
    // 0x801593EC (ovl_2_ovle): Native (Phase B Wave 5).
    s32 replay_prop_rings = 0;
    // 0x801594D0 (ovl_1): Native (Phase B Wave 5).
    s16 result_up = 0;
    // 0x80159670 (ovl_2_ovle): Native (Phase B Wave 5).
    s32 match_wanted_area = 0;
    // 0x80162A78 (ovl_2_ovle): Native (Phase B Wave 5).
    s8 ai_remembered_attack_kind = 0;
    // 0x8016B340 (ovl_2_ovle): Native (Phase B Wave 5).
    s32 match_start_venue = 0;
    // 0x8016B344 (ovl_2_ovle): Native (Phase B Wave 5).
    s32 record_buffer = 0;
    // 0x8016B348 (ovl_2_ovle): Native (Phase B Wave 5).
    s32 match_previous_area = 0;
    // 0x8016B57C (ovl_2_ovle): Native (Phase B Wave 5).
    s32 match_big_block = 0;
    // 0x8016B590 (ovl_2_ovle): Native (Phase B Wave 5).
    s8 ai_difficulty_index = 0;
    // 0x8016B71C (ovl_2_ovle): Native (Phase B Wave 5).
    s32 ai_partner = 0;
    // 0x8016B8EC (ovl_2_ovle): Native (Phase B Wave 5).
    s32 first_wrestler = 0;
    // 0x8016CDB8 (ovl_1): Native (Phase B Wave 5).
    s32 intro_entry_now = 0;
    // 0x8016D838 (ovl_1): Native (Phase B Wave 5).
    s32 big_font_palette = 0;
    // 0x8016D8E4 (ovl_1): Native (Phase B Wave 5).
    s32 scroll_list_repeat_delay = 0;
    // 0x8016D8E8 (ovl_1): Native (Phase B Wave 5).
    s8 scroll_list_overflows = 0;
    // 0x8016D948 (ovl_1): Native (Phase B Wave 5).
    f32 edit_camera_turn = 0.0f;
    // 0x8016D94C (ovl_1): Native (Phase B Wave 5).
    f32 edit_camera_distance = 0.0f;
    // 0x8016D9D4 (ovl_1): Native (Phase B Wave 5).
    s32 select_mode = 0;
    // 0x8016D9D8 (ovl_1): Native (Phase B Wave 5).
    u8 editor_view_only = 0;
    // 0x8016D9E0 (ovl_1): Native (Phase B Wave 5).
    s8 page_streaks_off = 0;
    // 0x8016DA2C (ovl_1): Native (Phase B Wave 5).
    s32 page_input_delay = 0;
};

// Top-level Tier 1 pure game-state aggregate.
struct Tier1State {
    SixManState six_man{};
    MenuState menu{};
    MatchSetupState match_setup{};
    MatchProgressState match_progress{};
    CameraModeState camera_mode{};
    ReplayBookkeepingState replay{};
    MatchLifecycleState match_lifecycle{};
    MatchRuntimeState match_runtime{};
    IntroSceneState intro_scene{};
    MenuFlowState menu_flow{};
    Wave5PermanentState wave5_perm{};
    Wave5OverlayState wave5_ovl{};
};

inline Tier1State& tier1() noexcept {
    static Tier1State instance{};
    return instance;
}

// Resolves a legacy guest address in any of the 36 pure-native camera float slots to its
// native host float pointer, or nullptr if `guest_addr` falls outside those ranges.
inline f32* camera_f32_at(u32 guest_addr) noexcept {
    if ((guest_addr & 3u) != 0u) return nullptr;
    auto& cam = tier1().camera_mode;
    if (guest_addr >= 0x80158FF4u && guest_addr < 0x8015900Cu) {
        return &cam.final_cam[(guest_addr - 0x80158FF4u) >> 2];
    }
    if (guest_addr >= 0x80159024u && guest_addr < 0x80159054u) {
        return &cam.state[(guest_addr - 0x80159024u) >> 2];
    }
    if (guest_addr >= 0x80159058u && guest_addr < 0x80159070u) {
        return &cam.copy[(guest_addr - 0x80159058u) >> 2];
    }
    if (guest_addr >= 0x800698D0u && guest_addr < 0x800698DCu) {
        return &cam.rendered_eye[(guest_addr - 0x800698D0u) >> 2];
    }
    if (guest_addr >= 0x800698DCu && guest_addr < 0x800698E8u) {
        return &cam.rendered_target[(guest_addr - 0x800698DCu) >> 2];
    }
    if (guest_addr >= 0x80104490u && guest_addr < 0x8010449Cu) {
        return &cam.menu_eye[(guest_addr - 0x80104490u) >> 2];
    }
    if (guest_addr >= 0x8010449Cu && guest_addr < 0x801044A8u) {
        return &cam.menu_target[(guest_addr - 0x8010449Cu) >> 2];
    }
    return nullptr;
}

// Mirrors N64 overlay loading semantics for overlay-resident Tier 1 fields:
// resets overlay-BSS fields whose legacy guest addresses fall within
// [bss_start, bss_end), and resets menu_overlay_active_slot when the menu
// overlay (Overlay 1, ROM 0x0AE390, RAM 0x80106760) reloads its .data section.
inline void on_overlay_load(u32 rom_start, u32 ram_start, u32 bss_start, u32 bss_end) noexcept {
    Tier1State& st = tier1();
    if (rom_start == 0x0AE390u && ram_start == 0x80106760u) {
        st.menu.menu_overlay_active_slot = 0;
    }
    auto in_bss = [bss_start, bss_end](u32 addr) noexcept {
        return addr >= bss_start && addr < bss_end;
    };
    if (in_bss(0x80151FF8u)) st.camera_mode.pause_camera_mode = 0;
    // Mirror stock N64 RAM: 0x801532C0 is 0 only when the match overlay (ovl_e, ROM 0x144BE0) loads;
    // any non-match overlay (menus ovl_c, entrances ovl_b, editor ovl_d) restores the 0xFFFF outside-match sentinel.
    st.match_progress.match_frames = (rom_start == 0x144BE0u) ? 0u : 0xFFFFu;
    if (in_bss(0x80159074u)) st.camera_mode.camera_mode = 0;
    if (in_bss(0x801591E8u)) st.match_progress.match_winner_override = 0;
    if (in_bss(0x801591FCu)) st.match_progress.match_phase_counter = 0;
    if (in_bss(0x801593F0u)) st.replay.replay_slot_a = 0;
    if (in_bss(0x801593F4u)) st.replay.replay_slot_b = 0;
    if (in_bss(0x801593F8u)) st.replay.replay_frame = 0;
    if (in_bss(0x801593FCu)) st.replay.replay_length = 0;
    if (in_bss(0x80159400u)) st.replay.finish_replay_frames_back = 0;
    if (in_bss(0x80159404u)) st.replay.replay_ring_position = 0;
    if (in_bss(0x80159408u)) st.replay.replay_start_position = 0;
    if (in_bss(0x8015940Cu)) st.replay.replay_end_position = 0;
    if (in_bss(0x80159410u)) st.replay.replay_camera_word = 0;
    if (in_bss(0x80159414u)) st.replay.replay_kind = 0;
    if (in_bss(0x801594D2u)) st.camera_mode.camera_shot = 0;
    if (in_bss(0x80159628u)) st.match_progress.match_area = 0;
    if (in_bss(0x80162A7Cu)) st.match_progress.scene_word = 0;
    if (in_bss(0x8016B598u)) st.match_progress.match_start_flags = 0;
    if (in_bss(0x8016B599u)) st.match_progress.match_fade_flags = 0;
    if (in_bss(0x8016B650u)) st.match_progress.match_lock_bits = 0;
    if (in_bss(0x80151ED0u)) st.match_lifecycle.match_fading_in = 0;
    if (in_bss(0x80151ED1u)) st.match_lifecycle.match_fade_in_delay = 0;
    if (in_bss(0x80151ED2u)) st.match_lifecycle.match_music_started = 0;
    if (in_bss(0x80151ED3u)) st.match_lifecycle.match_song_fade_frames = 0;
    if (in_bss(0x80151ED4u)) st.match_lifecycle.match_winner_song_delay = 0;
    if (in_bss(0x80151ED5u)) st.match_lifecycle.match_quit = 0;
    if (in_bss(0x80151ED6u)) st.match_lifecycle.match_done = 0;
    if (in_bss(0x80151ED8u)) st.match_lifecycle.match_base_song = 0;
    if (in_bss(0x80151EDCu)) st.match_lifecycle.match_paused = 0;
    if (in_bss(0x80151EDEu)) st.match_lifecycle.match_pause_requester = 0;
    if (in_bss(0x80151EE2u)) st.match_lifecycle.match_leave_frames = 0;
    if (in_bss(0x80151EE6u)) st.match_lifecycle.area_change_fading = 0;
    if (in_bss(0x80151EE8u)) st.match_lifecycle.match_kept_entrant_song = 0;
    if (in_bss(0x80151EEAu)) st.match_lifecycle.rumble_entrant_song_frames = 0;
    if (in_bss(0x80151EECu)) st.match_lifecycle.door_shove_fade_delay = 0;
    if (in_bss(0x80151EF8u)) st.match_lifecycle.area_change_pending = 0;
    if (in_bss(0x801525B6u)) st.match_runtime.effect_sound = 0;
    if (in_bss(0x801525BAu)) st.match_runtime.effect_highest_flag7_group = 0;
    if (in_bss(0x801532C4u)) st.match_runtime.hud_panel_frame_counter = 0;
    if (in_bss(0x801532C8u)) st.match_runtime.rw_clock_shown_minute_tens = 0;
    if (in_bss(0x801532C9u)) st.match_runtime.rw_clock_shown_minute_units = 0;
    if (in_bss(0x801532CAu)) st.match_runtime.rw_clock_shown_colon = 0;
    if (in_bss(0x801532CBu)) st.match_runtime.rw_clock_shown_second_tens = 0;
    if (in_bss(0x801532CCu)) st.match_runtime.rw_clock_shown_second_units = 0;
    if (in_bss(0x80153A84u)) st.match_runtime.referee_count = 0;
    if (in_bss(0x80157F5Cu)) st.match_runtime.rumble_countdown_shown = 0;
    if (in_bss(0x80158E98u)) st.match_runtime.hud_placed_players = 0;
    if (in_bss(0x80158EA2u)) st.match_runtime.two_man_camera_view_frames = 0;
    if (in_bss(0x80158EA4u)) st.match_runtime.camera_pair_angle = 0.0f;
    if (in_bss(0x80159020u)) st.match_runtime.camera_zoom = 0.0f;
    if (in_bss(0x8015920Cu)) st.match_runtime.match_ended_from_pause = 0;
    if (in_bss(0x80159350u)) st.match_runtime.match_random_state = 0;
    if (in_bss(0x80159354u)) st.match_runtime.match_random_increment = 0;
    if (in_bss(0x801594D4u)) st.match_runtime.hud_count_message_pending = 0;
    if (in_bss(0x80162A84u)) st.match_runtime.match_winner_slot = 0;
    if (in_bss(0x8015C8E0u)) st.intro_scene.scene_stage = 0;
    if (in_bss(0x8015C8E4u)) st.intro_scene.intro_skippable = 0;
    if (in_bss(0x8015C8ECu)) st.intro_scene.victory_scene_looks = 0;
    if (in_bss(0x8015CCC8u)) st.intro_scene.intro_frame = 0;
    if (in_bss(0x8015CCF0u)) st.intro_scene.intro_fade_level = 0;
    if (in_bss(0x8015CD04u)) st.intro_scene.scene_display_list_bank = 0;
    if (in_bss(0x8015CD10u)) st.intro_scene.intro_start = 0;
    if (in_bss(0x8015CD14u)) st.intro_scene.video_alpha = 0;
    if (in_bss(0x8015CD30u)) st.intro_scene.built_stage = 0;
    if (in_bss(0x80155620u)) st.menu_flow.menu_screen_after_camera_move = 0;
    if (in_bss(0x80158150u)) st.menu_flow.title_idle = 0;
    if (in_bss(0x8015B7C8u)) st.menu_flow.screen_changed = 0;
    if (in_bss(0x8015B810u)) st.menu_flow.match_winner = 0;
    if (in_bss(0x8015B820u)) st.menu_flow.keyboard_value = 0;
    if (in_bss(0x8015B824u)) st.menu_flow.measure_value = 0;
    if (in_bss(0x8015B9E4u)) st.menu_flow.select_current_team_first_pick = 0;
}

// Reloads Wave 5 overlay-resident Tier 1 scalars: zeroes BSS addresses in [bss_start, bss_end)
// and pulls freshly DMA'd .data initializers in [ram_start, bss_start) via `load_fn(addr, tag)`.
template <class LoadFn>
inline void on_overlay_load_wave5(u32 ram_start, u32 bss_start, u32 bss_end, LoadFn&& load_fn) noexcept {
    Tier1State& st = tier1();
    auto reload_ovl = [ram_start, bss_start, bss_end, &load_fn](u32 addr, auto& field) noexcept {
        using FieldT = std::remove_reference_t<decltype(field)>;
        if (addr >= bss_start && addr < bss_end) {
            field = FieldT{};
        } else if (addr >= ram_start && addr < bss_start) {
            field = load_fn(addr, FieldT{});
        }
    };
    reload_ovl(0x800F2950u, st.wave5_ovl.front_end_frame_count);
    reload_ovl(0x800F2954u, st.wave5_ovl.connected_controllers);
    reload_ovl(0x800F2958u, st.wave5_ovl.backdrop_border);
    reload_ovl(0x800F5590u, st.wave5_ovl.menu_camera_fov);
    reload_ovl(0x800F5594u, st.wave5_ovl.camera_shot_memory);
    reload_ovl(0x80103860u, st.wave5_ovl.item_list_loaded_file);
    reload_ovl(0x80104BC8u, st.wave5_ovl.pfs_result);
    reload_ovl(0x80105530u, st.wave5_ovl.story_chart_widest);
    reload_ovl(0x8010660Cu, st.wave5_ovl.scene_panel_set);
    reload_ovl(0x80106610u, st.wave5_ovl.league_end_question_done);
    reload_ovl(0x801066DCu, st.wave5_ovl.scene_men_count);
    reload_ovl(0x801066E0u, st.wave5_ovl.scene_text);
    reload_ovl(0x80133B80u, st.wave5_ovl.entrance_frame_sound);
    reload_ovl(0x80133B84u, st.wave5_ovl.after_match_song);
    reload_ovl(0x80133B88u, st.wave5_ovl.entrance_step_time);
    reload_ovl(0x80133C70u, st.wave5_ovl.fade_step_b);
    reload_ovl(0x80133C74u, st.wave5_ovl.scene_fade_target);
    reload_ovl(0x80133C78u, st.wave5_ovl.scene_fade_step);
    reload_ovl(0x80133C7Cu, st.wave5_ovl.light_ease_step);
    reload_ovl(0x80133C80u, st.wave5_ovl.scene_question_text);
    reload_ovl(0x80133C84u, st.wave5_ovl.scene_entrance_sequence);
    reload_ovl(0x80133C88u, st.wave5_ovl.scene_song);
    reload_ovl(0x80133C8Au, st.wave5_ovl.scene_running_effect);
    reload_ovl(0x80133C8Cu, st.wave5_ovl.scene_command_frames);
    reload_ovl(0x80147AACu, st.wave5_ovl.page_dialog_up);
    reload_ovl(0x80147D00u, st.wave5_ovl.edit_camera_refill);
    reload_ovl(0x80147D10u, st.wave5_ovl.edit_pad_last);
    reload_ovl(0x80149FB0u, st.wave5_ovl.menu_vertex_buffer_flip);
    reload_ovl(0x80149FB4u, st.wave5_ovl.mode_header_pulse);
    reload_ovl(0x80149FB8u, st.wave5_ovl.mode_header_pulse_rising);
    reload_ovl(0x8014A4E0u, st.wave5_ovl.select_name_panel_flash_timer);
    reload_ovl(0x8014A5ACu, st.wave5_ovl.blink_prompt_counter);
    reload_ovl(0x8014A5B0u, st.wave5_ovl.blink_prompt_direction);
    reload_ovl(0x801502E0u, st.wave5_ovl.edit_main_video_preview_on);
    reload_ovl(0x80150611u, st.wave5_ovl.superstar_select_info_flag);
    reload_ovl(0x80150614u, st.wave5_ovl.select_held_box_entry);
    reload_ovl(0x8015061Cu, st.wave5_ovl.select_held_costume);
    reload_ovl(0x80150624u, st.wave5_ovl.select_pick_made);
    reload_ovl(0x80150626u, st.wave5_ovl.select_ally_saved_superstar);
    reload_ovl(0x80150628u, st.wave5_ovl.select_ally_saved_costume);
    reload_ovl(0x8015062Au, st.wave5_ovl.select_ally_saved_size);
    reload_ovl(0x8015062Cu, st.wave5_ovl.remembered_superstar_set);
    reload_ovl(0x80150630u, st.wave5_ovl.remembered_superstar);
    reload_ovl(0x80150634u, st.wave5_ovl.remembered_costume);
    reload_ovl(0x80150638u, st.wave5_ovl.select_held_box);
    reload_ovl(0x8015063Cu, st.wave5_ovl.select_held_row);
    reload_ovl(0x80158298u, st.wave5_ovl.remembered_settings_slot);
    reload_ovl(0x8015829Cu, st.wave5_ovl.match_stats_rating);
    reload_ovl(0x80158E90u, st.wave5_ovl.hud_message);
    reload_ovl(0x80158E94u, st.wave5_ovl.hud_message_timer);
    reload_ovl(0x80158E96u, st.wave5_ovl.hud_men_in_view_bits);
    reload_ovl(0x801593E8u, st.wave5_ovl.replay_wrestler_rings);
    reload_ovl(0x801593ECu, st.wave5_ovl.replay_prop_rings);
    reload_ovl(0x801594D0u, st.wave5_ovl.result_up);
    reload_ovl(0x80159670u, st.wave5_ovl.match_wanted_area);
    reload_ovl(0x80162A78u, st.wave5_ovl.ai_remembered_attack_kind);
    reload_ovl(0x8016B340u, st.wave5_ovl.match_start_venue);
    reload_ovl(0x8016B344u, st.wave5_ovl.record_buffer);
    reload_ovl(0x8016B348u, st.wave5_ovl.match_previous_area);
    reload_ovl(0x8016B57Cu, st.wave5_ovl.match_big_block);
    reload_ovl(0x8016B590u, st.wave5_ovl.ai_difficulty_index);
    reload_ovl(0x8016B71Cu, st.wave5_ovl.ai_partner);
    reload_ovl(0x8016B8ECu, st.wave5_ovl.first_wrestler);
    reload_ovl(0x8016CDB8u, st.wave5_ovl.intro_entry_now);
    reload_ovl(0x8016D838u, st.wave5_ovl.big_font_palette);
    reload_ovl(0x8016D8E4u, st.wave5_ovl.scroll_list_repeat_delay);
    reload_ovl(0x8016D8E8u, st.wave5_ovl.scroll_list_overflows);
    reload_ovl(0x8016D948u, st.wave5_ovl.edit_camera_turn);
    reload_ovl(0x8016D94Cu, st.wave5_ovl.edit_camera_distance);
    reload_ovl(0x8016D9D4u, st.wave5_ovl.select_mode);
    reload_ovl(0x8016D9D8u, st.wave5_ovl.editor_view_only);
    reload_ovl(0x8016D9E0u, st.wave5_ovl.page_streaks_off);
    reload_ovl(0x8016DA2Cu, st.wave5_ovl.page_input_delay);
    for (u32 i = 0u; i < 6u; ++i) reload_ovl(0x80158FF4u + i * 4u, st.camera_mode.final_cam[i]);
    for (u32 i = 0u; i < 12u; ++i) reload_ovl(0x80159024u + i * 4u, st.camera_mode.state[i]);
    for (u32 i = 0u; i < 6u; ++i) reload_ovl(0x80159058u + i * 4u, st.camera_mode.copy[i]);
    for (u32 i = 0u; i < 3u; ++i) reload_ovl(0x80104490u + i * 4u, st.camera_mode.menu_eye[i]);
    for (u32 i = 0u; i < 3u; ++i) reload_ovl(0x8010449Cu + i * 4u, st.camera_mode.menu_target[i]);
}

}  // namespace nm::state
