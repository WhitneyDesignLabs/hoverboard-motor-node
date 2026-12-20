// cfgschema.h -- node-fw-v2 settings: the key table, defaults, and the checks every way in uses (serial `cfg set`,
// the settings file, `cfg import`, the web page). Plain C++, no Arduino: compiled and tested on the PC too
// (tests/host_tests.cpp). Task 58; descriptions Task 59.
//
// Every setting is one flat key. The table says its type, range (or the allowed words), whether it affects motion
// (then it may change only with duty 0 and the wheel still), and whether it is secret (masked by `cfg show`).
#pragma once
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>

static const int CFG_SCHEMA = 2;   // 1 = v1.6's NVS set as JSON {"schema":1,"set":{...}}; 2 = flat keys (this firmware)

// Task 89 (v2.11): the speed unlock. With `unlock` false (the default, and after factory settings) every speed setting
// and the serial `v` stop at SPEED_LOCKED_MAX and the cap comes back at 13 % or less at every boot, exactly as before.
// With it true they may go up to SPEED_CEIL and the saved cap is restored at boot (up to 100 %). SPEED_CEIL: the
// fastest wheel we have measured is motor A at 14.88 turns/s (53.3 V, 100 % duty, Task 56); motor B's line is 1.68
// times as steep (Task 71), which puts it near 25 turns/s on the same pack (an estimate, not measured). 30 leaves room
// above that, so the ceiling never stops a motor reaching its own top speed, and still refuses a typing slip such as
// 100 or 300.
static const float SPEED_LOCKED_MAX = 3.0f, SPEED_CEIL = 30.0f;
// Task 89: the setup password of a fresh chip and after factory settings or BOOT held 10 s. Public (docs, Git); a
// password someone has changed is a secret and is masked everywhere, as before.
static const char *const WIFI_PASS_DEFAULT = "hovernode";

struct NodeCfg {
  // identity
  char name[25];        // node name
  char machine[17];     // machine name, e.g. "tank"
  char position[17];    // position on the machine, free text, e.g. "LF" or "left front"
  int32_t side;         // 0 left, 1 right
  int32_t fwd_dir;      // which DIR drives the machine forward on this node: 0 F, 1 R (mirrored hubs differ)
  int32_t mode;         // 0 serial, 1 pot, 2 ibus
  // limits and behaviour (pot / ibus modes)
  float cap;            // duty cap, %
  float speed_max;      // full throttle, turns/s
  float ramp_up_s, ramp_down_s;   // Task 91: seconds from stop to speed_max, from speed_max to stop (were ramp_up,
                                  // ramp_down in turns/s per s; a file or import with those is converted, see below)
  int32_t reverse;      // 0 ramp (through zero), 1 brake (then reverse), 2 immediate
  float immediate_max;  // immediate reversal only below this wheel speed, turns/s (max 1: no current measurement)
  float drive_max;      // Task 59: driving from the page, full slider = this, turns/s (never above speed_max)
  int32_t brake_mode;   // 0 coast, 1 stop (brake at standstill for brake_hold_ms), 2 hold (brake while neutral)
  float brake_hold_ms;  // stop mode: brake held this long at standstill
  float brake_max_ms;   // brake-then-reverse: longest wait for a standstill before reporting
  int32_t brake_release;   // Task 74: after a deliberate brake input (page BRAKE, iBUS brake, pot brake button): 0 resume, 1 neutral
  float brake_stop_above;  // Task 91 (v2.12a): full BRAKE on a stop or reversal while the wheel is faster than this, turns/s; 0 = off
  // control (v1.6 names and ranges)
  char gainset[17];     // name of the preset last loaded (information)
  float cpr, kp, ki, kv, d0, kpp, vmax, slew, ilim, kb, kbe, lgp, lgd, lgw;
  int32_t pdz;
  // pot mode
  float pot_min, pot_max;     // raw ADC counts (0..4095) for 0 % and 100 %
  float pot_dead;             // dead zone at the bottom, % of travel
  float pot_filter_ms;        // first-order filter time constant
  int32_t sw_rev, sw_enable, sw_brake;   // use the reverse switch / require the enable switch / use the brake input
  // ibus mode (channels 1..14, 0 = not used)
  int32_t ibus_thr, ibus_steer, ibus_brake, ibus_enable;
  int32_t ibus_range;         // Task 61: speed-range switch channel (0 = none)
  float range_lo, range_mid;  // Task 61: share of top speed in the switch's low and middle positions (high = 1)
  float ibus_steer_gain, ibus_dead_us, ibus_timeout_ms, ibus_bad_run, ibus_fs_lo, ibus_fs_hi, ibus_sw_on_us;
  float ibus_frozen_ms;   // Task 77
  int32_t ibus_flag_lost; // Task 79: a channel word with any of its top four bits set = signal lost (flagged)
  int32_t ibus_auto;      // Task 89: handover switch channel: on = USB `v` commands drive (0 = none)
  float ibus_line_ms;     // Task 89: the channel line (C) every this many ms in radio mode (0 = off)
  int32_t unlock;         // Task 89: speed unlock (false = the 13 % boot cap and the 3 turns/s limit, as before)
  // wifi setup mode
  char wifi_pass[64];
  float wifi_idle_s;
  int32_t bare_test_board;    // 1 only on a board with nothing wired (allows enctest)
};

enum CfgType { CT_FLOAT, CT_INT, CT_BOOL, CT_ENUM, CT_STR };
// CF_MOTION: changes only with duty 0 and the wheel still. CF_SECRET: masked by cfg show and the page.
// CF_RIG (Task 59): the explanation says "test rig only"; the page marks it.
// CF_NODRIVE (Task 82): cannot change how the wheel is driven or stopped, so a cfg set of it leaves a running pot,
// radio or page drive alone. Every other setting is in the drive class: in pot and radio modes a change puts the
// drive back into safe start (needs neutral). When in doubt a setting stays in the drive class (no flag).
// CF_SPEED (Task 89): a speed in turns/s; above SPEED_LOCKED_MAX only with unlock true (cfgSetStr checks it).
enum { CF_MOTION = 1, CF_SECRET = 2, CF_RIG = 4, CF_NODRIVE = 8, CF_SPEED = 16 };

