/* FP_Symbian (2026). Licensed under the Eclipse Public License v1.0 (EPL-1.0); see LICENSE. */
#include <string.h>
#include "gfx.h"

static const uint8_t font_data[] = {
#include "font8x16.h"
};

uint16_t *gfx_fb;
int gfx_w, gfx_h;

void gfx_init(uint16_t *fb, int w, int h) { gfx_fb = fb; gfx_w = w; gfx_h = h; }

void gfx_fill(int x, int y, int w, int h, uint16_t c) {
	int i, j;
	if (x < 0) w += x, x = 0;
	if (y < 0) h += y, y = 0;
	if (x + w > gfx_w) w = gfx_w - x;
	if (y + h > gfx_h) h = gfx_h - y;
	for (j = y; j < y + h; j++)
		for (i = x; i < x + w; i++) gfx_fb[j * gfx_w + i] = c;
}

int gfx_text(int x, int y, const char *s, uint16_t c, int scale) {
	for (; *s; s++, x += FONT_W * scale) {
		unsigned ch = (uint8_t)*s, gx, gy, sx, sy;
		const uint8_t *bm;
		if (ch < 0x20 || ch >= 0x80) ch = '?';
		bm = font_data + (ch - 0x20) * FONT_H;
		for (gy = 0; gy < FONT_H; gy++)
			for (gx = 0; gx < FONT_W; gx++) {
				if (!(bm[gy] & (0x80 >> gx))) continue;
				for (sy = 0; sy < (unsigned)scale; sy++)
					for (sx = 0; sx < (unsigned)scale; sx++) {
						int xx = x + gx * scale + sx, yy = y + gy * scale + sy;
						if (xx >= 0 && xx < gfx_w && yy >= 0 && yy < gfx_h)
							gfx_fb[yy * gfx_w + xx] = c;
					}
			}
	}
	return x;
}

int gfx_text_width(const char *s, int scale) { return (int)strlen(s) * FONT_W * scale; }

void gfx_text_center(int y, const char *s, uint16_t c, int scale) {
	gfx_text((gfx_w - gfx_text_width(s, scale)) / 2, y, s, c, scale);
}

void gfx_text_right(int xr, int y, const char *s, uint16_t c, int scale) {
	gfx_text(xr - gfx_text_width(s, scale), y, s, c, scale);
}

void gfx_title(const char *s) {
	gfx_fill(0, 0, gfx_w, GFX_TITLE_H, C_TITLE);
	gfx_text(6, 4, s, C_TEXT, 1);
}

void gfx_softkeys(const char *left, const char *right) {
	int y = gfx_h - GFX_SOFT_H;
	gfx_fill(0, y, gfx_w, GFX_SOFT_H, C_PANEL);
	if (left) gfx_text(6, y + 3, left, C_TEXT, 1);
	if (right) gfx_text_right(gfx_w - 6, y + 3, right, C_TEXT, 1);
}
