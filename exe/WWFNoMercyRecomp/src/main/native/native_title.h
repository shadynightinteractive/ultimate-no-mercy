// native_title.h -- the title's Start without the Rumble Pak notice (native_title.cpp). rumblenote 2026-12-01.
#pragma once
#include "lift_call.h"

namespace native {
// The title's own confirm, bracketed by menus_confirm_item (native_menus.cpp) around the game's confirm of a stock row on
// the title (screen 0): title_confirm_begin() just before it, title_confirm_end() just after. Only inside the bracket does
// title_save_screen leave the notice out and keep the screen it led to. title_confirm_end() closes the bracket and gives
// that screen, once (-1 when the confirm asked for no notice); menus_confirm_item makes it the action's answer (v0), the
// way any menu action names the screen to go to.
void title_confirm_begin();
s32 title_confirm_end();
}  // namespace native