// ---- Task 59: one description of every setting. The page is built from this (/api/cfg), `cfg describe` prints it,
// and the host tests check it (every key labelled, explained, grouped, once; defaults inside their ranges).
// Groups in page order; the level (Basic or Advanced) belongs to the group.
enum CfgGroup { G_NODE, G_CONTROL, G_SPEED, G_BRAKE, G_PRESET,
                G_LIMITS, G_LOOP, G_POSITION, G_ENCODER, G_POT, G_IBUS, G_WIFI, G_BOARD, G_COUNT };
struct CfgGroupInfo { const char *id; const char *title; bool advanced; const char *blurb; };
static const CfgGroupInfo CFG_GROUPS[G_COUNT] = {
  {"node", "This node", false, "Who this node is and which way it faces on the machine."},
  {"control", "How it is controlled", false, "Where the speed command comes from."},
  {"speed", "Speed and acceleration", false,
   "How fast the wheel may go and how quickly it gets there, in pot and iBUS modes and when driven from this page. "
   "Serial commands (v, p) ignore these, as in firmware v1.6."},
  {"braking", "Braking", false,
   "What the motor controller's BRAKE input does when the wheel stops, and after a brake you hold (pot and iBUS modes, "
   "and driving from this page)."},
  {"preset", "Tuning preset", false, "The speed-loop gains, chosen by battery pack voltage."},
  {"limits", "Limits and protection", true, "Hard limits that hold whatever any command asks."},
  {"loop", "Speed loop tuning", true,
   "The closed speed loop that turns a target speed into PWM duty. Change only on a test rig with the wheel off the "
   "ground, one value at a time, and save a preset first so you can go back."},
  {"position", "Position moves", true, "The position loop used by the serial commands pos and wig."},
  {"encoder", "Encoder", true, "The wheel's position sensor."},
  {"pot", "Pot and switches", true, "The knob and switches used in pot mode."},
  {"ibus", "FlySky iBUS", true, "The radio receiver used in iBUS mode."},
  {"wifi", "Wi-Fi setup", true, "This setup network and page."},
  {"board", "Board", true, "Settings about the board itself."},
};

struct CfgKey {
  const char *key;
  uint8_t type;
  uint8_t flags;
  float lo, hi;          // range (STR: min/max length)
  const char *words;     // ENUM: "a|b|c"
  size_t off;            // offset in NodeCfg
  size_t size;           // STR: buffer size
  uint8_t group;         // CfgGroup
  const char *label;     // plain label
  const char *unit;      // "none" if it has none
  const char *help;      // one line a non-specialist can follow
  const char *wordHelp;  // ENUM: one description per word, "|" between, same order as words
};

#define CK_F(k, lo, hi, fl, g, lab, un, h) {#k, CT_FLOAT, fl, lo, hi, nullptr, offsetof(NodeCfg, k), 0, g, lab, un, h, nullptr}
#define CK_I(k, lo, hi, fl, g, lab, un, h) {#k, CT_INT, fl, lo, hi, nullptr, offsetof(NodeCfg, k), 0, g, lab, un, h, nullptr}
#define CK_B(k, fl, g, lab, h) {#k, CT_BOOL, fl, 0, 1, nullptr, offsetof(NodeCfg, k), 0, g, lab, "none", h, nullptr}
#define CK_E(k, w, fl, g, lab, h, wh) {#k, CT_ENUM, fl, 0, 0, w, offsetof(NodeCfg, k), 0, g, lab, "none", h, wh}
#define CK_S(k, lo, fl, g, lab, h) {#k, CT_STR, fl, lo, (float)(sizeof(((NodeCfg *)0)->k) - 1), nullptr, offsetof(NodeCfg, k), sizeof(((NodeCfg *)0)->k), g, lab, "none", h, nullptr}

