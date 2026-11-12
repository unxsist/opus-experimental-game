"""SPARK level 2, THE GLASSHOUSE: the machine's garden under a vast glass roof, which kept
growing after the lights went out. The bright level: white-painted steel, frosted glass, brass,
soil and big healthy leaves. Every asset is the themed counterpart (prefix gh_) of a dark-hall
asset; the game falls back to the original when one is missing, so names, origins and outer
dimensions match the originals.

  gh_hull_block_*        ground tiles, same boxes as hull_block_* (x 0..W, z 0..H, y -3..+1)
  gh_hull_top_trim_1     white slatted walkway edge with a brass kick plate (like hull_top_trim_1)
  gh_hull_edge_cap(_l)   glazed pilaster for an exposed block side
  gh_platform_grate_2/3/4  slatted garden walkways on brass brackets (walk surface z = 0)
  gh_lamp_post           grow lamp on a slender white post (light at the same height as lamp_post)
  gh_bg_wall_panel_8x8   greenhouse wall: glazing bars, frosted panes, real holes where panes are gone
  gh_bg_a/_b/_c          far set pieces: glass dome on a drum, palm house, water tower in vines
  gh_prop_a.._d          mid-distance props: tree in a tub, trellis tower, planter racks, pump
  gh_deco_a.._c          small things on the walkways
  gh_hang_a/_b           hanging things, origin at the top
  gh_fg_a                foreground palm fronds

Foliage is real two-sided geometry built with build_overgrowth's blade(): vertex color (COLOR_0,
grey) is a soft shade to multiply into the albedo; hard surfaces carry white.
"""
import math
import os
import random
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import bmesh  # noqa: E402
import bpy  # noqa: E402
from mathutils import Matrix, Vector, noise  # noqa: E402

from kit import core, hard, preview  # noqa: E402
from kit.core import V, clamp, lerp  # noqa: E402
from kit.panel import Block  # noqa: E402
from build_overgrowth import blade, grey, stem  # noqa: E402
from build_background import bar, rod, ring_tube  # noqa: E402

WHITE, STEEL, FROST, SOIL = "Paint_White", "Steel_Brushed", "Glass_Frost", "Soil"
LUSH, FERN, MOSS, VINE = "Leaf_Lush", "Leaf_Fern", "Moss", "Vine"
FWARM, FCOOL = "Flower_Warm", "Flower_Cool"
BRASS, BARE, RUBBER, CONC = "Metal_Brass", "Metal_Bare", "Rubber_Black", "Concrete"
GREEN, RUST, GLASSD = "Hull_Green", "Hull_Rust", "Glass_Dark"
LAMP, LINE, PANEL = "Emissive_Lamp", "Emissive_Line", "Light_Panel"
X, Y, Z = V((1, 0, 0)), V((0, 1, 0)), V((0, 0, 1))
XZ = Matrix(((1, 0, 0, 0), (0, 0, -1, 0), (0, 1, 0, 0), (0, 0, 0, 1)))   # local (x, y, z) -> world (x, -z, y)
ONE = (1.0, 1.0, 1.0, 1.0)

Y0, Y1 = -3.0, 1.0
FR = 0.09
RV = 0.014


def builder(name):
    b = core.Builder(name, with_color=True)
    b.default_color = ONE
    return b


# ----------------------------------------------------------------------------------------------
# Foliage
# ----------------------------------------------------------------------------------------------
def leaf(b, base, d, nrm, length, width, mat=LUSH, droop=0.25, seg=4, shade=(0.5, 1.0), fold=0.22):
    """Pointed, folded, two-sided leaf from `base` along d; nrm is its upper face."""
    d = V(d).normalized()
    nrm = V(nrm)
    nrm = nrm - d * nrm.dot(d)
    if nrm.length < 1e-5:
        nrm = core.any_perp(d)
    nrm.normalize()
    base = V(base)
    sp, ns, ws = [], [], []
    for j in range(seg + 1):
        s = j / seg
        sp.append(base + d * (length * s) - nrm * (length * droop * s * s))
        ns.append((nrm + d * (droop * 1.4 * s)).normalized())
        ws.append(0.0 if j == seg else width * math.sin(math.pi * (0.16 + 0.84 * s) ** 0.8))
    return blade(b, sp, ws, ns, mat, fold=fold, shade=shade)


def ellipsoid(b, c, rad, mat, seg=10, rings=6, shade=None, lump=0.0, seed=0.0):
    mark = len(b.bm.verts)
    faces = hard.sphere(b, (0, 0, 0), 1.0, mat, seg, rings)
    c = V(c)
    rad = V((rad, rad, rad)) if isinstance(rad, (int, float)) else V(rad)
    off = V((seed, seed * 0.7, seed * 1.3))

    def fn(co):
        k = 1.0 + (lump * noise.noise(co * 1.7 + off) if lump else 0.0)
        return V((c.x + co.x * rad.x * k, c.y + co.y * rad.y * k, c.z + co.z * rad.z * k))

    hard.transform_new(b, fn, mark)
    for f in faces:
        f.normal_update()
    b.uv_box(faces)
    if shade is not None:
        b.set_color(faces, grey(shade))
    return faces


def bloom(b, c, r, mat, shade=1.0, squash=(1, 1, 1)):
    """A flower read as a blob (for anything seen from far)."""
    return ellipsoid(b, c, (r * squash[0], r * squash[1], r * squash[2]), mat, 6, 4, shade=shade)


def flower(b, rng, c, axis, r, mat, petals=5):
    """Open flower: folded petals around a dark eye, facing `axis`."""
    axis = V(axis).normalized()
    r3 = hard.axis_matrix(c, axis).to_3x3()
    a0 = rng.uniform(0, 6.28)
    for k in range(petals):
        a = a0 + 2 * math.pi * k / petals
        lift = 0.22 if k % 2 else 0.5          # alternate petals cup differently: none are coplanar
        d = (r3 @ V((math.cos(a), math.sin(a), lift))).normalized()
        leaf(b, V(c) + d * (r * 0.14), d, axis, r * 0.9, r * 0.36, mat, droop=0.35, seg=2, shade=(0.7, 1.0), fold=0.15)
    ellipsoid(b, V(c) + axis * (r * 0.14), r * 0.2, mat, 5, 3, shade=0.4)


