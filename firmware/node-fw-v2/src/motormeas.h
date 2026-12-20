// motormeas.h -- Task 89 (v2.11): "measure this motor". Plain C++, tested on the PC (tests/host_tests.cpp) with
// simulated wheels; the firmware (v2_meas.ino) feeds it the time and the encoder count and does what it says with the
// duty, DIR and BRAKE, under every guard it already has (the cap, the stall guard, x, the watchdog or the page's
// heartbeat, any fault: each stops it at once).
//
// Open loop, wheel off the ground, DIR F first, then DIR R. In each direction:
//   1. still: duty 0, brake off, until the count has not moved for 300 ms;
//   2. start search: the duty rises from 0.5 % at 1 % per s; every 200 ms the count is looked at, and the first
//      window with 3 counts or more of travel gives the start duty (the duty at that window's start). Nothing by
//      5 % (or the cap if lower): "never turned";
//   3. levels: start + 1, + 2, + 3 % (none above the cap; at least two needed). Each settles 0.6 s, then the count
//      over 0.8 s gives the speed. A count running against the direction (DIR F must count down, DIR R up) stops it:
//      "the count runs the wrong way". Above 2 turns/s no further level is used;
//   4. a least-squares line through (duty, speed): slope S in counts/s per % and the duty where it crosses zero speed;
//   5. duty 0 and the brake on until still (at most 2.5 s), brake off.
// Then the two directions are averaged. It warns when they differ much (slopes more than 25 % apart, start duties more
// than 0.5 % apart). The whole run is limited to 30 s.
//
// Proposed gains: the Task 72 scaling of set C, which was tuned on a motor whose line is 35.9 counts/s per %
// (set C: kp 2.6, ki 40, kv 9.1, d0 0.95):
//     kp = 2.6 x 35.9 / S      ki = 40 x 35.9 / S      kv = cpr / S      d0 = the zero-speed duty of the line
// (kv: % per turn/s, and one turn/s is cpr counts/s). Motor B (Task 71: S 60.2, zero-speed duty 0.78) gives
// kp 1.55, ki 23.9, kv 5.45, d0 0.78. The other gains (kb, kbe, slew, the stall guard...) are left as they are.
// Nothing is applied here: the firmware applies the proposal only on "motor save".
#pragma once
#include <math.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

static const float MM_REF_SLOPE = 35.9f, MM_REF_KP = 2.6f, MM_REF_KI = 40.0f;   // set C's motor (Task 72)

struct MeasDir {
  bool ok = false;
  float start = 0;         // start duty, %
  float slope = 0;         // counts/s per %
  float zero = 0;          // the line's zero-speed duty, %
  int n = 0;               // levels used
  float d[3] = {0, 0, 0}, v[3] = {0, 0, 0};   // duty %, speed counts/s (magnitude)
};
struct MeasOut {
  float duty = 0;          // % (0..cap)
  bool dirR = false;       // DIR R (counts up)
  bool brake = false;
};

struct MotorMeasure {
  static constexpr float SEARCH_FROM = 0.5f, SEARCH_RATE = 1.0f, SEARCH_TO = 5.0f, STEP = 1.0f, FAST_TPS = 2.0f;
  static const uint32_t WIN_MS = 200, PREP_MS = 300, STILL_MS = 300, SETTLE_MS = 600, MEAS_MS = 800,
                        BRAKE_MAX_MS = 2500, TOTAL_MS = 30000;
  static const int MOVE_COUNTS = 3, LEVELS = 3;
  enum Ph { IDLE, PREP, SEARCH, SETTLE, MEAS, BRAKE, DONE, FAILED };
  Ph ph = IDLE;
  float cap = 13, cpr = 328;
  int dir = 0;             // 0 = DIR F, 1 = DIR R
  uint32_t tRun = 0, tPh = 0, tWin = 0, tStill = 0, tEnd = 0;
  int32_t pWin = 0, pMeas = 0, pStill = 0;
  float duty = 0, winDuty = 0, levels[LEVELS] = {0, 0, 0};
  int lvl = 0, nLevels = 0;
  MeasDir res[2];
  char msg[160] = "";      // DONE: "done"; FAILED: the finding or the reason it was stopped
  char warn[160] = "";     // a warning with a DONE result ("" = none)
  bool proposed = false;   // a proposal is ready (DONE and the numbers in range)
  float S = 0, zero = 0, kp = 0, ki = 0, kv = 0, d0 = 0;

