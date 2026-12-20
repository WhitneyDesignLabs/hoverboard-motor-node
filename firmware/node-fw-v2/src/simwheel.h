// simwheel.h -- the simulated wheel (`sim on`): turns the applied duty, DIR and BRAKE into a fake encoder position so
// the loops, ramps, reversals, brake and stall guard can run with no motor. Plain C++, tested on the PC. Task 58.
//
// Model (logic testing only, not a motor model): steady speed = gain x (duty - d0) above the dead band d0, signed by
// DIR (R = counts up, as the real wheel); first-order approach with tau_drive while driven, tau_coast at duty 0,
// tau_brake with the brake on. Defaults from set C on the 36 V pack: 36 counts/s per % above 0.95 %
// (kv 9.1 % per turn/s = 0.11 turns/s per % = 36 c/s per %). `stall` holds it at 0 (a forced stall).
#pragma once
#include <math.h>

struct SimWheel {
  double pos = 0;          // counts
  double v = 0;            // counts/s
  float gain = 36.0f;      // counts/s per % above d0
  float d0 = 0.95f;        // %
  float tauDrive = 0.15f, tauCoast = 1.5f, tauBrake = 0.05f;   // s
  bool stall = false;
  float start = 0;         // Task 89: breakaway duty, %: a still wheel starts only above it (0 = off, as before)

  // signedDuty: + = DIR R (counts up). dt in s.
  void step(float signedDuty, bool brake, float dt) {
    if (stall) { v = 0; return; }
    double target = 0, tau = tauCoast;
    float a = fabsf(signedDuty);
    if (brake) { target = 0; tau = tauBrake; }
    else if (a > d0 && (start <= 0 || fabs(v) > 1.0 || a > start)) { target = (signedDuty > 0 ? 1 : -1) * gain * (a - d0); tau = tauDrive; }
    double k = dt / tau;
    if (k > 1) k = 1;
    v += (target - v) * k;
    if (fabs(v) < 0.01 && target == 0) v = 0;
    pos += v * dt;
  }
  // Whole counts now (truncated toward the last one passed) and the time back to that count's crossing, s.
  long counts() const { return (long)floor(pos); }
};
