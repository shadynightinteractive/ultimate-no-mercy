// native_draw.cpp -- native arcade overlay display-list builder migrated from mod/src/draw.c.
//
// Builds F3DEX2 display lists in expansion RDRAM (0x807C4000-0x807F0FFF) for the operator menu,
// in-game overlay text/rectangles, and cached game-font lettering (func_80009F6C / func_8000A1BC),
// plus six-man big display list selection (dl_big_begin / dl_big_end / dl_big_done).
// Groups: display-list emit helpers and colour-combiner state, the built-in 8x8 font atlas, queued
// draw items and their emitters, the game display-list walker used to find the framebuffer width,
// mod-callable exports, and the native:: draw API.
#include <atomic>
#include <cstdint>
#include <cstring>

#include "librecomp/helpers.hpp"
#include "native_direct_call.h"
#include "nm_constants.h"
#include "nm_fields.h"
#include "nm_globals.h"
#include "nm_views.h"
#include "librecomp/overlays.hpp"
#include "lifted_overrides.h"
#include "native_draw.h"

namespace arcade_view {
void replace_frame(uint8_t* rdram, uint32_t head, uint32_t end);
}

namespace {

constexpr u32 GAME_RAM_TOP = nm::consts::Memory::kReadableEnd;
// True when the pointer lies inside the emulated game RAM window.
inline bool is_game_ptr(u32 p) { return p >= nm::consts::Memory::kRdramMin && p < GAME_RAM_TOP; }
// Strips the segment bits to get a physical RDRAM address.
inline u32 phys_addr(u32 a) { return a & nm::consts::Memory::kPhysicalMask; }

constexpr u32 DL_BASE          = 0x807E0000u;
constexpr u32 DL_BYTES         = 0x8000u;
constexpr u32 MENU_DL_BASE     = nm::addr::menu_dl_base;
constexpr u32 MENU_DL_BYTES    = 0xD000u;
constexpr u32 FONT_ADDR        = 0x807F0000u;
constexpr int FONT_W           = 128;
constexpr int FONT_H           = 48;

constexpr u32 NM_FRAME_DL_ROOM = 0x2EE0u;
constexpr u32 SIX_DLBUF_SIZE   = 0x15000u;

constexpr u32 GTEXT_EDGE       = 0x101018FFu;
constexpr u32 GTEXT_EDGE_RGB   = 0x10101800u;

// Press Start 2P by CodeMan38 (SIL Open Font License 1.1), rasterized 8x8, ASCII 0x20-0x7E.
constexpr u8 kArcadeFont[95][8] = {
    {0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00},  // ' '
    {0x38,0x38,0x38,0x30,0x30,0x00,0x30,0x00},  // '!'
    {0x6c,0x6c,0x6c,0x00,0x00,0x00,0x00,0x00},  // '"'
    {0x6c,0xfe,0x6c,0x6c,0x6c,0xfe,0x6c,0x00},  // '#'
    {0x10,0x7c,0xd0,0x7c,0x16,0xfc,0x10,0x00},  // '$'
    {0x62,0xa4,0xc8,0x10,0x26,0x4a,0x8c,0x00},  // '%'
    {0x70,0xd8,0xd8,0x70,0xda,0xcc,0x7e,0x00},  // '&'
    {0x30,0x30,0x30,0x00,0x00,0x00,0x00,0x00},  // '\''
    {0x0c,0x18,0x30,0x30,0x30,0x18,0x0c,0x00},  // '('
    {0x60,0x30,0x18,0x18,0x18,0x30,0x60,0x00},  // ')'
    {0x00,0x6c,0x38,0xfe,0x38,0x6c,0x00,0x00},  // '*'
    {0x00,0x18,0x18,0x7e,0x18,0x18,0x00,0x00},  // '+'
    {0x00,0x00,0x00,0x00,0x00,0x30,0x30,0x60},  // ','
    {0x00,0x00,0x00,0x7e,0x00,0x00,0x00,0x00},  // '-'
    {0x00,0x00,0x00,0x00,0x00,0x30,0x30,0x00},  // '.'
    {0x02,0x04,0x08,0x10,0x20,0x40,0x80,0x00},  // '/'
    {0x38,0x4c,0xc6,0xc6,0xc6,0x64,0x38,0x00},  // '0'
    {0x18,0x38,0x18,0x18,0x18,0x18,0x7e,0x00},  // '1'
    {0x7c,0xc6,0x0e,0x3c,0x78,0xe0,0xfe,0x00},  // '2'
    {0x7e,0x0c,0x18,0x3c,0x06,0xc6,0x7c,0x00},  // '3'
    {0x1c,0x3c,0x6c,0xcc,0xfe,0x0c,0x0c,0x00},  // '4'
    {0xfc,0xc0,0xfc,0x06,0x06,0xc6,0x7c,0x00},  // '5'
    {0x3c,0x60,0xc0,0xfc,0xc6,0xc6,0x7c,0x00},  // '6'
    {0xfe,0xc6,0x0c,0x18,0x30,0x30,0x30,0x00},  // '7'
    {0x78,0xc4,0xe4,0x78,0x9e,0x86,0x7c,0x00},  // '8'
    {0x7c,0xc6,0xc6,0x7e,0x06,0x0c,0x78,0x00},  // '9'
    {0x00,0x30,0x30,0x00,0x30,0x30,0x00,0x00},  // ':'
    {0x00,0x30,0x30,0x00,0x30,0x30,0x60,0x00},  // ';'
    {0x0c,0x18,0x30,0x60,0x30,0x18,0x0c,0x00},  // '<'
    {0x00,0x00,0xfe,0x00,0xfe,0x00,0x00,0x00},  // '='
    {0x60,0x30,0x18,0x0c,0x18,0x30,0x60,0x00},  // '>'
    {0x7c,0xfe,0xc6,0x0c,0x38,0x00,0x38,0x00},  // '?'
    {0x7c,0x82,0xba,0xaa,0xbe,0x80,0x7c,0x00},  // '@'
    {0x38,0x6c,0xc6,0xc6,0xfe,0xc6,0xc6,0x00},  // 'A'
    {0xfc,0xc6,0xc6,0xfc,0xc6,0xc6,0xfc,0x00},  // 'B'
    {0x3c,0x66,0xc0,0xc0,0xc0,0x66,0x3c,0x00},  // 'C'
    {0xf8,0xcc,0xc6,0xc6,0xc6,0xcc,0xf8,0x00},  // 'D'
    {0xfe,0xc0,0xc0,0xfc,0xc0,0xc0,0xfe,0x00},  // 'E'
    {0xfe,0xc0,0xc0,0xfc,0xc0,0xc0,0xc0,0x00},  // 'F'
    {0x3e,0x60,0xc0,0xce,0xc6,0x66,0x3e,0x00},  // 'G'
    {0xc6,0xc6,0xc6,0xfe,0xc6,0xc6,0xc6,0x00},  // 'H'
    {0x7e,0x18,0x18,0x18,0x18,0x18,0x7e,0x00},  // 'I'
    {0x06,0x06,0x06,0x06,0x06,0xc6,0x7c,0x00},  // 'J'
    {0xc6,0xcc,0xd8,0xf0,0xf8,0xdc,0xce,0x00},  // 'K'
    {0x60,0x60,0x60,0x60,0x60,0x60,0x7e,0x00},  // 'L'
    {0xc6,0xee,0xfe,0xd6,0xd6,0xc6,0xc6,0x00},  // 'M'
    {0xc6,0xe6,0xf6,0xde,0xce,0xc6,0xc6,0x00},  // 'N'
    {0x7c,0xc6,0xc6,0xc6,0xc6,0xc6,0x7c,0x00},  // 'O'
    {0xfc,0xc6,0xc6,0xc6,0xfc,0xc0,0xc0,0x00},  // 'P'
    {0x7c,0xc6,0xc6,0xc6,0xde,0xcc,0x7a,0x00},  // 'Q'
    {0xfc,0xc6,0xc6,0xce,0xf8,0xdc,0xce,0x00},  // 'R'
    {0x7c,0xc6,0xc0,0x7c,0x06,0xc6,0x7c,0x00},  // 'S'
    {0x7e,0x18,0x18,0x18,0x18,0x18,0x18,0x00},  // 'T'
    {0xc6,0xc6,0xc6,0xc6,0xc6,0xc6,0x7c,0x00},  // 'U'
    {0xc6,0xc6,0xc6,0xee,0x7c,0x38,0x10,0x00},  // 'V'
    {0xd6,0xd6,0xd6,0xd6,0xfe,0xee,0x44,0x00},  // 'W'
    {0xc6,0xc6,0x6c,0x38,0x6c,0xc6,0xc6,0x00},  // 'X'
    {0x66,0x66,0x66,0x3c,0x18,0x18,0x18,0x00},  // 'Y'
    {0xfe,0x0e,0x1c,0x38,0x70,0xe0,0xfe,0x00},  // 'Z'
    {0x3c,0x30,0x30,0x30,0x30,0x30,0x3c,0x00},  // '['
    {0x80,0x40,0x20,0x10,0x08,0x04,0x02,0x00},  // '\\'
    {0x78,0x18,0x18,0x18,0x18,0x18,0x78,0x00},  // ']'
    {0x38,0x6c,0x00,0x00,0x00,0x00,0x00,0x00},  // '^'
    {0x00,0x00,0x00,0x00,0x00,0x00,0x00,0xfe},  // '_'
    {0x10,0x08,0x00,0x00,0x00,0x00,0x00,0x00},  // '`'
    {0x00,0x00,0x7c,0x06,0x7e,0xc6,0x7e,0x00},  // 'a'
    {0xc0,0xc0,0xfc,0xc6,0xc6,0xc6,0x7c,0x00},  // 'b'
    {0x00,0x00,0x7e,0xc0,0xc0,0xc0,0x7e,0x00},  // 'c'
    {0x06,0x06,0x7e,0xc6,0xc6,0xc6,0x7e,0x00},  // 'd'
    {0x00,0x00,0x7c,0xc6,0xfe,0xc0,0x7c,0x00},  // 'e'
    {0x0e,0x18,0x7e,0x18,0x18,0x18,0x18,0x00},  // 'f'
    {0x00,0x00,0x7e,0xc6,0xc6,0x7e,0x06,0x7c},  // 'g'
    {0xc0,0xc0,0xfc,0xc6,0xc6,0xc6,0xc6,0x00},  // 'h'
    {0x18,0x00,0x38,0x18,0x18,0x18,0x7e,0x00},  // 'i'
    {0x0c,0x00,0x1c,0x0c,0x0c,0x0c,0x0c,0x78},  // 'j'
    {0xc0,0xc0,0xc6,0xcc,0xf8,0xcc,0xc6,0x00},  // 'k'
    {0x38,0x18,0x18,0x18,0x18,0x18,0x7e,0x00},  // 'l'
    {0x00,0x00,0xfc,0xb6,0xb6,0xb6,0xb6,0x00},  // 'm'
    {0x00,0x00,0xfc,0xc6,0xc6,0xc6,0xc6,0x00},  // 'n'
    {0x00,0x00,0x7c,0xc6,0xc6,0xc6,0x7c,0x00},  // 'o'
    {0x00,0x00,0xfc,0xc6,0xc6,0xfc,0xc0,0xc0},  // 'p'
    {0x00,0x00,0x7e,0xc6,0xc6,0x7e,0x06,0x06},  // 'q'
    {0x00,0x00,0x6e,0x70,0x60,0x60,0x60,0x00},  // 'r'
    {0x00,0x00,0x7c,0xc0,0x7c,0x06,0xfc,0x00},  // 's'
    {0x18,0x18,0x7e,0x18,0x18,0x18,0x18,0x00},  // 't'
    {0x00,0x00,0xc6,0xc6,0xc6,0xc6,0x7e,0x00},  // 'u'
    {0x00,0x00,0x66,0x66,0x66,0x3c,0x18,0x00},  // 'v'
    {0x00,0x00,0xd6,0xd6,0xd6,0xd6,0x6c,0x00},  // 'w'
    {0x00,0x00,0xc6,0x6c,0x38,0x6c,0xc6,0x00},  // 'x'
    {0x00,0x00,0xc6,0xc6,0xc6,0x7e,0x06,0x7c},  // 'y'
    {0x00,0x00,0xfe,0x1c,0x38,0x70,0xfe,0x00},  // 'z'
    {0x0c,0x18,0x18,0x30,0x18,0x18,0x0c,0x00},  // '{'
    {0x18,0x18,0x18,0x18,0x18,0x18,0x18,0x00},  // '|'
    {0x60,0x30,0x30,0x18,0x30,0x30,0x60,0x00},  // '}'
    {0x00,0x00,0x70,0xba,0x1c,0x00,0x00,0x00},  // '~'
};

enum ItemType : u8 { IT_TEXT, IT_BOX, IT_RECT, IT_IMAGE, IT_GTEXT, IT_PTEXT, IT_FILL };
constexpr int MAX_ITEMS = 192;
constexpr int MAX_CHARS = 64;
constexpr int MAX_GTEXT = 16;

struct Item {
    u8 type;
    u8 scale;
    s16 x, y, w, h;
    s16 img;
    u32 rgba;
    u32 str_addr;  // IT_GTEXT: guest N64 address (game caches by it)
    u32 style;
    char text[MAX_CHARS];
};

struct GText {
    std::atomic<u32> str_addr{0};
    u32 style = 0;
    std::atomic<u32> rec{0};
    std::atomic<u8> wanted{0};
    u8 idle = 0;
};

int g_assets_ready = 0;
int g_buf_index = 0;
u32 g_dl = 0;
u32 g_dl_start = 0;
u32 g_dl_limit = 0;
int g_fb_w = 480;
int g_fb_h = 240;
u32 g_cur_color = 0;
int g_cc_mode = 0;
int g_tex_loaded = -1;

int g_menu_frame = 0;
int g_menu_buf = 0;

Item g_items[MAX_ITEMS];
int g_n_items = 0;
Item g_shown[MAX_ITEMS];
int g_n_shown = 0;
u32 g_frame_fb = 0;

GText g_gt[MAX_GTEXT];

s32 g_dl_count_saved = -1;

// Appends one two-word display-list command, silently dropping it once the buffer limit is reached.
inline void emit_gfx(u32 a, u32 b) {
    if (g_dl < g_dl_limit) {
        const nm::view::GfxView cmd(g_dl);
        cmd.w0_u() = a;
        cmd.w1_u() = b;
        g_dl += nm::view::GfxView::kStride;
    }
}

// Builds the first word of a set-combine command from the cycle 1 and cycle 2 colour/alpha selectors.
constexpr u32 cc_w0(u32 a0, u32 c0, u32 Aa0, u32 Ac0, u32 a1, u32 c1) {
    return 0xFC000000u | ((a0 & 0xFu) << 20) | ((c0 & 0x1Fu) << 15) | ((Aa0 & 7u) << 12) |
           ((Ac0 & 7u) << 9) | ((a1 & 0xFu) << 5) | (c1 & 0x1Fu);
}

// Builds the second word of a set-combine command.
constexpr u32 cc_w1(u32 b0, u32 b1, u32 Aa1, u32 Ac1, u32 d0, u32 Ab0, u32 Ad0, u32 d1, u32 Ab1, u32 Ad1) {
    return ((b0 & 0xFu) << 28) | ((b1 & 0xFu) << 24) | ((Aa1 & 7u) << 21) | ((Ac1 & 7u) << 18) |
           ((d0 & 7u) << 15) | ((Ab0 & 7u) << 12) | ((Ad0 & 7u) << 9) | ((d1 & 7u) << 6) |
           ((Ab1 & 7u) << 3) | (Ad1 & 7u);
}

// Rasterises the built-in font into a 128x48 4-bit texture in expansion RAM (16 glyphs per row); glyph
// 95 is a solid block used for filled rectangles.
void build_assets() {
    const P<u8> font = nm::ptr<u8>(FONT_ADDR);
    for (u32 i = 0; i < static_cast<u32>(FONT_W * FONT_H / 2); i++) {
        font[static_cast<s32>(i)] = 0u;
    }
    for (int c = 0; c < 96; c++) {
        const int gx = (c % 16) * 8;
        const int gy = (c / 16) * 8;
        for (int y = 0; y < 8; y++) {
            const u8 bits = (c == 95) ? 0xFFu : kArcadeFont[c][y];
            for (int x = 0; x < 8; x++) {
                if ((bits & (0x80u >> x)) != 0u) {
                    const int px = gx + x;
                    const int py = gy + y;
                    const s32 off = static_cast<s32>(py * (FONT_W / 2) + px / 2);
                    const u8 cur = font[off];
                    font[off] = static_cast<u8>(cur | ((px & 1) ? 0x0Fu : 0xF0u));
                }
            }
        }
    }
    g_assets_ready = 1;
}

// Switches the combiner to "texture times primitive colour" unless it is already set.
void set_tex_mode() {
    if (g_cc_mode == 1) return;
    emit_gfx(0xE7000000u, 0u);
    emit_gfx(cc_w0(1, 3, 1, 3, 1, 3), cc_w1(8, 8, 1, 3, 7, 7, 7, 7, 7, 7));  // TEXEL0 * PRIM
    g_cc_mode = 1;
}

// Switches the combiner to the game-font blend between primitive and environment colour, and sets the
// edge colour as environment.
void set_gtext_mode() {
    if (g_cc_mode == 3) return;
    emit_gfx(0xE7000000u, 0u);
    emit_gfx(cc_w0(3, 1, 1, 3, 3, 1), cc_w1(5, 5, 1, 3, 5, 7, 7, 5, 7, 7));  // (PRIM - ENV) * TEXEL0 + ENV
    emit_gfx(nm::consts::Gbi::kSetEnvColor, GTEXT_EDGE);
    g_cc_mode = 3;
}

// Sets the primitive colour, skipping the command when it has not changed.
void set_color(u32 rgba) {
    if (rgba == g_cur_color) return;
    emit_gfx(0xFA000000u, rgba);
    g_cur_color = rgba;
}

// Loads the built-in font texture into the tile (once per display list).
void load_font() {
    if (g_tex_loaded == -2) return;
    emit_gfx(0xE7000000u, 0u);
    emit_gfx(0xFD000000u | (4u << 21) | (2u << 19), phys_addr(FONT_ADDR));
    emit_gfx(0xF5000000u | (4u << 21) | (2u << 19), 0x07080200u);
    emit_gfx(0xE6000000u, 0u);
    emit_gfx(0xF3000000u, (7u << 24) | (static_cast<u32>(FONT_W * FONT_H / 4 - 1) << 12) | 256u);
    emit_gfx(0xE7000000u, 0u);
    emit_gfx(0xF5000000u | (4u << 21) | (0u << 19) | (8u << 9), 0x00080200u);
    emit_gfx(0xF2000000u, (static_cast<u32>((FONT_W - 1) * 4) << 12) | static_cast<u32>((FONT_H - 1) * 4));
    g_tex_loaded = -2;
}

// Starts a fresh overlay display list in the other of the two ping-pong buffers and resets cached
// render state.
void dl_begin() {
    if (!g_assets_ready) build_assets();
    g_buf_index ^= 1;
    g_dl_start = DL_BASE + static_cast<u32>(g_buf_index) * DL_BYTES;
    g_dl = g_dl_start;
    g_dl_limit = g_dl_start + DL_BYTES - 64u;
    g_cur_color = 0u;
    g_cc_mode = 0;
    g_tex_loaded = -1;
}

// Emits the opening state: colour image (when a framebuffer is given), scissor to the framebuffer size
// and the other-mode setup.
void setup_state(u32 fb_addr) {
    emit_gfx(0xE7000000u, 0u);
    if (fb_addr != 0u) emit_gfx(0xFF100000u | static_cast<u32>(g_fb_w - 1), phys_addr(fb_addr));
    emit_gfx(0xED000000u, (static_cast<u32>(g_fb_w * 4) << 12) | static_cast<u32>(g_fb_h * 4));
    emit_gfx(0xEF000000u | 0x000CF0u, 0x00504A40u);
}

// Reserves the next queued draw item with default fields; returns null when the queue is full.
Item* add_item(u8 type) {
    if (g_n_items >= MAX_ITEMS) return nullptr;
    Item* it = &g_items[g_n_items++];
    it->type = type;
    it->scale = 1;
    it->x = it->y = it->w = it->h = 0;
    it->img = 0;
    it->rgba = 0u;
    it->str_addr = 0u;
    it->style = 0u;
    it->text[0] = '\0';
    return it;
}

// Copies a zero-terminated string out of game RAM into a host buffer of `cap` bytes.
void read_guest_str(u32 addr, char* out, int cap) {
    if (addr == 0u || cap <= 0) {
        if (cap > 0) out[0] = '\0';
        return;
    }
    const P<u8> src = nm::ptr<u8>(addr);
    int i = 0;
    for (; i < cap - 1; i++) {
        const char ch = static_cast<char>(static_cast<u8>(src[i]));
        if (ch == '\0') break;
        out[i] = ch;
    }
    out[i] = '\0';
}

// Emits a textured rectangle in quarter-pixel units, clipping against the left and top screen edges
// and adjusting the texture start to match.
void emit_texrect_q(int xq, int yq, int wq, int hq, int s, int t, u32 dsdx, u32 dtdy) {
    if (xq < 0) {
        s += static_cast<int>((static_cast<u32>(-xq) * dsdx) >> 12);
        wq += xq;
        xq = 0;
    }
    if (yq < 0) {
        t += static_cast<int>((static_cast<u32>(-yq) * dtdy) >> 12);
        hq += yq;
        yq = 0;
    }
    if (wq <= 0 || hq <= 0) return;
    const u32 xl = static_cast<u32>(xq) & 0xFFFu;
    const u32 yl = static_cast<u32>(yq) & 0xFFFu;
    const u32 xh = static_cast<u32>(xq + wq) > 0xFFFu ? 0xFFFu : static_cast<u32>(xq + wq);
    const u32 yh = static_cast<u32>(yq + hq) > 0xFFFu ? 0xFFFu : static_cast<u32>(yq + hq);
    emit_gfx(0xE4000000u | (xh << 12) | yh, (xl << 12) | yl);
    emit_gfx(0xE1000000u, (static_cast<u32>(s << 5) << 16) | (static_cast<u32>(t << 5) & 0xFFFFu));
    emit_gfx(0xF1000000u, (dsdx << 16) | dtdy);
}

// Whole-pixel wrapper around emit_texrect_q.
void emit_texrect(int x, int y, int w, int h, int s, int t, u32 dsdx, u32 dtdy) {
    emit_texrect_q(x * 4, y * 4, w * 4, h * 4, s, t, dsdx, dtdy);
}

// Converts a 640-wide virtual x coordinate to quarter-pixels of the real framebuffer.
inline int qx(int x) { return x * g_fb_w * 4 / 640; }
// Converts a 480-high virtual y coordinate to quarter-pixels of the real framebuffer.
inline int qy(int y) { return y * g_fb_h * 4 / 480; }

// Draws a pixel-positioned string in the built-in font at the item's scale: a black drop shadow pass
// first, then the coloured pass.
void emit_ptext(const Item* it) {
    const int s = it->scale ? static_cast<int>(it->scale) : 1;
    const int sh = s > 1 ? s / 2 + 1 : 1;
    const int gw = qx(8 * s);
    const int gh = qy(8 * s);
    if (gw <= 0 || gh <= 0) return;
    const u32 dsdx = (32u << 10) / static_cast<u32>(gw);
    const u32 dtdy = (32u << 10) / static_cast<u32>(gh);
    load_font();
    set_tex_mode();
    for (int pass = 0; pass < 2; pass++) {
        const int ox = pass ? 0 : sh;
        const int oy = pass ? 0 : sh;
        set_color(pass ? it->rgba : 0x000000FFu);
        for (int k = 0; it->text[k] != '\0'; k++) {
            int c = static_cast<u8>(it->text[k]);
            if (c == ' ') continue;
            if (c < 32 || c > 126) c = '?';
            c -= 32;
            emit_texrect_q(qx(it->x + k * 8 * s + ox), qy(it->y + oy), gw, gh,
                           (c % 16) * 8, (c / 16) * 8, dsdx, dtdy);
        }
    }
}

// Draws a solid rectangle (virtual 640x480 coordinates) using the font atlas' solid glyph.
void emit_fill(const Item* it) {
    load_font();
    set_tex_mode();
    set_color(it->rgba);
    emit_texrect_q(qx(it->x), qy(it->y), qx(it->x + it->w) - qx(it->x), qy(it->y + it->h) - qy(it->y),
                   (95 % 16) * 8 + 4, (95 / 16) * 8 + 4, 0u, 0u);
}

// Draws one built-in font character scaled to a cw x ch cell.
void emit_char(int x, int y, int cw, int ch, int c) {
    if (c < 32 || c > 127) c = '?';
    c -= 32;
    emit_texrect(x, y, cw, ch, (c % 16) * 8, (c / 16) * 8,
                 (8u << 10) / static_cast<u32>(cw), (8u << 10) / static_cast<u32>(ch));
}

// Finds the cache slot for a game-font string (keyed by string address and style); with `make` it
// claims a free slot when there is none.
GText* gt_find(u32 str_addr, u32 style, bool make) {
    GText* free_slot = nullptr;
    for (int i = 0; i < MAX_GTEXT; i++) {
        const u32 s = g_gt[i].str_addr.load(std::memory_order_acquire);
        if (s == str_addr && g_gt[i].style == style) return &g_gt[i];
        if (s == 0u && free_slot == nullptr) free_slot = &g_gt[i];
    }
    if (!make || free_slot == nullptr) return nullptr;
    free_slot->style = style;
    free_slot->rec.store(0u, std::memory_order_relaxed);
    free_slot->idle = 0;
    free_slot->str_addr.store(str_addr, std::memory_order_release);
    return free_slot;
}

// True when the slot's cached texture record still belongs to this string and style.
bool gt_valid(const GText* g) {
    const u32 r = g->rec.load(std::memory_order_acquire);
    const u32 s = g->str_addr.load(std::memory_order_acquire);
    if (!is_game_ptr(r)) return false;
    const nm::view::TextTextureView tt(r);
    return static_cast<u32>(static_cast<s32>(tt.string())) == s &&
           static_cast<u16>(tt.style()) == static_cast<u16>(g->style);
}

// Draws a string rendered by the game's own font: centres it on the item's x, stamps eight dark
// outline copies around it and then the coloured text, loading the texture in strips that fit the
// texture memory limit.
void emit_gtext(const Item* it) {
    GText* g = gt_find(it->str_addr, it->style, true);
    if (g == nullptr) return;
    g->wanted.store(1u, std::memory_order_release);
    if (!gt_valid(g)) return;
    const nm::view::TextTextureView tt(g->rec.load(std::memory_order_acquire));
    const u32 texels = static_cast<u32>(tt.picture_u());
    const int stride = static_cast<int>(static_cast<u16>(tt.pitch_u()));
    const int h = static_cast<int>(static_cast<u16>(tt.height_u()));
    const int w = static_cast<int>(static_cast<u16>(static_cast<s16>(tt.width())));
    if (!is_game_ptr(texels) || stride < 16 || (stride & 15) != 0 || h <= 0 || w <= 0) return;
    // Work out how many texture rows fit in one load and the matching load parameters.
    const int bpr = stride / 2;
    int rows = 4096 / bpr;
    if (rows > h) rows = h;
    const u32 words = static_cast<u32>(bpr) / 8u;
    const u32 dxt = (2048u + words - 1u) / words;
    const int x0 = static_cast<int>(it->x) - w / 2;
    constexpr s8 kOff[9][2] = {{-1,0},{1,0},{0,-1},{0,1},{-1,-1},{1,-1},{-1,1},{1,1},{0,0}};
    const u32 edge_a = (it->rgba & 0xFFu) * 0xE0u / 0xFFu;
    // Passes 0-7 draw the offset outline copies, pass 8 the text itself.
    for (int pass = 0; pass < 9; pass++) {
        if (pass < 8) {
            set_tex_mode();
            set_color(GTEXT_EDGE_RGB | edge_a);
        } else {
            set_gtext_mode();
            set_color(it->rgba);
        }
        for (int r0 = 0; r0 < h; r0 += rows) {
            const int n = (h - r0 < rows) ? (h - r0) : rows;
            emit_gfx(0xE7000000u, 0u);
            emit_gfx(0xFD000000u | (4u << 21) | (2u << 19), phys_addr(texels + static_cast<u32>(r0 * bpr)));
            emit_gfx(0xF5000000u | (4u << 21) | (2u << 19), 0x07000000u);
            emit_gfx(0xE6000000u, 0u);
            emit_gfx(0xF3000000u, (7u << 24) | (static_cast<u32>(bpr * n / 2 - 1) << 12) | dxt);
            emit_gfx(0xE7000000u, 0u);
            emit_gfx(0xF5000000u | (4u << 21) | (0u << 19) | (words << 9), 0x00000000u);
            emit_gfx(0xF2000000u, (static_cast<u32>((stride - 1) * 4) << 12) | static_cast<u32>((n - 1) * 4));
            emit_texrect(x0 + kOff[pass][0], static_cast<int>(it->y) + r0 + kOff[pass][1], w, n, 0, 0, 1u << 10, 1u << 10);
        }
    }
    g_tex_loaded = -1;
}

// Emits every queued item: game-font text, pixel text, fills, boxes (in character cells) and
// rectangles (in pixels), and cell-grid text with a drop shadow.
void emit_list(const Item* list, int n) {
    const int cw = g_fb_w / 40;
    const int ch = g_fb_h / 30;
    const int sh = (cw / 8 > 0) ? (cw / 8) : 1;
    for (int i = 0; i < n; i++) {
        const Item* it = &list[i];
        if (it->type == IT_GTEXT) { emit_gtext(it); continue; }
        if (it->type == IT_PTEXT) { emit_ptext(it); continue; }
        if (it->type == IT_FILL) { emit_fill(it); continue; }
        if (it->type == IT_BOX || it->type == IT_RECT) {
            int x = it->x, y = it->y, w = it->w, h = it->h;
            if (it->type == IT_BOX) { x *= cw; y *= ch; w *= cw; h *= ch; }
            if (w <= 0 || h <= 0) continue;
            load_font();
            set_tex_mode();
            set_color(it->rgba);
            emit_texrect(x, y, w, h, (95 % 16) * 8 + 4, (95 / 16) * 8 + 4, 0u, 0u);
        } else {
            const int x = it->x * cw;
            const int y = it->y * ch;
            load_font();
            set_tex_mode();
            set_color(0x000000C0u);
            for (int k = 0; it->text[k] != '\0'; k++) {
                if (it->text[k] != ' ') emit_char(x + k * cw + sh, y + sh, cw, ch, static_cast<u8>(it->text[k]));
            }
            set_color(it->rgba);
            for (int k = 0; it->text[k] != '\0'; k++) {
                if (it->text[k] != ' ') emit_char(x + k * cw, y, cw, ch, static_cast<u8>(it->text[k]));
            }
        }
    }
}

// True when the address points into this module's own overlay display-list buffers.
inline bool in_our_buffers(u32 a) {
    const u32 p = phys_addr(a);
    return p >= phys_addr(DL_BASE) && p < phys_addr(DL_BASE) + 2u * DL_BYTES;
}

struct FlushScan {
    u32 fb;
    u32 last_cimg;
    int w;
};

// Display-list walker callback: remembers the last colour-image address and, for the wanted
// framebuffer, its width.
void flush_cb(u32 w0, u32 w1, FlushScan* fs) {
    if ((w0 >> 24) != 0xFFu) return;
    fs->last_cimg = phys_addr(w1);
    if (!fs->w && phys_addr(w1) == phys_addr(fs->fb)) {
        const int w = static_cast<int>(w0 & 0xFFFu) + 1;
        if (w >= 256 && w <= 1024) fs->w = w;
    }
}

// Walks a game display list from p, following segment bases, calls and branches. Returns the address
// of the final end command (or of a jump into our own buffers), or 0 if the walk fails.
u32 dl_walk_from(u32 p, FlushScan* fs) {
    u32 seg[nm::consts::Memory::kSegmentCount]{};
    u32 stack[18]{};
    int sp = 0;
    for (int n = 0; n < 0x20000; n++) {
        if (!is_game_ptr(p)) return 0u;
        const nm::view::GfxView cmd(p);
        const u32 w0 = cmd.w0_u();
        const u32 w1 = cmd.w1_u();
        const u32 op = w0 >> 24;
        if (fs != nullptr) flush_cb(w0, w1, fs);
        if (op == 0xDBu && ((w0 >> 16) & 0xFFu) == nm::consts::Gbi::kMoveWordSegmentIndex) {
            seg[((w0 & 0xFFFFu) >> 2) & 15u] = w1 & nm::consts::Memory::kPhysicalMask;
            p += nm::view::GfxView::kStride;
            continue;
        }
        if (op == 0xDFu) {
            if (sp == 0) return p;
            p = stack[--sp];
            continue;
        }
        if (op == nm::consts::Gbi::kOpDE) {
            if (in_our_buffers(w1)) return sp == 0 ? p : 0u;
            u32 t = w1;
            const u32 sg = (t >> 24) & 0xFu;
            if ((t >> 24) < 0x10u && sg != 0u) t = seg[sg] + (t & 0xFFFFFFu);
            t = nm::consts::Memory::kRdramBase | phys_addr(t);
            if (((w0 >> 16) & 0xFFu) == 0u) {
                if (sp >= 18) return 0u;
                stack[sp++] = p + nm::view::GfxView::kStride;
            }
            p = t;
            continue;
        }
        if (op == 0xE4u || op == 0xE5u) {
            p += 3u * nm::view::GfxView::kStride;
            continue;
        }
        p += nm::view::GfxView::kStride;
    }
    return 0u;
}

// Walks the display list of a graphics task record; 0 if the record is not a graphics task.
u32 dl_walk(u32 task, FlushScan* fs) {
    if (!is_game_ptr(task)) return 0u;
    const u32 ostask = task + 0x10u;
    if (static_cast<u32>(nm::ref<u32>(ostask)) != 1u) return 0u;
    return dl_walk_from(nm::consts::Memory::kRdramBase | phys_addr(static_cast<u32>(nm::ref<u32>(ostask + 0x30u))), fs);
}

// Operator-menu frame: replaces the task's whole display list with one that draws only the queued
// items, then hands it to the view layer.
void flush_menu(u32 task) {
    const u32 ostask = task + 0x10u;
    if (!is_game_ptr(task) || static_cast<u32>(nm::ref<u32>(ostask)) != 1u) {
        g_n_items = 0;
        return;
    }
    // Find the framebuffer width from the game's own list, then build ours in the other menu buffer.
    FlushScan fs{static_cast<u32>(nm::ref<u32>(task + 0xCu)), 0u, 0};
    dl_walk(task, &fs);
    if (fs.w != 0) {
        g_fb_w = fs.w;
        g_fb_h = (fs.w >= 640) ? 480 : 240;
    }
    if (!g_assets_ready) build_assets();
    g_menu_buf ^= 1;
    g_dl_start = MENU_DL_BASE + static_cast<u32>(g_menu_buf) * MENU_DL_BYTES;
    g_dl = g_dl_start;
    g_dl_limit = g_dl_start + MENU_DL_BYTES - 64u;
    g_cur_color = 0u;
    g_cc_mode = 0;
    g_tex_loaded = -1;
    emit_gfx(0xE7000000u, 0u);
    setup_state(fs.fb);
    emit_list(g_items, g_n_items);
    emit_gfx(0xE7000000u, 0u);
    emit_gfx(0xE9000000u, 0u);
    {
        const nm::view::GfxView end_cmd(g_dl);
        end_cmd.w0_u() = 0xDF000000u;
        end_cmd.w1_u() = 0u;
        g_dl += nm::view::GfxView::kStride;
    }
    nm::ref<u32>(ostask + 0x30u) = g_dl_start;
    nm::ref<u32>(ostask + 0x34u) = g_dl - g_dl_start;
    arcade_view::replace_frame(lift_rdram, g_dl_start, g_dl);
    g_n_items = 0;
}

// ---- Mod-callable exports (for remaining MIPS callers in logic.c / variants.c) ----

// Export wrapper for native::draw_begin.
void exp_draw_begin(uint8_t* rdram, recomp_context*) { lift_set_rdram(rdram); native::draw_begin(); }
// Export wrapper for native::draw_menu_frame.
void exp_draw_menu_frame(uint8_t*, recomp_context*) { native::draw_menu_frame(); }

// Export: queue game-font text (string address, style, centre x, y; colour on the stack).
void exp_draw_gtext(uint8_t* rdram, recomp_context* ctx) {
    lift_set_rdram(rdram);
    const u32 str_addr = _arg<0, u32>(rdram, ctx);
    const u32 style    = _arg<1, u32>(rdram, ctx);
    const s32 cx       = _arg<2, s32>(rdram, ctx);
    const s32 y        = _arg<3, s32>(rdram, ctx);
    // 5th arg (rgba) is on MIPS stack at sp + 0x10.
    const u32 rgba     = nm::ref<u32>(static_cast<u32>(ctx->r29) + 0x10u);
    native::draw_gtext_guest(str_addr, style, cx, y, rgba);
}

// Export: queue pixel-positioned built-in font text read from a game RAM string.
void exp_draw_ptext(uint8_t* rdram, recomp_context* ctx) {
    lift_set_rdram(rdram);
    const u32 str_addr = _arg<0, u32>(rdram, ctx);
    const s32 x        = _arg<1, s32>(rdram, ctx);
    const s32 y        = _arg<2, s32>(rdram, ctx);
    const s32 size     = _arg<3, s32>(rdram, ctx);
    const u32 rgba     = nm::ref<u32>(static_cast<u32>(ctx->r29) + 0x10u);
    char buf[MAX_CHARS];
    read_guest_str(str_addr, buf, MAX_CHARS);
    native::draw_ptext(buf, x, y, size, rgba);
}

// Export: queue a filled rectangle.
void exp_draw_fill(uint8_t* rdram, recomp_context* ctx) {
    lift_set_rdram(rdram);
    const s32 x    = _arg<0, s32>(rdram, ctx);
    const s32 y    = _arg<1, s32>(rdram, ctx);
    const s32 w    = _arg<2, s32>(rdram, ctx);
    const s32 h    = _arg<3, s32>(rdram, ctx);
    const u32 rgba = nm::ref<u32>(static_cast<u32>(ctx->r29) + 0x10u);
    native::draw_fill(x, y, w, h, rgba);
}

// Export wrapper for native::draw_gtext_service.
void exp_draw_gtext_service(uint8_t* rdram, recomp_context* ctx) {
    lift_set_rdram(rdram);
    native::draw_gtext_service();
}

// Export wrapper for native::draw_flush.
void exp_draw_flush(uint8_t* rdram, recomp_context* ctx) {
    lift_set_rdram(rdram);
    native::draw_flush(_arg<0, u32>(rdram, ctx));
}

}  // namespace

