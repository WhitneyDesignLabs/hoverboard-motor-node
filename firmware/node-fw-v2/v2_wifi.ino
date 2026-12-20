// v2_wifi.ino -- node-fw-v2 Wi-Fi setup mode, its page, and the encoder self-test (Task 58 Stage 4).
//
// Setup mode is OFF at every boot. On: hold BOOT (GPIO0) about 3 s, or "wifi on"; only with the wheel stopped
// (duty 0, no loop or test, speed 0). Off: "wifi off", a second long press, or wifi_idle_s (default 300 s) with no
// page request and no change in connected clients (an enctest run counts as activity).
// While on: the node is an access point ONLY (it never joins a network): name HoverNode-<machine>-<position>-<last 4
// of chip ID> (HoverNode-<id> with no machine set; Task 79, was WDL-; at most 32 characters, see cfgApName in
// src/cfgschema.h), WPA2 with the setup password (v2.11: hovernode on a new chip and after factory settings, public;
// printed when setup mode starts; changeable with cfg set wifi_pass, and a changed one is a secret). BOOT held 10 s:
// the password goes back to hovernode and is saved (nothing else changes), setup mode on with it; the LED flashes
// green fast for 3 s (the 3 s press is unchanged: setup mode on or off). The wheel may not be commanded: serial
// motion commands are refused and pot/ibus see an invalid input ("Wi-Fi setup mode on"), so safe start applies
// after. LED (WS2812, GPIO48): slow blink while on, fast blink with a client connected, off otherwise; IDENTIFY
// flashes it white for 10 s.
// The page (http://192.168.4.1/) is one self-contained file: nothing is loaded from anywhere else. Every change goes
// through the same serial commands (cfg set ..., preset ..., cfg save) and so the same checks; their replies are
// shown on the page and echoed on serial as "# web: ...".
// No OTA in this build. OTA would need: the second app slot (app1, already in the default table), Update.h (core)
// behind an upload page, a firmware signature or at least a hash check, a rollback (otadata, CONFIG_APP_ROLLBACK) and
// a rule that it only runs stopped with motion refused, like setup mode.
//
// enctest [counts] | enctest stop: the chip drives its own encoder pins (A GPIO4, B GPIO5) with quadrature from a
// 20 kHz timer: ramps 0 -> 6000 counts/s, hold, ramp down, then the same in reverse, until at least <counts>
// (default 2,000,000) have gone by. At every stop between segments the PCNT count and the software count must equal
// the generated count exactly. Only with sim on, bare_test_board true, serial mode and the wheel stopped; the pins
// go back to inputs at the end (and the generator ends on the phase it started from, so no edge is made then).
#include <WiFi.h>
#include "src/webshim.h"
#include <DNSServer.h>          // Task 60: answers every name at once (no such name), see wifiStart    // Task 59 Stage 3: esp_http_server (it serves every open socket), requests answered in loop()
#include <esp_wifi.h>
#include <driver/gptimer.h>
#include <soc/gpio_reg.h>
#include <rom/gpio.h>

static const int PIN_BOOT = 0, PIN_LED = 48;
static bool wifiOn = false;
static uint32_t wifiOnMs = 0, wifiActMs = 0;
static int wifiClients = 0;
static char apName[40] = "";
static char chipId4[8] = "";
static WebShim *web = nullptr;
static DNSServer *dns = nullptr;
static bool webTraceOn = false;                              // Task 60: `lpdiag on` also traces web requests
static void webTrace(bool on) { webTraceOn = on; if (web) web->trace = on; }
static uint32_t identUntil = 0;

static bool encRunning();
static bool wifiIsOn() { return wifiOn; }
static bool inWeb = false, wifiStopReq = false;
static const char *wifiWord() { return !wifiOn ? "off" : (wifiClients ? "client" : "on"); }

// ---------------------------------------------------------------- loop timing (looptime)
static uint32_t ltLastUs = 0, ltMaxUs = 0, ltN = 0, ltSince = 0;
static uint64_t ltSumUs = 0;
static void loopTimeTick() {
  uint32_t now = (uint32_t)esp_timer_get_time();
  if (ltLastUs) { uint32_t g = now - ltLastUs; ltSumUs += g; ltN++; if (g > ltMaxUs) ltMaxUs = g; }
  ltLastUs = now;
}
static void loopTimeReset() { ltMaxUs = 0; ltN = 0; ltSumUs = 0; ltLastUs = 0; ltSince = millis(); }
static void loopTimePrint(const char *tag) {
  OUT.printf("# looptime%s%s: %lu loop() passes in %lu ms, mean %.1f us, max %lu us | wifi=%s\n", *tag ? " " : "", tag,
             (unsigned long)ltN, (unsigned long)(millis() - ltSince), ltN ? (double)ltSumUs / ltN : 0.0, (unsigned long)ltMaxUs, wifiWord());
}

// ---------------------------------------------------------------- LED
// Task 90: these boards' LED takes red first (RGB order). The core's rgbLedWrite() sends green first (the WS2812B's
// GRB order), so on the bench board the green of the 10 s BOOT press showed red (Task 89); blue and white look the same in both
// orders, which hid it. Every pattern now sends in this order and shows the colour the code names. `led <colour>`
// shows one colour for 10 s, to check a board by eye.
static const rgb_led_color_order_t LED_ORDER = LED_COLOR_ORDER_RGB;
static int ledLast = -1;
static uint32_t ledTestUntil = 0;
static uint8_t ledTestRgb[3] = {0, 0, 0};
static void ledSet(int on, uint8_t r, uint8_t g, uint8_t b) {
  int key = on ? (r << 16 | g << 8 | b) : 0;
  if (key == ledLast) return;
  ledLast = key;
  rgbLedWriteOrdered(PIN_LED, LED_ORDER, on ? r : 0, on ? g : 0, on ? b : 0);
}
static uint32_t passResetUntil = 0;     // v2.11: BOOT held 10 s: green, 10 flashes a second, for 3 s
static void ledUpdate(uint32_t now) {
  if (ledTestUntil && (int32_t)(now - ledTestUntil) < 0) { ledSet(1, ledTestRgb[0], ledTestRgb[1], ledTestRgb[2]); return; }   // Task 90
  ledTestUntil = 0;
  if (passResetUntil && (int32_t)(now - passResetUntil) < 0) { ledSet((now / 50) & 1, 0, 60, 0); return; }
  passResetUntil = 0;
  if (identUntil && (int32_t)(now - identUntil) < 0) { ledSet((now / 100) & 1, 40, 40, 40); return; }
  identUntil = 0;
  if (!wifiOn) { if (ledLast > 0) ledSet(0, 0, 0, 0); return; }
  if (wifiClients) ledSet((now / 125) & 1, 0, 0, 40);      // fast: 4 Hz
  else ledSet((now / 1000) & 1, 0, 0, 40);                  // slow: 0.5 Hz
}

// ---------------------------------------------------------------- the page
// web/page.html, gzipped into src/page_gz.h by tools/build_page.py (Task 59). The page is built from /api/cfg.
#include "src/page_gz.h"

