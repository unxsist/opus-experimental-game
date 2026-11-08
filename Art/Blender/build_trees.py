"""Polder trees: willow_pollard (knotwilg) and poplar (Lombardy poplar, Populus nigra 'Italica').

Leaves are real geometry (small single-sided blades, Two Sided material in Unreal), so the trees
need no alpha textures and read correctly in silhouette.

Vertex color (COLOR_0): R random per-leaf tint, G 1 on leaves (flutter mask), B wind/bend weight
(0 at the ground, 1 at the top).
"""
import math
import os
import random
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from mathutils import Matrix, Vector, noise  # noqa: E402

from kit import core, preview  # noqa: E402
from kit.core import V, clamp, lerp, smoothstep  # noqa: E402


def gnarly_trunk(b, path, radius_fn, mat, nu=28, nv=40, amp_fn=None, seed=0.0, top_close=True):
    """Closed trunk surface along `path` with noisy radius. radius_fn(v) -> r, amp_fn(v) -> rel amp."""
    pts = core.resample(path, nv + 1)
    tans, norms, bins = core.transport_frames(pts, up=V((1, 0, 0)))
    total = core.polyline_length(pts)

    def fn(u, v):
        i = int(round(v * nv))
        th = 2 * math.pi * u
        c, s = math.cos(th), math.sin(th)
        d = norms[i] * c + bins[i] * s
        r = radius_fn(v)
        p0 = pts[i]
        if amp_fn:
            a = amp_fn(v)
            q = p0 + d * 1.3
            n1 = noise.noise(V((c * 2.2 + seed, s * 2.2, p0.z * 0.7)))           # vertical flutes
            n2 = noise.noise(V((q.x * 2.6 + seed, q.y * 2.6, q.z * 2.6)))       # knobs
            n3 = noise.noise(V((q.x * 7.0, q.y * 7.0 + seed, q.z * 7.0)))       # small bumps
            r *= 1.0 + a * (0.55 * n1 + 0.75 * n2) + 0.05 * n3
        return p0 + d * max(r, 0.0)

    faces, grid = b.surface(fn, nu, nv, mat, closed_u=True, smooth=True,
                            uv_fn=lambda u, v: (u * 2 * math.pi * 0.3, v * total))
    return faces


def blade(b, base, direction, normal, length, width, mat, tint, wind, fold=0.0, w_at=0.35):
    """Leaf blade: diamond with a slight midrib fold (4 tris)."""
    d = direction.normalized()
    n = (normal - d * normal.dot(d)).normalized()
    side = d.cross(n)
    tip = base + d * length
    mid = base + d * (length * w_at) + n * (fold * width)
    l = base + d * (length * w_at) + side * width
    r = base + d * (length * w_at) - side * width
    vs = b.verts([base, r, tip, l, mid])
    fs = [b.face([vs[0], vs[1], vs[4]], mat, True), b.face([vs[1], vs[2], vs[4]], mat, True),
          b.face([vs[2], vs[3], vs[4]], mat, True), b.face([vs[3], vs[0], vs[4]], mat, True)]
    uvs = {0: (0.5, 0.0), 1: (1.0, w_at), 2: (0.5, 1.0), 3: (0.0, w_at), 4: (0.5, w_at)}
    for f in fs:
        f.normal_update()
        for lp in f.loops:
            lp[b.uv].uv = uvs[vs.index(lp.vert)]
            lp[b.col] = (tint, 1.0, wind, 1.0)
    return fs


def blade2(b, base, direction, normal, length, width, mat, tint, wind):
    """Cheap leaf: flat diamond (2 tris) for dense crowns."""
    d = direction.normalized()
    n = (normal - d * normal.dot(d)).normalized()
    side = d.cross(n)
    vs = b.verts([base, base + d * (length * 0.38) - side * width, base + d * length,
                  base + d * (length * 0.38) + side * width])
    fs = [b.face([vs[0], vs[1], vs[2]], mat, True), b.face([vs[0], vs[2], vs[3]], mat, True)]
    uvs = [(0.5, 0.0), (1.0, 0.38), (0.5, 1.0), (0.0, 0.38)]
    for f in fs:
        f.normal_update()
        for lp in f.loops:
            lp[b.uv].uv = uvs[vs.index(lp.vert)]
            lp[b.col] = (tint, 1.0, wind, 1.0)
    return fs


