// v2_input.ino -- node-fw-v2: simulated wheel (Stage 2), pot and ibus input modes and injected inputs (Stage 3).
//
// sim on|off            simulated wheel (only stopped). While on, the real speed pin stays at 0; DIR and BRAKE pins
//                       work as usual. A 1 kHz timer turns the applied duty / DIR / BRAKE into counts (src/simwheel.h)
//                       that join the PCNT position and the software count, so every v1.6 command and loop sees them.
//                       Off at every boot; never saved. Shown as sim= on the R and status lines.
// sim stall on|off      hold the simulated wheel at 0 (a forced stall) / let it go.
// input                 the inputs and the drive state now.
// inject pot <0..4095>|off               pot reading instead of the ADC
// inject sw <rev|brake|enable|boot> <0|1|off> switch PIN LEVEL instead of the pin: 0 = LOW = contact closed to ground.
//                                        rev: 0 = reverse; brake (normally closed): 1 = open = BRAKE; enable: 0 = on
// inject ibus good|corrupt|failsafe|stop  built-in frame source every 7 ms: good frames, bad checksums, failsafe
//                                        (throttle 900 us), or nothing (frames missing). The UART is ignored meanwhile.
// inject ibus <hex bytes ...>            raw bytes into the parser, 87 us apart (115200 baud)
// inject ch <1..14> <800..2200>          a channel of the built-in source
// inject off                             every injection off (real pins, UART)
//
// Mode pot: pot wiper on GPIO2 (ADC, internal pull-down: a broken wiper reads 0), forward/reverse switch GPIO11 to
// ground (closed = reverse), brake button GPIO12 NORMALLY CLOSED to ground (open = brake), enable switch GPIO9 to
// ground (closed = enabled); switches on internal pull-ups.
// Mode ibus: FlySky iBUS receive on GPIO13 (UART1, 115200 8N1, RX only, internal pull-up: idle high).
// Both: SAFE START, ramps, reverse and brake behaviour in src/drivectl.h; the speed loop (v) does the rest. Serial
// motion commands are refused while pot or ibus owns the wheel; status and cfg still work. A latched loop fault is
// cleared by the enable input going off then on (or clear).
#include <driver/rtc_io.h>

static const int PIN_POT = 2, PIN_SW_REV = 11, PIN_SW_BRAKE = 12, PIN_SW_EN = 9, PIN_IBUS = 13;

// ---------------------------------------------------------------- simulated wheel
static SimWheel simW;
static long simLast = 0;
static volatile bool simStall = false;
static esp_timer_handle_t simTimer = nullptr;

static void simTick(void *) {
  if (!simOn) return;
  float d = dutyOut > 0 ? dutyOut : 0;
  float sd = dirRev ? d : -d;               // + = DIR R = counts up, as the real wheel
  simW.stall = simStall;
  simW.step(sd, brakeOn, 0.001f);
  long c = simW.counts();
  long n = c - simLast;
  if (!n) return;
  simLast = c;
  double back = 0;                           // time since the last count's crossing
  if (simW.v > 0) back = (simW.pos - (double)c) / simW.v;
  else if (simW.v < 0) back = (simW.pos - (double)(c + 1)) / simW.v;
  if (back < 0) back = 0;
  if (back > 0.001) back = 0.001;
  uint32_t te = (uint32_t)esp_timer_get_time() - (uint32_t)(back * 1e6);
  portENTER_CRITICAL(&mux);
  swPos += n; simCount += n; lastEdgeUs = te;
  portEXIT_CRITICAL(&mux);
}

static bool v2SimCmd(const char *a) {
  char why[128];
  if (!*a) {
    OUT.printf("# sim %s stall=%d v=%.1f counts/s (%.3f turns/s) model: %.0f c/s per %% above %.2f %%, tau %.2f / %.2f / %.2f s\n",
                  simOn ? "on" : "off", simStall ? 1 : 0, simW.v, simW.v / cpr, simW.gain, simW.d0, simW.tauDrive, simW.tauCoast, simW.tauBrake);
    return true;
  }
  if (!strcmp(a, "on") || !strcmp(a, "off")) {
    bool on = a[1] == 'n';
    if (on == simOn) { OUT.printf("# sim already %s\n", a); return true; }
    if (!v2Stopped(why, sizeof why)) { OUT.printf("# sim %s refused: %s\n", a, why); return true; }
    if (on) { simW.v = 0; simLast = simW.counts(); simStall = false; }
    simOn = on;
    if (on) OUT.println("# sim on: SIMULATED WHEEL; the real speed output is held at 0 while sim is on (DIR and BRAKE pins work); off at every boot");
    else OUT.println("# sim off: real wheel");
    return true;
  }
  if (!strcmp(a, "stall on") || !strcmp(a, "stall off")) {
    simStall = a[7] == 'n';
    OUT.printf("# sim stall %s%s\n", simStall ? "on (wheel held at 0)" : "off", simOn ? "" : " (sim is off: no effect until sim on)");
    return true;
  }
  OUT.println("# sim: usage sim | sim on | sim off | sim stall on|off");
  return true;
}

// ---------------------------------------------------------------- injected inputs
static int injPot = -1;                 // raw ADC, -1 = the pin
static int injSw[4] = {-1, -1, -1, -1}; // rev, brake, enable, boot (BOOT button GPIO0) pin levels, -1 = the pins
static int genMode = 0;                 // 0 off (UART), 1 good, 2 corrupt, 3 failsafe, 4 stopped
static uint16_t genCh[IBUS_NCH];
static uint32_t genNextUs = 0;
static const char *const GEN_NAMES[] = {"off", "good", "corrupt", "failsafe", "stop"};

