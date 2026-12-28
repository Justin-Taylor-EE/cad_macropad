#include "flash_port.h"
#include "stm32f4xx_hal.h"

// Start of the MACROS region in the linker script: sectors 10 and 11, the last 256 KB of flash.
extern const uint32_t _macro_store_start[];

const uint32_t* flash_port_bank(int bank) {
  return _macro_store_start + (uint32_t) bank * FLASH_BANK_WORDS;
}

bool flash_port_erase(int bank) {
  FLASH_EraseInitTypeDef erase = {0};
  erase.TypeErase    = FLASH_TYPEERASE_SECTORS;
  erase.Sector       = bank == 0 ? FLASH_SECTOR_10 : FLASH_SECTOR_11;
  erase.NbSectors    = 1;
  erase.VoltageRange = FLASH_VOLTAGE_RANGE_3;   // 2.7-3.6 V: 32 bits at a time
  uint32_t bad_sector = 0;

  HAL_FLASH_Unlock();
  __HAL_FLASH_CLEAR_FLAG(FLASH_FLAG_EOP | FLASH_FLAG_OPERR | FLASH_FLAG_WRPERR |
                         FLASH_FLAG_PGAERR | FLASH_FLAG_PGPERR | FLASH_FLAG_PGSERR);
  const bool ok = HAL_FLASHEx_Erase(&erase, &bad_sector) == HAL_OK;   // also flushes the flash caches
  HAL_FLASH_Lock();
  return ok;
}

bool flash_port_write(int bank, uint32_t word_offset, const uint32_t* data, uint32_t words) {
  const uint32_t* dst = flash_port_bank(bank) + word_offset;
  bool ok = true;

  HAL_FLASH_Unlock();
  __HAL_FLASH_CLEAR_FLAG(FLASH_FLAG_EOP | FLASH_FLAG_OPERR | FLASH_FLAG_WRPERR |
                         FLASH_FLAG_PGAERR | FLASH_FLAG_PGPERR | FLASH_FLAG_PGSERR);
  for (uint32_t i = 0; i < words && ok; i++) {
    ok = HAL_FLASH_Program(FLASH_TYPEPROGRAM_WORD, (uint32_t)(uintptr_t)(dst + i), data[i]) == HAL_OK
         && *(volatile const uint32_t*)(dst + i) == data[i];
  }
  HAL_FLASH_Lock();
  return ok;
}
