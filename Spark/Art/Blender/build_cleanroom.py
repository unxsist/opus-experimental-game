"""SPARK level 4 kit, THE CLEANROOM: "White. Silent. Spotless. You are the dirtiest thing that has
ever been in here." A semiconductor fab crossed with an operating theatre, built by the same
engineers as the dark halls: seamless white enamel with fine shadow gaps, luminous panels, brushed
steel, hazard yellow as the only loud color, brass fittings and bolts where things are fastened.

Every asset is the `cr_` counterpart of a dark-hall asset (same name after the prefix, same origin,
same outer dimensions), or a new themed set piece:

  cr_hull_block_*            ground tiles (x 0..W, z 0..H, y -3..+1; origin lower-left on y = 0)
  cr_hull_top_trim_1         perforated raised-floor walkway edge, cr_hull_edge_cap(_l)
  cr_platform_grate_2/3/4    white composite walkways (walk surface z = 0, left end, y = 0)
  cr_lamp_post               inspection light mast (bottom center, light at z = 2.24)
  cr_bg_wall_panel_8x8       back wall tile (x 0..8, z 0..8, y -1.2..0)
  cr_bg_a/_b/_c              far set pieces (ground center)
  cr_prop_a/_b/_c/_d         mid-distance props (floor center)
  cr_deco_a/_b/_c            small things on the walkways (floor center)
  cr_hang_a/_b               hanging things (origin at the top)
  cr_fg_a                    foreground gantry leg (bottom center)

White on white only reads through depth, so every form carries 2.4 cm dark shadow gaps, steel
trims and stepped planes. All glass slots are opaque in the engine: "glass-fronted" things show
their contents in front of a dark or frosted back pane, with a sash left ajar.
"""
import math
import os
import random
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import bmesh  # noqa: E402
import bpy  # noqa: E402
from mathutils import Matrix, Vector  # noqa: E402

from kit import core, hard, preview  # noqa: E402
from kit.core import V, lerp  # noqa: E402
from kit.panel import Block, Face  # noqa: E402

WHITE, STEEL, CHROME = "Paint_White", "Steel_Brushed", "Chrome"
FROST, GDARK, GBLACK = "Glass_Frost", "Glass_Dark", "Glass_Black"
LIGHT, HAZ, CARBON = "Light_Panel", "Hazard_Paint", "Carbon"
RUBBER, BARE, BRASS, RED = "Rubber_Black", "Metal_Bare", "Metal_Brass", "Enamel_Red"
LAMP = "Emissive_Lamp"
XZ = Matrix(((1, 0, 0, 0), (0, 0, -1, 0), (0, 1, 0, 0), (0, 0, 0, 1)))   # local (x, y, z) -> world (x, -z, y)
X, Y, Z = V((1, 0, 0)), V((0, 1, 0)), V((0, 0, 1))
Y0, Y1 = -3.0, 1.0
GAP = 0.024        # the shadow gap between enamel panels, everywhere


# ----------------------------------------------------------------------------------------------
# Shared vocabulary
# ----------------------------------------------------------------------------------------------
def gap(F, u0, u1, v0, v1, depth=0.022):
    F.recess(u0, u1, v0, v1, depth, CARBON, 0.004)


def vgap(F, u, v0, v1, w=GAP, depth=0.022):
    gap(F, u - w / 2, u + w / 2, v0, v1, depth)


def hgap(F, v, u0, u1, w=GAP, depth=0.022):
    gap(F, u0, u1, v - w / 2, v + w / 2, depth)


def gap_ring(F, u0, u1, v0, v1, w=GAP, depth=0.022):
    """A panel outline: four gaps with the given OUTER rectangle."""
    gap(F, u0, u0 + w, v0, v1, depth)
    gap(F, u1 - w, u1, v0, v1, depth)
    gap(F, u0, u1, v0, v0 + w, depth)
    gap(F, u0, u1, v1 - w, v1, depth)


def clip_poly(poly, a, b, c):
    """The part of a 2D polygon where a*x + b*y + c >= 0."""
    out = []
    n = len(poly)
    for i in range(n):
        p, q = poly[i], poly[(i + 1) % n]
        fp, fq = a * p[0] + b * p[1] + c, a * q[0] + b * q[1] + c
        if fp >= 0:
            out.append(p)
        if (fp > 0 > fq) or (fp < 0 < fq):
            t = fp / (fp - fq)
            out.append((p[0] + (q[0] - p[0]) * t, p[1] + (q[1] - p[1]) * t))
    clean = []
    for p in out:
        if not clean or math.hypot(p[0] - clean[-1][0], p[1] - clean[-1][1]) > 1e-5:
            clean.append(p)
    if len(clean) > 1 and math.hypot(clean[0][0] - clean[-1][0], clean[0][1] - clean[-1][1]) < 1e-5:
        clean.pop()
    return clean


def hazard_m(b, m, u0, u1, v0, v1, t=0.012, pitch=0.2, lean=1.0, base=CARBON):
    """Hazard-striped plate in the local XY plane of matrix m (z = out of the surface): a dark base
    with raised yellow diagonals. The only loud color in the place."""
    hard.cbox(b, (u0, v0, -0.004), (u1, v1, t), base, 0.004, m=m)
    e = 0.006
    rect = [(u0 + e, v0 + e), (u1 - e, v0 + e), (u1 - e, v1 - e), (u0 + e, v1 - e)]
    h = v1 - v0
    a = u0 - abs(lean) * h - pitch
    while a < u1 + abs(lean) * h:
        p = clip_poly(rect, 1.0, -lean, lean * v0 - a)
        p = clip_poly(p, -1.0, lean, a + pitch / 2 - lean * v0)
        if len(p) >= 3 and abs(hard.poly_area(p)) > 2e-5:
            hard.plate(b, p, 0.005, HAZ, m=m @ Matrix.Translation((0, 0, t - 0.0015)), ch=0.0015)
        a += pitch


def hazard(F, u0, u1, v0, v1, d0, t=0.012, pitch=0.2, lean=1.0, base=CARBON):
    hazard_m(F.b, F.m @ Matrix.Translation((0, 0, d0)), u0, u1, v0, v1, t, pitch, lean, base)


def light(F, u0, u1, v0, v1, d0, t=0.02, m=0.02, housing=STEEL):
    """A luminous panel as a designed fixture: steel housing, a dark reveal, the diffuser."""
    F.box(u0, u1, v0, v1, d0 - 0.004, d0 + t, housing, 0.006)
    F.box(u0 + m, u1 - m, v0 + m, v1 - m, d0 + t - 0.006, d0 + t + 0.005, LIGHT, 0.003)


def fasteners(F, u0, u1, v0, v1, d=0.0, r=0.012, mat=STEEL, inset=0.05, kind="bolt"):
    for u in (u0 + inset, u1 - inset):
        for v in (v0 + inset, v1 - inset):
            (F.bolt if kind == "bolt" else F.rivet)(u, v, d, r, mat)


def steel_hatch(F, u0, u1, v0, v1, d0, handle=True, bolt_mat=BRASS):
    """Brushed service hatch on quarter-turn brass fasteners, in a recess whose floor is at d0."""
    F.plate(u0, u1, v0, v1, d0, 0.014, STEEL, bolts=True, bolt_r=0.013, inset=0.05, bolt_mat=bolt_mat, ch=0.005)
    F.box(u0 + 0.10, u1 - 0.10, v0 + 0.10, v1 - 0.10, d0 + 0.010, d0 + 0.021, STEEL, 0.007)     # pressed centre
    if handle:
        w = min(0.34, (u1 - u0) * 0.4)
        F.handle((u0 + u1) / 2, lerp(v0, v1, 0.5), d0 + 0.021, length=w, vertical=False, r=0.009, stand=0.012,
                 mat=STEEL)


def face_at(b, key, mn, mx):
    return Face(b, key, V(mn), V(mx))


def ring_tube(b, c, axis, r, tr, mat, n=32, sides=6, ref=None):
    m = hard.axis_matrix(c, axis, ref)
    pts = [m @ V((r * math.cos(2 * math.pi * k / n), r * math.sin(2 * math.pi * k / n), 0)) for k in range(n)]
    b.tube(pts + [pts[0]], tr, mat, sides=sides, caps=False)


def bar(b, p0, p1, w, mat, h=None, up=None):
    """Square (or w x h) bar between two points."""
    h = h or w
    p0, p1 = V(p0), V(p1)
    d = (p1 - p0).normalized()
    if up is None:
        up = Z if abs(d.z) < 0.9 else X
    b.tube([p0, p1], 1.0, mat, sides=4, profile=[(1, 1), (-1, 1), (-1, -1), (1, -1)], up=up,
           scale_xy=[(h / 2, w / 2)] * 2, smooth=False)


# ----------------------------------------------------------------------------------------------
# 1. Ground tiles
# ----------------------------------------------------------------------------------------------
def cr_block(b, W, H):
    """White enamel block. Tile seams are dark V grooves (the same shadow gap as inside the tiles),
    the walkable front edge is a steel nosing with a painted safety line behind it, the underside
    carries a luminous strip so blocks overhead become a lit ceiling."""
    blk = Block(b, (0, Y0, 0), (W, Y1, H), mat=WHITE, ch=0.015, bevel=0.02)
    blk.edge_mat[("+y", "+z")] = STEEL
    for k in (("+y", "-z"), ("+y", "+x"), ("+y", "-x")):
        blk.edge_mat[k] = CARBON
    top, bot = blk["+z"], blk["-z"]
    top.recess(0, W, 0.84, 1.0, 0.0, STEEL)
    top.recess(0, W, 0.70, 0.76, 0.0, HAZ)
    for i in range(1, int(round(W))):
        vgap(top, i, -2.95, 0.66)
    for y in (-2.0, -1.0, 0.0):
        hgap(top, y, 0.03, W - 0.03)
    bot.recess(0.10, W - 0.10, 0.18, 0.66, 0.02, STEEL, 0.008)
    bot.recess(0.14, W - 0.14, 0.22, 0.62, 0.032, LIGHT, 0.006)
    for y in (-2.0, -1.0, -0.1):
        hgap(bot, y, 0.03, W - 0.03)
    for key in ("+x", "-x"):
        s = blk[key]
        for y in (-2.0, -1.0, 0.0):
            vgap(s, y, 0.03, H - 0.03)
        for j in range(1, int(round(H))):
            hgap(s, j, -2.95, 0.95)
    return blk


def front_1x1(blk):
    """Quiet filler: one enamel panel a hair back from its frame, a steel service slot."""
    F = blk["+y"]
    F.recess(0.09, 0.91, 0.27, 0.91, 0.026, None, 0.022)
    fasteners(F, 0.09, 0.91, 0.27, 0.91, -0.026, 0.011, STEEL, inset=0.06)
    F.recess(0.60, 0.80, 0.755, 0.815, 0.034, GBLACK, 0.004)                  # label window
    F.recess(0.09, 0.91, 0.09, 0.19, 0.03, STEEL, 0.008)                      # return-air skirting
    for k in range(11):
        u = 0.20 + 0.06 * k
        F.box(u - 0.011, u + 0.011, 0.108, 0.172, -0.034, -0.025, CARBON, 0.003)


def front_2x1(blk):
    """Steel service hatch, a louvred return-air grille under a status light."""
    F = blk["+y"]
    F.recess(0.10, 1.10, 0.10, 0.90, 0.034, None, 0.012)
    steel_hatch(F, 0.16, 1.04, 0.16, 0.84, -0.034)
    vgap(F, 1.17, 0.05, 0.95)
    F.recess(1.24, 1.90, 0.10, 0.66, 0.12, CARBON, 0.02)
    F.louvres(1.25, 1.89, 0.12, 0.64, -0.12, 6, STEEL, slat=0.085, t=0.012)
    F.recess(1.24, 1.90, 0.76, 0.90, 0.03, STEEL, 0.008)
    F.box(1.27, 1.87, 0.79, 0.87, -0.034, -0.012, LIGHT, 0.004)


def front_2x2_a(blk):
    """Pass-through airlock port over a hazard kick plate."""
    F = blk["+y"]
    D = 0.14
    F.recess(0.12, 1.88, 0.46, 1.88, D, None, 0.03)
    cu, cv, R = 1.0, 1.10, 0.52
    F.lathe([(R - 0.02, -0.004), (R + 0.11, -0.004), (R + 0.11, 0.035), (R + 0.09, 0.055), (R + 0.012, 0.055),
             (R - 0.004, 0.040), (R - 0.02, 0.040)], cu, cv, -D, STEEL, 48)
    for k in range(16):
        a = 2 * math.pi * (k + 0.5) / 16
        F.bolt(cu + (R + 0.06) * math.cos(a), cv + (R + 0.06) * math.sin(a), -D + 0.055, 0.016, BRASS)
    F.lathe([(R * 0.985, 0.0), (R * 0.985, 0.030), (R * 0.90, 0.052), (R * 0.70, 0.068), (0.25, 0.074)],
            cu, cv, -D, WHITE, 48)
    F.lathe([(0.25, 0.074), (0.25, 0.088), (0.235, 0.100), (0.195, 0.100), (0.185, 0.086)], cu, cv, -D, STEEL, 40)
    F.lathe([(0.185, 0.086), (0.10, 0.092), (0.0, 0.094)], cu, cv, -D, GDARK, 40)
    for k in range(4):                                   # locking dogs
        a = math.radians(45 + 90 * k)
        F.rbox(cu + (R - 0.04) * math.cos(a), cv + (R - 0.04) * math.sin(a), -D + 0.075, (0.20, 0.07, 0.05), STEEL,
               0.008, rot_n=math.degrees(a))
    for s in (0.30, -0.30):                              # brass hinge barrels on steel arms
        F.box(cu - R - 0.16, cu - R * 0.62, cv + s - 0.035, cv + s + 0.035, -D + 0.02, -D + 0.085, STEEL, 0.008)
        F.tube([(cu - R - 0.13, cv + s - 0.075, -D + 0.07), (cu - R - 0.13, cv + s + 0.075, -D + 0.07)], 0.034, BRASS,
               sides=12)
    light(F, 0.62, 1.38, 1.765, 1.845, -D)
    F.recess(0.12, 1.88, 0.10, 0.36, 0.034, CARBON, 0.008)
    hazard(F, 0.135, 1.865, 0.115, 0.345, -0.034)
    F.rivet_rect(0.065, 1.935, 0.41, 1.935, 0.0, 0.208, 0.011, STEEL, sides="LRT")
    F.box(1.50, 1.74, 0.56, 0.64, -D - 0.004, -D + 0.008, GBLACK, 0.003)             # port label
    for k in range(3):
        F.box(0.28 + 0.07 * k, 0.32 + 0.07 * k, 0.58, 0.62, -D - 0.004, -D + 0.008, LIGHT if k < 2 else CARBON, 0.003)


