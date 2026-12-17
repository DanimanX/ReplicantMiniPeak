# ReplicantMiniPeak v0.1.2

## Bug Fixes

- **Fixed immediate exit on ARM64 handhelds:** `input_state in` in `main.c` was left uninitialized on the stack; because `input_update()` only sets `st->quit = 1` on `SDL_QUIT` without clearing it, non-zero stack memory caused the main loop to exit immediately on frame 0 after initializing video, firmware, audio, and controller input.
- Reduced UI target frame cap from 60 fps (`16 ms`) to 40 fps (`25 ms`), matching `ReplicantX0X` to leave extra CPU headroom for the audio thread on Cortex-A53/A55 handhelds.