def clump(b, rng, c, rad, n, ll, lw, mat=LUSH, droop=0.3, hemi=None, core_k=0.66, seg=4, core_mat=None):
    """A mass of leaves around an ellipsoid: a dark lumpy core so nothing shows through, leaves
    pointing out and drooping. hemi: only grow leaves on that side (saves triangles far away)."""
    c = V(c)
    rad = V((rad, rad, rad)) if isinstance(rad, (int, float)) else V(rad)
    if core_k > 0:
        ellipsoid(b, c, rad * core_k, core_mat or mat, 9, 6, shade=0.3, lump=0.3, seed=rng.uniform(0, 50))
    for _ in range(n):
        while True:
            dr = V((rng.gauss(0, 1), rng.gauss(0, 1), rng.gauss(0, 1)))
            if dr.length < 1e-3:
                continue
            dr.normalize()
            if hemi is None or dr.dot(hemi) > -0.3:
                break
        p = c + V((dr.x * rad.x, dr.y * rad.y, dr.z * rad.z)) * rng.uniform(0.5, 0.78)
        d = (dr + V((rng.uniform(-0.4, 0.4), rng.uniform(-0.4, 0.4), -droop + rng.uniform(-0.25, 0.2)))).normalized()
        sh = 0.42 + 0.3 * max(0.0, dr.z) + rng.uniform(0, 0.12)
        leaf(b, p, d, dr * 0.5 + Z, ll * rng.uniform(0.75, 1.2), lw * rng.uniform(0.8, 1.15), mat,
             droop=rng.uniform(0.12, 0.4), seg=seg, shade=(sh * 0.75, min(1.0, sh + 0.42)))


def creeper(b, rng, pts, r0, r1, gap, ll, lw, mat=LUSH, out=Y, flowers=None, fl_p=0.0, sides=5, smooth=5, hang=0.4):
    """A climbing stem through pts with leaves both sides, faces turned toward `out`
    (a vector, or a callable point -> vector). Returns the leaf nodes."""
    pts = core.catmull([V(p) for p in pts], smooth) if smooth else [V(p) for p in pts]
    n = len(pts)
    stem(b, pts, r0, r1, VINE, sides=sides, shade=(0.5, 0.85))
    total = core.polyline_length(pts)
    rs = core.resample(pts, max(3, int(total / gap)))
    for i, p in enumerate(rs):
        if i == 0:
            continue
        o = (out(p) if callable(out) else V(out)).normalized()
        t = (rs[min(i + 1, len(rs) - 1)] - rs[max(i - 1, 0)]).normalized()
        side = t.cross(o)
        if side.length < 1e-4:
            side = core.any_perp(o)
        side = side.normalized() * (1 if i % 2 else -1)
        d = (side * rng.uniform(0.6, 1.0) + o * rng.uniform(0.15, 0.45) - Z * rng.uniform(hang * 0.4, hang * 1.4) +
             t * rng.uniform(-0.3, 0.3)).normalized()
        leaf(b, p, d, o + Z * 0.5, ll * rng.uniform(0.7, 1.2), lw * rng.uniform(0.8, 1.15), mat,
             droop=rng.uniform(0.15, 0.35), shade=(rng.uniform(0.45, 0.65), 1.0))
        if flowers and rng.random() < fl_p:
            bloom(b, p + o * (ll * 0.25) + side * (ll * 0.3) - Z * (ll * 0.2), ll * rng.uniform(0.2, 0.3), flowers,
                  shade=rng.uniform(0.75, 1.0))
    return rs


def raceme(b, rng, top, length, r, mat, n=6):
    """A hanging flower cluster (wisteria): blobs getting smaller toward the tip."""
    top = V(top)
    sway = V((rng.uniform(-0.15, 0.15), rng.uniform(-0.1, 0.1), 0))
    for k in range(n):
        t = k / (n - 1)
        p = top - Z * (length * t) + sway * (length * t * t) + V((rng.uniform(-1, 1), rng.uniform(-1, 1), 0)) * (r * 0.35)
        bloom(b, p, r * (1.0 - 0.6 * t), mat, shade=lerp(0.7, 1.0, t), squash=(1, 1, 1.25))


# ----------------------------------------------------------------------------------------------
# Glass and garden details on a panel Face (see kit/panel.py)
# ----------------------------------------------------------------------------------------------
def gpane(b, pts, mat=FROST, want=Y):
    """One flat pane through 3D points, facing `want`."""
    vs = b.verts([V(p) for p in pts])
    f = b.face(vs, mat)
    f.normal_update()
    if f.normal.dot(V(want)) < 0:
        f.normal_flip()
        f.normal_update()
    b.uv_box([f])
    return f


def pane(F, u0, u1, v0, v1, d, mat=FROST, broken=False):
    """A pane in a face's coordinates; broken leaves three shards in the corners."""
    P = lambda u, v: F.P(u, v, d)   # noqa: E731
    if not broken:
        return [gpane(F.b, [P(u0, v0), P(u1, v0), P(u1, v1), P(u0, v1)], mat, F.N)]
    w, h = u1 - u0, v1 - v0
    return [gpane(F.b, [P(u0, v0), P(u0 + 0.46 * w, v0), P(u0 + 0.16 * w, v0 + 0.22 * h), P(u0, v0 + 0.40 * h)], mat, F.N),
            gpane(F.b, [P(u1, v1), P(u1 - 0.42 * w, v1), P(u1 - 0.12 * w, v1 - 0.2 * h), P(u1, v1 - 0.5 * h)], mat, F.N),
            gpane(F.b, [P(u0, v1), P(u0, v1 - 0.2 * h), P(u0 + 0.22 * w, v1)], mat, F.N)]


def sash(F, u0, u1, v0, v1, w, d0, d1, nu, nv, broken=(), missing=(), bar_w=0.028, mat=WHITE, glass=FROST):
    """Glazed frame: stiles, rails, glazing bars and nu x nv panes between depth d0 and d1.
    Every member has its own front and back depth, so nothing ends up coplanar."""
    e = 0.004
    F.box(u0, u0 + w, v0, v1, d0 - e, d1, mat, 0.008)
    F.box(u1 - w, u1, v0, v1, d0 - e, d1, mat, 0.008)
    F.box(u0 + w - e, u1 - w + e, v0 + 0.003, v0 + w, d0 - 2 * e, d1 - e, mat, 0.008)
    F.box(u0 + w - e, u1 - w + e, v1 - w, v1 - 0.003, d0 - 2 * e, d1 - e, mat, 0.008)
    iu0, iu1, iv0, iv1 = u0 + w, u1 - w, v0 + w, v1 - w
    for i in range(1, nu):
        u = lerp(iu0, iu1, i / nu)
        F.box(u - bar_w / 2, u + bar_w / 2, iv0 - e, iv1 + e, d0 - 3 * e, d1 - 3 * e, mat, 0.005)
    for j in range(1, nv):
        v = lerp(iv0, iv1, j / nv)
        F.box(iu0 - e, iu1 + e, v - bar_w / 2, v + bar_w / 2, d0 - 4 * e, d1 - 5 * e, mat, 0.005)
    dg = d1 - 0.032
    for i in range(nu):
        for j in range(nv):
            if (i, j) in missing:
                continue
            pane(F, lerp(iu0, iu1, i / nu), lerp(iu0, iu1, (i + 1) / nu), lerp(iv0, iv1, j / nv),
                 lerp(iv0, iv1, (j + 1) / nv), dg, glass, (i, j) in broken)