def front_2x2_b(blk):
    """Filter bank over a cable tray."""
    F = blk["+y"]
    for (ua, ub) in ((0.12, 0.96), (1.04, 1.88)):
        F.recess(ua, ub, 1.04, 1.88, 0.03, STEEL, 0.01)
        F.recess(ua + 0.06, ub - 0.06, 1.10, 1.82, 0.13, CARBON, 0.012)
        F.ribs(ua + 0.075, ub - 0.075, 1.105, 1.815, -0.134, -0.05, 12, WHITE, width=0.028, ch=0.008)
        fasteners(F, ua, ub, 1.04, 1.88, -0.03, 0.011, BRASS, inset=0.03)
    D = 0.17
    F.recess(0.12, 1.88, 0.10, 0.94, D, None, 0.03)
    for u in (0.42, 1.0, 1.58):                           # tray rungs
        F.box(u - 0.03, u + 0.03, 0.14, 0.90, -D - 0.004, -D + 0.026, STEEL, 0.006)
    for v, r in ((0.80, 0.026), (0.735, 0.026), (0.67, 0.02)):
        F.tube([(0.11, v, -D + 0.026 + r), (1.89, v, -D + 0.026 + r)], r, RUBBER, sides=10)
    F.pipe_run((0.11, 0.50), (1.89, 0.50), -D + 0.068, 0.042, STEEL, floor_d=-D, elbow0=False, elbow1=False,
               flanges=(0.30, 0.74), collar_mat=STEEL, flange_mat=STEEL)
    F.pipe_run((0.30, 0.27), (1.70, 0.27), -D + 0.055, 0.026, BRASS, floor_d=-D, flanges=(), clamps=(0.2, 0.8),
               collar_mat=STEEL)
    F.wheel(1.0, 0.27, -D + 0.055 + 0.02, R=0.075, stem=0.03, mat=STEEL)
    for u in (0.42, 1.0, 1.58):                           # keepers over the cable bundle
        F.box(u - 0.022, u + 0.022, 0.635, 0.84, -D + 0.07, -D + 0.085, STEEL, 0.004)


def front_4x1(blk):
    """A long luminous strip, a hazard kick plate, a steel hatch with a brass gauge."""
    F = blk["+y"]
    F.recess(0.12, 2.58, 0.58, 0.86, 0.034, STEEL, 0.01)
    F.box(0.16, 2.54, 0.62, 0.82, -0.038, -0.012, LIGHT, 0.005)
    for u in (0.955, 1.745):
        F.box(u - 0.012, u + 0.012, 0.60, 0.84, -0.036, -0.006, STEEL, 0.004)
    F.recess(0.12, 2.58, 0.10, 0.34, 0.034, CARBON, 0.008)
    hazard(F, 0.135, 2.565, 0.115, 0.325, -0.034)
    vgap(F, 2.67, 0.05, 0.95)
    F.recess(2.76, 3.90, 0.10, 0.90, 0.045, None, 0.014)
    F.plate(2.82, 3.84, 0.16, 0.84, -0.045, 0.014, STEEL, bolts=True, bolt_r=0.013, inset=0.05, bolt_mat=BRASS, ch=0.005)
    F.box(2.92, 3.28, 0.26, 0.74, -0.035, -0.024, STEEL, 0.007)
    F.handle(3.10, 0.50, -0.024, length=0.30, vertical=True, r=0.009, stand=0.012, mat=STEEL)
    F.gauge(3.56, 0.60, -0.035, 0.075)
    F.box(3.44, 3.68, 0.30, 0.38, -0.034, -0.026, CARBON, 0.003)


def cassette(F, u0, v0, w, h, d0, depth=0.2, n=8, count=None):
    """An open wafer cassette: enamel cheeks, steel top and base, chrome wafers edge-on."""
    F.box(u0, u0 + 0.032, v0, v0 + h, d0 - 0.004, d0 + depth, WHITE, 0.006)
    F.box(u0 + w - 0.032, u0 + w, v0, v0 + h, d0 - 0.004, d0 + depth, WHITE, 0.006)
    F.box(u0 + 0.026, u0 + w - 0.026, v0 + h - 0.05, v0 + h - 0.008, d0 - 0.004, d0 + depth - 0.006, STEEL, 0.005)
    F.box(u0 + 0.026, u0 + w - 0.026, v0 + 0.006, v0 + 0.04, d0 - 0.004, d0 + depth - 0.006, STEEL, 0.005)
    F.box(u0 + w / 2 - 0.07, u0 + w / 2 + 0.07, v0 + h - 0.012, v0 + h + 0.022, d0 + 0.04, d0 + depth - 0.04, BRASS, 0.005)
    count = n if count is None else count
    for k in range(count):
        v = lerp(v0 + 0.075, v0 + h - 0.085, k / (n - 1))
        F.box(u0 + 0.024, u0 + w - 0.024, v - 0.007, v + 0.007, d0 + 0.012, d0 + depth - 0.025, CHROME, 0.003)


def front_4x2_a(blk):
    """Set piece: a glass-fronted wafer bay with the sash left ajar, and a control column."""
    F = blk["+y"]
    D = 0.30
    F.recess(0.14, 2.86, 0.30, 1.86, D - 0.04, STEEL, 0.02)
    F.recess(0.18, 2.82, 0.34, 1.82, D, GDARK, 0.008)
    F.box(0.175, 2.825, 1.045, 1.085, -D - 0.004, -0.07, STEEL, 0.006)                  # shelf
    for row, v0 in enumerate((0.36, 1.105)):
        for col in range(3):
            if (row, col) == (0, 1):
                continue                                                               # one cassette is out
            cassette(F, 0.27 + 0.62 * col, v0, 0.50, 0.60, -D, n=8, count=5 if (row, col) == (1, 2) else None)
    F.box(0.22, 2.06, 1.755, 1.80, -D + 0.03, -0.09, LIGHT, 0.004)                      # downlight in the head
    # the sliding glass sash, parked over the right end
    F.box(2.12, 2.80, 0.355, 1.805, -0.085, -0.068, FROST, 0.004)
    for (ua, ub, va, vb) in ((2.10, 2.15, 0.34, 1.82), (2.77, 2.82, 0.34, 1.82), (2.14, 2.78, 0.34, 0.39),
                             (2.14, 2.78, 1.77, 1.82), (2.14, 2.78, 1.06, 1.09)):
        F.box(ua, ub, va, vb, -0.092, -0.055, STEEL, 0.006)
    F.handle(2.21, 0.80, -0.058, length=0.26, vertical=True, r=0.009, stand=0.03, mat=STEEL)
    F.box(0.15, 2.85, 1.83, 1.855, -0.11, -0.045, STEEL, 0.005)                        # sash track
    F.box(0.15, 2.85, 0.305, 0.33, -0.11, -0.045, STEEL, 0.005)
    vgap(F, 2.95, 0.05, 1.95)
    # control column
    F.recess(3.06, 3.82, 1.12, 1.76, 0.03, STEEL, 0.01)
    F.recess(3.11, 3.77, 1.17, 1.71, 0.042, GBLACK, 0.004)
    for k, (w, m) in enumerate(((0.30, LIGHT), (0.44, LIGHT), (0.20, LIGHT))):
        F.box(3.17, 3.17 + w, 1.585 - 0.07 * k, 1.61 - 0.07 * k, -0.046, -0.036, m, 0.002)
    F.box(3.63, 3.69, 1.24, 1.30, -0.046, -0.036, RED, 0.002)
    F.recess(3.06, 3.82, 0.30, 1.00, 0.034, None, 0.012)
    steel_hatch(F, 3.12, 3.76, 0.36, 0.94, -0.034)
    F.recess(0.14, 3.86, 0.10, 0.20, 0.02, STEEL, 0.006)                               # skirting
    F.rivet_rect(0.085, 2.915, 0.25, 1.915, 0.0, 0.202, 0.011, STEEL)                  # the bay frame is bolted on


def front_4x2_b(blk):
    """Set piece: a white process tube in a brushed bay, portholes, brass feed lines."""
    F = blk["+y"]
    D = 0.36
    F.recess(0.24, 3.76, 0.46, 1.62, D, STEEL, 0.04)
    R, zc, dc = 0.42, 1.04, -D - 0.09
    ax = F.vec(1, 0)
    prof = [(0.0, 0.0), (R * 0.45, 0.03), (R * 0.80, 0.10), (R * 0.96, 0.19), (R, 0.27), (R, 2.73), (R * 0.96, 2.81),
            (R * 0.80, 2.90), (R * 0.45, 2.97), (0.0, 3.0)]
    hard.lathe(F.b, prof, F.P(0.5, zc, dc), ax, WHITE, 56, ref=F.N)
    for u in (0.95, 1.65, 2.35, 3.05):
        hard.ring(F.b, F.P(u - 0.04, zc, dc), ax, R - 0.01, R + 0.018, 0.08, STEEL, seg=56, ch=0.006, ref=F.N)
        for k in range(-3, 4):
            a = math.radians(90 + k * 17)
            hard.bolt(F.b, F.P(u, zc + (R + 0.018) * math.cos(a), dc + (R + 0.018) * math.sin(a)),
                      F.vec(0, math.cos(a), math.sin(a)), 0.011, BRASS, washer=False)
    for u in (1.30, 2.0, 2.70):                                                        # portholes on the crown
        hard.lathe(F.b, [(0.165, -0.07), (0.165, 0.028), (0.15, 0.043), (0.118, 0.043), (0.108, 0.03)],
                   F.P(u, zc, dc + R - 0.03), F.N, STEEL, 28, ref=F.U)
        hard.lathe(F.b, [(0.108, 0.03), (0.06, 0.034), (0.0, 0.035)], F.P(u, zc, dc + R - 0.03), F.N, GDARK, 28, ref=F.U)
        hard.bolt_circle(F.b, F.P(u, zc, dc + R + 0.013), F.N, 0.134, 8, 0.009, BRASS, ref=F.U)
    for u, r, mat in ((0.72, 0.034, STEEL), (3.28, 0.042, BRASS)):                     # feed lines up into the wall
        F.tube([(u, zc + 0.30, dc + 0.2), (u, zc + 0.30, -0.135), (u, zc + 0.34, -0.11), (u, zc + 0.40, -0.10),
                (u, 1.66, -0.10)], r, mat, sides=14)
        hard.flange(F.b, F.P(u, 1.50, -0.10), F.vec(0, 1), r, mat, width=0.026, t=0.026, bolts=6, bolt_mat=STEEL, ref=F.N)
    hard.handwheel(F.b, F.P(3.28, 1.50, -0.10 + 0.04), F.N, 0.075, 0.03, STEEL, ref=F.U)
    for u in (1.30, 2.70):                                                             # saddles
        F.box(u - 0.07, u + 0.07, 0.46, 0.66, -D - 0.004, -D + 0.14, WHITE, 0.012)
    F.recess(1.0, 3.0, 1.72, 1.88, 0.034, STEEL, 0.01)
    F.box(1.04, 2.96, 1.76, 1.84, -0.038, -0.012, LIGHT, 0.005)
    F.recess(0.14, 3.86, 0.10, 0.20, 0.02, STEEL, 0.006)                               # skirting
    F.rivet_rect(0.18, 3.82, 0.40, 1.68, 0.0, 0.202, 0.011, STEEL)                     # the bay frame is bolted on
    for u in (1.30, 2.70):                                                             # drains under the saddles
        F.recess(u - 0.16, u + 0.16, 0.255, 0.335, 0.03, CARBON, 0.006)
        for k in range(4):
            F.box(u - 0.135 + 0.075 * k, u - 0.09 + 0.075 * k, 0.26, 0.33, -0.034, -0.012, STEEL, 0.004)


FRONTS = {
    "cr_hull_block_1x1": (1, 1, front_1x1, "Quiet filler: an enamel panel a hair back from its frame and a steel service slot."),
    "cr_hull_block_2x1": (2, 1, front_2x1, "Brushed service hatch on brass fasteners, louvred return-air grille under a "
                                           "Light_Panel status strip."),
    "cr_hull_block_2x2_a": (2, 2, front_2x2_a, "Pass-through airlock port (steel flange, enamel door, dark porthole, brass "
                                               "hinges) under a Light_Panel strip, hazard-striped kick plate."),
    "cr_hull_block_2x2_b": (2, 2, front_2x2_b, "Two pleated filter modules over a cable tray with a steel conduit and a "
                                               "valved brass gas line."),
    "cr_hull_block_4x1": (4, 1, front_4x1, "A 2.4 m Light_Panel strip over a hazard kick plate, steel hatch with a brass gauge."),
    "cr_hull_block_4x2_a": (4, 2, front_4x2_a, "Set piece: wafer bay (dark back pane, chrome wafers in cassettes, frosted "
                                               "sash left ajar, downlight), control column with a black screen."),
    "cr_hull_block_4x2_b": (4, 2, front_4x2_b, "Set piece: white process tube with portholes in a 0.36 m brushed bay, brass "
                                               "feed line, Light_Panel strip, hazard kick plate."),
}


def build_block(name):
    W, H, fn, _ = FRONTS[name]
    b = core.Builder(name)
    blk = cr_block(b, W, H)
    fn(blk)
    blk.build()
    return core.finalize(b, sharp_angle=50.0)


def build_top_trim():
    """1 m of perforated raised-floor walkway for the front half of a block top: x 0..1, y -1..1,
    deck at z = 0.10. Steel lip with a painted safety line, a slim toe rail."""
    b = core.Builder("cr_hull_top_trim_1")
    H = 0.10
    blk = Block(b, (0, -0.95, 0), (1, 0.93, H), mat=WHITE, ch=0.006, bevel=0.006)
    top = blk["+z"]
    for i in range(3):                                   # slotted floor tiles, two per meter of depth
        for j in range(22):
            u, y = 0.055 + 0.31 * i, -0.865 + 0.08 * j
            if abs(y + 0.01) < 0.09:
                continue
            top.recess(u, u + 0.27, y - 0.013, y + 0.013, 0.03, CARBON, 0.004)
    hgap(top, -0.01, 0.02, 0.98)
    blk.build()
    hard.cbox(b, (0, 0.925, 0), (1, 1.0, H + 0.035), STEEL, 0.008)
    hard.cbox(b, (0, 0.996, 0.055), (1, 1.004, 0.09), HAZ, 0.002)
    hard.cbox(b, (0, -1.0, 0), (1, -0.945, H), STEEL, 0.008)
    hard.lathe(b, [(0, 0), (0.026, 0), (0.026, 0.010), (0.014, 0.018), (0.014, 0.172), (0, 0.172)],
               (0.06, 0.965, H + 0.03), Z, STEEL, 12)
    b.tube([(0.0, 0.965, H + 0.19), (1.0, 0.965, H + 0.19)], 0.014, STEEL, sides=10)
    return core.finalize(b, sharp_angle=50.0)


