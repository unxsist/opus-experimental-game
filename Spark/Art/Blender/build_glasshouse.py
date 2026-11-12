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


_SPIN = [0.0]


def ellipsoid(b, c, rad, mat, seg=10, rings=6, shade=None, lump=0.0, seed=0.0):
    mark = len(b.bm.verts)
    _SPIN[0] += 2.39996                 # every blob is turned differently: stacked ones never share a plane
    cs, sn = math.cos(_SPIN[0]), math.sin(_SPIN[0])
    tilt = Matrix.Rotation(0.35 * math.sin(_SPIN[0] * 1.37), 3, "X")
    faces = hard.sphere(b, (0, 0, 0), 1.0, mat, seg, rings)
    c = V(c)
    rad = V((rad, rad, rad)) if isinstance(rad, (int, float)) else V(rad)
    off = V((seed, seed * 0.7, seed * 1.3))

    def fn(co):
        k = 1.0 + (lump * noise.noise(co * 1.7 + off) if lump else 0.0)
        co = tilt @ V((co.x * cs - co.y * sn, co.x * sn + co.y * cs, co.z))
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
        ellipsoid(b, c, rad * core_k, core_mat or mat, 9, 6, shade=0.46, lump=0.3, seed=rng.uniform(0, 50))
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
        sh = 0.6 + 0.28 * max(0.0, dr.z) + rng.uniform(0, 0.12)
        leaf(b, p, d, dr * 0.5 + Z, ll * rng.uniform(0.75, 1.2), lw * rng.uniform(0.8, 1.15), mat,
             droop=rng.uniform(0.12, 0.4), seg=seg, shade=(sh * 0.8, 1.0))


def creeper(b, rng, pts, r0, r1, gap, ll, lw, mat=LUSH, out=Y, flowers=None, fl_p=0.0, sides=5, smooth=5, hang=0.4,
            out_k=(0.15, 0.45)):
    """A climbing stem through pts with leaves both sides, faces turned toward `out`
    (a vector, or a callable point -> vector). Returns the leaf nodes."""
    pts = core.catmull([V(p) for p in pts], smooth) if smooth else [V(p) for p in pts]
    n = len(pts)
    stem(b, pts, r0, r1, VINE, sides=sides, shade=(0.7, 1.0))
    total = core.polyline_length(pts)
    rs = core.resample(pts, max(3, int(total / gap)))
    for i, p in enumerate(rs):
        if i == 0 or rng.random() < 0.1:
            continue
        o = (out(p) if callable(out) else V(out)).normalized()
        t = (rs[min(i + 1, len(rs) - 1)] - rs[max(i - 1, 0)]).normalized()
        side = t.cross(o)
        if side.length < 1e-4:
            side = core.any_perp(o)
        side = side.normalized() * (1 if (i + (rng.random() < 0.25)) % 2 else -1)
        for twin in range(2 if rng.random() < 0.3 else 1):
            sd = side if not twin else -side
            d = (sd * rng.uniform(0.5, 1.0) + o * rng.uniform(*out_k) - Z * rng.uniform(hang * 0.3, hang * 1.5) +
                 t * rng.uniform(-0.45, 0.45)).normalized()
            leaf(b, p, d, o + Z * 0.5, ll * rng.uniform(0.55, 1.25) * (0.7 if twin else 1.0), lw * rng.uniform(0.75, 1.15), mat,
                 droop=rng.uniform(0.12, 0.4), shade=(rng.uniform(0.58, 0.8), 1.0))
        if flowers and rng.random() < fl_p:
            bloom(b, p + o * (ll * 0.25) + side * (ll * 0.3) - Z * (ll * 0.2), ll * rng.uniform(0.2, 0.3), flowers,
                  shade=rng.uniform(0.75, 1.0))
    return rs


def trim_foliage(b, lo=None, hi=None):
    """Delete foliage faces that leave the asset's box (lo/hi: per-axis limits or None), so
    leaves never move an origin or an outer dimension."""
    fol = {b.mats.index(m) for m in (LUSH, FERN, MOSS, VINE, FWARM, FCOOL) if m in b.mats}
    dead = []
    for f in b.bm.faces:
        if f.material_index not in fol:
            continue
        for v in f.verts:
            if any((lo is not None and lo[k] is not None and v.co[k] < lo[k]) or
                   (hi is not None and hi[k] is not None and v.co[k] > hi[k]) for k in range(3)):
                dead.append(f)
                break
    if dead:
        bmesh.ops.delete(b.bm, geom=dead, context="FACES")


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


def hangers(F, rng, u0, u1, v_top, d, n, L=0.3, mat=LUSH):
    """Short leafy strands hanging from the upper edge of a recess, inside it (+Y faces only)."""
    for _ in range(n):
        u = rng.uniform(u0, u1)
        ln = L * rng.uniform(0.45, 1.1)
        pts = [F.P(u + 0.02 * math.sin(i * 1.7 + u * 9), v_top + 0.012 - ln * i / 4, d + 0.006 * math.sin(i * 2.3 + u * 5)) for i in range(5)]
        creeper(F.b, rng, pts, 0.006, 0.003, 0.042, 0.075, 0.034, mat=mat, out=F.N, sides=4, smooth=2, hang=1.0, out_k=(0.0, 0.12))


def root_run(F, pts, r0=0.008):
    """A root along (u, v, d) points, tapering; keep d <= 0.003 so it stays within the tile's box."""
    pts = [F.P(*p) for p in pts]
    n = len(pts)
    F.b.tube(pts, [lerp(r0, r0 * 0.35, i / (n - 1)) for i in range(n)], VINE, sides=5)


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
        for (y0, y1) in ((-2.94, -2.04), (-1.96, -1.04), (-0.96, -0.12), (-0.04, 0.78)):
            for (x0, x1) in ((0.05, 0.48), (0.52, 0.95)):
                top.recess(i + x0, i + x1, y0, y1, 0.012, CONC, 0.012)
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
    hangers(F, rng, 1.32, 1.84, 0.9, -0.085, 4, 0.26)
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
    for (u, du, vend) in ((1.24, -0.10, 0.50), (1.52, 0.05, 0.62), (1.71, 0.08, 0.44)):     # roots leave the bed for the water
        root_run(F, [(u, 1.16, -0.19), (u + du * 0.1, 1.075, -0.19), (u + du * 0.2, 1.05, -0.012), (u + du * 0.3, 1.0, 0.002),
                     (u + du * 0.45, 0.955, 0.002), (u + du * 0.55, 0.93, -0.05), (u + du * 0.7, 0.90, -D + 0.012),
                     (u + du * 0.85, (0.90 + vend) / 2, -D + 0.012), (u + du, vend, -D + 0.01)], 0.009)
    hangers(F, rng, 0.2, 1.0, 0.945, -0.10, 4, 0.24)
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
    hangers(F, rng, 2.2, 3.3, 1.69, -0.06, 4, 0.2)
    hangers(F, rng, 3.55, 3.8, 1.69, -0.12, 3, 0.5)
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
# 4. Back wall
# ----------------------------------------------------------------------------------------------
SQ = [(1, 1), (-1, 1), (-1, -1), (1, -1)]


def build_wall():
    """Greenhouse wall, x 0..8, z 0..8, y -1.2..0: deep white posts, a panelled spandrel band with
    brass vents, a grid of tall frosted panes, an arched fanlight per bay, a brass irrigation
    line, climbers. Missing panes are real holes: the far pieces show through them."""
    b = builder("gh_bg_wall_panel_8x8")
    rng = random.Random(7)
    e = 0.004
    blk = Block(b, (e, -0.50, e), (8 - e, -0.06, 1.0), mat=WHITE, ch=0.03, bevel=0.06)
    blk.wall_mat = WHITE
    f = blk["+y"]
    for i in range(8):
        vent = i in (1, 6)
        f.recess(i + 0.14, i + 0.86, 0.16, 0.84, 0.12, RUBBER if vent else None, 0.05)
        if vent:
            f.louvres(i + 0.16, i + 0.84, 0.20, 0.80, -0.12, 5, BRASS, slat=0.13, t=0.03)
    blk.build()
    hard.cbox(b, (e, -0.58, 0.97), (8 - e, -0.02, 1.09), WHITE, 0.02)            # sill
    hard.cbox(b, (e, -0.50, 4.68), (8 - e, -0.03, 4.92), WHITE, 0.03)            # transom
    hard.cbox(b, (e, -0.55, 7.74), (8 - e, -0.015, 8 - e), WHITE, 0.03)          # head beam
    for (xa, xb, wa, wb) in ((0, 0.15, 2 * e, 0.054), (3.85, 4.15, 3.95, 4.05), (7.85, 8.0, 7.946, 8 - 2 * e)):
        hard.cbox(b, (xa, -0.14, 0), (xb, 0.0, 8), WHITE, 0.02)
        hard.cbox(b, (wa, -1.19, 2 * e), (wb, -0.145, 8 - 2 * e), WHITE, 0.015)
        hard.cbox(b, (xa, -1.2, 0), (xb, -1.1, 8), WHITE, 0.02)
    for x in (0.085, 3.925, 4.075, 7.915):
        hard.rivet_line(b, (x, 0, 0.3), (x, 0, 7.7), (0, 1, 0), 0.62, 0.034, BRASS)
    yg = -0.36
    bays = ((0.15, 3.85, {(1, 2), (4, 0), (5, 0)}, {(2, 1)}, {4}),
            (4.15, 7.85, {(0, 0), (1, 0), (3, 2)}, {(4, 1), (0, 1)}, {1}))
    for (xa, xb, missing, broken, gone) in bays:
        za, zb, nu, nv = 1.09, 4.68, 6, 3
        for i in range(1, nu):
            x = lerp(xa, xb, i / nu)
            hard.cbox(b, (x - 0.03, -0.44, za - 0.005), (x + 0.03, -0.30, zb + 0.005), WHITE, 0.012)
        for j in range(1, nv):
            z = lerp(za, zb, j / nv)
            hard.cbox(b, (xa - 0.01, -0.43, z - 0.025), (xb + 0.01, -0.31, z + 0.025), WHITE, 0.01)
        for i in range(nu):
            for j in range(nv):
                if (i, j) in missing:
                    continue
                x0, x1, z0, z1 = lerp(xa, xb, i / nu), lerp(xa, xb, (i + 1) / nu), lerp(za, zb, j / nv), lerp(za, zb, (j + 1) / nv)
                if (i, j) in broken:
                    w, h = x1 - x0, z1 - z0
                    gpane(b, [(x0, yg, z0), (x0 + 0.5 * w, yg, z0), (x0 + 0.2 * w, yg, z0 + 0.25 * h), (x0, yg, z0 + 0.45 * h)])
                    gpane(b, [(x1, yg, z1), (x1 - 0.45 * w, yg, z1), (x1 - 0.15 * w, yg, z1 - 0.2 * h), (x1, yg, z1 - 0.5 * h)])
                else:
                    gpane(b, [(x0, yg, z0), (x1, yg, z0), (x1, yg, z1), (x0, yg, z1)])
        # arched fanlight
        cx, zs, R, r0 = (xa + xb) / 2, 4.94, 1.72, 0.55
        hole = [(cx + R * math.cos(math.pi * k / 28), zs + R * math.sin(math.pi * k / 28)) for k in range(29)]
        hard.plate(b, [(xa - 0.01, 4.90), (xb + 0.01, 4.90), (xb + 0.01, 7.75), (xa - 0.01, 7.75)], 0.10, WHITE,
                   m=Matrix.Translation((0, -0.20, 0)) @ XZ, holes=[hole], ch=0.012)
        hard.arc_solid(b, [(R - 0.09, 0.14), (R + 0.08, 0.14), (R + 0.08, 0.27), (R - 0.09, 0.27)], (cx, 0, zs), (0, -1, 0),
                       0.0, math.pi, WHITE, seg=28, ref=X)
        hard.plate(b, [(cx - 0.10, zs + R - 0.14), (cx + 0.10, zs + R - 0.14), (cx + 0.17, zs + R + 0.24), (cx - 0.17, zs + R + 0.24)], 0.19, BRASS,
                   m=Matrix.Translation((0, -0.10, 0)) @ XZ, ch=0.02)
        P = lambda r, a: V((cx + r * math.cos(a), yg, zs + r * math.sin(a)))   # noqa: E731
        for k in range(1, 6):
            a = math.pi * k / 6
            bar(b, P(r0, a) + Y * 0.03, P(R + 0.03, a) + Y * 0.03, 0.06, WHITE, up=Y)
        b.tube([P(r0, math.pi * k / 16) + Y * 0.035 for k in range(17)], 0.04, WHITE, sides=6)
        hard.cyl(b, (cx, -0.40, zs), (cx, -0.24, zs), 0.2, BRASS, 20, ch=0.02)
        for k in range(6):
            a0, a1 = math.pi * k / 6, math.pi * (k + 1) / 6
            am = (a0 + a1) / 2
            if k not in gone:
                gpane(b, [P(r0, a0), P(R, a0), P(R, am), P(R, a1), P(r0, a1), P(r0, am)])
            gpane(b, [P(0, 0), P(r0, a0), P(r0, am), P(r0, a1)])
        for (ux, s) in ((xa + 0.42, 1), (xb - 0.42, -1)):       # round brass ventilators in the spandrels
            hard.ring(b, (ux, -0.215, 7.22), (0, 1, 0), 0.15, 0.27, 0.07, BRASS, seg=20, ch=0.015)
            hard.cyl(b, (ux, -0.22, 7.22), (ux, -0.18, 7.22), 0.16, RUBBER, 16)
            for k in range(3):
                a = math.pi * k / 3
                rod(b, (ux - 0.16 * math.cos(a), -0.165, 7.22 - 0.16 * math.sin(a)),
                    (ux + 0.16 * math.cos(a), -0.165, 7.22 + 0.16 * math.sin(a)), 0.018, BRASS, sides=5)
    # irrigation line under the transom with droppers
    b.tube([(0.0, -0.085, 4.52), (8.0, -0.085, 4.52)], 0.055, BRASS, sides=10, caps=False)
    for k in range(6):
        x = 0.77 + k * 1.233 + (0.3 if k >= 3 else 0)
        b.tube([(x, -0.085, 4.52), (x, -0.085, 4.36)], 0.022, BRASS, sides=6)
        hard.lathe(b, [(0, 0), (0.03, 0), (0.06, 0.07), (0.0, 0.09)], (x, -0.085, 4.37), (0, 0, -1), BRASS, 8)
        hard.cbox(b, (x - 0.05, -0.15, 4.50), (x + 0.05, -0.02, 4.54), BARE, 0.008)
    # climbers keep to the structure, so the tile repeats as a rhythm and not as a picture: a tall
    # one up the middle post, a short one at each seam post, a wisteria garland along the whole
    # transom (it joins up across tiles), sprays out of two of the holes
    kw = dict(gap=0.085, ll=0.36, lw=0.16, out=Y, out_k=(0.02, 0.2))

    def up_post(x, z0, z1, amp, r0, seed):
        n = max(4, int((z1 - z0) / 0.55))
        pts = [(x + amp * math.sin(seed + i * 1.9) * (0.4 + 0.6 * (i % 2)), -0.20 - 0.03 * (i % 2), lerp(z0, z1, i / n)) for i in range(n + 1)]
        return creeper(b, rng, pts, r0, 0.014, **kw)

    up_post(4.0, 0.55, 7.55, 0.2, 0.065, 0.3)
    up_post(3.88, 1.2, 5.3, 0.12, 0.04, 1.7)
    up_post(0.2, 0.55, 3.4, 0.12, 0.05, 2.2)
    up_post(7.84, 4.9, 7.7, 0.1, 0.04, 4.0)
    up_post(7.8, 0.6, 1.9, 0.1, 0.035, 5.1)
    pts = [(8.0 * i / 16, -0.17 - 0.03 * (i % 2), 4.63 + 0.07 * math.sin(i * 2.4)) for i in range(17)]
    pts[0] = (0.0, -0.18, 4.63)
    pts[-1] = (8.0, -0.18, 4.63)
    rs = creeper(b, rng, pts, 0.04, 0.035, 0.1, 0.3, 0.13, out=Y, out_k=(0.02, 0.15), smooth=3)
    for i, p in enumerate(rs[1:-1]):
        if rng.random() < 0.55 and 0.25 < p.x < 7.75:
            raceme(b, rng, p + V((0, 0.03, -0.1)), rng.uniform(0.35, 0.95), rng.uniform(0.085, 0.12), FCOOL, n=5)
    for (x, z) in ((5.05, 1.2), (2.6, 3.55)):
        for _ in range(9):
            d = V((rng.uniform(-0.9, 0.9), rng.uniform(0.25, 0.6), rng.uniform(0.2, 1.0)))
            leaf(b, (x, -0.4, z), d, Y + Z * 0.4, rng.uniform(0.35, 0.6), 0.16, LUSH, droop=rng.uniform(0.2, 0.5), shade=(0.5, 1.0))
    trim_foliage(b, lo=(0.0, None, 0.0), hi=(8.0, 0.025, 8.0))
    return core.finalize(b, sharp_angle=50.0)


