"""Hoverboard node: steel mount v2.1, tab and slot (2026-11-30). 3.2 mm mild steel, plasma cut, welded.

v2.1 = v2 (fusion_mount_v2.py, cut and welded on 30 Nov) with the two things the weld-up showed:
  1. the M6 slot row on the clamp-plate side moves out from Y -40 to Y -44 and the base grows 4 mm that side
     (to Y -54), so a screw head or washer clears the outside fillet weld of the clamp plate;
  2. the clamp plate's two slots are drawn 0.35 over the plate (3.61), not 0.2: on this table their narrow width
     lies across the tighter-cutting axis and v2's needed a vise. The base's slots fitted and stay at 0.2.

Mount v1 (fusion_mount_v1.py) was four butted 3/16 in plates. v2 is the same layout (frame ABOVE the axle, clamp
screws in from the SIDE, bottom open) redrawn for the rules of 30 Nov: no bends, every part a flat cut, tab and
slot, self-fixturing, nothing can go in backwards, plate thickness a parameter. Numbers from fit coupon v1
(materials/plasma.md): plate 3.26, slot = plate + 0.2 wide and tab + 0.5 long, axle hole 16.3, rivnut hole 11.1.

Coordinates as the reference model: Z is the axle, Z = 0 the cover face, the axle flat faces -Y, +X is UP.

Five flat parts:
  base plate    top, the mounting face. 100 wide (Y), z 12 to 70 (58 long: a 1.5 in or 2 in square tube laid across
                it has a weld ledge each side), four M6 slots (two each side, 80 apart across, bolt pairs 16 to 46
                apart along the axle: 20, 25, 25.4, 30, 38.1, 40 and 45 mm T-slot spacings), plus a tongue (|Y| <= 26) reaching in to z 7.5,
                inside the drum's skirt, so the inner ear's slot has steel on both sides without giving up stance.
  inner ear     z 12 to 15.26 (same place as v1: full stance on the axle flat). 16.3 hole, two 5.5 holes for the
                printed sensor holder (position provisional).
  outer ear     z 50.74 to 54. 16.3 hole with a notch for the pressure bar, two 5.5 holes for the printed
                electronics sled (provisional, the same pattern as the inner ear's).
  clamp plate   on the flat's side, z 7.5 to 58.5, two 11.1 holes for M8 rivnuts.
  pressure bar  loose, 12 x 38.5, same plate, lies on the axle flat under the two clamp screws.
Joints: each ear has ONE tab up into the base (0.5 short of flush: the mounting face stays flat) and ONE tab
sideways through the clamp plate (2 proud, for welding). The clamp plate butts under the base (no tab: it has to
slide on sideways). Tab positions differ between the two ears, so they cannot be swapped or turned over; the base
goes one way only; the clamp plate is the same turned end for end, so it cannot be wrong.
Assembly: base face down on the bench, stand both ears in it, slide the clamp plate onto the ears' side tabs,
16 mm bar through both ear holes, tack.

Builds in a NEW Fusion document: component "flat" (the five parts lying on XY for cutting), component "assembled",
component "context" (axle, drum, boss: reference only). Prints an interference check. All sizes in mm.
"""
import adsk.core, adsk.fusion, math, os

