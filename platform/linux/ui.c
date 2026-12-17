/*
 * ReplicantMiniPeak - Monochrome OLED UI inspired by the original Novation Peak
 * Crisp ice-white / silver-gray on matte black OLED, 1px wireframe frames,
 * live oscilloscope, filter response curve, AHDSR graphs, wavetable previews,
 * 8 voice activity LEDs, and adaptive 640..864 x 480 layout.
 *
 * Copyright (c) 2026 Daniel Rojas Grasset (DanimanX) - MIT License
 */
#include "app.h"
#include "gfx.h"
#include "midi_linux.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

static const char* PAGE_NAMES[PAGE_COUNT] = {
    "PLAY", "SEQ", "OSC", "FLT", "ENV", "LFO", "FX", "PATCH"
};

static const char* ARP_MODE_NAMES[ARP_MODE_COUNT] = {
    "UP", "DOWN", "UP/DN", "CHORD"
};

static const char* CHORD_NAMES[CHORD_COUNT] = {
    "MIN", "MAJ", "MIN7", "MAJ7", "SUS2", "5TH"
};

static const char* NOTE_NAMES[12] = {
    "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"
};

static int is_black_key(int semi)
{
    int m = semi % 12;
    return (m == 1 || m == 3 || m == 6 || m == 8 || m == 10);
}

static void format_note(int midi, char* out, size_t n)
{
    int oct = (midi / 12) - 1;
    snprintf(out, n, "%s%d", NOTE_NAMES[midi % 12], oct);
}

/* ---------- OLED drawing primitives ---------- */

static void oled_box(int x, int y, int w, int h, const char* title, int active)
{
    gfx_color border = active ? OLED_BRIGHT : OLED_DIM;
    gfx_fill(x, y, w, h, OLED_PANEL);
    gfx_rect(x, y, w, h, border);
    /* tiny corner registration ticks */
    gfx_hline(x, y, 4, active ? OLED_BRIGHT : OLED_MID);
    gfx_vline(x, y, 4, active ? OLED_BRIGHT : OLED_MID);
    gfx_hline(x + w - 4, y, 4, active ? OLED_BRIGHT : OLED_MID);
    gfx_vline(x + w - 1, y, 4, active ? OLED_BRIGHT : OLED_MID);
    gfx_hline(x, y + h - 1, 4, active ? OLED_BRIGHT : OLED_MID);
    gfx_vline(x, y + h - 4, 4, active ? OLED_BRIGHT : OLED_MID);
    gfx_hline(x + w - 4, y + h - 1, 4, active ? OLED_BRIGHT : OLED_MID);
    gfx_vline(x + w - 1, y + h - 4, 4, active ? OLED_BRIGHT : OLED_MID);
    if (title && title[0]) {
        int tw = gfx_text_w(FONT_SMALL, title);
        gfx_fill(x + 8, y - 5, tw + 8, 12, active ? OLED_BRIGHT : OLED_BG);
        if (!active)
            gfx_rect(x + 8, y - 5, tw + 8, 12, OLED_DIM);
        gfx_text(x + 12, y - 5, FONT_SMALL, active ? OLED_INV_FG : OLED_TEXT, title);
    }
}

static void draw_bar(int x, int y, int w, int h, float norm, int bipolar, int selected)
{
    int inner_w = w - 2;
    if (norm < 0.0f) norm = 0.0f;
    if (norm > 1.0f) norm = 1.0f;
    gfx_fill(x, y, w, h, selected ? OLED_BG : OLED_WELL);
    gfx_rect(x, y, w, h, selected ? OLED_INV_FG : OLED_DIM);
    if (bipolar) {
        int mid = x + 1 + inner_w / 2;
        int pos = x + 1 + (int)(norm * inner_w + 0.5f);
        int lx = pos < mid ? pos : mid;
        int rx = pos > mid ? pos : mid;
        if (rx > lx)
            gfx_fill(lx, y + 1, rx - lx, h - 2, selected ? OLED_BRIGHT : OLED_TEXT);
        gfx_vline(mid, y, h, selected ? OLED_MID : OLED_MID);
    } else {
        int fw = (int)(norm * inner_w + 0.5f);
        if (fw > 0)
            gfx_fill(x + 1, y + 1, fw, h - 2, selected ? OLED_BRIGHT : OLED_TEXT);
    }
}

/* Single parameter row inside a box */
static void draw_param_row(const rmp_app* app, int x, int y, int w, int h,
                           int p_idx, const char* override_label, int sel, int editing)
{
    char lbl[32], val[32];
    float norm = rmp_param_get_norm(app->synth, p_idx);
    int bip = rmp_param_is_bipolar(p_idx);
    int choices = rmp_param_choice_count(p_idx);
    gfx_color fg = sel ? OLED_INV_FG : OLED_TEXT;
    gfx_color vfg = sel ? OLED_INV_FG : OLED_BRIGHT;

    if (override_label)
        snprintf(lbl, sizeof(lbl), "%s", override_label);
    else
        rmp_param_label(p_idx, lbl, sizeof(lbl));
    rmp_param_format(app->synth, p_idx, val, sizeof(val));

    if (sel) {
        gfx_fill(x, y, w, h, OLED_BRIGHT);
        if (editing)
            gfx_rect(x + 1, y + 1, w - 2, h - 2, OLED_INV_FG);
    }

    int ty = y + (h - gfx_font_h(FONT_SMALL)) / 2;
    gfx_text_trunc(x + 6, ty, FONT_SMALL, fg, lbl, w / 2 - 8);

    int vw = gfx_text_w(FONT_SMALL, val);
    gfx_text_trunc(x + w - vw - 6, ty, FONT_SMALL, vfg, val, w / 2 - 6);

    if (choices == 0 && w >= 170) {
        int bx = x + w / 2 - 12;
        int bw = w - (bx - x) - vw - 14;
        if (bw >= 30) {
            int by = y + (h - 7) / 2;
            draw_bar(bx, by, bw, 7, norm, bip, sel);
        }
    } else if (choices > 0 && sel) {
        gfx_text(x + w - vw - 14, ty, FONT_SMALL, OLED_INV_FG, "<");
    }
}

/* ---------- Parameter table layout for each page ---------- */

static const int OSC_PARAMS[3][8] = {
    { RMP_P_OSC1_SHAPE, RMP_P_OSC1_SHAPE_AMT, RMP_P_OSC1_LEVEL, RMP_P_OSC1_TUNE,
      RMP_P_OSC1_FINE, RMP_P_OSC1_VSYNC, RMP_P_OSC1_SAW_DENSITY, RMP_P_FM12 },
    { RMP_P_OSC2_SHAPE, RMP_P_OSC2_SHAPE_AMT, RMP_P_OSC2_LEVEL, RMP_P_OSC2_TUNE,
      RMP_P_OSC2_FINE, RMP_P_OSC2_VSYNC, RMP_P_OSC2_SAW_DENSITY, RMP_P_FM23 },
    { RMP_P_OSC3_SHAPE, RMP_P_OSC3_SHAPE_AMT, RMP_P_OSC3_LEVEL, RMP_P_OSC3_TUNE,
      RMP_P_OSC3_FINE, RMP_P_OSC3_VSYNC, RMP_P_OSC3_SAW_DENSITY, RMP_P_FM31 },
};
static const char* OSC_LABELS[8] = {
    "WAVE", "SHAPE", "LEVEL", "TUNE", "FINE", "VSYNC", "SAW DENS", "FM ->"
};
static const int OSC_MIX_PARAMS[4] = {
    RMP_P_NOISE_LEVEL, RMP_P_NOISE_TONE, RMP_P_RING_LEVEL, RMP_P_SAW_DENSITY_DETUNE
};
static const char* OSC_MIX_LABELS[4] = {
    "NOISE LVL", "NOISE TONE", "RING MOD", "DENS DET"
};

static const int FLT_PARAMS[8] = {
    RMP_P_FILTER_TYPE, RMP_P_CUTOFF, RMP_P_RESO, RMP_P_FILTER_ENV_AMT,
    RMP_P_KEYTRACK, RMP_P_DRIVE, RMP_P_POST_FILTER_DIST, RMP_P_OSC3_FILTER_MOD
};

static const int ENV_PARAMS[3][6] = {
    { RMP_P_AMP_ATTACK, RMP_P_AMP_HOLD, RMP_P_AMP_DECAY, RMP_P_AMP_SUSTAIN, RMP_P_AMP_RELEASE, RMP_P_AMP_VEL_SENS },
    { RMP_P_FILTER_ATTACK, RMP_P_FILTER_HOLD, RMP_P_FILTER_DECAY, RMP_P_FILTER_SUSTAIN, RMP_P_FILTER_RELEASE, RMP_P_FILTER_VEL_SENS },
    { RMP_P_MOD_ENV2_ATTACK, RMP_P_MOD_ENV2_HOLD, RMP_P_MOD_ENV2_DECAY, RMP_P_MOD_ENV2_SUSTAIN, RMP_P_MOD_ENV2_RELEASE, RMP_P_FILTER_ENV_AMT },
};
static const char* ENV_LABELS[6] = { "ATTACK", "HOLD", "DECAY", "SUSTAIN", "RELEASE", "VEL/AMT" };

static const int LFO_PARAMS[14] = {
    RMP_P_LFO1_SHAPE, RMP_P_LFO1_RATE, RMP_P_LFO1_DEPTH, RMP_P_LFO1_DEST, RMP_P_LFO1_FADE,
    RMP_P_LFO2_SHAPE, RMP_P_LFO2_RATE, RMP_P_LFO2_DEPTH, RMP_P_LFO2_DEST, RMP_P_LFO2_FADE,
    RMP_P_LFO3_SHAPE, RMP_P_LFO3_RATE,
    RMP_P_LFO4_SHAPE, RMP_P_LFO4_RATE
};

static const int FX_PARAMS[14] = {
    RMP_P_DIST, RMP_P_ANIMATE1, RMP_P_ANIMATE2,
    RMP_P_CHORUS_TYPE, RMP_P_CHORUS,
    RMP_P_DELAY_TIME, RMP_P_DELAY_RATIO, RMP_P_DELAY_FEEDBACK, RMP_P_DELAY_MIX,
    RMP_P_REVERB_TYPE, RMP_P_REVERB_SIZE, RMP_P_REVERB_DAMP, RMP_P_REVERB_MOD, RMP_P_REVERB_MIX
};

