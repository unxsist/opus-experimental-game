"""SPARK hero robot: a hovering maintenance lantern-bot shaped like an armored light bulb,
leaning into its flight. ~0.75 m tall, facing +X (the eye looks along +X).

The round enamel head carries the eye and the glowing core (seen through a brass porthole on each
side); the body tapers down and back into a threaded brass "bulb base" that is its thruster, with
a halo ring floating around the neck. Two feathered fins sit on the shoulders.

Parts (all authored in body space, origin = core center; each exported with its own pivot):
  robot_body   shell, eye, portholes, handle, antenna, threaded tail  pivot: core center
  robot_core   the glowing core sphere (pulses)                       pivot: core center
  robot_ring   halo around the tail (spins about the body axis)       pivot: ring center
  robot_fin_l  left (+Y) fin                                          pivot: hinge
  robot_fin_r  right (-Y) fin                                         pivot: hinge
  robot        everything assembled (menus, stills)                   pivot: core center
"""
import math
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import bmesh  # noqa: E402
import bpy  # noqa: E402
from mathutils import Matrix, Vector  # noqa: E402

from kit import core, hard, preview  # noqa: E402
from kit.core import V, lerp, smoothstep  # noqa: E402

SHELL = "Robot_Shell"
DARK = "Hull_Dark"
BARE = "Metal_Bare"
BRASS = "Metal_Brass"
GLOW = "Emissive_Core"

R0 = 0.215        # head radius at the equator band (the shell is a revolve about the Y axis)
W = 0.158         # half width at the porthole bezel
RB = 0.146        # shell radius where it meets the bezel
RW = 0.108        # porthole radius
BAND = 0.046      # half width of the central band
BG = BAND + 0.007
GD = 0.006        # seam groove depth
CORE_R = 0.100
LEAN = 72.0       # body axis, degrees from +X toward +Z (18 degrees of forward lean)
HEAD = V((math.cos(math.radians(LEAN)), 0, math.sin(math.radians(LEAN))))
TAIL = -HEAD
NECK_U, NECK_R, TIP_U = 0.300, 0.064, 0.335     # where the shell's taper ends, along TAIL
RING_U = 0.292
SEAMS = (50.0, 124.0, 205.0, 299.0)   # radial panel seams, degrees around Y from +X toward +Z
_DN = math.atan2(NECK_R, NECK_U)
_DT = _DN + math.acos(R0 / math.hypot(NECK_R, NECK_U))


def shell_r(y):
    t = core.clamp((abs(y) - BG) / (W - BG))
    return RB + (R0 - RB) * math.sqrt(max(0.0, 1 - t ** 2.5))


def silhouette(d):
    """Side-view outline radius at angle d (radians) away from the tail direction: a sphere that
    runs tangentially into a cone and ends in the neck (a light bulb)."""
    if d >= _DT:
        return R0
    if d >= _DN:
        return R0 / math.cos(_DT - d)
    return min(NECK_R / max(math.sin(d), 1e-6), TIP_U / math.cos(d))


def deform(p):
    """Revolve-about-Y space -> bulb: stretch the rim toward the tail, then pinch the tail round."""
    x, y, z = p
    rho = math.hypot(x, z)
    if rho < 1e-9:
        return V((x, y, z))
    th = math.atan2(z, x)
    d = abs((th - math.radians(LEAN + 180.0) + math.pi) % (2 * math.pi) - math.pi)
    g = silhouette(d) / R0
    w = smoothstep(RB - 0.004, R0, rho)
    k = 1 + w * (g - 1)
    x, z = x * k, z * k
    u = x * TAIL.x + z * TAIL.z
    y = y * (1 - 0.55 * smoothstep(0.150, 0.300, u))
    return V((x, y, z))


def on_shell(theta_deg, y=0.0, lift=0.0):
    """Point on the (deformed) outer surface at angle theta around Y."""
    a = math.radians(theta_deg)
    r = (R0 + 0.007 if abs(y) < BAND else shell_r(y)) + lift
    return deform((r * math.cos(a), y, r * math.sin(a)))


