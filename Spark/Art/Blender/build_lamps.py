"""SPARK lamps. The glass is Emissive_Lamp (lit at runtime); put the point light at `light` from
the manifest.

  lamp_wall     caged bulkhead lamp; origin at the center of its back (mounting plane y = 0), it
                projects toward +Y (the camera). Rotate it to mount on other surfaces.
  lamp_hanging  enamel pendant on a cable; origin at the top (ceiling rose) so it can swing.
  lamp_post     2.5 m post with a caged lantern head; origin at the bottom center.
"""
import math
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from mathutils import Matrix, Vector  # noqa: E402

from kit import core, hard, preview  # noqa: E402
from kit.core import V, lerp  # noqa: E402

DARK, RUST, GREEN, BARE, BRASS = "Hull_Dark", "Hull_Rust", "Hull_Green", "Metal_Bare", "Metal_Brass"
LAMP = "Emissive_Lamp"
XZ = Matrix(((1, 0, 0, 0), (0, 0, -1, 0), (0, 1, 0, 0), (0, 0, 0, 1)))   # local (x, y, z) -> world (x, -z, y)


def stadium(r, half, n=10):
    """Capsule outline in the XZ plane: semicircles of radius r around (0, +-half)."""
    pts = []
    for k in range(n + 1):
        a = math.pi * k / n
        pts.append((r * math.cos(a), half + r * math.sin(a)))
    for k in range(n + 1):
        a = math.pi + math.pi * k / n
        pts.append((r * math.cos(a), -half + r * math.sin(a)))
    return pts


def build_wall():
    b = core.Builder("lamp_wall")
    # cast base: back plate, raised body, gasket ring
    plate = [(x, z) for x, z in hard.rrect(-0.17, -0.27, 0.17, 0.27, 0.05, seg=5)]
    hard.plate(b, plate, 0.035, DARK, m=Matrix.Translation((0, 0.035, 0)) @ XZ, ch=0.008)
    hard.plate(b, stadium(0.135, 0.10, 12), 0.05, DARK, m=Matrix.Translation((0, 0.08, 0)) @ XZ, ch=0.012)
    hard.plate(b, stadium(0.118, 0.10, 12), 0.022, BARE, m=Matrix.Translation((0, 0.098, 0)) @ XZ, ch=0.006)
    for sx in (-1, 1):
        for sz in (-1, 1):
            hard.bolt(b, (sx * 0.125, 0.035, sz * 0.225), (0, 1, 0), 0.013, BARE)
    # glass: a capsule dome
    r, half, D = 0.098, 0.10, 0.105
    y0 = 0.094

    n = 12
    ring = []      # (center z, angle) around the capsule outline
    for k in range(n + 1):
        ring.append((half, math.pi * k / n))
    for k in range(n + 1):
        ring.append((-half, math.pi + math.pi * k / n))

    def glass(u, v):
        cz, ang = ring[int(round(u * len(ring))) % len(ring)]
        ph = v * math.pi / 2
        rr = r * math.cos(ph)
        return V((rr * math.cos(ang), y0 + D * math.sin(ph), cz + rr * math.sin(ang)))

    faces, _ = b.surface(glass, len(ring), 8, LAMP, closed_u=True)
    import bmesh
    f0 = max(faces, key=lambda f: f.calc_area())
    if f0.normal.dot(f0.calc_center_median() - V((0, y0 - 0.05, 0))) < 0:
        bmesh.ops.reverse_faces(b.bm, faces=faces)
    b.uv_box(faces)
    # cage: three hoops and a keel bar
    rc = 0.128
    for z in (-0.11, 0.0, 0.11):
        pts = [(rc * math.cos(a), 0.088 + rc * 1.02 * math.sin(a), z) for a in [math.pi * k / 14 for k in range(15)]]
        b.tube(pts, 0.0085, BARE, sides=8)
    keel = []
    for k in range(9):
        a = math.pi / 2 * k / 8
        keel.append((0, 0.088 + rc * 1.02 * math.sin(a), -half - 0.012 - rc * math.cos(a)))
    for k in range(9):
        a = math.pi / 2 * (1 - k / 8)
        keel.append((0, 0.088 + rc * 1.02 * math.sin(a), half + 0.012 + rc * math.cos(a)))
    b.tube(keel, 0.0085, BARE, sides=8)
    for sx in (-1, 1):
        for z in (-0.11, 0.0, 0.11):
            hard.cyl(b, (sx * rc, 0.075, z), (sx * rc, 0.097, z), 0.016, BARE, 10, ch=0.003)
    # conduit: gland on top, pipe up and back into the wall
    hard.lathe(b, [(0, 0), (0.034, 0), (0.034, 0.03), (0.026, 0.036), (0.026, 0.06), (0, 0.06)], (0, 0.085, 0.215), (0, 0, 1),
               BRASS, 6)
    pts = [(0, 0.085, 0.26), (0, 0.085, 0.40)]
    for k in range(1, 7):
        a = math.pi / 2 * k / 6
        pts.append((0, 0.085 - 0.07 * (1 - math.cos(a)), 0.40 + 0.07 * math.sin(a)))
    pts.append((0, -0.01, 0.47))
    b.tube(pts, 0.019, BARE, sides=12)
    hard.ring(b, (0, 0.0, 0.47), (0, 1, 0), 0.015, 0.042, 0.014, BARE, seg=16, ch=0.003)
    return core.finalize(b, sharp_angle=50.0)


