/*
  LED driver for the macropad's two simple RGB LEDs. See ledControl.h for
  the pin and polarity config and for how to enable it.

  Each LED's R, G and B dies share one resistor, so only ONE channel per LED
  may be lit at a time (red would hog the current). Led_tick() gives each
  loop pass to one channel slot (R, G, B, R, ...); in that slot each LED
  lights the channel or not, so the two LEDs can show different colours.

  Brightness is 8-bit first-order sigma-delta per LED and channel: each slot
  visit adds the duty (0..255) to an accumulator and lights the channel on
  carry. Same resolution as 256-step PWM, but the on-visits are spread out
  evenly, so the pulse rate is (visit rate * duty / 256) instead of a fixed
  visit rate / 256. LED_MIN_DUTY bounds how sparse it can get.

  Colours, effects and animations are turned into the six duties every
  LED_RENDER_MS, LED1 on one pass and LED2 on the next (halves the slowest
  pass); every other pass costs a few adds and two port writes. Pins are written as P1/P3 latch masks (RMW instructions,
  so the switch inputs on the same ports are not disturbed).

  Build note: compiled as part of osu_macropad.ino, which #includes it with
  LED_CONTROL_IMPLEMENTATION defined; arduino-cli's separate compile of this
  file produces nothing. See "Why only one flag" in ledControl.h.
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

// Pin number (ch55xduino scheme, 17 = P1.7) -> its bit in P1 or P3, else 0.
#define LED_P1_BIT(p) (((p) >= 10 && (p) <= 17) ? (1U << (((p)-10) & 7)) : 0)
#define LED_P3_BIT(p) (((p) >= 30 && (p) <= 37) ? (1U << (((p)-30) & 7)) : 0)
#define LED_PIN_OK(p) ((p) < 0 || LED_P1_BIT(p) || LED_P3_BIT(p))
#if !(LED_PIN_OK(LED1_R_PIN) && LED_PIN_OK(LED1_G_PIN) &&                      \
      LED_PIN_OK(LED1_B_PIN) && LED_PIN_OK(LED2_R_PIN) &&                      \
      LED_PIN_OK(LED2_G_PIN) && LED_PIN_OK(LED2_B_PIN))
#error "LED pins must be -1 or on P1/P3 (10..17, 30..37), see ledControl.h"
#endif

#define LED_ALL_P1                                                             \
  (LED_P1_BIT(LED1_R_PIN) | LED_P1_BIT(LED1_G_PIN) | LED_P1_BIT(LED1_B_PIN) |  \
   LED_P1_BIT(LED2_R_PIN) | LED_P1_BIT(LED2_G_PIN) | LED_P1_BIT(LED2_B_PIN))
#define LED_ALL_P3                                                             \
  (LED_P3_BIT(LED1_R_PIN) | LED_P3_BIT(LED1_G_PIN) | LED_P3_BIT(LED1_B_PIN) |  \
   LED_P3_BIT(LED2_R_PIN) | LED_P3_BIT(LED2_G_PIN) | LED_P3_BIT(LED2_B_PIN))

#if LED_ACTIVE_HIGH
#define LED_PIN_OFF LOW
#define LED_ALL_OFF() (P1 &= (uint8_t)~LED_ALL_P1, P3 &= (uint8_t)~LED_ALL_P3)
#define LED_LIGHT(m1, m3) (P1 |= (m1), P3 |= (m3))
#else
#define LED_PIN_OFF HIGH
#define LED_ALL_OFF() (P1 |= LED_ALL_P1, P3 |= LED_ALL_P3)
#define LED_LIGHT(m1, m3) (P1 &= (uint8_t)~(m1), P3 &= (uint8_t)~(m3))
#endif

// Index [slot * 2 + led], slots R, G, B. Same layout as ledDuty/ledAcc.
static __code int8_t ledPins[6] = {LED1_R_PIN, LED2_R_PIN, LED1_G_PIN,
                                   LED2_G_PIN, LED1_B_PIN, LED2_B_PIN};
static __code uint8_t ledMaskP1[6] = {
    LED_P1_BIT(LED1_R_PIN), LED_P1_BIT(LED2_R_PIN), LED_P1_BIT(LED1_G_PIN),
    LED_P1_BIT(LED2_G_PIN), LED_P1_BIT(LED1_B_PIN), LED_P1_BIT(LED2_B_PIN)};
static __code uint8_t ledMaskP3[6] = {
    LED_P3_BIT(LED1_R_PIN), LED_P3_BIT(LED2_R_PIN), LED_P3_BIT(LED1_G_PIN),
    LED_P3_BIT(LED2_G_PIN), LED_P3_BIT(LED1_B_PIN), LED_P3_BIT(LED2_B_PIN)};

/* Colour tuning: RGB of every colour, 0..255 linear duty per channel, indexed
   by LED_COLOR_* for the solid colours. Tune by eye on the real pad
   (orange/pink/purple especially); the rainbow and gradients reuse these. */
