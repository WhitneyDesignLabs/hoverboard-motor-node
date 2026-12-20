// Host tests for node-fw-v2's plain C++ parts (Task 58). Build and run: tests\run_host_tests.bat (MSVC 2017).
// The JSON side of the settings (cJSON on the board) is tested ON THE BOARD by `cfg selftest`.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include "../src/cfgschema.h"
#include "../src/ibus.h"
#include "../src/potin.h"
#include "../src/simwheel.h"
#include "../src/drivectl.h"
#include "../src/nodeiface.h"
#include "../src/speedest.h"
#include "../src/loopguard.h"
#include "../src/motormeas.h"

static int nPass = 0, nFail = 0;
#define CHECK(cond, ...) do { if (cond) { nPass++; } else { nFail++; printf("FAIL %s:%d: ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)
#define NEAR(a, b, tol) (fabs((double)(a) - (double)(b)) <= (tol))

// ------------------------------------------------------------------ settings schema
static void testCfg() {
  NodeCfg c; cfgDefaults(c);
  // defaults = v1.6 behaviour with set C
  CHECK(c.mode == 0, "default mode serial");
  CHECK(c.cap == 13.0f, "default cap 13");
  CHECK(c.kp == 2.6f && c.ki == 40.0f && c.kv == 9.1f && c.d0 == 0.95f, "set C gains");
  CHECK(c.kb == 25.0f && c.kbe == 0.03f && c.lgd == 1500.0f && c.cpr == 328, "set C kb kbe lgd cpr");
  CHECK(c.kpp == 6.0f && c.vmax == 0.5f && c.slew == 400.0f && c.pdz == 1 && c.ilim == 0 && c.lgp == 3.5f && c.lgw == 60, "v1.6 defaults for the rest");
  char why[128], out[80];
  // set / get each type
  CHECK(cfgSetStr(c, cfgFind("kp"), "3.5", why, sizeof why) && c.kp == 3.5f, "kp 3.5");
  CHECK(!cfgSetStr(c, cfgFind("kp"), "999", why, sizeof why) && c.kp == 3.5f, "kp 999 refused, unchanged");
  CHECK(strstr(why, "outside 0..200") != nullptr, "reason says range: %s", why);
  CHECK(!cfgSetStr(c, cfgFind("kp"), "abc", why, sizeof why) && strstr(why, "not a number"), "kp abc refused: %s", why);
  CHECK(!cfgSetStr(c, cfgFind("kp"), "3x", why, sizeof why), "kp 3x refused (trailing text)");
  CHECK(!cfgSetStr(c, cfgFind("kp"), "nan", why, sizeof why), "kp nan refused");
  CHECK(!cfgSetStr(c, cfgFind("kp"), "", why, sizeof why), "kp empty refused");
  CHECK(cfgSetStr(c, cfgFind("pdz"), "3", why, sizeof why) && c.pdz == 3, "pdz 3");
  CHECK(!cfgSetStr(c, cfgFind("pdz"), "2.5", why, sizeof why) && strstr(why, "whole"), "pdz 2.5 refused: %s", why);
  CHECK(cfgSetStr(c, cfgFind("mode"), "ibus", why, sizeof why) && c.mode == 2, "mode ibus");
  CHECK(!cfgSetStr(c, cfgFind("mode"), "can", why, sizeof why) && c.mode == 2 && strstr(why, "serial|pot|ibus"), "mode can refused: %s", why);
  cfgGetStr(c, cfgFind("mode"), out, sizeof out, true); CHECK(!strcmp(out, "ibus"), "get mode = %s", out);
  CHECK(cfgSetStr(c, cfgFind("sw_rev"), "false", why, sizeof why) && c.sw_rev == 0, "sw_rev false");
  CHECK(!cfgSetStr(c, cfgFind("sw_rev"), "maybe", why, sizeof why), "sw_rev maybe refused");
  cfgGetStr(c, cfgFind("sw_rev"), out, sizeof out, true); CHECK(!strcmp(out, "false"), "get sw_rev = %s", out);
  CHECK(cfgSetStr(c, cfgFind("position"), "left front", why, sizeof why) && !strcmp(c.position, "left front"), "position text");
  CHECK(!cfgSetStr(c, cfgFind("position"), "this is far too long for it", why, sizeof why), "position too long refused");
  CHECK(!cfgSetStr(c, cfgFind("name"), "", why, sizeof why), "empty name refused");
  CHECK(!cfgSetStr(c, cfgFind("name"), "a\"b", why, sizeof why), "quote in name refused");
  CHECK(!cfgSetStr(c, cfgFind("wifi_pass"), "short", why, sizeof why), "short wifi_pass refused");
  CHECK(cfgSetStr(c, cfgFind("wifi_pass"), "longenough1", why, sizeof why), "wifi_pass 11 chars");
  cfgGetStr(c, cfgFind("wifi_pass"), out, sizeof out, true); CHECK(!strcmp(out, "********"), "secret masked: %s", out);
  cfgGetStr(c, cfgFind("wifi_pass"), out, sizeof out, false); CHECK(!strcmp(out, "longenough1"), "secret unmasked for export");
  CHECK(!cfgSetStr(c, cfgFind("immediate_max"), "1.5", why, sizeof why), "immediate_max above 1 turn/s refused");
  CHECK(cfgFind("nosuchkey") == nullptr, "unknown key not found");
  // every key: get -> set round trip is exact
  NodeCfg d; cfgDefaults(d); strcpy(d.wifi_pass, "abcdefgh12");
  int bad = 0;
  for (int i = 0; i < CFG_NKEYS; i++) {
    NodeCfg e; cfgDefaults(e);
    cfgGetStr(d, &CFG_KEYS[i], out, sizeof out, false);
    if (!cfgSetStr(e, &CFG_KEYS[i], out, why, sizeof why)) { bad++; printf("  round trip %s=%s: %s\n", CFG_KEYS[i].key, out, why); }
  }
  CHECK(bad == 0, "every default value is accepted back (%d bad)", bad);
  // cross checks
  NodeCfg x; cfgDefaults(x);
  CHECK(cfgCross(x, why, sizeof why), "defaults pass the cross checks: %s", why);
  x.ibus_brake = 5; CHECK(!cfgCross(x, why, sizeof why) && strstr(why, "channel 5"), "two uses of channel 5 refused: %s", why);
  cfgDefaults(x); x.pot_max = x.pot_min + 10; CHECK(!cfgCross(x, why, sizeof why), "pot span too small refused");
  // access point names
  char ap[40];
  cfgDefaults(x); cfgApName(x, "3A7C", ap, sizeof ap); CHECK(!strcmp(ap, "HoverNode-3A7C"), "unnamed AP %s", ap);
  strcpy(x.machine, "tank"); strcpy(x.position, "LF"); cfgApName(x, "3A7C", ap, sizeof ap); CHECK(!strcmp(ap, "HoverNode-tank-LF-3A7C"), "AP %s", ap);
  strcpy(x.position, "left front"); cfgApName(x, "3A7C", ap, sizeof ap); CHECK(!strcmp(ap, "HoverNode-tank-left-front-3A7C"), "AP %s", ap);
  // presets
  NodeCfg p; cfgSetD48(p); CHECK(p.kp == 1.88f && p.ki == 28.9f && p.kv == 6.57f && p.d0 == 0.69f && p.kb == 25.0f, "D48 = set C x 0.722");
}

// ------------------------------------------------------------------ Task 59: the description of every setting
static int wordCount(const char *s, char sep) { int n = 1; for (; *s; s++) if (*s == sep) n++; return n; }
static bool textOk(const char *s) { for (; *s; s++) if (*s == '"' || *s == '\\' ||(unsigned char)*s < 32 || (unsigned char)*s > 126) return false; return true; }
static void testMeta() {
  int perGroup[G_COUNT] = {0};
  for (int i = 0; i < CFG_NKEYS; i++) {
    const CfgKey *k = &CFG_KEYS[i];
    CHECK(k->label && strlen(k->label) >= 3, "%s: has a label", k->key);
    CHECK(k->unit && *k->unit, "%s: has a unit (or \"none\")", k->key);
    CHECK(k->help && strlen(k->help) >= 30, "%s: has an explanation", k->key);
    CHECK(k->group < G_COUNT, "%s: has a group", k->key);
    if (k->group < G_COUNT) perGroup[k->group]++;
    CHECK(textOk(k->label) && textOk(k->unit) && textOk(k->help) && (!k->wordHelp || textOk(k->wordHelp)),
          "%s: plain printable text, no quotes or backslashes", k->key);
    CHECK(!strchr(k->help, '|'), "%s: no | in the explanation", k->key);
    if (k->type == CT_ENUM) CHECK(k->wordHelp && wordCount(k->wordHelp, '|') == wordCount(k->words, '|'),
                                  "%s: one description per choice", k->key);
    else CHECK(k->wordHelp == nullptr, "%s: choice descriptions only on choice keys", k->key);
    if (k->flags & CF_RIG) CHECK(strstr(k->help, "Test rig only") != nullptr, "%s: marked test rig, says so", k->key);
    if (strstr(k->help, "Test rig only")) CHECK((k->flags & CF_RIG) != 0, "%s: says test rig, is marked", k->key);
    int same = 0, sameLabel = 0;
    for (int j = 0; j < CFG_NKEYS; j++) {
      if (!strcmp(CFG_KEYS[j].key, k->key)) same++;
      if (!strcmp(CFG_KEYS[j].label, k->label)) sameLabel++;
    }
    CHECK(same == 1, "%s: appears exactly once (%d)", k->key, same);
    CHECK(sameLabel == 1, "%s: label used once (%d)", k->key, sameLabel);
    // the default sits inside the range, and is accepted back by the same check every way in uses
    NodeCfg d; cfgDefaults(d);
    const char *base = (const char *)&d;
    char why[128], txt[80];
    switch (k->type) {
      case CT_FLOAT: { float v = *(const float *)(base + k->off); CHECK(v >= k->lo && v <= k->hi, "%s: default %g in %g..%g", k->key, v, k->lo, k->hi); break; }
      case CT_INT: { int32_t v = *(const int32_t *)(base + k->off); CHECK(v >= k->lo && v <= k->hi, "%s: default %ld in %g..%g", k->key, (long)v, k->lo, k->hi); break; }
      case CT_BOOL: { int32_t v = *(const int32_t *)(base + k->off); CHECK(v == 0 || v == 1, "%s: default true/false", k->key); break; }
      case CT_ENUM: { int32_t v = *(const int32_t *)(base + k->off); CHECK(v >= 0 && v < wordCount(k->words, '|'), "%s: default is one of %s", k->key, k->words); break; }
      case CT_STR: {
        size_t n = strlen(base + k->off);
        if (k->flags & CF_SECRET) CHECK(!strcmp(base + k->off, WIFI_PASS_DEFAULT), "%s: the public default (Task 89)", k->key);
        else CHECK(n >= k->lo && n <= k->hi, "%s: default length %u in %g..%g", k->key, (unsigned)n, k->lo, k->hi);
        break;
      }
    }
    if (!(k->flags & CF_SECRET)) {
      cfgDefaultStr(k, txt, sizeof txt);
      NodeCfg e; cfgDefaults(e);
      CHECK(cfgSetStr(e, k, txt, why, sizeof why), "%s: default text %s accepted back: %s", k->key, txt, why);
    }
  }
  for (int g = 0; g < G_COUNT; g++) CHECK(perGroup[g] > 0, "group %s has keys", CFG_GROUPS[g].id);
  // the levels: the Basic groups are the five of the brief, in order, then only Advanced groups
  for (int g = 0; g < G_COUNT; g++) CHECK(CFG_GROUPS[g].advanced == (g >= G_LIMITS), "group %s level", CFG_GROUPS[g].id);
  const char *basicKeys[] = {"name", "machine", "position", "side", "fwd_dir", "mode", "speed_max", "ramp_up_s", "ramp_down_s",
                             "reverse", "brake_mode", "brake_hold_ms", "brake_release", "brake_stop_above", "gainset"};
  int nb = 0;
  for (int i = 0; i < CFG_NKEYS; i++) if (!CFG_GROUPS[CFG_KEYS[i].group].advanced) nb++;
  CHECK(nb == (int)(sizeof basicKeys / sizeof basicKeys[0]), "%d Basic keys", nb);
  for (auto b : basicKeys) CHECK(cfgFind(b) && !CFG_GROUPS[cfgFind(b)->group].advanced, "%s is Basic", b);
  CHECK(cfgFind("drive_max") && fabsf(cfgFind("drive_max")->hi - cfgFind("speed_max")->hi) < 1e-6, "drive_max range as speed_max");
  NodeCfg z; cfgDefaults(z); CHECK(z.drive_max == 0.5f, "top speed from the page defaults to 0.5 turns/s");
  // Task 74
  CHECK(z.brake_release == 0, "brake_release defaults to resume");
  const CfgKey *br = cfgFind("brake_release");
  CHECK(br && br->group == G_BRAKE && br->type == CT_ENUM && (br->flags & CF_MOTION), "brake_release: a Braking choice that affects motion");
  char why[128], out[32];
  CHECK(br && cfgSetStr(z, br, "neutral", why, sizeof why) && z.brake_release == 1, "brake_release neutral");
  cfgGetStr(z, br, out, sizeof out, true); CHECK(!strcmp(out, "neutral"), "get brake_release = %s", out);
  CHECK(br && !cfgSetStr(z, br, "stop", why, sizeof why) && z.brake_release == 1 && strstr(why, "resume|neutral"), "brake_release stop refused: %s", why);
  CHECK(br && cfgSetStr(z, br, "resume", why, sizeof why) && z.brake_release == 0, "brake_release resume");
}

// host_tests --glossary <file.md>: the table as markdown, for the report (the same table the page is built from)
static void mdCell(FILE *f, const char *s) { for (; *s; s++) { if (*s == '|') fputs("\\|", f); else fputc(*s, f); } }
static int glossary(const char *path) {
  FILE *f = fopen(path, "w");
  if (!f) return 2;
  fprintf(f, "| Key | Label | Unit | Group | Level | Default | Range | Drive | Explanation |\n|---|---|---|---|---|---|---|---|---|\n");
  for (int g = 0; g < G_COUNT; g++)
    for (int i = 0; i < CFG_NKEYS; i++) {
      const CfgKey *k = &CFG_KEYS[i];
      if (k->group != g) continue;
      char def[80], rng[120];
      cfgDefaultStr(k, def, sizeof def); cfgRangeStr(k, rng, sizeof rng);
      fprintf(f, "| `%s` | ", k->key); mdCell(f, k->label); fputs(" | ", f); mdCell(f, k->unit);
      fprintf(f, " | %s | %s | %s | ", CFG_GROUPS[g].title, CFG_GROUPS[g].advanced ? "Advanced" : "Basic", *def ? def : "(empty)");
      mdCell(f, rng); fprintf(f, " | %s | ", cfgResetsDrive(k) ? "safe start" : "no effect"); mdCell(f, k->help);
      if (k->wordHelp) { fputs(" Choices: ", f); mdCell(f, k->wordHelp); }
      fputs(" |\n", f);
    }
  fclose(f);
  printf("glossary: %d keys written to %s\n", CFG_NKEYS, path);
  return 0;
}

// ------------------------------------------------------------------ iBUS
static void feedFrame(IbusParser &p, const uint8_t *f, uint32_t &t, int &last) {
  for (int i = 0; i < IBUS_LEN; i++) { int r = p.feed(f[i], t); if (r) last = r; t += 87; }   // 87 us per byte at 115200
}
static void testIbus() {
  IbusParser p; uint16_t v[IBUS_NCH]; uint8_t f[IBUS_LEN];
  for (int i = 0; i < IBUS_NCH; i++) v[i] = (uint16_t)(1000 + 50 * i);
  ibusBuild(v, f, false);
  // a known frame by hand: all channels 1500 -> checksum
  {
    uint16_t m[IBUS_NCH]; for (int i = 0; i < IBUS_NCH; i++) m[i] = 1500;
    uint8_t g[IBUS_LEN]; ibusBuild(m, g, false);
    uint32_t sum = 0x20 + 0x40 + 14 * (0xDC + 0x05);       // 1500 = 0x05DC
    CHECK(g[30] == ((0xFFFF - sum) & 0xFF) && g[31] == ((0xFFFF - sum) >> 8), "checksum = 0xFFFF - sum of 30 bytes");
  }
  uint32_t t = 1000; int last = 0;
  feedFrame(p, f, t, last);
  CHECK(last == 1 && p.good == 1, "good frame parsed");
  bool same = true; for (int i = 0; i < IBUS_NCH; i++) same &= p.ch[i] == v[i];
  CHECK(same, "channels as sent");
  CHECK(p.chan(1) == 1000 && p.chan(14) == 1650 && p.chan(0) == 1500, "chan() 1-based, 0 = centre");
  // corrupt checksum
  ibusBuild(v, f, true); last = 0; t += 7000; feedFrame(p, f, t, last);
  CHECK(last == -1 && p.bad == 1 && p.badRun == 1, "bad checksum counted");
  ibusBuild(v, f, true); t += 7000; feedFrame(p, f, t, last); CHECK(p.badRun == 2, "bad run 2");
  ibusBuild(v, f, false); t += 7000; last = 0; feedFrame(p, f, t, last); CHECK(last == 1 && p.badRun == 0, "good frame resets the bad run");
  // garbage before a frame, no gap
  uint8_t junk[5] = {0x55, 0x20, 0x13, 0x40, 0x00};
  t += 7000; for (int i = 0; i < 5; i++) { p.feed(junk[i], t); t += 87; }
  uint32_t g0 = p.good; last = 0; feedFrame(p, f, t, last);
  // the junk may swallow bytes of the next frame; a time gap must resync
  t += 7000; last = 0; feedFrame(p, f, t, last);
  CHECK(p.good >= g0 + 1 && last == 1, "resync after junk (good %u -> %u)", (unsigned)g0, (unsigned)p.good);
  // a frame cut short, then a gap: the next frame is good
  t += 7000; for (int i = 0; i < 10; i++) { p.feed(f[i], t); t += 87; }
  t += 5000; last = 0; feedFrame(p, f, t, last);
  CHECK(last == 1, "gap of 5 ms drops a half frame");
  // a frame split in two with a 1 ms pause inside: still one frame (gap < 3 ms)
  t += 7000; last = 0;
  for (int i = 0; i < IBUS_LEN; i++) { int r = p.feed(f[i], t); if (r) last = r; t += (i == 15) ? 1000 : 87; }
  CHECK(last == 1, "1 ms pause inside a frame is fine");
  // normalisation and mix
  CHECK(ibusNorm(1500, 20) == 0 && ibusNorm(1515, 20) == 0, "centre and dead band");
  CHECK(NEAR(ibusNorm(2000, 20), 1, 1e-6) && NEAR(ibusNorm(1000, 20), -1, 1e-6), "ends");
  CHECK(NEAR(ibusNorm(1760, 20), (260.0 - 20) / 480, 1e-6), "linear outside the band");
  CHECK(NEAR(ibusNorm(2100, 20), 1, 1e-6), "clamped");
  CHECK(NEAR(ibusMix(0.5f, 0.2f, 0.5f, false), 0.6, 1e-6) && NEAR(ibusMix(0.5f, 0.2f, 0.5f, true), 0.4, 1e-6), "left +, right -");
  CHECK(NEAR(ibusMix(0.9f, 1.0f, 0.5f, false), 1.0, 1e-6) && NEAR(ibusMix(-0.9f, -1.0f, 0.5f, false), -1.0, 1e-6), "mix clamped");
  CHECK(NEAR(ibusMix(0, 1, 0.5f, false), 0.5, 1e-6) && NEAR(ibusMix(0, 1, 0.5f, true), -0.5, 1e-6), "spin on the spot");
  // failsafe
  IbusParser q; for (int i = 0; i < IBUS_NCH; i++) q.ch[i] = 1500;
  int used[2] = {2, 1};
  CHECK(!ibusFailsafe(q, used, 2, 950, 2050), "centred = no failsafe");
  q.ch[1] = 900; CHECK(ibusFailsafe(q, used, 2, 950, 2050), "throttle 900 = failsafe");
  q.ch[1] = 1500; q.ch[13] = 0; CHECK(!ibusFailsafe(q, used, 2, 950, 2050), "unused channel ignored");
  // Task 61: the speed-range switch
  CHECK(ibusRangePos(1000) == 0 && ibusRangePos(1249) == 0 && ibusRangePos(1250) == 1 && ibusRangePos(1500) == 1 &&
        ibusRangePos(1750) == 1 && ibusRangePos(1751) == 2 && ibusRangePos(2000) == 2, "range: low / middle / high bands");
  CHECK(NEAR(ibusRangeShare(0, 0.33f, 0.66f), 0.33, 1e-6) && NEAR(ibusRangeShare(1, 0.33f, 0.66f), 0.66, 1e-6) &&
        ibusRangeShare(2, 0.33f, 0.66f) == 1.0f, "range: shares low, middle, high = 1");
  CHECK(ibusRangePos(1000) == 0 && ibusRangePos(2000) == 2, "range: a 2-position switch gives low and high");
  int used5[3] = {2, 1, 6};
  q.ch[5] = 900; CHECK(ibusFailsafe(q, used5, 3, 950, 2050), "range channel at 900 us in use = failsafe");
  q.ch[5] = 2100; CHECK(ibusFailsafe(q, used5, 3, 950, 2050), "range channel at 2100 us in use = failsafe");
  CHECK(!ibusFailsafe(q, used5, 2, 950, 2050), "range channel not in use: ignored");
  q.ch[5] = 1500;
  NodeCfg rc; cfgDefaults(rc); char why[128];
  CHECK(rc.ibus_range == 0 && rc.range_lo == 0.33f && rc.range_mid == 0.66f, "range defaults: channel 0 (none), 0.33, 0.66");
  rc.ibus_range = 5; CHECK(!cfgCross(rc, why, sizeof why) && strstr(why, "ibus_range"), "range channel shared with enable refused: %s", why);
  rc.ibus_range = 6; CHECK(cfgCross(rc, why, sizeof why), "range channel 6 accepted");
  rc.range_lo = 0.8f; CHECK(!cfgCross(rc, why, sizeof why) && strstr(why, "range_lo"), "range_lo above range_mid refused: %s", why);
  cfgDefaults(rc);
  CHECK(!cfgSetStr(rc, cfgFind("range_lo"), "0", why, sizeof why) && !cfgSetStr(rc, cfgFind("range_mid"), "1.2", why, sizeof why), "range shares 0.01..1 (0 and 1.2 refused)");
  CHECK(cfgFind("ibus_range") && cfgFind("ibus_range")->group == G_IBUS && cfgFind("range_lo")->group == G_IBUS && cfgFind("range_mid")->group == G_IBUS,
        "range keys in the FlySky iBUS group");
}

// ------------------------------------------------------------------ pot
static void testPot() {
  CHECK(potToThrottle(0, 100, 3900, 5) == 0, "broken wiper (0) reads 0");
  CHECK(potToThrottle(100 + 0.05f * 3800, 100, 3900, 5) == 0, "top of the dead zone = 0");
  CHECK(NEAR(potToThrottle(3900, 100, 3900, 5), 1, 1e-6) && NEAR(potToThrottle(4095, 100, 3900, 5), 1, 1e-6), "full and over");
  CHECK(NEAR(potToThrottle(100 + 0.525f * 3800, 100, 3900, 5), 0.5, 1e-4), "half way above the dead zone");
  PotFilter f; float y = 0;
  y = f.step(4000, 1, 50); CHECK(y == 4000, "filter starts at the first sample");
  for (int i = 0; i < 50; i++) y = f.step(0, 1, 50);
  CHECK(y > 1300 && y < 1600, "one time constant: about 37 %% left (%.0f)", y);
  for (int i = 0; i < 500; i++) y = f.step(0, 1, 50);
  CHECK(y < 1, "settles");
}

// ------------------------------------------------------------------ simulated wheel
static void testSim() {
  SimWheel w;
  for (int i = 0; i < 2000; i++) w.step(10.95f, false, 0.001f);   // 10 % above d0
  CHECK(NEAR(w.v, 360, 1), "steady 36 c/s per %% above d0: %.1f", w.v);
  CHECK(w.pos > 600, "position advances (%.0f)", w.pos);
  for (int i = 0; i < 2000; i++) w.step(-10.95f, false, 0.001f);
  CHECK(NEAR(w.v, -360, 1), "DIR F counts down: %.1f", w.v);
  for (int i = 0; i < 300; i++) w.step(0, true, 0.001f);
  CHECK(fabs(w.v) < 1, "brake stops it in 0.3 s (%.2f)", w.v);
  w.v = 300; for (int i = 0; i < 1000; i++) w.step(0, false, 0.001f);
  CHECK(w.v > 145 && w.v < 165, "coast decays with 1.5 s: 300 x e^-(1/1.5) = 154 (%.0f)", w.v);
  w.stall = true; w.step(20, false, 0.001f); CHECK(w.v == 0, "stall holds 0");
  SimWheel z; for (int i = 0; i < 1000; i++) z.step(0.9f, false, 0.001f); CHECK(z.v == 0, "inside the dead band no motion");
}

// ------------------------------------------------------------------ drive control (with the simulated wheel in the loop)
struct Rig {
  DriveCtl d; SimWheel w; uint32_t ms = 0; DriveOut o; char evs[40][112]; int nev = 0;
  // crude stand-in for the speed loop: duty = feed-forward from the target (36 c/s per %, 328 c/turn)
  void run(DriveIn in, int steps) {
    for (int i = 0; i < steps; i++) {
      float wheel = (float)(w.v / 328.0);
      o = d.step(in, wheel, 0.005f, ms);
      char e[112]; if (d.takeEvent(e, sizeof e) && nev < 40) strcpy(evs[nev++], e);
      float duty = 0;
      if (o.run && !o.brake && o.vt != 0) duty = (o.vt > 0 ? 1 : -1) * (0.95f + fabsf(o.vt) * 328 / 36);
      for (int k = 0; k < 5; k++) w.step(duty, o.brake, 0.001f);
      ms += 5;
    }
  }
  bool saw(const char *s) { for (int i = 0; i < nev; i++) if (strstr(evs[i], s)) return true; return false; }
};
static DriveIn ok(float cmd) { DriveIn i; i.valid = true; i.enable = true; i.cmd = cmd; return i; }

