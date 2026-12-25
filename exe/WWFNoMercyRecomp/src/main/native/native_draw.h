// native_draw.h -- shared declarations for the native arcade overlay renderer (native_draw.cpp).
#pragma once

#include <cstdint>
#include "recomp.h"

namespace native {

// A frame of overlay drawing begun; the menu's frame drawn.
void draw_begin();
void draw_menu_frame();
// Text: by column and row (draw_text, centred with draw_text_center), the game's own text from a guest string
// (draw_gtext_guest), or at a pixel position and size (draw_ptext). Colours are 32-bit RGBA.
void draw_text(int col, int row, uint32_t rgba, const char* s);
void draw_text_center(int row, uint32_t rgba, const char* s);
void draw_gtext_guest(uint32_t str_addr, uint32_t style, int cx, int y, uint32_t rgba);
void draw_ptext(const char* s, int x, int y, int size, uint32_t rgba);
// Shapes: a filled area, a box in text cells, a rectangle, and a frame t thick.
void draw_fill(int x, int y, int w, int h, uint32_t rgba);
void draw_box(int col, int row, int w, int h, uint32_t rgba);
void draw_rect(int x, int y, int w, int h, uint32_t rgba);
void draw_frame(int x, int y, int w, int h, int t, uint32_t rgba);
// The renderer's hooks into the game's frame: the guest text service, the flush for a task, the big display
// list's begin / end / done, a frame's beginning and a scene's end.
void draw_gtext_service(void);
void draw_flush(uint32_t task);
void dl_big_begin();
void dl_big_end();
void dl_big_done();
void draw_frame_begin(uint32_t picture);
void draw_scene_end(uint32_t gfxp);

}  // namespace native

// Registers this file's exports with the runtime (the calls the mod imports).
void arcade_draw_register_exports();
