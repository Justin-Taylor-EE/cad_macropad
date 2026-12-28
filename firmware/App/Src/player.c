#include "player.h"
#include "storage.h"
#include <string.h>

#define STEP_INTERVAL_MS 5     // between macro steps: fast, but slow enough for programs to follow
#define QUEUE_LEN        64    // power of two
#define MAX_KEYS_DOWN    16    // non-modifier keys tracked at once (a report shows the first 6)
#define MAX_WHEEL        127

typedef enum {
  JOB_PLAY,        // the steps in order
  JOB_UNDO,        // release what the steps pressed, last first
  JOB_LIVE,        // the single step in `live`, without pacing
} job_kind_t;

typedef struct {
  job_kind_t          kind;
  uint16_t            count;
  const macro_step_t* steps;
  macro_step_t        live;
} job_t;

static job_t    s_queue[QUEUE_LEN];
static uint32_t s_head, s_tail;       // free-running; entries = head - tail
static uint32_t s_reserved;           // releases still to come for accepted presses
static uint16_t s_pos;                // progress in the job at the tail

static macro_t     s_held[NUM_SLOTS]; // MACRO_KEY being held (type MACRO_NONE = not held)
static usage_set_t s_live_down;       // passed-through keys whose press was accepted

static uint8_t  s_count[256];         // how many sources hold each usage
static uint8_t  s_keys[MAX_KEYS_DOWN];   // non-modifier keys down, oldest first
static uint8_t  s_num_keys;
static uint8_t  s_modifiers;
static bool     s_report_dirty;
static uint32_t s_next_step_ms;
static bool     s_pacing;
static int32_t  s_wheel;

void player_init(void) {
  s_head = s_tail = 0;
  s_wheel = 0;
  player_flush();
}

//--------------------------------------------------------------------+
// Queue
//--------------------------------------------------------------------+

static uint32_t queue_free(void) {
  return QUEUE_LEN - (s_head - s_tail);
}

static void push(job_kind_t kind, const macro_t* m, macro_step_t live) {
  job_t* j = &s_queue[s_head++ % QUEUE_LEN];
  j->kind  = kind;
  j->count = m ? m->count : 1;
  j->steps = m ? m->steps : NULL;
  j->live  = live;
}

// Room for `jobs` more entries on top of the reserved ones?
static bool have_room(uint32_t jobs) {
  return queue_free() >= s_reserved + jobs;
}

void player_slot_down(uint8_t slot) {
  if (slot >= NUM_SLOTS || s_held[slot].type != MACRO_NONE) {
    return;
  }
  const macro_t m = storage_get(slot);
  if (m.type == MACRO_SEQUENCE && have_room(1)) {
    push(JOB_PLAY, &m, 0);
  } else if (m.type == MACRO_KEY && have_room(2)) {
    push(JOB_PLAY, &m, 0);
    s_held[slot] = m;
    s_reserved++;
  }
}

void player_slot_up(uint8_t slot) {
  if (slot < NUM_SLOTS && s_held[slot].type != MACRO_NONE) {
    s_reserved--;
    push(JOB_UNDO, &s_held[slot], 0);
    s_held[slot].type = MACRO_NONE;
  }
}

void player_slot_tap(uint8_t slot) {
  player_slot_down(slot);
  player_slot_up(slot);
}

void player_release_slots(void) {
  for (uint8_t slot = 0; slot < NUM_SLOTS; slot++) {
    player_slot_up(slot);
  }
}

void player_live_key(uint8_t usage, bool down) {
  if (down) {
    if (!usage_set_has(&s_live_down, usage) && have_room(2)) {
      push(JOB_LIVE, NULL, STEP_DOWN(usage));
      usage_set_add(&s_live_down, usage);
      s_reserved++;
    }
  } else if (usage_set_has(&s_live_down, usage)) {
    s_reserved--;
    push(JOB_LIVE, NULL, STEP_UP(usage));
    usage_set_remove(&s_live_down, usage);
  }
}

