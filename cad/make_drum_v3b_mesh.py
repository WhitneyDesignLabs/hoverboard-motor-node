"""Encoder drum v3b as a mesh, without Fusion (2026-12-17).

Same geometry and the same numbers as fusion_drum_v2.py set up for hub v3b (SKIRT_RI 41.55, RING_OUT_R 49,
BAR_SHARE 0.68, no cone washers), rebuilt with the manifold3d library so a variant can be made on a machine
that has no Fusion. The only number that differs between variants is the cover-screw circle:

  variant A  SCREW_CIRCLE_D 118.0  the first prototype's cover-screw pattern
  variant B  SCREW_CIRCLE_D 115.0  most of the other salvaged wheels we have (measured 17 Dec 2026, give or take 0.5)

Checked 17 Dec: variant A from this script against Fusion's hb-drum-v3b-r42-bar68.stl (see the numbers
printed by --check). fusion_drum_v2.py stays the source of the design; this follows it.

  python make_drum_v3b_mesh.py 115.0 hb-drum-v3b-r42-bar68-bc115.stl
  python make_drum_v3b_mesh.py 118.0 out.stl --check hb-drum-v3b-r42-bar68.stl
All sizes in mm.
"""
import math, sys
import numpy as np
from manifold3d import Manifold, OpType

N_ARMS = 3
HOLE_D, CSK_D = 4.5, 7.9
BASE_T = 2.0
SKIRT_RI, SKIRT_WALL, SKIRT_TOP = 41.55, 1.5, 10.5
N_SLOTS = 82
WIN_Z0, RIM_T = 3.0, 1.2
BAR_SHARE = 0.68
RING_OUT_R = 49.0
ARM_W, PAD_R = 12.0, 6.5
SEG_BIG, SEG_SMALL = 360, 96


def cyl(x, y, z0, r0, z1, r1=None, seg=SEG_BIG):
    r1 = r0 if r1 is None else r1
    return Manifold.cylinder(z1 - z0, r0, r1, seg).translate((x, y, z0))


def box_radial(angle, r0, r1, width, z0, z1):
    b = Manifold.cube((r1 - r0, width, z1 - z0)).translate((r0, -width / 2, z0))
    return b.rotate((0, 0, math.degrees(angle)))


def drum(screw_circle_d):
    r_in, r_out = SKIRT_RI, SKIRT_RI + SKIRT_WALL
    r_mid = (r_in + r_out) / 2
    r_bc = screw_circle_d / 2
    pitch = 2 * math.pi * r_mid / N_SLOTS
    slot_w = pitch * (1.0 - BAR_SHARE)
    arm_angles = [math.radians(360.0 / N_ARMS * i) for i in range(N_ARMS)]
    body = cyl(0, 0, 0, RING_OUT_R, BASE_T)
    for a in arm_angles:
        body += box_radial(a, RING_OUT_R - 3, r_bc, ARM_W, 0, BASE_T)
        body += cyl(r_bc * math.cos(a), r_bc * math.sin(a), 0, PAD_R, BASE_T, seg=SEG_SMALL)
    body += cyl(0, 0, 0, r_out, SKIRT_TOP)
    body -= cyl(0, 0, -1, r_in, SKIRT_TOP + 1)
    win_top = SKIRT_TOP - RIM_T
    half = math.pi / N_SLOTS
    wins = [box_radial(half + 2 * math.pi * k / N_SLOTS, r_in - 1, r_out + 1, slot_w, WIN_Z0, win_top) for k in range(N_SLOTS)]
    body -= Manifold.batch_boolean(wins, OpType.Add)
    csk_depth = (CSK_D - HOLE_D) / 2
    for a in arm_angles:
        x, y = r_bc * math.cos(a), r_bc * math.sin(a)
        body -= cyl(x, y, -1, HOLE_D / 2, BASE_T + 1, seg=SEG_SMALL)
        body -= cyl(x, y, BASE_T - csk_depth, HOLE_D / 2, BASE_T + 0.01, CSK_D / 2 + 0.005, seg=SEG_SMALL)
    return body, dict(r_bc=r_bc, pitch=pitch, slot=slot_w, bar=pitch - slot_w, r_mid=r_mid)


def write_stl(m, path):
    import trimesh
    mesh = m.to_mesh()
    t = trimesh.Trimesh(vertices=np.asarray(mesh.vert_properties)[:, :3], faces=np.asarray(mesh.tri_verts), process=True)
    assert t.is_watertight
    t.export(path)
    return t


if __name__ == '__main__':
    d = float(sys.argv[1]); out = sys.argv[2]
    m, info = drum(d)
    t = write_stl(m, out)
    e = t.bounds[1] - t.bounds[0]
    print('screw circle %.1f: %.2f x %.2f x %.2f mm, volume %.0f mm3, %d triangles, watertight %s' % (d, e[0], e[1], e[2], m.volume(), len(t.faces), t.is_watertight))
    print('ring middle radius %.2f, %d slots, pitch %.3f, bar %.3f, slot %.3f' % (info['r_mid'], N_SLOTS, info['pitch'], info['bar'], info['slot']))
    if '--check' in sys.argv:
        import trimesh
        ref = trimesh.load(sys.argv[sys.argv.index('--check') + 1])
        re_ = ref.bounds[1] - ref.bounds[0]
        print('reference: %.2f x %.2f x %.2f mm, volume %.0f mm3, watertight %s, bounds %s' % (re_[0], re_[1], re_[2], ref.volume, ref.is_watertight, np.round(ref.bounds, 2).tolist()))
        print('mine bounds', np.round(t.bounds, 2).tolist())
        rm = Manifold(__import__('manifold3d').Mesh(vert_properties=np.asarray(ref.vertices, dtype=np.float32), tri_verts=np.asarray(ref.faces, dtype=np.uint32)))
        print('ref as manifold: status', rm.status(), 'volume %.0f' % rm.volume())
        print('volume only in mine %.1f mm3, only in reference %.1f mm3' % ((m - rm).volume(), (rm - m).volume()))
