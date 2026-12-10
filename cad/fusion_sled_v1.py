"""Electronics sled v1 (2026-12-06): a LAYOUT PLATE, printable, for the first wired prototype.

It is sled v0's flange and roof (fusion_node_v1.py, which passed the interference checks against mount v2.1), made
printable, with a grid of zip-tie slots in the roof instead of fixed pockets. The RioRand, the node board, and later
the buck and the CAN board are tied on wherever they sit best; the real enclosure (v2) is drawn from that.
Hangs on the OUTER ear's two 5.5 mm holes (Y 21, X +/-11) with M5 screws and nuts; the roof lies 0.5 mm under the
base plate. The brake fork leaves the outer ear where it is, so this part should carry over.
Differences from v0: the step round the ear-to-base weld bead is a 45 degree chamfer (prints without support, roof
side down); plain 5.5 holes (no captive nuts). Builds in a NEW unsaved Fusion document. mm; mount coordinates
(Z = axle, Z 54 = outer ear's outboard face, +X up, +Y rear).
"""
import adsk.core, adsk.fusion, os, math

HERE = os.path.dirname(os.path.abspath(__file__))
JOBS = os.path.normpath(os.path.join(HERE, '..', '3d-printers', 'jobs'))
X_BASE, Y_CLAMP, Y_REAR, Z_OUT = 20.0, -23.0, 28.0, 54.0          # mount v2.1
EAR_HOLES = ((21.0, 11.0), (21.0, -11.0))                         # (Y, X)
XR = X_BASE - 0.5                # top of the roof
ROOF_T = 3.0
FL_T = 5.0                       # flange thickness along the axle
FL_X0, NECK_X0 = -19.0, 10.0
Z_END = Z_OUT + 82.0
ROOF_Y = (-46.0, 52.0)
BEAD = 5.0                       # chamfer leg at the ear / base weld
SLOT_W, SLOT_L = 3.0, 8.0        # zip-tie slots (ties up to 2.5 mm wide pass; 8 long lets two share one)
SLOT_Y = [-41.0 + 10.0 * i for i in range(10)]        # -41 .. 49
SLOT_Z = [Z_OUT + 20.0 + 13.0 * i for i in range(5)]  # 74 .. 126
RIO = (31.45, 44.9, 62.9)        # RioRand with heat sink: tall, wide, long (measured 6 Dec; 29 Nov gave 31.03 x 44.93 x 62.95)


