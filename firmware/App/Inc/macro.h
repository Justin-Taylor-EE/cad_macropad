#ifndef MACRO_H
#define MACRO_H

#include <stdbool.h>
#include <stdint.h>

// Everything that can hold a macro. Key slot k is SW(k + 1), row k / 4, column k % 4.
enum {
  SLOT_KEY_FIRST = 0,
  SLOT_KEY_LAST  = 15,
  SLOT_ENC_CW    = 16,   // one detent clockwise
  SLOT_ENC_CCW   = 17,   // one detent counter-clockwise
  SLOT_ENC_PRESS = 18,
  NUM_SLOTS      = 19,
};

// A macro is a list of steps. One step presses or releases one key, given as a HID keyboard
// usage (0x04..0xE7; the modifiers are 0xE0..0xE7).
typedef uint16_t macro_step_t;
#define STEP_RELEASE        0x0100u
#define STEP_DOWN(usage)    ((macro_step_t)(usage))
#define STEP_UP(usage)      ((macro_step_t)((usage) | STEP_RELEASE))
#define STEP_USAGE(step)    ((uint8_t)((step) & 0xFFu))
#define STEP_IS_UP(step)    (((step) & STEP_RELEASE) != 0)

#define MACRO_MAX_STEPS     1024   // about 500 keystrokes

typedef enum {
  MACRO_NONE = 0,      // not assigned
  MACRO_KEY = 1,       // one key or chord. Only press steps: held for as long as the macropad key is
  MACRO_SEQUENCE = 2,  // recorded sequence, played once per press. Every press has its release
} macro_type_t;

typedef struct {
  macro_type_t        type;
  uint16_t            count;
  const macro_step_t* steps;
} macro_t;

#define USAGE_FIRST_KEY     0x04u   // 0x01..0x03 are error codes, not keys
#define USAGE_MOD_FIRST     0xE0u
#define USAGE_MOD_LAST      0xE7u

static inline bool usage_is_modifier(uint8_t usage) {
  return usage >= USAGE_MOD_FIRST && usage <= USAGE_MOD_LAST;
}

// Set of HID usages.
typedef struct {
  uint32_t bits[8];
} usage_set_t;

static inline bool usage_set_has(const usage_set_t* s, uint8_t u) { return (s->bits[u >> 5] >> (u & 31)) & 1u; }
static inline void usage_set_add(usage_set_t* s, uint8_t u)       { s->bits[u >> 5] |= 1u << (u & 31); }
static inline void usage_set_remove(usage_set_t* s, uint8_t u)    { s->bits[u >> 5] &= ~(1u << (u & 31)); }

#endif
