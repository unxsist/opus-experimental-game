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
# brute
# ----------------------------------------------------------------------------------------------
BRUTE_PIVOT = V((0, 0, 0.66))
BRUTE_MUZZLE = V((0.80, 0, 1.22))
BRUTE_EYE = V((0.17, 0, 0.92))
BRUTE_BAND = (0.33, 0.49)


def stadium(r, hl, cz, n=12):
    pts = [(hl + r * cos(a), cz + r * sin(a)) for a in [-pi / 2 + pi * k / n for k in range(n + 1)]]
    pts += [(-hl + r * cos(a), cz + r * sin(a)) for a in [pi / 2 + pi * k / n for k in range(n + 1)]]
    return pts


def build_brute_base():
    b = core.Builder("brute_base")
    HL, CZ, RO, RI = 0.55, 0.25, 0.235, 0.18
    for s in (1, -1):
        ax = Y * s
        hard.plate(b, stadium(RO, HL, CZ), 0.34, RUBBER, m=ypl(s * 0.47, 0.34), holes=[stadium(RI, HL, CZ)], ch=0.012)
        hard.cbox(b, (-0.74, s * 0.33 - 0.025, 0.065), (0.74, s * 0.33 + 0.025, 0.435), DARK, 0.008)
        # steel cleats all round the belt
        L, n = 4 * HL + 2 * pi * RO, 28
        for k in range(n):
            d = L * (k + 0.5) / n
            if d < 2 * HL:
                p, nr = (-HL + d, CZ - RO), (0.0, -1.0)
            elif d < 2 * HL + pi * RO:
                a = -pi / 2 + (d - 2 * HL) / RO
                p, nr = (HL + RO * cos(a), CZ + RO * sin(a)), (cos(a), sin(a))
            elif d < 4 * HL + pi * RO:
                p, nr = (HL - (d - 2 * HL - pi * RO), CZ + RO), (0.0, 1.0)
            else:
                a = pi / 2 + (d - 4 * HL - pi * RO) / RO
                p, nr = (-HL + RO * cos(a), CZ + RO * sin(a)), (cos(a), sin(a))
            m = core.frame_matrix((-nr[1], 0, nr[0]), Y, (nr[0], 0, nr[1]), (p[0], s * 0.47, p[1]))
            hard.cbox_c(b, (0, 0, 0), (0.062, 0.36, 0.03), BARE, 0.007, m=m)
        # sprockets with hazard dishes, three road wheels, brass hubs
        for (x, z, r, big) in ((-HL, CZ, 0.172, True), (HL, CZ, 0.172, True), (-0.265, 0.192, 0.118, False),
                               (0.0, 0.192, 0.118, False), (0.265, 0.192, 0.118, False)):
            c = V((x, 0, z))
            hard.lathe_mats(b, [(SHELL, [(r, 0.32), (r, 0.642), (r - 0.012, 0.654), (r * 0.74, 0.654)]),
                                (HAZ if big else SHELL, [(r * 0.74, 0.654), (r * 0.66, 0.638), (r * 0.38, 0.638)]),
                                (BRASS, [(r * 0.38, 0.638), (r * 0.38, 0.668), (r * 0.29, 0.678), (0, 0.678)])],
                            c, ax, 24 if big else 18, X)
            if big:
                hard.bolt_circle(b, c + ax * 0.638, ax, r * 0.56, 6, 0.012, BARE, ref=X)
        # fender with a hazard-striped skirt
        y0, y1 = sorted((s * 0.27, s * 0.70))
        hard.cbox(b, (-0.80, y0, 0.512), (0.80, y1, 0.562), SHELL, 0.014)
        for x in (-0.7, -0.35, 0.0, 0.35, 0.7):
            hard.bolt(b, (x, s * 0.62, 0.562), Z, 0.016, BARE)
        y0, y1 = sorted((s * 0.662, s * 0.702))
        sk = Block(b, (-0.62, y0, 0.365), (0.62, y1, 0.53), mat=SHELL, ch=0.008, bevel=0.005)
        f = sk["+y" if s > 0 else "-y"]
        f.recess(-0.59, 0.59, 0.385, 0.51, 0.006, None, 0.004)
        sk.build()
        hazard(b, f.m, -0.585, 0.585, 0.39, 0.505, pitch=0.13, d=-0.006)
    # hull tub, bumper, engine block, turntable ring
    hard.cbox(b, (-0.66, -0.30, 0.14), (0.66, 0.30, 0.58), SHELL, 0.05)
    hard.cbox(b, (0.62, -0.38, 0.20), (0.765, 0.38, 0.33), HAZ, 0.022)
    for y in (-0.25, 0.25):
        hard.bolt(b, (0.765, y, 0.265), X, 0.03, BARE)
    hard.cbox(b, (-0.77, -0.25, 0.20), (-0.62, 0.25, 0.50), DARK, 0.02)
    for k in range(5):
        z = 0.245 + k * 0.052
        hard.cbox(b, (-0.786, -0.21, z), (-0.76, 0.21, z + 0.026), BARE, 0.006)
    hard.ring(b, (0, 0, 0.57), Z, 0.30, 0.44, 0.09, BARE, seg=36, ch=0.012)
    hard.ring(b, (0, 0, 0.575), Z, 0.435, 0.50, 0.035, DARK, seg=36, ch=0.01)
    hard.bolt_circle(b, V((0, 0, 0.61)), Z, 0.47, 12, 0.014, BRASS)
    return core.finalize(b, sharp_angle=44.0)


