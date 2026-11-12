"""SPARK augments: the salvage the robot bolts onto itself, and the workbench it does it on.

The robot starts as a bare cream-enamel light bulb and becomes a war machine out of parts torn
off other machines. Every augment is visible on the robot. None of them matches its enamel: each
has the paint and metal of the machine it came from, and the brackets, clamps, bolts and cables
that show it was added later.

All robot-space augments are authored exactly like `robot_body`: origin = the robot's core center,
facing +X, so the game attaches them at the robot's origin with no offset. They are laid out so
that all five limbs, any one plating, the arc core and all three halos fit at the same time
(`clash_report` checks every pair, the body, the spinning tail ring and the rotor disc).

  limbs     aug_fins            two courier-drone burner pods on the fin hinges (hide robot_fin_l/r)
            aug_cutter          folded maintenance arm with a blade emitter, camera side (+Y)
            aug_rotor           gardener-drone gearbox, gantry and guard hoop on the crown
            aug_rotor_blades    its blades; origin on the spin axis (Z), see pivot_in_body
            aug_vanes           fans of glass feathers folded along both lower flanks
            aug_tether          cable drum and hard-light hook emitter under the nose
  plating   aug_plate_scrap, aug_plate_bulwark, aug_plate_mirror   (alternatives)
  core      aug_core_arc        dynamo cage over both portholes
  emitters  aug_emit_scatter, aug_emit_lance      like gun_orb: origin at the pod center, muzzle +X
  halos     aug_halo_nova, aug_halo_overdrive, aug_halo_swarm      ride above and behind the body
  hub       hub_stand, hub_arm, hub_wall          the workbench behind the menus (world space)

Where everything sits (robot space, side view: X forward, Z up):
  eye +X / handle and antenna on top / portholes +-Y / tail and spinning ring below-behind
  rotor      gantry over the handle, disc at z 0.40, radius 0.27 about (0.045, 0)
  fins       pods on the fin hinges, upper rear, |y| 0.11..0.31
  cutter     +Y only, under the porthole, y 0.11..0.26
  vanes      lower rear, |y| 0.15..0.22, fanned back and down
  tether     under the nose, |y| < 0.10
  arc core   over both portholes, radius < 0.142 about the Y axis, |y| up to 0.25
  halos      swarm (-0.26, 0.60), nova (-0.52, 0.36), overdrive (-0.63, 0.05): an arc behind the head
  plating    on the enamel only, clear of every mount above
"""
import math
import os
import random
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import bmesh  # noqa: E402
import bpy  # noqa: E402
from mathutils import Matrix, Vector  # noqa: E402
from mathutils.bvhtree import BVHTree  # noqa: E402

from kit import core, hard, preview  # noqa: E402
from kit.core import V, clamp, lerp  # noqa: E402
import build_robot as rb  # noqa: E402
from build_threats import hazard, rpoly, xpl, ypl  # noqa: E402

DARK, RUST, GREEN, BARE, BRASS = "Hull_Dark", "Hull_Rust", "Hull_Green", "Metal_Bare", "Metal_Brass"
RUBBER, GLASS, FROST = "Rubber_Black", "Glass_Dark", "Glass_Frost"
LAMP, LINE, GLOW = "Emissive_Lamp", "Emissive_Line", "Emissive_Core"
CREAM, ESHELL, HAZ = "Robot_Shell", "Enemy_Shell", "Hazard_Paint"
WHITE, STEEL, CARBON, RED, CHROME = "Paint_White", "Steel_Brushed", "Carbon", "Enamel_Red", "Chrome"
CONCRETE, CRYSTAL = "Concrete", "Crystal"
X, Y, Z = V((1, 0, 0)), V((0, 1, 0)), V((0, 0, 1))
O = V((0, 0, 0))
rad = math.radians
cos, sin, pi = math.cos, math.sin, math.pi
rev = hard.lathe_mats


# ----------------------------------------------------------------------------------------------
# helpers
# ----------------------------------------------------------------------------------------------
def r3(v):
    return [round(x, 4) for x in v]


def aim(o, d, up=Z):
    """Matrix taking local +X to d, local +Z as close to `up` as it goes, origin at o."""
    x = V(d).normalized()
    u = V(up).normalized()
    if abs(u.dot(x)) > 0.995:
        u = Y if abs(x.y) < 0.9 else X
    z = (u - x * u.dot(x)).normalized()
    return core.frame_matrix(x, z.cross(x), z, o)


def beam(b, p0, p1, w, h, mat, ch=0.003, up=Z, ext=0.0):
    """Chamfered bar from p0 to p1: w across, h along `up`."""
    p0, p1 = V(p0), V(p1)
    L = (p1 - p0).length
    return hard.cbox(b, (-ext, -w / 2, -h / 2), (L + ext, w / 2, h / 2), mat, ch, m=aim(p0, p1 - p0, up))


def cable(b, pts, r, mat=RUBBER, sides=6, per=5):
    return b.tube(core.catmull([V(p) for p in pts], per), r, mat, sides=sides)


def marks(b):
    b.bm.verts.ensure_lookup_table()
    b.bm.faces.ensure_lookup_table()
    return len(b.bm.verts), len(b.bm.faces)


def new_geom(b, mk):
    return list(b.bm.verts)[mk[0]:], list(b.bm.faces)[mk[1]:]


def mirror_y(b, mk):
    """Copy everything built since `mk` to the other side of the XZ plane."""
    vs, fs = new_geom(b, mk)
    es = list({e for f in fs for e in f.edges})
    r = bmesh.ops.duplicate(b.bm, geom=vs + es + fs)
    nv = [g for g in r["geom"] if isinstance(g, bmesh.types.BMVert)]
    nf = [g for g in r["geom"] if isinstance(g, bmesh.types.BMFace)]
    for v in nv:
        v.co.y = -v.co.y
    bmesh.ops.reverse_faces(b.bm, faces=nf)


def xform(b, mk, m):
    for v in new_geom(b, mk)[0]:
        v.co = m @ v.co


def spin_copies(b, mk, o, axis, n, phase=0.0, include_first=True):
    """Repeat everything built since `mk` n times around an axis (the original is copy 0)."""
    vs, fs = new_geom(b, mk)
    es = list({e for f in fs for e in f.edges})
    geom = vs + es + fs
    for k in range(1, n):
        r = bmesh.ops.duplicate(b.bm, geom=geom)
        nv = [g for g in r["geom"] if isinstance(g, bmesh.types.BMVert)]
        m = Matrix.Translation(V(o)) @ Matrix.Rotation(2 * pi * k / n, 4, V(axis)) @ Matrix.Translation(-V(o))
        for v in nv:
            v.co = m @ v.co
    if phase:
        m = Matrix.Translation(V(o)) @ Matrix.Rotation(phase, 4, V(axis)) @ Matrix.Translation(-V(o))
        for v in new_geom(b, mk)[0]:
            v.co = m @ v.co