def cage_bulb(b, c, axis, r_bulb, cage_r, cage_len, bars=6, mat=BARE, ref=None):
    """A pear bulb pointing along axis from c, with a wire guard around it."""
    prof = [(0.0, 0.0), (r_bulb * 0.45, 0.0), (r_bulb * 0.48, r_bulb * 0.5)]
    for k in range(1, 9):
        a = -math.pi / 2 * 0.55 + (math.pi / 2 * 1.55) * k / 8
        prof.append((r_bulb * math.cos(a), r_bulb * 1.45 + r_bulb * math.sin(a)))
    prof[-1] = (0.0, r_bulb * 2.45)
    hard.lathe(b, prof, c, axis, LAMP, 20, ref)
    m = hard.axis_matrix(c, axis, ref)
    for k in range(bars):
        a = 2 * math.pi * k / bars
        pts = []
        for i in range(11):
            t = i / 10
            rr = cage_r * (0.42 + 0.58 * math.sin(math.pi * min(1.0, t * 1.25) * 0.5) ) if t < 0.8 else \
                cage_r * math.cos((t - 0.8) / 0.2 * math.pi / 2) ** 0.7
            pts.append(m @ V((rr * math.cos(a), rr * math.sin(a), cage_len * t)))
        b.tube(pts, 0.0055, mat, sides=6)
    for t, rr in ((0.42, cage_r * 0.985), (0.78, cage_r * 1.0)):
        rr = cage_r * (0.42 + 0.58 * math.sin(math.pi * min(1.0, t * 1.25) * 0.5))
        ring = [m @ V((rr * math.cos(2 * math.pi * k / 24), rr * math.sin(2 * math.pi * k / 24), cage_len * t))
                for k in range(24)]
        b.tube(ring + [ring[0]], 0.0055, mat, sides=6, caps=False)
    hard.sphere(b, m @ V((0, 0, cage_len)), 0.012, mat, 8, 5)


