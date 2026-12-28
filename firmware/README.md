# Firmware

Two programs share this folder: **`macropad`**, the macro firmware, and **`macropad_test`**,
the hardware bring-up firmware. Both are built every time.

## Macro firmware (`macropad 1.0`)

**No keyboard plugged into the USB-A port:** the macropad works. Pressing a key plays its macro.

**Keyboard plugged in:** programming mode.

| To | Do this |
|---|---|
| Assign one key or chord | Press the macropad key, then type e.g. `Ctrl+Shift+S` on the keyboard |
| Assign a modifier on its own | Press the macropad key, then tap e.g. Shift |
| Record a sequence | Press the macropad key, press the encoder, type, press the encoder again |
| Program the encoder | Turn it one click, or press it, instead of pressing a macropad key. Then the same as above |
| Clear a macro | Press the macropad key, then PROG |
| Cancel | Press the same macropad key again. While recording: PROG discards the recording |
| Test macros without unplugging | PROG switches programming off, PROG again switches it back on |

- A single key or chord is held for as long as the macropad key is, so it auto-repeats and
  Shift/Ctrl/Alt work as real modifiers. A recorded sequence plays once per press.
- Sequences are played at a fixed 5 ms per key event; the timing of your typing is not kept.
  A recording can hold about 500 keystrokes.
- With no macropad key picked, the keyboard types on the PC as usual. From picking a key until
  the macro is saved, nothing you type reaches the PC.
- An unassigned encoder sends mouse wheel scroll (clockwise = wheel up = zoom in).
- If the keyboard is unplugged before a macro is saved, the old macro stays.

### Status LED

| LED | Meaning |
|---|---|
| Off, on while a key is held or a macro plays | Normal use |
| Slow blink | Programming: pick a macropad key |
| Fast blink | Key picked: type the key or chord, or press the encoder to record |
| On | Recording |
| One long flash | Saved or cleared |
| One second of flicker | Not saved, or the recording is full (what fits is kept) |
| Double blip every 2 s | Keyboard plugged in, programming switched off |
| Short blip every 2 s | No PC connected |
| Fast blink that never stops, nothing responds | Crash (HardFault) |

### Serial log

The USB-C port also has a serial port ("CAD Macropad log", USB ID 1209:0002) that says what is
being picked, recorded and saved. Commands: `h` help, `s` status, `l` list all macros,
`d` reboot to DFU. Only keys captured for a macro are logged, not what you type on the PC.

### Limits

- The keyboard is read in the USB boot protocol: 6 keys plus modifiers at once, no media keys.
- The macropad cannot be used in the BIOS; it shares one HID interface between keyboard and mouse.
- Macros store key positions, not characters, like the keyboard itself.

### Where macros are stored

In the last two 128 KB sectors of the MCU's flash (0x080C0000 on), which the linker script
keeps free. Flashing a new build does not touch them; a full chip erase does. Saves are appended
to a log with a CRC, so losing power during a save keeps the old macro, and the flash wears
evenly.

### Tests

The logic (programming, playback, keyboard decoding, storage) has no hardware dependencies and is
tested on the PC, including simulated power cuts. Needs a PC compiler such as MinGW gcc:

```powershell
cmake -S tests -B build/tests -G Ninja
cmake --build build/tests
build/tests/macropad_tests.exe
```

In VS Code: *Run Task* > **Run unit tests (on the PC)**.

## Test firmware (`macropad-test 0.1`)

Hardware bring-up firmware: it exercises every block on the board and reports what it
sees on the OLED and on a USB serial port.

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

## Build

Needs STM32CubeCLT (GCC, CMake and Ninja; the toolchain file finds `C:/ST/STM32CubeCLT_*`).

```powershell
git submodule update --init --depth 1
$env:Path = "C:\ST\STM32CubeCLT_1.23.0\CMake\bin;C:\ST\STM32CubeCLT_1.23.0\Ninja\bin;$env:Path"
cmake --preset debug
cmake --build --preset debug
```

Output: `build/debug/macropad.elf` and `macropad_test.elf` (+ `.hex`, `.bin`). Use `release` for an optimised build.

CubeIDE 2.x can open it as a CMake project (*File > Import*), or just build from the command line.

## VS Code

Open the `firmware/` folder itself (*File > Open Folder*) and install the recommended
extensions when asked (C/C++, CMake Tools, Cortex-Debug). Everything uses the CubeCLT
install named in `.vscode/settings.json` (`macropad.clt` and the `cortex-debug.*` paths).

| Action | How |
|---|---|
| Build (Debug) | Ctrl+Shift+B |
| Build (Release), Clean | *Terminal > Run Task* |
| Flash over SWD / USB DFU | *Terminal > Run Task* > **Flash (ST-LINK / SWD)** or **Flash (USB DFU)** (both build first). **Flash test firmware (...)** for the test firmware |
| Unit tests | *Run Task* > **Run unit tests (on the PC)** |
| See connected probes / DFU devices | *Run Task* > **List connected ST-LINKs and DFU devices** |
| Debug | F5 > **Debug (ST-LINK)**: builds, flashes, stops at `main`. Peripheral registers appear under *Cortex Peripherals*. |
| Attach to running firmware | F5 > **Attach (ST-LINK)** (no reflash) |

## Flash

The commands flash the macro firmware; use `macropad_test` instead for the test firmware.

**SWD** (ST-LINK on J1):

```powershell
& "$env:STM32_PRG_PATH\STM32_Programmer_CLI.exe" -c port=SWD -w build/debug/macropad.elf -v -rst
```

**USB DFU** (no debugger): hold **BOOT0**, tap **RESET**, release BOOT0, then:

```powershell
& "$env:STM32_PRG_PATH\STM32_Programmer_CLI.exe" -c port=USB1 -w build/debug/macropad.hex -v -s
```

Once either firmware is running, typing `d` in the serial terminal reboots into DFU
mode without touching BOOT0.

## Test firmware: test procedure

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

## Layout

```
App/Inc, App/Src     macro firmware (app.c = modes and programming, player.c = playback,
                     storage.c + flash_port.c = macros in flash, kbd.c = keyboard decoding,
                     led.c = LED patterns, usb_ports.c + usb_descriptors.c = TinyUSB)
Core/Inc, Core/Src   shared: board.c = clocks/GPIO/IRQs, inputs.c = matrix/encoder/buttons, log.c
                     test firmware: main.c, usb_app.c, usb_descriptors.c, ssd1306.c = OLED
tests/               unit tests for App/, run on the PC
cmake/               GCC toolchain file
lib/                 git submodules, pinned:
                       cmsis-core v5.9.0_20250520, cmsis-device-f4 v2.6.12,
                       stm32f4xx-hal-driver v1.8.6, tinyusb 0.21.0
STM32F405RGTX_FLASH.ld
```

The USB IDs 1209:0001 (test firmware) and 1209:0002 (macro firmware) are pid.codes test IDs, for
private testing only.

## Next

- OLED: status and macro names, with the encoder used for navigation (its default action is in
  `encoder_turn()` and `encoder_press()` in `App/Src/app.c`)
- Profiles/layers, media keys. See [../docs/plan.md](../docs/plan.md).
