// ibus.h -- FlySky iBUS servo frames: parser, frame builder (for injected tests), channel scaling and the per-node
// mix. Plain C++, tested on the PC (tests/host_tests.cpp). Task 58.
//
// Frame (checked against IBusBM 1.1.4 and FlySkyIBus, read as installed Arduino
// libraries): 32 bytes at 115200 8N1, about every 7 ms:
//   0x20 (length 32), 0x40 (servo command), 14 channels as little-endian uint16 (1000..2000 us), checksum as
//   little-endian uint16 = 0xFFFF - (sum of the first 30 bytes).
// A gap of 3 ms or more between bytes starts a new frame (both libraries do the same).
// Neither library is linked: IBusBM is GPL-3.0 (does not fit this project's licences) and FlySkyIBus has no licence
// and needs Streaming.h; neither can take injected bytes for tests.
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
  // Task 79: the lost-link mark. Some FlySky receivers send the failsafe value with a bit set in the top four bits of
  // the channel word when the link is lost (IBusBM issue 24: 0x23E8 for 1000 us). ch[] keeps the 12-bit value; these
  // say whether the LAST good frame had any of those bits set in any of its 14 words: flagCh = the first such channel
  // (1..14, 0 = none), flagWord = its whole word. flaggedFrames counts them; lastFlagCh/lastFlagWord keep the latest.
  int flagCh = 0;
  uint16_t flagWord = 0;
  uint32_t flaggedFrames = 0;
  int lastFlagCh = 0;
  uint16_t lastFlagWord = 0;

  void reset() { n = 0; started = false; badRun = 0; flagCh = 0; flagWord = 0; }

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
    flagCh = 0; flagWord = 0;
    for (int c = 0; c < IBUS_NCH; c++) {
      uint16_t w = (uint16_t)(buf[2 + 2 * c] | (buf[3 + 2 * c] << 8));
      if ((w & 0xF000) && !flagCh) { flagCh = c + 1; flagWord = w; }
      ch[c] = (uint16_t)(w & 0x0FFF);
    }
    if (flagCh) { flaggedFrames++; lastFlagCh = flagCh; lastFlagWord = flagWord; }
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

// Task 77: a frozen radio. With the transmitter off, the FS-iA6B goes on sending the last frame byte for byte (Task 76:
// no lost-link mark of any kind). A stick held off centre by a hand always jitters (Task 76/77). So: while motion is
// asked for, every good frame identical for limitMs = signal lost. Latched; it clears only once a different frame has
// come AND the command is at neutral. limitMs 0 = the rule off.
struct IbusFrozen {
  uint8_t last[IBUS_LEN];
  bool have = false, latched = false;
  uint32_t sameSinceMs = 0;      // when the first of the identical frames came
  uint32_t changes = 0, latchChanges = 0;

  // Every good frame.
  void frame(const uint8_t f[IBUS_LEN], uint32_t nowMs) {
    if (!have || memcmp(f, last, IBUS_LEN) != 0) { memcpy(last, f, IBUS_LEN); have = true; sameSinceMs = nowMs; changes++; }
  }
  uint32_t ageMs(uint32_t nowMs) const { return have ? (uint32_t)(nowMs - sameSinceMs) : 0; }
  // true while the input must count as signal lost (frozen). motionAsked: throttle or steering outside the dead band,
  // or the ramped target not zero; neutral: throttle and steering inside the dead band.
  bool check(uint32_t nowMs, uint32_t limitMs, bool motionAsked, bool neutral) {
    if (limitMs == 0) { latched = false; return false; }
    if (latched) {
      if (changes != latchChanges && neutral) latched = false;
      else return true;
    }
    if (have && motionAsked && ageMs(nowMs) >= limitMs) { latched = true; latchChanges = changes; return true; }
    return false;
  }
  void reset() { have = false; latched = false; changes = latchChanges = 0; }
};

// Task 79: the lost-link mark. True when the last good frame had any of the top four bits set in any of its 14
// channel words and the rule is on (ibus_flag_lost). readIbus applies it after the timeout and bad-run checks and
// before the failsafe values (a flagged frame usually carries them too), so the stop names it: "signal lost
// (flagged)", handled like the timeout (not latched: a frame without the mark makes the input valid again, and the
// drive's safe start then needs the stick at neutral).
// Caution: Betaflight reads channels 15 to 18 from these same bits on newer receivers; such a receiver would read as
// lost all the time with the rule on (the wheel never arms, safe) until ibus_flag_lost is set false.
static inline bool ibusFlagLost(const IbusParser &p, bool ruleOn) { return ruleOn && p.flagCh != 0; }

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

// Task 84 (v2.9): the radio link checks in readIbus's order, in one place, so the firmware's stop reason and the R
// line's rx= word come from the same decision (and the host tests run this very code). The first that holds wins:
// no frame since the mode began; no valid frame for timeoutMs; badRunLimit bad checksums in a row; the lost-link
// mark (flagged: the mark seen and ibus_flag_lost on); failsafe values on a used channel; frozen (IbusFrozen::check,
// which latches, so it is called only when everything before it passed, as before). IBL_OK: the input is valid.
enum { IBL_OK = 0, IBL_NONE, IBL_TIMEOUT, IBL_BADRUN, IBL_FLAG, IBL_FAILSAFE, IBL_FROZEN };
static inline int ibusLinkCheck(bool have, uint32_t ageMs, uint32_t timeoutMs, uint32_t badRun, uint32_t badRunLimit,
                                bool flagged, bool failsafe, IbusFrozen &fz, uint32_t nowMs, uint32_t frozenMs,
                                bool motionAsked, bool neutral) {
  if (!have) return IBL_NONE;
  if (ageMs > timeoutMs) return IBL_TIMEOUT;
  if (badRun >= badRunLimit) return IBL_BADRUN;
  if (flagged) return IBL_FLAG;
  if (failsafe) return IBL_FAILSAFE;
  if (fz.check(nowMs, frozenMs, motionAsked, neutral)) return IBL_FROZEN;
  return IBL_OK;
}
