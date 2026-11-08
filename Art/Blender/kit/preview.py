"""Cycles CPU preview renders: physical sky + sun, neutral ground, a fitted 3/4 hero camera and a
distant silhouette camera. Only used for verification, never exported."""
import math
import os

import bpy
from mathutils import Vector

from . import core


def _set_look(sc):
    try:
        sc.view_settings.view_transform = "AgX"
        sc.view_settings.look = "AgX - Medium High Contrast"
    except Exception:
        try:
            sc.view_settings.view_transform = "Filmic"
        except Exception:
            pass


def setup_scene(args, sun_az=-35.0, sun_el=38.0, ground=True):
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
    cy.max_bounces = 8
    cy.transmission_bounces = 8
    cy.transparent_max_bounces = 8
    w, h = (int(x) for x in args.res.split("x"))
    sc.render.resolution_x, sc.render.resolution_y = w, h
    sc.render.resolution_percentage = 100
    sc.render.film_transparent = False
    sc.render.image_settings.file_format = "PNG"
    _set_look(sc)
    sc.view_settings.exposure = 0.0

    world = bpy.data.worlds.get("PreviewWorld") or bpy.data.worlds.new("PreviewWorld")
    sc.world = world
    world.use_nodes = True
    nt = world.node_tree
    nt.nodes.clear()
    out = nt.nodes.new("ShaderNodeOutputWorld")
    bg = nt.nodes.new("ShaderNodeBackground")
    sky = nt.nodes.new("ShaderNodeTexSky")
    for t in ("NISHITA", "SINGLE_SCATTERING", "MULTIPLE_SCATTERING", "HOSEK_WILKIE"):
        try:
            sky.sky_type = t
            break
        except Exception:
            continue
    try:
        sky.sun_disc = False
        sky.sun_elevation = math.radians(sun_el)
        sky.sun_rotation = math.radians(sun_az)
        sky.altitude = 50
        sky.air_density = 1.0
        sky.dust_density = 2.0
    except Exception:
        pass
    bg.inputs["Strength"].default_value = 0.22
    nt.links.new(sky.outputs[0], bg.inputs[0])
    nt.links.new(bg.outputs[0], out.inputs[0])

    sun_data = bpy.data.lights.get("PreviewSun") or bpy.data.lights.new("PreviewSun", "SUN")
    sun_data.energy = 4.2
    sun_data.angle = math.radians(1.2)
    sun_data.color = (1.0, 0.95, 0.88)
    sun = bpy.data.objects.get("PreviewSun") or bpy.data.objects.new("PreviewSun", sun_data)
    if sun.name not in sc.collection.objects:
        sc.collection.objects.link(sun)
    # Sun direction: light travels from azimuth sun_az (deg from +X toward +Y), elevation sun_el.
    d = Vector((math.cos(math.radians(sun_el)) * math.cos(math.radians(sun_az)),
                math.cos(math.radians(sun_el)) * math.sin(math.radians(sun_az)),
                math.sin(math.radians(sun_el))))
    sun.rotation_euler = (-d).to_track_quat("-Z", "Y").to_euler()

    if ground and not bpy.data.objects.get("PreviewGround"):
        me = bpy.data.meshes.new("PreviewGround")
        s = 3000.0
        me.from_pydata([(-s, -s, 0), (s, -s, 0), (s, s, 0), (-s, s, 0)], [], [(0, 1, 2, 3)])
        g = bpy.data.objects.new("PreviewGround", me)
        mat = bpy.data.materials.new("PreviewGroundMat")
        mat.use_nodes = True
        p = mat.node_tree.nodes["Principled BSDF"]
        p.inputs["Base Color"].default_value = (0.10, 0.11, 0.09, 1)
        p.inputs["Roughness"].default_value = 0.95
        me.materials.append(mat)
        sc.collection.objects.link(g)
    return sc