def shell_profile():
    """Half profile from the band center (y=0) out to the bezel and back in through the socket.
    Entries: [y, r, flag] with flag: 0 plain, 1 shell (takes radial seams), 2 seam floor."""
    pts, mats = [], []

    def add(y, r, mat, flag=0):
        pts.append([y, r, flag])
        mats.append(mat)

    rb = R0 + 0.007
    add(0.0, rb, DARK)
    add(BAND - 0.022, rb, DARK)
    add(BAND - 0.016, rb + 0.004, DARK)      # raised rubbing strake along the band edge
    add(BAND - 0.007, rb + 0.004, DARK)
    add(BAND, rb - 0.002, DARK)
    add(BAND, R0 - 0.008, DARK)
    add(BG, R0 - 0.008, SHELL)
    n = 22
    tc, d1, d2 = 0.56, 0.030, 0.012
    ts = [1 - math.cos(math.pi / 2 * k / n) for k in range(n + 1)]
    ts = [0.0] + [t for t in ts[1:] if abs(t - tc) > d1 * 1.5] + [tc - d1, tc + d1]
    ts = sorted(set(ts))
    for t in ts:
        y = BG + (W - BG) * t
        if abs(t - (tc - d1)) < 1e-9:
            add(y, shell_r(y), SHELL, 1)
            for tt in (tc - d2, tc + d2):
                yy = BG + (W - BG) * tt
                add(yy, shell_r(yy), SHELL, 2)
        else:
            add(y, shell_r(y), SHELL if t < 1 else BRASS, 1 if t < 0.97 else 0)
    add(W + 0.004, RB - 0.001, BRASS)
    add(W + 0.008, RB - 0.006, BRASS)       # step: bezel foot
    add(W + 0.014, RB - 0.006, BRASS)
    add(W + 0.020, RB - 0.011, BRASS)
    add(W + 0.020, RW + 0.007, BRASS)
    add(W + 0.014, RW, DARK)
    add(W - 0.03, RW - 0.004, DARK)
    add(0.06, 0.088, DARK)
    add(0.0, 0.082, DARK)
    return pts, mats


def add_shell(b):
    pos, pmats = shell_profile()
    loop = [list(p) for p in pos] + [[-p[0], p[1], p[2]] for p in reversed(pos[1:-1])]
    seg_mats = pmats[:-1] + list(reversed(pmats[:-1]))
    n = len(loop)
    nrm = []     # outward normals in the (y, r) plane
    for j in range(n):
        a, c = loop[j - 1], loop[(j + 1) % n]
        dy, dr = c[0] - a[0], c[1] - a[1]
        l = math.hypot(dy, dr) or 1.0
        nrm.append((-dr / l, dy / l))
    base = 104
    hw, fw = 0.017, 0.007
    thetas = []
    seams = [math.radians(s) for s in SEAMS]
    for k in range(base):
        a = 2 * math.pi * k / base
        if all(abs((a - s + math.pi) % (2 * math.pi) - math.pi) > hw * 1.6 for s in seams):
            thetas.append((a, 0))
    for s in seams:
        thetas += [(s - hw, 0), (s - fw, 1), (s + fw, 1), (s + hw, 0)]
    thetas.sort()
    grid = []
    for j in range(n):
        y, r, flag = loop[j]
        row = []
        for a, floor in thetas:
            d = GD if (flag == 2 or (flag == 1 and floor)) else 0.0
            yy = y - nrm[j][0] * d
            rr = r - nrm[j][1] * d
            row.append(b.bm.verts.new(deform((rr * math.cos(a), yy, rr * math.sin(a)))))
        grid.append(row)
    faces = []
    m = len(thetas)
    for j in range(n):
        j2 = (j + 1) % n
        for i in range(m):
            i2 = (i + 1) % m
            faces.append(b.face([grid[j][i], grid[j2][i], grid[j2][i2], grid[j][i2]], seg_mats[j]))
    for f in faces:
        f.normal_update()
    b.uv_box(faces)
    return faces