static void testDrive() {
  { // safe start: a non-neutral start does nothing; neutral arms
    Rig r; r.d.reset("power-up");
    r.run(ok(0.5f), 400);
    CHECK(!r.d.armed && !r.o.run && r.w.v == 0, "safe start blocks a non-neutral start");
    r.run(ok(0), 2); CHECK(r.d.armed, "neutral arms");
    CHECK(r.saw("armed"), "armed event");
    r.run(ok(0.5f), 200);   // 1 s at ramp_up 1 turn/s/s -> 0.5
    CHECK(r.o.run && NEAR(r.o.vt, 0.5, 1e-3), "ramped to 0.5 turns/s in 0.5 s (%.3f)", r.o.vt);
    r.run(ok(0.5f), 400); CHECK(NEAR(r.w.v / 328, 0.5, 0.02), "wheel follows (%.3f t/s)", r.w.v / 328);
  }
  { // ramp rate
    Rig r; r.d.reset("t"); r.d.cfg.speedMax = 2; r.run(ok(0), 2);
    r.run(ok(1), 100);   // 0.5 s
    CHECK(NEAR(r.o.vt, 0.5, 0.01), "ramp_up 1 turn/s per s (%.3f after 0.5 s)", r.o.vt);
    r.run(ok(1), 400); CHECK(NEAR(r.o.vt, 2.0, 1e-3), "reaches speed_max x cmd");
    r.run(ok(0), 100); CHECK(NEAR(r.o.vt, 1.0, 0.01), "ramp_down 2 turns/s per s (%.3f)", r.o.vt);
  }
  { // Task 61: the speed range scales the result, a change while moving goes through the ramps
    Rig r; r.d.reset("t"); r.d.cfg.speedMax = 1; r.run(ok(0), 2);
    DriveIn lo = ok(1); lo.range = 0.33f;
    r.run(lo, 400); CHECK(NEAR(r.o.vt, 0.33, 1e-3), "range low: full stick = 0.33 of top speed (%.3f)", r.o.vt);
    DriveIn hi = ok(1); hi.range = 1.0f;
    r.run(hi, 20);   // 0.1 s at ramp_up 1 turn/s per s: +0.1, not a step to 1
    CHECK(NEAR(r.o.vt, 0.43, 0.006), "range low -> high while moving: ramps up (%.3f after 0.1 s)", r.o.vt);
    r.run(hi, 200); CHECK(NEAR(r.o.vt, 1.0, 1e-3), "then reaches full top speed (%.3f)", r.o.vt);
    DriveIn mid = ok(1); mid.range = 0.66f;
    r.run(mid, 20); CHECK(NEAR(r.o.vt, 0.8, 0.006), "range high -> middle while moving: ramps down at ramp_down (%.3f after 0.1 s)", r.o.vt);
    r.run(mid, 200); CHECK(NEAR(r.o.vt, 0.66, 1e-3), "then settles at 0.66 (%.3f)", r.o.vt);
    DriveIn half = ok(-0.5f); half.range = 0.66f;
    r.run(half, 1200); CHECK(NEAR(r.o.vt, -0.33, 1e-3), "range scales steering/throttle result both ways (%.3f)", r.o.vt);
    Rig s; s.d.reset("t"); DriveIn small = ok(0.05f); small.range = 0.33f; s.run(small, 4);
    CHECK(!s.d.armed, "safe start judged on the stick, not the scaled result (0.05 x 0.33 does not count as neutral)");
  }
  // reversal in each behaviour
  for (int mode = 0; mode < 3; mode++) {
    Rig r; r.d.reset("t"); r.d.cfg.reverse = mode; r.d.cfg.brakeMode = 0; r.run(ok(0), 2);
    r.run(ok(0.5f), 600);   // 3 s, at 0.5 t/s
    float vmin = 1e9f, vmax = -1e9f; bool braked = false; int t0 = r.ms, tCross = -1;
    for (int i = 0; i < 1200; i++) {
      r.run(ok(-0.5f), 1);
      if (r.o.vt < vmin) vmin = r.o.vt;
      if (r.o.vt > vmax) vmax = r.o.vt;
      braked |= r.o.brake;
      if (tCross < 0 && r.w.v < 0) tCross = r.ms - t0;
    }
    CHECK(NEAR(r.o.vt, -0.5, 1e-3) && NEAR(r.w.v / 328, -0.5, 0.03), "reverse %d ends at -0.5 (vt %.3f, wheel %.3f)", mode, r.o.vt, r.w.v / 328);
    if (mode == 0) CHECK(!braked && tCross > 150, "ramp: no brake, crosses zero after %d ms", tCross);
    if (mode == 1) CHECK(braked && r.saw("brake then reverse: duty 0 + brake") && r.saw("wheel still"), "brake then reverse: braked, waited for still");
    if (mode == 2) CHECK(!braked && r.saw("immediate reversal at"), "immediate: flipped at once");
  }
  { // immediate refused above immediate_max
    Rig r; r.d.reset("t"); r.d.cfg.reverse = 2; r.d.cfg.speedMax = 2; r.d.cfg.immMax = 1; r.run(ok(0), 2);
    r.run(ok(1), 800);   // 2 t/s
    r.run(ok(-1), 400);
    CHECK(r.saw("immediate reversal refused"), "immediate refused at 2 t/s");
  }
  { // input lost while running: stop at once, brake per setting, re-arm only at neutral
    Rig r; r.d.reset("t"); r.d.cfg.brakeMode = 1; r.run(ok(0), 2); r.run(ok(0.5f), 400);
    DriveIn lost = ok(0.5f); lost.valid = false; lost.why = "no frame for 200 ms";
    r.run(lost, 1);
    CHECK(!r.o.run && r.o.brake && !r.d.armed, "lost input: loop off and brake in the same step");
    CHECK(r.saw("STOP (no frame for 200 ms)"), "stop event names the reason");
    r.run(lost, 400); CHECK(!r.o.brake, "stop mode: brake released once still + hold");
    r.run(ok(0.5f), 200); CHECK(!r.o.run && !r.d.armed, "input back, stick not neutral: stays stopped");
    r.run(ok(0), 2); CHECK(r.d.armed, "neutral re-arms");
  }
  { // brake input brakes and disarms; coast mode does not brake on loss
    Rig r; r.d.reset("t"); r.d.cfg.brakeMode = 0; r.run(ok(0), 2); r.run(ok(0.5f), 400);
    DriveIn b = ok(0.5f); b.brakeReq = true; r.run(b, 1);
    CHECK(r.o.brake && !r.o.run && !r.d.armed, "brake input: brake on, loop off, disarmed");
    r.run(ok(0), 2); CHECK(r.d.armed && !r.o.brake, "released at neutral: armed, brake off (coast mode)");
    r.run(ok(0.5f), 400);
    DriveIn lost = ok(0.5f); lost.valid = false; lost.why = "x"; r.run(lost, 1); CHECK(!r.o.brake && !r.o.run, "coast: loss stops without brake");
  }
  { // enable off stops
    Rig r; r.d.reset("t"); r.run(ok(0), 2); r.run(ok(0.3f), 300);
    DriveIn e = ok(0.3f); e.enable = false; r.run(e, 1); CHECK(!r.o.run && !r.d.armed, "enable off stops");
  }
  { // neutral -> stop, brake modes
    Rig r; r.d.reset("t"); r.d.cfg.brakeMode = 2; r.run(ok(0), 2); r.run(ok(0.3f), 300);
    r.run(ok(0), 600); CHECK(r.o.brake && r.d.ph == DriveCtl::HOLD, "hold: brake held while neutral");
    r.run(ok(0.3f), 1); CHECK(!r.o.brake && r.o.run, "hold released by the stick");
    Rig s; s.d.reset("t"); s.d.cfg.brakeMode = 1; s.d.cfg.brakeHoldMs = 300; s.run(ok(0), 2); s.run(ok(0.3f), 300);
    bool sawBrake = false;
    for (int i = 0; i < 1000 && !sawBrake; i++) { s.run(ok(0), 1); sawBrake = s.o.brake; }   // coasts to still (~2.7 s)
    s.run(ok(0), 100);
    CHECK(sawBrake && s.saw("brake for 300 ms") && !s.o.brake, "stop: brake pulse at standstill, then off");
  }
  { // outside fault (loop fault / stall guard / x)
    Rig r; r.d.reset("t"); r.d.cfg.brakeMode = 0; r.run(ok(0), 2); r.run(ok(0.3f), 300);
    r.d.fault("stall guard", r.ms); r.run(ok(0.3f), 100);
    CHECK(!r.o.run && !r.d.armed, "outside fault disarms; non-neutral stick does not restart");
  }
}

// ------------------------------------------------------------------ Task 74: brake_release, in all three modes
// Each mode's input as the firmware builds it (readPot, readIbus, wdInput use the same functions). pot: brake button
// pin level 1 = open = brake, enable pin 0 = on; ibus: brake channel 6, enable channel 5, on above 1700 us; page: BRAKE
// held in the heartbeat, "enable" = the page holds the drive.
enum { M_POT, M_IBUS, M_PAGE };
static const char *const MODE_NAME[] = {"pot", "ibus", "page"};
static DriveIn modeIn(int m, float cmd, bool brake, bool enable = true) {
  DriveIn in;
  if (m == M_POT) { in.valid = true; in.cmd = cmd; driveInPot(in, true, brake ? 1 : 0, true, enable ? 0 : 1); }
  else if (m == M_IBUS) { in.valid = true; in.cmd = cmd; driveInIbus(in, 6, brake ? 2000 : 1000, 5, enable ? 2000 : 1000, 1700); }
  else in = driveInPage(enable, false, cmd, brake, false);
  return in;
}
// run n steps, tracking the biggest change of the target in one step and whether the brake or the loop were ever on
struct Watch { float maxStep = 0, prev = 0; bool braked = false, ran = false, disarmed = false; };
static void runW(Rig &r, DriveIn in, int n, Watch &w) {
  for (int i = 0; i < n; i++) {
    r.run(in, 1);
    float s = fabsf(r.o.vt - w.prev); if (s > w.maxStep) w.maxStep = s; w.prev = r.o.vt;
    w.braked |= r.o.brake; w.ran |= r.o.run; w.disarmed |= !r.d.armed;
  }
}
static void armAndRun(Rig &r, int m, int release, int brakeMode, float cmd = 0.5f) {
  r.d.reset("power-up"); r.d.cfg.brakeRelease = release; r.d.cfg.brakeMode = brakeMode;
  r.run(modeIn(m, 0, false), 2);
  r.run(modeIn(m, cmd, false), 600);   // 3 s: 0.5 turns/s
}
// ------------------------------------------------------------------ Task 77: the frozen radio
// A radio rig: every 5 ms a frame from the "transmitter" (throttle/steering us, plus a jitter byte) or, with the
// transmitter off, the last frame again byte for byte; then the rule as readIbus applies it; then the drive.
struct RadioRig {
  Rig r; IbusFrozen fz; uint8_t f[IBUS_LEN]; bool txOn = true; uint32_t limit = 1500;
  int thr = 1500, steer = 1500, ch14 = 1500, jit = 0; bool jitter = true;
  bool lastValid = true; char why[48] = "";
  void step() {
    if (txOn) {
      uint16_t v[IBUS_NCH]; for (int i = 0; i < IBUS_NCH; i++) v[i] = 1500;
      int j = jitter ? (jit++ & 1) : 0;            // a hand on the stick: 1 us back and forth
      v[1] = (uint16_t)(thr + (thr != 1500 ? j : 0)); v[0] = (uint16_t)steer; v[13] = (uint16_t)ch14; v[4] = 2000;
      ibusBuild(v, f, false);
    }
    fz.frame(f, r.ms);
    uint16_t t = (uint16_t)(f[4] | (f[5] << 8)), s = (uint16_t)(f[2] | (f[3] << 8));
    float tn = ibusNorm(t, 20), sn = ibusNorm(s, 20);
    bool neutral = tn == 0 && sn == 0, motion = !neutral || fabsf(r.d.vt) > 1e-4f;
    DriveIn in; in.enable = true; in.cmd = ibusMix(tn, sn, 0.5f, false);
    in.valid = !fz.check(r.ms, limit, motion, neutral);
    if (!in.valid) { in.why = "signal lost (frozen)"; }
    lastValid = in.valid;
    r.run(in, 1);
  }
  void run(int steps) { for (int i = 0; i < steps; i++) step(); }
  // steps until the drive disarms (or max)
  int untilDisarm(int max) { for (int i = 0; i < max; i++) { if (!r.d.armed) return i; step(); } return -1; }
};

static void testFrozen() {
  { // the struct alone
    IbusFrozen z; uint8_t a[IBUS_LEN] = {0x20, 0x40}, b[IBUS_LEN] = {0x20, 0x40, 1};
    CHECK(!z.check(0, 1500, true, false), "frozen: no frame yet = nothing");
    z.frame(a, 0); z.frame(a, 1000);
    CHECK(!z.check(1499, 1500, true, false), "frozen: 1499 ms identical, moving = not yet");
    CHECK(z.check(1500, 1500, true, false) && z.latched, "frozen: 1500 ms identical while motion asked = signal lost");
    CHECK(z.check(9000, 1500, false, true), "frozen: latched, same frame, sticks neutral = still lost (no changed frame)");
    z.frame(b, 9000);
    CHECK(z.check(9005, 1500, true, false), "frozen: latched, changed frame, stick off centre = still lost");
    CHECK(!z.check(9010, 1500, false, true) && !z.latched, "frozen: changed frame + neutral = clears");
    IbusFrozen y; y.frame(a, 0);
    CHECK(!y.check(60000, 1500, false, true), "frozen: 60 s identical at neutral, target 0 = nothing");
    CHECK(y.check(60000, 1500, true, true), "frozen: target not yet zero counts as motion asked");
    IbusFrozen x; x.frame(a, 0);
    CHECK(!x.check(60000, 0, true, false), "frozen: limit 0 = rule off");
  }
  { // frozen while driving stops, within the limit + one frame
    RadioRig g; g.r.d.reset("power-up"); g.run(2);
    CHECK(g.r.d.armed, "rig: armed at neutral");
    g.thr = 1800; g.run(400);
    CHECK(g.r.d.armed && g.r.o.run && g.r.o.vt > 0.3f, "rig: driving on a jittering stick, 2 s (vt %.2f)", g.r.o.vt);
    g.txOn = false;
    int n = g.untilDisarm(2000);
    CHECK(n >= 0 && n * 5 >= 1500 && n * 5 <= 1505, "transmitter off while driving: disarmed after %d ms (limit 1500)", n * 5);
    CHECK(!g.lastValid && g.r.saw("signal lost (frozen)"), "stop reason: signal lost (frozen)");
    g.run(400);
    CHECK(!g.r.d.armed && g.r.o.vt == 0, "stays stopped while frozen");
    // transmitter back with the stick still forward: a changed frame alone does not restart
    g.txOn = true; g.run(400);
    CHECK(!g.r.d.armed && !g.lastValid && g.r.o.vt == 0, "transmitter back, stick still forward: nothing moves");
    g.thr = 1500; g.run(2);
    CHECK(g.lastValid && g.r.d.armed, "stick to centre: valid again and re-armed");
    g.thr = 1700; g.run(200);
    CHECK(g.r.o.vt > 0.1f, "then drives again (vt %.2f)", g.r.o.vt);
  }
  { // frozen at neutral does nothing
    RadioRig g; g.r.d.reset("t"); g.run(2); g.txOn = false; g.run(4000);   // 20 s
    CHECK(g.r.d.armed && g.lastValid, "transmitter off with the sticks at neutral: nothing happens in 20 s");
  }
  { // one changed byte resets the timer
    RadioRig g; g.r.d.reset("t"); g.run(2); g.thr = 1800; g.jitter = false; g.run(10);
    bool tripped = false;
    for (int k = 0; k < 8; k++) { g.run(280); tripped |= !g.lastValid; g.ch14 = g.ch14 == 1500 ? 1501 : 1500; }   // a change every 1.4 s
    CHECK(!tripped && g.r.d.armed, "one changed byte (ch14) every 1.4 s: never frozen in 11 s");
    g.run(320); CHECK(!g.lastValid, "no change for 1.6 s: frozen");
  }
  { // limit 0 turns it off
    RadioRig g; g.limit = 0; g.r.d.reset("t"); g.run(2); g.thr = 1800; g.run(200); g.txOn = false; g.run(2000);
    CHECK(g.r.d.armed && g.lastValid && g.r.o.vt > 0.3f, "ibus_frozen_ms 0: transmitter off is not seen (the rule is off)");
  }
  { // the setting
    NodeCfg c; cfgDefaults(c); char why[96];
    CHECK(c.ibus_frozen_ms == 3000, "ibus_frozen_ms default 3000 (%g)", c.ibus_frozen_ms);
    const CfgKey *k = cfgFind("ibus_frozen_ms");
    CHECK(k && k->group == G_IBUS && CFG_GROUPS[k->group].advanced, "ibus_frozen_ms: Advanced, FlySky group");
    c.ibus_frozen_ms = 0; CHECK(cfgCross(c, why, sizeof why), "ibus_frozen_ms 0 accepted (off)");
    c.ibus_frozen_ms = 299; CHECK(!cfgCross(c, why, sizeof why) && strstr(why, "300"), "ibus_frozen_ms 299 refused: %s", why);
    c.ibus_frozen_ms = 300; CHECK(cfgCross(c, why, sizeof why), "ibus_frozen_ms 300 accepted");
    CHECK(!cfgSetStr(c, k, "5001", why, sizeof why), "ibus_frozen_ms 5001 refused: %s", why);
    CHECK(cfgSetStr(c, k, "5000", why, sizeof why) && c.ibus_frozen_ms == 5000, "ibus_frozen_ms 5000 accepted");
  }
}

static void testBrakeRelease() {
  // the mode readers
  { DriveIn i; driveInPot(i, true, 1, true, 0); CHECK(i.brakeReq && i.enable && !i.brakeIn, "pot: button open = a stop that needs neutral (Task 79), enable closed = on"); }
  { DriveIn i; driveInPot(i, false, 1, false, 1); CHECK(!i.brakeIn && i.enable, "pot: no button fitted = no brake; no enable switch = on"); }
  { DriveIn i; driveInIbus(i, 6, 1800, 5, 1600, 1700); CHECK(i.brakeIn && !i.enable && !i.brakeReq, "ibus: brake channel on = brake input; enable below the on level = off"); }
  { DriveIn i; driveInIbus(i, 0, 2000, 0, 0, 1700); CHECK(!i.brakeIn && i.enable, "ibus: channel 0 = no brake, always enabled"); }
  { DriveIn i = driveInPage(true, false, 0.3f, true, false); CHECK(i.valid && i.enable && i.brakeIn && !i.brakeReq && i.cmd == 0.3f, "page: BRAKE held = brake input, page stays in charge"); }
  { DriveIn i = driveInPage(false, false, 0.3f, true, true); CHECK(!i.enable && !i.brakeIn && i.brakeReq && i.cmd == 0, "page: no page drive: the one-shot BRAKE is a stop, the slider is ignored"); }
  { DriveIn i = driveInPage(false, true, 0.3f, false, false); CHECK(i.enable && i.cmd == 0, "page: ramping to zero after a disarm or a lost heartbeat"); }

  for (int m = 0; m < 3; m++) {
    const char *mn = MODE_NAME[m];
    if (m != M_POT) {   // Task 79: the pot brake button always works as neutral (testPotBrake79)
    // ---- resume: brake at speed, hold 2 s, let go
    for (int bm = 0; bm < 3; bm++) {
      Rig r; armAndRun(r, m, 0, bm);
      float w0 = (float)(r.w.v / 328);
      r.run(modeIn(m, 0.5f, true), 1);
      CHECK(r.o.brake && !r.o.run && r.o.vt == 0 && r.d.armed && r.d.ph == DriveCtl::BRAKE_HELD,
            "%s resume brake_mode %d: brake at %.2f turns/s: duty 0 + brake in the same step, still armed", mn, bm, w0);
      CHECK(r.saw("still armed (brake_release resume)"), "%s resume: event says still armed", mn);
      Watch h; runW(r, modeIn(m, 0.5f, true), 400, h);   // 2 s held
      CHECK(!h.ran && !h.disarmed && r.o.brake && fabs(r.w.v) < 1, "%s resume brake_mode %d: 2 s held: brake on throughout (even at rest), loop off, armed (wheel %.3f)", mn, bm, r.w.v / 328);
      Watch g; g.prev = 0; runW(r, modeIn(m, 0.5f, false), 1, g);
      CHECK(r.o.run && !r.o.brake && NEAR(r.o.vt, 0.005, 1e-4), "%s resume brake_mode %d: let go: target starts at 0 + ramp_up x dt (%.4f)", mn, bm, r.o.vt);
      runW(r, modeIn(m, 0.5f, false), 99, g);            // 0.5 s after letting go
      CHECK(NEAR(r.o.vt, 0.5, 1e-3) && g.maxStep <= 0.005f + 1e-5f && !g.braked, "%s resume: back to 0.5 along ramp_up in 0.5 s, no step (biggest %.4f per 5 ms)", mn, g.maxStep);
      CHECK(r.saw("brake input let go after 20"), "%s resume: event names how long it was held", mn);
      r.run(modeIn(m, 0.5f, false), 400); CHECK(NEAR(r.w.v / 328, 0.5, 0.03), "%s resume: wheel back at 0.5 (%.3f)", mn, r.w.v / 328);
    }
    { // resume, let go at a new command: the target ramps to it from 0
      Rig r; armAndRun(r, m, 0, 1);
      r.run(modeIn(m, 0.5f, true), 400);
      r.run(modeIn(m, 0.2f, false), 100); CHECK(NEAR(r.o.vt, 0.2, 1e-3), "%s resume: let go with the throttle at 0.2: goes to 0.2 (%.3f)", mn, r.o.vt);
    }
    { // resume, a short tap at speed, same direction: Task 79: the target starts from the wheel's speed, then ramps
      Rig r; armAndRun(r, m, 0, 1);
      r.run(modeIn(m, 0.5f, true), 4);                   // 20 ms (the simulated brake stops 0.5 turns/s in ~0.1 s)
      float wl = (float)(r.w.v / 328);
      Watch g; runW(r, modeIn(m, 0.5f, false), 1, g);
      CHECK(wl > 0.1f && NEAR(r.o.vt, wl + 0.005f, 0.002) && r.o.run && !r.o.brake,
            "%s resume: 20 ms tap, let go at %.2f turns/s: target starts there (%.3f), not at 0", mn, wl, r.o.vt);
      Watch h; h.prev = r.o.vt; runW(r, modeIn(m, 0.5f, false), 200, h);
      CHECK(h.maxStep <= 0.005f + 1e-5f && !h.braked && NEAR(r.o.vt, 0.5, 1e-3),
            "%s resume: then ramps to 0.5 with no step (biggest %.4f per 5 ms), no brake", mn, h.maxStep);
    }
    { // resume, let go with the wheel still turning against the command: brake until still, then the other way
      Rig r; armAndRun(r, m, 0, 0);
      r.run(modeIn(m, 0.5f, true), 4);                   // 20 ms: still turning
      Watch g; runW(r, modeIn(m, -0.5f, false), 1, g);
      CHECK(r.o.brake && !r.o.run && r.d.ph == DriveCtl::BRAKE_REV && r.saw("against the command"), "%s resume: let go against a turning wheel: brake stays on", mn);
      runW(r, modeIn(m, -0.5f, false), 1200, g);
      CHECK(NEAR(r.o.vt, -0.5, 1e-3) && NEAR(r.w.v / 328, -0.5, 0.03) && r.saw("wheel still after"), "%s resume: then reverses to -0.5 (wheel %.3f)", mn, r.w.v / 328);
    }
    { // resume, brake held while not armed (power-up): brakes, does not arm while held; let go at neutral arms
      Rig r; r.d.reset("power-up"); r.d.cfg.brakeRelease = 0;
      r.run(modeIn(m, 0, true), 50);
      CHECK(!r.d.armed && r.o.brake, "%s resume: brake held before arming: brake on, not armed", mn);
      r.run(modeIn(m, 0.5f, false), 100); CHECK(!r.d.armed && !r.o.run, "%s resume: let go off neutral before ever arming: safe start holds", mn);
      r.run(modeIn(m, 0, false), 2); CHECK(r.d.armed, "%s resume: neutral arms", mn);
    }
    }   // m != M_POT
    // ---- neutral: brake at speed, hold 2 s, let go: stays at 0 until the command has been to neutral. Pot: with
    // brake_release resume too (Task 79).
    for (int rel = (m == M_POT ? 0 : 1); rel < 2; rel++) {
      Rig r; armAndRun(r, m, rel, 1);
      r.run(modeIn(m, 0.5f, true), 1);
      CHECK(r.o.brake && !r.o.run && !r.d.armed && r.saw("STOP (brake input)"), "%s neutral: brake = a stop: duty 0 + brake, disarmed", mn);
      Watch h; runW(r, modeIn(m, 0.5f, true), 400, h);
      CHECK(!h.ran && r.o.brake, "%s neutral: brake on while held (2 s)", mn);
      Watch g; runW(r, modeIn(m, 0.5f, false), 400, g);
      CHECK(!g.ran && r.o.vt == 0 && !r.d.armed && fabs(r.w.v) < 1, "%s neutral: let go at 0.5: nothing moves for 2 s", mn);
      r.run(modeIn(m, 0, false), 2); CHECK(r.d.armed, "%s neutral: command at neutral re-arms", mn);
      r.run(modeIn(m, 0.5f, false), 100); CHECK(NEAR(r.o.vt, 0.5, 1e-3), "%s neutral: then drives at ramp_up (%.3f)", mn, r.o.vt);
    }
    // ---- every other stop still needs neutral with brake_release resume (and with the brake held during it)
    for (int held = 0; held < 2; held++) {
      const char *hn = held ? " (brake held)" : "";
      struct Case { const char *name; int kind; } cases[] = {
        {"signal lost / failsafe", 0}, {"enable off", 1}, {"loop fault", 2}, {"stall guard", 3}, {"x on USB", 4},
        {"setup mode", 5}, {"power-up", 6}, {"dead-man", 7}, {"serial brake on", 8}};
      for (auto &c : cases) {
        if (c.kind == 1 && m == M_PAGE) continue;          // the page has no enable input (its "enable" is the drive being held)
        if (c.kind == 7 && m != M_PAGE) continue;          // the dead-man is the page's
        Rig r; armAndRun(r, m, 0, 1);
        if (held) r.run(modeIn(m, 0.5f, true), 40);
        DriveIn bad = modeIn(m, 0.5f, held != 0);
        switch (c.kind) {
          case 0: bad.valid = false; bad.why = m == M_POT ? "pot: loop fault latched" : "no valid iBUS frame for 200 ms"; r.run(bad, 200); break;
          case 1: bad = modeIn(m, 0.5f, held != 0, false); r.run(bad, 200); break;
          case 2: r.d.fault("loop fault: runaway", r.ms); bad.valid = false; bad.why = "loop fault latched: runaway"; r.run(bad, 200); break;
          case 3: r.d.fault("stall guard", r.ms); break;
          case 4: r.d.fault("x", r.ms); break;
          case 5: if (m == M_PAGE) r.d.fault("setup mode ended", r.ms);   // the page: wdEnd -> wdStopNow
                  else { bad.valid = false; bad.why = "Wi-Fi setup mode on"; r.run(bad, 200); } break;
          case 6: r.d.reset("power-up"); break;
          case 7: if (held) r.d.fault("no heartbeat from the page for 501 ms (BRAKE held)", r.ms);   // wdStopNow
                  else { r.run(driveInPage(false, true, 0.5f, false, false), 400); r.d.reset("page drive"); }   // wdGentle, then wdOff
                  break;
          case 8: bad.brakeReq = true; r.run(bad, 200); break;
        }
        Watch g; runW(r, modeIn(m, 0.5f, false), 400, g);
        CHECK(!g.ran && r.o.vt == 0 && !r.d.armed, "%s resume: after %s%s, throttle at 0.5: nothing moves", mn, c.name, hn);
        r.run(modeIn(m, 0, false), 200); r.run(modeIn(m, 0.5f, false), 100);
        CHECK(r.d.armed && r.o.run, "%s resume: after %s%s, neutral then 0.5: drives again", mn, c.name, hn);
      }
    }
  }
}

