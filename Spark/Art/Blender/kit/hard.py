"""Hard-surface helpers for the SPARK machine-world kit: chamfered boxes, lathes on any axis,
rivets, bolts, chamfered plates with holes, relief boxes (recessed panels on any face), flanges,
gratings. Everything is closed solids that may interpenetrate; nothing is left coplanar."""
import math

import bmesh
from mathutils import Matrix, Vector, geometry

from .core import V, clamp, lerp

AX = {"x": 0, "y": 1, "z": 2}


def axis_matrix(origin, axis, ref=None):
    """Matrix taking local +Z to `axis` with the local origin at `origin`."""
    z = V(axis).normalized()
    if ref is None or abs(V(ref).normalized().dot(z)) > 0.999:
        ref = Vector((0, 0, 1)) if abs(z.z) < 0.9 else Vector((1, 0, 0))
    x = (V(ref) - z * V(ref).dot(z)).normalized()
    y = z.cross(x)
    m = Matrix.Identity(4)
    for i, a in enumerate((x, y, z)):
        m[0][i], m[1][i], m[2][i] = a.x, a.y, a.z
    m.translation = V(origin)
    return m


def orient(b, faces):
    """Make a closed shell's normals point outward."""
    bmesh.ops.recalc_face_normals(b.bm, faces=faces)
    for f in faces:
        f.normal_update()


def cbox(b, mn, mx, mat, ch=0.01, m=None, uv=True):
    """Axis-aligned box with single-segment chamfers on every edge (then optional matrix)."""
    mn, mx = V(mn), V(mx)
    c = (mn + mx) / 2
    h = (mx - mn) / 2
    ch = max(0.0005, min(ch, 0.45 * min(h.x, h.y, h.z) * 2))
    vm = {}

    def v(a, s):
        key = (a, s)
        if key not in vm:
            p = [s[i] * (h[i] if i == a else h[i] - ch) + c[i] for i in range(3)]
            p = V(p)
            vm[key] = b.bm.verts.new(m @ p if m is not None else p)
        return vm[key]

    faces = []
    for a in range(3):
        o1, o2 = [i for i in range(3) if i != a]
        for sa in (-1, 1):
            q = []
            for s1, s2 in ((-1, -1), (1, -1), (1, 1), (-1, 1)):
                s = [0, 0, 0]
                s[a], s[o1], s[o2] = sa, s1, s2
                q.append(v(a, tuple(s)))
            faces.append(b.face(q, mat))
    for a in range(3):
        for bx in range(a + 1, 3):
            cx = 3 - a - bx
            for sa in (-1, 1):
                for sb in (-1, 1):
                    q = []
                    for ax_, sc in ((a, -1), (a, 1), (bx, 1), (bx, -1)):
                        s = [0, 0, 0]
                        s[a], s[bx], s[cx] = sa, sb, sc
                        q.append(v(ax_, tuple(s)))
                    faces.append(b.face(q, mat))
    for sx in (-1, 1):
        for sy in (-1, 1):
            for sz in (-1, 1):
                s = (sx, sy, sz)
                faces.append(b.face([v(0, s), v(1, s), v(2, s)], mat))
    orient(b, faces)
    if uv:
        b.uv_box(faces)
    return faces


def cbox_c(b, center, size, mat, ch=0.01, m=None):
    c, s = V(center), V(size) / 2
    return cbox(b, c - s, c + s, mat, ch, m)


def lathe(b, profile, origin, axis, mat, seg=16, ref=None, a0=0.0, a1=2 * math.pi):
    """Revolve [(r, h), ...] around `axis` through `origin`. Author profiles from the low end up
    the outside (outward normals); run them downward for inside surfaces."""
    faces = b.lathe(profile, mat, segments=seg, m=axis_matrix(origin, axis, ref), a0=a0, a1=a1)
    # the revolve UVs are true scale on walls; discs and domes get the box projection instead
    ax = V(axis).normalized()
    flat = [f for f in faces if abs(f.normal.dot(ax)) > 0.6]
    if flat:
        b.uv_box(flat)
    return faces


