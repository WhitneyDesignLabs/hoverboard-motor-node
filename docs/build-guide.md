# Build guide

This guide takes one salvaged hoverboard hub motor to a closed-loop wheel unit: printed encoder drum, two optical
sensors in a printed holder, a welded steel mount, a RioRand ZS-X11H controller and our node board with an ESP32-S3
SuperMini.

**Read this first: the project is not finished.** Some steps below have been done many times. Some have never been
done by us. Those are marked **not yet done by us**, with our plan. In short:

| Done and tested by us | Not yet done by us |
|---|---|
| Printed drum v3b in black PETG: counts exactly, 328 per turn, to 14.88 turns/s with no load | Soldering the real node board (v1D or v1E) |
| Sensor holder v4 on a welded steel mount | Setting and using the 5 V buck |
| Steel mount cut on a plasma table and welded (version v2; v2.1 cut and one welded) | Stacking the node board on the controller (sleeves and shims not designed) |
| The node circuit on a solderless breadboard driving the real wheel: speed, direction, brake | Fitting and testing the light shield |
| Speed loop on the real wheel with firmware node-test v1.6, 38 V and 53 V packs, no load and hand drag | Load, current and heat ratings; a static load test of the mount |
| Firmware v2 (now v2.12b-t91) on the breadboard node with the real wheel: USB, setup page and radio | A radio receiver on a soldered board; one receiver feeding several nodes |
| Driving from an FS-i6X transmitter through an FS-A8S receiver; it stops the wheel about 0.7 s after the transmitter dies | Running drum variant B on a node; the cone washers in use |
| Drum variant B (for a 115 mm cover-screw circle) printed and fitted to a motor | |

Everything was built around **one** motor. Hoverboard motors differ between makers. Measure yours (step 0) before
you cut steel.

**Safety.** A hub motor on a 48 V pack is strong and fast: 16 turns per second (about 30 km/h at the tyre) took
83 to 87 % of full power with no load, so about 19 turns per second is possible. Keep the
wheel off the ground until step 10 is done, have a fuse in the battery lead, and keep the battery plug within reach:
pulling it is the stop. Read [wiring.md](wiring.md) before connecting anything.

Parts: [bom.md](bom.md). Why things are the way they are: [design-notes.md](design-notes.md).

![The node as drawn: mount, holder, sensors, drum and wheel](../media/node-assembly-2026-12-01_iso-whole.png)

## 0. Measure your motor