// ---------------------------------------------------------------- web handlers
static TeePrint *webTee = nullptr;
static String webRun(const char *line) {     // one command through the serial command path, reply captured
  static const char *const OK[] = {"cfg show", "cfg get ", "cfg set ", "cfg save", "cfg load", "cfg defaults", "cfg describe", "preset list",
                                   "preset load ", "preset save ", "input", "identify", "wifi", "looptime",
                                   "cfg factory", "motor result", "motor save", "motor discard"};   // v2.11
  char buf[200];
  snprintf(buf, sizeof buf, "%s", line);
  for (char *p = buf; *p; p++) if (*p == '\r' || *p == '\n') *p = 0;
  bool ok = false;
  for (auto w : OK) if (!strncmp(buf, w, strlen(w))) ok = true;
  if (!strcmp(buf, "cfg get wifi_pass")) ok = false;
  if (!ok) return String("refused: not a command the page may send: ") + buf + "\n";
  Serial.printf("# web: %s\n", buf);
  TeePrint tee;
  Print *was = v2Out;
  v2Out = &tee; inWeb = true;
  if (!v2Command(buf)) OUT.println("# not a v2 command");
  v2Out = was; inWeb = false;
  return tee.buf;
}
static void webAct() { wifiActMs = millis(); }
static void hRoot() {
  webAct();
  web->sendHeader("Content-Encoding", "gzip");          // Task 59: the page is stored gzipped (tools/build_page.py)
  web->sendHeader("Cache-Control", "no-store");
  web->send_P(200, "text/html; charset=utf-8", (const char *)PAGE_GZ, PAGE_GZ_LEN);
}
// Task 59: everything the dashboard and the inputs panel show, in words where it is a state.
// Task 59 Stage 3 / Task 60: the drive panel's part of the status
static void addDrive(cJSON *o) {
  cJSON *dv = cJSON_AddObjectToObject(o, "drive");
  cJSON_AddStringToObject(dv, "state", WD_NAMES[wdMode]);
  cJSON_AddBoolToObject(dv, "armed", wdArmed);
  cJSON_AddStringToObject(dv, "why", wdWhy);
  cJSON_AddStringToObject(dv, "by", wdBy);
  cJSON_AddNumberToObject(dv, "top", wdTop());
  cJSON_AddNumberToObject(dv, "slider", wdSlider);
  cJSON_AddNumberToObject(dv, "beats", wdBeats);
  cJSON_AddNumberToObject(dv, "late", wdLate);
  cJSON_AddNumberToObject(dv, "last_stop_ms", wdLastStopMs);
  cJSON_AddNumberToObject(dv, "stop_ago_ms", wdStopAt ? (double)(millis() - wdStopAt) : -1);   // the last stop, how long ago
  // Task 74: BRAKE held (as the node last heard it), what letting go does, and whether the slider drives now (false
  // while the page is armed but the drive waits for the slider at 0: brake_release neutral after a brake)
  cJSON_AddBoolToObject(dv, "brk_held", wdBrkHeld);
  cJSON_AddStringToObject(dv, "release", cfg.brake_release ? "neutral" : "resume");
  cJSON_AddBoolToObject(dv, "ready", wdMode == WD_PAGE && drive.armed);
}
static void addMeasure(cJSON *o);   // v2.11, below
static void addMotion(cJSON *o) {
  char why[128];
  cJSON_AddStringToObject(o, "mode", inWord());
  cJSON_AddStringToObject(o, "fwd", cfg.fwd_dir ? "R" : "F");   // Task 73: also in the heartbeat reply
  // Task 73: two signs, named. tps / vt: the count sign, as on USB and in the logs (+ = counts up = DIR R).
  // tps_fwd / vt_fwd: the machine's sign, + = forward as fwd_dir says. The page shows only the _fwd values.
  float fwdSign = cfg.fwd_dir == 0 ? -1.0f : 1.0f;      // fwd_dir F: forward counts down
  float tpsC = roundf(lpVm / cpr * 1000.0f) / 1000.0f;
  float vtC = roundf(speedTargetNow() * 1000.0f) / 1000.0f;   // Task 84: the same target as the R line's vt=
  cJSON_AddNumberToObject(o, "tps", tpsC);
  cJSON_AddNumberToObject(o, "vt", vtC);
  cJSON_AddNumberToObject(o, "tps_fwd", tpsC * fwdSign + 0.0f);
  cJSON_AddNumberToObject(o, "vt_fwd", vtC * fwdSign + 0.0f);
  cJSON_AddNumberToObject(o, "duty", roundf(duty * 10.0f) / 10.0f);
  cJSON_AddStringToObject(o, "dir", dirRev ? "R" : "F");
  cJSON_AddBoolToObject(o, "brake", brakeOn);
  cJSON_AddStringToObject(o, "loop", loopWord());
  cJSON_AddBoolToObject(o, "armed", inMode ? drive.armed : wdArmed);
  cJSON_AddStringToObject(o, "phase", (inMode || wdMode != WD_OFF) ? drive.phName() : "-");
  cJSON_AddBoolToObject(o, "hold", wdArmed);
  // Task 84: the R line's en= rx= rxsame= (armed and phase above are the page's own, as before). Serial mode: en null;
  // outside radio mode: rx "-" and rxsame null.
  if (inMode && inLastOk) cJSON_AddBoolToObject(o, "en", inLast.enable); else cJSON_AddNullToObject(o, "en");
  cJSON_AddStringToObject(o, "rx", rxWord(rxStateNow()));
  if (inMode == 2) cJSON_AddNumberToObject(o, "rxsame", rxSameNow()); else cJSON_AddNullToObject(o, "rxsame");
  addDrive(o);
  char f[160] = "";
  if (faultWhy[0]) snprintf(f, sizeof f, "speed loop fault: %s (clear it with the enable input off and on, or clear on USB)", faultWhy);
  cJSON_AddStringToObject(o, "fault", f);
  cJSON_AddStringToObject(o, "lock", v2Stopped(why, sizeof why) ? "" : why);
  cJSON_AddBoolToObject(o, "unlock", cfg.unlock != 0);   // v2.11: the speed unlock (the page shows a mark)
  if (inMode == 2) cJSON_AddStringToObject(o, "src", ho.src == SRC_USB ? "usb" : "radio"); else cJSON_AddStringToObject(o, "src", "-");
  addMeasure(o);
  cJSON_AddNumberToObject(o, "off_in_s", (long)cfg.wifi_idle_s - (long)((millis() - wifiActMs) / 1000));
}
// v2.11 (Task 89): motor measure, for the page (v2_meas.ino)
static void addMeasure(cJSON *o) {
  cJSON *m = cJSON_AddObjectToObject(o, "mm");
  const char *st = mmOn ? "running" : mm.ph == MotorMeasure::DONE ? "done" : mm.ph == MotorMeasure::FAILED ? "failed" : "none";
  cJSON_AddStringToObject(m, "st", st);
  if (mm.ph == MotorMeasure::IDLE && !mmOn) return;
  cJSON_AddStringToObject(m, "by", mmBy == 2 ? "page" : "usb");
  cJSON_AddStringToObject(m, "ph", mm.phWord());
  cJSON_AddStringToObject(m, "dir", mm.dir ? "R" : "F");
  cJSON_AddStringToObject(m, "msg", mm.msg);
  cJSON_AddStringToObject(m, "warn", mm.warn);
  cJSON_AddBoolToObject(m, "proposed", mm.proposed);
  cJSON_AddBoolToObject(m, "saved", mmSaved);
  cJSON *rs = cJSON_AddArrayToObject(m, "res");
  for (int d = 0; d < 2; d++) {
    cJSON *r = cJSON_CreateObject();
    cJSON_AddNumberToObject(r, "n", mm.res[d].n);
    cJSON_AddNumberToObject(r, "start", roundf(mm.res[d].start * 100) / 100);
    cJSON_AddNumberToObject(r, "slope", roundf(mm.res[d].slope * 10) / 10);
    cJSON_AddNumberToObject(r, "zero", roundf(mm.res[d].zero * 100) / 100);
    cJSON_AddItemToArray(rs, r);
  }
  if (mm.proposed) {
    cJSON *p = cJSON_AddObjectToObject(m, "prop");
    cJSON_AddNumberToObject(p, "kp", mm.kp); cJSON_AddNumberToObject(p, "ki", mm.ki);
    cJSON_AddNumberToObject(p, "kv", mm.kv); cJSON_AddNumberToObject(p, "d0", mm.d0);
    cJSON_AddNumberToObject(p, "slope", roundf(mm.S * 10) / 10);
  }
  cJSON *c = cJSON_AddObjectToObject(m, "cur");
  cJSON_AddNumberToObject(c, "kp", roundf(mmCurKp * 100) / 100); cJSON_AddNumberToObject(c, "ki", roundf(mmCurKi * 10) / 10);
  cJSON_AddNumberToObject(c, "kv", roundf(mmCurKv * 100) / 100); cJSON_AddNumberToObject(c, "d0", roundf(mmCurD0 * 100) / 100);
}
// Task 60: the drive part of the status after a heartbeat reply's first line (the page's poll pauses while armed)
static void statusCompact(String &out) {
  cJSON *o = cJSON_CreateObject();
  addMotion(o);
  char *t = cJSON_PrintUnformatted(o);
  cJSON_Delete(o);
  if (t) { out += t; cJSON_free(t); }
}
static void hStatus() {
  webAct();
  cJSON *o = cJSON_CreateObject();
  cJSON_AddStringToObject(o, "ap", apName);
  cJSON_AddStringToObject(o, "name", cfg.name);
  cJSON_AddStringToObject(o, "machine", cfg.machine);
  cJSON_AddStringToObject(o, "position", cfg.position);
  cJSON_AddStringToObject(o, "side", cfg.side ? "right" : "left");
  cJSON_AddStringToObject(o, "chip", chipId4);
  cJSON_AddStringToObject(o, "fw", VERSION);
  cJSON_AddNumberToObject(o, "iface", NODE_IFACE_VERSION);   // Task 82
  cJSON_AddNumberToObject(o, "flt", nodeFault());            // Task 82: latched fault code, 0 = none
  cJSON_AddNumberToObject(o, "stop", stops.last);            // Task 82: code of the reason for the last stop
  cJSON_AddNumberToObject(o, "stops", stops.count);          // Task 82: stops since boot
  cJSON_AddBoolToObject(o, "sim", simOn);
  cJSON_AddNumberToObject(o, "speed_max", cfg.speed_max);
  cJSON_AddNumberToObject(o, "cap", cap);
  cJSON_AddBoolToObject(o, "pass_default", cfgPassIsDefault(cfg));   // v2.11: still the public hovernode
  addMotion(o);                                          // Task 60: shared with the heartbeat reply
  cJSON_AddStringToObject(o, "now", inMode ? inNow : "-");
  char note[160] = "";
  if (inMode && !drive.armed) snprintf(note, sizeof note, "Not running: %s", inNow);
  cJSON_AddStringToObject(o, "note", note);
  cJSON_AddBoolToObject(o, "unsaved", cfgUnsaved());
  cJSON_AddNumberToObject(o, "clients", wifiClients);
  cJSON_AddNumberToObject(o, "up_s", millis() / 1000);
  cJSON *in = cJSON_AddObjectToObject(o, "in");
  if (inMode && inLastOk) {
    cJSON_AddNumberToObject(in, "cmd", roundf(inLast.cmd * 1000.0f) / 1000.0f);
    cJSON_AddBoolToObject(in, "enable", inLast.enable);
    cJSON_AddBoolToObject(in, "brake", inLast.brakeReq || inLast.brakeIn);   // Task 74: brakeIn is the brake input
    cJSON_AddBoolToObject(in, "valid", inLast.valid);
  }
  if (inMode == 1) {
    cJSON *p = cJSON_AddObjectToObject(in, "pot");
    cJSON_AddNumberToObject(p, "raw", potRawLast);
    cJSON_AddNumberToObject(p, "thr", roundf(potThrLast * 1000.0f) / 1000.0f);
    cJSON_AddNumberToObject(p, "rev", injSw[0] >= 0 ? injSw[0] : digitalRead(PIN_SW_REV));     // pin levels: 0 = closed
    cJSON_AddNumberToObject(p, "brk", injSw[1] >= 0 ? injSw[1] : digitalRead(PIN_SW_BRAKE));
    cJSON_AddNumberToObject(p, "en", injSw[2] >= 0 ? injSw[2] : digitalRead(PIN_SW_EN));
    cJSON_AddBoolToObject(p, "rev_fit", cfg.sw_rev);
    cJSON_AddBoolToObject(p, "brk_fit", cfg.sw_brake);
    cJSON_AddBoolToObject(p, "en_fit", cfg.sw_enable);
  }
  if (inMode == 2) {
    cJSON *q = cJSON_AddObjectToObject(in, "ibus");
    cJSON_AddBoolToObject(q, "valid", inLastOk && inLast.valid);
    cJSON_AddStringToObject(q, "why", inLastOk && !inLast.valid ? inLast.why : "");
    cJSON_AddBoolToObject(q, "have", ibusHave);
    cJSON_AddNumberToObject(q, "good", ibp.good);
    cJSON_AddNumberToObject(q, "bad", ibp.bad);
    cJSON_AddNumberToObject(q, "age", ibusHave ? millis() - ibusLastGoodMs : 0);
    cJSON_AddNumberToObject(q, "same_ms", ibFrozen.ageMs(millis()));          // Task 77: frames unchanged for
    cJSON_AddNumberToObject(q, "frozen_ms", cfg.ibus_frozen_ms);               // the stop limit (0 = off)
    cJSON_AddBoolToObject(q, "frozen", ibFrozen.latched);
    cJSON_AddBoolToObject(q, "flag_rule", cfg.ibus_flag_lost != 0);          // Task 79: the lost-link mark: rule on,
    cJSON_AddNumberToObject(q, "flag_ch", ibp.flagCh);                          // the channel with it in the last
    cJSON_AddNumberToObject(q, "flag_word", ibp.flagWord);                      // frame (0 = none) and its word,
    cJSON_AddNumberToObject(q, "flag_n", ibp.flaggedFrames);                    // frames with it so far,
    cJSON_AddNumberToObject(q, "flag_last_ch", ibp.lastFlagCh);                 // the last one seen
    cJSON_AddNumberToObject(q, "flag_last_word", ibp.lastFlagWord);
    const int32_t chs[5] = {cfg.ibus_thr, cfg.ibus_steer, cfg.ibus_brake, cfg.ibus_enable, cfg.ibus_range};
    const char *const nm[5] = {"thr", "steer", "brake", "en", "range"};
    for (int i = 0; i < 5; i++) {
      char k[16];
      snprintf(k, sizeof k, "%s_ch", nm[i]); cJSON_AddNumberToObject(q, k, chs[i]);
      snprintf(k, sizeof k, "%s_us", nm[i]); cJSON_AddNumberToObject(q, k, chs[i] ? ibp.chan(chs[i]) : 0);
    }
    cJSON_AddNumberToObject(q, "thr", roundf(ibusNorm(ibp.chan(cfg.ibus_thr), cfg.ibus_dead_us) * 1000.0f) / 1000.0f);
    cJSON_AddNumberToObject(q, "steer", cfg.ibus_steer ? roundf(ibusNorm(ibp.chan(cfg.ibus_steer), cfg.ibus_dead_us) * 1000.0f) / 1000.0f : 0);
    cJSON_AddNumberToObject(q, "ch14", ibusHave ? ibp.chan(14) : 0);                // v2.11: channel 14 (FS-A8S: signal), display only
    cJSON_AddNumberToObject(q, "auto_ch", cfg.ibus_auto);                         // v2.11: the handover switch
    cJSON_AddNumberToObject(q, "auto_us", cfg.ibus_auto ? ibp.chan(cfg.ibus_auto) : 0);
    cJSON_AddBoolToObject(q, "usb_v", ho.haveV);
  }
  if (inMode == 2) {                                     // Task 61: the speed range (inputs panel and dashboard)
    cJSON *rg = cJSON_AddObjectToObject(o, "range");
    cJSON_AddNumberToObject(rg, "ch", cfg.ibus_range);
    cJSON_AddStringToObject(rg, "pos", cfg.ibus_range ? IBUS_RANGE_WORDS[ibusRangeNow] : "none");
    cJSON_AddNumberToObject(rg, "share", cfg.ibus_range ? ibusRangeShare(ibusRangeNow, cfg.range_lo, cfg.range_mid) : 1.0f);
    cJSON_AddNumberToObject(rg, "top", roundf(cfg.speed_max * (cfg.ibus_range ? ibusRangeShare(ibusRangeNow, cfg.range_lo, cfg.range_mid) : 1.0f) * 1000.0f) / 1000.0f);
  }
  char *t = cJSON_PrintUnformatted(o);
  cJSON_Delete(o);
  web->sendHeader("Cache-Control", "no-store");
  web->send(200, "application/json", t ? t : "{}");
  if (t) cJSON_free(t);
}
// Task 60: the description of the settings does not change while setup mode is on, so it is built once (when setup
// mode starts, with the wheel stopped) and kept; a request then only adds the values and the preset list. Building
// it all per request cost a 29 ms loop() pass (Task 60 Stage 1), long enough to upset the speed loop.
static char *cfgDescJson = nullptr;            // "\"keys\":[...],\"groups\":[...]" (no values)
static String presetsJson = "[]";
static void cfgDescBuild() {
  if (cfgDescJson) return;
  cJSON *o = cJSON_CreateObject();
  cJSON *ks = cJSON_AddArrayToObject(o, "keys");
  static const char *const TN[] = {"float", "int", "bool", "enum", "str"};
  for (int i = 0; i < CFG_NKEYS; i++) {
    const CfgKey *k = &CFG_KEYS[i];
    cJSON *e = cJSON_CreateObject();
    cJSON_AddStringToObject(e, "k", k->key);
    cJSON_AddStringToObject(e, "t", TN[k->type]);
    cJSON_AddNumberToObject(e, "m", (k->flags & CF_MOTION) ? 1 : 0);
    cJSON_AddNumberToObject(e, "nd", (k->flags & CF_NODRIVE) ? 1 : 0);   // Task 82: changes nothing in a running drive
    if (k->type == CT_FLOAT || k->type == CT_INT) { cJSON_AddNumberToObject(e, "lo", k->lo); cJSON_AddNumberToObject(e, "hi", k->hi); }
    if (k->type == CT_ENUM) cJSON_AddStringToObject(e, "w", k->words);
    // Task 59: the description; the page is built from these (no list of settings in the page itself)
    char d[80], r[120];
    cfgDefaultStr(k, d, sizeof d); cfgRangeStr(k, r, sizeof r);
    cJSON_AddStringToObject(e, "l", k->label);
    cJSON_AddStringToObject(e, "u", k->unit);
    cJSON_AddStringToObject(e, "h", k->help);
    cJSON_AddStringToObject(e, "g", CFG_GROUPS[k->group].id);
    cJSON_AddStringToObject(e, "d", d);
    cJSON_AddStringToObject(e, "r", r);
    if (k->wordHelp) cJSON_AddStringToObject(e, "wh", k->wordHelp);
    if (k->flags & CF_SECRET) cJSON_AddNumberToObject(e, "s", 1);
    if (k->flags & CF_RIG) cJSON_AddNumberToObject(e, "rig", 1);
    if (k->type == CT_STR) cJSON_AddNumberToObject(e, "minlen", k->lo);
    cJSON_AddItemToArray(ks, e);
  }
  cJSON *gs = cJSON_AddArrayToObject(o, "groups");
  for (int g = 0; g < G_COUNT; g++) {
    cJSON *e = cJSON_CreateObject();
    cJSON_AddStringToObject(e, "id", CFG_GROUPS[g].id);
    cJSON_AddStringToObject(e, "t", CFG_GROUPS[g].title);
    cJSON_AddNumberToObject(e, "adv", CFG_GROUPS[g].advanced ? 1 : 0);
    cJSON_AddStringToObject(e, "b", CFG_GROUPS[g].blurb);
    cJSON_AddItemToArray(gs, e);
  }
  char *t = cJSON_PrintUnformatted(o);
  cJSON_Delete(o);
  if (!t) return;
  size_t n = strlen(t);                       // keep the inside of the object: without the outer { }
  cfgDescJson = (char *)malloc(n);
  if (cfgDescJson) { memcpy(cfgDescJson, t + 1, n - 2); cfgDescJson[n - 2] = 0; }
  cJSON_free(t);
}
static void cfgDescFree() { if (cfgDescJson) { free(cfgDescJson); cfgDescJson = nullptr; } presetsDirty = true; }
static void hCfg() {
  webAct();
  cfgCapture();
  cfgDescBuild();
  if (presetsDirty) {
    cJSON *ps = cJSON_CreateArray();
    for (auto b : BUILTIN_PRESETS) cJSON_AddItemToArray(ps, cJSON_CreateString(b));
    cJSON *p = presetsObj(false);
    for (cJSON *it = p ? p->child : nullptr; it; it = it->next) cJSON_AddItemToArray(ps, cJSON_CreateString(it->string));
    char *t = cJSON_PrintUnformatted(ps);
    cJSON_Delete(ps);
    presetsJson = t ? t : "[]";
    if (t) cJSON_free(t);
    presetsDirty = false;
  }
  cJSON *vals = cJSON_CreateObject();          // the values in use, by key
  for (int i = 0; i < CFG_NKEYS; i++) {
    char v[80];
    cfgGetStr(cfg, &CFG_KEYS[i], v, sizeof v, true);
    cJSON_AddStringToObject(vals, CFG_KEYS[i].key, v);
  }
  char *vt = cJSON_PrintUnformatted(vals);
  cJSON_Delete(vals);
  String out;
  out.reserve((cfgDescJson ? strlen(cfgDescJson) : 0) + (vt ? strlen(vt) : 2) + presetsJson.length() + 32);
  out = "{\"vals\":"; out += vt ? vt : "{}"; out += ",\"presets\":"; out += presetsJson;
  if (cfgDescJson) { out += ","; out += cfgDescJson; }
  out += "}";
  if (vt) cJSON_free(vt);
  web->send(200, "application/json", out);
}
// Task 59 Stage 3: the drive panel (arm | beat | disarm | stop | brake <page token> [slider] [seq] [flags]); see v2_input.ino
static void hDrive() {
  webAct();
  String r = wdCmd(web->arg("plain").c_str(), web->remoteIp());
  web->sendHeader("Cache-Control", "no-store");
  web->send(200, "text/plain", r);
}
static void hCmd() { webAct(); web->send(200, "text/plain", webRun(web->arg("plain").c_str())); }
static void hDownload() {
  webAct();
  String t;
  if (!fileRead(SETTINGS_PATH, t)) { web->send(404, "text/plain", "no settings file: Apply and save first\n"); return; }
  cJSON *d = cJSON_Parse(t.c_str());
  if (!d) { web->send(500, "text/plain", "settings file does not parse\n"); return; }
  cJSON_DeleteItemFromObjectCaseSensitive(d, "wifi_pass");     // the password stays on the chip
  char *o = cJSON_Print(d);
  cJSON_Delete(d);
  Serial.println("# web: settings file downloaded (without the setup password)");
  web->sendHeader("Content-Disposition", "attachment; filename=settings.json");
  web->send(200, "application/json", o ? o : "{}");
  if (o) cJSON_free(o);
}
static void hImport() {
  webAct();
  String body = web->arg("plain");
  Serial.printf("# web: settings file uploaded, %u bytes\n", (unsigned)body.length());
  TeePrint tee;
  Print *was = v2Out;
  v2Out = &tee;
  if (body.length() > 6000) OUT.println("# cfg import: more than 6000 characters, refused");
  else { importBuf = body; importFinish(); }
  v2Out = was;
  web->send(200, "text/plain", tee.buf);
}

