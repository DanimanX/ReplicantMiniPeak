/*
 * ReplicantMiniPeak - Linux/SDL2 front-end entry point
 * Copyright (c) 2026 Daniel Rojas Grasset (DanimanX) - MIT License
 */
#include "app.h"
#include "gfx.h"
#include "input.h"
#include "midi_linux.h"

#include <dirent.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>

static double now_sec(void)
{
    return (double)SDL_GetTicks() * 0.001;
}

static void mkdir_p(const char* path)
{
    char tmp[600];
    size_t len = strlen(path);
    size_t i;
    if (len == 0 || len >= sizeof(tmp)) return;
    memcpy(tmp, path, len + 1);
    for (i = 1; i < len; ++i) {
        if (tmp[i] == '/') {
            tmp[i] = 0;
            mkdir(tmp, 0755);
            tmp[i] = '/';
        }
    }
    mkdir(tmp, 0755);
}

static int ends_with_ci(const char* s, const char* suf)
{
    size_t ls = strlen(s), lf = strlen(suf), i;
    if (ls < lf) return 0;
    s += ls - lf;
    for (i = 0; i < lf; ++i) {
        char a = s[i], b = suf[i];
        if (a >= 'A' && a <= 'Z') a = (char)(a + 32);
        if (b >= 'A' && b <= 'Z') b = (char)(b + 32);
        if (a != b) return 0;
    }
    return 1;
}

void app_lock_audio(rmp_app* app)
{
    if (app && app->audio_dev)
        SDL_LockAudioDevice(app->audio_dev);
}

void app_unlock_audio(rmp_app* app)
{
    if (app && app->audio_dev)
        SDL_UnlockAudioDevice(app->audio_dev);
}

void app_toast(rmp_app* app, const char* msg, double sec)
{
    if (!app || !msg) return;
    snprintf(app->toast, sizeof(app->toast), "%s", msg);
    app->toast_until = now_sec() + sec;
}

void app_load_preset(rmp_app* app, int idx)
{
    int count;
    if (!app || !app->synth) return;
    count = rmp_preset_count(app->synth);
    if (count <= 0) return;
    while (idx < 0) idx += count;
    idx %= count;
    app_lock_audio(app);
    rmp_preset_load(app->synth, idx);
    app_unlock_audio(app);
    {
        char nm[64], msg[96];
        rmp_patch_name(app->synth, nm, sizeof(nm));
        snprintf(msg, sizeof(msg), "PATCH %02d: %s", idx + 1, nm);
        app_toast(app, msg, 1.4);
    }
}

/* Built-in arpeggiator chord intervals (up to 4 notes) */
static const int CHORD_INT[CHORD_COUNT][4] = {
    { 0, 3, 7, 12 },   /* MIN */
    { 0, 4, 7, 12 },   /* MAJ */
    { 0, 3, 7, 10 },   /* MIN7 */
    { 0, 4, 7, 11 },   /* MAJ7 */
    { 0, 2, 7, 12 },   /* SUS2 */
    { 0, 7, 12, 19 },  /* 5TH */
};

static void arp_release_active(rmp_app* app)
{
    int i;
    for (i = 0; i < app->arp_active_count; ++i)
        rmp_note_off(app->synth, (uint8_t)app->arp_active_notes[i], 2);
    app->arp_active_count = 0;
}

static void arp_trigger_step(rmp_app* app, int step)
{
    int mode = app->arp_mode;
    int chord = app->arp_chord;
    int root = app->arp_root;
    int octs = app->arp_octaves;
    int pool[8], n = 0, i;

    if (chord < 0 || chord >= CHORD_COUNT) chord = 0;
    if (octs < 1) octs = 1;
    if (octs > 2) octs = 2;

    if (mode == ARP_CHORD) {
        /* Rhythmic chord pulse on 16th pattern */
        static const int mask[16] = { 1,0,0,0, 0,0,1,0, 0,0,0,0, 1,0,0,0 };
        if (!mask[step & 15]) return;
        arp_release_active(app);
        for (i = 0; i < 4; ++i) {
            int note = root + CHORD_INT[chord][i];
            if (note > 120) note = 120;
            rmp_note_on(app->synth, (uint8_t)note, 0.72f, 2);
            app->arp_active_notes[app->arp_active_count++] = note;
        }
        return;
    }

    for (i = 0; i < 4; ++i) pool[n++] = root + CHORD_INT[chord][i];
    if (octs == 2) {
        for (i = 0; i < 4; ++i) pool[n++] = root + 12 + CHORD_INT[chord][i];
    }

    {
        int idx = 0;
        if (mode == ARP_UP) {
            idx = step % n;
        } else if (mode == ARP_DOWN) {
            idx = (n - 1) - (step % n);
        } else {
            int span = (n > 1) ? (n * 2 - 2) : 1;
            int s = step % span;
            idx = (s < n) ? s : (span - s);
        }
        {
            int note = pool[idx];
            float vel = ((step & 3) == 0) ? 0.88f : 0.68f;
            if (note > 120) note = 120;
            arp_release_active(app);
            rmp_note_on(app->synth, (uint8_t)note, vel, 2);
            app->arp_active_notes[0] = note;
            app->arp_active_count = 1;
        }
    }
}

