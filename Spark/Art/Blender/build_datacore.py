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
    for (a, c, s) in ((FRM, 0.972, 1), (1.028, 2 - FRM, -1)):
        pane(F, a, c, FRM, 2 - FRM)
        F.recess(a + 0.06, c - 0.06, 0.10, 0.30, 0.05, RUBBER, 0.01)
        F.louvres(a + 0.07, c - 0.07, 0.11, 0.29, -0.05, 5, ALU, slat=0.035, t=0.008, top_d=-GD - 0.004)
        hu = c - 0.07 if s > 0 else a + 0.07
        F.box(hu - 0.012, hu + 0.012, 0.75, 1.25, -GD - 0.004, -0.002, ALU, 0.005)
        du = a + 0.07 if s > 0 else c - 0.19
        dots(F, du, du + 0.12, 0.45, 1.70, -GD, 3, 32, rng, on=0.55, fill=(0.55, 0.42))
        line(F, a + 0.25, c - 0.25, 1.845, 1.865)
    F.recess(0.988, 1.012, 0.08, 1.92, 0.008, CYAN, 0.004)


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
# 2. Walkways
# ----------------------------------------------------------------------------------------------
def dc_lug(b, x, y):
    """Hanger lug with a 48 mm eye, same place as on platform_grate_* (chain_4 hangs from it)."""
    out = hard.round_poly([(-0.06, -0.02), (0.06, -0.02), (0.06, 0.08), (0.03, 0.15), (-0.03, 0.15), (-0.06, 0.08)],
                          [0.004, 0.004, 0.02, 0.03, 0.03, 0.02], seg=4)
    m = Matrix.Translation((x, y + 0.010, 0)) @ XZ
    hard.plate(b, out, 0.020, ALU, m=m, holes=[hard.circle(0.024, 16, 0, 0.095)], ch=0.004)


def build_dc_grate(W):
    name = "dc_platform_grate_%d" % W
    b = core.Builder(name)
    # aluminium edge beams, each with a light strip over a dark reveal
    for (ya, yb, key) in ((0.93, 1.0, "+y"), (-1.0, -0.93, "-y")):
        blk = Block(b, (0, ya, -0.16), (W, yb, 0.0), mat=ALU, ch=0.008, bevel=0.006)
        F = blk[key]
        F.recess(0.05, W - 0.05, -0.098, -0.066, 0.006, LINE, 0.004)
        F.recess(0.05, W - 0.05, -0.142, -0.118, 0.005, CARBON, 0.004)
        blk.build()
    # glass deck lights between aluminium bearers; everything tops out at z = 0
    n = int(round(W / 0.5))
    edges = []
    for i in range(n + 1):
        x0, x1 = max(0.0, i * 0.5 - 0.022), min(W, i * 0.5 + 0.022)
        hard.cbox(b, (x0, -0.93, -0.13), (x1, 0.93, 0.0), ALU, 0.005)
        edges.append((x0, x1))
    for i in range(n):
        hard.cbox(b, (edges[i][1], -0.93, -0.03), (edges[i + 1][0], 0.93, 0.0), GLASS, 0.004)
    # spine and a combed fibre ribbon slung under the front beam
    hard.cbox(b, (0.04, -0.24, -0.27), (W - 0.04, 0.24, -0.125), CARBON, 0.012)
    for k, mat in enumerate((GLASS, GLASS, VIO, GLASS, GLASS)):
        z = -0.186 - 0.024 * k
        b.tube([(0.03, 0.956, z), (W - 0.03, 0.956, z)], 0.010, mat, sides=8)
    for i in range(n + 1):
        x = lerp(0.07, W - 0.07, i / n)
        qb(b, (x - 0.014, 0.938, -0.30), (x + 0.014, 0.974, -0.156), ALU)
    for x in (0.14, W - 0.14):
        for y in (0.95, -0.95):
            dc_lug(b, x, y)
    return core.finalize(b, sharp_angle=50.0)


for _W in (2, 3, 4):
    asset("dc_platform_grate_%d" % _W, "platform", "left end of the walk surface on the gameplay plane (top is z = 0)",
          "Glass-and-aluminium catwalk %d m wide, 2 m deep (y -1..+1), 0.3 m thick below z = 0: black glass deck "
          "lights between aluminium bearers, edge beams with an Emissive_Line strip front and back, a combed fibre "
          "ribbon (one Neon_Violet fibre) under the front beam. Hanger lugs with 48 mm eyes at the four corners rise "
          "to z = +0.15, same places as on platform_grate_%d." % (_W, _W),
          shot=dict(lit_az=72, lit_el=10, day_az=58, day_el=22, lens=60, light_pos=(0.3, 0.25, 2.4), light_power=0.4),
          tile_size_m=[_W, 2, 0.3], counterpart="platform_grate_%d" % _W,
          attach={"hanger_eyes": [[0.14, 0.95, 0.095], [_W - 0.14, 0.95, 0.095], [0.14, -0.95, 0.095],
                                  [_W - 0.14, -0.95, 0.095]]})(lambda w=_W: build_dc_grate(w))


# ----------------------------------------------------------------------------------------------
# 3. Lamp
# ----------------------------------------------------------------------------------------------
@asset("dc_lamp_post", "lamp", "bottom center",
       "Status pylon, 2.54 m: aluminium foot, a slim glass-faced shaft with indicator lights and an Emissive_Line "
       "seam on both faces, a fork holding a 0.57 m light bar (Emissive_Lamp) centred on the light point.",
       shot=dict(lit_az=70, lit_el=4, day_az=55, day_el=10, lens=70, light_pos=(-0.8, 0.4, 0.5), light_power=0.3),
       light=[0.0, 0.0, 2.24], counterpart="lamp_post")
def build_dc_lamp():
    b = core.Builder("dc_lamp_post")
    rng = rng_for("dc_lamp_post")
    hard.cbox(b, (-0.17, -0.13, 0), (0.17, 0.13, 0.03), ALU, 0.008)
    hard.cbox(b, (-0.11, -0.085, 0.026), (0.11, 0.085, 0.10), CARBON, 0.012)
    blk = Block(b, (-0.07, -0.05, 0.096), (0.07, 0.05, 1.90), mat=ALU, ch=0.008, bevel=0.006)
    for key in ("+y", "-y"):
        F = blk[key]
        F.recess(-0.045, 0.045, 0.16, 1.84, 0.008, GLASS, 0.006)
        line(F, -0.006, 0.006, 0.30, 1.05, LINE, 0.008)
        dots(F, -0.03, 0.03, 1.20, 1.70, -0.008, 2, 10, rng, on=0.6, fill=(0.5, 0.4))
    blk.build()
    hard.cbox(b, (-0.078, -0.056, 1.888), (0.078, 0.056, 1.925), ALU, 0.006)
    for (x0, x1) in ((-0.07, -0.048), (0.048, 0.07)):
        hard.cbox(b, (x0, -0.05, 1.90), (x1, 0.05, 2.52), ALU, 0.005)
    hard.cbox(b, (-0.078, -0.056, 2.512), (0.078, 0.056, 2.54), ALU, 0.006)
    hard.cbox(b, (-0.052, -0.034, 1.955), (0.052, 0.034, 2.525), LAMP, 0.006)
    return core.finalize(b, sharp_angle=50.0)


