# Installation

This guide puts the ch552-osu-macropad firmware on your pad. You need:

- a 2-key macropad with a **WCH CH552G** chip (see
  [Is my pad compatible?](#is-my-pad-compatible)),
- a USB cable and a computer (Windows, macOS or Linux),
- a **4.7 kΩ–10 kΩ resistor** (any small through-hole one) or, in a pinch,
  a short piece of wire, to put the chip into programming mode,
- a small screwdriver or pry tool to open the pad.

No programmer or soldering is needed, and you only need the resistor
once: after that, holding switch 1 while plugging in does the same job.
The chip has a USB bootloader in ROM, so you can't brick it: if anything
goes wrong, enter programming mode again and re-flash.

> [!WARNING]
> Flashing replaces the pad's original firmware, and there is **no way
> to back it up or restore it**. Only continue if you're fine with that.

## Video walkthrough

<!--
  VIDEO: replace VIDEO_ID (twice) with the YouTube video ID, i.e. the
  part after "watch?v=" in the video's URL, then delete the
  "coming soon" line below and this comment's start and end markers.

[![Installation video](https://img.youtube.com/vi/VIDEO_ID/maxresdefault.jpg)](https://www.youtube.com/watch?v=VIDEO_ID)
-->

*Video coming soon.*

## 1. Download

Go to the [latest release](https://github.com/PHLA7/ch552-osu-macropad/releases/latest),
download **`ch552-osu-macropad-<version>.zip`** and **extract the whole
zip** (don't run anything from inside the zip). It contains:

| file | what it is |
|---|---|
| `osu_macropad.bin` | firmware: keys only (`z` / `x`), LEDs off |
| `osu_macropad_rgb.bin` | firmware: keys + RGB LED menu (colours, gradients, rainbow, effects) |
| `flash-windows.bat` | flasher for Windows |
| `flash-macos.command` | flasher for macOS |
| `flash.sh` | flasher for Linux (also works on macOS) |
| `wchisp/` | [wchisp](https://github.com/ch32-rs/wchisp), the programming tool the flashers use |

**Which firmware?** Both send exactly the same keys with the same
latency. Pick `osu_macropad.bin` if you want the simplest possible
firmware, or `osu_macropad_rgb.bin` if you want the LEDs (see the
[LED menu guide](README.md#optional-rgb-leds)). You can switch any time by
flashing the other one.

## 2. One-time setup for your system

### Windows (untested: volunteers wanted)

> [!NOTE]
> These steps haven't been tested on real hardware yet. If you try them,
> please [open an issue](https://github.com/PHLA7/ch552-osu-macropad/issues)
> saying whether it worked, even if it did.

1. Install a USB driver for the chip's bootloader with
   [Zadig](https://zadig.akeo.ie/). It is only needed once:
   1. Put the pad into programming mode ([step 3](#3-enter-programming-mode)).
   2. Open Zadig, tick **Options → List All Devices**, and select the
      device with USB ID **`4348 55E0`** (it may be called "USB Module"
      or have no name).
   3. Choose **WinUSB** as the driver and click **Install Driver**.

### macOS (untested: volunteers wanted)

> [!NOTE]
> These steps haven't been tested on real hardware yet. If you try them,
> please [open an issue](https://github.com/PHLA7/ch552-osu-macropad/issues)
> saying whether it worked, even if it did.

No driver is needed. macOS blocks downloaded programs that aren't from
the App Store, so the first time:

1. Right-click (or Control-click) `flash-macos.command` and choose
   **Open**, then **Open** again in the warning dialog.
2. If macOS then says *"wchisp" cannot be opened*, go to **System
   Settings → Privacy & Security**, click **Allow Anyway** next to the
   wchisp message, and run `flash-macos.command` again.

### Linux (tested)

No driver is needed. The first time you run `flash.sh` it offers to
install a udev rule (`99-wchisp.rules`), so the flasher can access the
chip without root. Say yes and enter your password.

## 3. Enter programming mode

**Already running this firmware, v1.2.0 or newer?** Skip the resistor:
unplug the pad, **hold switch 1 (the `z` key) and plug it in**, then let
go after a second. It starts in programming mode (the RGB build blinks
both LEDs red twice first). The same works while
any of the [hardware tools](README.md#hardware-tools) from v1.2.0 on is
installed.

**First install** (stock firmware, or a version before v1.2.0): the chip
starts its bootloader instead of the firmware if its **D+ USB line is
pulled up while it powers on**. This pad has no BOOT button, so you do
it by hand:

1. Unplug the pad and open its case so you can see the CH552G chip (a
   16-pin chip; pin 1 is marked by a dot).
2. Find these two pins on the chip, counting from the pin-1 dot
   (pins 1–8 run down one side, 9–16 back up the other):

   | pin | name | |
   |---|---|---|
   | 12 | P3.6 / **D+** | USB data plus |
   | 15 | **VCC** | 5 V supply |

3. **Hold the resistor so it connects pin 12 to pin 15**, and while
   holding it there, plug the USB cable in. Keep holding it for a second,
   then let go.

The pad's keys stop working while it is in programming mode. That's
expected: it's waiting for the flasher. To leave without flashing,
just unplug it.

## 4. Flash

Start the flasher for your system:

- **Windows:** double-click `flash-windows.bat`
- **macOS:** double-click `flash-macos.command`
- **Linux:** open a terminal in the extracted folder and run `./flash.sh`

It asks which firmware you want (`1` keys only, `2` keys + LEDs, `3`
keep the installed one) and whether to change the keys (just press Enter
to keep `z` / `x`, see [Changing the keys](#changing-the-keys)), then
waits for the pad. Now [enter programming mode](#3-enter-programming-mode).
The flasher notices the pad by itself, writes the firmware, verifies it,
and prints **Done!**

Unplug the pad and plug it back in normally. It now types `z` with
switch 1 and `x` with switch 2. Check it in a text editor, then in osu!
set your keys to `z` / `x` if they aren't already.

## Changing the keys

From v1.2.0 the flasher can change which keys the switches send, with no
compiling: run it, choose `3` (keep the installed firmware) or flash a
firmware, then `c` for custom keys, and type them, e.g. `a`, `ctrl+z`,
`shift+tab`, `f13` or `space` (up to 4 keys per switch joined with `+`).
`d` goes back to `z` / `x`. The keys are stored on the chip, so they stay
when you later update the firmware, and your LED settings are kept.

## Troubleshooting

**The flasher keeps waiting and never finds the pad.**
The chip didn't enter programming mode. Unplug, make sure the resistor
really touches both pins (pin 12 and pin 15, counted from the dot), and
plug in again while holding it. On Windows, also check that the Zadig
driver was installed for the `4348 55E0` device.

**Linux: "Permission denied" / "Access denied".**
The udev rule isn't installed. Run
`sudo cp 99-wchisp.rules /etc/udev/rules.d/ && sudo udevadm control --reload-rules`,
then unplug and re-enter programming mode.

**Windows: "No WCH ISP USB device found" although the pad is in
programming mode.**
The WinUSB driver is missing; redo the Zadig step.

**"Operation timed out" or another error right after "Bootloader found".**
The bootloader sometimes stops answering if it's disturbed while
starting up (e.g. the resistor slipping). Unplug, run the flasher again
and re-enter programming mode. The flasher waits a second after the pad
appears before talking to it, which avoids most of these.

**Flashing failed half-way, or the pad does nothing afterwards.**
Enter programming mode again and re-flash. The bootloader is in ROM and
can't be overwritten.

**Something else?** [Open an issue](https://github.com/PHLA7/ch552-osu-macropad/issues)
with your system, what you did, and the flasher's full output.

## Is my pad compatible?

The firmware is written for one specific cheap, unbranded 2-key pad with
a CH552G, USB-C, two switches and two RGB LEDs. Other pads with the same
chip often use different pins. If yours doesn't type `z`/`x` after
flashing, the hardware tools in [`tools/`](tools) find your pad's switch
and LED pins (see [Hardware tools](README.md#hardware-tools)), and the
pins are set at the top of the firmware source.

## Building it yourself

Not needed for installing, but see [Building](README.md#building) in the
README. `flash.sh` also flashes your own builds: `./flash.sh my_firmware.bin`.
