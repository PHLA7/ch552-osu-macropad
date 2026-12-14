/*
  osu! 2-key macropad firmware

  Custom replacement firmware for a CH552G-based 2-key USB macropad,
  written to avoid relying on the original (unknown-provenance) stock
  firmware. Two buttons send held keyboard keypresses (not single taps),
  which matters for rhythm games like osu! where notes can be held.

  Wiring (determined empirically with a pin-discovery sketch, see
  tools/pin_discovery):
    Switch 1 -> P3.2 (pin number 32) -> sends 'z' (SWITCH1_KEYS)
    Switch 2 -> P1.4 (pin number 14) -> sends 'x' (SWITCH2_KEYS)

  Both switches are wired to pull their pin to GND when pressed, so we
  use the internal pull-up and treat LOW as "pressed".

  Input-latency notes (v0.1.1):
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

  Programming mode without opening the pad (v1.2.0):
    Holding switch 1 while plugging in starts the chip's USB bootloader
    instead of this firmware, so a new version can be flashed without the
    D+ resistor trick. See src/bootEntry/bootEntry.h.

  Optional RGB LED feature (v1.1.0), compile-time opt-in:
    Built WITHOUT ENABLE_RGB_LEDS (the default), no LED code is compiled
    in and the key handling is the same as v0.1.1. Built WITH it, a two-button gesture menu sets a colour
    (solid, gradient or rainbow), a brightness and an effect, and saves
    them to DataFlash. See "LED settings menu" below and README.md. The
    LED pins and polarity are set in src/ledControl/ledControl.h.

  cli board options: usb_settings=user148
*/

#ifndef USER_USB_RAM
#error "This example needs to be compiled with a USER USB setting"
#endif

#include "src/userUsbHidKeyboard/USBHIDKeyboard.h"
// Always included: it holds the optional in-source ENABLE_RGB_LEDS switch.
// With the feature off it declares nothing and generates no code.
#include "src/ledControl/ledControl.h"
// After ledControl.h: uses its LED pins for the red "programming mode" blink.
#include "src/bootEntry/bootEntry.h"  // hold switch 1 at plug-in: programming mode
#ifdef ENABLE_RGB_LEDS
// The LED driver is compiled into THIS translation unit, so one
// ENABLE_RGB_LEDS flag controls both sides consistently. See "Why only
// one flag" in src/ledControl/ledControl.h.
#define LED_CONTROL_IMPLEMENTATION
#include "src/ledControl/ledControl.c"
#endif

#define SWITCH1_PIN 32  // P3.2
#define SWITCH2_PIN 14  // P1.4

// Keys each switch sends: compile-time defaults SWITCH1_KEYS / SWITCH2_KEYS
// ('z' / 'x'; one key or a combo of up to 4, e.g.
// -DSWITCH2_KEYS="KEY_LEFT_CTRL,'c'"), overridden by a key record the
// flash script can store in DataFlash. See src/keyMap/keyMap.h and
// "Custom keys" in README.md.
#include "src/keyMap/keyMap.h"

// Minimum time between accepted transitions on the SAME pin. Mechanical/
// membrane switch bounce typically settles well under this.
#define LOCKOUT_MS 5

bool switch1Pressed = false;
bool switch2Pressed = false;
unsigned long switch1LastChange = 0;
unsigned long switch2LastChange = 0;

