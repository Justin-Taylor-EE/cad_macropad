#ifndef FLASH_PORT_H
#define FLASH_PORT_H

#include <stdbool.h>
#include <stdint.h>

// The two flash banks used by storage.c. flash_port.c implements this on the STM32F405;
// the unit tests implement it on a RAM array.

#define FLASH_BANKS       2
#define FLASH_BANK_WORDS  (128u * 1024u / 4u)

const uint32_t* flash_port_bank(int bank);             // memory-mapped, FLASH_BANK_WORDS words
bool flash_port_erase(int bank);
// Programs words that are currently erased. Returns false on error.
bool flash_port_write(int bank, uint32_t word_offset, const uint32_t* data, uint32_t words);

#endif