Our motor, for comparison:
- Axle 15.95 mm across, with a flat on one side about 43.5 mm long. The flat stops about 2 mm short of the axle tip.
- Six countersunk cover screws on a 118 mm circle, about M4 x 10 (not checked with a thread gauge). Most of our
  other motors have them on a 115 mm circle: that needs drum variant B. To measure yours, see
  [../printed/README.md](../printed/README.md#which-drum-a-or-b).
- Tire 173.5 mm across, 545 mm round (by tape).
- One stiff cable, about 6 mm, comes out of the axle tip: three phase wires and the hall wires.

If yours differ, change the numbers in the Fusion scripts in [../cad/](../cad/) and make new parts. The drum and the
holder depend on the cover screws and the cover; the mount depends on the axle and its flat. For a drum with another
screw circle there is also a script that needs no Fusion, `make_drum_v3b_mesh.py` (see
[../printed/README.md](../printed/README.md#making-a-drum-for-another-screw-circle)).

Tools we used: a 3D printer with a 0.4 mm nozzle, a CNC plasma table, a welder, a rivnut tool, a soldering iron,
a multimeter, a PC with the Arduino tools and esptool.

## 1. Print the parts

Settings as recorded from our slicer files: 0.4 mm nozzle, 0.2 mm layers (first layer 0.2), 4 walls, 4 top and 4
bottom layers, no supports.

| Part | File | Material | Our settings | Time, weight | Status |
|---|---|---|---|---|---|
| Encoder drum, hub v3b, variant A (118 mm screw circle) | [hb-drum-v3b-r42-bar68.stl](../printed/hb-drum-v3b-r42-bar68.stl) | Black PETG | 228 °C nozzle, 80 °C bed, 15 % infill, no brim, retraction 0.4 mm. Base on the bed, skirt up. | 1 h 21 min, 9.4 g | Proven |
| Encoder drum, hub v3b, variant B (115 mm screw circle), instead of A | [hb-drum-v3b-r42-bar68-bc115.stl](../printed/hb-drum-v3b-r42-bar68-bc115.stl) | Black PETG | On another printer: 230 °C nozzle, 75 °C bed, 15 % infill, no brim, retraction 2.5 mm. Base on the bed. | about 1 h 24 min, 9.3 g | Printed and fits. Not yet run on a node. |
| Cone washers, 3 per drum | [hb-drum-cone-washer-v1.stl](../printed/hb-drum-cone-washer-v1.stl) | Black PETG | 230 °C nozzle, 75 °C bed, solid; 8 at once. Big face on the bed. | about 3.5 min, 0.3 g for 8 | Printed. Not yet confirmed in use. |
| Sensor holder v4 and nut bar | [hb-sensor-holder-v4.stl](../printed/hb-sensor-holder-v4.stl) | Ours: brown PLA+ | 220 °C nozzle, 65 °C bed, 40 % infill, no brim | 42 min, 5.6 g | In use. A PETG holder is not yet done by us. |
| Light shield v1 | [hb-light-shield-v1.stl](../printed/hb-light-shield-v1.stl) | Black PETG | As the drum. Prints roof down. | 17 min, 2.7 g | Printed, **not yet fitted or tested** |
| Weld jig v1 (block and pin) | [hb-weld-jig-v1.stl](../mount/hb-weld-jig-v1.stl) | Black PETG | 235 °C nozzle, 80 °C bed, 15 % infill, brim | 2 h 12 min, 27.7 g | Used once (one v2.1 mount) |
| Sled layout plate (optional) | [hb-sled-v1-layout-plate.stl](../printed/hb-sled-v1-layout-plate.stl) | Black PETG | 235 °C nozzle, 80 °C bed, 30 % infill, brim. Roof side down. | 3 h 06 min, 29.7 g | Printed. A plate to zip-tie parts to while the enclosure is worked out. |
| Stack sleeves (18.5 mm) and gap shims (5 mm) | - | - | - | - | **Not designed yet** |

Notes on the drum:
- **The filament must block infrared.** Our sensors see through translucent PETG, cardstock, and 1.5 mm of brown
  PLA+. Black PETG blocked it with no paint. Some plastics that look black still pass infrared. Test first: print a
  flat scrap 1.5 mm thick and put it in a sensor's gap with the sensor powered; its light must go out. A single round
  strand of filament is not a fair test.
- **Print one drum at a time.** PETG leaves strings when the nozzle travels between parts, and they land in the
  slots.
- **Clean the strings out of the slots gently.** Our first black drum was printed at 235 °C. It strung, and one bar
  broke while we cleaned it: that drum counts 320 per turn, not 328. The reprint at 228 °C counts 328. Our variant B
  drum, at 230 °C on another printer, strung too; we cleared it slot by slot with a small screwdriver. Retraction and
  travel settings for a string-free drum are not worked out yet: see
  [../printed/README.md](../printed/README.md#print-settings).
- The sensor holder was printed in PLA+ while we proved the geometry. PLA softens at about 55 to 60 °C, which is too
  low for a part near a warm motor or in the sun. For a machine, print it in PETG with the drum's settings (not yet
  done by us).

## 2. Cut the steel mount

![Mount v2.1, the five flat parts](../media/mount-v2p1-flat.png)

- **Steel:** 3.2 mm mild steel. Ours measured 3.26 mm. Not aluminium: see [design-notes.md](design-notes.md).
- **File:** [hb-mount-v2p1_3p26mm-steel.nc](../mount/hb-mount-v2p1_3p26mm-steel.nc). One set of five parts per run,
  21 cuts, metric. Small inside cuts first, then the holes, then the outlines (pressure bar, clamp plate, outer ear,
  inner ear, base). Zero at the lower-left corner of the sheet; the parts sit 5 mm in. The torch stays inside
  X 4.5 to 177 and Y 4.5 to 120.7 mm: the sheet must be at least 182 x 125 mm. For a second set on the same sheet,
  move the zero at least 185 mm along X or 128 mm along Y.
- **What the file sets** (posted for a Langmuir CrossFire table with FireControl, torch height control and initial
  height sensing on): feed 1800 mm/min, pierce height 3.81 mm, pierce delay 1.0 s, cut height 1.6 mm. The kerf
  (0.95 mm) is taken off in the file.
- **What you set on the cutter:** 40 A. Our air pressure was the usual one and was not recorded.
- **Our result:** a clean cut with little dross. The kerf measured about 0.9 mm on cuts along X and 1.0 to 1.05 mm
  along Y.

![Torch path, read back from the G-code](../media/mount-v2p1-torch-path.png)

**If your table, plate or amps differ, the file will not fit as it is.** Kerf changes with amps, speed and
consumable wear. Cut a small fit coupon first, measure it, and make new G-code from
[../cad/](../cad/) (`fusion_mount_v2p1.py`) with your plate thickness and kerf. Our rules from the coupon, for
3.26 mm plate on our table:
- slot width = plate + 0.2 mm, measured as cut (base plate slots);
- slot width = plate + 0.35 mm where the slot's narrow width lies across the table's tighter-cutting axis (the clamp
  plate's two slots; on the first version these needed a vise and a hammer);
- slot length = tab width + 0.5 mm;
- axle hole 16.3 mm as cut (on a 15.95 mm axle: a slight slip fit);
- M8 rivnut hole 11.1 mm as cut (11.7 mm was loose for a 10.83 mm rivnut body).

Read every new G-code file back before cutting. Our first try at the CAM put the inside cuts on the wrong side of the
line; a read-back caught it.

## 3. Weld the mount

![Mount v2.1 assembled, steel only](../media/mount-v2p1-assembled-steel-only.png)

The five parts:
- **base plate:** on top; the face the machine bolts to. Four 6.6 mm slots for M6 screws, two rows 84 mm apart.
  Bolt pairs along a slot can be 16 to 46 mm apart, which suits common T-slot extrusion spacings. A 1.5 in or 2 in
  square tube laid across has a weld ledge each side.
- **inner ear:** next to the wheel. Plain 16.3 mm axle hole and two 5.5 mm holes for the sensor holder.
- **outer ear:** axle hole with a notch for the pressure bar, two 5.5 mm holes for the electronics sled.
- **clamp plate:** on the side the axle flat faces. Two 11.1 mm holes for M8 rivnuts.
- **pressure bar:** 12 x 38.5 mm, loose. **Do not weld it.**

Steps:
1. Knock the dross off every tab.
2. Base plate face down on the bench. Stand both ears in their slots.
3. Put the printed jig block between the ears. Push the jig pin through the outer ear, the block and the inner ear.
   This lines up the two axle holes. (A 16 mm bar does the same.)
4. Slide the clamp plate onto the ears' side tabs.
5. Tack quickly. Pull the pin and drop the block out before the steel heats it: PETG softens near 80 °C.
6. Weld fully without the jig.

The tabs into the base stop 0.5 mm short of the mounting face, so it stays flat. The tabs through the clamp plate
stand 2 mm proud for welding. The tabs stop an ear going in the wrong place or upside down, but **the whole set can go
together as its mirror image**. Compare with the picture before you tack. We welded our first v2.1 on the jig and
were not sure afterwards that it was the right hand; that is not settled.

Then:
- Clean and paint. We cleaned ours in an ultrasonic bath with citric acid. Paint gets into the holes: run a drill or
  round file through the axle and rivnut holes.
- Set the two M8 rivnuts in the clamp plate from the outside. Ours gripped 3.26 mm plate: a screw done up hard by
  hand on a short hex key did not spin them. That is not a torque figure.
- Our test wheel runs on mount v2, the version before v2.1. v2.1 moves one row of mounting slots 4 mm out (a washer
  landed on the weld fillet) and widens the clamp plate's slots. Whether v2.1's tabs now fit without a hammer is not
  yet reported.
- **Not yet done by us:** a static load test of the welded mount. Our planning figure is 50 kg (110 lb) per wheel,
  taken from retail hoverboard ratings. It is not a tested rating.

## 4. Fit the drum, the sensors and the mount

![Sensor holder v4, seen from the end](../media/sensor-holder-v4-end-view.png)

**The drum.** Variant A for a 118 mm cover-screw circle, variant B for 115 mm
([which one](../printed/README.md#which-drum-a-or-b)).
1. Take out three alternate cover screws. Leave the other three alone: they stay metal to metal.
2. Put a cone washer, cone down, into each of those three empty countersinks in the cover.
3. Put the drum's three pads over those holes, skirt away from the motor, and refit the same three screws.
4. The screw heads now seat in the PETG. Without the cone washers the pads pucker down into the cover's countersinks
   as the screws tighten; the washers are there to stop that (printed, not yet confirmed in use). PETG under a screw
   head can creep. Check these three screws for tightness from time to time.

**The sensors in the holder.**
1. Bend each sensor's three pins upright, away from the towers, with pliers (or leave them and use the lead's socket).
   Do not cut or file the module.
2. The boards hang under the holder, towers pointing at the wheel, with the two pin edges pointing away from each
   other. Sensor A is the upper one (nearer the base plate).
3. Two M3 screws per sensor from the wheel side, through the plastic flange and the board into the holder (2.6 mm
   pilot holes). M3 x 8 without the light shield, M3 x 10 with it. Heads no wider than 5.5 mm.

![Sensor holder v4, from the wheel side](../media/sensor-holder-v4-wheel-side.png)

**The holder on the mount.**
1. The printed nut bar goes on the wheel side of the inner ear, pockets toward the wheel, with two M4 nuts in it. Glue
   it to the ear: then the holder can later come off with two screws from the open rear while the wheel stays on.
2. The holder's flat plate lies on the inner ear's outer face (the face away from the wheel). Its rails reach back
   past the ear's open rear edge.
3. Two M4 x 12 socket screws through the holder's counterbores and the ear's 5.5 mm holes into the nut bar.
4. Fit the holder before the mount goes on the axle.

**The mount on the axle.**
1. The mount slides on over the axle tip, so the motor cable has to pass through the ear holes. The phase wires and
   the hall plug must be off the controller for this. (We use ferrules into the controller's terminals rather than
   connectors.)
2. Axle flat toward the clamp plate. Lay the pressure bar on the flat, its outer end in the outer ear's notch.
3. Slide the mount on until the inner ear's wheel-side face is 12.0 mm from the motor's cover face, 1.5 mm clear of
   the drum's rim. The skirt must run through both sensor slots without touching.
4. Tighten the two M8 screws through the rivnuts onto the pressure bar. Screw length: not recorded by us.
5. The base plate goes on top: that is the orientation the design is laid out for. Under the steel there are 66 mm
   to the ground on a 172 mm tire.

![The encoder end, drawn](../media/node-assembly-2026-12-01_iso-encoder.png)

**Check by eye.** Power the sensors (USB on the node is enough) and turn the wheel very slowly. You should see, over
and over: both lights on; one goes off; the other goes off; the first comes on; the other comes on. One light changes
at a time. That is the two-channel pattern the count needs. (These pictures show hub v3; v3b looks the same with
wider bars.)

**The light shield: not yet done by us.** A bright torch shone at the bare sensors upset the count badly: in one
turn sensor A saw 1506 edges where 164 were due, and the count came out +275 instead of +328. Ordinary room light did
not upset it. The shield goes on from the wheel side after the sensors:
its roof lies on the sensors' flanges, the towers poke through four cut-outs, and the four M3 x 10 sensor screws clamp
it. Our plan: fit one shield, check the drum turns freely, then repeat the torch test, first without and then with the
shield.

The shield as drawn (renders; red = shield, yellow = sensor holder, green = sensor boards):

| From the wheel side, rear | From the rear, outboard | Wheel side, straight on |
|---|---|---|
| ![Light shield v1 from the wheel side, rear](../media/light-shield-v1-a-from-wheel-side-rear.png) | ![Light shield v1 from the rear, outboard](../media/light-shield-v1-b-from-rear-outboard.png) | ![Light shield v1, wheel side, straight on](../media/light-shield-v1-c-wheel-side-straight-on.png) |

![The node from below](../media/node-assembly-2026-12-01_from-below.png)

## 5. Solder the node board: not yet done by us

Our plan, from the board files. Rules and pin orders are in [wiring.md](wiring.md#assembly-rules-for-v1d-and-v1e).

1. **ESP32-S3 SuperMini first**, from the top, flat on its castellated edges, chip side up, USB-C at the edge marked
   USB. Tack two opposite corners, check it sits square, then solder every pad.
2. Then the low parts through the board from the parts side, soldered underneath: R1, R2, R3, R4 (10 kΩ); **not R5**;
   R6 (4.7 kΩ) only for a DS18B20; C1 (100 nF).
3. D1 and D2: **band toward the USB edge**. There is no band on the silkscreen. Meter the band end to the ESP32's 5 V
   pin before soldering the second leg. Read the D1 note in [wiring.md](wiring.md#5-v-supply-diodes-and-fuse) first:
   we advise leaving D1 out for now.
4. DIP-14 socket, notch toward the ESP32.
5. Headers: LK1, JT, JP, JCAN, JX, JS; JA and JB (XH); JRIO (3.81 mm pluggable). BL, BR and JRIOB only if wanted.
6. **Fit the jumper cap on LK1.**
7. Leave U1 out of its socket for now.

Checks before any power, one reading at a time:
- No short between the ESP32's 5 V pin and GND, between 3.3 V and GND, or between JRIO 1 and GND.
- On v1D: look along the top edge of the underside for bare copper (see [wiring.md](wiring.md)).
- USB only, U1 still out: 3.3 V on JA pin 2 and JB pin 2.
- Then fit U1 (notch toward the ESP32).

## 6. Set the 5 V buck: not yet done by us

1. Power the XL7015 module from a bench supply or from the pack through the fuse, **with nothing on its output**.
2. Turn its trimmer until the output reads 5.0 V on a meter. Lock the trimmer (a dab of paint or glue).
3. Only then connect its output to JP (pin 1 +5 V, pin 2 GND).
4. Its input comes from the controller's VCC and GND power terminals by a short pair of wires with ferrules.

The module is about 44 x 16 mm with holes at its four corners for the wires and no mounting holes. Its height is not
measured yet. A printed TPU cradle for it is planned, not drawn. Until the buck is in, run the ESP32 from USB, as we
have in every test so far.

## 7. Stack the node board on the controller: not yet done by us

The node board has the controller's outline (44.9 x 62.9 mm) and is meant to sit on top of it. The controller's
heatsink has M2.5 threads in two corners only, on one diagonal (on ours: with the power terminal block on the right,
seen from the top, upper right and lower left). The other two corner holes have nothing under them.

Our plan:
- Threaded corners: an M2.5 x 30 pan head screw from the top through a washer, the node board, a printed sleeve
  (18.5 mm), the controller's board and a printed C-shaped shim (5 mm) in the gap between the controller's board and
  its heatsink, into the heatsink. Snug only, with blue threadlocker: there is only about 2 mm of thread.
- The other two corners: a sleeve as a support and a short M2.5 screw into the sleeve.
- Insulating tape under the node board over the controller's terminal blocks.
- The sleeves and shims are not designed yet, and the gap under the controller's board ("about 5 mm") needs
  measuring again. Which way round the node board sits on the controller is not settled. Check the hole pattern on
  your controller: ours measured 56.78 mm on the long side and 36 to 37 mm on the short side, and the board's 3.6 mm
  holes are drawn at 56.8 x 36.5 mm to take either.

![Sled layout plate on the mount](../media/sled-v1-on-mount-v2p1_a-from-outboard-above.png)

Where the electronics live: for now the controller, the node board and later the buck are zip-tied to the printed
sled layout plate, which hangs on the outer ear's two 5.5 mm holes with M5 screws and lies under the base plate. A
real enclosure is not designed yet.

![Sled layout plate from below](../media/sled-v1-layout-plate-from-below.png)

## 8. Wire it

Follow [wiring.md](wiring.md). With the battery unplugged throughout:
1. Motor phases into MA, MB, MC and the hall lead into the controller's hall plug.
2. Six wires from JRIO to the controller's control block: 5V, GND, GND, 0-5V, DIR, BRAKE. Nothing on STOP.
3. Controller's blue trimpot fully anticlockwise. J1 left open.
4. Sensors: A to JA, B to JB. On our leads **green = 3.3 V to VCC, black = ground to GND, red = signal to OUT.
   Red is not power.** Go by the printing on the sensor module. JA and JB must have been fitted so the black wire
   lands on pin 3, the end farthest from the USB edge: check with a meter before first power (see
   [wiring.md](wiring.md#encoder-sensors)).
5. Buck output to JP (red to pin 1), buck input to the controller's power terminals (once step 6 is done).
6. Fuse holder in the battery positive lead. Check polarity at the controller end before the battery is ever
   plugged in. On a machine with two packs, one fuse per pack and the two negatives bonded
   ([wiring.md](wiring.md#two-packs-on-one-machine)).
7. Radio receiver, if the node will be driven by radio: FS-A8S white to JS pin 1, red to JS pin 2, black to JS pin 3,
   yellow not connected. Meter the white wire first: 3.3 V at most. On a machine with several nodes, only one node
   powers the receiver. See [radio.md](radio.md).

## 9. Flash the firmware

The firmware is in [../firmware/node-fw-v2/](../firmware/node-fw-v2/). It needs nothing beyond the ESP32 Arduino core
(we built with core 3.2.1 by Espressif, arduino-cli 1.2.0).

**Before flashing:** battery unplugged. **Unplug every other ESP32 board from the PC.** Once, two were plugged in and
the wrong one was erased.

**Arduino IDE settings** (menu names as in ESP32 core 3.2.1):
- Board: ESP32S3 Dev Module
- USB CDC On Boot: Enabled
- USB Mode: Hardware CDC and JTAG
- PSRAM: QSPI PSRAM (enabled)
- Partition Scheme: Minimal SPIFFS (1.9MB APP with OTA/190KB SPIFFS). This is the core's `min_spiffs` table: two
  1920 KB app slots and a 128 KB file system for the settings, whatever the menu text says.
- Flash Size: 4MB (32Mb)

**Or arduino-cli:**

```
arduino-cli compile --fqbn esp32:esp32:esp32s3:USBMode=hwcdc,CDCOnBoot=cdc,PSRAM=enabled,PartitionScheme=min_spiffs --build-path build firmware/node-fw-v2
```

**Or esptool** with the files from that build (`boot_app0.bin` comes with the ESP32 core, in its `tools/partitions`
folder). Check first that the port holds the board you mean (`esptool.py --chip esp32s3 --port <port> chip_id`), then:

```
esptool.py --chip esp32s3 --port <port> write_flash -z 0x0 node-fw-v2.ino.bootloader.bin 0x8000 node-fw-v2.ino.partitions.bin 0xe000 boot_app0.bin 0x10000 node-fw-v2.ino.bin
```

The S3's native USB went into download mode by itself on our boards; no button was needed. If yours does not, hold
BOOT while you plug in or press reset.

If you change the setup page (`web/page.html`), rebuild its compressed copy with `tools/build_page.py` before
compiling.

**First boot.** The node writes a settings file with safe defaults: control mode serial, duty cap 13 %, gains "set C",
speed unlock off, Wi-Fi off, setup password `hovernode`. Open a serial monitor at 115200 baud. The first line starts
`# BOOT node-fw-v2` and reports the speed pin's level before setup drove it low, then `LEDC module reset`. Setting a
node up (from the setup page alone or over USB), the speed unlock, measure this motor and the control modes are in
[firmware.md](firmware.md).

**What has run where.** Firmware v2 has driven the real wheel on board 2, the breadboard node: from USB, from the
setup page and from the radio. v2.12b-t91 is the version on it now. It has not yet run on a soldered node board. In
serial mode v2 answers the commands of our earlier firmware, node-test v1.6
([../firmware/baseline-v1.6/](../firmware/baseline-v1.6/)), the same way.

## 10. First run, wheel off the ground

Clamp the mount in a vise with the wheel free. Nothing may touch the tire.

**In serial mode the node stops if it receives no command line for 1 s.** Typing commands by hand in a plain serial
monitor will stop the wheel after a second. Send commands from a script that also sends `k` (keep-alive) at least every
0.5 s while the wheel runs. Our test scripts use `tools/node_serial.py` from the firmware folder, which sends `k` every
0.25 s. Pot mode, iBUS mode and the setup page have
their own stop rules.

Battery unplugged, USB in:
1. `s` prints the status. Check cap=13, duty 0, brake off.
2. `z` zeroes the count. Turn the wheel exactly 5 turns by hand. The count should change by 5 x 328 = 1640.
   Clockwise, seen from the wheel's outer face, counts up.
3. `meas` measures the speed pin at duty 0. It must say `0 rising edges ... 0.0 Hz | high in 0.00 %`.
   **Do this before every battery connection.** It is our rule since a restart once left the PWM running in the
   chip's hardware while the firmware reported duty 0: the wheel ran for 41 s until the battery plug was pulled.
   Firmware since then resets that hardware at boot and checks the pin at duty 0.

Battery on, plug within reach:
4. With the battery on, the controller powers U1. On the controller's terminals: DIR about 5 V after `dir f` and 0 V
   after `dir r`; BRAKE 0 V after `brake off` and about 5 V after `brake on`. Then `brake off` and `dir f`.
5. `p 5` asks for 5 % duty. On our 38 V pack this turned the wheel at about 0.41 turns/s; on 53 V about 0.64. Forward
   (`dir f`) counts down. `x` stops at once.
6. `brake on` then `brake off`: with the brake on, the wheel is hard to turn by hand. From speed, our brake stopped
   the wheel in about 0.2 s.
7. `v 0.3` runs the speed loop at 0.3 turns/s. On our breadboard node it held within 0.3 %. `x` to stop.

Things to know:
- The default gains (set C) were tuned on a pack of about 38 V. On a 48 V LiFePO4 pack load the preset D48
  (`preset load D48`, or on the setup page): set C scaled for about 53 V.
- The speed loop is limited to 3 turns/s in firmware, and the duty cap comes back at 13 % or less after every start,
  unless the speed unlock is on (see [firmware.md](firmware.md)).
- The controller locks itself off after about 8 s stalled at a low duty, until the duty returns to 0. The firmware
  works around it, but a wheel held still under power will stutter.
- The commands `R`, `panic`, `wdt`, `iwdt` and `faulttest` restart or upset the chip on purpose, for tests. Battery
  off only.
- A reversal at speed overshoots by about 50 to 60 % with our gains. This is open.
- Watch the controller's heatsink. In our hand-drag runs on 53 V (2 minutes each) it went from about 21 °C to 35 °C.
  The motor stayed cool. We have no current or torque measurement yet.

## 11. Wi-Fi setup page (optional)

The node can open its own Wi-Fi network for a settings page. It never joins another network.

- With the wheel stopped, hold the BOOT button about 3 s, or send `wifi on`. The LED blinks slowly while setup mode
  is on and fast while a device is connected.
- The network name is made from the node's machine name, position and the last four characters of its chip ID. The
  password is `hovernode` unless someone has changed it; holding BOOT 10 s puts it back. See
  [firmware.md](firmware.md).
- Join that network and open `http://192.168.4.1/`. The page needs nothing from the internet.
- Setup mode ends after 300 s with no page activity (adjustable), on another long press, on `wifi off`, or with the
  page's End setup mode button.
- The page has Basic and Advanced settings with an explanation for each, presets, settings download and upload, and
  a drive panel. Driving from the page stops the wheel if the page's heartbeat is missing for 500 ms. Its top speed
  is 0.5 turns/s by default.

Used from a Windows PC's browser. Known so far:
- About 2 to 3 s after a Windows PC joins, Windows checks for internet, fails, and the browser drops its connections
  for up to about 2 s. Arming the drive in that window gets it stopped. Wait a few seconds after joining.
- The radio runs at 8.5 dBm: at full power our PC could not hear the board while the motor pins were at their idle
  levels. The cause is not known.
- The page has been used from a PC browser across the room. Its range at 8.5 dBm and a poor link are not measured.

## 12. Drive it by radio (optional)

Wheel off the ground for all of this. Full details in [radio.md](radio.md).

1. Wire the FS-A8S receiver to JS (step 8). Use an FS-A8S, **not an FS-iA6B**: the FS-iA6B keeps sending its last
   command for ever when the transmitter dies.
2. Bind it. Its light goes to a slow flash: that is success, even though the transmitter still says "RX binding".
   Restart the transmitter normally, with every switch up; the receiver's light goes solid.
3. On the node: `mode ibus`, `ibus_range 7` (the 3-position switch), `side` and `fwd_dir`. Save. End setup mode:
   while it is on, the radio is ignored.
4. Switch A (left outer) **down is enabled**. With the right stick at centre the node arms. Try each speed range.
5. Check the stops: switch A up stops the wheel at once; switching the transmitter off stops it about 0.7 s later.

## What is still open

- Solder and test the v1D board; the buck; the board stack and its printed sleeves and shims; an enclosure.
- Fit and test the light shield (torch test without and with it).
- Firmware v2 on a soldered node board; a real knob and switches in pot mode; one radio receiver feeding several
  nodes.
- A string-free print setting for the drum; the cone washers in use.
- A current sensor and a drag rig, for torque, current and heat figures. None exist yet.
- A static load test of the mount; a second motor model.
- The reversal overshoot; a hardware fail-safe for the speed line that does not depend on the processor (LK1 is
  kept for it).