// host_tests --brake-table: the simulated wheel (drive control + the sim wheel, the Rig) braked at 0.5 turns/s, held
// 2 s, let go; both brake_release choices. For the report.
static int brakeTable() {
  for (int rel = 0; rel < 2; rel++) {
    Rig r; armAndRun(r, M_PAGE, rel, 1);
    printf("\nbrake_release %s (brake_mode stop, ramp_up 1, speed_max 1, slider 0.5; t = 0 at the press)\n", rel ? "neutral" : "resume");
    printf("| t (s) | input | armed | phase | target (turns/s) | wheel (turns/s) | BRAKE |\n|---|---|---|---|---|---|---|\n");
    int t0 = r.ms;
    auto row = [&](const char *what) {
      printf("| %.2f | %s | %s | %s | %+.3f | %+.3f | %s |\n", (r.ms - t0) / 1000.0, what, r.d.armed ? "yes" : "no", r.d.phName(),
             r.o.vt, r.w.v / 328, r.o.brake ? "on" : "off");
    };
    row("slider 0.5, before");
    const double marks[] = {0.005, 0.1, 0.5, 1.0, 2.0};
    for (double mk : marks) { while (r.ms - t0 < mk * 1000) r.run(modeIn(M_PAGE, 0.5f, true), 1); row("BRAKE held"); }
    const double after[] = {2.005, 2.1, 2.25, 2.5, 2.75, 3.0, 4.0};
    for (double mk : after) { while (r.ms - t0 < mk * 1000) r.run(modeIn(M_PAGE, 0.5f, false), 1); row("let go, slider 0.5"); }
    if (rel) {
      while (r.ms - t0 < 4500) r.run(modeIn(M_PAGE, 0, false), 1); row("slider to 0");
      const double again[] = {4.505, 4.75, 5.0, 6.0};
      for (double mk : again) { while (r.ms - t0 < mk * 1000) r.run(modeIn(M_PAGE, 0.5f, false), 1); row("slider 0.5 again"); }
    }
  }
  return 0;
}

// host_tests --apicfg <file.json>: what /api/cfg serves for a node at its defaults (same table, same fields), for
// tools/mock_node.py, the PC stand-in used to work on the page without a node (Task 59).
static int apicfg(const char *path) {
  FILE *f = fopen(path, "w");
  if (!f) return 2;
  static const char *const TN[] = {"float", "int", "bool", "enum", "str"};
  NodeCfg c; cfgDefaults(c);
  fprintf(f, "{\"keys\":[");
  for (int i = 0; i < CFG_NKEYS; i++) {
    const CfgKey *k = &CFG_KEYS[i];
    char v[80], d[80], r[120];
    cfgGetStr(c, k, v, sizeof v, true); cfgDefaultStr(k, d, sizeof d); cfgRangeStr(k, r, sizeof r);
    fprintf(f, "%s{\"k\":\"%s\",\"t\":\"%s\",\"v\":\"%s\",\"m\":%d,\"nd\":%d", i ? "," : "", k->key, TN[k->type], v, (k->flags & CF_MOTION) ? 1 : 0,
            (k->flags & CF_NODRIVE) ? 1 : 0);
    if (k->type == CT_FLOAT || k->type == CT_INT) fprintf(f, ",\"lo\":%g,\"hi\":%g", k->lo, k->hi);
    if (k->type == CT_ENUM) fprintf(f, ",\"w\":\"%s\"", k->words);
    fprintf(f, ",\"l\":\"%s\",\"u\":\"%s\",\"h\":\"%s\",\"g\":\"%s\",\"d\":\"%s\",\"r\":\"%s\"", k->label, k->unit, k->help,
            CFG_GROUPS[k->group].id, d, r);
    if (k->wordHelp) fprintf(f, ",\"wh\":\"%s\"", k->wordHelp);
    if (k->flags & CF_SECRET) fprintf(f, ",\"s\":1");
    if (k->flags & CF_RIG) fprintf(f, ",\"rig\":1");
    if (k->type == CT_STR) fprintf(f, ",\"minlen\":%g", k->lo);
    fprintf(f, "}");
  }
  fprintf(f, "],\"presets\":[\"C\",\"D48\"],\"groups\":[");
  for (int g = 0; g < G_COUNT; g++)
    fprintf(f, "%s{\"id\":\"%s\",\"t\":\"%s\",\"adv\":%d,\"b\":\"%s\"}", g ? "," : "", CFG_GROUPS[g].id, CFG_GROUPS[g].title,
            CFG_GROUPS[g].advanced ? 1 : 0, CFG_GROUPS[g].blurb);
  fprintf(f, "]}\n");
  fclose(f);
  printf("apicfg: %d keys written to %s\n", CFG_NKEYS, path);
  return 0;
}

// ================================================================== Task 79
// ---- the Wi-Fi name: HoverNode, at most 32 characters, chip id at the end
static void apOf(const char *mach, const char *pos, char *ap, size_t n) {
  NodeCfg x; cfgDefaults(x); snprintf(x.machine, sizeof x.machine, "%s", mach); snprintf(x.position, sizeof x.position, "%s", pos);
  cfgApName(x, "3A7C", ap, n);
}
static void testApName79() {
  char ap[64];
  struct { const char *m, *p, *want; } cases[] = {
    {"", "", "HoverNode-3A7C"},
    {"", "LF", "HoverNode-3A7C"},                                           // a position alone is not used (as before)
    {"tank", "", "HoverNode-tank-3A7C"},
    {"tank", "LF", "HoverNode-tank-LF-3A7C"},
    {"tank", "left front", "HoverNode-tank-left-front-3A7C"},
    {"abcdefghijklmnop", "", "HoverNode-abcdefghijklmnop-3A7C"},            // 16-character machine alone: 31
    {"abcdefghijklmnop", "qrstuvwxyz012345", "HoverNode-abcdefgh-qrstuvwx-3A7C"},   // the longest allowed: 8 + 8
    {"tank", "qrstuvwxyz012345", "HoverNode-tank-qrstuvwxyz01-3A7C"},       // the longer one gives way
    {"abcdefghijklmnop", "LF", "HoverNode-abcdefghijklmn-LF-3A7C"},
    {"yard robot", "left rear wheel", "HoverNode-yard-rob-left-rea-3A7C"},
    {"big machine", "left front", "HoverNode-big-mach-left-fro-3A7C"},
    {"my tank!", "front left", "HoverNode-my-tank-front-le-3A7C"},          // 18 > 16: position cut, machine's end '-' dropped
    {"tank!", "LF", "HoverNode-tank-LF-3A7C"},                              // a '-' at the end is dropped
    {"tank!", "", "HoverNode-tank-3A7C"},                                   // ... with no position too
    {"ab cdefg", "hijklmnopqrstuvw", "HoverNode-ab-cdefg-hijklmno-3A7C"},
    {"abcdefg hijklmno", "pq rstuvw", "HoverNode-abcdefg-pq-rstuv-3A7C"},  // cut at a '-': the '-' is dropped
  };
  for (auto &c : cases) {
    apOf(c.m, c.p, ap, sizeof ap);
    CHECK(!strcmp(ap, c.want), "AP name for machine '%s' position '%s': %s (want %s)", c.m, c.p, ap, c.want);
    CHECK(strlen(ap) <= 32, "AP name %s within 32 (%d)", ap, (int)strlen(ap));
  }
  // every length 0..16 of each, with spaces and other characters: never over 32, chip id last, prefix first,
  // no '--' made by the cut at the end of a part, nothing but letters, digits and '-'
  const char *fill = "a b!c-defghijklmnopqrstuvwxyz";
  int over = 0, bad = 0, total = 0;
  for (int lm = 0; lm <= 16; lm++)
    for (int lp = 0; lp <= 16; lp++) {
      char m[17], p[17];
      snprintf(m, sizeof m, "%.*s", lm, fill); snprintf(p, sizeof p, "%.*s", lp, fill + 4);   // both start on a letter
      apOf(m, p, ap, sizeof ap); total++;
      size_t L = strlen(ap);
      if (L > 32) over++;
      bool ok = !strncmp(ap, "HoverNode-", 10) && L >= 14 && !strcmp(ap + L - 5, "-3A7C") && !strstr(ap + 9, "--");
      for (size_t i = 0; i < L; i++) { char ch = ap[i]; if (!((ch >= 'a' && ch <= 'z') || (ch >= 'A' && ch <= 'Z') || (ch >= '0' && ch <= '9') || ch == '-')) ok = false; }
      if (!ok) bad++;
    }
  CHECK(over == 0 && bad == 0 && total == 289, "AP names, all 289 length pairs: %d over 32, %d malformed", over, bad);
  // a 4-character chip id is what the firmware passes; the buffer it uses is 40
  char small[40]; apOf("abcdefghijklmnop", "qrstuvwxyz012345", small, sizeof small);
  CHECK(strlen(small) == 32, "longest name is exactly 32 (%s)", small);
}
// host_tests --names: the name in each case, for the report
static int namesTable() {
  const char *rows[][2] = {{"", ""}, {"", "LF"}, {"tank", ""}, {"tank", "LF"}, {"tank", "left front"},
                           {"abcdefghijklmnop", ""}, {"abcdefghijklmnop", "qrstuvwxyz012345"}, {"tank", "qrstuvwxyz012345"},
                           {"yard robot", "left rear wheel"}, {"big machine", "left front"}};
  printf("| machine | position | network name | length |\n|---|---|---|---|\n");
  for (auto &r : rows) { char ap[64]; apOf(r[0], r[1], ap, sizeof ap); printf("| %s | %s | `%s` | %d |\n", *r[0] ? r[0] : "(empty)", *r[1] ? r[1] : "(empty)", ap, (int)strlen(ap)); }
  return 0;
}

// ---- the lost-link mark
// A rig like RadioRig: every 5 ms one frame through the real parser, then the order readIbus uses (bad run, the
// lost-link mark, the failsafe values), then the drive. txLost: the receiver sends its failsafe frame with the mark.
struct FlagRig {
  Rig r; IbusParser p; uint32_t us = 0; bool rule = true, txLost = false; int thr = 1500; uint16_t mark = 0x2000;
  int lostThr = 1000; bool lostCarriesFs = false; const char *why = ""; bool lastValid = true;
  void step() {
    uint16_t v[IBUS_NCH]; for (int i = 0; i < IBUS_NCH; i++) v[i] = 1500;
    v[4] = 2000;                                        // enable on
    v[1] = (uint16_t)thr;
    if (txLost) { v[1] = (uint16_t)((lostCarriesFs ? lostThr : thr) | mark); }
    uint8_t f[IBUS_LEN]; ibusBuild(v, f, false);
    for (int i = 0; i < IBUS_LEN; i++) { p.feed(f[i], us); us += 87; }
    us += 5000 - 87 * IBUS_LEN;
    int used[2] = {2, 1};
    DriveIn in; in.enable = p.chan(5) > 1700;
    float tn = ibusNorm(p.chan(2), 20);
    in.cmd = tn; in.valid = false;
    if (ibusFlagLost(p, rule)) why = "signal lost (flagged)";
    else if (ibusFailsafe(p, used, 2, 950, 2050)) why = "iBUS failsafe values";
    else { in.valid = true; why = ""; }
    in.why = why; lastValid = in.valid;
    r.run(in, 1);
  }
  void run(int n) { for (int i = 0; i < n; i++) step(); }
};
static void testFlag79() {
  { // the parser
    IbusParser p; uint16_t v[IBUS_NCH]; uint8_t f[IBUS_LEN]; uint32_t t = 0; int last = 0;
    for (int i = 0; i < IBUS_NCH; i++) v[i] = 1500;
    ibusBuild(v, f, false); feedFrame(p, f, t, last);
    CHECK(last == 1 && p.flagCh == 0 && p.flaggedFrames == 0 && !ibusFlagLost(p, true), "flag: a plain frame is not flagged");
    v[1] = 0x23E8; ibusBuild(v, f, false); t += 7000; last = 0; feedFrame(p, f, t, last);
    CHECK(last == 1 && p.chan(2) == 1000 && p.flagCh == 2 && p.flagWord == 0x23E8 && p.flaggedFrames == 1,
          "flag: IBusBM issue 24's 0x23E8: value 1000 kept (12-bit mask), flagged on ch2 (ch %d word 0x%04X)", p.flagCh, p.flagWord);
    CHECK(ibusFlagLost(p, true) && !ibusFlagLost(p, false), "flag: rule on = lost; rule off = not");
    const uint16_t bits[4] = {0x1000, 0x2000, 0x4000, 0x8000};
    for (int b = 0; b < 4; b++)
      for (int c = 0; c < IBUS_NCH; c++) {
        for (int i = 0; i < IBUS_NCH; i++) v[i] = 1500;
        v[c] = (uint16_t)(1500 | bits[b]); ibusBuild(v, f, false); t += 7000; last = 0; feedFrame(p, f, t, last);
        CHECK(last == 1 && p.flagCh == c + 1 && p.chan(c + 1) == 1500, "flag: bit 0x%04X on ch%d: flagged (got ch%d), value 1500 (%u)", bits[b], c + 1, p.flagCh, p.chan(c + 1));
      }
    for (int i = 0; i < IBUS_NCH; i++) v[i] = 1500;
    v[13] = 0x9000 | 1500; v[6] = 0x1000 | 1500; ibusBuild(v, f, false); t += 7000; feedFrame(p, f, t, last);
    CHECK(p.flagCh == 7 && p.flagWord == (0x1000 | 1500), "flag: two flagged words: the first channel is named (ch%d)", p.flagCh);
    for (int i = 0; i < IBUS_NCH; i++) v[i] = 1500;
    ibusBuild(v, f, false); t += 7000; feedFrame(p, f, t, last);
    CHECK(p.flagCh == 0 && p.flagWord == 0 && p.lastFlagCh == 7 && !ibusFlagLost(p, true), "flag: a plain frame clears it; the last one seen is kept");
    uint32_t n0 = p.flaggedFrames;
    v[1] = 0x23E8; ibusBuild(v, f, true); t += 7000; last = 0; feedFrame(p, f, t, last);
    CHECK(last == -1 && p.flagCh == 0 && p.flaggedFrames == n0, "flag: a flagged frame with a bad checksum is not read (no flag, counted bad)");
    v[1] = 0x0FFF; ibusBuild(v, f, false); t += 7000; feedFrame(p, f, t, last);
    CHECK(p.flagCh == 0 && p.chan(2) == 0x0FFF, "flag: all 12 value bits set is not a flag");
    p.reset(); CHECK(p.flagCh == 0, "flag: parser reset clears it");
  }
  { // a flagged frame with GOOD values while driving stops at once; frames come back: safe start
    FlagRig g; g.r.d.reset("power-up"); g.run(2);
    CHECK(g.r.d.armed, "flag rig: armed at neutral");
    g.thr = 1800; g.run(400);
    CHECK(g.r.o.run && g.r.o.vt > 0.3f, "flag rig: driving (vt %.2f)", g.r.o.vt);
    g.txLost = true; g.run(1);                          // throttle word 1800 | 0x2000: value still 1800, in range
    CHECK(g.p.chan(2) == 1800 && !g.lastValid && !g.r.d.armed && !g.r.o.run && g.r.o.vt == 0 && g.r.saw("STOP (signal lost (flagged))"),
          "flagged frame with good values (1800 us): stop in the same 5 ms step, reason signal lost (flagged)");
    bool braked = false; for (int i = 0; i < 100; i++) { g.run(1); braked |= g.r.o.brake; }
    CHECK(braked && !g.r.d.armed, "flagged: brake per brake_mode (stop), disarmed");
    g.txLost = false; g.run(400);
    CHECK(g.lastValid && !g.r.d.armed && !g.r.o.run, "flag gone, stick still forward: valid, but nothing moves (safe start)");
    g.thr = 1500; g.run(2); CHECK(g.r.d.armed, "stick to centre: re-armed");
    g.thr = 1800; g.run(200); CHECK(g.r.o.vt > 0.3f, "then drives again (vt %.2f)", g.r.o.vt);
  }
  { // the failsafe value with the mark: the stop names the mark, not the failsafe values
    FlagRig g; g.r.d.reset("t"); g.run(2); g.thr = 1800; g.run(200);
    g.txLost = true; g.lostCarriesFs = true; g.lostThr = 900; g.run(1);
    CHECK(!g.lastValid && !strcmp(g.why, "signal lost (flagged)") && g.r.saw("STOP (signal lost (flagged))"), "mark + failsafe value 900: named signal lost (flagged) (%s)", g.why);
    g.rule = false; g.run(1);
    CHECK(!g.lastValid && !strcmp(g.why, "iBUS failsafe values"), "rule off, 900 us: still stopped by the failsafe values check");
  }
  { // rule off: a flagged frame with good values drives on
    FlagRig g; g.rule = false; g.r.d.reset("t"); g.run(2); g.thr = 1800; g.run(400);
    g.txLost = true; g.run(400);
    CHECK(g.lastValid && g.r.d.armed && g.r.o.vt > 0.3f, "ibus_flag_lost false: flagged frames with good values drive on (rule off)");
  }
  { // at neutral the mark also stops arming
    FlagRig g; g.r.d.reset("power-up"); g.txLost = true; g.run(100);
    CHECK(!g.r.d.armed && !g.lastValid, "flagged frames at neutral from power-up: never arms");
  }
  { // the setting
    NodeCfg c; cfgDefaults(c); char why[96], out[16];
    const CfgKey *k = cfgFind("ibus_flag_lost");
    CHECK(k && c.ibus_flag_lost == 1, "ibus_flag_lost: default on");
    CHECK(k && k->type == CT_BOOL && k->group == G_IBUS && CFG_GROUPS[k->group].advanced && (k->flags & CF_MOTION), "ibus_flag_lost: bool, Advanced, FlySky group, motion");
    CHECK(k && cfgSetStr(c, k, "false", why, sizeof why) && c.ibus_flag_lost == 0, "ibus_flag_lost false");
    if (k) { cfgGetStr(c, k, out, sizeof out, true); CHECK(!strcmp(out, "false"), "get ibus_flag_lost = %s", out); }
    CHECK(k && !cfgSetStr(c, k, "maybe", why, sizeof why) && c.ibus_flag_lost == 0, "ibus_flag_lost maybe refused");
    CHECK(k && cfgSetStr(c, k, "true", why, sizeof why) && c.ibus_flag_lost == 1, "ibus_flag_lost true");
    CHECK(strstr(k->help, "15 to 18") != nullptr, "ibus_flag_lost help warns about channels 15 to 18");
  }
}

// ---- resume from the wheel's measured speed (brake_release resume)
// tauBrake 0.28 s: about the real wheel (Task 77 step 5: 1.0 turns/s to still in 0.84 s, braking). The stock
// simulated wheel brakes with 0.05 s and is still within 0.2 s, so a tap shows nothing there.
static void tapRig(Rig &r, int m, float cmd, float tauBrake) {
  r.w.tauBrake = tauBrake;
  r.d.reset("power-up"); r.d.cfg.brakeRelease = 0; r.d.cfg.brakeMode = 1;
  r.run(modeIn(m, 0, false), 2);
  r.run(modeIn(m, cmd, false), 600);
}
static void testResume79() {
  for (int m = M_IBUS; m <= M_PAGE; m++) {
    const char *mn = MODE_NAME[m];
    { // a 0.2 s tap at 0.5 turns/s, same command after
      Rig r; tapRig(r, m, 0.5f, 0.28f);
      r.run(modeIn(m, 0.5f, true), 40);
      float wl = (float)(r.w.v / 328);
      r.run(modeIn(m, 0.5f, false), 1);
      CHECK(wl > 0.15f && wl < 0.4f && NEAR(r.o.vt, wl + 0.005f, 0.003) && r.o.run && !r.o.brake && r.d.armed,
            "%s: 0.2 s tap at 0.5, let go at %.3f turns/s: target starts at the wheel's speed (%.3f)", mn, wl, r.o.vt);
      CHECK(r.saw("resuming to the command at ramp_up from +0."), "%s: event names the start speed", mn);
      double minW = 9; Watch h; h.prev = r.o.vt;
      for (int i = 0; i < 400; i++) { runW(r, modeIn(m, 0.5f, false), 1, h); if (r.w.v / 328 < minW) minW = r.w.v / 328; }
      CHECK(h.maxStep <= 0.005f + 1e-5f && !h.braked && minW > wl - 0.03 && NEAR(r.o.vt, 0.5, 1e-3),
            "%s: then up the ramp, no step, the wheel never falls below %.3f - 0.03 (min %.3f)", mn, wl, minW);
    }
    { // never above the command: let go with the throttle lower than the wheel's speed
      Rig r; tapRig(r, m, 0.5f, 0.28f);
      r.run(modeIn(m, 0.5f, true), 20);                // 0.1 s: wheel about 0.35
      float wl = (float)(r.w.v / 328);
      Watch h; runW(r, modeIn(m, 0.2f, false), 1, h);
      CHECK(wl > 0.25f && r.o.vt <= 0.2f + 1e-6f && NEAR(r.o.vt, 0.2, 1e-3), "%s: let go at %.2f turns/s with the command at 0.2: target 0.2 (%.3f), not above", mn, wl, r.o.vt);
      runW(r, modeIn(m, 0.2f, false), 200, h);
      CHECK(r.o.vt <= 0.2f + 1e-6f, "%s: and stays at most 0.2", mn);
    }
    { // the speed range: the command is the scaled one
      Rig r; tapRig(r, m, 0.5f, 0.28f);
      r.run(modeIn(m, 0.5f, true), 20);
      DriveIn in = modeIn(m, 0.5f, false); in.range = 0.33f; r.run(in, 1);
      CHECK(r.o.vt <= 0.5f * 0.33f + 1e-6f, "%s: with range low the start is at most 0.5 x 0.33 (%.3f)", mn, r.o.vt);
    }
    { // backwards: the same, with negative speeds
      Rig r; tapRig(r, m, -0.5f, 0.28f);
      r.run(modeIn(m, -0.5f, true), 40);
      float wl = (float)(r.w.v / 328);
      r.run(modeIn(m, -0.5f, false), 1);
      CHECK(wl < -0.15f && NEAR(r.o.vt, wl - 0.005f, 0.003), "%s: backwards tap, let go at %.3f: target starts there (%.3f)", mn, wl, r.o.vt);
    }
    { // a long hold: the wheel is still, so from 0 as before
      Rig r; tapRig(r, m, 0.5f, 0.28f);
      r.run(modeIn(m, 0.5f, true), 400);
      r.run(modeIn(m, 0.5f, false), 1);
      CHECK(NEAR(r.o.vt, 0.005, 1e-4), "%s: 2 s hold, wheel still: target from 0 (%.4f)", mn, r.o.vt);
    }
    { // wheel reversed: the command asks the other way: brake until still, then from 0 the other way
      Rig r; tapRig(r, m, 0.5f, 0.28f);
      r.run(modeIn(m, 0.5f, true), 40);
      float wl = (float)(r.w.v / 328);
      Watch g; runW(r, modeIn(m, -0.5f, false), 1, g);
      CHECK(wl > 0.15f && r.o.brake && !r.o.run && r.o.vt == 0 && r.d.ph == DriveCtl::BRAKE_REV, "%s: let go at %.2f with the command reversed: brake, target 0 (no start from the wheel's speed)", mn, wl);
      bool startedFromWheel = false; float firstVt = 0;
      for (int i = 0; i < 1200; i++) { r.run(modeIn(m, -0.5f, false), 1); if (r.o.run && firstVt == 0) { firstVt = r.o.vt; if (firstVt < -0.01f) startedFromWheel = true; } }
      CHECK(!startedFromWheel && NEAR(firstVt, -0.005, 1e-4) && NEAR(r.o.vt, -0.5, 1e-3), "%s: then from 0 the other way (first %.4f), to -0.5", mn, firstVt);
    }
    { // let go at neutral with the wheel turning: target 0, nothing pushes it
      Rig r; tapRig(r, m, 0.5f, 0.28f);
      r.run(modeIn(m, 0.5f, true), 20);
      Watch g; runW(r, modeIn(m, 0, false), 200, g);
      CHECK(g.maxStep == 0 && r.o.vt == 0, "%s: let go at neutral while turning: the target stays 0", mn);
    }
    { // a wheel just under the still line (0.04 turns/s) the same way: from 0
      Rig r; tapRig(r, m, 0.5f, 0.28f);
      r.run(modeIn(m, 0.5f, true), 40);
      r.w.v = 0.04 * 328;
      r.run(modeIn(m, 0.5f, false), 1);
      CHECK(NEAR(r.o.vt, 0.005, 1e-4), "%s: wheel at 0.04 turns/s (below the still line): from 0 (%.4f)", mn, r.o.vt);
    }
  }
}

