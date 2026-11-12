"""SPARK procedural asset kit: mesh building, UVs, materials, export.

Conventions (Unreal import depends on them):
  meters, Z up, gameplay plane XZ (camera looks along -Y), origin per asset as recorded in the
  manifest, modifiers/transforms applied, world-scale UVs (1 UV unit = 1 m), material slots
  named from MATERIALS. Hard surfaces get face-weighted custom normals (bevels shade smoothly,
  big faces stay flat).

Only stable data APIs (bpy.data, bmesh, mathutils) are used for geometry so the scripts run
unchanged on Blender 4.5 and 5.x.
"""
import argparse
import json
import math
import os
import random
import sys

import bmesh
import bpy
from mathutils import Matrix, Vector, geometry, noise

# ----------------------------------------------------------------------------------------------
# Materials. sRGB base color, roughness, metallic, extra. Unreal swaps these for real materials
# by slot name; the colors only make previews and the glTF placeholders read correctly.
# ----------------------------------------------------------------------------------------------
MATERIALS = {
    "Hull_Dark": ((0.17, 0.18, 0.20), 0.46, 0.6, {}),
    "Hull_Rust": ((0.34, 0.18, 0.10), 0.80, 0.2, {}),
    "Hull_Green": ((0.15, 0.27, 0.22), 0.50, 0.3, {}),
    "Metal_Bare": ((0.56, 0.57, 0.58), 0.34, 1.0, {}),
    "Metal_Brass": ((0.74, 0.52, 0.24), 0.30, 1.0, {}),
    "Rubber_Black": ((0.03, 0.03, 0.032), 0.80, 0.0, {}),
    "Concrete": ((0.44, 0.43, 0.41), 0.90, 0.0, {}),
    "Glass_Dark": ((0.015, 0.02, 0.028), 0.05, 0.0, {}),
    "Emissive_Core": ((0.30, 0.90, 1.00), 0.4, 0.0, {"emit": 7.0}),
    "Emissive_Lamp": ((1.00, 0.74, 0.40), 0.4, 0.0, {"emit": 9.0}),
    "Emissive_Line": ((0.35, 0.88, 1.00), 0.4, 0.0, {"emit": 5.0}),
    "Crystal": ((0.45, 0.88, 1.00), 0.08, 0.0, {"emit": 0.35}),
    "Moss": ((0.20, 0.33, 0.10), 0.95, 0.0, {}),
    "Leaf_Fern": ((0.15, 0.38, 0.12), 0.55, 0.0, {}),
    "Vine": ((0.22, 0.25, 0.11), 0.70, 0.0, {}),
    # New slot (documented in Spark/Art/README.md): the hero robot's own worn cream enamel, so the
    # star never shares paint with the level and always reads against it.
    "Robot_Shell": ((0.80, 0.76, 0.66), 0.36, 0.0, {}),
    # Threat slots (build_threats.py): the machine's immune system. One red eye/core per enemy,
    # near-black gunmetal armor, chipped hazard-yellow paint.
    "Emissive_Enemy": ((1.00, 0.10, 0.05), 0.4, 0.0, {"emit": 9.0}),
    "Enemy_Shell": ((0.075, 0.08, 0.09), 0.36, 0.9, {}),
    "Hazard_Paint": ((0.93, 0.66, 0.05), 0.48, 0.0, {}),
    # Augment slots (build_augments.py): the salvage the robot bolts onto itself. All exist in the
    # engine (Tools/Editor/build_materials.py); the colors here only serve the previews.
    "Paint_White": ((0.90, 0.91, 0.92), 0.38, 0.0, {}),
    "Steel_Brushed": ((0.72, 0.73, 0.75), 0.30, 1.0, {}),
    "Glass_Frost": ((0.62, 0.86, 0.82), 0.10, 0.0, {}),
    "Carbon": ((0.085, 0.085, 0.095), 0.45, 0.3, {}),
    "Enamel_Red": ((0.72, 0.10, 0.08), 0.28, 0.2, {}),
    "Chrome": ((0.95, 0.95, 0.96), 0.07, 1.0, {}),
    # Themed-level slots (build_glasshouse.py and the other level kits). The colors are the sRGB
    # equivalents of the engine's kit materials (Spark/Tools/Editor/build_materials.py).
    "Soil": ((0.25, 0.21, 0.17), 0.95, 0.0, {}),
    "Leaf_Lush": ((0.30, 0.53, 0.25), 0.45, 0.0, {}),
    "Flower_Warm": ((0.93, 0.51, 0.35), 0.50, 0.0, {}),
    "Flower_Cool": ((0.70, 0.58, 0.95), 0.50, 0.0, {}),
    "Light_Panel": ((1.00, 0.98, 0.94), 0.4, 0.0, {"emit": 5.0}),
    # Themed-level slots (build_cleanroom.py and the other level kits). The colors are the sRGB
    # equivalents of the engine's kit materials (Spark/Tools/Editor/build_materials.py).
    "Glass_Black": ((0.117, 0.125, 0.152), 0.04, 0.0, {}),
    "Plastic_Orange": ((0.93, 0.585, 0.222), 0.40, 0.0, {}),
}


