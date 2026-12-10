# Known issues

Everything we know is wrong, open or unproven. Figures and dates are in [test-results.md](test-results.md).

## Status in one paragraph

One prototype node has run on a breadboard at 38.5 V and 53 V on firmware node-test v1.4 to v1.6. The node PCB (v1D)
is made but not yet assembled or tested. Firmware v2 (settings file, pot and iBUS modes, Wi-Fi setup page, bench
drive) has run only on a bare board against a simulated wheel. The light shield is untested. The look-alike sensor
modules are unmeasured. There is no torque or current figure. Closed-loop speed is limited to 3 turns/s.

## Safety

### A loose ground can make the wheel creep or start by itself

It happened three times on the breadboard (twice on 2026-12-06, once on 2026-12-07). The firmware was at duty 0 each
time.

- With a breadboard ground jumper loose, the wheel crept at up to 0.15 turns/s. When the jumper was pulled, the
  wheel spun about 35 turns.
- Cause: the buffer chip (U1) was powered from the controller's 5 V, but its ground went through that one jumper.
  With no ground, its speed output floats up, and the controller reads that as speed.
- The speed line does not fail to zero.
- A soldered PCB makes a loose wire less likely. It does not remove the failure.
- Not done yet: a fail-safe that holds the controller's speed input at zero when U1 or its ground is lost. Two ideas,
  both untested: a pull-down at the controller end strong enough to beat a floating U1 output; or the brake on by
  default (the controller gives BRAKE priority over speed, tested at 5 % duty only).

What to do now: short, solid ground between the node and the controller. Wheel off the ground for every first run.
Battery plug or breaker in reach.

### LK1 open leaves the speed output undefined

On v1D and v1E, LK1 ties U1's output-enable pin (OE1) to ground. With LK1 open, OE1 floats: there is no pull-up. The
speed output is then undefined, not off. **Every board needs LK1 closed** (wire link, or header with a glued
jumper cap). A pull-up on OE1 is planned for the next board.

### The speed PWM survives a restart, and runs on during a hang

Tested on board 1 (bare) on 2026-12-04:

- After a software restart, a crash or a watchdog reset, the speed pin kept putting out the old PWM for about 0.33 s,
  until the new firmware drove it low.
- In a hang, the PWM hardware runs on with no CPU. It stopped only when the chip's watchdog fired: up to about 5.5 s
  in total for the task watchdog.
- The firmware's 1 s command watchdog is software and cannot help in a hang.
- Fixed: the PWM module is reset at every boot, and the pin is read back at duty 0. Before that fix a restart left
  50 % in the PWM channel with the firmware reporting duty 0, and the wheel ran 41 s on the classic bench board.
- Not fixed: the 0.33 s at restart and the run-on during a hang. Options, none chosen: a hardware "alive" signal
  that a steady PWM cannot fake; a shorter watchdog on the main loop; stopping the PWM in a crash handler.

### The controller locks itself off after a stall

The RioRand latched off with the wheel held at 3 % to 8 % duty: never within 2 s, always by 8 s (shortest 2 to 4 s
at 4 %). Duty 0 clears it. The firmware drops the duty to 0 for 60 ms after 1500 ms with drive and no encoder count
(settings `lgp`, `lgd`, `lgw`). Our explanation of the latch is not proven in every detail. A loop that sits near
zero duty for a long time could trip it.

### DIR flips at speed are harsh

A DIR flip at duty stops the wheel in about 10 ms: the controller drives against the motor. That likely means a large
current spike. It was not measured. Flipping through the brake takes about 200 ms more and is gentler. Firmware v2's
pot and iBUS modes default to ramping through zero; an immediate reversal is allowed only below 1 turn/s.

## Electronics and PCB

### v1D: a bottom-layer 5 V track 0.16 mm from the board edge

One bottom-layer track (the 5 V feed from D1 to the ESP32's 5 V pin, 0.4 mm wide, about 8 mm long, near the top
edge) has copper only 0.16 mm from the board edge. A top-layer ground track is 0.287 mm from the right edge. The
usual fab minimum is 0.2 mm. The fab's review passed it.

- On a v1D board: look at the top edge of the bottom side for bare copper. Meter D1's cathode to the ESP32's 5 V pad.
- If that track is cut, the ESP32 is still fed through D2 from the external 5 V supply.
- **Fixed in v1E** (0.25 mm keep-out along every edge; smallest copper-to-edge 0.35 mm). **v1E has not been
  manufactured.**

