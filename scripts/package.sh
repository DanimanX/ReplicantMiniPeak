#!/usr/bin/env bash
# Assemble the handheld package (PortMaster layout) from an aarch64 build.
#   scripts/package.sh BUILD_DIR OUT_ZIP
set -euo pipefail
BUILD="${1:-build-arm64}"
OUT="${2:-dist/ReplicantMiniPeak-aarch64.zip}"
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
STAGE="$(mktemp -d)"

mkdir -p "$STAGE/replicantminipeak/firmware" \
         "$STAGE/replicantminipeak/presets" \
         "$STAGE/replicantminipeak/docs"
cp "$ROOT/package/ReplicantMiniPeak.sh" "$STAGE/"
cp "$BUILD/replicantminipeak" "$STAGE/replicantminipeak/"
cp "$ROOT/scripts/usb_midi_gadget.sh" "$STAGE/replicantminipeak/"
cp "$ROOT/scripts/fetch-firmware.sh" "$STAGE/replicantminipeak/"
cp "$ROOT/package/port.json" "$STAGE/replicantminipeak/"
cp "$ROOT/assets/cover.png" "$STAGE/replicantminipeak/cover.png"
cp "$ROOT/assets/icon.png" "$STAGE/replicantminipeak/icon.png"
[ -f "$ROOT/assets/screenshot-play.png" ] && cp "$ROOT/assets/screenshot-play.png" "$STAGE/replicantminipeak/screenshot.png"
cp "$ROOT/README.md" "$ROOT/LICENSE" "$STAGE/replicantminipeak/"
cp "$ROOT/docs/"*.md "$STAGE/replicantminipeak/docs/"
chmod +x "$STAGE/ReplicantMiniPeak.sh" \
         "$STAGE/replicantminipeak/replicantminipeak" \
         "$STAGE/replicantminipeak/usb_midi_gadget.sh" \
         "$STAGE/replicantminipeak/fetch-firmware.sh"
command -v llvm-strip >/dev/null && llvm-strip "$STAGE/replicantminipeak/replicantminipeak" || true

mkdir -p "$(dirname "$OUT")"
OUT_ABS="$(cd "$(dirname "$OUT")" && pwd)/$(basename "$OUT")"
rm -f "$OUT_ABS"
(cd "$STAGE" && zip -qr "$OUT_ABS" .)
rm -rf "$STAGE"
echo "package: $OUT_ABS"
