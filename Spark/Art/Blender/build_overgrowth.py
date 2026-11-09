"""SPARK overgrowth: real geometry, no alpha cards. Every leaf is a folded blade with its own back
faces, so it renders correctly with single-sided materials. Vertex color (COLOR_0, grey) carries
a soft shade: about 0.3 deep inside and at the base, 1.0 at the tips; multiply it into the albedo.

  fern_a          lush shuttlecock fern, about 0.9 m tall; origin: crown, on the ground
  fern_b          smaller leaning fern with fiddleheads, about 0.6 m; origin: crown
  moss_clump_a    cushion patch for flat ledges, 0.8 x 0.55 m; origin: bottom center
  moss_clump_b    moss that sits on a ledge's front edge and drapes over it; origin: on the edge
                  (top surface z = 0, front face y = 0), it grows back over the top and down the face
  vine_hanging_a  three strands, up to 2.3 m; origin: top anchor
  vine_hanging_b  five strands, up to 3.8 m; origin: top anchor
  grass_tuft      34 blades and three seed stalks, 0.45 m; origin: bottom center
"""
import math
import os
import random
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import bmesh  # noqa: E402
import bpy  # noqa: E402
from mathutils import Matrix, Vector, noise  # noqa: E402

from kit import core, hard, preview  # noqa: E402
from kit.core import V, clamp, lerp  # noqa: E402

FERN, MOSS, VINE = "Leaf_Fern", "Moss", "Vine"
X, Y, Z = V((1, 0, 0)), V((0, 1, 0)), V((0, 0, 1))


def grey(v):
    v = clamp(v, 0.0, 1.0)
    return (v, v, v, 1.0)


def blade(b, spine, widths, normals, mat, fold=0.25, shade=(0.45, 1.0)):
    """Folded leaf blade along `spine` with half widths `widths` (0 at a pointed end) and a normal
    per point. Two-sided: the back is a second skin. Returns the faces."""
    n = len(spine)
    faces = []
    for sgn in (1, -1):          # front skin, then back skin with its own vertices
        mid, left, right = [], [], []
        for i in range(n):
            p = spine[i]
            t = (spine[min(i + 1, n - 1)] - spine[max(i - 1, 0)]).normalized()
            nr = normals[i]
            side = t.cross(nr).normalized()
            w = widths[i]
            lift = nr * (w * fold)
            mid.append(b.bm.verts.new(p))
            if w > 1e-6:
                left.append(b.bm.verts.new(p - side * w + lift))
                right.append(b.bm.verts.new(p + side * w + lift))
            else:
                left.append(mid[-1])
                right.append(mid[-1])
        for i in range(n - 1):
            for a, c in ((left, mid), (mid, right)):
                vs = [a[i], c[i], c[i + 1], a[i + 1]]
                uniq = []
                for v in vs:
                    if v not in uniq:
                        uniq.append(v)
                if len(uniq) < 3:
                    continue
                if sgn < 0:
                    uniq.reverse()
                try:
                    f = b.face(uniq, mat, smooth=True)
                except ValueError:
                    continue
                s0, s1 = lerp(shade[0], shade[1], i / (n - 1)), lerp(shade[0], shade[1], (i + 1) / (n - 1))
                for l in f.loops:
                    k = vs.index(l.vert)
                    l[b.col] = grey(s0 if k in (0, 1) else s1)
                    l[b.uv].uv = ((0.0 if l.vert in left else (1.0 if l.vert in right else 0.5)),
                                  (i if k in (0, 1) else i + 1) / (n - 1))
                faces.append(f)
    return faces


def stem(b, pts, r0, r1, mat, sides=5, shade=(0.4, 0.9)):
    n = len(pts)
    faces = b.tube(pts, [lerp(r0, r1, i / (n - 1)) for i in range(n)], mat, sides=sides, caps=False)
    z0, z1 = pts[0], pts[-1]
    L = max((z1 - z0).length, 1e-6)
    for f in faces:
        for l in f.loops:
            t = clamp((l.vert.co - z0).length / L)
            l[b.col] = grey(lerp(shade[0], shade[1], t))
    return faces


