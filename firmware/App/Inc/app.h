#ifndef APP_H
#define APP_H

#include <stdbool.h>
#include <stdint.h>
#include "inputs.h"

// What the macropad does with its keys, encoder and the attached keyboard.
//
//   RUN        no keyboard attached: keys play their macros
//   PROGRAM    keyboard attached: pick a key to assign (typing goes to the PC)
//   ARMED      a key is picked: the next key or chord typed is assigned to it,
//              or an encoder press starts a recording
//   RECORDING  typing is recorded until the next encoder press
//   PAUSED     keyboard attached, programming switched off with PROG: like RUN
typedef enum {
  APP_RUN,
  APP_PROGRAM,
  APP_ARMED,
  APP_RECORDING,
  APP_PAUSED,
} app_mode_t;

void app_init(void);
app_mode_t app_mode(void);

// One event from the macropad's own keys, encoder and PROG button.
void app_input(const input_event_t* e, uint32_t now_ms);

// The keyboard on the USB-A port. The key function is called by kbd.c for each press and release.
void app_keyboard_present(bool present);
void app_keyboard_key(uint8_t usage, bool down);

// Writes one line per slot to the serial log.
void app_list_macros(void);

#endif