// ---- pot mode: the brake button keeps the neutral rule whatever brake_release says
static void testPotBrake79() {
  for (int rel = 0; rel < 2; rel++) {
    const char *rn = rel ? "neutral" : "resume";
    { // pressed at speed, held 1 s, let go with the knob still at 0.5: nothing moves until the knob is at 0
      Rig r; armAndRun(r, M_POT, rel, 1);
      r.run(modeIn(M_POT, 0.5f, true), 1);
      CHECK(r.o.brake && !r.o.run && !r.d.armed && r.saw("STOP (brake input)"), "pot brake_release %s: button = a stop: duty 0 + brake, disarmed", rn);
      r.run(modeIn(M_POT, 0.5f, true), 200);
      Watch g; runW(r, modeIn(M_POT, 0.5f, false), 600, g);
      CHECK(!g.ran && r.o.vt == 0 && !r.d.armed, "pot brake_release %s: let go, knob still at 0.5: nothing moves for 3 s", rn);
      r.run(modeIn(M_POT, 0, false), 200); r.run(modeIn(M_POT, 0.5f, false), 100);
      CHECK(r.d.armed && r.o.run, "pot brake_release %s: knob to 0 then 0.5: drives", rn);
    }
    { // a loose wire: the button reads pressed / released every 50 ms for 3 s with the knob at 0.5
      Rig r; armAndRun(r, M_POT, rel, 1);
      Watch g; int runsAfter = 0;
      for (int k = 0; k < 60; k++) {
        bool pressed = (k & 1) == 0;
        for (int i = 0; i < 10; i++) { runW(r, modeIn(M_POT, 0.5f, pressed), 1, g); if (r.o.run && k > 0) runsAfter++; }
      }
      CHECK(runsAfter == 0 && !r.d.armed, "pot brake_release %s: loose wire flicker 3 s: never drives again (%d steps with the loop on)", rn, runsAfter);
    }
    { // a short tap at speed, knob kept at 0.5: still a stop (no resume)
      Rig r; armAndRun(r, M_POT, rel, 1);
      r.run(modeIn(M_POT, 0.5f, true), 4);
      Watch g; runW(r, modeIn(M_POT, 0.5f, false), 400, g);
      CHECK(!g.ran && !r.d.armed, "pot brake_release %s: 20 ms tap: stays stopped", rn);
    }
  }
  // the other modes keep resume (one check each; testBrakeRelease and testResume79 have the rest)
  for (int m = M_IBUS; m <= M_PAGE; m++) {
    Rig r; armAndRun(r, m, 0, 1);
    r.run(modeIn(m, 0.5f, true), 40); r.run(modeIn(m, 0.5f, false), 1);
    CHECK(r.d.armed && r.o.run, "%s with resume still resumes (pot only is changed)", MODE_NAME[m]);
  }
}


// ================================================================== Task 82 (v2.8)
// ---- change 1: the USB watchdog is fed by k and the motion commands only
// A stand-in for the firmware's serial side: handleLine's order for the lines used here (x / empty stops, the feed
// rule from src/nodeiface.h, v starts the speed loop), loop()'s watchdog check every 1 ms, and a wheel on the
// simulated wheel at the loop's duty. Returns the ms the watchdog stopped the wheel, or 0.
struct SerialNode {
  CmdWatchdog wd; SimWheel w; bool loopOn = false; uint32_t ms = 0, stoppedAt = 0; float vt = 0;
  StopLog stops;
  void line(const char *s) {
    if (!*s || !strcmp(s, "x")) { if (loopOn) stops.note(stopCodeFor("x")); loopOn = false; stops.update(false); return; }
    if (lineFeedsWatchdog(s)) wd.feed(ms);
    if (!strncmp(s, "v ", 2)) { vt = (float)atof(s + 2); loopOn = true; stops.update(true); }
  }
  void tick() {
    if (wd.trips(ms, loopOn)) { stops.note(stopCodeFor("watchdog")); loopOn = false; stoppedAt = ms; }
    stops.update(loopOn);
    float duty = loopOn && vt != 0 ? (vt > 0 ? 1 : -1) * (0.95f + fabsf(vt) * 328 / 36) : 0;
    w.step(duty, false, 0.001f);
    ms++;
  }
};
static void testWatchdog82() {
  { // the feed list, word by word
    const char *feeds[] = {"k", "v 0.5", "v -0.25", "v 0", "p 5", "p5", "p 0", "pos 100", "wig 50 1000", "rev 8", "stopcmp 8",
                           "brakerev 8 200", "brakep 2"};
    const char *not_[] = {"s", "r", "input", "id", "cfg get name", "cfg set name a", "cfg show", "cap 13", "kp 2.6", "brake on",
                          "brake off", "z", "identify", "status", "panic", "position", "vstat", "wifi", "sim on", "inject off",
                          "looptime", "e", "t", "meas", "clear", "dir f", "k2", "vv 1", "pp 5", "x"};
    for (auto f : feeds) CHECK(lineFeedsWatchdog(f), "'%s' feeds the watchdog", f);
    for (auto n : not_) CHECK(!lineFeedsWatchdog(n), "'%s' does not feed the watchdog", n);
  }
  { // a wheel on v, status polled 10 times a second (s and input), no further v or k: stops at 1 s
    SerialNode n; n.wd.feed(0);
    for (int i = 0; i < 500; i++) n.tick();          // 0.5 s idle first: the start must not trip at once
    n.line("v 0.5");
    uint32_t t0 = n.ms; double wheelBefore = 0;
    for (int i = 0; i < 3000 && !n.stoppedAt; i++) {
      if ((n.ms - t0) % 100 == 50) n.line(((n.ms - t0) / 100) % 2 ? "input" : "s");
      if (n.ms - t0 == 990) wheelBefore = n.w.v / 328;
      n.tick();
    }
    uint32_t after = n.stoppedAt - t0;
    CHECK(n.stoppedAt && after > 1000 && after <= 1001, "v 0.5 with s / input polled 10 times a second: watchdog at %lu ms after the v (1001 expected)", (unsigned long)after);
    CHECK(wheelBefore > 0.4, "the wheel was running before the stop (%.3f turns/s)", wheelBefore);
    CHECK(n.stops.count == 1 && n.stops.last == STOP_WATCHDOG, "stop code %d (watchdog = 2), stops %lu", n.stops.last, (unsigned long)n.stops.count);
    for (int i = 0; i < 1500; i++) n.tick();
    CHECK(!n.loopOn && fabs(n.w.v / 328) < 0.5 * 0.45, "after the stop: duty 0, the wheel coasts down (no brake; %.3f turns/s 1.5 s later, tau 1.5 s)", n.w.v / 328);
  }
  { // the same with k every 500 ms: keeps running for 10 s
    SerialNode n; n.line("v 0.5");
    for (int i = 0; i < 10000; i++) {
      if (n.ms % 100 == 50) n.line("input");
      if (n.ms % 500 == 499) n.line("k");
      n.tick();
    }
    CHECK(n.loopOn && !n.stoppedAt && fabs(n.w.v / 328 - 0.5) < 0.02, "v 0.5, input 10/s and k every 500 ms: still running at 10 s (%.3f turns/s)", n.w.v / 328);
  }
  { // a fresh v every 200 ms keeps it too; k every 1.1 s does not
    SerialNode a; a.line("v 0.3");
    for (int i = 0; i < 5000; i++) { if (a.ms % 200 == 199) a.line("v 0.3"); a.tick(); }
    CHECK(a.loopOn && !a.stoppedAt, "v every 200 ms: running at 5 s");
    SerialNode b; b.line("v 0.3");
    for (int i = 0; i < 5000 && !b.stoppedAt; i++) { if (b.ms % 1100 == 1099) b.line("k"); b.tick(); }
    CHECK(b.stoppedAt == 1001, "k only every 1.1 s: stopped at %lu ms", (unsigned long)b.stoppedAt);
  }
  { // the boundary: a gap of exactly 1000 ms does not trip, 1001 does (the firmware's now - fed > 1000)
    CmdWatchdog w; w.feed(5000);
    CHECK(!w.trips(6000, true) && w.trips(6001, true) && !w.trips(9000, false), "watchdog: > 1000 ms trips, only while moving");
  }
}

// ---- change 3: fault and stop codes from the texts the firmware prints
static void testCodes82() {
  struct { const char *t; int c; } F[] = {
      {"", FLT_NONE}, {"count lost (software - hardware = 12 counts)", FLT_COUNT_LOST},
      {"quadrature error burst (3 skips in 100 ms)", FLT_QUAD_BURST}, {"runaway (speed 900 counts/s, limit 492)", FLT_RUNAWAY},
      {"wrong direction (speed -300 counts/s against target 164): DIR not obeyed?", FLT_WRONG_DIR},
      {"stalled at cap", FLT_STALL_CAP}, {"something new", FLT_OTHER}};
  for (auto &f : F) CHECK(faultCodeFor(f.t) == f.c, "fault code for '%s': %d (want %d)", f.t, faultCodeFor(f.t), f.c);
  CHECK(nodeFaultCode(true, "runaway (x)") == FLT_OUTPUT && nodeFaultCode(false, "runaway (x)") == FLT_RUNAWAY &&
        nodeFaultCode(false, "") == FLT_NONE, "an output fault shows before a loop fault; none = 0");
  struct { const char *t; int c; } S[] = {
      {"x", STOP_X}, {"watchdog", STOP_WATCHDOG}, {"loop stopped by a command", STOP_COMMAND},
      {"rev stopped by a command", STOP_COMMAND}, {"stopped by a command", STOP_COMMAND}, {"brake on", STOP_BRAKE_CMD},
      {"brake off", STOP_BRAKE_CMD}, {"brake", STOP_BRAKE_CMD}, {"stall guard", STOP_STALL_GUARD},
      {"runaway (speed 900 counts/s, limit 492)", STOP_LOOP_FAULT}, {"stalled at cap", STOP_LOOP_FAULT},
      {"loop fault latched: stalled at cap", STOP_LOOP_FAULT}, {"PWM output not ok", STOP_OUTPUT},
      {"speed loop could not start", STOP_OUTPUT}, {"no iBUS frame yet", STOP_INPUT_LOST},
      {"no valid iBUS frame for 212 ms", STOP_INPUT_LOST}, {"5 bad iBUS checksums in a row", STOP_INPUT_LOST},
      {"signal lost (flagged)", STOP_INPUT_LOST}, {"signal lost (frozen)", STOP_INPUT_LOST},
      {"iBUS failsafe values (ch2 = 900 us)", STOP_INPUT_LOST}, {"enable off", STOP_ENABLE_OFF},
      {"brake input", STOP_BRAKE_INPUT}, {"BRAKE on the page", STOP_BRAKE_INPUT}, {"settings changed", STOP_SETTINGS},
      {"mode changed", STOP_SETTINGS}, {"Wi-Fi setup mode on", STOP_SETUP_MODE},
      {"setup mode ended (no activity)", STOP_SETUP_MODE}, {"STOP on the page", STOP_PAGE_STOP},
      {"a second page armed the drive: both disarmed", STOP_PAGE_STOP}, {"ARM switched off on the page", STOP_PAGE_DISARM},
      {"ARM switched off on the page (BRAKE held)", STOP_PAGE_DISARM},
      {"no heartbeat from the page for 512 ms", STOP_PAGE_HEARTBEAT},
      {"no heartbeat from the page for 600 ms (BRAKE held)", STOP_PAGE_HEARTBEAT}, {"power-up", STOP_OTHER}, {"", STOP_OTHER}};
  for (auto &s : S) CHECK(stopCodeFor(s.t) == s.c, "stop code for '%s': %d (want %d)", s.t, stopCodeFor(s.t), s.c);
  // the codes are distinct (a typo in the enum would merge two)
  int codes[] = {STOP_NONE, STOP_X, STOP_WATCHDOG, STOP_COMMAND, STOP_BRAKE_CMD, STOP_STALL_GUARD, STOP_LOOP_FAULT, STOP_OUTPUT,
                 STOP_ENDED, STOP_INPUT_LOST, STOP_ENABLE_OFF, STOP_BRAKE_INPUT, STOP_SETTINGS, STOP_SETUP_MODE, STOP_PAGE_STOP,
                 STOP_PAGE_DISARM, STOP_PAGE_HEARTBEAT, STOP_OTHER};
  int n = sizeof codes / sizeof codes[0], dup = 0;
  for (int i = 0; i < n; i++) for (int j = i + 1; j < n; j++) if (codes[i] == codes[j]) dup++;
  CHECK(dup == 0 && STOP_X == 1 && STOP_PAGE_HEARTBEAT == 17 && STOP_OTHER == 99 && FLT_OUTPUT == 6, "the code numbers are distinct and as documented");
}
static void testStopLog82() {
  { StopLog l; CHECK(l.last == STOP_NONE && l.count == 0, "no stop since boot: stop=0 stops=0"); }
  { // the first reason in an episode wins (a fault, then the input's own stop)
    StopLog l; l.update(true); l.note(STOP_LOOP_FAULT); l.note(STOP_INPUT_LOST); l.update(false);
    CHECK(l.last == STOP_LOOP_FAULT && l.count == 1, "first reason wins: %d", l.last);
  }
  { // no reason noted: it ended by itself (p 0, a test done)
    StopLog l; l.update(true); l.update(false);
    CHECK(l.last == STOP_ENDED && l.count == 1, "ended by itself: %d", l.last);
  }
  { // a reason noted while nothing ran is not a stop and does not carry into the next episode
    StopLog l; l.note(STOP_BRAKE_CMD); l.update(true); l.update(false);
    CHECK(l.last == STOP_ENDED && l.count == 1, "an idle brake command is not counted (%d)", l.last);
  }
  { // x and a new v in one burst: two episodes when the log is updated after each line (as readSerial does)
    StopLog l; l.update(true); l.note(STOP_X); l.update(false); l.update(true); l.note(STOP_WATCHDOG); l.update(false);
    CHECK(l.count == 2 && l.last == STOP_WATCHDOG, "two episodes counted (%lu), the second's reason (%d)", (unsigned long)l.count, l.last);
  }
}

// ---- change 2: id
static void testId82() {
  uint8_t mac[6] = {0x02, 0x00, 0x00, 0x00, 0x00, 0x01};   // a placeholder address
  char b[200];
  formatIdLine(b, sizeof b, mac, "v2.11-t89", "node", "", "", false, false, "serial", false);
  CHECK(!strcmp(b, "# id chip=02:00:00:00:00:01 fw=v2.11-t89 iface=5 name=\"node\" machine=\"\" position=\"\" side=left fwd_dir=F mode=serial unlock=0"),
        "id line at defaults: %s", b);
  printf("example (host build): %s\n", b);
  char nm[25], mc[17], ps[17];
  memset(nm, 'n', 24); nm[24] = 0; memset(mc, 'm', 16); mc[16] = 0; strcpy(ps, "left front wheel");
  int len = formatIdLine(b, sizeof b, mac, "v2.11-t89", nm, mc, ps, true, true, "ibus", true);
  CHECK(len > 0 && len < (int)sizeof b && strstr(b, "position=\"left front wheel\" side=right fwd_dir=R mode=ibus unlock=1"),
        "longest names fit (%d characters), spaces kept inside the quotes", len);
  printf("example (host build): %s\n", b);
  CHECK(!strstr(b, "pass") && !strstr(b, "wifi"), "no password field in the id line");
}

// ---- change 4: the two classes of settings
static void testCfgClass82() {
  const char *noDrive[] = {"name", "machine", "position", "gainset", "wifi_pass", "wifi_idle_s", "ibus_line_ms"};
  int n = 0, motionND = 0;
  for (int i = 0; i < CFG_NKEYS; i++) {
    const CfgKey *k = &CFG_KEYS[i];
    if (!cfgResetsDrive(k)) n++;
    if (!cfgResetsDrive(k) && (k->flags & CF_MOTION)) motionND++;
  }
  CHECK(n == 7, "%d settings in the no-effect class (7 expected: Task 89 adds ibus_line_ms)", n);
  CHECK(motionND == 0, "no motion setting is in the no-effect class (%d)", motionND);
  for (auto k : noDrive) { const CfgKey *c = cfgFind(k); CHECK(c && !cfgResetsDrive(c), "%s: no effect on the drive", k); }
  const char *drive[] = {"side", "fwd_dir", "mode", "speed_max", "ramp_up_s", "brake_mode", "cap", "kp", "cpr", "ibus_thr", "ibus_flag_lost",
                         "pot_min", "bare_test_board"};
  for (auto k : drive) { const CfgKey *c = cfgFind(k); CHECK(c && cfgResetsDrive(c), "%s: in the drive class", k); }
}
// ---- change 4: radio mode on the simulated wheel, one setting from each class while driving
// The firmware's cfg set: a motion setting is refused unless stopped (v2Stopped: no loop, wheel under 0.5 counts/s);
// an accepted one in the drive class calls drive.reset("settings changed"); one with no effect leaves the drive alone.
static const char *cfgSetOnRig(Rig &r, const char *key) {
  const CfgKey *k = cfgFind(key);
  bool stopped = !r.o.run && fabs(r.w.v) < 0.5;
  if ((k->flags & CF_MOTION) && !stopped) return "refused";
  if (cfgResetsDrive(k)) { r.d.reset("settings changed"); return "applied, safe start"; }
  return "applied, drive untouched";
}
static void testRadioCfgSet82() {
  Rig r; r.d.reset("power-up");
  r.run(modeIn(M_IBUS, 0, false), 2);
  r.run(modeIn(M_IBUS, 0.5f, false), 600);           // 3 s: 0.5 turns/s
  float w0 = (float)(r.w.v / 328);
  CHECK(r.d.armed && NEAR(w0, 0.5, 0.02), "radio mode drives the simulated wheel at 0.5 turns/s (%.3f)", w0);
  const char *a = cfgSetOnRig(r, "name");
  r.run(modeIn(M_IBUS, 0.5f, false), 200);
  CHECK(!strcmp(a, "applied, drive untouched") && r.d.armed && r.o.run && NEAR(r.o.vt, 0.5, 1e-3) && NEAR(r.w.v / 328, 0.5, 0.02),
        "cfg set name while driving: %s; still armed, target %.3f, wheel %.3f turns/s 1 s later", a, r.o.vt, r.w.v / 328);
  const char *b = cfgSetOnRig(r, "ramp_up_s");
  r.run(modeIn(M_IBUS, 0.5f, false), 200);
  CHECK(!strcmp(b, "refused") && r.d.armed && NEAR(r.w.v / 328, 0.5, 0.02),
        "cfg set ramp_up_s (drive class) while driving: %s, the drive untouched (%.3f turns/s)", b, r.w.v / 328);
  r.run(modeIn(M_IBUS, 0, false), 800);              // to neutral: ramps down, still, brake for 500 ms
  CHECK(r.d.armed && !r.o.run && fabs(r.w.v) < 0.5, "at neutral and still: armed, loop off");
  const char *c = cfgSetOnRig(r, "ramp_up_s");
  CHECK(!strcmp(c, "applied, safe start") && !r.d.armed && stopCodeFor(r.d.disarmWhy) == STOP_SETTINGS,
        "cfg set ramp_up_s at neutral: %s, disarmed for '%s' (stop code %d)", c, r.d.disarmWhy, stopCodeFor(r.d.disarmWhy));
  r.run(modeIn(M_IBUS, 0.5f, false), 200);
  CHECK(!r.d.armed && !r.o.run, "after it the stick off neutral does nothing (safe start)");
  r.run(modeIn(M_IBUS, 0, false), 2); r.run(modeIn(M_IBUS, 0.5f, false), 200);
  CHECK(r.d.armed && r.o.run, "neutral re-arms, then it drives");
  // the same name change in the old rule (v2.7: every cfg set reset the drive) would have disarmed it: check the rule
  CHECK(cfgResetsDrive(cfgFind("mode")) && cfgResetsDrive(cfgFind("ibus_steer_gain")), "mode and the radio settings keep the old rule");
}
// ---- change 5: cfg save only when stopped (v1.6's save rule)
static void testSave82() {
  CHECK(cfgSaveAllowed(0, 0, false, false), "stopped: cfg save allowed");
  CHECK(!cfgSaveAllowed(0, 0, true, false), "a speed loop running (v 0 included): refused");
  CHECK(!cfgSaveAllowed(5, 0, false, false) && !cfgSaveAllowed(0, 1.5f, false, false), "a duty or duty target: refused");
  CHECK(!cfgSaveAllowed(0, 0, false, true), "a test running: refused");
}