#ifdef ENABLE_RGB_LEDS
/* ======================================================================
   LED settings menu (only compiled with ENABLE_RGB_LEDS)
   ======================================================================

   Spec: hold both switches together for a while to enter colour-select
   mode. Single presses of SW1/SW2 cycle through the colour list (solid
   colours, gradients, rainbows). Hold both again for brightness-select
   (5 levels), again for effect-select (steady, breathing, flash on
   keypress; skipped for rainbows, which are their own animation), and
   once more to save and return to normal. Entering page N flashes the
   LEDs red N times; saving gives one long red flash.

     NORMAL --(chord, ENTER)--> COLOR --(chord)--> BRIGHTNESS --(chord)--> EFFECT --(chord)--> save, NORMAL
        ^                         |                     |   (rainbow: save)          |
        +------------- idle LED_MENU_TIMEOUT_MS: discard edits, no save -------------+

   "Chord" means both switches held down at the same time,
   continuously, for the hold time. It fires once, at the moment the
   hold time is reached, while both switches are still down. The user
   holds both until the LEDs flash red, then lets go.

   Telling the entry gesture apart from gameplay (NORMAL mode only):
   both keys held down at once is completely normal in osu! (overlapping
   sliders and streams, mania-style chords). In NORMAL mode the chord is
   therefore only "armed" if ALL of these hold:
     1. Quiet before: both switches were released for at least
        LED_MENU_QUIET_MS before the first of the two went down. During
        active play there's almost never a 500 ms gap followed by a
        chord, so mid-stream overlaps are rejected outright.
     2. Near-simultaneous: the second switch went down within
        LED_MENU_CHORD_WINDOW_MS of the first. This rejects holding one
        key for a slider and then pressing the other.
     3. Held: both stay down, with no release at all, for
        LED_MENU_ENTER_HOLD_MS (1000 ms). Any release, even a bounce
        that passes debounce, disarms it.
   1000 ms is the top of the 0.5-1 s range: long enough that accidental
   overlaps never reach it, short enough to be comfortable on purpose.
   Remaining risk: a deliberate both-keys-down hold of more than 1 s that
   starts after a 0.5 s pause (e.g. someone who slams both keys for a
   whole spinner). If that's your play style, raise
   LED_MENU_ENTER_HOLD_MS.

   Key forwarding (no added latency, no stray keys while configuring):
     - In NORMAL mode, keypresses go to USB immediately, exactly as in
       v0.1.1. The firmware can't know a chord is coming, and holding key
       presses back would add latency to every hit.
     - When the entry chord fires, 'z' and 'x' (which are held down at
       that point) are released over USB first. After that, NO
       keystrokes are sent while in the COLOR, BRIGHTNESS or EFFECT page.
     - After any mode exit, keys stay suppressed until BOTH switches
       are physically released. The OS therefore never sees a
       half-pressed key, and every key-down it receives has a matching
       key-up.
   Side effect: during the 1 s entry hold, the OS does see z+x held
   down (and a focused text field may auto-repeat them). Enter the menu
   with a non-text window focused, e.g. the desktop or osu!'s main menu.

   Inside the COLOR / BRIGHTNESS / EFFECT pages:
     - A single switch acts on RELEASE, and only if the other switch
       wasn't pressed at any point during that press ("tainted"
       otherwise). This way the first half of a chord never
       accidentally steps the colour/brightness before the second
       switch lands.
     - SW2 ('x') steps forward (next colour / brighter / next effect)
       and SW1 ('z') steps backward. All wrap around.
       Rationale: in osu! z is normally the left key and x the right,
       and left = back / right = forward is the usual UI convention.
       Two directions also let you correct an overshoot without going
       all the way round the list. To swap them, change
       LED_MENU_SWITCH2_IS_NEXT.
     - The chord to move on only needs LED_MENU_NEXT_HOLD_MS (500 ms)
       and no quiet / simultaneity checks, since there's no gameplay to
       protect against here. 500 ms still ignores a short accidental
       overlap when alternating quickly between the two switches.
     - If no switch changes state for LED_MENU_TIMEOUT_MS, the menu
       gives up: edits are discarded (back to the saved setting, nothing
       written) and the pad returns to NORMAL. This rescues someone who
       entered the menu by accident and doesn't know how to leave.
       Unplugging the pad has the same effect, since nothing is saved
       until the final chord.
*/

