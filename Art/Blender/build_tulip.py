"""Dutch garden tulip (Tulipa gesneriana, Darwin hybrid type): tulip_a, tulip_b, tulip_c.

Stem, two broad glaucous leaves sheathing the stem, a cup of 6 tepals (3 outer pointed, 3 inner
broader). Petals and leaves are single-sided cards: use Two Sided materials in Unreal.

Vertex color (COLOR_0):
  R  petal base (0) to tip (1) gradient; 0 on non-petal parts
  G  1 on inner tepals, 0 elsewhere
  B  wind/bend weight: 0 at the ground, 1 at the flower top
"""
import math
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from mathutils import Matrix, Vector  # noqa: E402

from kit import core, preview  # noqa: E402
from kit.core import V, clamp, lerp, smoothstep  # noqa: E402

VARIANTS = {
    # height_m, lean_deg, lean_az_deg, curve, openness, nod_deg, leaf scale, seed
    "tulip_a": dict(stem=0.395, lean=5.0, lean_az=25.0, curve=0.35, open=0.08, nod=3.0,
                    leaf=1.0, leaf_az=200.0, phase=10.0),
    "tulip_b": dict(stem=0.325, lean=11.0, lean_az=-60.0, curve=0.8, open=0.45, nod=6.0,
                    leaf=0.92, leaf_az=40.0, phase=35.0),
    "tulip_c": dict(stem=0.43, lean=3.0, lean_az=140.0, curve=0.25, open=0.85, nod=2.0,
                    leaf=1.08, leaf_az=-80.0, phase=0.0),
}

CUP_H = 0.066          # tepal length along the axis (cup height)
STEM_R = 0.0039


def smin(a, b, k):
    h = clamp(0.5 + 0.5 * (b - a) / k)
    return lerp(b, a, h) - k * h * (1 - h)


def cup_profile(v, openness):
    """(radius, z) of the cup surface at fraction v of the petal length."""
    closed = [(0.0040, 0.000), (0.0125, 0.006), (0.0215, 0.019), (0.0250, 0.033),
              (0.0240, 0.047), (0.0195, 0.058), (0.0140, 0.066)]
    opened = [(0.0040, 0.000), (0.0135, 0.006), (0.0250, 0.018), (0.0320, 0.030),
              (0.0370, 0.041), (0.0405, 0.051), (0.0425, 0.058)]
    pts = [V((lerp(a[0], b[0], openness), 0.0, lerp(a[1], b[1], openness)))
           for a, b in zip(closed, opened)]
    dense = core.resample(core.catmull(pts, 8), 61)
    p = dense[int(round(clamp(v) * 60))]
    return p.x, p.z


def petal_halfwidth(v, inner):
    """Arc-length half width along the tepal: narrow claw, broad belly, pointed (outer) or
    blunter (inner) tip."""
    wmax = 0.0215 if inner else 0.0195
    base = 0.0028 / wmax
    if v < 0.55:
        f = base + (1 - base) * math.sin(0.5 * math.pi * v / 0.55) ** 1.25
    else:
        t = (v - 0.55) / 0.45
        rnd = max(0.0, 1 - t * t) ** 0.5
        f = smin(rnd, (3.4 if inner else 2.5) * (1 - t), 0.12)
    return max(0.0, f) * wmax