# ----------------------------------------------------------------------------------------------
# 5. Far set pieces
# ----------------------------------------------------------------------------------------------
def rib(b, pts, w, d, up, mat=WHITE):
    """Rectangular rib along pts: half size w along `up`, d across it."""
    b.tube(pts, 1.0, mat, sides=4, profile=SQ, up=up, scale_xy=[(w, d)] * len(pts), smooth=False)


def palm_crown(b, rng, c, n, L, w, mat=LUSH, el=(15, 70)):
    """A crown of big arching fronds from one point."""
    c = V(c)
    for i in range(n):
        az = 2 * math.pi * (i + rng.uniform(-0.3, 0.3)) / n
        e = math.radians(rng.uniform(*el))
        d = V((math.cos(az) * math.cos(e), math.sin(az) * math.cos(e), math.sin(e)))
        sh = rng.uniform(0.45, 0.6)
        leaf(b, c, d, Z, L * rng.uniform(0.8, 1.15), w, mat, droop=rng.uniform(0.45, 0.8), seg=7, shade=(sh, 1.0), fold=0.3)


def build_dome():
    """Great glass dome on a drum, 26 m: sixteen bays, arched heads, a lantern with a brass
    finial, a tree that has grown out through the roof."""
    b = builder("gh_bg_a")
    rng = random.Random(11)
    R, nb = 9.0, 16
    hard.lathe(b, [(0, 0), (10.6, 0), (10.6, 0.5), (10.0, 0.6), (10.0, 1.3), (9.6, 1.5), (0, 1.5)], (0, 0, 0), Z, CONC, 32)
    levels = (1.5, 4.2, 6.9, 9.6)
    Rg = R - 0.18
    for k in range(nb):
        a = 2 * math.pi * k / nb
        ca, sa = math.cos(a), math.sin(a)
        bar(b, (R * ca, R * sa, 1.4), (R * ca, R * sa, 9.7), 0.55, WHITE)
        hard.sphere(b, (R * 1.07 * ca, R * 1.07 * sa, 10.75), 0.26, BRASS, 8, 5)
        # arched head between this column and the next
        a2 = 2 * math.pi * (k + 1) / nb
        p0, p1 = V((R * ca, R * sa, 6.9)), V((R * math.cos(a2), R * math.sin(a2), 6.9))
        mid, half = (p0 + p1) / 2, (p1 - p0).length / 2
        ax = (p1 - p0).normalized()
        arc = [mid + ax * (half * math.cos(t)) + Z * (2.3 * math.sin(t)) for t in [math.pi * i / 10 for i in range(11)]]
        rib(b, arc, 0.13, 0.13, V((ca, sa, 0)))
        for s in range(2):
            b0, b1 = 2 * math.pi * (k + s / 2) / nb, 2 * math.pi * (k + (s + 1) / 2) / nb
            for j in range(3):
                if rng.random() < 0.10:
                    continue
                q0, q1 = V((Rg * math.cos(b0), Rg * math.sin(b0), 0)), V((Rg * math.cos(b1), Rg * math.sin(b1), 0))
                gpane(b, [q0 + Z * levels[j], q1 + Z * levels[j], q1 + Z * levels[j + 1], q0 + Z * levels[j + 1]], FROST,
                      want=(q0 + q1))
            if s == 1:
                q = V((Rg * math.cos(b0), Rg * math.sin(b0), 0))
                bar(b, q + Z * 1.5, q + Z * 6.9, 0.16, WHITE)
    for z in levels[:3]:
        ring_tube(b, (0, 0, z), R - 0.1, 0.2, WHITE, n=48, sides=6)
    hard.lathe(b, [(R - 0.4, 9.5), (R + 0.35, 9.5), (R + 0.35, 9.85), (R + 0.7, 10.0), (R + 0.7, 10.3), (R + 0.15, 10.5),
                   (R - 0.4, 10.5)], (0, 0, 0), Z, WHITE, 48)
    hard.ring(b, (0, 0, 10.0), Z, R + 0.6, R + 0.76, 0.2, BRASS, seg=48, ch=0.03)
    # dome
    zc, Rd = 10.5, 8.8
    els = [math.radians(v) for v in (0, 20, 40, 60, 78)]
    S = lambda az, el, r=Rd: V((r * math.cos(el) * math.cos(az), r * math.cos(el) * math.sin(az), zc + r * math.sin(el)))   # noqa: E731
    for k in range(nb):
        a = 2 * math.pi * k / nb
        rib(b, [S(a, math.radians(78) * i / 13, Rd + 0.05) for i in range(14)], 0.12, 0.2, V((-math.sin(a), math.cos(a), 0)))
        for s in range(2):
            b0, b1 = 2 * math.pi * (k + s / 2) / nb, 2 * math.pi * (k + (s + 1) / 2) / nb
            bm_ = math.degrees((b0 + b1) / 2)
            for j in range(4):
                burst = 22 < bm_ < 80 and j in (1, 2)          # where the tree came through
                if burst or rng.random() < 0.09:
                    continue
                gpane(b, [S(b0, els[j]), S(b1, els[j]), S(b1, els[j + 1]), S(b0, els[j + 1])], FROST, want=S(b0, els[j]) - Z * zc)
    for el in els[1:]:
        ring_tube(b, (0, 0, zc + Rd * math.sin(el)), Rd * math.cos(el) + 0.03, 0.11, WHITE, n=48, sides=6)
    # lantern
    zl = zc + Rd * math.sin(els[-1]) - 0.1
    hard.lathe(b, [(1.7, zl), (2.2, zl), (2.2, zl + 0.35), (1.95, zl + 0.45), (1.7, zl + 0.45)], (0, 0, 0), Z, WHITE, 24)
    hard.lathe(b, [(1.72, zl + 0.45), (1.72, zl + 2.6)], (0, 0, 0), Z, FROST, 16)
    for k in range(8):
        a = 2 * math.pi * k / 8
        bar(b, (1.8 * math.cos(a), 1.8 * math.sin(a), zl + 0.4), (1.8 * math.cos(a), 1.8 * math.sin(a), zl + 2.65), 0.2, WHITE)
    cap = [(1.6, zl + 2.6), (2.3, zl + 2.6), (2.3, zl + 2.85), (2.0, zl + 2.95)]
    cap += [(2.0 * math.cos(t), zl + 2.95 + 1.7 * math.sin(t)) for t in [math.pi / 2 * i / 6 for i in range(1, 6)]]
    hard.lathe(b, cap + [(0.45, zl + 4.6)], (0, 0, 0), Z, WHITE, 24)
    hard.lathe(b, [(0.45, zl + 4.6), (0.62, zl + 4.75), (0.3, zl + 5.1), (0.5, zl + 5.5), (0.22, zl + 6.0), (0.1, zl + 7.3),
                   (0, zl + 7.5)], (0, 0, 0), Z, BRASS, 12)
    # vestibule on the camera side
    for sx in (-1, 1):
        bar(b, (sx * 2.3, R - 0.3, 1.4), (sx * 2.3, R + 2.6, 1.4), 0.5, CONC)
        bar(b, (sx * 2.3, R + 2.5, 1.4), (sx * 2.3, R + 2.5, 6.2), 0.4, WHITE)
        bar(b, (sx * 2.3, R + 2.5, 6.2), (sx * 2.3, R - 0.3, 6.2), 0.35, WHITE)
        bar(b, (sx * 2.45, R + 2.6, 6.2), (0, R + 2.6, 8.0), 0.3, WHITE)
        gpane(b, [(sx * 2.3, R + 2.4, 1.5), (sx * 2.3, R - 0.2, 1.5), (sx * 2.3, R - 0.2, 6.1), (sx * 2.3, R + 2.4, 6.1)], FROST, want=X * sx)
        gpane(b, [(sx * 2.3, R + 2.5, 6.3), (0, R + 2.5, 7.9), (0, R - 0.3, 7.9), (sx * 2.3, R - 0.3, 6.3)], FROST, want=X * sx + Z)
        gpane(b, [(sx * 2.2, R + 2.45, 1.5), (sx * 0.95, R + 2.45, 1.5), (sx * 0.95, R + 2.45, 6.1), (sx * 2.2, R + 2.45, 6.1)], FROST)
    bar(b, (-2.4, R + 2.5, 6.2), (2.4, R + 2.5, 6.2), 0.4, WHITE)
    gpane(b, [(-2.2, R + 2.45, 6.4), (2.2, R + 2.45, 6.4), (0, R + 2.45, 7.75)], FROST)
    hard.cbox(b, (-0.95, R + 2.3, 1.45), (0.95, R + 2.5, 5.2), GLASSD, 0.04)
    hard.cbox(b, (-1.1, R + 2.35, 5.2), (1.1, R + 2.62, 5.5), BRASS, 0.04)
    hard.lathe(b, [(0.22, 0), (0.3, 0.3), (0.12, 0.6), (0.06, 1.5), (0, 1.6)], (0, R + 2.6, 8.1), Z, BRASS, 8)
    # the tree: limbs out of the hole, canopy over the shoulder of the dome
    for (pts, r0, r1) in (([(1.5, 1.0, 13.0), (3.0, 2.2, 15.5), (4.6, 3.6, 17.2), (5.4, 4.2, 18.6)], 0.55, 0.25),
                          ([(3.0, 2.2, 15.5), (5.0, 3.0, 15.8), (7.2, 3.8, 15.6)], 0.32, 0.14),
                          ([(4.6, 3.6, 17.2), (3.4, 5.4, 18.4), (2.4, 6.4, 19.8)], 0.3, 0.12)):
        stem(b, core.catmull([V(p) for p in pts], 4), r0, r1, VINE, sides=7, shade=(0.4, 0.75))
    front = V((0.2, 1, 0.3)).normalized()
    for (c, r, n) in (((5.6, 4.4, 19.2), (3.4, 3.0, 2.6), 60), ((7.6, 4.0, 15.9), (2.6, 2.4, 2.0), 42),
                      ((2.2, 6.6, 20.3), (2.3, 2.2, 1.8), 36), ((3.6, 2.6, 21.4), (2.6, 2.4, 1.9), 36)):
        clump(b, rng, c, r, n, 1.9, 0.62, hemi=front)
    # a climber up the drum on the left and along the cornice
    radial = lambda p: V((p.x, p.y, 0))   # noqa: E731
    pts = []
    for i in range(12):
        t = i / 11
        a = math.radians(lerp(142, 118, t * t))
        pts.append(V(((R + 0.45) * math.cos(a), (R + 0.45) * math.sin(a), lerp(1.4, 10.2, min(1.0, t * 1.35)))))
    rs = creeper(b, rng, pts, 0.22, 0.08, 0.42, 1.25, 0.5, out=radial, sides=6)
    for p in rs[6::3]:
        raceme(b, rng, p + radial(p).normalized() * 0.3 - Z * 0.3, rng.uniform(1.2, 2.0), 0.32, FCOOL, n=5)
    trim_foliage(b, lo=(None, None, 0.0))
    return core.finalize(b, sharp_angle=50.0)


