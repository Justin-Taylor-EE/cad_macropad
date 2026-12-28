#ifndef FAKES_H
#define FAKES_H

#include <stdbool.h>
#include <stdint.h>

// Flash: a RAM array that behaves like the real thing (erase sets bits, programming clears them).
void fake_flash_wipe(void);
extern int  fake_flash_budget;       // power fails after this many word writes / erases; -1 = never
extern bool fake_flash_dead;         // set once the power has failed: nothing works until reset
extern int  fake_flash_erases;
extern bool fake_flash_misuse;       // a word was programmed without being erased first
extern bool fake_flash_broken;       // every write and erase fails
void fake_flash_garbage(int bank, uint32_t offset, uint32_t words);

// The PC: what the reports it received add up to.
typedef struct {
  uint8_t mods;
  uint8_t keys[6];
} pc_report_t;
#define PC_LOG_LEN 8192
extern pc_report_t pc_log[PC_LOG_LEN];
extern int  pc_count;
extern int  pc_wheel;                // sum of all wheel movement
extern int  pc_wheel_reports;
extern int  pc_busy_percent;         // how often the endpoint is still busy
void pc_reset(void);
bool pc_all_up(void);
// The typed text: a key press appends its letter/digit, upper case with Shift, '^x' with Ctrl.
const char* pc_text(void);

extern char last_log[256];
uint32_t rnd(void);

#endif
