#ifndef STORAGE_H
#define STORAGE_H

#include <stdbool.h>
#include <stdint.h>
#include "macro.h"

// Macros in internal flash.
//
// Two banks (one 128 KB sector each). The active bank is an append-only log: saving a macro
// adds a record, and the last valid record of a slot wins. When the bank fills up, the live
// macros are copied to the other bank. Power can be lost at any moment: the macro being saved
// is then either the old or the new one, and all others are untouched.

// Finds the active bank and tidies up. Erasing a sector takes 1-2 s and stops the CPU, so call
// this before USB starts; it leaves enough room that saving almost never has to erase.
void storage_init(void);

// The slot's macro (type MACRO_NONE if it has none). `steps` points into flash and stays valid
// until the next storage_save().
macro_t storage_get(uint8_t slot);

// Saves a macro; type MACRO_NONE clears the slot. Returns false if flash could not be written,
// in which case the old macro is kept.
bool storage_save(uint8_t slot, const macro_t* macro);

uint32_t storage_bytes_used(void);

#endif
