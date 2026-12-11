/*
  LED mixing diagnostic (no USB: the pad will not enumerate while this runs).

  Steps, 2 s each, then a 0.5 s dark gap:
    1-3   R, G, B alone
    4-7   R+G, G+B, R+B, R+G+B with all channels ON TOGETHER (static)
    8-11  the same four mixes, TIME-MULTIPLEXED (one channel on at a time)
  If the static mixes look like a single primary but the multiplexed ones
  look right, the channels fight over a shared current-limiting resistor
  and the firmware should multiplex. If both look equally tinted, it is
  just colour balance.

  cli board options: usb_settings=user148
*/
// Each step 2 s: R,G,B, then R+G,G+B,R+B,RGB STATIC (all on together),
// then the same pairs/triple TIME-MULTIPLEXED (one channel at a time, ~1 kHz).
__code uint8_t LP[3][2] = {{17, 11}, {31, 33}, {30, 34}};
__code uint8_t M[7] = {1, 2, 4, 3, 6, 5, 7};
void ch(uint8_t c, uint8_t on) { digitalWrite(LP[c][0], !on); digitalWrite(LP[c][1], !on); }
void setup() {
  for (uint8_t c = 0; c < 3; c++) { ch(c, 0); pinMode(LP[c][0], OUTPUT); pinMode(LP[c][1], OUTPUT); }
}
void loop() {
  for (uint8_t s = 0; s < 11; s++) {
    uint8_t m = (s < 7) ? M[s] : M[s - 4];
    unsigned long t0 = millis();
    while (millis() - t0 < 2000) {
      if (s < 7) { for (uint8_t c = 0; c < 3; c++) ch(c, m & (1 << c)); }
      else for (uint8_t c = 0; c < 3; c++) {
        if (m & (1 << c)) { ch(c, 1); delayMicroseconds(300); ch(c, 0); }
      }
    }
    for (uint8_t c = 0; c < 3; c++) ch(c, 0);
    delay(500);
  }
}