# ----------------------------------------------------------------------------------------------
# 4. Back wall
# ----------------------------------------------------------------------------------------------
@asset("dc_bg_wall_panel_8x8", "background",
       "lower-left corner of the front face: x 0..8, z 0..8, y -1.2..0; tiles in X and Z",
       "Wall of server faces: three storeys of eight 0.86 m cabinets 0.2 m behind aluminium bands, most with a sparse "
       "grid of indicator lights, some dark, three cooling grilles, three with an Emissive_Line seam, one double status "
       "panel. Neon: a Neon_Cyan run on the lower band, a Neon_Violet run on the upper, one Neon_Magenta mullion.",
       shot=dict(lit_az=78, lit_el=5, day_az=62, day_el=12, lens=50, light_pos=(0.3, 0.35, 0.7), light_power=0.3),
       tile_size_m=[8, 1.2, 8], counterpart="bg_wall_panel_8x8")
def build_dc_wall():
    b = core.Builder("dc_bg_wall_panel_8x8")
    rng = rng_for("dc_bg_wall_panel_8x8")
    blk = Block(b, (0, -1.2, 0), (8, 0, 8), mat=CARBON, ch=0.03, bevel=0.05)
    blk.wall_mat = ALU
    F = blk["+y"]
    storeys = ((0.10, 2.60), (2.75, 5.25), (5.40, 7.90))
    rows = ("RRGRDRSR", "DSRRPpRG", "RRDSRGRR")
    for (v0, v1), row in zip(storeys, rows):
        va, vb = v0 + 0.07, v1 - 0.07
        for c, kind in enumerate(row):
            u0, u1 = c + 0.07, c + 0.93
            if kind in "RDS":
                F.recess(u0, u1, va, vb, 0.20, GLASS, 0.05)
                on = {"R": 0.20, "D": 0.05, "S": 0.14}[kind]
                if kind == "S":
                    uc = (u0 + u1) / 2
                    fq(F, uc - 0.03, uc + 0.03, va + 0.22, vb - 0.22, -0.204, -0.188, LINE)
                    for (a, c2) in ((u0 + 0.09, uc - 0.10), (uc + 0.10, u1 - 0.09)):
                        dots(F, a, c2, va + 0.15, vb - 0.15, -0.20, 2, 22, rng, on=on, fill=(0.5, 0.36))
                else:
                    dots(F, u0 + 0.09, u1 - 0.09, va + 0.15, vb - 0.15, -0.20, 5, 22, rng, on=on, fill=(0.45, 0.36))
            elif kind == "G":
                F.recess(u0, u1, va, vb, 0.32, RUBBER, 0.05)
                F.louvres(u0 + 0.01, u1 - 0.01, va + 0.06, vb - 0.06, -0.32, 12, ALU, slat=0.16, t=0.02, top_d=-0.03)
            elif kind == "P":
                F.recess(u0, u1 + 1.0, va, vb, 0.12, GLASS, 0.05)
                screen(F, u0 + 0.16, u1 + 0.84, va + 0.75, vb - 0.22, -0.12, rng, t=0.03, bar=0.075)
                dots(F, u0 + 0.16, u1 + 0.84, va + 0.22, va + 0.55, -0.12, 16, 3, rng, on=0.3, fill=(0.5, 0.4))
    for (va, vb) in ((2.60, 2.75), (5.25, 5.40)):
        F.box(0.0, 8.0, va + 0.02, vb - 0.02, -0.004, 0.020, ALU, 0.01)
    for u in (2.0, 4.0, 6.0):
        F.box(u - 0.035, u + 0.035, 0.0, 8.0, -0.010, 0.012, ALU, 0.008)
    fq(F, 1.1, 4.9, 2.66, 2.69, 0.016, 0.026, CYAN)
    fq(F, 5.2, 7.7, 5.31, 5.34, 0.016, 0.026, VIO)
    fq(F, 2.985, 3.015, 2.85, 5.15, -0.004, 0.012, MAG)
    blk.build()
    return core.finalize(b, sharp_angle=50.0)


# ----------------------------------------------------------------------------------------------
# 5. Far set pieces (seen 30-50 m behind the gameplay plane; detail sized for that)
# ----------------------------------------------------------------------------------------------
SQ = [(1, 1), (-1, 1), (-1, -1), (1, -1)]


def bar(b, p0, p1, w, mat=ALU, h=None, up=None):
    """Square (or w x h) bar between two points."""
    h = h or w
    p0, p1 = V(p0), V(p1)
    d = (p1 - p0).normalized()
    if up is None:
        up = Z if abs(d.z) < 0.9 else X
    b.tube([p0, p1], 1.0, mat, sides=4, profile=SQ, up=up, scale_xy=[(h / 2, w / 2)] * 2, smooth=False)


def ring_tube(b, c, r, tube_r, mat, n=48, sides=6):
    pts = [V((c[0] + r * math.cos(2 * math.pi * k / n), c[1] + r * math.sin(2 * math.pi * k / n), c[2])) for k in range(n)]
    b.tube(pts + [pts[0]], tube_r, mat, sides=sides, caps=False)


def glass_storey(b, rng, mn, mx, bays, lights=0.35, sides=True, depth=0.12, rows=None):
    """One storey of a far tower: glass bays between aluminium reveals, lights on the camera face."""
    mn, mx = V(mn), V(mx)
    blk = Block(b, mn, mx, mat=CARBON, ch=0.06, bevel=0.08)
    blk.wall_mat = ALU
    h = mx.z - mn.z
    for key in (("+y", "+x", "-x") if sides else ("+y",)):
        F = blk[key]
        a0, a1 = (mn.x, mx.x) if key == "+y" else (mn.y, mx.y)
        k = bays if key == "+y" else max(1, int(round(bays * (a1 - a0) / (mx.x - mn.x))))
        bw = (a1 - a0 - 0.3) / k
        for j in range(k):
            u0 = a0 + 0.15 + j * bw + 0.07
            u1 = u0 + bw - 0.14
            F.recess(u0, u1, mn.z + 0.25, mx.z - 0.25, depth, GLASS, 0.05)
            if key == "+y" and lights > 0:
                dots(F, u0 + 0.12, u1 - 0.12, mn.z + 0.45, mx.z - 0.45, -depth, 4, rows or max(3, int((h - 0.9) / 0.24)),
                     rng, on=lights, fill=(0.5, 0.42), t=0.01)
    blk.build()