def around(o, ax, ref, r, h, n, phase=0.0):
    m = hard.axis_matrix(o, ax, ref)
    out = []
    for k in range(n):
        a = phase + 2 * pi * k / n
        out.append((m @ V((r * cos(a), r * sin(a), h)), (m.to_3x3() @ V((cos(a), sin(a), 0))).normalized()))
    return out


def shell(theta, t, sgn=1):
    """Point, outward normal and tangent (around Y) on the robot's enamel at angle theta (degrees
    around Y from +X toward +Z) and profile fraction t (0 = band edge, 1 = porthole bezel)."""
    return rb.shell_pn(theta, t, sgn)


def pad(b, theta, t, sgn=1, r=0.016, mat=STEEL, h=0.006, bolt=BRASS):
    """A bolted foot on the enamel. Returns its top center and normal."""
    p, n, _ = shell(theta, t, sgn)
    hard.lathe(b, [(0, -0.012), (r, -0.012), (r, h - 0.002), (r - 0.002, h), (0, h)], p, n, mat, 12)
    if bolt:
        hard.bolt(b, p + n * h, n, r * 0.36, bolt, washer=False)
    return p + n * h, n


def weld(b, c, axis, r, mat=BARE, tr=0.003, n=10):
    """A lumpy weld bead around a joint."""
    m = hard.axis_matrix(c, axis)
    pts = [m @ V((r * cos(2 * pi * k / n), r * sin(2 * pi * k / n), 0)) for k in range(n)]
    rr = [tr * (0.8 + 0.4 * ((k * 7) % 3) / 2) for k in range(n)]
    b.tube(pts + [pts[0]], rr + [rr[0]], mat, sides=5, caps=False)


def link_outline(L, r0, r1, n=7):
    """Outline of a link plate: two round ends (radius r0 at 0, r1 at L) joined by tangents."""
    out = [(r0 * cos(rad(90 + 180 * k / n)), r0 * sin(rad(90 + 180 * k / n))) for k in range(n + 1)]
    out += [(L + r1 * cos(rad(-90 + 180 * k / n)), r1 * sin(rad(-90 + 180 * k / n))) for k in range(n + 1)]
    return out


def fin(b, sharp=42.0):
    """Weld, make every shell face outward, bake."""
    bmesh.ops.remove_doubles(b.bm, verts=b.bm.verts[:], dist=1e-5)
    bmesh.ops.recalc_face_normals(b.bm, faces=b.bm.faces[:])
    return core.finalize(b, sharp_angle=sharp)


# ----------------------------------------------------------------------------------------------
# limbs
# ----------------------------------------------------------------------------------------------
FIN_N = V((-0.95, 0.16, -0.22)).normalized()     # exhaust direction of the +Y pod
FIN_C = V((-0.285, 0.180, 0.150))                # its center


def build_fins():
    """THRUSTER FINS: two burners off a courier drone, in courier red with a white band, clamped
    onto the hinges where the robot's own fins sat."""
    b = core.Builder("aug_fins")
    mk = marks(b)
    hp, bn, _, _ = rb.fin_frame(1)
    n, pc = FIN_N, FIN_C
    o = pc - n * 0.125
    up = (Z - n * Z.dot(n)).normalized()
    side = n.cross(up)
    if side.y < 0:
        side = -side
    rev(b, [
        (BRASS, [(0, -0.024), (0.006, -0.014), (0.012, 0.016), (0.024, 0.030)]),
        (CARBON, [(0.024, 0.030), (0.031, 0.008), (0.034, 0.000)]),
        (STEEL, [(0.034, 0.000), (0.041, 0.003), (0.046, 0.016)]),
        (RED, [(0.046, 0.016), (0.052, 0.040), (0.054, 0.075), (0.054, 0.116)]),
        (WHITE, [(0.054, 0.116), (0.0558, 0.118), (0.0558, 0.142), (0.054, 0.144)]),
        (RED, [(0.054, 0.144), (0.052, 0.166), (0.046, 0.182)]),
        (BARE, [(0.046, 0.182), (0.0505, 0.185), (0.0505, 0.194), (0.044, 0.198)]),
        (GLOW, [(0.044, 0.198), (0.0452, 0.2), (0.0452, 0.206), (0.043, 0.208)]),
        (STEEL, [(0.043, 0.208), (0.040, 0.224), (0.049, 0.262), (0.047, 0.2655)]),
        (CARBON, [(0.047, 0.2655), (0.0435, 0.262), (0.035, 0.224)]),
        (GLOW, [(0.035, 0.224), (0.028, 0.213), (0, 0.209)]),
    ], o, n, 18, up)
    for p, nn in around(o, n, up, 0.0505, 0.1895, 6, pi / 6):
        hard.rivet(b, p, nn, 0.0042, BRASS, seg=6)
    # nozzle petals: eight overlapping flaps round the bell
    for k in range(8):
        a = 2 * pi * k / 8
        rdir = up * cos(a) + side * sin(a)
        tdir = n.cross(rdir)
        m = core.frame_matrix(n, tdir, rdir, o + n * 0.226 + rdir * 0.0425)
        hard.cbox(b, (0, -0.013, -0.002), (0.034, 0.013, 0.0032), STEEL, 0.0012,
                  m=m @ Matrix.Rotation(rad(-13.5), 4, "Y") @ Matrix.Rotation(rad(7), 4, "X"))
    # clamp bands with pinch lugs
    w = hp - o
    w = (w - n * w.dot(n)).normalized()          # from the pod's axis toward the hinge
    for (h, r_in, r_out) in ((0.040, 0.048, 0.0585), (0.150, 0.049, 0.0585)):
        hard.ring(b, o + n * h, n, r_in, r_out, 0.013, STEEL, seg=18, ch=0.002, ref=up)
        lug = o + n * (h + 0.0065) + side * 0.060
        hard.cbox_c(b, (0, 0, 0), (0.011, 0.016, 0.020), BARE, 0.002, m=core.frame_matrix(n, up, side, lug))
        hard.bolt(b, lug + up * 0.008, up, 0.0042, BRASS, washer=False)
    # collar over the old hinge boss, a forged arm to the front band and a strut to the rear one
    hard.lathe(b, [(0, 0.004), (0.031, 0.004), (0.034, 0.008), (0.034, 0.021), (0.029, 0.027), (0, 0.027)], hp, bn,
               STEEL, 16)
    hard.bolt(b, hp + bn * 0.027, bn, 0.009, BRASS)
    for k in range(4):
        a = 2 * pi * (k + 0.5) / 4
        m = hard.axis_matrix(hp, bn)
        hard.rivet(b, m @ V((0.034 * cos(a), 0.034 * sin(a), 0.014)), (m.to_3x3() @ V((cos(a), sin(a), 0))), 0.0036,
                   BARE, seg=6)
    a0 = o + n * 0.0465 + w * 0.060
    beam(b, hp + bn * 0.015, a0, 0.030, 0.016, BARE, 0.004, up=n, ext=0.006)
    weld(b, hp + bn * 0.015 + (a0 - hp).normalized() * 0.024, (a0 - hp).normalized(), 0.017)
    a1 = o + n * 0.1565 + w * 0.057
    b.tube([hp + bn * 0.020 + n * 0.012, a1], 0.0075, STEEL, sides=8)
    hard.sphere(b, a1, 0.0115, BARE, 10, 6)
    # the stabilizer: a swept courier fin on the outboard shoulder of each pod
    q = V((0, 0.80, 0.60))
    q = (q - n * q.dot(n)).normalized()
    zl = n.cross(q)
    fm = core.frame_matrix(n, q, zl, o - zl * 0.004)
    hard.plate(b, rpoly([(0.066, 0.046), (0.108, 0.112), (0.168, 0.136), (0.214, 0.136), (0.234, 0.118), (0.202, 0.046)],
                        [0, 0.02, 0.03, 0.012, 0.012, 0]), 0.008, RED, m=fm, ch=0.0025)
    hard.plate(b, [(0.058, 0.044), (0.101, 0.115), (0.168, 0.1405), (0.172, 0.133), (0.112, 0.108), (0.074, 0.044)],
               0.012, STEEL, m=core.frame_matrix(n, q, zl, o - zl * 0.006), ch=0.003)
    hard.plate(b, [(0.186, 0.110), (0.224, 0.110), (0.214, 0.126), (0.180, 0.126)], 0.0096, WHITE,
               m=core.frame_matrix(n, q, zl, o - zl * 0.0048), ch=0.001)
    for sg in (1, -1):
        for a in (0.10, 0.145, 0.19):
            hard.rivet(b, fm @ V((a, 0.062, 0.004 + sg * 0.004)), zl * sg, 0.0036, BARE, seg=6)
    # courier number plate on the outboard flank, an igniter box underneath, the fuel line home
    pm = core.frame_matrix(n, up, side, o + n * 0.078 + side * 0.0528)
    hard.cbox(b, (-0.020, -0.012, -0.002), (0.020, 0.012, 0.0026), WHITE, 0.001, m=pm)
    for k in range(3):
        hard.cbox(b, (-0.015 + k * 0.011, -0.007, 0.0015), (-0.009 + k * 0.011, 0.007, 0.0034), CARBON, 0.0005, m=pm)
    um = core.frame_matrix(n, side, -up, o + n * 0.090 - up * 0.050)
    hard.cbox(b, (-0.022, -0.014, -0.004), (0.022, 0.014, 0.016), CARBON, 0.003, m=um)
    for sx in (-1, 1):
        hard.bolt(b, um @ V((sx * 0.015, 0, 0.016)), -up, 0.0038, BRASS, washer=False)
    pe, ne, _ = shell(176, 0.42, 1)
    st = o + n * 0.068 - up * 0.064
    cable(b, [o + n * 0.082 - up * 0.062, st - up * 0.012 - n * 0.02, pe + ne * 0.045 + Z * -0.01, pe + ne * 0.012, pe - ne * 0.006],
          0.0052, RUBBER, sides=7)
    hard.cyl(b, pe - ne * 0.004, pe + ne * 0.012, 0.0085, BRASS, 10, ch=0.002)
    mirror_y(b, mk)
    return fin(b)


