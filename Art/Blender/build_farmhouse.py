"""Dutch long-house farm (langhuisboerderij): dwelling at the +X end, barn behind, one huge roof
with half-hipped ends (wolfseinden). farmhouse (thatch, tiled ridge) and farmhouse_tiled (black
glazed tiles with zinc gutters). ~25 x 12 m, low brick walls, green/white painted doors and
shutters, cast-iron stable windows, big barn doors at the back.
"""
import math
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import bmesh  # noqa: E402
from mathutils import Matrix, Vector  # noqa: E402

from kit import arch, core, preview  # noqa: E402
from kit.core import V, lerp  # noqa: E402

WX = 12.2          # half length of the walls
WY = 5.6           # half width of the walls
T = 0.3
EAVE = 3.2         # wall height (roof underside meets the wall face here)
SIDE_P = math.tan(math.radians(52))
HIP_P = math.tan(math.radians(58))
OVER_Y = 0.55      # eave overhang
OVER_X = 0.3       # verge overhang at the gable ends


def roof_geom(tv, z_hb=7.0):
    """Top surface vertices of the half-hipped roof; tv = vertical thickness."""
    A = EAVE + tv + WY * SIDE_P            # ridge height (top surface)
    ye = WY + OVER_Y
    ze = EAVE + tv - OVER_Y * SIDE_P
    xv = WX + OVER_X
    xr = xv - (A - z_hb) / HIP_P           # ridge end
    yc = (A - z_hb) / SIDE_P               # hip corner
    return dict(A=A, ye=ye, ze=ze, xv=xv, xr=xr, yc=yc, z_hb=z_hb, tv=tv)


def build_roof(b, g, mat):
    A, ye, ze, xv, xr, yc, zh, tv = (g[k] for k in ("A", "ye", "ze", "xv", "xr", "yc", "z_hb", "tv"))
    P = {
        "E1": (-xv, ye, ze), "E2": (xv, ye, ze), "G1": (xv, yc, zh), "R2": (xr, 0, A), "R1": (-xr, 0, A),
        "G4": (-xv, yc, zh), "E3": (xv, -ye, ze), "E4": (-xv, -ye, ze), "G2": (xv, -yc, zh),
        "G3": (-xv, -yc, zh),
    }
    top = {k: b.bm.verts.new(V(p)) for k, p in P.items()}
    bot = {k: b.bm.verts.new(V(p) - V((0, 0, tv))) for k, p in P.items()}
    faces_top = [["E1", "E2", "G1", "R2", "R1", "G4"], ["E3", "E4", "G3", "R1", "R2", "G2"],
                 ["G1", "G2", "R2"], ["G3", "G4", "R1"]]
    out = []
    for fk in faces_top:
        f = b.face([top[k] for k in fk], mat)
        f.normal_update()
        if f.normal.z < 0:
            f.normal_flip()
        out.append(f)
        f2 = b.face([bot[k] for k in fk], mat)
        f2.normal_update()
        if f2.normal.z > 0:
            f2.normal_flip()
        out.append(f2)
    loop = ["E1", "E2", "G1", "G2", "E3", "E4", "G3", "G4"]
    for i in range(len(loop)):
        a, c = loop[i], loop[(i + 1) % len(loop)]
        f = b.face([top[a], top[c], bot[c], bot[a]], mat)
        f.normal_update()
        mid = (V(P[a]) + V(P[c])) / 2
        if f.normal.dot(V((mid.x, mid.y, 0))) < 0:
            f.normal_flip()
        out.append(f)
    for f in out:
        f.normal_update()
    b.sharpen(out)
    b.uv_world(out)
    return P


