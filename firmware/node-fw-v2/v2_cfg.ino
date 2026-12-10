// v2_cfg.ino -- node-fw-v2 settings file (Task 58 Stage 2).
//
// One JSON file, /settings.json, on LittleFS (the "spiffs" partition of the default table). cJSON 1.7.18 from the
// ESP32 core's IDF (MIT). Flat keys (src/cfgschema.h) plus "schema" (2), "saves", "presets" {name: {gains}}; any key
// the firmware does not know is kept as it is and written back. Bad values are refused with a reason (the key keeps
// its previous value); a file that does not parse falls back to the defaults, says so, and is kept as
// /settings.bad.json. Schema 1 (v1.6's NVS set as {"schema":1,"set":{...}}) is upgraded to 2. A file from a newer
// firmware (schema > 2) is not used and not overwritten until "cfg save".
// First boot with no file: the v1 NVS set (namespace "nodetest", key "set"), if there is a good one, is imported
// (NVS is not changed); otherwise the defaults. A random setup password is made for the chip if there is none.
//
// Commands: cfg show | cfg get <key> | cfg set <key> <value> | cfg save | cfg load | cfg defaults | cfg export |
//   cfg import | cfg describe [key] (Task 59) | cfg selftest | cfg testcorrupt (TEST ONLY) | preset list | preset load <name> | preset save <name>.
// Keys that affect motion change only with duty 0, no loop or test running and the wheel still.
#include <LittleFS.h>
#include <cJSON.h>
#include <esp_random.h>

// Replies go to OUT: the USB serial, or (for a command from the setup page) the serial AND a capture for the page.
class TeePrint : public Print {
 public:
  String buf;
  size_t write(uint8_t c) override { Serial.write(c); buf += (char)c; return 1; }
  size_t write(const uint8_t *b, size_t n) override { Serial.write(b, n); buf.concat((const char *)b, n); return n; }
};
static Print *v2Out = &Serial;
#define OUT (*v2Out)

static NodeCfg cfg;                     // the settings (gains and cap: as in use, see cfgCapture)
static cJSON *doc = nullptr;            // the whole file as read: unknown keys and presets kept
static NodeCfg cfgSaved;                // Task 59: the settings as last read from or written to the file
static bool cfgSavedOk = false;         // (the page shows "unsaved changes" while cfg differs from it)
static bool fsOk = false;
static const char *const SETTINGS_PATH = "/settings.json";
static const char *const BUILTIN_PRESETS[] = {"C", "D48"};

// ---------------------------------------------------------------- runtime <-> cfg
static void cfgCapture() {   // the values in use (v1.6 commands change them directly) into cfg
  cfg.cpr = cpr; cfg.kp = gKp; cfg.ki = gKi; cfg.kv = gKv; cfg.d0 = gD0; cfg.kpp = gKpp; cfg.vmax = gVmax; cfg.slew = gSlew;
  cfg.pdz = gPdz; cfg.ilim = gIlim; cfg.kb = gKb; cfg.kbe = gKbe; cfg.lgp = gLgp; cfg.lgd = gLgd; cfg.lgw = gLgw; cfg.cap = cap;
}
static void cfgApplyGains(const NodeCfg &c) {
  cpr = c.cpr; gKp = c.kp; gKi = c.ki; gKv = c.kv; gD0 = c.d0; gKpp = c.kpp; gVmax = c.vmax; gSlew = c.slew;
  gPdz = c.pdz; gIlim = c.ilim; gKb = c.kb; gKbe = c.kbe; gLgp = c.lgp; gLgd = c.lgd; gLgw = c.lgw;
}
static void v2ApplyRuntime(bool boot);   // v2_input.ino: mode, drive settings
static void vstatCmd(const char *a);     // v2_input.ino (Task 59)
static void wdPrint();
static bool v2Stopped(char *why, size_t n) {
  if (wdArmed) { snprintf(why, n, "the drive panel is armed: disarm it first"); return false; }   // Task 59
  if (wdMode == WD_ZERO) { snprintf(why, n, "the drive panel is bringing the wheel to rest"); return false; }   // Task 59 run 2
  if (duty > 0 || target > 0) { snprintf(why, n, "duty %.1f: stop first (x)", duty); return false; }
  if (loopMode != LOOP_OFF || revPhase != REV_OFF || btPhase != BT_OFF) { snprintf(why, n, "a loop or test is running: stop first (x)"); return false; }
  if (fabsf(lpVm) >= 0.5f) { snprintf(why, n, "the wheel is turning (%.1f counts/s): wait until it is still", lpVm); return false; }
  return true;
}

