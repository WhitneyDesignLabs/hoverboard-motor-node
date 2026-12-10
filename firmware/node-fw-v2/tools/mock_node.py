"""A PC stand-in for the node's setup page API, on 127.0.0.1 only (Task 59). Used to work on web/page.html and its
browser test without a node or a Wi-Fi connection to one. It is NOT the firmware: the real checks are the
node's, and every gate runs against the node itself.

    python mock_node.py <apicfg.json> [port]        (apicfg.json from: host_tests.exe --apicfg <file>)

Serves / (web/page.html, gzipped as the node does), /api/cfg, /api/status, /api/cmd (cfg set/save/defaults/describe,
preset load/save, identify, wifi off, drive ...), /api/import, /settings.json. Range checks copy the firmware's
reply texts closely enough to exercise the page. GET /mock/<word> changes the made-up inputs: pot, ibus, lost, move,
fault, clear. Stdlib only.
"""
import gzip
import json
import math
import os
import sys
import time
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer

HERE = os.path.dirname(os.path.abspath(__file__))
PAGE = os.path.join(HERE, "..", "web", "page.html")
CFG = json.load(open(sys.argv[1], encoding="utf-8"))
KEYS = {k["k"]: k for k in CFG["keys"]}
SAVED = {k: v["v"] for k, v in KEYS.items()}
T0 = time.time()
ST = {"scenario": "", "fault": "", "move": False,
      "drive": {"state": "off", "armed": False, "why": "", "by": "", "top": 0.5, "slider": 0, "beats": 0, "last_stop_ms": -1}}
DR = {"tok": None, "beat": 0.0, "v": 0.0, "t": time.time(), "seq": 0, "stop_at": 0.0}     # the stand-in's drive panel (Task 60), no real dynamics


def drive_tick():
    d, now = ST["drive"], time.time()
    if d["armed"] and now - DR["beat"] > 0.5:
        d.update(state="off", armed=False, why=f"no heartbeat from the page for {int((now - DR['beat']) * 1000)} ms")
        DR["stop_at"] = now
    want = d["slider"] * d["top"] if d["armed"] else 0.0
    step = 2.0 * (now - DR["t"])
    DR["v"] = want if abs(want - DR["v"]) <= step else DR["v"] + math.copysign(step, want - DR["v"])
    DR["t"] = now
    d["stop_ago_ms"] = int((now - DR["stop_at"]) * 1000) if DR["stop_at"] else -1


def drive_cmd(body, ip):
    drive_tick()
    w = body.split()
    d = ST["drive"]
    if len(w) < 2:
        return "refused: usage arm|beat|disarm|stop|brake <page token> [slider -1..1]\n"
    sl = max(-1.0, min(1.0, float(w[2]))) if len(w) > 2 else 0.0
    seq = int(w[3]) if len(w) > 3 else 0
    d["stop_ago_ms"] = int((time.time() - DR["stop_at"]) * 1000) if DR["stop_at"] else -1
    if w[0] == "beat":
        if d["armed"] and w[1] == DR["tok"] and seq > DR["seq"]:
            DR["beat"] = time.time(); d["slider"] = sl; d["beats"] += 1; DR["seq"] = seq
            r = "ok\n"
        elif d["armed"] and w[1] == DR["tok"]:
            r = "late\n"
        else:
            r = f"not armed: {d['why']}\n"
        if len(w) > 4 and w[4] == "s":
            s = status()
            r += json.dumps({k: s[k] for k in ("mode", "tps", "vt", "duty", "dir", "brake", "loop", "armed", "phase", "drive", "fault", "lock", "off_in_s") if k in s})
        return r
    if w[0] in ("stop", "brake", "disarm"):
        d.update(state="off", armed=False, why={"stop": "STOP on the page", "brake": "BRAKE on the page", "disarm": "ARM switched off on the page"}[w[0]])
        DR["stop_at"] = time.time()
        return {"stop": "stopped", "brake": "braking", "disarm": "disarmed"}[w[0]] + "\n"
    if w[0] == "arm":
        if val("mode") != "serial":
            return f"refused: the drive panel works only in mode serial (mode is {val('mode')})\n"
        if abs(sl) > 0.02:
            return f"refused: the slider is not at zero ({sl:+.2f}): set it to 0 first\n"
        if abs(DR["v"]) > 0.02:
            return "refused: the wheel is turning: wait until it is still\n"
        DR["tok"], DR["beat"], DR["seq"] = w[1], time.time(), seq
        d.update(state="armed", armed=True, why=f"armed by {ip}", by=ip, slider=0, beats=0)
        return f"armed: top speed {d['top']:.2f} turns/s; heartbeat needed every 500 ms\n"
    return "refused: usage arm|beat|disarm|stop|brake <page token> [slider -1..1]\n"


