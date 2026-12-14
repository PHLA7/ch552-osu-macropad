# Changelog

Versions follow [semantic versioning](https://semver.org/). Each GitHub
release takes its notes from the matching section below.

## v1.2.0

- **Hold switch 1 while plugging in** to enter programming mode, no
  resistor or opening the pad needed. Works in both firmware builds and
  in the hardware tools, so after the first install every update is just
  hold, plug in, flash. The first install from stock firmware still needs
  the resistor. The RGB build blinks both LEDs red twice to confirm.
- **Custom keys**: each switch can send any key or a combo of up to 4
  (e.g. `ctrl+z`). Set them with the flasher, no compiling (stored on the
  chip, kept across firmware updates, checked at every start-up), or at
  compile time with `SWITCH1_KEYS` / `SWITCH2_KEYS`. Stored keys win;
  `-DIGNORE_STORED_KEYS` turns them off. See "Custom keys" in the README.
- The flasher can change only the keys and leave the firmware alone.
- Windows flasher rewritten in PowerShell (still started with
  `flash-windows.bat`); still untested.
- The bundled wchisp is now built from source with a small fix for the
  CH552 (`flasher/wchisp-ch552-eeprom.patch`, upstream issue
  ch32-rs/wchisp#95), needed to store the keys. It reports
  `0.3.0+ch552-eeprom-fix`. Windows no longer needs the Visual C++
  Redistributable.

## v1.1.0

- RGB build: new colours (orange, pink, purple), split gradients
  (red→blue, green→violet, orange→yellow) and two rainbow animations.
- RGB build: new effect page in the menu: steady, breathing, or flash on
  keypress (each LED flashes with its own switch), with a live preview.
- RGB build: 5 clearly different brightness levels instead of 16.
  Saved settings from v1.0.0 are reset to the defaults once.
- Plain build (no LEDs): unchanged.
- Releases now ship as a zip with both firmware images and a
  wait-and-flash script for Windows, macOS and Linux (bundling
  [wchisp](https://github.com/ch32-rs/wchisp)). Windows and macOS are
  untested so far: reports welcome.
- New [INSTALLATION.md](INSTALLATION.md) guide.
- Hardware tools merged into `tools/switch_finder` (switch pins) and
  `tools/led_finder` (LED pins and polarity).
- Host simulation tests in `tests/hostsim`, run by CI on every push.

## v1.0.0

- Optional RGB LED menu (build with `ENABLE_RGB_LEDS`): pick a colour and
  brightness with the two switches, saved to the chip's DataFlash.
- LEDs are time-multiplexed so each LED can mix colours even though its
  red, green and blue share one resistor.

## v0.1.1

- Lower input latency: 1 ms USB polling (was 10 ms), per-switch
  non-blocking debounce, remote wakeup removed so the first keypress
  after the PC sleeps isn't swallowed.

## v0.1.0

- First working firmware: switch 1 sends `z`, switch 2 sends `x`, as
  held keys.