// ================================================================== Task 84 (v2.9)
// ---- change 3: lines whole or not at all. CoreCdc is a model of the USB serial write path of the Arduino core 3.2.1
// (cores/esp32/HWCDC.cpp: write(), flush(), flushTXBuffer(), isCDC_Connected(), the IN_EMPTY interrupt) with the
// sketch's TX timeout (`txTimeout`, ms): a byte ring (receives stop at its wrap point, as the IDF byte ring buffer; a
// send that does not fit fails, but 0 bytes into a full ring succeed, so write() waits in 1 ms steps, the host
// reading meanwhile, until there is room or the timeout runs out; with 0 it never runs out: the 11.3 s wait the bench board
// showed in Task 86), a 64-byte IN FIFO holding one packet until the host takes it, the `connected` flag, the
// IN_EMPTY interrupt mask and isCDC_Connected()'s `running` flag. Task 86: flush() modelled as the core does it (it always ends by marking the port disconnected and
// discarding the ring, after enabling the interrupt); the interrupt may run at once when enabled or a moment later
// (`lateIsr`, as on the chip, where it races the code that enabled it); `plugged` false makes the interrupt mark the
// port disconnected (the core's isPlugged(), a SOF timer). The host takes one packet per host() call while it reads.
#include <string>
#include <vector>
struct CoreCdc : TxPort {
  std::vector<uint8_t> rb; size_t cap, head = 0, cnt = 0;
  uint8_t fifo[64]; size_t fifoN = 0; bool fifoBusy = false;
  bool connected = true, intrOn = false, running = false, plugged = true, hostReading = true;
  bool lateIsr = false, isrPending = false;              // lateIsr: an enabled interrupt runs at the next settle()
  unsigned long isrRuns = 0;
  uint32_t txTimeout = 0;                                  // Serial.setTxTimeoutMs()
  int hostPerMs = 4;                                       // packets the host takes per ms while it reads
  unsigned long waitMs = 0, maxWaitMs = 0; bool hung = false;   // write()'s 1 ms waits: total, longest single write
  std::string got;
  explicit CoreCdc(size_t c) : rb(c), cap(c) {}
  size_t freeB() const { return cap - cnt; }
  bool rsend(const uint8_t *b, size_t n) {                 // xRingbufferSend(.., 0 ticks)
    if (n == 0) return true;                               // IDF: 0 bytes into a byte buffer always "succeed"
    if (n > freeB()) return false;
    for (size_t i = 0; i < n; i++) rb[(head + cnt + i) % cap] = b[i];
    cnt += n; return true;
  }
  size_t rtake(size_t n, uint8_t *out) {                   // xRingbufferReceiveUpTo: contiguous, up to the wrap
    size_t k = n; if (k > cnt) k = cnt; if (k > cap - head) k = cap - head;
    if (out) memcpy(out, &rb[head], k);
    head = (head + k) % cap; cnt -= k; return k;
  }
  void isr() {                                             // hw_cdc_isr_handler, IN_EMPTY: raised while the FIFO is free
    isrPending = false;
    if (!intrOn || fifoBusy) return;
    isrRuns++;
    if (!plugged) { connected = false; return; }           // status cleared, mask left on
    connected = true;
    intrOn = false;                                        // "so that the interrupt won't be triggered if there is no data"
    if (!cnt) return;                                      // nothing queued: the mask stays off
    fifoN = rtake(64, fifo); fifoBusy = true;
    if (connected) intrOn = true;
  }
  void enaIntr() { intrOn = true; if (lateIsr) isrPending = true; else isr(); }
  void settle() { if (isrPending || intrOn) isr(); }       // a pending interrupt runs once the code that raised it is done
  bool host() {                                            // one IN transfer, if the host reads
    settle();
    if (!hostReading || !fifoBusy) return false;
    got.append((const char *)fifo, fifoN); fifoBusy = false; isr(); return true;
  }
  bool isCdcConnected() {
    if (!plugged) { connected = false; running = false; return false; }
    if (connected) { running = false; return true; }
    if (!running) enaIntr();                               // "enables it only once!"
    running = true; return false;
  }
  void flushTX(const uint8_t *b, size_t size) {           // flushTXBuffer()
    size_t freeSpace = freeB(), len = cap;
    if (!b) { rtake(len, nullptr); return; }
    if (!size) return;
    if (freeSpace >= size) { rsend(b, size); return; }
    size_t toFlush = size - freeSpace; if (toFlush > len) toFlush = len;
    rtake(toFlush, nullptr);                               // the OLDEST queued bytes go (up to the wrap point)
    if (size >= len) size = len;                           // (the core keeps the first len bytes)
    rsend(b, size);                                        // fails, line not queued, if the wrap stopped the take short
  }
  void delay1() { waitMs++; for (int k = 0; k < hostPerMs; k++) if (!host()) break; }
  size_t coreWrite(const uint8_t *b, size_t size) {       // HWCDC::write()
    if (!isCdcConnected()) { flushTX(b, size); settle(); return size; }
    size_t space = freeB() < size ? freeB() : size, toSend = size, soFar = 0;
    unsigned long waited = 0;
    if (space > 0 && !rsend(b, space)) size = 0;
    else {
      toSend -= space; soFar += space; if (connected) enaIntr();
      size_t last = toSend; uint32_t tries = txTimeout;
      while (connected && toSend) {
        space = freeB() < toSend ? freeB() : toSend;
        if (!rsend(b + soFar, space)) { size = soFar; break; }
        soFar += space; toSend -= space; if (connected) enaIntr();
        if (last == toSend) {                              // no progress: tries-- (0 wraps), delay(1)
          tries--; delay1(); waited++;
          if (waited > 200000) { hung = true; break; }     // (the model stops; the chip would wait on)
        } else { last = toSend; tries = txTimeout; }     // progress: the count starts again (at 0, if the timeout is 0)
        if (tries == 0) { size = soFar; connected = false; }
      }
    }
    if (waited > maxWaitMs) maxWaitMs = waited;
    if (toSend && fifoBusy) { connected = false; flushTX(b + soFar, toSend); }
    settle();
    return size;
  }
  void coreFlush() {                                       // HWCDC::flush()
    if (!isCdcConnected()) { flushTX(nullptr, 0); settle(); return; }
    size_t items = cnt;
    if (items && connected) enaIntr();
    uint32_t tries = txTimeout;                            // 0: the wait loop does not run and "tries == 0" is true
    while (connected && tries && items) {
      delay1(); size_t last = items; items = cnt; if (last == items) tries--; if (connected) enaIntr();
    }
    if (tries == 0) { connected = false; flushTX(nullptr, 0); }
    settle();
  }
  int room() override { return (int)freeB(); }
  size_t put(const uint8_t *b, size_t n) override { return coreWrite(b, n); }
  void drain() { while (host()) {} }
};
// v2.9's purge, kept here to show the idle test below catches it: WholeLines::watch() as v2.9 had it, and the
// sketch's purge (up to 3 x Serial.flush() while the ring is not empty).
struct OldWatch29 {
  int roomSeen = -1; uint32_t drainMs = 0; unsigned long purges = 0;
  int watch(CoreCdc &p, uint32_t nowMs, int ringSize) {
    int room = p.room();
    if (room >= ringSize || room > roomSeen) drainMs = nowMs;
    if (room < ringSize && (uint32_t)(nowMs - drainMs) >= 1000) {
      for (int i = 0; i < 3 && p.room() < ringSize; i++) p.coreFlush();
      purges++; room = p.room(); drainMs = nowMs;
    }
    roomSeen = room; return room;
  }
  bool send(CoreCdc &p, const char *b, size_t n, uint32_t nowMs, int ringSize) {
    int room = watch(p, nowMs, ringSize);
    if (room < (int)n) return false;
    p.coreWrite((const uint8_t *)b, n); roomSeen = room - (int)n; return true;
  }
};
static std::string mkLine(const char *head, unsigned long seq, size_t len) {   // a unique line of length len, "\n" included
  char b[64]; snprintf(b, sizeof b, "%s seq=%lu ", head, seq);
  std::string l(b); while (l.size() < len - 1) l += (char)('a' + (l.size() % 26)); l += '\n'; return l;
}
static void testWhole84() {
  { // the Task 83 tear, reproduced: a 335-byte `s` line into the core's 256-byte ring through one write(), TX timeout
    // 0 (v2.0 to v2.10): 256 bytes queued, 64 of them to the FIFO, 64 more queued; that progress resets the give-up
    // count to the timeout, 0, so write() marks the port disconnected at once and makes room for the last 15 bytes by
    // throwing away the oldest queued ones: bytes 64-78 of the line
    CoreCdc c(256); std::string l = mkLine("# status", 1, 335);
    c.put((const uint8_t *)l.data(), l.size()); c.drain();
    std::string want = l.substr(0, 64) + l.substr(79);
    CHECK(c.got == want, "model: old write of 335 bytes into 256 loses bytes 64-78 exactly (got %u bytes)", (unsigned)c.got.size());
    CHECK(c.got.size() == 320, "model: 15 bytes lost, as every torn line in Task 83 (%u)", (unsigned)(335 - c.got.size()));
    CoreCdc d(256); d.txTimeout = 5; d.put((const uint8_t *)l.data(), l.size()); d.drain();
    CHECK(d.got == l && d.maxWaitMs >= 1, "TX timeout 5 and a reader: write() waits %lu ms for room and the line goes whole", d.maxWaitMs);
  }
  { // Task 86 round 2, the 11.3 s wait: ring full, a host attached but not reading, one more line written
    for (int pass = 0; pass < 2; pass++) {
      uint32_t to = pass ? 5 : 0;
      CoreCdc c(1024); c.txTimeout = to; c.hostReading = false; std::string fill = mkLine("R ms", 1, 1100);
      c.put((const uint8_t *)fill.data(), 1000);           // ring (and FIFO) filled without waiting
      std::string l = mkLine("R ms", 2, 230); c.put((const uint8_t *)l.data(), l.size());
      if (!pass) CHECK(c.hung, "TX timeout 0: write() into a full ring waits for as long as nobody reads (model stopped it after %lu ms)", c.maxWaitMs);
      else {
        std::string now; for (size_t i = 0; i < c.cnt; i++) now += (char)c.rb[(c.head + i) % c.cap];
        CHECK(!c.hung && c.maxWaitMs == 5 && !c.connected, "TX timeout 5: write() waits %lu ms, then marks the port disconnected", c.maxWaitMs);
        CHECK(now.size() == c.cap && now.substr(now.size() - l.size()) == l, "TX timeout 5: the core keeps the newest bytes, the new line last");
        std::string e = mkLine("# stop", 3, 40); unsigned long w0 = c.waitMs; c.put((const uint8_t *)e.data(), e.size());
        CHECK(c.waitMs == w0, "then any later write (an unchecked event line) goes without waiting");
      }
    }
  }
  { // the same line, whole-or-nothing: in a 256 ring it can never go, so it is dropped whole; in 8192 it goes whole
    CoreCdc c(256); WholeLines w; std::string l = mkLine("# status", 1, 335);
    bool ok = w.send(c, l.data(), l.size(), 0); c.drain();
    CHECK(!ok && w.dropped == 1 && c.got.empty(), "256 ring: the 335-byte line is dropped whole, nothing sent");
    CoreCdc d(8192); WholeLines v; ok = v.send(d, l.data(), l.size(), 0); d.drain();
    CHECK(ok && d.got == l && v.sent == 1, "8192 ring: sent whole");
  }
  { // a full buffer: the line is dropped whole and nothing queued is touched
    CoreCdc c(1024); c.txTimeout = 5; c.hostReading = false; WholeLines w; unsigned long q = 0; int sentN = 0;
    for (int i = 0; i < 6; i++) { std::string l = mkLine("R", q++, 260); if (w.send(c, l.data(), l.size(), 10 * i)) sentN++; }
    size_t before = c.cnt; std::string queued; for (size_t i = 0; i < c.cnt; i++) queued += (char)c.rb[(c.head + i) % c.cap];
    std::string l = mkLine("R", q++, 260); bool ok = w.send(c, l.data(), l.size(), 100);
    std::string after; for (size_t i = 0; i < c.cnt; i++) after += (char)c.rb[(c.head + i) % c.cap];
    CHECK(!ok && c.cnt == before && after == queued, "ring full (%u of 1024 queued, FIFO full): the new line is dropped, the queue unchanged", (unsigned)before);
    CHECK(sentN == 4 && w.dropped == 3 && w.forced == 0, "4 whole lines queued (64 in the FIFO), the rest dropped (sent %d, dropped %lu)", sentN, (unsigned long)w.dropped);
    // v2.10: nobody reads for STALL_MS: nothing is purged; the next line goes to the core, which keeps the newest bytes
    ok = w.send(c, l.data(), l.size(), 100 + WholeLines::STALL_MS);
    std::string now; for (size_t i = 0; i < c.cnt; i++) now += (char)c.rb[(c.head + i) % c.cap];
    CHECK(ok && w.forced == 1 && !c.connected && c.maxWaitMs <= 5 && now.size() == c.cap && now.substr(now.size() - l.size()) == l,
          "no drain for 1 s: line handed over (forced), the core marks the port closed and keeps the newest %u bytes, the new line last", (unsigned)now.size());
    c.hostReading = true; c.drain();
    size_t nl = c.got.find('\n'); std::string tail = c.got.substr(nl + 1);
    CHECK(c.connected && tail.size() >= l.size() && tail.substr(tail.size() - l.size()) == l,
          "reader back: the queue drains, the newest line arrives whole at the end");
  }
  { // Task 86: flush() as the core does it: with data queued it enables the interrupt (64 bytes may go out) and then
    // discards the rest, and marks the port disconnected even with nothing queued
    CoreCdc c(8192); std::string l = mkLine("R ms", 1, 230);
    c.connected = true; c.coreFlush();
    CHECK(!c.connected && c.cnt == 0, "flush() with an empty ring: marks the port disconnected");
    CoreCdc d(8192); d.hostReading = true; d.connected = true; d.intrOn = false;
    for (char ch : l) d.rb[(d.head + d.cnt++) % d.cap] = (uint8_t)ch;   // a line queued with the interrupt off
    d.coreFlush();
    CHECK(!d.connected && d.cnt == 0, "flush() with a line queued: the port marked disconnected, the ring emptied");
    d.drain();
    CHECK(d.got == l.substr(0, 64) && d.cnt == 0, "flush(): the first 64 bytes went out, the other %u discarded (a torn line)", (unsigned)(l.size() - 64));
  }
  { // Task 86: a line written while the core thinks the port is disconnected, the interrupt running at once: it sits
    // in the ring with the interrupt off until the next write (the stuck line v2.9 purged)
    CoreCdc c(8192); c.connected = false; std::string a = mkLine("R ms", 1, 230), b = mkLine("R ms", 2, 230);
    c.put((const uint8_t *)a.data(), a.size()); c.drain();
    CHECK(c.got.empty() && c.cnt == a.size() && c.connected && !c.intrOn, "stuck: %u bytes queued, interrupt off, nothing sent", (unsigned)c.cnt);
    c.put((const uint8_t *)b.data(), b.size()); c.drain();
    CHECK(c.got == a + b, "the next write sends both lines whole, in order");
    CoreCdc d(8192); d.connected = false; d.lateIsr = true;    // the interrupt runs after the line is queued: no stall
    d.put((const uint8_t *)a.data(), a.size()); d.drain();
    CHECK(d.got == a, "interrupt late: the line goes at once");
  }
}
// Task 86: the test that would have caught Task 85's fault. An idle node: one R line every 2 s, the USB watch every
// 50 ms, a reader that reads all the time; now and then the USB glitches as a line is written (the core's isPlugged()
// reads false once: the port is marked disconnected and the line queued with the interrupt off), and the interrupt
// that a write enables runs at once or a moment later.
struct IdleOut { unsigned long sent = 0, got = 0, missing = 0, torn = 0, late = 0, glitches = 0, purges = 0; uint32_t maxLateMs = 0; bool hung = false; WholeLines w; };
static IdleOut idleRun(bool v29, uint32_t seed, uint32_t hours) {
  const int RING = 8192;
  CoreCdc c(RING); OldWatch29 old; IdleOut o; c.txTimeout = v29 ? 0 : 5;
  uint32_t rnd = seed; auto R = [&](uint32_t m) { rnd = rnd * 1664525u + 1013904223u; return (rnd >> 8) % m; };
  std::vector<std::string> lines; std::vector<uint32_t> sentAt; std::vector<char> seen;
  std::string part; uint32_t nextGlitch = 1000 + R(30000);
  const uint32_t END = hours * 3600000u;
  for (uint32_t t = 0; t < END + 5000; t++) {
    if (t % 2000 == 0) {                                  // report(): one R line (lines after END are not counted)
      std::string l = mkLine("R ms", lines.size(), 230 + R(20)); lines.push_back(l); sentAt.push_back(t); seen.push_back(0); o.sent++;
      c.lateIsr = R(2) == 0;
      if (t >= nextGlitch) { c.plugged = false; o.glitches++; nextGlitch = t + 1000 + R(30000); }
      if (v29) old.send(c, l.data(), l.size(), t, RING); else o.w.send(c, l.data(), l.size(), t);
      c.lateIsr = false; c.plugged = true;
    }
    if (t % 50 == 0) { if (v29) old.watch(c, t, RING); else o.w.watch(c, t); }
    for (int k = 0; k < 4; k++) if (!c.host()) break;      // the host reads all the time
    for (char ch : c.got) {
      part += ch; if (ch != '\n') continue;
      const char *p = strstr(part.c_str(), "seq="); unsigned long sq = p ? strtoul(p + 4, nullptr, 10) : 0;
      if (p && sq < lines.size() && lines[sq] == part) {
        o.got++; seen[sq] = 1; uint32_t d = t - sentAt[sq]; if (d > 100) o.late++; if (d > o.maxLateMs) o.maxLateMs = d;
      } else o.torn++;
      part.clear();
    }
    c.got.clear();
  }
  for (size_t i = 0; i < seen.size(); i++) if (sentAt[i] < END && !seen[i]) o.missing++;
  o.sent = 0; for (uint32_t at : sentAt) if (at < END) o.sent++;
  o.got = 0; for (size_t i = 0; i < seen.size(); i++) if (sentAt[i] < END && seen[i]) o.got++;
  o.purges = old.purges; o.hung = c.hung;
  return o;
}
static void testIdle86() {
  IdleOut a = idleRun(true, 3, 2);
  printf("  v2.9 purge, idle 2 h: %lu R lines sent, %lu got, %lu missing, %lu torn, %lu glitches, %lu purges\n",
         a.sent, a.got, a.missing, a.torn, a.glitches, a.purges);
  CHECK(a.missing > 0, "idle test catches v2.9's purge: %lu of %lu R lines lost", a.missing, a.sent);
  for (uint32_t seed = 1; seed <= 4; seed++) {
    IdleOut b = idleRun(false, seed, 6);
    printf("  v2.10b no purge, idle 6 h, seed %u: %lu sent, %lu got, %lu missing, %lu torn; %lu glitches, %lu lines late (most %lu ms); "
           "usbstat sent=%lu dropped=%lu forced=%lu stalls=%lu stallmax=%lu min=%d max=%d\n",
           seed, b.sent, b.got, b.missing, b.torn, b.glitches, b.late, (unsigned long)b.maxLateMs,
           (unsigned long)b.w.sent, (unsigned long)b.w.dropped, (unsigned long)b.w.forced, (unsigned long)b.w.stalls,
           (unsigned long)b.w.stallMaxMs, b.w.roomMin, b.w.roomMax);
    CHECK(b.missing == 0 && b.torn == 0 && b.got == b.sent, "v2.10 idle 6 h seed %u: every R line arrived whole (%lu of %lu)", seed, b.got, b.sent);
    CHECK(b.w.dropped == 0 && b.w.forced == 0, "v2.10 idle seed %u: counters: none dropped or forced (sent=%lu)", seed, (unsigned long)b.w.sent);
    CHECK(b.glitches > 100 && b.late > 0 && b.w.stalls > 0, "v2.10 idle seed %u: the stuck-line path was exercised (%lu late lines, %lu stalls counted)", seed, b.late, (unsigned long)b.w.stalls);
    CHECK(!b.hung && b.w.forced == 0, "v2.10b idle seed %u: no write waited", seed);
    CHECK(b.late <= b.glitches && b.maxLateMs <= 8100, "v2.10 idle seed %u: only glitched lines are late (%lu of %lu glitches); a stuck line goes with the next "
          "write that is not itself glitched (most %lu ms)", seed, b.late, b.glitches, (unsigned long)b.maxLateMs);
  }
}
// The stress run: Task 83's load (L lines 50/s, `s` and `input` 10/s, R lines) for 120 s of simulated time, against a
// host that reads with short random stalls and sometimes closes the port for 2 to 30 s. Every R, `s` and `input` line
// received is checked against the set of lines sent. Old way: everything through the core's write() into 256 bytes.
struct StressOut { unsigned long rsiSent = 0, rsiGot = 0, rsiTorn = 0, rsiSplice = 0, lGot = 0, lTorn = 0, reopens = 0, dropped = 0, forced = 0, sentW = 0, maxWait = 0; bool hung = false; };
static StressOut stress84(bool newWay, uint32_t seed, bool closes) {
  const int RING = newWay ? 8192 : 256;
  CoreCdc c(RING); WholeLines w; StressOut o; c.txTimeout = newWay ? 5 : 0;   // old way: v2.8 (timeout 0)
  uint32_t rnd = seed; auto R = [&](uint32_t m) { rnd = rnd * 1664525u + 1013904223u; return (rnd >> 8) % m; };
  unsigned long seq = 0; uint32_t stallUntil = 0, closeUntil = 0, nextClose = 5000 + R(20000);
  bool discard = false, firstAfter = false; std::string part;
  std::vector<std::string> all;                            // every line sent, for lookup
  auto emitL = [&](const std::string &l) { all.push_back(l); c.put((const uint8_t *)l.data(), l.size()); };   // L: the core's write, as v2.9
  auto reader = [&]() {                                    // discard to the first line end after an open, then check each line
    for (char ch : c.got) {
      if (discard) { if (ch == '\n') discard = false; continue; }
      part += ch;
      if (ch != '\n') continue;
      bool isL = part[0] == 'L';
      unsigned long sq = 0; const char *p = strstr(part.c_str(), "seq="); if (p) sq = strtoul(p + 4, nullptr, 10);
      bool whole = p && sq < all.size() && all[sq] == part;   // seq numbers are the index in `all`
      if (isL) { o.lGot++; if (!whole) o.lTorn++; }
      else { o.rsiGot++; if (!whole) { if (firstAfter) o.rsiSplice++; else o.rsiTorn++; } }
      firstAfter = false; part.clear();
    }
    c.got.clear();
  };
  for (uint32_t t = 0; t < 120000; t++) {
    bool loopRuns = (t / 10000) % 2 == 0;
    // output, at Task 83's rates
    if (loopRuns && t % 20 == 0) emitL(mkLine("L", seq++, 70));
    if (t % (loopRuns ? 500 : 2000) == 0) { std::string l = mkLine("R ms", seq++, 262); all.push_back(l); o.rsiSent++;
      if (newWay) w.send(c, l.data(), l.size(), t); else c.put((const uint8_t *)l.data(), l.size()); }
    if (t % 100 == 0) { std::string l = (t / 100) % 2 ? mkLine("# input", seq++, 150) : mkLine("# status", seq++, 340); all.push_back(l); o.rsiSent++;
      if (newWay) w.send(c, l.data(), l.size(), t); else c.put((const uint8_t *)l.data(), l.size()); }
    if (newWay && t % 50 == 0) w.watch(c, t);
    // the host
    if (closes && t == nextClose) { closeUntil = t + 2000 + R(28000); nextClose = closeUntil + 5000 + R(20000); }
    bool open = t >= closeUntil;
    if (!open && c.hostReading) c.hostReading = false;
    if (open && !c.hostReading) { c.hostReading = true; discard = true; firstAfter = true; o.reopens++; }
    if (open && t >= stallUntil) {
      if (R(1000) < 3) stallUntil = t + R(600);              // a short stall now and then (under STALL_MS)
      int k = (int)R(20); for (int i = 0; i < k; i++) if (!c.host()) break;
    }
    reader();
  }
  if (!c.hostReading) { c.hostReading = true; discard = true; firstAfter = true; o.reopens++; }   // a last open
  c.drain(); reader();                                     // what was still in flight at the end
  o.dropped = w.dropped; o.forced = w.forced; o.sentW = w.sent; o.maxWait = c.maxWaitMs; o.hung = c.hung;
  return o;
}
static void testStress84() {
  // the lines' seq numbers are their index in `all`: every line made goes into `all` once, in order
  StressOut a = stress84(false, 7, false);
  printf("  old way (256 ring, core write, TX timeout 0), port open: %lu R/s/input lines got, %lu torn; %lu L got, %lu torn\n", a.rsiGot, a.rsiTorn, a.lGot, a.lTorn);
  CHECK(a.rsiTorn > 0, "stress, old way: torn lines appear (%lu), so the check can see them", a.rsiTorn);
  for (uint32_t seed = 1; seed <= 5; seed++) {
    StressOut b = stress84(true, seed, false);
    printf("  v2.10b (8192 ring, whole lines, no purge, TX timeout 5 ms), port open, seed %u: %lu of %lu R/s/input lines got, %lu torn, %lu dropped, %lu forced; L %lu got, %lu torn\n",
           seed, b.rsiGot, b.rsiSent, b.rsiTorn, b.dropped, b.forced, b.lGot, b.lTorn);
    CHECK(b.rsiTorn == 0 && b.rsiSplice == 0, "stress seed %u, port open: no torn R/s/input line in %lu", seed, b.rsiGot);
    CHECK(b.rsiGot == b.rsiSent && b.dropped == 0, "stress seed %u, port open: every line arrived (%lu of %lu)", seed, b.rsiGot, b.rsiSent);
    CHECK(b.sentW + b.dropped + b.forced == b.rsiSent, "stress seed %u: the counters account for every line (%lu + %lu + %lu of %lu)",
          seed, b.sentW, b.dropped, b.forced, b.rsiSent);
    StressOut d = stress84(true, seed, true);
    printf("  v2.10b, port closed and reopened %lu times, seed %u: %lu R/s/input got, %lu torn, %lu spliced first lines; %lu dropped, %lu forced; L %lu got, %lu torn\n",
           d.reopens, seed, d.rsiGot, d.rsiTorn, d.rsiSplice, d.dropped, d.forced, d.lGot, d.lTorn);
    CHECK(d.reopens >= 2 && d.rsiTorn == 0, "stress seed %u, with %lu closes: no torn line except the first after an open", seed, d.reopens);
    CHECK(d.rsiSplice <= d.reopens, "stress seed %u: at most one suspect line per open (%lu in %lu opens)", seed, d.rsiSplice, d.reopens);
    CHECK(d.forced > 0 && d.sentW + d.dropped + d.forced == d.rsiSent, "stress seed %u, closes: the counters account for every line, %lu forced while nobody read", seed, d.forced);
    CHECK(!b.hung && !d.hung && b.maxWait <= 5 && d.maxWait <= 5, "stress seed %u: no write waited more than the 5 ms timeout (%lu, %lu ms)", seed, b.maxWait, d.maxWait);
  }
}

// ---- change 1: the R line's tail, each mode
// The firmware's R line format (node-fw-v2.ino report()), copied, with the v2.9 tail from formatDriveTail.
static int rLine84(char *out, size_t n, int mode, float vt, bool en, bool armed, const char *ph, int rx, uint32_t same) {
  int k = snprintf(out, n, "R ms=%lu duty=%.1f tgt=%.1f cap=%.1f pos=%d cps=%.0f tps=%.2f | A e=%lu d=%s | B e=%lu d=%s | out=%s rst=%s boot=%lu dir=%c brk=%d in=%s sim=%d flt=%d stop=%d stops=%lu",
                   41200UL, 3.1f, 0.0f, 13.0f, 1312, 82.0f, 82.0f / 328, 41UL, "52", 41UL, "49", "pwm-ok", "USB", 1UL, 'R', 0,
                   mode == 0 ? "serial" : mode == 1 ? "pot" : "ibus", 1, 0, 11, 2UL);
  k += formatDriveTail(out + k, n - k, mode, vt, en, armed, ph, rx, same);
  return k;
}
static void testTail84() {
  char b[400];
  formatDriveTail(b, sizeof b, 0, 0.5f, true, true, "run", RX_OK, 5);
  CHECK(!strcmp(b, " vt=+0.500 en=- arm=- ph=- rx=- rxsame=- src=-"), "serial: vt and placeholders: '%s'", b);
  formatDriveTail(b, sizeof b, 0, 0, false, false, "idle", RX_NA, 0);
  CHECK(!strcmp(b, " vt=+0.000 en=- arm=- ph=- rx=- rxsame=- src=-"), "serial, nothing running: '%s'", b);
  formatDriveTail(b, sizeof b, 1, -0.25f, true, true, "run", RX_NA, 0);
  CHECK(!strcmp(b, " vt=-0.250 en=1 arm=1 ph=run rx=- rxsame=- src=-"), "pot: '%s'", b);
  formatDriveTail(b, sizeof b, 1, 0, false, false, "fault-brake", RX_NA, 0);
  CHECK(!strcmp(b, " vt=+0.000 en=0 arm=0 ph=fault-brake rx=- rxsame=- src=-"), "pot, enable off: '%s'", b);
  formatDriveTail(b, sizeof b, 2, 0.75f, true, true, "run", RX_OK, 14);
  CHECK(!strcmp(b, " vt=+0.750 en=1 arm=1 ph=run rx=ok rxsame=14 src=radio"), "radio: '%s'", b);
  formatDriveTail(b, sizeof b, 2, 0, true, true, "idle", RX_SAME, 40210);
  CHECK(!strcmp(b, " vt=+0.000 en=1 arm=1 ph=idle rx=same rxsame=40210 src=radio"), "radio, unchanged 40 s: '%s'", b);
  formatDriveTail(b, sizeof b, 2, -0.0001f, false, false, "idle", RX_NONE, 0);
  CHECK(!strcmp(b, " vt=+0.000 en=0 arm=0 ph=idle rx=none rxsame=0 src=radio"), "radio, no frame yet, no -0.000: '%s'", b);
  const int rx[] = {RX_NA, RX_NONE, RX_LOST, RX_FROZEN, RX_SAME, RX_OK}; const char *w[] = {"-", "none", "lost", "frozen", "same", "ok"};
  for (int i = 0; i < 6; i++) CHECK(!strcmp(rxWord(rx[i]), w[i]), "rx word %d = %s", rx[i], w[i]);
  const char *phs[] = {"idle", "run", "brake-rev", "stop-brake", "hold", "brake-held", "fault-brake"};
  DriveCtl d;
  for (int i = 0; i <= DriveCtl::BRAKE_HELD; i++) { d.ph = (DriveCtl::Ph)i; bool f = false; for (auto p : phs) f |= !strcmp(d.phName(), p); CHECK(f, "ph word %s is in the table", d.phName()); }
  CHECK(rxStateOf(IBL_NONE, 0) == RX_NONE && rxStateOf(IBL_TIMEOUT, 0) == RX_LOST && rxStateOf(IBL_BADRUN, 0) == RX_LOST &&
        rxStateOf(IBL_FLAG, 0) == RX_LOST && rxStateOf(IBL_FAILSAFE, 0) == RX_LOST && rxStateOf(IBL_FROZEN, 0) == RX_FROZEN,
        "link checks to rx words");
  CHECK(rxStateOf(IBL_OK, 999) == RX_OK && rxStateOf(IBL_OK, 1000) == RX_SAME, "ok below 1000 ms unchanged, same from 1000 ms");
  int k = rLine84(b, sizeof b, 2, 0.25f, true, true, "run", RX_OK, 7);
  printf("  v2.9 R line (host build, radio mode): %s\n", b);
  CHECK(k > 200 && k < 300, "the radio R line is %d bytes here (more with bigger numbers; the old ring was 256)", k);
  rLine84(b, sizeof b, 0, 0.25f, false, false, "idle", RX_NA, 0); printf("  v2.9 R line (host build, serial mode): %s\n", b);
  const char *tailStart = strstr(b, " stops=2 vt=");
  CHECK(tailStart != nullptr, "the new fields come straight after stops=, every old field kept in order");
}

