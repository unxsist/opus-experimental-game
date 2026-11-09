"""SPARK modular hull tiles: riveted blocks of level geometry with deep front relief.

Every block spans x 0..W, z 0..H (meters, the 1 m gameplay grid) and y -3..+1. Origin: the
block's lower-left corner on the gameplay plane (x = 0, y = 0, z = 0). The front face (+Y, toward
the camera) carries the show relief; top, bottom and sides are panelled too because the robot's
light rakes along them. All blocks share an 8-9 cm riveted frame at the perimeter and a 1.5 cm
edge chamfer, so they tile side by side and stacked with a clean plate seam.

  hull_block_1x1, hull_block_2x1, hull_block_2x2_a/_b, hull_block_4x1, hull_block_4x2_a/_b
  hull_top_trim_1   1 m of raised grating walkway that sits on top of a block's front half
  hull_edge_cap     pilaster for an exposed +X side (hull_edge_cap_l is the mirrored -X one)
"""
import math
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import bpy  # noqa: E402
from mathutils import Matrix, Vector  # noqa: E402

from kit import core, hard, preview  # noqa: E402
from kit.core import V, lerp  # noqa: E402
from kit.panel import BARE, BRASS, DARK, GREEN, RUST, Block  # noqa: E402

Y0, Y1 = -3.0, 1.0
FR = 0.09          # frame width at the tile perimeter
RV = 0.014         # frame rivet radius


def base_block(b, W, H):
    """Block with the shared treatment of top (walk surface), underside and sides."""
    blk = Block(b, (0, Y0, 0), (W, Y1, H))
    blk.edge_mat[("+y", "+z")] = BARE          # worn nosing on the walkable front edge
    blk.edge_mat[("+y", "-z")] = BARE
    top, bot = blk["+z"], blk["-z"]
    top.recess(0, W, 0.86, 1.0, 0.0, BARE)     # bare, worn strip behind the nosing
    for i in range(int(round(W))):
        for (y0, y1) in ((-2.94, -2.06), (-1.94, -1.06), (-0.94, 0.78)):
            top.recess(i + 0.06, i + 0.94, y0, y1, 0.012, None, 0.012)
        top.rivet_row(i + 0.0625, 0.925, i + 0.9375, 0.925, 0.0, 0.125, 0.011)
        top.rivet_row(i + 0.03, 0.70, i + 0.03, -0.80, 0.0, 0.25, 0.011)
        top.rivet_row(i + 0.97, 0.70, i + 0.97, -0.80, 0.0, 0.25, 0.011)
        for (y0, y1) in ((-2.90, -1.06), (-0.94, 0.90)):
            bot.recess(i + 0.09, i + 0.91, y0, y1, 0.10, RUST, 0.03)
        bot.rivet_row(i + 0.0625, 0.95, i + 0.9375, 0.95, 0.0, 0.125, 0.012)
        bot.rivet_row(i + 0.045, 0.80, i + 0.045, -0.85, 0.0, 0.1875, 0.012)
        bot.rivet_row(i + 0.955, 0.80, i + 0.955, -0.85, 0.0, 0.1875, 0.012)
    for key in ("+x", "-x"):
        side = blk[key]
        for j in range(int(round(H))):
            for (y0, y1) in ((-2.90, -1.06), (-0.94, 0.90)):
                side.recess(y0, y1, j + 0.09, j + 0.91, 0.06, None, 0.025)
            side.rivet_row(0.95, j + 0.0625, 0.95, j + 0.9375, 0.0, 0.125, 0.012)
            side.rivet_row(0.80, j + 0.045, -0.85, j + 0.045, 0.0, 0.1875, 0.012)
            side.rivet_row(0.80, j + 0.955, -0.85, j + 0.955, 0.0, 0.1875, 0.012)
    return blk


