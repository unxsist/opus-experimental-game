"""Texel ewe: woolly barrel body, short thick neck, broad bare face, horizontal ears, wool
'trousers' to the knees and hocks, thin bare lower legs, cloven hooves.

Built as overlapping anatomical lofts, unioned with a voxel remesh, smoothed, wool-displaced and
decimated. Head toward +X. Face and lower legs use Skin_Sheep_Dark (Texel faces are pale: tint in
Unreal; a Suffolk-style dark face works with the same slot). Vertex color R = wool clump mask.
"""
import math
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
import bpy  # noqa: E402
from mathutils import Matrix, Vector, noise  # noqa: E402

from kit import core, organic, preview  # noqa: E402
from kit.core import V, clamp, lerp, smoothstep  # noqa: E402

FRONT_LEG = [V((0.22, 0.0, 0.44)), V((0.235, 0.0, 0.24)), V((0.24, 0.0, 0.07)), V((0.25, 0.0, 0.0))]
HIND_LEG = [V((-0.28, 0.0, 0.44)), V((-0.36, 0.0, 0.25)), V((-0.315, 0.0, 0.07)), V((-0.305, 0.0, 0.0))]
LEG_Y = (0.105, 0.11)
HEAD_A = V((0.45, 0.0, 0.8))       # poll
HEAD_B = V((0.715, 0.0, 0.64))     # nose tip
EYES = [V((0.54, sgn * 0.073, 0.775)) for sgn in (1, -1)]
NOSTRILS = [V((0.713, sgn * 0.018, 0.652)) for sgn in (1, -1)]
EARS = [V((0.485, sgn * 0.13, 0.8)) for sgn in (1, -1)]


def leg_lines():
    out = []
    for sgn in (1, -1):
        out.append(("front", [p + V((0, sgn * LEG_Y[0], 0)) for p in FRONT_LEG]))
        out.append(("hind", [p + V((0, sgn * LEG_Y[1], 0)) for p in HIND_LEG]))
    return out