def build_palm_house():
    """Palm house, 40 m long: a tall barrel-vaulted pavilion between two lower naves with round
    apses, arched ribs throughout, a clerestory ridge, brass finials, palms through the roof."""
    b = builder("gh_bg_b")
    rng = random.Random(23)
    hard.cbox(b, (-19.4, -6.4, 0), (19.4, 6.4, 1.0), CONC, 0.08)
    hard.cbox(b, (-8.0, -9.0, 0.002), (8.0, 9.0, 1.15), CONC, 0.08)

    def vault(xa, xb, R, z0, zb, step, nseg, w, d, miss, sub=True):
        n = int(round((xb - xa) / step))
        for i in range(n + 1):
            x = lerp(xa, xb, i / n)
            pts = [V((x, R, zb))] + [V((x, R * math.cos(t), z0 + R * math.sin(t))) for t in [math.pi * k / 20 for k in range(21)]] + [V((x, -R, zb))]
            rib(b, pts, w, d, X)
            if sub and i < n:
                xm = x + step / 2
                rib(b, [V((xm, (R - 0.05) * math.cos(t), z0 + (R - 0.05) * math.sin(t))) for t in [math.pi * k / 14 for k in range(15)]],
                    0.05, 0.07, X)
        for i in range(n):
            x0, x1 = lerp(xa, xb, i / n), lerp(xa, xb, (i + 1) / n)
            for k in range(nseg):
                t0, t1 = math.pi * k / nseg, math.pi * (k + 1) / nseg
                if rng.random() < miss:
                    continue
                Rv = R - 0.06
                gpane(b, [(x0, Rv * math.cos(t0), z0 + Rv * math.sin(t0)), (x1, Rv * math.cos(t0), z0 + Rv * math.sin(t0)),
                          (x1, Rv * math.cos(t1), z0 + Rv * math.sin(t1)), (x0, Rv * math.cos(t1), z0 + Rv * math.sin(t1))],
                      FROST, want=(0, math.cos((t0 + t1) / 2), math.sin((t0 + t1) / 2)))
            for sy in (-1, 1):
                gpane(b, [(x0, sy * (R - 0.06), zb), (x1, sy * (R - 0.06), zb), (x1, sy * (R - 0.06), z0), (x0, sy * (R - 0.06), z0)],
                      FROST, want=(0, sy, 0))
        for sy in (-1, 1):
            bar(b, (xa, sy * R, z0), (xb, sy * R, z0), 0.34, WHITE)
            bar(b, (xa, sy * R, zb + 0.21), (xb, sy * R, zb + 0.21), 0.3, WHITE)
        for t in (math.pi * 0.27, math.pi * 0.73):
            rod(b, (xa, R * math.cos(t), z0 + R * math.sin(t)), (xb, R * math.cos(t), z0 + R * math.sin(t)), 0.09, WHITE, sides=5)
        rod(b, (xa, 0, z0 + R + 0.1), (xb, 0, z0 + R + 0.1), 0.16, BRASS, sides=6)

    Rn, zn = 6.0, 4.2
    for (xa, xb) in ((-19.0, -7.5), (7.5, 19.0)):
        vault(xa, xb, Rn, zn, 1.0, 2.3, 10, 0.13, 0.2, 0.08)
    for sx in (-1, 1):               # apses
        cx = sx * 19.0
        A = lambda az, el, r=Rn - 0.06: V((cx + sx * r * math.cos(el) * math.sin(az), r * math.cos(el) * math.cos(az), zn + r * math.sin(el)))   # noqa: E731
        for k in range(9):
            az = math.pi * k / 8
            rib(b, [V((cx + sx * Rn * math.sin(az), Rn * math.cos(az), 0.96))] + [A(az, math.pi / 2 * i / 10, Rn) for i in range(11)],
                0.11, 0.18, V((math.cos(az) * sx, -math.sin(az), 0)))
            if k < 8:
                az1 = math.pi * (k + 1) / 8
                for j in range(4):
                    e0, e1 = math.pi / 2 * j / 4, math.pi / 2 * (j + 1) / 4
                    if rng.random() < 0.08:
                        continue
                    gpane(b, [A(az, e0), A(az1, e0), A(az1, e1), A(az, e1)], FROST, want=A((az + az1) / 2, (e0 + e1) / 2) - V((cx, 0, zn)))
                w0, w1 = A(az, 0), A(az1, 0)
                gpane(b, [(w0.x, w0.y, 1.0), (w1.x, w1.y, 1.0), w1, w0], FROST, want=(w0 + w1) / 2 - V((cx, 0, zn)))
        b.tube([A(math.pi * k / 16, 0, Rn) for k in range(17)], 0.2, WHITE, sides=6)
        hard.lathe(b, [(0.5, 0), (0.7, 0.3), (0.3, 0.8), (0.5, 1.2), (0.15, 1.8), (0.08, 3.4), (0, 3.6)], (cx, 0, zn + Rn - 0.1), Z, BRASS, 10)
    # central pavilion
    Rp, zp = 8.5, 8.0
    vault(-7.5, 7.5, Rp, zp, 1.15, 2.5, 12, 0.18, 0.28, 0.07)
    for sy in (-1, 1):
        bar(b, (-7.5, sy * (Rp + 0.03), 4.6), (7.5, sy * (Rp + 0.03), 4.6), 0.26, WHITE)
        for i in range(13):
            x = lerp(-7.5, 7.5, i / 12)
            bar(b, (x, sy * (Rp - 0.05), 1.11), (x, sy * (Rp - 0.05), zp), 0.14 if i % 2 else 0.3, WHITE)
    for sx in (-1, 1):               # gable ends with a fan of bars
        x = sx * 7.5
        gpane(b, [(x - sx * 0.05, -Rp, 1.15), (x - sx * 0.05, Rp, 1.15), (x - sx * 0.05, Rp, zp), (x - sx * 0.05, -Rp, zp)], FROST, want=X * sx)
        for k in range(12):
            t0, t1 = math.pi * k / 12, math.pi * (k + 1) / 12
            gpane(b, [(x - sx * 0.05, 0, zp), (x - sx * 0.05, (Rp - 0.1) * math.cos(t0), zp + (Rp - 0.1) * math.sin(t0)),
                      (x - sx * 0.05, (Rp - 0.1) * math.cos(t1), zp + (Rp - 0.1) * math.sin(t1))], FROST, want=X * sx)
        for k in range(1, 8):
            t = math.pi * k / 8
            bar(b, (x, 2.2 * math.cos(t), zp + 2.2 * math.sin(t)), (x, Rp * math.cos(t), zp + Rp * math.sin(t)), 0.16, WHITE, up=X)
        b.tube([V((x, 2.2 * math.cos(math.pi * k / 12), zp + 2.2 * math.sin(math.pi * k / 12))) for k in range(13)], 0.12, WHITE, sides=6)
        bar(b, (x, -Rp, zp), (x, Rp, zp), 0.3, WHITE, up=X)
    # clerestory ridge
    zr = zp + Rp - 0.25
    for i in range(5):
        x = lerp(-5, 5, i / 4)
        rib(b, [V((x, 1.9, zr))] + [V((x, 1.9 * math.cos(t), zr + 1.5 + 1.9 * math.sin(t))) for t in [math.pi * k / 10 for k in range(11)]] +
            [V((x, -1.9, zr))], 0.1, 0.14, X)
    for i in range(4):
        x0, x1 = lerp(-5, 5, i / 4), lerp(-5, 5, (i + 1) / 4)
        for k in range(6):
            t0, t1 = math.pi * k / 6, math.pi * (k + 1) / 6
            gpane(b, [(x0, 1.85 * math.cos(t0), zr + 1.5 + 1.85 * math.sin(t0)), (x1, 1.85 * math.cos(t0), zr + 1.5 + 1.85 * math.sin(t0)),
                      (x1, 1.85 * math.cos(t1), zr + 1.5 + 1.85 * math.sin(t1)), (x0, 1.85 * math.cos(t1), zr + 1.5 + 1.85 * math.sin(t1))],
                  FROST, want=(0, math.cos((t0 + t1) / 2), math.sin((t0 + t1) / 2)))
        for sy in (-1, 1):
            gpane(b, [(x0, sy * 1.85, zr), (x1, sy * 1.85, zr), (x1, sy * 1.85, zr + 1.5), (x0, sy * 1.85, zr + 1.5)], FROST, want=(0, sy, 0))
    rod(b, (-5.2, 0, zr + 3.45), (5.2, 0, zr + 3.45), 0.14, BRASS, sides=6)
    for sx in (-1, 1):
        gpane(b, [(sx * 5, -1.85, zr), (sx * 5, 1.85, zr), (sx * 5, 1.85, zr + 1.5), (sx * 5, 0, zr + 3.3), (sx * 5, -1.85, zr + 1.5)], FROST, want=X * sx)
        hard.lathe(b, [(0.35, 0), (0.5, 0.25), (0.2, 0.6), (0.36, 0.95), (0.1, 1.5), (0.06, 2.9), (0, 3.0)], (sx * 5.1, 0, zr + 3.4), Z, BRASS, 10)
    # entrance
    hard.cbox(b, (-2.6, Rp - 0.26, 1.0), (2.6, Rp + 1.6, 6.4), WHITE, 0.08)
    hard.cbox(b, (-1.7, Rp + 1.3, 1.1), (1.7, Rp + 1.68, 5.3), GLASSD, 0.05)
    hard.cbox(b, (-2.9, Rp + 0.9, 6.3), (2.9, Rp + 1.9, 6.75), BRASS, 0.06)
    for sx in (-1, 1):
        hard.cbox(b, (sx * 2.25 - 0.3, Rp + 1.55, 1.05), (sx * 2.25 + 0.3, Rp + 1.75, 6.3), WHITE, 0.05)
    # palms through the roof, a climber over the right nave
    palm_crown(b, rng, (2.5, 1.5, zp + Rp + 0.6), 13, 7.0, 0.95)
    stem(b, [V((2.5, 1.5, zp + 3)), V((2.6, 1.5, zp + Rp + 0.7))], 0.5, 0.4, VINE, sides=7, shade=(0.4, 0.7))
    palm_crown(b, rng, (-13.5, 0.8, zn + Rn + 0.3), 11, 4.6, 0.7)
    stem(b, [V((-13.5, 0.8, zn + 2)), V((-13.4, 0.8, zn + Rn + 0.4))], 0.35, 0.28, VINE, sides=7, shade=(0.4, 0.7))
    front = V((0, 1, 0.4)).normalized()
    for (c, r, n) in (((12.5, 4.6, 7.8), (2.4, 1.6, 1.5), 34), ((15.0, 5.2, 5.6), (2.0, 1.4, 1.6), 30), ((10.6, 5.6, 5.2), (1.6, 1.2, 1.5), 22),
                      ((16.6, 5.4, 3.2), (1.5, 1.2, 1.7), 22)):
        clump(b, rng, c, r, n, 1.5, 0.55, hemi=front)
    for (x, z0, L) in ((12.0, 6.6, 3.5), (13.6, 5.4, 3.0), (15.6, 4.2, 2.6), (10.9, 4.3, 2.4)):
        pts = [V((x + 0.25 * math.sin(i * 1.3), 6.25 + 0.05 * i, z0 - L * i / 6)) for i in range(7)]
        creeper(b, rng, pts, 0.09, 0.03, 0.5, 1.1, 0.42, out=Y, sides=5)
    trim_foliage(b, lo=(None, None, 0.0))
    return core.finalize(b, sharp_angle=50.0)


