# Known issues

Everything we know is wrong, open or unproven. Figures and dates are in [test-results.md](test-results.md).

## Status in one paragraph

Firmware v2.12b (build v2.12b-t91, 2026-12-20) runs on one real wheel: the breadboard node driving one hub motor on
a clamped bench mount, wheel off the ground, from USB, from the setup page and from a FlySky FS-A8S receiver. Four
more boards are flashed with the same firmware for a four-wheel skid-steer robot that has not been built or driven.
No node PCB has been assembled. No node has driven a wheel on the ground or under a real load. Only one motor has
run above 3 turns/s, and only one motor has been through "measure this motor". The light shield and the look-alike
sensor modules are untested. Nothing measures current or heat.

## Safety

### A loose ground can make the wheel creep or start by itself

It happened four times on the breadboard (twice on 2026-12-06, once on 2026-12-07, once on 2026-12-15). The firmware
was at duty 0 each time.

- With a breadboard ground jumper loose, the wheel crept at up to 0.15 turns/s. When the jumper was pulled, the
  wheel spun about 35 turns. On 2026-12-15 loose jumpers let the wheel turn about 1.6 turns at up to 0.4 turns/s.
- Cause: the buffer chip (U1) was powered from the controller's 5 V, but its ground went through that one jumper.
  With no ground, its speed output floats up, and the controller reads that as speed.
- The speed line does not fail to zero.
- A soldered PCB makes a loose wire less likely. It does not remove the failure.
- Not done yet: a fail-safe that holds the controller's speed input at zero when U1 or its ground is lost. Two ideas,
  both untested: a pull-down at the controller end strong enough to beat a floating U1 output; or the brake on by
  default (the controller gives BRAKE priority over speed, tested at 5 % duty only).

What to do now: short, solid ground between the node and the controller. Wheel off the ground for every first run.
Battery plug or breaker in reach. Measure the speed pin at duty 0 (`meas`) before every battery connection.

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

### Opening the USB port can restart the node

The ESP32-S3's built-in USB serial restarts the chip when the host's DTR and RTS lines take a certain combination.
The node cannot refuse it: the S3 has no register to turn it off. A restart stops a turning wheel (and see the
0.33 s above).

- Windows: set DTR and RTS low before opening the port, and leave them low. Closing a port opened with both high
  restarted the chip twice (2026-12-15).
- Linux: a plain open, and never write DTR or RTS. The Windows rule restarted the chip at every open on a Linux
  machine (12 of 12); a plain open restarted it 0 times in 59.
- Watch the `boot=` count in the status line; a rise means the node restarted.
- Details: [node-interface.md](node-interface.md).

### Lost radio: the wheel runs on at speed for about 0.7 s

With the FS-A8S receiver, switching the transmitter off stops the wheel, but not at once. The receiver repeats its
last frame for about 0.5 s, then goes silent; the node stops 0.2 s after the last frame (`ibus_timeout_ms` 200).

- On the bench wheel at 0.25 to 1.05 turns/s: duty 0 came 0.72 to 0.74 s after the last changed frame, and the wheel
  was still 0.76 to 0.87 s after that. At 1.05 turns/s that is about 1.2 turns, about 0.6 m of tread (2026-12-19).
- At 16 turns/s (speed unlocked, free wheel): about 14 turns, about 7 m of tread, before the wheel stopped
  (2026-12-20). A loaded robot on the ground would go further.
- No warning comes first: the signal-strength channel (14) and the lost-link bits stay normal up to the last frame.
- A rule that treats identical frames as a lost link at speed was looked at and not built: live frames from a
  stick held at full were byte-identical for up to 2.7 s, so it would stop a healthy drive.
- Not tried: losing the link by distance, or a dying transmitter battery.
- Keep top speeds modest until a machine has been driven by hand at each speed.

### The FS-iA6B never reports a lost transmitter

With its transmitter off, the FS-iA6B repeats its last frame for ever (seen many hours later, with the enable switch
still reading on). A failsafe set in the FS-i6X transmitter did not show in its iBUS frames. The only stop is the
node's frozen-radio rule: frames identical for 3 s while a stick asks for motion. On the bench wheel that was duty 0
at 3.0 s and still at 3.8 s, about 1.5 m at 1 turn/s. At neutral nothing is recorded at all.

