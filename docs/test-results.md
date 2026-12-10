# Test results

What we measured, on what hardware, and under what conditions. Dates are the test dates (YYYY-MM-DD).

Read this first:

- **No torque, current or power figure exists.** We had no current sensor, no clamp meter and no force gauge. Load
  shows only as extra PWM duty and as temperature.
- **Closed-loop speed is limited to 3 turns/s in firmware.** Faster speeds were run open loop only.
- **Firmware v2 has never turned a real motor.** Every firmware v2 figure below comes from a bare ESP32-S3 board with
  nothing wired, driving a model of the wheel in software. Those figures are marked **simulated wheel**.
- Speeds are wheel turns per second (turns/s). The m/s figures use about 0.54 m of tread per turn (1.85 turns/s
  measured as 1.00 m/s).
- One wheel turn is 328 encoder counts (82 slots, every edge of both channels).
- Every wheel test was done with the wheel off the ground, the mount clamped, unloaded unless a load is described.

Firmware is described in [firmware.md](firmware.md). Open problems are in [known-issues.md](known-issues.md).

## Hardware used

| Item | What it was |
|---|---|
| Motor | One salvaged 6.5 in hoverboard hub motor on the steel mount. |
| Controller | RioRand ZS-X11H. Speed into its "0-5V" terminal, plus DIR and BRAKE. STOP not used. |
| Encoder | Printed drum on the hub, read by two slotted optical sensor modules (3 wires: VCC, GND, OUT; nothing adjustable). Hardware pulse counter (PCNT) in x4 quadrature, plus a software decoder on pin interrupts as a cross-check. |
| Classic ESP32 bench board | A classic ESP32 (ESP32-D0WD-V3) dev board. Speed signal 0-3.3 V PWM straight into the 0-5V terminal. Used 2026-11-29 to 2026-12-06. |
| Board 1 | ESP32-S3 SuperMini on its own, nothing wired. Used for the S3 pin tests and for all firmware v2 work. |
| Board 2 | ESP32-S3 SuperMini on a breadboard with a 74AHCT125 buffer (U1). U1 lifts speed, DIR and BRAKE to 5 V. This is "the breadboard node". Used from 2026-12-06. |
| 36 V packs | Two 10-cell hoverboard packs. Pack 1 cut its output under load (see below). Pack 2 read 36.2 V to 39.0 V. "38.5 V" below means pack 2 at 38.4 V to 39.0 V. |
| 48 V pack | A 16-cell LiFePO4, 50 Ah bench pack (not a vehicle pack). 53.34 V connected, 52.95 V at the end of the day. |
| Protection | 15 A fuse in the positive lead. The battery plug in reach as the stop. |
| Instruments | Hand-held multimeter, infrared thermometer. The firmware's own `meas` command for the speed pin (edges in 1 s, share of time high). |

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
- The firmware refuses `v` above 3 turns/s, so the loop was never run faster.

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

## Not measured

- Torque, motor current, power, efficiency. No current sensor or force gauge was used.
- Thermal capacity: the longest loaded run was 2 minutes, with a hand-held block.
- Closed-loop speed above 3 turns/s (firmware limit). Loaded running at full speed.
- Brake stops above 6.5 turns/s, or from 80 % and 100 % duty.
- A real stall against the stall guard on the battery.
- Anything on the node PCB (v1D is not assembled yet).
- The light shield (designed, not fitted or tested).
- The look-alike sensor modules.
- Firmware v2 with a motor, controller, encoder or battery. A real pot, switches, receiver, BOOT button, LED. A
  phone as the browser. A real weak Wi-Fi link. Wi-Fi range.
