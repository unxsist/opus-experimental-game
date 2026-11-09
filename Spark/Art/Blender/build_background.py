"""SPARK background megastructure: big silhouettes for the fog far behind the gameplay plane.
Detail is sized to read at distance (rivets 9 cm across, ribs 20-40 cm), facing +Y.

  bg_tower            30 m machine tower with a crane jib; origin: bottom center of the base
  bg_arch             riveted arch bridge, 20 m clear span between piers; origin: ground, midspan
  bg_tank             10 m spherical tank on braced legs; origin: bottom center
  bg_wall_panel_8x8   8 x 8 m wall panel, 1.2 m thick, relief up to 0.8 m deep, window slots;
                      origin: lower-left corner of the front face (x 0..8, z 0..8, y -1.2..0), tiles
"""
import math
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import bmesh  # noqa: E402
from mathutils import Matrix, Vector  # noqa: E402

from kit import core, hard, preview  # noqa: E402
from kit.core import V, lerp  # noqa: E402
from kit.panel import Block  # noqa: E402

DARK, RUST, GREEN, BARE, BRASS = "Hull_Dark", "Hull_Rust", "Hull_Green", "Metal_Bare", "Metal_Brass"
LINE = "Emissive_Line"
XZ = Matrix(((1, 0, 0, 0), (0, 0, -1, 0), (0, 1, 0, 0), (0, 0, 0, 1)))   # local (x, y, z) -> world (x, -z, y)
X, Y, Z = V((1, 0, 0)), V((0, 1, 0)), V((0, 0, 1))
SQ = [(1, 1), (-1, 1), (-1, -1), (1, -1)]
RV = 0.045         # background rivet radius


def bar(b, p0, p1, w, mat=DARK, h=None, up=None):
    """Square (or w x h) bar between two points."""
    h = h or w
    p0, p1 = V(p0), V(p1)
    d = (p1 - p0).normalized()
    if up is None:
        up = Z if abs(d.z) < 0.9 else X
    b.tube([p0, p1], 1.0, mat, sides=4, profile=SQ, up=up, scale_xy=[(h / 2, w / 2)] * 2, smooth=False)


def rod(b, p0, p1, r, mat=DARK, sides=6):
    b.tube([V(p0), V(p1)], r, mat, sides=sides)


def ring_tube(b, c, r, tube_r, mat=BARE, n=48, sides=6):
    pts = [V((c[0] + r * math.cos(2 * math.pi * k / n), c[1] + r * math.sin(2 * math.pi * k / n), c[2])) for k in range(n)]
    b.tube(pts + [pts[0]], tube_r, mat, sides=sides, caps=False)


def railing(b, pts, h=1.1, r=0.04, mat=BARE, closed=False):
    """Posts at every point, a top rail and a knee rail."""
    pts = [V(p) for p in pts]
    for p in pts:
        rod(b, p - Z * 0.05, p + Z * h, r, mat)
    for f in (1.0, 0.52):
        line = [p + Z * (h * f) for p in pts]
        if closed:
            b.tube(line + [line[0]], r * 0.85, mat, sides=6, caps=False)
        else:
            b.tube(line, r * 0.85, mat, sides=6)


def ring_rivets(b, zc, r, count, phase=0.0, rr=RV):
    for k in range(count):
        a = phase + 2 * math.pi * k / count
        hard.rivet(b, (r * math.cos(a), r * math.sin(a), zc), (math.cos(a), math.sin(a), 0), rr, BARE, seg=6)


