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
  halos      swarm (-0.26, 0.60), nova (-0.56, 0.40), overdrive (-0.63, 0.05): an arc behind the head;
             the game shows the robot side-on, so the ring and the balance wheel face the camera
  plating    on the enamel only, clear of every mount above
"""
import math
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import bmesh  # noqa: E402
import bpy  # noqa: E402
from mathutils import Matrix, Vector  # noqa: E402
from mathutils.bvhtree import BVHTree  # noqa: E402

from kit import core, hard, preview  # noqa: E402
from kit.core import V, lerp  # noqa: E402
import build_robot as rb  # noqa: E402
from build_threats import hazard, rpoly, ypl  # noqa: E402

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


def spin_copies(b, mk, o, axis, n, phase=0.0):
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
    pe, ne, _ = shell(163.5, 0.62, 1)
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
    rev(b, [(DARK, [(0, 0.132), (0.039, 0.132), (0.039, 0.160), (0.035, 0.165)]),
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
            top, nn = pad(b, th, 0.12, sg, 0.0165, STEEL, 0.006)
            at = V((ax_x, sg * 0.030, 0.2885))
            knee = top + nn * 0.045 + V((0, -sg * 0.006, 0.01))
            b.tube(core.catmull([top - nn * 0.004, top + nn * 0.02, knee, at.lerp(knee, 0.3), at], 4), 0.0068, STEEL, sides=8)
            hard.cyl(b, top - nn * 0.002, top + nn * 0.013, 0.0098, BARE, 10, ch=0.002)
            weld(b, at - Z * 0.002, Z, 0.0085, BARE, 0.0026, 8)
            feet.append(top)
    for sg in (1, -1):       # tie bars between the front and rear legs
        f0, f0n, _ = shell(61.0, 0.12, sg)
        f1, f1n, _ = shell(86.5, 0.12, sg)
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
    wind = [(BRASS, [(0, -0.043), (0.0465, -0.043)])] + wind + [(BRASS, [(0.0465, wind[-1][1][-1][1]), (0, wind[-1][1][-1][1])])]
    rev(b, wind, D, Y, 18, X)       # closed at both ends: an open tube can come out inside-out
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
# plating: three alternative sets on the same patches of enamel
# ----------------------------------------------------------------------------------------------
EYE_O = V((0.118, 0, 0.034))
EYE_AX = V((cos(rad(6.0)), 0, sin(rad(6.0))))
# The patches of enamel that no limb, core cage or halo needs (theta0, theta1, y0, y1); the side
# ones are mirrored. Angles in degrees around Y from +X toward +Z, y in meters.
ZONES = {
    "cheek": (-33.0, 43.0, 0.123, 0.149),        # beside the eye
    "shoulder": (47.0, 91.0, 0.092, 0.149),      # above the porthole, outboard of the rotor's feet
    "nape": (103.0, 137.0, 0.060, 0.149),        # behind the filler cap, ahead of the fin hinge
    "flank": (169.0, 197.0, 0.070, 0.149),       # behind the porthole, between fin hinge and vane pivot
    "back": (128.0, 197.0, -0.058, 0.058),       # the back of the head, over the band
    "rump": (201.0, 226.0, -0.098, 0.098),       # below it, down to the tail
    "bib": (277.0, 288.0, -0.085, 0.085),        # between the tail and the tether's yoke
}


def env_r(y):
    """Radius of the head at side offset y, with the proud central band blended in."""
    a = min(abs(y), rb.W)
    rs = rb.shell_r(a) if a > rb.BG else rb.R0
    return lerp(0.2275, rs, core.smoothstep(0.050, 0.080, a))


def SP0(theta, y):
    a = rad(theta)
    r = env_r(y)
    return rb.deform((r * cos(a), y, r * sin(a)))


def SN(theta, y):
    du = SP0(theta + 1.0, y) - SP0(theta - 1.0, y)
    dv = SP0(theta, y + 0.004) - SP0(theta, y - 0.004)
    n = du.cross(dv).normalized()
    p = SP0(theta, y)
    return n if n.dot(V((p.x, p.y * 0.5, p.z))) > 0 else -n


def SP(theta, y, lift=0.0):
    return SP0(theta, y) + SN(theta, y) * lift


def patch(b, P, nu, nv, mat, iu=0.05, iv=0.05):
    """A raised panel on any surface, chamfered on all four edges (see build_combat.patch)."""
    U = [(0.0, 0), (0.0, 1)] + [(lerp(iu, 1 - iu, k / nu), 2) for k in range(nu + 1)] + [(1.0, 1), (1.0, 0)]
    W = [(0.0, 0), (0.0, 1)] + [(lerp(iv, 1 - iv, k / nv), 2) for k in range(nv + 1)] + [(1.0, 1), (1.0, 0)]
    NU, NV = len(U) - 1, len(W) - 1

    def fn(u, v):
        (uu, lu), (vv, lv) = U[int(round(u * NU))], W[int(round(v * NV))]
        return P(uu, vv, min(lu, lv))
    faces, _ = b.surface(fn, NU, NV, mat)
    b.uv_box(faces)
    return faces


def slab(b, zone, lift, mat, ch=0.004, nu=6, nv=3, sgn=1, skew=0.0, grow=(0, 0, 0, 0)):
    """A slab that follows the enamel over a zone. Returns pt(u, v, extra_lift) -> (point, normal)."""
    th0, th1, y0, y1 = zone
    th0, th1, y0, y1 = th0 - grow[0], th1 + grow[1], y0 - grow[2], y1 + grow[3]

    def par(u, v):
        return lerp(th0, th1, u) + skew * (v - 0.5), sgn * lerp(y0, y1, v)

    def P(u, v, lev):
        th, y = par(u, v)
        return SP(th, y, (-0.006, lift - ch, lift)[lev])
    patch(b, P, nu, nv, mat, iu=ch / (abs(th1 - th0) * 0.0038), iv=ch / abs(y1 - y0))

    def pt(u, v, extra=0.0):
        th, y = par(u, v)
        return SP(th, y, lift + extra), SN(th, y)
    return pt


def facet_slab(b, zone, lift, peak, mat, nu, nv, sgn=1):
    """A shell of flat facets over a zone: the grid corners sit alternately high and low and every
    cell is split into two triangles, so it reads as cut metal, every edge hard."""
    th0, th1, y0, y1 = zone

    def L(i, j):
        return lift + (peak if (i + j) % 2 else 0.0) + (0.25 * peak if (i * 3 + j) % 3 == 0 else 0.0)
    G = [[b.bm.verts.new(SP(lerp(th0, th1, i / nu), sgn * lerp(y0, y1, j / nv), L(i, j))) for j in range(nv + 1)]
         for i in range(nu + 1)]
    faces = []
    for i in range(nu):
        for j in range(nv):
            q = [G[i][j], G[i + 1][j], G[i + 1][j + 1], G[i][j + 1]]
            if (i + j) % 2:
                faces += [b.face([q[0], q[1], q[2]], mat), b.face([q[0], q[2], q[3]], mat)]
            else:
                faces += [b.face([q[0], q[1], q[3]], mat), b.face([q[1], q[2], q[3]], mat)]
    edge = [(i, 0) for i in range(nu)] + [(nu, j) for j in range(nv)] + [(i, nv) for i in range(nu, 0, -1)] + \
           [(0, j) for j in range(nv, 0, -1)]
    mid = [b.bm.verts.new(SP(lerp(th0, th1, i / nu) + (th1 - th0) * 0.012 * (1 if i == nu else -1 if i == 0 else 0),
                             sgn * (lerp(y0, y1, j / nv) + (y1 - y0) * 0.05 * (1 if j == nv else -1 if j == 0 else 0)),
                             lift - 0.006)) for i, j in edge]
    foot = [b.bm.verts.new(SP(lerp(th0, th1, i / nu) + (th1 - th0) * 0.012 * (1 if i == nu else -1 if i == 0 else 0),
                              sgn * (lerp(y0, y1, j / nv) + (y1 - y0) * 0.05 * (1 if j == nv else -1 if j == 0 else 0)),
                              -0.006)) for i, j in edge]
    for k in range(len(edge)):
        k2 = (k + 1) % len(edge)
        faces.append(b.face([G[edge[k][0]][edge[k][1]], mid[k], mid[k2], G[edge[k2][0]][edge[k2][1]]], mat))
        faces.append(b.face([mid[k], foot[k], foot[k2], mid[k2]], mat))
    for f in faces:
        f.normal_update()
    b.sharpen(faces)
    b.uv_box(faces)

    def pt(u, v, extra=0.0):
        i, j = int(round(u * nu)), int(round(v * nv))
        th, y = lerp(th0, th1, i / nu), sgn * lerp(y0, y1, j / nv)
        return SP(th, y, L(i, j) + extra), SN(th, y)
    return pt


def brow(b, r0, r1, h0, h1, peak, a0, a1, mat, seg=20, lip=0.006):
    """A visor around the top of the eye barrel, outside the robot's own hood."""
    def prof(t):
        e = h1 + peak * sin(pi * t) ** 1.3
        return [(r0, h0), (r1, h0), (r1, e - lip), (r1 - lip * 0.6, e), (r0, e)]
    return hard.arc_solid(b, prof, EYE_O, EYE_AX, rad(a0), rad(a1), mat, seg=seg, ref=(0, 1, 0))


def eye_pt(r, a_deg, h):
    m = hard.axis_matrix(EYE_O, EYE_AX, (0, 1, 0))
    a = rad(a_deg)
    return m @ V((r * cos(a), r * sin(a), h)), (m.to_3x3() @ V((cos(a), sin(a), 0))).normalized()


SIDE_ZONES = ("cheek", "shoulder", "nape", "flank")


def build_plate_bulwark():
    """BULWARK PLATE: furnace doors cut to fit. Thick dark slabs with big rivets ring both
    portholes; one great door with strap hinges and a firebox grille covers the back of the head,
    a gorget the rump and chin, and a slab visor hangs over the eye."""
    b = core.Builder("aug_plate_bulwark")
    T = 0.028

    def rivets(pt, uv, r=0.0078):
        for u, v in uv:
            p, n = pt(u, v)
            hard.rivet(b, p - n * 0.001, n, r, BARE, seg=8)

    ringed = {"cheek": [(0.05, 0.5), (0.28, 0.5), (0.51, 0.5), (0.74, 0.5), (0.95, 0.5)],
              "shoulder": [(0.08, 0.16), (0.92, 0.16), (0.08, 0.84), (0.92, 0.84), (0.5, 0.84), (0.5, 0.16)],
              "nape": [(0.1, 0.12), (0.9, 0.12), (0.1, 0.88), (0.9, 0.88), (0.5, 0.88)],
              "flank": [(0.12, 0.12), (0.88, 0.12), (0.12, 0.88), (0.88, 0.88), (0.5, 0.12)]}
    for name in SIDE_ZONES:
        for sg in (1, -1):
            pt = slab(b, ZONES[name], T + (0.005 if name == "shoulder" else 0.0), DARK, ch=0.007, sgn=sg,
                      nu=9 if name == "cheek" else 6, nv=3)
            rivets(pt, ringed[name])
            if name in ("shoulder", "flank"):        # a raised stiffening rib along each
                pts = [pt(u, 0.5, 0.0025)[0] for u in (0.2, 0.35, 0.5, 0.65, 0.8)]
                b.tube(pts, 0.0075, DARK, sides=4, up=pt(0.5, 0.5)[1], profile=[(0.5, -1), (0.5, 1), (-0.5, 1), (-0.5, -1)])
    # the back: one great door with two strap hinges and a grille
    pt = slab(b, ZONES["back"], T + 0.008, DARK, ch=0.008, nu=12, nv=4)
    rivets(pt, [(u, v) for u in (0.04, 0.27, 0.5, 0.73, 0.96) for v in (0.1, 0.9)], 0.0085)
    for u in (0.16, 0.84):
        pts = [pt(u, v, 0.003)[0] for v in (-0.14, 0.1, 0.3, 0.5, 0.7, 0.9, 1.14)]
        b.tube(pts, 0.0095, BARE, sides=4, up=pt(u, 0.5)[1], profile=[(0.42, -1), (0.42, 1), (-0.42, 1), (-0.42, -1)])
        for v in (0.25, 0.75):
            p, n = pt(u, v, 0.0066)
            hard.bolt(b, p, n, 0.0058, BRASS, washer=False)
    p0, n0 = pt(0.5, 0.5, 0.0)
    gm = hard.axis_matrix(p0, n0, pt(0.6, 0.5)[0] - p0)
    hard.cbox(b, (-0.040, -0.032, -0.006), (0.040, 0.032, 0.0045), CARBON, 0.003, m=gm)
    for k in range(6):
        hard.cbox_c(b, (-0.030 + k * 0.012, 0, 0.0064), (0.0052, 0.056, 0.0056), BARE, 0.0014, m=gm)
    for sx in (-1, 1):
        hard.cbox_c(b, (0, sx * 0.0305, 0.0054), (0.084, 0.0065, 0.0062), DARK, 0.0018, m=gm)
    # a lifting lug welded to the top of the door
    p, n = pt(0.06, 0.5, 0.0)
    lm = hard.axis_matrix(p, n, pt(0.06, 0.6)[0] - p)
    hard.plate(b, hard.circle(0.016, 12), 0.008, BARE, m=lm @ Matrix.Rotation(rad(90), 4, "X") @ Matrix.Translation((0, 0.010, -0.004)),
               ch=0.002, holes=[hard.circle(0.007, 8)])
    # rump and bib: the gorget
    pt = slab(b, ZONES["rump"], T, DARK, ch=0.007, nu=5, nv=6)
    rivets(pt, [(0.12, 0.07), (0.12, 0.93), (0.88, 0.10), (0.88, 0.90), (0.12, 0.5), (0.88, 0.5)])
    pt = slab(b, ZONES["bib"], T - 0.008, DARK, ch=0.007, nu=3, nv=6)
    rivets(pt, [(0.5, 0.08), (0.5, 0.92), (0.5, 0.36), (0.5, 0.64)])
    # the visor: a slab brow, a steel wear strip on its lip
    brow(b, 0.1155, 0.148, 0.058, 0.118, 0.066, 12.0, 168.0, DARK, seg=24, lip=0.009)
    brow(b, 0.1185, 0.1510, 0.102, 0.1262, 0.066, 30.0, 150.0, BARE, seg=20, lip=0.004)
    for a in (30.0, 60.0, 90.0, 120.0, 150.0):
        p, n = eye_pt(0.148, a, 0.080 + 0.03 * sin(rad(a)))
        hard.rivet(b, p - n * 0.001, n, 0.0088, BARE, seg=8)
    return fin(b)


