# Test results

What we measured, on what hardware, and under what conditions. Dates are the test dates (YYYY-MM-DD).

Read this first:

- **No torque, current or power figure exists.** We had no current sensor, no clamp meter and no force gauge. Load
  shows only as extra PWM duty and as temperature.
- **Two motors.** Sections 1 to 5 used motor A, the first prototype motor. From 2026-12-14 the breadboard node drove
  motor B, a second salvaged motor that turns about 1.7 times as fast for the same duty. Sections 7 to 13 are motor B.
  Only motor B has run above 3 turns/s in closed loop (with the speed unlock, firmware v2.11 and later).
- **Firmware v2 on a real motor since 2026-12-15** (section 7 on). Figures from a bare ESP32-S3 board driving a model
  of the wheel in software are marked **simulated wheel**.
- Speeds are wheel turns per second (turns/s). The m/s figures use about 0.54 m of tread per turn (1.85 turns/s
  measured as 1.00 m/s).
- One wheel turn is 328 encoder counts (82 slots, every edge of both channels). Checked by hand on both motors.
- Every wheel test was done with the wheel off the ground, the mount clamped, unloaded unless a load is described.
  No node has driven a wheel on the ground.

Firmware is described in [firmware.md](firmware.md). Open problems are in [known-issues.md](known-issues.md).

## Hardware used

| Item | What it was |
|---|---|
| Motor A | A salvaged 6.5 in hoverboard hub motor on the steel mount. Every motor test up to 2026-12-07. |
| Motor B | A second salvaged 6.5 in hub motor, clamped on a bench mount, with drum v3b (variant A, 118 mm screw circle), a RioRand and the breadboard node (board 2). From 2026-12-14. |
| Controller | RioRand ZS-X11H. Speed into its "0-5V" terminal, plus DIR and BRAKE. STOP not used. |
| Encoder | Printed drum on the hub, read by two slotted optical sensor modules (3 wires: VCC, GND, OUT; nothing adjustable). Hardware pulse counter (PCNT) in x4 quadrature, plus a software decoder on pin interrupts as a cross-check. |
| Classic ESP32 bench board | A classic ESP32 (ESP32-D0WD-V3) dev board. Speed signal 0-3.3 V PWM straight into the 0-5V terminal. Used 2026-11-29 to 2026-12-06. |
| Board 1 | ESP32-S3 SuperMini on its own, nothing wired. Used for the S3 pin tests and for firmware v2 work up to 2026-12-10. Later one of the four robot boards. |
| Board 2 | ESP32-S3 SuperMini on a breadboard with a 74AHCT125 buffer (U1). U1 lifts speed, DIR and BRAKE to 5 V. This is "the breadboard node". Used from 2026-12-06; firmware v2 from 2026-12-15. |
| Robot boards | Board 1 and three new bare ESP32-S3 SuperMinis, flashed for a four-wheel skid-steer robot. USB only, nothing wired, no motor. |
| 36 V packs | Two 10-cell hoverboard packs. Pack 1 cut its output under load (see below). Pack 2 read 36.2 V to 39.0 V. "38.5 V" below means pack 2 at 38.4 V to 39.0 V. |
| Motor B's pack | A 36 V-class pack. Metered 38.48 V and 37 V (2026-12-15) and 40.81 V (2026-12-17); given as about 38 V, not metered, on 2026-12-14; **not metered** on 2026-12-19 or 2026-12-20. |
| 48 V pack | A 16-cell LiFePO4, 50 Ah bench pack (not a vehicle pack). 53.34 V connected, 52.95 V at the end of the day. |
| Radio | FlySky FS-i6X transmitter. Receivers: FS-iA6B (2026-12-15 to 2026-12-17), then FS-A8S V2 (from 2026-12-19). iBUS into GPIO13. |
| Protection | 15 A fuse in the positive lead. The battery plug in reach as the stop. |
| Instruments | Hand-held multimeter, infrared thermometer. The firmware's own `meas` command for the speed pin (edges in 1 s, share of time high), its loop log (50 lines a second) and its raw iBUS frame dump (`ibraw`). |

The duty figures of the classic board and of the breadboard node are not the same thing. On the classic board 100 %
PWM is 3.3 V at the controller. On the breadboard node it is 5 V. One duty percent on board 2 is 1.515 times as
strong.

## 1. Encoder count tests

### 1.1 Sensor and beam checks (2026-11-29, classic board, one sensor)

- A stock 20-slot disk: 40, 42 and 44 edges on three slow hand turns (40 expected). The extra edges were real: the
  disk rocked back across a slot edge as a turn started or stopped.
- Fast hand spins: up to 330 edges/s, 0 glitches. Shortest phase seen 744 µs. Glitch filter set to 1000 ns.
- Beam clear = output high (3.3 V). Beam blocked = low.
- **Thin cardstock, translucent PETG and a plastic pen cap do not block the beam.** Metal and the stock disk do.
  The drum must be printed in opaque filament. Black PETG later proved fine with no paint.

### 1.2 First drum, slots seen through a translucent wall (2026-11-29, by hand)

- Failed. The beams read clear 78 % to 99 % of the time instead of about 50 %.
- On about one whole turn: A 60 edges, B 100 edges, where 166 each were expected.
- Quadrature did not decode: the position never moved more than ±1.
- The electronics were clean: 0 glitches, 0 skipped states.

### 1.3 Opaque printed hubs v2 and v2b, 82 slots (2026-11-30, by hand)

| Hub | A edges per turn | B edges per turn | Net count per turn (328 expected) |
|---|---|---|---|
| v2, PLA painted black, 1.5 mm | 164, 164, 165 | 170, 165, 167 | +226 to +264 |
| v2b, PLA unpainted, 3 mm | 165, 164, 164 | 165, 167, 163 | +163 to +166 |

- Each channel alone saw every slot. Quadrature lost about 25 % (v2) and 50 % (v2b) of counts.
- Cause, from the edge log: the dark pulses were too short (0.19 to 0.36 of a pitch) to overlap at the sensor
  spacing. On a lost slot, A's dark pulse ended before B's began.
- The lost slots were at fixed places on each hub, the same every turn.

### 1.4 Hub v3 on the steel mount (2026-12-01)

By hand, classic board:

- Three turns each way: +326, +328, +328 and -328, -328, -328. Out and back ended at -2 (one turn stopped a slot
  short). Rocking 20 times: net 0.
- Dark share: A 0.26 to 0.31, B 0.31 to 0.35 of a pitch.
- Fast hand spins lost counts from about 2.5 turns/s (4, 4 and 8 slots short).
- **Torch test failed.** A bright torch on the sensors gave 1506 A and 983 B edges in one turn and a net of +275
  instead of +328. Normal room lighting was fine. See the light shield in [known-issues.md](known-issues.md).

Under power, 36 V pack, classic board, 0-3.3 V PWM:

| PWM | Turns/s (from A) | m/s | A - B edges | Quadrature counts lost |
|---|---|---|---|---|
| 30 % | 1.85 | 1.00 | 0 | 0 |
| 40 % | 2.54 | 1.37 | 0 | 1.2 % |
| 70 % | 4.48 | 2.42 | 1 | 3.7 % |
| 100 % | 6.31 | 3.41 | 0 | 18.2 % |

- Position was exact up to 1.85 turns/s.
- Each channel alone still counted every bar at 6.31 turns/s.

### 1.5 Hub v3b, black PETG, wider bars (2026-12-05 and 2026-12-06)

The first v3b print had one broken bar. That costs 8 counts per turn (4 per channel), so it read 320 per turn:

- By hand: +320, +319, +320, +321, +320 and -321, -320, -320, -319, -319. Out and back ended at +1.
- Dark share: A 0.45 to 0.52, B 0.51 to 0.59.
- Under power (classic board, 36 V pack), steps from 10 % to 100 % duty: the net count matched the expected count
  within ±4 at every step, with both signs (window edges, not losses). At the top, 6.351 turns/s (3.43 m/s), net
  -9956 against 9955.6 expected.