// ---------------------------------------------------------------- cfg <-> JSON
static void docSetKey(cJSON *d, const CfgKey *k, const NodeCfg &c) {
  char t[80];
  cfgGetStr(c, k, t, sizeof t, false);
  cJSON *it;
  if (k->type == CT_FLOAT || k->type == CT_INT) it = cJSON_CreateNumber(strtod(t, nullptr));   // "%g" text: 2.6, not 2.5999999
  else if (k->type == CT_BOOL) it = cJSON_CreateBool(*(const int32_t *)((const char *)&c + k->off) != 0);
  else it = cJSON_CreateString(t);
  if (cJSON_GetObjectItemCaseSensitive(d, k->key)) cJSON_ReplaceItemInObjectCaseSensitive(d, k->key, it);
  else cJSON_AddItemToObject(d, k->key, it);
}
static void cfgToDoc(cJSON *d, const NodeCfg &c) {
  if (cJSON_GetObjectItemCaseSensitive(d, "schema")) cJSON_ReplaceItemInObjectCaseSensitive(d, "schema", cJSON_CreateNumber(CFG_SCHEMA));
  else cJSON_AddNumberToObject(d, "schema", CFG_SCHEMA);
  for (int i = 0; i < CFG_NKEYS; i++) docSetKey(d, &CFG_KEYS[i], c);
}
// A JSON value as text for cfgSetStr. False if it is not a number, string or bool.
static bool jsonText(const cJSON *it, char *out, size_t n) {
  if (cJSON_IsString(it)) { snprintf(out, n, "%s", it->valuestring); return true; }
  if (cJSON_IsBool(it)) { snprintf(out, n, "%s", cJSON_IsTrue(it) ? "true" : "false"); return true; }
  if (cJSON_IsNumber(it)) { snprintf(out, n, "%.9g", it->valuedouble); return true; }
  return false;
}
// Read the known keys of d into c (c keeps a value whose new one is refused). Reports each refusal if report.
static int cfgFromDoc(const cJSON *d, NodeCfg &c, bool report, const char *where) {
  int refused = 0;
  for (int i = 0; i < CFG_NKEYS; i++) {
    const CfgKey *k = &CFG_KEYS[i];
    const cJSON *it = cJSON_GetObjectItemCaseSensitive(d, k->key);
    if (!it) continue;
    char t[96], why[128];
    if (!jsonText(it, t, sizeof t)) { snprintf(why, sizeof why, "%s: wrong type (want a number, text or true/false)", k->key); refused++; }
    else if (!cfgSetStr(c, k, t, why, sizeof why)) refused++;
    else continue;
    if (report) { char cur[80]; cfgGetStr(c, k, cur, sizeof cur, true); OUT.printf("# %s: refused %s (kept %s)\n", where, why, cur); }
  }
  return refused;
}
// Schema: 0 = current, 1 = upgraded (msg says from what), -1 = newer than this firmware, -2 = no usable schema.
static int docUpgrade(cJSON *d, char *msg, size_t n) {
  const cJSON *sc = cJSON_GetObjectItemCaseSensitive(d, "schema");
  if (!cJSON_IsNumber(sc)) { snprintf(msg, n, "no schema number"); return -2; }
  int v = (int)sc->valuedouble;
  if (v == CFG_SCHEMA) { msg[0] = 0; return 0; }
  if (v > CFG_SCHEMA) { snprintf(msg, n, "schema %d is newer than this firmware's %d", v, CFG_SCHEMA); return -1; }
  if (v == 1) {   // v1.6's NVS set as JSON: {"schema":1,"set":{cpr,kp,...}} -> flat keys
    cJSON *set = cJSON_DetachItemFromObjectCaseSensitive(d, "set");
    int moved = 0;
    if (cJSON_IsObject(set)) {
      cJSON *it = set->child;
      while (it) {
        cJSON *next = it->next;
        cJSON *x = cJSON_DetachItemViaPointer(set, it);
        if (cJSON_GetObjectItemCaseSensitive(d, x->string)) cJSON_ReplaceItemInObjectCaseSensitive(d, x->string, x);
        else cJSON_AddItemToObject(d, x->string, x);
        moved++;
        it = next;
      }
    }
    cJSON_Delete(set);
    cJSON_ReplaceItemInObjectCaseSensitive(d, "schema", cJSON_CreateNumber(CFG_SCHEMA));
    snprintf(msg, n, "schema 1 (v1.6 set, %d keys) upgraded to %d", moved, CFG_SCHEMA);
    return 1;
  }
  snprintf(msg, n, "schema %d is not known", v);
  return -2;
}
// "sim" can never be saved as on: drop it from any file.
static bool docDropSim(cJSON *d) {
  if (!cJSON_GetObjectItemCaseSensitive(d, "sim")) return false;
  cJSON_DeleteItemFromObjectCaseSensitive(d, "sim");
  return true;
}
static int docUnknown(const cJSON *d, char *list, size_t n) {
  int k = 0; size_t used = 0; list[0] = 0;
  for (const cJSON *it = d ? d->child : nullptr; it; it = it->next) {
    if (!strcmp(it->string, "schema") || !strcmp(it->string, "saves") || !strcmp(it->string, "presets") || cfgFind(it->string)) continue;
    k++;
    int w = snprintf(list + used, n - used, "%s%s", used ? "," : "", it->string);
    if (w > 0 && used + w < n) used += w;
  }
  return k;
}

// ---------------------------------------------------------------- the file
static bool fileRead(const char *path, String &out) {
  if (!fsOk || !LittleFS.exists(path)) return false;
  File f = LittleFS.open(path, "r");
  if (!f) return false;
  out = f.readString();
  f.close();
  return true;
}
static bool fileWrite(const char *path, const char *text) {
  if (!fsOk) return false;
  File f = LittleFS.open("/settings.tmp", "w");
  if (!f) return false;
  size_t len = strlen(text), w = f.print(text);
  f.close();
  if (w != len) return false;
  if (LittleFS.exists(path)) {
    if (!strcmp(path, SETTINGS_PATH)) LittleFS.rename(path, "/settings.prev.json");   // the previous one, kept
    else LittleFS.remove(path);
  }
  return LittleFS.rename("/settings.tmp", path);
}
static void keepAs(const char *from, const char *base) {   // rename without losing an older copy of the same name
  char to[40];
  snprintf(to, sizeof to, "%s.json", base);
  for (int i = 2; LittleFS.exists(to) && i < 100; i++) snprintf(to, sizeof to, "%s-%d.json", base, i);
  LittleFS.rename(from, to);
}

static void genPass(char *out, size_t n) {   // 12 characters, no look-alikes; esp_random (RF on: true random)
  static const char A[] = "abcdefghjkmnpqrstuvwxyz23456789";
  size_t len = 12 < n - 1 ? 12 : n - 1;
  for (size_t i = 0; i < len; i++) out[i] = A[esp_random() % (sizeof A - 1)];
  out[len] = 0;
}

static bool v2SaveDoc() {
  cfgCapture();
  if (!doc) doc = cJSON_CreateObject();
  cfgToDoc(doc, cfg);
  setSaves++;
  if (cJSON_GetObjectItemCaseSensitive(doc, "saves")) cJSON_ReplaceItemInObjectCaseSensitive(doc, "saves", cJSON_CreateNumber(setSaves));
  else cJSON_AddNumberToObject(doc, "saves", setSaves);
  char *t = cJSON_Print(doc);
  bool ok = t && fileWrite(SETTINGS_PATH, t);
  if (t) cJSON_free(t);
  if (!ok) { setSaves--; return false; }
  cfgSaved = cfg; cfgSavedOk = true;
  snprintf(setWhy, sizeof setWhy, "file v%d (save #%lu)", CFG_SCHEMA, (unsigned long)setSaves);
  setSource = setWhy;
  return true;
}
static bool v2Save() { return v2SaveDoc(); }