# ----------------------------------------------------------------------------------------------
def build_tower():
    b = core.Builder("bg_tower")
    # 1. base block with bays and flaring fins
    base = Block(b, (-4.6, -3.6, 0), (4.6, 3.6, 3.0), ch=0.06, bevel=0.12)
    f = base["+y"]
    f.recess(-4.2, -1.7, 0.35, 2.6, 0.40, None, 0.10)
    f.louvres(-4.15, -1.75, 0.45, 2.5, -0.40, 6, DARK, slat=0.36, t=0.05)
    f.recess(-1.25, 1.25, 0.35, 2.6, 0.30, GREEN, 0.10)
    f.hatch_rect(-0.75, 0.75, 0.42, 2.45, -0.30, GREEN, t=0.08, handle=False)
    f.recess(1.7, 4.2, 0.35, 2.6, 0.40, None, 0.10)
    f.ribs(1.8, 4.1, 0.37, 2.58, -0.41, -0.05, 6, DARK, width=0.16, ch=0.04)
    f.rivet_rect(-4.42, 4.42, 0.17, 2.82, 0.0, 0.45, RV)
    for key in ("+x", "-x"):
        s = base[key]
        s.recess(-3.1, 3.1, 0.35, 2.6, 0.35, RUST, 0.10)
        s.ribs(-3.0, 3.0, 0.37, 2.58, -0.36, -0.04, 7, DARK, width=0.16, ch=0.04)
    base.build()
    for k in range(8):
        a = 2 * math.pi * (k + 0.5) / 8
        m = Matrix.Rotation(a, 4, "Z") @ Matrix.Translation((0, 0.13, 0)) @ XZ
        hard.plate(b, [(3.0, 2.9), (4.5, 2.9), (4.5, 3.4), (3.15, 8.4), (3.0, 8.4)], 0.26, DARK, m=m, ch=0.03)
    # 2. tank shaft with bands, ribs and rivets
    R = 3.2
    hard.lathe(b, [(R, 2.9), (R, 13.0)], (0, 0, 0), Z, DARK, 48)
    bands = (3.25, 5.6, 8.0, 10.4, 12.75)
    for i, zb in enumerate(bands):
        hard.ring(b, (0, 0, zb - 0.2), Z, R - 0.05, R + 0.12, 0.4, RUST if i == 2 else DARK, seg=48, ch=0.04)
        ring_rivets(b, zb + 0.09, R + 0.12, 36, phase=0.05 * i)
        ring_rivets(b, zb - 0.09, R + 0.12, 36, phase=0.05 * i + math.pi / 36)
    for k in range(16):
        a = 2 * math.pi * k / 16 + 0.1
        for z0, z1 in zip(bands[:-1], bands[1:]):
            m = Matrix.Rotation(a, 4, "Z")
            hard.cbox(b, (R - 0.03, -0.07, z0 + 0.18), (R + 0.10, 0.07, z1 - 0.18), DARK, 0.025, m=m)
    # riser pipes on the camera side and a caged ladder
    for a_deg, r in ((62, 0.30), (76, 0.22)):
        a = math.radians(a_deg)
        d = V((math.cos(a), math.sin(a), 0))
        rr = R + 0.14 + r
        pts = [d * (rr + 0.9) + Z * 2.6, d * (rr + 0.9) + Z * 3.4, d * (rr + 0.4) + Z * 4.0, d * rr + Z * 4.6, d * rr + Z * 11.6,
               d * (rr - 0.25) + Z * 12.1, d * (R - 0.4) + Z * 12.25]
        b.tube(core.catmull(pts, 4), r, BRASS if r > 0.25 else BARE, sides=12)
        for zf in (5.6, 8.0, 10.4):
            hard.flange(b, d * rr + Z * (zf + 0.5), Z, r, BARE, width=0.10, t=0.14, bolts=0, seg=14)
    a = math.radians(128)
    d = V((math.cos(a), math.sin(a), 0))
    t = V((-math.sin(a), math.cos(a), 0))
    for s in (-1, 1):
        rod(b, d * (R + 0.45) + t * (s * 0.28) + Z * 3.0, d * (R + 0.45) + t * (s * 0.28) + Z * 13.9, 0.045, BARE)
    for k in range(27):
        z = 3.3 + k * 0.4
        rod(b, d * (R + 0.45) - t * 0.28 + Z * z, d * (R + 0.45) + t * 0.28 + Z * z, 0.03, BARE, sides=5)
    for k in range(8):
        z = 4.6 + k * 1.2
        hoop = [d * (R + 0.45 + 0.42 * math.sin(u)) + t * (0.42 * math.cos(u)) + Z * z for u in [math.pi * i / 8 for i in range(9)]]
        b.tube(hoop, 0.03, BARE, sides=5)
        for s in (-1, 1):
            rod(b, d * (R + 0.1) + t * (s * 0.28) + Z * z, d * (R + 0.47) + t * (s * 0.28) + Z * z, 0.03, BARE, sides=5)
    # lights around the shaft head
    for k in range(8):
        a = 2 * math.pi * (k + 0.5) / 8
        m = Matrix.Rotation(a, 4, "Z")
        hard.cbox(b, (R + 0.05, -0.28, 11.6), (R + 0.26, 0.28, 11.95), DARK, 0.03, m=m)
        hard.cbox(b, (R + 0.20, -0.20, 11.68), (R + 0.30, 0.20, 11.87), LINE, 0.02, m=m)
    # 3. gallery with brackets and railing
    hard.lathe(b, [(R - 0.1, 13.0), (4.5, 13.0), (4.5, 13.22), (4.4, 13.3), (R - 0.1, 13.3)], (0, 0, 0), Z, DARK, 48)
    for k in range(16):
        a = 2 * math.pi * (k + 0.5) / 16
        m = Matrix.Rotation(a, 4, "Z") @ Matrix.Translation((0, 0.06, 0)) @ XZ
        hard.plate(b, [(R - 0.02, 11.9), (R + 0.2, 11.9), (4.4, 12.9), (4.4, 13.05), (R - 0.02, 13.05)], 0.12, DARK, m=m, ch=0.02)
    railing(b, [(4.38 * math.cos(2 * math.pi * k / 24), 4.38 * math.sin(2 * math.pi * k / 24), 13.3) for k in range(24)],
            closed=True)
    # 4. lattice storeys around a rusted core
    z0, z1 = 13.3, 21.0
    legs = []
    for sx in (-1, 1):
        for sy in (-1, 1):
            p0, p1 = V((sx * 3.0, sy * 2.4, z0)), V((sx * 2.5, sy * 2.0, z1))
            legs.append((p0, p1))
            bar(b, p0 - Z * 0.05, p1 + Z * 0.05, 0.38, DARK)
    levels = [0.0, 0.34, 0.67, 1.0]
    order = [0, 1, 3, 2]          # walk around the four legs
    for li, tl in enumerate(levels):
        for k in range(4):
            a0, a1 = legs[order[k]], legs[order[(k + 1) % 4]]
            pa, pb = a0[0].lerp(a0[1], tl), a1[0].lerp(a1[1], tl)
            if 0 < li < 3:
                bar(b, pa, pb, 0.22, DARK)
            if li < 3:
                tn = levels[li + 1]
                qa, qb = a0[0].lerp(a0[1], tn), a1[0].lerp(a1[1], tn)
                rod(b, pa, qb, 0.085, DARK, sides=6)
                rod(b, pb, qa, 0.085, DARK, sides=6)
    hard.lathe(b, [(1.35, z0 - 0.05), (1.35, z1 + 0.05)], (0, 0, 0), Z, RUST, 28)
    for zb in (14.6, 16.4, 18.2, 20.0):
        hard.ring(b, (0, 0, zb - 0.12), Z, 1.30, 1.44, 0.24, DARK, seg=28, ch=0.03)
    # 5. machine house with a cantilevered bay, window slots and a round intake
    hz0, hz1 = 21.0, 25.3
    house = Block(b, (-3.5, -2.7, hz0), (3.5, 2.7, hz1), ch=0.06, bevel=0.10)
    f = house["+y"]
    f.recess(-3.1, -0.4, hz0 + 0.45, hz1 - 0.45, 0.30, None, 0.10)
    for k in range(4):
        u = -2.75 + k * 0.62
        f.recess(u - 0.13, u + 0.13, hz0 + 0.95, hz1 - 0.95, 0.55, LINE, 0.04)
    f.recess(0.3, 3.1, hz0 + 0.45, hz1 - 0.45, 0.35, None, 0.10)
    f.lathe([(0.85, -0.36), (1.25, -0.36), (1.25, -0.10), (1.15, -0.02), (0.95, -0.02), (0.85, -0.12), (0.85, -0.36)],
            1.7, (hz0 + hz1) / 2, 0.0, DARK, 32)
    f.lathe([(0.0, -0.36), (0.87, -0.36), (0.87, -0.30), (0.0, -0.30)], 1.7, (hz0 + hz1) / 2, 0.0, "Rubber_Black", 24)
    for k in range(6):
        a = math.pi * k / 6
        f.tube([(1.7 - 0.9 * math.cos(a), (hz0 + hz1) / 2 - 0.9 * math.sin(a), -0.14),
                (1.7 + 0.9 * math.cos(a), (hz0 + hz1) / 2 + 0.9 * math.sin(a), -0.14)], 0.05, BARE, sides=6)
    f.rivet_rect(-3.3, 3.3, hz0 + 0.2, hz1 - 0.2, 0.0, 0.45, RV)
    for key in ("+x", "-x"):
        s = house[key]
        s.recess(-2.2, 2.2, hz0 + 0.45, hz1 - 0.45, 0.30, RUST if key == "-x" else None, 0.10)
        s.ribs(-2.1, 2.1, hz0 + 0.47, hz1 - 0.47, -0.31, -0.04, 5, DARK, width=0.16, ch=0.04)
    house.build()
    bay = Block(b, (3.4, -1.7, hz0 + 1.2), (5.7, 1.7, hz1 - 0.7), ch=0.05, bevel=0.08)
    f = bay["+y"]
    f.recess(3.75, 5.35, hz0 + 1.55, hz1 - 1.05, 0.25, None, 0.08)
    f.recess(3.95, 5.15, hz0 + 2.0, hz0 + 2.35, 0.45, LINE, 0.03)
    bay["+x"].recess(-1.3, 1.3, hz0 + 1.55, hz1 - 1.05, 0.25, None, 0.08)
    bay.build()
    for sy in (-1.3, 1.3):
        m = Matrix.Translation((0, sy + 0.07, 0)) @ XZ
        hard.plate(b, [(3.45, hz0 + 0.1), (3.6, hz0 + 0.1), (5.6, hz0 + 1.25), (3.45, hz0 + 1.25)], 0.14, DARK, m=m, ch=0.02)
    # roof: curb, two stacks, antenna mast with a beacon
    hard.cbox(b, (-3.65, -2.85, hz1 - 0.05), (3.65, 2.85, hz1 + 0.22), DARK, 0.06)
    for sy in (-1.1, 1.1):
        hard.lathe(b, [(0, 0), (0.62, 0), (0.62, 0.3), (0.50, 0.45), (0.46, 3.6), (0.56, 3.7), (0.56, 3.95), (0.44, 4.05),
                       (0.36, 4.05), (0.34, 3.6), (0.0, 3.6)], (1.5, sy, hz1 + 0.2), Z, RUST if sy > 0 else DARK, 20)
        hard.ring(b, (1.5, sy, hz1 + 2.0), Z, 0.44, 0.56, 0.2, DARK, seg=20, ch=0.03)
    rod(b, (2.9, 0, hz1 + 0.2), (2.9, 0, 29.75), 0.07, BARE)
    for k in range(4):
        z = hz1 + 0.9 + k * 1.0
        rod(b, (2.9 - 0.35 + 0.07 * k, 0, z), (2.9 + 0.35 - 0.07 * k, 0, z), 0.035, BARE, sides=5)
    hard.sphere(b, (2.9, 0, 29.85), 0.15, LINE, 10, 6)
    # 6. crane: A-frame mast, lattice jib reaching out to -X, stays, a hanging hook block
    top = V((-1.6, 0, 29.2))
    for sy in (-1, 1):
        bar(b, (-0.6, sy * 2.0, hz1 + 0.15), top + Y * (sy * 0.15), 0.22, DARK)
        bar(b, (-2.9, sy * 2.0, hz1 + 0.15), top + Y * (sy * 0.15), 0.18, DARK)
    foot, tip = V((-3.3, 0, hz1 + 0.5)), V((-12.3, 0, 27.6))
    chords = []
    for (dy, dz) in ((0.55, 0.0), (-0.55, 0.0), (0.0, 0.85)):
        p0, p1 = foot + V((0, dy, dz)), tip + V((0, dy * 0.25, dz * 0.3))
        chords.append((p0, p1))
        bar(b, p0, p1, 0.14, DARK)
    n = 9
    for i in range(n):
        t0, t1 = i / n, (i + 1) / n
        for (ca, cb) in ((0, 2), (1, 2), (0, 1)):
            pa = chords[ca][0].lerp(chords[ca][1], t0)
            pb = chords[cb][0].lerp(chords[cb][1], t1 if i % 2 == 0 else t0)
            rod(b, pa, pb, 0.045, DARK, sides=5)
    rod(b, top, tip + Z * 0.25, 0.035, BARE, sides=5)
    rod(b, top, foot + V((-3.5, 0, 1.35)), 0.03, BARE, sides=5)
    rod(b, top, V((3.0, 0, hz1 + 0.3)), 0.035, BARE, sides=5)
    hook_top = tip + V((0.3, 0, -0.1))
    rod(b, hook_top, hook_top - Z * 6.4, 0.03, BARE, sides=5)
    hb = hook_top - Z * 6.4
    hard.cbox(b, (hb.x - 0.28, -0.14, hb.z - 0.7), (hb.x + 0.28, 0.14, hb.z), DARK, 0.05)
    hook = [hb + V((0, 0, -0.7)), hb + V((0, 0, -1.0))] + [hb + V((0.28 * math.sin(a) * 1.0 - 0.0, 0, -1.28 - 0.28 * math.cos(a) + 0.28))
                                                         for a in [math.pi * 2 * k / 12 for k in range(1, 10)]]
    b.tube(hook, 0.07, BARE, sides=8)
    return core.finalize(b, sharp_angle=50.0)


