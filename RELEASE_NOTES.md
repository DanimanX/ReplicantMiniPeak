# ReplicantMiniPeak v0.1.1

## What's New

- **Dedicated `SEQ` Page (16-Step Sequencer):**
  - **4 persistent patterns** (`P1..P4`, saved automatically to `sequences.cfg` on exit and on settings edit), pre-loaded with a driving C-minor synth bassline (`P1`) and a polyphonic chord progression (`P2`).
  - **Per-step editing:** note (`C1..C7`, ±1 semitone or ±1 octave), gate (`ON/OFF`), `ACCENT`, `TIE/LEGATO` (with visual horizontal tie bridges), and optional **chord voicing** (`NOTE`, `MIN`, `MAJ`, `MIN7`, `MAJ7`, `SUS2`, `5TH`).
  - **Pattern & transport controls:** `PAT`, `BPM` (`50..220`), `LEN` (`1..16`), `SWG` (`50..75%`), `GATE` (`20..95%`), `GEN` (musical minor-scale random pattern generator), and `CLR`.
  - **Sample-accurate playback** driven inside the SDL audio callback via the lock-free `arp_ring` event queue, with an updated 8-tab monochrome OLED layout (`PLAY | SEQ | OSC | FLT | ENV | LFO | FX | PATCH`) and live pitch-bar visualization.
- Updated `docs/CONTROLS.md`, `README.md`, and regenerated all 640×480 OLED screenshots and animated tour GIF.