// Parse the file into a fresh NodeCfg; on success it replaces cfg and doc. why says what happened.
static bool loadFile(bool report, char *why, size_t wn) {
  String txt;
  if (!fileRead(SETTINGS_PATH, txt)) { snprintf(why, wn, "no settings file"); return false; }
  cJSON *d = cJSON_Parse(txt.c_str());
  if (!d || !cJSON_IsObject(d)) {
    const char *e = cJSON_GetErrorPtr();
    char near[24] = "";
    if (e) { strncpy(near, e, sizeof near - 1); near[sizeof near - 1] = 0; for (char *p = near; *p; p++) if (*p < 32) *p = ' '; }
    if (d) cJSON_Delete(d);
    keepAs(SETTINGS_PATH, "/settings.bad");
    if (!near[0]) strcpy(near, "end of text");
    snprintf(why, wn, "settings file corrupt (%u bytes, error near \"%s\"): defaults; kept as /settings.bad.json", (unsigned)txt.length(), near);
    return false;
  }
  char msg[96];
  int up = docUpgrade(d, msg, sizeof msg);
  if (up < 0) {   // kept under another name, so writing defaults later cannot overwrite it
    cJSON_Delete(d); keepAs(SETTINGS_PATH, "/settings.unused");
    snprintf(why, wn, "settings file not used (%s): defaults; kept as /settings.unused.json", msg); return false;
  }
  if (up > 0 && report) OUT.printf("# settings: %s\n", msg);
  if (docDropSim(d) && report) OUT.println("# settings: \"sim\" in the file ignored and dropped (sim is never saved; off at every boot)");
  NodeCfg c; cfgDefaults(c);
  int refused = cfgFromDoc(d, c, report, "settings");
  char cw[128];
  if (!cfgCross(c, cw, sizeof cw)) {
    cJSON_Delete(d); keepAs(SETTINGS_PATH, "/settings.unused");
    snprintf(why, wn, "settings file not used (%s): defaults; kept as /settings.unused.json", cw);
    return false;
  }
  const cJSON *sv = cJSON_GetObjectItemCaseSensitive(d, "saves");
  setSaves = cJSON_IsNumber(sv) ? (uint32_t)sv->valuedouble : 0;
  if (doc) cJSON_Delete(doc);
  doc = d; cfg = c; cfgSaved = c; cfgSavedOk = true;
  snprintf(why, wn, "file v%d (save #%lu)%s%s", CFG_SCHEMA, (unsigned long)setSaves, up > 0 ? ", upgraded" : "",
           refused ? ", some values refused" : "");
  return true;
}

// The v1 NVS set, if there is a good one, as a schema-1 document.
static cJSON *nvsAsDoc(char *why, size_t wn) {
  Settings b;
  Preferences pr;
  if (!pr.begin("nodetest", true)) { snprintf(why, wn, "no NVS set"); return nullptr; }
  size_t got = pr.getBytesLength("set");
  if (got != sizeof b) { pr.end(); snprintf(why, wn, got ? "NVS set has the wrong size" : "no NVS set"); return nullptr; }
  pr.getBytes("set", &b, sizeof b);
  pr.end();
  if (b.ver != SET_VER || b.size != sizeof b || !setRangesOk(b)) { snprintf(why, wn, "NVS set not usable (version or range)"); return nullptr; }
  cJSON *d = cJSON_CreateObject();
  cJSON_AddNumberToObject(d, "schema", 1);
  cJSON_AddNumberToObject(d, "saves", b.saves);
  cJSON *s = cJSON_AddObjectToObject(d, "set");
  char t[24];
#define NV(k, v) do { snprintf(t, sizeof t, "%g", (double)(v)); cJSON_AddNumberToObject(s, k, strtod(t, nullptr)); } while (0)
  NV("cpr", b.cpr); NV("kp", b.kp); NV("ki", b.ki); NV("kv", b.kv); NV("d0", b.d0); NV("kpp", b.kpp); NV("vmax", b.vmax);
  NV("slew", b.slew); NV("cap", b.cap); NV("ilim", b.ilim); NV("kb", b.kb); NV("kbe", b.kbe); NV("lgp", b.lgp);
  NV("lgd", b.lgd); NV("lgw", b.lgw); NV("pdz", b.pdz);
#undef NV
  snprintf(why, wn, "NVS v1 save #%lu", (unsigned long)b.saves);
  return d;
}

static void v2SetupSettings() {
  fsOk = LittleFS.begin(true, "/littlefs", 5, "spiffs");   // formats the partition if it holds no file system
  if (fsOk) OUT.printf("# settings: file system LittleFS on \"spiffs\": %u of %u bytes used\n",
                          (unsigned)LittleFS.usedBytes(), (unsigned)LittleFS.totalBytes());
  else OUT.println("# settings: file system FAILED (LittleFS): defaults, nothing can be saved");
  cfgDefaults(cfg);
  char why[192];
  bool writeNow = false;
  if (fsOk && LittleFS.exists(SETTINGS_PATH)) {
    if (!loadFile(true, why, sizeof why)) {
      cfgDefaults(cfg); if (doc) { cJSON_Delete(doc); doc = nullptr; }
      OUT.printf("# settings: %s\n", why);       // the whole reason here; the status line gets a short one
      bool bad = !strncmp(why, "settings file corrupt", 21);
      snprintf(why, sizeof why, "defaults (file %s, kept as /settings.%s.json)", bad ? "corrupt" : "not used", bad ? "bad" : "unused");
      writeNow = fsOk;
    }
    snprintf(setWhy, sizeof setWhy, "%s", why);
  } else {
    cJSON *d = nvsAsDoc(why, sizeof why);
    if (d) {
      char msg[96]; docUpgrade(d, msg, sizeof msg);
      NodeCfg c; cfgDefaults(c);
      cfgFromDoc(d, c, true, "NVS import");
      doc = d; cfg = c;
      const cJSON *sv = cJSON_GetObjectItemCaseSensitive(d, "saves");
      setSaves = cJSON_IsNumber(sv) ? (uint32_t)sv->valuedouble : 0;
      OUT.printf("# settings: no settings file; imported the %s (%s); NVS left as it is\n", why, msg);
      writeNow = true;
      snprintf(setWhy, sizeof setWhy, "imported from %s", why);
    } else {
      snprintf(setWhy, sizeof setWhy, "defaults (no settings file)");
      writeNow = fsOk;
    }
  }
  if (!cfg.wifi_pass[0]) { genPass(cfg.wifi_pass, sizeof cfg.wifi_pass); writeNow = fsOk; OUT.println("# settings: made a setup password for this chip (shown when setup mode starts)"); }
  setSource = setWhy;
  float savedCap = cfg.cap;
  cfgApplyGains(cfg);
  cap = cfg.cap > CAP_BOOT_MAX ? CAP_BOOT_MAX : cfg.cap;             // as v1.6: never above 13 from flash
  if (savedCap > CAP_BOOT_MAX) { strncat(setWhy, ", cap held to 13", sizeof setWhy - strlen(setWhy) - 1); }
  if (writeNow) {
    char keepWhy[96]; snprintf(keepWhy, sizeof keepWhy, "%s", setWhy);
    if (v2SaveDoc()) snprintf(setWhy, sizeof setWhy, "%s, written to the settings file", keepWhy);
    setSource = setWhy;
  }
  inMode = cfg.mode;
}