// ---------------------------------------------------------------- on / off
// Task 61: brake first, Wi-Fi off after. Taking the access point down holds loop() ~160 ms (Task 60), so with the
// wheel turning, wifiStop only stops the page drive (duty 0 at once, the brake per brake_mode on the next control
// step) and wifiDown follows from v2WifiLoop once the wheel is still, or brake_max_ms after the stop at the latest.
static bool wifiEnding = false;
static uint32_t wifiEndMs = 0;
static char wifiEndWhy[40] = "";
static bool wifiIsEnding() { return wifiEnding; }
static void wifiDown(const char *why) {
  wifiEnding = false;
  if (dns) { dns->stop(); delete dns; dns = nullptr; }
  cfgDescFree();
  if (web) {
    web->stop();
    Serial.printf("# web: %lu requests served, %lu dropped (loop busy)\n", (unsigned long)web->served, (unsigned long)web->abandoned);
    delete web; web = nullptr;
  }
  WiFi.softAPdisconnect(true);
  WiFi.mode(WIFI_OFF);
  wifiOn = false; wifiClients = 0;
  ledUpdate(millis());
  Serial.printf("# wifi off (%s): setup mode ended after %lu s; motion allowed again (safe start in pot/ibus)\n", why,
                (unsigned long)((millis() - wifiOnMs) / 1000));
}
static void wifiStop(const char *why) {
  if (!wifiOn) return;
  wdEnd(why);                                            // Task 59: the page drive stops with setup mode
  if (wifiEnding) return;                                // already waiting for the wheel
  if (wdStill()) { wifiDown(why); return; }
  wifiEnding = true; wifiEndMs = millis();
  snprintf(wifiEndWhy, sizeof wifiEndWhy, "%s", why);
  Serial.printf("# wifi: ending setup mode (%s): the wheel is turning (%.2f turns/s): duty 0 and the brake first; the access point "
                "goes down once the wheel is still (at most brake_max_ms, %.0f ms) | t=%lu ms\n", why, lpVm / cpr, cfg.brake_max_ms,
                (unsigned long)millis());
}
static bool wifiStart(const char *by) {
  char why[128];
  if (wifiOn) { OUT.println("# wifi: setup mode is already on"); return false; }
  if (encRunning()) { OUT.println("# wifi on refused: enctest is running"); return false; }
  if (!v2Stopped(why, sizeof why)) { OUT.printf("# wifi on refused: %s\n", why); return false; }
  if (strlen(cfg.wifi_pass) < 8) strcpy(cfg.wifi_pass, WIFI_PASS_DEFAULT);   // v2.11 (was a random one)
  cfgApName(cfg, chipId4, apName, sizeof apName);
  WiFi.persistent(false);                 // nothing about the AP is written to NVS
  WiFi.mode(WIFI_AP);
  bool ok = WiFi.softAP(apName, cfg.wifi_pass);           // channel 1, 4 clients, WPA2-PSK
  // 8.5 dBm, not the default 20: on a bare board the AP was not heard at all at 20 dBm while v1.6's pins were driven
  // (GPIO6 low, GPIO7 high, GPIO8 low), and was heard every time at 8.5 dBm (Task 58 Stage 4). A phone at the
  // machine is close; the lower power is also kinder to the 3.3 V supply.
  if (ok) WiFi.setTxPower(WIFI_POWER_8_5dBm);
  if (!ok) { WiFi.mode(WIFI_OFF); OUT.println("# wifi on FAILED (softAP)"); return false; }
  static const WebShim::Route ROUTES[] = {
    {"/", HTTP_GET, hRoot}, {"/api/status", HTTP_GET, hStatus}, {"/api/cfg", HTTP_GET, hCfg},
    {"/api/cmd", HTTP_POST, hCmd}, {"/api/drive", HTTP_POST, hDrive}, {"/api/import", HTTP_POST, hImport},
    {"/settings.json", HTTP_GET, hDownload}};
  // Task 60: a name server on the node. DHCP gives the PC or phone the node as its name server; with nobody answering
  // there, every name lookup (a browser looking for a proxy after the network changed, for one) waited for a
  // time-out, and the browser opened no connection for ~1.9 s (Task 60 Stage 1). Every name now gets "no such name"
  // at once. AsyncUDP: it runs in the network task, not in loop().
  dns = new DNSServer();
  dns->setErrorReplyCode(DNSReplyCode::NonExistentDomain);
  if (!dns->start(53, "setup.wdl", WiFi.softAPIP())) { delete dns; dns = nullptr; OUT.println("# wifi: name server did not start (pages still work)"); }
  cfgDescBuild();                                          // the settings description, built now while the wheel is stopped
  web = new WebShim();
  web->trace = webTraceOn;
  if (!web->start(ROUTES, sizeof ROUTES / sizeof ROUTES[0])) {   // other paths: the server's own 404
    delete web; web = nullptr;
    WiFi.softAPdisconnect(true); WiFi.mode(WIFI_OFF);
    OUT.println("# wifi on FAILED (web server)"); return false;
  }
  wifiOn = true; wifiOnMs = wifiActMs = millis(); wifiClients = 0;
  // The password is printed here, on the node's own USB serial, and nowhere else.
  OUT.printf("# wifi on (%s): SETUP MODE, access point %s, WPA2 password %s, page http://%s/ | motion refused while on; "
             "off after %.0f s with no activity, wifi off, or a long press on BOOT\n",
             by, apName, cfg.wifi_pass, WiFi.softAPIP().toString().c_str(), cfg.wifi_idle_s);
  if (inMode) drive.fault("Wi-Fi setup mode on", millis());
  return true;
}

