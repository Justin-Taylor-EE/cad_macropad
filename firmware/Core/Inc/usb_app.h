#ifndef USB_APP_H
#define USB_APP_H

#include <stdbool.h>
#include <stdint.h>

void usb_app_init(void);
void usb_app_task(void);

bool usb_pc_mounted(void);
bool usb_terminal_open(void);        // CDC port opened (DTR set) on the PC
uint8_t usb_host_device_count(void); // devices enumerated on the USB-A port (hubs included)
bool usb_host_keyboard(void);        // a boot-protocol keyboard is attached
// The last key typed on the attached keyboard, e.g. "a" or "Ctrl+Shift+F5"; "" if none yet.
const char* usb_host_last_key(void);
void usb_host_print_keyboards(void);   // logs the report format of each keyboard

// Implemented by main.c: one character typed in the PC's serial terminal.
void app_on_command(char c);
// Implemented by main.c: the terminal was just opened, print a banner.
void app_on_terminal_open(void);

#endif
