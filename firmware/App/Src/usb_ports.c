#include "usb_ports.h"
#include "board.h"
#include "kbd.h"
#include "log.h"
#include "player.h"
#include "tusb.h"
#include "usb_reports.h"
#include <string.h>

TU_VERIFY_STATIC(CFG_TUH_HID <= KBD_MAX_ITF, "kbd.c has too few interfaces");

// Per HID interface on the USB-A port.
typedef struct {
  uint8_t dev_addr;        // 0 = not a keyboard
  bool    want_report;     // the request for the next report must be repeated
  bool    leds_stale;      // the lock lights differ from what the PC asked for
  uint8_t led_report[2];   // must stay valid while the transfer runs
} host_itf_t;
static host_itf_t s_host[CFG_TUH_HID];

static uint8_t s_leds;     // lock lights as last set by the PC

void usb_ports_init(void) {
  // Power the USB-A port first so a keyboard is already up when the host port starts.
  board_host_power(true);

  tusb_rhport_init_t dev_init = {.role = TUSB_ROLE_DEVICE, .speed = TUSB_SPEED_FULL};
  tusb_rhport_init_t host_init = {.role = TUSB_ROLE_HOST, .speed = TUSB_SPEED_FULL};

  // VBUS of the USB-C port is not wired to PA9: no VBUS sensing.
  tud_configure_dwc2_t dcfg = CFG_TUD_CONFIGURE_DWC2_DEFAULT;
  dcfg.vbus_sensing = false;
  tud_configure(USB_DEVICE_RHPORT, TUD_CFGID_DWC2, &dcfg);

  tusb_init(USB_DEVICE_RHPORT, &dev_init);
  tusb_init(USB_HOST_RHPORT, &host_init);
}

static void update_keyboard_leds(uint8_t itf) {
  host_itf_t* h = &s_host[itf];
  uint8_t report[2], report_id;
  if (!tuh_mounted(h->dev_addr)) {
    return;   // still being set up
  }
  const uint8_t len = kbd_led_report(itf, s_leds, report, &report_id);
  if (len == 0) {
    return;   // report format not known until the first key press
  }
  memcpy(h->led_report, report, sizeof(report));
  if (tuh_hid_set_report(h->dev_addr, itf, report_id, HID_REPORT_TYPE_OUTPUT, h->led_report, len)) {
    h->leds_stale = false;
  }
}

void usb_ports_task(void) {
  tud_task();
  tuh_task();

  for (uint8_t itf = 0; itf < CFG_TUH_HID; itf++) {
    host_itf_t* h = &s_host[itf];
    if (h->dev_addr == 0) {
      continue;
    }
    if (h->want_report && tuh_hid_receive_report(h->dev_addr, itf)) {
      h->want_report = false;
    }
    if (h->leds_stale) {
      update_keyboard_leds(itf);
    }
  }
}

//--------------------------------------------------------------------+
// USB-C: the PC
//--------------------------------------------------------------------+

bool usb_pc_connected(void) { return tud_mounted(); }
bool usb_pc_ready(void)     { return tud_ready(); }

void usb_pc_wake(void) {
  if (tud_suspended()) {
    tud_remote_wakeup();
  }
}

bool hid_send_keyboard(uint8_t modifiers, const uint8_t keys[6]) {
  return tud_hid_ready() && tud_hid_keyboard_report(REPORT_ID_KEYBOARD, modifiers, keys);
}

bool hid_send_wheel(int8_t detents) {
  return tud_hid_ready() && tud_hid_mouse_report(REPORT_ID_MOUSE, 0, 0, 0, detents, 0);
}

uint16_t tud_hid_get_report_cb(uint8_t instance, uint8_t report_id, hid_report_type_t report_type,
                               uint8_t* buffer, uint16_t reqlen) {
  (void) instance; (void) report_id; (void) report_type; (void) buffer; (void) reqlen;
  return 0;   // not supported: reports only go out on the interrupt endpoint
}

// Caps Lock and friends: pass the PC's lock lights on to the keyboard.
void tud_hid_set_report_cb(uint8_t instance, uint8_t report_id, hid_report_type_t report_type,
                           const uint8_t* buffer, uint16_t bufsize) {
  (void) instance;
  if (report_id != REPORT_ID_KEYBOARD || report_type != HID_REPORT_TYPE_OUTPUT || bufsize < 1) {
    return;
  }
  s_leds = buffer[0];
  for (int i = 0; i < CFG_TUH_HID; i++) {
    s_host[i].leds_stale = true;
  }
}

void tud_cdc_line_state_cb(uint8_t itf, bool dtr, bool rts) {
  (void) itf;
  (void) rts;
  static bool was_open;
  if (dtr && !was_open) {
    on_terminal_open();
  }
  was_open = dtr;
}

void tud_cdc_rx_cb(uint8_t itf) {
  (void) itf;
  char buf[16];
  const uint32_t n = tud_cdc_read(buf, sizeof(buf));
  for (uint32_t i = 0; i < n; i++) {
    on_terminal_command(buf[i]);
  }
}

//--------------------------------------------------------------------+
// USB-A: the keyboard
//--------------------------------------------------------------------+

// Report ID of the keyboard collection, 0 if its reports carry none.
static uint8_t keyboard_report_id(const uint8_t* desc, uint16_t len) {
  tuh_hid_report_info_t info[8];
  const uint8_t n = tuh_hid_parse_report_descriptor(info, 8, desc, desc ? len : 0);
  for (uint8_t i = 0; i < n; i++) {
    if (info[i].usage_page == HID_USAGE_PAGE_DESKTOP && info[i].usage == HID_USAGE_DESKTOP_KEYBOARD) {
      return info[i].report_id;
    }
  }
  return 0;
}

void tuh_hid_mount_cb(uint8_t dev_addr, uint8_t itf, const uint8_t* report_desc, uint16_t desc_len) {
  if (itf >= CFG_TUH_HID || tuh_hid_interface_protocol(dev_addr, itf) != HID_ITF_PROTOCOL_KEYBOARD) {
    return;
  }
  uint16_t vid = 0, pid = 0;
  tuh_vid_pid_get(dev_addr, &vid, &pid);
  const uint8_t report_id = keyboard_report_id(report_desc, desc_len);
  log_printf("USB-A: keyboard %04X:%04X, report ID %u\r\n", vid, pid, report_id);

  kbd_mount(itf, report_id);
  s_host[itf] = (host_itf_t){.dev_addr = dev_addr, .want_report = true, .leds_stale = true};
}

void tuh_hid_umount_cb(uint8_t dev_addr, uint8_t itf) {
  (void) dev_addr;
  if (itf < CFG_TUH_HID && s_host[itf].dev_addr != 0) {
    s_host[itf].dev_addr = 0;
    kbd_unmount(itf);
  }
}

void tuh_hid_report_received_cb(uint8_t dev_addr, uint8_t itf, const uint8_t* report, uint16_t len) {
  (void) dev_addr;
  if (itf < CFG_TUH_HID && s_host[itf].dev_addr != 0) {
    if (kbd_report(itf, report, len)) {
      usb_pc_wake();
    }
    s_host[itf].want_report = true;   // asked for in usb_ports_task()
  }
}