  bool running() const { return ph >= PREP && ph <= BRAKE; }
  const char *phWord() const {
    switch (ph) { case IDLE: return "idle"; case PREP: return "waiting for the wheel to be still";
      case SEARCH: return "finding the start duty"; case SETTLE: return "settling at a level"; case MEAS: return "measuring a level";
      case BRAKE: return "braking"; case DONE: return "done"; default: return "stopped"; }
  }
  void clear() { *this = MotorMeasure(); }
  void begin(uint32_t now, int32_t pos, float capPct, float cprCounts) {
    clear();
    cap = capPct; cpr = cprCounts;
    ph = PREP; tRun = tPh = tStill = now; pStill = pos; dir = 0;
  }
  // stopped from outside (STOP, x, a lost heartbeat, a fault): nothing proposed
  void abort(const char *why) {
    if (!running()) return;
    fail("stopped: %s", why);
  }
  MeasOut step(uint32_t now, int32_t pos) {
    MeasOut o;
    o.dirR = dir == 1;
    if (!running()) return o;
    if (now - tRun > TOTAL_MS) { fail("took over %lu s", (unsigned long)(TOTAL_MS / 1000)); return o; }
    if (pos != pStill) { pStill = pos; tStill = now; }
    bool still = now - tStill >= STILL_MS;
    char dc = dir ? 'R' : 'F';
    switch (ph) {
      case PREP:
        if (now - tPh >= PREP_MS && still) { ph = SEARCH; tPh = tWin = now; pWin = pos; winDuty = SEARCH_FROM; }
        break;
      case SEARCH: {
        float lim = cap < SEARCH_TO ? cap : SEARCH_TO;
        duty = SEARCH_FROM + SEARCH_RATE * (float)(now - tPh) / 1000.0f;
        if (now - tWin >= WIN_MS) {
          int32_t moved = pos - pWin;
          if (moved >= MOVE_COUNTS || moved <= -MOVE_COUNTS) {
            res[dir].start = winDuty;
            nLevels = 0;
            for (int i = 0; i < LEVELS; i++) {
              float l = winDuty + STEP * (float)(i + 1);
              if (l <= cap) levels[nLevels++] = l;
            }
            if (nLevels < 2) {
              fail("DIR %c starts at %.1f %%: the cap (%.1f %%) leaves room for %d level(s) above it, 2 needed (raise the cap)",
                   dc, winDuty, cap, nLevels);
              return o;
            }
            lvl = 0; ph = SETTLE; tPh = now; duty = levels[0];
            break;
          }
          tWin = now; pWin = pos; winDuty = duty;
        }
        if (duty > lim) {
          fail("never turned in DIR %c up to %.1f %%%s: check the motor power, the speed and DIR wires and that the wheel is free",
               dc, lim, lim < SEARCH_TO ? " (the cap)" : "");
          return o;
        }
        break;
      }
      case SETTLE:
        duty = levels[lvl];
        if (now - tPh >= SETTLE_MS) { ph = MEAS; tPh = now; pMeas = pos; }
        break;
      case MEAS:
        duty = levels[lvl];
        if (now - tPh >= MEAS_MS) {
          int32_t dp = pos - pMeas;
          float rate = (float)dp * 1000.0f / (float)(now - tPh);
          bool wrong = dir == 1 ? dp < 0 : dp > 0;
          if (wrong && (dp >= 10 || dp <= -10)) {
            fail("the count runs the wrong way: DIR %c counts %s (%+.0f counts/s at %.1f %%); DIR R must count up: swap the "
                 "encoder's A and B wires (or the motor's direction)", dc, dp > 0 ? "up" : "down", rate, levels[lvl]);
            return o;
          }
          if (dp < MOVE_COUNTS && dp > -MOVE_COUNTS) {
            fail("DIR %c stopped turning at %.1f %% (%+ld counts in %lu ms)", dc, levels[lvl], (long)dp, (unsigned long)(now - tPh));
            return o;
          }
          MeasDir &r = res[dir];
          r.d[r.n] = levels[lvl]; r.v[r.n] = fabsf(rate); r.n++;
          if (fabsf(rate) > FAST_TPS * cpr || lvl + 1 >= nLevels) {
            if (r.n < 2) { fail("DIR %c is above %.0f turns/s already at %.1f %%: too fast to measure", dc, FAST_TPS, levels[lvl]); return o; }
            if (!fit(r)) { fail("DIR %c: the speed did not rise with the duty", dc); return o; }
            ph = BRAKE; tPh = now; duty = 0;
          } else { lvl++; ph = SETTLE; tPh = now; duty = levels[lvl]; }
        }
        break;
      case BRAKE:
        duty = 0;
        if ((now - tPh >= STILL_MS && still) || now - tPh > BRAKE_MAX_MS) {
          if (dir == 0) { dir = 1; ph = PREP; tPh = now; o.dirR = true; o.brake = false; o.duty = 0; return o; }
          finish(now);
          return o;
        }
        o.brake = true;
        o.duty = 0;
        return o;
      default: break;
    }
    o.duty = (ph == SEARCH || ph == SETTLE || ph == MEAS) ? duty : 0;
    if (o.duty > cap) o.duty = cap;
    return o;
  }

