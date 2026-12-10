# Firmware

The node firmware runs on an ESP32-S3 SuperMini. It reads the drum encoder and drives a RioRand ZS-X11H controller:
speed as 20 kHz PWM (lifted to 0-5 V by the 74AHCT125 buffer), DIR and BRAKE.

- `firmware/node-fw-v2/`: firmware v2, the current firmware. Source, setup page, host tests, tools.
- `firmware/baseline-v1.6/`: the v1.6 source (`node-test/node-test.ino`) and the SHA-256 sums of the binaries we
  tested. v1.6 is the firmware
  the breadboard node ran at 38.5 V and 53 V. Kept so a board can go back to it.

**Status.** Firmware v2 has been tested only on a bare board against a simulated wheel. It has not turned a real
motor. Firmware v2.3 (the newest changes below) passed its tests on the simulated wheel. See [test-results.md](test-results.md) and
[known-issues.md](known-issues.md).

## Contents

- [Pins](#pins)
- [Control modes](#control-modes)
- [Safe start, ramps, reversal and brake](#safe-start-ramps-reversal-and-brake)
- [Safety limits in every mode](#safety-limits-in-every-mode)
- [Wi-Fi setup mode](#wi-fi-setup-mode)
- [Bench drive from the page](#bench-drive-from-the-page)
- [Serial commands](#serial-commands)
- [HTTP API](#http-api)
- [Settings file](#settings-file)
- [Settings glossary](#settings-glossary)
- [Building and flashing](#building-and-flashing)
- [The web page build](#the-web-page-build)
- [Host tests](#host-tests)
- [Testing without a motor: simulated wheel and injected inputs](#testing-without-a-motor-simulated-wheel-and-injected-inputs)
- [Source files](#source-files)

## Pins

| GPIO | Use |
|---|---|
| 4 | Encoder sensor A (beam clear = high) |
| 5 | Encoder sensor B |
| 6 | Speed: 20 kHz PWM, 11 bits, to U1 and the controller's 0-5V terminal |
| 7 | DIR, driven: high = forward (DIR 5 V), low = reverse |
| 8 | BRAKE, driven: high = brake on. Low at boot. |
| 0 | BOOT button: hold about 3 s to start or end Wi-Fi setup mode |
| 48 | RGB LED (WS2812) |
| 2 | Pot mode: pot wiper (ADC, internal pull-down) |
| 9 | Pot mode: enable switch to ground (closed = enabled) |
| 11 | Pot mode: forward/reverse switch to ground (closed = reverse) |
| 12 | Pot mode: brake button to ground, normally closed (open = brake) |
| 13 | iBUS mode: receiver signal in (UART, 115200 baud, receive only, internal pull-up) |

GPIO2, 9, 11, 12 and 13 are also wired to headers on the v1D board. See
[known-issues.md](known-issues.md#firmware-v2-pins-share-board-nets) before using pot or iBUS mode on a PCB.
ESP32 pins are 3.3 V only. Measure a receiver's signal voltage before connecting it. Never put 5 V on the pot wiper.

The encoder is counted by the chip's hardware pulse counter (x4 quadrature, 1 µs glitch filter). A software decoder
on pin interrupts counts in parallel as a cross-check and gives the speed estimate. One wheel turn is 328 counts with
the v3b drum (`cpr`).

## Control modes

The setting `mode` picks where the speed command comes from. Changing it stops the wheel.

| Mode | Command source | Notes |
|---|---|---|
| `serial` (default) | Commands over USB serial | Exactly the v1.6 command set, plus the v2 commands. The setup page's bench drive works only in this mode. |
| `pot` | A pot and three switches on the node | Throttle from the pot. Forward/reverse, enable and brake switches. |
| `ibus` | A FlySky receiver's iBUS output | Throttle, steering and switch channels, chosen in the settings. |

In `pot` and `ibus` modes the serial motion commands (`p`, `v`, `pos`, `wig`, `rev`, `stopcmp`, `brakerev`,
`brakep`, `dir`, `faulttest`) are refused. Status and settings commands still work.

### Pot mode

- The pot reading (0..4095) is scaled between `pot_min` and `pot_max`, with a dead zone (`pot_dead`) and smoothing
  (`pot_filter_ms`). Full travel = `speed_max`.
- A broken wiper reads 0 (internal pull-down), which means stop.
- Each switch can be marked as not fitted (`sw_rev`, `sw_enable`, `sw_brake`).

### iBUS mode

- Channels: throttle (`ibus_thr`), steering (`ibus_steer`), brake switch (`ibus_brake`), enable switch
  (`ibus_enable`). 0 = not used.
- Steering: full steering adds `ibus_steer_gain` of full throttle to one side and takes it from the other. `side`
  tells the node which side it is on.
- Signal lost: no good frame for `ibus_timeout_ms` (200 ms), or `ibus_bad_run` (5) bad checksums in a row. The wheel
  stops and brakes.
- Failsafe: any channel in use below `ibus_fs_lo` (950 µs) or above `ibus_fs_hi` (2050 µs) means stop. Set the
  transmitter's failsafe for the throttle below `ibus_fs_lo`, for example 900 µs.
- **Firmware v2.3:** a speed-range channel (`ibus_range`). A 3-position switch picks low, middle or
  full speed (`range_lo`, `range_mid`, full = 1.0 of `speed_max`). A 2-position switch gives low and full. It scales
  throttle and steering together. A change while moving goes through the normal ramps.

The iBUS parser is our own ([src/ibus.h](../firmware/node-fw-v2/src/ibus.h)), about 100 lines and host-tested.

## Safe start, ramps, reversal and brake

These rules apply in `pot` and `ibus` modes and to the bench drive from the page. They are in
[src/drivectl.h](../firmware/node-fw-v2/src/drivectl.h).

**Safe start.** Nothing moves until the command has been seen at neutral, with the input valid, enabled and no
brake. This applies after power-up, after a mode change, and after every stop for a fault: input lost, failsafe,
enable off, brake input, loop fault, stall guard, Wi-Fi setup mode, or `x` on USB. Neutral is a command under 2 % of
full.

**Ramps.** The command sets a speed target (command × `speed_max`). The target moves at `ramp_up` when speeding up
and `ramp_down` when slowing down (turns/s per second). The firmware's speed loop then holds the target.

**Reversal** (`reverse`), when the command changes direction while the wheel turns:

| Setting | What happens |
|---|---|
| `ramp` (default) | The target ramps down through zero and up the other way. |
| `brake` | Duty 0 and BRAKE on until the wheel is still, then BRAKE off and ramp up the other way. Gives up and keeps braking after `brake_max_ms`. |
| `immediate` | The target flips at once, but only below `immediate_max` (at most 1 turn/s). Faster than that it ramps. |

**At neutral** the target ramps to 0. Once the wheel is still (under 0.05 turns/s) the loop stops, then
`brake_mode` applies:

| Setting | What happens |
|---|---|
| `coast` | No brake. The wheel rolls freely (the controller still slows it a little). |
| `stop` (default) | BRAKE for `brake_hold_ms` (500 ms), then off. |
| `hold` | BRAKE on as long as the command stays at neutral. |

**A stop for a fault** sets duty 0 and turns the loop off at once, then brakes as `brake_mode` says. A brake input
keeps BRAKE on while it lasts. A latched loop fault is cleared by the enable input going off and on again, or by
`clear` over USB.

The controller gives BRAKE priority over the speed input (tested at 5 % duty only). While BRAKE is on, the firmware
holds the duty at 0, except for the test command `brakep`.

## Safety limits in every mode

From v1.6, unchanged in v2:

- The speed pin is driven low as the first thing at boot, and the PWM module is reset (a restart can leave the old
  PWM running). At duty 0 the pin is read back after start-up, after every stop and once a second. If it is ever
  high, the PWM is detached, the pin held low, and motion refused until a reset.
- **Duty cap** (`cap`): no loop or command can exceed it. At every boot it is held to 13 % or less, whatever is saved.
  On board 2, 13 % is 0.66 V at the controller.
- In serial mode, `p` raises the duty at most 10 % per second. A drop is immediate.
- **Command watchdog**, serial mode: no command line for 1 s while anything moves → duty 0 at once. `k` is a
  keep-alive. In page drive the heartbeat takes this role.
- `x` or an empty line: duty 0 at once.
- **Speed loop faults** (duty 0, loop off, latched until `clear`): count lost (software and hardware counts differ by
  more than 8), a burst of skipped quadrature states, runaway, wrong direction, stalled at half the cap or more for
  2 s.
- **Stall guard** (v1.6): duty above `sgp` (10 %) with the speed under `sgv` (0.2 turns/s) for `sgd` (500 ms) →
  stop. Every mode, including open loop. Not saved: every boot starts at 10 / 0.2 / 500.
- **Controller stall unlock** (`lgp`, `lgd`, `lgw`): the RioRand can lock itself off after a stall. With drive above
  `lgp` and no encoder count for `lgd` ms, the duty drops to 0 for `lgw` ms to release it. Test rig only; our
  explanation of the lock is not proven in every detail.
- DIR changes at most every 20 ms.

## Wi-Fi setup mode

Setup mode is for setting up a node with a phone or laptop. It is off at every boot.

- **On:** `wifi on` over USB, or hold BOOT about 3 s. Only with the wheel stopped.
- **Off:** `wifi off`, End setup mode on the page, another 3 s BOOT hold, or `wifi_idle_s` (300 s) with no page
  activity. No time-out while the bench drive is armed.
- **Access point only.** The node never joins any network. Name: `WDL-<machine>-<position>-<chip id>`, where chip id
  is the last 4 hex digits of the chip's MAC address. With no machine set: `WDL-node-<chip id>`. WPA2, channel 1, up
  to 4 clients, transmit power 8.5 dBm.
- **Password:** each chip makes its own random 12-character setup password at first boot. It is stored only in the
  settings file on the chip. It is printed on USB serial in the line that reports setup mode starting, and nowhere
  else. It is never in this repository. The page cannot read it, and the settings download leaves it out. `cfg export`
  over USB includes it (and says so). Change it with `cfg set wifi_pass` (8 to 63 characters); it takes effect the
  next time setup mode starts.
- **Page:** `http://192.168.4.1/`. One self-contained page, stored gzipped in the firmware. Nothing is fetched from the
  internet. The node answers every name lookup at once with "no such name".
- Every change on the page goes through the same commands as USB (`cfg set`, `preset load`, `cfg save` ...), so the
  same checks and the same refusal reasons apply.
- While setup mode is on, the serial motion commands are refused, and `pot` and `ibus` modes see their input as
  invalid. Safe start applies afterwards.
- **LED:** slow blink (0.5 Hz) while on, fast blink (4 Hz) with a client connected, white for 10 s on IDENTIFY. Not
  yet seen working by us: only reported by the firmware.
- **Firmware v2.3:** ending setup mode while the wheel turns now sets duty 0 and the brake first, and
  takes the access point down only once the wheel is still (or after `brake_max_ms`). Before, the brake came on about
  160 ms late.

The page shows: a header (name, machine and position, chip id, firmware, link light, setup-mode time left, IDENTIFY,
End setup mode); a dashboard (turns/s, rpm, duty, direction, brake, mode, armed, faults in words); the inputs panel for
the mode in use; the drive panel; settings in Basic and Advanced tabs, each with label, unit, range, default and
explanation; presets and settings files; a log of every command and reply. The page has no list of settings of its
own: it is built from `/api/cfg`.

The page in iBUS mode, a speed-range switch in its middle position, ARM still waiting for a steady link (firmware
v2.3, simulated wheel; chip id and node name replaced in the picture):

![Setup page, 1280 px wide, iBUS mode](../media/setup-page-1280-ibus.png)

<img src="../media/setup-page-400-ibus.png" alt="Setup page on a 400 px wide phone screen" width="300">

No update over Wi-Fi in this firmware. The flash layout keeps a second app slot for it.

## Bench drive from the page

A drive panel for bench tests, with the wheel off the ground. It works only in `serial` mode.

- ARM is off at every page load. ARM is refused unless the wheel is still, the slider is at 0, no loop fault is
  latched and the brake is not on from USB.
- **Firmware v2.3:** the page also refuses ARM until its link to the node has been live for 6 s without
  a break, and shows a countdown. A Windows PC changes networks 2-3 s after joining, and the browser then drops its
  connections for up to 2 s.
- Slider: -100 % to +100 % of `drive_max` (default 0.5 turns/s, never above `speed_max`). Through the normal ramps and
  the speed loop. `fwd_dir` sets which DIR is forward.
- STOP and BRAKE buttons. The space bar is STOP.
- **Heartbeat:** while armed the page sends a heartbeat with the slider every 100 ms. Heartbeats do not wait for each
  other: each is dropped if not answered within 300 ms, at most 3 in flight. Each carries a sequence number; the node
  ignores one older than the newest it has taken.
- **Dead-man (500 ms):** no heartbeat for 500 ms → the target ramps to zero at `ramp_down`, then the brake per
  `brake_mode` until the wheel is still, and the drive is disarmed. Re-arming needs the slider at 0.
- The page disarms itself if no heartbeat has been answered for 600 ms.
- Any loop fault, the stall guard, a second page arming (both are disarmed), End setup mode or `wifi off` stops and
  disarms.
- Settings that affect motion are refused while armed and while the wheel is being brought to rest.

## Serial commands

USB serial (native USB CDC), one command per line. The node prints a `# BOOT` line with the firmware version, reset
reason and boot count, an `R` report line (every 100 ms while anything moves, else every 2 s), and `# ...` replies.

### v1.6 commands (unchanged in v2 serial mode)

| Command | What it does |
|---|---|
| `p <n>` | Target duty in %, clipped to the cap. Rises at most 10 %/s. |
| `x` or empty line | Duty 0 now. |
| `k` | Keep-alive (resets the 1 s watchdog only). |
| `cap <n>` | Duty cap, 0..100 %. |
| `s` | Status line. |
| `r` | Summary line. |
| `z` | Zero the count. |
| `e`, `t` | Edge log on/off, tuning lines on/off. |
| `mode pwm` | PWM speed output (the S3's only mode; `mode dac` is for the classic ESP32 only). |
| `dir f`, `dir r` | Forward / reverse, only at duty 0. Replies with the pin level read back. |
| `rev <duty> [n]` | Timed reversal test from rest: DIR flips at duty, n times. |
| `brake on`, `brake off`, `brake <ms>` | BRAKE on, off, or on for 1..10 000 ms. Stops everything first. |
| `stopcmp <duty>` | Stop test: coast from `<duty>`, then brake from `<duty>`, both logged at 1 kHz. |
| `brakerev <duty> <ms>` | Reversal through the brake: brake for `<ms>`, flip DIR, back to `<duty>`. |
| `brakep <0..5>` | Test only: ask for duty with the brake on. |
| `v <turns/s>` | Speed loop, signed. At most 3 turns/s. |
| `pos <counts>` | Position hold at here + counts. |
| `wig <amp> <ms> [n]` | Back-and-forth position test. |
| `kp`, `ki`, `kv`, `d0`, `kpp`, `vmax`, `pdz`, `slew`, `cpr`, `ilim`, `kb`, `kbe`, `lgp`, `lgd`, `lgw` `<x>` | Loop settings for this session (`save` to keep). |
| `sgp`, `sgv`, `sgd` `<x>` | Stall guard for this session (never saved). |
| `save`, `load`, `defaults`, `erase` | Settings: in v2 these use the settings file. Loop off and duty 0 first. |
| `clear` | Lift a latched loop fault. |
| `meas` | Measure the speed pin: edges in 1 s and share of time high. Use it at duty 0 before connecting a battery. |
| `R`, `panic`, `wdt`, `iwdt` | Test only: restart, crash, task watchdog hang, interrupt watchdog hang. They do not zero the duty first. Never with a battery connected. |
| `faulttest` | Test only: proves the duty-0 pin check. Battery off only. |
| `ftest q`, `ftest c` | Test only: inject a quadrature burst or a count jump into the loop's fault checks. |

### v2 additions

| Command | What it does |
|---|---|
| `cfg show` | All settings and their values (password masked). |
| `cfg get <key>`, `cfg set <key> <value>` | Read or change one setting. `cfg set <key> ""` empties a text setting. Refused with the reason if out of range, or if it affects motion while the wheel turns. |
| `cfg save`, `cfg load`, `cfg defaults` | Save to the settings file, reload it, or put every setting at its default (password kept). |
| `cfg export`, `cfg import` | Print the whole file (includes the password), or paste a JSON object within 10 s. |
| `cfg describe [key]` | Label, unit, group, default, range and explanation. |
| `cfg files`, `cfg selftest` | List the file system; run the on-board settings file test. |
| `preset list`, `preset load <name>`, `preset save <name>` | Gain presets. Built in: `C` and `D48`. |
| `sim on`, `sim off`, `sim stall on\|off` | Simulated wheel (see below). Only with the wheel stopped. |
| `inject ...` | Injected inputs for testing (see below). |
| `input` | The inputs and the drive state now, and why it is not running. |
| `wifi`, `wifi on`, `wifi off`, `wifi diag` | Setup mode state, start, end, radio details. `wifi txpower <2..8.5>` is a test command (back to 8.5 dBm at the next start). |
| `enctest [counts]`, `enctest stop` | Encoder self-test (see below). |
| `identify` | LED white for 10 s. |
| `looptime` | Main loop timing since the last call: passes, mean and largest gap. |
| `vstat start`, `vstat stop`, `vstat` | Speed error against the loop's target, and the longest gap between control ticks. |
| `drive` | Page drive state: armed or not, why, heartbeats counted and ignored, heartbeat gaps (median, p99, worst). |
| `lpdiag on`, `lpdiag quiet`, `lpdiag off` | Diagnostics: print every main loop pass over 20 ms (and with `on`, every web request). |

`cfg testcorrupt` is a test command: it cuts the settings file in half to prove the recovery at the next boot.

## HTTP API

Only while setup mode is on, at `http://192.168.4.1/`. No HTTP password: anyone on the access point already has the
setup password.

| Method and path | What it does |
|---|---|
| `GET /` | The page (gzipped). |
| `GET /api/status` | JSON: name, machine, position, side, forward direction, chip id, firmware, mode, speed (`tps`), target (`vt`), duty, direction, brake, loop, armed, faults in words, setup-mode time left, input readings for the mode in use, and the drive panel's state. |
| `GET /api/cfg` | JSON: every setting's value (`vals`), the preset names, and the description of every setting and group. The page is built from this. |
| `POST /api/cmd` | Body: one command line. Only `cfg show`, `cfg get`, `cfg set`, `cfg save`, `cfg load`, `cfg defaults`, `cfg describe`, `preset list/load/save`, `input`, `identify`, `wifi ...` and `looptime` are taken. Motion commands, `cfg get wifi_pass`, `cfg export` and the test commands are refused. Reply: the command's text reply. |
| `POST /api/drive` | Body: `<verb> <page token> [slider -1..1] [sequence] [s]`, verb `arm`, `beat`, `disarm`, `stop` or `brake`. With `s`, a heartbeat reply carries the drive status after its first line. |
| `POST /api/import` | Body: a settings JSON file (at most 6000 characters). Checked key by key like `cfg set`. The node keeps its own password. |
| `GET /settings.json` | The saved settings file, without the password. |

## Settings file

- `/settings.json` on a LittleFS file system in the flash. JSON, schema 2.
- Written at first boot. If the chip has a v1.6 saved set (in NVS), it is imported and the NVS set is left as it is.
- Unknown keys are kept. Presets are kept under `presets`.
- A corrupt file → the node runs on defaults and keeps the bad file as `/settings.bad.json`. A file of a newer schema
  is kept as `/settings.unused.json`. `erase` renames the file to `/settings.erased.json`; nothing is deleted.
- Defaults are gain set C in every mode. D48 (set C × 38.5 / 53.34, for a 53 V pack) is a preset, not a default.
- `bare_test_board` must stay `false` on any board with an encoder wired.

## Settings glossary

This table is generated from [src/cfgschema.h](../firmware/node-fw-v2/src/cfgschema.h) by
`host_tests --glossary <file.md>` (see [tests/glossary.md](../firmware/node-fw-v2/tests/glossary.md)). The page,
`cfg describe` and this table come from the same source. `ibus_range`, `range_lo` and `range_mid` are new in firmware
v2.3 (tested with injected receiver frames on the simulated wheel).

| Key | Label | Unit | Group | Level | Default | Range | Explanation |
|---|---|---|---|---|---|---|---|
| `name` | Node name | none | This node | Basic | node | 1..24 characters | A name for this node, shown on this page and in the status. |
| `machine` | Machine | none | This node | Basic | (empty) | 0..16 characters | The machine this node is fitted to, e.g. tank. Part of the Wi-Fi network name (WDL-machine-position-chip) from the next time setup mode starts. Empty is allowed: the network is then called WDL-node-&lt;chip&gt;. |
| `position` | Position on the machine | none | This node | Basic | (empty) | 0..16 characters | Where on the machine this wheel is, e.g. LF for left front. Also part of the Wi-Fi network name. |
| `side` | Side of the machine | none | This node | Basic | left | left \| right | Which side of the machine this wheel is on. In iBUS mode the steering stick speeds up one side and slows the other; this tells the node which one it is. Choices: left side\|right side |
| `fwd_dir` | Forward direction | none | This node | Basic | F | F \| R | Which motor direction drives the machine forward on this wheel (pot and iBUS modes, and driving from this page). Wheels on opposite sides usually need opposite settings. Check it with the wheel off the ground. Choices: F - the controller's DIR forward (encoder counts down)\|R - the controller's DIR reverse (encoder counts up) |
| `mode` | Control mode | none | How it is controlled | Basic | serial | serial \| pot \| ibus | Where the speed command comes from. Changing it stops the wheel; in pot and iBUS modes nothing moves until the throttle has been seen at neutral (safe start). Choices: serial - commands from a PC over USB, exactly as firmware v1.6\|pot and switches - a knob on the node sets the speed; forward/reverse, enable and brake switches\|FlySky iBUS - a FlySky radio receiver's iBUS output (throttle, steering and switch channels) |
| `speed_max` | Top speed | turns/s | Speed and acceleration | Basic | 1 | 0..3 | Wheel speed at full throttle in pot and iBUS modes. Driving from this page never goes faster either. |
| `ramp_up` | Speed-up rate | turns/s per s | Speed and acceleration | Basic | 1 | 0.1..20 | How quickly the target speed may rise. 1 means from standstill to 1 turn/s in one second. |
| `ramp_down` | Slow-down rate | turns/s per s | Speed and acceleration | Basic | 2 | 0.1..20 | How quickly the target speed may fall when the throttle is eased off or the wheel is told to stop. |
| `reverse` | On a reversal | none | Speed and acceleration | Basic | ramp | ramp \| brake \| immediate | What happens when the command changes direction while the wheel is turning. Choices: ramp - slow down through zero and speed up the other way, at the rates above\|brake - duty to 0 and the brake on until the wheel is still, then speed up the other way\|immediate - flip the direction at once, but only below the immediate-reversal limit (Advanced); faster than that it ramps |
| `brake_mode` | Brake when stopped | none | Braking | Basic | stop | coast \| stop \| hold | What the controller's BRAKE input does once the wheel has come to rest. Choices: coast - never brake; the wheel rolls freely\|stop - brake for the hold time once the wheel is still, then let go\|hold - keep braking as long as the throttle is at neutral |
| `brake_hold_ms` | Brake hold time | ms | Braking | Basic | 500 | 0..10000 | With 'stop': how long the brake stays on after the wheel is still. |
| `gainset` | Gain set in use | none | Tuning preset | Basic | C | 0..16 characters | The tuning preset whose speed-loop gains were last loaded. C was tuned on a pack of about 38 V; D48 is C scaled for about 53 V (a 48 V LiFePO4 pack). The wrong set for the pack makes the wheel sluggish or jumpy. Choosing a preset on this page loads its gains; typing a name here only renames, it loads nothing. |
| `cap` | Duty cap | % | Limits and protection | Advanced | 13 | 0..100 | The highest PWM duty the node will ever send, whatever any loop or command asks. At every start it is held to 13 % or less, as in firmware v1.6. |
| `drive_max` | Top speed from the page | turns/s | Limits and protection | Advanced | 0.5 | 0..3 | Driving from this page: the slider's full travel. Never faster than the top speed. Keep it low for first tests. |
| `immediate_max` | Immediate reversal speed limit | turns/s | Limits and protection | Advanced | 1 | 0..1 | An immediate reversal is allowed only below this wheel speed. At most 1: the node cannot measure motor current, so it cannot judge a harder reversal. |
| `brake_max_ms` | Longest brake wait | ms | Limits and protection | Advanced | 5000 | 500..10000 | Reversal by brake: if the wheel is not still after this long, the brake stays on and the node reports it instead of reversing. |
| `lgp` | Stall unlock: duty threshold | % | Limits and protection | Advanced | 3.5 | 1..20 | The motor controller can lock itself off when the motor seems stalled. If the duty is at least this and no encoder count arrives for the unlock delay, the node drops the duty to 0 for the unlock pulse, which releases the lock. Test rig only. |
| `lgd` | Stall unlock: delay | ms | Limits and protection | Advanced | 1500 | 0..20000 | How long at or above the threshold with no encoder movement before the unlock pulse. 0 turns the unlock off. Test rig only. |
| `lgw` | Stall unlock: pulse | ms | Limits and protection | Advanced | 60 | 10..500 | How long the duty is held at 0 to release the controller's lock. Test rig only. |
| `kp` | Proportional gain | % per turn/s | Speed loop tuning | Advanced | 2.6 | 0..200 | Duty added for each turn/s the wheel is off its target speed. Higher reacts harder; too high shakes and oscillates. Test rig only. |
| `ki` | Integral gain | % per turn | Speed loop tuning | Advanced | 40 | 0..2000 | Builds up extra duty while the speed stays below (or above) target, so a steady load is held at the right speed: duty per turn of accumulated error. Too high overshoots and hunts. Test rig only. |
| `kv` | Feed-forward | % per turn/s | Speed loop tuning | Advanced | 9.1 | 0..100 | Duty given at once for each turn/s of target speed, before any error appears. Close to what the motor really needs makes the loop calm. It depends on the pack voltage, which is why D48 is lower. Test rig only. |
| `d0` | Dead-band offset | % | Speed loop tuning | Advanced | 0.95 | 0..10 | Duty below which the motor does not turn at all. Added to every non-zero output so that small corrections still move the wheel. Too high makes slow speeds jerky. Test rig only. |
| `ilim` | Integral limit | % | Speed loop tuning | Advanced | 0 | 0..40 | The most duty the integral part may hold. 0 = automatic: the duty cap minus the dead-band offset. Test rig only. |
| `slew` | Output slew limit | % per s | Speed loop tuning | Advanced | 400 | 10..10000 | The fastest the output duty may change, a smoothing on top of everything else. 400 means 0 to 13 % in about 33 ms. Test rig only. |
| `kb` | Integral bleed rate | 1/s | Speed loop tuning | Advanced | 25 | 0..200 | When the wheel runs faster than wanted (a load came off, or the target dropped), the duty built up by the integral would keep pushing. While that lasts it is drained at this rate: 25 drains about 92 % in 0.1 s. 0 = off. This is not the BRAKE input. Test rig only. |
| `kbe` | Integral bleed threshold | turns/s | Speed loop tuning | Advanced | 0.03 | 0..1 | The bleed acts only when the speed error against the integral is bigger than this, so normal small corrections are left alone. Test rig only. |
| `kpp` | Position gain | 1/s | Position moves | Advanced | 6 | 0..100 | Serial pos and wig: speed asked for per count of position error (counts/s per count). Test rig only. |
| `vmax` | Position move top speed | turns/s | Position moves | Advanced | 0.5 | 0..3 | The fastest a position move may go. |
| `pdz` | Position dead zone | counts | Position moves | Advanced | 1 | 0..20 | Within this many counts of the target a position hold sends no output, so it does not hunt back and forth. |
| `cpr` | Encoder counts per turn | counts per turn | Encoder | Advanced | 328 | 100..2000 | Encoder counts in one wheel turn (every edge of both channels): 328 for the v3b hub. Every speed in turns/s depends on it. Change only for a different hub or encoder. |
| `pot_min` | Pot reading at zero | ADC counts (0..4095) | Pot and switches | Advanced | 100 | 0..4095 | The raw reading with the knob at its zero end (shown live in the inputs panel). Anything below counts as zero. |
| `pot_max` | Pot reading at full | ADC counts (0..4095) | Pot and switches | Advanced | 3900 | 0..4095 | The raw reading with the knob at full. Must be at least 200 above the zero reading. |
| `pot_dead` | Pot dead zone | % of travel | Pot and switches | Advanced | 5 | 0..50 | The first part of the knob's travel that still means stop, so a knob resting near zero does not creep. |
| `pot_filter_ms` | Pot smoothing | ms | Pot and switches | Advanced | 50 | 0..1000 | Smoothing on the knob reading: larger is steadier but slower to follow. 0 = none. |
| `sw_rev` | Forward/reverse switch fitted | none | Pot and switches | Advanced | true | true \| false | Yes: a switch from GPIO11 to ground picks the direction (closed = reverse). No: always forward. |
| `sw_enable` | Enable switch fitted | none | Pot and switches | Advanced | true | true \| false | Yes: the wheel runs only while the switch from GPIO9 to ground is closed. No: always enabled. |
| `sw_brake` | Brake button fitted | none | Pot and switches | Advanced | true | true \| false | Yes: a normally-closed button from GPIO12 to ground; pressing it (opening the circuit), or a broken wire, stops the wheel and brakes. No: ignored. |
| `ibus_thr` | Throttle channel | channel (0 = none) | FlySky iBUS | Advanced | 2 | 0..14 | The receiver channel of the throttle stick, 1 to 14. iBUS mode needs one. |
| `ibus_steer` | Steering channel | channel (0 = none) | FlySky iBUS | Advanced | 1 | 0..14 | The channel of the steering stick, mixed in by the steering gain (see side). 0 = no steering. |
| `ibus_brake` | Brake channel | channel (0 = none) | FlySky iBUS | Advanced | 0 | 0..14 | A switch channel that stops the wheel and brakes while it is on. 0 = none. |
| `ibus_enable` | Enable channel | channel (0 = none) | FlySky iBUS | Advanced | 5 | 0..14 | A switch channel that must be on for the wheel to run. 0 = always enabled. |
| `ibus_range` | Speed-range channel | channel (0 = none) | FlySky iBUS | Advanced | 0 | 0..14 | A 3-position switch channel that picks low, middle or full speed: it scales the top speed for throttle and steering together; a change while moving goes through the normal ramps. A 2-position switch gives low and full. Below 1250 us = low, 1250 to 1750 us = middle, above 1750 us = full. 0 = none: always full. |
| `range_lo` | Speed range: low | share of top speed | FlySky iBUS | Advanced | 0.33 | 0.05..1 | Top speed with the speed-range switch in its low position, as a share of the top speed. 0.33 = a third. |
| `range_mid` | Speed range: middle | share of top speed | FlySky iBUS | Advanced | 0.66 | 0.05..1 | Top speed with the speed-range switch in its middle position. The high position is always the full top speed. |
| `ibus_steer_gain` | Steering gain | share of full throttle | FlySky iBUS | Advanced | 0.5 | 0..2 | How much full steering adds to one side and takes from the other. 0.5 = half of full throttle. |
| `ibus_dead_us` | Stick dead band | us | FlySky iBUS | Advanced | 20 | 0..100 | Stick movement either side of centre (1500 us) that still counts as neutral. |
| `ibus_timeout_ms` | Signal-lost timeout | ms | FlySky iBUS | Advanced | 200 | 50..1000 | No good frame from the receiver for this long counts as signal lost: the wheel stops and brakes. |
| `ibus_bad_run` | Bad frames in a row | frames | FlySky iBUS | Advanced | 5 | 1..50 | This many frames with a bad checksum in a row also count as signal lost. |
| `ibus_fs_lo` | Failsafe: low threshold | us | FlySky iBUS | Advanced | 950 | 800..1000 | Any channel in use reading below this is taken as the receiver's failsafe (transmitter off): stop. Set the transmitter's failsafe for the throttle below it, e.g. 900 us. |
| `ibus_fs_hi` | Failsafe: high threshold | us | FlySky iBUS | Advanced | 2050 | 2000..2200 | Any channel in use reading above this is also taken as failsafe or rubbish: stop. |
| `ibus_sw_on_us` | Switch on level | us | FlySky iBUS | Advanced | 1700 | 1100..1900 | A switch channel (enable, brake) counts as on above this. |
| `wifi_pass` | Setup password | none | Wi-Fi setup | Advanced | (made per chip) | 8..63 characters | The password of this node's setup network, made at random for each chip; 8 to 63 characters. A new one takes effect the next time setup mode starts; devices that saved the old one must forget it then. |
| `wifi_idle_s` | Setup mode idle time | s | Wi-Fi setup | Advanced | 300 | 60..1800 | Setup mode switches itself off after this long with no page activity (not while driving from the page). |
| `bare_test_board` | Bare test board | none | Board | Advanced | false | true \| false | Yes only on a board with nothing connected to the encoder pins: it allows the encoder self-test (enctest), which drives those pins. Never on a wired node. |

## Building and flashing

Tools we used: arduino-cli 1.2.0 with the ESP32 Arduino core 3.2.1 (ESP-IDF 5.4.2), esptool, Python 3. Nothing else
is downloaded: cJSON, LittleFS, WiFi, the ESP-IDF web server and DNSServer all come with the core.

Build (from the folder that holds `firmware/`):

```
arduino-cli compile --fqbn esp32:esp32:esp32s3:USBMode=hwcdc,CDCOnBoot=cdc,PSRAM=enabled,PartitionScheme=min_spiffs --build-path build/node-fw-v2 firmware/node-fw-v2
```

- `min_spiffs` is the core's stock table: NVS 20 KB at 0x9000, two app slots of 1920 KB (0x10000 and 0x1F0000),
  LittleFS 128 KB at 0x3D0000, core dump 64 KB at 0x3F0000. The second app slot is kept for a later update over Wi-Fi.
- Size: firmware v2.3 is 1 152 830 bytes, 58 % of one slot.
- Build `src/page_gz.h` from the page first if you changed `web/page.html` (next section).

Flash with esptool (the S3's native USB enters download mode by itself on our boards; no button needed):

```
esptool.py --chip esp32s3 --port <port> write_flash -z 0x0 node-fw-v2.ino.bootloader.bin 0x8000 node-fw-v2.ino.partitions.bin 0xe000 boot_app0.bin 0x10000 node-fw-v2.ino.bin
```

- `boot_app0.bin` is in the ESP32 core's `tools/partitions/` folder.
- Check that the port is the board you mean before writing. We read the chip type and MAC address in the same esptool
  connection and write only on a match.
- First boot on a new flash layout formats the 128 KB LittleFS (a few seconds, and some one-time mount messages).
  It then writes the settings file, imports a v1.6 saved set if there is one, and makes the setup password.
- After flashing a board with an encoder wired: check `cfg show`, keep `bare_test_board` false, and run `meas` at
  duty 0 before any battery is connected.

Going back to v1.6: build `firmware/baseline-v1.6/node-test/` with the same FQBN but without `,PartitionScheme=min_spiffs`
(v1.6 uses the default table), and flash its four files at the same addresses. Our own v1.6 binaries are not in this
repository (they carry build-machine paths); `SHA256SUMS-tested-binaries.txt` lists the ones we tested, and a build
with other tool versions will not match them byte for byte. v2 never writes v1.6's saved set, so v1.6 boots with
whatever set it had.

## The web page build

The page source is [web/page.html](../firmware/node-fw-v2/web/page.html): one file, no outside resources.
[tools/build_page.py](../firmware/node-fw-v2/tools/build_page.py) gzips it into
[src/page_gz.h](../firmware/node-fw-v2/src/page_gz.h), which the firmware serves with `Content-Encoding: gzip`.

```
python firmware/node-fw-v2/tools/build_page.py           (write src/page_gz.h)
python firmware/node-fw-v2/tools/build_page.py --check   (exit 1 if src/page_gz.h is not built from the current page)
```

Python standard library only. The gzip has no timestamp, so the same page always gives the same bytes. The header
carries the page's SHA-256.

## Host tests

[tests/host_tests.cpp](../firmware/node-fw-v2/tests/host_tests.cpp) tests the plain C++ parts on a PC: the settings
table (ranges, words, cross checks, the access point name), the iBUS parser, mixing and failsafe, pot scaling, the
simulated wheel and the drive control (safe start, ramps, reversals, brake). It is one file with the standard C
library only, so any C++ compiler should build it. We have built it only with MSVC 2017, through
[tests/run_host_tests.bat](../firmware/node-fw-v2/tests/run_host_tests.bat).

- No arguments: run the tests, print `host tests: N passed, M failed`, exit 1 on any failure.
- `--glossary <file.md>`: write the settings table as markdown (the glossary above).
- `--apicfg <file.json>`: write the `/api/cfg` description, for working on the page on a PC.

The JSON side of the settings file (cJSON) is tested on the board with `cfg selftest`.

## Testing without a motor: simulated wheel and injected inputs

All firmware v2 testing so far used these. Results from them are marked "simulated wheel" in
[test-results.md](test-results.md).

**Simulated wheel** (`sim on`, [src/simwheel.h](../firmware/node-fw-v2/src/simwheel.h)):

- Only with the wheel stopped. Off at every boot, never saved.
- While on, the real speed pin is held at 0. DIR and BRAKE pins work as usual.
- A 1 kHz timer turns the duty, DIR and BRAKE into encoder counts. They join the hardware and software counts, so
  every command, loop, ramp, brake and fault check sees them.
- Model: steady speed 36 counts/s per 1 % above 0.95 % duty (set C at 38.5 V), first-order response with time
  constants 0.15 s driven, 1.5 s at duty 0, 0.05 s braked. It is for testing logic, not a motor model.
- `sim stall on` holds it at 0 (a forced stall).

**Injected inputs** (`inject ...`), in place of the real pins:

| Command | Effect |
|---|---|
| `inject pot <0..4095>` | Pot reading instead of the ADC. |
| `inject sw <rev\|brake\|enable\|boot> <0\|1>` | Switch pin level. 0 = low = contact closed to ground. `boot 0` = BOOT held. |
| `inject ibus good\|corrupt\|failsafe\|stop` | Built-in frame source every 7 ms: good frames, bad checksums, failsafe (throttle 900 µs), or no frames. |
| `inject ch <1..14> <800..2200>` | Set one channel of the built-in source (µs). |
| `inject ibus <hex bytes>` | Raw bytes into the parser. |
| `inject off` (or `inject pot off`, `inject sw <name> off`) | Back to the real pins and UART. |

**Encoder self-test** (`enctest [counts]`): the chip drives its own encoder pins with quadrature from a 20 kHz timer,
ramping to 6000 counts/s and back, forward and reverse, until at least `counts` (default 2 000 000) have gone by. At
every stop the hardware and software counts must equal the generated count exactly. The pins go back to inputs at the
end. It runs only with `sim on`, `bare_test_board` true, serial mode and the wheel stopped. **Never set
`bare_test_board` true on a board with sensors wired**: the test drives those pins.

## Source files

| File | What is in it |
|---|---|
| [node-fw-v2.ino](../firmware/node-fw-v2/node-fw-v2.ino) | The v1.6 core: encoder counter, speed output, DIR, BRAKE, loops, safety, serial commands. |
| [v2_cfg.ino](../firmware/node-fw-v2/v2_cfg.ino) | Settings file, `cfg` and `preset` commands. |
| [v2_input.ino](../firmware/node-fw-v2/v2_input.ino) | Simulated wheel, pot and iBUS modes, injected inputs, the page drive and its dead-man. |
| [v2_wifi.ino](../firmware/node-fw-v2/v2_wifi.ino) | Setup mode, access point, HTTP handlers, `enctest`. |
| [src/cfgschema.h](../firmware/node-fw-v2/src/cfgschema.h) | The settings table: every key's label, unit, group, default, range and explanation. |
| [src/drivectl.h](../firmware/node-fw-v2/src/drivectl.h) | Safe start, ramps, reversal and brake behaviour. |
| [src/ibus.h](../firmware/node-fw-v2/src/ibus.h) | iBUS frame parser and channel helpers. |
| [src/potin.h](../firmware/node-fw-v2/src/potin.h) | Pot scaling and smoothing. |
| [src/simwheel.h](../firmware/node-fw-v2/src/simwheel.h) | The simulated wheel. |
| [src/webshim.h](../firmware/node-fw-v2/src/webshim.h) | Small wrapper around the ESP-IDF HTTP server; requests are answered in the main loop. |
| [src/lpprof.h](../firmware/node-fw-v2/src/lpprof.h) | Main loop profiling for `lpdiag`. |
| [src/page_gz.h](../firmware/node-fw-v2/src/page_gz.h) | The page, gzipped. Generated: do not edit. |
| [web/page.html](../firmware/node-fw-v2/web/page.html) | The setup page source. |

Libraries, all shipped with the ESP32 Arduino core 3.2.1: cJSON 1.7.18 (MIT), LittleFS (littlefs BSD-3-Clause; core
wrapper LGPL-2.1+), WiFi and DNSServer (core, LGPL-2.1+), ESP-IDF `esp_http_server` (Apache-2.0).