// ---------------------------------------------------------------- iBUS
static IbusParser ibp;
static int ibusRangeNow = 2;             // Task 61: speed-range switch position (0 low, 1 middle, 2 high / none)
static bool ibusHave = false;
static uint32_t ibusLastGoodMs = 0, ibusLastGoodUs = 0;
static bool ibusUart = false;

static void ibusByte(uint8_t b, uint32_t us) {
  if (ibp.feed(b, us) == 1) { ibusHave = true; ibusLastGoodMs = millis(); ibusLastGoodUs = us; }
}
static void ibusPump() {
  uint32_t nowUs = (uint32_t)esp_timer_get_time();
  if (genMode == 0) {
    if (ibusUart) { int k = 0; while (Serial1.available() && k++ < 256) ibusByte((uint8_t)Serial1.read(), (uint32_t)esp_timer_get_time()); }
    return;
  }
  if (genMode == 4) return;
  if ((int32_t)(nowUs - genNextUs) < 0) return;
  genNextUs = nowUs + 7000;
  uint16_t v[IBUS_NCH];
  memcpy(v, genCh, sizeof v);
  if (genMode == 3 && cfg.ibus_thr >= 1) v[cfg.ibus_thr - 1] = 900;
  uint8_t f[IBUS_LEN];
  ibusBuild(v, f, genMode == 2);
  for (int i = 0; i < IBUS_LEN; i++) ibusByte(f[i], nowUs + 87 * i);
}

static bool v2InjectCmd(const char *a) {
  if (!*a) {
    OUT.printf("# inject: pot=%s%d sw rev=%d brake=%d enable=%d (-1 = pin) | ibus source=%s ch=",
                  injPot < 0 ? "pin" : "", injPot < 0 ? 0 : injPot, injSw[0], injSw[1], injSw[2], GEN_NAMES[genMode]);
    for (int i = 0; i < IBUS_NCH; i++) OUT.printf("%s%u", i ? "," : "", genCh[i]);
    OUT.println();
    return true;
  }
  if (!strcmp(a, "off")) {
    injPot = -1; injSw[0] = injSw[1] = injSw[2] = injSw[3] = -1; genMode = 0;
    OUT.println("# inject off: real pins and UART");
    return true;
  }
  if (!strncmp(a, "pot ", 4)) {
    if (!strcmp(a + 4, "off")) { injPot = -1; OUT.println("# inject pot off (ADC)"); return true; }
    float v;
    if (!cfgParseFloat(a + 4, v) || v < 0 || v > 4095 || v != floorf(v)) { OUT.println("# inject pot: 0..4095 or off"); return true; }
    injPot = (int)v; OUT.printf("# inject pot %d\n", injPot);
    return true;
  }
  if (!strncmp(a, "sw ", 3)) {
    char nm[12] = "", val[8] = "";
    if (sscanf(a + 3, "%11s %7s", nm, val) != 2) { OUT.println("# inject sw: usage inject sw <rev|brake|enable|boot> <0|1|off>"); return true; }
    int i = !strcmp(nm, "rev") ? 0 : !strcmp(nm, "brake") ? 1 : !strcmp(nm, "enable") ? 2 : !strcmp(nm, "boot") ? 3 : -1;
    int v = !strcmp(val, "0") ? 0 : !strcmp(val, "1") ? 1 : !strcmp(val, "off") ? -1 : -2;
    if (i < 0 || v < -1) { OUT.println("# inject sw: usage inject sw <rev|brake|enable|boot> <0|1|off>"); return true; }
    injSw[i] = v;
    OUT.printf("# inject sw %s %s\n", nm, v < 0 ? "off (pin)" : (v ? "1 (HIGH, open)" : "0 (LOW, closed to ground)"));
    return true;
  }
  if (!strncmp(a, "ch ", 3)) {
    int c = 0, us = 0;
    if (sscanf(a + 3, "%d %d", &c, &us) != 2 || c < 1 || c > IBUS_NCH || us < 800 || us > 2200) { OUT.println("# inject ch: usage inject ch <1..14> <800..2200>"); return true; }
    genCh[c - 1] = (uint16_t)us;
    OUT.printf("# inject ch %d %d\n", c, us);
    return true;
  }
  if (!strncmp(a, "ibus ", 5)) {
    const char *w = a + 5;
    for (int m = 1; m <= 4; m++) if (!strcmp(w, GEN_NAMES[m])) {
      genMode = m; genNextUs = (uint32_t)esp_timer_get_time();
      OUT.printf("# inject ibus %s at %lu ms%s\n", w, (unsigned long)millis(), m == 4 ? " (frames stop now)" : " (every 7 ms; UART ignored)");
      return true;
    }
    uint8_t bytes[64]; int n = 0;
    const char *p = w;
    while (*p && n < 64) {
      while (*p == ' ') p++;
      if (!*p) break;
      char *e; long v = strtol(p, &e, 16);
      if (e == p || v < 0 || v > 255 || (*e && *e != ' ')) { OUT.println("# inject ibus: hex bytes like 20 40 dc 05 ..., or good|corrupt|failsafe|stop"); return true; }
      bytes[n++] = (uint8_t)v; p = e;
    }
    uint32_t t0 = (uint32_t)esp_timer_get_time();
    uint32_t g0 = ibp.good, b0 = ibp.bad;
    for (int i = 0; i < n; i++) ibusByte(bytes[i], t0 + 87 * i);
    OUT.printf("# inject ibus: %d bytes in; frames good +%lu bad +%lu\n", n, (unsigned long)(ibp.good - g0), (unsigned long)(ibp.bad - b0));
    return true;
  }
  OUT.println("# inject: pot <raw>|off | sw <rev|brake|enable|boot> <0|1|off> | ibus good|corrupt|failsafe|stop|<hex..> | ch <n> <us> | off");
  return true;
}