def lathe_mats(b, parts, origin, axis, seg=16, ref=None):
    """parts: [(mat, [(r, h), ...]), ...]; consecutive parts should share end points."""
    out = []
    for mat, prof in parts:
        out += lathe(b, prof, origin, axis, mat, seg, ref)
    return out


def cyl(b, p0, p1, r, mat, seg=16, ch=0.0, r1=None, ref=None):
    """Closed cylinder (or cone) with optional chamfered rims."""
    p0, p1 = V(p0), V(p1)
    L = (p1 - p0).length
    r1 = r if r1 is None else r1
    if ch > 0:
        prof = [(0, 0), (r - ch, 0), (r, ch), (r1, L - ch), (r1 - ch, L), (0, L)]
    else:
        prof = [(0, 0), (r, 0), (r1, L), (0, L)]
    return lathe(b, prof, p0, p1 - p0, mat, seg, ref)


def ring(b, origin, axis, r_in, r_out, h, mat, seg=24, ch=0.0, ref=None, z0=0.0):
    """Washer/collar: annulus r_in..r_out from z0 to z0+h along axis, closed (has inner wall)."""
    c = min(ch, 0.45 * h, 0.45 * (r_out - r_in))
    if c > 0:
        prof = [(r_in, z0), (r_out - c, z0), (r_out, z0 + c), (r_out, z0 + h - c), (r_out - c, z0 + h),
                (r_in, z0 + h), (r_in, z0)]
    else:
        prof = [(r_in, z0), (r_out, z0), (r_out, z0 + h), (r_in, z0 + h), (r_in, z0)]
    return lathe(b, prof, origin, axis, mat, seg, ref)


def sphere(b, center, r, mat, seg=20, rings=10, axis=(0, 0, 1), squash=1.0):
    prof = [(r * math.sin(math.pi * k / rings), -r * squash * math.cos(math.pi * k / rings))
            for k in range(rings + 1)]
    prof[0] = (0.0, -r * squash)
    prof[-1] = (0.0, r * squash)
    return lathe(b, prof, center, axis, mat, seg)


def rivet(b, p, n, r=0.012, mat="Metal_Bare", seg=8):
    h = r * 0.62
    prof = [(r, -0.004), (r, h * 0.22), (r * 0.74, h * 0.74), (r * 0.38, h * 0.96), (0, h)]
    return lathe(b, prof, p, n, mat, seg)


def bolt(b, p, n, r=0.014, mat="Metal_Bare", washer=True, ref=None):
    out = []
    if washer:
        out += lathe(b, [(r * 1.55, -0.004), (r * 1.55, r * 0.16), (r * 1.4, r * 0.24), (0, r * 0.24)], p, n, mat, 10)
    out += lathe(b, [(r * 1.08, 0.0), (r * 1.08, r * 0.78), (r * 0.9, r * 0.95), (0, r * 0.95)], p, n, mat, 6, ref)
    return out


def rivet_line(b, p0, p1, n, spacing=0.12, r=0.012, mat="Metal_Bare", ends=True, kind="rivet"):
    p0, p1 = V(p0), V(p1)
    L = (p1 - p0).length
    k = max(1, int(round(L / spacing)))
    rng = range(0, k + 1) if ends else range(1, k)
    for i in rng:
        p = p0.lerp(p1, i / k)
        (rivet if kind == "rivet" else bolt)(b, p, n, r, mat)


def bolt_circle(b, center, axis, radius, count, r=0.012, mat="Metal_Bare", phase=0.0, kind="bolt", ref=None):
    m = axis_matrix(center, axis, ref)
    n = V(axis).normalized()
    for i in range(count):
        a = phase + 2 * math.pi * i / count
        p = m @ V((radius * math.cos(a), radius * math.sin(a), 0))
        (bolt if kind == "bolt" else rivet)(b, p, n, r, mat)


# ----------------------------------------------------------------------------------------------
def poly_area(poly):
    a = 0.0
    for i in range(len(poly)):
        p, q = poly[i], poly[(i + 1) % len(poly)]
        a += p[0] * q[1] - q[0] * p[1]
    return a / 2