def add_eye(b):
    tilt = math.radians(6.0)
    ax = V((math.cos(tilt), 0, math.sin(tilt)))
    o = V((0.118, 0, 0.034))
    ref = (0, 1, 0)
    # ribbed rubber boot between shell and barrel
    boot = [(0.0, -0.02), (0.106, -0.02), (0.106, 0.045)]
    h, r = 0.045, 0.106
    for k in range(3):
        boot += [(r + 0.006, h + 0.006), (r + 0.006, h + 0.012), (r - 0.003, h + 0.018)]
        h += 0.018
        r -= 0.005
    boot += [(0.080, h + 0.002), (0.0, h + 0.002)]
    hard.lathe(b, boot, o, ax, "Rubber_Black", 40, ref)
    hb = h - 0.012    # barrel starts inside the boot
    f = hb + 0.066    # front rim
    hard.lathe(b, [(0.0, hb), (0.084, hb), (0.084, f - 0.038)], o, ax, DARK, 40, ref)
    hard.lathe(b, [(0.084, f - 0.038), (0.0815, f - 0.036), (0.0815, f - 0.025), (0.084, f - 0.023)], o, ax, GLOW, 40, ref)
    hard.lathe(b, [(0.084, f - 0.023), (0.084, f - 0.021), (0.089, f - 0.017), (0.089, f - 0.004), (0.085, f),
                   (0.073, f), (0.070, f - 0.003), (0.070, f - 0.008)], o, ax, BARE, 40, ref)
    hard.lathe(b, [(0.070, f - 0.008), (0.056, f - 0.006)], o, ax, GLOW, 40, ref)
    bulge = 0.036
    lens = [(0.056 * math.cos(a), f - 0.006 + bulge * math.sin(a)) for a in
            [math.pi / 2 * k / 9 for k in range(10)]]
    lens[-1] = (0.0, f - 0.006 + bulge)
    hard.lathe(b, lens, o, ax, "Glass_Dark", 40, ref)
    t = f - 0.006 + bulge
    hard.lathe(b, [(0.016, t - 0.0045), (0.016, t + 0.001), (0.011, t + 0.0035), (0.0, t + 0.004)], o, ax, GLOW, 20, ref)
    # hood / brow over the top of the barrel
    def hood(t):   # a cap peak: longest over the top of the eye, swept back at the sides
        e = f - 0.012 + 0.046 * math.sin(math.pi * t) ** 1.4
        return [(0.0895, hb - 0.004), (0.097, hb - 0.004), (0.097, e - 0.008), (0.094, e), (0.0895, e)]
    hard.arc_solid(b, hood, o, ax, math.radians(12), math.radians(168), SHELL, seg=26, ref=ref)
    m = hard.axis_matrix(o, ax, ref)
    for a in (40, 140):
        ca, sa = math.cos(math.radians(a)), math.sin(math.radians(a))
        p = m @ V((0.096 * ca, 0.096 * sa, f - 0.020))
        nn = (m.to_3x3() @ V((ca, sa, 0))).normalized()
        hard.bolt(b, p, nn, 0.005, BARE)


def add_core_window(b, sgn):
    yb = sgn * (W + 0.020)
    n = V((0, sgn, 0))
    for a in (90, 30, 150, 210, 270, 330):
        ar = math.radians(a)
        hard.bolt(b, V((0.130 * math.cos(ar), yb - sgn * 0.001, 0.130 * math.sin(ar))), n, 0.0052, BARE)
    for z in (0.043, -0.043):
        c = math.sqrt(0.126 ** 2 - z * z)
        pts = []
        for k in range(13):
            t = k / 12
            x = lerp(-c, c, t)
            bow = math.sin(math.pi * t) ** 0.6
            pts.append(V((x, sgn * (W + 0.012 + 0.026 * bow), z * (1 + 0.10 * bow))))
        b.tube(pts, 0.0062, BRASS, sides=10)
        for x in (-c, c):
            hard.cyl(b, V((x * 0.985, sgn * (W + 0.016), z)), V((x * 0.985, sgn * (W + 0.028), z)), 0.0105, BRASS, 10, ch=0.002)