- Whole run, about 301 turns: net -96 359 against 96 361.5 expected. 0 skipped states, 0 glitches.

The reprint with every bar whole (2026-12-06, by hand, classic board):

| Direction | Turn 1 | Turn 2 | Turn 3 | Turn 4 | Turn 5 |
|---|---|---|---|---|---|
| Clockwise | +328 | +329 | +328 | +328 | +328 |
| Anticlockwise | -329 | -328 | -328 | -327 | -329 |

- Each channel 164 or 165 edges per turn, 0 glitches, 0 skips, software count = hardware count.
- The ±1 is where each hand turn stopped against the mark.

### 1.6 Count at speed on the breadboard node (board 2)

- 2026-12-06, 38.5 V, open loop up to 10.67 turns/s: at every step the count change equalled the A + B edges within
  2, and A and B stayed within 3 edges of each other. A mark check after about 306 turns was 0.14 turn off. That
  check is approximate: we were not sure when the mark was set.
- 2026-12-07, 53 V, open loop up to 14.88 turns/s: the highest edge rate was 4882 counts/s. Every closed-loop run
  ended with 0 counts lost and 0 skipped states. Every stop test ended with 0 skips and software = hardware count.

### 1.7 Encoder self-test `enctest` (board 1, simulated wheel)

The chip drives its own encoder pins with quadrature from a timer and checks both counters against the generated
count at every stop. Nothing is wired to the pins. All figures here: **simulated wheel** (bare board, generated
signal).

| Date | Firmware | Conditions | Counts | Result |
|---|---|---|---|---|
| 2026-12-08 | v2.0 | Wi-Fi off | 2 015 986, up to 6000 counts/s, 16 stops | PCNT exact 16/16, software exact 16/16, 0 skips (simulated wheel) |
| 2026-12-08 | v2.0 | setup mode on, a PC client loading the status 1052 times and the page 15 times | 2 015 986, up to 6000 counts/s, 16 stops | PCNT exact 16/16, software exact 16/16, 0 skips (simulated wheel) |
| 2026-12-09 | v2.1 | page open and polling | 252 002, 2 stops | exact 2/2 both counters, 0 skips (simulated wheel) |
| 2026-12-10 | v2.1 + logging | setup mode on | 200 000, 2 stops | exact 2/2 both, longest loop gap 4.3 ms (simulated wheel) |
| 2026-12-10 | v2.2 | setup mode on | 200 000, 2 stops | exact 2/2 both, longest loop gap 3.2 ms (simulated wheel) |
| 2026-12-10 | v2.2 | page open and polling 182 times | 200 000 | exact 2/2 both, 0 skips (simulated wheel) |

A 172 ms loop gap reported on 2026-12-09 was a measuring error: the self-test reported the longest gap since an
earlier reset, which included starting the access point. Fixed in v2.2.

## 2. ESP32-S3 pin and restart tests (board 1, nothing wired)

2026-12-03, a self-test sketch: 31 pass, 0 fail.

- Pins for sensor A (GPIO4), sensor B (GPIO5), speed (GPIO6), DIR (GPIO7), BRAKE (GPIO8): pull-up and pull-down
  read back correctly.
- Pulse counter fed by the board itself: +4000 / 0 at 1, 10 and 50 kHz. Overflow test +80 000 exact.
- Speed PWM: 20 000 edges in 1 s at 20 kHz. Duty 25 / 50 / 75 % within 0.3 points. 0 % never high.
- 20 kHz at 11 bits is refused on the S3 with the ESP32 core's default 40 MHz crystal clock. It works on the 80 MHz
  APB clock (or at 10 bits). The firmware sets the APB clock.

2026-12-04, restarts at 50 % duty (board 1, nothing wired):

| Restart | Speed pin when setup() began | Restart to pin low | Command to pin low |
|---|---|---|---|
| Software restart | still putting out the old PWM | 0.33 s | 0.36 s |
| Crash (panic) | still putting out the old PWM | 0.33 s | 0.46 s |
| Task watchdog (hang) | still putting out the old PWM | 0.33 s | 5.49 s |
| Interrupt watchdog (hang) | still putting out the old PWM | not separable | 0.96 s at most |

- **The PWM hardware keeps running through every restart software can cause.** With a motor connected, the wheel
  would keep its last speed for that time. See [known-issues.md](known-issues.md).
- The pin was driven low 6.6 ms (soft restart) to 17 ms (panic or watchdog) after start.
- A related bug found on 2026-12-05 (classic board): after a software restart the PWM channel still held 50 %, and
  the firmware said duty 0. The wheel ran 41 s at up to 3.4 turns/s when the battery went on, until the plug was
  pulled. No damage. Fixed: the PWM module is reset at every boot, and the speed pin is read back at duty 0. Shown
  on board 2 on 2026-12-06: pin low 7.0 ms after start, then 0 Hz at duty 0.

## 3. Classic ESP32 bench board under power (2026-12-01 to 2026-12-06)

36 V packs, speed as 0-3.3 V PWM at 20 kHz into the 0-5V terminal. Firmware node-test v0 to v1.3b (the line that
led to v1.6).

### 3.1 First power (2026-12-01)

- With the ESP32's DAC at 0 V the wheel crawled at 0.07 turns/s with no command: the controller's blue trimpot feeds
  the same input. 20 kHz PWM driven hard low at 0 % stopped it at once. All later runs used PWM.
- Start and keep-turning duty: 3 % (about 0.05 turns/s).
- Top speed with a 3.3 V signal: 6.31 turns/s (3.41 m/s), unloaded.
- Undriven terminal levels with the battery on: DIR 5.04 V (pulled up), BRAKE about 0 V, STOP about 0 V. A meter's
  test current on STOP made the motor run at about 0.43 turns/s with duty 0. STOP was never used after that.

### 3.2 Low speed and dead band (2026-12-05)

| Duty | Forward turns/s | Reverse turns/s | Tread speed |
|---|---|---|---|
| 1 %, 2 % | 0 | 0 | 0 |
| 3 % | 0.071 | 0.072 | 39 mm/s |
| 5 % | 0.181 | 0.177 | 98 / 96 mm/s |
| 10 % | 0.549 | 0.541 | 299 / 295 mm/s |

- Dead band 0 to 2 %. The two directions agree within 2.5 %.
- Pack 1 cut its output under load twice this day. With a charged pack, 5 % ran about 13 % faster (65 against 57
  counts/s). The speed input behaves like a voltage command, not a held speed.

### 3.3 Reversal by DIR flip at duty, `rev` (2026-12-05)

| Duty | Turns/s before | Stop after the flip | Counts past the flip | 90 % of new speed |
|---|---|---|---|---|
| 5 % | 0.17 | 0 ms | 0 | 172 to 200 ms (limited by the measurement) |
| 10 % | 0.4 to 0.5 | 5 to 13 ms | 1 or 2 | 76 to 155 ms |
| 15 % | 0.92 | 8 to 10 ms | 2 or 3 | 52 to 60 ms |
| 20 % | 1.3 | 6 to 16 ms | 2 to 5 | 48 to 53 ms |

- The controller drives straight through a flip: no coast, no brake. Overshoot of the new speed 9 % to 23 %.
- Heatsink cool by hand after every level. No current was measured.

### 3.4 Closed loops, first tune (2026-12-05)

- Speed loop, kp 4, ki 30: steps rose in 40 to 60 ms and settled in about 200 ms. Overshoot 36 % (0.2 to 0.5
  turns/s), 19 % (0.5 to 1.0), 48 % (0.2 to -0.2).
- Lowest steady closed-loop speed: 0.05 turns/s (28 mm/s). At 0.03 and 0.02 turns/s it stick-slips.
- Position hold: hand pokes came back within ±2 counts (3.4 mm) in 0.1 to 0.5 s.
- Back-and-forth: ±20 counts at 1 Hz tracked with 3.5 mm RMS error; ±5 counts at 4 Hz ran at about twice the size.

### 3.5 Second tune, stall latch, ten-minute run (2026-12-06)

