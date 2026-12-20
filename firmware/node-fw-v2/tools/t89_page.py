"""Task 89: the setup page's v2.11 parts, against tools/mock_node.py (no node, no port). Headless Edge as page_cdp.py.

    C:\\Python314\\python.exe t89_page.py <base url> <out dir>

At 1280 and 400 px:
- the speed unlock: no mark while it is off; a speed above 3 is refused; unlock on: the SPEED UNLOCKED mark shows and
  5 turns/s is taken; unlock off: the mark goes and the speed is back at 3;
- Measure this motor: Measure, heartbeats (mbeat) every ~100 ms, the run ends, the per-direction table and the proposed
  gains beside the ones in use; Discard leaves every gain as it was; a second run, STOP ends it at once (no result);
  a third run, Save (two presses) puts kp 1.56 ki 23.9 kv 5.47 d0 0.78 in use, gainset "measured";
- Factory settings: one press only asks (the button says Press again); the second sends cfg factory confirm: unlock
  off, every setting at its default, nothing unsaved;
- in mode ibus the channel table shows the handover row and channel 14 as a number;
- no pop-ups, the drive panel never armed (the measure is the only /api/drive user), nothing runs off the side.
"""
import json
import os
import shutil
import subprocess
import sys
import tempfile
import time
import urllib.request

from page_cdp import EDGE, Page


def get(url):
    return urllib.request.urlopen(url, timeout=5).read().decode()


def post(url, body):
    return urllib.request.urlopen(urllib.request.Request(url, data=body.encode(), method="POST"), timeout=5).read().decode()