static const int PLAY_MACROS[4] = {
    RMP_P_CUTOFF, RMP_P_RESO, RMP_P_FILTER_ENV_AMT, RMP_P_REVERB_MIX
};

/* ---------- Top bar, tabs, footer ---------- */

static void draw_header(const rmp_app* app)
{
    char patch[48], fw[32], num[16];
    int unlocked = rmp_is_unlocked(app->synth);
    uint32_t voices = rmp_active_voices(app->synth);
    float peak = rmp_peak_level(app->synth);
    int i, vx, mx;

    gfx_fill(0, 0, GFX_W, 30, OLED_PANEL);
    gfx_hline(0, 30, GFX_W, OLED_MID);

    /* Brand inverted badge */
    gfx_fill(6, 5, 118, 20, OLED_BRIGHT);
    gfx_text(12, 7, FONT_BIG, OLED_INV_FG, "MINIPEAK");

    /* Patch index + name */
    snprintf(num, sizeof(num), "P%02d", rmp_preset_current(app->synth) + 1);
    rmp_patch_name(app->synth, patch, sizeof(patch));
    gfx_rect(132, 5, 36, 20, OLED_MID);
    gfx_text_center(150, 9, FONT_SMALL, OLED_BRIGHT, num);
    gfx_text_trunc(174, 7, FONT_BIG, OLED_BRIGHT, patch, GFX_W - 430);

    /* 8 Voice Activity LEDs (Peak signature row) */
    vx = GFX_W - 244;
    gfx_text(vx - 16, 9, FONT_SMALL, OLED_MID, "V");
    for (i = 0; i < 8; ++i) {
        int cx = vx + i * 11;
        int cy = 15;
        if ((uint32_t)i < voices)
            gfx_circle_fill(cx, cy, 3, OLED_BRIGHT);
        else
            gfx_circle(cx, cy, 3, OLED_DIM);
    }

    /* Peak meter */
    mx = GFX_W - 148;
    draw_bar(mx, 10, 44, 10, peak > 1.0f ? 1.0f : peak, 0, 0);

    /* ECO/HQ pill */
    gfx_rect(GFX_W - 98, 6, 40, 18, OLED_DIM);
    gfx_text_center(GFX_W - 78, 9, FONT_SMALL, OLED_TEXT,
                    rmp_get_eco_mode(app->synth) ? "1X" : "2X");

    /* Firmware badge */
    rmp_firmware_label(app->synth, fw, sizeof(fw));
    if (unlocked) {
        gfx_rect(GFX_W - 54, 6, 48, 18, OLED_MID);
        gfx_text_center(GFX_W - 30, 9, FONT_SMALL, OLED_TEXT,
                        rmp_is_firmware_verified(app->synth) ? "FW OK" : "UNVER");
    } else {
        gfx_fill(GFX_W - 54, 6, 48, 18, OLED_BRIGHT);
        gfx_text_center(GFX_W - 30, 9, FONT_SMALL, OLED_INV_FG, "LOCK");
    }
}

static void draw_tabs(const rmp_app* app)
{
    int y = 32, h = 22, i;
    int tw = GFX_W / PAGE_COUNT;
    gfx_fill(0, y, GFX_W, h, OLED_BG);
    for (i = 0; i < PAGE_COUNT; ++i) {
        int x = i * tw;
        int w = (i == PAGE_COUNT - 1) ? (GFX_W - x) : tw;
        int active = (i == app->page);
        if (active) {
            gfx_fill(x + 2, y + 1, w - 4, h - 2, OLED_BRIGHT);
            gfx_text_center(x + w / 2, y + 6, FONT_SMALL, OLED_INV_FG, PAGE_NAMES[i]);
        } else {
            gfx_rect(x + 2, y + 1, w - 4, h - 2, OLED_DIM);
            gfx_text_center(x + w / 2, y + 6, FONT_SMALL, OLED_MID, PAGE_NAMES[i]);
        }
    }
    gfx_hline(0, y + h, GFX_W, OLED_DIM);
}

static void draw_footer(const rmp_app* app, double now)
{
    int y = GFX_H - 22;
    const char* hint = "L1/R1 PAGE   D-PAD MOVE   A+L/R EDIT   Y+L/R FINE   X NOTE   START ARP   MENU QUIT";
    if (!rmp_is_unlocked(app->synth))
        hint = "PLACE NOVATION PEAK .SYX IN firmware/   PRESS A TO RESCAN   MENU QUIT";
    else if (app->page == PAGE_PLAY)
        hint = "L1/R1 PAGE  D-PAD KEY/MACRO  A PLAY/EDIT  L2/R2 OCT  Y FOCUS  START ARP  SEL PATCH+";
    else if (app->page == PAGE_SEQ)
        hint = "L1/R1 PAGE  L/R STEP  U/D NOTE  A ON/OFF  B ACC  Y TIE  L2/R2 CHORD  SEL CFG  START PLAY";
    else if (app->page == PAGE_LFO)
        hint = "L1/R1 PAGE  SELECT: LFO / MOD MATRIX  A+L/R EDIT  Y+L/R FINE  X NOTE  MENU QUIT";
    else if (app->page == PAGE_PATCH)
        hint = "L1/R1 PAGE  SELECT: PRESETS / SETUP  A LOAD  Y SAVE  X NOTE  MENU QUIT";

    gfx_fill(0, y, GFX_W, 22, OLED_PANEL);
    gfx_hline(0, y, GFX_W, OLED_DIM);
    if (app->toast[0] && now < app->toast_until) {
        gfx_fill(0, y + 1, GFX_W, 21, OLED_BRIGHT);
        gfx_text_center(GFX_W / 2, y + 5, FONT_SMALL, OLED_INV_FG, app->toast);
    } else {
        gfx_text_center(GFX_W / 2, y + 5, FONT_SMALL, OLED_MID, hint);
    }
}

/* ---------- Locked firmware screen ---------- */

static void draw_locked(const rmp_app* app)
{
    int bw = GFX_W - 80;
    int bh = 250;
    int bx = (GFX_W - bw) / 2;
    int by = 115;

    oled_box(bx, by, bw, bh, "FIRMWARE GATE", 1);

    /* Minimalist Peak mountain glyph */
    {
        int cx = GFX_W / 2, py = by + 62;
        gfx_line(cx - 56, py + 18, cx - 22, py - 18, OLED_BRIGHT);
        gfx_line(cx - 22, py - 18, cx - 2,  py + 4,  OLED_BRIGHT);
        gfx_line(cx - 2,  py + 4,  cx + 22, py - 24, OLED_BRIGHT);
        gfx_line(cx + 22, py - 24, cx + 56, py + 18, OLED_BRIGHT);
        gfx_hline(cx - 64, py + 18, 128, OLED_MID);
    }

    gfx_text_center(GFX_W / 2, by + 100, FONT_BIG, OLED_BRIGHT, "ENGINE LOCKED - FIRMWARE REQUIRED");
    gfx_text_center(GFX_W / 2, by + 132, FONT_SMALL, OLED_TEXT,
                    "Copy a genuine Novation Peak firmware image (.syx) into:");
    gfx_text_center(GFX_W / 2, by + 150, FONT_SMALL, OLED_BRIGHT,
                    "replicantminipeak/firmware/");
    gfx_text_center(GFX_W / 2, by + 174, FONT_SMALL, OLED_MID,
                    "Or launch with:  --firmware /path/to/peak-firmware.syx");
    if (app->fw_status[0])
        gfx_text_center(GFX_W / 2, by + 198, FONT_SMALL, OLED_MID, app->fw_status);

    gfx_fill(GFX_W / 2 - 90, by + 218, 180, 20, OLED_BRIGHT);
    gfx_text_center(GFX_W / 2, by + 222, FONT_SMALL, OLED_INV_FG, "[A] RESCAN FIRMWARE");
}

/* ---------- Page 0: PLAY (home performance OLED) ---------- */

