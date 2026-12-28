// CAD macropad: hardware bring-up / test firmware.
//
// Exercises every block on the board and reports what it sees on the OLED and on a
// USB serial port (USB-C to the PC):
//   - 168 MHz clock from the 8 MHz crystal (falls back to the internal RC if it fails)
//   - status LED heartbeat
//   - 4x4 key matrix, EC11 encoder + push switch, PROG button
//   - SSD1306 128x32 OLED on I2C1
//   - USB device (CDC serial log) on OTG_FS, USB host (keyboard) on OTG_HS at the same time
//   - USB-A port power switch enable + fault input
//
// Serial commands: h = help, s = status, p = toggle USB-A power, o = retry OLED,
//                  d = reboot into the ROM USB DFU bootloader.

#include <stdio.h>
#include <string.h>
#include "board.h"
#include "inputs.h"
#include "log.h"
#include "ssd1306.h"
#include "usb_app.h"

#define FIRMWARE_NAME "macropad-test 0.1"

#define DISPLAY_PERIOD_MS   50     // 20 fps at most, only when something changed
#define OLED_RETRY_MS       3000
#define FAULT_LOG_HOLDOFF   200

static bool     s_display_dirty = true;
static uint32_t s_key_presses;
static bool     s_host_fault;

static const char* clock_name(void) {
  return board_clock_source() == CLOCK_HSE_PLL ? "HSE" : "HSI!";
}

//--------------------------------------------------------------------+
// Serial terminal
//--------------------------------------------------------------------+

static void print_help(void) {
  log_printf("Commands: h help | s status | p toggle USB-A power | o retry OLED | d reboot to DFU\r\n");
}

static void print_status(void) {
  log_printf("--- %s status ---\r\n", FIRMWARE_NAME);
  log_printf("clock:     %s, SYSCLK %lu Hz%s\r\n", clock_name(), (unsigned long) SystemCoreClock,
             board_clock_source() == CLOCK_HSE_PLL ? "" : "  <-- 8 MHz crystal did not start; USB timing out of spec");
  log_printf("oled:      %s\r\n", oled_present() ? "found" : "NOT FOUND (no ACK at 0x3C/0x3D)");
  log_printf("keys held: 0x%04X, presses since boot: %lu\r\n", inputs_key_bitmap(), (unsigned long) s_key_presses);
  log_printf("encoder:   %ld detents, switch %s\r\n", (long) inputs_encoder_position(), inputs_enc_sw() ? "down" : "up");
  log_printf("PROG:      %s\r\n", inputs_prog() ? "down" : "up");
  log_printf("USB-A:     power %s, fault %s, %u device(s), keyboard %s\r\n",
             board_host_power_is_on() ? "on" : "off", board_host_fault() ? "YES" : "no",
             usb_host_device_count(), usb_host_keyboard() ? "yes" : "no");
  usb_host_print_keyboards();
  log_printf("last key from keyboard: %s\r\n", usb_host_last_key()[0] ? usb_host_last_key() : "(none)");
}

void app_on_terminal_open(void) {
  log_printf("\r\n%s - CAD macropad hardware test\r\n", FIRMWARE_NAME);
  print_help();
  print_status();
}

void app_on_command(char c) {
  switch (c) {
    case 'h': case 'H': case '?':
      print_help();
      break;
    case 's': case 'S':
      print_status();
      break;
    case 'p': case 'P':
      board_host_power(!board_host_power_is_on());
      log_printf("USB-A power %s\r\n", board_host_power_is_on() ? "on" : "off");
      s_display_dirty = true;
      break;
    case 'o': case 'O':
      log_printf("OLED %s\r\n", oled_init() ? "found" : "not found");
      s_display_dirty = true;
      break;
    case 'd': case 'D':
      log_printf("Rebooting into the ROM USB DFU bootloader...\r\n");
      HAL_Delay(50);   // let the message go out
      board_reboot_to_dfu();
      break;
    case '\r': case '\n':
      break;
    default:
      log_printf("Unknown command '%c'. ", c);
      print_help();
      break;
  }
}

//--------------------------------------------------------------------+
// Events
//--------------------------------------------------------------------+

static void handle_event(const input_event_t* e) {
  switch (e->type) {
    case EVT_KEY_DOWN:
      s_key_presses++;
      log_printf("[key] SW%d (row %d, col %d) down\r\n", e->value + 1, e->value / MATRIX_COLS, e->value % MATRIX_COLS);
      break;
    case EVT_KEY_UP:
      log_printf("[key] SW%d up\r\n", e->value + 1);
      break;
    case EVT_ENC_TURN:
      log_printf("[enc] %+d -> position %ld\r\n", e->value, (long) inputs_encoder_position());
      break;
    case EVT_ENC_SW_DOWN: log_printf("[enc] switch down\r\n"); break;
    case EVT_ENC_SW_UP:   log_printf("[enc] switch up\r\n");   break;
    case EVT_PROG_DOWN:   log_printf("[prog] down\r\n");       break;
    case EVT_PROG_UP:     log_printf("[prog] up\r\n");         break;
    default: break;
  }
  s_display_dirty = true;
}

