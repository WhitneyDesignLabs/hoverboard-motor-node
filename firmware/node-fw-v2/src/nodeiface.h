// nodeiface.h -- Task 82 (v2.8): the parts of the node interface (NODE-INTERFACE.md version 2) that a controller reads
// as numbers or that decide when the wheel stops, as plain C++ so the firmware and tests/host_tests.cpp share them:
//   - which USB lines feed the 1 s command watchdog (motion and k only, no longer any line);
//   - the latched fault code and the stop-reason code, from the texts the firmware already prints (the words stay);
//   - the stop log: the reason for the last stop and a stop counter since boot;
//   - the one-line answer to "id".
// The code numbers are part of the interface: never renumber one. Add new codes, and a row in NODE-INTERFACE.md.
// Task 84 (v2.9, interface version 3): the drive and radio state at the end of the R line (vt= en= arm= ph= rx=
// rxsame=), the rx= word from the radio link check (ibus.h), and the rule that status lines go to USB whole or not at
// all (WholeLines, below).
// Task 89 (v2.11, interface version 4): src= at the end of the R line (the radio-to-USB handover), unlock= at the end
// of id, the channel line C (radio mode), stop codes 18 (handover) and 19 (motor measure stopped on a finding).
#pragma once
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "ibus.h"
#include "drivectl.h"

static const int NODE_IFACE_VERSION = 5;   // Task 91: ramps as seconds, brake to stop, the runaway rule

// ---------------------------------------------------------------- latched fault codes (flt=)
enum {
  FLT_NONE = 0,
  FLT_COUNT_LOST = 1,      // software and hardware counts differ by more than 8
  FLT_QUAD_BURST = 2,      // 3 or more skipped encoder steps within 100 ms
  FLT_RUNAWAY = 3,         // speed above 3 x the target for 15 ms, driven its way or gaining (v2.12: src/loopguard.h)
  FLT_WRONG_DIR = 4,       // turning against the target for 300 ms
  FLT_STALL_CAP = 5,       // output at half the cap or more, wheel still, for 2 s
  FLT_OUTPUT = 6,          // the speed output: pin high at duty 0, or the PWM could not start (cleared only by a restart)
  FLT_OTHER = 9            // a speed-loop fault this table does not know (never expected)
};
// The speed-loop fault's code from its text (the text the firmware latches in faultWhy and prints in "# LOOP FAULT:").
static inline int faultCodeFor(const char *why) {
  if (!why || !why[0]) return FLT_NONE;
  static const struct { const char *p; int c; } T[] = {
      {"count lost", FLT_COUNT_LOST}, {"quadrature error burst", FLT_QUAD_BURST}, {"runaway", FLT_RUNAWAY},
      {"wrong direction", FLT_WRONG_DIR}, {"stalled at cap", FLT_STALL_CAP}};
  for (auto &t : T) if (!strncmp(why, t.p, strlen(t.p))) return t.c;
  return FLT_OTHER;
}
// What the status shows: an output fault first (only a restart clears it), else the latched speed-loop fault.
static inline int nodeFaultCode(bool outputFault, const char *loopFaultWhy) {
  return outputFault ? FLT_OUTPUT : faultCodeFor(loopFaultWhy);
}