def build_water_tower():
    """Water tower, 26 m: white riveted tank with brass bands and a green conical roof on four
    braced legs, a brass riser, a cyan level gauge, a weather vane; wrapped in vines."""
    b = builder("gh_bg_c")
    rng = random.Random(37)
    zt = 14.0
    legs = []
    for (sx, sy) in ((1, 1), (-1, 1), (-1, -1), (1, -1)):
        p0, p1 = V((sx * 5.0, sy * 5.0, 0)), V((sx * 3.3, sy * 3.3, zt))
        legs.append((p0, p1))
        bar(b, p0.lerp(p1, 0.012), p1, 0.52, WHITE)
        hard.cbox(b, (p0.x - 0.8, p0.y - 0.8, 0), (p0.x + 0.8, p0.y + 0.8, 0.7), CONC, 0.06)
    tiers = (0.06, 0.36, 0.68, 0.99)
    for i in range(4):
        (a0, a1), (c0, c1) = legs[i], legs[(i + 1) % 4]
        for j, t in enumerate(tiers):
            pa, pc = a0.lerp(a1, t), c0.lerp(c1, t)
            if j:
                bar(b, pa, pc, 0.3, WHITE)
            if j < 3:
                qa, qc = a0.lerp(a1, tiers[j + 1]), c0.lerp(c1, tiers[j + 1])
                rod(b, pa, qc, 0.085, WHITE, sides=6)
                rod(b, pc, qa, 0.085, WHITE, sides=6)
    # balcony
    hard.lathe(b, [(4.3, zt - 0.15), (6.1, zt - 0.15), (6.1, zt + 0.02), (6.0, zt + 0.1), (4.3, zt + 0.1)], (0, 0, 0), Z, WHITE, 32)
    ring = [V((5.95 * math.cos(2 * math.pi * k / 24), 5.95 * math.sin(2 * math.pi * k / 24), zt + 0.1)) for k in range(24)]
    for p in ring:
        rod(b, p - Z * 0.05, p + Z * 1.15, 0.05, WHITE)
        rod(b, V((p.x * 0.76, p.y * 0.76, zt - 1.3)), p - Z * 0.1, 0.06, WHITE, sides=5)
    for f in (1.15, 0.6):
        line = [p + Z * f for p in ring]
        b.tube(line + [line[0]], 0.05, BRASS if f > 1 else WHITE, sides=6, caps=False)
    # tank
    Rt = 4.6
    hard.lathe(b, [(0.0, zt - 1.5), (2.0, zt - 1.3), (3.6, zt - 0.6), (4.4, zt + 0.3), (Rt, zt + 1.0), (Rt, zt + 7.0), (Rt + 0.2, zt + 7.0),
                   (Rt + 0.2, zt + 7.25), (Rt - 0.2, zt + 7.3)], (0, 0, 0), Z, WHITE, 32)
    for k, zb in enumerate((zt + 1.3, zt + 3.9, zt + 6.4)):
        hard.ring(b, (0, 0, zb), Z, Rt - 0.05, Rt + 0.13, 0.4, BRASS, seg=32, ch=0.04)
        for i in range(28):
            a = 2 * math.pi * (i + 0.5 * k) / 28
            hard.rivet(b, ((Rt + 0.13) * math.cos(a), (Rt + 0.13) * math.sin(a), zb + 0.2), (math.cos(a), math.sin(a), 0), 0.07, BARE, seg=6)
    for i in range(16):              # vertical seams
        a = 2 * math.pi * i / 16
        bar(b, ((Rt + 0.02) * math.cos(a), (Rt + 0.02) * math.sin(a), zt + 1.75), ((Rt + 0.02) * math.cos(a), (Rt + 0.02) * math.sin(a), zt + 3.85), 0.12, WHITE)
        a += math.pi / 16
        bar(b, ((Rt + 0.02) * math.cos(a), (Rt + 0.02) * math.sin(a), zt + 4.35), ((Rt + 0.02) * math.cos(a), (Rt + 0.02) * math.sin(a), zt + 6.35), 0.12, WHITE)
    hard.lathe(b, [(Rt + 0.45, zt + 7.25), (Rt + 0.45, zt + 7.42), (2.6, zt + 9.2), (0.55, zt + 10.5), (0.4, zt + 10.8)], (0, 0, 0), Z, GREEN, 32)
    hard.lathe(b, [(0.4, zt + 10.8), (0.65, zt + 11.0), (0.3, zt + 11.4), (0.12, zt + 12.3), (0.0, zt + 12.4)], (0, 0, 0), Z, BRASS, 12)
    zv = zt + 11.9
    rod(b, (-1.5, 0, zv), (1.5, 0, zv), 0.06, BRASS)
    hard.plate(b, [(1.2, -0.35), (2.0, 0.0), (1.2, 0.35)], 0.05, BRASS, m=Matrix.Translation((0, 0.025, zv)) @ XZ, ch=0.01)
    hard.plate(b, [(-1.9, -0.4), (-1.3, 0.0), (-1.9, 0.4), (-1.6, 0.0)], 0.05, BRASS, m=Matrix.Translation((0, 0.025, zv)) @ XZ, ch=0.01)
    # level gauge on the camera side
    hard.cbox(b, (-0.32, Rt - 0.05, zt + 1.9), (0.32, Rt + 0.22, zt + 6.3), BRASS, 0.04)
    hard.cbox(b, (-0.16, Rt + 0.15, zt + 2.1), (0.16, Rt + 0.27, zt + 6.1), LINE, 0.03)
    # riser with a valve, a ladder
    b.tube([(0, 0, 0), (0, 0, zt - 1.2)], 0.42, BRASS, sides=14)
    for z in (0.5, 4.5, 8.5, 12.0):
        hard.flange(b, (0, 0, z), Z, 0.42, BRASS, width=0.2, t=0.22, bolts=0, seg=14)
    hard.handwheel(b, (0, 0.4, 2.2), (0, 1, 0), 0.7, 0.45, BRASS, spokes=5, rim=0.07)
    for x in (1.1, 1.75):
        rod(b, (x, 0.5, 0), (x, 0.5, zt + 0.1), 0.055, WHITE)
    for k in range(28):
        rod(b, (1.1, 0.5, 0.5 + k * 0.48), (1.75, 0.5, 0.5 + k * 0.48), 0.035, WHITE, sides=5)
    # vines: two stems winding up the legs, curtains off the balcony, growth on the roof
    radial = lambda p: V((p.x, p.y, 0.001))   # noqa: E731
    for (a0, turns, seed) in ((0.6, 1.25, 1), (3.4, 1.1, 2)):
        pts = []
        for i in range(26):
            t = i / 25
            a = a0 + 2 * math.pi * turns * t
            r = lerp(7.0, 4.95, t) * (0.72 + 0.28 * max(abs(math.cos(a)), abs(math.sin(a))) ** 1.5)
            pts.append(V((r * math.cos(a), r * math.sin(a), 0.2 + (zt + 0.6) * t)))
        creeper(b, rng, pts, 0.3, 0.12, 0.5, 1.5, 0.56, out=radial, sides=7, smooth=3)
    for k in range(11):
        a = math.radians(18 + k * 15 + rng.uniform(-5, 5))
        L = rng.uniform(2.5, 7.5)
        top = V((6.1 * math.cos(a), 6.1 * math.sin(a), zt + 0.3))
        pts = [top + V((0.3 * math.sin(i * 1.1 + k), 0.2 * math.cos(i * 0.9 + k), -L * i / 6)) for i in range(7)]
        rs = creeper(b, rng, pts, 0.1, 0.03, 0.5, 1.25, 0.48, out=radial, sides=5, smooth=3)
        if k % 3 == 0:
            raceme(b, rng, rs[-1], 1.6, 0.34, FWARM, n=5)
    front = V((0, 1, 0.3)).normalized()
    for (c, r, n) in (((-3.6, 3.4, zt + 8.3), (2.4, 2.2, 1.6), 40), ((4.6, 3.6, zt + 0.9), (2.2, 1.8, 1.5), 34),
                      ((-5.0, 3.0, zt + 0.8), (1.9, 1.7, 1.3), 28), ((-1.2, 4.0, zt + 9.6), (1.6, 1.5, 1.2), 20),
                      ((5.2, 4.9, 1.6), (2.0, 1.8, 1.6), 30), ((-5.6, 4.6, 1.2), (1.7, 1.6, 1.2), 24)):
        clump(b, rng, c, r, n, 1.6, 0.56, hemi=front)
    trim_foliage(b, lo=(None, None, 0.0))
    return core.finalize(b, sharp_angle=50.0)


# ----------------------------------------------------------------------------------------------
# 6. Mid-distance props
# ----------------------------------------------------------------------------------------------
def tub(b, r0, r1, h, c=(0.0, 0.0), z0=0.0, bands=3, seg=32, feet=4, rivet_r=0.02):
    """Riveted round tub: white steel, rolled rim, brass bands, brass feet, a mound of soil."""
    o = V((c[0], c[1], z0 + 0.06 if feet else z0))
    hh = h - (0.06 if feet else 0.0)
    hard.lathe(b, [(0, 0), (r0, 0), (r1, hh - 0.07), (r1 + 0.05, hh - 0.05), (r1 + 0.05, hh), (r1 - 0.06, hh), (r1 - 0.08, hh - 0.12)],
               o, Z, WHITE, seg)
    hard.lathe(b, [(r1 - 0.08, hh - 0.12), (r1 * 0.55, hh - 0.07), (0.0, hh - 0.02)], o, Z, SOIL, seg)
    for k in range(bands):
        zb = hh * (0.16 + 0.68 * k / max(1, bands - 1))
        r = lerp(r0, r1, zb / hh)
        bw = max(0.05, h * 0.07)
        hard.ring(b, o + Z * (zb - bw / 2), Z, r - 0.02, r + 0.03, bw, BRASS, seg=seg, ch=0.01)
        n = max(8, int(2 * math.pi * r / (rivet_r * 12)))
        for i in range(n):
            a = 2 * math.pi * (i + 0.5 * k) / n
            hard.rivet(b, o + V(((r + 0.03) * math.cos(a), (r + 0.03) * math.sin(a), zb)), (math.cos(a), math.sin(a), 0), rivet_r, BARE, seg=6)
    for k in range(feet):
        a = 2 * math.pi * (k + 0.5) / feet
        hard.cbox_c(b, (c[0] + r0 * 0.8 * math.cos(a), c[1] + r0 * 0.8 * math.sin(a), z0 + 0.04), (r0 * 0.3, r0 * 0.3, 0.08), BRASS, 0.012,
                    m=None)
    return o.z + hh - 0.05