/* Sample-accurate arpeggiator executed at audio callback rate */
static void arp_process_block(rmp_app* app, size_t frames)
{
    int on = app->arp_on;
    int bpm = app->arp_bpm;
    double step_len;

    if (!on) {
        if (app->arp_was_on) {
            arp_release_active(app);
            app->arp_was_on = 0;
            app->arp_gate_open = 0;
        }
        return;
    }
    if (bpm < 50) bpm = 50;
    if (bpm > 220) bpm = 220;
    step_len = (double)app->sample_rate * 60.0 / (double)bpm / 4.0; /* 16th notes */

    if (!app->arp_was_on) {
        app->arp_was_on = 1;
        app->arp_step = 0;
        app->arp_phase_samples = 0.0;
        app->arp_gate_open = 1;
        arp_trigger_step(app, 0);
    }

    app->arp_phase_samples += (double)frames;
    if (app->arp_gate_open && app->arp_phase_samples >= step_len * 0.62) {
        arp_release_active(app);
        app->arp_gate_open = 0;
    }
    if (app->arp_phase_samples >= step_len) {
        app->arp_phase_samples -= step_len;
        app->arp_step = (app->arp_step + 1) & 15;
        app->arp_gate_open = 1;
        arp_trigger_step(app, app->arp_step);
    }
}

/* ---------- Built-in 16-step sequencer ---------- */

static uint32_t seq_rand(rmp_app* app)
{
    uint32_t x = app->seq_rng ? app->seq_rng : 0x12345678u;
    x ^= x << 13;
    x ^= x >> 17;
    x ^= x << 5;
    app->seq_rng = x;
    return x;
}

void seq_clear_pattern(rmp_app* app, int pat_idx)
{
    int i;
    rmp_seq_pattern* p;
    if (pat_idx < 0 || pat_idx >= RMP_SEQ_PATTERNS) return;
    p = &app->seq_pats[pat_idx];
    for (i = 0; i < RMP_SEQ_STEPS; ++i) {
        p->steps[i].note = 48; /* C3 */
        p->steps[i].active = 0;
        p->steps[i].accent = 0;
        p->steps[i].tie = 0;
        p->steps[i].chord = 0;
    }
    p->length = 16;
    p->swing = 50;
    p->gate = 65;
}

void seq_generate_pattern(rmp_app* app, int pat_idx)
{
    /* C minor pentatonic / natural minor degrees */
    static const int scale[7] = { 0, 2, 3, 5, 7, 8, 10 };
    int i, root = (app->play_octave + 1) * 12;
    rmp_seq_pattern* p;
    if (pat_idx < 0 || pat_idx >= RMP_SEQ_PATTERNS) return;
    if (root < 36) root = 36;
    if (root > 60) root = 60;
    p = &app->seq_pats[pat_idx];
    p->length = 16;
    p->swing = (uint8_t)(50 + (seq_rand(app) % 4) * 3);
    p->gate = 65;
    for (i = 0; i < RMP_SEQ_STEPS; ++i) {
        uint32_t r = seq_rand(app);
        int deg = scale[r % 7];
        int oct = ((r >> 4) % 5 == 0) ? 12 : 0;
        p->steps[i].note = (uint8_t)(root + deg + oct);
        p->steps[i].active = (uint8_t)(((i & 3) == 0) ? 1 : ((r >> 8) % 100 < 62));
        p->steps[i].accent = (uint8_t)(p->steps[i].active && ((r >> 16) % 100 < 28));
        p->steps[i].tie = (uint8_t)(p->steps[i].active && !p->steps[i].accent && ((r >> 20) % 100 < 18));
        p->steps[i].chord = 0;
    }
}

