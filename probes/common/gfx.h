/* FP_Symbian (2026). Licensed under the Eclipse Public License v1.0 (EPL-1.0); see LICENSE. */
/* Minimal drawing on an RGB565 framebuffer with the 8x16 font from FPDoom's fpmenu */
#ifndef GFX_H
#define GFX_H

#include <stdint.h>

#define FONT_W 8
#define FONT_H 16
#define RGB(r, g, b) (uint16_t)(((r) >> 3) << 11 | ((g) >> 2) << 5 | (b) >> 3)

enum {
	C_BG = RGB(0x10, 0x14, 0x1C),
	C_PANEL = RGB(0x1C, 0x24, 0x30),
	C_TITLE = RGB(0x1E, 0x5A, 0x9C),
	C_SEL = RGB(0x2F, 0x6F, 0xD0),
	C_TEXT = 0xFFFF,
	C_DIM = RGB(0x90, 0x98, 0xA4),
	C_ACCENT = RGB(0xF0, 0xB0, 0x30),
	C_ERR = RGB(0xE0, 0x50, 0x50)
};

extern uint16_t *gfx_fb;
extern int gfx_w, gfx_h;

void gfx_init(uint16_t *fb, int w, int h);
void gfx_fill(int x, int y, int w, int h, uint16_t c);
/* scale = 1 or 2; returns the x after the text */
int gfx_text(int x, int y, const char *s, uint16_t c, int scale);
int gfx_text_width(const char *s, int scale);
void gfx_text_center(int y, const char *s, uint16_t c, int scale);
void gfx_text_right(int xr, int y, const char *s, uint16_t c, int scale);
/* title bar at the top and the soft key hints at the bottom */
void gfx_title(const char *s);
void gfx_softkeys(const char *left, const char *right);
#define GFX_TITLE_H (FONT_H + 8)
#define GFX_SOFT_H (FONT_H + 6)

#endif