// ---------------------------------------------------------------- stop-reason codes (stop=)
enum {
  STOP_NONE = 0,           // no stop since boot
  STOP_X = 1,              // x or an empty line on USB
  STOP_WATCHDOG = 2,       // USB watchdog: no v, p, k (or other motion command) for 1 s in serial mode
  STOP_COMMAND = 3,        // another USB command while a speed loop or a test ran
  STOP_BRAKE_CMD = 4,      // a USB brake command (brake on, brake off, brake <ms>)
  STOP_STALL_GUARD = 5,    // the stall guard
  STOP_LOOP_FAULT = 6,     // a speed-loop fault (flt= says which)
  STOP_OUTPUT = 7,         // the speed output failed, or the speed loop could not start
  STOP_ENDED = 8,          // ended by itself: p 0, or a test (rev, stopcmp, brakerev) finished
  STOP_INPUT_LOST = 10,    // radio input lost or not valid (no frames, bad checksums, failsafe values, lost-link mark, frozen)
  STOP_ENABLE_OFF = 11,    // the enable switch or enable channel off
  STOP_BRAKE_INPUT = 12,   // a brake input that is a stop: pot brake button, radio brake channel (brake_release neutral), the page's BRAKE
  STOP_SETTINGS = 13,      // settings changed (a setting that can change the drive, a mode change, cfg load / defaults / import, preset load)
  STOP_SETUP_MODE = 14,    // setup mode: on (pot and radio input not valid), or ended while the page drove
  STOP_PAGE_STOP = 15,     // the page: STOP pressed, or a second page armed
  STOP_PAGE_DISARM = 16,   // the page: ARM switched off
  STOP_PAGE_HEARTBEAT = 17,// the page: no heartbeat for 500 ms
  STOP_HANDOVER = 18,      // Task 89: the radio's handover switch moved (to USB or back to the radio): a safe start
  STOP_MEASURE = 19,       // Task 89: motor measure stopped itself on a finding (never turned, count the wrong way, ...)
  STOP_OTHER = 99          // a reason this table does not know (never expected)
};
// The stop code from the reason text the firmware passes to its stop paths (stopNow, the drive's stop, the page's).
static inline int stopCodeFor(const char *why) {
  if (!why || !why[0]) return STOP_OTHER;
  if (!strcmp(why, "x") || !strcmp(why, "X")) return STOP_X;
  if (!strcmp(why, "watchdog")) return STOP_WATCHDOG;
  if (strstr(why, "stopped by a command")) return STOP_COMMAND;
  if (!strcmp(why, "brake on") || !strcmp(why, "brake off") || !strcmp(why, "brake")) return STOP_BRAKE_CMD;
  if (!strcmp(why, "stall guard")) return STOP_STALL_GUARD;
  if (faultCodeFor(why) != FLT_OTHER || !strncmp(why, "loop fault latched", 18)) return STOP_LOOP_FAULT;
  if (!strcmp(why, "PWM output not ok") || !strcmp(why, "speed loop could not start")) return STOP_OUTPUT;
  if (!strncmp(why, "no iBUS frame", 13) || !strncmp(why, "no valid iBUS frame", 19) || strstr(why, "bad iBUS checksums") ||
      !strncmp(why, "signal lost", 11) || !strncmp(why, "iBUS failsafe values", 20)) return STOP_INPUT_LOST;
  if (!strcmp(why, "enable off")) return STOP_ENABLE_OFF;
  if (!strncmp(why, "ARM switched off on the page", 28)) return STOP_PAGE_DISARM;
  if (!strcmp(why, "brake input") || !strcmp(why, "BRAKE on the page")) return STOP_BRAKE_INPUT;
  if (!strcmp(why, "settings changed") || !strcmp(why, "mode changed")) return STOP_SETTINGS;
  if (!strcmp(why, "Wi-Fi setup mode on") || !strncmp(why, "setup mode ended", 16)) return STOP_SETUP_MODE;
  if (!strcmp(why, "STOP on the page") || !strncmp(why, "a second page armed", 19)) return STOP_PAGE_STOP;
  if (!strncmp(why, "no heartbeat from the page", 26)) return STOP_PAGE_HEARTBEAT;
  if (!strncmp(why, "handover", 8)) return STOP_HANDOVER;
  if (!strncmp(why, "motor measure:", 14)) return STOP_MEASURE;
  return STOP_OTHER;
}

// The stop log. A "drive episode" is the time the node drives or holds the wheel ready: a duty or duty target above 0,
// a speed loop, a test, or an armed drive (pot, radio, page). Its end is one stop. Within an episode the FIRST reason
// noted wins (a loop fault ends the loop, and the input then also reports the stop: the fault is the cause).
// An episode that ends with no reason noted ended by itself (STOP_ENDED).
struct StopLog {
  bool driving = false;
  int pending = 0;
  int last = STOP_NONE;
  uint32_t count = 0;
  void note(int code) { if (driving && pending == 0) pending = code; }
  void update(bool nowDriving) {
    if (nowDriving && !driving) pending = 0;
    else if (!nowDriving && driving) { count++; last = pending ? pending : STOP_ENDED; pending = 0; }
    driving = nowDriving;
  }
};