static const CfgKey CFG_KEYS[] = {
  // Task 89: first in the table, so a settings file or an import applies it before the speed keys it allows.
  CK_B(unlock, CF_MOTION, G_LIMITS, "Speed unlock",
       "No (the default): the duty cap comes back at 13 % or less at every start and every speed setting, and the "
       "serial v command, stop at 3 turns/s, as before. Yes: the saved duty cap is used from the start (up to 100 %) "
       "and speeds up to 30 turns/s are allowed. Only with the wheel stopped; turning it off brings any speed above 3 "
       "back to 3. Factory settings turn it off. The page shows a mark while it is on."),
  // ---- Basic: This node
  CK_S(name, 1, CF_NODRIVE, G_NODE, "Node name",
       "A name for this node, shown on this page and in the status."),
  CK_S(machine, 0, CF_NODRIVE, G_NODE, "Machine",
       "The machine this node is fitted to, e.g. tank. Part of the Wi-Fi network name (HoverNode-machine-position-chip) "
       "from the next time setup mode starts. Empty is allowed: the network is then called HoverNode-<chip>. The name "
       "may be 32 characters at most: a long machine and position are shortened to fit (the longer one first)."),
  CK_S(position, 0, CF_NODRIVE, G_NODE, "Position on the machine",
       "Where on the machine this wheel is, e.g. LF for left front. Also part of the Wi-Fi network name."),
  CK_E(side, "left|right", CF_MOTION, G_NODE, "Side of the machine",
       "Which side of the machine this wheel is on. In iBUS mode the steering stick speeds up one side and slows the "
       "other; this tells the node which one it is.",
       "left side|right side"),
  CK_E(fwd_dir, "F|R", CF_MOTION, G_NODE, "Forward direction",
       "Which motor direction drives the machine forward on this wheel (pot and iBUS modes, and driving from this page). "
       "Wheels on opposite sides usually need opposite settings. Check it with the wheel off the ground.",
       "F - the controller's DIR forward (encoder counts down)|R - the controller's DIR reverse (encoder counts up)"),
  // ---- Basic: How it is controlled
  CK_E(mode, "serial|pot|ibus", CF_MOTION, G_CONTROL, "Control mode",
       "Where the speed command comes from. Changing it stops the wheel; in pot and iBUS modes nothing moves until the "
       "throttle has been seen at neutral (safe start).",
       "serial - commands from a PC over USB, exactly as firmware v1.6|"
       "pot and switches - a knob on the node sets the speed; forward/reverse, enable and brake switches|"
       "FlySky iBUS - a FlySky radio receiver's iBUS output (throttle, steering and switch channels)"),
  // ---- Basic: Speed and acceleration
  CK_F(speed_max, 0, SPEED_CEIL, CF_MOTION | CF_SPEED, G_SPEED, "Top speed", "turns/s",
       "Wheel speed at full throttle in pot and iBUS modes. Driving from this page never goes faster either. At most 3 "
       "unless the speed unlock is on (then 30)."),
  CK_F(ramp_up_s, 0.1f, 30, CF_MOTION, G_SPEED, "Speed-up time", "s",
       "Seconds from stop to top speed. A smaller change in speed takes its share of this: with 2 s, half the top speed "
       "is reached in 1 s. Raising the top speed keeps the time, so the wheel is not sluggish at a higher top speed."),
  CK_F(ramp_down_s, 0.1f, 30, CF_MOTION, G_SPEED, "Slow-down time", "s",
       "Seconds from top speed to stop, when the throttle is eased off, reversed, or the wheel is told to stop. The "
       "wheel follows only as fast as it can coast down and the loop can hold it back, unless 'Brake to stop above' (Braking) "
       "is on."),
  CK_E(reverse, "ramp|brake|immediate", CF_MOTION, G_SPEED, "On a reversal",
       "What happens when the command changes direction while the wheel is turning.",
       "ramp - slow down through zero and speed up the other way, at the rates above|"
       "brake - duty to 0 and the brake on until the wheel is still, then speed up the other way|"
       "immediate - flip the direction at once, but only below the immediate-reversal limit (Advanced); faster than that it ramps"),
  // ---- Basic: Braking
  CK_E(brake_mode, "coast|stop|hold", CF_MOTION, G_BRAKE, "Brake when stopped",
       "What the controller's BRAKE input does once the wheel has come to rest.",
       "coast - never brake; the wheel rolls freely|"
       "stop - brake for the hold time once the wheel is still, then let go|"
       "hold - keep braking as long as the throttle is at neutral"),
  CK_F(brake_hold_ms, 0, 10000, CF_MOTION, G_BRAKE, "Brake hold time", "ms",
       "With 'stop': how long the brake stays on after the wheel is still."),
  CK_E(brake_release, "resume|neutral", CF_MOTION, G_BRAKE, "After a brake",
       "What happens when a brake you hold is let go: the BRAKE button on this page or the iBUS brake channel. While it "
       "is held the duty is 0 and the brake is on. The pot mode brake button always works as neutral, whatever this "
       "says (a loose wire on it reads as pressed). Any other stop (signal lost, enable off, STOP, a fault, setup mode) "
       "always needs the throttle at neutral before the wheel moves again.",
       "resume - drive on: the speed builds up again toward the throttle as it is now, at the speed-up rate, starting from the "
       "wheel's own speed if it is still turning that way (never above the throttle), otherwise from 0; the drive stays armed|"
       "neutral - stay stopped until the throttle (or this page's slider) has been back to neutral, as after any other stop"),
  CK_F(brake_stop_above, 0, 30, CF_MOTION, G_BRAKE, "Brake to stop above", "turns/s (0 = off)",
       "When the throttle goes to neutral, or is reversed, while the wheel turns faster than this: duty to 0 and the full "
       "brake at once, until the wheel is still (then the usual stop, or speed up the other way). If the throttle comes "
       "back the wheel's way first, the brake lets go and the drive picks up from the wheel's speed. Slower than this, "
       "the slow-down time applies as before. 0 = off (the default). The RioRand's brake is all or nothing and acts "
       "0.15 to 0.3 s late: there is no gentle braking to a lower speed. Braking heats the motor and the controller (a "
       "15 A part) and nothing measures the current; it was tried on a free wheel only."),
  // ---- Basic: Tuning preset
  CK_S(gainset, 0, CF_NODRIVE, G_PRESET, "Gain set in use",
       "The tuning preset whose speed-loop gains were last loaded. C was tuned on a pack of about 38 V; D48 is C scaled "
       "for about 53 V (a 48 V LiFePO4 pack). motorA is motor A (set C); motorB is motor B (S3-02's set, Task 72). measured: the gains "
       "Measure this motor saved. The wrong set for the pack or motor makes the wheel sluggish or jumpy. Choosing a "
       "preset on this page loads its gains; typing a name here only renames, it loads nothing."),
  // ---- Advanced: Limits and protection
  CK_F(cap, 0, 100, CF_MOTION, G_LIMITS, "Duty cap", "%",
       "The highest PWM duty the node will ever send, whatever any loop or command asks. At every start it is held to "
       "13 % or less, as in firmware v1.6, unless the speed unlock is on (then the saved cap is used)."),
  CK_F(drive_max, 0, SPEED_CEIL, CF_MOTION | CF_SPEED, G_LIMITS, "Top speed from the page", "turns/s",
       "Driving from this page: the slider's full travel. Never faster than the top speed. Keep it low for first tests. "
       "At most 3 unless the speed unlock is on."),
  CK_F(immediate_max, 0, 1, CF_MOTION, G_LIMITS, "Immediate reversal speed limit", "turns/s",
       "An immediate reversal is allowed only below this wheel speed. At most 1: the node cannot measure motor current, "
       "so it cannot judge a harder reversal."),
  CK_F(brake_max_ms, 500, 10000, CF_MOTION, G_LIMITS, "Longest brake wait", "ms",
       "Reversal by brake: if the wheel is not still after this long, the brake stays on and the node reports it "
       "instead of reversing."),
  CK_F(lgp, 1, 20, CF_MOTION | CF_RIG, G_LIMITS, "Stall unlock: duty threshold", "%",
       "The motor controller can lock itself off when the motor seems stalled. If the duty is at least this and no "
       "encoder count arrives for the unlock delay, the node drops the duty to 0 for the unlock pulse, which releases "
       "the lock. Test rig only."),
  CK_F(lgd, 0, 20000, CF_MOTION | CF_RIG, G_LIMITS, "Stall unlock: delay", "ms",
       "How long at or above the threshold with no encoder movement before the unlock pulse. 0 turns the unlock off. "
       "Test rig only."),
  CK_F(lgw, 10, 500, CF_MOTION | CF_RIG, G_LIMITS, "Stall unlock: pulse", "ms",
       "How long the duty is held at 0 to release the controller's lock. Test rig only."),
  // ---- Advanced: Speed loop tuning
  CK_F(kp, 0, 200, CF_MOTION | CF_RIG, G_LOOP, "Proportional gain", "% per turn/s",
       "Duty added for each turn/s the wheel is off its target speed. Higher reacts harder; too high shakes and "
       "oscillates. Test rig only."),
  CK_F(ki, 0, 2000, CF_MOTION | CF_RIG, G_LOOP, "Integral gain", "% per turn",
       "Builds up extra duty while the speed stays below (or above) target, so a steady load is held at the right "
       "speed: duty per turn of accumulated error. Too high overshoots and hunts. Test rig only."),
  CK_F(kv, 0, 100, CF_MOTION | CF_RIG, G_LOOP, "Feed-forward", "% per turn/s",
       "Duty given at once for each turn/s of target speed, before any error appears. Close to what the motor really "
       "needs makes the loop calm. It depends on the pack voltage, which is why D48 is lower. Test rig only."),
  CK_F(d0, 0, 10, CF_MOTION | CF_RIG, G_LOOP, "Dead-band offset", "%",
       "Duty below which the motor does not turn at all. Added to every non-zero output so that small corrections "
       "still move the wheel. Too high makes slow speeds jerky. Test rig only."),
  CK_F(ilim, 0, 40, CF_MOTION | CF_RIG, G_LOOP, "Integral limit", "%",
       "The most duty the integral part may hold. 0 = automatic: the duty cap minus the dead-band offset. Test rig only."),
  CK_F(slew, 10, 10000, CF_MOTION | CF_RIG, G_LOOP, "Output slew limit", "% per s",
       "The fastest the output duty may change, a smoothing on top of everything else. 400 means 0 to 13 % in about "
       "33 ms. Test rig only."),
  CK_F(kb, 0, 200, CF_MOTION | CF_RIG, G_LOOP, "Integral bleed rate", "1/s",
       "When the wheel runs faster than wanted (a load came off, or the target dropped), the duty built up by the "
       "integral would keep pushing. While that lasts it is drained at this rate: 25 drains about 92 % in 0.1 s. "
       "0 = off. This is not the BRAKE input. Test rig only."),
  CK_F(kbe, 0, 1, CF_MOTION | CF_RIG, G_LOOP, "Integral bleed threshold", "turns/s",
       "The bleed acts only when the speed error against the integral is bigger than this, so normal small "
       "corrections are left alone. Test rig only."),
  // ---- Advanced: Position moves
  CK_F(kpp, 0, 100, CF_MOTION | CF_RIG, G_POSITION, "Position gain", "1/s",
       "Serial pos and wig: speed asked for per count of position error (counts/s per count). Test rig only."),
  CK_F(vmax, 0, SPEED_CEIL, CF_MOTION | CF_SPEED, G_POSITION, "Position move top speed", "turns/s",
       "The fastest a position move may go. At most 3 unless the speed unlock is on."),
  CK_I(pdz, 0, 20, CF_MOTION, G_POSITION, "Position dead zone", "counts",
       "Within this many counts of the target a position hold sends no output, so it does not hunt back and forth."),
  // ---- Advanced: Encoder
  CK_F(cpr, 100, 2000, CF_MOTION, G_ENCODER, "Encoder counts per turn", "counts per turn",
       "Encoder counts in one wheel turn (every edge of both channels): 328 for the v3b hub. Every speed in turns/s "
       "depends on it. Change only for a different hub or encoder."),
  // ---- Advanced: Pot and switches
  CK_F(pot_min, 0, 4095, CF_MOTION, G_POT, "Pot reading at zero", "ADC counts (0..4095)",
       "The raw reading with the knob at its zero end (shown live in the inputs panel). Anything below counts as zero."),
  CK_F(pot_max, 0, 4095, CF_MOTION, G_POT, "Pot reading at full", "ADC counts (0..4095)",
       "The raw reading with the knob at full. Must be at least 200 above the zero reading."),
  CK_F(pot_dead, 0, 50, CF_MOTION, G_POT, "Pot dead zone", "% of travel",
       "The first part of the knob's travel that still means stop, so a knob resting near zero does not creep."),
  CK_F(pot_filter_ms, 0, 1000, CF_MOTION, G_POT, "Pot smoothing", "ms",
       "Smoothing on the knob reading: larger is steadier but slower to follow. 0 = none."),
  CK_B(sw_rev, CF_MOTION, G_POT, "Forward/reverse switch fitted",
       "Yes: a switch from GPIO11 to ground picks the direction (closed = reverse). No: always forward."),
  CK_B(sw_enable, CF_MOTION, G_POT, "Enable switch fitted",
       "Yes: the wheel runs only while the switch from GPIO1 to ground is closed. No: always enabled."),
  CK_B(sw_brake, CF_MOTION, G_POT, "Brake button fitted",
       "Yes: a normally-closed button from GPIO12 to ground; pressing it (opening the circuit), or a broken wire, stops "
       "the wheel and brakes, and the wheel moves again only after the knob has been back to zero (whatever 'After a "
       "brake' says). No: ignored."),
  // ---- Advanced: FlySky iBUS
  CK_I(ibus_thr, 0, 14, CF_MOTION, G_IBUS, "Throttle channel", "channel (0 = none)",
       "The receiver channel of the throttle stick, 1 to 14. iBUS mode needs one."),
  CK_I(ibus_steer, 0, 14, CF_MOTION, G_IBUS, "Steering channel", "channel (0 = none)",
       "The channel of the steering stick, mixed in by the steering gain (see side). 0 = no steering."),
  CK_I(ibus_brake, 0, 14, CF_MOTION, G_IBUS, "Brake channel", "channel (0 = none)",
       "A switch channel that stops the wheel and brakes while it is on. 0 = none."),
  CK_I(ibus_enable, 0, 14, CF_MOTION, G_IBUS, "Enable channel", "channel (0 = none)",
       "A switch channel that must be on for the wheel to run. 0 = always enabled."),
  CK_I(ibus_range, 0, 14, CF_MOTION, G_IBUS, "Speed-range channel", "channel (0 = none)",
       "A 3-position switch channel that picks low, middle or full speed: it scales the top speed for throttle and "
       "steering together; a change while moving goes through the normal ramps. A 2-position switch gives low and full. "
       "Below 1250 us = low, 1250 to 1750 us = middle, above 1750 us = full. 0 = none: always full."),
  CK_F(range_lo, 0.01, 1, CF_MOTION, G_IBUS, "Speed range: low", "share of top speed",
       "Top speed with the speed-range switch in its low position, as a share of the top speed. 0.33 = a third; "
       "0.02 of a top speed of 16 is a crawl of 0.32 turns/s."),
  CK_F(range_mid, 0.01, 1, CF_MOTION, G_IBUS, "Speed range: middle", "share of top speed",
       "Top speed with the speed-range switch in its middle position. The high position is always the full top speed."),
  CK_F(ibus_steer_gain, 0, 2, CF_MOTION, G_IBUS, "Steering gain", "share of full throttle",
       "How much full steering adds to one side and takes from the other. 0.5 = half of full throttle."),
  CK_F(ibus_dead_us, 0, 100, CF_MOTION, G_IBUS, "Stick dead band", "us",
       "Stick movement either side of centre (1500 us) that still counts as neutral."),
  CK_F(ibus_timeout_ms, 50, 1000, CF_MOTION, G_IBUS, "Signal-lost timeout", "ms",
       "No good frame from the receiver for this long counts as signal lost: the wheel stops and brakes."),
  CK_F(ibus_bad_run, 1, 50, CF_MOTION, G_IBUS, "Bad frames in a row", "frames",
       "This many frames with a bad checksum in a row also count as signal lost."),
  CK_F(ibus_frozen_ms, 0, 5000, CF_MOTION, G_IBUS, "Frozen radio stop", "ms (0 = off)",
       "With the transmitter off, many receivers go on sending the last frame unchanged. While the stick asks for "
       "motion, frames that stay exactly the same this long count as signal lost (frozen): the wheel stops and "
       "brakes; it drives again only after a changed frame and the stick at centre. A hand on a stick always moves it "
       "a little. 0 = off, else 300 to 5000."),
  CK_B(ibus_flag_lost, CF_MOTION, G_IBUS, "Lost-link mark",
       "Yes: a frame with any of the top four bits set in any channel word counts as signal lost (flagged): the wheel "
       "stops and brakes, and drives again only after the stick has been at centre. Some FlySky receivers mark lost "
       "link that way (the FS-iA6B here never does). No: those bits are ignored, as before. A receiver that packs "
       "channels 15 to 18 into those bits would read as lost all the time: turn this off for one."),
  CK_F(ibus_fs_lo, 800, 1000, CF_MOTION, G_IBUS, "Failsafe: low threshold", "us",
       "Any channel in use reading below this is taken as the receiver's failsafe (transmitter off): stop. Set the "
       "transmitter's failsafe for the throttle below it, e.g. 900 us."),
  CK_F(ibus_fs_hi, 2000, 2200, CF_MOTION, G_IBUS, "Failsafe: high threshold", "us",
       "Any channel in use reading above this is also taken as failsafe or rubbish: stop."),
  CK_F(ibus_sw_on_us, 1100, 1900, CF_MOTION, G_IBUS, "Switch on level", "us",
       "A switch channel (enable, brake, handover) counts as on above this."),
  CK_I(ibus_auto, 0, 14, CF_MOTION, G_IBUS, "Handover switch channel", "channel (0 = none)",
       "A switch channel that hands the speed to the PC: while it is on, the target speed comes from USB v commands "
       "(at most the top speed; stop if none for 1 s) and the sticks are ignored for speed. The radio still rules: "
       "enable off stops, the brake channel brakes, lost or frozen signal stops. Each change of the switch is a safe "
       "start: after it the wheel waits for a fresh v (to the PC) or the stick at centre (back to the radio). "
       "The speed-range switch limits the PC too: a v above what its position allows is held to it. "
       "Brain mode needs a receiver that stops sending when the link is lost (the FS-A8S does): the frozen-signal "
       "rule watches the sticks and is idle while the PC drives, so an FS-iA6B with its transmitter off is not caught. "
       "0 = none: v is refused in radio mode, as before."),
  CK_F(ibus_line_ms, 0, 5000, CF_NODRIVE, G_IBUS, "Channel line rate", "ms (0 = off)",
       "In radio mode the node sends a line C with every channel value and the link word this often, so a PC can read "
       "the switches. 0 = off, else 100 to 5000."),
  // ---- Advanced: Wi-Fi setup
  CK_S(wifi_pass, 8, CF_SECRET | CF_NODRIVE, G_WIFI, "Setup password",
       "The password of this node's setup network, 8 to 63 characters. hovernode on a new chip, after factory settings "
       "and after BOOT is held 10 s; change it here and it is kept secret. A new one takes effect the next time setup "
       "mode starts; devices that saved the old one must forget it then."),
  CK_F(wifi_idle_s, 60, 1800, CF_NODRIVE, G_WIFI, "Setup mode idle time", "s",
       "Setup mode switches itself off after this long with no page activity (not while driving from the page)."),
  // ---- Advanced: Board
  CK_B(bare_test_board, CF_MOTION, G_BOARD, "Bare test board",
       "Yes only on a board with nothing connected to the encoder pins: it allows the encoder self-test (enctest), "
       "which drives those pins. Never on a wired node."),
};
static const int CFG_NKEYS = sizeof(CFG_KEYS) / sizeof(CFG_KEYS[0]);
// Task 82: does an accepted cfg set of this key put a pot or radio drive back into safe start (the drive class)?
static inline bool cfgResetsDrive(const CfgKey *k) { return !(k->flags & CF_NODRIVE); }

