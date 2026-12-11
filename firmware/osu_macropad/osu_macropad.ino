/*
  osu! 2-key macropad firmware

  Custom replacement firmware for a CH552G-based 2-key USB macropad,
  written to avoid relying on the original (unknown-provenance) stock
  firmware. No LEDs in this version -- just two buttons sending held
  keyboard keypresses (not single taps), which matters for rhythm games
  like osu! where notes can be held.

  Wiring (determined empirically with a pin-discovery sketch, see
  tools/pin_discovery):
    Switch 1 -> P3.2 (pin number 32) -> sends 'z'
    Switch 2 -> P1.4 (pin number 14) -> sends 'x'

  Both switches are wired to pull their pin to GND when pressed, so we
  use the internal pull-up and treat LOW as "pressed".

  Input-latency notes (v1.1):
    - USB HID polling interval is set to 1ms in
      src/userUsbHidKeyboard/USBconstant.c (down from the stock 10ms),
      so the OS asks the device for updates ~1000x/sec instead of
      ~100x/sec.
    - The loop does not block on a flat delay() before noticing a
      change. Each pin is reacted to immediately on the very next loop
      pass; debounce is done per-pin with a short lockout window
      (ignore further changes on that pin for LOCKOUT_MS) instead of a
      single delay() that gates both switches together.
    - USB_CONFIG_ATTR_REMOTEWAKEUP is removed from the config
      descriptor, so the pad no longer wakes a sleeping PC on keypress
      (that first press would otherwise be silently swallowed).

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

// Minimum time between accepted transitions on the SAME pin. Mechanical/
// membrane switch bounce typically settles well under this.
#define LOCKOUT_MS 5

bool switch1Pressed = false;
bool switch2Pressed = false;
unsigned long switch1LastChange = 0;
unsigned long switch2LastChange = 0;

void setup() {
  USBInit();
  pinMode(SWITCH1_PIN, INPUT_PULLUP);
  pinMode(SWITCH2_PIN, INPUT_PULLUP);
}

void loop() {
  unsigned long now = millis();

  bool s1 = !digitalRead(SWITCH1_PIN);
  if (s1 != switch1Pressed && (now - switch1LastChange) >= LOCKOUT_MS) {
    switch1Pressed = s1;
    switch1LastChange = now;
    if (s1) {
      Keyboard_press(SWITCH1_KEY);
    } else {
      Keyboard_release(SWITCH1_KEY);
    }
  }

  bool s2 = !digitalRead(SWITCH2_PIN);
  if (s2 != switch2Pressed && (now - switch2LastChange) >= LOCKOUT_MS) {
    switch2Pressed = s2;
    switch2LastChange = now;
    if (s2) {
      Keyboard_press(SWITCH2_KEY);
    } else {
      Keyboard_release(SWITCH2_KEY);
    }
  }

  // No delay() here -- loop as fast as possible so a change is always
  // acted on in the very next pass, not after a fixed wait.
}
