// node-fw-v2 -- hoverboard-node, Task 58: node-test v1.6 plus a settings file, input modes (serial | pot | ibus),
// a simulated wheel and (Stage 4) a Wi-Fi setup page. Mode serial (the default) is v1.6: every v1.6 command and the
// R line answer as before; v2 appends " in=<mode> sim=<0|1>" to the R line and "| in= sim= wifi=" to "# status".
// The v2 parts are in the other tabs (v2_cfg.ino settings file and cfg/preset commands; v2_input.ino sim, pot,
// ibus, inject; v2_wifi.ino setup mode) and in src/ (plain C++, tested on the PC: tests/host_tests.cpp).
// Build (Task 59 on): FQBN esp32:esp32:esp32s3:USBMode=hwcdc,CDCOnBoot=cdc,PSRAM=enabled,PartitionScheme=min_spiffs
// (two 1920 KB app slots, 128 KB LittleFS "spiffs", NVS at 0x9000 as before). Flash with ../node-test/flash_s3.py,
// which writes the table that comes with the build. Task 58 builds used the default table (1280 KB slots).
// v2.8 (Task 82): in serial mode the 1 s command watchdog is fed only by k and the motion commands (v, p, pos, wig,
// rev, stopcmp, brakerev, brakep), no longer by any line (src/nodeiface.h); "id" prints who the node is; R and status
// lines end in flt= stop= stops= (codes in src/nodeiface.h and NODE-INTERFACE.md); cfg save only when stopped; a cfg
// set of a setting that cannot change the drive (CF_NODRIVE) leaves a pot or radio drive running.
// v2.9 (Task 84): R lines end in vt= en= arm= ph= rx= rxsame= (drive and radio state, src/nodeiface.h); the `s`, `input`
// and R lines are built first and go to USB in one write, whole or not at all (WholeLines, src/nodeiface.h); the USB TX
// ring is 8192 bytes (it was the core's 256, shorter than an `s` line: that is what tore them), purged when nobody reads.
// v2.10 (Task 86): no purge (it lost about 1 idle R line in 16 on the board, Task 85); with nobody reading, the core
// keeps the newest bytes; `usbstat` prints the USB line counters (src/nodeiface.h WholeLines). Nothing else changed.
// v2.10b (Task 86, round 2): the core's TX timeout is 5 ms, not 0. On the bench board v2.10 blocked the loop for 11.3 s: with
// a host attached but not reading and the ring full, core 3.2.1's write() waits until a reader comes back when the
// timeout is 0 (its give-up count starts at 0 and wraps). With 5 ms it gives up after 5 ms and keeps the newest bytes.
// v2.11 (Task 89, the phase-1 freeze candidate; interface version 4). Every new setting at its default behaves as
// v2.10b, except the channel line (ibus_line_ms 500: radio mode only). New:
//   - speed unlock (cfg unlock, off by default): on, the saved cap comes back at boot (up to 100 %) and speeds may go
//     to 30 turns/s (src/cfgschema.h SPEED_CEIL says why); off, exactly as before (13 % at boot, 3 turns/s);
//   - setup password hovernode on a new chip and after factory settings; BOOT held 10 s puts it back (v2_wifi.ino);
//   - cfg factory confirm: every setting to its default, password and unlock included (the page has the button);
//   - motor measure: the start duty and counts/s per % in both directions, gains proposed by the Task 72 scaling,
//     applied only on motor save (v2_meas.ino, src/motormeas.h); presets motorA and motorB built in;
//   - radio-to-USB handover (ibus_auto): a radio switch hands the speed target to USB v; R ends in src=; stop code 18;
//   - the channel line C in radio mode (ibus_line_ms); pot mode's enable switch on GPIO1 (was GPIO9).
// What follows is v1.6's own header, unchanged:
//
// node-test v1.6 -- hoverboard-node, task 56 (v1.5: task 54; v1.4b: task 53; v1.4: task 52; v1.3/v1.3b: task 51; v1.2: task 50; v1.1: task 49; v1.0: task 47; v0: task 42, tag node-test-v0)
// One sketch for two boards: the classic bench ESP32 and the ESP32-S3 SuperMini node board.
// The quad-test v1.1 counter (copied unchanged between the COUNTER marks, apart from the pin table) plus
// a speed output for the RioRand ZS-X11H, with the safety limits of task 42 rule 5.
//
//                 classic ESP32 (bench)          ESP32-S3 SuperMini (node board v0.2)
//   sensor A      GPIO14                         GPIO4
//   sensor B      GPIO27                         GPIO5
//   speed         GPIO25: dac (boot) or pwm      GPIO6: pwm only (no DAC on the S3)
//   DIR (v1.1)    GPIO26                         GPIO7
//                 through a 1N4007 to the RioRand's DIR terminal, stripe (cathode) toward the ESP32.
//                 Forward = INPUT, no pulls (the RioRand pulls DIR up to 5 V); reverse = output LOW.
//                 The pin is NEVER driven high (safe even if the diode is left out).
//                 v1.4 (task 52), S3 only: node board v0.3 puts DIR through U1 (74AHCT125) with a 10 k pull-down on
//                 U1's input, so GPIO7 is DRIVEN: HIGH = DIR 5 V = forward, LOW = DIR 0 V = reverse. setup() drives
//                 it high (forward) before the PWM is attached. The classic board keeps the diode scheme above.
// v1.4b (task 53): the default cap and the most a restart restores are per board: S3 13 % (its speed signal is 0-5 V
//                 through U1, so 13 % = 0.66 V = the classic board's 20 % of 3.3 V), classic 20 % as before.
//   BRAKE         -                              GPIO8 (v1.5): driven, LOW = off at boot; HIGH = brake (U1 ch 3)
//   CAN TX / RX   -                              GPIO9 / GPIO10: reserved for CAN (JCAN header), no CAN firmware.
//                 v2's pot mode reads its enable switch on GPIO9 (v2_input.ino), so the two cannot both be used.
// Encoder: beam clear = HIGH, 82 slots, 328 counts/turn.
// Speed output modes (switch only at duty 0):
//   dac  (classic only, its boot default) steady 0..3.3 V from DAC1, for the controller's "0-5V" screw
//        terminal: duty % is % of 5 V, so p 10 = 0.50 V; the DAC tops out at 66 %.
//   pwm  20 kHz LEDC, 11 bits, on the 80 MHz APB clock (set explicitly: the core's default on the S3 is
//        the 40 MHz crystal, which cannot do 11 bits at 20 kHz). 3.3 V amplitude; duty % = PWM duty.
//        If ledcAttach fails, every status line says so and any duty above 0 is refused.
//
// Boot (v1): setup() first reads the speed pin (read only, what a restart left there), then drives it
// low before anything else (S3: plain GPIO low; classic: dacWrite 0 as v0). First line:
//   # BOOT node-test v1.0 <chip> | reset <reason> | boot <n> | speed pin ... before setup drove it: LOW/HIGH/TOGGLING ...
// The reset reason and boot count (since power-on) are also on every R line and status line.
//
// Safety (task 42 rule 5):
//   - output 0 at boot;
//   - cap, default 20 %, changed only by "cap <n>";
//   - ramp: the duty rises at most 10 % per second (falls at once);
//   - watchdog: no command line for 1 s -> duty 0 at once ("# stop (watchdog)"). v2: serial mode only, not while the
//     setup page drives; v2.8: only k and the motion commands feed it (status polls, cfg, id and the rest do not);
//   - "x" or a bare Enter -> duty 0 at once.
//
// Serial 115200, one command per line:
//   p <n>   target duty, percent (clipped to the cap)
//   x / ""  duty 0 now               cap <n>  set the cap (0..100)
//   s       status line              k        keep-alive (resets the watchdog only)
//   mode dac|pwm                     z  zero the count
//   r  summary (S line)              e  edge log on/off      t  tuning lines on/off
// Test commands (v1, Task 47): meas = measure the speed pin (edges in 1 s, high share);
//   R = software restart, panic = crash (store to address 0), wdt = hang until the task watchdog (5 s),
//   iwdt = hang with interrupts off until the interrupt watchdog (300 ms). They do NOT zero the duty first.
// v1.1 test: faulttest = write 50 % into LEDC while the firmware's duty stays 0, to show the duty-0 pin check
//   (checkIdle) trip. Battery OFF only.
// v1.1 safety (task 49): the LEDC module is reset at every boot (a restart left 50 % PWM in it, and ledcAttach
//   kept it: the wheel ran at "duty 0"); and at duty 0 in pwm mode the pin is read back after ledcAttach, after
//   every stop and once a second: if it is ever high, PWM is detached, the pin held low, p and rev refused.
// Report line every 100 ms while the target or duty is above 0 or the wheel is
// moving, else every 2 s:
//   R ms= duty= tgt= cap= pos= cps= tps= | A e= d= | B e= d= | out= rst= boot=
// (d = percent of time the beam was clear in that interval; dark share = 100 - d)
// P lines per pass and e lines as in quad-test.
//
// v1.1 (task 49):
//   dir f | dir r   forward / reverse, accepted only at duty 0 (and target 0); boot = forward.
//                   dir= is on the start-up, status and R lines.
//   rev <duty> [n]  timed reversal test, from rest only, pwm mode only, duty within the cap, n 1..10:
//                   ramp to <duty>, hold until the speed is steady (and above 10 counts/s; at most 5 s),
//                   flip DIR, wait until it is steady the
//                   other way; n flips, alternating; then duty 0. The position is sampled every 1 ms
//                   (esp_timer, PCNT). Per flip: an F line (summary) and V lines (trace, every 5 ms).
//                   During rev only k, s and r are accepted: any other line (x, Enter, p ...) stops it,
//                   and so does the 1 s watchdog.
//
// v1.6 (task 56): STALL GUARD, every mode (p, rev, stopcmp, brakerev, v, pos, wig): applied duty above sgp % (10)
//   with the measured speed under sgv turns/s (0.2) for sgd ms (500) -> stop as x (duty 0, loop off, nothing resumes
//   until a new command) and "# STALL GUARD: ...". Not while the brake is on. sgp / sgv / sgd set it for the session
//   (sgd 0 = off); NOT saved in flash: every boot starts at 10 / 0.2 / 500. The status line ends in sg=sgp/sgv/sgd.
// v1.5 (task 54): BRAKE, S3 only (GPIO8 -> U1 ch 3 -> the RioRand's BRAKE; 10 k pull-down on U1's input).
//   GPIO8 is driven LOW (brake off) at boot, before LEDC is touched; INPUT_OUTPUT so it reads back.
//   brake on | brake off | brake <ms>   on, off, or on for <ms> (1..10000) then off. Any brake command first stops
//                   everything (as x). While the brake is on: duty forced to 0, p / rev / stopcmp / brakerev / v /
//                   pos / wig refused (no loop runs, so no integrator winds up). Release (brake off, or the end of
//                   brake <ms>) leaves duty 0 and target 0: nothing resumes until a new command.
//   bpt <per> <d> [ms] TEST ONLY (Task 91): with a USB v loop running: duty 0, then BRAKE pulses d % of per ms,
//                   until still or ms; BP lines (ms, speed, pos) every 10 ms
//   brakep <0..5>   TEST ONLY: with the brake ON, ask for up to 5 % open loop anyway (does the brake override the
//                   speed input?). x, the watchdog or any brake command ends it.
//   stopcmp <duty>  from rest, forward or as DIR is: ramp to <duty>, hold until steady (1..5 s), duty 0 and
//                   coast to a standstill (no count for 300 ms); then again with duty 0 + brake at the same instant,
//                   brake held until the standstill, then off. Position sampled at 1 kHz (with brake / duty flags)
//                   from the moment of the cut. Per run: a B line (t_stop, counts, peak, skip, sw-pcnt) and K lines
//                   (every 1 ms for 1 s, then every 10 ms).
//   brakerev <duty> <ms>   from rest: ramp to <duty>, hold until steady, then duty 0 + brake for <ms>, brake off,
//                   DIR flip, duty straight back to <duty> (as rev, which keeps the duty through the flip). A G line
//                   (as rev's F line, times from the brake) and K lines.
//   During stopcmp / brakerev only k, s and r are taken; anything else stops it (and so does the watchdog).
//   Status line: brake=on/off; R lines end in brk=0/1.
//
// v1.2 (task 50): closed loops. Sign: + = counts up = DIR R (clockwise from the fancy face), - = DIR F.
//   v <turns/s>      speed loop (signed). Feed-forward kv * target + PI (kp, ki) at 200 Hz; output = sign *
//                    (d0 + |u|) above the dead band; sign to DIR, size to PWM. v 0 = output 0.
//   pos <counts>     position hold at here + counts: position loop (kpp, limited to vmax) around the speed loop;
//                    output 0 inside +/- pdz counts.
//   wig <amp> <ms> [n]  position target = centre + amp * sin(2 pi t / period), n cycles (default 10), then holds.
//   kp ki kv d0 kpp vmax pdz slew cpr <x>   settings (status line shows them; cpr only with the loop off).
//   Speed estimate: counts between edge timestamps (>= 8 counts and >= 10 ms, or >= 2 counts and >= 100 ms, at
//   most 300 ms back), see loopStep(). L line every 20 ms: ms mode tg(c/s) v(c/s) w(window ms) p pe u(signed %)
//   I(%) DIR fl (Z dead zone, S at cap, L unlatch pulse, D DIR flip held, B small reverse u held at 0, v1.2b;
//   v2.12: C over the runaway limit but coasting or braked down, not a fault).
//   Loop safety: output never above the cap; slew limit (slew %/s); integrator clamped and not integrating into
//   saturation, reset on start, stop and fault; x / Enter / 1 s watchdog / any other command end the loop;
//   faults (duty 0, loop off, "# LOOP FAULT: why"): count lost (software vs PCNT > 8), quadrature burst (>= 3
//   skips in 100 ms), runaway (|speed| > 3 x target, at least 0.15 turns/s, on at least 4 counts, 15 ms; for 1.5 s
//   after a v change the old target or speed counts too; v2.12: only while driven its way, gaining, or holding its
//   speed with no drive its way, src/loopguard.h), wrong direction (v mode, 300 ms, not in the first 0.5 s after a v
//   change), stalled at cap (2 s). RioRand stall latch: >= 3.5 % for 400 ms with no count -> 60 ms at 0.
//   DIR flips at most every 20 ms. ftest q / ftest c inject a quadrature burst / a count jump (tests only).
//
// v1.3 (task 51): settings in flash (NVS, Preferences namespace "nodetest", key "set", set version SET_VER):
//   save / load / defaults / erase (loop off, duty 0). The saved set is loaded at boot; the boot prints which set is
//   in use. The cap is never restored above 20 from flash (a restart always starts at 20 or lower).
//   New loop options (all saved): ilim <%> integrator clamp (0 = cap - d0, as v1.2); kb <1/s> integrator bleed: while
//   the speed error is against the integrator's sign and larger than kbe turns/s, I decays at kb per second (a load
//   coming off); lgd <ms> stall guard delay (0 = guard off), lgp <%> its threshold, lgw <ms> its pulse at 0.
//   Defaults: cpr 328 (hub v3b 228 C reprint, every bar whole), kp 4, ki 30 (task 50), guard 3.5 % / 400 / 60 ms.
//   The loop-off line adds lost= (software - PCNT count over the run) and skip= (quadrature skips over the run).
// v1.3b (task 51): "stalled" fault at half the cap or more (was: at the cap - 0.05; the integrator stops just short of
//   the cap, so a dead controller sat at 19.91 % of 20 for 12 s with no fault). A loop fault now stays latched: v / pos /
//   wig are refused until "clear" (task 51: a runner restarted the loop at the cap into a cut-out pack).

#include <stdint.h>
// v1.3 (task 51): the settings blob kept in NVS; defined here, before any function, for the Arduino prototype pass.
struct Settings {
  uint16_t ver, size;
  uint32_t saves;                       // how many times this chip has saved (counts up)
  float cpr, kp, ki, kv, d0, kpp, vmax, slew, cap, ilim, kb, kbe, lgp, lgd, lgw;
  int32_t pdz;
};
// v2 (Task 58): plain C++ parts, shared with the host tests.
#include "src/cfgschema.h"
#include "src/ibus.h"
#include "src/potin.h"
#include "src/simwheel.h"
#include "src/drivectl.h"
#include "src/lpprof.h"     // Task 60: loop() profile, off unless `lpdiag on`
#include "src/nodeiface.h"   // Task 82: watchdog feed rule, fault and stop codes, the id line
#include "src/motormeas.h"   // Task 89: measure this motor
#include "src/speedest.h"    // Task 91: the speed estimate
#include "src/loopguard.h"   // Task 91: the runaway rule
#include <LittleFS.h>      // v2: the settings file (included here: the tabs' prototypes need the types)
#include <cJSON.h>         // v2: cJSON 1.7.18 from the ESP32 core's IDF

// ---------------------------------------------------------------- COUNTER (quad-test v1.1, unchanged)
#include <Arduino.h>
#include "driver/pulse_cnt.h"
#include "soc/gpio_reg.h"