#define LED_RGB(r, g, b)                                                       \
  {                                                                            \
    (r) * LED_GAIN_R / 16, (g)*LED_GAIN_G / 16, (b)*LED_GAIN_B / 16            \
  }
#define LED_PAL_VIOLET 10  // palette-only entries: not in the colour list,
#define LED_PAL_MAGENTA 11 // used by a gradient / the rainbow wheel
static __code uint8_t ledPalette[12][3] = {
    LED_RGB(0, 0, 0),       // off
    LED_RGB(255, 0, 0),     // red
    LED_RGB(255, 80, 0),    // orange
    LED_RGB(255, 255, 0),   // yellow
    LED_RGB(0, 255, 0),     // green
    LED_RGB(0, 255, 255),   // cyan
    LED_RGB(0, 0, 255),     // blue
    LED_RGB(140, 0, 255),   // purple
    LED_RGB(255, 40, 110),  // pink
    LED_RGB(255, 255, 255), // white
    LED_RGB(90, 0, 255),    // violet
    LED_RGB(255, 0, 255),   // magenta
};

// Palette entry for LED1 and LED2 of every non-rainbow list entry.
static __code uint8_t ledEntryPal[LED_COLOR_RAINBOW][2] = {
    {LED_COLOR_OFF, LED_COLOR_OFF},         {LED_COLOR_RED, LED_COLOR_RED},
    {LED_COLOR_ORANGE, LED_COLOR_ORANGE},   {LED_COLOR_YELLOW, LED_COLOR_YELLOW},
    {LED_COLOR_GREEN, LED_COLOR_GREEN},     {LED_COLOR_CYAN, LED_COLOR_CYAN},
    {LED_COLOR_BLUE, LED_COLOR_BLUE},       {LED_COLOR_PURPLE, LED_COLOR_PURPLE},
    {LED_COLOR_PINK, LED_COLOR_PINK},
    {LED_COLOR_WHITE, LED_COLOR_WHITE},     {LED_COLOR_RED, LED_COLOR_BLUE},
    {LED_COLOR_GREEN, LED_PAL_VIOLET},      {LED_COLOR_ORANGE, LED_COLOR_YELLOW},
};

// Rainbow key colours, one per sixth of the wheel; blended linearly between.
static __code uint8_t ledWheel[6] = {LED_COLOR_RED,   LED_COLOR_YELLOW,
                                     LED_COLOR_GREEN, LED_COLOR_CYAN,
                                     LED_COLOR_BLUE,  LED_PAL_MAGENTA};

// Breathing shape for the rising half, ((1 - cos) / 2)^2: a smooth fade
// that looks roughly even to the eye. 65 points, interpolated.
static __code uint8_t ledBreatheCurve[65] = {
    0,   0,   0,   0,   0,   0,   0,   0,   0,   1,   1,   1,   2,
    2,   3,   4,   5,   7,   9,   10,  13,  15,  18,  21,  24,  28,
    32,  37,  41,  46,  52,  58,  64,  70,  77,  84,  91,  98,  106,
    114, 122, 130, 138, 146, 154, 162, 170, 178, 186, 193, 200, 207,
    214, 220, 226, 231, 236, 240, 244, 247, 250, 252, 254, 255, 255};

// Brightness per menu level, of 255: about equal steps of perceived
// brightness (duty ~ ((n+1)/5)^2.2), so every level looks different.
static __code uint8_t ledLevelScale[LED_NUM_LEVELS] = {10, 34, 83, 156, 255};

