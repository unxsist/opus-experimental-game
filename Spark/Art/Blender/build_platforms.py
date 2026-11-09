"""SPARK platforms: bar-grating catwalks and a fat pipe to stand on.

  platform_grate_2/3/4  catwalk, 0.3 m thick, 2/3/4 m wide (X), 2 m deep (y -1..+1)
  platform_pipe_3       0.8 m diameter pipe section, 3 m long, axis along X

Origin for all: the left end of the WALK SURFACE on the gameplay plane (x = 0, y = 0, z = 0 is
the top you stand on); the body hangs below. Hanger lugs at the four corners of a catwalk rise
0.15 m above the deck at y = +-0.95 (hang chain_4 from them).
"""
import math
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from mathutils import Matrix, Vector  # noqa: E402

from kit import core, hard, preview  # noqa: E402
from kit.core import V, lerp  # noqa: E402

DARK, RUST, GREEN, BARE, BRASS = "Hull_Dark", "Hull_Rust", "Hull_Green", "Metal_Bare", "Metal_Brass"
XZ = Matrix(((1, 0, 0, 0), (0, 0, -1, 0), (0, 1, 0, 0), (0, 0, 0, 1)))   # local (x, y, z) -> world (x, -z, y)


def stringer(b, W, y_front, facing, mat=DARK):
    """Castellated channel beam along X: web with lightening holes, flanges, stiffeners.
    y_front: the outer face; facing: +1 if the outer face looks toward +Y."""
    T = 0.30
    web_t = 0.03
    fl = 0.10
    yo = y_front
    yi = y_front - facing * fl
    yw0 = y_front - facing * 0.045          # web sits back from the flange lips
    holes = []
    n = int(round(W / 0.25))
    for k in range(n):
        x = (k + 0.5) * W / n
        if abs((x % 0.5) - 0.0) < 0.02 or abs((x % 0.5) - 0.5) < 0.02:
            continue
        holes.append(hard.circle(0.068, 20, x, -T / 2))
    m = Matrix.Translation((0, yw0 + (0 if facing > 0 else web_t), 0)) @ XZ
    hard.plate(b, [(0.0, -T + 0.03), (W, -T + 0.03), (W, -0.03), (0.0, -0.03)], web_t, mat, m=m, holes=holes, ch=0.006)
    y0, y1 = min(yo, yi), max(yo, yi)
    hard.cbox(b, (0, y0, -0.040), (W, y1, 0.0), mat, 0.008)
    hard.cbox(b, (0, y0, -T), (W, y1, -T + 0.040), mat, 0.008)
    k = int(round(W / 0.5))
    for i in range(k + 1):       # stiffeners between the flanges
        x = lerp(0.0, W, i / k)
        x0 = min(max(x - 0.018, 0.005), W - 0.041)
        hard.cbox(b, (x0, y0 + 0.006, -T + 0.022), (x0 + 0.036, y1 - 0.006, -0.022), mat, 0.006)
    # rivets through the flange lips, bolts by the stiffeners
    kk = int(round(W / 0.125))
    for i in range(kk):
        x = (i + 0.5) * W / kk
        for z in (-0.020, -T + 0.020):
            hard.rivet(b, (x, yo, z), (0, facing, 0), 0.011)


def lug(b, x, y, facing):
    """Hanger lug: a plate with an eye, standing on the stringer's top flange."""
    out = hard.round_poly([(-0.07, -0.02), (0.07, -0.02), (0.07, 0.085), (0.035, 0.15), (-0.035, 0.15), (-0.07, 0.085)],
                          [0.004, 0.004, 0.02, 0.03, 0.03, 0.02], seg=4)
    m = Matrix.Translation((x, y + 0.012, 0)) @ XZ
    hard.plate(b, out, 0.024, BARE, m=m, holes=[hard.circle(0.024, 16, 0, 0.095)], ch=0.004)
    hard.cbox(b, (x - 0.09, y - 0.04, -0.004), (x + 0.09, y + 0.04, 0.014), BARE, 0.005)
    for sx in (-1, 1):
        hard.bolt(b, (x + sx * 0.062, y + facing * 0.0, 0.014), (0, 0, 1), 0.009)


