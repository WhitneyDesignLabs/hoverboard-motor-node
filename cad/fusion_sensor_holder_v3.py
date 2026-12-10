"""Hoverboard node: SENSOR HOLDER v3 (2026-12-01 10:45). Printed, on mount v2 / v2.1 as cut.

History of a bad morning:
  v1 (fusion_node_v1.py)            drawn for "towers 12.66 from the board": boards outboard of the ear. Beam at the rim.
  v2 (fusion_sensor_holder_v2.py)   drawn 10:30 for "towers 8.26 on the board": boards tucked under the ear. NEVER PRINTED.
  v3 (this)                         calipers, on the part itself. The slot sensor is a black plastic part
                                    with its own FLANGE (the two screw holes are in it), soldered onto the board:
                                        tower tip to the flange face ............ 8.38   (what the old "slot depth 8.05" was)
                                        tower tip to the board .................. 11.25  (so the flange is 2.87 thick)
                                        board ................................... 1.6    (assumed; 12.85 tip to board back,
                                                                                         which is what "12.66" was)
                                        beam: a slit, its middle below the tip .. 2.2
                                    Check: 8.38 minus holder v1's 4.96 = 3.42 of stick-through; measured 3.3.

What that forces. The beam must sit in the hub's windows (z 3.0 to 9.3 above the cover). With the beam 2.2 below the
tips and the towers 8.38 tall, the flange face is 6.2 above the beam: at about z 12.7, and the board behind it at z 15.6
to 17.2. The inner ear is at z 12.0 to 15.26. So:
  * the BOARD's inner end passes just over the ear's outboard face (0.3 clear): fine;
  * the plastic FLANGE's inner end is in the ear's own plane and overlaps its rear edge by up to 1.5 mm: the two
    inner flange tips are filed back (prototype), or the hub's ring grows about 2 mm in radius (the black PETG build);
  * the mount stays where it was drawn (inner ear at z 12.0, 1.5 from the rim).

Holder v3: a plate on the ear's outboard face that carries on rearward as two rails. The sensor boards hang UNDER it,
back of the board against the rails at the two screw-hole ends only (parts, solder joints, light and header are on that
face, in the open middle). Towers point at the wheel. Each sensor: ONE M3 x 8 from the wheel side through the OUTER
hole (flange, board, into the holder) and a printed pin in the board's INNER hole; the inner end is kept by the pocket
above it and the ear 0.3 below it. (A screw head at the inner hole would foul the ear's rear edge.) Holder to the ear: two M4 x 12 in counterbores, into the nut bar on the wheel side.
Pins bent upright (away from the towers) or removed. Spacing 3.81 pitches of 82 slots, pin edges away from each other.

Coordinates as the mount (fusion_mount_v2p1.py): Z the axle, +X up, +Y the rear. Angles from +Y toward +X. Sizes in mm.

HOLDER v4 = this script run with R_SLOT = 42.3, INNER_SCREW = True, the measured flange length and board thickness, and
NAME 'hb-sensor-holder-v4' (1 Dec). Rule: no bought part may need filing; a sensor swap must be a bolt-up job.
So the hub's ring moves out 2 mm in radius (fusion_drum_v2.py with SKIRT_RI 41.55: hb-drum-v3-r42) and the sensors
with it: the flange clears the ear's rear edge by about 1 mm, and a screw head fits at the inner hole too.
"""
import adsk.core, adsk.fusion, math, os, importlib.util

HERE = os.path.dirname(os.path.abspath(__file__))
OUT = os.path.join(os.path.expanduser("~"), "hoverboard-motor-node-out")   # where the STL is written; change as you like
NAME = "hb-sensor-holder-v3"

N_SLOTS, R_SLOT = 82, 40.30
SKIRT_TOP, WIN_Z0, RIM_T, RING_TOP = 10.5, 3.0, 1.2, 2.0
HUBS = (('hub v2 / v2c, wall 1.5', 39.55, 41.05), ('hub v2b, wall 3.0', 38.8, 41.8))
# sensor module (calipers, 1 Dec, unless noted)
S_TOWER_H, S_FLANGE_T, S_BOARD_T, S_BEAM = 8.38, 2.87, 1.6, 2.2
S_TOWER_T, S_GAP, S_TOWER_W = 4.0, 6.03, 6.0          # 29 Nov
S_BOARD_L, S_HOLE_CC = 26.76, 21.0                    # 29 Nov
S_FLANGE_L = 26.76                                    # drawn as long as the board (worst case). MEASURED 10:49: 25.95, and tip to
                                                      # board back 12.68 (so the board is nearer 1.43 than 1.6). The printed v3 was
                                                      # NOT rebuilt for these: 0.17 mm in the stack, and 0.4 mm less to file per end.
