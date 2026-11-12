"""SPARK level 3 kit: THE DATA CORE. The machine's memory: a tower of black glass and neon.

Every asset is the `dc_` counterpart of a dark-hall asset; the game picks the themed mesh by
prefix and falls back to the original, so names, origins, walk surfaces and tile sizes match
the originals (build_hull.py, build_platforms.py, build_lamps.py, build_background.py).

  dc_hull_block_1x1 .. 4x2_b   server blocks: black glass in aluminium mullions, blade racks,
                               drive bays, cooling fins; 4x2_a is the mainframe face with the
                               status ring, 4x2_b the tape library with its window
  dc_hull_top_trim_1           raised-floor edge with a glowing channel
  dc_hull_edge_cap(_l)         glass pilaster with a light seam
  dc_platform_grate_2/3/4      glass-and-aluminium catwalks with an edge light
  dc_lamp_post                 status pylon with a light bar (Emissive_Lamp)
  dc_bg_wall_panel_8x8         wall of server faces
  dc_bg_a/_b/_c                far pieces: data spire, storage ring on pylons, cable bridge
  dc_prop_a.._d                monolith row, cooling column, status console, tape picker
  dc_deco_a.._c                junction box, coolant canisters, terminal
  dc_hang_a/_b                 fibre bundle, suspended light bar
  dc_fg_a                      foreground monolith edge

Light: `Emissive_Line` strips take the robot's color as it passes (the engine drives them);
`Neon_Magenta/Cyan/Violet` are fixed accents, used sparingly; `Light_Panel` is the white of
screens and indicator lights. Nothing stands proud of a tile's nominal box.

DC_FAST=1 in the environment skips the daylight previews while iterating.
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

GLASS, ALU, CARBON, BARE, BRASS = "Glass_Black", "Steel_Brushed", "Carbon", "Metal_Bare", "Metal_Brass"
RUBBER, HULL, GDARK, CHROME, WHITE = "Rubber_Black", "Hull_Dark", "Glass_Dark", "Chrome", "Paint_White"
MAG, CYAN, VIO, PANEL, LINE, LAMP = "Neon_Magenta", "Neon_Cyan", "Neon_Violet", "Light_Panel", "Emissive_Line", "Emissive_Lamp"
XZ = Matrix(((1, 0, 0, 0), (0, 0, -1, 0), (0, 1, 0, 0), (0, 0, 0, 1)))   # local (x, y, z) -> world (x, -z, y)
X, Y, Z = V((1, 0, 0)), V((0, 1, 0)), V((0, 0, 1))

Y0, Y1 = -3.0, 1.0
FRM = 0.035        # aluminium frame at a tile's perimeter (two tiles make a 7 cm mullion)
GD = 0.014         # glass sits this far behind the frame
DOTS = ((PANEL, 0.40), (CYAN, 0.34), (MAG, 0.14), (VIO, 0.12))
CALM = ((PANEL, 0.62), (CYAN, 0.38))

REG = {}


def asset(name, cat, origin, notes, shot=None, **extra):
    def deco(fn):
        REG[name] = dict(fn=fn, cat=cat, origin=origin, notes=notes, shot=shot or {}, extra=extra)
        return fn
    return deco


def rng_for(name):
    return random.Random(sum(ord(c) * (i + 3) for i, c in enumerate(name)))


def pick(rng, pal=DOTS):
    x, acc = rng.random(), 0.0
    for m, w in pal:
        acc += w
        if x < acc:
            return m
    return pal[0][0]


# ----------------------------------------------------------------------------------------------
# Small solids
# ----------------------------------------------------------------------------------------------
def qb(b, mn, mx, mat, m=None):
    """Plain sharp box (12 triangles), outward normals whatever the handedness of m."""
    faces = b.box(mn, mx, mat, m=m, uv="box")
    if m is not None and m.to_3x3().determinant() < 0:
        bmesh.ops.reverse_faces(b.bm, faces=faces)
        for f in faces:
            f.normal_update()
    return faces


def fq(F, u0, u1, v0, v1, d0, d1, mat):
    """Plain box on a face."""
    return qb(F.b, (u0, v0, d0), (u1, v1, d1), mat, m=F.m)


def face_of(b, key, mn, mx):
    """Face helper for one side of a free-standing box (no relief)."""
    return Face(b, key, V(mn), V(mx))


def dot(F, u, v, d, w, h, mat, t=0.004):
    """Indicator light: a five-sided cap standing t proud of the surface at height d."""
    b = F.b
    q = [(u - w / 2, v - h / 2), (u + w / 2, v - h / 2), (u + w / 2, v + h / 2), (u - w / 2, v + h / 2)]
    top = b.verts([F.P(a, c, d + t) for a, c in q])
    bot = b.verts([F.P(a, c, d - 0.002) for a, c in q])
    faces = [b.face(top, mat)]
    for i in range(4):
        j = (i + 1) % 4
        faces.append(b.face([bot[i], bot[j], top[j], top[i]], mat))
    faces[0].normal_update()
    if faces[0].normal.dot(F.N) < 0:
        bmesh.ops.reverse_faces(b.bm, faces=faces)
    for f in faces:
        f.normal_update()
    b.sharpen(faces)
    b.uv_box(faces)
    return faces


def dots(F, u0, u1, v0, v1, d, cols, rows, rng, on=0.5, fill=(0.5, 0.4), pal=DOTS, t=0.004):
    """A grid of indicator lights, a random share of them lit (the dark ones are simply absent)."""
    du, dv = (u1 - u0) / cols, (v1 - v0) / rows
    for i in range(cols):
        for j in range(rows):
            if rng.random() > on:
                continue
            dot(F, u0 + (i + 0.5) * du, v0 + (j + 0.5) * dv, d, du * fill[0], dv * fill[1], pick(rng, pal), t)


def pane(F, u0, u1, v0, v1, depth=GD, mat=GLASS):
    F.recess(u0, u1, v0, v1, depth, mat, 0.010)


def line(F, u0, u1, v0, v1, mat=LINE, depth=GD):
    """Light strip flush in a pane (give the pane's depth)."""
    F.recess(u0, u1, v0, v1, depth, mat, 0.004)


def hair(F, u0, u1, v0, v1):
    """Aluminium hairline standing between two panes."""
    F.recess(u0, u1, v0, v1, 0.0, ALU)


def blades(F, u0, u1, v0, v1, floor_d, n, rng, top_d=-0.016):
    """A rack of server blades standing in a bay: glass fronts, a latch, two lights each."""
    p = (u1 - u0) / n
    for k in range(n):
        a, c = u0 + k * p + 0.005, u0 + (k + 1) * p - 0.005
        if rng.random() < 0.07:        # an empty slot
            continue
        F.box(a, c, v0, v1, floor_d - 0.004, top_d, GLASS, 0.004)
        fq(F, a + 0.008, c - 0.008, v0 + 0.02, v0 + 0.065, top_d - 0.002, top_d + 0.008, ALU)
        for j in range(2):
            if rng.random() < 0.8:
                dot(F, (a + c) / 2, v1 - 0.035 - 0.04 * j, top_d, (c - a) * 0.45, 0.016, pick(rng))


def drawers(F, u0, u1, v0, v1, d, cols, rows, rng, t=0.006):
    """Drive bays: glass drawer fronts with a pull bar and one light."""
    du, dv = (u1 - u0) / cols, (v1 - v0) / rows
    for i in range(cols):
        for j in range(rows):
            a, c = u0 + i * du + 0.007, u0 + (i + 1) * du - 0.007
            e, g = v0 + j * dv + 0.007, v0 + (j + 1) * dv - 0.007
            F.box(a, c, e, g, d - 0.004, d + t, GLASS, 0.004)
            vm = (e + g) / 2
            fq(F, a + 0.02, a + (c - a) * 0.6, vm - 0.009, vm + 0.009, d + t - 0.002, d + t + 0.006, ALU)
            if rng.random() < 0.85:
                dot(F, c - 0.04, vm, d + t, 0.026, 0.014, pick(rng))


def fins(F, u0, u1, v0, v1, floor_d, top_d, n, mat=ALU, w=0.014, vertical=True):
    """Cooling fins standing on a recess floor."""
    for k in range(n):
        if vertical:
            c = lerp(u0, u1, (k + 0.5) / n)
            F.box(c - w / 2, c + w / 2, v0, v1, floor_d - 0.004, top_d, mat, 0.003)
        else:
            c = lerp(v0, v1, (k + 0.5) / n)
            F.box(u0, u1, c - w / 2, c + w / 2, floor_d - 0.004, top_d, mat, 0.003)


def screen(F, u0, u1, v0, v1, d, rng, t=0.006, bar=0.018, pal=((PANEL, 0.74), (CYAN, 0.16), (MAG, 0.10))):
    """Status panel: a dark plate with rows of read-out bars."""
    F.box(u0, u1, v0, v1, d - 0.004, d + t, GDARK, 0.004)
    z = d + t
    m = bar * 1.6
    rows = max(3, int((v1 - v0 - 2 * m) / (bar * 2.4)))
    for j in range(rows):
        vv = lerp(v0 + m, v1 - m, (j + 0.5) / rows)
        L = (u1 - u0 - 2 * m) * rng.uniform(0.2, 1.0)
        fq(F, u0 + m, u0 + m + L, vv - bar / 2, vv + bar / 2, z - 0.002, z + 0.004, pick(rng, pal))


def status_ring(F, cu, cv, d0, R, rng, h=0.045, seg=72):
    """The mainframe's eye: aluminium bezels around a light ring, a dashed outer ring with a few
    neon dashes, a glass lens with a lit pupil."""
    b = F.b
    o = F.P(cu, cv, d0 - 0.004)
    hard.ring(b, o, F.N, R + 0.02, R + 0.08, h + 0.004, ALU, seg=seg, ch=0.008, ref=F.U)
    hard.ring(b, o, F.N, R - 0.045, R + 0.02, h * 0.45, LINE, seg=seg, ref=F.U)
    hard.ring(b, o, F.N, R - 0.08, R - 0.045, h * 0.8, ALU, seg=seg, ch=0.006, ref=F.U)
    n = 16
    hot = set(rng.sample(range(n), 3))
    for k in range(n):
        a0 = 2 * math.pi * (k + 0.16) / n
        a1 = 2 * math.pi * (k + 0.84) / n
        mat = MAG if k in hot else ALU
        hard.arc_solid(b, [(R + 0.115, 0.0), (R + 0.15, 0.0), (R + 0.15, 0.016), (R + 0.115, 0.016)], o, F.N, a0, a1,
                       mat, seg=4, ref=F.U)
    r = R * 0.44
    F.lathe([(r, -0.004), (r, 0.012), (r * 0.78, 0.026), (r * 0.42, 0.036), (0, 0.039)], cu, cv, d0, GLASS, 40)
    hard.ring(b, o, F.N, r, r + 0.035, 0.034, ALU, seg=48, ch=0.006, ref=F.U)
    hard.ring(b, o, F.N, R * 0.62, R * 0.62 + 0.012, 0.012, PANEL, seg=48, ref=F.U)
    F.lathe([(0.04, 0.03), (0.04, 0.042), (0, 0.043)], cu, cv, d0, CYAN, 16)


# ----------------------------------------------------------------------------------------------
# 1. Ground tiles
# ----------------------------------------------------------------------------------------------
def dc_block(b, W, H):
    """Server block with the shared top (raised-floor tiles, a glowing channel behind the
    aluminium nosing), underside and sides."""
    blk = Block(b, (0, Y0, 0), (W, Y1, H), mat=CARBON, ch=0.012, bevel=0.012)
    blk.wall_mat = ALU
    blk.face_mat["+y"] = ALU
    for other in ("+z", "-z", "+x", "-x"):
        blk.edge_mat[("+y", other)] = ALU
    top, bot = blk["+z"], blk["-z"]
    for k in range(1, 2 * int(round(W))):
        top.recess(0.5 * k - 0.006, 0.5 * k + 0.006, Y0, Y1, 0.006, RUBBER, 0.004)
    for k in range(1, 8):
        y = Y0 + 0.5 * k
        top.recess(0, W, y - 0.006, y + 0.006, 0.006, RUBBER, 0.004)
    top.recess(0, W, 0.78, 0.83, 0.0, LINE)        # glowing channel, continuous across tiles
    top.recess(0, W, 0.90, 1.0, 0.0, ALU)          # nosing
    for i in range(int(round(W))):
        for (y0, y1) in ((-2.90, -1.06), (-0.94, 0.90)):
            bot.recess(i + 0.06, i + 0.94, y0, y1, 0.04, None, 0.012)
    for key in ("+x", "-x"):
        side = blk[key]
        for j in range(int(round(H))):
            for (y0, y1) in ((-2.90, -1.06), (-0.94, 0.90)):
                side.recess(y0, y1, j + 0.06, j + 0.94, GD, GLASS, 0.010)
    return blk


def front_1x1(blk, rng):
    """Quiet filler: one pane, a hairline, a few lights, a vent."""
    F = blk["+y"]
    pane(F, FRM, 1 - FRM, FRM, 1 - FRM)
    hair(F, FRM, 1 - FRM, 0.696, 0.704)
    dots(F, 0.09, 0.27, 0.085, 0.115, -GD, 4, 1, rng, on=0.8, fill=(0.55, 0.55), pal=CALM)
    for k in range(5):
        v = 0.085 + 0.024 * k
        F.recess(0.62, 0.90, v, v + 0.008, GD + 0.012, RUBBER, 0.003)


def front_2x1(blk, rng):
    F = blk["+y"]
    F.recess(FRM, 1.30, FRM, 1 - FRM, 0.085, CARBON, 0.012)
    blades(F, 0.055, 1.28, 0.065, 0.935, -0.085, 16, rng)
    pane(F, 1.36, 2 - FRM, FRM, 1 - FRM)
    line(F, 1.44, 1.89, 0.800, 0.820)
    drawers(F, 1.43, 1.90, 0.10, 0.70, -GD, 2, 4, rng)


def front_2x2_a(blk, rng):
    """Cabinet pair: two glass doors, a neon seam between them."""
    F = blk["+y"]
    for (a, c, s) in ((FRM, 0.985, 1), (1.015, 2 - FRM, -1)):
        pane(F, a, c, FRM, 2 - FRM)
        F.recess(a + 0.06, c - 0.06, 0.10, 0.30, 0.05, RUBBER, 0.01)
        F.louvres(a + 0.07, c - 0.07, 0.11, 0.29, -0.05, 5, ALU, slat=0.035, t=0.008, top_d=-GD - 0.004)
        hu = c - 0.07 if s > 0 else a + 0.07
        F.box(hu - 0.012, hu + 0.012, 0.75, 1.25, -GD - 0.004, -0.002, ALU, 0.005)
        du = a + 0.07 if s > 0 else c - 0.19
        dots(F, du, du + 0.12, 0.45, 1.70, -GD, 3, 32, rng, on=0.55, fill=(0.55, 0.42))
        line(F, a + 0.25, c - 0.25, 1.845, 1.865)
    F.recess(0.994, 1.006, 0.08, 1.92, 0.008, CYAN, 0.004)


def front_2x2_b(blk, rng):
    """Drive bays under a cooling grille."""
    F = blk["+y"]
    F.recess(FRM, 2 - FRM, 1.32, 2 - FRM, 0.11, RUBBER, 0.012)
    F.louvres(FRM + 0.01, 2 - FRM - 0.01, 1.34, 1.945, -0.11, 9, ALU, slat=0.06, t=0.010, top_d=-0.02)
    for u in (0.68, 1.32):
        F.box(u - 0.015, u + 0.015, 1.32, 2 - FRM, -0.114, -0.008, ALU, 0.006)
    F.recess(0.12, 1.88, 1.268, 1.284, 0.006, LINE, 0.004)
    F.recess(FRM, 2 - FRM, FRM, 1.23, 0.06, CARBON, 0.012)
    drawers(F, 0.06, 1.94, 0.06, 1.205, -0.06, 4, 6, rng, t=0.03)


def front_4x1(blk, rng):
    F = blk["+y"]
    F.recess(FRM, 1.26, FRM, 1 - FRM, 0.10, RUBBER, 0.012)
    fins(F, 0.06, 1.235, 0.05, 0.95, -0.10, -0.012, 28)
    F.recess(1.33, 2.86, FRM, 0.90, 0.085, CARBON, 0.012)
    blades(F, 1.35, 2.84, 0.065, 0.875, -0.085, 19, rng)
    F.recess(1.42, 2.77, 0.928, 0.944, 0.006, LINE, 0.004)
    pane(F, 2.93, 4 - FRM, FRM, 1 - FRM)
    screen(F, 3.06, 3.56, 0.40, 0.80, -GD, rng)
    dots(F, 3.64, 3.90, 0.42, 0.78, -GD, 4, 8, rng, on=0.5)
    line(F, 3.02, 3.90, 0.190, 0.202, VIO)


def front_4x2_a(blk, rng):
    """The mainframe face: the status ring in a sunken bay, blade bays left, status column right."""
    F = blk["+y"]
    pane(F, FRM, 0.985, FRM, 2 - FRM)
    for (v0, v1) in ((0.11, 0.93), (1.07, 1.89)):
        F.recess(0.09, 0.93, v0, v1, 0.085, CARBON, 0.012)
        blades(F, 0.105, 0.915, v0 + 0.03, v1 - 0.03, -0.085, 10, rng)
    pane(F, 1.015, 2.985, FRM, 2 - FRM)
    F.recess(1.22, 2.78, 0.22, 1.78, 0.06, GLASS, 0.02)
    status_ring(F, 2.0, 1.0, -0.06, 0.60, rng)
    for u in (1.12, 2.88):
        line(F, u - 0.008, u + 0.008, 0.25, 1.75)
    dots(F, 1.30, 2.70, 0.09, 0.15, -GD, 28, 2, rng, on=0.6)
    dots(F, 1.30, 2.70, 1.85, 1.91, -GD, 28, 2, rng, on=0.35, pal=CALM)
    pane(F, 3.03, 4 - FRM, FRM, 2 - FRM)
    screen(F, 3.12, 3.88, 1.28, 1.84, -GD, rng)
    drawers(F, 3.12, 3.88, 0.14, 0.86, -GD, 2, 5, rng)
    dots(F, 3.14, 3.86, 1.00, 1.12, -GD, 14, 3, rng, on=0.5)
    F.recess(2.999, 3.015, 0.08, 1.92, 0.008, MAG, 0.004)


def front_4x2_b(blk, rng):
    """The tape library: a lit window on shelves of cartridges and the picker on its rails."""
    F = blk["+y"]
    pane(F, FRM, 4 - FRM, FRM, 2 - FRM)
    D = 0.42
    F.recess(0.42, 3.58, 0.46, 1.56, D, CARBON, 0.03)
    fq(F, 0.50, 3.50, 1.512, 1.534, -D + 0.02, -0.085, PANEL)               # light at the window head
    F.box(0.455, 3.545, 1.495, 1.548, -0.080, -0.034, ALU, 0.006)           # valance hiding it
    for v in (0.50, 0.84, 1.18):
        F.box(0.455, 3.545, v - 0.014, v, -D - 0.004, -D + 0.24, ALU, 0.004)
        u = 0.50
        while u < 3.45:
            if rng.random() < 0.88 and not (2.20 < u + 0.026 < 2.50 and v > 0.8 and v < 0.9):
                mat = pick(rng, ((WHITE, 0.30), (GDARK, 0.42), (ALU, 0.16), (CARBON, 0.12)))
                fq(F, u, u + 0.05, v, v + rng.choice((0.26, 0.26, 0.25)), -D + 0.02, -D + 0.20 + 0.02 * rng.random(), mat)
            u += 0.0615
    for v in (0.478, 1.482):
        F.tube([(0.455, v, -D + 0.30), (3.545, v, -D + 0.30)], 0.011, CHROME, sides=8)
    F.box(2.31, 2.39, 0.47, 1.49, -D + 0.265, -D + 0.335, ALU, 0.006)       # picker mast
    F.box(2.23, 2.47, 0.90, 1.08, -D + 0.25, -D + 0.37, CARBON, 0.008)      # picker head
    dot(F, 2.35, 1.03, -D + 0.37, 0.16, 0.022, CYAN)
    dot(F, 2.35, 0.95, -D + 0.37, 0.05, 0.05, PANEL)
    line(F, 0.42, 3.58, 0.340, 0.358)
    dots(F, 0.50, 3.50, 1.70, 1.78, -GD, 44, 2, rng, on=0.5)
    for u in (0.30, 3.70):
        hair(F, u - 0.004, u + 0.004, FRM, 2 - FRM)
    line(F, 0.158, 0.172, 0.50, 1.50, VIO)
    dots(F, 3.78, 3.90, 0.50, 1.50, -GD, 2, 22, rng, on=0.5, pal=CALM)


FRONTS = {
    "dc_hull_block_1x1": (1, 1, front_1x1, "Quiet filler: one black glass pane with an aluminium hairline, four "
                                           "small lights and a vent."),
    "dc_hull_block_2x1": (2, 1, front_2x1, "Blade rack (16 slots in an 8.5 cm bay) beside a pane with drive bays and "
                                           "an Emissive_Line strip."),
    "dc_hull_block_2x2_a": (2, 2, front_2x2_a, "Cabinet pair: two glass doors with handles, indicator matrices and foot "
                                               "vents, a Neon_Cyan seam in the meeting stile, Emissive_Line strips "
                                               "at the head."),
    "dc_hull_block_2x2_b": (2, 2, front_2x2_b, "24 drive bays under an aluminium cooling grille, an Emissive_Line "
                                               "strip in the rail between."),
    "dc_hull_block_4x1": (4, 1, front_4x1, "Cooling fins, a 19-slot blade rack under an Emissive_Line strip, a pane "
                                           "with a status panel and a Neon_Violet hairline."),
    "dc_hull_block_4x2_a": (4, 2, front_4x2_a, "Set piece, the mainframe face: a 1.2 m status ring (Emissive_Line "
                                               "ring, three Neon_Magenta dashes, a lit pupil) in a sunken bay, two "
                                               "blade bays left, status panel and drives right, a Neon_Magenta seam."),
    "dc_hull_block_4x2_b": (4, 2, front_4x2_b, "Set piece, the tape library: a 3.2 x 1.1 m window 0.42 m deep on "
                                               "three shelves of cartridges, lit from its head by a hidden "
                                               "Light_Panel bar, the picker on chrome rails; Emissive_Line sill, a "
                                               "Neon_Violet seam."),
}


def build_block(name):
    W, H, fn, _ = FRONTS[name]
    b = core.Builder(name)
    blk = dc_block(b, W, H)
    fn(blk, rng_for(name))
    blk.build()
    return core.finalize(b, sharp_angle=50.0)


for _name, (_W, _H, _fn, _note) in FRONTS.items():
    asset(_name, "tile", "lower-left corner on the gameplay plane: x = 0 (left), y = 0, z = 0 (bottom)",
          _note + " Spans y -3..+1 exactly; nothing stands proud of the nominal box. Top: 0.5 m raised-floor "
                  "tiles, an Emissive_Line channel at y 0.78..0.83 and an aluminium nosing.",
          shot=dict(lit_az=80, lit_el=7, day_az=58, day_el=24, lens=60, light_pos=(0.2, 0.18, 0.75), light_power=0.4),
          tile_size_m=[_W, 4, _H], grid_cells=[_W, _H], counterpart=_name[3:])(lambda n=_name: build_block(n))


@asset("dc_hull_top_trim_1", "tile", "x = 0 (left end), y = 0 (gameplay plane), z = 0 (sits on the block top)",
       "Raised-floor edge, 1 m wide, covers y -1..+1, deck 0.10 m above the block top: floor tiles, an "
       "Emissive_Line channel in the deck (y 0.78..0.84) and one along the aluminium fascia, one small marker "
       "light post per metre (at the x = 0 end, top at z = 0.26). Tiles in X.",
       shot=dict(lit_az=70, lit_el=22, day_az=58, day_el=28, lens=60, light_pos=(0.3, 0.3, 3.0), light_power=0.4),
       tile_size_m=[1, 2, 0.1], deck_height_m=0.10, counterpart="hull_top_trim_1")
def build_trim():
    b = core.Builder("dc_hull_top_trim_1")
    blk = Block(b, (0, -1, 0), (1, 1, 0.10), mat=CARBON, ch=0.008, bevel=0.006)
    blk.wall_mat = ALU
    blk.face_mat["+y"] = ALU
    blk.edge_mat[("+y", "+z")] = ALU
    top = blk["+z"]
    top.recess(0.494, 0.506, -1, 1, 0.005, RUBBER, 0.004)
    for y in (-0.5, 0.0, 0.5):
        top.recess(0, 1, y - 0.006, y + 0.006, 0.005, RUBBER, 0.004)
    top.recess(0, 1, 0.78, 0.84, 0.0, LINE)
    top.recess(0, 1, 0.90, 1.0, 0.0, ALU)
    F = blk["+y"]
    F.recess(0, 1, 0.0, 0.03, 0.0, CARBON)
    F.recess(0, 1, 0.03, 0.056, 0.0, LINE)
    blk.build()
    hard.cbox(b, (0.045, 0.93, 0.096), (0.075, 0.96, 0.24), ALU, 0.004)
    qb(b, (0.049, 0.934, 0.236), (0.071, 0.956, 0.26), PANEL)
    return core.finalize(b, sharp_angle=50.0)


def build_cap(name, sgn):
    """Glass pilaster for an exposed block side: contact plane x = 0, body toward +x (sgn = 1) or
    -x (sgn = -1); z 0..1, y -3..+1."""
    b = core.Builder(name)
    T = 0.16
    blk = Block(b, (0, Y0, 0), (T, Y1, 1), mat=CARBON, ch=0.012, bevel=0.010)
    blk.wall_mat = ALU
    blk.face_mat["+y"] = ALU
    blk.edge_mat[("+y", "+x")] = ALU
    F = blk["+y"]
    F.recess(0.03, T - 0.03, 0.05, 0.95, GD, GLASS, 0.010)
    F.recess(0.072, 0.088, 0.09, 0.91, GD, LINE, 0.004)
    S = blk["+x"]
    for (y0, y1) in ((-2.90, -1.06), (-0.94, 0.88)):
        S.recess(y0, y1, 0.06, 0.94, GD, GLASS, 0.010)
    S.recess(0.925, 0.945, 0.08, 0.92, 0.006, LINE, 0.004)
    blk.build()
    if sgn < 0:
        for v in b.bm.verts:
            v.co.x = -v.co.x
        bmesh.ops.reverse_faces(b.bm, faces=b.bm.faces[:])
    return core.finalize(b, sharp_angle=50.0)


for _name, _sgn in (("dc_hull_edge_cap", 1), ("dc_hull_edge_cap_l", -1)):
    asset(_name, "tile", "contact plane x = 0 against the block side, y = 0, z = 0 (bottom)",
          "Glass pilaster for an exposed %s block side: 0.16 m thick, 1 m tall, y -3..+1, stack in Z. An "
          "Emissive_Line seam up the front and one up the outer face." % ("+X (right)" if _sgn > 0 else "-X (left)"),
          shot=dict(lit_az=40, lit_el=10, day_az=35, day_el=20, lens=60, light_pos=(2.5, 0.25, 0.7), light_power=0.4),
          tile_size_m=[0.16, 4, 1], counterpart=_name[3:])(lambda n=_name, s=_sgn: build_cap(n, s))


# ----------------------------------------------------------------------------------------------
def place(obj, x, z, y=0.0, rot_z=0.0):
    o = bpy.data.objects.new(obj.name + "_i", obj.data)
    o.location = core.scene_pos((x, y, z))
    o.rotation_euler = (0, 0, -rot_z)
    bpy.context.scene.collection.objects.link(o)
    return o


def assembly(built, args):
    """One assembled scene, lit dark with the emissives on, robot_body for scale: side view like
    the game (dc_assembly.jpg) and a closer three-quarter view (dc_assembly_close.jpg)."""
    if args.no_preview:
        return
    g = built.get

    def put(name, x, z, y=0.0, rot_z=0.0, into=None):
        if g(name) is None:
            return None
        o = place(g(name), x, z, y, rot_z)
        (objs if into is None else into).append(o)
        return o

    objs, ground = [], []
    # ground: two storeys of server blocks, a step up on the right
    for name, x, z in (("dc_hull_block_4x2_a", 0, -2), ("dc_hull_block_2x2_a", 4, -2), ("dc_hull_block_4x2_b", 6, -2),
                       ("dc_hull_block_2x2_b", 10, -2), ("dc_hull_block_4x1", 12, -1), ("dc_hull_block_2x1", 12, -2),
                       ("dc_hull_block_1x1", 14, -2), ("dc_hull_block_1x1", 15, -2), ("dc_hull_block_2x2_a", 16, -2),
                       ("dc_hull_block_4x2_a", 18, -2), ("dc_hull_block_2x1", 16, 0), ("dc_hull_block_4x1", 18, 0),
                       ("dc_hull_block_1x1", 22, 0), ("dc_hull_block_1x1", 23, 0), ("dc_hull_block_2x2_b", 22, -2)):
        put(name, x, z, into=ground)
    for x in range(0, 16):
        put("dc_hull_top_trim_1", x, 0, into=ground)
    for x in range(17, 24):
        put("dc_hull_top_trim_1", x, 1, into=ground)
    put("dc_hull_edge_cap_l", 16, 0, into=ground)
    put("dc_hull_edge_cap_l", 0, -1, into=ground)
    put("dc_hull_edge_cap_l", 0, -2, into=ground)
    put("dc_hull_edge_cap", 24, 0, into=ground)
    put("dc_hull_edge_cap", 24, -1, into=ground)
    put("dc_hull_edge_cap", 24, -2, into=ground)
    objs += ground
    put("dc_platform_grate_4", 3.0, 3.4)
    put("dc_platform_grate_2", 9.5, 4.6)
    put("dc_platform_grate_3", 19.0, 4.4)
    put("dc_lamp_post", 1.2, 0.1, 0.55)
    put("dc_lamp_post", 14.6, 0.1, 0.55)
    put("dc_deco_a", 5.2, 3.4, -0.5)
    put("dc_deco_b", 11.6, 0.1, 0.45)
    put("dc_deco_c", 20.6, 4.4, -0.45)
    put("dc_deco_c", 3.2, 0.1, 0.5)
    put("dc_deco_b", 21.4, 1.1, 0.5)
    for x, z in ((0, -2), (8, -2), (0, 6), (8, 6)):
        put("dc_bg_wall_panel_8x8", x, z, -3.0)
    put("dc_prop_a", 6.3, 0.0, -1.9)
    put("dc_prop_b", 12.8, 0.0, -2.1)
    put("dc_prop_c", 2.2, 0.0, -1.7)
    put("dc_prop_d", 19.6, 1.0, -1.9)
    put("dc_bg_a", 27.0, -6.0, -34.0)
    put("dc_bg_c", 46.0, -6.0, -44.0)
    put("dc_bg_b", 6.0, -6.0, -52.0)
    put("dc_hang_a", 8.2, 9.6, -0.9)
    put("dc_hang_b", 15.2, 9.2, -0.6)
    put("dc_hang_a", 22.2, 9.9, -1.4, 1.3)
    put("dc_fg_a", 25.6, -3.0, 2.6)
    # the robot, for scale
    robot = None
    path = os.path.join(args.out, "robot_body.glb")
    if os.path.exists(path):
        before = set(bpy.data.objects)
        bpy.ops.import_scene.gltf(filepath=path)
        new = [o for o in bpy.data.objects if o not in before and o.type == "MESH"]
        if new:
            robot = new[0]
            robot.parent = None
            robot.location = core.scene_pos((7.6, 0.0, 1.25))
            robot.rotation_euler = (0, 0, math.radians(28))
            objs.append(robot)
    sc = preview._scene(args)
    keep = {o.name for o in objs}
    for o in sc.objects:
        o.hide_render = o.name not in keep
    for name, frame, az, el, lens, expo in (("dc_assembly", ground, 90.0, 4.0, 44.0, 0.0),
                                            ("dc_assembly_close", ground[:4], 66.0, 5.0, 38.0, 0.0)):
        preview._clear_helpers()
        preview._world(False)
        sc.view_settings.exposure = expo
        rp = core.scene_pos((7.6, 0.25, 1.3))
        preview._light("PvKey", "POINT", rp, (0.55, 0.92, 1.0), 2200.0, size=0.12)
        sun = preview._light("PvSun", "SUN", (0, 0, 20), (0.55, 0.65, 1.0), 0.7)
        d = Vector((0.35, -0.8, 0.55)).normalized()
        sun.rotation_euler = (-d).to_track_quat("-Z", "Y").to_euler()
        preview._plane("PvBack", [(-400, 90, -200), (-400, 90, 300), (400, 90, 300), (400, 90, -200)], (0.03, 0.04, 0.07),
                       emit=0.03)
        preview._camera(frame, az, el, lens, 0.98 if name == "dc_assembly" else 1.5)
        if name == "dc_assembly":
            bpy.data.objects["PvCam"].location.z += 3.2
        preview._render(os.path.join(args.out, "previews", name + ".jpg"))
    preview._clear_helpers()
    for o in sc.objects:
        o.hide_render = False


def main():
    args = core.parse_args()
    core.reset_scene()
    fast = bool(os.environ.get("DC_FAST"))
    need_all = (not args.only) or ("dc_assembly" in args.only)
    built = {}
    for name, r in REG.items():
        if not (need_all or name in args.only):
            continue
        res = r["fn"]()
        obj, extra = res if isinstance(res, tuple) else (res, {})
        built[name] = obj
        if core.wanted(args, name):
            kw = dict(r["extra"])
            kw.update(extra)
            core.ship(obj, args, r["cat"], r["origin"], r["notes"], **kw)
            sh = dict(color="cyan", lit_az=78, lit_el=7, day_az=58, day_el=20, lens=60, light_pos=(0.2, 0.3, 0.75),
                      light_power=0.4)
            sh.update(r["shot"])
            preview.shots(obj, args, name, day=not fast, **sh)
    if need_all:
        assembly(built, args)


if __name__ == "__main__":
    main()