static void draw_page_play(const rmp_app* app)
{
    int pad = 10;
    int top = 66;
    int left_w = (GFX_W - pad * 3) * 58 / 100;
    int right_x = pad * 2 + left_w;
    int right_w = GFX_W - right_x - pad;

    /* Oscilloscope box */
    oled_box(pad, top, left_w, 168, "OSCILLOSCOPE", app->play_focus == 0);
    {
        int sx = pad + 10, sy = top + 16, sw = left_w - 20, sh = 140;
        int mid = sy + sh / 2;
        int i, prev_x = sx, prev_y = mid;
        gfx_dashed_hline(sx, mid, sw, OLED_DIM);
        gfx_dashed_hline(sx, sy + sh / 4, sw, OLED_DIM);
        gfx_dashed_hline(sx, sy + 3 * sh / 4, sw, OLED_DIM);
        gfx_dashed_vline(sx + sw / 4, sy, sh, OLED_DIM);
        gfx_dashed_vline(sx + sw / 2, sy, sh, OLED_DIM);
        gfx_dashed_vline(sx + 3 * sw / 4, sy, sh, OLED_DIM);

        {
            float peak_s = 0.0f, gain = 1.6f;
            for (i = 0; i < RMP_SCOPE_LEN; ++i) {
                float a = fabsf(app->scope[i]);
                if (a > peak_s) peak_s = a;
            }
            if (peak_s > 0.005f && peak_s < 0.45f)
                gain = 0.72f / peak_s;
            if (gain > 12.0f) gain = 12.0f;
            for (i = 0; i < RMP_SCOPE_LEN; ++i) {
                int x = sx + i * sw / (RMP_SCOPE_LEN - 1);
                float v = app->scope[i] * gain;
                int y;
                if (v > 1.0f) v = 1.0f;
                if (v < -1.0f) v = -1.0f;
                y = mid - (int)(v * (sh * 0.44f));
                if (i > 0)
                    gfx_line(prev_x, prev_y, x, y, OLED_BRIGHT);
                prev_x = x;
                prev_y = y;
            }
        }
    }

    /* Quick macros & Arp status box */
    oled_box(right_x, top, right_w, 168, "PERFORMANCE", app->play_focus == 1);
    {
        int i;
        for (i = 0; i < 4; ++i) {
            int sel = (app->play_focus == 1 && app->cursor[PAGE_PLAY] == i);
            draw_param_row(app, right_x + 6, top + 16 + i * 24, right_w - 12, 22,
                           PLAY_MACROS[i], NULL, sel, 1);
        }
        /* Arp compact strip */
        {
            char rn[8], line[64];
            int ay = top + 120;
            format_note(app->arp_root, rn, sizeof(rn));
            gfx_hline(right_x + 8, ay - 4, right_w - 16, OLED_DIM);
            snprintf(line, sizeof(line), "ARP:%s  %dBPM  %s  %s(%s)",
                     app->arp_on ? "ON " : "OFF",
                     (int)app->arp_bpm,
                     ARP_MODE_NAMES[app->arp_mode],
                     rn,
                     CHORD_NAMES[app->arp_chord]);
            gfx_text_trunc(right_x + 10, ay, FONT_SMALL,
                           app->arp_on ? OLED_BRIGHT : OLED_MID, line, right_w - 20);
            /* 16-step arp indicator bar */
            int stw = (right_w - 24) / 16;
            for (i = 0; i < 16; ++i) {
                int bx = right_x + 10 + i * stw;
                int act = (app->arp_on && i == app->arp_step);
                gfx_fill(bx, ay + 18, stw - 2, 10, act ? OLED_BRIGHT : ((i & 3) == 0 ? OLED_MID : OLED_DIM));
            }
            /* Arp edit rows hint */
            gfx_text(right_x + 10, ay + 32, FONT_SMALL, OLED_MID,
                     "START:ARP  B:MODE  U/D:OCT");
        }
    }

    /* 2-octave monochrome virtual keyboard */
    oled_box(pad, top + 180, GFX_W - pad * 2, 146, "KEYBOARD", app->play_focus == 0);
    {
        int kx = pad + 14, ky = top + 200;
        int kw = GFX_W - pad * 2 - 28;
        int kh = 104;
        int white_count = 14;
        int ww = kw / white_count;
        int bw = (ww * 6) / 10;
        int bh = (kh * 60) / 100;
        int wi = 0, semi;
        char rn[8];

        /* White keys first */
        for (semi = 0; semi < 24; ++semi) {
            if (is_black_key(semi)) continue;
            int x = kx + wi * ww;
            int midi = (app->play_octave + 1) * 12 + semi;
            int sel = (app->play_focus == 0 && semi == app->play_key);
            int held = (app->preview_note == midi);
            gfx_fill(x, ky, ww - 2, kh, (held || sel) ? OLED_BRIGHT : OLED_WELL);
            gfx_rect(x, ky, ww - 2, kh, sel ? OLED_BRIGHT : OLED_TEXT);
            if ((semi % 12) == 0) {
                format_note(midi, rn, sizeof(rn));
                gfx_text_center(x + (ww - 2) / 2, ky + kh - 16, FONT_SMALL,
                                (held || sel) ? OLED_INV_FG : OLED_MID, rn);
            }
            wi++;
        }
        /* Black keys on top */
        wi = 0;
        for (semi = 0; semi < 24; ++semi) {
            if (!is_black_key(semi)) { wi++; continue; }
            int x = kx + wi * ww - bw / 2 - 1;
            int midi = (app->play_octave + 1) * 12 + semi;
            int sel = (app->play_focus == 0 && semi == app->play_key);
            int held = (app->preview_note == midi);
            gfx_fill(x, ky, bw, bh, held ? OLED_BRIGHT : (sel ? OLED_TEXT : OLED_BG));
            gfx_rect(x, ky, bw, bh, sel ? OLED_BRIGHT : OLED_MID);
        }

        /* Status line under keyboard */
        format_note((app->play_octave + 1) * 12 + app->play_key, rn, sizeof(rn));
        gfx_textf(kx, ky + kh + 8, FONT_SMALL, OLED_TEXT,
                  "NOTE: %s   OCT: C%d..B%d   POLY: %d/%d   VOICES: %u",
                  rn, app->play_octave, app->play_octave + 1,
                  (int)rmp_param_get(app->synth, RMP_P_POLYPHONY),
                  rmp_get_max_poly(app->synth),
                  rmp_active_voices(app->synth));
    }

    /* Bottom info strip (Animate + MIDI) */
    {
        rmp_midi_port_info ports[2];
        int np = midi_linux_ports(ports, 2);
        char mstr[80];
        if (np > 0) snprintf(mstr, sizeof(mstr), "MIDI: %s%s", ports[0].name, np > 1 ? " (+)" : "");
        else snprintf(mstr, sizeof(mstr), "MIDI: NONE (PLUG USB-C OTG)");
        gfx_text(pad, GFX_H - 44, FONT_SMALL, OLED_MID, mstr);
        gfx_textf(GFX_W - 220, GFX_H - 44, FONT_SMALL, OLED_MID,
                  "ANIM1:%d  ANIM2:%d  CH:%s",
                  rmp_param_get(app->synth, RMP_P_ANIMATE1) > 0.5f ? 1 : 0,
                  rmp_param_get(app->synth, RMP_P_ANIMATE2) > 0.5f ? 1 : 0,
                  app->midi_channel == 0 ? "ALL" : "");
        if (app->midi_channel > 0)
            gfx_textf(GFX_W - 46, GFX_H - 44, FONT_SMALL, OLED_TEXT, "%d", (int)app->midi_channel);
    }
}

/* ---------- Page 1: SEQ (16-step polyphonic-chord sequencer) ---------- */

static const char* SEQ_CHORD_SHORT[CHORD_COUNT + 1] = {
    ".", "m", "M", "m7", "M7", "s2", "5"
};
static const char* SEQ_CHORD_LONG[CHORD_COUNT + 1] = {
    "NOTE", "MIN", "MAJ", "MIN7", "MAJ7", "SUS2", "5TH"
};

static void draw_page_seq(const rmp_app* app)
{
    int pad = 10, top = 66;
    int bw = GFX_W - pad * 2;
    int pidx = app->seq_pat % RMP_SEQ_PATTERNS;
    const rmp_seq_pattern* pat = &app->seq_pats[pidx];
    int cur = app->cursor[PAGE_SEQ] & 15;
    int i;

    /* Top pattern & transport settings bar */
    oled_box(pad, top, bw, 56, "PATTERN & TRANSPORT", app->seq_focus == 1);
    {
        const char* labels[7] = { "PAT", "BPM", "LEN", "SWG", "GATE", "GEN", "CLR" };
        char vals[7][16];
        int cw = (bw - 20) / 7;
        snprintf(vals[0], sizeof(vals[0]), "%d/%d", pidx + 1, RMP_SEQ_PATTERNS);
        snprintf(vals[1], sizeof(vals[1]), "%d", (int)app->arp_bpm);
        snprintf(vals[2], sizeof(vals[2]), "%u", pat->length);
        snprintf(vals[3], sizeof(vals[3]), "%u%%", pat->swing);
        snprintf(vals[4], sizeof(vals[4]), "%u%%", pat->gate);
        snprintf(vals[5], sizeof(vals[5]), "ROLL");
        snprintf(vals[6], sizeof(vals[6]), "WIPE");

        for (i = 0; i < 7; ++i) {
            int cx = pad + 10 + i * cw;
            int w = cw - 6;
            int sel = (app->seq_focus == 1 && app->seq_cfg_col == i);
            gfx_fill(cx, top + 16, w, 30, sel ? OLED_BRIGHT : OLED_BG);
            gfx_rect(cx, top + 16, w, 30, sel ? OLED_BRIGHT : OLED_DIM);
            gfx_text_center(cx + w / 2, top + 19, FONT_SMALL, sel ? OLED_INV_FG : OLED_MID, labels[i]);
            gfx_text_center(cx + w / 2, top + 31, FONT_SMALL, sel ? OLED_INV_FG : OLED_BRIGHT, vals[i]);
        }
    }

    /* Main 16-step pitch & gate grid */
    oled_box(pad, top + 68, bw, 236, "16-STEP SEQUENCER", app->seq_focus == 0);
    {
        int gx = pad + 38;
        int gw = bw - 48;
        int col_w = gw / 16;
        int hdr_y = top + 84;
        int bar_y = top + 106;
        int bar_h = 112;
        int note_y = top + 224;
        int chd_y  = top + 240;
        int on_y   = top + 256;
        int acc_y  = top + 271;
        int tie_y  = top + 286;
        int len = pat->length < 1 ? 1 : (pat->length > 16 ? 16 : pat->length);

        /* Status pill on top-right of sequencer box */
        {
            char stxt[32];
            snprintf(stxt, sizeof(stxt), "%s  %02d/%02d",
                     app->seq_on ? "RUN " : "STOP",
                     (int)app->seq_step + 1, len);
            gfx_fill(pad + bw - 102, top + 63, 94, 12, app->seq_on ? OLED_BRIGHT : OLED_BG);
            if (!app->seq_on) gfx_rect(pad + bw - 102, top + 63, 94, 12, OLED_DIM);
            gfx_text_center(pad + bw - 55, top + 63, FONT_SMALL,
                            app->seq_on ? OLED_INV_FG : OLED_MID, stxt);
        }

        /* Left row legends */
        gfx_text(pad + 10, bar_y + 2,          FONT_SMALL, OLED_MID, "C5");
        gfx_text(pad + 10, bar_y + bar_h / 2 - 5, FONT_SMALL, OLED_MID, "C3");
        gfx_text(pad + 10, bar_y + bar_h - 12, FONT_SMALL, OLED_MID, "C1");
        gfx_text(pad + 10, note_y, FONT_SMALL, OLED_MID, "NOTE");
        gfx_text(pad + 10, chd_y,  FONT_SMALL, OLED_MID, "CHD");
        gfx_text(pad + 10, on_y,   FONT_SMALL, OLED_MID, "ON");
        gfx_text(pad + 10, acc_y,  FONT_SMALL, OLED_MID, "ACC");
        gfx_text(pad + 10, tie_y,  FONT_SMALL, OLED_MID, "TIE");

        /* Pitch guide lines */
        gfx_dashed_hline(gx, bar_y, gw, OLED_DIM);
        gfx_dashed_hline(gx, bar_y + bar_h / 4, gw, OLED_DIM);
        gfx_dashed_hline(gx, bar_y + bar_h / 2, gw, OLED_DIM);
        gfx_dashed_hline(gx, bar_y + 3 * bar_h / 4, gw, OLED_DIM);
        gfx_hline(gx, bar_y + bar_h, gw, OLED_DIM);

        for (i = 0; i < 16; ++i) {
            int cx = gx + i * col_w;
            int w = col_w - 3;
            const rmp_seq_step* st = &pat->steps[i];
            int in_len = (i < len);
            int sel = (app->seq_focus == 0 && cur == i);
            int play = (app->seq_on && app->seq_step == i && in_len);
            char sn[4], nn[8];
            int norm_note;
            int bh, by;

            /* 4-beat group separator */
            if (i > 0 && (i & 3) == 0)
                gfx_dashed_vline(cx - 2, hdr_y, tie_y + 12 - hdr_y, OLED_DIM);

            /* Step selection highlight frame */
            if (sel)
                gfx_rect(cx - 1, hdr_y - 1, w + 2, tie_y + 14 - hdr_y, OLED_BRIGHT);

            /* Step number header */
            snprintf(sn, sizeof(sn), "%02d", i + 1);
            if (play) {
                gfx_fill(cx, hdr_y, w, 14, OLED_BRIGHT);
                gfx_text_center(cx + w / 2, hdr_y + 1, FONT_SMALL, OLED_INV_FG, sn);
            } else {
                gfx_fill(cx, hdr_y, w, 14, (i & 3) == 0 ? OLED_WELL : OLED_BG);
                gfx_text_center(cx + w / 2, hdr_y + 1, FONT_SMALL,
                                in_len ? (sel ? OLED_BRIGHT : OLED_MID) : OLED_DIM, sn);
            }

            /* Pitch bar (MIDI 24..72 maps across bar_h; clamped 24..96) */
            norm_note = (int)st->note - 24;
            if (norm_note < 0) norm_note = 0;
            if (norm_note > 60) norm_note = 60;
            bh = 8 + norm_note * (bar_h - 10) / 60;
            by = bar_y + bar_h - bh;

            if (st->active && in_len) {
                gfx_fill(cx + 2, by, w - 4, bh, (play || sel) ? OLED_BRIGHT : OLED_TEXT);
                if (st->accent)
                    gfx_fill(cx + 1, by - 3, w - 2, 3, OLED_BRIGHT);
                if (st->tie && i < len - 1)
                    gfx_fill(cx + w - 2, by + 2, 5, 4, OLED_BRIGHT);
            } else if (in_len) {
                gfx_rect(cx + 2, by, w - 4, 6, sel ? OLED_MID : OLED_DIM);
            } else {
                gfx_hline(cx + 3, bar_y + bar_h - 2, w - 6, OLED_DIM);
            }

            /* Note text */
            if (st->active && in_len)
                format_note(st->note, nn, sizeof(nn));
            else
                snprintf(nn, sizeof(nn), "---");
            gfx_text_center(cx + w / 2, note_y, FONT_SMALL,
                            (st->active && in_len) ? (sel ? OLED_BRIGHT : OLED_TEXT) : OLED_DIM, nn);

            /* Chord tag */
            {
                int ci = (st->chord <= CHORD_COUNT) ? st->chord : 0;
                gfx_text_center(cx + w / 2, chd_y, FONT_SMALL,
                                (ci > 0 && st->active && in_len) ? OLED_BRIGHT : OLED_DIM,
                                SEQ_CHORD_SHORT[ci]);
            }

            /* ON / ACC / TIE monochrome indicator blocks */
            gfx_fill(cx + w / 2 - 4, on_y + 2, 8, 7,
                     (st->active && in_len) ? (play ? OLED_BRIGHT : OLED_TEXT) : OLED_DIM);
            gfx_fill(cx + w / 2 - 4, acc_y + 2, 8, 7,
                     (st->accent && st->active && in_len) ? OLED_BRIGHT : OLED_WELL);
            if (!st->accent || !st->active)
                gfx_rect(cx + w / 2 - 4, acc_y + 2, 8, 7, OLED_DIM);
            gfx_fill(cx + w / 2 - 4, tie_y + 2, 8, 7,
                     (st->tie && in_len) ? OLED_BRIGHT : OLED_WELL);
            if (!st->tie)
                gfx_rect(cx + w / 2 - 4, tie_y + 2, 8, 7, OLED_DIM);
        }
    }

    /* Bottom step inspector */
    oled_box(pad, top + 316, bw, 58, "STEP INSPECTOR", 0);
    {
        const rmp_seq_step* st = &pat->steps[cur];
        char nn[8];
        int ci = (st->chord <= CHORD_COUNT) ? st->chord : 0;
        format_note(st->note, nn, sizeof(nn));
        gfx_textf(pad + 14, top + 334, FONT_BIG, OLED_BRIGHT,
                  "STEP %02d   %s (%u)   %s   %s   ACC:%s   TIE:%s",
                  cur + 1, nn, st->note, SEQ_CHORD_LONG[ci],
                  st->active ? "ON " : "OFF",
                  st->accent ? "ON " : "OFF",
                  st->tie ? "ON " : "OFF");
        gfx_text(pad + 14, top + 356, FONT_SMALL, OLED_MID,
                 "HOLD A+U/D: OCTAVE   L2/R2: VOICING   X: AUDITION   SELECT: PATTERN SETTINGS");
    }
}