# ----------------------------------------------------------------------------------------------
def build_willow(name, seed=3):
    rnd = random.Random(seed)
    b = core.Builder(name, with_color=True)
    H = 2.35
    # trunk path: leaning, slightly S-shaped
    path = core.catmull([V((0, 0, -0.05)), V((0.05, 0.02, 0.7)), V((0.18, -0.02, 1.4)),
                         V((0.24, 0.03, 2.0)), V((0.22, 0.04, H + 0.15))], 8)
    total_h = H + 3.4

    def rad(v):
        z = v * (H + 0.2)
        r = 0.27 + 0.2 * math.exp(-z / 0.18)                 # root flare
        r = lerp(r, 0.5, smoothstep(1.5, 2.0, z))           # swollen head
        if v > 0.88:
            t = (v - 0.88) / 0.12
            r *= math.sqrt(max(0.0, 1 - t * t)) * 0.85 + 0.15 * (1 - t)
        return r

    def amp(v):
        z = v * (H + 0.2)
        return 0.13 + 0.3 * smoothstep(1.45, 2.05, z)

    trunk = gnarly_trunk(b, path, rad, "Bark_Willow", nu=30, nv=44, amp_fn=amp, seed=seed * 1.7)
    b.set_color(trunk, lambda l: (0.0, 0.0, clamp(l.vert.co.z / total_h) * 0.2, 1.0))
    head = path[-1] + V((0, 0, -0.18))

    # shoots from the head: straight rods fanning upward
    # knots: lumpy burls on the head where generations of rods were cut
    for i in range(14):
        a = i * 2.39996 + rnd.uniform(-0.3, 0.3)
        el = rnd.uniform(-0.2, 0.9)
        c = head + V((math.cos(a) * 0.42 * math.cos(el), math.sin(a) * 0.42 * math.cos(el),
                      0.32 * math.sin(el) + 0.05))
        rr = rnd.uniform(0.09, 0.17)
        m = Matrix.Translation(c) @ V((math.cos(a), math.sin(a), 0.4)).normalized().to_track_quat("Z", "Y") \
            .to_matrix().to_4x4()
        kn = b.lathe([(0.0, -rr * 0.6), (rr * 0.9, -rr * 0.3), (rr, 0.15 * rr), (rr * 0.7, rr * 0.6),
                      (0.0, rr * 0.8)], "Bark_Willow", segments=9, m=m)
        b.set_color(kn, (0.0, 0.0, 0.4, 1.0))
    n_shoots = 120
    for i in range(n_shoots):
        a = i * 2.39996 + rnd.uniform(-0.2, 0.2)
        k = math.sqrt((i + 0.5) / n_shoots)
        spread = lerp(0.05, 1.9, k ** 1.2) + rnd.uniform(-0.15, 0.15)
        out = V((math.cos(a), math.sin(a), 0))
        start = head + out * (0.4 * k) + V((0, 0, 0.16 * (1 - k) + rnd.uniform(-0.05, 0.06)))
        d = (V((0, 0, 1)) + out * spread).normalized()
        L = rnd.uniform(1.3, 2.7) * (1.0 - 0.3 * k)
        pts = []
        for j in range(7):
            t = j / 6
            sag = 0.35 * t * t * spread
            pts.append(start + d * (L * t) + out * (0.15 * t * spread) - V((0, 0, sag)))
        r0 = rnd.uniform(0.016, 0.026)
        sh = b.tube(pts, [r0 * (1 - 0.8 * j / 6) for j in range(7)], "Bark_Willow", sides=5, caps=False)
        b.set_color(sh, lambda l: (0.0, 0.0, clamp(l.vert.co.z / total_h), 1.0))
        # narrow willow leaves along the upper 70 %
        nl = int(L / 0.03)
        for j in range(nl):
            t = lerp(0.16, 0.99, j / max(1, nl - 1))
            seg = t * 6
            i0 = min(5, int(seg))
            p = pts[i0].lerp(pts[i0 + 1], seg - i0)
            tdir = (pts[i0 + 1] - pts[i0]).normalized()
            side = tdir.cross(V((0, 0, 1)))
            if side.length < 1e-4:
                side = V((1, 0, 0))
            side.normalize()
            ang = j * 2.4 + rnd.uniform(-0.4, 0.4)
            radial = (side * math.cos(ang) + tdir.cross(side) * math.sin(ang)).normalized()
            ldir = (tdir * rnd.uniform(0.2, 0.8) + radial * rnd.uniform(0.5, 1.0)
                    + V((0, 0, -rnd.uniform(0.1, 0.9)))).normalized()
            nrm = ldir.cross(radial).normalized() + V((0, 0, 0.6))
            ln = rnd.uniform(0.13, 0.18) * (0.75 + 0.25 * t)
            blade(b, p + radial * 0.01, ldir, nrm, ln, ln * 0.13, "Foliage_Willow", rnd.random(),
                  clamp(p.z / total_h), fold=0.6)
    return core.finalize(b, sharp_angle=80.0, recenter=False)