@asset("dc_bg_a", "background", "ground center (bottom center of the plinth)",
       "Data spire, 37 m: nine tapering glass storeys on a plinth, a lit band under each (Emissive_Line and "
       "Neon_Cyan alternating, two Neon_Magenta, one Neon_Violet), four aluminium corner fins running into a mast with a Neon_Cyan halo and "
       "a Neon_Magenta beacon. Indicator lights on the camera face.",
       shot=dict(lit_az=78, lit_el=4, day_az=66, day_el=8, lens=50, light_pos=(0.35, 0.5, 0.45), light_power=0.3),
       role="far set piece, counterpart in role of bg_tower")
def build_spire():
    b = core.Builder("dc_bg_a")
    rng = rng_for("dc_bg_a")
    blk = Block(b, (-6.2, -6.2, 0), (6.2, 6.2, 2.2), mat=CARBON, ch=0.08, bevel=0.1)
    blk.wall_mat = ALU
    for key in ("+y", "+x", "-x"):
        blk[key].recess(-5.6, 5.6, 1.25, 1.55, 0.10, LINE, 0.05)
        blk[key].recess(-5.6, 5.6, 0.35, 0.95, 0.10, GLASS, 0.05)
    blk.build()
    n = 9
    z = 2.2
    hw0, hw1 = 4.6, 1.5
    zb = z
    for i in range(n):
        t = i / (n - 1)
        hw = lerp(hw0, hw1, t)
        h = lerp(3.3, 2.3, t)
        gap = 0.42
        band = MAG if i in (3, 7) else (VIO if i == 5 else (CYAN if i % 2 == 0 else LINE))
        qb(b, (-hw + 0.35, -hw + 0.35, z - 0.05), (hw - 0.35, hw - 0.35, z + gap + 0.05), band)
        z += gap
        glass_storey(b, rng, (-hw, -hw, z), (hw, hw, z + h), max(2, int(round(hw * 2 / 1.5))), lights=0.38)
        z += h
    zt = z
    for k in range(4):
        a = math.pi / 4 + math.pi / 2 * k
        r0, r1 = hw0 * math.sqrt(2), hw1 * math.sqrt(2)
        poly = [(r0 - 0.5, zb), (r0 + 0.75, zb), (r1 + 0.3, zt), (0.42, zt + 3.4), (0.12, zt + 3.4), (r1 - 0.5, zt)]
        m = Matrix.Rotation(a, 4, "Z") @ Matrix.Translation((0, 0.11, 0)) @ XZ
        hard.plate(b, poly, 0.22, ALU, m=m, ch=0.03)
    hard.cyl(b, (0, 0, zt - 0.2), (0, 0, zt + 6.6), 0.30, ALU, 12, r1=0.07)
    hard.sphere(b, (0, 0, zt + 6.75), 0.30, MAG, 12, 8)
    ring_tube(b, (0, 0, zt + 4.3), 1.25, 0.08, CYAN, n=40)
    for k in range(3):
        a = 2 * math.pi * k / 3 + 0.4
        b.tube([(0, 0, zt + 4.3), (1.25 * math.cos(a), 1.25 * math.sin(a), zt + 4.3)], 0.035, ALU, sides=6)
    return core.finalize(b, sharp_angle=50.0)


@asset("dc_bg_b", "background", "ground center (under the ring)",
       "Storage ring: a 23 m black glass torus (tube 2.9 m) standing in the XZ plane on two braced pylons and a "
       "cradle, 24 aluminium collars, an Emissive_Line band round the camera-side crown, a Neon_Cyan one round the inner rim, three "
       "detector houses with Neon_Violet and Neon_Magenta slots, masts on the top house.",
       shot=dict(lit_az=80, lit_el=4, day_az=66, day_el=8, lens=50, light_pos=(0.3, 0.5, 0.6), light_power=0.3),
       role="far set piece, counterpart in role of bg_tank", ring_center=[0, 0, 13.2], ring_radius_m=10.0)
def build_ring():
    b = core.Builder("dc_bg_b")
    R, r, zc = 10.0, 1.45, 13.2

    def P(a, rad=R, y=0.0):
        return V((rad * math.cos(a), y, zc + rad * math.sin(a)))

    n = 96
    b.tube([P(2 * math.pi * k / n) for k in range(n)] + [P(0)], r, GLASS, sides=20, caps=False)
    for k in range(24):
        a = 2 * math.pi * (k + 0.5) / 24
        ax = V((-math.sin(a), 0, math.cos(a)))
        hard.ring(b, P(a) - ax * 0.19, ax, r - 0.06, r + 0.15, 0.38, ALU, seg=24, ch=0.04, ref=Y)
    b.tube([P(2 * math.pi * k / n, R, r + 0.03) for k in range(n)] + [P(0, R, r + 0.03)], 0.085, LINE, sides=6, caps=False)
    b.tube([P(2 * math.pi * k / n, R - r - 0.03) for k in range(n)] + [P(0, R - r - 0.03)], 0.085, CYAN, sides=6,
           caps=False)
    for deg, slot in ((90, MAG), (22, VIO), (158, VIO)):
        a = math.radians(deg)
        m = Matrix.Translation(P(a)) @ Matrix.Rotation(-a, 4, "Y")       # local x radial, z along the ring
        hard.cbox_c(b, (0, 0, 0), (3.7, 3.7, 3.0), CARBON, 0.08, m=m)
        hard.cbox_c(b, (0, 0, 0), (3.9, 3.3, 2.2), ALU, 0.06, m=m)
        qb(b, (-1.35, 1.84, -0.11), (1.35, 1.90, 0.11), slot, m=m)
        for s in (-1, 1):
            qb(b, (-1.35, 1.84, s * 1.0 - 0.05), (1.35, 1.88, s * 1.0 + 0.05), PANEL if s > 0 else GLASS, m=m)
    for k, hgt in enumerate((3.4, 5.2, 2.6)):
        x = -0.9 + 0.9 * k
        b.tube([(x, 0, zc + R + 1.8), (x, 0, zc + R + 1.8 + hgt)], 0.06, ALU, sides=6)
    hard.sphere(b, (0, 0, zc + R + 7.05), 0.16, MAG, 8, 6)
    for sx in (-1, 1):
        a = math.radians(270 + sx * 38)
        top = P(a)
        m = Matrix.Translation(top) @ Matrix.Rotation(-a, 4, "Y")
        hard.cbox_c(b, (0, 0, 0), (3.7, 3.5, 2.4), CARBON, 0.08, m=m)
        qb(b, (-1.3, 1.74, -0.09), (1.3, 1.80, 0.09), LINE, m=m)
        f0, f1 = V((sx * 10.8, 0, 0.6)), V((sx * 5.4, 0, 0.6))
        bar(b, f0, top + V((sx * 0.6, 0, -0.4)), 0.95, ALU, up=Y)
        bar(b, f1, top + V((-sx * 0.5, 0, -0.5)), 0.75, ALU, up=Y)
        bar(b, f0.lerp(top, 0.45), f1.lerp(top, 0.45), 0.4, ALU, up=Y)
        for f in (f0, f1):
            hard.cbox_c(b, (f.x, 0, 0.55), (2.4, 2.6, 1.1), CARBON, 0.06)
    blk = Block(b, (-3.8, -2.4, 0), (3.8, 2.4, 2.5), mat=CARBON, ch=0.08, bevel=0.1)
    blk.wall_mat = ALU
    blk["+y"].recess(-3.3, 3.3, 1.5, 1.75, 0.10, LINE, 0.05)
    blk["+y"].recess(-3.3, 3.3, 0.35, 1.15, 0.10, GLASS, 0.05)
    blk.build()
    return core.finalize(b, sharp_angle=50.0)