def build_edge_cap(name, sgn=1):
    """Pilaster for an exposed block side: contact plane x = 0, body toward +x (sgn = 1) or -x;
    z 0..1, y -3..+1. A vertical light slot down its face."""
    b = core.Builder(name)
    T = 0.16
    blk = Block(b, (0, Y0, 0), (T, Y1, 1), mat=WHITE, ch=0.015, bevel=0.012)
    F = blk["+y"]
    F.recess(0.045, T - 0.045, 0.08, 0.92, 0.026, LIGHT, 0.006)
    blk.edge_mat[("+y", "+x")] = STEEL
    blk.edge_mat[("+y", "-x")] = CARBON
    S = blk["+x"]
    for (y0, y1) in ((-2.90, -1.05), (-0.95, 0.88)):
        S.recess(y0, y1, 0.08, 0.92, 0.03, None, 0.02)
    blk.build()
    for (y0, y1) in ((-2.90, -1.05), (-0.95, 0.88)):
        fasteners(S, y0, y1, 0.08, 0.92, -0.03, 0.012, STEEL, inset=0.07)
    for z0 in (0.0, 0.94):
        hard.cbox(b, (T - 0.004, 0.55, z0), (T + 0.03, 0.97, z0 + 0.06), STEEL, 0.008)
    if sgn < 0:
        for v in b.bm.verts:
            v.co.x = -v.co.x
        bmesh.ops.reverse_faces(b.bm, faces=b.bm.faces[:])
    return core.finalize(b, sharp_angle=50.0)


# ----------------------------------------------------------------------------------------------
# Jobs: name -> (builder, category, origin, notes, extra manifest keys, preview options)
# ----------------------------------------------------------------------------------------------
JOBS = {}


def job(name, fn, cat, origin, notes, shot=None, **extra):
    JOBS[name] = (fn, cat, origin, notes, extra, shot or {})


TILE_ORIGIN = "lower-left corner on the gameplay plane: x = 0 (left), y = 0, z = 0 (bottom)"
for _n, (_W, _H, _fn, _note) in FRONTS.items():
    job(_n, (lambda n=_n: build_block(n)), "tile", TILE_ORIGIN,
        _note + " Counterpart of %s: spans y -3..+1, nothing stands more than 1 cm proud of the nominal box. "
        "Light_Panel strip on the underside." % _n[3:], shot=dict(az=74, el=10, lens=60),
        tile_size_m=[_W, 4, _H], grid_cells=[_W, _H])
job("cr_hull_top_trim_1", build_top_trim, "tile", "x = 0 (left end), y = 0 (gameplay plane), z = 0 (sits on the block top)",
    "Perforated raised-floor walkway edge, 1 m wide, covers y -1..+1, deck 0.10 m above the block top, steel lip with "
    "a yellow safety line and a slim toe rail (one stanchion at the x = 0 end). Tiles in X.",
    shot=dict(az=62, el=30, lens=60), tile_size_m=[1, 2, 0.1], deck_height_m=0.10)
for _n, _s in (("cr_hull_edge_cap", 1), ("cr_hull_edge_cap_l", -1)):
    job(_n, (lambda n=_n, s=_s: build_edge_cap(n, s)), "tile", "contact plane x = 0 against the block side, y = 0, z = 0 (bottom)",
        "Enamel pilaster for an exposed %s block side: 0.16 m thick, 1 m tall, y -3..+1, stack in Z. A vertical "
        "Light_Panel slot down the front face." % ("+X (right)" if _s > 0 else "-X (left)"),
        shot=dict(az=40 if _s > 0 else 140, el=12, lens=60), tile_size_m=[0.16, 4, 1])


# ----------------------------------------------------------------------------------------------
# 2. Walkways
# ----------------------------------------------------------------------------------------------
YZ = Matrix(((0, 0, 1, 0), (1, 0, 0, 0), (0, 1, 0, 0), (0, 0, 0, 1)))    # local (x, y, z) -> world (z, x, y)


def lug(b, x, y):
    """Hanger lug with a 48 mm eye, same place and size as on platform_grate_*."""
    out = hard.round_poly([(-0.07, -0.02), (0.07, -0.02), (0.07, 0.085), (0.035, 0.15), (-0.035, 0.15), (-0.07, 0.085)],
                          [0.004, 0.004, 0.02, 0.03, 0.03, 0.02], seg=4)
    hard.plate(b, out, 0.024, STEEL, m=Matrix.Translation((x, y + 0.012, 0)) @ XZ, holes=[hard.circle(0.024, 16, 0, 0.095)],
               ch=0.004)
    hard.cbox(b, (x - 0.09, y - 0.04, -0.004), (x + 0.09, y + 0.04, 0.014), STEEL, 0.005)
    for sx in (-1, 1):
        hard.bolt(b, (x + sx * 0.062, y, 0.014), Z, 0.009, BRASS)


def build_walk(W):
    """Thin slotted composite deck between steel edge rails, hazard stripe along the camera side,
    fish-belly brackets underneath, a light line under the front rail."""
    b = core.Builder("cr_platform_grate_%d" % W)
    blk = Block(b, (0, -0.93, -0.06), (W, 0.93, 0), mat=WHITE, ch=0.006, bevel=0.006)
    top, bot = blk["+z"], blk["-z"]
    for i in range(W):
        for c in range(3):
            for j in range(8):
                for sy in (-1, 1):
                    y = sy * (0.17 + 0.09 * j)
                    top.recess(i + 0.06 + 0.30 * c, i + 0.34 + 0.30 * c, y - 0.013, y + 0.013, 0.026, CARBON, 0.004)
        if i:
            vgap(top, i, -0.90, 0.90)
    hgap(top, 0.0, 0.03, W - 0.03)
    bot.recess(0.14, W - 0.14, -0.30, 0.30, 0.016, LIGHT, 0.006)
    blk.build()
    for (y0, y1) in ((0.92, 1.0), (-1.0, -0.92)):
        hard.cbox(b, (0, y0, -0.10), (W, y1, 0.0), STEEL, 0.008)
    Ff = face_at(b, "+y", (0, -1, -0.10), (W, 1.0, 0))
    hazard(Ff, 0.03, W - 0.03, -0.088, -0.014, 0.0, t=0.004, pitch=0.16)
    hard.cbox(b, (0.08, 0.935, -0.124), (W - 0.08, 0.985, -0.098), LIGHT, 0.004)
    # fish-belly brackets with lightening holes, tied by a keel flat
    n = W
    for i in range(n):
        x = (i + 0.5) * W / n
        outline = [(-0.915, -0.056), (-0.915, -0.15), (-0.20, -0.296), (0.20, -0.296), (0.915, -0.15), (0.915, -0.056)]
        holes = [hard.circle(0.042, 14, s * 0.56, -0.135) for s in (-1, 1)] + [hard.circle(0.07, 18, 0.0, -0.18)]
        hard.plate(b, outline, 0.022, STEEL, m=Matrix.Translation((x - 0.011, 0, 0)) @ YZ, holes=holes, ch=0.005)
        hard.cbox(b, (x - 0.045, -0.24, -0.30), (x + 0.045, 0.24, -0.286), STEEL, 0.004)
    b.tube([(0.03, 0.0, -0.272), (W - 0.03, 0.0, -0.272)], 0.016, STEEL, sides=10)
    b.tube([(0.03, 0.34, -0.215), (W - 0.03, 0.34, -0.215)], 0.022, BRASS, sides=10)
    b.tube([(0.03, -0.34, -0.215), (W - 0.03, -0.34, -0.215)], 0.016, RUBBER, sides=8)
    for x0 in (0.0, W - 0.02):
        hard.cbox(b, (x0, -0.915, -0.105), (x0 + 0.02, 0.915, -0.064), STEEL, 0.005)
    for x in (0.14, W - 0.14):
        for y in (0.95, -0.95):
            lug(b, x, y)
    return core.finalize(b, sharp_angle=50.0)


for _W in (2, 3, 4):
    job("cr_platform_grate_%d" % _W, (lambda w=_W: build_walk(w)), "platform",
        "left end of the walk surface on the gameplay plane (top is z = 0)",
        "White composite walkway %d m wide, 2 m deep (y -1..+1), 0.3 m overall below z = 0: a 6 cm slotted deck "
        "between steel edge rails, hazard stripe on the camera-side rail, fish-belly steel brackets, a brass line "
        "and a Light_Panel line underneath. Hanger lugs with 48 mm eyes at the four corners rise to z = +0.15, "
        "as on platform_grate_%d." % (_W, _W), shot=dict(az=66, el=12, lens=60), tile_size_m=[_W, 2, 0.3],
        attach={"hanger_eyes": [[0.14, 0.95, 0.095], [_W - 0.14, 0.95, 0.095], [0.14, -0.95, 0.095],
                                [_W - 0.14, -0.95, 0.095]]})


# ----------------------------------------------------------------------------------------------
# 3. Lamp
# ----------------------------------------------------------------------------------------------
def hazard_bands(b, c, r, z0, z1, n=5, seg=20, proud=0.004):
    """Alternating yellow and black rings around a vertical post."""
    h = (z1 - z0) / n
    for k in range(n):
        za, zb = z0 + h * k, z0 + h * (k + 1)
        hard.lathe(b, [(r, za), (r + proud, za + 0.004), (r + proud, zb - 0.004), (r, zb)], c, Z,
                   HAZ if k % 2 == 0 else CARBON, seg)


def build_lamp():
    """Slim inspection mast carrying a ring light that faces the camera. Same footprint, height
    and light position (z = 2.24) as lamp_post."""
    b = core.Builder("cr_lamp_post")
    hard.lathe(b, [(0, 0), (0.19, 0), (0.19, 0.016), (0.176, 0.028), (0.085, 0.028), (0.066, 0.05), (0.066, 0.20),
                   (0.05, 0.235), (0.0, 0.235)], (0, 0, 0), Z, STEEL, 28)
    hard.bolt_circle(b, (0, 0, 0.028), Z, 0.142, 6, 0.014, BRASS)
    hard.lathe(b, [(0.040, 0.20), (0.040, 1.975)], (0, 0, 0), Z, WHITE, 20)
    hazard_bands(b, (0, 0, 0), 0.040, 0.30, 0.70, 5)
    for z in (1.02, 1.74):
        hard.ring(b, (0, 0, z), Z, 0.036, 0.052, 0.05, STEEL, seg=20, ch=0.006)
    # service box on the mast, facing the camera
    hard.cbox(b, (-0.05, 0.03, 1.16), (0.05, 0.085, 1.42), WHITE, 0.008)
    hard.cbox(b, (-0.034, 0.08, 1.30), (0.034, 0.09, 1.39), GBLACK, 0.003)
    hard.bolt(b, (0.0, 0.085, 1.21), Y, 0.010, BRASS)
    # yoke and ring light
    c = V((0, 0, 2.24))
    hard.lathe(b, [(0.040, 1.95), (0.062, 1.965), (0.062, 2.0), (0.03, 2.02), (0.0, 2.02)], (0, 0, 0), Z, STEEL, 20)
    hard.ring(b, c - Y * 0.034, Y, 0.196, 0.262, 0.068, WHITE, seg=48, ch=0.008, ref=X)
    hard.ring(b, c - Y * 0.040, Y, 0.210, 0.248, 0.080, LAMP, seg=48, ch=0.004, ref=X)
    for a in (0, 90, 180, 270):
        ca, sa = math.cos(math.radians(a + 45)), math.sin(math.radians(a + 45))
        hard.cbox_c(b, (0.229 * ca, 0, 2.24 + 0.229 * sa), (0.03, 0.094, 0.03), STEEL, 0.005)
    hard.lathe(b, [(0.0, 0.0), (0.013, 0.0), (0.013, 0.03), (0.02, 0.036), (0.02, 0.044), (0.0, 0.05)],
               (0, 0, 2.49), Z, STEEL, 12)
    return core.finalize(b, sharp_angle=50.0)


job("cr_lamp_post", build_lamp, "lamp", "bottom center",
    "2.54 m inspection light mast: bolted steel foot, slim enamel mast with a hazard-banded base and a small "
    "service box, a 0.52 m ring light in Emissive_Lamp facing the camera (and the back). Counterpart of lamp_post.",
    shot=dict(az=70, el=6, lens=70), light=[0.0, 0.0, 2.24])


# ----------------------------------------------------------------------------------------------
# 4. Back wall
# ----------------------------------------------------------------------------------------------
def build_wall():
    """8 x 8 m cleanroom wall: hazard floor line, big enamel panels and an observation window, a
    band of luminous panels, air ducts in a deep coffer. Detail sized for 25 m and more."""
    b = core.Builder("cr_bg_wall_panel_8x8")
    blk = Block(b, (0, -1.2, 0), (8, 0, 8), mat=WHITE, ch=0.03, bevel=0.06)
    for k in (("+y", "+x"), ("+y", "-x"), ("+y", "-z"), ("+y", "+z")):
        blk.edge_mat[k] = CARBON
    f = blk["+y"]
    G = 0.06
    # floor line
    f.recess(0.0, 8.0, 0.12, 0.66, 0.07, STEEL, 0.02)
    hazard(f, 0.08, 7.92, 0.28, 0.50, -0.07, t=0.03, pitch=0.3)
    hgap(f, 0.80, 0.0, 8.0, G, 0.05)
    # tier 1: two enamel panels and the observation window
    for k in range(2):
        f.recess(0.22 + 2.0 * k, 1.84 + 2.0 * k, 1.02, 3.62, 0.05, None, 0.05)
    f.recess(0.50, 1.56, 1.22, 1.86, 0.22, CARBON, 0.03)                       # return-air grille
    f.louvres(0.52, 1.54, 1.25, 1.83, -0.22, 5, STEEL, slat=0.15, t=0.025, top_d=-0.07)
    f.box(2.62, 3.44, 1.30, 2.70, -0.054, 0.0, STEEL, 0.02)                   # gas cabinet
    f.box(2.70, 3.36, 1.38, 2.62, -0.004, 0.01, STEEL, 0.012)
    f.box(2.82, 3.24, 1.56, 1.70, 0.004, 0.014, GBLACK, 0.004)
    for u, r_ in ((2.84, 0.042), (3.22, 0.032)):
        f.tube([(u, 2.66, -0.022), (u, 3.72, -0.022)], r_, BRASS, sides=10)
        f.box(u - r_ - 0.03, u + r_ + 0.03, 2.69, 2.79, -0.06, 0.022, STEEL, 0.01)
    vgap(f, 2.03, 0.86, 3.76, G, 0.05)
    vgap(f, 4.04, 0.86, 3.76, G, 0.05)
    f.recess(4.22, 7.80, 0.98, 3.66, 0.10, STEEL, 0.04)
    f.recess(4.36, 7.66, 1.12, 3.24, 0.34, GDARK, 0.03)
    for u in (5.46, 6.56):
        f.box(u - 0.05, u + 0.05, 1.10, 3.26, -0.35, -0.13, STEEL, 0.015)
    f.box(4.5, 7.5, 3.36, 3.54, -0.104, -0.07, LIGHT, 0.01)
    hard.sphere(b, f.P(7.72, 3.45, -0.07), 0.085, GBLACK, 14, 8)                # the thing that watches
    hard.sphere(b, f.P(7.72, 3.43, 0.0), 0.03, RED, 8, 5)
    hgap(f, 3.80, 0.0, 8.0, G, 0.05)
    # tier 2: luminous band
    f.recess(0.14, 7.86, 3.95, 4.95, 0.09, STEEL, 0.03)
    for k in range(4):
        u0 = 0.28 + 1.89 * k
        f.box(u0, u0 + 1.77, 4.08, 4.82, -0.094, -0.045, LIGHT, 0.012)
    hgap(f, 5.08, 0.0, 8.0, G, 0.05)
    # tier 3: ducts in a coffer that runs on into the next tile
    D = 0.95
    f.recess(0.0, 8.0, 5.26, 7.62, D, None, 0.08)
    for (v, r, flg) in ((6.92, 0.36, (1.6, 4.0, 6.4)), (5.86, 0.25, (2.8, 5.2))):
        d = -D + r + 0.10
        f.tube([(0.02, v, d), (7.98, v, d)], r, STEEL, sides=22)
        for u in flg:
            hard.flange(b, f.P(u, v, d), f.vec(1, 0), r, STEEL, width=0.09, t=0.10, bolts=10, bolt_r=0.022,
                        bolt_mat=BRASS, ref=f.N, seg=22)
        for u in (0.9, 3.3, 4.7, 7.1):                                         # hangers
            f.box(u - 0.05, u + 0.05, v + r - 0.04, 7.64 if r > 0.3 else v + r + 0.34, d - 0.07, d + 0.07, STEEL, 0.015)
    # a white diffuser box hung under the big duct, with a slot of light
    f.box(2.2, 3.7, 6.02, 6.46, -D - 0.01, -D + 0.62, WHITE, 0.03)
    f.box(2.32, 3.58, 6.14, 6.34, -D + 0.60, -D + 0.64, LIGHT, 0.008)
    f.box(5.3, 5.56, 6.32, 6.56, -D + 0.5, -D + 0.86, WHITE, 0.02)             # damper actuator
    hard.handwheel(b, f.P(5.43, 6.44, -D + 0.86), f.N, 0.16, 0.05, BRASS, ref=f.U, rim=0.02)
    f.recess(0.0, 8.0, 7.74, 7.90, 0.0, STEEL)
    blk.build()
    return core.finalize(b, sharp_angle=50.0)


