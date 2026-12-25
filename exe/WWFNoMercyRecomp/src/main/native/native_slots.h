// native_slots.h -- shared declarations for the native per-slot match model (native_slots.cpp).
#pragma once

#include <cstdint>
#include "recomp.h"

namespace native {

// The per-slot match model: its hooks (records, memory, set-up, after, step, CPU, HUD), slots added (n ids and
// looks), and its counts.
void slots_on_records(void);
void slots_on_memory(void);
void slots_setup_direct(void);
void slots_after_direct(void);
void slots_step_direct(void);
void slots_cpu_direct(int32_t s);
void slots_hud_direct(void);
int slots_is_live();
int slots_add_at_direct(int base, int n, const uint16_t* ids, const uint8_t* looks, int rule, int wait, int job);
int slots_add_direct(int n, const uint16_t* ids, const uint8_t* looks, int rule, int wait);
void slots_qa_direct(uint32_t q);
int slots_count();
int slots_competitors();
int slots_is_extra(int s);
int slots_steps();

// Direct C++ entry points into native_lumberjack.cpp and native_teams_rt.cpp:
void lumberjack_menu_set_direct(int count, int pick, int variant);
void lumberjack_arm_direct(int on);
int lumberjack_armed_direct();
int lumberjack_select_picks_direct();
int lumberjack_competitors_direct();
void lumberjack_finalize_pre_direct();
void lumberjack_finalize_post_direct();
int lumberjack_on_records_direct(void);
void lumberjack_setup_direct(void);
void lumberjack_after_direct(void);
void lumberjack_area_change_direct(int ring);
void lumberjack_lead_in_direct(void);
void lumberjack_step_direct(void);
void lumberjack_cpu_direct(int32_t s);
void lumberjack_arm_qa_direct(int n);
void lumberjack_arm_custom_direct(int n, const uint16_t* ids, const uint8_t* looks);
void lumberjack_qa_pad_direct(uint32_t pad);
void lumberjack_qa_direct(uint32_t q);
uint32_t lumberjack_qa_word_direct(void);
void lumberjack_qa2_direct(uint32_t q);

// native_teams_rt.cpp: teams and Survivor (arming, the select and rules hooks, the match's set-up / step / CPU /
// HUD), the apron audit, and their QA entries.
int teams_on_records_direct(void);
int teams_armed_direct();
int teams_live_direct();
void sv_panel_args_direct(uint32_t area);
void sv_panel_args_host(uint32_t out_args[8]);
void survivor_arm_direct(int on);
void survivor_menu_set_direct(int size, int pick);
int survivor_armed_direct();
int survivor_select_picks_direct();
void survivor_select_step_direct(int on_select, int32_t scr);
void survivor_rules_load_pre_direct(int32_t e, uint32_t dst);
void survivor_rules_load_post_direct();
void survivor_rules_apply_pre_direct(int32_t apply);
void survivor_rules_apply_post_direct();
void survivor_finalize_pre_direct();
void survivor_finalize_post_direct();
void teams_cpu_pre_direct(int32_t s);
void teams_dodge_direct(int32_t s, int from_hook);
void teams_dodge_watch_direct(int32_t s);
void teams_taunt_note_direct(int32_t s);
void teams_taunt_measure_direct(void);
void apron_audit_cpu_direct(int32_t s);
void apron_audit_step_direct(void);
void teams_zone_reset_direct(void);
void teams_setup_direct(int slots);
void teams_after_direct(void);
void teams_area_change_direct(void);
void teams_step_direct(void);
void teams_cpu_direct(int32_t s);
int teams_hud_direct(void);
int teams_arm_direct(int n, int elim, const uint16_t* ids, const uint8_t* looks);
int teams_qa_on_direct();
void teams_qa_direct(uint32_t q);
void teams_qa_more_direct(uint32_t q);
void teams_qa_pad_direct(uint32_t pad);
void apron_audit_pad_direct(uint32_t pad, int q);
void apron_audit_qa_direct(uint32_t q);

// Focus-cycling setting for 5+ wrestler matches (0 = cycle all opponents, 1 = nearest 4 only).
void teams_set_focus_nearest_4(int on);
bool teams_focus_nearest_4_enabled();

}  // namespace native

// Registers this file's exports with the runtime (the calls the mod imports).
void arcade_slots_register_exports();