def preview_materials(extra_fn=None):
    """Make preview-only material tweaks (vertex color tints etc). Call after export."""
    m = bpy.data.materials.get("Tulip_Petal")
    if m and not m.get("_preview"):
        m["_preview"] = 1
        nt = m.node_tree
        bsdf = nt.nodes["Principled BSDF"]
        attr = nt.nodes.new("ShaderNodeVertexColor")
        attr.layer_name = "Color"
        sep = nt.nodes.new("ShaderNodeSeparateColor")
        nt.links.new(attr.outputs["Color"], sep.inputs[0])
        ramp = nt.nodes.new("ShaderNodeValToRGB")
        ramp.color_ramp.elements[0].position = 0.0
        ramp.color_ramp.elements[0].color = (0.30, 0.32, 0.04, 1)
        ramp.color_ramp.elements[1].position = 0.14
        ramp.color_ramp.elements[1].color = (0.50, 0.012, 0.012, 1)
        e = ramp.color_ramp.elements.new(1.0)
        e.color = (0.66, 0.018, 0.022, 1)
        nt.links.new(sep.outputs[0], ramp.inputs[0])
        nt.links.new(ramp.outputs[0], bsdf.inputs["Base Color"])
        try:
            bsdf.inputs["Subsurface Weight"].default_value = 0.0
            bsdf.inputs["Transmission Weight"].default_value = 0.0
        except Exception:
            pass
    m = bpy.data.materials.get("Hide_Cow_Holstein")
    if m and not m.get("_preview"):
        m["_preview"] = 1
        nt = m.node_tree
        bsdf = nt.nodes["Principled BSDF"]
        attr = nt.nodes.new("ShaderNodeVertexColor")
        attr.layer_name = "Color"
        sep = nt.nodes.new("ShaderNodeSeparateColor")
        nt.links.new(attr.outputs["Color"], sep.inputs[0])
        mix = nt.nodes.new("ShaderNodeMix")
        mix.data_type = "RGBA"
        mix.inputs[6].default_value = (0.72, 0.71, 0.68, 1)
        mix.inputs[7].default_value = (0.012, 0.012, 0.013, 1)
        nt.links.new(sep.outputs[0], mix.inputs[0])
        nt.links.new(mix.outputs[2], bsdf.inputs["Base Color"])
    for name in ("Foliage_Poplar", "Foliage_Willow"):
        m = bpy.data.materials.get(name)
        if m and not m.get("_preview"):
            m["_preview"] = 1
            nt = m.node_tree
            bsdf = nt.nodes["Principled BSDF"]
            base = tuple(bsdf.inputs["Base Color"].default_value)
            attr = nt.nodes.new("ShaderNodeVertexColor")
            attr.layer_name = "Color"
            sep = nt.nodes.new("ShaderNodeSeparateColor")
            nt.links.new(attr.outputs["Color"], sep.inputs[0])
            ramp = nt.nodes.new("ShaderNodeValToRGB")
            ramp.color_ramp.elements[0].color = (base[0] * 0.65, base[1] * 0.7, base[2] * 0.6, 1)
            ramp.color_ramp.elements[1].color = (base[0] * 1.25, base[1] * 1.2, base[2] * 1.0, 1)
            nt.links.new(sep.outputs[0], ramp.inputs[0])
            nt.links.new(ramp.outputs[0], bsdf.inputs["Base Color"])
            try:
                bsdf.inputs["Subsurface Weight"].default_value = 0.0
            except Exception:
                pass
    if extra_fn:
        extra_fn()


def _corners(objs):
    bpy.context.view_layer.update()
    pts = []
    for o in objs:
        mw = o.matrix_world
        for c in o.bound_box:
            pts.append(mw @ Vector(c))
    return pts


def _fit_camera(cam, objs, az, el, lens, margin=0.86, target=None, aspect=16 / 9, dist=None):
    pts = _corners(objs)
    mn = Vector((min(p.x for p in pts), min(p.y for p in pts), min(p.z for p in pts)))
    mx = Vector((max(p.x for p in pts), max(p.y for p in pts), max(p.z for p in pts)))
    tgt = target if target is not None else (mn + mx) / 2
    d = Vector((math.cos(math.radians(el)) * math.cos(math.radians(az)),
                math.cos(math.radians(el)) * math.sin(math.radians(az)),
                math.sin(math.radians(el))))
    fwd = -d
    right = fwd.cross(Vector((0, 0, 1))).normalized()
    up = right.cross(fwd).normalized()
    sensor = 36.0
    tx = (sensor / 2) / lens
    ty = tx / aspect
    if dist is None:
        dist = 0.0
        for p in pts:
            c = p - tgt
            x, y, z = c.dot(right), c.dot(up), c.dot(d)
            dist = max(dist, z + abs(x) / (tx * margin), z + abs(y) / (ty * margin))
    cam.data.lens = lens
    cam.data.sensor_width = sensor
    cam.data.clip_start = max(0.005, dist * 0.002)
    cam.data.clip_end = 20000
    cam.location = tgt + d * dist
    cam.rotation_euler = fwd.to_track_quat("-Z", "Y").to_euler()
    return dist


def get_camera():
    cam = bpy.data.objects.get("PreviewCam")
    if not cam:
        cam = bpy.data.objects.new("PreviewCam", bpy.data.cameras.new("PreviewCam"))
        bpy.context.scene.collection.objects.link(cam)
    bpy.context.scene.camera = cam
    return cam


def render(path):
    sc = bpy.context.scene
    sc.render.filepath = path
    bpy.ops.render.render(write_still=True)
    print("[preview] wrote", path)


def only_visible(objs):
    keep = set(o.name for o in objs) | {"PreviewGround", "PreviewSun", "PreviewCam"}
    for o in bpy.context.scene.objects:
        o.hide_render = o.name not in keep


def standard(objs, args, name, az=35.0, el=14.0, lens=50.0, far_az=None, far_el=3.0,
             far_frac=0.2, sun_az=None, sun_el=38.0, extra_views=(), margin=0.86):
    """hero 3/4 view plus distant silhouette view. extra_views: list of dicts with keys
    suffix, az, el, lens, target(optional), dist(optional), margin."""
    if not isinstance(objs, (list, tuple)):
        objs = [objs]
    setup_scene(args, sun_az=(az - 60.0) if sun_az is None else sun_az, sun_el=sun_el)
    preview_materials()
    only_visible(objs)
    cam = get_camera()
    d = os.path.join(args.out, "previews")
    _fit_camera(cam, objs, az, el, lens, margin=margin)
    render(os.path.join(d, name + "_hero.png"))
    # distant: object fills `far_frac` of the frame height
    fa = az + 25 if far_az is None else far_az
    _fit_camera(cam, objs, fa, far_el, 85.0, margin=far_frac)
    render(os.path.join(d, name + "_far.png"))
    for v in extra_views:
        _fit_camera(cam, objs, v.get("az", az), v.get("el", el), v.get("lens", lens),
                    margin=v.get("margin", 0.86), target=v.get("target"), dist=v.get("dist"))
        if "sun_az" in v:
            setup_scene(args, sun_az=v["sun_az"], sun_el=v.get("sun_el", sun_el))
        render(os.path.join(d, name + "_" + v["suffix"] + ".png"))