def build_brute_body():
    b = core.Builder("brute_body")
    hard.lathe(b, [(0.285, -0.06), (0.285, 0.012), (0.41, 0.012), (0.41, 0.05), (0.39, 0.07), (0, 0.07)], O, Z, BARE, 36)
    # hull: one thick slab of armor in side profile, applique plates and rank chevrons on the flanks
    raw = [(-0.50, 0.06), (0.38, 0.06), (0.50, 0.20), (0.50, 0.56), (0.34, 0.76), (-0.36, 0.76), (-0.58, 0.54), (-0.58, 0.20)]
    hard.plate(b, rpoly(raw, 0.03), 0.90, SHELL, m=ypl(0, 0.90), ch=0.03)
    for s in (1, -1):
        hard.plate(b, rpoly(hard.offset_poly(raw, 0.075), 0.025), 0.05, SHELL, m=ypl(s * 0.47, 0.05), ch=0.014)
        for (x, z) in hard.offset_poly(raw, 0.125):
            hard.rivet(b, (x, s * 0.495, z), (0, s, 0), 0.018, BARE)
        for cz in (0.49, 0.33):
            hard.plate(b, chevron(-0.04, cz, 0.46, 0.19, 0.08, up=False), 0.009, HAZ, m=ypl(s * 0.4975, 0.009), ch=0.002)
    for k in range(5):          # heat sink
        y = (k - 2) * 0.13
        hard.cbox(b, (-0.675, y - 0.024, 0.22), (-0.56, y + 0.024, 0.52), BARE, 0.008)
    for s in (1, -1):           # exhaust stacks
        pts = [V((-0.36, s * 0.27, 0.70)), V((-0.36, s * 0.27, 0.93)), V((-0.385, s * 0.27, 1.0)), V((-0.46, s * 0.27, 1.06)),
               V((-0.56, s * 0.27, 1.085))]
        b.tube(pts, 0.055, BRASS, sides=12)
        d = (pts[-1] - pts[-2]).normalized()
        hard.ring(b, pts[-1] - d * 0.035, d, 0.04, 0.07, 0.04, BARE, seg=14, ch=0.006)
        hard.ring(b, (-0.36, s * 0.27, 0.755), Z, 0.05, 0.085, 0.03, BARE, seg=14, ch=0.006)

    # the shield: a plough of armor wrapped round the front, carrying the band of light
    def bot(a):
        return 0.16 * (a / 56.0) ** 2

    def sprof(t):
        z0, z1 = bot(lerp(-56, 56, t)), 0.74
        return [(0.70, z0 + 0.02), (0.72, z0), (0.775, z0), (0.80, z0 + 0.025), (0.80, z1 - 0.025), (0.775, z1), (0.72, z1),
                (0.70, z1 - 0.02)]
    hard.arc_solid(b, sprof, O, Z, rad(-56), rad(56), SHELL, seg=22, ref=X)
    h0, h1 = BRUTE_BAND
    hard.arc_solid(b, [(0.79, h0), (0.814, h0), (0.82, h0 + 0.006), (0.82, h1 - 0.006), (0.814, h1), (0.79, h1)], O, Z, rad(-51),
                   rad(51), GLOW, seg=20, ref=X)
    for (a, c) in ((h0 - 0.042, h0 - 0.012), (h1 + 0.012, h1 + 0.042)):
        hard.arc_solid(b, [(0.79, a), (0.812, a), (0.812, c), (0.79, c)], O, Z, rad(-53), rad(53), BRASS, seg=20, ref=X)
    for k in range(-3, 4):
        hard.arc_solid(b, [(0.79, 0.615), (0.807, 0.615), (0.807, 0.705), (0.79, 0.705)], O, Z, rad(k * 15 - 4.5), rad(k * 15 + 4.5),
                       HAZ, seg=3, ref=X)
    for k in range(-4, 4):
        a = k * 15 + 7.5
        d = V((cos(rad(a)), sin(rad(a)), 0))
        hard.rivet(b, d * 0.80 + Z * 0.66, d, 0.017, BARE)
        hard.rivet(b, d * 0.80 + Z * (bot(a) + 0.075), d, 0.017, BARE)
    for a in (-42, -21, 0, 21, 42):       # plough teeth
        d = V((cos(rad(a)), sin(rad(a)), 0))
        hard.lathe(b, [(0.062, -0.03), (0.062, 0.006), (0.05, 0.016), (0.028, 0.07), (0, 0.125)], d * 0.762 + Z * (bot(a) + 0.014),
                   (d * 0.75 - Z * 0.66).normalized(), BARE, 10)
    for s in (1, -1):                     # shield arms
        hard.cbox(b, (0.46, s * 0.30 - 0.055, 0.24), (0.69, s * 0.30 + 0.055, 0.36), BARE, 0.012)
        hard.cbox(b, (0.46, s * 0.30 - 0.04, 0.56), (0.69, s * 0.30 + 0.04, 0.64), BARE, 0.012)
    # head: an armored drum around the eye, looking over the shield
    hard.cbox(b, (-0.22, -0.24, 0.72), (0.14, 0.24, 0.86), DARK, 0.02)
    hard.lathe(b, [(0, 0), (0.15, 0), (0.19, 0.04), (0.19, 0.30), (0.172, 0.335), (0, 0.335)], (-0.145, 0, BRUTE_EYE.z), X, SHELL, 28, Y)
    hard.ring(b, (-0.09, 0, BRUTE_EYE.z), X, 0.18, 0.199, 0.06, HAZ, seg=28, ch=0.005, ref=Y)
    eye(b, BRUTE_EYE, X, 0.15, back=0.02, brow=(14, 166, 0.075))
    # the cannon: six barrels in brass clamps on a hazard-banded breech
    gc = V((0, 0, BRUTE_MUZZLE.z))
    hard.cbox(b, (-0.40, -0.11, 1.02), (-0.02, 0.11, 1.14), BARE, 0.02)
    hard.lathe(b, [(0, 0), (0.10, 0), (0.142, 0.04), (0.142, 0.50), (0.125, 0.53), (0, 0.53)], gc - X * 0.50, X, SHELL, 28, Y)
    hard.ring(b, gc - X * 0.22, X, 0.13, 0.151, 0.085, HAZ, seg=28, ch=0.004, ref=Y)
    hard.cyl(b, gc + V((-0.34, -0.215, 0)), gc + V((-0.34, 0.215, 0)), 0.10, BRASS, 20, ch=0.01, ref=X)
    for s in (1, -1):
        hard.bolt(b, gc + V((-0.34, s * 0.215, 0)), (0, s, 0), 0.03, BARE, ref=X)
    hard.cyl(b, gc, gc + X * 0.74, 0.045, DARK, 12, ref=Y)
    for k in range(6):
        a = 2 * pi * k / 6 + pi / 6
        off = V((0, 0.082 * cos(a), 0.082 * sin(a)))
        hard.cyl(b, gc + off + X * 0.02, gc + off + X * BRUTE_MUZZLE.x, 0.032, BARE, 10, ch=0.005, ref=Y)
        hard.cyl(b, gc + off + X * (BRUTE_MUZZLE.x - 0.02), gc + off + X * (BRUTE_MUZZLE.x + 0.003), 0.018, RUBBER, 8, ref=Y)
    for (x0, x1) in ((0.25, 0.31), (0.65, 0.72)):
        hard.cyl(b, gc + X * x0, gc + X * x1, 0.13, BRASS, 24, ch=0.008, ref=Y)
    return core.finalize(b, sharp_angle=44.0)


# ----------------------------------------------------------------------------------------------
# the Warden
# ----------------------------------------------------------------------------------------------
WM = hard.axis_matrix(O, Y, X)      # the eye axis is +Y; "theta" is the angle away from it
WR = 1.30
WEYE_O, WEYE_R = V((0, 0.74, 0)), 0.70
RING_NOZZLE_R = 2.60
SHIELD_R, SHIELD_ARC = 1.90, 80.0


def wsph(r, th, lon):
    return WM @ V((r * sin(th) * cos(lon), r * sin(th) * sin(lon), r * cos(th)))


def sphere_panel(b, th0, th1, l0, l1, mat, R1=WR, R0=1.19, ch=0.024, tilt=0.0, nu=5, nv=3, rivets=True):
    """Armor panel on the Warden's hull between two angles from the eye axis and two longitudes
    (radians), tilted about its own long axis like a roof shingle."""
    thm, lm = (th0 + th1) / 2, (l0 + l1) / 2
    c = wsph(R1, thm, lm)
    el = (wsph(R1, thm, lm + 0.01) - c).normalized()
    M = Matrix.Translation(c) @ Matrix.Rotation(tilt, 4, el) @ Matrix.Translation(-c)
    au, av = R1 * sin(thm) * (l1 - l0), R1 * (th1 - th0)
    patch(b, lambda u, v, lev: M @ wsph((R0, R1 - ch, R1)[lev], lerp(th0, th1, v), lerp(l0, l1, u)), nu, nv, mat,
          iu=ch / au, iv=ch / av)
    if rivets:
        for (u, v) in ((0.1, 0.17), (0.9, 0.17), (0.1, 0.83), (0.9, 0.83)):
            p = wsph(R1, lerp(th0, th1, v), lerp(l0, l1, u))
            hard.rivet(b, M @ p, M.to_3x3() @ p.normalized(), 0.024, BARE, seg=6)


def sphere_vent(b, th0, th1, l0, l1):
    sphere_panel(b, th0, th1, l0, l1, RUBBER, R1=1.258, ch=0.01, rivets=False)
    lm = (l0 + l1) / 2
    for k in range(5):
        t = lerp(th0, th1, (k + 0.5) / 5)
        c = wsph(1.272, t, lm)
        n = c.normalized()
        el = (wsph(1.272, t, lm + 0.01) - c).normalized()
        m = core.frame_matrix(el, n.cross(el), n, c) @ Matrix.Rotation(rad(34), 4, "X")
        hard.cbox_c(b, (0, 0, 0), (1.272 * sin(t) * (l1 - l0) * 0.9, 0.10, 0.018), BARE, 0.005, m=m)


def lid(b, o, ax, R, a0, a1, reach, ref, mat=SHELL, seg=18, back=0.05):
    """An eyelid: the brow of build_threats.eye as a separate piece (same radii)."""
    L = R * 0.5

    def hood(t):
        e = L * 0.80 + reach * sin(pi * t) ** 1.3
        return [(R * 1.075, -back * 0.5), (R * 1.24, -back * 0.5), (R * 1.24, e - R * 0.10), (R * 1.18, e), (R * 1.075, e)]
    hard.arc_solid(b, hood, o, ax, rad(a0), rad(a1), mat, seg=seg, ref=ref)


