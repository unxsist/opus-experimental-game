"""Farm props: fence_farmgate, fence_post_wire, haybale_wrapped, haybale_open, shed_garden.

Fences run along X. fence_post_wire is a 3 m tileable segment that owns the post at its -X end.
"""
import math
import os
import random
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from mathutils import Matrix, Vector, noise  # noqa: E402

from kit import arch, core, preview  # noqa: E402
from kit.core import V, clamp, lerp, smoothstep  # noqa: E402

SQ = [(1, 1), (-1, 1), (-1, -1), (1, -1)]


def plank(b, p0, p1, w, h, mat, up=(0, 0, 1)):
    """Rectangular timber from p0 to p1; w across (binormal), h along `up` (normal)."""
    b.tube([V(p0), V(p1)], 1.0, mat, sides=4, profile=SQ, up=V(up), scale_xy=[(h / 2, w / 2)] * 2)


def post(b, x, y, h, w, mat, top="flat", below=0.0):
    b.box(V((x - w / 2, y - w / 2, -below)), V((x + w / 2, y + w / 2, h)), mat)
    if top == "cap":
        b.box(V((x - w / 2 - 0.02, y - w / 2 - 0.02, h)), V((x + w / 2 + 0.02, y + w / 2 + 0.02, h + 0.03)), mat)
    elif top == "pyramid":
        vs = b.verts([V((x - w / 2, y - w / 2, h)), V((x + w / 2, y - w / 2, h)), V((x + w / 2, y + w / 2, h)),
                      V((x - w / 2, y + w / 2, h)), V((x, y, h + w * 0.45))])
        fs = [b.face([vs[0], vs[1], vs[4]], mat), b.face([vs[1], vs[2], vs[4]], mat),
              b.face([vs[2], vs[3], vs[4]], mat), b.face([vs[3], vs[0], vs[4]], mat)]
        for f in fs:
            f.normal_update()
        b.sharpen(fs)
        b.uv_world(fs)


# ----------------------------------------------------------------------------------------------
def build_gate(name):
    b = core.Builder(name)
    white = "Wood_Painted_White"
    L = 3.6           # opening between posts
    H = 1.25
    pw = 0.2
    x_h = -L / 2      # hinge side post center at -L/2 - pw/2
    post(b, -L / 2 - pw / 2 - 0.02, 0, H + 0.4, pw, "Wood_Weathered", top="pyramid")
    post(b, L / 2 + pw / 2 + 0.02, 0, H + 0.3, 0.16, "Wood_Weathered", top="pyramid")
    g0, g1 = -L / 2 + 0.03, L / 2 - 0.03
    z0 = 0.12
    # stiles
    b.box(V((g0, -0.04, z0)), V((g0 + 0.12, 0.04, H + 0.22)), white)    # heel (hinge) stile
    b.box(V((g1 - 0.09, -0.035, z0 + 0.03)), V((g1, 0.035, H - 0.03)), white)  # head stile
    b.box(V((-0.04, -0.03, z0 + 0.03)), V((0.04, 0.03, H - 0.05)), white)  # mid stile
    # five rails (top rail heavier)
    rails = [z0 + 0.06, 0.38, 0.6, 0.84]
    for i, z in enumerate(rails):
        b.box(V((g0 + 0.115, -0.021, z - 0.0375)), V((g1 - 0.085, 0.021, z + 0.0375)), white)
    # top rail: the Dutch "swan neck" sweeping down from the tall heel stile to the latch
    top = []
    for i in range(13):
        t = i / 12
        x = lerp(g0 + 0.06, g1 - 0.02, t)
        z = H - 0.07 + 0.25 * (1 - t) ** 2.2
        top.append(V((x, 0.0, z)))
    b.tube(top, 1.0, white, sides=4, profile=SQ, up=V((0, 0, 1)), scale_xy=[(0.06, 0.034)] * 13)
    # diagonal brace from bottom of the hinge side up to the top of the head side, on the front face
    for (xa, xb) in ((g0 + 0.12, -0.04), (0.04, g1 - 0.09)):
        p0 = V((xa + 0.03, 0.045, z0 + 0.08))
        p1 = V((xb - 0.03, 0.045, H - 0.16))
        plank(b, p0, p1, 0.07, 0.03, white, up=(0, 1, 0))
    # hinges (strap + pin) and latch
    for z, ln in ((rails[0], 0.5), (H + 0.12, 0.28)):
        b.box(V((g0 - 0.05, -0.05, z - 0.025)), V((g0 + ln, 0.05, z + 0.025)), "Metal_Painted_Black")
        b.tube([V((g0 - 0.06, 0.0, z - 0.06)), V((g0 - 0.06, 0.0, z + 0.06))], 0.015, "Metal_Galvanized", sides=8)
    b.box(V((g1 - 0.2, 0.035, H - 0.33)), V((g1 + 0.12, 0.05, H - 0.29)), "Metal_Galvanized")
    b.box(V((g1 + 0.06, -0.02, H - 0.36)), V((g1 + 0.13, 0.06, H - 0.26)), "Metal_Galvanized")
    return core.finalize(b, sharp_angle=40.0)