CUT_J0, CUT_J1, CUT_J2 = V((0.100, 0, -0.160)), V((-0.095, 0, -0.192)), V((0.085, 0, -0.248))


def build_cutter():
    """CUTTER ARM: a hazard-yellow maintenance arm folded in a V under the camera-side porthole,
    its welding head swapped for a two-tined blade emitter."""
    b = core.Builder("aug_cutter")
    J0, J1, J2 = CUT_J0, CUT_J1, CUT_J2
    # wedge plate bolted to the enamel and the shoulder turret growing out of it
    p, nn, tu = shell(304, 0.74, 1)
    m = hard.axis_matrix(p, nn, tu)
    hard.cbox(b, (-0.046, -0.036, -0.008), (0.046, 0.036, 0.006), STEEL, 0.004, m=m)
    for sx in (-1, 1):
        for sy in (-1, 1):
            hard.bolt(b, m @ V((sx * 0.036, sy * 0.026, 0.006)), nn, 0.0055, BRASS)
    rev(b, [(DARK, [(0, 0.124), (0.039, 0.124), (0.039, 0.160), (0.035, 0.165)]),
            (HAZ, [(0.035, 0.165), (0.035, 0.176)]),
            (DARK, [(0.035, 0.176), (0.035, 0.186), (0.031, 0.189), (0, 0.189)])], J0, Y, 20, X)
    for q, nq in around(J0, Y, X, 0.039, 0.150, 6):
        hard.rivet(b, q, nq, 0.004, BARE, seg=6)

    def link(a, c, y0, t, r0, r1, holes):
        d = (c - a)
        L = d.length
        d.normalize()
        lm = core.frame_matrix(d, Y.cross(d), Y, V((a.x, y0, a.z)))
        hard.plate(b, link_outline(L, r0, r1), t, HAZ, m=lm, ch=0.004, holes=holes(L))
        return lm, L

    # upper arm (inner plane), forearm (outer plane)
    lm, L = link(J0, J1, 0.190, 0.026, 0.026, 0.021,
                 lambda L: [hard.rrect(0.042, -0.0075, 0.090, 0.0075, 0.0065, 3), hard.rrect(0.104, -0.006, 0.150, 0.006, 0.0055, 3)])
    hard.cbox(b, (0.158, -0.0225, -0.0012), (0.170, 0.0225, 0.0272), CARBON, 0.001, m=lm)
    for (u, v) in ((0.030, 0.016), (0.030, -0.016), (0.097, 0.0135), (0.097, -0.0135)):
        hard.rivet(b, lm @ V((u, v, 0.026)), Y, 0.0034, BARE, seg=6)
    fm_, Lf = link(J1, J2, 0.224, 0.025, 0.021, 0.018,
                   lambda L: [hard.circle(0.0085, 10, 0.050, 0), hard.circle(0.0075, 10, 0.085, 0), hard.circle(0.0065, 10, 0.118, 0)])
    for u in (0.136, 0.148):
        hw = lerp(0.021, 0.018, u / Lf) + 0.0012
        hard.cbox(b, (u, -hw, -0.0012), (u + 0.007, hw, 0.0262), CARBON, 0.001, m=fm_)
    # stencilled stock number on the forearm
    for k in range(4):
        hard.cbox(b, (0.020 + k * 0.006, 0.010, 0.0235), (0.0235 + k * 0.006, 0.0165, 0.0262), WHITE, 0.0004, m=fm_)
    # joints: shoulder cap, elbow spacer and cap, wrist cap
    rev(b, [(DARK, [(0, 0.214), (0.021, 0.214), (0.021, 0.224), (0.018, 0.2265)]),
            (BRASS, [(0.018, 0.2265), (0.010, 0.2265), (0.010, 0.230), (0.007, 0.232), (0, 0.232)])], J0, Y, 16, X)
    hard.bolt_circle(b, J0 + Y * 0.224, Y, 0.0155, 6, 0.0026, BARE, kind="rivet")
    hard.cyl(b, J1 + Y * 0.212, J1 + Y * 0.228, 0.017, DARK, 14)
    rev(b, [(DARK, [(0, 0.247), (0.022, 0.247), (0.022, 0.256), (0.019, 0.2585)]),
            (BRASS, [(0.019, 0.2585), (0.011, 0.2585), (0.011, 0.262), (0.008, 0.264), (0, 0.264)])], J1, Y, 16, X)
    hard.bolt_circle(b, J1 + Y * 0.256, Y, 0.0165, 6, 0.0026, BARE, kind="rivet")
    hard.cyl(b, J1 + Y * 0.184, J1 + Y * 0.192, 0.016, DARK, 14, ch=0.002)
    rev(b, [(DARK, [(0, 0.247), (0.0175, 0.247), (0.0175, 0.2545), (0.015, 0.257)]),
            (BRASS, [(0.015, 0.257), (0.008, 0.257), (0.008, 0.2605), (0, 0.2615)])], J2, Y, 14, X)
    # hydraulic ram in the V between the two links
    ya = 0.203
    A, B = V((0.086, ya, -0.203)), V((-0.058, ya, -0.2265))
    hard.cyl(b, A, A.lerp(B, 0.62), 0.0105, DARK, 12, ch=0.002)
    hard.ring(b, A.lerp(B, 0.60), (B - A).normalized(), 0.008, 0.0125, 0.007, BRASS, seg=12, ch=0.0015)
    hard.cyl(b, A.lerp(B, 0.6), B, 0.0052, STEEL, 10)
    for q in (A, B):
        hard.cyl(b, q - Y * 0.012, q + Y * 0.012, 0.0085, BARE, 10, ch=0.002)
    beam(b, A + V((0.004, 0, 0.004)), V((0.100, ya, -0.185)), 0.016, 0.014, DARK, 0.003, up=Y)
    beam(b, B, V((-0.062, ya, -0.200)), 0.014, 0.012, HAZ, 0.003, up=Y)
    # the head: a carbon housing, two brass tines and the blade edge between them
    hd = V((0.9995, 0, 0.030)).normalized()
    hm = core.frame_matrix(hd, Y.cross(hd), Y, V((J2.x, 0, J2.z)))

    def hplate(pts, y0, t, mat, ch):
        hard.plate(b, pts, t, mat, m=hm @ Matrix.Translation((0, 0, y0)), ch=ch)

    # hm: local x = forward, local y = Y x hd (points down), local z = +Y
    hplate(rpoly([(-0.004, -0.021), (0.058, -0.021), (0.080, -0.011), (0.080, 0.011), (0.058, 0.021), (-0.004, 0.021)],
                 [0.008, 0.006, 0.004, 0.004, 0.006, 0.008]), 0.2185, 0.036, CARBON, 0.004)
    hplate([(0.060, -0.0235), (0.068, -0.0235), (0.068, 0.0235), (0.060, 0.0235)], 0.2165, 0.040, STEEL, 0.002)
    for sg in (1, -1):
        hplate([(0.072, sg * 0.0085), (0.136, sg * 0.0150), (0.142, sg * 0.0120), (0.142, sg * 0.0078), (0.090, sg * 0.0034),
                (0.072, sg * 0.0034)], 0.2295, 0.014, BRASS, 0.002)
        hard.rivet(b, hm @ V((0.084, sg * 0.0062, 0.2435)), Y, 0.0026, BARE, seg=6)
    hplate([(0.076, -0.0024), (0.130, -0.0024), (0.140, 0.0), (0.130, 0.0024), (0.076, 0.0024)], 0.2325, 0.008, GLOW, 0.001)
    lens = hm @ V((0.030, 0.0, 0.2545))
    rev(b, [(BRASS, [(0.0115, -0.004), (0.0115, 0.0025), (0.0085, 0.004)]),
            (GLOW, [(0.0085, 0.004), (0.005, 0.0062), (0, 0.007)])], lens, Y, 14, X)
    # hose from the turret, hanging in a loop under the forearm, into the back of the head
    cable(b, [(0.086, 0.150, -0.193), (0.066, 0.176, -0.232), (0.024, 0.206, -0.272), (-0.006, 0.226, -0.289),
              (0.030, 0.236, -0.288), (0.074, 0.2365, -0.274), (0.086, 0.2365, -0.262)], 0.0052, RUBBER, sides=7)
    hard.cyl(b, V((0.088, 0.146, -0.189)), V((0.080, 0.158, -0.202)), 0.0085, BRASS, 10, ch=0.002)
    hard.cyl(b, V((0.0835, 0.2365, -0.277)), V((0.0865, 0.2365, -0.262)), 0.0078, BRASS, 10, ch=0.002)
    return fin(b)


