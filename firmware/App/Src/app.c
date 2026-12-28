#include "app.h"
#include "led.h"
#include "log.h"
#include "macro.h"
#include "macro_text.h"
#include "player.h"
#include "storage.h"
#include <string.h>

#define MAX_TAPS_PER_EVENT 8      // encoder detents played from one event
#define ENC_JIGGLE_MS      300    // pressing the encoder can nudge it: ignore turns this long after

static app_mode_t s_mode;
static uint8_t    s_slot;                  // slot being programmed (ARMED, RECORDING)

// Attached keyboard
static usage_set_t s_kb_down;
static uint16_t    s_kb_num_down;
static bool        s_kb_muted;             // not passed to the PC until every key is released
static uint8_t     s_armed_modifiers;      // modifiers pressed since the slot was picked

// Recording
static macro_step_t s_rec[MACRO_MAX_STEPS];
static uint16_t     s_rec_count;
static uint16_t     s_rec_open;            // recorded presses without a release so far
static usage_set_t  s_rec_down;
static bool         s_rec_full;

static bool     s_enc_sw_down;
static uint32_t s_enc_sw_ms;

void app_init(void) {
  s_mode = APP_RUN;
  s_enc_sw_down = false;
  s_kb_muted = false;
  s_kb_num_down = 0;
  memset(&s_kb_down, 0, sizeof(s_kb_down));
}

app_mode_t app_mode(void) {
  return s_mode;
}

static bool macros_active(void) {
  return s_mode == APP_RUN || s_mode == APP_PAUSED;
}

static bool capturing(void) {
  return s_mode == APP_ARMED || s_mode == APP_RECORDING;
}

//--------------------------------------------------------------------+
// Programming
//--------------------------------------------------------------------+

static void select_slot(uint8_t slot) {
  // Typing stops going to the PC now: release there whatever is still down.
  player_flush();
  s_slot = slot;
  s_armed_modifiers = 0;
  s_mode = APP_ARMED;
  log_printf("%s picked: type a key or chord, or press the encoder to record\r\n", slot_name(slot));
}

// Back from ARMED or RECORDING.
static void end_capture(app_mode_t next) {
  s_mode = next;
  s_kb_muted = s_kb_num_down != 0;   // the rest of the captured chord is not for the PC
}

static void save(macro_type_t type, const macro_step_t* steps, uint16_t count) {
  const macro_t m = {type, count, steps};
  player_flush();
  const bool ok = storage_save(s_slot, &m);
  led_notice(ok ? LED_NOTICE_SAVED : LED_NOTICE_FAILED);
  if (ok) {
    char text[100];
    macro_describe(&m, text, sizeof(text));
    log_printf("%s = %s\r\n", slot_name(s_slot), text);
  } else {
    log_printf("%s: could not write flash, macro unchanged\r\n", slot_name(s_slot));
  }
  end_capture(APP_PROGRAM);
}

// Assigns the given modifiers plus one key (0 = modifiers only).
static void save_key(uint8_t modifiers, uint8_t usage) {
  macro_step_t steps[9];
  uint16_t n = 0;
  for (int i = 0; i < 8; i++) {
    if (modifiers & (1u << i)) {
      steps[n++] = STEP_DOWN(USAGE_MOD_FIRST + i);
    }
  }
  if (usage) {
    steps[n++] = STEP_DOWN(usage);
  }
  save(MACRO_KEY, steps, n);
}

static void start_recording(void) {
  s_rec_count = 0;
  s_rec_open = 0;
  s_rec_full = false;
  memset(&s_rec_down, 0, sizeof(s_rec_down));
  s_mode = APP_RECORDING;
  log_printf("%s: recording, press the encoder to finish or PROG to discard\r\n", slot_name(s_slot));
}

static void record_key(uint8_t usage, bool down) {
  if (down) {
    // Keep room for the release of everything that is down.
    if (s_rec_count + s_rec_open + 2 > MACRO_MAX_STEPS) {
      if (!s_rec_full) {
        s_rec_full = true;
        led_notice(LED_NOTICE_FAILED);
        log_printf("%s: recording is full, the rest is ignored\r\n", slot_name(s_slot));
      }
      return;
    }
    s_rec[s_rec_count++] = STEP_DOWN(usage);
    usage_set_add(&s_rec_down, usage);
    s_rec_open++;
  } else if (usage_set_has(&s_rec_down, usage)) {
    s_rec[s_rec_count++] = STEP_UP(usage);
    usage_set_remove(&s_rec_down, usage);
    s_rec_open--;
  }
}

static void finish_recording(void) {
  // Release what is still held; modifiers have the highest usages, so they come last.
  for (unsigned u = USAGE_FIRST_KEY; u <= USAGE_MOD_LAST; u++) {
    record_key((uint8_t) u, false);
  }
  if (s_rec_count == 0) {
    log_printf("%s: nothing recorded, macro unchanged\r\n", slot_name(s_slot));
    end_capture(APP_PROGRAM);
    return;
  }
  save(MACRO_SEQUENCE, s_rec, s_rec_count);
}

//--------------------------------------------------------------------+
// Macropad inputs
//--------------------------------------------------------------------+