def soil_bed(F, rng, u0, u1, v0, v1, d, n=10, roots=3):
    """Clods on a soil floor and roots wandering down it (+Y faces only)."""
    for _ in range(n):
        r = rng.uniform(0.03, 0.065)
        ellipsoid(F.b, F.P(rng.uniform(u0 + 0.05, u1 - 0.05), rng.uniform(v0 + 0.04, v1 - 0.04), d),
                  (r, r * 0.5, r * 0.8), SOIL, 7, 4, lump=0.3, seed=rng.uniform(0, 30))
    for _ in range(roots):
        u = rng.uniform(u0 + 0.08, u1 - 0.08)
        pts = []
        k = 6
        for i in range(k + 1):
            t = i / k
            pts.append((clamp(u + rng.uniform(-0.12, 0.12) * (0.3 + t), u0 + 0.03, u1 - 0.03), lerp(v1 + 0.02, v0 + 0.03, t),
                        d + 0.012 + 0.012 * math.sin(t * 7 + u * 9)))
        pts = core.catmull(pts, 4)
        r0 = rng.uniform(0.012, 0.02)
        F.b.tube([F.P(*p) for p in pts], [lerp(r0, r0 * 0.3, i / (len(pts) - 1)) for i in range(len(pts))], VINE,
                 sides=6)


def moss(F, rng, u, v, d, size=0.09, n=4):
    """A few moss cushions around (u, v) sitting on the floor at depth d (+Y faces only)."""
    for _ in range(n):
        s = size * rng.uniform(0.55, 1.0)
        ellipsoid(F.b, F.P(u + rng.uniform(-1, 1) * size, v + rng.uniform(-0.4, 0.4) * size, d),
                  (s, s * 0.42, s * 0.62), MOSS, 8, 5, shade=rng.uniform(0.6, 0.95), lump=0.25, seed=rng.uniform(0, 30))


def sprig(F, rng, u, v, d, n, ll, lw, mat=LUSH, max_d=-0.02, spread=0.8, up=1.0):
    """Leaves fanning up and out of a point in a recess; tips stay behind depth max_d."""
    for _ in range(n):
        du, dv, dn = rng.uniform(-spread, spread), rng.uniform(0.25, 1.0) * up, rng.uniform(0.05, 0.4)
        dvec = V((du, dv, dn)).normalized()
        L = ll * rng.uniform(0.7, 1.15)
        if dvec.z > 1e-4:
            L = min(L, (max_d - d - 0.012) / dvec.z)
        if L < 0.04:
            continue
        leaf(F.b, F.P(u, v, d + 0.01), F.vec(*dvec), F.N + F.vec(0, 0.3), L, lw * rng.uniform(0.8, 1.1), mat,
             droop=rng.uniform(0.0, 0.2), shade=(0.6, 1.0))


# ----------------------------------------------------------------------------------------------
# 1. Ground tiles
# ----------------------------------------------------------------------------------------------
def base_block(b, W, H):
    """White steel box: brass nosing on the walkable front edge, paving slabs set in the top,
    green panels underneath, panelled sides."""
    blk = Block(b, (0, Y0, 0), (W, Y1, H), mat=WHITE)
    blk.wall_mat = WHITE
    blk.edge_mat[("+y", "+z")] = BRASS
    top, bot = blk["+z"], blk["-z"]
    top.recess(0, W, 0.86, 1.0, 0.0, BRASS)
    for i in range(int(round(W))):
        for (y0, y1) in ((-2.94, -2.06), (-1.94, -1.06), (-0.94, 0.78)):
            top.recess(i + 0.06, i + 0.94, y0, y1, 0.012, CONC, 0.012)
        top.rivet_row(i + 0.0625, 0.925, i + 0.9375, 0.925, 0.0, 0.125, 0.011, BARE)
        for (y0, y1) in ((-2.90, -1.06), (-0.94, 0.90)):
            bot.recess(i + 0.09, i + 0.91, y0, y1, 0.10, GREEN, 0.03)
        bot.rivet_row(i + 0.0625, 0.95, i + 0.9375, 0.95, 0.0, 0.125, 0.012, BRASS)
    for key in ("+x", "-x"):
        side = blk[key]
        for j in range(int(round(H))):
            for (y0, y1) in ((-2.90, -1.06), (-0.94, 0.90)):
                side.recess(y0, y1, j + 0.09, j + 0.91, 0.06, None, 0.025)
            side.rivet_row(0.95, j + 0.0625, 0.95, j + 0.9375, 0.0, 0.125, 0.012, BRASS)
    return blk


def frame_rivets(F, W, H, dividers_u=(), dividers_v=()):
    F.rivet_rect(0.045, W - 0.045, 0.045, H - 0.045, 0.0, 0.125, RV, BRASS)
    for (u, v0, v1) in dividers_u:
        F.rivet_row(u, v0, u, v1, 0.0, 0.125, RV, BRASS)
    for (v, u0, u1) in dividers_v:
        F.rivet_row(u0, v, u1, v, 0.0, 0.125, RV, BRASS)


def label(F, u, v, d, w=0.28, h=0.12):
    """Engraved brass bed label, riveted on."""
    F.plate(u - w / 2, u + w / 2, v - h / 2, v + h / 2, d, 0.012, BRASS, bolt_r=0.006, inset=0.02, kind="rivet",
            bolt_mat=BARE)
    for k in range(2):
        F.box(u - w / 2 + 0.05, u + w / 2 - 0.05 - 0.05 * k, v + 0.012 - 0.03 * k, v + 0.022 - 0.03 * k, d + 0.008,
              d + 0.0145, RUBBER, 0.001)


def front_1x1(blk, rng):
    """Quiet filler: board-and-batten panel and a bed label."""
    F = blk["+y"]
    F.recess(FR, 1 - FR, FR, 1 - FR, 0.075, None, 0.03)
    F.ribs(0.135, 0.865, 0.125, 0.875, -0.079, -0.045, 6, WHITE, width=0.086, ch=0.012)
    label(F, 0.5, 0.66, -0.045)
    frame_rivets(F, 1, 1)


def front_2x1(blk, rng):
    """Brass louvre vent and a root window: soil behind brass bars."""
    F = blk["+y"]
    F.recess(FR, 1.16, 0.12, 0.88, 0.16, RUBBER, 0.03)
    F.louvres(FR + 0.01, 1.15, 0.15, 0.85, -0.16, 6, BRASS, slat=0.10, t=0.016)
    F.box(0.605, 0.645, 0.12, 0.88, -0.162, -0.012, WHITE, 0.008)
    D = 0.15
    F.recess(1.25, 2 - FR, FR, 1 - FR, D, SOIL, 0.03)
    soil_bed(F, rng, 1.28, 1.88, 0.12, 0.88, -D, n=8, roots=4)
    F.grille(1.28, 1.88, 0.10, 0.90, -D, bars=4, mat=BRASS, r=0.013, vertical=True, top_d=-0.03)
    moss(F, rng, 1.42, 0.14, -D + 0.03, 0.08, 4)
    sprig(F, rng, 1.74, 0.16, -D, 5, 0.22, 0.05, FERN)
    frame_rivets(F, 2, 1, dividers_u=((1.205, 0.17, 0.83),))


