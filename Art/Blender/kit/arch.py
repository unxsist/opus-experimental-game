"""Architectural parts shared by the building scripts: facade frames, recessed windows, doors,
shutters, wall anchors. All parts avoid coplanar overlaps (every embedded part is offset by at
least a centimeter) so nothing z-fights."""
import math

from mathutils import Vector

from . import core
from .core import V


class Facade:
    """Local facade coordinates: u to the right (seen from outside), v up, w out of the wall.
    w = 0 is the outer wall plane."""

    def __init__(self, origin, u_axis, v_axis=(0, 0, 1)):
        self.O = V(origin)
        self.U = V(u_axis).normalized()
        self.Vv = V(v_axis).normalized()
        self.N = self.U.cross(self.Vv).normalized()
        self.m = core.frame_matrix(self.U, self.Vv, self.N, self.O)

    def p(self, u, v, w=0.0):
        return self.O + self.U * u + self.Vv * v + self.N * w

    def box(self, b, u0, u1, v0, v1, w0, w1, mat, bevel=0.0):
        return b.box(V((min(u0, u1), min(v0, v1), min(w0, w1))),
                     V((max(u0, u1), max(v0, v1), max(w0, w1))), mat, m=self.m, bevel=bevel)

    def ring(self, b, outer, inner, w_front, depth, mat):
        """Rectangular frame: outer/inner = (u0, u1, v0, v1)."""
        ol = [(outer[0], outer[2]), (outer[1], outer[2]), (outer[1], outer[3]), (outer[0], outer[3])]
        il = [(inner[0], inner[2]), (inner[1], inner[2]), (inner[1], inner[3]), (inner[0], inner[3])]
        return b.slab(ol, [il], self.p(0, 0, w_front), self.U, self.Vv, depth, mat)

    def uframe(self, b, u0, u1, v0, v1, fw, e, w_front, depth, mat):
        """Door frame: two jambs and a head as one U-shaped slab (no member across the threshold).
        Jambs start 1 cm below v0 so their feet sit inside the wall, not on the reveal plane."""
        vb = v0 - 0.01
        poly = [(u0 - e, vb), (u0 + fw, vb), (u0 + fw, v1 - fw), (u1 - fw, v1 - fw), (u1 - fw, vb),
                (u1 + e, vb), (u1 + e, v1 + e), (u0 - e, v1 + e)]
        return b.slab(poly, [], self.p(0, 0, w_front), self.U, self.Vv, depth, mat)

    def wall(self, b, outline, holes, thickness, mat, mat_back=None, mat_reveal=None, rim_skip=None,
             w_front=0.0, rim=True):
        return b.slab(outline, holes, self.p(0, 0, w_front), self.U, self.Vv, thickness, mat,
                      mat_back=mat_back, mat_reveal=mat_reveal, rim_skip=rim_skip, rim=rim)

    def quad(self, b, u0, u1, v0, v1, w, mat):
        vs = b.verts([self.p(u0, v0, w), self.p(u1, v0, w), self.p(u1, v1, w), self.p(u0, v1, w)])
        f = b.face(vs, mat)
        f.normal_update()
        b.sharpen([f])
        b.uv_world([f])
        return [f]


def strip(b, fac, pts, below, above, w0, w1, mat):
    """One continuous band along an open polyline in facade (u, v) coords, extending `below` to the
    right of the travel direction and `above` to the left, mitred at every joint. Built as a single
    slab, so consecutive pieces never overlap (no z-fighting at the joints)."""
    P = [V((p[0], p[1], 0)) for p in pts]
    n = len(P)
    left = []
    for i in range(n):
        dirs = []
        if i > 0:
            dirs.append((P[i] - P[i - 1]).normalized())
        if i < n - 1:
            dirs.append((P[i + 1] - P[i]).normalized())
        nl = [V((-d.y, d.x, 0)) for d in dirs]
        m = (nl[0] + nl[-1]).normalized()
        scale = 1.0 / max(0.35, m.dot(nl[0]))
        left.append(m * scale)
    outer = [(P[i] - left[i] * below) for i in range(n)]
    inner = [(P[i] + left[i] * above) for i in range(n)]
    poly = [(p.x, p.y) for p in outer] + [(p.x, p.y) for p in reversed(inner)]
    area = sum(poly[i][0] * poly[(i + 1) % len(poly)][1] - poly[(i + 1) % len(poly)][0] * poly[i][1]
               for i in range(len(poly)))
    if area < 0:
        poly.reverse()
    return b.slab(poly, [], fac.p(0, 0, max(w0, w1)), fac.U, fac.Vv, abs(w1 - w0), mat)