// ---------------------------------------------------------------- the input modes
static DriveCtl drive;
static bool driveBrakeOwned = false, inputStopping = false;
static PotFilter potF;
static int potRawLast = 0;
static float potThrLast = 0;
static bool lastEnable = false;
static char inWhy[96] = "";
static char inNow[96] = "-";             // why the drive is not running now (input line)
static DriveIn inLast;                   // Task 59: the input as last read (the page shows it), before setup mode or a
static bool inLastOk = false;            // latched fault override its validity

static void modeEnd(int m) {
  if (m == 1) { pinMode(PIN_POT, INPUT); pinMode(PIN_SW_REV, INPUT); pinMode(PIN_SW_BRAKE, INPUT); pinMode(PIN_SW_EN, INPUT); }
  if (m == 2) { if (ibusUart) Serial1.end(); ibusUart = false; pinMode(PIN_IBUS, INPUT); }
}
static void modeBegin(int m) {
  if (m == 1) {
    analogReadResolution(12);
    analogRead(PIN_POT);                                  // attaches the pin to the ADC ...
    gpio_pulldown_en((gpio_num_t)PIN_POT);                // ... then the pull-down (a broken wiper reads 0)
    rtc_gpio_pulldown_en((gpio_num_t)PIN_POT);
    pinMode(PIN_SW_REV, INPUT_PULLUP); pinMode(PIN_SW_BRAKE, INPUT_PULLUP); pinMode(PIN_SW_EN, INPUT_PULLUP);
    potF = PotFilter();
  }
  if (m == 2) {
    Serial1.setRxBufferSize(1024);
    Serial1.begin(115200, SERIAL_8N1, PIN_IBUS, -1);      // RX only
    gpio_pullup_en((gpio_num_t)PIN_IBUS);                 // idle high, no noise with the receiver unplugged
    ibusUart = true;
    ibp.reset(); ibusHave = false;
  }
}
static void driveCfgFromCfg() {
  drive.cfg.speedMax = cfg.speed_max; drive.cfg.rampUp = cfg.ramp_up; drive.cfg.rampDown = cfg.ramp_down;
  drive.cfg.reverse = cfg.reverse; drive.cfg.immMax = cfg.immediate_max; drive.cfg.brakeMode = cfg.brake_mode;
  drive.cfg.brakeHoldMs = cfg.brake_hold_ms; drive.cfg.brakeMaxMs = cfg.brake_max_ms;
}
static void v2ApplyRuntime(bool boot) {
  driveCfgFromCfg();
  if (cfg.mode != inMode) {
    modeEnd(inMode);
    if (driveBrakeOwned) { if (brakeOn) brakeSet(false, "input mode changed"); driveBrakeOwned = false; }   // the input's brake goes with it
    inMode = cfg.mode;
    modeBegin(inMode);
    OUT.printf("# input mode %s%s\n", inWord(), inMode ? ": serial motion commands refused; safe start (throttle to neutral to arm)" : ": v1.6 serial commands");
  }
  if (inMode && !boot) drive.reset("settings changed");
}
static void v2SetupInputs() {
  for (int i = 0; i < IBUS_NCH; i++) genCh[i] = 1500;
  esp_timer_create_args_t ta = {};
  ta.callback = simTick;
  ta.name = "sim";
  if (esp_timer_create(&ta, &simTimer) == ESP_OK) esp_timer_start_periodic(simTimer, 1000);
  else OUT.println("# sim timer FAILED (esp_timer)");
  driveCfgFromCfg();
  modeBegin(inMode);
  drive.reset("power-up");
  OUT.printf("# input mode %s%s | sim off\n", inWord(), inMode ? ": safe start (throttle to neutral to arm)" : ": v1.6 serial commands");
}
static void wdFault(const char *why);
static void inputOnStop(const char *why) {
  if (inputStopping) return;
  if (inMode == 0) { wdFault(why); return; }   // Task 59: the page drive in serial mode
  drive.fault(why, millis());
}
static bool v2Refuse(const char *s) {
  if (inMode == 0) return false;
  static const char *const W[] = {"v ", "pos ", "wig ", "rev", "stopcmp ", "brakerev ", "brakep ", "dir ", "faulttest"};
  bool motion = s[0] == 'p' && (s[1] == ' ' || isdigit((unsigned char)s[1]));
  for (auto w : W) if (!strncmp(s, w, strlen(w))) motion = true;
  if (!motion) return false;
  OUT.printf("# refused %s: mode %s owns the wheel (cfg set mode serial for serial motion commands)\n", s, inWord());
  return true;
}

