#ifndef __BOOT_ENTRY_H__
#define __BOOT_ENTRY_H__

/*
  "Hold switch 1 while plugging in" -> USB programming mode.

  Call bootEntryCheck() first thing in setup(), before USBInit(). If the
  switch on BOOT_ENTRY_PIN is held down at power-up, the chip jumps to its
  ROM USB bootloader instead of starting the sketch, exactly as if D+ had
  been pulled up with a resistor while plugging in. The pad then shows up
  as 4348:55e0 and any flasher (flasher/flash.sh, wchisp, chprog) can
  write new code. Unplug to leave without flashing.

  Entering it blinks both LEDs red twice (see below).

  Normal start-up costs BOOT_ENTRY_SETTLE_MS once (pull-up settling), and
  nothing at all afterwards.

  The same file is copied into every sketch in tools/, so whatever is on
  the pad, holding switch 1 while plugging in gets you back to programming
  mode. Keep the copies identical.

  Jump sequence taken from ch55xduino's own CDC "1200 baud touch"
  bootloader entry (cores/ch55xduino/USBCDC.c): USB off, interrupts off,
  timers reset, then wait 100 ms so the host notices the disconnect before
  the bootloader enumerates.
*/

/*
  Feedback: if the LED pins are known (LED1_R_PIN / LED2_R_PIN and
  LED_ACTIVE_HIGH from src/ledControl/ledControl.h, included before this
  file), both LEDs blink red twice before the jump, in both the plain and
  the RGB build. The tools don't know the LED pins, so they enter
  programming mode without blinking.
*/
#if defined(LED1_R_PIN) && defined(LED2_R_PIN) && defined(LED_ACTIVE_HIGH)
#define BOOT_ENTRY_BLINK
#define BOOT_ENTRY_BLINK_MS 150

static void bootEntryRed(uint8_t on) {
  uint8_t level = (on == LED_ACTIVE_HIGH) ? HIGH : LOW;
#if LED1_R_PIN >= 0
  digitalWrite(LED1_R_PIN, level);
  pinMode(LED1_R_PIN, OUTPUT);
#endif
#if LED2_R_PIN >= 0
  digitalWrite(LED2_R_PIN, level);
  pinMode(LED2_R_PIN, OUTPUT);
#endif
}
#endif

#ifndef BOOT_ENTRY_PIN
#define BOOT_ENTRY_PIN 32  // P3.2: switch 1 on this pad
#endif
#define BOOT_ENTRY_SETTLE_MS 5  // let the internal pull-up charge the pin
#define BOOT_ENTRY_HOLD_MS 50   // must read "pressed" this long (debounce)

static void bootEntryCheck(void) {
  pinMode(BOOT_ENTRY_PIN, INPUT_PULLUP);
  delay(BOOT_ENTRY_SETTLE_MS);
  for (uint8_t i = 0; i < BOOT_ENTRY_HOLD_MS; i++) {
    if (digitalRead(BOOT_ENTRY_PIN)) {
      return;  // released (or never pressed): start normally
    }
    delay(1);
  }
#ifdef BOOT_ENTRY_BLINK
  for (uint8_t i = 0; i < 2; i++) {
    bootEntryRed(1);
    delay(BOOT_ENTRY_BLINK_MS);
    bootEntryRed(0);
    delay(BOOT_ENTRY_BLINK_MS);
  }
#endif
#ifdef __SDCC
  USB_CTRL = 0;
  EA = 0;  // the bootloader needs all interrupts off
  TMOD = 0;
  delayMicroseconds(50000);
  delayMicroseconds(50000);
  __asm__("lcall #0x3800");  // CH552 bootloader (BOOT_LOAD_ADDR)
  while (1)
    ;
#endif
}

#endif
