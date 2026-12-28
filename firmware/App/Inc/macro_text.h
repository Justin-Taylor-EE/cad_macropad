#ifndef MACRO_TEXT_H
#define MACRO_TEXT_H

#include <stddef.h>
#include "macro.h"

// "SW5", "encoder right", ...
const char* slot_name(uint8_t slot);

// "Ctrl+Shift+S", "L I N E Enter", "(empty)"; ends in "..." if it does not fit.
void macro_describe(const macro_t* m, char* out, size_t out_len);

#endif