def add_tepal(b, mflower, theta_c, inner, openness, length_scale, wind_top):
    sep = -0.0011 if inner else 0.0011
    flare = 0.0 if inner else 0.035

    def pos(u, v):
        uu = u * 2 - 1
        vv = v
        r, z = cup_profile(vv, openness)
        z *= length_scale
        hw = petal_halfwidth(vv, inner)
        rr = max(r, 0.003)
        ang = theta_c + uu * hw / rr
        # outer tepal margins stand off a little, midrib slightly creased, tips flick outward
        rad = r + sep * (0.35 + 0.65 * smoothstep(0.0, 0.15, vv)) + flare * r * uu * uu * smoothstep(0.2, 0.9, vv)
        rad -= 0.0007 * math.exp(-(uu / 0.18) ** 2) * math.sin(math.pi * vv)
        rad += (0.0018 + 0.0022 * openness) * smoothstep(0.78, 1.0, vv) * (0.5 if inner else 1.0)
        p = Vector((rad * math.cos(ang), rad * math.sin(ang), z))
        return mflower @ p

    faces, grid = b.surface(pos, 7, 11, "Tulip_Petal", smooth=True,
                            uv_fn=lambda u, v: (u, v), vdist=lambda t: 1 - (1 - t) ** 1.2)
    # vertex colors: R base->tip, G inner flag, B wind
    for f in faces:
        for l in f.loops:
            l[b.col] = (l[b.uv].uv[1], 1.0 if inner else 0.0, wind_top, 1.0)
    # UVs: unit square per petal (petal texture space), flipped to keep u left->right
    return faces


def build(name, cfg):
    b = core.Builder(name, with_color=True)
    total_h = cfg["stem"] + CUP_H

    def wind(z):
        return clamp(z / total_h) ** 1.5

    # --- stem ----------------------------------------------------------------------------------
    lean = math.radians(cfg["lean"])
    az = math.radians(cfg["lean_az"])
    d = V((math.cos(az), math.sin(az), 0))
    H = cfg["stem"]
    top = V((0, 0, 0)) + d * (math.sin(lean) * H * 0.55) + V((0, 0, H * math.cos(lean * 0.6)))
    c = cfg["curve"]
    p0 = V((0, 0, 0))
    p1 = V((0, 0, H * 0.35))
    p2 = top - d * (math.sin(lean) * H * 0.25 * c) - V((0, 0, H * 0.3))
    p2 = p2 + d * (math.sin(lean) * H * 0.2)
    stem_pts = core.bezier_points(p0, p1, p2, top, 15)
    tans, norms, bins = core.transport_frames(stem_pts)
    radii = []
    for i, p in enumerate(stem_pts):
        s = i / (len(stem_pts) - 1)
        r = lerp(STEM_R * 1.05, STEM_R * 0.88, s)
        r = lerp(r, STEM_R * 1.28, smoothstep(0.88, 1.0, s))  # swelling under the flower
        radii.append(r)
    stem_faces = b.tube(stem_pts, radii, "Tulip_Stem", sides=8, caps=False)
    b.set_color(stem_faces, lambda l: (0.0, 0.0, wind(l.vert.co.z), 1.0))

    # --- flower frame --------------------------------------------------------------------------
    axis = tans[-1].copy()
    nod = math.radians(cfg["nod"])
    axis = (axis + d * math.sin(nod)).normalized()
    q = Vector((0, 0, 1)).rotation_difference(axis)
    mflower = Matrix.Translation(top) @ q.to_matrix().to_4x4() @ core.rot_z(math.radians(cfg["phase"]))

    # receptacle: small swollen base the tepals spring from
    rec = b.lathe([(STEM_R * 1.28, -0.004), (0.0052, -0.0015), (0.0056, 0.0015), (0.0042, 0.0045),
                   (0.0, 0.0055)], "Tulip_Stem", segments=10, m=mflower)
    b.set_color(rec, (0.0, 0.0, 1.0, 1.0))
    # pistil with a three-lobed stigma, and six stamens
    op = cfg["open"]
    pist = b.lathe([(0.0030, 0.003), (0.0034, 0.010), (0.0027, 0.019), (0.0046, 0.0215),
                    (0.0036, 0.0245), (0.0, 0.025)], "Tulip_Stem", segments=9, m=mflower)
    b.set_color(pist, (0.0, 0.0, 1.0, 1.0))
    for k in range(6 if op > 0.35 else 0):
        a = math.radians(30 + 60 * k)
        base = V((0.0045 * math.cos(a), 0.0045 * math.sin(a), 0.003))
        tip = V((0.0085 * math.cos(a), 0.0085 * math.sin(a), 0.017))
        fil = b.tube([mflower @ base, mflower @ tip], [0.0007, 0.0005], "Tulip_Stem", sides=4,
                     caps=False)
        ant_a = mflower @ (tip + V((0, 0, -0.001)))
        ant_b = mflower @ (tip + V((0, 0, 0.0085)))
        ant = b.tube([ant_a, ant_b], [0.0014, 0.0011], "Tulip_Petal", sides=5, caps=True)
        b.set_color(fil, (0.0, 0.0, 1.0, 1.0))
        b.set_color(ant, (0.0, 0.0, 1.0, 1.0))

    # --- tepals -------------------------------------------------------------------------------
    for k in range(3):
        add_tepal(b, mflower, math.radians(120 * k), False, op, 1.0, 1.0)
        add_tepal(b, mflower, math.radians(120 * k + 60), True, op, 0.965, 1.0)

    # --- leaves -------------------------------------------------------------------------------
    s = cfg["leaf"]
    leaf_specs = [
        # z0, length, width, azimuth offset, outward lean, droop, twist
        dict(z0=0.0, L=0.27 * s, W=0.088 * s, az=0.0, out=0.62, droop=0.45, twist=0.4,
             sheath=0.03),
        dict(z0=0.05, L=0.21 * s, W=0.060 * s, az=150.0, out=0.45, droop=0.2, twist=-0.5,
             sheath=0.03),
    ]
    base_az = math.radians(cfg["leaf_az"])
    for li, ls in enumerate(leaf_specs):
        add_leaf(b, stem_pts, radii, ls, base_az + math.radians(ls["az"]), wind, li)

    obj = core.finalize(b, sharp_angle=75.0, recenter=False)
    return obj


