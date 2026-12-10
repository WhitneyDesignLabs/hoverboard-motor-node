"""Hoverboard encoder drum v2 (2026-11-30). OPAQUE filament, 0.4 nozzle.

Drum v1 asked the infrared beam to pass through a translucent PETG wall and be blocked by a vinyl comb; the wall
turned out to be a diffuser (firmware/quad-test/RESULTS.md). The decision: stop passing the beam through
plastic. v2 is ONE opaque part with real openings, like the sensor's own 20-slot disk (1.5 mm slots, 3 mm pitch),
which counted every edge in the first sensor test. No vinyl.

- Base: a narrow ring at the skirt plus THREE arms to pads on the 118 mm cover-screw circle, 2 mm thick. The pads go
  on alternate cover screws; the other three screws stay stock, metal to metal, and are not removed (decided 29 Nov).
  Holes 4.5 mm, countersunk on top for the motor's own M4 x 10 countersunk screws.
- Skirt: inside radius 39.55 (same as v1, which fitted), wall 1.5 mm (the slot strip's wall), top 10.5 mm above the
  cover. Middle of the wall at 40.30 (sensor holder v0's slot centre is 40.15).
- Windows: N_SLOTS openings cut right through the wall, slot = bar = half a pitch at the middle of the wall, from
  3.0 mm above the cover up to a closed rim 1.2 mm thick (same heights as hb-slot-strip-v1). The bars are the
  "fingers"; the rim ties their tips together so none can bend or snag. RIM_T = 0 gives free fingers.
- N_SLOTS: 82 puts holder v0's two sensors (29.7 degrees apart) 0.235 pitch apart = 85 degrees of phase, slots
  1.54 mm (the proven size). 84 would give 0.07 pitch (25 degrees: poor). If the strip shows 2.5 mm pitch reads
  cleanly, use 100 (0.25 pitch exactly, slots 1.27 mm).
- Cone washers (loose, printed inside the ring): fill the cover's countersinks under the three pads. Big face on the
  bed; fitted the other way up, cone down into the cover. One spare. Cover countersink not measured: a first try.
Prints as modelled: base on the bed, skirt up.

Builds in a NEW Fusion document and exports projects/3d-printers/jobs/hb-drum-v2.stl. All sizes in mm.
"""
import adsk.core, adsk.fusion, math, os

OUT = os.path.join(os.path.expanduser("~"), "hoverboard-motor-node-out")   # where the STL is written; change as you like
NAME = "hb-drum-v2"
SCREW_CIRCLE_D = 118.0
N_ARMS = 3
HOLE_D, CSK_D = 4.5, 7.9
BASE_T = 2.0
SKIRT_RI, SKIRT_WALL, SKIRT_TOP = 39.55, 1.5, 10.5
N_SLOTS = 82
WIN_Z0, RIM_T = 3.0, 1.2
BAR_SHARE = 0.5               # bar's share of a pitch. 0.5 = slot and bar equal (v2, v2b). Sensor test (30 Nov): the sensors read a
                              # bar as dark about 0.45 to 0.7 mm narrower than it is, so 0.68 should read near 50 % dark.
RING_OUT_R = 47.0
ARM_W, PAD_R = 12.0, 6.5
WASHERS, WASHER_OD, WASHER_ID, WASHER_H, WASHER_R = 4, 7.8, 4.4, 1.3, 22.0   # 90 degree cone: top = OD - 2 H


