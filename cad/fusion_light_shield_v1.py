"""Hoverboard node: LIGHT SHIELD v1 (2026-12-07). Printed in BLACK PETG. Fits holder v4 + hub v3b.

Why: the torch test of 1 Dec FAILED (bright torch on the sensors: net 275 instead of 328 in one turn). Decided 6 Dec: fit a
light shield on every version; do not take chances.

What it is: a separate part that goes on from the WHEEL side after the sensors are on the holder (a bolt-up job, no
bought part modified). A thin roof lies against the two sensors' flange faces; the sensor towers poke through four
cut-outs; the same four M3 screws that hold the sensors clamp it (M3 x 10 instead of M3 x 8). From the roof, walls
hang toward the wheel and make a dark tunnel around the stretch of the hub's slotted skirt that the sensors read:
  * an outer arc wall outside the outer screw heads (the bright side: rear and outside of the wheel well),
  * a straight inner wall just behind the ear's rear edge (two notches for the inner screw heads; they face the nut bar),
  * an end wall at each end of the tunnel with a slot that the skirt runs through.
Walls stop 1.2 above the hub's base ring; the roof is 1.2 above the skirt's rim.

ASSUMPTIONS (not measured): stray light reaches the receiver through the open gap between the towers and through
the skirt's windows next to the sensors, not through the back of the board. Hub axial run-out under 0.8 mm.
Screw heads up to 5.5 mm across. To prove: torch test on hub v3b bare, then with this fitted.

Coordinates as the mount: Z the axle, Z = 0 the cover face, +X up, +Y the rear. Angles from +Y toward +X. mm.
Builds holder v4 with its context (a NEW unsaved Fusion document) and adds the shield. Prints roof-down, no supports.
"""
import adsk.core, adsk.fusion, math, os, importlib.util

HERE = os.path.dirname(os.path.abspath(__file__))
OUT = os.path.join(os.path.expanduser("~"), "hoverboard-motor-node-out")   # where the STL is written; change as you like
NAME = "hb-light-shield-v1"

HUB_RI, HUB_RO, HUB_TOP, HUB_RING_TOP = 41.55, 43.05, 10.5, 2.0     # hub v3b
ROOF_T, WALL_T = 1.0, 1.5
WALL_Z0 = 3.2                    # wall bottoms above the cover face (hub base ring top is 2.0)
R_OUT = 58.0                     # outer wall, outside the outer M3 heads (holder v4 itself reaches 58.0)
EAR_GAP = 0.4                    # inner wall behind the ear's rear edge
X_MAX = 19.4                     # stay under the base plate (underside X 20)
EXT_MM = 13.0                    # tunnel length beyond each sensor's centre, along the skirt
SKIRT_CLR, TOWER_CLR = 0.8, 0.5
M3_CLEAR_D, HEAD_NOTCH_R = 3.4, 3.5


def _load(name):
    spec = importlib.util.spec_from_file_location(name, os.path.join(HERE, name + '.py'))
    m = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(m)
    return m


