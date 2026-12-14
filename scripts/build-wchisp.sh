#!/usr/bin/env bash
# Build the wchisp flashing tool bundled in the release zip: upstream
# wchisp v0.3.0 plus flasher/wchisp-ch552-eeprom.patch, which lets
# DataFlash (key settings) writes work on the CH552 (ch32-rs/wchisp#95).
#
#   scripts/build-wchisp.sh <platform> [rust target]
#     platform: linux-x64 | linux-aarch64 | macos-x64 | macos-arm64 | windows-x64
#   -> dist/wchisp/<platform>/wchisp[.exe]
#
# Used by GitHub Actions on one runner per platform; also works locally for
# the host platform. Needs: bash, curl, tar, patch, a Rust toolchain.
set -euo pipefail

WCHISP_VERSION=v0.3.0
WCHISP_REPO=https://github.com/ch32-rs/wchisp

PLAT="${1:?usage: $0 <platform> [rust target]}"
TARGET="${2:-}"
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
CACHE="$ROOT/.toolchain/wchisp-$WCHISP_VERSION"
OUT="$ROOT/dist/wchisp/$PLAT"
WORK="$(mktemp -d)"
trap 'rm -rf "$WORK"' EXIT

mkdir -p "$CACHE" "$OUT"
[ -f "$CACHE/source.tar.gz" ] || curl -fsSL -o "$CACHE/source.tar.gz" \
  "$WCHISP_REPO/archive/refs/tags/$WCHISP_VERSION.tar.gz"
tar xzf "$CACHE/source.tar.gz" -C "$WORK"
SRC="$(echo "$WORK"/wchisp-*)"
patch -d "$SRC" -p1 < "$ROOT/flasher/wchisp-ch552-eeprom.patch"

args=(build --release --locked --manifest-path "$SRC/Cargo.toml")
[ -n "$TARGET" ] && args+=(--target "$TARGET")
case "$PLAT" in
  # Static C runtime: no Visual C++ Redistributable needed on Windows.
  windows-*) export RUSTFLAGS="${RUSTFLAGS:-} -C target-feature=+crt-static" ;;
  # Link libusb statically (a Homebrew libusb, or the bundled copy when
  # there is none), so users don't need Homebrew.
  macos-*) export LIBUSB_STATIC=1 ;;
esac
cargo "${args[@]}"

exe=wchisp
case "$PLAT" in windows-*) exe=wchisp.exe ;; esac
cp "$SRC/target/${TARGET:+$TARGET/}release/$exe" "$OUT/$exe"
echo "-> dist/wchisp/$PLAT/$exe"