// ---- change 1 and 2 on the simulated radio: the firmware's own link check (ibus.h), frames built and parsed as
// `inject ibus` does (one frame every 7 ms), the drive (drivectl.h) and the stop log (nodeiface.h) as v2_input.ino
// and v2DisarmCheck use them.
struct RxSim {
  NodeCfg c; IbusParser p; IbusFrozen fz; DriveCtl d; StopLog log; SimWheel wh;
  uint32_t ms = 0, us = 0, lastGoodMs = 0; bool have = false, sending = true, corrupt = false, mark = false, wasArmed = false;
  uint16_t ch[IBUS_NCH]; int link = IBL_NONE, jit = 0; bool jitter = false;
  RxSim() { cfgDefaults(c); c.mode = 2; for (int i = 0; i < IBUS_NCH; i++) ch[i] = 1500; ch[4] = 2000; d.cfg.brakeMode = 0; d.reset("power-up"); }
  void frame() {
    uint16_t v[IBUS_NCH]; memcpy(v, ch, sizeof v);
    if (jitter) v[1] = (uint16_t)(v[1] + (jit++ & 1));     // a hand on the stick
    if (mark) v[c.ibus_thr - 1] |= 0x2000;
    uint8_t f[IBUS_LEN]; ibusBuild(v, f, corrupt);
    for (int i = 0; i < IBUS_LEN; i++) if (p.feed(f[i], us + 87 * i) == 1) { have = true; lastGoodMs = ms; fz.frame(p.buf, ms); }
  }
  int rx() const { return rxStateOf(link, fz.ageMs(ms)); }
  void step() {                                             // 7 ms
    ms += 7; us += 7000;
    if (sending) frame();
    int used[5] = {c.ibus_thr, c.ibus_steer, c.ibus_brake, c.ibus_enable, c.ibus_range};
    float thr = ibusNorm(p.chan(c.ibus_thr), c.ibus_dead_us), steer = ibusNorm(p.chan(c.ibus_steer), c.ibus_dead_us);
    bool neutral = thr == 0 && steer == 0, motion = !neutral || fabsf(d.vt) > 1e-4f;
    link = ibusLinkCheck(have, ms - lastGoodMs, (uint32_t)c.ibus_timeout_ms, p.badRun, (uint32_t)c.ibus_bad_run,
                         ibusFlagLost(p, c.ibus_flag_lost != 0), ibusFailsafe(p, used, 5, c.ibus_fs_lo, c.ibus_fs_hi), fz, ms,
                         (uint32_t)c.ibus_frozen_ms, motion, neutral);
    DriveIn in; in.valid = link == IBL_OK;
    in.why = link == IBL_TIMEOUT ? "no valid iBUS frame for 210 ms" : link == IBL_FROZEN ? "signal lost (frozen)" :
             link == IBL_FLAG ? "signal lost (flagged)" : link == IBL_FAILSAFE ? "iBUS failsafe values (ch2 = 900 us)" :
             link == IBL_BADRUN ? "5 bad iBUS checksums in a row" : "no iBUS frame yet";
    in.cmd = ibusMix(thr, steer, c.ibus_steer_gain, false);
    driveInIbus(in, c.ibus_brake, 0, c.ibus_enable, p.chan(c.ibus_enable), c.ibus_sw_on_us);
    DriveOut o = d.step(in, (float)(wh.v / 328.0), 0.007f, ms);
    float duty = o.run && o.vt != 0 ? (o.vt > 0 ? 1 : -1) * (0.95f + fabsf(o.vt) * 328 / 36) : 0;
    for (int k = 0; k < 7; k++) wh.step(duty, o.brake, 0.001f);
    if (wasArmed && !d.armed) log.note(stopCodeFor(d.disarmWhy));   // v2DisarmCheck
    wasArmed = d.armed;
    log.update(d.armed || o.run);
  }
  void run(int ms_) { for (int i = 0; i < ms_ / 7; i++) step(); }
};
static void testRx84() {
  { // none, then ok on a moving stick, same when it is still, never ok while the frames do not change
    RxSim s; s.sending = false; s.run(500);
    CHECK(s.rx() == RX_NONE && !s.d.armed, "no frame since the mode began: rx=none, not armed");
    s.sending = true; s.jitter = true; s.run(70);
    CHECK(s.rx() == RX_OK && s.d.armed, "frames changing: rx=ok (rxsame %lu), armed at neutral", (unsigned long)s.fz.ageMs(s.ms));
    s.jitter = false; s.run(980);
    CHECK(s.rx() == RX_OK, "unchanged for under 1 s: still ok (%lu ms)", (unsigned long)s.fz.ageMs(s.ms));
    s.run(30);
    CHECK(s.rx() == RX_SAME, "unchanged for 1 s: rx=same (%lu ms)", (unsigned long)s.fz.ageMs(s.ms));
  }
  { // transmitter off at neutral (FS-iA6B: the last frame for ever): same, rxsame rising, never ok, nothing stops
    RxSim s; s.jitter = true; s.run(300); s.jitter = false;
    CHECK(s.d.armed && s.rx() == RX_OK, "armed at neutral, link ok");
    uint32_t stops0 = s.log.count; bool everOk = false, rising = true; uint32_t prev = 0;
    for (int i = 0; i < 600; i++) {                       // 60 s, looked at every 100 ms
      s.run(98); if (i > 15 && s.rx() == RX_OK) everOk = true;
      uint32_t a = s.fz.ageMs(s.ms); if (a < prev) rising = false; prev = a;
    }
    CHECK(!everOk && s.rx() == RX_SAME && rising && prev > 58000, "transmitter off at neutral: rx=same for 60 s, rxsame rising to %lu ms, never ok", (unsigned long)prev);
    CHECK(s.d.armed && s.log.count == stops0, "and nothing stops: still armed, no stop recorded (the v2.8 behaviour, unchanged)");
  }
  { // driving, transmitter off: frozen after ibus_frozen_ms, a stop with code 10
    RxSim s; s.jitter = true; s.run(300); s.ch[1] = 1800; s.run(2000);
    CHECK(s.d.armed && s.d.vt > 0.3f && s.rx() == RX_OK, "driving on a moving stick: rx=ok, vt %.2f", s.d.vt);
    s.jitter = false; s.run(2900);
    CHECK(s.rx() == RX_SAME && s.d.armed, "stick still for 2.9 s: rx=same, still driving");
    s.run(200);
    CHECK(s.rx() == RX_FROZEN && !s.d.armed && s.log.last == STOP_INPUT_LOST, "3 s unchanged while driving: rx=frozen, stopped, stop=%d", s.log.last);
    s.run(5000); CHECK(s.rx() == RX_FROZEN, "stays frozen (latched)");
    s.ch[1] = 1500; s.jitter = true; s.run(50);
    CHECK(s.rx() == RX_OK && s.d.armed, "a changed frame at neutral: rx=ok, re-armed");
  }
  { // frames stop while armed and idle: rx=lost and a stop with code 10 (the answer to request 002 item 3)
    RxSim s; s.jitter = true; s.run(300);
    uint32_t n0 = s.log.count;
    CHECK(s.d.armed && s.d.vt == 0 && !s.d.ph, "armed, idle at neutral");
    s.sending = false; s.run(250);
    CHECK(s.rx() == RX_LOST && !s.d.armed, "no frame for 200 ms: rx=lost, disarmed");
    CHECK(s.log.count == n0 + 1 && s.log.last == STOP_INPUT_LOST, "armed and idle, frames stopped: one stop, code %d", s.log.last);
    uint32_t a = s.fz.ageMs(s.ms); s.run(1000);
    CHECK(s.fz.ageMs(s.ms) > a, "rxsame keeps rising while no frames come (%lu ms)", (unsigned long)s.fz.ageMs(s.ms));
    s.sending = true; s.run(50);
    CHECK(s.d.armed && s.rx() == RX_OK, "frames back at neutral: re-armed, rx=ok");
  }
  { // the lost-link mark, failsafe values and bad checksums: lost, and a stop with code 10 from armed-idle
    RxSim s; s.jitter = true; s.run(300); s.mark = true; s.run(50);
    CHECK(s.rx() == RX_LOST && !s.d.armed && s.log.last == STOP_INPUT_LOST, "lost-link mark: rx=lost, stop=%d", s.log.last);
    s.mark = false; s.run(50); CHECK(s.rx() == RX_OK && s.d.armed, "mark gone: rx=ok again");
    s.ch[1] = 900; s.run(50);
    CHECK(s.rx() == RX_LOST && !s.d.armed && s.log.last == STOP_INPUT_LOST, "failsafe values: rx=lost, stop=%d", s.log.last);
    s.ch[1] = 1500; s.run(50); CHECK(s.rx() == RX_OK && s.d.armed, "values back: rx=ok");
    s.corrupt = true; s.run(50);
    CHECK(s.rx() == RX_LOST && !s.d.armed, "bad checksums in a row: rx=lost");
    s.corrupt = false; s.run(50); CHECK(s.rx() == RX_OK, "good frames: rx=ok");
  }
}

// ================================================================== Task 89 (v2.11)
// ---- the speed unlock, the password default, the new settings
static void testCfg89() {
  NodeCfg c; cfgDefaults(c);
  char why[160], out[80];
  CHECK(c.unlock == 0 && c.ibus_auto == 0 && c.ibus_line_ms == 500, "defaults: unlock off, no handover channel, channel line 500 ms");
  CHECK(!strcmp(c.wifi_pass, "hovernode") && cfgPassIsDefault(c), "default setup password hovernode");
  cfgDefaultStr(cfgFind("wifi_pass"), out, sizeof out); CHECK(!strcmp(out, "hovernode"), "cfg describe shows the default %s", out);
  cfgGetStr(c, cfgFind("wifi_pass"), out, sizeof out, true); CHECK(!strcmp(out, "********"), "still masked in cfg show and the page: %s", out);
  // the table: unlock before every speed key, so a file or an import applies it first
  int iu = -1, is[3] = {-1, -1, -1}; const char *sk[3] = {"speed_max", "drive_max", "vmax"};
  for (int i = 0; i < CFG_NKEYS; i++) { if (!strcmp(CFG_KEYS[i].key, "unlock")) iu = i; for (int j = 0; j < 3; j++) if (!strcmp(CFG_KEYS[i].key, sk[j])) is[j] = i; }
  CHECK(iu == 0, "unlock is the first key in the table (%d)", iu);
  for (int j = 0; j < 3; j++) {
    const CfgKey *k = cfgFind(sk[j]);
    CHECK(is[j] > iu && (k->flags & CF_SPEED) && k->hi == SPEED_CEIL, "%s: after unlock, a speed key, table range up to %g", sk[j], k->hi);
  }
  CHECK((cfgFind("unlock")->flags & CF_MOTION) && cfgResetsDrive(cfgFind("unlock")), "unlock changes only with the wheel stopped (motion key)");
  // locked: as v2.10b, at most 3
  NodeCfg a; cfgDefaults(a);
  for (auto k : sk) {
    CHECK(cfgSetStr(a, cfgFind(k), "3", why, sizeof why), "locked: %s 3 accepted", k);
    CHECK(!cfgSetStr(a, cfgFind(k), "3.1", why, sizeof why) && strstr(why, "unlock"), "locked: %s 3.1 refused: %s", k, why);
  }
  CHECK(fabsf(a.speed_max - 3) < 1e-6, "refused values leave it as it was");
  // unlocked: up to 30, never above
  CHECK(cfgSetStr(a, cfgFind("unlock"), "true", why, sizeof why) && a.unlock == 1, "unlock true");
  for (auto k : sk) {
    CHECK(cfgSetStr(a, cfgFind(k), "25", why, sizeof why), "unlocked: %s 25 accepted", k);
    CHECK(!cfgSetStr(a, cfgFind(k), "31", why, sizeof why), "unlocked: %s 31 refused: %s", k, why);
    CHECK(!cfgSetStr(a, cfgFind(k), "100", why, sizeof why), "unlocked: %s 100 (a typing slip) refused", k);
  }
  CHECK(cfgCross(a, why, sizeof why), "unlocked with speeds of 25 passes the cross checks: %s", why);
  NodeCfg b = a; b.unlock = 0;
  CHECK(!cfgCross(b, why, sizeof why) && strstr(why, "unlock"), "locked with a speed of 25 refused by the cross check: %s", why);
  CHECK(cfgLockSpeeds(b) == 3 && b.speed_max == 3 && b.drive_max == 3 && b.vmax == 3 && cfgCross(b, why, sizeof why),
        "unlock off brings the three speeds back to 3");
  // a file read in table order: unlock true then speed_max 12 is accepted; speed_max 12 alone is refused
  NodeCfg f; cfgDefaults(f);
  CHECK(cfgSetStr(f, cfgFind("unlock"), "true", why, sizeof why) && cfgSetStr(f, cfgFind("speed_max"), "12", why, sizeof why),
        "a file with unlock true and speed_max 12, in table order: both taken");
  NodeCfg g; cfgDefaults(g);
  CHECK(!cfgSetStr(g, cfgFind("speed_max"), "12", why, sizeof why) && g.speed_max == 1, "speed_max 12 without the unlock: refused, 1 kept");
  // the handover channel and the channel line
  NodeCfg h; cfgDefaults(h);
  h.ibus_auto = 6; CHECK(cfgCross(h, why, sizeof why), "ibus_auto 6 (free channel) accepted");
  h.ibus_auto = 5; CHECK(!cfgCross(h, why, sizeof why) && strstr(why, "ibus_auto"), "ibus_auto on the enable channel refused: %s", why);
  h.ibus_auto = 2; CHECK(!cfgCross(h, why, sizeof why), "ibus_auto on the throttle channel refused");
  cfgDefaults(h); h.ibus_line_ms = 50; CHECK(!cfgCross(h, why, sizeof why), "ibus_line_ms 50 refused (0 or 100..5000)");
  h.ibus_line_ms = 0; CHECK(cfgCross(h, why, sizeof why), "ibus_line_ms 0 (off) accepted");
  CHECK(!cfgResetsDrive(cfgFind("ibus_line_ms")) && cfgResetsDrive(cfgFind("ibus_auto")) && (cfgFind("ibus_auto")->flags & CF_MOTION),
        "ibus_line_ms has no effect on the drive; ibus_auto is a motion setting");
  CHECK(strstr(cfgFind("sw_enable")->help, "GPIO1 ") != nullptr && !strstr(cfgFind("sw_enable")->help, "GPIO9"), "pot enable switch on GPIO1");
  // the presets
  NodeCfg pa, pb, pc; cfgSetMotorA(pa); cfgSetMotorB(pb); cfgDefaults(pc);
  CHECK(pa.kp == pc.kp && pa.ki == pc.ki && pa.kv == pc.kv && pa.d0 == pc.d0 && pa.kb == pc.kb, "motorA = set C (today's defaults)");
  CHECK(pb.kp == 1.55f && pb.ki == 23.8f && pb.kv == 5.45f && pb.d0 == 0.78f && pb.kb == 25.0f && pb.lgd == 1500, "motorB = motor B's set (kp 1.55 ki 23.8 kv 5.45 d0 0.78, rest set C)");
}

// ---- measure this motor, on simulated wheels
struct MeasRun { MotorMeasure m; float maxDuty = 0; uint32_t ms = 0; int dirFlips = 0; bool dutyAtFlip = false; };
// gainF/gainR: counts/s per % each way (asymmetric when they differ); countSign -1: the encoder wired the wrong way
static MeasRun runMeasure(float gainF, float gainR, float d0, float start, float cap = 13, int countSign = 1,
                          int abortAtMs = -1, int stallAtMs = -1) {
  MeasRun r; SimWheel w; w.d0 = d0; w.start = start; w.gain = gainF;
  float duty = 0; bool dirR = false;
  r.m.begin(0, 0, cap, 328);
  for (r.ms = 0; r.ms < 40000 && r.m.running(); r.ms++) {
    int32_t pos = (int32_t)(countSign * w.counts());
    MeasOut o = r.m.step(r.ms, pos);
    if (o.dirR != dirR) { r.dirFlips++; if (duty > 0) r.dutyAtFlip = true; if (duty == 0) dirR = o.dirR; }
    float tgt = o.dirR == dirR ? o.duty : 0;
    if (o.brake) tgt = 0;
    if (duty < tgt) { duty += 10.0f * 0.001f; if (duty > tgt) duty = tgt; } else duty = tgt;   // the firmware's p ramp
    if (duty > r.maxDuty) r.maxDuty = duty;
    w.gain = dirR ? gainR : gainF;
    if (stallAtMs >= 0 && (int)r.ms == stallAtMs) w.stall = true;
    if (abortAtMs >= 0 && (int)r.ms == abortAtMs) { r.m.abort("x"); break; }
    w.step(dirR ? duty : -duty, o.brake, 0.001f);
  }
  return r;
}
static void testMeasure89() {
  { // motor B: Task 71's line (60.2 counts/s per %, zero at 0.78 %) with its start at 1.25 % (Task 72)
    MeasRun r = runMeasure(60.2f, 60.2f, 0.78f, 1.25f);
    MotorMeasure &m = r.m;
    CHECK(m.ph == MotorMeasure::DONE && m.proposed && !m.warn[0], "motor B: done (%s), no warning", m.msg);
    CHECK(NEAR(m.kp, 1.55, 0.03) && NEAR(m.ki, 23.8, 0.5) && NEAR(m.kv, 5.45, 0.1) && NEAR(m.d0, 0.78, 0.05),
          "motor B: proposes kp %.2f ki %.1f kv %.2f d0 %.2f (Task 72: 1.55 23.8 5.45 0.78)", m.kp, m.ki, m.kv, m.d0);
    CHECK(NEAR(m.res[0].start, 1.25, 0.25) && NEAR(m.res[1].start, 1.25, 0.25), "motor B: start duty F %.2f R %.2f (1.25)", m.res[0].start, m.res[1].start);
    CHECK(NEAR(m.S, 60.2, 1.5), "motor B: slope %.1f counts/s per %% (60.2)", m.S);
    CHECK(m.tEnd - m.tRun < 30000 && r.maxDuty <= 13.0f, "motor B: %.1f s (under 30), highest duty %.2f %% (cap 13)", (m.tEnd - m.tRun) / 1000.0, r.maxDuty);
    CHECK(!r.dutyAtFlip && r.dirFlips >= 1, "DIR changes only at duty 0");
    printf("  motor measure, simulated motor B: F start %.2f slope %.1f zero %.2f | R start %.2f slope %.1f zero %.2f | kp %.2f ki %.1f kv %.2f d0 %.2f | %s\n",
           m.res[0].start, m.res[0].slope, m.res[0].zero, m.res[1].start, m.res[1].slope, m.res[1].zero, m.kp, m.ki, m.kv, m.d0, m.msg);
  }
  { // several wheels: the slope and zero-speed duty come back closely
    struct { float g, d0, st; } W[] = {{36, 0.95f, 0}, {20, 1.5f, 2.0f}, {45, 1.0f, 1.3f}, {90, 0.5f, 0.8f}, {60.2f, 0.78f, 1.25f}, {28, 2.5f, 3.0f}};
    for (auto &w : W) {
      MeasRun r = runMeasure(w.g, w.g, w.d0, w.st);
      MotorMeasure &m = r.m;
      CHECK(m.ph == MotorMeasure::DONE && NEAR(m.S, w.g, w.g * 0.03) && NEAR(m.zero, w.d0, 0.06),
            "wheel %.1f counts/s per %% from %.2f %% (start %.2f): measured %.1f from %.2f, %s", w.g, w.d0, w.st, m.S, m.zero, m.msg);
      CHECK(NEAR(m.kv, 328.0 / w.g, 328.0 / w.g * 0.04) && NEAR(m.kp, 2.6 * 35.9 / w.g, 2.6 * 35.9 / w.g * 0.04),
            "  its proposal kp %.2f kv %.2f (scaling: %.2f %.2f)", m.kp, m.kv, 2.6 * 35.9 / w.g, 328.0 / w.g);
      CHECK(r.maxDuty <= 13.0f && m.tEnd - m.tRun < 30000, "  never above the cap (%.2f), %.1f s", r.maxDuty, (m.tEnd - m.tRun) / 1000.0);
    }
    MeasRun a = runMeasure(36, 36, 0.95f, 0);
    CHECK(NEAR(a.m.kp, 2.6, 0.05) && NEAR(a.m.ki, 40, 1) && NEAR(a.m.kv, 9.1, 0.15) && NEAR(a.m.d0, 0.95, 0.05),
          "set C's wheel gives set C back: kp %.2f ki %.1f kv %.2f d0 %.2f", a.m.kp, a.m.ki, a.m.kv, a.m.d0);
  }
  { // findings
    MeasRun n = runMeasure(36, 36, 0.95f, 20.0f);
    CHECK(n.m.ph == MotorMeasure::FAILED && strstr(n.m.msg, "never turned in DIR F") && !n.m.proposed && n.maxDuty <= 5.01f,
          "a wheel that never turns: %s (duty at most %.2f)", n.m.msg, n.maxDuty);
    MeasRun c = runMeasure(36, 36, 0.95f, 0, 1.0f);
    CHECK(c.m.ph == MotorMeasure::FAILED && strstr(c.m.msg, "never turned") && strstr(c.m.msg, "(the cap)") && c.maxDuty <= 1.0f,
          "cap 1 (search stops at the cap): %s", c.m.msg);
    MeasRun lo = runMeasure(60.2f, 60.2f, 0.78f, 1.25f, 2.6f);
    CHECK(lo.m.ph == MotorMeasure::FAILED && strstr(lo.m.msg, "raise the cap") && lo.maxDuty <= 2.6f, "cap 2.6: %s", lo.m.msg);
    MeasRun wr = runMeasure(36, 36, 0.95f, 0, 13, -1);
    CHECK(wr.m.ph == MotorMeasure::FAILED && strstr(wr.m.msg, "wrong way") && strstr(wr.m.msg, "DIR F counts up"), "count the wrong way: %s", wr.m.msg);
    MeasRun d = runMeasure(36, 55, 0.95f, 0);
    CHECK(d.m.ph == MotorMeasure::DONE && strstr(d.m.warn, "differ") && d.m.proposed, "directions 36 and 55 apart: warns (%s)", d.m.warn);
    MeasRun e = runMeasure(36, 39, 0.95f, 0);
    CHECK(e.m.ph == MotorMeasure::DONE && !e.m.warn[0], "36 and 39: no warning");
    MeasRun x = runMeasure(36, 36, 0.95f, 0, 13, 1, 2500);
    CHECK(x.m.ph == MotorMeasure::FAILED && strstr(x.m.msg, "stopped: x") && !x.m.proposed, "x at 2.5 s: %s, nothing proposed", x.m.msg);
    MeasRun st = runMeasure(36, 36, 0.95f, 0, 13, 1, -1, 3000);
    CHECK(st.m.ph == MotorMeasure::FAILED && !st.m.proposed, "the wheel seized at 3 s: %s", st.m.msg);
  }
  { // never runs on after it ended: step after DONE asks for duty 0
    MeasRun r = runMeasure(36, 36, 0.95f, 0);
    MeasOut o = r.m.step(r.ms + 10, 0);
    CHECK(o.duty == 0 && !o.brake && !r.m.running(), "after the end: duty 0, no brake");
  }
}