namespace native {

// Makes sure the font atlas has been built.
void draw_begin() {
    if (!g_assets_ready) build_assets();
}

// Marks the current frame as an operator-menu frame, so the next flush replaces the game's picture.
void draw_menu_frame() {
    g_menu_frame = 1;
}

// Queues built-in font text at a character cell (40x30 grid).
void draw_text(int col, int row, u32 rgba, const char* s) {
    Item* it = add_item(IT_TEXT);
    if (it == nullptr || s == nullptr) return;
    it->x = static_cast<s16>(col);
    it->y = static_cast<s16>(row);
    it->rgba = rgba;
    int i = 0;
    for (; s[i] != '\0' && i < MAX_CHARS - 1; i++) it->text[i] = s[i];
    it->text[i] = '\0';
}

// Queues built-in font text centred on a row of the 40-column grid.
void draw_text_center(int row, u32 rgba, const char* s) {
    if (s == nullptr) return;
    const int len = static_cast<int>(std::strlen(s));
    draw_text((40 - len) / 2, row, rgba, s);
}

// Queues a game-font string (by its game RAM address and style) centred at cx.
void draw_gtext_guest(u32 str_addr, u32 style, int cx, int y, u32 rgba) {
    Item* it = add_item(IT_GTEXT);
    if (it == nullptr) return;
    it->str_addr = str_addr;
    it->style = style;
    it->x = static_cast<s16>(cx);
    it->y = static_cast<s16>(y);
    it->rgba = rgba;
}

// Queues pixel-positioned built-in font text at an integer scale; a negative x centres it on the
// 640-wide virtual screen.
void draw_ptext(const char* s, int x, int y, int size, u32 rgba) {
    Item* it = add_item(IT_PTEXT);
    if (it == nullptr || s == nullptr) return;
    const int len = static_cast<int>(std::strlen(s));
    if (x < 0) x = (640 - len * 8 * size) / 2;
    it->x = static_cast<s16>(x);
    it->y = static_cast<s16>(y);
    it->scale = static_cast<u8>(size);
    it->rgba = rgba;
    int i = 0;
    for (; s[i] != '\0' && i < MAX_CHARS - 1; i++) it->text[i] = s[i];
    it->text[i] = '\0';
}

// Queues a filled rectangle in virtual 640x480 coordinates.
void draw_fill(int x, int y, int w, int h, u32 rgba) {
    Item* it = add_item(IT_FILL);
    if (it == nullptr) return;
    it->x = static_cast<s16>(x);
    it->y = static_cast<s16>(y);
    it->w = static_cast<s16>(w);
    it->h = static_cast<s16>(h);
    it->rgba = rgba;
}

// Queues a filled box measured in character cells.
void draw_box(int col, int row, int w, int h, u32 rgba) {
    Item* it = add_item(IT_BOX);
    if (it == nullptr) return;
    it->x = static_cast<s16>(col);
    it->y = static_cast<s16>(row);
    it->w = static_cast<s16>(w);
    it->h = static_cast<s16>(h);
    it->rgba = rgba;
}

// Queues a filled rectangle in framebuffer pixels.
void draw_rect(int x, int y, int w, int h, u32 rgba) {
    Item* it = add_item(IT_RECT);
    if (it == nullptr) return;
    it->x = static_cast<s16>(x);
    it->y = static_cast<s16>(y);
    it->w = static_cast<s16>(w);
    it->h = static_cast<s16>(h);
    it->rgba = rgba;
}

// Queues four rectangles forming a border of thickness t around the given area.
void draw_frame(int x, int y, int w, int h, int t, u32 rgba) {
    draw_rect(x - t, y - t, w + 2 * t, t, rgba);
    draw_rect(x - t, y + h, w + 2 * t, t, rgba);
    draw_rect(x - t, y, t, h, rgba);
    draw_rect(x + w, y, t, h, rgba);
}

// Once-a-frame upkeep of the game-font cache: builds textures for strings that were asked for, and
// frees ones not drawn for more than 30 frames.
void draw_gtext_service(void) {
    for (int i = 0; i < MAX_GTEXT; i++) {
        GText* g = &g_gt[i];
        const u32 s = g->str_addr.load(std::memory_order_acquire);
        if (s == 0u) continue;
        if (g->wanted.load(std::memory_order_acquire) != 0u) {
            g->wanted.store(0u, std::memory_order_relaxed);
            g->idle = 0;
            if (!gt_valid(g)) {
                const u32 r = static_cast<u32>(native::gam_build_text_texture(s, static_cast<s32>(g->style)));
                g->rec.store(r, std::memory_order_release);
            }
        } else if (++g->idle > 30) {
            if (gt_valid(g)) {
                native::awa_free_text_texture(P<void>(g->rec.load(std::memory_order_acquire)));
            }
            g->rec.store(0u, std::memory_order_relaxed);
            g->str_addr.store(0u, std::memory_order_release);
        }
    }
}

// End-of-frame hand-over: on a menu frame builds the replacement list now; otherwise moves the queued
// items to the "shown" list for draw_scene_end.
void draw_flush(u32 task) {
    if (g_menu_frame != 0) {
        g_menu_frame = 0;
        flush_menu(task);
        g_n_shown = 0;
        return;
    }
    for (int i = 0; i < g_n_items; i++) g_shown[i] = g_items[i];
    g_n_shown = g_n_items;
    g_n_items = 0;
}

// Start of a "big" display-list section: if fewer than five wrestlers are in play, remember the count
// and pretend there are six so the large buffers are used.
void dl_big_begin() {
    const s32 n = static_cast<s32>(nm::six_current_count());
    if (n >= 5) {
        g_dl_count_saved = -1;
        return;
    }
    g_dl_count_saved = n;
    nm::six_current_count() = nm::consts::Slots::kMaxEngineSlotCount;
}

// Re-asserts the forced count of six while a big section is active.
void dl_big_end() {
    if (g_dl_count_saved >= 0) nm::six_current_count() = nm::consts::Slots::kMaxEngineSlotCount;
}

// End of the big section: puts the real wrestler count back.
void dl_big_done() {
    if (g_dl_count_saved >= 0 &&
        static_cast<s32>(nm::six_current_count()) == nm::consts::Slots::kMaxEngineSlotCount) {
        nm::six_current_count() = g_dl_count_saved;
    }
    g_dl_count_saved = -1;
}

// Remembers the framebuffer address of the picture being drawn this frame.
void draw_frame_begin(u32 picture) {
    if (is_game_ptr(picture)) g_frame_fb = nm::ref<u32>(picture);
}

// Appends the overlay to the game's scene: terminates the game list at its write pointer, builds the
// overlay list for the current framebuffer and links it in with a branch, then advances the game's
// pointer.
void draw_scene_end(u32 gfxp) {
    if (g_n_shown == 0 || g_frame_fb == 0u || !is_game_ptr(gfxp)) return;
    const nm::view::GfxCursorView cursor(gfxp);
    const u32 g = P<void>(cursor.next()).a;
    const s16 idx = static_cast<s16>(nm::colour_tint_frame());
    if (idx < 0 || idx > 1) return;
    // Pick the display-list buffer in use (the six-man table when five or more are in play) and check
    // the write pointer has room.
    u32 head = static_cast<u32>(nm::ptr<u32>(nm::addr::graphics_task_record_ptrs)[idx]);
    u32 room = NM_FRAME_DL_ROOM;
    if (static_cast<s32>(nm::six_current_count()) >= 5) {
        head = static_cast<u32>(nm::ptr<u32>(nm::addr::six_display_list_table)[idx]);
        room = SIX_DLBUF_SIZE;
    }
    if (g < head || g + 8u + 16u > head + room || (g & 7u) != 0u) return;
    const nm::view::GfxView link_cmd(g);
    link_cmd.w0_u() = 0xDF000000u;
    link_cmd.w1_u() = 0u;
    FlushScan fs{g_frame_fb, 0u, 0};
    dl_walk_from(nm::consts::Memory::kRdramBase | phys_addr(head), &fs);
    if (fs.w != 0) {
        g_fb_w = fs.w;
        g_fb_h = (fs.w >= 640) ? 480 : 240;
    }
    dl_begin();
    setup_state(g_frame_fb);
    emit_list(g_shown, g_n_shown);
    emit_gfx(0xE7000000u, 0u);
    {
        const nm::view::GfxView end_cmd(g_dl);
        end_cmd.w0_u() = 0xDF000000u;
        end_cmd.w1_u() = 0u;
        g_dl += nm::view::GfxView::kStride;
    }
    link_cmd.w0_u() = 0xDE000000u;
    link_cmd.w1_u() = phys_addr(g_dl_start);
    cursor.next() = P<void>(g + nm::view::GfxView::kStride);
}

}  // namespace native

// Registers the draw exports with the overlay system.
void arcade_draw_register_exports() {
    recomp::overlays::register_base_export("recomp_arcade_draw_begin", exp_draw_begin);
    recomp::overlays::register_base_export("recomp_arcade_draw_menu_frame", exp_draw_menu_frame);
    recomp::overlays::register_base_export("recomp_arcade_draw_gtext", exp_draw_gtext);
    recomp::overlays::register_base_export("recomp_arcade_draw_ptext", exp_draw_ptext);
    recomp::overlays::register_base_export("recomp_arcade_draw_fill", exp_draw_fill);
    recomp::overlays::register_base_export("recomp_arcade_draw_gtext_service", exp_draw_gtext_service);
    recomp::overlays::register_base_export("recomp_arcade_draw_flush", exp_draw_flush);
}
