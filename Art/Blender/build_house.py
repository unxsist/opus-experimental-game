"""Dutch terraced canal house (grachtenpand), three gable variants:
house_gable_step (trapgevel), house_gable_neck (halsgevel), house_gable_bell (klokgevel).

5.6 m wide party-wall module (side faces exactly at y = +-2.8 so houses tile in a row),
9.6 m deep, three floors plus attic, street facade facing +X. Recessed white sash windows,
stone lintels and sills, raised stoop, hoist beam, wall anchors, saddle roof with box gutters
on the party walls, chimney. Simple interior (floors, plaster walls) behind the glass.
"""
import math
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from mathutils import Matrix, Vector  # noqa: E402

from kit import arch, core, preview  # noqa: E402
from kit.core import V, lerp, smoothstep  # noqa: E402

W = 5.6
D = 9.6
T = 0.3
EAVE = 9.7
PITCH = math.radians(57)
GUT = 0.14                       # box gutter width on each party wall
Y_E = W / 2 - GUT                # where the roof surface meets the gutter
Z_E = EAVE + 0.10
RIDGE = Z_E + Y_E * math.tan(PITCH)
ROOF_T = 0.2
FLOORS = (0.3, 3.6, 6.8, EAVE)


def roof_z(u):
    """Height of the roof top surface at lateral position u."""
    return Z_E + (Y_E - min(abs(u), Y_E)) * math.tan(PITCH)


# ----------------------------------------------------------------------------------------------
# Gable outlines: list of (u, v) from the right eave corner over the top to the left corner.
# ----------------------------------------------------------------------------------------------
def gable_step():
    n = 5
    top_hw = 0.58
    run = (W / 2 - top_hw) / n
    right = []
    steps = []
    for k in range(n):
        u_out = W / 2 - k * run
        u_in = W / 2 - (k + 1) * run
        z = roof_z(u_in) + 0.42
        right.append((u_out, z))
        right.append((u_in, z))
        steps.append((u_in, u_out, z))
    z_top = roof_z(0) + 0.95
    right.append((top_hw, z_top))
    outline = [(W / 2, EAVE)] + right + [(-u, z) for (u, z) in reversed(right)] + [(-W / 2, EAVE)]
    # remove the duplicate start points and consecutive duplicates
    clean = []
    for p in outline:
        if not clean or (abs(p[0] - clean[-1][0]) > 1e-6 or abs(p[1] - clean[-1][1]) > 1e-6):
            clean.append(p)
    return clean, dict(steps=steps, top=(top_hw, z_top))


def gable_neck():
    g = 1.3
    z_neck = roof_z(g) + 0.2
    z_top = 14.65
    shoulder = []
    # sloped shoulder from the eave corner up to the neck, kept above the roof line
    for i in range(7):
        u = lerp(W / 2, g, i / 6)
        shoulder.append((u, roof_z(u) + 0.2 if u < Y_E else EAVE + 0.2))
    right = [(W / 2, EAVE + 0.2)] + shoulder[1:] + [(g, z_top)]
    outline = right + [(-u, z) for (u, z) in reversed(right)]
    return outline, dict(g=g, z_top=z_top)


def gable_bell():
    p0, p1, p2, p3 = V((2.55, EAVE + 0.3, 0)), V((1.45, EAVE + 0.9, 0)), V((1.95, 13.75, 0)), V((0.92, 14.35, 0))
    curve = core.bezier_points(p0, p1, p2, p3, 22)
    pts = []
    for p in curve:
        pts.append((p.x, max(p.y, roof_z(p.x) + 0.22)))
    # segmental arch on top
    arch_pts = []
    for i in range(1, 10):
        a = math.pi * i / 10
        arch_pts.append((0.92 * math.cos(a), 14.35 + 0.42 * math.sin(a)))
    right = [(W / 2, EAVE + 0.3)] + pts
    top = [p for p in arch_pts if p[0] > 0]
    mid = [p for p in arch_pts if abs(p[0]) < 1e-9]
    outline = right + top + mid + [(-u, z) for (u, z) in reversed(top)] + [(-u, z) for (u, z) in reversed(right)]
    return outline, dict(curve=pts, arch=arch_pts)


