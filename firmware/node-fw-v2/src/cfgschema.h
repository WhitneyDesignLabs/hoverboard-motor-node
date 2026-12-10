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
  float ramp_up, ramp_down;   // turns/s per s
  int32_t reverse;      // 0 ramp (through zero), 1 brake (then reverse), 2 immediate
  float immediate_max;  // immediate reversal only below this wheel speed, turns/s (max 1: no current measurement)
  float drive_max;      // Task 59: driving from the page, full slider = this, turns/s (never above speed_max)
  int32_t brake_mode;   // 0 coast, 1 stop (brake at standstill for brake_hold_ms), 2 hold (brake while neutral)
  float brake_hold_ms;  // stop mode: brake held this long at standstill
  float brake_max_ms;   // brake-then-reverse: longest wait for a standstill before reporting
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
  // wifi setup mode
  char wifi_pass[64];
  float wifi_idle_s;
  int32_t bare_test_board;    // 1 only on a board with nothing wired (allows enctest)
};

enum CfgType { CT_FLOAT, CT_INT, CT_BOOL, CT_ENUM, CT_STR };
// CF_MOTION: changes only with duty 0 and the wheel still. CF_SECRET: masked by cfg show and the page.
// CF_RIG (Task 59): the explanation says "test rig only"; the page marks it.
enum { CF_MOTION = 1, CF_SECRET = 2, CF_RIG = 4 };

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
   "What the motor controller's BRAKE input does when the wheel stops (pot and iBUS modes, and driving from this page)."},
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
  // ---- Basic: This node
  CK_S(name, 1, 0, G_NODE, "Node name",
       "A name for this node, shown on this page and in the status."),
  CK_S(machine, 0, 0, G_NODE, "Machine",
       "The machine this node is fitted to, e.g. tank. Part of the Wi-Fi network name (WDL-machine-position-chip) from the "
       "next time setup mode starts. Empty is allowed: the network is then called WDL-node-<chip>."),
  CK_S(position, 0, 0, G_NODE, "Position on the machine",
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
  CK_F(speed_max, 0, 3, CF_MOTION, G_SPEED, "Top speed", "turns/s",
       "Wheel speed at full throttle in pot and iBUS modes. Driving from this page never goes faster either."),
  CK_F(ramp_up, 0.1f, 20, CF_MOTION, G_SPEED, "Speed-up rate", "turns/s per s",
       "How quickly the target speed may rise. 1 means from standstill to 1 turn/s in one second."),
  CK_F(ramp_down, 0.1f, 20, CF_MOTION, G_SPEED, "Slow-down rate", "turns/s per s",
       "How quickly the target speed may fall when the throttle is eased off or the wheel is told to stop."),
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
  // ---- Basic: Tuning preset
  CK_S(gainset, 0, 0, G_PRESET, "Gain set in use",
       "The tuning preset whose speed-loop gains were last loaded. C was tuned on a pack of about 38 V; D48 is C scaled "
       "for about 53 V (a 48 V LiFePO4 pack). The wrong set for the pack makes the wheel sluggish or jumpy. Choosing a "
       "preset on this page loads its gains; typing a name here only renames, it loads nothing."),
  // ---- Advanced: Limits and protection
  CK_F(cap, 0, 100, CF_MOTION, G_LIMITS, "Duty cap", "%",
       "The highest PWM duty the node will ever send, whatever any loop or command asks. At every start it is held to "
       "13 % or less, as in firmware v1.6."),
  CK_F(drive_max, 0, 3, CF_MOTION, G_LIMITS, "Top speed from the page", "turns/s",
       "Driving from this page: the slider's full travel. Never faster than the top speed. Keep it low for first tests."),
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
  CK_F(vmax, 0, 3, CF_MOTION, G_POSITION, "Position move top speed", "turns/s", "The fastest a position move may go."),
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
       "Yes: the wheel runs only while the switch from GPIO9 to ground is closed. No: always enabled."),
  CK_B(sw_brake, CF_MOTION, G_POT, "Brake button fitted",
       "Yes: a normally-closed button from GPIO12 to ground; pressing it (opening the circuit), or a broken wire, stops "
       "the wheel and brakes. No: ignored."),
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
  CK_F(range_lo, 0.05, 1, CF_MOTION, G_IBUS, "Speed range: low", "share of top speed",
       "Top speed with the speed-range switch in its low position, as a share of the top speed. 0.33 = a third."),
  CK_F(range_mid, 0.05, 1, CF_MOTION, G_IBUS, "Speed range: middle", "share of top speed",
       "Top speed with the speed-range switch in its middle position. The high position is always the full top speed."),
  CK_F(ibus_steer_gain, 0, 2, CF_MOTION, G_IBUS, "Steering gain", "share of full throttle",
       "How much full steering adds to one side and takes from the other. 0.5 = half of full throttle."),
  CK_F(ibus_dead_us, 0, 100, CF_MOTION, G_IBUS, "Stick dead band", "us",
       "Stick movement either side of centre (1500 us) that still counts as neutral."),
  CK_F(ibus_timeout_ms, 50, 1000, CF_MOTION, G_IBUS, "Signal-lost timeout", "ms",
       "No good frame from the receiver for this long counts as signal lost: the wheel stops and brakes."),
  CK_F(ibus_bad_run, 1, 50, CF_MOTION, G_IBUS, "Bad frames in a row", "frames",
       "This many frames with a bad checksum in a row also count as signal lost."),
  CK_F(ibus_fs_lo, 800, 1000, CF_MOTION, G_IBUS, "Failsafe: low threshold", "us",
       "Any channel in use reading below this is taken as the receiver's failsafe (transmitter off): stop. Set the "
       "transmitter's failsafe for the throttle below it, e.g. 900 us."),
  CK_F(ibus_fs_hi, 2000, 2200, CF_MOTION, G_IBUS, "Failsafe: high threshold", "us",
       "Any channel in use reading above this is also taken as failsafe or rubbish: stop."),
  CK_F(ibus_sw_on_us, 1100, 1900, CF_MOTION, G_IBUS, "Switch on level", "us",
       "A switch channel (enable, brake) counts as on above this."),
  // ---- Advanced: Wi-Fi setup
  CK_S(wifi_pass, 8, CF_SECRET, G_WIFI, "Setup password",
       "The password of this node's setup network, made at random for each chip; 8 to 63 characters. A new one takes "
       "effect the next time setup mode starts; devices that saved the old one must forget it then."),
  CK_F(wifi_idle_s, 60, 1800, 0, G_WIFI, "Setup mode idle time", "s",
       "Setup mode switches itself off after this long with no page activity (not while driving from the page)."),
  // ---- Advanced: Board
  CK_B(bare_test_board, CF_MOTION, G_BOARD, "Bare test board",
       "Yes only on a board with nothing connected to the encoder pins: it allows the encoder self-test (enctest), "
       "which drives those pins. Never on a wired node."),
};
static const int CFG_NKEYS = sizeof(CFG_KEYS) / sizeof(CFG_KEYS[0]);

