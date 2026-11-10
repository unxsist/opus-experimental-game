"""SPARK combat kit: the hero's weapons, the swarm, the heavy, the boss, things that explode
and things that break. Same families as before: the hero's kit is cream enamel, brass and cyan
light (Robot_Shell, Metal_Brass, Emissive_Core); the machine's immune system is gunmetal armor,
hazard paint, bare steel and ONE red eye or core each (Enemy_Shell, Hazard_Paint, Emissive_Enemy).
Parts that the game animates are separate assets with their own pivots.

  hero      gun_orb                      floating emitter pod, muzzle +X; origin: center
            blade_arc                    the light blade's slash, a crescent in the XZ plane
  enemies   swarmer_body                 hornet dart, faces +X; origin: center
            bomber_body                  spiked mine around a red core; origin: center
            brute_base, brute_body       tracked chassis / shielded gun torso; floor center / pivot
  boss      warden_core                  2.6 m armored eye looking at the camera (+Y)
            warden_ring                  5.2 m ring of eight nozzles in the XZ plane (spin about Y)
            warden_shield                80 degree orbiting armor plate at radius 1.9 m
  world     barrel_explosive             0.8 x 1.1 m drum; origin: floor center
            block_breakable              brittle 1 m level cell (placement like hull_block_1x1)
            debris_a, debris_b, debris_c torn plate and pipe, origin: center of mass
            spawner_hatch                1.6 m iris hatch facing +Y (mounted like socket_lamp)
  pickups   pickup_scatter, pickup_lance, pickup_health     0.45 m, origin: center

Everything faces +X where it has a front. All numbers are game coordinates (see the README).
"""
import math
import os
import random
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import bmesh  # noqa: E402
import bpy  # noqa: E402
from mathutils import Matrix, Vector  # noqa: E402

from kit import core, hard, preview  # noqa: E402
from kit.core import V, clamp, lerp  # noqa: E402
from kit.panel import Block  # noqa: E402
import build_threats as th  # noqa: E402
from build_threats import chevron, eye, hazard, rpoly, spike, xpl, ypl  # noqa: E402

DARK, RUST, BARE, BRASS = "Hull_Dark", "Hull_Rust", "Metal_Bare", "Metal_Brass"
RUBBER, GLASS = "Rubber_Black", "Glass_Dark"
LAMP, LINE, GLOW = "Emissive_Lamp", "Emissive_Line", "Emissive_Core"
SHELL, HAZ, EYE = "Enemy_Shell", "Hazard_Paint", "Emissive_Enemy"
CREAM = "Robot_Shell"
X, Y, Z = V((1, 0, 0)), V((0, 1, 0)), V((0, 0, 1))
O = V((0, 0, 0))
rad = math.radians
cos, sin, pi = math.cos, math.sin, math.pi


# ----------------------------------------------------------------------------------------------
# helpers
# ----------------------------------------------------------------------------------------------
def patch(b, P, nu, nv, mat, iu=0.05, iv=0.05):
    """A raised panel on any surface, chamfered on all four edges. P(u, v, lev) with u, v in 0..1:
    lev 2 is the top face (called with u, v inset by iu, iv), lev 1 the chamfer line and lev 0 the
    buried foot, both at the full extent. The underside is open; sink the foot into something."""
    U = [(0.0, 0), (0.0, 1)] + [(lerp(iu, 1 - iu, k / nu), 2) for k in range(nu + 1)] + [(1.0, 1), (1.0, 0)]
    W = [(0.0, 0), (0.0, 1)] + [(lerp(iv, 1 - iv, k / nv), 2) for k in range(nv + 1)] + [(1.0, 1), (1.0, 0)]
    NU, NV = len(U) - 1, len(W) - 1

    def fn(u, v):
        (uu, lu), (vv, lv) = U[int(round(u * NU))], W[int(round(v * NV))]
        return P(uu, vv, min(lu, lv))
    faces, _ = b.surface(fn, NU, NV, mat)
    out = V(P(0.5, 0.5, 2)) - V(P(0.5, 0.5, 0))
    mid = max(faces, key=lambda f: f.calc_area())
    if mid.normal.dot(out) < 0:
        bmesh.ops.reverse_faces(b.bm, faces=faces)
        for f in faces:
            f.normal_update()
    b.uv_box(faces)
    return faces