def build_grate(W):
    name = "platform_grate_%d" % W
    b = core.Builder(name)
    stringer(b, W, 1.0, 1)
    stringer(b, W, -1.0, -1)
    # cross bearers
    k = int(round(W / 0.5))
    for i in range(k + 1):
        x = lerp(0.055, W - 0.055, i / k)
        hard.cbox(b, (x - 0.025, -0.91, -0.20), (x + 0.025, 0.91, -0.036), DARK, 0.006)
        hard.cbox(b, (x - 0.05, -0.91, -0.215), (x + 0.05, 0.91, -0.195), DARK, 0.005)
    # end plates
    for x0 in (0.0, W - 0.022):
        hard.cbox(b, (x0, -0.905, -0.245), (x0 + 0.022, 0.905, -0.002), DARK, 0.005)
    hard.grating(b, 0.022, W - 0.022, -0.90, 0.90, 0.0, 0.034, BARE, pitch=0.0417, bar=0.007, cross=0.15)
    # services slung underneath: a brass line and a cable
    b.tube([(0.03, 0.62, -0.255), (W - 0.03, 0.62, -0.255)], 0.03, BRASS, sides=12)
    for i in range(k + 1):
        x = lerp(0.055, W - 0.055, i / k)
        hard.cbox(b, (x - 0.02, 0.575, -0.262), (x + 0.02, 0.665, -0.205), BARE, 0.004)
    n = W * 6
    pts = []
    for i in range(n + 1):
        t = i / n
        sag = 0.035 * math.sin(math.pi * ((t * k) % 1.0))
        pts.append((lerp(0.04, W - 0.04, t), 0.34, -0.225 - sag))
    b.tube(pts, 0.014, "Rubber_Black", sides=8)
    for x in (0.14, W - 0.14):
        for (y, f) in ((0.95, 1), (-0.95, -1)):
            lug(b, x, y, f)
    return core.finalize(b, sharp_angle=50.0)