static DriveIn readPot(float dtMs) {
  DriveIn in;
  int raw = injPot >= 0 ? injPot : analogRead(PIN_POT);
  potRawLast = raw;
  float f = potF.step((float)raw, dtMs, cfg.pot_filter_ms);
  float thr = potToThrottle(f, cfg.pot_min, cfg.pot_max, cfg.pot_dead);
  potThrLast = thr;
  int rev = injSw[0] >= 0 ? injSw[0] : digitalRead(PIN_SW_REV);
  int brk = injSw[1] >= 0 ? injSw[1] : digitalRead(PIN_SW_BRAKE);
  int en = injSw[2] >= 0 ? injSw[2] : digitalRead(PIN_SW_EN);
  bool reverse = cfg.sw_rev && rev == 0;
  float fwd = cfg.fwd_dir == 0 ? -1.0f : 1.0f;            // DIR F = counts down
  in.valid = true;
  in.cmd = thr * fwd * (reverse ? -1.0f : 1.0f);
  in.brakeReq = cfg.sw_brake && brk == 1;
  in.enable = !cfg.sw_enable || en == 0;
  return in;
}
static DriveIn readIbus() {
  DriveIn in;
  uint32_t age = millis() - ibusLastGoodMs;
  int used[5] = {cfg.ibus_thr, cfg.ibus_steer, cfg.ibus_brake, cfg.ibus_enable, cfg.ibus_range};   // Task 61: the range channel too
  in.valid = false;
  if (!ibusHave) snprintf(inWhy, sizeof inWhy, "no iBUS frame yet");
  else if (age > (uint32_t)cfg.ibus_timeout_ms) snprintf(inWhy, sizeof inWhy, "no valid iBUS frame for %lu ms", (unsigned long)age);
  else if (ibp.badRun >= (uint32_t)cfg.ibus_bad_run) snprintf(inWhy, sizeof inWhy, "%lu bad iBUS checksums in a row", (unsigned long)ibp.badRun);
  else if (ibusFailsafe(ibp, used, 5, cfg.ibus_fs_lo, cfg.ibus_fs_hi)) {
    int bad = cfg.ibus_thr;                                 // name the channel that is out of range
    for (int i = 0; i < 5; i++) if (used[i] >= 1 && used[i] <= IBUS_NCH && (ibp.chan(used[i]) < cfg.ibus_fs_lo || ibp.chan(used[i]) > cfg.ibus_fs_hi)) { bad = used[i]; break; }
    snprintf(inWhy, sizeof inWhy, "iBUS failsafe values (ch%d = %u us)", bad, ibp.chan(bad));
  }
  else in.valid = true;
  in.why = inWhy;
  float thr = ibusNorm(ibp.chan(cfg.ibus_thr), cfg.ibus_dead_us);
  float steer = cfg.ibus_steer ? ibusNorm(ibp.chan(cfg.ibus_steer), cfg.ibus_dead_us) : 0;
  float fwd = cfg.fwd_dir == 0 ? -1.0f : 1.0f;
  in.cmd = ibusMix(thr, steer, cfg.ibus_steer_gain, cfg.side == 1) * fwd;
  ibusRangeNow = cfg.ibus_range ? ibusRangePos(ibp.chan(cfg.ibus_range)) : 2;   // Task 61: none = always full
  in.range = cfg.ibus_range ? ibusRangeShare(ibusRangeNow, cfg.range_lo, cfg.range_mid) : 1.0f;
  in.brakeReq = cfg.ibus_brake && ibp.chan(cfg.ibus_brake) > cfg.ibus_sw_on_us;
  in.enable = !cfg.ibus_enable || ibp.chan(cfg.ibus_enable) > cfg.ibus_sw_on_us;
  return in;
}

static void v2InputStatus() {
  OUT.printf("# input mode=%s armed=%d phase=%s vt=%+.3f turns/s wheel=%+.3f turns/s brake=%s%s loop=%s | stopped for: %s | now: %s\n",
                inWord(), drive.armed ? 1 : 0, drive.phName(), drive.vt, lpVm / cpr, brakeOn ? "ON" : "off",
                driveBrakeOwned ? "(input)" : "", loopWord(), drive.armed ? "-" : drive.disarmWhy, inMode ? inNow : "-");
  if (inMode == 1 || injPot >= 0) OUT.printf("# input pot raw=%d throttle=%.3f | sw rev=%d brake=%d enable=%d (pin levels; 0 = closed)\n", potRawLast, potThrLast,
                                                injSw[0] >= 0 ? injSw[0] : digitalRead(PIN_SW_REV), injSw[1] >= 0 ? injSw[1] : digitalRead(PIN_SW_BRAKE),
                                                injSw[2] >= 0 ? injSw[2] : digitalRead(PIN_SW_EN));
  if (inMode == 2 || genMode) OUT.printf("# input ibus frames good=%lu bad=%lu badrun=%lu resync=%lu last good %lu ms ago | thr=%u steer=%u brake=%u enable=%u range=%u (%s, %.2f of top speed) | source=%s\n",
                                            (unsigned long)ibp.good, (unsigned long)ibp.bad, (unsigned long)ibp.badRun, (unsigned long)ibp.resync,
                                            (unsigned long)(ibusHave ? millis() - ibusLastGoodMs : 0), ibp.chan(cfg.ibus_thr), ibp.chan(cfg.ibus_steer),
                                            ibp.chan(cfg.ibus_brake), ibp.chan(cfg.ibus_enable), ibp.chan(cfg.ibus_range),
                                            cfg.ibus_range ? IBUS_RANGE_WORDS[ibusRangeNow] : "no channel",
                                            cfg.ibus_range ? ibusRangeShare(ibusRangeNow, cfg.range_lo, cfg.range_mid) : 1.0f,
                                            genMode ? GEN_NAMES[genMode] : "UART GPIO13");
}

