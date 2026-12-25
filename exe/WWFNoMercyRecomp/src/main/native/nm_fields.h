// nm_fields.h -- Named struct field offsets and typed Ref<T> accessors.
// Pure offset constants and views over RDRAM structures (no game data tables).
//
// OVERVIEW
// One namespace per game record under nm::field. For every known field it holds
//   constexpr int <field>   byte offset from the start of the record
//   using <field>_t         the type stored at that offset
// so code can write  base + nm::field::Wrestler::stamina  instead of a bare number.
// nm_views.h turns each namespace into a typed <Record>View with one accessor
// per field.
//
// READING GUIDE
//   - Offsets are relative to the record, never absolute RDRAM addresses
//     (those live in nm_globals.h).
//   - Several names may share one offset: they are differently typed overlays of
//     the same bytes (for example a signed and an unsigned reading).
//   - Names such as word_18 or byte_3 mark fields whose meaning is not yet known;
//     the number is the hexadecimal offset.
//   - Records described as a "partial view" name only the few fields that code
//     touches; the rest of the record is not mapped.
//
// LAYOUT OF THIS FILE
//   1. Core records (ALDelay .. Wrestler), alphabetical: libultra audio and OS
//      structures first by name, mixed with the main game records.
//   2. Supplementary records (QuadSpan onward): small helper layouts and partial
//      views, in the order they were introduced.
#pragma once
#include "lift_mem.h"

