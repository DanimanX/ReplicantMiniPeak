<p align="center">
  <img src="assets/hero-banner.png" alt="ReplicantMiniPeak concept artwork — matte-black Linux handheld running a monochrome OLED synthesizer interface connected to a MIDI keyboard" width="820">
</p>

<h1 align="center">ReplicantMiniPeak</h1>

<p align="center">
  <strong>Portable monochrome OLED wavetable synthesizer for Linux ARM64 handhelds and desktop.</strong><br>
  Powered by the <a href="https://github.com/DanimanX/ReplicantPeak">ReplicantPeak</a> Rust DSP engine, packaged for PortMaster like <a href="https://github.com/DanimanX/ReplicantX0X">ReplicantX0X</a>.
</p>

<p align="center">
  <a href="https://github.com/DanimanX/ReplicantMiniPeak/actions/workflows/build.yml"><img src="https://github.com/DanimanX/ReplicantMiniPeak/actions/workflows/build.yml/badge.svg" alt="Build"></a>
  <a href="LICENSE"><img src="https://img.shields.io/badge/license-MIT-white.svg" alt="MIT License"></a>
  <a href="https://x.com/DanimanX"><img src="https://img.shields.io/badge/follow-%40DanimanX-111111.svg?logo=x&logoColor=white" alt="Follow @DanimanX on X"></a>
</p>

<p align="center">
  <img src="assets/replicantminipeak-tour.gif" alt="Real SDL2 640x480 UI tour of ReplicantMiniPeak cycling through PLAY, SEQ, OSC, FLT, ENV, LFO, MOD MATRIX, FX, PATCH and SETUP" width="540">
</p>
<p align="center"><em>Real-time 640×480 monochrome OLED UI captured directly from the compiled SDL2 binary. (The hero banner, cover art, and app icon in <code>assets/</code> are AI-generated promotional artwork.)</em></p>

---

