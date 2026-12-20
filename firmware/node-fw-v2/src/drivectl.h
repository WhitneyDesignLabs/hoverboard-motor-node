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
//
// Task 74: a DELIBERATE brake input (brakeIn: the page's BRAKE held, the iBUS brake channel) is not a fault when
// brake_release is resume: while it is held, duty 0 and the BRAKE on at once, whatever brake_mode says, and the drive
// STAYS ARMED; once it is let go, the target starts again toward the command at ramp_up. Task 79: it starts from the
// wheel's measured speed when the wheel is still turning the way the command asks (never above the command), so a
// quick tap sheds a little speed instead of the wheel coasting down until a ramp from 0 catches up; a still wheel, or
// a command at neutral, starts from 0 as before. If the wheel is still turning against the command when it is let go,
// the BRAKE stays on until the wheel is still first, as a brake-then-reverse. With brake_release neutral the brake
// input is a stop like any other: nothing moves until the command has been seen at neutral. Every other stop (input
// lost or failsafe, enable off, the dead-man, a loop fault, the stall guard, setup mode, x, power-up, and brakeReq,
// e.g. a serial "brake on") always needs neutral, whatever brake_release says.
// Task 79: the pot mode brake button is read as brakeReq (driveInPot), so it always needs neutral: a loose wire on a
// normally-closed button reads as pressed, and with resume that would brake, drive, brake, drive.
//
// Task 91 (v2.12a): brake to stop (brakeStopAbove turns/s, 0 = off). While running, if the command is at neutral or
// against the wheel's turning and the wheel is faster than brakeStopAbove: target 0, duty 0 and the BRAKE at once
// (phase brake-rev), until the wheel is still; then as any brake-then-reverse (neutral: the brake mode's stop; reversed:
// ramp up the other way from 0). If the command comes back the wheel's way before that, asking at least half the
// wheel's speed, and stays so for RESUME_MS, the BRAKE lets go and the target picks up from the wheel's speed (at most
// the command), as a brake input let go (Task 79). v2.12b: the hold and the half: on v2.12a the stick's spring-back
// (past neutral, then 10 to 60 ms back the wheel's way) let the brake go and restarted the wheel at the bounce's small
// target, with the wheel above 3 x that target: the runaway rule tripped (driven its way). Measured
// in Task 91 Part 2: the RioRand's BRAKE is all or nothing and acts 0.15 to 0.3 s after the pin goes high, so there is
// no braking down to a lower speed; slower than brakeStopAbove, or easing off without reaching neutral, the ramps apply.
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
  int brakeRelease = 0;       // Task 74: after a deliberate brake input: 0 resume, 1 neutral
  float brakeStopAbove = 0;   // Task 91 (v2.12a): brake to stop above this wheel speed, turns/s; 0 = off
};
struct DriveIn {
  bool valid = false;         // input healthy
  const char *why = "";       // if not valid: why
  float cmd = 0;              // -1..+1
  float range = 1.0f;         // Task 61: share of speed_max (iBUS speed-range switch); neutral is judged on cmd
  bool brakeReq = false;       // a brake that is a stop (needs neutral after), e.g. a serial "brake on"
  bool brakeIn = false;        // Task 74: a deliberate brake input; brake_release says what letting go does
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
  static constexpr uint32_t RESUME_MS = 150;  // Task 91 (v2.12b): brake to stop lets go only after the command is back this long
  enum Ph { IDLE, RUN, BRAKE_REV, STOP_BRAKE, HOLD, FAULT_BRAKE, BRAKE_HELD };

  DriveCfg cfg;
  bool armed = false;
  float vt = 0;
  Ph ph = IDLE;
  char ev[112] = "";          // the last event, once (see takeEvent)
  bool evNew = false;
  char disarmWhy[64] = "power-up";

