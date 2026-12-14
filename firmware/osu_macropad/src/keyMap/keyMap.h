#ifndef __KEY_MAP_H__
#define __KEY_MAP_H__

/*
  Which keys each switch sends.

  Two layers, the second one wins when present:
    1. Compile-time defaults: SWITCH1_KEYS / SWITCH2_KEYS (one key, or a
       combo of up to KEYMAP_MAX_KEYS keys separated by commas). Default
       'z' and 'x'. Set them with -D flags or edit them below.
    2. A key record in DataFlash, written by the flash script
       (flasher/flash.sh, flash-windows.bat). Lets people change keys
       without compiling. The firmware only ever READS it.

  Build with -DIGNORE_STORED_KEYS to always use the compiled keys.

  DataFlash record (bytes KEYMAP_ADDR .. KEYMAP_ADDR + 11; the LED
  settings use bytes 0-3 and never touch these):
    +0       magic KEYMAP_MAGIC
    +1       number of keys for switch 1 (1..KEYMAP_MAX_KEYS)
    +2       number of keys for switch 2 (1..KEYMAP_MAX_KEYS)
    +3..+6   switch 1 keys (unused slots 0)
    +7..+10  switch 2 keys (unused slots 0)
    +11      check byte: ~(sum of bytes +0..+10), 8-bit
  Key values are the same codes Keyboard_press() takes: ASCII for
  printable keys, 0x80-0x87 modifiers, 0xB0-0xFB special keys (see
  src/userUsbHidKeyboard/USBHIDKeyboard.h).

  Corruption safety: the record is used only if the magic, both counts,
  every used key (non-zero), every unused slot (zero) and the check byte
  are all valid. Anything else (erased flash, stock-firmware leftovers,
  a half-finished write, a flipped bit) falls back to the compiled keys.
*/

#ifndef SWITCH1_KEYS
#define SWITCH1_KEYS 'z'
#endif
#ifndef SWITCH2_KEYS
#define SWITCH2_KEYS 'x'
#endif

#define KEYMAP_MAX_KEYS 4
#define KEYMAP_ADDR 0x10
#define KEYMAP_MAGIC 0x4B  // 'K'
#define KEYMAP_LEN 12

static __code uint8_t keyMapDefault1[] = {SWITCH1_KEYS};
static __code uint8_t keyMapDefault2[] = {SWITCH2_KEYS};

// Compile-time check: at most KEYMAP_MAX_KEYS keys per switch.
typedef char keyMapTooManyKeys1[(sizeof(keyMapDefault1) <= KEYMAP_MAX_KEYS) ? 1 : -1];
typedef char keyMapTooManyKeys2[(sizeof(keyMapDefault2) <= KEYMAP_MAX_KEYS) ? 1 : -1];

// keyMapKeys[s] / keyMapCount[s]: keys of switch s+1, filled by keyMapLoad().
static __xdata uint8_t keyMapKeys[2][KEYMAP_MAX_KEYS];
static __xdata uint8_t keyMapCount[2];

#ifndef IGNORE_STORED_KEYS
// 1 if the DataFlash record is valid, 0 otherwise.
static uint8_t keyMapRecordValid(void) {
  uint8_t sum = 0;
  for (uint8_t i = 0; i < KEYMAP_LEN - 1; i++) {
    sum += eeprom_read_byte(KEYMAP_ADDR + i);
  }
  if (eeprom_read_byte(KEYMAP_ADDR) != KEYMAP_MAGIC ||
      eeprom_read_byte(KEYMAP_ADDR + KEYMAP_LEN - 1) != (uint8_t)~sum) {
    return 0;
  }
  for (uint8_t s = 0; s < 2; s++) {
    uint8_t n = eeprom_read_byte(KEYMAP_ADDR + 1 + s);
    if (n == 0 || n > KEYMAP_MAX_KEYS) {
      return 0;
    }
    for (uint8_t i = 0; i < KEYMAP_MAX_KEYS; i++) {
      uint8_t k = eeprom_read_byte(KEYMAP_ADDR + 3 + s * KEYMAP_MAX_KEYS + i);
      if ((i < n) != (k != 0)) {
        return 0;  // used slot empty, or unused slot not empty
      }
    }
  }
  return 1;
}
#endif

static void keyMapLoad(void) {
#ifndef IGNORE_STORED_KEYS
  if (keyMapRecordValid()) {
    for (uint8_t s = 0; s < 2; s++) {
      keyMapCount[s] = eeprom_read_byte(KEYMAP_ADDR + 1 + s);
      for (uint8_t i = 0; i < KEYMAP_MAX_KEYS; i++) {
        keyMapKeys[s][i] =
            eeprom_read_byte(KEYMAP_ADDR + 3 + s * KEYMAP_MAX_KEYS + i);
      }
    }
    return;
  }
#endif
  keyMapCount[0] = sizeof(keyMapDefault1);
  keyMapCount[1] = sizeof(keyMapDefault2);
  for (uint8_t i = 0; i < KEYMAP_MAX_KEYS; i++) {
    keyMapKeys[0][i] = (i < sizeof(keyMapDefault1)) ? keyMapDefault1[i] : 0;
    keyMapKeys[1][i] = (i < sizeof(keyMapDefault2)) ? keyMapDefault2[i] : 0;
  }
}

// Press switch s's keys in order (s = 0 for switch 1, 1 for switch 2).
static void keyMapPress(uint8_t s) {
  for (uint8_t i = 0; i < keyMapCount[s]; i++) {
    Keyboard_press(keyMapKeys[s][i]);
  }
}

// Release switch s's keys in reverse order.
static void keyMapRelease(uint8_t s) {
  uint8_t i = keyMapCount[s];
  while (i != 0) {
    Keyboard_release(keyMapKeys[s][--i]);
  }
}

#endif