ROTOR_P = V((0.045, 0, 0.398))     # blade pivot in body space
ROTOR_R = 0.262                    # guard hoop radius


def build_rotor():
    """LIFT ROTOR: a gardener drone's gearbox on a four-legged gantry that straddles the carry
    handle, with a guard hoop around the blade tips."""
    b = core.Builder("aug_rotor")
    ax = V((ROTOR_P.x, 0, 0))
    rev(b, [(STEEL, [(0, 0.284), (0.050, 0.284), (0.054, 0.288), (0.054, 0.297), (0.050, 0.301)]),
            (GREEN, [(0.050, 0.301), (0.050, 0.332), (0.046, 0.341), (0.038, 0.349), (0.030, 0.352)]),
            (BRASS, [(0.030, 0.352), (0.025, 0.354), (0.025, 0.363), (0.021, 0.366), (0.0125, 0.366)]),
            (STEEL, [(0.0125, 0.366), (0.0125, 0.379), (0, 0.379)])], ax, Z, 24, X)
    for q, nq in around(ax, Z, X, 0.050, 0.3165, 8, pi / 8):
        hard.rivet(b, q, nq, 0.004, BRASS, seg=6)
    for q, nq in around(ax, Z, X, 0.045, 0.297, 6, pi / 6):
        hard.bolt(b, V((q.x, q.y, 0.301)) + nq * 0.004, Z, 0.0034, BARE, washer=False)
    # faded white inspection band on the gearbox
    hard.ring(b, ax + Z * 0.322, Z, 0.046, 0.0512, 0.006, WHITE, seg=24, ch=0.001, ref=X)
    # the motor, slung off the back with cooling fins and a brass end cap
    m0 = V((0.004, 0, 0.324))
    rev(b, [(CARBON, [(0, 0.0), (0.0215, 0.0), (0.0215, 0.056)]),
            (BRASS, [(0.0215, 0.056), (0.019, 0.060), (0.010, 0.060), (0.010, 0.064), (0, 0.065)])], m0, -X, 16, Y)
    for k in range(4):
        hard.ring(b, m0 - X * (0.012 + k * 0.011), -X, 0.019, 0.0265, 0.0045, STEEL, seg=16, ch=0.001, ref=Y)
    # gantry: four tube legs on bolted feet
    feet = []
    for th, ax_x in ((61.0, 0.081), (86.5, 0.009)):
        for sg in (1, -1):
            top, nn = pad(b, th, 0.257, sg, 0.0165, STEEL, 0.006)
            at = V((ax_x, sg * 0.030, 0.2885))
            knee = top + nn * 0.045 + V((0, -sg * 0.006, 0.01))
            b.tube(core.catmull([top - nn * 0.004, top + nn * 0.02, knee, at.lerp(knee, 0.3), at], 4), 0.0068, STEEL, sides=8)
            hard.cyl(b, top - nn * 0.002, top + nn * 0.013, 0.0098, BARE, 10, ch=0.002)
            weld(b, at - Z * 0.002, Z, 0.0085, BARE, 0.0026, 8)
            feet.append(top)
    for sg in (1, -1):       # tie bars between the front and rear legs
        f0, f0n, _ = shell(61.0, 0.257, sg)
        f1, f1n, _ = shell(86.5, 0.257, sg)
        b.tube([f0 + f0n * 0.034, f1 + f1n * 0.034], 0.0046, BRASS, sides=6)
    # guard hoop on four arms that pass under the blade tips
    c = V((ROTOR_P.x, 0, ROTOR_P.z))
    n_ = 48
    hoop = [c + V((ROTOR_R * cos(2 * pi * k / n_), ROTOR_R * sin(2 * pi * k / n_), 0)) for k in range(n_)]
    b.tube(hoop + [hoop[0]], 0.0062, STEEL, sides=6, caps=False)
    for k in range(4):
        a = pi / 4 + k * pi / 2
        d = V((cos(a), sin(a), 0))
        b.tube(core.catmull([ax + d * 0.046 + Z * 0.328, ax + d * 0.13 + Z * 0.342, ax + d * 0.232 + Z * 0.358,
                             ax + d * (ROTOR_R - 0.004) + Z * 0.378, c + d * ROTOR_R], 4), 0.0056, STEEL, sides=6)
        hard.cbox_c(b, (0, 0, 0), (0.020, 0.026, 0.020), BARE, 0.004, m=aim(c + d * ROTOR_R, d))
        hard.bolt(b, c + d * (ROTOR_R + 0.010), d, 0.0042, BRASS, washer=False)
        hard.cyl(b, ax + d * 0.044 + Z * 0.328, ax + d * 0.060 + Z * 0.3305, 0.0085, BARE, 8, ch=0.002)
        # hazard sleeves on the hoop, midway between the arms
        a2 = a + pi / 4
        hard.arc_solid(b, [(ROTOR_R - 0.0085, -0.0085), (ROTOR_R + 0.0085, -0.0085), (ROTOR_R + 0.0085, 0.0085),
                           (ROTOR_R - 0.0085, 0.0085)], c, Z, a2 - rad(11), a2 + rad(11), HAZ, seg=6, ref=X)
    # the power lead: out of the motor, down the back leg, plugged into the filler cap
    pc_, nc, _ = shell(96.0, 0.50, 1)
    cable(b, [m0 + V((-0.050, 0.019, -0.004)), m0 + V((-0.070, 0.050, -0.040)), pc_ + nc * 0.070 + V((-0.02, 0, 0)),
              pc_ + nc * 0.040, pc_ + nc * 0.016], 0.0046, RUBBER, sides=7)
    hard.cyl(b, pc_ + nc * 0.014, pc_ + nc * 0.030, 0.0105, RED, 10, ch=0.002)
    hard.cyl(b, m0 + V((-0.046, 0.016, -0.003)), m0 + V((-0.052, 0.0235, -0.006)), 0.008, BRASS, 8, ch=0.0015)
    return fin(b)


