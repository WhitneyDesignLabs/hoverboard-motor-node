"""Copper-to-board-edge check on the fab files. Usage: edge_check.py gerbers.zip width_mm height_mm [limit_mm]
Board is centred on the origin (tscircuit). Reports the smallest distance from any copper to each edge."""
import sys, zipfile, tempfile, os
import numpy as np
from PIL import Image
from pygerber.gerberx3.api.v2 import GerberFile
Image.MAX_IMAGE_PIXELS = None
zp, W, H = sys.argv[1], float(sys.argv[2]), float(sys.argv[3])
LIM = float(sys.argv[4]) if len(sys.argv) > 4 else 0.30
tmp = tempfile.mkdtemp(); zipfile.ZipFile(zp).extractall(tmp)
ok = True
for n in ('F_Cu.gbr', 'B_Cu.gbr'):
    i = GerberFile.from_file(os.path.join(tmp, n)).parse().get_info()
    x0, x1, y0, y1 = [float(v) for v in (i.min_x_mm, i.max_x_mm, i.min_y_mm, i.max_y_mm)]
    c = {'left': x0 + W / 2, 'right': W / 2 - x1, 'bottom': y0 + H / 2, 'top': H / 2 - y1}
    worst = min(c.values()); ok &= worst >= LIM
    print(n, ' '.join('%s %.3f' % kv for kv in c.items()), '| smallest %.3f mm' % worst)
print('RESULT', 'PASS' if ok else 'FAIL', '(copper to board edge, limit %.2f mm)' % LIM)