job("cr_bg_wall_panel_8x8", build_wall, "background",
    "lower-left corner of the front face: x 0..8, z 0..8, y -1.2..0; tiles in X and Z",
    "Cleanroom wall: hazard-striped floor line, two 1.6 x 2.6 m enamel panels and a 3.3 x 2.1 m observation window "
    "(Glass_Dark, steel mullions, a small black camera dome with a red lens), a band of four Light_Panel panels, "
    "two steel air ducts with brass-bolted flanges in a 0.95 m coffer that runs on across tiles, a diffuser box "
    "with a light slot. Counterpart of bg_wall_panel_8x8.", shot=dict(az=74, el=8, lens=50), tile_size_m=[8, 1.2, 8])


# ----------------------------------------------------------------------------------------------
# 5. Far set pieces (seen through gaps in the wall; detail sized for 40 m and more)
# ----------------------------------------------------------------------------------------------
def beam(b, p0, p1, w, d, mat, ch=0.03, ext=0.0, side=Y):
    """Chamfered box beam from p0 to p1: `d` thick along `side`, `w` across it."""
    p0, p1 = V(p0), V(p1)
    xa = (p1 - p0).normalized()
    ya = (V(side) - xa * V(side).dot(xa)).normalized()
    za = xa.cross(ya)
    m = core.frame_matrix(xa, ya, za, p0)
    L = (p1 - p0).length
    hard.cbox(b, (-ext, -d / 2, -w / 2), (L + ext, d / 2, w / 2), mat, ch, m=m)
    return m, L


def rod(b, p0, p1, r, mat=STEEL, sides=6):
    b.tube([V(p0), V(p1)], r, mat, sides=sides)


def hazard_ring(b, c, r, z0, z1, n=20, t=0.06):
    """Hazard band around a drum: a dark ring with raised yellow diagonals at 45 degrees."""
    c = V(c)
    h = z1 - z0
    hard.ring(b, c + Z * z0, Z, r - 0.05, r + t * 0.45, h, CARBON, seg=max(24, n * 2), ch=min(0.01, t * 0.3))
    lean = h / r
    da = math.pi / n
    e = min(0.012, h * 0.06)
    m = max(1, int(math.ceil(lean / 0.07)))
    for k in range(n):
        a0 = 2 * math.pi * k / n
        cols = []
        for j in range(m + 1):
            f_ = j / m
            z = lerp(z0 + e, z1 - e, f_)
            col = []
            for a in (a0 + lean * f_, a0 + lean * f_ + da):
                for rr in (r + t * 0.3, r + t):
                    col.append(b.bm.verts.new(c + V((rr * math.cos(a), rr * math.sin(a), z))))
            cols.append(col)                       # [left inner, left outer, right inner, right outer]
        faces = []
        for j in range(m):
            p, q = cols[j], cols[j + 1]
            for (i0, i1) in ((1, 3), (3, 2), (2, 0), (0, 1)):
                faces.append(b.face([p[i0], p[i1], q[i1], q[i0]], HAZ))
        faces.append(b.face([cols[0][0], cols[0][1], cols[0][3], cols[0][2]], HAZ))
        faces.append(b.face([cols[m][0], cols[m][1], cols[m][3], cols[m][2]], HAZ))
        hard.orient(b, faces)
        b.uv_box(faces)


def railing(b, c, r, z, h=1.1, n=20, tr=0.04):
    for k in range(n):
        a = 2 * math.pi * k / n
        p = V(c) + V((r * math.cos(a), r * math.sin(a), z))
        rod(b, p, p + Z * h, tr, STEEL, 5)
    for f in (1.0, 0.5):
        ring_tube(b, V(c) + Z * (z + h * f), Z, r, tr * 0.85, STEEL, n=n * 2, sides=5)


def build_bg_a():
    """Air-handling stack, 36 m: louvred plinth, hazard-banded drum, a white stack ringed with
    light, a finned crown, ducts elbowing in from both sides."""
    b = core.Builder("cr_bg_a")
    base = Block(b, (-5.2, -4.2, 0), (5.2, 4.2, 4.2), mat=WHITE, ch=0.08, bevel=0.10)
    f = base["+y"]
    for (u0, u1) in ((-4.7, -0.5), (0.5, 4.7)):
        f.recess(u0, u1, 1.35, 3.45, 0.45, CARBON, 0.08)
        f.louvres(u0 + 0.05, u1 - 0.05, 1.45, 3.35, -0.45, 6, STEEL, slat=0.36, t=0.05)
    f.recess(-4.8, 4.8, 0.3, 0.95, 0.09, CARBON, 0.03)
    hazard(f, -4.7, 4.7, 0.36, 0.89, -0.09, t=0.04, pitch=0.8)
    f.recess(-4.8, 4.8, 3.72, 3.94, 0.06, LIGHT, 0.02)
    for key in ("+x", "-x"):
        base[key].recess(-3.6, 3.6, 1.35, 3.45, 0.3, None, 0.08)
    base.build()
    o = V((0, 0, 0))
    hard.lathe(b, [(3.9, 4.1), (3.9, 7.4), (3.7, 7.7), (2.8, 9.6), (2.8, 27.0), (3.15, 27.5), (3.15, 28.8), (2.9, 29.0),
                   (0, 29.0)], o, Z, WHITE, 48)
    for z in (4.5, 6.8):
        hard.ring(b, (0, 0, z), Z, 3.8, 4.04, 0.32, STEEL, seg=48, ch=0.05)
    hazard_ring(b, o, 3.9, 5.3, 6.3, 20)
    for z in (11.0, 15.0, 19.0, 23.0):
        hard.ring(b, (0, 0, z), Z, 2.7, 2.93, 0.5, LIGHT, seg=48, ch=0.03)
        for zz in (z - 0.17, z + 0.5):
            hard.ring(b, (0, 0, zz), Z, 2.7, 3.04, 0.17, STEEL, seg=48, ch=0.03)
    for z in (13.2, 17.2, 21.2, 25.2):
        hard.ring(b, (0, 0, z), Z, 2.7, 2.815, 0.09, CARBON, seg=48)
    # gallery under the crown
    hard.lathe(b, [(2.8, 26.75), (4.1, 26.75), (4.1, 26.95), (2.8, 26.95)], o, Z, STEEL, 48)
    railing(b, o, 4.02, 26.95, 1.1, 20)
    # crown: radial fins under a cap with a ring of light
    for k in range(24):
        m = Matrix.Rotation(2 * math.pi * k / 24, 4, "Z")
        hard.cbox(b, (1.6, -0.05, 28.9), (3.3, 0.05, 30.9), STEEL, 0.02, m=m)
    hard.lathe(b, [(0, 28.9), (1.7, 28.9), (1.7, 30.9), (0, 30.9)], o, Z, CARBON, 24)
    hard.lathe(b, [(0, 30.8), (3.6, 30.8), (3.6, 31.15), (3.3, 31.5), (1.0, 32.0), (1.0, 32.7), (0.8, 32.9), (0, 32.9)],
               o, Z, WHITE, 48)
    hard.ring(b, (0, 0, 30.62), Z, 3.2, 3.5, 0.2, LIGHT, seg=48, ch=0.03)
    rod(b, (0, 0, 32.8), (0, 0, 36.0), 0.08, STEEL)
    hard.sphere(b, (0, 0, 36.0), 0.2, LIGHT, 10, 6)
    # ducts
    left = [V((-7.4, 0, 0.0))] + core.catmull([(-7.4, 0, 5.6), (-7.0, 0, 7.8), (-5.6, 0, 9.3), (-3.9, 0, 10.0), (-2.5, 0, 10.2)], 4)
    b.tube(left, 0.85, STEEL, sides=16)
    for z in (1.6, 4.4):
        hard.flange(b, (-7.4, 0, z), Z, 0.85, STEEL, width=0.16, t=0.2, bolts=0, seg=16)
    right = [V((4.3, 1.2, 4.0))] + core.catmull([(4.3, 1.2, 12.4), (4.1, 1.2, 13.6), (3.3, 1.2, 14.2), (2.3, 1.2, 14.3)], 4)
    b.tube(right, 0.5, WHITE, sides=14)
    for z in (6.5, 9.5):
        hard.flange(b, (4.3, 1.2, z), Z, 0.5, STEEL, width=0.12, t=0.16, bolts=0, seg=14)
    b.tube([V((3.6, 2.6, 4.0))] + core.catmull([(3.6, 2.6, 8.0), (3.2, 2.4, 9.0), (2.4, 1.8, 9.6)], 4), 0.22, BRASS, sides=10)
    # ladder up the camera side
    a = math.radians(112)
    d, t = V((math.cos(a), math.sin(a), 0)), V((-math.sin(a), math.cos(a), 0))
    for s in (-1, 1):
        rod(b, d * 3.2 + t * (s * 0.3) + Z * 9.9, d * 3.2 + t * (s * 0.3) + Z * 27.0, 0.05, STEEL, 5)
    for k in range(34):
        z = 10.2 + 0.5 * k
        rod(b, d * 3.2 - t * 0.3 + Z * z, d * 3.2 + t * 0.3 + Z * z, 0.03, STEEL, 4)
    return core.finalize(b, sharp_angle=50.0)


def build_bg_b():
    """Gantry crane, 29 m span and 24 m tall, carrying a sealed white pod."""
    b = core.Builder("cr_bg_b")
    span, top = 12.0, 19.6
    for sx in (-1, 1):
        x = sx * span
        blk = Block(b, (x - 2.2, -3.6, 0), (x + 2.2, 3.6, 1.6), mat=WHITE, ch=0.06, bevel=0.08)
        f = blk["+y"]
        f.recess(x - 2.0, x + 2.0, 0.18, 0.74, 0.07, CARBON, 0.03)
        hazard(f, x - 1.92, x + 1.92, 0.23, 0.69, -0.07, t=0.035, pitch=0.6)
        f.recess(x - 1.3, x + 1.3, 0.98, 1.26, 0.06, LIGHT, 0.02)
        blk.build()
        for sy in (-1, 1):
            p0, p1 = V((x, sy * 2.7, 1.5)), V((x, sy * 0.55, top + 0.3))
            beam(b, p0, p1, 0.85, 1.3, WHITE, 0.07, side=X)
            for tt in (0.3, 0.62):
                q = p0.lerp(p1, tt)
                beam(b, q - (p1 - p0).normalized() * 0.3, q + (p1 - p0).normalized() * 0.3, 0.99, 1.44, STEEL, 0.05, side=X)
            for tt in (0.13, 0.46, 0.80, 0.93):                                 # panel seams
                q = p0.lerp(p1, tt)
                beam(b, q - (p1 - p0).normalized() * 0.04, q + (p1 - p0).normalized() * 0.04, 0.875, 1.325, CARBON, 0.008, side=X)
        beam(b, (x, -1.75, 8.0), (x, 1.75, 8.0), 0.5, 0.9, STEEL, 0.05, side=X)
        # a ladder of light down the camera-side leg
        p0, p1 = V((x, 2.7, 1.5)), V((x, 0.55, top + 0.3))
        dr = (p1 - p0).normalized()
        nf = V((0, dr.z, -dr.y))
        nf = nf if nf.y > 0 else -nf
        for tt in (0.38, 0.70):
            q0, q1 = p0.lerp(p1, tt) + nf * 0.44, p0.lerp(p1, tt + 0.16) + nf * 0.44
            beam(b, q0, q1, 0.06, 0.22, LIGHT, 0.015, side=X)
    g = Block(b, (-14.5, -1.0, top), (14.5, 1.0, top + 2.4), mat=WHITE, ch=0.06, bevel=0.08)
    g.edge_mat[("+y", "-z")] = STEEL
    f = g["+y"]
    n = 10
    w = 29.0 / n
    for i in range(n):
        f.recess(-14.5 + i * w + 0.22, -14.5 + (i + 1) * w - 0.22, top + 0.82, top + 2.1, 0.12, None, 0.06)
    f.recess(-14.2, 14.2, top + 0.24, top + 0.52, 0.08, LIGHT, 0.02)
    g["-z"].recess(-11.0, 11.0, -0.45, 0.45, 0.06, LIGHT, 0.02)
    g.build()
    # trolley straddling the girder
    tx = 3.5
    hard.cbox(b, (tx - 2.1, -1.5, top + 2.35), (tx + 2.1, 1.5, top + 3.7), WHITE, 0.08)
    hard.cbox(b, (tx - 1.7, 1.0, top - 0.7), (tx + 1.7, 1.3, top + 2.5), WHITE, 0.05)
    hard.cbox(b, (tx - 1.7, -1.3, top - 0.7), (tx + 1.7, -1.0, top + 2.5), WHITE, 0.05)
    Ft = face_at(b, "+y", (tx - 1.7, -1.3, top - 0.7), (tx + 1.7, 1.3, top + 2.5))
    hazard(Ft, tx - 1.6, tx + 1.6, top - 0.6, top - 0.1, 0.0, t=0.03, pitch=0.5)
    Ft.box(tx - 1.2, tx + 1.2, top + 1.2, top + 1.9, -0.01, 0.04, GBLACK, 0.02)
    hard.lathe(b, [(0, 0), (0.75, 0), (0.75, 0.2), (0.5, 0.2), (0.5, 2.2), (0.75, 2.2), (0.75, 2.4), (0, 2.4)],
               (tx, -1.2, top + 4.25), Y, STEEL, 20, ref=Z)
    # hoist ropes, spreader, slings, pod
    sz = 14.6
    for sxx in (-1.3, 1.3):
        for sy in (-1.15, 1.15):
            rod(b, (tx + sxx, sy, top - 0.7), (tx + sxx, sy * 0.3, sz), 0.035, STEEL, 5)
    hard.cbox(b, (tx - 2.3, -0.3, sz - 0.45), (tx + 2.3, 0.3, sz + 0.05), STEEL, 0.06)
    hard.cbox(b, (tx - 0.7, -0.45, sz - 0.1), (tx + 0.7, 0.45, sz + 0.5), WHITE, 0.06)
    c = V((tx, 0, 0))
    hard.lathe(b, [(0, 5.7), (1.2, 5.8), (2.15, 6.4), (2.7, 7.5), (2.7, 11.2), (2.15, 12.3), (1.2, 12.9), (0, 13.0)], c, Z,
               WHITE, 44)
    for z in (7.5, 11.0):
        hard.ring(b, c + Z * z, Z, 2.6, 2.84, 0.32, STEEL, seg=44, ch=0.05)
        for k in range(24):
            a = 2 * math.pi * (k + 0.5) / 24
            hard.rivet(b, c + V((2.84 * math.cos(a), 2.84 * math.sin(a), z + 0.16)), (math.cos(a), math.sin(a), 0), 0.055,
                       BRASS, seg=6)
    hard.ring(b, c + Z * 9.45, Z, 2.6, 2.74, 0.75, GDARK, seg=44, ch=0.02)
    for k in range(16):
        m = Matrix.Translation(c) @ Matrix.Rotation(2 * math.pi * k / 16, 4, "Z")
        hard.cbox(b, (2.6, -0.07, 9.4), (2.79, 0.07, 10.25), STEEL, 0.02, m=m)
    hard.ring(b, c + Z * 8.2, Z, 2.6, 2.76, 0.26, LIGHT, seg=44, ch=0.02)
    hard.lathe(b, [(0, 5.1), (1.1, 5.1), (1.1, 5.35), (0.9, 5.45), (0.9, 5.95), (0, 5.95)], c, Z, STEEL, 24)
    for sxx in (-1, 1):
        rod(b, (tx + sxx * 2.2, 0, sz - 0.4), (tx + sxx * 1.75, 0, 12.5), 0.045, STEEL, 5)
        hard.cbox(b, (tx + sxx * 1.75 - 0.18, -0.12, 12.2), (tx + sxx * 1.75 + 0.18, 0.12, 12.75), STEEL, 0.04)
    # operator's cabin under the girder, and a festoon cable to the trolley
    cab = Block(b, (-10.6, -0.9, top - 2.3), (-7.9, 1.15, top + 0.02), mat=WHITE, ch=0.06, bevel=0.06)
    fc = cab["+y"]
    fc.recess(-10.4, -8.1, top - 1.5, top - 0.5, 0.1, GDARK, 0.04)
    fc.recess(-10.4, -8.1, top - 2.1, top - 1.8, 0.05, LIGHT, 0.02)
    cab.build()
    pts = []
    for i in range(41):
        tt = i / 40
        xx = lerp(-7.9, tx - 2.1, tt)
        pts.append(V((xx, 1.12, top - 0.25 - 0.9 * abs(math.sin(math.pi * 5 * tt)))))
    b.tube(pts, 0.05, RUBBER, sides=6)
    return core.finalize(b, sharp_angle=50.0)