// ---------------------------------------------------------------- enctest
static gptimer_handle_t encTimer = nullptr;
static volatile int32_t encRate = 0;          // counts/s, signed
static volatile int32_t encAcc = 0, encGen = 0;
static volatile uint32_t encTravel = 0;
static volatile uint8_t encPh = 0;
static volatile int8_t encHome = -1;
static const uint8_t ENC_STATE[4] = {0, 2, 3, 1};    // (A << 1) | B for phase 0..3; +1 phase = +1 count (QTAB)
static const int32_t ENC_TICK_HZ = 20000;

static bool IRAM_ATTR encIsr(gptimer_handle_t, const gptimer_alarm_event_data_t *, void *) {
  int32_t r = encRate;
  if (encHome >= 0 && encPh == (uint8_t)encHome) { encRate = 0; encHome = -1; encAcc = 0; return false; }
  int32_t a = encAcc + r;
  int s = 0;
  if (a >= ENC_TICK_HZ) { a -= ENC_TICK_HZ; s = 1; }
  else if (a <= -ENC_TICK_HZ) { a += ENC_TICK_HZ; s = -1; }
  encAcc = a;
  if (!s) return false;
  uint8_t ph = (encPh + (s > 0 ? 1 : 3)) & 3;
  encPh = ph;
  uint8_t st = ENC_STATE[ph];
  uint32_t set = 0, clr = 0;
  if (st & 2) set |= 1u << PIN_A; else clr |= 1u << PIN_A;
  if (st & 1) set |= 1u << PIN_B; else clr |= 1u << PIN_B;
  REG_WRITE(GPIO_OUT_W1TS_REG, set);
  REG_WRITE(GPIO_OUT_W1TC_REG, clr);
  encGen += s; encTravel++;
  return false;
}

