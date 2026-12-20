// v2_meas.ino -- node-fw-v2 v2.11 (Task 89): measure this motor. The routine is src/motormeas.h (tested on the PC);
// this tab runs it on the node: open loop through the v1.6 duty path (target, ramped up at 10 %/s; the cap holds as
// always), DIR changed only at duty 0, the BRAKE between the two directions.
//
// Wheel OFF THE GROUND. Mode serial only, the wheel stopped, no loop fault, PWM ok, the brake off.
//   From USB:  motor measure   (refused in setup mode). The 1 s watchdog: send k (or any motion line) at least once a
//              second, as for v; it stops the run like any other stop.
//   From the page: "measure <token> 0 <seq>" on /api/drive, then "mbeat <token> 0 <seq> [s]" every 100 ms; 500 ms with
//              no heartbeat stops it (stop code 17), as the drive panel's dead-man.
// STOP on the page, x, an empty line, any other USB command but s, r and motor result, the stall guard, a PWM fault,
// setup mode starting (USB) or ending (page): duty 0 at once, the brake released, nothing proposed.
//   motor result    the result: per direction the start duty, the slope (counts/s per %) and the zero-speed duty;
//                   the warnings; the proposed gains beside the ones in use
//   motor save      apply the proposed kp ki kv d0, gainset "measured", and cfg save (only stopped, once per result)
//   motor discard   forget the result; nothing changes
// A run that stops itself on a finding (never turned, count the wrong way, ...) is stop code 19.
static MotorMeasure mm;
static bool mmBrake = false;            // the BRAKE is on because the measure asked for it
static bool mmSaved = false;            // the result was applied and saved
static uint32_t mmToken = 0, mmBeatMs = 0, mmSeq = 0;
static float mmCurKp = 0, mmCurKi = 0, mmCurKv = 0, mmCurD0 = 0;   // the gains in use when it started