@asset("dc_bg_c", "background", "ground center, midway between the two stacks",
       "Cable bridge: two 24 m server stacks 26 m apart, joined by a combed ribbon of seven cable trunks that sags "
       "2.2 m (five black glass, one Neon_Cyan, one Neon_Violet), clamped by aluminium combs and hung on rods from a "
       "straight girder with an Emissive_Line strip. Lit bands between the storeys, masts on the roofs.",
       shot=dict(lit_az=80, lit_el=5, day_az=66, day_el=10, lens=50, light_pos=(0.4, 0.4, 0.5), light_power=0.3),
       role="far set piece, counterpart in role of bg_arch", clear_span_m=21.2)
def build_bridge():
    b = core.Builder("dc_bg_c")
    rng = rng_for("dc_bg_c")
    for sx in (-1, 1):
        cx = sx * 13.0
        z = 0.0
        for i in range(6):
            hw = 2.6 - 0.1 * i
            band = MAG if (i == 4 and sx < 0) else (VIO if (i == 2 and sx > 0) else LINE)
            qb(b, (cx - hw + 0.3, -1.9, z - 0.05), (cx + hw - 0.3, 1.9, z + 0.40), band)
            z += 0.35
            glass_storey(b, rng, (cx - hw, -2.2, z), (cx + hw, 2.2, z + 3.6), 3, lights=0.36)
            z += 3.6
        hard.cbox(b, (cx - 1.6, -1.5, z - 0.05), (cx + 1.6, 1.5, z + 0.5), ALU, 0.06)
        b.tube([(cx + sx * 0.8, 0, z + 0.4), (cx + sx * 0.8, 0, z + (5.5 if sx < 0 else 3.2))], 0.07, ALU, sides=6)
        hard.sphere(b, (cx + sx * 0.8, 0, z + (5.6 if sx < 0 else 3.3)), 0.2, MAG if sx < 0 else CYAN, 8, 6)
        hard.cbox(b, (sx * 10.95 - 0.55, -0.9, 13.6), (sx * 10.95 + 0.55, 0.9, 20.2), ALU, 0.08)
    span, sag, z_top = 10.7, 2.2, 17.6

    def zc(x, k):
        return z_top - 0.5 * k - sag * (1 - (x / span) ** 2)

    trunks = (GLASS, GLASS, CYAN, GLASS, GLASS, VIO, GLASS)
    for k, mat in enumerate(trunks):
        pts = [(lerp(-span, span, i / 32), 0, zc(lerp(-span, span, i / 32), k)) for i in range(33)]
        b.tube(pts, 0.19 if mat == GLASS else 0.08, mat, sides=8)
    hard.cbox(b, (-10.6, -0.4, 19.2), (10.6, 0.4, 19.8), ALU, 0.06)
    qb(b, (-10.0, 0.39, 19.44), (10.0, 0.44, 19.56), LINE)
    for i in range(-3, 4):
        x = i * 2.65
        hard.cbox(b, (x - 0.13, -0.32, zc(x, 6) - 0.4), (x + 0.13, 0.32, zc(x, 0) + 0.4), ALU, 0.04)
        b.tube([(x, 0, zc(x, 0) + 0.3), (x, 0, 19.3)], 0.05, ALU, sides=6)
    return core.finalize(b, sharp_angle=50.0)


# ----------------------------------------------------------------------------------------------
# 6. Mid-distance props (stand behind the play area; origin at floor center)
# ----------------------------------------------------------------------------------------------
def face_on(b, key, mn, mx, m):
    """Face helper for one side of a box that is placed by matrix m."""
    F = Face(b, key, V(mn), V(mx))
    r = m.to_3x3()
    F.o, F.U, F.Vv, F.N = m @ F.o, r @ F.U, r @ F.Vv, r @ F.N
    F.m = m @ F.m
    return F


@asset("dc_prop_a", "prop", "floor center",
       "Three server monoliths (4.3, 5.4 and 3.7 m) on an aluminium plinth: black glass in aluminium frames, an "
       "off-centre Emissive_Line seam and a field of indicator lights on each, louvred foot vents; the tall one has "
       "a Neon_Magenta hairline under its head.",
       shot=dict(lit_az=74, lit_el=5, day_az=58, day_el=12, lens=55, light_pos=(0.25, 0.35, 0.6), light_power=0.3))