# ----------------------------------------------------------------------------------------------
def build_arch():
    b = core.Builder("bg_arch")
    half = 10.0                      # clear span is 20 m between pier faces
    deck_z0, deck_z1 = 9.0, 10.2
    # piers with stepped feet, three storeys of recesses, slot windows, caps
    for sx in (-1, 1):
        xa, xb = sorted((sx * half, sx * (half + 3.0)))
        foot = Block(b, (xa - 0.35, -2.5, 0), (xb + 0.35, 2.5, 1.2), ch=0.06)
        foot["+y"].rivet_row(xa - 0.1, 0.6, xb + 0.1, 0.6, 0.0, 0.45, RV)
        foot.build()
        pier = Block(b, (xa, -2.1, 1.1), (xb, 2.1, deck_z1 + 0.9), ch=0.06, bevel=0.10)
        f = pier["+y"]
        for (za, zb) in ((1.6, 4.2), (4.8, 7.4), (8.0, 10.6)):
            f.recess(xa + 0.4, xb - 0.4, za, zb, 0.30, None, 0.10)
            f.recess((xa + xb) / 2 - 0.14, (xa + xb) / 2 + 0.14, za + 0.45, zb - 0.45, 0.55, LINE, 0.04)
        f.rivet_rect(xa + 0.2, xb - 0.2, 1.3, deck_z1 + 0.7, 0.0, 0.45, RV)
        inner = pier["-x" if sx > 0 else "+x"]
        for (za, zb) in ((1.6, 4.2), (4.8, 7.4)):
            inner.recess(-1.6, 1.6, za, zb, 0.25, RUST, 0.10)
        pier.build()
        hard.cbox(b, (xa - 0.25, -2.35, deck_z1 + 0.8), (xb + 0.25, 2.35, deck_z1 + 1.3), DARK, 0.08)
        hard.cbox(b, (xa + 0.5, -1.6, deck_z1 + 1.25), (xb - 0.5, 1.6, deck_z1 + 1.8), DARK, 0.08)

    # arch ribs (front and back), box section, with splice plates
    def arch(x):
        return 3.4 + 4.9 * (1 - (x / half) ** 2)

    n = 40
    for sy in (-1.6, 1.6):
        pts = [V((lerp(-half - 0.2, half + 0.2, i / n), sy, arch(lerp(-half - 0.2, half + 0.2, i / n)))) for i in range(n + 1)]
        b.tube(pts, 1.0, DARK, sides=4, profile=SQ, up=Y, scale_xy=[(0.20, 0.34)] * (n + 1), smooth=False)
        for k in range(-4, 5):
            x = k * 2.2
            z = arch(x)
            sl = math.atan2(arch(x + 0.1) - arch(x - 0.1), 0.2)
            m = Matrix.Translation((x, sy, z)) @ Matrix.Rotation(-sl, 4, "Y")
            hard.cbox_c(b, (0, 0, 0), (0.9, 0.52, 0.82), DARK, 0.05, m=m)
            for dx in (-0.3, 0.3):
                for dz in (-0.25, 0.25):
                    p = m @ V((dx, 0.26 if sy > 0 else -0.26, dz))
                    hard.rivet(b, p, (0, 1 if sy > 0 else -1, 0), RV, BARE, seg=6)
    # plate girders with panelled webs, deck, railing
    for sy in (-1, 1):
        y0, y1 = sorted((sy * 1.35, sy * 1.85))
        g = Block(b, (-half, y0, deck_z0), (half, y1, deck_z1), ch=0.04, bevel=0.06)
        f = g["+y" if sy > 0 else "-y"]
        k = 12
        w = 2 * half / k
        for i in range(k):
            f.recess(-half + i * w + 0.14, -half + (i + 1) * w - 0.14, deck_z0 + 0.2, deck_z1 - 0.2, 0.12, RUST if i in (3, 8) else None)
        if sy > 0:
            f.rivet_row(-half + 0.2, deck_z1 - 0.1, half - 0.2, deck_z1 - 0.1, 0.0, 0.42, RV)
            f.rivet_row(-half + 0.2, deck_z0 + 0.1, half - 0.2, deck_z0 + 0.1, 0.0, 0.42, RV)
        g.build()
        railing(b, [(lerp(-half, half, i / 12), sy * 1.6, deck_z1) for i in range(13)], h=1.15, r=0.045)
    hard.cbox(b, (-half, -1.4, deck_z0 + 0.45), (half, 1.4, deck_z1 - 0.15), DARK, 0.04)
    # spandrel posts with X bracing, and ties between the two ribs
    k = 12
    xs = [lerp(-half, half, i / k) for i in range(1, k)]
    for sy in (-1.6, 1.6):
        for i, x in enumerate(xs):
            z = arch(x)
            if deck_z0 - z > 0.5:
                bar(b, (x, sy, z), (x, sy, deck_z0 + 0.05), 0.22, DARK)
            if i < len(xs) - 1:
                x2 = xs[i + 1]
                za, zb = arch(x), arch(x2)
                if deck_z0 - max(za, zb) > 1.3:
                    rod(b, (x, sy, za + 0.2), (x2, sy, deck_z0), 0.06, DARK)
                    rod(b, (x2, sy, zb + 0.2), (x, sy, deck_z0), 0.06, DARK)
    for x in xs:
        bar(b, (x, -1.6, arch(x)), (x, 1.6, arch(x)), 0.16, DARK)
    # a big main under the deck, hung from straps; a brass line beside it
    pz = deck_z0 - 0.62
    hard.lathe(b, [(0.0, 0.0), (0.42, 0.0), (0.42, 2 * half), (0.0, 2 * half)], (-half, 0, pz), X, GREEN, 20, Z)
    for x in (-7.5, -2.5, 2.5, 7.5):
        hard.ring(b, (x - 0.12, 0, pz), X, 0.40, 0.52, 0.24, BARE, seg=20, ch=0.03, ref=Z)
    for x in (-5.0, 0.0, 5.0):
        hard.ring(b, (x - 0.06, 0, pz), X, 0.40, 0.46, 0.12, DARK, seg=20, ch=0.02, ref=Z)
        bar(b, (x, 0, pz + 0.4), (x, 0, deck_z0 + 0.5), 0.08, DARK)
    rod(b, (-half, 0.75, pz + 0.2), (half, 0.75, pz + 0.2), 0.12, BRASS, sides=10)
    # lamps under the deck
    for x in (-7.5, -2.5, 2.5, 7.5):
        hard.cbox(b, (x - 0.35, 1.86, deck_z0 - 0.25), (x + 0.35, 2.06, deck_z0 + 0.12), DARK, 0.04)
        hard.cbox(b, (x - 0.26, 1.90, deck_z0 - 0.31), (x + 0.26, 2.02, deck_z0 - 0.22), LINE, 0.02)
    # slack cables and chains hanging in the opening
    for (y, sag, r, x0, x1) in ((0.9, 3.4, 0.07, -half, half), (-0.6, 4.6, 0.05, -half, half), (0.3, 2.2, 0.045, -half, 3.0)):
        pts = []
        for i in range(33):
            t = i / 32
            a = 1.5
            cat = (math.cosh(a * (2 * t - 1)) - math.cosh(a)) / (math.cosh(a) - 1)
            pts.append(V((lerp(x0, x1, t), y, 6.4 + sag * cat + (0.0 if x1 == half else 1.6 * t))))
        b.tube(pts, r, "Rubber_Black", sides=6)
    for (x, ln) in ((-3.3, 3.2), (4.4, 2.1), (1.2, 4.4)):
        rod(b, (x, 0.0, pz - 0.4), (x, 0.0, pz - 0.4 - ln), 0.04, BARE, sides=5)
        hard.cbox(b, (x - 0.16, -0.16, pz - 0.75 - ln), (x + 0.16, 0.16, pz - 0.38 - ln), DARK, 0.04)
    return core.finalize(b, sharp_angle=50.0)


