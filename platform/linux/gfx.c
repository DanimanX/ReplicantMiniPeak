/*
 * ReplicantMiniPeak - Linux/SDL2 front-end
 * Copyright (c) 2026 Daniel Rojas Grasset (DanimanX) - MIT License
 */
#include "gfx.h"
#include "font_data.h"

#include <stdarg.h>
#include <stdio.h>
#include <string.h>

int gfx_w = GFX_W_MIN;

static SDL_Window*   win;
static SDL_Renderer* ren;
static SDL_Texture*  target;
static SDL_Texture*  sharp_tex; /* 2x integer prescale for crisp non-integer output (e.g. 480p -> 720p) */
static SDL_Texture*  scan_tex;
static int           want_scanlines;
static SDL_Texture*  font_tex[2];
static const int     font_w[2] = { RX_FONT16_W, RX_FONT12_W };
static const int     font_h[2] = { RX_FONT16_H, RX_FONT12_H };

static SDL_Texture* make_font(const uint8_t* rows, int w, int h)
{
    SDL_Texture* t;
    uint32_t* px = (uint32_t*)SDL_calloc((size_t)(95 * w * h), sizeof(uint32_t));
    int g, y, x;
    if (!px)
        return NULL;
    for (g = 0; g < 95; ++g)
        for (y = 0; y < h; ++y) {
            const uint8_t bits = rows[g * h + y];
            for (x = 0; x < w; ++x)
                if (bits & (0x80 >> x))
                    px[y * (95 * w) + g * w + x] = 0xFFFFFFFFu;
        }
    t = SDL_CreateTexture(ren, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STATIC, 95 * w, h);
    if (t) {
        SDL_UpdateTexture(t, NULL, px, 95 * w * 4);
        SDL_SetTextureBlendMode(t, SDL_BLENDMODE_BLEND);
    }
    SDL_free(px);
    return t;
}

static SDL_Texture* make_scanlines(int h)
{
    uint32_t* px = (uint32_t*)SDL_calloc((size_t)(2 * h), sizeof(uint32_t));
    SDL_Texture* t;
    int y;
    if (!px)
        return NULL;
    for (y = 0; y < h; ++y) {
        uint32_t c = (y & 1) ? 0x26000000u : 0x00000000u;
        px[y * 2 + 0] = c;
        px[y * 2 + 1] = c;
    }
    t = SDL_CreateTexture(ren, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STATIC, 2, h);
    if (t) {
        SDL_UpdateTexture(t, NULL, px, 2 * 4);
        SDL_SetTextureBlendMode(t, SDL_BLENDMODE_BLEND);
    }
    SDL_free(px);
    return t;
}

static int width_for(int w, int h)
{
    int lw;
    if (w <= 0 || h <= 0 || w < h)
        return GFX_W_MIN;
    lw = (int)((double)GFX_H * w / h + 0.5);
    if (lw & 1) lw++;
    return lw < GFX_W_MIN ? GFX_W_MIN : (lw > GFX_W_MAX ? GFX_W_MAX : lw);
}

int gfx_init(int fullscreen, int scale, int width)
{
    Uint32 flags = SDL_WINDOW_SHOWN;
    int w, h;

    if (scale <= 0) scale = 1;
    gfx_w = GFX_W_MIN;
    if (width > 0)
        gfx_w = width < GFX_W_MIN ? GFX_W_MIN : (width > GFX_W_MAX ? GFX_W_MAX : (width & ~1));
    w = gfx_w * scale;
    h = GFX_H * scale;

    if (fullscreen) {
        SDL_DisplayMode dm;
        flags |= SDL_WINDOW_FULLSCREEN;
        if (SDL_GetDesktopDisplayMode(0, &dm) == 0) {
            w = dm.w;
            h = dm.h;
            if (width <= 0)
                gfx_w = width_for(dm.w, dm.h);
        }
    } else {
        flags |= SDL_WINDOW_RESIZABLE;
    }

    win = SDL_CreateWindow("ReplicantMiniPeak", SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED, w, h, flags);
    if (!win) {
        fprintf(stderr, "SDL_CreateWindow: %s\n", SDL_GetError());
        return 0;
    }
    ren = SDL_CreateRenderer(win, -1, SDL_RENDERER_ACCELERATED | SDL_RENDERER_TARGETTEXTURE);
    if (!ren)
        ren = SDL_CreateRenderer(win, -1, SDL_RENDERER_SOFTWARE | SDL_RENDERER_TARGETTEXTURE);
    if (!ren) {
        fprintf(stderr, "SDL_CreateRenderer: %s\n", SDL_GetError());
        return 0;
    }
    fprintf(stderr, "gfx: logical %dx%d, output %dx%d\n", gfx_w, GFX_H, w, h);
    SDL_SetHint(SDL_HINT_RENDER_SCALE_QUALITY, "0");
    target = SDL_CreateTexture(ren, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_TARGET, GFX_W, GFX_H);
    if (!target) {
        fprintf(stderr, "render target: %s\n", SDL_GetError());
        return 0;
    }
    /* Create 2x prescale target with linear downscale only when output is non-integer (e.g. 1280x720) */
    if (w != gfx_w && h != GFX_H && ((w % gfx_w) != 0 || (h % GFX_H) != 0)) {
        SDL_SetHint(SDL_HINT_RENDER_SCALE_QUALITY, "1");
        sharp_tex = SDL_CreateTexture(ren, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_TARGET,
                                      GFX_W * 2, GFX_H * 2);
        SDL_SetHint(SDL_HINT_RENDER_SCALE_QUALITY, "0");
    }
    scan_tex = make_scanlines(h > GFX_H ? h : GFX_H);
    font_tex[0] = make_font(&rx_font16[0][0], RX_FONT16_W, RX_FONT16_H);
    font_tex[1] = make_font(&rx_font12[0][0], RX_FONT12_W, RX_FONT12_H);
    SDL_ShowCursor(fullscreen ? SDL_DISABLE : SDL_ENABLE);
    return font_tex[0] && font_tex[1];
}