/* ---------- Page 2: OSC (3 NCOs + wavetable preview + MIX) ---------- */

static void draw_page_osc(rmp_app* app)
{
    int pad = 10, top = 66;
    int col_w = (GFX_W - pad * 4) / 3;
    int col, r;
    const char* titles[3] = { "OSC 1", "OSC 2", "OSC 3" };
    int cur = app->cursor[PAGE_OSC]; /* 0..23 = 3x8 osc params, 24..27 = mix */

    for (col = 0; col < 3; ++col) {
        int x = pad + col * (col_w + pad);
        int active_col = (cur < 24 && cur / 8 == col);
        oled_box(x, top, col_w, 294, titles[col], active_col);

        /* Miniature live wavetable waveform preview */
        {
            int wx = x + 10, wy = top + 16, ww = col_w - 20, wh = 54;
            int mid = wy + wh / 2;
            int table = (int)(rmp_param_get(app->synth, OSC_PARAMS[col][0]) + 0.5f);
            float shape = rmp_param_get(app->synth, OSC_PARAMS[col][1]);
            int i, px = wx, py = mid;
            gfx_fill(wx, wy, ww, wh, OLED_BG);
            gfx_rect(wx, wy, ww, wh, OLED_DIM);
            gfx_dashed_hline(wx, mid, ww, OLED_DIM);
            rmp_eval_wave(app->synth, table, shape, app->wave_buf, 64);
            for (i = 0; i < 64; ++i) {
                int gx = wx + i * ww / 63;
                int gy = mid - (int)(app->wave_buf[i] * (wh * 0.42f));
                if (i > 0) gfx_line(px, py, gx, gy, active_col ? OLED_BRIGHT : OLED_TEXT);
                px = gx; py = gy;
            }
        }

        for (r = 0; r < 8; ++r) {
            int idx = col * 8 + r;
            draw_param_row(app, x + 5, top + 78 + r * 26, col_w - 10, 24,
                           OSC_PARAMS[col][r], OSC_LABELS[r], cur == idx, 1);
        }
    }

    /* Mixer / FM / Density Detune bar */
    oled_box(pad, top + 306, GFX_W - pad * 2, 74, "MIXER & DENSITY", cur >= 24);
    {
        int mw = (GFX_W - pad * 2 - 20) / 2;
        for (r = 0; r < 4; ++r) {
            int mx = pad + 8 + (r % 2) * (mw + 4);
            int my = top + 322 + (r / 2) * 26;
            draw_param_row(app, mx, my, mw, 24, OSC_MIX_PARAMS[r], OSC_MIX_LABELS[r], cur == 24 + r, 1);
        }
    }
}

/* ---------- Page 2: FLT (live filter response curve + drive) ---------- */

static float eval_filter_mag(int ftype, float fc_norm, float reso, float f_norm)
{
    /* Visual approximation of LP/BP/HP 12/24 dB magnitude curve */
    float ratio = powf(2.0f, (f_norm - fc_norm) * 7.5f);
    float q = 0.707f + reso * 5.5f;
    float r2 = ratio * ratio;
    float denom = sqrtf((1.0f - r2) * (1.0f - r2) + (ratio / q) * (ratio / q));
    float mag = 1.0f;
    if (denom < 0.08f) denom = 0.08f;
    switch (ftype) {
        case 0: mag = 1.0f / denom; break;                      /* LP 12 */
        case 1: mag = 1.0f / (denom * sqrtf(1.0f + r2)); break; /* LP 24 */
        case 2: mag = (ratio / q) / denom; break;               /* BP 12 */
        case 3: mag = r2 / denom; break;                        /* HP 24 */
        case 4: mag = (ratio / q) / (denom * denom) * 0.8f; break; /* BP 24 */
        case 5: mag = r2 / (denom + 0.1f); break;               /* HP 12 */
        default: break;
    }
    return mag;
}

static void draw_page_flt(const rmp_app* app)
{
    int pad = 10, top = 66;
    int gw = GFX_W - pad * 2;
    int gh = 154;
    int cur = app->cursor[PAGE_FLT];

    oled_box(pad, top, gw, gh, "FILTER RESPONSE (OTA)", 1);
    {
        int x = pad + 14, y = top + 16, w = gw - 28, h = gh - 28;
        int ftype = (int)(rmp_param_get(app->synth, RMP_P_FILTER_TYPE) + 0.5f);
        float fc = rmp_param_get_norm(app->synth, RMP_P_CUTOFF);
        float reso = rmp_param_get_norm(app->synth, RMP_P_RESO);
        int i, px = x, py = y + h - 4;
        int cx = x + (int)(fc * w);

        for (i = 1; i < 4; ++i)
            gfx_dashed_hline(x, y + i * h / 4, w, OLED_DIM);
        for (i = 1; i < 6; ++i)
            gfx_dashed_vline(x + i * w / 6, y, h, OLED_DIM);
        gfx_vline(cx, y, h, OLED_MID);

        for (i = 0; i <= 128; ++i) {
            float fn = (float)i / 128.0f;
            float m = eval_filter_mag(ftype, fc, reso, fn);
            float db = 20.0f * log10f(m > 0.001f ? m : 0.001f);
            float yn = (db + 36.0f) / 54.0f; /* -36 dB .. +18 dB */
            int gx = x + i * w / 128;
            int gy;
            if (yn < 0.0f) yn = 0.0f;
            if (yn > 1.0f) yn = 1.0f;
            gy = y + h - (int)(yn * (h - 6)) - 3;
            if (i > 0) gfx_line(px, py, gx, gy, OLED_BRIGHT);
            px = gx; py = gy;
        }
        gfx_text(x + 4, y + 2, FONT_SMALL, OLED_MID, "+18dB");
        gfx_text(x + 4, y + h - 14, FONT_SMALL, OLED_MID, "-36dB");
        gfx_text(x + w - 42, y + h - 14, FONT_SMALL, OLED_MID, "20kHz");
    }

    oled_box(pad, top + gh + 12, gw, 210, "FILTER & OVERDRIVE", 1);
    {
        int i;
        int cw = (gw - 24) / 2;
        for (i = 0; i < 8; ++i) {
            int cx = pad + 8 + (i % 2) * (cw + 8);
            int cy = top + gh + 32 + (i / 2) * 42;
            draw_param_row(app, cx, cy, cw, 34, FLT_PARAMS[i], NULL, cur == i, 1);
        }
    }
}

