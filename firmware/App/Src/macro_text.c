#include "macro_text.h"
#include <stdio.h>
#include <string.h>

const char* slot_name(uint8_t slot) {
  static const char* const names[NUM_SLOTS] = {
    "SW1", "SW2", "SW3", "SW4", "SW5", "SW6", "SW7", "SW8",
    "SW9", "SW10", "SW11", "SW12", "SW13", "SW14", "SW15", "SW16",
    [SLOT_ENC_CW] = "encoder right", [SLOT_ENC_CCW] = "encoder left", [SLOT_ENC_PRESS] = "encoder press",
  };
  return slot < NUM_SLOTS ? names[slot] : "?";
}

// US key names for usages 0x28..0x65.
static const char* const k_names[] = {
  "Enter", "Esc", "Backspace", "Tab", "Space", "-", "=", "[", "]", "\\", "#", ";", "'", "`", ",", ".", "/",
  "CapsLock", "F1", "F2", "F3", "F4", "F5", "F6", "F7", "F8", "F9", "F10", "F11", "F12",
  "PrtSc", "ScrollLock", "Pause", "Insert", "Home", "PgUp", "Delete", "End", "PgDn",
  "Right", "Left", "Down", "Up", "NumLock", "Num/", "Num*", "Num-", "Num+", "NumEnter",
  "Num1", "Num2", "Num3", "Num4", "Num5", "Num6", "Num7", "Num8", "Num9", "Num0", "Num.",
  "<>", "Menu",
};

static void key_name(uint8_t u, char out[12]) {
  static const char* const mods[4] = {"Ctrl", "Shift", "Alt", "Win"};
  if (u >= 0x04 && u <= 0x1D) {
    snprintf(out, 12, "%c", 'A' + u - 0x04);
  } else if (u >= 0x1E && u <= 0x27) {
    snprintf(out, 12, "%c", "1234567890"[u - 0x1E]);
  } else if (u >= 0x28 && u < 0x28 + sizeof(k_names) / sizeof(k_names[0])) {
    snprintf(out, 12, "%s", k_names[u - 0x28]);
  } else if (u >= 0x68 && u <= 0x73) {
    snprintf(out, 12, "F%u", (unsigned)(u - 0x68 + 13));
  } else if (usage_is_modifier(u)) {
    const unsigned m = u - USAGE_MOD_FIRST;
    snprintf(out, 12, "%s%s", m >= 4 ? "R" : "", mods[m & 3]);
  } else {
    snprintf(out, 12, "0x%02X", u);
  }
}

void macro_describe(const macro_t* m, char* out, size_t out_len) {
  if (m->type == MACRO_NONE || m->count == 0) {
    snprintf(out, out_len, "(empty)");
    return;
  }

  size_t  n = 0;
  uint8_t held = 0;            // modifiers down
  bool    unused_mod = false;  // a modifier went down and no key has followed yet
  out[0] = '\0';
  for (uint16_t i = 0; i < m->count; i++) {
    const uint8_t u = STEP_USAGE(m->steps[i]);
    const bool    up = STEP_IS_UP(m->steps[i]);
    const uint8_t bit = usage_is_modifier(u) ? (uint8_t)(1u << (u - USAGE_MOD_FIRST)) : 0;
    const bool    last = i + 1 == m->count;

    // Print at each key press, with the modifiers held at that time. Modifiers that are
    // pressed on their own are printed when they are released (or at the end).
    bool print = false;
    uint8_t mods = held;
    char name[12] = "";
    if (bit == 0 && !up) {
      key_name(u, name);
      print = true;
    } else if (bit != 0 && !up) {
      held |= bit;
      mods = held;
      unused_mod = true;
      print = last;
    } else if (bit != 0) {
      print = unused_mod;
      held &= (uint8_t) ~bit;
    }
    if (!print) {
      continue;
    }
    unused_mod = false;

    char item[64];
    size_t len = 0;
    for (int b = 0; b < 8; b++) {
      if (mods & (1u << b)) {
        char mod[12];
        key_name((uint8_t)(USAGE_MOD_FIRST + b), mod);
        len += (size_t) snprintf(item + len, sizeof(item) - len, "%s%s", len ? "+" : "", mod);
      }
    }
    if (name[0]) {
      len += (size_t) snprintf(item + len, sizeof(item) - len, "%s%s", len ? "+" : "", name);
    }
    if (n + 1 + len + 4 >= out_len) {
      snprintf(out + n, out_len - n, "...");
      return;
    }
    n += (size_t) snprintf(out + n, out_len - n, "%s%s", n ? " " : "", item);
  }
}
