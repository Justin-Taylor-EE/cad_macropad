// CAD macropad: macro firmware.
//
//   No keyboard on the USB-A port: pressing a key plays its macro on the PC.
//   Keyboard plugged in: programming. Press a macropad key, then type the key or chord to
//   assign; or press the encoder, type a sequence, and press the encoder again.
//
// app.c      modes and programming          player.c   macros -> HID reports
// storage.c  macros in flash                kbd.c      keyboard reports -> key events
// usb_ports.c  both USB ports               led.c      status LED patterns

#include "app.h"
#include "board.h"
#include "inputs.h"
#include "kbd.h"
#include "led.h"
#include "log.h"
#include "player.h"
#include "storage.h"
#include "usb_ports.h"

#define FIRMWARE_NAME "macropad 1.0"

//--------------------------------------------------------------------+
// Serial terminal
//--------------------------------------------------------------------+

static void print_help(void) {
  log_printf("Commands: h help | s status | l list macros | d reboot to DFU\r\n");
}

static void print_status(void) {
  static const char* const mode[] = {"run", "programming", "waiting for a key", "recording", "programming paused"};
  log_printf("mode:    %s\r\n", mode[app_mode()]);
  log_printf("clock:   %s\r\n", board_clock_source() == CLOCK_HSE_PLL
             ? "crystal" : "INTERNAL RC: the 8 MHz crystal did not start, USB timing is out of spec");
  log_printf("USB-A:   keyboard %s, power fault %s\r\n", kbd_present() ? "connected" : "none",
             board_host_fault() ? "YES" : "no");
  log_printf("storage: %lu of 131072 bytes used in this bank\r\n", (unsigned long) storage_bytes_used());
}

void on_terminal_open(void) {
  log_printf("\r\n%s\r\n", FIRMWARE_NAME);
  print_help();
  print_status();
}

void on_terminal_command(char c) {
  switch (c) {
    case 'h': case 'H': case '?': print_help();      break;
    case 's': case 'S':           print_status();    break;
    case 'l': case 'L':           app_list_macros(); break;
    case 'd': case 'D':
      board_reboot_to_dfu();
      break;
    default:
      break;
  }
}

//--------------------------------------------------------------------+

static void monitor_host_power(uint32_t now_ms) {
  static bool     fault;
  static uint32_t changed_ms;
  if (board_host_fault() != fault && now_ms - changed_ms > 200) {
    fault = !fault;
    changed_ms = now_ms;
    log_printf("USB-A: power fault %s\r\n", fault ? "(over-current or over-temperature)" : "cleared");
  }
}

int main(void) {
  board_check_dfu_request();
  board_init();
  board_led(true);
  storage_init();   // may erase flash for a second or two: before USB starts
  board_led(false);
  inputs_init();
  player_init();
  app_init();
  usb_ports_init();

  while (1) {
    usb_ports_task();
    const uint32_t now = board_millis();

    app_keyboard_present(kbd_present());

    inputs_task();
    input_event_t e;
    while (inputs_next_event(&e)) {
      if (e.type == EVT_KEY_DOWN || e.type == EVT_ENC_SW_DOWN) {
        usb_pc_wake();
      }
      app_input(&e, now);
    }

    if (usb_pc_ready()) {
      player_task(now);
    } else {
      player_flush();   // no PC, or it sleeps: don't let key presses pile up
    }

    monitor_host_power(now);
    board_led(led_level(app_mode(), player_busy(), usb_pc_connected(), now));
  }
}