**Do not use the FS-iA6B for a robot, and never for handing the wheels to a computer** (radio-to-USB handover): while
USB drives, the frozen rule has no stick to watch, and only the computer's own 1 s watchdog stops the wheel. Use the
FS-A8S or another receiver that stops sending when the link is lost. See [radio.md](radio.md).

### Rare false radio stops are not ruled out

With the FS-A8S there were 0 false stops, but the evidence is short: about 2 minutes of driving on the simulated
wheel and about 55 s of wheel motion on the real wheel on 2026-12-19, plus short drives on 2026-12-20. A false stop is
the safe direction (the wheel stops), so it is a nuisance question, not a safety one.

### The controller's brake is all or nothing, and nothing measures current or heat

Measured on the bench wheel (2026-12-20): the RioRand's BRAKE input acts 0.15 to 0.3 s after the pin goes high, then
stops a free wheel within about 0.06 s. Pulsing it does not brake part-way: there is no duty that gives a gentle
brake. So the firmware has no partial braking.

- `brake_stop_above` (off by default) puts on the full brake when the command goes to neutral or reverses while the
  wheel is faster than the setting. From 16 turns/s it stopped the free wheel in 0.39 to 0.51 s, against 1.46 to
  1.68 s on the slow-down ramp alone.
- The braking energy goes into the motor windings and the controller as heat. The RioRand is a 15 A part. The node
  measures no current and no temperature. A full brake from top speed on a loaded machine is untested.
- On a skid-steer machine, a reversal on one side brakes that side fully when this setting is on.
- Turn it on per node, starting at modest speeds, with a hand on the controllers for heat.

### A parked machine creeps on a slope

There is no position hold and no mechanical brake. `brake_mode hold` keeps the controller's brake on at neutral, but
that brake shorts the motor: it resists rolling in proportion to speed and does not lock the wheel. A machine
parked on a hill will creep down it. The default, `brake_mode stop`, brakes for 500 ms and then lets go.

### An unlocked node is fast

With the speed unlock on, the bench motor reached 16 turns/s (about 8.6 m/s of tread, free wheel) on a 36 V-class
pack. The unlock is off by default and factory settings turn it off; a locked node holds the duty cap to 13 % at boot
and every speed setting to 3 turns/s. Only one motor has been run unlocked.

### The runaway check is slower in two cases

The loop's runaway check (fault code 3) was redrawn in v2.12 so that a wheel slowing toward a lower target is not a
fault. A reversed encoder and a loop feeding itself trip as fast as before. Two cases are now slower, by design:

- a controller that keeps a wheel turning at duty 0, just after the loop drove that way: caught up to about 300 ms
  later (the controller answers the speed input late, so a wheel keeps gaining for a moment);
- a controller holding speed at duty 0 with nothing gaining: about 400 ms to trip (the old rule took 15 ms).

### The controller locks itself off after a stall

The RioRand latched off with the wheel held at 3 % to 8 % duty: never within 2 s, always by 8 s (shortest 2 to 4 s
at 4 %). Duty 0 clears it. The firmware drops the duty to 0 for 60 ms after 1500 ms with drive and no encoder count
(settings `lgp`, `lgd`, `lgw`). Our explanation of the latch is not proven in every detail. A loop that sits near
zero duty for a long time could trip it.

Unexplained, 2026-12-15: on the second motor the wheel did not turn at all up to 8 % duty, twice, after a slow
open-loop start search, until the battery was unplugged and plugged in again. The same search later that day, twice,
did not reproduce it. Cause unknown. If it happens, meter the controller's 0-5V terminal with 5 % commanded before
touching anything.

### DIR flips at speed are harsh

A DIR flip at duty stops the wheel in about 10 ms: the controller drives against the motor. That likely means a large
current spike. It was not measured. Flipping through the brake takes about 200 ms more and is gentler. Firmware v2's
pot and radio modes ramp through zero by default; an immediate reversal is allowed only below 1 turn/s. With
`brake_stop_above` on, a reversal above that speed brakes to a stop first; the motor is never driven against its
turning.

## Electronics and PCB

### v1D: not built, not test-fitted

No v1D board has been assembled, powered or fitted to a controller. Everything below about v1D comes from the design
files and the board maker's review, not from a built board.

### v1D: a bottom-layer 5 V track 0.16 mm from the board edge

