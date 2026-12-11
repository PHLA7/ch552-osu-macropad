/*
  osu! 2-key macropad -- version 1 (minimal)

  Custom replacement firmware for a CH552G-based 2-key USB macropad,
  written to avoid relying on the original (unknown-provenance) stock
  firmware. No LEDs in this version -- just two buttons sending key
  presses, with proper press/hold/release behavior (not single taps),
  which matters for rhythm games like osu! where notes can be held.

  Wiring (determined empirically with a pin-discovery sketch):
    Switch 1 -> P3.2 (pin number 32) -> sends 'z'
    Switch 2 -> P1.4 (pin number 14) -> sends 'x'

  Both switches are wired to pull their pin to GND when pressed, so we
  use the internal pull-up and treat LOW as "pressed".

  cli board options: usb_settings=user148
*/

#ifndef USER_USB_RAM
#error "This example needs to be compiled with a USER USB setting"
#endif

#include "src/userUsbHidKeyboard/USBHIDKeyboard.h"

#define SWITCH1_PIN 32  // P3.2 -> 'z'
#define SWITCH2_PIN 14  // P1.4 -> 'x'

#define SWITCH1_KEY 'z'
#define SWITCH2_KEY 'x'

#define DEBOUNCE_MS 10

bool switch1Pressed = false;
bool switch2Pressed = false;

void setup() {
  USBInit();
  pinMode(SWITCH1_PIN, INPUT_PULLUP);
  pinMode(SWITCH2_PIN, INPUT_PULLUP);
}

void loop() {
  bool s1 = !digitalRead(SWITCH1_PIN);
  if (s1 != switch1Pressed) {
    switch1Pressed = s1;
    if (s1) {
      Keyboard_press(SWITCH1_KEY);
    } else {
      Keyboard_release(SWITCH1_KEY);
    }
  }

  bool s2 = !digitalRead(SWITCH2_PIN);
  if (s2 != switch2Pressed) {
    switch2Pressed = s2;
    if (s2) {
      Keyboard_press(SWITCH2_KEY);
    } else {
      Keyboard_release(SWITCH2_KEY);
    }
  }

  delay(DEBOUNCE_MS);
}