# ----------------------------------------------------------------------------------------------
def build_tank():
    b = core.Builder("bg_tank")
    R = 3.9
    c = V((0, 0, 5.95))
    hard.sphere(b, c, R, DARK, 48, 24)
    # plate seams: meridian straps and two parallels, riveted
    nm = 12
    for k in range(nm):
        a = 2 * math.pi * k / nm
        pts = [c + V((math.cos(a) * math.cos(el), math.sin(a) * math.cos(el), math.sin(el))) * (R + 0.012)
               for el in [lerp(-1.25, 1.36, i / 26) for i in range(27)]]
        b.tube(pts, 1.0, DARK, sides=4, profile=SQ, up=V((-math.sin(a), math.cos(a), 0)), scale_xy=[(0.035, 0.16)] * 27, smooth=False)
        for i in range(0, 27):
            el = lerp(-1.25, 1.36, i / 26)
            for s in (-1, 1):
                d = V((math.cos(a) * math.cos(el), math.sin(a) * math.cos(el), math.sin(el)))
                tt = V((-math.sin(a), math.cos(a), 0))
                hard.rivet(b, c + d * (R + 0.045) + tt * (s * 0.095), d, RV, BARE, seg=6)
    for el in (-0.42, 0.42):
        zz, rr = c.z + (R + 0.012) * math.sin(el), (R + 0.012) * math.cos(el)
        ring = [V((rr * math.cos(2 * math.pi * k / 64), rr * math.sin(2 * math.pi * k / 64), zz)) for k in range(64)]
        b.tube(ring + [ring[0]], 1.0, RUST if el > 0 else DARK, sides=4, profile=SQ, up=Z, scale_xy=[(0.16, 0.035)] * 65,
               smooth=False, caps=False)
    # equator walkway with railing, on brackets
    hard.lathe(b, [(R - 0.15, -0.12), (R + 0.95, -0.12), (R + 0.95, 0.02), (R + 0.88, 0.08), (R - 0.15, 0.08)], c, Z, DARK, 48)
    for k in range(24):
        a = 2 * math.pi * (k + 0.5) / 24
        m = Matrix.Rotation(a, 4, "Z") @ Matrix.Translation((0, 0.04, 0)) @ XZ
        hard.plate(b, [(R - 0.3, c.z - 1.3), (R - 0.15, c.z - 1.3), (R + 0.9, c.z - 0.2), (R + 0.9, c.z - 0.08), (R - 0.3, c.z - 0.08)],
                   0.08, DARK, m=m, ch=0.015)
    railing(b, [((R + 0.9) * math.cos(2 * math.pi * k / 28), (R + 0.9) * math.sin(2 * math.pi * k / 28), c.z + 0.08) for k in range(28)],
            closed=True)
    # legs with ring beam and cross bracing
    nl = 8
    feet = []
    for k in range(nl):
        a = 2 * math.pi * (k + 0.5) / nl
        top = c + V((math.cos(a) * 3.55, math.sin(a) * 3.55, -1.55))
        foot = V((math.cos(a) * 4.05, math.sin(a) * 4.05, 0.0))
        feet.append((foot, top))
        b.tube([foot, top], 0.20, DARK, sides=10)
        hard.lathe(b, [(0, 0), (0.48, 0), (0.48, 0.12), (0.26, 0.3), (0, 0.3)], foot, Z, DARK, 10)
        hard.cbox_c(b, top + V((0, 0, 0.0)), (0.75, 0.75, 0.6), DARK, 0.08, m=Matrix.Translation(top) @ Matrix.Rotation(a, 4, "Z") @
                    Matrix.Translation(-top))
    for k in range(nl):
        (f0, t0), (f1, t1) = feet[k], feet[(k + 1) % nl]
        rod(b, f0.lerp(t0, 0.08), f1.lerp(t1, 0.92), 0.05, BARE)
        rod(b, f1.lerp(t1, 0.08), f0.lerp(t0, 0.92), 0.05, BARE)
        bar(b, f0.lerp(t0, 0.5), f1.lerp(t1, 0.5), 0.12, DARK)
    # crown: vent hat, manhole, rail; drain pipe down to a valve; a ladder up the camera side
    top = c + Z * R
    hard.lathe(b, [(0, -0.2), (0.9, -0.2), (0.9, 0.12), (0.75, 0.2), (0.3, 0.26), (0.3, 0.7), (0.55, 0.78), (0.2, 0.98), (0, 1.0)],
               top, Z, DARK, 20)
    railing(b, [(1.6 * math.cos(2 * math.pi * k / 10), 1.6 * math.sin(2 * math.pi * k / 10), c.z + math.sqrt(R * R - 1.6 * 1.6)) for k in range(10)],
            h=1.0, closed=True)
    bot = c - Z * R
    b.tube([bot + Z * 0.3, bot - Z * 0.5, bot + V((0.0, 0.35, -0.85)), bot + V((0.0, 1.3, -0.85)), bot + V((0.0, 1.7, -1.2)),
            V((0.0, 1.7, 0.0))], 0.26, GREEN, sides=12)
    hard.flange(b, bot - Z * 0.25, Z, 0.26, BARE, width=0.12, t=0.14, bolts=0, seg=14)
    hard.handwheel(b, bot + V((0.0, 0.9, -0.85 + 0.3)), Z, 0.42, 0.25, BARE, spokes=5, rim=0.045)
    a = math.radians(70)
    d = V((math.cos(a), math.sin(a), 0))
    tn = V((-math.sin(a), math.cos(a), 0))
    rail_pts = {-1: [], 1: []}
    for i in range(25):
        el = lerp(0.03, 1.33, i / 24)
        for s in (-1, 1):
            rail_pts[s].append(c + (d * math.cos(el) + Z * math.sin(el)) * (R + 0.3) + tn * (s * 0.3))
    for s in (-1, 1):
        b.tube(rail_pts[s], 0.04, BARE, sides=6)
    for i in range(0, 25):
        rod(b, rail_pts[-1][i], rail_pts[1][i], 0.028, BARE, sides=5)
        if i % 4 == 0:
            el = lerp(0.03, 1.33, i / 24)
            for s in (-1, 1):
                rod(b, c + (d * math.cos(el) + Z * math.sin(el)) * (R - 0.02) + tn * (s * 0.3), rail_pts[s][i], 0.028, BARE, sides=5)
    return core.finalize(b, sharp_angle=50.0)


