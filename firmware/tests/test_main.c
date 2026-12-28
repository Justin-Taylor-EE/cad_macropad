// Drives the macro firmware the way a user would: macropad events and raw keyboard reports go
// in, HID reports to a pretend PC come out.

#include "app.h"
#include "fakes.h"
#include "flash_port.h"
#include "kbd.h"
#include "led.h"
#include "macro_text.h"
#include "player.h"
#include "storage.h"
#include <stdio.h>
#include <string.h>

static int s_checks, s_failures;
#define CHECK(cond) do { s_checks++; if (!(cond)) { s_failures++; \
  printf("FAIL %s:%d (%s): %s\n", __FILE__, __LINE__, __func__, #cond); } } while (0)
#define CHECK_TEXT(want) do { s_checks++; if (strcmp(pc_text(), want) != 0) { s_failures++; \
  printf("FAIL %s:%d (%s): PC got \"%s\", expected \"%s\"\n", __FILE__, __LINE__, __func__, pc_text(), want); } } while (0)

enum { A = 0x04, B = 0x05, C = 0x06, S = 0x16, W = 0x1A, ENTER = 0x28 };
enum { LCTRL = 0x01, LSHIFT = 0x02, LALT = 0x04, RSHIFT = 0x20 };

static uint32_t s_now;

static void run(uint32_t ms) {
  for (uint32_t end = s_now + ms; s_now != end; s_now++) {
    app_keyboard_present(kbd_present());
    player_task(s_now);
  }
}

static void reboot(void) {
  fake_flash_dead = false;
  fake_flash_budget = -1;
  for (uint8_t i = 0; i < KBD_MAX_ITF; i++) kbd_unmount(i);
  storage_init();
  player_init();
  app_init();
  run(2);
}

static void fresh(void) {
  fake_flash_wipe();
  pc_busy_percent = 0;
  reboot();
  pc_reset();
}

static void input(input_event_type_t type, int value) {
  const input_event_t e = {type, (int16_t) value};
  app_input(&e, s_now);
  run(1);
}
static void key(int k)    { input(EVT_KEY_DOWN, k); run(20); input(EVT_KEY_UP, k); run(20); }
static void enc(void)     { input(EVT_ENC_SW_DOWN, 0); run(20); input(EVT_ENC_SW_UP, 0); run(20); }
static void prog(void)    { input(EVT_PROG_DOWN, 0); run(20); input(EVT_PROG_UP, 0); run(20); }
static void turn(int n)   { run(400); input(EVT_ENC_TURN, n); run(20); }
static void plug(void)    { kbd_mount(0, 0); run(5); }
static void unplug(void)  { kbd_unmount(0); run(5); }

static void report(uint8_t mods, uint8_t k0, uint8_t k1) {
  const uint8_t r[8] = {mods, 0, k0, k1, 0, 0, 0, 0};
  kbd_report(0, r, 8);
  run(8);
}
static void type(uint8_t mods, uint8_t k) {   // like a person: modifier, key, key up, modifier up
  if (mods) report(mods, 0, 0);
  report(mods, k, 0);
  if (mods) report(mods, 0, 0);
  report(0, 0, 0);
}

//--------------------------------------------------------------------+
// Assigning and playing
//--------------------------------------------------------------------+

static void test_single_key(void) {
  fresh();
  CHECK(app_mode() == APP_RUN);
  key(0);
  CHECK(pc_count == 0);              // unassigned key does nothing
  plug();
  CHECK(app_mode() == APP_PROGRAM);
  key(0);
  CHECK(app_mode() == APP_ARMED);
  type(0, A);
  CHECK(app_mode() == APP_PROGRAM);
  CHECK_TEXT("");                    // what is assigned does not reach the PC
  unplug();
  CHECK(app_mode() == APP_RUN);
  key(0);
  CHECK_TEXT("a");
  CHECK(pc_all_up());
}