def build(app, export=True):
    sh = _load('fusion_sensor_holder_v3')
    sh.R_SLOT, sh.INNER_SCREW, sh.S_FLANGE_L, sh.S_BOARD_T = 42.3, True, 25.95, 1.43
    sh.NAME = 'hb-sensor-holder-v4'
    sh.HUBS = (('hub v3b, wall 1.5', HUB_RI, HUB_RO),)
    doc, occs = sh.build(app, export=False)
    mv = _load('fusion_mount_v2p1')
    des = adsk.fusion.Design.cast(doc.products.itemByProductType('DesignProductType'))
    root = des.rootComponent
    tb = adsk.fusion.TemporaryBRepManager.get()
    P, V = adsk.core.Point3D.create, adsk.core.Vector3D.create
    mm = 0.1
    U = adsk.fusion.BooleanTypes.UnionBooleanType
    D = adsk.fusion.BooleanTypes.DifferenceBooleanType
    I = adsk.fusion.BooleanTypes.IntersectionBooleanType

    R = sh.R_SLOT
    Z_FL = mv.Z_IN + mv.T + sh.OVER_EAR_GAP - sh.S_FLANGE_T          # flange face = top of the roof
    ZR0 = Z_FL - ROOF_T
    YC = mv.Y_REAR + EAR_GAP
    ext = math.degrees(EXT_MM / R)
    TH0 = sh.TH_B - ext
    TH1 = min(sh.TH_A + ext, math.degrees(math.asin(X_MAX / R_OUT)) - 0.1)

    def zc(x, y, z0, r, z1):
        return tb.createCylinderOrCone(P(x * mm, y * mm, z0 * mm), r * mm, P(x * mm, y * mm, z1 * mm), r * mm)

    def span(x0, x1, y0, y1, z0, z1):
        obb = adsk.core.OrientedBoundingBox3D.create(P((x0 + x1) / 2 * mm, (y0 + y1) / 2 * mm, (z0 + z1) / 2 * mm),
                                                     V(1, 0, 0), V(0, 1, 0), (x1 - x0) * mm, (y1 - y0) * mm, (z1 - z0) * mm)
        return tb.createBox(obb)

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

    def ring(r0, r1, z0, z1):
        return cut(zc(0, 0, z0, r1, z1), zc(0, 0, z0 - 1, r0, z1 + 1))

    def overlap(a, b):
        c = tb.copy(a)
        try:
            tb.booleanOperation(c, b, I)
        except Exception:
            return 0.0
        return c.volume * 1000 if c.faces.count else 0.0

    # the region the shield may occupy: behind the ear, under the base plate, between the two end angles
    keep = span(-200, X_MAX, YC, 200, -50, 60)
    tb.booleanOperation(keep, rbox(TH0, -300, 300, 0, 300, -60, 70), I)
    tb.booleanOperation(keep, rbox(TH1, -300, 300, -300, 0, -60, 70), I)
    tb.booleanOperation(keep, zc(0, 0, -60, R_OUT, 70), I)

    zw1 = ZR0 + 0.01
    shield = ring(15, R_OUT, ZR0, Z_FL)                                              # roof
    add(shield, ring(R_OUT - WALL_T, R_OUT, WALL_Z0, zw1))                           # outer arc wall
    add(shield, span(-200, 200, YC, YC + WALL_T, WALL_Z0, zw1))                      # inner straight wall
    add(shield, rbox(TH0, 0, R_OUT, 0, WALL_T, WALL_Z0, zw1))                        # end wall, low end
    add(shield, rbox(TH1, 0, R_OUT, -WALL_T, 0, WALL_Z0, zw1))                       # end wall, high end
    tb.booleanOperation(shield, keep, I)
    cut(shield, ring(HUB_RI - SKIRT_CLR, HUB_RO + SKIRT_CLR, 0, ZR0))                # the skirt's way through the end walls
    c = TOWER_CLR
    for th in (sh.TH_A, sh.TH_B):
        g, t, w = sh.S_GAP / 2, sh.S_TOWER_T, sh.S_TOWER_W / 2
        cut(shield, rbox(th, R - g - t - c, R - g + c, -w - c, w + c, 0, 40),
            rbox(th, R + g - c, R + g + t + c, -w - c, w + c, 0, 40))                # towers through the roof
        for r in (R - sh.S_HOLE_CC / 2, R + sh.S_HOLE_CC / 2):
            x, y = rt(th, r)
            cut(shield, zc(x, y, 0, M3_CLEAR_D / 2, 40), zc(x, y, 0, HEAD_NOTCH_R, ZR0))   # screw, and room for its head
    assert shield.lumps.count == 1, 'shield is in %d pieces' % shield.lumps.count

    # ---- checks against everything already in the document
    worst = 0.0
    for key in ('asm', 'ctx', 'holder', 'sensors'):
        for b in occs[key].component.bRepBodies:
            if b.name == 'motor cover face' or 'M3 screw' in b.name:
                continue                                    # M3 heads are drawn under the flange; with the shield they sit under the roof
            v = overlap(shield, tb.copy(b))
            worst = max(worst, v)
            if v > 0.01:
                print('  OVERLAP shield / %s: %.2f mm3' % (b.name, v))
    print('interference check, shield against steel, axle, hub skirt, holder, nut bar, sensors: worst overlap %.3f mm3' % worst)
    print('roof z %.2f..%.2f (flange face %.2f); skirt rim top %.1f: %.2f clear. Walls z %.1f..%.2f; hub base ring top %.1f: %.1f clear' % (
        ZR0, Z_FL, Z_FL, HUB_TOP, ZR0 - HUB_TOP, WALL_Z0, ZR0, HUB_RING_TOP, WALL_Z0 - HUB_RING_TOP))
    print('tunnel from %.1f to %.1f degrees (sensors at %.1f and %.1f): %.1f mm of skirt past sensor B, %.1f mm past sensor A' % (
        TH0, TH1, sh.TH_B, sh.TH_A, math.radians(sh.TH_B - TH0) * R, math.radians(TH1 - sh.TH_A) * R))
    print('outer wall r %.1f..%.1f; inner wall Y %.1f..%.1f (ear edge %.1f); highest X %.2f (base plate underside 20)' % (
        R_OUT - WALL_T, R_OUT, YC, YC + WALL_T, mv.Y_REAR, R_OUT * math.sin(math.radians(TH1))))
    print('screws: M3 x 10 in place of M3 x 8: %.2f through roof, flange and board, %.2f into the holder (rail %.1f thick)' % (
        ROOF_T + sh.S_FLANGE_T + sh.S_BOARD_T, 10.0 - ROOF_T - sh.S_FLANGE_T - sh.S_BOARD_T, sh.RAIL_T))
    print('shield volume %.0f mm3 (about %.1f g in PETG)' % (shield.volume * 1000, shield.volume * 1.27))

    # ---- into the document
    lib = app.materialLibraries.itemByName('Fusion Appearance Library')
    occ = root.occurrences.addNewComponent(adsk.core.Matrix3D.create())
    occ.component.name = 'LIGHT SHIELD v1 (printed, black)'
    b = occ.component.bRepBodies.add(tb.copy(shield))
    b.name = 'light shield v1'
    if lib:
        ap = lib.appearances.itemByName('Paint - Enamel Glossy (Red)')
        if ap:
            b.appearance = des.appearances.itemByName(ap.name) or des.appearances.addByCopy(ap, ap.name)   # red in the picture only, so it shows

    occ_p = root.occurrences.addNewComponent(adsk.core.Matrix3D.create())
    occ_p.component.name = 'PRINT plate: light shield v1'
    sp = tb.copy(shield)
    flip = adsk.core.Matrix3D.create()
    flip.setToRotation(math.pi, V(0, 1, 0), P(0, 0, 0))
    tb.transform(sp, flip)                                   # roof down
    m1 = adsk.core.Matrix3D.create()
    m1.translation = V(300 * mm, -120 * mm, Z_FL * mm)
    tb.transform(sp, m1)
    nb = occ_p.component.bRepBodies.add(sp)
    nb.name = 'light shield v1 (print)'
    assert nb.isSolid
    if export:
        em = des.exportManager
        path = os.path.join(OUT, NAME + '.stl')
        op = em.createSTLExportOptions(occ_p, path)
        op.meshRefinement = adsk.fusion.MeshRefinementSettings.MeshRefinementHigh
        em.execute(op)
        print('exported', path, os.path.getsize(path), 'bytes')
    occ_p.isLightBulbOn = False
    app.activeViewport.fit()
    return doc, occs, occ