  void reset(const char *why) {
    armed = false; vt = 0; ph = IDLE; stillSince = 0; immWarned = false; brakeLate = false; stopBrake = false;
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
      case STOP_BRAKE: return "stop-brake"; case HOLD: return "hold"; case BRAKE_HELD: return "brake-held";
      default: return "fault-brake"; }
  }

  DriveOut step(const DriveIn &in, float wheel, float dt, uint32_t nowMs) {
    DriveOut o;
    bool neutral = fabsf(in.cmd) < NEUTRAL;
    bool still = updateStill(wheel, nowMs);

    // Task 74: a deliberate brake input is a stop only with brake_release neutral
    bool held = in.brakeIn && cfg.brakeRelease == 0;
    bool brakeStop = in.brakeReq || (in.brakeIn && cfg.brakeRelease != 0);
    // stops for a fault, at once
    if (!in.valid || !in.enable || brakeStop) {
      const char *why = !in.valid ? in.why : (brakeStop ? "brake input" : "enable off");
      if (armed || ph == RUN || ph == BRAKE_REV || ph == BRAKE_HELD) stopFault(why, nowMs);
      o.brake = in.brakeReq || in.brakeIn || faultBrake(still, nowMs);
      return o;
    }
    // Task 74: brake_release resume, brake input held: duty 0 and the BRAKE on at once, for as long as it is held;
    // armed stays armed. Not armed: brake, and no arming while it is held.
    if (held) {
      if (armed && ph != BRAKE_HELD) {
        ph = BRAKE_HELD; phMs = nowMs; brakeLate = false;
        event("brake input: duty 0 + brake at %.2f turns/s; still armed (brake_release resume)", wheel);
      }
      vt = 0;
      o.brake = true;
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

    // Task 74: the brake input let go (brake_release resume): the target starts toward the command at ramp_up.
    // Task 79: from the wheel's measured speed if it still turns the way the command asks (at most the command),
    // else from 0. A wheel still turning against the command is braked until still first, as a brake-then-reverse.
    if (ph == BRAKE_HELD) {
      unsigned long heldMs = (unsigned long)(nowMs - phMs);
      int sw = wheel >= STILL ? 1 : (wheel <= -STILL ? -1 : 0), sd = desired > 0 ? 1 : (desired < 0 ? -1 : 0);
      vt = 0;
      if (!still && sw != 0 && sd == -sw) {
        ph = BRAKE_REV; phMs = nowMs; brakeLate = false; stopBrake = false;
        event("brake input let go after %lu ms, wheel at %.2f turns/s against the command: brake on until still", heldMs, wheel);
        o.brake = true;
        return o;
      }
      if (!still && sw != 0 && sd == sw) {
        float mag = fabsf(wheel) < fabsf(desired) ? fabsf(wheel) : fabsf(desired);
        vt = sd * mag;
      }
      ph = still && vt == 0 ? IDLE : RUN;
      event("brake input let go after %lu ms: resuming to the command at ramp_up from %+.2f turns/s (wheel %.2f turns/s)", heldMs, vt, wheel);
    }

    if (ph == BRAKE_REV) {
      int swr = wheel >= STILL ? 1 : (wheel <= -STILL ? -1 : 0), sdr = desired > 0 ? 1 : (desired < 0 ? -1 : 0);
      bool backNow = stopBrake && !still && !neutral && swr != 0 && sdr == swr && fabsf(desired) >= 0.5f * fabsf(wheel);
      if (!backNow) backSince = 0;
      else if (backSince == 0) backSince = nowMs ? nowMs : 1;
      if (backNow && nowMs - backSince >= RESUME_MS) {                      // Task 91: the command came back the wheel's way
        backSince = 0;
        float mag = fabsf(wheel) < fabsf(desired) ? fabsf(wheel) : fabsf(desired);
        vt = sdr * mag; ph = RUN; stopBrake = false;
        event("brake to stop: the command came back after %lu ms: brake off, on from %+.2f turns/s (wheel %.2f)",
              (unsigned long)(nowMs - phMs), vt, wheel);
      } else if (still) {
        ph = RUN; vt = 0;
        event("%s: wheel still after %lu ms, brake off", stopBrake ? "brake to stop" : "brake then reverse", (unsigned long)(nowMs - phMs));
        stopBrake = false;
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

    // Task 91 (v2.12a): brake to stop: neutral or reversed with the wheel above brakeStopAbove
    if (cfg.brakeStopAbove > 0 && ph == RUN && fabsf(wheel) > cfg.brakeStopAbove) {
      int sw = wheel > 0 ? 1 : -1, sdb = desired > 0 ? 1 : (desired < 0 ? -1 : 0);
      if (sdb == 0 || sdb == -sw) {
        ph = BRAKE_REV; phMs = nowMs; brakeLate = false; vt = 0; stopBrake = true; backSince = 0;
        event("brake to stop: %s at %.2f turns/s (above %.2f): duty 0 + brake until still", sdb == 0 ? "neutral" : "reversed",
              wheel, cfg.brakeStopAbove);
        o.brake = true;
        return o;
      }
    }

    // reversal?
    int sv = vt > 0 ? 1 : (vt < 0 ? -1 : 0), sd = desired > 0 ? 1 : (desired < 0 ? -1 : 0);
    if (sv != 0 && sd == -sv) {
      if (cfg.reverse == 1) {
        ph = BRAKE_REV; phMs = nowMs; brakeLate = false; vt = 0; stopBrake = false;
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
  bool stopBrake = false;     // Task 91: the brake-rev phase was started by brake to stop
  uint32_t backSince = 0;     // Task 91 (v2.12b): when the command came back the wheel's way (0 = not back)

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
    bool wasMoving = vt != 0 || ph == RUN || ph == BRAKE_REV || ph == BRAKE_HELD;
    armed = false; vt = 0; stopBrake = false;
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

// Task 74: the stop and brake inputs as each mode reads them (the firmware's readPot, readIbus and wdInput use these,
// and the host tests drive all three modes through them).
// pot: brake button normally closed to ground (pin HIGH = open = brake), enable switch closed to ground = on.
// Task 79: the button is a stop that needs neutral (brakeReq), whatever brake_release says: a loose wire reads as
// pressed, and with resume that would brake, drive, brake, drive.
static inline void driveInPot(DriveIn &in, bool brakeFitted, int brakeLevel, bool enableFitted, int enableLevel) {
  in.brakeReq = brakeFitted && brakeLevel == 1;
  in.brakeIn = false;
  in.enable = !enableFitted || enableLevel == 0;
}
// iBUS: switch channels on above onUs; channel 0 = not used (brake: never; enable: always on).
static inline void driveInIbus(DriveIn &in, int brakeCh, int brakeUs, int enableCh, int enableUs, float onUs) {
  in.brakeIn = brakeCh != 0 && brakeUs > onUs;
  in.enable = enableCh == 0 || enableUs > onUs;
}
// the setup page (serial mode): pageArmed = the page holds the drive (heartbeats arriving); coasting = ramping to
// zero after a disarm or a lost heartbeat, before its brake; brakeHeld = the page's BRAKE held (in the heartbeat);
// oneShot = BRAKE pressed with no page armed: a brake that is a stop (until the wheel is still).
static inline DriveIn driveInPage(bool pageArmed, bool coasting, float cmd, bool brakeHeld, bool oneShot) {
  DriveIn in;
  in.valid = true; in.why = "";
  in.enable = pageArmed || coasting;
  in.cmd = pageArmed ? cmd : 0;
  in.brakeIn = pageArmed && brakeHeld;
  in.brakeReq = oneShot;
  return in;
}