### No cathode marks on the diodes

The v1D silkscreen has no cathode band for D1 and D2. The pin labels are thin and may not print well. Build from the
board picture. Use 1N5817, 1N5818 or 1N5819 only (not 1N400x).

### Brake input: fit R3 or R5, never both

BRKIN has two footprints: R3 (pull-down, brake off by default, the tested choice) and R5 (pull-up, brake on by
default). R5 goes to the ESP32's 3.3 V, so it holds the brake only while the ESP32 has power and is not driving the
pin. It does not hold the brake with the ESP32 unpowered.

### No series resistors on U1's inputs

With the battery off and the ESP32 on USB, GPIO7 fed the unpowered U1 and the controller's 5 V side through U1's
input. The DIR read-back was wrong on reverse-to-forward in that state only. It was clean with the battery on.
Harmless on the bench. Series resistors are on the next-board list.

### Other v1D limits

- The servo header's 5 V track is 0.4 mm wide (about 1 A). A stalled servo may need its power wired separately.
- The 3.81 mm pluggable terminal and the JST-XH sensor headers have not been test-fitted on the board.
- The controller's short hole spacing was measured as 36 to 37 mm. The 3.6 mm holes cover both.
- Some silkscreen text sits under the controller connector and will be hidden.
- The stack sleeves (18.5 mm) and the 5 mm gap shims for mounting the board on the controller are not designed yet.

### Firmware v2 pins share board nets

Firmware v2's pot mode and iBUS mode use pins that v1D also brings out for other jobs:

| Pin | Firmware v2 | v1D net |
|---|---|---|
| GPIO2 | pot wiper (internal pull-down) | TEMP header JT, with R6 4.7 kΩ pull-up to 3.3 V |
| GPIO9 | enable switch | CAN header (CAN TX) |
| GPIO11 | forward/reverse switch | expansion header (SDA) |
| GPIO12 | brake button | expansion header (SCL) |
| GPIO13 | iBUS receiver input | servo header signal |

- **Leave R6 off if a pot goes on JT.** With R6 fitted, a broken pot wiper would read near full throttle instead of
  zero.
- Pot mode and CAN cannot both use GPIO9. CAN is not in the firmware yet.
- None of this has been tried on a real board.

### iBUS receiver voltage

ESP32 pins are 3.3 V only. Measure the receiver's iBUS signal voltage before connecting it. Not done yet.

## Encoder

### Strong light upsets the count; the light shield is untested

A bright torch on the sensors gave 1506 A and 983 B edges in one turn and a net count of +275 instead of +328
(2026-12-01). Normal room lighting was fine. A printed light shield (v1, black PETG) is designed. It has not been fitted
or tested. Until it is, keep strong light off the sensors.

### The look-alike sensor pack is unmeasured

All tests used one brand of slotted sensor module. A second, look-alike pack is bought and not measured. Check the
mounting hole spacing (21.0 mm), the slot (6.03 mm) and the tower height (8.38 mm) against the printed holder before
use, and do a hand count (328 per turn).

### Print the drum opaque

Translucent PETG does not block the beam. Black PETG works with no paint. Print drums one at a time: strings across
the slots cause lost counts.

### Gains depend on the pack voltage

The speed loop's feed-forward and dead band change with the pack voltage (speed scales about 1.4 times from 38.5 V to
53 V). Set C was tuned at 38.5 V. D48 is set C scaled for 53 V; it held speed within 1 % but was only used for one
session.

## Motion

### Reversal overshoot 50-60 %, not solved

A closed-loop reversal from 0.2 to -0.2 turns/s overshoots 49 % to 56 % at 38.5 V (set C) and 60 % at 53 V (D48). From
1 to -1 turns/s: 58 % and 51 %. The classic bench board with set B overshot 36 %. Higher kp did not help. Not looked
into further. Open-loop DIR flips at duty overshoot less (about 9 % to 32 %) but are harsh (above).

### Closed-loop speed is limited to 3 turns/s

The firmware refuses speed-loop targets above 3 turns/s, and `speed_max` and `drive_max` stop at 3. Open loop the
wheel reached 10.67 turns/s at 38.5 V and 14.88 turns/s at 53 V, unloaded.

### Slow speed