NAME = "hb-mount-v2.1"
T = 3.26                     # measured plate
CLR_W, CLR_L = 0.2, 0.5      # slot wider than the plate; slot longer than the tab (coupon v1, slot 4)
CLR_W_CLAMP = 0.35           # the clamp plate's slots: narrow width across the table's X, which cuts about 0.1 tighter
TAB_PROUD, TAB_SHY = 2.0, 0.5
RELIEF_R = 1.2
AXLE_D, FLAT_D, FLAT_Z0, FLAT_Z1, AXLE_TIP = 15.95, 5.385, 11.45, 55.0, 57.0
AXLE_HOLE, RIVNUT_HOLE, HOLDER_HOLE = 16.3, 11.1, 5.5
X_BASE, X_LOW = 20.0, -20.0          # underside of the base plate; bottom edge of ears and clamp plate
Y_CLAMP, Y_REAR = -23.0, 28.0        # inner face of the clamp plate; rear edge of the ears
Z_IN, Z_OUT = 12.0, 54.0             # wheel-side face of the inner ear; outer face of the outer ear
WEB = 4.5                            # steel left between a slot and the plate's end
BASE_Y0, BASE_Y1, TONGUE_HALF_W = -54.0, 50.0, 26.0     # 4 mm wider on the clamp-plate side than v2
BASE_Z1 = 70.0                       # outer end of the base: 58 long, so a 2 in tube has a weld ledge each side
M6_ROWS, M6_W = (-44.0, 40.0), 6.6   # four M6 slots, two each side, 84 apart across; the -44 row clears the clamp plate's weld
M6_SPANS = ((17.0, 29.0), (45.0, 63.0))   # bolt-centre range of each slot along the axle: pairs 16 to 46 apart
TOP_TAB_W, SIDE_TAB_W = 15.0, 12.0
TOP_TAB_Y0 = {'in': 2.0, 'out': -12.0}      # where each ear's top tab starts (Y)
SIDE_TAB_X0 = {'in': -15.5, 'out': 3.5}     # where each ear's side tab starts (X)
RIVNUT_Z = (24.5, 41.5)
BAR_W, BAR_Z0, BAR_Z1 = 12.0, 16.0, 54.5
NOTCH_W, NOTCH_CLEAR = 12.6, 0.75
HOLDER_HOLES = ((21.0, 11.0), (21.0, -11.0))    # (Y, X): on the inner ear for the sensor holder, on the outer ear for the electronics sled
SKIRT_RI, SKIRT_RO, SKIRT_TOP = 39.55, 41.05, 10.5
BOSS_R, BOSS_TOP_R, BOSS_H = 24.0, 11.0, 5.4


