#pragma once
// nm_groups_ui.h -- Authentic WWF No Mercy native "Roster Groups" organizer UI.
// Opened natively from Commissioner -> Roster Groups (Screen 4).
// Renders inside No Mercy's live 3D locker room using career_ui::Canvas (0x4477 ROM font, 64x64 CI4 portraits).

#include <cstdint>

namespace career_ui {
struct Canvas;
void groups_ui_collect(Canvas& out);
}  // namespace career_ui

namespace native {

void groups_ui_open(bool open);
bool groups_ui_is_open();
void groups_ui_frame(bool in_menus_ready);
bool groups_ui_process_input(const uint16_t* raw_pads, const uint16_t* edge_pads, bool in_menus_ready);

}  // namespace native