void seq_init_defaults(rmp_app* app)
{
    static const uint8_t p1_notes[16] = {
        36, 36, 48, 36,  39, 36, 43, 36,  41, 36, 43, 46,  48, 43, 39, 38
    };
    static const uint8_t p1_on[16] = {
        1, 0, 1, 1,  1, 0, 1, 1,  1, 0, 1, 0,  1, 1, 1, 0
    };
    static const uint8_t p1_acc[16] = {
        1, 0, 0, 0,  1, 0, 0, 0,  1, 0, 0, 0,  1, 0, 0, 0
    };
    static const uint8_t p1_tie[16] = {
        0, 0, 0, 1,  0, 0, 0, 0,  0, 0, 1, 0,  0, 0, 0, 0
    };
    int i, k;
    app->seq_rng = 0x5EED1234u;
    for (k = 0; k < RMP_SEQ_PATTERNS; ++k)
        seq_clear_pattern(app, k);

    /* Pattern 1: driving C-minor synth bassline */
    for (i = 0; i < 16; ++i) {
        app->seq_pats[0].steps[i].note = p1_notes[i];
        app->seq_pats[0].steps[i].active = p1_on[i];
        app->seq_pats[0].steps[i].accent = p1_acc[i];
        app->seq_pats[0].steps[i].tie = p1_tie[i];
        app->seq_pats[0].steps[i].chord = 0;
    }
    app->seq_pats[0].length = 16;
    app->seq_pats[0].swing = 54;
    app->seq_pats[0].gate = 65;

    /* Pattern 2: lush polyphonic pad chords (Cm -> Ab -> Bb -> Cm7) */
    {
        static const uint8_t c_root[4] = { 48, 44, 46, 48 };
        static const uint8_t c_type[4] = { 1, 2, 2, 3 }; /* MIN, MAJ, MAJ, MIN7 */
        for (i = 0; i < 16; ++i) {
            int bar = i / 4;
            app->seq_pats[1].steps[i].note = c_root[bar];
            app->seq_pats[1].steps[i].chord = c_type[bar];
            app->seq_pats[1].steps[i].active = (i % 4 == 0) ? 1 : 0;
            app->seq_pats[1].steps[i].accent = (i == 0) ? 1 : 0;
            app->seq_pats[1].steps[i].tie = (i % 4 != 3) ? 1 : 0;
        }
        app->seq_pats[1].length = 16;
        app->seq_pats[1].swing = 50;
        app->seq_pats[1].gate = 85;
    }
}

void app_save_sequences(const rmp_app* app)
{
    char path[600], tmp[612];
    FILE* f;
    int p, i;
    snprintf(path, sizeof(path), "%s/sequences.cfg", app->home_dir);
    snprintf(tmp, sizeof(tmp), "%s.tmp", path);
    f = fopen(tmp, "w");
    if (!f) return;
    fprintf(f, "RMPSEQ1 %d\n", (int)app->seq_pat);
    for (p = 0; p < RMP_SEQ_PATTERNS; ++p) {
        const rmp_seq_pattern* pat = &app->seq_pats[p];
        fprintf(f, "P %d %u %u %u\n", p, pat->length, pat->swing, pat->gate);
        for (i = 0; i < RMP_SEQ_STEPS; ++i) {
            const rmp_seq_step* st = &pat->steps[i];
            fprintf(f, "S %d %d %u %u %u %u %u\n",
                    p, i, st->note, st->active, st->accent, st->tie, st->chord);
        }
    }
    fclose(f);
    rename(tmp, path);
}

void app_load_sequences(rmp_app* app)
{
    char path[600], line[128];
    FILE* f;
    snprintf(path, sizeof(path), "%s/sequences.cfg", app->home_dir);
    f = fopen(path, "r");
    if (!f) return;
    while (fgets(line, sizeof(line), f)) {
        int p, i, a, b, c, d, e;
        if (sscanf(line, "RMPSEQ1 %d", &p) == 1 && p >= 0 && p < RMP_SEQ_PATTERNS) {
            app->seq_pat = p;
        } else if (sscanf(line, "P %d %d %d %d", &p, &a, &b, &c) == 4 &&
                   p >= 0 && p < RMP_SEQ_PATTERNS) {
            app->seq_pats[p].length = (uint8_t)(a < 1 ? 1 : (a > 16 ? 16 : a));
            app->seq_pats[p].swing  = (uint8_t)(b < 50 ? 50 : (b > 75 ? 75 : b));
            app->seq_pats[p].gate   = (uint8_t)(c < 20 ? 20 : (c > 95 ? 95 : c));
        } else if (sscanf(line, "S %d %d %d %d %d %d %d", &p, &i, &a, &b, &c, &d, &e) == 7 &&
                   p >= 0 && p < RMP_SEQ_PATTERNS && i >= 0 && i < RMP_SEQ_STEPS) {
            app->seq_pats[p].steps[i].note   = (uint8_t)(a < 24 ? 24 : (a > 96 ? 96 : a));
            app->seq_pats[p].steps[i].active = (uint8_t)(b ? 1 : 0);
            app->seq_pats[p].steps[i].accent = (uint8_t)(c ? 1 : 0);
            app->seq_pats[p].steps[i].tie    = (uint8_t)(d ? 1 : 0);
            app->seq_pats[p].steps[i].chord  = (uint8_t)(e < 0 ? 0 : (e > CHORD_COUNT ? CHORD_COUNT : e));
        }
    }
    fclose(f);
}