def build_rotor_blades():
    """The rotor's hub and three carbon blades. Origin on the spin axis at blade level."""
    b = core.Builder("aug_rotor_blades")
    rev(b, [(STEEL, [(0, -0.017), (0.019, -0.017), (0.023, -0.013), (0.023, 0.006)]),
            (BRASS, [(0.023, 0.006), (0.018, 0.012), (0.0125, 0.024), (0.006, 0.031), (0, 0.033)])], O, Z, 18, X)
    mk = marks(b)
    pm = Matrix.Rotation(rad(11), 4, "X")
    hard.cbox(b, (0.016, -0.0105, -0.0065), (0.064, 0.0105, 0.0065), BARE, 0.003)
    for u in (0.036, 0.054):
        hard.bolt(b, V((u, 0, 0.0065)), Z, 0.0042, BRASS, washer=False)
    hard.plate(b, rpoly([(0.050, -0.011), (0.090, -0.024), (0.208, -0.027), (0.208, 0.020), (0.090, 0.018), (0.050, 0.010)],
                        [0.004, 0.02, 0, 0, 0.02, 0.004]), 0.005, CARBON, m=pm, ch=0.002, z0=-0.0025)
    hard.plate(b, rpoly([(0.208, -0.027), (0.236, -0.021), (0.246, -0.004), (0.240, 0.012), (0.208, 0.020)],
                        [0, 0.012, 0.012, 0.012, 0]), 0.005, WHITE, m=pm, ch=0.002, z0=-0.0025)
    hard.cbox(b, (0.218, -0.0262, -0.0031), (0.226, 0.0172, 0.0031), RED, 0.0005, m=pm)
    hard.cbox(b, (0.072, -0.0195, -0.004), (0.200, -0.0135, 0.004), STEEL, 0.0012, m=pm)   # leading-edge strip
    spin_copies(b, mk, O, Z, 3, phase=rad(20))
    return fin(b)


VANE_ANG = (196.0, 208.0, 220.0, 232.0, 244.0)
VANE_LEN = (0.335, 0.340, 0.320, 0.290, 0.250)