#if CONFIG_IDF_TARGET_ESP32S3
static const int PIN_A = 4;    // sensor A OUT (node board v0.2)
static const int PIN_B = 5;    // sensor B OUT (node board v0.2)
#else
static const int PIN_A = 14;   // sensor A OUT, terminal P14
static const int PIN_B = 27;   // sensor B OUT, terminal P27
#endif

// Slots in the hub's skirt (hub v2 and v2b: 82). Counts per wheel turn in x4
// quadrature are 4 x slots. Check with the whole-turn test (task 41 test B).
static const int SLOTS = 82;
static const int COUNTS_PER_REV = 4 * SLOTS;   // 328

static const uint32_t GLITCH_NS = 1000;   // PCNT glitch filter, as task 38
static const uint32_t TICK_MS = 200;      // tuning line and rate sampling
static const uint32_t PASS_IDLE_MS = 1000;
static const uint32_t MAX_PHASE_US = PASS_IDLE_MS * 1000UL;  // longer phases are "stopped", not counted
static const int PCNT_HIGH = 32767;
static const int PCNT_LOW = -32768;

static pcnt_unit_handle_t pcntUnit = nullptr;
static portMUX_TYPE mux = portMUX_INITIALIZER_UNLOCKED;
static volatile int32_t simCount = 0;     // v2 (Task 58): counts from the simulated wheel, added to the PCNT count

struct Stats {            // one channel, one window (total, pass or tuning tick)
  uint32_t edges;         // interrupts (raw edges)
  uint32_t glitch;        // interrupts where the level had not changed
  uint64_t hiUs, loUs;    // completed phases only
  uint32_t minH, minL;
};
struct Phase {            // B edge after an A edge, share of the A period, 0.1 %
  uint32_t n, sum, mn, mx;
};

static void clearStats(volatile Stats &s) {
  s.edges = 0; s.glitch = 0; s.hiUs = 0; s.loUs = 0; s.minH = UINT32_MAX; s.minL = UINT32_MAX;
}
static void clearPhase(volatile Phase &p) { p.n = 0; p.sum = 0; p.mn = UINT32_MAX; p.mx = 0; }

static volatile Stats tot[2], pas[2], tun[2];
static volatile Phase phTot, phPas;
static volatile uint32_t lastT[2];
static volatile int lastLvl[2];
static volatile bool haveT[2];
static volatile uint32_t aT0, aT1, aT2;   // last three real A edges, newest first
static volatile uint8_t aN;               // how many of aT0..2 are valid
static volatile bool aSinceB;
static volatile int qState;               // (A << 1) | B at the last look
static volatile int32_t swPos;            // software quadrature count
static volatile uint32_t skipTot, skipPas;
static volatile uint32_t lastEdgeUs, passFirstUs;
static volatile bool passActive;

// Edge log ring (e command).
struct EdgeRec { uint8_t ch, lvl; uint32_t dt; };
static const int RING = 256;
static volatile EdgeRec ring[RING];
static volatile uint16_t ringHead, ringTail;
static volatile uint32_t ringLost;
static volatile bool edgeLog = false;

// x4 decode, index = prev * 4 + cur, state = (A << 1) | B. 99 = both changed (skip).
// Signs match the PCNT channel actions set in setupPcnt().
static const int8_t QTAB[16] = { 0, -1, +1, 99,
                                 +1, 0, 99, -1,
                                 -1, 99, 0, +1,
                                 99, +1, -1, 0 };

static inline void addPhaseTo(volatile Stats &s, int lvlNow, uint32_t dt) {
  // The phase that just ended is the opposite of the level now.
  if (lvlNow) { s.loUs += dt; if (dt < s.minL) s.minL = dt; }
  else        { s.hiUs += dt; if (dt < s.minH) s.minH = dt; }
}

static void IRAM_ATTR onEdge(int ch) {
  uint32_t now = (uint32_t)esp_timer_get_time();
  uint32_t in = REG_READ(GPIO_IN_REG);
  int a = (in >> PIN_A) & 1, b = (in >> PIN_B) & 1;
  int lvl = ch == 0 ? a : b;
  portENTER_CRITICAL_ISR(&mux);
  if (!passActive) { passActive = true; passFirstUs = now; }
  lastEdgeUs = now;

  // Quadrature state from one read of both pins.
  int cur = (a << 1) | b;
  int8_t step = QTAB[qState * 4 + cur];
  if (step == 99) { skipTot++; skipPas++; }
  else swPos += step;
  qState = cur;

  tot[ch].edges++; pas[ch].edges++; tun[ch].edges++;
  if (lvl == lastLvl[ch]) {
    tot[ch].glitch++; pas[ch].glitch++; tun[ch].glitch++;
  } else {
    uint32_t dt = now - lastT[ch];
    if (haveT[ch] && dt < MAX_PHASE_US) {
      addPhaseTo(tot[ch], lvl, dt);
      addPhaseTo(pas[ch], lvl, dt);
      addPhaseTo(tun[ch], lvl, dt);
    }
    if (edgeLog) {
      uint16_t nx = (ringHead + 1) % RING;
      if (nx == ringTail) ringLost++;
      else { ring[ringHead].ch = ch; ring[ringHead].lvl = lvl; ring[ringHead].dt = haveT[ch] ? dt : 0; ringHead = nx; }
    }
    lastT[ch] = now; haveT[ch] = true; lastLvl[ch] = lvl;

    if (ch == 0) {
      aT2 = aT1; aT1 = aT0; aT0 = now; if (aN < 3) aN++;
      aSinceB = true;
    } else {
      if (aSinceB && aN == 3) {
        uint32_t period = aT0 - aT2;   // one full A period (two half periods)
        // v1.1: only a B edge inside the current A period has a phase (v1 could
        // compare against a stale period after a pause: 459890 % on 29 Nov).
        if (period > 0 && period < 2 * MAX_PHASE_US && now - aT0 < period) {
          uint32_t pm = (uint32_t)((uint64_t)(now - aT0) * 1000ULL / period);
          phTot.n++; phTot.sum += pm; if (pm < phTot.mn) phTot.mn = pm; if (pm > phTot.mx) phTot.mx = pm;
          phPas.n++; phPas.sum += pm; if (pm < phPas.mn) phPas.mn = pm; if (pm > phPas.mx) phPas.mx = pm;
        }
      }
      aSinceB = false;
    }
  }
  portEXIT_CRITICAL_ISR(&mux);
}
static void IRAM_ATTR onA() { onEdge(0); }
static void IRAM_ATTR onB() { onEdge(1); }

static bool setupPcnt() {
  pcnt_unit_config_t unitCfg = {};
  unitCfg.low_limit = PCNT_LOW;
  unitCfg.high_limit = PCNT_HIGH;
  unitCfg.flags.accum_count = 1;
  if (pcnt_new_unit(&unitCfg, &pcntUnit) != ESP_OK) return false;

  pcnt_glitch_filter_config_t filt = {};
  filt.max_glitch_ns = GLITCH_NS;
  if (pcnt_unit_set_glitch_filter(pcntUnit, &filt) != ESP_OK) return false;

  // As rotary_encoder: channel A counts edges of A gated by B, channel B the reverse.
  pcnt_chan_config_t cfgA = {};
  cfgA.edge_gpio_num = PIN_A;
  cfgA.level_gpio_num = PIN_B;
  pcnt_channel_handle_t chA = nullptr;
  if (pcnt_new_channel(pcntUnit, &cfgA, &chA) != ESP_OK) return false;
  pcnt_chan_config_t cfgB = {};
  cfgB.edge_gpio_num = PIN_B;
  cfgB.level_gpio_num = PIN_A;
  pcnt_channel_handle_t chB = nullptr;
  if (pcnt_new_channel(pcntUnit, &cfgB, &chB) != ESP_OK) return false;

  pcnt_channel_set_edge_action(chA, PCNT_CHANNEL_EDGE_ACTION_DECREASE, PCNT_CHANNEL_EDGE_ACTION_INCREASE);
  pcnt_channel_set_level_action(chA, PCNT_CHANNEL_LEVEL_ACTION_KEEP, PCNT_CHANNEL_LEVEL_ACTION_INVERSE);
  pcnt_channel_set_edge_action(chB, PCNT_CHANNEL_EDGE_ACTION_INCREASE, PCNT_CHANNEL_EDGE_ACTION_DECREASE);
  pcnt_channel_set_level_action(chB, PCNT_CHANNEL_LEVEL_ACTION_KEEP, PCNT_CHANNEL_LEVEL_ACTION_INVERSE);

  pcnt_unit_add_watch_point(pcntUnit, PCNT_HIGH);
  pcnt_unit_add_watch_point(pcntUnit, PCNT_LOW);
  if (pcnt_unit_enable(pcntUnit) != ESP_OK) return false;
  pcnt_unit_clear_count(pcntUnit);
  return pcnt_unit_start(pcntUnit) == ESP_OK;
}

static int pcntPos() { int v = 0; pcnt_unit_get_count(pcntUnit, &v); return v + simCount; }   // v2: + sim

static bool tuning = false;
static int passStartPos = 0, passMaxRate = 0, tickPos = 0;
static int32_t passStartSw = 0;
static uint32_t passNo = 0, zeroMs = 0;

static void readPins(int &a, int &b) {
  uint32_t in = REG_READ(GPIO_IN_REG);
  a = (in >> PIN_A) & 1; b = (in >> PIN_B) & 1;
}

static void zeroAll() {
  pcnt_unit_clear_count(pcntUnit);
  simCount = 0;                           // v2
  int a, b; readPins(a, b);
  portENTER_CRITICAL(&mux);
  for (int c = 0; c < 2; c++) { clearStats(tot[c]); clearStats(pas[c]); clearStats(tun[c]); haveT[c] = false; }
  lastLvl[0] = a; lastLvl[1] = b;
  clearPhase(phTot); clearPhase(phPas);
  aN = 0; aSinceB = false;
  qState = (a << 1) | b; swPos = 0;
  skipTot = 0; skipPas = 0;
  passActive = false;
  ringHead = ringTail = 0; ringLost = 0;
  portEXIT_CRITICAL(&mux);
  passStartPos = 0; passStartSw = 0; passMaxRate = 0; tickPos = 0;
  passNo = 0; zeroMs = millis();
}

static void fmtUs(char *buf, size_t n, uint32_t v) {
  if (v == UINT32_MAX) snprintf(buf, n, "-");
  else snprintf(buf, n, "%lu", (unsigned long)v);
}
static void fmtDuty(char *buf, size_t n, uint64_t hi, uint64_t lo) {
  if (hi + lo == 0) snprintf(buf, n, "-");
  else snprintf(buf, n, "%u", (unsigned)((hi * 100ULL + (hi + lo) / 2) / (hi + lo)));
}
static void fmtPhase(char *buf, size_t n, const Phase &p) {
  if (p.n == 0) snprintf(buf, n, "ph=- n=0");
  else snprintf(buf, n, "ph=%lu.%lu%% min=%lu.%lu max=%lu.%lu n=%lu",
                (unsigned long)(p.sum / p.n / 10), (unsigned long)(p.sum / p.n % 10),
                (unsigned long)(p.mn / 10), (unsigned long)(p.mn % 10),
                (unsigned long)(p.mx / 10), (unsigned long)(p.mx % 10), (unsigned long)p.n);
}
static void printCh(const char *name, const Stats &s) {
  char d[8], h[12], l[12];
  fmtDuty(d, sizeof d, s.hiUs, s.loUs);
  fmtUs(h, sizeof h, s.minH);
  fmtUs(l, sizeof l, s.minL);
  Serial.printf(" | %s e=%lu duty=%s minH=%s minL=%s g=%lu", name, (unsigned long)s.edges, d, h, l, (unsigned long)s.glitch);
}

static void copyStats(Stats &dst, volatile Stats &src) {
  dst.edges = src.edges; dst.glitch = src.glitch; dst.hiUs = src.hiUs; dst.loUs = src.loUs;
  dst.minH = src.minH; dst.minL = src.minL;
}
static void copyPhase(Phase &dst, volatile Phase &src) { dst.n = src.n; dst.sum = src.sum; dst.mn = src.mn; dst.mx = src.mx; }

static void printSummary() {
  int pos = pcntPos();
  Stats s[2]; Phase p; int32_t sw; uint32_t sk;
  portENTER_CRITICAL(&mux);
  copyStats(s[0], tot[0]); copyStats(s[1], tot[1]); copyPhase(p, phTot); sw = swPos; sk = skipTot;
  portEXIT_CRITICAL(&mux);
  int a, b; readPins(a, b);
  char ph[64]; fmtPhase(ph, sizeof ph, p);
  Serial.printf("S pos=%d rev=%.3f sw=%ld skip=%lu pins=%d%d since_zero_ms=%lu filter_ns=%lu cpr=%d",
                pos, (double)pos / COUNTS_PER_REV, (long)sw, (unsigned long)sk, a, b,
                (unsigned long)(millis() - zeroMs), (unsigned long)GLITCH_NS, COUNTS_PER_REV);
  printCh("A", s[0]); printCh("B", s[1]);
  Serial.printf(" | %s\n", ph);
}

static void checkPassEnd() {
  portENTER_CRITICAL(&mux);
  bool active = passActive;
  uint32_t last = lastEdgeUs, first = passFirstUs;
  portEXIT_CRITICAL(&mux);
  if (!active) return;
  if ((uint32_t)esp_timer_get_time() - last < PASS_IDLE_MS * 1000UL) return;

  int pos = pcntPos();
  Stats s[2]; Phase p; int32_t sw; uint32_t sk;
  portENTER_CRITICAL(&mux);
  copyStats(s[0], pas[0]); copyStats(s[1], pas[1]); copyPhase(p, phPas); sw = swPos; sk = skipPas;
  clearStats(pas[0]); clearStats(pas[1]); clearPhase(phPas); skipPas = 0;
  aN = 0; aSinceB = false;   // v1.1: the next pass starts a fresh A period
  passActive = false;
  portEXIT_CRITICAL(&mux);

  passNo++;
  int d = pos - passStartPos;
  char ph[64]; fmtPhase(ph, sizeof ph, p);
  Serial.printf("P pass=%lu d=%+d (%.3f rev) pos=%d sw_d=%+ld skip=%lu rate=%d/s ms=%lu",
                (unsigned long)passNo, d, (double)d / COUNTS_PER_REV, pos, (long)(sw - passStartSw),
                (unsigned long)sk, passMaxRate * (int)(1000 / TICK_MS), (unsigned long)((last - first) / 1000UL));
  printCh("A", s[0]); printCh("B", s[1]);
  Serial.printf(" | %s\n", ph);
  passStartPos = pos; passStartSw = sw; passMaxRate = 0;
}

static void tick() {
  int pos = pcntPos();
  int d = pos - tickPos; if (d < 0) d = -d;
  if (d > passMaxRate) passMaxRate = d;
  tickPos = pos;
  Stats s[2];
  portENTER_CRITICAL(&mux);
  copyStats(s[0], tun[0]); copyStats(s[1], tun[1]);
  clearStats(tun[0]); clearStats(tun[1]);
  portEXIT_CRITICAL(&mux);
  if (!tuning) return;
  int a, b; readPins(a, b);
  char da[8], db[8];
  fmtDuty(da, sizeof da, s[0].hiUs, s[0].loUs);
  fmtDuty(db, sizeof db, s[1].hiUs, s[1].loUs);
  Serial.printf("T A %3lu %3s%% | B %3lu %3s%% | pins %d%d | pos %d\n",
                (unsigned long)s[0].edges, da, (unsigned long)s[1].edges, db, a, b, pos);
}

static void drainEdgeLog() {
  int n = 0;
  while (n < 32) {
    EdgeRec r;
    portENTER_CRITICAL(&mux);
    if (ringTail == ringHead) { portEXIT_CRITICAL(&mux); break; }
    r.ch = ring[ringTail].ch; r.lvl = ring[ringTail].lvl; r.dt = ring[ringTail].dt;
    ringTail = (ringTail + 1) % RING;
    portEXIT_CRITICAL(&mux);
    // dt = length of the phase that just ended (high if lvl is now 0).
    Serial.printf("e %c%d %lu\n", r.ch ? 'B' : 'A', r.lvl, (unsigned long)r.dt);
    n++;
  }
  if (ringLost) { Serial.printf("# edge log lost %lu\n", (unsigned long)ringLost); ringLost = 0; }
}
// ---------------------------------------------------------------- end COUNTER

#include <esp_system.h>
#include <esp_timer.h>
#include <esp_task_wdt.h>
#include <esp_cpu.h>
#include "esp_rom_gpio.h"
#include "soc/gpio_periph.h"
#include "soc/gpio_sig_map.h"
#include "soc/io_mux_reg.h"
#include "esp_private/periph_ctrl.h"   // v1.1: periph_module_reset(PERIPH_LEDC_MODULE)
#include <Preferences.h>                // v1.3: settings in NVS