def around(o, ax, ref, r, h, n, phase=0.0):
    """n points on a circle of radius r at height h along ax, with their radial directions."""
    m = hard.axis_matrix(o, ax, ref)
    out = []
    for k in range(n):
        a = phase + 2 * pi * k / n
        out.append((m @ V((r * cos(a), r * sin(a), h)), (m.to_3x3() @ V((cos(a), sin(a), 0))).normalized()))
    return out


def pol(r, a_deg):
    return (r * cos(rad(a_deg)), r * sin(rad(a_deg)))


def r3(v):
    return [round(x, 4) for x in v]


def place(obj, p):
    obj.location = core.scene_pos(p)


def center_of_mass(obj):
    """Move the origin to the area-weighted centroid of the surface (thin plate and pipe debris)."""
    me = obj.data
    acc, tot = Vector((0, 0, 0)), 0.0
    for p in me.polygons:
        acc += p.center * p.area
        tot += p.area
    me.transform(Matrix.Translation(-acc / tot))
    me.update()
    core.weighted_normals(me)


# ----------------------------------------------------------------------------------------------
# the hero's weapons
# ----------------------------------------------------------------------------------------------
GUN_MUZZLE = V((0.17, 0, 0))


def build_gun_orb():
    """A pocket version of the hero: enamel bulb, brass thread at the tail, portholes onto the
    light inside, and a lens where the hero has its eye."""
    b = core.Builder("gun_orb")
    o = V((-0.17, 0, 0))
    hard.lathe_mats(b, [
        (BRASS, [(0, 0.0), (0.026, 0.0), (0.034, 0.008), (0.034, 0.017), (0.045, 0.021), (0.045, 0.033), (0.037, 0.037),
                 (0.037, 0.045), (0.05, 0.05), (0.05, 0.06)]),
        (CREAM, [(0.05, 0.06), (0.072, 0.072), (0.088, 0.098), (0.096, 0.135), (0.095, 0.17), (0.087, 0.205),
                 (0.076, 0.232)]),
        (DARK, [(0.076, 0.232), (0.068, 0.236), (0.068, 0.247), (0.076, 0.251)]),
        (BRASS, [(0.076, 0.251), (0.087, 0.258), (0.091, 0.275), (0.091, 0.318), (0.085, 0.334), (0.075, 0.34),
                 (0.065, 0.34), (0.059, 0.332), (0.059, 0.316)]),
        (GLOW, [(0.059, 0.316), (0.047, 0.327), (0.027, 0.334), (0, 0.336)]),
    ], o, X, 32, Y)
    # three cooling grooves in the muzzle collar
    for h in (0.284, 0.297, 0.31):
        hard.ring(b, o + X * h, X, 0.08, 0.0945, 0.006, DARK, seg=32, ch=0.0015, ref=Y)
    c = V((-0.035, 0, 0))
    for s in (-1, 1):
        ax = Y * s
        hard.lathe(b, [(0.055, 0.074), (0.055, 0.099), (0.048, 0.106), (0.037, 0.106), (0.034, 0.099)], c, ax, BRASS, 24, X)
        hard.lathe(b, [(0.034, 0.099), (0.018, 0.103), (0, 0.104)], c, ax, GLOW, 24, X)
        hard.bolt_circle(b, c + ax * 0.105, ax, 0.046, 6, 0.004, BARE, ref=X)
    fin = rpoly([(0.06, 0.055), (-0.01, 0.128), (-0.168, 0.152), (-0.128, 0.10), (-0.10, 0.055)], [0.0, 0.02, 0.012, 0.03, 0.0])
    for s in (1, -1):
        hard.plate(b, [(x, s * z) for x, z in fin], 0.026, CREAM, m=ypl(0, 0.026), ch=0.007)
        edge = [(0.066, 0.05), (0.0, 0.126), (-0.012, 0.136), (-0.03, 0.134), (0.035, 0.05)]
        hard.plate(b, [(x, s * z) for x, z in edge], 0.036, BRASS, m=ypl(0, 0.036), ch=0.006)
        for sy in (-1, 1):
            hard.rivet(b, (-0.075, sy * 0.013, s * 0.113), (0, sy, 0), 0.007, BRASS, seg=6)
    for p, n in around(o, X, Y, 0.0865, 0.207, 8, phase=pi / 8):
        if abs(n.z) < 0.9:
            hard.rivet(b, p, n, 0.006, BRASS, seg=6)
    return core.finalize(b, sharp_angle=42.0)