VARIANTS = {
    "house_gable_step": dict(gable=gable_step, brick="Brick_Red", roof="RoofTile_Orange",
                             door="Wood_Painted_Green", shutter="Wood_Painted_Green", door_side=1),
    "house_gable_neck": dict(gable=gable_neck, brick="Brick_Dark", roof="RoofTile_Black",
                             door="Wood_Painted_Black", shutter="Wood_Painted_Black", door_side=-1),
    "house_gable_bell": dict(gable=gable_bell, brick="Brick_Red", roof="RoofTile_Orange",
                             door="Wood_Painted_Green", shutter="Wood_Painted_Green", door_side=1),
}


def seg_box(b, fac, a, c, below, above, w0, w1, mat):
    """Box along the facade segment a->c (in u,v), extending `below`/`above` perpendicular."""
    a, c = V((a[0], a[1], 0)), V((c[0], c[1], 0))
    t = (c - a).normalized()
    n = V((-t.y, t.x, 0))
    pts = []
    for (s, k) in ((0, -below), (1, -below), (1, above), (0, above)):
        q = a.lerp(c, s) + n * k
        pts.append(q)
    corners = []
    for w in (w0, w1):
        for q in pts:
            corners.append(fac.p(q.x, q.y, w))
    vs = b.verts(corners)
    idx = [(0, 1, 2, 3), (7, 6, 5, 4), (0, 4, 5, 1), (1, 5, 6, 2), (2, 6, 7, 3), (3, 7, 4, 0)]
    faces = []
    for q in idx:
        f = b.face([vs[i] for i in q], mat)
        faces.append(f)
    import bmesh
    bmesh.ops.recalc_face_normals(b.bm, faces=faces)
    for f in faces:
        f.normal_update()
    b.sharpen(faces)
    b.uv_world(faces)
    return faces


def dormer(b, xc, sgn, roof_mat, hw=0.72, h=1.42, y_f=1.95):
    """Box dormer with a white timber front and zinc roof, sitting on the slope facing sgn*Y."""
    zr = roof_z(y_f)
    zt = zr + h
    y_b = Y_E - (zt - Z_E) / math.tan(PITCH)
    fac = arch.Facade((xc, sgn * y_f, 0), (-sgn, 0, 0))
    hole = [(-hw + 0.14, zr + 0.18), (hw - 0.14, zr + 0.18), (hw - 0.14, zt - 0.16), (-hw + 0.14, zt - 0.16)]
    fac.wall(b, [(-hw, zr - 0.1), (hw, zr - 0.1), (hw, zt), (-hw, zt)], [hole], 0.1, "Wood_Painted_White",
             mat_back="Wood_Painted_White")
    arch.window(b, fac, -hw + 0.14, hw - 0.14, zr + 0.18, zt - 0.16, recess=0.03, cols=2, rows_top=1,
                rows_bot=2, sill=False, lintel=False)
    for sx in (-1, 1):
        x = xc + sx * hw
        tri = [(sgn * y_f, zr - 0.1), (sgn * y_f, zt), (sgn * (y_b - 0.06), zt)]
        # plane x = const, u along -sgn*... keep CCW seen from outside (+sx)
        u_axis = V((0, -sx, 0)) if True else None
        poly = [(-sx * y, z) for (y, z) in tri]
        area = sum(poly[i][0] * poly[(i + 1) % 3][1] - poly[(i + 1) % 3][0] * poly[i][1] for i in range(3))
        if area < 0:
            poly.reverse()
        b.slab(poly, [], V((x, 0, 0)), u_axis, V((0, 0, 1)), 0.06, "Wood_Painted_White")
    # zinc roof with a white fascia
    y0, y1 = sorted((sgn * (y_b - 0.12), sgn * (y_f + 0.12)))
    b.box(V((xc - hw - 0.1, y0, zt)), V((xc + hw + 0.1, y1, zt + 0.1)), "Metal_Galvanized")
    yf0, yf1 = sorted((sgn * (y_f + 0.12), sgn * (y_f + 0.15)))
    b.box(V((xc - hw - 0.11, yf0, zt - 0.08)), V((xc + hw + 0.11, yf1, zt + 0.12)), "Wood_Painted_White")