enum EncPh { ENC_OFF, ENC_RUN, ENC_PAUSE, ENC_HOME, ENC_END };
static int encState = ENC_OFF;
static uint32_t encTarget = 2000000, encSegMs = 0, encT0 = 0;
static int encSeg = 0, encCp = 0, encCpOkP = 0, encCpOkS = 0, encStartPh = 0;
static int32_t encP0 = 0, encS0 = 0, encG0 = 0;
static uint32_t encSkip0 = 0, encLtMax = 0;
static int32_t encMaxRate = 6000;
static const uint32_t ENC_RAMP_MS = 1000, ENC_HOLD_MS = 20000, ENC_PAUSE_MS = 100;
static char encWifi[16] = "";

static bool encRunning() { return encState != ENC_OFF; }
static void encSnapshot(int32_t &g, int32_t &p, int32_t &s, uint32_t &sk) {
  portENTER_CRITICAL(&mux); s = swPos; sk = skipTot; portEXIT_CRITICAL(&mux);
  g = encGen; p = pcntPos();
}
static void encPinsOut(bool out) {
  if (out) {
    int a, b; readPins(a, b);
    int st = (a << 1) | b, ph = 0;
    for (int i = 0; i < 4; i++) if (ENC_STATE[i] == st) ph = i;
    encPh = ph; encStartPh = ph;
    REG_WRITE(a ? GPIO_OUT_W1TS_REG : GPIO_OUT_W1TC_REG, 1u << PIN_A);   // same levels first: no edge
    REG_WRITE(b ? GPIO_OUT_W1TS_REG : GPIO_OUT_W1TC_REG, 1u << PIN_B);
    esp_rom_gpio_connect_out_signal(PIN_A, SIG_GPIO_OUT_IDX, false, false);
    esp_rom_gpio_connect_out_signal(PIN_B, SIG_GPIO_OUT_IDX, false, false);
    gpio_set_direction((gpio_num_t)PIN_A, GPIO_MODE_INPUT_OUTPUT);
    gpio_set_direction((gpio_num_t)PIN_B, GPIO_MODE_INPUT_OUTPUT);
  } else {
    gpio_set_direction((gpio_num_t)PIN_A, GPIO_MODE_INPUT);   // pulls and interrupts as they were
    gpio_set_direction((gpio_num_t)PIN_B, GPIO_MODE_INPUT);
  }
}
static void encFinish(const char *why) {
  if (encTimer) { gptimer_stop(encTimer); gptimer_disable(encTimer); gptimer_del_timer(encTimer); encTimer = nullptr; }
  encPinsOut(false);
  int32_t g, p, s; uint32_t sk;
  delay(5);
  encSnapshot(g, p, s, sk);
  int a, b; readPins(a, b);
  bool pass = !strcmp(why, "done") && encCp > 0 && encCpOkP == encCp && encCpOkS == encCp && sk == encSkip0
              && p - encP0 == g - encG0 && s - encS0 == g - encG0;
  OUT.printf("# enctest %s (setup mode during the run: %s): %lu counts generated (net %+ld), max %ld counts/s, %d stops checked: "
             "PCNT exact %d/%d, software exact %d/%d, skips %+ld, after the pins went back to inputs: gen %+ld pcnt %+ld sw %+ld "
             "pins=%d%d | loop() gap max %lu us | %s\n",
             why, encWifi, (unsigned long)encTravel, (long)(g - encG0), (long)encMaxRate, encCp, encCpOkP, encCp, encCpOkS, encCp,
             (long)(sk - encSkip0), (long)(g - encG0), (long)(p - encP0), (long)(s - encS0), a, b, (unsigned long)encLtMax,
             pass ? "PASS" : "FAIL");
  encState = ENC_OFF;
}
static int32_t encProfile(uint32_t t, int seg) {   // rate for this segment at t ms into it; seg even = forward
  int32_t sign = (seg & 1) ? -1 : 1;
  if (t < ENC_RAMP_MS) return sign * (int32_t)((int64_t)encMaxRate * t / ENC_RAMP_MS);
  if (t < ENC_RAMP_MS + ENC_HOLD_MS) return sign * encMaxRate;
  if (t < 2 * ENC_RAMP_MS + ENC_HOLD_MS) return sign * (int32_t)((int64_t)encMaxRate * (2 * ENC_RAMP_MS + ENC_HOLD_MS - t) / ENC_RAMP_MS);
  return 0;
}
static void v2EnctestCmd(const char *a) {
  char why[128];
  while (*a == ' ') a++;
  if (!strcmp(a, "stop")) { if (encRunning()) { encRate = 0; encFinish("stopped by command"); } else OUT.println("# enctest: not running"); return; }
  if (encRunning()) { OUT.println("# enctest: already running (enctest stop)"); return; }
  if (!simOn) { OUT.println("# enctest refused: sim must be on (the real speed output stays at 0)"); return; }
  if (!cfg.bare_test_board) { OUT.println("# enctest refused: bare_test_board is false (this drives the encoder pins: only on a board with nothing wired to them)"); return; }
  if (inMode) { OUT.println("# enctest refused: serial mode only"); return; }
  if (!v2Stopped(why, sizeof why)) { OUT.printf("# enctest refused: %s\n", why); return; }
  uint32_t n = 2000000;
  if (*a) { float v; if (!cfgParseFloat(a, v) || v < 1000 || v > 50000000) { OUT.println("# enctest: usage enctest [counts 1000..50000000] | enctest stop"); return; } n = (uint32_t)v; }
  encTarget = n;
  gptimer_config_t tc = {};
  tc.clk_src = GPTIMER_CLK_SRC_DEFAULT; tc.direction = GPTIMER_COUNT_UP; tc.resolution_hz = 1000000;
  if (gptimer_new_timer(&tc, &encTimer) != ESP_OK) { encTimer = nullptr; OUT.println("# enctest: no free timer"); return; }
  gptimer_event_callbacks_t cb = {}; cb.on_alarm = encIsr;
  gptimer_register_event_callbacks(encTimer, &cb, nullptr);
  gptimer_alarm_config_t al = {}; al.alarm_count = 1000000 / ENC_TICK_HZ; al.reload_count = 0; al.flags.auto_reload_on_alarm = 1;
  gptimer_set_alarm_action(encTimer, &al);
  encRate = 0; encAcc = 0; encTravel = 0; encHome = -1;
  encPinsOut(true);
  delay(2);
  int32_t g, p, s; uint32_t sk;
  encSnapshot(g, p, s, sk);
  encG0 = g; encP0 = p; encS0 = s; encSkip0 = sk;
  encCp = encCpOkP = encCpOkS = 0; encSeg = 0; encLtMax = 0;
  snprintf(encWifi, sizeof encWifi, "%s", wifiWord());
  gptimer_enable(encTimer); gptimer_start(encTimer);
  encState = ENC_RUN; encSegMs = millis(); encT0 = millis();
  OUT.printf("# enctest start: %lu counts or more, ramps 0..%ld counts/s, %lu s holds, both ways; setup mode %s | pins A=GPIO%d B=GPIO%d driven by the chip\n",
             (unsigned long)encTarget, (long)encMaxRate, (unsigned long)(ENC_HOLD_MS / 1000), wifiWord(), PIN_A, PIN_B);
}
static void encLoop(uint32_t now) {
  if (encState == ENC_OFF) return;
  {                                                       // Task 60: the longest loop() pass since enctest started
    static uint32_t lastUs = 0;
    uint32_t nu = (uint32_t)esp_timer_get_time();
    if (encLtMax == 0) lastUs = 0;                        // a new run
    if (lastUs && nu - lastUs > encLtMax) encLtMax = nu - lastUs;
    if (encLtMax == 0) encLtMax = 1;
    lastUs = nu;
  }
  if (wifiOn) webAct();                                   // a running enctest keeps setup mode on
  if (encState == ENC_RUN) {
    uint32_t t = now - encSegMs;
    int32_t r = encProfile(t, encSeg);
    encRate = r;
    if (t >= 2 * ENC_RAMP_MS + ENC_HOLD_MS) { encRate = 0; encState = ENC_PAUSE; encSegMs = now; }
    return;
  }
  if (encState == ENC_PAUSE) {
    if (now - encSegMs < ENC_PAUSE_MS) return;
    int32_t g, p, s; uint32_t sk;
    encSnapshot(g, p, s, sk);
    int32_t dg = g - encG0, dp = p - encP0, ds = s - encS0;
    encCp++;
    if (dp == dg) encCpOkP++;
    if (ds == dg) encCpOkS++;
    OUT.printf("E stop=%d seg=%s gen=%+ld pcnt=%+ld sw=%+ld skip=%+ld travel=%lu t=%lu s%s\n", encCp, (encSeg & 1) ? "rev" : "fwd",
               (long)dg, (long)dp, (long)ds, (long)(sk - encSkip0), (unsigned long)encTravel, (unsigned long)((now - encT0) / 1000),
               (dp == dg && ds == dg) ? "" : " MISMATCH");
    encSeg++;
    if (encTravel >= encTarget && !(encSeg & 1)) {         // ends after a reverse segment
      if (encPh != encStartPh) { encHome = encStartPh; encRate = 300; encState = ENC_HOME; encSegMs = now; }
      else { encFinish("done"); }
      return;
    }
    encState = ENC_RUN; encSegMs = now;
    return;
  }
  if (encState == ENC_HOME) {
    if (encHome < 0 || now - encSegMs > 200) { encRate = 0; delay(2); encFinish("done"); }
  }
}

