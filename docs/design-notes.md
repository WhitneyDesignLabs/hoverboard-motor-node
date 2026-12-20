# Design notes

Why the node is built the way it is, what we tried first, and what we decided not to do (yet). Dates are when the
result or decision was recorded.

For the parts see [bom.md](bom.md); for the connections [wiring.md](wiring.md); for the steps
[build-guide.md](build-guide.md).

## The aim

One module per hoverboard hub motor: power and a control signal in, and the wheel holds its own speed and position.
All the low-level control lives at the wheel. Each node is a RioRand ZS-X11H controller (about $17 to $18) plus an
ESP32. The original hoverboard mainboards are not used. The target was $25 to $30 per motor; we are at about $37 to
$43 (see [bom.md](bom.md#rough-cost-us-december-2026)).

What held such projects back for us was not knowing the wheel's position. Hence the encoder.

## Why our own encoder, and not the motor's hall sensors

The motor has three hall sensors. From the pole count we expect about 90 steps per turn: about 4° or 6 mm at the
tire. We did not measure this on our motor. The controller needs those hall signals to run the motor, so they stay
wired to the controller only. Nothing is spliced, and the ESP32 needs no pins or level shifting for them.

Our encoder gives 328 counts per turn: about 1.1° or 1.66 mm at the tire.

## Why a drum and not a flat disk (2026-11-29)

We drew both. A flat disk would stick out from the motor's side cover, need the sensor boards standing on edge, and
sit about 14 mm off the cover, right where the mount's inner ear wants to be. A drum is a short slotted skirt held by
the motor's own cover screws; the sensors lie flat and straddle the skirt. The reason that decided it: a disk sticking
out is easier to crush. The drum is tucked in and more robust.

## The drum story: from a vinyl comb to black PETG

The sensors are cheap slotted optical modules (infrared beam across a 6 mm gap). Each gives one on/off channel. Two
of them, a fraction of a slot apart, give direction and four counts per slot.

**Things the beam passes through (2026-11-29).** With the sensor's own stock disk (20 slots of 1.5 mm, 3 mm pitch,
black and opaque) it counted every edge, 330 edges a second, no glitches. But the beam went straight through thin
cardstock, translucent PETG and a plastic pen cap. Metal and the black stock disk blocked it. So the drum had to be
made of something proven to block infrared. Black is not proof by itself.

**Vinyl comb on a clear drum (2026-11-29).** We only had translucent PETG. Black self-adhesive vinyl (0.11 mm) did
block the beam, so we cut combs on a vinyl cutter and stuck one in a shallow pocket on a translucent PETG drum. In the
open air a comb blinked the sensor tooth by tooth. On the drum it failed: the beam now had to pass through the
printed wall too, and that wall scatters light like frosted glass (layer lines and seams). In one turn sensor B saw
about 60 % of the teeth and sensor A about 36 %. The two-channel count could not decode at all. Our conclusion: stop
passing the beam through plastic and print a drum with real openings in an opaque material.

![Drum v2: one printed part with real slots](../media/drum-v2.png)

**Brown PLA+ (2026-11-30).** The only other filament on hand was an old brown PLA+. Drum v2 had 82 real windows in a
1.5 mm wall. Result: the beam went through the 1.5 mm brown bars as well as the slots; no blinking. The drum's 2 mm
spokes did block it. So brown PLA+ blocks somewhere between 1.5 and 2 mm. Painted flat black, the same drum worked.
Painting was a bench test only: on a machine, wear would bring counting errors on slowly and where nobody sees them.
A 3 mm brown wall also blocked the beam unpainted. But a wall that works by dimming has little margin: it would
drift with sunlight, dust and the spread between sensors. And PLA softens at about 55 to 60 °C, too low for a part on
a motor. Black PETG was ordered.

**The count still lost slots (2026-11-30).** With the painted drum, and the 3 mm brown drum, each sensor saw every
bar, but the two-channel count lost about 25 % and 50 % of the slots, at the same places every turn. The cause was the
spacing of the two sensors against how wide the sensors "see" a bar (see the counting window below). We moved the
sensors to a better spacing and later made the bars wider than the slots.

**No filing (2026-12-01).** With the drum ring at 40.3 mm radius, each sensor's plastic flange overlapped the edge of
the mount's ear by about 1.5 mm and would have needed filing. Our rule: no bought part is modified beyond bending its
pins, so a failed sensor is a bolt-on swap. The drum ring moved out to 42.3 mm instead, and the sensors with it.

**Speed limit of 50/50 bars (2026-12-01).** Hub v3 (ring at 42.3 mm, bars and slots equal, painted brown PLA+)
counted exactly by hand and under power up to 1.85 turns/s (1.0 m/s). Above that it lost slots: 1.2 % at
2.5 turns/s, 18 % at 6.3 turns/s. The sensor's dark pulse gets shorter with speed. Each channel on its own still saw
every bar at 6.3 turns/s.

**Hub v3b in black PETG (2026-12-05 and 2026-12-07).** Bars 68 % of the pitch, no paint. Black PETG blocked the
beam. The count was exact at every speed up to 6.35 turns/s on a 36 V class pack with a 3.3 V speed signal (about 301 turns, off by less than one
slot), and on a 53 V pack up to 14.88 turns/s (4882 counts a second). This is the drum we use. All of this was with
no load on the wheel.

## Slot pitch and counts per turn

| | Hub v3b |
|---|---|
| Slots | 82 |
| Ring (middle of the 1.5 mm wall) | radius 42.3 mm, 265.8 mm round |
| Pitch | 3.24 mm |
| Bar / slot | 2.20 mm / 1.04 mm (bar = 68 % of the pitch) |
| Window height | from 3.0 mm above the motor cover to a solid rim; skirt top 10.5 mm above the cover |
| Counts per turn (`cpr`) | 4 x 82 = **328** (every edge of both channels) |
| Per count | 1.10° of wheel turn; 1.66 mm at a 545 mm tire |

**Why 82 slots.** The first bench holder held the sensors 29.7° apart. With 82 slots that put them 0.235 of a pitch
apart, close to the quarter pitch that two channels want. With 84 slots it would have been 0.07 of a pitch, too close
to decode well. The slot size, about 1.5 mm, also matched the stock disk the sensor was known to read. 82 stayed when
the later holders were drawn.

**The counting window.** Say each sensor reads a bar as dark for a share dA or dB of a pitch, and the two sensors sit
`off` pitches out of step. The count is right only while |dA - dB| / 2 < `off` < (dA + dB) / 2. Our sensors read a bar
about 0.45 to 0.7 mm narrower than it is. With equal bars and slots the dark shares came out near 0.28 to 0.36, so a
quarter pitch (0.25) left almost no margin on the upper side.

**Our choices.**
- The sensors sit 3.81 pitches apart (16.7°), which is 0.19 of a pitch out of step, not 0.25. Sitting close together
  also halves how much a wobbling drum shifts one sensor against the other.
- The bars are 68 % of the pitch, so a bar reads near half dark. On hub v3b we measured dark shares of 0.42 to 0.54.
  At full speed (dA + dB) / 2 was 0.465: 0.27 of a pitch of margin above our 0.19.

## Why the speed goes in at 0 to 5 V through a buffer chip

The RioRand ZS-X11H takes its speed command on its "0-5V" screw terminal. (It also has a P pad that takes PWM once a
J1 link is soldered. We do not solder on bought boards, and we did not prove that 3.3 V is enough there.)

- **The ESP32-S3 has no analog output**, so the speed is a 20 kHz PWM signal. The controller filters it.
- **Straight from a 3.3 V pin it works, but only to two thirds of the range:** 6.3 turns/s on a 36 V class pack, where
  the controller can do more.
- **So a buffer chip lifts it to 5 V.** The SN74AHCT125N runs from the controller's own 5 V and takes the ESP32's
  3.3 V as a valid high. Through it, top speed went to 10.67 turns/s on 38 V and 14.88 turns/s on 53 V (no load).
- **It is non-inverting, and its inputs have pull-down resistors.** An ESP32 that is unplugged, in reset or being
  flashed gives speed zero, brake off. We ruled out a single-transistor stage (it inverts: a resetting ESP32 would mean
  full speed) and the common two-way level-shifter boards (their pull-ups make the line idle high).
- **The same chip drives DIR and BRAKE** to a full 0 or 5 V. The controller pulls DIR up to 5 V by itself, so a plain
  3.3 V pin could not pull it high cleanly.
- **The PWM is driven hard low at duty 0.** Left undriven, the input crawls the wheel even with the controller's
  trimpot turned down.
- **The controller's input sets something like motor voltage, not speed.** The same duty ran about 13 % faster on a
  fuller pack. So the node closes the speed loop itself with the encoder.
- **Because the signal is now 0 to 5 V, every duty setting is about 1.5 times stronger than on 3.3 V.** The default
  cap is 13 % (0.66 V), and the gains were scaled down to match.

The brake input is active high and wins over the speed input: with the brake on, 5 % duty did not move the wheel. It
stopped the wheel in about 0.2 s or less from every speed we tried (up to about 6.4 turns/s). We hold it off by default (resistor
R3), which is what we tested. Holding it on by default would stop a lost ground from driving the wheel, but it would
also stop anyone pushing the machine by hand while the node is off. The board keeps the choice (R5).

## Safety choices in the firmware, and why

- **The speed pin is driven low first thing at boot, and the PWM hardware is reset.** On 2026-12-05 a software restart
  left 50 % PWM running in the chip's PWM hardware while the firmware reported duty 0. The wheel ran for 41 s until
  the battery plug was pulled. Since then the firmware resets that hardware at every boot and reads the pin back at
  duty 0 after every stop and once a second.
- **A 1 s command watchdog, a duty cap of 13 % at every start, a ramp of 10 % per second, and a stall guard** (power
  applied but the wheel not turning: stop).
- **What software cannot catch:** a hung processor keeps its PWM running until the chip's own watchdog fires (up to
  about 5.5 s). A fail-safe that does not depend on the processor is still to be designed. The board's link LK1 is
  kept so one can take over the speed channel later.