static void test_chord(void) {
  fresh();
  plug();
  key(5);
  type(LCTRL | LSHIFT, S);
  CHECK_TEXT("");
  CHECK(pc_all_up());
  unplug();
  pc_reset();
  input(EVT_KEY_DOWN, 5);
  run(1000);
  // Held like a real key for as long as the macropad key is.
  CHECK(pc_count == 3);              // Ctrl, +Shift, +S: modifiers go down first
  CHECK(pc_log[0].mods == LCTRL && pc_log[0].keys[0] == 0);
  CHECK(pc_log[2].mods == (LCTRL | LSHIFT) && pc_log[2].keys[0] == S);
  input(EVT_KEY_UP, 5);
  run(100);
  CHECK(pc_count == 6 && pc_log[3].keys[0] == 0 && pc_log[3].mods == (LCTRL | LSHIFT));   // key up first
  CHECK(pc_all_up());
}

static void test_modifier_alone(void) {
  fresh();
  plug();
  key(1);
  report(LSHIFT, 0, 0);
  CHECK(app_mode() == APP_ARMED);    // could still become a chord
  report(0, 0, 0);
  CHECK(app_mode() == APP_PROGRAM);
  unplug();
  input(EVT_KEY_DOWN, 1);
  run(50);
  CHECK(pc_log[pc_count - 1].mods == LSHIFT);
  input(EVT_KEY_UP, 1);
  run(50);
  CHECK(pc_all_up());
}

static void test_recording(void) {
  fresh();
  plug();
  key(2);
  enc();
  CHECK(app_mode() == APP_RECORDING);
  type(LSHIFT, A);
  type(0, B);
  run(5000);                         // a long pause is not kept
  type(LCTRL, C);
  type(0, ENTER);
  CHECK(app_mode() == APP_RECORDING);
  enc();
  CHECK(app_mode() == APP_PROGRAM);
  CHECK_TEXT("");
  unplug();
  const uint32_t start = s_now;
  input(EVT_KEY_DOWN, 2);
  while (player_busy()) run(1);
  CHECK(s_now - start < 200);
  CHECK_TEXT("Ab^c\n");
  run(1000);
  input(EVT_KEY_UP, 2);
  run(100);
  CHECK_TEXT("Ab^c\n");              // plays once, however long the key is held
  CHECK(pc_all_up());
}

static void test_recording_edges(void) {
  fresh();
  plug();
  key(3); type(0, A);                // existing macro
  key(3); enc(); enc();              // nothing recorded
  CHECK(app_mode() == APP_PROGRAM && storage_get(3).type == MACRO_KEY);
  key(3); enc(); type(0, B); prog(); // discarded
  CHECK(app_mode() == APP_PROGRAM && storage_get(3).type == MACRO_KEY);
  key(3); enc(); type(0, B); unplug();   // unplugged in the middle
  CHECK(app_mode() == APP_RUN && storage_get(3).type == MACRO_KEY);

  // A key still held when the recording ends gets its release; a release whose press came
  // before the recording is left out.
  plug();
  report(0, A, 0);
  key(3); enc();
  report(0, 0, 0);
  report(LSHIFT, 0, 0);
  report(LSHIFT, B, 0);
  key(7);                            // macropad keys do nothing while recording
  enc();
  const macro_t m = storage_get(3);
  CHECK(m.type == MACRO_SEQUENCE && m.count == 4);
  CHECK(m.steps[2] == STEP_UP(B) && m.steps[3] == STEP_UP(0xE1));
  CHECK(storage_get(7).type == MACRO_NONE);
  report(0, 0, 0);
  unplug();
  pc_reset();
  key(3);
  CHECK_TEXT("B");
  CHECK(pc_all_up());
}

static void test_recording_full(void) {
  fresh();
  plug();
  key(4); enc();
  report(LSHIFT, 0, 0);
  for (int i = 0; i < 1000; i++) { report(LSHIFT, A, 0); report(LSHIFT, 0, 0); }
  report(0, 0, 0);
  enc();
  const macro_t m = storage_get(4);
  CHECK(m.count <= MACRO_MAX_STEPS && m.count >= MACRO_MAX_STEPS - 1);
  unplug();
  pc_reset();
  key(4);
  while (player_busy()) run(1);
  CHECK(strlen(pc_text()) == (size_t)(m.count - 2) / 2);
  CHECK(pc_all_up());
}