// The loop gains a preset holds (v1.6's set, all saved by v1.6's `save` except cap).
static const char *const PRESET_KEYS[] = {"cpr", "kp", "ki", "kv", "d0", "kpp", "vmax", "slew", "pdz", "ilim",
                                          "kb", "kbe", "lgp", "lgd", "lgw"};
static const int PRESET_NKEYS = sizeof(PRESET_KEYS) / sizeof(PRESET_KEYS[0]);

// v1.6's compiled defaults for the keys set C does not change.
static inline void cfgV16Gains(NodeCfg &c) {
  c.cpr = 328; c.kp = 4.0f; c.ki = 30.0f; c.kv = 14.0f; c.d0 = 2.0f; c.kpp = 6.0f; c.vmax = 0.5f; c.slew = 400.0f;
  c.pdz = 1; c.ilim = 0.0f; c.kb = 0.0f; c.kbe = 0.05f; c.lgp = 3.5f; c.lgd = 400.0f; c.lgw = 60.0f;
}
// Set C (Task 53, saved on the bench board; node-test README): cpr 328, kp 2.6, ki 40, kv 9.1, d0 0.95, kb 25,
// kbe 0.03, lgd 1500; the rest as v1.6's defaults.
static inline void cfgSetC(NodeCfg &c) {
  cfgV16Gains(c);
  c.kp = 2.6f; c.ki = 40.0f; c.kv = 9.1f; c.d0 = 0.95f; c.kb = 25.0f; c.kbe = 0.03f; c.lgd = 1500.0f;
}
// Set D48 (Task 56, RESULTS): set C x 38.5 / 53.34 (0.722) for the 48 V LiFePO4 pack: kp 1.88, ki 28.9, kv 6.57,
// d0 0.69; the rest as set C.
static inline void cfgSetD48(NodeCfg &c) {
  cfgSetC(c);
  c.kp = 1.88f; c.ki = 28.9f; c.kv = 6.57f; c.d0 = 0.69f;
}

