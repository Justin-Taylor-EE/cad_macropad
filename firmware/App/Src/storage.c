#include "storage.h"
#include "flash_port.h"
#include <string.h>

// Bank layout, in 32-bit words:
//   [0] generation  [1] ~generation  [2] format  [3] magic (written last: the bank is complete)
//   then records:
//   [0] slot | type << 8 | step count << 16
//   [1..] steps, two per word, padded with 0xFFFF
//   [last] CRC-32 of the words before it (written last: the record is complete)
#define BANK_MAGIC     0x4D41434Fu   // "MACO"
#define BANK_FORMAT    1u
#define HEADER_WORDS   4u
#define ERASED         0xFFFFFFFFu

#define MAX_RECORD_WORDS (1u + (MACRO_MAX_STEPS + 1u) / 2u + 1u)

static bool     s_ready;                // the active bank has a valid header
static int      s_bank;                 // active bank
static uint32_t s_generation;
static uint32_t s_end;                  // first free word in the active bank
static uint32_t s_slot_offset[NUM_SLOTS];   // word offset of the slot's record, 0 = none

static uint32_t record_words(uint32_t steps) {
  return 1u + (steps + 1u) / 2u + 1u;
}

static uint32_t crc32_words(const uint32_t* data, uint32_t words) {
  uint32_t crc = 0xFFFFFFFFu;
  for (uint32_t i = 0; i < words; i++) {
    crc ^= data[i];
    for (int b = 0; b < 32; b++) {
      crc = (crc >> 1) ^ (0xEDB88320u & (0u - (crc & 1u)));
    }
  }
  return ~crc;
}

static bool blank_from(int bank, uint32_t offset) {
  const uint32_t* p = flash_port_bank(bank);
  for (uint32_t i = offset; i < FLASH_BANK_WORDS; i++) {
    if (p[i] != ERASED) {
      return false;
    }
  }
  return true;
}

static bool bank_valid(int bank, uint32_t* generation) {
  const uint32_t* p = flash_port_bank(bank);
  *generation = p[0];
  return p[3] == BANK_MAGIC && p[2] == BANK_FORMAT && p[1] == ~p[0];
}

// Words in the record at `offset`, or 0 if there is no valid record there.
static uint32_t check_record(const uint32_t* bank, uint32_t offset) {
  if (offset >= FLASH_BANK_WORDS || bank[offset] == ERASED) {
    return 0;
  }
  const uint32_t head  = bank[offset];
  const uint32_t slot  = head & 0xFFu;
  const uint32_t type  = (head >> 8) & 0xFFu;
  const uint32_t steps = head >> 16;
  if (slot >= NUM_SLOTS || type > MACRO_SEQUENCE || steps > MACRO_MAX_STEPS) {
    return 0;
  }
  const uint32_t words = record_words(steps);
  if (offset + words > FLASH_BANK_WORDS || crc32_words(bank + offset, words - 1) != bank[offset + words - 1]) {
    return 0;
  }
  return words;
}

// Reads the active bank's log. Stops at the first record that is not complete.
static void load_bank(int bank, uint32_t generation) {
  const uint32_t* p = flash_port_bank(bank);
  s_bank = bank;
  s_generation = generation;
  s_end = HEADER_WORDS;
  memset(s_slot_offset, 0, sizeof(s_slot_offset));

  uint32_t words;
  while ((words = check_record(p, s_end)) != 0) {
    const uint32_t type = (p[s_end] >> 8) & 0xFFu;
    s_slot_offset[p[s_end] & 0xFFu] = type == MACRO_NONE ? 0 : s_end;
    s_end += words;
  }
}

static bool prepare_blank(int bank) {
  return blank_from(bank, 0) || (flash_port_erase(bank) && blank_from(bank, 0));
}

