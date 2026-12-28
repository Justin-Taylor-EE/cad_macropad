#include "fakes.h"
#include "flash_port.h"
#include "log.h"
#include "player.h"
#include <stdarg.h>
#include <stdio.h>
#include <string.h>

//------------- Random numbers -------------//
static uint32_t s_seed = 12345;
uint32_t rnd(void) {
  s_seed ^= s_seed << 13;
  s_seed ^= s_seed >> 17;
  s_seed ^= s_seed << 5;
  return s_seed;
}

//------------- Flash -------------//
static uint32_t s_flash[FLASH_BANKS][FLASH_BANK_WORDS];
int  fake_flash_budget = -1;
bool fake_flash_dead;
int  fake_flash_erases;
bool fake_flash_misuse;
bool fake_flash_broken;

void fake_flash_wipe(void) {
  memset(s_flash, 0xFF, sizeof(s_flash));
  fake_flash_budget = -1;
  fake_flash_dead = false;
  fake_flash_erases = 0;
  fake_flash_misuse = false;
  fake_flash_broken = false;
}

void fake_flash_garbage(int bank, uint32_t offset, uint32_t words) {
  for (uint32_t i = 0; i < words; i++) {
    s_flash[bank][offset + i] = rnd();
  }
}

const uint32_t* flash_port_bank(int bank) { return s_flash[bank]; }

static bool spend(void) {   // false: the power fails during this operation
  if (fake_flash_budget == 0) {
    fake_flash_dead = true;
    return false;
  }
  if (fake_flash_budget > 0) {
    fake_flash_budget--;
  }
  return true;
}

bool flash_port_erase(int bank) {
  if (fake_flash_dead || fake_flash_broken) {
    return false;
  }
  fake_flash_erases++;
  if (!spend()) {
    // An interrupted erase leaves a mix of old and erased words.
    for (uint32_t i = 0; i < FLASH_BANK_WORDS; i++) {
      if (rnd() & 1) {
        s_flash[bank][i] = 0xFFFFFFFFu;
      }
    }
    return false;
  }
  memset(s_flash[bank], 0xFF, sizeof(s_flash[bank]));
  return true;
}

bool flash_port_write(int bank, uint32_t word_offset, const uint32_t* data, uint32_t words) {
  for (uint32_t i = 0; i < words; i++) {
    if (fake_flash_dead || fake_flash_broken) {
      return false;
    }
    uint32_t* w = &s_flash[bank][word_offset + i];
    if (*w != 0xFFFFFFFFu) {
      fake_flash_misuse = true;
    }
    if (!spend()) {
      *w &= data[i] | rnd();   // an interrupted write clears only some of the bits
      return false;
    }
    *w &= data[i];
  }
  return true;
}

//------------- PC -------------//
pc_report_t pc_log[PC_LOG_LEN];
int pc_count;
int pc_wheel;
int pc_wheel_reports;
int pc_busy_percent;
static pc_report_t s_pc_now;
static char s_text[4096];
static size_t s_text_len;

void pc_reset(void) {
  pc_count = 0;
  pc_wheel = 0;
  pc_wheel_reports = 0;
  s_text_len = 0;
  s_text[0] = '\0';
}

bool pc_all_up(void) {
  static const pc_report_t up;
  return memcmp(&s_pc_now, &up, sizeof(up)) == 0;
}

const char* pc_text(void) { return s_text; }

bool hid_send_keyboard(uint8_t modifiers, const uint8_t keys[6]) {
  if ((int)(rnd() % 100) < pc_busy_percent) {
    return false;
  }
  for (int i = 0; i < 6; i++) {
    if (keys[i] && !memchr(s_pc_now.keys, keys[i], 6) && s_text_len + 4 < sizeof(s_text)) {
      char c = '?';
      if (keys[i] >= 0x04 && keys[i] <= 0x1D) c = (char)('a' + keys[i] - 0x04);
      else if (keys[i] >= 0x1E && keys[i] <= 0x27) c = "1234567890"[keys[i] - 0x1E];
      else if (keys[i] == 0x28) c = '\n';
      if (modifiers & 0x11) s_text[s_text_len++] = '^';
      if ((modifiers & 0x22) && c >= 'a' && c <= 'z') c = (char)(c - 32);
      s_text[s_text_len++] = c;
      s_text[s_text_len] = '\0';
    }
  }
  s_pc_now.mods = modifiers;
  memcpy(s_pc_now.keys, keys, 6);
  if (pc_count < PC_LOG_LEN) {
    pc_log[pc_count++] = s_pc_now;
  }
  return true;
}

bool hid_send_wheel(int8_t detents) {
  if ((int)(rnd() % 100) < pc_busy_percent) {
    return false;
  }
  pc_wheel += detents;
  pc_wheel_reports++;
  return true;
}

//------------- Log -------------//
char last_log[256];
void log_printf(const char* fmt, ...) {
  va_list ap;
  va_start(ap, fmt);
  vsnprintf(last_log, sizeof(last_log), fmt, ap);
  va_end(ap);
}