// Task 89: the two built-in motor presets. motorA = set C (today's defaults, Task 53). motorB = the faster motor of
// Task 71/72, measured slope 60.2 counts/s per % and start 0.78 %: set C scaled by 35.9 / 60.2 (the bench board's saved set).
static inline void cfgSetMotorA(NodeCfg &c) { cfgSetC(c); }
static inline void cfgSetMotorB(NodeCfg &c) {
  cfgSetC(c);
  c.kp = 1.55f; c.ki = 23.8f; c.kv = 5.45f; c.d0 = 0.78f;
}

static inline void cfgDefaults(NodeCfg &c) {
  memset(&c, 0, sizeof c);
  strcpy(c.name, "node");
  c.side = 0; c.fwd_dir = 0; c.mode = 0;                       // serial: exactly v1.6
  c.cap = 13.0f;                                // the S3's v1.6 default cap
  c.speed_max = 1.0f; c.ramp_up_s = 1.0f; c.ramp_down_s = 0.5f;   // Task 91: = 1 and 2 turns/s per s at top speed 1
  c.reverse = 0; c.immediate_max = 1.0f; c.drive_max = 0.5f;
  c.brake_mode = 1; c.brake_hold_ms = 500.0f; c.brake_max_ms = 5000.0f;
  c.brake_release = 0;                          // Task 74: resume
  c.brake_stop_above = 0;   // Task 91 (v2.12a): off
  strcpy(c.gainset, "C");
  cfgSetC(c);
  c.pot_min = 100; c.pot_max = 3900; c.pot_dead = 5.0f; c.pot_filter_ms = 50.0f;
  c.sw_rev = 1; c.sw_enable = 1; c.sw_brake = 1;
  c.ibus_thr = 2; c.ibus_steer = 1; c.ibus_brake = 0; c.ibus_enable = 5;
  c.ibus_range = 0; c.range_lo = 0.33f; c.range_mid = 0.66f;
  c.ibus_steer_gain = 0.5f; c.ibus_dead_us = 20; c.ibus_timeout_ms = 200; c.ibus_bad_run = 5; c.ibus_frozen_ms = 3000;   // Task 77: the 3000 cap chosen on the bench (Part A: 1.5 x 3.10 s = 4650)
  c.ibus_flag_lost = 1;                         // Task 79: on
  c.ibus_fs_lo = 950; c.ibus_fs_hi = 2050; c.ibus_sw_on_us = 1700;
  strcpy(c.wifi_pass, WIFI_PASS_DEFAULT);       // Task 89: public default (was made at random per chip)
  c.ibus_auto = 0; c.ibus_line_ms = 500;        // Task 89: no handover; the channel line twice a second in radio mode
  c.unlock = 0;                                 // Task 89: speed unlock off
  c.wifi_idle_s = 300;
  c.bare_test_board = 0;
}