def build_vanes():
    """GLIDE VANES: five glass feathers on a brass pivot on each lower flank, folded back and down
    like a bird's wing, the longest on top."""
    b = core.Builder("aug_vanes")
    mk = marks(b)
    p, nn, _ = shell(207.0, 0.86, 1)
    H = V((p.x, 0, p.z))
    y0 = p.y + 0.018
    sp = 0.009
    top = y0 + sp * 4 + 0.006
    hard.lathe(b, [(0, -0.014), (0.031, -0.014), (0.031, 0.003), (0.027, 0.007), (0, 0.007)], p, nn, STEEL, 14)
    for q, nq in around(p, nn, X, 0.0235, 0.007, 4, pi / 4):
        hard.rivet(b, q, nn, 0.0036, BRASS, seg=6)
    rev(b, [(BRASS, [(0, p.y - 0.012), (0.0185, p.y - 0.012), (0.0185, top), (0.016, top + 0.003), (0.009, top + 0.003)]),
            (STEEL, [(0.009, top + 0.003), (0.009, top + 0.007), (0.006, top + 0.009), (0, top + 0.009)])], H, Y, 14, X)
    hard.ring(b, H + Y * (y0 - 0.008), Y, 0.015, 0.0225, 0.004, STEEL, seg=14, ch=0.001, ref=X)
    sig = rad(5.0)
    for k, (ang, L) in enumerate(zip(reversed(VANE_ANG), reversed(VANE_LEN))):      # shortest innermost
        a = rad(ang)
        d = V((cos(a) * cos(sig), sin(sig), sin(a) * cos(sig)))
        zl = (Y - d * Y.dot(d)).normalized()
        m = core.frame_matrix(d, zl.cross(d), zl, H + Y * (y0 + k * sp))
        w = 0.058 - 0.002 * (4 - k)
        out = rpoly([(0.0, -0.009), (0.040, -0.50 * w), (0.55 * L, -0.50 * w), (0.86 * L, -0.30 * w), (L, 0.0),
                     (0.84 * L, 0.36 * w), (0.50 * L, 0.50 * w), (0.040, 0.40 * w), (0.0, 0.009)],
                    [0, 0.02, 0.06, 0.04, 0.005, 0.04, 0.06, 0.02, 0])
        hard.plate(b, out, 0.004, FROST, m=m, ch=0.0015, z0=-0.002)
        for sg in (1, -1):
            hard.cbox(b, (0.010, -0.0034, sg * 0.0031 - 0.0016), (0.93 * L, 0.0034, sg * 0.0031 + 0.0016), BRASS, 0.0009, m=m)
        for u in (0.30, 0.52):
            for sv in (1, -1):
                bm_ = m @ Matrix.Translation((u * L, 0, 0)) @ Matrix.Rotation(rad(sv * 32), 4, "Z")
                hard.cbox(b, (0.0, -0.0013, 0.0016), (0.72 * w, 0.0013, 0.0038), BRASS, 0.0006, m=bm_)
        hard.cbox(b, (0.019, -0.012, -0.0040), (0.046, 0.012, 0.0040), BRASS, 0.002, m=m)
        hard.rivet(b, m @ V((0.033, 0, 0.004)), zl, 0.0032, STEEL, seg=6)
    mirror_y(b, mk)
    return fin(b)


TETHER_D = V((0.165, 0, -0.252))        # drum center
TETHER_E = V((0.9781, 0, -0.2079))      # hook emitter direction (12 degrees down)
TETHER_E0 = V((0.224, 0, -0.2575))


def build_tether():
    """TETHER SPOOL: a cable drum in a yoke bolted under the chin, a crank on the camera side, and
    a three-clawed hard-light hook emitter out in front."""
    b = core.Builder("aug_tether")
    D = TETHER_D
    # drum: brass core, dark windings with two turns of live line, steel flanges with lightening holes
    wind = []
    h, k = -0.043, 0
    while h < 0.0425:
        mat = LINE if k in (6, 12) else RUBBER
        wind.append((mat, [(0.0465, h), (0.0505, h + 0.00225), (0.0465, h + 0.0045)]))
        h += 0.0045
        k += 1
    rev(b, wind, D, Y, 18, X)
    hard.cyl(b, D - Y * 0.068, D + Y * 0.068, 0.0125, STEEL, 12, ch=0.002)
    mk = marks(b)
    holes = [hard.circle(0.0125, 8, 0.043 * cos(2 * pi * i / 6), 0.043 * sin(2 * pi * i / 6)) for i in range(6)]
    hard.plate(b, hard.circle(0.070, 28), 0.006, STEEL, m=Matrix.Translation(D) @ ypl(0.048, 0.006), ch=0.002, holes=holes)
    hard.ring(b, D + Y * 0.0455, Y, 0.064, 0.0725, 0.011, DARK, seg=28, ch=0.002, ref=X)
    rev(b, [(BRASS, [(0.024, 0.050), (0.024, 0.0555), (0.020, 0.058), (0.016, 0.058)])], D, Y, 14, X)
    # yoke arm up to the chin, bolted on with a strap plate
    pt, nt, tt = shell(317.0, 0.07, 1)
    tm = hard.axis_matrix(pt, nt, tt)
    hard.cbox(b, (-0.030, -0.011, -0.010), (0.030, 0.012, 0.005), STEEL, 0.003, m=tm)
    for sx in (-1, 1):
        hard.bolt(b, tm @ V((sx * 0.020, 0.001, 0.005)), nt, 0.0048, BRASS)
    top = V((pt.x * 0.985, 0, pt.z * 0.985))
    arm = rpoly([(D.x - 0.020, D.z - 0.012), (D.x + 0.020, D.z - 0.012), (D.x + 0.024, D.z + 0.016), (top.x + 0.026, top.z + 0.004),
                 (top.x + 0.012, top.z + 0.022), (top.x - 0.030, top.z - 0.004), (D.x - 0.024, D.z + 0.016)],
                [0.012, 0.012, 0.01, 0.006, 0.006, 0.006, 0.01])
    hard.plate(b, arm, 0.007, DARK, m=ypl(0.0605, 0.007), ch=0.002,
               holes=[hard.circle(0.0085, 8, lerp(D.x, top.x, 0.52), lerp(D.z, top.z, 0.52))])
    rev(b, [(STEEL, [(0.017, 0.064), (0.017, 0.068), (0.013, 0.071), (0.0, 0.071)])], D, Y, 12, X)
    for (fx, fz) in ((0.30, 0.30), (0.74, 0.74)):
        hard.rivet(b, V((lerp(D.x, top.x, fx) + 0.014, 0.064, lerp(D.z, top.z, fz))), Y, 0.0036, BARE, seg=6)
    # fairlead rail from the axle out to the emitter
    e0 = TETHER_E0
    b.tube(core.catmull([D + V((0.012, 0.0655, -0.006)), V((0.205, 0.058, -0.268)), V((0.232, 0.036, -0.268)),
                         e0 + V((0.014, 0.022, -0.003))], 5), 0.0052, STEEL, sides=7)
    mirror_y(b, mk)
    # crank on the camera side
    ca = rad(-52)
    cdir = V((cos(ca), 0, sin(ca)))
    beam(b, D + Y * 0.076 - cdir * 0.012, D + Y * 0.076 + cdir * 0.050, 0.008, 0.014, STEEL, 0.003, up=Y.cross(cdir))
    hard.cyl(b, D + Y * 0.070, D + Y * 0.0815, 0.010, BRASS, 10, ch=0.002)
    rev(b, [(RED, [(0, 0.079), (0.0075, 0.079), (0.0095, 0.084), (0.0095, 0.100), (0.007, 0.104), (0, 0.104)])],
        D + cdir * 0.047, Y, 12, X)
    # hook emitter: carbon body, brass collar, steel throat, a point of light; three claws
    e = TETHER_E
    rev(b, [(CARBON, [(0, 0.0), (0.019, 0.0), (0.024, 0.005), (0.024, 0.030)]),
            (BRASS, [(0.024, 0.030), (0.0275, 0.033), (0.0275, 0.043), (0.022, 0.047)]),
            (STEEL, [(0.022, 0.047), (0.016, 0.062), (0.016, 0.067), (0.0115, 0.067)]),
            (GLOW, [(0.0115, 0.067), (0.008, 0.075), (0, 0.079)])], e0, e, 16, Y)
    for hh in (0.011, 0.019):
        hard.ring(b, e0 + e * hh, e, 0.022, 0.0262, 0.004, STEEL, seg=16, ch=0.001, ref=Y)
    em = hard.axis_matrix(e0, e, Y)
    for k in range(3):
        a = rad(90 + 120 * k)
        pts = [em @ V((r * cos(a), r * sin(a), hh)) for r, hh in
               ((0.024, 0.036), (0.038, 0.050), (0.044, 0.072), (0.038, 0.092), (0.024, 0.104))]
        b.tube(core.catmull(pts, 4), [lerp(0.0058, 0.0016, i / 16) for i in range(17)], BRASS, sides=7)
        hard.sphere(b, pts[0], 0.0078, STEEL, 8, 5)
    # the live line: off the top of the drum, through the back of the emitter
    b.tube(core.catmull([D + V((0.010, 0, 0.0495)), D + V((0.036, 0, 0.034)), e0 + V((-0.010, 0, 0.012)), e0 + e * 0.004], 4),
           0.0028, LINE, sides=6)
    return fin(b)