- Gain set B (kp 4, ki 60, kv 14, d0 2, integral bleed kb 25 above 0.03 turns/s). Drag at 0.3 turns/s: recovery
  to within 10 % in 180 ms (light), 200 ms (medium), 302 ms (firm). Release overshoot +13 / +10 / +25 %.
  The "firm" drag here added only about 2 % duty, much less than the hard drag of 2026-12-05 (+11.5 %).
- **The RioRand has a stall latch.** With the wheel held, it never latched within 2 s and always had by 8 s, at 3,
  4, 6 and 8 % duty. Shortest: 2 to 4 s at 4 %. Duty 0 clears it. The firmware's unlock pulse now waits 1500 ms.
- Ten minutes on pack 2 (36.21 V, part charged): 617 s, 28 legs, no fault, 0 counts lost, 0 skips. Legs without
  drag held within 1-2 % of target. Legs with hard hand drags were 1-5 % slow on average; the worst 100 ms dip was
  -83 % and every dip recovered. Heatsink "barely above tepid" by hand in a cold room. Pack voltage not read.
- Pack 1 cut out five times under load. Twice it was metered: about 1 V at the controller with the pack still
  plugged in. Pack 2 never cut out. The figures measured on pack 1 are provisional.

## 4. Breadboard node (board 2) at 38.5 V (2026-12-06)

Firmware node-test v1.4, v1.4b and v1.5, the versions before v1.6. Pack 2 at 38.4 V to 39.0 V. Speed, DIR and BRAKE
through U1 at 5 V.

### 4.1 Speed output (USB power only)

- `meas`: 25 % → 20 000.6 Hz, 24.85 % high. 50 % → 20 000.4 Hz, 49.78 %. 75 % → 20 000.4 Hz, 74.91 %. 0 % → 0 Hz.
- DIR read back as driven: high = forward (5 V at the controller), low = reverse (0 V).

### 4.2 Open loop, duty against speed

- Dead band 1.5 %, both directions, 6 of 6 tries.
- Line from 2 % to 13 %: 35.9 counts/s per 1 % above 0.94 %. Worst residual 6.2 counts/s.

| Duty | 13 % | 25 % | 40 % | 60 % | 80 % | 100 % |
|---|---|---|---|---|---|---|
| Turns/s | 1.31 | 2.64 | 4.27 | 6.42 | 8.55 | 10.67 |

- **Top speed 10.67 turns/s = 5.81 m/s = 20.9 km/h**, unloaded. 1.6 % under the straight line at 100 %. The motor
  reached no limit of its own.
- Pack 38.47 V after the 60 % step, 38.44 V after 100 %.
- Heatsink and motor cool by hand after 60 % and after 100 %.

### 4.3 Closed loop, gain set C

Set C: kp 2.6, ki 40, kv 9.1, d0 0.95, kb 25, kbe 0.03, stall unlock 1500 ms, cap 13 %.

- Step overshoot: 23 % (0 to 0.2 turns/s), 26-31 % (0.2 to 0.5), 13-22 % (0.5 to 1.0), 11-12 % (1.0 to 0.2).
- **Reversal 0.2 to -0.2 turns/s: 49 % to 56 % overshoot.** Reversal at 1 turn/s: 58 %. (Set B on the classic
  board: 36 %.) Not solved. A first scaled set gave 69 %.
- `v` 0.5 / 1 / 2 / 3 / 2 / 1 / 0.5 turns/s with the cap at 35 %: every speed held within 1 %, overshoot 10-27 %.
- `v 0.3` each way held within 0.3 % (with the first scaled set, before set C).
- The firmware of the time refused `v` above 3 turns/s, so motor A's loop was never run faster. (Firmware v2.11 and
  later allow up to 30 turns/s with the speed unlock; see section 12.)

### 4.4 Brake (firmware v1.5)

- BRAKE is active high: 0 V off, 5.016 V on (battery on, duty 0). By hand the wheel is locked with the brake on.
- Brake overrides speed: 5 % duty with the brake on for 6 s gave no motion. Higher duties with the brake on were not
  tried.

Stops from steady speed, forward, set C, unloaded:

| Duty | Turns/s | Duty 0 ("coast"): ms / counts | Brake: ms / counts |
|---|---|---|---|
| 5 % | 0.41 | 184 / 8 | 64 / 6 |
| 10 % | 0.96 | 307 / 37 | 196 / 34 |
| 13 % | 1.29 | 323 / 62 | 206 / 54 |
| 25 % | 2.63 | 534 / 235 | 229 / 132 |
| 40 % | 4.26 | 847 / 559 | 217 / 217 |
| 60 % | 6.41 | 1192 / 1121 | 221 / 310 |

- The brake stops in about 220 ms from 1.29 turns/s up to 6.41 turns/s.
- Duty 0 is not a free coast: the controller slows the wheel itself, at up to about 23 turns/s².
- `brake 500` from 5 %: stopped in about 30 ms, released at 488 ms, then no motion for 3 s. Nothing resumes on its
  own.
- Not run: brake stops from 80 % or 100 %.

Reversal through the brake (`brakerev`) against a DIR flip at duty (`rev`), three runs each:

| | Stop | 90 % of reverse speed | Overshoot |
|---|---|---|---|
| brakerev 10 % | 174-205 ms | 290-292 ms | 11.6 % every run |
| rev 10 % | 9-13 ms | 52-56 ms | 9.5-21 % |
| brakerev 13 % | 197-210 ms | 300-301 ms | 11.7-12.3 % |
| rev 13 % | 7-10 ms | 50-58 ms | 8-32 % |

A flip at duty stops the wheel in about 10 ms because the controller drives against the motor. That likely means a
large current spike. It was not measured.

### 4.5 Loose ground (2026-12-06)

With the firmware at duty 0 and the battery on, a loose breadboard ground jumper made the wheel creep (509 counts, up
to 0.15 turns/s). When the jumper was pulled, the wheel spun about 35 turns. With U1 powered and its ground lost, its
speed output floats up. See [known-issues.md](known-issues.md).

## 5. Breadboard node (board 2) at 53 V (2026-12-07)

Firmware node-test v1.6. 16-cell LiFePO4 pack, 53.2 V by meter before, 53.34 V connected, 52.95 V at the end.

- Controller 5 V pin on 53 V: 5.027 V. No heat found at idle.
- At the first connect the wheel crept at duty 0 until both breadboard ground jumpers were pressed home. This was the
  third time on the breadboard.

### 5.1 Open loop, duty against speed

| Duty | 53 V turns/s | 38.5 V turns/s | Ratio |
|---|---|---|---|
| 5 % | 0.639 | 0.44 | 1.45 |
| 10 % | 1.384 | 0.99 | 1.40 |
| 13 % | 1.831 | 1.32 | 1.39 |
| 25 % | 3.72 | 2.64 | 1.41 |
| 40 % | 5.99 | 4.27 | 1.40 |
| 60 % | 8.96 | 6.42 | 1.40 |
| 80 % | 11.93 | 8.55 | 1.40 |
| 100 % | 14.88 | 10.67 | 1.39 |

- Line: 49.0 counts/s per 1 % above 0.72 %. Dead band 1.0 %, 6 of 6 tries.
- **Top speed 14.88 turns/s = 893 rpm = 8.1 m/s = 29 km/h**, unloaded, still on the straight line.

### 5.2 Closed loop, gain set D48

D48 is set C scaled by 38.5 / 53.34: kp 1.88, ki 28.9, kv 6.57, d0 0.69. It was used for the session and not saved.

- Steps 0.2 / 0.5 / 1 / 2 turns/s: overshoot 17 / 30 / 19 / 12 %. Every speed held within 1 %. No oscillation.
- **Reversals: 0.2 to -0.2 turns/s 60 %, 1 to -1 turns/s 51 % overshoot.** The same open problem as at 38.5 V.
- At 1 turn/s: `rev` stopped in 8-14 ms, 90 % of reverse speed in 50-54 ms. `brakerev` stopped in 179-193 ms, 90 % in
  287-292 ms. Overshoot about 10 % each.

### 5.3 Brake stops (never from above 6.5 turns/s)