static inline const CfgKey *cfgFind(const char *key) {
  for (int i = 0; i < CFG_NKEYS; i++) if (!strcmp(CFG_KEYS[i].key, key)) return &CFG_KEYS[i];
  return nullptr;
}

// Index of word w in "a|b|c", or -1.
static inline int cfgWordIndex(const char *words, const char *w) {
  int idx = 0;
  const char *p = words;
  size_t n = strlen(w);
  while (*p) {
    const char *e = strchr(p, '|');
    size_t len = e ? (size_t)(e - p) : strlen(p);
    if (len == n && !strncmp(p, w, n)) return idx;
    if (!e) break;
    p = e + 1; idx++;
  }
  return -1;
}
static inline void cfgWordAt(const char *words, int idx, char *out, size_t n) {
  const char *p = words;
  for (int i = 0; i < idx && p; i++) { p = strchr(p, '|'); if (p) p++; }
  if (!p) { snprintf(out, n, "?"); return; }
  const char *e = strchr(p, '|');
  size_t len = e ? (size_t)(e - p) : strlen(p);
  if (len >= n) len = n - 1;
  memcpy(out, p, len); out[len] = 0;
}

// Strict number: the whole text is one finite number.
static inline bool cfgParseFloat(const char *s, float &v) {
  if (!s || !*s) return false;
  char *end = nullptr;
  double d = strtod(s, &end);
  while (end && *end == ' ') end++;
  if (!end || *end || end == s) return false;
  if (!(d == d) || d > 1e30 || d < -1e30) return false;   // NaN / inf
  v = (float)d;
  return true;
}