def build_tree():
    """A huge tree in a riveted tub, 9 m: roots over the rim, seven masses of leaves, oranges."""
    b = builder("gh_prop_a")
    rng = random.Random(41)
    tub(b, 1.2, 1.38, 1.3, rivet_r=0.024)
    trunk = core.catmull([V(p) for p in ((0, 0, 1.15), (0.14, 0.05, 2.2), (-0.10, 0.10, 3.3), (0.08, 0.0, 4.3), (0.0, 0.05, 5.1))], 5)
    stem(b, trunk, 0.38, 0.24, VINE, sides=10, shade=(0.8, 1.0))
    for k in range(7):           # roots crawling over the soil and down the outside of the tub
        a = 2 * math.pi * (k + rng.uniform(-0.25, 0.25)) / 7
        ca, sa = math.cos(a), math.sin(a)
        drop = rng.uniform(0.25, 1.05)
        pts = [V((0.1 * ca, 0.1 * sa, 1.75)), V((0.42 * ca, 0.42 * sa, 1.36)), V((0.95 * ca, 0.95 * sa, 1.30)),
               V((1.36 * ca, 1.36 * sa, 1.38)), V((1.50 * ca, 1.50 * sa, 1.24)), V((1.47 * ca, 1.47 * sa, 1.3 - drop))]
        stem(b, core.catmull(pts, 4), rng.uniform(0.11, 0.17), 0.03, VINE, sides=6, shade=(0.75, 1.0))
    cents = [(-2.3, 0.3, 6.3), (2.4, 0.2, 6.1), (0.2, 0.5, 7.7), (-1.1, -0.7, 7.2), (1.3, -0.6, 7.3), (0.1, 1.3, 6.2), (-0.5, 0.9, 5.3),
             (1.5, 1.0, 5.3)]
    for i, c in enumerate(cents):
        c = V(c)
        s0 = trunk[-1 - (i % 3) * 3]
        stem(b, core.catmull([s0, s0.lerp(c, 0.5) + Z * 0.25, c], 4), 0.2, 0.07, VINE, sides=6, shade=(0.7, 0.95))
        big = i < 5
        clump(b, rng, c, (1.75, 1.6, 1.25) if big else (1.25, 1.1, 0.9), 70 if big else 44, 0.78, 0.29)
        for _ in range(4 if big else 2):          # oranges under the leaves
            a = rng.uniform(0, 6.28)
            bloom(b, c + V((math.cos(a) * 1.3, abs(math.sin(a)) * 1.2 + 0.2, -rng.uniform(0.5, 1.0))) * (1 if big else 0.7), 0.12, FWARM,
                  shade=rng.uniform(0.8, 1.0))
    for _ in range(7):           # aerial roots
        c = V(rng.choice(cents[:5]))
        p = c + V((rng.uniform(-1, 1), rng.uniform(-0.4, 1.0), -0.9))
        L = rng.uniform(1.4, 3.2)
        stem(b, [p + V((0.08 * math.sin(i * 1.7), 0.05 * math.cos(i * 1.3), -L * i / 6)) for i in range(7)], 0.03, 0.012, VINE, sides=4,
             shade=(0.5, 0.8))
    trim_foliage(b, lo=(None, None, 0.0))
    return core.finalize(b, sharp_angle=50.0)


def build_trellis():
    """Trellis tower, 7 m: a white lattice obelisk in a brass-cornered planter, wound with
    flowering climbers, a brass ball on top."""
    b = builder("gh_prop_b")
    rng = random.Random(53)
    hard.cbox(b, (-0.95, -0.95, 0.0), (0.95, 0.95, 0.75), WHITE, 0.03)
    hard.cbox(b, (-1.0, -1.0, 0.66), (1.0, 1.0, 0.76), WHITE, 0.02)
    hard.cbox(b, (-0.86, -0.86, 0.70), (0.86, 0.86, 0.80), SOIL, 0.03)
    for sx in (-1, 1):
        for sy in (-1, 1):
            hard.cbox(b, (sx * 0.97 - 0.09, sy * 0.97 - 0.09, 0.02), (sx * 0.97 + 0.09, sy * 0.97 + 0.09, 0.64), BRASS, 0.02)
    for s in (-1, 1):
        hard.cbox(b, (-0.6, s * 0.955 - 0.01, 0.2), (0.6, s * 0.955 + 0.01, 0.52), WHITE, 0.008)
        hard.cbox(b, (s * 0.955 - 0.01, -0.6, 0.2), (s * 0.955 + 0.01, 0.6, 0.52), WHITE, 0.008)
    label_m = Matrix.Translation((0, 0.966, 0.36)) @ XZ
    hard.plate(b, hard.rrect(-0.22, -0.07, 0.22, 0.07, 0.02), 0.012, BRASS, m=label_m, ch=0.003)
    z0, z1 = 0.74, 6.3
    corners = [(1, 1), (-1, 1), (-1, -1), (1, -1)]
    P = lambda k, t: V((corners[k][0] * lerp(0.72, 0.22, t), corners[k][1] * lerp(0.72, 0.22, t), lerp(z0, z1, t)))   # noqa: E731
    for k in range(4):
        bar(b, P(k, 0), P(k, 1), 0.09, WHITE)
    nt = 8
    for k in range(4):
        k2 = (k + 1) % 4
        for j in range(nt + 1):
            t = j / nt
            if j:
                bar(b, P(k, t), P(k2, t), 0.055, WHITE)
            if j < nt:
                t2 = (j + 1) / nt
                rod(b, P(k, t), P(k2, t2), 0.02, WHITE, sides=4)
                rod(b, P(k2, t), P(k, t2), 0.02, WHITE, sides=4)
    hard.lathe(b, [(0.36, 0), (0.36, 0.06), (0.05, 0.42), (0.05, 0.5)], (0, 0, z1), Z, WHITE, 4, ref=(1, 1, 0))
    hard.sphere(b, (0, 0, z1 + 0.62), 0.15, BRASS, 14, 8)
    hard.lathe(b, [(0.05, 0), (0.07, 0.03), (0.03, 0.07), (0.02, 0.2), (0, 0.22)], (0, 0, z1 + 0.75), Z, BRASS, 8)
    radial = lambda p: V((p.x, p.y, 0.001))   # noqa: E731
    for i, (a0, turns, fl) in enumerate(((0.3, 2.4, FCOOL), (2.5, 2.1, FWARM), (4.4, 2.7, FCOOL))):
        pts = []
        for j in range(40):
            t = j / 39
            a = a0 + 2 * math.pi * turns * t
            r = lerp(1.0, 0.36, t) * (0.74 + 0.26 * max(abs(math.cos(a)), abs(math.sin(a))) ** 2)
            pts.append(V((r * math.cos(a), r * math.sin(a), 0.82 + 5.6 * t)))
        creeper(b, rng, pts, 0.05, 0.018, 0.115, 0.36, 0.15, out=radial, flowers=fl, fl_p=0.3, smooth=2)
    clump(b, rng, (0.1, 0.1, 6.2), (0.55, 0.55, 0.45), 24, 0.34, 0.14, core_k=0.5)
    clump(b, rng, (-0.3, 0.35, 1.05), (0.6, 0.55, 0.32), 22, 0.34, 0.14, core_k=0.5)
    for k in range(5):
        p = V((rng.uniform(-0.5, 0.5), 0.5, 6.0 - k * 0.5))
        raceme(b, rng, p, 0.55, 0.09, FCOOL, n=4)
    trim_foliage(b, lo=(None, None, 0.0))
    return core.finalize(b, sharp_angle=50.0)


def build_racks():
    """Stacked planter racks with grow lights, 5.2 m: four trays of plants on a white frame, a
    Light_Panel bar over each, a brass irrigation manifold with a tap per tray."""
    b = builder("gh_prop_c")
    rng = random.Random(67)
    H = 5.2
    for x in (-2.0, 0.0, 2.0):
        for y in (-0.62, 0.62):
            hard.cbox(b, (x - 0.055, y - 0.055, 0.05), (x + 0.055, y + 0.055, H), WHITE, 0.012)
            hard.lathe(b, [(0, 0), (0.12, 0), (0.12, 0.03), (0.07, 0.09), (0, 0.09)], (x, y, 0), Z, BRASS, 10)
    for y in (-0.62, 0.62):
        hard.cbox(b, (-2.06, y - 0.04, H - 0.01), (2.06, y + 0.04, H + 0.09), WHITE, 0.012)
    for x in (-2.0, 2.0):
        hard.cbox(b, (x - 0.04, -0.6, H - 0.005), (x + 0.04, 0.6, H + 0.085), WHITE, 0.012)
        for k in range(11):          # ladder rungs up both ends
            rod(b, (x, -0.6, 0.45 + k * 0.42), (x, 0.6, 0.45 + k * 0.42), 0.02, BARE, sides=6)
    rod(b, (-2.0, -0.62, 0.3), (0.0, -0.62, H - 0.2), 0.022, BARE, sides=5)
    rod(b, (0.0, -0.62, 0.3), (-2.0, -0.62, H - 0.2), 0.022, BARE, sides=5)
    rod(b, (2.0, -0.62, 0.3), (0.0, -0.62, H - 0.2), 0.022, BARE, sides=5)
    rod(b, (0.0, -0.62, 0.3), (2.0, -0.62, H - 0.2), 0.022, BARE, sides=5)
    shelves = (0.55, 1.75, 2.95, 4.15)
    for si, z in enumerate(shelves):
        hard.cbox(b, (-1.93, -0.56, z), (1.93, 0.56, z + 0.26), WHITE, 0.02)
        hard.cbox(b, (-1.96, -0.59, z + 0.2), (1.96, 0.59, z + 0.275), WHITE, 0.012)
        hard.cbox(b, (-1.87, -0.50, z + 0.22), (1.87, 0.50, z + 0.295), SOIL, 0.02)
        for (xa, xb) in ((-1.5, -0.9), (0.4, 1.0)):
            hard.cbox(b, (xa, 0.555, z + 0.05), (xb, 0.572, z + 0.16), BRASS, 0.004)
        zl = z + 1.04 if si < 3 else H - 0.12
        hard.cbox(b, (-1.85, -0.36, zl), (1.85, 0.36, zl + 0.07), STEEL, 0.012)
        hard.cbox(b, (-1.78, -0.30, zl - 0.03), (1.78, 0.30, zl + 0.004), PANEL, 0.008)
        for x in (-1.5, 1.5):
            rod(b, (x, 0, zl + 0.06), (x, 0, zl + 0.17), 0.012, BARE, sides=5)
        mat = (LUSH, FERN, LUSH, FERN)[si]
        for k in range(10):
            x = -1.7 + k * 0.378 + rng.uniform(-0.06, 0.06)
            y = rng.uniform(-0.2, 0.25)
            tall = rng.uniform(0.34, 0.6)
            for _ in range(7):
                a = rng.uniform(0, 6.28)
                el = rng.uniform(0.5, 1.3)
                d = V((math.cos(a) * math.cos(el), math.sin(a) * math.cos(el), math.sin(el)))
                leaf(b, (x + rng.uniform(-0.04, 0.04), y + rng.uniform(-0.04, 0.04), z + 0.28), d, Z, tall * rng.uniform(0.7, 1.1),
                     0.075 if mat == FERN else 0.11, mat,
                     droop=rng.uniform(0.2, 0.55), shade=(0.5, 1.0))
            if si == 1 and k % 2 == 0:
                bloom(b, (x, y + 0.05, z + 0.28 + tall * 0.75), 0.07, FWARM)
            if si == 2 and k % 3 == 1:
                bloom(b, (x + 0.05, y + 0.08, z + 0.28 + tall * 0.7), 0.065, FCOOL)
        for _ in range(4):           # trailers over the front edge
            x = rng.uniform(-1.8, 1.8)
            L = rng.uniform(0.35, 0.95)
            pts = [V((x, 0.45, z + 0.3)), V((x + 0.03, 0.62, z + 0.3)), V((x + 0.05, 0.66, z + 0.3 - L * 0.4)), V((x - 0.03, 0.66, z + 0.3 - L))]
            creeper(b, rng, pts, 0.014, 0.006, 0.085, 0.2, 0.085, out=Y, sides=4, smooth=3)
    # irrigation manifold on the right end
    b.tube([(2.2, 0.4, 0.1), (2.2, 0.4, H - 0.5)], 0.045, BRASS, sides=10)
    hard.lathe(b, [(0, 0), (0.1, 0), (0.1, 0.05), (0.05, 0.1), (0, 0.1)], (2.2, 0.4, 0), Z, BRASS, 10)
    for z in shelves:
        b.tube([(2.2, 0.4, z + 0.42), (2.0, 0.4, z + 0.42), (1.8, 0.4, z + 0.42), (1.75, 0.4, z + 0.34)], 0.022, BRASS, sides=8)
        hard.handwheel(b, (2.2, 0.445, z + 0.42), (0, 1, 0), 0.06, 0.04, BRASS, spokes=4)
    hard.sphere(b, (2.2, 0.4, H - 0.48), 0.07, BRASS, 10, 6)
    trim_foliage(b, lo=(None, None, 0.0))
    return core.finalize(b, sharp_angle=50.0)