// ---------------------------------------------------------------- the USB command watchdog (serial mode)
// v2.8: fed only by a line that sets or holds motion. k holds; v, p, pos, wig set (a speed loop, a duty, a position
// test); rev, stopcmp, brakerev and brakep start the v1 tests, so they must feed too, or a test started after a quiet
// second would stop at once. Nothing else feeds it: s, r, input, id, cfg ..., an unknown word. x and an empty line
// stop the wheel anyway.
static inline bool lineFeedsWatchdog(const char *s) {
  if (!s) return false;
  if (!strcmp(s, "k")) return true;
  if (s[0] == 'p' && (s[1] == ' ' || (s[1] >= '0' && s[1] <= '9'))) return true;   // p <duty>, as the firmware reads it
  static const char *const W[] = {"v", "pos", "wig", "rev", "stopcmp", "brakerev", "brakep"};
  for (auto w : W) {
    size_t n = strlen(w);
    if (!strncmp(s, w, n) && (s[n] == ' ' || s[n] == 0)) return true;
  }
  return false;
}
struct CmdWatchdog {
  static const uint32_t MS = 1000;
  uint32_t fedMs = 0;
  void feed(uint32_t now) { fedMs = now; }
  // moving: a duty or duty target above 0, or a speed loop running, in serial mode with the page drive off
  bool trips(uint32_t now, bool moving) const { return moving && now - fedMs > MS; }
};

// ---------------------------------------------------------------- cfg save
// v2.8: cfg save (USB and the page's Save) under v1.6's rule for save: the loop off, duty and duty target 0, no test.
static inline bool cfgSaveAllowed(float target, float duty, bool loopOn, bool testRunning) {
  return !(target > 0 || duty > 0 || loopOn || testRunning);
}

// ---------------------------------------------------------------- id
// One line, no side effects. Text settings are printable ASCII without quotes (the settings table refuses quotes),
// so each is written in double quotes and may hold spaces. No password. Task 89: unlock=0|1 (the speed unlock) last.
static inline int formatIdLine(char *out, size_t n, const uint8_t mac[6], const char *fwBuild, const char *name,
                               const char *machine, const char *position, bool sideRight, bool fwdR, const char *mode,
                               bool unlock) {
  return snprintf(out, n,
                  "# id chip=%02X:%02X:%02X:%02X:%02X:%02X fw=%s iface=%d name=\"%s\" machine=\"%s\" position=\"%s\" side=%s "
                  "fwd_dir=%c mode=%s unlock=%d",
                  mac[0], mac[1], mac[2], mac[3], mac[4], mac[5], fwBuild, NODE_IFACE_VERSION, name, machine, position,
                  sideRight ? "right" : "left", fwdR ? 'R' : 'F', mode, unlock ? 1 : 0);
}

// ---------------------------------------------------------------- v2.9 (Task 84): drive and radio state on the R line
// The radio link word (rx=), radio mode only. The FS-iA6B repeats its last frame for ever when the transmitter is off,
// and a transmitter left alone at neutral also sends identical frames for many seconds (Task 76), so at neutral the
// node cannot tell a healthy idle radio from a dead one: it never says "ok" for frames it cannot vouch for.
//   none    no good frame since the radio mode began (boot, mode change)
//   lost    frames stopped (no valid frame for ibus_timeout_ms), ibus_bad_run bad checksums in a row, the lost-link
//           mark (ibus_flag_lost on), or failsafe values on a used channel; the input line's "now:" says which
//   frozen  the frozen-radio rule (ibus_frozen_ms) has acted: frames identical while motion was asked; latched until
//           a changed frame arrives with the sticks at neutral
//   same    good frames arriving, but identical for RX_OK_MS or more (a dead transmitter looks like this)
//   ok      good frames arriving, and the last change came less than RX_OK_MS ago
// "-" outside radio mode.
enum { RX_NA = 0, RX_NONE, RX_LOST, RX_FROZEN, RX_SAME, RX_OK };
static const uint32_t RX_OK_MS = 1000;
static inline const char *rxWord(int rx) {
  switch (rx) { case RX_NONE: return "none"; case RX_LOST: return "lost"; case RX_FROZEN: return "frozen";
    case RX_SAME: return "same"; case RX_OK: return "ok"; default: return "-"; }
}
// ibl: ibusLinkCheck's answer; sameMs: how long the good frames have been identical (IbusFrozen::ageMs).
static inline int rxStateOf(int ibl, uint32_t sameMs) {
  switch (ibl) {
    case IBL_NONE: return RX_NONE;
    case IBL_TIMEOUT: case IBL_BADRUN: case IBL_FLAG: case IBL_FAILSAFE: return RX_LOST;
    case IBL_FROZEN: return RX_FROZEN;
    default: return sameMs >= RX_OK_MS ? RX_SAME : RX_OK;
  }
}

