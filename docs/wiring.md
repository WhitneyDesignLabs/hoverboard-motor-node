# Wiring

How the node is connected: the ESP32-S3 pins, the node board's connectors, the RioRand ZS-X11H controller, the two
encoder sensors, the 5 V supply and the fuse. The last section is the assembly rules for the node board (v1D and v1E).

Parts are listed in [bom.md](bom.md). The order of work is in [build-guide.md](build-guide.md).

**What is proven and what is not.** The circuit was proven on a solderless breadboard: board 2 (an ESP32-S3
SuperMini) drove the real wheel through the SN74AHCT125N buffer, with speed, direction and brake, on 38 V and 53 V
packs. The same breadboard node, with firmware v2.12b-t91, has since driven the real wheel from a FlySky radio
receiver on GPIO13 (see [radio.md](radio.md)). The printed circuit board (v1D, ordered) has not been assembled or
powered yet. The 5 V buck has not been used yet: in every test so far the ESP32 ran from a PC's USB port.

![Node board v1E, parts side](../media/node-board-v1E-pcb.png)

The board seen from the parts side, USB end at the top. Red is top copper, blue is bottom copper. The breadboard
version we proved has the same circuit for speed, DIR and BRAKE through U1 (its netlist is the one in the board
source).

## The whole node in one list

- Battery positive, through a fuse, to the controller's VCC terminal. Battery negative to its GND terminal.
- A short pair of wires from the same two controller terminals to the buck's input. Buck output (5.0 V) to JP.
- Controller's 5V terminal to JRIO pin 1. This feeds the buffer chip U1 only.
- ESP32 pins 6, 7 and 8 through U1 to JRIO pins 4, 5 and 6, and on to the controller's 0-5V, DIR and BRAKE.
- Two grounds, JRIO pins 2 and 3, to the controller's GND.
- Sensor A to JA, sensor B to JB. On our leads: green = 3.3 V, black = ground, **red = signal (not power)**.
- Radio receiver (optional, iBUS mode) to JS. On a machine with several nodes, its 5 V comes from one node only.
- Motor phases to the controller's MA, MB, MC. Motor hall lead to the controller's hall plug. The node does not read
  the halls: the controller needs them to run the motor, and the encoder does the counting.

## ESP32-S3 pins

Every GPIO the firmware uses or the board brings to a connector. "BL" and "BR" are the breakout rows beside the
module (every pin also appears there, see below).

| GPIO | On the board | Job | Notes |
|---|---|---|---|
| 4 | JA pin 1 | Encoder sensor A (the upper sensor) | Read by the hardware pulse counter, 4 counts per slot. Beam clear = high. |
| 5 | JB pin 1 | Encoder sensor B (the lower sensor) | As A. |
| 6 | U1 pin 2, out on U1 pin 3 to JRIO 4 (SPD) | Speed | 20 kHz PWM, 11 bits. 0 to 3.3 V at the pin, 0 to 5 V after U1. R1 (10 kΩ) pulls U1's input low; R4 (10 kΩ) pulls the output low. |
| 7 | U1 pin 5, out on U1 pin 6 to JRIO 5 (DIR) | Direction | High = forward (F), low = reverse (R). Driven high at boot. R2 (10 kΩ) pulls U1's input low. |
| 8 | U1 pin 9, out on U1 pin 8 to JRIO 6 (BRK) | Brake | High = brake on. Driven low (brake off) at boot. R3 (10 kΩ) pulls U1's input low. |
| 2 | JT pin 2 (TEMP), R6 | Reserved for a DS18B20 temperature sensor (no firmware yet) | In **pot mode** it is the speed knob's wiper (analog input, internal pull-down, so a broken wiper reads zero). |
| 9 | JCAN pin 3 | CAN TX (no CAN firmware yet) | Up to firmware v2.10 pot mode read its enable switch here; from v2.11 it is on GPIO1. |
| 10 | JCAN pin 4 | CAN RX (no CAN firmware yet) | |
| 11 | JX pin 4 (SDA) | Reserved for I2C | In **pot mode**: forward/reverse switch to ground (closed = reverse). |
| 12 | JX pin 3 (SCL) | Reserved for I2C | In **pot mode**: brake button, normally closed to ground (open or a broken wire = brake). |
| 13 | JS pin 1 (SERVO) | Reserved for a servo (no firmware yet) | In **iBUS mode**: i-BUS receive from a FlySky receiver, 115200 baud, internal pull-up. Tested with an FS-A8S on the breadboard node. See [radio.md](radio.md). |
| 1 | BL pin 3 (breakout row only) | Free | Can read analog voltages. In **pot mode** (firmware v2.11 and later): enable switch to ground (closed = enabled). |
| 3 | breakout row only | Free | A boot strapping pin: left free on purpose. |
| TX, RX | breakout row only | Free | The serial port 0 pins, as printed on the module. |
| 0 | BOOT button on the module | Hold about 3 s (wheel stopped) to turn Wi-Fi setup mode on or off. Hold on to 10 s to put the setup password back to its default. | |
| 48 | RGB LED on the module | Blinks while setup mode is on; white for 10 s on "identify" | |
| USB | USB-C socket | Serial commands (115200 baud), flashing, and 5 V in | Native USB on the chip. |