def eyelid(b, o, ax, ref, R, zc, below=False, off=0.03, th=0.075, mat=SHELL, seg=26):
    """A heavy lid over the dome of build_threats.eye (same proportions), closing down to a straight
    edge at height zc above the eye's axis (below: up to zc under it), with a hazard stripe along
    the edge. In the lathe frame 90 degrees is ax x ref, which must point down."""
    rd, h0, bulge = R * 0.86, R * 0.41, R * 0.64
    lam0 = math.degrees(math.asin(zc / rd)) + 1.0

    def shell(t, o0, o1, f0=0.0, f1=1.0, K=7):
        lam = rad(lerp(lam0, 180 - lam0, t))
        pe = max(rad(4), math.acos(min(1.0, zc / (rd * sin(lam)))))
        ph = [pe * lerp(f0, f1, i / K) for i in range(K + 1)]
        return [((rd + o1) * cos(p), h0 + (bulge + o1) * sin(p)) for p in ph] + \
            [((rd + o0) * cos(p), h0 + (bulge + o0) * sin(p)) for p in reversed(ph)]

    def ang(t):
        lam = lerp(lam0, 180 - lam0, t)
        return rad(lam if below else 360 - lam)
    hard.arc_solid(b, lambda t: shell(t, off, off + th), o, ax, ang(0), ang(1), mat, seg=seg, ref=ref)
    hard.arc_solid(b, lambda t: shell(lerp(0.07, 0.93, t), off + th - 0.02, off + th + 0.008, 0.6, 0.93, 3), o, ax,
                   ang(0.07), ang(0.93), HAZ, seg=seg - 4, ref=ref)


def iris(b, o, ax, ref, R, f0=0.50, f1=0.585, mat=GLASS, seg=48):
    """A dark ring riding on the dome of build_threats.eye, around the pupil."""
    rd, h0, bulge = R * 0.86, R * 0.41, R * 0.64
    m = hard.axis_matrix(o, ax, ref)
    rows = [(f0, -0.004), (f0 + 0.01, 0.007), (f1 - 0.01, 0.007), (f1, -0.004)]

    def fn(u, v):
        f, lift = rows[int(round(v * 3))]
        return m @ V((rd * f * cos(2 * pi * u), rd * f * sin(2 * pi * u), h0 + bulge * math.sqrt(1 - f * f) + lift))
    faces, _ = b.surface(fn, seg, 3, mat, closed_u=True)
    if faces[seg].normal.dot(V(ax)) < 0:
        bmesh.ops.reverse_faces(b.bm, faces=faces)
    b.uv_box(faces)


def build_warden_core():
    b = core.Builder("warden_core")
    hard.sphere(b, O, 1.245, DARK, seg=48, rings=24, axis=Y)
    # the eye, under a heavy upper lid
    eye(b, WEYE_O, Y, WEYE_R, ref=X, seg=48, back=0.05)
    lid(b, WEYE_O, Y, WEYE_R, 193, 347, 0.16, X)
    lid(b, WEYE_O, Y, WEYE_R, 32, 148, 0.08, X)
    eyelid(b, WEYE_O, Y, X, WEYE_R, 0.33)
    eyelid(b, WEYE_O, Y, X, WEYE_R, 0.505, below=True, th=0.06)
    iris(b, WEYE_O, Y, X, WEYE_R)
    # socket collar with hazard dashes
    hard.lathe(b, [(0.975, 0.84), (0.975, 0.89), (0.955, 0.915), (0.895, 0.985), (0.86, 0.985), (0.86, 0.93)], O, Y, SHELL, 48, X)
    p1, p2 = Vector((0.955, 0.915)), Vector((0.895, 0.985))
    dr = (p2 - p1).normalized()
    nr = Vector((dr.y, -dr.x))
    a_, c_ = p1 + dr * 0.012, p2 - dr * 0.012
    dash = [tuple(a_ - nr * 0.012), tuple(a_ + nr * 0.007), tuple(c_ + nr * 0.007), tuple(c_ - nr * 0.012)]
    for k in range(20):
        hard.arc_solid(b, dash, O, Y, rad(k * 18 + 4.5), rad(k * 18 + 13.5), HAZ, seg=3, ref=X)
    # armor: four rings of shingled panels around the eye axis
    for (t0, t1, n, phase, tilt) in ((49.5, 65.0, 8, 0.0, 2.6), (67.5, 88.5, 12, -15.0, -2.2), (91.5, 121.0, 12, 0.0, 2.2),
                                     (123.5, 152.0, 8, 0.0, -2.2)):
        g = 0.028 / (WR * sin(rad((t0 + t1) / 2)))
        for k in range(n):
            l0, l1 = rad(phase + 360.0 * k / n) + g, rad(phase + 360.0 * (k + 1) / n) - g
            mid = (phase + 360.0 * (k + 0.5) / n) % 360
            if n == 12 and phase < 0 and mid in (0.0, 180.0):
                sphere_vent(b, rad(t0), rad(t1), l0, l1)
            else:
                haz = n == 12 and phase < 0 and mid in (90.0, 270.0)
                sphere_panel(b, rad(t0), rad(t1), l0, l1, HAZ if haz else SHELL, tilt=rad(tilt), nu=5, nv=3)
    # eight horns on the equator, pointing at the ring
    for k in range(8):
        lon = rad(22.5 + 45 * k)
        n = wsph(1.0, pi / 2, lon)
        hard.lathe(b, [(0.20, -0.05), (0.20, 0.012), (0.17, 0.04), (0, 0.04)], n * 1.262, n, BRASS, 20)
        hard.lathe(b, [(0.14, -0.03), (0.14, 0.012), (0.118, 0.034), (0.066, 0.17), (0, 0.335)], n * 1.275, n, BARE, 16)
    # back cap and exhaust
    cap = [(0.0, -WR)] + [(WR * sin(rad(t)), WR * cos(rad(t))) for t in (176, 171, 166, 161, 156.5)]
    cap += [(1.275 * sin(rad(154.5)), 1.275 * cos(rad(154.5))), (1.19 * sin(rad(154.5)), 1.19 * cos(rad(154.5)))]
    hard.lathe(b, cap, O, Y, SHELL, 32, X)
    hard.ring(b, (0, -1.26, 0), -Y, 0.20, 0.33, 0.10, BARE, seg=32, ch=0.02, ref=X)
    return core.finalize(b, sharp_angle=40.0)


def build_warden_ring():
    b = core.Builder("warden_ring")
    hard.lathe(b, [(2.28, -0.12), (2.43, -0.12), (2.45, -0.10), (2.45, 0.10), (2.43, 0.12), (2.405, 0.12), (2.395, 0.10),
                   (2.325, 0.10), (2.315, 0.12), (2.28, 0.12), (2.26, 0.10), (2.26, -0.10), (2.28, -0.12)], O, Y, SHELL, 128, X)
    n = 96
    pts = [V((2.225 * cos(2 * pi * k / n), 0, 2.225 * sin(2 * pi * k / n))) for k in range(n)]
    b.tube(pts + [pts[0]], 0.036, BRASS, sides=8, caps=False)
    for k in range(8):
        a = 45.0 * k
        m = Matrix.Rotation(-rad(a), 4, "Y")
        d = m.to_3x3() @ X
        # emitter: housing straddling the ring, brass nozzle with a red throat
        hard.cbox_c(b, (2.345, 0, 0), (0.27, 0.36, 0.40), SHELL, 0.03, m=m)
        hard.lathe(b, [(0.16, 0.0), (0.16, 0.05), (0.145, 0.065), (0.105, 0.075), (0.105, 0.10), (0.125, 0.11), (0.125, 0.15),
                       (0.115, 0.16), (0.094, 0.16), (0.08, 0.125)], d * 2.44, d, BRASS, 20)
        hard.lathe(b, [(0.08, 0.125), (0.04, 0.108), (0, 0.104)], d * 2.44, d, EYE, 20)
        hard.lathe(b, [(0.10, -0.01), (0.10, 0.012), (0.085, 0.026), (0.055, 0.026), (0.05, 0.016), (0, 0.016)],
                   m @ V((2.345, 0.18, 0)), Y, BRASS, 20, d)
        hard.bolt(b, m @ V((2.345, 0.196, 0)), Y, 0.028, BARE, ref=d)
        for st in (1, -1):
            hard.cbox(b, (2.23, 0.168, st * 0.15 - 0.022), (2.46, 0.19, st * 0.15 + 0.022), HAZ, 0.006, m=m)
        mc = Matrix.Rotation(-rad(a + 22.5), 4, "Y")
        hard.cbox(b, (2.195, -0.055, -0.04), (2.275, 0.055, 0.04), BARE, 0.01, m=mc)        # conduit clamp
        # chevrons in the channel, pointing the way the ring turns, and lip rivets
        for j in range(4):
            a0 = a + 8.0 + 7.4 * j
            ch_ = [pol(2.325, a0), pol(2.36, a0 + 2.4), pol(2.395, a0), pol(2.395, a0 + 3.4), pol(2.36, a0 + 5.8),
                   pol(2.325, a0 + 3.4)]
            hard.plate(b, ch_, 0.014, HAZ, m=ypl(0.105, 0.014), ch=0.003)
        for j in range(6):
            a1 = rad(a + 7.5 + 6.0 * j)
            for r in (2.418, 2.297):
                hard.rivet(b, (r * cos(a1), 0.12, r * sin(a1)), Y, 0.011, BARE, seg=6)
    return core.finalize(b, sharp_angle=44.0)