def val(k):
    return KEYS[k]["v"]


def cfg_set(k, v):
    if k not in KEYS:
        return f"# cfg set: {k} is not a setting\n"
    m = KEYS[k]
    t = m["t"]
    if t in ("float", "int"):
        try:
            x = float(v)
        except ValueError:
            return f'# cfg set refused: {k}: not a number ("{v}")\n'
        if x < m["lo"] or x > m["hi"]:
            return f"# cfg set refused: {k}: {x:g} is outside {m['lo']:g}..{m['hi']:g}\n"
        if t == "int" and x != int(x):
            return f"# cfg set refused: {k}: whole numbers only\n"
        v = f"{x:g}"
    elif t == "enum" and v not in m["w"].split("|"):
        return f'# cfg set refused: {k}: want one of {m["w"]} ("{v}")\n'
    elif t == "bool":
        if v not in ("true", "false"):
            return f'# cfg set refused: {k}: want true or false ("{v}")\n'
    elif t == "str":
        v = v.strip('"')
        if len(v) < m.get("minlen", 0):
            return f"# cfg set refused: {k}: length {len(v)}, want {m.get('minlen', 0):g}.. characters\n"
    if m.get("m") and status()["lock"]:
        return f"# cfg set refused: {k} changes motion and {status()['lock']}\n"
    if m.get("s"):
        m["v"] = "********"
        return f"# cfg {k}=******** (in use; cfg save to keep)\n"
    m["v"] = v
    return f"# cfg {k}={v} (in use; cfg save to keep)\n"


def status():
    t = time.time() - T0
    mode = val("mode")
    s = {"ap": "WDL-mock-node-0000", "name": val("name"), "machine": val("machine"), "position": val("position"),
         "side": val("side"), "fwd": val("fwd_dir"), "chip": "0000", "fw": "mock (not firmware)", "mode": mode, "sim": True,
         "tps": 0.0, "vt": 0.0, "speed_max": float(val("speed_max")), "duty": 0.0, "cap": float(val("cap")), "dir": "F",
         "brake": False, "loop": "off", "armed": False, "phase": "idle", "now": "-", "fault": ST["fault"], "note": "",
         "unsaved": any(KEYS[k]["v"] != SAVED[k] for k in KEYS), "lock": "", "clients": 1, "off_in_s": 300 - int(t) % 300,
         "up_s": int(t), "in": {}}
    if ST["move"]:
        s["tps"] = round(0.45 * math.sin(t / 3), 3)
        s["duty"] = round(abs(s["tps"]) * 9 + 1, 1)
        s["dir"] = "R" if s["tps"] > 0 else "F"
        s["loop"] = "v"
        s["lock"] = "the wheel is turning: wait until it is still"
    if mode == "pot":
        raw = int(2000 + 1800 * math.sin(t / 4))
        thr = max(0.0, min(1.0, (raw - 100) / 3800))
        s["in"] = {"cmd": thr, "enable": True, "brake": False, "valid": True,
                   "pot": {"raw": raw, "thr": round(thr, 3), "rev": int(t / 5) % 2, "brk": 0, "en": 0,
                           "rev_fit": True, "brk_fit": True, "en_fit": True}}
        s["now"] = "throttle not at neutral (safe start)"
        s["note"] = "Not running: " + s["now"]
    if mode == "ibus":
        lost = ST["scenario"] == "lost"
        s["in"] = {"cmd": 0.5, "enable": True, "brake": False, "valid": not lost,
                   "ibus": {"valid": not lost, "why": "no valid iBUS frame for 812 ms" if lost else "", "have": True, "good": 1234 + int(t * 140),
                            "bad": 2, "age": 812 if lost else 6, "thr_ch": 2, "thr_us": 1750, "steer_ch": 1, "steer_us": 1500,
                            "brake_ch": 0, "brake_us": 0, "en_ch": 5, "en_us": 2000, "thr": 0.5, "steer": 0.0}}
        s["now"] = "no valid iBUS frame for 812 ms" if lost else "Wi-Fi setup mode on"
        s["note"] = "Not running: " + s["now"]
    drive_tick()
    s["drive"] = ST["drive"]
    if ST["drive"]["armed"] or abs(DR["v"]) > 0.001:
        s["tps"] = round(DR["v"], 3); s["vt"] = round(ST["drive"]["slider"] * ST["drive"]["top"], 3) if ST["drive"]["armed"] else 0.0
        s["armed"] = ST["drive"]["armed"]
        if ST["drive"]["armed"]:
            s["lock"] = "the drive panel is armed: disarm it first"
    return s