def build(name):
    b = core.Builder(name)
    W = "Wool_Sheep"
    # body barrel
    xs = [lerp(-0.46, 0.36, i / 30) for i in range(31)]
    keys = [(0.0, dict(w=0.08, h=0.1, dz=-0.02, e=2.0, bias=0.0)),
            (0.08, dict(w=0.2, h=0.215, dz=-0.01, e=2.2, bias=0.0)),
            (0.22, dict(w=0.262, h=0.245, dz=0.0, e=2.4, bias=0.02)),
            (0.5, dict(w=0.275, h=0.24, dz=-0.01, e=2.4, bias=0.1)),
            (0.76, dict(w=0.26, h=0.245, dz=-0.012, e=2.3, bias=0.14)),
            (0.9, dict(w=0.215, h=0.22, dz=0.0, e=2.2, bias=0.1)),
            (1.0, dict(w=0.12, h=0.14, dz=0.03, e=2.0, bias=0.0))]
    secs = organic.interp_sections(keys, [i / 30 for i in range(31)])
    spine = [V((x, 0, 0.6 + 0.03 * math.sin((x + 0.46) / 0.82 * math.pi) + 0.02 * (x + 0.46))) for x in xs]
    organic.loft(b, spine, secs, W, n=28)
    # neck
    neck = core.bezier_points(V((0.25, 0, 0.65)), V((0.36, 0, 0.68)), V((0.42, 0, 0.73)), V((0.49, 0, 0.77)), 10)
    nsec = organic.interp_sections([(0.0, dict(w=0.17, h=0.18, e=2.2)), (0.6, dict(w=0.13, h=0.135, e=2.2)),
                                    (1.0, dict(w=0.095, h=0.1, e=2.1))], [i / 9 for i in range(10)])
    organic.loft(b, neck, nsec, W, n=20)
    # head: broad flat forehead, tapering muzzle, slight Roman nose
    hp = core.bezier_points(HEAD_A, HEAD_A + V((0.08, 0, 0.0)), HEAD_B + V((-0.08, 0, 0.05)), HEAD_B, 12)
    hsec = organic.interp_sections([
        (0.0, dict(w=0.068, h=0.07, e=2.2, dz=0.0, bias=0.0)),
        (0.28, dict(w=0.078, h=0.076, e=2.6, dz=0.004, bias=0.12)),
        (0.6, dict(w=0.063, h=0.062, e=2.5, dz=0.0, bias=0.15)),
        (0.88, dict(w=0.052, h=0.05, e=2.4, dz=-0.003, bias=0.1)),
        (1.0, dict(w=0.04, h=0.038, e=2.2, dz=-0.005, bias=0.0))], [i / 11 for i in range(12)])
    organic.loft(b, hp, hsec, "Skin_Sheep_Dark", n=22)
    # jaw / cheeks and brow ridges over the eyes
    organic.ellipsoid(b, V((0.53, 0, 0.725)), (0.068, 0.064, 0.046), "Skin_Sheep_Dark",
                      rot=Matrix.Rotation(math.radians(-30), 3, "Y"))
    for e in EYES:
        organic.ellipsoid(b, e + V((-0.004, -0.006 * (1 if e.y > 0 else -1), 0.012)), (0.02, 0.012, 0.009),
                          "Skin_Sheep_Dark", rot=Matrix.Rotation(math.radians(-15), 3, "Y"))
    # ears: flat, horizontal, pointing out and slightly down/back
    for sgn in (1, -1):
        rot = (Matrix.Rotation(sgn * math.radians(-12), 3, "X") @ Matrix.Rotation(math.radians(8), 3, "Y") @
               Matrix.Rotation(sgn * math.radians(75), 3, "Z"))
        organic.ellipsoid(b, EARS[0 if sgn > 0 else 1], (0.07, 0.03, 0.01), "Skin_Sheep_Dark", rot=rot)
        organic.ellipsoid(b, EYES[0 if sgn > 0 else 1], (0.013, 0.009, 0.012), "Horn_Hoof")
    # tail (docked)
    organic.ellipsoid(b, V((-0.46, 0, 0.6)), (0.04, 0.04, 0.07), W,
                      rot=Matrix.Rotation(math.radians(20), 3, "Y"))
    # legs: wool trousers + bare lower legs + hooves
    for kind, pts in leg_lines():
        if kind == "front":
            organic.capsule_path(b, [pts[0] + V((0, 0, 0.03)), pts[1] + V((0, 0, 0.03))], [0.08, 0.052], W)
            organic.capsule_path(b, pts[1:3], [0.024, 0.02], "Skin_Sheep_Dark", sides=12)
            organic.ellipsoid(b, pts[1], (0.028, 0.028, 0.032), "Skin_Sheep_Dark")
        else:
            organic.capsule_path(b, [pts[0] + V((0.03, 0, 0.03)), pts[1] + V((0.01, 0, 0.04))], [0.095, 0.052], W)
            organic.capsule_path(b, pts[1:3], [0.024, 0.019], "Skin_Sheep_Dark", sides=12)
            organic.ellipsoid(b, pts[1], (0.03, 0.026, 0.03), "Skin_Sheep_Dark")
        organic.ellipsoid(b, pts[2], (0.022, 0.021, 0.024), "Skin_Sheep_Dark")
        hoof = [(0.0, 0.0), (0.026, 0.0), (0.024, 0.03), (0.02, 0.05), (0.0, 0.055)]
        b.lathe(hoof, "Horn_Hoof", segments=12, m=Matrix.Translation(pts[3] + V((0.006, 0, 0.0))))

    obj = core.finalize(b, sharp_angle=180.0, recenter=False)
    me = organic.remesh_union(obj, voxel=0.0055, smooth_iter=8, smooth_factor=0.6)

    legs = leg_lines()

    def region(c, n):
        if c.z < 0.052:
            for kind, pts in legs:
                if (V((c.x, c.y, 0)) - V((pts[3].x, pts[3].y, 0))).length < 0.06:
                    return "Horn_Hoof"
        for e in EYES:
            if (c - e).length < 0.0135:
                return "Horn_Hoof"
        if (c - (HEAD_B + V((0.004, 0, -0.004)))).length < 0.03:
            return "Horn_Hoof"
        # bare face: close to the head axis and in front of the poll
        d, t = organic.poly_dist(c, [HEAD_A, HEAD_A + (HEAD_B - HEAD_A) * 0.5, HEAD_B])
        if t > 0.12 and d < 0.1:
            return "Skin_Sheep_Dark"
        if (c - V((0.53, 0, 0.725))).length < 0.085 and c.x > 0.47:
            return "Skin_Sheep_Dark"
        for e in EARS:
            if (c - e).length < 0.085 and abs(c.y) > 0.08:
                return "Skin_Sheep_Dark"
        if c.z < 0.27:
            for kind, pts in legs:
                d, t = organic.poly_dist(c, pts)
                if d < 0.06:
                    return "Skin_Sheep_Dark"
        return "Wool_Sheep"

    me = organic.decimate(obj, 30000)
    # wool: lumpy staples, faded out near the bare face and legs so no cliffs form at the borders
    from mathutils import kdtree
    is_wool = [region(v.co, v.normal) == "Wool_Sheep" for v in me.vertices]
    bare = [v.co.copy() for v, w in zip(me.vertices, is_wool) if not w]
    kd = kdtree.KDTree(len(bare))
    for i, co in enumerate(bare):
        kd.insert(co, i)
    kd.balance()

    def wool(co, nrm, w):
        if not w:
            return co
        d = kd.find(co)[2] if bare else 1.0
        fade = smoothstep(0.0, 0.045, d)
        big = noise.noise(co * 7.0)
        mid = noise.noise(co * 15.0 + V((3.1, 0, 0)))
        return co + nrm * ((0.013 * big + 0.008 * mid + 0.006) * fade)

    def carve(co, nrm):
        for nn in NOSTRILS:
            d = (co - nn).length
            if d < 0.012:
                co = co - nrm * (0.006 * (1 - d / 0.012))
        mouth = [HEAD_B + V((-0.005, 0, -0.03)), HEAD_B + V((-0.05, 0.034, -0.036)),
                 HEAD_B + V((-0.05, -0.034, -0.036))]
        for a, c in ((mouth[0], mouth[1]), (mouth[0], mouth[2])):
            d, t = organic.seg_dist(co, a, c)
            if d < 0.005:
                co = co - nrm * (0.003 * (1 - d / 0.005))
        return co

    for v, w in zip(me.vertices, is_wool):
        v.co = carve(wool(v.co.copy(), v.normal.copy(), w), v.normal.copy())
    me.update()
    organic.assign(me, ["Wool_Sheep", "Skin_Sheep_Dark", "Horn_Hoof"], region)
    organic.box_uv(me)
    organic.vertex_colors(me, lambda co, n: (clamp(0.5 + 0.5 * noise.noise(co * 16.0)), 0.0, 0.0, 1.0))
    # sharp edges none; smooth everything
    for p in me.polygons:
        p.use_smooth = True
    core.recenter_bottom(obj, xy=False)
    return obj


def main():
    args = core.parse_args()
    core.reset_scene()
    if not core.wanted(args, "sheep"):
        return
    obj = build("sheep")
    core.ship(obj, args, "animal", 70.0, 0.0,
              "Texel ewe, head +X. Wool_Sheep body, Skin_Sheep_Dark face/legs (tint pale for Texel), "
              "Horn_Hoof hooves/eyes/nose. COLOR_0 R = wool clump mask.")
    if not args.no_preview:
        preview.standard([obj], args, "sheep", az=40.0, el=10.0, lens=50.0,
                         extra_views=[dict(suffix="side", az=90.0, el=2.0, lens=85.0, margin=0.9),
                                      dict(suffix="head", az=30.0, el=8.0, lens=85.0,
                                           target=V((0.62, 0, 0.78)), dist=1.4)])


if __name__ == "__main__":
    main()
