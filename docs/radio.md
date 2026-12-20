# Radio: FlySky transmitter and FS-A8S receiver

How to drive a node, or a machine of nodes, from a hobby radio: which receiver to use, how to wire and bind it,
which transmitter switches to set up, and what happens when the transmitter dies.

The node reads a FlySky receiver's **i-BUS** output in iBUS mode (`mode ibus`). One receiver serves a whole
machine. Firmware: v2.12b-t91. The settings are described in [firmware.md](firmware.md); pins and connectors in
[wiring.md](wiring.md).

**What is proven and what is not.** Everything below was measured on one bench node: the breadboard node (board 2)
with its real hub motor, wheel off the ground, an FS-i6X transmitter and an FS-A8S receiver (2026-12-19 and
2026-12-20; the FS-iA6B figures are from 2026-12-15 to 2026-12-17). Not yet done by us: a receiver on a soldered node board, one receiver feeding several nodes, a machine
on the ground, range loss by walking away, a transmitter with a dying battery, and a long drive to rule out rare
false stops.

## Which receiver

**Use the FlySky FS-A8S** (ours is marked V2). When the transmitter dies it repeats its last frame for 0.5 s and
then sends nothing. The node sees the silence and stops the wheel, about 0.7 s after the transmitter went off.
It needs no failsafe setting in the transmitter and no extra setting on the node.