| Speed | Duty 0: ms / counts | Brake: ms / counts |
|---|---|---|
| 1.98 turns/s | 396 / 134 | 204 / 95 |
| 4.01 turns/s | 744 / 486 | 203 / 210 |
| 5.96 turns/s | 1030 / 964 | 202 / 309 |

### 5.4 Loaded blocks

The load was a piece of wood pressed by hand on top of the tire. There was no strap or scale, so there is no force,
torque or power figure. Load shows only as duty above the no-load duty at that speed (14.0 % at 2 turns/s, about
20.8 % at 3 turns/s). Closed loop, set D48, 2 minutes per block.

| Block | Speed | Drag | Extra duty | Speed under load |
|---|---|---|---|---|
| 1 | 2 turns/s | light | +3 to +6 % | 3-4 % under target |
| 2 | 2 turns/s | firmer, in bursts | up to +11 % (24.7 % for 10 s, peak 27 %) | 3-4 % under target |
| 3 | 3 turns/s | firm throughout | +4 to +7 % (peak 30.4 %) | 3-4 % under target |

Temperatures by infrared thermometer:

| After | Heatsink | Motor near axle | Axle | Motor far side | Pack |
|---|---|---|---|---|---|
| block 1, 60 s | 22 °C | 20.4 °C | - | - | case 15 °C |
| block 1 | 28.9 °C | 20.7 °C | 18-19 °C | 17 °C | 53.09 V |
| block 2 | 31 °C | 20 °C | 18.5 °C | 17.4 °C | 53.03 V |
| block 3 | 34-35 °C | 21 °C | 19.5-20 °C | 19 °C | 52.95 V |

- The controller heatsink is the part that warmed: about 13 °C over 6 minutes of hand load. The motor did not warm.
- Block 3 ended the loading: the wood charred. That is about the most friction one hand can hold safely.
- 2 minutes is short. Thermal capacity is not proven.
- The first try of block 1 stopped at 60 s: the PC logger stopped sending keep-alives and the firmware's 1 s command
  watchdog zeroed the duty, as designed.

### 5.5 Stall guard (firmware v1.6)

- Battery off, guard at 4 %: `p 5` tripped it after 0.88 s (0.4 s ramp + 500 ms) and held the duty at 0.
- It never tripped in the loaded blocks, because the wheel never stalled.
- It was not tested against a real stall on the battery.

## 6. Firmware v2 on board 1 (simulated wheel)

Every figure in this section: **simulated wheel**. Board 1 had nothing wired. Inputs (pot, switches, receiver
frames, BOOT button) were injected in software unless stated. See [firmware.md](firmware.md) for the simulated wheel
and the inject commands.

### 6.1 Settings file and v1.6 commands (2026-12-08, v2.0)

- Host tests on the PC: 100 pass, 0 fail.
- `cfg selftest` on the board: 13 pass, 0 fail (JSON round trip of every key, bad values refused, corrupt file,
  schema upgrade, import of the v1.6 saved set).
- Board test run: 23 pass, 0 fail. Includes: a settings file cut in half → next boot runs on defaults and keeps the
  bad file; `cfg set` + `cfg save` survive a restart.
- Simulated wheel: speed step 0.5 → 1.0 turns/s (means 0.501 / 0.979), brake from 1 turn/s stops in 16 counts, forced
  stall → stall guard 1.49 s after the target (simulated wheel).
- Every v1.6 serial command run again on v2: 62 exact, 4 same apart from numbers, 6 differ. All 10 are expected
  (set C gains in the status, the settings file named instead of "defaults", the wording of `load` and `erase`).

### 6.2 Pot and iBUS modes, safe start (2026-12-08, v2.0)

Test run: 36 pass, 0 fail (simulated wheel, injected inputs).

- Pot at half → 0.50 turns/s, ramp 1 turn/s² (simulated wheel).
- Bare pins: the pot pin with its internal pull-down reads 0 (a broken wiper means stop). Brake input open → brake.
  Enable open → not enabled.
- Safe start: pot at half when enabled → stays stopped until the pot goes to neutral. The same after a brake stop,
  after a mode change, and after iBUS frames come back with the throttle up.
- Reversal from -0.5 to +0.5 turns/s, each behaviour (simulated wheel):
  - ramp: crosses 0 at 0.70 s, 90 % at 1.21 s;
  - brake: still after 296 ms, 90 % at 1.30 s;
  - immediate: 90 % at 0.73 s;
  - immediate with a 0.3 turns/s limit: ramps, flips at 0.26 turns/s, 90 % at 1.18 s.
- iBUS, injected frames: throttle 1750 µs → 0.50 turns/s. Steering 1750 µs, gain 0.5, left side → 0.75 turns/s.
- **Frames stop → STOP 196 ms after the source stopped** (last good frame 203 ms old; timeout 200 ms). Bad checksums →
  STOP after 32-35 ms (5 in a row). Failsafe value (throttle 900 µs) → STOP in 2-4 ms. (Simulated wheel.)
- Not tested: a real pot, real switches, a real receiver.

### 6.3 Wi-Fi setup mode and page (2026-12-08, v2.0)

The access point, page and checks were tested from a real Windows PC that joined the node's network.

- Two acceptance runs did not pass (run 2: 33 pass, 3 fail). All three failures were in our test script. One left
  an item untested (the encoder self-test with setup mode on); it was run separately the same day and passed
  (section 1.7).
- Page 3948 bytes, loaded in 41 ms. 20 status polls: median 30 ms, max 38 ms. No request outside the node.
- Settings changed through the page appear the same over USB. Bad values refused with the reason.
- Settings download has no password. Upload of the same file gives the same settings.
- Wrong Wi-Fi password: not let in.
- Idle time-out (set to 60 s for the test): ended after 60.0 s.
- In pot mode with the simulated wheel turning, setup mode on → stop and brake until still (499 ms) (simulated wheel).
- BOOT long press: only by injected level. The real button and the LED were not checked.

Loop timing, board 1 (mean gap between `loop()` passes / largest):

| Condition | Mean | Max |
|---|---|---|
| Wi-Fi off, idle | 1000 µs | 1.6-2.1 ms |
| Setup mode on, idle | 2003 µs | 3.1 ms |
| Self-test, access point on, no client | 2023 µs | 4.4 ms |
| Self-test, client polling | 1825 µs | 9.1 ms |

Starting or stopping the access point holds `loop()` once for 110 ms to 210 ms.

**Radio:** on board 1 the PC did not hear the access point at full power (20 dBm) while the v1.6 output pins were at
their idle levels. At 8.5 dBm it was heard every time. The firmware uses 8.5 dBm. Cause not known. Range not measured.

### 6.4 One settings table, new page (2026-12-09, v2.1)

- Flash layout changed to the stock `min_spiffs` table. App 1 135 738 bytes = 57.8 % of a 1920 KB slot.
- One table describes all settings (53 keys then). Host tests 748 pass, 0 fail; board 8 pass, 0 fail.
- Page test run: 38 pass, 0 fail. Page 27 853 bytes, served gzipped as 9974 bytes. Loads and is live in 0.38 s.
  Status: median 20 ms, max 75 ms. Every request went to the node only. Inputs panel showed each injected change in
  0.04 s to 0.77 s.

### 6.5 Bench drive from the page (2026-12-09, v2.1): did not pass

- Two runs: 33 pass / 7 fail, then 34 pass / 6 fail. We stopped there.
- **The page's heartbeat stopped about 1.8 s after arming** (12 heartbeats counted where about 18 were due). The
  node stopped the wheel as designed (simulated wheel). Everything after it in the same browser session failed in a
  chain.
- What passed: ARM refusals with the reason shown, +0.5 turns/s reached in 1.1 s, BRAKE at +0.5 → still in 0.83 s,
  space bar = STOP, a second page arming disarms both, the panel disabled in pot and iBUS modes, stall guard and End
  setup mode stop the wheel (simulated wheel).