BLADE_R, BLADE_W, BLADE_ARC, BLADE_T = 1.75, 0.34, 130.0, 0.02


def build_blade_arc():
    """A true crescent: the outer edge is the circle of radius BLADE_R about the origin, the inner
    edge the circle through both tips and the point BLADE_W inside the middle. Lens section,
    BLADE_T thick on the centerline, knife sharp along both edges. UV: U 0..1 along the arc from
    the lower tip (-65 degrees) to the upper, V 0 at the inner edge to 1 at the outer."""
    b = core.Builder("blade_arc")
    half = rad(BLADE_ARC / 2)
    tx, tz = BLADE_R * cos(half), BLADE_R * sin(half)
    xin = BLADE_R - BLADE_W
    c = (tx * tx + tz * tz - xin * xin) / (2 * (tx - xin))
    rin = xin - c

    def r_in(a):
        return c * cos(a) + math.sqrt(max(0.0, rin * rin - c * c * sin(a) ** 2))

    for sgn in (1, -1):
        def fn(u, v):
            a = lerp(-half, half, u)
            if u <= 0.0 or u >= 1.0:
                return V((tx, 0, tz if u > 0 else -tz))
            ri = r_in(a)
            r = lerp(ri, BLADE_R, v)
            y = 0.0 if v <= 0.0 or v >= 1.0 else \
                sgn * BLADE_T / 2 * math.sqrt(4 * v * (1 - v)) * math.sqrt((BLADE_R - ri) / BLADE_W)
            return V((r * cos(a), y, r * sin(a)))
        b.surface(fn, 48, 4, GLOW, flip=sgn < 0)
    return core.finalize(b, sharp_angle=60.0, weld=1e-6, weighted=False)


# ----------------------------------------------------------------------------------------------
# swarmer
# ----------------------------------------------------------------------------------------------
def build_swarmer():
    b = core.Builder("swarmer_body")
    o = V((-0.26, 0, 0))
    # hornet abdomen: hazard stripes tapering into a steel sting
    hard.lathe_mats(b, [
        (BARE, [(0, 0.0), (0.016, 0.045), (0.03, 0.08)]),
        (SHELL, [(0.03, 0.08), (0.044, 0.086), (0.06, 0.125)]),
        (HAZ, [(0.06, 0.125), (0.084, 0.178)]),
        (SHELL, [(0.084, 0.178), (0.101, 0.222)]),
        (HAZ, [(0.101, 0.222), (0.114, 0.268)]),
        (SHELL, [(0.114, 0.268), (0.122, 0.31), (0.118, 0.345), (0.105, 0.362), (0, 0.362)]),
    ], o, X, 16, Y)
    eye(b, (0.10, 0, 0), X, 0.105, seg=20, back=0.02, brow=(20, 160, 0.05))
    # four steel blades swept back in an X, so the pack reads as a cloud of arrowheads
    blade = rpoly([(0.07, 0.06), (0.035, 0.125), (-0.15, 0.275), (-0.25, 0.27), (-0.135, 0.125), (-0.10, 0.055)],
                  [0.0, 0.03, 0.012, 0.012, 0.04, 0.0], seg=2)
    root = [(0.085, 0.05), (0.045, 0.118), (-0.01, 0.16), (-0.05, 0.128), (-0.075, 0.05)]
    for sz in (1, -1):
        for sy in (1, -1):
            m = Matrix.Rotation(sy * sz * rad(27), 4, "X")
            hard.plate(b, [(x, sz * z) for x, z in blade], 0.018, BARE, m=m @ ypl(0, 0.018), ch=0.006)
            hard.plate(b, [(x, sz * z) for x, z in root], 0.032, SHELL, m=m @ ypl(0, 0.032), ch=0.006)
    # hooked hazard mandibles under the eye
    fang = rpoly([(0.05, -0.02), (0.15, -0.075), (0.235, -0.15), (0.16, -0.125), (0.095, -0.118), (0.04, -0.09)],
                 [0.0, 0.03, 0.0, 0.02, 0.02, 0.0], seg=2)
    for sy in (1, -1):
        hard.plate(b, fang, 0.026, HAZ, m=Matrix.Rotation(sy * rad(-14), 4, "X") @ ypl(sy * 0.062, 0.026), ch=0.006)
    return core.finalize(b, sharp_angle=44.0)


