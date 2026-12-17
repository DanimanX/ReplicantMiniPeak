#!/bin/sh
# ReplicantMiniPeak - turn the handheld into a USB MIDI device (Linux f_midi
# gadget over configfs) so a PC / DAW / iPad sees "ReplicantMiniPeak" as a MIDI
# port. The gadget side appears locally as /dev/snd/midiC*D*, which
# ReplicantMiniPeak picks up automatically (clock in/out, notes in/out).
#
#   usb_midi_gadget.sh start | stop | status
#
# Requirements: root, kernel with CONFIG_USB_CONFIGFS_F_MIDI (most RK3566
# and H700 firmwares have it), USB-C port in peripheral/OTG mode.
# For USB *host* mode (plugging a MIDI keyboard into the console) nothing is
# needed: class-compliant devices work out of the box.

G=/sys/kernel/config/usb_gadget/replicantminipeak

start() {
  modprobe libcomposite 2>/dev/null
  modprobe usb_f_midi 2>/dev/null
  mountpoint -q /sys/kernel/config || mount -t configfs none /sys/kernel/config
  [ -d "$G" ] && { echo "gadget already configured"; return 0; }

  UDC=$(ls /sys/class/udc 2>/dev/null | head -n1)
  [ -n "$UDC" ] || { echo "no USB device controller (UDC) found"; return 1; }

  # Many firmwares keep the port in host mode: try to switch the role.
  for r in /sys/class/usb_role/*/role; do
    [ -w "$r" ] && echo device > "$r" 2>/dev/null
  done

  mkdir -p "$G" || return 1
  echo 0x1d6b > "$G/idVendor"     # Linux Foundation
  echo 0x0104 > "$G/idProduct"    # Multifunction Composite Gadget
  echo 0x0100 > "$G/bcdDevice"
  echo 0x0200 > "$G/bcdUSB"
  mkdir -p "$G/strings/0x409"
  echo "DanimanX"      > "$G/strings/0x409/manufacturer"
  echo "ReplicantMiniPeak"  > "$G/strings/0x409/product"
  echo "RX0X0001"      > "$G/strings/0x409/serialnumber"

  mkdir -p "$G/functions/midi.usb0"
  echo "ReplicantMiniPeak"  > "$G/functions/midi.usb0/id"
  echo 1 > "$G/functions/midi.usb0/in_ports"
  echo 1 > "$G/functions/midi.usb0/out_ports"

  mkdir -p "$G/configs/c.1/strings/0x409"
  echo "MIDI" > "$G/configs/c.1/strings/0x409/configuration"
  echo 120 > "$G/configs/c.1/MaxPower"
  ln -s "$G/functions/midi.usb0" "$G/configs/c.1/"

  echo "$UDC" > "$G/UDC" || { echo "could not bind to $UDC (is the port in host mode?)"; return 1; }
  echo "USB MIDI gadget active on $UDC"
}

stop() {
  [ -d "$G" ] || return 0
  echo "" > "$G/UDC" 2>/dev/null
  rm -f "$G/configs/c.1/midi.usb0"
  rmdir "$G/configs/c.1/strings/0x409" "$G/configs/c.1" 2>/dev/null
  rmdir "$G/functions/midi.usb0" 2>/dev/null
  rmdir "$G/strings/0x409" "$G" 2>/dev/null
  for r in /sys/class/usb_role/*/role; do
    [ -w "$r" ] && echo host > "$r" 2>/dev/null
  done
  echo "USB MIDI gadget removed"
}

case "$1" in
  start) start ;;
  stop) stop ;;
  status) [ -d "$G" ] && cat "$G/UDC" || echo "inactive"; ls /dev/snd/midi* 2>/dev/null ;;
  *) echo "usage: $0 start|stop|status"; exit 1 ;;
esac