static void test_reselect_cancel_clear(void) {
  fresh();
  plug();
  key(0); key(0);                    // same key again: cancel
  CHECK(app_mode() == APP_PROGRAM);
  key(0); key(1); type(0, B);        // another key: changes the selection
  CHECK(storage_get(0).type == MACRO_NONE && storage_get(1).type == MACRO_KEY);
  key(1); prog();                    // PROG clears it
  CHECK(app_mode() == APP_PROGRAM && storage_get(1).type == MACRO_NONE);
  reboot();
  CHECK(storage_get(1).type == MACRO_NONE);
}

//--------------------------------------------------------------------+
// Keyboard passthrough and PROG
//--------------------------------------------------------------------+

static void test_passthrough(void) {
  fresh();
  plug();
  type(LSHIFT, A);
  type(0, B);
  CHECK_TEXT("Ab");
  CHECK(pc_all_up());

  // A key held on the PC is released there when a macropad key is picked.
  report(0, C, 0);
  CHECK(!pc_all_up());
  key(0);
  CHECK(pc_all_up());
  report(0, 0, 0);
  CHECK(app_mode() == APP_ARMED);

  // The rest of a captured chord stays off the PC, then typing works again.
  pc_reset();
  report(LCTRL, 0, 0);
  report(LCTRL, W, 0);               // captured here
  report(LCTRL, W, A);
  report(LCTRL, 0, 0);
  report(0, 0, 0);
  CHECK_TEXT("");
  CHECK(pc_all_up());
  type(0, B);
  CHECK_TEXT("b");
  unplug();
}

static void test_prog_pause(void) {
  fresh();
  prog();
  CHECK(app_mode() == APP_RUN);      // nothing to pause without a keyboard
  plug();
  key(0); type(0, A);
  prog();
  CHECK(app_mode() == APP_PAUSED);
  key(0);
  type(0, B);
  CHECK_TEXT("ab");                  // macros and the keyboard both work
  input(EVT_KEY_DOWN, 0);
  run(20);
  prog();                            // key still held when programming comes back on
  CHECK(app_mode() == APP_PROGRAM);
  CHECK(pc_all_up());
  input(EVT_KEY_UP, 0);
  prog();
  unplug();
  CHECK(app_mode() == APP_RUN);
  plug();
  CHECK(app_mode() == APP_PROGRAM);  // plugging in always starts programming
}

static void test_plug_while_held(void) {
  fresh();
  plug(); key(0); type(0, A); unplug();
  input(EVT_KEY_DOWN, 0);
  run(20);
  CHECK(!pc_all_up());
  plug();
  run(20);
  CHECK(pc_all_up());
  input(EVT_KEY_UP, 0);
  CHECK(app_mode() == APP_PROGRAM);

  // Keyboard unplugged with a key down.
  report(LSHIFT, A, 0);
  CHECK(!pc_all_up());
  unplug();
  run(20);
  CHECK(pc_all_up());
}

//--------------------------------------------------------------------+
// Encoder
//--------------------------------------------------------------------+

static void test_encoder(void) {
  fresh();
  turn(3);
  turn(-1);
  CHECK(pc_wheel == 2 && pc_count == 0);   // scroll by default
  enc();
  CHECK(pc_count == 0);

  plug();
  turn(1);
  CHECK(app_mode() == APP_ARMED);
  turn(-1);                          // does not change the selection
  type(0, A);
  CHECK(storage_get(SLOT_ENC_CW).type == MACRO_KEY && storage_get(SLOT_ENC_CCW).type == MACRO_NONE);
  enc();                             // picks the encoder press itself
  enc();
  CHECK(app_mode() == APP_RECORDING);
  type(0, B); type(0, C);
  enc();
  CHECK(app_mode() == APP_PROGRAM);
  input(EVT_ENC_TURN, 1);            // nudged while pressing
  CHECK(app_mode() == APP_PROGRAM);
  unplug();

  pc_reset();
  turn(2);
  turn(-2);
  enc();
  run(100);
  CHECK_TEXT("aabc");
  CHECK(pc_wheel == -2);
  CHECK(pc_all_up());
}

static void test_wheel_pileup(void) {
  fresh();
  pc_busy_percent = 100;
  for (int i = 0; i < 300; i++) input(EVT_ENC_TURN, 1);
  pc_busy_percent = 0;
  run(10);
  CHECK(pc_wheel == 300 && pc_wheel_reports == 3);
}

