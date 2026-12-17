/*
 * ReplicantMiniPeak - C FFI wrapper over peak-core (Rust DSP)
 * Copyright (c) 2026 Daniel Rojas Grasset (DanimanX) - MIT License
 */
#ifndef PEAK_FFI_H
#define PEAK_FFI_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define RMP_PARAM_COUNT 92
#define RMP_MOD_SLOTS   16
#define RMP_SCOPE_LEN   256

/* Parameter indices matching peak_core::params::P (0..91) */
enum {
    RMP_P_OSC1_LEVEL = 0,
    RMP_P_OSC1_SHAPE,
    RMP_P_OSC1_TUNE,
    RMP_P_OSC1_FINE,
    RMP_P_OSC2_LEVEL,
    RMP_P_OSC2_SHAPE,
    RMP_P_OSC2_TUNE,
    RMP_P_OSC2_FINE,
    RMP_P_OSC3_LEVEL,
    RMP_P_OSC3_SHAPE,
    RMP_P_OSC3_TUNE,
    RMP_P_OSC3_FINE,
    RMP_P_NOISE_LEVEL,
    RMP_P_RING_LEVEL,
    RMP_P_CUTOFF,
    RMP_P_RESO,
    RMP_P_DRIVE,
    RMP_P_FILTER_ENV_AMT,
    RMP_P_KEYTRACK,
    RMP_P_FILTER_TYPE,
    RMP_P_AMP_ATTACK,
    RMP_P_AMP_DECAY,
    RMP_P_AMP_SUSTAIN,
    RMP_P_AMP_RELEASE,
    RMP_P_FILTER_ATTACK,
    RMP_P_FILTER_DECAY,
    RMP_P_FILTER_SUSTAIN,
    RMP_P_FILTER_RELEASE,
    RMP_P_LFO1_RATE,
    RMP_P_LFO1_SHAPE,
    RMP_P_LFO1_DEPTH,
    RMP_P_LFO1_DEST,
    RMP_P_LFO2_RATE,
    RMP_P_LFO2_SHAPE,
    RMP_P_LFO2_DEPTH,
    RMP_P_LFO2_DEST,
    RMP_P_DIST,
    RMP_P_CHORUS,
    RMP_P_DELAY_TIME,
    RMP_P_DELAY_FEEDBACK,
    RMP_P_DELAY_MIX,
    RMP_P_REVERB_SIZE,
    RMP_P_REVERB_MIX,
    RMP_P_GLIDE,
    RMP_P_POLYPHONY,
    RMP_P_BEND_RANGE,
    RMP_P_VOLUME,
    RMP_P_OSC1_SHAPE_AMT,
    RMP_P_OSC2_SHAPE_AMT,
    RMP_P_OSC3_SHAPE_AMT,
    RMP_P_OSC3_FILTER_MOD,
    RMP_P_AMP_HOLD,
    RMP_P_FILTER_HOLD,
    RMP_P_LFO1_FADE,
    RMP_P_LFO2_FADE,
    RMP_P_FM12,
    RMP_P_FM23,
    RMP_P_DRIFT,
    RMP_P_DIVERGE,
    RMP_P_NOISE_TONE,
    RMP_P_OSC1_VSYNC,
    RMP_P_OSC2_VSYNC,
    RMP_P_OSC3_VSYNC,
    RMP_P_OSC1_SAW_DENSITY,
    RMP_P_OSC2_SAW_DENSITY,
    RMP_P_OSC3_SAW_DENSITY,
    RMP_P_SAW_DENSITY_DETUNE,
    RMP_P_FM31,
    RMP_P_POST_FILTER_DIST,
    RMP_P_MOD_ENV2_ATTACK,
    RMP_P_MOD_ENV2_HOLD,
    RMP_P_MOD_ENV2_DECAY,
    RMP_P_MOD_ENV2_SUSTAIN,
    RMP_P_MOD_ENV2_RELEASE,
    RMP_P_AMP_VEL_SENS,
    RMP_P_FILTER_VEL_SENS,
    RMP_P_LFO3_RATE,
    RMP_P_LFO3_SHAPE,
    RMP_P_LFO4_RATE,
    RMP_P_LFO4_SHAPE,
    RMP_P_VOICE_MODE,
    RMP_P_UNISON_VOICES,
    RMP_P_UNISON_DETUNE,
    RMP_P_UNISON_SPREAD,
    RMP_P_ANIMATE1,
    RMP_P_ANIMATE2,
    RMP_P_CHORUS_TYPE,
    RMP_P_REVERB_TYPE,
    RMP_P_REVERB_DAMP,
    RMP_P_REVERB_MOD,
    RMP_P_DELAY_RATIO,
    RMP_P_OVERSAMPLE
};

typedef struct RmpSynth RmpSynth;