def offset_poly(poly, d):
    """Offset a closed 2D polygon; d > 0 moves edges to the left of travel (inward for CCW)."""
    n = len(poly)
    out = []
    for i in range(n):
        p0, p1, p2 = Vector(poly[i - 1]), Vector(poly[i]), Vector(poly[(i + 1) % n])
        e0 = (p1 - p0)
        e1 = (p2 - p1)
        if e0.length < 1e-9 or e1.length < 1e-9:
            out.append((p1.x, p1.y))
            continue
        e0.normalize()
        e1.normalize()
        n0 = Vector((-e0.y, e0.x))
        n1 = Vector((-e1.y, e1.x))
        bis = n0 + n1
        if bis.length < 1e-6:
            out.append((p1.x + n0.x * d, p1.y + n0.y * d))
            continue
        bis.normalize()
        k = d / max(0.35, bis.dot(n0))
        out.append((p1.x + bis.x * k, p1.y + bis.y * k))
    return out


def plate(b, outline, t, mat, m=None, holes=(), ch=0.006, mat_side=None, z0=0.0):
    """Extrude a 2D outline (any winding) from z0 to z0+t in local Z with chamfered rims, with
    optional through holes. `m` places it."""
    outline = list(outline)
    if poly_area(outline) < 0:
        outline.reverse()
    holes = [list(h) for h in holes]
    for h in holes:
        if poly_area(h) > 0:
            h.reverse()
    ch = min(ch, t * 0.45)
    ms = mat_side or mat
    faces = []
    top_mids = []

    def P(p, z):
        q = V((p[0], p[1], z))
        return m @ q if m is not None else q

    loops = [outline] + holes
    insets = [offset_poly(l, ch) for l in loops]   # CCW outline shrinks; CW holes grow
    for z, up in ((z0 + t, True), (z0, False)):
        pts3 = [[P(p, z) for p in l] for l in insets]
        flat = [p for l in pts3 for p in l]
        fv = b.verts(flat)
        if not holes and len(outline) <= 4:
            tris = [tuple(range(len(outline)))]
        else:
            tris = geometry.tessellate_polygon(pts3)
        for tri in tris:
            vs = [fv[i] for i in tri]
            if len(set(vs)) < 3:
                continue
            try:
                faces.append(b.face(vs, mat))
            except ValueError:
                pass
        # rim: inset ring (cap level) -> full outline at chamfer depth
        start = 0
        zc = z - ch if up else z + ch
        for li, l in enumerate(loops):
            n = len(l)
            mid = b.verts([P(p, zc) for p in l])
            for k in range(n):
                k2 = (k + 1) % n
                faces.append(b.face([fv[start + k], fv[start + k2], mid[k2], mid[k]], ms))
            if up:
                top_mids.append(mid)
            else:
                for k in range(n):
                    k2 = (k + 1) % n
                    faces.append(b.face([top_mids[li][k], top_mids[li][k2], mid[k2], mid[k]], ms))
            start += n
    orient(b, faces)
    b.uv_box(faces)
    return faces


def circle(r, n, cx=0.0, cy=0.0, phase=0.0):
    return [(cx + r * math.cos(phase + 2 * math.pi * i / n), cy + r * math.sin(phase + 2 * math.pi * i / n))
            for i in range(n)]


def rrect(x0, y0, x1, y1, r, seg=4):
    """Rounded rectangle outline (CCW)."""
    r = min(r, (x1 - x0) / 2 - 1e-4, (y1 - y0) / 2 - 1e-4)
    out = []
    for cx, cy, a in ((x1 - r, y1 - r, 0), (x0 + r, y1 - r, 90), (x0 + r, y0 + r, 180), (x1 - r, y0 + r, 270)):
        for k in range(seg + 1):
            ang = math.radians(a + 90 * k / seg)
            out.append((cx + r * math.cos(ang), cy + r * math.sin(ang)))
    return out