# ----------------------------------------------------------------------------------------------
def build_wall():
    b = core.Builder("bg_wall_panel_8x8")
    blk = Block(b, (0, -1.2, 0), (8, 0, 8), ch=0.05, bevel=0.14)
    f = blk["+y"]
    D = 0.5
    # four coffers
    f.recess(0.4, 3.7, 0.4, 3.7, D, None, 0.14)
    f.recess(4.3, 7.6, 0.4, 3.7, D, None, 0.14)
    f.recess(0.4, 3.7, 4.3, 7.6, D, None, 0.14)
    f.recess(4.3, 7.6, 4.3, 7.6, 0.98, None, 0.14)
    # lower left: heavy buttress ribs
    f.ribs(0.6, 3.5, 0.42, 3.68, -D - 0.01, -0.06, 5, DARK, width=0.26, ch=0.06)
    # lower right: a great round intake behind a spoked guard
    cu, cv = 5.95, 2.05
    f.lathe([(1.02, -D - 0.02), (1.42, -D - 0.02), (1.42, -D + 0.22), (1.32, -D + 0.34), (1.12, -D + 0.34), (1.02, -D + 0.22),
             (1.02, -D - 0.02)], cu, cv, 0.0, DARK, 48)
    f.recess(cu - 0.74, cu + 0.74, cv - 0.74, cv + 0.74, D + 0.32, "Rubber_Black", 0.03)
    for k in range(16):
        a = 2 * math.pi * (k + 0.5) / 16
        f.bolt(cu + 1.22 * math.cos(a), cv + 1.22 * math.sin(a), -D + 0.34, 0.055)
    for k in range(6):
        a = math.pi * k / 6
        f.tube([(cu - 1.05 * math.cos(a), cv - 1.05 * math.sin(a), -D + 0.2), (cu + 1.05 * math.cos(a), cv + 1.05 * math.sin(a), -D + 0.2)],
               0.055, BARE, sides=6)
    f.lathe([(0, -D + 0.1), (0.24, -D + 0.1), (0.24, -D + 0.3), (0.18, -D + 0.36), (0, -D + 0.37)], cu, cv, 0.0, BARE, 16)
    for rr in (0.5, 0.8):
        ring = [(cu + rr * math.cos(2 * math.pi * k / 40), cv + rr * math.sin(2 * math.pi * k / 40), -D + 0.2) for k in range(40)]
        f.tube(ring + [ring[0]], 0.035, BARE, sides=6, caps=False)
    # upper left: three tall window slots, lit, with transoms
    for k in range(3):
        u = 1.15 + k * 0.9
        f.recess(u - 0.2, u + 0.2, 4.8, 7.1, D + 0.28, LINE, 0.05)
        for v in (5.55, 6.35):
            f.box(u - 0.26, u + 0.26, v - 0.05, v + 0.05, -D - 0.1, -D + 0.04, DARK, 0.03)
        f.box(u - 0.30, u + 0.30, 4.62, 4.78, -D - 0.01, -D + 0.10, DARK, 0.04)
    # upper right: riser pipes through the coffer, a cross main with a valve wheel
    D2 = 0.98
    for (u, r, mat) in ((4.95, 0.26, GREEN), (5.70, 0.26, GREEN), (6.40, 0.18, BRASS)):
        f.tube([(u, 4.2, -D2 + r + 0.08), (u, 7.7, -D2 + r + 0.08)], r, mat, sides=16)
        for v in (5.1, 6.9):
            hard.flange(b, f.P(u, v, -D2 + r + 0.08), f.vec(0, 1), r, BARE, width=0.10, t=0.14, bolts=8, bolt_r=0.03, ref=f.N)
        for v in (4.55, 6.0, 7.4):
            f.box(u - r - 0.1, u + r + 0.1, v - 0.07, v + 0.07, -D2 - 0.01, -D2 + r + 0.1, DARK, 0.03)
    f.tube([(4.25, 5.95, -D2 + 0.74), (4.75, 5.95, -D2 + 0.74), (7.2, 5.95, -D2 + 0.74), (7.65, 5.95, -D2 + 0.74)], 0.13, BRASS, sides=12)
    hard.handwheel(b, f.P(7.0, 5.95, -D2 + 0.84), f.N, 0.32, 0.07, BARE, spokes=5, ref=f.U, rim=0.035)
    # two slot lights in the middle transom, rivets on every frame
    for (u0, u1) in ((4.7, 5.6), (6.3, 7.2)):
        f.recess(u0, u1, 3.9, 4.1, 0.22, LINE, 0.04)
    for v in (0.2, 3.85, 4.15, 7.8):
        f.rivet_row(0.2, v, 7.8, v, 0.0, 0.4, RV)
    for u in (0.2, 3.85, 4.15, 7.8):
        f.rivet_row(u, 0.6, u, 7.4, 0.0, 0.4, RV)
    blk.build()
    return core.finalize(b, sharp_angle=50.0)