def add_top(b):
    # carry handle over the crown
    pts = []
    for k in range(17):
        s = k / 16
        th = lerp(LEAN - 22.0, LEAN + 22.0, s)
        lift = -0.012 + 0.056 * math.sin(math.pi * s) ** 0.38
        pts.append(on_shell(th, 0.0, lift))
    b.tube(pts, 0.0085, BARE, sides=12)
    for th in (LEAN - 22.0, LEAN + 22.0):
        p = on_shell(th, 0.0, -0.004)
        n = (on_shell(th, 0.0, 0.05) - p).normalized()
        hard.lathe(b, [(0, 0), (0.020, 0), (0.020, 0.006), (0.013, 0.012), (0.013, 0.020), (0, 0.020)], p, n, BARE, 14)
    # whip antenna, springing back from behind the handle
    p = on_shell(116.0, 0.0, -0.004)
    d = V((math.cos(math.radians(104)), 0, math.sin(math.radians(104))))
    hard.lathe(b, [(0, 0), (0.019, 0), (0.019, 0.010), (0.013, 0.016), (0.013, 0.030), (0.008, 0.038), (0, 0.038)],
               p, d, BRASS, 14)
    p1 = p + d * 0.10
    p2 = p + d * 0.150 + V((-0.060, 0, 0.0))
    whip = [p + d * 0.03] + [p * (1 - t) ** 2 + p1 * (2 * t * (1 - t)) + p2 * t * t for t in
                             [0.2 + 0.8 * k / 12 for k in range(13)]]
    b.tube(whip, [lerp(0.0052, 0.0030, k / (len(whip) - 1)) for k in range(len(whip))], BARE, sides=8)
    q = whip[4]
    hard.lathe(b, [(0, -0.006), (0.0085, -0.006), (0.0085, 0.006), (0, 0.006)], q, (whip[5] - whip[3]).normalized(), BRASS, 10)
    hard.sphere(b, whip[-1] + (whip[-1] - whip[-2]).normalized() * 0.008, 0.014, GLOW, 14, 8,
                axis=(whip[-1] - whip[-2]).normalized())


def add_tail(b):
    """Collar, threaded brass bulb base and the glowing contact that is the thruster."""
    o = V((0, 0, 0))
    ref = (0, 1, 0)
    u0, u1 = 0.300, 0.372
    rt = 0.0690
    hard.lathe(b, [(0, 0.262), (0.086, 0.262), (0.091, 0.267), (0.091, 0.284), (0.086, 0.289), (0.079, 0.293),
                   (rt, u0)], o, TAIL, DARK, 48, ref)
    m = hard.axis_matrix(o, TAIL, ref)

    def thread(a, v):
        u = lerp(u0, u1, v)
        amp = 0.0042 * min(1.0, v * 7, (1 - v) * 7)
        ang = 2 * math.pi * a
        r = rt + amp * (1 + math.sin(2 * math.pi * (u - u0) / 0.018 - ang))
        return m @ V((r * math.cos(ang), r * math.sin(ang), u))

    faces, _ = b.surface(thread, 48, 52, BRASS, closed_u=True)
    f0 = faces[0]
    c = f0.calc_center_median()
    axis_pt = TAIL * c.dot(TAIL)
    if f0.normal.dot(c - axis_pt) < 0:
        bmesh.ops.reverse_faces(b.bm, faces=faces)
    b.uv_box(faces)
    hard.lathe(b, [(rt, u1), (0.066, u1 + 0.004), (0.050, u1 + 0.020)], o, TAIL, "Rubber_Black", 48, ref)
    hard.lathe(b, [(0.050, u1 + 0.020), (0.050, u1 + 0.027), (0.046, u1 + 0.031), (0.039, u1 + 0.031)], o, TAIL, BARE, 48, ref)
    dome = [(0.039 * math.cos(a), u1 + 0.031 + 0.013 * math.sin(a)) for a in [math.pi / 2 * k / 5 for k in range(6)]]
    dome[-1] = (0.0, u1 + 0.044)
    hard.lathe(b, dome, o, TAIL, GLOW, 48, ref)
    # four bolts on the collar
    for k in range(6):
        a = 2 * math.pi * (k + 0.5) / 6
        p = m @ V((0.091 * math.cos(a), 0.091 * math.sin(a), 0.2755))
        n = (m.to_3x3() @ V((math.cos(a), math.sin(a), 0))).normalized()
        hard.bolt(b, p, n, 0.0045, BARE)


def shell_pn(theta_deg, t, sgn):
    """Point and outward normal on the side shell at angle theta, profile fraction t (0 band .. 1 bezel)."""
    def P(th, tt):
        y = BG + (W - BG) * tt
        r = shell_r(y)
        a = math.radians(th)
        return deform((r * math.cos(a), sgn * y, r * math.sin(a)))
    p = P(theta_deg, t)
    du = P(theta_deg + 1.0, t) - P(theta_deg - 1.0, t)
    dv = P(theta_deg, min(t + 0.02, 0.999)) - P(theta_deg, t - 0.02)
    n = du.cross(dv).normalized()
    if n.dot(V((p.x, 0, p.z))) < 0:
        n = -n
    if n.y * sgn < 0 and abs(n.y) > 0.5:
        n = -n
    return p, n, du.normalized()