/* ---------- Page 3: ENV (3 AHDSR envelopes + live contour graphs) ---------- */

static void draw_env_graph(int x, int y, int w, int h, float a, float hd, float d, float s, float r, int active)
{
    int pad = 6;
    int iw = w - pad * 2, ih = h - pad * 2;
    int bx = x + pad, by = y + pad;
    int bot = by + ih;
    int x0 = bx;
    int x1 = x0 + (int)(a * iw * 0.24f);
    int x2 = x1 + (int)(hd * iw * 0.14f);
    int x3 = x2 + (int)(d * iw * 0.24f);
    int x4 = x3 + (int)(iw * 0.14f);
    int x5 = x4 + (int)(r * iw * 0.24f);
    int ys = bot - (int)(s * ih);
    gfx_color c = active ? OLED_BRIGHT : OLED_TEXT;

    gfx_fill(x, y, w, h, OLED_BG);
    gfx_rect(x, y, w, h, OLED_DIM);
    gfx_dashed_hline(bx, ys, iw, OLED_DIM);
    gfx_line(x0, bot, x1, by, c);
    gfx_line(x1, by,  x2, by, c);
    gfx_line(x2, by,  x3, ys, c);
    gfx_line(x3, ys,  x4, ys, c);
    gfx_line(x4, ys,  x5, bot, c);
    gfx_circle_fill(x1, by, 2, c);
    gfx_circle_fill(x3, ys, 2, c);
    gfx_circle_fill(x5, bot, 2, c);
}

static void draw_page_env(const rmp_app* app)
{
    int pad = 10, top = 66;
    int col_w = (GFX_W - pad * 4) / 3;
    const char* titles[3] = { "AMP ENV", "MOD ENV 1 (FLT)", "MOD ENV 2" };
    int cur = app->cursor[PAGE_ENV]; /* 0..17 */
    int col, r;

    for (col = 0; col < 3; ++col) {
        int x = pad + col * (col_w + pad);
        int active = (cur / 6 == col);
        float a  = rmp_param_get_norm(app->synth, ENV_PARAMS[col][0]);
        float hd = rmp_param_get_norm(app->synth, ENV_PARAMS[col][1]);
        float d  = rmp_param_get_norm(app->synth, ENV_PARAMS[col][2]);
        float s  = rmp_param_get_norm(app->synth, ENV_PARAMS[col][3]);
        float rl = rmp_param_get_norm(app->synth, ENV_PARAMS[col][4]);

        oled_box(x, top, col_w, 376, titles[col], active);
        draw_env_graph(x + 10, top + 18, col_w - 20, 118, a, hd, d, s, rl, active);
        for (r = 0; r < 6; ++r) {
            draw_param_row(app, x + 6, top + 150 + r * 35, col_w - 12, 30,
                           ENV_PARAMS[col][r], ENV_LABELS[r], cur == col * 6 + r, 1);
        }
    }
}

/* ---------- Page 4: LFO / MOD MATRIX ---------- */

static void draw_lfo_icon(int x, int y, int w, int h, int shape, int active)
{
    int mid = y + h / 2, i, px = x, py = mid;
    gfx_color c = active ? OLED_BRIGHT : OLED_TEXT;
    gfx_fill(x, y, w, h, OLED_BG);
    gfx_rect(x, y, w, h, OLED_DIM);
    for (i = 0; i <= 48; ++i) {
        float p = (float)i / 48.0f;
        float v = 0.0f;
        int gx = x + i * w / 48, gy;
        switch (shape) {
            case 0: v = sinf(p * 2.0f * (float)M_PI); break;
            case 1: v = (p < 0.25f) ? p * 4.0f : (p < 0.75f ? 2.0f - p * 4.0f : p * 4.0f - 4.0f); break;
            case 2: v = 2.0f * p - 1.0f; break;
            case 3: v = (p < 0.5f) ? 1.0f : -1.0f; break;
            default: {
                static const float sh[8] = { 0.4f, -0.7f, 0.9f, 0.1f, -0.3f, 0.6f, -0.9f, 0.2f };
                v = sh[(int)(p * 7.99f)];
                break;
            }
        }
        gy = mid - (int)(v * (h * 0.38f));
        if (i > 0) gfx_line(px, py, gx, gy, c);
        px = gx; py = gy;
    }
}

static void draw_page_lfo(const rmp_app* app)
{
    int pad = 10, top = 66;
    if (!app->show_mod) {
        int cw = (GFX_W - pad * 3) / 2;
        int cur = app->cursor[PAGE_LFO]; /* 0..13 */
        int i;

        oled_box(pad, top, cw, 232, "LFO 1 (VOICE)", cur < 5);
        draw_lfo_icon(pad + 10, top + 16, cw - 20, 44,
                      (int)rmp_param_get(app->synth, RMP_P_LFO1_SHAPE), cur < 5);
        for (i = 0; i < 5; ++i)
            draw_param_row(app, pad + 6, top + 68 + i * 31, cw - 12, 27, LFO_PARAMS[i], NULL, cur == i, 1);

        oled_box(pad * 2 + cw, top, cw, 232, "LFO 2 (VOICE)", cur >= 5 && cur < 10);
        draw_lfo_icon(pad * 2 + cw + 10, top + 16, cw - 20, 44,
                      (int)rmp_param_get(app->synth, RMP_P_LFO2_SHAPE), cur >= 5 && cur < 10);
        for (i = 0; i < 5; ++i)
            draw_param_row(app, pad * 2 + cw + 6, top + 68 + i * 31, cw - 12, 27, LFO_PARAMS[5 + i], NULL, cur == 5 + i, 1);

        oled_box(pad, top + 244, cw, 130, "LFO 3 (GLOBAL)", cur == 10 || cur == 11);
        draw_param_row(app, pad + 6, top + 266, cw - 12, 34, RMP_P_LFO3_SHAPE, "SHAPE", cur == 10, 1);
        draw_param_row(app, pad + 6, top + 312, cw - 12, 34, RMP_P_LFO3_RATE, "RATE", cur == 11, 1);

        oled_box(pad * 2 + cw, top + 244, cw, 130, "LFO 4 (GLOBAL)", cur >= 12);
        draw_param_row(app, pad * 2 + cw + 6, top + 266, cw - 12, 34, RMP_P_LFO4_SHAPE, "SHAPE", cur == 12, 1);
        draw_param_row(app, pad * 2 + cw + 6, top + 312, cw - 12, 34, RMP_P_LFO4_RATE, "RATE", cur == 13, 1);
    } else {
        /* 16-slot Modulation Matrix */
        int bw = GFX_W - pad * 2;
        int cur = app->cursor[PAGE_LFO] & 15;
        int sc = app->scroll[PAGE_LFO];
        int visible = 12, r;
        int col_x[5];
        col_x[0] = pad + 10;
        col_x[1] = pad + 44;
        col_x[2] = pad + 44 + (bw - 120) / 4;
        col_x[3] = pad + 44 + (bw - 120) / 2;
        col_x[4] = pad + bw - 124;

        oled_box(pad, top, bw, 376, "MOD MATRIX (16 SLOTS)", 1);
        gfx_text(col_x[0], top + 16, FONT_SMALL, OLED_MID, "#");
        gfx_text(col_x[1], top + 16, FONT_SMALL, OLED_MID, "SOURCE 1");
        gfx_text(col_x[2], top + 16, FONT_SMALL, OLED_MID, "SOURCE 2");
        gfx_text(col_x[3], top + 16, FONT_SMALL, OLED_MID, "DESTINATION");
        gfx_text(col_x[4], top + 16, FONT_SMALL, OLED_MID, "DEPTH");
        gfx_hline(pad + 6, top + 32, bw - 12, OLED_DIM);

        for (r = 0; r < visible && sc + r < RMP_MOD_SLOTS; ++r) {
            int slot = sc + r;
            int ry = top + 38 + r * 27;
            int s1 = 0, s2 = 0, dst = 0;
            float depth = 0.0f;
            char ls1[24], ls2[24], ldst[28], dp[16];
            int sel = (slot == cur);
            int c;

            rmp_mod_get(app->synth, slot, &s1, &s2, &depth, &dst);
            rmp_mod_source_label(s1, ls1, sizeof(ls1));
            rmp_mod_source_label(s2, ls2, sizeof(ls2));
            rmp_mod_dest_label(dst, ldst, sizeof(ldst));
            snprintf(dp, sizeof(dp), "%+d%%", (int)(depth * 100.0f + (depth >= 0 ? 0.5f : -0.5f)));

            if (sel) gfx_fill(pad + 6, ry, bw - 12, 24, OLED_WELL);
            gfx_textf(col_x[0], ry + 6, FONT_SMALL, sel ? OLED_BRIGHT : OLED_MID, "%02d", slot + 1);

            for (c = 0; c < 4; ++c) {
                int cx = col_x[c + 1];
                int cw = (c < 3) ? (col_x[c + 2] - cx - 6) : 108;
                int csel = (sel && app->sub_col == c);
                const char* txt = (c == 0) ? ls1 : (c == 1) ? ls2 : (c == 2) ? ldst : dp;
                if (csel) gfx_fill(cx - 3, ry + 2, cw + 4, 20, OLED_BRIGHT);
                gfx_text_trunc(cx, ry + 6, FONT_SMALL,
                               csel ? OLED_INV_FG : (fabsf(depth) > 0.001f ? OLED_TEXT : OLED_MID),
                               txt, cw);
            }
        }
    }
}

/* ---------- Page 5: FX ---------- */

