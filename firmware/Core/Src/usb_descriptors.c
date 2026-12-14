#include <string.h>
#include "stm32f4xx.h"
#include "tusb.h"

// pid.codes test VID/PID (1209:0001): for private testing only. Replace before shipping.
#define USB_VID 0x1209
#define USB_PID 0x0001

static const tusb_desc_device_t desc_device = {
  .bLength            = sizeof(tusb_desc_device_t),
  .bDescriptorType    = TUSB_DESC_DEVICE,
  .bcdUSB             = 0x0200,
  // CDC uses an Interface Association Descriptor.
  .bDeviceClass       = TUSB_CLASS_MISC,
  .bDeviceSubClass    = MISC_SUBCLASS_COMMON,
  .bDeviceProtocol    = MISC_PROTOCOL_IAD,
  .bMaxPacketSize0    = CFG_TUD_ENDPOINT0_SIZE,
  .idVendor           = USB_VID,
  .idProduct          = USB_PID,
  .bcdDevice          = 0x0001,
  .iManufacturer      = 0x01,
  .iProduct           = 0x02,
  .iSerialNumber      = 0x03,
  .bNumConfigurations = 0x01,
};

const uint8_t* tud_descriptor_device_cb(void) {
  return (const uint8_t*) &desc_device;
}

enum { ITF_NUM_CDC = 0, ITF_NUM_CDC_DATA, ITF_NUM_TOTAL };

#define EPNUM_CDC_NOTIF 0x81
#define EPNUM_CDC_OUT   0x02
#define EPNUM_CDC_IN    0x82
#define CONFIG_TOTAL_LEN (TUD_CONFIG_DESC_LEN + TUD_CDC_DESC_LEN)

static const uint8_t desc_configuration[] = {
  TUD_CONFIG_DESCRIPTOR(1, ITF_NUM_TOTAL, 0, CONFIG_TOTAL_LEN, 0x00, 500),
  TUD_CDC_DESCRIPTOR(ITF_NUM_CDC, 4, EPNUM_CDC_NOTIF, 8, EPNUM_CDC_OUT, EPNUM_CDC_IN, 64),
};

const uint8_t* tud_descriptor_configuration_cb(uint8_t index) {
  (void) index;
  return desc_configuration;
}

enum { STRID_LANGID = 0, STRID_MANUFACTURER, STRID_PRODUCT, STRID_SERIAL, STRID_CDC };

static const char* const string_desc[] = {
  [STRID_MANUFACTURER] = "CAD Macropad",
  [STRID_PRODUCT]      = "CAD Macropad test firmware",
  [STRID_CDC]          = "Macropad test log",
};

static uint16_t desc_str[32 + 1];

const uint16_t* tud_descriptor_string_cb(uint8_t index, uint16_t langid) {
  (void) langid;
  size_t len;

  if (index == STRID_LANGID) {
    desc_str[1] = 0x0409;  // English (US)
    len = 1;
  } else if (index == STRID_SERIAL) {
    // 96-bit unique device ID as 24 hex digits.
    const uint32_t uid[3] = {
      *(const uint32_t*)(UID_BASE + 0), *(const uint32_t*)(UID_BASE + 4), *(const uint32_t*)(UID_BASE + 8)};
    static const char hex[] = "0123456789ABCDEF";
    len = 0;
    for (int w = 2; w >= 0; w--) {
      for (int nib = 7; nib >= 0; nib--) {
        desc_str[1 + len++] = (uint16_t) hex[(uid[w] >> (nib * 4)) & 0xF];
      }
    }
  } else {
    if (index >= TU_ARRAY_SIZE(string_desc) || string_desc[index] == NULL) {
      return NULL;
    }
    const char* str = string_desc[index];
    len = strlen(str);
    if (len > 32) {
      len = 32;
    }
    for (size_t i = 0; i < len; i++) {
      desc_str[1 + i] = (uint16_t) str[i];
    }
  }

  desc_str[0] = (uint16_t)((TUSB_DESC_STRING << 8) | (2 * len + 2));
  return desc_str;
}