namespace nm {
namespace field {

// === Core records (alphabetical) ===

// libultra audio: one delay-line section of the effects unit (taps, feedback/feedforward coefficients, gain, chorus resampler state).
namespace ALDelay {
    constexpr int input = 0x0; using input_t = s32;
    constexpr int output = 0x4; using output_t = s32;
    constexpr int fbcoef = 0x8; using fbcoef_t = s16;
    constexpr int ffcoef = 0xA; using ffcoef_t = s16;
    constexpr int gain = 0xC; using gain_t = s16;
    constexpr int rsinc = 0x10; using rsinc_t = f32;
    constexpr int rsval = 0x14; using rsval_t = f32;
    constexpr int rsdelta = 0x18; using rsdelta_t = s32;
    constexpr int rsgain = 0x1C; using rsgain_t = f32;
    constexpr int lp = 0x20; using lp_t = P<void>;
    constexpr int rs = 0x24; using rs_t = P<void>;
} // namespace ALDelay

// libultra audio: envelope mixer filter (pan, volume ramps, dry/wet amounts, queued control parameters).
namespace ALEnvMixer {
    constexpr int source = 0x0; using source_t = P<void>;
    constexpr int handler = 0x4; using handler_t = s32;
    constexpr int set_param = 0x8; using set_param_t = s32;
    constexpr int inp = 0xC; using inp_t = s16;
    constexpr int outp = 0xE; using outp_t = s16;
    constexpr int filter_type = 0x10; using filter_type_t = s32;
    constexpr int state = 0x14; using state_t = P<void>;
    constexpr int pan = 0x18; using pan_t = s16;
    constexpr int volume = 0x1A; using volume_t = s16;
    constexpr int cvol_l = 0x1C; using cvol_l_t = s16;
    constexpr int cvol_r = 0x1E; using cvol_r_t = s16;
    constexpr int dry_amount = 0x20; using dry_amount_t = s16;
    constexpr int wet_amount = 0x22; using wet_amount_t = s16;
    constexpr int lratl = 0x24; using lratl_t = u16;
    constexpr int lratm = 0x26; using lratm_t = s16;
    constexpr int ltgt = 0x28; using ltgt_t = s16;
    constexpr int rratl = 0x2A; using rratl_t = u16;
    constexpr int rratm = 0x2C; using rratm_t = s16;
    constexpr int rtgt = 0x2E; using rtgt_t = s16;
    constexpr int delta = 0x30; using delta_t = s32;
    constexpr int segment_end = 0x34; using segment_end_t = s32;
    constexpr int first = 0x38; using first_t = s32;
    constexpr int ctrl_list = 0x3C; using ctrl_list_t = P<void>;
    constexpr int ctrl_tail = 0x40; using ctrl_tail_t = P<void>;
    constexpr int sources = 0x44; using sources_t = P<void>;
    constexpr int motion = 0x48; using motion_t = s32;
} // namespace ALEnvMixer

// libultra audio: common filter header shared by every audio filter (source, handler, set-param hook, in/out buffers, type).
namespace ALFilter {
    constexpr int source = 0x0; using source_t = P<void>;
    constexpr int handler = 0x4; using handler_t = s32;
    constexpr int set_param = 0x8; using set_param_t = s32;
    constexpr int inp = 0xC; using inp_t = s16;
    constexpr int outp = 0xE; using outp_t = s16;
    constexpr int filter_type = 0x10; using filter_type_t = s32;
} // namespace ALFilter

// libultra audio: effects (reverb) filter with its delay buffer, section list and parameter handler.
namespace ALFx {
    constexpr int source = 0x0; using source_t = P<void>;
    constexpr int handler = 0x4; using handler_t = s32;
    constexpr int set_param = 0x8; using set_param_t = s32;
    constexpr int inp = 0xC; using inp_t = s16;
    constexpr int outp = 0xE; using outp_t = s16;
    constexpr int filter_type = 0x10; using filter_type_t = s32;
    constexpr int base = 0x14; using base_t = u32;
    constexpr int input = 0x18; using input_t = s32;
    constexpr int length = 0x1C; using length_t = s32;
    constexpr int sections = 0x20; using sections_t = s32;
    constexpr int section_count = 0x24; using section_count_t = u8;
    constexpr int param_handler = 0x28; using param_handler_t = s32;
} // namespace ALFx

// libultra audio: heap bookkeeping (base, current pointer, length, allocation count).
namespace ALHeap {
    constexpr int base = 0x0; using base_t = s32;
    constexpr int cur = 0x4; using cur_t = u32;
    constexpr int len = 0x8; using len_t = s32;
    constexpr int count = 0xC; using count_t = s32;
} // namespace ALHeap

// libultra audio: doubly linked list node (next, prev).
namespace ALLink {
    constexpr int next = 0x0; using next_t = P<void>;
    constexpr int prev = 0x4; using prev_t = P<void>;
} // namespace ALLink

// libultra audio: ADPCM loader/decoder filter (loop state, wave table, codebook, sample DMA hook).
namespace ALLoadFilter {
    constexpr int source = 0x0; using source_t = P<void>;
    constexpr int handler = 0x4; using handler_t = s32;
    constexpr int set_param = 0x8; using set_param_t = s32;
    constexpr int inp = 0xC; using inp_t = s16;
    constexpr int outp = 0xE; using outp_t = s16;
    constexpr int filter_type = 0x10; using filter_type_t = s32;
    constexpr int state = 0x14; using state_t = P<void>;
    constexpr int loop_state = 0x18; using loop_state_t = P<void>;
    constexpr int loop_start = 0x1C; using loop_start_t = s32;
    constexpr int loop_end = 0x20; using loop_end_t = u32;
    constexpr int loop_count = 0x24; using loop_count_t = s32;
    constexpr int table = 0x28; using table_t = P<s32>;
    constexpr int book_size = 0x2C; using book_size_t = s32;
    constexpr int dma = 0x30; using dma_t = s32;
    constexpr int dma_state = 0x34; using dma_state_t = s32;
    constexpr int sample = 0x38; using sample_t = s32;
    constexpr int last_sample = 0x3C; using last_sample_t = s32;
    constexpr int first = 0x40; using first_t = s32;
    constexpr int mem_in = 0x44; using mem_in_t = s32;
} // namespace ALLoadFilter

// libultra audio: low-pass filter state (cutoff, gain, coefficients, history).
namespace ALLowPass {
    constexpr int fc = 0x0; using fc_t = s16;
    constexpr int gain = 0x2; using gain_t = s16;
    constexpr int coefficients = 0x8; using coefficients_t = s16;
    constexpr int state = 0x28; using state_t = P<void>;
    constexpr int first = 0x2C; using first_t = s32;
    constexpr int first_byte = 0x2F; using first_byte_t = u8;
} // namespace ALLowPass

// libultra audio: queued parameter-update message (delta time, type, pitch/volume/pan/fx-mix payload).
namespace ALParam {
    constexpr int next = 0x0; using next_t = P<void>;
    constexpr int delta = 0x4; using delta_t = s32;
    constexpr int type = 0x8; using type_t = s16;
    constexpr int unity = 0xA; using unity_t = s16;
    constexpr int data = 0xC; using data_t = s32;
    constexpr int volume = 0x10; using volume_t = s16;
    constexpr int pan = 0x12; using pan_t = u8;
    constexpr int fx_mix = 0x13; using fx_mix_t = u8;
    constexpr int samples = 0x14; using samples_t = s32;
    constexpr int pitch = 0x18; using pitch_t = f32;
} // namespace ALParam

// libultra audio: resampler filter (pitch ratio, fractional delta, control list).
namespace ALResampler {
    constexpr int source = 0x0; using source_t = P<void>;
    constexpr int handler = 0x4; using handler_t = s32;
    constexpr int set_param = 0x8; using set_param_t = s32;
    constexpr int inp = 0xC; using inp_t = s16;
    constexpr int outp = 0xE; using outp_t = s16;
    constexpr int filter_type = 0x10; using filter_type_t = s32;
    constexpr int state = 0x14; using state_t = P<void>;
    constexpr int ratio = 0x18; using ratio_t = f32;
    constexpr int unity_pitch = 0x1C; using unity_pitch_t = s32;
    constexpr int delta = 0x20; using delta_t = f32;
    constexpr int first = 0x24; using first_t = s32;
    constexpr int first_byte = 0x27; using first_byte_t = u8;
    constexpr int ctrl_list = 0x28; using ctrl_list_t = P<void>;
    constexpr int ctrl_tail = 0x2C; using ctrl_tail_t = P<void>;
    constexpr int motion = 0x30; using motion_t = s32;
    constexpr int state_i = 0x14; using state_i_t = s32;
    constexpr int ctrl_list_i = 0x28; using ctrl_list_i_t = s32;
    constexpr int ctrl_tail_i = 0x2C; using ctrl_tail_i_t = s32;
    constexpr int delta_i = 0x20; using delta_i_t = s32;
} // namespace ALResampler

// libultra audio: save filter that writes mixed samples to the output buffer.
namespace ALSave {
    constexpr int source = 0x0; using source_t = P<void>;
    constexpr int handler = 0x4; using handler_t = s32;
    constexpr int set_param = 0x8; using set_param_t = s32;
    constexpr int inp = 0xC; using inp_t = s16;
    constexpr int outp = 0xE; using outp_t = s16;
    constexpr int filter_type = 0x10; using filter_type_t = s32;
    constexpr int dram_out = 0x14; using dram_out_t = s32;
    constexpr int first = 0x18; using first_t = s32;
} // namespace ALSave

// libultra audio: synthesizer start-up configuration (voice and update counts, fx buses, DMA callback, heap, output rate, fx type).
namespace ALSynConfig {
    constexpr int max_vvoices = 0x0; using max_vvoices_t = s32;
    constexpr int max_pvoices = 0x4; using max_pvoices_t = s32;
    constexpr int max_updates = 0x8; using max_updates_t = s32;
    constexpr int max_fx_buses = 0xC; using max_fx_buses_t = s32;
    constexpr int dma_proc = 0x10; using dma_proc_t = s32;
    constexpr int heap = 0x14; using heap_t = s32;
    constexpr int output_rate = 0x18; using output_rate_t = s32;
    constexpr int fx_type = 0x1C; using fx_type_t = u8;
    constexpr int fx_params = 0x20; using fx_params_t = P<void>;
} // namespace ALSynConfig

// libultra audio: synthesizer driver state (clients, voice lists, sample clock, parameter pool, main and aux buses).
namespace ALSynth {
    constexpr int clients = 0x0; using clients_t = P<void>;
    constexpr int free_voices = 0x4; using free_voices_t = s32;
    constexpr int free_voices_prev = 0x8; using free_voices_prev_t = s32;
    constexpr int used_voices = 0xC; using used_voices_t = s32;
    constexpr int used_voices_prev = 0x10; using used_voices_prev_t = s32;
    constexpr int lame_voices = 0x14; using lame_voices_t = s32;
    constexpr int lame_voices_prev = 0x18; using lame_voices_prev_t = s32;
    constexpr int param_samples = 0x1C; using param_samples_t = s32;
    constexpr int current_samples = 0x20; using current_samples_t = s32;
    constexpr int dma_new = 0x24; using dma_new_t = s32;
    constexpr int heap = 0x28; using heap_t = s32;
    constexpr int free_params = 0x2C; using free_params_t = s32;
    constexpr int main_bus = 0x30; using main_bus_t = s32;
    constexpr int aux_buses = 0x34; using aux_buses_t = s32;
    constexpr int output_filter = 0x38; using output_filter_t = s32;
    constexpr int voice_count = 0x3C; using voice_count_t = s32;
    constexpr int aux_bus_count = 0x40; using aux_bus_count_t = s32;
    constexpr int output_rate = 0x44; using output_rate_t = s32;
    constexpr int max_out_samples = 0x48; using max_out_samples_t = s32;
} // namespace ALSynth

// libultra audio: sample wave table descriptor (ROM base, length, type, loop and ADPCM codebook pointers).
namespace ALWaveTable {
    constexpr int base = 0x0; using base_t = s32;
    constexpr int len = 0x4; using len_t = s32;
    constexpr int type = 0x8; using type_t = u8;
    constexpr int flags = 0x9; using flags_t = u8;
    constexpr int loop = 0xC; using loop_t = P<void>;
    constexpr int book = 0x10; using book_t = P<void>;
    constexpr int loop_u32 = 0xC; using loop_u32_t = u32;
    constexpr int loop_s32 = 0xC; using loop_s32_t = s32;
    constexpr int book_u32 = 0x10; using book_u32_t = u32;
    constexpr int adpcm_book = 0x10; using adpcm_book_t = s32;
} // namespace ALWaveTable

// One audio microcode command (64-bit word pair) in an audio command list.
namespace Acmd {
    constexpr int w0 = 0x0; using w0_t = s32;
    constexpr int w1 = 0x4; using w1_t = s32;
    constexpr int w2 = 0x8; using w2_t = s32;
    constexpr int w3 = 0xC; using w3_t = s32;
    constexpr int w3_u = 0xC; using w3_u_t = u32;
} // namespace Acmd

// Per-wrestler CPU AI record: current plan and step, the buttons the AI is pressing, difficulty, and its estimates of the situation.
namespace AiRecord {
    constexpr int plan = 0x0; using plan_t = s32;
    constexpr int plan_step = 0x4; using plan_step_t = s32;
    constexpr int plan_substep = 0x8; using plan_substep_t = s32;
    constexpr int buttons_held = 0xC; using buttons_held_t = u16;
    constexpr int buttons_pressed = 0xE; using buttons_pressed_t = u16;
    constexpr int built_buttons = 0x10; using built_buttons_t = u16;
    constexpr int special_byte_13 = 0x13; using special_byte_13_t = s8;
    constexpr int special_byte_14 = 0x14; using special_byte_14_t = s8;
    constexpr int step_counter = 0x18; using step_counter_t = s32;
    constexpr int difficulty = 0x1C; using difficulty_t = s32;
    constexpr int skill_chance = 0x20; using skill_chance_t = s32;
    constexpr int own_situation = 0x24; using own_situation_t = s32;
    constexpr int own_stamina_estimate = 0x3C; using own_stamina_estimate_t = s16;
    constexpr int own_spirit_estimate = 0x3E; using own_spirit_estimate_t = s16;
    constexpr int own_quadrant = 0x40; using own_quadrant_t = s16;
    constexpr int own_vector_quadrant = 0x42; using own_vector_quadrant_t = s16;
    constexpr int own_last_state = 0x44; using own_last_state_t = s16;
    constexpr int target_situation = 0x48; using target_situation_t = s32;
    constexpr int target_stamina_estimate = 0x4C; using target_stamina_estimate_t = s16;
    constexpr int target_spirit_estimate = 0x4E; using target_spirit_estimate_t = s16;
    constexpr int target_down_time = 0x50; using target_down_time_t = s16;
    constexpr int target_corner = 0x52; using target_corner_t = s16;
    constexpr int target_vector_quadrant = 0x54; using target_vector_quadrant_t = s16;
    constexpr int target_state_at_plan = 0x56; using target_state_at_plan_t = s16;
    constexpr int punishment_countdown = 0x5E; using punishment_countdown_t = s16;
    constexpr int estimate_of_68 = 0x60; using estimate_of_68_t = f32;
    constexpr int heading = 0x64; using heading_t = s32;
    constexpr int target_distance = 0x68; using target_distance_t = f32;
    constexpr int corner_distance = 0x6C; using corner_distance_t = f32;
    constexpr int corner_distance_1 = 0x70; using corner_distance_1_t = f32;
    constexpr int corner_distance_2 = 0x74; using corner_distance_2_t = f32;
    constexpr int corner_distance_3 = 0x78; using corner_distance_3_t = f32;
    constexpr int reach_distance = 0x7C; using reach_distance_t = f32;
    constexpr int ai_flags = 0x80; using ai_flags_t = u8;
    constexpr int place_bits = 0x82; using place_bits_t = u16;
    constexpr int choice_bits = 0x84; using choice_bits_t = u16;
    constexpr int follow_up_plan = 0x86; using follow_up_plan_t = s16;
    constexpr int move_list = 0x88; using move_list_t = s32;
    constexpr int level_values = 0x8C; using level_values_t = s32;
    constexpr int reading_90 = 0x90; using reading_90_t = f32;
    constexpr int plan_counter_9a = 0x9A; using plan_counter_9a_t = s16;
    constexpr int plan_step_count = 0x9C; using plan_step_count_t = s32;
    constexpr int plan_distance = 0xA0; using plan_distance_t = f32;
    constexpr int plan_point_x = 0xA4; using plan_point_x_t = f32;
    constexpr int plan_point_y = 0xA8; using plan_point_y_t = s32;
    constexpr int plan_point_z = 0xAC; using plan_point_z_t = f32;
    constexpr int flag_43 = 0x43; using flag_43_t = u8;
    constexpr int word_5c = 0x5C; using word_5c_t = s16;
    constexpr int word_c = 0xC; using word_c_t = s16;
} // namespace AiRecord

// Packed wrestler appearance choices: body type, skin, attire pieces and their colours.
namespace Appearance {
    constexpr int body_type = 0x0; using body_type_t = u8;
    constexpr int skin = 0x1; using skin_t = u8;
    constexpr int ring_attire = 0x2; using ring_attire_t = u8;
    constexpr int ring_attire_colour_1 = 0x3; using ring_attire_colour_1_t = u8;
    constexpr int ring_attire_colour_2 = 0x4; using ring_attire_colour_2_t = u8;
    constexpr int upper_body = 0x5; using upper_body_t = u8;
    constexpr int upper_body_colour_1 = 0x6; using upper_body_colour_1_t = u8;
    constexpr int upper_body_colour_2 = 0x7; using upper_body_colour_2_t = u8;
    constexpr int entrance_attire = 0x8; using entrance_attire_t = u8;
    constexpr int entrance_attire_colour_1 = 0x9; using entrance_attire_colour_1_t = u8;
    constexpr int entrance_attire_colour_2 = 0xA; using entrance_attire_colour_2_t = u8;
    constexpr int weapon = 0xB; using weapon_t = u8;
    constexpr int gloves = 0xC; using gloves_t = u8;
    constexpr int gloves_colour = 0xD; using gloves_colour_t = u8;
    constexpr int tattoo = 0xE; using tattoo_t = u8;
    constexpr int wrist = 0xF; using wrist_t = u8;
    constexpr int wrist_colour = 0x10; using wrist_colour_t = u8;
    constexpr int left_elbow = 0x11; using left_elbow_t = u8;
    constexpr int left_elbow_colour = 0x12; using left_elbow_colour_t = u8;
    constexpr int right_elbow = 0x13; using right_elbow_t = u8;
    constexpr int right_elbow_colour = 0x14; using right_elbow_colour_t = u8;
    constexpr int left_knee = 0x15; using left_knee_t = u8;
    constexpr int left_knee_colour = 0x16; using left_knee_colour_t = u8;
    constexpr int right_knee = 0x17; using right_knee_t = u8;
    constexpr int right_knee_colour = 0x18; using right_knee_colour_t = u8;
    constexpr int boots = 0x19; using boots_t = u8;
    constexpr int boots_colour_1 = 0x1A; using boots_colour_1_t = u8;
    constexpr int boots_colour_2 = 0x1B; using boots_colour_2_t = u8;
    constexpr int head = 0x1C; using head_t = u8;
    constexpr int face = 0x1D; using face_t = u8;
    constexpr int hair = 0x1E; using hair_t = u8;
    constexpr int hair_colour = 0x1F; using hair_colour_t = u8;
    constexpr int front_hair = 0x20; using front_hair_t = u8;
    constexpr int facial_hair = 0x21; using facial_hair_t = u8;
    constexpr int mask = 0x22; using mask_t = u8;
    constexpr int hat = 0x23; using hat_t = u8;
    constexpr int hat_colour = 0x24; using hat_colour_t = u8;
    constexpr int photo = 0x25; using photo_t = u8;
} // namespace Appearance

// Audio sample DMA cache entry (list links, ROM start, buffer, frames left).
namespace AudioDmaRecord {
    constexpr int next = 0x0; using next_t = P<void>;
    constexpr int previous = 0x4; using previous_t = P<void>;
    constexpr int frames_left = 0x8; using frames_left_t = s32;
    constexpr int rom_start = 0xC; using rom_start_t = s32;
    constexpr int buffer = 0x10; using buffer_t = s32;
    constexpr int next_s = 0x0; using next_s_t = s32;
    constexpr int prev_s = 0x4; using prev_s_t = s32;
    constexpr int size = 0x14; using size_t = u32;
    constexpr int word_8 = 0x8; using word_8_t = s32;
} // namespace AudioDmaRecord

// Bit-level cursor over a byte buffer, used when packing and unpacking save data.
namespace BitCursor {
    constexpr int data = 0x0; using data_t = s32;
    constexpr int size = 0x4; using size_t = u8;
    constexpr int bit = 0x5; using bit_t = u8;
    constexpr int byte = 0x6; using byte_t = u16;
} // namespace BitCursor

// Skeleton / scene-graph node: parent, child and next links, vertices, display list, draw object, hidden flag and local position.
namespace Bone {
    constexpr int parent = 0x0; using parent_t = P<void>;
    constexpr int child = 0x4; using child_t = P<void>;
    constexpr int next = 0x8; using next_t = P<void>;
    constexpr int vertices = 0xC; using vertices_t = s32;
    constexpr int display_list = 0x10; using display_list_t = s32;
    constexpr int draw_object = 0x14; using draw_object_t = P<void>;
    constexpr int hidden = 0x18; using hidden_t = u8;
    constexpr int own_display_list = 0x19; using own_display_list_t = s8;
    constexpr int part_flag_6 = 0x1A; using part_flag_6_t = u8;
    constexpr int vertex_count = 0x1B; using vertex_count_t = s8;
    constexpr int x = 0x1C; using x_t = f32;
    constexpr int y = 0x20; using y_t = f32;
    constexpr int z = 0x24; using z_t = f32;
    constexpr int flag_f4 = 0xF4; using flag_f4_t = u8;
    constexpr int flag_1d0 = 0x1D0; using flag_1d0_t = u8;
    constexpr int next_4 = 0x4; using next_4_t = s32;
    constexpr int draw_flags_i = 0x18; using draw_flags_i_t = s32;
} // namespace Bone

// Clock value (minutes, seconds, sub-steps).
namespace Clock {
    constexpr int minutes = 0x0; using minutes_t = s32;
    constexpr int seconds = 0x4; using seconds_t = s32;
    constexpr int sub_steps = 0x8; using sub_steps_t = s32;
} // namespace Clock

// Four-byte colour stored as alpha, red, green, blue.
namespace Colour {
    constexpr int alpha = 0x0; using alpha_t = u8;
    constexpr int red = 0x1; using red_t = u8;
    constexpr int green = 0x2; using green_t = u8;
    constexpr int blue = 0x3; using blue_t = u8;
} // namespace Colour

// Per-slot controller history: held and pressed button histories plus stick position.
namespace ControlHistory {
    constexpr int held_history = 0x0; using held_history_t = u16;
    constexpr int held_prev = 0x2; using held_prev_t = u16;
    constexpr int pressed_history = 0x14; using pressed_history_t = u16;
    constexpr int pressed_prev = 0x16; using pressed_prev_t = u16;
    constexpr int held = 0x28; using held_t = u16;
    constexpr int pressed = 0x2A; using pressed_t = u16;
    constexpr int stick_x = 0x32; using stick_x_t = s16;
    constexpr int stick_y = 0x34; using stick_y_t = s16;
} // namespace ControlHistory

// Drawable mesh instance: flags, centre point, depth-sort values, point range, and mesh / pool pointers.
namespace DrawObject {
    constexpr int flags = 0x0; using flags_t = s32;
    constexpr int centre_x = 0xC; using centre_x_t = f32;
    constexpr int centre_y = 0x10; using centre_y_t = f32;
    constexpr int centre_z = 0x14; using centre_z_t = f32;
    constexpr int depth_bias = 0x24; using depth_bias_t = f32;
    constexpr int depth = 0x28; using depth_t = s32;
    constexpr int point_count = 0x2C; using point_count_t = s16;
    constexpr int first_point = 0x2E; using first_point_t = s16;
    constexpr int mesh = 0x30; using mesh_t = s32;
    constexpr int pool = 0x34; using pool_t = s32;
    constexpr int word_4 = 0x4; using word_4_t = s32;
    constexpr int float_20 = 0x20; using float_20_t = f32;
    constexpr int depth_f = 0x28; using depth_f_t = f32;
    constexpr int next_u = 0x8; using next_u_t = u32;
    constexpr int depth_bias_i = 0x24; using depth_bias_i_t = s32;
    constexpr int tri_count = 0x2E; using tri_count_t = s16;
    constexpr int next_i = 0x8; using next_i_t = s32;
    constexpr int byte_1a = 0x1A; using byte_1a_t = s8;
    constexpr int word_20_u8 = 0x20; using word_20_u8_t = u8;
    constexpr int word_120_u = 0x120; using word_120_u_t = u32;
    constexpr int word_10_u = 0x10; using word_10_u_t = u32;
} // namespace DrawObject

// Controller snapshot used by the editor and menus (stick, held/pressed/released buttons, auto-repeat).
namespace EditPad {
    constexpr int stick_x = 0x0; using stick_x_t = f32;
    constexpr int stick_y = 0x4; using stick_y_t = f32;
    constexpr int held = 0x8; using held_t = u16;
    constexpr int pressed = 0xA; using pressed_t = u16;
    constexpr int released = 0xC; using released_t = s16;
    constexpr int changed = 0xE; using changed_t = u16;
    constexpr int slow_repeat = 0x10; using slow_repeat_t = u16;
    constexpr int repeating = 0x12; using repeating_t = u16;
} // namespace EditPad

// One editor page descriptor: cursor, back page, and its enter / leave / run handlers.
namespace EditorPage {
    constexpr int cursor = 0x0; using cursor_t = s32;
    constexpr int back_page = 0x4; using back_page_t = s32;
    constexpr int enter = 0x8; using enter_t = s32;
    constexpr int leave = 0xC; using leave_t = s32;
    constexpr int run = 0x10; using run_t = s32;
} // namespace EditorPage

// Working state of the superstar editor: input, current page, the superstar and costume being edited, and per-page values.
namespace EditorState {
    constexpr int edit_kind = 0x0; using edit_kind_t = s32;
    constexpr int stick_x = 0x4; using stick_x_t = f32;
    constexpr int stick_y = 0x8; using stick_y_t = f32;
    constexpr int held = 0xC; using held_t = u16;
    constexpr int pressed = 0xE; using pressed_t = u16;
    constexpr int repeating = 0x16; using repeating_t = u16;
    constexpr int page = 0x18; using page_t = s32;
    constexpr int page_number = 0x1C; using page_number_t = s32;
    constexpr int pages = 0x20; using pages_t = s32;
    constexpr int music = 0x250; using music_t = s16;
    constexpr int superstar = 0x258; using superstar_t = s32;
    constexpr int costume = 0x25C; using costume_t = s32;
    constexpr int state_260 = 0x260; using state_260_t = s32;
    constexpr int stand_style = 0x423; using stand_style_t = u8;
    constexpr int weapon_entry = 0x43A; using weapon_entry_t = s16;
    constexpr int actors = 0x4BC; using actors_t = u32;
    constexpr int next_screen_words = 0x4C0; using next_screen_words_t = u32;
    constexpr int actor_draw_flags = 0x4C4; using actor_draw_flags_t = s32;
    constexpr int actor_flags_4c8 = 0x4C8; using actor_flags_4c8_t = s32;
    constexpr int money = 0x4D4; using money_t = s32;
    constexpr int mall_discount = 0x4D8; using mall_discount_t = s8;
    constexpr int unlocked_count = 0x4DC; using unlocked_count_t = s32;
    constexpr int edit_mode = 0xCC6; using edit_mode_t = u8;
    constexpr int saved_page_number = 0x60; using saved_page_number_t = s32;
    constexpr int state_264 = 0x264; using state_264_t = s32;
    constexpr int profile_weight = 0x2B0; using profile_weight_t = u16;
    constexpr int select_weight = 0x4B4; using select_weight_t = s16;
    constexpr int select_flag = 0x4B6; using select_flag_t = s8;
    constexpr int move_slot_0 = 0x422; using move_slot_0_t = u16;
    constexpr int move_slot_1 = 0x424; using move_slot_1_t = u16;
    constexpr int move_slot_2 = 0x426; using move_slot_2_t = s16;
    constexpr int move_slot_3 = 0x428; using move_slot_3_t = u16;
    constexpr int move_slot_4 = 0x42A; using move_slot_4_t = u16;
    constexpr int move_slot_5 = 0x42C; using move_slot_5_t = s16;
    constexpr int move_slot_6 = 0x42E; using move_slot_6_t = u16;
    constexpr int move_slot_7 = 0x430; using move_slot_7_t = u16;
    constexpr int move_slot_8 = 0x432; using move_slot_8_t = u16;
    constexpr int move_slot_9 = 0x434; using move_slot_9_t = u16;
    constexpr int move_slot_10 = 0x436; using move_slot_10_t = u16;
    constexpr int move_slot_11 = 0x438; using move_slot_11_t = u16;
    constexpr int move_rating_0 = 0x43C; using move_rating_0_t = s8;
    constexpr int move_rating_1 = 0x43D; using move_rating_1_t = s8;
    constexpr int move_rating_2 = 0x43E; using move_rating_2_t = s8;
    constexpr int move_rating_3 = 0x43F; using move_rating_3_t = s8;
    constexpr int move_rating_4 = 0x440; using move_rating_4_t = s8;
    constexpr int move_rating_5 = 0x441; using move_rating_5_t = s8;
    constexpr int move_rating_6 = 0x442; using move_rating_6_t = s8;
    constexpr int move_rating_7 = 0x443; using move_rating_7_t = s8;
    constexpr int move_rating_8 = 0x444; using move_rating_8_t = s8;
    constexpr int move_rating_9 = 0x445; using move_rating_9_t = s8;
    constexpr int move_param_0 = 0x448; using move_param_0_t = s32;
    constexpr int move_param_1 = 0x44C; using move_param_1_t = s32;
    constexpr int move_param_2 = 0x450; using move_param_2_t = s32;
    constexpr int move_param_3 = 0x454; using move_param_3_t = s32;
    constexpr int move_param_4 = 0x458; using move_param_4_t = s32;
    constexpr int move_param_5 = 0x45C; using move_param_5_t = s32;
    constexpr int move_param_6 = 0x460; using move_param_6_t = s32;
    constexpr int move_param_7 = 0x464; using move_param_7_t = s32;
    constexpr int ability_0 = 0xC5A; using ability_0_t = u16;
    constexpr int ability_2 = 0xC5E; using ability_2_t = u16;
    constexpr int ability_3 = 0xC60; using ability_3_t = s16;
    constexpr int ability_6 = 0xC66; using ability_6_t = u16;
    constexpr int ability_7 = 0xC68; using ability_7_t = u16;
    constexpr int ability_8 = 0xC6A; using ability_8_t = s16;
    constexpr int ability_10 = 0xC6E; using ability_10_t = u16;
    constexpr int ability_11 = 0xC70; using ability_11_t = u16;
    constexpr int ability_12 = 0xC72; using ability_12_t = u16;
    constexpr int ability_13 = 0xC74; using ability_13_t = u16;
    constexpr int ability_14 = 0xC76; using ability_14_t = u16;
    constexpr int ability_16 = 0xC7A; using ability_16_t = u16;
    constexpr int ability_18 = 0xC7E; using ability_18_t = u16;
    constexpr int ability_20 = 0xC82; using ability_20_t = u16;
    constexpr int ability_21 = 0xC84; using ability_21_t = u16;
    constexpr int ability_22 = 0xC86; using ability_22_t = u16;
    constexpr int ability_23 = 0xC88; using ability_23_t = u16;
    constexpr int ability_24 = 0xC8A; using ability_24_t = u16;
    constexpr int ability_25 = 0xC8C; using ability_25_t = u16;
    constexpr int ability_26 = 0xC8E; using ability_26_t = u16;
    constexpr int ability_27 = 0xC90; using ability_27_t = u16;
    constexpr int ability_28 = 0xC92; using ability_28_t = u16;
    constexpr int ability_29 = 0xC94; using ability_29_t = u16;
    constexpr int ability_30 = 0xC96; using ability_30_t = s16;
    constexpr int ability_31 = 0xC98; using ability_31_t = s16;
    constexpr int ability_32 = 0xC9A; using ability_32_t = s16;
    constexpr int ability_33 = 0xC9C; using ability_33_t = s16;
    constexpr int ability_34 = 0xC9E; using ability_34_t = s16;
    constexpr int ability_35 = 0xCA0; using ability_35_t = s16;
    constexpr int ability_37 = 0xCA4; using ability_37_t = s16;
    constexpr int subcat_state = 0x1A0; using subcat_state_t = s32;
    constexpr int subcat_cursor = 0x1B4; using subcat_cursor_t = s32;
    constexpr int move_slots_flag = 0x1C8; using move_slots_flag_t = s32;
    constexpr int profile_height = 0x2B2; using profile_height_t = u8;
    constexpr int profile_music_flag = 0x2B3; using profile_music_flag_t = u8;
    constexpr int profile_video_flag = 0x2B4; using profile_video_flag_t = u8;
    constexpr int move_slot_base = 0x2F6; using move_slot_base_t = s16;
    constexpr int move_slot_flags = 0x40E; using move_slot_flags_t = s8;
    constexpr int move_rating_0_u = 0x43C; using move_rating_0_u_t = u8;
    constexpr int move_rating_5_u = 0x441; using move_rating_5_u_t = u8;
    constexpr int page_return_128 = 0x128; using page_return_128_t = s32;
    constexpr int page_return_13c = 0x13C; using page_return_13c_t = s32;
    constexpr int page_return_150 = 0x150; using page_return_150_t = s32;
    constexpr int page_return_1dc = 0x1DC; using page_return_1dc_t = s32;
    constexpr int profile_height_s = 0x2B2; using profile_height_s_t = s8;
    constexpr int profile_music_flag_s = 0x2B3; using profile_music_flag_s_t = s8;
    constexpr int profile_video_flag_s = 0x2B4; using profile_video_flag_s_t = s8;
    constexpr int ability_slot_c5c = 0xC5C; using ability_slot_c5c_t = s16;
    constexpr int ability_slot_c78 = 0xC78; using ability_slot_c78_t = u16;
    constexpr int ability_slot_ca8 = 0xCA8; using ability_slot_ca8_t = s16;
    constexpr int ally_slot_468 = 0x468; using ally_slot_468_t = u8;
    constexpr int word_74 = 0x74; using word_74_t = s32;
    constexpr int ally_slot_468_s = 0x468; using ally_slot_468_s_t = s8;
} // namespace EditorState

// Static definition of a visual effect (kind, group, flags).
namespace EffectDefinition {
    constexpr int kind = 0x0; using kind_t = u8;
    constexpr int group = 0x1; using group_t = u8;
    constexpr int flags = 0x2; using flags_t = u8;
    constexpr int byte_3 = 0x3; using byte_3_t = u8;
} // namespace EffectDefinition

// Live effect particle: an embedded bone followed by inline display-list commands (sync, colour, matrix, call).
namespace EffectParticle {
    constexpr int bone_parent = 0x0; using bone_parent_t = s32;
    constexpr int bone_next = 0x8; using bone_next_t = s32;
    constexpr int bone_vertices = 0xC; using bone_vertices_t = s32;
    constexpr int bone_display_list = 0x10; using bone_display_list_t = s32;
    constexpr int bone_draw_object = 0x14; using bone_draw_object_t = P<void>;
    constexpr int bone_hidden = 0x18; using bone_hidden_t = u8;
    constexpr int list_a_sync = 0xE0; using list_a_sync_t = s32;
    constexpr int list_a_sync_w1 = 0xE4; using list_a_sync_w1_t = s32;
    constexpr int list_a_colour_command = 0xE8; using list_a_colour_command_t = s32;
    constexpr int list_a_colour = 0xEC; using list_a_colour_t = s32;
    constexpr int list_a_matrix_command = 0xF0; using list_a_matrix_command_t = s32;
    constexpr int list_a_matrix = 0xF4; using list_a_matrix_t = s32;
    constexpr int list_a_call = 0xF8; using list_a_call_t = s32;
    constexpr int list_a_call_list = 0xFC; using list_a_call_list_t = s32;
    constexpr int list_a_end = 0x100; using list_a_end_t = s32;
    constexpr int list_a_end_w1 = 0x104; using list_a_end_w1_t = s32;
    constexpr int list_b_sync = 0x120; using list_b_sync_t = s32;
    constexpr int list_b_sync_w1 = 0x124; using list_b_sync_w1_t = s32;
    constexpr int list_b_colour_command = 0x128; using list_b_colour_command_t = s32;
    constexpr int list_b_colour = 0x12C; using list_b_colour_t = s32;
    constexpr int list_b_matrix_command = 0x130; using list_b_matrix_command_t = s32;
    constexpr int list_b_matrix = 0x134; using list_b_matrix_t = s32;
    constexpr int list_b_call = 0x138; using list_b_call_t = s32;
    constexpr int list_b_call_list = 0x13C; using list_b_call_list_t = s32;
    constexpr int list_b_end = 0x140; using list_b_end_t = s32;
    constexpr int list_b_end_w1 = 0x144; using list_b_end_w1_t = s32;
    constexpr int age = 0x160; using age_t = s16;
    constexpr int speed = 0x162; using speed_t = u16;
    constexpr int life = 0x164; using life_t = s16;
    constexpr int rate = 0x166; using rate_t = u16;
    constexpr int word_168 = 0x168; using word_168_t = s16;
    constexpr int fade = 0x16A; using fade_t = s16;
    constexpr int x = 0x16C; using x_t = s16;
    constexpr int z = 0x16E; using z_t = s16;
    constexpr int y_x6 = 0x170; using y_x6_t = u16;
    constexpr int kind = 0x172; using kind_t = s16;
    constexpr int fade_level = 0x174; using fade_level_t = f32;
} // namespace EffectParticle

// Active visual effect instance: definition, sprite, embedded bone, burst position and timer.
namespace EffectRecord {
    constexpr int definition = 0x0; using definition_t = P<void>;
    constexpr int sprite = 0x4; using sprite_t = P<void>;
    constexpr int bone_parent = 0x8; using bone_parent_t = s32;
    constexpr int bone_next = 0x10; using bone_next_t = P<void>;
    constexpr int bone_vertices = 0x14; using bone_vertices_t = s32;
    constexpr int bone_display_list = 0x18; using bone_display_list_t = s32;
    constexpr int bone_draw_object = 0x1C; using bone_draw_object_t = P<void>;
    constexpr int bone_hidden = 0x20; using bone_hidden_t = s8;
    constexpr int bone_byte_1a = 0x22; using bone_byte_1a_t = s8;
    constexpr int bone_vertex_count = 0x23; using bone_vertex_count_t = s8;
    constexpr int burst_x = 0xE4; using burst_x_t = s16;
    constexpr int burst_e6 = 0xE6; using burst_e6_t = s16;
    constexpr int burst_y = 0xE8; using burst_y_t = s16;
    constexpr int timer = 0xEC; using timer_t = s16;
    constexpr int hidden_flag = 0xEE; using hidden_flag_t = u8;
    constexpr int colour_index = 0xEF; using colour_index_t = u8;
    constexpr int colour_r = 0xF0; using colour_r_t = u8;
    constexpr int colour_g = 0xF1; using colour_g_t = u8;
    constexpr int colour_b = 0xF2; using colour_b_t = u8;
    constexpr int colour_a = 0xF3; using colour_a_t = u8;
    constexpr int bone_hidden_u = 0x20; using bone_hidden_u_t = u8;
} // namespace EffectRecord

// Game heap free-list block header (next block, size in units, tag).
namespace FreeBlock {
    constexpr int next = 0x0; using next_t = P<void>;
    constexpr int units = 0x4; using units_t = s32;
    constexpr int tag = 0xC; using tag_t = s32;
} // namespace FreeBlock

// One display-list command (two 32-bit words).
namespace Gfx {
    constexpr int w0 = 0x0; using w0_t = s32;
    constexpr int w1 = 0x4; using w1_t = s32;
    constexpr int w0_u = 0x0; using w0_u_t = u32;
    constexpr int w1_u = 0x4; using w1_u_t = u32;
} // namespace Gfx

// Display-list write cursor: pointer to the next free command.
namespace GfxCursor {
    constexpr int next = 0x0; using next_t = P<void>;
} // namespace GfxCursor

// HUD sprite record: position, anchor, scale and RGBA tint.
namespace HudSprite {
    constexpr int x = 0x0; using x_t = s16;
    constexpr int y = 0x2; using y_t = s16;
    constexpr int anchor_x = 0x4; using anchor_x_t = f32;
    constexpr int anchor_y = 0x8; using anchor_y_t = f32;
    constexpr int scale_x = 0xC; using scale_x_t = f32;
    constexpr int scale_y = 0x10; using scale_y_t = f32;
    constexpr int red = 0x14; using red_t = u8;
    constexpr int green = 0x15; using green_t = u8;
    constexpr int blue = 0x16; using blue_t = u8;
    constexpr int alpha = 0x17; using alpha_t = u8;
} // namespace HudSprite

// One entry of the intro sequence (scene, step, flags, camera page, set, men).
namespace IntroEntry {
    constexpr int scene = 0x0; using scene_t = u8;
    constexpr int step = 0x1; using step_t = s8;
    constexpr int flags = 0x2; using flags_t = u16;
    constexpr int camera_page = 0x6; using camera_page_t = s16;
    constexpr int set = 0xA; using set_t = s16;
    constexpr int men = 0xC; using men_t = s32;
} // namespace IntroEntry

// Intro picture layer: embedded bone, picture, position, scale and frame animation.
namespace IntroLayer {
    constexpr int bone_parent = 0x0; using bone_parent_t = P<void>;
    constexpr int bone_next = 0x8; using bone_next_t = s32;
    constexpr int bone_vertices = 0xC; using bone_vertices_t = s32;
    constexpr int bone_display_list = 0x10; using bone_display_list_t = P<void>;
    constexpr int bone_draw_object = 0x14; using bone_draw_object_t = P<void>;
    constexpr int bone_hidden = 0x18; using bone_hidden_t = u8;
    constexpr int picture = 0xDC; using picture_t = P<void>;
    constexpr int x = 0xE0; using x_t = s16;
    constexpr int y = 0xE2; using y_t = s16;
    constexpr int scale = 0xE4; using scale_t = u16;
    constexpr int frame = 0xE6; using frame_t = s16;
    constexpr int shown = 0xE8; using shown_t = u8;
    constexpr int frame_count = 0xE9; using frame_count_t = u8;
    constexpr int y_pos = 0xEA; using y_pos_t = s16;
    constexpr int loop_frame = 0xEC; using loop_frame_t = s16;
    constexpr int angle = 0xEE; using angle_t = s16;
} // namespace IntroLayer

// Wrestler staged in the intro: step list, position, facing, current step and frame.
namespace IntroMan {
    constexpr int steps = 0x0; using steps_t = s32;
    constexpr int x = 0x4; using x_t = f32;
    constexpr int y = 0x8; using y_t = f32;
    constexpr int z = 0xC; using z_t = f32;
    constexpr int facing = 0x10; using facing_t = s32;
    constexpr int step = 0x14; using step_t = s16;
    constexpr int frame = 0x16; using frame_t = s16;
} // namespace IntroMan

// One scripted movement step for an intro wrestler (duration, start and end placement, flags).
namespace IntroManStep {
    constexpr int word_2 = 0x2; using word_2_t = u16;
    constexpr int word_4 = 0x4; using word_4_t = u16;
    constexpr int duration = 0x6; using duration_t = s16;
    constexpr int x = 0x8; using x_t = s16;
    constexpr int y = 0xA; using y_t = s16;
    constexpr int z = 0xC; using z_t = s16;
    constexpr int facing = 0xE; using facing_t = s16;
    constexpr int flags = 0x10; using flags_t = u16;
    constexpr int end_x = 0x1C; using end_x_t = s16;
    constexpr int end_y = 0x1E; using end_y_t = s16;
    constexpr int end_z = 0x20; using end_z_t = s16;
    constexpr int end_facing = 0x22; using end_facing_t = s16;
} // namespace IntroManStep

// Intro picture descriptor (file, size, flags, position).
namespace IntroPicture {
    constexpr int file = 0x0; using file_t = u16;
    constexpr int width = 0x2; using width_t = u16;
    constexpr int height = 0x4; using height_t = u16;
    constexpr int flags = 0xA; using flags_t = u16;
    constexpr int x = 0xC; using x_t = u16;
    constexpr int y = 0xE; using y_t = u16;
} // namespace IntroPicture

// Built wrestler looks record (body, skin, attire, head, face, hair and more) used to assemble a model.
namespace Looks {
    constexpr int body_type = 0x0; using body_type_t = s8;
    constexpr int skin = 0x1; using skin_t = s8;
    constexpr int ring_attire = 0x3; using ring_attire_t = s8;
    constexpr int ring_attire_colour_1 = 0x4; using ring_attire_colour_1_t = s8;
    constexpr int ring_attire_colour_2 = 0x5; using ring_attire_colour_2_t = s8;
    constexpr int upper_body = 0x6; using upper_body_t = s8;
    constexpr int upper_body_colour_1 = 0x7; using upper_body_colour_1_t = s8;
    constexpr int upper_body_colour_2 = 0x8; using upper_body_colour_2_t = s8;
    constexpr int entrance_attire = 0x9; using entrance_attire_t = s8;
    constexpr int entrance_attire_colour_1 = 0xA; using entrance_attire_colour_1_t = s8;
    constexpr int entrance_attire_colour_2 = 0xB; using entrance_attire_colour_2_t = s8;
    constexpr int head = 0xC; using head_t = s8;
    constexpr int face = 0xF; using face_t = s8;
    constexpr int hair = 0x12; using hair_t = s8;
    constexpr int hair_colour = 0x13; using hair_colour_t = s8;
    constexpr int front_hair = 0x15; using front_hair_t = s8;
    constexpr int front_hair_colour = 0x16; using front_hair_colour_t = u8;
    constexpr int facial_hair = 0x18; using facial_hair_t = s8;
    constexpr int mask = 0x1B; using mask_t = s8;
    constexpr int gloves = 0x1E; using gloves_t = s8;
    constexpr int gloves_colour = 0x1F; using gloves_colour_t = s8;
    constexpr int left_elbow = 0x21; using left_elbow_t = s8;
    constexpr int left_elbow_colour = 0x22; using left_elbow_colour_t = s8;
    constexpr int right_elbow = 0x24; using right_elbow_t = s8;
    constexpr int right_elbow_colour = 0x25; using right_elbow_colour_t = s8;
    constexpr int wrist = 0x27; using wrist_t = s8;
    constexpr int wrist_colour = 0x28; using wrist_colour_t = s8;
    constexpr int left_knee = 0x2A; using left_knee_t = s8;
    constexpr int left_knee_colour = 0x2B; using left_knee_colour_t = s8;
    constexpr int right_knee = 0x2D; using right_knee_t = s8;
    constexpr int right_knee_colour = 0x2E; using right_knee_colour_t = s8;
    constexpr int boots = 0x30; using boots_t = s8;
    constexpr int boots_colour_1 = 0x31; using boots_colour_1_t = s8;
    constexpr int boots_colour_2 = 0x32; using boots_colour_2_t = s8;
    constexpr int tattoo = 0x33; using tattoo_t = s8;
    constexpr int hat = 0x36; using hat_t = s8;
    constexpr int hat_colour = 0x37; using hat_colour_t = s8;
    constexpr int weapon = 0x39; using weapon_t = s8;
    constexpr int photo = 0x3C; using photo_t = s8;
} // namespace Looks

// Per-wrestler match constants: walk row, move variant table, recovery rates, personality, weight class, ability and move bits.
namespace MatchInfo {
    constexpr int walk_row = 0x0; using walk_row_t = u8;
    constexpr int move_variant_table = 0x1; using move_variant_table_t = u8;
    constexpr int rest_recovery = 0x3; using rest_recovery_t = u8;
    constexpr int rest_recovery_bleeding = 0x4; using rest_recovery_bleeding_t = u8;
    constexpr int personality = 0x5; using personality_t = u8;
    constexpr int weapon_plan_chance = 0x6; using weapon_plan_chance_t = s8;
    constexpr int own_object_kind = 0x8; using own_object_kind_t = u8;
    constexpr int favourite_object_kind = 0x9; using favourite_object_kind_t = u8;
    constexpr int attack_by_part = 0xA; using attack_by_part_t = u8;
    constexpr int defence_by_part = 0xF; using defence_by_part_t = u8;
    constexpr int weight_class = 0x15; using weight_class_t = u8;
    constexpr int ability_bits = 0x34; using ability_bits_t = s32;
    constexpr int move_bits = 0x38; using move_bits_t = s32;
    constexpr int special_move_bits = 0x3C; using special_move_bits_t = u16;
    constexpr int move_variant_table_s = 0x1; using move_variant_table_s_t = s8;
    constexpr int byte_7 = 0x7; using byte_7_t = s8;
    constexpr int byte_18 = 0x18; using byte_18_t = s8;
} // namespace MatchInfo

// In-match object such as a weapon, ladder or prop: holder, kind, climbers, flags, wobble and placement.
namespace MatchObject {
    constexpr int holder = 0x0; using holder_t = s32;
    constexpr int kind = 0x4; using kind_t = s32;
    constexpr int kind_low = 0x6; using kind_low_t = s16;
    constexpr int held_by = 0x8; using held_by_t = s32;
    constexpr int held_by_low = 0xA; using held_by_low_t = s16;
    constexpr int last_holder = 0xC; using last_holder_t = s32;
    constexpr int link_10 = 0x10; using link_10_t = s32;
    constexpr int climber_side_0 = 0x14; using climber_side_0_t = s32;
    constexpr int climber_side_1 = 0x18; using climber_side_1_t = s32;
    constexpr int tip_count = 0x1C; using tip_count_t = s32;
    constexpr int flags = 0x20; using flags_t = u16;
    constexpr int wobble_time = 0x24; using wobble_time_t = s32;
    constexpr int wobble_x = 0x28; using wobble_x_t = f32;
    constexpr int wobble_y = 0x2C; using wobble_y_t = f32;
    constexpr int wobble_z = 0x30; using wobble_z_t = f32;
    constexpr int kept_angle_34 = 0x34; using kept_angle_34_t = s32;
    constexpr int kept_angle_38 = 0x38; using kept_angle_38_t = s32;
    constexpr int kept_angle_3c = 0x3C; using kept_angle_3c_t = s32;
    constexpr int kept_angle_40 = 0x40; using kept_angle_40_t = s32;
    constexpr int x = 0x44; using x_t = f32;
    constexpr int y = 0x48; using y_t = f32;
    constexpr int z = 0x4C; using z_t = f32;
    constexpr int angle_50 = 0x50; using angle_50_t = s32;
    constexpr int angle_54 = 0x54; using angle_54_t = s32;
    constexpr int angle_58 = 0x58; using angle_58_t = s32;
    constexpr int angle_5c = 0x5C; using angle_5c_t = s32;
    constexpr int velocity_x = 0x60; using velocity_x_t = f32;
    constexpr int velocity_y = 0x64; using velocity_y_t = f32;
    constexpr int velocity_z = 0x68; using velocity_z_t = f32;
    constexpr int spin_6c = 0x6C; using spin_6c_t = s32;
    constexpr int spin_70 = 0x70; using spin_70_t = s32;
    constexpr int spin_74 = 0x74; using spin_74_t = s32;
    constexpr int spin = 0x78; using spin_t = f32;
    constexpr int gravity = 0x7C; using gravity_t = f32;
    constexpr int unknown_80 = 0x80; using unknown_80_t = f32;
    constexpr int unknown_84 = 0x84; using unknown_84_t = f32;
    constexpr int spin_step_88 = 0x88; using spin_step_88_t = f32;
    constexpr int spin_step_8c = 0x8C; using spin_step_8c_t = f32;
    constexpr int spin_step_90 = 0x90; using spin_step_90_t = s32;
    constexpr int spin_94 = 0x94; using spin_94_t = s32;
    constexpr int effect_speed_98 = 0x98; using effect_speed_98_t = f32;
    constexpr int effect_speed_9c = 0x9C; using effect_speed_9c_t = f32;
    constexpr int effect_speed_a0 = 0xA0; using effect_speed_a0_t = f32;
    constexpr int effect_speed_a0_step = 0xA4; using effect_speed_a0_step_t = f32;
    constexpr int kept_x = 0xA8; using kept_x_t = f32;
    constexpr int kept_y = 0xAC; using kept_y_t = f32;
    constexpr int kept_z = 0xB0; using kept_z_t = f32;
    constexpr int flags_w = 0x20; using flags_w_t = s32;
    constexpr int x_i = 0x44; using x_i_t = s32;
    constexpr int z_i = 0x4C; using z_i_t = s32;
} // namespace MatchObject

// Live menu row: position, slide offset, flags, current choice and value, animation state and help text.
namespace MenuRow {
    constexpr int x = 0x40; using x_t = f32;
    constexpr int y = 0x44; using y_t = f32;
    constexpr int slide_offset = 0x48; using slide_offset_t = s16;
    constexpr int flags = 0x4A; using flags_t = u16;
    constexpr int choice = 0x4C; using choice_t = s8;
    constexpr int value = 0x4D; using value_t = s8;
    constexpr int stored_choice = 0x4E; using stored_choice_t = u8;
    constexpr int slide_speed = 0x4F; using slide_speed_t = u8;
    constexpr int bar_position = 0x50; using bar_position_t = s16;
    constexpr int wobble_phase = 0x54; using wobble_phase_t = s16;
    constexpr int alpha = 0x56; using alpha_t = u8;
    constexpr int unlit = 0x57; using unlit_t = u8;
    constexpr int help_text = 0x5A; using help_text_t = u16;
    constexpr int word_5c = 0x5C; using word_5c_t = u16;
    constexpr int layer = 0x5E; using layer_t = u16;
    constexpr int label = 0x60; using label_t = u16;
    constexpr int label_index = 0x61; using label_index_t = u8;
    constexpr int kind_data = 0x62; using kind_data_t = u16;
    constexpr int def = 0x64; using def_t = P<void>;
    constexpr int style = 0x68; using style_t = P<void>;
    constexpr int draw_object = 0x6C; using draw_object_t = s32;
    constexpr int list_top = 0x74; using list_top_t = s16;
    constexpr int list_count = 0x76; using list_count_t = s16;
    constexpr int word_78 = 0x78; using word_78_t = s16;
    constexpr int word_7a = 0x7A; using word_7a_t = s16;
    constexpr int word_7c = 0x7C; using word_7c_t = u16;
    constexpr int flags_hi = 0x4B; using flags_hi_t = u8;
    constexpr int flag_63 = 0x63; using flag_63_t = u8;
    constexpr int row_word_8 = 0x8; using row_word_8_t = s32;
    constexpr int row_word_18 = 0x18; using row_word_18_t = s32;
    constexpr int word_5c_s = 0x5C; using word_5c_s_t = s16;
    constexpr int label_s = 0x60; using label_s_t = s16;
    constexpr int label_w = 0x60; using label_w_t = s32;
    constexpr int def_u = 0x64; using def_u_t = u32;
    constexpr int byte_4c = 0x4C; using byte_4c_t = s8;
    constexpr int kind_data_s = 0x62; using kind_data_s_t = s16;
    constexpr int field_79 = 0x79; using field_79_t = u8;
    constexpr int field_7b = 0x7B; using field_7b_t = u8;
    constexpr int word_74 = 0x74; using word_74_t = s16;
    constexpr int word_4a = 0x4A; using word_4a_t = s16;
    constexpr int word_4a_u = 0x4A; using word_4a_u_t = u16;
    constexpr int byte_56 = 0x56; using byte_56_t = s8;
    constexpr int byte_56_u = 0x56; using byte_56_u_t = u8;
    constexpr int byte_77 = 0x77; using byte_77_t = u8;
    constexpr int byte_75 = 0x75; using byte_75_t = u8;
} // namespace MenuRow

// Static menu row definition: position, up/down/left/right links, label, help text, style and action.
namespace MenuRowDef {
    constexpr int x = 0x0; using x_t = s16;
    constexpr int y = 0x2; using y_t = s16;
    constexpr int word_4 = 0x4; using word_4_t = u16;
    constexpr int up = 0x6; using up_t = u8;
    constexpr int down = 0x7; using down_t = u8;
    constexpr int left = 0x8; using left_t = u8;
    constexpr int right = 0x9; using right_t = u8;
    constexpr int label = 0xA; using label_t = u16;
    constexpr int help_text = 0xC; using help_text_t = u16;
    constexpr int style = 0xE; using style_t = u8;
    constexpr int anim_flags = 0xF; using anim_flags_t = u8;
    constexpr int linked_item = 0x10; using linked_item_t = s16;
    constexpr int action = 0x12; using action_t = s16;
    constexpr int flags = 0x14; using flags_t = u16;
} // namespace MenuRowDef

// Menu screen record: page entry, cursor, slide / ease state, row array, root bone and draw state.
namespace MenuScreen {
    constexpr int page_entry = 0x0; using page_entry_t = P<void>;
    constexpr int cursor = 0x4; using cursor_t = s16;
    constexpr int cleared_at_start = 0x6; using cleared_at_start_t = s16;
    constexpr int moving = 0xA; using moving_t = u16;
    constexpr int x_offset = 0xC; using x_offset_t = s16;
    constexpr int ease_value = 0xE; using ease_value_t = u16;
    constexpr int ease_step = 0x12; using ease_step_t = u16;
    constexpr int rows = 0x14; using rows_t = P<void>;
    constexpr int bone = 0x58; using bone_t = u8;
    constexpr int draw_state = 0x5C; using draw_state_t = s32;
    constexpr int matrix = 0x74; using matrix_t = u8;
    constexpr int draw_state_134 = 0x134; using draw_state_134_t = s32;
} // namespace MenuScreen

// Point and command pool for built meshes (buffers, room and used counts).
namespace MeshPool {
    constexpr int points = 0x0; using points_t = s32;
    constexpr int point_room = 0x4; using point_room_t = u16;
    constexpr int points_used = 0x6; using points_used_t = u16;
    constexpr int commands = 0x8; using commands_t = s32;
    constexpr int command_room = 0xC; using command_room_t = u16;
    constexpr int commands_used = 0xE; using commands_used_t = u16;
    constexpr int points_used_s = 0x6; using points_used_s_t = s16;
    constexpr int commands_used_s = 0xE; using commands_used_s_t = s16;
} // namespace MeshPool

// Loaded model part: triangle and point counts, texture size, data block and command lists.
namespace ModelPart {
    constexpr int loaded = 0x0; using loaded_t = u8;
    constexpr int triangle_count = 0x1; using triangle_count_t = s8;
    constexpr int point_count = 0x2; using point_count_t = s8;
    constexpr int first_point = 0x3; using first_point_t = s8;
    constexpr int first_group_size = 0x4; using first_group_size_t = s8;
    constexpr int second_group_size = 0x5; using second_group_size_t = s8;
    constexpr int flag_6 = 0x6; using flag_6_t = u8;
    constexpr int texture_width = 0x8; using texture_width_t = s16;
    constexpr int texture_height = 0xA; using texture_height_t = s16;
    constexpr int picture_size = 0xC; using picture_size_t = s32;
    constexpr int block = 0x10; using block_t = s32;
    constexpr int points = 0x14; using points_t = s32;
    constexpr int commands = 0x18; using commands_t = s32;
    constexpr int triangle_commands = 0x1C; using triangle_commands_t = s32;
    constexpr int picture = 0x20; using picture_t = s32;
    constexpr int palette = 0x24; using palette_t = s32;
    constexpr int group_a = 0x28; using group_a_t = s32;
    constexpr int group_b = 0x2C; using group_b_t = s32;
    constexpr int pool = 0x30; using pool_t = s32;
    constexpr int commands_u = 0x18; using commands_u_t = u32;
    constexpr int commands_b = 0x18; using commands_b_t = u8;
    constexpr int palette_u = 0x24; using palette_u_t = u32;
} // namespace ModelPart

// Entry in a move list (kind, animation and parameter words).
namespace MoveListEntry {
    constexpr int byte_0 = 0x0; using byte_0_t = u8;
    constexpr int kind = 0x2; using kind_t = u16;
    constexpr int word_4 = 0x4; using word_4_t = s16;
    constexpr int animation = 0x6; using animation_t = u16;
    constexpr int word_8 = 0x8; using word_8_t = s16;
    constexpr int word_a = 0xA; using word_a_t = s16;
} // namespace MoveListEntry

// Move data record: reach, target body points, flags and damage bytes.
namespace MoveRecord {
    constexpr int reach = 0x4; using reach_t = s16;
    constexpr int body_point = 0xD; using body_point_t = u8;
    constexpr int body_point_10 = 0x10; using body_point_10_t = u8;
    constexpr int flags = 0x20; using flags_t = s32;
    constexpr int byte_c = 0xC; using byte_c_t = s8;
    constexpr int b6 = 0x6; using b6_t = u8;
    constexpr int b9 = 0x9; using b9_t = u8;
    constexpr int b10 = 0xA; using b10_t = u8;
    constexpr int body_point_10_s = 0x10; using body_point_10_s_t = s8;
    constexpr int byte_7 = 0x7; using byte_7_t = s8;
    constexpr int b9_s = 0x9; using b9_s_t = s8;
    constexpr int b10_s = 0xA; using b10_s_t = s8;
    constexpr int byte_18 = 0x18; using byte_18_t = s8;
    constexpr int byte_11 = 0x11; using byte_11_t = u8;
    constexpr int word_66 = 0x66; using word_66_t = s16;
} // namespace MoveRecord

// 4x4 floating-point matrix (m00 .. m33).
namespace MtxF {
    constexpr int m00 = 0x0; using m00_t = f32;
    constexpr int m01 = 0x4; using m01_t = f32;
    constexpr int m02 = 0x8; using m02_t = f32;
    constexpr int m03 = 0xC; using m03_t = f32;
    constexpr int m10 = 0x10; using m10_t = f32;
    constexpr int m11 = 0x14; using m11_t = f32;
    constexpr int m12 = 0x18; using m12_t = f32;
    constexpr int m13 = 0x1C; using m13_t = f32;
    constexpr int m20 = 0x20; using m20_t = f32;
    constexpr int m21 = 0x24; using m21_t = f32;
    constexpr int m22 = 0x28; using m22_t = f32;
    constexpr int m23 = 0x2C; using m23_t = f32;
    constexpr int m30 = 0x30; using m30_t = f32;
    constexpr int m31 = 0x34; using m31_t = f32;
    constexpr int m32 = 0x38; using m32_t = f32;
    constexpr int m33 = 0x3C; using m33_t = f32;
} // namespace MtxF

// n_audio virtual voice (links, physical voice, wave table, state, priority, fx bus, unity pitch).
namespace NALVoice {
    constexpr int next = 0x0; using next_t = P<void>;
    constexpr int prev = 0x4; using prev_t = P<void>;
    constexpr int pvoice = 0x8; using pvoice_t = P<void>;
    constexpr int table = 0xC; using table_t = s32;
    constexpr int client_private = 0x10; using client_private_t = s32;
    constexpr int state = 0x14; using state_t = s16;
    constexpr int priority = 0x16; using priority_t = u16;
    constexpr int fx_bus = 0x18; using fx_bus_t = u16;
    constexpr int unity_pitch = 0x1A; using unity_pitch_t = s16;
} // namespace NALVoice

// n_audio auxiliary (effects) bus: source list and effect unit.
namespace NAuxBus {
    constexpr int source_count = 0x14; using source_count_t = s32;
    constexpr int max_sources = 0x18; using max_sources_t = s32;
    constexpr int sources = 0x1C; using sources_t = s32;
    constexpr int fx = 0x20; using fx_t = P<void>;
    constexpr int fx_array = 0x24; using fx_array_t = P<void>;
    constexpr int sources_u = 0x1C; using sources_u_t = u32;
} // namespace NAuxBus

// n_audio physical voice: decoder loop state plus resampler and envelope-mixer state.
namespace NPVoice {
    constexpr int next = 0x0; using next_t = P<void>;
    constexpr int prev = 0x4; using prev_t = P<void>;
    constexpr int voice = 0x8; using voice_t = P<void>;
    constexpr int state = 0xC; using state_t = P<void>;
    constexpr int loop_state = 0x10; using loop_state_t = P<void>;
    constexpr int loop_start = 0x14; using loop_start_t = u32;
    constexpr int loop_end = 0x18; using loop_end_t = u32;
    constexpr int loop_count = 0x1C; using loop_count_t = s32;
    constexpr int table = 0x20; using table_t = P<s32>;
    constexpr int book_size = 0x24; using book_size_t = s32;
    constexpr int dma = 0x28; using dma_t = s32;
    constexpr int dma_state = 0x2C; using dma_state_t = s32;
    constexpr int sample = 0x30; using sample_t = s32;
    constexpr int last_sample = 0x34; using last_sample_t = s32;
    constexpr int first = 0x38; using first_t = s32;
    constexpr int mem_in = 0x3C; using mem_in_t = s32;
    constexpr int rs_state = 0x40; using rs_state_t = P<void>;
    constexpr int ratio = 0x44; using ratio_t = f32;
    constexpr int unity_pitch = 0x48; using unity_pitch_t = s32;
    constexpr int rs_delta = 0x4C; using rs_delta_t = f32;
    constexpr int rs_first = 0x50; using rs_first_t = s32;
    constexpr int em_state = 0x54; using em_state_t = P<void>;
    constexpr int pan = 0x58; using pan_t = s16;
    constexpr int volume = 0x5A; using volume_t = s16;
    constexpr int cvol_l = 0x5C; using cvol_l_t = s16;
    constexpr int cvol_r = 0x5E; using cvol_r_t = s16;
    constexpr int dry_amount = 0x60; using dry_amount_t = s16;
    constexpr int wet_amount = 0x62; using wet_amount_t = s16;
    constexpr int lratl = 0x64; using lratl_t = u16;
    constexpr int lratm = 0x66; using lratm_t = s16;
    constexpr int ltgt = 0x68; using ltgt_t = s16;
    constexpr int rratl = 0x6A; using rratl_t = u16;
    constexpr int rratm = 0x6C; using rratm_t = s16;
    constexpr int rtgt = 0x6E; using rtgt_t = s16;
    constexpr int em_delta = 0x70; using em_delta_t = s32;
    constexpr int segment_end = 0x74; using segment_end_t = s32;
    constexpr int em_first = 0x78; using em_first_t = s32;
    constexpr int ctrl_list = 0x7C; using ctrl_list_t = P<void>;
    constexpr int ctrl_tail = 0x80; using ctrl_tail_t = P<void>;
    constexpr int motion = 0x84; using motion_t = s32;
    constexpr int offset = 0x88; using offset_t = s32;
} // namespace NPVoice

// n_audio synthesizer driver state (players, voice lists, timing, parameter pool, buses).
namespace NSynth {
    constexpr int player_list = 0x0; using player_list_t = s32;
    constexpr int free_voices = 0x4; using free_voices_t = s32;
    constexpr int free_voices_prev = 0x8; using free_voices_prev_t = s32;
    constexpr int used_voices = 0xC; using used_voices_t = s32;
    constexpr int used_voices_prev = 0x10; using used_voices_prev_t = s32;
    constexpr int waiting_voices = 0x14; using waiting_voices_t = s32;
    constexpr int waiting_voices_prev = 0x18; using waiting_voices_prev_t = s32;
    constexpr int current_time = 0x1C; using current_time_t = s32;
    constexpr int next_call_time = 0x20; using next_call_time_t = s32;
    constexpr int dma_new = 0x24; using dma_new_t = s32;
    constexpr int free_params = 0x2C; using free_params_t = s32;
    constexpr int record_30 = 0x30; using record_30_t = s32;
    constexpr int main_bus = 0x34; using main_bus_t = s32;
    constexpr int voice_count = 0x38; using voice_count_t = s32;
    constexpr int output_rate = 0x40; using output_rate_t = s32;
    constexpr int max_out_samples = 0x44; using max_out_samples_t = s32;
    constexpr int output_buffer = 0x48; using output_buffer_t = s32;
    constexpr int first_frame = 0x4C; using first_frame_t = s32;
    constexpr int head_28 = 0x28; using head_28_t = s32;
    constexpr int tail_3c = 0x3C; using tail_3c_t = s32;
    constexpr int main_bus_30 = 0x30; using main_bus_30_t = s32;
} // namespace NSynth

// libultra device manager record (thread, command / event / access queues, DMA functions).
namespace OSDevMgr {
    constexpr int active = 0x0; using active_t = s32;
    constexpr int thread = 0x4; using thread_t = s32;
    constexpr int command_queue = 0x8; using command_queue_t = s32;
    constexpr int event_queue = 0xC; using event_queue_t = s32;
    constexpr int access_queue = 0x10; using access_queue_t = s32;
    constexpr int dma = 0x14; using dma_t = s32;
    constexpr int edma = 0x18; using edma_t = s32;
} // namespace OSDevMgr

// Controller Pak ID block (serial numbers, device id, bank count, version, checksums).
namespace OSPackId {
    constexpr int repaired = 0x0; using repaired_t = s32;
    constexpr int random = 0x4; using random_t = s32;
    constexpr int serial_mid_high = 0x8; using serial_mid_high_t = s32;
    constexpr int serial_mid_low = 0xC; using serial_mid_low_t = s32;
    constexpr int serial_low_high = 0x10; using serial_low_high_t = s32;
    constexpr int serial_low_low = 0x14; using serial_low_low_t = s32;
    constexpr int device_id = 0x18; using device_id_t = u16;
    constexpr int banks = 0x1A; using banks_t = u8;
    constexpr int version = 0x1B; using version_t = u8;
    constexpr int checksum = 0x1C; using checksum_t = u16;
    constexpr int inverted_checksum = 0x1E; using inverted_checksum_t = u16;
} // namespace OSPackId

// Controller Pak file-system handle (status, queue, channel, label, directory and inode layout).
namespace OSPfs {
    constexpr int status = 0x0; using status_t = s32;
    constexpr int queue = 0x4; using queue_t = P<void>;
    constexpr int channel = 0x8; using channel_t = s32;
    constexpr int id = 0xC; using id_t = u8;
    constexpr int label = 0x2C; using label_t = u8;
    constexpr int version = 0x4C; using version_t = s32;
    constexpr int dir_size = 0x50; using dir_size_t = s32;
    constexpr int inode_table = 0x54; using inode_table_t = s32;
    constexpr int minode_table = 0x58; using minode_table_t = s32;
    constexpr int dir_table = 0x5C; using dir_table_t = s32;
    constexpr int inode_start_page = 0x60; using inode_start_page_t = s32;
    constexpr int banks = 0x64; using banks_t = u8;
    constexpr int activebank = 0x65; using activebank_t = u8;
} // namespace OSPfs

// libultra peripheral-interface handle (bus timing, domain, base address, transfer info).
namespace OSPiHandle {
    constexpr int next = 0x0; using next_t = P<void>;
    constexpr int type = 0x4; using type_t = u8;
    constexpr int latency = 0x5; using latency_t = u8;
    constexpr int page_size = 0x6; using page_size_t = u8;
    constexpr int release_duration = 0x7; using release_duration_t = u8;
    constexpr int pulse_width = 0x8; using pulse_width_t = u8;
    constexpr int domain = 0x9; using domain_t = u8;
    constexpr int base_address = 0xC; using base_address_t = s32;
    constexpr int transfer_count = 0x14; using transfer_count_t = u32;
    constexpr int cmd_kind = 0x18; using cmd_kind_t = u16;
    constexpr int cmd_index = 0x1A; using cmd_index_t = u16;
    constexpr int status = 0x1C; using status_t = s32;
    constexpr int transfer_domain = 0x24; using transfer_domain_t = s32;
} // namespace OSPiHandle

// libultra timer list node (interval, remaining value, message queue and message).
namespace OSTimer {
    constexpr int next = 0x0; using next_t = P<void>;
    constexpr int prev = 0x4; using prev_t = P<void>;
    constexpr int interval_high = 0x8; using interval_high_t = s32;
    constexpr int interval_low = 0xC; using interval_low_t = s32;
    constexpr int value_high = 0x10; using value_high_t = s32;
    constexpr int value_low = 0x14; using value_low_t = s32;
    constexpr int queue = 0x18; using queue_t = s32;
    constexpr int message = 0x1C; using message_t = s32;
} // namespace OSTimer

// libultra video-interface context (state, retrace count, framebuffer, mode, scaling).
namespace OSViContext {
    constexpr int state = 0x0; using state_t = u16;
    constexpr int retrace_count = 0x2; using retrace_count_t = u16;
    constexpr int frame_buffer = 0x4; using frame_buffer_t = s32;
    constexpr int mode = 0x8; using mode_t = P<void>;
    constexpr int control = 0xC; using control_t = s32;
    constexpr int message_queue = 0x10; using message_queue_t = s32;
    constexpr int message = 0x14; using message_t = s32;
    constexpr int x_factor = 0x18; using x_factor_t = f32;
    constexpr int x_offset = 0x1C; using x_offset_t = u16;
    constexpr int x_scale = 0x20; using x_scale_t = s32;
    constexpr int y_factor = 0x24; using y_factor_t = f32;
    constexpr int y_offset = 0x28; using y_offset_t = u16;
    constexpr int y_scale = 0x2C; using y_scale_t = s32;
} // namespace OSViContext

// libultra video mode descriptor (type plus common and per-field register values).
namespace OSViMode {
    constexpr int type = 0x0; using type_t = u8;
    constexpr int control = 0x4; using control_t = s32;
    constexpr int width = 0x8; using width_t = s32;
    constexpr int burst = 0xC; using burst_t = s32;
    constexpr int v_sync = 0x10; using v_sync_t = s32;
    constexpr int h_sync = 0x14; using h_sync_t = s32;
    constexpr int leap = 0x18; using leap_t = s32;
    constexpr int h_start = 0x1C; using h_start_t = s32;
    constexpr int x_scale = 0x20; using x_scale_t = s32;
    constexpr int v_current = 0x24; using v_current_t = s32;
    constexpr int origin = 0x28; using origin_t = s32;
    constexpr int y_scale = 0x2C; using y_scale_t = s32;
    constexpr int v_start = 0x30; using v_start_t = s32;
    constexpr int v_burst = 0x34; using v_burst_t = s32;
    constexpr int v_intr = 0x38; using v_intr_t = s32;
} // namespace OSViMode

// Placement record for an object shape (holder, kind, position, three angles).
namespace ObjectShape {
    constexpr int done = 0x0; using done_t = s8;
    constexpr int kind_entry = 0x1; using kind_entry_t = s8;
    constexpr int holder = 0x2; using holder_t = s8;
    constexpr int kind = 0x3; using kind_t = s8;
    constexpr int x = 0x4; using x_t = f32;
    constexpr int y = 0x8; using y_t = f32;
    constexpr int z = 0xC; using z_t = f32;
    constexpr int angle_1 = 0x10; using angle_1_t = s32;
    constexpr int angle_2 = 0x14; using angle_2_t = s32;
    constexpr int angle_3 = 0x18; using angle_3_t = s32;
} // namespace ObjectShape

// Menu page entry: pointer to its row definitions and their count.
namespace PageEntry {
    constexpr int defs = 0x0; using defs_t = P<void>;
    constexpr int count = 0x4; using count_t = u8;
} // namespace PageEntry

// Particle emitter settings (rate, spread, position).
namespace ParticleEmitter {
    constexpr int every = 0x0; using every_t = u16;
    constexpr int spread = 0x2; using spread_t = s16;
    constexpr int x = 0x4; using x_t = s16;
    constexpr int y = 0x6; using y_t = s16;
    constexpr int z = 0x8; using z_t = s16;
} // namespace ParticleEmitter

// Internal printf formatting state (value, digit counts, precision, width, flags, qualifier).
namespace Pft {
    constexpr int value = 0x0; using value_t = s32;
    constexpr int value_low = 0x4; using value_low_t = s32;
    constexpr int s = 0x8; using s_t = s32;
    constexpr int n0 = 0xC; using n0_t = s32;
    constexpr int nz0 = 0x10; using nz0_t = s32;
    constexpr int n1 = 0x14; using n1_t = s32;
    constexpr int nz1 = 0x18; using nz1_t = s32;
    constexpr int n2 = 0x1C; using n2_t = s32;
    constexpr int nz2 = 0x20; using nz2_t = s32;
    constexpr int precision = 0x24; using precision_t = s32;
    constexpr int width = 0x28; using width_t = s32;
    constexpr int nchar = 0x2C; using nchar_t = s32;
    constexpr int flags = 0x30; using flags_t = s32;
    constexpr int qualifier = 0x34; using qualifier_t = s8;
    constexpr int word_6 = 0x6; using word_6_t = u16;
} // namespace Pft

// Picture file header (width, height, bit depth, colour count, palette).
namespace PictureFile {
    constexpr int width = 0x4; using width_t = u16;
    constexpr int height = 0x6; using height_t = u16;
    constexpr int bits = 0x8; using bits_t = u8;
    constexpr int colour_count = 0xA; using colour_count_t = u16;
    constexpr int palette = 0x10; using palette_t = u8;
} // namespace PictureFile

// Loaded picture handle (picture and palette pointers).
namespace PictureHandle {
    constexpr int picture = 0x0; using picture_t = s32;
    constexpr int palette = 0x4; using palette_t = s32;
} // namespace PictureHandle

// Position plus three angles, with alternate integer / float typed overlays of the same slots.
namespace Placement {
    constexpr int x = 0x0; using x_t = f32;
    constexpr int y = 0x4; using y_t = f32;
    constexpr int z = 0x8; using z_t = f32;
    constexpr int angle_c = 0xC; using angle_c_t = s32;
    constexpr int angle_10 = 0x10; using angle_10_t = s32;
    constexpr int angle_14 = 0x14; using angle_14_t = s32;
    constexpr int word_18 = 0x18; using word_18_t = f32;
    constexpr int word_18_i = 0x18; using word_18_i_t = s32;
    constexpr int x_i = 0x0; using x_i_t = s32;
    constexpr int y_i = 0x4; using y_i_t = s32;
    constexpr int z_i = 0x8; using z_i_t = s32;
    constexpr int angle_c_f = 0xC; using angle_c_f_t = f32;
} // namespace Placement

// Posed mesh such as a hand pose: counts, points, commands and pool.
namespace PoseMesh {
    constexpr int loaded = 0x0; using loaded_t = s8;
    constexpr int triangle_count = 0x1; using triangle_count_t = s8;
    constexpr int point_count = 0x2; using point_count_t = s8;
    constexpr int points = 0x4; using points_t = s32;
    constexpr int commands = 0x8; using commands_t = s32;
    constexpr int pool = 0xC; using pool_t = s32;
} // namespace PoseMesh

// Ring-rope push state (kind, frames, current and target offsets, per-frame step).
namespace RopePush {
    constexpr int kind = 0x0; using kind_t = s16;
    constexpr int frames = 0x2; using frames_t = s16;
    constexpr int place = 0x4; using place_t = s32;
    constexpr int current_y = 0x8; using current_y_t = f32;
    constexpr int current_z = 0xC; using current_z_t = f32;
    constexpr int target_y = 0x14; using target_y_t = f32;
    constexpr int target_z = 0x18; using target_z_t = f32;
    constexpr int step_y = 0x20; using step_y_t = f32;
    constexpr int step_z = 0x24; using step_z_t = f32;
    constexpr int place_f = 0x4; using place_f_t = f32;
} // namespace RopePush

// Roster entry: name, short name, nickname, packed looks, weight and video.
namespace RosterRecord {
    constexpr int name = 0x0; using name_t = u8;
    constexpr int short_name = 0x15; using short_name_t = u8;
    constexpr int nickname = 0x20; using nickname_t = u8;
    constexpr int packed_looks = 0x31; using packed_looks_t = u8;
    constexpr int weight = 0x48; using weight_t = u16;
    constexpr int video = 0x4C; using video_t = u8;
} // namespace RosterRecord

// Pooled menu-row scene object: embedded bone plus an in-use flag.
namespace RowObject {
    constexpr int bone_parent = 0x0; using bone_parent_t = s32;
    constexpr int bone_next = 0x8; using bone_next_t = s32;
    constexpr int bone_vertices = 0xC; using bone_vertices_t = s32;
    constexpr int bone_display_list = 0x10; using bone_display_list_t = s32;
    constexpr int bone_draw_object = 0x14; using bone_draw_object_t = P<void>;
    constexpr int bone_hidden = 0x18; using bone_hidden_t = u8;
    constexpr int in_use = 0x120; using in_use_t = s32;
} // namespace RowObject

// Menu row style: point list, point count and layer.
namespace RowStyle {
    constexpr int points = 0x4; using points_t = P<void>;
    constexpr int count = 0x8; using count_t = u16;
    constexpr int layer = 0xA; using layer_t = s16;
} // namespace RowStyle

// One point / rectangle of a menu row style.
namespace RowStylePoint {
    constexpr int x = 0x0; using x_t = s16;
    constexpr int y = 0x2; using y_t = s16;
    constexpr int x2 = 0x4; using x2_t = s16;
    constexpr int y2 = 0x6; using y2_t = s16;
    constexpr int word_10 = 0x10; using word_10_t = s32;
} // namespace RowStylePoint

// Sound sample bank header (flags, instrument count, tables).
namespace SampleBank {
    constexpr int flags = 0x10; using flags_t = s32;
    constexpr int instrument_count = 0x20; using instrument_count_t = s32;
    constexpr int table_24 = 0x24; using table_24_t = s32;
    constexpr int word_28 = 0x28; using word_28_t = s32;
    constexpr int table_2c = 0x2C; using table_2c_t = s32;
} // namespace SampleBank

// Complete save-data image: edited superstars and movesets, options, button layouts, money, story progress and rule presets.
namespace SaveImage {
    constexpr int edit_record = 0x5868; using edit_record_t = u8;
    constexpr int edit_moveset = 0x6A68; using edit_moveset_t = u8;
    constexpr int options_packed_0 = 0x6B58; using options_packed_0_t = u8;
    constexpr int options_packed_1 = 0x6B59; using options_packed_1_t = u8;
    constexpr int options_packed_2 = 0x6B5A; using options_packed_2_t = u8;
    constexpr int button_layouts = 0x6B5B; using button_layouts_t = u8;
    constexpr int settings = 0x6B67; using settings_t = u8;
    constexpr int byte_6b83 = 0x6B83; using byte_6b83_t = u8;
    constexpr int money = 0x6B84; using money_t = s32;
    constexpr int remembered_choices = 0x6BD0; using remembered_choices_t = u8;
    constexpr int story_in_progress = 0x6D5C; using story_in_progress_t = u8;
    constexpr int rules = 0x6E28; using rules_t = s32;
    constexpr int preset_name_1 = 0x6E60; using preset_name_1_t = u8;
    constexpr int preset_name_2 = 0x6E72; using preset_name_2_t = u8;
    constexpr int presets = 0x6E84; using presets_t = u8;
    constexpr int preset_byte_0 = 0x6F56; using preset_byte_0_t = u8;
    constexpr int preset_byte_1 = 0x6F57; using preset_byte_1_t = u8;
    constexpr int preset_byte_2 = 0x6F58; using preset_byte_2_t = u8;
    constexpr int story = 0x6F90; using story_t = u8;
    constexpr int saved_progress_kind = 0x6F91; using saved_progress_kind_t = u8;
    constexpr int progress_byte_2 = 0x6F92; using progress_byte_2_t = u8;
    constexpr int entrant_count_less_1 = 0x6F93; using entrant_count_less_1_t = u8;
    constexpr int titles = 0x7018; using titles_t = u8;
} // namespace SaveImage

// Wrestler actor used in menus and cut-scenes: placement, wanted / loaded superstar, costume, built looks and animation.
namespace SceneActor {
    constexpr int moveset_flags = 0x0; using moveset_flags_t = s32;
    constexpr int move_flags = 0x252; using move_flags_t = u16;
    constexpr int x = 0x254; using x_t = f32;
    constexpr int y = 0x258; using y_t = f32;
    constexpr int z = 0x25C; using z_t = f32;
    constexpr int facing = 0x260; using facing_t = s32;
    constexpr int wanted_superstar = 0x264; using wanted_superstar_t = s16;
    constexpr int loaded_superstar = 0x266; using loaded_superstar_t = s16;
    constexpr int mode_value_268 = 0x268; using mode_value_268_t = s16;
    constexpr int item_flags = 0x26A; using item_flags_t = u16;
    constexpr int costume = 0x26C; using costume_t = s16;
    constexpr int mode_value_26e = 0x26E; using mode_value_26e_t = s16;
    constexpr int built_looks = 0x270; using built_looks_t = u8;
    constexpr int built_weapon = 0x2A9; using built_weapon_t = s8;
    constexpr int built_photo = 0x2AC; using built_photo_t = s8;
    constexpr int wanted_looks = 0x2AF; using wanted_looks_t = u8;
    constexpr int wanted_ring_attire = 0x2B2; using wanted_ring_attire_t = u8;
    constexpr int wanted_ring_attire_colour_1 = 0x2B3; using wanted_ring_attire_colour_1_t = s8;
    constexpr int wanted_ring_attire_colour_2 = 0x2B4; using wanted_ring_attire_colour_2_t = s8;
    constexpr int wanted_upper_body = 0x2B5; using wanted_upper_body_t = s8;
    constexpr int wanted_entrance_attire = 0x2B8; using wanted_entrance_attire_t = s8;
    constexpr int weapon = 0x2E8; using weapon_t = s8;
    constexpr int wanted_looks_3a = 0x2E9; using wanted_looks_3a_t = s8;
    constexpr int wanted_looks_3b = 0x2EA; using wanted_looks_3b_t = s8;
    constexpr int wanted_photo = 0x2EB; using wanted_photo_t = s8;
    constexpr int built_size = 0x2EE; using built_size_t = s16;
    constexpr int wanted_size = 0x2F0; using wanted_size_t = s16;
    constexpr int animation = 0x2F2; using animation_t = s16;
    constexpr int anim_file = 0x2F4; using anim_file_t = s16;
    constexpr int frame = 0x2F6; using frame_t = s16;
    constexpr int start_frame = 0x2F8; using start_frame_t = s16;
    constexpr int length = 0x2FA; using length_t = s16;
    constexpr int load_countdown = 0x2FC; using load_countdown_t = s16;
    constexpr int wanted_animation = 0x2FE; using wanted_animation_t = s16;
    constexpr int anim_change = 0x300; using anim_change_t = s16;
    constexpr int last_file = 0x302; using last_file_t = u16;
    constexpr int show_request = 0x304; using show_request_t = u16;
    constexpr int draw_flags = 0x308; using draw_flags_t = s32;
    constexpr int light_request = 0x30C; using light_request_t = s16;
    constexpr int light_310 = 0x310; using light_310_t = u8;
    constexpr int light_311 = 0x311; using light_311_t = u8;
    constexpr int light_direction = 0x312; using light_direction_t = s8;
    constexpr int move_slot_0 = 0x24C; using move_slot_0_t = u16;
    constexpr int move_slot_1 = 0x24E; using move_slot_1_t = u16;
    constexpr int move_slot_2 = 0x250; using move_slot_2_t = u16;
    constexpr int wanted_left_elbow = 0x2D0; using wanted_left_elbow_t = s8;
    constexpr int wanted_left_elbow_colour = 0x2D1; using wanted_left_elbow_colour_t = s8;
    constexpr int wanted_left_elbow_2 = 0x2D2; using wanted_left_elbow_2_t = s8;
    constexpr int wanted_right_elbow = 0x2D3; using wanted_right_elbow_t = s8;
    constexpr int wanted_right_elbow_colour = 0x2D4; using wanted_right_elbow_colour_t = s8;
    constexpr int wanted_right_elbow_2 = 0x2D5; using wanted_right_elbow_2_t = s8;
    constexpr int wanted_left_knee = 0x2D9; using wanted_left_knee_t = s8;
    constexpr int wanted_left_knee_colour = 0x2DA; using wanted_left_knee_colour_t = s8;
    constexpr int wanted_left_knee_2 = 0x2DB; using wanted_left_knee_2_t = s8;
    constexpr int wanted_right_knee = 0x2DC; using wanted_right_knee_t = s8;
    constexpr int wanted_right_knee_colour = 0x2DD; using wanted_right_knee_colour_t = s8;
    constexpr int wanted_right_knee_2 = 0x2DE; using wanted_right_knee_2_t = s8;
    constexpr int byte_2ac = 0x2AC; using byte_2ac_t = s8;
} // namespace SceneActor

// Scene placement (x, y, z, facing).
namespace ScenePlace {
    constexpr int x = 0x0; using x_t = f32;
    constexpr int y = 0x4; using y_t = f32;
    constexpr int z = 0x8; using z_t = f32;
    constexpr int facing = 0xC; using facing_t = s32;
} // namespace ScenePlace

// Reference-counted shared file entry (next, data, file id, users).
namespace SharedFile {
    constexpr int next = 0x0; using next_t = P<void>;
    constexpr int data = 0x4; using data_t = P<void>;
    constexpr int file = 0x8; using file_t = s16;
    constexpr int users = 0xA; using users_t = s16;
} // namespace SharedFile

// Pair of slot numbers.
namespace SlotPair {
    constexpr int first = 0x0; using first_t = u16;
    constexpr int second = 0x2; using second_t = u16;
} // namespace SlotPair

// Music song header (track count, track tables, master script, relocated flag).
namespace SongData {
    constexpr int track_count = 0x4; using track_count_t = s32;
    constexpr int track_table_c = 0xC; using track_table_c_t = P<void>;
    constexpr int track_table_10 = 0x10; using track_table_10_t = P<void>;
    constexpr int track_table_14 = 0x14; using track_table_14_t = P<void>;
    constexpr int master_script = 0x24; using master_script_t = s32;
    constexpr int relocated = 0x28; using relocated_t = s32;
} // namespace SongData

// Sound driver channel state: script pointer, wave table, clocks, pitch, bend, vibrato and level tracks.
namespace SoundChannel {
    constexpr int flags = 0x0; using flags_t = s32;
    constexpr int script = 0x4; using script_t = s32;
    constexpr int wave_table = 0x8; using wave_table_t = s32;
    constexpr int clock = 0xC; using clock_t = s32;
    constexpr int stop_countdown = 0x10; using stop_countdown_t = s32;
    constexpr int level_track_clock = 0x14; using level_track_clock_t = s32;
    constexpr int bend_track_clock = 0x18; using bend_track_clock_t = s32;
    constexpr int fade_frames = 0x1C; using fade_frames_t = s32;
    constexpr int vibrato_depth = 0x20; using vibrato_depth_t = f32;
    constexpr int bend = 0x24; using bend_t = f32;
    constexpr int last_pitch = 0x28; using last_pitch_t = f32;
    constexpr int note_pitch = 0x2C; using note_pitch_t = f32;
    constexpr int pitch_offset = 0x30; using pitch_offset_t = f32;
    constexpr int bend_track = 0x34; using bend_track_t = s32;
    constexpr int level_track = 0x38; using level_track_t = s32;
    constexpr int note_end = 0x3C; using note_end_t = s32;
    constexpr int note_start = 0x40; using note_start_t = s32;
    constexpr int handle = 0x44; using handle_t = s32;
    constexpr int priority = 0x48; using priority_t = s32;
    constexpr int glide_from = 0x4C; using glide_from_t = f32;
    constexpr int glide_pitch = 0x50; using glide_pitch_t = f32;
    constexpr int release_time = 0x54; using release_time_t = s32;
    constexpr int attack_rate = 0x58; using attack_rate_t = f32;
    constexpr int decay_rate = 0x5C; using decay_rate_t = f32;
    constexpr int release_rate = 0x60; using release_rate_t = f32;
    constexpr int time_scale = 0x64; using time_scale_t = s32;
    constexpr int vibrato_value = 0x68; using vibrato_value_t = f32;
    constexpr int bend_range = 0x6C; using bend_range_t = f32;
    constexpr int bend_value = 0x70; using bend_value_t = f32;
    constexpr int song = 0x74; using song_t = s32;
    constexpr int bank = 0x78; using bank_t = s32;
    constexpr int wave_data = 0x7C; using wave_data_t = s32;
    constexpr int script_start = 0x80; using script_start_t = s32;
    constexpr int drum_map = 0x84; using drum_map_t = s32;
    constexpr int bend_track_base = 0x88; using bend_track_base_t = s32;
    constexpr int level_track_base = 0x8C; using level_track_base_t = s32;
    constexpr int fine_tune = 0x90; using fine_tune_t = f32;
    constexpr int auto_pan_clock = 0x94; using auto_pan_clock_t = s32;
    constexpr int tempo_scale = 0x98; using tempo_scale_t = s16;
    constexpr int note_length = 0x9A; using note_length_t = s16;
    constexpr int clock_step = 0x9C; using clock_step_t = s16;
    constexpr int volume = 0x9E; using volume_t = u16;
    constexpr int last_volume = 0xA0; using last_volume_t = u16;
    constexpr int level_track_counter = 0xA2; using level_track_counter_t = u16;
    constexpr int bend_track_counter = 0xA4; using bend_track_counter_t = u16;
    constexpr int sound = 0xA6; using sound_t = u16;
    constexpr int base_tempo = 0xA8; using base_tempo_t = s16;
    constexpr int frames_played = 0xAA; using frames_played_t = u16;
    constexpr int fixed_note_length = 0xAC; using fixed_note_length_t = s16;
    constexpr int instrument = 0xAE; using instrument_t = u16;
    constexpr int pan_scale = 0xB0; using pan_scale_t = s16;
    constexpr int hold_time = 0xB2; using hold_time_t = s16;
    constexpr int release_gap = 0xB4; using release_gap_t = s16;
    constexpr int vibrato_delay = 0xB6; using vibrato_delay_t = u8;
    constexpr int next_note_has_length = 0xB7; using next_note_has_length_t = u8;
    constexpr int glide_frames = 0xB8; using glide_frames_t = u8;
    constexpr int transpose = 0xB9; using transpose_t = s8;
    constexpr int ignore_transpose = 0xBA; using ignore_transpose_t = u8;
    constexpr int velocity = 0xBB; using velocity_t = u8;
    constexpr int level = 0xBC; using level_t = u8;
    constexpr int pan = 0xBD; using pan_t = s8;
    constexpr int last_pan = 0xBE; using last_pan_t = s8;
    constexpr int envelope_time_scale = 0xBF; using envelope_time_scale_t = u8;
    constexpr int envelope_start = 0xC0; using envelope_start_t = u8;
    constexpr int envelope_peak = 0xC1; using envelope_peak_t = u8;
    constexpr int envelope_sustain = 0xC2; using envelope_sustain_t = u8;
    constexpr int envelope_stage = 0xC3; using envelope_stage_t = u8;
    constexpr int envelope_level = 0xC4; using envelope_level_t = u8;
    constexpr int envelope_counter = 0xC5; using envelope_counter_t = u8;
    constexpr int attack_frames = 0xC6; using attack_frames_t = u8;
    constexpr int decay_frames = 0xC7; using decay_frames_t = u8;
    constexpr int release_frames = 0xC8; using release_frames_t = u8;
    constexpr int voice_playing = 0xC9; using voice_playing_t = u8;
    constexpr int script_reverb = 0xCA; using script_reverb_t = u8;
    constexpr int reverb_send = 0xCB; using reverb_send_t = u8;
    constexpr int last_reverb = 0xCC; using last_reverb_t = u8;
    constexpr int release_level = 0xCD; using release_level_t = u8;
    constexpr int gate_on_frames = 0xCE; using gate_on_frames_t = u8;
    constexpr int gate_off_frames = 0xCF; using gate_off_frames_t = u8;
    constexpr int gate_timer = 0xD0; using gate_timer_t = u8;
    constexpr int gate_state = 0xD1; using gate_state_t = s8;
    constexpr int velocity_per_note = 0xD2; using velocity_per_note_t = s8;
    constexpr int fixed_velocity = 0xD3; using fixed_velocity_t = u8;
    constexpr int auto_pan_speed = 0xD4; using auto_pan_speed_t = u8;
    constexpr int vibrato_period = 0xD5; using vibrato_period_t = u8;
    constexpr int envelope_hold = 0xD6; using envelope_hold_t = u8;
    constexpr int tie = 0xD7; using tie_t = s8;
    constexpr int gate_on_level = 0xD8; using gate_on_level_t = u8;
    constexpr int auto_pan_fraction = 0xD9; using auto_pan_fraction_t = u8;
    constexpr int auto_pan_direction = 0xDA; using auto_pan_direction_t = u8;
    constexpr int loop_depth = 0xDB; using loop_depth_t = u8;
    constexpr int vibrato_rate = 0xDC; using vibrato_rate_t = f32;
    constexpr int loop_return = 0xE0; using loop_return_t = s32;
    constexpr int loop_count = 0x120; using loop_count_t = u8;
    constexpr int loop_track_0 = 0x110; using loop_track_0_t = u16;
    constexpr int loop_track_1 = 0x118; using loop_track_1_t = u16;
    constexpr int loop_count_0 = 0x120; using loop_count_0_t = u8;
    constexpr int loop_count_1 = 0x124; using loop_count_1_t = u8;
    constexpr int level_bc = 0xBC; using level_bc_t = u8;
    constexpr int reverb_amount = 0xCA; using reverb_amount_t = u8;
    constexpr int transpose_s = 0xB9; using transpose_s_t = s8;
    constexpr int level_bc_s = 0xBC; using level_bc_s_t = s8;
    constexpr int pan_bd = 0xBD; using pan_bd_t = s8;
} // namespace SoundChannel

// Sound-effect bank header (entry count, flags, wave data, entries).
namespace SoundEffectBank {
    constexpr int entry_count = 0x0; using entry_count_t = s32;
    constexpr int flags = 0xC; using flags_t = s32;
    constexpr int wave_data = 0x10; using wave_data_t = s32;
    constexpr int entries = 0x14; using entries_t = P<void>;
} // namespace SoundEffectBank

// Cached sprite picture (file, picture, keep flag, flags).
namespace SpriteCacheEntry {
    constexpr int file = 0x0; using file_t = s32;
    constexpr int picture = 0x4; using picture_t = P<void>;
    constexpr int keep = 0x8; using keep_t = s32;
    constexpr int flags = 0xC; using flags_t = s32;
} // namespace SpriteCacheEntry

// Per-frame wrestler step context: acting slot, target slot, sampled controls, and pointers to his, the target's and the other wrestlers' records.
namespace StepContext {
    constexpr int slot = 0x0; using slot_t = s32;
    constexpr int target_slot = 0x4; using target_slot_t = s32;
    constexpr int taunt_input = 0x14; using taunt_input_t = s32;
    constexpr int controls_held = 0x20; using controls_held_t = u16;
    constexpr int controls_pressed = 0x22; using controls_pressed_t = u16;
    constexpr int stick_heading = 0x24; using stick_heading_t = s32;
    constexpr int buttons = 0x26; using buttons_t = u16;
    constexpr int his_record = 0x2C; using his_record_t = P<void>;
    constexpr int target_record = 0x30; using target_record_t = P<void>;
    constexpr int other_record_1 = 0x34; using other_record_1_t = P<void>;
    constexpr int other_record_2 = 0x38; using other_record_2_t = P<void>;
    constexpr int other_record_3 = 0x3C; using other_record_3_t = P<void>;
    constexpr int slot_hi = 0x2; using slot_hi_t = s16;
    constexpr int word_28 = 0x28; using word_28_t = u16;
} // namespace StepContext

// Sliding story panel (position, targets, counter).
namespace StoryPanel {
    constexpr int x = 0x0; using x_t = u16;
    constexpr int target = 0x2; using target_t = u16;
    constexpr int y = 0x4; using y_t = u8;
    constexpr int target_y = 0x5; using target_y_t = u8;
    constexpr int counter = 0x6; using counter_t = u16;
} // namespace StoryPanel

// Text record: string plus key text and key style.
namespace TextRecord {
    constexpr int string = 0x0; using string_t = u8;
    constexpr int key_text = 0x50; using key_text_t = s32;
    constexpr int key_style = 0x54; using key_style_t = s32;
} // namespace TextRecord

// Rendered text texture cache entry (string, picture, size, style, length, hash).
namespace TextTexture {
    constexpr int string = 0x0; using string_t = s32;
    constexpr int picture = 0x4; using picture_t = P<void>;
    constexpr int byte_size = 0x8; using byte_size_t = s32;
    constexpr int pitch = 0xC; using pitch_t = s16;
    constexpr int height = 0xE; using height_t = s16;
    constexpr int width = 0x10; using width_t = s16;
    constexpr int style = 0x12; using style_t = u16;
    constexpr int length = 0x14; using length_t = s32;
    constexpr int hash = 0x18; using hash_t = s32;
    constexpr int picture_i = 0x4; using picture_i_t = s32;
    constexpr int picture_u = 0x4; using picture_u_t = u32;
    constexpr int pitch_u = 0xC; using pitch_u_t = u16;
    constexpr int height_u = 0xE; using height_u_t = u16;
} // namespace TextTexture

// Championship title record: holder, partner, their costumes and title state.
namespace TitleRecord {
    constexpr int holder = 0x2; using holder_t = u8;
    constexpr int partner = 0x3; using partner_t = u8;
    constexpr int holder_costume = 0x4; using holder_costume_t = u8;
    constexpr int partner_costume = 0x5; using partner_costume_t = u8;
    constexpr int state = 0x32; using state_t = u16;
    constexpr int state_s = 0x32; using state_s_t = s16;
    constexpr int flag_31 = 0x31; using flag_31_t = u8;
    constexpr int holder_u = 0x30; using holder_u_t = u16;
    constexpr int save_byte_24 = 0x24; using save_byte_24_t = u8;
    constexpr int save_byte_24_s = 0x24; using save_byte_24_s_t = s8;
} // namespace TitleRecord

// Three-float vector (x, y, z) with alternate typed overlays of the same words.
namespace Vec3f {
    constexpr int x = 0x0; using x_t = f32;
    constexpr int y = 0x4; using y_t = f32;
    constexpr int z = 0x8; using z_t = f32;
    constexpr int s1 = 0x2; using s1_t = s16;
    constexpr int s2 = 0x4; using s2_t = s16;
    constexpr int y_i = 0x4; using y_i_t = s32;
    constexpr int z_i = 0x8; using z_i_t = s32;
} // namespace Vec3f

// Model vertex: position, flag, texture coordinates and RGBA.
namespace Vertex {
    constexpr int x = 0x0; using x_t = s16;
    constexpr int y = 0x2; using y_t = s16;
    constexpr int z = 0x4; using z_t = s16;
    constexpr int flag = 0x6; using flag_t = u16;
    constexpr int s = 0x8; using s_t = s16;
    constexpr int t = 0xA; using t_t = s16;
    constexpr int r = 0xC; using r_t = u8;
    constexpr int g = 0xD; using g_t = u8;
    constexpr int b = 0xE; using b_t = u8;
    constexpr int a = 0xF; using a_t = u8;
} // namespace Vertex

// Collision wall segment: corner points, normal, wall number, kind, flags and next link.
namespace WallRecord {
    constexpr int corner_x = 0x0; using corner_x_t = s16;
    constexpr int corner0_y = 0x2; using corner0_y_t = u16;
    constexpr int corner1_y = 0x8; using corner1_y_t = u16;
    constexpr int corner2_y = 0xE; using corner2_y_t = u16;
    constexpr int corner3_y = 0x14; using corner3_y_t = u16;
    constexpr int normal_x = 0x18; using normal_x_t = f32;
    constexpr int normal_y = 0x1C; using normal_y_t = f32;
    constexpr int normal_z = 0x20; using normal_z_t = f32;
    constexpr int wall_number = 0x24; using wall_number_t = u16;
    constexpr int kind = 0x26; using kind_t = u16;
    constexpr int flags = 0x28; using flags_t = u16;
    constexpr int next = 0x2C; using next_t = s32;
} // namespace WallRecord

// Front-end widget node: child / sibling links, geometry, picture and palette, position, angle and animation.
namespace Widget {
    constexpr int first_child = 0x0; using first_child_t = P<void>;
    constexpr int next = 0x4; using next_t = P<void>;
    constexpr int vertices = 0x14; using vertices_t = s32;
    constexpr int display_list = 0x18; using display_list_t = P<void>;
    constexpr int draw_object = 0x1C; using draw_object_t = P<void>;
    constexpr int mode = 0x20; using mode_t = s8;
    constexpr int unknown_21 = 0x21; using unknown_21_t = s8;
    constexpr int vertex_count = 0x23; using vertex_count_t = s8;
    constexpr int matrix = 0xA4; using matrix_t = f32;
    constexpr int picture = 0xE4; using picture_t = P<void>;
    constexpr int palette = 0xE8; using palette_t = s32;
    constexpr int x = 0xEC; using x_t = f32;
    constexpr int y = 0xF0; using y_t = f32;
    constexpr int angle = 0xF4; using angle_t = f32;
    constexpr int scale_x = 0xF8; using scale_x_t = f32;
    constexpr int scale_y = 0xFC; using scale_y_t = f32;
    constexpr int alpha = 0x100; using alpha_t = f32;
    constexpr int effects = 0x104; using effects_t = s32;
    constexpr int step_x = 0x108; using step_x_t = f32;
    constexpr int step_y = 0x10C; using step_y_t = f32;
    constexpr int spin_step = 0x110; using spin_step_t = f32;
    constexpr int scale_step_x = 0x114; using scale_step_x_t = f32;
    constexpr int scale_step_y = 0x118; using scale_step_y_t = f32;
    constexpr int fade_step = 0x11C; using fade_step_t = f32;
    constexpr int target_x = 0x120; using target_x_t = f32;
    constexpr int target_y = 0x124; using target_y_t = f32;
    constexpr int target_scale_x = 0x128; using target_scale_x_t = f32;
    constexpr int target_scale_y = 0x12C; using target_scale_y_t = f32;
    constexpr int shattering = 0x130; using shattering_t = s32;
    constexpr int picture_file = 0x134; using picture_file_t = u16;
    constexpr int palette_file = 0x136; using palette_file_t = u16;
    constexpr int delay = 0x138; using delay_t = u8;
} // namespace Widget

// Main per-slot wrestler record: state machine, partner / target slots, flag words, stamina and spirit, position, animation, current and taken move, body-part health.
namespace Wrestler {
    constexpr int link_slot = 0x0; using link_slot_t = s32;
    constexpr int partner_slot = 0x4; using partner_slot_t = s32;
    constexpr int target_slot = 0x8; using target_slot_t = s32;
    constexpr int partner_slot_c = 0xC; using partner_slot_c_t = s32;
    constexpr int last_hopped = 0x10; using last_hopped_t = s32;
    constexpr int state = 0x14; using state_t = s32;
    constexpr int phase = 0x18; using phase_t = s32;
    constexpr int prev_state = 0x1C; using prev_state_t = s32;
    constexpr int prev_phase = 0x20; using prev_phase_t = s32;
    constexpr int travel_angle = 0x24; using travel_angle_t = s32;
    constexpr int run_heading = 0x28; using run_heading_t = s32;
    constexpr int wanted_facing = 0x2C; using wanted_facing_t = s32;
    constexpr int team_partner_slot = 0x30; using team_partner_slot_t = s32;
    constexpr int team_man_slot = 0x34; using team_man_slot_t = s32;
    constexpr int move_tally_index = 0x38; using move_tally_index_t = s32;
    constexpr int ladder = 0x3C; using ladder_t = s32;
    constexpr int side = 0x40; using side_t = s32;
    constexpr int contact_44 = 0x44; using contact_44_t = s32;
    constexpr int rung = 0x48; using rung_t = s32;
    constexpr int apron_turn_steps = 0x4C; using apron_turn_steps_t = s32;
    constexpr int dive_target = 0x50; using dive_target_t = s32;
    constexpr int out_of_place_count = 0x54; using out_of_place_count_t = s32;
    constexpr int unknown_58 = 0x58; using unknown_58_t = s32;
    constexpr int state_file = 0x5C; using state_file_t = s32;
    constexpr int zone_index = 0x60; using zone_index_t = s32;
    constexpr int body_quadrant = 0x64; using body_quadrant_t = s32;
    constexpr int touching = 0x68; using touching_t = u32;
    constexpr int fouled_slot = 0x6C; using fouled_slot_t = s32;
    constexpr int reversal_flags = 0x70; using reversal_flags_t = s32;
    constexpr int hit_flags = 0x74; using hit_flags_t = s32;
    constexpr int grab_flags = 0x78; using grab_flags_t = s32;
    constexpr int reversed_move_bits = 0x7C; using reversed_move_bits_t = s32;
    constexpr int flags_80 = 0x80; using flags_80_t = u16;
    constexpr int area_bits = 0x82; using area_bits_t = u16;
    constexpr int state_counter = 0x84; using state_counter_t = u16;
    constexpr int run_flags = 0x86; using run_flags_t = u16;
    constexpr int flags_88 = 0x88; using flags_88_t = u16;
    constexpr int flags_8a = 0x8A; using flags_8a_t = u16;
    constexpr int flags_8c = 0x8C; using flags_8c_t = u16;
    constexpr int flags_8e = 0x8E; using flags_8e_t = u16;
    constexpr int flags_90 = 0x90; using flags_90_t = u16;
    constexpr int aftermath_bits = 0x92; using aftermath_bits_t = u16;
    constexpr int match_flags = 0x94; using match_flags_t = u16;
    constexpr int tag_bits = 0x96; using tag_bits_t = u16;
    constexpr int apron_stick_bits = 0x98; using apron_stick_bits_t = u16;
    constexpr int dive_side_mask = 0x9A; using dive_side_mask_t = u16;
    constexpr int break_flags = 0x9C; using break_flags_t = u16;
    constexpr int slot = 0x9E; using slot_t = s16;
    constexpr int superstar = 0xA0; using superstar_t = u16;
    constexpr int anim_frames_left = 0xA2; using anim_frames_left_t = s16;
    constexpr int anim_frame = 0xA4; using anim_frame_t = s16;
    constexpr int anim_file = 0xA6; using anim_file_t = s16;
    constexpr int state_steps = 0xA8; using state_steps_t = u16;
    constexpr int stamina = 0xAA; using stamina_t = s16;
    constexpr int stamina_max = 0xAC; using stamina_max_t = s16;
    constexpr int spirit = 0xAE; using spirit_t = s16;
    constexpr int special_timer = 0xB0; using special_timer_t = s16;
    constexpr int slide_steps = 0xB2; using slide_steps_t = s16;
    constexpr int down_timer = 0xB4; using down_timer_t = s16;
    constexpr int spirit_floor = 0xB6; using spirit_floor_t = s16;
    constexpr int unknown_b8 = 0xB8; using unknown_b8_t = s16;
    constexpr int times_pinned = 0xBA; using times_pinned_t = s16;
    constexpr int unknown_bc = 0xBC; using unknown_bc_t = s16;
    constexpr int punishment_count = 0xBE; using punishment_count_t = s16;
    constexpr int meter_bit5_timer = 0xC0; using meter_bit5_timer_t = s16;
    constexpr int unknown_c4 = 0xC4; using unknown_c4_t = s32;
    constexpr int rest_counter = 0xC8; using rest_counter_t = u16;
    constexpr int lying_hit_total = 0xCA; using lying_hit_total_t = s16;
    constexpr int corner = 0xCC; using corner_t = s16;
    constexpr int recovery_level = 0xCE; using recovery_level_t = s16;
    constexpr int flight_frames = 0xD0; using flight_frames_t = s16;
    constexpr int turn_steps = 0xD2; using turn_steps_t = s16;
    constexpr int move_value = 0xD6; using move_value_t = s16;
    constexpr int rumble_entrant = 0xD8; using rumble_entrant_t = u16;
    constexpr int unknown_da = 0xDA; using unknown_da_t = u16;
    constexpr int legal_time = 0xDC; using legal_time_t = s16;
    constexpr int tag_stamina = 0xDE; using tag_stamina_t = s16;
    constexpr int climb_hold_steps = 0xE0; using climb_hold_steps_t = u16;
    constexpr int ended_pose = 0xE2; using ended_pose_t = s8;
    constexpr int timed_flag = 0xE3; using timed_flag_t = s8;
    constexpr int roll_factor = 0xE4; using roll_factor_t = s8;
    constexpr int lying_hit_count = 0xE5; using lying_hit_count_t = u8;
    constexpr int hurt_part = 0xE7; using hurt_part_t = s8;
    constexpr int unknown_e8 = 0xE8; using unknown_e8_t = s8;
    constexpr int control_flags = 0xE9; using control_flags_t = u8;
    constexpr int dive_flags = 0xEA; using dive_flags_t = u8;
    constexpr int grapple_flags = 0xEB; using grapple_flags_t = u8;
    constexpr int posture = 0xEC; using posture_t = u8;
    constexpr int attack_input = 0xED; using attack_input_t = u8;
    constexpr int meter_flags = 0xEE; using meter_flags_t = u8;
    constexpr int held_flags = 0xEF; using held_flags_t = u8;
    constexpr int tie_up_bits = 0xF0; using tie_up_bits_t = u8;
    constexpr int run_in_bits = 0xF1; using run_in_bits_t = u8;
    constexpr int tag_flags = 0xF2; using tag_flags_t = u8;
    constexpr int look_bits = 0xF3; using look_bits_t = u8;
    constexpr int turnbuckle_bits = 0xF4; using turnbuckle_bits_t = u8;
    constexpr int state_byte_f5 = 0xF5; using state_byte_f5_t = u8;
    constexpr int state_bits_f6 = 0xF6; using state_bits_f6_t = u8;
    constexpr int cage_bits = 0xF7; using cage_bits_t = u8;
    constexpr int rumble_index = 0xF8; using rumble_index_t = u8;
    constexpr int x = 0xFC; using x_t = f32;
    constexpr int y = 0x100; using y_t = f32;
    constexpr int z = 0x104; using z_t = f32;
    constexpr int angle_108 = 0x108; using angle_108_t = s32;
    constexpr int facing = 0x10C; using facing_t = s32;
    constexpr int angle_110 = 0x110; using angle_110_t = s32;
    constexpr int body_x = 0x120; using body_x_t = f32;
    constexpr int body_y = 0x124; using body_y_t = f32;
    constexpr int body_z = 0x128; using body_z_t = f32;
    constexpr int walk_target_x = 0x264; using walk_target_x_t = f32;
    constexpr int walk_target_y = 0x268; using walk_target_y_t = f32;
    constexpr int walk_target_z = 0x26C; using walk_target_z_t = f32;
    constexpr int walk_mid_x = 0x270; using walk_mid_x_t = f32;
    constexpr int walk_mid_y = 0x274; using walk_mid_y_t = f32;
    constexpr int walk_mid_z = 0x278; using walk_mid_z_t = f32;
    constexpr int walk_end_x = 0x27C; using walk_end_x_t = f32;
    constexpr int walk_end_y = 0x280; using walk_end_y_t = f32;
    constexpr int walk_end_z = 0x284; using walk_end_z_t = f32;
    constexpr int slide_x = 0x288; using slide_x_t = f32;
    constexpr int dive_height_step = 0x28C; using dive_height_step_t = f32;
    constexpr int slide_z = 0x290; using slide_z_t = f32;
    constexpr int slide_turn = 0x298; using slide_turn_t = s32;
    constexpr int landing_x = 0x2A0; using landing_x_t = f32;
    constexpr int landing_y = 0x2A4; using landing_y_t = f32;
    constexpr int landing_z = 0x2A8; using landing_z_t = f32;
    constexpr int join_heading = 0x2B0; using join_heading_t = s32;
    constexpr int target_distance = 0x2B8; using target_distance_t = f32;
    constexpr int walk_progress = 0x2BC; using walk_progress_t = f32;
    constexpr int walk_progress_step = 0x2C0; using walk_progress_step_t = f32;
    constexpr int body_part_health = 0x2C4; using body_part_health_t = f32;
    constexpr int body_part_health_1 = 0x2C8; using body_part_health_1_t = f32;
    constexpr int body_part_health_2 = 0x2CC; using body_part_health_2_t = f32;
    constexpr int body_part_health_3 = 0x2D0; using body_part_health_3_t = f32;
    constexpr int body_part_health_4 = 0x2D4; using body_part_health_4_t = f32;
    constexpr int body_part_health_5 = 0x2D8; using body_part_health_5_t = f32;
    constexpr int vertical_speed = 0x2DC; using vertical_speed_t = f32;
    constexpr int gravity = 0x2E0; using gravity_t = f32;
    constexpr int match_info = 0x2E4; using match_info_t = P<void>;
    constexpr int anim_record = 0x2E8; using anim_record_t = u8;
    constexpr int anim_param = 0x2EC; using anim_param_t = u8;
    constexpr int end_level = 0x2EE; using end_level_t = u8;
    constexpr int end_pose = 0x2EF; using end_pose_t = u8;
    constexpr int window_start_frame = 0x2F0; using window_start_frame_t = u8;
    constexpr int window_end_frame = 0x2F1; using window_end_frame_t = u8;
    constexpr int effect_kind = 0x2F4; using effect_kind_t = u8;
    constexpr int effect_frame = 0x2F5; using effect_frame_t = u8;
    constexpr int anim_byte_2f6 = 0x2F6; using anim_byte_2f6_t = u8;
    constexpr int join_frame = 0x2F8; using join_frame_t = u8;
    constexpr int anim_byte_2f9 = 0x2F9; using anim_byte_2f9_t = u8;
    constexpr int takeoff_frames = 0x2FA; using takeoff_frames_t = u8;
    constexpr int landing_frames = 0x2FB; using landing_frames_t = u8;
    constexpr int impact_frame = 0x2FD; using impact_frame_t = u8;
    constexpr int file_frames = 0x302; using file_frames_t = s16;
    constexpr int move_owner = 0x304; using move_owner_t = s8;
    constexpr int move_306 = 0x306; using move_306_t = u16;
    constexpr int move_index = 0x308; using move_index_t = s16;
    constexpr int move = 0x30A; using move_t = s16;
    constexpr int move_variant = 0x30C; using move_variant_t = u16;
    constexpr int move_30e = 0x30E; using move_30e_t = u16;
    constexpr int move_record = 0x310; using move_record_t = P<void>;
    constexpr int taken_move_owner = 0x314; using taken_move_owner_t = u8;
    constexpr int taken_move_306 = 0x316; using taken_move_306_t = u16;
    constexpr int taken_move_index = 0x318; using taken_move_index_t = u16;
    constexpr int taken_move = 0x31A; using taken_move_t = u16;
    constexpr int taken_move_variant = 0x31C; using taken_move_variant_t = u16;
    constexpr int taken_move_30e = 0x31E; using taken_move_30e_t = u16;
    constexpr int move_damage_scale = 0x326; using move_damage_scale_t = s8;
    constexpr int thrown_hit_height = 0x331; using thrown_hit_height_t = s8;
    constexpr int unknown_337 = 0x337; using unknown_337_t = s8;
    constexpr int taken_record_flags = 0x340; using taken_record_flags_t = s32;
    constexpr int move_tally = 0x344; using move_tally_t = s32;
    constexpr int nearest_wall = 0x348; using nearest_wall_t = P<void>;
    constexpr int second_wall = 0x34C; using second_wall_t = P<void>;
    constexpr int zone_override = 0x350; using zone_override_t = s32;
    constexpr int pull_wall = 0x354; using pull_wall_t = P<void>;
    constexpr int grab_point_x = 0x1E0; using grab_point_x_t = s32;
    constexpr int grab_point_y = 0x1E4; using grab_point_y_t = s32;
    constexpr int grab_point_z = 0x1E8; using grab_point_z_t = s32;
    constexpr int last_hit_move_id = 0x31E; using last_hit_move_id_t = s16;
    constexpr int alt_damage_scale = 0x33B; using alt_damage_scale_t = s8;
    constexpr int alt_damage_move_id = 0x33C; using alt_damage_move_id_t = s16;
    constexpr int speed_154 = 0x154; using speed_154_t = f32;
    constexpr int grab_x_180 = 0x180; using grab_x_180_t = s32;
    constexpr int grab_y_184 = 0x184; using grab_y_184_t = s32;
    constexpr int grab_z_188 = 0x188; using grab_z_188_t = s32;
    constexpr int target_x_1ec = 0x1EC; using target_x_1ec_t = s32;
    constexpr int target_y_1f0 = 0x1F0; using target_y_1f0_t = s32;
    constexpr int target_z_1f4 = 0x1F4; using target_z_1f4_t = s32;
    constexpr int word_2ac = 0x2AC; using word_2ac_t = s32;
    constexpr int word_2b4 = 0x2B4; using word_2b4_t = s32;
    constexpr int flag_2fc = 0x2FC; using flag_2fc_t = u8;
    constexpr int flags_80_word = 0x80; using flags_80_word_t = s32;
    constexpr int x_bits = 0xFC; using x_bits_t = s32;
    constexpr int y_bits = 0x100; using y_bits_t = s32;
    constexpr int body_quad_x = 0x114; using body_quad_x_t = f32;
    constexpr int body_quad_z = 0x11C; using body_quad_z_t = f32;
    constexpr int body_x_bits = 0x120; using body_x_bits_t = s32;
    constexpr int body_y_bits = 0x124; using body_y_bits_t = s32;
    constexpr int damage_flag_32b = 0x32B; using damage_flag_32b_t = s8;
    constexpr int damage_flag_32c = 0x32C; using damage_flag_32c_t = s8;
    constexpr int height_1cc = 0x1CC; using height_1cc_t = f32;
    constexpr int grab_1f8 = 0x1F8; using grab_1f8_t = s32;
    constexpr int grab_1fc = 0x1FC; using grab_1fc_t = s32;
    constexpr int grab_200 = 0x200; using grab_200_t = s32;
    constexpr int body_part_flag = 0x2C1; using body_part_flag_t = s8;
    constexpr int anim_record_w = 0x2E8; using anim_record_w_t = s32;
    constexpr int part_state_332 = 0x332; using part_state_332_t = s8;
    constexpr int byte_67 = 0x67; using byte_67_t = u8;
    constexpr int byte_94_s = 0x94; using byte_94_s_t = s8;
    constexpr int word_9e = 0x9E; using word_9e_t = s16;
    constexpr int superstar_s = 0xA0; using superstar_s_t = s16;
    constexpr int body_part_flag_c4 = 0x2C4; using body_part_flag_c4_t = s8;
    constexpr int down_time_2ec = 0x2EC; using down_time_2ec_t = u8;
    constexpr int word_348 = 0x348; using word_348_t = s32;
    constexpr int slot_flag_8 = 0x8; using slot_flag_8_t = s16;
    constexpr int pos_y_118 = 0x118; using pos_y_118_t = f32;
    constexpr int anim_file_1c8 = 0x1C8; using anim_file_1c8_t = u16;
} // namespace Wrestler

// === Supplementary records and partial views ===

// Start / end span pair.
namespace QuadSpan {
    constexpr int start = 0x0; using start_t = s32;
    constexpr int end = 0x4; using end_t = s32;
} // namespace QuadSpan

// Unpacked ability profile: fighting-style and stat values.
namespace AbilityProfile {
    constexpr int style_0 = 0x0; using style_0_t = u8;
    constexpr int style_1 = 0x1; using style_1_t = u8;
    constexpr int style_2 = 0x2; using style_2_t = u8;
    constexpr int style_3 = 0x3; using style_3_t = u8;
    constexpr int style_4 = 0x4; using style_4_t = u8;
    constexpr int style_5 = 0x5; using style_5_t = u8;
    constexpr int style_6 = 0x6; using style_6_t = u8;
    constexpr int style_7 = 0x7; using style_7_t = u8;
    constexpr int stat_0 = 0x8; using stat_0_t = u8;
    constexpr int stat_1 = 0x9; using stat_1_t = u8;
    constexpr int stat_2 = 0xA; using stat_2_t = u8;
    constexpr int stat_3 = 0xB; using stat_3_t = u8;
    constexpr int stat_4 = 0xC; using stat_4_t = u8;
    constexpr int stat_5 = 0xD; using stat_5_t = u8;
    constexpr int stat_6 = 0xE; using stat_6_t = u8;
    constexpr int stat_7 = 0xF; using stat_7_t = u8;
    constexpr int stat_8 = 0x10; using stat_8_t = u8;
    constexpr int stat_9 = 0x11; using stat_9_t = u8;
    constexpr int stat_10 = 0x12; using stat_10_t = u8;
    constexpr int stat_11 = 0x13; using stat_11_t = u8;
    constexpr int stat_12 = 0x14; using stat_12_t = u8;
    constexpr int stat_13 = 0x15; using stat_13_t = u8;
    constexpr int trait_0 = 0x16; using trait_0_t = u8;
    constexpr int trait_1 = 0x17; using trait_1_t = u8;
    constexpr int trait_2 = 0x18; using trait_2_t = u8;
    constexpr int trait_3 = 0x19; using trait_3_t = u8;
    constexpr int trait_4 = 0x1A; using trait_4_t = u8;
    constexpr int move_word_0 = 0x1C; using move_word_0_t = u16;
    constexpr int param_1e = 0x1E; using param_1e_t = u8;
    constexpr int param_1f = 0x1F; using param_1f_t = u8;
    constexpr int move_word_1 = 0x20; using move_word_1_t = u16;
    constexpr int param_22 = 0x22; using param_22_t = u8;
    constexpr int param_23 = 0x23; using param_23_t = u8;
    constexpr int param_24 = 0x24; using param_24_t = u8;
    constexpr int param_25 = 0x25; using param_25_t = u8;
    constexpr int param_26 = 0x26; using param_26_t = u8;
    constexpr int param_27 = 0x27; using param_27_t = u8;
    constexpr int ai_word_0 = 0x28; using ai_word_0_t = u16;
    constexpr int ai_word_1 = 0x2A; using ai_word_1_t = u16;
    constexpr int ai_word_2 = 0x2C; using ai_word_2_t = u16;
    constexpr int ai_word_3 = 0x2E; using ai_word_3_t = u16;
    constexpr int ai_byte_0 = 0x30; using ai_byte_0_t = u8;
    constexpr int ai_byte_1 = 0x31; using ai_byte_1_t = u8;
    constexpr int ai_byte_2 = 0x32; using ai_byte_2_t = u8;
    constexpr int ai_byte_3 = 0x33; using ai_byte_3_t = u8;
    constexpr int flags = 0x34; using flags_t = s32;
    constexpr int extra_flags = 0x38; using extra_flags_t = s32;
    constexpr int weapon_word = 0x3C; using weapon_word_t = u16;
    constexpr int extra_byte = 0x3E; using extra_byte_t = u8;
} // namespace AbilityProfile

// Scratch buffer of ability slots used while packing and unpacking abilities.
namespace AbilitySlotBuf {
    constexpr int slot_01 = 0x2; using slot_01_t = u16;
    constexpr int slot_02 = 0x4; using slot_02_t = u16;
    constexpr int slot_03 = 0x6; using slot_03_t = u16;
    constexpr int slot_04 = 0x8; using slot_04_t = u16;
    constexpr int slot_07 = 0xE; using slot_07_t = u16;
    constexpr int slot_08 = 0x10; using slot_08_t = u16;
    constexpr int slot_09 = 0x12; using slot_09_t = u16;
    constexpr int slot_11 = 0x16; using slot_11_t = u16;
    constexpr int slot_12 = 0x18; using slot_12_t = u16;
    constexpr int slot_13 = 0x1A; using slot_13_t = u16;
    constexpr int slot_14 = 0x1C; using slot_14_t = u16;
    constexpr int slot_15 = 0x1E; using slot_15_t = u16;
    constexpr int slot_16 = 0x20; using slot_16_t = u16;
    constexpr int slot_17 = 0x22; using slot_17_t = u16;
    constexpr int slot_19 = 0x26; using slot_19_t = u16;
    constexpr int slot_21 = 0x2A; using slot_21_t = u16;
    constexpr int slot_22 = 0x2C; using slot_22_t = u16;
    constexpr int slot_23 = 0x2E; using slot_23_t = u16;
    constexpr int slot_24 = 0x30; using slot_24_t = u16;
    constexpr int slot_25 = 0x32; using slot_25_t = u16;
    constexpr int slot_26 = 0x34; using slot_26_t = u16;
    constexpr int slot_27 = 0x36; using slot_27_t = u16;
    constexpr int slot_28 = 0x38; using slot_28_t = u16;
    constexpr int slot_29 = 0x3A; using slot_29_t = u16;
    constexpr int slot_30 = 0x3C; using slot_30_t = u16;
    constexpr int slot_40 = 0x50; using slot_40_t = u16;
    constexpr int slot_41 = 0x52; using slot_41_t = s16;
} // namespace AbilitySlotBuf

// One widget animation command (kind, parameter, value).
namespace WidgetAnimCmd {
    constexpr int kind = 0x0; using kind_t = s32;
    constexpr int param = 0x4; using param_t = s32;
    constexpr int value = 0x8; using value_t = f32;
    constexpr int word_10 = 0x10; using word_10_t = s32;
    constexpr int word_14 = 0x14; using word_14_t = s32;
    constexpr int value_i = 0x8; using value_i_t = s32;
    constexpr int word_c = 0xC; using word_c_t = s32;
} // namespace WidgetAnimCmd

// Scroll-list setup: item and row counts, placement, scrollbar geometry and row-builder callback.
namespace ScrollListConfig {
    constexpr int items = 0x0; using items_t = s32;
    constexpr int rows = 0x4; using rows_t = s32;
    constexpr int x = 0x8; using x_t = s32;
    constexpr int y = 0xC; using y_t = s32;
    constexpr int width = 0x10; using width_t = s32;
    constexpr int row_step = 0x14; using row_step_t = s32;
    constexpr int start_cursor = 0x18; using start_cursor_t = s32;
    constexpr int bar_x = 0x1C; using bar_x_t = s32;
    constexpr int bar_y = 0x20; using bar_y_t = s32;
    constexpr int bar_width = 0x24; using bar_width_t = s32;
    constexpr int bar_track_length = 0x28; using bar_track_length_t = s32;
    constexpr int row_builder_arg = 0x2C; using row_builder_arg_t = s32;
    constexpr int row_builder = 0x30; using row_builder_t = s32;
} // namespace ScrollListConfig

// Menu frame rectangle (top, bottom, left, right).
namespace MenuFrameRect {
    constexpr int top = 0x0; using top_t = s32;
    constexpr int bottom = 0x4; using bottom_t = s32;
    constexpr int left = 0x8; using left_t = s32;
    constexpr int right = 0xC; using right_t = s32;
} // namespace MenuFrameRect

// Keyframe of a picture animation script (value, parameters, duration, next values).
namespace PictureScriptKey {
    constexpr int value = 0x0; using value_t = s16;
    constexpr int param_2 = 0x2; using param_2_t = u8;
    constexpr int param_3 = 0x3; using param_3_t = s8;
    constexpr int param_4 = 0x4; using param_4_t = u8;
    constexpr int duration = 0x5; using duration_t = u8;
    constexpr int next_value = 0x6; using next_value_t = s16;
    constexpr int next_param_2 = 0x8; using next_param_2_t = u8;
    constexpr int next_param_3 = 0x9; using next_param_3_t = s8;
    constexpr int next_param_4 = 0xA; using next_param_4_t = u8;
    constexpr int param_23 = 0x2; using param_23_t = s16;
    constexpr int param_23_u = 0x2; using param_23_u_t = u16;
} // namespace PictureScriptKey

// One cut-scene script command (opcode, wait frames, arguments).
namespace SceneCommand {
    constexpr int opcode = 0x0; using opcode_t = u8;
    constexpr int wait_frames = 0x1; using wait_frames_t = u8;
    constexpr int word_2 = 0x2; using word_2_t = u16;
    constexpr int byte_3 = 0x3; using byte_3_t = u8;
    constexpr int byte_4 = 0x4; using byte_4_t = u8;
    constexpr int word_6 = 0x6; using word_6_t = u16;
} // namespace SceneCommand

// One row of the results / statistics table (column cells).
namespace ResultsRow {
    constexpr int col_0 = 0x0; using col_0_t = s16;
    constexpr int col_1 = 0x2; using col_1_t = s16;
    constexpr int col_2 = 0x4; using col_2_t = s16;
    constexpr int col_3 = 0x6; using col_3_t = s16;
    constexpr int col_4 = 0x8; using col_4_t = s16;
    constexpr int col_5 = 0xA; using col_5_t = s16;
    constexpr int col_6 = 0xC; using col_6_t = s16;
    constexpr int col_7 = 0xE; using col_7_t = s16;
    constexpr int col_8 = 0x10; using col_8_t = s16;
    constexpr int col_9 = 0x12; using col_9_t = s16;
    constexpr int col_10 = 0x14; using col_10_t = s16;
    constexpr int col_11 = 0x16; using col_11_t = s16;
    constexpr int col_12 = 0x18; using col_12_t = s16;
    constexpr int col_13 = 0x1A; using col_13_t = s16;
    constexpr int col_14 = 0x1C; using col_14_t = s16;
    constexpr int col_15 = 0x1E; using col_15_t = s16;
    constexpr int col_16 = 0x20; using col_16_t = s16;
    constexpr int col_17 = 0x22; using col_17_t = s16;
    constexpr int col_18 = 0x24; using col_18_t = s16;
    constexpr int col_19 = 0x26; using col_19_t = s16;
    constexpr int col_20 = 0x28; using col_20_t = s16;
    constexpr int col_21 = 0x2A; using col_21_t = s16;
    constexpr int col_22 = 0x2C; using col_22_t = s16;
    constexpr int col_23 = 0x2E; using col_23_t = s16;
    constexpr int col_24 = 0x30; using col_24_t = s16;
} // namespace ResultsRow

// Costume model descriptor: mesh slots, part slots and head texture / palette.
namespace CostumeDescriptor {
    constexpr int mesh_slot_22 = 0x22; using mesh_slot_22_t = s16;
    constexpr int mesh_slot_24 = 0x24; using mesh_slot_24_t = s16;
    constexpr int mesh_slot_28 = 0x28; using mesh_slot_28_t = u16;
    constexpr int mesh_slot_2a = 0x2A; using mesh_slot_2a_t = s16;
    constexpr int mesh_slot_2c = 0x2C; using mesh_slot_2c_t = s16;
    constexpr int part_slot_a0 = 0xA0; using part_slot_a0_t = u16;
    constexpr int part_slot_a2 = 0xA2; using part_slot_a2_t = s16;
    constexpr int part_slot_a4 = 0xA4; using part_slot_a4_t = u16;
    constexpr int part_slot_a8 = 0xA8; using part_slot_a8_t = s16;
    constexpr int part_slot_a8_u = 0xA8; using part_slot_a8_u_t = u16;
    constexpr int part_slot_aa = 0xAA; using part_slot_aa_t = s16;
    constexpr int part_slot_ac = 0xAC; using part_slot_ac_t = s16;
    constexpr int head_tex = 0x24C; using head_tex_t = u16;
    constexpr int head_pal = 0x24E; using head_pal_t = u16;
    constexpr int face_tex = 0x250; using face_tex_t = s16;
    constexpr int face_pal = 0x252; using face_pal_t = s16;
    constexpr int skin_color = 0x254; using skin_color_t = u8;
    constexpr int hair_color = 0x255; using hair_color_t = u8;
    constexpr int facial_color = 0x256; using facial_color_t = u8;
    constexpr int layer_order = 0x257; using layer_order_t = u8;
    constexpr int face_tint = 0x26C; using face_tint_t = s8;
    constexpr int mask_tint = 0x26D; using mask_tint_t = s8;
} // namespace CostumeDescriptor

// Node of a segmented effect (position, radius, active flag).
namespace EffectSegmentNode {
    constexpr int x = 0x0; using x_t = f32;
    constexpr int y = 0x4; using y_t = f32;
    constexpr int z = 0x8; using z_t = f32;
    constexpr int radius = 0xC; using radius_t = f32;
    constexpr int active = 0x10; using active_t = u8;
} // namespace EffectSegmentNode

// Three-integer vector with alternate typed overlays.
namespace Vec3i {
    constexpr int x = 0x0; using x_t = s32;
    constexpr int y = 0x4; using y_t = s32;
    constexpr int z = 0x8; using z_t = s32;
    constexpr int z_f = 0x8; using z_f_t = f32;
    constexpr int w_u = 0xC; using w_u_t = u32;
} // namespace Vec3i

// Per-slot clock (minutes, seconds, ticks).
namespace SlotClock {
    constexpr int minutes = 0x0; using minutes_t = u8;
    constexpr int seconds = 0x1; using seconds_t = u8;
    constexpr int ticks = 0x2; using ticks_t = u8;
} // namespace SlotClock

// Four result words.
namespace ResultWords {
    constexpr int word_0 = 0x0; using word_0_t = s32;
    constexpr int word_1 = 0x4; using word_1_t = s32;
    constexpr int word_2 = 0x8; using word_2_t = s32;
    constexpr int word_3 = 0xC; using word_3_t = s32;
} // namespace ResultWords

// Four-word HUD popup buffer.
namespace HudPopupBuf {
    constexpr int word_0 = 0x0; using word_0_t = s32;
    constexpr int word_1 = 0x4; using word_1_t = s32;
    constexpr int word_2 = 0x8; using word_2_t = s32;
    constexpr int word_3 = 0xC; using word_3_t = s32;
} // namespace HudPopupBuf

// Text texture record (text, texture, size, width, height, stride).
namespace TextTextureRecord {
    constexpr int text = 0x0; using text_t = P<void>;
    constexpr int texture = 0x4; using texture_t = P<void>;
    constexpr int size = 0x8; using size_t = s32;
    constexpr int width = 0xC; using width_t = s16;
    constexpr int height = 0xE; using height_t = s16;
    constexpr int stride = 0x10; using stride_t = s16;
    constexpr int width_height_w = 0xC; using width_height_w_t = s32;
} // namespace TextTextureRecord

// Sampled controller state (held, previous, pressed, stick, stick direction, flags).
namespace ControllerRecord {
    constexpr int held = 0x0; using held_t = u16;
    constexpr int prev = 0x2; using prev_t = u16;
    constexpr int pressed = 0x4; using pressed_t = u16;
    constexpr int stick_x = 0x6; using stick_x_t = s16;
    constexpr int stick_y = 0x8; using stick_y_t = s16;
    constexpr int stick_dir = 0xA; using stick_dir_t = u8;
    constexpr int flags = 0xB; using flags_t = u8;
    constexpr int stick_x_u = 0x6; using stick_x_u_t = u16;
    constexpr int stick_dir_s = 0xA; using stick_dir_s_t = s8;
    constexpr int flags_s = 0xB; using flags_s_t = s8;
} // namespace ControllerRecord

// Point of an effect strip (position, kind, point group, alternate-colour and next flags).
namespace EffectStripRec {
    constexpr int x = 0x4; using x_t = f32;
    constexpr int y = 0x8; using y_t = f32;
    constexpr int z = 0xC; using z_t = f32;
    constexpr int kind = 0x10; using kind_t = u8;
    constexpr int point_group = 0x11; using point_group_t = u8;
    constexpr int alt_colour = 0x12; using alt_colour_t = u8;
    constexpr int next_flag = 0x13; using next_flag_t = u8;
} // namespace EffectStripRec

// Compact mesh point (x, y, z, s, t, r, g, b).
namespace MeshPointRec {
    constexpr int x = 0x0; using x_t = s8;
    constexpr int y = 0x1; using y_t = s8;
    constexpr int z = 0x2; using z_t = s8;
    constexpr int s = 0x3; using s_t = u8;
    constexpr int t = 0x4; using t_t = u8;
    constexpr int r = 0x5; using r_t = u8;
    constexpr int g = 0x6; using g_t = u8;
    constexpr int b = 0x7; using b_t = u8;
} // namespace MeshPointRec

// Tournament match record (state, round, slot, points, two entrants).
namespace TournamentMatchRec {
    constexpr int state = 0x0; using state_t = s8;
    constexpr int round = 0x1; using round_t = s8;
    constexpr int slot = 0x2; using slot_t = s8;
    constexpr int points = 0x4; using points_t = s16;
    constexpr int entrant_a = 0x6; using entrant_a_t = s8;
    constexpr int entrant_b = 0x7; using entrant_b_t = s8;
} // namespace TournamentMatchRec

// Six vertex indices describing a pair of triangles.
namespace MeshTriPair {
    constexpr int v0 = 0x0; using v0_t = u8;
    constexpr int v1 = 0x1; using v1_t = u8;
    constexpr int v2 = 0x2; using v2_t = u8;
    constexpr int v3 = 0x3; using v3_t = u8;
    constexpr int v4 = 0x4; using v4_t = u8;
    constexpr int v5 = 0x5; using v5_t = u8;
} // namespace MeshTriPair

// Text item (text, x, y, key).
namespace TextItem {
    constexpr int text = 0x8; using text_t = s32;
    constexpr int x = 0xC; using x_t = s16;
    constexpr int y = 0xE; using y_t = s16;
    constexpr int key = 0x10; using key_t = s32;
} // namespace TextItem

// Controller-interface (PIF) command packet: tx / rx lengths, command and argument bytes.
namespace PifCmdPacket {
    constexpr int tx_len = 0x0; using tx_len_t = s8;
    constexpr int rx_len = 0x1; using rx_len_t = s8;
    constexpr int cmd = 0x2; using cmd_t = u8;
    constexpr int arg0 = 0x3; using arg0_t = s8;
    constexpr int arg1 = 0x4; using arg1_t = s8;
    constexpr int arg2 = 0x5; using arg2_t = s8;
    constexpr int byte_6 = 0x6; using byte_6_t = u8;
    constexpr int byte_7 = 0x7; using byte_7_t = u8;
    constexpr int byte_26 = 0x26; using byte_26_t = u8;
    constexpr int byte_27 = 0x27; using byte_27_t = u8;
    constexpr int byte_6_s = 0x6; using byte_6_s_t = s8;
    constexpr int byte_8 = 0x8; using byte_8_t = s8;
    constexpr int byte_8_u = 0x8; using byte_8_u_t = u8;
    constexpr int byte_9 = 0x9; using byte_9_t = s8;
    constexpr int byte_a = 0xA; using byte_a_t = s8;
    constexpr int byte_a_u = 0xA; using byte_a_u_t = u8;
    constexpr int byte_b = 0xB; using byte_b_t = s8;
    constexpr int byte_26_s = 0x26; using byte_26_s_t = s8;
} // namespace PifCmdPacket

// End points of one tournament bracket connector line.
namespace BracketLinePoints {
    constexpr int x0 = 0x0; using x0_t = u16;
    constexpr int y0 = 0x2; using y0_t = u16;
    constexpr int x1 = 0x4; using x1_t = u16;
    constexpr int y1 = 0x6; using y1_t = u16;
} // namespace BracketLinePoints

// Request to draw or cache text (text, style, size, flags, length, hash).
namespace TextRequest {
    constexpr int text = 0x0; using text_t = s32;
    constexpr int style = 0x4; using style_t = s32;
    constexpr int width = 0xC; using width_t = s16;
    constexpr int height = 0xE; using height_t = s16;
    constexpr int flags = 0x12; using flags_t = u16;
    constexpr int length = 0x14; using length_t = u16;
    constexpr int hash = 0x18; using hash_t = s32;
    constexpr int word_8 = 0x8; using word_8_t = s32;
    constexpr int word_10 = 0x10; using word_10_t = s32;
    constexpr int style_s16 = 0x4; using style_s16_t = s16;
} // namespace TextRequest

// Pair of slots framed together by the camera.
namespace CameraPair {
    constexpr int slot_a = 0x0; using slot_a_t = u16;
    constexpr int slot_b = 0x2; using slot_b_t = u16;
} // namespace CameraPair

// Extra per-slot stats (spirit rate, stat bytes, flag bytes).
namespace SlotExtras {
    constexpr int spirit_rate = 0x0; using spirit_rate_t = s8;
    constexpr int stat_1 = 0x1; using stat_1_t = s8;
    constexpr int stat_2 = 0x2; using stat_2_t = s8;
    constexpr int stat_3 = 0x3; using stat_3_t = s8;
    constexpr int stat_4 = 0x4; using stat_4_t = s8;
    constexpr int stat_5 = 0x5; using stat_5_t = s8;
    constexpr int flags_6 = 0x6; using flags_6_t = s8;
    constexpr int flags_7 = 0x7; using flags_7_t = s8;
} // namespace SlotExtras

// Match rule switches: pinfall, submission, TKO, rope break, DQ, count out, blood.
namespace MatchRules {
    constexpr int pinfall = 0x1; using pinfall_t = u8;
    constexpr int submission = 0x2; using submission_t = u8;
    constexpr int tko = 0x3; using tko_t = u8;
    constexpr int rope_break = 0x4; using rope_break_t = u8;
    constexpr int dq = 0x5; using dq_t = u8;
    constexpr int count_out = 0x7; using count_out_t = u8;
    constexpr int blood = 0x8; using blood_t = u8;
} // namespace MatchRules

// Picture and palette pair.
namespace PicturePair {
    constexpr int picture = 0x0; using picture_t = P<void>;
    constexpr int palette = 0x4; using palette_t = P<void>;
} // namespace PicturePair

// Sound envelope (attack, decay and release times and volumes, flags).
namespace SoundEnvelope {
    constexpr int attack_time = 0x0; using attack_time_t = u8;
    constexpr int attack_vol = 0x1; using attack_vol_t = u8;
    constexpr int decay_time = 0x2; using decay_time_t = u8;
    constexpr int decay_vol = 0x3; using decay_vol_t = u8;
    constexpr int release_time = 0x4; using release_time_t = u8;
    constexpr int release_vol = 0x5; using release_vol_t = u8;
    constexpr int flags = 0x6; using flags_t = u8;
} // namespace SoundEnvelope

// Option-row choice info (text, count, values, position).
namespace OptionChoiceInfo {
    constexpr int text = 0x0; using text_t = u32;
    constexpr int count = 0x4; using count_t = s16;
    constexpr int values = 0x8; using values_t = u32;
    constexpr int x = 0xC; using x_t = f32;
    constexpr int y = 0x10; using y_t = f32;
} // namespace OptionChoiceInfo

// Audio DMA buffer entry (flags, start address, last frame, pointer, size).
namespace AudioDmaEntry {
    constexpr int flags = 0x2; using flags_t = s8;
    constexpr int start_addr = 0x4; using start_addr_t = u32;
    constexpr int last_frame = 0x8; using last_frame_t = s32;
    constexpr int ptr = 0xC; using ptr_t = P<void>;
    constexpr int size = 0x10; using size_t = s32;
} // namespace AudioDmaEntry

// Move slot record within a moveset (header bytes, slot values, moveset id).
namespace MoveSlotRecord {
    constexpr int byte_0 = 0x0; using byte_0_t = u8;
    constexpr int byte_1 = 0x1; using byte_1_t = u8;
    constexpr int byte_2 = 0x2; using byte_2_t = u8;
    constexpr int slot_0 = 0x5F; using slot_0_t = u8;
    constexpr int slot_1 = 0x60; using slot_1_t = u8;
    constexpr int slot_2 = 0x61; using slot_2_t = u8;
    constexpr int slot_3 = 0x62; using slot_3_t = u8;
    constexpr int slot_4 = 0x63; using slot_4_t = u8;
    constexpr int moveset_id = 0x66; using moveset_id_t = s16;
} // namespace MoveSlotRecord

// HUD name box (palette, alignment, position, texture).
namespace NameBox {
    constexpr int palette = 0x0; using palette_t = s16;
    constexpr int align = 0x2; using align_t = s16;
    constexpr int x = 0x4; using x_t = s16;
    constexpr int y = 0x6; using y_t = s16;
    constexpr int texture = 0x8; using texture_t = u32;
} // namespace NameBox

// Title history line (holder, wins, draws, losses, defenses, days).
namespace TitleHistoryRecord {
    constexpr int holder = 0x0; using holder_t = s16;
    constexpr int wins = 0x2; using wins_t = s8;
    constexpr int draws = 0x3; using draws_t = s8;
    constexpr int losses = 0x4; using losses_t = s8;
    constexpr int defenses = 0x5; using defenses_t = s8;
    constexpr int days = 0x6; using days_t = s16;
} // namespace TitleHistoryRecord

// Reference-counted widget picture slot (ids, reference count, loaded picture and palette).
namespace WidgetPictureSlot {
    constexpr int pic_id = 0x0; using pic_id_t = s16;
    constexpr int pal_id = 0x2; using pal_id_t = s16;
    constexpr int ref_count = 0x4; using ref_count_t = u8;
    constexpr int picture = 0x8; using picture_t = s32;
    constexpr int palette = 0xC; using palette_t = s32;
} // namespace WidgetPictureSlot

// Credits row (left and right text ids, flags).
namespace CreditsRow {
    constexpr int left_id = 0x0; using left_id_t = u16;
    constexpr int right_id = 0x2; using right_id_t = u16;
    constexpr int flags = 0x4; using flags_t = u16;
} // namespace CreditsRow

// Mesh piece of a hand model (point range, vertices, display list).
namespace HandPieceMesh {
    constexpr int point_count = 0x2; using point_count_t = s8;
    constexpr int first_point = 0x3; using first_point_t = u8;
    constexpr int vertices = 0x4; using vertices_t = s32;
    constexpr int display_list = 0x8; using display_list_t = s32;
} // namespace HandPieceMesh

// Sound-effect bank state (count, flags, active, entries).
namespace SfxBank {
    constexpr int count = 0x0; using count_t = s32;
    constexpr int flags = 0xC; using flags_t = s32;
    constexpr int active = 0x10; using active_t = s32;
    constexpr int entries = 0x14; using entries_t = u32;
} // namespace SfxBank

// Match preset (mode, arena, rules, kind, flags).
namespace PresetRecord {
    constexpr int mode = 0xE; using mode_t = u8;
    constexpr int arena = 0x1C; using arena_t = s8;
    constexpr int rules = 0x1D; using rules_t = s8;
    constexpr int kind = 0x1E; using kind_t = u8;
    constexpr int flags = 0x20; using flags_t = s16;
} // namespace PresetRecord

// Story panel slide target (target position, counter, step byte).
namespace StoryPanelTarget {
    constexpr int target_x = 0x2; using target_x_t = u8;
    constexpr int target_y = 0x3; using target_y_t = u8;
    constexpr int counter = 0x4; using counter_t = u16;
    constexpr int step_byte = 0x5; using step_byte_t = u8;
} // namespace StoryPanelTarget

// Superstar entry imported from the Game Boy Color game through the Transfer Pak (looks, ability preset, stats).
namespace GbSuperstarEntry {
    constexpr int look_0 = 0x38; using look_0_t = u8;
    constexpr int look_1 = 0x39; using look_1_t = u8;
    constexpr int look_2 = 0x3A; using look_2_t = u8;
    constexpr int look_3 = 0x3B; using look_3_t = u8;
    constexpr int look_4 = 0x3C; using look_4_t = u8;
    constexpr int look_5 = 0x3D; using look_5_t = u8;
    constexpr int look_6 = 0x3E; using look_6_t = u8;
    constexpr int look_7 = 0x3F; using look_7_t = u8;
    constexpr int look_8 = 0x40; using look_8_t = u8;
    constexpr int look_9 = 0x41; using look_9_t = u8;
    constexpr int look_10 = 0x42; using look_10_t = u8;
    constexpr int ability_preset = 0x43; using ability_preset_t = u8;
    constexpr int offense_stat = 0x44; using offense_stat_t = u8;
    constexpr int defense_stat = 0x45; using defense_stat_t = u8;
    constexpr int flags = 0x4F; using flags_t = u8;
} // namespace GbSuperstarEntry

// Entrant counts for the two halves of a bracket.
namespace BracketInfo {
    constexpr int count_a = 0x4; using count_a_t = s32;
    constexpr int count_b = 0x8; using count_b_t = s32;
} // namespace BracketInfo

// Small picture header storing width-1 and height-1.
namespace SmallPictureHeader {
    constexpr int width_minus1 = 0x0; using width_minus1_t = u8;
    constexpr int height_minus1 = 0x1; using height_minus1_t = u8;
} // namespace SmallPictureHeader

// Integer start / end span.
namespace Span2i {
    constexpr int start = 0x0; using start_t = s32;
    constexpr int end = 0x4; using end_t = s32;
} // namespace Span2i

// Five consecutive 32-bit words.
namespace Quad4i {
    constexpr int w0 = 0x0; using w0_t = s32;
    constexpr int w1 = 0x4; using w1_t = s32;
    constexpr int w2 = 0x8; using w2_t = s32;
    constexpr int w3 = 0xC; using w3_t = s32;
    constexpr int w4 = 0x10; using w4_t = s32;
} // namespace Quad4i

// 8-bit-per-channel colour (r, g, b, alpha).
namespace ColourRgba8 {
    constexpr int r = 0x0; using r_t = u8;
    constexpr int g = 0x1; using g_t = u8;
    constexpr int b = 0x2; using b_t = u8;
    constexpr int alpha = 0x3; using alpha_t = u8;
} // namespace ColourRgba8

// 8-bit-per-channel colour (r, g, b).
namespace ColourRgb8 {
    constexpr int r = 0x0; using r_t = u8;
    constexpr int g = 0x1; using g_t = u8;
    constexpr int b = 0x2; using b_t = u8;
} // namespace ColourRgb8

// Two rectangles (x, y, w, h) used to draw an option choice.
namespace OptionChoiceQuad {
    constexpr int x = 0x0; using x_t = s16;
    constexpr int y = 0x2; using y_t = u16;
    constexpr int w = 0x4; using w_t = u16;
    constexpr int h = 0x6; using h_t = u16;
    constexpr int x1 = 0x10; using x1_t = s16;
    constexpr int y1 = 0x12; using y1_t = u16;
    constexpr int w1 = 0x14; using w1_t = u16;
    constexpr int h1 = 0x16; using h1_t = u16;
} // namespace OptionChoiceQuad

// Point list used to draw one bracket match.
namespace BracketMatchPoints {
    constexpr int p0_x = 0x0; using p0_x_t = f32;
    constexpr int p0_y = 0x4; using p0_y_t = f32;
    constexpr int p1_x = 0x8; using p1_x_t = f32;
    constexpr int p1_y = 0xC; using p1_y_t = f32;
    constexpr int p2_x = 0x1C; using p2_x_t = f32;
    constexpr int p2_y = 0x20; using p2_y_t = f32;
    constexpr int p3_x = 0x28; using p3_x_t = f32;
    constexpr int p3_y = 0x2C; using p3_y_t = f32;
    constexpr int p4_x = 0x30; using p4_x_t = f32;
    constexpr int p4_y = 0x34; using p4_y_t = f32;
    constexpr int p5_x = 0x3C; using p5_x_t = f32;
    constexpr int p5_y = 0x40; using p5_y_t = f32;
} // namespace BracketMatchPoints

// Link data for an effect segment chain (step, prev, next, parent, flag).
namespace EffectSegmentLink {
    constexpr int step = 0x0; using step_t = s32;
    constexpr int prev = 0x4; using prev_t = s32;
    constexpr int next = 0x8; using next_t = s32;
    constexpr int parent = 0xC; using parent_t = s32;
    constexpr int flag = 0x10; using flag_t = s32;
} // namespace EffectSegmentLink

// Menu draw node (flags, mesh pointer, sub-object, draw flags).
namespace MenuDrawNode {
    constexpr int flags = 0x0; using flags_t = u32;
    constexpr int word_8 = 0x8; using word_8_t = s32;
    constexpr int mesh_ptr = 0xC; using mesh_ptr_t = u32;
    constexpr int word_10 = 0x10; using word_10_t = u32;
    constexpr int sub_object = 0x14; using sub_object_t = u32;
    constexpr int draw_flags = 0x18; using draw_flags_t = u8;
} // namespace MenuDrawNode

// Story-mode branch: condition flag index, base reward, next node and next scene.
namespace StoryBranch {
    constexpr int flag_idx = 0x1; using flag_idx_t = u8;
    constexpr int base_reward = 0x2; using base_reward_t = u16;
    constexpr int next_node = 0x4; using next_node_t = u16;
    constexpr int next_scene = 0x6; using next_scene_t = u16;
    constexpr int next_node_u = 0x4; using next_node_u_t = u16;
    constexpr int word_14 = 0x14; using word_14_t = u16;
} // namespace StoryBranch

// Node of a tagged draw list (object, next, tag word).
namespace DrawTagNode {
    constexpr int object = 0x4; using object_t = u32;
    constexpr int next = 0x8; using next_t = u32;
    constexpr int tag_word = 0x34; using tag_word_t = s32;
} // namespace DrawTagNode

// Superstar-select page state (left and right counts, cursor).
namespace SelectPageList {
    constexpr int left_count = 0x53C; using left_count_t = s16;
    constexpr int right_count = 0x53E; using right_count_t = s16;
    constexpr int cursor = 0x542; using cursor_t = s16;
} // namespace SelectPageList

// Partial view of the tail of a menu row; only flags, word_16, label are named.
namespace MenuRowTail {
    constexpr int flags = 0x6; using flags_t = u16;
    constexpr int word_16 = 0x16; using word_16_t = u16;
    constexpr int label = 0x1C; using label_t = u16;
} // namespace MenuRowTail

// Partial view of a row's flag / label tail (alternate layout); only flags, word_10, label are named.
namespace RowFlagsTail {
    constexpr int flags = 0x0; using flags_t = u16;
    constexpr int word_10 = 0x10; using word_10_t = u16;
    constexpr int label = 0x16; using label_t = u16;
} // namespace RowFlagsTail

// One frame of control input (stick, recent held / pressed, previous held).
namespace ControlFrameInput {
    constexpr int stick_x = 0x4; using stick_x_t = s16;
    constexpr int stick_y = 0x6; using stick_y_t = s16;
    constexpr int flag_8 = 0x8; using flag_8_t = s8;
    constexpr int held_recent = 0xA; using held_recent_t = u16;
    constexpr int pressed_recent = 0xC; using pressed_recent_t = u16;
    constexpr int held_prev = 0xE; using held_prev_t = u16;
} // namespace ControlFrameInput

// Partial view of a tab picture record; only word_0, kind, word_10 are named.
namespace TabPicRec {
    constexpr int word_0 = 0x0; using word_0_t = s32;
    constexpr int kind = 0x4; using kind_t = s32;
    constexpr int word_10 = 0x10; using word_10_t = s32;
} // namespace TabPicRec

// Glide command (mode, x, y).
namespace GlideCmd {
    constexpr int mode = 0x0; using mode_t = s32;
    constexpr int x = 0x4; using x_t = f32;
    constexpr int y = 0x8; using y_t = f32;
} // namespace GlideCmd

// Eleven packed move bytes (b0 .. b10).
namespace PackedMoveBytes {
    constexpr int b0 = 0x0; using b0_t = u8;
    constexpr int b1 = 0x1; using b1_t = u8;
    constexpr int b2 = 0x2; using b2_t = u8;
    constexpr int b3 = 0x3; using b3_t = u8;
    constexpr int b4 = 0x4; using b4_t = u8;
    constexpr int b5 = 0x5; using b5_t = u8;
    constexpr int b6 = 0x6; using b6_t = u8;
    constexpr int b7 = 0x7; using b7_t = u8;
    constexpr int b8 = 0x8; using b8_t = u8;
    constexpr int b9 = 0x9; using b9_t = u8;
    constexpr int b10 = 0xA; using b10_t = u8;
} // namespace PackedMoveBytes

// Body-part texture info (format, depth, width, height).
namespace PartTexInfo {
    constexpr int format = 0x4; using format_t = u8;
    constexpr int depth = 0x5; using depth_t = u8;
    constexpr int width = 0x6; using width_t = u8;
    constexpr int height = 0x7; using height_t = u8;
    constexpr int kind_2 = 0x2; using kind_2_t = u16;
} // namespace PartTexInfo

// Two colour choices for a part.
namespace PartColourPair {
    constexpr int col_a = 0x1; using col_a_t = u8;
    constexpr int col_b = 0x2; using col_b_t = u8;
} // namespace PartColourPair

// Superstar profile (style, stable, height, weights, voice).
namespace SuperstarProfile {
    constexpr int style = 0x14; using style_t = s8;
    constexpr int stable = 0x1F; using stable_t = s8;
    constexpr int height = 0x48; using height_t = s16;
    constexpr int weight_a = 0x4A; using weight_a_t = s8;
    constexpr int weight_b = 0x4B; using weight_b_t = u8;
    constexpr int voice = 0x4C; using voice_t = s8;
    constexpr int height_u = 0x48; using height_u_t = u16;
    constexpr int weight_a_u = 0x4A; using weight_a_u_t = u8;
    constexpr int weight_b_s = 0x4B; using weight_b_s_t = s8;
    constexpr int voice_u = 0x4C; using voice_u_t = u8;
    constexpr int byte_9 = 0x9; using byte_9_t = s8;
} // namespace SuperstarProfile

// Partial view of the move data at the tail of a roster record; only move_id, flag_2, flag_3, flag_4, move_id_s are named.
namespace RosterMoveTail {
    constexpr int move_id = 0x580; using move_id_t = u16;
    constexpr int flag_2 = 0x582; using flag_2_t = s8;
    constexpr int flag_3 = 0x583; using flag_3_t = s8;
    constexpr int flag_4 = 0x584; using flag_4_t = s8;
    constexpr int move_id_s = 0x580; using move_id_s_t = s16;
} // namespace RosterMoveTail

// Pair of unsigned 16-bit values.
namespace U16Pair {
    constexpr int first = 0x0; using first_t = u16;
    constexpr int second = 0x2; using second_t = u16;
} // namespace U16Pair

// Pair of signed bytes.
namespace S8Pair {
    constexpr int first = 0x0; using first_t = s8;
    constexpr int second = 0x1; using second_t = s8;
} // namespace S8Pair

// Three signed bytes.
namespace S8Triple {
    constexpr int v0 = 0x0; using v0_t = s8;
    constexpr int v1 = 0x1; using v1_t = s8;
    constexpr int v2 = 0x2; using v2_t = s8;
} // namespace S8Triple

// Intro picture spec (picture id, palette id).
namespace IntroPicSpec {
    constexpr int pic_id = 0x2; using pic_id_t = u16;
    constexpr int pal_id = 0x4; using pal_id_t = u16;
} // namespace IntroPicSpec

// Partial view of a menu camera step; only x, y are named.
namespace MenuCamStep {
    constexpr int x = 0x4; using x_t = u16;
    constexpr int y = 0x6; using y_t = u16;
} // namespace MenuCamStep

// Output of a picture script step (picture id and flag bytes).
namespace PictureScriptOut {
    constexpr int pic_id = 0x0; using pic_id_t = s16;
    constexpr int flag_2 = 0x2; using flag_2_t = s8;
    constexpr int flag_3 = 0x3; using flag_3_t = s8;
    constexpr int flag_4 = 0x4; using flag_4_t = s8;
} // namespace PictureScriptOut

// Pair of bytes.
namespace BytePair {
    constexpr int b0 = 0x0; using b0_t = u8;
    constexpr int b1 = 0x1; using b1_t = u8;
} // namespace BytePair

// Audio script command byte with two argument bytes.
namespace AudioScriptByte {
    constexpr int cmd = 0x0; using cmd_t = s8;
    constexpr int arg1 = 0x1; using arg1_t = u8;
    constexpr int arg2 = 0x2; using arg2_t = u8;
} // namespace AudioScriptByte

// Pair of unsigned 32-bit values.
namespace U32Pair {
    constexpr int first = 0x0; using first_t = u32;
    constexpr int second = 0x4; using second_t = u32;
} // namespace U32Pair

// Partial view of a part entry (bytes 2 and 3); only b2, b3 are named.
namespace PartByte23 {
    constexpr int b2 = 0x2; using b2_t = u8;
    constexpr int b3 = 0x3; using b3_t = u8;
} // namespace PartByte23

// Partial view of a byte record (signed bytes at offsets 1 and 2); only b1, b2 are named.
namespace S8Off12 {
    constexpr int b1 = 0x1; using b1_t = s8;
    constexpr int b2 = 0x2; using b2_t = s8;
} // namespace S8Off12

// Vector overlay with y typed as a value and x / z as raw bits.
namespace Vec3MixedY {
    constexpr int x_bits = 0x0; using x_bits_t = s32;
    constexpr int y = 0x4; using y_t = f32;
    constexpr int z_bits = 0x8; using z_bits_t = s32;
} // namespace Vec3MixedY

// Vector overlay with z typed as a value and x / y as raw bits.
namespace Vec3MixedZ {
    constexpr int x_bits = 0x0; using x_bits_t = s32;
    constexpr int y_bits = 0x4; using y_bits_t = s32;
    constexpr int z = 0x8; using z_t = f32;
} // namespace Vec3MixedZ

// Partial view of a record with 16-bit words at offsets 2, 4 and 6; only w2, w4, w6 are named.
namespace U16Triple2 {
    constexpr int w2 = 0x2; using w2_t = u16;
    constexpr int w4 = 0x4; using w4_t = u16;
    constexpr int w6 = 0x6; using w6_t = u16;
} // namespace U16Triple2

// Partial view of the last bytes of a roster record; only b0, b1, b2 are named.
namespace RosterTail3 {
    constexpr int b0 = 0xC; using b0_t = s8;
    constexpr int b1 = 0xD; using b1_t = s8;
    constexpr int b2 = 0xE; using b2_t = s8;
} // namespace RosterTail3

// Sound driver start-up configuration (voice count, scheduler, heap, sample banks, sfx bank, command ring size).
namespace SoundDriverConfig {
    constexpr int rom_off_flags = 0x0; using rom_off_flags_t = s32;
    constexpr int voice_count = 0x4; using voice_count_t = s32;
    constexpr int scheduler = 0x8; using scheduler_t = s32;
    constexpr int heap_base = 0x10; using heap_base_t = s32;
    constexpr int heap_size = 0x14; using heap_size_t = s32;
    constexpr int sample_bank_tbl = 0x18; using sample_bank_tbl_t = s32;
    constexpr int sample_bank_wave = 0x1C; using sample_bank_wave_t = s32;
    constexpr int sfx_bank = 0x20; using sfx_bank_t = s32;
    constexpr int cmd_ring_size = 0x24; using cmd_ring_size_t = s32;
    constexpr int alt_pi_handle = 0x40; using alt_pi_handle_t = s32;
    constexpr int b1c = 0x1C; using b1c_t = s8;
} // namespace SoundDriverConfig

// Abilities record (style, ally ids and roles, manager flag, stats).
namespace AbilitiesRecord {
    constexpr int style = 0x0; using style_t = s16;
    constexpr int field_2 = 0x2; using field_2_t = s16;
    constexpr int field_4 = 0x4; using field_4_t = s16;
    constexpr int ally_id_0 = 0x3E; using ally_id_0_t = s16;
    constexpr int ally_id_1 = 0x40; using ally_id_1_t = s16;
    constexpr int ally_id_2 = 0x42; using ally_id_2_t = s16;
    constexpr int ally_id_3 = 0x44; using ally_id_3_t = s16;
    constexpr int ally_role_0 = 0x46; using ally_role_0_t = s16;
    constexpr int ally_role_1 = 0x48; using ally_role_1_t = s16;
    constexpr int ally_role_2 = 0x4A; using ally_role_2_t = s16;
    constexpr int ally_role_3 = 0x4C; using ally_role_3_t = s16;
    constexpr int manager_flag = 0x52; using manager_flag_t = s16;
    constexpr int stat_0 = 0x56; using stat_0_t = u16;
    constexpr int stat_1 = 0x58; using stat_1_t = u16;
    constexpr int stat_2 = 0x5C; using stat_2_t = u16;
    constexpr int stat_3 = 0x5E; using stat_3_t = u16;
    constexpr int stat_4 = 0x62; using stat_4_t = u16;
    constexpr int stat_5 = 0x64; using stat_5_t = u16;
    constexpr int stat_6 = 0x66; using stat_6_t = u16;
    constexpr int stat_7 = 0x68; using stat_7_t = u16;
    constexpr int word_c = 0xC; using word_c_t = u16;
} // namespace AbilitiesRecord

// Chunk of packed costume looks words with alternate typed overlays.
namespace CostumeLooksChunk {
    constexpr int w0 = 0x0; using w0_t = s32;
    constexpr int w4 = 0x4; using w4_t = s32;
    constexpr int w8 = 0x8; using w8_t = s32;
    constexpr int w12 = 0xC; using w12_t = s32;
    constexpr int w4_u = 0x4; using w4_u_t = u32;
    constexpr int w8_u = 0x8; using w8_u_t = u32;
    constexpr int w12_u = 0xC; using w12_u_t = u32;
    constexpr int b12 = 0xC; using b12_t = s8;
    constexpr int b13 = 0xD; using b13_t = s8;
    constexpr int b14 = 0xE; using b14_t = s8;
} // namespace CostumeLooksChunk

// Four words followed by trailing bytes.
namespace WordQuadTail {
    constexpr int w0 = 0x0; using w0_t = s32;
    constexpr int w1 = 0x4; using w1_t = s32;
    constexpr int w2 = 0x8; using w2_t = s32;
    constexpr int w3 = 0xC; using w3_t = s32;
    constexpr int b8 = 0x8; using b8_t = s8;
    constexpr int b9 = 0x9; using b9_t = s8;
    constexpr int b10 = 0xA; using b10_t = s8;
} // namespace WordQuadTail

// Four bytes (with a signed overlay of b2).
namespace Bytes4 {
    constexpr int b0 = 0x0; using b0_t = u8;
    constexpr int b1 = 0x1; using b1_t = u8;
    constexpr int b2 = 0x2; using b2_t = u8;
    constexpr int b3 = 0x3; using b3_t = u8;
    constexpr int b2_s = 0x2; using b2_s_t = s8;
} // namespace Bytes4

// Partial view of a span record (lo / hi end values); only lo, hi are named.
namespace SpanEndPair {
    constexpr int lo = 0x2; using lo_t = u16;
    constexpr int hi = 0x6; using hi_t = u16;
} // namespace SpanEndPair

// Partial view of the scheduler (retrace message, message count, current audio and graphics tasks); only retrace_msg, msg_count, current_audio_task, current_audio_task_u, current_gfx_task are named.
namespace OSSched {
    constexpr int retrace_msg = 0x0; using retrace_msg_t = s16;
    constexpr int msg_count = 0x20; using msg_count_t = s16;
    constexpr int current_audio_task = 0x260; using current_audio_task_t = s32;
    constexpr int current_audio_task_u = 0x260; using current_audio_task_u_t = u32;
    constexpr int current_gfx_task = 0x27C; using current_gfx_task_t = s32;
} // namespace OSSched

// Four slot values of a player-setup layout.
namespace PlayerSetupLayout {
    constexpr int slot_0 = 0x3; using slot_0_t = s8;
    constexpr int slot_1 = 0x4; using slot_1_t = s8;
    constexpr int slot_2 = 0x5; using slot_2_t = s8;
    constexpr int slot_3 = 0x6; using slot_3_t = s8;
} // namespace PlayerSetupLayout

// Move table row (three bytes plus flags).
namespace MoveTableRecord {
    constexpr int b0 = 0x0; using b0_t = u8;
    constexpr int b1 = 0x1; using b1_t = u8;
    constexpr int b2 = 0x2; using b2_t = u8;
    constexpr int flags = 0x4; using flags_t = s32;
} // namespace MoveTableRecord

// libultra audio: voice allocation settings (priority, fx bus, unity pitch).
namespace ALVoiceConfig {
    constexpr int priority = 0x0; using priority_t = u16;
    constexpr int fx_bus = 0x2; using fx_bus_t = u16;
    constexpr int unity_pitch = 0x4; using unity_pitch_t = u8;
} // namespace ALVoiceConfig

// 64-bit quotient and remainder stored as hi / lo words.
namespace DivMod64 {
    constexpr int q_hi = 0x0; using q_hi_t = s32;
    constexpr int q_lo = 0x4; using q_lo_t = u32;
    constexpr int r_hi = 0x8; using r_hi_t = s32;
    constexpr int r_lo = 0xC; using r_lo_t = u32;
} // namespace DivMod64

// Frame panel placement (x, y, width).
namespace FramePanelRec {
    constexpr int x = 0x2; using x_t = s16;
    constexpr int y = 0x4; using y_t = s16;
    constexpr int w = 0x6; using w_t = s16;
} // namespace FramePanelRec

// Part choice entry (label, kind).
namespace PartChoiceEntry {
    constexpr int label = 0x2; using label_t = u16;
    constexpr int kind = 0x4; using kind_t = s8;
} // namespace PartChoiceEntry

// Move slot entry (move id, flag bytes, trailing word).
namespace MoveSlotEntry {
    constexpr int move_id = 0x0; using move_id_t = s16;
    constexpr int flag_2 = 0x2; using flag_2_t = s8;
    constexpr int flag_3 = 0x3; using flag_3_t = s8;
    constexpr int flag_4 = 0x4; using flag_4_t = s8;
    constexpr int word_a = 0xA; using word_a_t = u16;
} // namespace MoveSlotEntry

// Vector of 16-bit components with extra trailing words.
namespace Vec3s {
    constexpr int x = 0x0; using x_t = s16;
    constexpr int y = 0x2; using y_t = s16;
    constexpr int z = 0x4; using z_t = s16;
    constexpr int s3 = 0x6; using s3_t = u16;
    constexpr int s4 = 0x8; using s4_t = u16;
    constexpr int w8 = 0x8; using w8_t = s32;
    constexpr int wc = 0xC; using wc_t = s32;
    constexpr int w10 = 0x10; using w10_t = s32;
} // namespace Vec3s

// Partial view of a part picture header (kind, width, height); only kind, width, height are named.
namespace PartPicHeader {
    constexpr int kind = 0x2; using kind_t = u8;
    constexpr int width = 0x6; using width_t = u8;
    constexpr int height = 0x7; using height_t = u8;
} // namespace PartPicHeader

// ROM file info (ROM start, ROM end, size).
namespace FileInfoRec {
    constexpr int rom_start = 0x0; using rom_start_t = s32;
    constexpr int rom_end = 0x4; using rom_end_t = s32;
    constexpr int size = 0x8; using size_t = s32;
} // namespace FileInfoRec

// libultra audio: ADPCM loop descriptor (start, end, count).
namespace ALADPCMloop {
    constexpr int start = 0x0; using start_t = s32;
    constexpr int end = 0x4; using end_t = s32;
    constexpr int count = 0x8; using count_t = s32;
    constexpr int end_u = 0x4; using end_u_t = u32;
} // namespace ALADPCMloop

// Two HUD popup objects, each with a timer.
namespace HudPopupPair {
    constexpr int obj0 = 0x0; using obj0_t = u32;
    constexpr int timer0 = 0x4; using timer0_t = s32;
    constexpr int obj1 = 0x8; using obj1_t = u32;
    constexpr int timer1 = 0xC; using timer1_t = s32;
} // namespace HudPopupPair

// libultra controller status (type, status, error number) with alternate typed overlays.
namespace OSContStatus {
    constexpr int type = 0x0; using type_t = s16;
    constexpr int status = 0x2; using status_t = u8;
    constexpr int err_no = 0x3; using err_no_t = s8;
    constexpr int status_u16 = 0x2; using status_u16_t = u16;
    constexpr int err_no_u = 0x3; using err_no_u_t = u8;
    constexpr int err_no_2 = 0x2; using err_no_2_t = u8;
} // namespace OSContStatus

// Raw controller reply bytes returned by the PIF.
namespace PifContReply {
    constexpr int b1 = 0x1; using b1_t = u8;
    constexpr int b2 = 0x2; using b2_t = u8;
    constexpr int b3 = 0x3; using b3_t = u8;
    constexpr int b4 = 0x4; using b4_t = u8;
    constexpr int b5 = 0x5; using b5_t = u8;
    constexpr int b6 = 0x6; using b6_t = u8;
} // namespace PifContReply

// Name placement entry for the VS card (offsets and widths).
namespace VsCardNameEntry {
    constexpr int x_off = 0x0; using x_off_t = s8;
    constexpr int y_off = 0x1; using y_off_t = s8;
    constexpr int w = 0x2; using w_t = u16;
    constexpr int x2 = 0x4; using x2_t = s8;
    constexpr int y2 = 0x5; using y2_t = s8;
    constexpr int w2 = 0x6; using w2_t = u16;
} // namespace VsCardNameEntry

// Six bit widths used to pack a record.
namespace BitWidthTable6 {
    constexpr int w0 = 0x0; using w0_t = u8;
    constexpr int w1 = 0x1; using w1_t = u8;
    constexpr int w2 = 0x2; using w2_t = u8;
    constexpr int w3 = 0x3; using w3_t = u8;
    constexpr int w4 = 0x4; using w4_t = u8;
    constexpr int w5 = 0x5; using w5_t = u8;
} // namespace BitWidthTable6

// Story save text record (id and detail bytes).
namespace StorySaveTextRec {
    constexpr int id = 0x0; using id_t = u16;
    constexpr int b2 = 0x2; using b2_t = s8;
    constexpr int b3 = 0x3; using b3_t = s8;
    constexpr int b4 = 0x4; using b4_t = s8;
    constexpr int b5 = 0x5; using b5_t = s8;
    constexpr int b6 = 0x6; using b6_t = s8;
    constexpr int b7 = 0x7; using b7_t = s8;
    constexpr int word_12 = 0x12; using word_12_t = u16;
    constexpr int word_12_s = 0x12; using word_12_s_t = s16;
} // namespace StorySaveTextRec

// Partial view of a libultra I/O message (header, device type, DRAM address, size); only hdr_pri, hdr_ret_queue, dev_type, dram_addr, size are named.
namespace OSIoMesg {
    constexpr int hdr_pri = 0x4; using hdr_pri_t = s32;
    constexpr int hdr_ret_queue = 0xC; using hdr_ret_queue_t = s32;
    constexpr int dev_type = 0x1A; using dev_type_t = u16;
    constexpr int dram_addr = 0x24; using dram_addr_t = s32;
    constexpr int size = 0x2C; using size_t = s32;
} // namespace OSIoMesg

// Flash save header (generation, magic, checksums, flags).
namespace FlashHeader {
    constexpr int gen = 0x0; using gen_t = s32;
    constexpr int magic = 0x4; using magic_t = s32;
    constexpr int crc_a = 0x14; using crc_a_t = u16;
    constexpr int crc_b = 0x16; using crc_b_t = u16;
    constexpr int flags = 0x20; using flags_t = s16;
    constexpr int crc_b_s = 0x16; using crc_b_s_t = s16;
    constexpr int byte_8 = 0x8; using byte_8_t = u8;
    constexpr int byte_18 = 0x18; using byte_18_t = u8;
} // namespace FlashHeader

// Three part picture values with signed overlays.
namespace PartPicTriple {
    constexpr int p0 = 0x0; using p0_t = u16;
    constexpr int p1 = 0x2; using p1_t = u16;
    constexpr int p2 = 0x4; using p2_t = u16;
    constexpr int p1_s = 0x2; using p1_s_t = s16;
    constexpr int p2_s = 0x4; using p2_s_t = s16;
} // namespace PartPicTriple

// Spline scratch values (two indices, two deltas).
namespace SplineScratch {
    constexpr int i0 = 0x0; using i0_t = s32;
    constexpr int i1 = 0x4; using i1_t = s32;
    constexpr int d0 = 0x0; using d0_t = f64;
    constexpr int d1 = 0x8; using d1_t = f64;
} // namespace SplineScratch

// Vector overlay with x / z typed as values and y as raw bits.
namespace Vec3MixedMid {
    constexpr int x = 0x0; using x_t = f32;
    constexpr int y_bits = 0x4; using y_bits_t = s32;
    constexpr int z = 0x8; using z_t = f32;
} // namespace Vec3MixedMid

// Scheduler client list node (next, message queue).
namespace OSScClient {
    constexpr int next = 0x0; using next_t = s32;
    constexpr int msg_q = 0x4; using msg_q_t = s32;
    constexpr int msg_q_u = 0x4; using msg_q_u_t = u32;
} // namespace OSScClient

// Linked text item (next, text, style, position).
namespace TextItemNode {
    constexpr int next = 0x0; using next_t = s32;
    constexpr int text = 0x8; using text_t = s32;
    constexpr int style = 0x10; using style_t = s32;
    constexpr int x = 0xC; using x_t = s16;
    constexpr int y = 0xE; using y_t = s16;
    constexpr int word_28 = 0x28; using word_28_t = s32;
} // namespace TextItemNode

// Part group record (three words).
namespace PartGroupRec {
    constexpr int word_0 = 0x0; using word_0_t = s32;
    constexpr int word_4 = 0x4; using word_4_t = s32;
    constexpr int word_8 = 0x8; using word_8_t = s32;
    constexpr int word_8_u = 0x8; using word_8_u_t = u32;
} // namespace PartGroupRec

// Title table entry (three 16-bit words).
namespace TitleTableEntry {
    constexpr int w0 = 0x0; using w0_t = u16;
    constexpr int w2 = 0x2; using w2_t = u16;
    constexpr int w4 = 0x4; using w4_t = u16;
    constexpr int w4_s = 0x4; using w4_s_t = s16;
} // namespace TitleTableEntry

// Three bone values for a parameter row.
namespace ParamRowBones {
    constexpr int b0 = 0x0; using b0_t = s32;
    constexpr int b1 = 0x4; using b1_t = s32;
    constexpr int b2 = 0x8; using b2_t = s32;
} // namespace ParamRowBones

// Partial view of an effect sprite record; only flags, b_d, b_e are named.
namespace EffectSpriteRec {
    constexpr int flags = 0xA; using flags_t = u16;
    constexpr int b_d = 0xD; using b_d_t = u8;
    constexpr int b_e = 0xE; using b_e_t = u8;
} // namespace EffectSpriteRec

// Partial view of a scheduler task (next, message queue, message); only next, msg_q, msg, msg_u are named.
namespace OSScTask {
    constexpr int next = 0x0; using next_t = s32;
    constexpr int msg_q = 0x50; using msg_q_t = s32;
    constexpr int msg = 0x54; using msg_t = s32;
    constexpr int msg_u = 0x54; using msg_u_t = u32;
} // namespace OSScTask

// libultra controller pad sample (buttons, stick x / y, error number).
namespace OSContPad {
    constexpr int button = 0x0; using button_t = u16;
    constexpr int stick_x = 0x2; using stick_x_t = u8;
    constexpr int stick_y = 0x3; using stick_y_t = u8;
    constexpr int err_no = 0x4; using err_no_t = u8;
} // namespace OSContPad

// Partial view of a libultra thread (next, priority, queue); only next, priority, queue are named.
namespace OSThread {
    constexpr int next = 0x0; using next_t = s32;
    constexpr int priority = 0x4; using priority_t = s32;
    constexpr int queue = 0x8; using queue_t = u32;
} // namespace OSThread

// Partial view of Controller Pak file state (file size, game code, company code); only file_size, game_code, company_code, word_4_u, byte_a are named.
namespace OSPfsState {
    constexpr int file_size = 0x0; using file_size_t = s32;
    constexpr int game_code = 0x4; using game_code_t = s32;
    constexpr int company_code = 0x8; using company_code_t = u16;
    constexpr int word_4_u = 0x4; using word_4_u_t = u16;
    constexpr int byte_a = 0xA; using byte_a_t = u8;
} // namespace OSPfsState

// Partial view of a libultra audio voice; only pvoice, unity_pitch are named.
namespace ALVoice {
    constexpr int pvoice = 0x8; using pvoice_t = s32;
    constexpr int unity_pitch = 0x1A; using unity_pitch_t = u16;
} // namespace ALVoice

// Partial view of a libultra physical voice; only offset, offset_u are named.
namespace ALPVoice {
    constexpr int offset = 0x16; using offset_t = s16;
    constexpr int offset_u = 0x16; using offset_u_t = u16;
} // namespace ALPVoice

// libultra audio: player node (next, handler, client data, sample time).
namespace ALPlayer {
    constexpr int next = 0x0; using next_t = s32;
    constexpr int handler = 0x4; using handler_t = s32;
    constexpr int client_data = 0x8; using client_data_t = s32;
    constexpr int client_data_u = 0x8; using client_data_u_t = u32;
    constexpr int sample_time = 0x10; using sample_time_t = s32;
} // namespace ALPlayer

// RGBA tint, one byte per channel.
namespace TintRgba8 {
    constexpr int r = 0x0; using r_t = s8;
    constexpr int g = 0x1; using g_t = s8;
    constexpr int b = 0x2; using b_t = s8;
    constexpr int a = 0x3; using a_t = s8;
} // namespace TintRgba8

// Four-byte rumble table entry (b0 .. b3).
namespace RumbleEntry {
    constexpr int b0 = 0x0; using b0_t = s8;
    constexpr int b1 = 0x1; using b1_t = s8;
    constexpr int b2 = 0x2; using b2_t = s8;
    constexpr int b3 = 0x3; using b3_t = s8;
} // namespace RumbleEntry

// Partial view of a wall slot record (three words); only w30, w34, w38 are named.
namespace WallSlotTriad {
    constexpr int w30 = 0x30; using w30_t = s32;
    constexpr int w34 = 0x34; using w34_t = s32;
    constexpr int w38 = 0x38; using w38_t = s32;
} // namespace WallSlotTriad

// Option-row choice state (count, current, maximum value).
namespace OptionRowChoice {
    constexpr int count = 0x2; using count_t = u16;
    constexpr int current = 0x3; using current_t = u8;
    constexpr int word_4 = 0x4; using word_4_t = s16;
    constexpr int max_val = 0x5; using max_val_t = u8;
} // namespace OptionRowChoice

// Hand pose index with an unsigned overlay.
namespace HandPoseState {
    constexpr int index = 0x2; using index_t = s16;
    constexpr int index_u = 0x2; using index_u_t = u16;
} // namespace HandPoseState

// Partial view of a card / audience record; only flags_e, costume_1e, entrant_20, venue_class, audience, word_2, ... are named.
namespace CardAudienceRec {
    constexpr int flags_e = 0xE; using flags_e_t = u8;
    constexpr int costume_1e = 0x1E; using costume_1e_t = s8;
    constexpr int entrant_20 = 0x20; using entrant_20_t = u16;
    constexpr int venue_class = 0x2C; using venue_class_t = u8;
    constexpr int audience = 0x30; using audience_t = u16;
    constexpr int word_2 = 0x2; using word_2_t = s16;
    constexpr int costume_1e_u = 0x1E; using costume_1e_u_t = u8;
    constexpr int flags_e_s = 0xE; using flags_e_s_t = s8;
} // namespace CardAudienceRec

// Result record (three bytes and a word).
namespace ResultRecord {
    constexpr int b0 = 0x0; using b0_t = s8;
    constexpr int b1 = 0x1; using b1_t = s8;
    constexpr int b2 = 0x2; using b2_t = s8;
    constexpr int word_4 = 0x4; using word_4_t = s16;
} // namespace ResultRecord

// Partial view of a move slot record; only b1, b2, flags are named.
namespace MoveSlotRec {
    constexpr int b1 = 0x1; using b1_t = s8;
    constexpr int b2 = 0x2; using b2_t = s8;
    constexpr int flags = 0x4; using flags_t = s32;
} // namespace MoveSlotRec

// Partial view of a widget style (points, count); only points, count, word_20 are named.
namespace WidgetStyle {
    constexpr int points = 0x4; using points_t = u32;
    constexpr int count = 0x8; using count_t = u16;
    constexpr int word_20 = 0x20; using word_20_t = u16;
} // namespace WidgetStyle

// Four packed colours (c0 .. c3).
namespace RgbaQuad {
    constexpr int c0 = 0x0; using c0_t = s32;
    constexpr int c1 = 0x4; using c1_t = s32;
    constexpr int c2 = 0x8; using c2_t = s32;
    constexpr int c3 = 0xC; using c3_t = s32;
} // namespace RgbaQuad

// Partial view of the preset-name bytes of the save image; only b2c, b2d, b2e are named.
namespace PresetNames3 {
    constexpr int b2c = 0x2C; using b2c_t = u8;
    constexpr int b2d = 0x2D; using b2d_t = u8;
    constexpr int b2e = 0x2E; using b2e_t = u8;
} // namespace PresetNames3

// Three packed option bytes of the save image.
namespace SaveOptions3 {
    constexpr int b0 = 0x0; using b0_t = u8;
    constexpr int b1 = 0x1; using b1_t = s8;
    constexpr int b2 = 0x2; using b2_t = s8;
} // namespace SaveOptions3

// Scene cast entry (id, flags).
namespace SceneCastEntry {
    constexpr int id = 0x2; using id_t = u16;
    constexpr int flags = 0x4; using flags_t = u8;
} // namespace SceneCastEntry

// Partial view of an effect segment; only b12, b13 are named.
namespace EffectSegment {
    constexpr int b12 = 0x12; using b12_t = u8;
    constexpr int b13 = 0x13; using b13_t = u8;
} // namespace EffectSegment

// Partial view of a preview detail record; only b4, b12, b13 are named.
namespace PreviewDetail {
    constexpr int b4 = 0x4; using b4_t = u8;
    constexpr int b12 = 0x12; using b12_t = u8;
    constexpr int b13 = 0x13; using b13_t = u8;
} // namespace PreviewDetail

// Sound driver command (opcode, argument).
namespace SoundCmd {
    constexpr int opcode = 0x0; using opcode_t = u8;
    constexpr int opcode_s = 0x0; using opcode_s_t = s8;
    constexpr int arg = 0x4; using arg_t = s32;
} // namespace SoundCmd

// Partial view of a timer list node (next, delay, period); only next, delay, period are named.
namespace TimerNode {
    constexpr int next = 0x0; using next_t = u32;
    constexpr int delay = 0x10; using delay_t = s32;
    constexpr int period = 0x14; using period_t = s32;
} // namespace TimerNode

// Partial view of a story node (flag, retry byte, value code); only flag_c, retry_byte, value_code, word_10 are named.
namespace StoryNodeFlags {
    constexpr int flag_c = 0xC; using flag_c_t = u8;
    constexpr int retry_byte = 0xF; using retry_byte_t = u8;
    constexpr int value_code = 0xA; using value_code_t = u8;
    constexpr int word_10 = 0x10; using word_10_t = u16;
} // namespace StoryNodeFlags

// Partial view of a low-pass filter record; only w2, w18, w2c, w28 are named.
namespace LpFilterRec {
    constexpr int w2 = 0x2; using w2_t = s16;
    constexpr int w18 = 0x18; using w18_t = s16;
    constexpr int w2c = 0x2C; using w2c_t = s32;
    constexpr int w28 = 0x28; using w28_t = s32;
} // namespace LpFilterRec

// Partial view of a scene node (its x, y, z position); only x, y, z are named.
namespace SceneNodePos {
    constexpr int x = 0x18; using x_t = f32;
    constexpr int y = 0x1C; using y_t = f32;
    constexpr int z = 0x20; using z_t = f32;
} // namespace SceneNodePos

// Partial view of the last move bytes of a superstar's move data; only m0, m1, m2 are named.
namespace SuperstarMovesTail {
    constexpr int m0 = 0xFE; using m0_t = u16;
    constexpr int m1 = 0x100; using m1_t = u16;
    constexpr int m2 = 0x102; using m2_t = u16;
} // namespace SuperstarMovesTail

// Partial view of an intro entry; only w4, w8 are named.
namespace IntroEntryRec {
    constexpr int w4 = 0x4; using w4_t = u16;
    constexpr int w8 = 0x8; using w8_t = s16;
} // namespace IntroEntryRec

// Menu screen record header (cursor, rows).
namespace ScreenRecord {
    constexpr int cursor = 0xA; using cursor_t = u16;
    constexpr int rows = 0x14; using rows_t = u32;
    constexpr int field_4 = 0x4; using field_4_t = s16;
    constexpr int field_4_u = 0x4; using field_4_u_t = u16;
    constexpr int cursor_s = 0xA; using cursor_s_t = s16;
} // namespace ScreenRecord

// Partial view of a character-pair record; only c0, c1, c1_s, w1_u16, b13_s, b17_u are named.
namespace CharPair {
    constexpr int c0 = 0x0; using c0_t = u8;
    constexpr int c1 = 0x1; using c1_t = u8;
    constexpr int c1_s = 0x1; using c1_s_t = s8;
    constexpr int w1_u16 = 0x1; using w1_u16_t = u16;
    constexpr int b13_s = 0x13; using b13_s_t = s8;
    constexpr int b17_u = 0x17; using b17_u_t = u8;
} // namespace CharPair

// Partial view of a head-to-head standings group (group id, points, losses); only group_id, points, losses are named.
namespace HeadToHeadGroup {
    constexpr int group_id = 0x0; using group_id_t = s32;
    constexpr int points = 0x8; using points_t = s32;
    constexpr int losses = 0xC; using losses_t = s32;
} // namespace HeadToHeadGroup

// Partial view of a widget's palette-cycle state; only w4, w1c are named.
namespace WidgetPaletteCycle {
    constexpr int w4 = 0x4; using w4_t = u16;
    constexpr int w1c = 0x1C; using w1c_t = u16;
} // namespace WidgetPaletteCycle

// Partial view of a match record being initialised; only b1, w2 are named.
namespace MatchRecordInit {
    constexpr int b1 = 0x1; using b1_t = s8;
    constexpr int w2 = 0x2; using w2_t = s16;
} // namespace MatchRecordInit

// Partial view of a story match role; only b8, b9 are named.
namespace StoryMatchRole {
    constexpr int b8 = 0x8; using b8_t = u8;
    constexpr int b9 = 0x9; using b9_t = u8;
} // namespace StoryMatchRole

// Animation effect sprite (three words).
namespace AnimEffectSprite {
    constexpr int w0 = 0x0; using w0_t = s32;
    constexpr int w4 = 0x4; using w4_t = s32;
    constexpr int w8 = 0x8; using w8_t = u16;
} // namespace AnimEffectSprite

// Partial view of a wave data record; only w28, w2c are named.
namespace WaveDataRec {
    constexpr int w28 = 0x28; using w28_t = s32;
    constexpr int w2c = 0x2C; using w2c_t = s32;
} // namespace WaveDataRec

// Partial view of a ladder quad; only f18, f20 are named.
namespace LadderQuad {
    constexpr int f18 = 0x18; using f18_t = f32;
    constexpr int f20 = 0x20; using f20_t = f32;
} // namespace LadderQuad

// Partial view of a crowd row record; only b2, w14 are named.
namespace CrowdRowRec {
    constexpr int b2 = 0x2; using b2_t = s8;
    constexpr int w14 = 0x14; using w14_t = s32;
} // namespace CrowdRowRec

// Partial view of the graphics init record; only w2f30, w2f34, w2f38 are named.
namespace GfxInitRec {
    constexpr int w2f30 = 0x2F30; using w2f30_t = s32;
    constexpr int w2f34 = 0x2F34; using w2f34_t = s32;
    constexpr int w2f38 = 0x2F38; using w2f38_t = s16;
} // namespace GfxInitRec

// Partial view of the move page state (pending slot and move); only pending_slot, pending_move are named.
namespace MovePageHeader {
    constexpr int pending_slot = 0x4B8; using pending_slot_t = s16;
    constexpr int pending_move = 0x4BA; using pending_move_t = s16;
} // namespace MovePageHeader

// Partial view of a Controller Pak ID header; only w1c, w1e, word_18 are named.
namespace PfsIdHeader {
    constexpr int w1c = 0x1C; using w1c_t = u16;
    constexpr int w1e = 0x1E; using w1e_t = u16;
    constexpr int word_18 = 0x18; using word_18_t = u16;
} // namespace PfsIdHeader

// Partial view of the save image tail (including money); only b6b83, money are named.
namespace SaveImageTail {
    constexpr int b6b83 = 0x6B83; using b6b83_t = u8;
    constexpr int money = 0x6B84; using money_t = s32;
} // namespace SaveImageTail

// Partial view of a tally result record; only b2, b16 are named.
namespace TallyResultRec {
    constexpr int b2 = 0x2; using b2_t = s8;
    constexpr int b16 = 0x16; using b16_t = s8;
} // namespace TallyResultRec

// Display-list vertex: position, flag, texture coordinates and RGBA.
namespace Vtx {
    constexpr int x = 0x0; using x_t = s16;
    constexpr int y = 0x2; using y_t = s16;
    constexpr int z = 0x4; using z_t = s16;
    constexpr int flag = 0x6; using flag_t = u16;
    constexpr int s = 0x8; using s_t = s16;
    constexpr int t = 0xA; using t_t = s16;
    constexpr int r = 0xC; using r_t = s8;
    constexpr int g = 0xD; using g_t = s8;
    constexpr int b = 0xE; using b_t = s8;
    constexpr int a = 0xF; using a_t = s8;
} // namespace Vtx

// Partial view of a sound bank; only sound_array is named.
namespace SoundBank {
    constexpr int sound_array = 0x10; using sound_array_t = s32;
} // namespace SoundBank

// Partial view of a data table header; only count_byte is named.
namespace DataTableHeader {
    constexpr int count_byte = 0x8; using count_byte_t = u8;
} // namespace DataTableHeader

// Three entrance phase values.
namespace EntrancePhaseTriad {
    constexpr int p0 = 0x0; using p0_t = s32;
    constexpr int p1 = 0x4; using p1_t = s32;
    constexpr int p2 = 0x8; using p2_t = s32;
} // namespace EntrancePhaseTriad

// Partial view of a ground placement record (x, z); only x, z are named.
namespace GroundPlaceRec {
    constexpr int x = 0x54; using x_t = f32;
    constexpr int z = 0x5C; using z_t = f32;
} // namespace GroundPlaceRec

// Partial view of a move sub-category record; only b1, b22 are named.
namespace MoveSubcatRec {
    constexpr int b1 = 0x1; using b1_t = u8;
    constexpr int b22 = 0x22; using b22_t = u8;
} // namespace MoveSubcatRec

// Partial view of an audio filter node (unsigned handler / set-param overlays); only handler_u, set_param_u are named.
namespace ALFilterNode {
    constexpr int handler_u = 0x4; using handler_u_t = u32;
    constexpr int set_param_u = 0x8; using set_param_u_t = u32;
} // namespace ALFilterNode

// Partial view of an intro logo entry; only b1, w2 are named.
namespace IntroLogoEntry {
    constexpr int b1 = 0x1; using b1_t = s8;
    constexpr int w2 = 0x2; using w2_t = u16;
} // namespace IntroLogoEntry

// Partial view of a scene fade command; only b1, w2 are named.
namespace SceneFadeCmd {
    constexpr int b1 = 0x1; using b1_t = u8;
    constexpr int w2 = 0x2; using w2_t = u16;
} // namespace SceneFadeCmd

// Partial view of a caption piece; only w8, wa, wc, w10 are named.
namespace CaptionPiece {
    constexpr int w8 = 0x8; using w8_t = s16;
    constexpr int wa = 0xA; using wa_t = s16;
    constexpr int wc = 0xC; using wc_t = s16;
    constexpr int w10 = 0x10; using w10_t = s16;
} // namespace CaptionPiece

// Partial view of a slot result record; only b3, b17 are named.
namespace SlotResultRec {
    constexpr int b3 = 0x3; using b3_t = s8;
    constexpr int b17 = 0x17; using b17_t = s8;
} // namespace SlotResultRec

// Partial view of an object shape record; only b0, b3 are named.
namespace ObjectShapeRec {
    constexpr int b0 = 0x0; using b0_t = s8;
    constexpr int b3 = 0x3; using b3_t = s8;
} // namespace ObjectShapeRec

// Partial view of a slot entry of menu screen 39; only b1, w6, w6_u are named.
namespace Screen39Slot {
    constexpr int b1 = 0x1; using b1_t = s8;
    constexpr int w6 = 0x6; using w6_t = s16;
    constexpr int w6_u = 0x6; using w6_u_t = u16;
} // namespace Screen39Slot

// Partial view of a parameter group record; only w4, w6 are named.
namespace ParamGroupRec {
    constexpr int w4 = 0x4; using w4_t = u16;
    constexpr int w6 = 0x6; using w6_t = u16;
} // namespace ParamGroupRec

// Partial view of an intro men record; only w10, w12 are named.
namespace IntroMenRec {
    constexpr int w10 = 0x10; using w10_t = u16;
    constexpr int w12 = 0x12; using w12_t = u16;
} // namespace IntroMenRec

// Partial view of a belt model record; only tex_ptr is named.
namespace BeltModelRec {
    constexpr int tex_ptr = 0x14; using tex_ptr_t = u32;
} // namespace BeltModelRec

// Partial view of a HUD picture info record; only data_ptr is named.
namespace HudPicInfo {
    constexpr int data_ptr = 0x8; using data_ptr_t = u32;
} // namespace HudPicInfo

// Word pair with an unsigned overlay of the second word.
namespace PairWord {
    constexpr int first = 0x0; using first_t = s32;
    constexpr int second = 0x4; using second_t = s32;
    constexpr int second_u = 0x4; using second_u_t = u32;
} // namespace PairWord

// Partial view of an AI plan entry; only w2, w2_u, w4, b5 are named.
namespace AiPlanEntry {
    constexpr int w2 = 0x2; using w2_t = s16;
    constexpr int w2_u = 0x2; using w2_u_t = u16;
    constexpr int w4 = 0x4; using w4_t = u16;
    constexpr int b5 = 0x5; using b5_t = u8;
} // namespace AiPlanEntry

// Partial view of the move list block (section offsets); only sec0, see4, s1928, s194c, s1b20, s1b68, ... are named.
namespace MoveListRec {
    constexpr int sec0 = 0xEC0; using sec0_t = s32;
    constexpr int see4 = 0xEE4; using see4_t = s32;
    constexpr int s1928 = 0x1928; using s1928_t = s32;
    constexpr int s194c = 0x194C; using s194c_t = s32;
    constexpr int s1b20 = 0x1B20; using s1b20_t = s32;
    constexpr int s1b68 = 0x1B68; using s1b68_t = s32;
    constexpr int s1bb0 = 0x1BB0; using s1bb0_t = s32;
    constexpr int s1bf8 = 0x1BF8; using s1bf8_t = s32;
    constexpr int s1cd0 = 0x1CD0; using s1cd0_t = s32;
    constexpr int s2444 = 0x2444; using s2444_t = s32;
    constexpr int s2738 = 0x2738; using s2738_t = s32;
} // namespace MoveListRec

// Partial view of a contact list record; only dist is named.
namespace ContactListRec {
    constexpr int dist = 0x8; using dist_t = f32;
} // namespace ContactListRec

// Partial view of a Controller Pak directory entry; only b6, b7 are named.
namespace PfsDirEntry {
    constexpr int b6 = 0x6; using b6_t = u8;
    constexpr int b7 = 0x7; using b7_t = u8;
} // namespace PfsDirEntry

// Partial view of a title's save bytes; only b4, b5 are named.
namespace TitleSaveBytes {
    constexpr int b4 = 0x4; using b4_t = u8;
    constexpr int b5 = 0x5; using b5_t = u8;
} // namespace TitleSaveBytes

// Partial view of an effect particle record; only w0, we are named.
namespace EffectParticleRec {
    constexpr int w0 = 0x0; using w0_t = s16;
    constexpr int we = 0xE; using we_t = s32;
} // namespace EffectParticleRec

// Partial view of a part-choice apply record; only b1, b2 are named.
namespace PartChoiceApplyRec {
    constexpr int b1 = 0x1; using b1_t = s8;
    constexpr int b2 = 0x2; using b2_t = u8;
} // namespace PartChoiceApplyRec

// Partial view of a stable rename record; only we, w18 are named.
namespace StableRenameRec {
    constexpr int we = 0xE; using we_t = u16;
    constexpr int w18 = 0x18; using w18_t = s32;
} // namespace StableRenameRec

// Partial view of a move slot cursor; only b9, ba are named.
namespace MoveSlotCursor {
    constexpr int b9 = 0x9; using b9_t = u8;
    constexpr int ba = 0xA; using ba_t = u8;
} // namespace MoveSlotCursor

// Partial view of a level metric record; only f50, w54, f58, f60, f6c, w4 are named.
namespace LevelMetricRec {
    constexpr int f50 = 0x50; using f50_t = f32;
    constexpr int w54 = 0x54; using w54_t = s16;
    constexpr int f58 = 0x58; using f58_t = f32;
    constexpr int f60 = 0x60; using f60_t = f32;
    constexpr int f6c = 0x6C; using f6c_t = f32;
    constexpr int w4 = 0x4; using w4_t = s16;
} // namespace LevelMetricRec

// Partial view of a part entry; only b4, b4_u, byte_64 are named.
namespace PartEntryByte {
    constexpr int b4 = 0x4; using b4_t = s8;
    constexpr int b4_u = 0x4; using b4_u_t = u8;
    constexpr int byte_64 = 0x64; using byte_64_t = u8;
} // namespace PartEntryByte

// Partial view of a scene text record; only w2 is named.
namespace SceneTextRec {
    constexpr int w2 = 0x2; using w2_t = u16;
} // namespace SceneTextRec

// Partial view of a grapple offset record; only w10 is named.
namespace GrappleOffsetRec {
    constexpr int w10 = 0x10; using w10_t = s32;
} // namespace GrappleOffsetRec

// Partial view of an intro picture's dimensions; only wa is named.
namespace IntroPicDim {
    constexpr int wa = 0xA; using wa_t = u16;
} // namespace IntroPicDim

// Partial view of the Game Boy pak header; only b1f, byte_20, byte_30 are named.
namespace GbPakHeader {
    constexpr int b1f = 0x1F; using b1f_t = u8;
    constexpr int byte_20 = 0x20; using byte_20_t = u8;
    constexpr int byte_30 = 0x30; using byte_30_t = s8;
} // namespace GbPakHeader

// Partial view of a Controller Pak cache header; only b100, b100_s are named.
namespace PfsCacheHeader {
    constexpr int b100 = 0x100; using b100_t = u8;
    constexpr int b100_s = 0x100; using b100_s_t = s8;
} // namespace PfsCacheHeader

// Partial view of an effect timer record; only b2 is named.
namespace EffectTimerRec {
    constexpr int b2 = 0x2; using b2_t = s8;
} // namespace EffectTimerRec

// Partial view of a bracket point record; only w2 is named.
namespace BracketPointRec {
    constexpr int w2 = 0x2; using w2_t = s16;
} // namespace BracketPointRec

// Partial view of an offered-page record; only w24 is named.
namespace OfferedPageRec {
    constexpr int w24 = 0x24; using w24_t = u16;
} // namespace OfferedPageRec

// Match clock stored as hi / lo 16-bit halves.
namespace MatchClockRec {
    constexpr int hi = 0x0; using hi_t = s16;
    constexpr int lo = 0x2; using lo_t = s16;
} // namespace MatchClockRec

// Partial view of a wall record (its next link as an unsigned word); only next_u is named.
namespace WallLinkRec {
    constexpr int next_u = 0x2C; using next_u_t = u32;
} // namespace WallLinkRec

// Partial view of a control history record; only w36 is named.
namespace ControlHistRec {
    constexpr int w36 = 0x36; using w36_t = u16;
} // namespace ControlHistRec

// Partial view of a bit cursor; only w6 is named.
namespace BitCursorRec {
    constexpr int w6 = 0x6; using w6_t = s16;
} // namespace BitCursorRec

// Partial view of a sound song record; only w18, w20 are named.
namespace SoundSongRec {
    constexpr int w18 = 0x18; using w18_t = u32;
    constexpr int w20 = 0x20; using w20_t = s32;
} // namespace SoundSongRec

// Partial view of a flash validity record; only w10 is named.
namespace FlashValidRec {
    constexpr int w10 = 0x10; using w10_t = s32;
} // namespace FlashValidRec

// Partial view of a story championship record; only id is named.
namespace StoryChampRec {
    constexpr int id = 0x2; using id_t = u16;
} // namespace StoryChampRec

} // namespace field
} // namespace nm
