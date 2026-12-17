/*
 * ReplicantMiniPeak - Shared application state
 * Copyright (c) 2026 Daniel Rojas Grasset (DanimanX) - MIT License
 */
#ifndef RMP_APP_H
#define RMP_APP_H

#include "peak_ffi.h"
#include "input.h"
#include <SDL.h>
#include <stdint.h>

enum {
    PAGE_PLAY = 0,
    PAGE_OSC,
    PAGE_FLT,
    PAGE_ENV,
    PAGE_LFO,
    PAGE_FX,
    PAGE_PATCH,
    PAGE_COUNT
};

enum {
    ARP_UP = 0,
    ARP_DOWN,
    ARP_UPDN,
    ARP_CHORD,
    ARP_MODE_COUNT
};

enum {
    CHORD_MIN = 0,
    CHORD_MAJ,
    CHORD_MIN7,
    CHORD_MAJ7,
    CHORD_SUS2,
    CHORD_5TH,
    CHORD_COUNT
};

typedef struct {
    RmpSynth*         synth;
    SDL_AudioDeviceID audio_dev;
    int               sample_rate;
    int               buffer_frames;
    char              home_dir[512];
    char              fw_status[128];
    char              toast[128];
    double            toast_until;

    /* Settings */
    int               eco_mode;       /* 1 = 1X ECO default, 0 = 2X HQ */
    int               max_poly;       /* 1..16 (default 6 in eco) */
    volatile int      midi_channel;   /* 0 = OMNI, 1..16 */
    int               confirm_south;  /* 0 = Nintendo A-east, 1 = Xbox A-south */
    int               scanlines;      /* 1 = subtle OLED scanlines */
    int               running;
    int               dirty_audio;    /* request audio reopen */

    /* UI state */
    int               page;
    int               cursor[PAGE_COUNT];
    int               sub_col;        /* used in MOD matrix & OSC/ENV columns */
    int               scroll[PAGE_COUNT];
    int               show_mod;       /* LFO page toggle: 0 = LFO 1-4, 1 = MOD MATRIX */
    int               show_setup;     /* PATCH page toggle: 0 = PRESETS, 1 = SETUP */
    int               preview_note;   /* currently held preview note (-1 if none) */
    int               play_octave;    /* virtual keyboard base octave (2..5, default 3 = C3) */
    int               play_key;       /* selected key on virtual keyboard 0..23 */
    int               play_focus;     /* 0 = keyboard, 1 = quick macros */

    /* Built-in sample-accurate arpeggiator (atomic-friendly ints/floats) */
    volatile int      arp_on;
    volatile int      arp_bpm;        /* 50..220 */
    volatile int      arp_mode;       /* ARP_* */
    volatile int      arp_chord;      /* CHORD_* */
    volatile int      arp_root;       /* MIDI note 36..72 (default 48 = C3) */
    volatile int      arp_octaves;    /* 1..2 */
    volatile int      arp_step;       /* 0..15 current display step */
    int               arp_active_notes[4];
    int               arp_active_count;
    int               arp_was_on;
    double            arp_phase_samples;
    int               arp_gate_open;

    /* On-screen patch save naming */
    int               naming;
    char              name_buf[25];
    int               name_pos;

    /* UI oscilloscope snapshot */
    float             scope[RMP_SCOPE_LEN];
    float             wave_buf[128];
} rmp_app;

/* Audio-safe helpers implemented in main.c */
void app_lock_audio(rmp_app* app);
void app_unlock_audio(rmp_app* app);
void app_toast(rmp_app* app, const char* msg, double sec);
void app_load_preset(rmp_app* app, int idx);
void app_save_settings(const rmp_app* app);
int  app_scan_firmware(rmp_app* app, const char* explicit_path);
int  app_import_syx_dir(rmp_app* app);

/* UI entry points (ui.c) */
void ui_update(rmp_app* app, const input_state* in, double now);
void ui_draw(rmp_app* app, double now);

#endif /* RMP_APP_H */