// ---------------------------------------------------------------- board table (v1)
#if CONFIG_IDF_TARGET_ESP32S3
#define NODE_CHIP "esp32s3"
#define NODE_HAS_DAC 0
static const int PIN_SPEED = 6;    // LEDC PWM only (no DAC on this chip)
static const int PIN_DIR = 7;      // v1.4: driven, high = forward, low = reverse (through U1, node board v0.3)
#define NODE_DIR_DRIVEN 1
static const float CAP_DEFAULT = 13.0f;   // v1.4b: 0-5 V speed signal through U1: 13 % = 0.66 V
static const int PIN_BRAKE = 8;    // v1.5: driven, low = off (U1 ch 3 to the RioRand's BRAKE)
static const int PIN_CAN_TX = 9;   // reserved for CAN, no firmware (v2.11: pot mode's enable switch moved to GPIO1)
static const int PIN_CAN_RX = 10;  // reserved for CAN, no firmware
#else
#define NODE_CHIP "esp32"
#define NODE_HAS_DAC 1
static const int PIN_SPEED = 25;   // DAC1 / LEDC
static const int PIN_DIR = 26;     // v1.1: input = forward, output low = reverse (never high)
#define NODE_DIR_DRIVEN 0
static const float CAP_DEFAULT = 20.0f;   // 0-3.3 V speed signal: 20 % = 0.66 V
static const int PIN_BRAKE = -1;   // none on the bench board
static const int PIN_CAN_TX = -1;
static const int PIN_CAN_RX = -1;
#endif

#define FW_V2_BUILD "v2.12b-t91"  // v2 build: stage it was made for
static const uint32_t PWM_HZ = 20000;
static const int USB_TX_TIMEOUT_MS = 5;  // v2.10b: was 0 (since v2.0), which let one write wait for ever
static const int USB_TX_RING = 8192;      // v2.9: USB serial TX ring, bytes (set before Serial.begin); 1 s of output is ~4 KB at most
#ifdef NODE_TEST_LEDC_FAIL
// TEST BUILD ONLY (Task 47 test d): asks for something LEDC cannot do, to show the refusal.
static const char *VERSION = "node-fw-v2 " FW_V2_BUILD " TEST-BUILD ledc-fail";
static const uint8_t PWM_BITS = 12;                       // 40 MHz / 20 kHz = 2000 steps < 4096
static const ledc_clk_cfg_t PWM_CLK = LEDC_USE_XTAL_CLK;
static const char *PWM_CLK_NAME = "XTAL 40 MHz";
#else
static const char *VERSION = "node-fw-v2 " FW_V2_BUILD;
static const uint8_t PWM_BITS = 11;                       // 80 MHz / 20 kHz = 4000 steps at most
static const ledc_clk_cfg_t PWM_CLK = LEDC_USE_APB_CLK;  // core 3.2.1 defaults to the crystal on the S3: too slow for 11 bits
static const char *PWM_CLK_NAME = "APB 80 MHz";
#endif
static const float RAMP_PER_S = 10.0f;    // % duty per second, rising
static const uint32_t WATCHDOG_MS = 1000;
static const uint32_t REPORT_MS = 100, IDLE_REPORT_MS = 2000;

// ---------------------------------------------------------------- reset reason, boot count, speed pin at boot
RTC_NOINIT_ATTR static uint32_t bootMagic;
RTC_NOINIT_ATTR static uint32_t bootCount;   // survives soft resets only; 1 after power-on
static esp_reset_reason_t rr;

static const char *resetReason(esp_reset_reason_t r) {
  switch (r) {
    case ESP_RST_POWERON:   return "POWERON";
    case ESP_RST_EXT:       return "EXT";
    case ESP_RST_SW:        return "SW";
    case ESP_RST_PANIC:     return "PANIC";
    case ESP_RST_INT_WDT:   return "INT_WDT";
    case ESP_RST_TASK_WDT:  return "TASK_WDT";
    case ESP_RST_WDT:       return "WDT";
    case ESP_RST_DEEPSLEEP: return "DEEPSLEEP";
    case ESP_RST_BROWNOUT:  return "BROWNOUT";
    case ESP_RST_SDIO:      return "SDIO";
    case ESP_RST_USB:       return "USB";
    case ESP_RST_JTAG:      return "JTAG";
    default:                return "UNKNOWN";
  }
}

// The speed pin as setup() finds it, read BEFORE it is driven low (item 4). Read only: the input buffer is
// switched on for the 64 samples (about 70 us, longer than one 50 us PWM period) and the IO MUX register put back.
static struct { uint32_t mux, oe, outsel, hi, n; int64_t lowUs; } bootSpeed;
static const int BOOT_SAMPLES = 64;

static void readSpeedPinAtBoot() {
  uint32_t r = GPIO_PIN_MUX_REG[PIN_SPEED];
  bootSpeed.mux = REG_READ(r);
  bootSpeed.oe = (REG_READ(GPIO_ENABLE_REG) >> PIN_SPEED) & 1;
  bootSpeed.outsel = REG_READ(GPIO_FUNC0_OUT_SEL_CFG_REG + 4 * PIN_SPEED) & 0x1FF;
  REG_SET_BIT(r, FUN_IE);
  uint32_t hi = 0;
  for (int i = 0; i < BOOT_SAMPLES; i++) { hi += (REG_READ(GPIO_IN_REG) >> PIN_SPEED) & 1; esp_rom_delay_us(1); }
  REG_WRITE(r, bootSpeed.mux);
  bootSpeed.hi = hi; bootSpeed.n = BOOT_SAMPLES;
}

#if !NODE_HAS_DAC
// Plain GPIO output, low, taken off whatever peripheral (LEDC) may still drive the pin after a soft reset.
static void speedPinLow() {
  REG_WRITE(GPIO_OUT_W1TC_REG, 1u << PIN_SPEED);
  esp_rom_gpio_connect_out_signal(PIN_SPEED, SIG_GPIO_OUT_IDX, false, false);
  PIN_FUNC_SELECT(GPIO_PIN_MUX_REG[PIN_SPEED], PIN_FUNC_GPIO);
  REG_WRITE(GPIO_ENABLE_W1TS_REG, 1u << PIN_SPEED);
}
#else
static void speedPinLow() {
  pinMode(PIN_SPEED, OUTPUT);
  digitalWrite(PIN_SPEED, LOW);
}
#endif

static const char *bootSpeedWord() {
  if (bootSpeed.hi == 0) return "LOW";
  if (bootSpeed.hi == bootSpeed.n) return "HIGH";
  return "TOGGLING";
}

// ---------------------------------------------------------------- speed output
static bool modeDac = NODE_HAS_DAC;   // classic: dac at boot, as v0. S3: pwm only.
static volatile bool simOn = false;   // v2: simulated wheel; the real speed pin stays at 0 while on (off at boot)
static int inMode = 0;                // v2: 0 serial (v1.6), 1 pot, 2 ibus
// Task 59 Stage 3: bench drive from the setup page (serial mode, setup mode on; v2_input.ino). WD_PAGE: armed, the
// page's slider drives; WD_ZERO: disarmed gently (heartbeat lost, ARM off): ramp to zero, then the brake per
// brake_mode; WD_STOPPED: STOP, a fault or the end of setup mode: duty 0 at once, brake per brake_mode; WD_BRAKE: the
// page's BRAKE pressed with no page holding the drive: duty 0 and the brake on until the wheel is still (Task 74: the
// armed page's BRAKE is held in WD_PAGE and does not disarm). WD_OFF: the page drive has nothing in hand.
enum { WD_OFF, WD_PAGE, WD_ZERO, WD_STOPPED, WD_BRAKE };
static int wdMode = WD_OFF;
static bool wdArmed = false;          // only in WD_PAGE
static void inputOnStop(const char *why);   // v2 (v2_input.ino): a stop or fault the input mode must see
static bool pwmOk = false;            // ledcAttach succeeded
static bool pinFault = false;         // v1.1: speed pin seen high at duty 0: PWM detached, p refused until reset
static bool clkOk = false;            // ledcSetClockSource succeeded
static float cap = CAP_DEFAULT, target = 0.0f, duty = 0.0f, dutyOut = -1.0f;
static float capHeldFrom = -1;       // Task 90: the saved cap while a boot holds the one in force lower (-1: none)
static CmdWatchdog cmdWd;             // v2.8: fed by k and the motion commands only (src/nodeiface.h)
static StopLog stops;                // v2.8: the reason for the last stop and a stop counter since boot
static bool v2DriveHolds();           // v2.8 (v2_input.ino): a pot, radio or page drive is armed
static void v2DisarmCheck();          // v2.8 (v2_input.ino): notes the drive's reason when it disarms
static void v2IdCmd();                // v2.8 (v2_wifi.ino): the id line
static float vLimit();                // v2.11 (v2_cfg.ino): the fastest v, vmax or speed setting allowed (3, 30 unlocked)
static bool unlockOn();               // v2.11 (v2_cfg.ino): the speed unlock
static bool mmOn = false;             // v2.11 (v2_meas.ino): motor measure running
static int mmBy = 0;                  //   started from 1 = USB, 2 = the page
static void mmEnd(const char *why);   //   any stop ends it (stopNow)
static void mmLoop(uint32_t now);     //   its step, from loop()
static void hoFeed(uint32_t now);     // v2.11 (v2_input.ino): the handover's watchdog, fed as cmdWd
static bool dirRev = false;           // v1.1: false = forward (pin input), true = reverse (pin output low)
enum RevPhase { REV_OFF, REV_RAMP, REV_HOLD, REV_AFTER };
static RevPhase revPhase = REV_OFF;   // v1.1: rev test state
enum BtPhase { BT_OFF, BT_RAMP, BT_HOLD, BT_STOP, BT_BRAKEHOLD, BT_AFTER };
static BtPhase btPhase = BT_OFF;      // v1.5: stopcmp / brakerev state
static int btKind = 0;                // 0 = stopcmp, 1 = brakerev
static volatile bool brakeOn = false; // v1.5: BRAKE pin high
static bool brakeOverride = false;    // v1.5: brakep test: speed asked for with the brake on
static uint32_t brakeOffAtMs = 0;     // v1.5: brake <ms>: when to release (0 = not timed)
enum LoopMode { LOOP_OFF = 0, LOOP_V, LOOP_POS, LOOP_WIG };
static LoopMode loopMode = LOOP_OFF;  // v1.2: closed loop (v, pos, wig)
static void loopEnd(const char *why, bool fault);
static void v2Loop(uint32_t now);                     // v2 (v2_input.ino)
// v1.2 loop settings (commands of the same name). Speeds the user gives are in turns/s, counts by cpr.
static float cpr = COUNTS_PER_REV;    // counts per turn for turns/s (v1.3: 328, the whole-bar hub v3b reprint)
static float gKp = 2.6f;              // % duty per turn/s of speed error (v2: set C; v1.6 compiled 4)
static float gKi = 40.0f;             // % duty per turn/s per s (v2: set C; v1.6 compiled 30)
static float gKv = 9.1f;              // feed-forward: % duty per turn/s of target (above the dead band) (v2: set C)
static float gD0 = 0.95f;             // dead band: % added to any non-zero output (v2: set C)
static float gKpp = 6.0f;             // position loop: turns/s of speed target per turn of position error (1/s)
static float gVmax = 0.5f;            // position loop: speed target limit, turns/s
static float gSlew = 400.0f;          // output slew limit, % duty per s (the p ramp of 10 %/s is for p only)
static int gPdz = 1;                  // position hold dead zone, counts: output 0 inside it
// v1.3 (task 51)
static float gIlim = 0.0f;            // integrator clamp, % (0 = cap - d0, as v1.2)
static float gKb = 25.0f;             // integrator bleed, 1/s, while the error is against I and |e| > kbe (0 = off) (v2: set C)
static float gKbe = 0.03f;            // bleed threshold, turns/s (v2: set C)
static float gSgp = 10.0f, gSgv = 0.2f, gSgd = 500.0f;   // v1.6 stall guard (session only, not saved)
static float gLgp = 3.5f;             // stall guard: output at or above this, %, ...
static float gLgd = 1500.0f;          // ... for this long with no count, ms (0 = guard off) ... (v2: set C)
static float gLgw = 60.0f;            // ... gives a pulse at 0 this long, ms
static const char *setSource = "defaults";
static const char *loopWord() {
  return loopMode == LOOP_V ? "v" : loopMode == LOOP_POS ? "pos" : loopMode == LOOP_WIG ? "wig" : "off";
}

static const char *outWord() {
  if (pinFault) return "pwm-FAULT(pin-high-at-0)";
  return modeDac ? "dac" : (pwmOk ? "pwm-ok" : "pwm-FAILED(ledcAttach)");
}

// v1.1 (task 49): the speed pin's real level, read back. 4000 back-to-back reads (several 50 us PWM periods),
// input buffer switched on for the moment and the IO MUX register put back. Returns how many were high.
static int speedPinHighCount() {
  uint32_t r = GPIO_PIN_MUX_REG[PIN_SPEED];
  uint32_t save = REG_READ(r);
  REG_SET_BIT(r, FUN_IE);
  int hi = 0;
  for (int i = 0; i < 4000; i++) hi += (REG_READ(GPIO_IN_REG) >> PIN_SPEED) & 1;
  REG_WRITE(r, save);
  return hi;
}
static void speedPinLow();
// At duty 0 in pwm mode the pin must read low. If it does not (task 49: a PWM left in the LEDC registers by a
// restart was kept by ledcAttach), detach LEDC, hold the pin low as a plain GPIO, and refuse any speed.
static bool checkIdle(const char *where) {
  if (modeDac || !pwmOk) return true;
  delayMicroseconds(120);                 // a duty change takes effect at the next 50 us period
  int hi = speedPinHighCount();
  if (hi == 0) return true;
  ledcDetach(PIN_SPEED);
  speedPinLow();
  pwmOk = false; pinFault = true;
  Serial.printf("# FAULT speed pin GPIO%d high in %d of 4000 reads at duty 0 (%s): PWM detached, pin held low as GPIO; "
                "p and rev refused until reset\n", PIN_SPEED, hi, where);
  return false;
}

static bool attachPwm() {
  if (pinFault) { speedPinLow(); pwmOk = false; return false; }   // v1.1: after a FAULT only a reset clears it
  clkOk = ledcSetClockSource(PWM_CLK);
  pwmOk = ledcAttach(PIN_SPEED, PWM_HZ, PWM_BITS);
  if (pwmOk) { ledcWrite(PIN_SPEED, 0); dutyOut = 0.0f; checkIdle("after ledcAttach"); }
  else speedPinLow();
  return pwmOk;
}

static void writeSpeed(float d) {
  if (d == dutyOut) return;
  dutyOut = d;
  if (simOn) return;                       // v2: sim on only from duty 0, so the real output stays 0 meanwhile
#if NODE_HAS_DAC
  if (modeDac) {
    int v = (int)(d / 100.0f * 5.0f / 3.3f * 255.0f + 0.5f);
    if (v > 255) v = 255;
    if (v < 0) v = 0;
    dacWrite(PIN_SPEED, (uint8_t)v);
    return;
  }
#endif
  if (!pwmOk) { speedPinLow(); return; }   // no PWM: the pin stays low whatever was asked
  uint32_t v = (uint32_t)(d / 100.0f * ((1 << PWM_BITS) - 1) + 0.5f);
  ledcWrite(PIN_SPEED, v);
}

static float maxDuty() { return modeDac ? (cap < 66.0f ? cap : 66.0f) : cap; }

#if NODE_HAS_DAC
static void setMode(bool dac) {
  if (dac == modeDac) return;
  if (dac) { if (pwmOk) ledcDetach(PIN_SPEED); pwmOk = false; }
  else { dacDisable(PIN_SPEED); attachPwm(); }
  modeDac = dac; dutyOut = -1.0f; writeSpeed(0.0f);
}
#endif

static void bptEnd(const char *why);      // Task 91 (below the speed loop)
static void stopNow(const char *why) {
  bptEnd(why);                              // Task 91
  stops.note(stopCodeFor(why));             // v2.8: the first reason in a drive episode is the one reported
  mmEnd(why);                               // v2.11: motor measure ends with any stop
  bool was = target > 0 || duty > 0 || loopMode != LOOP_OFF;
  if (loopMode != LOOP_OFF) loopEnd(why, false);   // v1.2: x, Enter, watchdog leave loop mode
  target = 0; duty = 0; writeSpeed(0.0f);
  if (was || why[0] == 'x') Serial.printf("# stop (%s)\n", why);
  checkIdle("after stop");
  if (revPhase != REV_OFF) { revPhase = REV_OFF; Serial.printf("# rev ended (%s)\n", why); }
  brakeOverride = false;
  if (btPhase != BT_OFF) {
    btPhase = BT_OFF;
    Serial.printf("# %s ended (%s)%s\n", btKind ? "brakerev" : "stopcmp", why, brakeOn ? "; brake stays ON (send brake off)" : "");
  }
  inputOnStop(why);                         // v2: pot / ibus modes stop and need neutral again
}

// v2.8 (Task 82): the latched fault code and the stop log (src/nodeiface.h)
static char faultWhy[64] = "";   // v1.3b: a loop fault stays latched until "clear" (no loop start meanwhile); here since v2.8
static int nodeFault() { return nodeFaultCode(pinFault || (!modeDac && !pwmOk), faultWhy); }
static bool nodeDriving() {
  return target > 0 || duty > 0 || loopMode != LOOP_OFF || revPhase != REV_OFF || btPhase != BT_OFF || v2DriveHolds() || mmOn;
}
static void stopsUpdate() { v2DisarmCheck(); stops.update(nodeDriving()); }