#define LED_MENU_ENTER_HOLD_MS 1000   // both held this long to enter menu
#define LED_MENU_QUIET_MS 500         // both released this long beforehand
#define LED_MENU_CHORD_WINDOW_MS 100  // max gap between the two presses
#define LED_MENU_NEXT_HOLD_MS 500     // both held this long to advance/save
#define LED_MENU_TIMEOUT_MS 30000UL   // idle time before abandoning the menu
#define LED_MENU_SWITCH2_IS_NEXT 1    // 1: SW2 = next/brighter, SW1 = back
// A press shorter than this is contact bounce, not a real press. It neither
// restarts the quiet period nor counts as a menu tap.
#define LED_MENU_MIN_PRESS_MS 20

// Confirmation flashes: red at full brightness, N x (on, off) of this
// length when entering page N. Ending on an "off" gap keeps them visible
// even when the selected colour is itself red.
#define LED_FLASH_STEP_MS 120
#define LED_SAVE_FLASH_MS 500  // the single long flash on save

// Used when nothing valid is stored yet (fresh chip or corrupted data).
#define LED_DEFAULT_COLOR LED_COLOR_WHITE
#define LED_DEFAULT_LEVEL 3  // 156/255 = 61%
#define LED_DEFAULT_EFFECT LED_EFFECT_STEADY

// The value is also the page's flash count.
#define MENU_NORMAL 0
#define MENU_COLOR 1
#define MENU_BRIGHTNESS 2
#define MENU_EFFECT 3

uint8_t menuMode = MENU_NORMAL;
bool menuWaitRelease = false;  // ignore everything until both are up
bool chordCandidate = false;   // first press came after the quiet period
bool chordArmed = false;       // both down and eligible to fire
bool switch1Tainted = false;   // other switch was down during this press
bool switch2Tainted = false;
unsigned long bothUpSince = 0;   // when both switches were last released
unsigned long switch1PressedAt = 0;  // start of the current press, per switch
unsigned long switch2PressedAt = 0;
unsigned long firstPressAt = 0;  // when the first of the two went down
unsigned long chordStart = 0;    // when the second one went down
unsigned long lastActivity = 0;  // last debounced edge (menu timeout)
uint8_t flashLeft = 0;         // confirmation flashes still to show
unsigned int flashOnMs = 0;    // on-time of each of them
unsigned long flashStart = 0;  // start of the current one

uint8_t ledColor = LED_DEFAULT_COLOR;  // live value (shown and edited)
uint8_t ledLevel = LED_DEFAULT_LEVEL;
uint8_t ledEffect = LED_DEFAULT_EFFECT;
uint8_t savedColor = LED_DEFAULT_COLOR;  // value stored in DataFlash
uint8_t savedLevel = LED_DEFAULT_LEVEL;
uint8_t savedEffect = LED_DEFAULT_EFFECT;

void ledMenuInit(void) {
  unsigned int stored = Led_loadSettings();
  if (stored != LED_SETTINGS_NONE) {
    savedColor = LED_SETTINGS_COLOR(stored);
    savedLevel = LED_SETTINGS_LEVEL(stored);
    savedEffect = LED_SETTINGS_EFFECT(stored);
  }
  // Nothing is written at boot, even when the defaults are used. Flash
  // is written only on an explicit save.
  ledColor = savedColor;
  ledLevel = savedLevel;
  ledEffect = savedEffect;
  Led_init();
  Led_show(ledColor, ledLevel, ledEffect);
}

void ledStartFlash(uint8_t count, unsigned int onMs, unsigned long now) {
  flashLeft = count;
  flashOnMs = onMs;
  flashStart = now;
}

uint8_t stepWrap(uint8_t value, uint8_t count, bool forward) {
  if (forward) {
    return (value + 1 >= count) ? 0 : value + 1;
  }
  return (value == 0) ? count - 1 : value - 1;
}

void ledMenuStep(uint8_t sw) {
  bool forward = (sw == 2) ? LED_MENU_SWITCH2_IS_NEXT : !LED_MENU_SWITCH2_IS_NEXT;
  if (menuMode == MENU_COLOR) {
    ledColor = stepWrap(ledColor, LED_NUM_COLORS, forward);
  } else if (menuMode == MENU_BRIGHTNESS) {
    ledLevel = stepWrap(ledLevel, LED_NUM_LEVELS, forward);
  } else if (menuMode == MENU_EFFECT) {
    ledEffect = stepWrap(ledEffect, LED_NUM_EFFECTS, forward);
  }
}