**ReplicantMiniPeak** brings the 3-oscillator hybrid wavetable engine of [ReplicantPeak](https://github.com/DanimanX/ReplicantPeak) to Linux ARM64 handhelds (**RK3566 / H700 / A133P**: RG353x, RG503, RGB30, RG34XX, RG35XX, TrimUI Smart Pro running ArkOS, ROCKNIX, muOS, Knulli, AmberELEC, JELOS, and the **Replicant Recompiled Card**), Raspberry Pi / SBCs, and desktop Linux/macOS.

It reuses `peak-core` unchanged as a static Rust library (`peak-ffi`) wrapped by a lightweight C99 + SDL2 front-end styled after the **original Novation Peak's crisp monochrome OLED display** — no `egui`, no X11/Wayland requirement, and no Unicorn CPU emulator overhead on handhelds.

## Features

- **Authentic Monochrome OLED UI** (`640..864 × 480` adaptive width):
  - Strictly monochrome ice-white-on-matte-black palette with 1px wireframe frames, corner registration ticks, inverted selection bars, 8 live **Voice Activity LEDs**, stereo peak meter, and optional subtle scanlines.
  - Adapts automatically from 4:3 (`640×480`) to 3:2 (`720×480`) and 16:9 (`854×480`).
  - Built-in bitmap font (Terminus, SIL OFL 1.1) — no external font assets required.
- **ReplicantPeak Hybrid DSP Engine (`peak-core`, zero-allocation audio callback):**
  - **3 New Oxford-style Oscillators** per voice with 64 mip-mapped 5-frame wavetables, virtual hard-sync (**Vsync**), **Saw Density & Detune**, FM triangle (`1→2`, `2→3`, `3→1`), **Drift**, **Diverge**, ring mod, and filtered noise.
  - **12/24 dB OTA Multimode Filter** (`LP`, `BP`, `HP`) with 3 analog-style distortion stages (pre-filter drive, per-voice post-filter distortion, global post-VCA distortion).
  - **3 AHDSR Envelopes** (Amp, Mod Env 1 / Filter, Mod Env 2), **4 LFOs** (2 per-voice with fade + 2 global), **16-Slot Modulation Matrix** (`SRC1 × SRC2 × DEPTH → DEST`), **Animate 1 & 2**, and **Unison**.
  - **Studio FX Chain**: Global Distortion, Multi-Tap BBD / 3-Phase Ensemble Chorus, Stereo Ratio Tape Delay, and Modulated Jon Dattorro Hall/Plate Reverb.
  - **All 92 parameters** exposed via a lock-free atomic shadow with SPSC event rings (UI, MIDI, and sample-accurate arpeggiator).
- **Playable Standalone or via USB MIDI:**
  - Dedicated **16-step sequencer (`SEQ` page)** with 4 persistent patterns (`sequences.cfg`), per-step pitch (`C1..C7`), gate, accent, tie/legato, optional chord voicing (`NOTE`, `MIN`, `MAJ`, `MIN7`, `MAJ7`, `SUS2`, `5TH`), length (`1..16`), swing (`50..75%`), gate length (`20..95%`), and a musical minor-scale random pattern generator.
  - Built-in **2-octave virtual OLED keyboard** and **sample-accurate 16-step arpeggiator** (`UP`, `DOWN`, `UP/DN`, `CHORD` across 6 chord types, `50..220 BPM`).
  - **USB MIDI host**: hot-plugs any class-compliant USB MIDI controller via `/dev/snd/midiC*D*` (no `libasound` needed), supporting notes, pitch bend, aftertouch, mod wheel, standard CCs, and program change.
  - **USB MIDI device mode**: optional `f_midi` gadget script (`scripts/usb_midi_gadget.sh`) so a PC/DAW sees the console as `ReplicantMiniPeak`.
- **Presets & `.syx` Import:**
  - **32 bundled presets** (21 factory presets + 11 Montfrooij `PeakDist03` patches).
  - Save user patches as JSON with the on-screen name editor, and import genuine 527-byte Novation Peak single-patch `.syx` dumps from `presets/`.
- **Handheld-First Performance:**
  - Defaults to **`1X ECO`** oversampling with a **6-voice cap** for Cortex-A53/A55 handhelds; switchable to **`2X HQ`** and up to **16 voices** in `PATCH → SETUP`.
- **Firmware Gate:**
  - Like `ReplicantPeak`, the engine stays silent and displays the locked OLED screen until a genuine Novation Peak firmware `.syx` is placed in `firmware/` (verified via SHA-256).

## Real UI Screenshots (640×480 SDL2)

| `PLAY` (Oscilloscope, Keyboard, Arp) | `SEQ` (16-Step Sequencer) |
|---|---|
| ![PLAY page](assets/screenshot-play.png) | ![SEQ page](assets/screenshot-seq.png) |
| **`OSC` (3 NCOs + Live Wavetables)** | **`FLT` (OTA Filter Response)** |
| ![OSC page](assets/screenshot-osc.png) | ![FLT page](assets/screenshot-flt.png) |
| **`ENV` (3× AHDSR Envelopes)** | **`LFO` (LFO 1–4)** |
| ![ENV page](assets/screenshot-env.png) | ![LFO page](assets/screenshot-lfo.png) |
| **`MOD MATRIX` (16 Slots)** | **`FX` (Dist / Chorus / Delay / Reverb)** |
| ![MOD MATRIX page](assets/screenshot-mod.png) | ![FX page](assets/screenshot-fx.png) |
| **`PATCH` (32 Presets + `.syx` Import)** | **`SETUP` (Voice & Handheld)** |
| ![PATCH page](assets/screenshot-patch.png) | ![SETUP page](assets/screenshot-setup.png) |

## Target ARM Hardware

| Tier | Example Devices / SoCs | Recommended Settings |
|---|---|---|
| **Budget Handhelds** | Anbernic RG34XX / RG35XX (**Allwinner H700**, 4× A53), TrimUI Smart Pro (**A133P**, 4× A53), 1 GB RAM | `1X ECO`, 4–6 voices, 256–512 frames |
| **Sweet Spot Handhelds** | RG353x, RGB30, RG503, **Replicant Recompiled Card** (**RK3566**, 4× A55), 1 GB RAM | `1X ECO`, 6–8 voices, 256 frames (`2X HQ` on lighter patches) |
| **Full Fidelity SBCs** | Raspberry Pi 4 (A72), Raspberry Pi 5 (A76), RK3588, Snapdragon/T820 handhelds | `2X HQ`, 8–16 voices, 128–256 frames |

> Note: The mip-mapped wavetable bank uses **25 MB** of RAM (`64 × 10 × 5 × 2048 × f32`), which fits easily on 1 GB Linux handhelds (~60–80 MB RSS total), though it is too large for bare-metal microcontrollers without external SDRAM.

## Install on a Handheld (PortMaster)

1. Download `ReplicantMiniPeak-<version>-aarch64.zip` from [Releases](https://github.com/DanimanX/ReplicantMiniPeak/releases) and unzip it into `/roms/ports/` (or `/userdata/roms/ports/` on Knulli).
2. Copy a genuine Novation Peak firmware `.syx` image into `replicantminipeak/firmware/` (see [Firmware](#firmware) below).
3. Launch **ReplicantMiniPeak** from the Ports menu.

```text
ReplicantMiniPeak.sh       launcher (PortMaster control.txt aware, direct fallback)
replicantminipeak/
  replicantminipeak        aarch64 binary (glibc 2.31 / SDL2 2.0.14+)
  firmware/                place your genuine peak-firmware-*.syx here
  presets/                 user JSON presets & optional .syx single patches
  fetch-firmware.sh        helper to download & verify official Peak firmware
  usb_midi_gadget.sh       optional USB MIDI device mode (touch "usb_gadget" to enable)
  port.json  cover.png  icon.png  screenshot.png
  README.md  LICENSE  docs/CONTROLS.md
```

Full button mappings and MIDI CC tables are documented in [`docs/CONTROLS.md`](docs/CONTROLS.md).

## Firmware

Proprietary Novation/Focusrite firmware images are **not** included in this repository or in release archives. Fetch and verify your own copy from Novation's public catalogue:

```sh
scripts/fetch-firmware.sh          # downloads and verifies firmware 2.2 + FPGA 2.1 into firmware/
```

## Build (Desktop / Native)

Requires Rust 1.80+, CMake 3.16+, a C99 compiler, `pkg-config`, and SDL2 (`libsdl2-dev` on Debian/Ubuntu, `sdl2` on Arch/Homebrew):

```sh
cargo test --workspace
cargo build --release -p peak-ffi
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j
ctest --test-dir build --output-on-failure
```

Run it:

```sh
./build/replicantminipeak --windowed --firmware firmware/peak-firmware-2.2-build2108.syx
```

Headless tools:

```sh
./build/rmp_test                                                    # 216 C FFI checks
./build/rmp_render --firmware firmware/peak-firmware-2.2-build2108.syx --eco -o demo.wav
./build/rmp_render --synthetic-fw --hq --seconds 4 -o bench.wav
```

## Cross-Compile for `aarch64` Handhelds

Uses Rust `aarch64-unknown-linux-gnu` + `clang` / `lld` against a minimal Debian bullseye arm64 sysroot (glibc 2.31, SDL 2.0.14 headers) — no root, no Docker:

```sh
rustup target add aarch64-unknown-linux-gnu
RUSTFLAGS="-C target-cpu=cortex-a53" \
  cargo build --release --target aarch64-unknown-linux-gnu -p peak-ffi
scripts/make_sysroot.sh build/sysroot-arm64
cmake -S . -B build-arm64 \
  -DCMAKE_TOOLCHAIN_FILE=cmake/aarch64-clang.cmake \
  -DRMP_SYSROOT="$PWD/build/sysroot-arm64" \
  -DRMP_RUST_LIB="$PWD/target/aarch64-unknown-linux-gnu/release/libpeak_ffi.a" \
  -DRMP_TARGET_A53=ON \
  -DCMAKE_BUILD_TYPE=Release
cmake --build build-arm64 -j
scripts/package.sh build-arm64 dist/ReplicantMiniPeak-aarch64.zip
```

## Architecture

```text
crates/
  peak-core/       ReplicantPeak Rust DSP engine, wavetable bank, presets, firmware gate
  peak-ffi/        C FFI staticlib (lock-free SPSC rings, atomic param shadow, OLED scope)
PeakDist03/        11 bundled Montfrooij community Peak .syx patches
platform/linux/    C99 + SDL2 monochrome OLED front-end (gfx, ui, input, midi_linux, main)
tools/             rmp_test (FFI test suite), rmp_render (headless WAV & benchmark)
package/           PortMaster launcher (ReplicantMiniPeak.sh) and port.json
scripts/           make_sysroot.sh, package.sh, fetch-firmware.sh, usb_midi_gadget.sh
cmake/             aarch64-clang.cmake cross toolchain
assets/            Promotional artwork (Nano Banana) + real 640x480 SDL2 captures
```

## Verification

- `cargo test --workspace`: **49 passed, 0 failed** (`peak-core` DSP, filters, wavetables, `.syx` parser, presets, firmware validation).
- `rmp_test`: **216 passed, 0 failed** (locked silence gate, firmware validation, all 92 parameters, 16-slot mod matrix, MIDI parsing, SPSC rings, finite audio bounds, scope, wavetable preview, user preset storage).
- Native headless render benchmark (`rmp_render`, 8 s stereo @ 48 kHz, 4-voice chord progression on `GLASS PAD` with Dattorro reverb, chorus & delay, Apple M4 single thread):
  - **`1X ECO`**: **29.1× realtime** (0.275 s CPU for 8 s audio)
  - **`2X HQ`**: **17.4× realtime** (0.460 s CPU for 8 s audio)
- All 11 UI states (`PLAY`, `SEQ`, `OSC`, `FLT`, `ENV`, `LFO`, `MOD`, `FX`, `PATCH`, `SETUP`, `LOCKED`) were rendered from the real SDL2 binary at `640×480` via `--tour` and visually verified.

## Credits & Artwork

<p align="center">
  <img src="assets/cover.png" alt="ReplicantMiniPeak PortMaster cover art" width="180">&nbsp;&nbsp;&nbsp;&nbsp;
  <img src="assets/icon.png" alt="ReplicantMiniPeak app icon" width="180">
</p>

- DSP engine from [ReplicantPeak](https://github.com/DanimanX/ReplicantPeak) (MIT).
- Handheld SDL2 input, bitmap font (Terminus, SIL OFL 1.1), and PortMaster toolchain architecture adapted from [ReplicantX0X](https://github.com/DanimanX/ReplicantX0X) (MIT).
- Support the project: [PayPal](https://paypal.me/DanimanX?locale.x=en_US&country.x=CL).

Novation, Peak, and Focusrite are trademarks of their respective owners; this project is neither affiliated with nor endorsed by them.

## License

[MIT](LICENSE) for ReplicantMiniPeak's own code. Downloaded firmware images remain Focusrite/Novation property.