# ----------------------------------------------------------------------------------------------
# reference robot, clash check, previews
# ----------------------------------------------------------------------------------------------
def build_reference():
    """The robot's own parts, in body space, for previews and the clash check. Never shipped."""
    out = {}
    for name, fn in (("ref_body", rb.add_body), ("ref_core", rb.add_core), ("ref_ring", rb.add_ring),
                     ("ref_fin_l", lambda b: rb.add_fin(b, 1)), ("ref_fin_r", lambda b: rb.add_fin(b, -1))):
        b = core.Builder(name)
        fn(b)
        out[name] = core.finalize(b, sharp_angle=42.0, weld=1e-5)
    return out


def _bvh(obj):
    me = obj.data
    m = obj.matrix_world
    return BVHTree.FromPolygons([m @ v.co for v in me.vertices], [tuple(p.vertices) for p in me.polygons])


def clash_report(objs, ref, groups):
    """Every pair that has to coexist must not touch; nothing may sink deep into the body, enter
    the swept ring of the spinning tail halo or (except the hub) the rotor's blade disc."""
    bpy.context.view_layer.update()
    trees = {n: _bvh(o) for n, o in objs.items()}
    body = _bvh(ref["ref_body"])
    problems = []
    names = sorted(objs)
    for i, a in enumerate(names):
        for c in names[i + 1:]:
            if groups.get(a) and groups.get(a) == groups.get(c):
                continue                                  # alternatives share space
            if {a, c} == {"aug_rotor", "aug_rotor_blades"}:
                pass
            n = len(trees[a].overlap(trees[c]))
            if n:
                problems.append("%s x %s: %d intersecting triangle pairs" % (a, c, n))
    ring_o, ring_ax = rb.TAIL * rb.RING_U, rb.HEAD
    rp = ROTOR_P
    for n_, o in objs.items():
        deep, worst, ring_hits, disc_hits = 0, 0.0, 0, 0
        for v in o.data.vertices:
            co = o.matrix_world @ v.co
            hit = body.find_nearest(co, 0.08)
            if hit[0] is not None and (co - hit[0]).dot(hit[1]) < 0 and hit[3] > 0.022:
                deep += 1
                worst = max(worst, hit[3])
            g = Vector((co.x, -co.y, co.z)) if core.MIRROR_Y else co     # back to game space
            d = g - ring_o
            hgt = d.dot(ring_ax)
            rr = (d - ring_ax * hgt).length
            if abs(hgt) < 0.024 and 0.104 < rr < 0.152:
                ring_hits += 1
            if n_ not in ("aug_rotor_blades",) and abs(g.z - rp.z) < 0.022 and \
                    0.03 < math.hypot(g.x - rp.x, g.y - rp.y) < 0.252:
                disc_hits += 1
        if deep:
            problems.append("%s: %d vertices more than 22 mm inside the body (worst %.0f mm)" % (n_, deep, worst * 1000))
        if ring_hits:
            problems.append("%s: %d vertices in the tail ring's sweep" % (n_, ring_hits))
        if disc_hits:
            problems.append("%s: %d vertices in the rotor disc" % (n_, disc_hits))
        nb = len(trees[n_].overlap(body))
        print("[clash] %-20s touches the body in %d triangle pairs" % (n_, nb))
    for p in problems:
        print("[clash] PROBLEM", p)
    print("[clash] %d problems over %d parts" % (len(problems), len(objs)))
    return problems


def snap(args, name, show, frame=None, az=52.0, el=14.0, lens=70.0, margin=0.86, sun=3.6):
    """One daylight render of `show`, framed on `frame` (default: everything shown)."""
    if args.no_preview:
        return
    sc = preview._scene(args)
    keep = {o.name for o in show}
    for o in sc.objects:
        o.hide_render = o.name not in keep
    preview._clear_helpers()
    preview._world(True)
    sc.view_settings.exposure = 0.0
    s = preview._light("PvSun", "SUN", (0, 0, 10), (1.0, 0.95, 0.88), sun)
    a, e = rad(az + 50), rad(40)
    dv = Vector((cos(e) * cos(a), -cos(e) * sin(a), sin(e)))
    s.rotation_euler = (-dv).to_track_quat("-Z", "Y").to_euler()
    f = preview._light("PvFill", "SUN", (0, 0, 10), (0.75, 0.85, 1.0), sun * 0.22)
    a, e = rad(az - 70), rad(-10)
    dv = Vector((cos(e) * cos(a), -cos(e) * sin(a), sin(e)))
    f.rotation_euler = (-dv).to_track_quat("-Z", "Y").to_euler()
    preview._camera(list(frame or show), az, el, lens, margin)
    preview._render(os.path.join(args.out, "previews", name + ".jpg"))
    preview._clear_helpers()
    for o in sc.objects:
        o.hide_render = False


