# hoverboard-motor-node

Turn a salvaged hoverboard hub motor into a closed-loop, bolt-on wheel unit. A printed encoder drum on the hub is
read by two optical sensors. An ESP32-S3 on a small open PCB drives a RioRand ZS-X11H controller, and a welded steel
mount holds it all together. Parts cost about $40 a wheel. The node takes speed commands over USB serial, from a
potentiometer and switches, or from a FlySky iBUS receiver, and has a Wi-Fi setup page served by the node itself.

![The prototype: printed encoder drum v3b on the hub, the two sensors in their holder on the steel mount, the breadboard node behind](media/photo-drum-v3b-on-wheel.jpg)

*The prototype on the bench: printed drum on the hub, sensors in their holder on the welded mount, breadboard node behind.*

## Status: read this first

This is a working prototype, not a finished product.

- **One prototype has run**, with the node circuit on a solderless breadboard, at 38.5 V and 53 V. The 53 V runs
  used firmware v1.6; the 38.5 V runs used earlier versions of it.
- **PCB v1D was ordered and has not been assembled.** v1E fixes a known v1D fault and is the one to order. Neither
  has been built.
- **Firmware v2 has been proven only against a simulated wheel** on a bare ESP32-S3 board. It has never turned a
  real motor. In serial mode it answers like v1.6, command for command.
- **The light shield is untested.** It has been designed and printed, not fitted.
- **The look-alike sensor pack is unmeasured.** Only one brand of slotted optical sensor has been tested.
- **No torque, current or power figures exist.** Load shows only as extra duty and as temperature.
- **Closed-loop speed is limited to 3 turns/s** in the firmware. Faster speeds have been run open loop only.

Details: [docs/test-results.md](docs/test-results.md) and [docs/known-issues.md](docs/known-issues.md).

## Safety

- **Packs are 36 V to 54 V**, enough to hurt you and to burn wiring. A hub motor on 53 V ran at 14.88 turns per
  second with no load.
- **A loose ground made the wheel start by itself, three times**, with the firmware at duty 0. The speed signal
  floats up when the buffer chip loses its ground. A soldered board makes a loose wire less likely but does not
  remove the failure, and a fail-safe for it is not done yet. Use a short, solid ground between the node and the
  controller. See [docs/known-issues.md](docs/known-issues.md).
- **Fit a fuse** in the battery positive lead.
- **Keep the wheel off the ground for the first runs**, with the mount clamped, and keep the battery plug within
  reach: pulling it is the stop.
- **Set the 5 V buck to 5.0 V before connecting it** to anything. It is fed from the pack.
- **The RioRand locks itself off after a stall.** With the wheel held at 3 % to 8 % duty it latched off within 2 to
  8 s, and only duty 0 cleared it. The firmware works around this, but a wheel that stops on its own may be in this
  state, not off. Treat a stopped wheel as live.
- Measure the speed output at duty 0 (`meas`) before every battery connection. See
  [docs/build-guide.md](docs/build-guide.md).

## What a node is

One node = one wheel:

- a hoverboard hub motor (6.5 in, salvaged),
- a printed drum on the hub with 82 slots, read by two slotted optical sensors: 328 counts per turn,
- a welded steel mount that clamps the axle and carries the sensor holder,
- a RioRand ZS-X11H brushless controller,
- the node board: an ESP32-S3 SuperMini and an SN74AHCT125N buffer that lifts the speed, direction and brake
  signals to 5 V,
- a 5 V buck from the pack for the node board.

![The node as drawn: wheel, encoder drum, sensors in their holder, steel mount (render)](media/node-assembly-2026-12-01_iso-whole.png)

## Cost

About **$37 to $43 a wheel** in parts at December 2026 US prices, RioRand and PCB included. Motor and battery are not
included (the motor is salvaged). For comparison: about $115 for a commercial hub servo and driver, December 2026.
Breakdown: [docs/bom.md](docs/bom.md).

## What you need to own

A 3D printer (0.4 mm nozzle, PETG), a way to cut 3.26 mm steel plate (we used a CNC plasma table) and a welder, a
soldering iron, a multimeter, a PC with the Arduino tools, and a 36 V to 54 V battery pack with a fuse. Fusion 360
only if you want to change the printed or cut parts.

## What it does today

On the breadboard prototype with firmware v1.6 (real wheel):

- counts every edge of the drum exactly, up to 4882 counts/s (14.88 turns/s) with no load on 53 V;
- holds a set speed in closed loop up to 3 turns/s, both ways, and runs open loop above that;
- stops with the controller's brake, and stops itself when the wheel stalls or a command stops arriving.

![The bench prototype: wheel on its mount, the breadboard node and the RioRand controller](media/photo-bench-prototype.jpg)

In firmware v2 (simulated wheel only): one settings file with a page to edit it; serial, potentiometer and FlySky
iBUS control with safe start and failsafe; a speed-range switch on iBUS; a bench drive panel on the setup page with
a 500 ms dead-man.

## Documents

| | |
|---|---|
| [docs/build-guide.md](docs/build-guide.md) | how to build one, step by step; steps we have not done are marked "not yet done by us" |
| [docs/bom.md](docs/bom.md) | parts and prices |
| [docs/wiring.md](docs/wiring.md) | pins, connectors, power, assembly rules for the board |
| [docs/firmware.md](docs/firmware.md) | modes, commands, settings, setup page, building and flashing |
| [docs/test-results.md](docs/test-results.md) | what we measured and how; simulated-wheel figures are marked |
| [docs/known-issues.md](docs/known-issues.md) | open problems |
| [docs/design-notes.md](docs/design-notes.md) | why it is built this way, and what we tried first |

## Repository layout

| Folder | |
|---|---|
| [pcb/](pcb/) | node board source (tscircuit), Gerbers, KiCad file, check scripts. **v1E is the one to order.** v1D (ordered) in `pcb/v1D-ordered/` |
| [firmware/](firmware/) | `node-fw-v2/` (current), `baseline-v1.6/` (the firmware the prototype ran) |
| [printed/](printed/) | STL files: drum hub v3b, sensor holder v4, light shield v1, mount layout plate; print settings |
| [mount/](mount/) | mount v2.1 plasma-cut program and its check, weld jig |
| [cad/](cad/) | Fusion 360 scripts that make the printed and cut parts |
| [media/](media/) | renders and setup-page screenshots |

## Licence

| What | Licence |
|---|---|
| Firmware and scripts | [MIT](LICENSE) |
| Hardware: PCB, printed and cut parts, CAD | [CERN-OHL-P-2.0](LICENSES/CERN-OHL-P-2.0.txt) (CERN Open Hardware Licence v2, Permissive) |
| Documents and pictures | [CC BY 4.0](LICENSES/CC-BY-4.0.txt) |

Which folder falls under which, and the third-party note: [LICENSES.md](LICENSES.md).