static inline bool cfgStrOk(const char *s, char *why, size_t wn) {
  for (const char *p = s; *p; p++) {
    unsigned char ch = (unsigned char)*p;
    if (ch < 32 || ch > 126 || ch == '"' || ch == '\\') { snprintf(why, wn, "only printable ASCII, no quotes or backslashes"); return false; }
  }
  return true;
}

// Set one key from text, with the checks. Returns false (and why) if refused; the value is then unchanged.
// Motion keys are NOT checked here for "stopped": the caller knows the machine state.
static inline bool cfgSetStr(NodeCfg &c, const CfgKey *k, const char *val, char *why, size_t wn) {
  char *base = (char *)&c;
  switch (k->type) {
    case CT_FLOAT: case CT_INT: {
      float v;
      if (!cfgParseFloat(val, v)) { snprintf(why, wn, "%s: not a number (\"%s\")", k->key, val); return false; }
      if (v < k->lo || v > k->hi) { snprintf(why, wn, "%s: %g is outside %g..%g", k->key, v, k->lo, k->hi); return false; }
      if ((k->flags & CF_SPEED) && !c.unlock && v > SPEED_LOCKED_MAX) {
        snprintf(why, wn, "%s: %g is above %g (speed unlock is off)", k->key, v, SPEED_LOCKED_MAX); return false;
      }
      if (k->type == CT_INT) {
        if (v != floorf(v)) { snprintf(why, wn, "%s: whole numbers only", k->key); return false; }
        *(int32_t *)(base + k->off) = (int32_t)v;
      } else *(float *)(base + k->off) = v;
      return true;
    }
    case CT_BOOL: {
      int b = -1;
      if (!strcmp(val, "1") || !strcmp(val, "true") || !strcmp(val, "on") || !strcmp(val, "yes")) b = 1;
      if (!strcmp(val, "0") || !strcmp(val, "false") || !strcmp(val, "off") || !strcmp(val, "no")) b = 0;
      if (b < 0) { snprintf(why, wn, "%s: want true or false (\"%s\")", k->key, val); return false; }
      *(int32_t *)(base + k->off) = b;
      return true;
    }
    case CT_ENUM: {
      int i = cfgWordIndex(k->words, val);
      if (i < 0) { snprintf(why, wn, "%s: want one of %s (\"%s\")", k->key, k->words, val); return false; }
      *(int32_t *)(base + k->off) = i;
      return true;
    }
    case CT_STR: {
      size_t n = strlen(val);
      if (n < (size_t)k->lo || n > (size_t)k->hi) { snprintf(why, wn, "%s: length %u, want %g..%g characters", k->key, (unsigned)n, k->lo, k->hi); return false; }
      if (!cfgStrOk(val, why, wn)) return false;
      memcpy(base + k->off, val, n + 1);
      return true;
    }
  }
  snprintf(why, wn, "%s: unknown type", k->key);
  return false;
}

// Text of one value. mask: secrets shown as ********.
static inline void cfgGetStr(const NodeCfg &c, const CfgKey *k, char *out, size_t n, bool mask) {
  const char *base = (const char *)&c;
  switch (k->type) {
    case CT_FLOAT: snprintf(out, n, "%g", (double)*(const float *)(base + k->off)); break;
    case CT_INT: snprintf(out, n, "%ld", (long)*(const int32_t *)(base + k->off)); break;
    case CT_BOOL: snprintf(out, n, "%s", *(const int32_t *)(base + k->off) ? "true" : "false"); break;
    case CT_ENUM: cfgWordAt(k->words, *(const int32_t *)(base + k->off), out, n); break;
    case CT_STR:
      if (mask && (k->flags & CF_SECRET)) snprintf(out, n, "%s", *(base + k->off) ? "********" : "(not set)");
      else snprintf(out, n, "%s", base + k->off);
      break;
  }
}

// Task 59: the default of a key as text. Task 89: the password's default is public (hovernode), so it is shown.
static inline void cfgDefaultStr(const CfgKey *k, char *out, size_t n) {
  static NodeCfg d; static bool made = false;
  if (!made) { cfgDefaults(d); made = true; }
  cfgGetStr(d, k, out, n, false);
}
// Task 59: the allowed values of a key as text: "0..3", "left | right", "1..24 characters", "yes | no".
static inline void cfgRangeStr(const CfgKey *k, char *out, size_t n) {
  switch (k->type) {
    case CT_FLOAT: case CT_INT: snprintf(out, n, "%g..%g", k->lo, k->hi); break;
    case CT_BOOL: snprintf(out, n, "true | false"); break;
    case CT_STR: snprintf(out, n, "%g..%g characters", k->lo, k->hi); break;
    case CT_ENUM: {
      size_t j = 0;
      for (const char *p = k->words; *p && j + 4 < n; p++) {
        if (*p == '|') { out[j++] = ' '; out[j++] = '|'; out[j++] = ' '; } else out[j++] = *p;
      }
      out[j] = 0;
      break;
    }
    default: snprintf(out, n, "?");
  }
}

