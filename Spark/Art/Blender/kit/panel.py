"""Industrial panel features placed on the faces of a box: recesses, plates, rivet rows, louvres,
pipe runs, hatches, gauges, light strips. A Block collects recesses per face and builds one
watertight relief box; everything else is layered on as closed solids sunk a few millimetres in.

Face coordinates are absolute along the face's two axes (see hard.FACES) plus a height `d` above
the face plane (negative = into the block)."""
import math

from mathutils import Matrix, Vector

from . import hard
from .core import V, lerp

DARK, RUST, GREEN, BARE, BRASS = "Hull_Dark", "Hull_Rust", "Hull_Green", "Metal_Bare", "Metal_Brass"


class Face:
    def __init__(self, b, key, mn, mx, rec=None):
        self.b = b
        self.key = key
        a, s, ua, va = hard.FACES[key]
        self.N = V((0, 0, 0))
        self.N[a] = s
        self.U = V((0, 0, 0))
        self.U[ua] = 1
        self.Vv = V((0, 0, 0))
        self.Vv[va] = 1
        self.o = V((0, 0, 0))
        self.o[a] = mx[a] if s > 0 else mn[a]
        self.u0, self.u1 = mn[ua], mx[ua]
        self.v0, self.v1 = mn[va], mx[va]
        self.rec = rec if rec is not None else []
        m = Matrix.Identity(4)
        for i, ax in enumerate((self.U, self.Vv, self.N)):
            m[0][i], m[1][i], m[2][i] = ax.x, ax.y, ax.z
        m.translation = self.o
        self.m = m     # (u, v, d) -> world; may be left-handed, the solids re-orient themselves

    # --- placement --------------------------------------------------------------------------
    def P(self, u, v, d=0.0):
        return self.o + self.U * u + self.Vv * v + self.N * d

    def vec(self, du, dv, dd=0.0):
        return self.U * du + self.Vv * dv + self.N * dd

    # --- relief -----------------------------------------------------------------------------
    def recess(self, u0, u1, v0, v1, depth, mat=None, bevel=None):
        self.rec.append((u0, u1, v0, v1, depth, mat, bevel))

    # --- solids -----------------------------------------------------------------------------
    def box(self, u0, u1, v0, v1, d0, d1, mat=DARK, ch=0.008):
        return hard.cbox(self.b, (u0, v0, d0), (u1, v1, d1), mat, ch, m=self.m)

    def rbox(self, cu, cv, cd, size, mat, ch=0.006, rot_u=0.0, rot_v=0.0, rot_n=0.0):
        """Box centered at (cu, cv, cd), size (su, sv, sd), rotated (degrees) about the face axes."""
        m = self.m @ Matrix.Translation((cu, cv, cd)) @ Matrix.Rotation(math.radians(rot_n), 4, "Z") @ \
            Matrix.Rotation(math.radians(rot_u), 4, "X") @ Matrix.Rotation(math.radians(rot_v), 4, "Y")
        return hard.cbox_c(self.b, (0, 0, 0), size, mat, ch, m=m)

    def rivet(self, u, v, d=0.0, r=0.014, mat=BARE):
        hard.rivet(self.b, self.P(u, v, d), self.N, r, mat)

    def bolt(self, u, v, d=0.0, r=0.014, mat=BARE):
        hard.bolt(self.b, self.P(u, v, d), self.N, r, mat)

    def rivet_row(self, u0, v0, u1, v1, d=0.0, spacing=0.125, r=0.014, mat=BARE, ends=True, kind="rivet"):
        L = math.hypot(u1 - u0, v1 - v0)
        k = max(1, int(round(L / spacing)))
        rng = range(0, k + 1) if ends else range(1, k)
        for i in rng:
            t = i / k
            (self.rivet if kind == "rivet" else self.bolt)(lerp(u0, u1, t), lerp(v0, v1, t), d, r, mat)

    def rivet_rect(self, u0, u1, v0, v1, d=0.0, spacing=0.125, r=0.014, mat=BARE, kind="rivet", sides="LRBT"):
        """Rivets along a rectangle; corners belong to the horizontal rows."""
        if "B" in sides:
            self.rivet_row(u0, v0, u1, v0, d, spacing, r, mat, True, kind)
        if "T" in sides:
            self.rivet_row(u0, v1, u1, v1, d, spacing, r, mat, True, kind)
        if "L" in sides:
            self.rivet_row(u0, v0, u0, v1, d, spacing, r, mat, False, kind)
        if "R" in sides:
            self.rivet_row(u1, v0, u1, v1, d, spacing, r, mat, False, kind)

    def lathe(self, prof, u, v, d, mat, seg=20):
        return hard.lathe(self.b, prof, self.P(u, v, d), self.N, mat, seg, ref=self.U)

    def tube(self, pts, r, mat, sides=14, caps=True):
        return self.b.tube([self.P(*p) for p in pts], r, mat, sides=sides, caps=caps)

    # --- features ---------------------------------------------------------------------------
    def plate(self, u0, u1, v0, v1, d0, t=0.02, mat=DARK, bolts=True, bolt_r=0.012, inset=0.045, bolt_mat=BARE,
              ch=0.006, kind="bolt"):
        """Raised cover plate sitting on a surface at height d0, with corner fasteners."""
        self.box(u0, u1, v0, v1, d0 - 0.004, d0 + t, mat, ch)
        if bolts:
            for u in (u0 + inset, u1 - inset):
                for v in (v0 + inset, v1 - inset):
                    (self.bolt if kind == "bolt" else self.rivet)(u, v, d0 + t, bolt_r, bolt_mat)

    def louvres(self, u0, u1, v0, v1, floor_d, count, mat=DARK, slat=0.075, t=0.014, angle=38.0, horizontal=True,
                top_d=-0.008):
        """Slanted slats across a recess whose floor is at floor_d (negative)."""
        half = slat / 2 * math.sin(math.radians(angle)) + t / 2
        cd = max(floor_d + half + 0.004, min(top_d - half, floor_d * 0.5))
        for k in range(count):
            f = (k + 0.5) / count
            if horizontal:
                self.rbox((u0 + u1) / 2, lerp(v0, v1, f), cd, (u1 - u0 + 0.02, slat, t), mat, 0.003, rot_u=-angle)
            else:
                self.rbox(lerp(u0, u1, f), (v0 + v1) / 2, cd, (slat, v1 - v0 + 0.02, t), mat, 0.003, rot_v=angle)

    def ribs(self, u0, u1, v0, v1, d0, d1, count, mat=DARK, width=0.04, vertical=True, ch=0.008):
        for k in range(count):
            f = (k + 0.5) / count
            if vertical:
                c = lerp(u0, u1, f)
                self.box(c - width / 2, c + width / 2, v0, v1, d0, d1, mat, ch)
            else:
                c = lerp(v0, v1, f)
                self.box(u0, u1, c - width / 2, c + width / 2, d0, d1, mat, ch)

    def pipe_run(self, p0, p1, d, r, mat=BRASS, floor_d=None, elbow0=True, elbow1=True, flanges=(0.5,),
                 clamps=(), sides=16, collar_mat=BARE, flange_mat=None):
        """Straight pipe from (u, v) p0 to p1 with its axis at height d. With an elbow the end turns
        into the surface at floor_d; without, the pipe just runs on (bury the end in a wall)."""
        a, c = Vector(p0), Vector(p1)
        ax = (c - a).normalized()
        L = (c - a).length
        R = r * 1.9
        fd = floor_d if floor_d is not None else d - r - 0.02
        pts = []
        if elbow0:
            pts.append((a.x, a.y, fd - 0.03))
            for k in range(7):
                ang = math.pi / 2 * k / 6
                pts.append((a.x + ax.x * R * (1 - math.cos(ang)), a.y + ax.y * R * (1 - math.cos(ang)),
                            d - R + R * math.sin(ang)))
            if d - R > fd:
                pts.insert(1, (a.x, a.y, d - R - 1e-4))
        else:
            pts.append((a.x, a.y, d))
        if elbow1:
            for k in range(7):
                ang = math.pi / 2 * (1 - k / 6)
                pts.append((c.x - ax.x * R * (1 - math.cos(ang)), c.y - ax.y * R * (1 - math.cos(ang)),
                            d - R + R * math.sin(ang)))
            if d - R > fd:
                pts.append((c.x, c.y, d - R - 1e-4))
            pts.append((c.x, c.y, fd - 0.03))
        else:
            pts.append((c.x, c.y, d))
        clean = [pts[0]]
        for p in pts[1:]:
            if (Vector(p) - Vector(clean[-1])).length > 1e-5:
                clean.append(p)
        self.tube(clean, r, mat, sides=sides)
        axw = self.vec(ax.x, ax.y)
        for end, on in ((a, elbow0), (c, elbow1)):
            if on:   # collar where the pipe enters the surface
                self.lathe([(r - 0.004, -0.004), (r + 0.028, -0.004), (r + 0.028, 0.012), (r + 0.020, 0.020),
                            (r - 0.004, 0.020)], end.x, end.y, fd, collar_mat, 18)
        for f in flanges:
            q = a + ax * (L * f)
            hard.flange(self.b, self.P(q.x, q.y, d), axw, r, flange_mat or mat, width=r * 0.55, t=r * 0.55, bolts=6,
                        bolt_mat=BARE, ref=self.N)
        for f in clamps:
            q = a + ax * (L * f)
            side = Vector((-ax.y, ax.x))
            # saddle clamp: a strap over the pipe on two feet
            self.tube([(q.x + side.x * (r + 0.03), q.y + side.y * (r + 0.03), fd - 0.01)] +
                      [(q.x + side.x * (r + 0.008) * math.cos(t), q.y + side.y * (r + 0.008) * math.cos(t),
                        d + (r + 0.008) * math.sin(t)) for t in [math.pi * k / 8 for k in range(9)]] +
                      [(q.x - side.x * (r + 0.03), q.y - side.y * (r + 0.03), fd - 0.01)],
                      0.011, BARE, sides=6)

    def wheel(self, u, v, d0, R=0.09, stem=0.07, mat=BARE, spokes=5):
        hard.handwheel(self.b, self.P(u, v, d0), self.N, R, stem, mat, spokes, ref=self.U)

    def gauge(self, u, v, d0, R=0.07, mat=BRASS):
        """Round dial: bezel, dark glass, a needle boss."""
        self.lathe([(0, -0.004), (R, -0.004), (R, 0.022), (R * 0.93, 0.03), (R * 0.82, 0.03), (R * 0.80, 0.022)],
                   u, v, d0, mat, 24)
        self.lathe([(R * 0.80, 0.022), (R * 0.5, 0.026), (0, 0.027)], u, v, d0, "Glass_Dark", 24)
        self.rbox(u + R * 0.18, v + R * 0.18, d0 + 0.028, (R * 0.62, R * 0.07, 0.004), BARE, 0.001, rot_n=45)
        self.lathe([(0, 0.024), (R * 0.12, 0.024), (R * 0.12, 0.032), (0, 0.033)], u, v, d0, BARE, 8)

    def handle(self, u, v, d0, length=0.2, vertical=True, r=0.011, stand=0.045, mat=BARE):
        du, dv = (0, length / 2) if vertical else (length / 2, 0)
        pts = [(u - du, v - dv, d0 - 0.01), (u - du, v - dv, d0 + stand * 0.7)]
        for k in range(1, 6):
            t = k / 6
            pts.append((u - du * (1 - 0.3 * t), v - dv * (1 - 0.3 * t), d0 + stand * (0.7 + 0.3 * math.sin(t * math.pi / 2))))
        pts2 = [(2 * u - p[0], 2 * v - p[1], p[2]) for p in reversed(pts)]
        self.tube(pts + pts2, r, mat, sides=10)
        for s in (-1, 1):
            self.lathe([(0, -0.003), (r * 2.2, -0.003), (r * 2.2, 0.006), (r * 1.5, 0.012), (0, 0.012)],
                       u + s * du, v + s * dv, d0, mat, 12)

    def light_strip(self, u0, u1, v0, v1, d0, mat="Emissive_Line", housing=DARK, t=0.022):
        """Thin light bar in a chunky housing."""
        self.box(u0, u1, v0, v1, d0 - 0.004, d0 + t, housing, 0.006)
        m = 0.018
        self.box(u0 + m, u1 - m, v0 + m, v1 - m, d0 + t - 0.006, d0 + t + 0.005, mat, 0.003)

    def hatch_round(self, u, v, d0, R=0.5, door_mat=GREEN, ring_mat=DARK, wheel=True, bolts=16, hinge_side=-1):
        """Pressure door: bolted flange ring, domed door, hinge arms and a handwheel."""
        w = R * 0.20
        self.lathe([(R - 0.02, -0.004), (R + w, -0.004), (R + w, 0.035), (R + w - 0.02, 0.055), (R + 0.012, 0.055),
                    (R - 0.004, 0.040), (R - 0.02, 0.040)], u, v, d0, ring_mat, 48)
        for k in range(bolts):
            a = 2 * math.pi * (k + 0.5) / bolts
            self.bolt(u + (R + w * 0.52) * math.cos(a), v + (R + w * 0.52) * math.sin(a), d0 + 0.055, R * 0.034)
        dome = [(0, 0.085), (R * 0.35, 0.082), (R * 0.70, 0.068), (R * 0.90, 0.050), (R * 0.985, 0.030), (R * 0.985, 0.0)]
        self.lathe(list(reversed(dome)), u, v, d0, door_mat, 48)
        # stiffening ring on the door
        self.lathe([(R * 0.60, 0.060), (R * 0.66, 0.086), (R * 0.72, 0.082), (R * 0.76, 0.058)], u, v, d0, door_mat, 48)
        for s in (0.45, -0.45):   # hinge arms
            self.box(u + hinge_side * (R + w + 0.05), u + hinge_side * R * 0.55, v + s * R - 0.035, v + s * R + 0.035,
                     d0 + 0.02, d0 + 0.10, BARE, 0.01) if hinge_side > 0 else \
                self.box(u - R - w - 0.05, u - R * 0.55, v + s * R - 0.035, v + s * R + 0.035, d0 + 0.02, d0 + 0.10,
                         BARE, 0.01)
            cu = u + hinge_side * (R + w + 0.02)
            self.tube([(cu, v + s * R - 0.07, d0 + 0.07), (cu, v + s * R + 0.07, d0 + 0.07)], 0.035, DARK, sides=12)
        if wheel:
            wr = R * 0.36
            dz = d0 + 0.15
            ring_pts = [(u + wr * math.cos(2 * math.pi * k / 28), v + wr * math.sin(2 * math.pi * k / 28), dz)
                        for k in range(29)]
            self.tube(ring_pts[:-1] + [ring_pts[0]], 0.017, BARE, sides=10, caps=False)
            for k in range(4):
                a = math.pi / 4 + math.pi / 2 * k
                self.tube([(u, v, dz - 0.012), (u + wr * math.cos(a), v + wr * math.sin(a), dz)], 0.012, BARE, sides=8)
            self.lathe([(0, 0.07), (0.05, 0.07), (0.05, 0.125), (0.042, 0.165), (0.03, 0.172), (0, 0.172)], u, v, d0,
                       BARE, 16)

    def hatch_rect(self, u0, u1, v0, v1, d0, mat=GREEN, t=0.03, handle=True, hinges=True):
        self.box(u0, u1, v0, v1, d0 - 0.004, d0 + t, mat, 0.01)
        m = 0.05
        self.box(u0 + m, u1 - m, v0 + m, v1 - m, d0 + t - 0.004, d0 + t + 0.012, mat, 0.008)
        self.rivet_rect(u0 + m / 2, u1 - m / 2, v0 + m / 2, v1 - m / 2, d0 + t, spacing=0.11, r=0.009)
        if hinges:
            for f in (0.22, 0.78):
                vv = lerp(v0, v1, f)
                self.tube([(u0 - 0.004, vv - 0.05, d0 + t * 0.6), (u0 - 0.004, vv + 0.05, d0 + t * 0.6)], 0.018, BARE, sides=10)
                self.box(u0 - 0.002, u0 + 0.10, vv - 0.028, vv + 0.028, d0 + t - 0.003, d0 + t + 0.016, BARE, 0.005)
        if handle:
            self.handle(u1 - m - 0.06, (v0 + v1) / 2, d0 + t + 0.012, length=min(0.22, (v1 - v0) * 0.4))

    def junction_box(self, u0, u1, v0, v1, d0, t=0.06, mat=DARK, cables=()):
        """Conduit box with a lid; cables: list of [(u, v), ...] paths leaving it along the surface."""
        self.box(u0, u1, v0, v1, d0 - 0.004, d0 + t, mat, 0.01)
        self.plate(u0 + 0.015, u1 - 0.015, v0 + 0.015, v1 - 0.015, d0 + t, 0.008, mat, bolt_r=0.007, inset=0.022)
        for path in cables:
            pts = [(p[0], p[1], d0 + 0.02 if len(p) < 3 else p[2]) for p in path]
            self.tube(pts, 0.014, "Rubber_Black", sides=8)

    def grille(self, u0, u1, v0, v1, floor_d, bars=6, mat=BARE, r=0.012, vertical=True, top_d=-0.02):
        for k in range(bars):
            f = (k + 0.5) / bars
            if vertical:
                c = lerp(u0, u1, f)
                self.tube([(c, v0 - 0.01, top_d), (c, v1 + 0.01, top_d)], r, mat, sides=8)
            else:
                c = lerp(v0, v1, f)
                self.tube([(u0 - 0.01, c, top_d), (u1 + 0.01, c, top_d)], r, mat, sides=8)


class Block:
    """A relief box plus the Face helpers that decorate it."""

    def __init__(self, b, mn, mx, mat=DARK, ch=0.015, bevel=0.025):
        self.b = b
        self.mn, self.mx = V(mn), V(mx)
        self.mat = mat
        self.ch = ch
        self.bevel = bevel
        self.rec = {k: [] for k in hard.FACES}
        self.face_mat = {}
        self.edge_mat = {}
        self.wall_mat = None
        self.f = {k: Face(b, k, self.mn, self.mx, self.rec[k]) for k in hard.FACES}

    def __getitem__(self, key):
        return self.f[key]

    def build(self):
        return hard.relief_box(self.b, self.mn, self.mx, self.mat, self.rec, self.ch, self.wall_mat, self.face_mat,
                               self.edge_mat, self.bevel)