def build_plate_mirror():
    """MIRROR PLATE: a shell of chrome facets held on with brass bolts."""
    b = core.Builder("aug_plate_mirror")

    def clips(pt, uv):
        for u, v in uv:
            p, n = pt(u, v)
            hard.bolt(b, p + n * 0.0005, n, 0.0050, BRASS, washer=True)

    for name, nu, nv, pk in (("cheek", 6, 1, 0.008), ("shoulder", 4, 2, 0.011), ("nape", 3, 2, 0.011), ("flank", 3, 2, 0.011)):
        for sg in (1, -1):
            pt = facet_slab(b, ZONES[name], 0.010, pk, CHROME, nu, nv, sgn=sg)
            clips(pt, [(0.0, 0.0), (1.0, 1.0), (0.0, 1.0), (1.0, 0.0)])
    pt = facet_slab(b, ZONES["back"], 0.012, 0.016, CHROME, 6, 3)
    clips(pt, [(0, 0), (1, 0), (0, 1), (1, 1), (0.5, 0), (0.5, 1)])
    pt = facet_slab(b, ZONES["rump"], 0.011, 0.014, CHROME, 3, 4)
    clips(pt, [(0, 0), (1, 0), (0, 1), (1, 1)])
    pt = facet_slab(b, ZONES["bib"], 0.009, 0.009, CHROME, 1, 4)
    clips(pt, [(0, 0), (1, 0), (0, 1), (1, 1)])
    # a faceted visor: five flat panes with a brass edge
    f = brow(b, 0.1155, 0.129, 0.060, 0.114, 0.054, 16.0, 164.0, CHROME, seg=5, lip=0.004)
    b.sharpen(f)
    f = brow(b, 0.1175, 0.1315, 0.058, 0.066, 0.0, 14.5, 165.5, BRASS, seg=5, lip=0.002)
    b.sharpen(f)
    return fin(b)