// ---------------------------------------------------------------- BRAKE (v1.5, task 54)
// Same care as the speed pin: input first, latch LOW, then the output on. Never high at boot.
static void brakeInit() {
  if (PIN_BRAKE < 0) return;
  gpio_config_t c = {};
  c.pin_bit_mask = 1ULL << PIN_BRAKE;
  c.mode = GPIO_MODE_INPUT;
  c.pull_up_en = GPIO_PULLUP_DISABLE;
  c.pull_down_en = GPIO_PULLDOWN_DISABLE;
  c.intr_type = GPIO_INTR_DISABLE;
  gpio_config(&c);
  gpio_set_level((gpio_num_t)PIN_BRAKE, 0);
  gpio_set_direction((gpio_num_t)PIN_BRAKE, GPIO_MODE_INPUT_OUTPUT);
  brakeOn = false;
}
// Task 91: BRAKE pulses (the bpt test). LEDC on the BRAKE pin at 1000 / period Hz, 14 bits (5..1000 Hz fit the
// LEDC divider), duty = the pulse share; 0 = LEDC detached and the pin a plain GPIO held LOW again, as brakeInit
// leaves it. brakeSet always ends any pulsing first, so a full brake is never mixed with pulses.
static bool baPwm = false, baFail = false, baFull = false;   // baFull: v2.12a, 100 % as a plain GPIO high
static uint32_t baHz = 0;
static float baPctNow = 0;
static void brakePinGpioLow() {
  gpio_config_t c = {};
  c.pin_bit_mask = 1ULL << PIN_BRAKE;
  c.mode = GPIO_MODE_INPUT;
  c.intr_type = GPIO_INTR_DISABLE;
  gpio_config(&c);
  gpio_set_level((gpio_num_t)PIN_BRAKE, 0);
  gpio_set_direction((gpio_num_t)PIN_BRAKE, GPIO_MODE_INPUT_OUTPUT);
}
static void baApply(float pct, float periodMs) {
  if (PIN_BRAKE < 0) return;
  if (!(pct > 0) || brakeOn) {
    if (baPwm) { ledcDetach(PIN_BRAKE); baPwm = false; baHz = 0; if (!brakeOn) brakePinGpioLow(); }
    if (baFull) { baFull = false; if (!brakeOn) brakePinGpioLow(); }
    baPctNow = 0; return;
  }
  // v2.12a: 100 % is the pin held high as a GPIO. The S3's LEDC is 14 bits at most, and at that width the core's
  // "fully on" value (16384) does not fit: Task 91's bpt at 100 % never braked.
  if (pct >= 100) {
    if (baPwm) { ledcDetach(PIN_BRAKE); baPwm = false; baHz = 0; }
    if (!baFull) { brakePinGpioLow(); gpio_set_level((gpio_num_t)PIN_BRAKE, 1); baFull = true; }
    baPctNow = 100; return;
  }
  if (baFull) { baFull = false; brakePinGpioLow(); }
  uint32_t hz = (uint32_t)(1000.0f / (periodMs > 1 ? periodMs : 1) + 0.5f);
  if (hz < 5) hz = 5;
  if (hz > 1000) hz = 1000;
  if (!baPwm || hz != baHz) {
    if (baPwm) ledcDetach(PIN_BRAKE);
    if (!ledcAttach(PIN_BRAKE, hz, 14)) {
      baPwm = false; baHz = 0; brakePinGpioLow();
      if (!baFail) Serial.println("# bpt: ledcAttach on the BRAKE pin FAILED: no pulses (the full brake is unaffected)");
      baFail = true; baPctNow = 0; return;
    }
    baPwm = true; baHz = hz;
  }
  uint32_t d = (uint32_t)(pct / 100.0f * 16383.0f + 0.5f);
  if (d > 16383) d = 16383;                    // the core turns 16383 into fully on
  ledcWrite(PIN_BRAKE, d);
  baPctNow = pct;
}
// On: duty 0 first, then the brake. Off: the brake, then duty and target stay 0 (nothing resumes).
static void brakeSet(bool on, const char *why) {
  if (PIN_BRAKE < 0) return;
  if (baPwm || baFull) { baApply(0, 0); }      // Task 91: pulses end first
  if (on) { target = 0; duty = 0; writeSpeed(0.0f); }
  gpio_set_level((gpio_num_t)PIN_BRAKE, on ? 1 : 0);
  brakeOn = on; brakeOffAtMs = 0;
  if (!on) { brakeOverride = false; target = 0; duty = 0; writeSpeed(0.0f); }
  if (why) {
    int lv = gpio_get_level((gpio_num_t)PIN_BRAKE);
    Serial.printf("# brake %s (%s) | GPIO%d reads %s%s | %s\n", on ? "ON" : "off", why, PIN_BRAKE, lv ? "HIGH" : "LOW",
                  lv != (on ? 1 : 0) ? " -- READBACK MISMATCH" : "",
                  on ? "duty 0, speed commands refused" : "duty stays 0 until a new command");
  }
}

// v2.9 (Task 84): status lines go to USB whole or not at all (src/nodeiface.h, WholeLines). The line must end in "\n".
// v2.10 (Task 86): no purge; counters for `usbstat`.
struct UsbTxPort : TxPort {
  uint32_t putMaxUs = 0;                                // the longest single write(), us (the TX timeout bounds it)
  int room() override { return Serial.availableForWrite(); }
  size_t put(const uint8_t *b, size_t n) override {
    uint32_t t0 = micros(); size_t k = Serial.write(b, n); uint32_t d = micros() - t0;
    if (d > putMaxUs) putMaxUs = d;
    return k;
  }
};
static UsbTxPort usbPort;
static WholeLines usbLines;
static uint32_t usbUnplugSeen = 0, usbUnplugEps = 0;     // looks at which the core said "not plugged"; episodes of them
static bool usbWasPlugged = true;
static uint32_t lpDroppedTotal = 0;                     // L lines dropped since boot (lpDropped is per loop)
static bool usbWhole(const char *b, size_t n) { return usbLines.send(usbPort, b, n, millis()); }
static void usbWatch() {                                 // from loop() every 50 ms: drain and stall counts, plug state
  usbLines.watch(usbPort, millis());
  bool pl = HWCDC::isPlugged();                          // IDF's SOF-timer check, no side effects
  if (!pl) { usbUnplugSeen++; if (usbWasPlugged) usbUnplugEps++; }
  usbWasPlugged = pl;
}
static void usbStatCmd() {                               // v2.10: every mode, no side effects
  char line[300];
  int k = snprintf(line, sizeof line, "# usbstat sent=%lu dropped=%lu forced=%lu short=%lu stalls=%lu stallmax=%lu ms"
                   " room=%d min=%d max=%d ring=%d timeout=%d ms putmax=%lu us unplug=%lu/%lu ldrop=%lu\n",
                   (unsigned long)usbLines.sent, (unsigned long)usbLines.dropped, (unsigned long)usbLines.forced,
                   (unsigned long)usbLines.shortPuts, (unsigned long)usbLines.stalls, (unsigned long)usbLines.stallMaxMs,
                   Serial.availableForWrite(), usbLines.roomMin, usbLines.roomMax, USB_TX_RING, USB_TX_TIMEOUT_MS,
                   (unsigned long)usbPort.putMaxUs, (unsigned long)usbUnplugEps, (unsigned long)usbUnplugSeen,
                   (unsigned long)lpDroppedTotal);
  if (k > 0 && k < (int)sizeof line) usbWhole(line, k);
}

static const char *inWord() { return inMode == 1 ? "pot" : inMode == 2 ? "ibus" : "serial"; }   // v2
static const char *wifiWord();   // v2 (v2_wifi.ino)
static int v2DriveTail(char *out, size_t n);   // v2.9 (v2_input.ino): the R line's drive and radio tail
static void printStatus() {
  char line[640];                           // v2.9: built first, then sent whole (about 340 bytes)
  int k = snprintf(line, sizeof line - 1, "# status mode=%s duty=%.1f tgt=%.1f cap=%.1f max=%.1f pos=%d dir=%c out=%s rst=%s boot=%lu"
                " | loop=%s cpr=%.0f kp=%.2f ki=%.2f kv=%.2f d0=%.2f kpp=%.2f vmax=%.2f pdz=%d slew=%.0f"
                " ilim=%.2f kb=%.1f kbe=%.3f lgp=%.2f lgd=%.0f lgw=%.0f | set=%s | brake=%s | sg=%.1f/%.2f/%.0f"
                " | in=%s sim=%d wifi=%s | flt=%d stop=%d stops=%lu unlock=%d\n",
                modeDac ? "dac" : "pwm", duty, target, cap, maxDuty(), pcntPos(), dirRev ? 'R' : 'F', outWord(),
                resetReason(rr), (unsigned long)bootCount,
                loopWord(), cpr, gKp, gKi, gKv, gD0, gKpp, gVmax, gPdz, gSlew,
                gIlim, gKb, gKbe, gLgp, gLgd, gLgw, setSource, PIN_BRAKE < 0 ? "none" : (brakeOn ? "ON" : "off"),
                gSgp, gSgv, gSgd, inWord(), simOn ? 1 : 0, wifiWord(), nodeFault(), stops.last, (unsigned long)stops.count,
                unlockOn() ? 1 : 0);
  if (k < 0 || k >= (int)sizeof line - 1) return;   // never a cut line (it is about 340 bytes)
  usbWhole(line, k);
}

// ---------------------------------------------------------------- test-only commands (v1)
// meas: rising edges on the speed pin for 1 s (a second PCNT unit) and 100000 samples of its level at random
// spacing: the self-check of test c, with no wires. Blocks for about 1.2 s.
static pcnt_unit_handle_t measUnit = nullptr;

static bool measSetup() {
  pcnt_unit_config_t uc = {};
  uc.low_limit = PCNT_LOW;
  uc.high_limit = PCNT_HIGH;
  uc.flags.accum_count = 1;
  if (pcnt_new_unit(&uc, &measUnit) != ESP_OK) { measUnit = nullptr; return false; }
  pcnt_glitch_filter_config_t filt = {};
  filt.max_glitch_ns = GLITCH_NS;
  pcnt_unit_set_glitch_filter(measUnit, &filt);
  pcnt_chan_config_t cc = {};
  cc.edge_gpio_num = PIN_SPEED;   // the output stays as it is; PCNT adds the input (IDF 5.4)
  cc.level_gpio_num = -1;
  pcnt_channel_handle_t ch = nullptr;
  if (pcnt_new_channel(measUnit, &cc, &ch) != ESP_OK) return false;
  pcnt_channel_set_edge_action(ch, PCNT_CHANNEL_EDGE_ACTION_INCREASE, PCNT_CHANNEL_EDGE_ACTION_HOLD);
  pcnt_channel_set_level_action(ch, PCNT_CHANNEL_LEVEL_ACTION_KEEP, PCNT_CHANNEL_LEVEL_ACTION_KEEP);
  pcnt_unit_add_watch_point(measUnit, PCNT_HIGH);
  pcnt_unit_add_watch_point(measUnit, PCNT_LOW);
  if (pcnt_unit_enable(measUnit) != ESP_OK) return false;
  return pcnt_unit_start(measUnit) == ESP_OK;
}

static void measure() {
  if (!measUnit && !measSetup()) { Serial.println("M meas: PCNT unit on the speed pin FAILED"); return; }
  pcnt_unit_clear_count(measUnit);
  int64_t t0 = esp_timer_get_time();
  delay(1000);
  int n = 0;
  pcnt_unit_get_count(measUnit, &n);
  int64_t t1 = esp_timer_get_time();
  uint32_t x = 2463534242u, hi = 0;
  const uint32_t N = 100000;
  for (uint32_t i = 0; i < N; i++) {
    x ^= x << 13; x ^= x >> 17; x ^= x << 5;   // random spacing: no beat with the PWM period
    uint32_t ts = esp_cpu_get_cycle_count(), w = x & 255;
    while (esp_cpu_get_cycle_count() - ts < w) {}
    hi += (REG_READ(GPIO_IN_REG) >> PIN_SPEED) & 1;
  }
  Serial.printf("M speed GPIO%d mode=%s out=%s duty=%.1f | %d rising edges in %lld us = %.1f Hz | high in %.2f %% of %lu samples\n",
                PIN_SPEED, modeDac ? "dac" : "pwm", outWord(), duty, n, (long long)(t1 - t0), n * 1e6 / (double)(t1 - t0),
                100.0 * hi / N, (unsigned long)N);
}

static volatile uint32_t *volatile crashPtr = nullptr;

static void restartTest(const char *what) {
  Serial.printf("# %s now: duty %.1f, speed pin left as it is\n", what, duty);
  Serial.flush();
  delay(20);
  if (!strcmp(what, "R")) ESP.restart();
  if (!strcmp(what, "panic")) *crashPtr = 1;                        // store to address 0: LoadStore panic
  if (!strcmp(what, "wdt")) {                                         // task watchdog: 5 s, panics (sdkconfig)
    esp_task_wdt_add(NULL);
    for (;;) { __asm__ __volatile__("nop"); }
  }
  if (!strcmp(what, "iwdt")) {                                        // interrupt watchdog: 300 ms
    portDISABLE_INTERRUPTS();
    for (;;) { __asm__ __volatile__("nop"); }
  }
}


// ---------------------------------------------------------------- DIR (v1.1)
// Forward: input, no pull-up, no pull-down (the RioRand's own pull-up holds DIR at 5 V; the diode blocks it
// from the pin). Reverse: the output latch is set LOW first, then the output is enabled. Nothing here ever
// writes a 1 to the pin.
#if NODE_DIR_DRIVEN
// v1.4, S3 / node board v0.3: DIR goes through U1 with a pull-down on U1's input, so the pin is driven both ways.
// Input stays enabled (INPUT_OUTPUT) so the level can be read back.
static void dirDrive(bool rev) {
  gpio_set_level((gpio_num_t)PIN_DIR, rev ? 0 : 1);           // latch the level BEFORE the output is enabled
  gpio_set_pull_mode((gpio_num_t)PIN_DIR, GPIO_FLOATING);
  gpio_set_direction((gpio_num_t)PIN_DIR, GPIO_MODE_INPUT_OUTPUT);
  dirRev = rev;
}
static void dirForward() { dirDrive(false); }
static void dirReverse() { dirDrive(true); }
static void dirInit() {
  gpio_config_t c = {};
  c.pin_bit_mask = 1ULL << PIN_DIR;
  c.mode = GPIO_MODE_INPUT;                                   // output off while it is set up
  c.pull_up_en = GPIO_PULLUP_DISABLE;
  c.pull_down_en = GPIO_PULLDOWN_DISABLE;
  c.intr_type = GPIO_INTR_DISABLE;
  gpio_config(&c);
  dirDrive(false);                                            // forward, before any speed is possible
}
#define DIR_WORD "driven: high=F, low=R"
#else
static void dirForward() {
  gpio_set_direction((gpio_num_t)PIN_DIR, GPIO_MODE_INPUT);   // output off first
  gpio_set_pull_mode((gpio_num_t)PIN_DIR, GPIO_FLOATING);
  dirRev = false;
}
static void dirReverse() {
  gpio_set_level((gpio_num_t)PIN_DIR, 0);                     // latch low BEFORE the output is enabled
  gpio_set_pull_mode((gpio_num_t)PIN_DIR, GPIO_FLOATING);
  gpio_set_direction((gpio_num_t)PIN_DIR, GPIO_MODE_OUTPUT);
  dirRev = true;
}
static void dirInit() {
  gpio_config_t c = {};
  c.pin_bit_mask = 1ULL << PIN_DIR;
  c.mode = GPIO_MODE_INPUT;
  c.pull_up_en = GPIO_PULLUP_DISABLE;
  c.pull_down_en = GPIO_PULLDOWN_DISABLE;
  c.intr_type = GPIO_INTR_DISABLE;
  gpio_config(&c);
  gpio_set_level((gpio_num_t)PIN_DIR, 0);
  dirRev = false;
}
#define DIR_WORD "input=F, low=R, never high"
#endif

// ---------------------------------------------------------------- rev: timed reversal (v1.1)
static const int REV_SAMPLES = 12000;          // 1 ms each: 12 s per capture
static int16_t revBuf[REV_SAMPLES];            // position relative to the capture start
static uint8_t revFlag[REV_SAMPLES];           // v1.5: bit 0 brake on, bit 1 duty > 0, per sample
static volatile int revN = 0;                  // samples written
static volatile bool revCapturing = false;
static int revBase = 0;
static esp_timer_handle_t revTimer = nullptr;

static void revSample(void *) {
  if (!revCapturing) return;
  int n = revN;
  if (n >= REV_SAMPLES) { revCapturing = false; return; }
  int v = pcntPos();                             // v2: hardware + sim
  int d = v - revBase;
  if (d > 32767) d = 32767;
  if (d < -32768) d = -32768;
  revBuf[n] = (int16_t)d;
  revFlag[n] = (brakeOn ? 1 : 0) | (dutyOut > 0.0f ? 2 : 0);
  revN = n + 1;
}