def build_bg_c():
    """Specimen cylinder, 30 m: a frosted glass tube (open to the camera, the pane behind it lit)
    in a steel cage, and something dark and mechanical asleep inside, one red lens showing."""
    b = core.Builder("cr_bg_c")
    o = V((0, 0, 0))
    hard.lathe(b, [(0, 0), (5.4, 0), (5.4, 0.9), (5.1, 1.2), (4.7, 1.2), (4.7, 4.6), (4.4, 5.0), (3.9, 5.0), (3.9, 5.5),
                   (0, 5.5)], o, Z, WHITE, 48)
    hazard_ring(b, o, 4.7, 1.6, 2.4, 26)
    hard.ring(b, (0, 0, 3.2), Z, 4.6, 4.8, 0.5, LIGHT, seg=48, ch=0.03)
    for zz in (2.95, 3.72):
        hard.ring(b, (0, 0, zz), Z, 4.6, 4.9, 0.2, STEEL, seg=48, ch=0.04)
    R, z0, z1 = 3.6, 5.4, 24.2
    hard.lathe(b, [(R, z1), (R, z0)], o, Z, FROST, 24, a0=math.pi, a1=2 * math.pi)            # seen from inside
    hard.lathe(b, [(R + 0.03, z0), (R + 0.03, z1)], o, Z, FROST, 24, a0=math.pi, a1=2 * math.pi)
    for k in range(12):
        a = 2 * math.pi * (k + 0.5) / 12
        rod(b, (R * math.cos(a), R * math.sin(a), z0 - 0.1), (R * math.cos(a), R * math.sin(a), z1 + 0.1), 0.085, STEEL, 6)
    for z in (z0 + 0.1, 10.1, 14.8, 19.5, z1 - 0.1):
        ring_tube(b, (0, 0, z), Z, R + 0.02, 0.13, STEEL, n=48, sides=6)
    hard.lathe(b, [(0, z0 + 0.01), (R - 0.1, z0 + 0.01), (R - 0.1, z0 + 0.25), (0, z0 + 0.25)], o, Z, LIGHT, 32)
    # cap, with light shining down the tube
    hard.lathe(b, [(0, z1 - 0.3), (3.0, z1 - 0.3), (3.0, z1 - 0.1), (3.95, z1 - 0.1), (3.95, 26.2), (3.3, 27.3), (1.3, 27.9),
                   (1.3, 29.3), (1.0, 29.6), (0, 29.6)], o, Z, WHITE, 48)
    hard.lathe(b, [(0.4, z1 - 0.42), (2.8, z1 - 0.42), (2.8, z1 - 0.28), (0.4, z1 - 0.28)], o, Z, LIGHT, 32)
    hard.ring(b, (0, 0, 25.0), Z, 3.9, 4.08, 0.5, STEEL, seg=48, ch=0.05)
    hard.ring(b, (0, 0, 28.3), Z, 1.25, 1.42, 0.3, STEEL, seg=24, ch=0.04)
    for (sx, r, mat) in ((-1, 0.42, STEEL), (1, 0.28, BRASS)):
        pts = core.catmull([(sx * 1.2, -0.4, 28.6), (sx * 3.2, -0.4, 28.9), (sx * 4.7, -0.4, 27.8), (sx * 5.0, -0.4, 25.5)],
                           4) + [V((sx * 5.0, -0.4, 4.6))]
        b.tube(pts, r, mat, sides=12)
        for z in (9.0, 15.0, 21.0):
            hard.flange(b, (sx * 5.0, -0.4, z), Z, r, STEEL, width=0.12, t=0.18, bolts=0, seg=12)
            beam(b, (sx * 3.7, -0.4, z), (sx * 5.0, -0.4, z), 0.2, 0.2, STEEL, 0.03)
    # the sleeper: a ribbed black hull hanging nose down, six folded limbs, one red lens
    sc = V((0, 0.2, 0))
    hull = [(0.0, 9.6), (0.45, 10.2), (0.95, 11.6), (1.35, 13.6), (1.5, 15.2), (1.4, 16.6), (1.05, 17.7), (0.5, 18.3),
            (0.0, 18.4)]
    hard.lathe(b, hull, sc, Z, CARBON, 28)
    for z, r in ((11.6, 0.97), (12.8, 1.24), (14.0, 1.42), (16.4, 1.44), (17.4, 1.2)):
        hard.ring(b, sc + Z * z, Z, r - 0.1, r + 0.07, 0.22, GBLACK, seg=28, ch=0.04)
    for k in range(6):
        a = 2 * math.pi * (k + 0.5) / 6
        d = V((math.cos(a), math.sin(a), 0))
        sh, el, tip = sc + d * 1.3 + Z * 17.0, sc + d * 2.55 + Z * 15.6, sc + d * 1.75 + Z * 8.6
        beam(b, sh, el, 0.3, 0.26, CARBON, 0.05, side=V((-d.y, d.x, 0)))
        beam(b, el, tip.lerp(el, 0.45), 0.26, 0.22, CARBON, 0.05, side=V((-d.y, d.x, 0)))
        b.tube([tip.lerp(el, 0.45), tip], [0.12, 0.02], GBLACK, sides=6)
        hard.sphere(b, el, 0.24, STEEL, 10, 6)
        hard.sphere(b, sh, 0.22, STEEL, 10, 6)
    hard.lathe(b, [(0.50, -0.2), (0.50, 0.08), (0.42, 0.16), (0.32, 0.16), (0.28, 0.08)], sc + V((0, 1.42, 15.2)), Y, STEEL, 20,
               ref=X)
    hard.lathe(b, [(0.28, 0.08), (0.16, 0.14), (0.0, 0.16)], sc + V((0, 1.42, 15.2)), Y, RED, 16, ref=X)
    for k in range(4):                                         # it hangs from the cap
        a = math.pi / 4 + math.pi / 2 * k
        rod(b, sc + V((0.5 * math.cos(a), 0.5 * math.sin(a), 18.2)), (2.0 * math.cos(a), 2.0 * math.sin(a), z1 - 0.3), 0.04,
            STEEL, 5)
    rod(b, sc + Z * 18.3, (0, 0, z1 - 0.3), 0.11, RUBBER, 6)
    return core.finalize(b, sharp_angle=50.0)


FAR = "ground level, center of the footprint"
job("cr_bg_a", build_bg_a, "background", FAR,
    "Air-handling stack, 36 m: louvred enamel plinth with a hazard floor line, hazard-banded drum, a white stack "
    "with four Light_Panel rings between steel lips, railed gallery, finned crown under a lit cap, a steel duct "
    "elbowing in from the left and an enamel riser on the right.", shot=dict(az=76, el=4, lens=50))
job("cr_bg_b", build_bg_b, "background", FAR,
    "Gantry crane, 29 m span, 24 m tall: A-frame enamel legs on hazard-striped end trucks, a panelled box girder "
    "with a line of light, a trolley, and a sealed white pod (5.4 m across, steel bands, dark window band, light "
    "ring) hanging on a spreader. Operator's cabin under the girder.", shot=dict(az=80, el=4, lens=50))
job("cr_bg_c", build_bg_c, "background", FAR,
    "Specimen cylinder, 30 m: plinth with a hazard band and a light ring, a 7.2 m frosted tube in a steel cage "
    "(the half toward the camera is open, since glass is opaque here), lit from the cap and the floor, and a "
    "black ribbed machine with six folded limbs and one Enamel_Red lens hanging in it.",
    shot=dict(az=82, el=4, lens=50))


# ----------------------------------------------------------------------------------------------
# 6. Mid-distance props (stand behind the play area; front toward +Y)
# ----------------------------------------------------------------------------------------------
def joint(b, c, r, length, body=WHITE, cap=STEEL, bolts=8):
    """Revolute joint with its axis along Y: enamel drum, steel end caps on brass bolts."""
    c = V(c)
    hard.cyl(b, c - Y * (length / 2), c + Y * (length / 2), r, body, 32, ch=0.03, ref=X)
    for s in (-1, 1):
        base = c + Y * (s * (length / 2 - 0.01))
        hard.lathe(b, [(0, 0), (r * 0.74, 0), (r * 0.74, 0.05), (r * 0.64, 0.09), (r * 0.30, 0.09), (r * 0.26, 0.13), (0, 0.13)],
                   base, Y * s, cap, 28, ref=X)
        hard.bolt_circle(b, base + Y * (s * 0.09), Y * s, r * 0.52, bolts, r * 0.05, BRASS, ref=X)


def arm_link(b, p0, p1, w, d, mat=WHITE, strip=True):
    """Box link of a robot arm with a dark inlay and a light slot on the camera side."""
    m, L = beam(b, p0, p1, w, d, mat, ch=min(0.06, w * 0.12))
    if strip:
        hard.cbox(b, (L * 0.22, d / 2 - 0.004, -w * 0.2), (L * 0.78, d / 2 + 0.014, w * 0.2), CARBON, 0.005, m=m)
        hard.cbox(b, (L * 0.27, d / 2 + 0.008, -w * 0.06), (L * 0.73, d / 2 + 0.022, w * 0.06), LIGHT, 0.004, m=m)
    return m, L


def build_prop_a():
    """Six-axis assembly robot frozen mid-reach, a chrome wafer in its gripper. 5.7 m to the elbow."""
    b = core.Builder("cr_prop_a")
    o = V((0, 0, 0))
    hard.lathe(b, [(0, 0), (1.15, 0), (1.15, 0.09), (1.12, 0.12), (0.84, 0.12), (0.78, 0.17), (0.78, 0.95), (0.9, 1.0),
                   (0.9, 1.12), (0, 1.12)], o, Z, STEEL, 40)
    hard.bolt_circle(b, (0, 0, 0.12), Z, 0.99, 12, 0.04, BRASS)
    hazard_ring(b, o, 0.78, 0.40, 0.72, 14, t=0.025)
    hard.ring(b, (0, 0, 1.115), Z, 0.8, 0.905, 0.045, CARBON, seg=40)
    hard.lathe(b, [(0.88, 1.15), (0.88, 1.24), (0.80, 1.34), (0.80, 1.80), (0.62, 2.0), (0, 2.0)], o, Z, WHITE, 40)
    S, E, W, T = V((0, 0, 2.35)), V((-1.55, 0, 5.05)), V((1.95, 0, 4.7)), V((2.75, 0, 4.0))
    arm_link(b, S, E, 0.66, 0.52)
    joint(b, S, 0.64, 1.3, bolts=10)
    arm_link(b, E, W, 0.48, 0.42)
    joint(b, E, 0.52, 1.08)
    beam(b, W, T, 0.26, 0.26, STEEL, 0.03)
    joint(b, W, 0.34, 0.74, bolts=6)
    # shoulder drive, standing proud on the camera side
    hard.cyl(b, S + V((0.0, 0.70, 0.0)), S + V((0.0, 1.02, 0.0)), 0.26, CARBON, 24, ch=0.02, ref=X)
    hard.cyl(b, S + V((0.0, 1.0, 0.0)), S + V((0.0, 1.06, 0.0)), 0.20, STEEL, 24, ch=0.01, ref=X)
    # wrist, gripper and the wafer it is holding up to the light
    dr = (T - W).normalized()
    hard.cyl(b, T - dr * 0.06, T + dr * 0.12, 0.22, STEEL, 24, ch=0.02, ref=Y)
    Dc = T + dr * 0.72
    beam(b, T + dr * 0.1 - Y * 0.14, Dc - Y * 0.14, 0.12, 0.08, STEEL, 0.02)
    hard.cyl(b, Dc - Y * 0.20, Dc - Y * 0.08, 0.16, STEEL, 20, ch=0.015, ref=X)
    hard.lathe(b, [(0, 0), (0.50, 0), (0.50, 0.022), (0.49, 0.032), (0, 0.032)], Dc - Y * 0.016, Y, CHROME, 40, ref=X)
    for a in (90, 210, 330):
        d = V((math.cos(math.radians(a)), 0, math.sin(math.radians(a))))
        beam(b, Dc - Y * 0.14, Dc + d * 0.5 - Y * 0.14, 0.07, 0.05, STEEL, 0.012)
        hard.cbox_c(b, Dc + d * 0.52 - Y * 0.05, (0.09, 0.22, 0.09), WHITE, 0.012)
    # cable dress
    pts = core.catmull([(0.0, 0.72, 1.45), (-0.25, 0.62, 2.9), (-1.0, 0.38, 4.1), (-1.75, 0.60, 5.45), (-0.9, 0.42, 5.3),
                        (0.6, 0.36, 5.12), (1.75, 0.44, 5.02), (2.35, 0.2, 4.4)], 6)
    b.tube(pts, 0.05, RUBBER, sides=8)
    for i in (9, 21, 33):
        hard.cbox_c(b, pts[i], (0.16, 0.16, 0.16), STEEL, 0.02)
    m, L = beam(b, S.lerp(E, 0.83), S.lerp(E, 0.90), 0.3, 0.2, WHITE, 0.01)
    hard.cbox(b, (0.02, 0.256, -0.12), (L - 0.02, 0.272, 0.12), BRASS, 0.004, m=m)     # maker's plate
    return core.finalize(b, sharp_angle=50.0)


