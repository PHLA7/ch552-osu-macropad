/*
  Switch finder for CH552G-based macropads.

  Finds which GPIO pin each physical switch is wired to, without a
  multimeter. The pad shows up as a USB keyboard and types what it sees.

  How to use:
    1. Flash this sketch, open a plain text editor and click into it so
       it has keyboard focus.
    2. Press each switch on the pad, one at a time. Every press types the
       pin that went LOW, e.g. "P32 " for P3.2.
    3. Put the results in firmware/osu_macropad/osu_macropad.ino
       (SWITCH1_PIN / SWITCH2_PIN, written as port digit + bit digit,
       so P3.2 -> 32).

  If a press types nothing, that switch isn't on any candidate pin, or it
  pulls the pin HIGH instead of LOW (unusual for keypads).

  Candidate pins are all GPIOs on the CH552G's SOP-16 package except the
  USB data lines (P3.6/P3.7) and the RST pin: P1.1 (SOP-16 pin 9), P1.4,
  P1.5, P1.6, P1.7, P3.0, P3.1, P3.2, P3.3, P3.4. Each gets the internal
  pull-up, so an open switch reads HIGH and a switch that pulls the pin to
  GND reads LOW. Nothing is ever driven, so this is safe on any wiring.

  Holding switch 1 (P3.2 on this pad) while plugging in starts the USB
  bootloader instead (src/bootEntry/bootEntry.h), for re-flashing without
  opening the pad. On a different pad where P3.2 is held LOW by something
  else, change BOOT_ENTRY_PIN or remove the bootEntryCheck() call.

  cli board options: usb_settings=user148
*/

#ifndef USER_USB_RAM
#error "This example needs to be compiled with a USER USB setting"
#endif

#include "src/userUsbHidKeyboard/USBHIDKeyboard.h"
#include "src/bootEntry/bootEntry.h"

#define NUM_CANDIDATES 10
const uint8_t candidatePins[NUM_CANDIDATES] = {11, 14, 15, 16, 17,
                                               30, 31, 32, 33, 34};
bool prevPressed[NUM_CANDIDATES];

void typePinLabel(uint8_t pin) {
  // pin is e.g. 14 or 30: port digit then bit digit
  Keyboard_write('P');
  Keyboard_write('0' + pin / 10);
  Keyboard_write('0' + pin % 10);
  Keyboard_write(' ');
}

void setup() {
  bootEntryCheck();  // switch 1 held while plugging in -> USB bootloader
  USBInit();
  for (uint8_t i = 0; i < NUM_CANDIDATES; i++) {
    pinMode(candidatePins[i], INPUT_PULLUP);
  }
  delay(20);  // let the pull-ups settle
  for (uint8_t i = 0; i < NUM_CANDIDATES; i++) {
    // A pin already LOW at power-up (held switch, or something else
    // pulling it down) is not reported until it is released and
    // pressed again.
    prevPressed[i] = !digitalRead(candidatePins[i]);
  }
}

void loop() {
  for (uint8_t i = 0; i < NUM_CANDIDATES; i++) {
    bool pressed = !digitalRead(candidatePins[i]);
    if (pressed != prevPressed[i]) {
      prevPressed[i] = pressed;
      if (pressed) {
        typePinLabel(candidatePins[i]);
      }
    }
  }
  delay(30);  // simple debounce
}
