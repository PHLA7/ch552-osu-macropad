/*
  Pin discovery firmware for a CH552G-based 2-key macropad.

  Purpose: figure out which GPIO pin each physical switch is wired to,
  without a multimeter. Open any text editor / text field, click into it
  so it has keyboard focus, then press each switch on the macropad once.
  This firmware will type out which candidate pin just went low (pressed),
  e.g. "P30 " -- note it down, then press the other switch.

  Candidate pins tested are the GPIOs physically brought out on the
  CH552G's SOP-16 package (P1.4-P1.7, P3.0-P3.4), each with its internal
  pull-up enabled, so an unconnected pin reads HIGH and a switch pulling
  it to GND reads LOW when pressed.

  cli board options: usb_settings=user148
*/

#ifndef USER_USB_RAM
#error "This example needs to be compiled with a USER USB setting"
#endif

#include "src/userUsbHidKeyboard/USBHIDKeyboard.h"

#define NUM_CANDIDATES 9
const uint8_t candidatePins[NUM_CANDIDATES] = {14, 15, 16, 17, 30, 31, 32, 33, 34};
bool prevPressed[NUM_CANDIDATES];

void typeString(const char *s) {
  while (*s) {
    Keyboard_write(*s);
    s++;
  }
}

void typePinLabel(uint8_t pin) {
  // pin is e.g. 14 or 30 -- port digit then bit digit
  char msg[6];
  msg[0] = 'P';
  msg[1] = '0' + (pin / 10);
  msg[2] = (pin % 10) + '0';
  msg[3] = ' ';
  msg[4] = 0;
  typeString(msg);
}

void setup() {
  USBInit();
  for (uint8_t i = 0; i < NUM_CANDIDATES; i++) {
    pinMode(candidatePins[i], INPUT_PULLUP);
    prevPressed[i] = false;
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
  delay(50); // naive debounce, same as stock examples
}
