"""SPARK gameplay objects.

  crystal_dash       floating faceted crystal cluster, 0.62 m tall; origin: center
  mote_lantern       collectible: a faceted light capsule in a brass cage, 0.25 m; origin: center
  checkpoint_beacon  2 m pylon with a caged lamp head and light strips; origin: bottom center
  spikes_1           1 m wide bed of spikes, 0.5 m tall; origin: x = 0 (left), y = 0, z = 0 (floor)
  gate_exit          4 m doorway frame facing the camera; origin: bottom center of its back plane
  emitter_laser      projector block for a light barrier; origin: center of its mounting face,
                     the barrier leaves the slit along +Z
"""
import math
import os
import random
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import bmesh  # noqa: E402
from mathutils import Matrix, Vector  # noqa: E402

from kit import core, hard, preview  # noqa: E402
from kit.core import V, lerp  # noqa: E402
from kit.panel import Block  # noqa: E402

DARK, RUST, GREEN, BARE, BRASS = "Hull_Dark", "Hull_Rust", "Hull_Green", "Metal_Bare", "Metal_Brass"
LAMP, LINE, CORE = "Emissive_Lamp", "Emissive_Line", "Emissive_Core"
XZ = Matrix(((1, 0, 0, 0), (0, 0, -1, 0), (0, 1, 0, 0), (0, 0, 0, 1)))   # local (x, y, z) -> world (x, -z, y)
X, Y, Z = V((1, 0, 0)), V((0, 1, 0)), V((0, 0, 1))


def crystal_shard(b, base, axis, length, radius, mat="Crystal", sides=6, rng=None, tip=0.42, tail=0.22, skew=0.25):
    """Double-terminated crystal: an irregular prism whose ends break in two tiers of facets
    (a shoulder, then the point). All facets are flat."""
    rng = rng or random.Random(1)
    m = hard.axis_matrix(base, axis)
    rad = [radius * rng.uniform(0.80, 1.10) for _ in range(sides)]
    ang = [2 * math.pi * (k + rng.uniform(-0.16, 0.16)) / sides for k in range(sides)]
    z_lo, z_hi = length * tail, length * (1 - tip)
    off = [rng.uniform(-0.05, 0.05) * length for _ in range(sides)]

    def ring(scale, z, jitter, turn=0.0):
        return b.verts([m @ V((rad[k] * scale * math.cos(ang[k] + turn), rad[k] * scale * math.sin(ang[k] + turn),
                               z + off[k] * jitter)) for k in range(sides)])

    r_tail = ring(0.50, z_lo * 0.42, 0.3)
    r_lo = ring(0.90, z_lo, 0.5)
    r_hi = ring(1.00, z_hi, 1.0)
    r_sh = ring(0.56, z_hi + (length - z_hi) * 0.50, 0.5)
    vt = b.bm.verts.new(m @ V((radius * rng.uniform(-skew, skew), radius * rng.uniform(-skew, skew), length)))
    vb = b.bm.verts.new(m @ V((radius * rng.uniform(-skew, skew) * 0.5, radius * rng.uniform(-skew, skew) * 0.5, 0.0)))
    faces = []
    for k in range(sides):
        k2 = (k + 1) % sides
        for lo, hi in ((r_tail, r_lo), (r_lo, r_hi), (r_hi, r_sh)):
            faces.append(b.face([lo[k], lo[k2], hi[k2]], mat))
            faces.append(b.face([lo[k], hi[k2], hi[k]], mat))
        faces.append(b.face([r_sh[k], r_sh[k2], vt], mat))
        faces.append(b.face([r_tail[k2], r_tail[k], vb], mat))
    hard.orient(b, faces)
    for f in faces:
        for e in f.edges:
            e.smooth = False
    b.uv_box(faces)
    return faces