def build_wire_fence(name):
    b = core.Builder(name)
    L = 3.0
    x0 = -L / 2
    # round, pointed oak/acacia post (peeled), slight lean and ragged top
    pts = [V((x0, 0, -0.05)), V((x0 + 0.01, 0.005, 1.15))]
    b.tube(pts, [0.058, 0.052], "Wood_Weathered", sides=10, caps=False)
    top = b.lathe([(0.052, 0.0), (0.05, 0.02), (0.02, 0.045), (0.0, 0.05)], "Wood_Weathered", segments=10,
                  m=Matrix.Translation(pts[-1]))
    b.uv_world(top)
    # four strands of galvanized wire with a slight sag, stapled to the post
    for z in (0.32, 0.55, 0.78, 1.02):
        wp = []
        for i in range(9):
            t = i / 8
            sag = 0.025 * math.sin(math.pi * t)
            wp.append(V((x0 + 0.055 + (L - 0.055) * t, 0.06 * (1 - t) + 0.06 * t, z - sag)))
        wp[-1] = V((x0 + L + 0.055, 0.06, z))
        b.tube(wp, 0.0021, "Metal_Galvanized", sides=4, caps=False)
        b.box(V((x0 + 0.045, 0.045, z - 0.012)), V((x0 + 0.065, 0.065, z + 0.012)), "Metal_Galvanized")
    obj = core.finalize(b, sharp_angle=40.0, recenter=False)
    return obj


# ----------------------------------------------------------------------------------------------
def bale_profile(R=0.6, W=1.2, rc=0.2, n=7, rings=6):
    """Half profile (r, y) of a round bale: flat ends (with rings for detail), rounded shoulders."""
    prof = [(0.0, -W / 2)]
    for k in range(1, rings + 1):
        prof.append(((R - rc) * k / (rings + 1), -W / 2))
    for i in range(n + 1):
        a = -math.pi / 2 + (math.pi / 2) * i / n
        prof.append((R - rc + rc * math.cos(a), -W / 2 + rc + rc * math.sin(a)))
    for k in range(1, 9):
        prof.append((R, -W / 2 + rc + (W - 2 * rc) * k / 9))
    for i in range(n + 1):
        a = (math.pi / 2) * i / n
        prof.append((R - rc + rc * math.cos(a), W / 2 - rc + rc * math.sin(a)))
    for k in range(rings, 0, -1):
        prof.append(((R - rc) * k / (rings + 1), W / 2))
    prof.append((0.0, W / 2))
    return prof


