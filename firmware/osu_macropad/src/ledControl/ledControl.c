/*
  LED driver for the macropad's two simple RGB LEDs. See ledControl.h for
  the pin and polarity config and for how to enable it.

  Brightness: software PWM, no hardware PWM. The CH552 has only two
  hardware PWM outputs, and up to 6 LED channels need driving.

  Colour mixing: time-multiplexed, ONE channel on at a time. The R, G and
  B dies of each LED share a single current-limiting resistor on the
  common anode, so lighting two at once lets the lowest-voltage die
  (red) take nearly all the current and the others barely glow. Each
  Led_tick() call therefore turns the previous channel off and moves to
  the next one (R, G, B, R, ...). The channel in the current slot is
  switched on only if the colour includes it and its duty beats the PWM
  phase. The phase counter (4 bits, 0..15) advances once per full R-G-B
  round, so one round is 3 ticks and the PWM frequency is the loop rate
  / 48, still far above visible flicker. Peak brightness is about a
  third of what the LEDs could do with separate resistors.

  Per-channel duty = (level+1) * gain / 16, clamped to at least 1 for a
  lit channel, where gain (LED_GAIN_R/G/B in ledControl.h, 0..16)
  balances the dies against each other. Led_tick() runs once per
  main-loop pass and never waits, so switch-polling latency isn't
  affected.

  Build note: this file is compiled as part of osu_macropad.ino, which
  #includes it with LED_CONTROL_IMPLEMENTATION defined. arduino-cli also
  compiles every .c under src/ on its own, and that separate compile
  deliberately produces nothing. See "Why only one flag" in ledControl.h.
*/

#include "ledControl.h"

#if defined(ENABLE_RGB_LEDS) && defined(LED_CONTROL_IMPLEMENTATION)

#if (LED1_R_PIN < 0) && (LED1_G_PIN < 0) && (LED1_B_PIN < 0) &&                \
    (LED2_R_PIN < 0) && (LED2_G_PIN < 0) && (LED2_B_PIN < 0)
#warning "ENABLE_RGB_LEDS is set but no LED pins are configured in src/ledControl/ledControl.h -- LEDs will stay dark until you fill them in (run tools/led_pin_discovery)"
#endif

// clang-format off
#include <Arduino.h>
// clang-format on

#if LED_ACTIVE_HIGH
#define LED_PIN_ON HIGH
#define LED_PIN_OFF LOW
#else
#define LED_PIN_ON LOW
#define LED_PIN_OFF HIGH
#endif

#define LED_CH_R 0x01
#define LED_CH_G 0x02
#define LED_CH_B 0x04

// [channel][led], channel order R, G, B. -1 = not connected.
static __code int8_t ledPins[3][2] = {
    {LED1_R_PIN, LED2_R_PIN},
    {LED1_G_PIN, LED2_G_PIN},
    {LED1_B_PIN, LED2_B_PIN},
};

// Indexed by LED_COLOR_*; bitmask of LED_CH_* channels that are lit.
static __code uint8_t ledColorMasks[LED_NUM_COLORS] = {
    0,                             // off
    LED_CH_R,                      // red
    LED_CH_G,                      // green
    LED_CH_B,                      // blue
    LED_CH_R | LED_CH_G,           // yellow
    LED_CH_G | LED_CH_B,           // cyan
    LED_CH_R | LED_CH_B,           // magenta
    LED_CH_R | LED_CH_G | LED_CH_B // white
};

// Per-channel gain, 0..16 (16 = full). See LED_GAIN_* in ledControl.h.
static __code uint8_t ledGain[3] = {LED_GAIN_R, LED_GAIN_G, LED_GAIN_B};
static __code uint8_t ledChannelBit[3] = {LED_CH_R, LED_CH_G, LED_CH_B};

static __xdata uint8_t ledShownColor = LED_COLOR_OFF;
static __xdata uint8_t ledShownLevel = 0;
static __xdata uint8_t ledPwmPhase = 0;
static __xdata uint8_t ledSlot = 0;   // channel (0=R,1=G,2=B) owning this tick
static __xdata uint8_t ledSlotOn = 0; // is that channel's pin currently ON?

static void ledWriteChannel(uint8_t ch, uint8_t on) {
  __data uint8_t level = on ? LED_PIN_ON : LED_PIN_OFF;
  __data int8_t pin = ledPins[ch][0];
  if (pin >= 0) {
    digitalWrite(pin, level);
  }
  pin = ledPins[ch][1];
  if (pin >= 0) {
    digitalWrite(pin, level);
  }
}

