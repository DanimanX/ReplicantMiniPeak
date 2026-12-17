/*
 * ReplicantMiniPeak - Headless WAV demo renderer & speed benchmark
 * Copyright (c) 2026 Daniel Rojas Grasset (DanimanX) - MIT License
 */
#include "peak_ffi.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

static void write_u16_le(FILE* f, uint16_t v)
{
    uint8_t b[2] = { (uint8_t)(v & 0xFF), (uint8_t)(v >> 8) };
    fwrite(b, 1, 2, f);
}

static void write_u32_le(FILE* f, uint32_t v)
{
    uint8_t b[4] = {
        (uint8_t)(v & 0xFF), (uint8_t)((v >> 8) & 0xFF),
        (uint8_t)((v >> 16) & 0xFF), (uint8_t)((v >> 24) & 0xFF)
    };
    fwrite(b, 1, 4, f);
}

static void write_wav_header(FILE* f, uint32_t sr, uint32_t total_frames)
{
    uint32_t data_bytes = total_frames * 2 * sizeof(int16_t);
    fwrite("RIFF", 1, 4, f);
    write_u32_le(f, 36 + data_bytes);
    fwrite("WAVE", 1, 4, f);
    fwrite("fmt ", 1, 4, f);
    write_u32_le(f, 16);
    write_u16_le(f, 1); /* PCM */
    write_u16_le(f, 2); /* stereo */
    write_u32_le(f, sr);
    write_u32_le(f, sr * 4);
    write_u16_le(f, 4);
    write_u16_le(f, 16);
    fwrite("data", 1, 4, f);
    write_u32_le(f, data_bytes);
}

static double now_sec(void)
{
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (double)ts.tv_sec + (double)ts.tv_nsec * 1e-9;
}

static void make_synthetic_fw(uint8_t* out, size_t* out_len)
{
    size_t pos = 0;
    int i;
    for (i = 0; i < 128; ++i) {
        out[pos++] = 0xF0; out[pos++] = 0x00; out[pos++] = 0x20; out[pos++] = 0x29;
        out[pos++] = 0x00; out[pos++] = 0x71; out[pos++] = 0x00; out[pos++] = 0x7E;
        out[pos++] = (uint8_t)(i % 128); out[pos++] = 0xF7;
    }
    *out_len = pos;
}

int main(int argc, char** argv)
{
    const char* out_path = "demo.wav";
    const char* fw_path = NULL;
    int preset = 3; /* GLASS PAD */
    int eco = 1;
    int synthetic = 0;
    int sr = 48000;
    int seconds = 8;
    int i;
    char err[128];
    RmpSynth* s;
    FILE* f;
    int16_t buf[256 * 2];
    uint32_t total_frames, done = 0;
    double t0, t1;

    static const uint8_t chords[4][4] = {
        { 48, 55, 60, 63 }, /* Cm7-ish */
        { 44, 51, 56, 60 }, /* Ab */
        { 46, 53, 58, 62 }, /* Bb */
        { 48, 55, 60, 67 }, /* C5 */
    };

    for (i = 1; i < argc; ++i) {
        if (!strcmp(argv[i], "-o") && i + 1 < argc) out_path = argv[++i];
        else if (!strcmp(argv[i], "--firmware") && i + 1 < argc) fw_path = argv[++i];
        else if (!strcmp(argv[i], "--preset") && i + 1 < argc) preset = atoi(argv[++i]);
        else if (!strcmp(argv[i], "--hq")) eco = 0;
        else if (!strcmp(argv[i], "--eco")) eco = 1;
        else if (!strcmp(argv[i], "--synthetic-fw")) synthetic = 1;
        else if (!strcmp(argv[i], "--rate") && i + 1 < argc) sr = atoi(argv[++i]);
        else if (!strcmp(argv[i], "--seconds") && i + 1 < argc) seconds = atoi(argv[++i]);
    }

    s = rmp_create((float)sr, NULL, eco);
    if (!s) { fprintf(stderr, "rmp_create failed\n"); return 1; }

    if (fw_path) {
        if (!rmp_load_firmware_file(s, fw_path, err, sizeof(err))) {
            fprintf(stderr, "firmware error: %s\n", err);
            rmp_destroy(s);
            return 1;
        }
    } else if (synthetic) {
        uint8_t fw[2048];
        size_t fw_len = 0;
        make_synthetic_fw(fw, &fw_len);
        rmp_load_firmware_bytes(s, fw, fw_len, "synthetic.syx", err, sizeof(err));
    } else {
        fprintf(stderr, "Provide --firmware PATH or --synthetic-fw\n");
        rmp_destroy(s);
        return 1;
    }

    rmp_preset_load(s, preset);
    {
        char nm[64];
        rmp_patch_name(s, nm, sizeof(nm));
        printf("Rendering %ds @ %d Hz (%s), preset %02d: %s -> %s\n",
               seconds, sr, eco ? "1X ECO" : "2X HQ", preset + 1, nm, out_path);
    }

    f = fopen(out_path, "wb");
    if (!f) { perror(out_path); rmp_destroy(s); return 1; }
    total_frames = (uint32_t)(sr * seconds);
    write_wav_header(f, (uint32_t)sr, total_frames);

    t0 = now_sec();
    {
        int cur_chord = -1;
        uint32_t chord_len = (uint32_t)(sr * 2);
        while (done < total_frames) {
            int ci = (int)((done / chord_len) % 4);
            uint32_t n = total_frames - done > 256 ? 256 : total_frames - done;
            if (ci != cur_chord && done < total_frames - (uint32_t)sr) {
                if (cur_chord >= 0) rmp_all_notes_off(s, 0);
                for (i = 0; i < 4; ++i)
                    rmp_note_on(s, chords[ci][i], 0.78f, 0);
                cur_chord = ci;
            }
            if (done >= total_frames - (uint32_t)sr && cur_chord >= 0) {
                rmp_all_notes_off(s, 0);
                cur_chord = -1;
            }
            rmp_render_s16(s, buf, n);
            fwrite(buf, sizeof(int16_t) * 2, n, f);
            done += n;
        }
    }
    t1 = now_sec();
    fclose(f);
    rmp_destroy(s);

    printf("Done in %.3f s (%.1fx realtime)\n", t1 - t0, (double)seconds / (t1 - t0));
    return 0;
}
