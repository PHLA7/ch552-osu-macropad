#include "common.h"
#include <math.h>
#define PPM 30 /* assumed loop passes per ms */
static int fails = 0;
#define CHECK(c, ...) do { if (!(c)) { fails++; printf("FAIL: " __VA_ARGS__); printf("\n"); } } while (0)
static long on[2][3], visits; static long gapCur[2][3], gapMax[2][3]; static int exclViol = 0;
static void resetAcc(void) { memset(on, 0, sizeof on); memset(gapCur, 0, sizeof gapCur); memset(gapMax, 0, sizeof gapMax); visits = 0; }
static unsigned long passNo = 0;
/* one loop pass at time t (ms) */
static void pass(void) {
  Led_tick((uint16_t)simMillis);
  passNo++;
  for (int led = 0; led < 2; led++) {
    int n = 0;
    for (int ch = 0; ch < 3; ch++) {
      int o = ledOn(led, ch); n += o; on[led][ch] += o;
      if (o) gapCur[led][ch] = 0;
    }
    if (n > 1) exclViol++;
  }
  /* gap: count visits of the current slot channel without light */
  int ch = ledSlot / 2;
  for (int led = 0; led < 2; led++) {
    if (!ledOn(led, ch)) { if (++gapCur[led][ch] > gapMax[led][ch]) gapMax[led][ch] = gapCur[led][ch]; }
  }
  visits++;
}
static void runMs(long ms) { for (long i = 0; i < ms; i++) { for (int p = 0; p < PPM; p++) pass(); simMillis++; } }
static double duty(int led, int ch) { return on[led][ch] * 3.0 * 256.0 / visits; } /* in 1/256 units, like the driver's duty */
/* expected duty, independent re-implementation of the spec formula */
static int expDuty(int c, int level, int env) {
  int k = (ledLevelScale[level] * env + ledLevelScale[level]) >> 8; int d = (c * k + c) >> 8; return (d && d < LED_MIN_DUTY) ? LED_MIN_DUTY : d;
}
static const char *names[15] = {"off","red","orange","yellow","green","cyan","blue","purple","pink","white","grad red>blue","grad green>violet","grad orange>yellow","rainbow","rainbow slow"};
static void hsvHue(double r, double g, double b, double *h) {
  double mx = fmax(r, fmax(g, b)), mn = fmin(r, fmin(g, b)), d = mx - mn;
  if (d < 1e-9) { *h = -1; return; }
  if (mx == r) *h = 60 * fmod((g - b) / d + 6, 6); else if (mx == g) *h = 60 * ((b - r) / d + 2); else *h = 60 * ((r - g) / d + 4);
}
int main(void) {
  Led_init();
  /* (1) static entries */
  printf("== static colours: measured duty (of 255) LED1 R,G,B | LED2 R,G,B, steady, %d passes/ms\n", PPM);
  for (int lvl = LED_MAX_LEVEL; lvl >= 0; lvl -= LED_MAX_LEVEL) for (int c = 0; c < LED_COLOR_RAINBOW; c++) {
    Led_show(c, lvl, LED_EFFECT_STEADY); runMs(10); resetAcc(); runMs(300);
    printf("lvl %2d %-19s L1 %5.1f %5.1f %5.1f | L2 %5.1f %5.1f %5.1f  maxgap(visits) L1 %ld %ld %ld L2 %ld %ld %ld\n", lvl, names[c],
      duty(0,0), duty(0,1), duty(0,2), duty(1,0), duty(1,1), duty(1,2), gapMax[0][0], gapMax[0][1], gapMax[0][2], gapMax[1][0], gapMax[1][1], gapMax[1][2]);
    for (int led = 0; led < 2; led++) for (int ch = 0; ch < 3; ch++) {
      int pal = ledEntryPal[c][led]; int e = expDuty(ledPalette[pal][ch], lvl, 255);
      CHECK(fabs(duty(led, ch) - e) <= 1.0, "colour %d lvl %d led %d ch %d duty %.1f exp %d", c, lvl, led, ch, duty(led, ch), e);
    }
    if (c <= LED_COLOR_WHITE) for (int ch = 0; ch < 3; ch++) CHECK(fabs(duty(0, ch) - duty(1, ch)) < 0.5, "solid colour %d LEDs differ", c);
    else { int diff = 0; for (int ch = 0; ch < 3; ch++) diff |= fabs(duty(0, ch) - duty(1, ch)) > 0.3 * fmax(duty(0, ch), duty(1, ch)) + 1; CHECK(diff, "gradient %d LEDs same", c); }
  }
  /* (2) rainbow */
  for (int c = LED_COLOR_RAINBOW; c <= LED_COLOR_RAINBOW_SLOW; c++) {
    Led_show(c, LED_MAX_LEVEL, LED_EFFECT_BREATHE /* must be ignored */); simMillis = 1000; runMs(10);
    double prev = -1, unwrapped = 0, t0 = simMillis, sumOff = 0; int nOff = 0; double minSum = 1e9, maxSum = 0, maxStep = 0;
    long total = (c == LED_COLOR_RAINBOW) ? 12000 : 40000; int win = 16; double firstH = 0;
    for (long t = 0; t < total; t += win) {
      resetAcc(); runMs(win);
      double h1, h2; hsvHue(duty(0,0), duty(0,1), duty(0,2), &h1); hsvHue(duty(1,0), duty(1,1), duty(1,2), &h2);
      double s = duty(0,0) + duty(0,1) + duty(0,2); if (s < minSum) minSum = s; if (s > maxSum) maxSum = s;
      if (prev >= 0) { double d = h1 - prev; if (d < -180) d += 360; if (d > 180) d -= 360; unwrapped += d; if (fabs(d) > maxStep) maxStep = fabs(d); } else firstH = h1;
      prev = h1;
      double off = h2 - h1; while (off < -180) off += 360; while (off > 180) off -= 360; sumOff += off; nOff++;
    }
    double period = (simMillis - t0) / (unwrapped / 360.0);
    double expP = 65536.0 / (c == LED_COLOR_RAINBOW ? LED_RAINBOW_SPEED : LED_RAINBOW_SLOW_SPEED);
    printf("== %s: measured period %.0f ms (expected %.0f), LED2-LED1 hue %.1f deg (expected %.1f), max hue step per %d ms %.2f deg, LED1 sum duty min/max %.0f/%.0f\n",
      names[c], period, expP, sumOff / nOff, -360.0 * LED_RAINBOW_LED2_OFFSET / 65536.0, win, maxStep, minSum, maxSum);
    CHECK(fabs(period - expP) / expP < 0.02, "rainbow period");
    CHECK(fabs(sumOff / nOff + 360.0 * LED_RAINBOW_LED2_OFFSET / 65536.0) < 3, "rainbow offset");
    (void)firstH;
  }
  /* rainbow brightness scaling */
  Led_show(LED_COLOR_RAINBOW, 3, 0); runMs(10); resetAcc(); runMs(4096);
  printf("== rainbow level 3: avg duty L1 %.1f %.1f %.1f (level 15 avg would be ~4x)\n", duty(0,0), duty(0,1), duty(0,2));
  /* (3) breathing */
  {
    Led_show(LED_COLOR_WHITE, LED_MAX_LEVEL, LED_EFFECT_BREATHE); runMs(10);
    double mn = 1e9, mx = 0, lastPeakT = -1, prevV = -1, prev2 = -1; int peaks = 0; double firstPeak = 0, lastPeak = 0; int win = 16; double maxJump = 0;
    printf("== breathing (white lvl 15), envelope every 128 ms over one breath:\n   ");
    for (long t = 0; t < 9000; t += win) {
      resetAcc(); runMs(win); double v = duty(0, 0);
      if (v < mn) mn = v; if (v > mx) mx = v;
      if (prevV >= 0 && fabs(v - prevV) > maxJump) maxJump = fabs(v - prevV);
      { static int armed = 1; if (armed && v > 0.97 * 255) { if (!peaks) firstPeak = t; lastPeak = t; peaks++; armed = 0; } if (v < 128) armed = 1; }
      prev2 = prevV; prevV = v;
      if (t < 3000 && t % 128 == 0) printf("%.0f ", v);
    }
    double per = (lastPeak - firstPeak) / (peaks - 1);
    printf("\n   min %.1f max %.1f (expected min ~%d), period %.0f ms (expected %.0f), max change per %d ms window %.1f\n", mn, mx, expDuty(255, LED_MAX_LEVEL, LED_BREATHE_MIN), per, 65536.0 / LED_BREATHE_SPEED, win, maxJump);
    CHECK(mn > 0.8 * LED_BREATHE_MIN && mn < 1.3 * LED_BREATHE_MIN + 2, "breathe min");
    CHECK(mx > 250, "breathe max");
    CHECK(fabs(per - 65536.0 / LED_BREATHE_SPEED) < 60, "breathe period");
    /* gradient breathes with both colours */
    Led_show(LED_COLOR_GRAD_RED_BLUE, LED_MAX_LEVEL, LED_EFFECT_BREATHE); runMs(10); double m1 = 1e9, M1 = 0, m2 = 1e9, M2 = 0;
    for (int i = 0; i < 200; i++) { resetAcc(); runMs(16); if (duty(0,0) < m1) m1 = duty(0,0); if (duty(0,0) > M1) M1 = duty(0,0); if (duty(1,2) < m2) m2 = duty(1,2); if (duty(1,2) > M2) M2 = duty(1,2); CHECK(duty(0,2) < 0.5 && duty(1,0) < 0.5, "gradient breathe crosstalk"); }
    printf("   gradient red>blue breathing: LED1 red %.0f..%.0f, LED2 blue %.0f..%.0f\n", m1, M1, m2, M2);
  }
  /* (4) flash on keypress */
  {
    Led_show(LED_COLOR_RED, LED_MAX_LEVEL, LED_EFFECT_FLASH); runMs(500); resetAcc(); runMs(200);
    double glow = duty(0, 0);
    printf("== flash (red lvl 15): idle glow %.1f (expected %d)\n   envelope per 8 ms from press (t=0, held 104 ms, then released):\n   ", glow, expDuty(255, LED_MAX_LEVEL, LED_FLASH_GLOW));
    CHECK(fabs(glow - expDuty(255, LED_MAX_LEVEL, LED_FLASH_GLOW)) < 1.5, "flash glow");
    Led_notifyKey(1); double held = 1e9; double t90 = -1, tBack = -1;
    for (int t = 0; t < 600; t += 8) {
      if (t == 104) Led_notifyKey(0);
      resetAcc(); runMs(8); double v = duty(0, 0);
      if (t >= 8 && t < 96 && v < held) held = v;
      if (t >= 104 && t90 < 0 && v < glow + 0.1 * (255 - glow)) t90 = t + 8 - 104;
      if (t >= 104 && tBack < 0 && v < glow + 1.5) tBack = t + 8 - 104;
      printf("%.0f ", v);
    }
    printf("\n   held min %.1f, fades to 10%% above glow after ~%.0f ms, back at glow after ~%.0f ms (fade %d ms)\n", held, t90, tBack, LED_FLASH_FADE_MS);
    CHECK(held > 252, "flash held"); CHECK(tBack > 0.6 * LED_FLASH_FADE_MS && tBack < LED_FLASH_FADE_MS + 20, "flash fade time");
    /* very short tap between two renders still flashes */
    runMs(500); Led_notifyKey(1); Led_notifyKey(0); resetAcc(); runMs(24); printf("   2-call instant tap: next 24 ms avg duty %.0f (flash seen)\n", duty(0, 0));
    CHECK(duty(0, 0) > 150, "instant tap flash");
    /* demo flash in the menu preview */
    Led_show(LED_COLOR_PINK, LED_MAX_LEVEL, LED_EFFECT_FLASH | LED_EFFECT_DEMO); runMs(50);
    int flashes = 0, was = 0;
    for (int t = 0; t < 5000; t += 8) { resetAcc(); runMs(8); int hi = duty(0, 0) > 150; if (hi && !was) flashes++; was = hi; }
    printf("   demo mode: %d flashes in 5 s (expected ~%d)\n", flashes, 5000 / LED_FLASH_DEMO_MS);
    CHECK(flashes >= 4 && flashes <= 6, "demo flashes");
    /* independent LEDs: key bit 0 -> LED1 only, bit 1 -> LED2 only */
    {
      Led_show(LED_COLOR_RED, LED_MAX_LEVEL, LED_EFFECT_FLASH); runMs(500); resetAcc(); runMs(100);
      double g1 = duty(0, 0), g2 = duty(1, 0);
      Led_notifyKey(1); resetAcc(); runMs(60);
      double a1 = duty(0, 0), a2 = duty(1, 0); Led_notifyKey(0); runMs(400);
      Led_notifyKey(2); resetAcc(); runMs(60);
      double b1 = duty(0, 0), b2 = duty(1, 0); Led_notifyKey(0); runMs(400);
      Led_notifyKey(3); resetAcc(); runMs(60);
      double c1 = duty(0, 0), c2 = duty(1, 0); Led_notifyKey(0); runMs(400);
      printf("   LED1/LED2 duty: idle %.0f/%.0f, sw1 down %.0f/%.0f, sw2 down %.0f/%.0f, both %.0f/%.0f\n", g1, g2, a1, a2, b1, b2, c1, c2);
      CHECK(a1 > 240 && fabs(a2 - g2) < 3, "sw1 must flash LED1 only");
      CHECK(b2 > 240 && fabs(b1 - g1) < 3, "sw2 must flash LED2 only");
      CHECK(c1 > 240 && c2 > 240, "both switches flash both LEDs");
      /* sw1 held, sw2 tapped: LED1 must stay lit, LED2 flashes then fades alone */
      Led_notifyKey(1); runMs(50); Led_notifyKey(3); runMs(30); Led_notifyKey(1); runMs(400); resetAcc(); runMs(40);
      CHECK(duty(0, 0) > 240 && fabs(duty(1, 0) - g2) < 3, "LED1 stays lit while sw1 is held, LED2 back to glow");
      Led_notifyKey(0); runMs(400);
      /* demo alternates between the LEDs */
      Led_show(LED_COLOR_RED, LED_MAX_LEVEL, LED_EFFECT_FLASH | LED_EFFECT_DEMO); runMs(50);
      int f1 = 0, f2 = 0, w1 = 0, w2 = 0, overlap = 0;
      for (int t = 0; t < 4000; t += 8) { resetAcc(); runMs(8); int h1 = duty(0, 0) > 150, h2 = duty(1, 0) > 150; if (h1 && !w1) f1++; if (h2 && !w2) f2++; if (h1 && h2) overlap++; w1 = h1; w2 = h2; }
      printf("   demo (4 s): LED1 %d flashes, LED2 %d flashes, simultaneous samples %d\n", f1, f2, overlap);
      CHECK(f1 >= 3 && f1 <= 5 && f2 >= 3 && f2 <= 5 && overlap < 6, "demo alternates");
    }
    /* steady effect: keys do nothing */
    Led_show(LED_COLOR_RED, LED_MAX_LEVEL, LED_EFFECT_STEADY); runMs(20); Led_notifyKey(1); resetAcc(); runMs(50); Led_notifyKey(0);
    CHECK(fabs(duty(0,0) - 255) < 1.5, "steady unaffected by keys");
    /* rainbow ignores flash */
    Led_show(LED_COLOR_RAINBOW, LED_MAX_LEVEL, LED_EFFECT_FLASH); runMs(20); resetAcc(); runMs(4096);
    CHECK(duty(0,0) > 100, "rainbow ignores flash effect (avg R %.1f)", duty(0,0));
  }
  /* (5) dim end: level 0 */
  {
    printf("== level 0 + effects (flicker floor): ");
    Led_show(LED_COLOR_ORANGE, 0, LED_EFFECT_FLASH); runMs(500); resetAcc(); runMs(300);
    printf("orange glow L1 R %.1f G %.1f maxgap R %ld G %ld visits; ", duty(0,0), duty(0,1), gapMax[0][0], gapMax[0][1]);
    Led_show(LED_COLOR_WHITE, 0, LED_EFFECT_BREATHE); runMs(10); resetAcc(); runMs(6000);
    printf("white breathe lvl0 maxgap %ld visits\n", gapMax[0][0]);
  }
  printf("exclusivity violations (two channels of one LED lit at once): %d\n", exclViol);
  CHECK(exclViol == 0, "exclusivity");
  printf("sim_led: %d failures\n", fails);
  return fails != 0;
}