# ----------------------------------------------------------------------------------------------
# face key -> (normal axis, sign, u axis, v axis)
FACES = {"+x": (0, 1, 1, 2), "-x": (0, -1, 1, 2), "+y": (1, 1, 0, 2), "-y": (1, -1, 0, 2),
         "+z": (2, 1, 0, 1), "-z": (2, -1, 0, 1)}


def relief_box(b, mn, mx, mat, rec=None, ch=0.015, wall_mat=None, face_mat=None, edge_mat=None, bevel=0.025):
    """Chamfered box whose faces carry rectangular recesses with bevelled walls.
    rec: {"+y": [(u0, u1, v0, v1, depth[, mat[, bevel]]), ...], ...} in absolute coordinates; face
    axes are +-y: (x, z), +-x: (y, z), +-z: (x, y). Later rects override earlier ones; negative
    depth raises; depth 0 with a material just repaints. Walls slope over min(step, bevel).
    Keep different rect edges on one face either equal or a few cm apart.
    face_mat: {"+z": "Metal_Bare"} base material per face. edge_mat: {("+y", "+z"): mat} for the
    chamfer strip between two faces. wall_mat: recess walls (default: the deeper cell's material)."""
    mn, mx = V(mn), V(mx)
    rec = rec or {}
    face_mat = face_mat or {}
    edge_mat = edge_mat or {}
    lo = [mn[i] + ch for i in range(3)]
    hi = [mx[i] - ch for i in range(3)]
    ext = [(mn[i], mx[i]) for i in range(3)]
    weld = {}
    faces = []

    def vert(p):
        key = (round(p[0], 5), round(p[1], 5), round(p[2], 5))
        v = weld.get(key)
        if v is None:
            v = b.bm.verts.new(V(p))
            weld[key] = v
        return v

    def poly(pts, want, m):
        vs = []
        for p in pts:
            v = vert(p)
            if v not in vs:
                vs.append(v)
        if len(vs) < 3:
            return
        a, c, d = vs[0].co, vs[1].co, vs[2].co
        if (c - a).cross(d - a).dot(want) < 0:
            vs.reverse()
        try:
            faces.append(b.face(vs, m))
        except ValueError:
            pass

    def dedupe(vals):
        vals = sorted(vals)
        out = [vals[0]]
        for v in vals[1:]:
            if v - out[-1] > 1e-5:
                out.append(v)
        return out

    face_cuts = {}
    eps = 1e-6
    for key, (a, s, ua, va) in FACES.items():
        rects = rec.get(key, ())
        m_ = 0.012   # recesses never touch the box chamfer
        cu = {lo[ua], hi[ua]}
        cv = {lo[va], hi[va]}
        rr = []
        for r in rects:
            mm = m_ if abs(r[4]) > 1e-9 else 0.0     # repaint-only rects may run to the edge
            u0, u1 = clamp(r[0], lo[ua] + mm, hi[ua] - mm), clamp(r[1], lo[ua] + mm, hi[ua] - mm)
            v0, v1 = clamp(r[2], lo[va] + mm, hi[va] - mm), clamp(r[3], lo[va] + mm, hi[va] - mm)
            cu.update((u0, u1))
            cv.update((v0, v1))
            rr.append((u0, u1, v0, v1) + tuple(r[4:]))
        us, vs_ = dedupe(cu), dedupe(cv)
        face_cuts[key] = (us, vs_)
        nu, nv = len(us) - 1, len(vs_) - 1
        fm = face_mat.get(key, mat)
        base = mx[a] if s > 0 else mn[a]
        nrm = V((0, 0, 0))
        nrm[a] = s
        depth = [[0.0] * nv for _ in range(nu)]
        cmat = [[fm] * nv for _ in range(nu)]
        cbev = [[bevel] * nv for _ in range(nu)]
        for r in rr:
            for i in range(nu):
                uc = (us[i] + us[i + 1]) / 2
                if not (r[0] < uc < r[1]):
                    continue
                for j in range(nv):
                    vc = (vs_[j] + vs_[j + 1]) / 2
                    if r[2] < vc < r[3]:
                        depth[i][j] = r[4]
                        if len(r) > 5 and r[5]:
                            cmat[i][j] = r[5]
                        if len(r) > 6 and r[6] is not None:
                            cbev[i][j] = r[6]

        def P(u, v, d):
            p = [0.0, 0.0, 0.0]
            p[a] = base - s * d
            p[ua] = u
            p[va] = v
            return p

        def D(i, j):
            if i < 0 or j < 0 or i >= nu or j >= nv:
                return 0.0
            return depth[i][j]

        def inset(i, j, di, dj):
            """Bevel inset of cell (i, j) on the side toward (di, dj); 0 when no descending wall."""
            d, dn = depth[i][j], D(i + di, j + dj)
            if dn < d - eps:
                size = (us[i + 1] - us[i]) if di else (vs_[j + 1] - vs_[j])
                return min(d - dn, cbev[i][j], 0.45 * size)
            return 0.0

        def dirv(du, dv):
            w = V((0, 0, 0))
            w[ua] = du
            w[va] = dv
            return w

        for i in range(nu):
            for j in range(nv):
                d = depth[i][j]
                sW, sE, sS, sN = inset(i, j, -1, 0), inset(i, j, 1, 0), inset(i, j, 0, -1), inset(i, j, 0, 1)
                u0, u1, v0, v1 = us[i], us[i + 1], vs_[j], vs_[j + 1]
                f00, f10, f11, f01 = (u0 + sW, v0 + sS), (u1 - sE, v0 + sS), (u1 - sE, v1 - sN), (u0 + sW, v1 - sN)
                poly([P(*f00, d), P(*f10, d), P(*f11, d), P(*f01, d)], nrm, cmat[i][j])
                wm = wall_mat or cmat[i][j]
                # walls: (di, dj, inset, top edge a, top edge b, floor a, floor b)
                for (di, dj, sI, ta, tb, fa, fb) in ((-1, 0, sW, (u0, v0), (u0, v1), f00, f01),
                                                     (1, 0, sE, (u1, v0), (u1, v1), f10, f11),
                                                     (0, -1, sS, (u0, v0), (u1, v0), f00, f10),
                                                     (0, 1, sN, (u0, v1), (u1, v1), f01, f11)):
                    dn = D(i + di, j + dj)
                    if not dn < d - eps:
                        continue
                    want = dirv(-di, -dj) + nrm * 0.5
                    poly([P(*ta, dn), P(*tb, dn), P(*fb, d), P(*fa, d)], want, wm)
                    # end caps where the wall stops against a recess that carries on past it
                    for (end_top, end_floor, pi, pj) in ((ta, fa, -abs(dj), -abs(di)), (tb, fb, abs(dj), abs(di))):
                        ni, nj = i + pi, j + pj
                        perp_inset = inset(i, j, pi, pj)
                        if perp_inset > 0:
                            continue      # mitred with the wall on that side
                        dp = D(ni, nj)
                        if 0 <= ni < nu and 0 <= nj < nv and abs(dp - d) < eps and \
                                D(ni + di, nj + dj) < dp - eps and abs(D(ni + di, nj + dj) - dn) < eps:
                            continue      # the neighbour continues the same wall
                        if dp < d - eps:
                            continue
                        poly([P(*end_top, dn), P(*end_floor, d), P(*end_top, d)], dirv(pi, pj), wm)

    # chamfer strips (zippered between the two faces' own subdivisions) and corners
    def boundary(key, c_axis, other_axis, other_side):
        a, s, ua, va = FACES[key]
        vals = face_cuts[key][0] if ua == c_axis else face_cuts[key][1]
        pts = []
        for cval in vals:
            p = [0.0, 0.0, 0.0]
            p[a] = ext[a][1 if s > 0 else 0]
            p[other_axis] = hi[other_axis] if other_side else lo[other_axis]
            p[c_axis] = cval
            pts.append(p)
        return pts

    for a in range(3):
        for bx in range(a + 1, 3):
            cx = 3 - a - bx
            for sa in (0, 1):
                for sb in (0, 1):
                    ka = ("+" if sa else "-") + "xyz"[a]
                    kb = ("+" if sb else "-") + "xyz"[bx]
                    want = V((0, 0, 0))
                    want[a] = 1 if sa else -1
                    want[bx] = 1 if sb else -1
                    em = edge_mat.get((ka, kb), edge_mat.get((kb, ka), face_mat.get(ka, mat)))
                    LA = boundary(ka, cx, bx, sb)
                    LB = boundary(kb, cx, a, sa)
                    i = j = 0
                    while i < len(LA) - 1 or j < len(LB) - 1:
                        can_a, can_b = i < len(LA) - 1, j < len(LB) - 1
                        if can_a and can_b and abs(LA[i + 1][cx] - LB[j + 1][cx]) < 1e-5:
                            poly([LA[i], LA[i + 1], LB[j + 1], LB[j]], want, em)
                            i += 1
                            j += 1
                        elif can_a and (not can_b or LA[i + 1][cx] < LB[j + 1][cx]):
                            poly([LA[i], LA[i + 1], LB[j]], want, em)
                            i += 1
                        else:
                            poly([LA[i], LB[j + 1], LB[j]], want, em)
                            j += 1
    for sx in (0, 1):
        for sy in (0, 1):
            for sz in (0, 1):
                sg = (sx, sy, sz)
                pts = []
                for a in range(3):
                    p = [hi[i] if sg[i] else lo[i] for i in range(3)]
                    p[a] = ext[a][sg[a]]
                    pts.append(p)
                poly(pts, V([1 if q else -1 for q in sg]), mat)
    for f in faces:
        f.normal_update()
    b.uv_box(faces)
    return faces