static void slot_down(uint8_t slot) {
  switch (s_mode) {
    case APP_RUN:
    case APP_PAUSED:
      player_slot_down(slot);
      break;
    case APP_PROGRAM:
      select_slot(slot);
      break;
    case APP_ARMED:
      if (slot == s_slot) {
        log_printf("%s: cancelled\r\n", slot_name(slot));
        end_capture(APP_PROGRAM);
      } else {
        select_slot(slot);
      }
      break;
    case APP_RECORDING:
      break;   // only the encoder or PROG ends a recording
  }
}

static void encoder_turn(int detents, uint32_t now_ms) {
  const uint8_t slot = detents > 0 ? SLOT_ENC_CW : SLOT_ENC_CCW;
  if (macros_active()) {
    if (storage_get(slot).type == MACRO_NONE) {
      player_scroll(detents);   // default: clockwise = wheel up = zoom in
      return;
    }
    int n = detents > 0 ? detents : -detents;
    for (n = n > MAX_TAPS_PER_EVENT ? MAX_TAPS_PER_EVENT : n; n > 0; n--) {
      player_slot_tap(slot);
    }
  } else if (s_mode == APP_PROGRAM && !s_enc_sw_down && now_ms - s_enc_sw_ms > ENC_JIGGLE_MS) {
    select_slot(slot);
  }
}

static void encoder_press(void) {
  if (s_mode == APP_ARMED) {
    start_recording();
  } else if (s_mode == APP_RECORDING) {
    finish_recording();
  } else {
    slot_down(SLOT_ENC_PRESS);
  }
}

static void prog_press(void) {
  switch (s_mode) {
    case APP_RUN:
      break;
    case APP_PROGRAM:
      s_mode = APP_PAUSED;
      log_printf("Programming paused: keys play their macros\r\n");
      break;
    case APP_PAUSED:
      player_release_slots();
      s_mode = APP_PROGRAM;
      log_printf("Programming on\r\n");
      break;
    case APP_ARMED:
      save(MACRO_NONE, NULL, 0);
      break;
    case APP_RECORDING:
      log_printf("%s: recording discarded, macro unchanged\r\n", slot_name(s_slot));
      end_capture(APP_PROGRAM);
      break;
  }
}

void app_input(const input_event_t* e, uint32_t now_ms) {
  switch (e->type) {
    case EVT_KEY_DOWN:
      slot_down((uint8_t)(SLOT_KEY_FIRST + e->value));
      break;
    case EVT_KEY_UP:
      player_slot_up((uint8_t)(SLOT_KEY_FIRST + e->value));   // no effect unless it is held
      break;
    case EVT_ENC_TURN:
      encoder_turn(e->value, now_ms);
      break;
    case EVT_ENC_SW_DOWN:
      s_enc_sw_down = true;
      s_enc_sw_ms = now_ms;
      encoder_press();
      break;
    case EVT_ENC_SW_UP:
      s_enc_sw_down = false;
      s_enc_sw_ms = now_ms;
      player_slot_up(SLOT_ENC_PRESS);
      break;
    case EVT_PROG_DOWN:
      prog_press();
      break;
    default:
      break;
  }
}

//--------------------------------------------------------------------+
// Attached keyboard
//--------------------------------------------------------------------+

void app_keyboard_present(bool present) {
  if (present && s_mode == APP_RUN) {
    player_release_slots();   // their key-up events mean nothing in PROGRAM
    s_mode = APP_PROGRAM;
    log_printf("Keyboard connected: programming on\r\n");
  } else if (!present && s_mode != APP_RUN) {
    if (capturing()) {
      log_printf("%s: keyboard unplugged, macro unchanged\r\n", slot_name(s_slot));
      end_capture(APP_RUN);
    }
    s_mode = APP_RUN;
    log_printf("Keyboard disconnected: keys play their macros\r\n");
  }
}

static uint8_t modifiers_down(void) {
  return (uint8_t)(s_kb_down.bits[USAGE_MOD_FIRST >> 5] & 0xFFu);
}

static void armed_key(uint8_t usage, bool down) {
  if (!usage_is_modifier(usage)) {
    if (down) {
      save_key(modifiers_down(), usage);
    }
  } else if (down) {
    s_armed_modifiers |= (uint8_t)(1u << (usage - USAGE_MOD_FIRST));
  } else if (modifiers_down() == 0 && s_armed_modifiers != 0) {
    save_key(s_armed_modifiers, 0);   // tapped on its own: assign the modifier itself
  }
}

void app_keyboard_key(uint8_t usage, bool down) {
  if (down == usage_set_has(&s_kb_down, usage)) {
    return;
  }
  if (down) {
    usage_set_add(&s_kb_down, usage);
    s_kb_num_down++;
  } else {
    usage_set_remove(&s_kb_down, usage);
    s_kb_num_down--;
  }

  if (s_mode == APP_ARMED) {
    armed_key(usage, down);
  } else if (s_mode == APP_RECORDING) {
    record_key(usage, down);
  } else if (!s_kb_muted) {
    player_live_key(usage, down);
  }
  if (s_kb_num_down == 0) {
    s_kb_muted = false;
  }
}

void app_list_macros(void) {
  for (uint8_t slot = 0; slot < NUM_SLOTS; slot++) {
    const macro_t m = storage_get(slot);
    char text[64];
    macro_describe(&m, text, sizeof(text));
    log_printf("%-13s %s%s\r\n", slot_name(slot), m.type == MACRO_SEQUENCE ? "[seq] " : "", text);
  }
}
