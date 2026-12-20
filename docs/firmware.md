# Firmware

The node firmware runs on an ESP32-S3 SuperMini. It reads the drum encoder and drives a RioRand ZS-X11H controller:
speed as 20 kHz PWM (lifted to 0-5 V by the 74AHCT125 buffer), DIR and BRAKE.

- `firmware/node-fw-v2/`: firmware v2, the current firmware. Source, setup page, host tests, tools.
- `firmware/baseline-v1.6/`: the v1.6 source (`node-test/node-test.ino`) and the SHA-256 sums of the binaries we
  tested. v1.6 is the firmware the breadboard node ran at 38.5 V and 53 V. Kept so a board can go back to it.

The current build is **v2.12b-t91** (20 Dec 2026). It is the phase-1 release: a node can be set up from its own
Wi-Fi page, with no PC, and driven from a FlySky radio or over USB.

Anyone writing a controller (a PC or a small computer that drives nodes over USB) should read
[node-interface.md](node-interface.md). It is the full contract: every line the node sends, every command, the stop
and fault codes, the safety rules a controller must know. This page summarises and links to it; where the two
differ, node-interface.md and the source win.

## Status

What has been tried, and on what:

- **Host tests:** 1702 passed, 0 failed. **Page tests** (headless browser, against a stand-in node): 27 and 15
  passed, 0 failed.
- **One real motor.** Board 2 (the breadboard node) with one hub motor ("motor B", a faster-wound motor than the
  one in the v1.6 results), on a hoverboard pack, wheel off the ground, mount clamped. On it, from 15 to 20 Dec
  2026, each on the build it arrived in: serial speed commands, the page's bench drive, radio drive in three speed
  ranges, measure this motor, the speed unlock up to 16 turns/s, and brake to stop. v2.12b itself had a short radio
  recheck: all three ranges, four brake stops from 10 to 16 turns/s, no faults.
- **Four more boards** carry v2.12b for a four-wheel skid-steer robot that is not built yet. They were flashed and
  read back bare, with no battery and no motor.

Not tried: the node PCB (v1D and v1E are not built), pot mode on a real motor, any wheel on the ground or under load,
measure this motor on a second motor type, brake to stop on anything but a free wheel, speeds above 16 turns/s, and a
long drive to count rare false stops. See [test-results.md](test-results.md) and [known-issues.md](known-issues.md).

## Contents

