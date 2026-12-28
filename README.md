# CAD Macropad

A 4×4 hot-swap macro/hotkey keypad for CAD programs, built around an **STM32F405**.

The keypad is programmed without any PC software: plug a regular USB keyboard
into the keypad, press the keypad key you want to assign, then type the key
combination on the keyboard. To record a longer sequence, press the encoder before
and after typing it. The macro is saved to flash. Unplug the keyboard and the keypad
plays its macros. See [firmware/README.md](firmware/README.md).

## Features (v1 target)

- 16 × MX-style keys in Kailh hot-swap sockets (CPG151101S11)
- EC11 rotary encoder with push button (zoom / scroll)
- USB-C device port to the PC (HID keyboard + consumer + mouse)
- USB-A host port for a keyboard (macro programming + passthrough)
- 128×32 SSD1306 OLED for status and key labels
- USB DFU firmware updates over the USB-C port (STM32 ROM bootloader)

## Architecture

| Port | STM32 pins | Role |
|---|---|---|
| OTG_FS | PA11 / PA12 | USB **device** to PC (USB-C) |
| OTG_HS (internal FS PHY) | PB14 / PB15 | USB **host** for keyboard (USB-A) |

Firmware: STM32 HAL/LL + [TinyUSB](https://github.com/hathach/tinyusb)
(device on one port, host on the other).

## Repository layout

```
hardware/   KiCad 10 project (schematic + PCB)
firmware/   STM32 firmware (macro firmware and hardware test firmware)
docs/       Design notes and plan
```

## Status

- [x] KiCad project + hierarchical sheets
- [x] Key matrix schematic (4×4, COL2ROW diodes)
- [x] MCU sheet (STM32F405RGT6, crystal, BOOT0/BOOT1, reset, SWD, status LED)
- [x] Power, USB device, USB host, peripherals sheets (ERC clean)
- [x] Switch footprints: Kailh MX hot-swap (`SW_Hotswap_Kailh_MX_1.00u`)
- [x] Crystal chosen (8 MHz, 12 pF load, 15 pF caps); LCSC part numbers on every part (`hardware/bom/`)
- [ ] Dual-USB proof of concept on a dev board
- [ ] PCB layout, plate, case
- [x] Hardware test firmware (`firmware/`: matrix, encoder, OLED, dual USB device + host)
- [x] Macro firmware v1 (`firmware/`: programming from a keyboard, sequences, flash storage; runs on the board, macros still to be tried out)
- [ ] OLED menus and key labels

See [docs/plan.md](docs/plan.md) for the full plan.

## Required KiCad libraries

Install **"Keyswitch Kicad Library"** from *Tools → Plugin and Content Manager → Libraries*
for the Kailh hot-swap footprints.