def build_pump():
    """Irrigation pump: two tanks, a green motor pump on a skid, brass pipework with valves and a
    gauge, an Emissive_Line sight glass, a 6.6 m sprinkler mast. On a concrete plinth."""
    b = builder("gh_prop_d")
    rng = random.Random(71)
    hard.cbox(b, (-2.8, -1.25, 0), (2.8, 1.25, 0.3), CONC, 0.03)
    # main tank
    tx, R = -1.55, 0.95
    hard.lathe(b, [(0, 0.28), (R, 0.28), (R, 3.1), (R * 0.95, 3.3), (R * 0.75, 3.5), (R * 0.4, 3.63), (0, 3.67)], (tx, 0, 0), Z, STEEL, 32)
    for k, zb in enumerate((0.7, 1.9, 3.0)):
        hard.ring(b, (tx, 0, zb - 0.06), Z, R - 0.02, R + 0.03, 0.12, BRASS, seg=32, ch=0.012)
        for i in range(24):
            a = 2 * math.pi * (i + 0.5 * k) / 24
            hard.rivet(b, (tx + (R + 0.03) * math.cos(a), (R + 0.03) * math.sin(a), zb), (math.cos(a), math.sin(a), 0), 0.02, BARE, seg=6)
    hard.lathe(b, [(0, -0.06), (0.3, -0.06), (0.3, 0.03), (0.26, 0.06), (0, 0.075)], (tx, R - 0.02, 1.35), Y, BRASS, 20)
    hard.bolt_circle(b, (tx, R + 0.012, 1.35), Y, 0.25, 10, 0.018, BARE)
    hard.lathe(b, [(0, 0), (0.12, 0), (0.12, 0.3), (0.2, 0.34), (0.2, 0.4), (0.06, 0.5), (0, 0.5)], (tx, 0, 3.62), Z, BRASS, 12)
    a = math.radians(38)
    gx, gy = tx + (R + 0.07) * math.cos(a), (R + 0.07) * math.sin(a)
    b.tube([(gx, gy, 0.85), (gx, gy, 2.85)], 0.035, LINE, sides=10)
    for z in (0.82, 2.88):
        hard.cbox_c(b, (gx - 0.03 * math.cos(a), gy - 0.03 * math.sin(a), z), (0.14, 0.14, 0.1), BRASS, 0.012)
    # second tank
    sx, r2 = 0.05, 0.6
    hard.lathe(b, [(0, 0.28), (r2, 0.28), (r2, 2.0), (r2 * 0.92, 2.15), (r2 * 0.6, 2.3), (0, 2.38)], (sx, -0.2, 0), Z, WHITE, 24)
    for zb in (0.6, 1.75):
        hard.ring(b, (sx, -0.2, zb - 0.05), Z, r2 - 0.02, r2 + 0.025, 0.1, BRASS, seg=24, ch=0.01)
    hard.handwheel(b, (sx, -0.2, 2.36), Z, 0.2, 0.12, BRASS, spokes=5)
    # pipework
    b.tube(core.catmull([V(p) for p in ((tx + 0.3, 0.85, 0.75), (tx + 0.5, 1.02, 0.75), (-0.2, 1.02, 0.75), (0.9, 1.02, 0.75), (1.2, 0.8, 0.75), (1.45, 0.42, 0.75))], 4),
           0.085, BRASS, sides=12)
    for x in (-0.6, 0.6):
        hard.flange(b, (x, 1.02, 0.75), X, 0.085, BRASS, width=0.05, t=0.05, bolts=6, bolt_mat=BARE)
    hard.handwheel(b, (0.0, 1.1, 0.75), Y, 0.14, 0.1, BRASS, spokes=5)
    b.tube([(tx + 0.5, 0.3, 2.55), (tx + 0.9, 0.3, 2.62), (-0.4, 0.1, 2.62), (sx, -0.2, 2.62), (sx, -0.2, 2.3)], 0.06, BRASS, sides=10)
    # pump on a skid
    hard.cbox(b, (0.85, -0.55, 0.3), (2.3, 0.55, 0.42), GREEN, 0.02)
    px = 1.0
    hard.lathe(b, [(0, 0), (0.26, 0), (0.33, 0.06), (0.33, 0.7), (0.26, 0.76), (0.14, 0.78), (0.14, 0.92)], (px, 0, 0.82), X, GREEN, 24, ref=Z)
    for k in range(7):
        hard.ring(b, (px + 0.1 + k * 0.085, 0, 0.82), X, 0.3, 0.37, 0.035, GREEN, seg=24, ch=0.008, ref=Z)
    hard.lathe(b, [(0.14, 0.9), (0.45, 0.9), (0.47, 0.94), (0.47, 1.1), (0.45, 1.14), (0.2, 1.2), (0.0, 1.2)], (px, 0, 0.82), X, GREEN, 28, ref=Z)
    hard.ring(b, (px + 0.88, 0, 0.82), X, 0.3, 0.52, 0.05, BRASS, seg=28, ch=0.01, ref=Z)
    hard.bolt_circle(b, (px + 0.93, 0, 0.82), X, 0.49, 10, 0.02, BARE, ref=Z)
    for x in (1.15, 1.6, 2.0):
        hard.cbox(b, (x - 0.06, -0.3, 0.4), (x + 0.06, 0.3, 0.56), GREEN, 0.015)
    hard.lathe(b, [(0, -0.01), (0.11, -0.01), (0.11, 0.03), (0.1, 0.04), (0.088, 0.04), (0.086, 0.03)], (1.5, 0.33, 1.05), Y, BRASS, 20)
    hard.lathe(b, [(0.086, 0.03), (0.05, 0.034), (0, 0.035)], (1.5, 0.33, 1.05), Y, GLASSD, 20)
    b.tube([(1.5, 0.2, 0.9), (1.5, 0.3, 1.0), (1.5, 0.33, 1.05)], 0.02, BRASS, sides=8)
    # discharge to the sprinkler mast
    mx, my = 2.35, -0.35
    b.tube(core.catmull([V(p) for p in ((2.05, 0, 1.2), (2.05, 0, 1.55), (2.15, -0.15, 1.8), (mx, my, 2.0))], 4), 0.07, BRASS, sides=10)
    hard.lathe(b, [(0, 0), (0.2, 0), (0.2, 0.044), (0.09, 0.104), (0.07, 0.304)], (mx, my, 0.296), Z, BRASS, 14)
    b.tube([(mx, my, 0.55), (mx, my, 6.3)], 0.055, STEEL, sides=12)
    for z in (2.0, 4.2):
        hard.ring(b, (mx, my, z - 0.06), Z, 0.04, 0.09, 0.12, BRASS, seg=12, ch=0.012)
    for (ex, ey) in ((2.7, 1.1), (2.7, -1.15), (0.9, -1.15)):
        rod(b, (ex, ey, 0.3), (mx, my, 4.2), 0.012, BARE, sides=5)
    hard.sphere(b, (mx, my, 6.35), 0.13, BRASS, 12, 7)
    hard.lathe(b, [(0.06, 0), (0.08, 0.1), (0.03, 0.18), (0.02, 0.36), (0, 0.4)], (mx, my, 6.45), Z, BRASS, 8)
    for k in range(4):
        a = math.pi / 2 * k + 0.35
        ca, sa = math.cos(a), math.sin(a)
        L = 1.1 if k % 2 == 0 else 0.75
        pts = [V((mx, my, 6.35)), V((mx + ca * L * 0.45, my + sa * L * 0.45, 6.33)), V((mx + ca * L * 0.85, my + sa * L * 0.85, 6.36)),
               V((mx + ca * L, my + sa * L, 6.5))]
        b.tube(core.catmull(pts, 4), 0.028, BRASS, sides=8)
        hard.lathe(b, [(0.028, 0), (0.06, 0.08), (0.05, 0.11), (0.0, 0.12)], pts[-1], (pts[-1] - pts[-2]).normalized(), BRASS, 8)
    ring_tube(b, (mx, my, 6.33), 0.42, 0.016, BRASS, n=20, sides=5)
    # the garden takes it back
    radial = lambda p: V((p.x - tx, p.y, 0.001))   # noqa: E731
    pts = []
    for i in range(18):
        t = i / 17
        a = math.radians(205 - 150 * t)
        pts.append(V((tx + (R + 0.08) * math.cos(a), (R + 0.08) * math.sin(a), 0.35 + 3.0 * t)))
    creeper(b, rng, pts, 0.05, 0.02, 0.13, 0.36, 0.15, out=radial, smooth=3)
    clump(b, rng, (tx - 0.35, 0.35, 3.75), (0.7, 0.6, 0.4), 26, 0.36, 0.15, core_k=0.5)
    for (x, y, n) in ((-2.55, 1.0, 9), (0.55, 1.12, 7), (2.6, 0.9, 8)):
        for _ in range(n):
            a_ = rng.uniform(0, 6.28)
            el = rng.uniform(0.5, 1.2)
            leaf(b, (x, y, 0.3), V((math.cos(a_) * math.cos(el), math.sin(a_) * math.cos(el), math.sin(el))), Z, rng.uniform(0.3, 0.55),
                 0.07, FERN, droop=rng.uniform(0.3, 0.6), shade=(0.5, 1.0))
    for (x, y) in ((-2.3, 1.2), (1.9, 1.2), (-0.4, 1.22)):
        for _ in range(4):
            s = rng.uniform(0.08, 0.16)
            ellipsoid(b, (x + rng.uniform(-0.3, 0.3), y + rng.uniform(-0.05, 0.04), 0.3), (s, s * 0.7, s * 0.45), MOSS, 8, 5,
                      shade=rng.uniform(0.6, 0.95), lump=0.25, seed=rng.uniform(0, 30))
    trim_foliage(b, lo=(None, None, 0.0))
    return core.finalize(b, sharp_angle=50.0)


# ----------------------------------------------------------------------------------------------
# 7. Small things on the walkways
# ----------------------------------------------------------------------------------------------
def build_bush():
    """Flowering bush in a brass-banded white tub, 1.3 m, warm flowers."""
    b = builder("gh_deco_a")
    rng = random.Random(83)
    tub(b, 0.27, 0.33, 0.36, bands=2, seg=20, feet=3, rivet_r=0.011)
    for k in range(4):
        a = 2 * math.pi * k / 4 + 0.4
        stem(b, [V((0.03 * math.cos(a), 0.03 * math.sin(a), 0.3)), V((0.12 * math.cos(a), 0.12 * math.sin(a), 0.55)),
                 V((0.2 * math.cos(a), 0.2 * math.sin(a), 0.75))], 0.022, 0.01, VINE, sides=5, shade=(0.4, 0.7))
    c, rad = V((0, 0, 0.82)), V((0.5, 0.46, 0.38))
    clump(b, rng, c, rad, 74, 0.27, 0.105, core_k=0.6)
    for i in range(20):
        while True:
            d = V((rng.gauss(0, 1), rng.gauss(0, 1), rng.gauss(0, 1))).normalized()
            if d.z > -0.25:
                break
        p = c + V((d.x * rad.x, d.y * rad.y, d.z * rad.z)) * rng.uniform(0.98, 1.12)
        flower(b, rng, p, d + Z * 0.3, rng.uniform(0.065, 0.09), FWARM)
    trim_foliage(b, lo=(None, None, 0.0))
    return core.finalize(b, sharp_angle=60.0)


def build_broadleaf():
    """Broad-leaf plant in a square white planter with brass corners, 1.3 m."""
    b = builder("gh_deco_b")
    rng = random.Random(89)
    hard.cbox(b, (-0.27, -0.27, 0.03), (0.27, 0.27, 0.42), WHITE, 0.015)
    hard.cbox(b, (-0.3, -0.3, 0.36), (0.3, 0.3, 0.44), WHITE, 0.012)
    hard.cbox(b, (-0.24, -0.24, 0.40), (0.24, 0.24, 0.455), SOIL, 0.015)
    for sx in (-1, 1):
        for sy in (-1, 1):
            hard.cbox(b, (sx * 0.265 - 0.035, sy * 0.265 - 0.035, 0.0), (sx * 0.265 + 0.035, sy * 0.265 + 0.035, 0.34), BRASS, 0.008)
    hard.plate(b, hard.rrect(-0.11, -0.04, 0.11, 0.04, 0.01), 0.01, BRASS, m=Matrix.Translation((0, 0.279, 0.2)) @ XZ, ch=0.002)
    base = V((0, 0, 0.45))
    n = 14
    for i in range(n):
        a = 2.39996 * i + rng.uniform(-0.2, 0.2)
        inner = i >= 8
        el = math.radians(rng.uniform(62, 80) if inner else rng.uniform(36, 54))
        d = V((math.cos(a) * math.cos(el), math.sin(a) * math.cos(el), math.sin(el)))
        pet = rng.uniform(0.12, 0.2) if inner else rng.uniform(0.14, 0.2)
        p1 = base + d * pet
        stem(b, [base + V((d.x, d.y, 0)) * 0.03, base + d * (pet * 0.5), p1], 0.016, 0.011, LUSH, sides=5, shade=(0.55, 0.85))
        L = rng.uniform(0.38, 0.5) if inner else rng.uniform(0.44, 0.54)
        leaf(b, p1, d, Z, L, L * 0.40, LUSH, droop=rng.uniform(0.15, 0.3) if inner else rng.uniform(0.55, 0.85), seg=9,
             shade=(0.62 if inner else 0.5, 1.0), fold=0.12)
    for (dx, dy, h) in ((0.05, 0.03, 0.78), (-0.06, -0.02, 0.62)):       # flower spikes
        top = base + V((dx * 2, dy * 2, h))
        stem(b, [base + V((dx, dy, 0)), base + V((dx * 1.4, dy * 1.4, h * 0.5)), top], 0.012, 0.006, LUSH, sides=5, shade=(0.6, 0.9))
        for k in range(7):
            t = k / 6
            p = top - Z * (0.3 * t) + V((math.cos(k * 2.4), math.sin(k * 2.4), 0)) * (0.02 + 0.03 * t)
            bloom(b, p, 0.028 + 0.022 * t, FCOOL, shade=lerp(1.0, 0.75, t))
    trim_foliage(b, lo=(None, None, 0.0))
    return core.finalize(b, sharp_angle=60.0)