def build_crystal():
    b = core.Builder("crystal_dash")
    rng = random.Random(7)
    # one tall point with a crown of smaller crystals drifting around its waist
    crystal_shard(b, V((0, 0, -0.31)), V((0.03, 0.01, 1.0)), 0.62, 0.098, rng=rng, sides=6, tip=0.40, tail=0.30, skew=0.12)
    n = 5
    for i in range(n):
        a = 2 * math.pi * i / n + 0.35
        rr = 0.165 + 0.02 * math.sin(i * 2.1)
        ln = (0.30, 0.22, 0.27, 0.19, 0.25)[i]
        zc = (-0.02, 0.07, -0.09, 0.03, 0.10)[i]
        out = V((math.cos(a), math.sin(a), 0))
        tan = V((-math.sin(a), math.cos(a), 0))
        ax = (Z + out * 0.20 + tan * 0.10).normalized()
        base = out * rr + Z * (zc - ln / 2) - out * 0.03
        crystal_shard(b, base, ax, ln, 0.036 + 0.006 * math.cos(i * 1.7), rng=rng, sides=5, tip=0.42, tail=0.30, skew=0.2)
    for (p, ax, ln, r) in ((V((-0.10, 0.20, 0.20)), V((0.1, 0.3, 1)), 0.075, 0.013),
                           (V((0.22, -0.11, -0.22)), V((0.3, -0.1, 1)), 0.09, 0.015),
                           (V((-0.21, -0.12, -0.16)), V((-0.3, 0.1, 1)), 0.065, 0.012)):
        crystal_shard(b, p, ax, ln, r, rng=rng, sides=4, tip=0.45, tail=0.3)
    return core.finalize(b, sharp_angle=1.0)


def build_mote():
    b = core.Builder("mote_lantern")
    rng = random.Random(3)
    # the light: a small six-sided capsule with pointed ends, flat facets
    crystal_shard(b, V((0, 0, -0.085)), Z, 0.17, 0.047, mat=CORE, rng=rng, tip=0.30, tail=0.30, skew=0.05)
    # brass cage: end caps, three bars, a carrying loop
    for s in (1, -1):
        hard.lathe(b, [(0.0, 0.066), (0.036, 0.066), (0.046, 0.074), (0.046, 0.084), (0.034, 0.094), (0.016, 0.100),
                       (0.016, 0.110), (0.0, 0.112)], (0, 0, 0), Z * s, BRASS, 14)
    for k in range(3):
        a = 2 * math.pi * k / 3 + 0.4
        pts = [V((0.043 * math.cos(a), 0.043 * math.sin(a), z)) + V((0.014 * math.cos(a), 0.014 * math.sin(a), 0)) *
               math.cos(z / 0.08 * math.pi / 2) for z in (-0.078, -0.05, -0.02, 0.02, 0.05, 0.078)]
        b.tube(pts, 0.0042, BRASS, sides=6)
    ring = [V((0.02 * math.cos(a), 0, 0.118 + 0.02 * math.sin(a))) for a in [2 * math.pi * k / 14 for k in range(14)]]
    b.tube(ring + [ring[0]], 0.0045, BRASS, sides=6, caps=False, up=Y)
    return core.finalize(b, sharp_angle=40.0)


