"""Westland Venlo glasshouse kit. Every glass pane is its own closed 4 mm slab (one mesh island)
so Unreal can fracture or detach panes individually.

greenhouse_module      repeating bay, 4 m along X (gutter direction) x 8 m along Y (trellis span):
                       two 4 m Venlo roof spans, gutters at 5.0 m, ridges ~5.85 m, 22 deg pitch,
                       open roof vents, lattice girder, heating rails, assimilation lamps.
                       Owns the column, girder and gutter on its -X and -Y edges: tile at a 4 m
                       pitch along X and 8 m along Y with no duplicated geometry.
greenhouse_wall        4 m glazed side wall for a +-Y perimeter (under a gutter).
greenhouse_wall_end    8 m glazed gable end wall for a +-X perimeter (two roof gables).
greenhouse_edge        4 m gutter + column that closes the +Y perimeter of a block.
"""
import math
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from mathutils import Matrix, Vector  # noqa: E402

from kit import arch, core, preview  # noqa: E402
from kit.core import V, lerp  # noqa: E402

MX, MY = 4.0, 8.0           # module size
SPAN = 4.0
HG = 5.0                    # top of gutter
PITCH = math.radians(22)
RISE = (SPAN / 2) * math.tan(PITCH)
STEEL = "Metal_Galvanized"
ALU = "Metal_Galvanized"
GLASS = "Greenhouse_Glass"
PANE_T = 0.004
SQ = [(1, 1), (-1, 1), (-1, -1), (1, -1)]


def beam(b, p0, p1, w, h, mat, up=(0, 0, 1), caps=True):
    b.tube([V(p0), V(p1)], 1.0, mat, sides=4, profile=SQ, up=V(up), scale_xy=[(h / 2, w / 2)] * 2, caps=caps)


def pane(b, corners, normal, t=PANE_T):
    """Closed thin glass slab from 4 coplanar corners (CCW seen from the normal side)."""
    n = V(normal).normalized()
    corners = [V(c) for c in corners]
    if (corners[1] - corners[0]).cross(corners[2] - corners[0]).dot(n) < 0:
        corners.reverse()
    top = b.verts([V(c) + n * t for c in corners])
    bot = b.verts([V(c) for c in corners])
    faces = [b.face(top, GLASS), b.face(list(reversed(bot)), GLASS)]
    for i in range(4):
        j = (i + 1) % 4
        faces.append(b.face([bot[i], bot[j], top[j], top[i]], GLASS))
    for f in faces:
        f.normal_update()
    b.sharpen(faces)
    b.uv_world(faces)
    return faces


def gutter(b, x0, x1, y):
    """Venlo gutter: a closed U-channel along X with its top at HG."""
    prof = [(-0.16, HG), (-0.16, HG - 0.22), (0.16, HG - 0.22), (0.16, HG), (0.12, HG), (0.12, HG - 0.17),
            (-0.12, HG - 0.17), (-0.12, HG)]
    poly = [(y + p[0], p[1]) for p in prof]
    area = sum(poly[i][0] * poly[(i + 1) % 8][1] - poly[(i + 1) % 8][0] * poly[i][1] for i in range(8))
    if area < 0:
        poly.reverse()
    m = core.frame_matrix((0, 1, 0), (0, 0, 1), (1, 0, 0))
    b.prism(poly, x0, x1, ALU, m=m, cap0=False, cap1=False)


def column(b, x, y, top=HG - 0.21):
    b.box(V((x - 0.06, y - 0.06, 0.006)), V((x + 0.06, y + 0.06, top)), STEEL)
    b.box(V((x - 0.15, y - 0.15, 0.0)), V((x + 0.15, y + 0.15, 0.012)), STEEL)