void gfx_shutdown(void)
{
    if (font_tex[0]) SDL_DestroyTexture(font_tex[0]);
    if (font_tex[1]) SDL_DestroyTexture(font_tex[1]);
    if (scan_tex) SDL_DestroyTexture(scan_tex);
    if (sharp_tex) SDL_DestroyTexture(sharp_tex);
    if (target) SDL_DestroyTexture(target);
    if (ren) SDL_DestroyRenderer(ren);
    if (win) SDL_DestroyWindow(win);
    font_tex[0] = font_tex[1] = NULL;
    scan_tex = NULL;
    sharp_tex = NULL;
    target = NULL;
    ren = NULL;
    win = NULL;
}

SDL_Window* gfx_window(void) { return win; }

static void set_color(gfx_color c, uint8_t a)
{
    SDL_SetRenderDrawColor(ren, (Uint8)(c >> 16), (Uint8)(c >> 8), (Uint8)c, a);
}

void gfx_begin(gfx_color clear)
{
    SDL_SetRenderTarget(ren, target);
    SDL_SetRenderDrawBlendMode(ren, SDL_BLENDMODE_NONE);
    set_color(clear, 255);
    SDL_RenderClear(ren);
}

void gfx_scanlines(int enabled)
{
    want_scanlines = enabled ? 1 : 0;
}

void gfx_end(void)
{
    int ww, wh;
    SDL_Rect dst;
    float s;

    if (sharp_tex) {
        SDL_SetRenderTarget(ren, sharp_tex);
        SDL_SetRenderDrawBlendMode(ren, SDL_BLENDMODE_NONE);
        SDL_RenderCopy(ren, target, NULL, NULL);
    }

    SDL_SetRenderTarget(ren, NULL);
    SDL_SetRenderDrawColor(ren, 0, 0, 0, 255);
    SDL_RenderClear(ren);
    SDL_GetRendererOutputSize(ren, &ww, &wh);

    s = (float)ww / GFX_W;
    if ((float)wh / GFX_H < s)
        s = (float)wh / GFX_H;
    dst.w = (int)(GFX_W * s + 0.5f);
    dst.h = (int)(GFX_H * s + 0.5f);
    dst.x = (ww - dst.w) / 2;
    dst.y = (wh - dst.h) / 2;
    SDL_RenderCopy(ren, sharp_tex ? sharp_tex : target, NULL, &dst);

    /* Apply scanlines at native output resolution so they never alias at 1.5x scale */
    if (want_scanlines && scan_tex) {
        SDL_RenderCopy(ren, scan_tex, NULL, &dst);
    }
    SDL_RenderPresent(ren);
}

void gfx_pixel(int x, int y, gfx_color c)
{
    set_color(c, 255);
    SDL_RenderDrawPoint(ren, x, y);
}

void gfx_fill(int x, int y, int w, int h, gfx_color c)
{
    SDL_Rect r = { x, y, w, h };
    if (w <= 0 || h <= 0) return;
    set_color(c, 255);
    SDL_RenderFillRect(ren, &r);
}

void gfx_fill_a(int x, int y, int w, int h, gfx_color c, uint8_t alpha)
{
    SDL_Rect r = { x, y, w, h };
    if (w <= 0 || h <= 0) return;
    SDL_SetRenderDrawBlendMode(ren, SDL_BLENDMODE_BLEND);
    set_color(c, alpha);
    SDL_RenderFillRect(ren, &r);
    SDL_SetRenderDrawBlendMode(ren, SDL_BLENDMODE_NONE);
}

void gfx_rect(int x, int y, int w, int h, gfx_color c)
{
    SDL_Rect r = { x, y, w, h };
    if (w <= 0 || h <= 0) return;
    set_color(c, 255);
    SDL_RenderDrawRect(ren, &r);
}

void gfx_hline(int x, int y, int w, gfx_color c) { gfx_fill(x, y, w, 1, c); }
void gfx_vline(int x, int y, int h, gfx_color c) { gfx_fill(x, y, 1, h, c); }