# Assets are authored in GAME coordinates (X right, Z up, +Y toward the camera). Unreal's glTF
# import (Interchange) maps UE.Y = -Blender.Y, so finalize() mirrors every mesh in Y (with the
# winding fixed): the objects in the Blender scene and in the .glb files are in "export space"
# (y negated) and land in Unreal exactly as authored. Manifest numbers are game coordinates.
MIRROR_Y = True


def _merge_slot_files():
    """Level kits bring their own slots in kit/slots_*.py (a SLOTS dict each, same tuples as
    MATERIALS). Names already in MATERIALS win."""
    import glob
    import importlib
    for path in sorted(glob.glob(os.path.join(os.path.dirname(os.path.abspath(__file__)), "slots_*.py"))):
        mod = importlib.import_module("." + os.path.basename(path)[:-3], __package__)
        for name, spec in mod.SLOTS.items():
            MATERIALS.setdefault(name, spec)


_merge_slot_files()


def scene_pos(p):
    """Game-space point -> Blender scene (export space) point."""
    p = Vector(p)
    return Vector((p.x, -p.y, p.z)) if MIRROR_Y else p


def srgb_to_linear(c):
    return c / 12.92 if c <= 0.04045 else ((c + 0.055) / 1.055) ** 2.4


def get_material(name):
    if name not in MATERIALS:
        raise KeyError("Unknown material slot %r; add it to MATERIALS and document it" % name)
    mat = bpy.data.materials.get(name)
    if mat:
        return mat
    col, rough, metal, extra = MATERIALS[name]
    mat = bpy.data.materials.new(name)
    mat.use_nodes = True
    bsdf = mat.node_tree.nodes.get("Principled BSDF")
    lin = [srgb_to_linear(c) for c in col]
    bsdf.inputs["Base Color"].default_value = (lin[0], lin[1], lin[2], 1.0)
    bsdf.inputs["Roughness"].default_value = rough
    bsdf.inputs["Metallic"].default_value = metal
    if "emit" in extra:
        bsdf.inputs["Emission Color"].default_value = (lin[0], lin[1], lin[2], 1.0)
        bsdf.inputs["Emission Strength"].default_value = extra["emit"]
    mat.diffuse_color = (lin[0], lin[1], lin[2], 1.0)
    return mat


# ----------------------------------------------------------------------------------------------
# Command line and scene
# ----------------------------------------------------------------------------------------------
def repo_root():
    return os.path.abspath(os.path.join(os.path.dirname(__file__), "..", "..", "..", ".."))


def parse_args():
    argv = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else []
    ap = argparse.ArgumentParser()
    ap.add_argument("--out", default=os.path.join(repo_root(), "Spark", "Art", "Export"))
    ap.add_argument("--no-preview", action="store_true", help="skip Cycles preview renders")
    ap.add_argument("--samples", type=int, default=32)
    ap.add_argument("--res", default="960x540")
    ap.add_argument("--only", default="", help="comma separated asset names to build")
    args = ap.parse_args(argv)
    if not os.path.isabs(args.out):
        args.out = os.path.abspath(args.out)
    os.makedirs(os.path.join(args.out, "previews"), exist_ok=True)
    args.only = [s for s in args.only.split(",") if s]
    return args


def wanted(args, name):
    return not args.only or name in args.only


def reset_scene():
    for coll in (bpy.data.objects, bpy.data.meshes, bpy.data.materials, bpy.data.lights,
                 bpy.data.cameras, bpy.data.worlds, bpy.data.images, bpy.data.curves):
        for item in list(coll):
            coll.remove(item)
    random.seed(1)


# ----------------------------------------------------------------------------------------------
# Small math helpers
# ----------------------------------------------------------------------------------------------
def V(*a):
    if len(a) == 1:
        return Vector(a[0])
    return Vector(a)


def lerp(a, b, t):
    return a + (b - a) * t


def clamp(x, a=0.0, b=1.0):
    return max(a, min(b, x))


def smoothstep(e0, e1, x):
    t = clamp((x - e0) / (e1 - e0)) if e1 != e0 else (1.0 if x >= e1 else 0.0)
    return t * t * (3 - 2 * t)


def bezier(p0, p1, p2, p3, t):
    u = 1 - t
    return p0 * (u * u * u) + p1 * (3 * u * u * t) + p2 * (3 * u * t * t) + p3 * (t * t * t)


def bezier_points(p0, p1, p2, p3, n):
    return [bezier(V(p0), V(p1), V(p2), V(p3), i / (n - 1)) for i in range(n)]


def catmull(points, n_per_seg=6):
    """Centripetal-ish Catmull-Rom through points (uniform), returns a dense polyline."""
    pts = [V(p) for p in points]
    if len(pts) < 3:
        return pts
    ext = [pts[0] * 2 - pts[1]] + pts + [pts[-1] * 2 - pts[-2]]
    out = []
    for i in range(1, len(ext) - 2):
        p0, p1, p2, p3 = ext[i - 1], ext[i], ext[i + 1], ext[i + 2]
        for k in range(n_per_seg):
            t = k / n_per_seg
            t2, t3 = t * t, t * t * t
            out.append(0.5 * ((2 * p1) + (-p0 + p2) * t + (2 * p0 - 5 * p1 + 4 * p2 - p3) * t2 +
                              (-p0 + 3 * p1 - 3 * p2 + p3) * t3))
    out.append(pts[-1])
    return out


