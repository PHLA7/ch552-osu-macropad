/*
  LED finder for CH552G-based macropads.

  Works out which GPIO pin drives which LED colour, and whether the LEDs
  are active-HIGH or active-LOW, without a multimeter. The results go into
  firmware/osu_macropad/src/ledControl/ledControl.h.

  How to use:
    1. Flash this sketch, open a plain text editor and click into it so it
       has keyboard focus.
    2. Press switch 1 ('z' in the normal firmware) to start. The pad types
       the label of the first pin under test on a new line, e.g. "P11 ".
    3. Watch both LEDs. The pin under test repeats this pattern every
       3 seconds:
         - one LONG STEADY glow (~1 s): the pin is driven HIGH
         - a short pause (pin released)
         - THREE QUICK BLINKS: the pin is driven LOW
         - a longer pause, then it repeats
       Only one half of the pattern can light an LED:
         - lights on the LONG glow    -> active-HIGH (common cathode),
                                          LED_ACTIVE_HIGH 1
         - lights on the THREE blinks -> active-LOW (common anode),
                                          LED_ACTIVE_HIGH 0
         - nothing lights             -> not an LED pin
       Type what you saw after the label with your normal keyboard, e.g.
       "P11 LED2 red, 3 blinks".
    4. Switch 1 goes to the next pin, switch 2 ('x') back one; the list
       wraps around. Unplug when you're done.

  Every pin not under test is left floating (input, NO pull-up), so its
  LED stays dark whatever the polarity. INPUT_PULLUP is deliberately
  avoided: on active-HIGH LEDs the weak pull-up can make them glow faintly
  and muddle the result.

  Candidate pins are the GPIOs on the CH552G's SOP-16 package not used by
  the switches (P3.2, P1.4) or USB (P3.6, P3.7): P1.1 (SOP-16 pin 9),
  P1.5, P1.6, P1.7, P3.0, P3.1, P3.3, P3.4. If your switches are on other
  pins (tools/switch_finder tells you), edit SWITCH1_PIN / SWITCH2_PIN
  and candidatePins below.

  If both LEDs light from the same three pins, they're wired in parallel:
  fill in only LED1_* in ledControl.h and leave LED2_* at -1.

  Holding switch 1 while plugging in starts the USB bootloader instead
  (src/bootEntry/bootEntry.h), for re-flashing without opening the pad.

  cli board options: usb_settings=user148
*/

#ifndef USER_USB_RAM
#error "This example needs to be compiled with a USER USB setting"
#endif

#include "src/userUsbHidKeyboard/USBHIDKeyboard.h"
#include "src/bootEntry/bootEntry.h"

#define SWITCH1_PIN 32  // P3.2: next candidate pin
#define SWITCH2_PIN 14  // P1.4: previous candidate pin

#define NUM_CANDIDATES 8
const uint8_t candidatePins[NUM_CANDIDATES] = {11, 15, 16, 17, 30, 31, 33, 34};

#define DRIVE_FLOAT 0  // high-impedance input: LED off whatever its polarity
#define DRIVE_HIGH 1   // push-pull HIGH: lights active-HIGH LEDs
#define DRIVE_LOW 2    // push-pull LOW: lights active-LOW LEDs

// Step i of the repeating pattern lasts until patternEndMs[i] (ms since
// the start of the cycle): one long HIGH, then three short LOW blinks.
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

void setDrive(uint8_t pin, uint8_t drive) {
  if (drive == DRIVE_FLOAT) {
    pinMode(pin, INPUT);
  } else {
    // Level first, then push-pull, so there's no glitch at the wrong level.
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
  // Label on a new line, e.g. "P15 ": port digit then bit digit.
  uint8_t pin = candidatePins[current];
  Keyboard_write('\n');
  Keyboard_write('P');
  Keyboard_write('0' + pin / 10);
  Keyboard_write('0' + pin % 10);
  Keyboard_write(' ');
  testStart = millis();  // restart the pattern after typing
}

void setup() {
  bootEntryCheck();  // switch 1 held while plugging in -> USB bootloader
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
    if (s2 && current >= 0) {
      selectCandidate(current == 0 ? NUM_CANDIDATES - 1 : current - 1);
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

  delay(20);  // simple debounce
}