// ---- the handover and the channel line, on the simulated radio (ibus.h, drivectl.h, nodeiface.h as readIbus uses them)
struct HoSim : RxSim {
  Handover ho; int changes = 0; uint32_t wdStops = 0; uint16_t sw = 1000;
  HoSim() { c.ibus_auto = 6; ch[5] = 1000; c.brake_mode = 1; d.cfg.brakeMode = 1; }   // brake_mode stop: the default
  void stepHo() {                                           // RxSim::step with the handover, as readIbus
    ms += 7; us += 7000;
    ch[c.ibus_auto ? c.ibus_auto - 1 : 5] = sw;
    if (sending) frame();
    int used[6] = {c.ibus_thr, c.ibus_steer, c.ibus_brake, c.ibus_enable, c.ibus_range, c.ibus_auto};
    float thr = ibusNorm(p.chan(c.ibus_thr), c.ibus_dead_us), steer = ibusNorm(p.chan(c.ibus_steer), c.ibus_dead_us);
    bool neutral = thr == 0 && steer == 0, motion = !neutral || (ho.src == SRC_RADIO && fabsf(d.vt) > 1e-4f);
    link = ibusLinkCheck(have, ms - lastGoodMs, (uint32_t)c.ibus_timeout_ms, p.badRun, (uint32_t)c.ibus_bad_run,
                         ibusFlagLost(p, c.ibus_flag_lost != 0), ibusFailsafe(p, used, 6, c.ibus_fs_lo, c.ibus_fs_hi), fz, ms,
                         (uint32_t)c.ibus_frozen_ms, motion, neutral);
    DriveIn in; in.valid = link == IBL_OK; in.why = link == IBL_FROZEN ? "signal lost (frozen)" : "no valid iBUS frame for 210 ms";
    in.cmd = ibusMix(thr, steer, c.ibus_steer_gain, false);
    driveInIbus(in, c.ibus_brake, c.ibus_brake ? p.chan(c.ibus_brake) : 0, c.ibus_enable, p.chan(c.ibus_enable), c.ibus_sw_on_us);
    in.range = c.ibus_range ? ibusRangeShare(ibusRangePos(p.chan(c.ibus_range)), c.range_lo, c.range_mid) : 1.0f;   // as readIbus
    int chg = handoverApply(ho, in, c.ibus_auto, c.ibus_auto ? p.chan(c.ibus_auto) : 0, c.ibus_sw_on_us, c.speed_max, ms);
    if (chg) changes++;
    if (ho.stale(ms, fabsf(d.vt) > 1e-4f)) { d.fault("watchdog", ms); ho.dropV(); wdStops++; }
    DriveOut o = d.step(in, (float)(wh.v / 328.0), 0.007f, ms);
    ho.afterStep(d.armed);
    float duty = o.run && o.vt != 0 ? (o.vt > 0 ? 1 : -1) * (0.95f + fabsf(o.vt) * 328 / 36) : 0;
    for (int k = 0; k < 7; k++) wh.step(duty, o.brake, 0.001f);
    if (wasArmed && !d.armed) log.note(stopCodeFor(d.disarmWhy));
    wasArmed = d.armed;
    log.update(d.armed || o.run);
  }
  void runHo(int ms_) { for (int i = 0; i < ms_ / 7; i++) stepHo(); }
  void runFed(int ms_, float v, bool sendV = true) {        // the PC sends v every 100 ms
    for (int i = 0; i < ms_ / 7; i++) { if (sendV && ms % 100 < 7) ho.takeV(v, ms); stepHo(); }
  }
  double tps() const { return wh.v / 328.0; }
};
static void testHandover89() {
  { // ibus_auto 0: v refused, the sticks drive, src stays radio whatever channel 6 says
    HoSim s; s.c.ibus_auto = 0; s.jitter = true; s.runHo(300); s.sw = 2000; s.runHo(200);
    CHECK(s.ho.src == SRC_RADIO && !s.ho.takeV(0.5f, s.ms) && s.changes == 0, "ibus_auto 0: source radio, v refused, no change");
    s.ch[1] = 1800; s.runHo(3000);
    CHECK(s.d.armed && s.tps() > 0.3, "ibus_auto 0: the stick drives (%.2f turns/s), as v2.10b", s.tps());
  }
  HoSim s; s.jitter = true; s.runHo(300);
  CHECK(s.d.armed && s.ho.src == SRC_RADIO, "switch off: radio, armed at neutral");
  CHECK(!s.ho.takeV(0.5f, s.ms), "switch off: v refused (src=radio)");
  s.ch[1] = 1800; s.runHo(3000);
  float radio = (float)s.tps();
  CHECK(s.d.armed && radio > 0.3f, "switch off: the stick drives (%.2f turns/s)", radio);
  uint32_t n0 = s.log.count;
  s.sw = 2000; s.runHo(50);
  CHECK(s.ho.src == SRC_USB && !s.d.armed && s.log.count == n0 + 1 && s.log.last == STOP_HANDOVER,
        "switch on while driving: a stop with code %d (18)", s.log.last);
  s.runHo(3000);
  CHECK(s.d.armed && fabs(s.tps()) < 0.02 && s.d.vt == 0, "to USB with no fresh v: target 0, the wheel stops (%.3f turns/s), the stick (still at 0.6) ignored", s.tps());
  s.runFed(3000, 0.5f);
  CHECK(s.d.armed && NEAR(s.tps(), 0.5, 0.03), "v 0.5 every 100 ms: the wheel follows at %.3f turns/s", s.tps());
  s.runFed(3000, -0.3f);
  CHECK(NEAR(s.tps(), -0.3, 0.03), "v -0.3: %.3f turns/s (wire sign)", s.tps());
  s.runFed(4000, 2.5f);
  CHECK(NEAR(s.tps(), 1.0, 0.04), "v 2.5 with speed_max 1: limited to %.3f turns/s", s.tps());
  { // the stick is ignored for speed in USB; frozen does not trip on an idle transmitter while USB drives
    HoSim u; u.jitter = false; u.sw = 2000; u.runHo(300); u.runFed(8000, 0.4f);
    CHECK(u.d.armed && NEAR(u.tps(), 0.4, 0.03) && u.fz.ageMs(u.ms) > 7000, "USB drives 8 s with the transmitter untouched (frames the same %lu ms): no frozen stop",
          (unsigned long)u.fz.ageMs(u.ms));
  }
  { // enable off stops; the brake channel brakes; transmitter off stops; the lost-link mark stops
    HoSim e; e.jitter = true; e.sw = 2000; e.runHo(300); e.runFed(2000, 0.5f);
    e.ch[4] = 1000; e.runFed(100, 0.5f);
    CHECK(!e.d.armed && e.log.last == STOP_ENABLE_OFF, "USB: enable off stops (code %d)", e.log.last);
    e.runFed(2000, 0.5f); CHECK(fabs(e.tps()) < 0.05, "and it stays stopped while enable is off (%.3f)", e.tps());
    e.ch[4] = 2000; e.runFed(2000, 0.5f);
    CHECK(e.d.armed && NEAR(e.tps(), 0.5, 0.05), "enable on again: armed at 0, then drives on the next v (%.2f)", e.tps());
    HoSim q; q.jitter = true; q.sw = 2000; q.runHo(300); q.runFed(2000, 0.5f);
    q.ch[4] = 1000; q.runFed(100, 0.5f); q.ch[4] = 2000; q.runHo(1500);
    CHECK(q.d.armed && fabs(q.tps()) < 0.02 && !q.ho.haveV, "enable on again with no v since: armed at 0, the old v gone (%.3f)", q.tps());
    HoSim b; b.jitter = true; b.c.ibus_brake = 7; b.ch[6] = 1000; b.sw = 2000; b.runHo(300); b.runFed(2000, 0.5f);
    b.ch[6] = 2000; b.runFed(300, 0.5f);
    CHECK(fabs(b.tps()) < 0.05, "USB: the brake channel brakes (%.3f turns/s after 0.3 s)", b.tps());
    HoSim t; t.jitter = true; t.sw = 2000; t.runHo(300); t.runFed(2000, 0.5f);
    t.sending = false; t.runFed(300, 0.5f);
    CHECK(!t.d.armed && t.log.last == STOP_INPUT_LOST && t.rx() == RX_LOST, "USB: transmitter off (frames stop) stops, code %d", t.log.last);
    HoSim f; f.jitter = true; f.sw = 2000; f.runHo(300); f.runFed(2000, 0.5f);
    f.mark = true; f.runFed(100, 0.5f);
    CHECK(!f.d.armed && f.log.last == STOP_INPUT_LOST, "USB: the FS-A8S lost-link mark stops, code %d", f.log.last);
    CHECK(f.ho.src == SRC_USB, "the source is not flipped while the link is lost");
  }
  { // the 1 s watchdog: v stops, the wheel stops at 1 s; a later v drives again
    HoSim w; w.jitter = true; w.sw = 2000; w.runHo(300); w.runFed(2000, 0.5f);
    uint32_t t0 = w.ms, stopAt = 0;
    for (int i = 0; i < 300 && !stopAt; i++) { w.stepHo(); if (w.wdStops) stopAt = w.ms; }
    uint32_t lastV = t0 - (t0 % 100);
    CHECK(stopAt && stopAt - w.ho.fedMs > 1000 && stopAt - lastV <= 1110 && w.log.last == STOP_WATCHDOG,
          "no v: stopped %lu ms after the last v (code %d)", (unsigned long)(stopAt - w.ho.fedMs), w.log.last);
    w.runHo(2000); CHECK(fabs(w.tps()) < 0.05 && !w.ho.haveV, "the v is dropped; the wheel stops");
    w.runFed(2000, 0.3f); CHECK(NEAR(w.tps(), 0.3, 0.03), "a new v drives again (%.2f)", w.tps());
    HoSim k; k.jitter = true; k.sw = 2000; k.runHo(300); k.runFed(500, 0.0f); uint32_t n = k.log.count; k.runHo(3000);
    CHECK(k.wdStops == 0 && k.log.count == n, "v 0 then silence: no watchdog stop at rest");
  }
  { // an older v does not carry over: sent, then the switch off and on again
    HoSim o; o.jitter = true; o.sw = 2000; o.runHo(300); o.runFed(2000, 0.5f);
    o.sw = 1000; o.runHo(100); o.sw = 2000; o.runHo(2000);
    CHECK(!o.ho.haveV && fabs(o.tps()) < 0.05, "switch off and on: the v from before is gone, target 0 until a new one (%.3f)", o.tps());
  }
  { // back to the radio: a stop; with the stick off neutral nothing moves until it has been at neutral
    HoSim r; r.jitter = true; r.sw = 2000; r.runHo(300); r.runFed(2000, 0.5f);
    r.ch[1] = 1800; r.runFed(500, 0.5f);
    uint32_t n = r.log.count;
    r.sw = 1000; r.runHo(50);
    CHECK(r.ho.src == SRC_RADIO && !r.d.armed && r.log.count == n + 1 && r.log.last == STOP_HANDOVER, "switch back with the stick at 0.6: a stop, code %d", r.log.last);
    r.runHo(3000);
    CHECK(!r.d.armed && fabs(r.tps()) < 0.05, "the stick off neutral does nothing (safe start; %.3f)", r.tps());
    r.ch[1] = 1500; r.runHo(100); CHECK(r.d.armed, "the stick to neutral arms");
    r.ch[1] = 1700; r.runHo(3000); CHECK(r.tps() > 0.25, "then the stick drives (%.2f)", r.tps());
    CHECK(!r.ho.takeV(0.5f, r.ms), "and v is refused again");
  }
  { // at rest: a switch change while armed at neutral is still a safe start (counted), never moves the wheel
    HoSim z; z.jitter = true; z.runHo(300); uint32_t n = z.log.count;
    z.sw = 2000; z.runHo(1000); z.sw = 1000; z.runHo(1000);   // brake_mode stop: 500 ms of brake, then armed again
    CHECK(z.changes == 2 && z.log.count == n + 2 && z.log.last == STOP_HANDOVER && fabs(z.tps()) < 0.01 && z.d.armed,
          "two flips at rest: %d changes, %lu stops (code %d), wheel %.3f, armed %d", z.changes, (unsigned long)(z.log.count - n), z.log.last, z.tps(), z.d.armed);
  }
  // the R tail and the channel line
  char b[200];
  formatDriveTail(b, sizeof b, 2, 0.5f, true, true, "run", RX_OK, 12, SRC_USB);
  CHECK(!strcmp(b, " vt=+0.500 en=1 arm=1 ph=run rx=ok rxsame=12 src=usb"), "R tail, radio mode, USB drives: '%s'", b);
  formatDriveTail(b, sizeof b, 2, 0, true, true, "idle", RX_SAME, 2000, SRC_RADIO);
  CHECK(!strcmp(b, " vt=+0.000 en=1 arm=1 ph=idle rx=same rxsame=2000 src=radio"), "R tail, radio: '%s'", b);
  formatDriveTail(b, sizeof b, 0, 0, false, false, "idle", RX_NA, 0, SRC_USB);
  CHECK(!strcmp(b, " vt=+0.000 en=- arm=- ph=- rx=- rxsame=- src=-"), "R tail, serial: '%s'", b);
  formatDriveTail(b, sizeof b, 1, 0, true, true, "idle", RX_NA, 0);
  CHECK(!strcmp(b, " vt=+0.000 en=1 arm=1 ph=idle rx=- rxsame=- src=-"), "R tail, pot: '%s'", b);
  uint16_t chv[IBUS_NCH] = {1500, 1500, 1000, 1500, 2000, 1000, 1500, 1500, 1500, 1500, 1500, 1500, 1500, 1532};
  int k = formatChanLine(b, sizeof b, 41200, RX_OK, chv, IBUS_NCH);
  CHECK(!strcmp(b, "C ms=41200 rx=ok ch=1500,1500,1000,1500,2000,1000,1500,1500,1500,1500,1500,1500,1500,1532") && k == (int)strlen(b),
        "channel line: '%s'", b);
  printf("  v2.11 channel line (host build): %s\n", b);
  uint16_t z0[IBUS_NCH] = {0};
  formatChanLine(b, sizeof b, 0, RX_NONE, z0, IBUS_NCH);
  CHECK(!strcmp(b, "C ms=0 rx=none ch=0,0,0,0,0,0,0,0,0,0,0,0,0,0"), "before the first frame: '%s'", b);
  CHECK(stopCodeFor("handover to USB") == STOP_HANDOVER && stopCodeFor("handover to the radio") == 18 &&
        stopCodeFor("motor measure: never turned in DIR F up to 5.0 %") == STOP_MEASURE && stopCodeFor("motor measure stopped by a command") == STOP_COMMAND,
        "stop codes 18 (handover) and 19 (motor measure finding); a command stopping it is 3");
}

// ---- Task 90: the saved cap and the cap in force (fix 2); the range switch governs USB v (fix 6)
static void testCap90() {
  float h = 0;
  CHECK(capAtBoot(20, false, 13, &h) == 13 && h == 20, "locked, 20 saved: 13 in force, 20 remembered (held from %.1f)", h);
  CHECK(capToSave(13, h) == 20, "a save while held writes the saved 20, not the 13 in force");
  CHECK(capAtBoot(20, true, 13, &h) == 20 && h == -1, "unlocked, 20 saved: 20 in force, nothing held");
  CHECK(capAtBoot(10, false, 13, &h) == 10 && h == -1 && capToSave(10, h) == 10, "locked, 10 saved: 10, nothing held");
  CHECK(capAtBoot(13, false, 13, &h) == 13 && h == -1, "locked, 13 saved: 13, nothing held");
  CHECK(capAtBoot(250, true, 13, &h) == 100 && capAtBoot(-4, false, 13, &h) == 0 && capAtBoot(NAN, false, 13, &h) == 0, "out-of-range saved caps: 0..100");
  { // Task 89's trap, now gone: locked with 20 saved, any save, then unlock on and a save: the next boot gives 20
    NodeCfg c; cfgDefaults(c); c.cap = 20; c.unlock = 0;
    float held = -1, inForce = capAtBoot(c.cap, c.unlock != 0, 13, &held);
    c.kp = 2.0f; c.cap = capToSave(inForce, held);                      // a save of something else while held
    CHECK(inForce == 13 && c.cap == 20, "locked boot: 13 in force; saving another setting keeps 20 in the file (%.1f)", c.cap);
    c.unlock = 1; c.cap = capToSave(inForce, held);                     // unlock on, saved; nothing retyped
    float next = capAtBoot(c.cap, c.unlock != 0, 13, &held);
    CHECK(next == 20 && held == -1, "unlock on and saved: the next boot gives the saved 20 (%.1f)", next);
    c.unlock = 0; next = capAtBoot(c.cap, false, 13, &held);
    CHECK(next == 13 && held == 20, "unlock off again: the boot holds 13, the 20 still saved");
    held = -1; c.cap = capToSave(9, held);                              // the cap set by hand ends the hold
    CHECK(c.cap == 9, "a cap set by hand (hold ended) is what a save writes (%.1f)", c.cap);
    NodeCfg f; cfgDefaults(f);
    CHECK(f.cap == 13 && !f.unlock && capAtBoot(f.cap, f.unlock != 0, 13, &held) == 13 && held == -1, "factory settings: cap 13, locked, nothing held");
  }
}
static void testRange90() {
  auto rig = [](int rangeUs) { HoSim s; s.jitter = true; s.c.speed_max = 2; s.d.cfg.speedMax = 2; s.c.ibus_range = 8; s.ch[7] = (uint16_t)rangeUs;
                               s.sw = 2000; s.runHo(300); return s; };
  { HoSim s = rig(1000); s.runFed(5000, 1.5f);
    CHECK(s.d.armed && NEAR(s.tps(), 0.66, 0.04) && NEAR(s.d.vt, 0.66, 0.01), "range low (0.33 of 2): v 1.5 held to %.3f turns/s, target %.3f", s.tps(), s.d.vt);
    s.runFed(4000, -1.5f); CHECK(NEAR(s.tps(), -0.66, 0.04), "range low: v -1.5 held to %.3f", s.tps());
    s.runFed(4000, 0.3f); CHECK(NEAR(s.tps(), 0.3, 0.03), "range low: v 0.3 is 0.3 (%.3f): clamped, not scaled", s.tps()); }
  { HoSim s = rig(1500); s.runFed(5000, 1.5f);
    CHECK(NEAR(s.tps(), 1.32, 0.05), "range middle (0.66 of 2): v 1.5 held to %.3f", s.tps()); }
  { HoSim s = rig(2000); s.runFed(5000, 1.5f);
    CHECK(NEAR(s.tps(), 1.5, 0.05), "range high: v 1.5 is 1.5 (%.3f)", s.tps());
    uint32_t n = s.log.count; s.ch[7] = 1000; s.runFed(4000, 1.5f);
    CHECK(s.d.armed && s.log.count == n && NEAR(s.tps(), 0.66, 0.04), "range to low while driving: slows to %.3f, no stop", s.tps());
    s.ch[7] = 2000; s.runFed(4000, 1.5f); CHECK(NEAR(s.tps(), 1.5, 0.05), "and back to high: %.3f", s.tps()); }
  { HoSim s; s.jitter = true; s.c.speed_max = 2; s.d.cfg.speedMax = 2; s.ch[7] = 1000; s.sw = 2000; s.runHo(300); s.runFed(5000, 1.5f);
    CHECK(NEAR(s.tps(), 1.5, 0.05), "no range channel: only speed_max (v 1.5 of 2 gives %.3f; channel 8 at low ignored)", s.tps());
    s.runFed(5000, 2.6f); CHECK(NEAR(s.tps(), 2.0, 0.06), "no range channel: v 2.6 held to speed_max 2 (%.3f)", s.tps()); }
  { HoSim s = rig(1000); s.sw = 1000; s.runHo(300); s.ch[1] = 2000; s.runHo(100); s.ch[1] = 1500; s.runHo(300); s.ch[1] = 2000; s.runHo(5000);
    CHECK(NEAR(s.tps(), 0.66, 0.05), "the radio itself in range low: as before (%.3f)", s.tps()); }
}

// ---------------------------------------------------------------- Task 91: the speed estimate
// v2.11's estimate as it was (for the comparison printed below): age unsigned, bound at once past the mean interval
static float oldEst(const SpeedEst &e, uint32_t nowUs) {
  if (e.n < 2) return 0;
  const SpeedEst::Snap &n0 = e.snaps[(e.head - 1) & 63];
  if (nowUs - n0.t > 400000UL) return 0;
  int use = -1;
  for (int k = 1; k < e.n; k++) {
    const SpeedEst::Snap &s = e.snaps[(e.head - 1 - k) & 63];
    uint32_t span = n0.t - s.t; if (span > 300000UL) break;
    use = k; int dp = abs((int)(n0.p - s.p));
    if ((span >= 10000UL && dp >= 8) || (span >= 100000UL && dp >= 2)) break;
  }
  if (use < 0) return 0;
  const SpeedEst::Snap &s = e.snaps[(e.head - 1 - use) & 63];
  uint32_t span = n0.t - s.t; int dp = (int)(n0.p - s.p);
  if (span == 0 || dp == 0) return 0;
  float v = dp * 1e6f / (float)span;
  uint32_t age = nowUs - n0.t; float perCount = (float)span / (float)abs(dp);
  if ((float)age > perCount) { float b = 1e6f / (float)age; if (fabsf(v) > b) v = v > 0 ? b : -b; }
  return v;
}
// A wheel at tps turns/s (328 counts/turn), edges unevenly spaced as on motor B: per cycle of 4 counts the gaps are
// 1.2, 1.0, 1.2, 0.6 x the mean, each with +-25 % jitter. The loop ticks every 5 ms; the edge time it reads may be up
// to 40 us after the tick's clock (the race). New order: the clock read after the edge time.
struct EstRun { int n = 0, zeros = 0, low = 0, oldZeros = 0, oldLow = 0; double sum = 0, oldSum = 0; };
static EstRun estRun91(float tps, uint32_t seed, float runS = 4.0f) {
  EstRun r; SpeedEst e;
  double mean = 1e6 / (tps * 328.0), tEdge = 1000.0; int32_t pos = 0; int ph = 0;
  static const double pat[4] = {1.2, 1.0, 1.2, 0.6};
  uint32_t rnd = seed;
  auto urand = [&]() { rnd = rnd * 1664525u + 1013904223u; return (rnd >> 8) / 16777216.0; };
  double nextEdge = tEdge + mean * pat[0] * (0.75 + 0.5 * urand());
  for (uint32_t T = 5000; T < (uint32_t)(runS * 1e6); T += 5000) {
    uint32_t d = (uint32_t)(urand() * 40);                // the edge time is read d us after the clock
    while (nextEdge <= T + d) { pos++; tEdge = nextEdge; ph = (ph + 1) & 3; nextEdge = tEdge + mean * pat[ph] * (0.75 + 0.5 * urand()); }
    uint32_t te = (uint32_t)tEdge;
    if (e.moved(pos)) e.push(pos, te);
    if (T < 500000) continue;                              // warm-up
    float w, vNew = e.est(T + d + 2, w), vOld = oldEst(e, T);
    double truth = tps * 328.0;
    r.n++; r.sum += vNew / truth - 1; r.oldSum += vOld / truth - 1;
    if (vNew == 0) r.zeros++;
    if (vOld == 0) r.oldZeros++;
    if (vNew < 0.85 * truth) r.low++;
    if (vOld < 0.85 * truth) r.oldLow++;
  }
  return r;
}
static void testEst91() {
  const float sp[3] = {3, 8, 16};
  for (int i = 0; i < 3; i++) {
    EstRun r = estRun91(sp[i], 12345u + i);
    printf("  est %4.1f turns/s: %d readings | v2.11: %d zero, %d under 85 %%, mean %+.2f %% | v2.12: %d zero, %d under 85 %%, mean %+.2f %%\n",
           sp[i], r.n, r.oldZeros, r.oldLow, 100 * r.oldSum / r.n, r.zeros, r.low, 100 * r.sum / r.n);
    CHECK(r.zeros == 0, "%.0f turns/s: no zero readings (%d)", sp[i], r.zeros);
    CHECK(r.low * 100 < r.n, "%.0f turns/s: under 1 %% of readings below 85 %% (%d; the window's own scatter)", sp[i], r.low);
    CHECK(fabs(r.sum / r.n) < 0.005, "%.0f turns/s: mean error %+.3f %% near zero", sp[i], 100 * r.sum / r.n);
    CHECK(r.oldZeros > 0 || r.oldLow > 0, "%.0f turns/s: the old estimate shows the fault in this model", sp[i]);
  }
  // an edge newer than the clock: age 0, not 71 minutes
  SpeedEst e; float w;
  for (int k = 0; k < 20; k++) e.push(k, 10000 + k * 300);
  CHECK(e.est(10000 + 19 * 300 - 25, w) > 3000, "edge 25 us after the clock: still reads the speed (%.0f)", e.est(10000 + 19 * 300 - 25, w));
  // a wheel that stops: reads down to 0 by 1 count / age, below "still" (0.05 turns/s = 16.4 counts/s) as before
  SpeedEst f; for (int k = 0; k < 64; k++) f.push(k, 1000 + k * 3049);       // 1 turn/s
  uint32_t last = 1000 + 63 * 3049;
  CHECK(f.est(last + 5000, w) > 320, "1 turn/s, 5 ms after the last edge: still full speed");
  CHECK(f.est(last + 20000, w) <= 50.1f, "20 ms with no edge: bounded to 1 count / age (%.1f)", f.est(last + 20000, w));
  CHECK(f.est(last + 62000, w) < 16.4f, "62 ms with no edge: under the still speed (%.1f)", f.est(last + 62000, w));
  CHECK(f.est(last + 401000, w) == 0, "401 ms with no edge: 0");
  // slow wheel 0.1 turns/s: the bound waits for 3 x the interval
  SpeedEst g; for (int k = 0; k < 10; k++) g.push(k, 1000 + k * 30488);
  uint32_t gl = 1000 + 9 * 30488;
  CHECK(NEAR(g.est(gl + 50000, w), 32.8, 0.5), "0.1 turns/s, a gap of 1.6 x the interval: not clipped (%.1f)", g.est(gl + 50000, w));
  CHECK(g.est(gl + 100000, w) <= 10.01f, "0.1 turns/s, a gap of 3.3 x: bounded (%.1f)", g.est(gl + 100000, w));
}

