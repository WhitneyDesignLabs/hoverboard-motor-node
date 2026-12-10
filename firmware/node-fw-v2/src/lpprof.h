// lpprof.h -- where loop() spends its time (Task 60). Off unless `lpdiag on` over USB; changes nothing when off.
// loop() calls lpdBegin() first and lpdMark("name") after each part. A pass (start of one loop() to the start of the
// next) longer than 20 ms is printed with the time of each part, the time spent outside loop() (other tasks, the
// Arduino core between passes), and the USB command handled in that pass, if any:
//   # lpgap 23456 us at t=1234 ms | serial 12 loopstep 40 ... | outside 21000 | cmd "wifi on"
#pragma once
#include <Arduino.h>
#include <esp_timer.h>

static bool lpdOn = false;
static uint32_t lpdT = 0, lpdStart = 0;
static const char *lpdName[20];
static uint32_t lpdUs[20];
static uint8_t lpdN = 0;
static char lpdCmd[40] = "";
static uint32_t lpdGaps = 0, lpdGapMax = 0, lpdPasses = 0;

static inline void lpdMark(const char *name) {
  if (!lpdOn) return;
  uint32_t t = (uint32_t)esp_timer_get_time();
  if (lpdN < 20) { lpdName[lpdN] = name; lpdUs[lpdN] = t - lpdT; lpdN++; }
  lpdT = t;
}
static inline void lpdNoteCmd(const char *s) {
  if (!lpdOn) return;
  if (!strncmp(s, "cfg set wifi_pass", 17)) s = "cfg set wifi_pass <hidden>";
  snprintf(lpdCmd, sizeof lpdCmd, "%s", s);
}
static void lpdBegin() {
  uint32_t t = (uint32_t)esp_timer_get_time();
  if (!lpdOn) { lpdStart = 0; return; }
  if (lpdStart) {
    uint32_t gap = t - lpdStart;
    lpdPasses++;
    if (gap > lpdGapMax) lpdGapMax = gap;
    if (gap > 20000) {
      lpdGaps++;
      char b[400];
      int k = snprintf(b, sizeof b, "# lpgap %lu us at t=%lu ms |", (unsigned long)gap, (unsigned long)(millis() - gap / 1000));
      for (int i = 0; i < lpdN && k < (int)sizeof b - 40; i++)
        if (lpdUs[i] >= 500) k += snprintf(b + k, sizeof b - k, " %s %lu", lpdName[i], (unsigned long)lpdUs[i]);
      k += snprintf(b + k, sizeof b - k, " | outside %lu", (unsigned long)(t - lpdT));
      if (lpdCmd[0] && k < (int)sizeof b - 50) snprintf(b + k, sizeof b - k, " | cmd \"%s\"", lpdCmd);
      Serial.println(b);
      t = (uint32_t)esp_timer_get_time();          // the print itself is not charged to the next pass
    }
  }
  lpdStart = t; lpdT = t; lpdN = 0; lpdCmd[0] = 0;
}
static char gWebNote[80] = "";          // Task 60 trace: a web handler's note for its request line (heartbeat gap, ...)
