"""Organic modelling helpers: lofted superellipse bodies, ellipsoids, and a voxel-remesh union
(Remesh -> Laplacian/plain smooth -> Decimate, evaluated through the depsgraph so only the data
API is used)."""
import math

import bmesh
import bpy
from mathutils import Matrix, Vector, noise

from . import core
from .core import V, clamp, lerp


def superellipse(n, w, h, e=2.0, z_bias=0.0, taper=0.0):
    """Closed cross-section points (y, z) with half-width w, half-height h, exponent e.
    z_bias > 0 flattens the top and deepens the bottom (keel); taper > 0 narrows the top (pear)."""
    pts = []
    for i in range(n):
        t = 2 * math.pi * i / n
        c, s = math.cos(t), math.sin(t)
        y = w * math.copysign(abs(c) ** (2 / e), c)
        z = h * math.copysign(abs(s) ** (2 / e), s)
        if z < 0:
            z *= 1 + z_bias
        else:
            z *= 1 - z_bias * 0.5
            y *= 1 - taper * (z / h) ** 1.5
        pts.append((y, z))
    return pts


def loft(b, spine, sections, mat, n=24, cap0=True, cap1=True, up=V((0, 0, 1))):
    """spine: list of Vector; sections: list (same length) of dicts w, h, e, dz, dy, bias, tilt.
    Cross-sections lie in the plane normal to the spine tangent, with `up` as the reference."""
    tans = []
    m = len(spine)
    for i in range(m):
        a = spine[max(i - 1, 0)]
        c = spine[min(i + 1, m - 1)]
        tans.append((c - a).normalized())
    rings = []
    for i, p in enumerate(spine):
        sec = sections[i]
        t = tans[i]
        side = t.cross(up).normalized()
        if side.length < 1e-6:
            side = V((0, 1, 0))
        upv = side.cross(t).normalized()
        tilt = sec.get("tilt", 0.0)
        if tilt:
            upv, side = (upv * math.cos(tilt) + side * math.sin(tilt),
                         side * math.cos(tilt) - upv * math.sin(tilt))
        pts = superellipse(n, sec["w"], sec["h"], sec.get("e", 2.0), sec.get("bias", 0.0), sec.get("taper", 0.0))
        ring = [p + side * (-y + sec.get("dy", 0.0)) + upv * (z + sec.get("dz", 0.0)) for (y, z) in pts]
        rings.append(b.verts(ring))
    faces = []
    for i in range(m - 1):
        for k in range(n):
            k2 = (k + 1) % n
            faces.append(b.face([rings[i][k], rings[i][k2], rings[i + 1][k2], rings[i + 1][k]], mat, True))
    if cap0:
        c = b.bm.verts.new(sum((v.co for v in rings[0]), V((0, 0, 0))) / n)
        for k in range(n):
            faces.append(b.face([rings[0][(k + 1) % n], rings[0][k], c], mat, True))
    if cap1:
        c = b.bm.verts.new(sum((v.co for v in rings[-1]), V((0, 0, 0))) / n)
        for k in range(n):
            faces.append(b.face([rings[-1][k], rings[-1][(k + 1) % n], c], mat, True))
    bmesh.ops.recalc_face_normals(b.bm, faces=faces)
    return faces


def interp_sections(keys, samples):
    """keys: list of (s, dict) with s in [0,1]; returns list of dicts at `samples` positions (smooth)."""
    out = []
    for s in samples:
        for j in range(len(keys) - 1):
            if keys[j][0] <= s <= keys[j + 1][0]:
                a, c = keys[j], keys[j + 1]
                t = (s - a[0]) / max(1e-9, c[0] - a[0])
                t = t * t * (3 - 2 * t)
                d = {}
                for k in set(a[1]) | set(c[1]):
                    d[k] = lerp(a[1].get(k, c[1].get(k)), c[1].get(k, a[1].get(k)), t)
                out.append(d)
                break
        else:
            out.append(dict(keys[-1][1] if s > keys[-1][0] else keys[0][1]))
    return out


def ellipsoid(b, center, radii, mat, rot=None, seg=16, rings=10):
    rx, ry, rz = radii
    m = Matrix.Translation(V(center)) @ (rot.to_4x4() if rot is not None else Matrix.Identity(4))

    def fn(u, v):
        th = 2 * math.pi * u
        ph = math.pi * v
        return m @ V((rx * math.sin(ph) * math.cos(th), ry * math.sin(ph) * math.sin(th), -rz * math.cos(ph)))

    faces, grid = b.surface(fn, seg, rings, mat, closed_u=True, smooth=True)
    bmesh.ops.recalc_face_normals(b.bm, faces=faces)
    return faces


def capsule_path(b, pts, radii, mat, sides=14):
    """Tube with rounded (hemisphere-ish) ends."""
    pts = [V(p) for p in pts]
    f = b.tube(pts, radii, mat, sides=sides, caps=True)
    for p, r in ((pts[0], radii[0]), (pts[-1], radii[-1])):
        ellipsoid(b, p, (r, r, r), mat, seg=sides, rings=8)
    return f