static float revDuty = 0;
static int revFlips = 0, revDone = 0;
static uint32_t revPhaseMs = 0;
static int revFlipIdx = 0;                     // sample index of the flip
static int32_t revSw0 = 0; static int revPos0 = 0; static uint32_t revSkip0 = 0;
static float revVBefore = 0;
static bool revSteadyBefore = false;
// trace printing (V lines), a few lines per loop so the loop never blocks
static int trFlip = 0, trFrom = 0, trTo = 0, trI = -1;
static int trMode = 0, trRef = 0;              // v1.5: 0 = V lines (rev); 1 = K lines (1 ms for 1 s, then 10 ms)
static const char *trName = "";

static const int HOLD_MIN_MS = 1000, HOLD_MAX_MS = 5000, AFTER_MIN_MS = 1500, AFTER_MAX_MS = 6000;
static const int BLK = 100, NBLK = 5;          // steady: 5 blocks of 100 ms

static void revStartCapture() {
  revCapturing = false;
  revN = 0;
  revBase = pcntPos();
  portENTER_CRITICAL(&mux); revSw0 = swPos; revSkip0 = skipTot; portEXIT_CRITICAL(&mux);
  revPos0 = revBase;
  revCapturing = true;
}

// Mean counts per 100 ms over the last NBLK blocks ending at sample n; steady if every block is within
// 10 % + 2 counts of the mean.
static bool revSteady(int n, float &meanPerBlk) {
  meanPerBlk = 0;
  if (n < BLK * NBLK + 1) return false;
  int b[NBLK]; float m = 0;
  for (int k = 0; k < NBLK; k++) { b[k] = revBuf[n - 1 - k * BLK] - revBuf[n - 1 - (k + 1) * BLK]; m += b[k]; }
  m /= NBLK; meanPerBlk = m;
  float tol = 0.10f * fabsf(m) + 2.0f;
  for (int k = 0; k < NBLK; k++) if (fabsf(b[k] - m) > tol) return false;
  return true;
}

static void revBegin(float d, int n) {
  revDuty = d; revFlips = n; revDone = 0;
  target = d;
  revPhase = REV_RAMP; revPhaseMs = millis();
  Serial.printf("# rev start duty=%.1f flips=%d dir=%c\n", d, n, dirRev ? 'R' : 'F');
}

static void revAnalyse(const char *tag, int n, bool steadyAfter, float vAfterBlk) {   // v1.5: tag F (rev) or G (brakerev)
  const int f = revFlipIdx;
  float vB = revVBefore * 10.0f;                     // counts/s
  float vA = vAfterBlk * 10.0f;
  int32_t sw; uint32_t sk;
  portENTER_CRITICAL(&mux); sw = swPos; sk = skipTot; portEXIT_CRITICAL(&mux);
  int posNow = pcntPos();
  long swMinusPcnt = (long)((sw - revSw0) - (posNow - revPos0));
  int s0 = vB > 0 ? 1 : (vB < 0 ? -1 : 0);
  Serial.printf("%s flip=%d/%d duty=%.1f dir %c->%c | v_before=%+.1f c/s (%+.3f t/s) steady=%s", tag, revDone, revFlips, revDuty,
                dirRev ? 'F' : 'R', dirRev ? 'R' : 'F', vB, vB / COUNTS_PER_REV, revSteadyBefore ? "yes" : "NO(timeout)");
  if (s0 == 0) {
    Serial.printf(" | no motion before the flip | skip=%lu sw-pcnt=%ld\n", (unsigned long)(sk - revSkip0), swMinusPcnt);
    return;
  }
  // turning point: extreme position in the old direction after the flip
  int ext = revBuf[f], iExt = f;
  for (int i = f; i < n; i++) if ((revBuf[i] - ext) * s0 > 0) { ext = revBuf[i]; iExt = i; }
  int iLeave = -1;
  for (int i = iExt; i < n; i++) if ((revBuf[i] - ext) * s0 <= -2) { iLeave = i; break; }
  // speed window for t90 / overshoot: about 10 counts at the new speed, 20..200 ms
  int W = 200;
  if (fabsf(vA) > 1) { W = (int)(10.0f / fabsf(vA) * 1000.0f + 0.5f); if (W < 20) W = 20; if (W > 200) W = 200; }
  int i90 = -1; float vmax = 0;
  for (int i = iExt + W; i < n; i++) {
    float v = (revBuf[i] - revBuf[i - W]) * 1000.0f / W * -s0;     // speed in the new direction
    if (i90 < 0 && fabsf(vA) > 1 && v >= 0.9f * fabsf(vA)) i90 = i;
    if (i90 >= 0 && v > vmax) vmax = v;
  }
  Serial.printf(" | t_stop=%d ms overrun=%d counts dwell=%s", iExt - f, (ext - revBuf[f]) * s0,
                iLeave < 0 ? "-" : String(iLeave - iExt).c_str());
  if (i90 >= 0) Serial.printf(" ms | t_90=%d ms (window %d ms, trailing)", i90 - f, W);
  else Serial.printf(" ms | t_90=- (window %d ms)", W);
  Serial.printf(" | v_after=%+.1f c/s (%+.3f t/s) steady=%s", vA, vA / COUNTS_PER_REV, steadyAfter ? "yes" : "NO(timeout)");
  if (i90 >= 0 && fabsf(vA) > 1) Serial.printf(" | overshoot=%.1f %%", (vmax - fabsf(vA)) / fabsf(vA) * 100.0f);
  else Serial.printf(" | overshoot=-");
  Serial.printf(" | skip=%lu sw-pcnt=%ld | samples=%d\n", (unsigned long)(sk - revSkip0), swMinusPcnt, n);
  // trace: from 200 ms before the flip to 3 s after it (or the end), every 5 ms
  trFlip = revDone; trFrom = f - 200 < 0 ? 0 : f - 200; trTo = f + 3000 < n ? f + 3000 : n - 1; trI = trFrom; trMode = 0;
}

static void traceStep() {
  if (trI < 0) return;
  int lines = 0;
  while (trI <= trTo && lines < 8 && Serial.availableForWrite() > 64) {
    if (trMode == 0) {
      Serial.printf("V flip=%d t=%d pos=%d\n", trFlip, trI - revFlipIdx, revBuf[trI] - revBuf[revFlipIdx]);
      trI += 5;
    } else {
      int t = trI - trRef;
      Serial.printf("K %s t=%d pos=%d fl=%u\n", trName, t, revBuf[trI] - revBuf[trRef], (unsigned)revFlag[trI]);
      trI += t < 1000 ? 1 : 10;
    }
    lines++;
  }
  if (trI > trTo) trI = -1;
}

static void revStep() {
  if (revPhase == REV_OFF) return;
  uint32_t now = millis();
  int n = revN;
  float m;
  switch (revPhase) {
    case REV_RAMP:
      if (duty >= revDuty) { revStartCapture(); revPhase = REV_HOLD; revPhaseMs = now; }
      break;
    case REV_HOLD: {
      // The last flip's trace is still being printed from revBuf: capture only once it is done.
      if (trI >= 0) { revCapturing = false; revPhaseMs = now; break; }
      if (!revCapturing) { revStartCapture(); revPhaseMs = now; break; }
      uint32_t t = now - revPhaseMs;
      // steady AND moving (at least 1 count per 100 ms): a wheel still at rest is not "steady"
      bool st = t >= HOLD_MIN_MS && revSteady(n, m) && fabsf(m) >= 1.0f;
      if (st || t >= HOLD_MAX_MS) {
        revSteady(n, m);
        revVBefore = m; revSteadyBefore = st;
        revFlipIdx = n;
        if (dirRev) dirForward(); else dirReverse();
        revDone++;
        Serial.printf("# rev flip %d/%d -> dir=%c at sample %d\n", revDone, revFlips, dirRev ? 'R' : 'F', n);
        revPhase = REV_AFTER; revPhaseMs = now;
      }
      break;
    }
    case REV_AFTER: {
      uint32_t t = now - revPhaseMs;
      bool st = false;
      if (t >= AFTER_MIN_MS && revSteady(n, m)) st = (m > 0) != (revVBefore > 0) && fabsf(m) > 0.5f;
      if (st || t >= AFTER_MAX_MS || n >= REV_SAMPLES) {
        revSteady(n, m);
        revCapturing = false;
        revAnalyse("F", n, st, m);
        if (revDone >= revFlips) {
          target = 0; duty = 0; writeSpeed(0.0f);
          revPhase = REV_OFF;
          Serial.printf("# rev done: duty 0, dir=%c\n", dirRev ? 'R' : 'F');
        } else {
          revPhase = REV_HOLD; revPhaseMs = now;   // capture restarts once the trace is printed
        }
      }
      break;
    }
    default: break;
  }
}

// ---------------------------------------------------------------- stopcmp / brakerev (v1.5, task 54)
static int btRun = 0;                          // stopcmp: 0 = coast run, 1 = brake run
static float btDuty = 0, btVBefore = 0;
static bool btSteadyBefore = false;
static uint32_t btPhaseMs = 0, btHoldMs = 0;
static int btScan = 0, btLastChg = 0;
static const int BT_STILL_MS = 300;            // standstill: no count for this long
static const uint32_t BT_STOP_MAX_MS = 11000;  // the capture holds 12 s

static void btBegin(int kind, float d, uint32_t holdMs) {
  btKind = kind; btRun = 0; btDuty = d; btHoldMs = holdMs;
  target = d; btPhase = BT_RAMP; btPhaseMs = millis();
  if (kind) Serial.printf("# brakerev start duty=%.1f brake=%lu ms dir=%c\n", d, (unsigned long)holdMs, dirRev ? 'R' : 'F');
  else Serial.printf("# stopcmp start duty=%.1f dir=%c: coast run, then brake run\n", d, dirRev ? 'R' : 'F');
}

// stopcmp: the capture restarted at the cut, so revBuf[i] = counts since the cut and i = ms since the cut.
static void btAnalyseStop(int n, bool stopped) {
  int32_t sw; uint32_t sk;
  portENTER_CRITICAL(&mux); sw = swPos; sk = skipTot; portEXIT_CRITICAL(&mux);
  long swMinusPcnt = (long)((sw - revSw0) - (pcntPos() - revPos0));
  float vB = btVBefore * 10.0f;
  int s0 = vB > 0 ? 1 : (vB < 0 ? -1 : 0);
  int fin = n > 0 ? revBuf[n - 1] * s0 : 0;
  int peak = 0;
  for (int i = 0; i < n; i++) if (revBuf[i] * s0 > peak) peak = revBuf[i] * s0;
  int brakeMs = 0;
  for (int i = 0; i < n; i++) if (revFlag[i] & 1) brakeMs++;
  Serial.printf("B %s duty=%.1f dir=%c | v_before=%+.1f c/s (%+.3f t/s) steady=%s | t_stop=%d ms | counts=%d (%.3f turns) |"
                " peak=%d back=%d | stopped=%s | brake_on=%d ms | skip=%lu sw-pcnt=%ld | samples=%d\n",
                btRun ? "brake" : "coast", btDuty, dirRev ? 'R' : 'F', vB, vB / cpr, btSteadyBefore ? "yes" : "NO(timeout)",
                btLastChg, fin, fin / cpr, peak, peak - fin, stopped ? "yes" : "NO(capture end)", brakeMs,
                (unsigned long)(sk - revSkip0), swMinusPcnt, n);
  trMode = 1; trName = btRun ? "brake" : "coast"; trRef = 0; trFrom = 0;
  trTo = btLastChg + 100 < n ? btLastChg + 100 : n - 1; trI = trFrom;
}

static void btStep() {
  if (btPhase == BT_OFF) return;
  uint32_t now = millis();
  int n = revN;
  float m;
  switch (btPhase) {
    case BT_RAMP:
      if (duty >= btDuty) { btPhase = BT_HOLD; btPhaseMs = now; }
      break;
    case BT_HOLD: {
      if (trI >= 0) { revCapturing = false; btPhaseMs = now; break; }   // the last run's trace is still printing
      if (!revCapturing) { revStartCapture(); btPhaseMs = now; break; }
      uint32_t t = now - btPhaseMs;
      bool st = t >= HOLD_MIN_MS && revSteady(n, m) && fabsf(m) >= 1.0f;
      if (st || t >= HOLD_MAX_MS) {
        revSteady(n, m);
        btVBefore = m; btSteadyBefore = st;
        bool brk = btKind == 1 || btRun == 1;
        target = 0; duty = 0; writeSpeed(0.0f);          // the cut: duty 0 ...
        if (brk) brakeSet(true, nullptr);                // ... and the brake at the same instant
        if (btKind == 0) { revStartCapture(); btScan = 0; btLastChg = 0; }   // stopcmp: 12 s of capture from the cut
        else { revFlipIdx = n; revVBefore = m; revSteadyBefore = st; revDuty = btDuty; }
        Serial.printf("# %s cut: duty 0%s | v_before=%+.1f c/s steady=%s\n", btKind ? "brakerev" : "stopcmp",
                      brk ? " + BRAKE" : " (coast)", m * 10.0f, st ? "yes" : "NO(timeout)");
        btPhase = btKind == 0 ? BT_STOP : BT_BRAKEHOLD; btPhaseMs = now;
      }
      break;
    }
    case BT_STOP: {
      for (int i = btScan > 0 ? btScan : 1; i < n; i++) if (revBuf[i] != revBuf[i - 1]) btLastChg = i;
      btScan = n;
      bool still = n > BT_STILL_MS && n - btLastChg >= BT_STILL_MS;
      if (still || n >= REV_SAMPLES || now - btPhaseMs >= BT_STOP_MAX_MS) {
        revCapturing = false;
        if (brakeOn) brakeSet(false, nullptr);           // release only once stopped (or at the capture's end)
        btAnalyseStop(n, still);
        if (btRun == 0) {
          btRun = 1; target = btDuty; btPhase = BT_RAMP; btPhaseMs = now;
          Serial.println("# stopcmp: brake run next (same duty)");
        } else {
          btPhase = BT_OFF; target = 0; duty = 0; writeSpeed(0.0f);
          Serial.println("# stopcmp done: duty 0, brake off");
        }
      }
      break;
    }
    case BT_BRAKEHOLD:
      if (now - btPhaseMs >= btHoldMs) {
        brakeSet(false, nullptr);
        if (dirRev) dirForward(); else dirReverse();
        target = btDuty; duty = btDuty; writeSpeed(duty);  // straight back to the duty, as rev keeps it
        Serial.printf("# brakerev: brake off after %lu ms, dir=%c, duty %.1f\n", (unsigned long)btHoldMs, dirRev ? 'R' : 'F', btDuty);
        btPhase = BT_AFTER; btPhaseMs = now;
      }
      break;
    case BT_AFTER: {
      uint32_t t = now - btPhaseMs;
      bool st = false;
      if (t >= AFTER_MIN_MS && revSteady(n, m)) st = (m > 0) != (revVBefore > 0) && fabsf(m) > 0.5f;
      if (st || t >= AFTER_MAX_MS || n >= REV_SAMPLES) {
        revSteady(n, m);
        revCapturing = false;
        revDone = 1; revFlips = 1;
        revAnalyse("G", n, st, m);
        int f = revFlipIdx;
        trMode = 1; trName = "brakerev"; trRef = f; trFrom = f - 50 < 0 ? 0 : f - 50;
        trTo = f + 3000 < n ? f + 3000 : n - 1; trI = trFrom;
        target = 0; duty = 0; writeSpeed(0.0f);
        btPhase = BT_OFF;
        Serial.printf("# brakerev done: duty 0, brake off, dir=%c\n", dirRev ? 'R' : 'F');
      }
      break;
    }
    default: break;
  }
}

// ---------------------------------------------------------------- closed loop (v1.2, task 50)
// Sign convention: + = counts up = DIR R (clockwise from the fancy face); - = DIR F. Speeds inside: counts/s.
//
// Speed estimate (edge-timed): src/speedest.h (Task 91: moved there; the clock is read after the edge time, and the
// 1-count bound waits for a gap well past the usual interval).
static SpeedEst est;
static LoopGuard guard;                        // Task 91: the runaway rule (src/loopguard.h)
static float lpVm = 0, lpWin = 0;              // measured speed (counts/s), window used (ms)
// Task 59: vstat, the speed error against the loop's target at each control tick while a speed loop runs, and the
// longest gap between control ticks meanwhile (vstat start | vstat)
static bool vsOn = false;
static uint32_t vsN = 0, vsT0 = 0, vsLastUs = 0, vsGapMax = 0;
static double vsSum = 0, vsSq = 0;
static float vsMax = 0, vsTgt = 0;

static const uint32_t CTRL_US = 5000;           // 200 Hz
static const uint32_t LOG_EVERY = 4;            // L line every 4 ticks = 20 ms = 50 lines/s
static float lpVcmd = 0;                        // v mode: target, counts/s
static float lpVt = 0;                          // speed target in use, counts/s
static float lpPosT = 0, lpCenter = 0;          // pos/wig: target position, centre
static float lpPerr = 0;
static float wigAmp = 0; static uint32_t wigPeriodMs = 1000, wigT0 = 0; static int wigN = 10;
static float lpI = 0, lpOut = 0, lpOutW = 0;    // integrator (%), signed output before / after unlatch & flip hold
static int32_t lpSw0 = 0; static int lpPos0 = 0; static uint32_t lpSkip0 = 0;
static uint32_t lpSkRef = 0, lpSkRefMs = 0, lpStartMs = 0, lastFlipMs = 0;
static uint32_t lpFlips = 0, lpUnlatch = 0, lpDropped = 0, lpTick = 0;
static uint32_t hiSinceMs = 0, unlatchUntil = 0, capStallMs = 0, wrongMs = 0;
static float lpVprevAbs = 0; static uint32_t lpVchgMs = 0;   // v: |old target or speed| for 1.5 s after a change
static char lpFl[12];

