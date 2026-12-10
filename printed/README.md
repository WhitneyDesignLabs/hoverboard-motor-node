# Printed parts

| File | Part | Material we used | State |
|---|---|---|---|
| `hb-drum-v3b-r42-bar68.stl` | encoder drum, 82 slots, bolts to the hub cover | black PETG (opaque) | in use: counts exactly to 14.88 turns/s, no load |
| `hb-sensor-holder-v4.stl` | holds the two slotted optical sensors over the drum, on the steel mount | brown PLA+ | in use; PETG recommended, not yet tried |
| `hb-light-shield-v1.stl` | shield over the sensors against outside light ([render](../media/light-shield-v1-a-from-wheel-side-rear.png)) | black PETG | printed, **not fitted or tested** |
| `hb-sled-v1-layout-plate.stl` | layout plate for the electronics of the first wired prototype | black PETG | printed; a layout aid, not a finished part |

The weld jig is in [../mount/](../mount/). The Fusion scripts that make these are in [../cad/](../cad/).

## Print settings
As recorded in our slicer files, 0.4 mm nozzle, no supports, no brim:

| Part | Layer | Walls | Top / bottom layers | Infill | Nozzle / bed | Filament |
|---|---|---|---|---|---|---|
| drum v3b | 0.2 mm (first 0.2) | 4 | 4 / 4 | 15 % | PETG 228-235 °C / 80 °C | 9.4 g |
| sensor holder v4 | 0.2 mm | 4 | 4 / 4 | 40 % | PLA+ 220 °C / 65 °C | 5.6 g |
| light shield v1 | 0.2 mm | 4 | 4 / 4 | 15 % | PETG 228 °C / 80 °C | 2.7 g |
| layout plate | 0.2 mm | 4 | 4 / 4 | 30 % | PETG 235 °C / 80 °C | 29.7 g |

**The drum must be opaque to infrared.** Translucent PETG and thin brown PLA+ let the sensors' beam through; black
PETG works. Test your filament with the slot strip first (`cad/fusion_slot_strip.py`), see
[../docs/design-notes.md](../docs/design-notes.md).
