// native_logic_settings.h -- shared declarations for native settings, roster service,
// and F2 operator menu migrated from mod/src/logic.c.
#pragma once

#include <cstdint>
#include "recomp.h"

namespace native {

// Settings and the roster service: the mode asked, the settings loaded / saved / set to factory, the arcade
// roster's options.
int logic_nm_mode();
int logic_nm_arcade();
int logic_rumble_ai_on();
int logic_rumble_chyna_on();
int logic_rumble_elim_mode();  // 0=End Match, 1=Spectate, 2=Take Over Next Entrant, 3=Continue
int logic_always_special_mode();
bool logic_always_special_applies(uint32_t wrestler_addr);
int logic_shop_enabled();
int logic_story_money_enabled();
void logic_load_settings();
void logic_save_settings();
void logic_factory_settings();
void logic_roster_opts_load();
int logic_arcade_roster_opt(int i);
void logic_arcade_roster_service(int on);

// The F2 operator menu: opened and closed, an action, a control being bound, and its frame.
void logic_menu_open();
void logic_menu_close();
void logic_menu_action(int act);
void logic_bind_begin(int dev, int row);
int logic_bind_pos(int row);
int logic_operator_menu_frame(uint32_t task);

}  // namespace native

// Registers this file's exports with the runtime (the calls the mod imports).
void arcade_logic_settings_register_exports();