//--------------------------------------------------------------------+
// Keyboard report formats
//--------------------------------------------------------------------+

static void id_report(uint8_t id, uint8_t mods, uint8_t k0, uint16_t len) {
  const uint8_t r[9] = {id, mods, 0, k0, 0, 0, 0, 0, 0};
  kbd_report(0, r, len);
  run(8);
}

static void test_report_formats(void) {
  uint8_t out[2], id;
  for (uint16_t len = 8; len <= 9; len++) {   // keyboard that keeps sending its report ID
    fresh();
    kbd_mount(0, 1); run(5);
    CHECK(kbd_led_report(0, 2, out, &id) == 0);
    id_report(1, 0, A, len); id_report(1, 0, 0, len);
    id_report(1, LCTRL, C, len); id_report(1, 0, 0, len);
    id_report(3, 0xFF, 0xFF, len);            // another report on the same interface
    CHECK_TEXT("a^c");
    CHECK(pc_all_up());
    CHECK(kbd_led_report(0, 2, out, &id) == 2 && id == 1 && out[0] == 1 && out[1] == 2);
    unplug();
  }

  // Has an ID in its descriptor but sends plain boot reports, and the first thing typed is
  // Ctrl+C, whose modifier byte looks like ID 1.
  fresh();
  kbd_mount(0, 1); run(5);
  type(LCTRL, C);
  type(0, A);
  CHECK_TEXT("^ca");
  CHECK(kbd_led_report(0, 2, out, &id) == 1 && id == 0 && out[0] == 2);
  unplug();
}

static void test_rollover(void) {
  fresh();
  plug();
  report(0, A, B);
  const uint8_t too_many[8] = {0, 0, 1, 1, 1, 1, 1, 1};
  const int before = pc_count;
  kbd_report(0, too_many, 8);
  run(8);
  CHECK(pc_count == before && !pc_all_up());   // keeps the last known state
  report(0, 0, 0);
  CHECK_TEXT("ab");
  CHECK(pc_all_up());
}

static void test_two_interfaces(void) {
  fresh();
  plug();
  kbd_mount(1, 0);
  const uint8_t a[8] = {0, 0, A}, none[8] = {0};
  kbd_report(0, a, 8); kbd_report(1, a, 8); run(8);
  kbd_report(0, none, 8); run(8);
  CHECK(!pc_all_up());               // still held on the other one
  kbd_unmount(0);
  run(5);
  CHECK(app_mode() == APP_PROGRAM);
  kbd_report(1, none, 8); run(8);
  CHECK(pc_all_up());
  kbd_unmount(1);
  run(5);
  CHECK(app_mode() == APP_RUN);
  CHECK_TEXT("a");
}

//--------------------------------------------------------------------+
// Storage
//--------------------------------------------------------------------+

static macro_step_t s_steps[MACRO_MAX_STEPS];

static macro_t make_macro(uint32_t tag, uint16_t count) {
  for (uint16_t i = 0; i < count; i++) {
    s_steps[i] = (macro_step_t)((tag * 31u + i * 7u) & 0x1FF);
  }
  return (macro_t){MACRO_SEQUENCE, count, s_steps};
}

static bool same(macro_t a, macro_t b) {
  return a.type == b.type && a.count == b.count &&
         (a.count == 0 || memcmp(a.steps, b.steps, a.count * sizeof(macro_step_t)) == 0);
}

static void test_storage_persists(void) {
  fresh();
  for (uint8_t s = 0; s < NUM_SLOTS; s++) {
    const macro_t m = make_macro(s, (uint16_t)(s * 50 + 1));
    CHECK(storage_save(s, &m));
  }
  reboot();
  for (uint8_t s = 0; s < NUM_SLOTS; s++) {
    CHECK(same(storage_get(s), make_macro(s, (uint16_t)(s * 50 + 1))));
  }
  CHECK(!fake_flash_misuse);
}