def build_prop_b():
    """Wafer-stocker tower, 7.5 m: shelves of chrome discs standing in front of a dark pane."""
    b = core.Builder("cr_prop_b")
    blk = Block(b, (-1.4, -0.7, 0), (1.4, 0.7, 7.0), mat=WHITE, ch=0.03, bevel=0.03)
    f = blk["+y"]
    D = 0.34
    f.recess(-1.24, 1.24, 1.50, 6.36, 0.12, STEEL, 0.03)
    f.recess(-1.14, 1.14, 1.58, 6.28, D, GDARK, 0.012)
    f.recess(-1.24, 1.24, 0.24, 1.30, 0.05, None, 0.02)
    f.recess(-1.08, -0.12, 0.50, 1.12, 0.07, GBLACK, 0.006)
    f.recess(-1.24, 1.24, 6.54, 6.80, 0.04, LIGHT, 0.01)
    for key in ("+x", "-x"):
        s = blk[key]
        s.recess(-0.55, 0.55, 0.30, 3.40, 0.03, None, 0.02)
        s.recess(-0.55, 0.55, 3.56, 6.70, 0.03, None, 0.02)
    blk.build()
    rows = 6
    pitch = (6.28 - 1.58) / rows
    for r in range(rows):
        v0 = 1.58 + pitch * r
        if r:
            f.box(-1.145, 1.145, v0 - 0.022, v0 + 0.022, -D - 0.004, -0.11, STEEL, 0.006)
        for c in range(4):
            if (r, c) in ((1, 2), (4, 0), (3, 3), (0, 0), (0, 1)):
                continue
            u = -0.84 + 0.56 * c
            f.lathe([(0.182, 0.0), (0.245, 0.0), (0.245, 0.02), (0.235, 0.03), (0.195, 0.03), (0.182, 0.02)],
                    u, v0 + 0.33, -D + 0.13, STEEL, 28)                      # a wafer on its frame
            f.lathe([(0, 0.0), (0.19, 0.0), (0.19, 0.014), (0, 0.014)], u, v0 + 0.33, -D + 0.134, CHROME, 28)
            f.box(u - 0.2, u + 0.2, v0 + 0.02, v0 + 0.07, -D + 0.07, -D + 0.22, STEEL, 0.008)
            for su in (-0.13, 0.13):
                f.box(u + su - 0.02, u + su + 0.02, v0 + 0.06, v0 + 0.2, -D + 0.09, -D + 0.125, STEEL, 0.006)
    for s in (-1, 1):                                                          # light down both jambs
        f.box(s * 1.18 - 0.03, s * 1.18 + 0.03, 1.62, 6.24, -0.124, -0.10, LIGHT, 0.006)
    f.box(-0.03, 0.03, 1.58, 6.28, -0.16, -0.085, STEEL, 0.008)
    f.box(-1.14, -0.03, 1.60, 1.58 + pitch - 0.03, -0.12, -0.10, FROST, 0.004)   # a frosted drawer front
    f.handle(-0.58, 1.58 + pitch * 0.5, -0.10, length=0.4, vertical=False, r=0.014, stand=0.04, mat=STEEL)
    for k, w in enumerate((0.5, 0.72, 0.36)):
        f.box(-1.0, -1.0 + w, 0.98 - 0.11 * k, 1.02 - 0.11 * k, -0.074, -0.062, LIGHT, 0.003)
    f.box(-0.30, -0.22, 0.58, 0.66, -0.074, -0.062, RED, 0.003)
    steel_hatch(f, 0.16, 1.10, 0.36, 1.18, -0.05)
    hazard(f, -1.3, 1.3, 0.05, 0.17, 0.0, t=0.008, pitch=0.16)
    # rooftop unit and exhaust
    hard.cbox(b, (-1.0, -0.5, 6.98), (1.0, 0.5, 7.4), WHITE, 0.03)
    Fr = face_at(b, "+y", (-1.0, -0.5, 6.98), (1.0, 0.5, 7.4))
    for k in range(5):
        Fr.box(-0.8, 0.2, 7.06 + 0.06 * k, 7.085 + 0.06 * k, -0.004, 0.012, CARBON, 0.004)
    hard.cyl(b, (0.62, 0, 7.38), (0.62, 0, 7.95), 0.22, STEEL, 20, ch=0.02)
    hard.ring(b, (0.62, 0, 7.6), Z, 0.2, 0.28, 0.07, STEEL, seg=20, ch=0.01)
    return core.finalize(b, sharp_angle=50.0)


def build_prop_c():
    """Sealed process chamber on four legs, 6 m with its pipework: flanged enamel vessel, three
    portholes (the middle one lit from inside), steel and brass lines."""
    b = core.Builder("cr_prop_c")
    o = V((0, 0, 0))
    R = 1.35
    for k in range(4):
        a = math.pi / 4 + math.pi / 2 * k
        d = V((math.cos(a), math.sin(a), 0))
        beam(b, d * 1.78 + Z * 0.05, d * 1.12 + Z * 1.95, 0.17, 0.17, STEEL, 0.025, side=V((-d.y, d.x, 0)))
        hard.lathe(b, [(0, 0), (0.26, 0), (0.26, 0.04), (0.13, 0.08), (0, 0.08)], d * 1.8, Z, STEEL, 12)
    ring_tube(b, (0, 0, 0.95), Z, 1.47, 0.05, STEEL, n=32, sides=6)
    hard.lathe(b, [(0, 1.15), (0.6, 1.2), (1.1, 1.5), (R, 1.95), (R, 4.05), (1.1, 4.5), (0.6, 4.8), (0.45, 4.85), (0.45, 5.1),
                   (0, 5.1)], o, Z, WHITE, 48)
    for z in (1.95, 4.05):
        hard.ring(b, (0, 0, z - 0.09), Z, R - 0.05, R + 0.16, 0.18, STEEL, seg=48, ch=0.03)
        hard.bolt_circle(b, (0, 0, z + 0.09), Z, R + 0.085, 28, 0.034, BRASS)
    for z in (2.62, 3.5):
        hard.ring(b, (0, 0, z), Z, R - 0.05, R + 0.012, 0.05, CARBON, seg=48)
    hazard_ring(b, o, R, 2.18, 2.40, 30, t=0.02)
    for ang, glass in ((50, GDARK), (90, LIGHT), (130, GDARK)):
        d = V((math.cos(math.radians(ang)), math.sin(math.radians(ang)), 0))
        c = d * (R - 0.06) + Z * 3.06
        hard.lathe(b, [(0.34, -0.1), (0.34, 0.11), (0.31, 0.15), (0.25, 0.15), (0.23, 0.11)], c, d, STEEL, 28, ref=Z)
        hard.lathe(b, [(0.23, 0.11), (0.12, 0.12), (0.0, 0.122)], c, d, glass, 24, ref=Z)
        hard.bolt_circle(b, c + d * 0.15, d, 0.282, 10, 0.022, BRASS, ref=Z)
    hard.ring(b, (0, 0, 5.0), Z, 0.4, 0.64, 0.13, STEEL, seg=24, ch=0.02)
    hard.bolt_circle(b, (0, 0, 5.13), Z, 0.54, 10, 0.03, BRASS)
    b.tube([(0, 0, 5.05), (0, 0, 5.5), (-0.1, 0, 5.78), (-0.32, 0, 5.94), (-0.6, 0, 6.0), (-1.6, 0, 6.0), (-1.88, 0, 5.94),
            (-2.04, 0, 5.78), (-2.1, 0, 5.5), (-2.1, 0, 0.0)], 0.14, STEEL, sides=14)
    for z in (4.2, 2.6, 1.0):
        hard.flange(b, (-2.1, 0, z), Z, 0.14, STEEL, width=0.07, t=0.07, bolts=6, bolt_mat=BRASS)
    beam(b, (-1.3, 0, 3.4), (-2.1, 0, 3.4), 0.1, 0.1, STEEL, 0.015)
    b.tube([(R - 0.1, 0.35, 3.5), (1.85, 0.35, 3.5), (1.99, 0.35, 3.46), (2.06, 0.35, 3.36), (2.1, 0.35, 3.2), (2.1, 0.35, 0.0)],
           0.07, BRASS, sides=12)
    hard.flange(b, (2.1, 0.35, 2.5), Z, 0.07, BRASS, width=0.045, t=0.05, bolts=6, bolt_mat=STEEL)
    hard.handwheel(b, (2.1, 0.42, 1.7), Y, 0.2, 0.1, STEEL, spokes=5, ref=X)
    # control box on the camera-side leg
    hard.cbox(b, (0.95, 1.22, 0.85), (1.5, 1.42, 1.6), WHITE, 0.02)
    hard.cbox(b, (1.0, 1.41, 1.15), (1.45, 1.43, 1.52), GBLACK, 0.006)
    hard.cbox(b, (1.06, 1.425, 1.40), (1.30, 1.435, 1.43), LIGHT, 0.003)
    hard.cbox(b, (1.36, 1.425, 0.94), (1.42, 1.435, 1.0), RED, 0.003)
    return core.finalize(b, sharp_angle=50.0)


def build_prop_d():
    """Filter-fan unit bank on legs: three fans in an enamel plenum, light falling from its
    underside, two ducts going up. 8 m."""
    b = core.Builder("cr_prop_d")
    for sx in (-1.9, 1.9):
        for sy in (-0.55, 0.55):
            hard.cbox(b, (sx - 0.1, sy - 0.1, 0.02), (sx + 0.1, sy + 0.1, 2.45), STEEL, 0.02)
            hard.cbox(b, (sx - 0.24, sy - 0.24, 0), (sx + 0.24, sy + 0.24, 0.05), STEEL, 0.012)
        Fl = face_at(b, "+y", (sx - 0.1, -0.65, 0), (sx + 0.1, 0.65, 2.45))
        hazard(Fl, sx - 0.092, sx + 0.092, 0.14, 0.96, 0.0, t=0.006, pitch=0.16)
        beam(b, (sx, -0.5, 1.55), (sx, 0.5, 1.55), 0.09, 0.09, STEEL, 0.015, side=X)
    rod(b, (-1.9, -0.55, 0.3), (1.9, -0.55, 2.2), 0.03, STEEL)
    rod(b, (1.9, -0.55, 0.3), (-1.9, -0.55, 2.2), 0.03, STEEL)
    blk = Block(b, (-2.25, -0.85, 2.4), (2.25, 0.85, 3.9), mat=WHITE, ch=0.03, bevel=0.03)
    blk.edge_mat[("+y", "-z")] = STEEL
    f, bot = blk["+y"], blk["-z"]
    cus = (-1.45, 0.0, 1.45)
    for cu in cus:
        f.recess(cu - 0.62, cu + 0.62, 2.54, 3.76, 0.14, STEEL, 0.03)
        bot.recess(cu - 0.6, cu + 0.6, -0.68, 0.68, 0.05, LIGHT, 0.02)
    for key in ("+x", "-x"):
        blk[key].recess(-0.68, 0.68, 2.56, 3.74, 0.04, None, 0.02)
    blk.build()
    cv = 3.15
    for cu in cus:
        f.lathe([(0.46, -0.144), (0.58, -0.144), (0.58, -0.03), (0.55, -0.008), (0.49, -0.008), (0.46, -0.04)], cu, cv, 0.0,
                STEEL, 36)
        f.lathe([(0.0, -0.144), (0.47, -0.144), (0.47, -0.118), (0.0, -0.118)], cu, cv, 0.0, CARBON, 28)
        f.lathe([(0, -0.12), (0.13, -0.12), (0.13, -0.045), (0.09, -0.02), (0, -0.02)], cu, cv, 0.0, WHITE, 16)
        for k in range(5):
            a = 2 * math.pi * k / 5 + cu
            f.rbox(cu + 0.29 * math.cos(a), cv + 0.29 * math.sin(a), -0.085, (0.32, 0.13, 0.012), STEEL, 0.004,
                   rot_n=math.degrees(a), rot_u=22)
        for rr in (0.24, 0.38):
            ring_tube(b, f.P(cu, cv, -0.016), Y, rr, 0.011, STEEL, n=28, sides=5, ref=X)
        for k in range(4):
            a = math.pi / 4 + math.pi / 2 * k
            f.tube([(cu + 0.12 * math.cos(a), cv + 0.12 * math.sin(a), -0.03), (cu + 0.5 * math.cos(a), cv + 0.5 * math.sin(a), -0.016)],
                   0.011, STEEL, sides=5)
    for (x, r, top) in ((-1.2, 0.42, 8.0), (0.95, 0.30, 6.9)):
        hard.lathe(b, [(r + 0.16, 3.88), (r + 0.16, 4.02), (r, 4.24), (r, top)], (x, 0, 0), Z, WHITE, 28)
        hard.ring(b, (x, 0, 3.88), Z, r - 0.02, r + 0.2, 0.06, STEEL, seg=28, ch=0.01)
        for z in (5.0, 6.3):
            hard.flange(b, (x, 0, z), Z, r, STEEL, width=0.08, t=0.08, bolts=10, bolt_mat=BRASS, seg=28)
    hard.ring(b, (-1.2, 0, 7.9), Z, 0.38, 0.48, 0.1, STEEL, seg=28, ch=0.02)
    b.tube([(0.95, 0, 6.85), (0.95, 0, 7.2), (0.95, -0.12, 7.48), (0.95, -0.4, 7.62), (0.95, -1.1, 7.62)], 0.30, WHITE, sides=20)
    # starter box with a brass conduit up into the plenum
    hard.cbox(b, (-2.06, 0.64, 1.1), (-1.74, 0.80, 1.62), WHITE, 0.015)
    hard.cbox(b, (-2.0, 0.795, 1.32), (-1.8, 0.81, 1.54), GBLACK, 0.004)
    b.tube([(-1.9, 0.72, 1.6), (-1.9, 0.72, 2.42)], 0.025, BRASS, sides=8)
    return core.finalize(b, sharp_angle=50.0)