def frame_rivets(F, W, H, dividers_u=(), dividers_v=()):
    """Perimeter rivets on the front frame plus rows on interior divider frames.
    dividers_u: [(u, v0, v1)], dividers_v: [(v, u0, u1)]."""
    F.rivet_rect(0.045, W - 0.045, 0.045, H - 0.045, 0.0, 0.125, RV)
    for (u, v0, v1) in dividers_u:
        F.rivet_row(u, v0, u, v1, 0.0, 0.125, RV)
    for (v, u0, u1) in dividers_v:
        F.rivet_row(u0, v, u1, v, 0.0, 0.125, RV)


def corner_gussets(F, u0, u1, v0, v1, d0, size=0.26, t=0.022, mat=DARK):
    for (cu, su) in ((u0, 1), (u1, -1)):
        for (cv, sv) in ((v0, 1), (v1, -1)):
            tri = [(cu - su * 0.005, cv - sv * 0.005), (cu + su * size, cv - sv * 0.005), (cu - su * 0.005, cv + sv * size)]
            hard.plate(F.b, tri, t + 0.004, mat, m=F.m @ Matrix.Translation((0, 0, d0 - 0.004)), ch=0.005)
            for (a, c) in ((0.07, 0.07), (0.16, 0.05), (0.05, 0.16)):
                F.rivet(cu + su * a * size / 0.26, cv + sv * c * size / 0.26, d0 + t, 0.011)


# ----------------------------------------------------------------------------------------------
def front_1x1(blk):
    F = blk["+y"]
    F.recess(FR, 1 - FR, FR, 1 - FR, 0.10, None, 0.035)
    F.plate(0.18, 0.82, 0.18, 0.82, -0.10, 0.04, DARK, bolt_r=0.018, inset=0.065, ch=0.012)
    for k in range(4):     # pressed stiffening ribs
        F.rbox(0.5, 0.335 + 0.11 * k, -0.058, (0.36, 0.05, 0.022), DARK, 0.009)
    frame_rivets(F, 1, 1)


def front_2x1(blk):
    F = blk["+y"]
    # louvred vent
    F.recess(FR, 1.16, 0.12, 0.88, 0.17, "Rubber_Black", 0.03)
    F.louvres(FR + 0.01, 1.15, 0.15, 0.85, -0.17, 6, DARK, slat=0.10, t=0.016)
    F.box(0.605, 0.645, 0.12, 0.88, -0.172, -0.012, DARK, 0.008)       # mullion
    # instrument panel: one big gauge, a valved riser
    D = 0.13
    F.recess(1.25, 2 - FR, FR, 1 - FR, D, GREEN, 0.03)
    F.gauge(1.47, 0.62, -D, 0.115)
    F.plate(1.36, 1.58, 0.17, 0.30, -D, 0.012, BARE, bolt_r=0.006, inset=0.02, kind="rivet")
    F.pipe_run((1.76, 0.20), (1.76, 0.80), -D + 0.068, 0.040, BRASS, floor_d=-D, flanges=(0.26, 0.74))
    F.wheel(1.76, 0.50, -D + 0.068 + 0.03, R=0.085, stem=0.018)
    F.rivet_rect(1.30, 1.86, 0.14, 0.86, -D, 0.144, 0.009, sides="LB")
    frame_rivets(F, 2, 1, dividers_u=((1.205, 0.17, 0.83),))


def front_2x2_a(blk):
    """Pressure door."""
    F = blk["+y"]
    D = 0.17
    F.recess(0.10, 1.90, 0.10, 1.90, D, None, 0.04)
    F.hatch_round(1.0, 0.97, -D, R=0.56, door_mat=GREEN)
    corner_gussets(F, 0.14, 1.86, 0.14, 1.86, -D, size=0.30)
    F.light_strip(0.72, 1.28, 1.735, 1.815, -D)
    frame_rivets(F, 2, 2)


