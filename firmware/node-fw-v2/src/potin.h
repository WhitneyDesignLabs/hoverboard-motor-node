// potin.h -- pot mode input conditioning: filter, dead zone, scaling. Plain C++, tested on the PC. Task 58.
#pragma once
#include <math.h>

// First-order low-pass, time constant tauMs (0 = no filter). Starts at the first sample.
struct PotFilter {
  float y = 0;
  bool init = false;
  float step(float x, float dtMs, float tauMs) {
    if (!init || tauMs <= 0) { y = x; init = true; return y; }
    float a = dtMs / (tauMs + dtMs);
    y += a * (x - y);
    return y;
  }
};

// Filtered raw ADC -> 0..1 throttle. Below pot_min + dead zone: 0. Above pot_max: 1. Linear between.
// A broken wiper with the internal pull-down reads about 0: below pot_min, so 0.
static inline float potToThrottle(float raw, float potMin, float potMax, float deadPct) {
  float span = potMax - potMin;
  if (span <= 0) return 0;
  float x = (raw - potMin) / span * 100.0f;     // % of travel
  if (x <= deadPct) return 0;
  float t = (x - deadPct) / (100.0f - deadPct);
  if (t > 1) t = 1;
  return t;
}