def build_pipe():
    name = "platform_pipe_3"
    b = core.Builder(name)
    L, R = 3.0, 0.40
    o = V((0, 0, -R))
    ax = V((1, 0, 0))
    ref = (0, 0, 1)
    tw = 0.035
    # three shell courses, the middle one rusted through its paint, lapped at riveted seams
    hard.lathe(b, [(R - tw, 0.006), (R, 0.006), (R, 1.0)], o, ax, DARK, 56, ref)
    hard.lathe(b, [(R, 1.0), (R - 0.012, 1.012), (R - 0.012, 1.988), (R, 2.0)], o, ax, RUST, 56, ref)
    hard.lathe(b, [(R, 2.0), (R, 2.994), (R - tw, 2.994)], o, ax, DARK, 56, ref)
    # bore: inner wall and a dark plug half a meter in, both ends
    hard.lathe(b, [(R - tw, 0.006), (R - tw, 0.5), (0.0, 0.5)][::-1], o, ax, "Rubber_Black", 40, ref)
    hard.lathe(b, [(0.0, 2.5), (R - tw, 2.5), (R - tw, 2.994)][::-1], o, ax, "Rubber_Black", 40, ref)
    m = hard.axis_matrix(o, ax, ref)
    for u in (1.0, 2.0):
        for s in (-1, 1):
            for k in range(28):
                a = 2 * math.pi * (k + 0.5) / 28
                p = m @ V((R * math.cos(a), R * math.sin(a), u - s * 0.045))
                n = (m.to_3x3() @ V((math.cos(a), math.sin(a), 0)))
                hard.rivet(b, p - n * (0.0 if s < 0 else 0.0), n, 0.014)
    # end flanges (low, so the crown stays walkable) and two strap bands
    for u in (0.035, L - 0.035):
        hard.ring(b, o + ax * (u - 0.035), ax, R - 0.01, R + 0.055, 0.07, BARE, seg=56, ch=0.01, ref=ref)
        for s in (-1, 1):
            hard.bolt_circle(b, o + ax * (u + s * 0.035), ax * s, R + 0.026, 20, 0.014, BARE, ref=ref)
    for u in (0.52, 2.48):
        hard.ring(b, o + ax * (u - 0.04), ax, R - 0.01, R + 0.014, 0.08, BARE, seg=56, ch=0.005, ref=ref)
        hard.cbox(b, (u - 0.05, -0.05, -2 * R - 0.05), (u + 0.05, 0.05, -2 * R + 0.02), BARE, 0.008)
        hard.bolt(b, (u, 0.0, -2 * R - 0.05), (0, 0, -1), 0.016)
    # inspection port on the camera side, a drain valve under the rusted course
    pc = V((1.5, R - 0.02, -R))
    hard.lathe(b, [(0, 0), (0.17, 0), (0.17, 0.04), (0.15, 0.055), (0.11, 0.055), (0.10, 0.045), (0, 0.05)], pc, (0, 1, 0), BARE, 28)
    hard.bolt_circle(b, pc + V((0, 0.055, 0)), (0, 1, 0), 0.13, 8, 0.012, BARE)
    b.tube([(0.72, 0.0, -2 * R + 0.03), (0.72, 0.0, -2 * R - 0.07), (0.72, 0.03, -2 * R - 0.10), (0.72, 0.16, -2 * R - 0.10)],
           0.032, BRASS, sides=12)
    hard.handwheel(b, (0.72, 0.0, -2 * R - 0.075), (0, 1, 0), 0.07, 0.07, BARE)
    # a brass tracer line strapped along the front flank
    a = math.radians(38)
    yy, zz = (R + 0.03) * math.cos(a), -R + (R + 0.03) * math.sin(a)
    b.tube([(0.09, yy, zz), (L - 0.09, yy, zz)], 0.026, BRASS, sides=12)
    for u in (0.09, L - 0.09):
        b.tube([(u, yy, zz), (u, yy - 0.05 * math.cos(a), zz - 0.05 * math.sin(a))], 0.026, BRASS, sides=12)
    for u in (0.52, 1.25, 1.75, 2.48):
        hard.cbox_c(b, (u, yy, zz), (0.05, 0.075, 0.075), BARE, 0.006)
    return core.finalize(b, sharp_angle=50.0)


def main():
    args = core.parse_args()
    core.reset_scene()
    for W in (2, 3, 4):
        name = "platform_grate_%d" % W
        if not core.wanted(args, name):
            continue
        o = build_grate(W)
        core.ship(o, args, "platform", "left end of the walk surface on the gameplay plane (top is z = 0)",
                  "Bar-grating catwalk %d m wide, 2 m deep (y -1..+1), 0.3 m thick below z = 0. Castellated "
                  "stringers front and back, brass line and cable slung underneath. Hanger lugs with 48 mm eyes at "
                  "the four corners rise to z = +0.15." % W,
                  tile_size_m=[W, 2, 0.3],
                  attach={"hanger_eyes": [[0.14, 0.95, 0.095], [W - 0.14, 0.95, 0.095], [0.14, -0.95, 0.095],
                                          [W - 0.14, -0.95, 0.095]]})
        preview.shots(o, args, name, color="cyan" if W != 3 else "amber", lit_az=72, lit_el=10, day_az=58, day_el=22,
                      lens=60, light_pos=(0.3, 0.25, 2.4), light_power=0.5)
    if core.wanted(args, "platform_pipe_3"):
        o = build_pipe()
        core.ship(o, args, "platform", "left end of the pipe's crown on the gameplay plane (top is z = 0)",
                  "0.8 m pipe section to stand on, 3 m long along X, axis at z = -0.4, y = 0. Three riveted "
                  "courses (the middle one Hull_Rust), bolted end flanges 5.5 cm proud, open bores with dark plugs.",
                  tile_size_m=[3, 0.8, 0.8])
        preview.shots(o, args, "platform_pipe_3", color="amber", lit_az=68, lit_el=12, day_az=55, day_el=20, lens=60,
                      light_pos=(0.25, 0.35, 1.6), light_power=0.5)


if __name__ == "__main__":
    main()