def build_bale(name, wrapped, seed=5):
    rnd = random.Random(seed)
    b = core.Builder(name, with_color=True)
    R, W = 0.6, 1.2
    mat = "Plastic_Wrap_White" if wrapped else "Hay"
    prof = bale_profile(R, W, 0.15 if wrapped else 0.2)
    m = Matrix.Translation(V((0, 0, R))) @ core.rot_x(-math.pi / 2)
    faces = b.lathe([(r, y) for r, y in prof], mat, segments=72, m=m)
    vs = {v for f in faces for v in f.verts}
    for v in vs:
        p = v.co.copy()
        rel = V((p.x, 0, p.z - R))
        r = rel.length
        ang = math.atan2(rel.z, rel.x)
        end = abs(p.y) > W / 2 - 0.004 and r < R - 0.16
        if wrapped:
            if end:
                # film folds radiating to the center of the end face, slightly domed
                fold = 0.016 * abs(math.sin(ang * 6 + r * 9)) ** 4 * (r / R)
                dome = 0.018 * (1 - (r / (R - 0.16)) ** 2)
                p.y += math.copysign(fold + dome, p.y)
            else:
                # overlapping helical film bands: sawtooth steps plus tension wrinkles at the edges
                t = (ang / (2 * math.pi) * 4 + p.y / 0.3) % 1.0
                band = 0.014 * t
                wr = 0.005 * math.sin(ang * 46 + p.y * 14) * smoothstep(0.55, 1.0, t)
                n_ = 0.006 * noise.noise(V((p.x * 4, p.y * 4, p.z * 4)))
                bulge = 0.025 * (1 - (2 * p.y / W) ** 2)
                if r > 1e-4:
                    p += rel.normalized() * (band + wr + n_ + bulge * smoothstep(R - 0.2, R, r))
        else:
            if end:
                # rolled hay spiral on the end faces
                d = 0.014 * math.sin(r * 2 * math.pi / 0.045 - ang) + 0.01 * noise.noise(V((p.x * 12, p.y, p.z * 12)))
                p.y += math.copysign(d, p.y)
            else:
                d = 0.022 * noise.noise(V((p.x * 8 + seed, p.y * 8, p.z * 8))) + \
                    0.012 * noise.noise(V((p.x * 25, p.y * 25, p.z * 25)))
                if r > 1e-4:
                    p += rel.normalized() * d
        # settle under its own weight: oval section, flattened contact patch
        p.x *= 1.0 + 0.045 * (1 - (p.z / (2 * R)))
        p.z = p.z * 0.955
        if p.z < 0.07:
            p.z = 0.07 * (p.z / 0.07) ** 2 if p.z > 0 else 0.0
        v.co = p
    for f in faces:
        f.normal_update()
    sides = [f for f in faces if abs(f.normal.y) <= 0.7]
    ends = [f for f in faces if abs(f.normal.y) > 0.7]
    b.uv_cylinder(sides, (0, 0, R), (0, 1, 0), (1, 0, 0), R)
    b.uv_planar(ends, (0, 0, 0), (1, 0, 0), (0, 0, 1))
    b.set_color(faces, lambda l: (0.0, 0.0, 0.0, 1.0))
    if not wrapped:
        # net wrap strands around the circumference and loose straw tufts lying on the surface
        for i in range(6):
            y = -W / 2 + 0.2 + (W - 0.4) * i / 5
            ring = []
            for k in range(73):
                a = 2 * math.pi * k / 72
                pp = V((math.cos(a) * R, y, R + math.sin(a) * R))
                rr = R + 0.006 + 0.022 * noise.noise(V((pp.x * 8 + seed, pp.y * 8, pp.z * 8))) + \
                    0.012 * noise.noise(V((pp.x * 25, pp.y * 25, pp.z * 25)))
                x = math.cos(a) * rr * (1.0 + 0.045 * (1 - (R + math.sin(a) * rr) / (2 * R)))
                z = (R + math.sin(a) * rr) * 0.955
                ring.append(V((x, y, max(z, 0.075))))
            b.tube(ring, 0.003, "Plastic_Wrap_White", sides=3, caps=False)
        for i in range(160):
            a = rnd.uniform(0, 2 * math.pi)
            y = rnd.uniform(-W / 2 + 0.03, W / 2 - 0.03)
            rr = R + 0.012
            base = V((math.cos(a) * rr * 1.03, y, (R + math.sin(a) * rr) * 0.955))
            if base.z < 0.12:
                continue
            out = V((math.cos(a), 0, math.sin(a)))
            tang = V((-math.sin(a), 0, math.cos(a)))
            d = (tang * rnd.choice((-1, 1)) + out * rnd.uniform(0.1, 0.6) +
                 V((0, rnd.uniform(-0.7, 0.7), 0))).normalized()
            ln = rnd.uniform(0.06, 0.14)
            side = d.cross(out).normalized() * 0.004
            q = b.verts([base - side, base + side, base + d * ln + side * 0.4, base + d * ln - side * 0.4])
            f = b.face(q, "Hay", True)
            f.normal_update()
            b.uv_world([f])
    return core.finalize(b, sharp_angle=70.0)