def _bars(fac, b, u0, u1, v0, v1, cols, rows, w_front, depth, mat, bw=0.024):
    """Glazing bars inside an opening. Vertical bars are 3 mm deeper than horizontal ones so the
    crossings never share a plane."""
    for i in range(1, cols):
        u = u0 + (u1 - u0) * i / cols
        fac.box(b, u - bw / 2, u + bw / 2, v0 - 0.01, v1 + 0.01, w_front - depth, w_front, mat)
    for j in range(1, rows):
        v = v0 + (v1 - v0) * j / rows
        fac.box(b, u0 - 0.01, u1 + 0.01, v - bw / 2, v + bw / 2, w_front - depth + 0.003,
                w_front - 0.003, mat)


def window(b, fac, u0, u1, v0, v1, recess=0.1, cols=3, rows_top=2, rows_bot=2, style="sash",
           frame_mat="Wood_Painted_White", sill_mat="Plaster_White", lintel_mat="Plaster_White",
           glass="Window_Glass", sill=True, lintel=True, keystone=True, shutters=None,
           leaf_mat="Wood_Painted_Green", wall_t=0.3):
    """Recessed window in a hole (u0..u1, v0..v1) of a wall whose outer plane is w = 0.
    style: sash (two sliding sashes), fixed (bars in the frame), loft (two wooden leaves)."""
    e, fw = 0.014, 0.072
    fd = 0.11
    wf = -recess
    fac.ring(b, (u0 - e, u1 + e, v0 - e, v1 + e), (u0 + fw, u1 - fw, v0 + fw, v1 - fw), wf, fd, frame_mat)
    o = (u0 + fw, u1 - fw, v0 + fw, v1 - fw)
    if style == "sash":
        mid = o[2] + (o[3] - o[2]) * 0.5
        sw = 0.048
        # lower sash (front)
        lo = (o[0] - 0.008, o[1] + 0.008, o[2] - 0.008, mid + 0.022)
        lw = wf - 0.016
        fac.ring(b, lo, (lo[0] + sw, lo[1] - sw, lo[2] + sw * 1.4, lo[3] - sw * 0.8), lw, 0.042, frame_mat)
        li = (lo[0] + sw, lo[1] - sw, lo[2] + sw * 1.4, lo[3] - sw * 0.8)
        _bars(fac, b, li[0], li[1], li[2], li[3], cols, rows_bot, lw - 0.006, 0.03, frame_mat)
        fac.quad(b, li[0] - 0.01, li[1] + 0.01, li[2] - 0.01, li[3] + 0.01, lw - 0.024, glass)
        # upper sash (behind)
        up = (o[0] - 0.008, o[1] + 0.008, mid - 0.022, o[3] + 0.008)
        uw = wf - 0.062
        ui = (up[0] + sw, up[1] - sw, up[2] + sw * 0.8, up[3] - sw)
        fac.ring(b, up, ui, uw, 0.040, frame_mat)
        _bars(fac, b, ui[0], ui[1], ui[2], ui[3], cols, rows_top, uw - 0.006, 0.028, frame_mat)
        fac.quad(b, ui[0] - 0.01, ui[1] + 0.01, ui[2] - 0.01, ui[3] + 0.01, uw - 0.02, glass)
    elif style == "fixed":
        _bars(fac, b, o[0], o[1], o[2], o[3], cols, rows_top, wf - 0.02, 0.04, frame_mat)
        fac.quad(b, o[0] - 0.01, o[1] + 0.01, o[2] - 0.01, o[3] + 0.01, wf - 0.04, glass)
    elif style == "loft":
        # two vertical-board leaves with a cross brace, set back in the frame
        um = (o[0] + o[1]) / 2
        for a, c in ((o[0] - 0.008, um - 0.004), (um + 0.004, o[1] + 0.008)):
            fac.box(b, a, c, o[2] - 0.008, o[3] + 0.008, wf - 0.065, wf - 0.02, leaf_mat)
            fac.box(b, a + 0.05, c - 0.05, o[2] + 0.06, o[2] + 0.15, wf - 0.02, wf - 0.005, leaf_mat)
            fac.box(b, a + 0.05, c - 0.05, o[3] - 0.15, o[3] - 0.06, wf - 0.02, wf - 0.005, leaf_mat)
    if sill:
        fac.box(b, u0 - 0.07, u1 + 0.07, v0 - 0.09, v0 + 0.03, wf - 0.02, 0.055, sill_mat)
    if lintel:
        fac.box(b, u0 - 0.10, u1 + 0.10, v1 - 0.02, v1 + 0.17, -0.16, 0.02, lintel_mat)
        if keystone:
            uc = (u0 + u1) / 2
            fac.box(b, uc - 0.1, uc + 0.1, v1 - 0.045, v1 + 0.23, -0.12, 0.034, lintel_mat)
    if shutters:
        sw_ = (u1 - u0) / 2 * shutters
        for a, c in ((u0 - 0.035 - sw_, u0 - 0.035), (u1 + 0.035, u1 + 0.035 + sw_)):
            fac.box(b, a, c, v0 + 0.02, v1 - 0.02, 0.028, 0.068, leaf_mat)
            hgt = (v1 - v0 - 0.04)
            for k in range(2):
                pv0 = v0 + 0.02 + 0.08 + k * hgt / 2
                pv1 = v0 + 0.02 + (k + 1) * hgt / 2 - 0.04
                fac.box(b, a + 0.07, c - 0.07, pv0, pv1, 0.06, 0.08, leaf_mat)
            # hinges
            for hv in (v0 + 0.25, v1 - 0.25):
                hu = c if a < u0 else a
                fac.box(b, hu - 0.12, hu + 0.12, hv - 0.02, hv + 0.02, 0.066, 0.074, "Metal_Painted_Black")