def stem_point_at(stem_pts, z):
    for i in range(len(stem_pts) - 1):
        if stem_pts[i + 1].z >= z:
            t = (z - stem_pts[i].z) / max(1e-9, stem_pts[i + 1].z - stem_pts[i].z)
            return stem_pts[i].lerp(stem_pts[i + 1], t)
    return stem_pts[-1]


def add_leaf(b, stem_pts, radii, ls, az, wind, idx):
    D = V((math.cos(az), math.sin(az), 0))
    S = V((0, 0, 1)).cross(D).normalized()
    L, W = ls["L"], ls["W"]
    rho0 = STEM_R * 1.05 + 0.0011 + 0.0006 * idx
    axis0 = stem_point_at(stem_pts, ls["z0"])
    # midrib: hugs the stem for the sheath, then bends outward and arches over
    A = axis0 + D * rho0
    sh = ls["sheath"]
    out = ls["out"]
    P0 = A
    P1 = A + V((0, 0, sh + L * 0.25))
    P2 = A + V((0, 0, sh + L * 0.62)) + D * (L * out * 0.55)
    P3 = A + V((0, 0, sh + L * (0.78 - ls["droop"] * 0.5))) + D * (L * out * 1.25)
    mid = core.resample(core.bezier_points(P0, P1, P2, P3, 60), 60)
    tans, _, _ = core.transport_frames(mid)
    total = core.polyline_length(mid)

    def hw_at(s):
        sheath_hw = math.pi * rho0 * 0.86
        if s < 0.38:
            shape = 0.55 + 0.45 * math.sin(0.5 * math.pi * s / 0.38)
        else:
            t = (s - 0.38) / 0.62
            shape = smin(max(0.0, 1 - t ** 1.7) ** 0.75, 2.6 * (1 - t), 0.1)
        blade = 0.5 * W * shape
        return lerp(sheath_hw, blade, smoothstep(0.0, 0.16, s)) if s < 0.16 else blade

    def rho_at(s):
        r_open = W * 0.42
        r = lerp(rho0, r_open, smoothstep(0.03, 0.26, s))
        return lerp(r, W * 0.33, smoothstep(0.75, 1.0, s))  # slightly hooded tip

    def pos(u, v):
        uu = u * 2 - 1
        i = int(round(v * (len(mid) - 1)))
        C = mid[i]
        T = tans[i]
        tw = ls["twist"] * smoothstep(0.2, 1.0, v)
        Sv = (S * math.cos(tw) + D * math.sin(tw))
        Sv = (Sv - T * Sv.dot(T)).normalized()
        N = T.cross(Sv).normalized()  # concave (adaxial) side
        rho = rho_at(v)
        hw = hw_at(v)
        a = uu * hw / rho
        a = max(-math.pi * 0.93, min(math.pi * 0.93, a))
        p = C + N * (rho * (1 - math.cos(a))) + Sv * (rho * math.sin(a))
        # wavy margin
        wav = 0.0028 * abs(uu) ** 3 * math.sin(v * total / 0.045 * 2 * math.pi + idx * 1.7 + uu * 0.8)
        p += N * (wav * smoothstep(0.2, 0.4, v) * (1 - smoothstep(0.85, 1.0, v)))
        return p

    faces, grid = b.surface(pos, 6, 18, "Leaf_Green", smooth=True,
                            uv_fn=lambda u, v: (u, v))
    for f in faces:
        for l in f.loops:
            l[b.col] = (0.0, 0.0, wind(l.vert.co.z), 1.0)
            l[b.uv].uv = (l[b.uv].uv[0] * W * 1.6, l[b.uv].uv[1] * total)
    return faces


