"""Task 82: the setup page's v2.8 parts, against tools/mock_node.py (no node, no port). Headless Edge as page_cdp.py.

    C:\\Python314\\python.exe t82_page.py <base url> <out dir>

At 1280 and 400 px:
- the favicon: one <link rel=icon> holding the SVG as a data URI, it decodes to an image (saved as t82_<w>_favicon.png),
  and the page asks the server for nothing but /, /api/status and /api/cfg (no /favicon.ico);
- the Save refusal: with a change unsaved and the stand-in wheel moving, Save shows "Not saved: ..." in the save bar
  and the floating bar, and the layout does not move (the save bar, tabs and first setting keep their place and size);
  stopped again, Save saves;
- no pop-ups, nothing sent to /api/drive, nothing runs off the side at 400 px; /api/status carries iface flt stop stops.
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

from page_cdp import EDGE, Page


def get(url):
    return urllib.request.urlopen(url, timeout=5).read().decode()


def post(url, body):
    return urllib.request.urlopen(urllib.request.Request(url, data=body.encode(), method="POST"), timeout=5).read().decode()


BOXES = ("(()=>{const r=e=>{if(!e)return null;const b=e.getBoundingClientRect();return [Math.round(b.left),Math.round(b.top+scrollY),"
         "Math.round(b.width),Math.round(b.height)]};return {bar:r(document.getElementById('savebar')),tabs:r(document.getElementById('tabB')),"
         "first:r(document.querySelector('.set')),hd:r(document.querySelector('header'))}})()")


def main():
    base, out = sys.argv[1].rstrip("/"), sys.argv[2]
    os.makedirs(out, exist_ok=True)
    res = []

    def check(name, ok, detail=""):
        res.append({"check": name, "pass": bool(ok), "detail": detail})
        print(f"{'PASS' if ok else 'FAIL'} {name} | {str(detail)[:300]}", flush=True)

    prof = tempfile.mkdtemp(prefix="wdl-edge-")
    port = 9335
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
        st = json.loads(get(base + "/api/status"))
        check("/api/status carries iface 2 or later, flt, stop, stops", (st.get("iface") or 0) >= 2 and all(k in st for k in ("flt", "stop", "stops")),
              {k: st.get(k) for k in ("iface", "flt", "stop", "stops")})
        for w, mob in ((1280, False), (400, True)):
            p.events.clear()
            p.view(w, 900, mob)
            p.call("Page.navigate", {"url": base + "/"})
            ok = p.wait("document.body && document.body.dataset.ready==='1' && document.body.dataset.link==='live'", 20)
            ic = p.js("(async()=>{const l=document.querySelectorAll('link[rel~=icon]');if(l.length!==1)return {n:l.length};"
                      "const im=new Image();im.src=l[0].href;await im.decode();const c=document.createElement('canvas');c.width=c.height=64;"
                      "c.getContext('2d').drawImage(im,0,0,64,64);return {n:1,type:l[0].type,head:l[0].href.slice(0,26),len:l[0].href.length,"
                      "w:im.naturalWidth,h:im.naturalHeight,png:c.toDataURL('image/png')}})()")
            good = ok and ic and ic.get("n") == 1 and ic.get("head") == "data:image/svg+xml,%3Csvg " and ic.get("w", 0) > 0
            check(f"{w} px: one favicon link, an inline SVG data URI that decodes to an image", good,
                  {k: ic.get(k) for k in ("n", "type", "head", "len", "w", "h")} if ic else ic)
            if ic and ic.get("png"):
                open(os.path.join(out, f"t82_{w}_favicon.png"), "wb").write(base64.b64decode(ic["png"].split(",", 1)[1]))
            time.sleep(1.0)
            urls = sorted({e["params"]["request"]["url"].replace(base, "") for e in p.events
                           if e.get("method") == "Network.requestWillBeSent" and not e["params"]["request"]["url"].startswith("data:")})
            check(f"{w} px: no request for a favicon; only the page and its API", not any("favicon" in u for u in urls)
                  and all(u.split("?")[0] in ("/", "/api/status", "/api/cfg") for u in urls), urls)
            # the Save refusal
            post(base + "/api/cmd", "cfg set name t82test")
            p.wait("document.getElementById('savet').textContent.startsWith('Unsaved')", 6)
            before = p.js(BOXES)
            get(base + "/mock/move")                          # the stand-in wheel moves (the page commands nothing)
            p.wait("(()=>{const l=document.getElementById('lockbar');return l&&/locked/.test(l.textContent)})()", 6)
            before = p.js(BOXES)
            p.js("document.getElementById('save').click()")
            msg = p.wait("(()=>{const t=document.getElementById('savet').textContent;return /^Not saved:/.test(t)&&[t,document.getElementById('floatt').textContent]})()", 6)
            check(f"{w} px: Save while the wheel moves: refused, the save bars say why", msg and "loop off and duty 0 first" in msg[0]
                  and msg[1] == msg[0], msg)
            after = p.js(BOXES)
            check(f"{w} px: the refusal moves nothing (save bar, tabs, first setting, header)", before == after, {"before": before, "after": after})
            p.shot(os.path.join(out, f"t82_{w}_save_refused.png"), w, mob)
            ov = p.js("document.documentElement.scrollWidth-document.documentElement.clientWidth")
            check(f"{w} px: nothing runs off the side", ov is not None and ov <= 0, f"{ov} px wider")
            get(base + "/mock/move")                          # stopped again
            p.wait("(()=>{const l=document.getElementById('lockbar');return l&&!/locked/.test(l.textContent)})()", 6)
            p.js("document.getElementById('save').click()")
            saved = p.wait("document.getElementById('savet').textContent==='All settings saved'", 12)
            check(f"{w} px: stopped: Save saves", saved, p.js("document.getElementById('savet').textContent"))
            post(base + "/api/cmd", "cfg set name node"); post(base + "/api/cmd", "cfg save")
        asked = p.js("window.__asked")
        check("no pop-up of any kind (confirm, alert, prompt)", asked == [], asked)
        drive = [e for e in p.events if e.get("method") == "Network.requestWillBeSent" and "/api/drive" in e["params"]["request"]["url"]]
        st = json.loads(get(base + "/api/status"))
        check("nothing driven: no request to /api/drive, the drive never armed, no stop counted", not drive and not st["armed"]
              and st["stops"] == 0, f"{len(drive)} drive requests, armed {st['armed']}, stops {st['stops']}")
    except Exception as e:  # noqa: BLE001
        check("t82 page test ran to the end", False, repr(e))
    finally:
        try:
            edge.terminate(); edge.wait(5)
        except Exception:  # noqa: BLE001
            edge.kill()
        shutil.rmtree(prof, ignore_errors=True)
        json.dump({"checks": res}, open(os.path.join(out, "t82_page_result.json"), "w"), indent=1)
        print(f"t82 page test: {sum(r['pass'] for r in res)} pass, {sum(not r['pass'] for r in res)} fail", flush=True)
    sys.exit(0 if res and all(r["pass"] for r in res) else 1)


if __name__ == "__main__":
    main()