void gfx_dashed_hline(int x, int y, int w, gfx_color c)
{
    int i;
    set_color(c, 255);
    for (i = 0; i < w; i += 4)
        SDL_RenderDrawPoint(ren, x + i, y);
}

void gfx_dashed_vline(int x, int y, int h, gfx_color c)
{
    int i;
    set_color(c, 255);
    for (i = 0; i < h; i += 4)
        SDL_RenderDrawPoint(ren, x, y + i);
}

void gfx_line(int x0, int y0, int x1, int y1, gfx_color c)
{
    set_color(c, 255);
    SDL_RenderDrawLine(ren, x0, y0, x1, y1);
}

void gfx_circle(int cx, int cy, int r, gfx_color c)
{
    int x = r, y = 0, err = 1 - r;
    if (r <= 0) {
        gfx_pixel(cx, cy, c);
        return;
    }
    set_color(c, 255);
    while (x >= y) {
        SDL_RenderDrawPoint(ren, cx + x, cy + y);
        SDL_RenderDrawPoint(ren, cx + y, cy + x);
        SDL_RenderDrawPoint(ren, cx - y, cy + x);
        SDL_RenderDrawPoint(ren, cx - x, cy + y);
        SDL_RenderDrawPoint(ren, cx - x, cy - y);
        SDL_RenderDrawPoint(ren, cx - y, cy - x);
        SDL_RenderDrawPoint(ren, cx + y, cy - x);
        SDL_RenderDrawPoint(ren, cx + x, cy - y);
        y++;
        if (err < 0)
            err += 2 * y + 1;
        else {
            x--;
            err += 2 * (y - x) + 1;
        }
    }
}

void gfx_circle_fill(int cx, int cy, int r, gfx_color c)
{
    int dy, dx;
    if (r <= 0) {
        gfx_pixel(cx, cy, c);
        return;
    }
    set_color(c, 255);
    for (dy = -r; dy <= r; ++dy) {
        int span2 = r * r - dy * dy;
        dx = 0;
        while ((dx + 1) * (dx + 1) <= span2)
            dx++;
        SDL_RenderDrawLine(ren, cx - dx, cy + dy, cx + dx, cy + dy);
    }
}

int gfx_text(int x, int y, int font, gfx_color c, const char* s)
{
    SDL_Texture* t = font_tex[font ? 1 : 0];
    const int fw = font_w[font ? 1 : 0], fh = font_h[font ? 1 : 0];
    int x0 = x;
    if (!s) return 0;
    SDL_SetTextureColorMod(t, (Uint8)(c >> 16), (Uint8)(c >> 8), (Uint8)c);
    for (; *s; ++s) {
        unsigned char ch = (unsigned char)*s;
        if (ch >= 32 && ch < 127 && ch != ' ') {
            SDL_Rect src = { (ch - 32) * fw, 0, fw, fh };
            SDL_Rect dst = { x, y, fw, fh };
            SDL_RenderCopy(ren, t, &src, &dst);
        }
        x += fw;
    }
    return x - x0;
}

int gfx_text_trunc(int x, int y, int font, gfx_color c, const char* s, int max_w)
{
    char buf[128];
    const int fw = font_w[font ? 1 : 0];
    int max_chars = max_w / fw;
    size_t len;
    if (!s || max_chars <= 0) return 0;
    len = strlen(s);
    if ((int)len <= max_chars)
        return gfx_text(x, y, font, c, s);
    if (max_chars > (int)sizeof(buf) - 1)
        max_chars = (int)sizeof(buf) - 1;
    memcpy(buf, s, (size_t)max_chars);
    buf[max_chars] = 0;
    if (max_chars >= 2)
        buf[max_chars - 1] = '.';
    return gfx_text(x, y, font, c, buf);
}

int gfx_textf(int x, int y, int font, gfx_color c, const char* fmt, ...)
{
    char buf[256];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(buf, sizeof(buf), fmt, ap);
    va_end(ap);
    return gfx_text(x, y, font, c, buf);
}

int gfx_text_w(int font, const char* s)
{
    return s ? (int)strlen(s) * font_w[font ? 1 : 0] : 0;
}

int gfx_font_w(int font) { return font_w[font ? 1 : 0]; }
int gfx_font_h(int font) { return font_h[font ? 1 : 0]; }

void gfx_text_center(int cx, int y, int font, gfx_color c, const char* s)
{
    gfx_text(cx - gfx_text_w(font, s) / 2, y, font, c, s);
}

int gfx_screenshot(const char* path)
{
    SDL_Surface* s = SDL_CreateRGBSurfaceWithFormat(0, GFX_W, GFX_H, 32, SDL_PIXELFORMAT_ARGB8888);
    int ok = 0;
    if (!s)
        return 0;
    SDL_SetRenderTarget(ren, target);
    if (SDL_RenderReadPixels(ren, NULL, SDL_PIXELFORMAT_ARGB8888, s->pixels, s->pitch) == 0)
        ok = SDL_SaveBMP(s, path) == 0;
    SDL_FreeSurface(s);
    return ok;
}