def build_monoliths():
    b = core.Builder("dc_prop_a")
    rng = rng_for("dc_prop_a")
    hard.cbox(b, (-2.1, -0.62, 0), (2.1, 0.62, 0.12), ALU, 0.02)
    for (cx, h, w) in ((-1.30, 4.3, 1.10), (0.0, 5.4, 1.20), (1.32, 3.7, 1.10)):
        x0, x1 = cx - w / 2, cx + w / 2
        blk = Block(b, (x0, -0.45, 0.116), (x1, 0.45, h), mat=CARBON, ch=0.02, bevel=0.012)
        blk.wall_mat = ALU
        blk.face_mat["+y"] = ALU
        for other in ("+z", "+x", "-x"):
            blk.edge_mat[("+y", other)] = ALU
        F = blk["+y"]
        pane(F, x0 + 0.05, x1 - 0.05, 0.18, h - 0.06, 0.02)
        us = cx - w * 0.24
        line(F, us - 0.014, us + 0.014, 0.62, h - 0.40, LINE, 0.02)
        rows = int((h * 0.60 - 0.45) / 0.07)
        dots(F, cx - 0.02, x1 - 0.13, h * 0.40, h - 0.45, -0.02, 6, rows, rng, on=0.40, fill=(0.5, 0.42))
        F.recess(x0 + 0.13, x1 - 0.13, 0.27, 0.45, 0.07, RUBBER, 0.01)
        F.louvres(x0 + 0.14, x1 - 0.14, 0.28, 0.44, -0.07, 4, ALU, slat=0.04, t=0.008, top_d=-0.026)
        if h > 5:
            line(F, x0 + 0.14, x1 - 0.14, h - 0.24, h - 0.215, MAG, 0.02)
        for key in ("+x", "-x"):
            pane(blk[key], -0.38, 0.38, 0.2, h - 0.08, 0.02)
        blk.build()
    return core.finalize(b, sharp_angle=50.0)


@asset("dc_prop_b", "prop", "floor center",
       "Cooling column, 6.2 m: thirty aluminium fin discs on chrome tie rods around a Neon_Cyan core that shows "
       "between them, a carbon base drum and head, each with an Emissive_Line ring.",
       shot=dict(lit_az=70, lit_el=5, day_az=55, day_el=12, lens=60, light_pos=(-0.5, 0.4, 0.6), light_power=0.3))
def build_column():
    b = core.Builder("dc_prop_b")
    hard.lathe(b, [(0, 0.005), (0.95, 0.005), (0.95, 0.10), (0.80, 0.16), (0.80, 0.62), (0.70, 0.70), (0, 0.70)], (0, 0, 0), Z,
               CARBON, 40)
    hard.ring(b, (0, 0, 0.34), Z, 0.78, 0.83, 0.06, LINE, seg=40)
    hard.ring(b, (0, 0, 0.0), Z, 0.90, 1.0, 0.06, ALU, seg=40, ch=0.012)
    hard.cyl(b, (0, 0, 0.66), (0, 0, 5.50), 0.16, CYAN, 20)
    n = 30
    for k in range(n):
        z = 0.86 + k * 0.15
        rr = 0.60 + 0.12 * math.sin(math.pi * k / (n - 1))
        hard.ring(b, (0, 0, z), Z, 0.21, rr, 0.035, ALU, seg=32, ch=0.008)
    for k in range(4):
        a = math.pi / 4 + math.pi / 2 * k
        hard.cyl(b, (0.52 * math.cos(a), 0.52 * math.sin(a), 0.66), (0.52 * math.cos(a), 0.52 * math.sin(a), 5.42), 0.024,
                 CHROME, 8)
    hard.lathe(b, [(0, 5.36), (0.72, 5.36), (0.80, 5.44), (0.80, 5.82), (0.66, 5.94), (0.25, 6.0), (0, 6.0)], (0, 0, 0), Z,
               CARBON, 40)
    hard.ring(b, (0, 0, 5.58), Z, 0.78, 0.83, 0.06, LINE, seg=40)
    hard.ring(b, (0, 0, 5.98), Z, 0.22, 0.40, 0.22, ALU, seg=24, ch=0.02)
    return core.finalize(b, sharp_angle=50.0)


@asset("dc_prop_c", "prop", "floor center",
       "Status console, 3 m: a carbon pedestal and aluminium neck carrying a 2.4 x 1.6 m black glass panel tilted "
       "12 degrees back, with its read-outs standing 4 mm proud on the camera face: a ring gauge, a bar chart, text "
       "rows, a light grid (Light_Panel, with Neon_Cyan and Neon_Magenta marks) and an Emissive_Line base line.",
       shot=dict(lit_az=74, lit_el=5, day_az=58, day_el=12, lens=55, light_pos=(0.2, 0.4, 0.6), light_power=0.25))
def build_console():
    b = core.Builder("dc_prop_c")
    rng = rng_for("dc_prop_c")
    hard.cbox(b, (-0.9, -0.5, 0), (0.9, 0.5, 0.10), ALU, 0.02)
    blk = Block(b, (-0.45, -0.28, 0.096), (0.45, 0.28, 1.05), mat=CARBON, ch=0.02, bevel=0.01)
    blk.wall_mat = ALU
    F = blk["+y"]
    pane(F, -0.40, 0.40, 0.16, 1.0, GD)
    line(F, -0.30, 0.30, 0.80, 0.82, LINE, GD)
    dots(F, -0.30, 0.30, 0.30, 0.60, -GD, 8, 4, rng, on=0.5)
    blk.build()
    hard.cbox(b, (-0.10, -0.10, 1.04), (0.10, 0.10, 1.40), ALU, 0.015)
    m = Matrix.Translation((0, 0.0, 2.15)) @ Matrix.Rotation(math.radians(12), 4, "X")
    hard.cbox(b, (-1.2, -0.02, -0.8), (1.2, 0.02, 0.8), GLASS, 0.008, m=m)
    hard.cbox(b, (-1.24, -0.045, -0.87), (1.24, 0.045, -0.79), ALU, 0.012, m=m)
    for sx in (-1, 1):
        hard.cbox(b, (sx * 1.225 - 0.02, -0.035, -0.80), (sx * 1.225 + 0.02, 0.035, 0.82), ALU, 0.008, m=m)
    hard.cbox(b, (-0.08, -0.22, -0.72), (0.08, -0.015, -0.10), ALU, 0.012, m=m)
    P = face_on(b, "+y", (-1.2, -0.02, -0.8), (1.2, 0.02, 0.8), m)
    o = P.P(-0.66, 0.24, -0.002)
    hard.ring(b, o, P.N, 0.30, 0.325, 0.008, PANEL, seg=48, ref=P.U)
    hard.arc_solid(b, [(0.37, 0), (0.42, 0), (0.42, 0.008), (0.37, 0.008)], o, P.N, math.radians(-40), math.radians(200),
                   CYAN, seg=24, ref=P.U)
    hard.arc_solid(b, [(0.37, 0), (0.42, 0), (0.42, 0.008), (0.37, 0.008)], o, P.N, math.radians(212), math.radians(262),
                   MAG, seg=6, ref=P.U)
    hard.ring(b, o, P.N, 0.0, 0.07, 0.008, PANEL, seg=20, ref=P.U)
    for k in range(10):
        hgt = rng.uniform(0.12, 0.62)
        u = -0.12 + 0.075 * k
        fq(P, u, u + 0.045, -0.12, -0.12 + hgt, -0.002, 0.004, CYAN if k in (3, 7) else PANEL)
    fq(P, -0.14, 0.64, -0.150, -0.138, -0.002, 0.004, PANEL)
    for j in range(7):
        v = 0.62 - 0.07 * j
        fq(P, 0.74, 0.74 + rng.uniform(0.12, 0.36), v - 0.012, v + 0.012, -0.002, 0.004, MAG if j == 2 else PANEL)
    dots(P, -1.06, -0.20, -0.62, -0.30, 0.0, 12, 4, rng, on=0.55, fill=(0.5, 0.45), pal=CALM)
    for k in range(4):
        u = 0.0 + 0.27 * k
        fq(P, u, u + 0.20, -0.60, -0.36, -0.002, 0.004, GDARK)
        fq(P, u + 0.02, u + 0.18, -0.58, -0.58 + rng.uniform(0.04, 0.18), 0.002, 0.008, PANEL if k != 1 else CYAN)
    fq(P, -1.1, 1.1, -0.745, -0.725, -0.002, 0.004, LINE)
    return core.finalize(b, sharp_angle=50.0)


