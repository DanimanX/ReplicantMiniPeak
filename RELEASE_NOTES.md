# ReplicantMiniPeak v0.1.3

## Improvements & Fixes

- **Sharp text on 720p handhelds (e.g. TrimUI Smart Pro 1280×720):**
  - Added 2× integer prescale + linear downscale (`sharp_tex`) when the display is a non-integer multiple of 480p (such as 1.5× `854×480 → 1280×720`), giving uniform stroke widths without blurry aliasing.
  - Turned OLED scanlines **OFF** by default (still toggleable in `PATCH → SETUP`), and moved scanline rendering to **native output resolution** so it no longer causes moiré or washed-out text when enabled.
  - Increased monochrome OLED contrast (`OLED_TEXT` `0xE0ECF4`, `OLED_MID` `0x8598A3`, `OLED_BRIGHT` `0xFFFFFF`) and snapped 16:9 logical width cleanly to `854×480`.
- **Hardware volume keys support:**
  - Added `BTN_VOLUP` / `BTN_VOLDOWN` / `BTN_MUTE` (`SDLK_VOLUMEUP`, `SDLK_VOLUMEDOWN`, `SDLK_MUTE`, `SDLK_AUDIOMUTE`, with smooth hold auto-repeat) driving a persistent, lock-free master output gain (`sys_gain`) with an OLED `VOLUME: XX%` toast.
  - Added automatic polling of `/tmp/system/set_volume` (`0..20`) so TrimUI / Spruce OS `buttons_watchdog.sh` hardware volume keys adjust output volume immediately even when `hardwareservice` is not running.