def front_2x2_b(blk):
    """Patched plating, a barred intake and a pipe trench."""
    F = blk["+y"]
    F.recess(0.10, 0.95, 1.05, 1.90, 0.06)
    F.plate(0.17, 0.88, 1.12, 1.83, -0.06, 0.024, RUST, bolts=False)
    F.rivet_rect(0.215, 0.835, 1.165, 1.785, -0.036, 0.124, 0.011)
    # a later, cruder repair welded over the first patch, slightly off square
    F.rbox(0.60, 1.42, -0.028, (0.36, 0.30, 0.022), DARK, 0.006, rot_n=5.0)
    for (du, dv) in ((-0.14, -0.11), (0.14, -0.11), (-0.14, 0.11), (0.14, 0.11), (0, -0.115), (0, 0.115)):
        ca, sa = math.cos(math.radians(5)), math.sin(math.radians(5))
        F.rivet(0.60 + du * ca - dv * sa, 1.42 + du * sa + dv * ca, -0.017, 0.012)
    F.recess(1.05, 1.90, 1.05, 1.90, 0.20, "Rubber_Black", 0.03)
    F.louvres(1.06, 1.89, 1.08, 1.87, -0.20, 5, DARK, slat=0.12, t=0.016, top_d=-0.07)
    F.grille(1.08, 1.87, 1.06, 1.89, -0.20, bars=6, r=0.016, top_d=-0.028)
    F.box(1.05, 1.90, 1.455, 1.495, -0.05, -0.006, BARE, 0.008)
    D = 0.19
    F.recess(0.10, 1.90, 0.10, 0.95, D, None, 0.035)
    for v, flg in ((0.34, (0.3, 0.72)), (0.68, (0.5,))):
        F.pipe_run((0.30, v), (1.70, v), -D + 0.085, 0.058, BRASS, floor_d=-D, flanges=flg, clamps=(0.14, 0.86))
    F.wheel(1.36, 0.68, -D + 0.085 + 0.045, R=0.10, stem=0.04)
    frame_rivets(F, 2, 2, dividers_v=((1.0, 0.17, 1.83),), dividers_u=((1.0, 1.10, 1.85),))


def front_4x1(blk):
    F = blk["+y"]
    # radiator ribs
    F.recess(0.10, 1.50, 0.10, 0.90, 0.10)
    F.ribs(0.14, 1.46, 0.105, 0.895, -0.104, -0.012, 12, DARK, width=0.05, ch=0.012)
    # pipe trench
    D = 0.19
    F.recess(1.60, 2.95, 0.10, 0.90, D, None, 0.035)
    F.pipe_run((1.76, 0.66), (2.80, 0.66), -D + 0.085, 0.058, BRASS, floor_d=-D, flanges=(0.35,), clamps=(0.75,))
    F.pipe_run((1.76, 0.34), (2.46, 0.34), -D + 0.075, 0.045, BARE, floor_d=-D, flanges=(0.6,), flange_mat=BARE)
    F.wheel(2.36, 0.66, -D + 0.085 + 0.045, R=0.10, stem=0.04)
    F.junction_box(2.60, 2.84, 0.20, 0.44, -D, 0.07,
                   cables=([(2.72, 0.44), (2.72, 0.52, -D + 0.02), (2.66, 0.585, -D + 0.02), (2.66, 0.60, -D - 0.02)],))
    # access hatch
    F.recess(3.05, 3.90, 0.10, 0.90, 0.10, GREEN, 0.03)
    F.hatch_rect(3.15, 3.80, 0.19, 0.81, -0.10, GREEN)
    frame_rivets(F, 4, 1, dividers_u=((1.55, 0.17, 0.83), (3.0, 0.17, 0.83)))