def front_2x2_a(blk, rng):
    """Cold-frame door: a nine-pane sash over a soil bed, two panes gone, a grow light above."""
    F = blk["+y"]
    D = 0.16
    F.recess(0.10, 1.90, 0.10, 1.90, D, None, 0.04)
    F.recess(0.30, 1.70, 0.24, 1.60, D + 0.11, SOIL, 0.03)
    soil_bed(F, rng, 0.75, 1.68, 0.26, 0.62, -D - 0.11, n=9, roots=0)
    sash(F, 0.24, 1.76, 0.18, 1.66, 0.075, -D, -D + 0.07, 3, 3, broken={(0, 2)}, missing={(2, 0), (1, 0)})
    sprig(F, rng, 1.02, 0.30, -D - 0.10, 7, 0.42, 0.13, LUSH, spread=0.6)
    sprig(F, rng, 1.44, 0.30, -D - 0.10, 8, 0.50, 0.15, LUSH, spread=0.7)
    flower(F.b, rng, F.P(1.50, 0.52, -0.075), F.vec(0.2, 0.3, 1), 0.055, FWARM)
    flower(F.b, rng, F.P(1.16, 0.44, -0.085), F.vec(-0.3, 0.2, 1), 0.045, FWARM)
    for u in (0.55, 1.45):          # strap hinges on the top rail
        F.tube([(u - 0.075, 1.675, -D + 0.058), (u + 0.075, 1.675, -D + 0.058)], 0.021, BRASS, sides=10)
        F.box(u - 0.032, u + 0.032, 1.50, 1.69, -D + 0.06, -D + 0.083, BRASS, 0.004)
    F.handle(1.0, 0.218, -D + 0.064, length=0.26, vertical=False, mat=BRASS)
    F.light_strip(0.70, 1.30, 1.735, 1.815, -D, mat=PANEL, housing=BRASS)
    moss(F, rng, 0.2, 0.125, -D + 0.04, 0.07, 3)
    frame_rivets(F, 2, 2)


def front_2x2_b(blk, rng):
    """Planter face: boarded panel with a label, a root window, an irrigation trench."""
    F = blk["+y"]
    F.recess(0.10, 0.95, 1.05, 1.90, 0.065)
    F.ribs(0.15, 0.90, 1.09, 1.86, -0.069, -0.034, 6, WHITE, width=0.092, ch=0.012)
    label(F, 0.525, 1.66, -0.034, 0.30, 0.13)
    F.recess(1.05, 1.90, 1.05, 1.90, 0.21, SOIL, 0.03)
    soil_bed(F, rng, 1.08, 1.87, 1.08, 1.87, -0.21, n=10, roots=5)
    F.grille(1.08, 1.87, 1.07, 1.88, -0.21, bars=4, mat=BRASS, r=0.014, vertical=False, top_d=-0.03)
    sprig(F, rng, 1.30, 1.10, -0.21, 6, 0.30, 0.06, FERN)
    moss(F, rng, 1.66, 1.085, -0.15, 0.09, 5)
    D = 0.19
    F.recess(0.10, 1.90, 0.10, 0.95, D, None, 0.035)
    for v, flg, mat in ((0.34, (0.3, 0.72), BRASS), (0.68, (0.5,), STEEL)):
        F.pipe_run((0.30, v), (1.70, v), -D + 0.085, 0.058, mat, floor_d=-D, flanges=flg, clamps=(0.14, 0.86),
                   collar_mat=BRASS, flange_mat=BRASS)
    F.wheel(1.36, 0.68, -D + 0.085 + 0.045, R=0.10, stem=0.04, mat=BRASS)
    moss(F, rng, 0.62, 0.13, -D + 0.05, 0.10, 6)
    frame_rivets(F, 2, 2, dividers_v=((1.0, 0.17, 1.83),), dividers_u=((1.0, 1.10, 1.85),))


def front_4x1(blk, rng):
    """Seed-drawer wall: sixteen drawers with brass pulls and label holders; two stand open, one
    is gone and a fern has moved in."""
    F = blk["+y"]
    D = 0.115
    F.recess(0.10, 3.90, 0.10, 0.90, D, None, 0.03)
    cols, rows = 8, 2
    cw, chh = 3.74 / cols, 0.74 / rows
    gone = {(5, 1)}
    out = {(2, 0): 0.05, (6, 1): 0.028, (0, 1): 0.012}
    for i in range(cols):
        for j in range(rows):
            u0, v0 = 0.13 + i * cw + 0.012, 0.13 + j * chh + 0.012
            u1, v1 = u0 + cw - 0.024, v0 + chh - 0.024
            uc, vc = (u0 + u1) / 2, (v0 + v1) / 2
            if (i, j) in gone:
                F.recess(u0, u1, v0, v1, D + 0.13, RUBBER, 0.02)
                sprig(F, rng, uc - 0.04, v0 + 0.02, -D - 0.12, 8, 0.30, 0.055, FERN, spread=0.9)
                moss(F, rng, uc + 0.06, v0 + 0.02, -D - 0.07, 0.07, 4)
                continue
            dz = -D + 0.045 + out.get((i, j), 0.0)
            F.box(u0, u1, v0, v1, -D - 0.004, dz, WHITE, 0.012)
            F.box(uc - 0.065, uc + 0.065, vc - 0.105, vc - 0.07, dz - 0.004, dz + 0.022, BRASS, 0.009)
            F.box(uc - 0.075, uc + 0.075, vc - 0.01, vc + 0.075, dz - 0.004, dz + 0.007, BRASS, 0.003)
            F.box(uc - 0.058, uc + 0.058, vc + 0.004, vc + 0.061, dz + 0.003, dz + 0.0095, WHITE, 0.0015)
    frame_rivets(F, 4, 1)