static void v2Load() {
  char why[192];
  NodeCfg before = cfg;
  if (loadFile(true, why, sizeof why)) {
    cfgApplyGains(cfg);
    cap = cfg.cap > CAP_BOOT_MAX ? CAP_BOOT_MAX : cfg.cap;
    v2ApplyRuntime(false);
  } else cfg = before;
  snprintf(setWhy, sizeof setWhy, "%s", why);
  setSource = setWhy;
}
static void v2Defaults() {   // v1.6 "defaults": the loop settings and the cap only
  setDefaults();
  cfgCapture();
}
static bool v2Erase() {
  if (!fsOk || !LittleFS.exists(SETTINGS_PATH)) return false;
  keepAs(SETTINGS_PATH, "/settings.erased");
  return true;
}

// ---------------------------------------------------------------- presets
static bool presetBuiltin(const char *name, NodeCfg &c) {
  cfgDefaults(c);
  if (!strcmp(name, "C")) { cfgSetC(c); return true; }
  if (!strcmp(name, "D48")) { cfgSetD48(c); return true; }
  return false;
}
static cJSON *presetsObj(bool create) {
  if (!doc) { if (!create) return nullptr; doc = cJSON_CreateObject(); }
  cJSON *p = cJSON_GetObjectItemCaseSensitive(doc, "presets");
  if (!p && create) p = cJSON_AddObjectToObject(doc, "presets");
  return cJSON_IsObject(p) ? p : nullptr;
}
static void presetCmd(const char *a) {
  char why[128];
  if (!strcmp(a, "list")) {
    OUT.print("# presets: C (built in: set C, Task 53), D48 (built in: set C x 38.5/53.34, Task 56)");
    cJSON *p = presetsObj(false);
    for (cJSON *it = p ? p->child : nullptr; it; it = it->next) OUT.printf(", %s", it->string);
    OUT.printf(" | in use: %s\n", cfg.gainset[0] ? cfg.gainset : "-");
    return;
  }
  if (!strncmp(a, "load ", 5) || !strncmp(a, "save ", 5)) {
    const char *name = a + 5;
    if (!*name || strlen(name) > 16 || !cfgStrOk(name, why, sizeof why) || strchr(name, ' ')) { OUT.println("# preset: name 1..16 characters, no spaces or quotes"); return; }
    if (a[0] == 's') {
      NodeCfg tmp;
      if (presetBuiltin(name, tmp)) { OUT.printf("# preset save refused: %s is built in (pick another name)\n", name); return; }
      cfgCapture();
      cJSON *p = presetsObj(true);
      cJSON *g = cJSON_CreateObject();
      for (int i = 0; i < PRESET_NKEYS; i++) docSetKey(g, cfgFind(PRESET_KEYS[i]), cfg);
      if (cJSON_GetObjectItemCaseSensitive(p, name)) cJSON_ReplaceItemInObjectCaseSensitive(p, name, g);
      else cJSON_AddItemToObject(p, name, g);
      snprintf(cfg.gainset, sizeof cfg.gainset, "%s", name);
      OUT.printf("# preset %s saved from the gains in use (in memory: cfg save to keep it)\n", name);
      return;
    }
    if (!v2Stopped(why, sizeof why)) { OUT.printf("# preset load refused: %s\n", why); return; }
    NodeCfg c = cfg;
    cfgCapture(); c = cfg;
    NodeCfg b;
    if (presetBuiltin(name, b)) {
      for (int i = 0; i < PRESET_NKEYS; i++) { const CfgKey *k = cfgFind(PRESET_KEYS[i]); char t[40]; cfgGetStr(b, k, t, sizeof t, false); cfgSetStr(c, k, t, why, sizeof why); }
    } else {
      cJSON *p = presetsObj(false);
      cJSON *g = p ? cJSON_GetObjectItemCaseSensitive(p, name) : nullptr;
      if (!cJSON_IsObject(g)) { OUT.printf("# preset %s: not found (preset list)\n", name); return; }
      int r = cfgFromDoc(g, c, true, "preset");
      if (r) { OUT.printf("# preset %s: %d value(s) refused, preset not loaded\n", name, r); return; }
    }
    snprintf(c.gainset, sizeof c.gainset, "%s", name);
    cfg = c;
    cfgApplyGains(cfg);
    v2ApplyRuntime(false);
    OUT.printf("# preset %s loaded: cpr=%.0f kp=%.2f ki=%.2f kv=%.2f d0=%.2f kb=%.1f kbe=%.3f lgd=%.0f (in use; cfg save to keep)\n",
                  name, cpr, gKp, gKi, gKv, gD0, gKb, gKbe, gLgd);
    return;
  }
  OUT.println("# preset: usage preset list | preset load <name> | preset save <name>");
}