// 65280 / fade time: maps ms since release to 0..255 without a division.
#define LED_FLASH_FADE_K ((uint16_t)(65280UL / LED_FLASH_FADE_MS))

static __xdata uint8_t ledShownColor = LED_COLOR_OFF;
static __xdata uint8_t ledShownLevel = 0;
static __xdata uint8_t ledShownEffect = LED_EFFECT_STEADY;
static __xdata uint8_t ledDuty[6]; // [slot * 2 + led], 0..255
static __xdata uint8_t ledAcc[6];  // sigma-delta accumulators
static __xdata uint8_t ledSlot = 0; // 0, 2, 4 = R, G, B
static __xdata uint8_t ledLastRender = 0;
static __xdata uint8_t ledRenderColor; // snapshot for LED2's render pass
static __xdata uint16_t ledRenderHue;
static __xdata uint8_t ledLed2Pending = 0;
static __xdata uint8_t ledKeyHeld = 0; // bit n: switch n+1 is down
static __xdata uint8_t ledKeyHit = 0;  // bit n: a press since the last render
static __xdata uint8_t ledFlashActive[2];
static __xdata uint16_t ledFlashAt[2]; // last render with that LED's key down
static __xdata uint16_t ledDemoAt = 0; // menu preview: last demo flash
static __xdata uint8_t ledDemoNext = 0; // LED the next demo flash lights
static __xdata uint16_t ledRenderNow;
static __xdata uint8_t ledRenderEffect;
static __xdata uint8_t ledRenderEnv; // shared envelope (steady / breathing)

void Led_init(void) {
  for (__data uint8_t i = 0; i < 6; i++) {
    __data int8_t pin = ledPins[i];
    if (pin >= 0) {
      // Latch "off" before switching to push-pull, so nothing glitches on.
      digitalWrite(pin, LED_PIN_OFF);
      pinMode(pin, OUTPUT);
    }
  }
}

void Led_show(uint8_t color, uint8_t level, uint8_t effect) {
  ledShownColor = color < LED_NUM_COLORS ? color : LED_COLOR_OFF;
  ledShownLevel = level <= LED_MAX_LEVEL ? level : LED_MAX_LEVEL;
  ledShownEffect = effect;
}

void Led_notifyKey(uint8_t keys) {
  ledKeyHit |= keys & (uint8_t)~ledKeyHeld;
  ledKeyHeld = keys;
}

// 8x8 -> 16 bit. Written this way SDCC emits one MUL AB instead of calling
// its 16-bit multiply routine.
#define LED_MUL8(a, b) ((uint16_t)((uint8_t)(a) * (uint8_t)(b)))
#define LED_MULHI(a, b) ((uint8_t)(LED_MUL8(a, b) >> 8))
// a + (b - a) * f / 256 without signed maths.
#define LED_LERP(a, b, f)                                                      \
  ((b) >= (a) ? (uint8_t)((a) + LED_MULHI((b) - (a), f))                       \
              : (uint8_t)((a)-LED_MULHI((a) - (b), f)))

static __xdata uint8_t ledRgb[3]; // colour of the LED being rendered
static __xdata uint8_t ledScale;  // its brightness, 0..255

// ledRgb times ledScale -> the duties of LED `led`.
static void ledStoreDuties(uint8_t led) {
  __data uint8_t ch, c, d;
  __data uint8_t k = ledScale;
  for (ch = 0; ch < 3; ch++) {
    c = ledRgb[ch];
    d = (uint8_t)((LED_MUL8(c, k) + c) >> 8);
    // Raise faint channels to the floor, but drop ones that round to 0: a
    // raised minor channel would shift the hue more than losing it does.
    if (d != 0 && d < LED_MIN_DUTY) {
      d = LED_MIN_DUTY;
    }
    ledDuty[led] = d;
    led += 2;
  }
}

static void ledLoadPalette(uint8_t pal) {
  __code uint8_t *p = ledPalette[pal];
  ledRgb[0] = p[0];
  ledRgb[1] = p[1];
  ledRgb[2] = p[2];
}

