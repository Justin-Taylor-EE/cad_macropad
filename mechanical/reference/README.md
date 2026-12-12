# Mechanical reference: populated PCB

Reference model of the assembled macropad PCB, for designing the case and plate.

| File | What it is |
|---|---|
| `cad_macropad_pcba_reference.sc` | SolidCraft design (open in SolidCraft) |
| `cad_macropad_pcba_reference.step` | Same model as STEP, for any CAD tool |
| `cad_macropad_pcba_iso.png` | Preview |

## Coordinates

- Origin at the board's bottom-left corner (KiCad X 46, Y 176), +Y towards the top edge (the USB-C side).
- Board outline 100 x 97 mm. Bottom face at Z = 0, top face at Z = 1.51 mm.
- KiCad position (x, y) maps to model (x - 46, 176 - y).

## Where the geometry comes from

From KiCad's own 3D models (exported with `kicad-cli pcb export step --no-dnp --subst-models --user-origin 46x176mm`):
board with holes, STM32, USB-A (J3), tactile buttons, hot-swap sockets and diodes (underside), and the small parts.
J1 (programming header) is DNP and left out.

Simplified envelopes added in SolidCraft (no model in the KiCad library):

| Part | Envelope (Z from board top, 1.51 mm) |
|---|---|
| MX switches SW1-SW16, 19.05 mm pitch | 14 x 14 lower housing to plate top (5.0 mm), 15.6 x 15.6 upper housing to 11.6 mm, 5.5 mm stem to 16.6 mm |
| J2 USB-C (HRO TYPE-C-31-M-12) | 9.04 x 7.4 x 3.26 mm, front face 0.05 mm past the top edge |
| SW19 EC11 encoder (H20) | 12.12 x 11.72 x 6.5 mm housing, M7 bushing to 11.5 mm, 6 mm shaft to 20 mm |
| J4 0.91" OLED module | 2.5 mm header, 38.1 x 12.1 x 1.2 mm module PCB, 30 x 11.5 x 1.4 mm glass (top at 5.1 mm) |

Not modelled: keycaps, encoder knob, USB cables and plugs.
The MX switch plate sits with its top face at Z = 6.51 mm (1.5 mm plate: 5.01 to 6.51).