def build_warden_shield():
    b = core.Builder("warden_shield")
    half = SHIELD_ARC / 2

    def yp(pts):
        return [(r, -y) for r, y in pts]

    def arc(pts, a0, a1, mat, seg):
        hard.arc_solid(b, yp(pts), O, (0, -1, 0), rad(a0), rad(a1), mat, seg, ref=X)

    # a T section: the wall that stops shots, and a broad flange toward the camera
    arc([(1.85, -0.42), (1.95, -0.42), (1.97, -0.40), (1.97, 0.20), (2.06, 0.24), (2.08, 0.26), (2.08, 0.36), (2.06, 0.38),
         (1.74, 0.38), (1.72, 0.36), (1.72, 0.26), (1.74, 0.24), (1.83, 0.20), (1.83, -0.40)], -half, half, SHELL, 26)
    arc([(1.85, 0.36), (1.95, 0.36), (1.95, 0.394), (1.942, 0.402), (1.858, 0.402), (1.85, 0.394)], -34.5, 34.5, GLOW, 24)
    for (r0, r1) in ((1.80, 1.836), (1.964, 2.0)):
        arc([(r0, 0.37), (r1, 0.37), (r1, 0.393), (r0, 0.393)], -35, 35, BRASS, 24)
    for s in (1, -1):
        a0, a1 = sorted((s * 35.8, s * 38.0))
        arc([(1.745, 0.37), (2.055, 0.37), (2.055, 0.392), (1.745, 0.392)], a0, a1, HAZ, 2)
    for k in range(11):
        a = rad(-34 + 6.8 * k)
        for r in (1.767, 2.033):
            hard.rivet(b, (r * cos(a), 0.38, r * sin(a)), Y, 0.013, BARE, seg=6)
    # outer wall: two steel hoops and hazard blocks between them
    for (y0, y1) in ((-0.34, -0.28), (0.04, 0.10)):
        arc([(1.96, y0), (1.99, y0), (1.99, y1), (1.96, y1)], -half + 0.6, half - 0.6, BARE, 24)
    for k in range(-3, 4):
        arc([(1.96, -0.22), (1.984, -0.22), (1.984, -0.02), (1.96, -0.02)], k * 11 - 3.5, k * 11 + 3.5, HAZ, 3)
    for (y0, y1) in ((-0.34, -0.28), (0.04, 0.10)):
        arc([(1.81, y0), (1.84, y0), (1.84, y1), (1.81, y1)], -half + 0.6, half - 0.6, BARE, 24)
    return core.finalize(b, sharp_angle=44.0)


# ----------------------------------------------------------------------------------------------
# things that explode and things that break
# ----------------------------------------------------------------------------------------------
def sub(pts, step=0.045):
    out = [pts[0]]
    for p, q in zip(pts, pts[1:]):
        n = max(1, int(math.ceil(math.hypot(q[0] - p[0], q[1] - p[1]) / step)))
        out += [(lerp(p[0], q[0], k / n), lerp(p[1], q[1], k / n)) for k in range(1, n + 1)]
    return out


def build_barrel():
    b = core.Builder("barrel_explosive")
    R = 0.385
    mark = len(b.bm.verts)
    hard.lathe_mats(b, [
        (BARE, [(0, 0.02), (0.36, 0.02), (0.37, 0.0), (0.392, 0.0), (0.40, 0.008), (0.40, 0.032), (0.388, 0.042)]),
        (HAZ, sub([(0.388, 0.042), (R, 0.05), (R, 0.33)])),
        (BARE, [(R, 0.33), (0.40, 0.342), (0.40, 0.368), (R, 0.38)]),
        (SHELL, sub([(R, 0.38), (R, 0.46)])),
        (EYE, [(R, 0.46)] + sub([(R - 0.008, 0.468), (R - 0.008, 0.632)]) + [(R, 0.64)]),
        (SHELL, sub([(R, 0.64), (R, 0.72)])),
        (BARE, [(R, 0.72), (0.40, 0.732), (0.40, 0.758), (R, 0.77)]),
        (HAZ, sub([(R, 0.77), (R, 1.0)])),
        (BARE, [(R, 1.0), (0.392, 1.008), (0.40, 1.018), (0.40, 1.045), (0.392, 1.055), (0.372, 1.055), (0.364, 1.04),
                (0.364, 1.03)]),
        (HAZ, [(0.364, 1.03), (0.30, 1.035), (0, 1.035)]),
    ], O, Z, 40, X)
    # black warning stripes leaning toward the red band from both sides
    for (z0, z1, shear) in ((0.795, 0.975, -20.0), (0.075, 0.305, 20.0)):
        for k in range(8):
            a0 = k * 45.0 + (10.0 if shear > 0 else 0.0)
            patch(b, lambda u, v, lev: V(((R - 0.006, R + 0.0025, R + 0.0045)[lev] * cos(rad(a0 + 17 * u + shear * v)),
                                          (R - 0.006, R + 0.0025, R + 0.0045)[lev] * sin(rad(a0 + 17 * u + shear * v)),
                                          lerp(z0, z1, v))), 3, 4, SHELL, iu=0.03, iv=0.02)
    for k in range(8):       # studs on the red band's guards
        a = rad(k * 45 + 22.5)
        for z in (0.42, 0.68):
            hard.rivet(b, (R * cos(a), R * sin(a), z), (cos(a), sin(a), 0), 0.014, BARE, seg=6)
    dents = [(rad(35), 0.19, 0.18, 0.042), (rad(160), 0.87, 0.16, 0.036), (rad(255), 0.52, 0.14, 0.022),
             (rad(300), 0.92, 0.11, 0.022), (rad(120), 0.22, 0.10, 0.018)]

    def dent(p):
        r = math.hypot(p.x, p.y)
        if r < 0.33:
            return p
        a = math.atan2(p.y, p.x)
        k = 0.0
        for (da, dz, rr, depth) in dents:
            dd = math.hypot(0.39 * ((a - da + pi) % (2 * pi) - pi), p.z - dz)
            if dd < rr:
                k += depth * (0.5 + 0.5 * cos(pi * dd / rr))
        return V((p.x * (r - k) / r, p.y * (r - k) / r, p.z))
    hard.transform_new(b, dent, mark)
    # lid: a brass pressure cap, a bung
    hard.lathe(b, [(0.15, 1.03), (0.15, 1.052), (0.135, 1.066), (0.07, 1.076), (0.07, 1.092), (0.055, 1.10), (0, 1.10)], O, Z, BRASS, 24)
    hard.bolt_circle(b, V((0, 0, 1.035)), Z, 0.20, 6, 0.014, BARE)
    hard.lathe(b, [(0.05, 1.03), (0.05, 1.048), (0.04, 1.056), (0, 1.056)], (0.27, 0, 0), Z, BARE, 12)
    return core.finalize(b, sharp_angle=40.0)