@asset("dc_prop_d", "prop", "floor center",
       "Tape picker, 5.2 x 4.2 m: an aluminium rail frame with chrome guide rods, a gantry mast on trucks, the picker "
       "head (Neon_Cyan visor, Light_Panel eye) holding one cartridge in its gripper, seven shelves of cartridges "
       "behind the left half, a drag cable, an Emissive_Line strip on the head rail, a status panel on the right post.",
       shot=dict(lit_az=74, lit_el=5, day_az=58, day_el=12, lens=55, light_pos=(0.3, 0.4, 0.6), light_power=0.3))
def build_picker():
    b = core.Builder("dc_prop_d")
    rng = rng_for("dc_prop_d")
    for sx in (-1, 1):
        hard.cbox(b, (sx * 2.5 - 0.09, -0.12, 0.02), (sx * 2.5 + 0.09, 0.12, 4.2), ALU, 0.015)
        hard.cbox(b, (sx * 2.5 - 0.30, -0.32, 0), (sx * 2.5 + 0.30, 0.32, 0.05), CARBON, 0.012)
    for z in (0.35, 3.85):
        hard.cbox(b, (-2.42, -0.07, z - 0.07), (2.42, 0.07, z + 0.07), ALU, 0.012)
        b.tube([(-2.42, 0.10, z), (2.42, 0.10, z)], 0.026, CHROME, sides=10)
    qb(b, (-2.2, -0.02, 3.925), (2.2, 0.02, 3.955), LINE)
    # the library behind the left half
    hard.cbox(b, (-2.38, -0.42, 0.48), (0.32, -0.36, 3.72), GLASS, 0.01)
    for sxp in (-2.41, 0.31):
        hard.cbox(b, (sxp, -0.40, 0.44), (sxp + 0.04, -0.08, 3.76), ALU, 0.008)
    for j in range(7):
        zs = 0.60 + 0.44 * j
        hard.cbox(b, (-2.34, -0.37, zs - 0.022), (0.28, -0.10, zs), ALU, 0.004)
        x = -2.28
        while x < 0.20:
            if rng.random() < 0.86:
                mat = pick(rng, ((WHITE, 0.30), (GDARK, 0.42), (ALU, 0.16), (CARBON, 0.12)))
                qb(b, (x, -0.34, zs), (x + 0.058, -0.13 - 0.02 * rng.random(), zs + rng.choice((0.33, 0.33, 0.31))), mat)
            x += 0.073
    # gantry
    hard.cbox(b, (0.97, 0.09, 0.30), (1.13, 0.25, 3.90), ALU, 0.012)
    for z in (0.35, 3.85):
        hard.cbox(b, (0.84, 0.04, z - 0.12), (1.26, 0.30, z + 0.12), CARBON, 0.015)
    hard.cbox(b, (0.72, 0.20, 2.12), (1.38, 0.52, 2.58), CARBON, 0.02)
    H = face_of(b, "+y", (0.72, 0.20, 2.12), (1.38, 0.52, 2.58))
    dot(H, 1.05, 2.44, 0.0, 0.46, 0.05, CYAN, 0.006)
    dot(H, 0.86, 2.26, 0.0, 0.07, 0.07, PANEL, 0.006)
    dots(H, 1.0, 1.3, 2.20, 2.32, 0.0, 5, 2, rng, on=0.7, fill=(0.5, 0.5))
    hard.cbox(b, (0.18, 0.29, 2.30), (0.74, 0.41, 2.40), ALU, 0.01)
    for y in (0.265, 0.395):
        hard.cbox(b, (0.00, y, 2.25), (0.22, y + 0.04, 2.45), ALU, 0.006)
    qb(b, (0.03, 0.305, 2.27), (0.15, 0.395, 2.43), WHITE)
    b.tube(core.catmull([(1.05, 0.34, 3.74), (1.42, 0.34, 3.50), (1.62, 0.34, 3.0), (1.56, 0.36, 2.62), (1.37, 0.40, 2.50)], 5),
           0.035, RUBBER, sides=8)
    # status panel on the right post
    hard.cbox(b, (2.20, 0.10, 1.25), (2.62, 0.16, 1.95), CARBON, 0.01)
    S = face_of(b, "+y", (2.20, 0.10, 1.25), (2.62, 0.16, 1.95))
    screen(S, 2.24, 2.58, 1.50, 1.91, 0.0, rng)
    dots(S, 2.25, 2.57, 1.30, 1.44, 0.0, 6, 2, rng, on=0.7, fill=(0.5, 0.5))
    return core.finalize(b, sharp_angle=50.0)


# ----------------------------------------------------------------------------------------------
# 7. Small things on the walkways (origin at floor center)
# ----------------------------------------------------------------------------------------------
@asset("dc_deco_a", "deco", "floor center",
       "Junction box, 1.0 m (1.25 m with its loops): glass door over a patch field of indicator lights, an "
       "Emissive_Line strip, two combed sets of five fibre loops over the top (one Neon_Cyan, one Neon_Magenta "
       "fibre in each).",
       shot=dict(lit_az=70, lit_el=8, day_az=55, day_el=16, lens=70, light_pos=(-0.5, 0.6, 0.8), light_power=0.25))
