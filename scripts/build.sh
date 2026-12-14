#!/usr/bin/env bash
# Build script used both locally and by GitHub Actions.
#
#   scripts/build.sh firmware          -> dist/osu_macropad.{hex,bin}
#                                         dist/osu_macropad_rgb.{hex,bin}
#   scripts/build.sh tool <sketch dir> -> dist/<name>.{hex,bin}
#
# Extra compiler flags for the firmware builds (e.g. custom keys) go in
# FIRMWARE_FLAGS:
#   FIRMWARE_FLAGS="-DSWITCH1_KEYS='a' -DSWITCH2_KEYS=KEY_LEFT_CTRL,'c'" \
#     scripts/build.sh firmware
#
# The first run downloads a pinned arduino-cli and CH55xDuino core into
# .toolchain/ (git-ignored), so builds are reproducible and don't touch
# any global Arduino install. Needs: bash, curl, tar, objcopy (binutils).
set -euo pipefail

ARDUINO_CLI_VERSION=1.6.0
CORE_VERSION=0.0.26
CORE_URL=https://raw.githubusercontent.com/DeqingSun/ch55xduino/ch55xduino/package_ch55xduino_mcs51_index.json
FQBN="CH55xDuino:mcs51:ch552:usb_settings=user148"

ROOT="$(cd "$(dirname "$0")/.." && pwd)"
TC="$ROOT/.toolchain"
DIST="$ROOT/dist"
CLI="$TC/arduino-cli"
CFG="$TC/arduino-cli.yaml"

setup_toolchain() {
  if [ ! -x "$CLI" ]; then
    mkdir -p "$TC"
    case "$(uname -s)-$(uname -m)" in
      Linux-x86_64) plat=Linux_64bit ;;
      Linux-aarch64) plat=Linux_ARM64 ;;
      Darwin-x86_64) plat=macOS_64bit ;;
      Darwin-arm64) plat=macOS_ARM64 ;;
      *) echo "Unsupported host $(uname -s)-$(uname -m)" >&2; exit 1 ;;
    esac
    echo ">> Downloading arduino-cli $ARDUINO_CLI_VERSION ($plat)"
    curl -fsSL "https://github.com/arduino/arduino-cli/releases/download/v${ARDUINO_CLI_VERSION}/arduino-cli_${ARDUINO_CLI_VERSION}_${plat}.tar.gz" \
      | tar xz -C "$TC" arduino-cli
  fi
  if [ ! -f "$CFG" ]; then
    cat > "$CFG" <<EOF
board_manager:
  additional_urls:
    - $CORE_URL
directories:
  data: $TC/data
  downloads: $TC/downloads
  user: $TC/user
EOF
  fi
  if ! "$CLI" --config-file "$CFG" core list 2>/dev/null | grep -q "CH55xDuino:mcs51 *$CORE_VERSION"; then
    echo ">> Installing CH55xDuino core $CORE_VERSION"
    "$CLI" --config-file "$CFG" core update-index
    "$CLI" --config-file "$CFG" core install "CH55xDuino:mcs51@$CORE_VERSION"
  fi
}

# compile <sketch dir> <output name> [extra compiler flags]
compile() {
  local sketch="$1" name="$2" flags="${3:-}"
  local out
  out="$(mktemp -d)"
  local args=(--config-file "$CFG" compile --fqbn "$FQBN" --output-dir "$out" --warnings default)
  if [ -n "$flags" ]; then
    args+=(--build-property "compiler.cpp.extra_flags=$flags")
  fi
  echo ">> Building $name"
  "$CLI" "${args[@]}" "$sketch"
  mkdir -p "$DIST"
  cp "$out/$(basename "$sketch").ino.hex" "$DIST/$name.hex"
  # Raw binary for wchisp/chprog. Gaps (if any) are filled with 0xFF,
  # the erased-flash value.
  objcopy -I ihex -O binary --gap-fill 0xFF "$DIST/$name.hex" "$DIST/$name.bin"
  rm -rf "$out"
  echo "   -> dist/$name.bin ($(wc -c < "$DIST/$name.bin") bytes)"
}

setup_toolchain
case "${1:-}" in
  firmware)
    flags="${FIRMWARE_FLAGS:-}"
    compile "$ROOT/firmware/osu_macropad" osu_macropad "$flags"
    compile "$ROOT/firmware/osu_macropad" osu_macropad_rgb "${flags:+$flags }-DENABLE_RGB_LEDS"
    ;;
  tool)
    [ -n "${2:-}" ] || { echo "usage: $0 tool <sketch dir> [extra flags]" >&2; exit 1; }
    dir="$(cd "$2" && pwd)"
    compile "$dir" "$(basename "$dir")" "${3:-}"
    ;;
  *)
    echo "usage: $0 firmware | tool <sketch dir> [extra flags]" >&2
    exit 1
    ;;
esac