def build_beacon():
    b = core.Builder("checkpoint_beacon")
    # base: bolted foot with gussets
    hard.lathe(b, [(0, 0), (0.34, 0), (0.34, 0.035), (0.31, 0.06), (0.20, 0.06), (0.17, 0.10)], (0, 0, 0), Z, DARK, 6)
    hard.bolt_circle(b, V((0, 0, 0.06)), Z, 0.265, 6, 0.022, BARE, phase=math.pi / 6)
    # column: a tapering hexagonal pylon with three light channels
    R0, R1, z0, z1 = 0.165, 0.105, 0.09, 1.42
    hard.lathe(b, [(R0, z0), (R1, z1)], (0, 0, 0), Z, DARK, 6)
    for k in range(6):
        a = 2 * math.pi * (k + 0.5) / 6
        d = V((math.cos(a), math.sin(a), 0))
        ap0, ap1 = R0 * math.cos(math.pi / 6), R1 * math.cos(math.pi / 6)
        t = V((-math.sin(a), math.cos(a), 0))
        slope = math.atan2(R0 - R1, z1 - z0)
        m = core.frame_matrix(t, Z * math.cos(slope) - d * math.sin(slope), d * math.cos(slope) + Z * math.sin(slope),
                              d * ap0 + Z * z0)
        Lf = math.hypot(z1 - z0, ap0 - ap1)
        if k % 2 == 0:
            # light strip in a framed channel
            hard.cbox(b, (-0.034, 0.16, -0.006), (0.034, Lf - 0.14, 0.014), DARK, 0.005, m=m)
            hard.cbox(b, (-0.016, 0.20, 0.008), (0.016, Lf - 0.18, 0.020), LINE, 0.003, m=m)
        else:
            for u in (0.25, 0.55, 0.85, 1.12):
                hard.rivet(b, m @ V((0.0, u, 0)), m.to_3x3() @ Z, 0.012)
            hard.cbox(b, (-0.03, 0.34, -0.004), (0.03, 0.46, 0.012), BARE, 0.004, m=m)
        g = [(0.0, 0.0), (0.15, 0.0), (0.0, 0.20)]
        mg = Matrix.Translation(d * (ap0 - 0.02) + Z * 0.055) @ core.frame_matrix(d, Z, t, (0, 0, 0)) @ Matrix.Translation((0, 0, -0.009))
        hard.plate(b, g, 0.018, DARK, m=mg, ch=0.004)
    # collar rings
    for z, r in ((0.50, 0.150), (1.00, 0.128)):
        hard.ring(b, V((0, 0, z - 0.02)), Z, r - 0.03, r + 0.012, 0.04, BARE, seg=6, ch=0.006)
    # head: gallery, big lamp globe in a three-arm cradle, hood and finial
    hard.lathe(b, [(R1, z1), (0.15, z1 + 0.03), (0.21, z1 + 0.05), (0.22, z1 + 0.06), (0.22, z1 + 0.085), (0.17, z1 + 0.10),
                   (0.10, z1 + 0.105)], (0, 0, 0), Z, DARK, 24)
    gc = V((0, 0, z1 + 0.27))
    hard.sphere(b, gc, 0.185, LAMP, 28, 14, squash=1.0)
    for k in range(3):
        a = 2 * math.pi * k / 3 + math.pi / 6
        pts = []
        for i in range(13):
            t = i / 12
            ang = lerp(-math.pi * 0.42, math.pi * 0.42, t)
            rr = 0.205 * math.cos(ang) + 0.015
            pts.append(V((rr * math.cos(a), rr * math.sin(a), gc.z + 0.205 * math.sin(ang))))
        b.tube(pts, 0.014, BARE, sides=8)
    ring = [V((0.208 * math.cos(a), 0.208 * math.sin(a), gc.z)) for a in [2 * math.pi * k / 32 for k in range(32)]]
    b.tube(ring + [ring[0]], 0.012, BARE, sides=6, caps=False)
    zt = gc.z + 0.175
    hard.lathe(b, [(0.0, zt - 0.02), (0.10, zt - 0.02), (0.20, zt + 0.0), (0.245, zt + 0.012), (0.25, zt + 0.03), (0.12, zt + 0.085),
                   (0.05, zt + 0.10), (0.05, zt + 0.13), (0.07, zt + 0.14), (0.03, zt + 0.165), (0.012, zt + 0.17),
                   (0.012, zt + 0.26), (0.0, zt + 0.27)], (0, 0, 0), Z, DARK, 24)
    hard.sphere(b, V((0, 0, zt + 0.27)), 0.022, LINE, 10, 6)
    return core.finalize(b, sharp_angle=40.0), [0, 0, round(gc.z, 3)]