def preview_field(objs, args):
    """A small patch of mixed instances, the way the game will show them."""
    import random
    import bpy
    rnd = random.Random(7)
    inst = []
    for gx in range(-4, 5):
        for gy in range(-3, 4):
            src = objs[rnd.randrange(len(objs))]
            o = bpy.data.objects.new("inst", src.data)
            o.location = (gx * 0.13 + rnd.uniform(-0.03, 0.03), gy * 0.12 + rnd.uniform(-0.03, 0.03), 0)
            o.rotation_euler = (0, 0, rnd.uniform(0, 6.283))
            s = rnd.uniform(0.9, 1.08)
            o.scale = (s, s, s)
            bpy.context.scene.collection.objects.link(o)
            inst.append(o)
    preview.setup_scene(args, sun_az=-40.0, sun_el=30.0)
    preview.preview_materials()
    preview.only_visible(inst)
    cam = preview.get_camera()
    preview._fit_camera(cam, inst, 20.0, 18.0, 50.0, margin=0.95)
    preview.render(os.path.join(args.out, "previews", "tulip_field.png"))
    for o in inst:
        bpy.data.objects.remove(o)


def main():
    args = core.parse_args()
    core.reset_scene()
    built = []
    for name, cfg in VARIANTS.items():
        if not core.wanted(args, name):
            continue
        obj = build(name, cfg)
        core.ship(obj, args, "flora", 0.05, 0.4,
                  "Instanced field flower. Petals/leaves single-sided: Two Sided materials. "
                  "COLOR_0: R petal base->tip, G inner tepal flag, B wind weight (0 ground, 1 top). "
                  "Petal color is set per instance in Unreal.")
        built.append(obj)
    if not args.no_preview:
        for obj in built:
            top = max(v.co.z for v in obj.data.vertices)
            fl = [v.co for v in obj.data.vertices if v.co.z > top - 0.07]
            ctr = sum(fl, V((0, 0, 0))) / len(fl)
            preview.standard([obj], args, obj.name, az=30.0, el=10.0, lens=70.0, far_frac=0.18,
                             extra_views=[dict(suffix="flower", az=50.0, el=28.0, lens=100.0,
                                               target=ctr, dist=0.36)])
        if len(built) == len(VARIANTS):
            preview_field(built, args)
    print("built", [o.name for o in built])


if __name__ == "__main__":
    main()
