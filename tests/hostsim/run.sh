#!/usr/bin/env bash
# Host-side simulation tests: compile the REAL firmware sketch and LED driver
# with gcc against a tiny fake Arduino/CH552 layer, then check menu, LED and
# settings behaviour. No hardware needed. Exit code != 0 on any failure.
set -euo pipefail
cd "$(dirname "$0")"
FW=../../firmware/osu_macropad
OUT=$(mktemp -d)
trap 'rm -rf "$OUT"' EXIT
fail=0
for t in sim_led sim_fuzz sim_persist sim_keys; do
  gcc -O2 -w -DENABLE_RGB_LEDS -DUSER_USB_RAM=148 -Iinc -I"$FW" -I"$FW/src/ledControl" "$t.c" -o "$OUT/$t" -lm
  echo "== $t"
  if ! "$OUT/$t" > "$OUT/$t.log" 2>&1; then
    echo "   exited with error"; fail=1
  fi
  tail -n 1 "$OUT/$t.log"
  if ! tail -n 1 "$OUT/$t.log" | grep -Eq '(: 0 failures|failures=0)$'; then
    grep FAIL "$OUT/$t.log" | head -20 || true
    fail=1
  fi
done
exit $fail
