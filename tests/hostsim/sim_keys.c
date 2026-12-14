/* Key record in DataFlash: precedence, validation, corruption, and that the
   LED settings save never touches it. Also checks what the switches send. */
#include "common.h"
static int fails = 0;
#define CHECK(c, ...) do { if (!(c)) { fails++; printf("FAIL: " __VA_ARGS__); printf("\n"); } } while (0)

static int isDefaultKeys(void) {
  return keyMapCount[0] == 1 && keyMapKeys[0][0] == 'z' && keyMapCount[1] == 1 && keyMapKeys[1][0] == 'x';
}
static void putRecord(int n1, const uint8_t *k1, int n2, const uint8_t *k2) {
  uint8_t *r = &eep[KEYMAP_ADDR]; uint8_t sum = 0;
  memset(r, 0, KEYMAP_LEN);
  r[0] = KEYMAP_MAGIC; r[1] = n1; r[2] = n2;
  for (int i = 0; i < n1; i++) r[3 + i] = k1[i];
  for (int i = 0; i < n2; i++) r[7 + i] = k2[i];
  for (int i = 0; i < KEYMAP_LEN - 1; i++) sum += r[i];
  r[KEYMAP_LEN - 1] = ~sum;
}

int main(void) {
  const uint8_t ctrlC[] = {0x80, 'c'}, a[] = {'a'}, four[] = {0x80, 0x81, 0x82, 'q'};
  /* fresh chip -> compiled defaults */
  memset(eep, 0xFF, sizeof eep); keyMapLoad();
  CHECK(isDefaultKeys(), "erased flash -> compiled z/x");
  memset(eep, 0x00, sizeof eep); keyMapLoad();
  CHECK(isDefaultKeys(), "all-zero flash -> compiled z/x");
  /* valid record overrides */
  memset(eep, 0xFF, sizeof eep); putRecord(1, a, 2, ctrlC); keyMapLoad();
  CHECK(keyMapCount[0] == 1 && keyMapKeys[0][0] == 'a' && keyMapCount[1] == 2 && keyMapKeys[1][0] == 0x80 && keyMapKeys[1][1] == 'c', "valid record used");
  putRecord(4, four, 4, four); keyMapLoad();
  CHECK(keyMapCount[0] == 4 && keyMapKeys[1][3] == 'q', "4-key combos used");
  /* every single-bit flip of a valid record is rejected */
  putRecord(1, a, 2, ctrlC);
  uint8_t good[KEYMAP_LEN]; memcpy(good, &eep[KEYMAP_ADDR], KEYMAP_LEN);
  int flips = 0;
  for (int byte = 0; byte < KEYMAP_LEN; byte++) for (int bit = 0; bit < 8; bit++) {
    memcpy(&eep[KEYMAP_ADDR], good, KEYMAP_LEN); eep[KEYMAP_ADDR + byte] ^= 1 << bit; keyMapLoad();
    CHECK(isDefaultKeys(), "bit flip byte %d bit %d accepted", byte, bit); flips++;
  }
  /* half-written record (bytes after a cut-off still erased 0xFF) */
  for (int cut = 0; cut < KEYMAP_LEN; cut++) {
    memset(&eep[KEYMAP_ADDR], 0xFF, KEYMAP_LEN); memcpy(&eep[KEYMAP_ADDR], good, cut); keyMapLoad();
    CHECK(isDefaultKeys(), "record cut after %d bytes accepted", cut);
  }
  /* bad counts / holes with a correct check byte */
  int badCounts[] = {0, 5, 255};
  for (int i = 0; i < 3; i++) {
    putRecord(1, a, 1, a); eep[KEYMAP_ADDR + 1] = badCounts[i];
    uint8_t sum = 0; for (int j = 0; j < KEYMAP_LEN - 1; j++) sum += eep[KEYMAP_ADDR + j]; eep[KEYMAP_ADDR + KEYMAP_LEN - 1] = ~sum;
    keyMapLoad(); CHECK(isDefaultKeys(), "count %d accepted", badCounts[i]);
  }
  { const uint8_t hole[] = {'a', 0}; putRecord(2, hole, 1, a); keyMapLoad(); CHECK(isDefaultKeys(), "zero key in used slot accepted"); }
  { putRecord(1, a, 1, a); eep[KEYMAP_ADDR + 5] = 'b';
    uint8_t sum = 0; for (int j = 0; j < KEYMAP_LEN - 1; j++) sum += eep[KEYMAP_ADDR + j]; eep[KEYMAP_ADDR + KEYMAP_LEN - 1] = ~sum;
    keyMapLoad(); CHECK(isDefaultKeys(), "junk in unused slot accepted"); }
  /* random garbage */
  srand(7); long accepted = 0;
  for (long i = 0; i < 2000000; i++) {
    for (int j = 0; j < KEYMAP_LEN; j++) eep[KEYMAP_ADDR + j] = rand();
    keyMapLoad();
    if (!isDefaultKeys()) { accepted++;
      for (int s = 0; s < 2; s++) { CHECK(keyMapCount[s] >= 1 && keyMapCount[s] <= KEYMAP_MAX_KEYS, "garbage gave count %d", keyMapCount[s]);
        for (int k = 0; k < keyMapCount[s]; k++) CHECK(keyMapKeys[s][k] != 0, "garbage gave zero key"); }
    }
  }
  /* LED save never touches the key record */
  memset(eep, 0xFF, sizeof eep); putRecord(1, a, 2, ctrlC); memcpy(good, &eep[KEYMAP_ADDR], KEYMAP_LEN);
  for (int c = 0; c < LED_NUM_COLORS; c++) Led_saveSettings(c, c % LED_NUM_LEVELS, c % LED_NUM_EFFECTS);
  CHECK(memcmp(good, &eep[KEYMAP_ADDR], KEYMAP_LEN) == 0, "LED save changed the key record");
  /* the switches send the stored combo: press in order, release in reverse */
  memset(hostKey, 0, sizeof hostKey); keyMapLoad();
  keyMapPress(1); CHECK(hostKey[0x80] && hostKey['c'], "combo not held");
  keyMapRelease(1); CHECK(!hostKey[0x80] && !hostKey['c'], "combo not released");
  printf("sim_keys: %d bit flips and %d cut-offs rejected, random records accepted (all valid): %ld, failures=%d\n", flips, KEYMAP_LEN, accepted, fails);
  return fails != 0;
}
