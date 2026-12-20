// loopguard.h -- the speed loop's runaway rule. Plain C++, tested on the PC (tests/host_tests.cpp). Task 91.
//
// v1.2 to v2.11 (kept below as runawayOld for the tests): |speed| above vlim for 3 control ticks (15 ms) was a fault,
// where vlim = 3 x the target (for 1.5 s after a step down: the old target or speed), at least 0.15 turns/s. It
// tripped in Task 90 on a wheel that was only coasting or being braked down after a quick slow-down, and on a 2-count
// lurch as a still wheel started at a crawl: nuisance stops that only the enable switch cleared.
//
// v2.12: a runaway is a wheel that the node is driving its way while it is far above the target, a wheel that gains
// speed AGAINST the drive (the encoder's sign reversed: the loop pushes one way, the count runs the other), or a
// wheel that keeps its speed above the limit with no drive at all (the controller not obeying duty 0). A wheel that
// is coasting or being braked down toward a lower target, with the drive at zero or against it, is not a fault.
// Rules, each needing "over" (|speed| > vlim, vlim as before, and the speed resting on at least MIN_COUNTS counts)
// for 3 ticks in a row:
//   A  driven: the output is at least DRIVEN_PCT % the way the wheel turns.             (loop feeding itself)
//   B  gaining, not driven its way: the drive is zero or the other way, the wheel turned this way (or was at rest)
//      100 ms ago, and its speed is up by more than max(GAIN_FLOOR, 10 %) since then.
//                                                (encoder sign reversed; a controller driving at duty 0)
//   C  held, not driven its way: the 100 ms mean speed in the wheel's direction is above vlim and not below the
//      100 ms mean 300 ms earlier.                                          (a controller holding speed at duty 0)
// A and B trip in the same 15 ms as before once over (the 4-count rule can add a tick or two at a crawl). C needs
// 400 ms of history (the old rule: 15 ms); a wheel that coasts or is braked down is always slower than 300 ms ago.
// B does not count a wheel that turned the OTHER way 100 ms ago: Task 90's trip 2 was the loop's own reverse push
// carrying a quickly slowed wheel through zero (96 counts/s the new way, drive already 0).
// v2.12a (Task 91 Part 3): B and C are also excused while the loop drove the wheel's present way (at least
// DRIVEN_PCT) within the last LAG_TICKS (300 ms). The RioRand answers the speed input late (its BRAKE input 0.15 to
// 0.3 s late, measured), so a wheel keeps gaining for a moment after the drive let go: rocking the stick by hand
// tripped B (58 counts/s against 49, 30 ms after a push its way) and C (-142 against 139, 60 ms after one). A
// reversed encoder is never excused by this (the loop's push is always against the count), so it trips as fast as
// before; a controller that runs on at duty 0 after the loop drove its way is caught up to 300 ms later.
#pragma once
#include <math.h>
#include <stdint.h>

struct LoopGuard {
  static constexpr int MIN_COUNTS = 4;
  static constexpr float DRIVEN_PCT = 1.0f;
  static constexpr float GAIN_FLOOR = 16.4f;     // counts/s (0.05 turns/s at 328 counts/turn)
  static constexpr int N = 128;                  // ticks of history (5 ms each: 640 ms)
  static constexpr int LAG_TICKS = 60;           // v2.12a: a drive its way this recently excuses B and C (300 ms)
  int lag = LAG_TICKS;                           //   (the tests set 0 to replay the v2.12 rule)
  float hist[N];
  int n = 0, head = 0, ticks = 0;
  int sincePos = 1 << 20, sinceNeg = 1 << 20;    // v2.12a: ticks since the output was >= +DRIVEN_PCT / <= -DRIVEN_PCT
  char rule = 0;                                 // the rule that is counting ('A', 'B', 'C') or 0
  bool excused = false;                          // over, but coasting or braking down (the L line's flag C)

  void reset() { n = 0; head = 0; ticks = 0; rule = 0; excused = false; sincePos = sinceNeg = 1 << 20; }
  void age() { if (sincePos < (1 << 20)) sincePos++; if (sinceNeg < (1 << 20)) sinceNeg++; }
  float ago(int k) const { return hist[(head - 1 - k + 2 * N) % N]; }   // k ticks before the newest (0 = newest)
  float mean(int from, int cnt) const {
    double s = 0; for (int i = 0; i < cnt; i++) s += ago(from + i); return (float)(s / cnt);
  }
  // One control tick. v = measured speed, counts = counts the estimate rests on, vlim = the limit (counts/s),
  // out = the signed output (duty %, + = the counting-up way). Returns the rule that tripped ('A','B','C') or 0.
  void push(float v) { hist[head] = v; head = (head + 1) % N; if (n < N) n++; }
  // While the loop is off: the speed goes into the history (so a loop that starts has 100 ms behind it), no counting.
  void idle(float v) { push(v); age(); ticks = 0; rule = 0; excused = false; }
  char step(float v, int counts, float vlim, float out) {
    push(v);
    age();
    if (out >= DRIVEN_PCT) sincePos = 0;
    if (out <= -DRIVEN_PCT) sinceNeg = 0;
    excused = false;
    float s = v > 0 ? 1.0f : (v < 0 ? -1.0f : 0.0f);
    bool over = fabsf(v) > vlim && counts >= MIN_COUNTS;
    char r = 0;
    if (over) {
      bool driven = s != 0 && out * s >= DRIVEN_PCT;
      bool lately = s > 0 ? sincePos <= lag : sinceNeg <= lag;   // v2.12a
      if (driven) r = 'A';
      else if (!lately) {
        int back = n > 20 ? 20 : n - 1;                   // 100 ms, or as far as the history goes
        if (back >= 2) {
          float then = s * ago(back);                     // 100 ms ago, in the wheel's present direction
          float gain = fabsf(then) * 0.1f; if (gain < GAIN_FLOOR) gain = GAIN_FLOOR;
          if (then >= -GAIN_FLOOR && s * v > then + gain) r = 'B';
        }
        if (!r && n >= 80) {
          float now = s * mean(0, 20), before = s * mean(60, 20);
          if (now > vlim && now >= before) r = 'C';
        }
      }
      if (!r) excused = true;
    }
    if (r && r == rule) ticks++; else { ticks = r ? 1 : 0; rule = r; }
    return ticks >= 3 ? r : 0;
  }
};

// The v1.2..v2.11 rule, for the tests' comparison only: |v| > vlim for 3 ticks.
struct RunawayOld {
  int ticks = 0;
  bool step(float v, float vlim) { if (fabsf(v) > vlim) ticks++; else ticks = 0; return ticks >= 3; }
};
