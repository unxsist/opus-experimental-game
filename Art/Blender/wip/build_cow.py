"""Holstein-Friesian dairy cow (attempt; only shipped if it passes review).

Anatomical lofts (pear-section barrel with a straight topline, angular hips with hook and pin
bones, thin dairy neck, long head), legs with knees/hocks/fetlocks, udder with teats, tail with
switch. Voxel-remesh union, light smoothing, decimation. Head toward +X.
COLOR_0 R = black patch mask for Hide_Cow_Holstein.
"""
import math
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
import bpy  # noqa: E402
from mathutils import Matrix, Vector, noise  # noqa: E402

from kit import core, organic, preview  # noqa: E402
from kit.core import V, clamp, lerp, smoothstep  # noqa: E402

HIDE = "Hide_Cow_Holstein"
PINK = "Hide_Cow_Pink"
HOOF = "Horn_Hoof"
FORE = [V((0.56, 0, 0.92)), V((0.6, 0, 0.47)), V((0.61, 0, 0.14)), V((0.635, 0, 0.0))]
HIND = [V((-0.46, 0, 0.92)), V((-0.7, 0, 0.5)), V((-0.66, 0, 0.14)), V((-0.64, 0, 0.0))]
FY, HY = 0.17, 0.2
POLL = V((1.02, 0, 1.36))
MUZZLE = V((1.42, 0, 0.98))
EYES = [V((1.13, s * 0.118, 1.255)) for s in (1, -1)]


def legs():
    out = []
    for s in (1, -1):
        out.append(("fore", [p + V((0, s * FY, 0)) for p in FORE]))
        out.append(("hind", [p + V((0, s * HY, 0)) for p in HIND]))
    return out