def clip_convex(poly, clip):
    """Sutherland-Hodgman: clip a polygon to a convex CCW polygon."""
    out = list(poly)
    for i in range(len(clip)):
        a, c = clip[i], clip[(i + 1) % len(clip)]
        ex, ey = c[0] - a[0], c[1] - a[1]
        inp, out = out, []
        for j in range(len(inp)):
            p, q = inp[j - 1], inp[j]
            sp = ex * (p[1] - a[1]) - ey * (p[0] - a[0])
            sq = ex * (q[1] - a[1]) - ey * (q[0] - a[0])
            if (sp >= 0) != (sq >= 0):
                t = sp / (sp - sq)
                out.append((p[0] + (q[0] - p[0]) * t, p[1] + (q[1] - p[1]) * t))
            if sq >= 0:
                out.append(q)
        if len(out) < 3:
            return []
    clean = []
    for p in out:
        if not clean or math.hypot(p[0] - clean[-1][0], p[1] - clean[-1][1]) > 2e-3:
            clean.append(p)
    if len(clean) > 2 and math.hypot(clean[0][0] - clean[-1][0], clean[0][1] - clean[-1][1]) < 2e-3:
        clean.pop()
    return clean if len(clean) >= 3 and abs(hard.poly_area(clean)) > 3e-4 else []


def build_block_breakable():
    """The hull tile gone brittle: a rusted frame around a plate that has already shattered once.
    Five shards radiate from the impact point, each sitting at its own height and tilt with dark
    gaps between them; the hazard chevrons painted across them no longer line up."""
    b = core.Builder("block_breakable")
    blk = Block(b, (0, -3.0, 0), (1, 1.0, 1), mat=RUST)
    blk.edge_mat[("+y", "+z")] = BARE
    blk.edge_mat[("+y", "-z")] = BARE
    top, bot, F = blk["+z"], blk["-z"], blk["+y"]
    top.recess(0, 1, 0.86, 1.0, 0.0, BARE)
    for (y0, y1) in ((-2.94, -2.06), (-1.94, -1.06), (-0.94, 0.78)):
        top.recess(0.06, 0.94, y0, y1, 0.014, DARK, 0.012)
    for (y0, y1) in ((-2.90, -1.06), (-0.94, 0.90)):
        bot.recess(0.09, 0.91, y0, y1, 0.08, DARK, 0.03)
        for key in ("+x", "-x"):
            blk[key].recess(y0, y1, 0.09, 0.91, 0.05, DARK, 0.025)
    for key in ("+x", "-x"):
        for v in (0.045, 0.955):
            blk[key].rivet_row(0.80, v, -0.85, v, 0.0, 0.33, 0.012)
    for x in (0.03, 0.97):
        top.rivet_row(x, 0.70, x, -0.80, 0.0, 0.5, 0.011)
    F.recess(0.08, 0.92, 0.08, 0.92, 0.11, RUBBER, 0.03)
    F.recess(0.92, 0.985, 0.288, 0.312, 0.05, RUBBER, 0.004)        # the cracks run on into the frame
    F.recess(0.248, 0.272, 0.92, 0.985, 0.05, RUBBER, 0.004)
    blk.build()
    C = Vector((0.55, 0.46))
    ends = [Vector(p) for p in ((0.915, 0.30), (0.70, 0.915), (0.26, 0.915), (0.085, 0.52), (0.36, 0.085))]
    corners = [[(0.915, 0.915)], [], [(0.085, 0.915)], [(0.085, 0.085)], [(0.915, 0.085)]]
    kinks = []
    for i, p in enumerate(ends):
        d = (p - C).normalized()
        kinks.append(C.lerp(p, 0.55) + Vector((-d.y, d.x)) * (0.04 if i % 2 else -0.04))
    chev = [chevron(cx, 0.745, 0.19, 0.23, 0.095, up=False) for cx in (0.2, 0.4, 0.6, 0.8)] + \
        [chevron(cx, 0.245, 0.19, 0.23, 0.095, up=False) for cx in (0.2, 0.4, 0.6, 0.8)]
    arms = [[c[0], c[1], c[2], c[5]] for c in chev] + [[c[5], c[2], c[3], c[4]] for c in chev]
    arms = [a if hard.poly_area(a) > 0 else a[::-1] for a in arms]
    spec = ((DARK, -0.012, 3.0, 20), (RUST, -0.034, -2.5, 140), (DARK, -0.02, 2.0, 250), (RUST, -0.004, -3.0, 60),
            (DARK, -0.028, 3.5, 330))
    for i in range(5):
        j = (i + 1) % 5
        mat, dtop, tilt, tdir = spec[i]
        poly = [tuple(C), tuple(kinks[i]), tuple(ends[i])] + corners[i] + [tuple(ends[j]), tuple(kinks[j])]
        hull = [tuple(C), tuple(ends[i])] + corners[i] + [tuple(ends[j])]
        cen = Vector((sum(p[0] for p in hull) / len(hull), sum(p[1] for p in hull) / len(hull)))
        M = F.m @ Matrix.Translation((cen.x, cen.y, dtop)) @ \
            Matrix.Rotation(rad(tilt), 4, Vector((cos(rad(tdir)), sin(rad(tdir)), 0))) @ Matrix.Translation((-cen.x, -cen.y, 0))
        hard.plate(b, hard.offset_poly(poly, 0.013), 0.05, mat, m=M, ch=0.008, mat_side=BARE if mat == DARK else RUST, z0=-0.05)
        inner = hard.offset_poly(hull, 0.03)
        for arm in arms:
            cl = clip_convex(arm, inner)
            if cl:
                hard.plate(b, cl, 0.011, HAZ, m=M, ch=0.002, z0=-0.004)
        # what is left of the rivets: two per shard, by the frame
        for p in corners[i] or [tuple(ends[i].lerp(ends[j], 0.5))]:
            q = Vector(p).lerp(cen, 0.22)
            hard.rivet(b, M @ V((q.x, q.y, 0)), M.to_3x3() @ V((0, 0, 1)), 0.016, BARE)
    # a steel strap bolted across one crack, a cruder patch welded over another
    for (a, c, size, mat, d) in ((C, ends[3], (0.10, 0.25, 0.04), BARE, -0.014), (C, ends[0], (0.15, 0.17, 0.034), RUST, -0.012)):
        mid = a.lerp(c, 0.52)
        ang = math.degrees(math.atan2(c.y - a.y, c.x - a.x))
        F.rbox(mid.x, mid.y, d, size, mat, 0.006, rot_n=ang)
        ca, sa = cos(rad(ang)), sin(rad(ang))
        for (du, dv) in ((0, -0.4), (0, 0.4)) if mat == BARE else ((-0.33, -0.33), (0.33, 0.33), (-0.33, 0.33)):
            u, v = du * size[0], dv * size[1]
            F.bolt(mid.x + u * ca - v * sa, mid.y + u * sa + v * ca, d + size[2] / 2, 0.015, BRASS if mat == BARE else BARE)
    # frame rivets: a third are gone, three hang loose
    k = 0
    for (u0, v0, u1, v1) in ((0.045, 0.045, 0.955, 0.045), (0.955, 0.045, 0.955, 0.955), (0.955, 0.955, 0.045, 0.955),
                             (0.045, 0.955, 0.045, 0.045)):
        for t in range(7):
            k += 1
            u, v = lerp(u0, u1, (t + 0.5) / 7), lerp(v0, v1, (t + 0.5) / 7)
            if k % 3 == 0 or (0.2 < u < 0.3 and v > 0.9) or (u > 0.9 and 0.25 < v < 0.35):
                continue
            if k % 7 == 2:
                n = (F.N + F.U * 0.35 + F.Vv * (0.3 if k % 2 else -0.3)).normalized()
                hard.cyl(b, F.P(u, v, -0.01), F.P(u, v, -0.01) + n * 0.03, 0.006, BARE, 6)
                hard.rivet(b, F.P(u, v, -0.01) + n * 0.03, n, 0.014, BARE)
            else:
                F.rivet(u, v, 0.0, 0.014)
    return core.finalize(b, sharp_angle=50.0)