def door(b, fac, u0, u1, v0, v1, transom=0.55, recess=0.12, leaf_mat="Wood_Painted_Green",
         frame_mat="Wood_Painted_White", glass="Window_Glass", lintel_mat="Plaster_White",
         lintel=True, panels=True, keystone=True):
    """Front door with a glazed transom (bovenlicht). Hole (u0..u1, v0..v1)."""
    e, fw = 0.014, 0.08
    wf = -recess
    fac.uframe(b, u0, u1, v0, v1, fw, e, wf, 0.12, frame_mat)
    o = (u0 + fw, u1 - fw, v0, v1 - fw)
    tb = o[3] - transom
    # transom bar (kalf)
    fac.box(b, o[0] - 0.01, o[1] + 0.01, tb - 0.1, tb, wf - 0.115, wf + 0.012, frame_mat)
    # transom glazing with radiating-ish bars (simple 3 x 1)
    _bars(fac, b, o[0], o[1], tb, o[3], 3, 1, wf - 0.02, 0.04, frame_mat)
    fac.quad(b, o[0] - 0.01, o[1] + 0.01, tb - 0.01, o[3] + 0.01, wf - 0.04, glass)
    # leaf
    lv1 = tb - 0.1
    lw = wf - 0.035
    fac.box(b, o[0] - 0.008, o[1] + 0.008, o[2] + 0.004, lv1 + 0.008, lw - 0.05, lw, leaf_mat)
    if panels:
        gu = (o[1] - o[0])
        h = lv1 - o[2]
        for (a, c) in ((0.06, 0.40), (0.46, 0.94)):
            for (ua, ub) in ((0.1, 0.47), (0.53, 0.9)):
                fac.box(b, o[0] + gu * ua, o[0] + gu * ub, o[2] + h * a, o[2] + h * c, lw - 0.01, lw + 0.012,
                        leaf_mat)
    # hardware: knob, letter plate, kick plate
    uk = o[1] - 0.09 if (u0 + u1) / 2 > 0 else o[0] + 0.09
    km = core.Matrix.Translation(fac.p(uk, o[2] + 1.0, lw + 0.012)) @ fac.m.to_3x3().to_4x4()
    b.lathe([(0.0, 0.0), (0.02, 0.0), (0.012, 0.03), (0.03, 0.05), (0.028, 0.065), (0.0, 0.07)],
            "Metal_Chrome", segments=14, m=km)
    uc = (o[0] + o[1]) / 2
    fac.box(b, uc - 0.16, uc + 0.16, o[2] + 0.88, o[2] + 0.94, lw + 0.01, lw + 0.02, "Metal_Chrome")
    if lintel:
        fac.box(b, u0 - 0.10, u1 + 0.10, v1 - 0.02, v1 + 0.17, -0.16, 0.02, lintel_mat)
        if keystone:
            fac.box(b, uc - 0.1, uc + 0.1, v1 - 0.045, v1 + 0.23, -0.12, 0.034, lintel_mat)


def wall_anchor(b, fac, u, v, size=0.75, mat="Metal_Painted_Black", kind="bar"):
    """Wrought iron wall anchor (muuranker): a flat vertical bar with forked, curled ends and a
    square plate over the bolt. Bold enough to read from the street."""
    h = size / 2
    fac.box(b, u - 0.028, u + 0.028, v - h + 0.06, v + h - 0.06, 0.004, 0.026, mat)
    for sgn in (-1, 1):
        end = v + sgn * (h - 0.06)
        for side in (-1, 1):
            pts = []
            for i in range(8):
                a = i / 7 * math.pi * 1.25
                r = 0.055
                pts.append(fac.p(u + side * (r - r * math.cos(a)), end + sgn * r * math.sin(a), 0.015))
            b.tube(pts[1:], 0.012, mat, sides=6, caps=False)
    fac.box(b, u - 0.05, u + 0.05, v - 0.05, v + 0.05, 0.0, 0.035, mat)