static bool mmCanStart(int by, char *why, size_t n) {
  if (inMode != 0) { snprintf(why, n, "motor measure works in mode serial (mode is %s)", inWord()); return false; }
  if (by == 1 && wifiIsOn()) { snprintf(why, n, "Wi-Fi setup mode is on: use the page's Measure, or wifi off first"); return false; }
  if (by == 2 && !wifiIsOn()) { snprintf(why, n, "setup mode is off"); return false; }
  if (encRunning()) { snprintf(why, n, "enctest is running"); return false; }
  if (faultWhy[0]) { snprintf(why, n, "a loop fault is latched (%s): clear it first", faultWhy); return false; }
  if (modeDac || !pwmOk) { snprintf(why, n, "needs mode pwm with the PWM output ok (out=%s)", outWord()); return false; }
  if (brakeOn) { snprintf(why, n, "the brake is on (brake off first)"); return false; }
  if (wdMode != WD_OFF) { snprintf(why, n, "the drive panel is in use (%s)", WD_NAMES[wdMode]); return false; }
  if (mmOn) { snprintf(why, n, "motor measure is already running"); return false; }
  if (!v2Stopped(why, n)) return false;
  return true;
}
static void mmStart(int by, uint32_t now) {
  cfgCapture();
  mmCurKp = gKp; mmCurKi = gKi; mmCurKv = gKv; mmCurD0 = gD0;
  mm.begin(now, pcntPos(), maxDuty(), cpr);
  mmOn = true; mmBy = by; mmSaved = false; mmBrake = false;
  if (by == 1) cmdWd.feed(now);                         // the watchdog counts from here
  Serial.printf("# motor measure: started from %s | WHEEL OFF THE GROUND | DIR F then DIR R, open loop, at most the cap %.1f %%, "
                "under 30 s; %s ends it | t=%lu ms\n", by == 1 ? "USB" : "the page", maxDuty(),
                by == 1 ? "x, any other command or no k for 1 s" : "STOP or a lost heartbeat", (unsigned long)now);
}
static void mmPrint() {
  const MotorMeasure &m = mm;
  if (m.ph == MotorMeasure::IDLE) { OUT.println("# motor result: none (motor measure first)"); return; }
  OUT.printf("# motor result: %s%s%s | %s\n", m.running() ? "running: " : "", m.running() ? m.phWord() : m.msg,
             m.running() ? (m.dir ? " (DIR R)" : " (DIR F)") : "", mmSaved ? "SAVED" : m.proposed ? "not applied (motor save or motor discard)" : "nothing to apply");
  for (int d = 0; d < 2; d++) {
    const MeasDir &r = m.res[d];
    if (!r.n) continue;
    char lv[96] = ""; size_t u = 0;
    for (int i = 0; i < r.n && u < sizeof lv; i++) u += snprintf(lv + u, sizeof lv - u, "%s%.1f%%:%.0f", i ? " " : "", r.d[i], r.v[i]);
    OUT.printf("# motor result DIR %c: start %.2f %% | slope %.1f counts/s per %% | zero-speed duty %.2f %% | levels (duty:counts/s) %s\n",
               d ? 'R' : 'F', r.start, r.slope, r.zero, lv);
  }
  if (m.warn[0]) OUT.printf("# motor result WARNING: %s\n", m.warn);
  if (m.proposed)
    OUT.printf("# motor result proposed: kp %.2f ki %.1f kv %.2f d0 %.2f (slope %.1f, Task 72 scaling) | in use: kp %.2f ki %.1f kv %.2f d0 %.2f\n",
               m.kp, m.ki, m.kv, m.d0, m.S, mmCurKp, mmCurKi, mmCurKv, mmCurD0);
}
// any stop (stopNow): the measure ends at once; duty 0 is stopNow's own; the measure's brake is released (coast)
static void mmEnd(const char *why) {
  if (!mmOn) return;
  mmOn = false;
  mm.abort(why);
  target = 0;
  if (mmBrake) { mmBrake = false; brakeSet(false, "motor measure ended"); }
  Serial.printf("# motor measure: stopped (%s): duty 0, brake off; nothing changed | t=%lu ms\n", why, (unsigned long)millis());
}
static void mmLoop(uint32_t now) {
  if (!mmOn) return;
  if (mmBy == 2 && now - mmBeatMs > WD_BEAT_MS) {
    char b[96]; snprintf(b, sizeof b, "no heartbeat from the page for %lu ms (motor measure)", (unsigned long)(now - mmBeatMs));
    stopNow(b); return;
  }
  if (mmBy == 2 && !wifiIsOn()) { stopNow("setup mode ended (motor measure)"); return; }
  if (mmBy == 1 && wifiIsOn()) { stopNow("Wi-Fi setup mode on"); return; }
  if (inMode != 0) { stopNow("mode changed"); return; }
  if (modeDac || !pwmOk || pinFault) { stopNow("PWM output not ok"); return; }
  MeasOut o = mm.step(now, pcntPos());
  if (o.dirR != dirRev) {                               // DIR only at duty 0
    target = 0;
    if (duty == 0) { if (o.dirR) dirReverse(); else dirForward(); }
  } else target = o.duty > maxDuty() ? maxDuty() : o.duty;
  if (o.brake && !brakeOn) { brakeSet(true, "motor measure"); mmBrake = true; }
  if (!o.brake && mmBrake) { mmBrake = false; if (brakeOn) brakeSet(false, "motor measure"); }
  if (o.brake) target = 0;
  if (!mm.running()) {                                  // ended by itself: done, or a finding
    mmOn = false; target = 0;
    if (mmBrake) { mmBrake = false; if (brakeOn) brakeSet(false, "motor measure"); }
    if (mm.ph == MotorMeasure::FAILED) {
      char b[200]; snprintf(b, sizeof b, "motor measure: %s", mm.msg);
      stopNow(b);                                       // stop code 19
      Serial.printf("# motor measure: STOPPED ON A FINDING: %s | t=%lu ms\n", mm.msg, (unsigned long)now);
    } else Serial.printf("# motor measure: %s | t=%lu ms\n", mm.msg, (unsigned long)now);
    mmPrint();
  }
}
static bool mmSave(char *why, size_t n) {
  if (!mm.proposed || mm.ph != MotorMeasure::DONE) { snprintf(why, n, "no result to save (motor measure first)"); return false; }
  if (mmSaved) { snprintf(why, n, "this result is saved already"); return false; }
  if (!v2Stopped(why, n)) return false;
  cfgCapture();
  NodeCfg c = cfg;
  c.kp = mm.kp; c.ki = mm.ki; c.kv = mm.kv; c.d0 = mm.d0;
  snprintf(c.gainset, sizeof c.gainset, "measured");
  if (!cfgCross(c, why, n)) return false;
  cfg = c;
  cfgApplyGains(cfg);
  v2ApplyRuntime(false);
  presetsDirty = true;
  if (!v2SaveDoc()) { snprintf(why, n, "applied, but the save FAILED (file system)"); return false; }
  mmSaved = true;
  return true;
}
static bool mmCmd(const char *a) {
  char why[160];
  if (!strcmp(a, "measure")) {
    if (!mmCanStart(1, why, sizeof why)) { OUT.printf("# motor measure refused: %s\n", why); return true; }
    mmStart(1, millis());
    return true;
  }
  if (!strcmp(a, "result") || !*a) { mmPrint(); return true; }
  if (!strcmp(a, "save")) {
    if (mmSave(why, sizeof why))
      OUT.printf("# motor save: kp %.2f ki %.1f kv %.2f d0 %.2f in use and saved (gainset measured; save #%lu)\n", gKp, gKi, gKv, gD0, (unsigned long)setSaves);
    else OUT.printf("# motor save refused: %s\n", why);
    return true;
  }
  if (!strcmp(a, "discard")) {
    if (mmOn) { OUT.println("# motor discard refused: motor measure is running (STOP or x)"); return true; }
    bool had = mm.ph != MotorMeasure::IDLE;
    mm.clear(); mmSaved = false;
    OUT.printf("# motor discard: %s; the settings are as they were\n", had ? "result forgotten" : "nothing to forget");
    return true;
  }
  OUT.println("# motor: usage motor measure | motor result | motor save | motor discard (wheel off the ground; mode serial)");
  return true;
}
// the page's verbs (wdCmd, v2_input.ino): "measure <token> 0 <seq>" and "mbeat <token> 0 <seq> [s]"
static String mmWebCmd(const char *verb, uint32_t t, unsigned long seq, int n, const char *flag, const char *ip) {
  uint32_t now = millis();
  char r[200], why[160];
  if (!strcmp(verb, "measure")) {
    if (!mmCanStart(2, why, sizeof why)) {
      Serial.printf("# motor measure (page): refused for %s: %s\n", ip, why);
      snprintf(r, sizeof r, "refused: %s\n", why); return r;
    }
    mmToken = t; mmBeatMs = now; mmSeq = n >= 4 ? seq : 0;
    webAct();
    mmStart(2, now);
    return "measuring\n";
  }
  // mbeat
  String out;
  bool mine = mmOn && mmBy == 2 && t == mmToken;
  if (mine && n >= 4 && seq > mmSeq) { mmSeq = seq; mmBeatMs = now; out = "ok\n"; }
  else if (mine) out = "late\n";
  else { snprintf(r, sizeof r, "not measuring: %s\n", mm.ph == MotorMeasure::IDLE ? "-" : mm.msg); out = r; }
  if (strchr(flag, 's')) statusCompact(out);
  return out;
}