static void v2WifiLoop(uint32_t now);   // v2_wifi.ino
static bool wifiIsOn();

// ---------------------------------------------------------------- bench drive from the setup page (Task 59 Stage 3)
// Only in mode serial with setup mode on. The page arms it (ARM switch) only with the wheel stopped and its slider at
// zero, then sends a heartbeat with the slider every 100 ms; the slider is -1..+1 of the page's top speed
// (drive_max, never above speed_max), forward as fwd_dir, through the drive's ramps and the closed speed loop, as in
// pot mode. No heartbeat for 500 ms or ARM off: ramp to zero at ramp_down, then the brake per brake_mode, disarmed.
// STOP (button, space bar), a loop fault, the stall guard, x on USB, a second page arming, the end of setup mode:
// duty 0 at once, the brake per brake_mode, disarmed. BRAKE: duty 0 and the brake on until the wheel is still (at
// least brake_hold_ms, at most brake_max_ms), disarmed. Re-arming needs the slider at zero and the wheel stopped again.
static void webAct();
static bool wifiIsOn();
static bool encRunning();
static bool wifiIsEnding();                  // Task 61 (v2_wifi.ino): setup mode ending, waiting for the wheel
static const uint32_t WD_BEAT_MS = 500;
static float wdSlider = 0;
static uint32_t wdBeatMs = 0, wdToken = 0, wdLostMs = 0, wdBrakeMs = 0, wdBeats = 0, wdArmMs = 0;
static bool wdLostLogged = true;
static bool wdZeroBraked = false;            // the ramp reached zero with the wheel still turning: braking (run 1:
                                             // the speed loop cannot slow a wheel faster than it coasts, ~3 s on the sim)
static uint32_t wdZeroDoneMs = 0;            // when the target reached zero
static long wdLastStopMs = -1;               // heartbeat loss: last heartbeat -> wheel still (ms), the last time
static uint32_t wdSeq = 0;                   // Task 60: newest heartbeat sequence number taken since the arm
static uint32_t wdLate = 0;                  // Task 60: heartbeats ignored as late (sequence number not newer)
static uint32_t wdStopAt = 0;                // Task 60: millis() of the last stop or disarm (0: none yet)
static void statusCompact(String &out);      // Task 60 (v2_wifi.ino): the drive part of the status, for heartbeat replies
// Task 60: gaps between counted heartbeats since the arm, in 5 ms bins up to 1 s (the last bin: 1 s and over)
static uint32_t wdGapHist[201], wdGapN = 0, wdGapMax = 0;
static void wdGapReset() { memset(wdGapHist, 0, sizeof wdGapHist); wdGapN = 0; wdGapMax = 0; }
static void wdGapAdd(uint32_t g) { wdGapHist[g / 5 < 200 ? g / 5 : 200]++; wdGapN++; if (g > wdGapMax) wdGapMax = g; }
static uint32_t wdGapPct(float q) {          // upper edge of the bin holding the q-th fraction (ms)
  if (!wdGapN) return 0;
  uint32_t want = (uint32_t)ceilf(q * wdGapN), c = 0;
  for (int i = 0; i <= 200; i++) { c += wdGapHist[i]; if (c >= want) return (i + 1) * 5; }
  return 1005;
}
static char wdWhy[112] = "not armed yet";
static char wdBy[20] = "-";
static const char *const WD_NAMES[] = {"off", "armed", "ramping to zero", "stopped", "braking"};
static const char *const BRAKE_WORDS[] = {"coast", "stop", "hold"};

static float wdTop() { return cfg.drive_max < cfg.speed_max ? cfg.drive_max : cfg.speed_max; }
static bool wdStill() { return fabsf(lpVm / cpr) < DriveCtl::STILL; }
static void wdQuietReset() { drive.reset("page drive"); char e[112]; drive.takeEvent(e, sizeof e); }
static void wdOff() {
  wdMode = WD_OFF; wdArmed = false;
  if (brakeOn && driveBrakeOwned) brakeSet(false, "page drive done");
  driveBrakeOwned = false;
  wdQuietReset();
}
// duty 0 at once, brake per brake_mode, disarmed
static void wdStopNow(const char *why) {
  if (wdMode == WD_OFF || wdMode == WD_STOPPED) return;
  bool brk = wdMode == WD_BRAKE;
  wdArmed = false; wdStopAt = millis() ? millis() : 1;
  snprintf(wdWhy, sizeof wdWhy, "%s", why);
  inputStopping = true;
  if (loopMode != LOOP_OFF) loopEnd(why, false);
  inputStopping = false;
  if (!brk) drive.fault(why, millis());
  wdMode = WD_STOPPED;
  webAct();                                  // the setup-mode idle time starts again
  Serial.printf("# drive (page): STOP (%s): duty 0, brake per brake_mode (%s), disarmed | t=%lu ms\n", why,
                BRAKE_WORDS[cfg.brake_mode], (unsigned long)millis());
}
// ramp to zero, then the brake per brake_mode, disarmed
static void wdGentle(const char *why, uint32_t fromMs) {
  if (wdMode != WD_PAGE) return;
  wdArmed = false; wdMode = WD_ZERO; wdLostMs = fromMs; wdLostLogged = false; wdZeroBraked = false; wdZeroDoneMs = 0;
  wdStopAt = millis() ? millis() : 1;
  snprintf(wdWhy, sizeof wdWhy, "%s", why);
  webAct();
  Serial.printf("# drive (page): %s: ramping to zero at %.2f turns/s per s, then brake per brake_mode (%s); disarmed | t=%lu ms\n",
                why, cfg.ramp_down, BRAKE_WORDS[cfg.brake_mode], (unsigned long)millis());
}
static void wdBrakeNow(const char *why) {
  if (inMode != 0) return;
  if (wdMode == WD_PAGE || wdMode == WD_ZERO) {
    inputStopping = true;
    if (loopMode != LOOP_OFF) loopEnd(why, false);
    inputStopping = false;
  }
  wdArmed = false; wdMode = WD_BRAKE; wdBrakeMs = millis(); wdStopAt = millis() ? millis() : 1;
  snprintf(wdWhy, sizeof wdWhy, "%s", why);
  webAct();
  Serial.printf("# drive (page): BRAKE (%s): duty 0, brake on until the wheel is still; disarmed | t=%lu ms\n", why, (unsigned long)millis());
}
// the end of setup mode
static void wdEnd(const char *why) {
  char b[96];
  snprintf(b, sizeof b, "setup mode ended (%s)", why);
  if (wdMode == WD_PAGE || wdMode == WD_ZERO) wdStopNow(b);
}
// a stop or fault from outside (loop fault, stall guard, x on USB)
static void wdFault(const char *why) {
  if (wdMode == WD_PAGE || wdMode == WD_ZERO) wdStopNow(why);
}