def build(name):
    b = core.Builder(name)
    # --- barrel: straight topline, deep pear-shaped belly, angular rump ----------------------------
    n = 34
    xs = [lerp(-0.9, 0.78, i / n) for i in range(n + 1)]
    keys = [
        (0.0, dict(w=0.12, h=0.16, dz=-0.04, e=2.2, bias=0.0, taper=0.2)),
        (0.05, dict(w=0.24, h=0.24, dz=-0.05, e=2.6, bias=0.0, taper=0.25)),
        (0.2, dict(w=0.29, h=0.33, dz=-0.1, e=2.8, bias=0.05, taper=0.3)),
        (0.45, dict(w=0.33, h=0.39, dz=-0.15, e=2.4, bias=0.12, taper=0.35)),
        (0.68, dict(w=0.31, h=0.39, dz=-0.14, e=2.3, bias=0.1, taper=0.4)),
        (0.86, dict(w=0.25, h=0.36, dz=-0.1, e=2.2, bias=0.1, taper=0.45)),
        (1.0, dict(w=0.15, h=0.26, dz=-0.04, e=2.1, bias=0.05, taper=0.4)),
    ]
    secs = organic.interp_sections(keys, [i / n for i in range(n + 1)])
    spine = [V((x, 0, 1.4 - 0.02 * math.sin((x + 0.9) / 1.68 * math.pi))) for x in xs]
    organic.loft(b, spine, secs, HIDE, n=32)
    # hook bones and pin bones (the bony dairy hips), shoulder blades, brisket
    for s in (1, -1):
        organic.ellipsoid(b, V((-0.55, s * 0.25, 1.37)), (0.1, 0.07, 0.06), HIDE)
        organic.ellipsoid(b, V((-0.86, s * 0.09, 1.33)), (0.06, 0.05, 0.05), HIDE)
        organic.ellipsoid(b, V((0.55, s * 0.17, 1.12)), (0.2, 0.06, 0.24), HIDE,
                          rot=Matrix.Rotation(math.radians(-20), 3, "Y"))
        # thigh: thin, slightly concave dairy thigh from hip to stifle
        organic.capsule_path(b, [V((-0.62, s * 0.2, 1.2)), V((-0.5, s * 0.22, 0.88))], [0.13, 0.1], HIDE)
        # forearm muscle
        organic.capsule_path(b, [V((0.55, s * 0.17, 0.95)), FORE[1] + V((0, s * FY, 0.06))], [0.085, 0.05], HIDE)
    organic.ellipsoid(b, V((0.72, 0, 0.82)), (0.14, 0.13, 0.12), HIDE)  # brisket
    # --- neck and dewlap ----------------------------------------------------------------------
    neck = core.bezier_points(V((0.62, 0, 1.18)), V((0.8, 0, 1.24)), V((0.92, 0, 1.3)), V((1.03, 0, 1.3)), 10)
    nsec = organic.interp_sections([(0.0, dict(w=0.2, h=0.27, e=2.2, dz=-0.03)),
                                    (0.5, dict(w=0.13, h=0.2, e=2.2, dz=-0.04)),
                                    (1.0, dict(w=0.1, h=0.14, e=2.1, dz=-0.02))], [i / 9 for i in range(10)])
    organic.loft(b, neck, nsec, HIDE, n=24)
    # --- head: poll, broad flat forehead, long face, wide muzzle --------------------------------
    hp = core.bezier_points(POLL, POLL + V((0.1, 0, -0.03)), MUZZLE + V((-0.12, 0, 0.12)), MUZZLE, 14)
    hsec = organic.interp_sections([
        (0.0, dict(w=0.085, h=0.08, e=2.4, taper=0.1)),
        (0.18, dict(w=0.112, h=0.1, e=3.0, taper=0.2, bias=0.15)),
        (0.45, dict(w=0.085, h=0.085, e=2.7, taper=0.15, bias=0.25)),
        (0.75, dict(w=0.072, h=0.075, e=2.6, taper=0.1, bias=0.2)),
        (0.92, dict(w=0.088, h=0.07, e=2.5, taper=0.0, bias=0.1)),
        (1.0, dict(w=0.07, h=0.05, e=2.2))], [i / 13 for i in range(14)])
    organic.loft(b, hp, hsec, HIDE, n=26)
    # lower jaw / cheeks
    organic.ellipsoid(b, V((1.13, 0, 1.13)), (0.14, 0.085, 0.07), HIDE,
                      rot=Matrix.Rotation(math.radians(-45), 3, "Y"))
    # eye bulges with brows, ears, nose pad
    for e in EYES:
        organic.ellipsoid(b, e, (0.022, 0.016, 0.02), HOOF)
        sgn = 1 if e.y > 0 else -1
        organic.ellipsoid(b, e + V((-0.01, -sgn * 0.01, 0.022)), (0.035, 0.02, 0.014), HIDE,
                          rot=Matrix.Rotation(math.radians(-25), 3, "Y"))
        rot = (Matrix.Rotation(sgn * math.radians(-10), 3, "X") @ Matrix.Rotation(sgn * math.radians(80), 3, "Z"))
        organic.ellipsoid(b, POLL + V((0.0, sgn * 0.16, -0.04)), (0.11, 0.05, 0.014), HIDE, rot=rot)
    organic.ellipsoid(b, MUZZLE + V((0.012, 0, 0.01)), (0.04, 0.085, 0.06), PINK,
                      rot=Matrix.Rotation(math.radians(-40), 3, "Y"))
    # --- legs ---------------------------------------------------------------------------------
    for kind, pts in legs():
        if kind == "fore":
            organic.capsule_path(b, pts[0:2], [0.075, 0.05], HIDE, sides=14)
        else:
            organic.capsule_path(b, pts[0:2], [0.08, 0.042], HIDE, sides=14)
            organic.ellipsoid(b, pts[1] + V((-0.02, 0, 0.0)), (0.05, 0.04, 0.05), HIDE)  # hock point
        organic.ellipsoid(b, pts[1], (0.05, 0.045, 0.055), HIDE)                       # knee / hock
        organic.capsule_path(b, pts[1:3], [0.04, 0.034], HIDE, sides=12)               # cannon
        organic.ellipsoid(b, pts[2], (0.045, 0.042, 0.04), HIDE)                       # fetlock
        organic.capsule_path(b, [pts[2], pts[3] + V((0.03, 0, 0.07))], [0.038, 0.04], HIDE, sides=12)
        hoof = [(0.0, 0.0), (0.06, 0.0), (0.057, 0.03), (0.048, 0.075), (0.0, 0.08)]
        b.lathe(hoof, HOOF, segments=14, m=Matrix.Translation(pts[3] + V((0.03, 0, 0.0))))
    # --- udder and teats ------------------------------------------------------------------------
    organic.ellipsoid(b, V((-0.42, 0, 0.66)), (0.24, 0.19, 0.17), PINK)
    for s in (1, -1):
        organic.ellipsoid(b, V((-0.46, s * 0.09, 0.62)), (0.15, 0.1, 0.12), PINK)
        for x in (-0.53, -0.33):
            organic.capsule_path(b, [V((x, s * 0.08, 0.53)), V((x + 0.005, s * 0.085, 0.45))], [0.017, 0.013],
                                 PINK, sides=10)
    organic.capsule_path(b, [V((-0.2, 0.0, 0.66)), V((0.25, 0.04, 0.68))], [0.04, 0.025], PINK)  # milk vein
    # --- tail -----------------------------------------------------------------------------------
    tail = core.bezier_points(V((-0.9, 0, 1.36)), V((-0.97, 0, 1.3)), V((-0.96, 0, 0.9)), V((-0.94, 0.02, 0.48)), 12)
    organic.loft(b, tail, [dict(w=lerp(0.045, 0.018, i / 11), h=lerp(0.05, 0.018, i / 11)) for i in range(12)],
                 HIDE, n=10)
    organic.ellipsoid(b, V((-0.94, 0.02, 0.4)), (0.05, 0.05, 0.12), HIDE)  # switch

    obj = core.finalize(b, sharp_angle=180.0, recenter=False)
    me = organic.remesh_union(obj, voxel=0.0075, smooth_iter=5, smooth_factor=0.5)
    me = organic.decimate(obj, 40000)

    lg = legs()

    def region(c, nrm):
        if c.z < 0.085:
            for kind, pts in lg:
                if (V((c.x, c.y, 0)) - V((pts[3].x + 0.03, pts[3].y, 0))).length < 0.075:
                    return HOOF
        for e in EYES:
            if (c - e).length < 0.024:
                return HOOF
        if (c - (MUZZLE + V((0.012, 0, 0.01)))).length < 0.095 and c.x > MUZZLE.x - 0.06:
            return PINK
        if c.z < 0.86 and -0.72 < c.x < -0.12 and abs(c.y) < 0.24:
            # udder region below the belly line between the hind legs
            d_leg = min(organic.poly_dist(c, pts)[0] for kind, pts in lg if kind == "hind")
            if d_leg > 0.07 and c.z < 0.8:
                return PINK
        return HIDE

    organic.assign(me, [HIDE, PINK, HOOF], region)

    def holstein(co, nrm):
        # large irregular black patches; white lower legs, belly, tail switch and a face blaze
        n1 = noise.noise(co * 1.6 + V((4.2, 1.3, 0.7)))
        n2 = noise.noise(co * 4.5 + V((0.3, 9.1, 2.2)))
        v = n1 + 0.35 * n2
        black = smoothstep(-0.02, 0.06, v)
        if co.z < 0.5 or (co.z < 0.75 and abs(co.y) < 0.2 and -0.3 < co.x < 0.45):
            black *= 0.0
        if co.x < -0.88 and co.z < 0.55:
            black = 0.0
        d, t = organic.poly_dist(co, [POLL, MUZZLE])
        if t > 0.15 and abs(co.y) < 0.04 and nrm.x > 0.2:
            black = 0.0          # blaze
        if t < 0.5 and d < 0.16 and abs(co.y) > 0.06:
            black = max(black, 0.9)  # dark eye patches typical of Holsteins
        return (black, 0.0, 0.0, 1.0)

    organic.vertex_colors(me, holstein)
    organic.box_uv(me)
    core.recenter_bottom(obj, xy=False)
    return obj


def main():
    args = core.parse_args()
    core.reset_scene()
    if not core.wanted(args, "cow_holstein"):
        return
    obj = build("cow_holstein")
    core.ship(obj, args, "animal", 650.0, 0.0,
              "Holstein cow, head +X. COLOR_0 R = black patch mask for Hide_Cow_Holstein; udder/muzzle "
              "Hide_Cow_Pink; hooves/eyes Horn_Hoof.")
    if not args.no_preview:
        preview.standard([obj], args, "cow_holstein", az=40.0, el=8.0, lens=50.0,
                         extra_views=[dict(suffix="side", az=90.0, el=2.0, lens=85.0, margin=0.9),
                                      dict(suffix="head", az=35.0, el=6.0, lens=85.0,
                                           target=V((1.2, 0, 1.15)), dist=2.4)])


if __name__ == "__main__":
    main()