def polyline_length(pts):
    return sum((pts[i + 1] - pts[i]).length for i in range(len(pts) - 1))


def resample(pts, n):
    """Resample a polyline to n points evenly spaced by arc length."""
    pts = [V(p) for p in pts]
    d = [0.0]
    for i in range(len(pts) - 1):
        d.append(d[-1] + (pts[i + 1] - pts[i]).length)
    total = d[-1]
    out = []
    j = 0
    for k in range(n):
        s = total * k / (n - 1)
        while j < len(d) - 2 and d[j + 1] < s:
            j += 1
        seg = d[j + 1] - d[j]
        t = 0.0 if seg == 0 else (s - d[j]) / seg
        out.append(pts[j].lerp(pts[j + 1], clamp(t)))
    return out


def rot_z(a):
    return Matrix.Rotation(a, 4, "Z")


def rot_x(a):
    return Matrix.Rotation(a, 4, "X")


def rot_y(a):
    return Matrix.Rotation(a, 4, "Y")


def trans(*a):
    return Matrix.Translation(V(*a))


def frame_matrix(x_axis, y_axis, z_axis, origin=(0, 0, 0)):
    m = Matrix.Identity(4)
    for i, a in enumerate((x_axis, y_axis, z_axis)):
        a = V(a)
        m[0][i], m[1][i], m[2][i] = a.x, a.y, a.z
    m.translation = V(origin)
    return m


def any_perp(t):
    a = Vector((0, 0, 1)) if abs(t.z) < 0.9 else Vector((1, 0, 0))
    return a.cross(t).normalized()


def transport_frames(pts, up=None):
    """Tangents and parallel transported normals/binormals along a polyline."""
    n = len(pts)
    tans = []
    for i in range(n):
        if i == 0:
            t = pts[1] - pts[0]
        elif i == n - 1:
            t = pts[-1] - pts[-2]
        else:
            t = (pts[i + 1] - pts[i]).normalized() + (pts[i] - pts[i - 1]).normalized()
        if t.length < 1e-9:
            t = pts[min(i + 1, n - 1)] - pts[max(i - 1, 0)]
        tans.append(t.normalized())
    if up is not None and abs(V(up).normalized().dot(tans[0])) < 0.999:
        nrm = V(up).cross(tans[0]).cross(tans[0]) * -1
        nrm = (V(up) - tans[0] * V(up).dot(tans[0])).normalized()
    else:
        nrm = any_perp(tans[0])
    norms = [nrm]
    for i in range(1, n):
        q = tans[i - 1].rotation_difference(tans[i])
        nn = q @ norms[-1]
        nn = (nn - tans[i] * nn.dot(tans[i])).normalized()
        norms.append(nn)
    binorms = [tans[i].cross(norms[i]) for i in range(n)]
    return tans, norms, binorms


