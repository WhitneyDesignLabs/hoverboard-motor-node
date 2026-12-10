// drivectl.h -- what the pot and ibus modes do with their input: SAFE START, speed limit, ramps, the three reverse
// behaviours, stopping and braking. Plain C++, tested on the PC (tests/host_tests.cpp). Task 58.
//
// In: a command -1..+1 (sign = direction), brake request, enable, input valid (frames arriving, no failsafe), and the
// wheel's measured speed. Out: a speed target in turns/s for the firmware's speed loop (`v`), whether the loop should
// run at all, and whether the BRAKE pin should be on.
//
// SAFE START: nothing moves until the command has been seen at neutral with the input valid, enabled and no brake,
// after power-up, after a mode change and after any stop for a fault (input lost, failsafe, enable off, brake input,
// loop fault, stall guard, x). Then:
//   - target = command x speed_max (x range, Task 61: the iBUS speed-range switch), reached at ramp_up (speeding up) /
//     ramp_down (slowing down) turns/s per s, so a range change while moving is ramped too;
//   - reversal (command against the way the target points):
//       ramp      the target ramps down through zero and up the other way;
//       brake     duty 0 and BRAKE on until the wheel is still, then BRAKE off and ramp up the other way;
//       immediate the target flips sign at once, but only with the wheel below immediate_max (max 1 turn/s, we have
//                 no current measurement); faster than that it ramps instead, and says so;
//   - neutral: the target ramps to 0; once the wheel is still the loop stops; then brake_mode:
//       coast nothing more; stop BRAKE for brake_hold_ms; hold BRAKE on until the command leaves neutral.
// A stop for a fault: loop off and duty 0 at once, then the BRAKE as brake_mode says (coast: none; stop: until
// still, then brake_hold_ms; hold: until re-armed). A brake request (input) keeps the BRAKE on while it lasts.
#pragma once
#include <math.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

struct DriveCfg {
  float speedMax = 1.0f, rampUp = 1.0f, rampDown = 2.0f;
  int reverse = 0;            // 0 ramp, 1 brake, 2 immediate
  float immMax = 1.0f;        // turns/s
  int brakeMode = 1;          // 0 coast, 1 stop, 2 hold
  float brakeHoldMs = 500, brakeMaxMs = 5000;
};
struct DriveIn {
  bool valid = false;         // input healthy
  const char *why = "";       // if not valid: why
  float cmd = 0;              // -1..+1
  float range = 1.0f;         // Task 61: share of speed_max (iBUS speed-range switch); neutral is judged on cmd
  bool brakeReq = false;
  bool enable = false;
};
struct DriveOut {
  float vt = 0;               // speed target, turns/s (+ = counts up = DIR R)
  bool run = false;           // speed loop on
  bool brake = false;         // BRAKE pin on
};

class DriveCtl {
 public:
  static constexpr float NEUTRAL = 0.02f;     // |cmd| below this = neutral
  static constexpr float STILL = 0.05f;       // turns/s
  static constexpr uint32_t STILL_MS = 100;
  enum Ph { IDLE, RUN, BRAKE_REV, STOP_BRAKE, HOLD, FAULT_BRAKE };

  DriveCfg cfg;
  bool armed = false;
  float vt = 0;
  Ph ph = IDLE;
  char ev[112] = "";          // the last event, once (see takeEvent)
  bool evNew = false;
  char disarmWhy[64] = "power-up";

  void reset(const char *why) {
    armed = false; vt = 0; ph = IDLE; stillSince = 0; immWarned = false; brakeLate = false;
    snprintf(disarmWhy, sizeof disarmWhy, "%s", why);
    event("safe start: %s; throttle to neutral to arm", why);
  }
  // A stop for a fault from outside (loop fault, stall guard, x).
  void fault(const char *why, uint32_t nowMs) { stopFault(why, nowMs); }
  bool takeEvent(char *out, size_t n) {
    if (!evNew) return false;
    snprintf(out, n, "%s", ev); evNew = false; return true;
  }
  const char *phName() const {
    switch (ph) { case IDLE: return "idle"; case RUN: return "run"; case BRAKE_REV: return "brake-rev";
      case STOP_BRAKE: return "stop-brake"; case HOLD: return "hold"; default: return "fault-brake"; }
  }

