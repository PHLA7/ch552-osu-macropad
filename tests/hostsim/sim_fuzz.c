#include "common.h"
static int fails = 0, trialNo = 0;
#define CHECK(c, ...) do { if (!(c)) { fails++; if (fails < 40) { printf("FAIL trial %d t=%lu: ", trialNo, simMillis); printf(__VA_ARGS__); printf("\n"); } } } while (0)
static int ppm = 2;
/* flash observer */
static int redEdges = 0, redOn = 0; static unsigned long redStart = 0, lastRedLen = 0;
static int dbg = 0; static int lastColorDbg = -1, lastS1 = -1, lastS2 = -1;
static void observe(void) {
  if (dbg) {
    if (ledColor != lastColorDbg) { printf("  t=%lu colour -> %d\n", simMillis, ledColor); lastColorDbg = ledColor; }
    if (switch1Pressed != lastS1 || switch2Pressed != lastS2) { printf("  t=%lu deb s1=%d s2=%d mode=%d wait=%d\n", simMillis, switch1Pressed, switch2Pressed, menuMode, menuWaitRelease); lastS1 = switch1Pressed; lastS2 = switch2Pressed; }
  }
  int r = flashLeft && ledShownColor == LED_COLOR_RED && ledShownLevel == LED_MAX_LEVEL;
  if (r && !redOn) { redEdges++; redStart = simMillis; }
  if (!r && redOn) lastRedLen = simMillis - redStart;
  redOn = r;
}
static void run(long ms) { for (long i = 0; i < ms; i++) { for (int p = 0; p < ppm; p++) { loop(); observe(); } simMillis++; } }
static void setPhys(int sw, int pressed) { if (sw == 1) simPin32 = !pressed; else simPin14 = !pressed; }
static int rnd(int n) { return rand() % n; }
/* physical press/release with optional contact bounce */
static void bouncy(int sw, int pressed) {
  setPhys(sw, pressed);
  if (rnd(3) == 0) { /* chatter faster than the lockout */
    for (int i = 0; i < 1 + rnd(3); i++) { run(1); setPhys(sw, !pressed); run(1); setPhys(sw, pressed); }
  }
  if (rnd(3) == 0) { /* bounce that passes the 5 ms lockout, shorter than MIN_PRESS */
    run(6 + rnd(4)); setPhys(sw, !pressed); run(6 + rnd(4)); setPhys(sw, pressed);
  }
}
static void tap(int sw) { if (dbg) printf(" TAP sw%d at %lu\n", sw, simMillis); bouncy(sw, 1); run(30 + rnd(120)); bouncy(sw, 0); run(30 + rnd(250)); }
static void chord(int hold) {
  int first = 1 + rnd(2), second = 3 - first;
  bouncy(first, 1); run(rnd(60)); bouncy(second, 1); run(hold);
  if (rnd(2)) { bouncy(first, 0); run(rnd(40)); bouncy(second, 0); } else { bouncy(second, 0); run(rnd(40)); bouncy(first, 0); }
  run(20 + rnd(200)); /* a human doesn't start the next tap in the same ms */
}
static void waitFlash(void) { for (int i = 0; i < 3000 && flashLeft; i++) run(1); }
static int stepsTo(int *val, int n, int count) { /* random taps; returns expected value */
  int v = *val;
  int k = rnd(count + 1);
  for (int i = 0; i < k; i++) { int sw = 1 + rnd(2); tap(sw); v = (sw == 2) ? (v + 1) % n : (v + n - 1) % n; }
  *val = v; return k;
}
static void gameplay(int ms) { /* random osu!-like streams, no long both-held */
  unsigned long end = simMillis + ms;
  while (simMillis < end) {
    int sw = 1 + rnd(2);
    if (rnd(4) == 0) { bouncy(sw, 1); run(5 + rnd(40)); bouncy(3 - sw, 1); run(20 + rnd(300)); bouncy(sw, 0); run(rnd(30)); bouncy(3 - sw, 0); }
    else { bouncy(sw, 1); run(15 + rnd(80)); bouncy(sw, 0); }
    run(10 + rnd(rnd(8) == 0 ? 700 : 120));
  }
}
static void checkIdle(const char *where) {
  CHECK(!hostKey['z'] && !hostKey['x'], "%s: key still down on host", where);
}
int main(int argc, char **argv) {
  srand(argc > 1 ? atoi(argv[1]) : 12345);
  memset(eep, 0xFF, sizeof eep);
  setup();
  int reentries = 0, skips = 0, effectPages = 0, timeouts = 0, flashChecks = 0;
  for (trialNo = 0; trialNo < 4000; trialNo++) {
    ppm = 1 + rnd(3); dbg = 0;
    /* gameplay must never open the menu */
    if (rnd(3)) gameplay(500 + rnd(3000)); /* else: straight into another full cycle */
    CHECK(menuMode == MENU_NORMAL, "gameplay opened the menu");
    run(50);
    int sc = savedColor, sl = savedLevel, se = savedEffect;
    int ec = ledColor, el = ledLevel, ee = ledEffect;
    CHECK(ec == sc && el == sl && ee == se, "live != saved in normal mode");
    run(600 + rnd(400));
    redEdges = 0; chord(1050 + rnd(250));
    CHECK(menuMode == MENU_COLOR, "entry failed (mode %d)", menuMode);
    if (menuMode != MENU_COLOR) { run(40000); continue; }
    waitFlash(); CHECK(redEdges == 1, "colour page flashes %d", redEdges); flashChecks++;
    CHECK((ledShownEffect) == LED_EFFECT_STEADY && ledShownColor == ledColor, "colour page preview");
    int abandonAt = rnd(5) == 0 ? 1 + rnd(3) : 0; /* abandon via timeout on this page */
    stepsTo(&ec, LED_NUM_COLORS, 20);
    CHECK(ledColor == ec, "colour %d expected %d", ledColor, ec);
    if (abandonAt == 1) { run(LED_MENU_TIMEOUT_MS + 100); goto abandoned; }
    redEdges = 0; chord(550 + rnd(250));
    CHECK(menuMode == MENU_BRIGHTNESS, "to brightness failed (mode %d)", menuMode);
    waitFlash(); CHECK(redEdges == 2, "brightness page flashes %d", redEdges);
    stepsTo(&el, LED_NUM_LEVELS, 20);
    CHECK(ledLevel == el, "level %d expected %d", ledLevel, el);
    if (abandonAt == 2) { run(LED_MENU_TIMEOUT_MS + 100); goto abandoned; }
    redEdges = 0; chord(550 + rnd(250));
    if (LED_IS_RAINBOW(ec)) {
      skips++;
      CHECK(menuMode == MENU_NORMAL, "rainbow did not skip effect page (mode %d)", menuMode);
    } else {
      effectPages++;
      CHECK(menuMode == MENU_EFFECT, "to effect failed (mode %d)", menuMode);
      waitFlash(); CHECK(redEdges == 3, "effect page flashes %d", redEdges);
      CHECK(ledShownEffect == (ledEffect | LED_EFFECT_DEMO), "effect preview");
      int k = rnd(8);
      for (int i = 0; i < k; i++) {
        int sw = 1 + rnd(2);
        bouncy(sw, 1); run(30 + rnd(100)); bouncy(sw, 0); unsigned long rel = simMillis; run(8);
        /* menu taps drive the flash preview (hook on every edge, not just forwarded ones) */
        { int L = sw - 1; unsigned age = (uint16_t)(simMillis - ledFlashAt[L]);
          CHECK(ledFlashActive[L] && age <= 8 + 6 + LED_RENDER_MS + 1, "menu tap on sw%d did not drive LED%d flash preview: active %d age %u keyHeld %d", sw, sw, ledFlashActive[L], age, ledKeyHeld); }
        run(30 + rnd(250));
        ee = (sw == 2) ? (ee + 1) % LED_NUM_EFFECTS : (ee + LED_NUM_EFFECTS - 1) % LED_NUM_EFFECTS;
      }
      CHECK(ledEffect == ee, "effect %d expected %d", ledEffect, ee);
      if (abandonAt == 3) { run(LED_MENU_TIMEOUT_MS + 100); goto abandoned; }
      redEdges = 0; chord(550 + rnd(250));
      CHECK(menuMode == MENU_NORMAL, "save failed (mode %d)", menuMode);
    }
    /* save: one long flash */
    waitFlash();
    CHECK(redEdges == 1 && lastRedLen >= LED_SAVE_FLASH_MS - 2 && lastRedLen <= LED_SAVE_FLASH_MS + 2, "save flash edges %d len %lu", redEdges, lastRedLen);
    CHECK(savedColor == ec && savedLevel == el && savedEffect == ee, "saved %d/%d/%d expected %d/%d/%d", savedColor, savedLevel, savedEffect, ec, el, ee);
    { unsigned int s = Led_loadSettings(); CHECK(s != LED_SETTINGS_NONE && LED_SETTINGS_COLOR(s) == ec && LED_SETTINGS_LEVEL(s) == el && LED_SETTINGS_EFFECT(s) == ee, "eeprom mismatch"); }
    run(300);
    CHECK(ledShownColor == ec && ledShownEffect == ee, "normal display after save");
    goto next;
  abandoned:
    timeouts++;
    CHECK(menuMode == MENU_NORMAL, "timeout did not exit (mode %d)", menuMode);
    CHECK(ledColor == sc && ledLevel == sl && ledEffect == se && savedColor == sc, "timeout changed the setting");
  next:
    run(200);
    checkIdle("after menu");
    /* immediate re-entry after a full cycle must work */
    if (rnd(2)) {
      run(600 + rnd(300)); chord(1050 + rnd(200));
      CHECK(menuMode == MENU_COLOR, "RE-ENTRY failed (mode %d wait %d)", menuMode, menuWaitRelease);
      reentries++;
      run(LED_MENU_TIMEOUT_MS + 100);
      CHECK(menuMode == MENU_NORMAL && ledColor == savedColor, "re-entry timeout");
    }
    run(100);
    checkIdle("end of trial");
    CHECK(usbCallsInMenu == 0, "USB key calls while in the menu: %d", usbCallsInMenu);
    CHECK(doublePress == 0, "key pressed twice without release");
  }
  printf("fuzz: %d trials, %d effect pages, %d rainbow skips, %d timeouts, %d re-entries, %d key presses sent in normal mode, usbCallsInMenu=%d, failures=%d\n",
         trialNo, effectPages, skips, timeouts, reentries, totalPress, usbCallsInMenu, fails);
  return fails != 0;
}