# ----------------------------------------------------------------------------------------------
# Builder: one bmesh, many parts, material slots by name, UVs set per part.
# ----------------------------------------------------------------------------------------------
class Builder:
    def __init__(self, name, with_color=False):
        self.name = name
        self.bm = bmesh.new()
        self.uv = self.bm.loops.layers.uv.new("UVMap")
        self.col = self.bm.loops.layers.color.new("Color") if with_color else None
        self.mats = []
        self.default_color = (0.0, 0.0, 0.0, 1.0)

    # --- materials -----------------------------------------------------------------------------
    def mat(self, name):
        if name not in MATERIALS:
            raise KeyError(name)
        if name not in self.mats:
            self.mats.append(name)
        return self.mats.index(name)

    # --- low level -----------------------------------------------------------------------------
    def verts(self, pts):
        return [self.bm.verts.new(V(p)) for p in pts]

    def face(self, vs, mat, smooth=False):
        f = self.bm.faces.new(vs)
        f.material_index = self.mat(mat)
        f.smooth = smooth
        if self.col is not None:
            for l in f.loops:
                l[self.col] = self.default_color
        return f

    def set_color(self, faces, fn):
        """fn(loop) -> rgba, or a constant tuple."""
        if self.col is None:
            return
        for f in faces:
            for l in f.loops:
                l[self.col] = fn(l) if callable(fn) else fn

    def sharpen(self, faces):
        """Mark the boundary edges of a face set and all their internal edges sharp."""
        for f in faces:
            for e in f.edges:
                e.smooth = False

    def transform(self, faces, m):
        vs = {v for f in faces for v in f.verts}
        for v in vs:
            v.co = m @ v.co

    # --- UV helpers ----------------------------------------------------------------------------
    def uv_world(self, faces, scale=1.0, offset=(0.0, 0.0), rot=0.0):
        """True-scale per-face tangent projection: u horizontal along the face, v up the face.
        Bricks stay level on every wall, roof tiles run along the eaves."""
        cs, sn = math.cos(rot), math.sin(rot)
        for f in faces:
            n = f.normal
            if n.length < 1e-9:
                n = Vector((0, 0, 1))
            if abs(n.z) < 0.999:
                u = Vector((0, 0, 1)).cross(n).normalized()
            else:
                u = Vector((1, 0, 0))
            v = n.cross(u).normalized()
            for l in f.loops:
                p = l.vert.co
                a, b = p.dot(u), p.dot(v)
                l[self.uv].uv = ((a * cs - b * sn) * scale + offset[0], (a * sn + b * cs) * scale + offset[1])

    def uv_box(self, faces, scale=1.0):
        """Classic dominant-axis box projection (object space meters)."""
        for f in faces:
            n = f.normal
            ax = max(range(3), key=lambda i: abs(n[i]))
            for l in f.loops:
                p = l.vert.co
                if ax == 0:
                    uv = (p.y * (1 if n.x > 0 else -1), p.z)
                elif ax == 1:
                    uv = (p.x * (-1 if n.y > 0 else 1), p.z)
                else:
                    uv = (p.x, p.y * (1 if n.z > 0 else -1))
                l[self.uv].uv = (uv[0] * scale, uv[1] * scale)

    def uv_planar(self, faces, origin, u_axis, v_axis, scale=1.0):
        o, ua, va = V(origin), V(u_axis), V(v_axis)
        for f in faces:
            for l in f.loops:
                d = l.vert.co - o
                l[self.uv].uv = (d.dot(ua) * scale, d.dot(va) * scale)

    def uv_cylinder(self, faces, origin, axis, ref, radius, scale=1.0):
        """u = arc length around axis at `radius`, v = distance along axis (meters)."""
        o, ax = V(origin), V(axis).normalized()
        r0 = (V(ref) - ax * V(ref).dot(ax)).normalized()
        r1 = ax.cross(r0)
        for f in faces:
            angs = []
            for l in f.loops:
                d = l.vert.co - o
                angs.append(math.atan2(d.dot(r1), d.dot(r0)))
            if max(angs) - min(angs) > math.pi:
                angs = [a + 2 * math.pi if a < 0 else a for a in angs]
            for l, a in zip(f.loops, angs):
                d = l.vert.co - o
                l[self.uv].uv = (a * radius * scale, d.dot(ax) * scale)

    # --- primitives ----------------------------------------------------------------------------
    def box(self, mn, mx, mat, m=None, uv="world", bevel=0.0):
        """Axis aligned box from mn to mx (then optional matrix). Flat shaded."""
        mn, mx = V(mn), V(mx)
        if bevel > 0:
            return self.rounded_box(mn, mx, bevel, mat, m=m)
        c = [V((x, y, z)) for z in (mn.z, mx.z) for y in (mn.y, mx.y) for x in (mn.x, mx.x)]
        if m is not None:
            c = [m @ p for p in c]
        vs = self.verts(c)
        idx = [(0, 2, 3, 1), (4, 5, 7, 6), (0, 1, 5, 4), (2, 6, 7, 3), (0, 4, 6, 2), (1, 3, 7, 5)]
        faces = [self.face([vs[i] for i in q], mat) for q in idx]
        for f in faces:
            f.normal_update()
        self.sharpen(faces)
        if uv == "world":
            self.uv_world(faces)
        elif uv == "box":
            self.uv_box(faces)
        return faces

    def box_c(self, center, size, mat, m=None, **kw):
        c, s = V(center), V(size) * 0.5
        return self.box(c - s, c + s, mat, m=m, **kw)

    def rounded_box(self, mn, mx, r, mat, m=None, seg=2):
        """Box with chamfered/rounded edges via a lattice of 4x4x4 points (bevel look)."""
        mn, mx = V(mn), V(mx)
        r = min(r, *(0.49 * (mx[i] - mn[i]) for i in range(3)))
        # Lattice with `seg` extra rows near each face; corner points pushed onto rounded corners.
        grid = []
        for ax in range(3):
            a, b = mn[ax], mx[ax]
            g = [a] + [a + r * k / seg for k in range(1, seg + 1)]
            g += [b - r * k / seg for k in range(seg, 0, -1)] + [b]
            grid.append(g)
        N = len(grid[0])
        center_in = [(mn[i] + r, mx[i] - r) for i in range(3)]

        def pos(i, j, k):
            p = V((grid[0][i], grid[1][j], grid[2][k]))
            q = V([clamp(p[a], center_in[a][0], center_in[a][1]) for a in range(3)])
            d = p - q
            if d.length > 1e-9:
                p = q + d.normalized() * r
            return m @ p if m is not None else p

        faces = []
        vmap = {}

        def gv(i, j, k):
            key = (i, j, k)
            if key not in vmap:
                vmap[key] = self.bm.verts.new(pos(i, j, k))
            return vmap[key]

        L = N - 1
        quads = []
        for a in range(L):
            for b in range(L):
                quads.append([(a, b, 0), (a, b + 1, 0), (a + 1, b + 1, 0), (a + 1, b, 0)])
                quads.append([(a, b, L), (a + 1, b, L), (a + 1, b + 1, L), (a, b + 1, L)])
                quads.append([(a, 0, b), (a + 1, 0, b), (a + 1, 0, b + 1), (a, 0, b + 1)])
                quads.append([(a, L, b), (a, L, b + 1), (a + 1, L, b + 1), (a + 1, L, b)])
                quads.append([(0, a, b), (0, a, b + 1), (0, a + 1, b + 1), (0, a + 1, b)])
                quads.append([(L, a, b), (L, a + 1, b), (L, a + 1, b + 1), (L, a, b + 1)])
        for q in quads:
            vs = [gv(*k) for k in q]
            try:
                f = self.face(vs, mat, smooth=True)
                faces.append(f)
            except ValueError:
                pass
        bmesh.ops.recalc_face_normals(self.bm, faces=faces)
        for f in faces:
            f.normal_update()
        self.uv_world(faces)
        return faces

    def prism(self, poly, z0, z1, mat, m=None, cap0=True, cap1=True, smooth=False, uv="world"):
        """Extrude a 2D polygon (CCW seen from +Z) from z0 to z1."""
        lo = [V((p[0], p[1], z0)) for p in poly]
        hi = [V((p[0], p[1], z1)) for p in poly]
        if m is not None:
            lo = [m @ p for p in lo]
            hi = [m @ p for p in hi]
        vl, vh = self.verts(lo), self.verts(hi)
        n = len(poly)
        faces = []
        for i in range(n):
            j = (i + 1) % n
            faces.append(self.face([vl[i], vl[j], vh[j], vh[i]], mat, smooth))
        side = list(faces)
        if cap0:
            faces.append(self.face(list(reversed(vl)), mat))
        if cap1:
            faces.append(self.face(vh, mat))
        for f in faces:
            f.normal_update()
        for f in faces:
            if f not in side:
                for e in f.edges:
                    e.smooth = False
        if not smooth:
            self.sharpen(faces)
        if uv == "world":
            self.uv_world(faces)
        return faces

    def cylinder(self, p0, p1, r, mat, sides=16, caps=True, r1=None, uv="tube", ref=None):
        return self.tube([V(p0), V(p1)], [r, r if r1 is None else r1], mat, sides=sides, caps=caps,
                         up=ref)

    def tube(self, pts, radii, mat, sides=12, caps=True, up=None, profile=None, uv_scale=1.0,
             twist=0.0, smooth=True, scale_xy=None):
        """Sweep a circle (or closed 2D profile, list of (x,y) in the normal/binormal plane, unit
        size, scaled by radius) along a polyline. radii: float or list per point. UV: u around in
        meters, v along in meters."""
        pts = [V(p) for p in pts]
        n = len(pts)
        if not isinstance(radii, (list, tuple)):
            radii = [radii] * n
        tans, norms, bins = transport_frames(pts, up)
        if profile is None:
            profile = [(math.cos(2 * math.pi * k / sides), math.sin(2 * math.pi * k / sides))
                       for k in range(sides)]
        sides = len(profile)
        rings = []
        for i in range(n):
            ang = twist * i / max(1, n - 1)
            ca, sa = math.cos(ang), math.sin(ang)
            nn = norms[i] * ca + bins[i] * sa
            bb = bins[i] * ca - norms[i] * sa
            sx, sy = (scale_xy[i] if scale_xy else (1.0, 1.0))
            ring = [pts[i] + (nn * (x * sx) + bb * (y * sy)) * radii[i] for x, y in profile]
            rings.append(self.verts(ring))
        # arc length along
        along = [0.0]
        for i in range(n - 1):
            along.append(along[-1] + (pts[i + 1] - pts[i]).length)
        # true perimeter (meters) around every ring, so UVs stay world scale with scaled profiles
        pers = []
        for ring in rings:
            per = [0.0]
            for k in range(sides):
                per.append(per[-1] + (ring[(k + 1) % sides].co - ring[k].co).length)
            pers.append(per)
        faces = []
        for i in range(n - 1):
            for k in range(sides):
                k2 = (k + 1) % sides
                f = self.face([rings[i][k], rings[i][k2], rings[i + 1][k2], rings[i + 1][k]], mat, smooth)
                pi, pj = pers[i], pers[i + 1]
                uvs = [(pi[k], along[i]), (pi[k + 1], along[i]), (pj[k + 1], along[i + 1]), (pj[k], along[i + 1])]
                for l, uvv in zip(f.loops, uvs):
                    l[self.uv].uv = (uvv[0] * uv_scale, uvv[1] * uv_scale)
                faces.append(f)
        caps_f = []
        if caps:
            if radii[0] > 1e-6:
                f = self.face(list(reversed(rings[0])), mat)
                caps_f.append(f)
            if radii[-1] > 1e-6:
                f = self.face(rings[-1], mat)
                caps_f.append(f)
            for f in caps_f:
                f.normal_update()
                for e in f.edges:
                    e.smooth = False
            self.uv_world(caps_f)
        for f in faces:
            f.normal_update()
        return faces + caps_f

    def lathe(self, profile, mat, segments=24, origin=(0, 0, 0), m=None, smooth=True, a0=0.0,
              a1=2 * math.pi, uv="arc", close=True):
        """Revolve profile [(r, z), ...] around Z. Ends with r == 0 collapse to poles."""
        full = abs((a1 - a0) - 2 * math.pi) < 1e-6
        nseg = segments
        cols = nseg if full else nseg + 1
        o = V(origin)
        rings = []
        for (r, z) in profile:
            if r < 1e-7:
                p = o + V((0, 0, z))
                v = self.bm.verts.new(m @ p if m is not None else p)
                rings.append([v] * cols)
            else:
                ring = []
                for j in range(cols):
                    a = a0 + (a1 - a0) * j / nseg
                    p = o + V((r * math.cos(a), r * math.sin(a), z))
                    ring.append(self.bm.verts.new(m @ p if m is not None else p))
                rings.append(ring)
        along = [0.0]
        for i in range(len(profile) - 1):
            along.append(along[-1] + math.hypot(profile[i + 1][0] - profile[i][0],
                                                profile[i + 1][1] - profile[i][1]))
        rmax = max(p[0] for p in profile)
        faces = []
        for i in range(len(profile) - 1):
            for j in range(nseg):
                j2 = (j + 1) % cols if full else j + 1
                a, b, c, d = rings[i][j], rings[i][j2], rings[i + 1][j2], rings[i + 1][j]
                vs = [a, b, c, d]
                uniq = []
                for v in vs:
                    if v not in uniq:
                        uniq.append(v)
                if len(uniq) < 3:
                    continue
                f = self.face(uniq, mat, smooth)
                for l in f.loops:
                    idx = vs.index(l.vert)
                    jj = [j, j + 1, j + 1, j][idx]
                    ii = [i, i, i + 1, i + 1][idx]
                    ang = (a1 - a0) * jj / nseg
                    l[self.uv].uv = (ang * rmax, along[ii])
                faces.append(f)
        for f in faces:
            f.normal_update()
        return faces

    def surface(self, fn, nu, nv, mat, closed_u=False, smooth=True, uv_fn=None, flip=False,
                vdist=None, udist=None, closed_v=False):
        """Parametric surface fn(u, v) -> Vector with u in [0,1] (nu segments), v in [0,1].
        Coincident points (collapsed tips/poles) are welded. vdist/udist remap the parameter
        spacing (callables on [0,1])."""
        cols = nu if closed_u else nu + 1
        grid = []
        weld = {}
        rows = nv if closed_v else nv + 1
        for j in range(rows):
            row = []
            for i in range(cols):
                uu = udist(i / nu) if udist else i / nu
                vv = vdist(j / nv) if vdist else j / nv
                p = V(fn(uu, vv))
                key = (round(p.x, 7), round(p.y, 7), round(p.z, 7))
                v = weld.get(key)
                if v is None:
                    v = self.bm.verts.new(p)
                    weld[key] = v
                row.append(v)
            grid.append(row)
        faces = []
        for j in range(nv):
            for i in range(nu):
                i2 = (i + 1) % cols if closed_u else i + 1
                j2 = (j + 1) % rows if closed_v else j + 1
                q = [grid[j][i], grid[j][i2], grid[j2][i2], grid[j2][i]]
                ij = [(i, j), (i + 1, j), (i + 1, j + 1), (i, j + 1)]
                if flip:
                    q.reverse()
                    ij.reverse()
                uniq = []
                for v in q:
                    if v not in uniq:
                        uniq.append(v)
                if len(uniq) < 3:
                    continue
                try:
                    f = self.face(uniq, mat, smooth)
                except ValueError:
                    continue
                for l in f.loops:
                    k = q.index(l.vert)
                    uu, vv = ij[k][0] / nu, ij[k][1] / nv
                    if udist:
                        uu = udist(uu)
                    if vdist:
                        vv = vdist(vv)
                    l[self.uv].uv = uv_fn(uu, vv) if uv_fn else (uu, vv)
                faces.append(f)
        for f in faces:
            f.normal_update()
        return faces, grid

    def cap(self, verts, mat, flip=False, uv="world"):
        """Close a ring of existing verts with one n-gon (flip to reverse orientation)."""
        vs = []
        for v in verts:
            if not vs or vs[-1] is not v:
                vs.append(v)
        if len(vs) > 2 and vs[0] is vs[-1]:
            vs.pop()
        if flip:
            vs.reverse()
        try:
            f = self.face(vs, mat)
        except ValueError:
            return []
        f.normal_update()
        for e in f.edges:
            e.smooth = False
        if uv == "world":
            self.uv_world([f])
        return [f]

    def slab(self, outline, holes, origin, u_axis, v_axis, thickness, mat, mat_back=None,
             mat_rim=None, mat_reveal=None, back=True, rim=True, rim_skip=None, reveal_depth=None,
             reveals=True):
        """Planar wall: polygon outline with polygonal holes, front face normal = u x v.
        Extruded by `thickness` backwards. Hole reveals run reveal_depth (default full)."""
        o, ua, va = V(origin), V(u_axis).normalized(), V(v_axis).normalized()
        nrm = ua.cross(va).normalized()
        polys = [outline] + list(holes)
        pts3 = [[o + ua * p[0] + va * p[1] for p in poly] for poly in polys]
        tris = geometry.tessellate_polygon(pts3)
        flat = [p for poly in pts3 for p in poly]
        fv = self.verts(flat)
        faces = []
        front = []
        tris = [t for t in tris if (flat[t[1]] - flat[t[0]]).cross(flat[t[2]] - flat[t[0]]).length > 1e-9]
        for t in tris:
            a, b, c = flat[t[0]], flat[t[1]], flat[t[2]]
            if (b - a).cross(c - a).dot(nrm) < 0:
                t = (t[0], t[2], t[1])
            if len({t[0], t[1], t[2]}) < 3:
                continue
            try:
                front.append(self.face([fv[t[0]], fv[t[1]], fv[t[2]]], mat))
            except ValueError:
                pass
        faces += front
        bv = None
        if back:
            off = -nrm * thickness
            bv = self.verts([p + off for p in flat])
            for t in tris:
                a, b, c = flat[t[0]], flat[t[1]], flat[t[2]]
                if (b - a).cross(c - a).dot(nrm) < 0:
                    t = (t[0], t[2], t[1])
                try:
                    faces.append(self.face([bv[t[2]], bv[t[1]], bv[t[0]]], mat_back or mat))
                except ValueError:
                    pass
        # rims and reveals
        start = 0
        rim_faces = []
        for pi, poly in enumerate(pts3):
            n = len(poly)
            is_hole = pi > 0
            depth = thickness if (not is_hole or reveal_depth is None) else reveal_depth
            if (not is_hole and not rim) or (is_hole and not reveals):
                start += n
                continue
            # orientation of polygon in plane
            area = 0.0
            for k in range(n):
                a, b = polys[pi][k], polys[pi][(k + 1) % n]
                area += a[0] * b[1] - b[0] * a[1]
            ccw = area > 0
            inner = []
            if is_hole and (not back or depth < thickness - 1e-6):
                inner = self.verts([p - nrm * depth for p in poly])
            for k in range(n):
                k2 = (k + 1) % n
                if not is_hole and rim_skip and k in rim_skip:
                    continue
                a0, a1 = fv[start + k], fv[start + k2]
                if inner:
                    b0, b1 = inner[k], inner[k2]
                else:
                    b0, b1 = bv[start + k], bv[start + k2]
                # outer outline CCW -> outward faces need order (a0, b0, b1, a1)?
                q = [a0, a1, b1, b0]
                if (ccw and not is_hole) or (not ccw and is_hole):
                    q = [a1, a0, b0, b1]
                try:
                    f = self.face(q, (mat_reveal if is_hole else mat_rim) or mat)
                    rim_faces.append(f)
                except ValueError:
                    pass
            start += n
        faces += rim_faces
        for f in faces:
            f.normal_update()
        self.sharpen(faces)
        self.uv_world(faces)
        return faces


