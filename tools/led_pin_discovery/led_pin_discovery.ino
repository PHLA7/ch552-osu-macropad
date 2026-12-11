/*
  LED pin discovery firmware for a CH552G-based 2-key macropad.

  Purpose: work out which GPIO pin drives which LED colour channel, and
  whether the LEDs are active-HIGH or active-LOW, without a multimeter.
  The results go into src/ledControl/ledControl.h of the main firmware.

  How to use:
    1. Flash this sketch, open a plain text editor, and click into it so
       it has keyboard focus.
    2. Press switch 1 (the one that normally sends 'z') to start. The
       firmware starts testing the first candidate pin and types its
       label on a new line, e.g. "P15 ".
    3. Watch both LEDs. The pin under test runs this pattern, repeating
       every 3 seconds:
         - one LONG STEADY glow (~1 s): the pin is driven HIGH
         - a short pause (pin released)
         - THREE QUICK BLINKS: the pin is driven LOW
         - a longer pause (pin released), then it repeats
       Only one of the two halves can light a given LED:
         - lights on the LONG glow    -> active-HIGH (common-cathode),
                                          LED_ACTIVE_HIGH 1
         - lights on the THREE blinks -> active-LOW (common-anode),
                                          LED_ACTIVE_HIGH 0
         - nothing lights at all      -> not an LED pin
       Using your normal keyboard, type what you saw after the label,
       e.g. "P15 LED1 red, 3 blinks".
    4. Press switch 1 for the next pin, or switch 2 (normally 'x') to go
       back one. The list wraps around. Unplug when you're done.

  Polarity is handled by never assuming which level means "on". The pin
  under test is driven both ways in turn, so whichever half of the
  pattern lights the LED tells you the polarity directly. Every pin that
  is not under test is left floating (high-impedance input, NO pull-up),
  which keeps any LED on it dark whichever way it's wired. INPUT_PULLUP
  is deliberately avoided: on active-HIGH LEDs the weak pull-up can make
  them glow faintly and muddle the result.

  Candidate pins are the GPIOs on the CH552G's SOP-16 package that aren't
  already taken by the switches (P3.2, P1.4) or USB (P3.6, P3.7):
  P1.1 (SOP-16 pin 9), P1.5, P1.6, P1.7, P3.0, P3.1, P3.3, P3.4.

  If no pin lights anything, the LEDs may have a GPIO-switched common
  pin, which needs two pins driven at once. This tool doesn't cover
  that case.

  cli board options: usb_settings=user148
*/

#ifndef USER_USB_RAM
#error "This example needs to be compiled with a USER USB setting"
#endif

#include "src/userUsbHidKeyboard/USBHIDKeyboard.h"

#define SWITCH1_PIN 32  // P3.2: next candidate pin
#define SWITCH2_PIN 14  // P1.4: previous candidate pin

#define NUM_CANDIDATES 8
const uint8_t candidatePins[NUM_CANDIDATES] = {11, 15, 16, 17, 30, 31, 33, 34};

// How the pin under test is driven at each step of the pattern.
#define DRIVE_FLOAT 0  // high-impedance input: LED off whatever its polarity
#define DRIVE_HIGH 1   // push-pull HIGH: lights active-HIGH LEDs
#define DRIVE_LOW 2    // push-pull LOW: lights active-LOW LEDs

// Repeating test pattern: step i lasts until patternEndMs[i] (ms since
// the start of the cycle). One long HIGH, then three short LOW blinks.
#define PATTERN_STEPS 8
#define PATTERN_CYCLE_MS 3000
const uint16_t patternEndMs[PATTERN_STEPS] = {1000, 1500, 1650, 1800,
                                              1950, 2100, 2250, 3000};
const uint8_t patternDrive[PATTERN_STEPS] = {
    DRIVE_HIGH, DRIVE_FLOAT, DRIVE_LOW, DRIVE_FLOAT,
    DRIVE_LOW,  DRIVE_FLOAT, DRIVE_LOW, DRIVE_FLOAT};

int8_t current = -1;  // index into candidatePins, -1 = not started yet
uint8_t currentDrive = DRIVE_FLOAT;
unsigned long testStart = 0;
bool prevSwitch1 = false;
bool prevSwitch2 = false;

void typeString(const char *s) {
  while (*s) {
    Keyboard_write(*s);
    s++;
  }
}

void typePinLabel(uint8_t pin) {
  // pin is e.g. 15 or 30 -- port digit then bit digit. Starts a new line
  // so each pin's notes end up on their own line.
  char msg[7];
  msg[0] = '\n';
  msg[1] = 'P';
  msg[2] = '0' + (pin / 10);
  msg[3] = (pin % 10) + '0';
  msg[4] = ' ';
  msg[5] = 0;
  typeString(msg);
}

void setDrive(uint8_t pin, uint8_t drive) {
  if (drive == DRIVE_FLOAT) {
    pinMode(pin, INPUT);
  } else {
    // Set the level first, then switch to push-pull, so there's no
    // glitch at the wrong level.
    digitalWrite(pin, drive == DRIVE_HIGH ? HIGH : LOW);
    pinMode(pin, OUTPUT);
  }
}

void selectCandidate(int8_t index) {
  if (current >= 0) {
    setDrive(candidatePins[current], DRIVE_FLOAT);
  }
  current = index;
  currentDrive = DRIVE_FLOAT;
  typePinLabel(candidatePins[current]);
  testStart = millis();  // restart the pattern after typing
}

void setup() {
  USBInit();
  pinMode(SWITCH1_PIN, INPUT_PULLUP);
  pinMode(SWITCH2_PIN, INPUT_PULLUP);
  for (uint8_t i = 0; i < NUM_CANDIDATES; i++) {
    setDrive(candidatePins[i], DRIVE_FLOAT);
  }
}

void loop() {
  bool s1 = !digitalRead(SWITCH1_PIN);
  if (s1 != prevSwitch1) {
    prevSwitch1 = s1;
    if (s1) {
      selectCandidate((current + 1) % NUM_CANDIDATES);
    }
  }

  bool s2 = !digitalRead(SWITCH2_PIN);
  if (s2 != prevSwitch2) {
    prevSwitch2 = s2;
    if (s2) {
      selectCandidate(current <= 0 ? NUM_CANDIDATES - 1 : current - 1);
    }
  }

  if (current >= 0) {
    uint16_t t = (millis() - testStart) % PATTERN_CYCLE_MS;
    uint8_t step = 0;
    while (step < PATTERN_STEPS - 1 && t >= patternEndMs[step]) {
      step++;
    }
    if (patternDrive[step] != currentDrive) {
      currentDrive = patternDrive[step];
      setDrive(candidatePins[current], currentDrive);
    }
  }

  delay(20);  // naive debounce, same idea as tools/pin_discovery
}