static void seq_release_active(rmp_app* app)
{
    int i;
    for (i = 0; i < app->seq_active_count; ++i)
        rmp_note_off(app->synth, (uint8_t)app->seq_active_notes[i], 2);
    app->seq_active_count = 0;
}

static void seq_trigger_step(rmp_app* app, const rmp_seq_step* st)
{
    int i;
    float vel;
    if (!st->active) {
        if (!app->seq_tied_from_prev)
            seq_release_active(app);
        return;
    }
    seq_release_active(app);
    vel = st->accent ? 0.96f : 0.70f;
    if (st->chord == 0 || st->chord > CHORD_COUNT) {
        rmp_note_on(app->synth, st->note, vel, 2);
        app->seq_active_notes[0] = st->note;
        app->seq_active_count = 1;
    } else {
        int ci = st->chord - 1;
        int n = 4;
        for (i = 0; i < n; ++i) {
            int note = st->note + CHORD_INT[ci][i];
            if (note > 120) note = 120;
            rmp_note_on(app->synth, (uint8_t)note, vel * 0.85f, 2);
            app->seq_active_notes[app->seq_active_count++] = note;
        }
    }
}

static void seq_process_block(rmp_app* app, size_t frames)
{
    int on = app->seq_on;
    int pidx = app->seq_pat;
    const rmp_seq_pattern* pat;
    int bpm = app->arp_bpm;
    int len, step;
    double base_step, step_len, swing_ratio, gate_frac;

    if (!on) {
        if (app->seq_was_on) {
            seq_release_active(app);
            app->seq_was_on = 0;
            app->seq_gate_open = 0;
            app->seq_tied_from_prev = 0;
        }
        return;
    }
    if (pidx < 0 || pidx >= RMP_SEQ_PATTERNS) pidx = 0;
    pat = &app->seq_pats[pidx];
    len = pat->length < 1 ? 1 : (pat->length > RMP_SEQ_STEPS ? RMP_SEQ_STEPS : pat->length);
    if (bpm < 50) bpm = 50;
    if (bpm > 220) bpm = 220;
    base_step = (double)app->sample_rate * 60.0 / (double)bpm / 4.0;
    swing_ratio = (double)(pat->swing < 50 ? 50 : (pat->swing > 75 ? 75 : pat->swing)) / 50.0;
    gate_frac = (double)(pat->gate < 20 ? 20 : (pat->gate > 95 ? 95 : pat->gate)) / 100.0;

    if (!app->seq_was_on) {
        app->seq_was_on = 1;
        app->seq_step = 0;
        app->seq_phase_samples = 0.0;
        app->seq_tied_from_prev = 0;
        app->seq_gate_open = pat->steps[0].active;
        seq_trigger_step(app, &pat->steps[0]);
    }

    step = app->seq_step % len;
    step_len = (step & 1) ? base_step * (2.0 - swing_ratio) : base_step * swing_ratio;
    app->seq_phase_samples += (double)frames;

    if (app->seq_gate_open && !pat->steps[step].tie && app->seq_phase_samples >= step_len * gate_frac) {
        seq_release_active(app);
        app->seq_gate_open = 0;
    }
    if (app->seq_phase_samples >= step_len) {
        int prev_tie = pat->steps[step].tie;
        app->seq_phase_samples -= step_len;
        step = (step + 1) % len;
        app->seq_step = step;
        app->seq_tied_from_prev = prev_tie;
        if (pat->steps[step].active) {
            app->seq_gate_open = 1;
            seq_trigger_step(app, &pat->steps[step]);
        } else if (!prev_tie) {
            seq_release_active(app);
            app->seq_gate_open = 0;
        }
    }
}