# ----------------------------------------------------------------------------------------------
# Finalize and export
# ----------------------------------------------------------------------------------------------
def finalize(b, sharp_angle=50.0, origin="keep", weld=0.0, weighted=True):
    """Bake the builder into an object. origin: "keep" (authored coordinates are final),
    "bottom" (bottom center) or "center" (bbox center). All faces are smooth; edges steeper than
    sharp_angle (or flagged) are sharp; `weighted` bakes face-area-weighted custom normals."""
    bm = b.bm
    if weld > 0:
        bmesh.ops.remove_doubles(bm, verts=bm.verts, dist=weld)
    if MIRROR_Y:
        for v in bm.verts:
            v.co.y = -v.co.y
        bmesh.ops.reverse_faces(bm, faces=bm.faces[:])
    bm.normal_update()
    lim = math.radians(sharp_angle)
    for e in bm.edges:
        if len(e.link_faces) == 2:
            f0, f1 = e.link_faces
            if e.calc_face_angle(0.0) > lim:
                e.smooth = False
        else:
            e.smooth = False
    for f in bm.faces:
        f.smooth = True
    me = bpy.data.meshes.new(b.name)
    bm.to_mesh(me)
    bm.free()
    for name in b.mats:
        me.materials.append(get_material(name))
    obj = bpy.data.objects.new(b.name, me)
    bpy.context.scene.collection.objects.link(obj)
    if origin == "bottom":
        recenter_bottom(obj)
    elif origin == "center":
        mn, mx = bbox(obj)
        obj.data.transform(Matrix.Translation(-(mn + mx) / 2))
    me.validate(verbose=False)
    me.update()
    if weighted:
        weighted_normals(me)
    if b.col is not None and obj.data.color_attributes:
        obj.data.color_attributes.active_color = obj.data.color_attributes[0]
    return obj