// Checks across keys. False and why if the set as a whole is not usable.
static inline bool cfgCross(const NodeCfg &c, char *why, size_t wn) {
  if (c.pot_max - c.pot_min < 200) { snprintf(why, wn, "pot_max must be at least 200 above pot_min"); return false; }
  int ch[5] = {c.ibus_thr, c.ibus_steer, c.ibus_brake, c.ibus_enable, c.ibus_range};
  const char *nm[5] = {"ibus_thr", "ibus_steer", "ibus_brake", "ibus_enable", "ibus_range"};
  for (int i = 0; i < 5; i++)
    for (int j = i + 1; j < 5; j++)
      if (ch[i] && ch[i] == ch[j]) { snprintf(why, wn, "%s and %s are both channel %d", nm[i], nm[j], ch[i]); return false; }
  if (c.range_lo > c.range_mid) { snprintf(why, wn, "range_lo (%g) must not be above range_mid (%g)", c.range_lo, c.range_mid); return false; }
  if (c.ibus_frozen_ms > 0 && c.ibus_frozen_ms < 300) { snprintf(why, wn, "ibus_frozen_ms must be 0 (off) or 300..5000"); return false; }
  if (c.mode == 2 && c.ibus_thr == 0) { snprintf(why, wn, "mode ibus needs ibus_thr (a throttle channel)"); return false; }
  for (int i = 0; i < 5; i++)
    if (c.ibus_auto && c.ibus_auto == ch[i]) { snprintf(why, wn, "ibus_auto and %s are both channel %d", nm[i], ch[i]); return false; }
  if (c.ibus_line_ms > 0 && c.ibus_line_ms < 100) { snprintf(why, wn, "ibus_line_ms must be 0 (off) or 100..5000"); return false; }
  if (!c.unlock && (c.speed_max > SPEED_LOCKED_MAX || c.drive_max > SPEED_LOCKED_MAX || c.vmax > SPEED_LOCKED_MAX)) {
    snprintf(why, wn, "a speed above %g turns/s needs unlock true", SPEED_LOCKED_MAX); return false;
  }
  return true;
}

// Task 89: unlock off brings every speed setting above 3 back to 3. Returns how many it changed.
static inline int cfgLockSpeeds(NodeCfg &c) {
  int n = 0;
  float *sp[3] = {&c.speed_max, &c.drive_max, &c.vmax};
  for (auto p : sp) if (*p > SPEED_LOCKED_MAX) { *p = SPEED_LOCKED_MAX; n++; }
  return n;
}
// Task 90: the saved cap and the cap in force are two things. While the speed unlock is off a boot holds the cap in
// force to bootMax (13 % on the S3) but the saved value is kept: heldFrom is it (-1 when nothing is held). A save writes
// capToSave(): the held-from value while the hold lasts, so holding never overwrites a higher saved cap. Any change of
// the cap by hand (cap, cfg set cap, import, defaults, factory) ends the hold.
static inline float capAtBoot(float saved, bool unlock, float bootMax, float *heldFrom) {
  if (!(saved >= 0)) saved = 0;
  if (saved > 100) saved = 100;
  if (!unlock && saved > bootMax) { *heldFrom = saved; return bootMax; }
  *heldFrom = -1; return saved;
}
static inline float capToSave(float inForce, float heldFrom) { return heldFrom >= 0 ? heldFrom : inForce; }

// Task 91: the ramps as rates (turns/s per s) for the drive: top speed / seconds. Top speed 0: no ramp needed (0).
static inline float cfgRampRate(float speedMax, float secs) { return secs > 0 ? speedMax / secs : 0; }
// Task 91: a settings file or import from v2.11 or earlier gives ramp_up / ramp_down in turns/s per s. They become
// seconds at the same rate for the top speed in the same file (speed_max, or the default 1): secs = speed_max / rate,
// held to the new key's range 0.1..30 s. A rate of 0 or less, or no top speed, gives the default (def).
static inline float cfgRampSecsFrom(float speedMax, float rate, float def) {
  if (!(rate > 0) || !(speedMax > 0)) return def;
  float s = speedMax / rate;
  return s < 0.1f ? 0.1f : (s > 30 ? 30 : s);
}

// Task 89: is this password the public default? (it is then shown; any other is a secret)
static inline bool cfgPassIsDefault(const NodeCfg &c) { return !strcmp(c.wifi_pass, WIFI_PASS_DEFAULT); }

// The setup network's name (Task 79: HoverNode, was WDL). Letters and digits are kept, anything else becomes '-'.
//   no machine:            HoverNode-<chip>                   (a position alone is not used, as before)
//   machine, no position:  HoverNode-<machine>-<chip>         (at most 10 + 16 + 1 + 4 = 31: always fits)
//   machine and position:  HoverNode-<machine>-<position>-<chip>
// A Wi-Fi name may be 32 characters at most. Before Task 79 nothing held it there: WDL with a 16-character machine
// and a 16-character position made 42 (the core copies 32 bytes but gives the stack the whole length). Now, if
// machine + position are longer than the 16 characters left, the longer of the two loses its last character until
// they fit (the machine on a tie). A '-' at the end of either (a space or other character there, or left by the cut)
// is dropped. The chip id stays at the end.
static const char *const AP_PREFIX = "HoverNode";
static const size_t AP_MAX = 32;
static inline void cfgApName(const NodeCfg &c, const char *id4, char *out, size_t n) {
  char m[17], p[17];
  const char *src[2] = {c.machine, c.position};
  char *dst[2] = {m, p};
  for (int i = 0; i < 2; i++) {
    size_t j = 0;
    for (const char *s = src[i]; *s && j < 16; s++) {
      char ch = *s;
      bool ok = (ch >= 'a' && ch <= 'z') || (ch >= 'A' && ch <= 'Z') || (ch >= '0' && ch <= '9');
      dst[i][j++] = ok ? ch : '-';
    }
    dst[i][j] = 0;
  }
  size_t lm = strlen(m), lp = strlen(p);
  if (m[0] && p[0]) {
    size_t room = AP_MAX - strlen(AP_PREFIX) - strlen(id4) - 3;   // three '-'
    while (lm + lp > room) { if (lm >= lp) m[--lm] = 0; else p[--lp] = 0; }
  }
  while (lm > 1 && m[lm - 1] == '-') m[--lm] = 0;               // no "--" before the next part
  while (lp > 1 && p[lp - 1] == '-') p[--lp] = 0;
  if (m[0] && p[0]) {
    snprintf(out, n, "%s-%s-%s-%s", AP_PREFIX, m, p, id4);
  }
  else if (m[0]) snprintf(out, n, "%s-%s-%s", AP_PREFIX, m, id4);
  else snprintf(out, n, "%s-%s", AP_PREFIX, id4);
}
