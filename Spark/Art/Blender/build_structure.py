"""SPARK pipes and structure.

  pipe_straight_4   0.4 m pipe, 4 m along +X, bolted flanges; origin: center of the x = 0 end
  pipe_elbow        90 degree bend from +X up to +Z on a 0.5 m grid; origin: center of the inlet end
  pipe_valve        1 m gate-valve section along +X, handwheel facing the camera; origin as above
  girder_4          riveted lattice girder, 4 m x 0.5 m x 0.3 m; origin: x = 0 end, bottom, y = 0
  pillar_8          8 m riveted box column, 1.2 m wide; origin: bottom center
  cable_hanging_6   drooping cable bundle spanning 6 m; origin: left anchor, right anchor at x = 6
  chain_4           4 m chain; origin: top (hang and swing it)
  fan_large         3 m wall fan housing, axis along Y; origin: center
  fan_large_blades  its rotor; origin: center, spin about Y
  vent_grille       1.0 x 0.6 m louvred wall vent; origin: center of the mounting plane (y = 0)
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
XZ = Matrix(((1, 0, 0, 0), (0, 0, -1, 0), (0, 1, 0, 0), (0, 0, 0, 1)))   # local (x, y, z) -> world (x, -z, y)
PR = 0.20          # pipe radius
X = V((1, 0, 0))
Y = V((0, 1, 0))
Z = V((0, 0, 1))


def pipe_end(b, p, axis, r=PR, mat=BARE, ref=None, bolts=10):
    """Half flange at a pipe end: ring, bolts on the inboard face, dark bore on the mating face."""
    ax = V(axis).normalized()        # points out of the pipe
    p = V(p)
    w = 0.075
    hard.ring(b, p - ax * 0.05, ax, r - 0.012, r + w, 0.05, mat, seg=40, ch=0.008, ref=ref)
    hard.bolt_circle(b, p - ax * 0.05, -ax, r + w * 0.52, bolts, 0.017, mat, ref=ref)
    # bore: wall and plug (profile runs inward, faces look out of the hole)
    hard.lathe(b, [(0.0, -0.16), (r - 0.03, -0.16), (r - 0.03, 0.0), (r - 0.012, 0.0)], p, ax, "Rubber_Black", 28, ref)


def build_pipe_straight():
    b = core.Builder("pipe_straight_4")
    L = 4.0
    hard.lathe(b, [(PR, 0.0), (PR, L)], (0, 0, 0), X, GREEN, 40, Z)
    pipe_end(b, (0, 0, 0), -X, ref=Z)
    pipe_end(b, (L, 0, 0), X, ref=Z)
    # welded seam bands and a coupling in the middle
    for u in (1.0, 3.0):
        hard.ring(b, V((u - 0.02, 0, 0)), X, PR - 0.01, PR + 0.008, 0.04, GREEN, seg=40, ch=0.004, ref=Z)
    hard.ring(b, V((2.0 - 0.09, 0, 0)), X, PR - 0.01, PR + 0.03, 0.18, BARE, seg=40, ch=0.012, ref=Z)
    m = hard.axis_matrix((0, 0, 0), X, Z)
    for k in range(12):
        a = 2 * math.pi * (k + 0.5) / 12
        for u in (1.955, 2.045):
            p = m @ V(((PR + 0.03) * math.cos(a), (PR + 0.03) * math.sin(a), u))
            hard.rivet(b, p, (m.to_3x3() @ V((math.cos(a), math.sin(a), 0))), 0.014, BARE)
    # saddle clamps with hanger rods stubs (top), a brass tracer line along the front
    for u in (0.55, 3.45):
        hard.ring(b, V((u - 0.035, 0, 0)), X, PR - 0.01, PR + 0.016, 0.07, DARK, seg=40, ch=0.005, ref=Z)
        hard.cbox(b, (u - 0.05, -0.05, PR), (u + 0.05, 0.05, PR + 0.07), DARK, 0.008)
        hard.bolt(b, (u, 0, PR + 0.07), Z, 0.02, BARE)
    a = math.radians(35)
    yy, zz = (PR + 0.028) * math.cos(a), (PR + 0.028) * math.sin(a)
    b.tube([(0.16, yy, zz), (1.86, yy, zz)], 0.022, BRASS, sides=10)
    b.tube([(2.14, yy, zz), (3.84, yy, zz)], 0.022, BRASS, sides=10)
    for u in (0.16, 1.86, 2.14, 3.84):
        b.tube([(u, yy, zz), (u, yy * 0.8, zz * 0.8)], 0.022, BRASS, sides=10)
    for u in (0.55, 1.4, 2.6, 3.45):
        hard.cbox_c(b, (u, yy, zz), (0.045, 0.065, 0.065), BARE, 0.005)
    return core.finalize(b, sharp_angle=50.0)


def build_pipe_elbow():
    b = core.Builder("pipe_elbow")
    Rb = 0.38
    stub = 0.12
    pts = [V((0, 0, 0))]
    c = V((stub, 0, Rb))
    n = 14
    for k in range(n + 1):
        a = math.pi / 2 * k / n
        pts.append(c + V((Rb * math.sin(a), 0, -Rb * math.cos(a))))
    pts.append(V((stub + Rb, 0, Rb + stub)))
    b.tube(pts, PR, GREEN, sides=40, caps=False, up=Y)
    pipe_end(b, (0, 0, 0), -X, ref=Z)
    pipe_end(b, pts[-1], Z, ref=Y)
    # reinforcing bands at the weld lines of the bend
    for k in (0, n):
        a = math.pi / 2 * k / n
        p = c + V((Rb * math.sin(a), 0, -Rb * math.cos(a)))
        t = V((math.cos(a), 0, math.sin(a)))
        hard.ring(b, p - t * 0.02, t, PR - 0.01, PR + 0.01, 0.04, GREEN, seg=40, ch=0.004, ref=Y)
    # lifting lug on the back of the bend
    a = math.pi / 4
    p = c + V(((Rb + PR) * math.sin(a), 0, -(Rb + PR) * math.cos(a)))
    out = V((math.sin(a), 0, -math.cos(a)))
    m = core.frame_matrix(V((math.cos(a), 0, math.sin(a))), out, Y, p - out * 0.02 - Y * 0.012)
    hard.plate(b, hard.round_poly([(-0.07, 0), (0.07, 0), (0.05, 0.10), (-0.05, 0.10)], [0.002, 0.002, 0.03, 0.03], 4),
               0.024, BARE, m=m, holes=[hard.circle(0.02, 14, 0, 0.062)], ch=0.004)
    return core.finalize(b, sharp_angle=50.0), [round(v, 4) for v in pts[-1]]


def build_pipe_valve():
    b = core.Builder("pipe_valve")
    L = 1.0
    hard.lathe(b, [(PR, 0.0), (PR, 0.27), (PR + 0.035, 0.30), (PR + 0.07, 0.36), (PR + 0.085, 0.44), (PR + 0.085, 0.56),
                   (PR + 0.07, 0.64), (PR + 0.035, 0.70), (PR, 0.73), (PR, L)], (0, 0, 0), X, GREEN, 40, Z)
    pipe_end(b, (0, 0, 0), -X, ref=Z)
    pipe_end(b, (L, 0, 0), X, ref=Z)
    # bonnet toward the camera: neck, bolted bonnet flange, yoke, stem and handwheel
    o = V((0.5, 0, 0))
    hard.lathe(b, [(0, 0.10), (0.15, 0.10), (0.15, 0.30), (0.20, 0.31), (0.20, 0.335)], o, Y, GREEN, 28, Z)
    hard.lathe(b, [(0.20, 0.335), (0.205, 0.34), (0.205, 0.375), (0.20, 0.38), (0.12, 0.38), (0.10, 0.40), (0.07, 0.47),
                   (0.07, 0.50), (0, 0.50)], o, Y, BARE, 28, Z)
    hard.bolt_circle(b, o + Y * 0.38, Y, 0.165, 8, 0.016, BARE, ref=Z)
    for sx in (-1, 1):     # yoke arms
        hard.cbox(b, (0.5 + sx * 0.085 - 0.014, 0.44, -0.03), (0.5 + sx * 0.085 + 0.014, 0.66, 0.03), BARE, 0.006)
    hard.cbox(b, (0.5 - 0.11, 0.64, -0.035), (0.5 + 0.11, 0.685, 0.035), BARE, 0.008)
    hard.cyl(b, o + Y * 0.48, o + Y * 0.80, 0.022, BRASS, 12, ch=0.003)
    hard.handwheel(b, o + Y * 0.70, Y, R=0.24, stem=0.08, mat=BARE, spokes=5, ref=Z, rim=0.022, stem_mat=BRASS)
    # body ribs and a drain plug below
    for a in (60, 120, 240, 300):
        m = hard.axis_matrix((0.5, 0, 0), X, Z) @ Matrix.Rotation(math.radians(a), 4, "Z")
        hard.cbox(b, (PR + 0.06, -0.012, -0.21), (PR + 0.115, 0.012, 0.21), GREEN, 0.006, m=m)
    hard.lathe(b, [(0, 0.24), (0.05, 0.24), (0.05, 0.31), (0.035, 0.325), (0.035, 0.345), (0, 0.345)], o, -Z, BRASS, 6)
    return core.finalize(b, sharp_angle=50.0)


def build_girder():
    b = core.Builder("girder_4")
    L, H, Wd = 4.0, 0.5, 0.30
    # chords: flange plates with a web stem (T sections facing each other)
    for z0, z1, s0, s1 in ((0.0, 0.035, 0.03, 0.14), (H - 0.035, H, H - 0.14, H - 0.03)):
        hard.cbox(b, (0, -Wd / 2, z0), (L, Wd / 2, z1), DARK, 0.008)
        hard.cbox(b, (0.03, -0.014, s0 + (0.008 if z0 == 0 else 0.0)), (L - 0.03, 0.014, s1 - (0.0 if z0 == 0 else 0.008)), DARK, 0.005)
        zf = z1 if z0 == 0 else z0
        n = int(L / 0.125)
        for i in range(n):
            x = (i + 0.5) * L / n
            for y in (-0.105, 0.105):
                hard.rivet(b, (x, y, z1 if z0 > 0 else z0), (0, 0, 1 if z0 > 0 else -1), 0.012)
            _ = zf
    # lattice: end posts and a Warren zigzag of flat bars, doubled front and back, with gusset plates
    panels = 8
    step = L / panels
    nodes = []
    for i in range(panels + 1):
        nodes.append((min(max(i * step, 0.07), L - 0.07), 0.085 if i % 2 == 0 else H - 0.085))
    for sy in (1, -1):
        y = sy * 0.026
        for i in range(panels):
            (x0, z0), (x1, z1) = nodes[i], nodes[i + 1]
            d = V((x1 - x0, 0, z1 - z0))
            ln = d.length
            ang = math.atan2(d.z, d.x)
            m = Matrix.Translation(((x0 + x1) / 2, y, (z0 + z1) / 2)) @ Matrix.Rotation(-ang, 4, "Y")
            hard.cbox_c(b, (0, 0, 0), (ln + 0.04, 0.02, 0.07), DARK, 0.005, m=m)
        for i, (x, z) in enumerate(nodes):
            top = z > H / 2
            w = 0.19 if 0 < i < panels else 0.12
            x0, x1 = max(0.0, x - w), min(L, x + w)
            zc = H - 0.03 if top else 0.03
            zt = H - 0.215 if top else 0.215
            poly = [(x0, zc), (x1, zc), (x1, lerp(zc, zt, 0.45)), ((x0 + x1) / 2 + 0.05, zt), ((x0 + x1) / 2 - 0.05, zt),
                    (x0, lerp(zc, zt, 0.45))]
            hard.plate(b, poly, 0.016, DARK, m=Matrix.Translation((0, y + 0.018 if sy > 0 else y - 0.002, 0)) @ XZ, ch=0.004)
            yf = y + 0.018 if sy > 0 else y - 0.018
            cx = (x0 + x1) / 2
            for (dx, dz) in ((-0.06, 0.035), (0.06, 0.035), (0.0, 0.035), (-0.03, 0.10), (0.03, 0.10), (0.0, 0.155)):
                if not (x0 + 0.02 < cx + dx < x1 - 0.02):
                    continue
                hard.rivet(b, (cx + dx, yf, zc + (-dz if top else dz)), (0, sy, 0), 0.011)
    # end plates
    for x0 in (0.004, L - 0.026):
        hard.cbox(b, (x0, -Wd / 2 + 0.01, 0.03), (x0 + 0.022, Wd / 2 - 0.01, H - 0.03), DARK, 0.005)
    return core.finalize(b, sharp_angle=50.0)


def build_pillar():
    b = core.Builder("pillar_8")
    Hh = 8.0
    S = 0.47           # shaft half width
    base_h = 0.55
    # plinth and capital: stepped blocks with anchor bolts
    for (z0, z1, hw, flip) in ((0.0, 0.30, 0.60, False), (0.30, base_h, 0.54, False), (Hh - base_h, Hh - 0.30, 0.54, True),
                               (Hh - 0.30, Hh, 0.60, True)):
        blk = Block(b, (-hw, -hw, z0), (hw, hw, z1), ch=0.02)
        for key in ("+x", "-x", "+y", "-y"):
            f = blk[key]
            f.rivet_row(-hw + 0.09, (z0 + z1) / 2, hw - 0.09, (z0 + z1) / 2, 0.0, 0.17, 0.018)
        blk.build()
    # shaft: one relief box, three storeys of recessed panels between riveted bands on every side
    z0, z1 = base_h - 0.02, Hh - base_h + 0.02
    sh = Block(b, (-S, -S, z0), (S, S, z1), ch=0.02, bevel=0.03)
    storeys = 3
    band = 0.20
    span = (z1 - z0 - band) / storeys
    for key in ("+x", "-x", "+y", "-y"):
        f = sh[key]
        for k in range(storeys):
            a = z0 + band + k * span
            c = a + span - band
            f.recess(-S + 0.11, S - 0.11, a, c, 0.07, RUST if (k == 1 and key in ("+y", "-x")) else None)
            # lacing: a flat X brace inside each panel
            mid = (a + c) / 2
            ln = math.hypot(2 * S - 0.26, c - a - 0.06)
            ang = math.degrees(math.atan2(c - a - 0.06, 2 * S - 0.26))
            f.rbox(0.0, mid, -0.045, (ln, 0.085, 0.022), DARK, 0.007, rot_n=ang)
            f.rbox(0.0, mid, -0.041, (ln, 0.085, 0.022), DARK, 0.007, rot_n=-ang)
            f.lathe([(0, -0.068), (0.085, -0.068), (0.085, -0.03), (0.07, -0.018), (0, -0.018)], 0.0, mid, 0.0, BARE, 16)
            f.bolt(0.0, mid, -0.018, 0.026)
            f.rivet_row(-S + 0.055, a + 0.04, -S + 0.055, c - 0.04, 0.0, 0.16, 0.016)
            f.rivet_row(S - 0.055, a + 0.04, S - 0.055, c - 0.04, 0.0, 0.16, 0.016)
        for k in range(storeys + 1):
            zb = z0 + band / 2 + k * span
            f.rivet_row(-S + 0.055, zb - 0.045, S - 0.055, zb - 0.045, 0.0, 0.14, 0.016)
            f.rivet_row(-S + 0.055, zb + 0.045, S - 0.055, zb + 0.045, 0.0, 0.14, 0.016)
    sh.edge_mat[("+x", "+y")] = BARE
    sh.edge_mat[("-x", "+y")] = BARE
    sh.build()
    # a conduit and a brass line climbing the camera face
    Fy = S
    b.tube([(S - 0.20, Fy + 0.045, base_h - 0.05), (S - 0.20, Fy + 0.045, Hh - base_h + 0.05)], 0.032, BRASS, sides=12)
    b.tube([(S - 0.30, Fy + 0.03, base_h - 0.05), (S - 0.30, Fy + 0.03, Hh - base_h + 0.05)], 0.018, "Rubber_Black", sides=8)
    for k in range(storeys + 1):
        zb = z0 + band / 2 + k * span
        hard.cbox(b, (S - 0.345, Fy - 0.004, zb - 0.03), (S - 0.145, Fy + 0.085, zb + 0.03), BARE, 0.008)
    return core.finalize(b, sharp_angle=50.0)


def build_cables():
    b = core.Builder("cable_hanging_6")
    L = 6.0
    specs = [(0.034, 1.05, 0.00, 0.0), (0.024, 0.78, 0.05, 0.10), (0.024, 1.22, -0.05, -0.06), (0.016, 0.58, 0.02, 0.16),
             (0.030, 0.92, -0.02, -0.14)]
    paths = []
    for r, sag, y, dz in specs:
        pts = []
        n = 44
        a = 1.6
        for i in range(n + 1):
            t = i / n
            x = L * t
            cat = (math.cosh(a * (2 * t - 1)) - math.cosh(a)) / (math.cosh(a) - 1)     # -1 at mid, 0 at ends
            ywob = y + 0.035 * math.sin(math.pi * t) * math.sin(7.0 * t + r * 90)
            pts.append(V((x, ywob, sag * cat + dz * math.sin(math.pi * t) * 0.3)))
        pts[0] = V((0.04, y, 0.0 + dz * 0.25))
        pts[-1] = V((L - 0.04, y, 0.0 + dz * 0.25))
        b.tube(pts, r, "Rubber_Black", sides=10)
        paths.append((pts, r))
    # anchor brackets: wall plate, clamp block, bolts
    for x, s in ((0.0, 1), (L, -1)):
        hard.cbox(b, (x - 0.03 if s < 0 else x, -0.13, -0.16), (x if s < 0 else x + 0.03, 0.13, 0.16), DARK, 0.008)
        hard.cbox(b, (x - 0.12 if s < 0 else x + 0.02, -0.10, -0.085), (x - 0.02 if s < 0 else x + 0.12, 0.10, 0.085), BARE, 0.012)
        for yy in (-0.095, 0.095):
            for zz in (-0.125, 0.125):
                hard.bolt(b, (x + s * 0.03, yy, zz), (s, 0, 0), 0.014)
    # ties holding pairs together where they pass close
    for t in (0.22, 0.5, 0.78):
        i = int(t * 44)
        p0, p1 = paths[0][0][i], paths[4][0][i]
        d = (p1 - p0)
        c = (p0 + p1) / 2
        tan = (paths[0][0][i + 1] - paths[0][0][i - 1]).normalized()
        m = hard.axis_matrix(c, tan, d)
        hard.cbox_c(b, (0, 0, 0), (d.length + 0.09, 0.085, 0.03), BARE, 0.01, m=m)
    return core.finalize(b, sharp_angle=50.0)


def chain_link(b, c, axis_long, axis_wide, ln=0.15, wd=0.088, wire=0.016, mat=BARE):
    """Stadium link centered at c."""
    al, aw = V(axis_long).normalized(), V(axis_wide).normalized()
    rr = wd / 2 - wire
    half = ln / 2 - wire - rr
    pts = []
    n = 6
    for k in range(n + 1):
        a = math.pi * k / n
        pts.append(c + al * (half + rr * math.sin(a)) + aw * (rr * math.cos(a)))
    for k in range(n + 1):
        a = math.pi + math.pi * k / n
        pts.append(c + al * (-half + rr * math.sin(a)) + aw * (rr * math.cos(a)))
    b.tube(pts + [pts[0]], wire, mat, sides=8, caps=False, up=al.cross(aw))


def build_chain():
    b = core.Builder("chain_4")
    L = 4.0
    ln, wire = 0.15, 0.016
    pitch = ln - 4 * wire + 0.004
    # top: eye plate and shackle
    hard.cbox(b, (-0.07, -0.07, -0.022), (0.07, 0.07, 0.0), DARK, 0.006)
    for sx in (-1, 1):
        for sy in (-1, 1):
            hard.bolt(b, (sx * 0.048, sy * 0.048, -0.022), (0, 0, -1), 0.009)
    ring = [V((0.032 * math.cos(a), 0, -0.045 + 0.032 * math.sin(a))) for a in [2 * math.pi * k / 16 for k in range(16)]]
    b.tube(ring + [ring[0]], 0.012, BARE, sides=8, caps=False, up=Y)
    z = -0.045 - 0.032 - ln / 2 + 2 * wire + 0.012
    n = int((L - 0.2 + z) / pitch)
    for i in range(n):
        wide = X if i % 2 == 0 else Y
        chain_link(b, V((0, 0, z - i * pitch)), Z, Y if i % 2 == 0 else X, ln, 0.088, wire)
        _ = wide
    zb = z - (n - 1) * pitch - ln / 2 + wire
    # bottom: a bow shackle with its pin
    bow = [V((0.04 * math.cos(a), 0, zb - 0.075 - 0.04 * math.sin(a))) for a in [math.pi * k / 10 for k in range(11)]]
    pts = [V((0.04, 0, zb - 0.01))] + bow + [V((-0.04, 0, zb - 0.01))]
    wide_axis = Y if n % 2 == 0 else X
    if n % 2 == 1:
        pts = [V((p.y, p.x, p.z)) for p in pts]
    b.tube(pts, 0.014, BARE, sides=8)
    a0, a1 = pts[0], pts[-1]
    d = (a1 - a0).normalized()
    hard.cyl(b, a0 - d * 0.03 + V((0, 0, 0.0)), a1 + d * 0.03, 0.012, BRASS, 10, ch=0.002)
    for p in (a0, a1):
        hard.sphere(b, p, 0.021, BARE, 10, 6)
    _ = wide_axis
    return core.finalize(b, sharp_angle=50.0), round(float(min(p.z for p in pts)) - 0.014, 3)


def build_fan():
    R = 1.5
    b = core.Builder("fan_large")
    # shroud: bolted mounting flange, bellmouth and a deep ring
    hard.lathe(b, [(R - 0.24, -0.25), (R - 0.06, -0.25), (R - 0.06, 0.13), (R, 0.13), (R, 0.21), (R - 0.03, 0.25),
                   (R - 0.13, 0.25), (R - 0.18, 0.21), (R - 0.22, 0.12), (R - 0.24, 0.0), (R - 0.24, -0.25)],
               (0, 0, 0), Y, DARK, 72, X)
    hard.bolt_circle(b, V((0, 0.25, 0)), Y, R - 0.075, 24, 0.028, BARE, ref=X)
    for k in range(12):    # ribs around the outside of the ring
        a = 2 * math.pi * (k + 0.5) / 12
        m = Matrix.Rotation(-a, 4, "Y")
        hard.cbox(b, (R - 0.07, -0.24, -0.03), (R - 0.005, 0.14, 0.03), DARK, 0.01, m=m)
    # motor on a three-arm spider behind the rotor
    hard.lathe(b, [(0, -0.25), (0.20, -0.25), (0.24, -0.21), (0.24, -0.06), (0.20, -0.02), (0.0, -0.02)], (0, 0, 0), Y, GREEN, 28, X)
    for k in range(3):
        a = 2 * math.pi * k / 3 + math.pi / 2
        m = Matrix.Rotation(-a, 4, "Y")
        hard.cbox(b, (0.20, -0.22, -0.05), (R - 0.20, -0.12, 0.05), DARK, 0.012, m=m)
        hard.cbox(b, (0.19, -0.20, -0.012), (R - 0.19, -0.06, 0.012), DARK, 0.006, m=m)
    # guard in front: three rings on eight rods
    for rr in (0.45, 0.85, 1.2):
        ring = [V((rr * math.cos(a), 0.215, rr * math.sin(a))) for a in [2 * math.pi * k / 64 for k in range(64)]]
        b.tube(ring + [ring[0]], 0.014, BARE, sides=6, caps=False, up=Y)
    for k in range(8):
        a = 2 * math.pi * (k + 0.5) / 8
        b.tube([(0.16 * math.cos(a), 0.235, 0.16 * math.sin(a)), ((R - 0.15) * math.cos(a), 0.235, (R - 0.15) * math.sin(a))],
               0.016, BARE, sides=6)
    hard.lathe(b, [(0, 0.20), (0.17, 0.20), (0.17, 0.245), (0.14, 0.26), (0, 0.265)], (0, 0, 0), Y, BARE, 20, X)
    housing = core.finalize(b, sharp_angle=50.0)

    b = core.Builder("fan_large_blades")
    hard.lathe(b, [(0, -0.01), (0.20, -0.01), (0.22, 0.01), (0.22, 0.13), (0.19, 0.16), (0.10, 0.18), (0, 0.185)], (0, 0, 0), Y,
               BARE, 28, X)
    prof = [(math.cos(2 * math.pi * k / 20), math.sin(2 * math.pi * k / 20)) for k in range(20)]
    nb = 5
    for i in range(nb):
        a = 2 * math.pi * i / nb
        rot = Matrix.Rotation(-a, 4, "Y")
        n = 18
        pts, sc = [], []
        for k in range(n + 1):
            t = k / n
            r = lerp(0.16, R - 0.30, t)
            sweep = 0.16 * t * t
            pts.append(rot @ V((r, 0.075, -sweep * r)))
            chord = lerp(0.26, 0.68, math.sin(math.pi * min(1.0, t * 1.15) * 0.5)) * (1.0 if t < 0.85 else
                                                                                  math.cos((t - 0.85) / 0.15 * 1.2) ** 0.6)
            sc.append((chord / 2, lerp(0.024, 0.010, t)))
        # blade pitch: steep at the root, flatter at the tip
        b.tube(pts, 1.0, DARK, profile=prof, scale_xy=sc,
               up=rot.to_3x3() @ V((0.0, math.sin(math.radians(34)), math.cos(math.radians(34)))), twist=math.radians(16))
        # root cuff
        hard.cbox(b, (0.17, 0.03, -0.07), (0.33, 0.12, 0.07), BARE, 0.012, m=rot @ Matrix.Rotation(math.radians(0), 4, "X"))
    blades = core.finalize(b, sharp_angle=50.0)
    return housing, blades


def build_vent():
    b = core.Builder("vent_grille")
    Wd, Hh, D = 1.0, 0.6, 0.09
    blk = Block(b, (-Wd / 2, 0.0, -Hh / 2), (Wd / 2, D, Hh / 2), ch=0.012, bevel=0.02)
    f = blk["+y"]
    f.recess(-Wd / 2 + 0.07, Wd / 2 - 0.07, -Hh / 2 + 0.07, Hh / 2 - 0.07, 0.07, "Rubber_Black", 0.012)
    f.louvres(-Wd / 2 + 0.075, Wd / 2 - 0.075, -Hh / 2 + 0.085, Hh / 2 - 0.085, -0.07, 7, DARK, slat=0.062, t=0.01, angle=35)
    f.box(-0.016, 0.016, -Hh / 2 + 0.07, Hh / 2 - 0.07, -0.072, -0.004, DARK, 0.005)
    f.rivet_rect(-Wd / 2 + 0.035, Wd / 2 - 0.035, -Hh / 2 + 0.035, Hh / 2 - 0.035, 0.0, 0.132, 0.011, kind="bolt")
    blk.build()
    return core.finalize(b, sharp_angle=50.0)


def main():
    args = core.parse_args()
    core.reset_scene()
    cat = "structure"
    pv = dict(lens=60)
    if core.wanted(args, "pipe_straight_4"):
        o = build_pipe_straight()
        core.ship(o, args, cat, "center of the x = 0 end, on the pipe axis; runs along +X",
                  "0.4 m pipe, 4 m long, Hull_Green with bare bolted flanges (0.55 m across), riveted coupling, hanger "
                  "saddles on top and a brass tracer line on the camera side.", ends=[[0, 0, 0], [4, 0, 0]])
        preview.shots(o, args, "pipe_straight_4", color="amber", lit_az=70, lit_el=10, day_az=58, day_el=18,
                      light_pos=(0.3, 0.3, 2.5), light_power=0.5, ground=False, **pv)
    if core.wanted(args, "pipe_elbow"):
        o, end = build_pipe_elbow()
        core.ship(o, args, cat, "center of the inlet end (x = 0), on the pipe axis; the inlet runs along +X",
                  "90 degree bend from +X up to +Z, outlet face center at (0.5, 0, 0.5). Rotate about Y for the other "
                  "three bends.", ends=[[0, 0, 0], end])
        preview.shots(o, args, "pipe_elbow", color="cyan", lit_az=65, lit_el=10, day_az=55, day_el=18,
                      light_pos=(0.1, 0.6, 1.2), light_power=0.5, ground=False, **pv)
    if core.wanted(args, "pipe_valve"):
        o = build_pipe_valve()
        core.ship(o, args, cat, "center of the x = 0 end, on the pipe axis; runs along +X",
                  "1 m gate valve section: bulged body, bolted bonnet and a 0.48 m handwheel facing the camera (+Y, "
                  "rim at y = 0.78).", ends=[[0, 0, 0], [1, 0, 0]], wheel_center=[0.5, 0.78, 0], wheel_axis=[0, 1, 0])
        preview.shots(o, args, "pipe_valve", color="amber", lit_az=62, lit_el=10, day_az=50, day_el=18,
                      light_pos=(0.1, 0.5, 1.4), light_power=0.5, ground=False, **pv)
    if core.wanted(args, "girder_4"):
        o = build_girder()
        core.ship(o, args, cat, "x = 0 end, bottom of the lower chord, centered in depth (y = 0)",
                  "Riveted Warren lattice girder: 4 m long, 0.5 m deep, 0.3 m wide chords, doubled flat-bar "
                  "diagonals and gusset plates. Open lattice: light and shadows pass through.", tile_size_m=[4, 0.3, 0.5])
        preview.shots(o, args, "girder_4", color="cyan", lit_az=72, lit_el=8, day_az=60, day_el=16,
                      light_pos=(0.3, 0.3, 2.5), light_power=0.5, ground=False, **pv)
    if core.wanted(args, "pillar_8"):
        o = build_pillar()
        core.ship(o, args, cat, "bottom center",
                  "8 m riveted box column: 1.2 m plinth and capital, 0.94 m shaft with three storeys of X-laced "
                  "recessed panels on all four sides, conduit and brass line up the camera face.", tile_size_m=[1.2, 1.2, 8])
        preview.shots(o, args, "pillar_8", color="amber", lit_az=62, lit_el=4, day_az=50, day_el=10,
                      light_pos=(-0.6, 0.3, 0.45), light_power=0.25, **pv)
    if core.wanted(args, "cable_hanging_6"):
        o = build_cables()
        core.ship(o, args, cat, "left anchor (x = 0); the right anchor is at x = 6, same height",
                  "Five rubber cables of different weights drooping 0.6-1.2 m between two bolted anchor brackets, "
                  "tied together in three places.", ends=[[0, 0, 0], [6, 0, 0]])
        preview.shots(o, args, "cable_hanging_6", color="cyan", lit_az=78, lit_el=4, day_az=66, day_el=10,
                      light_pos=(0.4, 0.2, 1.4), light_power=0.5, ground=False, **pv)
    if core.wanted(args, "chain_4"):
        o, zb = build_chain()
        core.ship(o, args, cat, "top (ceiling eye plate); hangs down -Z",
                  "4 m of 15 cm stadium links from an eye plate, ending in a bow shackle (fits the catwalk hanger "
                  "eyes). Swing it at the origin.", bottom_z=zb)
        preview.shots(o, args, "chain_4", color="amber", lit_az=70, lit_el=0, day_az=60, day_el=4,
                      light_pos=(-2.0, 0.2, 0.5), light_power=0.25, ground=False, **pv)
    if core.wanted(args, "fan_large") or core.wanted(args, "fan_large_blades"):
        housing, blades = build_fan()
        core.ship(housing, args, cat, "center of the fan, on its axis; axis along Y",
                  "3 m wall fan housing, 0.5 m deep (y -0.25..+0.25): bolted shroud with bellmouth, green motor on a "
                  "three-arm spider behind the rotor, bare wire guard in front.", rotor="fan_large_blades at the origin")
        core.ship(blades, args, cat, "center of the hub, on the axis; spin about Y",
                  "Five swept, twisted blades on a bare hub, 2.4 m across. Sits at the housing origin.",
                  attach_to="fan_large", pivot_in_parent=[0, 0, 0], spin_axis=[0, 1, 0])
        blades.rotation_euler = (0, math.radians(13), 0)
        preview.shots([housing, blades], args, "fan_large", color="amber", lit_az=68, lit_el=6, day_az=58, day_el=12,
                      light_pos=(0.15, 0.5, 0.85), light_power=0.4, ground=False, **pv)
        blades.rotation_euler = (0, 0, 0)
        preview.shots(blades, args, "fan_large_blades", color="cyan", lit_az=68, lit_el=6, day_az=58, day_el=12,
                      light_pos=(0.15, 0.5, 0.85), light_power=0.4, ground=False, **pv)
    if core.wanted(args, "vent_grille"):
        o = build_vent()
        core.ship(o, args, cat, "center of the mounting plane (y = 0); the grille faces +Y",
                  "1.0 x 0.6 m louvred wall vent, 9 cm deep, bolted frame, dark throat behind seven slats.")
        preview.shots(o, args, "vent_grille", color="cyan", lit_az=66, lit_el=10, day_az=55, day_el=16,
                      light_pos=(0.1, 0.8, 1.3), light_power=0.5, ground=False, **pv)


if __name__ == "__main__":
    main()
