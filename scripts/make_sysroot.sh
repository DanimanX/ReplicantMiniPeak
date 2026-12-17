#!/usr/bin/env bash
# Build a minimal Debian bullseye arm64 sysroot (glibc 2.31 + SDL 2.0.14)
# for cross compiling ReplicantMiniPeak with clang/lld. No root, no docker.
#
#   scripts/make_sysroot.sh [DEST]     (default: build/sysroot-arm64)
set -euo pipefail

DEST="${1:-build/sysroot-arm64}"
MIRROR="${DEBIAN_MIRROR:-http://deb.debian.org/debian}"
PKGS="libc6 libc6-dev linux-libc-dev libgcc-10-dev libgcc-s1 libsdl2-dev libsdl2-2.0-0"

mkdir -p "$DEST" "$DEST/.debs"
DEST="$(cd "$DEST" && pwd)"
cd "$DEST/.debs"

if [ ! -f Packages ]; then
  curl -sfL -o Packages.xz "$MIRROR/dists/bullseye/main/binary-arm64/Packages.xz"
  xz -d -f Packages.xz
fi

for p in $PKGS; do
  f=$(awk -v P="$p" '$1=="Package:"{pkg=$2} $1=="Filename:" && pkg==P {print $2; exit}' Packages)
  [ -n "$f" ] || { echo "package $p not found" >&2; exit 1; }
  deb=$(basename "$f")
  [ -f "$deb" ] || curl -sfLO "$MIRROR/$f"
  rm -rf x && mkdir x && (cd x && ar x "../$deb" && tar -xf data.tar.* -C "$DEST")
  rm -rf x
done

# Debian ships absolute symlinks (libpthread.so -> /lib/...): make them
# relative so they resolve inside the sysroot.
find "$DEST" -type l | while read -r l; do
  t=$(readlink "$l")
  case "$t" in
    /*) ln -sfn "$(realpath -m --relative-to="$(dirname "$l")" "$DEST$t")" "$l" ;;
  esac
done
echo "sysroot ready: $DEST"
