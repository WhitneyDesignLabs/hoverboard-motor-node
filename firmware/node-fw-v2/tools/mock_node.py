"""A PC stand-in for the node's setup page API, on 127.0.0.1 only (Task 59). Used to work on web/page.html and its
browser test (page_cdp.py) without a node or a Wi-Fi excursion. It is NOT the firmware: the real checks are the
node's, and every gate runs against the node itself.

    python mock_node.py <apicfg.json> [port]        (apicfg.json from: host_tests.exe --apicfg <file>)

Serves / (web/page.html, gzipped as the node does), /api/cfg, /api/status, /api/cmd (cfg set/save/defaults/describe,
preset load/save, identify, wifi off, drive ...), /api/import, /settings.json. Range checks copy the firmware's
reply texts closely enough to exercise the page. GET /mock/<word> changes the made-up inputs: pot, ibus, lost, move,
fault, clear. Stdlib only.

Task 74: BRAKE on the armed page is held: "brake" (the press) and heartbeats with "b" in their flags hold it, a counted
heartbeat without "b" lets it go. Held: the wheel brakes to 0, the page stays armed. Let go: brake_release resume ramps
the target toward the slider at ramp_up (the firmware, since v2.7, starts from the wheel's own speed when it still turns
that way; this stand-in starts from 0); neutral waits for the slider at 0 (drive.ready false meanwhile). A lost
heartbeat with the brake held is a STOP. The status carries drive.brk_held, drive.release and drive.ready as the node's.
Its arm reply is shorter than the firmware's (which also gives drive_max, speed_max, the ramps, reverse and brake_mode).

Task 82 (v2.8): /api/status carries iface, flt, stop and stops as the firmware's (codes as NODE-INTERFACE.md: the page
STOP 15, ARM off 16, lost heartbeat 17, BRAKE 12; /mock/fault latches flt 3, runaway). cfg save is refused while the
stand-in wheel moves, with the firmware's text. Not modelled: the USB side (the command watchdog, id), which the
page never uses.

Task 89 (v2.11, iface 4): /api/status carries unlock, src, pass_default and mm (motor measure); in mode ibus the
receiver part carries ch14, auto_ch, auto_us and usb_v. /api/drive takes "measure <tok> 0 <seq>" and "mbeat <tok> 0 <seq>
[s]": a made-up 6 s run with the same 500 ms dead-man, ending with motor B's numbers (nothing moves). /api/cmd takes
cfg factory confirm, motor save, motor discard. Speeds above 3 turns/s are refused unless unlock is true, and unlock
false brings them back to 3, as the firmware does. GET /mock/usb flips the handover source in mode ibus.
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
STOPS = {"last": 0, "count": 0}   # Task 82: the stop log, as the firmware's stop= and stops=
ST = {"scenario": "", "fault": "", "move": False,
      "drive": {"state": "off", "armed": False, "why": "", "by": "", "top": 0.5, "slider": 0, "beats": 0, "last_stop_ms": -1}}
# the stand-in's drive panel (Task 60), no real dynamics. Task 74: brk = BRAKE held, vt = the target (machine sign),
# ready = the drive follows the slider (false after a brake with brake_release neutral, until the slider is at 0)
DR = {"tok": None, "beat": 0.0, "v": 0.0, "t": time.time(), "seq": 0, "stop_at": 0.0, "brk": False, "vt": 0.0, "ready": True}
# Task 89: the stand-in motor measure (no dynamics: a 6 s run, then motor B's numbers)
MM = {"st": "none", "tok": None, "beat": 0.0, "t0": 0.0, "seq": 0, "msg": "", "saved": False, "cur": None}
MM_PROP = {"kp": 1.56, "ki": 23.9, "kv": 5.47, "d0": 0.78, "slope": 60.0}
MM_RES = [{"n": 3, "start": 1.30, "slope": 60.0, "zero": 0.78}, {"n": 3, "start": 1.30, "slope": 60.0, "zero": 0.78}]
SPEED_KEYS = ("speed_max", "drive_max", "vmax")


def mm_tick():
    now = time.time()
    if MM["st"] == "running":
        if now - MM["beat"] > 0.5:
            MM.update(st="failed", msg=f"stopped: no heartbeat from the page for {int((now - MM['beat']) * 1000)} ms (motor measure)")
            STOPS["last"] = 17; STOPS["count"] += 1
        elif now - MM["t0"] > 6:
            MM.update(st="done", msg="measured in 6.0 s")


def mm_status():
    mm_tick()
    m = {"st": MM["st"]}
    if MM["st"] == "none":
        return m
    el = time.time() - MM["t0"]
    m.update(by="page", ph="measure" if MM["st"] == "running" else MM["st"], dir="F" if el < 3 else "R", msg=MM["msg"], warn="",
             proposed=MM["st"] == "done", saved=MM["saved"],
             res=MM_RES if MM["st"] == "done" else [{"n": 0, "start": 0, "slope": 0, "zero": 0}] * 2, cur=MM["cur"])
    if MM["st"] == "done":
        m["prop"] = MM_PROP
    return m


def brk_set(held):
    if held == DR["brk"]:
        return
    DR["brk"] = held
    if held:
        DR["vt"] = 0.0
        if val("brake_release") == "neutral":
            DR["ready"] = False


def drive_tick():
    d, now = ST["drive"], time.time()
    dt = now - DR["t"]
    if d["armed"] and now - DR["beat"] > 0.5:
        why = f"no heartbeat from the page for {int((now - DR['beat']) * 1000)} ms" + (" (BRAKE held)" if DR["brk"] else "")
        d.update(state="off", armed=False, why=why)
        DR["stop_at"] = now; DR["brk"] = False
        STOPS["last"] = 17; STOPS["count"] += 1
    if d["armed"] and not DR["ready"] and not DR["brk"] and abs(d["slider"]) < 0.02:
        DR["ready"] = True
    want = d["slider"] * d["top"] if d["armed"] and DR["ready"] and not DR["brk"] else 0.0
    up = float(val("speed_max")) / max(0.1, float(val("ramp_up_s"))) * dt   # Task 91: seconds to top speed
    if DR["brk"]:
        DR["vt"] = 0.0
    else:
        DR["vt"] = want if abs(want - DR["vt"]) <= up else DR["vt"] + math.copysign(up, want - DR["vt"])
    step = (5.0 if DR["brk"] else 2.0) * dt          # the wheel follows the target; the brake stops it faster
    DR["v"] = DR["vt"] if abs(DR["vt"] - DR["v"]) <= step else DR["v"] + math.copysign(step, DR["vt"] - DR["v"])
    DR["t"] = now
    d["stop_ago_ms"] = int((now - DR["stop_at"]) * 1000) if DR["stop_at"] else -1
    d.update(brk_held=DR["brk"], release=val("brake_release"), ready=bool(d["armed"] and DR["ready"]))


def drive_cmd(body, ip):
    drive_tick()
    w = body.split()
    d = ST["drive"]
    if len(w) < 2:
        return "refused: usage arm|beat|disarm|stop|brake|measure|mbeat <page token> [slider -1..1]\n"
    if w[0] in ("measure", "mbeat"):                                   # Task 89
        seq = int(w[3]) if len(w) > 3 else 0
        mm_tick()
        if w[0] == "measure":
            if val("mode") != "serial":
                return f"refused: motor measure works in mode serial (mode is {val('mode')})\n"
            if d["armed"] or abs(DR["v"]) > 0.02 or ST["move"]:
                return "refused: the wheel is turning: wait until it is still\n"
            MM.update(st="running", tok=w[1], beat=time.time(), t0=time.time(), seq=seq, msg="", saved=False,
                      cur={k: round(float(val(k)), 2) for k in ("kp", "ki", "kv", "d0")})
            return "measuring\n"
        if MM["st"] == "running" and w[1] == MM["tok"] and seq > MM["seq"]:
            MM["beat"], MM["seq"] = time.time(), seq; r = "ok\n"
        elif MM["st"] == "running" and w[1] == MM["tok"]:
            r = "late\n"
        else:
            r = f"not measuring: {MM['msg'] or '-'}\n"
        if len(w) > 4 and "s" in w[4]:
            s = status()
            r += json.dumps({k: s[k] for k in ("mode", "tps", "duty", "dir", "brake", "loop", "armed", "mm", "lock", "off_in_s")})
        return r
    sl = max(-1.0, min(1.0, float(w[2]))) if len(w) > 2 else 0.0
    seq = int(w[3]) if len(w) > 3 else 0
    d["stop_ago_ms"] = int((time.time() - DR["stop_at"]) * 1000) if DR["stop_at"] else -1
    armed_brake = w[0] == "brake" and d["armed"] and w[1] == DR["tok"]      # Task 74: the press, from the armed page
    if w[0] == "beat" or armed_brake:
        flags = w[4] if len(w) > 4 else ""
        if d["armed"] and w[1] == DR["tok"] and seq > DR["seq"]:
            DR["beat"] = time.time(); d["slider"] = sl; d["beats"] += 1; DR["seq"] = seq
            brk_set(armed_brake or "b" in flags)
            r = "braking (held)\n" if armed_brake else "ok\n"
        elif d["armed"] and w[1] == DR["tok"]:
            r = "late\n"
        else:
            r = f"not armed: {d['why']}\n"
        if "s" in flags:
            s = status()
            r += json.dumps({k: s[k] for k in ("mode", "fwd", "tps", "vt", "tps_fwd", "vt_fwd", "duty", "dir", "brake", "loop", "armed", "phase", "drive", "fault", "lock", "off_in_s") if k in s})
        return r
    if w[0] in ("stop", "brake", "disarm"):
        mm_tick()
        if w[0] == "stop" and MM["st"] == "running":
            MM.update(st="failed", msg="stopped: STOP on the page"); STOPS["last"] = 15; STOPS["count"] += 1
        if d["armed"]:
            STOPS["last"] = {"stop": 15, "brake": 12, "disarm": 16}[w[0]]; STOPS["count"] += 1
        d.update(state="off", armed=False, why={"stop": "STOP on the page", "brake": "BRAKE on the page", "disarm": "ARM switched off on the page"}[w[0]])
        DR["stop_at"] = time.time(); DR["brk"] = False
        return {"stop": "stopped", "brake": "braking", "disarm": "disarmed"}[w[0]] + "\n"
    if w[0] == "arm":
        if val("mode") != "serial":
            return f"refused: the drive panel works only in mode serial (mode is {val('mode')})\n"
        if abs(sl) > 0.02:
            return f"refused: the slider is not at zero ({sl:+.2f}): set it to 0 first\n"
        if abs(DR["v"]) > 0.02:
            return "refused: the wheel is turning: wait until it is still\n"
        DR["tok"], DR["beat"], DR["seq"], DR["brk"], DR["ready"], DR["vt"] = w[1], time.time(), seq, False, True, 0.0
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
    if k in SPEED_KEYS and float(v) > 3 and val("unlock") != "true":      # Task 89
        return f"# cfg set refused: {k}: {float(v):g} is above 3 (speed unlock is off)\n"
    if k == "unlock" and v == "false":
        for sk in SPEED_KEYS:
            if float(KEYS[sk]["v"]) > 3:
                KEYS[sk]["v"] = "3"
    if m.get("s"):
        m["v"] = "********"
        return f"# cfg {k}=******** (in use; cfg save to keep)\n"
    m["v"] = v
    return f"# cfg {k}={v} (in use; cfg save to keep)\n"


def ap_name(machine, position, id4="0000"):
    """The firmware's cfgApName (src/cfgschema.h, Task 79): HoverNode-..., at most 32 characters."""
    clean = lambda x: "".join(c if c.isascii() and c.isalnum() else "-" for c in x[:16])
    m, p = clean(machine), clean(position)
    if m and p:
        room = 32 - len("HoverNode") - len(id4) - 3
        while len(m) + len(p) > room:
            if len(m) >= len(p): m = m[:-1]
            else: p = p[:-1]
    while len(m) > 1 and m.endswith("-"): m = m[:-1]
    while len(p) > 1 and p.endswith("-"): p = p[:-1]
    if m and p:
        return f"HoverNode-{m}-{p}-{id4}"
    return f"HoverNode-{m}-{id4}" if m else f"HoverNode-{id4}"


