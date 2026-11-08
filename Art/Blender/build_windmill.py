"""Dutch octagonal polder mill (achtkante stellingmolen): windmill (body) and windmill_sails (rotor).

Body: brick base, wooden stage (stelling) with railing and struts, tapered thatched octagon,
thatched boat-shaped cap with beard board (baard), cast-iron windshaft tilted up 8 degrees,
tail pole (staart) with braces and winch wheel. Origin at the tower axis on the ground.

Sails: 28 m span, four lattice sails with twisted crossbars, laths, leading boards and furled
canvas. Pivot at the hub center, rotation axis +X. Attach at manifest `attach_point_m` and pitch
the rotor up by `attach_pitch_deg` (rotate about -Y so +X tilts upward).
"""
import math
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from mathutils import Matrix, Vector  # noqa: E402

from kit import arch, core, preview  # noqa: E402
from kit.core import V, lerp  # noqa: E402

A0 = math.radians(22.5)            # octagon vertex phase: a flat face faces +X
STAGE_Z = 5.6
DECK_T = 0.16
STAGE_R = 7.4
BASE_R0, BASE_R1 = 4.9, 4.62
BODY_R0, BODY_R1 = 4.55, 2.5
BODY_TOP = 20.5
TILT = math.radians(8.0)
SHAFT_START = V((0.6, 0.0, 21.35))
SHAFT_LEN = 2.95
HUB = SHAFT_START + V((math.cos(TILT), 0, math.sin(TILT))) * SHAFT_LEN
SPAN = 28.0


def oct_pts(r, z=0.0):
    return [V((r * math.cos(A0 + k * math.pi / 4), r * math.sin(A0 + k * math.pi / 4), z)) for k in range(8)]


def face_frame(k, r_bot, r_top, z_bot, z_top):
    """Facade frame on octagon face k (face center angle k*45 deg), tilted with the taper."""
    th = k * math.pi / 4
    c, s = math.cos(th), math.sin(th)
    apo_b = r_bot * math.cos(math.pi / 8)
    apo_t = r_top * math.cos(math.pi / 8)
    pb = V((apo_b * c, apo_b * s, z_bot))
    pt = V((apo_t * c, apo_t * s, z_top))
    up = (pt - pb).normalized()
    u = V((-s, c, 0))
    return arch.Facade(pb, u, up), (pt - pb).length, 2 * r_bot * math.sin(math.pi / 8)


