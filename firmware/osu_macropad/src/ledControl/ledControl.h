#ifndef __LED_CONTROL_H__
#define __LED_CONTROL_H__

/*
  LED driver for the macropad's two simple (non-addressable) RGB LEDs.

  Optional feature (v2). It is compiled in only when ENABLE_RGB_LEDS is
  defined. Without it this header adds no code, and the minimal firmware
  builds to exactly the same image as v1.1.

  How to enable it (pick ONE):
    - arduino-cli (preferred):
        --build-property "compiler.cpp.extra_flags=-DENABLE_RGB_LEDS"
      ch55xduino compiles the .ino through its "cpp" recipe (it's still
      SDCC and plain C), so compiler.cpp.extra_flags is the property that
      reaches it. compiler.c.extra_flags on its own does nothing here.
      Do NOT use build.extra_flags: the usb_settings=user148 menu already
      sets it to -DUSER_USB_RAM=148, and overriding it breaks the build.
    - Arduino IDE (no per-sketch compiler flags): uncomment the #define
      below.

  Why only one flag: the driver (ledControl.c) is compiled into the
  .ino's own translation unit (the .ino #includes it with
  LED_CONTROL_IMPLEMENTATION defined). arduino-cli's separate compile of
  ledControl.c always produces nothing. So the sketch and the driver
  can't end up disagreeing about the flag. If they could, a half-applied
  flag would link calls to functions that were never compiled: SDCC's
  linker only warns about that, and the result is a firmware that
  resets in a loop.
*/
#ifdef ENABLE_RGB_LEDS
#define LED_ENABLED_FROM_COMMAND_LINE // only used for a build hint in ledControl.c
#endif
// #define ENABLE_RGB_LEDS

/* ======================================================================
   HARDWARE CONFIG: fill in after running tools/led_pin_discovery
   ======================================================================
   Pin numbers use ch55xduino's scheme (port digit then bit digit), e.g.
   P1.5 -> 15, P3.4 -> 34. P1.1 (SOP-16 pin 9) is pin 11. Pins used on
   this board: 11, 17, 30, 31, 33, 34.

   Leave a channel at -1 if it isn't connected. If both LEDs share their
   R/G/B pins (wired in parallel), fill in LED1_* only and leave every
   LED2_* at -1. Both LEDs always show the same colour, so the two sets
   of pins are driven identically.

   Results on the real board (tools/led_pin_discovery, then
   tools/led2_red_hunt):
     P17 -> LED1 red      P30 -> LED1 blue     P31 -> LED1 green
     P11 -> LED2 red      P33 -> LED2 green    P34 -> LED2 blue
   P11 (P1.1, SOP-16 pin 9) is not in the candidate list above: the
   first discovery pass skipped it, which is why LED2's red looked
   missing.
*/
#define LED1_R_PIN 17
#define LED1_G_PIN 31
#define LED1_B_PIN 30
#define LED2_R_PIN 11
#define LED2_G_PIN 33
#define LED2_B_PIN 34

/* Per-channel gain, 0..16 (16 = full brightness). The three dies of an LED
   share one resistor and are lit one at a time, so each channel's current
   and efficiency differ; lower a gain to dim a channel that dominates the
   mix (typically green or blue) until white looks white. A gain of 0
   disables the channel. Tune by eye. */
#ifndef LED_GAIN_R
#define LED_GAIN_R 16
#endif
#ifndef LED_GAIN_G
#define LED_GAIN_G 16
#endif
#ifndef LED_GAIN_B
#define LED_GAIN_B 16
#endif

/* Polarity: which pin level turns a colour ON.
     1 = active-HIGH: driving the pin HIGH lights the LED (common-cathode
         LEDs, cathode to GND). In led_pin_discovery this shows up as the
         LONG STEADY glow.
     0 = active-LOW: driving the pin LOW lights the LED (common-anode LEDs,
         anode to VCC). In led_pin_discovery this shows up as the THREE
         QUICK BLINKS.

   Confirmed on the real board: all 5 found channels lit on the
   three-quick-blinks phase, i.e. active-LOW / common-anode.
*/
#define LED_ACTIVE_HIGH 0

/* ====================================================================== */

#ifdef ENABLE_RGB_LEDS

// clang-format off
#include <stdint.h>
// clang-format on

// Colour indices, in the order the colour-select mode cycles through them.
#define LED_COLOR_OFF 0
#define LED_COLOR_RED 1
#define LED_COLOR_GREEN 2
#define LED_COLOR_BLUE 3
#define LED_COLOR_YELLOW 4
#define LED_COLOR_CYAN 5
#define LED_COLOR_MAGENTA 6
#define LED_COLOR_WHITE 7
#define LED_NUM_COLORS 8

// Brightness levels 0..15. Level n is a software-PWM duty cycle of
// (n+1)/16. Level 0 is the dimmest visible setting, not off ("off" is a
// colour), and level 15 is fully on.
#define LED_NUM_LEVELS 16
#define LED_MAX_LEVEL 15

// Led_loadSettings() returns the saved colour and level packed into one
// byte (level in the high nibble, colour in the low nibble), or
// LED_SETTINGS_NONE if nothing valid is stored.
#define LED_SETTINGS_NONE 0xFF
#define LED_SETTINGS_COLOR(packed) ((packed)&0x0F)
#define LED_SETTINGS_LEVEL(packed) ((packed) >> 4)

#ifdef __cplusplus
extern "C" {
#endif

// Configure the LED pins as outputs, driven to "off".
void Led_init(void);

// Choose what the LEDs show. Takes effect on the next Led_tick(). Cheap
// enough to call on every loop pass.
void Led_show(uint8_t color, uint8_t level);

// Advance the software PWM by one step. Call this once per main-loop pass.
// It never blocks, and it only touches a GPIO when that channel's on/off
// state actually changes.
void Led_tick(void);

// Persistent settings in the CH552 DataFlash (eeprom_* API).
uint8_t Led_loadSettings(void);
// Writes only the bytes that differ from what's already stored, so saving
// unchanged settings costs no flash write cycles.
void Led_saveSettings(uint8_t color, uint8_t level);

#ifdef __cplusplus
} // extern "C"
#endif

#endif // ENABLE_RGB_LEDS

#endif // __LED_CONTROL_H__