def build_crate():
    """A slatted white crate with a brass watering can on it and a tray of seedlings beside it, 0.75 m."""
    b = builder("gh_deco_c")
    rng = random.Random(97)
    cx0, cx1, cy, ch_ = -0.62, 0.02, 0.22, 0.36
    for x in (cx0 + 0.02, cx1 - 0.02):
        for y in (-cy + 0.02, cy - 0.02):
            hard.cbox(b, (x - 0.022, y - 0.022, 0), (x + 0.022, y + 0.022, ch_ - 0.02), WHITE, 0.005)
    for k in range(3):
        z = 0.03 + k * 0.11
        for y in (-cy, cy - 0.016):
            hard.cbox(b, (cx0, y, z), (cx1, y + 0.016, z + 0.085), WHITE, 0.005)
        for x in (cx0, cx1 - 0.016):
            hard.cbox(b, (x, -cy + 0.018, z + 0.003), (x + 0.016, cy - 0.018, z + 0.082), WHITE, 0.005)
    hard.cbox(b, (cx0 + 0.02, -cy + 0.02, 0.035), (cx1 - 0.02, cy - 0.02, 0.3), RUBBER, 0.004)
    for k in range(5):
        y = -cy + k * (2 * cy / 5)
        hard.cbox(b, (cx0 - 0.012, y + 0.004, ch_ - 0.022), (cx1 + 0.012, y + 2 * cy / 5 - 0.004, ch_), WHITE, 0.005)
    for (x, y) in ((cx0 + 0.02, cy - 0.005), (cx1 - 0.02, cy - 0.005)):
        hard.cbox(b, (x - 0.03, y, 0.1), (x + 0.03, y + 0.008, 0.26), BRASS, 0.003)
    # watering can
    o = V((-0.36, 0.0, ch_))
    hard.lathe(b, [(0, 0), (0.125, 0), (0.13, 0.012), (0.118, 0.22), (0.122, 0.235), (0.105, 0.24), (0.1, 0.225), (0.0, 0.225)], o, Z, BRASS, 20)
    hard.ring(b, o + Z * 0.1, Z, 0.12, 0.132, 0.02, BRASS, seg=20, ch=0.004)
    sp = [o + V((0.1, 0, 0.05)), o + V((0.2, 0, 0.11)), o + V((0.33, 0, 0.24)), o + V((0.43, 0, 0.345))]
    b.tube(sp, [0.03, 0.026, 0.02, 0.017], BRASS, sides=10)
    dr = (sp[-1] - sp[-2]).normalized()
    hard.lathe(b, [(0.017, -0.01), (0.05, 0.035), (0.052, 0.045), (0.0, 0.055)], sp[-1], dr, BRASS, 12)
    hd = [o + V((-0.1, 0, 0.06)), o + V((-0.21, 0, 0.12)), o + V((-0.22, 0, 0.26)), o + V((-0.12, 0, 0.35)), o + V((0.0, 0, 0.33)),
          o + V((0.07, 0, 0.235))]
    b.tube(core.catmull(hd, 4), 0.011, BRASS, sides=8)
    rod(b, o + V((0.09, 0, 0.2)), o + V((0.3, 0, 0.21)), 0.007, BRASS, sides=5)
    # seedling tray on the floor
    tx0, tx1, ty = 0.14, 0.66, 0.17
    hard.cbox(b, (tx0, -ty, 0), (tx1, ty, 0.075), WHITE, 0.008)
    hard.cbox(b, (tx0 + 0.02, -ty + 0.02, 0.04), (tx1 - 0.02, ty - 0.02, 0.088), SOIL, 0.008)
    hard.cbox(b, (tx0 + 0.16, ty - 0.002, 0.02), (tx0 + 0.36, ty + 0.006, 0.058), BRASS, 0.002)
    for i in range(6):
        for j in range(4):
            p = V((tx0 + 0.06 + i * 0.08, -ty + 0.055 + j * 0.077, 0.086))
            h = rng.uniform(0.04, 0.085)
            stem(b, [p, p + V((rng.uniform(-0.01, 0.01), rng.uniform(-0.01, 0.01), h))], 0.003, 0.002, LUSH, sides=3, shade=(0.6, 0.9))
            a = rng.uniform(0, 3.14)
            for s in (0, math.pi):
                leaf(b, p + Z * h, V((math.cos(a + s), math.sin(a + s), 0.5)), Z, rng.uniform(0.04, 0.062), 0.016, LUSH, droop=0.3, seg=2,
                     shade=(0.7, 1.0))
    # a small fern growing by the crate
    for _ in range(9):
        a_ = rng.uniform(0, 6.28)
        el = rng.uniform(0.5, 1.2)
        leaf(b, (cx0 - 0.06, 0.12, 0.0), V((math.cos(a_) * math.cos(el), math.sin(a_) * math.cos(el), math.sin(el))), Z, rng.uniform(0.13, 0.22),
             0.045, FERN, droop=rng.uniform(0.3, 0.6), shade=(0.5, 1.0))
    trim_foliage(b, lo=(None, None, 0.0))
    return core.finalize(b, sharp_angle=50.0)


# ----------------------------------------------------------------------------------------------
# 8. Hanging things
# ----------------------------------------------------------------------------------------------
def hook(b, r=0.05):
    """Brass ceiling rose and ring at the origin."""
    hard.lathe(b, [(0, 0), (r * 1.6, 0), (r * 1.6, 0.012), (r * 0.9, 0.04), (r * 0.4, 0.05), (0, 0.05)], (0, 0, 0), (0, 0, -1), BRASS, 14)
    ring_xz(b, (0, 0, -0.05 - r * 0.9), r * 0.9, r * 0.2)


def build_hang_vines():
    """Flowering vines, 4.9 m: six leafy strands with Flower_Cool racemes."""
    b = builder("gh_hang_a")
    rng = random.Random(101)
    hook(b)
    ellipsoid(b, (0, 0, -0.16), (0.09, 0.07, 0.07), VINE, 8, 5, shade=0.45, lump=0.3)
    specs = ((0.0, 4.75, 0.16, 0.4), (0.06, 3.9, -0.30, 1.7), (-0.07, 3.2, 0.42, 3.1), (0.1, 2.5, -0.5, 4.4), (-0.1, 1.7, 0.62, 5.3),
             (0.03, 1.1, -0.2, 0.9))
    for (dx, L, drift, ph) in specs:
        n = max(8, int(L / 0.28))
        pts = []
        for i in range(n + 1):
            t = i / n
            pts.append(V((dx + drift * t + 0.1 * math.sin(ph + t * L * 1.6) * (0.3 + 0.7 * t), 0.06 * math.sin(ph * 1.7 + t * L * 1.2) * t,
                          -0.16 - L * t)))
        rs = creeper(b, rng, pts, 0.014, 0.005, 0.125, 0.2, 0.085, out=Y, sides=4, smooth=3, hang=1.0)
        for p in rs[3::4]:
            raceme(b, rng, p + V((0, 0.03, -0.05)), rng.uniform(0.28, 0.42), 0.062, FCOOL, n=4)
    return core.finalize(b, sharp_angle=60.0)


def build_hang_basket():
    """Hanging basket on three brass chains, 5.3 m: a moss-lined brass basket with a flowering
    bush on top and trailing strands below."""
    b = builder("gh_hang_b")
    rng = random.Random(107)
    hook(b)
    zr, R = -2.7, 0.44
    for k in range(3):
        a = 2 * math.pi * k / 3 + 0.5
        top, bot = V((0, 0, -0.12)), V((R * math.cos(a), R * math.sin(a), zr))
        n = 26
        for i in range(n):           # links: alternating flats so it reads as chain
            p0, p1 = top.lerp(bot, i / n), top.lerp(bot, (i + 1) / n)
            b.tube([p0, p1], 1.0, BRASS, sides=4, profile=SQ, up=Y if i % 2 else X, scale_xy=[(0.016, 0.005)] * 2, smooth=False)
    hard.lathe(b, [(R + 0.02, 0.0), (R + 0.02, -0.03), (R * 0.93, -0.16), (R * 0.72, -0.31), (R * 0.4, -0.41), (0.0, -0.44)][::-1], (0, 0, zr), Z,
               MOSS, 20)
    hard.ring(b, (0, 0, zr - 0.02), Z, R - 0.01, R + 0.035, 0.04, BRASS, seg=20, ch=0.01)
    for k in range(10):
        a = 2 * math.pi * k / 10
        pts = [V((r * math.cos(a), r * math.sin(a), zr + z)) for (r, z) in ((R + 0.028, -0.02), (R * 0.95, -0.16), (R * 0.74, -0.315), (R * 0.42, -0.42), (0.02, -0.455))]
        b.tube(pts, 0.008, BRASS, sides=5)
    hard.lathe(b, [(0, 0), (0.04, 0), (0.05, 0.03), (0.02, 0.07), (0, 0.11)], (0, 0, zr - 0.445), (0, 0, -1), BRASS, 8)
    hard.lathe(b, [(0, 0.0), (R - 0.02, 0.0), (0, 0.06)][::-1], (0, 0, zr - 0.03), Z, SOIL, 14)
    c, rad = V((0, 0, zr + 0.22)), V((0.52, 0.52, 0.34))
    clump(b, rng, c, rad, 46, 0.27, 0.105, core_k=0.6)
    for i in range(11):
        while True:
            d = V((rng.gauss(0, 1), rng.gauss(0, 1), rng.gauss(0, 1))).normalized()
            if d.z > -0.1:
                break
        flower(b, rng, c + V((d.x * rad.x, d.y * rad.y, d.z * rad.z)) * rng.uniform(1.0, 1.12), d + Z * 0.3, rng.uniform(0.06, 0.085), FWARM)
    radial = lambda p: V((p.x, p.y, 0.001)) if abs(p.x) + abs(p.y) > 1e-3 else Y   # noqa: E731
    for k in range(9):
        a = 2 * math.pi * (k + rng.uniform(-0.3, 0.3)) / 9
        L = rng.uniform(0.9, 2.5)
        ca, sa = math.cos(a), math.sin(a)
        pts = [V((0.3 * ca, 0.3 * sa, zr + 0.08)), V((0.5 * ca, 0.5 * sa, zr + 0.05))]
        for i in range(1, 6):
            t = i / 5
            pts.append(V(((0.52 + 0.06 * math.sin(t * 4 + k)) * ca, (0.52 + 0.06 * math.sin(t * 4 + k)) * sa, zr - L * t)))
        creeper(b, rng, pts, 0.01, 0.004, 0.1, 0.17, 0.075, out=radial, sides=4, smooth=3, hang=1.0)
    return core.finalize(b, sharp_angle=60.0)


# ----------------------------------------------------------------------------------------------
# 9. Foreground
# ----------------------------------------------------------------------------------------------
def palm_frond(b, rng, base, az, L, lean0, lean1, pairs=22, pinna=0.6, mat=LUSH):
    """One big feather frond: an arching rachis with paired drooping leaflets."""
    out = V((math.cos(az), math.sin(az), 0))
    side = Z.cross(out).normalized()
    n = 18
    pts, tans = [], []
    p = V(base)
    for i in range(n + 1):
        t = i / n
        th = math.radians(lerp(lean0, lean1, t ** 1.3))
        d = (out * math.sin(th) + Z * math.cos(th)).normalized()
        pts.append(p.copy())
        tans.append(d)
        p = p + d * (L / n)
    stem(b, pts, 0.045, 0.008, VINE, sides=6, shade=(0.4, 0.8))
    for k in range(pairs):
        t = lerp(0.2, 0.98, (k + 0.5) / pairs)
        fi = t * n
        i0 = min(int(fi), n - 1)
        q = pts[i0].lerp(pts[i0 + 1], fi - i0)
        tan = tans[i0]
        up = tan.cross(side).normalized()
        if up.z < 0:
            up = -up
        env = math.sin(math.pi * t ** 0.8) ** 0.7
        for s in (1, -1):
            d = (side * s + tan * rng.uniform(0.45, 0.7) - Z * rng.uniform(0.0, 0.25)).normalized()
            leaf(b, q, d, up, pinna * env * rng.uniform(0.85, 1.1), pinna * 0.1, mat, droop=rng.uniform(0.25, 0.55), seg=3,
                 shade=(lerp(0.4, 0.7, t), 1.0), fold=0.35)
    return pts