def build_debris(kind):
    b = core.Builder("debris_" + kind)
    if kind == "a":       # a torn, buckled shard of plate with two rivets still in it
        poly = [(-0.16, -0.07), (-0.05, -0.12), (0.04, -0.06), (0.15, -0.10), (0.13, 0.03), (0.17, 0.09), (0.02, 0.07),
                (-0.03, 0.13), (-0.14, 0.06), (-0.10, 0.0)]

        def bend(p):
            return V((p.x, p.y, p.z + 0.9 * p.x * p.x - 0.5 * p.x * p.y + 0.25 * p.y))
        mark = len(b.bm.verts)
        hard.plate(b, poly, 0.022, DARK, ch=0.005, mat_side=BARE)
        hard.transform_new(b, bend, mark)
        for (x, y) in ((-0.085, 0.045), (0.085, 0.02)):
            hard.rivet(b, bend(V((x, y, 0.022))), (0, 0, 1), 0.016, BARE, seg=5)
    elif kind == "b":     # a length of pipe ripped out with its flange, one end crushed
        pts = [V((-0.15, 0, -0.02)), V((-0.05, 0, 0.01)), V((0.06, 0.0, 0.0)), V((0.15, 0.02, -0.05))]
        b.tube(pts, [0.046, 0.046, 0.046, 0.04], BARE, sides=8, caps=False, scale_xy=[(1, 1), (1, 1), (1, 1), (1.25, 0.5)])
        for (p, q) in ((pts[0], pts[1]), (pts[3], pts[2])):       # dark plugs just inside the ends read as the bore
            d = (q - p).normalized()
            hard.lathe(b, [(0.05, 0.008), (0, 0.008)][::-1], p, d, DARK, 8)
        d = (pts[1] - pts[0]).normalized()
        hard.lathe(b, [(0.04, 0.0), (0.078, 0.0), (0.078, 0.03), (0.04, 0.03)], pts[0] + d * 0.085, d, RUST, 8)
        hard.plate(b, [(-0.02, 0.03), (0.07, 0.035), (0.10, 0.12), (0.03, 0.09)], 0.014, DARK, m=ypl(0.0, 0.014), ch=0.003)
    else:                 # a corner of rusted frame with a rag of plate hanging in it
        hard.cbox(b, (-0.13, -0.025, -0.11), (-0.07, 0.025, 0.12), RUST, 0.008)
        hard.cbox(b, (-0.125, -0.022, 0.065), (0.14, 0.022, 0.118), RUST, 0.008, m=Matrix.Rotation(rad(-7), 4, "Y"))
        hard.plate(b, [(-0.08, 0.075), (0.085, 0.085), (0.03, -0.01), (-0.01, -0.035), (-0.08, -0.07)], 0.014, DARK,
                   m=Matrix.Rotation(rad(9), 4, "Z") @ ypl(0.0, 0.014), ch=0.003, mat_side=BARE)
        hard.rivet(b, (-0.10, 0.025, 0.09), (0, 1, 0), 0.017, BARE, seg=5)
        hard.rivet(b, (0.09, 0.022, 0.078), (0, 1, 0), 0.015, BARE, seg=5)
    obj = core.finalize(b, sharp_angle=44.0)
    center_of_mass(obj)
    return obj


def build_hatch():
    b = core.Builder("spawner_hatch")
    hard.lathe(b, [(0, -0.30), (0.80, -0.30), (0.80, -0.262), (0.785, -0.248), (0, -0.248)], O, Y, DARK, 12, X)
    hard.bolt_circle(b, V((0, -0.248, 0)), Y, 0.75, 12, 0.022, BARE, phase=pi / 12, ref=X)
    for k in range(12):
        hard.arc_solid(b, [(0.715, 0.262), (0.785, 0.262), (0.785, 0.24), (0.715, 0.24)], O, (0, -1, 0), rad(k * 30 - 8),
                       rad(k * 30 + 8), HAZ, seg=3, ref=X)
    # armored collar, the red ring in its channel, steel bezel, the dark throat
    hard.lathe(b, [(0.70, -0.26), (0.70, 0.0), (0.68, 0.03), (0.655, 0.045), (0.63, 0.045), (0.63, 0.02)], O, Y, SHELL, 48, X)
    hard.lathe(b, [(0.63, 0.02), (0.615, 0.032), (0.545, 0.032), (0.53, 0.02)], O, Y, EYE, 48, X)
    hard.lathe(b, [(0.53, 0.02), (0.53, 0.05), (0.515, 0.064), (0.49, 0.064), (0.478, 0.05), (0.478, -0.11)], O, Y, BARE, 48, X)
    hard.lathe(b, [(0.49, -0.10), (0, -0.10)], O, Y, RUBBER, 24, X)
    hard.ring(b, (0, -0.19, 0), Y, 0.69, 0.725, 0.05, BARE, seg=48, ch=0.008, ref=X)
    # the iris: eight steel leaves, each tucked under the next
    leaf = [pol(0.50, a) for a in (-8, 4, 16, 28, 40, 52)] + [pol(0.20, 112), pol(0.165, 22)]
    for k in range(8):
        M = Matrix.Rotation(-rad(45 * k), 4, "Y") @ Matrix.Rotation(rad(6.5), 4, Vector((cos(rad(22)), 0, sin(rad(22))))) @ \
            ypl(-0.012, 0.009)
        hard.plate(b, leaf, 0.009, BARE, m=M, ch=0.003)
        hard.rivet(b, M @ V((0.44 * cos(rad(22)), 0.44 * sin(rad(22)), 0.0)), -(M.to_3x3() @ V((0, 0, 1))), 0.014, BRASS, seg=6)
    # four clamps over the ring, hazard wedges between them
    for k in range(4):
        m = Matrix.Rotation(-rad(90 * k), 4, "Y")
        hard.cbox(b, (0.47, -0.02, -0.06), (0.74, 0.105, 0.06), SHELL, 0.016, m=m)
        hard.cbox(b, (0.60, 0.095, -0.075), (0.70, 0.125, 0.075), BARE, 0.008, m=m)
        hard.bolt(b, m @ V((0.535, 0.105, 0)), Y, 0.026, BRASS)
        hard.arc_solid(b, [(0.64, -0.035), (0.672, -0.035), (0.672, -0.052), (0.64, -0.052)], O, (0, -1, 0), rad(90 * k + 24),
                       rad(90 * k + 66), HAZ, seg=6, ref=X)
    return core.finalize(b, sharp_angle=44.0)


# ----------------------------------------------------------------------------------------------
# pickups
# ----------------------------------------------------------------------------------------------
def build_pickup_scatter():
    b = core.Builder("pickup_scatter")
    c = V((-0.10, 0, 0))
    hard.lathe(b, [(0, -0.07), (0.07, -0.07), (0.10, -0.05), (0.112, -0.02), (0.112, 0.02), (0.10, 0.05), (0.07, 0.07), (0, 0.07)],
               c, Y, CREAM, 28, X)
    for s in (1, -1):
        ax = Y * s
        hard.lathe(b, [(0.062, 0.06), (0.062, 0.076), (0.054, 0.083), (0.042, 0.083), (0.038, 0.077)], c, ax, BRASS, 24, X)
        hard.lathe(b, [(0.038, 0.077), (0.02, 0.08), (0, 0.081)], c, ax, GLOW, 24, X)
    for a in (-25, 0, 25):
        d = V((cos(rad(a)), 0, sin(rad(a))))
        hard.lathe_mats(b, [
            (BRASS, [(0.036, 0.08), (0.036, 0.15)]),
            (CREAM, [(0.036, 0.15), (0.047, 0.158), (0.047, 0.215), (0.036, 0.223)]),
            (BRASS, [(0.036, 0.223), (0.036, 0.262), (0.054, 0.275), (0.058, 0.30), (0.054, 0.325), (0.046, 0.33), (0.04, 0.33),
                     (0.036, 0.322), (0.036, 0.31)]),
            (GLOW, [(0.036, 0.31), (0.02, 0.318), (0, 0.32)])], c, d, 18, Y)
    hard.arc_solid(b, [(0.185, -0.016), (0.215, -0.016), (0.215, 0.016), (0.185, 0.016)], c, (0, -1, 0), rad(-27), rad(27), BRASS,
                   seg=8, ref=X)
    hard.lathe(b, [(0, 0.10), (0.03, 0.10), (0.03, 0.118), (0.04, 0.122), (0.04, 0.132), (0.03, 0.136), (0.03, 0.142),
                   (0.022, 0.15), (0, 0.15)][::-1], c, -X, BRASS, 16, Y)
    return core.finalize(b, sharp_angle=42.0)