def girder(b, x, y0, y1):
    """Lattice trellis girder along Y under the gutters."""
    zt, zb = HG - 0.24, HG - 0.84
    beam(b, (x, y0, zt), (x, y1, zt), 0.07, 0.05, STEEL, caps=False)
    beam(b, (x, y0 + 0.3, zb), (x, y1 - 0.3, zb), 0.06, 0.05, STEEL)
    n = int(round((y1 - y0) / 0.6))
    for i in range(n):
        ya = lerp(y0 + 0.3, y1 - 0.3, i / n)
        yb = lerp(y0 + 0.3, y1 - 0.3, (i + 1) / n)
        if i % 2 == 0:
            beam(b, (x, ya, zb + 0.02), (x, yb, zt - 0.02), 0.04, 0.03, STEEL, up=(1, 0, 0))
        else:
            beam(b, (x, ya, zt - 0.02), (x, yb, zb + 0.02), 0.04, 0.03, STEEL, up=(1, 0, 0))
    beam(b, (x, y0 + 0.05, zt - 0.02), (x, y0 + 0.3, zb + 0.02), 0.04, 0.03, STEEL, up=(1, 0, 0))
    beam(b, (x, y1 - 0.05, zt - 0.02), (x, y1 - 0.3, zb + 0.02), 0.04, 0.03, STEEL, up=(1, 0, 0))


def roof_span(b, x0, x1, yc, vents=True):
    """One Venlo roof span (two slopes) between gutters at yc-2 and yc+2, ridge along X."""
    ridge_z = HG + RISE
    yg = SPAN / 2 - 0.12          # where the glass meets the gutter lip
    nb = int(round((x1 - x0) / 1.0))
    # ridge bar
    beam(b, (x0, yc, ridge_z - 0.02), (x1, yc, ridge_z - 0.02), 0.08, 0.09, ALU, caps=False)
    for sgn in (1, -1):
        n = V((0, sgn * math.sin(PITCH), math.cos(PITCH)))
        down = V((0, sgn * math.cos(PITCH), -math.sin(PITCH)))   # from ridge toward gutter
        r0 = V((0, yc, ridge_z))
        L = yg / math.cos(PITCH)
        # glazing bars along the slope (own the -X one of each pane)
        for i in range(nb):
            x = x0 + i * 1.0
            a = r0 + V((x, 0, 0))
            c = a + down * L
            beam(b, a + n * -0.02, c + n * -0.02, 0.05, 0.06, ALU, up=tuple(n))
        # panes
        for i in range(nb):
            xa, xc = x0 + i * 1.0 + 0.03, x0 + (i + 1) * 1.0 - 0.03
            p_top = r0 + down * 0.05 + n * 0.012
            p_bot = r0 + down * (L - 0.02) + n * 0.012
            corners = [V((xa, p_bot.y, p_bot.z)), V((xc, p_bot.y, p_bot.z)), V((xc, p_top.y, p_top.z)),
                       V((xa, p_top.y, p_top.z))]
            vent = vents and sgn > 0 and i == 1
            if vent:
                # hinged at the ridge, opened 20 degrees: frame and pane rotate together
                ang = math.radians(20)
                axis_p = r0 + n * 0.03
                rot = Matrix.Translation(axis_p) @ Matrix.Rotation(ang * sgn, 4, "X") @ \
                    Matrix.Translation(-axis_p)
                corners = [rot @ c for c in corners]
                nn = (rot.to_3x3() @ n).normalized()
                f0 = len(b.bm.faces)
                fr = arch.Facade(corners[0] - nn * 0.012, (1, 0, 0) if sgn > 0 else (-1, 0, 0),
                                 ((corners[3] - corners[0]).normalized()))
                if fr.N.dot(nn) < 0:
                    fr = arch.Facade(corners[1] - nn * 0.012, (-1, 0, 0) if sgn > 0 else (1, 0, 0),
                                     ((corners[2] - corners[1]).normalized()))
                Lv = (corners[3] - corners[0]).length
                fr.ring(b, (-0.02, (xc - xa) + 0.02, -0.02, Lv + 0.02), (0.03, (xc - xa) - 0.03, 0.03, Lv - 0.03),
                        0.04, 0.05, ALU)
                pane(b, corners, nn)
                # opener arm (rack) down to the truss
                b.tube([corners[0].lerp(corners[1], 0.5) - nn * 0.01,
                        V(((xa + xc) / 2, corners[0].y - sgn * 0.25, corners[0].z - 0.45))], 0.012, STEEL,
                       sides=6)
            else:
                pane(b, corners, n)


def heating_rails(b, x0, x1, ys):
    for y in ys:
        for dy in (-0.27, 0.27):
            b.tube([V((x0, y + dy, 0.12)), V((x1, y + dy, 0.12))], 0.026, "Metal_Painted_Black", sides=8,
                   caps=False)
        for x in (x0 + 0.5, x0 + 2.5):
            b.box(V((x - 0.04, y - 0.35, 0.0)), V((x + 0.04, y + 0.35, 0.1)), STEEL)


