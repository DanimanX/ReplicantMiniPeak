# ReplicantMiniPeak v0.1.0

Initial public release of **ReplicantMiniPeak** — a portable monochrome OLED wavetable synthesizer for Linux ARM64 handhelds (PortMaster layout) and desktop, powered by the **ReplicantPeak** Rust DSP engine (`peak-core`).

## Highlights

- **ReplicantPeak DSP Core (`peak-core`)** compiled as a static Rust library (`peak-ffi`) with lock-free SPSC event rings and atomic parameter shadow (zero heap allocation inside the audio callback).
- **Authentic Monochrome OLED UI** inspired by the original Novation Peak: crisp ice-white-on-black palette, 1px wireframe frames, 8 voice activity LEDs, subtle optional scanlines, and adaptive logical width (`640..864 × 480`).
- **7 Complete Pages**: `PLAY` (oscilloscope, 2-octave keyboard, 4 quick macros, sample-accurate 16-step arpeggiator), `OSC` (3 NCOs with live wavetable previews, Vsync, Saw Density, FM, Mixer), `FLT` (live OTA filter response curve & overdrive), `ENV` (3 AHDSR envelopes with live contour graphs), `LFO` (LFO 1–4 + 16-slot Modulation Matrix), `FX` (Distortion, Animate 1/2, BBD/Ensemble Chorus, Stereo Tape Delay, Modulated Dattorro Reverb), and `PATCH` (32 bundled presets, user JSON save, `.syx` single-patch importer, and Voice/Handheld Setup).
- **Handheld-First Defaults**: starts in `1X ECO` oversampling with a 6-voice cap for Cortex-A53/A55 handhelds (H700, A133P, RK3566 / Replicant Recompiled Card), with `2X HQ` and up to 16 voices selectable in Setup.
- **USB MIDI & PortMaster Ready**: hot-plug ALSA raw MIDI (`/dev/snd/midiC*D*`), optional `f_midi` USB device gadget script, and automated GitHub Actions builds for `linux-x86_64` and `linux-aarch64-portmaster`.