- Browser killed at +0.5 turns/s: wheel still 814 ms after the last heartbeat (ramp_down 3) and 906 ms (ramp_down 2)
  (simulated wheel). The first run coasted about 3 s after the ramp; the second braked after the ramp (fixed).
- Speed hold over USB, Wi-Fi off, at +0.5 turns/s: error RMS 0.0117, max 0.053 turns/s; longest gap between control
  ticks 6.0 ms (simulated wheel).

### 6.6 The heartbeat investigation (2026-12-10, v2.1 with logging, then v2.2)

A test where the PC joins the node's network and drives from the page, with both ends logged on one clock.

What we found:

- About 2-3 s after the PC joins, Windows' internet check fails and Windows reports a network change.
- About 1-1.4 s later the browser drops every connection it has, at once, and sends nothing for 1.3 s to 1.9 s.
- The node stops the wheel 500 ms after the last heartbeat, as designed.
- Seen twice, at the same point after joining. The Windows event log times line up with the node's log.
- Not the cause: the radio link (no heartbeat was late on the way; the lost ones were never sent), the node's
  loop (no pass over 20 ms during the drive), or the page's one-at-a-time sending.
- An earlier guess, that slow name lookups caused the 1.9 s wait, was disproven: the node now answers every name
  lookup at once and the silence was still there.

Before and after the v2.2 changes (simulated wheel):

| | v2.1 + logging | v2.2 |
|---|---|---|
| Heartbeats sent / answered | 410 / 405 | 427 / 420 |
| Page round trip median / p99 / worst | 66.4 / 73.2 / 75.9 ms | 13.9 / 26.3 / 32.4 ms |
| Node wait for `loop()` median / worst | 0.43 / 2.3 ms | 0.44 / 2.8 ms |
| `loop()` passes over 20 ms | 1 (34 ms, building the settings description) | 0 (longest 11.4 ms) |
| Settings description request | 28.6 ms | 7.0 ms |
| Heartbeat stops | 1, about 2.5 s after joining | 1, about 3 s after joining |

v2.2 test runs (2026-12-10). Two full runs: 57 pass / 2 fail, then 58 pass / 1 fail. Every failure was a check in
our test script reading the wrong log line; the node's figures were inside the limits each time. The two open checks
were then rerun alone and passed (10 pass, 0 fail). All figures: simulated wheel.

- Browser killed at +0.5 turns/s: wheel still 869 ms, 865 ms and 904 ms after the last heartbeat. Limit 1050 ms
  (500 ms dead-man + 250 ms ramp + 300 ms).
- Browser switched offline for 1 s while driving: the node stopped after 503 ms; the page disarmed itself and was
  clean 1.8 s after going offline; a later ARM worked.
- A late heartbeat (old sequence number, slider at -100 %) was ignored: slider unchanged, still armed.
- STOP: still 0.81 s after. BRAKE: still 0.66 s after. +100 % → +0.5 turns/s in 0.82 s.
- v1.6 command comparison on v2.2: 61 exact, 5 same apart from numbers, 6 differ (the same 6 as v2.0).

Five minutes driving from the page, slider moved every 20 s (simulated wheel):

| | Run 2 | Run 1 |
|---|---|---|
| Heartbeat stops | 0 | 0 |
| Heartbeats counted by the node | 3003 | 3003 |
| Late heartbeats | 0 | 0 |
| Gap median / p99 | ≤ 105 / ≤ 115 ms | ≤ 105 / ≤ 115 ms |
| Gap worst | 186 ms | 136 ms |
| `loop()` passes / over 20 ms / longest | 277 506 / 0 / 13.5 ms | 277 123 / 0 / 13.7 ms |

These runs waited 6 s after joining before the first ARM, so a drive did not start in the window described above.

Speed hold, page against USB, 3 s at ±0.5 turns/s (simulated wheel):

| | USB, Wi-Fi off | From the page |
|---|---|---|
| +0.5: error RMS / max | 0.0120 / 0.0549 turns/s | 0.0137 / 0.0573 |
| -0.5: error RMS / max | 0.0116 / 0.0552 | 0.0129 / 0.0542 |
| Control tick gap max | 6.0 ms | 12.1-13.1 ms |
| `loop()` mean / max | 1.05 ms / 2.7 ms | 1.15 ms / 9.4 ms |

Weak link: 60 s with the node at 2 dBm, its lowest setting: 0 stops. **This was not a weak link**: at bench distance
the PC still heard the node well. A real weak link is not tested.

Found and not changed in v2.2: End setup mode while driving held `loop()` for 163 ms and 173 ms while the access point
shut down, so the brake came on about 160 ms later than it would otherwise (simulated wheel). Fix in firmware v2.3,
see the next section.

## Firmware v2.3 (December 2026)

**All figures in this section come from the simulated wheel** on a bare board (no motor, no controller, no battery).
The node's own serial log measured the times; a script drove a headless browser on a Windows PC that joined the
node's setup network.

