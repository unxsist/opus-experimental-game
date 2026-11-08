"""Dutch omafiets (Oma-style city bike): bike_omafiets (black) and bike_omafiets_b (colored frame).

28" wheels (40-635) with 36 3-cross spokes, curved step-through down tube with twin laterals,
closed chain case, full fenders, rear rack, rear double stand (deployed), swept-back bars,
sprung leather saddle, head lamp, ring lock. +X is forward, the drive side is -Y (right).
"""
import math
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from mathutils import Matrix, Vector  # noqa: E402

from kit import core, preview  # noqa: E402
from kit.core import V, clamp, lerp, smoothstep  # noqa: E402

R_TIRE = 0.3555        # outer tire radius
R_TUBE = 0.0190        # tire section radius
R_RIM_BEAD = 0.3175    # 635 mm bead seat
WB = 1.17              # wheelbase
REAR = V((-WB / 2, 0, R_TIRE))
FRONT = V((WB / 2, 0, R_TIRE))
BB = V((-0.115, 0, 0.285))
HEAD_ANGLE = math.radians(68)
SEAT_ANGLE = math.radians(68)
RAKE = 0.06

AX_DIR = V((-math.cos(HEAD_ANGLE), 0, math.sin(HEAD_ANGLE)))
TRAIL = (R_TIRE * math.cos(HEAD_ANGLE) - RAKE) / math.sin(HEAD_ANGLE)
AX_G = V((FRONT.x + TRAIL, 0, 0))


def axis_pt(s):
    return AX_G + AX_DIR * s


ST_DIR = V((-math.cos(SEAT_ANGLE), 0, math.sin(SEAT_ANGLE)))
ST_TOP = BB + ST_DIR * 0.56
HT_BOT = axis_pt(0.76)
HT_TOP = axis_pt(0.98)