def build_pickup_lance():
    b = core.Builder("pickup_lance")
    hard.lathe_mats(b, [
        (BRASS, [(0, -0.225), (0.018, -0.225), (0.025, -0.218), (0.025, -0.208), (0.034, -0.204), (0.034, -0.194),
                 (0.025, -0.19), (0.025, -0.182), (0.034, -0.176)]),
        (CREAM, [(0.034, -0.176), (0.046, -0.165), (0.05, -0.135), (0.046, -0.10), (0.036, -0.08)]),
        (BRASS, [(0.036, -0.08), (0.044, -0.075), (0.044, -0.062), (0.036, -0.057), (0.02, -0.057)]),
        (GLOW, [(0.02, -0.057), (0.02, 0.105)]),
        (BRASS, [(0.02, 0.105), (0.04, 0.105), (0.044, 0.11), (0.044, 0.12), (0.036, 0.127), (0.03, 0.14)]),
        (BARE, [(0.03, 0.14), (0.02, 0.17), (0.009, 0.205), (0, 0.225)]),
    ], O, Z, 24, X)
    for z in (-0.02, 0.025, 0.07):
        hard.ring(b, (0, 0, z), Z, 0.016, 0.036, 0.009, BRASS, seg=24, ch=0.0025)
    for k in range(3):
        a = 2 * pi * k / 3 + pi / 6
        b.tube([V((0.036 * cos(a), 0.036 * sin(a), z)) for z in (-0.065, 0.112)], 0.0055, BRASS, sides=6)
        hard.plate(b, [(0.036, -0.17), (0.085, -0.19), (0.07, -0.14), (0.036, -0.095)], 0.014, CREAM,
                   m=Matrix.Rotation(a, 4, "Z") @ ypl(0, 0.014), ch=0.004)
    return core.finalize(b, sharp_angle=42.0)