# ----------------------------------------------------------------------------------------------
def flange(b, p, axis, r_pipe, mat="Metal_Bare", width=0.06, t=0.05, bolts=8, bolt_r=None, bolt_mat=None,
           ref=None, seg=20):
    """Bolted pipe flange centered at p."""
    rf = r_pipe + width
    ax = V(axis).normalized()
    ring(b, V(p) - ax * (t / 2), ax, r_pipe - 0.012, rf, t, mat, seg=seg, ch=0.008, ref=ref)
    br = bolt_r or max(0.008, width * 0.2)
    if bolts:
        for s in (1, -1):
            bolt_circle(b, V(p) + ax * (s * t / 2), ax * s, r_pipe + width * 0.52, bolts, br, bolt_mat or mat,
                        ref=ref)


def pipe(b, pts, r, mat, sides=16, caps=True):
    return b.tube([V(p) for p in pts], r, mat, sides=sides, caps=caps)


def arc_pts(center, x_axis, y_axis, radius, a0, a1, n):
    c, xa, ya = V(center), V(x_axis).normalized(), V(y_axis).normalized()
    return [c + (xa * math.cos(lerp(a0, a1, i / (n - 1))) + ya * math.sin(lerp(a0, a1, i / (n - 1)))) * radius
            for i in range(n)]