// The R line's new tail, after " stops=<n>":
//   " vt=<+t.ttt> en=<0|1> arm=<0|1> ph=<word> rx=<word> rxsame=<ms> src=<radio|usb>"
// vt: the speed target now, turns/s, wire sign (+ = counts up = DIR R), 0 when there is none, every mode.
// mode 0 (serial): en, arm, ph, rx, rxsame and src are "-". mode 1 (pot): rx, rxsame and src are "-". mode 2 (radio):
// all. src (Task 89, interface 4): where the radio-mode speed target comes from: radio (the sticks) or usb (USB v
// commands, the handover switch on).
enum { SRC_RADIO = 0, SRC_USB = 1 };
static inline int formatDriveTail(char *out, size_t n, int mode, float vt, bool en, bool armed, const char *ph,
                                  int rx, uint32_t rxSameMs, int src = SRC_RADIO) {
  if (!(fabsf(vt) >= 0.0005f)) vt = 0.0f;              // no "-0.000" (and a NaN prints as 0)
  if (mode == 0) return snprintf(out, n, " vt=%+.3f en=- arm=- ph=- rx=- rxsame=- src=-", vt);
  if (mode == 1) return snprintf(out, n, " vt=%+.3f en=%d arm=%d ph=%s rx=- rxsame=- src=-", vt, en ? 1 : 0, armed ? 1 : 0, ph);
  return snprintf(out, n, " vt=%+.3f en=%d arm=%d ph=%s rx=%s rxsame=%lu src=%s", vt, en ? 1 : 0, armed ? 1 : 0, ph,
                  rxWord(rx), (unsigned long)rxSameMs, src == SRC_USB ? "usb" : "radio");
}

// ---------------------------------------------------------------- v2.11 (Task 89): the channel line (radio mode)
//   "C ms=<ms> rx=<word> ch=<v1>,<v2>,...,<v14>"
// Every ibus_line_ms in radio mode (0 = off), sent whole like R. ch: the 14 channel values in us as the last good
// frame gave them (the top four flag bits removed; 0 before the first frame); rx: the R line's link word.
static inline int formatChanLine(char *out, size_t n, uint32_t ms, int rx, const uint16_t ch[], int nch) {
  int k = snprintf(out, n, "C ms=%lu rx=%s ch=", (unsigned long)ms, rxWord(rx));
  for (int i = 0; i < nch && k > 0 && k < (int)n; i++) k += snprintf(out + k, n - k, i ? ",%u" : "%u", (unsigned)ch[i]);
  return k;
}