def build_junction():
    b = core.Builder("dc_deco_a")
    rng = rng_for("dc_deco_a")
    hard.cbox(b, (-0.30, -0.19, 0), (0.30, 0.19, 0.05), ALU, 0.01)
    blk = Block(b, (-0.26, -0.16, 0.046), (0.26, 0.16, 1.0), mat=CARBON, ch=0.012, bevel=0.008)
    blk.wall_mat = ALU
    blk.face_mat["+y"] = ALU
    for other in ("+z", "+x", "-x"):
        blk.edge_mat[("+y", other)] = ALU
    F = blk["+y"]
    F.recess(-0.225, 0.225, 0.09, 0.965, 0.012, GLASS, 0.008)
    line(F, -0.18, 0.18, 0.455, 0.47, LINE, 0.012)
    dots(F, -0.18, 0.18, 0.54, 0.90, -0.012, 12, 9, rng, on=0.55, fill=(0.5, 0.45))
    F.box(0.17, 0.19, 0.16, 0.38, -0.016, -0.001, ALU, 0.004)
    for key in ("+x", "-x"):
        blk[key].recess(-0.12, 0.12, 0.10, 0.95, 0.010, GLASS, 0.008)
    blk.build()
    for y in (-0.06, 0.07):
        for k, mat in enumerate((GLASS, CYAN, GLASS, GLASS, MAG) if y > 0 else (GLASS, GLASS, MAG, GLASS, CYAN)):
            rad = 0.075 + 0.030 * k
            pts = [(-rad * math.cos(math.pi * i / 16), y, 0.99 + 1.3 * rad * math.sin(math.pi * i / 16)) for i in range(17)]
            b.tube(pts, 0.009, mat, sides=6)
            for sx in (-1, 1):
                hard.cyl(b, (sx * rad, y, 0.995), (sx * rad, y, 1.02), 0.013, ALU, 8)
    return core.finalize(b, sharp_angle=50.0)


@asset("dc_deco_b", "deco", "floor center",
       "Coolant canisters: three white cylinders (0.48 to 0.72 m) with chrome heads and aluminium bands on a carbon "
       "tray, a Neon_Cyan level gauge on each, joined by a chrome manifold.",
       shot=dict(lit_az=70, lit_el=10, day_az=55, day_el=18, lens=70, light_pos=(-0.5, 0.6, 1.0), light_power=0.25))
def build_canisters():
    b = core.Builder("dc_deco_b")
    hard.cbox(b, (-0.50, -0.30, 0), (0.50, 0.30, 0.05), CARBON, 0.01)
    hard.cbox(b, (-0.52, 0.296, 0), (0.52, 0.335, 0.075), ALU, 0.008)
    cans = ((-0.27, 0.02, 0.15, 0.62), (0.07, -0.05, 0.17, 0.48), (0.32, 0.10, 0.12, 0.72))
    tops = []
    for (x, y, r, h) in cans:
        o = (x, y, 0)
        hard.lathe(b, [(0, 0.045), (r * 0.9, 0.045), (r, 0.075), (r, h - 0.10), (r * 0.93, h - 0.06)], o, Z, WHITE, 28)
        hard.lathe(b, [(r * 0.93, h - 0.06), (r * 0.72, h - 0.02), (r * 0.36, h), (r * 0.36, h + 0.04), (0, h + 0.04)], o, Z,
                   CHROME, 28)
        hard.ring(b, (x, y, h * 0.45), Z, r - 0.004, r + 0.008, 0.03, ALU, seg=28, ch=0.003)
        qb(b, (x - 0.013, y + r - 0.004, 0.13), (x + 0.013, y + r + 0.006, h - 0.17), CYAN)
        tops.append(V((x, y, h + 0.03)))
    path = [tops[0], tops[0] + V((0, 0, 0.10)), tops[1] + V((0, 0, 0.20)), tops[2] + V((0, 0, 0.10)), tops[2]]
    b.tube(core.catmull(path, 6), 0.018, CHROME, sides=8)
    b.tube([tops[1], tops[1] + V((0, 0, 0.19))], 0.018, CHROME, sides=8)
    return core.finalize(b, sharp_angle=50.0)


@asset("dc_deco_c", "deco", "floor center",
       "Terminal on a stand, 1.33 m: aluminium foot and post, a carbon keyboard shelf with an Emissive_Line edge, a "
       "tilted black glass screen with Light_Panel read-out rows and a Neon_Cyan block.",
       shot=dict(lit_az=70, lit_el=8, day_az=55, day_el=16, lens=70, light_pos=(-0.5, 0.6, 0.8), light_power=0.25))
def build_terminal():
    b = core.Builder("dc_deco_c")
    rng = rng_for("dc_deco_c")
    hard.lathe(b, [(0, 0), (0.22, 0), (0.22, 0.016), (0.19, 0.03), (0.04, 0.046), (0, 0.046)], (0, 0, 0), Z, ALU, 28)
    hard.cyl(b, (0, 0, 0.04), (0, 0, 1.06), 0.022, ALU, 12)
    hard.cbox(b, (-0.19, -0.02, 0.84), (0.19, 0.20, 0.865), CARBON, 0.006)
    qb(b, (-0.17, 0.196, 0.846), (0.17, 0.204, 0.858), LINE)
    K = face_of(b, "+z", (-0.19, -0.02, 0.84), (0.19, 0.20, 0.865))
    dots(K, -0.16, 0.16, 0.03, 0.17, 0.0, 12, 4, rng, on=1.0, fill=(0.7, 0.7), pal=((GDARK, 1.0),), t=0.005)
    m = Matrix.Translation((0, 0.02, 1.15)) @ Matrix.Rotation(math.radians(10), 4, "X")
    hard.cbox(b, (-0.23, -0.018, -0.16), (0.23, 0.018, 0.16), GLASS, 0.006, m=m)
    hard.cbox(b, (-0.24, -0.026, -0.185), (0.24, 0.026, -0.150), ALU, 0.006, m=m)
    hard.cbox(b, (-0.04, -0.06, -0.14), (0.04, -0.01, 0.02), ALU, 0.006, m=m)
    S = face_on(b, "+y", (-0.23, -0.018, -0.16), (0.23, 0.018, 0.16), m)
    for j in range(6):
        v = 0.11 - 0.04 * j
        fq(S, -0.19, -0.19 + rng.uniform(0.10, 0.36), v - 0.008, v + 0.008, -0.002, 0.004, PANEL)
    fq(S, 0.10, 0.19, -0.125, -0.05, -0.002, 0.004, CYAN)
    return core.finalize(b, sharp_angle=50.0)