def front_4x2_a(blk):
    """Machine wall: big louvred intake, riser pipes, service panels."""
    F = blk["+y"]
    D = 0.22
    F.recess(0.12, 1.70, 0.22, 1.78, D, "Rubber_Black", 0.04)
    for (ua, ub, skip, loose) in ((0.13, 0.63, (), ()), (0.63, 1.17, (6,), (7,)), (1.17, 1.69, (), ())):
        for k in range(10):
            if k in skip:
                continue
            v = lerp(0.26, 1.74, (k + 0.5) / 10)
            if k in loose:      # one slat has dropped at one end
                F.rbox((ua + ub) / 2 + 0.01, v - 0.085, -D + 0.075, (ub - ua - 0.03, 0.13, 0.018), DARK, 0.003, rot_u=-38,
                       rot_n=-17)
            else:
                F.rbox((ua + ub) / 2, v, -D + 0.10, (ub - ua + 0.02, 0.13, 0.018), DARK, 0.003, rot_u=-38)
    for u in (0.63, 1.17):
        F.box(u - 0.025, u + 0.025, 0.22, 1.78, -D - 0.004, -0.012, DARK, 0.01)
    F.rivet_rect(0.075, 1.745, 0.165, 1.835, 0.0, 0.14, 0.012)
    # riser pipes
    D2 = 0.20
    F.recess(1.86, 2.56, 0.10, 1.90, D2, None, 0.035)
    for k, (u, r, mat) in enumerate(((2.00, 0.062, BRASS), (2.21, 0.062, BRASS), (2.405, 0.045, BARE))):
        F.pipe_run((u, 0.26 + 0.05 * k), (u, 1.74 - 0.07 * k), -D2 + r + 0.03, r, mat, floor_d=-D2,
                   flanges=(0.3 + 0.14 * k, 0.75) if k < 2 else (0.5,), clamps=(0.52,), flange_mat=mat)
    # service panels
    F.recess(2.72, 3.88, 1.08, 1.90, 0.10, GREEN, 0.03)
    F.hatch_rect(2.82, 3.44, 1.17, 1.81, -0.10, GREEN)
    F.gauge(3.66, 1.63, -0.10, 0.085)
    F.gauge(3.66, 1.36, -0.10, 0.06)
    F.recess(2.72, 3.88, 0.10, 0.94, 0.07)
    F.light_strip(2.84, 3.76, 0.76, 0.84, -0.07)
    F.rbox(3.07, 0.43, -0.060, (0.46, 0.44, 0.028), RUST, 0.006, rot_n=-3.5)
    for (du, dv) in ((-0.19, -0.18), (0.19, -0.18), (-0.19, 0.18), (0.19, 0.18), (0, -0.18), (0, 0.18), (-0.19, 0), (0.19, 0)):
        ca, sa = math.cos(math.radians(-3.5)), math.sin(math.radians(-3.5))
        F.rivet(3.07 + du * ca - dv * sa, 0.43 + du * sa + dv * ca, -0.046, 0.012)
    F.junction_box(3.44, 3.74, 0.22, 0.50, -0.07, 0.045,
                   cables=([(3.52, 0.50), (3.52, 0.60, -0.05), (3.58, 0.66, -0.05), (3.58, 0.70, -0.09)],
                           [(3.66, 0.50), (3.66, 0.62, -0.05), (3.70, 0.66, -0.05), (3.70, 0.70, -0.09)]))
    frame_rivets(F, 4, 2, dividers_u=((1.78, 0.17, 1.83), (2.64, 0.17, 1.83)), dividers_v=((1.01, 2.76, 3.84),))


