# ReplicantMiniPeak Controls

ReplicantMiniPeak follows the standard Nintendo-style handheld layout (Anbernic, Powkiddy, TrimUI, Miyoo) and uses the same input layer as **ReplicantX0X**.

## Global Controls

| Button | Keyboard (Desktop) | Action |
|---|---|---|
| `L1` / `R1` | `Q` / `E` | Previous / next page (`PLAY`, `SEQ`, `OSC`, `FLT`, `ENV`, `LFO`, `FX`, `PATCH`) |
| `D-Pad` | Arrow keys | Move cursor / select key or step |
| `START` | `Enter` / `Space` | Toggle sequencer (`SEQ`) or arpeggiator (`PLAY`) |
| `X` (non-PLAY) | `S` / `X` | Hold to audition current note / selected step |
| `MENU` | `Escape` | Save settings and quit |

## Parameter Editing (`OSC`, `FLT`, `ENV`, `LFO`, `FX`, `SETUP`)

| Button | Action |
|---|---|
| `A` + `Left` / `Right` (or `Up` / `Down`) | Coarse adjust selected parameter |
| `Y` + `Left` / `Right` (or `Up` / `Down`) | Fine adjust selected parameter |

## `PLAY` Page (Performance & Arpeggiator)

| Button | Action |
|---|---|
| `Y` | Switch focus between **Keyboard** and **Quick Macros** (`Cutoff`, `Reso`, `Env Amt`, `Reverb Mix`) |
| `Left` / `Right` (Keyboard) | Select note on the 2-octave OLED keyboard (also sets arp root) |
| `A` (Keyboard) | Hold to play selected note |
| `Up` / `Down` (Keyboard) | Adjust arpeggiator tempo (`50..220 BPM`) |
| `L2` / `R2` | Octave down / up (`C1..B6`) |
| `B` | Cycle arpeggiator mode (`UP`, `DOWN`, `UP/DN`, `CHORD`) |
| `X` | Cycle arpeggiator chord (`MIN`, `MAJ`, `MIN7`, `MAJ7`, `SUS2`, `5TH`) |
| `SELECT` | Next preset |
| `Left` / `Right` (Macros) | Edit focused quick macro (hold `L2` for fine) |

## `SEQ` Page (16-Step Sequencer)

4 persistent patterns (`P1..P4`, saved to `sequences.cfg`), each with 16 steps, per-step note (`C1..C7`), gate, accent, tie/legato, and chord voicing (`NOTE`, `MIN`, `MAJ`, `MIN7`, `MAJ7`, `SUS2`, `5TH`).

| Button | Action |
|---|---|
| `Left` / `Right` | Select step `01..16` (or setting in Pattern Settings) |
| `Up` / `Down` | Change selected step pitch (±1 semitone; auto-enables step) |
| `A` + `Up` / `Down` | Change selected step pitch (±1 octave) |
| `A` | Toggle selected step ON / OFF (or trigger `GEN` / `CLR` in settings) |
| `B` | Toggle step **ACCENT** |
| `Y` | Toggle step **TIE / LEGATO** |
| `L2` / `R2` | Cycle step **CHORD** voicing (`NOTE`, `MIN`, `MAJ`, `MIN7`, `MAJ7`, `SUS2`, `5TH`) |
| `X` | Audition selected step |
| `SELECT` | Switch focus between **16-Step Grid** and **Pattern Settings** (`PAT`, `BPM`, `LEN`, `SWG`, `GATE`, `GEN`, `CLR`) |
| `START` | Start / stop sequencer playback |

## `LFO` Page

* Press `SELECT` to switch between **LFO 1–4** and the **16-Slot Modulation Matrix** (`SOURCE 1 × SOURCE 2 → DESTINATION`, `DEPTH`).

## `PATCH` Page

* Press `SELECT` to switch between **Preset Bank** and **Voice & Handheld Setup**.
* In **Preset Bank**: `A` loads, `Y` opens the on-screen name editor to save a user preset, `B` scans `presets/` for Novation Peak single-patch `.syx` files (527 bytes).
* In **Setup**: toggle `1X ECO / 2X HQ`, polyphony cap (`1..16`), audio buffer (`128/256/512/1024`), MIDI channel (`OMNI / 1..16`), and OLED scanlines.

## USB MIDI CC Mapping

Plug any class-compliant USB MIDI controller via USB-C OTG (hot-plugged automatically via `/dev/snd/midiC*D*`):

| Message | Target |
|---|---|
| Note On / Off | Synth voices |
| Pitch Bend | Pitch (uses `Bend Range`) |
| Channel Aftertouch | Mod matrix `Aftertouch` |
| `CC 1` | Mod Wheel |
| `CC 5` | Glide |
| `CC 7` | Master Volume |
| `CC 64` | Sustain pedal (release sends All Notes Off) |
| `CC 71` | Filter Resonance |
| `CC 72` | Amp Release |
| `CC 73` | Amp Attack |
| `CC 74` | Filter Cutoff |
| `CC 91` | Reverb Mix |
| `CC 93` | Chorus Level |
| `CC 120 / 123` | All Sounds / Notes Off |
| Program Change | Load preset by index |
