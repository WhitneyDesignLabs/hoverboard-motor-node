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
// inject ibus good|corrupt|failsafe|stop|lostmark  built-in frame source every 7 ms: good frames, bad checksums,
//                                        failsafe (throttle 900 us), nothing (frames missing), or (Task 79) good frames
//                                        whose throttle word carries the lost-link mark 0x2000 (value unchanged).
//                                        The UART is ignored meanwhile.
// inject ibus <hex bytes ...>            raw bytes into the parser, 87 us apart (115200 baud)
// inject ch <1..14> <800..2200>          a channel of the built-in source
// inject off                             every injection off (real pins, UART)
//
// Mode pot: pot wiper on GPIO2 (ADC, internal pull-down: a broken wiper reads 0), forward/reverse switch GPIO11 to
// ground (closed = reverse), brake button GPIO12 NORMALLY CLOSED to ground (open = brake), enable switch GPIO1 to
// ground (closed = enabled; v2.11, was GPIO9, kept free for CAN TX); switches on internal pull-ups.
// Mode ibus: FlySky iBUS receive on GPIO13 (UART1, 115200 8N1, RX only, internal pull-up: idle high).
// v2.11 (Task 89): with ibus_auto set and that switch on, the speed target comes from USB v (the radio-to-USB
// handover, src/nodeiface.h Handover); a channel line C every ibus_line_ms in radio mode.
// Both: SAFE START, ramps, reverse and brake behaviour in src/drivectl.h; the speed loop (v) does the rest. Serial
// motion commands are refused while pot or ibus owns the wheel; status and cfg still work. A latched loop fault is
// cleared by the enable input going off then on (or clear).
#include <driver/rtc_io.h>

static const int PIN_POT = 2, PIN_SW_REV = 11, PIN_SW_BRAKE = 12, PIN_SW_EN = 1, PIN_IBUS = 13;   // v2.11: enable GPIO1 (was 9)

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
static int genMode = 0;                 // 0 off (UART), 1 good, 2 corrupt, 3 failsafe, 4 stopped, 5 lostmark (Task 79)
static uint16_t genCh[IBUS_NCH];
static uint32_t genNextUs = 0;
static const char *const GEN_NAMES[] = {"off", "good", "corrupt", "failsafe", "stop", "lostmark"};
static const int GEN_LAST = 5;

// ---------------------------------------------------------------- iBUS
static IbusParser ibp;
static IbusFrozen ibFrozen;              // Task 77: a frozen radio (transmitter off, receiver repeating its last frame)
static int ibusRangeNow = 2;             // Task 61: speed-range switch position (0 low, 1 middle, 2 high / none)
static bool ibusHave = false;
static uint32_t ibusLastGoodMs = 0, ibusLastGoodUs = 0;
static bool ibusUart = false;
static int ibusLink = IBL_NONE;          // Task 84: the last radio link check (ibus.h ibusLinkCheck), for rx= on R
static Handover ho;                      // v2.11 (Task 89): the radio-to-USB handover (src/nodeiface.h)
static void hoFeed(uint32_t now) { ho.feed(now); }