def front_4x2_b(blk):
    """Boiler bay: a strapped drum half sunk into a deep recess."""
    F = blk["+y"]
    D = 0.36
    F.recess(0.24, 3.76, 0.34, 1.66, D, None, 0.05)
    R = 0.44
    zc = 1.0
    dc = -D - 0.105     # drum axis sits behind the bay floor
    ax = F.vec(1, 0)
    prof = [(0.0, 0.0), (R * 0.45, 0.03), (R * 0.80, 0.10), (R * 0.96, 0.19), (R, 0.27), (R, 2.73), (R * 0.96, 2.81),
            (R * 0.80, 2.90), (R * 0.45, 2.97), (0.0, 3.0)]
    hard.lathe(F.b, prof, F.P(0.5, zc, dc), ax, GREEN, 56, ref=F.N)
    for u in (0.95, 1.65, 2.35, 3.05):     # straps
        hard.ring(F.b, F.P(u - 0.045, zc, dc), ax, R - 0.01, R + 0.016, 0.09, BARE, seg=56, ch=0.006, ref=F.N)
        for k in range(-3, 4):
            a = math.radians(90 + k * 17)
            hard.rivet(F.b, F.P(u, zc + (R + 0.016) * math.cos(a), dc + (R + 0.016) * math.sin(a)),
                       F.vec(0, math.cos(a), math.sin(a)), 0.012)
    # manhole on the drum crown
    hard.lathe(F.b, [(0, -0.05), (0.15, -0.05), (0.15, 0.012), (0.135, 0.026), (0, 0.03)], F.P(2.0, zc, dc + R), F.N,
               BARE, 24, ref=F.U)
    hard.bolt_circle(F.b, F.P(2.0, zc, dc + R + 0.012), F.N, 0.118, 8, 0.011, BARE)
    # feed pipes from the drum up into the bay wall, and a gauge
    for u, r in ((1.30, 0.05), (2.70, 0.05)):
        F.tube([(u, zc + 0.30, dc + 0.2), (u, zc + 0.30, -0.125), (u, zc + 0.34, -0.10), (u, zc + 0.40, -0.09),
                (u, 1.70, -0.09)], r, BRASS, sides=14)
        hard.flange(F.b, F.P(u, 1.52, -0.09), F.vec(0, 1), r, BRASS, width=0.03, t=0.03, bolts=6, bolt_mat=BARE, ref=F.N)
    hard.handwheel(F.b, F.P(2.70, 1.55, -0.09 + 0.045), F.N, 0.085, 0.03, BARE, ref=F.U)
    F.gauge(0.62, 1.42, -D, 0.085)
    F.tube([(0.62, 1.42, -D + 0.01), (0.62, 1.30, -D + 0.02), (0.70, 1.22, -D + 0.02)], 0.014, BRASS, sides=8)
    # saddles under the drum
    for u in (1.30, 2.70):
        F.box(u - 0.07, u + 0.07, 0.34, 0.60, -D - 0.004, -D + 0.14, DARK, 0.012)
    # plating around the bay
    F.recess(0.10, 3.90, 1.76, 1.90, 0.035, None, 0.02)
    F.recess(0.10, 3.90, 0.10, 0.24, 0.035, None, 0.02)
    F.light_strip(1.60, 2.40, 1.795, 1.865, -0.035)
    F.rivet_rect(0.165, 3.835, 0.29, 1.71, 0.0, 0.14, 0.013)
    frame_rivets(F, 4, 2)


FRONTS = {
    "hull_block_1x1": (1, 1, front_1x1, "Filler block: deep recessed panel with a bolted, rib-pressed plate."),
    "hull_block_2x1": (2, 1, front_2x1, "Louvred vent and a green instrument panel with a gauge and a valved brass riser."),
    "hull_block_2x2_a": (2, 2, front_2x2_a, "Pressure door with handwheel in a deep recess, corner gussets, "
                                            "Emissive_Line strip above the door."),
    "hull_block_2x2_b": (2, 2, front_2x2_b, "Rust patch plate, barred intake, trench with two brass pipes."),
    "hull_block_4x1": (4, 1, front_4x1, "Radiator ribs, pipe trench with junction box, green access hatch."),
    "hull_block_4x2_a": (4, 2, front_4x2_a, "Machine wall: big louvred intake, riser pipes, service panels with "
                                            "hatch, gauges and an Emissive_Line strip."),
    "hull_block_4x2_b": (4, 2, front_4x2_b, "Boiler bay: strapped green drum half sunk in a 0.36 m recess, brass "
                                            "feed pipes, Emissive_Line strip."),
}


def build_block(name):
    W, H, fn, note = FRONTS[name]
    b = core.Builder(name)
    blk = base_block(b, W, H)
    fn(blk)
    blk.build()
    return core.finalize(b, sharp_angle=50.0), W, H, note


