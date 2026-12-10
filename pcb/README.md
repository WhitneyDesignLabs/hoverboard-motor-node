# Node board (PCB)

The node board carries the ESP32-S3 SuperMini, an SN74AHCT125N buffer, DIP-14 (AHCT or HCT only: it lifts the 3.3 V signals to the 5 V inputs of the RioRand
ZS-X11H), the sensor and power connectors, and bolts on top of the RioRand on its own four M3 holes. Outline 44.9 x
62.9 mm, 2 layers, 1.6 mm, through-hole parts.

| Revision | State | Files |
|---|---|---|
| **v1E** | **the one to order.** Designed, built from source and checked (below). Not yet manufactured. | `node-board-v1E.circuit.tsx` (source), `node-board-v1E-gerbers.zip` (fab files), `node-board-v1E.kicad_pcb`, `node-board-v1E-pcb.png` |
| v1D | ordered in December 2026, not yet assembled. Has a known fault: a bottom-layer 5 V track 0.16 mm from the board edge (fixed in v1E). | `v1D-ordered/` |

v1E = v1D with a 0.25 mm keep-out along every edge on both layers, re-routed; same parts in the same places.
See [../docs/known-issues.md](../docs/known-issues.md) before ordering or assembling either.

![v1E](node-board-v1E-pcb.png)

## Ordering
Upload `node-board-v1E-gerbers.zip` to any board house: 2 layers, 1.6 mm FR-4, 44.9 x 62.9 mm, HASL, defaults otherwise.
The zip holds copper, mask, silkscreen, paste, outline, fab layers and one Excellon drill file (`drill-L1-L2.drl`),
plus `bom.csv` and `pick_and_place.csv` written by the tool. One board house's automatic reader did not detect the
board size or show a preview from these files of an earlier revision; check the size and the preview before paying.

## Build from source
The board is described in code with [tscircuit](https://tscircuit.com) (open source): the netlist, the parts and
their positions are in `node-board-v1E.circuit.tsx`; tscircuit routes it and writes the files. Needs Node.js 20 or
later.

    cd pcb/build
    npm ci
    npm run build          # -> out/circuit.json, out/*.gbr, out/drill-L1-L2.drl, out/board.kicad_pcb

With the versions pinned in `build/package-lock.json`, the build gives the same copper, mask, silkscreen, outline and
drill files as `node-board-v1E-gerbers.zip`, line for line, apart from the date and tool-version header lines.

## Checks
Python 3.8 or later, `pip install -r requirements.txt`.

| Script | What it checks | v1E |
|---|---|---|
| `verify_node_board_v3.py build/out/circuit.json node-board-v1E.circuit.tsx` | the routed board joins exactly the pins of each net in the source, nothing else; smallest gaps | PASS: 24 nets, 103 pins; gaps 0.252 mm trace-trace, 0.253 mm trace-pad |
| `gerber_verify_v2.py node-board-v1E-gerbers.zip build/out/circuit.json node-board-v1E.circuit.tsx` | the FAB FILES themselves: rasterises both copper layers, joins them at drilled holes, compares with the netlist | PASS: smallest copper gap 0.213 mm (limit 0.18) |
| `edge_check.py node-board-v1E-gerbers.zip 44.9 62.9` | copper to board edge, limit 0.30 mm | PASS: 0.350 mm |

(On v1D, `edge_check.py` FAILS at 0.160 mm; that is the known fault.)

The comment lines at the top of the `.circuit.tsx` files were edited for this repository; the code is unchanged.