- [Pins](#pins)
- [Setup from the page alone](#setup-from-the-page-alone)
- [Wi-Fi setup mode](#wi-fi-setup-mode)
- [The setup password](#the-setup-password)
- [Factory settings](#factory-settings)
- [Control modes](#control-modes)
- [Safe start, ramps, reversal and brake](#safe-start-ramps-reversal-and-brake)
- [Brake to stop](#brake-to-stop)
- [Speed unlock](#speed-unlock)
- [Measure this motor](#measure-this-motor)
- [Radio-to-USB handover](#radio-to-usb-handover)
- [The channel line](#the-channel-line)
- [Safety limits in every mode](#safety-limits-in-every-mode)
- [Bench drive from the page](#bench-drive-from-the-page)
- [Serial commands](#serial-commands)
- [HTTP API](#http-api)
- [Settings](#settings)
- [Not built](#not-built)
- [Building and flashing](#building-and-flashing)
- [The web page build](#the-web-page-build)
- [Host tests](#host-tests)
- [Page tests](#page-tests)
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
| 0 | BOOT button: held 3 s starts or ends Wi-Fi setup mode; held 10 s restores the setup password |
| 48 | RGB LED (WS2812) |
| 2 | Pot mode: pot wiper (ADC, internal pull-down) |
| 1 | Pot mode: enable switch to ground (closed = enabled). GPIO9 before v2.11. |
| 11 | Pot mode: forward/reverse switch to ground (closed = reverse) |
| 12 | Pot mode: brake button to ground, normally closed (open = brake) |
| 13 | Radio mode: receiver i-BUS signal in (UART, 115200 baud, receive only, internal pull-up) |
| 9, 10 | Kept free for CAN. No CAN firmware. |

GPIO2, 11, 12 and 13 are also wired to headers on the v1D board (the temperature header, the I2C header and the
servo header). GPIO1 reaches only a breakout row. See [known-issues.md](known-issues.md) before using pot mode or the
radio on a PCB. ESP32 pins are 3.3 V only. Measure a receiver's signal voltage before connecting it. Never put 5 V on
the pot wiper.

The encoder is counted by the chip's hardware pulse counter (x4 quadrature, 1 µs glitch filter). A software decoder
on pin interrupts counts in parallel as a cross-check and gives the speed estimate. One wheel turn is 328 counts with
the v3b drum (`cpr`).

## Setup from the page alone

A flashed node needs no PC. Everything below is done from a phone or laptop on the node's own Wi-Fi. The only
time you need USB is to flash the firmware ([Building and flashing](#building-and-flashing)).

Wheel off the ground, mount clamped, battery plug in reach, for every step that turns the wheel.

1. Power the node. Hold BOOT for about 3 s, with the wheel stopped. The LED blinks blue slowly: setup mode is on.
2. On the phone or laptop, join the Wi-Fi network `HoverNode-<chip>` (see the name rules below). The password is
   `hovernode`.
3. Open `http://192.168.4.1/`.
4. **Basic tab:** name, machine, position (for example `LF`), side, forward direction. Press Save. From the next
   time setup mode starts, the network carries the machine and position in its name.
5. **Check the forward direction** with the drive panel (mode `serial` only): ARM, move the slider a little forward,
   watch which way the wheel turns. If it is wrong, change `fwd_dir` (Forward direction) and try again.
6. **Measure this motor** (mode `serial`, battery in): press Measure, wait about 12 s, read the proposal, then
   Save these gains or Discard. See [Measure this motor](#measure-this-motor).
7. **Control mode:** set `mode` to `ibus` (radio) or `pot` (knob and switches). Set the receiver channels and limits
   in the Advanced tab ([Control modes](#control-modes)). Press Save.
8. Optional: set your own setup password (`wifi_pass`, Advanced tab) and Save. Write it down. BOOT held 10 s puts it
   back to `hovernode` if you lose it.
9. Press **End setup mode** (or leave it: it ends by itself after 300 s with no page activity). The radio or knob
   takes over, through safe start: nothing moves until the throttle has been seen at neutral.

Every change on the page goes through the same commands as USB (`cfg set`, `preset load`, `cfg save` ...), so the
same checks and refusal reasons apply. A change is used at once; Save keeps it over a restart.

## Wi-Fi setup mode

Setup mode is for setting up a node with a phone or laptop. It is off at every boot.

- **On:** hold BOOT about 3 s, or `wifi on` over USB. Only with the wheel stopped.
- **Off:** End setup mode on the page, another 3 s BOOT hold, `wifi off` over USB, or `wifi_idle_s` (300 s) with no
  page activity. No time-out while the bench drive is armed or a motor measure runs.
- Ending setup mode while the wheel turns sets duty 0 and the brake first, and takes the access point down only once
  the wheel is still (or after `brake_max_ms`).
- **Access point only.** The node never joins any network. Name: `HoverNode-<machine>-<position>-<chip>`, where chip
  is the last 4 hex digits of the chip's MAC address. With no machine set: `HoverNode-<chip>`. At most 32
  characters: a long machine and position are shortened to fit. WPA2, channel 1, up to 4 clients, transmit power
  8.5 dBm.
- **Page:** `http://192.168.4.1/`. One self-contained page, stored gzipped in the firmware. Nothing is fetched from the
  internet. The node answers every name lookup at once with "no such name".
- **While setup mode is on, the radio and the knob count as invalid input** ("Wi-Fi setup mode on"): a node in radio
  or pot mode stops and brakes. Serial motion commands are refused. Only the page's bench drive and Measure can turn
  the wheel, and only in mode `serial`. Safe start applies after setup mode ends.
- **Range:** the access point runs at low power on purpose (8.5 dBm: at full power one board's access point was not
  heard at all). Keep the phone or laptop close. Once on the bench a PC about 4 m away joined the network but could
  not load the page; the cause was not found. The next day the same PC loaded it, also with the radio transmitter
  switched on next to the node.
- **LED:** slow blue blink (0.5 Hz) while on, fast blue blink (4 Hz) with a client connected, flashing white for 10 s
  on IDENTIFY, fast green flashing for 3 s after BOOT held 10 s. These boards' LED takes its colours in RGB order;
  the firmware sends them that way (green checked by eye on one board).

The page shows: a header (name, machine and position, chip id, firmware, link light, setup-mode time left, a SPEED
UNLOCKED mark while the unlock is on, IDENTIFY, End setup mode); a dashboard (turns/s, duty, direction, brake, mode,
armed, speed range, faults in words); the inputs panel for the mode in use (in radio mode: every channel in use, the
handover switch and channel 14); the drive panel; Measure this motor; settings in Basic and Advanced tabs, each with
label, unit, range, default and explanation; presets and settings files; Restore defaults and Factory settings; a log
of every command and reply. The page has no list of settings of its own: it is built from `/api/cfg`.

The page in radio mode, a speed-range switch in its middle position, ARM still waiting for a steady link (firmware
v2.3, simulated wheel; chip id and node name replaced in the picture; the v2.12b page adds the parts listed above):

![Setup page, 1280 px wide, radio mode](../media/setup-page-1280-ibus.png)

<img src="../media/setup-page-400-ibus.png" alt="Setup page on a 400 px wide phone screen" width="300">

No firmware update over Wi-Fi. The flash layout keeps a second app slot for it.

## The setup password

**The default setup password is `hovernode`.** A new chip has it, factory settings put it back, and BOOT held 10 s
puts it back. It is public: it is in this repository.

Why a public default is acceptable here:

- Setup mode is off at every boot and never comes on by itself. Starting it takes a hand on the node (BOOT held
  3 s) or a USB cable (`wifi on`), and only with the wheel stopped.
- It ends by itself after `wifi_idle_s` (300 s by default, 60 to 1800 s) with no page activity.
- While it is on, the radio and the knob are ignored (counted as invalid input, so the wheel stops), and serial
  motion commands are refused. Nobody on the Wi-Fi can drive a radio or pot node through the page.
- The node is only ever its own access point. It never joins another network and serves nothing but its page.

What is left: during those minutes, someone within Wi-Fi range who knows the default can open the page. In mode
`serial` they could arm the bench drive (at most `drive_max`, 0.5 turns/s by default) or start a motor measure, and
they could change and save settings. If that matters where you work, set your own password.

- **Change it:** `wifi_pass` on the page (Advanced tab) or `cfg set wifi_pass <8..63 characters>` over USB, then
  Save. It takes effect the next time setup mode starts; a phone or laptop that saved the old one must forget it.
- **A changed password is a secret.** The page and `cfg show` mask it, the settings download leaves it out, an
  uploaded settings file never changes it, and the page may not ask for it (`cfg get wifi_pass` is refused over
  HTTP).
- **Where it does appear:** on the node's USB serial, in the line that reports setup mode starting, and in reply to
  `cfg get wifi_pass` and `cfg export` over USB. Keep those lines out of logs you share.
- **Lost it:** hold BOOT for 10 s (wheel stopped). At 3 s setup mode toggles as usual; at 10 s the password goes back
  to `hovernode` and is saved (only that key in the settings file changes, nothing else), setup mode comes on with it
  (restarted if it was on), and the LED flashes green fast for 3 s. USB line:
  `# BOOT held 10 s: setup password back to the default (hovernode), saved; nothing else changed; setup mode on`.
- A chip that already had a saved password from older firmware keeps it until you change it or hold BOOT 10 s.

## Factory settings

- **Page:** Factory settings (Presets and files). The first press only asks; press again to do it. No browser pop-up.
- **USB:** `cfg factory` says what it will do; `cfg factory confirm` does it.
- Only with the wheel stopped. Every setting goes to its default, the setup password to `hovernode` and the speed
  unlock off, and it is saved at once. Saved gain presets stay. The previous settings file is kept on the chip as
  `/settings.prev.json`.
- Afterwards join the network again with `hovernode` (its name loses the machine and position).
- **Restore defaults** (`cfg defaults`) is the milder one: every setting to its default but the password kept, and
  nothing saved until you press Save.

## Control modes

The setting `mode` picks where the speed command comes from. Changing it stops the wheel.

| Mode | Command source | Notes |
|---|---|---|
| `serial` (default) | Commands over USB serial | The v1.6 command set, plus the v2 commands. The page's bench drive and Measure work only in this mode. |
| `pot` | A pot and three switches on the node | Throttle from the pot. Forward/reverse, enable and brake switches. Tested only with injected inputs on the simulated wheel. |
| `ibus` | A FlySky receiver's i-BUS output ("radio mode") | Throttle, steering and switch channels, chosen in the settings. |

**A node listens to the radio or to USB, not both,** except through the radio-to-USB handover below. In `pot` and
`ibus` modes the serial motion commands (`p`, `v`, `pos`, `wig`, `rev`, `stopcmp`, `brakerev`, `brakep`, `dir`,
`faulttest`) are refused. These still work over USB: `x` (a stop; neutral is needed after), `brake on` / `brake off`,
status, settings, `id`. In `serial` mode the enable switch and the radio are not read at all.

### Pot mode

- The pot reading (0..4095) is scaled between `pot_min` and `pot_max`, with a dead zone (`pot_dead`) and smoothing
  (`pot_filter_ms`). Full travel = `speed_max`.
- A broken wiper reads 0 (internal pull-down), which means stop.
- Each switch can be marked as not fitted (`sw_rev`, `sw_enable`, `sw_brake`).
- The brake button always needs the knob back at zero before the wheel moves again (a loose wire on a normally-closed
  button reads as pressed).

### Radio mode (`ibus`)

The receiver to use is the **FlySky FS-A8S**, set to i-BUS. Wiring, binding and the transmitter's switch setup are in
[wiring.md](wiring.md) and [build-guide.md](build-guide.md). What the firmware does:

- **Channels:** throttle (`ibus_thr`, default 2), steering (`ibus_steer`, default 1), enable switch (`ibus_enable`,
  default 5), brake switch (`ibus_brake`), speed range (`ibus_range`), handover (`ibus_auto`). 0 = not used. A switch
  counts as on above `ibus_sw_on_us` (1700 µs).
- **Steering:** full steering adds `ibus_steer_gain` (0.5) of full throttle to one side and takes it from the other.
  `side` tells the node which side it is on.
- **Speed range:** a 3-position switch picks low, middle or full speed (`range_lo` 0.33, `range_mid` 0.66, full = 1 of
  `speed_max`; each can go down to 0.01). A 2-position switch gives low and full. It scales throttle and steering
  together. A change while moving goes through the normal ramps.
- **Signal lost** stops the wheel and brakes. It drives again only after the throttle has been at neutral. Any of:
  - no good frame for `ibus_timeout_ms` (200 ms);
  - `ibus_bad_run` (5) bad checksums in a row;
  - a channel in use below `ibus_fs_lo` (950 µs) or above `ibus_fs_hi` (2050 µs) (a receiver's failsafe values);
  - the lost-link mark: any of the top four bits set in a channel word (`ibus_flag_lost`, on by default; turn it off
    for a receiver that packs channels 15 to 18 into those bits);
  - frozen frames: byte-identical frames for `ibus_frozen_ms` (3000 ms) while the stick asks for motion.
- **What the FS-A8S does when the transmitter goes off,** measured on the bench: it repeats its last frame for about
  0.5 s, then sends nothing. The 200 ms rule then stops the node: about 0.7 s from switch-off to duty 0 (0.72 to
  0.74 s at 0.25 to 1.05 turns/s with the pack in). At 16 turns/s on a free wheel that was about 14 turns before the wheel
  was still, about 7 m at the tyre.
- **The older FS-iA6B repeats its last frame for ever** with the transmitter off. Only the frozen-frame rule catches
  it (3.0 s to duty 0 on the bench), and a stick held hard against its stop can also sit unchanged for seconds. Do not
  use it for a robot, and never for the handover (below).
- With the FS-i6X transmitter we used, no frames come at all until every switch is up, so a restart always begins
  with enable off and the lowest speed range.

The i-BUS parser is our own ([src/ibus.h](../firmware/node-fw-v2/src/ibus.h)), host-tested. No i-BUS library is
linked.

## Safe start, ramps, reversal and brake

These rules apply in `pot` and `ibus` modes, to the page's bench drive and to the handover. They are in
[src/drivectl.h](../firmware/node-fw-v2/src/drivectl.h).

**Safe start.** Nothing moves until the command has been seen at neutral, with the input valid, enabled and no
brake. This applies after power-up, after a mode change or other drive setting, and after every stop: input lost,
failsafe, enable off, brake input, loop fault, stall guard, Wi-Fi setup mode, `x` on USB. Neutral is a command under
2 % of full.

**Ramps.** The command sets a speed target (command x `speed_max`, x the speed range). The target moves at a rate set
as a time: `ramp_up_s` (default 1 s) from stop to `speed_max`, `ramp_down_s` (default 0.5 s) from `speed_max` to stop.
A smaller change takes its share of the time, and raising `speed_max` keeps the times. The firmware's speed loop then
holds the target. (Before v2.12 these were rates in turns/s per s, `ramp_up` and `ramp_down`. A settings file with the
old keys is converted at boot to the same rates; `cfg set ramp_up` is refused and names the new key.) On the bench
at 16 turns/s a stop on the ramp alone took about 20 % longer than `ramp_down_s`: the wheel follows only as fast as it
coasts and the loop can hold it back.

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

**A brake you hold** (the page's BRAKE button, the radio brake channel): duty 0 and BRAKE on while it is held. When
it is let go, `brake_release` decides: `resume` (default) drives on from the wheel's own speed and stays armed;
`neutral` waits for the throttle at neutral. The pot brake button always works as `neutral`.

**A stop for a fault** sets duty 0 and turns the loop off at once, then brakes as `brake_mode` says. A latched loop
fault is cleared by the enable input going off and on again, or by `clear` over USB.

The controller gives BRAKE priority over the speed input. While BRAKE is on, the firmware holds the duty at 0,
except for the test command `brakep`.

**The RioRand's BRAKE input is all or nothing,** measured on a free wheel: it acts 0.15 to 0.3 s after the pin goes
high, then stops the wheel within about 0.06 s. From 5 turns/s the full brake had the wheel still in 228 ms against
955 ms coasting. Pulsing it does not brake part-way: there is no gentle braking to a lower speed. As we understand
it the brake shorts the motor, so it slows a turning wheel but cannot hold a still one on a slope.

## Brake to stop

Setting `brake_stop_above` (turns/s, Basic tab, Braking). **Off by default (0).** With it off nothing changes.

With it on: while the drive runs, if the command goes to neutral, or is reversed, while the wheel turns faster than
`brake_stop_above`:

1. Target 0, duty 0 and the full BRAKE at once, until the wheel is still. The motor is never driven against its
   turning.
2. Then the usual: at neutral, the brake mode's stop; reversed, ramp up the other way from 0.
3. If the command comes back the wheel's way first, asking at least half the wheel's speed, and **stays there for
   150 ms**, the brake lets go and the drive picks up from the wheel's speed. (The 150 ms is v2.12b's fix: a radio
   stick springing back past centre bounced the wheel's way for 10 to 60 ms and let the brake go too early.)

Slower than the setting, or easing off without reaching neutral, `ramp_down_s` applies as before. Stops for a fault,
enable off or a lost signal brake fully as always.

Measured on board 2's free wheel, radio, `speed_max` 16, `brake_stop_above` 5: let-go at 16 turns/s to still in
0.39 to 0.51 s forward and 0.45 to 0.48 s back, against 1.46 to 1.68 s on the ramp alone (`ramp_down_s` 1.33).

**What it cannot promise.** Braking energy goes into the motor windings and the controller as heat. The RioRand is
a 15 A part and nothing on the node measures current or temperature. It has been tried on a free wheel only. On a
skid-steer machine a reversal on one side brakes that side fully. Start with it off; turn it on per node from the
page, at a modest speed first, and feel the controllers for heat.

## Speed unlock

Setting `unlock` (Advanced tab, Limits and protection). **Off by default**, so a spare node swapped in cannot run
fast until someone unlocks it.

| | Off (default) | On |
|---|---|---|
| Duty cap at every boot | the saved cap, but at most 13 % | the saved cap as it is (up to 100 %) |
| `speed_max`, `drive_max`, `vmax`, serial `v` | at most 3 turns/s | at most 30 turns/s |

- Only with the wheel stopped. Turning it off brings any speed above 3 back to 3, and says so. Factory settings turn
  it off.
- The cap is a separate setting. To go fast: unlock on, raise `cap`, raise `speed_max`, Save. With the unlock off a
  boot holds the cap in force to 13 % but keeps the saved value, so turning the unlock on later brings it back.
- The page shows SPEED UNLOCKED in its header while it is on. `id` and `s` over USB end with `unlock=1`.
- Why 30 turns/s: the first motor ran 14.9 turns/s at 53.3 V and full duty. 30 is above any motor we expect and
  still refuses a typing slip such as 100.
- Tried on board 2's free wheel: 3, 5, 8, 12 and 16 turns/s each way, counts exact, no faults. 16 turns/s (about
  30 km/h, 19 mph at the tyre of a 6.5 in wheel) needed 83 to 87 % duty on that pack; above that the pack runs out.
  Nothing above 16 has been run.

## Measure this motor

Hub motors differ: our second motor needs about 0.6 of the first one's gains. Measure this motor finds the motor's
speed line and proposes speed-loop gains for it.

Wheel off the ground, mode `serial`, wheel stopped, no fault, brake off, battery in.

- **From the page:** Measure. The page sends a heartbeat every 100 ms; 500 ms without one stops the run. STOP or the
  space bar ends it at once.
- **From USB:** `motor measure` (not in setup mode). Send `k` at least once a second (the 1 s watchdog), or it stops.
  Any other command but `s`, `r` and `motor result` ends it.

What it does, open loop, DIR F then DIR R:

1. Duty 0 until the wheel is still.
2. The duty rises from 0.5 % at 1 % per second until the wheel turns (3 counts in 200 ms): the start duty. Nothing by
   5 % (or the cap): "never turned".
3. Three levels at start + 1, + 2, + 3 % (never above the cap; at least two needed), each settling 0.6 s and measured
   over 0.8 s.
4. A straight line through them: the slope S (counts/s per % duty) and the duty where it meets zero speed.
5. The brake until still.

The whole run is limited to 30 s and never exceeds the cap. A count running the wrong way, or a wheel that stops
turning, ends it with a reason. A warning (no stop) when the two directions differ much: slopes more than 25 % apart,
or start duties more than 0.5 % apart.

Proposed gains (set C was tuned on a motor of 35.9 counts/s per %):

```
kp = 2.6 x 35.9 / S      ki = 40 x 35.9 / S      kv = cpr / S      d0 = the zero-speed duty
```

S is the mean of the two directions. The other gains are left alone. **Nothing changes until Save** (`motor save`):
then kp, ki, kv and d0 are in use, `gainset` reads `measured`, and the settings are saved. Discard (`motor discard`)
forgets the result.

Measured on one motor only (board 2, motor B, from the page): 11.5 s, slope 64.4 (63.1 forward, 65.6 back),
proposed kp 1.45, ki 22.3, kv 5.10, d0 0.91, within 7 % of the set scaled by hand. It held speed as well as the hand
set. The result depends on the pack voltage: measure again on a different pack.

Built-in gain presets: `C` (the first motor, about 38 V), `D48` (C for about 53 V), `motorA` (same as C) and `motorB`
(the second motor's hand-scaled set).

## Radio-to-USB handover

For a machine you drive by radio and then hand to a computer on USB. Setting `ibus_auto`: a receiver switch channel
(0 = none, the default). In radio mode, while that switch is on:

- The speed target comes from USB `v` (turns/s), through the same ramps and speed loop as the sticks. The sticks are
  ignored for speed.
- `v` is held to `speed_max` x the speed-range switch's share: the range switch stays a governor in the driver's
  hand. Held, not scaled and not refused; the reply says so.
- `v` (or `k`) must come again within 1 s, or the wheel stops.
- **The radio keeps its authority:** enable off stops, the brake channel brakes, a lost signal stops.
- Each flip of the switch is a safe start. To USB: target 0 until a fresh `v` arrives. Back to the radio: the stick
  must be at centre first. A `v` from before the flip is never used.
- With the switch off, or `ibus_auto 0`, `v` is refused in radio mode as before.

**The handover needs a receiver that goes silent (or marks the link lost) when the transmitter's link is lost,** such
as the FS-A8S. The frozen-frame rule watches the sticks, and while USB drives there is no stick to watch: with an
FS-iA6B and its transmitter off, nothing but the computer's own 1 s watchdog would stop the wheel.

Tried on board 2 on the simulated wheel with the real transmitter (inner left switch on channel 6): every flip, the
stops and the range hold behaved as above. A computer has not yet driven a real motor through it.

The `R` status line ends with `src=radio` or `src=usb`. Details: [node-interface.md](node-interface.md).

## The channel line

In radio mode the node sends one line over USB every `ibus_line_ms` (default 500 ms; 0 = off, else 100 to 5000):

```
C ms=41200 rx=ok ch=1500,1500,1000,1500,2000,1000,1500,1500,1500,1500,1500,1500,1500,1532
```

`ms` is the node's clock, `rx` the link word (as on the `R` line), `ch` the 14 channel values in µs from the last good
frame (0 before any frame). It lets a computer on USB read the transmitter's switches through the node, without its
own wire to the receiver. On the FS-A8S channel 14 is its signal strength (about 1990 to 2000 beside the bench); the
page shows it too, for display only: no rule uses it.

## Safety limits in every mode

- The speed pin is driven low as the first thing at boot, and the PWM module is reset (a restart can leave the old
  PWM running). At duty 0 the pin is read back after start-up, after every stop and once a second. If it is ever
  high, the PWM is detached, the pin held low, and motion refused until a reset.
- **Duty cap** (`cap`): no loop or command can exceed it. At every boot it is held to 13 % or less, unless the speed
  unlock is on.
- In serial mode, `p` raises the duty at most 10 % per second. A drop is immediate.
- **Command watchdog**, serial mode: no `k` or motion command for 1 s while anything moves → duty 0 at once. Status
  polls (`s`, `input`, `id` ...) do not feed it. In page drive and Measure the page's heartbeat takes this role.
- `x` or an empty line: duty 0 at once.
- **Speed loop faults** (duty 0, loop off, latched until `clear` or the enable input off and on): count lost
  (software and hardware counts differ by more than 8), a burst of skipped quadrature steps, runaway, wrong
  direction, stalled at half the cap or more for 2 s.
- **Runaway** (rewritten in v2.12): the speed above 3 x the target (at least 0.15 turns/s, on at least 4 counts) is a
  fault only if the node is driving the wheel its way, or the wheel gains speed without being driven its way (a
  reversed encoder), or it keeps its speed with no drive (a controller not obeying duty 0). A wheel coasting or braked
  down toward a lower target is not a fault. Just after the loop drove the wheel its way the last two tests wait
  300 ms, because the controller answers late.
- **Stall guard**: duty above `sgp` (10 %) with the speed under `sgv` (0.2 turns/s) for `sgd` (500 ms) → stop.
  Every mode. Not saved: every boot starts at 10 / 0.2 / 500.
- **Controller stall unlock** (`lgp`, `lgd`, `lgw`): the RioRand can lock itself off after a stall. With drive above
  `lgp` and no encoder count for `lgd` ms, the duty drops to 0 for `lgw` ms to release it. Our explanation of the lock
  is not proven in every detail.
- DIR changes at most every 20 ms.

The full list, with what each stop does to the brake and the stop codes, is in [node-interface.md](node-interface.md).

## Bench drive from the page

A drive panel for bench tests, with the wheel off the ground. It works only in `serial` mode.

- ARM is off at every page load. ARM is refused unless the wheel is still, the slider is at 0, no loop fault is
  latched and the brake is not on from USB. The page also waits until its link to the node has been live for 6 s
  without a break (a PC may change networks a few seconds after joining), and shows a countdown.
- Slider: -100 % to +100 % of `drive_max` (default 0.5 turns/s, never above `speed_max`). Through the normal ramps and
  the speed loop. `fwd_dir` sets which DIR is forward.
- STOP and BRAKE buttons. The space bar is STOP. BRAKE is held: duty 0 and the brake while it is down; the panel stays
  armed, and `brake_release` decides what letting go does.
- **Heartbeat:** while armed the page sends one with the slider every 100 ms. Each is dropped if not answered within
  300 ms, at most 3 in flight, each with a sequence number.
- **Dead-man (500 ms):** no heartbeat for 500 ms → the target ramps to zero, then the brake per `brake_mode` until
  the wheel is still, and the drive is disarmed. The page disarms itself if no heartbeat has been answered for 600 ms.
- Any loop fault, the stall guard, a second page arming, End setup mode or `wifi off` stops and disarms.
- Settings that affect motion are refused while armed.

## Serial commands

USB serial (the S3's native USB), one command per line. The node prints a `# BOOT` line with the firmware version,
reset reason and boot count, an `R` report line (every 100 ms while anything moves, else every 2 s), in radio mode the
`C` channel line, and `# ...` replies. Line formats, port-opening rules per operating system and the traps are in
[node-interface.md](node-interface.md).

### v1.6 commands (unchanged in v2 serial mode)

| Command | What it does |
|---|---|
| `p <n>` | Target duty in %, clipped to the cap. Rises at most 10 %/s. |
| `x` or empty line | Duty 0 now. |
| `k` | Keep-alive (feeds the 1 s watchdog only). |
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
| `v <turns/s>` | Speed loop, signed. At most 3 turns/s (30 with the speed unlock). |
| `pos <counts>` | Position hold at here + counts. Bench test only. |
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
| `id` | One line: chip id, firmware, interface version, name, machine, position, side, forward direction, mode, unlock. Every mode, no side effects. |
| `cfg show` | All settings and their values (the password masked). |
| `cfg get <key>`, `cfg set <key> <value>` | Read or change one setting. `cfg set <key> ""` empties a text setting. Refused with the reason if out of range, or if it affects motion while the wheel turns. |
| `cfg save`, `cfg load`, `cfg defaults` | Save to the settings file (only stopped), reload it, or put every setting at its default (password kept). |
| `cfg factory`, `cfg factory confirm` | Factory settings ([above](#factory-settings)). |
| `cfg export`, `cfg import` | Print the whole file (it holds the password), or paste a JSON object within 10 s. |
| `cfg describe [key]` | Label, unit, group, default, range and explanation. |
| `cfg files`, `cfg selftest` | List the file system; run the on-board settings file test. |
| `preset list`, `preset load <name>`, `preset save <name>` | Gain presets. Built in: `C`, `D48`, `motorA`, `motorB`. |
| `motor measure`, `motor result`, `motor save`, `motor discard` | Measure this motor ([above](#measure-this-motor)). |
| `sim on`, `sim off`, `sim stall on\|off` | Simulated wheel (see below). Only with the wheel stopped. |
| `inject ...` | Injected inputs for testing (see below). |
| `input` | The inputs and the drive state now, and why it is not running. |
| `ibraw on`, `ibraw off` | Radio mode: print every burst of bytes from the receiver, raw. |
| `wifi`, `wifi on`, `wifi off`, `wifi diag` | Setup mode state, start, end, radio details. `wifi txpower <2..8.5>` is a test command (back to 8.5 dBm at the next start). |
| `enctest [counts]`, `enctest stop` | Encoder self-test (see below). |
| `identify` | LED flashes white for 10 s. |
| `led red\|green\|blue\|white\|off` | One LED colour for 10 s, to check a board's colour order by eye. |
| `looptime` | Main loop timing since the last call: passes, mean and largest gap. |
| `vstat start`, `vstat stop`, `vstat` | Speed error against the loop's target, and the longest gap between control ticks. |
| `drive` | Page drive state: armed or not, why, heartbeats counted and ignored, heartbeat gaps. |
| `usbstat` | USB line counters: lines sent and dropped, stalls, buffer room. For the bench. |
| `lpdiag on`, `lpdiag quiet`, `lpdiag off` | Diagnostics: print every main loop pass over 20 ms (and with `on`, every web request). |
| `bpt <period ms> <duty %> [max ms]` | Test only: from a running `v` loop, duty 0 and BRAKE pulses until still. Used to measure the RioRand's brake. |

`cfg testcorrupt` is a test command: it cuts the settings file in half to prove the recovery at the next boot.

## HTTP API

Only while setup mode is on, at `http://192.168.4.1/`. No HTTP password: anyone on the access point already has the
setup password. Field lists are in [node-interface.md](node-interface.md) (section 9).

| Method and path | What it does |
|---|---|
| `GET /` | The page (gzipped, favicon inside it). |
| `GET /api/status` | JSON: identity, firmware and interface version, fault and stop codes, speed and target, duty, direction, brake, loop, armed, phase, faults in words, the speed unlock, whether the password is still the default, the motor measure's state, setup-mode time left, the inputs for the mode in use (in radio mode every channel in use, channel 14, the handover switch), and the drive panel's state. |
| `GET /api/cfg` | JSON: every setting's value (the password masked), the preset names, and the description of every setting and group. The page is built from this. |
| `POST /api/cmd` | Body: one command line. Only `cfg show`, `cfg get`, `cfg set`, `cfg save`, `cfg load`, `cfg defaults`, `cfg describe`, `cfg factory`, `preset list/load/save`, `motor result/save/discard`, `input`, `identify`, `wifi ...` and `looptime` are taken. Motion commands, `cfg get wifi_pass`, `cfg export` and the test commands are refused. Reply: the command's text reply. |
| `POST /api/drive` | Body: `<verb> <page token> [slider -1..1] [sequence] [s]`. Verbs `arm`, `beat`, `disarm`, `stop`, `brake` (the drive panel) and `measure`, `mbeat` (Measure this motor). Mode `serial` only. |
| `POST /api/import` | Body: a settings JSON file (at most 6000 characters). Checked key by key like `cfg set`. The node keeps its own password. Not saved until `cfg save`. |
| `GET /settings.json` | The saved settings file, without the password. |

## Settings

63 settings, each one flat key. **The full table** (label, unit, group, Basic or Advanced, default, range, whether
it affects a running drive, explanation) is [tests/glossary.md](../firmware/node-fw-v2/tests/glossary.md). It is
generated from [src/cfgschema.h](../firmware/node-fw-v2/src/cfgschema.h) by `host_tests --glossary <file.md>`. The
page, `cfg describe` and the glossary come from that same table.

The ones most builders touch:

| Key | Default | What |
|---|---|---|
| `name`, `machine`, `position` | `node`, empty, empty | Names; machine and position are part of the Wi-Fi name. |
| `side`, `fwd_dir` | `left`, `F` | Which side of the machine; which DIR is forward. Opposite sides usually need opposite `fwd_dir`. |
| `mode` | `serial` | `serial`, `pot` or `ibus`. |
| `speed_max` | 1 turns/s | Full throttle. At most 3 unless `unlock` is on. |
| `ramp_up_s`, `ramp_down_s` | 1 s, 0.5 s | Time from stop to `speed_max` and back. |
| `reverse`, `brake_mode`, `brake_release` | `ramp`, `stop`, `resume` | See [Safe start, ramps, reversal and brake](#safe-start-ramps-reversal-and-brake). |
| `brake_stop_above` | 0 (off) | [Brake to stop](#brake-to-stop). |
| `unlock`, `cap` | false, 13 % | [Speed unlock](#speed-unlock) and the duty cap. |
| `drive_max` | 0.5 turns/s | The page slider's full travel. |
| `ibus_thr`, `ibus_steer`, `ibus_enable`, `ibus_brake`, `ibus_range`, `ibus_auto` | 2, 1, 5, 0, 0, 0 | Receiver channels (0 = not used). |
| `range_lo`, `range_mid` | 0.33, 0.66 | Speed-range shares. |
| `ibus_line_ms` | 500 ms | [The channel line](#the-channel-line). |
| `wifi_pass`, `wifi_idle_s` | `hovernode`, 300 s | [The setup password](#the-setup-password); setup mode's idle time. |
| `bare_test_board` | false | Must stay false on any board with an encoder wired. |

### Settings file

- `/settings.json` on a LittleFS file system in the flash. JSON, schema 2.
- Written at first boot. If the chip has a v1.6 saved set (in NVS), it is imported and the NVS set is left as it is.
- Every save keeps the previous file as `/settings.prev.json`. Unknown keys are kept. Presets are kept under
  `presets`.
- A corrupt file → the node runs on defaults and keeps the bad file as `/settings.bad.json`. A file of a newer schema
  is kept as `/settings.unused.json`. `erase` renames the file to `/settings.erased.json`; nothing is deleted.
- Settings from older v2 builds load as they are; keys that are new get their defaults. `ramp_up` and `ramp_down`
  are converted (see Ramps above).
- Defaults are gain set C in every mode. Other gain sets are presets, or come from Measure this motor.
- A setting that affects motion changes only with the wheel stopped. Six settings (`name`, `machine`, `position`,
  `gainset`, `wifi_pass`, `wifi_idle_s`) change at any time and leave a running drive alone.

## Not built

- **CAN.** GPIO9 and GPIO10 and the board's CAN header are kept for it. No CAN firmware. Today one USB cable reaches
  one node.
- **Lab Wi-Fi (station mode).** The node is only ever its own access point, in setup mode. It never joins a network,
  so a computer must join each node's own network to reach its page, one at a time.
- **A "same frame at speed" lost-radio rule.** Considered and not built. In 364,612 frames from the bench with the
  transmitter on, byte-identical runs lasted up to 2.7 s at full stick (1.7 s while driving at 16 turns/s). A live
  full-stick run is longer than the FS-A8S's 0.5 s repeat after a loss, so such a rule would stop a healthy drive. The
  receiver going silent, then the 200 ms timeout, stays the answer, with its run-on at speed.
- **Position hold.** No holding a still wheel in pot or radio mode; `brake_mode hold` keeps BRAKE on at neutral, but
  the brake does not lock the wheel, so a parked machine on a slope can creep. Serial `pos` and `wig` are bench tests,
  not position control.
- No update over Wi-Fi. No current, temperature or battery voltage measurement. No bus address in any message.

## Building and flashing

Tools we used: arduino-cli (the copy that comes with the Arduino IDE) with the ESP32 Arduino core 3.2.1, esptool,
Python 3. Nothing else is downloaded: cJSON, LittleFS, WiFi, the ESP-IDF web server and DNSServer all come with the
core.

Build (from the folder that holds `firmware/`):

```
arduino-cli compile --fqbn esp32:esp32:esp32s3:USBMode=hwcdc,CDCOnBoot=cdc,PSRAM=enabled,PartitionScheme=min_spiffs --build-path build/node-fw-v2 firmware/node-fw-v2
```

- `min_spiffs` is the core's stock table: NVS 20 KB at 0x9000, two app slots of 1920 KB (0x10000 and 0x1F0000),
  LittleFS 128 KB at 0x3D0000, core dump 64 KB at 0x3F0000. The second app slot is kept for a later update over Wi-Fi.
- Size: v2.12b-t91 is 1,195,002 bytes, 60 % of one slot; 18 compiler warnings, all the same old `-Wvolatile` kind.
- Build `src/page_gz.h` from the page first if you changed `web/page.html` (next section).

Flash with esptool (the S3's native USB enters download mode by itself on our boards; no button needed):

```
esptool.py --chip esp32s3 --port <port> write_flash -z 0x0 node-fw-v2.ino.bootloader.bin 0x8000 node-fw-v2.ino.partitions.bin 0xe000 boot_app0.bin 0x10000 node-fw-v2.ino.bin
```

- `boot_app0.bin` is in the ESP32 core's `tools/partitions/` folder.
- **Only the board you mean on USB.** Unplug every other ESP32 first. We read the chip type and MAC address in the
  same esptool connection and write only on a match.
- **Battery out while flashing.**
- The tested v2.12b-t91 images: `node-fw-v2.ino.bin` SHA-256
  `6134d820e064a3ed58c159186a136fc989625fe7fac053799197229d625ad459` (1,195,152 bytes); the image hash the build
  appends, which the bootloader checks, is `e50842e4a02d816627e476624f462e5537d6ab64204b4ab73c372c009ad7c41d`. A
  build with other tool versions will not match byte for byte.
- First boot on a new flash layout formats the 128 KB LittleFS (a few seconds, and some one-time mount messages).
  It then writes the settings file and imports a v1.6 saved set if there is one. A chip with no password gets
  `hovernode`.
- Flashing over an older v2 build keeps the settings file and its password.
- After flashing a board with an encoder wired: check `cfg show`, keep `bare_test_board` false, and run `meas` at
  duty 0 before any battery is connected.

Going back to v1.6: build `firmware/baseline-v1.6/node-test/` with the same FQBN but without
`,PartitionScheme=min_spiffs` (v1.6 uses the default table), and flash its four files at the same addresses. Our own
v1.6 binaries are not in this repository; `SHA256SUMS-tested-binaries.txt` lists the ones we tested. v2 never writes
v1.6's saved set, so v1.6 boots with whatever set it had.

## The web page build

The page source is [web/page.html](../firmware/node-fw-v2/web/page.html): one file, no outside resources.
[tools/build_page.py](../firmware/node-fw-v2/tools/build_page.py) gzips it into
[src/page_gz.h](../firmware/node-fw-v2/src/page_gz.h), which the firmware serves with `Content-Encoding: gzip`.

```
python firmware/node-fw-v2/tools/build_page.py           (write src/page_gz.h)
python firmware/node-fw-v2/tools/build_page.py --check   (exit 1 if src/page_gz.h is not built from the current page)
```

Python standard library only. The gzip has no timestamp, so the same page always gives the same bytes. The header
carries the page's SHA-256. Both forms refuse a page that calls a browser pop-up (`confirm`, `alert`, `prompt`): a
pop-up stops the page's heartbeat.

## Host tests

[tests/host_tests.cpp](../firmware/node-fw-v2/tests/host_tests.cpp) tests the plain C++ parts on a PC: the settings
table (ranges, words, cross checks, the ramp conversion, the access point name), the i-BUS parser, mixing and
failsafe, pot scaling, the simulated wheel, the drive control (safe start, ramps, reversals, brake, brake to stop),
the speed estimate, the runaway rule, measure this motor, the handover, the status lines and codes. It is one file
with the standard C library only, so any C++ compiler should build it. We have built it only with MSVC 2017, through
[tests/run_host_tests.bat](../firmware/node-fw-v2/tests/run_host_tests.bat).

- No arguments: run the tests, print `host tests: N passed, M failed`, exit 1 on any failure. v2.12b: 1702 passed,
  0 failed.
- `--glossary <file.md>`: write the settings table as markdown (the glossary).
- `--apicfg <file.json>`: write the `/api/cfg` description, for the stand-in node below.

The JSON side of the settings file (cJSON) is tested on the board with `cfg selftest`.

## Page tests

The page is tested in a real browser against [tools/mock_node.py](../firmware/node-fw-v2/tools/mock_node.py), a PC
stand-in for the node's HTTP side on 127.0.0.1. It is not the firmware: its replies are close to the node's, not
exact. No node or Wi-Fi is involved.

1. `host_tests --apicfg apicfg.json` (the settings description).
2. `python firmware/node-fw-v2/tools/mock_node.py apicfg.json 8099` (port 8099 is its default).
3. `python firmware/node-fw-v2/tools/t89_page.py http://127.0.0.1:8099 <out dir>` and the same with `t82_page.py`.

- [tools/t89_page.py](../firmware/node-fw-v2/tools/t89_page.py): the speed unlock mark and limits, Measure / Discard /
  STOP / Save, Factory settings (two presses), the radio channel rows, no pop-ups, nothing off the side. v2.12b:
  27 passed, 0 failed.
- [tools/t82_page.py](../firmware/node-fw-v2/tools/t82_page.py): the favicon, the Save refusal while the wheel moves,
  the layout. v2.12b: 15 passed, 0 failed.
- Both run at 1280 and 400 px wide and save screenshots in `<out dir>`.
- They need **Microsoft Edge** (run headless, in a throw-away profile) and the Python package `websockets`, through
  [tools/page_cdp.py](../firmware/node-fw-v2/tools/page_cdp.py). The Edge path in `page_cdp.py` is the Windows default;
  change `EDGE` for another system. We have run them only on Windows.

## Testing without a motor: simulated wheel and injected inputs

Results from these are marked "simulated wheel" in [test-results.md](test-results.md). See also
[node-interface.md](node-interface.md) section 10, which shows how to use bare boards as wheels for a controller.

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
| `inject ibus good\|corrupt\|failsafe\|stop\|lostmark` | Built-in frame source every 7 ms: good frames, bad checksums, failsafe (throttle 900 µs), no frames, or frames with the lost-link mark. |
| `inject ch <1..14> <800..2200>` | Set one channel of the built-in source (µs). |
| `inject ibus <hex bytes>` | Raw bytes into the parser. |
| `inject off` (or `inject pot off`, `inject sw <name> off`) | Back to the real pins and UART. |

With the built-in frame source, keep one unused channel changing (for example channel 14 between 1000 and 1010 every
0.4 s). Otherwise the frozen-frame rule sees identical frames and stops the wheel after 3 s.

**Encoder self-test** (`enctest [counts]`): the chip drives its own encoder pins with quadrature from a 20 kHz timer,
ramping to 6000 counts/s and back, forward and reverse, until at least `counts` (default 2 000 000) have gone by. At
every stop the hardware and software counts must equal the generated count exactly. The pins go back to inputs at the
end. It runs only with `sim on`, `bare_test_board` true, serial mode and the wheel stopped. **Never set
`bare_test_board` true on a board with sensors wired**: the test drives those pins.

## Source files

| File | What is in it |
|---|---|
| [node-fw-v2.ino](../firmware/node-fw-v2/node-fw-v2.ino) | The v1.6 core: encoder counter, speed output, DIR, BRAKE, loops, safety, serial commands. |
| [v2_cfg.ino](../firmware/node-fw-v2/v2_cfg.ino) | Settings file, `cfg` and `preset` commands, factory settings. |
| [v2_input.ino](../firmware/node-fw-v2/v2_input.ino) | Simulated wheel, pot and radio modes, the handover, the channel line, injected inputs, the page drive and its dead-man. |
| [v2_meas.ino](../firmware/node-fw-v2/v2_meas.ino) | Measure this motor on the node. |
| [v2_wifi.ino](../firmware/node-fw-v2/v2_wifi.ino) | Setup mode, access point, BOOT button, LED, HTTP handlers, `enctest`. |
| [src/cfgschema.h](../firmware/node-fw-v2/src/cfgschema.h) | The settings table: every key's label, unit, group, default, range and explanation. |
| [src/drivectl.h](../firmware/node-fw-v2/src/drivectl.h) | Safe start, ramps, reversal, brake and brake to stop. |
| [src/loopguard.h](../firmware/node-fw-v2/src/loopguard.h) | The speed loop's runaway rule. |
| [src/speedest.h](../firmware/node-fw-v2/src/speedest.h) | The speed estimate from encoder edge times. |
| [src/motormeas.h](../firmware/node-fw-v2/src/motormeas.h) | Measure this motor: the routine and the proposed gains. |
| [src/nodeiface.h](../firmware/node-fw-v2/src/nodeiface.h) | The interface parts: watchdog feed rule, fault and stop codes, `id`, the `R` tail, the channel line, the handover. |
| [src/ibus.h](../firmware/node-fw-v2/src/ibus.h) | i-BUS frame parser and channel helpers. |
| [src/potin.h](../firmware/node-fw-v2/src/potin.h) | Pot scaling and smoothing. |
| [src/simwheel.h](../firmware/node-fw-v2/src/simwheel.h) | The simulated wheel. |
| [src/webshim.h](../firmware/node-fw-v2/src/webshim.h) | Small wrapper around the ESP-IDF HTTP server; requests are answered in the main loop. |
| [src/lpprof.h](../firmware/node-fw-v2/src/lpprof.h) | Main loop profiling for `lpdiag`. |
| [src/page_gz.h](../firmware/node-fw-v2/src/page_gz.h) | The page, gzipped. Generated: do not edit. |
| [web/page.html](../firmware/node-fw-v2/web/page.html) | The setup page source. |

Libraries, all shipped with the ESP32 Arduino core 3.2.1: cJSON 1.7.18 (MIT), LittleFS (littlefs BSD-3-Clause; core
wrapper LGPL-2.1+), WiFi and DNSServer (core, LGPL-2.1+), ESP-IDF `esp_http_server` (Apache-2.0).
