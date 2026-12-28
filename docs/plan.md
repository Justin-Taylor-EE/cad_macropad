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

## MCU pin map (STM32F405RGT6, LQFP-64)

| Function | Pin(s) | Notes |
|---|---|---|
| ROW0–ROW3 | PC0–PC3 | Outputs, driven low one at a time (diode cathode on row) |
| COL0–COL3 | PC6–PC9 | Inputs with internal pull-up (read low = pressed) |
| USB device D−/D+ | PA11 / PA12 | OTG_FS → USB-C |
| USB host D−/D+ | PB14 / PB15 | OTG_HS (internal FS PHY) → USB-A |
| USB_HOST_EN | PB10 | TPS2051C enable, 10k pull-down (off at reset) |
| USB_HOST_FLT | PB11 | TPS2051C fault, open-drain, 10k pull-up |
| I2C1 SCL / SDA | PB6 / PB7 | OLED, 4.7k pull-ups |
| ENC_A / ENC_B | PA6 / PA7 | TIM3 encoder mode |
| ENC_SW | PA5 | 10k pull-up |
| PROG_BTN | PC13 | 10k pull-up, active low |
| LED_DATA | PA0 | Reserved for RGB (TIM2/TIM5 + DMA), test point only for now |
| STATUS_LED | PB1 | Through 1k |
| SWDIO / SWCLK / SWO | PA13 / PA14 / PB3 | 10-pin 1.27 mm Cortex debug header |
| HSE | PH0 / PH1 | 8 MHz crystal |
| BOOT0 / BOOT1 | BOOT0 / PB2 | 10k pull-downs; hold BOOT0 button at reset for USB DFU |

## Hot-swap footprint

Kailh CPG151101S11 socket, from the "Keyswitch Kicad Library" (KiCad PCM).
Sockets on B.Cu. Use a switch plate (FR4/aluminium or 3D-printed) so the
sockets are not ripped off when keycaps are pulled.

## Firmware

TinyUSB: device (HID keyboard + consumer + mouse, optional CDC) on OTG_FS,
host (HID + hub) on OTG_HS. Keyboard read in boot protocol.

Programming state machine:

```
RUN --keyboard plugged in--> PROGRAM --macropad key--> ARMED --key or chord typed--> save --> PROGRAM
                                                       ARMED --encoder--> RECORDING --encoder--> save --> PROGRAM
any state --keyboard unplugged--> RUN (an unfinished macro is dropped)
PROG: PROGRAM <--> PAUSED (macros work with the keyboard plugged in); in ARMED clears the macro;
      in RECORDING discards the recording
```

Macros are stored in two reserved internal flash sectors (append-log for wear levelling, second
sector for power-safe clean-up).

## Milestones

1. Prove dual USB (host + device) on an STM32F405 dev board
2. Schematic + ERC
3. Hot-swap footprints, 1:1 print check
4. PCB layout + DRC
5. Plate / case (DXF from KiCad)
6. Order (JLCPCB + assembly)
7. Firmware v1: scan, fixed macros, programming mode, flash storage
8. Firmware v2: sequences, OLED labels, encoder modes, profiles