def weighted_normals(me):
    """Custom split normals: every smooth fan around a vertex takes the normals of the faces in it,
    weighted by the area of the whole flat region each face belongs to. Large flat areas stay
    perfectly flat however they are triangulated, and chamfers blend between them."""
    bm = bmesh.new()
    bm.from_mesh(me)
    bm.faces.ensure_lookup_table()
    nf = len(bm.faces)
    parent = list(range(nf))

    def find(i):
        while parent[i] != i:
            parent[i] = parent[parent[i]]
            i = parent[i]
        return i

    for e in bm.edges:
        if len(e.link_faces) == 2:
            f0, f1 = e.link_faces
            if f0.normal.dot(f1.normal) > 0.99995:
                a, c = find(f0.index), find(f1.index)
                if a != c:
                    parent[a] = c
    area = [0.0] * nf
    for f in bm.faces:
        area[find(f.index)] += f.calc_area()
    normals = [None] * sum(len(f.loops) for f in bm.faces)
    for v in bm.verts:
        loops = list(v.link_loops)
        if not loops:
            continue
        # group the faces around v into smooth fans
        gid = {l.face.index: i for i, l in enumerate(loops)}
        gp = list(range(len(loops)))

        def gfind(i):
            while gp[i] != i:
                gp[i] = gp[gp[i]]
                i = gp[i]
            return i

        for e in v.link_edges:
            if e.smooth and len(e.link_faces) == 2:
                a, c = gfind(gid[e.link_faces[0].index]), gfind(gid[e.link_faces[1].index])
                if a != c:
                    gp[a] = c
        acc = {}
        for i, l in enumerate(loops):
            g = gfind(i)
            d = acc.setdefault(g, {})
            r = find(l.face.index)
            if r not in d:
                d[r] = l.face.normal * area[r]
        for i, l in enumerate(loops):
            n = Vector((0, 0, 0))
            for vec in acc[gfind(i)].values():
                n += vec
            if n.length < 1e-12:
                n = l.face.normal.copy()
            n.normalize()
            normals[l.index] = n
    bm.free()
    me.normals_split_custom_set([tuple(n) for n in normals])
    me.update()