static void audio_callback(void* userdata, Uint8* stream, int len)
{
    rmp_app* app = (rmp_app*)userdata;
    int16_t* pcm = (int16_t*)stream;
    size_t frames = (size_t)len / (sizeof(int16_t) * 2);
    float g = app->sys_gain;
    if (app->seq_on) {
        if (app->arp_was_on) { arp_release_active(app); app->arp_was_on = 0; }
        seq_process_block(app, frames);
    } else {
        if (app->seq_was_on) { seq_release_active(app); app->seq_was_on = 0; }
        arp_process_block(app, frames);
    }
    rmp_render_s16(app->synth, pcm, frames);
    if (g <= 0.0001f) {
        memset(pcm, 0, frames * sizeof(int16_t) * 2);
    } else if (g < 0.999f) {
        size_t i, n = frames * 2;
        for (i = 0; i < n; ++i)
            pcm[i] = (int16_t)((float)pcm[i] * g);
    }
}

static int open_audio(rmp_app* app)
{
    SDL_AudioSpec want, have;
    memset(&want, 0, sizeof(want));
    want.freq = app->sample_rate;
    want.format = AUDIO_S16SYS;
    want.channels = 2;
    want.samples = (Uint16)app->buffer_frames;
    want.callback = audio_callback;
    want.userdata = app;

    app->audio_dev = SDL_OpenAudioDevice(NULL, 0, &want, &have, 0);
    if (!app->audio_dev) {
        fprintf(stderr, "audio: SDL_OpenAudioDevice failed: %s\n", SDL_GetError());
        return 0;
    }
    app->sample_rate = have.freq;
    app->buffer_frames = have.samples;
    rmp_set_sample_rate(app->synth, (float)have.freq);
    fprintf(stderr, "audio: %d Hz, %d frames (%s)\n",
            have.freq, have.samples, SDL_GetCurrentAudioDriver());
    SDL_PauseAudioDevice(app->audio_dev, 0);
    return 1;
}

static void close_audio(rmp_app* app)
{
    if (app->audio_dev) {
        SDL_CloseAudioDevice(app->audio_dev);
        app->audio_dev = 0;
    }
}

static void load_settings(rmp_app* app, int* last_preset)
{
    char path[600], line[128];
    FILE* f;
    snprintf(path, sizeof(path), "%s/settings.cfg", app->home_dir);
    f = fopen(path, "r");
    if (!f) return;
    while (fgets(line, sizeof(line), f)) {
        int v;
        if (sscanf(line, "buffer=%d", &v) == 1 && (v == 128 || v == 256 || v == 512 || v == 1024))
            app->buffer_frames = v;
        else if (sscanf(line, "eco=%d", &v) == 1)
            app->eco_mode = v ? 1 : 0;
        else if (sscanf(line, "max_poly=%d", &v) == 1 && v >= 1 && v <= 16)
            app->max_poly = v;
        else if (sscanf(line, "midi_ch=%d", &v) == 1 && v >= 0 && v <= 16)
            app->midi_channel = v;
        else if (sscanf(line, "confirm_south=%d", &v) == 1)
            app->confirm_south = v ? 1 : 0;
        else if (sscanf(line, "scanlines=%d", &v) == 1)
            app->scanlines = v ? 1 : 0;
        else if (sscanf(line, "arp_bpm=%d", &v) == 1 && v >= 50 && v <= 220)
            app->arp_bpm = v;
        else if (sscanf(line, "preset=%d", &v) == 1 && v >= 0)
            *last_preset = v;
    }
    fclose(f);
}

void app_set_sys_volume(rmp_app* app, int pct, int show_toast)
{
    char msg[48];
    if (!app) return;
    if (pct < 0) pct = 0;
    if (pct > 100) pct = 100;
    app->sys_vol_pct = pct;
    if (app->sys_muted || pct == 0) {
        app->sys_gain = 0.0f;
    } else {
        float x = (float)pct / 100.0f;
        app->sys_gain = x * sqrtf(x); /* gentle perceptual curve */
    }
    if (show_toast) {
        if (app->sys_muted || pct == 0)
            snprintf(msg, sizeof(msg), "VOLUME: MUTED");
        else
            snprintf(msg, sizeof(msg), "VOLUME: %d%%", pct);
        app_toast(app, msg, 1.2);
    }
}

/* Poll TrimUI / Spruce /tmp/system/set_volume (0..20) when present */
static void poll_sys_volume_file(rmp_app* app, int show_toast)
{
    FILE* f = fopen("/tmp/system/set_volume", "r");
    int v = -1;
    if (!f) return;
    if (fscanf(f, "%d", &v) == 1 && v >= 0 && v <= 20) {
        if (v != app->sys_vol_file_last) {
            app->sys_vol_file_last = v;
            app->sys_muted = (v == 0);
            app_set_sys_volume(app, v * 5, show_toast);
        }
    }
    fclose(f);
}