  DriveOut step(const DriveIn &in, float wheel, float dt, uint32_t nowMs) {
    DriveOut o;
    bool neutral = fabsf(in.cmd) < NEUTRAL;
    bool still = updateStill(wheel, nowMs);

    // stops for a fault, at once
    if (!in.valid || !in.enable || in.brakeReq) {
      const char *why = !in.valid ? in.why : (in.brakeReq ? "brake input" : "enable off");
      if (armed || ph == RUN || ph == BRAKE_REV) stopFault(why, nowMs);
      o.brake = in.brakeReq || faultBrake(still, nowMs);
      return o;
    }
    if (!armed) {
      // arm only once a fault's brake sequence is over (hold mode: once the wheel is still)
      bool brakeDone = ph != FAULT_BRAKE || (cfg.brakeMode == 2 && still);
      if (neutral && brakeDone) {
        armed = true; ph = IDLE; vt = 0;
        event("armed: throttle at neutral (was stopped for: %s)", disarmWhy);
      } else {
        o.brake = faultBrake(still, nowMs);
        return o;
      }
    }
    if (ph == FAULT_BRAKE) ph = IDLE;   // re-armed

    float desired = clampf(in.cmd, -1, 1) * cfg.speedMax * clampf(in.range, 0, 1);   // a range change: through the ramps below
    if (neutral) desired = 0;

    if (ph == BRAKE_REV) {
      if (still) {
        ph = RUN; vt = 0;
        event("brake then reverse: wheel still after %lu ms, brake off", (unsigned long)(nowMs - phMs));
      } else {
        if (!brakeLate && nowMs - phMs > (uint32_t)cfg.brakeMaxMs) {
          brakeLate = true;
          event("brake then reverse: wheel not still after %.0f ms, brake stays on", cfg.brakeMaxMs);
        }
        o.brake = true;
        return o;
      }
    }
    if ((ph == HOLD || ph == STOP_BRAKE) && !neutral) ph = RUN;
    if (ph == STOP_BRAKE) {
      if (nowMs - phMs >= (uint32_t)cfg.brakeHoldMs) { ph = IDLE; event("stop: brake released after %.0f ms", cfg.brakeHoldMs); }
      else { o.brake = true; return o; }
    }
    if (ph == HOLD) { o.brake = true; return o; }

    // reversal?
    int sv = vt > 0 ? 1 : (vt < 0 ? -1 : 0), sd = desired > 0 ? 1 : (desired < 0 ? -1 : 0);
    if (sv != 0 && sd == -sv) {
      if (cfg.reverse == 1) {
        ph = BRAKE_REV; phMs = nowMs; brakeLate = false; vt = 0;
        event("brake then reverse: duty 0 + brake at %.2f turns/s", wheel);
        o.brake = true;
        return o;
      }
      if (cfg.reverse == 2) {
        if (fabsf(wheel) < cfg.immMax) {
          float mag = fabsf(vt) < fabsf(desired) ? fabsf(vt) : fabsf(desired);
          vt = sd * mag;
          event("immediate reversal at %.2f turns/s: target %+.2f", wheel, vt);
          immWarned = false;
        } else if (!immWarned) {
          immWarned = true;
          event("immediate reversal refused at %.2f turns/s (above immediate_max %.2f): ramping", wheel, cfg.immMax);
        }
      }
    }

    // ramp toward the desired target
    if (desired > vt) {
      float step = (vt < 0 ? cfg.rampDown : cfg.rampUp) * dt;
      float nv = vt + step;
      if (vt < 0 && nv > 0) nv = 0;
      vt = nv > desired ? desired : nv;
    } else if (desired < vt) {
      float step = (vt > 0 ? cfg.rampDown : cfg.rampUp) * dt;
      float nv = vt - step;
      if (vt > 0 && nv < 0) nv = 0;
      vt = nv < desired ? desired : nv;
    }

    if (vt != 0 || (ph == RUN && !still)) {   // a run ends once the wheel is still; idle at neutral never starts one
      if (ph != RUN) ph = RUN;
      o.run = true; o.vt = vt;
      return o;
    }
    // target 0 and the wheel still: loop off, then the brake mode
    if (ph == IDLE && cfg.brakeMode == 2) { ph = HOLD; event("stopped: brake held while neutral"); o.brake = true; return o; }
    if (ph == RUN) {
      if (cfg.brakeMode == 1 && cfg.brakeHoldMs > 0) { ph = STOP_BRAKE; phMs = nowMs; event("stop: wheel still, brake for %.0f ms", cfg.brakeHoldMs); o.brake = true; }
      else if (cfg.brakeMode == 2) { ph = HOLD; event("stop: wheel still, brake held while neutral"); o.brake = true; }
      else { ph = IDLE; event("stop: wheel still (coast)"); }
    }
    return o;
  }

 private:
  uint32_t phMs = 0, stillSince = 0;
  bool immWarned = false, brakeLate = false;

  static float clampf(float x, float lo, float hi) { return x < lo ? lo : (x > hi ? hi : x); }
  void event(const char *fmt, ...) {
    va_list ap; va_start(ap, fmt); vsnprintf(ev, sizeof ev, fmt, ap); va_end(ap); evNew = true;
  }
  bool updateStill(float wheel, uint32_t nowMs) {
    if (fabsf(wheel) >= STILL) { stillSince = 0; return false; }
    if (stillSince == 0) stillSince = nowMs ? nowMs : 1;
    return nowMs - stillSince >= STILL_MS;
  }
  void stopFault(const char *why, uint32_t nowMs) {
    bool wasMoving = vt != 0 || ph == RUN || ph == BRAKE_REV;
    armed = false; vt = 0;
    snprintf(disarmWhy, sizeof disarmWhy, "%s", why);
    ph = cfg.brakeMode == 0 ? IDLE : FAULT_BRAKE; phMs = nowMs; brakeLate = false; heldAfterStill = 0;
    event("STOP (%s): duty 0%s; throttle to neutral to re-arm", why,
          cfg.brakeMode == 0 ? ", coast" : (cfg.brakeMode == 1 ? ", brake until still" : ", brake held"));
    (void)wasMoving;
  }
  uint32_t heldAfterStill = 0;
  // While stopped for a fault: the BRAKE per brake_mode.
  bool faultBrake(bool still, uint32_t nowMs) {
    if (ph != FAULT_BRAKE) return false;
    if (cfg.brakeMode == 2) return true;
    if (!still) { heldAfterStill = 0; return true; }
    if (heldAfterStill == 0) heldAfterStill = nowMs ? nowMs : 1;
    if (nowMs - heldAfterStill < (uint32_t)cfg.brakeHoldMs) return true;
    ph = IDLE;
    event("stopped: wheel still, brake released");
    return false;
  }
};