// ---------------------------------------------------------------- Task 91: the runaway rule
// A logged L line (every 4 ticks): target, speed, window ms, signed output; replayed as 4 ticks each.
struct LLine { float tg, v, w, u; };
// vlim as the firmware forms it: 3 x the target, or for 1.5 s after a step down the old target or speed (v2.11: the
// latest step's), at least 0.15 turns/s. lim > 0 forces the limit the fault line printed.
static int replay91(const LLine *L, int nl, float lastV, float lastW, float lastU, float lastLim, int lastTicks,
                    bool *oldTripped, char *newRule) {
  LoopGuard g; RunawayOld o; *oldTripped = false; *newRule = 0;
  float prevTg = 0, vprev = 0; int sinceStep = 1000;
  for (int i = 0; i <= nl; i++) {
    bool last = i == nl;
    float tg = last ? 0 : L[i].tg, v = last ? lastV : L[i].v, w = last ? lastW : L[i].w, u = last ? lastU : L[i].u;
    if (fabsf(tg) < fabsf(prevTg)) { vprev = fabsf(prevTg) > fabsf(v) ? fabsf(prevTg) : fabsf(v); sinceStep = 0; }
    prevTg = tg;
    for (int k = 0; k < (last ? lastTicks : 4); k++) {
      float vref = fabsf(tg); if (sinceStep < 300 && vprev > vref) vref = vprev;
      float vlim = 3 * vref; if (vlim < 49.2f) vlim = 49.2f;
      if (last && lastLim > 0) vlim = lastLim;
      int counts = (int)(fabsf(v) * w / 1000 + 0.5f);
      if (last && lastW < 0) counts = (int)-lastW;
      if (o.step(v, vlim)) *oldTripped = true;
      char r = g.step(v, counts, vlim, u);
      if (r && !*newRule) *newRule = r;
      sinceStep++;
    }
  }
  return 0;
}
static void testRunaway91() {
  bool ot; char nr;
  // 1. 09:08:55, crawl reversal: the wheel lurched 2 counts at the start (-59 counts/s on 2 counts, limit 49)
  const LLine t1[] = {{-6.6f, 0, 0, -1.05f}, {-8.7f, 0, 0, -1.10f}, {-9.8f, 0, 0, -1.14f}};
  replay91(t1, 3, -59, -2, -1.2f, 49, 3, &ot, &nr);
  CHECK(ot && !nr, "Task 90 trip 1 (crawl start, 2-count lurch): old rule trips %d, new %c", ot, nr ? nr : '-');
  // 2. 09:16:23, quick slow-down from 1305 counts/s; the loop's own reverse push left the wheel at +96 (limit 59)
  const LLine t2[] = {{-1236.4f, -1305.8f, 14, -19.95f}, {-1133.8f, -1271.5f, 14, -17.88f}, {-1036.1f, -1260.4f, 11, -15.75f},
                      {-926.8f, -1118.6f, 13, -14.0f}, {-823.1f, -1200.8f, 14, -11.11f}, {-720.6f, -1145.6f, 11, -8.77f},
                      {-637.9f, -1143.2f, 14, -6.58f}, {-527.7f, -780.6f, 13, -5.37f}, {-417.5f, -1030.8f, 15, -1.28f},
                      {-307.2f, -806.0f, 14, 2.51f}, {-216.8f, -372.6f, 21, 2.72f}, {-106.7f, -218.6f, 55, 2.0f},
                      {-4.3f, -140.3f, 78, 4.5f}, {20.6f, -76.4f, 105, 1.77f}, {0.0f, 76.6f, 104, 0}};
  replay91(t2, 15, 96, 104, 0, 59, 3, &ot, &nr);
  CHECK(ot && !nr, "Task 90 trip 2 (quick slow-down, reverse kick): old rule trips %d, new %c", ot, nr ? nr : '-');
  // 3. 09:16:47, quick slow-down from 449 counts/s, coasting at drive 0 (-125 counts/s, limit 90)
  const LLine t3[] = {{-339.8f, -342.8f, 23, -6.98f}, {-376.5f, -380.6f, 21, -7.54f}, {-413.3f, -423.4f, 21, -7.99f},
                      {-334.5f, -448.7f, 20, -6.01f}, {-224.3f, -434.3f, 21, -3.52f}, {-114.0f, -414.3f, 22, -1.06f},
                      {-3.8f, -359.8f, 22, 3.13f}, {28.8f, -80.6f, 33, 2.05f}, {0.0f, -125.0f, 72, 0}};
  replay91(t3, 9, -125, 72, 0, 90, 3, &ot, &nr);
  CHECK(ot && !nr, "Task 90 trip 3 (quick slow-down, coasting): old rule trips %d, new %c", ot, nr ? nr : '-');

  // Real runaways on the simulated wheel (motor B-like: 64 counts/s per %, d0 0.9), the loop simplified to its
  // feed-forward + PI (kv 5.1, kp 1.45, ki 22.3; 328 counts/turn; cap 13 %). Both rules see the same speeds; the
  // estimate's counts from the wheel's movement over the last 100 ms (at most 8, as the window).
  struct Case { const char *name; int kind; float tgt; };
  const Case cs[] = {{"encoder sign reversed, target 0.33 turns/s", 0, 108.2f}, {"encoder sign reversed, crawl 0.05", 0, 16.4f},
                     {"loop feeding itself (speed adds drive)", 1, 108.2f}, {"controller drives at duty 0 (gaining)", 2, 0},
                     {"controller holds 2 turns/s at duty 0", 3, 0}};
  for (const Case &c : cs) {
    SimWheel w; w.gain = 64; w.d0 = 0.9f; w.tauDrive = 0.15f;
    LoopGuard g; RunawayOld o; float I = 0; int tOld = -1, tNew = -1; char rule = 0;
    double posHist[40] = {0};
    if (c.kind == 3) w.v = 656;
    for (int k = 0; k < 40; k++) g.idle(c.kind == 3 ? 656.0f : 0.0f);   // the loop off before: history only
    for (int k = 0; k < 400 && (tOld < 0 || tNew < 0); k++) {
      float vtrue = (float)w.v, vm = c.kind == 0 ? -vtrue : vtrue;
      float out = 0;
      if (c.kind == 0 || c.kind == 1) {
        float e = (c.tgt - (c.kind == 1 ? -vm : vm)) / 328.0f;   // kind 1: the loop sees speed with the wrong sign in its error
        I += 22.3f * e * 0.005f; if (I > 12) I = 12; if (I < -12) I = -12;
        float u = 5.1f * c.tgt / 328.0f + 1.45f * e + I;
        out = (u > 0 ? 1 : -1) * (0.9f + fabsf(u)); if (fabsf(u) < 0.05f) out = 0;
        if (out > 13) out = 13; if (out < -13) out = -13;
      }
      float sd = out;
      if (c.kind == 0) sd = out;                     // the wheel follows the drive; the count runs backwards
      if (c.kind == 2) { sd = 6; out = 0; }          // the controller drives 6 % whatever the node says (0)
      if (c.kind == 3) { sd = 0; out = 0; w.v = 656; }
      w.step(sd, false, 0.005f);
      if (c.kind == 3) w.v = 656;
      for (int i = 39; i > 0; i--) posHist[i] = posHist[i - 1];
      posHist[0] = w.pos;
      int counts = (int)fabs(posHist[0] - posHist[19]); if (counts > 8) counts = 8;
      float vlim = 3 * fabsf(c.tgt); if (vlim < 49.2f) vlim = 49.2f;
      if (tOld < 0 && o.step(vm, vlim)) tOld = k;
      char r = g.step(vm, counts, vlim, c.kind == 0 ? out : out);
      if (tNew < 0 && r) { tNew = k; rule = r; }
    }
    printf("  runaway: %-44s old rule trips at %4d ms, new at %4d ms (rule %c)\n", c.name, tOld * 5, tNew * 5, rule ? rule : '-');
    CHECK(tNew >= 0, "%s: the new rule trips", c.name);
    if (c.kind <= 1) CHECK(tNew >= 0 && tOld >= 0 && tNew <= tOld + 2, "%s: as fast as the old rule, at most 10 ms later (old %d ms, new %d ms)", c.name, tOld * 5, tNew * 5);
    else if (c.kind == 2) CHECK(tNew >= 0 && tNew * 5 <= 100, "%s: within 100 ms (%d ms; the old rule %d ms)", c.name, tNew * 5, tOld * 5);
    else CHECK(tNew >= 0 && tNew * 5 <= 420, "%s: within 420 ms (%d ms; the old rule %d ms)", c.name, tNew * 5, tOld * 5);
  }
  // Task 91 Part 3 (v2.12-t91 on the bench, the stick rocked by hand in the low and middle ranges): two trips, each
  // shortly after the loop had pushed the wheel its way. Replayed after 60 idle ticks (the loop was off before):
  // lag 0 = the v2.12 rule (must reproduce the trip), lag 60 = v2.12a (must not trip).
  auto replayA = [](const LLine *L, int nl, float lastV, float lastW, float lastU, float lim, int lag) -> char {
    LoopGuard g; g.lag = lag;
    for (int k = 0; k < 60; k++) g.idle(0);
    char rule = 0;
    float prevTg = 0, vprev = 0; int sinceStep = 1000;              // the limit as the firmware forms it (replay91)
    for (int i = 0; i <= nl && !rule; i++) {
      bool last = i == nl;
      float tg = last ? 0 : L[i].tg, v = last ? lastV : L[i].v, w = last ? lastW : L[i].w, u = last ? lastU : L[i].u;
      if (fabsf(tg) < fabsf(prevTg)) { vprev = fabsf(prevTg) > fabsf(v) ? fabsf(prevTg) : fabsf(v); sinceStep = 0; }
      prevTg = tg;
      for (int k = 0; k < (last ? 3 : 4) && !rule; k++) {
        float vref = fabsf(tg); if (sinceStep < 300 && vprev > vref) vref = vprev;
        float vlim = 3 * vref; if (vlim < 49.2f) vlim = 49.2f;
        if (last) vlim = lim;                                       // the limit the fault line printed
        int counts = (int)(fabsf(v) * w / 1000 + 0.5f);
        rule = g.step(v, counts, vlim, u);
        sinceStep++;
      }
    }
    return rule;
  };
  // 4. 10:45:29.6: rocking the stick (from a steady -2.4 turns/s at 10:45:28.80); +56 counts/s (limit 49) one tick
  //    after the loop's last push that way
  const LLine t4[] = {{-796.4f, -763.7f, 14, -13.81f}, {-762.2f, -789.1f, 11, -12.87f}, {-683.6f, -842.1f, 13, -10.87f},
                      {-569.2f, -759.1f, 13, -8.72f}, {-458.8f, -794.4f, 14, -5.98f}, {-348.3f, -709.9f, 14, -3.69f},
                      {-237.8f, -644.5f, 14, -1.21f}, {-127.3f, -535.3f, 15, 2.96f}, {-16.8f, -318.5f, 28, 4.66f},
                      {29.1f, -167.6f, 60, 2.44f}, {0, -110.7f, 90, 0}, {-20.8f, 150.5f, 53, -2.16f}, {-51.0f, 125.6f, 72, -2.89f}, {-78.6f, 82.5f, 97, -3.47f},
                      {-112.7f, 36.7f, 109, -4.16f}, {-149.4f, -95.9f, 83, -4.44f}, {-99.1f, -205.1f, 39, -2.58f},
                      {-12.3f, -213.3f, 38, 0}, {27.5f, -193.9f, 41, 2.54f}, {55.0f, -152.0f, 53, 3.20f},
                      {65.6f, -84.5f, 95, 3.35f}, {0, -17.8f, 112, 0}, {0, 143.5f, 56, 0}, {-36.7f, 135.7f, 59, -2.46f},
                      {-49.2f, 84.9f, 94, -2.70f}, {0, 28.8f, 104, 0}, {0, 16.8f, 119, 0}, {29.3f, -29.3f, 102, 1.68f},
                      {66.0f, -29.3f, 102, 2.52f}, {51.9f, -15.8f, 126, 2.30f}};
  char r4o = replayA(t4, 30, 56.3f, 107, 0, 49, 0), r4n = replayA(t4, 30, 56.3f, 107, 0, 49, LoopGuard::LAG_TICKS);
  CHECK(r4o == 'B' && r4n == 0, "Task 91 trip 4 (rocking, gaining 30 ms after a push its way): v2.12 rule %c, v2.12a %c", r4o ? r4o : '-', r4n ? r4n : '-');
  // 5. 10:45:40.0: a push to -1.4 turns/s, let go and reversed at once; -142 counts/s (limit 139) 60 ms after the push
  const LLine t5[] = {{-27.6f, 0, 0, -1.48f}, {-64.3f, 0, 0, -2.28f}, {-98.4f, -66.4f, 30, -2.71f}, {-135.1f, -79.3f, 50, -3.46f},
                      {-162.7f, -95.3f, 73, -4.02f}, {-199.4f, -134.7f, 59, -4.67f}, {-227.0f, -189.6f, 42, -5.04f},
                      {-263.7f, -241.0f, 33, -5.59f}, {-300.4f, -271.0f, 30, -6.22f}, {-328.0f, -309.6f, 26, -6.64f},
                      {-366.1f, -365.0f, 25, -7.17f}, {-394.9f, -366.7f, 25, -7.76f}, {-429.0f, -406.9f, 22, -8.20f},
                      {-465.8f, -465.2f, 21, -8.61f}, {-419.4f, -524.0f, 17, -7.23f}, {-336.5f, -497.6f, 20, -5.46f},
                      {-226.0f, -466.4f, 19, -3.11f}, {-115.5f, -421.5f, 26, 0}, {-32.7f, -375.1f, 24, 3.00f}};
  char r5o = replayA(t5, 19, -142, 27, 2.89f, 139, 0), r5n = replayA(t5, 19, -142, 27, 2.89f, 139, LoopGuard::LAG_TICKS);
  CHECK(r5o != 0 && r5n == 0, "Task 91 trip 5 (push, let go, reverse): v2.12 rule %c, v2.12a %c", r5o ? r5o : '-', r5n ? r5n : '-');
  // A controller that runs on at duty 0 right after the loop drove its way: caught at most 300 ms later than with no
  // drive before (the wheel at 0.33 turns/s by the loop for 1 s; then the node asks 0 and the controller keeps 6 %).
  {
    SimWheel w; w.gain = 64; w.d0 = 0.9f; w.tauDrive = 0.15f;
    LoopGuard g; int tNew = -1; char rule = 0; double posHist[40] = {0};
    for (int k = 0; k < 600 && tNew < 0; k++) {
      bool on = k < 200;
      float out = on ? 0.9f + 5.1f * 108.2f / 328.0f : 0, sd = on ? out : 6.0f;
      w.step(sd, false, 0.005f);
      for (int i = 39; i > 0; i--) posHist[i] = posHist[i - 1];
      posHist[0] = w.pos;
      int counts = (int)fabs(posHist[0] - posHist[19]); if (counts > 8) counts = 8;
      float vlim = on ? 3 * 108.2f : 49.2f;
      char r = g.step((float)w.v, counts, vlim, out);
      if (r && !on) { tNew = k - 200; rule = r; }
    }
    printf("  runaway: controller runs on at duty 0 just after a drive its way: trips %d ms after the node's duty 0 (rule %c)\n", tNew * 5, rule ? rule : '-');
    CHECK(tNew >= 0 && tNew * 5 <= 420, "controller runs on at duty 0 after a drive its way: caught within 420 ms (%d ms)", tNew * 5);
  }
  // A free wheel coasting down from 13.5 turns/s at duty 0 after the target went to 0 (no drive): never a fault.
  {
    SimWheel w; w.gain = 64; w.d0 = 0.9f; w.v = 4428; w.tauCoast = 1.0f;
    LoopGuard g; bool tripped = false; int excusedTicks = 0;
    for (int k = 0; k < 1200; k++) {
      w.step(0, false, 0.005f);
      float vlim = k < 300 ? 3 * 4428.0f : 49.2f;     // 1.5 s of the old step-down memory, then the floor
      if (g.step((float)w.v, 8, vlim, 0)) tripped = true;
      if (g.excused) excusedTicks++;
    }
    CHECK(!tripped && excusedTicks > 100, "coasting free wheel at duty 0: no fault (%d ticks over the limit, excused)", excusedTicks);
  }
  // The same wheel braked by the loop's reverse push (output against the motion), slowing: no fault.
  {
    SimWheel w; w.gain = 64; w.d0 = 0.9f; w.v = 4428;
    LoopGuard g; bool tripped = false;
    for (int k = 0; k < 400 && w.v > 10; k++) {
      w.step(-3, false, 0.005f);
      if (g.step((float)w.v, 8, 49.2f, -3)) tripped = true;
    }
    CHECK(!tripped, "wheel slowed by a reverse push: no fault");
  }
}

// ---------------------------------------------------------------- Task 91: ramps as seconds, range_lo 0.01, brake assist settings
static void testCfg91() {
  NodeCfg c; cfgDefaults(c); char why[160];
  CHECK(c.ramp_up_s == 1.0f && c.ramp_down_s == 0.5f, "default ramps 1 s up, 0.5 s down");
  CHECK(cfgRampRate(c.speed_max, c.ramp_up_s) == 1.0f && cfgRampRate(c.speed_max, c.ramp_down_s) == 2.0f,
        "at the default top speed 1: 1 and 2 turns/s per s, as v2.11's defaults");
  CHECK(NEAR(cfgRampRate(16, 4), 4, 1e-6) && NEAR(cfgRampRate(16, 1.33f), 12.03, 0.01), "top speed 16: 4 s up = 4 turns/s per s, 1.33 s down = 12");
  CHECK(cfgRampSecsFrom(16, 4, 1) == 4.0f && NEAR(cfgRampSecsFrom(16, 12, 0.5f), 1.3333, 1e-3), "Task 90's bench board (16, 4 up, 12 down) -> 4 s and 1.33 s");
  CHECK(cfgRampSecsFrom(1, 1, 9) == 1.0f && cfgRampSecsFrom(1, 2, 9) == 0.5f, "v2.11 defaults (1, 2 at top speed 1) -> 1 s and 0.5 s: the same");
  CHECK(cfgRampSecsFrom(0.5f, 20, 9) == 0.1f && cfgRampSecsFrom(30, 0.1f, 9) == 30.0f, "held to 0.1..30 s");
  CHECK(cfgRampSecsFrom(1, 0, 0.5f) == 0.5f && cfgRampSecsFrom(0, 2, 0.5f) == 0.5f, "rate 0 or top speed 0: the default");
  CHECK(!cfgFind("ramp_up") && !cfgFind("ramp_down"), "the old keys are gone from the table");
  CHECK(cfgSetStr(c, cfgFind("ramp_up_s"), "2.5", why, sizeof why) && c.ramp_up_s == 2.5f, "ramp_up_s 2.5 taken");
  CHECK(!cfgSetStr(c, cfgFind("ramp_down_s"), "0.05", why, sizeof why) && !cfgSetStr(c, cfgFind("ramp_down_s"), "31", why, sizeof why), "ramp_down_s 0.05 and 31 refused");
  CHECK(cfgSetStr(c, cfgFind("range_lo"), "0.01", why, sizeof why) && c.range_lo == 0.01f, "range_lo 0.01 taken (Task 91 floor)");
  CHECK(!cfgSetStr(c, cfgFind("range_lo"), "0.009", why, sizeof why), "range_lo 0.009 refused");
  CHECK(c.brake_stop_above == 0 && cfgFind("brake_stop_above") && cfgFind("brake_stop_above")->group == G_BRAKE, "brake to stop off by default, in Braking");
  CHECK(!cfgFind("brake_assist") && !cfgFind("brake_period_ms"), "v2.12's pulse brake assist keys are gone (v2.12a)");
  CHECK(cfgSetStr(c, cfgFind("brake_stop_above"), "2", why, sizeof why) && c.brake_stop_above == 2.0f &&
        !cfgSetStr(c, cfgFind("brake_stop_above"), "31", why, sizeof why), "brake_stop_above 2 taken, 31 refused");
  // the drive with the seconds: top speed 16, 1.33 s down: from 16 to 0 in 1.33 s (was 8 s at ramp_down 2)
  DriveCtl d; d.cfg.speedMax = 16; d.cfg.rampUp = cfgRampRate(16, 4); d.cfg.rampDown = cfgRampRate(16, 1.333f);
  d.reset("t"); DriveIn in; in.valid = true; in.enable = true; in.cmd = 0;
  uint32_t ms = 0; DriveOut o = d.step(in, 0, 0.005f, ms);
  in.cmd = 1; int k = 0;
  for (; k < 2000 && d.vt < 16; k++) { ms += 5; o = d.step(in, d.vt, 0.005f, ms); }
  CHECK(NEAR(k * 0.005, 4.0, 0.02), "0 to 16 turns/s in %.2f s (4 s)", k * 0.005);
  in.cmd = 0; k = 0;
  for (; k < 2000 && d.vt > 0; k++) { ms += 5; o = d.step(in, d.vt, 0.005f, ms); }
  CHECK(NEAR(k * 0.005, 1.333, 0.02), "16 to 0 in %.2f s (1.33 s)", k * 0.005);
}

// ---------------------------------------------------------------- Task 91 (v2.12a): brake to stop
// The drive alone (DriveCtl) with a wheel modelled from the Task 91 bench: it follows the target with tau 0.15 s but
// slows by itself at most 8 turns/s per s (coasting, no braking); the BRAKE acts 0.2 s after it goes on and then
// stops it at 80 turns/s per s. Top speed 16, ramps 4 s up and 1.33 s down (the bench board as left after Task 90).
struct BsRun { float toStill = -1; bool both = false; int brakes = 0; float vtAfter = 0; bool resumed = false; };
static BsRun bsRun91(float above, float from, float cmdAfter, float backAtS = -1, float backCmd = 0) {
  DriveCtl d; d.cfg.speedMax = 16; d.cfg.rampUp = 4; d.cfg.rampDown = 12; d.cfg.brakeStopAbove = above;
  d.cfg.reverse = 0; d.cfg.brakeMode = 1;
  d.reset("t"); DriveIn in; in.valid = true; in.enable = true; in.cmd = 0;
  uint32_t ms = 0; DriveOut o = d.step(in, 0, 0.005f, ms);
  float w = 0, brakeOnFor = 0; BsRun r; bool wasBrake = false;
  in.cmd = from / 16;
  for (int k = 0; k < 2000 && fabsf(w) < from - 0.01f; k++) {                 // spin up and settle
    ms += 5; o = d.step(in, w, 0.005f, ms); w += (o.vt - w) * (0.005f / 0.15f);
    if (fabsf(o.vt - from) < 1e-3f && fabsf(w - from) < 0.02f) w = from;
  }
  in.cmd = cmdAfter;
  for (int k = 0; k < 1200; k++) {
    float t = k * 0.005f;
    if (backAtS >= 0 && t >= backAtS) in.cmd = backCmd;
    ms += 5; o = d.step(in, w, 0.005f, ms);
    if (o.run && o.brake) r.both = true;
    if (o.brake && !wasBrake) r.brakes++;
    wasBrake = o.brake;
    if (o.brake) brakeOnFor += 0.005f; else brakeOnFor = 0;
    float dv;
    if (o.brake && brakeOnFor > 0.2f) dv = -(w > 0 ? 1 : -1) * 80 * 0.005f;           // the brake, once it acts
    else if (o.run) { dv = (o.vt - w) * (0.005f / 0.15f); float lim = 8 * 0.005f; if (dv * w < 0 && fabsf(dv) > lim) dv = dv > 0 ? lim : -lim; }
    else dv = -(w > 0 ? 1 : -1) * 8 * 0.005f;                                         // coasting
    if (fabsf(dv) > fabsf(w) && (o.brake || !o.run)) w = 0; else w += dv;
    if (r.toStill < 0 && fabsf(w) < 0.05f && cmdAfter == 0) r.toStill = t;
    if (backAtS >= 0 && t >= backAtS && o.run && !r.resumed) { r.resumed = true; r.vtAfter = o.vt; }
  }
  if (cmdAfter != 0 && backAtS < 0) r.vtAfter = d.vt;
  return r;
}
static void testBrake91() {
  BsRun off = bsRun91(0, 16, 0), on = bsRun91(2, 16, 0);
  printf("  brake to stop, 16 turns/s to neutral: off %.2f s to still, at 2 turns/s %.2f s (brakings %d)\n", off.toStill, on.toStill, on.brakes);
  CHECK(off.brakes == 1 && off.toStill > 1.3f, "off: no brake until the wheel is still (only the stop's hold), %.2f s", off.toStill);
  CHECK(on.brakes == 1 && on.toStill > 0 && on.toStill < 0.5f, "on (2 turns/s): braked at once, still in %.2f s (under 0.5 s)", on.toStill);
  CHECK(!off.both && !on.both, "never drive and brake together");
  BsRun slow = bsRun91(2, 1.5f, 0);
  CHECK(slow.brakes == 1 && slow.toStill > 0.1f, "below the setting (1.5 turns/s, setting 2): the ramp as before, brake only at still (%.2f s)", slow.toStill);
  BsRun ease = bsRun91(2, 16, 0.5f);
  CHECK(ease.brakes == 0 && NEAR(ease.vtAfter, 8, 0.01), "easing off to half (not neutral): no brake, target 8 (%.2f)", ease.vtAfter);
  BsRun rev = bsRun91(2, 16, -1);
  CHECK(rev.brakes == 1 && !rev.both && rev.vtAfter < -15.9f, "reversed at 16: one brake until still, then up the other way (target %.2f)", rev.vtAfter);
  BsRun back = bsRun91(2, 16, 0, 0.1f, 1.0f);
  CHECK(back.brakes == 1 && back.resumed && back.vtAfter > 8 && back.vtAfter <= 16, "the stick back the wheel's way (full) 0.1 s into the brake: after 0.15 s held (the model's brake acts at 0.2 s), brake off, on from the wheel's speed (%.2f)", back.vtAfter);
  // v2.12b: the spring-back. 11:37:31.588 on the bench: reversed (the bounce past neutral) at -5.04, 11 ms later back
  // the wheel's way at a small command; v2.12a let go and restarted at -1.37 with the wheel at -4.94 (a runaway trip).
  {
    DriveCtl d; d.cfg.speedMax = 16; d.cfg.rampUp = 4; d.cfg.rampDown = 12; d.cfg.brakeStopAbove = 5; d.cfg.brakeMode = 1;
    d.reset("t"); DriveIn in; in.valid = true; in.enable = true; in.cmd = 0;
    uint32_t ms = 0; DriveOut o = d.step(in, 0, 0.005f, ms);
    in.cmd = -1; float w = 0;
    for (int k = 0; k < 400; k++) { ms += 5; o = d.step(in, w, 0.005f, ms); w = o.vt < -5.04f ? -5.04f : o.vt; }
    bool letGo = false, both = false, braked = false;
    const float bounce[] = {0.15f, 0.15f, -0.09f, -0.09f, -0.09f, -0.09f, -0.05f, -0.05f, 0.03f, 0, 0, 0};   // past neutral, back, settling
    for (int k = 0; k < 12; k++) {
      in.cmd = bounce[k]; ms += 5; o = d.step(in, w, 0.005f, ms);
      if (o.brake) braked = true;
      if (braked && o.run) letGo = true;
      if (o.run && o.brake) both = true;
      w *= 0.99f;
    }
    CHECK(braked && !letGo && !both, "spring-back (past neutral, back the wheel's way at 9 %% stick, then neutral): braked, never let go");
    // a deliberate push back: full stick the wheel's way, held: lets go after 0.15 s
    in.cmd = -1; int k = 0; for (; k < 100 && !o.run; k++) { ms += 5; o = d.step(in, w, 0.005f, ms); }
    CHECK(o.run && NEAR(k * 5, 150, 10), "full stick back the wheel's way, held: brake off after %d ms (0.15 s)", k * 5);
  }
  BsRun rev0 = bsRun91(0, 16, -1);
  CHECK(rev0.brakes == 0 || rev0.brakes == 1, "off, reversed (reverse ramp): as before");
}

int main(int argc, char **argv) {
  if (argc == 3 && !strcmp(argv[1], "--glossary")) return glossary(argv[2]);
  if (argc == 3 && !strcmp(argv[1], "--apicfg")) return apicfg(argv[2]);
  if (argc == 2 && !strcmp(argv[1], "--brake-table")) return brakeTable();
  if (argc == 2 && !strcmp(argv[1], "--names")) return namesTable();
  testCfg(); testMeta(); testIbus(); testPot(); testSim(); testDrive(); testBrakeRelease(); testFrozen();
  testApName79(); testFlag79(); testResume79(); testPotBrake79();
  testWatchdog82(); testCodes82(); testStopLog82(); testId82(); testCfgClass82(); testRadioCfgSet82(); testSave82();
  testWhole84(); testIdle86(); testStress84(); testTail84(); testRx84();
  testCfg89(); testMeasure89(); testHandover89();
  testCap90(); testRange90();
  testEst91(); testRunaway91(); testCfg91(); testBrake91();
  printf("host tests: %d passed, %d failed\n", nPass, nFail);
  return nFail ? 1 : 0;
}