void app_save_settings(const rmp_app* app)
{
    char path[600], tmp[612];
    FILE* f;
    snprintf(path, sizeof(path), "%s/settings.cfg", app->home_dir);
    snprintf(tmp, sizeof(tmp), "%s.tmp", path);
    f = fopen(tmp, "w");
    if (!f) return;
    fprintf(f, "buffer=%d\n", app->buffer_frames);
    fprintf(f, "eco=%d\n", app->eco_mode);
    fprintf(f, "max_poly=%d\n", app->max_poly);
    fprintf(f, "midi_ch=%d\n", (int)app->midi_channel);
    fprintf(f, "confirm_south=%d\n", app->confirm_south);
    fprintf(f, "scanlines=%d\n", app->scanlines);
    fprintf(f, "arp_bpm=%d\n", (int)app->arp_bpm);
    fprintf(f, "preset=%d\n", rmp_preset_current(app->synth));
    fclose(f);
    rename(tmp, path);
}

static int try_load_fw(rmp_app* app, const char* path)
{
    char err[128] = { 0 };
    int ok;
    app_lock_audio(app);
    ok = rmp_load_firmware_file(app->synth, path, err, sizeof(err));
    app_unlock_audio(app);
    if (ok) {
        char lbl[64];
        rmp_firmware_label(app->synth, lbl, sizeof(lbl));
        snprintf(app->fw_status, sizeof(app->fw_status), "OK: %s", lbl);
        fprintf(stderr, "firmware: linked %s (%s)\n", path, lbl);
        return 1;
    }
    snprintf(app->fw_status, sizeof(app->fw_status), "ERR: %s", err);
    return 0;
}

int app_scan_firmware(rmp_app* app, const char* explicit_path)
{
    char dir_path[600], full[768];
    DIR* d;
    struct dirent* de;

    if (explicit_path && explicit_path[0]) {
        if (try_load_fw(app, explicit_path))
            return 1;
    }

    snprintf(dir_path, sizeof(dir_path), "%s/firmware", app->home_dir);
    d = opendir(dir_path);
    if (!d) {
        snprintf(app->fw_status, sizeof(app->fw_status), "NO firmware/ DIR");
        return 0;
    }
    while ((de = readdir(d)) != NULL) {
        if (!ends_with_ci(de->d_name, ".syx")) continue;
        snprintf(full, sizeof(full), "%s/%s", dir_path, de->d_name);
        if (try_load_fw(app, full)) {
            closedir(d);
            return 1;
        }
    }
    closedir(d);
    if (!app->fw_status[0])
        snprintf(app->fw_status, sizeof(app->fw_status), "NO VALID .SYX FOUND");
    return 0;
}

int app_import_syx_dir(rmp_app* app)
{
    char dir_path[600], full[768], err[128];
    DIR* d;
    struct dirent* de;
    int imported = 0;
    snprintf(dir_path, sizeof(dir_path), "%s/presets", app->home_dir);
    d = opendir(dir_path);
    if (!d) return 0;
    while ((de = readdir(d)) != NULL) {
        if (!ends_with_ci(de->d_name, ".syx")) continue;
        snprintf(full, sizeof(full), "%s/%s", dir_path, de->d_name);
        if (rmp_preset_import_syx_file(app->synth, full, err, sizeof(err)) >= 0)
            imported++;
    }
    closedir(d);
    if (imported > 0) {
        char msg[64];
        snprintf(msg, sizeof(msg), "IMPORTED %d .SYX PATCH(ES)", imported);
        app_toast(app, msg, 2.0);
    }
    return imported;
}

static void pump_render_frames(rmp_app* app, int total_frames)
{
    int16_t buf[512 * 2];
    while (total_frames > 0) {
        int n = total_frames > 512 ? 512 : total_frames;
        rmp_render_s16(app->synth, buf, (size_t)n);
        total_frames -= n;
    }
}

