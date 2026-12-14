#!/usr/bin/env bash
# Wait for a CH552 in programming (bootloader) mode, then flash firmware
# and/or set the keys. Linux and macOS (bash 3.2+). See INSTALLATION.md.
#
#   ./flash.sh                      ask what to do
#   ./flash.sh plain|rgb|keep|FILE  firmware: keys only / RGB LED menu /
#                                   leave the installed firmware / a .bin
#     [--keys SW1 SW2]              store custom keys, e.g. --keys z ctrl+x
#     [--default-keys]              remove stored keys (back to z / x)
#
# Key syntax: keys joined with "+", up to 4 per switch, e.g. "z",
# "ctrl+z", "shift+f1", "space". Run ./flash.sh --help-keys for the list.
set -euo pipefail
HERE="$(cd "$(dirname "$0")" && pwd)"

# --- key names -> codes (same codes as Keyboard_press in the firmware) ----
KEYMAP_ADDR=16   # 0x10, see firmware/osu_macropad/src/keyMap/keyMap.h
KEYMAP_MAGIC=75  # 0x4B
KEYMAP_LEN=12
KEYMAP_MAX=4

key_code() {  # prints the code of one key token, or fails
  local t="$1" l
  if [ "${#t}" = 1 ]; then
    printf '%d' "'$t"
    case "$t" in [[:print:]]) return 0 ;; esac
    return 1
  fi
  l="$(printf '%s' "$t" | tr '[:upper:]' '[:lower:]')"
  case "$l" in
    ctrl|lctrl|control) echo 128 ;; shift|lshift) echo 129 ;;
    alt|lalt|option) echo 130 ;; gui|lgui|win|cmd|command|super|meta) echo 131 ;;
    rctrl) echo 132 ;; rshift) echo 133 ;; ralt|altgr) echo 134 ;; rgui|rwin|rcmd) echo 135 ;;
    up) echo 218 ;; down) echo 217 ;; left) echo 216 ;; right) echo 215 ;;
    backspace) echo 178 ;; tab) echo 179 ;; enter|return) echo 176 ;; esc|escape) echo 177 ;;
    insert|ins) echo 209 ;; delete|del) echo 212 ;; pageup|pgup) echo 211 ;; pagedown|pgdn) echo 214 ;;
    home) echo 210 ;; end) echo 213 ;; capslock) echo 193 ;;
    space) echo 32 ;; plus) echo 43 ;;
    f[1-9]|f1[0-2]) echo $((193 + ${l#f})) ;;      # F1 0xC2 .. F12 0xCD
    f1[3-9]|f2[0-4]) echo $((240 + ${l#f} - 13)) ;; # F13 0xF0 .. F24 0xFB
    *) return 1 ;;
  esac
}

help_keys() {
  cat <<'EOF'
Keys for one switch: one key, or up to 4 joined with "+" (modifiers first).
  letters, digits, symbols   a  z  1  /  ;  ...  (uppercase adds Shift)
  modifiers                  ctrl shift alt gui(win/cmd)  rctrl rshift ralt rgui
  special                    space enter esc tab backspace delete insert
                             home end pageup pagedown up down left right
                             capslock f1 ... f24  plus (the + key)
Examples: z    x    ctrl+z    shift+tab    space
EOF
}

# parse_keys "ctrl+z" -> sets PARSED to "128 122", or fails with a message
parse_keys() {
  local spec="$1" tok code n=0 IFS='+'
  PARSED=""
  [ -n "$spec" ] || { echo "No key given." >&2; return 1; }
  case "$spec" in +*|*+|*++*) echo "Bad key combo \"$spec\" (use \"plus\" for the + key)." >&2; return 1 ;; esac
  set -f  # no globbing of tokens like "*"
  for tok in $spec; do
    if ! code="$(key_code "$tok")"; then
      echo "Unknown key \"$tok\". Run ./flash.sh --help-keys for the list." >&2
      return 1
    fi
    n=$((n + 1))
    PARSED="$PARSED $code"
  done
  set +f
  [ "$n" -le "$KEYMAP_MAX" ] || { echo "\"$spec\": at most $KEYMAP_MAX keys per switch." >&2; return 1; }
  PARSED="${PARSED# }"
}

# --- arguments ---------------------------------------------------------------
FIRMWARE=""
KEYS_ACTION=""  # "", custom, default
SW1_SPEC=""; SW2_SPEC=""
while [ $# -gt 0 ]; do
  case "$1" in
    --help-keys) help_keys; exit 0 ;;
    --keys) [ $# -ge 3 ] || { echo "--keys needs two arguments" >&2; exit 1; }
            KEYS_ACTION=custom; SW1_SPEC="$2"; SW2_SPEC="$3"; shift 3 ;;
    --default-keys) KEYS_ACTION=default; shift ;;
    -*) echo "Unknown option $1" >&2; exit 1 ;;
    *) FIRMWARE="$1"; shift ;;
  esac
done
INTERACTIVE=0
[ -n "$FIRMWARE" ] || INTERACTIVE=1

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
if [ "$INTERACTIVE" = 1 ]; then
  echo "Which firmware?"
  echo "  1) Keys only, no LEDs (osu_macropad.bin)"
  echo "  2) Keys + RGB LED menu (osu_macropad_rgb.bin)"
  echo "  3) Keep the installed firmware (only change the keys)"
  read -r -p "Enter 1, 2 or 3: " n
  case "$n" in 1) FIRMWARE=plain ;; 2) FIRMWARE=rgb ;; 3) FIRMWARE=keep ;; *) echo "Cancelled."; exit 1 ;; esac
