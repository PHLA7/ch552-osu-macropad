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
- USB-C connector, two mechanical/membrane switches, two simple RGB LEDs
  (not addressable: each colour channel is its own GPIO pin). Only the
  optional v2 LED feature drives them, see below.
- Wiring (determined empirically, see `tools/pin_discovery`):
  - Switch 1 → P3.2 (pin number `32` in ch55xduino's scheme)
  - Switch 2 → P1.4 (pin number `14`)
  - LEDs → two simple RGB LEDs, active-LOW (common-anode: a pin driven
    LOW lights that colour). One GPIO per colour channel:

    | | red | green | blue |
    |---|---|---|---|
    | LED 1 | P1.7 (`17`) | P3.1 (`31`) | P3.0 (`30`) |
    | LED 2 | P1.1 (`11`, SOP-16 pin 9) | P3.3 (`33`) | P3.4 (`34`) |

    Found with `tools/led_pin_discovery` and `tools/led2_red_hunt`.

## Firmware

Built against [ch55xduino](https://github.com/DeqingSun/ch55xduino), an
Arduino-compatible (plain C, not C++) core for CH55x chips, compiled with
[arduino-cli](https://arduino.github.io/arduino-cli/) and SDCC.

- `firmware/osu_macropad/` — the firmware. By default it's the minimal
  version: no LEDs, just the two switches sending held keypresses (`z` for
  switch 1, `x` for switch 2). An optional RGB LED feature can be compiled
  in, see [Optional: RGB LEDs (v2)](#optional-rgb-leds-v2).
- `tools/pin_discovery/` — a small diagnostic sketch used once to figure
  out which GPIO pin each switch is wired to. Flash it, open any text
  field, press each switch, and it types out the pin label (e.g. `P32 `)
  that just went low.
- `tools/led_pin_discovery/` — the same idea for the LEDs, which are
  outputs: works out which pin drives which LED colour and the polarity,
  see [Finding the LED pins](#finding-the-led-pins).

### Building

```sh
arduino-cli core update-index \
  --additional-urls https://raw.githubusercontent.com/DeqingSun/ch55xduino/ch55xduino/package_ch55xduino_mcs51_index.json
arduino-cli core install CH55xDuino:mcs51 \
  --additional-urls https://raw.githubusercontent.com/DeqingSun/ch55xduino/ch55xduino/package_ch55xduino_mcs51_index.json

arduino-cli compile --fqbn "CH55xDuino:mcs51:ch552:usb_settings=user148" \
  firmware/osu_macropad --output-dir firmware/osu_macropad/build
```

That's the minimal build (5208 bytes flash / 113 bytes RAM). It's
byte-for-byte the same image as v1.1. To include the
[RGB LED feature](#optional-rgb-leds-v2), add one build property:

```sh
arduino-cli compile --fqbn "CH55xDuino:mcs51:ch552:usb_settings=user148" \
  --build-property "compiler.cpp.extra_flags=-DENABLE_RGB_LEDS" \
  firmware/osu_macropad --output-dir firmware/osu_macropad/build
```

(7193 bytes flash / 171 bytes RAM.) Notes on the flag, all verified with
ch55xduino 0.0.26:

- It has to be `compiler.cpp.extra_flags`. ch55xduino compiles the `.ino`
  through its "cpp" recipe (it's still SDCC and plain C).
  `compiler.c.extra_flags` on its own does nothing: you get the minimal
  build plus a compiler warning saying so.
- Don't use `build.extra_flags`. The `usb_settings=user148` menu already
  uses it for `-DUSER_USB_RAM=148`, so overriding it hits the sketch's
  `#error`.
- Arduino IDE users (no per-sketch compiler flags): uncomment
  `// #define ENABLE_RGB_LEDS` near the top of
  `firmware/osu_macropad/src/ledControl/ledControl.h` instead.

This produces `osu_macropad.ino.hex`. Convert it to a raw binary
(needed by `chprog`, see below) with Python's `intelhex` package:

```python
from intelhex import IntelHex
ih = IntelHex("firmware/osu_macropad/build/osu_macropad.ino.hex")
ih.tobinfile("firmware/osu_macropad/build/osu_macropad.bin")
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
chprog firmware/osu_macropad/build/osu_macropad.bin
```

## Optional: RGB LEDs (v2)

A compile-time opt-in feature (`ENABLE_RGB_LEDS`, see
[Building](#building)). It lets you pick one static colour and brightness
for both LEDs from the pad itself and keeps it across power cycles. Builds
without the flag don't change at all.

### Using it

Every mode change is the same gesture: **hold both switches together
until the LEDs flash red** (red-off-red-off), then let go.

1. **Enter colour select:** start with both switches released for at
   least half a second, press both at the same time, and hold for
   ~1 second.
2. **Pick a colour:** tap switch 2 (`x`) for the next colour or switch 1
   (`z`) for the previous one. The list wraps around: off, red, green,
   blue, yellow, cyan, magenta, white. The LEDs preview the selection
   live.
3. **Go to brightness select:** hold both for ~0.5 s.
4. **Pick a brightness:** switch 2 is brighter and switch 1 is dimmer,
   through 16 levels (level 0 is the dimmest visible setting; it wraps
   around).
5. **Save:** hold both for ~0.5 s. The setting is written to the chip's
   DataFlash and the pad goes back to normal.

Details:

- **No stray keystrokes while configuring.** When the menu opens, the pad
  releases `z`/`x` on the host and then sends nothing until you've saved
  and let go of both switches. During the 1-second entry hold itself the
  host does see `z`+`x` held down (keypresses are never delayed in
  normal mode, so latency is unchanged). Do this with a non-text window
  focused, e.g. the desktop or osu!'s main menu.
- **Not triggered by gameplay.** Entry needs all of: ≥ 500 ms with both
  switches released beforehand, the two presses landing within 100 ms of
  each other, and both held for 1000 ms without any release. Streams,
  overlapping sliders, and chords during active play don't meet this.
  The one case that can is a deliberate 1 s+ both-keys hold that starts
  after a pause, e.g. holding both keys through a whole spinner. If you
  play like that, raise `LED_MENU_ENTER_HOLD_MS` in `osu_macropad.ino`.
- **Single taps act on release** inside the menu, and a tap doesn't count
  if the other switch was down at any point during it. That way the start
  of a "hold both" never accidentally steps the selection.
- **Bail-out:** if no switch changes for 30 s inside the menu, it exits
  without saving and goes back to the previously saved setting.
  Unplugging does the same, since nothing is written until the final
  save.
- **Flash wear:** DataFlash is rated for ~10k writes per byte. Writes
  only happen on save, and only for bytes whose value changed. Saving the
  same setting again writes nothing.
- **Fresh chip / invalid data:** defaults to white at 50% brightness. The
  stored data has a magic byte and an inverted check copy, so leftovers
  from the stock firmware are ignored.
- **Brightness** is a 16-step software PWM advanced once per main-loop
  pass, so there's no `delay()` and no hardware PWM dependency (the
  CH552 only has 2 hardware PWM channels but up to 6 LED channels).
- **Colour mixing is time-multiplexed.** Each LED's R, G and B dies
  share a single resistor on the common anode, so lighting two at once
  makes the lowest-voltage die (red) hog the current and the others
  barely glow. The firmware lights one channel at a time and relies on
  your eye to blend them. Peak brightness is about a third of the
  maximum, which is fine for status LEDs. `LED_GAIN_R/G/B` in
  `ledControl.h` trim each channel so white looks white.

The timing constants are all `#define`s at the top of the "LED settings
menu" section in `firmware/osu_macropad/osu_macropad.ino`. That section's
comment also explains the gesture detection in more detail.

### Finding the LED pins

The pin → colour mapping and the polarity (common-anode vs
common-cathode) have to be found on the real hardware once. For this
board the results are already filled in (see the table above); this
section is for a different board with the same chip. With `-1`
placeholder pins the LED build compiles with a warning and the LEDs stay
dark.

1. Build and flash `tools/led_pin_discovery` (same `arduino-cli compile`
   command, pointed at that folder; convert and flash with `chprog` as
   above).
2. Open a plain text editor and give it keyboard focus.
3. Press switch 1 to start. The firmware types the label of the pin
   under test on a new line (e.g. `P15 `) and repeats this pattern on
   that pin every 3 s: **one long steady glow**, a pause, then **three
   quick blinks**.
   - Lights on the long glow → that pin is **active-HIGH**
     (common-cathode) → `LED_ACTIVE_HIGH 1`
   - Lights on the three blinks → **active-LOW** (common-anode) →
     `LED_ACTIVE_HIGH 0`
   - Nothing lights → not an LED pin

   Every other candidate pin is left floating (high-impedance, no
   pull-up), so it can't light any LED whichever polarity they turn out
   to have.
4. Type what you saw after the label with your normal keyboard (e.g.
   `LED1 red, 3 blinks`), then press switch 1 for the next pin (switch 2
   goes back one). There are 8 candidate pins (`11`, `15`, `16`, `17`,
   `30`, `31`, `33`, `34`).
5. Fill in `LED1_R_PIN` … `LED2_B_PIN` and `LED_ACTIVE_HIGH` at the top of
   `ledControl.h`. If both LEDs light from the same three pins (wired in
   parallel), fill in only `LED1_*` and leave `LED2_*` at `-1`.

If one LED channel doesn't turn up on any candidate, run
`tools/led2_red_hunt`. It runs by itself, with no switch input. It also
drives the two switch pins (LOW only) and sweeps every pin pair, which
the first tool does not do. On this board it found LED 2's red on `11`.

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

Original code in this repository (the `.ino` sketches and
`firmware/osu_macropad/src/ledControl/`) is released under the MIT
License — see [LICENSE](LICENSE). Vendored files under
`src/userUsbHidKeyboard/` retain their upstream ch55xduino licensing.