static void draw_page_fx(const rmp_app* app)
{
    int pad = 10, top = 66;
    int cw = (GFX_W - pad * 3) / 2;
    int cur = app->cursor[PAGE_FX]; /* 0..13 */

    oled_box(pad, top, cw, 160, "DISTORTION & ANIMATE", cur < 3);
    draw_param_row(app, pad + 6, top + 22, cw - 12, 34, RMP_P_DIST, "GLOBAL DIST", cur == 0, 1);
    draw_param_row(app, pad + 6, top + 66, cw - 12, 34, RMP_P_ANIMATE1, "ANIMATE 1", cur == 1, 1);
    draw_param_row(app, pad + 6, top + 110, cw - 12, 34, RMP_P_ANIMATE2, "ANIMATE 2", cur == 2, 1);

    oled_box(pad * 2 + cw, top, cw, 160, "CHORUS (BBD / ENS)", cur == 3 || cur == 4);
    draw_param_row(app, pad * 2 + cw + 6, top + 28, cw - 12, 38, RMP_P_CHORUS_TYPE, "TYPE", cur == 3, 1);
    draw_param_row(app, pad * 2 + cw + 6, top + 82, cw - 12, 38, RMP_P_CHORUS, "LEVEL", cur == 4, 1);

    oled_box(pad, top + 174, cw, 200, "STEREO TAPE DELAY", cur >= 5 && cur <= 8);
    draw_param_row(app, pad + 6, top + 196, cw - 12, 36, RMP_P_DELAY_TIME, "TIME", cur == 5, 1);
    draw_param_row(app, pad + 6, top + 238, cw - 12, 36, RMP_P_DELAY_RATIO, "RATIO", cur == 6, 1);
    draw_param_row(app, pad + 6, top + 280, cw - 12, 36, RMP_P_DELAY_FEEDBACK, "FEEDBACK", cur == 7, 1);
    draw_param_row(app, pad + 6, top + 322, cw - 12, 36, RMP_P_DELAY_MIX, "MIX", cur == 8, 1);

    oled_box(pad * 2 + cw, top + 174, cw, 200, "DATTORRO REVERB", cur >= 9);
    draw_param_row(app, pad * 2 + cw + 6, top + 194, cw - 12, 30, RMP_P_REVERB_TYPE, "TYPE", cur == 9, 1);
    draw_param_row(app, pad * 2 + cw + 6, top + 228, cw - 12, 30, RMP_P_REVERB_SIZE, "SIZE", cur == 10, 1);
    draw_param_row(app, pad * 2 + cw + 6, top + 262, cw - 12, 30, RMP_P_REVERB_DAMP, "DAMPING", cur == 11, 1);
    draw_param_row(app, pad * 2 + cw + 6, top + 296, cw - 12, 30, RMP_P_REVERB_MOD, "MOD", cur == 12, 1);
    draw_param_row(app, pad * 2 + cw + 6, top + 330, cw - 12, 30, RMP_P_REVERB_MIX, "MIX", cur == 13, 1);
}

/* ---------- Page 6: PATCH / SETUP ---------- */

static void draw_page_patch(const rmp_app* app)
{
    int pad = 10, top = 66;
    int bw = GFX_W - pad * 2;

    if (!app->show_setup) {
        int count = rmp_preset_count(app->synth);
        int cur_loaded = rmp_preset_current(app->synth);
        int cur = app->cursor[PAGE_PATCH];
        int sc = app->scroll[PAGE_PATCH];
        int visible = 13, r;
        int lw = bw * 62 / 100;
        int rx = pad + lw + 10;
        int rw = bw - lw - 10;

        oled_box(pad, top, lw, 376, "PRESET BANK", 1);
        for (r = 0; r < visible && sc + r < count; ++r) {
            int idx = sc + r;
            int ry = top + 18 + r * 26;
            char nm[48];
            int fac = rmp_preset_is_factory(app->synth, idx);
            int sel = (idx == cur);
            rmp_preset_name(app->synth, idx, nm, sizeof(nm));
            if (sel) gfx_fill(pad + 6, ry, lw - 12, 23, OLED_BRIGHT);
            gfx_textf(pad + 12, ry + 5, FONT_SMALL, sel ? OLED_INV_FG : OLED_MID,
                      "%02d%c", idx + 1, idx == cur_loaded ? '*' : ' ');
            gfx_text_trunc(pad + 42, ry + 5, FONT_SMALL,
                           sel ? OLED_INV_FG : OLED_TEXT, nm, lw - 96);
            gfx_text(pad + lw - 46, ry + 5, FONT_SMALL,
                     sel ? OLED_INV_FG : OLED_MID, fac ? "FAC" : "USR");
        }

        oled_box(rx, top, rw, 376, "ACTIONS & INFO", 0);
        gfx_textf(rx + 12, top + 24, FONT_SMALL, OLED_TEXT, "TOTAL: %d PATCHES", count);
        gfx_text(rx + 12, top + 50, FONT_SMALL, OLED_BRIGHT, "[A]  LOAD SELECTED");
        gfx_text(rx + 12, top + 72, FONT_SMALL, OLED_BRIGHT, "[Y]  SAVE USER PATCH");
        gfx_text(rx + 12, top + 94, FONT_SMALL, OLED_TEXT,   "[X]  PREVIEW NOTE");
        gfx_text(rx + 12, top + 116, FONT_SMALL, OLED_TEXT,  "[B]  IMPORT .SYX DIR");
        gfx_text(rx + 12, top + 138, FONT_SMALL, OLED_TEXT,  "[SEL] VOICE & SETUP");
        gfx_hline(rx + 10, top + 166, rw - 20, OLED_DIM);
        gfx_text(rx + 12, top + 180, FONT_SMALL, OLED_MID, "Drop Peak single-patch");
        gfx_text(rx + 12, top + 196, FONT_SMALL, OLED_MID, ".syx files (527 bytes)");
        gfx_text(rx + 12, top + 212, FONT_SMALL, OLED_MID, "into presets/ folder.");
        gfx_hline(rx + 10, top + 240, rw - 20, OLED_DIM);
        {
            char fw[32], sha[16];
            rmp_firmware_label(app->synth, fw, sizeof(fw));
            rmp_firmware_sha_short(app->synth, sha, sizeof(sha));
            gfx_textf(rx + 12, top + 256, FONT_SMALL, OLED_TEXT, "FW: %s", fw);
            gfx_textf(rx + 12, top + 274, FONT_SMALL, OLED_MID, "SHA: %s", sha);
            gfx_textf(rx + 12, top + 298, FONT_SMALL, OLED_MID, "SR: %d Hz / %d",
                      app->sample_rate, app->buffer_frames);
        }
    } else {
        /* Voice & System Setup */
        int cur = app->cursor[PAGE_PATCH]; /* 0..14 */
        int cw = (bw - 24) / 2;
        static const int voice_p[10] = {
            RMP_P_VOLUME, RMP_P_VOICE_MODE, RMP_P_POLYPHONY,
            RMP_P_GLIDE, RMP_P_BEND_RANGE, RMP_P_UNISON_VOICES,
            RMP_P_UNISON_DETUNE, RMP_P_UNISON_SPREAD, RMP_P_DRIFT,
            RMP_P_DIVERGE
        };
        int i;

        oled_box(pad, top, cw, 376, "VOICE & VOICING", cur < 10);
        for (i = 0; i < 10; ++i)
            draw_param_row(app, pad + 6, top + 18 + i * 33, cw - 12, 28, voice_p[i], NULL, cur == i, 1);

        oled_box(pad + cw + 24, top, cw, 376, "HANDHELD & MIDI", cur >= 10);
        {
            const char* labels[5] = {
                "OVERSAMPLE", "MAX POLY CAP", "AUDIO BUFFER", "MIDI CHANNEL", "OLED SCANLINES"
            };
            char vals[5][32];
            snprintf(vals[0], sizeof(vals[0]), "%s", app->eco_mode ? "1X ECO" : "2X HQ");
            snprintf(vals[1], sizeof(vals[1]), "%d VOICES", app->max_poly);
            snprintf(vals[2], sizeof(vals[2]), "%d FRAMES", app->buffer_frames);
            if (app->midi_channel == 0) snprintf(vals[3], sizeof(vals[3]), "OMNI (ALL)");
            else snprintf(vals[3], sizeof(vals[3]), "CH %d", (int)app->midi_channel);
            snprintf(vals[4], sizeof(vals[4]), "%s", app->scanlines ? "ON" : "OFF");

            for (i = 0; i < 5; ++i) {
                int ry = top + 22 + i * 36;
                int sel = (cur == 10 + i);
                int vw = gfx_text_w(FONT_SMALL, vals[i]);
                if (sel) gfx_fill(pad + cw + 30, ry, cw - 12, 30, OLED_BRIGHT);
                gfx_text(pad + cw + 38, ry + 9, FONT_SMALL, sel ? OLED_INV_FG : OLED_TEXT, labels[i]);
                gfx_text(pad + cw + 24 + cw - vw - 14, ry + 9, FONT_SMALL,
                         sel ? OLED_INV_FG : OLED_BRIGHT, vals[i]);
            }

            gfx_hline(pad + cw + 34, top + 218, cw - 20, OLED_DIM);
            gfx_text(pad + cw + 36, top + 230, FONT_SMALL, OLED_MID, "CONNECTED MIDI PORTS:");
            {
                rmp_midi_port_info ports[4];
                int np = midi_linux_ports(ports, 4);
                if (np == 0) {
                    gfx_text(pad + cw + 36, top + 250, FONT_SMALL, OLED_MID, "  (none detected)");
                } else {
                    for (i = 0; i < np; ++i)
                        gfx_text_trunc(pad + cw + 36, top + 250 + i * 18, FONT_SMALL, OLED_TEXT,
                                       ports[i].name, cw - 28);
                }
            }
            gfx_text(pad + cw + 36, top + 342, FONT_SMALL, OLED_MID,
                     "TIP: 1X ECO + 6V recommended for H700/RK3566");
        }
    }
}

/* ---------- On-screen patch save modal ---------- */

static void draw_naming_modal(const rmp_app* app)
{
    int mw = 380, mh = 128;
    int mx = (GFX_W - mw) / 2, my = (GFX_H - mh) / 2;
    int i, len = (int)strlen(app->name_buf);

    gfx_fill_a(0, 0, GFX_W, GFX_H, OLED_BG, 190);
    oled_box(mx, my, mw, mh, "SAVE USER PATCH", 1);
    gfx_text_center(GFX_W / 2, my + 24, FONT_SMALL, OLED_MID,
                    "UP/DN: CHAR   LEFT/RIGHT: POS   A: SAVE   B: CANCEL");

    for (i = 0; i < 16; ++i) {
        int cx = mx + 26 + i * 20;
        int cy = my + 56;
        char ch[2] = { (i < len) ? app->name_buf[i] : ' ', 0 };
        int sel = (i == app->name_pos);
        gfx_fill(cx, cy, 18, 24, sel ? OLED_BRIGHT : OLED_BG);
        gfx_rect(cx, cy, 18, 24, sel ? OLED_BRIGHT : OLED_DIM);
        gfx_text_center(cx + 9, cy + 4, FONT_BIG, sel ? OLED_INV_FG : OLED_BRIGHT, ch);
    }
}