// Task 76: raw capture for study ("ibraw on|off"). Every burst of bytes from the receiver, cut at a gap of 1.5 ms or
// more (a frame is 32 bytes in 2.8 ms, one every 7 ms), whole and unmasked, whatever its header or checksum. Printed
// from the main loop as "IB <us of first byte> <len> <parser good count> <hex>" only while the USB has room; what
// does not fit is counted, never waited for. Nothing in the drive reads it.
struct IbRaw { uint32_t us; uint32_t good; uint8_t len; uint8_t f[48]; };
static IbRaw ibRaw[64];
static uint16_t ibRawHead = 0, ibRawTail = 0;
static uint32_t ibRawDrop = 0, ibRawN = 0, ibRawLastUs = 0;
static bool ibRawOn = false;
static IbRaw ibRawCur;
static void ibRawClose() {
  if (!ibRawCur.len) return;
  ibRawCur.good = ibp.good;
  uint16_t nx = (ibRawHead + 1) & 63;
  if (nx == ibRawTail) ibRawDrop++;
  else { ibRaw[ibRawHead] = ibRawCur; ibRawHead = nx; }
  ibRawCur.len = 0;
}
static void ibRawByte(uint8_t b, uint32_t us) {
  if (ibRawCur.len && (uint32_t)(us - ibRawLastUs) >= 1500) ibRawClose();
  if (!ibRawCur.len) ibRawCur.us = us;
  ibRawCur.f[ibRawCur.len++] = b;
  ibRawLastUs = us;
  if (ibRawCur.len >= sizeof ibRawCur.f) ibRawClose();
}
static void ibRawPrint() {
  if (ibRawCur.len && (uint32_t)((uint32_t)esp_timer_get_time() - ibRawLastUs) >= 1500) ibRawClose();
  char line[150];
  while (ibRawTail != ibRawHead && Serial.availableForWrite() >= (int)sizeof line) {
    const IbRaw &r = ibRaw[ibRawTail];
    int k = snprintf(line, sizeof line, "IB %lu %u %lu ", (unsigned long)r.us, (unsigned)r.len, (unsigned long)r.good);
    for (int i = 0; i < r.len && k < (int)sizeof line - 3; i++) k += snprintf(line + k, sizeof line - k, "%02x", r.f[i]);
    Serial.println(line); ibRawN++;
    ibRawTail = (ibRawTail + 1) & 63;
  }
}
static void ibusByte(uint8_t b, uint32_t us) {
  if (ibRawOn) ibRawByte(b, us);
  if (ibp.feed(b, us) == 1) { ibusHave = true; ibusLastGoodMs = millis(); ibusLastGoodUs = us; ibFrozen.frame(ibp.buf, ibusLastGoodMs); }
}
static bool v2IbRawCmd(const char *a) {
  if (!strcmp(a, "on")) {
    ibRawHead = ibRawTail = 0; ibRawCur.len = 0; ibRawDrop = ibRawN = 0; ibRawOn = true;
    OUT.printf("# ibraw on at %lu us: IB <us> <len> <good> <hex>, every burst from the receiver (mode ibus only)%s\n",
               (unsigned long)esp_timer_get_time(), inMode == 2 ? "" : " -- NOT in mode ibus: nothing will come");
    return true;
  }
  if (!strcmp(a, "off")) { ibRawOn = false; ibRawPrint(); }
  OUT.printf("# ibraw %s: %lu bursts printed, %lu dropped (USB full)\n", ibRawOn ? "on" : "off", (unsigned long)ibRawN, (unsigned long)ibRawDrop);
  return true;
}
static void ibusPump() {
  uint32_t nowUs = (uint32_t)esp_timer_get_time();
  if (genMode == 0) {
    if (ibusUart) { int k = 0; while (Serial1.available() && k++ < 256) ibusByte((uint8_t)Serial1.read(), (uint32_t)esp_timer_get_time()); }
    if (ibRawOn) ibRawPrint();
    return;
  }
  if (genMode == 4) return;
  if ((int32_t)(nowUs - genNextUs) < 0) return;
  genNextUs = nowUs + 7000;
  uint16_t v[IBUS_NCH];
  memcpy(v, genCh, sizeof v);
  if (genMode == 3 && cfg.ibus_thr >= 1) v[cfg.ibus_thr - 1] = 900;
  if (genMode == 5 && cfg.ibus_thr >= 1) v[cfg.ibus_thr - 1] |= 0x2000;   // Task 79: the lost-link mark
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
    for (int m = 1; m <= GEN_LAST; m++) if (!strcmp(w, GEN_NAMES[m])) {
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
      if (e == p || v < 0 || v > 255 || (*e && *e != ' ')) { OUT.println("# inject ibus: hex bytes like 20 40 dc 05 ..., or good|corrupt|failsafe|stop|lostmark"); return true; }
      bytes[n++] = (uint8_t)v; p = e;
    }
    uint32_t t0 = (uint32_t)esp_timer_get_time();
    uint32_t g0 = ibp.good, b0 = ibp.bad;
    for (int i = 0; i < n; i++) ibusByte(bytes[i], t0 + 87 * i);
    OUT.printf("# inject ibus: %d bytes in; frames good +%lu bad +%lu\n", n, (unsigned long)(ibp.good - g0), (unsigned long)(ibp.bad - b0));
    return true;
  }
  OUT.println("# inject: pot <raw>|off | sw <rev|brake|enable|boot> <0|1|off> | ibus good|corrupt|failsafe|stop|lostmark|<hex..> | ch <n> <us> | off");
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
    ibp.reset(); ibusHave = false; ibFrozen.reset(); ibusLink = IBL_NONE;
    ho.reset();
  }
}
static void driveCfgFromCfg() {
  drive.cfg.speedMax = cfg.speed_max;
  drive.cfg.rampUp = cfgRampRate(cfg.speed_max, cfg.ramp_up_s);         // Task 91: seconds to and from the top speed
  drive.cfg.rampDown = cfgRampRate(cfg.speed_max, cfg.ramp_down_s);
  drive.cfg.brakeStopAbove = cfg.brake_stop_above;                      // Task 91 (v2.12a): full brake on a stop above this
  drive.cfg.reverse = cfg.reverse; drive.cfg.immMax = cfg.immediate_max; drive.cfg.brakeMode = cfg.brake_mode;
  drive.cfg.brakeHoldMs = cfg.brake_hold_ms; drive.cfg.brakeMaxMs = cfg.brake_max_ms;
  drive.cfg.brakeRelease = cfg.brake_release;           // Task 74
}
static void v2ApplyRuntime(bool boot) {
  driveCfgFromCfg();
  if (cfg.mode != inMode) {
    stops.note(STOP_SETTINGS);                           // Task 82: a mode change ends an armed drive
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
  if (inMode == 2 && !strncmp(s, "v ", 2) && cfg.ibus_auto && ho.src == SRC_USB) {   // v2.11: the handover
    float x = 0;
    if (sscanf(s + 2, "%f", &x) != 1 || fabsf(x) > vLimit()) { OUT.printf("# v: usage v <turns/s, signed, |v| <= %g>\n", vLimit()); return true; }
    if (!drive.armed) { OUT.printf("# v %+.3f dropped: the drive is stopped (%s); it arms at 0, then the next v drives\n", x, drive.disarmWhy); return true; }
    ho.takeV(x, millis());
    float share = cfg.ibus_range ? ibusRangeShare(ibusRangeNow, cfg.range_lo, cfg.range_mid) : 1.0f;   // Task 90: the range switch
    float lim = cfg.speed_max * share;                                                                  // governs USB v too
    if (fabsf(x) > lim) {
      if (cfg.ibus_range && share < 1.0f) OUT.printf("# v %+.3f turns/s (radio handover: USB drives; held to %.2f: range switch %s, %.2f of speed_max %.2f)\n",
                                                   x, lim, IBUS_RANGE_WORDS[ibusRangeNow], share, cfg.speed_max);
      else OUT.printf("# v %+.3f turns/s (radio handover: USB drives; held to speed_max %.2f)\n", x, cfg.speed_max);
    } else OUT.printf("# v %+.3f turns/s (radio handover: USB drives)\n", x);
    return true;
  }
  static const char *const W[] = {"v ", "pos ", "wig ", "rev", "stopcmp ", "brakerev ", "brakep ", "dir ", "faulttest"};
  bool motion = s[0] == 'p' && (s[1] == ' ' || isdigit((unsigned char)s[1]));
  for (auto w : W) if (!strncmp(s, w, strlen(w))) motion = true;
  if (!motion) return false;
  if (inMode == 2 && cfg.ibus_auto && !strncmp(s, "v ", 2))
    OUT.printf("# refused %s: the radio's handover switch (channel %d) is off: the radio owns the wheel\n", s, (int)cfg.ibus_auto);
  else OUT.printf("# refused %s: mode %s owns the wheel (cfg set mode serial for serial motion commands)\n", s, inWord());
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
  driveInPot(in, cfg.sw_brake, brk, cfg.sw_enable, en);   // Task 74: the brake button is a deliberate brake (brake_release)
  return in;
}
static DriveIn readIbus() {
  DriveIn in;
  uint32_t age = millis() - ibusLastGoodMs;
  int used[6] = {cfg.ibus_thr, cfg.ibus_steer, cfg.ibus_brake, cfg.ibus_enable, cfg.ibus_range, cfg.ibus_auto};   // Task 61: range; v2.11: handover
  in.valid = false;
  float thr = ibusNorm(ibp.chan(cfg.ibus_thr), cfg.ibus_dead_us);
  float steer = cfg.ibus_steer ? ibusNorm(ibp.chan(cfg.ibus_steer), cfg.ibus_dead_us) : 0;
  bool sticksNeutral = thr == 0 && steer == 0;                       // Task 77: inside the dead band
  // or the ramped target not yet zero. v2.11: not while USB drives (handover): a transmitter left alone at neutral
  // sends the same frames for many seconds (Task 76) and must not stop a PC drive as frozen; lost link still does
  bool motionAsked = !sticksNeutral || (ho.src == SRC_RADIO && fabsf(drive.vt) > 1e-4f);
  // Task 84: the checks in one place (ibus.h), so the stop reason and the R line's rx= word agree; same order and texts
  bool fs = ibusFailsafe(ibp, used, 6, cfg.ibus_fs_lo, cfg.ibus_fs_hi);
  ibusLink = ibusLinkCheck(ibusHave, age, (uint32_t)cfg.ibus_timeout_ms, ibp.badRun, (uint32_t)cfg.ibus_bad_run,
                           ibusFlagLost(ibp, cfg.ibus_flag_lost != 0), fs, ibFrozen, millis(), (uint32_t)cfg.ibus_frozen_ms,
                           motionAsked, sticksNeutral);
  switch (ibusLink) {
    case IBL_NONE: snprintf(inWhy, sizeof inWhy, "no iBUS frame yet"); break;
    case IBL_TIMEOUT: snprintf(inWhy, sizeof inWhy, "no valid iBUS frame for %lu ms", (unsigned long)age); break;
    case IBL_BADRUN: snprintf(inWhy, sizeof inWhy, "%lu bad iBUS checksums in a row", (unsigned long)ibp.badRun); break;
    case IBL_FLAG: snprintf(inWhy, sizeof inWhy, "signal lost (flagged)"); break;   // Task 79: the receiver's lost-link mark
    case IBL_FAILSAFE: {
      int bad = cfg.ibus_thr;                                 // name the channel that is out of range
      for (int i = 0; i < 6; i++) if (used[i] >= 1 && used[i] <= IBUS_NCH && (ibp.chan(used[i]) < cfg.ibus_fs_lo || ibp.chan(used[i]) > cfg.ibus_fs_hi)) { bad = used[i]; break; }
      snprintf(inWhy, sizeof inWhy, "iBUS failsafe values (ch%d = %u us)", bad, ibp.chan(bad));
      break;
    }
    case IBL_FROZEN: snprintf(inWhy, sizeof inWhy, "signal lost (frozen)"); break;   // Task 77
    default: in.valid = true;
  }
  in.why = inWhy;
  float fwd = cfg.fwd_dir == 0 ? -1.0f : 1.0f;
  in.cmd = ibusMix(thr, steer, cfg.ibus_steer_gain, cfg.side == 1) * fwd;
  ibusRangeNow = cfg.ibus_range ? ibusRangePos(ibp.chan(cfg.ibus_range)) : 2;   // Task 61: none = always full
  in.range = cfg.ibus_range ? ibusRangeShare(ibusRangeNow, cfg.range_lo, cfg.range_mid) : 1.0f;
  driveInIbus(in, cfg.ibus_brake, cfg.ibus_brake ? ibp.chan(cfg.ibus_brake) : 0, cfg.ibus_enable,   // Task 74: the brake
              cfg.ibus_enable ? ibp.chan(cfg.ibus_enable) : 0, cfg.ibus_sw_on_us);           // channel: brake_release
  // v2.11: the handover. A change of source is a stop for this step (code 18); USB: v as a share of speed_max
  uint32_t now = millis();
  int chg = handoverApply(ho, in, cfg.ibus_auto, cfg.ibus_auto ? ibp.chan(cfg.ibus_auto) : 0, cfg.ibus_sw_on_us, cfg.speed_max, now);
  if (chg) OUT.printf("# handover: %s (ch%d = %u us)%s | t=%lu ms\n", chg > 0 ? "speed from USB v; the sticks are ignored for speed" : "speed from the radio again",
                      (int)cfg.ibus_auto, ibp.chan(cfg.ibus_auto), chg > 0 ? ": target 0 until a v arrives" : ": the stick must be at neutral first", (unsigned long)now);
  if (ho.stale(now, fabsf(drive.vt) > 1e-4f)) {            // USB drives, no v or k for over 1 s: the watchdog
    ho.dropV();
    if (drive.armed) { stops.note(STOP_WATCHDOG); drive.fault("watchdog", now); OUT.printf("# stop (watchdog): no v or k for 1 s while USB drives (handover) | t=%lu ms\n", (unsigned long)now); }
  }
  return in;
}

// Task 79: "none seen", or "LOST: ch2 word 0x23E8 in the last frame (12 frames so far)", or the last one seen
static const char *ibFlagWord() {
  static char w[96];
  if (ibp.flagCh) snprintf(w, sizeof w, "%s: ch%d word 0x%04X in the last frame (%lu so far)", cfg.ibus_flag_lost ? "LOST" : "IGNORED (ibus_flag_lost off)",
                           ibp.flagCh, ibp.flagWord, (unsigned long)ibp.flaggedFrames);
  else if (ibp.flaggedFrames) snprintf(w, sizeof w, "none now (%lu seen, last ch%d word 0x%04X)", (unsigned long)ibp.flaggedFrames, ibp.lastFlagCh, ibp.lastFlagWord);
  else snprintf(w, sizeof w, "none seen");
  return w;
}
// Task 77: "1500 ms", "off", or "LATCHED at 1500 ms"
static const char *ibFrozenWord() {
  static char w[32];
  if (cfg.ibus_frozen_ms <= 0) return "off";
  snprintf(w, sizeof w, "%s%.0f ms", ibFrozen.latched ? "LATCHED at " : "", cfg.ibus_frozen_ms);
  return w;
}
static const char *hoWord() {   // v2.11: "off (ibus_auto 0)" or "ch6 = 1000 us: radio drives" / "...: USB drives, v +0.500"
  static char w[80];
  if (!cfg.ibus_auto) return "off (ibus_auto 0)";
  if (ho.src == SRC_USB) snprintf(w, sizeof w, "ch%d = %u us: USB drives, %s", (int)cfg.ibus_auto, ibp.chan(cfg.ibus_auto),
                                  ho.haveV ? (String("v ") + String(ho.v, 3)).c_str() : "no v since the switch (target 0)");
  else snprintf(w, sizeof w, "ch%d = %u us: the radio drives", (int)cfg.ibus_auto, ibp.chan(cfg.ibus_auto));
  return w;
}
static void v2InputStatus() {
  char line[420];                         // Task 84: each line built first, then sent whole (v2_cfg.ino)
  int k = snprintf(line, sizeof line, "# input mode=%s armed=%d phase=%s vt=%+.3f turns/s wheel=%+.3f turns/s brake=%s%s loop=%s brake_release=%s | stopped for: %s | now: %s\n",
                inWord(), drive.armed ? 1 : 0, drive.phName(), drive.vt, lpVm / cpr, brakeOn ? "ON" : "off",
                driveBrakeOwned ? "(input)" : "", loopWord(), inMode == 1 ? "neutral (pot mode: always)" : cfg.brake_release ? "neutral" : "resume",   // Task 79
                drive.armed ? "-" : drive.disarmWhy, inMode ? inNow : "-");
  outWhole(line, k, sizeof line);
  if (inMode == 1 || injPot >= 0) { k = snprintf(line, sizeof line, "# input pot raw=%d throttle=%.3f | sw rev=%d brake=%d enable=%d (pin levels; 0 = closed)\n", potRawLast, potThrLast,
                                                injSw[0] >= 0 ? injSw[0] : digitalRead(PIN_SW_REV), injSw[1] >= 0 ? injSw[1] : digitalRead(PIN_SW_BRAKE),
                                                injSw[2] >= 0 ? injSw[2] : digitalRead(PIN_SW_EN));
                                    outWhole(line, k, sizeof line); }
  if (inMode == 2 || genMode) { k = snprintf(line, sizeof line, "# input ibus frames good=%lu bad=%lu badrun=%lu resync=%lu last good %lu ms ago | unchanged %lu ms (frozen stop %s) | lost-link mark %s (rule %s) | thr=%u steer=%u brake=%u enable=%u range=%u (%s, %.2f of top speed) | source=%s | handover %s\n",
                                            (unsigned long)ibp.good, (unsigned long)ibp.bad, (unsigned long)ibp.badRun, (unsigned long)ibp.resync,
                                            (unsigned long)(ibusHave ? millis() - ibusLastGoodMs : 0),
                                            (unsigned long)ibFrozen.ageMs(millis()), ibFrozenWord(), ibFlagWord(), cfg.ibus_flag_lost ? "on" : "off",
                                            ibp.chan(cfg.ibus_thr), ibp.chan(cfg.ibus_steer),
                                            ibp.chan(cfg.ibus_brake), ibp.chan(cfg.ibus_enable), ibp.chan(cfg.ibus_range),
                                            cfg.ibus_range ? IBUS_RANGE_WORDS[ibusRangeNow] : "no channel",
                                            cfg.ibus_range ? ibusRangeShare(ibusRangeNow, cfg.range_lo, cfg.range_mid) : 1.0f,
                                            genMode ? GEN_NAMES[genMode] : "UART GPIO13", hoWord());
                                outWhole(line, k, sizeof line); }
}

// Task 84: the speed target now, turns/s, wire sign: the pot, radio or page drive's target, else a running v loop's,
// else 0 (pos and wig hold a position: no speed target asked for). The page's "vt" and the R line's vt= use this one.
static float speedTargetNow() {
  return (inMode || wdMode != WD_OFF) ? drive.vt : (loopMode == LOOP_V ? lpVcmd / cpr : 0.0f);
}
// Task 84: the R line's tail after stops= (src/nodeiface.h formatDriveTail): vt= en= arm= ph= rx= rxsame=; v2.11: src=
static int rxStateNow() { return inMode == 2 ? rxStateOf(ibusLink, ibFrozen.ageMs(millis())) : RX_NA; }
static uint32_t rxSameNow() { return inMode == 2 ? ibFrozen.ageMs(millis()) : 0; }
static int v2DriveTail(char *out, size_t n) {
  return formatDriveTail(out, n, inMode, speedTargetNow(), inLastOk && inLast.enable, drive.armed, drive.phName(),
                         rxStateNow(), rxSameNow(), ho.src);
}
// v2.11 (Task 89): the channel line, radio mode, every ibus_line_ms (0 = off), whole or not at all like R
static void chanLine(uint32_t now) {
  static uint32_t last = 0;
  if (inMode != 2 || cfg.ibus_line_ms <= 0 || now - last < (uint32_t)cfg.ibus_line_ms) return;
  last = now;
  uint16_t ch[IBUS_NCH];
  for (int i = 0; i < IBUS_NCH; i++) ch[i] = ibusHave ? ibp.chan(i + 1) : 0;
  char line[160];
  int k = formatChanLine(line, sizeof line - 1, now, rxStateNow(), ch, IBUS_NCH);
  if (k <= 0 || k >= (int)sizeof line - 1) return;
  line[k++] = '\n';
  usbWhole(line, k);
}


static void v2WifiLoop(uint32_t now);   // v2_wifi.ino
static bool wifiIsOn();

// ---------------------------------------------------------------- bench drive from the setup page (Task 59 Stage 3)
// Only in mode serial with setup mode on. The page arms it (ARM switch) only with the wheel stopped and its slider at
// zero, then sends a heartbeat with the slider every 100 ms; the slider is -1..+1 of the page's top speed
// (drive_max, never above speed_max), forward as fwd_dir, through the drive's ramps and the closed speed loop, as in
// pot mode. No heartbeat for 500 ms or ARM off: ramp to zero at ramp_down, then the brake per brake_mode, disarmed.
// STOP (button, space bar), a loop fault, the stall guard, x on USB, a second page arming, the end of setup mode:
// duty 0 at once, the brake per brake_mode, disarmed. Re-arming needs the slider at zero and the wheel stopped again.
// Task 74: BRAKE is press-and-hold and does not disarm. While it is held the page's heartbeats carry "b" (and the
// press itself goes at once as "brake"): duty 0 and the brake on, the page stays armed; let go (a heartbeat without
// "b"), brake_release says what happens: resume (the target builds up again toward the slider at ramp_up, from the
// wheel's measured speed if it still turns that way, else from 0: Task 79) or
// neutral (nothing moves until the slider has been at zero). The heartbeat goes on while it is held, so a lost link
// still ends in the dead-man (with the brake held: a STOP, the brake per brake_mode). BRAKE from a page that does not
// hold the drive: as before Task 74, duty 0 and the brake on until the wheel is still (WD_BRAKE).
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
static uint32_t wdBrkRef = 0;                // Task 73: the stop the next "brake ON n ms after" is measured from (0: none)
static char wdBrkWhat[72] = "";              //          and what that stop was; used once, then cleared
static float wdPrevVt = 0;                   //          the drive target on the last step (armed: slider to zero)
static bool wdBrkHeld = false;               // Task 74: the page's BRAKE is held (from the armed page's heartbeats)
static uint32_t wdBrkHeldMs = 0;             //          since when
static void wdBrkMark(const char *what) { wdBrkRef = millis() ? millis() : 1; snprintf(wdBrkWhat, sizeof wdBrkWhat, "%s", what); }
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
  wdMode = WD_OFF; wdArmed = false; wdBrkHeld = false;
  if (brakeOn && driveBrakeOwned) brakeSet(false, "page drive done");
  driveBrakeOwned = false;
  wdQuietReset();
}
// duty 0 at once, brake per brake_mode, disarmed
static void wdStopNow(const char *why) {
  if (wdMode == WD_OFF || wdMode == WD_STOPPED) return;
  bool brk = wdMode == WD_BRAKE;
  wdArmed = false; wdBrkHeld = false; wdStopAt = millis() ? millis() : 1;
  { char b[72]; snprintf(b, sizeof b, "the stop (%s)", why); wdBrkMark(b); }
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
  wdArmed = false; wdBrkHeld = false; wdMode = WD_ZERO; wdLostMs = fromMs; wdLostLogged = false; wdZeroBraked = false; wdZeroDoneMs = 0;
  wdStopAt = millis() ? millis() : 1; wdBrkMark("the start of the ramp to zero");
  snprintf(wdWhy, sizeof wdWhy, "%s", why);
  webAct();
  Serial.printf("# drive (page): %s: ramping to zero at %.2f turns/s per s (ramp_down_s %.2f), then brake per brake_mode (%s); disarmed | t=%lu ms\n",
                why, drive.cfg.rampDown, cfg.ramp_down_s, BRAKE_WORDS[cfg.brake_mode], (unsigned long)millis());
}
static void wdBrakeNow(const char *why) {
  if (inMode != 0) return;
  if (wdMode == WD_PAGE || wdMode == WD_ZERO) {
    inputStopping = true;
    if (loopMode != LOOP_OFF) loopEnd(why, false);
    inputStopping = false;
  }
  wdArmed = false; wdBrkHeld = false; wdMode = WD_BRAKE; wdBrakeMs = millis(); wdStopAt = millis() ? millis() : 1; wdBrkMark("the BRAKE press");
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
// Task 74: the armed page's BRAKE held or let go (a counted heartbeat or the press itself)
static void wdBrkSet(bool held, uint32_t now) {
  if (held == wdBrkHeld) return;
  if (held) {
    wdBrkHeld = true; wdBrkHeldMs = now; wdBrkMark("the BRAKE press");
    Serial.printf("# drive (page): BRAKE held: duty 0 and the brake on while it is held; %s | t=%lu ms\n",   // Task 77: neutral was wrong
                  cfg.brake_release ? "a stop: the drive disarms and waits for the slider at 0 (brake_release neutral)"
                                    : "still armed (brake_release resume)", (unsigned long)now);
  } else {
    wdBrkHeld = false;
    Serial.printf("# drive (page): BRAKE let go after %lu ms: %s | t=%lu ms\n", (unsigned long)(now - wdBrkHeldMs),
                  cfg.brake_release ? "brake_release neutral: the slider must be at 0 before the wheel moves again"
                                    : "brake_release resume: the target builds up again toward the slider at ramp_up, from the wheel's speed if it still turns that way", (unsigned long)now);
  }
  webAct();
}

// Task 60: "<verb> <page token> <slider> <seq> [flags]". seq: the page's sequence number, rising with every message; a
// heartbeat counts (proof of life, new slider) only if its seq is newer than every one taken since the arm (the arm's
// own seq included), so a late one can neither keep the drive alive nor put back an old slider. Flags (letters, any
// order): "s": put the drive part of the status after the first line of the reply (the page stops its separate status
// poll while armed); "b" (Task 74): the page's BRAKE is held. A counted heartbeat without "b" lets the brake go.
// "brake" from the armed page (Task 74): a heartbeat with "b", sent at once on the press.
static String mmWebCmd(const char *verb, uint32_t t, unsigned long seq, int n, const char *flag, const char *ip);   // v2_meas.ino
static String wdCmd(const char *body, const char *ip) {
  char verb[12] = "", tok[16] = "", flag[4] = "";
  float sl = 0;
  unsigned long seq = 0;
  int n = sscanf(body, "%11s %15s %f %lu %3s", verb, tok, &sl, &seq, flag);
  if (n < 2) return "refused: usage arm|beat|disarm|stop|brake|measure|mbeat <page token> [slider -1..1] [seq]\n";
  uint32_t t = strtoul(tok, nullptr, 16);
  if (sl > 1) sl = 1;
  if (sl < -1) sl = -1;
  uint32_t now = millis();
  char r[160], why[128];
  bool armedBrake = !strcmp(verb, "brake") && wdMode == WD_PAGE && t == wdToken;   // Task 74: the press, from the armed page
  if (!strcmp(verb, "beat") || armedBrake) {
    bool mine = wdMode == WD_PAGE && t == wdToken;
    bool fresh = mine && n >= 4 && seq > wdSeq;
    bool brk = armedBrake || strchr(flag, 'b') != nullptr;
    if (lpdOn) snprintf(gWebNote, sizeof gWebNote, "heartbeat %s, %lu ms since the last one counted",
                        fresh ? "counted" : mine ? "late (not counted)" : "not counted", (unsigned long)(now - wdBeatMs));   // trace
    String out;
    if (fresh) { wdGapAdd(now - wdBeatMs); wdSeq = seq; wdBeatMs = now; wdSlider = sl; wdBeats++; wdBrkSet(brk, now); out = armedBrake ? "braking (held)\n" : "ok\n"; }
    else if (mine) { wdLate++; out = "late\n"; }
    else { snprintf(r, sizeof r, "not armed: %s\n", wdWhy); out = r; }
    if (strchr(flag, 's')) statusCompact(out);
    return out;
  }
  if (!strcmp(verb, "measure") || !strcmp(verb, "mbeat")) return mmWebCmd(verb, t, seq, n, flag, ip);   // v2.11: motor measure
  if (!strcmp(verb, "stop")) { if (mmOn) stopNow("STOP on the page"); wdStopNow("STOP on the page"); return "stopped\n"; }
  if (!strcmp(verb, "brake")) { wdBrakeNow("BRAKE on the page"); return inMode ? "refused: serial mode only\n" : "braking\n"; }
  if (!strcmp(verb, "disarm")) {
    if (wdMode == WD_PAGE && t == wdToken) {
      if (wdBrkHeld) wdStopNow("ARM switched off on the page (BRAKE held)");   // Task 74: the brake stays on, per brake_mode
      else wdGentle("ARM switched off on the page", now);
    }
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
  wdArmed = true; wdMode = WD_PAGE; wdToken = t; wdBeatMs = now; wdArmMs = now; wdSlider = 0; wdBeats = 0; wdLate = 0; wdBrkHeld = false;
  wdSeq = n >= 4 ? seq : 0;                  // heartbeats sent before this arm are older
  wdGapReset();
  snprintf(wdBy, sizeof wdBy, "%s", ip);
  snprintf(wdWhy, sizeof wdWhy, "armed by %s", ip);
  webAct();
  Serial.printf("# drive (page): ARMED by %s: top speed %.2f turns/s (drive_max %.2f, speed_max %.2f), ramps up %.2f down %.2f turns/s per s, reverse %s, "
                "brake_mode %s; heartbeat needed every %lu ms | t=%lu ms\n", ip, wdTop(), cfg.drive_max, cfg.speed_max, drive.cfg.rampUp,
                drive.cfg.rampDown, cfg.reverse == 0 ? "ramp" : cfg.reverse == 1 ? "brake" : "immediate", BRAKE_WORDS[cfg.brake_mode],
                (unsigned long)WD_BEAT_MS, (unsigned long)now);
  return "armed\n";
}

// the input the drive control sees from the page (serial mode, page drive in hand)
static DriveIn wdInput(uint32_t now) {
  if (wdMode == WD_PAGE && now - wdBeatMs > WD_BEAT_MS) {
    char b[96];
    snprintf(b, sizeof b, "no heartbeat from the page for %lu ms%s", (unsigned long)(now - wdBeatMs), wdBrkHeld ? " (BRAKE held)" : "");
    if (wdBrkHeld) wdStopNow(b);             // Task 74: the brake was on: stay at duty 0, the brake per brake_mode
    else wdGentle(b, wdBeatMs);
  }
  float fwd = cfg.fwd_dir == 0 ? -1.0f : 1.0f;
  float cmd = cfg.speed_max > 0 ? wdSlider * wdTop() / cfg.speed_max * fwd : 0;
  return driveInPage(wdMode == WD_PAGE, wdMode == WD_ZERO && !wdZeroBraked, cmd, wdBrkHeld, wdMode == WD_BRAKE);   // Task 74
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
  OUT.printf("# drive (page): %s | %s | slider %+.2f of %.2f turns/s | heartbeats %lu (late, ignored: %lu), last %ld ms ago | last stop after heartbeat loss %ld ms | phase %s | BRAKE %s (brake_release %s)\n",
             WD_NAMES[wdMode], wdWhy, wdSlider, wdTop(), (unsigned long)wdBeats, (unsigned long)wdLate, wdMode == WD_PAGE ? (long)(millis() - wdBeatMs) : -1L,
             wdLastStopMs, drive.phName(), wdBrkHeld ? "held" : "not held", cfg.brake_release ? "neutral" : "resume");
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
  chanLine(now);                                       // v2.11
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
  if (inMode == 2) ho.afterStep(drive.armed);           // v2.11: a v while stopped does not carry over
  if (inMode == 0) {                                    // Task 73: armed, the slider brought the target to zero: that is the stop
    if (wdMode == WD_PAGE && wdPrevVt != 0 && drive.vt == 0 && !wdBrkHeld && drive.armed) wdBrkMark("the target reached zero (slider at 0)");
    wdPrevVt = wdMode == WD_PAGE ? drive.vt : 0;
  }
  if (drive.armed) snprintf(inNow, sizeof inNow, "-");
  else snprintf(inNow, sizeof inNow, "%s", !in.valid ? in.why : !in.enable ? "enable off" : (in.brakeReq || in.brakeIn) ? "brake input"
                : fabsf(in.cmd) >= DriveCtl::NEUTRAL ? "throttle not at neutral (safe start)" : "arming");
  if (drive.ph == DriveCtl::BRAKE_HELD) snprintf(inNow, sizeof inNow, "brake input held (armed: drives on when let go)");   // Task 74
  char ev[112];
  if (drive.takeEvent(ev, sizeof ev)) OUT.printf("# drive: %s | t=%lu ms\n", ev, (unsigned long)millis());

  if (o.brake) {
    if (loopMode != LOOP_OFF) { inputStopping = true; loopEnd("input: brake", false); inputStopping = false; }
    if (!brakeOn) {
      brakeSet(true, "input"); driveBrakeOwned = true;
      if (inMode == 0 && wdBrkRef) Serial.printf("# drive (page): brake ON %lu ms after %s | t=%lu ms\n", (unsigned long)(millis() - wdBrkRef), wdBrkWhat, (unsigned long)millis());   // Task 61; Task 73: from this stop
      else if (inMode == 0) Serial.printf("# drive (page): brake ON | t=%lu ms\n", (unsigned long)millis());
      wdBrkRef = 0;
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

// Task 82: the stop log (src/nodeiface.h) sees an armed pot, radio or page drive as driving, and the drive's own reason
// when it disarms (input lost, enable off, a brake input, settings changed, setup mode, the page's STOP, ARM off or
// a lost heartbeat). The first reason noted in an episode wins, so a stop that came from USB (x, a fault) keeps its code.
static bool v2DriveHolds() { return inMode ? drive.armed : wdArmed; }
static void v2DisarmCheck() {
  static bool was = false;
  bool now = v2DriveHolds();
  if (was && !now) stops.note(stopCodeFor(inMode ? drive.disarmWhy : wdWhy));
  was = now;
}