def stable_window(b, fac, uc, v0, w=0.9, h=0.85, rise=0.16, frame="Metal_Painted_Black"):
    """Cast-iron stable window with a segmental arched head (stalraam), 3 x 2 small panes."""
    def poly(inset, n=9):
        u0, u1 = uc - w / 2 + inset, uc + w / 2 - inset
        vs = v0 + h - rise
        pts = [(u0, v0 + inset), (u1, v0 + inset)]
        for i in range(n + 1):
            t = i / n
            u = lerp(u1, u0, t)
            x = (u - uc) / (w / 2 - inset)
            pts.append((u, vs + (rise - inset * 0.5) * (1 - x * x)))
        return pts
    hole = poly(0.0)
    fac.wall(b, poly(-0.01), [poly(0.05)], 0.05, frame, w_front=-0.06, rim=True)
    # bars
    for i in (1, 2):
        u = uc - w / 2 + w * i / 3
        fac.box(b, u - 0.012, u + 0.012, v0, v0 + h, -0.085, -0.065, frame)
    fac.box(b, uc - w / 2, uc + w / 2, v0 + h * 0.45 - 0.012, v0 + h * 0.45 + 0.012, -0.082, -0.068, frame)
    gl = poly(0.04)
    b.slab(gl, [], fac.p(0, 0, -0.078), fac.U, fac.Vv, 0.0, "Window_Glass", back=False, rim=False)
    # brick sill
    fac.box(b, uc - w / 2 - 0.05, uc + w / 2 + 0.05, v0 - 0.08, v0 + 0.02, -0.08, 0.05, "Brick_Dark")
    return hole


def stable_hole(uc, v0, w=0.9, h=0.85, rise=0.16, n=9):
    u0, u1 = uc - w / 2, uc + w / 2
    vs = v0 + h - rise
    pts = [(u0, v0), (u1, v0)]
    for i in range(n + 1):
        t = i / n
        u = lerp(u1, u0, t)
        x = (u - uc) / (w / 2)
        pts.append((u, vs + rise * (1 - x * x)))
    return pts


def plank_door(b, fac, u0, u1, v0, v1, leaf="Wood_Painted_Green", trim="Wood_Painted_White", leaves=2,
               brace=True, recess=0.08, split=False):
    """Board door(s) with a white frame, white edge boards and a diagonal brace."""
    e = 0.014
    fac.ring(b, (u0 - e, u1 + e, v0 - e, v1 + e), (u0 + 0.09, u1 - 0.09, v0 + 0.0, v1 - 0.09), -recess, 0.12,
             trim)
    iu0, iu1, iv0, iv1 = u0 + 0.09, u1 - 0.09, v0, v1 - 0.09
    lw = (iu1 - iu0) / leaves
    wl = -recess - 0.02
    for k in range(leaves):
        a, c = iu0 + k * lw + 0.004, iu0 + (k + 1) * lw - 0.004
        fac.box(b, a - 0.006, c + 0.006, iv0 + 0.01, iv1 + 0.006, wl - 0.06, wl, leaf)
        # vertical plank grooves suggested by thin battens
        nb = max(2, int((c - a) / 0.16))
        for j in range(1, nb):
            u = a + (c - a) * j / nb
            fac.box(b, u - 0.006, u + 0.006, iv0 + 0.03, iv1 - 0.03, wl - 0.004, wl + 0.004, leaf)
        # white frame boards on the leaf
        bw = 0.1
        fac.box(b, a, c, iv1 - bw, iv1, wl - 0.002, wl + 0.016, trim)
        fac.box(b, a, c, iv0 + 0.01, iv0 + 0.01 + bw, wl - 0.002, wl + 0.016, trim)
        fac.box(b, a, a + bw, iv0 + 0.01 + bw - 0.003, iv1 - bw + 0.003, wl + 0.001, wl + 0.019, trim)
        fac.box(b, c - bw, c, iv0 + 0.01 + bw - 0.003, iv1 - bw + 0.003, wl + 0.001, wl + 0.019, trim)
        if split:
            vm = iv0 + (iv1 - iv0) * 0.52
            fac.box(b, a, c, vm - 0.05, vm + 0.05, wl + 0.003, wl + 0.022, trim)
        if brace:
            # diagonal brace between the frame boards
            pa = (a + bw, iv0 + 0.01 + bw)
            pc = (c - bw, iv1 - bw)
            if k % 2 == 1:
                pa, pc = (c - bw, iv0 + 0.01 + bw), (a + bw, iv1 - bw)
            d = V((pc[0] - pa[0], pc[1] - pa[1], 0))
            L = d.length
            ang = math.atan2(d.y, d.x)
            m = fac.m @ Matrix.Translation(V((pa[0], pa[1], wl + 0.004))) @ Matrix.Rotation(ang, 4, "Z")
            b.box(V((0.05, -0.05, 0.0)), V((L - 0.05, 0.05, 0.016)), trim, m=m)
        # strap hinges
        for hv in (iv0 + 0.35, iv1 - 0.35):
            hu = a if k == 0 else c
            fac.box(b, min(hu, hu + (0.5 if k == 0 else -0.5)), max(hu, hu + (0.5 if k == 0 else -0.5)),
                    hv - 0.025, hv + 0.025, wl + 0.02, wl + 0.028, "Metal_Painted_Black")


