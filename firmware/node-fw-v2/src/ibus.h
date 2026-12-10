// ibus.h -- FlySky iBUS servo frames: parser, frame builder (for injected tests), channel scaling and the per-node
// mix. Plain C++, tested on the PC (tests/host_tests.cpp). Task 58.
//
// Frame (checked against the IBusBM 1.1.4 and FlySkyIBus Arduino libraries): 32 bytes at 115200 8N1, about every 7 ms:
//   0x20 (length 32), 0x40 (servo command), 14 channels as little-endian uint16 (1000..2000 us), checksum as
//   little-endian uint16 = 0xFFFF - (sum of the first 30 bytes).
// A gap of 3 ms or more between bytes starts a new frame (both libraries do the same).
// Neither library is linked or copied: this parser is written fresh. IBusBM is GPL-3.0, FlySkyIBus has no licence
// and needs Streaming.h, and neither can take injected bytes for tests.
#pragma once
#include <stdint.h>
#include <string.h>
#include <math.h>

static const int IBUS_LEN = 32, IBUS_NCH = 14;
static const uint32_t IBUS_GAP_US = 3000;

struct IbusParser {
  uint8_t buf[IBUS_LEN];
  int n = 0;
  uint32_t lastUs = 0;
  bool started = false;
  uint16_t ch[IBUS_NCH] = {0};
  uint32_t good = 0, bad = 0, badRun = 0, resync = 0;

  void reset() { n = 0; started = false; badRun = 0; }

  // One received byte. Returns 1: a good frame (ch[] updated); -1: a frame with a bad checksum; 0: nothing yet.
  int feed(uint8_t b, uint32_t nowUs) {
    if (started && n > 0 && (uint32_t)(nowUs - lastUs) >= IBUS_GAP_US) { n = 0; resync++; }
    started = true;
    lastUs = nowUs;
    if (n == 0) { if (b != 0x20) return 0; buf[n++] = b; return 0; }
    if (n == 1) {
      if (b != 0x40) { n = (b == 0x20) ? 1 : 0; resync++; return 0; }
      buf[n++] = b; return 0;
    }
    buf[n++] = b;
    if (n < IBUS_LEN) return 0;
    n = 0;
    uint16_t sum = 0xFFFF;
    for (int i = 0; i < IBUS_LEN - 2; i++) sum = (uint16_t)(sum - buf[i]);
    uint16_t got = (uint16_t)(buf[30] | (buf[31] << 8));
    if (sum != got) { bad++; badRun++; return -1; }
    for (int c = 0; c < IBUS_NCH; c++) ch[c] = (uint16_t)((buf[2 + 2 * c] | (buf[3 + 2 * c] << 8)) & 0x0FFF);
    good++; badRun = 0;
    return 1;
  }
  // Channel 1..14 (0 = not used: returns 1500, centre).
  uint16_t chan(int c) const { return (c >= 1 && c <= IBUS_NCH) ? ch[c - 1] : 1500; }
};

// Build a frame from 14 channel values; corrupt = wrong checksum.
static inline void ibusBuild(const uint16_t v[IBUS_NCH], uint8_t out[IBUS_LEN], bool corrupt) {
  out[0] = 0x20; out[1] = 0x40;
  for (int c = 0; c < IBUS_NCH; c++) { out[2 + 2 * c] = (uint8_t)(v[c] & 0xFF); out[3 + 2 * c] = (uint8_t)(v[c] >> 8); }
  uint16_t sum = 0xFFFF;
  for (int i = 0; i < IBUS_LEN - 2; i++) sum = (uint16_t)(sum - out[i]);
  if (corrupt) sum ^= 0x0101;
  out[30] = (uint8_t)(sum & 0xFF); out[31] = (uint8_t)(sum >> 8);
}

// 1000..2000 us -> -1..+1 around 1500, with a dead band each side of the centre, clamped.
static inline float ibusNorm(uint16_t us, float deadUs) {
  float d = (float)us - 1500.0f;
  if (fabsf(d) <= deadUs) return 0.0f;
  float x = (d > 0 ? d - deadUs : d + deadUs) / (500.0f - deadUs);
  if (x > 1) x = 1;
  if (x < -1) x = -1;
  return x;
}

// Per-node mix: left = throttle + gain x steer, right = throttle - gain x steer, clamped to -1..+1.
static inline float ibusMix(float thr, float steer, float gain, bool right) {
  float o = right ? thr - gain * steer : thr + gain * steer;
  if (o > 1) o = 1;
  if (o < -1) o = -1;
  return o;
}

// Task 61: the speed-range switch. 0 = low (below 1250 us), 1 = middle (1250..1750), 2 = high (above 1750). A
// 2-position switch (about 1000 / 2000 us) gives low and high.
static inline int ibusRangePos(uint16_t us) { return us < 1250 ? 0 : (us <= 1750 ? 1 : 2); }
static inline float ibusRangeShare(int pos, float lo, float mid) { return pos == 0 ? lo : (pos == 1 ? mid : 1.0f); }
static const char *const IBUS_RANGE_WORDS[3] = {"low", "middle", "high"};

// A used channel outside lo..hi us: the receiver's failsafe values (set the transmitter's failsafe for the
// throttle outside that band, e.g. 900 us), or rubbish.
static inline bool ibusFailsafe(const IbusParser &p, const int used[], int nUsed, float lo, float hi) {
  for (int i = 0; i < nUsed; i++) {
    if (used[i] < 1 || used[i] > IBUS_NCH) continue;
    uint16_t v = p.ch[used[i] - 1];
    if ((float)v < lo || (float)v > hi) return true;
  }
  return false;
}
