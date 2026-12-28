#ifndef TUSB_CONFIG_H
#define TUSB_CONFIG_H

// Macro firmware. TinyUSB runs a device and a host at the same time:
//   rhport 0 = OTG_FS -> USB-C to the PC (HID keyboard + mouse, CDC serial log)
//   rhport 1 = OTG_HS on its internal full-speed PHY -> USB-A keyboard port

#ifndef CFG_TUSB_MCU
#error CFG_TUSB_MCU must be defined (CMakeLists.txt sets OPT_MCU_STM32F4)
#endif

#define CFG_TUSB_OS               OPT_OS_NONE
#define CFG_TUSB_DEBUG            0

#define CFG_TUSB_MEM_SECTION
#define CFG_TUSB_MEM_ALIGN        __attribute__((aligned(4)))

//------------- Device -------------//
#define CFG_TUD_ENABLED           1
#define CFG_TUD_MAX_SPEED         OPT_MODE_FULL_SPEED
#define CFG_TUD_ENDPOINT0_SIZE    64

#define CFG_TUD_HID               1
#define CFG_TUD_HID_EP_BUFSIZE    16

#define CFG_TUD_CDC               1
#define CFG_TUD_CDC_RX_BUFSIZE    64
#define CFG_TUD_CDC_TX_BUFSIZE    2048   // holds the whole macro list
#define CFG_TUD_CDC_RX_EPSIZE     64
#define CFG_TUD_CDC_TX_EPSIZE     64

//------------- Host -------------//
#define CFG_TUH_ENABLED           1
#define CFG_TUH_MAX_SPEED         OPT_MODE_FULL_SPEED   // forces the internal FS PHY on OTG_HS

#define CFG_TUH_ENUMERATION_BUFSIZE 512   // also limits the HID report descriptors we can read
#define CFG_TUH_HUB               1
#define CFG_TUH_DEVICE_MAX        4     // keyboards with a built-in hub count here
#define CFG_TUH_HID               8     // keyboards often expose several HID interfaces
#define CFG_TUH_HID_EPIN_BUFSIZE  64
#define CFG_TUH_HID_EPOUT_BUFSIZE 64

#endif