// h: position on the wheel, 65536 = one turn.
static void ledLoadWheel(uint16_t h) {
  __data uint16_t pos = h >> 4;
  __data uint8_t ch, f, sector, a, b;
  pos = (pos << 2) + (pos << 1); // * 6: sector in bits 12..14, fraction 4..11
  sector = (uint8_t)(pos >> 12);
  f = (uint8_t)(pos >> 4);
  __code uint8_t *pa = ledPalette[ledWheel[sector]];
  __code uint8_t *pb = ledPalette[ledWheel[sector == 5 ? 0 : sector + 1]];
  for (ch = 0; ch < 3; ch++) {
    a = pa[ch];
    b = pb[ch];
    ledRgb[ch] = LED_LERP(a, b, f);
  }
}

// Envelope 0..255 of the breathing effect at time now.
static uint8_t ledBreathe(uint16_t now) {
  __data uint16_t p = (uint16_t)(now * LED_BREATHE_SPEED) >> 6; // 0..1023
  __data uint8_t idx, a, b, f;
  if (p & 512) {
    p = 1023 - p; // falling half mirrors the rising one
  }
  idx = (uint8_t)(p >> 3);
  f = (uint8_t)(p << 5);
  a = ledBreatheCurve[idx];
  b = ledBreatheCurve[idx + 1];
  return LED_BREATHE_MIN + LED_MULHI(LED_LERP(a, b, f), 255 - LED_BREATHE_MIN);
}

// Envelope 0..255 of the flash effect for one LED: glow, full while its key
// is down, then a fade back to the glow.
static uint8_t ledFlash(uint8_t led) {
  __data uint16_t since = ledRenderNow - ledFlashAt[led];
  __data uint8_t lin;
  if (!ledFlashActive[led]) {
    return LED_FLASH_GLOW;
  }
  lin = 255 - (uint8_t)((since * LED_FLASH_FADE_K) >> 8); // since < fade time
  return LED_FLASH_GLOW + LED_MULHI(LED_MULHI(lin, lin), 255 - LED_FLASH_GLOW);
}

// Brightness of one LED this frame, then its duties.
static void ledFinishLed(uint8_t led) {
  __data uint8_t env = ledRenderEnv;
  __data uint8_t k;
  if (ledRenderEffect == LED_EFFECT_FLASH) {
    env = ledFlash(led);
  }
  k = ledLevelScale[ledShownLevel];
  ledScale = (uint8_t)((LED_MUL8(k, env) + k) >> 8); // k * env / 255
  ledStoreDuties(led);
}

// Flash state, shared envelope and LED1's colour and duties.
static void ledRenderLed1(uint16_t now) {
  __data uint8_t color = ledShownColor;
  __data uint8_t effect = ledShownEffect & (uint8_t)~LED_EFFECT_DEMO;
  __data uint8_t led, bit;

  ledRenderNow = now;
  for (led = 0; led < 2; led++) {
    bit = (uint8_t)(1 << led);
    if ((ledKeyHit | ledKeyHeld) & bit) {
      ledFlashAt[led] = now;
      ledFlashActive[led] = 1;
    } else if (ledFlashActive[led] &&
               (uint16_t)(now - ledFlashAt[led]) >= LED_FLASH_FADE_MS) {
      ledFlashActive[led] = 0;
    }
  }
  ledKeyHit = 0;

  // Menu preview: the demo flash alternates between the LEDs.
  if ((ledShownEffect & LED_EFFECT_DEMO) &&
      (uint16_t)(now - ledDemoAt) >= LED_FLASH_DEMO_MS / 2) {
    ledDemoAt = now;
    ledFlashAt[ledDemoNext] = now;
    ledFlashActive[ledDemoNext] = 1;
    ledDemoNext ^= 1;
  }

  if (LED_IS_RAINBOW(color)) {
    effect = LED_EFFECT_STEADY;
  }
  ledRenderEffect = effect;
  ledRenderEnv = (effect == LED_EFFECT_BREATHE) ? ledBreathe(now) : 255;
  ledRenderColor = color;

  if (LED_IS_RAINBOW(color)) {
    ledRenderHue = now * (color == LED_COLOR_RAINBOW ? LED_RAINBOW_SPEED
                                                     : LED_RAINBOW_SLOW_SPEED);
    ledLoadWheel(ledRenderHue);
  } else {
    ledLoadPalette(ledEntryPal[color][0]);
  }
  ledFinishLed(0);
}