The pot, switch and iBUS assignments come from the firmware (`v2_input.ino`). They share pins with the I2C, TEMP
and SERVO headers, so a node in pot mode cannot use those headers for their first job. iBUS mode has been tested with
real receivers (an FS-iA6B, then the FS-A8S) on the breadboard node and its real wheel. Pot mode and its switches
have only been tested with injected inputs on a bare board, not with a real knob or switch.

## Connectors on the v1E board

Pin 1 is the square pad. With the board parts side up and USB at the top: on every header in the two side columns,
pin 1 is the end nearest the USB edge; on JRIO and JRIOB along the bottom edge, pin 1 is on the left.

| Connector | Label on the board | Pin 1 | Pin 2 | Pin 3 | Pin 4 | Pin 5 | Pin 6 |
|---|---|---|---|---|---|---|---|
| JA (XH, 2.50 mm) | A S+G | sensor A signal (GPIO4) | +3.3 V | GND | | | |
| JB (XH, 2.50 mm) | B S+G | sensor B signal (GPIO5) | +3.3 V | GND | | | |
| JT | TEMP | GND | GPIO2 (with R6 to +3.3 V if fitted) | +3.3 V | | | |
| JP | 5V IN | +5 V in, from the buck | GND | | | | |
| JCAN | CAN | +3.3 V | GND | GPIO9 (CAN TX) | GPIO10 (CAN RX) | | |
| JX | I2C | +3.3 V | GND | GPIO12 (SCL) | GPIO11 (SDA) | | |
| JS | SERVO | GPIO13 (signal) | +5 V from JP (not through a diode) | GND | | | |
| JRIO (3.81 mm pluggable) | 5V G G SPD DIR BRK | 5 V **from** the controller | GND | GND | speed out | DIR out | BRAKE out |
| JRIOB (2.54 mm, optional) | - | same as JRIO | | | | | |
| LK1 | LK1 | U1 pin 1 (speed channel enable) | GND | | | | |

Breakout rows, pin 1 at the USB end:

| Row | 1 | 2 | 3 | 4 | 5 | 6 | 7 | 8 | 9 |
|---|---|---|---|---|---|---|---|---|---|
| BL (left) | TX | RX | GPIO1 | GPIO2 | GPIO3 | GPIO4 | GPIO5 | GPIO6 | GPIO7 |
| BR (right) | ESP32 5 V (after the diodes) | GND | +3.3 V | GPIO13 | GPIO12 | GPIO11 | GPIO10 | GPIO9 | GPIO8 |

The ESP32's own two rows have the same order (left: TX, RX, 1 to 7; right: 5V, GND, 3V3, 13 down to 8). We read this
off the module's printing and confirmed it on our boards.

Before plugging a CAN transceiver board into JCAN, check its pin order: makers differ, and our firmware has no CAN
code yet.

## The RioRand ZS-X11H controller

![A RioRand ZS-X11H from above: power screw block (top, 5 terminals), control screw block (bottom, 6 terminals), blue trimpot, hall plug with its leads at lower left](../media/photo-riorand-zs-x11h-top.jpg)

What we found on our controllers (board marked ZS-X11H). The control screw block reads, in order: **5V, 0-5V, GND,
DIR, BRAKE, STOP**. The power end has **MA, MB, MC, VCC, GND**. A 5-pin hall plug (GND, Hc, Hb, Ha, 5V) sits on a
long edge near the control end. There is also a pad row marked G S V P G and two pads marked J1.

