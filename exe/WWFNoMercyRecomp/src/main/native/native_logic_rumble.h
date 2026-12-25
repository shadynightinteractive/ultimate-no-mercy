// native_logic_rumble.h -- shared declarations for the native Royal Rumble manager,
// random draw engine, and NUMBER page extensions migrated from mod/src/logic.c.
#pragma once

#include <cstdint>
#include "recomp.h"

namespace native {

// Shared helpers: the random numbers, flight events, a label's text drawn or rendered into game memory.
uint32_t logic_rng();
void logic_flight_event(uint32_t code, uint32_t a, uint32_t b);
int logic_label_text_draw(uint32_t dst_rdram, uint32_t r);
int logic_label_text_render(uint32_t dst_rdram, const char* text);
int logic_label_text_render_host(uint8_t* dst, const char* text);

// The NUMBER page's extensions: its set-up, definitions, row updates, frame and confirm.
void logic_rules_preset_done();
void logic_rr_open(int rebuild);
void logic_menu_action_done(int32_t action);
void logic_number_setup();
void logic_number_page_defs();
void logic_number_setup_done();
void logic_row_update(uint32_t row);
void logic_row_update_done();
void logic_number_page_frame(int hold_limits);
void logic_number_confirm_done();

// The random draw: the Rumble's offer, and lumberjacks drawn or picked (n ids and looks filled).
void logic_rr_offer(uint16_t box);
int logic_draw_lumberjacks(uint16_t* ids, uint8_t* looks, int n, const uint16_t* not_these, int n_not);
int logic_picked_lumberjacks(uint16_t* ids, uint8_t* looks, int from, int n);
int logic_not_a_wrestler(uint16_t id);

// The Royal Rumble manager: its finalize and match set-up hooks, its frame, and its state (clock, interval,
// live, a slot absent, the player's slot).
void logic_rr_finalize_pre(void);
void logic_rr_finalize_post();
void logic_rr_match_setup(void);
void logic_full_power(int s);
void logic_rr_back_in();
int32_t logic_rr_co_call(uint32_t how, int32_t forced);
void logic_rr_frame(void);
void logic_rr_exit_cpu_pre(int32_t slot);
void logic_rr_exit_cpu_post(int32_t slot);
void logic_rr_on_eliminated(int32_t loser_slot, int32_t eliminator_slot);
void logic_rr_on_move_hit(int32_t attacker_slot, int32_t victim_slot, int32_t is_special);
int logic_rr_revenge_may_enter(int32_t slot);
int logic_rr_revenge_fighting(int32_t slot);
int32_t logic_rr_revenge_target(int32_t slot);
void logic_rumble_capture();
int32_t logic_rr_clock();
int logic_rr_interval();
int logic_rr_live();
int logic_rr_absent(int s);
int logic_rr_player_slot();
// Returns true on Royal Rumble Random when 1..3 human controllers are playing, writing their
// match slot indices (0..3) into `out_slots[0..out_count-1]` for human-only VS screen display.
bool rumble_random_vs_humans(int out_slots[4], int& out_count);
// Custom Story Royal Rumble late-entry / explicit player entry tracking (-1 = inactive / default slot 0).
void story_rumble_set_player_entry(int entry_idx, int active_player_slot);
// Configurable Royal Rumble elimination takeover queue (Mode 2: Take Over Next Entrant).
bool logic_rr_queue_takeover(int32_t eliminated_slot);
bool logic_rr_has_pending_takeover();
void logic_rr_clear_takeovers();

}  // namespace native

// Registers this file's exports with the runtime (the calls the mod imports).
void arcade_logic_rumble_register_exports();
