# hoverboard-motor-node

Turn a salvaged hoverboard hub motor into a closed-loop, bolt-on wheel unit. A printed encoder drum on the hub is
read by two optical sensors. An ESP32-S3 on a small open PCB drives a RioRand ZS-X11H controller, and a welded steel
mount holds it all together. Parts cost about $40 a wheel. The node takes speed commands over USB serial, from a
potentiometer and switches, or from a FlySky iBUS receiver, and has a Wi-Fi setup page served by the node itself. In
radio mode a transmitter switch can hand speed control to a computer on USB while the radio keeps its stops.

![The prototype: printed encoder drum v3b on the hub, the two sensors in their holder on the steel mount, the breadboard node behind](media/photo-drum-v3b-on-wheel.jpg)

*The prototype on the bench: printed drum on the hub, sensors in their holder on the welded mount, breadboard node behind.*

## Status: read this first

This is a working prototype, not a finished product. As of 2026-12-20:

- **Firmware v2.12b (build v2.12b-t91) runs on one real wheel**: the breadboard node driving one hub motor, clamped on
  a bench mount with the wheel off the ground, on a 36 V-class pack. It has been driven over USB, from the setup page
  and from a FlySky transmitter with an FS-A8S receiver. This is the phase-1 firmware: radio and USB.
- **Two motors have run on a node**, one at a time: the first prototype motor (firmware v1.6, 38.5 V and 53 V, up to
  2026-12-07) and a second, faster-wound motor (from 2026-12-14; firmware v2 from 2026-12-15). Only the second has
  run above 3 turns/s in closed loop, unlocked, to 16 turns/s on a free wheel.
- **Four more boards are flashed** with v2.12b for a four-wheel skid-steer robot. They have been checked on USB only.
  The robot is not built and has not been driven.
- **No node PCB has been assembled.** Every run so far used the breadboard. v1D boards exist; none has been built,
  powered or test-fitted. v1E fixes a known v1D fault and is the one to order. It has not been made.
- **Nothing has driven a wheel on the ground or under a real load.** No torque, current or power figure exists. Load
  shows only as extra duty and as temperature. Nothing on the node measures current or heat.
- **"Measure this motor" has been tried on one motor only.** Pot mode has never been tried with a real pot.
- **The light shield is untested.** It has been designed and printed, not fitted.
- **The look-alike sensor pack is unmeasured.** Only one brand of slotted optical sensor has been tested.
- **CAN and joining a lab Wi-Fi network are not built.** They are planned as later releases.

Details: [docs/test-results.md](docs/test-results.md) and [docs/known-issues.md](docs/known-issues.md).

## Safety

- **Packs are 36 V to 54 V**, enough to hurt you and to burn wiring. A hub motor on 53 V ran at 14.88 turns per
  second with no load. With the speed unlock on, the second motor ran 16 turns/s (about 8.6 m/s at the tread) on a
  36 V-class pack. The unlock is off by default.
- **A loose ground made the wheel start by itself, four times**, with the firmware at duty 0. The speed signal
  floats up when the buffer chip loses its ground. A soldered board makes a loose wire less likely but does not
  remove the failure, and a fail-safe for it is not done yet. Use a short, solid ground between the node and the
  controller. See [docs/known-issues.md](docs/known-issues.md).
- **A lost radio is not an instant stop.** With the FS-A8S receiver the wheel runs on for about 0.7 s after the
  transmitter dies: about 0.6 m at 1 turn/s, about 7 m at 16 turns/s on a free wheel. The FS-iA6B never reports a
  lost transmitter: do not use it for a robot. See [docs/radio.md](docs/radio.md).
- **The controller's brake is all or nothing**, and its heat goes into the motor and the 15 A controller with nothing
  measuring it. A parked machine on a slope will creep: there is no position hold.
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

On the breadboard node, one real wheel off the ground, with no load:

- counts every edge of the drum exactly: up to 4882 counts/s (14.88 turns/s) on 53 V (firmware v1.6, first motor),
  and 0 counts lost at every step up to 16 turns/s (firmware v2.11b, second motor);
- holds a set speed in closed loop both ways: up to 3 turns/s on the first motor; on the second, unlocked, at 3, 8
  and 16 turns/s within 0.6 % to 1.6 % by position (firmware v2.12);
- drives from a FlySky transmitter (FS-i6X with an FS-A8S receiver): safe start, steering, three speed ranges;
  enable off cuts the drive in 2 ms; a dead transmitter cuts it about 0.7 s after the transmitter dies;
- drives from the setup page in a browser, with a 500 ms dead-man (wheel still within 0.7 s of the link dying);
- hands speed control to a computer on USB from a transmitter switch, while the enable switch, the range switch and a
  lost radio still govern it (simulated wheel with the real transmitter and receiver);
- measures its own motor and proposes gains ("measure this motor", 11.5 s on the second motor);
- brakes to a stop from 16 turns/s in 0.39 to 0.51 s with `brake_stop_above` on (1.46 to 1.68 s on the slow-down
  ramp alone);
- stops itself when a USB command stops arriving (1 s) or when the loop sees a runaway; a stall guard is built but
  has not met a real stall on the battery.

![The bench prototype: wheel on its mount, the breadboard node and the RioRand controller](media/photo-bench-prototype.jpg)

Firmware v2.12b also has: one settings file with a page to edit it; a setup network with the public default
password `hovernode` (BOOT held 3 s starts setup mode, held 10 s restores the password); factory settings; a speed
unlock, off by default; ramps set as seconds to and from top speed; a status line and a radio channel line for a
controlling computer, described in [docs/node-interface.md](docs/node-interface.md).

## Documents

| | |
|---|---|
| [docs/build-guide.md](docs/build-guide.md) | how to build one, step by step; steps we have not done are marked "not yet done by us" |
| [docs/bom.md](docs/bom.md) | parts and prices |
| [docs/wiring.md](docs/wiring.md) | pins, connectors, power, assembly rules for the board |
| [docs/firmware.md](docs/firmware.md) | modes, commands, settings, setup page, building and flashing |
| [docs/radio.md](docs/radio.md) | the FlySky receiver to use, its wiring and binding, transmitter switches, lost-signal behaviour |
| [docs/node-interface.md](docs/node-interface.md) | the node's interface for anyone writing a controller: commands, status lines, stop codes, safety rules |
| [docs/test-results.md](docs/test-results.md) | what we measured and how; simulated-wheel figures are marked |
| [docs/known-issues.md](docs/known-issues.md) | open problems |
| [docs/design-notes.md](docs/design-notes.md) | why it is built this way, and what we tried first |

## Repository layout

| Folder | |
|---|---|
| [pcb/](pcb/) | node board source (tscircuit), Gerbers, KiCad file, check scripts. **v1E is the one to order.** v1D (ordered) in `pcb/v1D-ordered/` |
| [firmware/](firmware/) | `node-fw-v2/` (current), `baseline-v1.6/` (the firmware the prototype ran) |
| [printed/](printed/) | STL files: drum hub v3b in two variants by cover-screw circle (118 mm and 115 mm) and its cone washer, sensor holder v4, light shield v1, mount layout plate; print settings |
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