S_BAR = (-3.0, 3.5)
S_STEM_HALF, S_PIN_EDGE = 5.5, 11.88
B_PITCHES = 3.81
D_TH = B_PITCHES * 360.0 / N_SLOTS
TH_MID = -1.2
TH_A, TH_B = TH_MID + D_TH / 2, TH_MID - D_TH / 2
# holder
OVER_EAR_GAP = 0.3                    # board face above the ear's outboard face
RAIL_T = 3.9                          # holder thickness above the boards
FLANGE_TRIM_GAP = 0.3                 # filed flange end to the ear's rear edge
M3_PILOT, PIN_D, PIN_H = 2.6, 2.9, 1.5
M4_HOLE, M4_HEAD_D, M4_HEAD_H, M4_LEN, M4_UNDER_HEAD = 4.4, 7.0, 4.0, 12.0, 3.0
M4_CBORE_D = 7.8
EAR_HOLES = ((21.0, 11.0), (21.0, -11.0))
PLATE_Y0, PLATE_X0, PLATE_X1 = 12.5, -17.5, 16.0
EAR_GAP = 0.2
BLOCK_OUT = 15.7                      # holder's outer radius beyond the middle of the hub's ring
INNER_SCREW = False                   # True: an M3 screw in the inner hole too (only when its head clears the ear's edge)
EDGE_T = 6.0
WIN_HALF, WIN_T0 = 7.6, 3.3
POCKET = (-3.6, 4.1)                  # pocket for the board's inner end where it passes over the ear
TIE_OFF, TIE_SLOT, TIE_W = (9.7, 13.7), 1.8, 3.6
NUT_AF, NUT_BAR_T, NUT_FLOOR = 7.3, 4.8, 1.4
NUT_BAR_Y, NUT_BAR_X = (16.5, 25.5), (-16.0, 16.0)


def _load(name):
    spec = importlib.util.spec_from_file_location(name, os.path.join(HERE, name + '.py'))
    m = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(m)
    return m


