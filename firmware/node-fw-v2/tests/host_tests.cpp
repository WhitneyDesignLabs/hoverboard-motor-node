// Host tests for node-fw-v2's plain C++ parts (Task 58). Build and run: tests\run_host_tests.bat (MSVC 2017).
// The JSON side of the settings (cJSON on the board) is tested ON THE BOARD by `cfg selftest`.
#include <stdio.h>
#include <string.h>
#include <math.h>
#include "../src/cfgschema.h"
#include "../src/ibus.h"
#include "../src/potin.h"
#include "../src/simwheel.h"
#include "../src/drivectl.h"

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
  cfgDefaults(x); cfgApName(x, "3A7C", ap, sizeof ap); CHECK(!strcmp(ap, "WDL-node-3A7C"), "unnamed AP %s", ap);
  strcpy(x.machine, "tank"); strcpy(x.position, "LF"); cfgApName(x, "3A7C", ap, sizeof ap); CHECK(!strcmp(ap, "WDL-tank-LF-3A7C"), "AP %s", ap);
  strcpy(x.position, "left front"); cfgApName(x, "3A7C", ap, sizeof ap); CHECK(!strcmp(ap, "WDL-tank-left-front-3A7C"), "AP %s", ap);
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
        if (k->flags & CF_SECRET) CHECK(n == 0, "%s: no built-in secret (made per chip)", k->key);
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
  const char *basicKeys[] = {"name", "machine", "position", "side", "fwd_dir", "mode", "speed_max", "ramp_up", "ramp_down",
                             "reverse", "brake_mode", "brake_hold_ms", "gainset"};
  int nb = 0;
  for (int i = 0; i < CFG_NKEYS; i++) if (!CFG_GROUPS[CFG_KEYS[i].group].advanced) nb++;
  CHECK(nb == (int)(sizeof basicKeys / sizeof basicKeys[0]), "%d Basic keys", nb);
  for (auto b : basicKeys) CHECK(cfgFind(b) && !CFG_GROUPS[cfgFind(b)->group].advanced, "%s is Basic", b);
  CHECK(cfgFind("drive_max") && fabsf(cfgFind("drive_max")->hi - cfgFind("speed_max")->hi) < 1e-6, "drive_max range as speed_max");
  NodeCfg z; cfgDefaults(z); CHECK(z.drive_max == 0.5f, "top speed from the page defaults to 0.5 turns/s");
}

// host_tests --glossary <file.md>: the table as markdown, for the report (the same table the page is built from)
static void mdCell(FILE *f, const char *s) { for (; *s; s++) { if (*s == '|') fputs("\\|", f); else fputc(*s, f); } }
static int glossary(const char *path) {
  FILE *f = fopen(path, "w");
  if (!f) return 2;
  fprintf(f, "| Key | Label | Unit | Group | Level | Default | Range | Explanation |\n|---|---|---|---|---|---|---|---|\n");
  for (int g = 0; g < G_COUNT; g++)
    for (int i = 0; i < CFG_NKEYS; i++) {
      const CfgKey *k = &CFG_KEYS[i];
      if (k->group != g) continue;
      char def[80], rng[120];
      cfgDefaultStr(k, def, sizeof def); cfgRangeStr(k, rng, sizeof rng);
      fprintf(f, "| `%s` | ", k->key); mdCell(f, k->label); fputs(" | ", f); mdCell(f, k->unit);
      fprintf(f, " | %s | %s | %s | ", CFG_GROUPS[g].title, CFG_GROUPS[g].advanced ? "Advanced" : "Basic", *def ? def : "(empty)");
      mdCell(f, rng); fputs(" | ", f); mdCell(f, k->help);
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
  CHECK(!cfgSetStr(rc, cfgFind("range_lo"), "0", why, sizeof why) && !cfgSetStr(rc, cfgFind("range_mid"), "1.2", why, sizeof why), "range shares 0.05..1");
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
    fprintf(f, "%s{\"k\":\"%s\",\"t\":\"%s\",\"v\":\"%s\",\"m\":%d", i ? "," : "", k->key, TN[k->type], v, (k->flags & CF_MOTION) ? 1 : 0);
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

int main(int argc, char **argv) {
  if (argc == 3 && !strcmp(argv[1], "--glossary")) return glossary(argv[2]);
  if (argc == 3 && !strcmp(argv[1], "--apicfg")) return apicfg(argv[2]);
  testCfg(); testMeta(); testIbus(); testPot(); testSim(); testDrive();
  printf("host tests: %d passed, %d failed\n", nPass, nFail);
  return nFail ? 1 : 0;
}
