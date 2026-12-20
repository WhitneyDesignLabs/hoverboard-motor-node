"""Browser test of the node's setup page (Task 59): Microsoft Edge, headless, in a throw-away profile, driven over the
DevTools protocol with the `websockets` library (Python 3.14 on this PC; nothing downloaded).

    C:\\Python314\\python.exe page_cdp.py <base url> <out dir> [--stage 2|3] [--inputs-secs N]

It works the page as a person would (types into fields, presses buttons, picks a file to upload) and reads what the
page then shows. Results: <out dir>/page_result.json, screenshots <out dir>/page_<w>_<tab>.png, every URL the page
asked for (all must be on <base>). Run inside a Wi-Fi excursion against http://192.168.4.1, or against
tools/mock_node.py on 127.0.0.1 while working on the page. Marker files in <out dir> let the serial side (which
injects pot / switch / iBUS data and drives) follow along: inputs_window.start / .end, drive_window.start / .end.
"""
import base64
import json
import os
import shutil
import subprocess
import sys
import tempfile
import time
import urllib.request

from websockets.sync.client import connect

EDGE = r"C:\Program Files (x86)\Microsoft\Edge\Application\msedge.exe"


class Page:
    def __init__(self, port):
        self.port = port
        tabs = json.load(urllib.request.urlopen(f"http://127.0.0.1:{port}/json/list", timeout=5))
        page = [t for t in tabs if t.get("type") == "page"][0]
        self.ws = connect(page["webSocketDebuggerUrl"], max_size=50_000_000, open_timeout=10)
        self.n = 0
        self.events = []

    def call(self, method, params=None, timeout=30):
        self.n += 1
        my = self.n
        self.ws.send(json.dumps({"id": my, "method": method, "params": params or {}}))
        end = time.time() + timeout
        while time.time() < end:
            m = json.loads(self.ws.recv(timeout=max(0.1, end - time.time())))
            if m.get("id") == my:
                if "error" in m:
                    raise RuntimeError(f"{method}: {m['error']}")
                return m.get("result", {})
            if "method" in m:
                self.events.append(m)
        raise TimeoutError(method)

    def js(self, expr, timeout=20):
        r = self.call("Runtime.evaluate", {"expression": expr, "awaitPromise": True, "returnByValue": True}, timeout)
        if r.get("exceptionDetails"):
            raise RuntimeError(f"js: {r['exceptionDetails'].get('exception', {}).get('description', r['exceptionDetails'])}")
        return r.get("result", {}).get("value")

    def wait(self, expr, secs=10, step=0.15):
        end = time.time() + secs
        while time.time() < end:
            try:
                v = self.js(expr)
                if v:
                    return v
            except RuntimeError:
                pass
            time.sleep(step)
        return None

    def view(self, w, h, mobile=False):
        self.call("Emulation.setDeviceMetricsOverride", {"width": w, "height": h, "deviceScaleFactor": 1, "mobile": mobile})

    def shot(self, path, w, mobile=False):
        self.view(w, 900, mobile)
        time.sleep(0.4)
        m = self.call("Page.getLayoutMetrics")
        h = int(m["cssContentSize"]["height"]) + 2
        self.view(w, min(h, 12000), mobile)
        time.sleep(0.6)
        self.wait("document.body.dataset.link==='live'", 4)   # a tall re-layout stalls the polls for a moment
        r = self.call("Page.captureScreenshot", {"format": "png", "captureBeyondViewport": True})
        open(path, "wb").write(base64.b64decode(r["data"]))
        self.view(w, 900, mobile)
        return h


