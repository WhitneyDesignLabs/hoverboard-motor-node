# Printed parts

| File | Part | Material we used | State |
|---|---|---|---|
| `hb-drum-v3b-r42-bar68.stl` | encoder drum **variant A**, 82 slots, bolts to the hub cover; for cover screws on a **118 mm** circle | black PETG (opaque) | in use: counts 328 per turn, exact up to 16 turns/s, no load |
| `hb-drum-v3b-r42-bar68-bc115.stl` | encoder drum **variant B**: the same drum for cover screws on a **115 mm** circle | black PETG (opaque) | printed; fits a 115 mm motor. **Not yet run on a node** |
| `hb-drum-cone-washer-v1.stl` | cone washer, one under each of the drum's three pads | black PETG | printed. **Not yet confirmed in use** |
| `hb-sensor-holder-v4.stl` | holds the two slotted optical sensors over the drum, on the steel mount | brown PLA+ | in use; PETG recommended, not yet tried |
| `hb-light-shield-v1.stl` | shield over the sensors against outside light ([render](../media/light-shield-v1-a-from-wheel-side-rear.png)) | black PETG | printed, **not fitted or tested** |
| `hb-sled-v1-layout-plate.stl` | layout plate for the electronics of the first wired prototype | black PETG | printed; a layout aid, not a finished part |

The weld jig is in [../mount/](../mount/). The Fusion scripts that make these are in [../cad/](../cad/).

## Which drum: A or B

Hub motors from different hoverboards have their six cover screws on different circles. We have met two: **118 mm**
(variant A) and **115 mm** (variant B). Most of the salvaged motors we have are 115 mm. The two drums are the same
except that the three screw pads sit 1.5 mm further in on variant B.

To tell which a motor needs, measure across two **opposite** cover screws, centre to centre. With six screws on a
circle, opposite screws are a full diameter apart, so that reading is the circle's diameter.

1. Pick two screws straight across the cover from each other: two screws lie between them on each side.
2. Measure centre to centre with calipers. Centring by eye on each screw head's cross is good enough.
3. Check it: two **neighbouring** screws are one radius apart, centre to centre (half the diameter).
4. About 118 mm: variant A. About 115 mm: variant B. Anything else: make a drum for your number (below), and check
   its fit with a 1:1 paper print of the screw holes before printing the drum.

Our 115 mm figure: opposite pair 114.5 mm centre to centre; neighbouring pair 57.6 mm, which gives 115.2 mm. Taken
as 115.0 mm, give or take 0.5. The first variant B print fitted.

## Making a drum for another screw circle

[`../cad/make_drum_v3b_mesh.py`](../cad/make_drum_v3b_mesh.py) builds the v3b drum as an STL for any screw circle,
without Fusion. It needs Python 3 with `numpy`, `manifold3d` and `trimesh`.

```
python make_drum_v3b_mesh.py 115.0 hb-drum-v3b-r42-bar68-bc115.stl
python make_drum_v3b_mesh.py 118.0 out.stl --check hb-drum-v3b-r42-bar68.stl
```

The first number is the screw circle in mm, the second the file to write. The script prints the drum's size, volume
and slot sizes. `--check` compares the result with another STL. Made at 118 mm and checked against the Fusion-made
variant A: volume 7788 against 7782 mm³, outline within 0.05 mm. Variant B in this folder was made with it. It makes
no cone washers. [`../cad/fusion_drum_v2.py`](../cad/fusion_drum_v2.py) stays the source of the design (set
`SCREW_CIRCLE_D` there); the mesh script follows it.

## Cone washers

When the three drum screws are tightened, the drum's pads pucker down into the cover's own countersinks, which sit
empty under the pads. A cone washer fills each one.

- 7.8 mm across the big end, 4.4 mm hole, 1.3 mm tall, 90° cone.
- Three per drum. Print with the big face on the bed. Fit it the other way up: **cone down into the cover's
  countersink**, under each pad; then the pad; then the screw.
- The numbers are a first try, the same as in `fusion_drum_v2.py`. The cover's countersink has not been measured.
  Printed; that they stop the puckering is not yet confirmed.

## Print settings

As recorded in our slicer files, 0.4 mm nozzle, no supports, no brim:

| Part | Layer | Walls | Top / bottom layers | Infill | Nozzle / bed | Filament |
|---|---|---|---|---|---|---|
| drum v3b, variant A | 0.2 mm (first 0.2) | 4 | 4 / 4 | 15 % | PETG 228-235 °C / 80 °C, retraction 0.4 mm | 9.4 g |
| drum v3b, variant B | 0.2 mm (first 0.2) | 4 | 4 / 4 | 15 % | PETG 230 °C / 75 °C, retraction 2.5 mm | 9.3 g, about 1 h 24 min |
| cone washers, 8 at once | 0.2 mm | 4 | 4 / 4 | 100 % | PETG 230 °C / 75 °C | 0.3 g for 8, about 3.5 min |
| sensor holder v4 | 0.2 mm | 4 | 4 / 4 | 40 % | PLA+ 220 °C / 65 °C | 5.6 g |
| light shield v1 | 0.2 mm | 4 | 4 / 4 | 15 % | PETG 228 °C / 80 °C | 2.7 g |
| layout plate | 0.2 mm | 4 | 4 / 4 | 30 % | PETG 235 °C / 80 °C | 29.7 g |

The two drums were printed on two different FDM printers, which is why their settings differ. Times are the
slicer's estimates.

**The drum must be opaque to infrared.** Translucent PETG and thin brown PLA+ let the sensors' beam through; black
PETG works. Test your filament with the slot strip first (`cad/fusion_slot_strip.py`), see
[../docs/design-notes.md](../docs/design-notes.md).

**Stringing.** PETG leaves strings across the drum's 1 mm slots, and a string left in a slot can upset the count.
- Print one drum at a time, so the nozzle does not travel between parts.
- Use the lowest PETG temperature your printer prints well. Our first variant A drum, at 235 °C, strung; the reprint
  at 228 °C counts 328. Variant B at 230 °C (the lowest that printer's PETG profile allowed) strung between the slots.
- Clear strings gently with a small screwdriver, slot by slot. It is slow. A bar broke while we cleaned one drum:
  that drum counts 320 per turn, not 328.
- Better retraction and travel settings should help. We have not tuned them yet. Try a change on a short slotted
  test piece before printing a batch of drums.