/* ---------- Input handling ---------- */

static void stop_preview(rmp_app* app)
{
    if (app->preview_note >= 0) {
        rmp_note_off(app->synth, (uint8_t)app->preview_note, 0);
        app->preview_note = -1;
    }
}

static void start_preview(rmp_app* app, int note)
{
    if (app->preview_note == note) return;
    stop_preview(app);
    rmp_note_on(app->synth, (uint8_t)note, 0.85f, 0);
    app->preview_note = note;
}

static void update_naming(rmp_app* app, const input_state* in)
{
    static const char ALPHABET[] = " ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789-_";
    int alen = (int)strlen(ALPHABET);
    if (in->pressed[BTN_B]) {
        app->naming = 0;
        return;
    }
    if (in->pressed[BTN_A] || in->pressed[BTN_START]) {
        int idx;
        while ((int)strlen(app->name_buf) > 1 && app->name_buf[strlen(app->name_buf) - 1] == ' ')
            app->name_buf[strlen(app->name_buf) - 1] = 0;
        app_lock_audio(app);
        idx = rmp_preset_store(app->synth, app->name_buf);
        app_unlock_audio(app);
        app->naming = 0;
        if (idx >= 0) {
            app->cursor[PAGE_PATCH] = idx;
            app_toast(app, "USER PATCH SAVED", 1.8);
        } else {
            app_toast(app, "SAVE FAILED", 1.8);
        }
        return;
    }
    if (in->pressed[BTN_LEFT] && app->name_pos > 0) app->name_pos--;
    if (in->pressed[BTN_RIGHT] && app->name_pos < 15) app->name_pos++;
    if (in->pressed[BTN_UP] || in->pressed[BTN_DOWN]) {
        int delta = in->pressed[BTN_UP] ? 1 : -1;
        char c = app->name_buf[app->name_pos];
        const char* p = strchr(ALPHABET, c);
        int idx = p ? (int)(p - ALPHABET) : 0;
        idx = (idx + delta + alen) % alen;
        app->name_buf[app->name_pos] = ALPHABET[idx];
    }
}

