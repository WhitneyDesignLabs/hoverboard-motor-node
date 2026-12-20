# Node interface

**Node interface version 5. Matches firmware v2.12b-t91**, the build on every node chip (20 Dec 2026). Version 5
came with v2.12-t91; v2.12a-t91 and v2.12b-t91 changed its brake settings and rules without a new version. What
version 5 adds is in section 14 and in the table in section 12; with every setting at its default a v2.12b node
drives as v2.11b does, except where a fix removes a fault (section 14). Version 4 matched v2.11-t89 and v2.11b-t90;
version 3 matched v2.9-t84 and v2.10b-t86.

This file says how a computer talks to one HoverNode wheel node. It is written from the firmware source
(`firmware/node-fw-v2/`, build v2.12b-t91), not from memory. Where it says "measured", the number
comes from a bench log, not from the source. Changes by version are listed in section 12. The `id`, `s` and `R`
examples are real v2.8 lines from a board (a controller-side test on a Raspberry Pi); no board ran v2.9 then, so what is new
in version 3 is shown from the host test build, and says so.

**This public copy** is the workshop's interface file with three kinds of change: chip addresses in the examples
are replaced with `XX:XX:XX:XX:XX:XX`, the bench board's label with "the bench board", and pointers to private
work notes and logs are taken out. "Task NN" marks the workshop task that made or measured a thing, as in the
firmware's comments.

It is for a programmer who has never seen a node. You need no electronics to use it.

---

## 1. What a node is

- One node drives one wheel: an ESP32-S3 board, a RioRand motor controller, a hub motor and an encoder.
- The node holds a wheel speed that it is given, in turns per second. It measures the speed itself from the encoder
  and runs its own closed speed loop at 200 times a second.
- It can brake: it switches the motor controller's BRAKE input on and off.
- It watches for faults: lost encoder counts, a runaway, a wrong direction, a stall. On any of them it stops the
  wheel by itself and says why.
- It stops by itself if its commander goes quiet. Over USB that takes 1 second with no `k` or motion command from
  you (status polls do not count, since version 2).
- It never moves at power-up. It starts at duty 0, brake off, the duty cap held to 13 % or less.
- It does **not** plan paths, know where it is on the machine, or know about the other wheels. It does not measure
  current or battery voltage. It does not ramp a serial speed command for you (see section 4).
- It takes its driving from one place at a time, its **control mode**: USB serial, a knob, or a FlySky radio.

## 2. Identity

| What | Example | How to read it |
|---|---|---|
| Chip id | `XX:XX:XX:XX:XX:XX` | The USB serial number of the port, from the operating system (pyserial: `serial_number`). It is the chip's MAC address. `id` prints it (version 2). Over HTTP, `/api/status` gives the last four hex digits as `chip` (`XXXX`). |
| Name | `node` | `cfg get name`. Setting, 1 to 24 characters. |
| Machine | (empty) | `cfg get machine`. Setting, 0 to 16 characters, for example `tank`. |
| Position | (empty) | `cfg get position`. Setting, 0 to 16 characters, for example `LF`. Free text. |
| Side | `left` | `cfg get side`. `left` or `right`. Used only by the radio's steering mix. |
| Forward direction | `F` | `cfg get fwd_dir`. `F` or `R`. See section 3. |
| Firmware version | `node-fw-v2 v2.9-t84` | `id` gives the build (`fw=v2.9-t84`) and the interface version (`iface=3`). Also in the boot lines, and over HTTP in `/api/status` `fw` and `iface`. |
| Reset reason, boot count | `rst=USB boot=2` | On every `R` line and in `s`. See section 5. |
| Everything above at once | see below | `id`: one line, every mode, no side effects, never stops the wheel. No password. |

`id` (since version 2). A real line from the bench board on v2.8-t82, read on a Raspberry Pi (address replaced):

```
>> id
# id chip=XX:XX:XX:XX:XX:XX fw=v2.8-t82 iface=2 name="node" machine="" position="" side=left fwd_dir=F mode=serial
```

v2.9 prints the same line with `fw=v2.9-t84 iface=3` (host test build, `tests/host_tests.cpp`). Since version 4 the
line ends with ` unlock=0` or ` unlock=1` (the speed unlock, section 13), and says `fw=v2.11-t89 iface=4`.

Text settings are in double quotes and may hold spaces (the settings refuse quote characters, so a quote always ends
the value). The other fields are single words. The order is fixed.

Real line from the PC's port list (`2026-12-17_t80_flash.txt`):

```
port COM5: USB Serial Device (COM5) | USB VID:PID=303A:1001 SER=XX:XX:XX:XX:XX:XX
```

USB vendor and product: `303A:1001` (Espressif's own USB serial). Every node has the same VID and PID, so tell nodes
apart by the serial number, never by the port name.

Name, machine and position are free text that a person types. Two nodes can have the same name. The chip id is the
only thing that is unique.

## 3. Units and signs

| Quantity | Unit | Notes |
|---|---|---|
| Speed | turns/s of the wheel | Speeds on the wire are signed. Some lines also give counts/s. |
| Position | counts | Every edge of both encoder channels. `cpr` counts per turn: **328** on our drums. `cpr` is a setting (100 to 2000). |
| Duty | % of the PWM, 0 to 100 | What the node sends to the motor controller. Never above the cap. |
| Time | ms | Node uptime in `R` lines and in event lines (`t=`). |

### Which way is positive

On the wire the sign follows the encoder:

- **+ = the encoder counts up = the motor controller's DIR "R"**
- **- = the encoder counts down = DIR "F"**

That is the sign of `v`, `pos`, `wheel=`, `vt=`, `tps=`, `cps=` and the `L` lines. It is the same on every node. It
says nothing about which way the machine moves.

Two settings connect it to the machine:

- **`fwd_dir`** says which DIR drives the machine forward on this wheel. `F`: forward = counts down = negative on
  the wire. `R`: forward = counts up = positive. Wheels on opposite sides of a machine usually face opposite ways,
  so they usually have opposite settings.
- **`side`** says whether the wheel is on the left or the right. Only the radio's steering mix uses it. Its default
  is `left`, so a node whose `side` was never set mixes as a left wheel: with the throttle at neutral, steering right
  turns it forward and steering left turns it backward, at up to `ibus_steer_gain` (0.5) of full speed (forward as
  `fwd_dir` says). A controller-side test saw exactly that on the bench board. On a right wheel, set `side right`.

**The serial `v` command does not use `fwd_dir` or `side`.** It takes the wire sign as it is. In pot mode, radio
mode and the setup page's drive, the node applies `fwd_dir` itself. So a controller that drives over serial must
convert:

```
v_wire = v_machine x (-1 if fwd_dir is F, +1 if fwd_dir is R)
```

### Worked example

Two wheels, left front `LF` with `fwd_dir F` and right front `RF` with `fwd_dir R`. (Which setting each wheel needs
depends on how its hub is mounted. Check it with the wheel off the ground.)

| Wanted | LF sends | RF sends | LF reads back `wheel=` | RF reads back `wheel=` |
|---|---|---|---|---|
| Machine forward at 0.5 turns/s | `v -0.5` | `v 0.5` | about -0.500 | about +0.500 |
| Machine backward at 0.3 turns/s | `v 0.3` | `v -0.3` | about +0.300 | about -0.300 |
| Spin right on the spot at 0.2 (left forward, right back) | `v -0.2` | `v -0.2` | about -0.200 | about -0.200 |

Read back, multiply by the same factor to get the machine's sign: LF -0.5 x -1 = +0.5 forward.

Over HTTP, `/api/status` gives both signs: `tps` and `vt` in the wire sign, `tps_fwd` and `vt_fwd` in the machine's
sign.

## 4. The logical messages

These are the messages an upstream controller needs, whatever the link. The last column says which USB serial text
carries each one today. Section 8 gives the exact text.

| Message | Meaning | Arguments and range | The node's answer | Carried today by |
|---|---|---|---|---|
| **Set speed** | Hold this wheel speed. | turns/s, signed (wire sign), \|v\| up to 3 (up to 30 with the speed unlock on, version 4). | `# v -0.500 turns/s = -164.0 counts/s`, after `# loop v start ...` if the loop was off. Or a refusal. | `v <turns/s>` (serial mode only) |
| **Stop** | Duty 0 now, speed loop off. The wheel coasts (no brake) in serial mode. | none | `# loop off (x) ...` then `# stop (x)` | `x`, or an empty line |
| **Brake on** | Stop as `x`, then the BRAKE input on. Speed commands are refused while it is on. | none | `# brake ON (on) \| GPIO8 reads HIGH \| ...` | `brake on` |
| **Brake for a time** | As brake on, released after the time. | 1 to 10000 ms | `# brake ON (timed) ...`, `# brake off in 200 ms` | `brake <ms>` |
| **Brake off** | BRAKE input off. Duty stays 0 until a new command. | none | `# brake off (off) \| GPIO8 reads LOW \| ...` | `brake off` |
| **Clear a fault** | Lift a latched speed-loop fault. | none | `# fault cleared (was: ...)` or `# clear: no fault latched` | `clear` |
| **Read status** | What the node is doing now. | none | One line each; see section 5. | `s`, `input`, and the `R` lines the node sends by itself |
| **Read a setting** | One setting's value. | a key (section 5 table) | `# cfg name=node` | `cfg get <key>` |
| **Read all settings** | Every setting; the password is masked. | none | Several `# cfg ...` lines | `cfg show` |
| **Write a setting** | Change one setting now (not saved). In pot and radio modes a setting of the drive class puts the drive back into safe start; one with no effect leaves it running (section 6). | key and value; checked against its range | `# cfg mode=ibus (in use; cfg save to keep)` or `# cfg set refused: ...` | `cfg set <key> <value>` |
| **Save** | Write the settings in use to flash, so a restart keeps them. Only with the loop off, duty 0 and no test running (version 2). | none | `# cfg saved: /settings.json, save #6, schema 2, 1074 bytes`, or `# cfg save refused: loop off and duty 0 first (the wheel is being driven)` | `cfg save` |
| **Identify** | Flash the node's LED white for 10 s, so a person can find it. | none | `# identify: LED flashes white for 10 s` | `identify` |
| **Keep alive** | Proof that the controller still wants the wheel to move. | none | no reply | `k` (or any motion command; status polls do not count, see section 6) |
| **Who are you** | The node's identity, firmware and interface version. | none | `# id chip=... fw=... iface=5 ... unlock=0` (section 2) | `id` |
| **Zero the position** | Set the encoder count to 0. Only with the wheel still. | none | `# zeroed` | `z` |

Things to know about **set speed**:

- The node does **not** ramp a serial `v`. The target jumps to the new value; only the output duty is smoothed
  (400 % per second by default). The settings `speed_max`, `ramp_up_s`, `ramp_down_s` and `reverse` apply to the knob, the
  radio and the page, not to `v`. A controller that wants gentle starts must send a series of `v` values itself.
- `v` starts the speed loop if it is off. Starting is refused if a fault is latched, the brake is on, the duty or
  duty target is above 0 (a `p` is running), or the speed output has failed. While the loop runs, a new `v` changes
  the target at once. `v` is refused when the mode is not serial (since version 4, except in radio mode with the handover switch on:
  section 13), when setup mode is on, and during a `pos` or
  `wig` test. Section 8 lists the refusal texts.
- `v 0` keeps the loop on with the output at 0. It does not brake.
- A `v` must be followed by another `v`, a `k` or another motion command within 1 second, or the node stops
  (section 6). Status polls do not keep it running.

There is also an open-loop command, `p <duty %>` (duty target, rising at most 10 % per second). It is a test command.
A controller should use `v`.

### All settings

Every setting, as the firmware's own table gives it (exported by running the host test build,
`host_tests --apicfg`). "Motion" = changes only with the wheel stopped (section 6). "Drive" (version 2): what an
accepted change does to a running pot, radio or page drive. "safe start" = the drive class: the drive disarms and
waits for neutral. "no effect" = the drive runs on. The six "no effect" settings cannot change how the wheel is
driven or stopped; any setting in doubt is in the drive class. Units as in the table.