## Why the Wi-Fi is access-point only

The node has a settings page, served by the node itself over its own Wi-Fi network. It never joins another network.
The reasons, as we set them:

- **No network passwords on the node.** A node never holds the name or password of anyone's home or shop network.
- **Nothing from the internet.** The page is one self-contained file in the firmware. It works in a shop or a field
  with no internet, and loads no outside scripts or fonts.
- **Setup is a deliberate act.** Setup mode is off at every boot. It starts only with the wheel stopped, by holding the
  BOOT button about 3 s or by a USB command, and it switches itself off after 5 minutes without page activity.
- **A known default password, and setup as a deliberate act.** WPA2. Until v2.10 each node made a random password
  on its first boot, shown only on the USB serial line; that made a node hard to set up without a PC. From v2.11 the
  default is `hovernode` (public): setup mode needs a hand on the BOOT button (or a USB command), switches itself
  off after 5 minutes without page activity, and ignores the radio while it is on. Change it on the page if that is
  not enough for you; holding BOOT 10 s puts the default back. The settings file the page lets you download leaves
  the password out. See [firmware.md](firmware.md).

The radio runs at 8.5 dBm instead of the usual 20 dBm: at full power our PC could not hear the board while the motor
pins were at their idle levels. The cause is unknown. A browser near the node is the intended user; the range has not
been measured. Driving from the page (with a 500 ms dead-man) is a bench feature, used on the real wheel only for
`measure this motor`. Machine control is a separate job (see CAN below). Update over Wi-Fi is not in the firmware; the flash layout
keeps a second app slot for it.