def build_fg_palm():
    """Foreground: a cluster of seven big palm fronds leaning to the right from a stubby trunk, 4.6 m."""
    b = builder("gh_fg_a")
    rng = random.Random(113)
    f = hard.lathe(b, [(0, 0), (0.30, 0), (0.33, 0.12), (0.27, 0.5), (0.2, 0.74), (0, 0.8)], (0, 0, 0), Z, VINE, 14)
    b.set_color(f, grey(0.7))
    for k in range(26):          # old leaf bases up the trunk, like a pineapple
        a = 2.39996 * k
        z = 0.06 + 0.026 * k
        r = lerp(0.31, 0.2, z / 0.75)
        d = V((math.cos(a) * 0.55, math.sin(a) * 0.55, 0.83))
        leaf(b, (r * 0.9 * math.cos(a), r * 0.9 * math.sin(a), z), d, V((math.cos(a), math.sin(a), 0.2)), 0.24, 0.085, VINE, droop=-0.25,
             seg=3, shade=(0.55, 1.0), fold=0.3)
    specs = ((8, 4.6, 6, 62), (35, 4.3, 10, 78), (-20, 4.0, 12, 88), (62, 3.6, 16, 96), (150, 3.4, 10, 70), (-65, 3.2, 20, 104),
             (112, 3.0, 14, 86), (200, 2.6, 18, 92), (-110, 2.9, 12, 80), (20, 3.3, 3, 40))
    for (azd, L, l0, l1) in specs:
        palm_frond(b, rng, (0, 0, 0.62), math.radians(azd), L, l0, l1, pairs=27, pinna=0.8)
    trim_foliage(b, lo=(None, None, 0.0))
    return core.finalize(b, sharp_angle=60.0, weighted=False)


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

job("gh_bg_wall_panel_8x8", build_wall, "background",
    "lower-left corner of the front face: x 0..8, z 0..8, y -1.2..0; tiles in X and Z",
    "Greenhouse wall: deep white posts at x = 0, 4, 8, panelled spandrel band with two brass louvre vents, two bays "
    "of 6 x 3 tall frosted panes, an arched fanlight with a brass hub and keystone per bay, round brass "
    "ventilators, a brass irrigation line with droppers, climbers with Flower_Cool racemes. Twelve panes are "
    "missing or broken: those are real holes through the wall. Counterpart of bg_wall_panel_8x8.",
    dict(day_az=72, day_el=8, lens=50), tile_size_m=[8, 1.2, 8])
job("gh_bg_a", build_dome, "far", "ground center",
    "Great glass dome on a sixteen-bay drum, 27 m tall, 21 m across: arched heads, cornice with brass balls, ribbed "
    "dome with a lantern and brass finial, a vestibule on the camera side (+Y), a tree grown out through a hole "
    "in the roof, a flowering climber up the drum. About one pane in ten is gone (real holes).",
    dict(day_az=72, day_el=6, lens=50))
job("gh_bg_b", build_palm_house, "far", "ground center",
    "Palm house, 51 m long, 23 m tall: barrel-vaulted pavilion with fan-glazed gables and a clerestory ridge "
    "between two lower naves with round apses; arched ribs, brass ridge rods and finials, palms through the roof, "
    "a climber over the right nave. Front is +Y.",
    dict(day_az=72, day_el=6, lens=50))
job("gh_bg_c", build_water_tower, "far", "ground center",
    "Water tower, 26.4 m: white tank with brass bands and a Hull_Green conical roof with a brass weather vane on "
    "four braced legs, railed balcony, brass riser with a valve, ladder, an Emissive_Line level gauge on the "
    "camera side (+Y), vines winding up the legs and hanging off the balcony.",
    dict(day_az=72, day_el=6, lens=50))

job("gh_prop_a", build_tree, "prop", "floor center (under the tub)",
    "Huge tree in a riveted white tub with brass bands, 9 m tall, 7 m across: roots over the rim, eight masses of "
    "big leaves, oranges (Flower_Warm), aerial roots. Stands behind the play area.", dict(day_az=68, day_el=8))
job("gh_prop_b", build_trellis, "prop", "floor center (under the planter)",
    "Trellis tower, 7.3 m: white lattice obelisk with a brass ball in a 2 m brass-cornered planter, three climbers "
    "wound round it with Flower_Cool and Flower_Warm blooms.", dict(day_az=68, day_el=8))
job("gh_prop_c", build_racks, "prop", "floor center",
    "Planter racks, 5.3 m tall, 4.4 m wide, 1.4 m deep: four trays of plants on a white frame with ladder ends, a "
    "Light_Panel grow light over each tray, brass manifold with a tap per tray, trailers over the front edges.",
    dict(day_az=68, day_el=8))
job("gh_prop_d", build_pump, "prop", "floor center (under the plinth)",
    "Irrigation pump on a 5.6 x 2.5 m concrete plinth: steel tank with brass bands, manhole and an Emissive_Line "
    "sight glass, a smaller white tank, Hull_Green motor pump with a brass flange and gauge, brass pipework with "
    "valves, a guyed 6.9 m sprinkler mast with two arms. A climber on the big tank, ferns and moss at the foot.",
    dict(day_az=68, day_el=10))
job("gh_deco_a", build_bush, "deco", "floor center",
    "Flowering bush in a brass-banded white tub, 1.3 m: a mound of leaves with twenty open Flower_Warm flowers.",
    dict(day_az=62, day_el=14, lens=70))
job("gh_deco_b", build_broadleaf, "deco", "floor center",
    "Broad-leaf plant in a square white planter with brass corners and a label, 1.3 m: eleven big arching leaves.",
    dict(day_az=62, day_el=14, lens=70))
job("gh_deco_c", build_crate, "deco", "floor center",
    "Slatted white crate with a brass watering can on it, a tray of 24 seedlings and a small fern beside it, 0.75 m.",
    dict(day_az=62, day_el=16, lens=70))
job("gh_hang_a", build_hang_vines, "hanging", "top (brass ceiling hook); hangs down -Z",
    "Flowering vines, 4.9 m: six leafy strands from a brass hook with hanging Flower_Cool racemes.",
    dict(day_az=68, day_el=2, ground=False))
job("gh_hang_b", build_hang_basket, "hanging", "top (brass ceiling hook); hangs down -Z",
    "Hanging basket, 5.3 m: three brass chains down to a moss-lined brass basket at z = -2.7, a bush with "
    "Flower_Warm flowers on top, nine trailing strands below.", dict(day_az=68, day_el=2, ground=False))
job("gh_fg_a", build_fg_palm, "foreground", "floor center (under the trunk)",
    "Foreground palm: eight feather fronds up to 4.6 m from a stubby trunk, leaning toward +X. Place it close to "
    "the camera; mirror it in X for the other side.", dict(day_az=75, day_el=8))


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
        _SPIN[0] = 0.0               # every asset builds the same whatever was built before it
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
    ex = dict(lit=False, day_exposure=-0.6)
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
        preview.shots(objs, args, "gh_assembly_tiles", day_az=70, day_el=16, lens=50, **ex)
        for o in objs:
            bpy.data.objects.remove(o)
    if not args.only or "gh_assembly" in args.only:
        # the level as the game shows it: ground strip (top at z = 0) with the walkway edge, a
        # floating walkway, lamps, dressing, props behind the play plane, the back wall, far pieces,
        # hanging things and a foreground palm, with robot_body for scale
        g = []
        for (n, x, z) in (("gh_hull_block_4x2_a", 0, -2), ("gh_hull_block_2x2_b", 4, -2), ("gh_hull_block_4x2_b", 6, -2),
                          ("gh_hull_block_2x2_a", 10, -2), ("gh_hull_block_4x1", 12, -1), ("gh_hull_block_2x1", 12, -2),
                          ("gh_hull_block_1x1", 14, -2), ("gh_hull_block_1x1", 15, -2), ("gh_hull_block_2x1", 16, -1),
                          ("gh_hull_block_2x1", 16, -2), ("gh_hull_block_2x2_b", 18, -2), ("gh_hull_block_4x2_a", 20, -2)):
            g.append(P(n, x, z))
        g += [P("gh_hull_top_trim_1", x, 0) for x in range(24)]
        g += [P("gh_hull_edge_cap", 24, z) for z in (-2, -1)] + [P("gh_hull_edge_cap_l", 0, z) for z in (-2, -1)]
        g += [P("gh_platform_grate_3", 6.5, 3.0), P("gh_platform_grate_2", 15.5, 3.6)]
        g += [P("gh_lamp_post", 3.2, 0.1, -0.55), P("gh_lamp_post", 18.6, 0.1, -0.55)]
        g += [P("gh_deco_a", 8.0, 3.0, 0.3), P("gh_deco_a", 21.6, 0.1, -0.35, 2.0), P("gh_deco_b", 13.3, 0.1, -0.4),
              P("gh_deco_b", 1.2, 0.1, -0.45, 1.3), P("gh_deco_c", 10.6, 0.1, -0.3), P("gh_deco_c", 16.6, 3.6, -0.2, 3.14)]
        g += [P("gh_prop_a", 5.0, 0.0, -2.0), P("gh_prop_d", 11.6, 0.0, -1.9), P("gh_prop_b", 16.6, 0.0, -2.0),
              P("gh_prop_c", 21.3, 0.0, -2.15)]
        g += [P("gh_bg_wall_panel_8x8", x, -2.0, -3.05) for x in (-8, 0, 8, 16, 24)]
        frame = list(g)
        g += [P("gh_bg_wall_panel_8x8", x, 6.0, -3.05) for x in (-8, 16, 24)]
        g += [P("gh_hang_a", 1.6, 9.0, 0.3), P("gh_hang_b", 12.6, 9.6, -0.4), P("gh_hang_a", 22.6, 9.3, -0.2, 2.2)]
        g += [P("gh_bg_a", 8.5, -2.0, -40.0), P("gh_bg_c", 30.0, -2.0, -34.0), P("gh_bg_b", -22.0, -2.0, -55.0)]
        g += [P("gh_fg_a", 23.0, -2.0, 4.5), P("gh_fg_a", 0.6, -2.0, 5.0, 3.14)]
        rb = os.path.join(args.out, "robot_body.glb")
        if os.path.exists(rb):
            before = set(bpy.data.objects)
            bpy.ops.import_scene.gltf(filepath=rb)
            for o in set(bpy.data.objects) - before:
                if o.parent is None:
                    o.rotation_mode = "XYZ"
                    o.location = core.scene_pos((9.3, 0.25, 1.45))
                    o.rotation_euler = (0, 0, -0.5)          # yawed toward the camera so the eye shows
                    print("[assembly] robot_body at", tuple(o.location), "dims", tuple(o.dimensions))
                g.append(o)
        close = [o for o in g if o.type == "MESH" and 5.9 < o.location.x < 15.9 and abs(o.location.y) < 1.0 and o.location.z > -2.5]
        sc = preview._scene(args)
        preview._wire_vertex_color([o for o in g if o.type == "MESH"])
        keep = {o.name for o in g}
        for o in sc.objects:
            o.hide_render = o.name not in keep
        for (name, az, el, lens, objs) in (("gh_assembly", 90.0, 3.0, 40.0, frame), ("gh_assembly_close", 74.0, 7.0, 50.0, close)):
            preview._clear_helpers()
            preview._world(True)
            sc.view_settings.exposure = -0.5
            sun = preview._light("PvSun", "SUN", (0, 0, 10), (1.0, 0.95, 0.88), 3.6)
            a, e = math.radians(128), math.radians(46)
            dvec = Vector((math.cos(e) * math.cos(a), -math.cos(e) * math.sin(a), math.sin(e)))
            sun.rotation_euler = (-dvec).to_track_quat("-Z", "Y").to_euler()
            preview._plane("PvGround", [(-400, -400, -2.0), (400, -400, -2.0), (400, 400, -2.0), (-400, 400, -2.0)], (0.30, 0.34, 0.26))
            preview._camera(objs, az, el, lens, 0.98)
            preview._render(os.path.join(args.out, "previews", name + "_day.jpg"))
        preview._clear_helpers()
        for o in g:
            bpy.data.objects.remove(o)
        for o in sc.objects:
            o.hide_render = False


if __name__ == "__main__":
    main()