| Key | What | Values | Default | Unit | Motion | Drive |
|---|---|---|---|---|---|---|
| `name` | Node name | 1..24 characters | node |  |  | no effect |
| `machine` | Machine | 0..16 characters | (empty) |  |  | no effect |
| `position` | Position on the machine | 0..16 characters | (empty) |  |  | no effect |
| `side` | Side of the machine | left \| right | left |  | yes | safe start |
| `fwd_dir` | Forward direction | F \| R | F |  | yes | safe start |
| `mode` | Control mode | serial \| pot \| ibus | serial |  | yes | safe start |
| `speed_max` | Top speed (knob, radio, page) | 0..3 (0..30 with `unlock`) | 1 | turns/s | yes | safe start |
| `ramp_up_s` | Speed-up time: seconds from stop to top speed (knob, radio, page; version 5, was `ramp_up`) | 0.1..30 | 1 | s | yes | safe start |
| `ramp_down_s` | Slow-down time: seconds from top speed to stop (version 5, was `ramp_down`) | 0.1..30 | 0.5 | s | yes | safe start |
| `reverse` | On a reversal (knob, radio, page) | ramp \| brake \| immediate | ramp |  | yes | safe start |
| `brake_mode` | Brake when stopped | coast \| stop \| hold | stop |  | yes | safe start |
| `brake_hold_ms` | Brake hold time | 0..10000 | 500 | ms | yes | safe start |
| `brake_release` | After a brake | resume \| neutral | resume |  | yes | safe start |
| `brake_stop_above` | Brake to stop above: the full BRAKE on a stop or reversal while the wheel is faster than this (version 5, from v2.12a-t91) | 0..30 (0 = off) | 0 | turns/s | yes | safe start |
| `gainset` | Gain set in use (a label) | 0..16 characters | C |  |  | no effect |
| `unlock` | Speed unlock (version 4) | true \| false | false |  | yes | safe start |
| `cap` | Duty cap | 0..100 | 13 | % | yes | safe start |
| `drive_max` | Top speed from the page | 0..3 (0..30 with `unlock`) | 0.5 | turns/s | yes | safe start |
| `immediate_max` | Immediate reversal speed limit | 0..1 | 1 | turns/s | yes | safe start |
| `brake_max_ms` | Longest brake wait | 500..10000 | 5000 | ms | yes | safe start |
| `lgp` | Stall unlock: duty threshold | 1..20 | 3.5 | % | yes | safe start |
| `lgd` | Stall unlock: delay | 0..20000 | 1500 | ms | yes | safe start |
| `lgw` | Stall unlock: pulse | 10..500 | 60 | ms | yes | safe start |
| `kp` | Proportional gain | 0..200 | 2.6 | % per turn/s | yes | safe start |
| `ki` | Integral gain | 0..2000 | 40 | % per turn | yes | safe start |
| `kv` | Feed-forward | 0..100 | 9.1 | % per turn/s | yes | safe start |
| `d0` | Dead-band offset | 0..10 | 0.95 | % | yes | safe start |
| `ilim` | Integral limit | 0..40 | 0 | % | yes | safe start |
| `slew` | Output slew limit | 10..10000 | 400 | % per s | yes | safe start |
| `kb` | Integral bleed rate | 0..200 | 25 | 1/s | yes | safe start |
| `kbe` | Integral bleed threshold | 0..1 | 0.03 | turns/s | yes | safe start |
| `kpp` | Position gain | 0..100 | 6 | 1/s | yes | safe start |
| `vmax` | Position move top speed | 0..3 (0..30 with `unlock`) | 0.5 | turns/s | yes | safe start |
| `pdz` | Position dead zone | 0..20 | 1 | counts | yes | safe start |
| `cpr` | Encoder counts per turn | 100..2000 | 328 | counts per turn | yes | safe start |
| `pot_min` | Pot reading at zero | 0..4095 | 100 | ADC counts | yes | safe start |
| `pot_max` | Pot reading at full | 0..4095 | 3900 | ADC counts | yes | safe start |
| `pot_dead` | Pot dead zone | 0..50 | 5 | % of travel | yes | safe start |
| `pot_filter_ms` | Pot smoothing | 0..1000 | 50 | ms | yes | safe start |
| `sw_rev` | Forward/reverse switch fitted | true \| false | true |  | yes | safe start |
| `sw_enable` | Enable switch fitted | true \| false | true |  | yes | safe start |
| `sw_brake` | Brake button fitted | true \| false | true |  | yes | safe start |
| `ibus_thr` | Throttle channel | 0..14 | 2 | channel (0 = none) | yes | safe start |
| `ibus_steer` | Steering channel | 0..14 | 1 | channel (0 = none) | yes | safe start |
| `ibus_brake` | Brake channel | 0..14 | 0 | channel (0 = none) | yes | safe start |
| `ibus_enable` | Enable channel | 0..14 | 5 | channel (0 = none) | yes | safe start |
| `ibus_range` | Speed-range channel | 0..14 | 0 | channel (0 = none) | yes | safe start |
| `range_lo` | Speed range: low | 0.01..1 (0.05..1 before version 5) | 0.33 | share of top speed | yes | safe start |
| `range_mid` | Speed range: middle | 0.01..1 (0.05..1 before version 5) | 0.66 | share of top speed | yes | safe start |
| `ibus_steer_gain` | Steering gain | 0..2 | 0.5 | share of full throttle | yes | safe start |
| `ibus_dead_us` | Stick dead band | 0..100 | 20 | us | yes | safe start |
| `ibus_timeout_ms` | Signal-lost timeout | 50..1000 | 200 | ms | yes | safe start |
| `ibus_bad_run` | Bad frames in a row | 1..50 | 5 | frames | yes | safe start |
| `ibus_frozen_ms` | Frozen radio stop | 0..5000 (0, or 300..5000) | 3000 | ms | yes | safe start |
| `ibus_flag_lost` | Lost-link mark | true \| false | true |  | yes | safe start |
| `ibus_fs_lo` | Failsafe: low threshold | 800..1000 | 950 | us | yes | safe start |
| `ibus_fs_hi` | Failsafe: high threshold | 2000..2200 | 2050 | us | yes | safe start |
| `ibus_sw_on_us` | Switch on level | 1100..1900 | 1700 | us | yes | safe start |
| `ibus_auto` | Handover switch channel (version 4) | 0..14 | 0 | channel (0 = none) | yes | safe start |
| `ibus_line_ms` | Channel line rate (version 4) | 0, or 100..5000 | 500 | ms (0 = off) |  | no effect |
| `wifi_pass` | Setup password | 8..63 characters | hovernode (public; a changed one is secret) |  |  | no effect |
| `wifi_idle_s` | Setup mode idle time | 60..1800 | 300 | s |  | no effect |
| `bare_test_board` | Bare test board | true \| false | false |  | yes | safe start |

`cfg describe <key>` prints the full explanation of one setting; `cfg describe` prints all 62.

Text settings take printable ASCII with no quotes or backslashes. Spaces are allowed (`cfg set position left
front`). `cfg set <key> ""` sets an empty text. True/false settings also take `1`/`0`, `on`/`off`, `yes`/`no`.

Some checks look at more than one setting: `pot_max` at least 200 above `pot_min`; no radio channel used twice;
`range_lo` not above `range_mid`; `mode ibus` needs a throttle channel; since version 4, `ibus_auto` shares no channel
with the other five, and a speed above 3 needs `unlock true`. A `cfg set` that breaks one is refused.

The speed-loop gains also have older one-word commands (`kp 2.6`, `cap 13`, and so on, from firmware v1.6). They
change the value in use like `cfg set`, but see section 6: they skip the "stopped" check.

**The setup password.** Since version 4 a new chip, factory settings and BOOT held 10 s give `hovernode`, which is
public. A password changed from it is a secret, as before: `cfg show` and `/api/cfg` mask it. But `cfg get wifi_pass` prints it in clear, `cfg export`
prints the whole settings file with it, and the node prints it on USB every time setup mode starts. Never write it to
a log, a file in Git or a report.

## 5. Status

A controller reads status three ways over USB:

- **`R` lines**, which the node sends by itself.
- **`s`**, which gives one `# status` line.
- **`input`**, which gives the drive state and the measured speed. It adds a second line in pot or radio mode.

Since version 2 the `R` line ends in ` flt=<code> stop=<code> stops=<n>` and the `s` line in
` | flt=<code> stop=<code> stops=<n>`, after everything that was there before (a parser that reads by name, or by
position from the start, keeps working; one that checks how the line ends must allow the new fields).
**Since version 3 the `R` line goes on, after `stops=`, with ` vt=<t/s> en=<0|1> arm=<0|1> ph=<word> rx=<word>
rxsame=<ms>`**: the drive and radio state (below). The `s` line is unchanged. And since version 3 the `s`, `input`
and `R` lines leave the node whole or not at all (section 8, trap 2). **But v2.9-t84 loses about 1 idle `R` line in
16** (measured, Task 85); v2.10b-t86 loses none (section 8, "What arrives, measured").

### What each field means

| Field | Where | Unit / values | How fresh |
|---|---|---|---|
| Measured speed | `input`: `wheel=` | turns/s, wire sign | Worked out every 5 ms from the time between encoder edges. It lags by about half its window: about 12 ms at 1 turn/s, 45 ms at 0.3, 70 ms at 0.07. It reads 0 after 400 ms with no edge. |
| Average speed | `R`: `cps=`, `tps=` | counts/s, turns/s | The average since the previous `R` line (100 ms to 2 s). Older and coarser than `wheel=`. |
| Speed target, every mode | `R`: `vt=` (version 3); `/api/status` `vt` | turns/s, wire sign; 0 when there is none | The knob, radio or page drive's target after its ramps; in serial mode the running `v` loop's target; 0 with no speed loop, and during `pos` and `wig` (they hold a position). The same value as `/api/status` `vt`. |
| Speed target, knob / radio / page | `input`: `vt=` | turns/s, wire sign | Every 5 ms. After the ramps. `input`'s `vt=` stays 0 in serial `v` mode; the `R` line's `vt=` does not. |
| Duty | `R` and `s`: `duty=` | %, 0..cap | At the moment of the line. |
| Duty target, `p` only | `R` and `s`: `tgt=` | % | The open-loop target. It is 0 while a speed loop runs. |
| Cap | `R` and `s`: `cap=` | % | Now. |
| Position | `R` and `s`: `pos=` | counts, signed | Read at the moment of the line. Since boot or the last `z`. |
| Direction | `R`: `dir=`, `s`: `dir=` | `F` or `R` | The DIR output as last set. It is not the way the wheel is moving. |
| Brake | `R`: `brk=0/1`; `s`: `brake=off/ON`; `input`: `brake=off/ON`, `(input)` when the drive owns it | | Now. |
| Mode | `R`: `in=`; `s`: `in=` | serial, pot, ibus | Now. |
| Simulated wheel | `R`: `sim=`; `s`: `sim=` | 0 or 1 | Now. |
| Setup mode (Wi-Fi) | `s`: `wifi=` | `off`; `on` (setup mode, nobody joined); `client` (setup mode, someone joined) | Now. |
| Speed loop | `s` and `input`: `loop=` | off, v, pos, wig | Now. |
| Armed | `R`: `arm=` (version 3); `input`: `armed=` | 0 or 1; `R` prints `-` in serial mode | Knob and radio drive (and, in `input` and `/api/status`, the page drive). Means "would drive if the input asks". |
| Enable input | `R`: `en=` (version 3); `/api/status` `en` | 1 on, 0 off; `-` in serial mode (the enable switch and channel are not read there) | As the drive last read it: the pot switch, or the radio's enable channel from the last good frame. With no frames coming it keeps the last frame's value. |
| Drive phase | `R`: `ph=` (version 3); `input`: `phase=` | idle, run, brake-rev, stop-brake, hold, brake-held, fault-brake; `R` prints `-` in serial mode | Now. Table below. |
| Radio link | `R`: `rx=` and `rxsame=` (version 3); `/api/status` `rx`, `rxsame` | `rx=` word (table below), `-` outside radio mode; `rxsame=` ms, `-` outside radio mode | Now. **`rx=ok` is never printed for frames the node cannot vouch for: see below.** |
| Why the drive last stopped | `input`: `stopped for:` | text, `-` while armed | Kept until the next arm. |
| Why it is not running now | `input`: `now:` | text, `-` when running or in serial mode | Now. For example `throttle not at neutral (safe start)`, `signal lost (flagged)`, `loop fault latched: ...`, `Wi-Fi setup mode on`. |
| Radio input | `input`, second line `# input ibus frames ...` | frame counts, channel values in us, lost-link mark, frozen stop | Now. Radio mode, or while frames are injected. |
| Knob input | `input`, second line `# input pot ...` | raw ADC, throttle 0..1, switch pin levels | Now. Pot mode. |
| Latched fault | `R` and `s`: `flt=` (version 2); HTTP `/api/status` `flt` and `fault` (text). Also the `# LOOP FAULT:` line when it happens. | code, table below; 0 = none | Now. An output fault (code 6) shows before a speed-loop fault. |
| Reason for the last stop | `R` and `s`: `stop=`; `/api/status` `stop` (version 2) | code, table below; 0 = no stop since boot | Kept until the next stop. |
| Stops since boot | `R` and `s`: `stops=`; `/api/status` `stops` (version 2) | count | Goes up by 1 at every stop. A controller that sees it change knows a stop happened, even if it missed every line about it. |
| Output fault | `R` and `s`: `out=` | `pwm-ok`; `pwm-FAULT(pin-high-at-0)`; `pwm-FAILED(ledcAttach)` | Now. Anything but `pwm-ok` means the node refuses all speed until it restarts. |
| Uptime | `R`: `ms=` | ms since boot | Now. Wraps after 49.7 days. |
| Reset reason | `R` and `s`: `rst=` | POWERON, SW, PANIC, INT_WDT, TASK_WDT, WDT, BROWNOUT, USB, EXT, ... | Since this boot. |
| Boot count | `R` and `s`: `boot=` | 1 after power-on, +1 for every restart without a power loss | Since power-on. |
| Stall guard settings | `s`: `sg=` | duty % / turns/s / ms | Now. |
| Gains and loop settings | `s`: after `loop=` | | Now. |
| Settings source | `s`: `set=` | e.g. `file v2 (save #6)` | Since boot or the last save or load. |