# ----------------------------------------------------------------------------------------------
def build_shed(name):
    """Black weatherboarded garden shed (zwart gepotdekseld schuurtje) with a felt gable roof."""
    b = core.Builder(name)
    Wx, Wy = 2.4, 1.9          # footprint (door wall faces +X, ridge along X? no: ridge along Y)
    Hw = 2.0
    pitch = math.radians(24)
    board = "Wood_Painted_Black"
    trim = "Wood_Painted_White"
    felt = "Rubber_Black"
    bh = 0.15                  # board height
    ov = 0.025                 # overlap
    # walls with openings (u along wall, v up), boards tilted out at the bottom edge
    walls = [
        (arch.Facade((Wx / 2, 0, 0), (0, 1, 0)), Wy, [(-0.55, 0.35, 0.1, 1.9)]),              # door wall +X
        (arch.Facade((-Wx / 2, 0, 0), (0, -1, 0)), Wy, []),
        (arch.Facade((0, Wy / 2, 0), (-1, 0, 0)), Wx, [(-0.35, 0.35, 1.0, 1.6)]),              # window +Y
        (arch.Facade((0, -Wy / 2, 0), (1, 0, 0)), Wx, []),
    ]
    for fac, wl, openings in walls:
        # inner sheathing plane (hides the interior) as a slab with holes
        holes = [[(o[0], o[2]), (o[1], o[2]), (o[1], o[3]), (o[0], o[3])] for o in openings]
        fac.wall(b, [(-wl / 2, 0.08), (wl / 2, 0.08), (wl / 2, Hw), (-wl / 2, Hw)], holes, 0.03, board,
                 w_front=-0.03, mat_back="Wood_Raw")
        n = int((Hw - 0.08) / (bh - ov)) + 1
        for i in range(n):
            v0 = 0.08 + i * (bh - ov)
            v1 = min(Hw, v0 + bh)
            if v1 - v0 < 0.03:
                continue
            ext = 0.02 + 0.003 * (i % 2)
            segs = [(-wl / 2 - ext, wl / 2 + ext)]
            for o in openings:
                if v1 > o[2] and v0 < o[3]:
                    new = []
                    for (a, c) in segs:
                        if o[0] > a:
                            new.append((a, min(c, o[0] - 0.005)))
                        if o[1] < c:
                            new.append((max(a, o[1] + 0.005), c))
                    segs = [(a, c) for (a, c) in new if c - a > 0.02]
            for (a, c) in segs:
                # board: thicker at the bottom edge (lap), as a wedge box
                corners = []
                for (u, v, w) in ((a, v0, 0.028), (c, v0, 0.028), (c, v1, 0.006), (a, v1, 0.006)):
                    corners.append((u, v, w))
                vs_f = [fac.p(u, v, w) for (u, v, w) in corners]
                vs_b = [fac.p(u, v, -0.004 - 0.003 * (i % 2)) for (u, v, w) in corners]
                vv = b.verts(vs_f + vs_b)
                idx = [(0, 1, 2, 3), (5, 4, 7, 6), (4, 5, 1, 0), (3, 2, 6, 7), (4, 0, 3, 7), (1, 5, 6, 2)]
                fs = [b.face([vv[k] for k in q], board) for q in idx]
                for f in fs:
                    f.normal_update()
                b.sharpen(fs)
                b.uv_world(fs)
    # white corner boards
    for sx in (-1, 1):
        for sy in (-1, 1):
            x, y = sx * (Wx / 2 + 0.035), sy * (Wy / 2 + 0.035)
            b.box(V((x - 0.045, y - 0.045, 0.06)), V((x + 0.045, y + 0.045, Hw + 0.03)), trim)
    # door: ledged and braced, white frame
    door_fac = walls[0][0]
    o = walls[0][2][0]
    door_fac.uframe(b, o[0], o[1], o[2], o[3], 0.0001, 0.06, 0.04, 0.08, trim)
    ln = 0.11
    nb = int((o[1] - o[0]) / ln)
    for i in range(nb):
        a = o[0] + 0.005 + i * (o[1] - o[0] - 0.01) / nb
        c = a + (o[1] - o[0] - 0.01) / nb - 0.006
        door_fac.box(b, a, c, o[2] + 0.01, o[3] - 0.01, -0.03, 0.0, "Wood_Painted_Green")
    for v in (o[2] + 0.2, (o[2] + o[3]) / 2, o[3] - 0.2):
        door_fac.box(b, o[0] + 0.04, o[1] - 0.04, v - 0.06, v + 0.06, 0.0, 0.025, "Wood_Painted_Green")
    door_fac.box(b, o[1] - 0.12, o[1] - 0.08, 1.0, 1.08, 0.025, 0.06, "Metal_Galvanized")
    # window: white frame, four panes
    wf = walls[2][0]
    o = walls[2][2][0]
    wf.ring(b, (o[0] - 0.06, o[1] + 0.06, o[2] - 0.06, o[3] + 0.06), (o[0] + 0.01, o[1] - 0.01, o[2] + 0.01, o[3] - 0.01),
            0.04, 0.09, trim)
    wf.box(b, -0.015, 0.015, o[2], o[3], -0.03, 0.02, trim)
    wf.box(b, o[0], o[1], (o[2] + o[3]) / 2 - 0.015, (o[2] + o[3]) / 2 + 0.015, -0.028, 0.018, trim)
    wf.quad(b, o[0], o[1], o[2], o[3], -0.012, "Window_Glass")
    wf.box(b, o[0] - 0.08, o[1] + 0.08, o[2] - 0.1, o[2] - 0.05, -0.02, 0.07, trim)
    # floor and gable triangles (ridge along X: gables on the +-X walls)
    b.box(V((-Wx / 2, -Wy / 2, 0.0)), V((Wx / 2, Wy / 2, 0.08)), "Wood_Weathered")
    rise = (Wy / 2) * math.tan(pitch)
    for sx in (1, -1):
        fac = arch.Facade((sx * Wx / 2, 0, 0), (0, sx, 0))
        tri = [(-Wy / 2 - 0.0, Hw), (Wy / 2 + 0.0, Hw), (0.0, Hw + rise)]
        b.slab(tri, [], fac.p(0, 0, 0.02), fac.U, fac.Vv, 0.05, board)
    # felt roof with white fascia boards
    over = 0.18
    tz = 0.06
    ridge = Hw + rise + 0.05
    sec = [(Wy / 2 + over, Hw - over * math.tan(pitch) + 0.05), (0.0, ridge),
           (-(Wy / 2 + over), Hw - over * math.tan(pitch) + 0.05)]
    sec += [(sec[2][0], sec[2][1] - tz / math.cos(pitch)), (0.0, ridge - tz / math.cos(pitch)),
            (sec[0][0], sec[0][1] - tz / math.cos(pitch))]
    area = sum(sec[i][0] * sec[(i + 1) % 6][1] - sec[(i + 1) % 6][0] * sec[i][1] for i in range(6))
    if area < 0:
        sec.reverse()
    mroof = core.frame_matrix((0, 1, 0), (0, 0, 1), (1, 0, 0))
    b.prism(sec, -Wx / 2 - over, Wx / 2 + over, felt, m=mroof)
    for sx in (1, -1):
        x = sx * (Wx / 2 + over + 0.012)
        for sy in (1, -1):
            a = V((x, sy * (Wy / 2 + over + 0.01), Hw - over * math.tan(pitch) + 0.05 - 0.09))
            c = V((x, 0.0, ridge - 0.05))
            plank(b, a, c, 0.025, 0.16, trim, up=(0, 0, 1))
    for sy in (1, -1):
        y = sy * (Wy / 2 + over + 0.012)
        z = Hw - over * math.tan(pitch) + 0.05 - 0.06
        b.box(V((-Wx / 2 - over - 0.02, y - 0.012, z - 0.06)), V((Wx / 2 + over + 0.02, y + 0.012, z + 0.06)), trim)
    return core.finalize(b, sharp_angle=40.0)


