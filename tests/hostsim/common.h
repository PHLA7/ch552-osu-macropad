/* host glue shared by the sims: includes the REAL firmware sketch + driver */
#include <Arduino.h>
#include <string.h>
uint8_t P1 = 0xFF, P3 = 0xFF;
unsigned long simMillis = 0;
int simPin32 = 1, simPin14 = 1;
uint8_t eep[128];
int eepWrites = 0;
uint8_t eeprom_read_byte(uint8_t a) { return eep[a & 127]; }
void eeprom_write_byte(uint8_t a, uint8_t v) { eep[a & 127] = v; eepWrites++; }
void USBInit(void) {}
int hostKey[256]; int usbCallsInMenu = 0; int doublePress = 0, strayRelease = 0, totalPress = 0;
extern uint8_t menuMode;
uint8_t Keyboard_press(uint8_t k) { if (menuMode != 0) usbCallsInMenu++; if (hostKey[k]) doublePress++; hostKey[k] = 1; totalPress++; return 1; }
uint8_t Keyboard_release(uint8_t k) { if (menuMode != 0) usbCallsInMenu++; hostKey[k] = 0; return 1; }
#ifndef FW_INO
#define FW_INO "osu_macropad.ino" /* found via -I firmware/osu_macropad */
#endif
#include FW_INO
/* LED pin observation (active-low). idx: led*3 + ch */
static const uint8_t obsPort[6] = {1, 3, 3, 1, 3, 3};
static const uint8_t obsBit[6] = {7, 1, 0, 1, 3, 4};
static inline int ledOn(int led, int ch) {
  int i = led * 3 + ch; uint8_t p = obsPort[i] == 1 ? P1 : P3;
  return !((p >> obsBit[i]) & 1);
}
