# Firmware

## Test firmware (`macropad-test 0.1`)

Hardware bring-up firmware: it exercises every block on the board and reports what it
sees on the OLED and on a USB serial port. It is not the macro firmware yet.

| Block | What it does |
|---|---|
| Clock | 168 MHz from the 8 MHz crystal. If the crystal does not start it falls back to the internal RC and says **HSI!** on screen (USB is then out of spec). |
| Status LED (PB1) | Blinks 4 Hz until the PC enumerates the board, then 1 Hz. Solid while any key or button is held. Fast blink forever = crash (HardFault). |
| Key matrix | 4x4 scan at 1 kHz, 5 ms debounce. Grid on the left of the OLED fills in as keys are pressed. |
| Encoder | TIM3 quadrature, counted in detents (4 counts per detent). Push switch on PA5. |
| PROG button | PC13. |
| OLED | SSD1306 128x32 on I2C1 (0x3C, or 0x3D). Retried every 3 s if it is not found. |
| USB-C (OTG_FS) | USB serial port (CDC) with a live event log and commands. |
| USB-A (OTG_HS, internal FS PHY) | Turns on the TPS2051C, runs a USB host at the same time as the device port, logs any keyboard's keys. Fault pin is monitored. |

### Build

Needs STM32CubeCLT (GCC, CMake and Ninja; the toolchain file finds `C:/ST/STM32CubeCLT_*`).

```powershell
git submodule update --init --depth 1
$env:Path = "C:\ST\STM32CubeCLT_1.23.0\CMake\bin;C:\ST\STM32CubeCLT_1.23.0\Ninja\bin;$env:Path"
cmake --preset debug
cmake --build --preset debug
```

Output: `build/debug/macropad_test.elf` (+ `.hex`, `.bin`). Use `release` for an optimised build.

CubeIDE 2.x can open it as a CMake project (*File > Import*), or just build from the command line.

### Flash

**SWD** (ST-LINK on J1):

```powershell
& "$env:STM32_PRG_PATH\STM32_Programmer_CLI.exe" -c port=SWD -w build/debug/macropad_test.elf -v -rst
```

**USB DFU** (no debugger): hold **BOOT0**, tap **RESET**, release BOOT0, then:

```powershell
& "$env:STM32_PRG_PATH\STM32_Programmer_CLI.exe" -c port=USB1 -w build/debug/macropad_test.hex -v -s
```

Once the test firmware is running, typing `d` in the serial terminal reboots into DFU
mode without touching BOOT0.

### Test procedure

1. Plug the USB-C port into the PC. LED blinks fast, then slows to 1 Hz when Windows
   enumerates it. A new COM port appears ("CAD Macropad test firmware", USB ID 1209:0001).
2. Open the COM port in any serial terminal (115200 8N1; the baud rate does not matter).
   You get a banner and a status report. Check `clock: HSE` and `oled: found`.
3. Press each key: the log prints `SW<n> (row, col)` and the OLED grid square fills.
   SW1 is row 0 col 0, SW16 is row 3 col 3.
4. Turn the encoder both ways and press it; press PROG.
5. Plug a USB keyboard into the USB-A port: the log shows its VID:PID and HID interfaces,
   the OLED shows `KB:ok`, and every key typed shows up as e.g. `Ctrl+Shift+F5`.
   This proves the device and host ports work at the same time.
6. `p` turns USB-A power off and on (keyboard should drop off and come back).

Serial commands: `h` help, `s` status, `p` toggle USB-A power, `o` retry OLED,
`d` reboot to DFU.

### Layout

```
Core/Inc, Core/Src   test firmware (board.c = clocks/GPIO/IRQs, inputs.c = matrix/encoder/buttons,
                     ssd1306.c = OLED, usb_app.c + usb_descriptors.c = TinyUSB, main.c = test logic)
cmake/               GCC toolchain file
lib/                 git submodules, pinned:
                       cmsis-core v5.9.0_20250520, cmsis-device-f4 v2.6.12,
                       stm32f4xx-hal-driver v1.8.6, tinyusb 0.21.0
STM32F405RGTX_FLASH.ld
```

The USB ID 1209:0001 is the pid.codes test ID, for private testing only.

## Next

Macro firmware v1 (HID keyboard + consumer + mouse on the device port, programming mode,
macros in flash). See [../docs/plan.md](../docs/plan.md).