// ---------------------------------------------------------------- cfg import (raw JSON on serial)
static bool importOn = false;
static String importBuf;
static int importDepth = 0;
static bool importInStr = false, importEsc = false, importSeen = false;
static uint32_t importStartMs = 0;

static void importFinish();
static bool v2ImportChar(int c) {
  if (!importOn) return false;
  if (millis() - importStartMs > 10000) { importOn = false; OUT.println("# cfg import: timed out after 10 s, nothing changed"); return false; }
  if (importBuf.length() > 6000) { importOn = false; OUT.println("# cfg import: more than 6000 characters, refused"); return true; }
  char ch = (char)c;
  if (!importSeen) { if (ch != '{') return true; importSeen = true; }
  importBuf += ch;
  if (importInStr) {
    if (importEsc) importEsc = false;
    else if (ch == '\\') importEsc = true;
    else if (ch == '"') importInStr = false;
  } else if (ch == '"') importInStr = true;
  else if (ch == '{') importDepth++;
  else if (ch == '}' && --importDepth == 0) { importOn = false; importFinish(); }
  return true;
}
static void importFinish() {
  char why[128];
  cJSON *d = cJSON_Parse(importBuf.c_str());
  importBuf = "";
  if (!d || !cJSON_IsObject(d)) { if (d) cJSON_Delete(d); OUT.println("# cfg import: not valid JSON, nothing changed"); return; }
  char msg[96];
  int up = docUpgrade(d, msg, sizeof msg);
  if (up < 0) { cJSON_Delete(d); OUT.printf("# cfg import refused: %s; nothing changed\n", msg); return; }
  if (up > 0) OUT.printf("# cfg import: %s\n", msg);
  if (docDropSim(d)) OUT.println("# cfg import: \"sim\" ignored (never saved)");
  cfgCapture();
  NodeCfg c = cfg;
  int refused = cfgFromDoc(d, c, true, "cfg import");
  if (!cfgCross(c, why, sizeof why)) { cJSON_Delete(d); OUT.printf("# cfg import refused: %s; nothing changed\n", why); return; }
  bool motion = false;
  for (int i = 0; i < CFG_NKEYS; i++) {
    const CfgKey *k = &CFG_KEYS[i];
    if (!(k->flags & CF_MOTION)) continue;
    char a[80], b[80]; cfgGetStr(c, k, a, sizeof a, false); cfgGetStr(cfg, k, b, sizeof b, false);
    if (strcmp(a, b)) motion = true;
  }
  if (motion && !v2Stopped(why, sizeof why)) { cJSON_Delete(d); OUT.printf("# cfg import refused: changes motion settings and %s\n", why); return; }
  const cJSON *sv = cJSON_GetObjectItemCaseSensitive(d, "saves");
  if (cJSON_IsNumber(sv)) cJSON_DeleteItemFromObjectCaseSensitive(d, "saves");   // this chip's own count stays
  if (doc) cJSON_Delete(doc);
  doc = d; cfg = c;
  if (!cfg.wifi_pass[0]) genPass(cfg.wifi_pass, sizeof cfg.wifi_pass);
  cfgApplyGains(cfg);
  cap = cfg.cap;
  v2ApplyRuntime(false);
  char unk[160]; int nu = docUnknown(doc, unk, sizeof unk);
  OUT.printf("# cfg import: accepted (%d value(s) refused, %d unknown key(s) kept%s%s); in use, cfg save to keep\n",
                refused, nu, nu ? ": " : "", unk);
}

// ---------------------------------------------------------------- cfg commands
static void cfgShow() {
  cfgCapture();
  char unk[200]; int nu = docUnknown(doc, unk, sizeof unk);
  OUT.printf("# cfg source=%s schema=%d saves=%lu unknown=%d%s%s file_system=%s\n", setWhy, CFG_SCHEMA, (unsigned long)setSaves,
                nu, nu ? ":" : "", unk, fsOk ? "ok" : "FAILED");
  char line[200]; size_t used = 0;
  for (int i = 0; i < CFG_NKEYS; i++) {
    char v[80]; cfgGetStr(cfg, &CFG_KEYS[i], v, sizeof v, true);
    int w = snprintf(line + used, sizeof line - used, " %s=%s%s", CFG_KEYS[i].key, strchr(v, ' ') ? "\"" : "", v);
    if (strchr(v, ' ')) { strncat(line, "\"", sizeof line - strlen(line) - 1); w++; }
    if (w < 0 || used + w >= 110) { line[used] = 0; OUT.printf("# cfg%s\n", line); used = 0; i--; continue; }
    used += w;
  }
  if (used) OUT.printf("# cfg%s\n", line);
}
static void cfgSetCmd(char *a) {
  char *sp = strchr(a, ' ');
  if (!sp) { OUT.println("# cfg set: usage cfg set <key> <value> (\"\" for an empty text)"); return; }
  *sp = 0;
  const char *key = a, *val = sp + 1;
  while (*val == ' ') val++;
  if (!strcmp(val, "\"\"")) val = "";                     // cfg set <key> "" : an empty text setting
  const CfgKey *k = cfgFind(key);
  char why[160];
  if (!k) {
    if (!strcmp(key, "sim")) OUT.println("# cfg set refused: sim is not a setting (use sim on|off; it is off at every boot)");
    else OUT.printf("# cfg set refused: %s is not a setting (cfg show lists them)\n", key);
    return;
  }
  if ((k->flags & CF_MOTION) && !v2Stopped(why, sizeof why)) { OUT.printf("# cfg set refused: %s affects motion and %s\n", key, why); return; }
  cfgCapture();
  NodeCfg c = cfg;
  if (!cfgSetStr(c, k, val, why, sizeof why)) { OUT.printf("# cfg set refused: %s\n", why); return; }
  if (!cfgCross(c, why, sizeof why)) { OUT.printf("# cfg set refused: %s\n", why); return; }
  cfg = c;
  cfgApplyGains(cfg);
  if (!strcmp(key, "cap")) cap = cfg.cap;
  v2ApplyRuntime(false);
  char v[80]; cfgGetStr(cfg, k, v, sizeof v, true);
  OUT.printf("# cfg %s=%s (in use; cfg save to keep)\n", key, v);
}