def frond(b, rng, azim, length, lean0, lean1, pairs=24, pinna=0.16, twist=0.0, mat=FERN):
    """One fern frond from the crown: an arching rachis with paired, folded pinnae."""
    out = V((math.cos(azim), math.sin(azim), 0))
    side = Z.cross(out).normalized()
    n = 26
    pts, tans = [], []
    p = V((0, 0, 0.015)) + out * 0.02
    ds = length / n
    for i in range(n + 1):
        t = i / n
        th = math.radians(lerp(lean0, lean1, t ** 1.35))
        d = (out * math.sin(th) + Z * math.cos(th) + side * (twist * math.sin(t * 2.2))).normalized()
        pts.append(p.copy())
        tans.append(d)
        p = p + d * ds
    stem(b, pts, 0.0065, 0.0012, VINE, sides=5, shade=(0.35, 0.8))
    for k in range(pairs):
        t = lerp(0.13, 0.985, (k + 0.5) / pairs)
        fi = t * n
        i0 = min(int(fi), n - 1)
        fr = fi - i0
        base = pts[i0].lerp(pts[i0 + 1], fr)
        tan = tans[i0].lerp(tans[i0 + 1], fr).normalized()
        up = tan.cross(side).normalized()          # the frond's upper face
        if up.z < 0 and t < 0.6:
            up = -up
        env = math.sin(math.pi * t ** 0.72) ** 0.8 * (1.0 - 0.25 * t)
        ln = pinna * env * rng.uniform(0.9, 1.08)
        if ln < 0.012:
            continue
        for sgn in (1, -1):
            sweep = math.radians(rng.uniform(24, 34))
            d = (side * sgn * math.cos(sweep) + tan * math.sin(sweep)).normalized()
            droop = rng.uniform(0.10, 0.28)
            sp = [base + up * 0.002]
            ns = [up]
            m = 4
            for j in range(1, m + 1):
                s = j / m
                q = base + d * (ln * s) - up * (ln * droop * s * s) + tan * (ln * 0.10 * s * s)
                sp.append(q)
                ns.append((up + d * (droop * 1.2 * s)).normalized())
            w = ln * 0.19
            blade(b, sp, [w * 0.55, w, w * 0.9, w * 0.55, 0.0], ns, mat, fold=0.30,
                  shade=(lerp(0.38, 0.75, t), lerp(0.75, 1.0, t)))


def fiddlehead(b, rng, azim, height, mat=FERN):
    out = V((math.cos(azim), math.sin(azim), 0))
    pts = []
    n = 26
    R = height * 0.22
    c = V((0, 0, 0)) + out * (0.03 + R * 0.3) + Z * (height - R)
    stalk = 8
    for i in range(stalk):
        t = i / stalk
        pts.append(out * (0.02 + 0.03 * t) + Z * (0.01 + (height - R) * t) + out * (R * 0.9 * t * t))
    for i in range(n + 1):
        t = i / n
        a = -math.pi * 0.05 + t * math.pi * 2.6
        rr = R * (1 - 0.72 * t)
        pts.append(c + out * (rr * math.cos(a) + (R * 0.2)) * 1.0 + Z * (rr * math.sin(a)))
    # make the join smooth: resample
    pts = core.resample(pts, 36)
    stem(b, pts, 0.0075, 0.0028, mat, sides=6, shade=(0.4, 1.0))


def crown(b, r=0.045, h=0.05):
    faces = hard.lathe(b, [(0, -0.01), (r, -0.01), (r * 1.05, h * 0.3), (r * 0.7, h * 0.8), (r * 0.3, h), (0, h)], (0, 0, 0), Z, VINE, 8)
    b.set_color(faces, grey(0.3))


