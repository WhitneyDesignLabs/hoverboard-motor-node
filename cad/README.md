# CAD scripts (Fusion 360)

These are Fusion 360 Python scripts. **They need Autodesk Fusion 360** (Utilities > Add-Ins > Scripts and Add-Ins,
then add the script and run it). Each one builds its part from the numbers at the top of the file in a new design,
and most export an STL to `~/hoverboard-motor-node-out` (change `OUT` at the top). Change the numbers to fit your
motor (see step 0 of [../docs/build-guide.md](../docs/build-guide.md)).

| Script | Makes |
|---|---|
| `fusion_drum_v2.py` | the encoder drum that bolts to the hub cover (see "Drum v3b" below) |
| `fusion_sensor_holder_v3.py` | the sensor holder; with the numbers in the file it makes **holder v4**, the one in use |
| `fusion_light_shield_v1.py` | the light shield over the sensors (untested) |
| `fusion_mount_v2p1.py` | steel mount v2.1: flat parts for plasma cutting, 3.2 mm mild steel, tab and slot |
| `fusion_plasma_cam.py` | helper used by the mount script: Fusion Manufacture setup and toolpaths for the plasma table |
| `fusion_weld_jig_v1.py` | printed weld jig for mount v2.1 (a block and a pin that stand in for the axle) |
| `fusion_sled_v1.py` | electronics layout plate for the first wired prototype |
| `fusion_slot_strip.py` | slot-pitch test strip: checks whether your sensors read through a printed wall |
| `make_drum_v3b_mesh.py` | **not Fusion:** plain Python (numpy, manifold3d, trimesh). Drum v3b for any cover-screw circle: variant A (118 mm) and variant B (115 mm). See [../printed/README.md](../printed/README.md) |

## Drum v3b
The drum in use, `printed/hb-drum-v3b-r42-bar68.stl`, is `fusion_drum_v2.py` with four changes: `NAME =
"hb-drum-v3b-r42-bar68"`, `SKIRT_RI = 41.55`, `RING_OUT_R = 49.0`, `BAR_SHARE = 0.68`, and `WASHERS = 0` (no cone
washers). That gives 82 slots on a 42.3 mm ring radius: bars 2.20 mm, slots 1.04 mm, 328 counts per turn.

## Notes
- The comments in the scripts are our design notes from the time and mention earlier versions and files that are
  not in this repository.
- The plasma post-processor and the tool library named in `fusion_plasma_cam.py` are for our own plasma table; use
  your own.