class H(BaseHTTPRequestHandler):
    def log_message(self, *a):
        pass

    def send(self, code, body, ctype="text/plain", gz=False):
        b = body.encode() if isinstance(body, str) else body
        if gz:
            b = gzip.compress(b, mtime=0)
        self.send_response(code)
        self.send_header("Content-Type", ctype)
        if gz:
            self.send_header("Content-Encoding", "gzip")
        self.send_header("Content-Length", str(len(b)))
        self.end_headers()
        self.wfile.write(b)

    def do_GET(self):
        p = self.path.split("?")[0]
        if p == "/":
            return self.send(200, open(PAGE, "rb").read(), "text/html; charset=utf-8", gz=True)
        if p == "/api/status":
            return self.send(200, json.dumps(status()), "application/json")
        if p == "/api/cfg":
            return self.send(200, json.dumps(CFG), "application/json")
        if p == "/settings.json":
            d = {k: m["v"] for k, m in KEYS.items() if not m.get("s")}
            return self.send(200, json.dumps(d, indent=1), "application/json")
        if p.startswith("/mock/"):
            w = p[6:]
            if w in ("pot", "ibus", "serial"):
                KEYS["mode"]["v"] = w
            elif w == "lost":
                ST["scenario"] = "lost"
            elif w == "move":
                ST["move"] = not ST["move"]
            elif w == "fault":
                ST["fault"] = "speed loop fault: runaway (clear it with the enable input off and on, or clear on USB)"
            elif w == "clear":
                ST["fault"] = ""; ST["scenario"] = ""
            return self.send(200, "ok\n")
        self.send(404, "not here\n")

    def do_POST(self):
        n = int(self.headers.get("Content-Length", 0))
        body = self.rfile.read(n).decode()
        if self.path == "/api/drive":
            return self.send(200, drive_cmd(body, self.client_address[0]))
        if self.path == "/api/import":
            try:
                d = json.loads(body)
            except ValueError:
                return self.send(200, "# cfg import refused: not valid JSON\n")
            bad = sum(1 for k, v in d.items() if k in KEYS and "refused" in cfg_set(k, str(v).lower() if isinstance(v, bool) else str(v)))
            unk = sum(1 for k in d if k not in KEYS)
            return self.send(200, f"# cfg import: accepted ({bad} value(s) refused, {unk} unknown key(s) kept); in use, cfg save to keep\n")
        c = body.strip()
        if c.startswith("cfg set "):
            parts = c[8:].split(" ", 1)
            return self.send(200, cfg_set(parts[0], parts[1] if len(parts) > 1 else ""))
        if c == "cfg save":
            for k in KEYS:
                SAVED[k] = KEYS[k]["v"]
            return self.send(200, "# cfg saved: /settings.json, save #9, schema 2, 950 bytes\n")
        if c == "cfg defaults":
            for k, m in KEYS.items():
                if not m.get("s"):
                    m["v"] = m["d"]
            return self.send(200, "# cfg defaults: every setting at its default (setup password kept; presets and unknown keys kept); in use, cfg save to keep\n")
        if c.startswith("preset load "):
            KEYS["gainset"]["v"] = c[12:]
            return self.send(200, f"# preset load {c[12:]}: gains in use\n")
        if c == "identify":
            return self.send(200, "# identify: LED flashes white for 10 s\n")
        if c.startswith("drive"):
            return self.send(200, "# drive (mock): " + c + "\n")
        return self.send(200, "refused: not a command the page may send: " + c + "\n")


if __name__ == "__main__":
    port = int(sys.argv[2]) if len(sys.argv) > 2 else 8099
    print(f"mock node on http://127.0.0.1:{port}/ (not firmware)", flush=True)
    ThreadingHTTPServer(("127.0.0.1", port), H).serve_forever()
