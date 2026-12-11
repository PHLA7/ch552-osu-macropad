# ch552-osu-macropad

Custom open-source replacement firmware for a cheap, unbranded 2-key USB
macropad built around a WCH CH552G microcontroller, written to avoid
relying on the original (unknown-provenance, possibly unsafe) stock
firmware.

Primary use case: a dedicated 2-key input device for rhythm games such as
[osu!](https://osu.ppy.sh/), where simple, predictable, low-latency
keyboard-HID behavior matters more than extra features.

## Hardware

- MCU: WCH CH552G (8051-core, 16 KB flash, ~876 B usable XRAM), SOP-16
  package
- USB-C connector, two mechanical/membrane switches, two addressable RGB
  LEDs (unused by this firmware so far)
- Wiring (determined empirically, see `tools/pin_discovery`):
  - Switch 1 → P3.2 (pin number `32` in ch55xduino's scheme)
  - Switch 2 → P1.4 (pin number `14`)

## Firmware

Built against [ch55xduino](https://github.com/DeqingSun/ch55xduino), an
Arduino-compatible (plain C, not C++) core for CH55x chips, compiled with
[arduino-cli](https://arduino.github.io/arduino-cli/) and SDCC.

- `firmware/osu_macropad_v1/` — minimal version: no LEDs, just the two
  switches sending held keypresses (`z` for switch 1, `x` for switch 2).
- `tools/pin_discovery/` — a small diagnostic sketch used once to figure
  out which GPIO pin each switch is wired to. Flash it, open any text
  field, press each switch, and it types out the pin label (e.g. `P32 `)
  that just went low.

### Building

```sh
arduino-cli core update-index \
  --additional-urls https://raw.githubusercontent.com/DeqingSun/ch55xduino/ch55xduino/package_ch55xduino_mcs51_index.json
arduino-cli core install CH55xDuino:mcs51 \
  --additional-urls https://raw.githubusercontent.com/DeqingSun/ch55xduino/ch55xduino/package_ch55xduino_mcs51_index.json

arduino-cli compile --fqbn "CH55xDuino:mcs51:ch552:usb_settings=user148" \
  firmware/osu_macropad_v1 --output-dir firmware/osu_macropad_v1/build
```

This produces `osu_macropad_v1.ino.hex`. Convert it to a raw binary
(needed by `chprog`, see below) with Python's `intelhex` package:

```python
from intelhex import IntelHex
ih = IntelHex("firmware/osu_macropad_v1/build/osu_macropad_v1.ino.hex")
ih.tobinfile("firmware/osu_macropad_v1/build/osu_macropad_v1.bin")
```

### Flashing

The CH552 has a USB ROM bootloader, so no external programmer is needed —
just a way to tell the chip to boot into it instead of running the
currently-flashed firmware. On this particular board (no dedicated BOOT
button), that's done by briefly pulling D+ high through a ~4.7–10 kΩ
resistor to VCC while plugging in the USB cable.

Flash with [`chprog`](https://pypi.org/project/chprog/) (actively
maintained, supports many WCH chips including this board's bootloader
version 2.50):

```sh
pip install chprog
chprog firmware/osu_macropad_v1/build/osu_macropad_v1.bin
```

## Notes on the original stock firmware

This project does not include or depend on the macropad's original
firmware. An attempt was made to recover/dump it via a known community
technique (brute-forcing the bootloader's VERIFY command as a read
oracle), but that technique's behavior on this chip's bootloader version
(2.50) turned out to be inconsistent in a way that could not be fully
explained as a safe, pure read-only operation — so it was abandoned in
favor of writing this clean-room replacement instead.

## Acknowledgements

- [ch55xduino](https://github.com/DeqingSun/ch55xduino) by Deqing Sun —
  the Arduino-compatible core and USB HID keyboard library this firmware
  is built on; the vendored files under `src/userUsbHidKeyboard/` in each
  sketch originate from that project. See its repository for licensing.
- [chprog](https://pypi.org/project/chprog/) by wagiminator — the
  flashing tool used to write firmware to the chip over its USB
  bootloader.

## License

Original code in this repository (the two `.ino` sketches) is released
under the MIT License — see [LICENSE](LICENSE). Vendored files under
`src/userUsbHidKeyboard/` retain their upstream ch55xduino licensing.