## Roads not taken

**Flat encoder disk.** See above: easier to crush, and it fights the mount for space.

**Other ways to make the slots (2026-11-29).** A slotted stainless hose-clamp band in a groove on the drum: dropped,
because sourcing and fitting it was more work. Paint over clear plastic: ruled out, because wear brings errors slowly
and invisibly. A thicker brown wall: works by dimming the beam, so too little margin (see the drum story).

**Current sensing: parked (2026-12-05).** We have no measurement of motor current. Ideas: a Hall-effect current module
in the battery lead, or an INA228 on I2C (rated to 85 V; the INA219 and INA226 stop at 26 and 36 V, too low for these
packs). Battery current is not motor current: at low speed the phase current is several times higher. The board keeps
an I2C header (JX) and a free analog pin for it. Until it exists we have no torque, current or heat rating, and the
firmware limits a direct reversal to below 1 turn/s because it cannot judge a harder one.

**The disc-brake fork (2026-12-02 onward).** We explored, separately from the main design, whether a bicycle-style
disc and a cheap scooter caliper could be added for rider machines, keeping the encoder drum. On paper a 140 mm
six-bolt rotor and a scooter caliper fit, but at a cost: the grip on the axle shrinks from 42 mm of stance to about 22
to 25 mm, one clamp screw instead of two, 22 mm more width, only 16.7 mm under the rotor's edge, and a new rotor
adaptor part. The caliper sizes were taken from shop pictures, not measured. A one-piece printed mock-up failed on the
printer. Brakes are decided per wheel, and the plain brakeless node comes first. An idea logged but not drawn: one
steel drum with a band brake round the outside and the encoder skirt inside it, which would win back the stance and
shield the sensors from light, but brings heat next to a PETG ring.

