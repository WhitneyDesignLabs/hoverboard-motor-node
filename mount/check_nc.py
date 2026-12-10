"""Read a FireControl .nc file back and, if <file>.expected.json is beside it, compare every cut with what was drawn.
Usage: python3 check_nc.py file.nc
A cut passes when the box its torch path covers matches the expected box (drawn loop moved half a kerf to the waste
side) within TOL. An inside cut on the wrong side shows up a whole kerf too big; an outline, a whole kerf too small."""
import json, math, os, re, sys
TOL = 0.12
path = sys.argv[1]
x = y = 0.0; cuts = []; cur = None; on = False; feeds = set(); pd = set()
for ln in open(path):
    s = ln.strip()
    if s.startswith('(') or not s:
        continue
    m = dict((k, float(v)) for k, v in re.findall(r'([XYZFIJP])(-?\d*\.?\d+)', s))
    g = re.findall(r'G(\d+)', s); mc = re.findall(r'M(\d+)', s)
    if 'F' in m: feeds.add(m['F'])
    if g and g[0] == '4' and 'P' in m: pd.add(m['P'])
    nx, ny = m.get('X', x), m.get('Y', y)
    if '3' in mc:
        on = True; cur = {'pierce': (x, y), 'segs': []}; cuts.append(cur); continue
    if '5' in mc:
        on = False; continue
    if 'X' in m or 'Y' in m:
        if on:
            pts = [(nx, ny)]
            if g and g[0] in ('2', '3') and ('I' in m or 'J' in m):
                cx, cy = x + m.get('I', 0), y + m.get('J', 0); r = math.hypot(x - cx, y - cy)
                a0, a1 = math.atan2(y - cy, x - cx), math.atan2(ny - cy, nx - cx)
                if g[0] == '2' and a1 >= a0: a1 -= 2 * math.pi
                if g[0] == '3' and a1 <= a0: a1 += 2 * math.pi
                n = max(12, int(abs(a1 - a0) * r / 0.2))
                pts = [(cx + r * math.cos(a0 + (a1 - a0) * k / n), cy + r * math.sin(a0 + (a1 - a0) * k / n)) for k in range(1, n + 1)]
            cur['segs'].append(pts)
        x, y = nx, ny
for c in cuts:
    body = c['segs'][1:-1] if len(c['segs']) > 2 else c['segs']          # drop the lead-in and the lead-out
    pts = [p for s in body for p in s] + [c['segs'][0][-1]]
    xs = [p[0] for p in pts]; ys = [p[1] for p in pts]
    c['box'] = (min(xs), max(xs), min(ys), max(ys))
allx = [p[0] for c in cuts for s in c['segs'] for p in s] + [c['pierce'][0] for c in cuts]
ally = [p[1] for c in cuts for s in c['segs'] for p in s] + [c['pierce'][1] for c in cuts]
print('%s: %d cuts; feeds %s; pierce delay %s s; torch stays inside X %.1f..%.1f, Y %.1f..%.1f' % (
    os.path.basename(path), len(cuts), sorted(feeds), sorted(pd), min(allx), max(allx), min(ally), max(ally)))
exp_path = path[:-3] + '.expected.json'
if not os.path.exists(exp_path):
    for i, c in enumerate(cuts, 1):
        b = c['box']; print('%2d pierce (%.2f, %.2f) path %.2f x %.2f' % (i, c['pierce'][0], c['pierce'][1], b[1] - b[0], b[3] - b[2]))
    sys.exit(0)
exp = json.load(open(exp_path))
loops = exp['loops']; used = set(); bad = 0
print('expected %d loops, kerf %.2f; order check: inside cuts before outlines' % (len(loops), exp['kerf']))
first_outline = None
for i, c in enumerate(cuts, 1):
    b = c['box']; cx, cy = (b[0] + b[1]) / 2, (b[2] + b[3]) / 2
    best = min((k for k in range(len(loops)) if k not in used),
               key=lambda k: abs((loops[k]['box'][0] + loops[k]['box'][1]) / 2 - cx) + abs((loops[k]['box'][2] + loops[k]['box'][3]) / 2 - cy)
               + abs((loops[k]['box'][1] - loops[k]['box'][0]) - (b[1] - b[0])) + abs((loops[k]['box'][3] - loops[k]['box'][2]) - (b[3] - b[2])))
    used.add(best); e = loops[best]; eb = e['box']
    err = max(abs(b[j] - eb[j]) for j in range(4))
    ok = err <= TOL
    bad += not ok
    if e['kind'] == 'outline' and first_outline is None: first_outline = i
    if e['kind'] != 'outline' and first_outline is not None: bad += 1; ok = False
    print('%2d %-13s %-13s path %6.2f x %6.2f  wanted %6.2f x %6.2f  off by %.2f  %s' % (
        i, e['part'], e['kind'], b[1] - b[0], b[3] - b[2], eb[1] - eb[0], eb[3] - eb[2], err, 'ok' if ok else '<<< WRONG'))
if len(cuts) != len(loops): bad += 1; print('COUNT MISMATCH: %d cuts for %d loops' % (len(cuts), len(loops)))
print('RESULT: %s' % ('all %d cuts on the right side and the right size' % len(cuts) if not bad else '%d PROBLEM(S): do not cut' % bad))