def build_spikes():
    b = core.Builder("spikes_1")
    rng = random.Random(11)
    # base: a riveted bed plate with a raised mounting rail per row
    blk = Block(b, (0.0, -0.5, 0.0), (1.0, 0.5, 0.06), mat=RUST, ch=0.01)
    top = blk["+z"]
    top.rivet_row(0.0625, 0.455, 0.9375, 0.455, 0.0, 0.125, 0.012)
    top.rivet_row(0.0625, -0.455, 0.9375, -0.455, 0.0, 0.125, 0.012)
    blk["+y"].rivet_row(0.0625, 0.03, 0.9375, 0.03, 0.0, 0.125, 0.010)
    blk.build()
    rows = ((0.32, 0.0), (0.0, 0.5), (-0.32, 0.0))
    for (y, off) in rows:
        hard.cbox(b, (0.0, y - 0.075, 0.05), (1.0, y + 0.075, 0.095), DARK, 0.012)
        n = 4
        for i in range(n if off == 0 else n + 1):
            x = (i + 0.5 - off) / n
            if x < 0.03 or x > 0.97:
                # half spikes at the tile ends would poke out of the tile; skip them
                continue
            h = rng.uniform(0.36, 0.435) if y < 0.2 else rng.uniform(0.33, 0.40)
            lean = V((rng.uniform(-0.05, 0.05), rng.uniform(-0.04, 0.04), 1.0)).normalized()
            base = V((x, y, 0.085))
            rot = rng.uniform(0, math.pi / 2)
            # collar, then a four-sided blade with concave flanks (eight facets)
            hard.lathe(b, [(0, 0), (0.062, 0), (0.062, 0.018), (0.048, 0.032), (0, 0.032)], base, Z, BARE, 8)
            m = hard.axis_matrix(base + Z * 0.02, lean) @ Matrix.Rotation(rot, 4, "Z")
            r0 = 0.047
            ring0, ring1 = [], []
            for k in range(8):
                a = 2 * math.pi * k / 8
                rr = r0 if k % 2 == 0 else r0 * 0.56
                ring0.append(m @ V((rr * math.cos(a), rr * math.sin(a), 0)))
                ring1.append(m @ V((rr * 0.55 * math.cos(a), rr * 0.55 * math.sin(a), h * 0.5)))
            tip = m @ V((0, 0, h))
            v0, v1 = b.verts(ring0), b.verts(ring1)
            vt = b.bm.verts.new(tip)
            faces = []
            for k in range(8):
                k2 = (k + 1) % 8
                faces.append(b.face([v0[k], v0[k2], v1[k2], v1[k]], BARE))
                faces.append(b.face([v1[k], v1[k2], vt], BARE))
            hard.orient(b, faces)
            for f in faces:
                for e in f.edges:
                    e.smooth = False
            b.uv_box(faces)
    return core.finalize(b, sharp_angle=40.0)


