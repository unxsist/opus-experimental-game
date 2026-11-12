"""Cycles CPU previews for the SPARK kit. Two looks per asset:
  <name>_lit.jpg  like the game: near-black world, one cyan or amber point light close by on the
                  camera side, a faint cool rim, a dim foggy backdrop so silhouettes read
  <name>_day.jpg  neutral daylight three-quarter view
Only used for verification, never exported."""
import math
import os

import bpy
from mathutils import Vector

from . import core

CYAN = (0.30, 0.86, 1.0)
AMBER = (1.0, 0.60, 0.22)


def _scene(args):
    sc = bpy.context.scene
    sc.render.engine = "CYCLES"
    cy = sc.cycles
    cy.device = "CPU"
    cy.samples = args.samples
    cy.use_adaptive_sampling = True
    cy.use_denoising = True
    try:
        cy.denoiser = "OPENIMAGEDENOISE"
    except Exception:
        pass
    cy.max_bounces = 6
    w, h = (int(x) for x in args.res.split("x"))
    sc.render.resolution_x, sc.render.resolution_y = w, h
    sc.render.resolution_percentage = 100
    sc.render.image_settings.file_format = "JPEG"
    sc.render.image_settings.quality = 90
    try:
        sc.view_settings.view_transform = "AgX"
        sc.view_settings.look = "AgX - Medium High Contrast"
    except Exception:
        pass
    return sc


def _clear_helpers():
    for o in list(bpy.data.objects):
        if o.name.startswith("Pv"):
            bpy.data.objects.remove(o)


def _world(day, sun_dir=None):
    sc = bpy.context.scene
    world = bpy.data.worlds.get("PvWorld") or bpy.data.worlds.new("PvWorld")
    sc.world = world
    world.use_nodes = True
    nt = world.node_tree
    nt.nodes.clear()
    out = nt.nodes.new("ShaderNodeOutputWorld")
    bg = nt.nodes.new("ShaderNodeBackground")
    nt.links.new(bg.outputs[0], out.inputs[0])
    if day:
        sky = nt.nodes.new("ShaderNodeTexSky")
        for t in ("NISHITA", "MULTIPLE_SCATTERING", "HOSEK_WILKIE"):
            try:
                sky.sky_type = t
                break
            except Exception:
                continue
        try:
            sky.sun_disc = False
            sky.sun_elevation = math.radians(40)
            sky.sun_rotation = math.radians(-30)
        except Exception:
            pass
        bg.inputs["Strength"].default_value = 0.25
        nt.links.new(sky.outputs[0], bg.inputs[0])
    else:
        bg.inputs[0].default_value = (0.02, 0.035, 0.05, 1)
        bg.inputs["Strength"].default_value = 0.06


def _bounds(objs):
    bpy.context.view_layer.update()
    pts = [o.matrix_world @ Vector(c) for o in objs for c in o.bound_box]
    mn = Vector((min(p.x for p in pts), min(p.y for p in pts), min(p.z for p in pts)))
    mx = Vector((max(p.x for p in pts), max(p.y for p in pts), max(p.z for p in pts)))
    return mn, mx, pts


def _camera(objs, az, el, lens, margin=0.84, aspect=16 / 9):
    cam = bpy.data.objects.get("PvCam")
    if not cam:
        cam = bpy.data.objects.new("PvCam", bpy.data.cameras.new("PvCam"))
        bpy.context.scene.collection.objects.link(cam)
    bpy.context.scene.camera = cam
    mn, mx, pts = _bounds(objs)
    tgt = (mn + mx) / 2
    # az is a GAME-space azimuth (from +X toward +Y); the scene is Y-mirrored export space
    d = Vector((math.cos(math.radians(el)) * math.cos(math.radians(az)),
                -math.cos(math.radians(el)) * math.sin(math.radians(az)),
                math.sin(math.radians(el))))
    fwd = -d
    right = fwd.cross(Vector((0, 0, 1))).normalized()
    up = right.cross(fwd).normalized()
    tx = 18.0 / lens
    ty = tx / aspect
    dist = 0.0
    for p in pts:
        c = p - tgt
        dist = max(dist, c.dot(d) + abs(c.dot(right)) / (tx * margin), c.dot(d) + abs(c.dot(up)) / (ty * margin))
    cam.data.lens = lens
    cam.data.sensor_width = 36.0
    cam.data.clip_start = max(0.005, dist * 0.002)
    cam.data.clip_end = 5000
    cam.location = tgt + d * dist
    cam.rotation_euler = fwd.to_track_quat("-Z", "Y").to_euler()
    return cam


def _light(name, kind, loc, color, power, size=0.05):
    ld = bpy.data.lights.new(name, kind)
    ld.color = color
    ld.energy = power
    if kind == "POINT":
        ld.shadow_soft_size = size
    elif kind == "SUN":
        ld.angle = math.radians(2)
    o = bpy.data.objects.new(name, ld)
    o.location = loc
    bpy.context.scene.collection.objects.link(o)
    return o