# ----------------------------------------------------------------------------------------------
# bomber
# ----------------------------------------------------------------------------------------------
def build_bomber():
    b = core.Builder("bomber_body")
    Rc, R1 = 0.228, 0.29
    lat = rad(27)
    hard.sphere(b, O, Rc, EYE, seg=28, rings=14)                    # the core, bare all round the equator
    hr, rr = R1 * sin(lat), R1 * cos(lat)
    for s in (1, -1):
        ax = Z * s
        prof = [(0.15, hr), (rr - 0.02, hr), (rr - 0.004, hr + 0.006)]
        prof += [(R1 * cos(a), R1 * sin(a)) for a in [lerp(lat + rad(3), pi / 2, k / 10) for k in range(10)]]
        prof += [(0, R1)]
        hard.lathe(b, prof, O, ax, SHELL, 32, X)
        hard.lathe(b, [(0.15, hr + 0.004), (rr - 0.03, hr + 0.004), (rr - 0.03, hr - 0.012), (rr - 0.055, hr - 0.02),
                       (0.15, hr - 0.02)][::-1], O, ax, BARE, 32, X)                    # steel lip under the rim
        # hazard dashes round the rim
        a0, a1 = lat + rad(5), lat + rad(19)
        dash = [(r * cos(a), r * sin(a)) for r, a in ((R1 - 0.01, a0), (R1 + 0.006, a0), (R1 + 0.006, (a0 + a1) / 2),
                                                      (R1 + 0.006, a1), (R1 - 0.01, a1))]
        for k in range(9):
            hard.arc_solid(b, dash, O, ax, rad(k * 40 + 6), rad(k * 40 + 34), HAZ, seg=4, ref=X)
        for p, n in around(O, ax, X, R1 * cos(rad(64)), R1 * sin(rad(64)), 6, phase=pi / 6):
            n2 = (p - O).normalized()
            hard.lathe(b, [(0.062, -0.012), (0.062, 0.006), (0.052, 0.016), (0, 0.016)], p, n2, BRASS, 12)
            spike(b, p + n2 * 0.012, n2, 0.036, 0.098)
        for p, n in around(O, ax, X, R1 * cos(rad(46)), R1 * sin(rad(46)), 12, phase=0.0):
            hard.rivet(b, p, (p - O).normalized(), 0.011, BARE, seg=6)
    # six ribs cage the core and carry the equator horns
    rib = [(0.20, -0.034), (0.303, -0.034), (0.315, -0.022), (0.315, 0.022), (0.303, 0.034), (0.20, 0.034)]
    for k in range(6):
        a = 2 * pi * k / 6
        d = V((cos(a), sin(a), 0))
        hard.arc_solid(b, rib, O, d.cross(Z), rad(-36), rad(36), SHELL, seg=8, ref=d)
        hard.lathe(b, [(0.058, -0.012), (0.058, 0.004), (0.048, 0.014), (0, 0.014)], d * 0.315, d, BRASS, 12)
        spike(b, d * 0.325, d, 0.034, 0.075)
        for z in (-0.125, 0.125):
            pz = V((cos(a) * math.sqrt(0.315 ** 2 - z * z), sin(a) * math.sqrt(0.315 ** 2 - z * z), z))
            hard.rivet(b, pz, pz.normalized(), 0.010, BARE, seg=6)
    # arming cap on top, a blunt horn underneath
    hard.lathe(b, [(0.085, R1 - 0.02), (0.085, R1 + 0.012), (0.075, R1 + 0.024), (0.05, R1 + 0.024), (0.05, R1 + 0.05),
                   (0.04, R1 + 0.06), (0, R1 + 0.06)], O, Z, BRASS, 20)
    hard.bolt_circle(b, V((0, 0, R1 + 0.024)), Z, 0.064, 6, 0.006, BARE)
    b.tube([V((0.035 * cos(t), 0, R1 + 0.058 + 0.05 * sin(t))) for t in [pi * k / 8 for k in range(9)]], 0.008, BARE, sides=6)
    hard.lathe(b, [(0.07, R1 - 0.02), (0.07, R1 + 0.008), (0.058, R1 + 0.02), (0, R1 + 0.02)], O, -Z, BRASS, 16)
    spike(b, V((0, 0, -R1 - 0.012)), -Z, 0.04, 0.098)
    return core.finalize(b, sharp_angle=44.0)