def wheel(b, hub, rear, frame_mat):
    """Tire, rim, spokes, hub. hub = axle center."""
    yax = V((0, 1, 0))
    # tire: torus
    rc = R_TIRE - R_TUBE

    def tire(u, v):
        a = 2 * math.pi * v
        ph = 2 * math.pi * u
        rad = V((math.cos(a), 0, math.sin(a)))
        # slightly flattened balloon section
        return hub + rad * (rc + R_TUBE * math.cos(ph)) + yax * (R_TUBE * 1.02 * math.sin(ph))

    f, _ = b.surface(tire, 12, 64, "Rubber_Black", closed_u=True, closed_v=True,
                     uv_fn=lambda u, v: (u * 2 * math.pi * R_TUBE, v * 2 * math.pi * rc))
    # rim: box-section profile swept around (closed), sits inside the tire bead
    prof = [(R_RIM_BEAD + 0.004, 0.0105), (R_RIM_BEAD - 0.004, 0.0108), (R_RIM_BEAD - 0.014, 0.0095),
            (R_RIM_BEAD - 0.019, 0.006), (R_RIM_BEAD - 0.019, -0.006), (R_RIM_BEAD - 0.014, -0.0095),
            (R_RIM_BEAD - 0.004, -0.0108), (R_RIM_BEAD + 0.004, -0.0105), (R_RIM_BEAD + 0.001, 0.0)]

    def rim(u, v):
        a = 2 * math.pi * v
        i0 = int(round(u * len(prof))) % len(prof)
        r, y = prof[i0]
        return hub + V((math.cos(a), 0, math.sin(a))) * r + yax * y

    nprof = len(prof)
    b.surface(lambda u, v: rim(u, v), nprof, 72, "Metal_Chrome", closed_u=True, closed_v=True,
              smooth=True, uv_fn=lambda u, v: (u * 0.06, v * 2.0))
    # hub
    if rear:
        hub_prof = [(0.006, -0.068), (0.012, -0.066), (0.012, -0.058), (0.058, -0.056),
                    (0.060, -0.048), (0.030, -0.044), (0.030, -0.036), (0.044, -0.034),
                    (0.044, -0.028), (0.036, -0.026), (0.038, 0.0), (0.036, 0.026), (0.044, 0.028),
                    (0.044, 0.034), (0.022, 0.036), (0.020, 0.06), (0.012, 0.062), (0.006, 0.068)]
        flanges = (-0.031, 0.031)
        fl_r = 0.041
    else:
        hub_prof = [(0.006, -0.054), (0.012, -0.052), (0.012, -0.046), (0.046, -0.044),
                    (0.048, -0.036), (0.030, -0.033), (0.030, -0.028), (0.034, -0.026),
                    (0.034, -0.020), (0.018, -0.018), (0.016, 0.0), (0.018, 0.018), (0.034, 0.020),
                    (0.034, 0.026), (0.018, 0.028), (0.014, 0.048), (0.012, 0.052), (0.006, 0.054)]
        flanges = (-0.023, 0.023)
        fl_r = 0.031
    m = Matrix.Translation(hub) @ core.rot_x(-math.pi / 2)  # lathe axis Z -> +Y
    hp = [(r, -y) for r, y in hub_prof]
    b.lathe(hp, "Metal_Chrome", segments=20, m=m)
    # axle nuts
    for sgn in (-1, 1):
        y = (0.068 if rear else 0.054) * sgn
        b.tube([hub + yax * y, hub + yax * (y + 0.012 * sgn)], 0.0085, "Metal_Chrome", sides=6)
    # spokes: 36, 3-cross, alternating flanges
    n = 36
    for k in range(n):
        side = 0 if k % 2 == 0 else 1
        fy = flanges[side]
        hub_ang = math.radians(10 * k)
        lead = 1 if (k // 2) % 2 == 0 else -1
        rim_ang = hub_ang + lead * math.radians(60)
        h = hub + V((math.cos(hub_ang) * fl_r, fy, math.sin(hub_ang) * fl_r))
        rr = R_RIM_BEAD - 0.017
        r = hub + V((math.cos(hub_ang) * rr, fy * 0.08, math.sin(hub_ang) * rr))
        # 3-cross: hub end rotated relative to rim end
        h = hub + V((math.cos(rim_ang) * fl_r, fy, math.sin(rim_ang) * fl_r))
        b.tube([h, r], 0.0011, "Metal_Chrome", sides=4, caps=False)


def fender(b, hub, a0, a1, mat, width=0.058, n=40):
    """C-section fender from angle a0 to a1 (deg, from +X toward +Z) around hub."""
    rf = R_TIRE + 0.018
    hw = width / 2
    th = 0.0016
    k = 11
    outer, inner = [], []
    for i in range(k):
        y = -hw + 2 * hw * i / (k - 1)
        dr = -0.017 * (y / hw) ** 2
        outer.append((dr, y))
        inner.append((dr - th, y * (1 - th / hw)))
    loop = outer + list(reversed(inner))

    def fn(u, v):
        a = math.radians(lerp(a0, a1, v))
        rad = V((math.cos(a), 0, math.sin(a)))
        i = int(round(u * len(loop))) % len(loop)
        dr, y = loop[i]
        return hub + rad * (rf + dr) + V((0, y, 0))

    faces, grid = b.surface(fn, len(loop), n, mat, closed_u=True, smooth=True,
                            uv_fn=lambda u, v: (u * 0.12, v * math.radians(abs(a1 - a0)) * rf))
    b.cap(grid[0][:len(loop)], mat, flip=False)
    b.cap(grid[-1][:len(loop)], mat, flip=True)
    return rf


def fender_pt(hub, ang_deg, rf, y=0.0):
    a = math.radians(ang_deg)
    return hub + V((math.cos(a), 0, math.sin(a))) * rf + V((0, y, 0))


def chain_case(b, mat):
    """Closed chain case enclosing chainring and sprocket, on the drive side."""
    c0, r0 = V((BB.x, BB.z, 0)), 0.112
    c1, r1 = V((REAR.x, REAR.z, 0)), 0.062
    d = (c1 - c0)
    L = d.length
    dn = d / L
    # external tangent points sit at +-phi from the center line on both circles
    phi = math.pi / 2 - math.asin((r0 - r1) / L)
    base = math.atan2(dn.y, dn.x)
    a_top, a_bot = base + phi, base - phi
    pts = []
    n0, n1 = 22, 12
    for i in range(n0 + 1):  # around the chainring end, via the front
        pts.append(c0 + V((math.cos(lerp(a_top, a_bot + 2 * math.pi, i / n0)),
                           math.sin(lerp(a_top, a_bot + 2 * math.pi, i / n0)), 0)) * r0)
    for i in range(n1 + 1):  # around the sprocket end, via the back
        pts.append(c1 + V((math.cos(lerp(a_bot, a_top, i / n1)), math.sin(lerp(a_bot, a_top, i / n1)), 0)) * r1)
    # ensure CCW in (x,z)
    area = sum(pts[i].x * pts[(i + 1) % len(pts)].y - pts[(i + 1) % len(pts)].x * pts[i].y
               for i in range(len(pts)))
    if area < 0:
        pts.reverse()
    # dedupe near-coincident
    clean = []
    for p in pts:
        if not clean or (p - clean[-1]).length > 1e-4:
            clean.append(p)
    if (clean[0] - clean[-1]).length < 1e-4:
        clean.pop()
    pts = clean
    npt = len(pts)
    # outward normals in plane
    nrm = []
    for i in range(npt):
        t = (pts[(i + 1) % npt] - pts[i - 1]).normalized()
        nrm.append(V((t.y, -t.x, 0)))
    y0, h, rr = -0.056, 0.042, 0.016
    nphi = 6

    def fn(u, v):
        i = int(round(u * npt)) % npt
        phi = math.pi * v
        o = pts[i] - nrm[i] * rr
        q = o + nrm[i] * (rr * math.sin(phi))
        y = y0 - (h / 2) * math.cos(phi)
        return V((q.x, y, q.y))

    faces, grid = b.surface(fn, npt, nphi, mat, closed_u=True, smooth=True,
                            uv_fn=lambda u, v: (u * 1.2, v * 0.07))
    f0 = b.cap(grid[0][:npt], mat, flip=False)
    f1 = b.cap(grid[-1][:npt], mat, flip=True)
    # make cap orientation outward: outer face (y0 - h/2) must face -Y
    for f in f0:
        f.normal_update()
        if f.normal.y > 0:
            f.normal_flip()
    for f in f1:
        f.normal_update()
        if f.normal.y < 0:
            f.normal_flip()
    return y0 - h / 2


def saddle(b, at, mat_top, mat_metal):
    """Sprung leather saddle (B66 type). `at` = clamp point under the saddle."""
    L = 0.275
    nose = at + V((0.115, 0, 0.055))

    def half_w(v):   # v=0 nose, 1 rear
        return lerp(0.026, 0.118, smoothstep(0.08, 0.95, v) ** 0.9)

    def top_z(v):
        return 0.058 - 0.010 * math.sin(math.pi * v) + 0.006 * v

    skirt = 0.032
    prof_n = 14

    def section(v, u):
        """closed superellipse cross-section, domed top, skirt deepening toward the rear."""
        w = half_w(v)
        hh = 0.5 * skirt * (0.55 + 0.45 * smoothstep(0.1, 0.9, v))
        zc = top_z(v) - hh
        t = u * 2 * math.pi
        c, sn = math.cos(t), math.sin(t)
        x = w * math.copysign(abs(c) ** 0.28, c)
        z = zc + hh * math.copysign(abs(sn) ** 0.45, sn)
        if sn > 0:
            z += 0.007 * (1 - (x / w) ** 2)
        return V((x, z))

    def fn(u, v):
        s = section(v, u)
        x_along = lerp(0.115, 0.115 - L, v)
        return at + V((x_along, s.x, s.y))

    faces, grid = b.surface(fn, 20, 14, mat_top, closed_u=True, smooth=True,
                            uv_fn=lambda u, v: (u * 0.5, v * L))
    b.cap(grid[0][:20], mat_top, flip=True)
    b.cap(grid[-1][:20], mat_top, flip=False)
    # rails and springs
    for sgn in (-1, 1):
        y = 0.028 * sgn
        rail = [at + V((0.10, y * 0.5, 0.035)), at + V((0.04, y, 0.012)), at + V((-0.06, y, 0.012)),
                at + V((-0.12, y * 2.2, 0.010))]
        b.tube(core.catmull(rail, 5), 0.0035, mat_metal, sides=6)
        # coil spring at the rear
        base = at + V((-0.125, 0.055 * sgn, -0.035))
        top = at + V((-0.135, 0.055 * sgn, 0.030))
        turns, npt = 6.5, 80
        pts = []
        for i in range(npt):
            t = i / (npt - 1)
            a = t * turns * 2 * math.pi
            rr = lerp(0.016, 0.012, t)
            p = base.lerp(top, t) + V((math.cos(a) * rr, math.sin(a) * rr, 0))
            pts.append(p)
        b.tube(pts, 0.0028, mat_metal, sides=6, caps=False)
    # spring lower bar and clamp
    b.tube([at + V((-0.125, 0.06, -0.035)), at + V((-0.125, -0.06, -0.035))], 0.004, mat_metal, sides=6)
    b.tube([at + V((-0.125, 0.0, -0.035)), at + V((0.0, 0.0, 0.0)), at + V((0.06, 0.0, 0.012))],
           0.006, mat_metal, sides=8)
    b.box_c(at, (0.04, 0.05, 0.025), mat_metal, bevel=0.004)


def build(name, frame_mat):
    b = core.Builder(name)
    blk = "Metal_Painted_Black"
    fm = frame_mat
    chrome = "Metal_Chrome"

    # --- wheels -----------------------------------------------------------------------------
    wheel(b, REAR, True, fm)
    wheel(b, FRONT, False, fm)

    # --- frame --------------------------------------------------------------------------------
    # head tube (lugged)
    b.tube([axis_pt(0.755), axis_pt(0.985)], 0.0185, fm, sides=16)
    b.tube([axis_pt(0.75), axis_pt(0.775)], 0.0215, fm, sides=16)
    b.tube([axis_pt(0.962), axis_pt(0.99)], 0.0215, fm, sides=16)
    # step-through down tube (the oma swan curve)
    dt = core.catmull([axis_pt(0.80) + V((0.006, 0, 0)), V((0.32, 0, 0.62)), V((0.215, 0, 0.415)),
                       V((0.06, 0, 0.312)), BB + V((0.02, 0, 0.004))], 7)
    b.tube(dt, 0.0172, fm, sides=14)
    # seat tube
    b.tube([BB - ST_DIR * 0.01, ST_TOP + ST_DIR * 0.03], 0.0145, fm, sides=14)
    b.tube([ST_TOP - ST_DIR * 0.02, ST_TOP + ST_DIR * 0.035], 0.0175, fm, sides=14)  # seat lug
    # bottom bracket shell
    b.tube([BB + V((0, -0.035, 0)), BB + V((0, 0.035, 0))], 0.021, fm, sides=16)
    # twin laterals: head tube -> rear dropouts
    for sgn in (-1, 1):
        a = axis_pt(0.935) + V((0.004, 0.011 * sgn, 0))
        z = REAR + V((0.012, 0.060 * sgn, 0.006))
        b.tube([a, z], 0.0088, fm, sides=10)
        # chainstays (slight S bend)
        cs = core.catmull([BB + V((-0.02, 0.022 * sgn, 0.0)), BB + V((-0.18, 0.050 * sgn, 0.02)),
                           REAR + V((0.05, 0.060 * sgn, -0.006)), REAR + V((0.0, 0.062 * sgn, 0.0))], 5)
        b.tube(cs, 0.0095, fm, sides=10)
        # seat stays
        ss = [ST_TOP + V((-0.006, 0.016 * sgn, -0.02)), REAR + V((0.008, 0.062 * sgn, 0.012))]
        b.tube(ss, 0.0078, fm, sides=10)
        # rear dropout plate
        b.box_c(REAR + V((0.004, 0.062 * sgn, 0.0)), (0.05, 0.006, 0.038), fm,
                m=None, bevel=0.003)
    # seat stay bridge and chainstay bridge
    sst = (ST_TOP + V((0, 0, -0.02))).lerp(REAR, 0.35)
    b.tube([sst + V((0, -0.035, 0)), sst + V((0, 0.035, 0))], 0.006, fm, sides=8)

    # --- fork ---------------------------------------------------------------------------------
    crown = axis_pt(0.735)
    b.box_c(crown, (0.042, 0.122, 0.026), fm, m=None, bevel=0.012)
    perp = V((math.sin(HEAD_ANGLE), 0, math.cos(HEAD_ANGLE)))  # forward-perpendicular to axis
    for sgn in (-1, 1):
        y = 0.048 * sgn
        p0 = crown + V((0, y, -0.01))
        p1 = axis_pt(0.55) + V((0, y, 0))
        p2 = axis_pt(0.43) + perp * 0.02 + V((0, y, 0))
        p3 = FRONT + V((0, 0.05 * sgn, 0.004))
        blade = core.bezier_points(p0, p1, p2, p3, 14)
        rads = [lerp(0.0125, 0.0085, i / 13) for i in range(14)]
        b.tube(blade, rads, fm, sides=10)
        b.box_c(FRONT + V((0.0, 0.05 * sgn, 0.0)), (0.035, 0.006, 0.03), fm, bevel=0.003)
    # steerer above head tube and quill stem
    stem_top = axis_pt(1.075)
    b.tube([axis_pt(0.985), stem_top], 0.0125, chrome, sides=12)
    b.tube([axis_pt(0.985), axis_pt(1.0)], 0.02, chrome, sides=14)  # headset nut
    clamp_pt = stem_top + V((0.035, 0, 0.012))
    b.tube([stem_top - AX_DIR * 0.01, stem_top + V((0.01, 0, 0.008)), clamp_pt], 0.0115, chrome, sides=10)

    # --- handlebar (swept back) --------------------------------------------------------------
    pivots = {}
    for sgn in (-1, 1):
        ctrl = [clamp_pt + V((0, 0.0, 0)), clamp_pt + V((0.0, 0.07 * sgn, 0.004)),
                clamp_pt + V((-0.035, 0.17 * sgn, 0.02)), clamp_pt + V((-0.12, 0.245 * sgn, 0.035)),
                clamp_pt + V((-0.22, 0.282 * sgn, 0.035)), clamp_pt + V((-0.31, 0.292 * sgn, 0.028))]
        bar = core.catmull(ctrl, 6)
        b.tube(bar, 0.0111, blk, sides=12, caps=False)
        # grip on the last part
        grip = core.resample(core.catmull(bar[-12:], 2), 8)
        b.tube(grip, [0.0158, 0.0165, 0.0168, 0.0168, 0.0168, 0.0166, 0.0162, 0.016],
               "Leather_Brown", sides=12)
        # roller-brake lever: pivot block on the bar, lever hanging below and outside the grip
        piv = bar[-13]
        pivots[sgn] = piv
        b.box_c(piv + V((0, 0, -0.004)), (0.028, 0.03, 0.03), chrome, bevel=0.006)
        out = V((0, 0.012 * sgn, -0.034))
        lev = [piv + V((0, 0, -0.016)), grip[2] + out, grip[6] + out + V((0, 0.004 * sgn, 0.006))]
        b.tube(core.catmull(lev, 4), 0.0045, chrome, sides=6)
    b.tube([clamp_pt + V((0, -0.025, 0)), clamp_pt + V((0, 0.025, 0))], 0.0145, chrome, sides=12)
    # bell on the left bar
    bell_at = clamp_pt + V((-0.05, 0.19, 0.04))
    b.lathe([(0.0, 0.0), (0.028, 0.002), (0.029, 0.008), (0.024, 0.018), (0.012, 0.025), (0.0, 0.027)],
            chrome, segments=18, m=Matrix.Translation(bell_at))

    # --- saddle and seat post ------------------------------------------------------------------
    sp_top = ST_TOP + ST_DIR * 0.175
    b.tube([ST_TOP, sp_top], 0.0118, chrome, sides=12)
    saddle(b, sp_top + V((0.0, 0, 0.012)), "Leather_Brown", chrome)

    # --- fenders ------------------------------------------------------------------------------
    rf = fender(b, FRONT, -18, 205, fm, width=0.06)
    fender(b, REAR, -8, 190, fm, width=0.062)
    # front mudflap
    mf = fender_pt(FRONT, -18, rf)
    b.box(V((-0.003, -0.026, -0.10)), V((0.003, 0.026, 0.0)), "Rubber_Black",
          m=Matrix.Translation(mf + V((0.006, 0, 0.004))) @ core.rot_y(math.radians(-14)))
    # fender stays (pairs)
    for hub, angs, yspan in ((FRONT, (30,), 0.05), (REAR, (165, 120), 0.062)):
        for a in angs:
            for sgn in (-1, 1):
                p = fender_pt(hub, a, rf - 0.011, 0.026 * sgn)
                b.tube([p, hub + V((0.0, yspan * sgn + 0.004 * sgn, 0.0))], 0.0026, chrome, sides=6)
    # fender bridge to fork crown
    b.tube([crown + V((0.0, 0, -0.012)), fender_pt(FRONT, 102, rf + 0.004)], 0.004, fm, sides=6)

    # --- chain case, cranks, pedals -----------------------------------------------------------
    y_out = chain_case(b, fm)
    for sgn, ang in ((-1, 0.0), (1, math.pi)):
        y = (y_out - 0.012) if sgn < 0 else 0.062
        a = V((math.cos(ang), 0, math.sin(ang)))
        c0 = BB + V((0, y, 0))
        c1 = c0 + a * 0.17
        b.tube([c0, c1], [0.0115, 0.009], chrome, sides=8)
        b.tube([c0 + V((0, -0.006 * sgn, 0)), c0 + V((0, 0.006 * sgn, 0))], 0.017, chrome, sides=12)
        # pedal: spindle + rubber block pedal
        py0 = c1.y + (-0.008 if sgn < 0 else 0.008)
        py1 = c1.y + (-0.112 if sgn < 0 else 0.112)
        pc = V((c1.x, (py0 + py1) / 2, c1.z))
        b.tube([V((c1.x, c1.y, c1.z)), V((c1.x, py0 + (-0.012 if sgn < 0 else 0.012), c1.z))], 0.006,
               chrome, sides=6)
        b.box_c(pc, (0.074, abs(py1 - py0), 0.024), "Rubber_Black", bevel=0.004)
        b.box_c(pc, (0.05, abs(py1 - py0) + 0.008, 0.012), chrome)
    # BB spindle
    b.tube([BB + V((0, y_out - 0.014, 0)), BB + V((0, 0.066, 0))], 0.008, chrome, sides=8)

    # --- rear rack -------------------------------------------------------------------------
    z_r = R_TIRE * 2 + 0.072
    x0, x1 = -0.40, -0.82
    hw = 0.072
    rail_mat = fm
    for sgn in (-1, 1):
        rail = [V((x0, hw * sgn, z_r)), V((x1, hw * sgn, z_r))]
        b.tube(rail, 0.0058, rail_mat, sides=8)
    # rear loop and cross bars
    loop = [V((x1, -hw, z_r))] + [V((x1 - 0.03 * math.sin(math.pi * t), -hw + 2 * hw * t, z_r))
                                  for t in [i / 8 for i in range(1, 8)]] + [V((x1, hw, z_r))]
    b.tube(loop, 0.0058, rail_mat, sides=8, caps=False)
    for x in (-0.44, -0.53, -0.62, -0.71, -0.79):
        b.tube([V((x, -hw, z_r - 0.002)), V((x, hw, z_r - 0.002))], 0.0042, rail_mat, sides=6)
    b.tube([V((x0, -hw, z_r)), V((x0 + 0.02, 0, z_r)), V((x0, hw, z_r))], 0.0058, rail_mat, sides=8)
    # rack stays to dropouts and front struts to seat stays
    for sgn in (-1, 1):
        for x in (-0.58, -0.76):
            top = V((x, hw * sgn, z_r - 0.004))
            bot = REAR + V((0.0, 0.07 * sgn, 0.018))
            b.tube([top, bot], 0.0055, rail_mat, sides=8)
        sstay = (ST_TOP + V((-0.006, 0.016 * sgn, -0.02))).lerp(REAR + V((0.008, 0.062 * sgn, 0.012)), 0.18)
        b.tube([V((x0 + 0.01, hw * sgn, z_r - 0.002)), sstay], 0.004, rail_mat, sides=6)
    # snelbinders: three flat elastic straps along the rack
    for y in (-0.045, 0.0, 0.045):
        b.box(V((x1 + 0.0, y - 0.008, z_r + 0.0055)), V((x0 + 0.03, y + 0.008, z_r + 0.0095)),
              "Rubber_Black")
    # --- rear stand (deployed) ---------------------------------------------------------------
    foot_x = REAR.x - 0.10
    for sgn in (-1, 1):
        top = REAR + V((0.0, 0.078 * sgn, 0.0))
        bot = V((foot_x, 0.15 * sgn, 0.012))
        b.tube([top, top.lerp(bot, 0.5) + V((0, 0.012 * sgn, 0)), bot], 0.0085, fm, sides=8)
        b.box_c(V((foot_x, 0.15 * sgn, 0.006)), (0.06, 0.03, 0.012), "Rubber_Black", bevel=0.003)
    b.tube([V((foot_x + 0.01, -0.14, 0.03)), V((foot_x + 0.01, 0.14, 0.03))], 0.0065, fm, sides=8)

    # chain case crank cover
    cm = Matrix.Translation(BB + V((0, y_out, 0))) @ core.rot_x(math.pi / 2)
    b.lathe([(0.0, 0.004), (0.03, 0.004), (0.042, 0.002), (0.044, -0.002)], fm, segments=24, m=cm)

    # --- brake cables (roller brakes) -----------------------------------------------------
    lever_r = pivots[-1] + V((0.012, 0.0, -0.012))
    lever_l = pivots[1] + V((0.012, 0.0, -0.012))
    front_cable = [lever_r, clamp_pt + V((0.06, -0.12, -0.04)), axis_pt(0.97) + V((0.07, -0.03, 0.0)),
                   axis_pt(0.74) + V((0.02, -0.07, 0.0)), axis_pt(0.55) + V((0.0, -0.066, 0.0)),
                   FRONT + V((-0.03, -0.068, 0.07))]
    b.tube(core.catmull(front_cable, 6), 0.0024, "Rubber_Black", sides=5)
    rear_cable = [lever_l, clamp_pt + V((0.05, 0.12, -0.05)), axis_pt(0.97) + V((0.06, 0.03, -0.02)),
                  axis_pt(0.90) + V((0.0, 0.024, 0.0)),
                  (axis_pt(0.935) + V((0.004, 0.022, 0))).lerp(REAR + V((0.012, 0.072, 0.006)), 0.3),
                  (axis_pt(0.935) + V((0.004, 0.022, 0))).lerp(REAR + V((0.012, 0.072, 0.006)), 0.85),
                  REAR + V((0.05, 0.075, -0.02))]
    b.tube(core.catmull(rear_cable, 6), 0.0024, "Rubber_Black", sides=5)
    # brake reaction arms on the hubs (non-drive side)
    for hub, yy, ln in ((FRONT, -0.06, 0.09), (REAR, 0.072, 0.11)):
        b.box(V((-ln, -0.003, -0.008)), V((0.0, 0.003, 0.008)), blk,
              m=Matrix.Translation(hub + V((0, yy, 0))) @ core.rot_y(math.radians(-8)))

    # --- head lamp, rear lamp, ring lock -------------------------------------------------
    lamp_at = crown + V((0.06, 0, 0.0))
    b.tube([crown + V((0.0, 0, 0.0)), lamp_at], 0.004, chrome, sides=6)
    lm = Matrix.Translation(lamp_at + V((0.008, 0, 0))) @ core.rot_y(math.pi / 2)
    b.lathe([(0.0, -0.035), (0.016, -0.034), (0.03, -0.02), (0.036, 0.0), (0.037, 0.012),
             (0.034, 0.014)], chrome, segments=18, m=lm)
    b.lathe([(0.034, 0.014), (0.026, 0.017), (0.0, 0.019)], "Window_Glass", segments=18, m=lm)
    # rear lamp on the rack end
    rl = V((x1 - 0.02, 0.0, z_r - 0.03))
    b.box_c(rl, (0.025, 0.09, 0.04), blk, bevel=0.006)
    b.box_c(rl + V((-0.0125, 0, 0.0)), (0.004, 0.072, 0.026), "Window_Glass")
    # ring lock on the seat stays, straddling the rear tire
    ang = 66.0
    lc = fender_pt(REAR, ang, R_TIRE + 0.005)
    rad = V((math.cos(math.radians(ang)), 0, math.sin(math.radians(ang))))
    tng = V((-rad.z, 0, rad.x))
    lmtx = core.frame_matrix(tng, V((0, 1, 0)), rad, lc)
    b.box(V((-0.035, -0.045, -0.02)), V((0.035, 0.045, 0.012)), blk, m=lmtx, bevel=0.008)
    b.box(V((-0.03, -0.047, -0.016)), V((-0.012, -0.044, 0.004)), chrome, m=lmtx)

    obj = core.finalize(b, sharp_angle=50.0)
    return obj


def main():
    args = core.parse_args()
    core.reset_scene()
    out = []
    for name, fm in (("bike_omafiets", "Metal_Painted_Black"), ("bike_omafiets_b", "Metal_Painted_Color")):
        if not core.wanted(args, name):
            continue
        obj = build(name, fm)
        core.ship(obj, args, "prop", 18.0, 0.0,
                  "Dutch omafiets, stands on its rear double stand. "
                  + ("Frame, fenders, chain case and rack use Metal_Painted_Color (tint per instance)."
                     if fm == "Metal_Painted_Color" else "All-black classic."))
        out.append(obj)
    if not args.no_preview:
        for obj in out:
            preview.standard([obj], args, obj.name, az=-55.0, el=12.0, lens=50.0,
                             extra_views=[dict(suffix="side", az=-90.0, el=2.0, lens=85.0, margin=0.92),
                                          dict(suffix="detail", az=-30.0, el=30.0, lens=60.0,
                                               target=V((-0.1, 0, 0.55)), dist=1.6)])


if __name__ == "__main__":
    main()