def arc_solid(b, profile, origin, axis, a0, a1, mat, seg=12, ref=None):
    """Sweep a closed (r, h) profile polygon through an angle range and cap both ends.
    profile may be a callable t -> polygon (t in 0..1 along the sweep, same point count)."""
    m = axis_matrix(origin, axis, ref)
    rings = []
    for j in range(seg + 1):
        a = lerp(a0, a1, j / seg)
        prof = profile(j / seg) if callable(profile) else profile
        rings.append(b.verts([m @ V((r * math.cos(a), r * math.sin(a), h)) for r, h in prof]))
    n = len(rings[0])
    faces = []
    for j in range(seg):
        for k in range(n):
            k2 = (k + 1) % n
            faces.append(b.face([rings[j][k], rings[j][k2], rings[j + 1][k2], rings[j + 1][k]], mat))
    faces.append(b.face(list(rings[0]), mat))
    faces.append(b.face(list(reversed(rings[-1])), mat))
    orient(b, faces)
    b.uv_box(faces)
    return faces


def grating(b, x0, x1, y0, y1, z_top, depth, mat="Metal_Bare", pitch=0.05, bar=0.008, cross=0.15,
            along="y"):
    """Bar grating: bearing bars every `pitch`, flat cross bars every `cross` just below the top.
    Cross bars stop inside the outer bearing bars so no end faces coincide."""
    e = bar * 0.3
    if along == "y":
        n = max(1, int(round((x1 - x0) / pitch)))
        for i in range(n + 1):
            x = lerp(x0 + bar / 2, x1 - bar / 2, i / n)
            b.box((x - bar / 2, y0, z_top - depth), (x + bar / 2, y1, z_top), mat, uv="box")
        m = max(1, int(round((y1 - y0) / cross)))
        for j in range(m + 1):
            y = lerp(y0 + bar * 2, y1 - bar * 2, j / m)
            b.box((x0 + e, y - bar * 0.8, z_top - depth * 0.55), (x1 - e, y + bar * 0.8, z_top - 0.004), mat, uv="box")
    else:
        n = max(1, int(round((y1 - y0) / pitch)))
        for i in range(n + 1):
            y = lerp(y0 + bar / 2, y1 - bar / 2, i / n)
            b.box((x0, y - bar / 2, z_top - depth), (x1, y + bar / 2, z_top), mat, uv="box")
        m = max(1, int(round((x1 - x0) / cross)))
        for j in range(m + 1):
            x = lerp(x0 + bar * 2, x1 - bar * 2, j / m)
            b.box((x - bar * 0.8, y0 + e, z_top - depth * 0.55), (x + bar * 0.8, y1 - e, z_top - 0.004), mat, uv="box")