// Task 91 TEST: bpt <period_ms> <duty %> [max ms]: with a USB v loop running, duty 0, then after 10 ms BRAKE pulses
// (duty % of each period) until the wheel is still for 100 ms or max ms (default 3000), or any command; a BP line
// (ms, speed counts/s, position) every 10 ms. Duty 0 = the coast-down to compare with. For finding the pulse periods
// the RioRand follows (Part 2). No pulses ever outlast it.
static uint8_t bptPh = 0;
static uint32_t bptT0 = 0, bptMax = 3000, bptPr = 0, bptStill = 0;
static float bptPct = 0, bptPer = 20, bptV0 = 0;
static int bptP0 = 0;
static void bptEnd(const char *why) {
  if (!bptPh) return;
  baApply(0, 0); bptPh = 0;
  Serial.printf("# bpt end (%s) after %lu ms: from %.0f to %.0f counts/s, %d counts since the cut; brake pulses off | t=%lu ms\n", why,
                (unsigned long)(millis() - bptT0), bptV0, lpVm, pcntPos() - bptP0, (unsigned long)millis());
}
static void bptStep(uint32_t now) {
  if (!bptPh) return;
  if (bptPh == 1 && now - bptT0 >= 10) {
    bptPh = 2; baApply(bptPct, bptPer);
    Serial.printf("# bpt: brake pulses %s (%.0f %% of %.0f ms) | t=%lu ms\n", bptPct > 0 ? "on" : "none (coast)", bptPct, bptPer, (unsigned long)now);
  }
  if (now - bptPr >= 10) { bptPr = now; Serial.printf("BP %lu %.1f %d\n", (unsigned long)now, lpVm, pcntPos()); }
  if (fabsf(lpVm) < 0.05f * cpr) { if (!bptStill) bptStill = now ? now : 1; else if (now - bptStill >= 100) { bptEnd("wheel still"); return; } }
  else bptStill = 0;
  if (now - bptT0 >= bptMax) bptEnd("time");
}
static void loopEnd(const char *why, bool fault) {
  LoopMode was = loopMode;
  loopMode = LOOP_OFF;
  lpI = 0; lpOut = 0; lpOutW = 0; lpVt = 0; lpVcmd = 0;
  target = 0; duty = 0; writeSpeed(0.0f);
  baApply(0, 0);                                 // Task 91: no BRAKE pulses without the loop (bpt)
  int32_t sw; uint32_t sk;
  portENTER_CRITICAL(&mux); sw = swPos; sk = skipTot; portEXIT_CRITICAL(&mux);
  long lost = (long)((sw - lpSw0) - (pcntPos() - lpPos0));
  if (fault) Serial.printf("# LOOP FAULT: %s: duty 0, loop off\n", why);
  else if (was != LOOP_OFF) Serial.printf("# loop off (%s) flips=%lu unlatch=%lu dropped=%lu lost=%ld skip=%lu pos=%d%s\n", why,
                                          (unsigned long)lpFlips, (unsigned long)lpUnlatch, (unsigned long)lpDropped,
                                          lost, (unsigned long)(sk - lpSkip0), pcntPos(), "");
}
// (faultWhy: defined above nodeFault, v2.8)
// v1.6 (task 56): duty above sgp % with the wheel under sgv turns/s for sgd ms -> stop as x, say why.
static void stallGuard(uint32_t nowMs) {
  static uint32_t since = 0;
  bool hot = gSgd > 0 && !brakeOn && dutyOut > gSgp && fabsf(lpVm) < gSgv * cpr;
  if (!hot) { since = 0; return; }
  if (since == 0) { since = nowMs ? nowMs : 1; return; }
  if (nowMs - since < (uint32_t)gSgd) return;
  float d = dutyOut, v = lpVm / cpr;
  since = 0;
  stopNow("stall guard");
  Serial.printf("# STALL GUARD: duty %.1f %% above %.1f with speed %.3f turns/s under %.2f for %.0f ms: duty 0, held until a new command\n",
                d, gSgp, v, gSgv, gSgd);
}

static void loopFault(const char *why) {
  stops.note(STOP_LOOP_FAULT);              // v2.8
  strncpy(faultWhy, why, sizeof faultWhy - 1); faultWhy[sizeof faultWhy - 1] = 0;
  Serial.printf("# loop flips=%lu unlatch=%lu dropped=%lu\n", (unsigned long)lpFlips, (unsigned long)lpUnlatch,
                (unsigned long)lpDropped);
  loopEnd(why, true);
  checkIdle("after loop fault");
  inputOnStop(why);                         // v2
}

static bool loopCanStart() {
  if (faultWhy[0]) { Serial.printf("# loop refused: LOOP FAULT latched (%s); check the power, then send clear\n", faultWhy); return false; }
  if (modeDac || !pwmOk) { Serial.printf("# loop refused: needs mode pwm with the PWM output ok (out=%s)\n", outWord()); return false; }
  if (target > 0 || duty > 0 || revPhase != REV_OFF || btPhase != BT_OFF) { Serial.println("# loop refused: start from duty 0"); return false; }
  if (brakeOn) { Serial.println("# loop refused: brake on (send brake off first)"); return false; }
  return true;
}
static void loopBegin(int mode) {   // int, not LoopMode: the Arduino prototype pass runs before the enum
  LoopMode m = (LoopMode)mode;
  lpI = 0; lpOut = 0; lpOutW = 0;
  lpFlips = 0; lpUnlatch = 0; lpDropped = 0; lpTick = 0;
  hiSinceMs = 0; unlatchUntil = 0; capStallMs = 0; wrongMs = 0;
  portENTER_CRITICAL(&mux); lpSw0 = swPos; lpSkRef = skipTot; lpSkip0 = skipTot; portEXIT_CRITICAL(&mux);
  lpPos0 = pcntPos();
  lpStartMs = millis(); lpSkRefMs = lpStartMs; lastFlipMs = 0;
  loopMode = m;
  Serial.printf("# loop %s start pos=%d cap=%.1f | cpr=%.0f kp=%.2f ki=%.2f kv=%.2f d0=%.2f kpp=%.2f vmax=%.2f pdz=%d slew=%.0f"
                " ilim=%.2f kb=%.1f kbe=%.3f lgp=%.2f lgd=%.0f lgw=%.0f\n",
                loopWord(), lpPos0, maxDuty(), cpr, gKp, gKi, gKv, gD0, gKpp, gVmax, gPdz, gSlew,
                gIlim, gKb, gKbe, gLgp, gLgd, gLgw);
}

static void loopStep() {
  static uint32_t next = 0;
  uint32_t nowUs = (uint32_t)esp_timer_get_time();
  if ((int32_t)(nowUs - next) < 0) return;
  next = nowUs + CTRL_US;
  int32_t sw; uint32_t te, sk;
  portENTER_CRITICAL(&mux); sw = swPos; te = lastEdgeUs; sk = skipTot; portEXIT_CRITICAL(&mux);
  uint32_t estUs = (uint32_t)esp_timer_get_time();   // Task 91: the clock AFTER the edge time (was nowUs, read before)
  bool moved = est.moved(sw);
  if (moved) est.push(sw, te);
  lpVm = est.est(estUs, lpWin);               // runs always, so it is warm when a loop starts
  if (loopMode == LOOP_OFF) { guard.idle(lpVm); return; }
  if (vsOn && loopMode == LOOP_V) {           // Task 59: vstat
    float e = (lpVm - lpVcmd) / cpr;
    vsN++; vsSum += e; vsSq += (double)e * e;
    if (fabsf(e) > vsMax) vsMax = fabsf(e);
    vsTgt = lpVcmd / cpr;
    if (vsLastUs && nowUs - vsLastUs > vsGapMax) vsGapMax = nowUs - vsLastUs;
    vsLastUs = nowUs;
  }

  const float dt = CTRL_US / 1e6f;
  uint32_t nowMs = millis();
  int pos = pcntPos();
  char *f = lpFl;

  // --- count checks first
  long lost = (long)((sw - lpSw0) - (pos - lpPos0));
  if (lost > 8 || lost < -8) {
    char b[80]; snprintf(b, sizeof b, "count lost (software - hardware = %ld counts)", lost); loopFault(b); return;
  }
  if (nowMs - lpSkRefMs >= 100) {
    if (sk - lpSkRef >= 3) {
      char b[80]; snprintf(b, sizeof b, "quadrature error burst (%lu skips in %lu ms)", (unsigned long)(sk - lpSkRef),
                           (unsigned long)(nowMs - lpSkRefMs));
      loopFault(b); return;
    }
    lpSkRef = sk; lpSkRefMs = nowMs;
  }

  // --- targets
  float vff = 0;
  bool hold = false;
  if (loopMode == LOOP_V) { lpVt = lpVcmd; lpPerr = 0; }
  else {
    if (loopMode == LOOP_WIG) {
      float tt = (nowMs - wigT0) / (float)wigPeriodMs;
      if (tt >= (float)wigN) {
        loopMode = LOOP_POS; lpPosT = lpCenter;
        Serial.printf("# wig done: holding %.0f\n", lpCenter);
      } else {
        float ph = 2.0f * (float)PI * tt;
        lpPosT = lpCenter + wigAmp * sinf(ph);
        vff = wigAmp * 2.0f * (float)PI * 1000.0f / (float)wigPeriodMs * cosf(ph);
      }
    }
    lpPerr = lpPosT - (float)pos;
    float vmaxc = gVmax * cpr;
    float vt = vff + gKpp * lpPerr;
    if (vt > vmaxc) vt = vmaxc;
    if (vt < -vmaxc) vt = -vmaxc;
    lpVt = vt;
    hold = loopMode == LOOP_POS && fabsf(lpPerr) <= (float)gPdz;
  }

  // --- speed loop: feed-forward + PI, in % duty above the dead band
  float lim = maxDuty() - gD0; if (lim < 0) lim = 0;
  float ilim = (gIlim > 0 && gIlim < lim) ? gIlim : lim;     // v1.3: integrator clamp
  float u = 0;
  if (hold) { lpI = 0; *f++ = 'Z'; }
  else if (loopMode == LOOP_V && lpVcmd == 0) { lpI = 0; }          // v 0: output 0
  else {
    float e = (lpVt - lpVm) / cpr;                                  // turns/s
    float base = gKv * lpVt / cpr + gKp * e;
    float trial = base + lpI + gKi * e * dt;
    bool sat = fabsf(trial) > lim && ((trial > 0) == (e > 0));      // no integrating further into saturation
    if (!sat) lpI += gKi * e * dt;
    // v1.3 bleed: a load came off (the error is against the stored integrator): let I decay at kb per second
    if (gKb > 0 && lpI != 0 && ((e > 0) != (lpI > 0)) && fabsf(e) > gKbe) {
      float k = gKb * dt; if (k > 1) k = 1;
      lpI -= lpI * k; *f++ = 'K';
    }
    if (lpI > ilim) lpI = ilim;
    if (lpI < -ilim) lpI = -ilim;
    u = base + lpI;
    // near zero: a small u against the target's sign would become a full d0 + |u| reverse kick and flip DIR
    // (task 50: 9 flicks at 0.02 turns/s). Output 0 instead; braking above 1 % stays.
    if (lpVt != 0 && u != 0 && ((u > 0) != (lpVt > 0)) && fabsf(u) < 1.0f) { u = 0; *f++ = 'B'; }
  }
  float out = 0;
  if (fabsf(u) >= 0.05f) out = (u > 0 ? 1.0f : -1.0f) * (gD0 + fabsf(u));
  float mx = maxDuty();
  if (out > mx) { out = mx; *f++ = 'S'; }
  if (out < -mx) { out = -mx; *f++ = 'S'; }

  // stalled for 2 s at half the cap or more: fault (a hand may stall it; the motor is not to sit stalled at
  // power). v1.3b: was "at the cap" (>= cap - 0.05), but the integrator stops short of the cap (task 51: 19.91 of 20
  // into a dead controller for 12 s, no fault).
  if (fabsf(out) >= 0.5f * mx && mx > 0 && fabsf(lpVm) < 0.03f * cpr) capStallMs += CTRL_US / 1000; else capStallMs = 0;
  if (capStallMs >= 2000) { loopFault("stalled at cap"); return; }

  // slew limit
  float ds = gSlew * dt;
  if (out > lpOut + ds) out = lpOut + ds;
  if (out < lpOut - ds) out = lpOut - ds;
  lpOut = out;

  // RioRand stall latch: >= lgp % for lgd ms with no count -> lgw ms at 0, then on again (v1.3: settable; lgd 0 = off)
  float ow = out;
  if (gLgd <= 0 || fabsf(out) < gLgp || moved) hiSinceMs = nowMs;
  if ((int32_t)(nowMs - unlatchUntil) < 0) { ow = 0; *f++ = 'L'; }
  else if (gLgd > 0 && nowMs - hiSinceMs >= (uint32_t)gLgd) {
    unlatchUntil = nowMs + (uint32_t)gLgw; hiSinceMs = nowMs + (uint32_t)gLgw; lpUnlatch++; ow = 0; *f++ = 'L';
  }

  // DIR: + = R, - = F; at most one flip per 20 ms (output 0 while it waits)
  if (ow != 0) {
    bool wantRev = ow > 0;
    if (wantRev != dirRev) {
      if (nowMs - lastFlipMs >= 20) { if (wantRev) dirReverse(); else dirForward(); lastFlipMs = nowMs; lpFlips++; }
      else { ow = 0; *f++ = 'D'; }
    }
  }
  lpOutW = ow;
  duty = fabsf(ow);
  writeSpeed(duty);

  // --- runaway / wrong direction
  float vref = fabsf(lpVcmd);
  if (loopMode == LOOP_V && nowMs - lpVchgMs < 1500 && lpVprevAbs > vref) vref = lpVprevAbs;   // a step down
  float vlim = loopMode == LOOP_V ? 3.0f * vref : 3.0f * gVmax * cpr;
  if (vlim < 0.15f * cpr) vlim = 0.15f * cpr;
  // Task 91: src/loopguard.h. Over the limit is a fault only if the node drives the wheel its way (A), it gains speed
  // not driven its way (B), or it holds its speed with no drive its way (C); coasting or braked down is not.
  // v2.12a: B and C wait until the loop has not driven the wheel's way for 300 ms (the RioRand answers late).
  char rr = guard.step(lpVm, est.counts, vlim, lpOutW);
  if (guard.excused) { *f++ = 'C'; }
  if (rr) {
    char b[120];
    snprintf(b, sizeof b, "runaway (speed %.0f counts/s, limit %.0f; %s)", lpVm, vlim,
             rr == 'A' ? "driven its way" : (rr == 'B' ? "gaining, not driven its way: encoder sign or controller?" : "held with no drive its way: controller?"));
    loopFault(b); return;
  }
  if (loopMode == LOOP_V && lpVcmd != 0 && nowMs - lpVchgMs >= 500) {   // 0.5 s grace after a change
    float sgn = lpVcmd > 0 ? 1.0f : -1.0f;
    float lim2 = 0.5f * fabsf(lpVcmd); if (lim2 < 20.0f) lim2 = 20.0f;
    if (lpVm * sgn < -lim2 && fabsf(lpOutW) >= 3.0f) wrongMs += CTRL_US / 1000; else wrongMs = 0;
    if (wrongMs >= 300) {
      char b[96]; snprintf(b, sizeof b, "wrong direction (speed %.0f counts/s against target %.0f): DIR not obeyed?", lpVm, lpVcmd);
      loopFault(b); return;
    }
  }

  // --- log line, 50/s; dropped (not blocked) if the serial buffer is short
  *f = 0;
  if (++lpTick % LOG_EVERY == 0) {
    if (Serial.availableForWrite() > 140) {
      Serial.printf("L %lu %s tg=%.1f v=%.1f w=%.0f p=%d pe=%.1f u=%+.2f I=%+.2f %c fl=%s\n",
                    (unsigned long)nowMs, loopWord(), lpVt, lpVm, lpWin, pos, lpPerr, lpOutW, lpI,
                    dirRev ? 'R' : 'F', lpFl[0] ? lpFl : "-");
    } else { lpDropped++; lpDroppedTotal++; }
  }
}

// ---------------------------------------------------------------- settings in flash (v1.3, task 51)
// One blob in NVS. ver and size must match, else the set is ignored and the defaults are used. The cap is never
// restored above CAP_BOOT_MAX: a restart always starts at the board's default cap or lower (v1.4b: S3 13, classic 20).
static const uint16_t SET_VER = 1;
static const float CAP_BOOT_MAX = CAP_DEFAULT;
// struct Settings is at the top of the file (the Arduino prototype pass needs it before any function).
static uint32_t setSaves = 0;

