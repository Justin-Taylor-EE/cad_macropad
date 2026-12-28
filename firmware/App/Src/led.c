#include "led.h"

#define NOTICE_MS 1000

static bool         s_notice_new;
static bool         s_notice_active;
static led_notice_t s_notice;
static uint32_t     s_notice_start;

void led_notice(led_notice_t notice) {
  s_notice = notice;
  s_notice_new = true;
}

bool led_level(app_mode_t mode, bool busy, bool pc_connected, uint32_t now_ms) {
  if (s_notice_new) {
    s_notice_new = false;
    s_notice_active = true;
    s_notice_start = now_ms;
  }
  if (s_notice_active) {
    const uint32_t t = now_ms - s_notice_start;
    if (t < NOTICE_MS) {
      // Saved: dark, long flash, dark. It stands out from both ARMED and RECORDING.
      return s_notice == LED_NOTICE_SAVED ? (t >= 200 && t < 800) : ((t / 25) & 1u) != 0;
    }
    s_notice_active = false;
  }

  const uint32_t t = now_ms % 2000;
  switch (mode) {
    case APP_PROGRAM:   return t % 1000 < 500;
    case APP_ARMED:     return t % 200 < 100;
    case APP_RECORDING: return true;
    case APP_PAUSED:    return busy || t < 80 || (t >= 200 && t < 280);
    case APP_RUN:
    default:            return busy || (!pc_connected && t < 50);
  }
}