static void run_tour(rmp_app* app, const char* out_dir)
{
    char path[640];
    int16_t dummy[512 * 2];
    int i;
    mkdir_p(out_dir);

    if (!rmp_is_unlocked(app->synth)) {
        gfx_begin(OLED_BG);
        ui_draw(app, now_sec());
        gfx_scanlines(app->scanlines);
        snprintf(path, sizeof(path), "%s/screenshot-locked.bmp", out_dir);
        gfx_screenshot(path);
        gfx_end();
        fprintf(stderr, "tour: saved %s\n", path);
        return;
    }

    struct { const char* name; int page; int mod; int setup; int preset; int warm; } shots[] = {
        { "play",  PAGE_PLAY,  0, 0, 2,  16000 }, /* WIDE SAW STACK - vivid scope */
        { "seq",   PAGE_SEQ,   0, 0, 1,  12000 }, /* PEAK BASS - 16-step sequencer */
        { "osc",   PAGE_OSC,   0, 0, 3,  12000 }, /* GLASS PAD - wavetables */
        { "flt",   PAGE_FLT,   0, 0, 6,  10000 }, /* ACID LEAD - resonant LP24 */
        { "env",   PAGE_ENV,   0, 0, 3,  10000 }, /* GLASS PAD - long AHDSR */
        { "lfo",   PAGE_LFO,   0, 0, 11, 10000 }, /* HOLLOW FIFTHS */
        { "mod",   PAGE_LFO,   1, 0, 25, 10000 }, /* PeakDist03 - populated mod matrix */
        { "fx",    PAGE_FX,    0, 0, 3,  10000 }, /* GLASS PAD - full FX */
        { "patch", PAGE_PATCH, 0, 0, 3,  8000 },
        { "setup", PAGE_PATCH, 0, 1, 3,  8000 },
    };

    app->arp_on = 1;
    app->arp_step = 4;
    app->seq_on = 1;
    app->seq_step = 6;

    for (i = 0; i < (int)(sizeof(shots) / sizeof(shots[0])); ++i) {
        int p = shots[i].preset;
        if (p >= rmp_preset_count(app->synth)) p = 0;
        rmp_preset_load(app->synth, p);
        rmp_note_on(app->synth, 48, 0.85f, 0);
        rmp_note_on(app->synth, 55, 0.78f, 0);
        rmp_note_on(app->synth, 60, 0.82f, 0);
        rmp_note_on(app->synth, 63, 0.75f, 0);
        pump_render_frames(app, shots[i].warm);
        rmp_render_s16(app->synth, dummy, 256);
        app->page = shots[i].page;
        app->show_mod = shots[i].mod;
        app->show_setup = shots[i].setup;
        rmp_get_scope(app->synth, app->scope, RMP_SCOPE_LEN);
        gfx_begin(OLED_BG);
        ui_draw(app, now_sec());
        gfx_scanlines(app->scanlines);
        snprintf(path, sizeof(path), "%s/screenshot-%s.bmp", out_dir, shots[i].name);
        gfx_screenshot(path);
        gfx_end();
        fprintf(stderr, "tour: saved %s\n", path);
    }
}

static void print_usage(void)
{
    printf(
        "ReplicantMiniPeak - Portable monochrome OLED wavetable synthesizer\n"
        "Usage: replicantminipeak [options]\n"
        "  --fullscreen        Launch fullscreen (default on handhelds)\n"
        "  --windowed          Launch in a resizable window (default on desktop)\n"
        "  --scale N           Window scale factor (default 1)\n"
        "  --width N           Force logical width (640..864, default auto)\n"
        "  --rate HZ           Audio sample rate (default 48000)\n"
        "  --buffer N          Audio buffer frames (128/256/512/1024, default 256)\n"
        "  --home DIR          Data directory (overrides RMP_HOME)\n"
        "  --firmware PATH     Path to Novation Peak firmware .syx\n"
        "  --eco               Start in 1X ECO mode (default, best for handhelds)\n"
        "  --hq                Start in 2X HQ oversampling mode\n"
        "  --no-scanlines      Disable subtle OLED scanline overlay\n"
        "  --tour DIR          Capture all UI pages as BMP screenshots and exit\n"
        "  --help              Show this help\n"
    );
}