def build_hanging():
    b = core.Builder("lamp_hanging")
    L = 1.15                       # cable length to the shade neck
    dn = V((0, 0, -1))
    # ceiling rose and strain relief
    hard.lathe(b, [(0, 0), (0.075, 0), (0.075, 0.012), (0.05, 0.04), (0.022, 0.055), (0.022, 0.085), (0, 0.085)],
               (0, 0, 0), dn, DARK, 20)
    b.tube([(0, 0, -0.06), (0, 0, -L)], 0.011, "Rubber_Black", sides=8)
    # safety chain: a second thin line with a slight belly
    pts = [(0.035, 0, -0.03)] + [(0.035 + 0.02 * math.sin(math.pi * t), 0.0, lerp(-0.03, -L + 0.02, t))
                                 for t in [k / 10 for k in range(1, 10)]] + [(0.035, 0, -L + 0.02)]
    b.tube(pts, 0.0045, BARE, sides=6)
    # neck, socket housing and the enamel shade (green outside, bare inside)
    o = V((0, 0, -L))
    hard.lathe(b, [(0, -0.02), (0.02, -0.02), (0.02, 0.0), (0.042, 0.012), (0.042, 0.05), (0.052, 0.058), (0.052, 0.12),
                   (0.045, 0.13)], o, dn, BARE, 20)
    R = 0.30
    outer = [(0.045, 0.13), (0.07, 0.135), (0.11, 0.165), (0.19, 0.215), (R - 0.02, 0.245), (R, 0.262), (R + 0.006, 0.275)]
    hard.lathe(b, outer, o, dn, GREEN, 40)
    hard.lathe(b, [(R + 0.006, 0.275), (R, 0.284), (R - 0.012, 0.280)], o, dn, BARE, 40)       # rolled lip
    inner = [(R - 0.012, 0.280), (R - 0.03, 0.262), (0.19, 0.232), (0.11, 0.182), (0.06, 0.15), (0.0, 0.148)]
    hard.lathe(b, inner, o, dn, BARE, 40)
    for k in range(3):       # vent slots suggested by three little cowls on the shoulder
        a = 2 * math.pi * k / 3 + 0.5
        hard.cbox_c(b, (0.085 * math.cos(a), 0.085 * math.sin(a), -L - 0.150), (0.03, 0.03, 0.018), BARE, 0.004,
                    m=None)
    cage_bulb(b, o + dn * 0.15, dn, 0.058, 0.098, 0.235, bars=6)
    return core.finalize(b, sharp_angle=50.0), o + dn * 0.235


