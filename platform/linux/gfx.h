/*
 * ReplicantMiniPeak - Linux/SDL2 front-end
 * gfx.h : lightweight monochrome OLED drawing layer on top of SDL_Renderer.
 * Logical height is 480; logical width adapts to panel aspect ratio
 * (640 on 4:3, 720 on 3:2, 854 on 16:9), clamped to GFX_W_MIN..GFX_W_MAX.
 *
 * Copyright (c) 2026 Daniel Rojas Grasset (DanimanX) - MIT License
 */
#ifndef RMP_GFX_H
#define RMP_GFX_H

#include <SDL.h>
#include <stdint.h>

#define GFX_W_MIN 640
#define GFX_W_MAX 864
#define GFX_H 480

extern int gfx_w;
#define GFX_W gfx_w

typedef uint32_t gfx_color; /* 0xRRGGBB */

/* Strictly monochrome Novation Peak-inspired OLED palette */
#define OLED_BG      0x050708u  /* deep matte OLED black */
#define OLED_PANEL   0x0B0F12u  /* recessed OLED panel */
#define OLED_WELL    0x10161Au  /* bar/graph track */
#define OLED_DIM     0x323E46u  /* hairline borders, inactive grid */
#define OLED_MID     0x8598A3u  /* secondary labels, ticks */
#define OLED_TEXT    0xE0ECF4u  /* standard crisp OLED phosphor text */
#define OLED_BRIGHT  0xFFFFFFu  /* active value, cursor, waveforms */
#define OLED_INV_FG  0x050708u  /* text on inverted highlight bar */

enum { FONT_BIG = 0, FONT_SMALL = 1 };

int  gfx_init(int fullscreen, int scale, int width);
void gfx_shutdown(void);
void gfx_begin(gfx_color clear);
void gfx_end(void);
void gfx_scanlines(int enabled);

void gfx_pixel(int x, int y, gfx_color c);
void gfx_fill(int x, int y, int w, int h, gfx_color c);
void gfx_fill_a(int x, int y, int w, int h, gfx_color c, uint8_t alpha);
void gfx_rect(int x, int y, int w, int h, gfx_color c);
void gfx_hline(int x, int y, int w, gfx_color c);
void gfx_vline(int x, int y, int h, gfx_color c);
void gfx_dashed_hline(int x, int y, int w, gfx_color c);
void gfx_dashed_vline(int x, int y, int h, gfx_color c);
void gfx_line(int x0, int y0, int x1, int y1, gfx_color c);
void gfx_circle(int cx, int cy, int r, gfx_color c);
void gfx_circle_fill(int cx, int cy, int r, gfx_color c);

int  gfx_text(int x, int y, int font, gfx_color c, const char* s);
int  gfx_text_trunc(int x, int y, int font, gfx_color c, const char* s, int max_w);
int  gfx_textf(int x, int y, int font, gfx_color c, const char* fmt, ...);
int  gfx_text_w(int font, const char* s);
int  gfx_font_w(int font);
int  gfx_font_h(int font);
void gfx_text_center(int cx, int y, int font, gfx_color c, const char* s);

int  gfx_screenshot(const char* path);
SDL_Window* gfx_window(void);

#endif /* RMP_GFX_H */
