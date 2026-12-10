# Steel mount v2.1

Five flat parts plasma cut from 3.26 mm mild steel (base, inner ear, outer ear, clamp plate, pressure bar), tab and
slot, welded. The mount clamps the motor axle and carries the sensor holder and the electronics.

| File | What it is |
|---|---|
| `hb-mount-v2p1_3p26mm-steel.nc` | the cutting program for one set of five parts, as posted for our table (FireControl, metric; kerf 0.95 mm taken off) |
| `hb-mount-v2p1_3p26mm-steel.expected.json` | what each cut should be, written when the parts were drawn |
| `check_nc.py` | reads the `.nc` back and compares every cut with the `.expected.json` beside it: `python3 check_nc.py hb-mount-v2p1_3p26mm-steel.nc` |
| `plot_nc.py` | draws the torch path from a `.nc` file to a PNG (needs matplotlib): `python3 plot_nc.py <file.nc> <out.png>` |
| `hb-weld-jig-v1.stl` | printed weld jig (block and pin) that holds the ears square and their axle holes in line while tacking |

Pictures: [flat parts](../media/mount-v2p1-flat.png), [torch path](../media/mount-v2p1-torch-path.png),
[assembled](../media/mount-v2p1-assembled-steel-only.png).

**Not included: a DXF or SVG of the flat pattern.** We cut from the Fusion design directly and never exported one.
To get one, run [../cad/fusion_mount_v2p1.py](../cad/fusion_mount_v2p1.py) in Fusion 360 and export the flat sketch
from there.

## Cutting, bending, welding
There are no bends: every part is flat and the tabs locate them. Settings, kerf rules and the welding order are in
[../docs/build-guide.md](../docs/build-guide.md). In short:
- 40 A, 1800 mm/min on our table; the program fits only a table, plate and kerf like ours. Cut a fit coupon first.
- Assemble on the weld jig, tack, take the jig out before the steel heats the PETG, then weld fully.
- **The set also goes together as its mirror image.** Compare with the assembled picture before tacking.
- Mount v2 was tested on the wheel; v2.1 has been cut and one welded, and its fit on the wheel has not been
  reported yet. No load test has been done on either.