int main(int argc, char** argv)
{
    rmp_app app;
    input_state in;
    memset(&in, 0, sizeof(in));
    int fullscreen = 0, scale = 1, width = 0;
    int eco_override = -1;
    int last_preset = 3; /* GLASS PAD */
    const char* fw_arg = getenv("RMP_FIRMWARE");
    const char* home_env = getenv("RMP_HOME");
    const char* width_env = getenv("RMP_WIDTH");
    const char* tour_dir = NULL;
    char preset_dir[600];
    int i;

    memset(&app, 0, sizeof(app));
    app.sample_rate = 48000;
    app.buffer_frames = 256;
    app.eco_mode = 1;
    app.max_poly = 6;
    app.scanlines = 0;
    app.running = 1;
    app.sys_gain = 1.0f;
    app.sys_vol_pct = 100;
    app.sys_vol_file_last = -1;
    app.preview_note = -1;
    app.play_octave = 3;
    app.play_key = 0;
    app.arp_bpm = 120;
    app.arp_mode = ARP_UP;
    app.arp_chord = CHORD_MIN;
    app.arp_root = 48;
    app.arp_octaves = 1;

    snprintf(app.home_dir, sizeof(app.home_dir), "%s",
             (home_env && home_env[0]) ? home_env : ".");
    if (width_env && width_env[0])
        width = atoi(width_env);

    for (i = 1; i < argc; ++i) {
        if (!strcmp(argv[i], "--fullscreen")) fullscreen = 1;
        else if (!strcmp(argv[i], "--windowed")) fullscreen = 0;
        else if (!strcmp(argv[i], "--scale") && i + 1 < argc) scale = atoi(argv[++i]);
        else if (!strcmp(argv[i], "--width") && i + 1 < argc) width = atoi(argv[++i]);
        else if (!strcmp(argv[i], "--rate") && i + 1 < argc) app.sample_rate = atoi(argv[++i]);
        else if (!strcmp(argv[i], "--buffer") && i + 1 < argc) app.buffer_frames = atoi(argv[++i]);
        else if (!strcmp(argv[i], "--home") && i + 1 < argc)
            snprintf(app.home_dir, sizeof(app.home_dir), "%s", argv[++i]);
        else if (!strcmp(argv[i], "--firmware") && i + 1 < argc) fw_arg = argv[++i];
        else if (!strcmp(argv[i], "--eco")) eco_override = 1;
        else if (!strcmp(argv[i], "--hq")) eco_override = 0;
        else if (!strcmp(argv[i], "--no-scanlines")) app.scanlines = 0;
        else if (!strcmp(argv[i], "--tour") && i + 1 < argc) tour_dir = argv[++i];
        else if (!strcmp(argv[i], "--help") || !strcmp(argv[i], "-h")) {
            print_usage();
            return 0;
        }
    }

    mkdir_p(app.home_dir);
    snprintf(preset_dir, sizeof(preset_dir), "%s/presets", app.home_dir);
    mkdir_p(preset_dir);
    seq_init_defaults(&app);
    load_settings(&app, &last_preset);
    app_load_sequences(&app);
    if (eco_override >= 0) {
        app.eco_mode = eco_override;
        if (!eco_override && app.max_poly < 8) app.max_poly = 8;
    }

    if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_AUDIO | SDL_INIT_GAMECONTROLLER | SDL_INIT_JOYSTICK) != 0) {
        fprintf(stderr, "SDL_Init: %s\n", SDL_GetError());
        return 1;
    }

    if (!gfx_init(fullscreen, scale, width)) {
        SDL_Quit();
        return 1;
    }

    app.synth = rmp_create((float)app.sample_rate, preset_dir, app.eco_mode);
    if (!app.synth) {
        fprintf(stderr, "rmp_create failed\n");
        gfx_shutdown();
        SDL_Quit();
        return 1;
    }
    rmp_set_handheld_limits(app.synth, app.eco_mode, app.max_poly);
    app_scan_firmware(&app, fw_arg);
    app_import_syx_dir(&app);

    if (last_preset < rmp_preset_count(app.synth))
        rmp_preset_load(app.synth, last_preset);

    if (tour_dir) {
        run_tour(&app, tour_dir);
        rmp_destroy(app.synth);
        gfx_shutdown();
        SDL_Quit();
        return 0;
    }

    input_init(app.confirm_south);
    poll_sys_volume_file(&app, 0);
    open_audio(&app);
    midi_linux_start(app.synth, &app.midi_channel);

    while (app.running) {
        Uint32 t0 = SDL_GetTicks();
        double now = (double)t0 * 0.001;
        int pc;
        static Uint32 last_vol_poll = 0;
        if (t0 - last_vol_poll >= 120) {
            last_vol_poll = t0;
            poll_sys_volume_file(&app, 1);
        }

        input_update(&in);
        if (in.quit) {
            app.running = 0;
            break;
        }

        pc = rmp_pop_program_change(app.synth);
        if (pc >= 0)
            app_load_preset(&app, pc);

        ui_update(&app, &in, now);

        if (app.dirty_audio) {
            close_audio(&app);
            open_audio(&app);
            app.dirty_audio = 0;
        }

        rmp_get_scope(app.synth, app.scope, RMP_SCOPE_LEN);
        gfx_begin(OLED_BG);
        ui_draw(&app, now);
        gfx_scanlines(app.scanlines);
        gfx_end();

        {
            Uint32 dt = SDL_GetTicks() - t0;
            if (dt < 25)
                SDL_Delay(25 - dt);
        }
    }

    app_save_settings(&app);
    app_save_sequences(&app);
    midi_linux_stop();
    close_audio(&app);
    input_shutdown();
    rmp_destroy(app.synth);
    gfx_shutdown();
    SDL_Quit();
    return 0;
}