def lamp(b, x, y, z):
    b.box(V((x - 0.28, y - 0.11, z)), V((x + 0.28, y + 0.11, z + 0.13)), "Plastic_White", bevel=0.02)
    b.box(V((x - 0.24, y - 0.09, z - 0.015)), V((x + 0.24, y + 0.09, z + 0.005)), "Window_Glass")
    b.tube([V((x, y, z + 0.13)), V((x, y, HG - 0.84))], 0.006, STEEL, sides=4)


def build_module(name):
    b = core.Builder(name)
    x0, x1 = -MX / 2, MX / 2
    for yc in (-MY / 4, MY / 4):
        roof_span(b, x0, x1, yc)
    gutter(b, x0, x1, -MY / 2)
    gutter(b, x0, x1, 0.0)
    column(b, x0, -MY / 2)
    girder(b, x0, -MY / 2, MY / 2)
    heating_rails(b, x0, x1, [-3.2, -1.6, 0.0, 1.6, 3.2])
    for y in (-MY / 4, MY / 4):
        lamp(b, 0.0, y, HG - 1.25)
        b.tube([V((x0, y, HG - 0.84)), V((x1, y, HG - 0.84))], 0.005, STEEL, sides=4, caps=False)
    obj = core.finalize(b, sharp_angle=40.0, recenter=False)
    return obj


def wall_panes(b, x0, x1, y, zs, normal_sgn):
    """Glazed wall along X at y: kick plate, mullions (own -X), transoms, panes."""
    b.box(V((x0 + 0.001, y - 0.06, 0.0)), V((x1 - 0.001, y + 0.06, 0.5)), "Mortar")
    n = V((0, normal_sgn, 0))
    nb = int(round((x1 - x0) / 1.0))
    for i in range(nb):
        x = x0 + i * 1.0
        beam(b, (x, y, 0.5), (x, y, zs[-1]), 0.05, 0.07, ALU, up=(0, 1, 0))
    for z in zs:
        beam(b, (x0, y, z), (x1, y, z), 0.05, 0.06, ALU, up=(0, 1, 0), caps=False)
    for i in range(nb):
        for k in range(len(zs) - 1):
            xa, xc = x0 + i + 0.03, x0 + i + 1 - 0.03
            za, zc = zs[k] + 0.03, zs[k + 1] - 0.03
            if normal_sgn > 0:
                cs = [V((xc, y + 0.004, za)), V((xa, y + 0.004, za)), V((xa, y + 0.004, zc)), V((xc, y + 0.004, zc))]
            else:
                cs = [V((xa, y - 0.004, za)), V((xc, y - 0.004, za)), V((xc, y - 0.004, zc)), V((xa, y - 0.004, zc))]
            pane(b, cs, n)


def build_wall(name):
    b = core.Builder(name)
    wall_panes(b, -MX / 2, MX / 2, 0.1, [0.5, 2.75, HG - 0.24], 1)
    return core.finalize(b, sharp_angle=40.0, recenter=False)