def _plane(name, corners, color, emit=0.0, rough=0.95):
    me = bpy.data.meshes.new(name)
    me.from_pydata(corners, [], [(0, 1, 2, 3)])
    o = bpy.data.objects.new(name, me)
    mat = bpy.data.materials.new(name)
    mat.use_nodes = True
    p = mat.node_tree.nodes["Principled BSDF"]
    p.inputs["Base Color"].default_value = (*color, 1)
    p.inputs["Roughness"].default_value = rough
    if emit:
        p.inputs["Emission Color"].default_value = (*color, 1)
        p.inputs["Emission Strength"].default_value = emit
    me.materials.append(mat)
    bpy.context.scene.collection.objects.link(o)
    return o


def _render(path):
    bpy.context.scene.render.filepath = path
    bpy.ops.render.render(write_still=True)
    print("[preview] wrote", path)


def _wire_vertex_color(objs):
    """Preview only: multiply the grey vertex shade of foliage into its base color."""
    for o in objs:
        if not o.data.color_attributes:
            continue
        for mat in o.data.materials:
            if mat is None or mat.get("_pv_vc"):
                continue
            mat["_pv_vc"] = 1
            nt = mat.node_tree
            bsdf = nt.nodes.get("Principled BSDF")
            base = tuple(bsdf.inputs["Base Color"].default_value)
            vc = nt.nodes.new("ShaderNodeVertexColor")
            vc.layer_name = o.data.color_attributes[0].name
            mix = nt.nodes.new("ShaderNodeMix")
            mix.data_type = "RGBA"
            mix.blend_type = "MULTIPLY"
            mix.inputs[0].default_value = 1.0
            mix.inputs[6].default_value = base
            nt.links.new(vc.outputs["Color"], mix.inputs[7])
            nt.links.new(mix.outputs[2], bsdf.inputs["Base Color"])


def shots(objs, args, name, color="cyan", lit_az=72.0, lit_el=7.0, day_az=52.0, day_el=18.0, lens=50.0,
          light_pos=None, light_power=1.0, ground=True, margin=0.84, lit=True, day=True, key=True,
          backdrop=True, exposure=0.0, day_exposure=0.0):
    """objs: object or list (already placed in the scene). color: "cyan" | "amber".
    light_pos: fractions of the bbox (fx, fy_front_distance_in_diagonals, fz); default up-left in front."""
    if args.no_preview:
        return
    if not isinstance(objs, (list, tuple)):
        objs = [objs]
    sc = _scene(args)
    _wire_vertex_color(objs)
    keep = {o.name for o in objs}
    for o in sc.objects:
        o.hide_render = o.name not in keep
    d = os.path.join(args.out, "previews")
    mn, mx, _ = _bounds(objs)
    size = mx - mn
    diag = max(size.length, 0.05)
    col = CYAN if color == "cyan" else AMBER
    if lit:
        _clear_helpers()
        _world(False)
        sc.view_settings.exposure = exposure
        if key:
            fx, fy, fz = light_pos or (0.22, 0.42, 0.72)
            loc = Vector((mn.x + size.x * fx, mn.y - diag * fy, mn.z + size.z * fz))
            _light("PvKey", "POINT", loc, col, 95.0 * light_power * diag * diag, size=0.03 * diag)
        _light("PvRim", "POINT", Vector((mx.x + diag * 0.9, mx.y + diag * 0.5, mx.z + diag * 0.9)),
               (0.55, 0.75, 1.0), 26.0 * diag * diag, size=0.2 * diag)
        if backdrop:
            y = mx.y + max(1.0, diag * 0.6)
            s = diag * 30
            c = (mn + mx) / 2
            _plane("PvBack", [(c.x - s, y, c.z - s), (c.x - s, y, c.z + s), (c.x + s, y, c.z + s), (c.x + s, y, c.z - s)],
                   (0.05, 0.085, 0.10), emit=0.035)
        _camera(objs, lit_az, lit_el, lens, margin)
        _render(os.path.join(d, name + "_lit.jpg"))
    if day:
        _clear_helpers()
        _world(True)
        sc.view_settings.exposure = day_exposure
        sun = _light("PvSun", "SUN", (0, 0, 10), (1.0, 0.95, 0.88), 3.6)
        az, el = math.radians(day_az + 50), math.radians(40)
        dvec = Vector((math.cos(el) * math.cos(az), -math.cos(el) * math.sin(az), math.sin(el)))
        sun.rotation_euler = (-dvec).to_track_quat("-Z", "Y").to_euler()
        if ground:
            s = diag * 60
            z = mn.z - 0.0005
            _plane("PvGround", [(-s, -s, z), (s, -s, z), (s, s, z), (-s, s, z)], (0.20, 0.20, 0.20))
        _camera(objs, day_az, day_el, lens, margin)
        _render(os.path.join(d, name + "_day.jpg"))
    _clear_helpers()
    for o in sc.objects:
        o.hide_render = False