def build_pickup_health():
    b = core.Builder("pickup_health")
    hard.sphere(b, O, 0.105, LAMP, seg=24, rings=12)
    for s in (1, -1):
        ax = Z * s
        hard.lathe_mats(b, [
            (BRASS, [(0.06, 0.066), (0.134, 0.066), (0.14, 0.072), (0.14, 0.086), (0.132, 0.092)]),
            (CREAM, [(0.132, 0.092), (0.12, 0.125), (0.09, 0.155), (0.05, 0.172), (0.034, 0.175)]),
            (BRASS, [(0.034, 0.175), (0.034, 0.185), (0.044, 0.19), (0.044, 0.202), (0.034, 0.207), (0.034, 0.214),
                     (0.024, 0.225), (0, 0.225)])], O, ax, 28, X)
    for k in range(4):
        a = 2 * pi * k / 4 + pi / 4
        d = V((cos(a), sin(a), 0))
        b.tube([d * (0.127 + 0.02 * cos(z / 0.075 * pi / 2)) + Z * z for z in (-0.075, -0.04, 0.0, 0.04, 0.075)], 0.009, BRASS, sides=8)
    # a cream cross on each cap's shoulder so it reads as "repair" from the side
    for k in range(4):
        a = 2 * pi * k / 4
        d = V((cos(a), sin(a), 0))
        for s in (1, -1):
            n = (d * 0.62 + Z * s * 0.78).normalized()
            p = d * 0.103 + Z * s * 0.143
            hard.lathe(b, [(0.024, -0.008), (0.024, 0.006), (0.018, 0.011), (0, 0.011)], p, n, BRASS, 10)
    return core.finalize(b, sharp_angle=42.0)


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

    # ---------------- brute ----------------
    if want("brute_base", "brute_body"):
        base, body = build_brute_base(), build_brute_body()
        objs["brute_base"], objs["brute_body"] = base, body
        core.ship(base, args, "enemy", "floor center",
                  "Brute chassis, 1.6 m long (X), 1.4 m deep, 0.66 m tall: two cleated tracks (y +-0.30..0.64) on "
                  "hazard-dished sprockets and three road wheels each, fenders with hazard-striped skirts, hazard "
                  "bumper at +X, engine grille at -X, a steel turntable ring on top. The torso sits at attach.body. "
                  "The tracks are static geometry (scroll the belt material or leave them).",
                  attach={"body": r3(BRUTE_PIVOT)}, track_length_m=1.6)
        core.ship(body, args, "enemy", "its pivot on the base (turntable center); faces +X",
                  "Brute torso, 1.36 m tall above the pivot: a thick slab hull with applique plates and hazard "
                  "chevrons on both flanks, a plough shield wrapped 112 degrees round the front (radius 0.8 m, top at "
                  "z = 0.74) carrying one band in the Emissive_Core slot (z 0.33..0.49, all the way round the shield; "
                  "color it cyan or amber), one red eye in an armored drum looking over the shield, and a six-barrel "
                  "cannon on the centerline above it (so it reads the same facing either way). Turn it about Z. "
                  "Total height on the base: 2.02 m.",
                  attach_to="brute_base", pivot_in_base=r3(BRUTE_PIVOT), turn_axis=[0, 0, 1], muzzle=r3(BRUTE_MUZZLE),
                  forward=[1, 0, 0], shield_band_z=list(BRUTE_BAND), shield_radius=0.8, shield_half_angle_deg=56,
                  attach={"eye": r3(BRUTE_EYE + X * 0.158), "light": r3(BRUTE_EYE + X * 0.158), "eye_forward": [1, 0, 0],
                          "shield_light": [0.9, 0, 0.41]})
        place(body, BRUTE_PIVOT)
        preview.shots([base, body], args, "brute", color="amber", lit_az=58, lit_el=6, day_az=44, day_el=14, lens=70,
                      light_pos=(0.9, 0.5, 1.0), light_power=0.5)
        preview.shots([base, body], args, "brute_side", color="amber", lit_az=90, lit_el=0, day_az=90, day_el=2, lens=85,
                      light_pos=(0.7, 0.5, 1.0), light_power=0.5, lit=False)
        place(body, O)

    # ---------------- the Warden ----------------
    if want("warden_core", "warden_ring", "warden_shield"):
        wc, wr, ws = build_warden_core(), build_warden_ring(), build_warden_shield()
        objs["warden_core"], objs["warden_ring"], objs["warden_shield"] = wc, wr, ws
        core.ship(wc, args, "boss", "center of the sphere; the eye looks along +Y (at the camera)",
                  "The Warden's core: a 2.6 m armored sphere. A 1.2 m red eye (Emissive_Enemy: the dome and a band "
                  "hidden in the socket) with the family's slit pupil bulges 0.18 m out of the front under a heavy "
                  "upper lid and a low lower lid, in a hazard-dashed socket collar; four rings of shingled, riveted "
                  "armor panels around the eye axis, hazard panels top and bottom, louvred vents left and right, "
                  "eight steel horns on brass seats around the equator (tips at radius 1.61 m in the XZ plane), an "
                  "exhaust ring at the back.",
                  attach={"eye": [0, 1.475, 0], "light": [0, 1.6, 0], "eye_forward": [0, 1, 0]}, eye_radius=0.60,
                  hull_radius=WR, horn_tip_radius=1.61)
        core.ship(wr, args, "boss", "center of the ring; the ring lies in the XZ plane",
                  "The Warden's ring, 5.2 m over the nozzle tips: a channel-section hoop (radius 2.26..2.45, 0.24 m "
                  "deep) with eight emitter housings 45 degrees apart starting at +X, each with a brass nozzle "
                  "pointing outward (a small red throat in Emissive_Enemy), hazard bars and a brass boss on the "
                  "camera side; hazard chevrons in the channel on the +Y face so the spin reads, a brass conduit "
                  "round the inside. Spin about Y. The chevrons point from +X toward +Z, counter-clockwise as the "
                  "camera sees it.",
                  attach_to="warden_core", pivot_in_core=[0, 0, 0], spin_axis=[0, 1, 0], nozzle_radius=RING_NOZZLE_R,
                  nozzle_count=8, nozzle_angles_deg=[45 * k for k in range(8)],
                  nozzle_angle_convention="degrees from +X toward +Z; nozzle k sits at "
                                          "(nozzle_radius*cos(a), 0, nozzle_radius*sin(a)) and fires radially outward")
        core.ship(ws, args, "boss", "center of the orbit circle; the plate is centered on +X",
                  "The Warden's orbiting shield: 80 degrees of arc (-40..+40 from +X toward +Z) in the XZ plane. "
                  "T section: the wall that stops shots (radius 1.83..1.97, y -0.42..+0.20) and a broad flange "
                  "toward the camera (radius 1.72..2.08, y +0.24..+0.38) carrying a 0.10 m band in the "
                  "Emissive_Core slot between brass trims (color it cyan or amber), hazard tabs at both ends, steel "
                  "hoops and hazard blocks on the outer wall. Orbit about Y.",
                  attach_to="warden_core", pivot_in_core=[0, 0, 0], orbit_axis=[0, 1, 0], radius=SHIELD_R,
                  arc_deg=SHIELD_ARC, inner_radius=1.72, outer_radius=2.08, band_radius=[1.85, 1.95])
        extra = []
        for a in (120, 240):
            o = bpy.data.objects.new("warden_shield_%d" % a, ws.data)
            o.rotation_euler = (0, rad(a), 0)
            bpy.context.scene.collection.objects.link(o)
            extra.append(o)
        ws.rotation_euler = (0, rad(8), 0)
        preview.shots([wc, wr, ws] + extra, args, "warden", color="amber", lit_az=74, lit_el=4, day_az=62, day_el=10, lens=70,
                      light_pos=(0.3, 0.3, 0.8), light_power=0.25, ground=False)
        preview.shots([wc], args, "warden_core", color="amber", lit_az=70, lit_el=6, day_az=55, day_el=12, lens=70,
                      light_pos=(0.2, 0.4, 0.8), light_power=0.4, ground=False)
        ws.rotation_euler = (0, 0, 0)
        for o in extra:
            bpy.data.objects.remove(o)

    # ---------------- things that explode and break ----------------
    one("barrel_explosive", build_barrel, "gameplay", "floor center",
        "Explosive drum, 0.8 m across the hoops, 1.1 m tall to the top of its pressure cap: hazard-yellow shell with "
        "black stripes leaning in from both ends toward a recessed warning band (Emissive_Enemy, z 0.46..0.64, keep "
        "it a dim red and flash it before it blows) between black guards and steel hoops; five dents; brass "
        "pressure cap and a bung on the lid.",
        dict(color="amber", lit_az=62, lit_el=8, day_az=48, day_el=16, lens=70, light_pos=(0.9, 0.5, 0.9), light_power=0.4),
        band_z=[0.46, 0.64], attach={"light": [0, 0, 0.55]})
    one("block_breakable", build_block_breakable, "tile",
        "lower-left corner on the gameplay plane: x = 0 (left), y = 0, z = 0 (bottom)",
        "Breakable wall block, one level cell, same placement as hull_block_1x1: spans x 0..1, z 0..1, y -3..+1 and "
        "tiles in X and Z. A rusted frame (Hull_Rust) with a third of its rivets gone and three hanging loose, "
        "around a plate shattered into five shards at different heights and tilts with dark gaps between them; "
        "two rows of hazard chevrons painted across the shards, a steel strap bolted over one crack and a rust patch "
        "over another; two cracks run on into the frame.",
        dict(color="amber", lit_az=80, lit_el=7, day_az=58, day_el=24, lens=60, light_pos=(0.2, 0.18, 0.75), light_power=0.45),
        tile_size_m=[1, 4, 1], grid_cells=[1, 1])
    deb = []
    for kind, note in (("a", "a torn, buckled shard of plate (Hull_Dark, bright torn edges) with two rivets"),
                       ("b", "a length of steel pipe with a rust flange and a crushed end"),
                       ("c", "a corner of rusted frame with a rag of plate")):
        o = one("debris_" + kind, lambda kind=kind: build_debris(kind), "debris", "center of mass",
                "Debris chunk: %s. Under 300 triangles; scale 0.7-1.3 and tumble it." % note, None)
        if o:
            deb.append(o)
    if len(deb) == 3:
        for i, o in enumerate(deb):
            place(o, ((i - 1) * 0.42, 0, 0))
        preview.shots(deb, args, "debris", color="amber", lit_az=62, lit_el=14, day_az=48, day_el=24, lens=70,
                      light_pos=(0.9, 0.5, 0.9), light_power=0.5, ground=False)
        for o in deb:
            place(o, O)
    one("spawner_hatch", build_hatch, "gameplay", "center of the iris on the gameplay plane (y = 0); the hatch faces +Y",
        "Spawner hatch, 1.6 m across its twelve-sided back plate (y = -0.30 is the wall, front at y = +0.15), mounted "
        "like socket_lamp: hazard-dashed back plate, armored collar, a ring in the Emissive_Enemy slot (radius "
        "0.53..0.63; pulse it when a wave is coming), a steel bezel around an eight-leaf iris with a 0.3 m dark "
        "throat, four clamps over the ring. Enemies appear at attach.spawn.",
        dict(color="amber", lit_az=64, lit_el=6, day_az=52, day_el=12, lens=70, light_pos=(-0.6, 0.9, 0.9), light_power=0.4,
             ground=False),
        attach={"spawn": [0, 0.2, 0], "light": [0, 0.25, 0]}, ring_radius=[0.53, 0.63], throat_radius=0.15)

    # ---------------- pickups ----------------
    pk = dict(small, color="cyan", light_power=0.35)
    one("pickup_scatter", build_pickup_scatter, "pickup", "center of the bounding box",
        "Scatter gun pickup, 0.45 m: three brass barrels with cream sleeves and glowing lenses (Emissive_Core) "
        "fanned 25 degrees apart in the XZ plane from a cream hub with a lit porthole on each side, a brass brace "
        "and a threaded tail. Hover it and spin about Z.",
        pk, spin_axis=[0, 0, 1])
    one("pickup_lance", build_pickup_lance, "pickup", "center",
        "Lance pickup, 0.45 m tall and slender: a glowing rod (Emissive_Core) caged by three brass rails and three "
        "coil rings, a steel spear point, a cream grip with three swept fins and a threaded brass pommel. Stands upright; "
        "hover it and spin about Z.",
        pk, spin_axis=[0, 0, 1])
    one("pickup_health", build_pickup_health, "pickup", "center",
        "Health pickup, 0.45 m tall: a bright core (Emissive_Lamp, a 0.21 m sphere) between two cream enamel caps "
        "with brass rims, studs and threaded ends, held by four brass cage bars. Hover it and spin about Z.",
        dict(small, color="amber", light_power=0.35), spin_axis=[0, 0, 1], attach={"light": [0, 0, 0]})

    # ---------------- the new enemies and the boss next to the hero, for scale ----------------
    need = ("swarmer_body", "bomber_body", "brute_base", "brute_body", "warden_core", "warden_ring", "warden_shield")
    if not args.no_preview and all(k in objs for k in need):
        group = []
        for name, p in (("swarmer_body", (0.95, 0, 1.25)), ("bomber_body", (1.9, 0, 0.9)), ("brute_base", (3.6, 0, 0)),
                        ("brute_body", V((3.6, 0, 0)) + BRUTE_PIVOT), ("warden_core", (8.0, 0, 2.7)),
                        ("warden_ring", (8.0, 0, 2.7)), ("warden_shield", (8.0, 0, 2.7))):
            place(objs[name], p)
            group.append(objs[name])
        for a in (120, 240):
            o = bpy.data.objects.new("warden_shield_g%d" % a, objs["warden_shield"].data)
            o.location = core.scene_pos((8.0, 0, 2.7))
            o.rotation_euler = (0, rad(a), 0)
            bpy.context.scene.collection.objects.link(o)
            group.append(o)
        robot = os.path.join(args.out, "robot.glb")
        if os.path.exists(robot):
            before = set(bpy.data.objects)
            bpy.ops.import_scene.gltf(filepath=robot)
            for o in set(bpy.data.objects) - before:
                if o.type == "MESH":
                    o.location = (0, 0, 0.62)
                    group.append(o)
        preview.shots(group, args, "combat_group", color="cyan", lit_az=80, lit_el=4, day_az=70, day_el=8, lens=85,
                      light_pos=(0.3, 0.3, 0.9), light_power=0.2, margin=0.92)
        preview.shots(group, args, "combat_game", color="cyan", lit_az=90, lit_el=0, lens=85, margin=0.6, day=False)


if __name__ == "__main__":
    main()