static void test_storage_wears_through_banks(void) {
  fresh();
  uint32_t tag[NUM_SLOTS] = {0};
  for (uint32_t i = 1; i <= 1000; i++) {   // about 2 KB each: fills a bank many times over
    const uint8_t s = (uint8_t)(rnd() % NUM_SLOTS);
    const macro_t m = make_macro(i, MACRO_MAX_STEPS);
    if (!storage_save(s, &m)) { CHECK(false); return; }
    tag[s] = i;
  }
  for (int pass = 0; pass < 2; pass++) {
    for (uint8_t s = 0; s < NUM_SLOTS; s++) {
      if (tag[s]) CHECK(same(storage_get(s), make_macro(tag[s], MACRO_MAX_STEPS)));
    }
    reboot();
  }
  CHECK(fake_flash_erases > 5 && fake_flash_erases < 40);
  CHECK(!fake_flash_misuse);
}

static void test_storage_boot_leaves_room(void) {
  fresh();
  const macro_t big = make_macro(1, MACRO_MAX_STEPS);
  while (storage_bytes_used() < 70000) storage_save(0, &big);
  reboot();
  CHECK(storage_bytes_used() < 3000);
  fake_flash_erases = 0;
  for (int i = 0; i < 80; i++) CHECK(storage_save(1, &big));   // 160 KB: more than a whole bank
  CHECK(fake_flash_erases == 0);   // the spare bank was ready, so no 1-2 s stall while in use
}

// Cuts the power at every single flash operation of a save, of a save that switches banks,
// and of the clean-up at the next boot.
static int s_power_cuts;
static void test_storage_power_loss(void) {
  static const struct { int fill; uint16_t count; int step; } cases[] = {
    {0, 9, 1}, {1, 60, 1}, {63, MACRO_MAX_STEPS, 37}, {32, 200, 5}};
  for (size_t c = 0; c < sizeof(cases) / sizeof(cases[0]); c++) {
    for (int cut = 0;; cut += cases[c].step) {
      fresh();
      const macro_t other = make_macro(7, 33);
      storage_save(2, &other);
      const macro_t filler = make_macro(8, MACRO_MAX_STEPS);
      for (int i = 0; i < cases[c].fill; i++) storage_save(3, &filler);
      const macro_t old = make_macro(9, 20);
      storage_save(1, &old);

      fake_flash_budget = cut;
      const macro_t new_m = make_macro(10, cases[c].count);
      const bool saved = storage_save(1, &new_m);
      const bool cut_happened = fake_flash_dead;

      // Power back on, and lost again during the boot clean-up, a few times over.
      for (int again = 0; again < 3; again++) {
        fake_flash_dead = false;
        fake_flash_budget = (int)(rnd() % 40);
        storage_init();
      }
      reboot();
      const macro_t got = storage_get(1);
      const bool is_new = same(got, make_macro(10, cases[c].count));
      const bool is_old = same(got, make_macro(9, 20));
      CHECK(is_new || (is_old && !saved));
      CHECK(same(storage_get(2), make_macro(7, 33)));
      if (cases[c].fill) CHECK(same(storage_get(3), make_macro(8, MACRO_MAX_STEPS)));
      const macro_t next = make_macro(11, 12);
      CHECK(storage_save(4, &next));           // and it still works
      reboot();
      CHECK(same(storage_get(4), make_macro(11, 12)));
      CHECK(!fake_flash_misuse);
      s_power_cuts += cut_happened;
      if (!cut_happened) break;
    }
  }
}

static void test_storage_garbage(void) {
  fresh();
  fake_flash_garbage(0, 0, FLASH_BANK_WORDS);   // e.g. left over from other firmware
  fake_flash_garbage(1, 0, FLASH_BANK_WORDS);
  reboot();
  for (uint8_t s = 0; s < NUM_SLOTS; s++) CHECK(storage_get(s).type == MACRO_NONE);
  const macro_t m = make_macro(1, 5);
  CHECK(storage_save(0, &m));
  reboot();
  CHECK(same(storage_get(0), make_macro(1, 5)));
}

static void test_storage_write_error(void) {
  fresh();
  plug();
  key(0); type(0, A);
  fake_flash_broken = true;
  key(0); type(0, B);
  CHECK(strstr(last_log, "could not write") != NULL);
  CHECK(app_mode() == APP_PROGRAM);
  CHECK(storage_get(0).count == 1 && storage_get(0).steps[0] == STEP_DOWN(A));
  fake_flash_broken = false;
  unplug();
  key(0);
  CHECK_TEXT("a");
}