One bottom-layer track (the 5 V feed from D1 to the ESP32's 5 V pin, 0.4 mm wide, about 8 mm long, near the top
edge) has copper only 0.16 mm from the board edge. A top-layer ground track is 0.287 mm from the right edge. The
usual fab minimum is 0.2 mm. The fab's review passed it.

- On a v1D board: look at the top edge of the bottom side for bare copper. Meter D1's cathode to the ESP32's 5 V pad.
- **A bare v1D board edge must never touch a metal frame or any metal.** Mount it on standoffs with clearance all
  round, or insulate the edge.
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

Firmware v2's pot mode and radio mode use pins that v1D also brings out for other jobs. **Pot mode takes over the
temperature header (JT) and the I2C header (JX)**, so a node in pot mode has no temperature sensor and no I2C.

| Pin | Firmware v2 | v1D net |
|---|---|---|
| GPIO2 | pot wiper (internal pull-down) | TEMP header JT, with R6 4.7 kΩ pull-up to 3.3 V |
| GPIO1 | pot mode's enable switch (since v2.11; GPIO9 before) | breakout row BL pin 3 only, no connector |
| GPIO11 | pot mode's forward/reverse switch | I2C header JX (SDA) |
| GPIO12 | pot mode's brake button | I2C header JX (SCL) |
| GPIO13 | iBUS receiver input | servo header JS signal |

- **Leave R6 off if a pot goes on JT.** With R6 fitted, a broken pot wiper would read near full throttle instead of
  zero. R6's pull-up also makes a 10 kΩ pot read non-linearly.
- Since v2.11 pot mode no longer uses GPIO9, so pot mode and a future CAN link on GPIO9/GPIO10 do not clash.
- Pot mode has never been tried with a real pot or real switches, on any board. Radio mode on GPIO13 has run on the
  breadboard node only.
- The next board should give pot mode its own connector.

### Receiver signal voltage

ESP32 pins are 3.3 V only. The FS-A8S's i-BUS wire measured 3.3 V. Measure any other receiver's signal before
connecting it. Power the receiver from one node only; never join the 5 V pins of several nodes.

## Encoder

### Strong light upsets the count; the light shield is untested

A bright torch on the sensors gave 1506 A and 983 B edges in one turn and a net count of +275 instead of +328
(2026-12-01). Normal room lighting was fine. A printed light shield (v1, black PETG) is designed. It has not been fitted
or tested. Until it is, keep strong light off the sensors.

### The look-alike sensor pack is unmeasured

All tests used one brand of slotted sensor module. A second, look-alike pack is bought and not measured. Check the
mounting hole spacing (21.0 mm), the slot (6.03 mm) and the tower height (8.38 mm) against the printed holder before
use, and do a hand count (328 per turn). Wire by the printing on the module, not by pin position.

### Print the drum opaque; strings cost counts

Translucent PETG does not block the beam. Black PETG works with no paint. Print drums one at a time: strings across
the slots cause lost counts. On one printer at 230 °C (its lowest PETG setting) the drum strung between the slots and
had to be cleared by hand; a retraction change has not been tried yet.

### Drum variant B: fits, cone washers unchecked

Motors with the 115 mm cover-screw circle need drum variant B. One variant B drum was printed and fits. Its pads
pucker into the cover's countersinks when the screws are tightened; printed cone washers are meant to fill them. Their
fit has not been checked, and the cover's countersink has not been measured. Variant B has not been run under power.

### Gains depend on the motor and the pack voltage

The speed loop's feed-forward and dead band change with the pack voltage (speed scales about 1.4 times from 38.5 V to
53 V) and with the motor: the second motor turns about 1.7 times as fast as the first for the same duty. "Measure this
motor" proposes gains for the motor fitted, at the pack voltage of the day; measure again after a pack change.

## Motion

### "Measure this motor" tried on one motor only

It has run on one real motor (2026-12-20). Its kp, ki and kv came within 7 % of a hand-scaled set (d0 0.91 against
0.78), and the motor held speed as well on them. On the simulated wheel it matched set C within about 2 %. It has not
met a motor with a different winding, wheel or weight, a pneumatic or wide wheel, or a loaded wheel.

### The speed runs about 1 % fast

On the bench motor the loop held speed 0.6 % to 1.6 % above the target by position, at 3, 8 and 16 turns/s
(2026-12-20). The speed reading itself was fixed in v2.12 (before, the error was 1.5 % to 2.6 %). What is left comes
from the loop: the measured feed-forward runs about 1 % high, and the integral bleed (25 per second outside
0.03 turns/s) keeps the integral near zero, so nothing pulls it back. Accepted for now.