Below about 0.05 turns/s (28 mm/s) the wheel stick-slips. The controller's speed input has a dead band (1.0 % to
2.25 % depending on board and pack), so the smallest output is never truly small. A position hold creeps 1 to 2
counts either side. Small fast back-and-forth moves overshoot (±5 counts at 4 Hz ran at about twice the size).

### Duty 0 is not a free coast

The controller slows the wheel itself at duty 0 (up to about 23 turns/s²). There is no true freewheel mode.

### No load figures

No torque, current or power figure exists. The longest loaded run was 2 minutes with a block of wood held by hand.
Thermal capacity is not proven. A current sensor and a repeatable drag rig are needed before real load tests,
braking above 6.5 turns/s, or full-speed reversals.

### Batteries

One of our two 36 V hoverboard packs cut its output under load five times (about 1 V at the controller with the pack
still plugged in). The other never did. A pack that cuts out mid-run looks like a node fault. The firmware now latches
a loop fault and refuses to restart the loop until it is cleared, after a test runner once restarted the loop into a
dead pack.

## Firmware v2

### Proven only on a simulated wheel

Everything firmware v2 adds has been tested only on board 1, a bare ESP32-S3 with nothing wired, against a software
model of the wheel and injected inputs. Not tested with:

- a motor, controller, encoder or battery;
- a real pot, real switches, a real FlySky receiver;
- the real BOOT button (only its level injected) and the LED;
- a phone as the browser;
- a real weak Wi-Fi link, and Wi-Fi range.

Board 2 (the breadboard node) still runs v1.6 and has not been moved to v2.

### The first seconds after a PC joins the setup network

About 2-3 s after a Windows PC joins the node's network, Windows reports a network change. About 1 s later the
browser drops all its connections and sends nothing for 1.3 s to 1.9 s. If the wheel is being driven from the page
then, the node's 500 ms dead-man stops it. That is the safe outcome, but it ends the drive.

- Firmware v2.3: the page waits for a steady link before ARM. ARM is refused until the link has been live for 6 s
  without a break, with a countdown. Two join-then-drive runs of 40 s each had no heartbeat stop (simulated wheel;
  [test-results.md](test-results.md#firmware-v23-december-2026)). A break while driving still stops the wheel,
  which is the point of the dead-man.
- A phone or another computer will have its own version of this. Not tested.

### End setup mode while driving delayed the brake about 160 ms

Taking the access point down held the main loop for about 160 ms. The duty was already 0, but the brake came on
about 160 ms late. Fixed in firmware v2.3: duty 0 and the brake first, the access point down after; brake on 1-6 ms
after the stop in 6 tries (simulated wheel; [test-results.md](test-results.md#firmware-v23-december-2026)).

### The S3's USB serial can drop characters

The ESP32-S3's built-in USB serial sometimes loses output when a lot is sent at once. A settings export sent as one
burst lost about half of it (the tools now read settings one key at a time), and in one test run eight characters
went missing from the middle of a result line. Nothing is lost inside the node; only what reaches the PC. Scripts
that read the serial output should expect this and ask again rather than trust one line.

### Smaller firmware v2 items

- Access point at 8.5 dBm, not 20 dBm: at 20 dBm the PC did not hear board 1's access point while the motor-control
  pins sat at their idle levels. Cause unknown. Range not measured.
- Turning the access point off prints one error line from the Wi-Fi driver (`netstack cb reg failed`). Wi-Fi came
  back normally every time.
- The stall guard settings (`sgp`, `sgv`, `sgd`) are not saved: every boot starts at 10 % / 0.2 turns/s / 500 ms.
- The duty cap comes back at 13 % or less at every boot, whatever is saved.
- No update over Wi-Fi. The flash layout keeps a second app slot for it.
- Driving from the page costs about 10 % more speed error than USB, and the odd 12-13 ms control tick (simulated
  wheel).

## Planned next board

Not started; waits for the v1D boards to be built and tested.

- Same outline and mounting holes as v1D.
- Surface-mount resistors, capacitor, diodes and buffer, fitted by the board maker.
- ESP32-S3 SuperMini still hand-soldered on its castellated edges. Terminal blocks and headers still through-hole.
- CAN transceiver on the board.
- Pull-up on U1's OE1. Series resistors on U1's inputs. M2.5 corner holes. Wider servo 5 V track. Diode cathode
  marks. The 0.25 mm edge keep-out of v1E.