def build_post():
    b = core.Builder("lamp_post")
    up = V((0, 0, 1))
    # base flange with gussets and anchor bolts
    hard.lathe(b, [(0, 0), (0.19, 0), (0.19, 0.022), (0.175, 0.035), (0.09, 0.035), (0.075, 0.06), (0.075, 0.24),
                   (0.062, 0.27), (0.056, 0.30)], (0, 0, 0), up, DARK, 28)
    hard.bolt_circle(b, (0, 0, 0.035), up, 0.145, 6, 0.016, BARE)
    for k in range(6):
        a = 2 * math.pi * (k + 0.5) / 6
        tri = [(0.07, 0.03), (0.172, 0.03), (0.07, 0.20)]
        m = Matrix.Rotation(a, 4, "Z") @ Matrix.Translation((0, 0.009, 0)) @ XZ
        hard.plate(b, tri, 0.018, DARK, m=m, ch=0.004)
    # shaft with collars
    hard.lathe(b, [(0.056, 0.30), (0.052, 1.02), (0.066, 1.035), (0.066, 1.085), (0.050, 1.10), (0.044, 1.92), (0.058, 1.935),
                   (0.058, 1.975), (0.044, 1.99), (0.042, 2.04)], (0, 0, 0), up, DARK, 24)
    # ladder bar under the lantern
    b.tube([(-0.26, 0, 1.955), (0.26, 0, 1.955)], 0.014, BARE, sides=10)
    for sx in (-1, 1):
        hard.sphere(b, (sx * 0.265, 0, 1.955), 0.024, BARE, 10, 6)
    # service door on the shaft, facing the camera
    hard.cbox(b, (-0.032, 0.040, 0.48), (0.032, 0.068, 0.72), DARK, 0.006)
    for z in (0.50, 0.70):
        hard.bolt(b, (0.0, 0.068, z), (0, 1, 0), 0.008, BARE)
    # lantern: gallery, glass, cage bars, vented cap, finial
    z0 = 2.04
    hard.lathe(b, [(0.042, 0.0), (0.085, 0.025), (0.135, 0.04), (0.145, 0.05), (0.145, 0.07), (0.118, 0.078)], (0, 0, z0), up,
               DARK, 28)
    hard.lathe(b, [(0.118, 0.078), (0.118, 0.105), (0.108, 0.11)], (0, 0, z0), up, BARE, 28)
    hard.lathe(b, [(0.108, 0.11), (0.112, 0.20), (0.108, 0.305)], (0, 0, z0), up, LAMP, 28)
    hard.lathe(b, [(0.108, 0.305), (0.122, 0.31), (0.122, 0.33), (0.17, 0.335), (0.175, 0.345), (0.10, 0.385), (0.06, 0.40),
                   (0.06, 0.42), (0.085, 0.425), (0.035, 0.445), (0.016, 0.45), (0.016, 0.475), (0.022, 0.482), (0.0, 0.50)],
               (0, 0, z0), up, DARK, 28)
    for k in range(6):
        a = 2 * math.pi * k / 6
        ca, sa = math.cos(a), math.sin(a)
        b.tube([(0.134 * ca, 0.134 * sa, z0 + 0.06), (0.139 * ca, 0.139 * sa, z0 + 0.20), (0.134 * ca, 0.134 * sa, z0 + 0.335)],
               0.007, BARE, sides=6)
    ring = [(0.139 * math.cos(2 * math.pi * k / 28), 0.139 * math.sin(2 * math.pi * k / 28), z0 + 0.20) for k in range(28)]
    b.tube(ring + [ring[0]], 0.006, BARE, sides=6, caps=False)
    return core.finalize(b, sharp_angle=50.0), V((0, 0, z0 + 0.2))


def main():
    args = core.parse_args()
    core.reset_scene()
    if core.wanted(args, "lamp_wall"):
        o = build_wall()
        core.ship(o, args, "lamp", "center of the mounting plane (y = 0); the lamp projects toward +Y",
                  "Caged bulkhead lamp, 0.34 x 0.54 m base, glass capsule in Emissive_Lamp, conduit rising 0.47 m and "
                  "turning back into the wall.", light=[0, 0.16, 0], facing=[0, 1, 0])
        preview.shots(o, args, "lamp_wall", color="cyan", lit_az=58, lit_el=8, day_az=50, day_el=14, lens=70,
                      light_pos=(-0.8, 0.9, 0.9), light_power=0.35, ground=False)
    if core.wanted(args, "lamp_hanging"):
        o, lp = build_hanging()
        core.ship(o, args, "lamp", "top of the ceiling rose (the swing pivot); the lamp hangs down -Z",
                  "Green enamel pendant on a 1.15 m cable with safety chain, caged bulb in Emissive_Lamp. Swing it "
                  "about X or Y at the origin.", light=[round(v, 3) for v in lp], pivot="origin (top)")
        preview.shots(o, args, "lamp_hanging", color="cyan", lit_az=70, lit_el=-6, day_az=55, day_el=4, lens=70,
                      light_pos=(-0.6, 0.5, 0.2), light_power=0.3, ground=False)
    if core.wanted(args, "lamp_post"):
        o, lp = build_post()
        core.ship(o, args, "lamp", "bottom center",
                  "2.5 m post lamp: bolted base flange with gussets, collared shaft, ladder bar, caged lantern with "
                  "an Emissive_Lamp glass cylinder and a vented cap.", light=[round(v, 3) for v in lp])
        preview.shots(o, args, "lamp_post", color="cyan", lit_az=70, lit_el=4, day_az=55, day_el=10, lens=70,
                      light_pos=(-0.8, 0.4, 0.5), light_power=0.3)


if __name__ == "__main__":
    main()