static void ledRenderLed2(void) {
  if (LED_IS_RAINBOW(ledRenderColor)) {
    ledLoadWheel(ledRenderHue - LED_RAINBOW_LED2_OFFSET);
  } else {
    ledLoadPalette(ledEntryPal[ledRenderColor][1]);
  }
  ledFinishLed(1);
}

void Led_tick(uint16_t now) {
  __data uint8_t i, d, a, m1, m3;

  // Everything dark first: never two channels of one LED lit at once. The
  // occasional slow render pass below then happens while dark.
  LED_ALL_OFF();

  if (ledLed2Pending) {
    ledLed2Pending = 0;
    ledRenderLed2();
  } else if ((uint8_t)((uint8_t)now - ledLastRender) >= LED_RENDER_MS) {
    ledLastRender = (uint8_t)now;
    ledRenderLed1(now);
    ledLed2Pending = 1;
  }

  i = ledSlot + 2;
  if (i >= 6) {
    i = 0;
  }
  ledSlot = i;

  m1 = 0;
  m3 = 0;
  d = ledDuty[i];
  a = ledAcc[i] + d;
  ledAcc[i] = a;
  if (a < d) { // carry out of the accumulator: light this visit
    m1 = ledMaskP1[i];
    m3 = ledMaskP3[i];
  }
  i++;
  d = ledDuty[i];
  a = ledAcc[i] + d;
  ledAcc[i] = a;
  if (a < d) {
    m1 |= ledMaskP1[i];
    m3 |= ledMaskP3[i];
  }
  LED_LIGHT(m1, m3);
}

/* ---------------- Persistent settings (CH552 DataFlash) ----------------
   Layout (eeprom addresses 0..127 are valid; this uses 0..3):
     0: magic byte, LED_EEPROM_MAGIC (v1.0.0 used 0xA7 with a different
        layout; that now reads as "nothing stored")
     1: (level << 4) | colour
     2: effect
     3: ~(byte1 + byte2), integrity check
   Anything that fails to validate means "nothing stored" and the caller
   uses the defaults, so a power loss mid-save never gives garbage.
   DataFlash is rated for ~10k writes per byte; only changed bytes are
   written, and only on an explicit save.
*/
#define LED_EEPROM_ADDR_MAGIC 0
#define LED_EEPROM_ADDR_DATA 1
#define LED_EEPROM_ADDR_EFFECT 2
#define LED_EEPROM_ADDR_CHECK 3
#define LED_EEPROM_MAGIC 0x5C

static void ledEepromUpdate(uint8_t addr, uint8_t val) {
  if (eeprom_read_byte(addr) != val) {
    eeprom_write_byte(addr, val);
  }
}

uint16_t Led_loadSettings(void) {
  if (eeprom_read_byte(LED_EEPROM_ADDR_MAGIC) != LED_EEPROM_MAGIC) {
    return LED_SETTINGS_NONE;
  }
  __data uint8_t packed = eeprom_read_byte(LED_EEPROM_ADDR_DATA);
  __data uint8_t effect = eeprom_read_byte(LED_EEPROM_ADDR_EFFECT);
  __data uint8_t check = eeprom_read_byte(LED_EEPROM_ADDR_CHECK);
  if ((uint8_t) ~(uint8_t)(packed + effect) != check) {
    return LED_SETTINGS_NONE;
  }
  if (LED_SETTINGS_COLOR(packed) >= LED_NUM_COLORS ||
      LED_SETTINGS_LEVEL(packed) >= LED_NUM_LEVELS ||
      effect >= LED_NUM_EFFECTS) {
    return LED_SETTINGS_NONE;
  }
  return ((uint16_t)effect << 8) | packed;
}

void Led_saveSettings(uint8_t color, uint8_t level, uint8_t effect) {
  __data uint8_t packed = (uint8_t)((level & 0x0F) << 4) | (color & 0x0F);
  ledEepromUpdate(LED_EEPROM_ADDR_MAGIC, LED_EEPROM_MAGIC);
  ledEepromUpdate(LED_EEPROM_ADDR_DATA, packed);
  ledEepromUpdate(LED_EEPROM_ADDR_EFFECT, effect);
  ledEepromUpdate(LED_EEPROM_ADDR_CHECK, (uint8_t) ~(uint8_t)(packed + effect));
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
