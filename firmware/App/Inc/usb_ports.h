#ifndef USB_PORTS_H
#define USB_PORTS_H

#include <stdbool.h>
#include <stdint.h>

// USB-C port to the PC (HID keyboard + mouse, serial log) and USB-A port for the keyboard.
// Sending reports is declared in player.h; key events from the keyboard go through kbd.c.

void usb_ports_init(void);
void usb_ports_task(void);

bool usb_pc_connected(void);   // configured by a PC, asleep or not
bool usb_pc_ready(void);       // ... and awake: reports get through
void usb_pc_wake(void);        // wakes a sleeping PC, if it allows that

// Implemented by main.c.
void on_terminal_open(void);
void on_terminal_command(char c);

#endif
