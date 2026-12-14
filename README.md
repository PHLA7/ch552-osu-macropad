# ch552-osu-macropad

> [!NOTE]
> **AI disclosure:** this firmware, its tools and documentation were
> written with substantial help from an AI coding assistant. The
> maintainer directed the work, reviewed it, and tested
> every release on real hardware. It is a hobby project provided as-is,
> without warranty (see [LICENSE](LICENSE)). Read the code and flash at
> your own risk.

Open-source replacement firmware for a cheap, unbranded 2-key USB
macropad built around a WCH CH552G microcontroller, written from scratch
to avoid relying on the original (unknown-provenance, possibly unsafe)
stock firmware.

Made for rhythm games such as [osu!](https://osu.ppy.sh/), where simple,
predictable, low-latency keyboard input matters more than extra
features: switch 1 holds `z`, switch 2 holds `x`, with 1 ms USB polling.
An optional build adds an RGB LED menu (colours, gradients, rainbows,
breathing and flash-on-keypress).

## Install

**→ Follow [INSTALLATION.md](INSTALLATION.md)** (video walkthrough
included). In short: download the zip from the
[latest release](https://github.com/PHLA7/ch552-osu-macropad/releases/latest),
put the pad into programming mode, and run the included flasher for
Windows, macOS or Linux. No programmer or compiler needed. The first
install needs a resistor to enter programming mode; after that, **hold
switch 1 while plugging in**.

Changes between versions are in [CHANGELOG.md](CHANGELOG.md).

## Hardware

- MCU: WCH CH552G (8051-core, 16 KB flash, ~876 B usable XRAM), SOP-16
  package
- USB-C connector, two switches, two simple RGB LEDs (not addressable:
  each colour channel is its own GPIO pin). Only the optional LED build
  drives them.
- Wiring (found with the [hardware tools](#hardware-tools)):
  - Switch 1 → P3.2 (pin number `32` in ch55xduino's scheme)
  - Switch 2 → P1.4 (pin number `14`)
  - LEDs → two simple RGB LEDs, active-LOW (common-anode: a pin driven
    LOW lights that colour). One GPIO per colour channel:

    | | red | green | blue |
    |---|---|---|---|
    | LED 1 | P1.7 (`17`) | P3.1 (`31`) | P3.0 (`30`) |
    | LED 2 | P1.1 (`11`, SOP-16 pin 9) | P3.3 (`33`) | P3.4 (`34`) |

## Repository layout

| path | what |
|---|---|
| `firmware/osu_macropad/` | the firmware (one sketch; the LED feature is a compile-time option) |
| `flasher/` | the wait-and-flash scripts shipped in the release zip |
| `tools/switch_finder/` | finds which pin each switch is on |
| `tools/led_finder/` | finds the LED pins and their polarity |
| `tools/loop_rate_probe/` | measures the firmware's main-loop rate (developer tool) |
| `tests/hostsim/` | host-side simulation tests (run by CI) |
| `scripts/` | build and release-packaging scripts (used locally and by CI) |
| `.github/workflows/` | GitHub Actions: tests and builds on every push, releases on tags |

## Building

Built against [ch55xduino](https://github.com/DeqingSun/ch55xduino), an
Arduino-compatible (plain C, not C++) core for CH55x chips, compiled with
[arduino-cli](https://arduino.github.io/arduino-cli/) and SDCC. On Linux
or macOS:

```sh
scripts/build.sh firmware
```

The first run downloads pinned versions of arduino-cli (1.6.0) and the
CH55xDuino core (0.0.26) into `.toolchain/`, without touching any global
Arduino install. It writes to `dist/`:

- `osu_macropad.bin` / `.hex`: the plain build, no LED code at all
  (5208 bytes flash / 113 bytes RAM)
- `osu_macropad_rgb.bin` / `.hex`: with the
  [RGB LED feature](#optional-rgb-leds) (9448 bytes flash / 240 bytes RAM)

Flash a build with `flasher/flash.sh dist/osu_macropad_rgb.bin` (it uses
`wchisp` from your `PATH` when run from the repo), or with any other
CH55x flasher such as [chprog](https://pypi.org/project/chprog/).

Building by hand with arduino-cli: FQBN
`CH55xDuino:mcs51:ch552:usb_settings=user148`, and for the LED build add
`--build-property "compiler.cpp.extra_flags=-DENABLE_RGB_LEDS"`. Notes on
that flag, all verified with ch55xduino 0.0.26:

- It has to be `compiler.cpp.extra_flags`. ch55xduino compiles the `.ino`
  through its "cpp" recipe (it's still SDCC and plain C).
  `compiler.c.extra_flags` on its own does nothing: you get the plain
  build plus a compiler warning saying so.
- Don't use `build.extra_flags`. The `usb_settings=user148` menu already
  uses it for `-DUSER_USB_RAM=148`, so overriding it hits the sketch's
  `#error`.
- Arduino IDE users (no per-sketch compiler flags): uncomment
  `// #define ENABLE_RGB_LEDS` near the top of
  `firmware/osu_macropad/src/ledControl/ledControl.h` instead.

### Custom keys

Each switch sends one key or a combo of up to 4 keys (pressed in order,
released in reverse; put modifiers first). There are two ways to set
them, and a stored setting wins over the built-in one:

1. **With the flasher, no compiling** (v1.2.0+): the flash script asks
   for keys (e.g. `ctrl+z`) and stores them in the chip's DataFlash. It
   can also change only the keys and leave the firmware alone, or remove
   them again. Linux/macOS: `./flash.sh keep --keys a ctrl+c`,
   `./flash.sh keep --default-keys`, `./flash.sh --help-keys`.
2. **At compile time**: `SWITCH1_KEYS` / `SWITCH2_KEYS` set the keys built
   into the firmware (default `'z'` and `'x'`), used whenever no valid
   stored keys exist:

   ```sh
   FIRMWARE_FLAGS="-DSWITCH1_KEYS='a' -DSWITCH2_KEYS=KEY_LEFT_CTRL,'c'" \
     scripts/build.sh firmware
   ```

   or edit the defaults in `src/keyMap/keyMap.h`. Letters go in single
   quotes; lowercase sends the plain key, uppercase adds Shift. Special
   keys use the names in `src/userUsbHidKeyboard/USBHIDKeyboard.h`
   (`KEY_LEFT_CTRL`, `KEY_LEFT_SHIFT`, `KEY_ESC`, `KEY_RETURN`, `KEY_F1`
   … `KEY_F24`, arrows, …). With plain arduino-cli, put them in the same
   `compiler.cpp.extra_flags` property as `-DENABLE_RGB_LEDS`. Add
   `-DIGNORE_STORED_KEYS` to always use the compiled keys, whatever is
   stored on the chip.

**Corruption safety:** the stored record (DataFlash bytes `0x10`–`0x1B`:
magic `0x4B`, key counts, keys, check byte; layout in
`src/keyMap/keyMap.h`) is only written by the flasher, never by the
firmware, so unplugging or a power cut during play can't damage it. It
is checked at every start-up and used only if every field and the check
byte are valid; otherwise the compiled keys apply. The LED settings live
in bytes 0–3 and the LED menu's save never touches the key record. The
flasher keeps the LED settings when it writes keys, and reads the record
back to verify it.

A combo costs about 1 ms per extra key (one USB report each); a single
key is as fast as before. The LED menu still uses switch 1 / switch 2
whatever they send.

### Tests

```sh
tests/hostsim/run.sh
```

Compiles the real firmware sketch and LED driver with the host's `gcc`
against a small fake Arduino/CH552 layer, then checks the LED output
(colours, levels, effects, per-LED flash, multiplexing), fuzzes the
menu gestures with randomised switch bounce, and tests saving and loading
settings (including half-written saves and garbage data). No hardware
needed.

### Releases

[GitHub Actions](.github/workflows/build.yml) runs the tests and builds
both firmware variants and the tools on every push (the binaries are
downloadable from the workflow run). Pushing a version tag publishes a
release:

1. Add a `## vX.Y.Z` section to [CHANGELOG.md](CHANGELOG.md) (it
   becomes the release notes) and commit.
2. `git tag -a vX.Y.Z -m "vX.Y.Z" && git push origin main vX.Y.Z`

The workflow then builds the zip with `scripts/package.sh` and attaches
it, the two `.bin` files, the source of the bundled wchisp, and SHA-256
checksums to a new GitHub release. Versions follow
[semantic versioning](https://semver.org/).

## Optional: RGB LEDs

Included in `osu_macropad_rgb.bin` (compile-time flag `ENABLE_RGB_LEDS`,
see [Building](#building)). It lets you pick a colour, a brightness and
an effect from the pad itself and keeps them across power cycles. The
plain build contains none of this code.

### Using it

Every page change is the same gesture: **hold both switches together
until the LEDs flash red**, then let go. The number of red flashes tells
you where you are: 1 = colour page, 2 = brightness page, 3 = effect page,
one long flash = saved.

1. **Enter the colour page:** start with both switches released for at
   least half a second, press both at the same time, and hold for
   ~1 second (1 red flash).
2. **Pick a colour:** tap switch 2 (`x`) for the next entry or switch 1
   (`z`) for the previous one. The list wraps around:

   | | entries |
   |---|---|
   | solid (both LEDs) | off, red, orange, yellow, green, cyan, blue, purple, pink, white |
   | gradients (LED 1 → LED 2) | red → blue, green → violet, orange → yellow |
   | animations | rainbow (one turn in ~4 s), rainbow slow (~16 s) |

   The LEDs preview the selection live, animations included. In the
   rainbows LED 2 trails LED 1 by a third of the colour wheel, so the
   colours travel across the pad.
3. **Go to the brightness page:** hold both for ~0.5 s (2 red flashes).
4. **Pick a brightness:** switch 2 is brighter and switch 1 is dimmer,
   through 5 levels, spaced so each one looks clearly different from its
   neighbours (level 0 is the dimmest visible setting; it wraps around).
5. **Go to the effect page:** hold both for ~0.5 s (3 red flashes). This
   page is skipped for the two rainbows (they are the animation): the
   hold saves straight away instead.
6. **Pick an effect:** switch 2 / switch 1 step through
   - **steady** (default),
   - **breathing**: a slow (~3 s) fade in and out that never goes fully
     dark,
   - **flash on keypress**: a dim glow (~17% of the chosen brightness)
     that jumps to full brightness while its key is held and fades back
     over ~0.2 s after release. Each LED reacts only to its own switch:
     LED 1 to switch 1 (`z`), LED 2 to switch 2 (`x`).

   The effect previews live. Flash on keypress also flashes the matching
   LED on your taps in the menu, and shows a demo flash that alternates
   between the LEDs about once a second each.
7. **Save:** hold both for ~0.5 s. One long red flash; the setting is
   written to the chip's DataFlash and the pad goes back to normal.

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
- **The flash effect never slows a key down.** The key handler sends the
  key to USB first and only then sets a flag for the LED code.
- **Flash wear:** DataFlash is rated for ~10k writes per byte. Writes
  only happen on save, and only for bytes whose value changed. Saving the
  same setting again writes nothing.
- **Fresh chip / invalid data:** defaults to white, brightness level 3
  (61%), steady. The stored data (DataFlash bytes 0-3: magic byte `0x5C`,
  `level << 4 | colour`, effect, and `~(byte1 + byte2)` as a check) is
  only used if the magic byte, the check and every field are valid, so
  leftovers from the stock firmware, a half-finished save or garbage
  never show up as a colour. **Settings saved by v1.0.0** (magic `0xA7`)
  are not read: after updating, the pad starts at the defaults until you
  save once. A rainbow keeps the effect stored but ignores it.
- **Colour mixing is time-multiplexed.** Each LED's R, G and B dies
  share a single resistor on the common anode, so lighting two at once
  makes the lowest-voltage die (red) hog the current and the others
  barely glow. The firmware lights one channel per LED at a time (R, G,
  B, R, ... one per main-loop pass; the two LEDs are independent, which
  is what makes gradients possible) and relies on your eye to blend
  them. Peak brightness is about a third of the maximum, which is fine
  for status LEDs.
- **Brightness is 8-bit sigma-delta, not plain PWM.** Each channel has
  an 8-bit duty and an accumulator; every time its slot comes round the
  duty is added and the channel lights on carry. That gives 256 levels
  per channel (needed for orange/pink/purple, smooth fades and the
  rainbow) while keeping the light pulses evenly spread: a channel at
  duty d pulses at (loop rate / 3) × d / 256. Plain 256-step PWM would
  flicker at loop rate / 768, i.e. a few tens of Hz. A lit channel never
  goes below `LED_MIN_DUTY` (4/256), which keeps even the dimmest glow
  pulsing at about 160 Hz (the LED build measured ~30k loop passes/s).
  At the very dimmest settings (low brightness with the breathing trough
  or the flash glow) a minor channel can drop out instead, so e.g. a dim
  orange glow looks red. Colours, effects and animations are recomputed
  every 4 ms (`LED_RENDER_MS`), never with `delay()`, floats or
  divisions; every other loop pass costs only a few additions and two
  port writes.

### Tuning

All of these are plain `#define`s or tables; rebuild after changing them.

| what | where |
|---|---|
| RGB of every colour (also used by the gradients and the rainbow's key colours) | `ledPalette[]` in `src/ledControl/ledControl.c` |
| per-channel gain (white balance), 0..16 | `LED_GAIN_R/G/B` in `src/ledControl/ledControl.h` |
| rainbow speeds, LED 2 offset | `LED_RAINBOW_SPEED`, `LED_RAINBOW_SLOW_SPEED`, `LED_RAINBOW_LED2_OFFSET` in `ledControl.h` |
| breathing speed and darkest point | `LED_BREATHE_SPEED`, `LED_BREATHE_MIN` (shape: `ledBreatheCurve[]` in `ledControl.c`) |
| flash glow, fade time, demo interval | `LED_FLASH_GLOW`, `LED_FLASH_FADE_MS`, `LED_FLASH_DEMO_MS` |
| lowest duty of a lit channel (flicker vs. dimness) | `LED_MIN_DUTY` |
| menu gesture timing, confirmation flashes | top of the "LED settings menu" section in `osu_macropad.ino` |

Speeds count turns or breaths per 65.536 s (`millis()` wrapping at
16 bits), so e.g. `LED_RAINBOW_SPEED 16` is one turn per 4.1 s.

### Measuring the loop rate

How fast the main loop runs decides how smooth the LED multiplexing is
(and how quickly a key edge is noticed). `tools/loop_rate_probe` runs
the real firmware and, 10 s after plug-in, types `loops/s <number>` once
a second, 10 times. Open a text editor first. It needs the firmware
folder on the include path:

```sh
scripts/build.sh tool tools/loop_rate_probe "-I$PWD/firmware/osu_macropad"
# LED build (measures whatever LED setting is saved; a rainbow is the
# slowest case):
scripts/build.sh tool tools/loop_rate_probe "-I$PWD/firmware/osu_macropad -DENABLE_RGB_LEDS"
```

Flash `dist/loop_rate_probe.bin`, and flash the firmware back afterwards.

## Hardware tools

Small sketches for working out the wiring of a pad, e.g. a different
board with the same chip. Build one with
`scripts/build.sh tool tools/<name>` and flash `dist/<name>.bin`. They
type their results as keystrokes, so open a plain text editor first, and
flash the real firmware back when you're done.

- **`tools/switch_finder`**: press each switch and it types the pin that
  went LOW, e.g. `P32 `. Every candidate pin is an input with pull-up;
  nothing is driven, so it's safe on any wiring. Put the results in
  `SWITCH1_PIN` / `SWITCH2_PIN` in `osu_macropad.ino`.
- **`tools/led_finder`**: press switch 1 to start. It types a pin label
  (e.g. `P15 `) and drives that pin in a repeating pattern: one long glow
  (pin HIGH), then three quick blinks (pin LOW). An LED lighting on the
  long glow is active-HIGH (`LED_ACTIVE_HIGH 1`), on the blinks
  active-LOW (`LED_ACTIVE_HIGH 0`); nothing lit means it's not an LED
  pin. Switch 1 moves to the next pin, switch 2 back one. Pins not under
  test float, so they can't light anything whatever the polarity.

  Put the results in `LED1_R_PIN` … `LED2_B_PIN` and `LED_ACTIVE_HIGH` at
  the top of `firmware/osu_macropad/src/ledControl/ledControl.h`. If both
  LEDs light from the same three pins (wired in parallel), fill in only
  `LED1_*` and leave `LED2_*` at `-1`. With `-1` placeholder pins the LED
  build compiles with a warning and the LEDs stay dark.
- **`tools/loop_rate_probe`**: see
  [Measuring the loop rate](#measuring-the-loop-rate).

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
- [wchisp](https://github.com/ch32-rs/wchisp) by the ch32-rs team — the
  USB ISP programming tool bundled in the release zip (GPL-2.0, shipped
  unmodified with its licence; source attached to each release).
- [chprog](https://pypi.org/project/chprog/) by wagiminator — the
  flashing tool used during development.

## License

Original code in this repository (the `.ino` sketches, scripts, tests and
`firmware/osu_macropad/src/ledControl/`) is released under the MIT
License — see [LICENSE](LICENSE). Vendored files under
`src/userUsbHidKeyboard/` retain their upstream ch55xduino licensing.
The wchisp binaries in release zips are GPL-2.0.