def build(name, thatch):
    b = core.Builder(name)
    brick = "Brick_Red"
    trim = "Wood_Painted_White"
    green = "Wood_Painted_Green"
    roof_mat = "Thatch" if thatch else "RoofTile_Black"
    tv = 0.55 if thatch else 0.3
    g = roof_geom(tv)
    A = g["A"]

    def under_z(y):
        return A - tv - abs(y) * SIDE_P

    hip_under_at_wall = g["z_hb"] + HIP_P * (g["xv"] - WX) - tv
    y_top = (A - tv - hip_under_at_wall) / SIDE_P

    # --- end walls (gables under the half hips) -----------------------------------------------
    gable = [(-WY, 0.0), (WY, 0.0), (WY, EAVE + 0.06), (y_top + 0.04, hip_under_at_wall + 0.06),
             (-y_top - 0.04, hip_under_at_wall + 0.06), (-WY, EAVE + 0.06)]
    front = arch.Facade((WX, 0, 0), (0, 1, 0))
    back = arch.Facade((-WX, 0, 0), (0, -1, 0))

    fw = [(1.4, 2.4), (3.7, 4.7), (-2.4, -1.4), (-4.7, -3.7)]
    fholes = [[(-0.55, 0.15), (0.55, 0.15), (0.55, 2.5), (-0.55, 2.5)]]
    for (a, c) in fw:
        fholes.append([(a, 0.8), (c, 0.8), (c, 2.45), (a, 2.45)])
    up = [(-1.95, -1.05), (1.05, 1.95)]
    for (a, c) in up:
        fholes.append([(a, 3.9), (c, 3.9), (c, 5.25), (a, 5.25)])
    front.wall(b, gable, fholes, T, brick, mat_back="Plaster_White")
    arch.door(b, front, -0.55, 0.55, 0.15, 2.5, transom=0.45, leaf_mat=green, lintel=False, keystone=False)
    front.box(b, -0.75, 0.75, 0.0, 0.14, -0.02, 0.45, "Plaster_White")
    for (a, c) in fw:
        arch.window(b, front, a, c, 0.8, 2.45, cols=2, rows_top=2, rows_bot=2, shutters=1.0, leaf_mat=green,
                    lintel=False, sill_mat="Brick_Dark")
        front.box(b, a - 0.06, c + 0.06, 2.45, 2.6, -0.12, 0.02, "Brick_Dark")  # brick head (rollaag)
    for (a, c) in up:
        arch.window(b, front, a, c, 3.9, 5.25, cols=2, rows_top=2, rows_bot=2, lintel=False,
                    sill_mat="Brick_Dark")
        front.box(b, a - 0.06, c + 0.06, 5.25, 5.4, -0.12, 0.02, "Brick_Dark")

    bholes = [[(-1.9, 0.0), (1.9, 0.0), (1.9, 4.2), (-1.9, 4.2)],
              [(-0.6, 4.75), (0.6, 4.75), (0.6, 5.75), (-0.6, 5.75)]]
    for uc in (-3.7, 3.7):
        bholes.append(stable_hole(uc, 1.5))
    back.wall(b, gable, bholes, T, brick, mat_back="Plaster_White")
    plank_door(b, back, -1.9, 1.9, 0.0, 4.2, leaves=2)
    plank_door(b, back, -0.6, 0.6, 4.75, 5.75, leaves=2, brace=False)
    back.box(b, -2.1, 2.1, 4.2, 4.42, -0.15, 0.04, "Wood_Painted_White")  # timber lintel
    for uc in (-3.7, 3.7):
        stable_window(b, back, uc, 1.5)

    # --- long walls ----------------------------------------------------------------------------
    house_w = [6.3, 8.5, 10.7]
    stable_x = [-10.4, -8.2, -6.0, -1.6, 0.6, 2.8]
    door_x = -3.8
    for sgn in (1, -1):
        side = arch.Facade((0, sgn * WY, 0), (-sgn, 0, 0))
        # u = -sgn * x
        holes = []
        for x in house_w:
            u = -sgn * x
            holes.append([(u - 0.55, 0.8), (u + 0.55, 0.8), (u + 0.55, 2.4), (u - 0.55, 2.4)])
        for x in stable_x:
            holes.append(stable_hole(-sgn * x, 1.5))
        ud = -sgn * door_x
        holes.append([(ud - 0.55, 0.0), (ud + 0.55, 0.0), (ud + 0.55, 2.25), (ud - 0.55, 2.25)])
        outline = [(-(WX - T), 0.0), (WX - T, 0.0), (WX - T, EAVE + 0.2), (-(WX - T), EAVE + 0.2)]
        side.wall(b, outline, holes, T, brick, mat_back="Plaster_White", rim_skip={1, 3})
        for x in house_w:
            u = -sgn * x
            arch.window(b, side, u - 0.55, u + 0.55, 0.8, 2.4, cols=2, rows_top=2, rows_bot=2, shutters=1.0,
                        leaf_mat=green, lintel=False, sill_mat="Brick_Dark")
            side.box(b, u - 0.61, u + 0.61, 2.4, 2.55, -0.12, 0.02, "Brick_Dark")
        for x in stable_x:
            stable_window(b, side, -sgn * x, 1.5)
        plank_door(b, side, ud - 0.55, ud + 0.55, 0.0, 2.25, leaves=1, brace=True, split=True)
        # plinth
        segs = [(-(WX), ud - 0.565), (ud + 0.565, WX)] if True else []
        for (a, c) in segs:
            a, c = max(a, -WX + 0.0), min(c, WX)
            side.box(b, a, c, 0.003, 0.45, -0.05, 0.03, "Brick_Dark")
    # end wall plinths
    front.box(b, -WY - 0.02, -0.565, 0.003, 0.45, -0.05, 0.03, "Brick_Dark")
    front.box(b, 0.565, WY + 0.02, 0.003, 0.45, -0.05, 0.03, "Brick_Dark")
    back.box(b, -WY - 0.02, -1.915, 0.003, 0.45, -0.05, 0.03, "Brick_Dark")
    back.box(b, 1.915, WY + 0.02, 0.003, 0.45, -0.05, 0.03, "Brick_Dark")

    # --- roof ----------------------------------------------------------------------------------
    build_roof(b, g, roof_mat)
    if thatch:
        # thatch is thick and soft: roll the eaves, verges and hips with rounded bolsters
        P = {k: V(v) for k, v in dict(
            E1=(-g["xv"], g["ye"], g["ze"]), E2=(g["xv"], g["ye"], g["ze"]), G1=(g["xv"], g["yc"], g["z_hb"]),
            R2=(g["xr"], 0, A), R1=(-g["xr"], 0, A), G4=(-g["xv"], g["yc"], g["z_hb"]),
            E3=(g["xv"], -g["ye"], g["ze"]), E4=(-g["xv"], -g["ye"], g["ze"]), G2=(g["xv"], -g["yc"], g["z_hb"]),
            G3=(-g["xv"], -g["yc"], g["z_hb"])).items()}
        rr = tv * 0.5
        down = V((0, 0, -rr))
        for a, c in (("E1", "E2"), ("E3", "E4")):
            b.tube([P[a] + down + V((0.0, 0, 0)), P[c] + down], rr, roof_mat, sides=10)
        for a, c in (("E2", "G1"), ("G2", "E3"), ("E4", "G3"), ("G4", "E1"), ("G1", "G2"), ("G3", "G4")):
            b.tube([P[a] + down, P[c] + down], rr, roof_mat, sides=10)
        for a, c in (("G1", "R2"), ("G2", "R2"), ("G3", "R1"), ("G4", "R1")):
            b.tube([P[a] + V((0, 0, -0.16)), P[c] + V((0, 0, -0.16))], 0.2, roof_mat, sides=10)
    ridge_mat = "RoofTile_Black"
    b.tube([V((-g["xr"] - 0.15, 0, A - 0.05)), V((g["xr"] + 0.15, 0, A - 0.05))], 0.17, ridge_mat, sides=10)
    if not thatch:
        for sx in (1, -1):
            for sy in (1, -1):
                a = V((sx * g["xv"], sy * g["yc"], g["z_hb"])) + V((0, 0, -0.05))
                c = V((sx * g["xr"], 0, A - 0.05))
                b.tube([a, c], 0.13, ridge_mat, sides=8)
        for sgn in (1, -1):
            y = sgn * (g["ye"] + 0.06)
            b.tube([V((-g["xv"], y, g["ze"] - 0.12)), V((g["xv"], y, g["ze"] - 0.12))], 0.075,
                   "Metal_Galvanized", sides=10)
            b.tube([V((-g["xv"] + 0.4, y, g["ze"] - 0.12)), V((-g["xv"] + 0.4, y, 0.05))], 0.045,
                   "Metal_Galvanized", sides=8)
    # chimney on the dwelling ridge
    cx = 7.6
    b.box(V((cx - 0.4, -0.32, A - 1.4)), V((cx + 0.4, 0.32, A + 1.0)), "Brick_Dark")
    b.box(V((cx - 0.48, -0.4, A + 1.0)), V((cx + 0.48, 0.4, A + 1.1)), "Plaster_White")
    # white fascia under the half-hip edge (uilenbord-style board) on both ends
    for sx in (1, -1):
        fac = front if sx > 0 else back
        x = g["xv"] - 0.02
        f2 = arch.Facade((sx * x, 0, 0), (0, sx, 0))
        f2.box(b, -g["yc"] + 0.05, g["yc"] - 0.05, g["z_hb"] - tv - 0.22, g["z_hb"] - tv + 0.02, -0.06, 0.0,
               trim)
        # owl board: small white diamond with a round hole, the farm's signature
        ob = arch.Facade((sx * (WX + 0.02), 0, 0), (0, sx, 0))
        zc = 5.4 if sx > 0 else 6.35
        d = 0.4 if sx > 0 else 0.3
        diamond = [(0, zc - d), (d, zc), (0, zc + d), (-d, zc)]
        circ = [(0.12 * math.cos(2 * math.pi * k / 12), zc + 0.12 * math.sin(2 * math.pi * k / 12))
                for k in range(12)]
        if sx > 0:
            pass
        b.slab(diamond, [circ], ob.p(0, 0, 0.05), ob.U, ob.Vv, 0.04, trim)

    # --- floor --------------------------------------------------------------------------------
    b.box(V((-WX + T - 0.05, -WY + T - 0.05, 0.02)), V((WX - T + 0.05, WY - T + 0.05, 0.14)), "Mortar")

    obj = core.finalize(b, sharp_angle=40.0)
    return obj


def main():
    args = core.parse_args()
    core.reset_scene()
    built = []
    for name, thatch in (("farmhouse", True), ("farmhouse_tiled", False)):
        if not core.wanted(args, name):
            continue
        obj = build(name, thatch)
        core.ship(obj, args, "building", 220000.0, 600000.0,
                  "Langhuisboerderij, dwelling end +X, barn doors -X. Roof: "
                  + ("Thatch with black ridge tiles." if thatch else "RoofTile_Black, zinc gutters."))
        built.append(obj)
    if not args.no_preview:
        for obj in built:
            preview.standard([obj], args, obj.name, az=35.0, el=12.0, lens=35.0,
                             extra_views=[dict(suffix="back", az=-140.0, el=14.0, lens=35.0),
                                          dict(suffix="top", az=60.0, el=55.0, lens=35.0)])


if __name__ == "__main__":
    main()