fi
BIN=""
case "$FIRMWARE" in
  plain) BIN="$(find_bin osu_macropad.bin)" ;;
  rgb) BIN="$(find_bin osu_macropad_rgb.bin)" ;;
  keep) ;;
  *) BIN="$FIRMWARE"; [ -f "$BIN" ] || { echo "No such file: $BIN" >&2; exit 1; } ;;
esac

# --- pick the keys -----------------------------------------------------------
if [ "$INTERACTIVE" = 1 ]; then
  echo
  echo "Keys (needs firmware v1.2.0 or newer):"
  echo "  Enter) leave the keys as they are"
  echo "  c)     set custom keys"
  echo "  d)     back to the defaults (z / x)"
  read -r -p "Choice: " k
  case "$k" in
    "") ;;
    c|C)
      help_keys
      while true; do
        read -r -p "Switch 1 keys: " SW1_SPEC
        parse_keys "$SW1_SPEC" && break
      done
      while true; do
        read -r -p "Switch 2 keys: " SW2_SPEC
        parse_keys "$SW2_SPEC" && break
      done
      KEYS_ACTION=custom ;;
    d|D) KEYS_ACTION=default ;;
    *) echo "Cancelled."; exit 1 ;;
  esac
fi
if [ "$KEYS_ACTION" = custom ]; then
  parse_keys "$SW1_SPEC" || exit 1; SW1_CODES="$PARSED"
  parse_keys "$SW2_SPEC" || exit 1; SW2_CODES="$PARSED"
fi
if [ -z "$BIN" ] && [ -z "$KEYS_ACTION" ]; then
  echo "Nothing to do."
  exit 0
fi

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

# --- DataFlash key record ------------------------------------------------
TMP="$(mktemp -d)"
trap 'rm -rf "$TMP"' EXIT

put_byte() {  # put_byte FILE OFFSET VALUE
  printf "\\$(printf '%03o' "$3")" | dd of="$1" bs=1 seek="$2" conv=notrunc 2>/dev/null
}

# Builds $TMP/new.bin from $TMP/old.bin: same 128 bytes (LED settings
# kept), key record replaced (custom) or erased to 0xFF (default).
make_record() {
  cp "$TMP/old.bin" "$TMP/new.bin"
  local i
  if [ "$KEYS_ACTION" = default ]; then
    for i in $(seq 0 $((KEYMAP_LEN - 1))); do put_byte "$TMP/new.bin" $((KEYMAP_ADDR + i)) 255; done
    return
  fi
  local rec=() c
  rec[0]=$KEYMAP_MAGIC
  set -- $SW1_CODES; rec[1]=$#
  set -- $SW2_CODES; rec[2]=$#
  for i in $(seq 3 10); do rec[$i]=0; done
  i=3; for c in $SW1_CODES; do rec[$i]=$c; i=$((i + 1)); done
  i=7; for c in $SW2_CODES; do rec[$i]=$c; i=$((i + 1)); done
  local sum=0
  for i in $(seq 0 10); do sum=$(((sum + rec[i]) & 255)); done
  rec[11]=$(((~sum) & 255))
  for i in $(seq 0 11); do put_byte "$TMP/new.bin" $((KEYMAP_ADDR + i)) "${rec[$i]}"; done
}

write_keys() {
  "$WCHISP" eeprom dump "$TMP/old.bin" >/dev/null || return 1
  [ "$(wc -c < "$TMP/old.bin")" -eq 128 ] || { echo "Unexpected DataFlash size." >&2; return 1; }
  make_record
  "$WCHISP" eeprom write "$TMP/new.bin" >/dev/null || return 1
  "$WCHISP" eeprom dump "$TMP/check.bin" >/dev/null || return 1
  cmp -s "$TMP/new.bin" "$TMP/check.bin" || { echo "Key record verify failed." >&2; return 1; }
  if [ "$KEYS_ACTION" = custom ]; then
    echo "Keys stored: switch 1 = $SW1_SPEC, switch 2 = $SW2_SPEC"
  else
    echo "Stored keys removed: the firmware's own keys (z / x) apply."
  fi
}

# --- wait for the bootloader, then flash ---------------------------------
echo
[ -n "$BIN" ] && echo "Firmware: $BIN"
[ "$KEYS_ACTION" = custom ] && echo "Keys: switch 1 = $SW1_SPEC, switch 2 = $SW2_SPEC"
[ "$KEYS_ACTION" = default ] && echo "Keys: back to the firmware's defaults"
echo "Now put the pad into programming mode: hold switch 1 while plugging it in"
echo "(firmware v1.2.0+), or use the resistor (see INSTALLATION.md)."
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
# Keys first: flashing ends with a reset, which ends the session.
do_all() {
  if [ -n "$KEYS_ACTION" ]; then write_keys || return 1; fi
  if [ -n "$BIN" ]; then "$WCHISP" flash "$BIN" || return 1; fi
}
attempt=1
while true; do
  until bootloader_present; do
    sleep 0.2
  done
  echo "Bootloader found, working..."
  sleep 1  # let it finish enumerating before the first command
  if do_all; then
    echo
    echo "Done! Unplug the pad and plug it back in normally."
    exit 0
  fi
  echo
  if [ "$attempt" -ge 3 ]; then
    echo "Failed 3 times. See the troubleshooting section of INSTALLATION.md." >&2
    exit 1
  fi
  attempt=$((attempt + 1))
  echo "That failed (the connection probably dropped)."
  echo "Unplug the pad and enter programming mode again; retrying (attempt $attempt of 3)..."
  while bootloader_present; do
    sleep 0.2
  done
done