PROP = "floor level, center of the footprint; front toward +Y"
job("cr_prop_a", build_prop_a, "prop", "floor level, center of the pedestal; the arm reaches toward +X",
    "Six-axis assembly robot frozen mid-reach: steel pedestal with a hazard band, enamel links with dark inlays "
    "and light slots, steel joint caps on brass bolts, a chrome wafer held up in a three-finger gripper, black "
    "cable dress. 5.7 m tall, reaches from x -2.1 to +4.0.", shot=dict(az=74, el=6, lens=60))
job("cr_prop_b", build_prop_b, "prop", PROP,
    "Wafer-stocker tower, 2.8 x 1.4 x 7.95 m: six shelves of chrome discs in front of a dark pane, light down both "
    "jambs and across the head, a frosted drawer front, console with a black screen and a steel load hatch, "
    "rooftop unit with an exhaust stub.", shot=dict(az=70, el=6, lens=60))
job("cr_prop_c", build_prop_c, "prop", PROP,
    "Sealed process chamber, 6 m with its pipework: enamel vessel on four steel legs, two brass-bolted flange "
    "bands, three portholes (the middle one Light_Panel: something is running inside), a steel vent line over the "
    "top and a valved brass line.", shot=dict(az=74, el=6, lens=60))
job("cr_prop_d", build_prop_d, "prop", PROP,
    "Filter-fan unit bank, 4.5 m wide, 8 m tall: three fans in an enamel plenum on hazard-footed steel legs, "
    "Light_Panel outlets on the underside, two flanged ducts going up (one elbows back).",
    shot=dict(az=70, el=4, lens=60))


# ----------------------------------------------------------------------------------------------
# 7. Small things on the walkways
# ----------------------------------------------------------------------------------------------
def build_deco_a():
    """Tool cart: four drawers, a steel-rimmed top with a few things on it, push handle, castors."""
    b = core.Builder("cr_deco_a")
    for sx in (-0.34, 0.34):
        for sy in (-0.17, 0.17):
            hard.cyl(b, (sx, sy - 0.02, 0.05), (sx, sy + 0.02, 0.05), 0.05, RUBBER, 14, ch=0.008, ref=X)
            for s in (-1, 1):
                hard.cbox(b, (sx - 0.014, sy + s * 0.028 - 0.005, 0.04), (sx + 0.014, sy + s * 0.028 + 0.005, 0.13), STEEL, 0.003)
            hard.cyl(b, (sx, sy, 0.118), (sx, sy, 0.15), 0.034, STEEL, 10, ch=0.004)
    blk = Block(b, (-0.42, -0.24, 0.14), (0.42, 0.24, 0.88), mat=WHITE, ch=0.012, bevel=0.008)
    f = blk["+y"]
    f.recess(-0.40, 0.40, 0.155, 0.215, 0.012, CARBON, 0.004)
    for k in range(4):
        v0 = 0.235 + 0.158 * k
        if k:
            hgap(f, v0, -0.395, 0.395, 0.014, 0.014)
        f.recess(-0.2, 0.2, v0 + 0.085, v0 + 0.122, 0.02, STEEL, 0.005)
    for key in ("+x", "-x"):
        blk[key].recess(-0.19, 0.19, 0.24, 0.82, 0.012, None, 0.008)
    blk.build()
    hazard(f, -0.395, 0.395, 0.16, 0.21, -0.012, t=0.004, pitch=0.07)
    f.bolt(0.34, 0.83, 0.0, 0.012, BRASS)
    for (x0, x1, y0, y1) in ((-0.43, 0.43, 0.225, 0.25), (-0.43, 0.43, -0.25, -0.225), (-0.43, -0.405, -0.23, 0.23),
                             (0.405, 0.43, -0.23, 0.23)):
        hard.cbox(b, (x0, y0, 0.86), (x1, y1, 0.935), STEEL, 0.006)
    hard.cbox(b, (-0.41, -0.23, 0.874), (0.41, 0.23, 0.888), RUBBER, 0.003)
    hard.cyl(b, (-0.26, 0.04, 0.885), (-0.26, 0.04, 1.06), 0.055, CHROME, 18, ch=0.012)
    hard.cyl(b, (-0.26, 0.04, 1.055), (-0.26, 0.04, 1.10), 0.022, BRASS, 10, ch=0.004)
    hard.cbox(b, (-0.08, -0.14, 0.885), (0.16, 0.10, 0.99), WHITE, 0.012)
    hard.cbox(b, (-0.06, -0.12, 0.985), (0.14, 0.08, 0.998), FROST, 0.004)
    hard.cbox(b, (0.22, -0.12, 0.885), (0.37, 0.12, 0.90), GBLACK, 0.004)
    pts = [(-0.42, -0.19, 0.80), (-0.49, -0.19, 0.84), (-0.52, -0.19, 0.90), (-0.52, -0.19, 0.99), (-0.52, 0.19, 0.99),
           (-0.52, 0.19, 0.90), (-0.49, 0.19, 0.84), (-0.42, 0.19, 0.80)]
    b.tube(pts, 0.014, STEEL, sides=10)
    return core.finalize(b, sharp_angle=50.0)


def carrier(b, m, handle=False):
    """A sealed wafer carrier: enamel shell, frosted window, steel latches, a brass tag."""
    hard.cbox(b, (-0.23, -0.2, 0.02), (0.23, 0.2, 0.34), WHITE, 0.03, m=m)
    hard.cbox(b, (-0.233, -0.203, 0.068), (0.233, 0.203, 0.08), CARBON, 0.002, m=m)          # lid seam
    hard.cbox(b, (-0.155, 0.186, 0.085), (0.155, 0.204, 0.285), STEEL, 0.004, m=m)          # window frame
    if handle:
        pts = [m @ V(q) for q in ((-0.11, 0, 0.35), (-0.11, 0, 0.40), (-0.09, 0, 0.425), (0.09, 0, 0.425), (0.11, 0, 0.40),
                                  (0.11, 0, 0.35))]
        b.tube(pts, 0.012, STEEL, sides=8)
    hard.cbox(b, (-0.24, -0.21, 0.0), (0.24, 0.21, 0.045), CARBON, 0.008, m=m)
    hard.cbox(b, (-0.2, -0.17, 0.33), (0.2, 0.17, 0.36), STEEL, 0.008, m=m)
    hard.cbox(b, (-0.14, 0.19, 0.10), (0.14, 0.208, 0.27), FROST, 0.004, m=m)
    for sx in (-1, 1):
        hard.cbox(b, (sx * 0.195 - 0.018, 0.192, 0.08), (sx * 0.195 + 0.018, 0.214, 0.29), STEEL, 0.004, m=m)
        hard.cbox(b, (sx * 0.235 - 0.012, -0.09, 0.2), (sx * 0.235 + 0.012, 0.09, 0.235), STEEL, 0.004, m=m)
    hard.cbox(b, (-0.05, 0.196, 0.287), (0.05, 0.212, 0.312), BRASS, 0.003, m=m)


def build_deco_b():
    b = core.Builder("cr_deco_b")
    for k, (dx, rz) in enumerate(((0.0, 0.0), (0.012, 3.0), (-0.008, -2.0))):
        carrier(b, Matrix.Translation((-0.22 + dx, 0, 0.36 * k)) @ Matrix.Rotation(math.radians(rz), 4, "Z"), handle=k == 2)
    carrier(b, Matrix.Translation((0.33, 0.03, 0)) @ Matrix.Rotation(math.radians(-7), 4, "Z"), handle=True)
    return core.finalize(b, sharp_angle=50.0)


def build_deco_c():
    """Safety bollard pair: hazard-banded posts with beacon tops and a striped belt between."""
    b = core.Builder("cr_deco_c")
    for sx in (-0.5, 0.5):
        c = V((sx, 0, 0))
        hard.lathe(b, [(0, 0), (0.17, 0), (0.17, 0.022), (0.15, 0.04), (0.07, 0.06), (0.058, 0.11), (0.0, 0.11)], c, Z, CARBON, 24)
        hard.lathe(b, [(0.044, 0.10), (0.044, 0.86)], c, Z, WHITE, 18)
        hazard_bands(b, c, 0.044, 0.24, 0.74, 5, seg=18)
        hard.lathe(b, [(0.044, 0.83), (0.07, 0.85), (0.07, 0.935), (0.058, 0.945)], c, Z, STEEL, 18)
        hard.lathe(b, [(0.058, 0.945), (0.058, 1.01), (0.045, 1.045), (0.0, 1.055)], c, Z, LIGHT, 18)
        hard.ring(b, c + Z * 0.972, Z, 0.05, 0.064, 0.012, STEEL, seg=18)
    hard.cbox(b, (-0.435, -0.004, 0.86), (0.435, 0.004, 0.925), CARBON, 0.002)
    Fb = face_at(b, "+y", (-0.435, -0.004, 0.86), (0.435, 0.003, 0.925))
    hazard(Fb, -0.432, 0.432, 0.863, 0.922, 0.0, t=0.002, pitch=0.08)
    return core.finalize(b, sharp_angle=50.0)


job("cr_deco_a", build_deco_a, "deco", "floor level, center of the footprint; drawers toward +Y",
    "Tool cart, 0.95 x 0.5 x 1.1 m: four enamel drawers with steel pulls over a hazard kick strip, steel-rimmed top "
    "with a chrome canister, a carrier and a tablet, push handle, four castors.", shot=dict(az=62, el=14, lens=70))
job("cr_deco_b", build_deco_b, "deco", "floor level, center of the stack's footprint; windows toward +Y",
    "Sealed white carriers: a stack of three and one beside it, each 0.48 x 0.42 x 0.36 m with a frosted window, "
    "steel latches and a brass tag.", shot=dict(az=64, el=14, lens=70))
job("cr_deco_c", build_deco_c, "deco", "floor level, midway between the two posts (posts at x = -0.5 and +0.5)",
    "Safety bollard pair, 1.06 m: hazard-banded posts on heavy feet with Light_Panel beacon tops and a hazard-striped "
    "belt between them.", shot=dict(az=68, el=10, lens=70))


# ----------------------------------------------------------------------------------------------
# 8. Hanging things (origin at the top)
# ----------------------------------------------------------------------------------------------
def build_hang_a():
    """Ceiling utility drop, 4.07 m: a tidy bundle of cables and gas lines ending in a connector
    head with brass couplings."""
    b = core.Builder("cr_hang_a")
    dn = -Z
    o = V((0, 0, 0))
    hard.cbox(b, (-0.3, -0.2, -0.04), (0.3, 0.2, 0.0), STEEL, 0.008)
    for sx in (-0.24, 0.24):
        for sy in (-0.14, 0.14):
            hard.bolt(b, (sx, sy, -0.04), dn, 0.016, BRASS)
    hard.lathe(b, [(0.2, 0.03), (0.2, 0.10), (0.135, 0.22), (0.135, 0.32), (0.0, 0.32)], o, dn, WHITE, 24)
    L = 3.3
    lines = ((RUBBER, 0.032), (STEEL, 0.022), (RUBBER, 0.028), (BRASS, 0.02), (STEEL, 0.022))
    for k, (mat, r) in enumerate(lines):
        a = 2 * math.pi * k / 5 + 0.3
        x, y = 0.066 * math.cos(a), 0.066 * math.sin(a)
        b.tube([(x, y, -0.25), (x, y, -L - 0.05)], r, mat, sides=10)
    for i, z in enumerate((0.7, 1.45, 2.2, 2.95)):
        hard.cyl(b, (0, 0, -z - 0.035), (0, 0, -z + 0.035), 0.112, STEEL, 18, ch=0.01)
        hard.bolt(b, (0.0, 0.112, -z), Y, 0.014, BRASS)
    # a coiled hose alongside, from the third clamp to the head
    n = 90
    pts = [V((0.112, 0, -2.2)), V((0.2, 0, -2.25))]
    for i in range(n + 1):
        t = i / n
        a = 2 * math.pi * 9 * t
        pts.append(V((0.2 + 0.045 * math.cos(a) - 0.045, 0.045 * math.sin(a), -2.3 - 1.05 * t)))
    pts.append(V((0.12, 0, -3.42)))
    b.tube(pts, 0.011, RUBBER, sides=6)
    # connector head
    h0 = V((0, 0, -L + 0.05))
    hard.lathe(b, [(0.09, 0.0), (0.11, 0.05), (0.2, 0.16), (0.2, 0.42), (0.17, 0.47)], h0, dn, WHITE, 28)
    hard.lathe(b, [(0.2, 0.21), (0.207, 0.214), (0.207, 0.276), (0.2, 0.28)], h0, dn, HAZ, 28)
    hard.lathe(b, [(0.2, 0.29), (0.207, 0.294), (0.207, 0.346), (0.2, 0.35)], h0, dn, CARBON, 28)
    hard.lathe(b, [(0.17, 0.47), (0.215, 0.47), (0.215, 0.53), (0.17, 0.53)], h0, dn, STEEL, 28)
    hard.lathe(b, [(0.17, 0.53), (0.198, 0.53), (0.198, 0.58), (0.17, 0.58)], h0, dn, LIGHT, 28)
    hard.lathe(b, [(0.17, 0.58), (0.188, 0.58), (0.188, 0.66), (0.15, 0.70), (0.0, 0.70)], h0, dn, WHITE, 28)
    for k in range(4):
        a = math.pi / 4 + math.pi / 2 * k
        hard.lathe(b, [(0.032, -0.01), (0.032, 0.06), (0.022, 0.07), (0.022, 0.12), (0.0, 0.12)],
                   h0 + V((0.09 * math.cos(a), 0.09 * math.sin(a), -0.70)), dn, BRASS, 12)
    hard.lathe(b, [(0.04, -0.01), (0.04, 0.035), (0.0, 0.035)], h0 - Z * 0.70, dn, STEEL, 12)
    z0 = h0.z
    b.tube([(-0.19, 0, z0 - 0.22), (-0.29, 0, z0 - 0.22), (-0.32, 0, z0 - 0.26), (-0.32, 0, z0 - 0.42), (-0.29, 0, z0 - 0.46),
            (-0.19, 0, z0 - 0.46)], 0.013, STEEL, sides=8)
    return core.finalize(b, sharp_angle=50.0)