def build_fern_a():
    b = core.Builder("fern_a", with_color=True)
    b.default_color = grey(0.6)
    rng = random.Random(21)
    crown(b, 0.035, 0.03)
    n = 12
    for i in range(n):
        az = 2 * math.pi * (i + rng.uniform(-0.22, 0.22)) / n
        outer = i % 2 == 0
        L = rng.uniform(1.02, 1.14) if outer else rng.uniform(0.86, 0.98)
        frond(b, rng, az, L, rng.uniform(4, 9) if not outer else rng.uniform(10, 16),
              rng.uniform(86, 100) if outer else rng.uniform(58, 72), pairs=28, pinna=0.17 if outer else 0.15,
              twist=rng.uniform(-0.12, 0.12))
    for i in range(2):
        fiddlehead(b, rng, rng.uniform(0, 6.28), rng.uniform(0.16, 0.24))
    return core.finalize(b, sharp_angle=75.0, weighted=False)


def build_fern_b():
    b = core.Builder("fern_b", with_color=True)
    b.default_color = grey(0.6)
    rng = random.Random(5)
    crown(b, 0.03, 0.028)
    # leans toward the camera and to the right, as if reaching for the light from a crack
    azs = [70, 25, 115, 160, -20, 205, 300, 250]
    for i, a in enumerate(azs):
        az = math.radians(a + rng.uniform(-8, 8))
        front = math.sin(az) > 0.2
        L = rng.uniform(0.74, 0.86) if front else rng.uniform(0.50, 0.62)
        frond(b, rng, az, L, rng.uniform(12, 20) if front else rng.uniform(5, 12),
              rng.uniform(96, 112) if front else rng.uniform(64, 80), pairs=22,
              pinna=0.135 if front else 0.115, twist=rng.uniform(-0.2, 0.2))
    for a in (95, 230, 330):
        fiddlehead(b, rng, math.radians(a), rng.uniform(0.14, 0.26))
    return core.finalize(b, sharp_angle=75.0, weighted=False)