/* Lifecycle */
RmpSynth* rmp_create(float sample_rate, const char* preset_dir, int eco_default);
void      rmp_destroy(RmpSynth* s);
void      rmp_reset(RmpSynth* s);
void      rmp_set_sample_rate(RmpSynth* s, float sample_rate);

/* Handheld defaults / ECO mode:
 * When eco_mode != 0, loading a preset forces 1X ECO and clamps polyphony to max_poly. */
void      rmp_set_handheld_limits(RmpSynth* s, int eco_mode, int max_poly);
int       rmp_get_eco_mode(const RmpSynth* s);
int       rmp_get_max_poly(const RmpSynth* s);

/* Firmware gate */
int       rmp_load_firmware_file(RmpSynth* s, const char* path, char* err, size_t err_len);
int       rmp_load_firmware_bytes(RmpSynth* s, const uint8_t* data, size_t len, const char* label, char* err, size_t err_len);
int       rmp_is_unlocked(const RmpSynth* s);
int       rmp_is_firmware_verified(const RmpSynth* s);
void      rmp_firmware_label(const RmpSynth* s, char* out, size_t out_len);
void      rmp_firmware_sha_short(const RmpSynth* s, char* out, size_t out_len);

/* Real-time safe audio rendering (call from audio thread only, zero allocation) */
void      rmp_render_f32(RmpSynth* s, float* interleaved_lr, size_t frames);
void      rmp_render_s16(RmpSynth* s, int16_t* interleaved_lr, size_t frames);

/* Lock-free events (from_midi: 0 = UI/arp thread, 1 = MIDI thread) */
void      rmp_note_on(RmpSynth* s, uint8_t note, float velocity, int from_midi);
void      rmp_note_off(RmpSynth* s, uint8_t note, int from_midi);
void      rmp_all_notes_off(RmpSynth* s, int from_midi);
void      rmp_pitch_bend(RmpSynth* s, float normalized, int from_midi);
void      rmp_mod_wheel(RmpSynth* s, float value, int from_midi);
void      rmp_aftertouch(RmpSynth* s, float value, int from_midi);

/* Parse a single 1..3 byte MIDI channel message (returns 1 if handled) */
int       rmp_push_midi_msg(RmpSynth* s, uint8_t status, uint8_t d1, uint8_t d2, int from_midi);

/* Pending program change from MIDI thread (-1 if none) */
int       rmp_pop_program_change(RmpSynth* s);

/* Metering & scope (lock-free, safe from UI thread) */
uint32_t  rmp_active_voices(const RmpSynth* s);
float     rmp_peak_level(const RmpSynth* s);
void      rmp_get_scope(const RmpSynth* s, float* out, size_t len);
void      rmp_eval_wave(const RmpSynth* s, int table_idx, float shape_amt, float* out, size_t len);

/* Parameters (lock-free atomic shadow synced at start of each render block) */
int       rmp_param_count(void);
float     rmp_param_get(const RmpSynth* s, int idx);
void      rmp_param_set(RmpSynth* s, int idx, float value);
float     rmp_param_get_norm(const RmpSynth* s, int idx);
void      rmp_param_set_norm(RmpSynth* s, int idx, float norm);
void      rmp_param_step(RmpSynth* s, int idx, int delta, int fine);
void      rmp_param_reset(RmpSynth* s, int idx);
void      rmp_param_label(int idx, char* out, size_t out_len);
void      rmp_param_format(const RmpSynth* s, int idx, char* out, size_t out_len);
int       rmp_param_choice_count(int idx);
int       rmp_param_is_bipolar(int idx);

/* Modulation matrix (16 slots) */
int       rmp_mod_source_count(void);
int       rmp_mod_dest_count(void);
void      rmp_mod_source_label(int idx, char* out, size_t out_len);
void      rmp_mod_dest_label(int idx, char* out, size_t out_len);
void      rmp_mod_get(const RmpSynth* s, int slot, int* src1, int* src2, float* depth, int* dest);
void      rmp_mod_set(RmpSynth* s, int slot, int src1, int src2, float depth, int dest);

/* Presets (call load/store/reload from UI thread with audio paused/locked if live) */
int       rmp_preset_count(const RmpSynth* s);
int       rmp_preset_current(const RmpSynth* s);
void      rmp_preset_name(const RmpSynth* s, int idx, char* out, size_t out_len);
int       rmp_preset_is_factory(const RmpSynth* s, int idx);
int       rmp_preset_load(RmpSynth* s, int idx);
int       rmp_preset_store(RmpSynth* s, const char* name);
int       rmp_preset_import_syx_file(RmpSynth* s, const char* path, char* err, size_t err_len);
void      rmp_preset_reload(RmpSynth* s);

/* Current patch name */
void      rmp_patch_name(const RmpSynth* s, char* out, size_t out_len);
void      rmp_patch_set_name(RmpSynth* s, const char* name);

#ifdef __cplusplus
}
#endif

#endif /* PEAK_FFI_H */
