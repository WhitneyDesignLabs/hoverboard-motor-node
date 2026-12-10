"""Hoverboard encoder: slot-pitch test strip v1 (2026-11-29). PETG, 0.4 nozzle.

Question it answers: what is the finest slot pitch the slot-type sensor reads through a printed wall, and does
the sensor's infrared beam pass through solid PETG at all?

A flat base (lies on the bed) carries an upright wall, printed the same way the drum's skirt will print.
The wall is 1.5 mm thick (the planned skirt thickness) with five groups of five windows; slot = bar = pitch / 2:
    group 1: 3.0 mm pitch (what the sensor's stock 20-slot disk proves)   group 2: 2.5   group 3: 2.0
    group 4: 1.6                                                          group 5: 1.2
Notches in the base's front edge count the group (1 notch = group 1 ... 5 notches = group 5).
A closed rim runs over the windows, as it will on the drum. Left end: solid wall 1.5 mm thick (does infrared pass?).
Right end: solid wall 3.0 mm thick (does more plastic fix it?).

Builds in a NEW Fusion document and exports projects/3d-printers/jobs/hb-slot-strip-v1.stl. All sizes in mm.
"""
import adsk.core, adsk.fusion, os

OUT = os.path.join(os.path.expanduser("~"), "hoverboard-motor-node-out")   # where the STL is written; change as you like
NAME = "hb-slot-strip-v1"
PITCHES = (3.0, 2.5, 2.0, 1.6, 1.2)
SLOTS_PER_GROUP = 5
BASE_W, BASE_T = 10.0, 2.0
WALL_T, WALL_TOP = 1.5, 10.5
WIN_Z0, RIM_T = 3.0, 1.2
END_SOLID, BETWEEN = 8.0, 4.0
THICK_END_T = 3.0


def build(app):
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

    def box(x0, x1, y0, y1, z0, z1):
        obb = adsk.core.OrientedBoundingBox3D.create(P((x0 + x1) / 2 * mm, (y0 + y1) / 2 * mm, (z0 + z1) / 2 * mm),
                                                     V(1, 0, 0), V(0, 1, 0), (x1 - x0) * mm, (y1 - y0) * mm, (z1 - z0) * mm)
        return tb.createBox(obb)

    # layout along X
    groups = []
    x = END_SOLID
    for p in PITCHES:
        groups.append((x, p))
        x += SLOTS_PER_GROUP * p + BETWEEN
    length = x - BETWEEN + END_SOLID
    body = box(0, length, -BASE_W / 2, BASE_W / 2, 0, BASE_T)
    tb.booleanOperation(body, box(0, length, -WALL_T / 2, WALL_T / 2, BASE_T, WALL_TOP), U)
    tb.booleanOperation(body, box(length - END_SOLID + 1.5, length, -THICK_END_T / 2, THICK_END_T / 2, BASE_T, WALL_TOP), U)
    n_win = 0
    for gi, (gx, p) in enumerate(groups):
        for k in range(SLOTS_PER_GROUP):
            x0 = gx + k * p
            tb.booleanOperation(body, box(x0, x0 + p / 2, -WALL_T, WALL_T, WIN_Z0, WALL_TOP - RIM_T), D)
            n_win += 1
        for j in range(gi + 1):                       # counting notches in the front edge of the base
            nx = gx + 1.0 + j * 2.0
            tb.booleanOperation(body, box(nx, nx + 1.0, -BASE_W / 2 - 1, -BASE_W / 2 + 1.2, -1, BASE_T + 1), D)
    b = root.bRepBodies.add(body)
    b.name = NAME
    assert root.bRepBodies.count == 1 and b.isSolid
    bb = b.boundingBox
    print('strip %.1f x %.1f x %.1f mm, %d windows, volume %.0f mm3' % ((bb.maxPoint.x - bb.minPoint.x) * 10,
          (bb.maxPoint.y - bb.minPoint.y) * 10, (bb.maxPoint.z - bb.minPoint.z) * 10, n_win, b.volume * 1000))
    for gi, (gx, p) in enumerate(groups):
        print('  group %d: pitch %.1f, slot %.2f, bar %.2f, starts x = %.1f' % (gi + 1, p, p / 2, p / 2, gx))
    em = des.exportManager
    path = os.path.join(OUT, NAME + '.stl')
    op = em.createSTLExportOptions(root, path)
    op.meshRefinement = adsk.fusion.MeshRefinementSettings.MeshRefinementHigh
    em.execute(op)
    print('exported', path, os.path.getsize(path), 'bytes')
    app.activeViewport.fit()
    return doc