def roof_window(b, xc, sgn, w=0.78, h=1.0, y_c=1.55):
    """Flush roof window (dakraam) lying on the slope facing sgn*Y."""
    n = V((0, sgn * math.sin(PITCH), math.cos(PITCH)))
    up = V((0, -sgn * math.cos(PITCH), math.sin(PITCH)))
    c = V((xc, sgn * y_c, roof_z(y_c)))
    ua = V((1, 0, 0)) if sgn < 0 else V((-1, 0, 0))
    fac = arch.Facade(c + n * 0.07, ua, up)
    fac.ring(b, (-w / 2, w / 2, -h / 2, h / 2), (-w / 2 + 0.07, w / 2 - 0.07, -h / 2 + 0.07, h / 2 - 0.07),
             0.0, 0.12, "Metal_Painted_Black")
    fac.quad(b, -w / 2 + 0.06, w / 2 - 0.06, -h / 2 + 0.06, h / 2 - 0.06, -0.025, "Window_Glass")


def build(name, cfg):
    b = core.Builder(name)
    brick = cfg["brick"]
    trim = "Plaster_White"
    front = arch.Facade((D / 2, 0, 0), (0, 1, 0))
    back = arch.Facade((-D / 2, 0, 0), (0, -1, 0))
    ds = cfg["door_side"]

    # --- openings on the street facade ----------------------------------------------------------
    door_u = (0.72, 1.82) if ds > 0 else (-1.82, -0.72)
    gw_u = (-1.92, -0.48) if ds > 0 else (0.48, 1.92)
    win1 = [(-1.83, -0.68), (0.68, 1.83)]
    holes = [[(door_u[0], FLOORS[0]), (door_u[1], FLOORS[0]), (door_u[1], 3.3), (door_u[0], 3.3)],
             [(gw_u[0], 1.05), (gw_u[1], 1.05), (gw_u[1], 3.25), (gw_u[0], 3.25)]]
    for (a, c) in win1:
        holes.append([(a, 4.05), (c, 4.05), (c, 6.4), (a, 6.4)])
        holes.append([(a, 7.15), (c, 7.15), (c, 9.2), (a, 9.2)])
    outline_lo = [(-W / 2, 0.0), (W / 2, 0.0), (W / 2, EAVE), (-W / 2, EAVE)]
    front.wall(b, outline_lo, holes, T, brick, mat_back=trim, mat_reveal=brick, rim_skip={2})

    # --- gable ----------------------------------------------------------------------------------
    outline_g, info = cfg["gable"]()
    gable_poly = [(-W / 2, EAVE), (W / 2, EAVE)] + outline_g[1:-1] if outline_g[0][1] == EAVE else \
        [(-W / 2, EAVE), (W / 2, EAVE)] + outline_g
    gholes = []
    gwin = [(-1.05, -0.3, 10.1, 11.45), (0.3, 1.05, 10.1, 11.45)]
    loft = (-0.45, 0.45, 11.95, 13.35)
    for (a, c, v0, v1) in gwin:
        gholes.append([(a, v0), (c, v0), (c, v1), (a, v1)])
    gholes.append([(loft[0], loft[2]), (loft[1], loft[2]), (loft[1], loft[3]), (loft[0], loft[3])])
    front.wall(b, gable_poly, gholes, T, brick, mat_back=brick, mat_reveal=brick, rim_skip={0})

    # --- windows, door, stoop ---------------------------------------------------------------------
    arch.door(b, front, door_u[0], door_u[1], FLOORS[0], 3.3, transom=0.6, leaf_mat=cfg["door"])
    arch.window(b, front, gw_u[0], gw_u[1], 1.05, 3.25, cols=3, rows_top=2, rows_bot=2,
                shutters=1.0, leaf_mat=cfg["shutter"])
    for (a, c) in win1:
        arch.window(b, front, a, c, 4.05, 6.4, cols=3, rows_top=3, rows_bot=3)
        arch.window(b, front, a, c, 7.15, 9.2, cols=3, rows_top=2, rows_bot=3, keystone=False)
    for (a, c, v0, v1) in gwin:
        arch.window(b, front, a, c, v0, v1, cols=2, rows_top=2, rows_bot=2, keystone=False)
    arch.window(b, front, loft[0], loft[1], loft[2], loft[3], style="loft", leaf_mat=cfg["door"],
                keystone=False)
    # stoop: two sandstone steps in front of the door
    front.box(b, door_u[0] - 0.12, door_u[1] + 0.12, 0.0, 0.15, -0.02, 0.62, trim)
    front.box(b, door_u[0] - 0.10, door_u[1] + 0.10, 0.05, 0.29, -0.02, 0.34, trim)
    # plinth (dark brick base), split around the door
    pl_l = (-W / 2, door_u[0] - 0.015) if ds > 0 else (door_u[1] + 0.015, W / 2)
    pl_r = (door_u[1] + 0.015, W / 2) if ds > 0 else (-W / 2, door_u[0] - 0.015)
    for (a, c) in (pl_l, pl_r):
        front.box(b, a, c, 0.003, 0.62, -0.05, 0.035, "Brick_Dark" if brick != "Brick_Dark" else "Mortar")
    # string course between ground and first floor and at the eave line
    front.box(b, -W / 2, W / 2, 3.6, 3.72, -0.05, 0.05, trim)
    # wall anchors at the floor beams
    for v in (6.78, 9.45):
        for u in (-2.45, 2.45):
            arch.wall_anchor(b, front, u, v, size=0.8)

    # --- variant ornaments ---------------------------------------------------------------------
    if cfg["gable"] is gable_step:
        for (u_in, u_out, z) in info["steps"]:
            for sgn in (1, -1):
                a, c = sorted((sgn * (u_in - 0.04), sgn * min(u_out + 0.06, W / 2)))
                front.box(b, a, c, z - 0.0, z + 0.09, -T - 0.05, 0.06, trim)
        thw, zt = info["top"]
        front.box(b, -thw - 0.06, thw + 0.06, zt, zt + 0.1, -T - 0.05, 0.06, trim)
        # finial on the top step
        fm = Matrix.Translation(front.p(0, zt + 0.1, -T / 2))
        b.lathe([(0.0, 0.0), (0.16, 0.0), (0.16, 0.06), (0.08, 0.12), (0.06, 0.3), (0.13, 0.42),
                 (0.11, 0.55), (0.0, 0.6)], trim, segments=16, m=fm)
        # Renaissance sandstone bands (speklagen) between the window rows
        for (v0, v1) in ((6.66, 6.78), (9.42, 9.54)):
            front.box(b, -W / 2, W / 2, v0, v1, -0.03, 0.018, trim)
        for (u0_, u1_) in ((-1.05 - 0.1, -0.3 + 0.1), (0.3 - 0.1, 1.05 + 0.1)):
            pass
        hb_v = 13.85
    elif cfg["gable"] is gable_neck:
        g, zt = info["g"], info["z_top"]
        # shoulder coping following the sloped shoulders
        pts = list(outline_g[:8])
        # start the coping just inside the party wall so the module stays exactly W wide
        t0 = 0.09 / (pts[0][0] - pts[1][0])
        pts[0] = (pts[0][0] - 0.09, lerp(pts[0][1], pts[1][1], t0))
        for i in range(len(pts) - 1):
            if pts[i + 1][0] <= g + 1e-6 and pts[i][0] <= g + 1e-6:
                break
            seg_box(b, front, pts[i], pts[i + 1], 0.09, 0.02, -T - 0.04, 0.05, trim)
            seg_box(b, front, (-pts[i][0], pts[i][1]), (-pts[i + 1][0], pts[i + 1][1]), 0.02, 0.09,
                    -T - 0.04, 0.05, trim)
        # claw pieces (klauwstukken): sandstone scrolls filling the shoulders
        for sgn in (1, -1):
            c = core.bezier_points(V((2.6, EAVE + 0.62, 0)), V((2.0, EAVE + 0.72, 0)),
                                   V((2.05, EAVE + 2.45, 0)), V((g, EAVE + 2.72, 0)), 16)
            poly = [(sgn * g, EAVE + 0.25), (sgn * 2.66, EAVE + 0.25)] + [(sgn * p.x, p.y) for p in c]
            if sgn < 0:
                poly.reverse()
            b.slab(poly, [], front.p(0, 0, 0.05), front.U, front.Vv, T + 0.08, trim)
            # carved relief: a second, smaller layer standing proud of the claw piece
            cx_, cy_ = sum(p[0] for p in poly) / len(poly), sum(p[1] for p in poly) / len(poly)
            inner = [(cx_ + (p[0] - cx_) * 0.72, cy_ + (p[1] - cy_) * 0.72) for p in poly]
            b.slab(inner, [], front.p(0, 0, 0.085), front.U, front.Vv, 0.06, trim)
            # volute discs at the foot
            vm = Matrix.Translation(front.p(sgn * 2.45, EAVE + 0.55, 0.0)) @ front.m.to_3x3().to_4x4()
            b.lathe([(0.0, 0.11), (0.22, 0.11), (0.3, 0.06), (0.3, -0.1)], trim, segments=20, m=vm)
            b.lathe([(0.0, 0.15), (0.12, 0.15), (0.15, 0.1)], trim, segments=16,
                    m=vm @ Matrix.Translation(V((0.0, 0.0, 0.0))))
        # neck cornice and triangular pediment
        front.box(b, -g - 0.16, g + 0.16, zt - 0.02, zt + 0.16, -T - 0.05, 0.11, trim)
        ped = [(-g - 0.12, zt + 0.16), (g + 0.12, zt + 0.16), (0.0, zt + 0.95)]
        b.slab(ped, [], front.p(0, 0, 0.03), front.U, front.Vv, T + 0.06, trim)
        for sgn in (1, -1):
            seg_box(b, front, (sgn * (g + 0.2), zt + 0.12), (0.0, zt + 1.0), 0.1 if sgn > 0 else 0.0,
                    0.0 if sgn > 0 else 0.1, -T - 0.05, 0.1, trim)
        # neck corner quoins
        for sgn in (1, -1):
            for k in range(6):
                v0 = EAVE + 2.85 + k * 0.32
                if v0 + 0.2 > zt:
                    break
                wq = 0.26 if k % 2 == 0 else 0.18
                a, c = sorted((sgn * (g + 0.02), sgn * (g - wq)))
                front.box(b, a, c, v0, v0 + 0.2, -0.03, 0.025, trim)
        hb_v = 13.85
    else:
        curve, arc = info["curve"], info["arch"]
        # moulded sandstone band following the bell outline
        band = [(p[0], p[1]) for p in curve] + [p for p in arc if p[0] > 0] + [(0.0, 14.35 + 0.42)]
        full = band + [(-u, v) for (u, v) in reversed(band[:-1])]
        for i in range(len(full) - 1):
            seg_box(b, front, full[i], full[i + 1], 0.05, 0.12, -T - 0.04, 0.08, trim)
        # scroll ornaments at the foot of the bell
        for sgn in (1, -1):
            vm = Matrix.Translation(front.p(sgn * 2.5, EAVE + 0.55, 0.0)) @ front.m.to_3x3().to_4x4()
            b.lathe([(0.0, 0.12), (0.19, 0.12), (0.25, 0.06), (0.25, -0.1)], trim, segments=20, m=vm)
            front.box(b, sgn * 2.8 if sgn < 0 else 2.25, 2.8 if sgn > 0 else -2.25, EAVE + 0.0, EAVE + 0.34,
                      -T - 0.02, 0.06, trim)
        # festoon garlands flanking the loft door (simple sandstone drops)
        for sgn in (1, -1):
            front.box(b, sgn * 0.78 - 0.07, sgn * 0.78 + 0.07, 12.0, 13.2, -0.05, 0.05, trim)
        hb_v = 13.85
    # shoulder ledge for neck/bell variants: the brick top between gable foot and corner
    # hoist beam with a hook and a small hood
    front.box(b, -0.1, 0.1, hb_v - 0.1, hb_v + 0.12, -0.25, 0.95, "Wood_Painted_Black")
    hook = [front.p(0, hb_v - 0.1, 0.86), front.p(0, hb_v - 0.32, 0.86), front.p(0.0, hb_v - 0.42, 0.8),
            front.p(0.0, hb_v - 0.36, 0.74)]
    b.tube(core.catmull(hook, 4), 0.016, "Metal_Painted_Black", sides=6)

    # --- side (party) walls ----------------------------------------------------------------------
    for sgn in (1, -1):
        side = arch.Facade((0, sgn * W / 2, 0), (-sgn, 0, 0))
        u0, u1 = -(D / 2 - T), (D / 2 - T)
        outline = [(u0, 0.0), (u1, 0.0), (u1, EAVE + 0.04), (u0, EAVE + 0.04)]
        side.wall(b, outline, [], T, brick, mat_back=trim, rim_skip={1, 3})

    # --- back facade ----------------------------------------------------------------------------
    bholes = []
    bd = (-1.9, -0.95)
    bholes.append([(bd[0], FLOORS[0]), (bd[1], FLOORS[0]), (bd[1], 2.6), (bd[0], 2.6)])
    bw = [(-0.45, 0.75), (1.15, 2.05)]
    bholes.append([(0.2, 1.0), (1.9, 1.0), (1.9, 2.6), (0.2, 2.6)])
    for (a, c) in [(-1.85, -0.75), (0.75, 1.85)]:
        bholes.append([(a, 4.1), (c, 4.1), (c, 6.0), (a, 6.0)])
        bholes.append([(a, 7.2), (c, 7.2), (c, 8.9), (a, 8.9)])
    back.wall(b, [(-W / 2, 0.0), (W / 2, 0.0), (W / 2, EAVE), (-W / 2, EAVE)], bholes, T, brick,
              mat_back=trim, rim_skip={2})
    arch.door(b, back, bd[0], bd[1], FLOORS[0], 2.6, transom=0.4, leaf_mat="Wood_Painted_Green",
              lintel=False, keystone=False)
    arch.window(b, back, 0.2, 1.9, 1.0, 2.6, cols=4, rows_top=1, rows_bot=1, style="fixed",
                lintel=False)
    for (a, c) in [(-1.85, -0.75), (0.75, 1.85)]:
        arch.window(b, back, a, c, 4.1, 6.0, cols=2, rows_top=1, rows_bot=1, lintel=False)
        arch.window(b, back, a, c, 7.2, 8.9, cols=2, rows_top=1, rows_bot=1, lintel=False)
    back.box(b, -W / 2, W / 2, 0.003, 0.28, -0.05, 0.03, "Brick_Dark" if brick != "Brick_Dark" else "Mortar")
    back.box(b, bd[0] - 0.08, bd[1] + 0.08, 0.0, 0.29, -0.02, 0.32, trim)
    # plain back gable under the overhanging roof
    tri = [(-W / 2, EAVE), (W / 2, EAVE), (W / 2, EAVE + 0.04)]
    for i in range(0, 13):
        u = lerp(Y_E, -Y_E, i / 12)
        tri.append((u, max(EAVE + 0.04, roof_z(u) - ROOF_T / math.cos(PITCH) + 0.06)))
    tri.append((-W / 2, EAVE + 0.04))
    bgh = [[(-0.4, 10.3), (0.4, 10.3), (0.4, 11.5), (-0.4, 11.5)]]
    back.wall(b, tri, bgh, T, brick, mat_back=brick, rim_skip={0})
    arch.window(b, back, -0.4, 0.4, 10.3, 11.5, cols=2, rows_top=2, style="fixed", lintel=False)

    # --- roof -----------------------------------------------------------------------------------
    roof = cfg["roof"]
    x0, x1 = -D / 2 - 0.28, D / 2 - T + 0.03
    tz = ROOF_T / math.cos(PITCH)
    sec = [(Y_E, Z_E), (0.0, RIDGE), (-Y_E, Z_E), (-Y_E, Z_E - tz), (0.0, RIDGE - tz), (Y_E, Z_E - tz)]
    # CCW seen from +X (u = y, v = z)
    sec = list(reversed(sec)) if sum(sec[i][0] * sec[(i + 1) % 6][1] - sec[(i + 1) % 6][0] * sec[i][1]
                                     for i in range(6)) < 0 else sec
    mroof = core.frame_matrix((0, 1, 0), (0, 0, 1), (1, 0, 0))
    b.prism(sec, x0, x1, roof, m=mroof)
    # ridge tiles
    b.tube([V((x0 - 0.02, 0, RIDGE - 0.04)), V((x1, 0, RIDGE - 0.04))], 0.13, roof, sides=10)
    # box gutters on the party walls (zinc)
    for sgn in (1, -1):
        y0, y1 = sorted((sgn * (W / 2 - 0.003), sgn * (W / 2 - GUT - 0.03)))
        b.box(V((x0, y0, EAVE - 0.02)), V((D / 2 - T + 0.02, y1, Z_E - 0.03)), "Metal_Galvanized")
    # chimney through the ridge
    cx = -1.6
    b.box(V((cx - 0.38, -0.3, RIDGE - 1.6)), V((cx + 0.38, 0.3, RIDGE + 1.25)), "Brick_Dark")
    b.box(V((cx - 0.46, -0.38, RIDGE + 1.25)), V((cx + 0.46, 0.38, RIDGE + 1.36)), trim)
    b.box(V((cx - 0.3, -0.22, RIDGE + 1.36)), V((cx + 0.3, 0.22, RIDGE + 1.5)), "Brick_Dark")
    # dormer on the +Y slope, roof window on the -Y slope (the storm camera sees roofs a lot)
    dormer(b, 0.9, 1, roof)
    roof_window(b, -0.4, -1)
    # white barge boards along the back overhang
    for sgn in (1, -1):
        a = (sgn * (Y_E + 0.05), Z_E - 0.25)
        c = (0.0, RIDGE + 0.02)
        seg_box(b, back, a, c, 0.0 if sgn > 0 else 0.26, 0.26 if sgn > 0 else 0.0,
                0.28 - 0.0, 0.32, "Wood_Painted_White")
    # downpipe at the back corner
    b.tube([V((-D / 2 - 0.1, W / 2 - 0.12, EAVE - 0.02)), V((-D / 2 - 0.1, W / 2 - 0.12, 0.05))], 0.045,
           "Metal_Galvanized", sides=10)
    b.tube([V((-D / 2 - 0.1, W / 2 - 0.12, EAVE - 0.02)), V((-D / 2 + 0.2, W / 2 - 0.12, EAVE - 0.02))],
           0.045, "Metal_Galvanized", sides=10)

    # --- interior: floors with plaster ceilings ---------------------------------------------------
    for k, z in enumerate(FLOORS):
        top = z - 0.01 if k == 0 else z + 0.12
        bot = 0.02 if k == 0 else z - 0.12
        b.box(V((-D / 2 + T - 0.05, -W / 2 + T - 0.05, bot)), V((D / 2 - T + 0.05, W / 2 - T + 0.05, top)),
              "Wood_Raw")

    obj = core.finalize(b, sharp_angle=40.0)
    return obj