| Controller | Connect to | What we measured or decided |
|---|---|---|
| 5V (control block) | JRIO 1 | The controller's own small regulator (a 78L05 type by our reading; a second-hand note says 50 mA at most). 5.03 V on a 53 V pack. It feeds U1 only, which takes almost nothing. Do not run the ESP32 from it. |
| 0-5V | JRIO 4 (SPD) | Speed input. Our 20 kHz PWM, 0 to 5 V through U1. The controller filters it. Its input sets something like motor voltage, not a held speed, so the node closes the speed loop with the encoder. |
| GND (control block) | JRIO 2 and JRIO 3 | Two ground wires, short and well made. See the ground note below. |
| DIR | JRIO 5 | The controller pulls DIR up to 5.04 V by itself. High = its forward, low = reverse. Through U1 the node drives it to a full 0 or 5 V. |
| BRAKE | JRIO 6 | Active high: 5.02 V = brake. The controller pulls it down (about 9.8 kΩ) when nothing drives it. The brake shorts the motor phases and wins over the speed input. |
| STOP | nothing | Not a plain disable on our board: a meter's test current on STOP made the motor run. Leave it empty. |
| Pads G S V P G and J1 | nothing | J1 left open. We do not solder on the controller. |
| Blue trimpot | turn fully anticlockwise | It feeds the same 0-5V input. With that input not driven low, the wheel crawls even with the trimpot fully anticlockwise. Our PWM output, driven hard low at duty 0, stops it. |
| VCC, GND (power end) | battery through the fuse; also the buck's input pair | Ferrules on the wires. |
| MA, MB, MC | motor phase wires | On our motor: yellow to MA, blue to MB, green to MC. |
| Hall plug | motor hall lead | On our motor: controller lead colours black, green, yellow, white, red to motor wires black, green, blue, yellow, red. It ran smoothly first time. |

Motor wire colours differ between motors. If the motor runs rough or draws a lot at low speed, the phase order or the
hall order is wrong for that motor: stop and try another order with the wheel off the ground.

We ran these controllers on a 36 V class pack (38 to 39 V) and on a 16-cell LiFePO4 pack at 53 V. The controller is
rated to 60 V. A full 16-cell LiFePO4 pack is 58.4 V: we keep it under 56 V.

**Ground note.** On the breadboard a loose ground jumper made the wheel creep with the firmware at duty 0, and when
the jumper came out the wheel spun about 35 turns. It happened three times. Cause: the buffer chip lost its ground
while its 5 V and the controller stayed connected, so its speed output floated up. That is why the board has two
ground terminals and R4 (10 kΩ) from the speed output to ground. R4 is not yet tested on a real board. Both ground
wires go to the controller's control-block GND terminal; where a second, separate ground point on the controller
would be better is not settled.

## Encoder sensors

Each sensor module has three pins in a row: **OUT, VCC, GND** (VCC in the middle). JA and JB have the order signal,
+3.3 V, GND, with pin 1 (signal) at the end nearest the USB edge and pin 3 (GND) at the end farthest from it.

**Our leads, as built.** Each lead has an XH 3-pin plug at the board and three wires, each ending in its own
single Dupont socket. Across the plug the wires are black, green, red. On every node:

| Wire | Sensor pin | JA / JB pin |
|---|---|---|
| Green (middle) | VCC | pin 2, +3.3 V |
| Black | GND | pin 3, GND |
| **Red** | **OUT** | pin 1, signal (GPIO4 or GPIO5) |

**Red is not power on these leads. Red is the signal.** Go by the printing on the sensor module (OUT, VCC, GND),
not by pin position: look-alike modules may differ. Leads from another seller may have other colours: then go by the
pin numbers above, not the colours.

**Fit the XH headers the right way round.** An XH plug is keyed, so the header decides which wire lands on which
pin. When you solder JA and JB, turn each header so that the plug's **black wire lands on pin 3** (GND, the end
farthest from the USB edge) and red on pin 1. Before first power, check with a meter, one reading at a time: black
to GND, green to +3.3 V, red to the GPIO pad. (Neither header has been fitted to a board by us yet.)

