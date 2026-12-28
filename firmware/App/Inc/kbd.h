#ifndef KBD_H
#define KBD_H

#include <stdbool.h>
#include <stdint.h>

// Decodes the reports of the keyboard(s) on the USB-A port into key presses and releases.
// `itf` is TinyUSB's HID interface index; one keyboard may use several.

#define KBD_MAX_ITF 8

// report_id: the keyboard's report ID from its report descriptor, 0 if it has none.
void kbd_mount(uint8_t itf, uint8_t report_id);
void kbd_unmount(uint8_t itf);            // releases whatever it still held
// Returns true if a key was pressed (not just released).
bool kbd_report(uint8_t itf, const uint8_t* report, uint16_t len);
bool kbd_present(void);                   // at least one keyboard is attached

// Builds the lock-light report (bit 0 Num, 1 Caps, 2 Scroll) in the format this keyboard uses.
// Returns its length, or 0 if the interface is no keyboard or its format is not known yet.
uint8_t kbd_led_report(uint8_t itf, uint8_t leds, uint8_t out[2], uint8_t* report_id);

#endif
