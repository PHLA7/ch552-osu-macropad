#ifndef __LED_CONTROL_H__
#define __LED_CONTROL_H__

/*
  LED driver for the macropad's two simple (non-addressable) RGB LEDs.

  Optional feature (v1.0.0, extended in v1.1.0). It is compiled in only when
  ENABLE_RGB_LEDS is defined. Without it this header adds no code, and the
  minimal firmware builds to exactly the same image as v0.1.1.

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
   LED2_* at -1 (gradients and the rainbow offset then show LED1's half).
   Pins must be on P1 or P3: the driver writes the port latches directly.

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

/* Per-channel gain, 0..16 (16 = full). Each LED's dies share one resistor
   and are lit one at a time, so their brightness differs; lower a gain until
   white looks white. Applied to the colour tables at compile time. */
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

// Colour list, in the order colour-select mode cycles through it. The RGB
// values are in ledPalette[] in ledControl.c.
#define LED_COLOR_OFF 0
#define LED_COLOR_RED 1
#define LED_COLOR_ORANGE 2
#define LED_COLOR_YELLOW 3
#define LED_COLOR_GREEN 4
#define LED_COLOR_CYAN 5
#define LED_COLOR_BLUE 6
#define LED_COLOR_PURPLE 7
#define LED_COLOR_PINK 8
#define LED_COLOR_WHITE 9
#define LED_COLOR_GRAD_RED_BLUE 10      // LED1 red, LED2 blue
#define LED_COLOR_GRAD_GREEN_VIOLET 11  // LED1 green, LED2 violet
#define LED_COLOR_GRAD_ORANGE_YELLOW 12 // LED1 orange, LED2 yellow
#define LED_COLOR_RAINBOW 13
#define LED_COLOR_RAINBOW_SLOW 14
#define LED_NUM_COLORS 15
#define LED_IS_RAINBOW(c) ((c) >= LED_COLOR_RAINBOW)

// Effects. Rainbows ignore the effect (they are the animation).
#define LED_EFFECT_STEADY 0
#define LED_EFFECT_BREATHE 1
#define LED_EFFECT_FLASH 2 // dim glow; each LED lights to full on its own switch
#define LED_NUM_EFFECTS 3
#define LED_EFFECT_DEMO 0x80 // OR into the effect for the menu preview

// Brightness levels 0..4, spaced roughly evenly to the eye (the scale per
// level is ledLevelScale[] in ledControl.c). Level 0 is the dimmest visible
// setting, not off ("off" is a colour).
#define LED_NUM_LEVELS 5
#define LED_MAX_LEVEL 4

// Animation tunables. Speeds are "per 65.536 s" so millis() wraps cleanly.
#ifndef LED_RAINBOW_SPEED
#define LED_RAINBOW_SPEED 16 // wheel turns per 65.536 s: 4.1 s per turn
#endif
#ifndef LED_RAINBOW_SLOW_SPEED
#define LED_RAINBOW_SLOW_SPEED 4 // 16.4 s per turn
#endif
#ifndef LED_RAINBOW_LED2_OFFSET
#define LED_RAINBOW_LED2_OFFSET 21845 // LED2 lags LED1 by 1/3 turn (65536 = 1)
#endif
#ifndef LED_BREATHE_SPEED
#define LED_BREATHE_SPEED 22 // breaths per 65.536 s: 2.98 s per breath
#endif
#ifndef LED_BREATHE_MIN
#define LED_BREATHE_MIN 24 // breathing trough, of 255
#endif
#ifndef LED_FLASH_GLOW
#define LED_FLASH_GLOW 43 // flash effect idle glow, of 255 (~17%)
#endif
#ifndef LED_FLASH_FADE_MS
#define LED_FLASH_FADE_MS 200 // fade-out after the last key is released
#endif
#ifndef LED_FLASH_DEMO_MS
#define LED_FLASH_DEMO_MS 1000 // menu preview: each LED gets a demo flash this often, alternating
#endif
#ifndef LED_MIN_DUTY
#define LED_MIN_DUTY 4 // floor for a lit channel, of 255: dimmer pulses get too sparse (flicker)
#endif
#define LED_RENDER_MS 4 // recompute the duties this often (250 Hz)

// Led_loadSettings() returns colour | level << 4 | effect << 8, or
// LED_SETTINGS_NONE if nothing valid is stored.
#define LED_SETTINGS_NONE 0xFFFF
#define LED_SETTINGS_COLOR(s) ((uint8_t)(s)&0x0F)
#define LED_SETTINGS_LEVEL(s) ((uint8_t)(s) >> 4)
#define LED_SETTINGS_EFFECT(s) ((uint8_t)((s) >> 8))

#ifdef __cplusplus
extern "C" {
#endif

// Configure the LED pins as outputs, driven to "off".
void Led_init(void);

// Choose what the LEDs show (takes effect within LED_RENDER_MS). Cheap enough
// to call on every loop pass.
void Led_show(uint8_t color, uint8_t level, uint8_t effect);

// Record a debounced switch edge for the flash effect. `keys` has bit 0 set
// while switch 1 is down and bit 1 while switch 2 is down (LED1 follows
// switch 1, LED2 follows switch 2). Call it after the Keyboard_press/release,
// never before. Only stores two small bitmasks.
void Led_notifyKey(uint8_t keys);

// One step of the LED multiplexing, once per main-loop pass. Never blocks.
// `now` is millis(), truncated.
void Led_tick(uint16_t now);

// Persistent settings in the CH552 DataFlash (eeprom_* API).
uint16_t Led_loadSettings(void);
// Writes only the bytes that differ from what's already stored.
void Led_saveSettings(uint8_t color, uint8_t level, uint8_t effect);

#ifdef __cplusplus
} // extern "C"
#endif

#endif // ENABLE_RGB_LEDS

#endif // __LED_CONTROL_H__