static void setDefaults() {   // v2: the built-in defaults are set C (cfgschema.h), cap as v1.6
  NodeCfg d; cfgDefaults(d);
  cpr = d.cpr; gKp = d.kp; gKi = d.ki; gKv = d.kv; gD0 = d.d0; gKpp = d.kpp; gVmax = d.vmax; gSlew = d.slew;
  gPdz = d.pdz; gIlim = d.ilim; gKb = d.kb; gKbe = d.kbe; gLgp = d.lgp; gLgd = d.lgd; gLgw = d.lgw; cap = CAP_DEFAULT; capHeldFrom = -1;
}
static void setToBlob(Settings &b) {
  memset(&b, 0, sizeof b);
  b.ver = SET_VER; b.size = sizeof(Settings); b.saves = setSaves;
  b.cpr = cpr; b.kp = gKp; b.ki = gKi; b.kv = gKv; b.d0 = gD0; b.kpp = gKpp; b.vmax = gVmax; b.slew = gSlew;
  b.cap = cap; b.ilim = gIlim; b.kb = gKb; b.kbe = gKbe; b.lgp = gLgp; b.lgd = gLgd; b.lgw = gLgw; b.pdz = gPdz;
}
static void setFromBlob(const Settings &b) {
  cpr = b.cpr; gKp = b.kp; gKi = b.ki; gKv = b.kv; gD0 = b.d0; gKpp = b.kpp; gVmax = b.vmax; gSlew = b.slew;
  gIlim = b.ilim; gKb = b.kb; gKbe = b.kbe; gLgp = b.lgp; gLgd = b.lgd; gLgw = b.lgw; gPdz = b.pdz;
  cap = b.cap > CAP_BOOT_MAX ? CAP_BOOT_MAX : (b.cap < 0 ? 0 : b.cap);   // never above the board default from flash
  setSaves = b.saves;
}
static bool setRangesOk(const Settings &b) {
  return b.cpr >= 100 && b.cpr <= 2000 && b.kp >= 0 && b.kp <= 200 && b.ki >= 0 && b.ki <= 2000 && b.kv >= 0 && b.kv <= 100
      && b.d0 >= 0 && b.d0 <= 10 && b.kpp >= 0 && b.kpp <= 100 && b.vmax >= 0 && b.vmax <= 3 && b.slew >= 10 && b.slew <= 10000
      && b.ilim >= 0 && b.ilim <= 40 && b.kb >= 0 && b.kb <= 200 && b.kbe >= 0 && b.kbe <= 1 && b.lgp >= 1 && b.lgp <= 20
      && b.lgd >= 0 && b.lgd <= 20000 && b.lgw >= 10 && b.lgw <= 500 && b.pdz >= 0 && b.pdz <= 20;
}
// Returns a word for the boot line / reply: "flash v1 (save #n)", or why the defaults are in use.
static const char *setLoad(char *why, size_t n) {
  Preferences pr;
  if (!pr.begin("nodetest", true)) { snprintf(why, n, "defaults (no saved set)"); return why; }
  Settings b;
  size_t got = pr.getBytesLength("set");
  if (got == 0) { pr.end(); snprintf(why, n, "defaults (no saved set)"); return why; }
  if (got != sizeof b) { pr.end(); snprintf(why, n, "defaults (saved set is %u bytes, expected %u)", (unsigned)got, (unsigned)sizeof b); return why; }
  pr.getBytes("set", &b, sizeof b);
  pr.end();
  if (b.ver != SET_VER || b.size != sizeof b) { snprintf(why, n, "defaults (saved set version %u, firmware wants %u)", b.ver, SET_VER); return why; }
  if (!setRangesOk(b)) { snprintf(why, n, "defaults (saved set has a value out of range)"); return why; }
  float savedCap = b.cap;
  setFromBlob(b);
  snprintf(why, n, "flash v%u (save #%lu)%s", b.ver, (unsigned long)b.saves, savedCap > CAP_BOOT_MAX ? (CAP_BOOT_MAX < 15 ? ", cap held to 13" : ", cap held to 20") : "");
  return why;
}
static bool setSave() {
  Preferences pr;
  if (!pr.begin("nodetest", false)) return false;
  setSaves++;
  Settings b; setToBlob(b);
  size_t w = pr.putBytes("set", &b, sizeof b);
  pr.end();
  if (w != sizeof b) { setSaves--; return false; }
  return true;
}
static bool setErase() {
  Preferences pr;
  if (!pr.begin("nodetest", false)) return false;
  bool ok = pr.remove("set");
  pr.end();
  return ok;
}
static char setWhy[96] = "defaults";
static void v2SetupSettings(); static void v2SetupInputs(); static bool v2WifiRefuse(const char *s); static void v2WifiSetup();
static bool v2Save(); static void v2Load(); static void v2Defaults(); static bool v2Erase();   // v2_cfg.ino
static bool v2Command(char *s);         // v2 commands (cfg, preset, sim, inject, wifi, enctest); v2_cfg.ino
static bool v2Refuse(const char *s);    // v2: motion commands refused while pot / ibus owns the wheel

// ---------------------------------------------------------------- commands
static bool loopCmd(const char *s, const char *w) {   // "w <args>"
  size_t n = strlen(w);
  return !strncmp(s, w, n) && s[n] == ' ';
}
static bool handleLoopCmd(char *s) {   // true if s was a v1.2 loop / gain command
  float x = 0;
  if (loopCmd(s, "v")) {
    if (sscanf(s + 2, "%f", &x) != 1 || fabsf(x) > vLimit()) { Serial.printf("# v: usage v <turns/s, signed, |v| <= %g>\n", vLimit()); return true; }
    if (loopMode == LOOP_POS || loopMode == LOOP_WIG) { Serial.println("# v refused: in pos/wig mode, x first"); return true; }
    if (loopMode == LOOP_OFF) { if (!loopCanStart()) return true; loopBegin(LOOP_V); }
    lpVprevAbs = fabsf(lpVcmd) > fabsf(lpVm) ? fabsf(lpVcmd) : fabsf(lpVm);
    lpVchgMs = millis();
    lpVcmd = x * cpr;
    Serial.printf("# v %+.3f turns/s = %+.1f counts/s\n", x, lpVcmd);
    return true;
  }
  if (loopCmd(s, "pos")) {
    if (sscanf(s + 4, "%f", &x) != 1 || fabsf(x) > 10000) { Serial.println("# pos: usage pos <counts from here>"); return true; }
    if (loopMode == LOOP_V) { Serial.println("# pos refused: in v mode, x first"); return true; }
    bool start = loopMode == LOOP_OFF;
    if (start && !loopCanStart()) return true;
    float here = (float)pcntPos();
    lpPosT = here + x; lpCenter = lpPosT;
    if (start) loopBegin(LOOP_POS); else { loopMode = LOOP_POS; lpI = 0; }
    Serial.printf("# pos hold at %.0f (here %.0f %+.0f)\n", lpPosT, here, x);
    return true;
  }
  if (loopCmd(s, "wig")) {
    float a = 0, per = 0; int n = 10;
    int got = sscanf(s + 4, "%f %f %d", &a, &per, &n);
    if (got < 2 || a < 1 || a > 400 || per < 100 || per > 20000 || n < 1 || n > 200) {
      Serial.println("# wig: usage wig <amp counts 1..400> <period ms 100..20000> [n 1..200, default 10]"); return true;
    }
    if (loopMode == LOOP_V) { Serial.println("# wig refused: in v mode, x first"); return true; }
    bool start = loopMode == LOOP_OFF;
    if (start && !loopCanStart()) return true;
    lpCenter = start ? (float)pcntPos() : lpCenter;
    lpPosT = lpCenter;
    wigAmp = a; wigPeriodMs = (uint32_t)per; wigN = n; wigT0 = millis();
    if (start) loopBegin(LOOP_WIG); else { loopMode = LOOP_WIG; lpI = 0; }
    Serial.printf("# wig amp=%.0f counts period=%lu ms n=%d about %.0f (peak speed %.1f counts/s)\n", a,
                  (unsigned long)wigPeriodMs, wigN, lpCenter, a * 2.0f * (float)PI * 1000.0f / per);
    return true;
  }
  struct G { const char *w; float *p; float lo, hi; };
  G g[] = { {"kpp", &gKpp, 0, 100}, {"kp", &gKp, 0, 200}, {"ki", &gKi, 0, 2000}, {"kv", &gKv, 0, 100},
            {"d0", &gD0, 0, 10}, {"vmax", &gVmax, 0, vLimit()}, {"slew", &gSlew, 10, 10000},
            {"ilim", &gIlim, 0, 40}, {"kbe", &gKbe, 0, 1}, {"kb", &gKb, 0, 200},       // v1.3; kbe before kb
            {"lgp", &gLgp, 1, 20}, {"lgd", &gLgd, 0, 20000}, {"lgw", &gLgw, 10, 500},
            {"sgp", &gSgp, 1, 100}, {"sgv", &gSgv, 0, 3}, {"sgd", &gSgd, 0, 20000} };   // v1.6 stall guard
  for (auto &e : g) {
    if (loopCmd(s, e.w)) {
      if (sscanf(s + strlen(e.w) + 1, "%f", &x) != 1 || x < e.lo || x > e.hi) {
        Serial.printf("# %s: range %g..%g\n", e.w, e.lo, e.hi); return true;
      }
      *e.p = x;
      Serial.printf("# %s %.3f\n", e.w, x);
      return true;
    }
  }
  if (loopCmd(s, "pdz")) {
    int n = atoi(s + 4);
    if (n < 0 || n > 20) { Serial.println("# pdz: range 0..20"); return true; }
    gPdz = n; Serial.printf("# pdz %d\n", gPdz); return true;
  }
  if (loopCmd(s, "cpr")) {
    int n = atoi(s + 4);
    if (loopMode != LOOP_OFF) { Serial.println("# cpr: loop off first"); return true; }
    if (n < 100 || n > 2000) { Serial.println("# cpr: range 100..2000"); return true; }
    cpr = n; Serial.printf("# cpr %.0f\n", cpr); return true;
  }
  if (!strcmp(s, "ftest q") || !strcmp(s, "ftest c")) {   // v1.2 test only: inject a quadrature burst / a count jump
    if (loopMode == LOOP_OFF) { Serial.println("# ftest: only with a loop running"); return true; }
    portENTER_CRITICAL(&mux);
    if (s[6] == 'q') skipTot += 5; else swPos += 20;
    portEXIT_CRITICAL(&mux);
    Serial.printf("# ftest %c injected\n", s[6]);
    return true;
  }
  return false;
}

static void handleLine(char *s) {
  lpdNoteCmd(s);                                       // Task 60: shown with a long loop() pass
  while (*s == ' ') s++;
  char *end = s + strlen(s);
  while (end > s && end[-1] == ' ') *--end = 0;
  uint32_t now = millis();
  if (*s == 0 || !strcmp(s, "x") || !strcmp(s, "X")) { stopNow("x"); return; }
  if (lineFeedsWatchdog(s)) { cmdWd.feed(now); hoFeed(now); }   // v2.8: k and the motion commands only; v2.11: the handover too
  if (!strcmp(s, "k")) return;
  if (!strcmp(s, "id")) { v2IdCmd(); return; }   // v2.8: every mode, no side effects, never stops the wheel
  if (!strcmp(s, "usbstat")) { usbStatCmd(); return; }   // v2.10: USB line counters, every mode, no side effects
  // v2.11: while motor measure runs only s, r and motor result are taken; anything else stops it (as rev)
  if (mmOn && strcmp(s, "s") && strcmp(s, "r") && strcmp(s, "motor result")) { stopNow("motor measure stopped by a command"); return; }
  if (v2WifiRefuse(s)) return;             // v2: motion refused in setup mode / during enctest
  if (v2Command(s)) return;                // v2
  if (v2Refuse(s)) return;                 // v2
  if (bptPh && strcmp(s, "s") && strcmp(s, "r")) { stopNow("bpt stopped by a command"); return; }   // Task 91
  if (!strncmp(s, "bpt ", 4)) {                                  // Task 91 TEST: brake pulse test
    float per = 0, pc = -1; int mx = 3000;
    int got = sscanf(s + 4, "%f %f %d", &per, &pc, &mx);
    if (got < 2 || per < 1 || per > 200 || pc < 0 || pc > 100 || mx < 100 || mx > 10000) {
      Serial.println("# bpt: usage bpt <period ms 1..200> <duty % 0..100> [max ms 100..10000]"); return;
    }
    if (PIN_BRAKE < 0) { Serial.println("# bpt refused: no BRAKE pin on this board"); return; }
    if (inMode != 0 || loopMode != LOOP_V || brakeOn) { Serial.println("# bpt refused: only with a USB v loop running (serial mode), brake off"); return; }
    bptV0 = lpVm; bptP0 = pcntPos(); bptPct = pc; bptPer = per; bptMax = (uint32_t)mx;
    loopEnd("bpt: duty 0, then brake pulses", false);
    bptT0 = millis(); bptPr = 0; bptStill = 0; bptPh = 1;
    Serial.printf("# bpt: duty 0 at %.0f counts/s; brake pulses %.0f %% of %.0f ms from 10 ms on, until still or %d ms (x ends it) | t=%lu ms\n",
                  bptV0, pc, per, mx, (unsigned long)bptT0);
    return;
  }
  if (!strncmp(s, "brake", 5) && (s[5] == ' ' || s[5] == 0)) {   // v1.5: taken at any time; stops everything first
    if (PIN_BRAKE < 0) { Serial.println("# brake: no BRAKE pin on this board"); return; }
    const char *a = s + 5;
    while (*a == ' ') a++;
    if (!strcmp(a, "on")) { stopNow("brake on"); brakeSet(true, "on"); return; }
    if (!strcmp(a, "off")) { stopNow("brake off"); brakeSet(false, "off"); return; }
    int ms = atoi(a);
    if (isdigit((unsigned char)a[0]) && ms >= 1 && ms <= 10000) {
      stopNow("brake"); brakeSet(true, "timed"); brakeOffAtMs = now + ms;
      Serial.printf("# brake off in %d ms\n", ms);
      return;
    }
    Serial.println("# brake: usage brake on | brake off | brake <ms 1..10000>");
    return;
  }
  if (revPhase != REV_OFF && strcmp(s, "s") && strcmp(s, "r")) { stopNow("rev stopped by a command"); return; }
  if (btPhase != BT_OFF && strcmp(s, "s") && strcmp(s, "r")) { stopNow("stopped by a command"); return; }
  // v1.2: while a loop runs only s, r, cap and the loop / gain commands are taken; anything else stops it.
  if (loopMode != LOOP_OFF && inMode == 0) {   // v2: only a loop the serial mode runs
    if (handleLoopCmd(s)) return;
    if (strcmp(s, "s") && strcmp(s, "r") && strncmp(s, "cap", 3)) { stopNow("loop stopped by a command"); return; }
  } else if (handleLoopCmd(s)) return;
  if (!strcmp(s, "save") || !strcmp(s, "load") || !strcmp(s, "defaults") || !strcmp(s, "erase")) {   // v1.3
    if (target > 0 || duty > 0 || loopMode != LOOP_OFF || revPhase != REV_OFF || btPhase != BT_OFF) { Serial.printf("# %s: loop off and duty 0 first\n", s); return; }
    // v2: the settings file (v2_cfg.ino) instead of the NVS blob; the replies as v1.6
    if (!strcmp(s, "save")) {
      if (v2Save()) Serial.printf("# saved: set v%u, save #%lu (cap stored %.1f; a boot restores %s)\n", (unsigned)CFG_SCHEMA, (unsigned long)setSaves,
                                  capToSave(cap, capHeldFrom), unlockOn() ? "it (speed unlock on)" : "at most 13");   // Task 90
      else Serial.println("# save FAILED (settings file)");
    } else if (!strcmp(s, "load")) {
      v2Load();
      Serial.printf("# load: %s\n", setWhy);
    } else if (!strcmp(s, "defaults")) {
      v2Defaults(); setSource = "defaults (by command; flash unchanged)";
      Serial.println("# defaults set (flash unchanged; save to store them)");
    } else {
      Serial.printf("# erase: %s (settings in use unchanged)\n", v2Erase() ? "saved set removed" : "nothing removed");
    }
    printStatus();
    return;
  }
  if (!strcmp(s, "clear")) {   // v1.3b: lift a latched loop fault
    if (faultWhy[0]) { Serial.printf("# fault cleared (was: %s)\n", faultWhy); faultWhy[0] = 0; }
    else Serial.println("# clear: no fault latched");
    return;
  }
  if (!strcmp(s, "dir f") || !strcmp(s, "dir r")) {
    if (target > 0 || duty > 0) { Serial.println("# dir: set duty 0 first"); return; }
    if (s[4] == 'r') dirReverse(); else dirForward();
#if NODE_DIR_DRIVEN
    {
      int lv = gpio_get_level((gpio_num_t)PIN_DIR);              // v1.4: read back the driven level
      Serial.printf("# dir=%c pos=%d | GPIO%d reads %s%s\n", dirRev ? 'R' : 'F', pcntPos(), PIN_DIR,
                    lv ? "HIGH" : "LOW", (lv != (dirRev ? 0 : 1)) ? " -- READBACK MISMATCH" : " (as driven)");
    }
#else
    Serial.printf("# dir=%c pos=%d\n", dirRev ? 'R' : 'F', pcntPos());
#endif
    return;
  }
  if (!strncmp(s, "rev ", 4)) {
    float d = 0; int n = 1;
    int got = sscanf(s + 4, "%f %d", &d, &n);
    if (got < 1 || d <= 0 || n < 1 || n > 10) { Serial.println("# rev: usage rev <duty> [n 1..10]"); return; }
    if (target > 0 || duty > 0) { Serial.println("# rev refused: start from duty 0"); return; }
    if (modeDac || !pwmOk) { Serial.println("# rev refused: needs mode pwm with the PWM output ok"); return; }
    if (d > maxDuty()) { Serial.printf("# rev refused: %.1f is above the cap %.1f\n", d, maxDuty()); return; }
    if (brakeOn) { Serial.println("# rev refused: brake on (send brake off first)"); return; }
    revBegin(d, n);
    return;
  }
  if (!strncmp(s, "stopcmp ", 8) || !strncmp(s, "brakerev ", 9)) {   // v1.5
    bool br = s[0] == 'b';
    float d = 0; int ms = 0;
    int got = sscanf(s + (br ? 9 : 8), "%f %d", &d, &ms);
    if (got < 1 || d <= 0 || (br && (got < 2 || ms < 1 || ms > 5000))) {
      Serial.println(br ? "# brakerev: usage brakerev <duty> <brake ms 1..5000>" : "# stopcmp: usage stopcmp <duty>"); return;
    }
    if (PIN_BRAKE < 0) { Serial.println("# refused: no BRAKE pin on this board"); return; }
    if (target > 0 || duty > 0 || loopMode != LOOP_OFF) { Serial.println("# refused: start from duty 0, loop off"); return; }
    if (modeDac || !pwmOk) { Serial.println("# refused: needs mode pwm with the PWM output ok"); return; }
    if (brakeOn) { Serial.println("# refused: brake on (send brake off first)"); return; }
    if (d > maxDuty()) { Serial.printf("# refused: %.1f is above the cap %.1f\n", d, maxDuty()); return; }
    btBegin(br ? 1 : 0, d, (uint32_t)ms);
    return;
  }
  if (!strncmp(s, "brakep ", 7)) {   // v1.5 TEST ONLY: speed asked for with the brake on
    float v = atof(s + 7);
    if (!brakeOn) { Serial.println("# brakep refused: only with the brake ON (it tests whether the brake overrides speed)"); return; }
    if (v < 0 || v > 5.0f || v > maxDuty()) { Serial.println("# brakep: range 0..5 % (and within the cap)"); return; }
    if (modeDac || !pwmOk) { Serial.println("# brakep refused: needs mode pwm with the PWM output ok"); return; }
    brakeOverride = v > 0; target = v;
    Serial.printf("# brakep: target %.1f WITH THE BRAKE ON (test only; x ends it)\n", v);
    return;
  }
  if (s[0] == 'p' && (s[1] == ' ' || isdigit((unsigned char)s[1]))) {
    float v = atof(s + 1);
    if (v < 0) v = 0;
    if (v > 0 && brakeOn) { Serial.printf("# refused p %.1f: brake on (send brake off first)\n", v); target = 0; return; }
    if (v > 0 && !modeDac && !pwmOk) {
      Serial.printf("# refused p %.1f: PWM output %s, speed stays 0\n", v, outWord());
      target = 0;
      return;
    }
    if (v > maxDuty()) { Serial.printf("# clipped %.1f to %.1f\n", v, maxDuty()); v = maxDuty(); }
    target = v;
    Serial.printf("# target %.1f\n", target);
    return;
  }
  if (!strncmp(s, "cap", 3)) {
    float v = atof(s + 3);
    if (v < 0) v = 0;
    if (v > 100) v = 100;
    cap = v; capHeldFrom = -1;          // Task 90: a cap set by hand ends the boot's hold
    if (target > maxDuty()) target = maxDuty();
    if (duty > maxDuty()) { duty = maxDuty(); writeSpeed(duty); }
    Serial.printf("# cap %.1f\n", cap);
    return;
  }
  if (!strcmp(s, "mode dac") || !strcmp(s, "mode pwm")) {
    if (target > 0 || duty > 0) { Serial.println("# mode: set duty 0 first"); return; }
#if NODE_HAS_DAC
    setMode(s[5] == 'd');
#else
    if (s[5] == 'd') Serial.println("# mode dac: no DAC on " NODE_CHIP ", pwm only");
#endif
    printStatus();
    return;
  }
  if (!strcmp(s, "s")) printStatus();
  else if (!strcmp(s, "z")) { zeroAll(); Serial.println("# zeroed"); }
  else if (!strcmp(s, "r")) printSummary();
  else if (!strcmp(s, "t")) { tuning = !tuning; Serial.printf("# tuning %s\n", tuning ? "on" : "off"); }
  else if (!strcmp(s, "e")) {
    portENTER_CRITICAL(&mux); edgeLog = !edgeLog; ringHead = ringTail = 0; portEXIT_CRITICAL(&mux);
    Serial.printf("# edge log %s\n", edgeLog ? "on" : "off");
  }
  else if (!strcmp(s, "meas")) measure();
  else if (!strcmp(s, "faulttest")) {      // v1.1 test only (battery off): 50 % into LEDC behind the firmware's back
    if (modeDac || !pwmOk || duty > 0 || target > 0) { Serial.println("# faulttest: needs mode pwm, PWM ok, duty 0"); return; }
    ledcWrite(PIN_SPEED, 1u << (PWM_BITS - 1));   // dutyOut stays 0: the firmware still believes duty 0
    Serial.println("# faulttest: LEDC set to 50 % with duty 0");
    checkIdle("faulttest");
  }
  else if (!strcmp(s, "R") || !strcmp(s, "panic") || !strcmp(s, "wdt") || !strcmp(s, "iwdt")) restartTest(s);
  else Serial.printf("# ? %s\n", s);
}