def main():
    base, out = sys.argv[1].rstrip("/"), sys.argv[2]
    os.makedirs(out, exist_ok=True)
    res = []

    def check(name, ok, detail=""):
        res.append({"check": name, "pass": bool(ok), "detail": detail})
        print(f"{'PASS' if ok else 'FAIL'} {name} | {str(detail)[:300]}", flush=True)

    st = lambda: json.loads(get(base + "/api/status"))
    cfgv = lambda: {k["k"]: k["v"] for k in json.loads(get(base + "/api/cfg"))["keys"]}
    prof = tempfile.mkdtemp(prefix="wdl-edge-")
    port = 9336
    edge = subprocess.Popen([EDGE, "--headless=new", f"--remote-debugging-port={port}", f"--user-data-dir={prof}",
                             "--no-first-run", "--no-default-browser-check", "--disable-extensions", "--disable-sync",
                             "--disable-background-networking", "--disable-component-update", "--window-size=1280,900",
                             "about:blank"], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    try:
        for _ in range(60):
            try:
                urllib.request.urlopen(f"http://127.0.0.1:{port}/json/version", timeout=1); break
            except Exception:  # noqa: BLE001
                time.sleep(0.25)
        p = Page(port)
        p.call("Network.enable"); p.call("Page.enable"); p.call("Runtime.enable")
        p.call("Page.addScriptToEvaluateOnNewDocument", {"source": "window.__asked=[];window.confirm=m=>{window.__asked.push('confirm: '+m);return false};window.alert=m=>{window.__asked.push('alert: '+m)};window.prompt=m=>{window.__asked.push('prompt: '+m);return null};"})
        get(base + "/mock/clear"); get(base + "/mock/serial")
        s0 = st()
        check("/api/status: iface 4 or later, unlock false, src, mm", (s0.get("iface") or 0) >= 4 and s0.get("unlock") is False and "src" in s0 and "mm" in s0,
              {k: s0.get(k) for k in ("iface", "unlock", "src", "mm")})
        for w, mob in ((1280, False), (400, True)):
            p.events.clear()
            p.view(w, 900, mob)
            p.call("Page.navigate", {"url": base + "/"})
            ok = p.wait("document.body && document.body.dataset.ready==='1' && document.body.dataset.link==='live'", 20)
            check(f"{w} px: page up", ok)
            # ---- the speed unlock
            hid = p.js("document.getElementById('unl').hidden")
            r = post(base + "/api/cmd", "cfg set speed_max 5")
            check(f"{w} px: unlock off: no mark, speed_max 5 refused", hid is True and "above 3" in r, [hid, r.strip()])
            post(base + "/api/cmd", "cfg set unlock true")
            shown = p.wait("!document.getElementById('unl').hidden && document.getElementById('unl').offsetWidth>0", 6)
            r = post(base + "/api/cmd", "cfg set speed_max 5")
            p.shot(os.path.join(out, f"t89_{w}_unlocked.png"), w, mob)
            ov = p.js("document.documentElement.scrollWidth-document.documentElement.clientWidth")
            check(f"{w} px: unlock on: SPEED UNLOCKED shows, speed_max 5 taken, nothing off the side", shown and "speed_max=5" in r and ov <= 0,
                  [shown, r.strip(), ov])
            post(base + "/api/cmd", "cfg set unlock false")
            gone = p.wait("document.getElementById('unl').hidden", 6)
            check(f"{w} px: unlock off: the mark goes, speed_max back to 3", gone and cfgv()["speed_max"] == "3", [gone, cfgv()["speed_max"]])
            post(base + "/api/cmd", "cfg set speed_max 1")
            nob = p.js("document.getElementById('mbtns').offsetHeight")
            check(f"{w} px: before any run, no Save or Discard on screen", nob == 0, f"{nob} px high")
            # ---- measure: Discard
            p.wait("document.body.dataset.settled==='1'", 10)
            kp0 = cfgv()["kp"]
            p.js("document.getElementById('mgo').click()")
            run = p.wait("/^Measuring/.test(document.getElementById('mstate').textContent)", 5)
            n0 = p.js("mN"); time.sleep(1.0); n1 = p.js("mN")
            check(f"{w} px: Measure starts it; heartbeats go (about 10 a second)", run and n1 - n0 >= 7, f"{n1 - n0} mbeat in 1 s")
            done = p.wait("(()=>{const t=document.getElementById('mstate').textContent;return /^Done/.test(t)&&!document.getElementById('mbtns').hidden&&t})()", 12)
            tab = p.js("[...document.querySelectorAll('#mres table.mt')].map(t=>t.innerText.replace(/\\s+/g,' '))")
            p.shot(os.path.join(out, f"t89_{w}_measured.png"), w, mob)
            check(f"{w} px: the run ends: both directions and the proposed gains beside the ones in use", done and tab and len(tab) == 2
                  and "DIR F" in tab[0] and "DIR R" in tab[0] and "1.56" in tab[1] and "23.9" in tab[1], [done, tab])
            p.js("document.getElementById('mdisc').click()")
            gone = p.wait("document.getElementById('mbtns').offsetHeight===0 && document.getElementById('mres').innerHTML===''", 5)
            check(f"{w} px: Discard: the result goes, kp unchanged, nothing unsaved", gone and cfgv()["kp"] == kp0 and not st()["unsaved"], [gone, kp0, cfgv()["kp"]])
            # ---- measure: STOP
            p.js("document.getElementById('mgo').click()")
            p.wait("/^Measuring/.test(document.getElementById('mstate').textContent)", 5)
            time.sleep(0.5)
            p.js("document.getElementById('mstop').click()")
            stopped = p.wait("(()=>{const t=document.getElementById('mstate').textContent;return /^Stopped/.test(t)&&t})()", 5)
            check(f"{w} px: STOP during a run ends it at once, no result offered", stopped and "STOP on the page" in stopped
                  and p.js("document.getElementById('mbtns').offsetHeight===0"), stopped)
            # ---- measure: Save
            p.js("document.getElementById('mgo').click()")
            p.wait("/^Done/.test(document.getElementById('mstate').textContent)", 14)
            p.js("document.getElementById('msave').click()")
            asked = p.js("document.getElementById('msave').textContent")
            p.js("document.getElementById('msave').click()")
            saved = p.wait("/^Saved/.test(document.getElementById('mstate').textContent)", 6)
            v = cfgv()
            check(f"{w} px: Save asks once, then puts the proposed gains in use and saved (gainset measured)", saved and asked.startswith("Press again")
                  and (v["kp"], v["ki"], v["kv"], v["d0"], v["gainset"]) == ("1.56", "23.9", "5.47", "0.78", "measured") and not st()["unsaved"],
                  [asked, saved, {k: v[k] for k in ("kp", "ki", "kv", "d0", "gainset")}])
            post(base + "/api/cmd", "motor discard")
            # ---- factory settings
            post(base + "/api/cmd", "cfg set unlock true"); post(base + "/api/cmd", "cfg set name t89test")
            p.wait("!document.getElementById('unl').hidden", 6)
            p.js("document.getElementById('factory').click()")
            ask = p.js("document.getElementById('factory').textContent")
            time.sleep(0.6)
            still = cfgv()["unlock"]
            p.js("document.getElementById('factory').click()")
            back = p.wait("document.getElementById('unl').hidden && document.getElementById('savet').textContent==='All settings saved'", 6)
            v = cfgv()
            check(f"{w} px: Factory settings: the first press only asks, the second resets and saves", ask.startswith("Press again") and still == "true"
                  and back and v["unlock"] == "false" and v["name"] == "node" and v["kp"] != "1.56", [ask, still, back, v["unlock"], v["name"], v["kp"]])
            # ---- ibus: handover row, ch 14
            post(base + "/api/cmd", "cfg set ibus_auto 6")
            get(base + "/mock/ibus")
            p.wait("document.body.dataset.ready==='1' && !!document.querySelector('[data-t=c14]')", 8)
            c14 = p.js("(document.querySelector('[data-t=c14]')||{}).textContent")
            ho = p.js("(document.querySelector('[data-t=ho]')||{}).textContent")
            get(base + "/mock/usb")
            ho2 = p.wait("(()=>{const e=document.querySelector('[data-t=ho]');return e&&/USB/.test(e.textContent)&&e.textContent})()", 5)
            p.shot(os.path.join(out, f"t89_{w}_ibus.png"), w, mob)
            ov = p.js("document.documentElement.scrollWidth-document.documentElement.clientWidth")
            check(f"{w} px: mode ibus: ch 14 shows as a number, the handover row follows the switch, nothing off the side",
                  c14 == "1532" and ho and "radio" in ho and ho2 and ov <= 0, [c14, ho, ho2, ov])
            get(base + "/mock/usb"); get(base + "/mock/serial"); post(base + "/api/cmd", "cfg set ibus_auto 0")
            p.wait("document.body.dataset.ready==='1'", 8)
            time.sleep(1.0)
        asked = p.js("window.__asked")
        check("no pop-up of any kind (confirm, alert, prompt)", asked == [], asked)
        dr = [e["params"]["request"].get("postData", "").split(" ")[0] for e in p.events
              if e.get("method") == "Network.requestWillBeSent" and "/api/drive" in e["params"]["request"]["url"]]
        s = st()
        check("the drive panel never armed: /api/drive carried only measure, mbeat and stop", not s["armed"] and not s["drive"]["armed"]
              and set(dr) <= {"measure", "mbeat", "stop"}, sorted(set(dr)))
    except Exception as e:  # noqa: BLE001
        check("t89 page test ran to the end", False, repr(e))
    finally:
        try:
            edge.terminate(); edge.wait(5)
        except Exception:  # noqa: BLE001
            edge.kill()
        shutil.rmtree(prof, ignore_errors=True)
        json.dump({"checks": res}, open(os.path.join(out, "t89_page_result.json"), "w"), indent=1)
        print(f"t89 page test: {sum(r['pass'] for r in res)} pass, {sum(not r['pass'] for r in res)} fail", flush=True)
    sys.exit(0 if res and all(r["pass"] for r in res) else 1)


if __name__ == "__main__":
    main()
