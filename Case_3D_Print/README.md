# 3D-printed case for the NodeMCU v3 (wol-remote)

A three-part case for the LoLin-style NodeMCU v3. It works with
the v1.0 firmware as is, with no wiring: a printed plunger in the lid presses
the board's own **FLASH** button.

![Rendered case](case-render.png)

## Files

| File | Contents |
|---|---|
| `nodemcu-v3-case-to-print.3mf` | Print-ready plate: **Tray**, **Lid**, **FLASH button** (plunger), with per-part slicer settings |
| `nodemcu-v3-case-whole-design.3mf` | The assembled design, including a NodeMCU v3 board model, to check fit (don't print this one) |
| `case-exploded-view.png` | Exploded view: tray, board, lid and plunger |
| `case-render.png` | Rendered view of the finished case |

![Exploded view](case-exploded-view.png)

## Parts

| Part | Notes |
|---|---|
| **Tray** | Holds the board. Has an opening at one end for the micro-USB plug |
| **Lid** | Ventilation slots and a "FLASH" label above the button hole |
| **FLASH button** | Plunger that goes through the lid onto the board's FLASH button (GPIO0). Printed at 0.12 mm layers for a smooth fit |

## Printing

- Open `nodemcu-v3-case-to-print.3mf` in PrusaSlicer, OrcaSlicer, Bambu Studio
  or Cura. The per-part settings (3 walls, infill, a finer layer height for
  the plunger) load with it.
- PLA or PETG both work. A contrasting colour for the plunger looks good (the
  render uses orange on cream).
- No supports should be needed. Check the preview in your slicer.

## Assembly

1. Flash the firmware **before** closing the case. Flashing again later works
   over Wi-Fi (OTA) or through the USB opening.
2. Put the board in the tray with the micro-USB socket at the tray's opening.
3. Put the plunger into the lid's hole from the inside, then press the lid on.
4. Check that the plunger moves freely and clicks the FLASH button. A single
   click on a running remote should show its acknowledgement blink.

## Notes

- **The RST button is covered.** To restart the remote, hold the plunger for
  10 s (a firmware gesture) or unplug the USB cable.
- **Don't hold the plunger while plugging in USB.** GPIO0 held low at power-up
  starts the bootloader, not the firmware. Unplug and plug in again to recover.
- **LED visibility:** the status LED is the blue LED on the ESP-12 module
  inside the case. How well it shows depends on the filament colour and the
  vent slots. Thin or translucent filament makes it easier to see. Phase 2 of
  the [roadmap](../docs/ROADMAP.md) adds external LEDs and a panel button.
- Board dimensions vary slightly between v3 clones (about ±1 mm). Check the
  fit with `nodemcu-v3-case-whole-design.3mf` and your own board.