static void monitor_host_power(void) {
  static uint32_t changed_at;
  const bool fault = board_host_fault();
  if (fault != s_host_fault && (board_millis() - changed_at) > FAULT_LOG_HOLDOFF) {
    s_host_fault = fault;
    changed_at = board_millis();
    log_printf("[host] power switch fault %s\r\n", fault ? "ASSERTED (over-current or over-temperature)" : "cleared");
    s_display_dirty = true;
  }
}

//--------------------------------------------------------------------+
// LED and display
//--------------------------------------------------------------------+

static void led_task(void) {
  // Solid while any input is held; otherwise blink: 1 Hz with the PC connected, 4 Hz without.
  if (inputs_key_bitmap() || inputs_enc_sw() || inputs_prog()) {
    board_led(true);
    return;
  }
  const uint32_t half_period = usb_pc_mounted() ? 500 : 125;
  board_led(((board_millis() / half_period) & 1u) != 0);
}

static void draw_display(void) {
  char line[24];
  oled_clear();

  // 4x4 key grid on the left, filled squares = pressed.
  const uint16_t keys = inputs_key_bitmap();
  for (int k = 0; k < NUM_KEYS; k++) {
    oled_rect((k % MATRIX_COLS) * 8, (k / MATRIX_COLS) * 8, 7, 7, (keys >> k) & 1u);
  }

  const int x = 36;
  snprintf(line, sizeof(line), "PC:%s ENC:%+ld", usb_pc_mounted() ? "OK" : "--", (long) inputs_encoder_position());
  oled_text(x, 0, line);

  snprintf(line, sizeof(line), "PRG:%d SW:%d %s", inputs_prog(), inputs_enc_sw(), clock_name());
  oled_text(x, 8, line);

  if (!board_host_power_is_on()) {
    snprintf(line, sizeof(line), "KB:power off");
  } else if (s_host_fault) {
    snprintf(line, sizeof(line), "KB:FAULT");
  } else if (usb_host_keyboard()) {
    snprintf(line, sizeof(line), "KB:ok (%u dev)", usb_host_device_count());
  } else if (usb_host_device_count()) {
    snprintf(line, sizeof(line), "KB:%u dev, no kb", usb_host_device_count());
  } else {
    snprintf(line, sizeof(line), "KB:none");
  }
  oled_text(x, 16, line);

  snprintf(line, sizeof(line), "%.15s", usb_host_last_key()[0] ? usb_host_last_key() : "type on kb...");
  oled_text(x, 24, line);

  oled_show();
}

static void display_task(void) {
  static uint32_t last_draw, last_retry;
  static uint8_t  last_devices;
  static bool     last_mounted, last_kb;
  static char     last_key[24];
  const uint32_t now = board_millis();

  if (!oled_present()) {
    if (now - last_retry >= OLED_RETRY_MS) {   // plugged in late, or a bus glitch
      last_retry = now;
      if (oled_init()) {
        log_printf("[oled] found\r\n");
        s_display_dirty = true;
      }
    }
    return;
  }

  // USB state changes arrive from callbacks; watch them here.
  if (usb_pc_mounted() != last_mounted || usb_host_keyboard() != last_kb ||
      usb_host_device_count() != last_devices || strcmp(usb_host_last_key(), last_key) != 0) {
    last_mounted = usb_pc_mounted();
    last_kb = usb_host_keyboard();
    last_devices = usb_host_device_count();
    strncpy(last_key, usb_host_last_key(), sizeof(last_key) - 1);
    s_display_dirty = true;
  }

  if (s_display_dirty && now - last_draw >= DISPLAY_PERIOD_MS) {
    last_draw = now;
    s_display_dirty = false;
    draw_display();
  }
  oled_task();   // sends one 128-byte page per call
}

static void boot_screen(void) {
  if (!oled_present()) {
    return;
  }
  oled_clear();
  oled_text(0, 0, "CAD macropad");
  oled_text(0, 8, FIRMWARE_NAME);
  char line[24];
  snprintf(line, sizeof(line), "clock %s %luMHz", clock_name(), (unsigned long)(SystemCoreClock / 1000000U));
  oled_text(0, 16, line);
  oled_text(0, 24, "press any key");
  oled_show();
  while (oled_busy()) {
    oled_task();
  }
}

//--------------------------------------------------------------------+

int main(void) {
  board_check_dfu_request();
  board_init();
  inputs_init();
  oled_init();
  boot_screen();
  usb_app_init();

  const uint32_t boot_screen_until = board_millis() + 1500;

  while (1) {
    usb_app_task();
    inputs_task();

    input_event_t e;
    while (inputs_next_event(&e)) {
      handle_event(&e);
    }

    monitor_host_power();
    led_task();
    if ((int32_t)(board_millis() - boot_screen_until) >= 0 || s_key_presses) {
      display_task();
    }
  }
}