void player_scroll(int detents) {
  s_wheel += detents;
}

//--------------------------------------------------------------------+
// Report state
//--------------------------------------------------------------------+

static void key_down(uint8_t usage) {
  if (s_count[usage]++ != 0) {
    return;   // already held by another source
  }
  if (usage_is_modifier(usage)) {
    s_modifiers |= (uint8_t)(1u << (usage - USAGE_MOD_FIRST));
  } else if (s_num_keys < MAX_KEYS_DOWN) {
    s_keys[s_num_keys++] = usage;
  }
  s_report_dirty = true;
}

static void key_up(uint8_t usage) {
  if (s_count[usage] == 0 || --s_count[usage] != 0) {
    return;
  }
  if (usage_is_modifier(usage)) {
    s_modifiers &= (uint8_t) ~(1u << (usage - USAGE_MOD_FIRST));
  } else {
    for (uint8_t i = 0; i < s_num_keys; i++) {
      if (s_keys[i] == usage) {
        s_num_keys--;
        memmove(&s_keys[i], &s_keys[i + 1], (size_t)(s_num_keys - i));
        break;
      }
    }
  }
  s_report_dirty = true;
}

static bool send_report(void) {
  uint8_t keys[6] = {0};
  memcpy(keys, s_keys, s_num_keys < 6 ? s_num_keys : 6);
  return hid_send_keyboard(s_modifiers, keys);
}

void player_flush(void) {
  s_tail = s_head;
  s_reserved = 0;
  s_pos = 0;
  s_pacing = false;
  s_wheel = 0;
  memset(s_held, 0, sizeof(s_held));
  memset(&s_live_down, 0, sizeof(s_live_down));
  memset(s_count, 0, sizeof(s_count));
  s_num_keys = 0;
  s_modifiers = 0;
  s_report_dirty = true;   // tell the PC that everything is up
}

bool player_busy(void) {
  return s_head != s_tail || s_num_keys != 0 || s_modifiers != 0;
}

//--------------------------------------------------------------------+
// Playback
//--------------------------------------------------------------------+

// Applies the next step of the job at the tail; drops the job when it is done.
static void run_step(uint32_t now_ms) {
  const job_t* j = &s_queue[s_tail % QUEUE_LEN];
  if (s_pos < j->count) {
    macro_step_t step;
    if (j->kind == JOB_PLAY) {
      step = j->steps[s_pos];
    } else if (j->kind == JOB_UNDO) {
      step = STEP_UP(STEP_USAGE(j->steps[j->count - 1 - s_pos]));
    } else {
      step = j->live;
    }
    if (STEP_IS_UP(step)) {
      key_up(STEP_USAGE(step));
    } else {
      key_down(STEP_USAGE(step));
    }
    s_pos++;
    if (j->kind != JOB_LIVE) {
      s_pacing = true;
      s_next_step_ms = now_ms + STEP_INTERVAL_MS;
    }
  }
  if (s_pos >= j->count) {
    s_pos = 0;
    s_tail++;
  }
}

void player_task(uint32_t now_ms) {
  // Each change is its own report, so nothing is applied until the last one was sent.
  if (s_report_dirty) {
    if (!send_report()) {
      return;
    }
    s_report_dirty = false;
  }

  if (s_pacing && (int32_t)(now_ms - s_next_step_ms) >= 0) {
    s_pacing = false;
  }
  if (s_head != s_tail) {
    if (!s_pacing) {
      run_step(now_ms);
      if (s_report_dirty && send_report()) {
        s_report_dirty = false;
      }
    }
    return;
  }

  if (s_wheel != 0) {
    const int32_t n = s_wheel > MAX_WHEEL ? MAX_WHEEL : (s_wheel < -MAX_WHEEL ? -MAX_WHEEL : s_wheel);
    if (hid_send_wheel((int8_t) n)) {
      s_wheel -= n;
    }
  }
}