def build_wall_end(name):
    """Gable end along Y at x = 0, facing +X, for the two 4 m roof spans of a module."""
    b = core.Builder(name)
    y0, y1 = -MY / 2, MY / 2
    b.box(V((-0.06, y0 + 0.001, 0.002)), V((0.06, y1 - 0.001, 0.5)), "Mortar")
    zs = [0.5, 2.75, HG - 0.24]
    for yc in (-MY / 4, MY / 4):
        # gable top edge bars
        for sgn in (1, -1):
            beam(b, (0, yc + sgn * SPAN / 2, HG - 0.24), (0, yc, HG + RISE - 0.04), 0.05, 0.07, ALU,
                 up=(1, 0, 0))
    for y in [y0 + i for i in range(8)]:
        top = HG - 0.24 + RISE * (1 - abs(((y - y0) % SPAN) - SPAN / 2) / (SPAN / 2))
        beam(b, (0, y, 0.5), (0, y, top), 0.05, 0.07, ALU, up=(1, 0, 0))
    for z in zs[:-1]:
        beam(b, (0, y0, z), (0, y1, z), 0.05, 0.06, ALU, up=(1, 0, 0), caps=False)
    beam(b, (0, y0, HG - 0.24), (0, y1, HG - 0.24), 0.07, 0.08, STEEL, up=(1, 0, 0), caps=False)
    n = V((1, 0, 0))

    def gable_top(y):
        yy = (y - y0) % SPAN
        return HG - 0.24 + RISE * (1 - abs(yy - SPAN / 2) / (SPAN / 2))

    for i in range(8):
        ya, yc_ = y0 + i + 0.03, y0 + i + 1 - 0.03
        for k in range(2):
            za, zc = zs[k] + 0.03, zs[k + 1] - 0.03
            pane(b, [V((0.004, ya, za)), V((0.004, yc_, za)), V((0.004, yc_, zc)), V((0.004, ya, zc))], n)
        # gable pane: quad up to the sloped edge
        za = HG - 0.24 + 0.03
        ta, tc = gable_top(ya) - 0.04, gable_top(yc_) - 0.04
        if max(ta, tc) - za > 0.05:
            pane(b, [V((0.004, ya, za)), V((0.004, yc_, za)), V((0.004, yc_, max(tc, za + 0.01))),
                     V((0.004, ya, max(ta, za + 0.01)))], n)
    for y in (y0, 0.0):
        column(b, 0.0, y)
    obj = core.finalize(b, sharp_angle=40.0, recenter=False)
    obj.data.transform(Matrix.Translation(V((0.1, 0, 0))))   # sit outside the girder line
    return obj


def build_edge(name):
    b = core.Builder(name)
    gutter(b, -MX / 2, MX / 2, 0.0)
    column(b, -MX / 2, 0.0)
    return core.finalize(b, sharp_angle=40.0, recenter=False)


def main():
    args = core.parse_args()
    core.reset_scene()
    objs = {}
    specs = [
        ("greenhouse_module", build_module, 2600.0, 5000.0,
         "Repeating Venlo bay. Owns -X/-Y column, girder and gutter: tile 4 m along X, 8 m along Y. "
         "Origin at the bay center on the ground. Panes are separate closed slabs."),
        ("greenhouse_wall", build_wall, 260.0, 1500.0,
         "4 m glazed side wall under a gutter for a +-Y perimeter, origin at its base center."),
        ("greenhouse_wall_end", build_wall_end, 700.0, 2500.0,
         "8 m gable end wall for a +-X perimeter (two roof gables), includes columns at -Y and middle."),
        ("greenhouse_edge", build_edge, 180.0, 1500.0,
         "4 m gutter + column (at -X) closing the +Y perimeter of a block."),
    ]
    for name, fn, mass, anchor, notes in specs:
        if not core.wanted(args, name):
            continue
        obj = fn(name)
        core.ship(obj, args, "building", mass, anchor, notes)
        objs[name] = obj
    if not args.no_preview and len(objs) == len(specs):
        import bpy
        inst = []

        def put(src, x, y, rz=0.0):
            o = bpy.data.objects.new("gh", src.data)
            o.location = (x, y, 0)
            o.rotation_euler = (0, 0, rz)
            bpy.context.scene.collection.objects.link(o)
            inst.append(o)

        nx, ny = 4, 2
        for i in range(nx):
            for j in range(ny):
                put(objs["greenhouse_module"], i * MX, j * MY)
        for i in range(nx):
            put(objs["greenhouse_wall"], i * MX, -MY / 2, math.pi)
            put(objs["greenhouse_wall"], i * MX, (ny - 0.5) * MY)
            put(objs["greenhouse_edge"], i * MX, (ny - 0.5) * MY)
        for j in range(ny):
            put(objs["greenhouse_wall_end"], (nx - 0.5) * MX, j * MY)
            put(objs["greenhouse_wall_end"], -MX / 2, j * MY, math.pi)
        preview.standard(inst, args, "greenhouse_block", az=-35.0, el=14.0, lens=35.0,
                         extra_views=[dict(suffix="inside", az=-20.0, el=8.0, lens=24.0,
                                           target=V((4.0, 4.0, 3.0)), dist=7.0)])
        for o in inst:
            bpy.data.objects.remove(o)
        preview.standard([objs["greenhouse_module"]], args, "greenhouse_module", az=-35.0, el=20.0, lens=35.0)


if __name__ == "__main__":
    main()