### The codes (version 2)

The numbers are fixed: a code is never renumbered, new ones are added. The words the node prints stay as they were.
Source: `firmware/node-fw-v2/src/nodeiface.h`.

**Latched fault, `flt=`:**

| Code | Fault | Cleared by |
|---|---|---|
| 0 | none | |
| 1 | count lost | `clear` (or the enable input off and on in pot and radio modes) |
| 2 | quadrature error burst | the same |
| 3 | runaway | the same |
| 4 | wrong direction | the same |
| 5 | stalled at cap | the same |
| 6 | speed output fault: speed pin high at duty 0, or the PWM could not start | a restart only |
| 9 | a speed-loop fault the table does not know (not expected) | `clear` |

**Reason for the last stop, `stop=`.** A stop is the end of a drive episode: the time the node has a duty or duty
target above 0, a speed loop or test running, or an armed pot, radio or page drive. In pot and radio modes an armed
drive at neutral with the wheel still counts as driving, so a disarm there is a stop too. If several things happen at
once, the first reason counts (a loop fault, then the input's own stop: code 6).

| Code | Reason |
|---|---|
| 0 | no stop since boot |
| 1 | `x` or an empty line on USB |
| 2 | the USB watchdog: no `k` or motion command for 1 s (serial mode) |
| 3 | another USB command while a speed loop or a test ran (`# stop (loop stopped by a command)`) |
| 4 | a USB brake command (`brake on`, `brake off`, `brake <ms>`) |
| 5 | the stall guard |
| 6 | a speed-loop fault (`flt=` says which) |
| 7 | the speed output failed, or the speed loop could not start |
| 8 | ended by itself: `p 0`, or a test (`rev`, `stopcmp`, `brakerev`) finished |
| 10 | radio input lost or not valid: no frames, bad checksums, failsafe values, the lost-link mark, a frozen radio |
| 11 | the enable switch or enable channel off |
| 12 | a brake input that is a stop: the pot brake button, the radio brake channel with `brake_release neutral`, the page's BRAKE |
| 13 | settings changed: a drive-class setting, a mode change, `cfg load`, `cfg defaults`, `cfg import`, `preset load` |
| 14 | setup mode: turned on (pot and radio input not valid), or ended while the page drove |
| 15 | the page: STOP pressed, or a second page armed |
| 16 | the page: ARM switched off |
| 17 | the page: no heartbeat for 500 ms (the drive panel, or since version 4 the page's motor measure) |
| 18 | radio handover (version 4): the handover switch changed while the drive was armed or the wheel turned |
| 19 | motor measure stopped itself on a finding (version 4): the wheel never turned, counted the wrong way, stopped turning, did not stop, or took too long |
| 99 | a reason the table does not know (not expected) |

A real v2.8 `R` line, the bench board on a Raspberry Pi, idle:

```
R ms=25944 duty=0.0 tgt=0.0 cap=13.0 pos=0 cps=0 tps=0.00 | A e=0 d=- | B e=0 d=- | out=pwm-ok rst=USB boot=13 dir=F brk=0 in=serial sim=0 flt=0 stop=0 stops=0
```

### Drive and radio state on the `R` line (version 3)

After `stops=`, in this order, single words, every `R` line:

```
 vt=<+0.000> en=<0|1|-> arm=<0|1|-> ph=<word|-> rx=<word|-> rxsame=<ms|->
```

Since version 4 one more word follows `rxsame=`, the last on the line: ` src=radio` or ` src=usb` in radio mode (who
sets the speed target: the sticks, or USB `v` through the handover switch, section 13), ` src=-` in serial and pot
modes. The `s` line ends with ` unlock=0|1`.

| Mode | `vt=` | `en=` | `arm=` | `ph=` | `rx=` | `rxsame=` |
|---|---|---|---|---|---|---|
| serial | yes | `-` | `-` | `-` | `-` | `-` |
| pot | yes | yes | yes | yes | `-` | `-` |
| ibus (radio) | yes | yes | yes | yes | yes | yes |

`vt=` always has a sign and three decimals (`+0.000`, never `-0.000`). Examples from the host test build
(`tests/host_tests.cpp` builds the line with the firmware's own format and `formatDriveTail` from `src/nodeiface.h`;
the values before `vt=` are made up for the example, not measured):

```
R ms=41200 duty=3.1 tgt=0.0 cap=13.0 pos=1312 cps=82 tps=0.25 | A e=41 d=52 | B e=41 d=49 | out=pwm-ok rst=USB boot=1 dir=R brk=0 in=ibus sim=1 flt=0 stop=11 stops=2 vt=+0.250 en=1 arm=1 ph=run rx=ok rxsame=7
R ms=41200 duty=3.1 tgt=0.0 cap=13.0 pos=1312 cps=82 tps=0.25 | A e=41 d=52 | B e=41 d=49 | out=pwm-ok rst=USB boot=1 dir=R brk=0 in=serial sim=1 flt=0 stop=11 stops=2 vt=+0.250 en=- arm=- ph=- rx=- rxsame=-
```

**`ph=`, the drive phase** (the same words as `input`'s `phase=`; source `src/drivectl.h`):

| Word | Meaning |
|---|---|
| `idle` | No run: at neutral, wheel still (armed or not; `arm=` says which) |
| `run` | Driving: a target, or ramping down to a stop with the wheel still turning |
| `brake-rev` | A reversal with `reverse brake`, or a brake let go with the wheel turning against the command: duty 0 and the brake on until the wheel is still |
| `stop-brake` | At neutral, wheel just stopped, `brake_mode stop`: the brake on for `brake_hold_ms` |
| `hold` | At neutral, `brake_mode hold`: the brake on until the throttle leaves neutral |
| `brake-held` | A brake input held with `brake_release resume`: duty 0, brake on, still armed |
| `fault-brake` | Stopped for a fault or a lost input: the brake as `brake_mode` says; re-arms only at neutral |

**`rx=`, the radio link** (radio mode only; source `src/nodeiface.h` `rxStateOf` and `src/ibus.h` `ibusLinkCheck`,
the same checks, in the same order, that decide when the radio input is lost):

| Word | Meaning |
|---|---|
| `none` | No good frame since the radio mode began (boot or mode change) |
| `lost` | The input is lost: no valid frame for `ibus_timeout_ms` (200 ms), `ibus_bad_run` bad checksums in a row, the lost-link mark (`ibus_flag_lost` on), or failsafe values on a channel in use. `input`'s `now:` names which. |
| `frozen` | The frozen-radio rule (`ibus_frozen_ms`, 3000) has acted: frames byte for byte the same while motion was asked for. Latched until a changed frame comes with the sticks at neutral |
| `same` | Good frames arriving, but identical for 1 s or more |
| `ok` | Good frames arriving, and the last change came less than 1 s ago |

`rxsame=<ms>`: how long the good frames have been byte for byte the same (it keeps rising while no frame comes at
all). 0 before the first frame.

**What `rx=` cannot tell you.** The bench receiver (FS-iA6B) repeats its last frame for ever when the transmitter is
switched off, and a transmitter left alone at neutral can also send identical frames for many seconds (Task 76; but
see the FS-i6X note below). At neutral the node cannot tell a healthy idle radio from a dead one: a dead transmitter
shows `rx=same` with `rxsame=` rising, and so can a healthy one left alone. Show "unchanged for N s" and let the operator judge; do not show "link OK" for `same`. `frozen` needs a stick
off neutral, so a dead transmitter at neutral never becomes `frozen`. A receiver that stops sending when the link goes
(the FS-A8S is on order to try) gives a real `lost` within 200 ms.

**An FS-i6X with hands off can read `rx=ok`** (measured, Task 85, the bench board with the FS-iA6B): with the sticks let go,
the throttle channel flickered between 1500 and 1501 µs, so the frames kept changing and the node showed `rx=ok`, not
`same`. So `ok` means "frames are changing", not "someone is driving", and `same` at neutral is not guaranteed on
every transmitter. Neither word proves the transmitter is alive; only `lost` (or `none`) proves it is not.

**A radio lost while armed but idle.** From the source, and host-tested on the simulated radio (Task 84): when the
input becomes not valid while the drive is armed at neutral (frames stop, bad checksums, the lost-link mark, failsafe
values), the drive disarms and that **is** a stop: `stop=10`, `stops=` up by 1, `rx=lost`, `arm=0`, `ph=idle` or
`fault-brake`. No loop needs to be running. What records nothing is the FS-iA6B's repeated frame at neutral: the
frames stay valid, no rule acts, the drive stays armed, and only `rx=same` with a rising `rxsame=` shows it. That is
what a controller-side test saw (transmitter off, wheel still, no trace in v2.8).

### How often the node sends `R` lines

| State | Every |
|---|---|
| A speed loop runs (`v`, also inside the knob, radio and page drives) | 500 ms. The `L` lines carry the detail: 50 a second. |
| Duty or duty target above 0, or an encoder edge in the last second | 100 ms |
| Otherwise | 2 s |

`L` lines (loop on only): `L <ms> <loop> tg=<target c/s> v=<measured c/s> w=<window ms> p=<pos> pe=<pos error>
u=<signed output %> I=<integral %> <DIR> fl=<flags>`. Flags (version 5 adds the last one): `Z` dead zone, `K`
integrator bleed, `B` small reverse output held at 0, `S` at the cap, `L` stall-unlatch pulse, `D` DIR flip held,
`C` over the runaway limit but coasting, braked down or just after a drive its way (no fault). (v2.12-t91 also had
`A` and `X` for its brake assist; v2.12a took them out with the assist.) The node drops an `L` line rather than wait when the USB is
busy, and counts the drops in `dropped=` when the loop stops.

## 6. Safety behaviour a controller must know

Every number here is from the source.

### The command watchdog (serial mode)

- If the node is moving under serial command (a duty above 0, a duty target above 0, or a speed loop running) and
  **no `k` or motion command arrives for more than 1000 ms**, it stops: duty 0, loop off, `# stop (watchdog)`,
  `stop=2`. It does not brake.
- **Version 2: only these lines feed it:** `k`, `v`, `p`, `pos`, `wig`, `rev`, `stopcmp`, `brakerev` and `brakep`
  (the first word of the line). Nothing else does: not `s`, `r`, `input`, `id`, `cfg ...`, `cap`, the gain commands,
  `brake`, `z` or an unknown word. So a controller that keeps polling after its planner has died no longer keeps the
  wheel running. (Version 1 and firmware before v2.8: any line fed it.)
- A motion command that is refused (wrong mode, brake on) still feeds it. That is harmless: nothing moves.
- Host test (`tests/host_tests.cpp`, the same rule the firmware runs, on the simulated wheel): a wheel on `v 0.5`
  with `s` and `input` polled 10 times a second and nothing else stopped 1001 ms after the `v`; with `k` every 500 ms
  it was still running at 10 s.
- It applies in serial mode only, and not while the setup page holds the drive (the page has its own 500 ms
  heartbeat). The knob and radio modes have their own input checks instead (below).

### Safe start

In pot mode, radio mode and the page's drive, nothing moves until the throttle (or the page's slider) has been
seen at neutral, with the input valid and enabled. That holds after power-up, a mode change, an accepted `cfg set` of
a drive-class setting (section 4; since version 2, not the six "no effect" ones), and every stop. Neutral is a command under 0.02 of full. Serial `v` has no safe start: it moves at once.

### The duty cap

- At every boot the cap is the saved value, but **never above 13 %** on this board, unless the speed unlock is on
  (version 4, section 13): then the saved cap is used as it is. It is 13 % by default.
- `cap <n>` and `cfg set cap <n>` take 0 to 100 at once, while running too. The firmware does not stop a controller
  from raising it. (On the bench the rule is 13 % or lower.)
- No loop and no command ever sends more duty than the cap.

### The speed limits

- `v` takes at most 3 turns/s either way. A larger number is refused.
- `speed_max` (knob, radio and page), `drive_max` (page) and `vmax` (position moves) are at most 3 turns/s.
- Since version 4, with `unlock true` all four go up to 30 turns/s (section 13). Unlock is off by default.
- Above 3 turns/s has never been tuned or tried.

### The stall guard

- Duty above **10 %** with the wheel under **0.2 turns/s** for **500 ms**: the node stops as `x` and says
  `# STALL GUARD: ...`. Not while the brake is on.
- The three numbers are `sgp`, `sgv`, `sgd`. They can be changed for the session only. Every boot starts at
  10 / 0.2 / 500. `sgd 0` turns it off.
- Nothing is latched: the next command may start again.

### Speed-loop faults

A speed-loop fault sets duty 0, turns the loop off, prints `# LOOP FAULT: <why>: duty 0, loop off`, and **stays
latched**. While it is latched, `v`, `pos`, `wig` and the page's ARM are refused. In pot and radio modes the input
counts as invalid.

| Fault | When |
|---|---|
| count lost | The software count and the hardware count differ by more than 8 counts. |
| quadrature error burst | 3 or more skipped encoder steps within 100 ms. |
| runaway | Measured speed above 3 x the target (at least 0.15 turns/s, on at least 4 counts) for 15 ms, **and** (version 5) the node is driving the wheel its way, or the wheel is gaining speed without being driven its way, or it keeps its speed with no drive its way (this last one takes about 400 ms). A wheel coasting or braked down toward a lower target is not a fault (flag `C`). For 1.5 s after `v` is lowered, the old, larger value counts. In position moves the limit is 3 x `vmax`. The reason ends with which of the three it was. |
| wrong direction | `v` mode, not in the first 0.5 s after a change: the wheel turns against the target faster than half the target (at least 20 counts/s), with 3 % output or more, for 300 ms. |
| stalled at cap | Output at half the cap or more, wheel under 0.03 turns/s, for 2 s. |

To clear it: `clear` over USB. In pot and radio modes, the enable switch or channel going off and on also clears it.
After that, safe start applies.

Other stops that are not latched:

- The motor controller's stall latch. With output at `lgp` (3.5 %) or more and no count for `lgd` (1500 ms), the
  node drops the output to 0 for `lgw` (60 ms) and then carries on. This is not a fault, only a flag `L` in the `L`
  lines.
- The speed pin check. At duty 0 the node reads its own speed output once a second. If the output is ever high
  then, it disconnects the PWM, holds the pin low, and refuses every speed until a restart (`out=pwm-FAULT...`).

### What each stop does to the brake

| Stop | Duty | Brake | Moves again when |
|---|---|---|---|
| `x`, empty line, watchdog, stall guard, loop fault (serial mode) | 0 at once | not touched: the wheel coasts | the next `v` (after `clear` for a fault) |
| `brake on` | 0 at once | on, until `brake off` | `brake off`, then the next command |
| Throttle back to neutral (pot, radio, page) | ramps down at `ramp_down` | once still, as `brake_mode` says: `coast` none; `stop` for `brake_hold_ms` (500 ms); `hold` until the throttle leaves neutral | the throttle leaves neutral |
| A stop for a fault or a lost input in pot or radio mode, or on the page | 0 at once | as `brake_mode` says: `coast` none; `stop` until still, then 500 ms; `hold` until re-armed | the throttle has been at neutral (safe start) |
| A brake you hold (page BRAKE, radio brake channel) with `brake_release resume` | 0 while held | on while held | let go: drives on from the wheel's own speed; stays armed |

### Pot and radio input checks

| Check | Number |
|---|---|
| No good radio frame | 200 ms (`ibus_timeout_ms`) |
| Bad checksums in a row | 5 frames (`ibus_bad_run`) |
| Lost-link mark (any of the top four bits set in a channel word) | at once (`ibus_flag_lost` true) |
| A channel in use outside 950..2050 us | at once (`ibus_fs_lo`, `ibus_fs_hi`) |
| Frozen radio: frames exactly the same while motion is asked for | 3000 ms (`ibus_frozen_ms`) |
| Setup mode on | at once |

A loss stops the wheel and brakes per `brake_mode`. It drives again only after the throttle has been at neutral.
A loss while armed at neutral is a stop too (`stop=10`). Frames repeated at neutral are not a loss: see "What `rx=`
cannot tell you" in section 5.

### Changing settings

- A **motion** setting (see the table in section 4) changes only when the node is stopped: duty 0, no loop or test
  running, the page drive not armed, and the measured speed under 0.5 counts/s. Otherwise the reply is
  `# cfg set refused: <key> affects motion and <why>`.
- The other settings change at any time. They are exactly the six "no effect" settings: `name`, `machine`,
  `position`, `gainset`, `wifi_pass`, `wifi_idle_s`. **Since version 2 a change to one of them leaves a running pot,
  radio or page drive alone.** (Version 1: in pot and radio modes any accepted `cfg set`, even of the name, disarmed
  the drive: its target dropped to 0 at once, with no ramp and no brake, until the stick had been back at neutral.)
- An accepted change to any other setting (the drive class) in pot and radio modes still puts the drive back into
  safe start, with `stop=13`. Since those are all motion settings, that can only happen with the wheel still: while
  it turns they are refused.
- Host test, radio mode on the simulated wheel at 0.5 turns/s: `cfg set name` left it armed at 0.5 turns/s;
  `cfg set ramp_up` was refused while it turned; at neutral and still it was accepted and the drive needed neutral
  again. (Not yet tried on a board.)
- The old one-word gain commands (`kp 2.6`, `ki`, `kv`, `d0`, `slew` and others) and `cap` skip the stopped check:
  they change a running loop at once.
- Nothing is kept over a restart unless `cfg save` has been sent.
- **`cfg save` only when stopped** (version 2, the rule v1.6's `save` had): the loop off, duty and duty target 0, no
  test running. Otherwise `# cfg save refused: loop off and duty 0 first (the wheel is being driven)`. The page's
  Save button goes through the same command and shows that reason in its save bar. An armed pot or radio drive at
  neutral with the wheel still may save.

### What happens on a restart

- The speed pin is driven low first, before anything else. Then BRAKE off, DIR forward.
- Duty 0, no loop, no brake. Nothing moves until a new command (serial) or safe start (pot, radio).
- The saved settings load. The cap is held to 13 % or less. The saved mode applies.
- Back to their boot values: the simulated wheel (off), setup mode (off), every injection (off), the stall guard
  (10 / 0.2 / 500), the position (0), a latched fault (cleared).
- The node prints its boot lines (section 8). `boot=` goes up by 1, or is 1 after a power-on. `ms=` starts again
  from 0.
- Measured on the bench (Task 47, not in the source): a software restart, a crash or a watchdog reset does not
  drop the S3's USB port. The PC sees no disconnect. Watch `boot=` and `ms=` on the `R` lines to notice a restart.

## 7. Modes and who is in charge

The node listens to one source of driving at a time, set by the `mode` setting:

| Mode | Who drives | What is refused |
|---|---|---|
| `serial` | USB text commands (`v`, `p`, `pos`, `wig`), or the setup page's drive while setup mode is on | the page drive in the other modes |
| `pot` | A knob on GPIO2, with reverse (GPIO11), enable (GPIO1 since version 4; GPIO9 before) and brake (GPIO12) switches | serial `v`, `p`, `pos`, `wig`, `rev`, `stopcmp`, `brakerev`, `brakep`, `dir`, `faulttest` |
| `ibus` | A FlySky receiver on GPIO13 | the same as pot |

**A node listens to the radio or to serial motion commands, not both**, except that since version 4 a radio switch
can hand the speed to USB `v` (radio-to-USB handover, section 13). In pot and radio modes:

- A serial motion command is refused: `# refused v 0.5: mode pot owns the wheel (cfg set mode serial for serial
  motion commands)` (real line, `2026-12-08_v2s3_stage3.log`; radio mode says `mode ibus`).
- These still work over USB: `x` (a stop; the stick must go back to neutral after), `brake on` and `brake off` (the
  brake holds until `brake off`, then neutral is needed), status, settings, `identify`, `id`.
- So a controller can watch, stop and configure a radio-driven node, but not drive it. Since version 2, setting the
  name, machine or position while the radio drives no longer stops the wheel; drive-class settings are refused while
  it turns (section 6).

In serial mode the enable switch and the radio are not read at all. Nothing but USB and the brake controls the
wheel.

### Changing the mode

- `cfg set mode <serial|pot|ibus>`. A motion setting: only with the wheel stopped.
- It takes effect at once. The node ends the old input, starts the new one, and in pot and radio modes waits for
  neutral (safe start).
- It is kept over a restart only after `cfg save`. Without the save, the next restart goes back to the saved mode.

Real lines (`2026-12-17_t80_bench.log`, v2.7-t79):

```
>> cfg set mode ibus
# input mode ibus: serial motion commands refused; safe start (throttle to neutral to arm)
# cfg mode=ibus (in use; cfg save to keep)
# drive: safe start: settings changed; throttle to neutral to arm | t=558268 ms
```

### Setup mode

Setup mode (the node's own Wi-Fi, section 9) is a fourth state on top of the mode. While it is on, serial motion
commands are refused and the knob and radio inputs count as invalid. Only the page's drive can move the wheel, and
only in serial mode.

## 8. USB serial encoding, as it is today

### The link

- The node's own USB port (ESP32-S3 USB serial, VID 303A, PID 1001). It is not a separate USB chip, so the baud rate
  you set is not used. Our tools open it at 115200 8N1.
- Text, one command per line. End a line with CR, LF or CR LF. Leading and trailing spaces are dropped.
- **An empty line is a stop**, like `x`. Never send blank lines, or CR CR.
- A line longer than 159 characters is cut at 159 without a warning.
- Lines are case sensitive. `X` is a stop as well as `x`.
- The node does not echo what you send. Some commands give no reply (`k`).
- There is no request id. Replies and the node's own lines (`R`, `L`, events) come on the same stream, in time
  order. Match a reply by its text.
- Comment and reply lines start with `# `. Data lines start with a letter and a space: `R`, `L`, `S`, `M`, `P`, `T`,
  `E`, `IB`. An unknown command gets `# ? <what you sent>`.
- The node took bursts well: 7 lines sent within 1 ms in Task 80 were all answered in order.

### Opening the port

**One rule per operating system.** The node's USB port is the ESP32-S3's built-in USB serial. Its hardware restarts
the chip when the host's DTR and RTS lines go to a particular combination, and the two operating systems drive those
lines differently when a port opens and closes.

| System | Rule | Evidence |
|---|---|---|
| **Windows** | Set DTR and RTS low **before** the open, and leave them low. | Task 72 (node side): closing a port opened with both high reset the chip twice (`boot=` 3 to 4, then 4 to 5); with both low, opening and closing left it alone, 3 times in 3. |
| **Linux** (Raspberry Pi) | **A plain open**, and **never write DTR or RTS** while the port is open. Close it normally. | Controller-side tests, the bench board on a Pi 3B, Debian 13, pyserial 3.5 : the Windows rule restarted the chip **at the open, 12 times in 12**. A plain open restarted it **0 times in 4**, then **0 times in 55** more (50 opens 1 s apart, and 5 rounds of open, `kill -9`, reopen). |

Windows, in pyserial:

```python
s = serial.Serial()
s.port, s.baudrate, s.timeout = "COM5", 115200, 0.02
s.dtr = False
s.rts = False
s.open()
```

Linux, in pyserial:

```python
s = serial.Serial("/dev/serial/by-id/usb-Espressif_USB_JTAG_serial_debug_unit_XX:XX:XX:XX:XX:XX-if00", 115200, timeout=0.02)
```

The likely reason (the controller side's reasoning, not tested): Linux raises both lines itself when a port opens, so
nothing can hold them low "before the open"; pyserial then lowers DTR, and DTR low with RTS high is the chip's reset
request. The Linux sample is 59 plain opens on one board and one Pi; a controller should still watch `boot=` on every
`R` line and log any rise.

**The node cannot refuse the reset request** (Task 84, from Espressif's register files for the ESP32-S3 as shipped
with Arduino core 3.2.1, IDF 5.4): on the S3 the request is acted on by the USB hardware itself, and the S3's
USB serial block has no register to turn that off (later chips, the C6, H2 and P4, have one; the S3 does not). The
S3's USB eFuses can only switch USB functions off for good. So the opening rule above is the protection. The options
and their costs are in the node side's Task 84 report.

**After an open, throw away everything up to the first line end.** A port opened on a running node can begin in the
middle of a line (a controller-side test: the first thing read was the tail of an `R` line).

**What a node does while no program has the port open** (from the core's `HWCDC.cpp`, Task 84; v2.10b-t86 measured
on the bench board on Windows, Task 86). The node keeps running and keeps writing; nobody reading does not slow it down.

- One USB packet, up to 64 bytes, stays in the USB hardware from the moment the last reader stopped. It can be any
  age, seconds or days. It is the first thing the next reader gets.
- Behind it, **v2.10b-t86 keeps the newest 8 KB** of output: once the 8 KB transmit buffer is full and nothing has
  been read for 1 s, the node hands its lines to the USB code anyway; that code waits at most 5 ms, then keeps the
  newest bytes. At idle 8 KB is about 70 s of `R` lines; with a loop running it is a few seconds.
  (v2.9-t84 instead emptied the buffer after 1 s with nothing read: that caused its idle `R` losses. v2.8 and older
  kept the newest 256 bytes, cut at any byte.)
- Windows also holds output: after a 10 s close only fresh lines arrived (the PC's driver went on reading while the
  port was closed, and pyserial empties that on open); after 90 s and 150 s closes the reader got about 8.6 KB at once:
  one cut piece, then whole `R` lines up to about 70 s old, then live lines (Task 86, `2026-12-19_t86b_reopen.log`).
  Linux has not been measured.
- So after an open: up to 64 old bytes, then up to 8 KB of older lines, then live lines. Throw away everything up to
  the first line end. The next line can still be the old bytes glued to a newer line; it then fails its full pattern
  (a new line always starts with its own prefix, glued after the old bytes), so drop it like any line that does not
  match. On v2.8 such a glued line can look whole, because idle `R` lines are identical after `ms=`: it carries the
  old `ms=` and the new tail. That is the most likely reading of the one `R` line with an `ms=` 20 s off
  seen in a controller-side test.
- Every line that matches its full pattern is real, but the lines that come first after an open can be up to about
  70 s older than their arrival (v2.10b-t86, idle). Judge freshness by `ms=` moving forward, never by one line.
- The boot lines come once, at start. A controller that opens the port later has missed them. It cannot ask for them
  again without restarting the node.

### What arrives, measured (version 3; Task 85 and Task 86, the bench board, Windows)

With a reader that reads all the time:

| Build | Idle (one `R` every 2 s) | Under load (Task 83's polling, 150 s, loop running) |
|---|---|---|
| v2.9-t84 | **About 1 `R` line in 16 lost**, and now and then one torn (its first 64 bytes, then the next line): 45 of about 750 missing and 1 torn (Task 85, radio session, mostly idle) | 750/750 `s`, 750/750 `input`, 302 `R`, 7430 `L`: 0 torn, 0 dropped |
| v2.10b-t86 | **0 lost, 0 torn**: 958 of 958 in 32 min (`2026-12-19_t86b_idle.log`); node counters: 0 dropped, 0 forced | 750/750 `s`, 750/750 `input`, 302 `R`, 7413 `L`: 0 torn, 0 dropped (`2026-12-19_t86b_whole.log`); longest single write 5.2 ms |

What v2.10b-t86 guarantees about `R`, `s` and `input` lines: each leaves in one write, whole, or is dropped whole and
counted; none is ever cut. With a reader, none is dropped at the rates above. An idle `R` line is now and then late by
one period (about 2 s): it waits in the node until the next line carries it out (45 of the 958 in the soak came 2.0 to 2.2 s late; the rest within about 0.2 s). So never treat a 2 s gap
followed by two lines at once as a fault, and judge time by `ms=`, not by arrival. The first line after an open can
still be cut (above). `usbstat` (a debug command, not part of the contract) prints the node's own counts.

### Commands and replies

The examples below are copied from bench logs. The PC's timestamp and the logger's `<` mark are taken off. `>>` marks
what the PC sent. The tag after each block names the log and the firmware that wrote it. A line from an older
firmware is used only where today's source prints the same text. The `R` and `s` examples are real v2.8 lines (a
controller-side test); a v2.9 `R` line goes on after `stops=` with the version 3 fields (section 5). The other examples are from
v2.7 and older, where the text has not changed since.

**Boot.** These lines come at every start (`2026-12-16_t78_bench.log`, v2.6-t77, after a power-on; v2.8-t82 prints
`v2.8-t82` in the same places):

```
# BOOT node-fw-v2 v2.6-t77 esp32s3 | reset POWERON | boot 1 | speed pin GPIO6 before setup drove it: LOW (0 of 64 samples high), output off, out signal 256 (plain GPIO) | driven low 8820 us after start | LEDC module reset
# settings: file system LittleFS on "spiffs": 16384 of 131072 bytes used
# node-fw-v2 v2.6-t77 esp32s3 A=GPIO4 B=GPIO5 cpr=328 pcnt=ok | speed GPIO6 mode=pwm pwm 20000 Hz 11 bits on APB 80 MHz: ok | DIR GPIO7 dir=F (driven: high=F, low=R, reads high) BRAKE GPIO8 driven low (off) | cap=13 ramp=10%/s watchdog=1000ms
# settings: file v2 (save #6) | cpr=328 kp=1.55 ki=23.80 kv=5.45 d0=0.78 kpp=6.00 vmax=0.50 pdz=1 slew=400 cap=13.0 ilim=0.00 kb=25.0 kbe=0.030 lgp=3.50 lgd=1500 lgw=60
# input mode serial: v1.6 serial commands | sim off
```

(Lines 36492 to 36499 of that log; three `input` commands the PC sent during the boot are left out. They were
answered once the boot was done.)

**The `R` line**, sent by the node. Real, v2.8-t82, the bench board on a Raspberry Pi, idle, the first `R` after a restart:

```
R ms=2000 duty=0.0 tgt=0.0 cap=13.0 pos=0 cps=0 tps=0.00 | A e=0 d=- | B e=0 d=- | out=pwm-ok rst=USB boot=7 dir=F brk=0 in=serial sim=0 flt=0 stop=0 stops=0
```

And one with the wheel turning (`2026-12-17_t80_bench.log`, v2.7-t79, page drive; it ends before the version 2 fields):

```
R ms=1203086 duty=2.4 tgt=0.0 cap=13.0 pos=-3671 cps=-88 tps=-0.27 | A e=387 d=51 | B e=386 d=51 | out=pwm-ok rst=USB boot=2 dir=F brk=0 in=serial sim=0
```

v2.9 adds ` vt=... en=... arm=... ph=... rx=... rxsame=...` after `stops=` (section 5 has host-build examples).

`A e=` and `B e=` are each encoder channel's edges since the zero; `d=` the share of time its beam was clear in the
interval (encoder health, not needed to drive).

**`s`** (real, v2.8-t82, the bench board on a Raspberry Pi; v2.9 prints the same line):

```
>> s
# status mode=pwm duty=0.0 tgt=0.0 cap=13.0 max=13.0 pos=0 dir=F out=pwm-ok rst=USB boot=7 | loop=off cpr=328 kp=1.55 ki=23.80 kv=5.45 d0=0.78 kpp=6.00 vmax=0.50 pdz=1 slew=400 ilim=0.00 kb=25.0 kbe=0.030 lgp=3.50 lgd=1500 lgw=60 | set=file v2 (save #6) | brake=off | sg=10.0/0.20/500 | in=serial sim=0 wifi=off | flt=0 stop=0 stops=0
```

`mode=pwm` here is the speed output's mode, not the control mode. The control mode is `in=`.

**`input`** (`2026-12-17_t80_bench.log`, v2.7-t79). Serial mode, page drive running:

```
>> input
# input mode=serial armed=1 phase=run vt=-0.250 turns/s wheel=-0.268 turns/s brake=off loop=v brake_release=resume | stopped for: - | now: -
```

Radio mode, waiting for neutral (the second line is the radio's):

```
>> input
# input mode=ibus armed=0 phase=idle vt=+0.000 turns/s wheel=+0.000 turns/s brake=off loop=off brake_release=resume | stopped for: settings changed | now: throttle not at neutral (safe start)
# input ibus frames good=5 bad=0 badrun=0 resync=0 last good 6 ms ago | unchanged 37 ms (frozen stop 3000 ms) | lost-link mark none seen (rule on) | thr=1677 steer=1500 brake=1500 enable=2000 range=1000 (low, 0.33 of top speed) | source=UART GPIO13
```

**`v`**, starting the loop (`2026-12-15_t72_partDE.log`, v2.3-t61; the same text in v2.7):

```
>> v -0.5
# loop v start pos=0 cap=13.0 | cpr=328 kp=1.55 ki=23.80 kv=5.45 d0=0.78 kpp=6.00 vmax=0.50 pdz=1 slew=400 ilim=0.00 kb=25.0 kbe=0.030 lgp=3.50 lgd=1500 lgw=60
# v -0.500 turns/s = -164.0 counts/s
L 1512154 v tg=-164.0 v=0.0 w=0 p=-1 pe=0.0 u=-4.52 I=-0.24 F fl=-
L 1512174 v tg=-164.0 v=-47.6 w=21 p=-2 pe=0.0 u=-4.51 I=-0.46 F fl=-
```

**`x`**, stopping a running loop (`2026-12-17_t80_bench.log`, v2.7-t79):

```
>> x
# loop off (x) flips=1 unlatch=0 dropped=0 lost=0 skip=0 pos=-2897
# stop (x)
```

**The watchdog** (`2026-12-07_task56_node-test.log`, node-test v1.6; the same text in v2.7):

```
# loop off (watchdog) flips=1 unlatch=0 dropped=0 lost=0 skip=0 pos=39171
# stop (watchdog)
```

**Brake** (`2026-12-10_v2.3-t61_commands.log`, v2.3-t61, lines 58 to 72, `R` lines left out; the same text in
v2.7):

```
>> brake on
# brake ON (on) | GPIO8 reads HIGH | duty 0, speed commands refused
>> p 2
# refused p 2.0: brake on (send brake off first)
>> v 0.1
# loop refused: brake on (send brake off first)
>> brake off
# brake off (off) | GPIO8 reads LOW | duty stays 0 until a new command
>> brake 200
# brake ON (timed) | GPIO8 reads HIGH | duty 0, speed commands refused
# brake off in 200 ms
# brake off (timed release) | GPIO8 reads LOW | duty stays 0 until a new command
>> brake
# brake: usage brake on | brake off | brake <ms 1..10000>
```

**Settings** (`2026-12-17_t80_bench.log`, v2.7-t79, except the save, from `2026-12-15_t77_bench.log`, v2.6-t77):

```
>> cfg get name
# cfg name=node
>> cfg set mode ibus
# cfg mode=ibus (in use; cfg save to keep)
>> cfg set ibus_flag_lost true
# cfg set refused: ibus_flag_lost affects motion and the wheel is turning (-16.0 counts/s): wait until it is still
>> cfg save
# cfg saved: /settings.json, save #6, schema 2, 1074 bytes
```

The refusal came because the simulated wheel was still coasting after an `x` sent in the same burst.

A value out of range (`2026-12-08_v2s2_stage2.log`, v2.0-s2; the same text in v2.7):

```
>> cfg set kp 999
# cfg set refused: kp: 999 is outside 0..200
```

**Faults** (`2026-12-06_task51_node-test.log`, node-test v1.3b; the same text in v2.7):

```
# loop flips=12 unlatch=1 dropped=0
# LOOP FAULT: stalled at cap: duty 0, loop off
>> clear
# fault cleared (was: stalled at cap)
```

With nothing latched (`2026-12-10_v2.3-t61_commands.log`, v2.3-t61): `# clear: no fault latched`.

**Stall guard** (`2026-12-15_t72_partDE.log`, v2.3-t61; the same text in v2.7). For that test the guard had been set
to `sgp 4.9`, `sgv 0.02`, `sgd 1500`, so the numbers are not the defaults:

```
# stop (stall guard)
# STALL GUARD: duty 5.0 % above 4.9 with speed 0.000 turns/s under 0.02 for 1500 ms: duty 0, held until a new command
```

**Refusals:**

```
# refused v 0.5: mode pot owns the wheel (cfg set mode serial for serial motion commands)
# refused v 0.5: Wi-Fi setup mode is on (wifi off first)
# ? status
```

(each sent after `v 0.5`, then `status`, which is not a command: `2026-12-08_v2s3_stage3.log`, v2.0;
`2026-12-08_v2s4_stage4.log`, v2.0; `2026-12-16_t78_bench.log`, v2.6-t77. The same texts in v2.7.)

**Drive events** in pot, radio and page modes (`2026-12-17_t80_bench.log`, v2.7-t79). They come by themselves, not
as replies. **They are for people: their wording has no fixed pattern and can change in any version, so do not
parse them.** The same facts are in fields: `arm=`, `ph=`, `en=`, `rx=` on every `R` line (version 3), and `stop=`
and `stops=` for each stop. Showing the last `#` line as plain text, after filtering out password lines (trap 6), is
fine.

```
# drive: armed: throttle at neutral (was stopped for: settings changed) | t=559313 ms
# drive: STOP (signal lost (flagged)): duty 0, brake until still; throttle to neutral to re-arm | t=563845 ms
# brake ON (input) | GPIO8 reads HIGH | duty 0, speed commands refused
# drive (page): BRAKE held: duty 0 and the brake on while it is held; still armed (brake_release resume) | t=1225528 ms
```

**Others:** `z` gives `# zeroed` (`2026-12-15_t72_partDE.log`); `identify` gives
`# identify: LED flashes white for 10 s` (`2026-12-15_t72_partC.log`, v2.3-t61, sent from the page, which runs the same
command); `cap 13` gives `# cap 13.0` (`2026-12-15_t72_partDE.log`).

### How fast a controller can poll

- Tried: `input` about every 0.1 s through whole bench sessions (Task 78: 23,767 polls in 44 minutes), while the node
  also sent 50 `L` lines a second (Tasks 75, 77, 78 and 80). It worked, with the drops described below.
- Faster has not been tried. The speed estimate behind `wheel=` updates every 5 ms, so polling much faster than
  every 20 ms gains little.
- Since version 2 polls do not feed the command watchdog. A controller that polls must still send `k` (or a fresh
  `v`) at least once a second while a wheel should run. Every 250 to 500 ms leaves room for a dropped line.

### The traps

1. **Opening the port the other system's way restarts the chip.** Windows: DTR and RTS low before the open. Linux: a
   plain open, never touch DTR or RTS. See "Opening the port" above.
2. **The node drops output rather than wait.** The node's USB output never blocks: when the PC does not read fast
   enough, output is lost. Up to v2.8, parts of lines could vanish, even in the middle of a line. Two real examples
   from the bench (`2026-12-15_t75_bench.log` and `2026-12-16_t78_bench.log`):

   ```
   # input mode=ibus armed=1 phase=run vt=-0.221 turns/s w0.222 turns/s brake=off loop=v brake_release=resume | stopped for: - | now: -
   # input mode=ibus armed=0 phase=idle vt=+0.000 turns/s wheel=+0.000 turns/s brake=off loosetup mode on | now: Wi-Fi setup mode on
   ```

   In the first, `heel=-` is missing, so a loose parser would read `0.222` and get the **sign wrong**. Task 83
   (v2.8, four boards, `s` and `input` polled 10 times a second with a loop running) saw 15 of 141 `s` lines torn, each
   missing exactly 15 bytes after byte 64. The cause, from the core's source: the `s` line (335 bytes) was longer than
   the 256-byte USB transmit buffer, and the core makes room by throwing away the oldest queued bytes, which were the
   middle of that same line.
   The full cause (found in Task 86): the node set the USB code's transmit timeout to 0 (since v2.0). With 0, a write
   that fits only in part gives up at once and drops the oldest queued bytes; and a write into a full buffer, with
   the PC attached but not reading, waits until someone reads, for ever (v2.10-t86 froze for 11.3 s that way on the
   bench). v2.10b-t86 sets 5 ms.
   **Since version 3 (v2.9)** the `R`, `s` and `input` lines are built first and leave in one write, only when the
   whole line fits; otherwise the whole line is dropped (it is never cut). `L` lines always worked that way. The
   transmit buffer is 8 KB. Measured on a board: under Task 83's load, 0 torn on v2.9-t84 and on v2.10b-t86; at idle,
   v2.9-t84 lost about 1 `R` line in 16, v2.10b-t86 none ("What arrives, measured", above). Other `#` lines are still
   written the old way, but with 8 KB, a reader and the 5 ms timeout they have room. So: parse every line against its
   full pattern, throw away any line that does not match, and ask again. Never act on one line alone.
3. **The first reading after a zero can carry a false speed.** `z` sets the count to 0, and the next `R` line
   averages over the jump. Real lines (`2026-12-15_t72_partDE.log`; the wheel had not moved yet):

   ```
   >> z
   # zeroed
   >> v -0.5
   ...
   R ms=1512138 duty=2.0 tgt=0.0 cap=13.0 pos=0 cps=-4627 tps=-14.11 | A e=0 d=- | B e=0 d=- | out=pwm-ok rst=USB boot=5 dir=F brk=0 in=serial sim=0
   ```

   `tps=-14.11` there is the jump from `pos=5585` to 0, not motion. Skip the first `R` line after a `z`. Send `z` only
   with the wheel still: `wheel=` can also jump when the wheel is turning, and in pot and radio modes that is likely
   to trip a runaway fault. (From the source; not tried.)
4. **An empty line stops the wheel.** So does a typo while a serial `v` loop runs. These are taken without
   stopping it: `k`, `id`, `s`, `r`, `cap`, `v`, the gain commands, and the `cfg`, `input`, `identify`, `sim`,
   `inject`, `wifi` and `looptime` families. Any other line, a typo or `status` included, stops the loop
   (`# stop (loop stopped by a command)`) before the node even says it does not know the word. That is safe, but
   surprising.
5. **Polling does not keep a wheel running** (version 2). See "How fast a controller can poll".
6. **The setup password appears in the output** when setup mode starts, and in reply to `cfg get wifi_pass` and `cfg
   export`. Filter those lines out of any log you keep.

## 9. HTTP API, short

The node has a small web server, **only in setup mode** and **only on its own Wi-Fi**:

- Setup mode is off at every boot. It starts with `wifi on` over USB or a 3 s press on the BOOT button, only with the
  wheel stopped. Since version 4, BOOT held on to 10 s also puts the setup password back to `hovernode` (section 13). It ends with `wifi off`, a second long press, or 300 s with no page activity (`wifi_idle_s`).
- The node is then an access point named `HoverNode-<machine>-<position>-<chip>` (or `HoverNode-<chip>` with no
  machine set; at most 32 characters), WPA2 with the node's setup password, channel 1, at most 4 clients. The page is
  `http://192.168.4.1/`. **The node never joins another network.** A controller must join each node's own network
  to reach it, one at a time.
- **While setup mode is on, the radio and the knob count as invalid input** (`Wi-Fi setup mode on`), so a radio
  stops the wheel, and serial motion commands are refused.

| Path | Method | What |
|---|---|---|
| `/` | GET | The setup page (one self-contained file; since version 2 its HoverNode favicon is inside it, so there is no `/favicon.ico` request). |
| `/api/status` | GET | JSON: identity (`ap`, `name`, `machine`, `position`, `side`, `chip`, `fw`, `iface`), the codes (`flt`, `stop`, `stops`, version 2, as section 5), motion (`mode`, `fwd`, `tps`, `vt`, `tps_fwd`, `vt_fwd`, `duty`, `dir`, `brake`, `loop`, `armed`, `phase`, `fault`, `lock`; since version 3 `en` (true/false, null in serial mode), `rx` (the `rx=` word, `"-"` outside radio mode) and `rxsame` (ms, null outside radio mode)), `drive` (the page drive), `in` (the input), `cap`, `speed_max`, `sim`, `unsaved`, `clients`, `up_s`, `off_in_s`. |
| `/api/cfg` | GET | Every setting with its value (password masked), range, default, unit and help text, and the preset list. Per setting `m` (motion) and, since version 2, `nd` (1 = no effect on a running drive). |
| `/api/cmd` | POST | One command as the body, from a fixed list: `cfg show`, `cfg get`, `cfg set`, `cfg save`, `cfg load`, `cfg defaults`, `cfg describe`, `preset list/load/save`, `input`, `identify`, `wifi`, `looptime`; since version 4 `cfg factory`, `motor result`, `motor save`, `motor discard`. `cfg get wifi_pass` is refused. The reply is the same text as over USB. |
| `/api/drive` | POST | The page's drive: `arm`, `beat`, `disarm`, `stop`, `brake`, each with a page token, the slider (-1..1) and a sequence number. A heartbeat is needed every 500 ms. Serial mode only. Since version 4 also `measure` and `mbeat` (the page's motor measure, section 13). |
| `/api/import` | POST | A settings file (JSON) to load. Not saved until `cfg save`. |
| `/settings.json` | GET | The saved settings file, without the password. |

There is no example reply here: no `/api/status` reply from a real node was saved in a log. The field list is from
the source.

## 10. Developing without a motor

### The simulated wheel

- `sim on` (only with the wheel stopped) replaces the motor with a model. The real speed output stays at 0. The DIR
  and BRAKE pins still switch. The model turns duty, DIR and brake into encoder counts 1000 times a second, and
  every command, loop, fault check and status line sees them as if they were real.
- `sim off` goes back to the real wheel. Sim is off at every boot and can never be saved.
- `sim stall on` holds the simulated wheel still (a forced stall), `sim stall off` lets it go. `sim` alone prints
  the model's state.
- The model is for logic, not motor physics: steady speed = 36 counts/s per % above 0.95 %, time constants
  0.15 s driving, 1.5 s coasting, 0.05 s braking.

Real line (`2026-12-17_t80_bench.log`, v2.7-t79):

```
>> sim on
# sim on: SIMULATED WHEEL; the real speed output is held at 0 while sim is on (DIR and BRAKE pins work); off at every boot
```

### Injected inputs

| Command | What it does |
|---|---|
| `inject pot <0..4095>` / `inject pot off` | A knob reading instead of the ADC. |
| `inject sw <rev\|brake\|enable\|boot> <0\|1\|off>` | A switch's pin level instead of the pin. 0 = closed to ground. |
| `inject ibus good\|corrupt\|failsafe\|stop\|lostmark` | A built-in radio frame source, every 7 ms: good frames, bad checksums, failsafe throttle (900 us), no frames, or frames with the lost-link mark. The receiver input is ignored meanwhile. |
| `inject ch <1..14> <800..2200>` | One channel of the built-in source, in us. |
| `inject ibus <hex bytes>` | Raw bytes into the radio parser. |
| `inject off` | Everything back to the real pins and receiver. |
| `inject` | Print what is injected. |

Real lines (`2026-12-17_t80_bench.log`, v2.7-t79):

```
>> inject ch 1 1500
# inject ch 1 1500
>> inject ibus good
# inject ibus good at 559310 ms (every 7 ms; UART ignored)
```

With the built-in source, keep one unused channel changing (for example channel 14 between 1000 and 1010 every
0.4 s). Otherwise the frozen-radio stop sees identical frames and stops the wheel after 3 s.

### `bare_test_board`

Set it true **only on a board with nothing wired to the encoder pins**. It allows `enctest`, which drives the
node's own encoder pins with a test signal to check the counter. It is not needed for the simulated wheel. Never set
it on a wired node.

### `mock_node.py`

`firmware/node-fw-v2/tools/mock_node.py` is a stand-in for the **HTTP** side only, on 127.0.0.1, made for work on the
setup page. It is not the firmware and has no serial side, so it has no watchdog and no `id`. Since version 2 its
`/api/status` carries `iface`, `flt`, `stop` and `stops`, and its `cfg save` is refused while its made-up wheel
moves. Since version 3 it also gives `en`, `rx` and `rxsame` (it has no radio: in mode `ibus` it says `same`, as a
node whose receiver repeats one frame does). Since version 4 it gives `unlock`, `src`, `pass_default` and `mm`, a
made-up 6 s motor measure, `cfg factory confirm` and the speed-unlock checks. Its replies are close to the node's, not exact. Use a real board for anything that matters.

### Four bare boards as four wheels

1. Flash each ESP32-S3 with the same firmware. Each gets its own chip id (its USB serial number).
2. On each, with no motor and no RioRand wired: `cfg set name`, `cfg set machine`, `cfg set position` (for example
   `LF`, `RF`, `LR`, `RR`), `cfg set side`, `cfg set fwd_dir` (opposite on the two sides), then `cfg save`.
3. After every boot send `sim on`, because it is never saved.
4. Check each with `id`: the chip id, `fw=` and the names you set. Drive each with `v` in serial mode, as in
   sections 3 and 4, with `k` (or fresh `v` lines) at least every second. Each simulated wheel answers with counts, speeds and
   faults as a real one would.
5. To try the radio mode without a radio: `cfg set mode ibus` and the `inject` commands.

One USB port per board. A hub works the same way, since each node is found by its serial number.

## 11. Not there yet

- **CAN:** GPIO9 and GPIO10 and the board's JCAN header are kept for it. There is no CAN firmware. Since version 4
  pot mode's enable switch is on GPIO1, so GPIO9 and GPIO10 are free for CAN.
- **Joining a Wi-Fi network:** the node is only ever its own access point, in setup mode.
- **Position moves:** only the test commands `pos <counts>` (hold a position) and `wig` (a sine test). No move to a
  target with a speed profile, no homing.
- **A bus address:** nodes have no address or id field in any message. Today one USB port is one node.
- **Over-the-air update:** none. Flashing is over USB.
- **Current or battery voltage:** the node cannot measure either.

## 12. Changes

| Interface version | Firmware | Date | What changed |
|---|---|---|---|
| 1 | v2.7-t79 | 2026-12-17 | First version, written from the source (Task 81). |
| 2 | v2.8-t82 | 2026-12-17 | Task 82. The USB watchdog is fed only by `k` and the motion commands, no longer by any line. New command `id`. `R`, `s` and `/api/status` gain `flt`, `stop` and `stops` (code tables in section 5); `/api/status` gains `iface`; `/api/cfg` gains `nd`. Settings split into the drive class and six "no effect" settings, which no longer disarm a pot or radio drive. `cfg save` (and the page's Save) only when stopped. The page has its favicon inline. |
| 3 | v2.9-t84 | 2026-12-18 | Task 84, for three requests from the controller side. `R` lines end in `vt= en= arm= ph= rx= rxsame=` (section 5, with the word tables); `/api/status` gains `en`, `rx`, `rxsame`, and its `vt` and the `R` line's `vt=` are one definition. `R`, `s` and `input` lines go out whole or not at all; the USB transmit buffer is 8 KB and is emptied when nothing has been read for 1 s. Section 8: one port-opening rule per operating system, the node cannot refuse the reset request, what a node holds while the port is closed. `#` lines other than replies (`# drive:` and the like) are for people, not for parsing. Steering with `side` never set. A radio lost while armed and idle is a stop (`stop=10`); a repeated frame at neutral is not. Examples of `id`, `s` and `R` are now real v2.8 lines. |

**Note under version 3, 2026-12-19 (Task 86): firmware v2.10b-t86.** No field, command or reply of the contract
changed, so the version stays 3. What changed is how lines leave the node: v2.9-t84's 1 s purge of the USB buffer is
gone (it lost about 1 idle `R` line in 16); the USB transmit timeout is 5 ms instead of 0 (with 0 a write could tear
a line or wait for ever); and a debug command `usbstat` prints the node's USB line counts (for the bench, not for a
controller; it may change without a version step). Section 8 now says what a node holds while the port is closed
(the newest 8 KB) and what was measured. Section 5: an FS-i6X with hands off can read `rx=ok`. v2.10-t86 (round 1)
was on the bench board for one hour only and is not to be used.

| 4 | v2.11-t89 | 2026-12-19 | Task 89 (the phase-1 freeze candidate). Section 13. New settings `unlock`, `ibus_auto`, `ibus_line_ms`; `speed_max`, `drive_max`, `vmax` and `v` up to 30 turns/s only with `unlock true`, and with it the saved duty cap at boot. The setup password defaults to `hovernode` (public); BOOT held 10 s puts it back; `cfg factory confirm`. `motor measure`, `motor result`, `motor save`, `motor discard`, and the page's `measure`/`mbeat`; built-in presets `motorA` and `motorB`; gainset `measured`. Radio-to-USB handover. A new `C` line in radio mode. `R` ends with `src=`; `id` and `s` end with `unlock=`; stop codes 18 and 19; `/api/status` gains `unlock`, `src`, `pass_default`, `mm`, and in radio mode `ch14`, `auto_ch`, `auto_us`, `usb_v`. Pot mode's enable switch moves from GPIO9 to GPIO1. |
| 4 | v2.11b-t90 | 2026-12-20 | Task 90, a dated note under section 13: the range switch governs USB `v`; the saved cap kept while held; LED colours; command `led`. No line format changed. |
| 5 | v2.12-t91 | 2026-12-20 | Task 91, section 14. `ramp_up` / `ramp_down` (turns/s per s) are replaced by `ramp_up_s` / `ramp_down_s` (seconds to and from the top speed); old files and imports are converted, `cfg set ramp_up` is refused with the new name. New settings `brake_assist` (0 = off, the default) and `brake_period_ms` (taken out again in v2.12a). `range_lo` and `range_mid` go down to 0.01. The runaway fault's rule and reason text; `L` flags `C`, `A`, `X`. The speed reading fixed (no zero readings at speed; about 2 % fast before). Bench command `bpt`. `id` gives `iface=5`. |
| 5 | v2.12a-t91 | 2026-12-20 | Task 91 Part 3, section 14. Brake assist out (`brake_assist`, `brake_period_ms`, `L` flags `A` and `X`); new setting `brake_stop_above` (0 = off, the default): the full BRAKE on a stop or reversal above that speed. The runaway rule's gaining and held tests excused for 300 ms after a drive its way. `bpt` at 100 % works. Not used: v2.12b replaced it the same day. |
| 5 | v2.12b-t91 | 2026-12-20 | Task 91: brake to stop lets go only after the command has been back the wheel's way for 150 ms, asking at least half the wheel's speed. No setting or line format changed. On the bench board and the four nodes of a four-wheel robot. |

**The rule:** this file changes in the same commit as the firmware change that causes it, and the interface
version number goes up by one when something a controller relies on changes.

### Not yet confirmed on a board (as of version 3)

Confirmed in Task 85 and Task 86 (the bench board, Windows), so no longer on the list below: the `R` tail and its words; `rx=`
with a real receiver (all words seen); whole lines under load (0 torn on v2.9-t84 and v2.10b-t86); and, for
v2.10b-t86, whole idle `R` lines with none lost in 30 minutes and the newest 8 KB kept while the port is closed.

Confirmed since version 2, so no longer on this list:
- The Linux opening rule: confirmed by controller-side tests (12 restarts in 12 with the Windows rule, none in 59 plain
  opens). Windows and Linux each have their own rule now (section 8).
- A soft restart does not drop the S3's USB port: seen again on the Pi (a controller-side test: 12 restarts, the by-id path
  stayed).
- From version 2: the watchdog rule (Task 83, five boards), the `id` line and the three code fields (real lines in
  controller-side tests; `stop=11` and `stop=13` seen there).

Still open:
- Polling faster than about 10 times a second: never tried.
- That `z` with the wheel turning in pot or radio mode is likely to trip a runaway fault: inferred, not tried.
- The `/api/status` fields: from the source; no reply from a real node has been logged.
- From version 2, not yet seen on a board: the two setting classes, the `cfg save` rule, the favicon. The `cfg set`
  behaviour in radio mode is host-tested on the simulated wheel model only.
- New in version 3, from the source only: the "up to 64 old bytes after an open" account (the cut first piece seen in
  Task 86 fits it, but the 64 bytes were not told apart); what Linux holds while the port is closed; the
  `/api/status` fields `en`, `rx`, `rxsame` on a board.

## 13. Version 4 (firmware v2.11-t89)

With every new setting at its default (`unlock false`, `ibus_auto 0`) a node drives exactly as v2.10b does. The one
thing a default v2.11 node does that v2.10b did not is the `C` line in radio mode (`ibus_line_ms 500`; set it to 0
for none). Everything below is from the source and the host tests (`tests/host_tests.cpp`), with bench results where marked.

### The speed unlock (`unlock`)

- Off (the default): as before. At boot the cap is the saved value but at most 13 %; `v`, `speed_max`, `drive_max`
  and `vmax` stop at 3 turns/s. From v2.11b-t90 the saved cap and the cap in force are two things: holding the cap to
  13 % does not overwrite a higher saved value, so turning the unlock on and saving brings the saved cap back at the
  next boot with nothing retyped. While held, the boot's settings line says `cap held to 13 (20.0 saved)`, `cfg show`
  shows the saved cap and adds `# cfg cap: 20.0 % saved, 13.0 % in force (held at boot: ...)`; `s`, `R` and
  `/api/status` `cap` show the cap in force. Setting the cap by hand (`cap`, `cfg set cap`, import, defaults, factory)
  ends the hold.
- On: at boot the saved cap is used as it is (up to 100 %), and all four go up to **30 turns/s**. Why 30: motor A ran
  14.9 turns/s at 53.3 V and 100 % duty (Task 71); motor B's line is 1.68 times steeper, so about 25 turns/s at full
  duty on the same pack (an estimate from the line, never run). 30 leaves room above both and still refuses a typo such
  as 100. Nothing above 3 turns/s has been tuned or tried.
- A motion setting: only with the wheel stopped. `cfg set unlock false` brings any of the three speed settings above 3
  back to 3, and says so. A speed above 3 without the unlock is refused: `# cfg set refused: speed_max: 5 is above 3
  (speed unlock is off)`. A settings file with both is read in any key order.
- Factory settings turn it off. `id` and `s` end with `unlock=0|1`; at boot an unlocked node prints `# settings: SPEED
  UNLOCKED: cap ... % as saved, speeds up to 30 turns/s`; `/api/status` `unlock`; the page shows SPEED UNLOCKED in its
  header while it is on.

### The setup password, BOOT held 10 s, factory settings

- `wifi_pass` defaults to `hovernode` on a new chip and after factory settings. That value is public. A chip that
  already has a saved password keeps it. A changed password is a secret, as before.
- BOOT held 3 s: setup mode on or off, as before. Held on to **10 s**: the setup password goes back to `hovernode` and
  is saved (only that key in the settings file changes), and setup mode comes on with it (restarted if it was on). The
  LED flashes green, ten times a second, for 3 s (the 3 s press shows the usual blue). Line: `# BOOT held 10 s: setup
  password back to the default (hovernode), saved; nothing else changed; setup mode on`.
- `cfg factory` prints what it does; `cfg factory confirm` does it, only with the wheel stopped: every setting to its
  default (password `hovernode`, unlock off, names, mode, gains) and saved at once; saved presets stay. The page has a
  Factory settings button that asks for a second press (no browser pop-up).

### Measure this motor (`motor ...`)

Wheel off the ground, mode serial, wheel stopped, no fault, PWM ok, brake off. From USB (`motor measure`, not in setup
mode; the 1 s watchdog applies: send `k` at least once a second) or from the page (`measure <token> 0 <seq>` on
`/api/drive`, then `mbeat <token> 0 <seq> [s]` every 100 ms; 500 ms without one stops it, code 17).

Open loop, DIR F then DIR R. In each direction: duty 0 until still; the duty rises from 0.5 % at 1 % per second until
a 200 ms window has 3 counts or more (the start duty; nothing by 5 % or the cap: "never turned"); then three levels at
start +1, +2, +3 % (never above the cap; at least two needed), each settling 0.6 s and measured over 0.8 s; a
least-squares line through them gives the slope S (counts/s per %) and the duty where it meets zero speed; then the
brake until still. The run never exceeds the cap and is limited to 30 s. A count running the wrong way, a wheel that
stops turning, one too fast to measure or a run that takes too long ends it with code 19. A warning (no stop) when the
directions differ much: slopes more than 25 % apart, or start duties more than 0.5 % apart. STOP, `x`, an empty line,
any other USB command but `s`, `r` and `motor result`, the stall guard, a fault or setup mode changing end it at once
(duty 0, brake off, nothing proposed).

Proposed gains, the Task 72 scaling of set C (tuned on a motor whose line is 35.9 counts/s per %):

```
kp = 2.6 x 35.9 / S      ki = 40 x 35.9 / S      kv = cpr / S      d0 = the zero-speed duty
```

S is the mean of the two directions' slopes. Motor B (S 60.2, zero 0.78) gives kp 1.55, ki 23.9, kv 5.45, d0 0.78.
The other gains are left alone. Nothing is applied until `motor save` (only stopped): kp, ki, kv, d0 in use, `gainset
measured`, and saved. `motor discard` forgets the result; nothing changes. `motor result` prints it again, with the
proposal beside the gains in use. `/api/status` `mm` carries the state, the per-direction results and both gain sets.

### Built-in presets

`motorA` (motor A: set C, kp 2.6 ki 40 kv 9.1 d0 0.95) and `motorB` (motor B, the bench board's set: kp 1.55 ki 23.8 kv 5.45
d0 0.78), beside `C` and `D48`. `preset load motorB`.

### Radio-to-USB handover (`ibus_auto`)

`ibus_auto` is a receiver channel (0 = none, the default). In radio mode, while that switch reads above
`ibus_sw_on_us`:

- The speed target comes from USB `v` (turns/s, held to `speed_max`, and from v2.11b-t90 to `speed_max` x the
  speed-range switch's share: the switch is a governor in the driver's hand; see the note below), through the drive's ramps and the closed loop as
  the sticks' target would. The sticks are ignored for speed. `v` must come again within 1 s (`k` also feeds it), or the
  wheel stops (code 2). Reply: `# v +0.500 turns/s (radio handover: USB drives)`.
- The radio keeps its authority: enable off stops, the brake channel brakes, a lost link, the lost-link mark, failsafe
  values or the receiver timeout stop.
- **Brain mode needs a receiver that stops sending, or marks the link lost, when the transmitter's link is lost.** The
  FS-A8S does (it goes silent about 0.5 s after the link is lost; it never set the lost-link mark in
  Task 87's 182,000 frames) and is the standard receiver. The FS-iA6B does not: with its
  transmitter off it keeps sending its last frame, and while USB drives the frozen-radio rule has no stick to watch,
  so nothing stops the wheel but the PC's own watchdog. The page's help for `ibus_auto` says the same.
- Each change of the switch is a safe start, code 18 when the drive was armed or the wheel turned: `# handover: speed
  from USB v; the sticks are ignored for speed (ch6 = 2000 us): target 0 until a v arrives`, and back: `# handover:
  speed from the radio again (ch6 = 1000 us): the stick must be at neutral first`. A `v` from before the switch is never
  used; one sent while the drive is not armed is dropped.
- Switch off, or `ibus_auto 0`: `v` is refused in radio mode, as before (with the switch off: `# refused v 0.5: the
  radio's handover switch (channel 6) is off: the radio owns the wheel`).
- `R` ends with `src=radio` or `src=usb`. `input` shows `| handover ...`.

### The channel line `C` (radio mode)

Every `ibus_line_ms` (default 500 ms; 0 = off; else 100..5000), in radio mode only, whole or not at all like `R`:

```
C ms=41200 rx=ok ch=1500,1500,1000,1500,2000,1000,1500,1500,1500,1500,1500,1500,1500,1532
```

`ms` as on `R`; `rx` the same word as `R`'s `rx=`; `ch` the 14 channel values in us from the last good frame (0 before
any frame). It lets a PC see which channel a switch is on. Channel 14 (on the FS-A8S, its signal value) is also on the
page and in `/api/status` `in.ibus.ch14`, for display only. (Host test line.)

### Pot mode's enable switch

GPIO1 to ground (was GPIO9), so GPIO9 and GPIO10 stay free for CAN.

### Note under version 4, 2026-12-20 (Task 90): firmware v2.11b-t90

No line format changed, so the version stays 4. What changed:

- **The speed-range switch governs USB `v`.** In brain mode (`ibus_auto`) a `v` larger than `speed_max` x the range
  position's share (`range_lo`, `range_mid`, high = 1) is held to it: clamped, not scaled and not refused. `R`'s `vt=`
  shows the held target. A `v` within the limit is used as sent. The reply names the hold:
  `# v +1.500 turns/s (radio handover: USB drives; held to 0.66: range switch low, 0.33 of speed_max 2.00)`. With no
  range channel (`ibus_range 0`) only `speed_max` applies. Moving the switch while USB drives changes the limit through
  the ramps, without a stop.
- **The saved cap is kept while a boot holds the cap in force to 13 %** (section 13, the speed unlock).
- **The LED shows the colour the code names.** These boards' LED takes red first; v2.11-t89 and earlier sent green
  first, so the 10 s BOOT press flashed red instead of green. New bench command `led red|green|blue|white|off`: one
  colour for 10 s (`# led green for 10 s (colour order RGB)`), not for a controller.
- `ibus_auto`'s help text: the receiver requirement above.
- Bench (Task 90): the setup page loads with the FS-i6X switched on next to the node, so no "transmitter off" rule.
- Found on the bench and **not changed** in this build (for the next one): the loop's speed reading has a timing
  race (the time of the last edge can be read after the clock, so a tick reads 0) and a 1-count bound that reads low
  when edges come unevenly; both grow with speed (about 6 % of 20 ms readings at 3 turns/s, 14-21 % at 16), and the
  loop runs about 2 % fast because of them. The runaway rule (|speed| > 3 x target) trips at the end of a quick
  slow-down or a crawl reversal (a nuisance stop, cleared by the enable switch). `ramp_down` (default 2 turns/s per
  s) was set for a 1 turn/s top speed: 8 s to stop from 16. The FS-A8S repeats its last frame about 0.5 s after the
  transmitter goes off, so a transmitter-off stop at 16 turns/s came 0.7 s late (about 14 turns in all).

## 14. Version 5 (firmware v2.12-t91, v2.12a-t91, v2.12b-t91)

With every setting at its default a node drives as v2.11b does (the defaults `ramp_up_s 1` and `ramp_down_s 0.5` at
`speed_max 1` are exactly v2.11's 1 and 2 turns/s per s; `brake_stop_above 0` is off), except where a fix below removes
a fault: the speed reading and the runaway rule. The version goes up because two settings a controller may set
changed name and meaning. From the source and the host tests (`tests/host_tests.cpp`), with bench results where marked.

### Ramps as seconds (`ramp_up_s`, `ramp_down_s`)

- The knob, radio and page ramps are now the time from stop to the top speed (`ramp_up_s`) and from the top speed
  to stop (`ramp_down_s`), 0.1..30 s. The rate is `speed_max / seconds`, so raising the top speed keeps the times:
  at `speed_max 16`, `ramp_down_s 1.33` slows at 12 turns/s per s (v2.11 needed `ramp_down 12` for that, and its
  default 2 meant 8 s to stop from 16). A smaller change takes its share of the time.
- **Converted on the first boot:** a settings file (or `cfg import`) with `ramp_up` or `ramp_down` gets
  `ramp_up_s = speed_max / ramp_up` and `ramp_down_s = speed_max / ramp_down`, using the `speed_max` in the same
  file (1 if it has none), held to 0.1..30 s; the old keys are taken out. The node says so at boot:
  `# settings: ramp_up 4 turns/s per s -> ramp_up_s 4 s, ramp_down 12 turns/s per s -> ramp_down_s 1.33 s (top speed 16: the same rates)`.
  The file keeps the old keys until the next save. A file that already has the new key keeps it and the old one is
  dropped. `cfg set ramp_up` is refused and names `ramp_up_s`.
- `R`, `s` and the drive's `#` lines do not carry the ramps; the page drive's ARMED line gives the rates.

### `range_lo` and `range_mid` down to 0.01

0.02 of a top speed of 16 is a crawl of 0.32 turns/s. The range switch itself is unchanged.

### The speed reading

The loop's speed estimate read the clock before the time of the last encoder edge; an edge in between made the
edge "newer than now", and the tick read 0 (more often the faster the wheel: in Task 90 about 6 % of readings at
3 turns/s, 14-21 % at 16). And its "1 count per time since the last edge" bound bit as soon as a gap passed the mean
interval, but quadrature edges are uneven (A and B are not 90 degrees apart on these motors), so readings came out low.
The loop answered both by driving about 2 % fast. Now the clock is read after the edge time (and a negative age
counts as 0), and the bound waits for 3 x the mean interval. On the host model (uneven edges as motor B's): v2.11 had
14 / 39 / 62 zero readings in 700 at 3 / 8 / 16 turns/s and a mean error of -2.9 / -6.9 / -9.4 %; v2.12 has none and
+0.2 / -0.1 / +0.1 %. A stopping wheel still reads down to 0 as before (still detection unchanged above 0.15 turns/s).

### The runaway rule

Over the limit (as before: 3 x the target, at least 0.15 turns/s, 15 ms) is a fault only if one of these holds:
- **driven its way:** the output is 1 % or more the way the wheel turns (a loop feeding itself);
- **gaining:** not driven its way, the wheel turned this way or was at rest 100 ms ago, and its speed is up by more
  than max(0.05 turns/s, 10 %) since then (the encoder's sign reversed; a controller driving at duty 0);
- **held:** not driven its way, and its 100 ms mean speed is above the limit and not below the 100 ms mean 300 ms
  earlier (a controller holding speed at duty 0; about 400 ms to trip, the old rule 15 ms).
The speed must rest on at least 4 counts (a still wheel's 2-count lurch at a crawl start tripped it in Task 90).
Replayed from Task 90's log, all three nuisance trips (a crawl-start lurch; a quick slow-down where the loop's own
reverse push carried the wheel through zero; a quick slow-down coasting at drive 0) trip the old rule and not the
new. On the host model, a reversed encoder trips at the same time as before (10 ms later at a crawl), a loop feeding
itself at the same time, a controller driving at duty 0 in 70 ms (35 ms before). The reason now ends in
`; driven its way`, `; gaining, not driven its way: encoder sign or controller?` or `; held with no drive its way:
controller?`; the fault code is still 3.

### The RioRand's BRAKE input, measured (Task 91 Part 2)

v2.12-t91 had a "brake assist" (`brake_assist`, `brake_period_ms`) that pulsed BRAKE to slow the wheel to a lower
speed. On the bench board's free wheel the RioRand's BRAKE turned out to be **all or nothing behind a slow filter**: it acts
0.15 to 0.3 s after the pin goes high, then stops the free wheel within about 0.06 s. Pulses act only through
averaging, with a threshold near 45-50 % duty at a 5 ms period; at 20 to 200 ms periods only 75 % or more braked at
all, and then fully. There is no duty that brakes part-way. From 5 turns/s, still in (coast 1.1 s): 5 ms period
25 % 1.04 s, 45 % 0.89 s, 50 % 0.49 s, 75 % 0.41 s; 20 ms 25 % 1.10 s, 50 % 0.83 s, 75 % 0.41 s; 100 / 200 ms at
75 % 0.54 / 0.51 s. From 8 turns/s (coast 1.62 s): 5 ms 45 % 0.83 s, 75 % 0.41 s; 100 ms 25 % 1.23 s, 50 % 1.32 s,
75 % 0.65 s. The full brake (1 ms trace): 5 turns/s still in 228 ms (coast 955), 8 turns/s in 227 ms (coast 1410),
with nothing for the first ~160 ms. Under 1.5 turns/s a wheel stops in under 0.7 s anyway and the brake adds
nothing. So v2.12a-t91 took the assist out (settings `brake_assist` and `brake_period_ms` gone; a file that has them
loads, and keeps them as unknown keys with no effect, as any unknown key) and put in the on/off rule below. (v2.12's `bpt` at 100 % did not brake at all: the S3's
14-bit LEDC cannot hold the core's full-on value; from v2.12a 100 % sets the pin as a plain GPIO high.)

### Brake to stop (`brake_stop_above`), from v2.12a-t91

Off by default (0); with it off nothing changes. On (turns/s): while the drive is running, if the command goes to
neutral, or against the wheel's turning, while the wheel turns faster than `brake_stop_above`:
- target 0, duty 0 and the full BRAKE at once (phase `brake-rev`), until the wheel is still; then as any brake then
  reverse (neutral: the brake mode's usual stop; reversed: ramp up the other way from 0). The motor is never driven
  against its turning.
- If the command comes back the wheel's way first, asking at least half the wheel's speed, and **stays so for
  150 ms** (v2.12b-t91), the BRAKE lets go and the target picks up from the wheel's speed (at most the command), as a
  brake input let go. v2.12a let go at once: a radio stick's spring-back (past neutral, then 10 to 60 ms back the
  wheel's way) let the brake go on most let-gos, and once restarted the wheel at the bounce's small target with the
  wheel above 3 x that target, so the runaway rule tripped.
- Slower than the setting, or easing off without reaching neutral, the slow-down time `ramp_down_s` applies as
  before.
- `#` events: `brake to stop: neutral|reversed at X turns/s (above Y): duty 0 + brake until still`, then
  `brake to stop: wheel still after N ms, brake off` or `brake to stop: the command came back after N ms: brake off,
  on from X turns/s (wheel Y)`.
- Stops (enable off, signal lost, `x`, STOP, a fault) use the full brake as before.
- **What it cannot promise:** braking energy goes into the motor windings and the controller as heat; the RioRand is
  a 15 A part and nothing on the node measures current. Measured on a free wheel only, until the robot exists.

On the bench board (motor B, `speed_max 16`, radio, Task 91 Part 3): from 16 turns/s with `brake_stop_above 5`, let-go to still
0.39-0.51 s forward and 0.45-0.48 s back, against 1.46-1.68 s with it off at `ramp_down_s 1.33`.

### The runaway rule after a drive its way (v2.12a-t91)

The "gaining" and "held" tests (above) are also excused while the loop drove the wheel's present way (output 1 % or
more) within the last 300 ms: the RioRand answers the speed input late, so a wheel keeps gaining for a moment after
the drive lets go. Rocking the stick by hand on v2.12 tripped "gaining" (58 counts/s against a limit of 49, 30 ms after
a push its way) and "held" (-142 against 139, 60 ms after one); replayed from the log, both trip with the v2.12 rule
and not with v2.12a's. A reversed encoder is never excused (the loop's push is always against the count) and trips as
fast as before; a controller that runs on at duty 0 after the loop drove its way is caught up to 300 ms later
(310 ms on the host model).

### Bench command `bpt` (test only)

- `bpt <period ms> <duty %> [max ms]` (test only): with a USB `v` loop running, duty 0, then BRAKE
  pulses until the wheel is still or the time is up; `BP <ms> <speed c/s> <pos>` every 10 ms. Not for a controller.

### Not built: a "same frame at speed" lost-radio rule

The FS-A8S repeats its last frame for about 0.5 s after the transmitter goes off. From the raw frames of Tasks 87, 88
and 90 (transmitter on, 364,612 frames), byte-identical runs that ended in a changed frame lasted up to 23 s at
neutral, 0.48 s with the stick held part-way, and **2.7 s at full stick** (1.7 s at full stick while driving at
16 turns/s in Task 90). Channel 14 (signal) sits at 1990-2000 at the bench and seldom changes. A live run at full
stick is longer than the receiver's 0.5 s tail, so a same-frame rule would stop a healthy drive; it was not built.
The receiver's own failsafe setup (it stops sending) remains the answer, with `ibus_timeout_ms` (200 ms) after it.