// Starts a new bank with the live macros of the active one. The active bank stays in charge
// until the new one's magic is written.
static bool compact(void) {
  const uint32_t* src = flash_port_bank(s_bank);
  const int       dst = 1 - s_bank;
  if (!prepare_blank(dst)) {
    return false;
  }

  const uint32_t generation = s_generation + 1;
  const uint32_t header[HEADER_WORDS] = {generation, ~generation, BANK_FORMAT, BANK_MAGIC};
  uint32_t end = HEADER_WORDS;
  for (uint8_t slot = 0; slot < NUM_SLOTS; slot++) {
    const uint32_t from = s_slot_offset[slot];
    if (from == 0) {
      continue;
    }
    const uint32_t words = record_words(src[from] >> 16);
    if (!flash_port_write(dst, end, src + from, words)) {
      return false;
    }
    end += words;
  }
  if (!flash_port_write(dst, 0, header, HEADER_WORDS)) {
    return false;
  }
  load_bank(dst, generation);
  s_ready = true;
  return true;
}

void storage_init(void) {
  uint32_t gen[FLASH_BANKS];
  bool     valid[FLASH_BANKS];
  for (int b = 0; b < FLASH_BANKS; b++) {
    valid[b] = bank_valid(b, &gen[b]);
  }

  if (valid[0] || valid[1]) {
    int newest = valid[0] ? 0 : 1;
    if (valid[0] && valid[1] && (int32_t)(gen[1] - gen[0]) > 0) {
      newest = 1;
    }
    load_bank(newest, gen[newest]);
    s_ready = true;
  } else {
    // First boot (or nothing readable): an empty log. compact() writes it to bank 0.
    s_ready = false;
    s_bank = 1;
    s_generation = 0;
    s_end = HEADER_WORDS;
    memset(s_slot_offset, 0, sizeof(s_slot_offset));
    compact();
  }

  // Move to a fresh bank when this one is half full, or when power was lost during a save and
  // left a broken record at the end (nothing may be appended after one).
  if (s_end > FLASH_BANK_WORDS / 2 || !blank_from(s_bank, s_end)) {
    compact();
  }
  // Have the other bank erased and ready, so that saving does not need to.
  prepare_blank(1 - s_bank);
}

macro_t storage_get(uint8_t slot) {
  macro_t m = {MACRO_NONE, 0, NULL};
  if (slot < NUM_SLOTS && s_slot_offset[slot] != 0) {
    const uint32_t* rec = flash_port_bank(s_bank) + s_slot_offset[slot];
    m.type  = (macro_type_t)((rec[0] >> 8) & 0xFFu);
    m.count = (uint16_t)(rec[0] >> 16);
    m.steps = (const macro_step_t*)(rec + 1);
  }
  return m;
}

static bool append(const uint32_t* record, uint32_t words) {
  if (!s_ready || s_end + words > FLASH_BANK_WORDS || !blank_from(s_bank, s_end)) {
    return false;
  }
  return flash_port_write(s_bank, s_end, record, words) && check_record(flash_port_bank(s_bank), s_end) == words;
}

bool storage_save(uint8_t slot, const macro_t* macro) {
  static uint32_t record[MAX_RECORD_WORDS];
  const uint32_t steps = macro->type == MACRO_NONE ? 0 : macro->count;
  if (slot >= NUM_SLOTS || steps > MACRO_MAX_STEPS) {
    return false;
  }
  if (macro->type == MACRO_NONE && s_slot_offset[slot] == 0) {
    return true;   // already clear
  }

  const uint32_t words = record_words(steps);
  memset(record, 0xFF, sizeof(record));
  record[0] = (uint32_t) slot | ((uint32_t) macro->type << 8) | (steps << 16);
  if (steps) {
    memcpy(&record[1], macro->steps, steps * sizeof(macro_step_t));
  }
  record[words - 1] = crc32_words(record, words - 1);

  if (!append(record, words)) {
    // Bank full, or a write failed: continue in a fresh bank, then try once more. The old
    // record is carried over first, so a second failure still leaves the old macro.
    if (!compact() || !append(record, words)) {
      return false;
    }
  }
  s_slot_offset[slot] = macro->type == MACRO_NONE ? 0 : s_end;
  s_end += words;
  return true;
}

uint32_t storage_bytes_used(void) {
  return s_end * 4u;
}