### The slow-down ramp runs long at top speed

With the ramp alone (`brake_stop_above` off) and `ramp_down_s 1.33` at a top speed of 16 turns/s, letting go took
1.46 to 1.68 s to still, about 20 % longer than the setting. Probably the controller's lag. Not looked into.

### Above 3 turns/s: one free wheel only

Closed loop has run at 3, 5, 8, 12 and 16 turns/s on one motor, on a free wheel, a few seconds per step. Nothing above
3 turns/s has run with a load, on the ground, or on another motor. 16 turns/s needed 82 % to 87 % duty on that pack,
so there is little headroom left for a load at that speed.

### Reversal overshoot about 40-60 %, not solved

A closed-loop reversal from 0.2 to -0.2 turns/s overshoots 49 % to 56 % at 38.5 V (set C) and 60 % at 53 V (D48) on
the first motor. From 1 to -1 turns/s: 58 % and 51 %. The second motor: 42 % to 47 % at 1 turn/s. The classic bench
board with set B overshot 36 %. Higher kp did not help. Open-loop DIR flips at duty overshoot less (about 9 % to 32 %)
but are harsh (above).

### Overshoot after a brake is let go

After a BRAKE press is let go with `brake_release resume`, the wheel overshoots its target by 16 % to 32 % for about
0.15 s (0.25 turns/s target, 2026-12-17). Loop tuning; not changed.

### Slow speed

Below about 0.05 turns/s (28 mm/s) the wheel stick-slips. The controller's speed input has a dead band (1.0 % to
2.25 % depending on board, motor and pack), so the smallest output is never truly small. On the second motor 2 % duty
started the wheel 10 times in 10, 1.5 % only 6 in 10 (open loop). A position hold creeps 1 to 2 counts either side.
Small fast back-and-forth moves overshoot (±5 counts at 4 Hz ran at about twice the size).

### Duty 0 is not a free coast

The controller slows the wheel itself at duty 0 (up to about 23 turns/s²). There is no true freewheel mode.

### No load figures

No torque, current or power figure exists. The longest loaded run was 2 minutes with a block of wood held by hand.
Thermal capacity is not proven. No node has driven a wheel on the ground. A current sensor and a repeatable drag rig
are needed before real load tests, hard braking at speed on a loaded wheel, or full-speed reversals.

### Batteries

One of our two 36 V hoverboard packs cut its output under load five times (about 1 V at the controller with the pack
still plugged in). The other never did. A pack that cuts out mid-run looks like a node fault. The firmware latches
a loop fault and refuses to restart the loop until it is cleared. The pack voltage was not metered for the runs of
2026-12-19 and 2026-12-20. A machine with two packs needs their negatives bonded with a proper wire.

## Firmware v2

### What has not been tested on real hardware

Firmware v2 has driven one real motor on the breadboard node (2026-12-15 to 2026-12-20). Not tested:

- a node PCB, or any node on a moving machine; four nodes together;
- a real pot and real switches in pot mode;
- radio range, and losing the link by distance;
- a real weak Wi-Fi link, and Wi-Fi range;
- the four robot boards on a motor: each was checked on USB only, and each one's forward direction is a guess until
  its wheel turns.

### The setup page from a distance

On 2026-12-19 a PC about 3.7 m from the node joined its network, but the page would not load: signal 47 %, and 6 of
10 small pings lost. The next day the page loaded and worked, also with the transmitter switched on beside the node.
Why it failed is not known. The access point runs at 8.5 dBm (at 20 dBm a PC did not hear one board at all; cause
unknown). Range is not measured. If the page will not load, move the computer closer.

### The default setup password is public

Since v2.11 the setup network's default password is `hovernode`. Anyone in range can join while setup mode is on.
Setup mode starts only with the BOOT button held 3 s (or a command over USB), ends on an idle timeout, and the radio
is ignored while it is on. Change the password on the page if that is not enough. BOOT held 10 s puts the default back.

### The first seconds after a PC joins the setup network

About 2-3 s after a Windows PC joins the node's network, Windows reports a network change. About 1 s later the
browser drops all its connections and sends nothing for 1.3 s to 1.9 s. If the wheel is being driven from the page
then, the node's 500 ms dead-man stops it. That is the safe outcome, but it ends the drive.