// Task 60: "<verb> <page token> <slider> <seq> [s]". seq: the page's sequence number, rising with every message; a
// heartbeat counts (proof of life, new slider) only if its seq is newer than every one taken since the arm (the arm's
// own seq included), so a late one can neither keep the drive alive nor put back an old slider. "s": put the drive
// part of the status after the first line of the reply (the page stops its separate status poll while armed).
static String wdCmd(const char *body, const char *ip) {
  char verb[12] = "", tok[16] = "", flag[4] = "";
  float sl = 0;
  unsigned long seq = 0;
  int n = sscanf(body, "%11s %15s %f %lu %3s", verb, tok, &sl, &seq, flag);
  if (n < 2) return "refused: usage arm|beat|disarm|stop|brake <page token> [slider -1..1] [seq]\n";
  uint32_t t = strtoul(tok, nullptr, 16);
  if (sl > 1) sl = 1;
  if (sl < -1) sl = -1;
  uint32_t now = millis();
  char r[160], why[128];
  if (!strcmp(verb, "beat")) {
    bool mine = wdMode == WD_PAGE && t == wdToken;
    bool fresh = mine && n >= 4 && seq > wdSeq;
    if (lpdOn) snprintf(gWebNote, sizeof gWebNote, "heartbeat %s, %lu ms since the last one counted",
                        fresh ? "counted" : mine ? "late (not counted)" : "not counted", (unsigned long)(now - wdBeatMs));   // trace
    String out;
    if (fresh) { wdGapAdd(now - wdBeatMs); wdSeq = seq; wdBeatMs = now; wdSlider = sl; wdBeats++; out = "ok\n"; }
    else if (mine) { wdLate++; out = "late\n"; }
    else { snprintf(r, sizeof r, "not armed: %s\n", wdWhy); out = r; }
    if (flag[0] == 's') statusCompact(out);
    return out;
  }
  if (!strcmp(verb, "stop")) { wdStopNow("STOP on the page"); return "stopped\n"; }
  if (!strcmp(verb, "brake")) { wdBrakeNow("BRAKE on the page"); return inMode ? "refused: serial mode only\n" : "braking\n"; }
  if (!strcmp(verb, "disarm")) {
    if (wdMode == WD_PAGE && t == wdToken) wdGentle("ARM switched off on the page", now);
    return "disarmed\n";
  }
  if (strcmp(verb, "arm")) return "refused: usage arm|beat|disarm|stop|brake <page token> [slider -1..1]\n";
  // arm
  const char *no = nullptr;
  if (!wifiIsOn()) no = "setup mode is off";
  else if (wifiIsEnding()) no = "setup mode is ending: wait for the wheel to stop";
  else if (inMode != 0) { snprintf(why, sizeof why, "the drive panel works only in mode serial (mode is %s: %s owns the wheel)", inWord(), inMode == 1 ? "the knob" : "the receiver"); no = why; }
  else if (encRunning()) no = "enctest is running";
  else if (faultWhy[0]) { snprintf(why, sizeof why, "a loop fault is latched (%s): clear it over USB first", faultWhy); no = why; }
  else if (wdMode == WD_PAGE) {
    if (t == wdToken) return "armed (already)\n";
    wdStopNow("a second page armed the drive: both disarmed");
    no = "a second page armed the drive: both disarmed";
  }
  else if (fabsf(sl) >= DriveCtl::NEUTRAL) { snprintf(why, sizeof why, "the slider is not at zero (%+.2f): set it to 0 first", sl); no = why; }
  else if (wdMode == WD_ZERO || wdMode == WD_BRAKE) no = "still stopping: wait until the wheel is still";
  else if (!v2Stopped(why, sizeof why)) no = why;
  else if (!wdStill()) { snprintf(why, sizeof why, "the wheel is turning (%.2f turns/s): wait until it is still", lpVm / cpr); no = why; }
  else if (wdTop() <= 0) no = "top speed from the page is 0";
  if (no) {
    Serial.printf("# drive (page): arm refused for %s: %s\n", ip, no);
    snprintf(r, sizeof r, "refused: %s\n", no); return r;
  }
  driveCfgFromCfg();
  if (brakeOn && !driveBrakeOwned) { snprintf(r, sizeof r, "refused: the brake is on from USB (brake off first)\n"); return r; }
  wdQuietReset();
  wdArmed = true; wdMode = WD_PAGE; wdToken = t; wdBeatMs = now; wdArmMs = now; wdSlider = 0; wdBeats = 0; wdLate = 0;
  wdSeq = n >= 4 ? seq : 0;                  // heartbeats sent before this arm are older
  wdGapReset();
  snprintf(wdBy, sizeof wdBy, "%s", ip);
  snprintf(wdWhy, sizeof wdWhy, "armed by %s", ip);
  webAct();
  Serial.printf("# drive (page): ARMED by %s: top speed %.2f turns/s (drive_max %.2f, speed_max %.2f), ramps up %.2f down %.2f, reverse %s, "
                "brake_mode %s; heartbeat needed every %lu ms | t=%lu ms\n", ip, wdTop(), cfg.drive_max, cfg.speed_max, cfg.ramp_up,
                cfg.ramp_down, cfg.reverse == 0 ? "ramp" : cfg.reverse == 1 ? "brake" : "immediate", BRAKE_WORDS[cfg.brake_mode],
                (unsigned long)WD_BEAT_MS, (unsigned long)now);
  return "armed\n";
}