// ---------------------------------------------------------------- on-board tests of the JSON side (cfg selftest)
static int stPass = 0, stFail = 0;
static void stCheck(bool ok, const char *name, const char *detail) {
  if (ok) stPass++; else stFail++;
  OUT.printf("SELFTEST %s %s%s%s\n", ok ? "PASS" : "FAIL", name, detail && *detail ? " | " : "", detail ? detail : "");
}
static bool sameCfg(const NodeCfg &a, const NodeCfg &b, char *diff, size_t n) {
  for (int i = 0; i < CFG_NKEYS; i++) {
    char x[80], y[80]; cfgGetStr(a, &CFG_KEYS[i], x, sizeof x, false); cfgGetStr(b, &CFG_KEYS[i], y, sizeof y, false);
    if (strcmp(x, y)) { snprintf(diff, n, "%s: %s vs %s", CFG_KEYS[i].key, x, y); return false; }
  }
  diff[0] = 0; return true;
}
// Task 59: do the settings in use differ from the file? (cap: the file may hold more than the 13 the boot allows)
static bool cfgUnsaved() {
  if (!cfgSavedOk) return true;
  cfgCapture();
  NodeCfg a = cfg, b = cfgSaved;
  if (b.cap > CAP_BOOT_MAX && a.cap == CAP_BOOT_MAX) a.cap = b.cap;
  char diff[8];
  return !sameCfg(a, b, diff, sizeof diff);
}
static void cfgSelftest() {
  stPass = stFail = 0;
  char d[160];
  // 1 round trip of every key through JSON text, with changed values of every type
  NodeCfg a; cfgDefaults(a); strcpy(a.wifi_pass, "testpass99"); strcpy(a.position, "left front"); a.kp = 3.3f; a.mode = 1;
  a.sw_brake = 0; a.ibus_steer_gain = 0.75f; a.pdz = 4; a.fwd_dir = 1;
  cJSON *j = cJSON_CreateObject(); cfgToDoc(j, a);
  char *t = cJSON_Print(j); cJSON_Delete(j);
  cJSON *j2 = cJSON_Parse(t);
  NodeCfg b; cfgDefaults(b);
  int r = cfgFromDoc(j2, b, false, "");
  stCheck(r == 0 && sameCfg(a, b, d, sizeof d), "round trip (all keys through JSON text)", d);
  snprintf(d, sizeof d, "%u bytes", (unsigned)strlen(t));
  stCheck(strstr(t, "\"kp\":\t3.3") || strstr(t, "\"kp\": 3.3") || strstr(t, "\"kp\":3.3"), "numbers as typed (kp 3.3, not 3.29999)", d);
  cJSON_free(t); cJSON_Delete(j2);
  // 2 unknown keys kept through load and save
  cJSON *u = cJSON_Parse("{\"schema\":2,\"kp\":3.1,\"future_key\":42,\"notes\":{\"by\":\"bench\"}}");
  NodeCfg c; cfgDefaults(c); r = cfgFromDoc(u, c, false, "");
  cfgToDoc(u, c);
  t = cJSON_PrintUnformatted(u);
  snprintf(d, sizeof d, "%.120s", t);
  stCheck(r == 0 && c.kp == 3.1f && strstr(t, "\"future_key\":42") && strstr(t, "\"notes\":{\"by\":\"bench\"}"), "unknown keys kept", d);
  char unk[80]; int nu = docUnknown(u, unk, sizeof unk);
  snprintf(d, sizeof d, "%d: %s", nu, unk);
  stCheck(nu == 2, "unknown keys listed", d);
  cJSON_free(t); cJSON_Delete(u);
  // 3 bad values refused with a reason, the rest taken
  u = cJSON_Parse("{\"schema\":2,\"kp\":999,\"mode\":\"warp\",\"name\":\"\",\"ki\":\"abc\",\"cpr\":[1],\"kv\":12}");
  cfgDefaults(c); r = cfgFromDoc(u, c, true, "selftest");
  snprintf(d, sizeof d, "refused %d, kp %.2f ki %.2f kv %.2f mode %ld name %s", r, c.kp, c.ki, c.kv, (long)c.mode, c.name);
  stCheck(r == 5 && c.kp == 2.6f && c.ki == 40.0f && c.mode == 0 && !strcmp(c.name, "node") && c.kv == 12.0f, "bad values refused, good one taken", d);
  cJSON_Delete(u);
  // 4 corrupt text does not parse
  u = cJSON_Parse("{\"schema\":2, \"kp\": ");
  stCheck(u == nullptr, "corrupt text detected", "");
  if (u) cJSON_Delete(u);
  // 5 schema 1 (v1.6 set) upgraded
  u = cJSON_Parse("{\"schema\":1,\"saves\":2,\"set\":{\"cpr\":328,\"kp\":4,\"ki\":60,\"kv\":14,\"d0\":2,\"kb\":25,\"kbe\":0.03,\"lgd\":1500,\"cap\":20}}");
  char msg[96]; int up = docUpgrade(u, msg, sizeof msg);
  cfgDefaults(c); r = cfgFromDoc(u, c, false, "");
  snprintf(d, sizeof d, "%s; kp %.2f ki %.2f cap %.1f set-left=%d", msg, c.kp, c.ki, c.cap, cJSON_GetObjectItem(u, "set") != nullptr);
  stCheck(up == 1 && r == 0 && c.kp == 4.0f && c.ki == 60.0f && c.cap == 20.0f && !cJSON_GetObjectItem(u, "set") &&
          (int)cJSON_GetObjectItem(u, "schema")->valuedouble == 2, "schema 1 -> 2 upgrade", d);
  cJSON_Delete(u);
  // 6 newer schema not used
  u = cJSON_Parse("{\"schema\":3,\"kp\":1}");
  up = docUpgrade(u, msg, sizeof msg);
  stCheck(up == -1, "schema 3 (newer) refused", msg);
  cJSON_Delete(u);
  u = cJSON_Parse("{\"kp\":1}"); up = docUpgrade(u, msg, sizeof msg); stCheck(up == -2, "no schema refused", msg); cJSON_Delete(u);
  // 7 sim never kept
  u = cJSON_Parse("{\"schema\":2,\"sim\":true}");
  bool dropped = docDropSim(u);
  stCheck(dropped && !cJSON_GetObjectItem(u, "sim"), "\"sim\" dropped from a file", "");
  cJSON_Delete(u);
  // 8 cross check: two uses of one channel
  u = cJSON_Parse("{\"schema\":2,\"ibus_thr\":1,\"ibus_steer\":1}");
  cfgDefaults(c); cfgFromDoc(u, c, false, ""); bool cr = cfgCross(c, d, sizeof d);
  stCheck(!cr, "cross check refuses one channel twice", d);
  cJSON_Delete(u);
  // 9 file write and read back (a test file, removed after)
  if (fsOk) {
    const char *T = "{\"schema\":2,\"name\":\"selftest\"}";
    File f = LittleFS.open("/selftest.json", "w"); size_t w = f ? f.print(T) : 0; if (f) f.close();
    String back; bool rd = fileRead("/selftest.json", back);
    LittleFS.remove("/selftest.json");
    snprintf(d, sizeof d, "wrote %u, read %u", (unsigned)w, (unsigned)back.length());
    stCheck(rd && back == T, "file write / read back (LittleFS)", d);
  } else stCheck(false, "file write / read back (LittleFS)", "no file system");
  // 10 the NVS v1 import path builds a schema-1 doc that upgrades (uses a made-up blob, NVS not touched)
  {
    Settings s; memset(&s, 0, sizeof s);
    s.ver = 1; s.size = sizeof s; s.saves = 2; s.cpr = 328; s.kp = 2.6f; s.ki = 40; s.kv = 9.1f; s.d0 = 0.95f; s.kpp = 6; s.vmax = 0.5f;
    s.slew = 400; s.cap = 13; s.ilim = 0; s.kb = 25; s.kbe = 0.03f; s.lgp = 3.5f; s.lgd = 1500; s.lgw = 60; s.pdz = 1;
    cJSON *x = cJSON_CreateObject(); cJSON_AddNumberToObject(x, "schema", 1); cJSON *ss = cJSON_AddObjectToObject(x, "set");
    char tt[24];
#define NV(k, v) do { snprintf(tt, sizeof tt, "%g", (double)(v)); cJSON_AddNumberToObject(ss, k, strtod(tt, nullptr)); } while (0)
    NV("cpr", s.cpr); NV("kp", s.kp); NV("ki", s.ki); NV("kv", s.kv); NV("d0", s.d0); NV("kpp", s.kpp); NV("vmax", s.vmax);
    NV("slew", s.slew); NV("cap", s.cap); NV("ilim", s.ilim); NV("kb", s.kb); NV("kbe", s.kbe); NV("lgp", s.lgp);
    NV("lgd", s.lgd); NV("lgw", s.lgw); NV("pdz", s.pdz);
#undef NV
    docUpgrade(x, msg, sizeof msg);
    cfgDefaults(c); r = cfgFromDoc(x, c, false, "");
    NodeCfg e; cfgDefaults(e);   // set C = the defaults: the import must give exactly them
    stCheck(r == 0 && sameCfg(c, e, d, sizeof d), "NVS v1 set C imports as set C", d);
    cJSON_Delete(x);
  }
  OUT.printf("# cfg selftest: %d pass, %d fail\n", stPass, stFail);
}