// ---------------------------------------------------------------- v2.11 (Task 89): the radio-to-USB handover
// ibus_auto names a switch channel. In radio mode, with it set and that switch on (above ibus_sw_on_us), the speed
// target comes from USB v commands; the sticks are ignored for speed. The radio keeps its authority (enable, brake,
// lost or frozen signal stop, as before: the drive still steps on the radio's DriveIn). The rules kept here:
//  - each change of source is a safe start: the input is not valid for that step ("handover ...", stop code 18), so
//    an armed drive stops and arms again only per its own rules (brake_mode, then neutral);
//  - to USB: the command is 0 until a v arrives after the switch moved (a v sent before it does not carry over); the
//    same after any other stop with the source on USB: a v that arrives while the drive is not armed is dropped, so
//    the drive arms at 0 and only the next v moves it (afterStep);
//  - back to the radio: the drive's own safe start needs the stick at neutral;
//  - v is taken only while the source is USB (otherwise refused as before);
//  - the 1 s watchdog: no v or k for over 1 s while a v other than 0 is in hand (or the drive has a target) stops
//    (stop code 2) and drops the v, as serial mode's watchdog.
struct Handover {
  int src = SRC_RADIO;
  bool haveV = false;
  float v = 0;              // turns/s, wire sign
  uint32_t fedMs = 0;       // the last v or k
  void reset() { src = SRC_RADIO; haveV = false; v = 0; }
  // the switch now (false when ibus_auto is 0); true if the source changed this call
  bool update(bool usbOn, uint32_t now) {
    int s = usbOn ? SRC_USB : SRC_RADIO;
    if (s == src) return false;
    src = s; haveV = false; v = 0; fedMs = now;      // the watchdog counts from the handover
    return true;
  }
  void feed(uint32_t now) { fedMs = now; }
  bool takeV(float tps, uint32_t now) {
    if (src != SRC_USB) return false;
    v = tps; haveV = true; fedMs = now;
    return true;
  }
  // the drive command (share of speed_max, wire sign): 0 until a fresh v; at most full (= speed_max)
  float cmd(float speedMax) const {
    if (src != SRC_USB || !haveV || !(speedMax > 0)) return 0;
    float c = v / speedMax;
    return c > 1 ? 1 : c < -1 ? -1 : c;
  }
  // over 1 s with no v or k while a v is in hand (or the drive still has a target): the watchdog
  bool stale(uint32_t now, bool moving) const { return src == SRC_USB && ((haveV && v != 0) || moving) && now - fedMs > 1000; }
  void dropV() { haveV = false; v = 0; }
  void afterStep(bool armed) { if (src == SRC_USB && !armed) dropV(); }
};
// readIbus's handover step, shared with the host tests. After the radio's own DriveIn is built (valid, enable, brake,
// the sticks' cmd and range): autoCh = ibus_auto (0 = none), swUs = that channel's value. While the link is not valid
// the source is left as it was (a failsafe value must not flip it; the drive stops anyway). Returns +1 when the source
// became USB, -1 when it went back to the radio, 0 otherwise. On a change the input is not valid for this step, with
// the reason "handover to USB" / "handover to the radio" (stop code 18). With the source USB, cmd is the USB v as a
// share of speed_max x range. Task 90: the speed-range switch limits the PC too: in.range stays as the radio set it
// (1 with no range channel), so the drive's target is v held to speed_max x range (clamped, not scaled, not refused).
// After the drive's step: ho.afterStep(drive.armed).
static inline int handoverApply(Handover &ho, DriveIn &in, int autoCh, int swUs, float onUs, float speedMax, uint32_t now) {
  int ch = 0;
  if (in.valid && ho.update(autoCh != 0 && swUs > onUs, now)) {
    ch = ho.src == SRC_USB ? 1 : -1;
    in.valid = false; in.why = ch > 0 ? "handover to USB" : "handover to the radio";
  }
  if (ho.src == SRC_USB) {
    float r = in.range > 1 ? 1.0f : (in.range > 0 ? in.range : 1.0f);   // Task 90: the range switch is the governor
    in.cmd = ho.cmd(speedMax * r); in.range = r;
  }
  return ch;
}

