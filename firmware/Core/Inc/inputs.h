#ifndef INPUTS_H
#define INPUTS_H

#include <stdbool.h>
#include <stdint.h>

#define MATRIX_ROWS 4
#define MATRIX_COLS 4
#define NUM_KEYS    (MATRIX_ROWS * MATRIX_COLS)

// Key index k = row * 4 + col; its schematic reference is SW(k + 1).

typedef enum {
  EVT_NONE = 0,
  EVT_KEY_DOWN,
  EVT_KEY_UP,
  EVT_ENC_TURN,      // value = detents turned (+ clockwise, - counter-clockwise)
  EVT_ENC_SW_DOWN,
  EVT_ENC_SW_UP,
  EVT_PROG_DOWN,
  EVT_PROG_UP,
} input_event_type_t;

typedef struct {
  input_event_type_t type;
  int16_t value;     // key index, or encoder detents
} input_event_t;

void inputs_init(void);

// Call often (every main-loop pass). Scans at 1 kHz internally.
void inputs_task(void);

// Pops one event; returns false when the queue is empty.
bool inputs_next_event(input_event_t* evt);

uint16_t inputs_key_bitmap(void);   // bit k set = key k held (debounced)
int32_t  inputs_encoder_position(void);  // detents since boot
bool     inputs_enc_sw(void);
bool     inputs_prog(void);

#endif
