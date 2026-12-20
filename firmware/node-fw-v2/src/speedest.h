// speedest.h -- the speed loop's speed estimate, edge-timed. Plain C++, tested on the PC (tests/host_tests.cpp).
// Was inside node-fw-v2.ino (estPush/estSpeed, v1.2); moved here in Task 91 to fix two faults found in Task 90.
//
// Every 5 ms the firmware reads the software count and the time of its last edge; when the count has changed,
// (count, edge time) goes into a 64-entry history. Speed = counts / time between the newest entry and the newest
// older entry that spans >= 8 counts and >= 10 ms, or >= 2 counts and >= 100 ms, at most 300 ms back. So the time is
// measured edge to edge (us), not by counting in a fixed window. It is 0 after 400 ms with no edge.
//
// Task 91, two fixes:
//  1. The age of the newest edge is (now - edge time). The firmware read the clock BEFORE the count and edge time,
//     so an edge landing between the two reads made the edge newer than "now": the unsigned age wrapped to about
//     71 minutes and the estimate read 0 for that tick (more often the faster the wheel). Now the firmware reads the
//     clock after the edge time, and an age below zero counts as 0 here as well.
//  2. While no new edge has come, the speed is bounded by 1 count / age (a wheel that stops reads down to 0). That
//     bound applied as soon as the age passed the window's MEAN interval; quadrature edges are not evenly spaced
//     (A and B are not exactly 90 degrees apart), so at every speed a normal gap clipped the reading low, and the
//     loop drove the wheel about 2 % fast. Now it applies only once the age is past BOUND_K x the mean interval,
//     longer than any normal gap. A wheel that stops still reads down to 0 the same way (bound 1 count / age).
//     Why 3: on motor B (Task 90 pass lines) A is high 54-57 % of a cycle and B follows A by 26-33 % on average but
//     5 to 78 % at the extremes, so a single gap can be over twice the mean. Above about 0.15 turns/s the bound still
//     bites before the wheel reads "still" (0.05 turns/s, 1 count in 61 ms), so stops are judged as before.
#pragma once
#include <math.h>
#include <stdint.h>
#include <stdlib.h>

struct SpeedEst {
  static constexpr float BOUND_K = 3.0f;   // the 1-count bound applies once age > BOUND_K x the mean interval
  struct Snap { int32_t p; uint32_t t; };
  Snap snaps[64];
  int n = 0, head = 0;
  mutable int counts = 0;                  // Task 91: the counts the last estimate rests on (the runaway rule wants >= 4)

  int32_t lastPos() const { return snaps[(head - 1) & 63].p; }
  bool moved(int32_t p) const { return n == 0 || p != lastPos(); }
  void push(int32_t p, uint32_t t) {
    snaps[head].p = p; snaps[head].t = t;
    head = (head + 1) & 63;
    if (n < 64) n++;
  }
  // counts/s; winMs = the window used (ms), 0 if none
  float est(uint32_t nowUs, float &winMs) const {
    winMs = 0; counts = 0;
    if (n < 2) return 0;
    const Snap &n0 = snaps[(head - 1) & 63];
    int32_t sage = (int32_t)(nowUs - n0.t);
    uint32_t age = sage < 0 ? 0 : (uint32_t)sage;        // fix 1: an edge newer than "now" is age 0
    if (age > 400000UL) return 0;
    int use = -1;
    for (int k = 1; k < n; k++) {
      const Snap &s = snaps[(head - 1 - k) & 63];
      uint32_t span = n0.t - s.t;
      if (span > 300000UL) break;
      use = k;
      int dp = abs((int)(n0.p - s.p));
      if ((span >= 10000UL && dp >= 8) || (span >= 100000UL && dp >= 2)) break;
    }
    if (use < 0) return 0;
    const Snap &s = snaps[(head - 1 - use) & 63];
    uint32_t span = n0.t - s.t;
    int dp = (int)(n0.p - s.p);
    if (span == 0 || dp == 0) return 0;
    float v = dp * 1e6f / (float)span;
    winMs = span / 1000.0f; counts = abs(dp);
    float perCount = (float)span / (float)abs(dp);
    if ((float)age > BOUND_K * perCount) {                 // fix 2: well past a normal gap: bound by 1 count / age
      float b = 1e6f / (float)age;
      if (fabsf(v) > b) v = v > 0 ? b : -b;
    }
    return v;
  }
};