def front_4x2_a(blk, rng):
    """Glazed cold frame: three sashes over a soil bed. The middle one has lost its lower panes
    and the bed is growing out of it. A brass drip line below, a grow light above."""
    F = blk["+y"]
    D = 0.25
    F.recess(0.14, 3.86, 0.30, 1.72, D, SOIL, 0.04)
    soil_bed(F, rng, 1.42, 2.60, 0.36, 0.62, -D, n=14, roots=0)
    soil_bed(F, rng, 3.25, 3.80, 1.15, 1.60, -D, n=5, roots=2)
    d0, d1 = -0.135, -0.062
    specs = (((0.15, 1.38), {(1, 2)}, set()),
             ((1.386, 2.614), {(0, 1)}, {(0, 0), (1, 0), (1, 1)}),
             ((2.62, 3.85), set(), {(1, 2)}))
    for (ua, ub), broken, missing in specs:
        sash(F, ua, ub, 0.31, 1.71, 0.07, d0, d1, 2, 3, broken=broken, missing=missing)
        for u in (ua + 0.28, ub - 0.28):
            F.tube([(u - 0.07, 1.722, d1 - 0.012), (u + 0.07, 1.722, d1 - 0.012)], 0.019, BRASS, sides=10)
            F.box(u - 0.03, u + 0.03, 1.58, 1.73, d1 - 0.012, d1 + 0.012, BRASS, 0.004)
    # the bed, seen through the missing panes
    for (u, n, ll) in ((1.60, 8, 0.62), (1.95, 7, 0.50), (2.30, 9, 0.70), (2.48, 6, 0.46)):
        sprig(F, rng, u, 0.38, -D + 0.01, n, ll, 0.16, LUSH, spread=0.55)
    for (u, v, r) in ((1.72, 0.70, 0.06), (2.38, 0.86, 0.065), (2.12, 0.60, 0.05), (2.52, 0.62, 0.05)):
        flower(F.b, rng, F.P(u, v, -0.09), F.vec(rng.uniform(-0.3, 0.3), 0.25, 1), r, FWARM)
    sprig(F, rng, 3.45, 1.30, -D + 0.01, 6, 0.30, 0.07, FERN, spread=0.9)
    moss(F, rng, 2.05, 0.335, -D + 0.05, 0.11, 7)
    moss(F, rng, 0.45, 0.33, -0.10, 0.06, 3)
    # plinth strip with a drip line, head strip with the light
    F.recess(0.14, 3.86, 0.10, 0.24, 0.05, None, 0.02)
    F.tube([(0.12, 0.17, -0.022), (3.88, 0.17, -0.022)], 0.022, BRASS, sides=10)
    for u in (0.5, 1.5, 2.5, 3.5):
        F.box(u - 0.02, u + 0.02, 0.135, 0.205, -0.054, -0.012, BARE, 0.004)
        F.lathe([(0.0, 0.0), (0.012, 0.0), (0.016, 0.03), (0.0, 0.034)], u + 0.25, 0.17, -0.03, BRASS, 8)
    F.recess(0.14, 3.86, 1.78, 1.90, 0.035, None, 0.02)
    F.light_strip(1.40, 2.60, 1.80, 1.88, -0.035, mat=PANEL, housing=BRASS)
    frame_rivets(F, 4, 2)


def front_4x2_b(blk, rng):
    """Pump cabinet: a louvred door with a gauge, and a strapped steel pressure tank in a deep bay."""
    F = blk["+y"]
    F.recess(0.12, 1.40, 0.12, 1.88, 0.09, None, 0.03)
    F.hatch_rect(0.22, 1.30, 0.20, 1.80, -0.09, WHITE)
    F.louvres(0.38, 1.14, 1.22, 1.64, -0.048, 6, BRASS, slat=0.058, t=0.012, top_d=-0.004)
    F.gauge(0.76, 0.86, -0.048, 0.105)
    label(F, 0.76, 0.52, -0.048, 0.30, 0.12)
    D = 0.36
    F.recess(1.56, 3.86, 0.30, 1.70, D, None, 0.05)
    R, zc, dc, L, u0 = 0.42, 1.02, -D - 0.10, 1.86, 1.78
    ax = F.vec(1, 0)
    prof = [(0.0, 0.0), (R * 0.45, 0.03), (R * 0.80, 0.10), (R * 0.96, 0.19), (R, 0.27), (R, L - 0.27), (R * 0.96, L - 0.19),
            (R * 0.80, L - 0.10), (R * 0.45, L - 0.03), (0.0, L)]
    hard.lathe(F.b, prof, F.P(u0, zc, dc), ax, STEEL, 48, ref=F.N)
    for u in (2.20, 2.71, 3.22):
        hard.ring(F.b, F.P(u - 0.045, zc, dc), ax, R - 0.01, R + 0.016, 0.09, BRASS, seg=48, ch=0.006, ref=F.N)
        for k in range(-3, 4):
            a = math.radians(90 + k * 17)
            hard.rivet(F.b, F.P(u, zc + (R + 0.016) * math.cos(a), dc + (R + 0.016) * math.sin(a)),
                       F.vec(0, math.cos(a), math.sin(a)), 0.012, BARE)
    hard.lathe(F.b, [(0, -0.05), (0.14, -0.05), (0.14, 0.012), (0.125, 0.026), (0, 0.03)], F.P(2.455, zc, dc + R), F.N,
               BRASS, 24, ref=F.U)
    hard.bolt_circle(F.b, F.P(2.455, zc, dc + R + 0.012), F.N, 0.108, 8, 0.010, BARE)
    for u in (2.0, 3.45):
        F.tube([(u, zc + 0.30, dc + 0.2), (u, zc + 0.30, -0.125), (u, zc + 0.34, -0.10), (u, zc + 0.40, -0.09),
                (u, 1.74, -0.09)], 0.045, BRASS, sides=14)
        hard.flange(F.b, F.P(u, 1.53, -0.09), F.vec(0, 1), 0.045, BRASS, width=0.03, t=0.03, bolts=6, bolt_mat=BARE, ref=F.N)
    hard.handwheel(F.b, F.P(3.45, 1.56, -0.09 + 0.04), F.N, 0.085, 0.03, BRASS, ref=F.U)
    # sight glass on the tank's end: the one cyan light of the garden's plumbing
    F.tube([(1.70, 0.74, -0.17), (1.70, 1.32, -0.17)], 0.022, LINE, sides=10)
    for v in (0.72, 1.34):
        F.box(1.665, 1.735, v - 0.035, v + 0.035, -0.21, -0.13, BRASS, 0.008)
        F.tube([(1.70, v, -0.17), (1.80, v, -0.24), (1.86, v, -0.36)], 0.014, BRASS, sides=8)
    for u in (2.20, 3.22):
        F.box(u - 0.07, u + 0.07, 0.30, 0.60, -D - 0.004, -D + 0.14, WHITE, 0.012)
    moss(F, rng, 2.72, 0.345, -D + 0.07, 0.12, 7)
    sprig(F, rng, 3.62, 0.34, -D + 0.02, 7, 0.34, 0.06, FERN, spread=0.8)
    F.recess(1.56, 3.86, 1.76, 1.90, 0.035, None, 0.02)
    F.recess(1.56, 3.86, 0.10, 0.24, 0.035, None, 0.02)
    F.light_strip(2.31, 3.11, 1.795, 1.865, -0.035, mat=PANEL, housing=BRASS)
    frame_rivets(F, 4, 2, dividers_u=((1.48, 0.17, 1.83),))