def remesh_union(obj, voxel, smooth_iter=6, smooth_factor=0.5, target_tris=None, adaptivity=0.0):
    """Voxel-remesh the object (union of overlapping parts), smooth it, optionally decimate.
    Returns a new mesh datablock; the object is updated in place."""
    rm = obj.modifiers.new("Remesh", "REMESH")
    rm.mode = "VOXEL"
    rm.voxel_size = voxel
    rm.adaptivity = adaptivity
    try:
        rm.use_smooth_shade = True
    except Exception:
        pass
    if smooth_iter > 0:
        sm = obj.modifiers.new("Smooth", "SMOOTH")
        sm.factor = smooth_factor
        sm.iterations = smooth_iter
    dg = bpy.context.evaluated_depsgraph_get()
    ev = obj.evaluated_get(dg)
    me = bpy.data.meshes.new_from_object(ev)
    obj.modifiers.clear()
    old = obj.data
    obj.data = me
    bpy.data.meshes.remove(old)
    if target_tris:
        tris = sum(len(p.vertices) - 2 for p in me.polygons)
        if tris > target_tris:
            dc = obj.modifiers.new("Decimate", "DECIMATE")
            dc.decimate_type = "COLLAPSE"
            dc.ratio = target_tris / tris
            dg = bpy.context.evaluated_depsgraph_get()
            me2 = bpy.data.meshes.new_from_object(obj.evaluated_get(dg))
            obj.modifiers.clear()
            obj.data = me2
            bpy.data.meshes.remove(me)
            me = me2
    for p in me.polygons:
        p.use_smooth = True
    return me


def displace(me, fn):
    """Move every vertex: fn(co, normal) -> new co."""
    me.calc_normals_split() if hasattr(me, "calc_normals_split") else None
    for v in me.vertices:
        v.co = fn(v.co.copy(), v.normal.copy())
    me.update()


def assign(me, mat_names, fn):
    """Per-face material by region: fn(center, normal) -> material name (must be in mat_names)."""
    me.materials.clear()
    for n in mat_names:
        me.materials.append(core.get_material(n))
    for p in me.polygons:
        p.material_index = mat_names.index(fn(p.center, p.normal))


def box_uv(me, scale=1.0):
    """World-scale box UVs (1 UV unit = 1 m) per face, dominant normal axis."""
    if not me.uv_layers:
        me.uv_layers.new(name="UVMap")
    uv = me.uv_layers.active.data
    for p in me.polygons:
        n = p.normal
        ax = max(range(3), key=lambda i: abs(n[i]))
        for li in p.loop_indices:
            co = me.vertices[me.loops[li].vertex_index].co
            if ax == 0:
                u, v = co.y * (1 if n.x > 0 else -1), co.z
            elif ax == 1:
                u, v = co.x * (-1 if n.y > 0 else 1), co.z
            else:
                u, v = co.x, co.y * (1 if n.z > 0 else -1)
            uv[li].uv = (u * scale, v * scale)


def vertex_colors(me, fn, name="Color"):
    """Corner color attribute from fn(co, normal) -> rgba (per vertex)."""
    for a in list(me.color_attributes):
        me.color_attributes.remove(a)
    attr = me.color_attributes.new(name, "BYTE_COLOR", "CORNER")
    cache = {}
    for li, loop in enumerate(me.loops):
        vi = loop.vertex_index
        if vi not in cache:
            v = me.vertices[vi]
            cache[vi] = fn(v.co, v.normal)
        attr.data[li].color = cache[vi]
    me.color_attributes.active_color = attr
    try:
        me.color_attributes.render_color_index = 0
    except Exception:
        pass


def decimate(obj, target_tris):
    me = obj.data
    tris = sum(len(p.vertices) - 2 for p in me.polygons)
    if tris <= target_tris:
        return me
    dc = obj.modifiers.new("Decimate", "DECIMATE")
    dc.decimate_type = "COLLAPSE"
    dc.ratio = target_tris / tris
    dg = bpy.context.evaluated_depsgraph_get()
    me2 = bpy.data.meshes.new_from_object(obj.evaluated_get(dg))
    obj.modifiers.clear()
    obj.data = me2
    bpy.data.meshes.remove(me)
    for p in me2.polygons:
        p.use_smooth = True
    return me2


def seg_dist(p, a, b):
    ab = b - a
    t = clamp((p - a).dot(ab) / max(1e-12, ab.length_squared))
    return (p - (a + ab * t)).length, t


def poly_dist(p, pts):
    best = (1e9, 0.0)
    n = len(pts) - 1
    for i in range(n):
        d, t = seg_dist(p, pts[i], pts[i + 1])
        if d < best[0]:
            best = (d, (i + t) / n)
    return best