def build_body(name):
    b = core.Builder(name)
    brick = "Brick_Red"
    wood = "Wood_Weathered"
    white = "Wood_Painted_White"
    green = "Wood_Painted_Green"

    # --- brick base: eight wall slabs with real door and window openings ------------------------
    for k in range(8):
        fac, L, wb = face_frame(k, BASE_R0, BASE_R1, 0.0, STAGE_Z)
        wt = 2 * BASE_R1 * math.sin(math.pi / 8)
        outline = [(-wb / 2, 0.0), (wb / 2, 0.0), (wt / 2, L), (-wt / 2, L)]
        holes = []
        if k in (0, 4):
            holes.append([(-0.75, 0.0), (0.75, 0.0), (0.75, 2.5), (-0.75, 2.5)])
        elif k in (2, 6):
            holes.append([(-0.45, 2.3), (0.45, 2.3), (0.45, 3.5), (-0.45, 3.5)])
        fac.wall(b, outline, holes, 0.45, brick, mat_back="Plaster_White", rim_skip={1, 3})
        if k in (0, 4):
            from build_farmhouse import plank_door
            plank_door(b, fac, -0.75, 0.75, 0.0, 2.5, leaves=2, brace=True)
            fac.box(b, -0.95, 0.95, 2.48, 2.72, -0.12, 0.03, "Brick_Dark")
        elif k in (2, 6):
            arch.window(b, fac, -0.45, 0.45, 2.3, 3.5, cols=2, rows_top=2, style="fixed", lintel=False,
                        sill_mat="Brick_Dark")
            fac.box(b, -0.52, 0.52, 3.48, 3.64, -0.12, 0.03, "Brick_Dark")
        # plinth band
        if k not in (0, 4):
            fac.box(b, -wb / 2 - 0.02, wb / 2 + 0.02, 0.004, 0.42, -0.06, 0.035, "Brick_Dark")
    # base top cap under the stage
    b.lathe([(BASE_R1 + 0.05, STAGE_Z - 0.12), (BASE_R1 + 0.05, STAGE_Z - 0.01), (0.0, STAGE_Z - 0.01)],
            "Brick_Dark", segments=8, a0=A0, a1=A0 + 2 * math.pi, smooth=False)

    # --- stage ------------------------------------------------------------------------------------
    outer = [(p.x, p.y) for p in oct_pts(STAGE_R)]
    inner = [(p.x, p.y) for p in oct_pts(BODY_R0 - 0.2)]
    b.slab(outer, [inner], V((0, 0, STAGE_Z + DECK_T)), V((1, 0, 0)), V((0, 1, 0)), DECK_T, wood)
    corners = oct_pts(1.0)
    for k in range(8):
        d = corners[k].normalized()
        # radial joist under the deck
        p0 = d * (BASE_R1 - 0.2) + V((0, 0, STAGE_Z - 0.12))
        p1 = d * (STAGE_R - 0.05) + V((0, 0, STAGE_Z - 0.12))
        b.tube([p0, p1], 0.11, wood, sides=4, profile=[(1, 1), (-1, 1), (-1, -1), (1, -1)], up=V((0, 0, 1)))
        # diagonal strut (schoor) from the base wall to the deck edge
        s0 = d * (BASE_R0 - 0.08) + V((0, 0, 2.2))
        s1 = d * (STAGE_R - 0.5) + V((0, 0, STAGE_Z - 0.2))
        b.tube([s0, s1], 0.1, wood, sides=4, profile=[(1, 1), (-1, 1), (-1, -1), (1, -1)], up=V((0, 0, 1)))
    # railing: posts at corners and mid edges, top and middle rails
    ro = oct_pts(STAGE_R - 0.12)
    zt = STAGE_Z + DECK_T
    for k in range(8):
        a, c = ro[k], ro[(k + 1) % 8]
        for p in (a, (a + c) / 2):
            b.box(p + V((-0.06, -0.06, zt - 0.02)), p + V((0.06, 0.06, zt + 1.1)), wood)
        for hz, th in ((zt + 1.1, 0.06), (zt + 0.6, 0.04)):
            b.tube([a + V((0, 0, hz)), c + V((0, 0, hz))], th, wood, sides=4,
                   profile=[(1, 1), (-1, 1), (-1, -1), (1, -1)], up=V((0, 0, 1)))

    # --- thatched octagonal body ------------------------------------------------------------
    body = b.lathe([(BODY_R0, STAGE_Z - 0.05), (BODY_R1, BODY_TOP)], "Thatch", segments=8, a0=A0,
                   a1=A0 + 2 * math.pi, smooth=False)
    b.uv_world(body)
    b.sharpen(body)
    # thatch is thick: soft rolled corners along the eight hips of the octagon
    for p0, p1 in zip(oct_pts(BODY_R0 - 0.06, STAGE_Z), oct_pts(BODY_R1 - 0.06, BODY_TOP - 0.1)):
        b.tube([p0, p1], 0.13, "Thatch", sides=6)
    # white top ring (kruiwerk) where the cap turns
    ring = b.lathe([(BODY_R1 + 0.08, BODY_TOP - 0.25), (BODY_R1 + 0.1, BODY_TOP + 0.15),
                    (0.0, BODY_TOP + 0.15)], white, segments=8, a0=A0, a1=A0 + 2 * math.pi, smooth=False)
    b.sharpen(ring)
    b.uv_world(ring)
    # doors onto the stage and small windows in the thatch
    for k in (0, 4):
        fac, L, wb = face_frame(k, BODY_R0, BODY_R1, STAGE_Z - 0.05, BODY_TOP)
        fac.box(b, -0.62, 0.62, 0.15, 2.35, -0.3, 0.14, white)
        fac.box(b, -0.5, 0.5, 0.2, 2.2, -0.28, 0.16, green)
        fac.box(b, -0.75, 0.75, 2.35, 2.55, -0.35, 0.22, white)
    for k, h in ((2, 5.5), (6, 8.0), (1, 9.5), (5, 4.2), (3, 11.0)):
        fac, L, wb = face_frame(k, BODY_R0, BODY_R1, STAGE_Z - 0.05, BODY_TOP)
        fac.box(b, -0.42, 0.42, h, h + 0.95, -0.3, 0.12, white)
        fac.box(b, -0.32, 0.32, h + 0.1, h + 0.85, -0.29, 0.135, "Window_Glass")
        fac.box(b, -0.02, 0.02, h + 0.09, h + 0.86, -0.28, 0.15, white)
        fac.box(b, -0.5, 0.5, h + 0.95, h + 1.08, -0.35, 0.2, white)

    # --- cap: boat-shaped thatched cap with a pointed (gothic) cross-section -------------------
    z0 = BODY_TOP + 0.1
    a_, b_, c_ = 3.3, 2.75, 3.3
    x_front = 2.45

    def arch_h(sv):
        return 0.35 * math.sqrt(max(0.0, 1 - sv * sv)) + 0.65 * max(0.0, 1 - abs(sv)) ** 0.58

    def cap_pt(phi, sv):
        x = a_ * math.cos(phi)
        r = math.sin(phi)
        y = b_ * r * sv
        z = z0 + c_ * (r ** 0.75) * arch_h(sv) * (1.0 + 0.1 * math.cos(phi))
        return V((min(x, x_front), y, z))

    def cap(u, v):
        return cap_pt(math.pi * v, math.cos(math.pi * u))

    faces, grid = b.surface(cap, 20, 26, "Thatch", smooth=True, uv_fn=lambda u, v: (u, v), flip=True)
    b.uv_world(faces)
    # cap bottom closed with boards
    rim = [V((min(a_ * math.cos(t), x_front), b_ * math.sin(t), z0)) for t in
           [2 * math.pi * i / 32 for i in range(32)]]
    rv = b.verts([p + V((0, 0, -0.01)) for p in rim])
    f = b.face(list(reversed(rv)), white)
    f.normal_update()
    if f.normal.z > 0:
        f.normal_flip()
    b.uv_world([f])
    b.sharpen([f])
    # flat front of the cap: green weatherboard face, a pointed arch matching the thatch cut
    phi_f = math.acos(x_front / a_)
    poly = []
    for i in range(25):
        sv = -1 + 2 * i / 24
        p = cap_pt(phi_f, sv)
        poly.append((p.y * 0.975, z0 + (p.z - z0) * 0.975))
    poly = [(poly[0][0], z0)] + poly[1:-1] + [(poly[-1][0], z0)]
    area = sum(poly[i][0] * poly[(i + 1) % len(poly)][1] - poly[(i + 1) % len(poly)][0] * poly[i][1]
               for i in range(len(poly)))
    if area < 0:
        poly.reverse()
    front_cap = arch.Facade((x_front + 0.03, 0, 0), (0, 1, 0))
    shaft_z = SHAFT_START.z + (x_front - SHAFT_START.x) * math.tan(TILT)
    hole = [(0.4 * math.cos(2 * math.pi * k / 12), shaft_z + 0.4 * math.sin(2 * math.pi * k / 12))
            for k in range(12)]
    front_cap.wall(b, poly, [hole], 0.06, green, w_front=0.0)
    # beard board (baard): wide white name board with a green border, curved lower edge
    bw, top, bot = 1.5, z0 + 0.32, z0 - 0.22
    beard = []
    for i in range(17):
        u = -bw + 2 * bw * i / 16
        beard.append((u, bot - 0.3 * math.cos(0.5 * math.pi * u / bw)))
    beard += [(bw, top), (-bw, top)]
    bf = arch.Facade((x_front + 0.12, 0, 0), (0, 1, 0))
    b.slab(beard, [], bf.p(0, 0, 0.0), bf.U, bf.Vv, 0.07, green)
    inner = []
    for i in range(17):
        u = -(bw - 0.1) + 2 * (bw - 0.1) * i / 16
        inner.append((u, bot + 0.08 - 0.22 * math.cos(0.5 * math.pi * u / (bw - 0.1))))
    inner += [(bw - 0.1, top - 0.08), (-(bw - 0.1), top - 0.08)]
    b.slab(inner, [], bf.p(0, 0, 0.015), bf.U, bf.Vv, 0.03, white)
    # windshaft (cast iron) and front bearing block
    shaft_dir = V((math.cos(TILT), 0, math.sin(TILT)))
    b.tube([SHAFT_START, HUB - shaft_dir * 0.55], 0.27, "Metal_Painted_Black", sides=16)
    b.tube([SHAFT_START + shaft_dir * 1.4, SHAFT_START + shaft_dir * 1.62], 0.48, wood, sides=8)

    # --- tail pole (staart), braces and winch wheel -------------------------------------------
    tail_top = V((-2.75, 0, z0 + 0.6))
    tail_bot = V((-(STAGE_R - 0.35), 0, STAGE_Z + DECK_T + 0.9))
    sq = [(1, 1), (-1, 1), (-1, -1), (1, -1)]
    b.tube([tail_top + V((0.6, 0, 0.0)), tail_bot], 0.17, wood, sides=4, profile=sq, up=V((0, 1, 0)))
    for sgn in (1, -1):
        p0 = V((-1.6, sgn * 2.4, z0 + 0.05))
        p1 = tail_top.lerp(tail_bot, 0.55)
        b.tube([p0, p1], 0.1, wood, sides=4, profile=sq, up=V((0, 0, 1)))
        b.tube([V((-0.6, sgn * 2.55, z0 + 0.02)), V((-3.0, sgn * 2.55, z0 + 0.02))], 0.12, wood, sides=4,
               profile=sq, up=V((0, 0, 1)))
    # winch wheel (kruirad) near the foot of the tail, axis along X
    wc = tail_bot + V((0.55, 0, 0.75))
    rr = 0.85
    ring_pts = [wc + V((0, rr * math.cos(2 * math.pi * i / 24), rr * math.sin(2 * math.pi * i / 24))) for i in
                range(25)]
    b.tube(ring_pts, 0.05, wood, sides=6, caps=False)
    for k in range(6):
        a = 2 * math.pi * k / 6
        b.tube([wc, wc + V((0, rr * math.cos(a), rr * math.sin(a)))], 0.035, wood, sides=4)
        pe = wc + V((0, (rr + 0.18) * math.cos(a), (rr + 0.18) * math.sin(a)))
        b.tube([wc + V((0, rr * math.cos(a), rr * math.sin(a))), pe], 0.03, wood, sides=4)
    b.tube([wc + V((-0.25, 0, 0)), wc + V((0.25, 0, 0))], 0.09, wood, sides=8)

    return core.finalize(b, sharp_angle=40.0, recenter=False)


