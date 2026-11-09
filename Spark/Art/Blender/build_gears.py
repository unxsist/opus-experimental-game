"""SPARK giant gears. Axis along Y, pivot at the center, so they spin facing the camera.

  gear_large   6.0 m tip diameter, 38 teeth, 0.6 m thick, six spokes
  gear_medium  3.0 m, 18 teeth, 0.42 m thick, five spokes
  gear_small   1.5 m, 16 teeth, 0.28 m thick, solid web with lightening holes

Large and medium share module 0.15 m, so they mesh: put their centers 2.85 + 1.35 = 4.2 m apart
and turn one by half a tooth pitch (180 / teeth degrees); angular speeds go as 1 / teeth, in
opposite directions. The small gear has a finer module (16 teeth) and meshes with other small
gears (pitch radius 0.667). Every gear has a tooth centered on +X.
"""
import math
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import bpy  # noqa: E402
from mathutils import Matrix, Vector  # noqa: E402

from kit import core, hard, preview  # noqa: E402
from kit.core import V, lerp  # noqa: E402

DARK, RUST, GREEN, BARE, BRASS = "Hull_Dark", "Hull_Rust", "Hull_Green", "Metal_Bare", "Metal_Brass"
XZ = Matrix(((1, 0, 0, 0), (0, 0, -1, 0), (0, 1, 0, 0), (0, 0, 0, 1)))   # local (x, y, z) -> world (x, -z, y)
FRONT = V((0, 1, 0))


def tooth_outline(N, module):
    rp = N * module / 2
    rt = rp + module
    rr = rp - 1.25 * module
    half_p = module * math.pi / 4          # half tooth thickness on the pitch circle
    tan_pa = math.tan(math.radians(15))
    k_ = module / 0.15
    pts = []
    for k in range(N):
        c = 2 * math.pi * k / N
        prof = []
        for r, extra in ((rr, 0.020 * k_), (rr + 0.05 * k_, 0.0), (rp, 0.0), (rt - 0.022 * k_, 0.0), (rt, -0.016 * k_)):
            half = half_p + (rp - r) * tan_pa + extra
            ang = min(half / r, 0.47 * 2 * math.pi / N)
            prof.append((r, ang))
        for r, a in prof:
            pts.append((r * math.cos(c - a), r * math.sin(c - a)))
        for r, a in reversed(prof):
            pts.append((r * math.cos(c + a), r * math.sin(c + a)))
    return pts, rp, rt, rr