def main():
    args = core.parse_args()
    core.reset_scene()
    specs = [
        ("fence_farmgate", build_gate, "prop", 70.0, 300.0,
         "White five-bar farm gate (3.6 m opening) closed between two posts, runs along X."),
        ("fence_post_wire", build_wire_fence, "prop", 9.0, 100.0,
         "3 m wire fence segment along X; owns the post at its -X end (x=-1.5), tile every 3 m."),
        ("haybale_wrapped", lambda n: build_bale(n, True), "prop", 700.0, 0.0,
         "1.2 m round silage bale in white stretch film, axis along Y."),
        ("haybale_open", lambda n: build_bale(n, False), "prop", 280.0, 0.0,
         "1.2 m round hay bale with net wrap and loose straw, axis along Y."),
        ("shed_garden", build_shed, "building", 650.0, 400.0,
         "Black weatherboarded garden shed, door +X, felt roof (Rubber_Black stands in for roofing felt)."),
    ]
    objs = []
    for name, fn, cat, mass, anchor, notes in specs:
        if not core.wanted(args, name):
            continue
        obj = fn(name)
        core.ship(obj, args, cat, mass, anchor, notes)
        objs.append(obj)
    if not args.no_preview:
        for obj in objs:
            preview.standard([obj], args, obj.name, az=35.0, el=12.0, lens=50.0)


if __name__ == "__main__":
    main()