//--------------------------------------------------------------------+
// Random use: nothing may ever get stuck
//--------------------------------------------------------------------+

static void test_random_use(void) {
  for (int round = 0; round < 300; round++) {
    fresh();
    pc_busy_percent = (int)(rnd() % 3) * 45;
    bool    key_down[16] = {0};
    bool    enc_down = false, plugged = false;
    uint8_t r[8] = {0};
    for (int i = 0; i < 400; i++) {
      const uint32_t what = rnd() % 100;
      if (what < 35) {
        const int k = (int)(rnd() % 6);
        key_down[k] = !key_down[k];
        input(key_down[k] ? EVT_KEY_DOWN : EVT_KEY_UP, k);
      } else if (what < 75 && plugged) {
        const int slot = 2 + (int)(rnd() % 3);
        if (rnd() % 3 == 0) r[0] ^= (uint8_t)(1u << (rnd() % 8));
        else r[slot] = r[slot] ? 0 : (uint8_t)(A + (rnd() % 4) * 3 + (uint32_t) slot - 2);
        kbd_report(0, r, 8);
      } else if (what < 85) {
        enc_down = !enc_down;
        input(enc_down ? EVT_ENC_SW_DOWN : EVT_ENC_SW_UP, 0);
      } else if (what < 90) {
        input(EVT_ENC_TURN, (int)(rnd() % 9) - 4);
      } else if (what < 94) {
        input(EVT_PROG_DOWN, 0);
      } else if (what < 97) {
        plugged = !plugged;
        if (plugged) kbd_mount(0, 0); else kbd_unmount(0);
        memset(r, 0, sizeof(r));
      }
      run(rnd() % 4 == 0 ? rnd() % 60 : 0);
    }
    // Let go of everything.
    for (int k = 0; k < 16; k++) if (key_down[k]) input(EVT_KEY_UP, k);
    if (enc_down) input(EVT_ENC_SW_UP, 0);
    if (plugged) { memset(r, 0, sizeof(r)); kbd_report(0, r, 8); }
    pc_busy_percent = 0;
    for (int i = 0; i < 100000 && player_busy(); i++) run(1);
    run(20);
    CHECK(!player_busy());
    CHECK(pc_all_up());
    CHECK(!fake_flash_misuse);
    for (uint8_t s = 0; s < NUM_SLOTS; s++) {   // every saved sequence is balanced
      const macro_t m = storage_get(s);
      int open = 0;
      for (uint16_t i = 0; i < m.count; i++) open += STEP_IS_UP(m.steps[i]) ? -1 : 1;
      CHECK(m.type != MACRO_SEQUENCE || open == 0);
    }
  }
}

// Mashing keys during a long macro overflows the queue.
static void test_queue_overflow(void) {
  fresh();
  plug();
  key(0); enc(); for (int i = 0; i < 200; i++) type(0, A); enc();
  key(1); type(LSHIFT, B);
  prog();
  input(EVT_KEY_DOWN, 0);
  for (int i = 0; i < 100; i++) {
    input(EVT_KEY_DOWN, 1); input(EVT_KEY_UP, 1);
    report(0, C, 0); report(0, 0, 0);
  }
  input(EVT_KEY_UP, 0);
  while (player_busy()) run(1);
  CHECK(pc_all_up());
  CHECK(strncmp(pc_text(), "aaaaaaaaaa", 10) == 0);
  pc_reset();
  key(1);
  CHECK_TEXT("B");

  // Several keys held while the queue fills up, and let go once it is full.
  prog();
  for (int k = 2; k < 12; k++) { key(k); type(0, (uint8_t)(A + k)); }
  prog();
  key(0);
  for (int k = 2; k < 12; k++) input(EVT_KEY_DOWN, k);
  for (int i = 0; i < 100; i++) { input(EVT_KEY_DOWN, 1); input(EVT_KEY_UP, 1); }
  for (int k = 2; k < 12; k++) input(EVT_KEY_UP, k);
  while (player_busy()) run(1);
  CHECK(pc_all_up());
  pc_reset();
  for (int k = 1; k < 5; k++) key(k);
  CHECK_TEXT("Bcde");
}

//--------------------------------------------------------------------+

