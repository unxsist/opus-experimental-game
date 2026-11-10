"""SPARK threats: enemies, traps and puzzle pieces. The enemies are the machine's immune system,
the sinister counterpart of the hero: near-black gunmetal armor (Enemy_Shell), chipped hazard
paint (Hazard_Paint), brass and bare-metal mechanics and ONE big red eye each (Emissive_Enemy).
Parts that the game animates are separate assets with their own pivots.

  enemies   mite_body, mite_wheel        ground crawler on one toothed wheel; origin: the axle
            drone_body, drone_rotor      hovering sentry; origin: pod center / rotor spin axis
            turret_base, turret_head     floor turret; origin: floor center / aim pivot
  traps     saw_blade, saw_track_1       1.6 m saw (axis Y) and the slotted rail it rides in
            spring_base, spring_top      launch pad; origin: floor center / underside of the plate
            crumble_plate_1              brittle 1 m catwalk tile (placement like platform_grate_*)
  puzzles   socket_lamp                  wall socket the player lights; origin: lens center
            door_segment_1, door_frame_cap   blast door, tiles in Z, and its lintel
            lift_platform_3              moving platform (placement like platform_grate_*)
            power_cell                   collectible energy cell; origin: center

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

DARK, RUST, BARE, BRASS = "Hull_Dark", "Hull_Rust", "Metal_Bare", "Metal_Brass"
RUBBER, GLASS = "Rubber_Black", "Glass_Dark"
LAMP, LINE, CRYSTAL = "Emissive_Lamp", "Emissive_Line", "Crystal"
SHELL, HAZ, EYE = "Enemy_Shell", "Hazard_Paint", "Emissive_Enemy"
XZ = Matrix(((1, 0, 0, 0), (0, 0, -1, 0), (0, 1, 0, 0), (0, 0, 0, 1)))   # local (x, y, z) -> world (x, -z, y)
X, Y, Z = V((1, 0, 0)), V((0, 1, 0)), V((0, 0, 1))
O = V((0, 0, 0))
rad = math.radians


# ----------------------------------------------------------------------------------------------
# helpers
# ----------------------------------------------------------------------------------------------
def ypl(yc, t):
    """Matrix for hard.plate: outline in (x, z), thickness t centered on y = yc."""
    return Matrix.Translation((0, yc + t / 2, 0)) @ XZ


def xpl(xc, t):
    """Matrix for hard.plate: outline in (y, z), thickness t centered on x = xc."""
    return core.frame_matrix(Y, Z, X, (xc - t / 2, 0, 0))


def rpoly(pts, radii, seg=3):
    """hard.round_poly, but corners with radius 0 stay sharp (no duplicate points)."""
    n = len(pts)
    out = []
    for i in range(n):
        r = radii[i] if isinstance(radii, (list, tuple)) else radii
        if r <= 1e-4:
            out.append(tuple(pts[i]))
            continue
        p0, p1, p2 = Vector(pts[i - 1]), Vector(pts[i]), Vector(pts[(i + 1) % n])
        d0 = min(r, (p1 - p0).length * 0.45)
        d1 = min(r, (p2 - p1).length * 0.45)
        a = p1 + (p0 - p1).normalized() * d0
        c = p1 + (p2 - p1).normalized() * d1
        for k in range(seg + 1):
            t = k / seg
            q = a * (1 - t) ** 2 + p1 * (2 * t * (1 - t)) + c * t * t
            out.append((q.x, q.y))
    return out


def clip_rect(poly, x0, x1, y0, y1):
    """Sutherland-Hodgman clip of a convex polygon to a rectangle."""
    def clip(pts, inside, cut):
        out = []
        for i in range(len(pts)):
            a, c = pts[i - 1], pts[i]
            ia, ic = inside(a), inside(c)
            if ia != ic:
                out.append(cut(a, c))
            if ic:
                out.append(c)
        return out

    def cx(xv):
        return lambda a, c: (xv, a[1] + (c[1] - a[1]) * (xv - a[0]) / (c[0] - a[0]))

    def cy(yv):
        return lambda a, c: (a[0] + (c[0] - a[0]) * (yv - a[1]) / (c[1] - a[1]), yv)

    pts = list(poly)
    for inside, cut in ((lambda p: p[0] >= x0, cx(x0)), (lambda p: p[0] <= x1, cx(x1)),
                        (lambda p: p[1] >= y0, cy(y0)), (lambda p: p[1] <= y1, cy(y1))):
        pts = clip(pts, inside, cut)
        if len(pts) < 3:
            return []
    clean = []
    for p in pts:
        if not clean or math.hypot(p[0] - clean[-1][0], p[1] - clean[-1][1]) > 2e-3:
            clean.append(p)
    if len(clean) > 2 and math.hypot(clean[0][0] - clean[-1][0], clean[0][1] - clean[-1][1]) < 2e-3:
        clean.pop()
    return clean


def hazard(b, m, u0, u1, v0, v1, pitch=0.11, d=0.0, t=0.004, slant=1.0, mat=HAZ, duty=0.5):
    """Diagonal warning stripes as thin plates on the plane of `m` (local z = out of the surface)
    at height d. The surface underneath supplies the dark stripes."""
    h = v1 - v0
    sh = h * slant
    k0 = int(math.floor((min(0.0, -sh)) / pitch)) - 1
    k1 = int(math.ceil((u1 - u0 + max(0.0, -sh)) / pitch)) + 1
    for k in range(k0, k1 + 1):
        x = u0 + k * pitch
        poly = clip_rect([(x, v0), (x + pitch * duty, v0), (x + pitch * duty + sh, v1), (x + sh, v1)], u0, u1, v0, v1)
        if len(poly) < 3 or abs(hard.poly_area(poly)) < 4e-4:
            continue
        hard.plate(b, poly, t + 0.003, mat, m=m, ch=0.0012, z0=d - 0.003)


def chevron(cx, cy, w, h, th, up=True):
    s = 1 if up else -1
    return [(cx - w / 2, cy - s * h / 2), (cx - w / 2, cy - s * (h / 2 - th)), (cx, cy + s * h / 2),
            (cx + w / 2, cy - s * (h / 2 - th)), (cx + w / 2, cy - s * h / 2), (cx, cy + s * (h / 2 - th))]


def flat(faces):
    for f in faces:
        for e in f.edges:
            e.smooth = False


def eye(b, o, ax, R, ref=(0, 1, 0), seg=32, back=0.02, brow=None, brow_mat=SHELL):
    """The enemy eye: an armored barrel of radius R along `ax` from o, a recessed red band, a bare
    steel rim and a big red dome with a dark pupil. brow = (a0, a1, reach): a heavy hood over the
    top (degrees in the lathe frame: 0 = ref, 90 = ax x ref). Returns the dome tip."""
    o, ax = V(o), V(ax).normalized()
    L = R * 0.5
    hard.lathe(b, [(0, -back), (R, -back), (R, L * 0.22)], o, ax, SHELL, seg, ref)
    hard.lathe(b, [(R, L * 0.22), (R * 0.96, L * 0.27), (R * 0.96, L * 0.59), (R, L * 0.64)], o, ax, EYE, seg, ref)
    hard.lathe(b, [(R, L * 0.64), (R, L * 0.67), (R * 1.07, L * 0.74), (R * 1.07, L * 0.95), (R * 1.02, L),
                   (R * 0.90, L), (R * 0.86, L * 0.94), (R * 0.86, L * 0.82)], o, ax, BARE, seg, ref)
    rd, h0, bulge = R * 0.86, L * 0.82, R * 0.64
    dome = [(rd * math.cos(math.pi / 2 * k / 9), h0 + bulge * math.sin(math.pi / 2 * k / 9)) for k in range(10)]
    dome[-1] = (0.0, h0 + bulge)
    hard.lathe(b, dome, o, ax, EYE, seg, ref)
    # a vertical slit pupil riding just proud of the dome
    m = hard.axis_matrix(o, ax, ref)
    sa, sc = rd * 0.17, rd * 0.66

    def slit(s, t):
        th = 2 * math.pi * s
        u, v = t * sa * math.cos(th), t * sc * math.sin(th)
        h = h0 + bulge * math.sqrt(max(0.0, 1 - (u * u + v * v) / (rd * rd))) + 0.0045 - 0.0075 * t * t
        return m @ V((u, v, h))
    faces, _ = b.surface(slit, 18, 3, GLASS, closed_u=True)
    if faces[0].normal.dot(ax) < 0:
        bmesh.ops.reverse_faces(b.bm, faces=faces)
    b.uv_box(faces)
    if brow:
        a0, a1, reach = brow

        def hood(t):
            e = L * 0.80 + reach * math.sin(math.pi * t) ** 1.3
            return [(R * 1.075, -back * 0.5), (R * 1.24, -back * 0.5), (R * 1.24, e - R * 0.10), (R * 1.18, e),
                    (R * 1.075, e)]
        hard.arc_solid(b, hood, o, ax, rad(a0), rad(a1), brow_mat, seg=16, ref=ref)
    return o + ax * (h0 + bulge)


def fender(b, C, r_out, w, a0, a1, mat, seg=10, crown=0.02, th=0.045, skirt=0.13, ch=0.012):
    """Armor plate bent around the Y axis through C (angles from +X toward +Z), slightly crowned
    across its width 2w, with skirts down both sides."""
    prof = [(r_out - skirt, -w), (r_out - ch, -w), (r_out, -w + ch), (r_out + crown, -w * 0.45),
            (r_out + crown, w * 0.45), (r_out, w - ch), (r_out - ch, w), (r_out - skirt, w),
            (r_out - skirt, w - 0.03), (r_out - th, w - 0.03), (r_out - th, -w + 0.03), (r_out - skirt, -w + 0.03)]
    return hard.arc_solid(b, prof, C, (0, -1, 0), rad(a0), rad(a1), mat, seg, ref=(1, 0, 0))


def fender_r(r_out, w, y, crown=0.02, ch=0.012):
    """Outer radius of a fender at lateral position y."""
    return r_out + crown * clamp((w - ch - abs(y)) / (w - ch - 0.45 * w))


def fender_band(b, C, r_out, w, a0, a1, mat, crown=0.02, inset=0.03, lift=0.003, seg=4):
    ws = w - inset
    rs = fender_r(r_out, w, ws, crown) + lift
    prof = [(r_out - 0.012, -ws), (rs, -ws), (r_out + crown + lift, -w * 0.45), (r_out + crown + lift, w * 0.45),
            (rs, ws), (r_out - 0.012, ws)]
    return hard.arc_solid(b, prof, C, (0, -1, 0), rad(a0), rad(a1), mat, seg, ref=(1, 0, 0))


def fender_rivets(b, C, r_out, w, a0, a1, n, crown=0.02, inset=0.05, r=0.011):
    for s in (-1, 1):
        y = s * (w - inset)
        rr = fender_r(r_out, w, y, crown)
        for i in range(n):
            a = rad(lerp(a0, a1, (i + 0.5) / n))
            hard.rivet(b, V(C) + V((rr * math.cos(a), y, rr * math.sin(a))),
                       V((math.cos(a), s * 0.18, math.sin(a))).normalized(), r, BARE, seg=6)


def spike(b, p, n, r=0.036, h=0.095, mat=BARE):
    faces = hard.lathe(b, [(r * 1.25, -0.012), (r * 1.25, 0.006), (r, 0.014), (r * 0.55, h * 0.5), (0, h)], p, n, mat, 8)
    return faces


# ----------------------------------------------------------------------------------------------
# rust mite
# ----------------------------------------------------------------------------------------------
MITE_R = 0.30          # wheel radius over the teeth = axle height above the ground
MITE_EYE_O = V((0.315, 0, 0.262))
MITE_EYE_AX = V((math.cos(rad(-8)), 0, math.sin(rad(-8))))


def build_mite_body():
    b = core.Builder("mite_body")
    C1, C = V((0.02, 0, 0.08)), V((-0.03, 0, 0.08))
    w = 0.225
    # mudguard: the frame everything hangs from, wrapped close over the wheel
    g = [(0.318, -0.155), (0.328, -0.165), (0.42, -0.165), (0.43, -0.155), (0.43, 0.155), (0.42, 0.165),
         (0.328, 0.165), (0.318, 0.155)]
    hard.arc_solid(b, g, O, (0, -1, 0), rad(24), rad(172), DARK, seg=20, ref=(1, 0, 0))
    # carapace: three overlapping plates, each tucked under the one in front
    plates = ((C1, 0.46, w, 50, 100), (C, 0.435, w - 0.006, 92, 152), (C, 0.415, w - 0.012, 144, 205))
    for (c, r, ww, a0, a1) in plates:
        fender(b, c, r, ww, a0, a1, SHELL, seg=10)
        fender_rivets(b, c, r, ww, a0 + 3, a1 - 3, 5)
    for (a0, a1) in ((57, 64), (68, 75)):
        fender_band(b, C1, 0.46, w, a0, a1, HAZ)
    fender_band(b, C, 0.415, w - 0.012, 186, 197, HAZ)
    for (c, r, a, sc) in ((C, 0.435 + 0.014, 122, 1.0), (C, 0.415 + 0.014, 160, 0.8)):
        d = V((math.cos(rad(a)), 0, math.sin(rad(a))))
        spike(b, c + d * r, d, 0.04 * sc, 0.105 * sc)
    # the eye, glaring a little downward from under the front plate
    eye(b, MITE_EYE_O, MITE_EYE_AX, 0.125, back=0.012, brow=(22, 158, 0.065))
    # mandibles either side of the wheel's leading edge
    out = rpoly([(0.30, 0.165), (0.405, 0.15), (0.472, 0.07), (0.468, -0.055), (0.425, 0.02), (0.375, 0.075),
                 (0.315, 0.105)], [0.01, 0.02, 0.03, 0.0, 0.02, 0.02, 0.01])
    for s in (-1, 1):
        hard.plate(b, out, 0.036, HAZ, m=ypl(s * 0.105, 0.036), ch=0.006)
        hard.bolt(b, (0.345, s * 0.123, 0.125), (0, s, 0), 0.011, BARE)
    # feelers
    for s in (-1, 1):
        p0, p1, p2 = V((0.27, s * 0.075, 0.385)), V((0.36, s * 0.10, 0.50)), V((0.465, s * 0.125, 0.50))
        pts = [p0 * (1 - t) ** 2 + p1 * (2 * t * (1 - t)) + p2 * t * t for t in [k / 8 for k in range(9)]]
        b.tube(pts, [lerp(0.009, 0.0055, k / 8) for k in range(9)], BARE, sides=6)
        hard.sphere(b, pts[-1], 0.014, BRASS, 8, 5)
    # fork arms down to the axle, hub caps, struts
    arm = rpoly([(0.07, -0.06), (0.085, 0.04), (0.03, 0.36), (-0.23, 0.36), (-0.215, 0.24), (-0.085, 0.0),
                 (-0.045, -0.07), (0.02, -0.09)], 0.03)
    for s in (-1, 1):
        ax = V((0, s, 0))
        hard.plate(b, arm, 0.03, SHELL, m=ypl(s * 0.187, 0.03), ch=0.006, holes=[hard.circle(0.04, 14, -0.09, 0.245)])
        hard.ring(b, ax * 0.196, ax, 0.05, 0.088, 0.018, HAZ, seg=20, ch=0.005, ref=X)
        hard.lathe(b, [(0, 0.19), (0.058, 0.19), (0.058, 0.226), (0.05, 0.234), (0.028, 0.234), (0.028, 0.246),
                       (0.022, 0.25), (0, 0.25)], O, ax, BRASS, 16, X)
        for (x, z) in ((0.005, 0.30), (-0.17, 0.315), (0.045, 0.16)):
            hard.rivet(b, (x, s * 0.202, z), ax, 0.011, BARE, seg=6)
        p0, p1 = V((-0.185, s * 0.224, 0.315)), V((0.03, s * 0.224, 0.115))
        mid = p0.lerp(p1, 0.55)
        hard.cyl(b, p0, mid, 0.024, BRASS, 12, ch=0.004)
        hard.cyl(b, p0.lerp(p1, 0.5), p1, 0.012, BARE, 8)
        for p in (p0, p1):
            hard.cyl(b, V((p.x, s * 0.198, p.z)), V((p.x, s * 0.246, p.z)), 0.021, BARE, 10, ch=0.003)
    return core.finalize(b, sharp_angle=44.0)


def build_mite_wheel():
    b = core.Builder("mite_wheel")
    R, RT, hw = 0.235, MITE_R, 0.15
    # drum: brass hub caps, dished webs with a hazard ring, a ribbed tread
    side = [(0.0, -0.154), (0.045, -0.154), (0.055, -0.146), (0.055, -0.128)]
    web = [(0.055, -0.128), (0.075, -0.128), (0.085, -0.112), (0.15, -0.112)]
    haz = [(0.15, -0.112), (0.158, -0.122), (0.205, -0.135), (0.212, -0.15)]
    rim = [(0.212, -0.15), (R - 0.008, -0.15), (R, -0.142)]

    def mirror(prof):
        return [(r, -h) for r, h in reversed(prof)]

    tread = [(R, -0.142)]
    for k in range(5):
        h = -0.142 + 0.284 * (k + 0.5) / 5
        tread += [(R, h - 0.02), (R - 0.012, h - 0.012), (R - 0.012, h + 0.012), (R, h + 0.02)]
    tread.append((R, 0.142))
    hard.lathe_mats(b, [(BRASS, side), (SHELL, web), (HAZ, haz), (SHELL, rim), (RUBBER, tread), (SHELL, mirror(rim)),
                        (HAZ, mirror(haz)), (SHELL, mirror(web)), (BRASS, mirror(side))], O, Y, 36, X)
    for s in (-1, 1):
        hard.bolt(b, (0, s * 0.154, 0), (0, s, 0), 0.014, BARE, ref=X)
        for k in range(5):
            m = Matrix.Rotation(2 * math.pi * k / 5 + 0.3, 4, "Y")
            hard.cbox(b, (0.06, s * 0.125 - 0.016, -0.014), (0.152, s * 0.125 + 0.016, 0.014), BARE, 0.005, m=m)
    # teeth: nine hooked cleats, each split by a groove
    tooth = [(-0.058, R - 0.02), (0.05, R - 0.02), (0.052, R + 0.022), (0.026, RT), (-0.006, RT), (-0.05, R + 0.03)]
    n = 9
    for k in range(n):
        for (yc, t) in ((-0.076, 0.118), (0.076, 0.118)):
            m = Matrix.Rotation(2 * math.pi * k / n, 4, "Y") @ ypl(yc, t)
            hard.plate(b, tooth, t, BARE, m=m, ch=0.007)
    return core.finalize(b, sharp_angle=44.0)


# ----------------------------------------------------------------------------------------------
# sentry drone
# ----------------------------------------------------------------------------------------------
DRONE_ROTOR = V((-0.03, 0, 0.215))


def build_drone_body():
    b = core.Builder("drone_body")
    hard.lathe(b, [(0, -0.21), (0.06, -0.21), (0.10, -0.185), (0.15, -0.11), (0.176, -0.02), (0.18, 0.05),
                   (0.172, 0.11), (0.15, 0.142), (0.0, 0.142)], O, X, SHELL, 28, Y)
    # four armor plates clamped around the pod, hazard paint on the leading edge of the upper pair
    m = hard.axis_matrix(O, X, Y)
    plate = [(0.165, -0.105), (0.192, -0.105), (0.198, -0.095), (0.198, 0.088), (0.192, 0.098), (0.165, 0.098)]
    for (a0, a1, top) in ((14, 70, True), (110, 166, True), (194, 250, False), (290, 346, False)):
        hard.arc_solid(b, plate, O, X, rad(a0), rad(a1), SHELL, seg=7, ref=Y)
        if top:
            hard.arc_solid(b, [(0.19, 0.035), (0.2015, 0.035), (0.2015, 0.082), (0.19, 0.082)], O, X, rad(a0 + 2.5),
                           rad(a1 - 2.5), HAZ, seg=6, ref=Y)
        for a in (a0 + 7, a1 - 7):
            for h in (-0.078, 0.012 if top else 0.07):
                n = m.to_3x3() @ V((math.cos(rad(a)), math.sin(rad(a)), 0))
                hard.rivet(b, m @ V((0.198 * math.cos(rad(a)), 0.198 * math.sin(rad(a)), h)), n, 0.009, BARE, seg=6)
    eye(b, (0.125, 0, 0), X, 0.128, back=0.012, brow=(18, 162, 0.06))
    # side ports: the hero's portholes gone dark
    for s in (-1, 1):
        ax = V((0, s, 0))
        hard.lathe(b, [(0.0, 0.16), (0.078, 0.16), (0.078, 0.187), (0.07, 0.195), (0.054, 0.195), (0.05, 0.188)], O, ax, BRASS, 24, X)
        hard.lathe(b, [(0.05, 0.188), (0.03, 0.192), (0, 0.193)], O, ax, GLASS, 24, X)
        hard.bolt_circle(b, ax * 0.195, ax, 0.064, 6, 0.006, BARE, ref=X)
    # rotor mast
    hard.lathe(b, [(0, 0.15), (0.075, 0.15), (0.075, 0.176), (0.05, 0.19), (0.03, 0.19), (0.03, 0.215), (0, 0.215)],
               (DRONE_ROTOR.x, 0, 0), Z, BARE, 16)
    # tail: thruster ring and a hazard fin
    hard.ring(b, (-0.165, 0, 0), -X, 0.06, 0.092, 0.06, BARE, seg=20, ch=0.007, ref=Y)
    fin = rpoly([(-0.14, 0.085), (-0.29, 0.185), (-0.375, 0.185), (-0.335, 0.03), (-0.375, -0.115), (-0.30, -0.125),
                 (-0.15, -0.06)], [0.02, 0.02, 0.012, 0.04, 0.012, 0.02, 0.02])
    hard.plate(b, fin, 0.032, HAZ, m=ypl(0, 0.032), ch=0.006, holes=[hard.circle(0.026, 12, -0.30, 0.125),
                                                                   hard.circle(0.022, 12, -0.305, -0.075)])
    boom = rpoly([(-0.14, -0.03), (-0.35, 0.008), (-0.365, 0.03), (-0.35, 0.052), (-0.14, 0.06)], [0.0, 0.01, 0.008, 0.01, 0.0])
    hard.plate(b, boom, 0.05, SHELL, m=ypl(0, 0.05), ch=0.008)
    for (x, z, y) in ((-0.245, 0.125, 0.016), (-0.25, -0.075, 0.016), (-0.22, 0.02, 0.025), (-0.31, 0.027, 0.025)):
        for s in (-1, 1):
            hard.rivet(b, (x, s * y, z), (0, s, 0), 0.009, BARE, seg=6)
    # belly mount and three hooked claws: two in front, one behind, closing like a grab
    hard.cbox(b, (-0.125, -0.115, -0.205), (0.135, 0.115, -0.125), DARK, 0.018)
    hard.cyl(b, (0.07, -0.135, -0.165), (0.07, 0.135, -0.165), 0.036, BRASS, 14, ch=0.005)
    hard.cyl(b, (-0.07, -0.07, -0.165), (-0.07, 0.07, -0.165), 0.036, BRASS, 14, ch=0.005)
    front = rpoly([(0.03, -0.14), (0.115, -0.135), (0.20, -0.225), (0.185, -0.35), (0.075, -0.455), (0.115, -0.34),
                   (0.115, -0.26), (0.06, -0.205)], [0.02, 0.025, 0.04, 0.03, 0.0, 0.03, 0.03, 0.02])
    rear = rpoly([(-0.03, -0.14), (-0.115, -0.135), (-0.205, -0.215), (-0.20, -0.33), (-0.105, -0.43), (-0.135, -0.325),
                  (-0.125, -0.25), (-0.06, -0.205)], [0.02, 0.025, 0.04, 0.03, 0.0, 0.03, 0.03, 0.02])
    guard_f = [(0.105, -0.15), (0.20, -0.235), (0.195, -0.30), (0.125, -0.235)]
    guard_r = [(-0.105, -0.15), (-0.205, -0.225), (-0.205, -0.29), (-0.13, -0.23)]
    for yc in (-0.088, 0.088):
        hard.plate(b, front, 0.034, BARE, m=ypl(yc, 0.034), ch=0.006)
        hard.plate(b, guard_f, 0.05, HAZ, m=ypl(yc, 0.05), ch=0.005)
    hard.plate(b, rear, 0.046, BARE, m=ypl(0, 0.046), ch=0.006)
    hard.plate(b, guard_r, 0.062, HAZ, m=ypl(0, 0.062), ch=0.005)
    return core.finalize(b, sharp_angle=44.0)


def build_drone_rotor():
    b = core.Builder("drone_rotor")
    hard.ring(b, O, Z, 0.352, 0.385, 0.05, SHELL, seg=48, ch=0.006)
    for k in range(6):
        a0 = rad(k * 60 + 8)
        hard.arc_solid(b, [(0.38, 0.007), (0.3895, 0.007), (0.3895, 0.043), (0.38, 0.043)], O, Z, a0, a0 + rad(30), HAZ, seg=5)
    hard.lathe(b, [(0, 0.0), (0.06, 0.0), (0.066, 0.006), (0.066, 0.04), (0.046, 0.058), (0.02, 0.07), (0, 0.072)], O, Z, BRASS, 18)
    for k in range(3):
        m = Matrix.Rotation(2 * math.pi * k / 3 + 0.4, 4, "Z") @ Matrix.Translation((0.207, 0, 0.026)) @ \
            Matrix.Rotation(rad(16), 4, "X")
        hard.cbox_c(b, (0, 0, 0), (0.31, 0.09, 0.010), BARE, 0.003, m=m)
        hard.cbox_c(b, (-0.105, 0, 0), (0.07, 0.10, 0.018), SHELL, 0.004, m=m)
    return core.finalize(b, sharp_angle=44.0)


# ----------------------------------------------------------------------------------------------
# floor turret
# ----------------------------------------------------------------------------------------------
TURRET_PIVOT = V((0, 0, 0.40))
TURRET_MUZZLE = V((0.445, 0, 0))


def build_turret_base():
    b = core.Builder("turret_base")
    blk = Block(b, (-0.5, -0.42, 0.0), (0.5, 0.42, 0.12), mat=SHELL, ch=0.015, bevel=0.01)
    f = blk["+y"]
    f.recess(-0.45, 0.45, 0.022, 0.098, 0.012, None, 0.008)
    for key in ("+x", "-x"):
        blk[key].recess(-0.37, 0.37, 0.022, 0.098, 0.012, None, 0.008)
    top = blk["+z"]
    for sx in (-1, 1):
        for sy in (-1, 1):
            top.bolt(sx * 0.445, sy * 0.365, 0.0, 0.024)
    blk.build()
    hazard(b, f.m, -0.445, 0.445, 0.027, 0.093, pitch=0.105, d=-0.012)
    # pedestal
    hard.plate(b, [(-0.40, 0.105), (0.40, 0.105), (0.24, 0.16), (-0.24, 0.16)], 0.62, SHELL, m=ypl(0, 0.62), ch=0.012)
    for s in (-1, 1):       # cooling ribs down both slopes
        for k in range(5):
            y = (k - 2) * 0.105
            hard.plate(b, [(s * 0.418, 0.113), (s * 0.262, 0.17), (s * 0.222, 0.17), (s * 0.372, 0.113)], 0.03, DARK,
                       m=ypl(y, 0.03), ch=0.005)
    # yoke cheeks with brass trunnion caps
    cheek = [(-0.225, 0.145), (0.225, 0.145)] + [(0.10 * math.cos(a), 0.40 + 0.10 * math.sin(a))
                                                 for a in [rad(lerp(-18, 198, k / 14)) for k in range(15)]]
    for s in (-1, 1):
        ax = V((0, s, 0))
        hard.plate(b, cheek, 0.06, SHELL, m=ypl(s * 0.235, 0.06), ch=0.008)
        pc = V((0, 0, TURRET_PIVOT.z))
        hard.ring(b, pc + ax * 0.26, ax, 0.05, 0.096, 0.012, HAZ, seg=24, ch=0.003, ref=X)
        hard.lathe(b, [(0, 0.255), (0.066, 0.255), (0.066, 0.282), (0.056, 0.292), (0.034, 0.292), (0.034, 0.306), (0, 0.308)],
                   pc, ax, BRASS, 20, X)
        hard.bolt_circle(b, pc + ax * 0.272, ax, 0.081, 6, 0.007, BARE, ref=X)
        for xg in (-0.15, 0.15):
            hard.plate(b, [(s * 0.262, 0.153), (s * 0.31, 0.153), (s * 0.262, 0.27)], 0.028, SHELL, m=xpl(xg, 0.028), ch=0.004)
        for xr in (-0.195, 0.195):
            hard.rivet(b, (xr, s * 0.265, 0.178), ax, 0.011, BARE, seg=6)
        # chevron under the trunnion, on the cheek's outer face
        hard.plate(b, chevron(0, 0.228, 0.22, 0.085, 0.036), 0.007, HAZ, m=ypl(s * 0.2655, 0.007), ch=0.0015)
    # junction box and feed cable on the camera side
    hard.cbox(b, (-0.475, 0.315, 0.112), (-0.335, 0.405, 0.175), DARK, 0.01)
    hard.bolt(b, (-0.405, 0.405, 0.145), (0, 1, 0), 0.014, BRASS)
    b.tube([(-0.345, 0.36, 0.15), (-0.30, 0.36, 0.155), (-0.27, 0.345, 0.15), (-0.25, 0.30, 0.135)], 0.015, RUBBER, sides=8)
    return core.finalize(b, sharp_angle=44.0)


def build_turret_head():
    b = core.Builder("turret_head")
    RS = 0.19
    prof = [(0, -0.165), (0.085, -0.165), (0.117, -0.15)]
    for k in range(1, 12):
        h = lerp(-0.15, 0.14, k / 12)
        prof.append((math.sqrt(RS * RS - h * h), h))
    prof += [(0.128, 0.14), (0, 0.14)]
    hard.lathe(b, prof, O, X, SHELL, 32, Y)
    eye(b, (0.125, 0, 0), X, 0.112, back=0.012)
    hard.ring(b, (-0.095, 0, 0), X, 0.15, 0.172, 0.022, BARE, seg=32, ch=0.004, ref=Y)
    hard.ring(b, (0.094, 0, 0), X, 0.13, 0.168, 0.016, BARE, seg=32, ch=0.004, ref=Y)
    mh = hard.axis_matrix(O, X, Y)
    for k in range(10):
        a = 2 * math.pi * (k + 0.5) / 10
        if abs(math.sin(a)) > 0.80:
            continue          # under the jaws
        h = 0.05
        r = math.sqrt(RS * RS - h * h)
        n = mh.to_3x3() @ V((r * math.cos(a), r * math.sin(a), h)).normalized()
        hard.rivet(b, mh @ V((r * math.cos(a), r * math.sin(a), h)), n, 0.009, BARE, seg=6)
    for s in (-1, 1):
        hard.cyl(b, (0, s * 0.15, 0), (0, s * 0.203, 0), 0.075, BARE, 20, ch=0.006)
    # hazard crest over the crown
    hard.arc_solid(b, [(0.18, -0.062), (0.199, -0.062), (0.204, -0.054), (0.204, 0.054), (0.199, 0.062), (0.18, 0.062)],
                   O, (0, -1, 0), rad(38), rad(142), HAZ, seg=12, ref=(1, 0, 0))
    for a in (48, 132):
        for s in (-1, 1):
            d = V((math.cos(rad(a)), 0, math.sin(rad(a))))
            hard.rivet(b, d * 0.204 + V((0, s * 0.036, 0)), d, 0.007, BARE, seg=6)
    # emitter jaws: two rails that clamp the eye and converge on the muzzle
    jaw = rpoly([(0.03, 0.155), (0.20, 0.166), (0.34, 0.131), (0.43, 0.094), (0.43, 0.062), (0.26, 0.086), (0.20, 0.126),
                 (0.10, 0.132)], [0.01, 0.03, 0.02, 0.008, 0.008, 0.02, 0.01, 0.01])
    for s in (-1, 1):
        hard.plate(b, [(x, s * z) for x, z in jaw], 0.07, SHELL, m=ypl(0, 0.07), ch=0.008)
        hard.cbox_c(b, (0.422, 0, s * 0.078), (0.046, 0.088, 0.046), BRASS, 0.007)
        for xc in (0.30, 0.355):
            zc = lerp(0.112, 0.096, (xc - 0.30) / 0.055)
            hard.cbox_c(b, (xc, 0, s * zc), (0.026, 0.09, 0.072), BRASS, 0.006)
    # heat sink
    for k in range(5):
        z = (k - 2) * 0.03
        hard.cbox(b, (-0.191, -0.075, z - 0.0065), (-0.15, 0.075, z + 0.0065), BARE, 0.003)
    hard.cbox(b, (-0.183, -0.03, -0.078), (-0.144, 0.03, 0.078), DARK, 0.005)
    return core.finalize(b, sharp_angle=44.0)


# ----------------------------------------------------------------------------------------------
# traps
# ----------------------------------------------------------------------------------------------
SAW_R = 0.80


def build_saw_blade():
    b = core.Builder("saw_blade")
    N, Rr = 20, 0.69
    da = 2 * math.pi / N
    out = []
    for k in range(N):
        a = k * da
        for (r, f) in ((Rr, 0.0), (Rr + 0.04, 0.45), (SAW_R, 0.82), (Rr + 0.035, 0.87), (Rr - 0.004, 0.94)):
            out.append((r * math.cos(a + f * da), r * math.sin(a + f * da)))
    holes = []
    for k in range(5):
        a = 2 * math.pi * k / 5 + 0.2
        holes.append(hard.circle(0.06, 14, 0.50 * math.cos(a), 0.50 * math.sin(a)))
        a2 = a + math.pi / 5
        ca, sa = math.cos(a2 + rad(55)), math.sin(a2 + rad(55))
        slot = hard.rrect(-0.075, -0.012, 0.075, 0.012, 0.0115, seg=3)
        holes.append([(0.585 * math.cos(a2) + x * ca - y * sa, 0.585 * math.sin(a2) + x * sa + y * ca) for x, y in slot])
    hard.plate(b, out, 0.028, BARE, m=ypl(0, 0.028), holes=holes, ch=0.0125)
    side = [(0, -0.05), (0.06, -0.05), (0.072, -0.044), (0.072, -0.038)]
    hub = [(0.072, -0.038), (0.20, -0.038), (0.212, -0.028), (0.212, 0.028), (0.20, 0.038), (0.072, 0.038)]
    hard.lathe_mats(b, [(BRASS, side), (SHELL, hub), (BRASS, [(r, -h) for r, h in reversed(side)])], O, Y, 36, X)
    for s in (-1, 1):
        ax = V((0, s, 0))
        hard.bolt_circle(b, ax * 0.038, ax, 0.14, 6, 0.017, BARE, ref=X)
        hard.bolt(b, ax * 0.05, ax, 0.011, BARE, washer=True, ref=X)
        for k in range(8):        # dashed hazard ring, so the spin reads
            a0 = rad(k * 45 + 4)
            hard.arc_solid(b, [(0.25, 0.018), (0.375, 0.018), (0.375, 0.0265), (0.25, 0.0265)], O, ax, a0, a0 + rad(27),
                           HAZ, seg=5, ref=X)
        hard.ring(b, ax * 0.008, ax, 0.20, 0.405, 0.0155, DARK, seg=48, ch=0.005, ref=X)      # stiffener disc
        hard.bolt_circle(b, ax * 0.0235, ax, 0.39, 10, 0.009, BARE, phase=0.3, kind="rivet", ref=X)
    return core.finalize(b, sharp_angle=44.0)


def build_saw_track():
    b = core.Builder("saw_track_1")
    back = Block(b, (0.0, -0.30, -0.10), (1.0, -0.036, 0.10), mat=DARK, ch=0.01, bevel=0.01)
    back.edge_mat[("+y", "+z")] = BARE
    back.edge_mat[("+y", "-z")] = BARE
    for key in ("+z", "-z"):
        t = back[key]
        t.recess(0.04, 0.96, -0.265, -0.10, 0.012, None, 0.008)
        t.rivet_row(0.0625, -0.066, 0.9375, -0.066, 0.0, 0.125, 0.009)
        for x in (0.25, 0.75):
            t.box(x - 0.05, x + 0.05, -0.25, -0.115, -0.014, -0.002, BARE, 0.004)
            t.bolt(x, -0.215, -0.002, 0.012, BRASS)
            t.bolt(x, -0.15, -0.002, 0.012, BRASS)
    back.build()
    front = Block(b, (0.0, 0.036, -0.10), (1.0, 0.10, 0.10), mat=DARK, ch=0.01, bevel=0.006)
    front.edge_mat[("-y", "+z")] = BARE
    front.edge_mat[("-y", "-z")] = BARE
    f = front["+y"]
    f.recess(0.03, 0.97, -0.058, 0.058, 0.008, SHELL, 0.006)
    for z in (-0.079, 0.079):
        f.rivet_row(0.0625, z, 0.9375, z, 0.0, 0.125, 0.008)
    front.build()
    hazard(b, f.m, 0.036, 0.964, -0.052, 0.052, pitch=0.125, d=-0.008)
    return core.finalize(b, sharp_angle=50.0)


SPRING_REST = V((0, 0, 0.18))


def build_spring_base():
    b = core.Builder("spring_base")
    blk = Block(b, (-0.5, -0.45, 0.0), (0.5, 0.45, 0.10), mat=SHELL, ch=0.014, bevel=0.008)
    f = blk["+y"]
    f.recess(-0.455, 0.455, 0.02, 0.08, 0.01, None, 0.006)
    for key in ("+x", "-x"):
        blk[key].recess(-0.40, 0.40, 0.02, 0.08, 0.01, None, 0.006)
    top = blk["+z"]
    for sx in (-1, 1):
        top.bolt(sx * 0.455, 0.0, 0.0, 0.02)
    blk.build()
    hazard(b, f.m, -0.45, 0.45, 0.024, 0.076, pitch=0.10, d=-0.01)
    # guide collar the spring disappears into, brass pressure ring, four buffer posts
    hard.ring(b, (0, 0, 0.09), Z, 0.15, 0.235, 0.09, DARK, seg=32, ch=0.012)
    hard.ring(b, (0, 0, 0.094), Z, 0.23, 0.268, 0.032, BRASS, seg=32, ch=0.007)
    hard.bolt_circle(b, V((0, 0, 0.126)), Z, 0.25, 8, 0.008, BARE)
    for sx in (-1, 1):
        for sy in (-1, 1):
            p = V((sx * 0.38, sy * 0.33, 0))
            hard.lathe(b, [(0, 0.09), (0.062, 0.09), (0.062, 0.128), (0.052, 0.14), (0.04, 0.14)], p, Z, BARE, 16)
            hard.lathe(b, [(0.04, 0.136), (0.046, 0.14), (0.046, 0.172), (0.04, 0.18), (0, 0.18)], p, Z, RUBBER, 16)
    pts = [(-0.27, 0.405, 0.09), (-0.27, 0.405, 0.125), (-0.255, 0.405, 0.142), (0.255, 0.405, 0.142), (0.27, 0.405, 0.125),
           (0.27, 0.405, 0.09)]
    b.tube(pts, 0.017, BRASS, sides=10)
    hard.cbox_c(b, (0, 0.405, 0.142), (0.07, 0.06, 0.06), BARE, 0.008)
    return core.finalize(b, sharp_angle=46.0)


def build_spring_top():
    b = core.Builder("spring_top")
    T = 0.07
    blk = Block(b, (-0.48, -0.43, 0.0), (0.48, 0.43, T), mat=SHELL, ch=0.012, bevel=0.008)
    for key in ("+y", "-y", "+x", "-x"):
        blk.face_mat[key] = HAZ
    blk.build()
    f = blk["+y"]
    for k in range(7):          # dark "up" chevrons along the yellow front edge
        hard.plate(b, chevron((k - 3) * 0.125, T / 2, 0.088, 0.046, 0.021), 0.005, RUBBER, m=f.m, ch=0.001, z0=-0.002)
    top = blk["+z"]
    for s in (-1, 1):           # hazard chevrons on the deck, pointing at the launch ring
        for (xc, wd) in ((0.415, 0.52), (0.345, 0.40)):
            ch_ = [(s * (xc + py), px) for (px, py) in chevron(0, 0, wd, 0.085, 0.04, up=False)]
            hard.plate(b, ch_, 0.006, HAZ, m=top.m, ch=0.0012, z0=-0.003)
    hard.ring(b, (0, 0, T - 0.008), Z, 0.168, 0.20, 0.022, BRASS, seg=40, ch=0.005)
    hard.ring(b, (0, 0, T - 0.008), Z, 0.198, 0.252, 0.020, LINE, seg=40, ch=0.004)
    hard.ring(b, (0, 0, T - 0.008), Z, 0.25, 0.282, 0.022, BRASS, seg=40, ch=0.005)
    hard.lathe(b, [(0, T - 0.004), (0.17, T - 0.004), (0.17, T + 0.004), (0.12, T + 0.008), (0, T + 0.008)], O, Z, DARK, 40)
    hard.bolt_circle(b, V((0, 0, T + 0.007)), Z, 0.095, 6, 0.012, BARE)
    hard.bolt(b, (0, 0, T + 0.008), Z, 0.03, BARE)
    # piston rod and coil hang below the plate and hide in the base collar at rest
    hard.cyl(b, (0, 0, -0.172), (0, 0, 0.01), 0.055, BARE, 16, ch=0.006)
    turns, n = 3.5, 46
    pts = [(0.106 * math.cos(2 * math.pi * turns * k / n), 0.106 * math.sin(2 * math.pi * turns * k / n),
            lerp(-0.165, -0.004, k / n)) for k in range(n + 1)]
    b.tube(pts, 0.013, BARE, sides=6)
    return core.finalize(b, sharp_angle=46.0)


def build_crumble():
    """The catwalk of build_platforms.py, rotten: same stringer anatomy (web with lightening holes,
    riveted flanges), but cracked through, bitten, with flanges and grating bars snapped."""
    b = core.Builder("crumble_plate_1")
    zt, zb, g = -0.03, -0.27, 0.017
    crack = [(0.497, zt), (0.513, -0.064), (0.478, -0.10), (0.508, -0.136), (0.47, -0.172), (0.501, -0.206),
             (0.479, -0.24), (0.497, zb)]
    left = [(0.0, zt), (0.0, zb)] + list(reversed(crack))
    right = [(x + g + 0.004 * math.sin(k * 2.3), z) for k, (x, z) in enumerate(crack)] + \
        [(0.698, zb), (0.716, -0.222), (0.74, -0.176), (0.766, -0.196), (0.79, -0.238), (0.806, zb), (1.0, zb), (1.0, zt)]
    for (yf, s) in ((1.0, 1), (-1.0, -1)):
        yc = yf - s * 0.057
        hard.plate(b, left, 0.026, RUST, m=ypl(yc, 0.026), ch=0.005,
                   holes=[hard.circle(0.068, 18, 0.125, -0.15), hard.circle(0.068, 18, 0.375, -0.15)])
        hard.plate(b, right, 0.026, RUST, m=ypl(yc, 0.026), ch=0.005,
                   holes=[hard.circle(0.068, 18, 0.625, -0.15), hard.circle(0.068, 18, 0.875, -0.15)])
        y0, y1 = sorted((yf, yf - s * 0.10))
        hard.cbox(b, (0.0, y0, -0.040), (0.492, y1, 0.0), RUST, 0.008)          # top flange, snapped at the crack
        hard.cbox(b, (0.522, y0, -0.040), (1.0, y1, 0.0), RUST, 0.008)
        m = Matrix.Translation((0.0, 0.0, -0.264)) @ Matrix.Rotation(rad(5.5), 4, "Y")
        hard.cbox(b, (0.006, y0 + 0.004, -0.036), (0.41, y1 - 0.004, 0.0), RUST, 0.008, m=m)      # lower flange, sagging
        hard.cbox(b, (0.835, y0 + 0.004, -0.30), (1.0, y1 - 0.004, -0.262), RUST, 0.008)
        for x0 in (0.005, 0.959):
            hard.cbox(b, (x0, y0 + 0.008, -0.262), (x0 + 0.036, y1 - 0.008, -0.036), RUST, 0.006)
        for i in range(8):
            if i not in (2, 5):
                hard.rivet(b, ((i + 0.5) / 8, yf, -0.020), (0, s, 0), 0.011, BARE)
        for x in (0.875, 0.9375):
            hard.rivet(b, (x, yf - s * 0.004, -0.281), (0, s, 0), 0.011, BARE)
    for x in (0.08, 0.92):
        hard.cbox(b, (x - 0.025, -0.91, -0.20), (x + 0.025, 0.91, -0.036), RUST, 0.006)
    # a snapped cross bearer hangs under the front edge, another lies askew further back
    m = Matrix.Translation((0.60, 0.93, -0.05)) @ Matrix.Rotation(rad(13), 4, "Y") @ Matrix.Rotation(rad(-5), 4, "X")
    hard.cbox(b, (-0.022, -0.022, -0.37), (0.022, 0.022, 0.0), RUST, 0.006, m=m)
    m = Matrix.Translation((0.52, -0.91, -0.12)) @ Matrix.Rotation(rad(-8), 4, "X") @ Matrix.Rotation(rad(-4), 4, "Z")
    hard.cbox(b, (-0.025, 0.0, -0.08), (0.025, 1.05, 0.08), RUST, 0.006, m=m)
    # grating with missing bars; three snapped ones droop from the front edge
    n, bar = 23, 0.008
    for i in range(n + 1):
        x = lerp(0.03, 0.97, i / n)
        if i in (5, 6, 13, 19):
            continue
        y0, y1 = -0.905, 0.905
        if i in (9, 10, 11):
            y1 = 0.08 + 0.13 * (i - 9)
            L = 0.905 - (y1 + 0.06)
            m = Matrix.Translation((x, 0.905, -0.017)) @ Matrix.Rotation(rad((11, 15, 8)[i - 9]), 4, "X")
            b.box((-bar / 2, -L, -0.017), (bar / 2, 0.0, 0.017), BARE, m=m, uv="box")
        if i in (15, 16):
            y0 = -0.22 - 0.1 * (i - 15)
        b.box((x - bar / 2, y0, -0.034), (x + bar / 2, y1, 0.0), BARE, uv="box")
    for (y, x0, x1) in ((-0.75, 0.025, 0.975), (-0.45, 0.50, 0.975), (-0.15, 0.025, 0.975), (0.15, 0.025, 0.36),
                        (0.45, 0.60, 0.975), (0.75, 0.025, 0.975)):
        b.box((x0, y - 0.007, -0.022), (x1, y + 0.007, -0.004), BARE, uv="box")
    return core.finalize(b, sharp_angle=50.0)


# ----------------------------------------------------------------------------------------------
# puzzle pieces
# ----------------------------------------------------------------------------------------------
def build_socket():
    b = core.Builder("socket_lamp")
    # eight-sided riveted back plate against the wall, a drum, a brass bezel and the lens
    hard.lathe(b, [(0, -0.30), (0.415, -0.30), (0.415, -0.262), (0.40, -0.248), (0, -0.248)], O, Y, DARK, 8, X)
    hard.bolt_circle(b, V((0, -0.248, 0)), Y, 0.352, 8, 0.02, BARE, phase=0.0, ref=X)
    hard.lathe(b, [(0.30, -0.26), (0.30, -0.06), (0.288, -0.045), (0.22, -0.045)], O, Y, DARK, 40, X)
    hard.ring(b, (0, -0.19, 0), Y, 0.29, 0.312, 0.035, BARE, seg=40, ch=0.005, ref=X)
    hard.lathe(b, [(0.21, -0.05), (0.305, -0.05), (0.305, -0.008), (0.29, 0.016), (0.25, 0.024), (0.226, 0.024),
                   (0.216, 0.014), (0.216, -0.004)], O, Y, BRASS, 40, X)
    lens = [(0.216 * math.cos(a), -0.004 + 0.105 * math.sin(a)) for a in [math.pi / 2 * k / 8 for k in range(9)]]
    lens[-1] = (0.0, 0.101)
    hard.lathe(b, lens, O, Y, LAMP, 40, X)
    hard.bolt_circle(b, V((0, 0.022, 0)), Y, 0.268, 8, 0.009, BARE, phase=math.pi / 8, ref=X)
    # two brass guard bars, like the hero's portholes
    for z in (0.08, -0.08):
        c = math.sqrt(0.262 ** 2 - z * z)
        pts = []
        for k in range(13):
            t = k / 12
            bow = math.sin(math.pi * t) ** 0.6
            pts.append(V((lerp(-c, c, t), 0.02 + 0.118 * bow, z * (1 + 0.08 * bow))))
        b.tube(pts, 0.012, BRASS, sides=10)
        for x in (-c, c):
            hard.cyl(b, V((x, 0.012, z)), V((x, 0.04, z)), 0.02, BRASS, 10, ch=0.004)
    # hood over the top, clamp latch, conduit down into the wall
    hard.arc_solid(b, [(0.30, -0.10), (0.335, -0.10), (0.335, 0.05), (0.325, 0.062), (0.30, 0.062)], O, Y, rad(215), rad(325),
                   DARK, seg=14, ref=X)
    hard.cbox(b, (-0.05, -0.215, 0.29), (0.05, -0.145, 0.345), BARE, 0.008)
    hard.bolt(b, (0, -0.145, 0.318), Y, 0.014, BRASS)
    b.tube([(0, -0.15, -0.28), (0, -0.15, -0.335), (0, -0.165, -0.36), (0, -0.25, -0.365)], 0.034, BRASS, sides=12)
    hard.ring(b, (0, -0.15, -0.315), Z, 0.03, 0.05, 0.03, BARE, seg=14, ch=0.005)
    for a in (45, 135, 225, 315):
        d = V((math.cos(rad(a)), 0, math.sin(rad(a))))
        m = core.frame_matrix(d, Y, d.cross(Y), d * 0.30)
        hard.plate(b, [(-0.01, -0.252), (0.085, -0.252), (-0.01, -0.12)], 0.024, DARK, m=m, ch=0.004, z0=-0.012)
    return core.finalize(b, sharp_angle=46.0)


def side_panels(b, blk, z0, z1, rib=True):
    for key in ("+x", "-x"):
        s = blk[key]
        for (a, c) in ((-2.9, -1.72), (-1.62, -0.44), (-0.34, 0.52)):
            s.recess(a, c, z0 + 0.07, z1 - 0.07, 0.04, None, 0.02)
            if rib:
                s.ribs(a + 0.03, c - 0.03, z0 + 0.074, z1 - 0.074, -0.044, -0.008, 2, DARK, width=0.07, vertical=False)
        s.recess(0.62, 0.935, z0 + 0.045, z1 - 0.045, 0.018, SHELL, 0.01)
        for z in (z0 + 0.035, z1 - 0.035):
            s.rivet_row(-2.9, z, 0.5, z, 0.0, 0.2, 0.012)


def side_hazard(b, blk, z0, z1):
    for key in ("+x", "-x"):
        hazard(b, blk[key].m, 0.626, 0.929, z0 + 0.051, z1 - 0.051, pitch=0.2, d=-0.018)


def build_door_segment():
    b = core.Builder("door_segment_1")
    blk = Block(b, (-0.30, -3.0, 0.0), (0.30, 1.0, 1.0), mat=DARK, ch=0.018, bevel=0.02)
    blk.edge_mat[("+y", "+x")] = BARE
    blk.edge_mat[("+y", "-x")] = BARE
    f = blk["+y"]
    f.recess(-0.255, -0.052, 0.05, 0.95, 0.024, SHELL, 0.012)
    f.recess(0.052, 0.255, 0.05, 0.95, 0.024, SHELL, 0.012)
    for x in (-0.278, 0.278):
        f.rivet_row(x, 0.1, x, 0.9, 0.0, 0.2, 0.011)
    side_panels(b, blk, 0.0, 1.0)
    blk.build()
    hazard(b, f.m, -0.249, -0.058, 0.056, 0.944, pitch=0.2, d=-0.024, slant=0.8)
    hazard(b, f.m, 0.058, 0.249, 0.056, 0.944, pitch=0.2, d=-0.024, slant=-0.8)
    side_hazard(b, blk, 0.0, 1.0)
    # the seam: a steel spine carrying a thin line of light, continuous when the segments stack
    f.box(-0.036, 0.036, 0.004, 0.996, -0.004, 0.012, BARE, 0.005)
    f.box(-0.011, 0.011, 0.009, 0.991, 0.006, 0.018, LINE, 0.003)
    for z in (0.25, 0.75):
        f.box(-0.05, 0.05, z - 0.035, z + 0.035, 0.0, 0.022, DARK, 0.005)
        for x in (-0.034, 0.034):
            f.bolt(x, z, 0.022, 0.008, BRASS)
    return core.finalize(b, sharp_angle=50.0)


def build_door_cap():
    b = core.Builder("door_frame_cap")
    blk = Block(b, (-0.60, -3.0, 0.0), (0.60, 1.0, 0.40), mat=DARK, ch=0.018, bevel=0.02)
    blk.edge_mat[("+y", "-z")] = BARE
    f = blk["+y"]
    f.recess(-0.545, 0.545, 0.05, 0.35, 0.024, SHELL, 0.012)
    for z in (0.026, 0.374):
        f.rivet_row(-0.55, z, 0.55, z, 0.0, 0.11, 0.01)
    side_panels(b, blk, 0.0, 0.40, rib=False)
    under = blk["-z"]
    under.recess(-0.32, 0.32, -2.95, 0.95, 0.03, RUBBER, 0.012)       # the slot the door rises into
    blk.build()
    hazard(b, f.m, -0.539, -0.15, 0.056, 0.344, pitch=0.16, d=-0.024, slant=1.0)
    hazard(b, f.m, 0.15, 0.539, 0.056, 0.344, pitch=0.16, d=-0.024, slant=-1.0)
    side_hazard(b, blk, 0.0, 0.40)
    # status lamp in a brass bezel
    f.lathe([(0, -0.03), (0.115, -0.03), (0.115, -0.008), (0.105, 0.0), (0.085, 0.0), (0.078, -0.008)], 0.0, 0.2, 0.0, BRASS, 28)
    f.lathe([(0.078, -0.008), (0.045, 0.004), (0, 0.007)], 0.0, 0.2, 0.0, LINE, 28)
    for a in range(6):
        ang = math.pi / 3 * a + math.pi / 6
        f.bolt(0.097 * math.cos(ang), 0.2 + 0.097 * math.sin(ang), 0.0, 0.006)
    return core.finalize(b, sharp_angle=50.0)


def build_lift():
    b = core.Builder("lift_platform_3")
    Wd = 3.0
    blk = Block(b, (0.0, -1.0, -0.30), (Wd, 1.0, 0.0), mat=DARK, ch=0.016, bevel=0.015)
    blk.edge_mat[("+y", "+z")] = BARE
    blk.edge_mat[("-y", "+z")] = BARE
    f = blk["+y"]
    f.recess(0.52, 2.48, -0.255, -0.065, 0.035, None, 0.012)
    f.recess(0.06, 0.44, -0.255, -0.065, 0.014, SHELL, 0.008)
    f.recess(2.56, 2.94, -0.255, -0.065, 0.014, SHELL, 0.008)
    f.rivet_row(0.0625, -0.032, Wd - 0.0625, -0.032, 0.0, 0.125, 0.011)
    for (u0, u1) in ((0.60, 1.36), (1.64, 2.40)):
        f.light_strip(u0, u1, -0.195, -0.125, -0.035, LINE, DARK, 0.02)
    for key in ("+x", "-x"):
        s = blk[key]
        s.recess(-0.88, 0.88, -0.255, -0.065, 0.03, None, 0.012)
        s.ribs(-0.85, 0.85, -0.252, -0.068, -0.034, -0.006, 7, DARK, width=0.05, ch=0.008)
    top = blk["+z"]
    for x in (1.0, 2.0):          # deck plate seams
        top.recess(x - 0.012, x + 0.012, -0.86, 0.86, 0.008, RUBBER, 0.004)
    for x in (0.07, 0.93, 1.07, 1.93, 2.07, 2.93):
        top.rivet_row(x, -0.8, x, 0.8, 0.0, 0.4, 0.011)
    under = blk["-z"]
    for xc in (0.75, 2.25):
        under.recess(xc - 0.36, xc + 0.36, -0.36, 0.36, 0.045, None, 0.015)
    blk.build()
    hazard(b, f.m, 0.066, 0.434, -0.249, -0.071, pitch=0.13, d=-0.014, slant=1.0)
    hazard(b, f.m, 2.566, 2.934, -0.249, -0.071, pitch=0.13, d=-0.014, slant=-1.0)
    # brass boss between the light strips
    f.lathe([(0, -0.038), (0.082, -0.038), (0.082, -0.012), (0.07, 0.0), (0.045, 0.0), (0.04, -0.01), (0, -0.01)],
            1.5, -0.16, 0.0, BRASS, 24)
    f.bolt(1.5, -0.16, -0.01, 0.022, BARE)
    # anti-slip bars on the deck (2 mm proud), low brass kick rails front and back
    for i in range(3):
        for k in range(6):
            x = i + 0.19 + k * 0.124
            hard.cbox(b, (x - 0.012, -0.80, -0.004), (x + 0.012, 0.80, 0.0025), BARE, 0.002)
    for y in (0.93, -0.93):
        pts = [(0.07, y, -0.01), (0.07, y, 0.06)] + [(0.07 + 0.03 * (1 - math.cos(a)), y, 0.06 + 0.03 * math.sin(a))
                                                    for a in [math.pi / 2 * k / 4 for k in range(1, 5)]]
        pts += [(Wd - p[0], p[1], p[2]) for p in reversed(pts)]
        b.tube(pts, 0.016, BRASS, sides=10)
        for x in (0.07, 0.75, 1.5, 2.25, Wd - 0.07):
            hard.lathe(b, [(0, -0.004), (0.034, -0.004), (0.034, 0.008), (0.024, 0.016), (0, 0.016)], (x, y, 0), Z, BRASS, 12)
            if 0.1 < x < Wd - 0.1:
                hard.cyl(b, (x, y, 0.0), (x, y, 0.09), 0.011, BRASS, 8)
    # lift pads underneath: a brass ring around a disc of light
    for xc in (0.75, 2.25):
        under.lathe([(0, -0.05), (0.30, -0.05), (0.30, -0.012), (0.285, -0.004), (0.24, -0.004), (0.232, -0.014)],
                    xc, 0.0, 0.0, BRASS, 32)
        under.lathe([(0.232, -0.014), (0.12, -0.008), (0, -0.007)], xc, 0.0, 0.0, LINE, 32)
        for a in range(8):
            ang = math.pi / 4 * a
            under.bolt(xc + 0.264 * math.cos(ang), 0.264 * math.sin(ang), -0.004, 0.009)
    return core.finalize(b, sharp_angle=50.0)


def build_power_cell():
    b = core.Builder("power_cell")
    # the cell itself: an eight-sided cut-crystal column, every facet flat. The waist ring is
    # turned half a step so the flanks break into triangles that catch the light.
    n = 8
    rings = []
    for (z, r, turn) in ((-0.168, 0.062, 0.0), (-0.142, 0.09, 0.0), (0.0, 0.083, 0.5), (0.142, 0.09, 0.0), (0.168, 0.062, 0.0)):
        rings.append(b.verts([(r * math.cos(2 * math.pi * (k + turn) / n), r * math.sin(2 * math.pi * (k + turn) / n), z)
                              for k in range(n)]))
    A, B, C, D, E = rings
    faces = [b.face(list(reversed(A)), CRYSTAL), b.face(list(E), CRYSTAL)]
    for k in range(n):
        k2 = (k + 1) % n
        faces.append(b.face([A[k], A[k2], B[k2], B[k]], CRYSTAL))
        faces.append(b.face([B[k], B[k2], C[k]], CRYSTAL))
        faces.append(b.face([B[k2], C[k2], C[k]], CRYSTAL))
        faces.append(b.face([C[k], C[k2], D[k2]], CRYSTAL))
        faces.append(b.face([C[k], D[k2], D[k]], CRYSTAL))
        faces.append(b.face([D[k], D[k2], E[k2], E[k]], CRYSTAL))
    hard.orient(b, faces)
    flat(faces)
    b.uv_box(faces)
    for s in (-1, 1):
        ax = Z * s
        hard.lathe(b, [(0.07, 0.146), (0.097, 0.146), (0.097, 0.158), (0.07, 0.158)], O, ax, GLASS, 20)
        hard.lathe(b, [(0.06, 0.155), (0.112, 0.155), (0.118, 0.161), (0.118, 0.195), (0.108, 0.205), (0.085, 0.208),
                       (0.085, 0.226), (0.07, 0.236), (0.0, 0.236)], O, ax, BRASS, 24)
        hard.bolt_circle(b, ax * 0.207, ax, 0.099, 6, 0.006, BARE)
    hard.lathe(b, [(0, 0.23), (0.034, 0.23), (0.034, 0.243), (0.026, 0.25), (0, 0.25)], O, Z, BARE, 14)     # contact stud
    hard.lathe(b, [(0, 0.23), (0.05, 0.23), (0.05, 0.244), (0.04, 0.25), (0, 0.25)], O, -Z, BARE, 6)        # hex foot
    hard.ring(b, (0, 0, -0.016), Z, 0.086, 0.104, 0.032, BRASS, seg=24, ch=0.005)
    for k in range(4):
        a = 2 * math.pi * k / 4 + math.pi / 4
        pts = [V((math.cos(a), math.sin(a), 0)) * (0.107 + 0.016 * math.cos(z / 0.17 * math.pi / 2)) + Z * z
               for z in (-0.17, -0.12, -0.06, 0.0, 0.06, 0.12, 0.17)]
        b.tube(pts, 0.0095, BRASS, sides=8)
    return core.finalize(b, sharp_angle=40.0)



# ----------------------------------------------------------------------------------------------
def r3(v):
    return [round(x, 4) for x in v]


def place(obj, p):
    obj.location = core.scene_pos(p)


def main():
    args = core.parse_args()
    core.reset_scene()
    objs = {}

    def want(*names):
        return any(core.wanted(args, n) for n in names)

    # ---------------- enemies ----------------
    if want("mite_body", "mite_wheel"):
        body, wheel = build_mite_body(), build_mite_wheel()
        objs["mite_body"], objs["mite_wheel"] = body, wheel
        tip = MITE_EYE_O + MITE_EYE_AX * 0.13
        core.ship(body, args, "enemy", "the wheel axle center; the ground is at z = -wheel_radius",
                  "Rust mite body, faces +X: three overlapping carapace plates with dorsal spikes over a mudguard "
                  "frame, fork arms with brass struts down to the axle, hazard mandibles and stripes, feelers, one "
                  "red eye (Emissive_Enemy) glaring 8 degrees downward. Yaw it 20-30 degrees toward the camera so "
                  "the eye shows. Clears the spinning wheel everywhere.",
                  wheel_radius=MITE_R, ground_z=-MITE_R, attach={"wheel": [0, 0, 0], "eye": r3(tip), "light": r3(tip),
                                                              "eye_forward": r3(MITE_EYE_AX)})
        core.ship(wheel, args, "enemy", "the axle center (shared with mite_body)",
                  "The mite's wheel: 0.30 m wide drum with nine hooked steel cleats, hazard rings and brass hubs. "
                  "Spin about spin_axis; rolling forward (+X) is a positive rotation about +Y in a right-handed "
                  "frame (top of the wheel moves toward +X).",
                  attach_to="mite_body", pivot_in_body=[0, 0, 0], spin_axis=[0, 1, 0], wheel_radius=MITE_R, teeth=9)
        preview.shots([body, wheel], args, "mite", color="amber", lit_az=62, lit_el=6, day_az=48, day_el=14, lens=70,
                      light_pos=(0.9, 0.5, 0.9), light_power=0.5, ground=False)
    if want("drone_body", "drone_rotor"):
        body, rotor = build_drone_body(), build_drone_rotor()
        objs["drone_body"], objs["drone_rotor"] = body, rotor
        core.ship(body, args, "enemy", "pod center",
                  "Sentry drone body, faces +X: armored pod with four clamped plates, one red eye under a heavy "
                  "brow, dark brass side ports, a hazard tail fin and three hooked claws under the belly. The rotor "
                  "sits on the mast at attach.rotor.",
                  attach={"rotor": r3(DRONE_ROTOR), "eye": [0.245, 0, 0], "light": [0.245, 0, 0], "eye_forward": [1, 0, 0]})
        core.ship(rotor, args, "enemy", "on the spin axis, at the underside of the ring (top of the mast)",
                  "Shrouded rotor, 0.78 m: a hazard-dashed ring, three pitched blades, brass hub. Spin about Z.",
                  attach_to="drone_body", pivot_in_body=r3(DRONE_ROTOR), spin_axis=[0, 0, 1])
        place(rotor, DRONE_ROTOR)
        preview.shots([body, rotor], args, "drone", color="cyan", lit_az=62, lit_el=6, day_az=48, day_el=14, lens=70,
                      light_pos=(0.9, 0.5, 0.9), light_power=0.5, ground=False)
        place(rotor, O)
    if want("turret_base", "turret_head"):
        base, head = build_turret_base(), build_turret_head()
        objs["turret_base"], objs["turret_head"] = base, head
        core.ship(base, args, "enemy", "floor center",
                  "Turret base, 1 m wide, 0.84 m deep, 0.5 m tall: hazard-striped plinth, ribbed pedestal, a yoke "
                  "with brass trunnion caps and a chevron on each cheek. The head pivots between the cheeks "
                  "(0.41 m apart) at attach.head.",
                  attach={"head": r3(TURRET_PIVOT)})
        core.ship(head, args, "enemy", "the aim pivot (trunnion axis); the barrel points +X",
                  "Turret head: an armored ball with one red eye clamped between two emitter jaws that converge on "
                  "the muzzle, hazard crest, heat sink at the back. Rotate about aim_axis to aim (positive pitch = "
                  "muzzle up = negative rotation about +Y, right-handed). Everything behind the jaws stays inside "
                  "0.205 m of the pivot, so the head clears the base anywhere in aim_range_deg (pitch, 0 = +X, "
                  "90 = straight up, 180 = facing -X). Total turret height with the head level: 0.61 m.",
                  aim_range_deg=[-15, 195],
                  attach_to="turret_base", pivot_in_base=r3(TURRET_PIVOT), aim_axis=[0, 1, 0], muzzle=r3(TURRET_MUZZLE),
                  forward=[1, 0, 0], attach={"eye": [0.23, 0, 0], "light": [0.23, 0, 0]})
        place(head, TURRET_PIVOT)
        preview.shots([base, head], args, "turret", color="amber", lit_az=64, lit_el=8, day_az=50, day_el=16, lens=70,
                      light_pos=(0.9, 0.5, 1.1), light_power=0.5)
        place(head, O)

    extra_assets(args, objs, want)

    # ---------------- the enemies next to the hero, for scale ----------------
    if not args.no_preview and all(k in objs for k in ("mite_body", "drone_body", "turret_base")):
        group = []
        place(objs["mite_body"], (-1.45, 0, MITE_R))
        place(objs["mite_wheel"], (-1.45, 0, MITE_R))
        place(objs["drone_body"], (-0.35, 0, 0.75))
        place(objs["drone_rotor"], V((-0.35, 0, 0.75)) + DRONE_ROTOR)
        place(objs["turret_base"], (0.95, 0, 0))
        place(objs["turret_head"], V((0.95, 0, 0)) + TURRET_PIVOT)
        group += [objs[k] for k in ("mite_body", "mite_wheel", "drone_body", "drone_rotor", "turret_base", "turret_head")]
        robot = os.path.join(args.out, "robot.glb")
        if os.path.exists(robot):
            before = set(bpy.data.objects)
            bpy.ops.import_scene.gltf(filepath=robot)
            for o in set(bpy.data.objects) - before:
                if o.type == "MESH":
                    o.location = (2.05, 0, 0.62)
                    group.append(o)
        preview.shots(group, args, "threats_group", color="cyan", lit_az=80, lit_el=4, day_az=66, day_el=10, lens=85,
                      light_pos=(0.5, 0.3, 1.2), light_power=0.25, margin=0.9)
        preview.shots(group, args, "threats_game", color="cyan", lit_az=90, lit_el=0, lens=85, margin=0.5, day=False)


def extra_assets(args, objs, want):
    def one(name, fn, cat, origin, notes, shot, **extra):
        if not want(name):
            return None
        o = fn()
        objs[name] = o
        core.ship(o, args, cat, origin, notes, **extra)
        if shot is not None:
            preview.shots(o, args, name, **shot)
        return o

    one("saw_blade", build_saw_blade, "trap", "center, on the spin axis (Y)",
        "Circular saw, 1.6 m over the tips of 20 hooked teeth, 28 mm plate with lightening holes and expansion "
        "slots, 0.12 m thick at the bolted hub, dashed hazard ring on both faces so the spin reads. Spin about Y; "
        "the teeth cut when the top of the blade moves toward -X (negative rotation about +Y, right-handed).",
        dict(color="amber", lit_az=74, lit_el=4, day_az=60, day_el=10, lens=70, light_pos=(0.2, 0.4, 0.9), light_power=0.35,
             ground=False),
        spin_axis=[0, 1, 0], radius=SAW_R, hub_radius=0.212)
    one("saw_track_1", build_saw_track, "trap", "left end, on the centerline (y = 0, z = 0); tiles in X",
        "Slotted rail, 1 m: a heavy back bar (y -0.30..-0.036) and a hazard-striped front bar (y +0.036..+0.10), "
        "0.2 m tall, with a 72 mm slot between them on the gameplay plane. The saw's plate runs in the slot and "
        "its hub (0.12 m thick) is swallowed by the two bars, so the blade shows above and below the rail. Put "
        "the saw's origin anywhere on the track's X axis.",
        dict(color="amber", lit_az=66, lit_el=14, day_az=55, day_el=22, lens=70, light_pos=(0.2, 0.5, 1.6), light_power=0.5),
        tile_size_m=[1, 0.4, 0.2], slot_y=[-0.036, 0.036])
    base = one("spring_base", build_spring_base, "trap", "floor center",
               "Launch pad base, 1.0 x 0.9 m, 0.18 m tall: hazard-striped plinth, a guide collar, four rubber buffer "
               "posts. The plate rests on the posts at attach.top.", None, attach={"top": r3(SPRING_REST)})
    top = one("spring_top", build_spring_top, "trap", "center of the plate's underside",
              "Launch plate, 0.96 x 0.86 x 0.07 m: hazard-yellow edges with dark up-chevrons on the front, hazard "
              "chevrons on the deck, an Emissive_Line ring between brass rings (2 cm proud, top at z = +0.084). A "
              "piston rod and coil hang 0.17 m below the origin and hide inside the base collar at rest; keep the "
              "upward travel under max_travel_m or the rod leaves the collar.", None,
              attach_to="spring_base", rest_in_base=r3(SPRING_REST), travel_axis=[0, 0, 1], max_travel_m=0.16,
              deck_top_z=0.07)
    if base and top:
        place(top, SPRING_REST + Z * 0.10)
        preview.shots([base, top], args, "spring_pad", color="cyan", lit_az=68, lit_el=12, day_az=55, day_el=20, lens=70,
                      light_pos=(0.2, 0.5, 1.6), light_power=0.5)
        place(top, O)
    one("crumble_plate_1", build_crumble, "trap", "left end of the walk surface on the gameplay plane (top is z = 0)",
        "Brittle catwalk tile, 1 m wide, 2 m deep (y -1..+1), same placement as platform_grate_*. Rusted fascias "
        "split by a jagged crack with bites out of the lower edge, snapped flanges, missing and broken grating "
        "bars (three droop from the front edge), a snapped brace hanging to z = -0.42.",
        dict(color="amber", lit_az=72, lit_el=10, day_az=58, day_el=22, lens=60, light_pos=(0.3, 0.25, 2.4), light_power=0.5),
        tile_size_m=[1, 2, 0.3])
    one("socket_lamp", build_socket, "puzzle", "lens center on the gameplay plane (y = 0); the lens faces +Y",
        "Wall light socket, 0.83 m across the corners of its eight-sided back plate (y = -0.30 is the wall): a drum, "
        "a brass bezel, a 0.43 m domed lens in the Emissive_Lamp slot (drive its color and brightness), two brass "
        "guard bars like the hero's portholes, hood, conduit.",
        dict(color="cyan", lit_az=62, lit_el=6, day_az=50, day_el=12, lens=70, light_pos=(-0.6, 0.9, 0.9), light_power=0.4,
             ground=False),
        attach={"light": [0, 0.12, 0]}, lens_radius=0.216)
    one("door_segment_1", build_door_segment, "puzzle", "bottom center (x = 0, y = 0, z = 0); tiles in Z",
        "Blast door section, 0.6 m thick (X), 1 m tall, y -3..+1. Front face: hazard chevrons either side of a steel "
        "spine carrying a thin Emissive_Line seam that runs unbroken when segments stack. Flanks: ribbed recessed "
        "panels and a hazard band at the camera end.",
        dict(color="cyan", lit_az=60, lit_el=8, day_az=42, day_el=14, lens=60, light_pos=(0.9, 0.3, 0.7), light_power=0.3),
        tile_size_m=[0.6, 4, 1])
    one("door_frame_cap", build_door_cap, "puzzle", "bottom center (x = 0, y = 0, z = 0)",
        "Lintel over the door opening, 1.2 m wide, 0.4 m tall, y -3..+1: hazard-striped front with an Emissive_Line "
        "status lamp in a brass bezel, a dark slot underneath (0.64 m wide) that the door rises into.",
        dict(color="cyan", lit_az=60, lit_el=-8, day_az=42, day_el=14, lens=60, light_pos=(0.9, 0.3, 0.7), light_power=0.3),
        attach={"status_lamp": [0, 1.0, 0.2]}, slot_width_m=0.64)
    one("lift_platform_3", build_lift, "puzzle", "left end of the walk surface on the gameplay plane (top is z = 0)",
        "Moving platform, 3 m wide, 2 m deep (y -1..+1), 0.3 m thick below z = 0: three deck plates with anti-slip "
        "bars, brass kick rails 0.1 m high at y = +-0.93, two Emissive_Line strips and hazard ends on the front, "
        "two Emissive_Line lift pads in brass rings underneath.",
        dict(color="cyan", lit_az=72, lit_el=10, day_az=58, day_el=22, lens=60, light_pos=(0.3, 0.25, 2.4), light_power=0.4),
        tile_size_m=[3, 2, 0.3], attach={"lift_pads": [[0.75, 0, -0.3], [2.25, 0, -0.3]]})
    one("power_cell", build_power_cell, "puzzle", "center",
        "Collectible energy cell, 0.5 m tall: an eight-sided cut-crystal column (Crystal slot; it is the glass and the "
        "glow in one, so the engine material decides how much it shines) between dark seals and brass end caps, "
        "four cage bars, a contact stud on top. Bob it and spin about Z.",
        dict(color="cyan", lit_az=65, lit_el=8, day_az=50, day_el=12, lens=70, light_pos=(-0.6, 0.7, 0.9), light_power=0.3,
             ground=False),
        attach={"light": [0, 0, 0]})


if __name__ == "__main__":
    main()