static bool v2ImportChar(int c);   // v2: cfg import takes raw characters while active
static void readSerial() {
  static char buf[160];                      // v2: 48 -> 160 (cfg set with text values)
  static int n = 0, lastEol = 0;
  while (Serial.available()) {
    int c = Serial.read();
    if (v2ImportChar(c)) continue;
    if (c == '\r' || c == '\n') {
      if (n == 0 && lastEol && c != lastEol) { lastEol = 0; continue; }   // second half of CR LF
      lastEol = c; buf[n] = 0; handleLine(buf); n = 0;
      stopsUpdate();                         // v2.8: a stop and a new start in one burst are two episodes
    } else {
      lastEol = 0;
      if (n < (int)sizeof buf - 1) buf[n++] = (char)c;
    }
  }
}

// Report line: rate over the interval, beam-clear share per channel over the interval.
static void report(uint32_t ms, uint32_t dtMs) {
  static int lastPos = 0;
  static uint64_t hi0[2] = {0, 0}, lo0[2] = {0, 0};
  int pos = pcntPos();
  float cps = (float)(pos - lastPos) * 1000.0f / (float)dtMs;
  lastPos = pos;
  Stats t[2];
  portENTER_CRITICAL(&mux);
  copyStats(t[0], tot[0]); copyStats(t[1], tot[1]);
  portEXIT_CRITICAL(&mux);
  char d[2][8];
  for (int c = 0; c < 2; c++) {
    if (t[c].hiUs < hi0[c] || t[c].loUs < lo0[c]) { hi0[c] = 0; lo0[c] = 0; }   // after z
    fmtDuty(d[c], sizeof d[c], t[c].hiUs - hi0[c], t[c].loUs - lo0[c]);
    hi0[c] = t[c].hiUs; lo0[c] = t[c].loUs;
  }
  char line[400];                           // v2.9: built first, then sent whole (about 210-250 bytes)
  int k = snprintf(line, sizeof line, "R ms=%lu duty=%.1f tgt=%.1f cap=%.1f pos=%d cps=%.0f tps=%.2f | A e=%lu d=%s | B e=%lu d=%s | out=%s rst=%s boot=%lu dir=%c brk=%d in=%s sim=%d flt=%d stop=%d stops=%lu",
                (unsigned long)ms, duty, target, cap, pos, cps, cps / cpr,
                (unsigned long)t[0].edges, d[0], (unsigned long)t[1].edges, d[1], outWord(), resetReason(rr),
                (unsigned long)bootCount, dirRev ? 'R' : 'F', brakeOn ? 1 : 0, inWord(), simOn ? 1 : 0,
                nodeFault(), stops.last, (unsigned long)stops.count);
  if (k < 0 || k >= (int)sizeof line - 2) return;
  k += v2DriveTail(line + k, sizeof line - 1 - k);     // v2.9: vt= en= arm= ph= rx= rxsame= (v2_input.ino)
  if (k > (int)sizeof line - 2) return;                // never a cut line
  line[k++] = '\n';
  usbWhole(line, k);
}

void setup() {
  readSpeedPinAtBoot();                    // read only (item 4): what the restart left on the speed pin
#if NODE_HAS_DAC
  dacWrite(PIN_SPEED, 0); dutyOut = 0.0f;  // FIRST drive: dac mode, 0 V from the first moment (as v0)
#else
  speedPinLow(); dutyOut = 0.0f;           // FIRST drive: plain GPIO output, low
#endif
  brakeInit();                             // v1.5: BRAKE pin driven LOW (off) before anything else
  bootSpeed.lowUs = esp_timer_get_time();
  periph_module_reset(PERIPH_LEDC_MODULE); // v1.1: clear any PWM a restart left in the LEDC registers (task 49)
  dirInit();                               // v1.1: forward (classic: input, no pulls; v1.4 S3: driven high)

  rr = esp_reset_reason();
  if (rr == ESP_RST_POWERON || bootMagic != 0x4E4F4445) { bootMagic = 0x4E4F4445; bootCount = 0; }
  bootCount++;

  Serial.setTxBufferSize(USB_TX_RING);     // v1.1: V trace lines go out without blocking the loop. v2.9: on the S3's
                                           // USB (HWCDC) too, before begin(): the core's 256 bytes tore every line longer
                                           // than that (Task 83's `s` lines; v2.9's R line is about 210-250)
  Serial.begin(115200);
#if ARDUINO_USB_CDC_ON_BOOT
  Serial.setTxTimeoutMs(USB_TX_TIMEOUT_MS);   // v2.10b: was 0 (see src/nodeiface.h)
#endif
  Serial.printf("# BOOT %s %s | reset %s | boot %lu | speed pin GPIO%d before setup drove it: %s (%lu of %lu samples high), "
                "output %s, out signal %lu%s | driven low %lld us after start | LEDC module reset\n",
                VERSION, NODE_CHIP, resetReason(rr), (unsigned long)bootCount, PIN_SPEED, bootSpeedWord(),
                (unsigned long)bootSpeed.hi, (unsigned long)bootSpeed.n, bootSpeed.oe ? "ON" : "off",
                (unsigned long)bootSpeed.outsel, bootSpeed.outsel == SIG_GPIO_OUT_IDX ? " (plain GPIO)" : " (a peripheral)",
                (long long)bootSpeed.lowUs);

  setDefaults();                           // v2: set C; then the settings file (or the v1 NVS set, imported once)
  v2SetupSettings();

  pinMode(PIN_A, INPUT_PULLUP);
  pinMode(PIN_B, INPUT_PULLUP);
  bool ok = setupPcnt();
  zeroAll();
  attachInterrupt(PIN_A, onA, CHANGE);
  attachInterrupt(PIN_B, onB, CHANGE);
#if !NODE_HAS_DAC
  attachPwm();                             // S3 boots in pwm mode, at duty 0
#endif
  delay(300);
  Serial.printf("# %s %s A=GPIO%d B=GPIO%d cpr=%d pcnt=%s | speed GPIO%d mode=%s pwm %lu Hz %u bits on %s: %s | "
                "DIR GPIO%d dir=%c (" DIR_WORD ", reads %s) BRAKE GPIO%d %s | cap=%.0f ramp=%.0f%%/s watchdog=%lums\n",
                VERSION, NODE_CHIP, PIN_A, PIN_B, (int)cpr, ok ? "ok" : "FAILED", PIN_SPEED,
                modeDac ? "dac" : "pwm", (unsigned long)PWM_HZ, PWM_BITS, PWM_CLK_NAME,
                modeDac ? "not attached (dac mode)" : (pwmOk ? "ok" : (clkOk ? "FAILED (ledcAttach)" : "FAILED (clock source and ledcAttach)")),
                PIN_DIR, dirRev ? 'R' : 'F', gpio_get_level((gpio_num_t)PIN_DIR) ? "high" : "low", PIN_BRAKE,
                PIN_BRAKE < 0 ? "none" : (gpio_get_level((gpio_num_t)PIN_BRAKE) ? "HIGH (ON!)" : "driven low (off)"), cap, RAMP_PER_S, (unsigned long)WATCHDOG_MS);
  Serial.printf("# settings: %s | cpr=%.0f kp=%.2f ki=%.2f kv=%.2f d0=%.2f kpp=%.2f vmax=%.2f pdz=%d slew=%.0f cap=%.1f"
                " ilim=%.2f kb=%.1f kbe=%.3f lgp=%.2f lgd=%.0f lgw=%.0f\n", setSource, cpr, gKp, gKi, gKv, gD0, gKpp, gVmax,
                gPdz, gSlew, cap, gIlim, gKb, gKbe, gLgp, gLgd, gLgw);
  v2SetupInputs();                         // v2: sim timer, the input mode from the settings, safe start
  v2WifiSetup();                           // v2: chip ID, BOOT button; setup mode stays off
  esp_timer_create_args_t ta = {};
  ta.callback = revSample;
  ta.name = "rev";
  if (esp_timer_create(&ta, &revTimer) == ESP_OK) esp_timer_start_periodic(revTimer, 1000);
  else Serial.println("# rev sampler FAILED (esp_timer)");
  cmdWd.feed(millis());
}

void loop() {
  static uint32_t lastLoop = millis(), nextTick = 0, lastRep = 0;
  lpdBegin();
  readSerial();
  lpdMark("serial");
  uint32_t now = millis();

  // v2: serial mode only; Task 59: the page drive has its own heartbeat; v2.11: so has a motor measure from the page
  if (inMode == 0 && wdMode == WD_OFF && !(mmOn && mmBy == 2) &&
      cmdWd.trips(now, target > 0 || duty > 0 || loopMode != LOOP_OFF || mmOn)) stopNow("watchdog");
  mmLoop(now);                                         // v2.11: motor measure sets the target, DIR and BRAKE
  bptStep(now);                                        // Task 91: brake pulse test
  if (!modeDac && !pwmOk) {                            // no PWM: never above 0
    target = 0; duty = 0;
    if (loopMode != LOOP_OFF) { stops.note(STOP_OUTPUT); loopEnd("PWM output not ok", true); }
  }

  float dt = (now - lastLoop) / 1000.0f;
  lastLoop = now;
  if (brakeOffAtMs && (int32_t)(now - brakeOffAtMs) >= 0) brakeSet(false, "timed release");   // v1.5
  if (brakeOn && !brakeOverride) { target = 0; duty = 0; }   // v1.5: brake on = duty 0 (brakep test excepted)
  if (loopMode == LOOP_OFF) {                          // p and rev: ramped; the loop writes its own output
    if (target > maxDuty()) target = maxDuty();
    if (duty < target) { duty += RAMP_PER_S * dt; if (duty > target) duty = target; }
    else if (duty > target) duty = target;
    writeSpeed(duty);
  }
  lpdMark("top");
  loopStep();                                          // v1.2: speed estimate always; control when a loop runs
  lpdMark("loopstep");
  v2Loop(now);                                         // v2: inputs (pot / ibus / inject), drive control, wifi
  lpdMark("drive");

  revStep();
  btStep();                                            // v1.5
  stallGuard(now);                                     // v1.6
  traceStep();
  checkPassEnd();
  drainEdgeLog();
  lpdMark("steps");
  if ((int32_t)(now - nextTick) >= 0) { nextTick = now + TICK_MS; tick(); }
  lpdMark("tick");

  static uint32_t nextIdleCheck = 0;
  if (target == 0 && duty == 0 && revPhase == REV_OFF && btPhase == BT_OFF && loopMode == LOOP_OFF && (int32_t)(now - nextIdleCheck) >= 0) {
    nextIdleCheck = now + 1000;
    checkIdle("idle check");
  }
  bool busy = target > 0 || duty > 0 || passActive || btPhase != BT_OFF;
  uint32_t repEvery = loopMode != LOOP_OFF ? 500 : (busy ? REPORT_MS : IDLE_REPORT_MS);   // v1.2: L lines carry the loop
  if (now - lastRep >= repEvery) {
    report(now, now - lastRep ? now - lastRep : 1);
    lastRep = now;
  }
  { static uint32_t nextWatch = 0; if ((int32_t)(now - nextWatch) >= 0) { nextWatch = now + 50; usbWatch(); } }   // v2.9; v2.10 no purge
  lpdMark("report");
  stopsUpdate();                                       // v2.8
  delay(1);
  lpdMark("delay1");
}
