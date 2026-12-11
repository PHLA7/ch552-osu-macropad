/*
  LED2 red-channel hunt for a CH552G-based 2-key macropad.

  Pin 11 is P1.1 (SOP-16 pin 9), which the first pass never tried because
  it isn't in the usual pin list; the datasheet shows it IS bonded out.

  The first LED discovery pass found LED1 R/G/B and LED2 G/B, but no red
  for LED2. This tool looks wider than that pass did:
    Phase 1: every GPIO on its own, now INCLUDING the two switch pins
             (P1.4, P3.2), driven LOW (LEDs are active-LOW).
    Phase 2: every ordered pair (A, B): A driven LOW, B driven HIGH. This
             catches a red LED wired between two GPIOs (matrix style) or
             behind a GPIO-switched common line.
  It runs by itself: no switch input is read. Open a plain text editor,
  give it focus, and watch LED2. Each step types its label first, e.g.
  "P14 " (phase 1) or "P15>P16 " (phase 2: P15 LOW, P16 HIGH), then drives
  the pins for about a second. If LED2 shows RED, note the last label
  typed. It loops forever; unplug when done.

  Switch pins (14, 32) are only ever driven LOW, or given the weak
  internal pull-up as their "high". Never push-pull HIGH, so pressing a
  switch during the test cannot short anything. Still, don't press them.

  cli board options: usb_settings=user148
*/

#ifndef USER_USB_RAM
#error "This example needs to be compiled with a USER USB setting"
#endif

#include "src/userUsbHidKeyboard/USBHIDKeyboard.h"

#define NUM_PINS 10
const uint8_t pins[NUM_PINS] = {11, 14, 32, 15, 16, 17, 30, 31, 33, 34};

#define STEP_MS 1100
#define SETTLE_MS 300

bool isSwitchPin(uint8_t pin) { return pin == 14 || pin == 32; }

void typeLabel(const char *s) {
  while (*s) {
    Keyboard_write(*s);
    s++;
  }
}

void typePin(uint8_t pin) {
  Keyboard_write('P');
  Keyboard_write('0' + pin / 10);
  Keyboard_write('0' + pin % 10);
}

void floatAll() {
  for (uint8_t i = 0; i < NUM_PINS; i++) {
    pinMode(pins[i], INPUT);
  }
}

void driveLow(uint8_t pin) {
  digitalWrite(pin, LOW);
  pinMode(pin, OUTPUT);
}

void driveHigh(uint8_t pin) {
  if (isSwitchPin(pin)) {
    pinMode(pin, INPUT_PULLUP);
  } else {
    digitalWrite(pin, HIGH);
    pinMode(pin, OUTPUT);
  }
}

void setup() {
  USBInit();
  floatAll();
  delay(3000);  // let the host enumerate and the user focus an editor
}

void loop() {
  // Phase 1: single pins.
  Keyboard_write('\n');
  typeLabel("--- phase 1: single pin LOW ---");
  for (uint8_t i = 0; i < NUM_PINS; i++) {
    floatAll();
    Keyboard_write('\n');
    typePin(pins[i]);
    Keyboard_write(' ');
    delay(SETTLE_MS);
    driveLow(pins[i]);
    delay(STEP_MS);
    floatAll();
    delay(SETTLE_MS);
  }

  // Phase 2: ordered pairs.
  Keyboard_write('\n');
  typeLabel("--- phase 2: A LOW, B HIGH ---");
  for (uint8_t a = 0; a < NUM_PINS; a++) {
    for (uint8_t b = 0; b < NUM_PINS; b++) {
      if (a == b) {
        continue;
      }
      floatAll();
      Keyboard_write('\n');
      typePin(pins[a]);
      Keyboard_write('>');
      typePin(pins[b]);
      Keyboard_write(' ');
      delay(SETTLE_MS);
      driveHigh(pins[b]);
      driveLow(pins[a]);
      delay(STEP_MS);
      floatAll();
      delay(SETTLE_MS);
    }
  }
  Keyboard_write('\n');
  typeLabel("--- loop ---");
}