def build_gate():
    b = core.Builder("gate_exit")
    Wd, Hh, D = 3.4, 4.0, 0.7
    jw = 0.62                       # jamb width
    lh = 0.74                       # lintel height
    # jambs and lintel as relief boxes; the opening is 2.16 m x 3.26 m
    for sx in (-1, 1):
        x0, x1 = (sx * Wd / 2, sx * (Wd / 2 - jw))
        blk = Block(b, (min(x0, x1), 0.0, 0.0), (max(x0, x1), D, Hh - lh + 0.02), ch=0.02, bevel=0.03)
        f = blk["+y"]
        xa, xb = min(x0, x1) + 0.09, max(x0, x1) - 0.09
        for (za, zb) in ((0.10, 1.02), (1.18, 2.10), (2.26, Hh - lh - 0.08)):
            f.recess(xa, xb, za, zb, 0.09, None, 0.03)
            f.ribs(xa + 0.02, xb - 0.02, za + 0.004, zb - 0.004, -0.094, -0.012, 3, DARK, width=0.045, ch=0.01)
        f.rivet_rect(min(x0, x1) + 0.045, max(x0, x1) - 0.045, 0.045, Hh - lh - 0.03, 0.0, 0.135, 0.016)
        for zc in (1.10, 2.18):
            f.rivet_row(xa, zc, xb, zc, 0.0, 0.11, 0.014)
        # the inner cheek (facing the opening) carries the light strip
        inner = blk["-x" if sx > 0 else "+x"]
        inner.recess(0.16, D - 0.16, 0.14, Hh - lh - 0.10, 0.05, None, 0.02)
        inner.light_strip(D / 2 - 0.05, D / 2 + 0.05, 0.22, Hh - lh - 0.18, -0.05, LINE, DARK, 0.02)
        blk.edge_mat[("+y", "-x" if sx > 0 else "+x")] = BARE
        blk.build()
        # front light strip along the inner edge of the jamb
        xs = sx * (Wd / 2 - jw + 0.045)
        hard.cbox(b, (xs - 0.03, D - 0.004, 0.16), (xs + 0.03, D + 0.016, Hh - lh - 0.06), DARK, 0.006)
        hard.cbox(b, (xs - 0.013, D + 0.010, 0.20), (xs + 0.013, D + 0.022, Hh - lh - 0.10), LINE, 0.003)
        # buttress foot
        hard.cbox(b, (min(x0, x1) - 0.0 + 0.02, D - 0.02, 0.0), (max(x0, x1) - 0.02, D + 0.10, 0.34), DARK, 0.03)
        for xx in (min(x0, x1) + 0.14, max(x0, x1) - 0.14):
            hard.bolt(b, (xx, D + 0.10, 0.17), Y, 0.03, BARE)
    lin = Block(b, (-Wd / 2, 0.0, Hh - lh), (Wd / 2, D + 0.08, Hh), ch=0.02, bevel=0.03)
    f = lin["+y"]
    f.recess(-Wd / 2 + 0.12, -0.52, Hh - lh + 0.12, Hh - 0.12, 0.08, None, 0.03)
    f.recess(0.52, Wd / 2 - 0.12, Hh - lh + 0.12, Hh - 0.12, 0.08, None, 0.03)
    for sx in (-1, 1):
        f.louvres(sx * 1.08 - 0.44, sx * 1.08 + 0.44, Hh - lh + 0.15, Hh - 0.15, -0.08, 4, DARK, slat=0.085, t=0.014, angle=38)
    f.rivet_rect(-Wd / 2 + 0.05, Wd / 2 - 0.05, Hh - lh + 0.05, Hh - 0.05, 0.0, 0.135, 0.016)
    lin["-z"].recess(-Wd / 2 + jw + 0.10, Wd / 2 - jw - 0.10, 0.16, D - 0.10, 0.05, None, 0.02)
    lin["-z"].light_strip(-Wd / 2 + jw + 0.2, Wd / 2 - jw - 0.2, D / 2 - 0.05, D / 2 + 0.05, -0.05, LINE, DARK, 0.02)
    lin.edge_mat[("+y", "-z")] = BARE
    lin.build()
    # keystone: a round signal lamp in a bolted bezel, with a chevron of light strips either side
    kc = V((0, D + 0.08, Hh - lh / 2))
    hard.lathe(b, [(0, -0.02), (0.30, -0.02), (0.30, 0.05), (0.27, 0.08), (0.20, 0.08), (0.18, 0.06)], kc, Y, DARK, 32, X)
    hard.lathe(b, [(0.18, 0.06), (0.12, 0.085), (0, 0.095)], kc, Y, LINE, 32, X)
    hard.bolt_circle(b, kc + Y * 0.08, Y, 0.238, 10, 0.02, BARE, ref=X)
    # threshold plate and the dark beyond
    hard.cbox(b, (-Wd / 2 + jw - 0.02, 0.05, 0.0), (Wd / 2 - jw + 0.02, D + 0.06, 0.06), BARE, 0.012)
    for xx in [-0.9 + 0.2 * k for k in range(10)]:
        hard.cbox(b, (xx - 0.06, 0.12, 0.05), (xx + 0.06, D + 0.02, 0.072), DARK, 0.006)
    hard.cbox(b, (-Wd / 2 + jw - 0.02, 0.0, 0.04), (Wd / 2 - jw + 0.02, 0.06, Hh - lh + 0.02), "Rubber_Black", 0.004)
    return core.finalize(b, sharp_angle=50.0)