void ui_update(rmp_app* app, const input_state* in, double now)
{
    int fine = in->held[BTN_Y] ? 1 : 0;
    int edit_held = (in->held[BTN_A] || in->held[BTN_Y]);
    int dx = (in->pressed[BTN_RIGHT] ? 1 : 0) - (in->pressed[BTN_LEFT] ? 1 : 0);
    int dy = (in->pressed[BTN_DOWN] ? 1 : 0) - (in->pressed[BTN_UP] ? 1 : 0);
    (void)now;

    if (in->pressed[BTN_MENU]) {
        stop_preview(app);
        app->running = 0;
        return;
    }

    if (in->pressed[BTN_VOLUP]) {
        app->sys_muted = 0;
        app_set_sys_volume(app, app->sys_vol_pct + 5, 1);
    }
    if (in->pressed[BTN_VOLDOWN]) {
        app->sys_muted = 0;
        app_set_sys_volume(app, app->sys_vol_pct - 5, 1);
    }
    if (in->pressed[BTN_MUTE]) {
        app->sys_muted = !app->sys_muted;
        app_set_sys_volume(app, app->sys_vol_pct, 1);
    }

    if (app->naming) {
        update_naming(app, in);
        return;
    }

    /* Locked firmware gate */
    if (!rmp_is_unlocked(app->synth)) {
        if (in->pressed[BTN_A] || in->pressed[BTN_START]) {
            if (app_scan_firmware(app, getenv("RMP_FIRMWARE")))
                app_toast(app, "FIRMWARE LINKED - ENGINE UNLOCKED", 2.0);
            else
                app_toast(app, app->fw_status, 2.0);
        }
        return;
    }

    /* Global page switching */
    if (in->pressed[BTN_L1])
        app->page = (app->page + PAGE_COUNT - 1) % PAGE_COUNT;
    if (in->pressed[BTN_R1])
        app->page = (app->page + 1) % PAGE_COUNT;

    /* Global transport toggle (START) */
    if (in->pressed[BTN_START]) {
        if (app->page == PAGE_SEQ) {
            app->seq_on = app->seq_on ? 0 : 1;
            if (app->seq_on) app->arp_on = 0;
            app_toast(app, app->seq_on ? "SEQUENCER PLAYING" : "SEQUENCER STOPPED", 1.2);
        } else if (app->page == PAGE_PLAY) {
            app->arp_on = app->arp_on ? 0 : 1;
            if (app->arp_on) app->seq_on = 0;
            app_toast(app, app->arp_on ? "ARPEGGIATOR ON" : "ARPEGGIATOR OFF", 1.2);
        } else if (app->seq_on) {
            app->seq_on = 0;
            app_toast(app, "SEQUENCER STOPPED", 1.2);
        } else if (app->arp_on) {
            app->arp_on = 0;
            app_toast(app, "ARPEGGIATOR OFF", 1.2);
        } else {
            app->seq_on = 1;
            app_toast(app, "SEQUENCER PLAYING", 1.2);
        }
    }

    /* Global audition note (X) on non-PLAY/SEQ pages */
    if (app->page != PAGE_PLAY && app->page != PAGE_SEQ) {
        if (in->pressed[BTN_X])
            start_preview(app, (app->play_octave + 1) * 12 + app->play_key);
        if (in->released[BTN_X])
            stop_preview(app);
    }

    /* Page-specific navigation & editing */
    switch (app->page) {
        case PAGE_PLAY:
            if (in->pressed[BTN_Y])
                app->play_focus = !app->play_focus;
            if (in->pressed[BTN_SELECT])
                app_load_preset(app, rmp_preset_current(app->synth) + 1);
            if (in->pressed[BTN_L2] && app->play_octave > 1) {
                app->play_octave--;
                app->arp_root = (app->play_octave + 1) * 12 + (app->play_key % 12);
            }
            if (in->pressed[BTN_R2] && app->play_octave < 5) {
                app->play_octave++;
                app->arp_root = (app->play_octave + 1) * 12 + (app->play_key % 12);
            }
            if (in->pressed[BTN_B]) {
                app->arp_mode = (app->arp_mode + 1) % ARP_MODE_COUNT;
                app_toast(app, ARP_MODE_NAMES[app->arp_mode], 1.0);
            }
            if (in->pressed[BTN_X]) {
                app->arp_chord = (app->arp_chord + 1) % CHORD_COUNT;
                app_toast(app, CHORD_NAMES[app->arp_chord], 1.0);
            }

            if (app->play_focus == 0) {
                if (dx != 0) {
                    app->play_key = (app->play_key + dx + 24) % 24;
                    app->arp_root = (app->play_octave + 1) * 12 + (app->play_key % 12);
                    if (in->held[BTN_A])
                        start_preview(app, (app->play_octave + 1) * 12 + app->play_key);
                }
                if (dy != 0) {
                    int bpm = app->arp_bpm - dy * 5;
                    if (bpm < 50) bpm = 50;
                    if (bpm > 220) bpm = 220;
                    app->arp_bpm = bpm;
                }
                if (in->pressed[BTN_A])
                    start_preview(app, (app->play_octave + 1) * 12 + app->play_key);
                if (in->released[BTN_A])
                    stop_preview(app);
            } else {
                int* c = &app->cursor[PAGE_PLAY];
                if (dy != 0) *c = (*c + dy + 4) % 4;
                if (dx != 0) rmp_param_step(app->synth, PLAY_MACROS[*c], dx, in->held[BTN_L2]);
            }
            break;

        case PAGE_SEQ: {
            int pidx = app->seq_pat % RMP_SEQ_PATTERNS;
            rmp_seq_pattern* pat = &app->seq_pats[pidx];
            int* c = &app->cursor[PAGE_SEQ];
            rmp_seq_step* st = &pat->steps[*c & 15];

            if (in->pressed[BTN_SELECT]) {
                app->seq_focus = !app->seq_focus;
                break;
            }
            if (in->pressed[BTN_X])
                start_preview(app, st->note);
            if (in->released[BTN_X])
                stop_preview(app);

            if (app->seq_focus == 0) {
                if (dx != 0)
                    *c = (*c + dx + RMP_SEQ_STEPS) % RMP_SEQ_STEPS;
                if (dy != 0) {
                    int step_semi = in->held[BTN_A] ? 12 : 1;
                    int n = (int)st->note - dy * step_semi;
                    if (n < 24) n = 24;
                    if (n > 96) n = 96;
                    st->note = (uint8_t)n;
                    st->active = 1;
                }
                if (in->pressed[BTN_A] && dy == 0)
                    st->active = st->active ? 0 : 1;
                if (in->pressed[BTN_B])
                    st->accent = st->accent ? 0 : 1;
                if (in->pressed[BTN_Y])
                    st->tie = st->tie ? 0 : 1;
                if (in->pressed[BTN_L2])
                    st->chord = (uint8_t)((st->chord + CHORD_COUNT) % (CHORD_COUNT + 1));
                if (in->pressed[BTN_R2])
                    st->chord = (uint8_t)((st->chord + 1) % (CHORD_COUNT + 1));
            } else {
                int d = (dy != 0) ? -dy : (in->held[BTN_A] ? dx : 0);
                if (!in->held[BTN_A] && dx != 0)
                    app->seq_cfg_col = (app->seq_cfg_col + dx + 7) % 7;
                if (d != 0 || (in->pressed[BTN_A] && app->seq_cfg_col >= 5)) {
                    switch (app->seq_cfg_col) {
                        case 0: /* PAT */
                            app->seq_pat = (app->seq_pat + (d ? d : 1) + RMP_SEQ_PATTERNS) % RMP_SEQ_PATTERNS;
                            break;
                        case 1: { /* BPM */
                            int b = app->arp_bpm + d * (fine ? 1 : 5);
                            if (b < 50) b = 50;
                            if (b > 220) b = 220;
                            app->arp_bpm = b;
                            break;
                        }
                        case 2: { /* LEN */
                            int l = (int)pat->length + d;
                            if (l < 1) l = 1;
                            if (l > 16) l = 16;
                            pat->length = (uint8_t)l;
                            break;
                        }
                        case 3: { /* SWG */
                            int sw = (int)pat->swing + d;
                            if (sw < 50) sw = 50;
                            if (sw > 75) sw = 75;
                            pat->swing = (uint8_t)sw;
                            break;
                        }
                        case 4: { /* GATE */
                            int gt = (int)pat->gate + d * 5;
                            if (gt < 20) gt = 20;
                            if (gt > 95) gt = 95;
                            pat->gate = (uint8_t)gt;
                            break;
                        }
                        case 5: /* GEN */
                            if (in->pressed[BTN_A] || dy != 0) {
                                seq_generate_pattern(app, pidx);
                                app_toast(app, "GENERATED NEW PATTERN", 1.4);
                            }
                            break;
                        case 6: /* CLR */
                            if (in->pressed[BTN_A] || dy != 0) {
                                seq_clear_pattern(app, pidx);
                                app_toast(app, "PATTERN CLEARED", 1.4);
                            }
                            break;
                    }
                    app_save_sequences(app);
                }
            }
            break;
        }

        case PAGE_OSC: {
            int* c = &app->cursor[PAGE_OSC];
            if (edit_held && (dx != 0 || dy != 0)) {
                int p = (*c < 24) ? OSC_PARAMS[*c / 8][*c % 8] : OSC_MIX_PARAMS[*c - 24];
                rmp_param_step(app->synth, p, dx != 0 ? dx : -dy, fine);
            } else {
                if (dy != 0) {
                    if (*c < 24) {
                        int col = *c / 8, row = *c % 8;
                        if (row == 7 && dy > 0) *c = 24 + (col > 1 ? 1 : col);
                        else if (row == 0 && dy < 0) *c = 26 + (col > 1 ? 1 : col);
                        else *c = col * 8 + row + dy;
                    } else {
                        int mr = (*c - 24) / 2, mc = (*c - 24) % 2;
                        if (mr == 0 && dy < 0) *c = mc * 8 + 7;
                        else if (mr == 1 && dy > 0) *c = mc * 8;
                        else *c = 24 + (1 - mr) * 2 + mc;
                    }
                }
                if (dx != 0) {
                    if (*c < 24) {
                        int col = (*c / 8 + dx + 3) % 3;
                        *c = col * 8 + (*c % 8);
                    } else {
                        *c = 24 + ((*c - 24) ^ 1);
                    }
                }
            }
            break;
        }

        case PAGE_FLT: {
            int* c = &app->cursor[PAGE_FLT];
            if (edit_held && (dx != 0 || dy != 0))
                rmp_param_step(app->synth, FLT_PARAMS[*c], dx != 0 ? dx : -dy, fine);
            else {
                if (dy != 0) *c = (*c + dy * 2 + 8) % 8;
                if (dx != 0) *c = (*c ^ 1);
            }
            break;
        }

        case PAGE_ENV: {
            int* c = &app->cursor[PAGE_ENV];
            if (edit_held && (dx != 0 || dy != 0))
                rmp_param_step(app->synth, ENV_PARAMS[*c / 6][*c % 6], dx != 0 ? dx : -dy, fine);
            else {
                if (dy != 0) *c = (*c / 6) * 6 + ((*c % 6 + dy + 6) % 6);
                if (dx != 0) *c = ((*c / 6 + dx + 3) % 3) * 6 + (*c % 6);
            }
            break;
        }

        case PAGE_LFO: {
            int* c = &app->cursor[PAGE_LFO];
            if (in->pressed[BTN_SELECT]) {
                app->show_mod = !app->show_mod;
                *c = 0;
                app->scroll[PAGE_LFO] = 0;
                app->sub_col = 0;
                break;
            }
            if (!app->show_mod) {
                if (edit_held && (dx != 0 || dy != 0))
                    rmp_param_step(app->synth, LFO_PARAMS[*c], dx != 0 ? dx : -dy, fine);
                else {
                    if (dy != 0) *c = (*c + dy + 14) % 14;
                    if (dx != 0) *c = (*c + dx * 5 + 14) % 14;
                }
            } else {
                int slot = *c & 15;
                if (edit_held && (dx != 0 || dy != 0)) {
                    int s1 = 0, s2 = 0, dst = 0;
                    float depth = 0.0f;
                    int d = dx != 0 ? dx : -dy;
                    rmp_mod_get(app->synth, slot, &s1, &s2, &depth, &dst);
                    if (app->sub_col == 0) s1 += d;
                    else if (app->sub_col == 1) s2 += d;
                    else if (app->sub_col == 2) dst += d;
                    else depth += (float)d * (fine ? 0.01f : 0.05f);
                    app_lock_audio(app);
                    rmp_mod_set(app->synth, slot, s1, s2, depth, dst);
                    app_unlock_audio(app);
                } else {
                    if (dy != 0) slot = (slot + dy + RMP_MOD_SLOTS) % RMP_MOD_SLOTS;
                    if (dx != 0) app->sub_col = (app->sub_col + dx + 4) % 4;
                    *c = slot;
                    if (slot < app->scroll[PAGE_LFO]) app->scroll[PAGE_LFO] = slot;
                    if (slot >= app->scroll[PAGE_LFO] + 12) app->scroll[PAGE_LFO] = slot - 11;
                }
            }
            break;
        }

        case PAGE_FX: {
            int* c = &app->cursor[PAGE_FX];
            if (edit_held && (dx != 0 || dy != 0))
                rmp_param_step(app->synth, FX_PARAMS[*c], dx != 0 ? dx : -dy, fine);
            else {
                if (dy != 0) *c = (*c + dy + 14) % 14;
                if (dx != 0) {
                    if (*c < 3) *c = 3;
                    else if (*c < 5) *c = 0;
                    else if (*c < 9) *c = 9;
                    else *c = 5;
                }
            }
            break;
        }

        case PAGE_PATCH: {
            int* c = &app->cursor[PAGE_PATCH];
            if (in->pressed[BTN_SELECT]) {
                app->show_setup = !app->show_setup;
                *c = app->show_setup ? 0 : rmp_preset_current(app->synth);
                app->scroll[PAGE_PATCH] = 0;
                break;
            }
            if (!app->show_setup) {
                int count = rmp_preset_count(app->synth);
                if (count > 0 && dy != 0)
                    *c = (*c + dy + count) % count;
                if (*c < app->scroll[PAGE_PATCH]) app->scroll[PAGE_PATCH] = *c;
                if (*c >= app->scroll[PAGE_PATCH] + 13) app->scroll[PAGE_PATCH] = *c - 12;
                if (in->pressed[BTN_A])
                    app_load_preset(app, *c);
                if (in->pressed[BTN_B]) {
                    if (app_import_syx_dir(app) == 0)
                        app_toast(app, "NO .SYX PATCHES IN presets/", 1.5);
                }
                if (in->pressed[BTN_Y]) {
                    char nm[32];
                    int i;
                    rmp_patch_name(app->synth, nm, sizeof(nm));
                    memset(app->name_buf, ' ', 16);
                    app->name_buf[16] = 0;
                    for (i = 0; i < 16 && nm[i]; ++i) {
                        char ch = nm[i];
                        if (ch >= 'a' && ch <= 'z') ch = (char)(ch - 32);
                        app->name_buf[i] = ch;
                    }
                    app->name_pos = 0;
                    app->naming = 1;
                }
            } else {
                static const int voice_p[10] = {
                    RMP_P_VOLUME, RMP_P_VOICE_MODE, RMP_P_POLYPHONY,
                    RMP_P_GLIDE, RMP_P_BEND_RANGE, RMP_P_UNISON_VOICES,
                    RMP_P_UNISON_DETUNE, RMP_P_UNISON_SPREAD, RMP_P_DRIFT,
                    RMP_P_DIVERGE
                };
                if (edit_held && (dx != 0 || dy != 0) && *c < 10) {
                    rmp_param_step(app->synth, voice_p[*c], dx != 0 ? dx : -dy, fine);
                } else if ((in->pressed[BTN_A] || (edit_held && dx != 0)) && *c >= 10) {
                    int s = *c - 10;
                    int d = (dx != 0) ? dx : 1;
                    if (s == 0) {
                        app->eco_mode = !app->eco_mode;
                        rmp_set_handheld_limits(app->synth, app->eco_mode, app->max_poly);
                        app_toast(app, app->eco_mode ? "MODE: 1X ECO" : "MODE: 2X HQ", 1.2);
                    } else if (s == 1) {
                        int mp = app->max_poly + d;
                        if (mp < 1) mp = 16;
                        if (mp > 16) mp = 1;
                        app->max_poly = mp;
                        rmp_set_handheld_limits(app->synth, app->eco_mode, app->max_poly);
                    } else if (s == 2) {
                        static const int bufs[4] = { 128, 256, 512, 1024 };
                        int bi = 1, k;
                        for (k = 0; k < 4; ++k) if (bufs[k] == app->buffer_frames) bi = k;
                        bi = (bi + d + 4) % 4;
                        app->buffer_frames = bufs[bi];
                        app->dirty_audio = 1;
                    } else if (s == 3) {
                        app->midi_channel = (app->midi_channel + d + 17) % 17;
                    } else if (s == 4) {
                        app->scanlines = !app->scanlines;
                    }
                    app_save_settings(app);
                } else {
                    if (dy != 0) *c = (*c + dy + 15) % 15;
                    if (dx != 0) *c = (*c < 10) ? 10 : 0;
                }
            }
            break;
        }
    }
}

void ui_draw(rmp_app* app, double now)
{
    draw_header(app);
    if (!rmp_is_unlocked(app->synth)) {
        draw_locked(app);
        draw_footer(app, now);
        return;
    }
    draw_tabs(app);
    switch (app->page) {
        case PAGE_PLAY:  draw_page_play(app); break;
        case PAGE_SEQ:   draw_page_seq(app); break;
        case PAGE_OSC:   draw_page_osc(app); break;
        case PAGE_FLT:   draw_page_flt(app); break;
        case PAGE_ENV:   draw_page_env(app); break;
        case PAGE_LFO:   draw_page_lfo(app); break;
        case PAGE_FX:    draw_page_fx(app); break;
        case PAGE_PATCH: draw_page_patch(app); break;
        default: break;
    }
    if (app->naming)
        draw_naming_modal(app);
    draw_footer(app, now);
}