static void test_describe(void) {
  char t[40];
  const macro_step_t chord[] = {STEP_DOWN(0xE0), STEP_DOWN(0xE1), STEP_DOWN(S)};
  const macro_t m1 = {MACRO_KEY, 3, chord};
  macro_describe(&m1, t, sizeof(t));
  CHECK(strcmp(t, "Ctrl+Shift+S") == 0);
  const macro_step_t seq[] = {STEP_DOWN(0xE1), STEP_DOWN(A), STEP_UP(A), STEP_UP(0xE1), STEP_DOWN(B), STEP_UP(B),
                              STEP_DOWN(0xE2), STEP_UP(0xE2), STEP_DOWN(ENTER), STEP_UP(ENTER)};
  const macro_t m2 = {MACRO_SEQUENCE, 10, seq};
  macro_describe(&m2, t, sizeof(t));
  CHECK(strcmp(t, "Shift+A B Alt Enter") == 0);
  const macro_t m3 = {MACRO_KEY, 1, chord};
  macro_describe(&m3, t, sizeof(t));
  CHECK(strcmp(t, "Ctrl") == 0);
  const macro_t m4 = make_macro(3, 500);
  macro_describe(&m4, t, sizeof(t));
  CHECK(strlen(t) < sizeof(t) && strcmp(t + strlen(t) - 3, "...") == 0);
  const macro_t m5 = {MACRO_NONE, 0, NULL};
  macro_describe(&m5, t, sizeof(t));
  CHECK(strcmp(t, "(empty)") == 0);
  // Table alignment: spot-check the ends of each run.
  static const struct { uint8_t u; const char* name; } names[] = {
    {0x28, "Enter"}, {0x38, "/"}, {0x39, "CapsLock"}, {0x3A, "F1"}, {0x45, "F12"}, {0x46, "PrtSc"},
    {0x4C, "Delete"}, {0x4F, "Right"}, {0x52, "Up"}, {0x53, "NumLock"}, {0x58, "NumEnter"},
    {0x59, "Num1"}, {0x63, "Num."}, {0x65, "Menu"}, {0x68, "F13"}, {0x73, "F24"}, {0xE7, "RWin"}};
  for (size_t i = 0; i < sizeof(names) / sizeof(names[0]); i++) {
    const macro_step_t step = STEP_DOWN(names[i].u);
    const macro_t m = {MACRO_KEY, 1, &step};
    macro_describe(&m, t, sizeof(t));
    CHECK(strcmp(t, names[i].name) == 0);
  }
}

static void test_led(void) {
  uint32_t t = 100000;
  led_level(APP_RUN, false, true, t - 5000);   // let a notice left by an earlier test run out
  led_level(APP_RUN, false, true, t - 1000);
  CHECK(!led_level(APP_RUN, false, true, t + 500));
  CHECK(led_level(APP_RUN, true, true, t + 500));
  CHECK(led_level(APP_RECORDING, false, true, t));
  int changes = 0;
  bool last = false;
  for (uint32_t i = 0; i < 1000; i++) {
    const bool on = led_level(APP_ARMED, false, true, t + i);
    changes += on != last;
    last = on;
  }
  CHECK(changes >= 9 && changes <= 11);
  led_notice(LED_NOTICE_SAVED);
  CHECK(!led_level(APP_RECORDING, false, true, t));
  CHECK(led_level(APP_PROGRAM, false, true, t + 500));
  CHECK(led_level(APP_RECORDING, false, true, t + 1000));
}

int main(void) {
  test_single_key();
  test_chord();
  test_modifier_alone();
  test_recording();
  test_recording_edges();
  test_recording_full();
  test_reselect_cancel_clear();
  test_passthrough();
  test_prog_pause();
  test_plug_while_held();
  test_encoder();
  test_wheel_pileup();
  test_report_formats();
  test_rollover();
  test_two_interfaces();
  test_storage_persists();
  test_storage_wears_through_banks();
  test_storage_boot_leaves_room();
  test_storage_power_loss();
  test_storage_garbage();
  test_storage_write_error();
  test_random_use();
  test_queue_overflow();
  test_describe();
  test_led();
  printf("%d checks (%d simulated power cuts), %d failed\n", s_checks, s_power_cuts, s_failures);
  return s_failures != 0;
}
