#!/bin/sh
# ReplicantMiniPeak launcher for Linux handhelds (PortMaster layout, POSIX sh).
# Works with ArkOS / dArkOS, ROCKNIX, muOS, Knulli, AmberELEC, JELOS
# on RK3566 (RG353x, RG503, RGB30, RGB10 Max 3...), H700 (RG34XX, RG35XX) and
# A133P 16:9 devices (TrimUI Smart Pro), plus the Replicant Recompiled Card.
# Without PortMaster it falls back to running the binary directly.

XDG_DATA_HOME=${XDG_DATA_HOME:-$HOME/.local/share}

if [ -d "/opt/system/Tools/PortMaster/" ]; then
  controlfolder="/opt/system/Tools/PortMaster"
elif [ -d "/opt/tools/PortMaster/" ]; then
  controlfolder="/opt/tools/PortMaster"
elif [ -d "$XDG_DATA_HOME/PortMaster/" ]; then
  controlfolder="$XDG_DATA_HOME/PortMaster"
elif [ -f "/mnt/SDCARD/App/PortMaster/control.txt" ]; then
  controlfolder="/mnt/SDCARD/App/PortMaster"
elif [ -f "/mnt/SDCARD/Apps/PortMaster/PortMaster/control.txt" ]; then
  controlfolder="/mnt/SDCARD/Apps/PortMaster/PortMaster"
elif [ -d "${RR_PORTS_DIR:-/ports}" ]; then
  controlfolder="${RR_PORTS_DIR:-/ports}"
else
  controlfolder="/roms/ports/PortMaster"
fi

if [ -f "$controlfolder/control.txt" ]; then
  . "$controlfolder/control.txt"
  [ -f "${controlfolder}/mod_${CFW_NAME}.txt" ] && . "${controlfolder}/mod_${CFW_NAME}.txt"
  get_controls 2>/dev/null
fi

SCRIPT_DIR="$(cd "$(dirname "$0")" && pwd)"
if [ -n "$directory" ] && [ -d "/$directory/ports/replicantminipeak" ]; then
  GAMEDIR="/$directory/ports/replicantminipeak"
else
  GAMEDIR="$SCRIPT_DIR/replicantminipeak"
fi

cd "$GAMEDIR" || exit 1
: > "$GAMEDIR/log.txt"
exec >> "$GAMEDIR/log.txt" 2>&1

[ -n "$sdl_controllerconfig" ] && export SDL_GAMECONTROLLERCONFIG="$sdl_controllerconfig"
export RMP_HOME="$GAMEDIR"
[ -f "$GAMEDIR/width" ] && export RMP_WIDTH="$(cat "$GAMEDIR/width")"

if [ -f "$GAMEDIR/usb_gadget" ]; then
  ${ESUDO:-} "$GAMEDIR/usb_midi_gadget.sh" start
fi

chmod +x "$GAMEDIR/replicantminipeak"
if command -v pm_platform_helper >/dev/null 2>&1; then
  pm_platform_helper "$GAMEDIR/replicantminipeak"
fi

./replicantminipeak --fullscreen --eco

if [ -f "$GAMEDIR/usb_gadget" ]; then
  ${ESUDO:-} "$GAMEDIR/usb_midi_gadget.sh" stop
fi

if command -v pm_finish >/dev/null 2>&1; then
  pm_finish
fi