def add_greebles(b, sgn):
    # rivet rows flanking every radial seam
    for th in SEAMS:
        for off in (-6.5, 6.5):
            for t in (0.10, 0.28, 0.44, 0.70, 0.84):
                p, n, _ = shell_pn(th + off, t, sgn)
                hard.rivet(b, p, n, 0.0048, BARE)
    # brass filler cap, upper front panel
    p, n, tu = shell_pn(96.0, 0.50, sgn)
    hard.lathe(b, [(0, -0.006), (0.021, -0.006), (0.021, 0.004), (0.017, 0.008), (0.017, 0.015), (0.014, 0.018),
                   (0, 0.018)], p, n, BRASS, 18)
    hard.cbox_c(b, (0, 0, 0.020), (0.026, 0.006, 0.006), BRASS, 0.002, m=hard.axis_matrix(p, n, tu))
    # ID plate, lower front panel
    p, n, tu = shell_pn(336.0, 0.30, sgn)
    m = hard.axis_matrix(p, n, tu)
    hard.cbox(b, (-0.030, -0.017, -0.004), (0.030, 0.017, 0.0035), BARE, 0.0015, m=m)
    for sx in (-1, 1):
        for sy in (-1, 1):
            hard.rivet(b, m @ V((sx * 0.024, sy * 0.011, 0.0035)), n, 0.0026, BRASS, seg=6)
    for k in range(3):
        hard.cbox(b, (-0.018, -0.008 + k * 0.006, 0.003), (0.018 - k * 0.008, -0.005 + k * 0.006, 0.0047), DARK, 0.0005, m=m)
    # rear louvres, upper rear panel
    p, n, tu = shell_pn(180.0, 0.40, sgn)
    m = hard.axis_matrix(p, n, tu)
    hard.cbox(b, (-0.036, -0.030, -0.006), (0.036, 0.030, 0.003), DARK, 0.002, m=m)
    for k in range(4):
        mk = m @ Matrix.Translation((-0.024 + k * 0.016, 0, 0.004)) @ Matrix.Rotation(math.radians(32), 4, "Y")
        hard.cbox_c(b, (0, 0, 0), (0.013, 0.050, 0.003), BARE, 0.001, m=mk)


def add_body(b):
    add_shell(b)
    add_eye(b)
    for s in (1, -1):
        add_core_window(b, s)
        add_greebles(b, s)
        hp, hn, _, _ = fin_frame(s)
        hard.lathe(b, [(0, -0.02), (0.026, -0.02), (0.026, 0.004), (0.021, 0.009), (0, 0.009)], hp, hn, BARE, 16)
    add_top(b)
    add_tail(b)


def add_core(b):
    hard.sphere(b, (0, 0, 0), CORE_R, GLOW, 32, 16, axis=(0, 1, 0))


def add_ring(b):
    o = TAIL * RING_U
    up = HEAD
    ref = (0, 1, 0)
    ri, ro, hh = 0.112, 0.142, 0.010
    prof = [(ri, -hh + 0.005), (ri + 0.005, -hh), (ro - 0.005, -hh), (ro, -hh + 0.005), (ro, hh - 0.005),
            (ro - 0.005, hh), (ri + 0.005, hh), (ri, hh - 0.005), (ri, -hh + 0.005)]
    hard.lathe(b, prof, o, up, DARK, 72, ref)
    m0 = hard.axis_matrix(o, up, ref)
    for k in range(3):
        a0 = 2 * math.pi * k / 3 + math.radians(20)
        band = [(ro - 0.004, -0.0042), (ro + 0.002, -0.0042), (ro + 0.002, 0.0042), (ro - 0.004, 0.0042)]
        hard.arc_solid(b, band, o, up, a0 + math.radians(15), a0 + math.radians(105), GLOW, seg=18, ref=ref)
        top = [(ri + 0.010, hh - 0.003), (ro - 0.010, hh - 0.003), (ro - 0.010, hh + 0.0015), (ri + 0.010, hh + 0.0015)]
        hard.arc_solid(b, top, o, up, a0 + math.radians(24), a0 + math.radians(96), GLOW, seg=14, ref=ref)
        # clamp block between the light strips
        m = m0 @ Matrix.Rotation(a0, 4, "Z") @ Matrix.Translation(((ri + ro) / 2, 0, 0))
        hard.cbox_c(b, (0, 0, 0), (ro - ri + 0.010, 0.038, 2 * hh + 0.008), BARE, 0.0035, m=m)
        for sx in (-1, 1):
            for sy in (-1, 1):
                p = m @ V((sx * 0.009, sy * 0.010, hh + 0.004))
                hard.bolt(b, p, up, 0.0034, BRASS, washer=False)