def build(app):
    doc = app.documents.add(adsk.core.DocumentTypes.FusionDesignDocumentType)
    des = adsk.fusion.Design.cast(doc.products.itemByProductType('DesignProductType'))
    des.designType = adsk.fusion.DesignTypes.DirectDesignType
    root = des.rootComponent
    tb = adsk.fusion.TemporaryBRepManager.get()
    P, V = adsk.core.Point3D.create, adsk.core.Vector3D.create
    mm = 0.1
    U, D = adsk.fusion.BooleanTypes.UnionBooleanType, adsk.fusion.BooleanTypes.DifferenceBooleanType

    def span(x0, x1, y0, y1, z0, z1):
        ob = adsk.core.OrientedBoundingBox3D.create(P((x0 + x1) / 2 * mm, (y0 + y1) / 2 * mm, (z0 + z1) / 2 * mm),
                                                    V(1, 0, 0), V(0, 1, 0), (x1 - x0) * mm, (y1 - y0) * mm, (z1 - z0) * mm)
        return tb.createBox(ob)

    def zc(x, y, z0, r, z1):
        return tb.createCylinderOrCone(P(x * mm, y * mm, z0 * mm), r * mm, P(x * mm, y * mm, z1 * mm), r * mm)

    def xc(y, z, x0, r, x1):
        return tb.createCylinderOrCone(P(x0 * mm, y * mm, z * mm), r * mm, P(x1 * mm, y * mm, z * mm), r * mm)

    y0, y1 = Y_CLAMP + 0.5, Y_REAR
    sled = span(FL_X0, XR, y0, y1, Z_OUT, Z_OUT + FL_T)                                   # flange on the ear
    tb.booleanOperation(sled, span(NECK_X0, XR, y0, y1, Z_OUT + FL_T - 0.01, Z_OUT + 9.0), U)   # neck
    s = 1 / math.sqrt(2)                                                                    # chamfer at the weld bead
    cx, cz = XR - BEAD / 2 + 5 * s, Z_OUT + BEAD / 2 - 5 * s
    ob = adsk.core.OrientedBoundingBox3D.create(P(cx * mm, (y0 + y1) / 2 * mm, cz * mm), V(s, 0, s), V(0, 1, 0), 30 * mm, (y1 - y0 + 2) * mm, 10 * mm)
    tb.booleanOperation(sled, tb.createBox(ob), D)
    tb.booleanOperation(sled, zc(0, 0, Z_OUT - 1, 10.5, Z_OUT + 10), D)                    # axle tip and cable
    tb.booleanOperation(sled, span(-7.5, 7.5, -12.5, 0, Z_OUT - 1, Z_OUT + FL_T + 0.01), D)  # pressure bar end
    for hy, hx in EAR_HOLES:
        tb.booleanOperation(sled, zc(hx, hy, Z_OUT - 1, 2.75, Z_OUT + 10), D)
    roof = span(XR - ROOF_T, XR, ROOF_Y[0], ROOF_Y[1], Z_OUT + 6.0, Z_END)
    tb.booleanOperation(roof, span(0, 30, 32.5, 60, Z_OUT, Z_OUT + 15.0), D)               # room for M6 nuts under the base
    tb.booleanOperation(roof, span(0, 30, -60, -36.5, Z_OUT, Z_OUT + 15.0), D)
    n = 0
    for sy in SLOT_Y:
        for sz in SLOT_Z:
            tb.booleanOperation(roof, span(XR - ROOF_T - 1, XR + 1, sy - SLOT_W / 2, sy + SLOT_W / 2, sz - SLOT_L / 2, sz + SLOT_L / 2), D)
            n += 1
    tb.booleanOperation(sled, roof, U)
    for wy in (y0, y1 - 3.0):                                                               # two ribs under the roof, flange to z 100
        rib = span(XR - ROOF_T - 3.0, XR - ROOF_T + 0.01, wy, wy + 3.0, Z_OUT + FL_T - 0.01, Z_OUT + 46.0)
        tb.booleanOperation(sled, rib, U)

    def comp(nm):
        o = root.occurrences.addNewComponent(adsk.core.Matrix3D.create())
        o.component.name = nm
        return o
    oa = comp('sled v1 layout plate, as mounted')
    b = oa.component.bRepBodies.add(tb.copy(sled)); b.name = 'sled v1 layout plate'
    assert b.isSolid and b.lumps.count == 1, b.lumps.count
    rio_x1 = XR - ROOF_T - 3.0
    r = oa.component.bRepBodies.add(span(rio_x1 - RIO[0], rio_x1, 6.0, 6.0 + RIO[1], Z_OUT + 14.0, Z_OUT + 14.0 + RIO[2]))
    r.name = 'RioRand envelope %.1f x %.1f x %.1f (reference: one possible place)' % RIO
    r.opacity = 0.3
    pr = tb.copy(sled)                                                                     # print: roof's top face on the bed
    m = adsk.core.Matrix3D.create()
    m.setWithCoordinateSystem(P(0, 0, 0), V(0, 0, -1), V(0, 1, 0), V(1, 0, 0))
    tb.transform(pr, m)
    bb = pr.boundingBox
    m2 = adsk.core.Matrix3D.create()
    m2.translation = V(-bb.minPoint.x, -bb.minPoint.y, -bb.minPoint.z)
    tb.transform(pr, m2)
    op_ = comp('PRINT sled v1 layout plate')
    pb = op_.component.bRepBodies.add(pr); pb.name = 'PRINT sled v1'
    bb = pb.boundingBox
    print('sled v1: %d slots %.0f x %.0f; print %.1f x %.1f x %.1f mm, %.1f g PETG; roof top X %.1f (base underside %.1f); outboard end z %.0f; lowest X %.1f' % (
        n, SLOT_W, SLOT_L, bb.maxPoint.x * 10, bb.maxPoint.y * 10, bb.maxPoint.z * 10, pb.volume * 1.27, XR, X_BASE, Z_END, FL_X0))
    path = os.path.join(JOBS, 'hb-sled-v1-layout-plate.stl')
    eo = des.exportManager.createSTLExportOptions(op_, path)
    eo.meshRefinement = adsk.fusion.MeshRefinementSettings.MeshRefinementHigh
    print(path, des.exportManager.execute(eo), os.path.getsize(path))
    op_.isLightBulbOn = False
    app.activeViewport.fit()
    return doc