# ----------------------------------------------------------------------------------------------
def build_poplar(name, seed=11):
    rnd = random.Random(seed)
    b = core.Builder(name, with_color=True)
    H = 20.0
    crown0 = 1.8

    def env(z, a=0.0):
        """Crown radius at height z (and azimuth a): a narrow, lumpy, flame-shaped column."""
        h = clamp((z - crown0) / (H - crown0))
        base = 2.1 * (math.sin(math.pi * min(1.0, h ** 0.72)) ** 0.62) * (1 - 0.18 * h) + 0.05
        # vertical fluting (stretched noise) plus big lumps: the crown is a bundle of upright sprays
        flute = noise.noise(V((math.cos(a) * 2.6, math.sin(a) * 2.6, z * 0.16 + seed)))
        lump = noise.noise(V((math.cos(a) * 1.2, math.sin(a) * 1.2, z * 0.45 + seed * 2.0)))
        return base * (1.0 + 0.24 * flute + 0.16 * lump)

    # trunk
    path = core.catmull([V((0, 0, -0.05)), V((0.05, 0.0, 4.0)), V((-0.04, 0.06, 9.0)), V((0.06, 0.02, 14.0)),
                         V((0.0, 0.05, H - 0.3))], 6)

    def trad(v):
        z = v * H
        return max(0.02, 0.3 * (1 - v) ** 0.9 + 0.1 * math.exp(-z / 0.4))

    trunk = gnarly_trunk(b, path, trad, "Bark_Poplar", nu=16, nv=30, amp_fn=lambda v: 0.05, seed=seed)
    b.set_color(trunk, lambda l: (0.0, 0.0, clamp(l.vert.co.z / H) * 0.6, 1.0))
    tpts = core.resample(path, 200)

    def trunk_at(z):
        i = int(clamp(z / H) * 199)
        return tpts[i]

    # branches: steep, upright, hugging the trunk (fastigiate)
    nb = 78
    branch_lines = []
    for i in range(nb):
        z0 = lerp(crown0 + 0.4, H - 1.6, (i / (nb - 1)) ** 0.9) + rnd.uniform(-0.25, 0.25)
        a = i * 2.39996
        out = V((math.cos(a), math.sin(a), 0))
        start = trunk_at(z0)
        ang0 = math.radians(rnd.uniform(24, 38))
        pts = [start]
        p = start.copy()
        d = (V((0, 0, 1)) * math.cos(ang0) + out * math.sin(ang0)).normalized()
        step = 0.35
        length = 0.0
        max_len = lerp(7.5, 2.0, (z0 - crown0) / (H - crown0)) * rnd.uniform(0.8, 1.1)
        while length < max_len:
            p = p + d * step
            length += step
            pts.append(p.copy())
            # bend toward vertical, keep inside the envelope
            r = math.hypot(p.x, p.y)
            lim = env(p.z, a) * 0.92
            pull = 0.12 + (0.5 if r > lim else 0.0)
            d = (d + V((0, 0, pull))).normalized()
            if p.z > H - 0.2:
                break
        if len(pts) < 3:
            continue
        r0 = lerp(0.075, 0.025, (z0 - crown0) / (H - crown0))
        n = len(pts)
        br = b.tube(pts, [max(0.006, r0 * (1 - 0.85 * j / (n - 1))) for j in range(n)], "Bark_Poplar", sides=5,
                    caps=False)
        b.set_color(br, lambda l: (0.0, 0.0, clamp(l.vert.co.z / H), 1.0))
        branch_lines.append(pts)

    # leaves: clustered along the outer part of every branch, plus shell fill for a dense silhouette
    def leaf_at(p, outward):
        nrm = (outward * 0.7 + V((rnd.uniform(-0.5, 0.5), rnd.uniform(-0.5, 0.5), rnd.uniform(0.2, 0.9))))
        ldir = (V((rnd.uniform(-1, 1), rnd.uniform(-1, 1), rnd.uniform(-1.2, 0.3)))).normalized()
        if abs(ldir.dot(nrm.normalized())) > 0.9:
            ldir = nrm.cross(V((0, 0, 1))).normalized()
        ln = rnd.uniform(0.14, 0.2)
        blade2(b, p, ldir, nrm, ln, ln * 0.5, "Foliage_Poplar", rnd.random(), clamp(p.z / H))

    count = 0
    for pts in branch_lines:
        n = len(pts)
        for j in range(int(n * 0.25), n):
            p = pts[j]
            per = 26 if j > n * 0.5 else 16
            for _ in range(per):
                off = V((rnd.gauss(0, 0.32), rnd.gauss(0, 0.32), rnd.gauss(0, 0.28)))
                q = p + off
                r = math.hypot(q.x, q.y)
                if r > env(q.z, math.atan2(q.y, q.x)) * 1.08:
                    continue
                outward = V((q.x, q.y, 0.3)).normalized() if r > 1e-3 else V((0, 0, 1))
                leaf_at(q, outward)
                count += 1
    # shell fill
    # shell fill around clump centers, so the outline is lumpy instead of a smooth topiary cone
    clumps = []
    for _ in range(140):
        z = lerp(crown0 + 0.4, H - 0.3, rnd.random() ** 0.9)
        a = rnd.uniform(0, 2 * math.pi)
        clumps.append((z, a))
    for _ in range(4600):
        zc, ac = clumps[rnd.randrange(len(clumps))]
        z = zc + rnd.gauss(0, 0.7)
        a = ac + rnd.gauss(0, 0.45)
        R = env(z, a)
        r = R * math.sqrt(rnd.uniform(0.45, 1.0))
        q = V((r * math.cos(a), r * math.sin(a), z))
        leaf_at(q, V((math.cos(a), math.sin(a), 0.3)).normalized())
        count += 1
    # stray sprays poking out of the outline and a ragged leader at the top
    for i in range(46):
        z0 = lerp(crown0 + 1.0, H - 1.0, rnd.random())
        a = rnd.uniform(0, 2 * math.pi)
        R = env(z0, a)
        base = V((math.cos(a) * R * 0.75, math.sin(a) * R * 0.75, z0))
        d = (V((math.cos(a), math.sin(a), 0)) * 0.45 + V((0, 0, 1))).normalized()
        L = rnd.uniform(0.6, 1.3)
        pts = [base + d * (L * t) + V((0, 0, 0.1 * t * t)) for t in (0.0, 0.5, 1.0)]
        sp = b.tube(pts, [0.012, 0.008, 0.004], "Bark_Poplar", sides=4, caps=False)
        b.set_color(sp, lambda l: (0.0, 0.0, clamp(l.vert.co.z / H), 1.0))
        for k in range(26):
            q = pts[0].lerp(pts[2], rnd.uniform(0.3, 1.0)) + V((rnd.gauss(0, 0.1), rnd.gauss(0, 0.1), rnd.gauss(0, 0.1)))
            leaf_at(q, V((math.cos(a), math.sin(a), 0.4)).normalized())
            count += 1
    for i in range(5):
        a = rnd.uniform(0, 2 * math.pi)
        base = trunk_at(H - 1.4) + V((math.cos(a) * 0.15, math.sin(a) * 0.15, 0))
        tip = base + V((math.cos(a) * rnd.uniform(0.2, 0.5), math.sin(a) * rnd.uniform(0.2, 0.5), rnd.uniform(1.4, 2.3)))
        sp = b.tube([base, base.lerp(tip, 0.5), tip], [0.02, 0.012, 0.004], "Bark_Poplar", sides=4, caps=False)
        b.set_color(sp, lambda l: (0.0, 0.0, clamp(l.vert.co.z / H), 1.0))
        for k in range(40):
            q = base.lerp(tip, rnd.uniform(0.15, 1.0)) + V((rnd.gauss(0, 0.12), rnd.gauss(0, 0.12), rnd.gauss(0, 0.08)))
            leaf_at(q, V((math.cos(a), math.sin(a), 0.6)).normalized())
            count += 1
    print("[poplar] leaves", count)
    return core.finalize(b, sharp_angle=80.0, recenter=False)


def main():
    args = core.parse_args()
    core.reset_scene()
    out = []
    if core.wanted(args, "willow_pollard"):
        w = build_willow("willow_pollard")
        core.ship(w, args, "flora", 900.0, 3000.0,
                  "Knotwilg: gnarled 2.4 m trunk, knobby head, crown of rods with leaf blades. Leaves "
                  "single-sided (Two Sided). COLOR_0: R leaf tint, G leaf mask, B wind weight.")
        out.append((w, dict(az=35.0, el=8.0, lens=50.0)))
    if core.wanted(args, "poplar"):
        p = build_poplar("poplar")
        core.ship(p, args, "flora", 3200.0, 6000.0,
                  "Lombardy poplar, 20 m columnar crown of upright branches and leaf blades. Leaves "
                  "single-sided (Two Sided). COLOR_0: R leaf tint, G leaf mask, B wind weight.")
        out.append((p, dict(az=35.0, el=6.0, lens=50.0)))
    if not args.no_preview:
        for obj, v in out:
            preview.standard([obj], args, obj.name, **v)


if __name__ == "__main__":
    main()