# ----------------------------------------------------------------------------------------------
LIMBS = ("aug_fins", "aug_cutter", "aug_rotor", "aug_rotor_blades", "aug_vanes", "aug_tether")
PLATES = ("aug_plate_scrap", "aug_plate_bulwark", "aug_plate_mirror")
HALOS = ("aug_halo_nova", "aug_halo_overdrive", "aug_halo_swarm")
EMITTERS = ("aug_emit_scatter", "aug_emit_lance")
HUB = ("hub_stand", "hub_arm", "hub_wall")
ROBOT_SPACE = LIMBS + PLATES + ("aug_core_arc",) + HALOS
ORIGIN_BODY = "the robot's core center, facing +X (robot space, same as robot_body): attach at the robot's origin, no offset"


def specs():
    """name -> (builder, category, origin, notes, extra manifest keys)."""
    s = {}
    s["aug_fins"] = (build_fins, "augment", ORIGIN_BODY,
                     "THRUSTER FINS. Two courier-drone burner pods (Enamel_Red with a Paint_White band, brass intake "
                     "spike, steel petal nozzle) clamped onto the fin hinges, each with a swept stabilizer fin; fuel "
                     "lines run into the rear louvres. Hide robot_fin_l and robot_fin_r while this is on. "
                     "Emissive_Core: a heat ring ahead of each nozzle and the throat inside it; `nozzles` are the "
                     "exhaust exits, `exhaust_dirs` the way the flame goes.",
                     dict(hides=["robot_fin_l", "robot_fin_r"],
                          nozzles=[r3(FIN_C + FIN_N * 0.14), r3(V((FIN_C.x, -FIN_C.y, FIN_C.z)) + V((FIN_N.x, -FIN_N.y, FIN_N.z)) * 0.14)],
                          exhaust_dirs=[r3(FIN_N), r3(V((FIN_N.x, -FIN_N.y, FIN_N.z)))]))
    tip = V((CUT_J2.x + 0.142, 0.2365, CUT_J2.z + 0.004))
    s["aug_cutter"] = (build_cutter, "augment", ORIGIN_BODY,
                       "CUTTER ARM. A Hazard_Paint maintenance arm folded in a V under the camera-side (+Y) porthole: "
                       "shoulder turret on a bolted wedge plate, slotted upper arm, drilled forearm, hydraulic ram, a "
                       "hose hanging in a loop, and a carbon head with two brass tines around the blade edge "
                       "(Emissive_Core, with a status lens on the head). One static mesh, +Y side only; `blade_tip` is "
                       "where the edge ends.",
                       dict(blade_tip=r3(tip), side="+Y"))
    s["aug_rotor"] = (build_rotor, "augment", ORIGIN_BODY,
                      "LIFT ROTOR, static part. A gardener drone's Hull_Green gearbox with a carbon motor on a four-"
                      "legged steel gantry that straddles the carry handle, and a guard hoop (radius 0.262 m, hazard "
                      "sleeves) on four arms that pass under the blade tips. The power lead plugs into the filler cap. "
                      "Attach aug_rotor_blades at attach.blades.",
                      dict(attach={"blades": r3(ROTOR_P)}, guard_radius=ROTOR_R))
    s["aug_rotor_blades"] = (build_rotor_blades, "augment",
                             "on the spin axis (Z) at blade level; place it at pivot_in_body in robot space",
                             "LIFT ROTOR, spinning part: brass spinner, three carbon blades with steel leading edges and "
                             "white tips with a red band, 0.246 m radius. Spin about Z.",
                             dict(attach_to="aug_rotor", pivot_in_body=r3(ROTOR_P), spin_axis=[0, 0, 1], radius=0.246))
    s["aug_vanes"] = (build_vanes, "augment", ORIGIN_BODY,
                      "GLIDE VANES. On each lower flank a brass pivot on a riveted steel foot carries five Glass_Frost "
                      "feathers with brass spines and barbs, folded back and down in a fan (196..244 degrees around Y), "
                      "the longest outermost. Static; `pivots` are the two fan pivots and `fan_axis` their axes if "
                      "you want to swing the whole mesh half open.",
                      dict(pivots=[r3(V((shell(207.0, 0.86, 1)[0].x, sg * (shell(207.0, 0.86, 1)[0].y + 0.03), shell(207.0, 0.86, 1)[0].z)))
                                   for sg in (1, -1)], fan_axis=[0, 1, 0]))
    s["aug_tether"] = (build_tether, "augment", ORIGIN_BODY,
                       "TETHER SPOOL. A cable drum (dark windings with two live turns in Emissive_Line, drilled steel "
                       "flanges) in a yoke bolted under the chin, a crank with a red knob on the camera side, fairlead "
                       "rails to a three-clawed brass hook emitter with an Emissive_Core point. `hook` is where the "
                       "line leaves, `hook_dir` its direction.",
                       dict(hook=r3(TETHER_E0 + TETHER_E * 0.079), hook_dir=r3(TETHER_E)))
    return s


def main():
    args = core.parse_args()
    core.reset_scene()
    fast = bool(os.environ.get("SPARK_FAST"))
    S = specs()
    objs = {}
    for name, (fn, cat, origin, notes, extra) in S.items():
        if not core.wanted(args, name):
            continue
        o = fn()
        objs[name] = o
        core.ship(o, args, cat, origin, notes, **extra)
    if "aug_rotor_blades" in objs:
        objs["aug_rotor_blades"].location = core.scene_pos(ROTOR_P)
    rs = {n: o for n, o in objs.items() if n in ROBOT_SPACE}
    if not rs:
        return
    ref = build_reference()
    groups = {n: "plating" for n in PLATES}
    clash_report(rs, ref, groups)
    if args.no_preview:
        return
    # previews only: frosted glass lets light through
    fm = bpy.data.materials.get(FROST)
    if fm:
        bs = fm.node_tree.nodes.get("Principled BSDF")
        for key in ("Transmission Weight", "Transmission"):
            if key in bs.inputs:
                bs.inputs[key].default_value = 0.55
                break
    base = [ref["ref_body"], ref["ref_core"], ref["ref_ring"]]
    fins = [ref["ref_fin_l"], ref["ref_fin_r"]]
    for name, o in rs.items():
        if name == "aug_rotor_blades":
            continue
        show = base + [o] + ([] if name == "aug_fins" else fins)
        if name == "aug_rotor" and "aug_rotor_blades" in rs:
            show.append(rs["aug_rotor_blades"])
        snap(args, name, show, az=58, el=12)
        if not fast:
            snap(args, name + "_close", show, frame=[o], az=64, el=10, margin=0.8)
            snap(args, name + "_side", show, az=90, el=0, lens=85)


if __name__ == "__main__":
    main()