def build_sails(name):
    b = core.Builder(name)
    stock_mat = "Metal_Painted_Black"
    lat = "Wood_Painted_White"
    lead = "Wood_Painted_Green"
    R = SPAN / 2
    sq = [(1, 1), (-1, 1), (-1, -1), (1, -1)]
    # cast iron head (askop) around the origin, axis X
    b.tube([V((-0.55, 0, 0)), V((0.5, 0, 0))], 0.36, stock_mat, sides=16)
    b.box(V((-0.35, -0.42, -0.42)), V((0.42, 0.42, 0.42)), stock_mat, bevel=0.08)
    b.lathe([(0.0, 0.5), (0.26, 0.5), (0.3, 0.42)], stock_mat, segments=16,
            m=core.rot_y(math.pi / 2))
    # two stocks through the head, offset along X so they do not intersect each other
    for k, xo in ((0, 0.16), (1, -0.18)):
        along = V((0, 0, 1)) if k == 0 else V((0, 1, 0))
        pts = [along * (-R + 2 * R * i / 12) + V((xo, 0, 0)) for i in range(13)]
        sc = [(lerp(0.33, 0.13, abs(i - 6) / 6) / 1.0, lerp(0.38, 0.15, abs(i - 6) / 6)) for i in range(13)]
        b.tube(pts, 1.0, stock_mat, sides=4, profile=sq, up=V((1, 0, 0)), scale_xy=[(s[0] / 2, s[1] / 2) for s in sc])
    # lattice on each of the four sails
    for k in range(4):
        rot = Matrix.Rotation(k * math.pi / 2, 4, "X")
        xo = 0.16 if k % 2 == 0 else -0.18
        rad = rot @ V((0, 0, 1))
        trail = rot @ V((0, 1, 0))          # rotation is CCW seen from the front: trailing side +Y
        back = V((-1, 0, 0))
        r0, r1 = 2.5, R - 0.1
        nb = 28

        def P(r, t):
            f = (r - r0) / (r1 - r0)
            beta = math.radians(lerp(20.0, 5.0, f))
            return rad * r + trail * (t * math.cos(beta)) + back * (t * math.sin(beta)) + V((xo + 0.02, 0, 0))

        width = 2.0
        for i in range(nb):
            r = lerp(r0 + 0.1, r1 - 0.05, i / (nb - 1))
            a, c = P(r, -0.42), P(r, width)
            b.tube([a, c], 1.0, lat, sides=4, profile=sq, up=rad, scale_xy=[(0.035, 0.03), (0.035, 0.03)])
        for t, th in ((0.7, 0.03), (1.35, 0.03), (width, 0.05)):
            pts = [P(lerp(r0, r1, j / 10), t) + V((0.05, 0, 0)) for j in range(11)]
            b.tube(pts, 1.0, lat, sides=4, profile=sq, up=V((1, 0, 0)), scale_xy=[(th, 0.035)] * 11)
        # inner end rail of the lattice and the leading board (voorzoom)
        b.tube([P(r0, -0.42), P(r0, width)], 1.0, lat, sides=4, profile=sq, up=rad,
               scale_xy=[(0.06, 0.05)] * 2)
        lb = [P(lerp(r0, r1 - 1.0, j / 8), -0.3) + V((0.07, 0, 0)) for j in range(9)]
        b.tube(lb, 1.0, lead, sides=4, profile=sq, up=V((1, 0, 0)), scale_xy=[(0.012, 0.13)] * 9)
        # furled sail canvas rolled along the stock
        cl = [P(lerp(r0 + 0.3, r1 - 0.6, j / 10), 0.32) + V((0.13, 0, 0)) for j in range(11)]
        b.tube(cl, [0.11, 0.13, 0.135, 0.13, 0.12, 0.12, 0.115, 0.11, 0.1, 0.09, 0.08], "Sail_Canvas", sides=8)
    return core.finalize(b, sharp_angle=40.0, recenter=False)