# ----------------------------------------------------------------------------------------------
def main():
    args = core.parse_args()
    core.reset_scene()
    objs = {}

    def want(*names):
        return any(core.wanted(args, n) for n in names)

    def one(name, fn, cat, origin, notes, shot, **extra):
        if not want(name):
            return None
        o = fn()
        objs[name] = o
        core.ship(o, args, cat, origin, notes, **extra)
        if shot is not None:
            preview.shots(o, args, name, **shot)
        return o

    small = dict(lit_az=62, lit_el=8, day_az=48, day_el=16, lens=70, light_pos=(0.9, 0.5, 0.9), light_power=0.5,
                 ground=False)

    # ---------------- the hero's weapons ----------------
    one("gun_orb", build_gun_orb, "robot", "center of the pod; the muzzle points +X",
        "The robot's weapon, 0.34 m long: a cream enamel bulb with a threaded brass tail, a ribbed brass muzzle "
        "collar around a glowing lens (Emissive_Core), a lit porthole on each side and two swept fins (top and "
        "bottom, so it looks right at any aim angle). Rotate about Y to aim; `muzzle` is the lens tip.",
        dict(small, color="cyan", light_power=0.35),
        muzzle=r3(GUN_MUZZLE), forward=[1, 0, 0], aim_axis=[0, 1, 0], attach={"light": r3(GUN_MUZZLE)})
    one("blade_arc", build_blade_arc, "fx", "center of the arc's circle; the arc is centered on +X",
        "The light blade's slash: a crescent in the XZ plane, 130 degrees of arc (-65..+65 from +X toward +Z), "
        "outer radius 1.75 m, 0.34 m wide in the middle, tapering to points; lens section 2 cm thick on the "
        "centerline, sharp along both edges. One slot (Emissive_Core). UV: U 0..1 along the arc from the lower "
        "tip to the upper, V 0 at the inner edge to 1 at the outer; both faces share the layout. Rotate about Y "
        "to sweep.",
        dict(color="cyan", lit_az=90, lit_el=0, day_az=70, day_el=10, lens=70, light_power=0.05, ground=False),
        arc_deg=BLADE_ARC, outer_radius=BLADE_R, width_m=BLADE_W, thickness_m=BLADE_T, sweep_axis=[0, 1, 0],
        uv="U along the arc (0 = lower tip at -65 deg, 1 = upper tip), V across (0 = inner edge, 1 = outer edge)")

    # ---------------- swarm ----------------
    one("swarmer_body", build_swarmer, "enemy", "center of the body (on its long axis)",
        "Swarmer, faces +X, 0.47 m long, 0.49 m tall: a hornet dart with a hazard-striped abdomen ending in a "
        "steel sting, one red eye under a brow, four steel blades swept back in an X. Single mesh, under 3k "
        "triangles; bank and wobble it in code.",
        dict(small, color="amber"),
        attach={"eye": [0.21, 0, 0], "light": [0.21, 0, 0], "eye_forward": [1, 0, 0]})
    one("bomber_body", build_bomber, "enemy", "center of the core",
        "Bomber, 0.8 m over the horns: two armored caps with hazard-dashed rims caged by six ribs around a bare "
        "red core (Emissive_Enemy, a 0.46 m sphere showing as a 0.26 m band all round the equator; pulse it), "
        "19 steel contact horns on brass seats, a brass arming cap with a lifting eye on top.",
        dict(small, color="amber"),
        core_radius=0.228, attach={"light": [0, 0, 0]})


if __name__ == "__main__":
    main()