**Perfboard: paused (2026-12-06).** The first node board was laid out on stock perfboard and one was started. Hand
wiring it was too slow. We proved the circuit on a solderless breadboard instead and then had a PCB made, generated
from a netlist in a text file and checked with our own scripts against the fabrication files.

**Aluminium mount: parked (2026-11-30).** A 3.2 mm aluminium sheet was on hand. Not for this part: it cannot be welded
to a steel frame, welding softens it right where the axle clamps, our aluminium welding is not ready, and cutting
aluminium over a plasma table's water bed gives off hydrogen. Kept for later: an aluminium version for light robots,
cut on a CNC router instead of plasma. So the flat parts are kept routable: inside corners have reliefs a small
router bit can make, and thickness and clearances are parameters.

**CAN: on the next board.** The first plan was four wires to each wheel: power, ground, CAN high, CAN low. We moved CAN
to the last layer, after the wheel itself works. The v1D and v1E boards keep a 4-pin header for a CAN transceiver
board on GPIO9 and GPIO10, and every pin is on the breakout rows, so nothing is lost. The small transceiver boards we
have carry a fixed 120 Ω terminating resistor, which would have to come off every node but the two at the ends of the
bus. The next board is to carry the transceiver itself. No CAN firmware exists yet. For a first remote-controlled
machine, a FlySky receiver's iBUS output fed to every node is the simpler route, and the firmware has an iBUS mode
for that, now driven on the real wheel with an FS-A8S receiver ([radio.md](radio.md)).

**Smaller decisions, with the reason.**
- An earlier bent steel bracket became five flat plasma-cut parts, tab and slot, welded: no bending, every
  part self-locating, and no part fits in the wrong place. The frame sits on top and the clamp screws come in from the
  side, so they stay reachable and nothing hangs low (66 mm under the steel on a 172 mm tire).
- Four M6 mounting slots instead of two M8: they suit common T-slot extrusions as well as welding to square tube.
- The 5 V regulator stays a separate buck module. A 3-pin switching regulator on the board (9 to 72 V in, about $18,
  December 2026) was looked at and dropped as too complicated for this board.
- No copper ground fill on the PCB: our check of the fabrication files showed every net shorted when the tool added
  one. Cause not found (tool fault or a fault in our check). Ground runs in 0.6 mm tracks.
- A balancing machine is not a target for this node. The controller does nothing below about 1 to 3 % duty and locks
  itself off after 2 to 8 s stalled at low duty. A balancing machine would get a different, torque-controlled
  controller and keep our encoder.

## Still open

- The light shield: printed, not fitted, not tested. The bare sensors fail under a bright torch.
- The node board itself: boards made, none soldered yet. The buck, the board stack and an enclosure.
- Firmware v2 has turned one real motor on the bench (USB, setup page and radio). Pot mode and its switches have
  not met real hardware. Nothing has run on a soldered node board or on a moving machine.
- No current, torque or heat figures; the 50 kg (110 lb) per wheel figure is a planning number, not a test.
- The reversal overshoot (about 50 to 60 % with our gains).
- A hardware fail-safe for the speed line.
- Everything fits one motor. A second motor model has not been tried.