def fin_frame(sgn):
    """Hinge point, blade normal, span and chord directions for a fin."""
    th = math.radians(150.0)
    y = BG + (W - BG) * 0.50
    r = shell_r(y)
    hp = deform((r * math.cos(th), sgn * y, r * math.sin(th)))
    # blade faces mostly sideways so it reads from the gameplay camera
    bn = V((-0.10, sgn * 0.92, 0.22)).normalized()
    s = V((-0.76, sgn * 0.2, 0.62))
    s = (s - bn * s.dot(bn)).normalized()
    c = bn.cross(s) * sgn      # chord: +v is the leading (upper, forward) edge
    return hp, bn, s, c


def closed_spline(keys, per=6):
    n = len(keys)
    out = []
    for i in range(n):
        p0, p1, p2, p3 = (Vector(keys[(i + k) % n]) for k in (-1, 0, 1, 2))
        for k in range(per):
            t = k / per
            q = 0.5 * ((2 * p1) + (-p0 + p2) * t + (2 * p0 - 5 * p1 + 4 * p2 - p3) * t * t +
                       (-p0 + 3 * p1 - 3 * p2 + p3) * t ** 3)
            out.append((q.x, q.y))
    return out


def add_fin(b, sgn):
    hp, bn, s, c = fin_frame(sgn)
    # knuckle
    hard.lathe(b, [(0, 0.008), (0.019, 0.008), (0.019, 0.028), (0.015, 0.032), (0, 0.032)], hp, bn, BARE, 16)
    hard.bolt(b, hp + bn * 0.031, bn, 0.006, BRASS)
    # a swept, feathered blade: convex leading edge, tip trailing back
    keys = [(-0.024, 0.016), (0.040, 0.033), (0.130, 0.040), (0.215, 0.024), (0.286, -0.022), (0.304, -0.050),
            (0.276, -0.054), (0.200, -0.030), (0.120, -0.031), (0.040, -0.033), (-0.024, -0.020)]
    outline = closed_spline(keys, 6)
    T = 0.013
    m = core.frame_matrix(s, c, bn, hp + bn * 0.012)
    slots = []
    for (u, v, ln, ang) in ((0.075, -0.004, 0.050, -8), (0.135, -0.002, 0.056, -14), (0.200, -0.008, 0.050, -24)):
        ca, sa = math.cos(math.radians(ang)), math.sin(math.radians(ang))
        rr = hard.rrect(-ln / 2, -0.0048, ln / 2, 0.0048, 0.0046, seg=3)
        slots.append([(u + x * ca - y * sa, v + x * sa + y * ca) for x, y in rr])
    hard.plate(b, outline, T, SHELL, m=m, ch=0.004, holes=slots)
    # leading-edge spar
    spar = [(0.000, 0.012), (0.045, 0.024), (0.130, 0.029), (0.210, 0.014), (0.268, -0.022)]
    sp = core.catmull([V((u, v, T / 2)) for u, v in spar], 5)
    b.tube([m @ p for p in sp], [lerp(0.0105, 0.0062, k / (len(sp) - 1)) for k in range(len(sp))], DARK, sides=10)
    for side, zf in ((1, T), (-1, 0.0)):
        hard.cbox(b, (0.236, -0.049, zf - 0.003), (0.286, -0.040, zf + 0.0026), GLOW, 0.002,
                  m=m @ Matrix.Translation((0.26, -0.044, 0)) @ Matrix.Rotation(math.radians(-22), 4, "Z") @
                  Matrix.Translation((-0.26, 0.044, 0)))
        for u, v in ((0.030, -0.020), (0.085, -0.021), (0.145, -0.021), (0.205, -0.024)):
            hard.rivet(b, m @ V((u, v, zf)), bn * side, 0.0036, BARE)
    return hp, bn, s, c


# ----------------------------------------------------------------------------------------------
def r3(v):
    return [round(x, 4) for x in v]


