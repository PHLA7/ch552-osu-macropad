#!/usr/bin/env bash
# Assemble the release zip from dist/. Run first:
#   scripts/build.sh firmware
#   scripts/build-wchisp.sh <platform>   (CI does all five platforms)
#
#   scripts/package.sh v1.2.0  -> dist/ch552-osu-macropad-v1.2.0.zip
#                                 dist/wchisp-<ver>-source.tar.gz
#
# The zip bundles wchisp (GPL-2.0, https://github.com/ch32-rs/wchisp),
# built from upstream source plus flasher/wchisp-ch552-eeprom.patch.
# Its licence, the patch and a notice travel inside the zip; the upstream
# source is published next to the zip as a separate release asset.
# Set ALLOW_MISSING_WCHISP=1 to package locally without all platforms.
# Needs: bash, curl, tar, zip.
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

# --- wchisp source and licence ----------------------------------------------
mkdir -p "$CACHE"
[ -f "$CACHE/source.tar.gz" ] || curl -fsSL -o "$CACHE/source.tar.gz" \
  "$WCHISP_REPO/archive/refs/tags/$WCHISP_VERSION.tar.gz"
[ -f "$CACHE/LICENSE" ] || curl -fsSL -o "$CACHE/LICENSE" \
  "https://raw.githubusercontent.com/ch32-rs/wchisp/$WCHISP_VERSION/LICENSE"

# --- stage ----------------------------------------------------------------
mkdir -p "$PKG/wchisp"
cp "$DIST/osu_macropad.bin" "$DIST/osu_macropad_rgb.bin" "$PKG/"
cp "$ROOT/flasher/flash.sh" "$ROOT/flasher/flash-macos.command" \
   "$ROOT/flasher/flash-windows.bat" "$ROOT/flasher/flash-windows.ps1" \
   "$ROOT/flasher/99-wchisp.rules" "$PKG/"
for p in linux-x64 linux-aarch64 macos-x64 macos-arm64 windows-x64; do
  exe=wchisp; [ "$p" = windows-x64 ] && exe=wchisp.exe
  if [ -f "$DIST/wchisp/$p/$exe" ]; then
    mkdir -p "$PKG/wchisp/$p"
    cp "$DIST/wchisp/$p/$exe" "$PKG/wchisp/$p/$exe"
    chmod +x "$PKG/wchisp/$p/$exe"
  elif [ "${ALLOW_MISSING_WCHISP:-0}" = 1 ]; then
    echo "warning: no wchisp for $p (ALLOW_MISSING_WCHISP=1)" >&2
  else
    echo "dist/wchisp/$p/$exe missing: run scripts/build-wchisp.sh $p" >&2
    exit 1
  fi
done
cp "$ROOT/flasher/wchisp-ch552-eeprom.patch" "$PKG/wchisp/"
cp "$CACHE/LICENSE" "$PKG/wchisp/LICENSE"
cat > "$PKG/wchisp/SOURCE.txt" <<EOF
The wchisp programs in this folder are MODIFIED builds of wchisp
$WCHISP_VERSION by the ch32-rs team, licensed under the GNU GPL v2 (see
LICENSE in this folder).

Changes, in wchisp-ch552-eeprom.patch (in this folder), so writing the
key settings to the CH552's DataFlash works (upstream ch32-rs/wchisp#95):
  - the DataFlash write reply timeout is raised from 5 ms to 200 ms
  - \`eeprom write\` no longer sends the empty code-flash program command
    at the end, which the CH552 bootloader answers with a mismatched reply
  - \`--version\` reports ${WCHISP_VERSION#v}+ch552-eeprom-fix
Modified by the ch552-osu-macropad project, $(date -u +%Y-%m-%d).

Source code:
  - wchisp-$WCHISP_VERSION-source.tar.gz, attached to the same GitHub
    release as this zip, plus the patch above
  - $WCHISP_REPO/tree/$WCHISP_VERSION
  - build script: scripts/build-wchisp.sh in
    https://github.com/PHLA7/ch552-osu-macropad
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

The flasher can also set which keys each switch sends (v1.2.0+), e.g.
"ctrl+z", without changing the firmware. Linux/macOS: ./flash.sh --help-keys

Firmware: MIT licence. wchisp (modified): GPL-2.0, see wchisp/SOURCE.txt.
EOF

# --- zip --------------------------------------------------------------------
rm -f "$DIST/$NAME.zip"
(cd "$STAGE" && zip -qr -X "$DIST/$NAME.zip" "$NAME")
cp "$CACHE/source.tar.gz" "$DIST/wchisp-$WCHISP_VERSION-source.tar.gz"
echo "-> dist/$NAME.zip ($(du -h "$DIST/$NAME.zip" | cut -f1))"
echo "-> dist/wchisp-$WCHISP_VERSION-source.tar.gz"