def bbox(obj):
    xs = [v.co.x for v in obj.data.vertices]
    ys = [v.co.y for v in obj.data.vertices]
    zs = [v.co.z for v in obj.data.vertices]
    return V((min(xs), min(ys), min(zs))), V((max(xs), max(ys), max(zs)))


def recenter_bottom(obj, xy=True):
    mn, mx = bbox(obj)
    off = V(((mn.x + mx.x) / 2 if xy else 0, (mn.y + mx.y) / 2 if xy else 0, mn.z))
    obj.data.transform(Matrix.Translation(-off))
    obj.data.update()


def tri_count(obj):
    return sum(len(p.vertices) - 2 for p in obj.data.polygons)


def export_glb(obj, out_dir, name=None):
    name = name or obj.name
    path = os.path.join(out_dir, name + ".glb")
    for o in bpy.context.scene.objects:
        o.select_set(False)
    obj.select_set(True)
    bpy.context.view_layer.objects.active = obj
    kw = dict(filepath=path, export_format="GLB", use_selection=True, export_apply=True,
              export_yup=True, export_normals=True, export_tangents=False,
              export_materials="EXPORT", export_animations=False, export_extras=False)
    has_col = bool(obj.data.color_attributes)
    try:
        bpy.ops.export_scene.gltf(**kw, export_vertex_color="ACTIVE" if has_col else "NONE",
                                  export_all_vertex_colors=False)
    except TypeError:
        bpy.ops.export_scene.gltf(**kw, export_colors=has_col)
    obj.select_set(False)
    return path