def build(app, n_slots=N_SLOTS, name=NAME):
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

    def cyl(x, y, z0, r0, z1, r1=None):
        r1 = r0 if r1 is None else r1
        return tb.createCylinderOrCone(P(x * mm, y * mm, z0 * mm), r0 * mm, P(x * mm, y * mm, z1 * mm), r1 * mm)

    def box_radial(angle, r0, r1, width, z0, z1):
        c, s = math.cos(angle), math.sin(angle)
        rc = (r0 + r1) / 2
        obb = adsk.core.OrientedBoundingBox3D.create(P(rc * c * mm, rc * s * mm, (z0 + z1) / 2 * mm), V(c, s, 0), V(-s, c, 0),
                                                     (r1 - r0) * mm, width * mm, (z1 - z0) * mm)
        return tb.createBox(obb)

    r_in, r_out = SKIRT_RI, SKIRT_RI + SKIRT_WALL
    r_mid = (r_in + r_out) / 2
    r_bc = SCREW_CIRCLE_D / 2
    pitch = 2 * math.pi * r_mid / n_slots
    slot_w = pitch * (1.0 - BAR_SHARE)
    arm_angles = [math.radians(360.0 / N_ARMS * i) for i in range(N_ARMS)]

    body = cyl(0, 0, 0, RING_OUT_R, BASE_T)
    for a in arm_angles:
        tb.booleanOperation(body, box_radial(a, RING_OUT_R - 3, r_bc, ARM_W, 0, BASE_T), U)
        tb.booleanOperation(body, cyl(r_bc * math.cos(a), r_bc * math.sin(a), 0, PAD_R, BASE_T), U)
    tb.booleanOperation(body, cyl(0, 0, 0, r_out, SKIRT_TOP), U)
    tb.booleanOperation(body, cyl(0, 0, -1, r_in, SKIRT_TOP + 1), D)
    # windows: real openings through the wall, closed rim above
    win_top = SKIRT_TOP - RIM_T if RIM_T > 0 else SKIRT_TOP + 1
    half = math.pi / n_slots                               # start half a pitch off the first arm's centre line
    for k in range(n_slots):
        a = half + 2 * math.pi * k / n_slots
        tb.booleanOperation(body, box_radial(a, r_in - 1, r_out + 1, slot_w, WIN_Z0, win_top), D)
    csk_depth = (CSK_D - HOLE_D) / 2
    for a in arm_angles:
        x, y = r_bc * math.cos(a), r_bc * math.sin(a)
        tb.booleanOperation(body, cyl(x, y, -1, HOLE_D / 2, BASE_T + 1), D)
        tb.booleanOperation(body, cyl(x, y, BASE_T - csk_depth, HOLE_D / 2, BASE_T + 0.01, CSK_D / 2 + 0.005), D)
    b = root.bRepBodies.add(body)
    b.name = name
    assert b.isSolid
    for i in range(WASHERS):
        a = math.radians(45 + 360.0 / WASHERS * i)
        x, y = WASHER_R * math.cos(a), WASHER_R * math.sin(a)
        w = cyl(x, y, 0, WASHER_OD / 2, WASHER_H, WASHER_OD / 2 - WASHER_H)
        tb.booleanOperation(w, cyl(x, y, -1, WASHER_ID / 2, WASHER_H + 1), D)
        wb = root.bRepBodies.add(w)
        wb.name = 'cone-washer-%d' % (i + 1)
        assert wb.isSolid
    assert root.bRepBodies.count == 1 + WASHERS
    bb = b.boundingBox
    print('drum %.1f x %.1f x %.1f mm, volume %.0f mm3, %d bodies' % ((bb.maxPoint.x - bb.minPoint.x) * 10,
          (bb.maxPoint.y - bb.minPoint.y) * 10, (bb.maxPoint.z - bb.minPoint.z) * 10, b.volume * 1000, root.bRepBodies.count))
    print('skirt: inside dia %.2f, outside dia %.2f, wall %.2f, middle radius %.2f' % (2 * r_in, 2 * r_out, SKIRT_WALL, r_mid))
    print('windows: %d, pitch %.3f mm at the middle of the wall (%.4f deg), slot %.3f, bar %.3f; Z %.1f to %.1f, rim %.1f' % (
        n_slots, pitch, 360.0 / n_slots, slot_w, pitch - slot_w, WIN_Z0, SKIRT_TOP - RIM_T, RIM_T))
    frac = (29.7 * n_slots / 360.0) % 1.0
    print('holder v0 (29.7 deg): %.3f pitches apart -> %.0f deg of phase; one sensor %d edges per turn, two %d counts' % (
        29.7 * n_slots / 360.0, (frac if frac <= 0.5 else frac - 1) * 360, 2 * n_slots, 4 * n_slots))
    print('cone washers: %d, %.1f big end, %.1f small end, %.1f tall, %.1f hole' % (
        WASHERS, WASHER_OD, WASHER_OD - 2 * WASHER_H, WASHER_H, WASHER_ID))
    em = des.exportManager
    path = os.path.join(OUT, name + '.stl')
    op = em.createSTLExportOptions(root, path)
    op.meshRefinement = adsk.fusion.MeshRefinementSettings.MeshRefinementHigh
    em.execute(op)
    print('exported', path, os.path.getsize(path), 'bytes')
    app.activeViewport.fit()
    return doc