def build_emitter():
    b = core.Builder("emitter_laser")
    # body: a squat armored block, 0.6 x 0.9 (deep) x 0.3, then a projector hump with the slit
    blk = Block(b, (-0.30, -0.45, 0.0), (0.30, 0.45, 0.24), ch=0.02, bevel=0.02)
    f = blk["+y"]
    f.recess(-0.22, 0.22, 0.05, 0.19, 0.035, None, 0.015)
    f.light_strip(-0.16, 0.02, 0.085, 0.155, -0.035, LINE, DARK, 0.018)
    f.bolt(0.13, 0.12, -0.035, 0.022, BRASS)
    for key in ("+x", "-x"):
        s = blk[key]
        s.recess(-0.36, 0.36, 0.05, 0.19, 0.03, None, 0.012)
        s.ribs(-0.34, 0.34, 0.052, 0.188, -0.034, -0.004, 9, DARK, width=0.022, ch=0.006)     # cooling fins
    top = blk["+z"]
    for sx in (-1, 1):
        for y in (-0.39, -0.13, 0.13, 0.39):
            top.bolt(sx * 0.25, y, 0.0, 0.018)
    blk.build()
    # hump: a trapezoid ridge along Y with the emitting slit on its crest
    prof = [(-0.20, 0.0), (0.20, 0.0), (0.20, 0.03), (0.105, 0.14), (0.062, 0.16), (-0.062, 0.16), (-0.105, 0.14), (-0.20, 0.03)]
    hard.plate(b, prof, 0.78, DARK, m=Matrix.Translation((0, 0.39, 0.235)) @ XZ, ch=0.012)
    hard.cbox(b, (-0.045, -0.35, 0.385), (0.045, 0.35, 0.412), BARE, 0.006)          # slit bezel
    hard.cbox(b, (-0.020, -0.33, 0.404), (0.020, 0.33, 0.420), LINE, 0.004)          # the slit itself
    for y in (-0.36, 0.36):       # bezel end clamps
        hard.cbox(b, (-0.07, y - 0.022, 0.38), (0.07, y + 0.022, 0.418), BARE, 0.006)
    # focusing coils on the flanks of the hump, facing the camera end: three brass rings on a stub
    for sx in (-1, 1):
        for y in (-0.24, 0.0, 0.24):
            p = V((sx * 0.152, y, 0.325))
            n = V((sx * 0.76, 0, 0.65)).normalized()
            hard.lathe(b, [(0, -0.02), (0.045, -0.02), (0.045, 0.012), (0.036, 0.02), (0.02, 0.02), (0.02, 0.03), (0, 0.03)],
                       p, n, BRASS, 14)
    # power feed: a conduit elbow on the camera end and a socket
    hard.lathe(b, [(0, 0.0), (0.06, 0.0), (0.06, 0.05), (0.045, 0.06), (0, 0.06)], V((0, 0.39, 0.30)), Y, BARE, 16, Z)
    pts = [V((0, 0.44, 0.30)), V((0, 0.50, 0.30))] + [V((0, 0.50 + 0.07 * math.sin(a), 0.30 - 0.07 * (1 - math.cos(a))))
                                                      for a in [math.pi / 2 * k / 6 for k in range(1, 7)]] + [V((0, 0.57, 0.0))]
    b.tube(pts, 0.03, "Rubber_Black", sides=10)
    return core.finalize(b, sharp_angle=50.0), [0, 0, 0.42]