// Called for every debounced edge on switch `sw` (1 or 2), after
// switch1Pressed/switch2Pressed have been updated. Returns true if this
// edge should be forwarded to USB as a key press/release.
bool ledMenuSwitchEdge(uint8_t sw, unsigned long now) {
  // Decided from the state BEFORE this edge. An edge never changes the
  // mode by itself (chords fire on time, in ledMenuUpdate), so key-down
  // and key-up always land on the same side of a mode change.
  bool forward = (menuMode == MENU_NORMAL) && !menuWaitRelease;
  bool pressed = (sw == 1) ? switch1Pressed : switch2Pressed;
  bool otherPressed = (sw == 1) ? switch2Pressed : switch1Pressed;

  lastActivity = now;

  if (pressed) {
    if (sw == 1) {
      switch1PressedAt = now;
    } else {
      switch2PressedAt = now;
    }
    if (otherPressed) {
      // Second switch down: both held from now on.
      switch1Tainted = true;
      switch2Tainted = true;
      chordStart = now;
      if (menuWaitRelease) {
        chordArmed = false;
      } else if (menuMode == MENU_NORMAL) {
        chordArmed = chordCandidate &&
                     (now - firstPressAt) <= LED_MENU_CHORD_WINDOW_MS;
      } else {
        chordArmed = true;
      }
    } else {
      // First switch down, the other one is up.
      if (sw == 1) {
        switch1Tainted = false;
      } else {
        switch2Tainted = false;
      }
      firstPressAt = now;
      chordCandidate = (now - bothUpSince) >= LED_MENU_QUIET_MS;
    }
  } else {
    // Any release breaks a chord in progress.
    chordArmed = false;
    bool realPress =
        (now - ((sw == 1) ? switch1PressedAt : switch2PressedAt)) >=
        LED_MENU_MIN_PRESS_MS;
    if (!otherPressed && realPress) {
      bothUpSince = now;
    }
    if (menuMode != MENU_NORMAL && !menuWaitRelease && realPress) {
      bool tainted = (sw == 1) ? switch1Tainted : switch2Tainted;
      if (!tainted) {
        ledMenuStep(sw);
      }
    }
  }

  return forward;
}

