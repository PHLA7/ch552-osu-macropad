#!/usr/bin/env bash
# Wait for a CH552 in programming (bootloader) mode, then flash it.
# Linux and macOS. See INSTALLATION.md for how to enter programming mode.
#
#   ./flash.sh            ask which firmware to flash
#   ./flash.sh plain      osu_macropad.bin      (keys only, no LEDs)
#   ./flash.sh rgb        osu_macropad_rgb.bin  (keys + RGB LED menu)
#   ./flash.sh file.bin   any other firmware image
set -euo pipefail
HERE="$(cd "$(dirname "$0")" && pwd)"

# --- find wchisp: bundled copy from the release zip, else one on PATH ----
case "$(uname -s)-$(uname -m)" in
  Linux-x86_64) plat=linux-x64 ;;
  Linux-aarch64) plat=linux-aarch64 ;;
  Darwin-x86_64) plat=macos-x64 ;;
  Darwin-arm64) plat=macos-arm64 ;;
  *) plat=unknown ;;
esac
WCHISP="$HERE/wchisp/$plat/wchisp"
if [ ! -x "$WCHISP" ]; then
  if [ -f "$WCHISP" ]; then
    chmod +x "$WCHISP"
  elif command -v wchisp >/dev/null 2>&1; then
    WCHISP="$(command -v wchisp)"
  else
    echo "wchisp not found for $(uname -s) $(uname -m)." >&2
    echo "Install it from https://github.com/ch32-rs/wchisp/releases" >&2
    exit 1
  fi
fi
if [ "$(uname -s)" = Darwin ]; then
  # Downloaded binaries are quarantined by Gatekeeper; clear it for ours.
  xattr -d com.apple.quarantine "$WCHISP" 2>/dev/null || true
fi

# --- pick the firmware ---------------------------------------------------
find_bin() {
  for d in "$HERE" "$HERE/../dist"; do
    if [ -f "$d/$1" ]; then echo "$d/$1"; return; fi
  done
  echo "Can't find $1 next to this script." >&2
  exit 1
}
choice="${1:-}"
if [ -z "$choice" ]; then
  echo "Which firmware?"
  echo "  1) Keys only, no LEDs (osu_macropad.bin)"
  echo "  2) Keys + RGB LED menu (osu_macropad_rgb.bin)"
  read -r -p "Enter 1 or 2: " n
  case "$n" in 1) choice=plain ;; 2) choice=rgb ;; *) echo "Cancelled."; exit 1 ;; esac
fi
case "$choice" in
  plain) BIN="$(find_bin osu_macropad.bin)" ;;
  rgb) BIN="$(find_bin osu_macropad_rgb.bin)" ;;
  *) BIN="$choice" ;;
esac
[ -f "$BIN" ] || { echo "No such file: $BIN" >&2; exit 1; }

# --- Linux: USB permission ----------------------------------------------
if [ "$(uname -s)" = Linux ] && [ "$(id -u)" != 0 ] \
   && ! grep -qs '55e0' /etc/udev/rules.d/*.rules /usr/lib/udev/rules.d/*.rules; then
  echo
  echo "Linux needs a udev rule so wchisp can talk to the chip without root."
  read -r -p "Install it now (asks for your sudo password)? [Y/n] " yn
  if [ "${yn:-y}" != n ] && [ "${yn:-y}" != N ]; then
    sudo cp "$HERE/99-wchisp.rules" /etc/udev/rules.d/99-wchisp.rules
    sudo udevadm control --reload-rules
    sudo udevadm trigger
    echo "Installed. If the pad was already plugged in, unplug it first."
  else
    echo "Skipping; flashing will probably fail with a permission error."
  fi
fi

# --- wait for the bootloader, then flash ---------------------------------
echo
echo "Firmware: $BIN"
echo "Now put the pad into programming mode (see INSTALLATION.md)."
echo "Waiting for the CH552 bootloader... (Ctrl+C to cancel)"
# Detect the bootloader WITHOUT talking to it: `wchisp probe` sends a
# command straight away, and one that arrives while the chip is still
# enumerating can hang the bootloader until it's replugged.
bootloader_present() {
  if [ "$(uname -s)" = Darwin ]; then
    # idVendor 0x4348 = 17224 or 0x1a86 = 6790, idProduct 0x55e0 = 21984
    ioreg -p IOUSB -l -w0 | awk '
      /"idProduct" = 21984/ { p = 1 }
      /"idVendor" = (17224|6790)$/ { v = 1 }
      /^[ |]*\+-o / { if (p && v) found = 1; p = 0; v = 0 }
      END { if (p && v) found = 1; exit !found }'
  else
    for d in /sys/bus/usb/devices/*; do
      [ -f "$d/idProduct" ] || continue
      if [ "$(cat "$d/idProduct")" = 55e0 ]; then
        case "$(cat "$d/idVendor")" in 4348|1a86) return 0 ;; esac
      fi
    done
    return 1
  fi
}
attempt=1
while true; do
  until bootloader_present; do
    sleep 0.2
  done
  echo "Bootloader found, flashing..."
  sleep 1  # let it finish enumerating before the first command
  if "$WCHISP" flash "$BIN"; then
    echo
    echo "Done! Unplug the pad and plug it back in normally."
    exit 0
  fi
  echo
  if [ "$attempt" -ge 3 ]; then
    echo "Flashing failed 3 times. See the troubleshooting section of INSTALLATION.md." >&2
    exit 1
  fi
  attempt=$((attempt + 1))
  echo "Flashing failed (the connection probably dropped)."
  echo "Unplug the pad and enter programming mode again; retrying (attempt $attempt of 3)..."
  while bootloader_present; do
    sleep 0.2
  done
done
