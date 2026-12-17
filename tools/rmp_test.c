/*
 * ReplicantMiniPeak - C FFI & DSP core self-test
 * Copyright (c) 2026 Daniel Rojas Grasset (DanimanX) - MIT License
 */
#include "peak_ffi.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

static int g_pass = 0, g_fail = 0;

#define CHECK(cond, msg) do { \
    if (cond) { g_pass++; } \
    else { fprintf(stderr, "FAIL: %s (line %d)\n", msg, __LINE__); g_fail++; } \
} while (0)

static void make_synthetic_fw(uint8_t* out, size_t* out_len)
{
    size_t pos = 0;
    int i;
    for (i = 0; i < 128; ++i) {
        out[pos++] = 0xF0;
        out[pos++] = 0x00;
        out[pos++] = 0x20;
        out[pos++] = 0x29;
        out[pos++] = 0x00;
        out[pos++] = 0x71;
        out[pos++] = 0x00;
        out[pos++] = 0x7E;
        out[pos++] = (uint8_t)(i % 128);
        out[pos++] = 0xF7;
    }
    *out_len = pos;
}

int main(void)
{
    const char* tmp_dir = "/tmp/rmp_test_presets";
    char err[128], buf[64];
    uint8_t fw[2048];
    size_t fw_len = 0;
    float fbuf[512 * 2];
    int16_t sbuf[512 * 2];
    float scope[RMP_SCOPE_LEN];
    float wave[64];
    RmpSynth* s;
    int i;

    mkdir(tmp_dir, 0755);

    /* 1. Create synth */
    CHECK(rmp_param_count() == RMP_PARAM_COUNT, "param count == 92");
    s = rmp_create(48000.0f, tmp_dir, 1);
    CHECK(s != NULL, "rmp_create succeeds");
    CHECK(rmp_is_unlocked(s) == 0, "starts locked");
    CHECK(rmp_get_eco_mode(s) == 1, "starts in 1X ECO");
    CHECK(rmp_get_max_poly(s) == 6, "starts with 6-voice cap");

    /* 2. Locked gate must be strictly silent */
    rmp_note_on(s, 60, 0.9f, 0);
    rmp_render_f32(s, fbuf, 512);
    {
        float max_a = 0.0f;
        for (i = 0; i < 1024; ++i)
            if (fabsf(fbuf[i]) > max_a) max_a = fabsf(fbuf[i]);
        CHECK(max_a == 0.0f, "locked output is silent");
    }

    /* 3. Reject invalid firmware */
    CHECK(rmp_load_firmware_bytes(s, (const uint8_t*)"not sysex", 9, "bad.syx", err, sizeof(err)) == 0,
          "rejects garbage firmware");
    CHECK(rmp_is_unlocked(s) == 0, "still locked after invalid firmware");

    /* 4. Accept synthetic firmware */
    make_synthetic_fw(fw, &fw_len);
    CHECK(rmp_load_firmware_bytes(s, fw, fw_len, "synth.syx", err, sizeof(err)) == 1,
          "accepts synthetic firmware");
    CHECK(rmp_is_unlocked(s) == 1, "unlocked after synthetic firmware");
    rmp_firmware_sha_short(s, buf, sizeof(buf));
    CHECK(strlen(buf) == 12, "sha_short is 12 hex chars");

    /* 5. Presets (19 factory + 11 PeakDist03 = 30 minimum) */
    CHECK(rmp_preset_count(s) >= 30, "at least 30 bundled presets");
    CHECK(rmp_preset_load(s, 3) == 1, "load preset 3 (GLASS PAD)");
    rmp_patch_name(s, buf, sizeof(buf));
    CHECK(strlen(buf) > 0, "patch name non-empty");
    CHECK((int)rmp_param_get(s, RMP_P_OVERSAMPLE) == 1, "eco mode preserved after preset load");

    /* 6. Parameter get/set/format across all 92 params */
    for (i = 0; i < RMP_PARAM_COUNT; ++i) {
        char lbl[32], fmt[32];
        rmp_param_label(i, lbl, sizeof(lbl));
        rmp_param_format(s, i, fmt, sizeof(fmt));
        CHECK(lbl[0] != 0, "param label non-empty");
        CHECK(fmt[0] != 0, "param format non-empty");
    }
    rmp_param_set_norm(s, RMP_P_CUTOFF, 0.75f);
    CHECK(fabsf(rmp_param_get_norm(s, RMP_P_CUTOFF) - 0.75f) < 0.02f, "cutoff norm round-trip");

    /* 7. Mod matrix round-trip */
    CHECK(rmp_mod_source_count() > 5, "mod sources > 5");
    CHECK(rmp_mod_dest_count() > 5, "mod dests > 5");
    rmp_mod_set(s, 2, 1, 2, 0.45f, 3);
    {
        int s1 = -1, s2 = -1, dst = -1;
        float dp = 0.0f;
        rmp_mod_get(s, 2, &s1, &s2, &dp, &dst);
        CHECK(s1 == 1 && s2 == 2 && dst == 3 && fabsf(dp - 0.45f) < 0.001f, "mod slot round-trip");
    }

    /* 8. MIDI message parsing & audio output (no NaN/Inf) */
    rmp_preset_load(s, 1); /* PEAK BASS */
    CHECK(rmp_push_midi_msg(s, 0x90, 48, 110, 1) == 1, "MIDI note-on");
    CHECK(rmp_push_midi_msg(s, 0xB0, 74, 100, 1) == 1, "MIDI CC74 cutoff");
    CHECK(rmp_push_midi_msg(s, 0xC0, 5, 0, 1) == 1, "MIDI program change");
    CHECK(rmp_pop_program_change(s) == 5, "pop program change == 5");
    CHECK(rmp_pop_program_change(s) == -1, "second pop == -1");

    {
        float max_a = 0.0f;
        int finite_ok = 1;
        for (i = 0; i < 8; ++i) {
            int k;
            rmp_render_f32(s, fbuf, 512);
            for (k = 0; k < 1024; ++k) {
                if (!isfinite(fbuf[k])) finite_ok = 0;
                if (fabsf(fbuf[k]) > max_a) max_a = fabsf(fbuf[k]);
            }
        }
        CHECK(finite_ok, "rendered audio is finite (no NaN/Inf)");
        CHECK(max_a > 0.01f && max_a <= 1.0f, "rendered audio audible and <= 1.0");
        CHECK(rmp_active_voices(s) >= 1, "active voices >= 1");
    }

    /* 9. S16 render, scope, and wavetable eval */
    rmp_render_s16(s, sbuf, 512);
    rmp_get_scope(s, scope, RMP_SCOPE_LEN);
    {
        int ok = 1;
        for (i = 0; i < RMP_SCOPE_LEN; ++i)
            if (!isfinite(scope[i])) ok = 0;
        CHECK(ok, "scope snapshot finite");
    }
    rmp_eval_wave(s, 8, 0.2f, wave, 64);
    {
        int ok = 1;
        for (i = 0; i < 64; ++i)
            if (!isfinite(wave[i]) || fabsf(wave[i]) > 1.01f) ok = 0;
        CHECK(ok, "wavetable preview finite and bounded");
    }

    /* 10. All notes off & 2X HQ switch */
    rmp_all_notes_off(s, 0);
    rmp_set_handheld_limits(s, 0, 8);
    CHECK(rmp_get_eco_mode(s) == 0, "switched to 2X HQ");
    rmp_note_on(s, 60, 0.8f, 2); /* arp ring */
    rmp_render_s16(s, sbuf, 256);
    CHECK(rmp_active_voices(s) >= 1, "arp ring triggers voice");

    /* 11. User preset store */
    CHECK(rmp_preset_store(s, "TEST_USER_PATCH") >= 0, "store user preset");

    rmp_destroy(s);

    printf("rmp_test: %d passed, %d failed\n", g_pass, g_fail);
    return g_fail == 0 ? 0 : 1;
}