- Firmware v2.3: the page waits for a steady link before ARM. ARM is refused until the link has been live for 6 s
  without a break, with a countdown. Two join-then-drive runs of 40 s each had no heartbeat stop (simulated wheel;
  [test-results.md](test-results.md#firmware-v23-december-2026)). A break while driving still stops the wheel,
  which is the point of the dead-man.
- A phone or another computer will have its own version of this. Not tested.

### USB output: whole lines, sometimes late

Since v2.10b the status lines (`R`, `s`, `input`) go out whole or not at all, and none was lost in a 32-minute idle
soak or a 150 s load test. What a program reading the port must still allow for:

- At idle about 1 line in 20 to 35 arrives about 2 s late, together with the next one. Judge freshness by `ms=`.
- A port opened on a running node can start in the middle of a line. Throw away everything up to the first line end.
- After the port has been closed a while, the first lines can be up to about 70 s old.
- Match every line against its full pattern and drop what does not match.

### Smaller firmware v2 items

- Turning the access point off prints one error line from the Wi-Fi driver (`netstack cb reg failed`). Wi-Fi came
  back normally every time.
- The stall guard settings (`sgp`, `sgv`, `sgd`) are not saved: every boot starts at 10 % / 0.2 turns/s / 500 ms.
- With the speed unlock off, the duty cap comes back at 13 % or less at every boot. The saved value is kept, so
  turning the unlock on brings it back.
- No update over Wi-Fi. The flash layout keeps a second app slot for it.
- Not built: CAN (GPIO9, GPIO10 and the JCAN header are kept for it), and joining a lab Wi-Fi network: the node is
  only ever its own access point, in setup mode.
- Driving from the page costs about 10 % more speed error than USB, and the odd 12-13 ms control tick (simulated
  wheel).

## Closed or changed since 2026-12-10

| Item | Now |
|---|---|
| Firmware v2 proven only on a simulated wheel | Runs on a real wheel since 2026-12-15 (see above for what is still untested) |
| Closed-loop speed limited to 3 turns/s | Lifted behind the speed unlock (v2.11); run to 16 turns/s on one free wheel |
| The FS-iA6B cannot report a lost transmitter | Not fixable in the node. The FS-A8S is the receiver to use: it stops sending and the node stops |
| iBUS receiver voltage not measured | FS-A8S i-BUS wire measured 3.3 V |
| The S3's USB serial drops characters | Lines go out whole or not at all (v2.9, v2.10b); 0 torn under load. A 0 ms USB write timeout had also let one write block the main loop for 11.3 s with the port closed; now 5 ms |
| A status poll kept a wheel running | Since v2.8 only `k` and motion commands feed the 1 s USB watchdog |
| End setup mode while driving delayed the brake about 160 ms | Fixed in v2.3; on the real wheel (v2.4) the brake came on 4 ms after the stop |
| The page's End setup prompt stopped the heartbeat | No browser pop-ups since v2.4: a second press confirms |
| Pot mode's enable and CAN both on GPIO9 | Pot enable moved to GPIO1 (v2.11) |
| The loop's speed reading read 0 now and then at speed, and the loop ran about 2 % fast | Fixed in v2.12; about 1 % remains (above) |
| The runaway check tripped on a slowing wheel and on quick stick rocking | Redrawn in v2.12 and v2.12a; no trips in the 2026-12-20 recheck |
| Slow-down far too slow at high top speeds | Ramps are now seconds to and from top speed (v2.12); `brake_stop_above` (v2.12a, v2.12b) |
| The LED showed red for green | Colour order fixed (v2.11b) |
| A setup password made per chip, read from USB | Default `hovernode` (v2.11); BOOT held 10 s restores it |

## Planned next board

Not started; waits for the v1D boards to be built and tested.

- Same outline and mounting holes as v1D.
- Surface-mount resistors, capacitor, diodes and buffer, fitted by the board maker.
- ESP32-S3 SuperMini still hand-soldered on its castellated edges. Terminal blocks and headers still through-hole.
- CAN transceiver on the board.
- Pull-up on U1's OE1. Series resistors on U1's inputs. M2.5 corner holes. Wider servo 5 V track. Diode cathode
  marks. The 0.25 mm edge keep-out of v1E. A connector of its own for pot mode.