def build(app, export=True):
    mv = _load('fusion_mount_v2p1')
    doc, occ_flat, occ_asm, occ_ctx = mv.build(app)
    occ_flat.isLightBulbOn = False
    des = adsk.fusion.Design.cast(doc.products.itemByProductType('DesignProductType'))
    root = des.rootComponent
    tb = adsk.fusion.TemporaryBRepManager.get()
    P, V = adsk.core.Point3D.create, adsk.core.Vector3D.create
    mm = 0.1
    U = adsk.fusion.BooleanTypes.UnionBooleanType
    D = adsk.fusion.BooleanTypes.DifferenceBooleanType
    I = adsk.fusion.BooleanTypes.IntersectionBooleanType
    T = mv.T
    Z_EAR0, Z_EAR1 = mv.Z_IN, mv.Z_IN + T
    Z_PCBF = Z_EAR1 + OVER_EAR_GAP                  # board face toward the wheel
    Z_BACK = Z_PCBF + S_BOARD_T                     # back of the board = underside of the rails
    Z_FL = Z_PCBF - S_FLANGE_T                      # flange face: the floor of the sensor's slot
    Z_TIP = Z_FL - S_TOWER_H
    Z_BEAM = Z_TIP + S_BEAM
    Z_TOP = Z_BACK + RAIL_T
    Y_BLK0 = mv.Y_REAR + EAR_GAP
    Y_TRIM = mv.Y_REAR + FLANGE_TRIM_GAP
    BLOCK_R1 = R_SLOT + BLOCK_OUT
    TIE_R = (R_SLOT + TIE_OFF[0], R_SLOT + TIE_OFF[1])

    def span(x0, x1, y0, y1, z0, z1):
        obb = adsk.core.OrientedBoundingBox3D.create(P((x0 + x1) / 2 * mm, (y0 + y1) / 2 * mm, (z0 + z1) / 2 * mm),
                                                     V(1, 0, 0), V(0, 1, 0), (x1 - x0) * mm, (y1 - y0) * mm, (z1 - z0) * mm)
        return tb.createBox(obb)

    def zc(x, y, z0, r, z1):
        return tb.createCylinderOrCone(P(x * mm, y * mm, z0 * mm), r * mm, P(x * mm, y * mm, z1 * mm), r * mm)

    def rt(th, r, t=0.0):
        a = math.radians(th)
        return r * math.sin(a) + t * math.cos(a), r * math.cos(a) - t * math.sin(a)

    def rbox(th, r0, r1, t0, t1, z0, z1):
        a = math.radians(th)
        cx, cy = rt(th, (r0 + r1) / 2, (t0 + t1) / 2)
        obb = adsk.core.OrientedBoundingBox3D.create(P(cx * mm, cy * mm, (z0 + z1) / 2 * mm),
                                                     V(math.cos(a), -math.sin(a), 0), V(math.sin(a), math.cos(a), 0),
                                                     (t1 - t0) * mm, (r1 - r0) * mm, (z1 - z0) * mm)
        return tb.createBox(obb)

    def add(a, *bs):
        for b in bs:
            tb.booleanOperation(a, b, U)
        return a

    def cut(a, *bs):
        for b in bs:
            tb.booleanOperation(a, b, D)
        return a

    def overlap(a, b):
        c = tb.copy(a)
        try:
            tb.booleanOperation(c, b, I)
        except Exception:
            return 0.0
        return c.volume * 1000 if c.faces.count else 0.0

    sens = {'A': (TH_A, +1), 'B': (TH_B, -1)}

    def tspan(sgn, lo, hi):
        return (lo, hi) if sgn > 0 else (-hi, -lo)

    def lobes(th, sgn, half_len, z0, z1, rad_extra=0.0):
        """The bar of a sensor (board or flange): a strip with round ends about the two screw holes."""
        b0, b1 = tspan(sgn, S_BAR[0], S_BAR[1])
        s = rbox(th, R_SLOT - S_HOLE_CC / 2, R_SLOT + S_HOLE_CC / 2, b0 - rad_extra, b1 + rad_extra, z0, z1)
        for r in (R_SLOT - S_HOLE_CC / 2, R_SLOT + S_HOLE_CC / 2):
            x, y = rt(th, r, (b0 + b1) / 2)
            add(s, zc(x, y, z0, half_len - S_HOLE_CC / 2 + rad_extra, z1))
        return s

    # ================= holder v3 =================
    holder = span(PLATE_X0, PLATE_X1, PLATE_Y0, Y_BLK0 + 0.1, Z_EAR1, Z_TOP)           # plate on the ear
    block = zc(0, 0, Z_BACK, BLOCK_R1, Z_TOP)                                          # rails behind the ear, above the boards
    tb.booleanOperation(block, span(-45, 45, Y_BLK0, 70, Z_BACK - 1, Z_TOP + 1), I)
    cut(block, rbox(TH_A, -20, 90, EDGE_T, 80, 0, 40), rbox(TH_B, -20, 90, -80, -EDGE_T, 0, 40))
    add(holder, block)
    for k, (th, sgn) in sens.items():
        t0, t1 = tspan(sgn, -WIN_T0, 80)
        cut(holder, rbox(th, R_SLOT - WIN_HALF, R_SLOT + WIN_HALF, t0, t1, Z_BACK - 1, 40))   # open over the board's middle
        p0, p1 = tspan(sgn, POCKET[0], POCKET[1])
        cut(holder, rbox(th, R_SLOT - S_BOARD_L / 2 - 0.6, R_SLOT - WIN_HALF + 0.1, p0, p1, Z_EAR1 - 0.5, Z_BACK))  # board's inner end over the ear
        x, y = rt(th, R_SLOT + S_HOLE_CC / 2)
        cut(holder, zc(x, y, 0, M3_PILOT / 2, 40))                                     # outer hole: M3 x 8 from the wheel side
        x, y = rt(th, R_SLOT - S_HOLE_CC / 2)
        if INNER_SCREW:
            cut(holder, zc(x, y, 0, M3_PILOT / 2, 40))                                 # inner hole: M3 x 8 as well
        else:
            add(holder, zc(x, y, Z_BACK - PIN_H, PIN_D / 2, Z_BACK + 0.5))             # inner hole: printed pin (a screw head
                                                                                       # there would foul the ear's rear edge)
    for hy, hx in EAR_HOLES:
        cut(holder, zc(hx, hy, 0, M4_HOLE / 2, 40))
        cut(holder, zc(hx, hy, Z_EAR1 + M4_UNDER_HEAD, M4_CBORE_D / 2, 40))            # counterbore: M4 x 12 still reaches the nut
    for r in TIE_R:
        cut(holder, rbox(TH_MID, r - TIE_SLOT / 2, r + TIE_SLOT / 2, -TIE_W / 2, TIE_W / 2, 0, 40))

    zb0 = Z_EAR0 - NUT_BAR_T
    nutbar = span(NUT_BAR_X[0], NUT_BAR_X[1], NUT_BAR_Y[0], NUT_BAR_Y[1], zb0, Z_EAR0)
    for hy, hx in EAR_HOLES:
        cut(nutbar, zc(hx, hy, 0, M4_HOLE / 2, 30))
        hexp = None
        for k in range(3):
            a = math.radians(60 * k)
            obb = adsk.core.OrientedBoundingBox3D.create(P(hx * mm, hy * mm, (zb0 - 1 + Z_EAR0 - NUT_FLOOR) / 2 * mm),
                                                         V(math.cos(a), math.sin(a), 0), V(-math.sin(a), math.cos(a), 0),
                                                         NUT_AF * mm, 12 * mm, (Z_EAR0 - NUT_FLOOR - zb0 + 1) * mm)
            b = tb.createBox(obb)
            if hexp is None:
                hexp = b
            else:
                tb.booleanOperation(hexp, b, I)
        cut(nutbar, hexp)

    # ================= reference: sensors and screws =================
    towers, flanges, boards, plugs, m3, trim = {}, {}, {}, {}, {}, {}
    for k, (th, sgn) in sens.items():
        t = rbox(th, R_SLOT - S_GAP / 2 - S_TOWER_T, R_SLOT - S_GAP / 2, -S_TOWER_W / 2, S_TOWER_W / 2, Z_TIP, Z_FL + 0.01)
        add(t, rbox(th, R_SLOT + S_GAP / 2, R_SLOT + S_GAP / 2 + S_TOWER_T, -S_TOWER_W / 2, S_TOWER_W / 2, Z_TIP, Z_FL + 0.01))
        towers[k] = t
        fl = lobes(th, sgn, S_FLANGE_L / 2, Z_FL, Z_PCBF)
        full = fl.volume
        tb.booleanOperation(fl, span(-60, 60, Y_TRIM, 90, 0, 40), I)                   # the inner end filed back to clear the ear
        trim[k] = (full - fl.volume) * 1000 / S_FLANGE_T                               # area filed off, mm2
        flanges[k] = fl
        bd = lobes(th, sgn, S_BOARD_L / 2, Z_PCBF, Z_BACK)
        s0, s1 = tspan(sgn, S_BAR[1] - 0.01, S_PIN_EDGE)
        add(bd, rbox(th, R_SLOT - S_STEM_HALF, R_SLOT + S_STEM_HALF, s0, s1, Z_PCBF, Z_BACK))
        boards[k] = bd
        p0, p1 = tspan(sgn, S_PIN_EDGE - 3.0, S_PIN_EDGE - 0.4)
        plugs[k] = rbox(th, R_SLOT - 4.0, R_SLOT + 4.0, p0, p1, Z_BACK, Z_BACK + 17.0)
        x, y = rt(th, R_SLOT + S_HOLE_CC / 2)
        m3[k] = zc(x, y, Z_FL - 2.0, 2.75, Z_FL)
        if INNER_SCREW:
            x, y = rt(th, R_SLOT - S_HOLE_CC / 2)
            add(m3[k], zc(x, y, Z_FL - 2.0, 2.75, Z_FL))
            print('sensor %s inner screw head reaches Y %.2f; ear edge %.1f: %.2f clear' % (k, y - 2.75, mv.Y_REAR, y - 2.75 - mv.Y_REAR))
    m4 = None
    for hy, hx in EAR_HOLES:
        c = zc(hx, hy, Z_EAR1 + M4_UNDER_HEAD, M4_HEAD_D / 2, Z_EAR1 + M4_UNDER_HEAD + M4_HEAD_H)
        add(c, zc(hx, hy, Z_EAR1 + M4_UNDER_HEAD - M4_LEN, 2.0, Z_EAR1 + M4_UNDER_HEAD + 0.01))
        m4 = c if m4 is None else add(m4, c)

    ctx = {b.name: tb.copy(b) for b in occ_ctx.component.bRepBodies if b.name != 'motor cover face'}
    for hn, hri, hro in HUBS:                                                           # every hub this holder is meant for
        hb_ = zc(0, 0, 0, hro, SKIRT_TOP)
        cut(hb_, zc(0, 0, -1, hri, SKIRT_TOP + 1))
        ctx[hn] = hb_
    if abs(R_SLOT - 40.30) > 0.01:                                                      # the mount's own context shows the 40.3 hub
        ctx.pop('drum v2 (skirt and ring)', None)
        for b in list(occ_ctx.component.bRepBodies):
            if b.name == 'drum v2 (skirt and ring)':
                b.deleteMe()
        for hn, hri, hro in HUBS:
            nb = occ_ctx.component.bRepBodies.add(tb.copy(ctx[hn]))
            nb.name, nb.opacity = hn, 0.45

    # ================= into the document =================
    def comp(nm):
        occ = root.occurrences.addNewComponent(adsk.core.Matrix3D.create())
        occ.component.name = nm
        return occ

    lib = app.materialLibraries.itemByName('Fusion Appearance Library')

    def put(occ, body, nm, colour=None, opacity=1.0):
        b = occ.component.bRepBodies.add(tb.copy(body))
        b.name = nm
        b.opacity = opacity
        if colour and lib:
            ap = lib.appearances.itemByName('Paint - Enamel Glossy (%s)' % colour)
            if ap:
                b.appearance = des.appearances.itemByName(ap.name) or des.appearances.addByCopy(ap, ap.name)
        return b

    occ_h, occ_s = comp('SENSOR HOLDER %s (printed)' % NAME.split('-')[-1]), comp('sensors and screws (reference)')
    put(occ_h, holder, 'sensor holder v3', 'Yellow')
    put(occ_h, nutbar, 'nut bar (two M4 nuts)', 'Yellow')
    for k in sens:
        put(occ_s, towers[k], 'sensor %s towers' % k, 'Black')
        put(occ_s, flanges[k], 'sensor %s flange (inner end filed)' % k, 'Black')
        put(occ_s, boards[k], 'sensor %s board' % k, 'Green')
        put(occ_s, plugs[k], 'sensor %s pins bent up, with plug' % k, 'Black', 0.6)
        put(occ_s, m3[k], 'sensor %s M3 screw head(s)' % k)
    put(occ_s, m4, 'M4 x 12 socket head screws')

    occ_p = comp('PRINT plate: holder v3 + nut bar')
    flip = adsk.core.Matrix3D.create()
    flip.setToRotation(math.pi, V(0, 1, 0), P(0, 0, 0))
    hp = tb.copy(holder)
    tb.transform(hp, flip)                                   # outboard face down
    m1 = adsk.core.Matrix3D.create()
    m1.translation = V(300 * mm, -30 * mm, Z_TOP * mm)
    tb.transform(hp, m1)
    npb = tb.copy(nutbar)
    tb.transform(npb, flip)                                  # ear face down, pockets up
    m2 = adsk.core.Matrix3D.create()
    m2.translation = V(300 * mm, -75 * mm, Z_EAR0 * mm)
    tb.transform(npb, m2)
    for b, nm in ((hp, 'holder v3 (print)'), (npb, 'nut bar (print)')):
        nb = occ_p.component.bRepBodies.add(b)
        nb.name = nm
        assert nb.isSolid

    # ================= checks =================
    fixed = {b.name: tb.copy(b) for b in occ_asm.component.bRepBodies}
    fixed.update(ctx)
    mine = {'holder': holder, 'nut bar': nutbar, 'M4 screws': m4}
    for k in sens:
        mine.update({'towers ' + k: towers[k], 'flange ' + k: flanges[k], 'board ' + k: boards[k], 'plug ' + k: plugs[k], 'M3 heads ' + k: m3[k]})
    allowed = {('M4 screws', 'holder'), ('M4 screws', 'nut bar'), ('M4 screws', 'ear, inner'), ('holder', 'board A'), ('holder', 'board B')}
    for k in sens:
        print('  holder / board %s: %.1f mm3 shared (a printed pin in the hole-less board model, if any)' % (k, overlap(holder, boards[k])))
    worst, names = 0.0, list(mine)
    for i, a in enumerate(names):
        for fn, fb in fixed.items():
            if (a, fn) in allowed:
                continue
            v = overlap(mine[a], fb)
            worst = max(worst, v)
            if v > 0.01:
                print('  OVERLAP %s / %s: %.2f mm3' % (a, fn, v))
        for b in names[i + 1:]:
            if (a, b) in allowed or (b, a) in allowed:
                continue
            v = overlap(mine[a], mine[b])
            worst = max(worst, v)
            if v > 0.01:
                print('  OVERLAP %s / %s: %.2f mm3' % (a, b, v))
    print('interference check, holder v3, nut bar, sensors, screws against each other, steel, axle, both hubs, boss: worst overlap %.3f mm3' % worst)

    # ================= numbers =================
    print('sensor stack: tips z %.2f, beam z %.2f, flange face (slot floor) z %.2f, board z %.2f..%.2f; holder rails z %.2f..%.2f' % (
        Z_TIP, Z_BEAM, Z_FL, Z_PCBF, Z_BACK, Z_BACK, Z_TOP))
    print('beam in the windows z %.1f..%.1f: %.2f above the bottom, %.2f below the rim; slot floor %.2f above the rim top; tips %.2f above the hub base ring' % (
        WIN_Z0, SKIRT_TOP - RIM_T, Z_BEAM - WIN_Z0, SKIRT_TOP - RIM_T - Z_BEAM, Z_FL - SKIRT_TOP, Z_TIP - RING_TOP))
    print('mount position as drawn: inner ear z %.2f, %.2f from the rim top; board %.2f above the ear face' % (Z_EAR0, Z_EAR0 - SKIRT_TOP, OVER_EAR_GAP))
    for nm, ri, ro in HUBS:
        print('radial room in the %.2f gap, %s: %.2f inside, %.2f outside' % (S_GAP, nm, ri - (R_SLOT - S_GAP / 2), (R_SLOT + S_GAP / 2) - ro))
    for k, (th, sgn) in sens.items():
        b0, b1 = tspan(sgn, S_BAR[0], S_BAR[1])
        x, y = rt(th, R_SLOT - S_HOLE_CC / 2, (b0 + b1) / 2)
        tip_y = y - (S_FLANGE_L / 2 - S_HOLE_CC / 2)
        print('sensor %s flange inner end reaches Y %.2f; ear edge %.1f: file %.2f mm off the end (a flange of %.2f long); if the flange is L long: file (%.2f - (%.2f - L) / 2)' % (
            k, tip_y, mv.Y_REAR, max(0.0, Y_TRIM - tip_y), S_FLANGE_L, Y_TRIM - tip_y, S_FLANGE_L))
    r_need = max(0.0, (Y_TRIM + (S_FLANGE_L / 2 - S_HOLE_CC / 2) + 0.2) / math.cos(math.radians(max(abs(TH_A), abs(TH_B)))) + S_HOLE_CC / 2 - R_SLOT)
    print('or no filing at all: a hub whose ring is %.1f mm bigger in radius (%.1f)' % (r_need, R_SLOT + r_need))
    xa = max(rt(TH_A, R_SLOT + s * S_STEM_HALF, S_PIN_EDGE)[0] for s in (-1, 1))
    xb = min(rt(TH_B, R_SLOT + s * S_STEM_HALF, -S_PIN_EDGE)[0] for s in (-1, 1))
    print('board A highest point X %.2f (base plate underside %.1f); board B lowest X %.2f (ears end %.1f)' % (xa, mv.X_BASE, xb, mv.X_LOW))
    print('screws: M4 x %d in a counterbore, %.1f of holder under the head; M3 x 8 from the wheel side (outer holes): %.2f through flange and board, %.2f into the holder' % (
        M4_LEN, M4_UNDER_HEAD, S_FLANGE_T + S_BOARD_T, 8.0 - S_FLANGE_T - S_BOARD_T))
    hb = occ_h.component.bRepBodies
    print('holder volume %.0f mm3, nut bar %.0f mm3' % (hb.item(0).volume * 1000, hb.item(1).volume * 1000))
    if export:
        em = des.exportManager
        path = os.path.join(OUT, NAME + '.stl')
        op = em.createSTLExportOptions(occ_p, path)
        op.meshRefinement = adsk.fusion.MeshRefinementSettings.MeshRefinementHigh
        em.execute(op)
        print('exported', path, os.path.getsize(path), 'bytes')
    occ_p.isLightBulbOn = False
    app.activeViewport.fit()
    return doc, {'flat': occ_flat, 'asm': occ_asm, 'ctx': occ_ctx, 'holder': occ_h, 'sensors': occ_s, 'print': occ_p}