static bool v2SimCmd(const char *a);     // v2_input.ino
static bool v2InjectCmd(const char *a);  // v2_input.ino
static bool v2WifiCmd(const char *a);    // v2_wifi.ino
static void v2EnctestCmd(const char *a); // v2_wifi.ino
static void v2InputStatus();             // v2_input.ino
static void v2Identify();                // v2_wifi.ino
static void loopTimePrint(const char *tag);
static void loopTimeReset();
static void webTrace(bool on);                            // Task 60 (v2_wifi.ino)
static bool presetsDirty = true;                          // Task 60: the preset list in /api/cfg is rebuilt after a preset command

static bool v2Command(char *s) {
  char why[160];
  if (!strcmp(s, "cfg") || !strcmp(s, "cfg help")) {
    OUT.println("# cfg show | cfg get <key> | cfg set <key> <value> | cfg save | cfg load | cfg defaults | cfg export | cfg import | cfg selftest | cfg files | cfg describe [key] | also: preset, sim, inject, input, wifi, enctest, identify, looptime");
    return true;
  }
  if (!strncmp(s, "cfg ", 4)) {
    char *a = s + 4;
    while (*a == ' ') a++;
    if (!strcmp(a, "show")) cfgShow();
    else if (!strncmp(a, "get ", 4)) {
      const CfgKey *k = cfgFind(a + 4);
      if (!k) OUT.printf("# cfg get: %s is not a setting\n", a + 4);
      else { cfgCapture(); char v[80]; cfgGetStr(cfg, k, v, sizeof v, false); OUT.printf("# cfg %s=%s\n", k->key, v); }
    }
    else if (!strncmp(a, "set ", 4)) cfgSetCmd(a + 4);
    else if (!strcmp(a, "save")) {
      if (v2SaveDoc()) { String t; fileRead(SETTINGS_PATH, t); OUT.printf("# cfg saved: %s, save #%lu, schema %d, %u bytes\n", SETTINGS_PATH, (unsigned long)setSaves, CFG_SCHEMA, (unsigned)t.length()); }
      else OUT.println("# cfg save FAILED (file system)");
    }
    else if (!strcmp(a, "load")) {
      if (!v2Stopped(why, sizeof why)) { OUT.printf("# cfg load refused: %s\n", why); return true; }
      v2Load(); OUT.printf("# cfg load: %s\n", setWhy);
    }
    else if (!strcmp(a, "defaults")) {
      if (!v2Stopped(why, sizeof why)) { OUT.printf("# cfg defaults refused: %s\n", why); return true; }
      char pass[64]; strcpy(pass, cfg.wifi_pass);
      cfgDefaults(cfg); strcpy(cfg.wifi_pass, pass);
      cfgApplyGains(cfg); cap = cfg.cap; v2ApplyRuntime(false);
      OUT.println("# cfg defaults: every setting at its default (setup password kept; presets and unknown keys kept); in use, cfg save to keep");
    }
    else if (!strcmp(a, "export")) {
      String t;
      if (!fileRead(SETTINGS_PATH, t)) { OUT.println("# cfg export: no settings file (cfg save first)"); return true; }
      // The USB serial is set to drop rather than wait (v1.1: the loop never blocks on a slow PC). A whole file in one
      // burst lost about half its text that way (Task 59), so for this one command it may wait up to 200 ms per write.
#if ARDUINO_USB_CDC_ON_BOOT
      Serial.setTxTimeoutMs(200);
#endif
      OUT.printf("# cfg export begin %s %u bytes (the file as saved; it holds the setup password)\n", SETTINGS_PATH, (unsigned)t.length());
      OUT.println(t);
      OUT.println("# cfg export end");
#if ARDUINO_USB_CDC_ON_BOOT
      Serial.flush();
      Serial.setTxTimeoutMs(0);
#endif
    }
    else if (!strcmp(a, "import")) {
      importOn = true; importBuf = ""; importDepth = 0; importInStr = importEsc = importSeen = false; importStartMs = millis();
      OUT.println("# cfg import: send one JSON object now (10 s); motion settings are taken only with the wheel stopped");
    }
    else if (!strcmp(a, "selftest")) cfgSelftest();
    else if (!strcmp(a, "describe") || !strncmp(a, "describe ", 9)) {   // Task 59: the description of each setting
      const char *one = a[8] ? a + 9 : nullptr;
      while (one && *one == ' ') one++;
      if (one && !*one) one = nullptr;
      if (one && !cfgFind(one)) { OUT.printf("# cfg describe: %s is not a setting\n", one); return true; }
#if ARDUINO_USB_CDC_ON_BOOT
      if (!one && v2Out == &Serial) Serial.setTxTimeoutMs(200);     // 53 lines: let USB wait rather than drop (as cfg export)
#endif
      for (int i = 0; i < CFG_NKEYS; i++) {
        const CfgKey *k = &CFG_KEYS[i];
        if (one && strcmp(one, k->key)) continue;
        char d[80], r[120];
        cfgDefaultStr(k, d, sizeof d); cfgRangeStr(k, r, sizeof r);
        OUT.printf("# cfg describe %s: %s | unit %s | %s, %s | default %s | range %s%s | %s%s%s\n", k->key, k->label, k->unit,
                   CFG_GROUPS[k->group].title, CFG_GROUPS[k->group].advanced ? "Advanced" : "Basic", *d ? d : "(empty)", r,
                   (k->flags & CF_MOTION) ? " | motion: only with the wheel stopped" : "", k->help,
                   k->wordHelp ? " Choices: " : "", k->wordHelp ? k->wordHelp : "");
      }
#if ARDUINO_USB_CDC_ON_BOOT
      if (!one && v2Out == &Serial) { Serial.flush(); Serial.setTxTimeoutMs(0); }
#endif
    }
    else if (!strcmp(a, "files")) {
      if (!fsOk) { OUT.println("# cfg files: no file system"); return true; }
      File root = LittleFS.open("/");
      OUT.printf("# cfg files (%u of %u bytes used):", (unsigned)LittleFS.usedBytes(), (unsigned)LittleFS.totalBytes());
      for (File f = root.openNextFile(); f; f = root.openNextFile()) OUT.printf(" %s=%u", f.name(), (unsigned)f.size());
      OUT.println();
    }
    else if (!strcmp(a, "testcorrupt")) {   // TEST ONLY: cut the settings file short, to prove the recovery at boot
      String t;
      if (!fileRead(SETTINGS_PATH, t)) { OUT.println("# cfg testcorrupt: no settings file"); return true; }
      File f = LittleFS.open(SETTINGS_PATH, "w");
      if (f) { f.print(t.substring(0, t.length() / 2)); f.close(); }
      OUT.printf("# cfg testcorrupt: %s cut from %u to %u bytes (TEST ONLY); restart to see the recovery\n", SETTINGS_PATH, (unsigned)t.length(), (unsigned)(t.length() / 2));
    }
    else OUT.printf("# cfg: %s? (cfg help)\n", a);
    return true;
  }
  if (!strncmp(s, "preset", 6) && (s[6] == ' ' || !s[6])) { presetCmd(s[6] ? s + 7 : ""); presetsDirty = true; return true; }   // Task 60: page list rebuilt
  if (!strncmp(s, "sim", 3) && (s[3] == ' ' || !s[3])) return v2SimCmd(s[3] ? s + 4 : "");
  if (!strncmp(s, "inject", 6) && (s[6] == ' ' || !s[6])) return v2InjectCmd(s[6] ? s + 7 : "");
  if (!strncmp(s, "wifi", 4) && (s[4] == ' ' || !s[4])) return v2WifiCmd(s[4] ? s + 5 : "");
  if (!strncmp(s, "enctest", 7)) { v2EnctestCmd(s + 7); return true; }
  if (!strcmp(s, "input")) { v2InputStatus(); return true; }
  if (!strcmp(s, "identify")) { v2Identify(); return true; }
  if (!strcmp(s, "looptime")) { loopTimePrint(""); loopTimeReset(); return true; }
  if (!strncmp(s, "lpdiag", 6)) {                         // Task 60: loop() profile and web request trace
    const char *a = s + 6; while (*a == ' ') a++;
    if (!strcmp(a, "on") || !strcmp(a, "quiet")) { lpdOn = true; lpdGaps = lpdGapMax = lpdPasses = 0; webTrace(!strcmp(a, "on")); }   // quiet: no request trace
    else if (!strcmp(a, "off")) { lpdOn = false; webTrace(false); }
    OUT.printf("# lpdiag %s: %lu passes, %lu longer than 20 ms, longest %lu us (each long pass printed as # lpgap; web requests as # rq)\n",
               lpdOn ? "on" : "off", (unsigned long)lpdPasses, (unsigned long)lpdGaps, (unsigned long)lpdGapMax);
    return true;
  }
  if (!strncmp(s, "vstat", 5) && (s[5] == ' ' || !s[5])) { vstatCmd(s[5] ? s + 6 : ""); return true; }   // Task 59
  if (!strcmp(s, "drive")) { wdPrint(); return true; }                                                   // Task 59
  return false;
}
