"""Weld jig v1 for mount v2.1 (2026-12-06). Printed PETG, two parts, stands in for the 16 mm bar.

BLOCK: sits between the two ears (35.48 apart) and holds them parallel and square; bored for the pin.
PIN: 16.0 through the outer ear (16.3 hole), the block and the inner ear; lines the two axle holes up.
Use: base face down, ears in their slots, block between them, pin through, clamp plate on, TACK QUICKLY, pull the pin
and drop the block out before the plate heats it (PETG softens near 80 C). Do the full welds without the jig.
Both parts are drawn as printed (bed side down), side by side, in a NEW unsaved Fusion document. mm.
"""
import adsk.core, adsk.fusion, os

T = 3.26
Z_IN, Z_OUT = 12.0, 54.0
BETWEEN = (Z_OUT - T) - (Z_IN + T)          # 35.48
BLOCK_H = BETWEEN - 0.25                    # 35.23: slides in, no rattle worth the name
X0, X1 = -17.0, 15.0                        # base plate underside is at +20, ear bottoms at -20
Y0, Y1 = -12.0, 22.0                        # clamp plate at -23 (rivnut bodies reach about -14); ear rear edge at +28
BORE_D, PIN_D = 16.4, 16.0                  # axle holes are 16.3
PIN_LEN = T + BETWEEN + T + 8.0             # through both ears and 8 out the far side
HEAD_D, HEAD_H = 26.0, 5.0
HERE = os.path.dirname(os.path.abspath(__file__))
JOBS = os.path.normpath(os.path.join(HERE, '..', '3d-printers', 'jobs'))


def build(app):
    doc = app.documents.add(adsk.core.DocumentTypes.FusionDesignDocumentType)
    des = adsk.fusion.Design.cast(doc.products.itemByProductType('DesignProductType'))
    des.designType = adsk.fusion.DesignTypes.DirectDesignType
    root = des.rootComponent
    tb = adsk.fusion.TemporaryBRepManager.get()
    P, V = adsk.core.Point3D.create, adsk.core.Vector3D.create
    mm = 0.1
    D = adsk.fusion.BooleanTypes.DifferenceBooleanType
    U = adsk.fusion.BooleanTypes.UnionBooleanType

    def box(x0, x1, y0, y1, z0, z1):
        ob = adsk.core.OrientedBoundingBox3D.create(P((x0 + x1) / 2 * mm, (y0 + y1) / 2 * mm, (z0 + z1) / 2 * mm),
                                                    V(1, 0, 0), V(0, 1, 0), (x1 - x0) * mm, (y1 - y0) * mm, (z1 - z0) * mm)
        return tb.createBox(ob)

    def cyl(x, y, z0, r0, z1, r1=None):
        return tb.createCylinderOrCone(P(x * mm, y * mm, z0 * mm), r0 * mm, P(x * mm, y * mm, z1 * mm), (r0 if r1 is None else r1) * mm)

    block = box(X0, X1, Y0, Y1, 0, BLOCK_H)
    tb.booleanOperation(block, cyl(0, 0, -1, BORE_D / 2, BLOCK_H + 1), D)
    tb.booleanOperation(block, cyl(0, 0, -0.01, BORE_D / 2 + 1.0, 1.0, BORE_D / 2), D)                 # lead-in, both ends
    tb.booleanOperation(block, cyl(0, 0, BLOCK_H - 1.0, BORE_D / 2, BLOCK_H + 0.01, BORE_D / 2 + 1.0), D)
    px = 50.0
    pin = cyl(px, 0, 0, HEAD_D / 2, HEAD_H)
    tb.booleanOperation(pin, cyl(px, 0, HEAD_H - 0.01, PIN_D / 2, HEAD_H + PIN_LEN - 1.5), U)
    tb.booleanOperation(pin, cyl(px, 0, HEAD_H + PIN_LEN - 1.51, PIN_D / 2, HEAD_H + PIN_LEN, PIN_D / 2 - 1.5), U)   # tapered tip
    occ = root.occurrences.addNewComponent(adsk.core.Matrix3D.create())
    occ.component.name = 'PRINT weld jig v1 for mount v2.1'
    for nm, b in (('weld jig block %.2f tall' % BLOCK_H, block), ('weld jig pin %.1f dia' % PIN_D, pin)):
        nb = occ.component.bRepBodies.add(b)
        nb.name = nm
        bb = nb.boundingBox
        print('%-26s %.1f x %.1f x %.1f mm, %.1f g PETG' % (nm, (bb.maxPoint.x - bb.minPoint.x) * 10, (bb.maxPoint.y - bb.minPoint.y) * 10,
                                                        (bb.maxPoint.z - bb.minPoint.z) * 10, nb.volume * 1.27))
    print('between the ears %.2f; pin shaft %.1f long; block clears base by %.1f, clamp plate by %.1f' % (BETWEEN, PIN_LEN, 20.0 - X1, Y0 + 23.0))
    path = os.path.join(JOBS, 'hb-weld-jig-v1.stl')
    op = des.exportManager.createSTLExportOptions(occ, path)
    op.meshRefinement = adsk.fusion.MeshRefinementSettings.MeshRefinementHigh
    print(path, des.exportManager.execute(op), os.path.getsize(path))
    app.activeViewport.fit()
    return doc