- The sensors run from the board's 3.3 V.
- Sensor A is the upper one in the holder (nearer the mount's base plate). Sensor B is the lower one.
- On our modules the small red LED is on when the beam is clear and goes dark when a bar blocks it.
- Turning the wheel clockwise, seen from the wheel's outer face, counts up. The controller's forward (DIR high)
  counts down.
- One wheel has its leads fitted this way, as the pattern for the rest. Once a lead is checked, glue the Dupont
  sockets on the sensor pins.
- Do not modify the module beyond bending its pins upright with pliers (away from the towers). A failed sensor
  should be a bolt-on swap.

## 5 V supply, diodes and fuse

The ESP32 (with its radio) needs more current than the controller's small 5 V regulator should give. So each node
gets its own 5 V buck converter.

- **Buck:** an XL7015 module (up to 80 V in). **Set its output to 5.0 V with a meter before it is connected to
  anything**, then lock the trimmer. Feed its input with a short pair of wires (ferrules) from the controller's VCC
  and GND power terminals, after the fuse. Its output goes to JP (5V IN): pin 1 +5 V, pin 2 GND. Use a 2-pin lead
  (see [bom.md](bom.md)): red to JP pin 1, the pin nearest the USB edge.
- **D2** (1N5819) joins JP's 5 V to the ESP32's 5 V pin. It stops the buck and a USB cable from feeding each other
  when both are connected.
- **D1** (1N5819) joins the controller's 5 V (JRIO 1) to the ESP32's 5 V pin. Our sources disagree on fitting it.
  The parts list says fit both diodes. Our earlier note, after reading that the controller's 5 V is a small regulator,
  said leave D1 out unless a measurement shows the controller's 5 V can carry the ESP32. With D1 fitted, the ESP32
  can draw from the controller whenever the controller's 5 V is the higher of the two. We have not measured this.
  Until we have, our advice is: leave D1 out and power the ESP32 from the buck (or USB on the bench).
- **JS pin 2** (servo +5 V) comes straight from JP, and only from JP. With the node on USB alone it has no 5 V. A
  servo's stall current comes out of the buck: size it for that. On v1D the router made this track 0.4 mm wide (about
  1 A). For a big servo, wire its power separately. A radio receiver on JS takes its power from here too.
- **ESP32 battery pads:** the SuperMini has B+ and B- pads on its back, probably for a single-cell charger. Do not
  connect a cell there while 5 V comes from the board.
- **Fuse:** in the battery positive lead, before anything else: one fuse per pack. We used a 15 A fuse for the 53 V
  tests. The rating for a working machine is not decided.

## Two packs on one machine

A first four-wheel skid-steer robot is planned with two hoverboard packs: one feeds the front pair of nodes, the
other the rear pair, each through its own BMS and fuse. These are the rules we have agreed. The machine is not built
yet, so none of this is tested.

- **Bond the two packs' negatives together** with a wire of the same gauge as the battery leads. Keep the positives
  separate.
- Without that bond, the only ground between the two halves of the machine would be the signal wiring: the radio
  harness, the USB cables to a PC, later CAN. Those thin wires would then carry motor return current. A signal wire
  must never be the only ground between two packs.
- One inline fuse per pack, in its positive lead.
- Each node's buck is fed from its own controller's power terminals, after the fuse.
- One radio receiver for the whole machine, its 5 V from one node only (below, and [radio.md](radio.md)).

A single larger pack feeding all four nodes needs no bond. It still needs its fuse.

## Optional inputs: speed knob, switches, iBUS receiver