def main():
    base, out = sys.argv[1].rstrip("/"), sys.argv[2]
    stage = int(sys.argv[sys.argv.index("--stage") + 1]) if "--stage" in sys.argv else 2
    in_secs = float(sys.argv[sys.argv.index("--inputs-secs") + 1]) if "--inputs-secs" in sys.argv else 16
    os.makedirs(out, exist_ok=True)
    res, info = [], {}
    t_start = time.time()

    def check(name, ok, detail=""):
        res.append({"check": name, "pass": bool(ok), "detail": detail})
        print(f"{'PASS' if ok else 'FAIL'} {name} | {str(detail)[:300]}", flush=True)

    prof = tempfile.mkdtemp(prefix="wdl-edge-")
    port = 9333
    edge = subprocess.Popen([EDGE, "--headless=new", f"--remote-debugging-port={port}", f"--user-data-dir={prof}",
                             "--no-first-run", "--no-default-browser-check", "--disable-extensions", "--disable-sync",
                             "--disable-background-networking", "--disable-component-update", "--disable-features=msEdgeSidebarV2",
                             "--window-size=1280,900", "about:blank"], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    try:
        for _ in range(60):
            try:
                urllib.request.urlopen(f"http://127.0.0.1:{port}/json/version", timeout=1)
                break
            except Exception:  # noqa: BLE001
                time.sleep(0.25)
        p = Page(port)
        p.call("Network.enable"); p.call("Page.enable"); p.call("Runtime.enable"); p.call("DOM.enable")
        # every dialog the page opens is recorded and answered yes (the record proves it asked first)
        p.call("Page.addScriptToEvaluateOnNewDocument", {"source": "window.__asked=[];window.confirm=m=>{window.__asked.push(m);return true};window.alert=m=>{window.__asked.push('alert: '+m)};"})
        p.view(1280, 900)
        t0 = time.time()
        p.call("Page.navigate", {"url": base + "/"})
        ready = p.wait("document.body && document.body.dataset.ready==='1' && document.body.dataset.link==='live'", 20)
        info["load_s"] = round(time.time() - t0, 2)
        check("page loads, builds its settings from /api/cfg and shows live status", ready, f"{info['load_s']} s")

        # ---- self-contained: every request went to the node
        urls = sorted({e["params"]["request"]["url"] for e in p.events if e.get("method") == "Network.requestWillBeSent"})
        info["urls"] = urls
        off = [u for u in urls if not u.startswith(base + "/")]
        check("self-contained: every request the page made went to the node", not off and len(urls) >= 3, urls)
        resp = [e["params"]["response"] for e in p.events if e.get("method") == "Network.responseReceived"
                and e["params"]["response"]["url"] == base + "/"]
        hdr = {k.lower(): v for k, v in (resp[0].get("headers", {}) if resp else {}).items()}
        check("the page arrives gzipped", hdr.get("content-encoding") == "gzip", {k: hdr.get(k) for k in ("content-encoding", "content-length", "content-type")})
        info["page_encoded_bytes"] = (resp[0].get("encodedDataLength") if resp else None)

        # ---- structure, from the node's own /api/cfg
        api = p.js("fetch('/api/cfg').then(r=>r.json())")
        groups = api["groups"]
        keys = api["keys"]
        basic_g = [g["id"] for g in groups if not g["adv"]]
        adv_g = [g["id"] for g in groups if g["adv"]]
        dom = p.js("""(()=>{const o={};for(const el of document.querySelectorAll('.set'))o[el.dataset.k]=(o[el.dataset.k]||0)+1;
          const inB=[...document.querySelectorAll('#paneB .set')].map(e=>e.dataset.k),inA=[...document.querySelectorAll('#paneA .set')].map(e=>e.dataset.k);
          const g=[...document.querySelectorAll('.grp')].map(e=>e.dataset.g);
          const adv=[...document.querySelectorAll('#paneA details.grp')].map(e=>({g:e.dataset.g,open:e.open}));
          return {count:o,inB,inA,g,adv,basicVisible:!document.getElementById('paneB').hidden,advHidden:document.getElementById('paneA').hidden}})()""")
        check("every group is on the page", sorted(dom["g"]) == sorted(g["id"] for g in groups), f"{len(dom['g'])} of {len(groups)}")
        want_b = [k["k"] for k in keys if k["g"] in basic_g]
        check("Basic tab shows exactly the Basic keys (and is the tab shown first)", sorted(dom["inB"]) == sorted(want_b)
              and dom["basicVisible"] and dom["advHidden"], f"{len(dom['inB'])} Basic keys: {dom['inB']}")
        check("Advanced tab holds the rest, each group its own fold, all folded at first",
              sorted(dom["inA"]) == sorted(k["k"] for k in keys if k["g"] in adv_g) and dom["adv"] and not any(a["open"] for a in dom["adv"]),
              f"{len(dom['inA'])} keys in {len(dom['adv'])} folds")
        check("each key appears exactly once", all(dom["count"].get(k["k"]) == 1 for k in keys) and len(dom["count"]) == len(keys),
              {k: v for k, v in dom["count"].items() if v != 1} or f"{len(keys)} keys, once each")
        hv = p.js("""(()=>{const r=document.getElementById('r_kp');r.querySelector('.qi').click();
          const h=r.querySelector('.help');return {shown:getComputedStyle(h).display!=='none',text:h.textContent,title:r.querySelector('.qi').title}})()""")
        p.js("document.getElementById('r_kp').querySelector('.qi').click()")
        check("an explanation opens on tap (and is the hover text)", hv["shown"] and "Test rig only" in hv["text"] and hv["title"] == hv["text"], hv["text"][:80])
        lab = p.js("""(()=>{const r=document.getElementById('r_speed_max');return {lab:r.querySelector('.nm').textContent,meta:r.querySelector('.meta').textContent,unit:(r.querySelector('.unit')||{}).textContent}})()""")
        check("a setting shows its label, unit, range and default", lab["lab"] == "Top speed" and lab["unit"] == "turns/s" and "range 0..3" in lab["meta"] and "default 1" in lab["meta"], lab)

        # ---- screenshots, Basic and Advanced, desktop and phone (inputs panel as the serial side set it up)
        shots = {}
        for w, mob in ((1280, False), (400, True)):
            p.js("setTab('B')")
            shots[f"{w}_basic"] = p.shot(os.path.join(out, f"page_{w}_basic.png"), w, mob)
            p.js("setTab('A');document.querySelectorAll('#paneA details').forEach(d=>d.open=true)")
            shots[f"{w}_advanced"] = p.shot(os.path.join(out, f"page_{w}_advanced.png"), w, mob)
            p.js("document.querySelectorAll('#paneA details').forEach(d=>d.open=false);setTab('B')")
        p.view(1280, 900)
        check("screenshots saved: 1280 and 400 px wide, Basic and Advanced", all(os.path.getsize(os.path.join(out, f"page_{k}.png")) > 10000 for k in shots), shots)
        info["phone_overflow_px"] = None
        p.view(400, 900, True); time.sleep(0.4)
        ov = p.js("document.documentElement.scrollWidth-document.documentElement.clientWidth")
        p.view(1280, 900)
        check("at 400 px nothing runs off the side (no sideways scrolling)", ov is not None and ov <= 0, f"{ov} px wider")

        # ---- the inputs panel follows what the serial side injects
        samples = []
        if in_secs > 0:
            open(os.path.join(out, "inputs_window.start"), "w").write(str(time.time()))
            end = time.time() + in_secs
            while time.time() < end:
                v = p.js("""(()=>{const o={mode:(typeof S!=='undefined'&&S||{}).mode,link:document.body.dataset.link};
                  for(const e of document.querySelectorAll('#inbody [data-t]'))o[e.dataset.t]=e.textContent.trim();return o})()""")
                samples.append({"t": time.time(), **(v or {})})
                time.sleep(0.25)
            open(os.path.join(out, "inputs_window.end"), "w").write(str(time.time()))
        json.dump(samples, open(os.path.join(out, "inputs_samples.json"), "w"), indent=1)
        info["inputs_samples"] = len(samples)

        # ---- change a setting on the page; a bad value; Save; back to default
        if p.js("document.getElementById('r_ramp_up').classList.contains('locked')"):
            check("settings not locked (wheel stopped)", False, "ramp_up locked")
        old = p.js("document.getElementById('k_ramp_up').value")
        p.js("(()=>{const e=document.getElementById('k_ramp_up');e.value='1.25';e.dispatchEvent(new Event('change'))})()")
        ok = p.wait("fetch('/api/cfg').then(r=>r.json()).then(c=>c.keys.find(k=>k.k==='ramp_up').v==='1.25')", 6)
        shown = p.wait("document.getElementById('r_ramp_up').classList.contains('changed') && document.getElementById('savebar').classList.contains('dirty') && getComputedStyle(document.getElementById('floatsave')).display!=='none'", 4)
        info["changed_from"] = old
        check("a setting changed on the page is in use (/api/cfg) and marked changed, with 'unsaved changes' shown", ok and shown,
              f"ramp_up {old} -> 1.25; in use {bool(ok)}, marked {bool(shown)}; log: " + str(p.js("document.getElementById('log').textContent.slice(0,200)")))
        if "--handshake" in sys.argv:          # the serial side reads `cfg show` now and writes what it saw
            open(os.path.join(out, "ramp_set"), "w").write(str(time.time()))
            hp = os.path.join(out, "ramp_checked")
            end = time.time() + 5
            while time.time() < end and not os.path.exists(hp):
                time.sleep(0.1)
            seen = json.load(open(hp)) if os.path.exists(hp) else {}
            check("the setting changed on the page is the value `cfg show` gives over USB", seen.get("ramp_up") == "1.25", seen)
        p.js("(()=>{const e=document.getElementById('k_kp');e.value='999';e.dispatchEvent(new Event('change'))})()")
        err = p.wait("document.getElementById('r_kp').querySelector('.err').textContent", 6)
        kpv = p.js("document.getElementById('k_kp').value")
        check("a bad value is refused with the node's reason shown next to the field, and the field goes back",
              err and "outside 0..200" in err and kpv != "999", f"{err} | field now {kpv}")
        p.js("document.getElementById('save').click()")
        clean = p.wait("!document.getElementById('savebar').classList.contains('dirty') && document.getElementById('save').disabled", 6)
        check("Save writes the file: 'unsaved changes' goes away", clean, "")
        p.js("document.getElementById('r_ramp_up').querySelector('button.def').click()")
        back = p.wait("fetch('/api/cfg').then(r=>r.json()).then(c=>{const k=c.keys.find(k=>k.k==='ramp_up');return k.v===k.d})", 6)
        nochg = p.wait("!document.getElementById('r_ramp_up').classList.contains('changed')", 4)
        check("'back to default' puts the default back and clears the changed mark", back and nochg, "")
        p.js("document.getElementById('save').click()"); p.wait("document.getElementById('save').disabled", 6)

        # ---- download, change, upload the downloaded file: round trip through the page's own file picker
        dl = p.js("fetch('/settings.json').then(r=>r.text())")
        fpath = os.path.join(out, "downloaded_settings.json")
        open(fpath, "w", encoding="utf-8").write(dl)
        djs = json.loads(dl)
        check("download has every setting but the setup password", "wifi_pass" not in djs and all(k["k"] in djs for k in keys if not k.get("s")),
              f"{len(djs)} entries")
        p.js("(()=>{const e=document.getElementById('k_pot_dead');e.value='7';e.dispatchEvent(new Event('change'))})()")
        p.wait("fetch('/api/cfg').then(r=>r.json()).then(c=>c.keys.find(k=>k.k==='pot_dead').v==='7')", 6)
        doc = p.call("DOM.getDocument")
        node = p.call("DOM.querySelector", {"nodeId": doc["root"]["nodeId"], "selector": "#up"})
        p.call("DOM.setFileInputFiles", {"nodeId": node["nodeId"], "files": [os.path.abspath(fpath)]})
        p.js("document.getElementById('upbtn').click()")
        rt = p.wait("fetch('/api/cfg').then(r=>r.json()).then(c=>c.keys.filter(k=>!k.s).every(k=>String(%s[k.k])===k.v || (k.t!=='str'&&Number(%s[k.k])===Number(k.v))))" % (dl.replace("\n", " "), dl.replace("\n", " ")), 8)
        logup = p.js("document.getElementById('log').textContent.slice(0,400)")
        check("upload of the downloaded file through the page puts every setting back (round trip)", rt and "accepted" in logup, logup[:160])

        # ---- restore defaults: asks first, then every setting is at its default; the uploaded file puts them back
        # Task 73: a second press within 4 s, no browser pop-up (Task 74: this check still expected the pop-up)
        p.js("fetch('/api/cmd',{method:'POST',body:'cfg set ramp_up 1.5'}).then(r=>r.text())")   # one setting off its default first
        p.js("window.__asked=[];document.getElementById('defaults').click()")
        ask1 = p.js("document.getElementById('defaults').textContent")
        notyet = p.js("fetch('/api/cfg').then(r=>r.json()).then(c=>!c.keys.filter(k=>!k.s).every(k=>k.v===k.d))")
        p.js("document.getElementById('defaults').click()")
        alld = p.wait("fetch('/api/cfg').then(r=>r.json()).then(c=>c.keys.filter(k=>!k.s).every(k=>k.v===k.d))", 8)
        asked = p.js("window.__asked")
        check("Restore defaults asks for a second press (no pop-up), then every setting is at its default",
              alld and notyet and ask1.startswith("Press again") and asked == [], [ask1, asked, "not at defaults before the 2nd press" if notyet else "AT defaults before the 2nd press", "defaults after" if alld else "NOT defaults after"])
        p.call("DOM.setFileInputFiles", {"nodeId": p.call("DOM.querySelector", {"nodeId": p.call("DOM.getDocument")["root"]["nodeId"], "selector": "#up"})["nodeId"], "files": [os.path.abspath(fpath)]})
        p.js("document.getElementById('upbtn').click()")
        back2 = p.wait("fetch('/api/cfg').then(r=>r.json()).then(c=>c.keys.find(k=>k.k==='name').v===%s)" % json.dumps(djs.get("name")), 8)
        p.js("if(!document.getElementById('save').disabled)document.getElementById('save').click()")
        saved2 = p.wait("document.getElementById('save').disabled && !document.getElementById('savebar').classList.contains('dirty')", 6)
        check("after defaults, the uploaded file brings the settings back, the same as the saved file (nothing left unsaved)", back2 and saved2, "")

        # ---- the log: every command and reply, newest first, in a fold
        lg = p.js("""(()=>{const d=document.getElementById('log');return {n:d.children.length,first:d.firstChild&&d.firstChild.textContent.slice(0,80),fold:document.getElementById('logd').tagName}})()""")
        check("the log lists the commands and replies, newest first, in a fold", lg["n"] >= 6 and ("upload" in (lg["first"] or "") or "cfg save" in (lg["first"] or "")) and lg["fold"] == "DETAILS", lg)
        info["status_poll"] = p.js("""(async()=>{const t=[];for(let i=0;i<10;i++){const a=performance.now();await fetch('/api/status');t.push(Math.round(performance.now()-a))}t.sort((a,b)=>a-b);return {median:t[5],max:t[9]}})()""")
        if "--end-setup" in sys.argv:          # last: IDENTIFY, then End setup mode (the access point goes away)
            p.js("document.getElementById('identify').click()")
            idr = p.wait("(()=>{const f=document.getElementById('log').firstChild;return f&&/identify/.test(f.textContent)&&f.textContent})()", 5)
            check("IDENTIFY is sent and answered", idr and "refused" not in idr, (idr or "")[-120:])
            open(os.path.join(out, "end_setup.click"), "w").write(str(time.time()))
            p.js("window.__asked=[];document.getElementById('endsetup').click();document.getElementById('endsetup').click()")   # Task 73: two-step button
            lost = p.wait("document.body.dataset.link==='lost' && document.getElementById('linkt').textContent==='connection lost' && document.getElementById('dot').className.includes('bad')", 8)
            info["link_lost_after_s"] = round(time.time() - float(open(os.path.join(out, "end_setup.click")).read()), 2)
            asked = p.js("window.__asked")
            check("End setup mode asks first, then the node stops answering and the header shows red 'connection lost'",
                  lost and asked and asked[0].startswith("End setup mode?"), f"{asked} | red after {info['link_lost_after_s']} s")
        info["secs"] = round(time.time() - t_start, 1)
    except Exception as e:  # noqa: BLE001
        check("browser test ran to the end", False, repr(e))
    finally:
        try:
            edge.terminate(); edge.wait(5)
        except Exception:  # noqa: BLE001
            edge.kill()
        shutil.rmtree(prof, ignore_errors=True)
        json.dump({"checks": res, "info": info}, open(os.path.join(out, "page_result.json"), "w"), indent=1)
        print(f"page test: {sum(r['pass'] for r in res)} pass, {sum(not r['pass'] for r in res)} fail in {round(time.time() - t_start, 1)} s", flush=True)
    sys.exit(0 if res and all(r["pass"] for r in res) else 1)


if __name__ == "__main__":
    main()