def build_hang_b():
    """Suspended luminous panel, 2.6 x 0.84 m, on four thin rods, tipped 24 degrees toward the
    camera like a theatre light so its lit face shows in the side view."""
    b = core.Builder("cr_hang_b")
    th = math.radians(24)
    m = Matrix.Translation((0, 0, -3.3)) @ Matrix.Rotation(th, 4, "X")
    for sx in (-0.9, 0.9):
        tops = []
        for sy in (-0.28, 0.28):
            p = m @ V((sx, sy, 0.07))
            tops.append(p)
            rod(b, (p.x, p.y, -0.02), p, 0.009, STEEL, 6)
            hard.cyl(b, (p.x, p.y, p.z + 0.22), (p.x, p.y, p.z + 0.36), 0.022, BRASS, 10, ch=0.004)
            hard.sphere(b, p, 0.03, STEEL, 10, 6)
            hard.bolt(b, (p.x, p.y * 0.4, -0.03), -Z, 0.012, BRASS)
        hard.cbox(b, (sx - 0.12, tops[0].y - 0.1, -0.03), (sx + 0.12, tops[1].y + 0.1, 0.0), STEEL, 0.006)
    hard.cbox(b, (-1.3, -0.42, -0.07), (1.3, 0.42, 0.07), WHITE, 0.02, m=m)
    hard.cbox(b, (-1.24, -0.36, -0.115), (1.24, 0.36, -0.06), LIGHT, 0.01, m=m)
    for k in (-1, 0, 1):                                                       # diffuser bars
        hard.cbox(b, (k * 0.83 - 0.012, -0.37, -0.122), (k * 0.83 + 0.012, 0.37, -0.10), STEEL, 0.004, m=m)
    for sy in (-1, 1):
        hard.cbox(b, (-1.2, sy * 0.415 - 0.012, -0.035), (1.2, sy * 0.415 + 0.012, 0.035), LIGHT, 0.004, m=m)
    for sx in (-1, 1):
        hard.cbox(b, (sx * 1.305 - 0.018, -0.43, -0.085), (sx * 1.305 + 0.018, 0.43, 0.085), STEEL, 0.006, m=m)
    hard.cbox(b, (-0.3, -0.12, 0.06), (0.3, 0.12, 0.13), WHITE, 0.012, m=m)                  # driver housing
    hard.cbox(b, (-0.22, 0.118, 0.075), (0.22, 0.126, 0.115), CARBON, 0.003, m=m)
    hard.lathe(b, [(0.06, 0.0), (0.06, 0.02), (0.02, 0.05), (0.0, 0.05)], (0, 0, 0), -Z, STEEL, 14)
    end = m @ V((0, 0, 0.125))
    b.tube(core.catmull([(0, 0, -0.04), (0.05, 0, -1.1), (-0.04, 0, -2.2), end], 6), 0.012, RUBBER, sides=6)
    return core.finalize(b, sharp_angle=50.0)


job("cr_hang_a", build_hang_a, "hanging", "top center of the ceiling plate; hangs down -Z",
    "Ceiling utility drop, 4.07 m: clamped bundle of two cables, two steel gas lines and a brass one, a coiled hose, "
    "and a connector head with a hazard band, a Light_Panel status ring, four brass couplings and a pull handle.",
    shot=dict(az=70, el=2, lens=70, ground=False), pivot="origin (top)")
job("cr_hang_b", build_hang_b, "hanging", "ceiling level, center between the two ceiling plates; hangs down -Z",
    "Suspended luminous panel, 2.6 x 0.84 m, centered 3.3 m below the origin and tipped 24 degrees toward the "
    "camera: enamel frame, Light_Panel diffuser underneath and a lit edge front and back, four thin rods with "
    "brass turnbuckles, a feed cable.",
    shot=dict(az=64, el=-4, lens=70, ground=False), pivot="origin (top)", light=[0.0, 0.1, -3.5],
    light_dir=[0.0, 0.407, -0.914])


# ----------------------------------------------------------------------------------------------
# 9. Foreground
# ----------------------------------------------------------------------------------------------
def build_fg_a():
    """Gantry leg for the foreground: an 8 m enamel column on a bolted foot, hazard-wrapped at the
    base, light slots up its face, a girder stub and knee brace at the top."""
    b = core.Builder("cr_fg_a")
    hard.cbox(b, (-0.7, -0.55, 0), (0.7, 0.55, 0.08), STEEL, 0.015)
    for sx in (-0.58, 0.0, 0.58):
        for sy in (-0.44, 0.44):
            hard.bolt(b, (sx, sy, 0.08), Z, 0.035, BRASS)
    blk = Block(b, (-0.4, -0.32, 0.07), (0.4, 0.32, 8.0), mat=WHITE, ch=0.03, bevel=0.03)
    f = blk["+y"]
    f.recess(-0.35, 0.35, 0.24, 1.46, 0.03, CARBON, 0.01)
    for (v0, v1) in ((1.78, 3.60), (3.92, 5.66), (6.02, 7.2)):
        f.recess(-0.30, 0.30, v0, v1, 0.04, None, 0.03)
    for (v0, v1) in ((2.05, 3.33), (4.19, 5.39)):
        f.recess(-0.07, 0.07, v0, v1, 0.075, LIGHT, 0.012)
    for key in ("+x", "-x"):
        s = blk[key]
        s.recess(-0.27, 0.27, 0.24, 1.46, 0.03, CARBON, 0.01)
        for (v0, v1) in ((1.78, 3.60), (3.92, 5.66), (6.02, 7.2)):
            s.recess(-0.22, 0.22, v0, v1, 0.04, None, 0.03)
    blk.build()
    hazard(f, -0.34, 0.34, 0.25, 1.45, -0.03, t=0.012, pitch=0.3)
    for key in ("+x", "-x"):
        hazard(blk[key], -0.26, 0.26, 0.25, 1.45, -0.03, t=0.012, pitch=0.3)
    for z in (1.54, 5.76):
        hard.cbox(b, (-0.45, -0.37, z), (0.45, 0.37, z + 0.16), STEEL, 0.02)
    hard.cbox(b, (-1.2, -0.38, 7.36), (2.6, 0.38, 8.05), WHITE, 0.04)
    hard.cbox(b, (-1.25, -0.43, 7.26), (2.65, 0.43, 7.38), STEEL, 0.02)
    hard.cbox(b, (-1.0, 0.37, 7.56), (2.4, 0.392, 7.68), LIGHT, 0.006)
    for x in (-0.8, 0.9, 1.75):
        hard.cbox(b, (x - 0.03, 0.364, 7.42), (x + 0.03, 0.39, 8.0), CARBON, 0.004)
    beam(b, (0.38, 0, 5.9), (2.2, 0, 7.3), 0.24, 0.3, STEEL, 0.03)
    b.tube([(-0.445, 0.12, 0.08), (-0.445, 0.12, 7.3)], 0.032, BRASS, sides=10)
    for z in (0.9, 2.7, 4.6, 6.6):
        hard.cbox(b, (-0.5, 0.06, z - 0.04), (-0.39, 0.18, z + 0.04), STEEL, 0.008)
    return core.finalize(b, sharp_angle=50.0)


job("cr_fg_a", build_fg_a, "foreground", "floor level, center of the column (the girder stub reaches toward +X)",
    "Foreground gantry leg, 8.05 m: 0.8 x 0.64 m enamel column on a brass-bolted steel foot, hazard stripes around "
    "the bottom 1.2 m, two Light_Panel slots up the face, steel collars, a brass conduit, and a girder stub "
    "(x -1.25..+2.65) with a knee brace at the top.", shot=dict(az=68, el=4, lens=60))


# ----------------------------------------------------------------------------------------------
# Previews: bright and even, like the place itself
# ----------------------------------------------------------------------------------------------
def place(obj, x, z, y=0.0, rot_z=0.0):
    o = bpy.data.objects.new(obj.name + "_i", obj.data)
    o.location = core.scene_pos((x, y, z))
    o.rotation_euler = (0, 0, -rot_z)
    bpy.context.scene.collection.objects.link(o)
    return o


def clean_world(strength=0.9, backdrop=(0.30, 0.33, 0.37)):
    sc = bpy.context.scene
    world = bpy.data.worlds.get("PvWorld") or bpy.data.worlds.new("PvWorld")
    sc.world = world
    world.use_nodes = True
    nt = world.node_tree
    nt.nodes.clear()
    out = nt.nodes.new("ShaderNodeOutputWorld")
    mix = nt.nodes.new("ShaderNodeMixShader")
    lp = nt.nodes.new("ShaderNodeLightPath")
    amb = nt.nodes.new("ShaderNodeBackground")
    amb.inputs[0].default_value = (0.93, 0.96, 1.0, 1)
    amb.inputs[1].default_value = strength
    cam = nt.nodes.new("ShaderNodeBackground")
    cam.inputs[0].default_value = (*backdrop, 1)
    cam.inputs[1].default_value = 1.0
    nt.links.new(lp.outputs["Is Camera Ray"], mix.inputs[0])
    nt.links.new(amb.outputs[0], mix.inputs[1])
    nt.links.new(cam.outputs[0], mix.inputs[2])
    nt.links.new(mix.outputs[0], out.inputs[0])


def shot(objs, args, name, az=62.0, el=14.0, lens=60.0, margin=0.86, ground=True, sun=2.6, exposure=0.25,
         ground_color=(0.36, 0.38, 0.41), frame=None, ground_z=None):
    if args.no_preview:
        return
    if not isinstance(objs, (list, tuple)):
        objs = [objs]
    sc = preview._scene(args)
    keep = {o.name for o in objs}
    for o in sc.objects:
        o.hide_render = o.name not in keep
    preview._clear_helpers()
    clean_world()
    sc.view_settings.exposure = exposure
    mn, mx, _ = preview._bounds(frame or objs)
    diag = max((mx - mn).length, 0.05)
    s = preview._light("PvSun", "SUN", (0, 0, 10), (1.0, 0.98, 0.95), sun)
    s.data.angle = math.radians(12)
    a, e = math.radians(az + 42), math.radians(48)
    dvec = Vector((math.cos(e) * math.cos(a), -math.cos(e) * math.sin(a), math.sin(e)))
    s.rotation_euler = (-dvec).to_track_quat("-Z", "Y").to_euler()
    if ground:
        g = diag * 60
        z = (mn.z if ground_z is None else ground_z) - 0.0005
        preview._plane("PvGround", [(-g, -g, z), (g, -g, z), (g, g, z), (-g, g, z)], ground_color, rough=0.6)
    preview._camera(frame or objs, az, el, lens, margin)
    preview._render(os.path.join(args.out, "previews", name + ".jpg"))
    preview._clear_helpers()
    for o in sc.objects:
        o.hide_render = False


def assembly_tiles(args, B):
    """Tiling check: a wall of every block with trims and caps."""
    objs = [place(B("cr_hull_block_4x2_a"), 0, 0), place(B("cr_hull_block_2x2_a"), 4, 0),
            place(B("cr_hull_block_4x2_b"), 6, 0), place(B("cr_hull_block_2x2_b"), 0, 2),
            place(B("cr_hull_block_2x1"), 2, 2), place(B("cr_hull_block_1x1"), 2, 3),
            place(B("cr_hull_block_1x1"), 3, 3), place(B("cr_hull_block_4x1"), 4, 2),
            place(B("cr_hull_block_2x1"), 8, 2), place(B("cr_hull_block_1x1"), 4, 3),
            place(B("cr_hull_block_2x1"), 5, 3)]
    trim = B("cr_hull_top_trim_1")
    objs += [place(trim, x, 4) for x in (0, 1, 2, 3, 4)] + [place(trim, x, 3) for x in (7, 8, 9)]
    objs += [place(B("cr_hull_edge_cap"), 10, z) for z in (0, 1, 2)]
    objs += [place(B("cr_hull_edge_cap_l"), 0, z) for z in (0, 1, 2, 3)]
    shot(objs, args, "cr_assembly_tiles", az=82, el=8, lens=50)
    for o in objs:
        bpy.data.objects.remove(o)


def assembly(args, B):
    """The place put together: a strip of ground with its trim, a walkway, lamp and decor, the
    wall behind with a gap onto a far piece, props, things hanging, the hero for scale."""
    T = "cr_hull_block_"
    ground = [place(B(T + "4x2_a"), 0, 0), place(B(T + "2x2_a"), 4, 0), place(B(T + "4x2_b"), 6, 0),
              place(B(T + "2x2_b"), 10, 0), place(B(T + "4x1"), 12, 1), place(B(T + "2x1"), 12, 0),
              place(B(T + "1x1"), 14, 0), place(B(T + "1x1"), 15, 0), place(B(T + "2x2_a"), 16, 0),
              place(B(T + "2x1"), 18, 1), place(B(T + "2x1"), 18, 0)]
    ground += [place(B("cr_hull_top_trim_1"), x, 2) for x in range(20)]
    ground += [place(B("cr_hull_edge_cap_l"), 0, z) for z in (0, 1)] + [place(B("cr_hull_edge_cap"), 20, z) for z in (0, 1)]
    fz = 2.1
    wall = [place(B("cr_bg_wall_panel_8x8"), -0.5, 2, y=-3.05), place(B("cr_bg_wall_panel_8x8"), 11.5, 2, y=-3.05)]
    rest = [place(B("cr_lamp_post"), 3.2, fz, y=0.3), place(B("cr_deco_a"), 5.6, fz, y=0.3),
            place(B("cr_deco_b"), 9.1, fz, y=0.2), place(B("cr_deco_c"), 13.1, fz, y=0.5),
            place(B("cr_platform_grate_4"), 9.8, 5.4), place(B("cr_platform_grate_2"), 4.6, 6.6),
            place(B("cr_prop_a"), 2.2, 2, y=-1.9), place(B("cr_prop_c"), 9.6, 2, y=-1.6),
            place(B("cr_prop_b"), 15.6, 2, y=-2.2), place(B("cr_prop_d"), 22.6, 0, y=-1.6),
            place(B("cr_hang_a"), 7.2, 11.2, y=-0.6), place(B("cr_hang_b"), 4.9, 12.6, y=0.3),
            place(B("cr_fg_a"), 18.6, 0, y=2.8),
            place(B("cr_bg_c"), 8.5, 0, y=-38.0), place(B("cr_bg_a"), 30.0, 0, y=-46.0), place(B("cr_bg_b"), -14.0, 0, y=-52.0)]
    robot = []
    path = os.path.join(args.out, "robot_body.glb")
    if os.path.exists(path):
        before = set(bpy.data.objects)
        bpy.ops.import_scene.gltf(filepath=path)
        for o in set(bpy.data.objects) - before:
            if o.parent is None:
                o.location = core.scene_pos((11.6, 0.0, 6.15))
            robot.append(o)
    objs = ground + wall + rest + robot
    shot(objs, args, "cr_assembly", az=84, el=5, lens=50, margin=0.97, frame=ground + wall, ground_z=0.0,
         ground_color=(0.62, 0.64, 0.66))
    shot(objs, args, "cr_assembly_close", az=74, el=8, lens=50, margin=1.0, ground_z=0.0,
         frame=[ground[2], ground[3], rest[4]] + robot, ground_color=(0.62, 0.64, 0.66))
    for o in objs:
        bpy.data.objects.remove(o)


def main():
    args = core.parse_args()
    core.reset_scene()
    built = {}

    def B(name):
        if name not in built:
            built[name] = JOBS[name][0]()
        return built[name]

    for name, (fn, cat, origin, notes, extra, sh) in JOBS.items():
        if not core.wanted(args, name):
            continue
        res = B(name)
        obj = res
        core.ship(obj, args, cat, origin, notes, **extra)
        shot(obj, args, name, **sh)
    if not args.only or "cr_assembly_tiles" in args.only:
        assembly_tiles(args, B)
    if not args.only or "cr_assembly" in args.only:
        assembly(args, B)


if __name__ == "__main__":
    main()
