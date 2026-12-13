#include "common.h"
static int fails = 0;
#define CHECK(c, ...) do { if (!(c)) { fails++; printf("FAIL: " __VA_ARGS__); printf("\n"); } } while (0)
static void boot(void) { savedColor = LED_DEFAULT_COLOR; savedLevel = LED_DEFAULT_LEVEL; savedEffect = LED_DEFAULT_EFFECT; ledMenuInit(); }
static int isDefault(void) { return savedColor == LED_COLOR_WHITE && savedLevel == LED_DEFAULT_LEVEL && savedEffect == LED_EFFECT_STEADY && ledColor == savedColor && ledLevel == savedLevel && ledEffect == savedEffect; }
int main(void) {
  memset(eep, 0xFF, sizeof eep); eepWrites = 0; boot();
  CHECK(isDefault() && eepWrites == 0, "fresh chip -> defaults, no write at boot");
  /* v1.0.0 record: magic 0xA7, (level<<4)|colour, ~packed. Must read as nothing stored. */
  for (int c = 0; c < 8; c++) for (int l = 0; l < 16; l++) {
    memset(eep, 0xFF, sizeof eep); eep[0] = 0xA7; eep[1] = (l << 4) | c; eep[2] = ~eep[1]; boot();
    CHECK(isDefault(), "v1.0.0 data c=%d l=%d not ignored", c, l);
  }
  /* round trip every valid combination */
  for (int c = 0; c < LED_NUM_COLORS; c++) for (int l = 0; l < LED_NUM_LEVELS; l++) for (int e = 0; e < LED_NUM_EFFECTS; e++) {
    Led_saveSettings(c, l, e); boot();
    CHECK(savedColor == c && savedLevel == l && savedEffect == e, "round trip %d %d %d", c, l, e);
  }
  /* write-only-changed */
  Led_saveSettings(5, 2, 2); eepWrites = 0; Led_saveSettings(5, 2, 2);
  CHECK(eepWrites == 0, "unchanged save wrote %d bytes", eepWrites);
  Led_saveSettings(5, 3, 2); CHECK(eepWrites == 2, "one field changed wrote %d bytes (expect data+check)", eepWrites);
  /* invalid effect with consistent check -> defaults */
  memset(eep, 0xFF, sizeof eep); eep[0] = LED_EEPROM_MAGIC; eep[1] = 0x73; eep[2] = 3; eep[3] = (uint8_t)~(uint8_t)(eep[1] + eep[2]); boot();
  CHECK(isDefault(), "effect 3 accepted");
  for (int l = LED_NUM_LEVELS; l < 16; l++) { memset(eep, 0xFF, sizeof eep); eep[0] = LED_EEPROM_MAGIC; eep[1] = (l << 4) | 3; eep[2] = 0; eep[3] = (uint8_t)~(uint8_t)(eep[1] + eep[2]); boot(); CHECK(isDefault(), "level %d accepted", l); }
  /* random garbage: never out-of-range values */
  srand(3); long accepted = 0;
  for (long i = 0; i < 2000000; i++) {
    for (int a = 0; a < 4; a++) eep[a] = rand();
    if (rand() % 4 == 0) eep[0] = LED_EEPROM_MAGIC;
    if (rand() % 8 == 0) eep[3] = (uint8_t)~(uint8_t)(eep[1] + eep[2]);
    unsigned int s = Led_loadSettings();
    if (s != LED_SETTINGS_NONE) {
      accepted++;
      CHECK(eep[0] == LED_EEPROM_MAGIC && LED_SETTINGS_COLOR(s) < LED_NUM_COLORS && LED_SETTINGS_LEVEL(s) <= LED_MAX_LEVEL && LED_SETTINGS_EFFECT(s) < LED_NUM_EFFECTS, "garbage accepted");
    }
  }
  /* torn save: power lost after each byte of a save over a different old record */
  for (int cut = 0; cut <= 4; cut++) {
    Led_saveSettings(3, 4, 1); uint8_t old[4]; memcpy(old, eep, 4);
    Led_saveSettings(12, 2, 2); uint8_t nw[4]; memcpy(nw, eep, 4);
    memcpy(eep, old, 4); memcpy(eep, nw, cut); boot();
    int okOld = savedColor == 3 && savedLevel == 4 && savedEffect == 1, okNew = savedColor == 12 && savedLevel == 2 && savedEffect == 2;
    CHECK(okOld || okNew || isDefault(), "torn save cut=%d gave %d/%d/%d", cut, savedColor, savedLevel, savedEffect);
    printf("torn save after %d bytes -> %s\n", cut, okNew ? "new" : okOld ? "old" : "defaults");
  }
  printf("sim_persist: garbage records accepted (all valid): %ld, failures=%d\n", accepted, fails);
  return fails != 0;
}
