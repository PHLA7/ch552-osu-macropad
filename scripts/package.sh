#!/usr/bin/env bash
# Assemble the release zip from dist/ (run scripts/build.sh firmware first).
#
#   scripts/package.sh v1.1.0  -> dist/ch552-osu-macropad-v1.1.0.zip
#                                 dist/wchisp-<ver>-source.tar.gz
#
# The zip bundles wchisp (GPL-2.0, https://github.com/ch32-rs/wchisp) for
# Linux, macOS and Windows. Its licence travels inside the zip, and its
# exact source is published next to the zip as a separate release asset.
# Needs: bash, curl, tar, unzip, zip.
set -euo pipefail

WCHISP_VERSION=v0.3.0
WCHISP_REPO=https://github.com/ch32-rs/wchisp

VERSION="${1:?usage: $0 <version, e.g. v1.1.0>}"
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
DIST="$ROOT/dist"
CACHE="$ROOT/.toolchain/wchisp-$WCHISP_VERSION"
NAME="ch552-osu-macropad-$VERSION"
STAGE="$(mktemp -d)"
trap 'rm -rf "$STAGE"' EXIT
PKG="$STAGE/$NAME"

for f in osu_macropad.bin osu_macropad_rgb.bin; do
  [ -f "$DIST/$f" ] || { echo "dist/$f missing: run scripts/build.sh firmware" >&2; exit 1; }
done

# --- fetch wchisp once ----------------------------------------------------
mkdir -p "$CACHE"
fetch() {
  [ -f "$CACHE/$1" ] || curl -fsSL -o "$CACHE/$1" "$WCHISP_REPO/releases/download/$WCHISP_VERSION/$1"
}
for p in linux-x64 linux-aarch64 macos-x64 macos-arm64; do
  fetch "wchisp-$WCHISP_VERSION-$p.tar.gz"
done
fetch "wchisp-$WCHISP_VERSION-win-x64.zip"
[ -f "$CACHE/source.tar.gz" ] || curl -fsSL -o "$CACHE/source.tar.gz" \
  "$WCHISP_REPO/archive/refs/tags/$WCHISP_VERSION.tar.gz"
[ -f "$CACHE/LICENSE" ] || curl -fsSL -o "$CACHE/LICENSE" \
  "https://raw.githubusercontent.com/ch32-rs/wchisp/$WCHISP_VERSION/LICENSE"

# --- stage ----------------------------------------------------------------
mkdir -p "$PKG/wchisp"
cp "$DIST/osu_macropad.bin" "$DIST/osu_macropad_rgb.bin" "$PKG/"
cp "$ROOT/flasher/flash.sh" "$ROOT/flasher/flash-macos.command" \
   "$ROOT/flasher/flash-windows.bat" "$ROOT/flasher/99-wchisp.rules" "$PKG/"
for p in linux-x64 linux-aarch64 macos-x64 macos-arm64; do
  mkdir -p "$PKG/wchisp/$p"
  tar xzf "$CACHE/wchisp-$WCHISP_VERSION-$p.tar.gz" -C "$STAGE"
  cp "$STAGE/wchisp-$p/wchisp" "$PKG/wchisp/$p/wchisp"
  chmod +x "$PKG/wchisp/$p/wchisp"
done
mkdir -p "$PKG/wchisp/windows-x64"
unzip -oq "$CACHE/wchisp-$WCHISP_VERSION-win-x64.zip" -d "$STAGE/win"
cp "$STAGE/win/wchisp-win-x64/wchisp.exe" "$PKG/wchisp/windows-x64/"
cp "$CACHE/LICENSE" "$PKG/wchisp/LICENSE"
cat > "$PKG/wchisp/SOURCE.txt" <<EOF
The wchisp programs in this folder are unmodified $WCHISP_VERSION release
binaries of wchisp by the ch32-rs team, licensed under the GNU GPL v2
(see LICENSE in this folder).

Source code for exactly this version:
  - wchisp-$WCHISP_VERSION-source.tar.gz, attached to the same GitHub
    release as this zip
  - $WCHISP_REPO/tree/$WCHISP_VERSION
EOF

cat > "$PKG/README.txt" <<EOF
ch552-osu-macropad $VERSION
https://github.com/PHLA7/ch552-osu-macropad

Step-by-step instructions (with video):
https://github.com/PHLA7/ch552-osu-macropad/blob/$VERSION/INSTALLATION.md

Firmware (pick one):
  osu_macropad.bin       keys only (z / x), no LEDs
  osu_macropad_rgb.bin   keys + RGB LED colour/brightness/effect menu

Flash it:
  Windows  flash-windows.bat     (untested: volunteers welcome)
  macOS    flash-macos.command   (untested: volunteers welcome)
  Linux    ./flash.sh

Firmware: MIT licence. wchisp: GPL-2.0, see wchisp/SOURCE.txt.
EOF

# --- zip --------------------------------------------------------------------
rm -f "$DIST/$NAME.zip"
(cd "$STAGE" && zip -qr -X "$DIST/$NAME.zip" "$NAME")
cp "$CACHE/source.tar.gz" "$DIST/wchisp-$WCHISP_VERSION-source.tar.gz"
echo "-> dist/$NAME.zip ($(du -h "$DIST/$NAME.zip" | cut -f1))"
echo "-> dist/wchisp-$WCHISP_VERSION-source.tar.gz"