def build_plate_scrap():
    """SCRAP PLATE: somebody else's armor. Flat, mismatched, rusty plates that do not follow the
    bulb, on standoff bolts with one always missing, held down by straps; the brow is a strip of
    another machine's hazard paint."""
    b = core.Builder("aug_plate_scrap")
    plates = []

    def flat(zone, sg, w, h, mat, lift=0.006, t=0.006, rot=0.0, cut=0.018, du=0.5, dv=0.5, missing=2):
        th0, th1, y0, y1 = zone
        th, y = lerp(th0, th1, du), sg * lerp(y0, y1, dv)
        p, n = SP(th, y, lift), SN(th, y)
        m = hard.axis_matrix(p, n, SP0(th + 2, y) - SP0(th - 2, y)) @ Matrix.Rotation(rad(rot), 4, "Z")
        out = [(-w / 2, -h / 2), (w / 2, -h / 2), (w / 2, h / 2 - cut), (w / 2 - cut * 1.3, h / 2), (-w / 2, h / 2)]
        if h > 0.05:          # a bite torn out of the long edge
            out = out[:1] + [(-w * 0.16, -h / 2), (-w * 0.12, -h / 2 + 0.011), (w * 0.02, -h / 2 + 0.008), (w * 0.07, -h / 2)] + out[1:]
        cs = [(-w / 2 + 0.011, -h / 2 + 0.011), (w / 2 - 0.011, -h / 2 + 0.011), (-w / 2 + 0.011, h / 2 - 0.011),
              (w / 2 - 0.016 - cut, h / 2 - 0.011 - cut * 0.3)]
        if h < 0.04:          # narrow strips: three bolts in a row, the middle one gone
            cs, missing = [(-w / 2 + 0.011, 0.0), (0.0, 0.0), (w / 2 - 0.012 - cut * 1.3, 0.0)], 1
        hard.plate(b, out, t, mat, m=m, ch=0.0016, holes=[hard.circle(0.0042, 8, *cs[missing])])
        for k, c in enumerate(cs):
            if k == missing:
                continue
            hard.bolt(b, m @ V((c[0], c[1], t)), n, 0.0048, BARE)
            b.tube([m @ V((c[0], c[1], -0.016)), m @ V((c[0], c[1], 0.001))], 0.0052, DARK, sides=5, caps=False)
        plates.append((m, w, h, t))
        return m

    def strap(params, hw=0.0095, mat=RUBBER):
        pts = []
        for th, y in params:
            p0, n = SP0(th, y), SN(th, y)
            s = 0.0035
            for (m, w, h, t) in plates:
                npl = (m.to_3x3() @ Z).normalized()
                den = n.dot(npl)
                if den < 0.3:
                    continue
                sh = ((m @ V((0, 0, t + 0.0034))) - p0).dot(npl) / den
                q = m.inverted() @ (p0 + n * sh)
                if abs(q.x) < w / 2 + 0.008 and abs(q.y) < h / 2 + 0.008:
                    s = max(s, sh)
            pts.append(p0 + n * s)
        th, y = params[len(params) // 2]
        b.tube(pts, hw, mat, sides=4, up=SN(th, y), profile=[(0.28, -1), (0.28, 1), (-0.28, 1), (-0.28, -1)])
        for (th, y) in (params[0], params[-1]):
            hard.bolt(b, SP(th, y, 0.0055), SN(th, y), 0.005, BRASS)

    def buckle(th, y, along_theta=True):
        p, n = SP(th, y, 0.0045), SN(th, y)
        ref = (SP0(th + 2, y) - SP0(th - 2, y)) if along_theta else (SP0(th, y + 0.004) - SP0(th, y - 0.004))
        m = hard.axis_matrix(p, n, ref)
        hard.plate(b, hard.rrect(-0.011, -0.014, 0.011, 0.014, 0.003, 2), 0.005, BARE, m=m, ch=0.0015,
                   holes=[hard.rrect(-0.006, -0.0105, 0.006, 0.0105, 0.002, 2)], z0=0.001)

    def shield(sg, th0, th1, radii, mat, y0=0.156, t=0.006, r_in=0.153, bar=None, missing=1):
        """A flat plate cut from sheet, facing the camera, standing off the flank on three bolts:
        an arc round the porthole inside, straight cuts outside."""
        inner = [(r_in * cos(rad(lerp(th0, th1, k / 7))), r_in * sin(rad(lerp(th0, th1, k / 7)))) for k in range(8)]
        n = len(radii)
        outer = [(radii[k] * cos(rad(lerp(th1, th0, k / (n - 1)))), radii[k] * sin(rad(lerp(th1, th0, k / (n - 1))))) for k in range(n)]
        bolts = [(0.196 * cos(rad(a)), 0.196 * sin(rad(a))) for a in (lerp(th0, th1, 0.12), lerp(th0, th1, 0.5), lerp(th0, th1, 0.88))]
        m = side_m(sg, y0)
        hard.plate(b, sxz(inner + outer, sg), t, mat, m=m, ch=0.0018, holes=[sxz(hard.circle(0.0046, 8, *bolts[missing]), sg)])
        for k, (x, z) in enumerate(bolts):
            b.tube([V((x, sg * 0.120, z)), V((x, sg * (y0 + 0.001), z))], 0.0056, DARK, sides=5)
            if k != missing:
                hard.bolt(b, V((x, sg * (y0 + t), z)), Y * sg, 0.0058, BARE)
        if bar is not None:        # a steel band riveted across it
            a = rad(lerp(th0, th1, bar))
            d = V((cos(a), 0, sin(a)))
            beam(b, d * (r_in - 0.004) + Y * (sg * (y0 + t + 0.0016)), d * (min(radii) + 0.004) + Y * (sg * (y0 + t + 0.0016)), 0.015, 0.0034,
                 STEEL, 0.001, up=Y)
            for rr in (r_in + 0.012, min(radii) - 0.012):
                hard.rivet(b, d * rr + Y * (sg * (y0 + t + 0.0033)), Y * sg, 0.0036, BRASS, seg=6)
        return m

    # shields: two big flat plates a side, facing the camera, so the side-on view is mostly somebody else's metal
    m1 = shield(1, 8.0, 87.0, (0.226, 0.243, 0.236, 0.247, 0.229), RUST, bar=0.34, missing=2)
    shield(1, 168.0, 197.0, (0.232, 0.244, 0.226), GREEN, bar=0.55, missing=0)
    shield(-1, 13.0, 82.0, (0.238, 0.228, 0.246, 0.232), GREEN, bar=0.62, missing=0)
    shield(-1, 169.0, 196.0, (0.226, 0.240, 0.236), STEEL, missing=2)
    # a second skin lapped over the camera-side shield, and a stock number stencilled on it
    lap = [(0.158 * cos(rad(a)), 0.158 * sin(rad(a))) for a in (52, 60, 68, 76, 84)] + \
          [(0.250 * cos(rad(84)), 0.250 * sin(rad(84))), (0.252 * cos(rad(70)), 0.252 * sin(rad(70))), (0.236 * cos(rad(52)), 0.236 * sin(rad(52)))]
    hard.plate(b, sxz(lap, 1), 0.005, STEEL, m=side_m(1, 0.1625), ch=0.0015)
    for a in (56.0, 80.0):
        hard.bolt(b, V((0.216 * cos(rad(a)), 0.1675, 0.216 * sin(rad(a)))), Y, 0.0052, BRASS)
    for k in range(4):
        a = rad(18 + k * 4.2)
        hard.cbox_c(b, (0, 0, 0), (0.005, 0.0016, 0.016), WHITE, 0.0004,
                    m=Matrix.Translation(V((0.222 * cos(a), 0.1626, 0.222 * sin(a)))) @ Matrix.Rotation(-a - pi / 2, 4, "Y"))
    flat(ZONES["nape"], 1, 0.104, 0.086, STEEL, rot=8, cut=0.020, missing=0)
    flat(ZONES["nape"], -1, 0.112, 0.080, RUST, rot=-7, missing=2)
    # the back: a big rusty door skin, crooked, still wearing its hazard stripes
    bm_ = flat(ZONES["back"], 1, 0.200, 0.112, RUST, lift=0.010, t=0.007, rot=-5, cut=0.030, du=0.46, missing=3)
    hazard(b, bm_, -0.100, 0.040, -0.050, -0.012, pitch=0.030, d=0.007, t=0.0022, slant=1.0)
    hard.cbox(b, (-0.090, 0.012, 0.0055), (0.030, 0.018, 0.0105), STEEL, 0.0015, m=bm_)      # a welded stiffener
    for u in (-0.08, -0.04, 0.0):
        hard.rivet(b, bm_ @ V((u, 0.015, 0.0105)), (bm_.to_3x3() @ Z), 0.0034, BARE, seg=6)
    flat(ZONES["rump"], 1, 0.080, 0.178, GREEN, lift=0.008, rot=4, cut=0.024, missing=1)
    flat(ZONES["bib"], 1, 0.046, 0.150, STEEL, lift=0.005, rot=-2, cut=0.012, missing=2)
    # patches on patches: whatever was lying around, tacked over the worst of it
    def patch_on(m, x, y, w, h, t0, mat, rot):
        pm = m @ Matrix.Translation((x, y, t0 + 0.0008)) @ Matrix.Rotation(rad(rot), 4, "Z")
        hard.plate(b, [(-w / 2, -h / 2), (w / 2, -h / 2), (w / 2, h / 2), (-w / 2 + 0.008, h / 2), (-w / 2, h / 2 - 0.008)], 0.004, mat,
                   m=pm, ch=0.0012)
        nz = (pm.to_3x3() @ Z).normalized()
        for (cx, cy) in ((-w / 2 + 0.008, -h / 2 + 0.008), (w / 2 - 0.008, h / 2 - 0.008), (w / 2 - 0.008, -h / 2 + 0.008)):
            hard.rivet(b, pm @ V((cx, cy, 0.004)), nz, 0.0036, BARE, seg=6)

    patch_on(bm_, 0.050, 0.020, 0.062, 0.048, 0.007, STEEL, 14)
    patch_on(plates[0][0], -0.012, 0.004, 0.050, 0.034, 0.006, GREEN, -11)
    # straps: one over each shoulder, one round the back of the head
    for sg in (1, -1):
        strap([(th, sg * 0.122) for th in range(47, 133, 5)])
        buckle(56.0 if sg > 0 else 98.0, sg * 0.122)
    strap([(160.0, y / 1000.0) for y in range(-56, 57, 8)])
    buckle(160.0, 0.0, False)
    # the brow: a bent strip of hazard-painted plate, bolted at both ends
    brow(b, 0.1150, 0.1215, 0.062, 0.106, 0.034, 22.0, 158.0, HAZ, seg=18, lip=0.003)
    for a in (40.0, 64.0, 88.0, 112.0, 136.0):
        e = 0.102 + 0.034 * sin(rad(a)) ** 1.3
        hard.arc_solid(b, [(0.1205, 0.068), (0.1228, 0.068), (0.1228, e), (0.1205, e)],
                       EYE_O, EYE_AX, rad(a - 5), rad(a + 5), CARBON, seg=3, ref=(0, 1, 0))
    for a in (26.0, 154.0):
        p, n = eye_pt(0.1215, a, 0.082)
        hard.bolt(b, p, n, 0.0055, BARE)
    return fin(b)


# ----------------------------------------------------------------------------------------------
# core
# ----------------------------------------------------------------------------------------------
def build_core_arc():
    """ARC CORE: a dynamo's stator caged over each porthole. Six red windings on a laminated ring,
    brass clamp rings, a ring of light inside them and three electrodes holding a lens of it over
    the middle of the core."""
    b = core.Builder("aug_core_arc")
    mk = marks(b)
    yb = rb.W + 0.020                 # face of the porthole bezel
    R, yc = 0.116, yb + 0.034         # winding ring: major radius, plane
    # standoffs from the bezel, between its bolts
    for k in range(6):
        a = rad(60 * k)
        p = V((0.1255 * cos(a), yb - 0.004, 0.1255 * sin(a)))
        hard.cyl(b, p, V((p.x * 0.975, yc - 0.004, p.z * 0.975)), 0.0062, STEEL, 8)
            # laminated stator ring
    hard.ring(b, V((0, yc - 0.008, 0)), Y, R - 0.011, R + 0.011, 0.016, CARBON, seg=28, ref=X)
    # windings: six ribbed coils with brass clamps between them
    m = hard.axis_matrix(V((0, yc, 0)), Y, X)
    for k in range(6):
        a0, a1 = rad(60 * k + 9), rad(60 * k + 51)

        def coil(u, v, a0=a0, a1=a1):
            a = lerp(a0, a1, v)
            rib = 0.003 * (0.5 - 0.5 * cos(2 * pi * v * 6))
            end = min(1.0, v * 9, (1 - v) * 9)
            rr = (0.0165 + rib) * (0.55 + 0.45 * end)
            ph = 2 * pi * u
            return m @ V(((R + rr * cos(ph)) * cos(a), (R + rr * cos(ph)) * sin(a), rr * 1.15 * sin(ph)))
        f, _ = b.surface(coil, 9, 12, RED, closed_u=True)       # nine sides: under the 42 degree crease, so the turns stay round
        b.uv_box(f)
        ac = rad(60 * k)
        cm = m @ Matrix.Rotation(ac, 4, "Z") @ Matrix.Translation((R, 0, 0))
        hard.cbox_c(b, (0, 0, 0), (0.034, 0.020, 0.028), BRASS, 0.004, m=cm)
        hard.bolt(b, cm @ V((0, 0, 0.014)), Y, 0.0048, STEEL, washer=False)
    # the ring of light inside the windings, on a brass seat
    hard.ring(b, V((0, yc - 0.005, 0)), Y, 0.0915, 0.1045, 0.008, BRASS, seg=28, ref=X)
    rev(b, [(GLOW, [(0.0935, yc + 0.003), (0.0935, yc + 0.0075), (0.098, yc + 0.0095), (0.1025, yc + 0.0075), (0.1025, yc + 0.003)])],
        O, Y, 28, X)
    # three electrodes reaching in over the guard bars to a brass boss with a lens of light
    yh = yc + 0.022
    for k in range(3):
        a = rad(90 + 120 * k)
        d = V((cos(a), 0, sin(a)))
        b.tube(core.catmull([d * 0.094 + Y * (yc + 0.004), d * 0.074 + Y * (yc + 0.020), d * 0.045 + Y * (yh + 0.004),
                             d * 0.020 + Y * (yh + 0.003)], 4), [lerp(0.0062, 0.0046, i / 12) for i in range(13)], BRASS, sides=6)
        hard.cyl(b, d * 0.060 + Y * (yc + 0.0265), d * 0.050 + Y * (yc + 0.0285), 0.0082, WHITE, 8, ch=0.0015)
    rev(b, [(BRASS, [(0, yh - 0.008), (0.024, yh - 0.008), (0.027, yh - 0.004), (0.027, yh + 0.006), (0.022, yh + 0.010)]),
            (GLOW, [(0.022, yh + 0.010), (0.019, yh + 0.017), (0.011, yh + 0.022), (0, yh + 0.024)])], O, Y, 16, X)
    hard.bolt_circle(b, V((0, yh + 0.006, 0)), Y, 0.0245, 3, 0.0028, STEEL, kind="rivet")
    # the feed: a fat lead from the top clamp down into the foot of the bezel
    ea = rad(150.0)
    end = V((0.139 * cos(ea), yb - 0.010, 0.139 * sin(ea)))
    cable(b, [V((R * cos(rad(120)), yc + 0.012, R * sin(rad(120)))), V((0.150 * cos(rad(132)), yc + 0.020, 0.150 * sin(rad(132)))),
              V((0.150 * cos(ea), yc + 0.004, 0.150 * sin(ea))), end + Y * 0.012, end - Y * 0.004], 0.0052, RUBBER, sides=6)
    hard.cyl(b, end - Y * 0.002, end + Y * 0.010, 0.0085, BRASS, 8, ch=0.002)
    mirror_y(b, mk)
    return fin(b)


# ----------------------------------------------------------------------------------------------
# emitters (like gun_orb: origin at the pod's center, muzzle toward +X; NOT robot space)
# ----------------------------------------------------------------------------------------------
def side_m(sg, y0, o=O):
    """Matrix for hard.plate on a side face: outline in (x, -sg*z), growing outward from y = sg*y0."""
    return core.frame_matrix(X, Z * -sg, Y * sg, V(o) + Y * (sg * y0))


def sxz(pts, sg):
    """(x, z) outline -> the local coordinates of side_m."""
    return [(x, -sg * z) for x, z in pts]


SCAT_O = V((-0.06, 0, 0))
SCAT_ANG = (-24.0, 0.0, 24.0)
SCAT_LEN = 0.230


def build_emit_scatter():
    """SCATTER EMITTER: three bell-mouthed barrels fanned out of a slab of a breech, sandwiched
    in a bolted steel yoke, with a recoil buffer behind. Squat and mean."""
    b = core.Builder("aug_emit_scatter")
    fo = SCAT_O
    for ang in SCAT_ANG:
        d = V((cos(rad(ang)), 0, sin(rad(ang))))
        rev(b, [(BARE, [(0, 0.040), (0.0285, 0.040), (0.0285, 0.168)]),
                (STEEL, [(0.0285, 0.168), (0.0325, 0.171), (0.0325, 0.182), (0.0285, 0.185)]),
                (BARE, [(0.0285, 0.185), (0.030, 0.200), (0.0375, 0.221), (0.0385, 0.230), (0.0345, 0.230)]),
                (CARBON, [(0.0345, 0.230), (0.029, 0.214), (0.0255, 0.170), (0.0255, 0.128)]),
                (GLOW, [(0.0255, 0.128), (0.017, 0.116), (0, 0.112)])], fo, d, 18, Y)
        for q, nq in around(fo, d, Y, 0.0325, 0.1765, 6, pi / 6):
            hard.rivet(b, q, nq, 0.0034, BRASS, seg=6)
    # the breech: one thick slab, cheek plates with somebody's hazard stripes, status lenses
    body = rpoly([(-0.135, -0.052), (-0.135, 0.052), (-0.095, 0.086), (-0.015, 0.108), (0.040, 0.100), (0.050, 0.0),
                  (0.040, -0.100), (-0.015, -0.108), (-0.095, -0.086)], 0.012)
    hard.plate(b, sxz(body, 1), 0.074, DARK, m=side_m(1, -0.037), ch=0.006)
    cheek = rpoly([(-0.124, -0.040), (-0.124, 0.040), (-0.092, 0.068), (-0.036, 0.084), (-0.036, -0.084), (-0.092, -0.068)], 0.008)
    for sg in (1, -1):
        cm = side_m(sg, 0.036)
        hard.plate(b, sxz(cheek, sg), 0.0055, STEEL, m=cm, ch=0.0018)
        for (x, z) in ((-0.115, 0.030), (-0.115, -0.030), (-0.046, 0.072), (-0.046, -0.072), (-0.046, 0.0)):
            hard.bolt(b, V((x, sg * 0.0415, z)), Y * sg, 0.0052, BRASS)
        hazard(b, cm, -0.104, -0.056, -0.034, 0.034, pitch=0.022, d=0.0055, t=0.0016, slant=0.5)
        for k in range(3):
            rev(b, [(BRASS, [(0.0072, 0.0405), (0.0072, 0.0445), (0.0052, 0.0455)]),
                    (GLOW, [(0.0052, 0.0455), (0.003, 0.047), (0, 0.0475)])], V((-0.100 + k * 0.017, 0, 0.050 - k * 0.0)), Y * sg, 10, X)
        # yoke plate across the three barrels, bolted through between them
        yoke = [(fo.x + 0.100 * cos(rad(a)), 0.100 * sin(rad(a))) for a in range(-34, 35, 4)] + \
               [(fo.x + 0.158 * cos(rad(a)), 0.158 * sin(rad(a))) for a in range(34, -35, -4)]
        hard.plate(b, sxz(yoke, sg), 0.0085, BARE, m=side_m(sg, 0.0372), ch=0.002)
        for a in (-12.0, 12.0, -31.0, 31.0):
            hard.bolt(b, V((fo.x + 0.130 * cos(rad(a)), sg * 0.0457, 0.130 * sin(rad(a)))), Y * sg, 0.0062, BRASS)
    for a in (-12.0, 12.0):
        c = V((fo.x + 0.130 * cos(rad(a)), 0, 0.130 * sin(rad(a))))
        hard.cyl(b, c - Y * 0.0372, c + Y * 0.0372, 0.0062, STEEL, 8)
    # cooling ribs on the slanted shoulders, recoil buffer at the back
    for sz in (1, -1):
        for k in range(4):
            p = V((-0.090 + k * 0.022, 0, sz * (0.0905 + k * 0.0063)))
            hard.cbox_c(b, (0, 0, 0), (0.008, 0.066, 0.012), CARBON, 0.002, m=Matrix.Translation(p) @ Matrix.Rotation(rad(-sz * 16), 4, "Y"))
    rev(b, [(RUBBER, [(0.031, -0.004), (0.031, 0.004), (0.0345, 0.0075), (0.031, 0.011), (0.0345, 0.0145), (0.031, 0.018), (0.0345, 0.0215),
                      (0.027, 0.025)]),
            (BRASS, [(0.027, 0.025), (0.027, 0.031), (0.021, 0.035), (0, 0.035)])], V((-0.135, 0, 0)), -X, 18, Y)
    # feed hose from the breech to the lower barrel band
    cable(b, [(-0.118, 0.0, -0.066), (-0.105, 0.0, -0.116), (-0.050, 0.0, -0.136), (0.010, 0.0, -0.128), (0.058, 0.0, -0.1015)],
          0.0056, RUBBER, sides=7)
    hard.cyl(b, V((0.050, 0, -0.108)), V((0.064, 0, -0.097)), 0.0085, BRASS, 8, ch=0.002)
    return fin(b)


LANCE_MUZ = V((0.310, 0, 0))
LANCE_RINGS = ((0.045, 0.043), (0.105, 0.039), (0.165, 0.035), (0.225, 0.031))


def build_emit_lance():
    """LANCE EMITTER: a lab instrument turned weapon. A long thin steel barrel through four brass
    charge rings on ceramic standoffs, a white-cased receiver with a crystal rod slung under it."""
    b = core.Builder("aug_emit_lance")
    rev(b, [(STEEL, [(0, -0.040), (0.018, -0.040), (0.018, -0.006), (0.0115, 0.0), (0.0115, 0.262)]),
            (BRASS, [(0.0115, 0.262), (0.016, 0.265), (0.016, 0.276), (0.010, 0.281), (0.0055, 0.300)]),
            (GLOW, [(0.0055, 0.300), (0.0074, 0.3045), (0.004, 0.309), (0, 0.310)])], O, X, 14, Y)
    for (x, ro) in LANCE_RINGS:
        ri = ro - 0.014
        rev(b, [(BRASS, [(ri + 0.004, x - 0.008), (ro - 0.003, x - 0.008), (ro, x - 0.005), (ro, x + 0.005), (ro - 0.003, x + 0.008),
                         (ri + 0.004, x + 0.008)]),
                (GLOW, [(ri + 0.004, x + 0.008), (ri, x + 0.004), (ri, x - 0.004), (ri + 0.004, x - 0.008)])], O, X, 24, Y)
        for k in range(3):
            a = rad(90 + 120 * k)
            d = V((0, cos(a), sin(a)))
            p0 = X * x + d * 0.010
            rev(b, [(WHITE, [(0.0036, 0.0), (0.0036, 0.004), (0.0058, 0.006), (0.0036, 0.008), (0.0036, ri - 0.008)])], p0, d, 6, X)
    for sz in (1, -1):        # the two rails the rings ride on
        b.tube([V((-0.036, 0, sz * 0.0414)), V((0.236, 0, sz * 0.0233))], 0.0034, STEEL, sides=6)
        hard.cyl(b, V((-0.040, 0, sz * 0.012)), V((-0.040, 0, sz * 0.046)), 0.0046, STEEL, 6)
    # receiver: carbon block, white instrument cover, dials, a warning label
    hard.cbox(b, (-0.168, -0.021, -0.028), (-0.036, 0.021, 0.014), CARBON, 0.005)
    hard.cbox(b, (-0.164, -0.0245, 0.004), (-0.046, 0.0245, 0.032), WHITE, 0.007)
    hard.cbox(b, (-0.150, -0.011, 0.0312), (-0.118, 0.011, 0.0336), RED, 0.0008)
    for k in range(5):
        hard.cbox(b, (-0.108 + k * 0.012, -0.018, 0.0305), (-0.102 + k * 0.012, 0.018, 0.0375), STEEL, 0.0012)
    for sg in (1, -1):
        rev(b, [(BRASS, [(0.012, 0.0235), (0.012, 0.0275), (0.0095, 0.029), (0.0095, 0.033), (0.007, 0.0345), (0, 0.0345)])],
            V((-0.074, 0, 0.018)), Y * sg, 12, X)
        hard.cbox(b, (-0.0755, sg * 0.0345 - 0.0006, 0.018), (-0.0725, sg * 0.0345 + 0.0006, 0.0265), CARBON, 0.0004)
        rev(b, [(BRASS, [(0.0062, 0.0235), (0.0062, 0.026), (0.0045, 0.027)]), (GLOW, [(0.0045, 0.027), (0.0026, 0.0284), (0, 0.0288)])],
            V((-0.140, 0, 0.018)), Y * sg, 10, X)
        for (x, z) in ((-0.156, -0.018), (-0.048, -0.018), (-0.102, -0.018)):
            hard.bolt(b, V((x, sg * 0.021, z)), Y * sg, 0.0036, BARE, washer=False)
    # the crystal rod in its two clamps, and the pump lead
    rev(b, [(CRYSTAL, [(0, -0.156), (0.0105, -0.156), (0.0105, -0.0495), (0, -0.0495)])], V((0, 0, -0.045)), X, 6, Y)
    for x in (-0.150, -0.060):
        hard.cbox(b, (x - 0.008, -0.015, -0.060), (x + 0.008, 0.015, -0.024), BRASS, 0.003)
        hard.bolt(b, V((x, 0, -0.060)), -Z, 0.004, STEEL, washer=False)
    rev(b, [(BRASS, [(0.019, 0.0), (0.019, 0.006), (0.015, 0.010), (0.015, 0.016), (0.011, 0.020), (0, 0.020)])],
        V((-0.168, 0, -0.006)), -X, 14, Y)
    cable(b, [(-0.186, 0, -0.006), (-0.204, 0, -0.016), (-0.200, 0, -0.044), (-0.176, 0, -0.050), (-0.158, 0, -0.046)], 0.0044,
          RUBBER, sides=6)
    return fin(b)


# ----------------------------------------------------------------------------------------------
# halos: three devices on an arc above and behind the head (robot space)
# ----------------------------------------------------------------------------------------------
NOVA_C = V((-0.56, 0, 0.40))
NOVA_N = V((0, 1, 0))      # ring axis: the game shows the robot side-on, so the ring faces the camera
OVR_C = V((-0.63, 0, 0.05))
SWARM_C = V((-0.26, 0, 0.60))
SWARM_DIR = V((sin(rad(20.0)), 0, cos(rad(20.0))))     # the way the darts point


def build_halo_nova():
    """NOVA HALO: ten capacitors standing out like rays from a brass bus ring that glows on its
    inner face. One can has been replaced with a red one; a cut lead hangs from the bus."""
    b = core.Builder("aug_halo_nova")
    C, N = NOVA_C, NOVA_N
    m = hard.axis_matrix(C, N, X)
    for k in range(10):
        a = 2 * pi * (k + 0.5) / 10
        d = (m.to_3x3() @ V((cos(a), sin(a), 0))).normalized()
        can = RED if k == 7 else CARBON
        rev(b, [(BRASS, [(0, 0.074), (0.0115, 0.074), (0.0115, 0.087)]),
                (WHITE, [(0.0115, 0.087), (0.0185, 0.090), (0.0185, 0.095), (0.0150, 0.0975), (0.0185, 0.100), (0.0185, 0.105),
                         (0.0150, 0.1075), (0.0185, 0.110), (0.0185, 0.115), (0.0150, 0.1175)]),
                (can, [(0.0150, 0.1175), (0.0205, 0.120), (0.0205, 0.130)]),
                (GLOW, [(0.0205, 0.130), (0.0212, 0.1305), (0.0212, 0.134), (0.0205, 0.1345)]),
                (can, [(0.0205, 0.1345), (0.0205, 0.146)]),
                (BRASS, [(0.0205, 0.146), (0.0175, 0.150), (0.009, 0.150), (0.009, 0.1545), (0.006, 0.1565), (0, 0.1565)])],
            C, d, 10, N)
    for off in (0.0205, -0.0205):
        pts = [m @ V((0.1025 * cos(2 * pi * k / 30), 0.1025 * sin(2 * pi * k / 30), off)) for k in range(30)]
        b.tube(pts + [pts[0]], 0.0042, BARE, sides=5, caps=False)
    rev(b, [(BRASS, [(0.071, -0.011), (0.0815, -0.011), (0.0815, 0.011), (0.071, 0.011)]),
            (GLOW, [(0.071, 0.011), (0.0680, 0.0065), (0.0680, -0.0065), (0.071, -0.011)])], C, N, 30, X)
    for sg in (1, -1):        # and a line of light on both faces of the bus, for the side-on camera
        hard.ring(b, C, N * sg, 0.0735, 0.0790, 0.0022, GLOW, seg=30, ref=X, z0=0.0102)
    for k in range(10):       # a bus clamp between every pair of cans
        a = 2 * pi * k / 10
        cm = m @ Matrix.Rotation(a, 4, "Z") @ Matrix.Translation((0.083, 0, 0))
        hard.cbox_c(b, (0, 0, 0), (0.012, 0.016, 0.030), STEEL, 0.003, m=cm)
        for sz in (1, -1):
            hard.rivet(b, cm @ V((0.006, 0, sz * 0.009)), (cm.to_3x3() @ X), 0.003, BRASS, seg=6)
    # the cut lead
    p = C + V((0.012, 0.0, -0.0815))
    cable(b, [p + V((0, 0, 0.006)), p + V((-0.004, 0.006, -0.02)), p + V((-0.016, 0.012, -0.05)), p + V((-0.010, 0.016, -0.076))], 0.0042,
          RUBBER, sides=6)
    e = p + V((-0.010, 0.016, -0.076))
    hard.cyl(b, e, e + V((0.003, 0.002, -0.010)), 0.0026, BRASS, 6)
    return fin(b)


def build_halo_overdrive():
    """OVERDRIVE COIL: the machine's clock, stolen. A mainspring coil caged between two brass
    bridge plates, a balance wheel with its hairspring on the camera side, the ratchet wheel on the
    other, and the stub of the bracket it was torn from."""
    b = core.Builder("aug_halo_overdrive")
    C = OVR_C
    T = Matrix.Translation(C)
    for sg in (1, -1):
        holes = [hard.circle(0.0195, 10, 0.036 * cos(rad(90 + 120 * k)), 0.036 * sin(rad(90 + 120 * k))) for k in range(3)]
        hard.plate(b, hard.circle(0.068, 24), 0.005, BRASS, m=side_m(sg, 0.038, C), ch=0.0015, holes=holes)
        for k in range(3):
            a = rad(30 + 120 * k)
            hard.bolt(b, C + V((0.058 * cos(a), sg * 0.043, 0.058 * sin(a))), Y * sg, 0.0046, STEEL)
    for k in range(3):
        a = rad(30 + 120 * k)
        p = C + V((0.058 * cos(a), 0, 0.058 * sin(a)))
        hard.cyl(b, p - Y * 0.0385, p + Y * 0.0385, 0.0052, STEEL, 8)
    # the coil
    n_, turns = 16, 6
    pts = [C + V((0.040 * cos(2 * pi * i / n_), lerp(-0.031, 0.031, i / (n_ * turns)), 0.040 * sin(2 * pi * i / n_)))
           for i in range(n_ * turns + 1)]
    b.tube(pts, 0.0046, BARE, sides=6)
    hard.cyl(b, C - Y * 0.074, C + Y * 0.074, 0.0068, STEEL, 10)
    hard.cyl(b, C - Y * 0.036, C + Y * 0.036, 0.016, CARBON, 12)
    # balance wheel, camera side
    yw = 0.061
    rim = [C + V((0.080 * cos(2 * pi * k / 32), yw, 0.080 * sin(2 * pi * k / 32))) for k in range(32)]
    b.tube(rim + [rim[0]], 0.0062, BRASS, sides=8, caps=False)
    for k in range(3):
        a = rad(90 + 120 * k)
        d = V((cos(a), 0, sin(a)))
        beam(b, C + d * 0.010 + Y * yw, C + d * 0.078 + Y * yw, 0.0058, 0.008, BRASS, 0.0016, up=Y)
    for k in range(8):
        a = rad(22.5 + 45 * k)
        d = V((cos(a), 0, sin(a)))
        hard.cyl(b, C + d * 0.083 + Y * yw, C + d * 0.0925 + Y * yw, 0.0038, STEEL, 6, ch=0.0008)
    rev(b, [(BRASS, [(0.0135, yw - 0.006), (0.0135, yw + 0.005), (0.0105, yw + 0.0075)]),
            (GLOW, [(0.0105, yw + 0.0075), (0.0075, yw + 0.012), (0, yw + 0.0138)])], C, Y, 14, X)
    # hairspring: a flat spiral under the wheel
    n2 = 18
    sp = [C + V(((0.014 + 0.042 * i / (n2 * 4)) * cos(2 * pi * i / n2), 0.0505, (0.014 + 0.042 * i / (n2 * 4)) * sin(2 * pi * i / n2)))
          for i in range(n2 * 4 + 1)]
    b.tube(sp, 0.0017, STEEL, sides=4, up=Y, profile=[(1.6, -0.6), (1.6, 0.6), (-1.6, 0.6), (-1.6, -0.6)])
    hard.cyl(b, sp[-1] - Y * 0.008, sp[-1] + Y * 0.004, 0.0036, BRASS, 6)
    # regulator: an index lever up past the rim
    beam(b, C + V((0, yw + 0.008, 0.0)), C + V((0.022, yw + 0.008, 0.100)), 0.0042, 0.007, STEEL, 0.0014, up=Y)
    hard.cyl(b, C + V((0.022, yw + 0.003, 0.100)), C + V((0.022, yw + 0.013, 0.100)), 0.006, BRASS, 8, ch=0.0015)
    # ratchet wheel, far side
    nt = 20
    gear = []
    for k in range(nt):
        a0, a1 = 2 * pi * k / nt, 2 * pi * (k + 0.82) / nt
        gear += [(0.066 * cos(a0), 0.066 * sin(a0)), (0.077 * cos(a1), 0.077 * sin(a1))]
    gh = [hard.circle(0.014, 8, 0.040 * cos(rad(72 * k)), 0.040 * sin(rad(72 * k))) for k in range(5)]
    hard.plate(b, gear, 0.006, BRASS, m=side_m(-1, 0.055, C), ch=0.0012, holes=gh)
    rev(b, [(STEEL, [(0.014, 0.060), (0.014, 0.0655), (0.011, 0.068)]), (GLOW, [(0.011, 0.068), (0.007, 0.072), (0, 0.0735)])], C, -Y, 12, X)
    beam(b, C + V((-0.058, -0.058, 0.066)), C + V((-0.092, -0.058, 0.040)), 0.006, 0.008, STEEL, 0.002, up=Y)     # the click
    hard.cyl(b, C + V((-0.092, -0.064, 0.040)), C + V((-0.092, -0.040, 0.040)), 0.0052, BRASS, 8)
    # the torn bracket: two bars and a snapped plate with empty bolt holes
    for sg in (1, -1):
        b.tube([C + V((-0.050, sg * 0.040, -0.030)), C + V((-0.100, sg * 0.024, -0.052))], 0.0052, BARE, sides=6)
    tm = aim(C + V((-0.097, 0, -0.050)), V((-0.90, 0, -0.44)), up=Y)
    hard.plate(b, [(-0.004, -0.034), (0.030, -0.034), (0.046, -0.020), (0.036, -0.006), (0.048, 0.010), (0.032, 0.034), (-0.004, 0.034)],
               0.006, BARE, m=tm @ Matrix.Rotation(rad(90), 4, "X") @ Matrix.Translation((0, 0, -0.003)), ch=0.0015,
               holes=[hard.circle(0.005, 8, 0.016, -0.020), hard.circle(0.005, 8, 0.016, 0.020)])
    return fin(b)


def build_halo_swarm():
    """SWARM RACK: twelve small darts with lit noses, two rows of six, standing in steel sockets
    on a carbon rail torn off a launcher."""
    b = core.Builder("aug_halo_swarm")
    C, dd = SWARM_C, SWARM_DIR
    z0, z1 = C.z - 0.066, C.z - 0.044
    hard.cbox(b, (C.x - 0.150, -0.050, z0), (C.x + 0.150, 0.050, z1), CARBON, 0.006)
    for sx in (-1, 1):
        hard.cbox(b, (C.x + sx * 0.153 - 0.007, -0.053, z0 - 0.003), (C.x + sx * 0.153 + 0.007, 0.053, z1 + 0.003), BRASS, 0.003)
    for sg in (1, -1):
        hard.cbox(b, (C.x - 0.138, sg * 0.0500 - 0.0012, z0 + 0.0075), (C.x + 0.138, sg * 0.0500 + 0.0012, z0 + 0.0125), RED, 0.0006)
        for k in range(6):
            rev(b, [(GLOW, [(0.0036, 0.0495), (0.0036, 0.0512), (0, 0.0516)])], V((C.x - 0.115 + k * 0.046, 0, z1 - 0.0045)), Y * sg, 6, X)
    fin_pl = [(0.0, 0.0030), (0.0, 0.0210), (0.017, 0.0135), (0.025, 0.0040)]
    for k in range(6):
        for sg in (1, -1):
            p = V((C.x - 0.115 + k * 0.046 - 0.006, sg * 0.026, z1 - 0.004))
            hard.ring(b, p, dd, 0.0100, 0.0168, 0.013, BARE, seg=8, ch=0.002, ref=Y)
            q = p + dd * 0.004
            rev(b, [(CARBON, [(0, 0.0), (0.0065, 0.0), (0.0085, 0.010)]),
                    (WHITE, [(0.0085, 0.010), (0.0118, 0.030), (0.0118, 0.060)]),
                    (RED, [(0.0118, 0.060), (0.0122, 0.0605), (0.0122, 0.068), (0.0118, 0.0685)]),
                    (GLOW, [(0.0118, 0.0685), (0.0100, 0.084), (0.0055, 0.096), (0, 0.101)])], q, dd, 8, Y)
            for ax in (X, Y):
                side = (ax - dd * ax.dot(dd)).normalized()
                for s2 in (1, -1):
                    fm = core.frame_matrix(dd, side * s2, dd.cross(side * s2), q + dd * 0.014 - dd.cross(side * s2) * 0.001)
                    hard.plate(b, fin_pl, 0.002, CARBON, m=fm, ch=0.0006)
    # keel: the launcher's old mounting rail, snapped off short, and two ripped lugs
    hard.cbox(b, (C.x - 0.120, -0.008, z0 - 0.026), (C.x + 0.092, 0.008, z0 + 0.002), STEEL, 0.003)
    for x in (-0.09, -0.03, 0.03):
        hard.cyl(b, V((C.x + x, -0.0105, z0 - 0.013)), V((C.x + x, 0.0105, z0 - 0.013)), 0.0062, BARE, 8, ch=0.0012)
    for sx in (-1, 1):
        lug = [(0.0, 0.0), (0.030, 0.0), (0.034, -0.016), (0.020, -0.030), (0.012, -0.020), (0.0, -0.026)]
        hard.plate(b, sxz([(C.x + sx * 0.118 + (x - 0.016), z0 + 0.002 + z) for x, z in lug], 1), 0.006, BARE, m=side_m(1, 0.030), ch=0.0015,
                   holes=[hard.circle(0.0048, 8, C.x + sx * 0.118, -(z0 - 0.012))])
        hard.plate(b, sxz([(C.x + sx * 0.118 + (x - 0.016), z0 + 0.002 + z) for x, z in lug], -1), 0.006, BARE, m=side_m(-1, 0.030), ch=0.0015,
                   holes=[hard.circle(0.0048, 8, C.x + sx * 0.118, (z0 - 0.012))])
    return fin(b)


# ----------------------------------------------------------------------------------------------
# the hub: the workbench behind the menus (world space)
# ----------------------------------------------------------------------------------------------
HUB_HOVER = V((0, 0, 1.30))        # where the robot's core floats over the stand


def build_hub_stand():
    """The cradle: a concrete plinth with hazard dashes, a machine base with a ring of lamp
    round its riser, a steel deck with a projector dish in the middle, four green clamp arms
    standing open on the diagonals, cable runs between junction boxes and an umbilical to the floor."""
    b = core.Builder("hub_stand")
    rev(b, [(CONCRETE, [(0, 0.0), (1.20, 0.0), (1.20, 0.055), (1.165, 0.09), (1.02, 0.09)]),
            (DARK, [(1.02, 0.09), (1.02, 0.105), (0.985, 0.115), (0.985, 0.125)]),
            (LAMP, [(0.985, 0.125), (0.972, 0.131), (0.972, 0.169), (0.985, 0.175)]),
            (DARK, [(0.985, 0.175), (0.985, 0.200), (0.965, 0.220), (0.93, 0.220)]),
            (STEEL, [(0.93, 0.220), (0.52, 0.220)]),
            (BRASS, [(0.52, 0.220), (0.52, 0.240), (0.50, 0.250), (0.46, 0.250), (0.44, 0.240)]),
            (CARBON, [(0.44, 0.240), (0.40, 0.200), (0.30, 0.185), (0.30, 0.196), (0.20, 0.185), (0.20, 0.196), (0.13, 0.185)]),
            (BRASS, [(0.13, 0.185), (0.13, 0.206), (0.115, 0.213), (0.10, 0.213)]),
            (GLOW, [(0.10, 0.213), (0.07, 0.229), (0, 0.237)])], O, Z, 48, X)
    hard.bolt_circle(b, V((0, 0, 0.250)), Z, 0.48, 12, 0.013, STEEL, phase=pi / 12, kind="rivet")
    for k in range(16):       # hazard dashes painted round the plinth
        a = 2 * pi * k / 16
        hard.arc_solid(b, [(1.035, 0.084), (1.150, 0.084), (1.150, 0.0945), (1.035, 0.0945)], O, Z, a + rad(3), a + rad(13.5), HAZ,
                       seg=3, ref=X)
    mk = marks(b)             # deck ribs with hold-down bolts
    hard.cbox(b, (0.545, -0.026, 0.214), (0.915, 0.026, 0.234), DARK, 0.006)
    for x in (0.585, 0.875):
        hard.rivet(b, V((x, 0, 0.234)), Z, 0.012, BARE, seg=6)
    spin_copies(b, mk, O, Z, 8, phase=rad(0.0))
    # one clamp, then four
    mk = marks(b)
    hard.cbox(b, (0.76, -0.125, 0.085), (1.065, 0.125, 0.345), DARK, 0.022)
    hazard(b, core.frame_matrix(Y, Z, X, (1.065, 0, 0)), -0.105, 0.105, 0.115, 0.315, pitch=0.105, d=0.0, t=0.004, slant=1.0)
    for (x, y) in ((0.79, -0.095), (0.79, 0.095)):
        hard.bolt(b, V((x, y, 0.345)), Z, 0.013, BARE, washer=False)
    for sg in (1, -1):
        lugs = [(0.82, 0.335), (0.98, 0.335), (0.98, 0.42), (0.94, 0.475), (0.86, 0.475), (0.82, 0.42)]
        hard.plate(b, sxz(lugs, sg), 0.035, DARK, m=side_m(sg, 0.078), ch=0.006)
        rev(b, [(STEEL, [(0.058, 0.108), (0.058, 0.128), (0.050, 0.136)]), (BRASS, [(0.050, 0.136), (0.026, 0.136), (0.022, 0.146), (0, 0.148)])],
            V((0.90, 0, 0.405)), Y * sg, 10, X)
    hard.cyl(b, V((0.90, -0.115, 0.405)), V((0.90, 0.115, 0.405)), 0.050, STEEL, 10)
    arm = rpoly([(0.835, 0.37), (0.965, 0.37), (1.005, 0.64), (0.935, 0.90), (0.80, 1.025), (0.70, 1.00), (0.83, 0.86), (0.885, 0.64)],
                [0.03, 0.03, 0.05, 0.05, 0.03, 0.02, 0.05, 0.05], seg=2)
    hard.plate(b, sxz(arm, 1), 0.140, GREEN, m=side_m(1, -0.070), ch=0.010,
               holes=[[(x, -z) for x, z in hard.circle(0.034, 8, 0.935, 0.60)], [(x, -z) for x, z in hard.circle(0.028, 8, 0.895, 0.80)]])
    for sg in (1, -1):
        for (x, z) in ((0.965, 0.72), (0.80, 0.975)):
            hard.rivet(b, V((x, sg * 0.070, z)), Y * sg, 0.012, BARE, seg=6)
    jaw = rpoly([(0.80, 1.05), (0.68, 1.085), (0.575, 1.01), (0.595, 0.955), (0.68, 1.01), (0.78, 0.975)], [0.02, 0.03, 0.015, 0.012, 0.03, 0.02], seg=2)
    hard.plate(b, sxz(jaw, 1), 0.190, DARK, m=side_m(1, -0.095), ch=0.008)
    beam(b, V((0.596, 0, 0.948)), V((0.676, 0, 1.000)), 0.170, 0.022, RUBBER, 0.006, up=Z)
    # the ram that opens it
    A, B = V((1.045, 0, 0.36)), V((1.040, 0, 0.72))
    rev(b, [(DARK, [(0, 0.0), (0.032, 0.0), (0.032, 0.205)]), (BRASS, [(0.032, 0.205), (0.038, 0.208), (0.038, 0.222), (0.016, 0.226)]),
            (STEEL, [(0.016, 0.226), (0.016, 0.36), (0, 0.36)])], A, B - A, 10, Y)
    hard.cyl(b, B - Y * 0.045, B + Y * 0.045, 0.024, BARE, 8)
    hard.cbox(b, (0.975, -0.036, 0.685), (1.060, 0.036, 0.755), GREEN, 0.010)
    for v in new_geom(b, mk)[0]:          # keep the open jaws below the hovering robot (its tail ends at z = 0.90)
        if v.co.z > 0.47:
            v.co.z = 0.47 + (v.co.z - 0.47) * 0.72
    spin_copies(b, mk, O, Z, 4, phase=rad(45.0))
    # cable runs round the plinth between junction boxes, pilot lamps on the boxes
    for a0 in (56.0, 236.0):
        pts = [V((1.092 * cos(rad(a)), 1.092 * sin(rad(a)), 0.115 + 0.004 * sin(rad(a * 9)))) for a in range(int(a0), int(a0) + 69, 4)]
        b.tube(pts, 0.022, RUBBER, sides=6)
        pts = [V((1.050 * cos(rad(a)), 1.050 * sin(rad(a)), 0.108)) for a in range(int(a0) + 2, int(a0) + 67, 4)]
        b.tube(pts, 0.013, RED, sides=5)
        for a in (a0, a0 + 68):
            jm = Matrix.Rotation(rad(a), 4, "Z") @ Matrix.Translation((1.085, 0, 0.09))
            hard.cbox(b, (-0.055, -0.060, -0.004), (0.055, 0.060, 0.085), DARK, 0.010, m=jm)
            hard.cbox(b, (-0.045, -0.050, 0.085), (0.045, 0.050, 0.093), STEEL, 0.003, m=jm)
            for (x, y) in ((-0.033, -0.038), (0.033, 0.038), (-0.033, 0.038), (0.033, -0.038)):
                hard.bolt(b, jm @ V((x, y, 0.093)), Z, 0.006, BRASS, washer=False)
            rev(b, [(BRASS, [(0.014, 0.093), (0.014, 0.099), (0.010, 0.101)]), (LAMP, [(0.010, 0.101), (0.006, 0.107), (0, 0.109)])],
                jm @ V((0, 0, 0)) - Z * 0.0, Z, 10, X)
    # the umbilical: out of the dish, across the deck, over the edge and away along the floor
    um = [(0.40, 0.205), (0.47, 0.262), (0.60, 0.250), (0.80, 0.248), (0.97, 0.245), (1.03, 0.16), (1.10, 0.125), (1.19, 0.105),
          (1.235, 0.055), (1.27, 0.034)]
    ua = rad(196.0)
    pts = [V((r * cos(ua + 0.05 * sin(i * 1.3)), r * sin(ua + 0.05 * sin(i * 1.3)), z)) for i, (r, z) in enumerate(um)]
    pts.append(V((1.29 * cos(ua + 0.10), 1.29 * sin(ua + 0.10), 0.034)))
    pts.append(V((1.27 * cos(ua + 0.24), 1.27 * sin(ua + 0.24), 0.034)))
    cable(b, pts, 0.030, RUBBER, sides=7, per=3)
    hard.ring(b, pts[1], (pts[2] - pts[0]).normalized(), 0.02, 0.040, 0.05, BRASS, seg=12, ch=0.006, z0=-0.025)
    return fin(b, 46.0)


ARM_S, ARM_E, ARM_W = V((0, 0, 0.62)), V((-0.30, 0, 1.38)), V((0.42, 0, 1.86))
ARM_HD = V((0.55, 0, -0.835)).normalized()
ARM_TIP = V((ARM_W.x, 0.056, ARM_W.z)) + ARM_HD * 0.35


def build_hub_arm():
    """A hazard-yellow tool arm, 2 m tall, of the same family as the cutter the robot carries:
    bolted pedestal, shoulder yoke, slotted upper arm with its ram, drilled forearm with a
    counterweight, and a welding head with a work lamp. Hoses all the way up."""
    b = core.Builder("hub_arm")
    S, E, W, hd = ARM_S, ARM_E, ARM_W, ARM_HD
    rev(b, [(DARK, [(0, 0), (0.30, 0), (0.30, 0.03), (0.27, 0.06), (0.19, 0.06)]),
            (HAZ, [(0.19, 0.06), (0.165, 0.10), (0.150, 0.36)]),
            (DARK, [(0.150, 0.36), (0.185, 0.38), (0.185, 0.455), (0.155, 0.475), (0, 0.475)])], O, Z, 28, X)
    hard.bolt_circle(b, V((0, 0, 0.06)), Z, 0.232, 8, 0.015, BARE, phase=pi / 8)
    for q, nq in around(O, Z, X, 0.185, 0.4175, 10):
        hard.rivet(b, q, nq, 0.010, BARE, seg=8)
    for sg in (1, -1):
        yoke = rpoly([(-0.115, 0.44), (0.115, 0.44), (0.115, 0.62), (0.08, 0.715), (0.0, 0.745), (-0.08, 0.715), (-0.115, 0.62)], 0.03)
        hard.plate(b, sxz(yoke, sg), 0.040, DARK, m=side_m(sg, 0.105), ch=0.008)
        rev(b, [(STEEL, [(0.062, 0.145), (0.062, 0.160), (0.054, 0.168)]), (BRASS, [(0.054, 0.168), (0.03, 0.168), (0.026, 0.180), (0, 0.182)])],
            S, Y * sg, 16, X)
        hard.bolt_circle(b, S + Y * (sg * 0.145), Y * sg, 0.088, 6, 0.008, BARE, ref=X)
    hard.cyl(b, S - Y * 0.11, S + Y * 0.11, 0.048, STEEL, 14)

    def link(a, c, y0, t, r0, r1, holes, tail=0.0):
        d = (c - a)
        L = d.length
        d.normalize()
        lm = core.frame_matrix(d, Y.cross(d), Y, V((a.x, y0, a.z)))
        out = link_outline(L, r0, r1, 8)
        hard.plate(b, out, t, HAZ, m=lm, ch=0.010, holes=holes(L))
        return lm, L, d

    lm, L, d1 = link(S, E, -0.100, 0.098, 0.105, 0.085,
                     lambda L: [hard.rrect(0.18, -0.034, 0.36, 0.034, 0.03, 4), hard.rrect(0.44, -0.028, 0.62, 0.028, 0.025, 4)])
    hard.cbox(b, (0.385, -0.094, -0.004), (0.415, 0.094, 0.102), CARBON, 0.004, m=lm)
    for (u, v) in ((0.13, 0.07), (0.13, -0.07), (0.68, 0.058), (0.68, -0.058)):
        hard.rivet(b, lm @ V((u, v, 0.098)), Y, 0.011, BARE, seg=8)
    fm_, Lf, d2 = link(E, W, 0.010, 0.092, 0.085, 0.062,
                       lambda L: [hard.circle(0.036, 12, 0.22, 0), hard.circle(0.032, 12, 0.40, 0), hard.circle(0.028, 12, 0.57, 0)])
    for u in (0.66, 0.70):
        hw = lerp(0.085, 0.062, u / Lf) + 0.004
        hard.cbox(b, (u, -hw, -0.004), (u + 0.022, hw, 0.096), CARBON, 0.003, m=fm_)
    for k in range(5):        # stencilled stock number
        hard.cbox(b, (0.085 + k * 0.022, 0.040, 0.0895), (0.098 + k * 0.022, 0.066, 0.0945), WHITE, 0.001, m=fm_)
    # elbow and wrist pins, the forearm's counterweight tail
    hard.cyl(b, E - Y * 0.118, E + Y * 0.118, 0.040, STEEL, 14)
    for sg in (1, -1):
        rev(b, [(DARK, [(0.066, 0.104), (0.066, 0.118), (0.058, 0.126)]), (BRASS, [(0.058, 0.126), (0.03, 0.126), (0.026, 0.138), (0, 0.140)])],
            E, Y * sg, 16, X)
    hard.cbox(b, (-0.235, -0.060, 0.004), (-0.070, 0.060, 0.098), DARK, 0.014, m=fm_)
    for (u, v) in ((-0.20, 0.035), (-0.20, -0.035), (-0.11, 0.035), (-0.11, -0.035)):
        hard.bolt(b, fm_ @ V((u, v, 0.098)), Y, 0.010, BARE)
    Wc = V((W.x, 0.056, W.z))
    hard.cyl(b, V((W.x, -0.004, W.z)), V((W.x, 0.118, W.z)), 0.052, DARK, 14, ch=0.006)
    rev(b, [(BRASS, [(0.03, 0.118), (0.03, 0.128), (0.02, 0.132), (0, 0.133)])], V((W.x, 0, W.z)), Y, 12, X)
    # upper-arm ram, camera side of the yoke
    A = V((0.125, 0.052, 0.50))
    B = S.lerp(E, 0.52) + V((0.105, 0.052, 0.042))
    hard.cyl(b, A, A.lerp(B, 0.6), 0.034, DARK, 14, ch=0.006)
    hard.ring(b, A.lerp(B, 0.58), (B - A).normalized(), 0.02, 0.040, 0.022, BRASS, seg=14, ch=0.004)
    hard.cyl(b, A.lerp(B, 0.6), B, 0.017, STEEL, 10)
    for q in (A, B):
        hard.cyl(b, q - Y * 0.050, q + Y * 0.050, 0.026, BARE, 10, ch=0.004)
    beam(b, B - Y * 0.035, S.lerp(E, 0.52) + V((0.0, 0.017, 0.0)), 0.05, 0.06, HAZ, 0.008, up=Y)
    hard.cbox(b, (0.07, 0.012, 0.44), (0.17, 0.092, 0.53), DARK, 0.012)
    # the welding head
    rev(b, [(DARK, [(0, 0.015), (0.056, 0.015), (0.056, 0.160)]),
            (STEEL, [(0.056, 0.160), (0.062, 0.166), (0.062, 0.186), (0.046, 0.200)]),
            (BRASS, [(0.046, 0.200), (0.028, 0.268), (0.022, 0.274)]),
            (CARBON, [(0.022, 0.274), (0.016, 0.330), (0.0105, 0.330)]),
            (GLOW, [(0.0105, 0.330), (0.0065, 0.344), (0, 0.350)])], Wc, hd, 16, Y)
    for hh in (0.05, 0.085, 0.12):
        hard.ring(b, Wc + hd * hh, hd, 0.05, 0.0605, 0.012, CARBON, seg=16, ch=0.003, ref=Y)
    side = hd.cross(Y).normalized()
    lp = Wc + hd * 0.15 + side * 0.085
    beam(b, Wc + hd * 0.11 + side * 0.05, lp, 0.03, 0.03, DARK, 0.006, up=Y)
    rev(b, [(DARK, [(0, -0.026), (0.038, -0.026), (0.046, 0.03), (0.046, 0.045), (0.040, 0.045)]),
            (LAMP, [(0.040, 0.045), (0.036, 0.038), (0, 0.036)])], lp, hd, 14, Y)
    # hoses: a fat black one and a red gas line, from the pedestal up the back of the arm to the head
    back = V((-d1.z, 0, d1.x)) * -1.0
    if back.x > 0:
        back = -back
    for (rr, mat, yy, off) in ((0.018, RUBBER, -0.035, 0.0), (0.011, RED, -0.070, 0.02)):
        pts = [V((-0.15, yy, 0.40)), V((-0.26, yy, 0.52)), S.lerp(E, 0.25) + back * (0.16 + off) + Y * yy,
               S.lerp(E, 0.65) + back * (0.13 + off) + Y * yy, E + V((-0.115 - off, yy, 0.03)), E + V((-0.06, yy + 0.05, 0.135 + off)),
               E.lerp(W, 0.3) + V((-0.03, 0.056, 0.115 + off)), E.lerp(W, 0.75) + V((-0.02, 0.056, 0.10 + off)),
               Wc + V((-0.03, 0.0, 0.075 + off)), Wc + hd * 0.06 - side * (0.058 + off * 0.3)]
        cable(b, pts, rr, mat, sides=8, per=4)
    hard.cyl(b, V((-0.165, -0.035, 0.385)), V((-0.135, -0.035, 0.42)), 0.026, BRASS, 10, ch=0.004)
    for t_ in (0.3, 0.7):
        q = E.lerp(W, t_) + V((-0.025, 0.056, 0.095))
        hard.cbox_c(b, (0, 0, 0), (0.05, 0.07, 0.035), STEEL, 0.006, m=aim(q, d2, up=Y.cross(d2)))
    return fin(b, 46.0)


def build_hub_wall():
    """A 4 x 4 m tool wall: a green pegboard hung with spare robot parts, tools and cables, a shelf
    with spare enamel domes, a bay with two gas bottles, a red-drawered cabinet and a strip light
    under a hood."""
    from kit.panel import Block
    b = core.Builder("hub_wall")
    blk = Block(b, (0, -0.6, 0), (4, 0, 4), ch=0.03, bevel=0.07)
    f = blk["+y"]
    BD = 0.09
    f.recess(0.25, 2.55, 1.22, 3.42, BD, GREEN, 0.04)        # pegboard
    f.recess(0.25, 2.55, 0.22, 0.98, 0.36, None, 0.06)       # bottle bay
    f.recess(2.78, 3.75, 0.22, 3.42, 0.10, None, 0.05)       # cabinet bay
    f.recess(0.35, 3.65, 3.59, 3.73, 0.07, LAMP, 0.03)       # strip light
    blk.build()
    # hood and end brackets over the strip light
    f.box(0.25, 3.75, 3.755, 3.84, -0.02, 0.17, DARK, 0.02)
    for u in (0.29, 2.0, 3.71):
        f.box(u - 0.03, u + 0.03, 3.56, 3.80, -0.01, 0.10, STEEL, 0.008)
    # peg holes
    for i in range(13):
        for j in range(12):
            p = f.P(0.40 + i * 0.1705, 1.36 + j * 0.1775, -BD)
            hard.lathe(b, [(0.021, -0.006), (0.021, 0.003), (0, 0.003)], p, Y, RUBBER, 5)
    yb = -BD            # the board's plane

    def hook(u, v, n=0.075):
        b.tube([V((u, yb - 0.01, v)), V((u, yb + n, v)), V((u, yb + n + 0.006, v + 0.032))], 0.011, BRASS, sides=5)

    # a spare fin and a spare halo ring, exactly the robot's
    hp, bn, s_, c_ = rb.fin_frame(1)
    for (pu, pv, ang) in ((0.80, 3.08, -46.0),):
        mk = marks(b)
        rb.add_fin(b, 1)
        s2 = V((cos(rad(ang)), 0, sin(rad(ang))))
        M = core.frame_matrix(s2, Y.cross(s2), Y, V((pu, yb + 0.004, pv))) @ core.frame_matrix(s_, c_, bn, hp).inverted()
        xform(b, mk, M)
        hook(pu, pv + 0.004, 0.05)
    mk = marks(b)
    rb.add_ring(b)
    q = rb.HEAD.rotation_difference(Y).to_matrix().to_4x4()
    xform(b, mk, Matrix.Translation(V((1.50, yb + 0.022, 2.90))) @ q @ Matrix.Translation(-(rb.TAIL * rb.RING_U)))
    hook(1.50, 2.90 + 0.127, 0.06)
    # two wrenches, a hammer
    def wrench(u, v, L, w, mat=STEEL):
        o = [(-w, 0), (w, 0), (w, L * 0.72), (w * 2.3, L * 0.84), (w * 2.3, L), (w, L), (w, L * 0.88), (-w, L * 0.88), (-w, L),
             (-w * 2.3, L), (-w * 2.3, L * 0.84), (-w, L * 0.72)]
        hard.plate(b, [(x, -(z - L)) for x, z in o], 0.016, mat, m=side_m(1, yb + 0.012, V((u, 0, v))), ch=0.004,
                   holes=[[(x, y) for x, y in hard.circle(w * 0.55, 8, 0, L - w * 1.6)]])
        hook(u, v - L + w * 1.6 + 0.004, 0.05)

    wrench(2.02, 3.22, 0.62, 0.032)
    wrench(2.22, 3.22, 0.46, 0.026, BARE)
    hard.cyl(b, V((2.40, yb + 0.03, 2.62)), V((2.40, yb + 0.03, 3.16)), 0.017, RUST, 8, ch=0.003)      # hammer handle
    hard.cbox(b, (2.33, yb + 0.004, 3.14), (2.47, yb + 0.062, 3.24), STEEL, 0.012)
    hook(2.37, 3.115, 0.07)
    hook(2.43, 3.115, 0.07)
    # a coil of cable and three hanging leads with brass plugs
    for k in range(3):
        rr = 0.20 - 0.004 * k
        pts = [V((0.72 + rr * cos(2 * pi * i / 20), yb + 0.03 + 0.036 * k, 2.02 + rr * sin(2 * pi * i / 20) - 0.01 * k)) for i in range(20)]
        b.tube(pts + [pts[0]], 0.024, RUBBER, sides=5, caps=False)
    hook(0.72, 2.235, 0.16)
    for (u0, u1, drop, mat, rr) in ((1.22, 1.72, 0.62, RUBBER, 0.015), (1.50, 2.10, 0.86, RED, 0.011), (1.86, 2.36, 0.48, RUBBER, 0.013)):
        v0 = 2.48
        pts = [V((lerp(u0, u1, t), yb + 0.045, v0 - drop * 4 * t * (1 - t))) for t in [i / 10 for i in range(11)]]
        pts = [V((u0, yb + 0.045, v0 + 0.02))] + pts + [V((u1 + 0.004, yb + 0.045, v0 - 0.16)), V((u1 + 0.004, yb + 0.045, v0 - 0.30))]
        b.tube(pts, rr, mat, sides=5)
        hard.cyl(b, pts[-1] - Z * 0.07, pts[-1], rr * 1.7, BRASS, 6)
        hook(u0, v0 + 0.03, 0.07)
        hook(u1, v0 + 0.03, 0.07)
    # the shelf, on brackets, with two spare enamel domes and a jar of bolts
    f.box(0.25, 2.55, 1.03, 1.085, -0.03, 0.26, STEEL, 0.012)
    for u in (0.45, 1.40, 2.35):
        br = [(0.0, 0.0), (0.22, 0.0), (0.22, -0.03), (0.03, -0.22), (0.0, -0.22)]
        hard.plate(b, [(y, -z) for y, z in br], 0.02, DARK, m=core.frame_matrix(Y, -Z, X, V((u - 0.01, 0.0, 1.03))), ch=0.004)
    for (u, mat, r) in ((0.62, CREAM, 0.205), (1.16, CREAM, 0.205)):
        dome = [(r * cos(a), r * sin(a)) for a in [pi / 2 * k / 6 for k in range(7)]]
        dome[-1] = (0.0, r)
        rev(b, [(DARK, [(r - 0.02, 0.0), (r, 0.0)]), (mat, dome)], V((u, 0.115, 1.085)), Z, 18, X)
        hard.lathe(b, [(0.024, r - 0.004), (0.024, r + 0.012), (0.018, r + 0.018), (0, r + 0.018)], V((u, 0.115, 1.085)), Z, BRASS, 10)
    rev(b, [(GLASS, [(0, 0), (0.065, 0), (0.065, 0.13), (0.05, 0.15)]), (BRASS, [(0.05, 0.15), (0.055, 0.155), (0.055, 0.18), (0, 0.18)])],
        V((1.72, 0.12, 1.085)), Z, 14, X)
    hard.cbox(b, (1.95, 0.02, 1.085), (2.40, 0.22, 1.26), RED, 0.015)            # a toolbox
    hard.cbox(b, (1.94, 0.012, 1.215), (2.41, 0.228, 1.235), DARK, 0.006)
    b.tube([V((2.07, 0.12, 1.26)), V((2.07, 0.12, 1.31)), V((2.28, 0.12, 1.31)), V((2.28, 0.12, 1.26))], 0.011, STEEL, sides=6)
    # gas bottles in the bay, a strap across them, a breaker box beside
    for (u, r, h, mat) in ((0.52, 0.115, 0.56, GREEN), (0.82, 0.095, 0.48, RED)):
        rev(b, [(mat, [(0, 0.0), (r, 0.0), (r, h), (r * 0.82, h + 0.07), (r * 0.36, h + 0.11), (r * 0.36, h + 0.13)]),
                (BRASS, [(r * 0.36, h + 0.13), (r * 0.48, h + 0.14), (r * 0.48, h + 0.165), (r * 0.2, h + 0.18), (0, h + 0.18)])],
            V((u, -0.215, 0.22)), Z, 14, X)
        hard.ring(b, V((u, -0.215, 0.22 + h * 0.55)), Z, r - 0.004, r + 0.006, 0.05, WHITE, seg=14, ref=X)
    f.box(0.30, 1.05, 0.60, 0.645, -0.085, -0.065, STEEL, 0.006)
    f.box(1.30, 1.95, 0.36, 0.86, -0.36, -0.20, DARK, 0.02)
    f.box(1.36, 1.60, 0.44, 0.78, -0.21, -0.185, STEEL, 0.006)
    for k in range(4):
        f.box(1.68 + (k % 2) * 0.12, 1.76 + (k % 2) * 0.12, 0.47 + (k // 2) * 0.17, 0.57 + (k // 2) * 0.17, -0.21, -0.18,
              RED if k == 1 else CARBON, 0.008)
    hard.lathe(b, [(0.022, 0.0), (0.022, 0.012), (0, 0.016)], f.P(1.48, 0.70, -0.186), Y, LAMP, 10)
    f.tube([(1.62, 0.86, -0.28), (1.62, 0.99, -0.28)], 0.03, STEEL, sides=10)
    cable(b, [V((2.10, -0.30, 0.24)), V((2.20, -0.20, 0.30)), V((2.36, -0.24, 0.26)), V((2.44, -0.30, 0.42)), V((2.40, -0.33, 0.80))],
          0.024, RUBBER, sides=7)
    # the cabinet: dark carcass, eight rows of red drawers (the top two rows split), steel pulls, brass label frames
    f.box(2.83, 3.70, 0.25, 3.39, -0.11, 0.06, DARK, 0.02)
    rows = 8
    for r_ in range(rows):
        v0 = 0.30 + r_ * 0.38
        cols = ((2.88, 3.255), (3.275, 3.65)) if r_ >= rows - 2 else ((2.88, 3.65),)
        for (u0, u1) in cols:
            f.box(u0, u1, v0, v0 + 0.345, 0.05, 0.088, RED, 0.012)
            uc, vc = (u0 + u1) / 2, v0 + 0.23
            hw = (u1 - u0) * 0.28
            f.tube([(uc - hw, vc, 0.085), (uc - hw, vc, 0.125), (uc + hw, vc, 0.125), (uc + hw, vc, 0.085)], 0.011, STEEL, sides=6)
            f.box(uc - 0.07, uc + 0.07, v0 + 0.06, v0 + 0.13, 0.085, 0.094, BRASS, 0.003)
            b.box(f.P(uc - 0.058, v0 + 0.072, 0.090), f.P(uc + 0.058, v0 + 0.118, 0.0975), WHITE, uv="box")
    # conduit up the middle to the light, frame rivets
    f.tube([(2.665, 0.10, 0.035), (2.665, 3.66, 0.035)], 0.030, STEEL, sides=10)
    for v in (0.5, 1.5, 2.5, 3.4):
        f.box(2.62, 2.71, v - 0.03, v + 0.03, -0.01, 0.075, DARK, 0.008)
    for v in (0.11, 3.50, 3.90):
        for k in range(9):
            hard.rivet(b, f.P(0.15 + k * 0.4625, v, 0.0), Y, 0.022, BARE, seg=6)
    for u in (0.12, 3.88):
        for k in range(6):
            hard.rivet(b, f.P(u, 0.55 + k * 0.52, 0.0), Y, 0.022, BARE, seg=6)
    return fin(b, 50.0)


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
        if deep:      # buried feet and brow ends are meant to sink in; more than a few is a part through the shell
            msg = "%s: %d vertices more than 22 mm inside the body (worst %.0f mm)" % (n_, deep, worst * 1000)
            if deep > 12:
                problems.append(msg)
            else:
                print("[clash] note (buried mount)", msg)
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


def backface_check(args, objs):
    """Unreal culls back faces and Cycles does not, so a flipped face is invisible here and a hole
    there. Renders every asset from six sides with back faces in pure red and counts red pixels."""
    mat = bpy.data.materials.new("PvBackface")
    mat.use_nodes = True
    nt = mat.node_tree
    nt.nodes.clear()
    out = nt.nodes.new("ShaderNodeOutputMaterial")
    em_ = nt.nodes.new("ShaderNodeEmission")
    geo = nt.nodes.new("ShaderNodeNewGeometry")
    mix = nt.nodes.new("ShaderNodeMix")
    mix.data_type = "RGBA"
    mix.inputs[6].default_value = (0.0, 0.05, 0.0, 1)
    mix.inputs[7].default_value = (1.0, 0.0, 0.0, 1)
    nt.links.new(geo.outputs["Backfacing"], mix.inputs[0])
    nt.links.new(mix.outputs[2], em_.inputs[0])
    nt.links.new(em_.outputs[0], out.inputs[0])
    sc = preview._scene(args)
    sc.cycles.samples = 1
    sc.cycles.use_denoising = False
    sc.view_settings.view_transform = "Standard"
    sc.view_settings.look = "None"
    sc.render.image_settings.file_format = "PNG"
    sc.render.resolution_x, sc.render.resolution_y = 480, 480
    preview._world(False)
    tmp = os.path.join(args.out, "previews", "_backface.png")
    bad = 0
    occluder = None            # the robot's body hides the open undersides of plating and feet, as it does in the game
    if any(n in ROBOT_SPACE for n in objs):
        b = core.Builder("ref_occluder")
        rb.add_body(b)
        occluder = core.finalize(b, sharp_angle=42.0, weld=1e-5)
        black = bpy.data.materials.new("PvBlack")
        black.use_nodes = True
        black.node_tree.nodes.clear()
        o_ = black.node_tree.nodes.new("ShaderNodeOutputMaterial")
        e_ = black.node_tree.nodes.new("ShaderNodeEmission")
        e_.inputs[0].default_value = (0, 0, 0.02, 1)
        black.node_tree.links.new(e_.outputs[0], o_.inputs[0])
        for k in range(len(occluder.data.materials)):
            occluder.data.materials[k] = black
    for name, o in objs.items():
        for k in range(len(o.data.materials)):
            o.data.materials[k] = mat
        for x in sc.objects:
            x.hide_render = x.name != name and not (occluder is not None and name in ROBOT_SPACE and x.name == occluder.name)
        worst = 0
        for az, el in ((0, 10), (90, 10), (180, 10), (270, 10), (40, 70), (220, -70)):
            preview._camera([o], az, el, 60.0, 0.9, aspect=1.0)
            sc.render.filepath = tmp
            bpy.ops.render.render(write_still=True)
            img = bpy.data.images.load(tmp)
            px = list(img.pixels)
            red = sum(1 for i in range(0, len(px), 4) if px[i] > 0.5 and px[i + 1] < 0.2)
            bpy.data.images.remove(img)
            if red > worst:
                worst = red
                if red > 40:
                    os.replace(tmp, os.path.join(args.out, "previews", "_backface_%s.png" % name))
        print("[backface] %-20s worst view: %d red pixels of %d" % (name, worst, 480 * 480))
        bad += worst > 40
    if os.path.exists(tmp):
        os.remove(tmp)
    print("[backface] %d assets show back faces" % bad)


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
    s["aug_plate_scrap"] = (build_plate_scrap, "augment", ORIGIN_BODY,
                            "SCRAP PLATE. Flat, mismatched plates (Hull_Rust, Hull_Green, Steel_Brushed) that do not "
                            "follow the bulb, on standoff bolts with one bolt always missing: two shields a side that face "
                            "the camera round the porthole (y +-0.156..0.168), napes, a crooked door skin with a strip of "
                            "somebody else's hazard stripes across the back, a rump plate and a bib, patches on patches. Rubber straps with steel buckles over both shoulders and round the "
                            "back of the head; the brow is a bent strip of Hazard_Paint.", {})
    s["aug_plate_bulwark"] = (build_plate_bulwark, "augment", ORIGIN_BODY,
                              "BULWARK PLATE. Furnace doors cut to fit: 27-32 mm Hull_Dark slabs that follow the bulb over "
                              "the cheeks, shoulders, napes, back, rump and bib, with 16 mm steel rivets; strap hinges "
                              "and a firebox grille on the back door; a slab visor over the eye with a steel wear strip. "
                              "Adds about 3 cm all round and 4 cm of brow.", {})
    s["aug_plate_mirror"] = (build_plate_mirror, "augment", ORIGIN_BODY,
                             "MIRROR PLATE. The same zones as the other platings in Chrome: every panel is a field of flat "
                             "diamond facets with hard edges, held by brass bolts, and a five-pane chrome visor with a "
                             "brass edge.", {})
    s["aug_core_arc"] = (build_core_arc, "augment", ORIGIN_BODY,
                         "ARC CORE. Over each porthole, on six standoffs from the bezel: a laminated stator ring with six "
                         "Enamel_Red windings and brass clamps, a ring of light inside it and three brass electrodes on "
                         "white insulators holding a lens of light over the middle (both Emissive_Core), and a fat lead "
                         "into the foot of the bezel. It stands 6 cm proud of the bezels (|y| up to 0.26) and stays inside "
                         "radius 0.142 of the Y axis; robot_core keeps pulsing behind it.",
                         dict(attach={"light_l": [0, 0.24, 0], "light_r": [0, -0.24, 0]}))
    ORIGIN_GUN = "center of the pod, like gun_orb; the muzzle points +X (not robot space)"
    s["aug_emit_scatter"] = (build_emit_scatter, "augment", ORIGIN_GUN,
                             "SCATTER EMITTER, replaces gun_orb. Three bell-mouthed steel barrels fanned -24/0/+24 degrees in "
                             "the XZ plane out of a slab breech (Hull_Dark) with steel cheek plates wearing hazard stripes, "
                             "a bolted yoke across the barrels, cooling ribs, a rubber recoil buffer and a feed hose. "
                             "Emissive_Core: the three throats and three status lenses a side. Rotate about Y to aim; "
                             "`muzzle` is the middle barrel, `muzzles` all three with `muzzle_dirs`.",
                             dict(muzzle=[0.17, 0.0, 0.0], forward=[1, 0, 0], aim_axis=[0, 1, 0],
                                  muzzles=[r3(SCAT_O + V((cos(rad(a)), 0, sin(rad(a)))) * SCAT_LEN) for a in SCAT_ANG],
                                  muzzle_dirs=[r3(V((cos(rad(a)), 0, sin(rad(a))))) for a in SCAT_ANG],
                                  attach={"light": [0.17, 0.0, 0.0]}))
    s["aug_emit_lance"] = (build_emit_lance, "augment", ORIGIN_GUN + "; the origin is on the barrel axis at the front of the receiver",
                           "LANCE EMITTER, replaces gun_orb. 0.52 m long: a thin steel barrel through four brass charge rings "
                           "that shrink toward the muzzle (Emissive_Core on their inner faces, three ceramic standoffs each, "
                           "two steel rails), a brass needle with a point of light, a carbon receiver under a white "
                           "instrument cover with dials, and a Crystal rod slung underneath. `charge_rings` are the ring "
                           "centers along X, back to front: light them in turn while it charges.",
                           dict(muzzle=r3(LANCE_MUZ), forward=[1, 0, 0], aim_axis=[0, 1, 0],
                                charge_rings=[[x, 0.0, 0.0] for x, _ in LANCE_RINGS], attach={"light": r3(LANCE_MUZ)}))
    s["aug_halo_nova"] = (build_halo_nova, "augment", ORIGIN_BODY,
                          "NOVA HALO. A 0.31 m sunburst behind the head, facing the camera (ring in the XZ plane): ten ribbed capacitors (Paint_White insulators, "
                          "Carbon cans, one replaced in Enamel_Red) standing out from a brass bus ring between two steel "
                          "hoops, a cut lead hanging off it. Emissive_Core: the inner face of the bus and a band on every "
                          "can, and a line on both faces of the bus. `center` and `axis` give its place and the way the ring faces.",
                          dict(center=r3(NOVA_C), axis=r3(NOVA_N), radius=0.157))
    s["aug_halo_overdrive"] = (build_halo_overdrive, "augment", ORIGIN_BODY,
                               "OVERDRIVE COIL. Clockwork behind the tail of the head: a six-turn steel coil caged between "
                               "two skeleton brass bridge plates, on the camera side a spoked balance wheel with timing "
                               "screws over a flat hairspring and an index lever, on the far side a ratchet wheel with its "
                               "click, and the snapped bracket it was torn from. A jewel of light (Emissive_Core) on both "
                               "ends of the arbor. `center`, and `axis` (the arbor, Y) if you want to rock it.",
                               dict(center=r3(OVR_C), axis=[0, 1, 0], radius=0.093))
    s["aug_halo_swarm"] = (build_halo_swarm, "augment", ORIGIN_BODY,
                           "SWARM RACK. Above and behind the rotor: a carbon rail with brass ends and a snapped steel keel "
                           "carrying twelve white darts with red bands and lit noses (Emissive_Core) in steel sockets, two "
                           "rows of six, leaning 20 degrees forward. `darts` are the twelve nose tips, `dart_dir` the way "
                           "they point: spawn the real darts there.",
                           dict(center=r3(SWARM_C), dart_dir=r3(SWARM_DIR),
                                darts=[r3(V((SWARM_C.x - 0.121 + k * 0.046, sg * 0.026, SWARM_C.z - 0.048)) + SWARM_DIR * 0.105)
                                       for k in range(6) for sg in (1, -1)]))
    s["hub_stand"] = (build_hub_stand, "hub", "floor center",
                      "The workbench cradle, 2.4 m across (the umbilical trails to 2.6): a Concrete plinth with hazard dashes, a "
                      "machine base with a ring of Emissive_Lamp round its riser (z 0.125..0.175, radius 0.97), a steel deck "
                      "with eight ribs and a brass-rimmed projector dish (a small Emissive_Core lens in the middle), four "
                      "Hull_Green clamp arms standing open on the diagonals (jaw tips at radius 0.58, z 0.81..0.91, below the robot's tail), their "
                      "rams, junction boxes with pilot lamps, cable runs and an umbilical. The robot's core floats at "
                      "attach.robot; every augment clears the clamps there.",
                      dict(attach={"robot": r3(HUB_HOVER), "light": [0, 0, 0.30]}, lamp_ring={"radius": 0.972, "z": [0.125, 0.175]},
                           clamp_angles_deg=[45, 135, 225, 315], clamp_tip_radius=0.575))
    s["hub_arm"] = (build_hub_arm, "hub", "center of its base on the floor; it reaches toward +X",
                    "Tool arm, 1.97 m tall: bolted pedestal, shoulder yoke (pin at 0.62 m), slotted Hazard_Paint upper arm "
                    "leaning back to the elbow at (-0.30, 1.38), drilled forearm with a counterweight up to the wrist at "
                    "(0.42, 1.86), a welding head pointing down and forward with a point of Emissive_Core at `tip` and an "
                    "Emissive_Lamp work light beside it, a ram, a black hose and a red gas line. One static mesh: turn it "
                    "about Z so +X points at the robot, about 1.5 m from the stand's center.",
                    dict(tip=r3(ARM_TIP), tip_dir=r3(ARM_HD), attach={"light": r3(ARM_TIP), "work_lamp": r3(V((ARM_W.x, 0.056, ARM_W.z)) + ARM_HD * 0.19)}))
    s["hub_wall"] = (build_hub_wall, "hub", "lower-left corner of the front face: x 0..4, z 0..4, y -0.6..0 (props reach y +0.33); tiles in X",
                     "Tool wall panel, half the size of bg_wall_panel_8x8. A Hull_Green pegboard (x 0.25..2.55, z 1.22..3.42) "
                     "hung with a spare robot fin and a spare halo ring (the robot's own meshes), two wrenches, a hammer, "
                     "a coil of cable and three hanging leads; a steel shelf with two spare enamel domes, a jar and a red "
                     "toolbox; a bay with two gas bottles and a breaker box; a cabinet with ten Enamel_Red drawers; a conduit; "
                     "an Emissive_Lamp strip (x 0.35..3.65, z 3.59..3.73) under a hood.",
                     dict(tile_size_m=[4, 0.6, 4], lamp_strip={"x": [0.35, 3.65], "z": [3.59, 3.73], "y": -0.07},
                          attach={"light": [2.0, 0.3, 3.5]}))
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
    em = {n: o for n, o in objs.items() if n in EMITTERS}
    hub = {n: o for n, o in objs.items() if n in HUB}
    if os.environ.get("SPARK_BACKFACE"):
        backface_check(args, objs)
        return
    for name, o in hub.items():
        kw = {"hub_stand": dict(az=62, el=20, lens=50), "hub_arm": dict(az=74, el=8, lens=60), "hub_wall": dict(az=74, el=6, lens=50)}[name]
        snap(args, name, [o], **kw)
    if not rs and not em:
        return
    ref = build_reference()
    if em and not args.no_preview:       # where and how big the game shows the gun: beside the eye, 1.5x
        show0 = [ref["ref_body"], ref["ref_core"], ref["ref_ring"], ref["ref_fin_l"], ref["ref_fin_r"]]
        for name, o in em.items():
            o.location = core.scene_pos((0.56, 0.16, 0.03))
            o.scale = (1.5, 1.5, 1.5)
            snap(args, name, show0 + [o], az=62, el=10)
            if not fast:
                snap(args, name + "_close", [o], az=66, el=12, margin=0.8)
            o.location = (0, 0, 0)
            o.scale = (1, 1, 1)
    if not rs:
        return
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
    hero_only = bool(os.environ.get("SPARK_HERO"))
    if all(n in rs for n in LIMBS + HALOS + ("aug_core_arc",)):
        # the fully built robot: every limb, the arc core, all three halos and one plating
        common = base + [rs[n] for n in LIMBS + HALOS + ("aug_core_arc",)]
        for plate in PLATES:
            if plate not in rs:
                continue
            tag = plate.replace("aug_plate_", "")
            full = common + [rs[plate]]
            if tag == "bulwark":
                snap(args, "aug_hero", full, az=56, el=12, margin=0.9)
                snap(args, "aug_hero_side", full, az=90, el=0, lens=85, margin=0.9)
                snap(args, "aug_hero_top", full, az=90, el=78, lens=85, margin=0.9)
                snap(args, "aug_hero_back", full, az=128, el=14, margin=0.9)
                snap(args, "aug_hero_front", full, az=14, el=6, margin=0.9)
                if not fast:
                    preview.shots(full, args, "aug_hero", color="cyan", lit_az=56, lit_el=10, lens=70, day=False,
                                  light_pos=(0.9, 0.4, 0.9), light_power=0.5, ground=False)
            else:
                snap(args, "aug_hero_" + tag, full, az=56, el=12, margin=0.9)
    if all(n in hub for n in HUB) and all(n in rs for n in LIMBS + HALOS + ("aug_core_arc", "aug_plate_bulwark")):
        # the workbench as the menus show it: the built robot over the stand, two arms, the wall behind
        robot = base + [rs[n] for n in LIMBS + HALOS + ("aug_core_arc", "aug_plate_bulwark")]
        old_loc = {o.name: o.location.copy() for o in robot}
        for o in robot:
            o.location = o.location + core.scene_pos(HUB_HOVER)
        extra = []
        for (nm, src, pos, rz) in (("PxArm2", "hub_arm", (1.62, -0.35, 0), pi), ("PxWall2", "hub_wall", (0.0, -1.7, 0), 0.0)):
            o = bpy.data.objects.new(nm, hub[src].data)
            o.location = core.scene_pos(pos)
            o.rotation_euler = (0, 0, rz)
            bpy.context.scene.collection.objects.link(o)
            extra.append(o)
        hub["hub_arm"].location = core.scene_pos((-1.62, -0.35, 0))
        hub["hub_wall"].location = core.scene_pos((-4.0, -1.7, 0))
        scene = robot + [hub["hub_stand"], hub["hub_arm"], hub["hub_wall"]] + extra
        focus = robot + [hub["hub_stand"], hub["hub_arm"], extra[0]]
        snap(args, "hub_scene", scene, frame=focus, az=80, el=7, lens=50, margin=0.92)
        preview.shots(scene, args, "hub_scene", color="amber", lit_az=80, lit_el=7, lens=50, day=False, margin=0.6,
                      light_pos=(0.5, 0.25, 0.75), light_power=0.45, ground=False, backdrop=False)
        for o in robot:
            o.location = old_loc[o.name]
        hub["hub_arm"].location = (0, 0, 0)
        hub["hub_wall"].location = (0, 0, 0)
        for o in extra:
            bpy.data.objects.remove(o)
    if hero_only:
        return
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