def build(app, t=T, name=NAME):
    doc = app.documents.add(adsk.core.DocumentTypes.FusionDesignDocumentType)
    des = adsk.fusion.Design.cast(doc.products.itemByProductType('DesignProductType'))
    des.designType = adsk.fusion.DesignTypes.DirectDesignType
    des.fusionUnitsManager.distanceDisplayUnits = adsk.fusion.DistanceUnits.MillimeterDistanceUnits
    root = des.rootComponent
    tb = adsk.fusion.TemporaryBRepManager.get()
    P, V = adsk.core.Point3D.create, adsk.core.Vector3D.create
    mm = 0.1
    U = adsk.fusion.BooleanTypes.UnionBooleanType
    D = adsk.fusion.BooleanTypes.DifferenceBooleanType
    I = adsk.fusion.BooleanTypes.IntersectionBooleanType

    # ---- flat-part helpers: u across, v up, plate from w = 0 to t
    def rect(u0, u1, v0, v1, through=False):
        w0, w1 = (-1.0, t + 1.0) if through else (0.0, t)
        obb = adsk.core.OrientedBoundingBox3D.create(P((u0 + u1) / 2 * mm, (v0 + v1) / 2 * mm, (w0 + w1) / 2 * mm),
                                                     V(1, 0, 0), V(0, 1, 0), (u1 - u0) * mm, (v1 - v0) * mm, (w1 - w0) * mm)
        return tb.createBox(obb)

    def hole(u, v, d):
        return tb.createCylinderOrCone(P(u * mm, v * mm, -1 * mm), d / 2 * mm, P(u * mm, v * mm, (t + 1) * mm), d / 2 * mm)

    def clip(u, v, c, su=1, sv=1):
        """Cutter taking the corner at (u, v) off at 45 degrees, c along each edge; su, sv point into the part."""
        s = 1 / math.sqrt(2)
        obb = adsk.core.OrientedBoundingBox3D.create(P(u * mm, v * mm, t / 2 * mm), V(su * s, sv * s, 0), V(-sv * s, su * s, 0),
                                                     2 * c * s * mm, 4 * c * mm, (t + 2) * mm)
        return tb.createBox(obb)

    def add(a, *bs):
        for b in bs:
            tb.booleanOperation(a, b, U)
        return a

    def cut(a, *bs):
        for b in bs:
            tb.booleanOperation(a, b, D)
        return a

    slot_w = t + CLR_W
    slot_w_clamp = t + CLR_W_CLAMP
    z_ear = {'in': Z_IN, 'out': Z_OUT - t}                      # wheel-side face of each ear
    z_mid = {k: z_ear[k] + t / 2 for k in z_ear}
    z_pl0, z_pl1 = Z_IN - WEB, Z_OUT + WEB                      # ends of the clamp plate (and outer end of the base)

    # ---- ears: u = Y, v = X
    def ear(kind):
        e = rect(Y_CLAMP, Y_REAR, X_LOW, X_BASE)
        ty, sx = TOP_TAB_Y0[kind], SIDE_TAB_X0[kind]
        add(e, rect(ty, ty + TOP_TAB_W, X_BASE - 0.01, X_BASE + t - TAB_SHY))
        add(e, rect(Y_CLAMP - t - TAB_PROUD, Y_CLAMP + 0.01, sx, sx + SIDE_TAB_W))
        cut(e, hole(ty - RELIEF_R, X_BASE - 0.3, 2 * RELIEF_R), hole(ty + TOP_TAB_W + RELIEF_R, X_BASE - 0.3, 2 * RELIEF_R))
        cut(e, hole(Y_CLAMP + 0.3, sx - RELIEF_R, 2 * RELIEF_R), hole(Y_CLAMP + 0.3, sx + SIDE_TAB_W + RELIEF_R, 2 * RELIEF_R))
        cut(e, hole(0, 0, AXLE_HOLE))
        cut(e, clip(Y_REAR, X_LOW, 8.0, -1, 1))                 # rear bottom corner: knocks off a ground-strike point
        if kind == 'out':
            cut(e, rect(-FLAT_D - t - NOTCH_CLEAR, 0, -NOTCH_W / 2, NOTCH_W / 2, True))
        for hy, hx in HOLDER_HOLES:
            cut(e, hole(hy, hx, HOLDER_HOLE))
        return e

    # ---- base: u = Y, v = Z
    base = rect(BASE_Y0, BASE_Y1, Z_IN, BASE_Z1)
    add(base, rect(-TONGUE_HALF_W, TONGUE_HALF_W, z_pl0, Z_IN + 0.01))
    slots_base = {}
    for k in ('in', 'out'):
        uc = TOP_TAB_Y0[k] + TOP_TAB_W / 2
        s = (uc - (TOP_TAB_W + CLR_L) / 2, uc + (TOP_TAB_W + CLR_L) / 2, z_mid[k] - slot_w / 2, z_mid[k] + slot_w / 2)
        slots_base[k] = s
        cut(base, rect(*s, through=True))
    for my in M6_ROWS:
        for za, zb in M6_SPANS:
            cut(base, rect(my - M6_W / 2, my + M6_W / 2, za, zb, True))
            cut(base, hole(my, za, M6_W), hole(my, zb, M6_W))

    # ---- clamp plate: u = Z, v = X
    clamp = rect(z_pl0, z_pl1, X_LOW, X_BASE)
    slots_clamp = {}
    for k in ('in', 'out'):
        vc = SIDE_TAB_X0[k] + SIDE_TAB_W / 2
        s = (z_mid[k] - slot_w_clamp / 2, z_mid[k] + slot_w_clamp / 2, vc - (SIDE_TAB_W + CLR_L) / 2, vc + (SIDE_TAB_W + CLR_L) / 2)
        slots_clamp[k] = s
        cut(clamp, rect(*s, through=True))
    for z in RIVNUT_Z:
        cut(clamp, hole(z, 0, RIVNUT_HOLE))

    # ---- pressure bar: u = Z, v = X
    bar = rect(BAR_Z0, BAR_Z1, -BAR_W / 2, BAR_W / 2)

    parts = [('base plate', base), ('ear, inner', ear('in')), ('ear, outer', ear('out')), ('clamp plate', clamp), ('pressure bar', bar)]

    # ---- where each part goes: flat layout (10 mm apart) and assembled
    def frame(origin, ux, vx, wx):
        m = adsk.core.Matrix3D.create()
        m.setWithCoordinateSystem(P(origin[0] * mm, origin[1] * mm, origin[2] * mm), V(*ux), V(*vx), V(*wx))
        return m

    ROW2 = BASE_Z1 - z_pl0 + 10.0                             # second row of the flat layout, 10 mm above the base
    flat_shift = {'base plate': (-BASE_Y0, -z_pl0), 'clamp plate': (-z_pl0 + 114.0, -X_LOW),
                  'ear, inner': (-(Y_CLAMP - t - TAB_PROUD), -X_LOW + ROW2),
                  'ear, outer': (-(Y_CLAMP - t - TAB_PROUD) + 66.5, -X_LOW + ROW2),
                  'pressure bar': (-BAR_Z0 + 133.0, BAR_W / 2 + ROW2)}
    asm = {'base plate': frame((X_BASE, 0, 0), (0, 1, 0), (0, 0, 1), (1, 0, 0)),
           'ear, inner': frame((0, 0, z_ear['in'] + t), (0, 1, 0), (1, 0, 0), (0, 0, -1)),
           'ear, outer': frame((0, 0, z_ear['out'] + t), (0, 1, 0), (1, 0, 0), (0, 0, -1)),
           'clamp plate': frame((0, Y_CLAMP - t, 0), (0, 0, 1), (1, 0, 0), (0, 1, 0)),
           'pressure bar': frame((0, -FLAT_D - t, 0), (0, 0, 1), (1, 0, 0), (0, 1, 0))}

    def comp(nm):
        occ = root.occurrences.addNewComponent(adsk.core.Matrix3D.create())
        occ.component.name = nm
        return occ

    occ_flat, occ_asm, occ_ctx = comp('MOUNT v2.1 flat (for cutting)'), comp('MOUNT v2.1 assembled'), comp('context (reference only)')
    placed = {}
    for nm, body in parts:
        f = tb.copy(body)
        su, sv = flat_shift[nm]
        tb.transform(f, frame((su, sv, 0), (1, 0, 0), (0, 1, 0), (0, 0, 1)))
        fb = occ_flat.component.bRepBodies.add(f)
        fb.name = nm
        a = tb.copy(body)
        tb.transform(a, asm[nm])
        placed[nm] = a
        ab = occ_asm.component.bRepBodies.add(tb.copy(a))
        ab.name = nm
        bb = fb.boundingBox
        print('%-13s flat %.1f x %.1f mm, %.0f g' % (nm, (bb.maxPoint.x - bb.minPoint.x) * 10, (bb.maxPoint.y - bb.minPoint.y) * 10, fb.volume * 7.85))

    # ---- context: axle with its flat, drum v2 skirt and ring, the cover's boss
    def zc(z0, r0, z1, r1=None):
        r1 = r0 if r1 is None else r1
        return tb.createCylinderOrCone(P(0, 0, z0 * mm), r0 * mm, P(0, 0, z1 * mm), r1 * mm)

    def span(x0, x1, y0, y1, z0, z1):
        obb = adsk.core.OrientedBoundingBox3D.create(P((x0 + x1) / 2 * mm, (y0 + y1) / 2 * mm, (z0 + z1) / 2 * mm),
                                                     V(1, 0, 0), V(0, 1, 0), (x1 - x0) * mm, (y1 - y0) * mm, (z1 - z0) * mm)
        return tb.createBox(obb)

    axle = zc(0, AXLE_D / 2, AXLE_TIP)
    cut(axle, span(-10, 10, -10, -FLAT_D, FLAT_Z0, FLAT_Z1))
    drum = zc(0, SKIRT_RO, SKIRT_TOP)
    add(drum, zc(0, 47.0, 2.0))
    cut(drum, zc(-1, SKIRT_RI, SKIRT_TOP + 1))
    boss = zc(0, BOSS_R, BOSS_H, BOSS_TOP_R)
    cover = zc(-3, 75.0, 0)
    ctx = {'axle 15.95 with flat': axle, 'drum v2 (skirt and ring)': drum, 'boss on the cover': boss, 'motor cover face': cover}
    for nm, b in ctx.items():
        nb = occ_ctx.component.bRepBodies.add(tb.copy(b))
        nb.name = nm
        nb.opacity = 0.45 if nm != 'axle 15.95 with flat' else 1.0

    # ---- checks
    def overlap(a, b):
        c = tb.copy(a)
        try:
            tb.booleanOperation(c, b, I)
        except Exception:
            return 0.0
        return c.volume * 1000 if c.faces.count else 0.0

    names = [n for n, _ in parts]
    worst = 0.0
    for i in range(len(names)):
        for j in range(i + 1, len(names)):
            v = overlap(placed[names[i]], placed[names[j]])
            worst = max(worst, v)
            if v > 0.01:
                print('  OVERLAP %s / %s: %.2f mm3' % (names[i], names[j], v))
        for cn, cb in ctx.items():
            if cn == 'motor cover face':
                continue
            v = overlap(placed[names[i]], cb)
            worst = max(worst, v)
            if v > 0.01:
                print('  OVERLAP %s / %s: %.2f mm3' % (names[i], cn, v))
    print('interference check, steel against steel and against axle, drum and boss: worst overlap %.3f mm3' % worst)
    for k in ('in', 'out'):
        sb, sc = slots_base[k], slots_clamp[k]
        print('ear %-3s z %.2f..%.2f | base slot Y %.2f..%.2f, Z %.2f..%.2f (%.2f x %.2f) | clamp slot Z %.2f..%.2f, X %.2f..%.2f (%.2f x %.2f)' % (
            k, z_ear[k], z_ear[k] + t, sb[0], sb[1], sb[2], sb[3], sb[1] - sb[0], sb[3] - sb[2], sc[0], sc[1], sc[2], sc[3], sc[3] - sc[2], sc[1] - sc[0]))
    r_tongue = math.hypot(X_BASE + t, TONGUE_HALF_W)
    r_clamp = math.hypot(X_BASE, Y_CLAMP - t)
    print('inside the drum: base tongue corner at radius %.1f, clamp plate corner %.1f, skirt inside %.2f; both end at z %.1f, boss top %.1f' % (
        r_tongue, r_clamp, SKIRT_RI, z_pl0, BOSS_H))
    print('stance: ears z %.2f to %.2f (%.2f outside to outside); webs beyond the slots %.2f; base z %.1f..%.1f (tongue from %.1f), clamp z %.1f..%.1f' % (
        Z_IN, Z_OUT, Z_OUT - Z_IN, WEB - CLR_W / 2, Z_IN, BASE_Z1, z_pl0, z_pl0, z_pl1))
    print('mounting: four M6 slots %.1f wide at Y %.0f and %+.0f; bolt centres z %s; pairs %.0f to %.0f mm apart along the axle, %.0f across' % (
        M6_W, M6_ROWS[0], M6_ROWS[1], ' and '.join('%.0f..%.0f' % s for s in M6_SPANS), M6_SPANS[1][0] - M6_SPANS[0][1], M6_SPANS[1][1] - M6_SPANS[0][0], M6_ROWS[1] - M6_ROWS[0]))
    print('weld room on the clamp side: plate outer face Y %.2f, a 12 mm washer at the slot reaches Y %.1f: %.1f mm between' % (
        Y_CLAMP - t, M6_ROWS[0] + 6, (Y_CLAMP - t) - (M6_ROWS[0] + 6)))
    print('ground clearance under the steel on a 172 mm tire: %.0f mm; mounting face %.2f above the axle centre' % (86 + X_LOW, X_BASE + t))
    app.activeViewport.fit()
    return doc, occ_flat, occ_asm, occ_ctx