def transform_new(b, fn, mark):
    """Apply fn(co) to every vertex created since `mark` (= len(b.bm.verts) taken earlier)."""
    b.bm.verts.ensure_lookup_table()
    for v in list(b.bm.verts)[mark:]:
        v.co = fn(v.co)


def round_poly(poly, r, seg=4):
    """Round every corner of a 2D polygon with radius-ish r (quadratic blend)."""
    n = len(poly)
    out = []
    for i in range(n):
        p0, p1, p2 = Vector(poly[i - 1]), Vector(poly[i]), Vector(poly[(i + 1) % n])
        rr = r[i] if isinstance(r, (list, tuple)) else r
        d0 = min(rr, (p1 - p0).length * 0.45)
        d1 = min(rr, (p2 - p1).length * 0.45)
        a = p1 + (p0 - p1).normalized() * d0
        c = p1 + (p2 - p1).normalized() * d1
        for k in range(seg + 1):
            t = k / seg
            q = a * (1 - t) ** 2 + p1 * (2 * t * (1 - t)) + c * t * t
            out.append((q.x, q.y))
    return out


def handwheel(b, base, axis, R=0.09, stem=0.07, mat="Metal_Bare", spokes=5, ref=None, rim=None, stem_mat=None):
    """Valve handwheel on a stem standing off `base` along `axis`."""
    m = axis_matrix(base, axis, ref)
    rr = rim or R * 0.12
    lathe(b, [(0, -0.01), (R * 0.2, -0.01), (R * 0.2, stem * 0.55), (R * 0.14, stem * 0.62), (R * 0.14, stem - rr),
              (R * 0.3, stem - rr * 0.6), (R * 0.3, stem + rr * 0.9), (R * 0.2, stem + rr * 1.5), (0, stem + rr * 1.5)],
          base, axis, stem_mat or mat, 14, ref)
    n = 28
    pts = [m @ V((R * math.cos(2 * math.pi * k / n), R * math.sin(2 * math.pi * k / n), stem)) for k in range(n)]
    b.tube(pts + [pts[0]], rr, mat, sides=10, caps=False)
    for k in range(spokes):
        a = 2 * math.pi * (k + 0.5) / spokes
        b.tube([m @ V((R * 0.2 * math.cos(a), R * 0.2 * math.sin(a), stem + rr * 0.2)),
                m @ V((R * math.cos(a), R * math.sin(a), stem))], rr * 0.72, mat, sides=8)