// the input the drive control sees from the page (serial mode, page drive in hand)
static DriveIn wdInput(uint32_t now) {
  DriveIn in;
  in.valid = true; in.why = "";
  if (wdMode == WD_PAGE && now - wdBeatMs > WD_BEAT_MS) {
    char b[80];
    snprintf(b, sizeof b, "no heartbeat from the page for %lu ms", (unsigned long)(now - wdBeatMs));
    wdGentle(b, wdBeatMs);
  }
  float fwd = cfg.fwd_dir == 0 ? -1.0f : 1.0f;
  in.enable = wdMode == WD_PAGE || (wdMode == WD_ZERO && !wdZeroBraked);
  in.cmd = (wdMode == WD_PAGE && cfg.speed_max > 0) ? wdSlider * wdTop() / cfg.speed_max * fwd : 0;
  in.brakeReq = wdMode == WD_BRAKE;
  return in;
}
// after the drive control's step: when is the page drive done
static void wdAfter(uint32_t now) {
  bool still = wdStill();
  if (wdMode == WD_ZERO && drive.vt == 0 && !wdZeroDoneMs) wdZeroDoneMs = now ? now : 1;
  // the target is at zero but the wheel still coasts: brake until it is still, as brake_mode says for a stop
  // (coast: no brake). Without this the wheel coasted ~3 s from 0.5 turns/s on the simulated wheel (run 1).
  if (wdMode == WD_ZERO && !wdZeroBraked && wdZeroDoneMs && !still && cfg.brake_mode != 0) {
    wdZeroBraked = true;
    inputStopping = true;
    if (loopMode != LOOP_OFF) loopEnd("page drive: ramp done, braking", false);
    inputStopping = false;
    drive.fault("ramp to zero done, wheel still turning", now);
    Serial.printf("# drive (page): target at zero %lu ms after %s, wheel at %.2f turns/s: duty 0, brake until still | t=%lu ms\n",
                  (unsigned long)(now - wdLostMs), strstr(wdWhy, "heartbeat") ? "the last heartbeat" : "the disarm",
                  lpVm / cpr, (unsigned long)now);
  }
  if (wdMode == WD_ZERO && !wdLostLogged && drive.vt == 0 && still && drive.ph != DriveCtl::RUN && drive.ph != DriveCtl::BRAKE_REV) {
    wdLostLogged = true;
    wdLastStopMs = (long)(now - wdLostMs);
    Serial.printf("# drive (page): wheel still %ld ms after %s (%s; target at zero after %ld ms) | t=%lu ms\n", wdLastStopMs,
                  strstr(wdWhy, "heartbeat") ? "the last heartbeat" : "the disarm", wdWhy,
                  wdZeroDoneMs ? (long)(wdZeroDoneMs - wdLostMs) : -1L, (unsigned long)now);
  }
  if (wdMode == WD_ZERO && wdLostLogged && drive.ph == DriveCtl::IDLE) wdOff();
  if (wdMode == WD_STOPPED && drive.ph == DriveCtl::IDLE && still) wdOff();
  if (wdMode == WD_BRAKE) {
    uint32_t held = now - wdBrakeMs, least = cfg.brake_hold_ms > 200 ? (uint32_t)cfg.brake_hold_ms : 200;
    if ((still && held >= least) || held > (uint32_t)cfg.brake_max_ms) {
      Serial.printf("# drive (page): BRAKE released after %lu ms (wheel %s)\n", (unsigned long)held, still ? "still" : "NOT still: brake_max_ms reached");
      wdOff();
    }
  }
  // a brake held while neutral (brake_mode hold) ends with setup mode
  if (!wifiIsOn() && (wdMode == WD_ZERO || wdMode == WD_STOPPED) && still &&
      (drive.ph == DriveCtl::HOLD || (drive.ph == DriveCtl::FAULT_BRAKE && cfg.brake_mode == 2))) {
    Serial.println("# drive (page): setup mode ended: the held brake is released");
    wdOff();
  }
}
static void wdPrint() {
  OUT.printf("# drive (page): %s | %s | slider %+.2f of %.2f turns/s | heartbeats %lu (late, ignored: %lu), last %ld ms ago | last stop after heartbeat loss %ld ms | phase %s\n",
             WD_NAMES[wdMode], wdWhy, wdSlider, wdTop(), (unsigned long)wdBeats, (unsigned long)wdLate, wdMode == WD_PAGE ? (long)(millis() - wdBeatMs) : -1L,
             wdLastStopMs, drive.phName());
  OUT.printf("# drive (page) heartbeat gaps since the last arm: %lu, median <= %lu ms, p99 <= %lu ms, worst %lu ms (gap from the arm to the first one included)\n",
             (unsigned long)wdGapN, (unsigned long)wdGapPct(0.5f), (unsigned long)wdGapPct(0.99f), (unsigned long)wdGapMax);
}
static void vstatCmd(const char *a) {
  if (!strcmp(a, "start")) {
    vsN = 0; vsSum = vsSq = 0; vsMax = 0; vsGapMax = 0; vsLastUs = 0; vsT0 = millis(); vsOn = true;
    OUT.println("# vstat start: speed error against the loop's target, each control tick while a speed loop runs");
    return;
  }
  if (!strcmp(a, "stop")) vsOn = false;
  double m = vsN ? vsSum / vsN : 0, rms = vsN ? sqrt(vsSq / vsN) : 0;
  OUT.printf("# vstat: %lu ticks in %lu ms | target %+.3f turns/s | error mean %+.4f rms %.4f max %.4f turns/s | longest gap between control ticks %lu us\n",
             (unsigned long)vsN, (unsigned long)(millis() - vsT0), vsTgt, m, rms, vsMax, (unsigned long)vsGapMax);
}