// Called once per loop pass. Fires chords, handles the timeout, and
// drives the LEDs. Never blocks: Keyboard_release()/flash writes only
// happen on the rare pass where a chord actually fires.
void ledMenuUpdate(unsigned long now) {
  if (chordArmed &&
      (now - chordStart) >= (menuMode == MENU_NORMAL ? LED_MENU_ENTER_HOLD_MS
                                                     : LED_MENU_NEXT_HOLD_MS)) {
    chordArmed = false;
    menuWaitRelease = true;  // nothing else happens until both are up
    if (menuMode == MENU_NORMAL) {
      // Both keys are currently held down on the host, so release them
      // before going silent.
      keyMapRelease(0);
      keyMapRelease(1);
      menuMode = MENU_COLOR;
    } else if (menuMode == MENU_COLOR) {
      menuMode = MENU_BRIGHTNESS;
    } else if (menuMode == MENU_BRIGHTNESS && !LED_IS_RAINBOW(ledColor)) {
      menuMode = MENU_EFFECT;
    } else {
      // Rainbows skip the effect page; their stored effect is ignored.
      Led_saveSettings(ledColor, ledLevel, ledEffect);  // skips unchanged bytes
      savedColor = ledColor;
      savedLevel = ledLevel;
      savedEffect = ledEffect;
      menuMode = MENU_NORMAL;
    }
    if (menuMode == MENU_NORMAL) {
      ledStartFlash(1, LED_SAVE_FLASH_MS, now);
    } else {
      ledStartFlash(menuMode, LED_FLASH_STEP_MS, now);
    }
    lastActivity = now;
  }

  if (menuMode != MENU_NORMAL && (now - lastActivity) >= LED_MENU_TIMEOUT_MS) {
    // Abandon the menu without saving.
    ledColor = savedColor;
    ledLevel = savedLevel;
    ledEffect = savedEffect;
    menuMode = MENU_NORMAL;
    chordArmed = false;
    menuWaitRelease = true;
  }

  // Runs after the checks above, so a wait set while both switches are
  // already up (timeout) clears immediately instead of hanging.
  if (menuWaitRelease && !switch1Pressed && !switch2Pressed) {
    menuWaitRelease = false;
  }

  if (flashLeft != 0 &&
      (now - flashStart) >= (unsigned long)(flashOnMs + LED_FLASH_STEP_MS)) {
    flashStart += flashOnMs + LED_FLASH_STEP_MS;
    flashLeft--;
  }
  if (flashLeft != 0) {
    if ((now - flashStart) < flashOnMs) {
      Led_show(LED_COLOR_RED, LED_MAX_LEVEL, LED_EFFECT_STEADY);
    } else {
      Led_show(LED_COLOR_OFF, 0, LED_EFFECT_STEADY);
    }
  } else if (menuMode == MENU_NORMAL) {
    Led_show(ledColor, ledLevel, ledEffect);
  } else if (menuMode == MENU_EFFECT) {
    Led_show(ledColor, ledLevel, ledEffect | LED_EFFECT_DEMO);
  } else {
    // Colour and brightness pages preview without the effect.
    Led_show(ledColor, ledLevel, LED_EFFECT_STEADY);
  }

  Led_tick((unsigned int)now);
}
#endif  // ENABLE_RGB_LEDS

void setup() {
  bootEntryCheck();  // switch 1 held while plugging in -> USB bootloader
  keyMapLoad();      // compiled keys, or the stored key record if valid
  USBInit();
  pinMode(SWITCH1_PIN, INPUT_PULLUP);
  pinMode(SWITCH2_PIN, INPUT_PULLUP);
#ifdef ENABLE_RGB_LEDS
  ledMenuInit();
#endif
}

void loop() {
  unsigned long now = millis();

  bool s1 = !digitalRead(SWITCH1_PIN);
  if (s1 != switch1Pressed && (now - switch1LastChange) >= LOCKOUT_MS) {
    switch1Pressed = s1;
    switch1LastChange = now;
#ifdef ENABLE_RGB_LEDS
    // LED builds: the menu sees every debounced edge first and decides
    // whether it reaches USB. In minimal builds this line doesn't exist
    // and the block below always runs, the same as in v0.1.1.
    if (ledMenuSwitchEdge(1, now))
#endif
    {
      if (s1) {
        keyMapPress(0);
      } else {
        keyMapRelease(0);
      }
    }
#ifdef ENABLE_RGB_LEDS
    // Only after the USB call: the flash effect must never delay a key.
    Led_notifyKey((switch1Pressed ? 1 : 0) | (switch2Pressed ? 2 : 0));
#endif
  }

  bool s2 = !digitalRead(SWITCH2_PIN);
  if (s2 != switch2Pressed && (now - switch2LastChange) >= LOCKOUT_MS) {
    switch2Pressed = s2;
    switch2LastChange = now;
#ifdef ENABLE_RGB_LEDS
    if (ledMenuSwitchEdge(2, now))
#endif
    {
      if (s2) {
        keyMapPress(1);
      } else {
        keyMapRelease(1);
      }
    }
#ifdef ENABLE_RGB_LEDS
    Led_notifyKey((switch1Pressed ? 1 : 0) | (switch2Pressed ? 2 : 0));
#endif
  }

#ifdef ENABLE_RGB_LEDS
  // Non-blocking: a few comparisons plus one LED multiplexing step.
  ledMenuUpdate(now);
#endif

  // No delay() here -- loop as fast as possible so a change is always
  // acted on in the very next pass, not after a fixed wait.
}