FRONTS = {
    "gh_hull_block_1x1": (1, 1, front_1x1, "Quiet filler: board-and-batten panel with a brass bed label."),
    "gh_hull_block_2x1": (2, 1, front_2x1, "Brass louvre vent and a root window: soil, roots and a fern behind brass bars."),
    "gh_hull_block_2x2_a": (2, 2, front_2x2_a, "Cold-frame door: nine-pane frosted sash over a soil bed, two panes gone "
                                               "with leaves and flowers coming through, Light_Panel strip above."),
    "gh_hull_block_2x2_b": (2, 2, front_2x2_b, "Planter face: boarded panel with label, root window behind brass bars, "
                                               "trench with a brass and a steel irrigation pipe."),
    "gh_hull_block_4x1": (4, 1, front_4x1, "Seed-drawer wall: sixteen drawers with brass pulls and label holders, "
                                           "three ajar, one gone with a fern in the hole."),
    "gh_hull_block_4x2_a": (4, 2, front_4x2_a, "Glazed cold frame: three six-pane sashes over a soil bed, the middle "
                                               "one overgrown through its missing panes, brass drip line, Light_Panel strip."),
    "gh_hull_block_4x2_b": (4, 2, front_4x2_b, "Pump cabinet: louvred white door with a gauge, strapped steel pressure "
                                               "tank in a 0.36 m bay with brass feeds, an Emissive_Line sight glass "
                                               "and a Light_Panel strip."),
}


def build_block(name):
    W, H, fn, note = FRONTS[name]
    b = builder(name)
    blk = base_block(b, W, H)
    fn(blk, random.Random(sum(ord(c) for c in name)))
    blk.build()
    return core.finalize(b, sharp_angle=50.0)


def build_top_trim(name="gh_hull_top_trim_1"):
    """1 m of white slatted walkway for the front half of a block top: x 0..1, y -1..1, deck at
    z = 0.10, brass kick plate and a low toe rail along the front (same numbers as hull_top_trim_1)."""
    b = builder(name)
    H = 0.10
    ya, yb = -1.0, 1.0
    hard.cbox(b, (0, yb - 0.05, 0), (1, yb, H + 0.035), BRASS, 0.01)
    hard.cbox(b, (0, ya, 0), (1, ya + 0.05, H), WHITE, 0.01)
    for x0 in (0.0, 0.955):
        hard.cbox(b, (x0, ya + 0.045, 0.0), (x0 + 0.045, yb - 0.045, H - 0.034), WHITE, 0.008)
    hard.cbox(b, (0.48, ya + 0.045, 0.0), (0.52, yb - 0.045, H - 0.036), WHITE, 0.006)
    for i in range(8):               # slats across the walkway, 12.5 cm pitch so the tiling never shows
        hard.cbox(b, (i * 0.125 + 0.011, ya + 0.052, H - 0.03), (i * 0.125 + 0.114, yb - 0.052, H), WHITE, 0.007)
    for x in (0.0625 + 0.125 * k for k in range(8)):
        hard.rivet(b, (x, yb, H * 0.5), (0, 1, 0), 0.012, BARE)
        hard.rivet(b, (x, yb - 0.025, H + 0.035), (0, 0, 1), 0.009, BARE)
    hard.lathe(b, [(0, 0), (0.030, 0), (0.030, 0.012), (0.019, 0.02), (0.019, 0.135), (0.026, 0.142), (0.026, 0.165),
                   (0.019, 0.172), (0, 0.172)], (0.06, yb - 0.025, H + 0.03), (0, 0, 1), BRASS, 12)
    b.tube([(0.0, yb - 0.025, H + 0.19), (1.0, yb - 0.025, H + 0.19)], 0.014, WHITE, sides=10)
    return core.finalize(b, sharp_angle=50.0)


def build_edge_cap(name, sgn=1):
    """Pilaster for an exposed block side (contact plane x = 0): white steel with two glazed
    strips behind glazing-bar ribs, brass clamp feet. Same box as hull_edge_cap."""
    b = builder(name)
    T = 0.16
    blk = Block(b, (0, Y0, 0), (T, Y1, 1), mat=WHITE, ch=0.015)
    F = blk["+y"]
    F.recess(0.035, T - 0.035, 0.10, 0.90, 0.03, FROST, 0.02)
    S = blk["+x"]
    for (y0, y1) in ((-2.90, -1.06), (-0.94, 0.90)):
        S.recess(y0, y1, 0.10, 0.90, 0.05, FROST, 0.03)
    S.ribs(-0.90, 0.86, 0.105, 0.895, -0.054, -0.006, 5, WHITE, width=0.05, ch=0.012)
    S.ribs(-2.86, -1.10, 0.105, 0.895, -0.054, -0.006, 5, WHITE, width=0.05, ch=0.012)
    S.rivet_row(0.95, 0.0625, 0.95, 0.9375, 0.0, 0.125, 0.013, BRASS)
    for v in (0.05, 0.95):
        F.rivet(T / 2, v, 0.0, 0.013, BRASS)
    blk.edge_mat[("+y", "+x")] = BRASS
    blk.build()
    for z0 in (0.0, 0.94):
        hard.cbox(b, (T - 0.004, 0.55, z0), (T + 0.03, 0.97, z0 + 0.06), BRASS, 0.008)
    if sgn < 0:
        for v in b.bm.verts:
            v.co.x = -v.co.x
        bmesh.ops.reverse_faces(b.bm, faces=b.bm.faces[:])
    return core.finalize(b, sharp_angle=50.0)


# ----------------------------------------------------------------------------------------------
# 2. Walkways
# ----------------------------------------------------------------------------------------------
def lug(b, x, y):
    """Hanger lug with an eye (same place and size as on platform_grate_*)."""
    out = hard.round_poly([(-0.07, -0.02), (0.07, -0.02), (0.07, 0.085), (0.035, 0.15), (-0.035, 0.15), (-0.07, 0.085)],
                          [0.004, 0.004, 0.02, 0.03, 0.03, 0.02], seg=4)
    hard.plate(b, out, 0.024, BRASS, m=Matrix.Translation((x, y + 0.012, 0)) @ XZ, holes=[hard.circle(0.024, 16, 0, 0.095)],
               ch=0.004)
    hard.cbox(b, (x - 0.09, y - 0.04, -0.004), (x + 0.09, y + 0.04, 0.014), BRASS, 0.005)
    for sx in (-1, 1):
        hard.bolt(b, (x + sx * 0.062, y, 0.014), (0, 0, 1), 0.009, BARE)


def bracket(b, xc, y, span=0.30):
    """Brass station-canopy bracket in the XZ plane: a drop with a ball finial and two arcs."""
    zt, zb = -0.175, -0.262
    hard.lathe(b, [(0, 0), (0.022, 0), (0.022, 0.05), (0.014, 0.06), (0.014, 0.075), (0.03, 0.09), (0.036, 0.105),
                   (0.03, 0.12), (0.0, 0.125)], (xc, y, zt), (0, 0, -1), BRASS, 12)
    for s in (-1, 1):
        pts = []
        for k in range(9):
            a = math.pi / 2 * k / 8
            pts.append((xc + s * (span - span * math.sin(a)), y, zt + 0.004 - (zt - zb) * (1 - math.cos(a))))
        b.tube(pts, 0.013, BRASS, sides=8)
        ring_xz(b, (xc + s * span * 0.42, y, zt - 0.03), 0.026, 0.008)
        hard.cbox(b, (xc + s * span - 0.03, y - 0.025, zt - 0.004), (xc + s * span + 0.03, y + 0.025, zt + 0.012), BRASS, 0.004)


