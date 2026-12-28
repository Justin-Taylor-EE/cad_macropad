#ifndef LED_H
#define LED_H

#include <stdbool.h>
#include <stdint.h>
#include "app.h"

// Status LED patterns. Without a screen this is the only feedback:
//   RUN        off; on while a key is held or a macro plays; a short blip every 2 s without a PC
//   PROGRAM    slow blink
//   ARMED      fast blink
//   RECORDING  on
//   PAUSED     double blip every 2 s; on while a key is held or a macro plays
//   saved / cleared    one long flash
//   failed             flicker for a second

typedef enum { LED_NOTICE_SAVED, LED_NOTICE_FAILED } led_notice_t;

void led_notice(led_notice_t notice);
bool led_level(app_mode_t mode, bool busy, bool pc_connected, uint32_t now_ms);

#endif