def preview_row(objs, args):
    """A street of mixed modules, the way the game places them."""
    import bpy
    order = [0, 1, 2, 1, 0, 2]
    inst = []
    for i, k in enumerate(order):
        o = bpy.data.objects.new("row", objs[k % len(objs)].data)
        o.location = (0, (i - (len(order) - 1) / 2) * W, 0)
        bpy.context.scene.collection.objects.link(o)
        inst.append(o)
    preview.setup_scene(args, sun_az=-20.0, sun_el=35.0)
    preview.only_visible(inst)
    cam = preview.get_camera()
    preview._fit_camera(cam, inst, 25.0, 10.0, 35.0, margin=0.9)
    preview.render(os.path.join(args.out, "previews", "house_row.png"))
    preview._fit_camera(cam, inst, 60.0, 50.0, 35.0, margin=0.9)
    preview.render(os.path.join(args.out, "previews", "house_row_top.png"))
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
        core.ship(obj, args, "building", 60000.0, 250000.0,
                  "Terraced canal house module, street facade +X. Party walls exactly at y=+-2.8: "
                  "place copies 5.6 m apart along Y to build a row. Glass is single-sided facing out; "
                  "interior has floors and plaster walls.")
        built.append(obj)
    if not args.no_preview:
        for obj in built:
            preview.standard([obj], args, obj.name, az=32.0, el=8.0, lens=35.0,
                             extra_views=[dict(suffix="back", az=-140.0, el=18.0, lens=35.0),
                                          dict(suffix="detail", az=20.0, el=6.0, lens=60.0,
                                               target=V((D / 2, 0.6, 2.2)), dist=8.0),
                                          dict(suffix="gable", az=25.0, el=8.0, lens=85.0,
                                               target=V((D / 2, 0.0, 12.3)), dist=16.0)])
        if len(built) == len(VARIANTS):
            preview_row(built, args)


if __name__ == "__main__":
    main()