def window(a0, a1, ri, ro, hw, n=10, rc=0.09):
    """Spoke window between spoke centerlines at a0 and a1 (spoke half width hw)."""
    pts = []
    i0, i1 = a0 + math.asin(hw / ri), a1 - math.asin(hw / ri)
    o0, o1 = a0 + math.asin(hw / ro), a1 - math.asin(hw / ro)
    inner = [(ri * math.cos(lerp(i0, i1, k / (n // 2))), ri * math.sin(lerp(i0, i1, k / (n // 2)))) for k in range(n // 2 + 1)]
    outer = [(ro * math.cos(lerp(o1, o0, k / n)), ro * math.sin(lerp(o1, o0, k / n))) for k in range(n + 1)]
    poly = inner + outer
    radii = [rc] + [0.0] * (len(inner) - 2) + [rc, rc] + [0.0] * (len(outer) - 2) + [rc]
    out = []
    for i, p in enumerate(poly):
        if radii[i] > 0:
            p0, p1, p2 = Vector(poly[i - 1]), Vector(p), Vector(poly[(i + 1) % len(poly)])
            a = p1 + (p0 - p1).normalized() * min(radii[i], (p0 - p1).length * 0.45)
            c = p1 + (p2 - p1).normalized() * min(radii[i], (p2 - p1).length * 0.45)
            for k in range(5):
                t = k / 4
                q = a * (1 - t) ** 2 + p1 * (2 * t * (1 - t)) + c * t * t
                out.append((q.x, q.y))
        else:
            out.append(p)
    return out


def hub(b, r, face, k, mat=BARE, bolts=8, cap_mat=BRASS):
    """Hub boss on both sides: bolted flange, stepped collar and the axle end with a key.
    face: distance of the flange face from the mid plane; k: size factor."""
    axle = r * 0.34
    for s in (1, -1):
        ax = FRONT * s
        h = face
        hard.lathe(b, [(0, 0), (r, 0), (r, h - 0.025 * k), (r - 0.025 * k, h), (r * 0.72, h), (r * 0.68, h + 0.025 * k),
                       (r * 0.68, h + 0.05 * k), (r * 0.64, h + 0.07 * k), (axle + 0.03 * k, h + 0.07 * k)],
                   (0, 0, 0), ax, mat, 40, (1, 0, 0))
        hard.lathe(b, [(axle + 0.03 * k, h + 0.07 * k), (axle, h + 0.08 * k), (axle, h + 0.105 * k),
                       (axle - 0.03 * k, h + 0.125 * k), (0, h + 0.13 * k)], (0, 0, 0), ax, cap_mat if s > 0 else mat, 28,
                   (1, 0, 0))
        if s > 0:
            hard.bolt_circle(b, V((0, h, 0)), ax, r * 0.86, bolts, r * 0.06, mat, ref=(1, 0, 0))
            hard.cbox(b, (-axle * 0.17, h + 0.11 * k, axle * 0.45), (axle * 0.17, h + 0.14 * k, axle * 1.03), mat, 0.005 * k)


def build_gear(name, N, module, T, spokes, body, hub_r, rim_w, web_t, hw, hole_style):
    b = core.Builder(name)
    outline, rp, rt, rr = tooth_outline(N, module)
    k = rt / 3.0
    r_in = rr - rim_w
    m_rim = Matrix.Translation((0, T / 2, 0)) @ XZ
    hard.plate(b, outline, T, body, m=m_rim, holes=[hard.circle(r_in, 96)], ch=0.022 * max(k, 0.5), mat_side=BARE)
    # web
    m_web = Matrix.Translation((0, web_t / 2, 0)) @ XZ
    holes = []
    if hole_style == "spokes":
        for i in range(spokes):
            a0 = 2 * math.pi * (i + 0.5) / spokes
            a1 = a0 + 2 * math.pi / spokes
            holes.append(window(a0, a1, hub_r + 0.22 * k, r_in - 0.14 * k, hw, n=14, rc=0.14 * k))
    else:
        rc = (hub_r + r_in) / 2
        for i in range(spokes):
            a = 2 * math.pi * (i + 0.5) / spokes
            holes.append(hard.circle((r_in - hub_r) * 0.30, 24, rc * math.cos(a), rc * math.sin(a)))
    hard.plate(b, hard.circle(r_in + 0.03, 96), web_t, body, m=m_web, holes=holes, ch=0.014 * max(k, 0.5))
    # rim: inner bead both sides, a bolt circle on the camera side
    for s in (1, -1):
        hard.ring(b, V((0, s * (T / 2 - 0.004), 0)), FRONT * s, r_in + 0.004, r_in + rim_w * 0.36, 0.035 * max(k, 0.5), body,
                  seg=96, ch=0.012 * max(k, 0.5), ref=(1, 0, 0))
    nb = N
    hard.bolt_circle(b, V((0, T / 2, 0)), FRONT, r_in + rim_w * 0.70, nb, max(0.014, rim_w * 0.075), BARE,
                     phase=math.pi / nb, ref=(1, 0, 0))
    if hole_style == "spokes":
        for i in range(spokes):
            a = 2 * math.pi * (i + 0.5) / spokes
            rot = Matrix.Rotation(-a, 4, "Y")       # local +x runs out along the spoke
            # raised rib down the spoke on both faces (I-section)
            rw = hw * 0.36
            hard.cbox(b, (hub_r - 0.05, web_t / 2 - 0.006, -rw), (r_in + 0.02, T * 0.42, rw), body, 0.02 * k, m=rot)
            hard.cbox(b, (hub_r - 0.05, -T * 0.42, -rw), (r_in + 0.02, -(web_t / 2 - 0.006), rw), body, 0.02 * k, m=rot)
            # bolted foot where the spoke meets the rim
            hard.cbox(b, (r_in - 0.36 * k, web_t / 2 - 0.015, -hw * 1.25), (r_in + 0.01, web_t / 2 + 0.05 * k, hw * 1.25),
                      body, 0.016 * k, m=rot)
            for dz in (-0.78, 0.78):
                for dx in (0.10, 0.26):
                    hard.bolt(b, rot @ V((r_in - dx * k, web_t / 2 + 0.05 * k, dz * hw)), FRONT, 0.03 * k, BARE)
            # rim segment joint between the spokes: a clamped, bolted splice on the inner rim
            a2 = a + math.pi / spokes
            rot2 = Matrix.Rotation(-a2, 4, "Y")
            hard.cbox(b, (r_in - 0.11 * k, -T * 0.40, -0.26 * k), (r_in + 0.03, T * 0.40, 0.26 * k), body, 0.02 * k, m=rot2)
            hard.cbox(b, (r_in - 0.125 * k, -T * 0.43, -0.012 * k), (r_in + 0.018, T * 0.43, 0.012 * k), BARE, 0.004 * k, m=rot2)
            for dz in (-0.15, 0.15):
                hard.bolt(b, rot2 @ V((r_in - 0.045 * k, T * 0.40, dz * k)), FRONT, 0.03 * k, BARE)
    hub(b, hub_r, max(T / 2 - 0.035 * k, web_t / 2 + 0.03 * k), k, BARE, bolts=8 if N > 16 else 6)
    return core.finalize(b, sharp_angle=50.0), rp


GEARS = {
    #               N   module  T     spokes body hub_r rim_w web_t hw    style
    "gear_large": (38, 0.15, 0.60, 6, DARK, 0.80, 0.42, 0.26, 0.24, "spokes"),
    "gear_medium": (18, 0.15, 0.42, 5, RUST, 0.42, 0.22, 0.20, 0.135, "spokes"),
    "gear_small": (16, 1.5 / 18, 0.28, 5, BRASS, 0.21, 0.11, 0.15, 0.0, "holes"),
}


def main():
    args = core.parse_args()
    core.reset_scene()
    built = {}
    for name, (N, module, T, spokes, body, hub_r, rim_w, web_t, hw, style) in GEARS.items():
        o, rp = build_gear(name, N, module, T, spokes, body, hub_r, rim_w, web_t, hw, style)
        built[name] = (o, rp, N)
        if core.wanted(args, name):
            core.ship(o, args, "gear", "center of the gear on its axle; axis along Y",
                      "%d teeth, module %.4f m, tip diameter %.2f m, rim %.2f m thick (the axle cap stands a "
                      "little proud). Tooth flanks are Metal_Bare. Spin about Y; a tooth is centered on +X."
                      % (N, module, N * module + 2 * module, T),
                      teeth=N, module_m=round(module, 5), pitch_radius_m=round(rp, 4), spin_axis=[0, 1, 0],
                      meshing="gears with the same module mesh (large + medium): center distance = sum of pitch "
                              "radii; turn one by 180/teeth degrees; speed ratio = inverse tooth ratio, opposite "
                              "direction. gear_small has its own finer module and meshes only with itself.")
            preview.shots(o, args, name, color="amber" if name != "gear_medium" else "cyan", lit_az=70, lit_el=6,
                          day_az=62, day_el=12, lens=60, light_pos=(0.2, 0.5, 0.8), light_power=0.5, ground=False)
    if not args.only or "gear_train" in args.only:
        lg, md, sm = built["gear_large"], built["gear_medium"], built["gear_small"]
        md[0].location = (lg[1] + md[1], 0, 0)
        md[0].rotation_euler = (0, math.pi / md[2], 0)
        sm2 = bpy.data.objects.new("gear_small_i", sm[0].data)
        bpy.context.scene.collection.objects.link(sm2)
        sm[0].location = (-2.2, 0.5, 3.4)
        sm2.location = (-2.2 + 2 * sm[1], 0.5, 3.4)
        sm2.rotation_euler = (0, math.pi / sm[2], 0)
        preview.shots([lg[0], md[0], sm[0], sm2], args, "gear_train", color="amber", lit_az=84, lit_el=4, day_az=70,
                      day_el=10, lens=60, light_pos=(0.55, 0.25, 0.75), light_power=0.25, ground=False)


if __name__ == "__main__":
    main()