def ring_xz(b, c, r, tr, mat=BRASS, n=14):
    pts = [V((c[0] + r * math.cos(2 * math.pi * k / n), c[1], c[2] + r * math.sin(2 * math.pi * k / n))) for k in range(n)]
    b.tube(pts + [pts[0]], tr, mat, sides=6, caps=False)


def build_walk(W):
    """Garden walkway W m wide: white slats across, white fascia beams with brass rivets, brass
    brackets with ball finials underneath, a brass irrigation line with drippers."""
    name = "gh_platform_grate_%d" % W
    b = builder(name)
    for sy in (1, -1):
        y0, y1 = sorted((sy * 0.945, sy * 1.0))
        hard.cbox(b, (0, y0, -0.17), (W, y1, 0.0), WHITE, 0.008)
        ya, yb = sorted((sy * 0.90, sy * 0.99))
        hard.cbox(b, (0.004, ya, -0.20), (W - 0.004, yb, -0.165), WHITE, 0.007)
        n = int(round(W / 0.125))
        for i in range(n):
            hard.rivet(b, ((i + 0.5) * W / n, sy * 1.0, -0.045), (0, sy, 0), 0.011, BRASS)
        for i in range(int(W)):
            bracket(b, i + 0.5, sy * 0.955)
    n = W * 8
    for i in range(n):
        hard.cbox(b, (i * 0.125 + 0.011, -0.943, -0.032), (i * 0.125 + 0.114, 0.943, 0.0), WHITE, 0.007)
    k = int(round(W / 0.5))
    for i in range(k + 1):
        x = lerp(0.045, W - 0.045, i / k)
        hard.cbox(b, (x - 0.025, -0.94, -0.16), (x + 0.025, 0.94, -0.036), WHITE, 0.006)
    b.tube([(0.03, 0.62, -0.215), (W - 0.03, 0.62, -0.215)], 0.03, BRASS, sides=12)
    for i in range(k + 1):
        x = lerp(0.045, W - 0.045, i / k)
        hard.cbox(b, (x - 0.02, 0.575, -0.222), (x + 0.02, 0.665, -0.155), BARE, 0.004)
    for i in range(W * 2):           # drippers
        hard.lathe(b, [(0, 0), (0.012, 0), (0.017, 0.035), (0.008, 0.05), (0, 0.05)], (i * 0.5 + 0.25, 0.62, -0.24),
                   (0, 0, -1), BRASS, 8)
    for x in (0.14, W - 0.14):
        for y in (0.95, -0.95):
            lug(b, x, y)
    return core.finalize(b, sharp_angle=50.0)


# ----------------------------------------------------------------------------------------------
# 3. Lamp
# ----------------------------------------------------------------------------------------------
def frustum(b, x0, y0, z0, x1, y1, z1, mat, c=(0, 0)):
    """Rectangular hood: half sizes (x0, y0) at z0 and (x1, y1) at z1."""
    pts = [(c[0] + sx * hx, c[1] + sy * hy, z) for (hx, hy, z) in ((x0, y0, z0), (x1, y1, z1))
           for (sx, sy) in ((-1, -1), (1, -1), (1, 1), (-1, 1))]
    vs = b.verts(pts)
    faces = [b.face([vs[i] for i in q], mat) for q in ((3, 2, 1, 0), (4, 5, 6, 7), (0, 1, 5, 4), (1, 2, 6, 5),
                                                         (2, 3, 7, 6), (3, 0, 4, 7))]
    hard.orient(b, faces)
    b.sharpen(faces)
    b.uv_box(faces)
    return faces


def build_lamp():
    """Grow lamp: slender white post on a brass foot, a brass yoke carrying a white trough
    reflector with two glowing tubes (Emissive_Lamp) under it. Light at (0, 0, 2.24)."""
    b = builder("gh_lamp_post")
    up = V((0, 0, 1))
    hard.lathe(b, [(0, 0), (0.19, 0), (0.19, 0.02), (0.17, 0.034), (0.085, 0.034), (0.066, 0.06), (0.066, 0.20),
                   (0.05, 0.235), (0.044, 0.27)], (0, 0, 0), up, BRASS, 28)
    hard.bolt_circle(b, (0, 0, 0.034), up, 0.135, 6, 0.014, BARE)
    hard.lathe(b, [(0.044, 0.27), (0.038, 1.02), (0.05, 1.035), (0.05, 1.075), (0.037, 1.09), (0.031, 1.86), (0.031, 1.90)],
               (0, 0, 0), up, WHITE, 20)
    hard.lathe(b, [(0.031, 1.90), (0.05, 1.91), (0.056, 1.935), (0.05, 1.96), (0.03, 1.975), (0.0, 1.98)], (0, 0, 0), up,
               BRASS, 20)
    # a tap and a hose hook on the post: it waters as well as lights
    b.tube([(0, 0.03, 0.62), (0, 0.10, 0.62), (0, 0.125, 0.60), (0, 0.13, 0.56)], 0.014, BRASS, sides=8)
    hard.handwheel(b, (0, 0.085, 0.632), (0, 0, 1), 0.034, 0.03, BRASS, spokes=4)
    # yoke
    for s in (-1, 1):
        pts = [(0, 0, 1.945), (s * 0.09, 0, 1.975), (s * 0.20, 0, 2.05), (s * 0.262, 0, 2.17), (s * 0.268, 0, 2.345)]
        b.tube(core.catmull(pts, 5), 0.013, BRASS, sides=8)
        hard.lathe(b, [(0, 0), (0.026, 0), (0.026, 0.012), (0.012, 0.021), (0, 0.021)], (s * 0.268, 0, 2.345), (s, 0, 0),
                   BRASS, 10)
    # reflector hood: white outside, vents, brass ridge and finial
    frustum(b, 0.262, 0.185, 2.292, 0.20, 0.075, 2.40, WHITE)
    hard.cbox(b, (-0.265, -0.188, 2.275), (0.265, 0.188, 2.296), BRASS, 0.006)
    hard.cbox(b, (-0.17, -0.045, 2.396), (0.17, 0.045, 2.428), BRASS, 0.008)
    for x in (-0.11, 0.0, 0.11):
        hard.cbox(b, (x - 0.035, -0.06, 2.424), (x + 0.035, 0.06, 2.438), WHITE, 0.004)
    hard.lathe(b, [(0.018, 0.0), (0.018, 0.03), (0.03, 0.045), (0.022, 0.062), (0.009, 0.07), (0.009, 0.092), (0.0, 0.106)],
               (0, 0, 2.434), up, BRASS, 12)
    # tubes
    for y in (-0.078, 0.078):
        b.tube([(-0.205, y, 2.245), (0.205, y, 2.245)], 0.034, LAMP, sides=14)
        for s in (-1, 1):
            hard.cyl(b, (s * 0.20, y, 2.245), (s * 0.245, y, 2.245), 0.04, BRASS, 12, ch=0.005)
            hard.cbox(b, (s * 0.225 - 0.012, y - 0.012, 2.25), (s * 0.225 + 0.012, y + 0.012, 2.30), BRASS, 0.003)
    return core.finalize(b, sharp_angle=50.0), {"light": [0.0, 0.0, 2.24]}