def status():
    t = time.time() - T0
    mode = val("mode")
    s = {"ap": ap_name(val("machine"), val("position")), "name": val("name"), "machine": val("machine"), "position": val("position"),
         "side": val("side"), "fwd": val("fwd_dir"), "chip": "0000", "fw": "mock (not firmware)", "mode": mode, "sim": True,
         "tps": 0.0, "vt": 0.0, "speed_max": float(val("speed_max")), "duty": 0.0, "cap": float(val("cap")), "dir": "F",
         "brake": False, "loop": "off", "armed": False, "phase": "idle", "now": "-", "fault": ST["fault"], "note": "",
         "unsaved": any(KEYS[k]["v"] != SAVED[k] for k in KEYS), "lock": "", "clients": 1, "off_in_s": 300 - int(t) % 300,
         "up_s": int(t), "in": {}, "iface": 5, "unlock": val("unlock") == "true", "src": "-", "pass_default": True, "flt": 3 if ST["fault"] else 0, "stop": STOPS["last"], "stops": STOPS["count"],
         # Task 84 (v2.9): en (null in serial mode), rx ("-" outside radio mode), rxsame (ms; null outside radio mode).
         # The mock has no radio: in mode ibus it says "same" with the time since it started, which is what a node
         # whose receiver repeats one frame shows.
         "en": None if mode == "serial" else True, "rx": "same" if mode == "ibus" else "-",
         "rxsame": int(t * 1000) if mode == "ibus" else None}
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
        flagged = ST["scenario"] == "flagged"          # Task 79: the receiver's lost-link mark
        why = "no valid iBUS frame for 812 ms" if lost else "signal lost (flagged)" if flagged else ""
        s["in"] = {"cmd": 0.5, "enable": True, "brake": False, "valid": not (lost or flagged),
                   "ibus": {"valid": not (lost or flagged), "why": why, "have": True, "good": 1234 + int(t * 140),
                            "same_ms": 40, "frozen_ms": float(val("ibus_frozen_ms")), "frozen": False,
                            "flag_rule": val("ibus_flag_lost") == "true", "flag_ch": 2 if flagged else 0,
                            "flag_word": 0x23E8 if flagged else 0, "flag_n": 57 if flagged else 0,
                            "flag_last_ch": 2 if flagged else 0, "flag_last_word": 0x23E8 if flagged else 0,
                            "bad": 2, "age": 812 if lost else 6, "thr_ch": 2, "thr_us": 1750, "steer_ch": 1, "steer_us": 1500,
                            "brake_ch": 0, "brake_us": 0, "en_ch": 5, "en_us": 2000, "thr": 0.5, "steer": 0.0,
                            "ch14": 1532, "auto_ch": int(float(val("ibus_auto"))), "auto_us": 2000 if ST.get("usb") else 1000,
                            "usb_v": False}}
        s["src"] = "usb" if ST.get("usb") else "radio"
        s["now"] = why or "Wi-Fi setup mode on"
        s["note"] = "Not running: " + s["now"]
    drive_tick()
    s["drive"] = ST["drive"]
    s["mm"] = mm_status()
    if MM["st"] == "running":
        s["lock"] = "motor measure is running"
    if ST["drive"]["armed"] or abs(DR["v"]) > 0.001:
        # Task 73: as the firmware: DR["v"] is the machine's sign (+ = forward); tps / vt carry the count sign
        # (fwd_dir F: forward counts down), tps_fwd / vt_fwd the machine's; DIR follows the counts (+ = R)
        fs = -1.0 if val("fwd_dir") == "F" else 1.0
        vf = DR["vt"] if ST["drive"]["armed"] else 0.0
        s["tps"] = round(DR["v"] * fs, 3); s["vt"] = round(vf * fs, 3)
        if abs(DR["v"]) > 0.001:
            s["dir"] = "R" if s["tps"] > 0 else "F"; s["duty"] = round(abs(DR["v"]) * 9 + 1, 1)
        s["armed"] = ST["drive"]["armed"]
        if DR["brk"]:
            s["brake"] = True; s["phase"] = "brake-held"; s["duty"] = 0.0; s["loop"] = "off"
        if ST["drive"]["armed"]:
            s["lock"] = "the drive panel is armed: disarm it first"
    fs = -1.0 if val("fwd_dir") == "F" else 1.0
    s["tps_fwd"] = round(s["tps"] * fs, 3) + 0.0; s["vt_fwd"] = round(s["vt"] * fs, 3) + 0.0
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
            elif w in ("lost", "flagged"):
                ST["scenario"] = w
            elif w == "usb":
                ST["usb"] = not ST.get("usb")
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
            if ST["move"] or abs(DR["v"]) > 0.001 or abs(DR["vt"]) > 0.001:
                return self.send(200, "# cfg save refused: loop off and duty 0 first (the wheel is being driven)\n")
            for k in KEYS:
                SAVED[k] = KEYS[k]["v"]
            return self.send(200, "# cfg saved: /settings.json, save #9, schema 2, 950 bytes\n")
        if c == "cfg defaults":
            for k, m in KEYS.items():
                if not m.get("s"):
                    m["v"] = m["d"]
            return self.send(200, "# cfg defaults: every setting at its default (setup password kept; presets and unknown keys kept); in use, cfg save to keep\n")
        if c == "cfg factory confirm":                                  # Task 89
            if ST["move"] or ST["drive"]["armed"] or MM["st"] == "running":
                return self.send(200, "# cfg factory refused: the wheel is turning: wait until it is still\n")
            for k, m in KEYS.items():
                m["v"] = m["d"]; SAVED[k] = m["d"]
            return self.send(200, "# cfg factory: every setting at its default and saved (setup password hovernode, speed unlock off)\n")
        if c == "motor save":
            if MM["st"] != "done" or MM["saved"]:
                return self.send(200, "# motor save refused: no result to save (motor measure first)\n")
            for k in ("kp", "ki", "kv", "d0"):
                KEYS[k]["v"] = f"{MM_PROP[k]:g}"; SAVED[k] = KEYS[k]["v"]
            KEYS["gainset"]["v"] = SAVED["gainset"] = "measured"; MM["saved"] = True
            return self.send(200, "# motor save: kp 1.56 ki 23.9 kv 5.47 d0 0.78 in use and saved (gainset measured; save #10)\n")
        if c == "motor discard":
            had = MM["st"] != "none"
            MM.update(st="none", msg="", saved=False)
            return self.send(200, f"# motor discard: {'result forgotten' if had else 'nothing to forget'}; the settings are as they were\n")
        if c == "motor result":
            return self.send(200, "# motor result: " + (MM["msg"] or "none") + "\n")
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
