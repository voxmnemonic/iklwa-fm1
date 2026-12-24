/* SPDX-License-Identifier: GPL-3.0-only WITH GPL-3.0-linking-exception
 * IKLwA: the framebuffer for the FM-1's 240x240 LCD, two colors. */
#ifndef VS_GFX_H
#define VS_GFX_H
#include <stdint.h>

#define VS_W 240
#define VS_H 240

enum vs_color { C_BG, C_INK };                    /* black, and one flat red */

/* One bit a pixel, 1 = ink: bit x & 7 of byte x >> 3 of the row */
#define VS_STRIDE (VS_W / 8)
extern uint8_t vs_fb[VS_STRIDE * VS_H];

/* Applied while converting rows: colors swapped, everything moved sideways */
struct vs_crt { int invert, shake; };
extern struct vs_crt vs_crt_state;

void vs_gfx_clear(uint8_t c);
void vs_gfx_rect(int x, int y, int w, int h, uint8_t c);
void vs_gfx_frame(int x, int y, int w, int h, uint8_t c);
void vs_gfx_hline(int x, int y, int w, uint8_t c);
void vs_gfx_vline(int x, int y, int h, uint8_t c);
void vs_gfx_pixel(int x, int y, uint8_t c);
int  vs_gfx_get(int x, int y);                     /* on the screen only */
void vs_gfx_line(int x0, int y0, int x1, int y1, uint8_t c);
int  vs_gfx_text(int x, int y, const char *s, uint8_t c, int scale);   /* returns end x */
int  vs_gfx_text_width(const char *s, int scale);
int  vs_gfx_text_bold(int x, int y, const char *s, uint8_t c, int scale);   /* heavier, wider */
int  vs_gfx_text_bold_width(const char *s, int scale);
void vs_gfx_text_center(int cx, int y, const char *s, uint8_t c, int scale);
uint32_t vs_gfx_rand(void);

/* Convert row y to RGB565 / RGBA8888. */
void vs_gfx_row_rgb565(int y, uint16_t *out);
void vs_gfx_row_rgba(int y, uint8_t *out);

/* Small integer sine for animation: phase 0..255 -> -127..127 */
int vs_gfx_isin(int phase);

#endif
