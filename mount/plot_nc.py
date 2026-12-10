import re, sys, math
import matplotlib
matplotlib.use('Agg')
import matplotlib.pyplot as plt
src, out = sys.argv[1], sys.argv[2]
x = y = 0.0; on = False; cuts = []; rapids = []; cur = None
for ln in open(src):
    s = ln.strip()
    if s.startswith('(') or not s: continue
    m = dict((k, float(v)) for k, v in re.findall(r'([XYZFIJP])(-?\d*\.?\d+)', s))
    g = re.findall(r'G(\d+)', s); mm = re.findall(r'M(\d+)', s)
    nx, ny = m.get('X', x), m.get('Y', y)
    if '3' in mm:
        on = True; cur = {'pierce': (x, y), 'pts': [(x, y)]}; cuts.append(cur); continue
    if '5' in mm:
        on = False; continue
    if 'X' in m or 'Y' in m:
        if on:
            if g and g[0] in ('2', '3') and ('I' in m or 'J' in m):
                cx, cy = x + m.get('I', 0), y + m.get('J', 0)
                r = math.hypot(x - cx, y - cy)
                a0, a1 = math.atan2(y - cy, x - cx), math.atan2(ny - cy, nx - cx)
                if g[0] == '2':
                    if a1 >= a0: a1 -= 2 * math.pi
                else:
                    if a1 <= a0: a1 += 2 * math.pi
                n = max(8, int(abs(a1 - a0) * r / 0.3))
                for k in range(1, n + 1):
                    a = a0 + (a1 - a0) * k / n
                    cur['pts'].append((cx + r * math.cos(a), cy + r * math.sin(a)))
            else:
                cur['pts'].append((nx, ny))
        elif g and g[0] == '0':
            rapids.append(((x, y), (nx, ny)))
        x, y = nx, ny
fig, ax = plt.subplots(figsize=(15, 8.4), dpi=130)
for a, b in rapids:
    ax.plot([a[0], b[0]], [a[1], b[1]], color='#b0b0b0', lw=0.6, ls=(0, (4, 4)), zorder=1)
for i, c in enumerate(cuts, 1):
    xs, ys = zip(*c['pts'])
    ax.plot(xs, ys, color='#1f4e9c', lw=1.3, zorder=2)
    px, py = c['pierce']
    ax.plot([px], [py], marker='o', ms=5, color='#c62828', zorder=3)
    ax.annotate(str(i), (px, py), textcoords='offset points', xytext=(5, 5), fontsize=9, color='#c62828')
ax.plot([0], [0], marker='+', ms=18, mew=2, color='black'); ax.annotate('zero: lower-left of the sheet\n(parts start 5 mm in)', (0, 0), textcoords='offset points', xytext=(8, -26), fontsize=9)
ax.set_aspect('equal'); ax.set_xlim(-8, 215); ax.set_ylim(-12, 120)
ax.set_xlabel('X, mm'); ax.set_ylabel('Y, mm'); ax.grid(True, color='#e6e6e6', lw=0.5)
ax.set_title('Plasma fit coupon v1, 3.2 mm mild steel: torch path read back from the G-code\nblue = cutting, red dot + number = pierce and cut order, grey dashes = moves with the torch off', fontsize=11)
fig.tight_layout(); fig.savefig(out)
print('cuts', len(cuts))