Only for pot mode or iBUS mode (set in the firmware's settings). The knob and switches are tested with injected
signals only. The receiver is tested on the breadboard node, not yet on a soldered board.

| Input | Where on the board | Notes |
|---|---|---|
| Speed knob (pot) | JT: pin 1 GND and pin 3 +3.3 V to the pot's ends, pin 2 (GPIO2) to the wiper | **Leave R6 out.** R6 pulls GPIO2 up, so a broken wiper would read full speed instead of zero. |
| Forward/reverse switch | JX pin 4 (GPIO11) to JX pin 2 (GND) | Closed = reverse. |
| Brake button | JX pin 3 (GPIO12) to JX pin 2 (GND) | Must be **normally closed**: pressing it opens the circuit and brakes. |
| Enable switch | GPIO1 (BL pin 3, breakout row: fit BL or solder a wire) to GND (BR pin 2 or JX pin 2) | Closed = enabled. Firmware v2.11 and later. Up to v2.10 it was JCAN pin 3 (GPIO9). |
| FlySky FS-A8S receiver | White (i-BUS) to JS pin 1 (GPIO13), red to JS pin 2 (+5 V), black to JS pin 3 (GND). Yellow (PPM) not used. | **Measure the receiver's i-BUS output before connecting:** the ESP32 takes 3.3 V at most. Ours measured 3.3 V. JS pin 2 is fed from JP only. **On a machine with several nodes, the receiver's 5 V comes from one node only: never join the JS pin 2 of two nodes.** Binding, switches and measured behaviour: [radio.md](radio.md). |

## Assembly rules for v1D and v1E

We ordered 20 boards of v1D. v1E is the same board with copper kept 0.25 mm further from the edges; the parts and their
places are the same. Neither has been soldered yet. These rules come from the board files.

![Node board v1D, as ordered](../media/node-board-v1D-pcb.png)

**Which side, which way.**
- The parts side is the side with the labels. Hold it with the edge marked USB at the top.
- Only the ESP32 is soldered from the top. Every other part goes through the board from the parts side and is
  soldered underneath.

**ESP32-S3 SuperMini.**
- Chip side up, USB-C socket at the board's USB edge. The left row of pads takes the module's TX ... 7 row, the right
  row its 5V ... 8 row.
- It lies flat and is soldered by its castellated edges to pads that reach about 1.2 mm past the module's sides.
  Each pin also has a through hole, so header pins or sockets work too.
- Solder it **before** the breakout rows BL and BR, which sit close beside it. Tack two opposite corners first. The
  pin holes line it up end to end; side to side, centre its 18.0 mm width on the pads.
- There is no top copper under the module (its underside has bare pads) and no copper on either side under the
  antenna end, the end away from the USB socket. Keep wires and parts off that area.

**U1 (SN74AHCT125N in its socket).** Notch toward the ESP32 (toward the USB edge). Pin 1, the square pad, is
top left.

**LK1: fit the jumper cap on every board.** LK1 ties U1 pin 1, the speed channel's enable, to ground. With LK1 open
that pin floats and the speed output is undefined: it is not "off". LK1 is there so a later hardware fail-safe can
take over that pin. That fail-safe is not designed yet. A wire link instead of the cap is fine.

**Diodes D1 and D2: there is no cathode band on the silkscreen.** Both stand lengthwise in the board's side columns:
D1 on the left beside the sensor headers, D2 on the right beside 5V IN. On both, **the band goes to the end nearer
the USB edge.** That pad is the one wired to the ESP32's 5 V pin. Check with a meter before soldering the second
leg: the band end beeps to the top pad of the right-hand module row (the module's 5V pin, also BR pin 1). D1's other
end beeps to JRIO pin 1; D2's other end beeps to JP pin 1.

**Resistors.**
- R1, R2, R4 (10 kΩ) and R6 (4.7 kΩ) are in the left column under LK1. R3 and R5 are on the right, under C1.
- Fit **R3 or R5, never both** (label: "BRK: R3 OFF / R5 ON"). R3 holds the brake off when the ESP32 is not driving
  it: that is what we tested. R5 would hold the brake on, but only while the ESP32 has power and is not driving the
  pin; with the ESP32 unpowered it does nothing.
- R6 only for a DS18B20 on JT. Leave it out if JT carries a speed knob.

**C1.** 100 nF, no polarity, beside U1 on the right.

**Connectors.** JA and JB are XH headers (2.50 mm). Turn each so that the sensor lead's black wire lands on pin 3,
the end farthest from the USB edge (see [Encoder sensors](#encoder-sensors)), and check with a meter before first
power. JRIO takes the 3.81 mm pluggable block. JRIOB is an optional
2.54 mm row with the same six signals. Neither the XH headers nor the pluggable block have been test-fitted in the
holes yet.

**Small print.** The silkscreen pin labels are drawn with very thin lines and may print faintly or not at all. The
text under JRIO is hidden once JRIO is fitted. Build from the board picture.

**v1D only: an edge track.** On v1D one bottom-side track (D1's band end to the ESP32 5 V pin, about 8 mm long) runs
0.16 mm from the top edge. On a new v1D board, look along the top edge of the underside for bare copper, and meter
D1's band end to the ESP32's 5 V pad. If that track were cut, the ESP32 is still fed through D2. v1E fixes this.

**Known limits of v1D and v1E** (planned for the next board):
- No series resistors on U1's inputs. With the battery off, a driven ESP32 pin can feed the unpowered U1 and the
  controller's 5 V side through U1's input. We saw it as a wrong DIR read-back with the battery off. Harmless on the
  bench.
- No pull-up on U1 pin 1: hence the LK1 rule.
- Mounting holes are 3.6 mm for M2.5 screws with slop; the next board gets M2.5-sized corner holes.
- Next board: surface-mount passives and buffer fitted by the board maker, a CAN transceiver on the board, a wider
  servo 5 V track, cathode marks on the diodes. Not started.