static void v2Loop(uint32_t now) {
  if (inMode == 2 || genMode) ibusPump();
  v2WifiLoop(now);
  static uint32_t nextUs = 0, lastUs = 0;
  uint32_t nowUs = (uint32_t)esp_timer_get_time();
  if ((int32_t)(nowUs - nextUs) < 0) return;
  nextUs = nowUs + 5000;                               // 200 Hz, as the loop
  float dt = lastUs ? (nowUs - lastUs) / 1e6f : 0.005f;
  lastUs = nowUs;
  if (inMode != 0 && wdMode != WD_OFF) { wdMode = WD_OFF; wdArmed = false; }
  if (inMode == 0 && wdMode == WD_OFF) return;

  DriveIn in;
  if (inMode == 0) in = wdInput(millis());              // Task 59: the page drive (serial mode)
  else {
    in = inMode == 1 ? readPot(dt * 1000.0f) : readIbus();
    inLast = in; inLastOk = true;
    if (brakeOn && !driveBrakeOwned) in.brakeReq = true;   // a serial "brake on" holds
    if (faultWhy[0]) {                                      // a latched loop fault: enable off then on clears it
      if (in.enable && !lastEnable) { OUT.printf("# fault cleared by the enable input (was: %s)\n", faultWhy); faultWhy[0] = 0; }
    }
    lastEnable = in.enable;
    if (wifiIsOn()) { in.valid = false; in.why = "Wi-Fi setup mode on"; }
  }
  if (faultWhy[0]) { in.valid = false; snprintf(inWhy, sizeof inWhy, "loop fault latched: %s", faultWhy); in.why = inWhy; }

  DriveOut o = drive.step(in, lpVm / cpr, dt, millis());
  if (drive.armed) snprintf(inNow, sizeof inNow, "-");
  else snprintf(inNow, sizeof inNow, "%s", !in.valid ? in.why : !in.enable ? "enable off" : in.brakeReq ? "brake input"
                : fabsf(in.cmd) >= DriveCtl::NEUTRAL ? "throttle not at neutral (safe start)" : "arming");
  char ev[112];
  if (drive.takeEvent(ev, sizeof ev)) OUT.printf("# drive: %s | t=%lu ms\n", ev, (unsigned long)millis());

  if (o.brake) {
    if (loopMode != LOOP_OFF) { inputStopping = true; loopEnd("input: brake", false); inputStopping = false; }
    if (!brakeOn) {
      brakeSet(true, "input"); driveBrakeOwned = true;
      if (inMode == 0 && wdStopAt) Serial.printf("# drive (page): brake ON %lu ms after the stop | t=%lu ms\n", (unsigned long)(millis() - wdStopAt), (unsigned long)millis());   // Task 61
    }
  } else if (brakeOn && driveBrakeOwned) { brakeSet(false, "input"); driveBrakeOwned = false; }

  if (o.run && !brakeOn) {
    if (loopMode == LOOP_OFF) {
      if (loopCanStart()) { lpVcmd = 0; lpVprevAbs = 0; lpVchgMs = millis(); loopBegin(LOOP_V); }
      else { inputStopping = true; drive.fault("speed loop could not start", millis()); inputStopping = false; return; }
    }
    if (loopMode == LOOP_V) {
      float nv = o.vt * cpr;
      if (fabsf(nv) < fabsf(lpVcmd)) { lpVprevAbs = fabsf(lpVcmd) > fabsf(lpVm) ? fabsf(lpVcmd) : fabsf(lpVm); lpVchgMs = millis(); }
      lpVcmd = nv;
    }
  } else if (!o.run && loopMode != LOOP_OFF) {
    inputStopping = true; loopEnd("input stop", false); inputStopping = false;
  }
  if (inMode == 0) wdAfter(millis());
}