def main():
    args = core.parse_args()
    core.reset_scene()
    cat = "gameplay"
    if core.wanted(args, "crystal_dash"):
        o = build_crystal()
        core.ship(o, args, cat, "center of the cluster (it floats)",
                  "A tall faceted point with a crown of five smaller crystals drifting around its waist and three "
                  "loose splinters, all flat facets in the Crystal slot. Bob and slowly spin it about Z.")
        preview.shots(o, args, "crystal_dash", color="cyan", lit_az=70, lit_el=6, day_az=50, day_el=12, lens=70,
                      light_pos=(-0.6, 0.7, 0.9), light_power=0.35, ground=False)
    if core.wanted(args, "mote_lantern"):
        o = build_mote()
        core.ship(o, args, cat, "center",
                  "Collectible: a six-sided light capsule (Emissive_Core) in a brass cage with a carrying loop, "
                  "0.25 m tall. Spin about Z.")
        preview.shots(o, args, "mote_lantern", color="amber", lit_az=65, lit_el=8, day_az=50, day_el=12, lens=70,
                      light_pos=(-0.6, 0.7, 0.9), light_power=0.3, ground=False)
    if core.wanted(args, "checkpoint_beacon"):
        o, lp = build_beacon()
        core.ship(o, args, cat, "bottom center",
                  "2 m checkpoint pylon: hexagonal bolted foot, tapering six-sided column with three Emissive_Line "
                  "channels, a 0.37 m Emissive_Lamp globe in a three-arm cradle under a hood, Emissive_Line finial.",
                  light=lp)
        preview.shots(o, args, "checkpoint_beacon", color="cyan", lit_az=66, lit_el=4, day_az=52, day_el=10, lens=70,
                      light_pos=(-0.9, 0.4, 0.5), light_power=0.3)
    if core.wanted(args, "spikes_1"):
        o = build_spikes()
        core.ship(o, args, cat, "x = 0 (left end), y = 0 (gameplay plane), z = 0 (floor); tiles in X",
                  "Bed of 11 four-sided concave spikes in three staggered rows on a rusted plate, 1 m wide, 1 m deep "
                  "(y -0.5..+0.5), tips up to 0.5 m.", tile_size_m=[1, 1, 0.5])
        preview.shots(o, args, "spikes_1", color="amber", lit_az=68, lit_el=14, day_az=55, day_el=20, lens=60,
                      light_pos=(0.1, 0.5, 1.6), light_power=0.5)
    if core.wanted(args, "gate_exit"):
        o = build_gate()
        core.ship(o, args, cat, "bottom center of the back plane (y = 0); the doorway faces +Y",
                  "Heavy exit doorway: 3.4 m wide, 4 m tall, 0.7-0.8 m deep, opening 2.16 x 3.26 m with a dark back "
                  "panel. Emissive_Line strips on the front and inner cheeks of both jambs and under the lintel, a "
                  "round Emissive_Line signal lamp in the keystone.", opening_m=[2.16, 3.26])
        preview.shots(o, args, "gate_exit", color="cyan", lit_az=72, lit_el=6, day_az=58, day_el=12, lens=60,
                      light_pos=(0.15, 0.5, 0.7), light_power=0.35)
    if core.wanted(args, "emitter_laser"):
        o, beam = build_emitter()
        core.ship(o, args, cat, "center of the mounting face (z = 0); the barrier leaves along +Z",
                  "Light-barrier projector: 0.6 x 0.9 x 0.42 m armored block with cooling fins, a 0.66 m Emissive_Line "
                  "slit along Y on the crest, brass focusing coils, status strip on the camera end. Mount a second "
                  "one upside down as the receiver.", beam_origin=beam, beam_dir=[0, 0, 1], slit_length_m=0.66)
        preview.shots(o, args, "emitter_laser", color="amber", lit_az=62, lit_el=16, day_az=50, day_el=22, lens=60,
                      light_pos=(0.0, 0.8, 2.0), light_power=0.5)


if __name__ == "__main__":
    main()