# ----------------------------------------------------------------------------------------------
def build_top_trim(name="hull_top_trim_1"):
    """1 m of raised grating walkway for the front half of a block top: x 0..1, y -1..1, z 0..0.1."""
    b = core.Builder(name)
    H = 0.10
    ya, yb = -1.0, 1.0
    # kick plate lip along the front, angle-iron curb at the back, cross bearers at both ends
    hard.cbox(b, (0, yb - 0.05, 0), (1, yb, H + 0.035), DARK, 0.01)
    hard.cbox(b, (0, ya, 0), (1, ya + 0.05, H), DARK, 0.01)
    for x0 in (0.0, 0.955):
        hard.cbox(b, (x0, ya + 0.045, 0.0), (x0 + 0.045, yb - 0.045, H - 0.002), DARK, 0.008)
    hard.cbox(b, (0.48, ya + 0.045, 0.0), (0.52, yb - 0.045, H - 0.034), DARK, 0.006)
    hard.grating(b, 0.04, 0.96, ya + 0.045, yb - 0.045, H, 0.032, BARE, pitch=0.0418, bar=0.007, cross=0.146)
    for x in (0.0625 + 0.125 * k for k in range(8)):
        hard.rivet(b, (x, yb, H * 0.5), (0, 1, 0), 0.012)
        hard.rivet(b, (x, yb - 0.025, H + 0.035), (0, 0, 1), 0.009)
    # one low stanchion with a toe rail per meter (owned at the x = 0 end)
    hard.lathe(b, [(0, 0), (0.030, 0), (0.030, 0.012), (0.019, 0.02), (0.019, 0.135), (0.026, 0.142), (0.026, 0.165),
                   (0.019, 0.172), (0, 0.172)], (0.06, yb - 0.025, H + 0.03), (0, 0, 1), BARE, 12)
    b.tube([(0.0, yb - 0.025, H + 0.19), (1.0, yb - 0.025, H + 0.19)], 0.014, BARE, sides=10)
    return core.finalize(b, sharp_angle=50.0)


def build_edge_cap(name, sgn=1):
    """Riveted pilaster that covers an exposed block side: contact plane x = 0, body toward +x
    (sgn = 1) or -x (sgn = -1); z 0..1, y -3..+1."""
    b = core.Builder(name)
    T = 0.16
    blk = Block(b, (0, Y0, 0), (T, Y1, 1), ch=0.015)
    F = blk["+y"]
    F.recess(0.035, T - 0.035, 0.10, 0.90, 0.03, None, 0.02)
    S = blk["+x"]
    for (y0, y1) in ((-2.90, -1.06), (-0.94, 0.90)):
        S.recess(y0, y1, 0.10, 0.90, 0.05, RUST, 0.03)
    S.ribs(-0.90, 0.86, 0.105, 0.895, -0.054, -0.006, 5, DARK, width=0.05, ch=0.012)
    S.rivet_row(0.95, 0.0625, 0.95, 0.9375, 0.0, 0.125, 0.013)
    S.rivet_row(0.80, 0.05, -0.85, 0.05, 0.0, 0.1875, 0.012)
    S.rivet_row(0.80, 0.95, -0.85, 0.95, 0.0, 0.1875, 0.012)
    for v in (0.05, 0.95):
        F.rivet(T / 2, v, 0.0, 0.013)
    blk.edge_mat[("+y", "+x")] = BARE
    blk.build()
    # flange feet clamping the cap to the block, top and bottom
    for z0 in (0.0, 0.94):
        hard.cbox(b, (T - 0.004, 0.55, z0), (T + 0.03, 0.97, z0 + 0.06), BARE, 0.008)
    if sgn < 0:
        for v in b.bm.verts:
            v.co.x = -v.co.x
        import bmesh
        bmesh.ops.reverse_faces(b.bm, faces=b.bm.faces[:])
    return core.finalize(b, sharp_angle=50.0)


# ----------------------------------------------------------------------------------------------
def place(obj, x, z, y=0.0):
    o = bpy.data.objects.new(obj.name + "_i", obj.data)
    o.location = core.scene_pos((x, y, z))
    bpy.context.scene.collection.objects.link(o)
    return o


