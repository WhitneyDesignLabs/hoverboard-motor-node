# Bill of materials: one wheel node

One node = one salvaged hoverboard hub motor with a printed encoder drum, two optical sensors in a printed holder,
a welded steel mount, a RioRand ZS-X11H motor controller and our node board with an ESP32-S3 SuperMini.

**Prices are rough.** They are US prices seen or paid in November and December 2026, and they will drift. Most small
parts were bought as one batch for 8 nodes, so many single-part prices were never recorded. Those rows say so. The
batch and per-wheel totals are at the end.

**Status matters.** Several parts are bought but not yet fitted or tested by us. The Status column says which.

See [wiring.md](wiring.md) for where each part connects and [build-guide.md](build-guide.md) for the order of work.

## On the node board

The board is node board v1E. We ordered v1D, which has the same parts in the same places (see
[wiring.md](wiring.md#assembly-rules-for-v1d-and-v1e)).

| Qty | Ref | Part | What to buy | Rough price | Status |
|---|---|---|---|---|---|
| 1 | - | Node board PCB | Gerbers in [../pcb/](../pcb/). 44.9 x 62.9 mm, 2 layers, 1.6 mm. Order v1E, not v1D. | 20 boards of v1D cost $23.55 delivered, tax included (December 2026): about $1.20 each | v1D boards ordered. No board assembled yet. v1E not ordered. |
| 1 | ESPL, ESPR | ESP32-S3 SuperMini | Bare module, 18.0 x 24.0 mm (25.3 mm with the USB socket), castellated edges, header pins not soldered. Ours have 4 MB flash and 2 MB PSRAM in the chip. | not recorded | Two of these ran our tests (on a breadboard and bare). None soldered to a PCB yet. |
| 1 | U1 | SN74AHCT125N buffer | DIP-14, through-hole. Must be AHCT or HCT. Not HC, not LVC. DigiKey 296-4655-5-ND is a sure source. | not recorded | Proven on the breadboard. |
| 1 | U1 | DIP-14 socket | 7.62 mm (0.3 in) row spacing | not recorded | |
| 1 | C1 | Ceramic capacitor 100 nF | Leaded, 50 V, marked 104. Lead spacing 5.08 mm. No polarity. | not recorded | Proven on the breadboard. |
| 2 | D1, D2 | Schottky diode 1N5819 | Axial, DO-41. 1N5817 or 1N5818 also fit. Not 1N400x: too much voltage drop. | not recorded | Not yet fitted. D1 is an open question: see [wiring.md](wiring.md#5-v-supply-diodes-and-fuse). |
| 4 | R1, R2, R3, R4 | Resistor 10 kΩ | Axial, 1/8 W or 1/4 W | not recorded | R1 to R3 proven on the breadboard. R4 is new on the PCB. |
| (1) | R5 | Resistor 10 kΩ | Only instead of R3, never with it | - | Not fitted by us. R3 is the tested choice. |
| 0 or 1 | R6 | Resistor 4.7 kΩ | Pull-up for a DS18B20 on JT. Leave it out if JT carries a speed knob. | not recorded | Not used yet. |
| 18 pins | LK1, JT, JP, JCAN, JX, JS | Male pin header, 2.54 mm | Breakaway strip. LK1 2, JT 3, JP 2, JCAN 4, JX 4, JS 3. | not recorded | |
| 1 | LK1 | Jumper cap, 2.54 mm | | not recorded | **Must be fitted on every board.** |
| 1 | JRIO | Pluggable terminal block, 6-way, 3.81 mm pitch | 15EDG type: straight PCB header plus screw plug | not recorded | Bought. Not yet test-fitted in the board. |
| 2 | JA, JB | JST-XH header, 3-pin, straight | B3B-XH-A (2.50 mm pitch) | not recorded | Bought. Not yet test-fitted. |
| 2 | - | XH lead to Dupont female | Pre-crimped, about 15 to 20 cm, 22 AWG. XH 3-pin plug at the board, a single Dupont socket on each wire for the sensor's pins. Ours: black, green, red across the plug; green = 3.3 V, black = ground, **red = signal, not power** (see [wiring.md](wiring.md#encoder-sensors)). | not recorded | Bought. Fitted to the sensors on one wheel; not yet plugged into a board. |
| 1 | JP | Buck-to-board lead, 2-pin | From the buck's output to JP. Either a JST-XH 2-pin plug with its PCB header (B2B-XH-A) fitted in JP's holes instead of the 2 pins (keyed), or a 2-pin Dupont socket on JP's plain pins. Red to JP pin 1 (nearest the USB edge). | not recorded | XH sets ordered. The XH header in JP's holes is not yet test-fitted. Missing from our first list. |
| 24 pins | BL, BR, JRIOB | Extra 2.54 mm pin header | Optional. To break out every ESP32 pin, or to wire the controller with Dupont leads instead of JRIO. Pot mode's enable switch (firmware v2.11 and later) is on GPIO1, which only BL brings out. | not recorded | Optional. |
| (1) | on JT | DS18B20 temperature sensor | TO-92 or probe | not recorded | Optional. Not used yet. No firmware for it. |

Not on our board, so not in this list: the CAN transceiver (header JCAN is there; nothing is fitted to it), the
servo (header JS), the current sensor.

## The rest of the node

| Qty | Part | What to buy | Rough price | Status |
|---|---|---|---|---|
| 1 | Hub motor | 6.5 in hoverboard wheel motor, salvaged. Our tire is 173.5 mm across (545 mm round by tape). | salvaged, not priced | Everything here fits the one motor we measured. Motors differ between makers. |
| 1 | Motor controller | RioRand ZS-X11H, 350 W brushless controller, rated 6 to 60 V | about $17 to $18 (November and December 2026) | Tested on 38 V and 53 V packs. One unit we have is marked "ZS-X11H V2": its holes are not yet checked against ours. |
| 2 | Encoder sensor | Slotted optocoupler module, 3.3 to 5 V, three pins (OUT, VCC, GND). M3 holes 21.0 mm apart, slot 6.03 mm. The holder is drawn for the DAOKAI module (Amazon B09TK2H9NY). | not recorded | Proven. A look-alike 10-pack (Amazon B0CHDRF497) is bought but **not measured**: check holes 21.0 mm, slot 6.03 mm, tower 8.38 mm before use. |
| 1 | 5 V supply | XL7015 buck module, up to 80 V in, about 44 x 16 mm | about $1.40 each in a 20-pack, delivery included (December 2026) | Bought. **Not yet used by us.** Set it to 5.0 V before connecting anything. |
| 1 | Encoder drum, hub v3b, **variant A** (cover screws on a 118 mm circle) | [../printed/hb-drum-v3b-r42-bar68.stl](../printed/hb-drum-v3b-r42-bar68.stl), black PETG, about 9.4 g | filament, not priced | Proven: counts 328 per turn, exact up to 16 turns/s. |
| (1) | Encoder drum, hub v3b, **variant B** (cover screws on a 115 mm circle) | Instead of variant A, for motors with the 115 mm pattern. [../printed/hb-drum-v3b-r42-bar68-bc115.stl](../printed/hb-drum-v3b-r42-bar68-bc115.stl), black PETG, about 9.3 g. Which one a motor needs: [../printed/README.md](../printed/README.md). | filament, not priced | Printed; fits a 115 mm motor. Not yet run on a node. |
| 3 | Cone washer | [../printed/hb-drum-cone-washer-v1.stl](../printed/hb-drum-cone-washer-v1.stl), black PETG, under each of the drum's three pads. 7.8 mm across, 4.4 mm hole, 1.3 mm tall. | filament, not priced (8 weigh about 0.3 g) | Printed. Not yet confirmed in use. |
| 1 | Sensor holder v4 and its nut bar | [../printed/hb-sensor-holder-v4.stl](../printed/hb-sensor-holder-v4.stl), about 5.6 g | filament, not priced | In use on our test wheel, printed in brown PLA+. |
| 1 | Light shield v1 | [../printed/hb-light-shield-v1.stl](../printed/hb-light-shield-v1.stl), black PETG, about 2.7 g | filament, not priced | Printed. **Not yet fitted or tested.** |
| 1 | Steel mount v2.1 | Five flat parts from 3.2 mm mild steel (ours measured 3.26 mm), about 295 g a set. Plasma G-code in [../mount/](../mount/). | steel, not priced | Cut. Our test wheel runs on v2, the version before v2.1. |
| 2 | M8 rivnut | Ordinary sheet-metal type, our body 10.83 mm across. Goes in the clamp plate. | not recorded | Proven to grip 3.26 mm plate. |
| 2 | M8 clamp screw | Through the rivnuts onto the pressure bar | not recorded | Length not recorded. |
| 4 | M6 screw, washer and nut | Mount to your frame | not recorded | To suit the frame. |
| 3 | M4 x 10 countersunk screw | The motor's own cover screws, reused to hold the drum | - | Reused. |
| 2 | M4 x 12 socket head screw, 2 M4 nuts | Holder to the inner ear; the nuts sit in the printed nut bar | not recorded | In use. |
| 4 | M3 x 10 screw | Sensors (and light shield) into the holder. Head no wider than 5.5 mm. M3 x 8 if no shield. | not recorded | M3 x 8 in use. M3 x 10 not yet fitted. |
| 2 | M2.5 x 30 pan head screw and washer | Board stack into the controller's heatsink. Snug only, blue threadlocker: the thread is about 2 mm deep. | not recorded | Bought. Stack not yet built. |
| 2 | Short M2.5 screw | The two corners with no heatsink thread, into the printed sleeves | not recorded | Length not decided. |
| 1 set | Printed stack sleeves (18.5 mm) and gap shims (5 mm) | | - | **Not designed yet.** |
| - | Insulating tape | Under the node board, over the controller's terminal blocks | - | Planned. |
| 6 | Hook-up wire, about 10 cm | The controller harness: 22 to 24 AWG stranded, JRIO to the controller's control block (5V, GND, GND, 0-5V, DIR, BRAKE). Nothing on STOP. | not recorded | Harness for a board not yet made. |
| - | Wire ferrules | Controller power and phase terminals | not recorded | |
| 1 per pack | Inline fuse holder and fuse | In each battery's positive lead, before anything else | not recorded | Rating not decided. We used a 15 A fuse in our 53 V tests. |
| - | Battery wire | | - | Gauge not recorded. |
| (1) | Bond wire between two packs | Only on a machine with two packs: joins their negatives. Same gauge as the battery leads. See [wiring.md](wiring.md#two-packs-on-one-machine). | not recorded | Planned. Not yet built. |
| 1 | Sled layout plate (optional) | [../printed/hb-sled-v1-layout-plate.stl](../printed/hb-sled-v1-layout-plate.stl), about 30 g, plus 2 M5 screws and nuts | filament, not priced | A test plate to zip-tie parts to. Not an enclosure. |

## Radio (one per machine, optional)

Only for driving from a hobby radio (iBUS mode). One receiver serves every node on a machine. Details in
[radio.md](radio.md).

| Qty | Part | What to buy | Rough price | Status |
|---|---|---|---|---|
| 1 | Receiver | **FlySky FS-A8S** (ours is marked V2). Ours came with a 4-wire lead: white i-BUS, red +, black ground (one 3-way Dupont plug), yellow PPM (not used). Supply 4.0 to 8.4 V. | about $17 (December 2026) | Proven on the breadboard node with the real wheel: stops the node about 0.7 s after the transmitter dies. **Do not use the FS-iA6B**: it repeats its last frame for ever with the transmitter off. |
| 1 | Transmitter | FlySky FS-i6X (what we used). The node uses its right stick, its two left switches (channels 5 and 6) and one 3-position switch (channel 7). | not recorded | In use. |
| (1) | Signal harness, one receiver to several nodes | Signal to every node; 5 V from one node only; a series resistor per branch (value not yet tested) | - | **Not designed or built yet.** |

Tools and one-off items: the printed weld jig ([../mount/hb-weld-jig-v1.stl](../mount/hb-weld-jig-v1.stl), about
28 g) or a 16 mm bar; a rivnut tool; a multimeter.

## Rough cost (US, December 2026)

- A batch of electronics and hardware for 8 nodes cost about $135, plus the RioRand controllers.
- Per wheel: about **$37** counting only the parts used, about **$43** if the leftovers are charged to the batch.
  This includes the RioRand (about $18 of it) and the PCB. The ESP32 price in it is an estimate.
- Not included: the hub motor (salvaged), the steel, the filament, the mount fasteners (rivnuts, M8 and M6 screws),
  the battery.
- Our target when we started was $25 to $30 per motor. We are above it.
- For comparison: about $115 for a commercial hub servo and driver, December 2026.

## Checked against the board source

We read `node-board-v1E.circuit.tsx` in [../pcb/](../pcb/) part by part against this list:

- ESPL and ESPR (the ESP32's two 9-pin rows), BL and BR (the 9-pin breakout rows), U1, C1, D1, D2, R1 to R6, LK1,
  JRIO, JRIOB, JA, JB, JT, JP, JCAN, JX, JS. Every part is in the tables above.
- Values match: C1 100 nF; R1, R2, R3, R4, R5 10 kΩ; R6 4.7 kΩ.
- Footprints match the parts named: DIP-14 at 7.62 mm; C1 holes 5.08 mm apart; diode holes 1.1 mm, 10.16 mm apart;
  JRIO 3.81 mm pitch with 1.4 mm holes; JA and JB at 2.50 mm (XH); the other headers at 2.54 mm.
- Four plated mounting holes, 3.6 mm, on 56.8 x 36.5 mm centres. They take the M2.5 stack screws with room to spare.
- The v1D source differs from v1E only in a 0.25 mm copper keep-out along the board edges and the version label.