# ----------------------------------------------------------------------------------------------
# 8. Hanging things (origin at the top)
# ----------------------------------------------------------------------------------------------
@asset("dc_hang_a", "hanging", "top center (ceiling mount); hangs down -Z",
       "Fibre bundle: fourteen black fibres from an aluminium ceiling collar, bound by two clamps for 2.6 m, then "
       "fanning out to hang at 3.4 to 5.6 m, each ending in a ferrule and a glowing tip (Neon_Cyan, Neon_Magenta, "
       "Neon_Violet).",
       shot=dict(lit_az=70, lit_el=-3, day_az=55, day_el=4, lens=60, light_pos=(-0.6, 0.5, 0.3), light_power=0.25,
                 ground=False), pivot="origin (top)")
def build_fibres():
    b = core.Builder("dc_hang_a")
    rng = rng_for("dc_hang_a")
    hard.lathe(b, [(0, 0), (0.20, 0), (0.20, 0.05), (0.12, 0.10), (0.09, 0.30), (0, 0.30)], (0, 0, 0), -Z, ALU, 24)
    for z in (-0.95, -2.05):
        hard.ring(b, (0, 0, z), -Z, 0.02, 0.085, 0.09, ALU, seg=20, ch=0.01)
    n = 14
    tips = []
    for k in range(n):
        inner = k < 5
        a = 2 * math.pi * (k / 5 if inner else (k - 5) / 9) + (0.3 if inner else 0.0)
        rb = 0.025 if inner else 0.06
        bx, by = rb * math.cos(a), rb * math.sin(a)
        L = rng.uniform(3.4, 5.6)
        f = rng.uniform(0.25, 0.75) * (0.6 if inner else 1.0)
        ex, ey = f * math.cos(a) * 1.5, f * math.sin(a) * 0.7
        path = [(bx, by, -0.25), (bx, by, -1.5), (bx, by, -2.6), (lerp(bx, ex, 0.55), lerp(by, ey, 0.55), -2.6 - (L - 2.6) * 0.42),
                (ex, ey, -L + 0.5), (ex, ey, -L)]
        b.tube(core.catmull(path, 4), 0.016, GLASS, sides=5)
        hard.cyl(b, (ex, ey, -L - 0.005), (ex, ey, -L + 0.08), 0.030, ALU, 8)
        hard.cyl(b, (ex, ey, -L - 0.18), (ex, ey, -L), 0.026, pick(rng, ((CYAN, 0.5), (MAG, 0.3), (VIO, 0.2))), 8)
        tips.append([round(ex, 3), round(ey, 3), round(-L - 0.18, 3)])
    return core.finalize(b, sharp_angle=50.0), {"tips": tips}


@asset("dc_hang_b", "hanging", "top center, midway between the two ceiling mounts; hangs down -Z",
       "Suspended light bar: two chrome rods 3.4 m long, 1.8 m apart, carrying a 2.6 m aluminium housing with a "
       "Light_Panel diffuser underneath and an Emissive_Line hairline along both faces.",
       shot=dict(lit_az=70, lit_el=-3, day_az=55, day_el=4, lens=60, light_pos=(-0.6, 0.5, 0.3), light_power=0.2,
                 ground=False), light=[0.0, 0.0, -3.56], pivot="origin (top)")
def build_lightbar():
    b = core.Builder("dc_hang_b")
    for sx in (-1, 1):
        hard.lathe(b, [(0, 0), (0.06, 0), (0.06, 0.012), (0.02, 0.04), (0, 0.04)], (sx * 0.9, 0, 0), -Z, ALU, 16)
        hard.cyl(b, (sx * 0.9, 0, -0.03), (sx * 0.9, 0, -3.41), 0.008, CHROME, 8)
        hard.cyl(b, (sx * 0.9, 0, -3.42), (sx * 0.9, 0, -3.36), 0.02, ALU, 10)
    hard.cbox(b, (-1.3, -0.06, -3.52), (1.3, 0.06, -3.40), ALU, 0.012)
    hard.cbox(b, (-1.26, -0.045, -3.548), (1.26, 0.045, -3.512), PANEL, 0.006)
    for sy in (-1, 1):
        qb(b, (-1.2, sy * 0.061 - 0.005, -3.468), (1.2, sy * 0.061 + 0.005, -3.452), LINE)
    for sx in (-1, 1):
        hard.cbox(b, (sx * 1.31 - 0.02, -0.066, -3.53), (sx * 1.31 + 0.02, 0.066, -3.39), CARBON, 0.006)
    return core.finalize(b, sharp_angle=50.0)


# ----------------------------------------------------------------------------------------------
# 9. Foreground
# ----------------------------------------------------------------------------------------------
@asset("dc_fg_a", "foreground", "floor center",
       "Foreground monolith edge, 1.6 x 1.0 x 9 m: black glass in a carbon frame with aluminium hairlines every "
       "1.5 m and one Neon_Magenta seam up the camera face; meant to stand dark between the camera and the play.",
       shot=dict(lit_az=74, lit_el=4, day_az=58, day_el=8, lens=55, light_pos=(0.2, 0.4, 0.5), light_power=0.25))
def build_fg():
    b = core.Builder("dc_fg_a")
    blk = Block(b, (-0.8, -0.5, 0), (0.8, 0.5, 9.0), mat=CARBON, ch=0.03, bevel=0.02)
    blk.wall_mat = ALU
    F = blk["+y"]
    pane(F, -0.72, 0.72, 0.08, 8.92, 0.03)
    for k in range(1, 6):
        hair(F, -0.72, 0.72, 1.5 * k - 0.008, 1.5 * k + 0.008)
    F.recess(0.30, 0.36, 0.25, 8.75, 0.03, MAG, 0.004)
    for key in ("+x", "-x"):
        pane(blk[key], -0.42, 0.42, 0.08, 8.92, 0.03)
    blk.build()
    return core.finalize(b, sharp_angle=50.0)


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
    for x, z in ((0, -2), (8, -2), (0, 6)):
        put("dc_bg_wall_panel_8x8", x, z, -3.0)
    put("dc_prop_a", 6.3, 0.0, -1.9)
    put("dc_prop_b", 12.8, 0.0, -2.1)
    put("dc_prop_c", 2.2, 0.0, -1.7)
    put("dc_prop_d", 19.6, 1.0, -1.9)
    put("dc_bg_a", 20.5, -6.0, -34.0)
    put("dc_bg_c", 44.0, -6.0, -48.0)
    put("dc_bg_b", 13.0, 1.0, -72.0)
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
                                            ("dc_assembly_close", ground[:3], 64.0, 7.0, 38.0, 0.0)):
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
        preview._camera(frame, az, el, lens, 0.98 if name == "dc_assembly" else 1.15)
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