void Led_init(void) {
  for (__data uint8_t ch = 0; ch < 3; ch++) {
    for (__data uint8_t led = 0; led < 2; led++) {
      __data int8_t pin = ledPins[ch][led];
      if (pin >= 0) {
        // Set the output latch to "off" before switching the pin to
        // push-pull, so the LED doesn't glitch on at boot.
        digitalWrite(pin, LED_PIN_OFF);
        pinMode(pin, OUTPUT);
      }
    }
  }
  ledSlot = 0;
  ledSlotOn = 0;
  ledPwmPhase = 0;
}

void Led_show(uint8_t color, uint8_t level) {
  if (color >= LED_NUM_COLORS) {
    color = LED_COLOR_OFF;
  }
  if (level > LED_MAX_LEVEL) {
    level = LED_MAX_LEVEL;
  }
  ledShownColor = color;
  ledShownLevel = level;
}

void Led_tick(void) {
  // Blank the previous channel first, so two channels are never on at once.
  if (ledSlotOn) {
    ledWriteChannel(ledSlot, 0);
    ledSlotOn = 0;
  }

  ledSlot++;
  if (ledSlot >= 3) {
    ledSlot = 0;
    ledPwmPhase = (ledPwmPhase + 1) & 0x0F;
  }

  if (ledColorMasks[ledShownColor] & ledChannelBit[ledSlot]) {
    __data uint8_t duty =
        (uint8_t)(((uint8_t)(ledShownLevel + 1) * ledGain[ledSlot]) >> 4);
    if (duty == 0 && ledGain[ledSlot] != 0) {
      duty = 1;
    }
    if (duty > ledPwmPhase) {
      ledWriteChannel(ledSlot, 1);
      ledSlotOn = 1;
    }
  }
}

/* ---------------- Persistent settings (CH552 DataFlash) ----------------
   Layout (eeprom addresses 0..127 are valid; this uses 0..2):
     0: magic byte, marks the data as written by this firmware (rather
        than left over from the stock firmware or uninitialised)
     1: packed settings, (level << 4) | color
     2: bitwise inverse of byte 1, as an integrity check
   If anything fails to validate, Led_loadSettings() reports "none" and
   the caller falls back to defaults. A power loss between the writes of
   bytes 1 and 2 therefore just means the defaults come back, never a
   garbage colour.

   DataFlash is rated for ~10k writes per byte. Writes happen only on an
   explicit save, and each byte is written only if its value differs
   from what's already stored.
*/
#define LED_EEPROM_ADDR_MAGIC 0
#define LED_EEPROM_ADDR_DATA 1
#define LED_EEPROM_ADDR_CHECK 2
#define LED_EEPROM_MAGIC 0xA7

static void ledEepromUpdate(uint8_t addr, uint8_t val) {
  if (eeprom_read_byte(addr) != val) {
    eeprom_write_byte(addr, val);
  }
}

uint8_t Led_loadSettings(void) {
  if (eeprom_read_byte(LED_EEPROM_ADDR_MAGIC) != LED_EEPROM_MAGIC) {
    return LED_SETTINGS_NONE;
  }
  __data uint8_t packed = eeprom_read_byte(LED_EEPROM_ADDR_DATA);
  __data uint8_t check = eeprom_read_byte(LED_EEPROM_ADDR_CHECK);
  if ((uint8_t)(~packed) != check) {
    return LED_SETTINGS_NONE;
  }
  if (LED_SETTINGS_COLOR(packed) >= LED_NUM_COLORS) {
    return LED_SETTINGS_NONE;
  }
  return packed;
}

void Led_saveSettings(uint8_t color, uint8_t level) {
  __data uint8_t packed =
      (uint8_t)((level & 0x0F) << 4) | (color & 0x0F);
  ledEepromUpdate(LED_EEPROM_ADDR_MAGIC, LED_EEPROM_MAGIC);
  ledEepromUpdate(LED_EEPROM_ADDR_DATA, packed);
  ledEepromUpdate(LED_EEPROM_ADDR_CHECK, (uint8_t)(~packed));
}

#else

#if defined(LED_ENABLED_FROM_COMMAND_LINE) && !defined(LED_CONTROL_IMPLEMENTATION)
// A -DENABLE_RGB_LEDS on the command line reached the plain-C compile
// step (compiler.c.extra_flags). That step never builds the feature, so
// remind the user where the flag actually has to go. Harmless if it's in
// compiler.cpp.extra_flags too.
#warning "compiler.c.extra_flags does not enable the LED feature -- make sure -DENABLE_RGB_LEDS is (also) in compiler.cpp.extra_flags, see README"
#endif

// Feature disabled, or this is arduino-cli's standalone compile of the
// file: keep it a valid, non-empty C translation unit that generates no
// code or data.
typedef int ledControlEmptyTranslationUnit;

#endif // ENABLE_RGB_LEDS && LED_CONTROL_IMPLEMENTATION