// The loop gains a preset holds (v1.6's set, all saved by v1.6's `save` except cap).
static const char *const PRESET_KEYS[] = {"cpr", "kp", "ki", "kv", "d0", "kpp", "vmax", "slew", "pdz", "ilim",
                                          "kb", "kbe", "lgp", "lgd", "lgw"};
static const int PRESET_NKEYS = sizeof(PRESET_KEYS) / sizeof(PRESET_KEYS[0]);

// v1.6's compiled defaults for the keys set C does not change.
static inline void cfgV16Gains(NodeCfg &c) {
  c.cpr = 328; c.kp = 4.0f; c.ki = 30.0f; c.kv = 14.0f; c.d0 = 2.0f; c.kpp = 6.0f; c.vmax = 0.5f; c.slew = 400.0f;
  c.pdz = 1; c.ilim = 0.0f; c.kb = 0.0f; c.kbe = 0.05f; c.lgp = 3.5f; c.lgd = 400.0f; c.lgw = 60.0f;
}
// Set C (tuned on the breadboard node with a pack at about 38 V): cpr 328, kp 2.6, ki 40, kv 9.1, d0 0.95, kb 25,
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

static inline void cfgDefaults(NodeCfg &c) {
  memset(&c, 0, sizeof c);
  strcpy(c.name, "node");
  c.side = 0; c.fwd_dir = 0; c.mode = 0;                       // serial: exactly v1.6
  c.cap = 13.0f;                                // the S3's v1.6 default cap
  c.speed_max = 1.0f; c.ramp_up = 1.0f; c.ramp_down = 2.0f;
  c.reverse = 0; c.immediate_max = 1.0f; c.drive_max = 0.5f;
  c.brake_mode = 1; c.brake_hold_ms = 500.0f; c.brake_max_ms = 5000.0f;
  strcpy(c.gainset, "C");
  cfgSetC(c);
  c.pot_min = 100; c.pot_max = 3900; c.pot_dead = 5.0f; c.pot_filter_ms = 50.0f;
  c.sw_rev = 1; c.sw_enable = 1; c.sw_brake = 1;
  c.ibus_thr = 2; c.ibus_steer = 1; c.ibus_brake = 0; c.ibus_enable = 5;
  c.ibus_range = 0; c.range_lo = 0.33f; c.range_mid = 0.66f;
  c.ibus_steer_gain = 0.5f; c.ibus_dead_us = 20; c.ibus_timeout_ms = 200; c.ibus_bad_run = 5;
  c.ibus_fs_lo = 950; c.ibus_fs_hi = 2050; c.ibus_sw_on_us = 1700;
  c.wifi_pass[0] = 0;                           // filled per chip at first boot (random), never in Git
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

// Task 59: the default of a key as text (the secret one is made per chip, so it has no fixed default).
static inline void cfgDefaultStr(const CfgKey *k, char *out, size_t n) {
  if (k->flags & CF_SECRET) { snprintf(out, n, "(made per chip)"); return; }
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
  if (c.mode == 2 && c.ibus_thr == 0) { snprintf(why, wn, "mode ibus needs ibus_thr (a throttle channel)"); return false; }
  return true;
}

// Is an access point name character fine (letters, digits, '-')? Others become '-'.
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
  if (m[0] && p[0]) snprintf(out, n, "WDL-%s-%s-%s", m, p, id4);
  else if (m[0]) snprintf(out, n, "WDL-%s-%s", m, id4);
  else snprintf(out, n, "WDL-node-%s", id4);
}