def main():
    args = core.parse_args()
    core.reset_scene()
    cat = "background"
    if core.wanted(args, "bg_tower"):
        o = build_tower()
        core.ship(o, args, cat, "bottom center of the base block",
                  "30 m machine tower: bayed base with fins, banded tank shaft with riser pipes and a caged ladder, "
                  "railed gallery, braced lattice storeys around a rusted core, machine house with four lit window "
                  "slots, a cantilevered bay and a round intake, two stacks, a beaconed mast, and a crane jib reaching "
                  "12 m out to -X with a hanging hook. Emissive_Line: windows, bay slot, shaft lights, beacon.")
        preview.shots(o, args, "bg_tower", color="cyan", lit_az=78, lit_el=4, day_az=66, day_el=8, lens=50,
                      light_pos=(0.35, 0.5, 0.45), light_power=0.35)
    if core.wanted(args, "bg_arch"):
        o = build_arch()
        core.ship(o, args, cat, "ground level at midspan, centered in depth",
                  "Riveted arch bridge: 20 m clear span between two 3 m piers (26 m overall), twin box ribs with "
                  "splice plates, spandrel posts with X bracing, panelled plate girders with railings (deck top at "
                  "z = 10.2), a green main and brass line slung under the deck, slack cables and chains in the "
                  "opening. Emissive_Line: pier slot windows and four lamps under the deck.", clear_span_m=20.0,
                  deck_top_z=10.2)
        preview.shots(o, args, "bg_arch", color="amber", lit_az=80, lit_el=5, day_az=66, day_el=10, lens=50,
                      light_pos=(0.4, 0.4, 0.5), light_power=0.35)
    if core.wanted(args, "bg_tank"):
        o = build_tank()
        core.ship(o, args, cat, "bottom center (ground under the legs)",
                  "Spherical tank 7.8 m across on eight braced legs, 10.9 m to the top of the vent: riveted meridian "
                  "and parallel seam straps, railed equator walkway on brackets, crown hat and rail, curved ladder "
                  "up the camera side, green drain line with a handwheel underneath.")
        preview.shots(o, args, "bg_tank", color="cyan", lit_az=74, lit_el=5, day_az=60, day_el=10, lens=50,
                      light_pos=(0.2, 0.5, 0.7), light_power=0.35)
    if core.wanted(args, "bg_wall_panel_8x8"):
        o = build_wall()
        core.ship(o, args, cat, "lower-left corner of the front face: x 0..8, z 0..8, y -1.2..0; tiles in X and Z",
                  "Wall panel with four 3.3 m coffers 0.5-0.6 m deep: buttress ribs, a 2.8 m round intake behind a "
                  "spoked guard, three tall lit window slots, riser pipes with a valved cross main. Emissive_Line: "
                  "the three slots and two transom lights.", tile_size_m=[8, 1.2, 8])
        preview.shots(o, args, "bg_wall_panel_8x8", color="amber", lit_az=78, lit_el=5, day_az=62, day_el=12, lens=50,
                      light_pos=(0.3, 0.35, 0.7), light_power=0.3)


if __name__ == "__main__":
    main()
