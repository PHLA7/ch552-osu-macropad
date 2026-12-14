#ifndef HOST_ARDUINO_STUB_H
#define HOST_ARDUINO_STUB_H
#include <stdint.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#define __code
#define __xdata
#define __data
#define __USB_HID_KBD_H__ /* skip the real keyboard header */
#define HIGH 1
#define LOW 0
#define INPUT_PULLUP 2
#define OUTPUT 1
extern uint8_t P1, P3;
extern unsigned long simMillis;
extern int simPin32, simPin14; /* physical level: 0 = pressed */
static inline unsigned long millis(void) { return simMillis; }
static inline uint8_t digitalRead(uint8_t pin) { return pin == 32 ? simPin32 : pin == 14 ? simPin14 : 1; }
static inline void digitalWrite(uint8_t pin, uint8_t v) {
  uint8_t *port = (pin / 10 == 1) ? &P1 : &P3; uint8_t m = 1u << (pin % 10);
  if (v) *port |= m; else *port &= ~m;
}
static inline void delay(unsigned long ms) { (void)ms; }
static inline void pinMode(uint8_t pin, uint8_t mode) { (void)pin; (void)mode; }
uint8_t eeprom_read_byte(uint8_t addr);
void eeprom_write_byte(uint8_t addr, uint8_t val);
void USBInit(void);
uint8_t Keyboard_press(uint8_t k);
uint8_t Keyboard_release(uint8_t k);
#endif