# ----------------------------------------------------------------------------------------------
def moss_sheet(b, P, N, u_rng, s_rng, mounds, rng, res=0.014, bump=0.55):
    """A moss carpet as one continuous skin over a surface: P(u, s) -> point, N(u, s) -> normal.
    mounds: [(u0, s0, ru, rs, height)]; cushions merge with soft creases, a cell noise makes the
    surface knobbly, and the skin runs out to nothing at an irregular outline.
    Returns sample points [(position, normal, thickness)] for scattering shoots."""
    nu = max(2, int((u_rng[1] - u_rng[0]) / res))
    ns = max(2, int((s_rng[1] - s_rng[0]) / res))
    ph = V((rng.uniform(0, 40), rng.uniform(0, 40), rng.uniform(0, 40)))

    def thick(u, s):
        acc = 0.0
        k = 26.0                      # smooth maximum of the mounds
        best = 0.0
        for (u0, s0, ru, rs, h) in mounds:
            d2 = ((u - u0) / ru) ** 2 + ((s - s0) / rs) ** 2
            wob = 0.16 * noise.noise(V((u * 7.0, s * 7.0, h * 31.0)) + ph)
            v = h * max(0.0, 1.0 - d2 + wob) ** 0.62
            acc += math.exp(k * v / 0.1)
            best = max(best, v)
        if best <= 0.0:
            # outside the carpet: a negative "distance" so the outline can be placed exactly
            return max((h * (1.0 - ((u - u0) / ru) ** 2 - ((s - s0) / rs) ** 2 +
                             0.16 * noise.noise(V((u * 7.0, s * 7.0, h * 31.0)) + ph)))
                       for (u0, s0, ru, rs, h) in mounds) - 1e-5
        t = math.log(acc) * 0.1 / k
        q = V((u * 34.0, s * 34.0, 0.0)) + ph
        cell = noise.voronoi(q, distance_metric="DISTANCE", exponent=2.5)[0][0]     # 0 at cell centers
        knob = (0.55 - min(cell, 1.0)) * 0.9 + 0.35 * noise.noise(q * 2.6)
        fade = min(1.0, best / 0.012)
        return max(0.0, t * (1.0 + bump * knob * fade))

    grid = []
    for j in range(ns + 1):
        row = []
        s_ = lerp(s_rng[0], s_rng[1], j / ns)
        for i in range(nu + 1):
            u = lerp(u_rng[0], u_rng[1], i / nu)
            row.append((u, s_, thick(u, s_)))
        grid.append(row)
    verts = {}
    samples = []

    def vert(i, j):
        key = (i, j)
        if key not in verts:
            u, s_, t = grid[j][i]
            if t <= 0:
                # slide an outside vertex to where the carpet really ends (toward its inside
                # neighbours), so the outline is smooth instead of following the grid
                su = ss = 0.0
                cnt = 0
                for di, dj in ((1, 0), (-1, 0), (0, 1), (0, -1), (1, 1), (-1, -1), (1, -1), (-1, 1)):
                    i2, j2 = i + di, j + dj
                    if 0 <= i2 <= nu and 0 <= j2 <= ns and grid[j2][i2][2] > 0:
                        u2, s2, t2 = grid[j2][i2]
                        f = clamp(-t / (min(t2, 0.004) - t), 0.0, 0.92)
                        su += lerp(u, u2, f)
                        ss += lerp(s_, s2, f)
                        cnt += 1
                if cnt:
                    u, s_ = su / cnt, ss / cnt
            n = N(u, s_)
            verts[key] = b.bm.verts.new(P(u, s_) + n * (t if t > 0 else -0.004))
        return verts[key]

    hmax = max(m[4] for m in mounds)
    faces = []
    for j in range(ns):
        for i in range(nu):
            ts = [grid[j][i][2], grid[j][i + 1][2], grid[j + 1][i + 1][2], grid[j + 1][i][2]]
            if max(ts) <= 0.0:
                continue
            f = b.face([vert(i, j), vert(i + 1, j), vert(i + 1, j + 1), vert(i, j + 1)], MOSS, smooth=True)
            for l, t in zip(f.loops, ts):
                l[b.col] = grey(0.30 + 0.70 * clamp(t / hmax) ** 0.7)
            faces.append(f)
            if min(ts) > 0.006:
                u, s_, t = grid[j][i]
                samples.append((P(u, s_) + N(u, s_) * t, N(u, s_), t))
    # make the skin face along N
    if faces:
        f0 = max(faces, key=lambda f: f.calc_area())
        f0.normal_update()
        u, s_, _ = grid[ns // 2][nu // 2]
        c = f0.calc_center_median()
        # compare with the surface normal nearest to this face
        best = min(samples, key=lambda sm: (sm[0] - c).length_squared) if samples else None
        if best is not None and f0.normal.dot(best[1]) < 0:
            bmesh.ops.reverse_faces(b.bm, faces=faces)
    b.uv_box(faces)
    return samples


def star_shoot(b, p, normal, rng, size=0.016, leaves=5, mat=MOSS):
    """A tiny rosette of pointed leaves (what a moss shoot looks like from above), two-sided."""
    m = hard.axis_matrix(p, normal)
    r3 = m.to_3x3()
    a0 = rng.uniform(0, 6.28)
    for k in range(leaves):
        a = a0 + 2 * math.pi * k / leaves + rng.uniform(-0.25, 0.25)
        el = rng.uniform(0.35, 1.0)
        ln = size * rng.uniform(0.7, 1.25)
        d = V((math.cos(a) * math.cos(el), math.sin(a) * math.cos(el), math.sin(el)))
        sd = V((-math.sin(a), math.cos(a), 0))
        tip = p + r3 @ (d * ln)
        b0 = p + r3 @ (sd * (ln * 0.17) + V((0, 0, -0.002)))
        b1 = p + r3 @ (sd * (-ln * 0.17) + V((0, 0, -0.002)))
        mid = p + r3 @ (d * (ln * 0.45) + V((0, 0, ln * 0.10)))
        sh = rng.uniform(0.85, 1.0)
        for order in ((0, 1, 2, 3), (3, 2, 1, 0)):
            vs = b.verts([b0, mid, tip, b1])
            tri = [[vs[0], vs[1], vs[3]], [vs[1], vs[2], vs[3]]] if order[0] == 0 else [[vs[3], vs[1], vs[0]], [vs[3], vs[2], vs[1]]]
            for t3 in tri:
                f = b.face(t3, mat, smooth=True)
                for l in f.loops:
                    l[b.col] = grey(sh if l.vert is vs[2] else sh * 0.72)
                    l[b.uv].uv = (0.5, 1.0 if l.vert is vs[2] else 0.0)


def scatter_shoots(b, samples, rng, count, size=0.016):
    if not samples:
        return
    for _ in range(count):
        p, n, t = rng.choice(samples)
        j = V((rng.uniform(-0.007, 0.007), rng.uniform(-0.007, 0.007), rng.uniform(-0.007, 0.007)))
        star_shoot(b, p + j - n * 0.002, (n + V((rng.uniform(-0.35, 0.35), rng.uniform(-0.35, 0.35), rng.uniform(-0.1, 0.3)))).normalized(),
                   rng, size * rng.uniform(0.75, 1.3))


def sporophyte(b, p, normal, rng, h=0.05):
    d = (V(normal) + V((rng.uniform(-0.3, 0.3), rng.uniform(-0.3, 0.3), rng.uniform(-0.1, 0.3)))).normalized()
    pts = [p, p + d * h * 0.5, p + d * h + V((rng.uniform(-0.006, 0.006), rng.uniform(-0.006, 0.006), -0.004))]
    stem(b, core.catmull(pts, 3), 0.0011, 0.0009, VINE, sides=3, shade=(0.6, 0.9))
    f = hard.sphere(b, pts[-1], 0.0034, VINE, 5, 4, axis=d, squash=1.9)
    b.set_color(f, grey(0.95))


def build_moss_a():
    b = core.Builder("moss_clump_a", with_color=True)
    b.default_color = grey(0.7)
    rng = random.Random(8)
    mounds = [(0.0, 0.0, 0.25, 0.20, 0.105), (0.21, 0.06, 0.20, 0.16, 0.080), (-0.20, 0.05, 0.19, 0.17, 0.088),
              (0.07, -0.15, 0.17, 0.12, 0.062), (-0.12, -0.14, 0.15, 0.11, 0.055), (0.33, -0.05, 0.11, 0.10, 0.042),
              (-0.33, -0.03, 0.11, 0.09, 0.040), (0.10, 0.20, 0.14, 0.08, 0.045), (-0.08, 0.21, 0.11, 0.07, 0.036),
              (0.37, 0.11, 0.06, 0.05, 0.022), (-0.385, 0.11, 0.05, 0.05, 0.020), (0.23, -0.21, 0.08, 0.05, 0.024)]
    samples = moss_sheet(b, lambda u, s: V((u, s, 0)), lambda u, s: Z, (-0.46, 0.46), (-0.30, 0.31), mounds, rng, res=0.0125)
    scatter_shoots(b, samples, rng, 900, 0.017)
    tall = [sm for sm in samples if sm[2] > 0.05]
    for _ in range(28):
        p, n, t = rng.choice(tall)
        sporophyte(b, p, Z, rng, h=rng.uniform(0.035, 0.065))
    return core.finalize(b, sharp_angle=80.0, weighted=False)


def build_moss_b():
    b = core.Builder("moss_clump_b", with_color=True)
    b.default_color = grey(0.7)
    rng = random.Random(15)
    # s runs along the ledge profile: s < 0 on the top (toward the back), s > 0 down the front face,
    # with a small rounded corner at s = 0 so the carpet rolls over the edge
    RC = 0.03

    def frame(s):
        if s <= -RC:
            return V((0, s + RC * (1 - math.pi / 4) * 0 + 0.0, 0)), Z
        if s >= RC:
            return V((0, 0, -s)), Y
        a = (s + RC) / (2 * RC) * math.pi / 2          # 0 on the top, pi/2 on the face
        c = V((0, -RC, -RC))
        return c + (Z * math.cos(a) + Y * math.sin(a)) * RC, (Z * math.cos(a) + Y * math.sin(a)).normalized()

    def P(u, s):
        p, _ = frame(s)
        return V((u, p.y, p.z))

    def N(u, s):
        return frame(s)[1]

    mounds = [(0.0, -0.11, 0.24, 0.15, 0.075), (0.22, -0.09, 0.17, 0.12, 0.060), (-0.21, -0.10, 0.18, 0.13, 0.064),
              (0.09, -0.23, 0.13, 0.08, 0.036), (-0.13, -0.22, 0.12, 0.08, 0.034), (0.35, -0.07, 0.08, 0.07, 0.030),
              (-0.36, -0.08, 0.08, 0.07, 0.028),
              (-0.02, 0.0, 0.20, 0.09, 0.070), (0.20, 0.0, 0.13, 0.07, 0.052), (-0.23, 0.0, 0.14, 0.075, 0.056),
              (0.01, 0.13, 0.16, 0.12, 0.052), (0.16, 0.09, 0.10, 0.08, 0.036), (-0.17, 0.11, 0.11, 0.10, 0.042),
              (-0.04, 0.27, 0.085, 0.11, 0.034), (0.10, 0.23, 0.06, 0.08, 0.026), (-0.24, 0.21, 0.05, 0.07, 0.020),
              (0.02, 0.38, 0.045, 0.09, 0.022), (-0.11, 0.36, 0.03, 0.06, 0.014)]
    samples = moss_sheet(b, P, N, (-0.46, 0.46), (-0.34, 0.50), mounds, rng, res=0.0125)
    scatter_shoots(b, samples, rng, 950, 0.017)
    # hanging strings below the lowest tongues
    for (x, z, ln) in ((0.02, -0.43, 0.22), (-0.04, -0.33, 0.30), (0.10, -0.29, 0.16), (-0.17, -0.19, 0.22), (0.17, -0.15, 0.14),
                       (-0.24, -0.26, 0.11), (-0.11, -0.40, 0.17)):
        pts = []
        n = 9
        for i in range(n + 1):
            t = i / n
            pts.append(V((x + 0.015 * math.sin(t * 5 + x * 30), 0.02 - 0.012 * t + 0.01 * math.sin(t * 4 + z * 20), z - ln * t)))
        stem(b, pts, 0.005, 0.0011, MOSS, sides=4, shade=(0.55, 1.0))
        for i in range(1, n):
            star_shoot(b, pts[i], V((rng.uniform(-0.5, 0.5), 0.7, -0.5)).normalized(), rng, 0.014, leaves=4)
    return core.finalize(b, sharp_angle=80.0, weighted=False)


# ----------------------------------------------------------------------------------------------
def ivy_leaf(b, base, d, nrm, size, rng):
    """Pointed heart leaf on a short petiole, folded along the midrib."""
    pet = size * 0.35
    p0 = base + d * pet
    stem(b, [base, base + d * pet * 0.5 + nrm * (pet * 0.12), p0], 0.0022, 0.0016, VINE, sides=3, shade=(0.5, 0.8))
    sp = [p0 + d * (size * s) - nrm * (size * 0.22 * s * s) for s in (0.0, 0.2, 0.5, 0.8, 1.0)]
    w = size * 0.42
    ns = [(nrm + d * (0.3 * s)).normalized() for s in (0.0, 0.2, 0.5, 0.8, 1.0)]
    sh = rng.uniform(0.55, 0.8)
    blade(b, sp, [w * 0.25, w * 1.0, w * 0.86, w * 0.45, 0.0], ns, VINE, fold=0.22, shade=(sh, 1.0))


def strand(b, rng, top, length, sway, phase, leaves=True, leaf_gap=0.062, r0=0.011, curl=True, drift=(0, 0)):
    n = max(12, int(length / 0.05))
    pts = []
    for i in range(n + 1):
        t = i / n
        x = top.x + sway * math.sin(phase + t * length * 1.7) * (0.25 + 0.75 * t) + drift[0] * t
        y = top.y + sway * 0.55 * math.sin(phase * 1.7 + t * length * 1.25) * (0.3 + 0.7 * t) + drift[1] * t
        pts.append(V((x, y, top.z - length * t)))
    if curl:        # the tip curls back up in a small hook
        tip = pts[-1]
        R = 0.045
        dirx = 1 if math.sin(phase) > 0 else -1
        for k in range(1, 9):
            a = k / 8 * math.pi * 1.25
            pts.append(tip + V((dirx * R * (1 - math.cos(a)), 0.01 * k / 8, -R * math.sin(a) * 0.55 + R * 0.0)))
    stem(b, pts, r0, 0.0022, VINE, sides=6, shade=(0.45, 0.85))
    if not leaves:
        return pts
    total = core.polyline_length(pts[:n + 1])
    rs = core.resample(pts[:n + 1], max(4, int(total / leaf_gap)))
    for i, p in enumerate(rs):
        if i == 0:
            continue
        t = i / (len(rs) - 1)
        if rng.random() < 0.12:
            continue
        side = 1 if i % 2 == 0 else -1
        a = rng.uniform(-0.5, 0.5)
        # leaves hang out and down, faces turned toward the camera so they catch the light
        d = V((side * math.cos(a) * 0.8, 0.35 + 0.3 * rng.random(), -0.55 - 0.3 * rng.random())).normalized()
        nrm = V((side * 0.25, 0.85, 0.45)).normalized()
        nrm = (nrm - d * nrm.dot(d)).normalized()
        size = rng.uniform(0.085, 0.14) * (1.0 - 0.35 * t)
        ivy_leaf(b, p, d, nrm, size, rng)
        if rng.random() < 0.35:       # a second, smaller leaf from the same node on the other side
            d2 = V((-side * 0.7, 0.45, -0.5 - 0.3 * rng.random())).normalized()
            n2 = V((-side * 0.25, 0.85, 0.45)).normalized()
            n2 = (n2 - d2 * n2.dot(d2)).normalized()
            ivy_leaf(b, p, d2, n2, size * 0.7, rng)
    return pts


def anchor_knot(b, r=0.05):
    f = hard.sphere(b, V((0, 0, -0.01)), r, VINE, 10, 6, squash=0.7)
    b.set_color(f, grey(0.4))
    for a in (0.5, 2.4, 4.3):
        pts = [V((0, 0, -0.01)), V((math.cos(a) * 0.09, math.sin(a) * 0.03 - 0.02, 0.015)), V((math.cos(a) * 0.17, math.sin(a) * 0.05 - 0.04, 0.0))]
        stem(b, core.catmull(pts, 4), 0.012, 0.004, VINE, sides=5, shade=(0.4, 0.6))


def build_vine(name, seed, specs):
    b = core.Builder(name, with_color=True)
    b.default_color = grey(0.6)
    rng = random.Random(seed)
    anchor_knot(b)
    for (dx, dy, L, sway, ph, r0, drift) in specs:
        strand(b, rng, V((dx, dy, -0.01)), L, sway, ph, r0=r0, drift=drift)
    return core.finalize(b, sharp_angle=75.0, weighted=False)


def build_grass():
    b = core.Builder("grass_tuft", with_color=True)
    b.default_color = grey(0.6)
    rng = random.Random(4)
    for i in range(34):
        a = rng.uniform(0, 6.28)
        r = rng.uniform(0.0, 0.06) ** 0.8
        base = V((r * math.cos(a), r * math.sin(a), 0.0))
        h = rng.uniform(0.18, 0.40) * (1.0 - 0.3 * r / 0.06)
        lean = rng.uniform(0.10, 0.55) + r * 4
        out = V((math.cos(a + rng.uniform(-0.5, 0.5)), math.sin(a + rng.uniform(-0.5, 0.5)), 0))
        sp, ns = [], []
        m = 6
        for j in range(m + 1):
            t = j / m
            sp.append(base + Z * (h * (t - 0.18 * lean * t * t)) + out * (h * lean * t * t * 0.9))
        for j in range(m + 1):
            tan = (sp[min(j + 1, m)] - sp[max(j - 1, 0)]).normalized()
            sd = Z.cross(out).normalized()
            ns.append(sd.cross(tan).normalized() * -1)
        w = rng.uniform(0.006, 0.010)
        blade(b, sp, [w, w * 1.05, w, w * 0.85, w * 0.62, w * 0.34, 0.0], ns, FERN, fold=0.35, shade=(0.35, 1.0))
    for i in range(3):
        a = rng.uniform(0, 6.28)
        out = V((math.cos(a), math.sin(a), 0))
        h = rng.uniform(0.36, 0.45)
        pts = [V((0.01 * math.cos(a), 0.01 * math.sin(a), 0)) + Z * (h * t) + out * (h * 0.22 * t * t) for t in [k / 8 for k in range(9)]]
        stem(b, pts, 0.0022, 0.0011, FERN, sides=4, shade=(0.4, 0.9))
        for k in range(5):
            q = pts[-1] - (pts[-1] - pts[-3]) * (k * 0.42)
            f = hard.sphere(b, q, 0.0065 - 0.0006 * k, VINE, 5, 4, axis=(pts[-1] - pts[-2]).normalized(), squash=1.8)
            b.set_color(f, grey(0.9))
    return core.finalize(b, sharp_angle=75.0, weighted=False)


def main():
    args = core.parse_args()
    core.reset_scene()
    cat = "foliage"
    col = "COLOR_0 is a grey shade (0.3 inside/base .. 1.0 tips) to multiply into the albedo."
    jobs = [
        ("fern_a", build_fern_a, "crown at ground level, center",
         "Shuttlecock fern: twelve arching fronds with paired folded pinnae, two fiddleheads. " + col, dict(lit_el=10, day_el=16)),
        ("fern_b", build_fern_b, "crown at ground level",
         "Smaller fern leaning toward the camera (+Y), eight fronds, three fiddleheads. " + col, dict(lit_el=10, day_el=16)),
        ("moss_clump_a", build_moss_a, "bottom center (sits on a flat surface)",
         "Patch of twelve noisy moss cushions with shoots and spore stalks, 0.85 x 0.55 x 0.13 m. " + col, dict(lit_el=22, day_el=28)),
        ("moss_clump_b", build_moss_b, "on a ledge's top front edge: top surface z = 0, front face y = 0",
         "Edge drape: cushions on the ledge top (y < 0), a roll over the edge, patches and hanging strings down "
         "the front face (z < 0). " + col, dict(lit_el=8, day_el=14)),
        ("vine_hanging_a", lambda: build_vine("vine_hanging_a", 31, [
            (0.0, 0.0, 2.30, 0.10, 0.3, 0.012, (0.10, 0.02)), (-0.06, 0.02, 1.55, 0.08, 2.0, 0.010, (-0.14, 0.03)),
            (0.07, 0.01, 1.05, 0.06, 4.1, 0.008, (0.20, 0.0))]), "top anchor; hangs down -Z",
         "Three leafy strands, 1.05 to 2.3 m, hooked tips, heart-shaped folded leaves turned toward the camera. " + col,
         dict(lit_el=0, day_el=4)),
        ("vine_hanging_b", lambda: build_vine("vine_hanging_b", 47, [
            (0.0, 0.0, 3.80, 0.14, 0.9, 0.014, (0.12, 0.03)), (0.05, 0.02, 3.15, 0.12, 2.6, 0.012, (0.05, 0.04)),
            (-0.07, 0.0, 2.40, 0.10, 4.4, 0.011, (-0.22, 0.02)), (0.10, 0.01, 1.60, 0.08, 5.6, 0.009, (0.30, 0.0)),
            (-0.12, 0.02, 0.95, 0.05, 1.7, 0.008, (-0.28, 0.02))]), "top anchor; hangs down -Z",
         "Five leafy strands, 0.95 to 3.8 m. " + col, dict(lit_el=0, day_el=4)),
        ("grass_tuft", build_grass, "bottom center",
         "34 folded blades and three seed stalks, about 0.45 m. " + col, dict(lit_el=10, day_el=16)),
    ]
    for name, fn, origin, note, pv in jobs:
        if not core.wanted(args, name):
            continue
        o = fn()
        core.ship(o, args, cat, origin, note)
        ground = name in ("fern_a", "fern_b", "moss_clump_a", "grass_tuft")
        preview.shots(o, args, name, color="cyan" if name not in ("fern_b", "vine_hanging_b") else "amber", lit_az=68,
                      day_az=52, lens=60, light_pos=(0.1, 0.5, 1.15), light_power=0.5, ground=ground, **pv)


if __name__ == "__main__":
    main()