 private:
  void fail(const char *fmt, ...) {
    va_list ap; va_start(ap, fmt); vsnprintf(msg, sizeof msg, fmt, ap); va_end(ap);
    ph = FAILED; proposed = false; duty = 0;
  }
  static bool fitLine(const float *d, const float *v, int n, float &slope, float &zeroDuty) {
    double sd = 0, sv = 0, sdd = 0, sdv = 0;
    for (int i = 0; i < n; i++) { sd += d[i]; sv += v[i]; sdd += (double)d[i] * d[i]; sdv += (double)d[i] * v[i]; }
    double den = n * sdd - sd * sd;
    if (n < 2 || fabs(den) < 1e-9) return false;
    double s = (n * sdv - sd * sv) / den, a = (sv - s * sd) / n;
    if (!(s > 0)) return false;
    slope = (float)s; zeroDuty = (float)(-a / s);
    return true;
  }
  bool fit(MeasDir &r) { r.ok = fitLine(r.d, r.v, r.n, r.slope, r.zero); return r.ok; }
  static float r2(float x) { return roundf(x * 100.0f) / 100.0f; }
  static float r1(float x) { return roundf(x * 10.0f) / 10.0f; }
  void finish(uint32_t now) {
    tEnd = now;
    S = (res[0].slope + res[1].slope) / 2;
    zero = (res[0].zero + res[1].zero) / 2;
    warn[0] = 0;
    float ds = fabsf(res[0].slope - res[1].slope) / S, dst = fabsf(res[0].start - res[1].start);
    if (ds > 0.25f || dst > 0.5f)
      snprintf(warn, sizeof warn, "the two directions differ: slope F %.1f R %.1f counts/s per %%, start F %.1f R %.1f %%; "
               "check the motor and the wheel before using these gains", res[0].slope, res[1].slope, res[0].start, res[1].start);
    kp = r2(MM_REF_KP * MM_REF_SLOPE / S); ki = r1(MM_REF_KI * MM_REF_SLOPE / S); kv = r2(cpr / S);
    d0 = r2(zero < 0 ? 0 : zero);
    if (kp > 200 || ki > 2000 || kv > 100 || d0 > 10) {
      fail("the line (%.1f counts/s per %%, zero at %.2f %%) gives gains outside the settings' ranges (kv %.1f, limit 100)", S, zero, cpr / S);
      return;
    }
    ph = DONE; proposed = true;
    snprintf(msg, sizeof msg, "done in %.1f s", (now - tRun) / 1000.0f);
  }
};
