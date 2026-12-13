/*
  Loop-rate probe for the osu! macropad firmware.

  Runs the REAL firmware (firmware/osu_macropad/osu_macropad.ino is
  #included, its setup()/loop() renamed) and counts main-loop passes per
  second. 10 s after plug-in it types one line per second, 10 lines in all:
    loops/s 31234
  Open a text editor first and leave the switches alone while it types.
  The count covers whole seconds of normal running; the time spent typing
  is not counted. The probe itself adds ~11 instructions per pass, i.e. it
  reads ~7% low for the minimal build and ~3% low for the LED build.

  The firmware folder must be on the include path, so build with (from the
  repo root; add -DENABLE_RGB_LEDS for the LED build):
    scripts/build.sh tool tools/loop_rate_probe "-I$PWD/firmware/osu_macropad"
  The LED build measures whatever LED setting is saved on the pad; select a
  rainbow first for the slowest case.

  cli board options: usb_settings=user148
*/

#define setup firmwareSetup
#define loop firmwareLoop
#include "osu_macropad.ino"
#undef setup
#undef loop

#define PROBE_START_MS 10000
#define PROBE_REPORTS 10

static __data uint16_t probePassesLo = 0; // __data: cheap increment
static uint16_t probePassesHi = 0;
static unsigned long probeWindowStart = 0;
static uint8_t probeReports = 0;

static void probeType(unsigned long v) {
  char digits[11];
  uint8_t n = 0;
  Keyboard_print("loops/s ");
  do {
    digits[n++] = '0' + (char)(v % 10);
    v /= 10;
  } while (v != 0);
  while (n != 0) {
    Keyboard_write(digits[--n]);
  }
  // Space first: editors with word completion pop up a suggestion after
  // a few identical lines, and Enter would accept it instead of breaking
  // the line. A space closes the popup.
  Keyboard_write(' ');
  Keyboard_write('\n');
}

void setup() {
  firmwareSetup();
  probeWindowStart = millis();
}

void loop() {
  firmwareLoop();
  if (++probePassesLo == 0) {
    probePassesHi++;
  }
  if ((probePassesLo & 0xFF) != 0) {
    return; // check the clock only every 256 passes
  }
  unsigned long elapsed = millis() - probeWindowStart;
  if (elapsed < 1000) {
    return;
  }
  unsigned long passes = ((unsigned long)probePassesHi << 16) | probePassesLo;
  if (probeReports < PROBE_REPORTS && millis() >= PROBE_START_MS) {
    probeType(passes * 1000UL / elapsed);
    probeReports++;
  }
  probePassesLo = 0;
  probePassesHi = 0;
  probeWindowStart = millis(); // restart after typing, so typing isn't counted
}
