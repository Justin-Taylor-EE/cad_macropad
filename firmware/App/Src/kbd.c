#include "kbd.h"
#include "app.h"
#include "macro.h"
#include <string.h>

#define BOOT_REPORT_LEN 8     // [modifiers, reserved, 6 keys]
#define ERROR_ROLLOVER  0x01  // in every key position: too many keys held to tell which

typedef enum {
  FORMAT_UNKNOWN,   // has a report ID, but we have not seen yet whether it sends it
  FORMAT_BOOT,      // [modifiers, reserved, keys...]
  FORMAT_ID,        // [report ID, modifiers, reserved, keys...]
} format_t;

typedef struct {
  bool     present;
  format_t format;
  uint8_t  report_id;
  uint8_t  modifiers;
  uint8_t  keys[6];
} itf_t;

static itf_t   s_itf[KBD_MAX_ITF];
static uint8_t s_down[256];   // interfaces holding each usage
static bool    s_pressed;     // a key was pressed in the current report

static void press(uint8_t usage) {
  s_pressed = true;
  if (s_down[usage]++ == 0) {
    app_keyboard_key(usage, true);
  }
}

static void release(uint8_t usage) {
  if (s_down[usage] != 0 && --s_down[usage] == 0) {
    app_keyboard_key(usage, false);
  }
}

static bool contains(const uint8_t keys[6], uint8_t usage) {
  return memchr(keys, usage, 6) != NULL;
}

// Emits the difference to the previous report. Presses: modifiers first; releases: modifiers
// last, so a chord that changes within one report still comes out in a sensible order.
static void update(itf_t* k, uint8_t modifiers, const uint8_t keys[6]) {
  for (int i = 0; i < 8; i++) {
    if ((modifiers & ~k->modifiers) & (1u << i)) {
      press((uint8_t)(USAGE_MOD_FIRST + i));
    }
  }
  for (int i = 0; i < 6; i++) {
    if (k->keys[i] >= USAGE_FIRST_KEY && !contains(keys, k->keys[i])) {
      release(k->keys[i]);
    }
  }
  for (int i = 0; i < 6; i++) {
    if (keys[i] >= USAGE_FIRST_KEY && !contains(k->keys, keys[i])) {
      press(keys[i]);
    }
  }
  for (int i = 0; i < 8; i++) {
    if ((k->modifiers & ~modifiers) & (1u << i)) {
      release((uint8_t)(USAGE_MOD_FIRST + i));
    }
  }
  k->modifiers = modifiers;
  memcpy(k->keys, keys, 6);
}

// We ask for the boot protocol (no report IDs), but some keyboards ignore that and keep putting
// their ID in front. The two look alike when the ID equals the modifier byte (ID 1 = Left Ctrl),
// so go by the reserved byte, which is always 0: it is byte 1 in one format and byte 2 in the other.
static format_t detect_format(const itf_t* k, const uint8_t* r, uint16_t len) {
  if (r[0] != k->report_id) {
    return len == BOOT_REPORT_LEN && r[1] == 0 ? FORMAT_BOOT : FORMAT_UNKNOWN;
  }
  if (r[1] != 0) {
    return FORMAT_ID;
  }
  if (r[2] != 0) {
    return len == BOOT_REPORT_LEN ? FORMAT_BOOT : FORMAT_UNKNOWN;
  }
  for (uint16_t i = 3; i < len; i++) {
    if (r[i] != 0) {
      return FORMAT_ID;
    }
  }
  return FORMAT_UNKNOWN;   // Left Ctrl alone, or nothing pressed: the next report will tell
}

void kbd_mount(uint8_t itf, uint8_t report_id) {
  if (itf >= KBD_MAX_ITF) {
    return;
  }
  kbd_unmount(itf);
  s_itf[itf].present = true;
  s_itf[itf].report_id = report_id;
  s_itf[itf].format = report_id == 0 ? FORMAT_BOOT : FORMAT_UNKNOWN;
}

void kbd_unmount(uint8_t itf) {
  static const uint8_t none[6] = {0};
  if (itf < KBD_MAX_ITF && s_itf[itf].present) {
    update(&s_itf[itf], 0, none);
    memset(&s_itf[itf], 0, sizeof(s_itf[itf]));
  }
}

bool kbd_report(uint8_t itf, const uint8_t* report, uint16_t len) {
  if (itf >= KBD_MAX_ITF || !s_itf[itf].present || len < 3) {
    return false;
  }
  itf_t* k = &s_itf[itf];
  if (k->format == FORMAT_UNKNOWN) {
    k->format = detect_format(k, report, len);
  }
  if (k->format == FORMAT_UNKNOWN) {
    return false;
  }
  if (k->format == FORMAT_ID) {
    if (report[0] != k->report_id) {
      return false;   // something else on the same interface, e.g. media keys
    }
    report++;
    len--;
  }
  if (len < 3 || report[2] == ERROR_ROLLOVER) {
    return false;     // keep the last known state
  }

  uint8_t keys[6] = {0};
  memcpy(keys, report + 2, len - 2 < 6 ? (size_t)(len - 2) : 6);
  s_pressed = false;
  update(k, report[0], keys);
  return s_pressed;
}

bool kbd_present(void) {
  for (int i = 0; i < KBD_MAX_ITF; i++) {
    if (s_itf[i].present) {
      return true;
    }
  }
  return false;
}

uint8_t kbd_led_report(uint8_t itf, uint8_t leds, uint8_t out[2], uint8_t* report_id) {
  if (itf >= KBD_MAX_ITF || !s_itf[itf].present || s_itf[itf].format == FORMAT_UNKNOWN) {
    return 0;
  }
  if (s_itf[itf].format == FORMAT_ID) {
    *report_id = s_itf[itf].report_id;
    out[0] = s_itf[itf].report_id;
    out[1] = leds;
    return 2;
  }
  *report_id = 0;
  out[0] = leds;
  return 1;
}