# ----------------------------------------------------------------------------------------------
JOBS = []


def job(name, fn, category, origin, notes, shot=None, **extra):
    JOBS.append((name, fn, category, origin, notes, shot or {}, extra))


T_ORIGIN = "lower-left corner on the gameplay plane: x = 0 (left), y = 0, z = 0 (bottom)"
for _n, (_W, _H, _fn, _note) in FRONTS.items():
    job(_n, (lambda n=_n: build_block(n)), "tile", T_ORIGIN,
        _note + " White steel box with a brass nosing on the walkable front edge and paving slabs set in the top. "
        "Spans y -3..+1; rivets stand up to 1 cm proud of the nominal box. Counterpart of %s." % _n[3:],
        dict(day_az=58, day_el=24, lens=60), tile_size_m=[_W, 4, _H], grid_cells=[_W, _H])
job("gh_hull_top_trim_1", build_top_trim, "tile", "x = 0 (left end), y = 0 (gameplay plane), z = 0 (sits on the block top)",
    "White slatted walkway edge, 1 m wide, covers y -1..+1, deck 0.10 m above the block top, brass kick plate and a "
    "low white toe rail on one brass stanchion (at the x = 0 end) along the front. Tiles in X.",
    dict(day_az=58, day_el=28, lens=60), tile_size_m=[1, 2, 0.1], deck_height_m=0.10)
for _n, _s in (("gh_hull_edge_cap", 1), ("gh_hull_edge_cap_l", -1)):
    job(_n, (lambda n=_n, s=_s: build_edge_cap(n, s)), "tile", "contact plane x = 0 against the block side, y = 0, z = 0 (bottom)",
        "Glazed pilaster for an exposed %s block side: 0.16 m thick, 1 m tall, y -3..+1, stack in Z. Frosted strips "
        "behind white glazing-bar ribs, brass clamp feet." % ("+X (right)" if _s > 0 else "-X (left)"),
        dict(day_az=35 if _s > 0 else 145, day_el=20, lens=60), tile_size_m=[0.16, 4, 1])
for _W in (2, 3, 4):
    job("gh_platform_grate_%d" % _W, (lambda w=_W: build_walk(w)), "platform",
        "left end of the walk surface on the gameplay plane (top is z = 0)",
        "Garden walkway %d m wide, 2 m deep (y -1..+1), 0.3 m below z = 0: white slats, white fascia beams with brass "
        "rivets, brass brackets with ball finials, brass irrigation line with drippers underneath. Brass hanger lugs "
        "with 48 mm eyes at the four corners rise to z = +0.15 (same points as platform_grate_%d)." % (_W, _W),
        dict(day_az=58, day_el=22, lens=60), tile_size_m=[_W, 2, 0.3],
        attach={"hanger_eyes": [[0.14, 0.95, 0.095], [_W - 0.14, 0.95, 0.095], [0.14, -0.95, 0.095],
                                [_W - 0.14, -0.95, 0.095]]})
job("gh_lamp_post", build_lamp, "lamp", "bottom center",
    "Grow lamp, 2.54 m: slender white post on a bolted brass foot with a tap, brass yoke, white trough reflector "
    "with a brass rim and ridge, two glowing tubes (Emissive_Lamp) under it. Same footprint and light point as lamp_post.",
    dict(day_az=62, day_el=8, lens=70))


def place(obj, x, z, y=0.0, rot_z=0.0):
    o = bpy.data.objects.new(obj.name + "_i", obj.data)
    o.location = core.scene_pos((x, y, z))
    o.rotation_euler = (0, 0, -rot_z)
    bpy.context.scene.collection.objects.link(o)
    return o


def main():
    args = core.parse_args()
    core.reset_scene()
    built = {}
    shots = []
    need_all = (not args.only) or any(n.startswith("gh_assembly") for n in args.only)
    for name, fn, category, origin, notes, shot, extra in JOBS:
        if not (need_all or core.wanted(args, name)):
            continue
        res = fn()
        obj, more = res if isinstance(res, tuple) else (res, {})
        built[name] = obj
        if core.wanted(args, name):
            kw = dict(extra)
            kw.update(more)
            core.ship(obj, args, category, origin, notes, **kw)
            shots.append((obj, name, shot))
    for obj, name, shot in shots:
        kw = dict(day_az=55, day_el=14, lens=60, day_exposure=-0.6)
        kw.update(shot)
        preview.shots(obj, args, name, lit=False, **kw)
    if need_all and not args.no_preview:
        assembly(args, built)


def assembly(args, built):
    P = lambda n, x, z, y=0.0, r=0.0: place(built[n], x, z, y, r)   # noqa: E731
    if not args.only or "gh_assembly_tiles" in args.only:
        # tiling check: a wall made of every block, with trims, caps, a walkway and a lamp
        objs = [P("gh_hull_block_4x2_a", 0, 0), P("gh_hull_block_2x2_a", 4, 0), P("gh_hull_block_4x2_b", 6, 0),
                P("gh_hull_block_2x2_b", 0, 2), P("gh_hull_block_2x1", 2, 2), P("gh_hull_block_1x1", 2, 3),
                P("gh_hull_block_1x1", 3, 3), P("gh_hull_block_4x1", 4, 2), P("gh_hull_block_2x1", 8, 2),
                P("gh_hull_block_1x1", 4, 3), P("gh_hull_block_2x1", 5, 3)]
        objs += [P("gh_hull_top_trim_1", x, 4) for x in (0, 1, 2, 3, 4, 5, 6)] + [P("gh_hull_top_trim_1", x, 3) for x in (7, 8, 9)]
        objs += [P("gh_hull_edge_cap", 10, z) for z in (0, 1, 2)]
        objs += [P("gh_hull_edge_cap_l", 0, z) for z in (0, 1, 2, 3)]
        objs += [P("gh_platform_grate_3", 6.6, 5.6), P("gh_lamp_post", 1.5, 4.1, -0.3)]
        preview.shots(objs, args, "gh_assembly_tiles", lit=False, day_az=70, day_el=16, lens=50, day_exposure=-0.6)
        for o in objs:
            bpy.data.objects.remove(o)


if __name__ == "__main__":
    main()
