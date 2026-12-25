// native_logic_menus.h -- shared declarations for native menu routing helpers, Custom Story list,
// overlay/menu-system services, match step pace, and CPU/sprite/preset hooks migrated from mod/src/logic.c.
#pragma once

#include <cstdint>
#include "recomp.h"

namespace native {

// Menu routing helpers: a change of screen, and an item chosen or confirmed.
void logic_menu_change(int next);
int logic_menu_choose(int screen, int item_index, int action);
int logic_menu_confirm(int screen, int index);
int logic_menu_choose_action(int screen, int action);

// The championship pages' rows and the Custom Story list (its rows, fade-in, open / close / back, a story opened,
// its frame).
void logic_tabs_without_belt();
void logic_champ_rumble_slot();
void logic_champ_survival_defs();
void logic_champ_custom_defs();
void logic_custom_label_lend();
int logic_custom_row_on();
void logic_list_rows(void);
void logic_list_fade_in();
void logic_list_close();
void logic_list_open(void);
void logic_list_open_from_single_play(void);
void logic_list_back(void);
void logic_custom_open(int i);
void logic_custom_frame(void);
void logic_champ_versus_defs();
int logic_champ_versus_on();
void logic_versus_links();

// Overlay and menu-system services.
void logic_overlay_loaded(void);
void logic_exh_rows_fix(void);
void logic_menus_share(int tell);
void logic_menus_frame(void);
void logic_demo_label_off();
void logic_unlock_everything();
int logic_story_card_waits();
void logic_story_card_skip(int16_t scr, int32_t step);

// The match step's pace, the story page, and the sprite and preset hooks.
void logic_match_step();
int logic_story_page();
void logic_qa_sprite_request(uint32_t id);
void logic_qa_sprite_draw(uint32_t req, int32_t alpha);
void logic_qa_press_start_second();
void logic_menu_sprites(void);
void logic_qa_preset_pre(int32_t e, uint32_t dst);
void logic_qa_preset_post();

// The CPU hooks (before and after, for a slot).
void logic_cpu_pre(int32_t slot);
void logic_cpu_post(void);
void logic_sv_plan0_done(void);

}  // namespace native

// Registers this file's exports with the runtime (the calls the mod imports).
void arcade_logic_menus_register_exports();