// ---------------------------------------------------------------- commands and loop
static bool v2WifiCmd(const char *a) {
  if (!*a) {
    OUT.printf("# wifi %s | ap %s | clients %d | %s | setup password: %s\n", wifiWord(), wifiOn ? apName : "-", wifiClients,
               wifiOn ? (String("off in ") + String((long)cfg.wifi_idle_s - (long)((millis() - wifiActMs) / 1000)) + " s with no activity").c_str() : "off at boot; wifi on or hold BOOT 3 s",
               cfgPassIsDefault(cfg) ? "hovernode (the default)" : "changed (shown when setup mode starts)");
    return true;
  }
  if (!strcmp(a, "on")) { wifiStart("command"); return true; }
  if (!strncmp(a, "txpower", 7)) {                       // Task 60 test: a poor link on purpose (back to 8.5 dBm at the next wifi on)
    float d = atof(a + 7);
    if (!wifiOn) { OUT.println("# wifi txpower: setup mode is off"); return true; }
    if (a[7] && (d < 2 || d > 8.5f)) { OUT.println("# wifi txpower: usage wifi txpower [2..8.5] (dBm; setup mode on)"); return true; }
    if (a[7]) esp_wifi_set_max_tx_power((int8_t)lroundf(d * 4));
    int8_t q = 0; esp_wifi_get_max_tx_power(&q);
    OUT.printf("# wifi txpower: %.2f dBm now (8.5 at every wifi on)\n", q / 4.0);
    return true;
  }
  if (!strcmp(a, "diag")) {
    wifi_config_t c = {};
    esp_wifi_get_config(WIFI_IF_AP, &c);
    wifi_mode_t md = WIFI_MODE_NULL; esp_wifi_get_mode(&md);
    int8_t pw = 0; esp_wifi_get_max_tx_power(&pw);
    OUT.printf("# wifi diag: mode %d (2=AP) ssid \"%s\" len %d channel %d auth %d max_conn %d hidden %d beacon %d ms | tx power %.2f dBm | ip %s\n",
               (int)md, (const char *)c.ap.ssid, c.ap.ssid_len, c.ap.channel, (int)c.ap.authmode, c.ap.max_connection, c.ap.ssid_hidden,
               c.ap.beacon_interval, pw / 4.0, WiFi.softAPIP().toString().c_str());
    OUT.printf("# wifi diag: heap internal free %u largest %u | dma free %u largest %u | psram free %u | min internal ever %u\n",
               (unsigned)heap_caps_get_free_size(MALLOC_CAP_INTERNAL), (unsigned)heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL),
               (unsigned)heap_caps_get_free_size(MALLOC_CAP_DMA), (unsigned)heap_caps_get_largest_free_block(MALLOC_CAP_DMA),
               (unsigned)heap_caps_get_free_size(MALLOC_CAP_SPIRAM), (unsigned)heap_caps_get_minimum_free_size(MALLOC_CAP_INTERNAL));
    return true;
  }
  if (!strcmp(a, "off")) {
    if (!wifiOn) OUT.println("# wifi: already off");
    else if (inWeb) { wdEnd("page"); wifiStopReq = true; OUT.println("# wifi off: setup mode ends after this reply"); }   // Task 61: the drive stops now
    else wifiStop("command");
    return true;
  }
  OUT.println("# wifi: usage wifi | wifi on | wifi off");
  return true;
}
static bool v2WifiRefuse(const char *s) {   // called for every serial line, before v1.6 handles it
  static const char *const W[] = {"v ", "pos ", "wig ", "rev", "stopcmp ", "brakerev ", "brakep ", "dir ", "faulttest", "meas", "zero"};
  bool motion = s[0] == 'p' && (s[1] == ' ' || isdigit((unsigned char)s[1]));
  for (auto w : W) if (!strncmp(s, w, strlen(w))) motion = true;
  if (encRunning() && (motion || !strncmp(s, "sim", 3))) { Serial.printf("# refused %s: enctest is running (enctest stop)\n", s); return true; }
  if (wifiOn && motion) { Serial.printf("# refused %s: Wi-Fi setup mode is on (wifi off first)\n", s); return true; }
  return false;
}
static void v2WifiSetup() {
  uint64_t mac = ESP.getEfuseMac();
  const uint8_t *m = (const uint8_t *)&mac;
  snprintf(chipId4, sizeof chipId4, "%02X%02X", m[4], m[5]);
  pinMode(PIN_BOOT, INPUT_PULLUP);
  loopTimeReset();
  WiFi.onEvent([](arduino_event_id_t e, arduino_event_info_t) {   // radio events on serial (setup mode only)
    Serial.printf("# wifi event %d (%s) at %lu ms\n", (int)e, WiFi.eventName(e), (unsigned long)millis());
  });
}
static void v2WifiLoop(uint32_t now) {
  loopTimeTick();
  // BOOT button: held 3 s toggles setup mode (once per press). v2.11: held on to 10 s: the setup password back to
  // hovernode, saved (only that key in the file), setup mode on with it; the LED flashes green fast for 3 s.
  static uint32_t downMs = 0;
  static bool fired = false, fired10 = false;
  bool down = (injSw[3] >= 0 ? injSw[3] : digitalRead(PIN_BOOT)) == LOW;   // inject sw boot 0 = held (test)
  if (down) {
    if (!downMs) downMs = now ? now : 1;
    if (!fired && now - downMs >= 3000) {
      fired = true;
      Serial.println("# BOOT held 3 s");
      if (wifiOn) wifiStop("BOOT long press"); else wifiStart("BOOT long press");
    }
    if (!fired10 && now - downMs >= 10000) {
      fired10 = true;
      passResetUntil = (now + 3000) ? now + 3000 : 1;
      bool saved = savePassOnly(WIFI_PASS_DEFAULT);
      Serial.printf("# BOOT held 10 s: setup password back to the default (hovernode), %s; nothing else changed; setup mode on\n",
                    saved ? "saved" : "NOT saved (file system)");
      if (wifiOn && !wifiEnding) wifiDown("BOOT held 10 s: the access point restarts with the default password");
      if (!wifiOn && !wifiEnding) wifiStart("BOOT held 10 s");
    }
  } else { downMs = 0; fired = false; fired10 = false; }
  if (wifiOn) {
    lpdMark("wifi-pre");
    web->serve();
    web->drain();
    lpdMark("web");
    static uint32_t stopSeen = 0;                       // "wifi off" from the page: stop once its reply is sent
    if (wifiStopReq) {
      if (!stopSeen) stopSeen = millis() ? millis() : 1;
      if (web->idle() || millis() - stopSeen > 500) { wifiStopReq = false; stopSeen = 0; wifiStop("page"); return; }
    }
    int c = WiFi.softAPgetStationNum();
    if (c != wifiClients) { Serial.printf("# wifi: %d client(s) connected\n", c); wifiClients = c; webAct(); }
    if (wifiEnding && (wdStill() || millis() - wifiEndMs > (uint32_t)cfg.brake_max_ms)) {   // Task 61: brake first, Wi-Fi off after
      Serial.printf("# wifi: the wheel is %s %lu ms after the stop: the access point goes down now\n", wdStill() ? "still" : "NOT still (brake_max_ms reached)",
                    (unsigned long)(millis() - wifiEndMs));
      wifiDown(wifiEndWhy); return;
    }
    if (wifiEnding) return;
    if (wdArmed || mmOn) wifiActMs = millis();         // Task 59: no time-out while the drive panel is armed (v2.11: or measuring)
    if ((int32_t)(millis() - wifiActMs) > (int32_t)(cfg.wifi_idle_s * 1000)) wifiStop("no activity");   // millis(): now may predate a start in this pass
  }
  encLoop(now);
  lpdMark("wifi-end");
  ledUpdate(now);
}
static bool v2LedCmd(const char *a) {   // Task 90: led red|green|blue|white|off: one colour for 10 s (the colour order check)
  static const char *const N[] = {"red", "green", "blue", "white", "off"};
  static const uint8_t C[][3] = {{60, 0, 0}, {0, 60, 0}, {0, 0, 60}, {40, 40, 40}, {0, 0, 0}};
  for (int i = 0; i < 5; i++) if (!strcmp(a, N[i])) {
    memcpy(ledTestRgb, C[i], 3); ledTestUntil = i < 4 ? millis() + 10000 : 0;
    if (i == 4) ledSet(0, 0, 0, 0);   // dark; the normal pattern takes over on the next pass
    OUT.printf("# led %s%s (colour order RGB)\n", N[i], i < 4 ? " for 10 s" : ": back to the normal pattern");
    return true;
  }
  OUT.println("# led: usage led red|green|blue|white|off (one colour for 10 s)");
  return true;
}
static void v2Identify() { identUntil = millis() + 10000; OUT.println("# identify: LED flashes white for 10 s"); }
// Task 82: id -- who this node is, one line, no side effects, every mode. No password.
static void v2IdCmd() {
  uint64_t m64 = ESP.getEfuseMac();
  const uint8_t *m = (const uint8_t *)&m64;
  char line[200];
  formatIdLine(line, sizeof line, m, FW_V2_BUILD, cfg.name, cfg.machine, cfg.position, cfg.side != 0, cfg.fwd_dir != 0, inWord(), cfg.unlock != 0);
  Serial.println(line);
}