def main():
    args = core.parse_args()
    core.reset_scene()
    built = {}
    for name in FRONTS:
        obj, W, H, note = build_block(name)
        built[name] = obj
        if core.wanted(args, name):
            core.ship(obj, args, "tile", "lower-left corner on the gameplay plane: x = 0 (left), y = 0, z = 0 (bottom)",
                      note + " Spans y -3..+1; rivets stand up to 1 cm proud of the nominal box.",
                      tile_size_m=[W, 4, H], grid_cells=[W, H])
            preview.shots(obj, args, name, color="amber" if name.endswith("_b") or "2x1" in name else "cyan",
                          lit_az=80, lit_el=7, day_az=58, day_el=24, lens=60, light_pos=(0.2, 0.18, 0.75),
                          light_power=0.45)
    trim = build_top_trim()
    built["hull_top_trim_1"] = trim
    if core.wanted(args, "hull_top_trim_1"):
        core.ship(trim, args, "tile", "x = 0 (left end), y = 0 (gameplay plane), z = 0 (sits on the block top)",
                  "Raised bar-grating walkway, 1 m wide, covers y -1..+1, deck 0.10 m above the block top, kick "
                  "plate and a low toe rail with one stanchion (at the x = 0 end) along the front. Tiles in X.",
                  tile_size_m=[1, 2, 0.1], deck_height_m=0.10)
        preview.shots(trim, args, "hull_top_trim_1", color="cyan", lit_az=70, lit_el=22, day_az=58, day_el=28,
                      lens=60, light_pos=(0.3, 0.3, 3.0), light_power=0.5)
    for name, sgn in (("hull_edge_cap", 1), ("hull_edge_cap_l", -1)):
        cap = build_edge_cap(name, sgn)
        built[name] = cap
        if core.wanted(args, name):
            core.ship(cap, args, "tile", "contact plane x = 0 against the block side, y = 0, z = 0 (bottom)",
                      "Pilaster for an exposed %s block side: 0.16 m thick, 1 m tall, y -3..+1, stack in Z. "
                      "Ribbed rust recesses on the outer face." % ("+X (right)" if sgn > 0 else "-X (left)"),
                      tile_size_m=[0.16, 4, 1])
    if core.wanted(args, "hull_edge_cap"):
        preview.shots(built["hull_edge_cap"], args, "hull_edge_cap", color="amber", lit_az=40, lit_el=10, day_az=35,
                      day_el=20, lens=60, light_pos=(2.5, 0.25, 0.7), light_power=0.5)
    if not args.only or "hull_assembly" in args.only:
        # tiling check: a wall made of every block, with trims and caps
        objs = [place(built["hull_block_4x2_a"], 0, 0), place(built["hull_block_2x2_a"], 4, 0),
                place(built["hull_block_4x2_b"], 6, 0), place(built["hull_block_2x2_b"], 0, 2),
                place(built["hull_block_2x1"], 2, 2), place(built["hull_block_1x1"], 2, 3),
                place(built["hull_block_1x1"], 3, 3), place(built["hull_block_4x1"], 4, 2),
                place(built["hull_block_2x1"], 8, 2), place(built["hull_block_1x1"], 4, 3),
                place(built["hull_block_2x1"], 5, 3)]
        objs += [place(trim, x, 4) for x in (0, 1, 2, 3, 4)] + [place(trim, x, 3) for x in (7, 8, 9)]
        objs += [place(built["hull_edge_cap"], 10, z) for z in (0, 1, 2)]
        objs += [place(built["hull_edge_cap_l"], 0, z) for z in (0, 1, 2, 3)]
        preview.shots(objs, args, "hull_assembly", color="cyan", lit_az=82, lit_el=6, day_az=66, day_el=20, lens=50,
                      light_pos=(0.42, 0.10, 0.62), light_power=0.16)
        preview.shots(objs, args, "hull_assembly_amber", color="amber", lit_az=96, lit_el=12, day=False, lens=50,
                      light_pos=(0.75, 0.07, 0.95), light_power=0.12)


if __name__ == "__main__":
    main()