def update_manifest(out_dir, name, entry):
    path = os.path.join(out_dir, "manifest.json")
    data = {}
    if os.path.exists(path):
        with open(path) as fh:
            try:
                data = json.load(fh)
            except ValueError:
                data = {}
    data.update({"game": "SPARK", "units": "meters", "up": "+Z",
                 "gameplay_plane": "XZ at y=0; camera looks along -Y; level geometry spans y -3..+1",
                 "coordinates": "All numbers here are GAME (Unreal) coordinates in meters. The .glb files are "
                                "Y-mirrored on purpose: Unreal's glTF import maps UE.Y = -Blender.Y, so after "
                                "import the meshes match these numbers (front faces toward +Y, the camera).",
                 "uv": "world-scale box projection, 1 UV unit = 1 m",
                 "material_slots": sorted(MATERIALS)})
    data.setdefault("assets", {})[name] = entry
    data["assets"] = dict(sorted(data["assets"].items()))
    with open(path, "w") as fh:
        json.dump(data, fh, indent=2)
        fh.write("\n")


def ship(obj, args, category, origin, notes, **extra):
    """Export and record in the manifest. origin: human-readable origin convention.
    extra: pivots, attach points, bounds etc."""
    export_glb(obj, args.out)
    mn, mx = bbox(obj)
    if MIRROR_Y:
        mn.y, mx.y = -mx.y, -mn.y
    size = mx - mn
    e = {
        "file": obj.name + ".glb",
        "category": category,
        "size_m": [round(size.x, 3), round(size.y, 3), round(size.z, 3)],
        "bounds_min": [round(v, 3) for v in mn],
        "bounds_max": [round(v, 3) for v in mx],
        "origin": origin,
        "triangles": tri_count(obj),
        "material_slots": [m.name for m in obj.data.materials],
        "notes": notes,
    }
    e.update(extra)
    update_manifest(args.out, obj.name, e)
    print("[kit] %s: %d tris, size %s" % (obj.name, tri_count(obj), tuple(e["size_m"])))
    return obj
