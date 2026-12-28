#ifndef PLAYER_H
#define PLAYER_H

#include <stdbool.h>
#include <stdint.h>
#include "macro.h"

// Turns macros and the passed-through keyboard into HID reports for the PC.
//
// Everything goes through one first-in first-out queue, so a macro and live typing never mix
// (a Shift from one cannot leak into the other). Every accepted key press has a place in the
// queue reserved for its release, so a full queue can drop a press but never leave a key stuck.

void player_init(void);

// Call every main-loop pass.
void player_task(uint32_t now_ms);

// A macropad key went down / up. A MACRO_KEY is held in between; a MACRO_SEQUENCE plays once.
void player_slot_down(uint8_t slot);
void player_slot_up(uint8_t slot);
// Press and release at once, for an encoder detent.
void player_slot_tap(uint8_t slot);
// Releases every MACRO_KEY that is still held, for when key-up events stop coming here.
void player_release_slots(void);

// One key of the passed-through keyboard.
void player_live_key(uint8_t usage, bool down);

// Mouse wheel, + = away from the user. Movements that pile up are added together.
void player_scroll(int detents);

// Drops everything queued and releases all keys. Must be called before storage_save(), because
// queued macros are read straight from flash.
void player_flush(void);

bool player_busy(void);   // something is queued or a key is held

// Implemented by usb_ports.c. Return false if the PC cannot take a report right now.
bool hid_send_keyboard(uint8_t modifiers, const uint8_t keys[6]);
bool hid_send_wheel(int8_t detents);

#endif