def main():
    args = core.parse_args()
    core.reset_scene()
    body = sails = None
    if core.wanted(args, "windmill"):
        body = build_body("windmill")
        core.ship(body, args, "building", 150000.0, 2000000.0,
                  "Octagonal thatched stage mill. Origin on the tower axis. Attach windmill_sails at "
                  "attach_point_m, pitched up by attach_pitch_deg.",
                  attach_point_m=[round(HUB.x, 4), round(HUB.y, 4), round(HUB.z, 4)],
                  attach_pitch_deg=round(math.degrees(TILT), 2))
    if core.wanted(args, "windmill_sails"):
        sails = build_sails("windmill_sails")
        core.ship(sails, args, "prop", 4500.0, 0.0,
                  "Sail rotor, 28 m span. Pivot at the hub center, axis +X. Dutch mills turn "
                  "counterclockwise seen from the front (from +X); the lattice trails accordingly.")
    if not args.no_preview and body and sails:
        import bpy
        placed = bpy.data.objects.new("sails_placed", sails.data)
        placed.matrix_world = Matrix.Translation(HUB) @ Matrix.Rotation(-TILT, 4, "Y") @ \
            Matrix.Rotation(math.radians(12), 4, "X")
        bpy.context.scene.collection.objects.link(placed)
        preview.standard([body, placed], args, "windmill", az=30.0, el=6.0, lens=35.0,
                         extra_views=[dict(suffix="cap", az=40.0, el=10.0, lens=70.0,
                                           target=V((0.5, 0, 20.5)), dist=22.0),
                                      dict(suffix="stage", az=-30.0, el=12.0, lens=40.0,
                                           target=V((0, 0, 5.0)), dist=24.0)])
        preview.standard([body], args, "windmill_body", az=150.0, el=8.0, lens=35.0)
        preview.standard([sails], args, "windmill_sails", az=20.0, el=5.0, lens=35.0)


if __name__ == "__main__":
    main()