**Do not use the FlySky FS-iA6B.** With its transmitter switched off it goes on sending its last frame **for
ever**: the same throttle, the same enable, byte for byte. We saw it for hours. It puts no "link lost" mark in its
frames, and the failsafe we set in the transmitter never reached its i-BUS output. A node on an FS-iA6B cannot tell
a dead transmitter from a hand holding the stick still. The firmware has a backstop for it (below), but it is
slow, and **in brain mode it does not work at all**: see [Handing the wheels to a PC](#handing-the-wheels-to-a-pc).

| | FS-A8S | FS-iA6B |
|---|---|---|
| Transmitter switched off | last frame repeated 0.50 s, then silence | last frame repeated for ever |
| Node: transmitter off to duty 0, driving | about 0.7 s | 3.0 s (frozen-frame backstop), and only while the stick asks for motion |
| Node: transmitter off, armed with the stick at centre | stop recorded (`rx=lost`) | nothing recorded (`rx=same`) |
| Safe for brain mode | yes | **no** |
| Frames | 142.9 per second (one every 7.0 ms) | 129.4 per second |
| Channel 14 | signal strength (1000 = none, 2000 = full) | fixed at 1500 |

The transmitter we used is a FlySky **FS-i6X**. Other FlySky transmitters may work; we have not tried any.

## Wiring the receiver to a node

The FS-A8S came with a lead of four wires. On ours:

| Wire | Receiver pin | Goes to | Notes |
|---|---|---|---|
| White | i-BUS / S.BUS | node **JS pin 1** (GPIO13) | The signal. Ours measured 3.3 V. **Measure yours before it touches the ESP32**: GPIO13 takes 3.3 V at most. |
| Red | VCC | node **JS pin 2** (+5 V) | Maker's sheet: 4.0 to 8.4 V. |
| Black | GND | node **JS pin 3** (GND) | |
| Yellow | PPM | nothing | Not used. Insulate its end. |

White, red and black end in one 3-way Dupont plug in servo order (signal, +, ground). JS has the same order, pin 1
(GPIO13) at the end nearest the USB edge, so the plug goes on with white on pin 1. **Not yet tried on a soldered
board:** on the breadboard node the white wire went straight to GPIO13 (no resistor) and red and black to the
breadboard's 5 V and ground.

- The firmware reads GPIO13 as a serial port: 115200 baud, 8N1, receive only, internal pull-up.
- **JS pin 2 gets its 5 V from JP, the buck's input, only.** With the node on USB alone, JS pin 2 is dead and the
  receiver gets no power. On the bench, feed the receiver from another 5 V point, for example BR pin 1 (the ESP32's
  5 V, which USB feeds). We have not tried that on a board.
- Keep the antenna at least 1 cm from metal and away from the motor, the controller and the buck (maker's sheet).
  On a steel frame that means up and outside, not inside the frame.

### One receiver for several nodes

A machine has one receiver. Its signal goes to every node's GPIO13. **We have not built this harness yet.** The
rules for when we do:

1. **The receiver's 5 V comes from one node only.** Never join the JS pin 2 of two or more nodes: that ties their
   buck converters together.
2. The white signal wire branches to JS pin 1 on every node. We plan a small series resistor in each branch, so
   that a node with no power cannot pull the signal down for the others. The value is not tested yet.
3. Grounds: every node's ground must be joined through the battery wiring, not through the signal harness. With two
   packs on one machine, bond their negatives (see [wiring.md](wiring.md#two-packs-on-one-machine)).

## Binding

The FS-A8S is a one-way receiver: it never talks back to the transmitter. That makes binding look unfinished when
it has worked.

1. Transmitter off. Receiver unpowered.
2. Hold the receiver's bind button and power it up (plug in the node). Let go. Its light flashes fast: bind mode.
3. Start binding on the transmitter. The FS-i6X shows "RX binding".
4. The receiver's light changes to a **slower flash. That is success.** The transmitter goes on showing
   "RX binding" for ever, because it never hears back. Do not wait for it.
5. Switch the transmitter off. Put every switch up (see the switch warning below). Switch it on normally.
6. The receiver's light goes **solid**. It is bound.
7. Check on the node: the setup page's inputs panel, or `input` over USB, should show frames arriving and the
   channels moving with the sticks.

Ours came up sending i-BUS with nothing to set. After its power was pulled and put back, it came back by itself,
still bound and still sending i-BUS.

## Setting up the transmitter switches

The node uses the right stick and three switches. Which physical switch feeds which channel is set in the
transmitter. On our FS-i6X the switches already came out on the channels below, with nothing changed; check yours.

| Control on the FS-i6X | Channel | Values (µs) | Node setting | Its default | Use |
|---|---|---|---|---|---|
| Right stick, up and down | 2 | down 1000, centre 1500, up 2000 | `ibus_thr` | 2 | Throttle |
| Right stick, left and right | 1 | left 1000, centre 1500, right about 2000 | `ibus_steer` | 1 | Steering |
| Switch A, left outer, 2 positions | 5 | **up 1000 = off, down 2000 = on** | `ibus_enable` | 5 | Enable. Nothing moves with it up. |
| Switch C, 3 positions, right of the knobs | 7 | up 1000, middle 1500, down 2000 | `ibus_range` | **0 (none): set it to 7** | Speed range: up = low |
| Switch B, left inner, 2 positions | 6 | up 1000 = radio, down 2000 = PC | `ibus_auto` | **0 (none): set it to 6 only if a PC will drive** | Radio-to-PC handover |
| Left stick, right outer switch, the two knobs | 3, 4, 8, 9, 10 | | | | Not used by the node. A PC can read them from the channel line. |
| (receiver) | 14 | 1000 to 2000 | | | FS-A8S signal strength, for display only |

What a builder must do:

1. Bind the receiver (above).
2. On the transmitter, make sure switches A, B and C come out on channels 5, 6 and 7. Move one switch at a time and
   watch the node's inputs panel or `input`. If a switch does not show on its channel, assign it in the
   transmitter's auxiliary-channel menu (see the transmitter's manual).
3. On each node, from the setup page or over USB: `mode ibus`; `ibus_range 7`; `ibus_auto 6` if a PC will drive;
   `side` (left or right); `fwd_dir` (checked with the wheel off the ground). Save.
4. Check with the wheel off the ground: enable off, nothing moves; enable on with the stick at centre, the node
   arms; each range position gives the speed you expect.

**Up is off on switch A.** Down is enabled. This is easy to get backwards.

**The switch warning.** Our FS-i6X will not start sending until every switch is up and the left stick (which has
no spring) is at the bottom. Until then it shows a warning and sends **no frames at all**. Leave this warning
switched on: it means every transmitter start begins with the enable off, the radio in charge and the range low.

**Speed ranges.** Switch C picks a share of the top speed (`speed_max`): low `range_lo` (default 0.33), middle
`range_mid` (default 0.66), down = full. The node reads below 1250 µs as low, 1250 to 1750 µs as middle and above
1750 µs as full, so a 2-position switch gives low and full. A change while moving goes through the normal ramps.
With no range channel set, the stick always gives the full top speed.

A brake switch is also possible (`ibus_brake`, default 0 = none). We have not used one.

## Driving

- **Safe start.** Nothing moves until the stick has been seen at centre with a good link and the enable on. The
  node prints `armed: throttle at neutral`. The same rule applies after every stop, after the enable is switched
  back on, after the transmitter comes back, and after a handover. A stick held forward while the transmitter
  starts does nothing.
- **Enable off** stops the wheel: duty 0 within 2 ms of the first frame with the switch up. The wheel was still
  0.84 to 0.91 s later from 1 turn/s, and after about 2.5 turns from 16 turns/s.
- **Steering.** Each node mixes its own share: left side = throttle + gain x steering, right side = throttle - gain
  x steering (`ibus_steer_gain`, default 0.5). Set `side` on each node.
- **Setup Wi-Fi turns the radio off.** While a node's setup mode is on, its radio input counts as invalid and the
  wheel will not run ("Wi-Fi setup mode on"). End setup mode to drive.
- A locked node (speed unlock off, the default) tops out near 1 turn/s on the radio: the duty cap comes back at
  13 % at every start. See [firmware.md](firmware.md) for the speed unlock.

## When the transmitter dies: measured

The FS-A8S repeats its last frame for 0.50 s after the transmitter goes off, then sends nothing. The node's rule
is "no good frame for 200 ms (`ibus_timeout_ms`) = signal lost": duty 0, brake, `rx=lost`, stop code 10.

| Case (FS-A8S; the transmitter's own failsafe plays no part) | Result |
|---|---|
| Transmitter off to last frame | 0.50 s (0.497 s timed) |
| Last frame to duty 0 | 203 to 204 ms, every time |
| Transmitter off to duty 0, real wheel, pack in, 0.25 to 1.05 turns/s (3 runs) | 721 to 742 ms; wheel still 757 to 865 ms after that |
| Same, speed unlocked, 16 turns/s (1 run) | 707 ms to duty 0, then 2.5 turns to still. About 14 turns in all, **about 7 m at the tyre**, free wheel off the ground |
| Armed, stick at centre, transmitter off (2 runs on the real wheel) | stop recorded, wheel did not move |
| Transmitter back on, stick held forward | no motion until the stick came back to centre |
| Receiver's power pulled, then restored | came back by itself, bound, still i-BUS |
| Frame errors | 0 bad checksums in about 182,000 frames; 13 frames dropped where the receiver paused mid-frame (never two in a row, no effect on driving) |
| Channel 14 before a loss | no warning: still 2000 in the last frame. It reads 1000 for the first 2 s after every link start |
| False stops in ordinary driving | none in about 3 minutes of logged driving. Rare false stops are not ruled out. A false stop stops the wheel, so it is a nuisance, not a danger |

**Run-on at speed.** Most of the 0.7 s is the receiver's own 0.5 s hold, which the node cannot shorten. A node
cannot use "frames unchanged" as a faster rule: a stick held at full travel gave byte-identical frames for up to
2.7 s with the transmitter on. So at 16 turns/s a dead transmitter means about 7 m on a free wheel, and a loaded
machine will roll further. Keep the top speed low until a machine has been driven by hand at each speed.

The last frame before the silence carries the transmitter's power-down readings: the analogue channels shift by
about 1 %. The node drives on that frame for the 0.7 s.

## The node's radio-link settings

These are the defaults. We recommend leaving them as they are with an FS-A8S.

| Setting | Default | What it does |
|---|---|---|
| `ibus_timeout_ms` | 200 ms | No good frame this long = signal lost. The FS-A8S's real stop. |
| `ibus_bad_run` | 5 | This many bad checksums in a row = signal lost. |
| `ibus_frozen_ms` | 3000 ms | Frames byte-identical this long while the stick asks for motion = signal lost (the FS-iA6B backstop). Stays as a backstop for a receiver that hangs while still sending. |
| `ibus_flag_lost` | yes | A channel word with any of its top four bits set = signal lost. Some FlySky receivers mark a lost link that way. Our FS-A8S never set them (0 in about 182,000 frames), so leaving this on costs nothing. |
| `ibus_fs_lo`, `ibus_fs_hi` | 950, 2050 µs | A channel in use outside this band = failsafe values or rubbish: stop. |
| `ibus_sw_on_us` | 1700 µs | A switch channel counts as on above this. |
| `ibus_dead_us` | 20 µs | Stick movement either side of 1500 µs that still counts as centre. |
| `ibus_line_ms` | 500 ms | How often the channel line is sent (below). 0 = off. |

A 2-position switch passes through 1500 µs for one frame on its way from down to up. With `ibus_sw_on_us` at 1700
that frame reads as off, the same as where the switch is going, so it does no harm.

## Handing the wheels to a PC

With `ibus_auto` set (6 on our transmitter) and switch B down, a node in iBUS mode takes its speed from USB `v`
commands instead of the sticks. This is "brain mode": a PC or a Raspberry Pi drives, the person with the
transmitter keeps the authority.

- The radio still rules: enable off stops the wheel, a lost link stops it, the brake channel brakes.
- **The speed-range switch limits the PC too.** A `v` above what switch C's position allows is held to it.
- `v` must come again within 1 s, or the wheel stops.
- Every flip of switch B is a safe start: after it the wheel waits for a fresh `v` (PC) or the stick at centre
  (radio).
- **Brain mode needs the FS-A8S, or another receiver that goes silent or marks the link lost.** While the PC drives,
  the frozen-frame backstop has no stick to watch. With an FS-iA6B and its transmitter dead, nothing on the node
  would stop the wheel except the PC's own 1 s watchdog. **Never use the FS-iA6B for brain mode.**

The full rules, for anyone writing the PC side, are in the node interface document ([node-interface.md](node-interface.md)).

## The channel line

In iBUS mode each node sends every 500 ms a line with all 14 channel values and the link state:

```
C ms=41200 rx=ok ch=1500,1500,1000,1500,2000,1000,1500,1500,1500,1500,1500,1500,1500,1532
```

So a PC on the nodes' USB can see every switch and knob, including the ones the node does not use, without a wire
of its own to the receiver.
