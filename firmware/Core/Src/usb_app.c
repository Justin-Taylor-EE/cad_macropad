#include "usb_app.h"
#include "board.h"
#include "log.h"
#include "tusb.h"
#include <stdio.h>
#include <string.h>

// Keycodes 0x01..0x03 are rollover/POST/undefined errors, not keys.
#define HID_KEY_LAST_ERROR_CODE 0x03

static bool    s_pc_mounted;
static bool    s_terminal_open;
static uint8_t s_host_devices;
static char    s_last_key[24];

// Per HID instance index.
typedef struct {
  bool                  is_keyboard;
  bool                  boot_format;    // sends plain boot reports in spite of report_id
  uint8_t               report_id;      // keyboard report ID from the descriptor, 0 = none
  hid_keyboard_report_t prev;
} host_hid_t;
static host_hid_t s_hid[CFG_TUH_HID];

static uint8_t keyboard_count(void) {
  uint8_t n = 0;
  for (int i = 0; i < CFG_TUH_HID; i++) {
    n += s_hid[i].is_keyboard;
  }
  return n;
}

void usb_app_init(void) {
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

void usb_app_task(void) {
  tud_task();
  tuh_task();
}

bool usb_pc_mounted(void)            { return s_pc_mounted; }
bool usb_terminal_open(void)         { return s_terminal_open; }
uint8_t usb_host_device_count(void)  { return s_host_devices; }
bool usb_host_keyboard(void)         { return keyboard_count() > 0; }
const char* usb_host_last_key(void)  { return s_last_key; }

//--------------------------------------------------------------------+
// Device (PC side)
//--------------------------------------------------------------------+

void tud_mount_cb(void)   { s_pc_mounted = true; }
void tud_umount_cb(void)  { s_pc_mounted = false; s_terminal_open = false; }
void tud_suspend_cb(bool remote_wakeup_en) { (void) remote_wakeup_en; s_pc_mounted = false; }
void tud_resume_cb(void)  { s_pc_mounted = tud_mounted(); }

void tud_cdc_line_state_cb(uint8_t itf, bool dtr, bool rts) {
  (void) itf;
  (void) rts;
  const bool was_open = s_terminal_open;
  s_terminal_open = dtr;
  if (dtr && !was_open) {
    app_on_terminal_open();
  }
}

void tud_cdc_rx_cb(uint8_t itf) {
  (void) itf;
  char buf[16];
  uint32_t n = tud_cdc_read(buf, sizeof(buf));
  for (uint32_t i = 0; i < n; i++) {
    app_on_command(buf[i]);
  }
}

//--------------------------------------------------------------------+
// Host (USB-A keyboard port)
//--------------------------------------------------------------------+

void tuh_mount_cb(uint8_t daddr) {
  s_host_devices++;
  uint16_t vid = 0, pid = 0;
  tuh_vid_pid_get(daddr, &vid, &pid);
  log_printf("[host] device %u attached, VID:PID %04X:%04X\r\n", daddr, vid, pid);
}

void tuh_umount_cb(uint8_t daddr) {
  if (s_host_devices) {
    s_host_devices--;
  }
  log_printf("[host] device %u removed\r\n", daddr);
}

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

void tuh_hid_mount_cb(uint8_t dev_addr, uint8_t idx, const uint8_t* report_desc, uint16_t desc_len) {
  static const char* const proto_name[] = {"other", "keyboard", "mouse"};
  const uint8_t proto = tuh_hid_interface_protocol(dev_addr, idx);
  log_printf("[host] device %u HID interface %u: %s\r\n", dev_addr, idx, proto_name[proto < 3 ? proto : 0]);

  if (proto == HID_ITF_PROTOCOL_KEYBOARD) {
    if (idx < CFG_TUH_HID) {
      host_hid_t* h = &s_hid[idx];
      memset(h, 0, sizeof(*h));
      h->is_keyboard = true;
      h->report_id = keyboard_report_id(report_desc, desc_len);
      log_printf("[host] keyboard report ID %u\r\n", h->report_id);
    }
    if (!tuh_hid_receive_report(dev_addr, idx)) {
      log_printf("[host] error: cannot request keyboard reports\r\n");
    }
  }
}

void tuh_hid_umount_cb(uint8_t dev_addr, uint8_t idx) {
  (void) dev_addr;
  if (idx < CFG_TUH_HID) {
    memset(&s_hid[idx], 0, sizeof(s_hid[idx]));
  }
}

static const char* special_key_name(uint8_t code) {
  switch (code) {
    case HID_KEY_ENTER:        return "Enter";
    case HID_KEY_ESCAPE:       return "Esc";
    case HID_KEY_BACKSPACE:    return "Bksp";
    case HID_KEY_TAB:          return "Tab";
    case HID_KEY_SPACE:        return "Space";
    case HID_KEY_CAPS_LOCK:    return "Caps";
    case HID_KEY_PRINT_SCREEN: return "PrtSc";
    case HID_KEY_SCROLL_LOCK:  return "ScrLk";
    case HID_KEY_PAUSE:        return "Pause";
    case HID_KEY_INSERT:       return "Ins";
    case HID_KEY_HOME:         return "Home";
    case HID_KEY_PAGE_UP:      return "PgUp";
    case HID_KEY_DELETE:       return "Del";
    case HID_KEY_END:          return "End";
    case HID_KEY_PAGE_DOWN:    return "PgDn";
    case HID_KEY_ARROW_RIGHT:  return "Right";
    case HID_KEY_ARROW_LEFT:   return "Left";
    case HID_KEY_ARROW_DOWN:   return "Down";
    case HID_KEY_ARROW_UP:     return "Up";
    case HID_KEY_NUM_LOCK:     return "NumLk";
    case HID_KEY_APPLICATION:  return "Menu";
    default:                   return NULL;
  }
}

// e.g. "Ctrl+Shift+F5"
static void describe_key(uint8_t modifier, uint8_t code, char* out, size_t out_len) {
  static const uint8_t ascii[128][2] = {HID_KEYCODE_TO_ASCII};
  size_t n = 0;
  out[0] = '\0';
#define APPEND(str) n += (size_t) snprintf(out + n, n < out_len ? out_len - n : 0, "%s", (str))
  if (modifier & (KEYBOARD_MODIFIER_LEFTCTRL | KEYBOARD_MODIFIER_RIGHTCTRL))   APPEND("Ctrl+");
  if (modifier & (KEYBOARD_MODIFIER_LEFTALT | KEYBOARD_MODIFIER_RIGHTALT))     APPEND("Alt+");
  if (modifier & (KEYBOARD_MODIFIER_LEFTSHIFT | KEYBOARD_MODIFIER_RIGHTSHIFT)) APPEND("Shift+");
  if (modifier & (KEYBOARD_MODIFIER_LEFTGUI | KEYBOARD_MODIFIER_RIGHTGUI))     APPEND("Win+");

  char tmp[8];
  const char* name = special_key_name(code);
  if (name) {
    APPEND(name);
  } else if (code >= HID_KEY_F1 && code <= HID_KEY_F12) {
    snprintf(tmp, sizeof(tmp), "F%u", code - HID_KEY_F1 + 1);
    APPEND(tmp);
  } else if (code >= HID_KEY_F13 && code <= HID_KEY_F24) {
    snprintf(tmp, sizeof(tmp), "F%u", code - HID_KEY_F13 + 13);
    APPEND(tmp);
  } else if (code < 128 && ascii[code][0] >= 0x21 && ascii[code][0] <= 0x7E) {
    tmp[0] = (char) ascii[code][0];   // unshifted: Shift+ is already shown
    tmp[1] = '\0';
    APPEND(tmp);
  } else {
    snprintf(tmp, sizeof(tmp), "0x%02X", code);
    APPEND(tmp);
  }
#undef APPEND
}

static bool in_report(const hid_keyboard_report_t* r, uint8_t code) {
  for (int i = 0; i < 6; i++) {
    if (r->keycode[i] == code) {
      return true;
    }
  }
  return false;
}

// Some keyboards ignore the boot protocol request and keep putting their report ID in front:
// [id, modifier, reserved, keys...] instead of [modifier, reserved, 6 keys]. Returns false if
// this is not a keyboard report.
static bool decode_keyboard_report(host_hid_t* h, const uint8_t* report, uint16_t len, hid_keyboard_report_t* out) {
  if (h->report_id && !h->boot_format && report[0] != h->report_id) {
    if (len != sizeof(*out)) {
      return false;   // another report ID on the same interface, e.g. media keys
    }
    h->boot_format = true;   // an ID would be there every time, so byte 0 is the modifier
  }
  if (h->report_id && !h->boot_format) {
    report++;
    len--;
  }
  if (len < 3) {
    return false;
  }
  memset(out, 0, sizeof(*out));
  memcpy(out, report, len < sizeof(*out) ? len : sizeof(*out));
  return true;
}

static void log_raw_report(const uint8_t* report, uint16_t len) {
  char hex[16 * 3 + 1] = "";
  for (uint16_t i = 0; i < len && i < 16; i++) {
    snprintf(hex + i * 3, 4, "%02X ", report[i]);
  }
  log_printf("[host] raw (%u bytes): %s\r\n", len, hex);
}

void tuh_hid_report_received_cb(uint8_t dev_addr, uint8_t idx, const uint8_t* report, uint16_t len) {
  if (idx < CFG_TUH_HID && s_hid[idx].is_keyboard && len > 0) {
    host_hid_t* h = &s_hid[idx];
    hid_keyboard_report_t r;
    log_raw_report(report, len);

    if (decode_keyboard_report(h, report, len, &r)) {
      for (int i = 0; i < 6; i++) {
        const uint8_t code = r.keycode[i];
        if (code > HID_KEY_LAST_ERROR_CODE && !in_report(&h->prev, code)) {
          describe_key(r.modifier, code, s_last_key, sizeof(s_last_key));
          log_printf("[host] key down: %s (HID 0x%02X, modifiers 0x%02X)\r\n", s_last_key, code, r.modifier);
        }
      }
      for (int i = 0; i < 6; i++) {
        const uint8_t code = h->prev.keycode[i];
        if (code > HID_KEY_LAST_ERROR_CODE && !in_report(&r, code)) {
          log_printf("[host] key up:   HID 0x%02X\r\n", code);
        }
      }
      if (r.modifier != h->prev.modifier) {
        log_printf("[host] modifiers 0x%02X\r\n", r.modifier);
      }
      h->prev = r;
    }
  }

  // Ask for the next report.
  tuh_hid_receive_report(dev_addr, idx);
}

void usb_host_print_keyboards(void) {
  for (int i = 0; i < CFG_TUH_HID; i++) {
    if (s_hid[i].is_keyboard) {
      log_printf("keyboard:  HID %d, report ID %u%s\r\n", i, s_hid[i].report_id,
                 s_hid[i].boot_format ? " (sends boot format)" : "");
    }
  }
}