def main():
    args = core.parse_args()
    core.reset_scene()
    hpl, bnl, sl, cl = fin_frame(1)
    hpr, bnr, sr, cr = fin_frame(-1)
    pivots = {"robot_body": V((0, 0, 0)), "robot_core": V((0, 0, 0)), "robot_ring": TAIL * RING_U,
              "robot_fin_l": hpl, "robot_fin_r": hpr}
    adders = {"robot_body": add_body, "robot_core": add_core, "robot_ring": add_ring,
              "robot_fin_l": lambda b: add_fin(b, 1), "robot_fin_r": lambda b: add_fin(b, -1)}
    notes = {
        "robot_body": "Light-bulb shaped shell leaning 18 degrees forward: eye, brass portholes with guard bars, "
                      "handle, whip antenna, threaded brass tail (the thruster, Emissive_Core contact at its tip). "
                      "Faces +X. Origin = core center. The core sits in an open socket through the body (visible "
                      "from both sides). Exclude the body from the core light's shadow casting or the shell will "
                      "block it. It reads best yawed 25-35 degrees toward the camera so the eye shows.",
        "robot_core": "Glowing core sphere, radius %.3f m; scale 0.9-1.12 to pulse (clears the socket)." % CORE_R,
        "robot_ring": "Halo around the threaded tail. Spins about spin_axis (the leaning body axis, in body space).",
        "robot_fin_l": "Left (+Y) fin, origin at its hinge. Flap about hinge_axis, sweep about sweep_axis.",
        "robot_fin_r": "Right (-Y) fin, origin at its hinge. Flap about hinge_axis, sweep about sweep_axis.",
    }
    objs = {}
    for name, fn in adders.items():
        b = core.Builder(name)
        fn(b)
        piv = pivots[name]
        for v in b.bm.verts:
            v.co -= piv
        objs[name] = core.finalize(b, sharp_angle=42.0, weld=1e-5)
    extra = {
        "robot_body": {"attach": {"core": [0, 0, 0], "ring": r3(pivots["robot_ring"]), "fin_l": r3(hpl),
                                  "fin_r": r3(hpr), "eye_forward": [1, 0, 0], "light": [0, 0, 0]}},
        "robot_core": {"attach_to": "robot_body", "pivot_in_body": [0, 0, 0]},
        "robot_ring": {"attach_to": "robot_body", "pivot_in_body": r3(pivots["robot_ring"]), "spin_axis": r3(HEAD)},
        "robot_fin_l": {"attach_to": "robot_body", "pivot_in_body": r3(hpl), "hinge_axis": r3(cl),
                        "sweep_axis": r3(bnl), "span_dir": r3(sl)},
        "robot_fin_r": {"attach_to": "robot_body", "pivot_in_body": r3(hpr), "hinge_axis": r3(cr),
                        "sweep_axis": r3(bnr), "span_dir": r3(sr)},
    }
    for name, o in objs.items():
        if core.wanted(args, name) or core.wanted(args, "robot"):
            core.ship(o, args, "robot", "pivot (see pivot_in_body); body and core share the core center",
                      notes[name], **extra[name])
    # assembled
    b = core.Builder("robot")
    for fn in adders.values():
        fn(b)
    whole = core.finalize(b, sharp_angle=42.0, weld=1e-5)
    core.ship(whole, args, "robot", "core center (body bottom at z = bounds_min.z)",
              "All parts merged into one static mesh for menus and stills; the game uses the separate parts.")
    whole.hide_render = True
    for name, o in objs.items():
        o.location = pivots[name]
    parts = list(objs.values())
    kw = dict(ground=False)
    preview.shots(parts, args, "robot_side", color="cyan", lit_az=90, lit_el=0, day_az=90, day_el=0, lens=85,
                  light_pos=(0.9, 0.5, 0.8), light_power=0.5, **kw)
    preview.shots(parts, args, "robot", color="cyan", lit_az=48, lit_el=10, day_az=40, day_el=14, lens=70,
                  light_pos=(0.9, 0.4, 0.9), light_power=0.5, **kw)
    preview.shots(parts, args, "robot_back", color="amber", lit_az=128, lit_el=16, lens=70, day=False,
                  light_pos=(0.1, 0.4, 0.9), light_power=0.5, **kw)
    preview.shots(parts, args, "robot_game", color="cyan", lit_az=90, lit_el=0, lens=85, margin=0.16, day=False,
                  key=False, **kw)


if __name__ == "__main__":
    main()