| What | Result |
|---|---|
| Host tests (PC) | 800 pass, 0 fail |
| Build size | 1 152 830 bytes, 58 % of one app slot |
| v1.6 serial commands, mode serial | 61 replies exact, 5 same shape (numbers differ), 6 differ; the same 6 as on v2.2 (status lines carry v2's tuned set and appended fields) |

**ARM waits for a steady link.** The page refuses ARM until its link to the node has been live for 6 s without a
break (a gap over 1 s restarts the count), and shows why with a countdown. The node's 500 ms dead-man is unchanged.

| Check | Result |
|---|---|
| ARM pressed about 1.15 s after the page loaded (1.6 s after the PC joined) | refused by the page, reason and countdown shown, nothing sent to the node; 5 of 5 page loads |
| Countdown | ran down (5 to 4 s) on 4 loads; on 1 load a real break in the link (the PC's network change) started it again at 6 s |
| Join, then drive 40 s from the first ARM the page allowed (2 runs) | ARM allowed 10.6 s after the join; about 400 heartbeats each; **0 heartbeat stops** at the node |
| Browser killed while driving at +0.5 turns/s | node stopped the wheel on its own: "no heartbeat" after 501-502 ms, ramp to zero, brake |

Before this change, a drive armed in the first seconds after joining stopped on a missing heartbeat both times it was
tried (v2.1 and v2.2, section 6.6).

**Brake first, Wi-Fi off after.** Ending setup mode while the wheel turns now sets duty 0 and the brake first; the
access point goes down once the wheel is still (or after `brake_max_ms`).

| Check (wheel at +0.5 turns/s) | Brake on after the stop |
|---|---|
| End setup mode, on the page (2 test runs) | 3 ms, 4 ms |
| `wifi off` over USB (2 each in 2 test runs) | 6, 5, 1, 1 ms |
| Before this change (v2.2) | about 160 ms |

**iBUS speed-range channel** (frames injected into the receiver input; throttle at about +0.48 of top speed, top
speed 1 turn/s, channel 6):

| Check | Result |
|---|---|
| Low (1000 µs) | target 0.158 turns/s = 0.479 x 0.33 |
| Low to high while driving | target ramps at 0.53 turns/s per s with the ramps set to 0.5; no step; ends at 0.479 |
| High to middle while driving | ramps down at 0.53 turns/s per s with the ramps at 0.5; ends at 0.316 |
| Range channel at 900 µs, then at 2100 µs, while driving | STOP: "iBUS failsafe values (ch6 = 900 us)" (and 2100); re-armed only with the throttle at neutral |
| `ibus_range` 0 with the same channel at 1000 µs | no effect, full 0.479 |
| Page | dashboard tile and inputs-panel row show low 33 %, middle 66 %, high 100 % |

**Encoder count with the page open.** The encoder self-test (two pins drive the encoder inputs, 252 000 counts up to
6000 counts/s, 2 stops) was exact on both counters at every stop. In one of two runs the result line reached the PC
with eight characters missing (" enctest"), so the script's own check failed to read it; the counts themselves were
exact. See [known-issues.md](known-issues.md).

## 7. Motor B on the breadboard node (2026-12-14 and 2026-12-15)

Board 2, motor B, wheel off the ground, mount clamped, fuse in. Pack about 38 V, not metered, on both days. Firmware
node-test v1.6 on 2026-12-14, then firmware v2.3 on 2026-12-15: the first time firmware v2 turned a real motor.

- **Counts per turn, by hand to a mark** (v2.3): +328, -327, +328, -329, back to the start count; 0 skips.

### 7.1 Open loop, against motor A

Mean speed over the last 2.5 s of 3 s holds, turns/s.

| Duty | Motor B, v1.6, F / R | Motor B, v2.3, F / R | Motor A, 38.5 V |
|---|---|---|---|
| 3 % | 0.407 / 0.405 | 0.378 / 0.376 | (line: about 0.23) |
| 5 % | 0.789 / 0.785 | 0.756 / 0.755 | 0.44 |
| 8 % | 1.313 / 1.248 | 1.321 / 1.322 | (line: about 0.77) |
| 13 % | 2.243 / 2.243 | 2.263 / 2.266 | 1.31-1.32 |
| Line | 60.2 counts/s per 1 % above 0.78 % | 61.8 above 0.99 % / 62.0 above 1.01 % | 35.9 above 0.94 % |

- Motor B's line is about 1.68 times as steep as motor A's: a faster-wound motor, not a counting error (328 per turn
  checked).
- Starts at 1.25 % both ways (v1.6). Later, 2 % started it 10 times in 10 and 1.5 % 6 times in 10.
- The low-duty figures on v2.3 are 4 % to 7 % lower than the day before; we put that down to a lower pack.

### 7.2 Stops, closed loop and reversal, v2.3 against v1.6

| | v2.3 F | v1.6 F | v2.3 R | v1.6 R |
|---|---|---|---|---|
| Duty 0 stop from 1 turn/s, ms / counts | 280 / 41 | 168 / 34 | 225 / 39 | 301 / 35 |
| Brake stop from 1 turn/s | 182 / 33 | 157 / 32 | 168 / 33 | 229 / 37 |
| Duty 0 stop from 2 turns/s | 458 / 140 | 397 / 143 | not run | not run |
| Brake stop from 2 turns/s | 213 / 100 | 212 / 97 | not run | not run |

Closed loop on motor A's set C scaled to motor B (kp 1.55, ki 23.8, kv 5.45, d0 0.78), speed held over the last 2 s:

| Target turns/s | v2.3 held | v1.6 held | Duty |
|---|---|---|---|
| -0.5 | -0.506 | -0.506 | 3.7 % |
| -1.0 | -1.009 | -1.011 | 6.3 % |
| -2.0 | -2.022 | -2.014 | 11.9 % |
| +0.5 | +0.509 | +0.504 | 3.8 % |
| +1.0 | +1.016 | +1.006 | 6.3 % |
| +2.0 | +2.034 | +2.026 | 11.8 % |

- Reversal -1 to +1 turns/s: overshoot 47 % on v2.3, 42 % on v1.6.
- Every run: no fault, 0 counts lost, 0 skips. **v2.3 matched v1.6 within 1 % in closed loop, brake and reversal.**
- Twice that morning the wheel did not turn at all up to 8 % until the pack was replugged; see
  [known-issues.md](known-issues.md). Not reproduced later.

## 8. The setup page on the real wheel

Board 2, motor B, serial mode, the page in a Windows PC's browser. Pack about 38 V (not metered) on 2026-12-15
except where stated.

| Date, firmware | Check | Result |
|---|---|---|
| 2026-12-15, v2.3 | Page with the wheel turned by hand | 3586 page requests served, 0 dropped; the speed and direction followed the wheel |
| 2026-12-15, v2.3 | STOP / BRAKE from the page | brake on 6 ms after STOP; 5 ms after BRAKE, released after 500 ms |
| 2026-12-15, v2.3 | PC's Wi-Fi switched off while driving at about half slider (2 runs) | "no heartbeat" at 504 / 506 ms; wheel still 683 / 679 ms after the last heartbeat |
| 2026-12-15, v2.4, pack 38.48 V | The same, at about +20 % | no heartbeat 503 ms; wheel still 583 ms after the last heartbeat |
| 2026-12-15, v2.4, pack 38.48 V | End setup mode with the wheel turning | duty 0 at once; brake on 4 ms after; wheel still and access point down at 71 ms |
| 2026-12-15, v2.5, pack 36-40 V | BRAKE held 3.5 s and 2 s, then let go (`brake_release resume`) | brake on 5 ms after the press, still armed; back to -0.265 turns/s in about 0.3 s, no step |
| 2026-12-17, v2.7, pack 40.81 V | 12 quick BRAKE taps (74-121 ms, one 452 ms) at -0.25 turns/s | brake on 5-6 ms after every press, armed throughout; taps that resumed from the wheel's speed were back within 5 % in 241 ms on average (204-317), from 0 in 294 ms; every resume overshot to 0.29-0.33 turns/s for about 0.15 s |
| 2026-12-19, v2.11 | Page from a PC about 3.7 m away | joined, but the page did not load: signal 47 %; pings lost 6 of 10 at 32 bytes, 9 of 10 at 500, 10 of 10 at 1400 bytes |
| 2026-12-20, v2.11b | Page again, then with the FS-i6X switched on beside the node | loaded and worked both times; the speed-unlock mark came and went with the setting. Why it failed the day before is not known |

## 9. Radio: FS-iA6B (2026-12-15 to 2026-12-17)

FS-i6X transmitter, FS-iA6B receiver, board 2. Kept for the record: **this receiver is not suitable** (see
[known-issues.md](known-issues.md)).

- 129.4 frames/s (one every 7.73 ms), 0 checksum errors in 60 s.
- **Transmitter off: the frames never stop.** The receiver holds the last values, seen for 32 s, 173 s, and still
  the next morning. A failsafe set in the transmitter (channel 5 at -100 %, saved, tried twice) did not change the
  frames: byte-identical for 16-17 s.
- Held sticks, transmitter on, 60 s each: longest byte-identical run 1.33 s at half stick, 3.10 s at a quarter,
  **4.46 s at full stick against its stop**.
- Frozen-radio rule (v2.6, `ibus_frozen_ms` 3000), simulated wheel: stop 3002, 3002 and 3001 ms after the frames
  froze. On the real wheel (pack 37 V), transmitter off at 0.61 and 0.70 turns/s: duty 0 at 3000 and 3005 ms, still
  at 3760 and 3834 ms.
- Radio drive on the real wheel (v2.6, pack 37 V, top speed 1 turn/s): full stick in the low / middle / high range
  gave 0.33-0.36 / 0.55-0.68 / 0.92-1.04 turns/s for targets 0.33 / 0.66 / 1.00. Enable off at 1.0 turns/s: duty 0
  2 ms after the first frame with the switch off, wheel still 838 ms later. Safe start held with the stick forward.
  One minute of driving: 0 frozen stops.

## 10. Radio: FS-A8S (2026-12-19 and 2026-12-20)

FS-i6X transmitter at its defaults, FS-A8S V2 receiver (white wire, i-BUS, measured 3.3 V), board 2, firmware v2.10b
unless stated.

### 10.1 On the bench, battery out (simulated wheel)

- Plain i-BUS with no setting needed: **142.9 frames/s**, one every 7.00 ms (5.96-8.03 ms), 0 checksum errors in 60 s.
  Over 25 minutes the node's parser counted 182,064 good frames, 0 bad, and 13 dropped for a pause inside a frame.
- Channels 1-13 as on the FS-iA6B. **Channel 14 is signal strength**: 1980-2000 beside the bench; 1000 for the first
  2.0 s after every link start; still 2000 in the last frame before every loss. The four top bits of every channel
  word were 0 in every frame.
- **Transmitter off: the receiver repeats its last frame for 0.50 s (0.497 s measured), then sends nothing.** The node
  stops 203-204 ms after the last frame (3 of 3): `STOP (no valid iBUS frame for 203 ms)`, `rx=lost`. Switch-off to
  duty 0 while driving: about 0.7 s (at most 0.78 s).
- Armed at neutral, transmitter off: a recorded stop (the FS-iA6B gave none).
- Receiver power pulled and put back: it came back by itself, still bound and on i-BUS.
- About 2 minutes of driving: 0 false stops; `rx=ok` in all 197 armed status lines.

### 10.2 On the real wheel, motor B (2026-12-19, pack not metered)

Full stick for about 3 s each, status every 0.5 s:

| Range | Target turns/s | Forward | Reverse | FS-iA6B, 2026-12-15 |
|---|---|---|---|---|
| Low | 0.330 | 0.33 to 0.35 | 0.33 to 0.35 | 0.33-0.36 |
| Middle | 0.660 | 0.50 to 0.71 (the low end is the let-go) | 0.62 to 0.71 | 0.55-0.68 |
| High | 1.000 | up to 1.06 | up to 1.07 | 0.92-1.04 |

Enable off at 1.07 turns/s: duty 0 2 ms after the frame, wheel still 911 ms later.

Transmitter switched off while driving ("last change" = the first of the identical frames that end the stream):

| Run | Stick | Range | Wheel turns/s | Last change to duty 0 | Last frame to duty 0 | Duty 0 to still |
|---|---|---|---|---|---|---|
| 1 | half | high | 0.51 | 721 ms | 203 ms | 757 ms |
| 2 | most of the way | low | 0.23 to 0.28 | 736 ms | 204 ms | 769 ms |
| 3 | full | high | 1.05 | 742 ms | 203 ms | 865 ms |

- Every run: `rx=lost`, stop code 10. At 1.05 turns/s about 0.78 turns ran on before duty 0 and about 0.4 turns of
  braking: about 1.2 turns, about 0.6 m (FS-iA6B: about 1.5 m).
- Armed at neutral, transmitter off, twice: recorded stop, the wheel did not move.
- Transmitter back on with the stick held forward (twice): no motion until the stick came to neutral.
- **The FS-i6X sends no frames at all until every switch is up**, so after a restart the enable is off and the range
  is low.
- Whole session, about 18 minutes: armed 6 min 12 s, wheel moving 55 s, 7 stops (all deliberate), 0 false stops.
  100,383 frames, 0 bad, 0 dropped. Channel 14 lowest 1990. No loop fault.
- Six transmitter-off runs and a 15-minute drive were planned; three runs and no long drive were done.

### 10.3 Identical frames with the transmitter on (2026-12-20)

From the raw frames logged on 2026-12-19 and 2026-12-20 (364,612 frames, transmitter on), the longest runs of
byte-identical frames that ended in a changed frame:

| Stick | Longest identical run |
|---|---|
| Neutral | 23.3 s |
| Held part-way | 0.48 s |
| Full stick | 2.67 s (1.7 s while driving at 16 turns/s) |

A live run at full stick is longer than the receiver's 0.5 s tail, so a "same frame means lost" rule would stop a
healthy drive. It was not built.

### 10.4 Radio-to-USB handover (2026-12-19, v2.11; simulated wheel, real transmitter and receiver)

- Handover switch on channel 6. Switch down: `v 0.3` from the PC was followed (`src=usb`).
- Enable off: stop. Transmitter off: stop 202 ms after the last frame.
- Stick held forward while USB drove: ignored. Switch back up with the stick still held: stop, and not re-armed until
  the stick was centred.
- `v` stopped coming: watchdog stop 1.0 s after the last `v`; re-armed with target 0.
- v2.11b (2026-12-20, injected frames): the range switch holds USB `v`: `v 1.2` became 0.495 / 0.99 / 1.2 turns/s in
  low / middle / high; `v 0.3` in low stayed 0.3.

## 11. USB lines and the watchdog (2026-12-17 to 2026-12-20)

Battery out, simulated wheel, except the last row of the lines table.

### 11.1 Watchdog proof

`v 0.3` on the simulated wheel, then status polls 10 times a second and no `k`: the wheel must stop after 1 s.

| Date | Firmware | Boards | Stop after the last `v` | With `k` every 0.25 s |
|---|---|---|---|---|
| 2026-12-17 | v2.8 | board 2 and the four robot boards | 1.028, 1.031, 1.027, 1.026, 1.003 s | ran 5 s at +0.300 turns/s |
| 2026-12-19 | v2.10b | the four robot boards | 1.03-1.033 s | |
| 2026-12-19 | v2.11 | board 2 | 1.03 s | |
| 2026-12-20 | v2.11b | board 2 | 1.03 s | |
| 2026-12-20 | v2.12b | the four robot boards | pass on each | |

A bare `v 0.3` typed into a terminal with nothing after it ran exactly 1.000 s (v2.8).

### 11.2 Whole lines

"Load" is the loop running (50 log lines a second) with `s` and `input` polled in turn 10 times a second.

| Date | Firmware | Board | Test | Result |
|---|---|---|---|---|
| 2026-12-17 | v2.8 | robot boards | load | 15 of 141 `s` lines lost 15 bytes in the middle |
| 2026-12-19 | v2.9 | board 2 | load, 150 s | `s` 750/750, `input` 750/750, `R` 302, `L` 7430: 0 torn, 0 missing |
| 2026-12-19 | v2.9 | board 2 | port closed 10 s and reopened, 5 times (Windows) | first line whole and fresh 5 of 5 |
| 2026-12-19 | v2.9 | board 2 | mostly idle, 33 min | **fault: 45 of about 750 `R` lines missing, 1 torn** |
| 2026-12-19 | v2.10 | board 2 | idle 32 min, then port closed 90 s | 962/962 idle; but one write held the main loop 11.3 s while the port was closed. Not used |
| 2026-12-19 | v2.10b | board 2 | idle 32 min | `R` 958/958, 0 missing, 0 torn; 45 arrived 2.0-2.2 s late |
| 2026-12-19 | v2.10b | board 2 | load, 150 s | `s` 750/750, `input` 750/750, `R` 302, `L` 7413: 0 torn, 0 dropped; longest write 5.2 ms |
| 2026-12-19 | v2.10b | board 2 | port closed 90 s and 150 s | longest write 5.2 ms; on reopening, about 8.6 KB at once: one cut piece, `R` lines up to about 70 s old, then live |
| 2026-12-19 | v2.10b | each robot board | idle, 2 min | `R` 67/67, 0 torn |
| 2026-12-19 | v2.11 | board 2 | load, 60 s | 0 torn of 300 `s`, 300 `input`, 122 `R`, 2899 `L`; 0 dropped |
| 2026-12-20 | v2.11b | board 2 | load, 60 s | 0 torn, 0 dropped |
| 2026-12-19 | v2.10b | board 2, real wheel, radio | 18-minute session | `R` 0 missing, 16 about 2 s late; 0 dropped |

## 12. Measure this motor and the speed unlock (2026-12-19 and 2026-12-20)

### 12.1 Measure this motor

| | Simulated wheel (motor A's line), v2.11, 2026-12-19 | Motor B, v2.11b, 2026-12-20, from the page |
|---|---|---|
| Time | 12.0 s | 11.5 s |
| Slope, counts/s per 1 % | F 36.2, R 36.2 | 64.4 (F 63.1, R 65.6) |
| Start duty | 1.30 % both ways | 1.10 % both ways |
| Zero-speed duty | F 0.96 %, R 0.98 % | F 0.96 %, R 0.86 % |
| Proposed kp / ki / kv / d0 | 2.57 / 39.6 / 9.05 / 0.97 | 1.45 / 22.3 / 5.10 / 0.91 |
| Compare with | set C: 2.6 / 40 / 9.1 / 0.95 | hand-scaled set (section 7): 1.55 / 23.8 / 5.45 / 0.78 |

Motor B: wheel off the ground, pack not metered. Saved, then driven from the radio (range targets 0.33 / 0.66 /
1.00 turns/s):

| Range | Target | Measured set: mean / spread / first peak | Hand-scaled set (2026-12-19): mean / spread |
|---|---|---|---|
| Low, forward | 0.33 | 0.328 / 9.3 % / +19 % | 0.332 / 8.6 % |
| Middle, forward | 0.66 | 0.661 / 7.7 % / +6 % | 0.676 / 7.2 % |
| High, forward | 1.00 | 0.979 / 9.5 % / +8 % | 1.02 / 7.2 % |
| High, reverse | 1.00 | 0.992 / 8.2 % / +13 % | 1.03 / 8.5 % |

Spread is of the loop's 20 ms speed readings. Only one real motor has been measured.

### 12.2 Speed unlock, battery out (v2.11, v2.11b)

- Locked: `speed_max 5` refused; a saved cap of 20 % boots as 13 %, and the saved 20 is kept (v2.11b).
- Unlocked: `speed_max 5` taken; the saved cap of 20 % boots as 20 %. Factory settings: locked again.

### 12.3 Climb to 16 turns/s (motor B, v2.11b, 2026-12-20, over USB, pack not metered)

Each step: ramp at 4 turns/s per s, hold 4 s, ramp down; then the same in reverse. "By position" is the speed from
the count over the hold.

| Target turns/s | Cap | Duty held | By position | Loop readings under 85 % of target | Counts |
|---|---|---|---|---|---|
| 3 | 23 % | 16 % | +2.1 % | 6 % | exact, 0 lost, 0 skipped |
| 5 | 36 % | 27 % | +2.2 % | 9 % | exact |
| 8 | 55 % | 42 % | +1.5 % | 14 % | exact |
| 12 | 81 % | 62-68 % | +2.0 / +2.6 % | 17 / 11 % | exact |
| 16 | 100 % | 82-87 % | +2.4 / +1.8 % | 21 / 14 % | exact |

- No faults. First overshoot +4 % to +11 % at every step.
- **16 turns/s is about 8.6 m/s of tread, free wheel.** Not run faster: by the motor's line, 20 turns/s would need
  about 102 % duty, so this motor's top on this pack is about 19 turns/s (an estimate, not run).
- The low readings came from a timing fault in the speed reading, fixed in v2.12 (section 13).

Stops at 16 turns/s, radio, top speed 16, high range (v2.11b, before brake to stop):

| Stop | Duty 0 after | Run-on after duty 0 | In all |
|---|---|---|---|
| Enable off | 2 ms after the switch frame | 2.5 turns, still in about 0.3 s | 2.5 turns |
| Transmitter off | 707 ms after the last changed frame | 2.5 turns, still in about 0.3 s | about 14 turns (11.5 before duty 0), about 7 m |

## 13. Firmware v2.12 to v2.12b on motor B (2026-12-20)

Board 2, motor B, free wheel, pack not metered. Desk results for v2.12b: host tests 1702 passed, 0 failed; page
tests 27 and 15 passed, 0 failed; app 1,195,002 bytes (60 % of the app slot).

### 13.1 Speed by position

Over the last 2.2 s of each hold, both ways, over USB. v2.12 has the same speed code as v2.12b.

| Target turns/s | v2.12 | v2.11b (section 12.3) |
|---|---|---|
| 3 | +1.58 / +1.49 % | +2.1 % |
| 8 | +1.15 / +1.03 % | +1.5 % |
| 16 | +0.81 / +0.64 % | +2.4 / +1.8 % |
| Loop readings of 0 | none | yes (the timing fault) |

The 0.6 % to 1.6 % left comes from the loop, not the reading (see [known-issues.md](known-issues.md)).

### 13.2 The controller's BRAKE input, pulsed

From a steady speed over USB: duty 0, then BRAKE pulsed at a period and duty until the wheel was still. Time from
duty 0 to still.

From 5 turns/s (duty 0 alone: 1.1 s):

| Period | 25 % | 45 % | 50 % | 75 % |
|---|---|---|---|---|
| 5 ms | 1.04 s | 0.89 s | 0.49 s | 0.41 s |
| 20 ms | 1.10 s | | 0.83 s | 0.41 s |
| 50 ms | | | | 0.49 s |
| 100 ms | | | | 0.54 s |
| 200 ms | | | | 0.51 s |

From 8 turns/s (duty 0 alone: 1.62 s):

| Period | 25 % | 45 % | 50 % | 75 % |
|---|---|---|---|---|
| 5 ms | | 0.83 s | | 0.41 s |
| 100 ms | 1.23 s | | 1.32 s | 0.65 s |

Full brake, 1 ms trace:

| From | Still in | Duty 0 alone |
|---|---|---|
| 5 turns/s | 228 ms | 955 ms |
| 8 turns/s | 227 ms | 1410 ms |

- Nothing happens for about 160 ms, then the wheel stops within about 60 ms. The input acts 0.15 to 0.3 s after the
  pin goes high.
- Pulses act only by averaging, above about 45-50 % at a 5 ms period. **No period or duty brakes part-way.**
- From 1.5 turns/s the pulses made no difference: the wheel stops in under 0.7 s anyway.
- v2.12's 100 % setting did not brake (the S3's 14-bit PWM cannot hold the full-on value). From v2.12a 100 % is a
  plain high: from 5 turns/s still in 0.40 s against 1.03 s with duty 0 alone.

### 13.3 Slowing down from 16 turns/s

Radio, top speed 16, high range; time from letting the stick go to still.

| Firmware and setting | Forward | Back | Notes |
|---|---|---|---|
| v2.11b, `ramp_down` 12 turns/s per s (from 13.5 turns/s) | 1.0-1.3 s | | the loop briefly drove slightly in reverse |
| v2.12, ramp only, `ramp_down_s 1.33` | 1.46-1.68 s (6 runs, both ways) | | 2-4 % reverse duty; no trips, no hunting |
| v2.12a, `brake_stop_above 5` | 0.39-0.51 s (3 runs) | 0.45-0.48 s (3 runs) | duty 0 and full brake; no trips, no hunting |

v2.12b changed only when the brake lets go early (after 150 ms of the stick back the wheel's way); its own recheck
drives gave 4 brake stops from 10-16 turns/s.

### 13.4 Driving checks and the runaway check

| Firmware | Driving | Runaway trips |
|---|---|---|
| v2.11b | crawl reversals and quick slow-downs | 3 (a still wheel's lurch at a crawl start; two quick slow-downs) |
| v2.12 | all three ranges, stick rocked quickly | 2 ("gaining" 58 counts/s against a limit of 49; "held" -142 against 139) |
| v2.12a | crawl, middle and top ranges: 34 loops, 15 brake stops | 1 (the stick's spring-back let the brake go and restarted the wheel at a small target) |
| v2.12b | all three ranges: 25 loops, 4 brake stops from 10-16 turns/s, full-stick let-gos and quick reversals | **0** |

Replayed from the logs, the v2.11b trips do not trip under v2.12's rule, and the v2.12 trips do not trip under
v2.12a's.

### 13.5 The four robot boards (2026-12-20, battery out, USB only)

Each flashed with v2.12b alone on USB, image verified, then: settings read back after a restart (all 62 as the
defaults plus name, position, side and forward direction), speed unlock off, `brake_stop_above` off, default gains,
cap 13 %, serial mode, simulated wheel off; watchdog proof passed; speed pin 0 edges at duty 0. The LED colour was
checked by eye on one of them. None has driven a motor.

## Not measured

- Torque, motor current, power, efficiency. No current sensor or force gauge was used.
- Thermal capacity: the longest loaded run was 2 minutes, with a hand-held block.
- Closed-loop speed above 3 turns/s on any motor but motor B. Loaded running at any speed above 3 turns/s.
- Any node driving a wheel on the ground. Four nodes together. The four robot boards on a motor.
- Brake stops from above 6.5 turns/s on motor A. Any brake stop with a load. Heat in the controller after braking.
- A real stall against the stall guard on the battery.
- Anything on the node PCB (v1D is not assembled yet).
- The light shield (designed, not fitted or tested).
- The look-alike sensor modules. Drum variant B under power.
- "Measure this motor" on a second real motor.
- Pot mode with a real pot and switches. Radio range, and a lost link by distance. A long drive to count rare false
  radio stops. A real weak Wi-Fi link. Wi-Fi range.
- The pack voltage on 2026-12-19 and 2026-12-20.
