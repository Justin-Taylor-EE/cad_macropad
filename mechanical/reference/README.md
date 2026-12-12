# Mechanical reference: populated PCB

Reference model of the assembled macropad PCB, for designing the case and plate.

| File | What it is |
|---|---|
| `cad_macropad_pcba_reference.sc` | SolidCraft design (open in SolidCraft) |
| `cad_macropad_pcba_reference.step` | Same model as STEP, for any CAD tool |
| `cad_macropad_pcba_iso.png`, `cad_macropad_pcba_detail.png` | Previews |

## Coordinates

- Origin at the board's bottom-left corner (KiCad X 46, Y 176), +Y towards the top edge (the USB-C side).
- Board outline 100 x 97 mm. Bottom face at Z = 0, top face at Z = 1.51 mm.
- KiCad position (x, y) maps to model (x - 46, 176 - y).

## Where the geometry comes from

From KiCad's own 3D models (`kicad-cli pcb export step --no-dnp --subst-models --user-origin 46x176mm`):
board with holes, STM32, USB-A (J3), tactile buttons, hot-swap sockets and diodes (underside), and the small parts.
J1 (programming header) is DNP and left out.

Modelled in SolidCraft (no model in the KiCad library). Heights are above the board top (Z 1.51).

### SW19: Alps EC11E18244A5 encoder (Alps catalogue, EC11E drawing No. 3)

| Feature | Size |
|---|---|
| Frame | 12 x 11.7 mm, 4.5 mm tall |
| Bushing | 7 mm long, top at 11.5 mm (diameter 7 mm is not on the drawing: estimate) |
| Shaft | diameter 6, tip at **24.5 mm** (20 mm above the frame), C1 tip chamfer |
| D-flat | 4.5 mm across flats over the top 10 mm (flat faces +X; real orientation set by the detent) |
| Mounting tabs | 12.5 mm apart, 3.5 mm below the seating plane |
| Pins | A, C, B at 2.5 mm pitch, 7.5 mm from the shaft; switch D, E 5 mm apart, 7 mm the other side; 3.5 mm long |
| Push switch travel | 1.5 mm (not modelled as motion) |

### J2: HRO TYPE-C-31-M-12 USB-C (HRO drawing via LCSC, KiCad footprint)

| Feature | Size |
|---|---|
| Shell | obround 8.94 x 3.26 mm (R 1.63 ends), 7.35 mm deep, front flush with the board edge |
| Opening | 8.34 x 2.56 mm obround, 6.6 mm deep |
| Tongue | 0.70 mm thick, 6.6 mm wide (width estimated) |
| Shell legs | 4, at x +/-4.32 from centre, through the board (footprint slot positions) |

### SW1-SW16: MX switches (KiCad hot-swap footprint + standard MX dimensions)

The official Cherry drawing could not be downloaded; sizes are the standard published MX values.

| Feature | Size |
|---|---|
| Pitch | 19.05 mm, centres on the socket footprints |
| Bottom housing | 14 x 14 mm, from the board to the plate top at 5.0 mm (plate 1.5 mm: 3.5 to 5.0) |
| Top housing | 15.6 x 15.6 mm skirt (1 mm), tapering to 11 x 11 mm, top 6.6 mm above the plate |
| Stem | 7.2 x 5.6 mm slider, cross 4.1 mm (arms 1.17 / 1.31), top 11.6 mm above the plate |
| Below housing | centre post diameter 3.9 and PCB pegs diameter 1.7 at x +/-5.08 (3.0 mm long); contact pins diameter 1.5 at (-3.81, +2.54) and (+2.54, +5.08), 3.3 mm long |

### J4: 0.91" 128x32 SSD1306 OLED module (project footprint + typical panel)

| Feature | Size |
|---|---|
| Header | 1x4, 2.54 mm pitch, 2.5 mm plastic; pins 0.64 mm square. Pin order top to bottom (+Y to -Y): SDA, SCL, VCC, GND (pin 1, square pad, at Y 80.92) |
| Module PCB | 38 x 12 x 1.2 mm on the header (thickness estimated) |
| Glass | 30 x 11.5 x 1.2 mm (typical UG-2832 panel), top at 4.9 mm |
| Active area | 22.38 x 5.58 mm (shown as a thin blue body; position estimated) |

Not modelled: keycaps, encoder knob, USB cables and plugs, LED windows and plate clips on the switches.

## Board changes not shown in the model

Copper (tracks, GND pours) is not part of the KiCad 3D export and has no mechanical effect.
Rotating C11/C12 by 180 degrees (pre-route setup) leaves their 0603 bodies identical.
