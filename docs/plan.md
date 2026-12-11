# Project plan

## MCU choice

**STM32F405RGT6** (alt: STM32F446RET6): two independent USB OTG controllers, so it
can be a USB device to the PC and a USB host to a keyboard at the same time.
ROM bootloader supports USB DFU on PA11/PA12.

Fallbacks if dual-port USB proves unreliable on the dev board:
- **Plan B:** STM32F072 / G0B1 (device) + WCH **CH9350L** (USB keyboard → UART bridge)
- **Plan C:** RP2350 with Pico-PIO-USB (software host port) + native USB device

## Hardware blocks

| Sheet | Contents |
|---|---|
| Power | USB-C VBUS, AP2112K-3.3 LDO, bulk/decoupling |
| MCU | STM32F405RGT6, 8 MHz HSE, VCAP caps, BOOT0, reset, SWD header |
| USB_Device | USB-C 16-pin, 5.1k CC pull-downs, USBLC6-2SC6 |
| USB_Host | USB-A, AP2553 current-limited VBUS switch, ~100 µF bulk, USBLC6-2SC6 |
| Key_Matrix | 4×4 MX hot-swap, 1N4148W per key, COL2ROW |
| Peripherals | EC11 encoder, SSD1306 OLED (I2C), PROG button, optional SK6812MINI-E |

## Hot-swap footprint

Kailh CPG151101S11 socket, from the "Keyswitch Kicad Library" (KiCad PCM).
Sockets on B.Cu. Use a switch plate (FR4/aluminium or 3D-printed) so the
sockets are not ripped off when keycaps are pulled.

## Firmware

TinyUSB: device (HID keyboard + consumer + mouse, optional CDC) on OTG_FS,
host (HID + hub) on OTG_HS. Keyboard read in boot protocol.

Programming state machine:

```
NORMAL --PROG--> SELECT_KEY --keypad key--> CAPTURE --> SAVE --> NORMAL
CAPTURE: chord mode (save when all keys released)
         or sequence mode (record until PROG pressed again)
Timeout / encoder press = cancel
```

Macros stored in a reserved internal flash sector (append-log for wear levelling).

## Milestones

1. Prove dual USB (host + device) on an STM32F405 dev board
2. Schematic + ERC
3. Hot-swap footprints, 1:1 print check
4. PCB layout + DRC
5. Plate / case (DXF from KiCad)
6. Order (JLCPCB + assembly)
7. Firmware v1: scan, fixed macros, programming mode, flash storage
8. Firmware v2: sequences, OLED labels, encoder modes, profiles