// ---------------------------------------------------------------- v2.9 (Task 84): status lines whole or not at all
// Why lines tore (core 3.2.1, HWCDC.cpp, with the 256-byte TX ring this sketch had and a 0 ms TX timeout): write()
// queues what fits, then, when the rest does not fit and the hardware FIFO is still full, flushTXBuffer() makes room by
// throwing away the OLDEST queued bytes, which can be the middle of the very line being written. Task 83's 15 torn
// `s` lines: 335 bytes into a 256-byte ring; bytes 0-63 already in the FIFO, 64-255 queued, 256-319 queued once the
// FIFO took 64, the last 15 did not fit, so bytes 64-78 were dropped: every one of them lost exactly 15 bytes after
// byte 64 ("pos=212 dirst=USB").
// The rule: a line is written in ONE call, and only when the free space in the ring holds all of it; otherwise it is
// dropped whole and counted. Then the core never takes its overflow path for it, and nothing queued is thrown away.
//
// v2.10 (Task 86): no purge. v2.9 discarded the ring with HWCDC::flush() when it had not drained for 1 s; on the board
// that lost about 1 idle R line in 16 (Task 85). In core 3.2.1 flush() with the 0 ms TX timeout always ends by marking
// the port disconnected and discarding the queue, after first enabling the TX interrupt (which can move the first 64
// bytes of the queued line out before the rest is discarded: a torn line). And a line written while the core thinks
// the port is disconnected can sit in the ring with the TX interrupt off until the next write: v2.9 took that for
// "nobody reads" and purged it. Now the sketch discards nothing. When the ring is full:
//  - it drained within STALL_MS (a reader slow for a moment): the line is dropped whole and counted (`dropped`);
//  - it has not drained for STALL_MS (nobody reads): the line is handed to the core anyway (`forced`). The core waits
//    at most its TX timeout (5 ms from v2.10b), then marks the port disconnected and keeps the NEWEST bytes from then
//    on, without waiting. A reader that comes back gets at most the last 8 KB, where only the first (oldest) line can
//    be cut, then live lines.
// The TX timeout must not be 0: in core 3.2.1 write() then waits, with a host attached but not reading and the ring
// full, until a reader comes back (its give-up count starts at the timeout, 0, and wraps; a 0-byte send into a full
// byte ring succeeds, so the loop never fails out). v2.10 (timeout 0) blocked the loop for 11.3 s on the bench board that way.
// The counters (`usbstat`) tell the paths apart; `stalls` counts times queued data sat 200 ms or more without draining.
struct TxPort {                                        // the USB serial on the board, a model of the core in the tests
  virtual int room() = 0;                              // free bytes in the TX ring now
  virtual size_t put(const uint8_t *b, size_t n) = 0;  // the core's write(), one call
  virtual ~TxPort() {}
};
struct WholeLines {
  static const uint32_t STALL_MS = 1000;               // ring full and not draining this long: nobody reads
  static const uint32_t LATE_MS = 200;                 // data queued and not draining this long: a stall (counted)
  uint32_t sent = 0, dropped = 0, forced = 0, shortPuts = 0;   // lines written whole / dropped whole / handed over / write() short
  uint32_t stalls = 0, stallMaxMs = 0;                 // times data sat queued without draining for LATE_MS; the longest
  int roomSeen = -1, roomMin = 1 << 30, roomMax = -1;  // free space: at the last look, least and most seen
  uint32_t drainMs = 0;                                // when the ring was last seen empty or draining
  bool inStall = false;
  // Look at the ring (before every line and from the main loop): note whether it drained, count stalls. Never discards.
  int watch(TxPort &p, uint32_t nowMs) {
    int room = p.room();
    if (room > roomMax) roomMax = room;
    if (room < roomMin) roomMin = room;
    bool empty = room >= roomMax;                      // the most ever seen free is the empty ring
    if (empty || room > roomSeen) { drainMs = nowMs; inStall = false; }
    else {
      uint32_t age = nowMs - drainMs;
      if (age >= LATE_MS && !inStall) { inStall = true; stalls++; }
      if (inStall && age > stallMaxMs) stallMaxMs = age;
    }
    roomSeen = room;
    return room;
  }
  bool send(TxPort &p, const char *b, size_t n, uint32_t nowMs) {
    if (!n) return true;
    int room = watch(p, nowMs);
    if (room < (int)n) {
      if ((uint32_t)(nowMs - drainMs) < STALL_MS) { dropped++; return false; }
      forced++;                                        // nobody reads: the core keeps the newest bytes from here on
    } else sent++;
    if (p.put((const uint8_t *)b, n) < n) shortPuts++;
    roomSeen = p.room();
    return true;
  }
};