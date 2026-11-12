"""Builds Spark's textures and materials under /Game/Generated/Materials. Rerunnable.

Run headless with the editor's Python commandlet: Tools\\Editor\\build_materials.py
"""
import json
import os
import sys

sys.path.append(os.path.dirname(__file__))
import unreal  # noqa: E402
from content_lib import ART_DIR, EAL, GEN, Graph, import_texture, log, make_instance, struct  # noqa: E402

TEX = f"{GEN}/Textures"
MAT = f"{GEN}/Materials"
MP = unreal.MaterialProperty
F1 = unreal.CustomMaterialOutputType.CMOT_FLOAT1
UNLIT = unreal.MaterialShadingModel.MSM_UNLIT


def import_textures():
    sets = {}
    manifest = json.load(open(os.path.join(ART_DIR, "polyhaven.json")))
    for name in manifest["textures"]:
        folder = os.path.join(ART_DIR, "Downloaded", "polyhaven", "textures", name)
        files = os.listdir(folder)
        pick = lambda key: next(os.path.join(folder, f) for f in files if f"_{key}_" in f)  # noqa: E731
        dest = f"{TEX}/{name}"
        sets[name] = {
            "base": import_texture(pick("diff"), dest, f"T_{name}_D", "color"),
            # Normals stay plain linear RGB so the triplanar shader can read xyz directly.
            "normal": import_texture(pick("nor_dx"), dest, f"T_{name}_N", "data"),
            "arm": import_texture(pick("arm"), dest, f"T_{name}_ARM", "mask"),
        }
    log(f"imported {len(sets)} texture sets")
    return sets


TRI = """
float3 b = pow(abs(N), 6.0); b /= (b.x + b.y + b.z);
float s = Scale * 100.0;
float2 ux = WP.yz / s; float2 uy = WP.xz / s; float2 uz = WP.xy / s;
"""

HULL_COLOR = TRI + """
float3 c = Texture2DSample(Tex, TexSampler, ux).rgb * b.x + Texture2DSample(Tex, TexSampler, uy).rgb * b.y + Texture2DSample(Top, TopSampler, uz).rgb * b.z;
// Grime gathers low and in big uneven patches.
float patch = 0.75 + 0.25 * sin(WP.x * 0.004 + sin(WP.z * 0.006) * 2.0) * sin(WP.z * 0.005 + 1.3);
return c * Tint * patch;
"""

HULL_NORMAL = TRI + """
float3 tx = Texture2DSample(Tex, TexSampler, ux).xyz * 2.0 - 1.0;
float3 ty = Texture2DSample(Tex, TexSampler, uy).xyz * 2.0 - 1.0;
float3 tz = Texture2DSample(Top, TopSampler, uz).xyz * 2.0 - 1.0;
tx.xy *= Strength; ty.xy *= Strength; tz.xy *= Strength;
float3 nx = float3(tx.z * sign(N.x), tx.x, -tx.y);
float3 ny = float3(ty.x, ty.z * sign(N.y), -ty.y);
float3 nz = float3(tz.x, -tz.y, tz.z * sign(N.z));
return normalize(nx * b.x + ny * b.y + nz * b.z);
"""

HULL_ARM = TRI + """
return Texture2DSample(Tex, TexSampler, ux).rgb * b.x + Texture2DSample(Tex, TexSampler, uy).rgb * b.y + Texture2DSample(Top, TopSampler, uz).rgb * b.z;
"""


def build_hull(default):
    """Triplanar scanned metal in world space: no UVs needed, any box of any size just works."""
    g = Graph(MAT, "M_Hull", used_with_instanced_static_meshes=True, used_with_nanite=True, tangent_space_normal=False)
    wp = g.node(unreal.MaterialExpressionWorldPosition)
    n = g.node(unreal.MaterialExpressionVertexNormalWS)
    scale = g.scalar("TileMeters", 2.0)
    tint = g.vector("Tint", (1, 1, 1, 1))
    strength = g.scalar("NormalStrength", 1.0)
    td = g.node(unreal.MaterialExpressionTextureObjectParameter, parameter_name="BaseColor", texture=default["base"])
    tn = g.node(unreal.MaterialExpressionTextureObjectParameter, parameter_name="Normal", texture=default["normal"],
                sampler_type=unreal.MaterialSamplerType.SAMPLERTYPE_LINEAR_COLOR)
    ta = g.node(unreal.MaterialExpressionTextureObjectParameter, parameter_name="ARM", texture=default["arm"],
                sampler_type=unreal.MaterialSamplerType.SAMPLERTYPE_MASKS)

    lin = unreal.MaterialSamplerType.SAMPLERTYPE_LINEAR_COLOR
    msk = unreal.MaterialSamplerType.SAMPLERTYPE_MASKS
    pd = g.node(unreal.MaterialExpressionTextureObjectParameter, parameter_name="TopBaseColor", texture=default["base"])
    pn = g.node(unreal.MaterialExpressionTextureObjectParameter, parameter_name="TopNormal", texture=default["normal"], sampler_type=lin)
    pa = g.node(unreal.MaterialExpressionTextureObjectParameter, parameter_name="TopARM", texture=default["arm"], sampler_type=msk)
    col = g.custom(HULL_COLOR, ["WP", "N", "Tex", "Top", "Scale", "Tint"], description="HullColor")
    for a, b in ((wp, "WP"), (n, "N"), (td, "Tex"), (pd, "Top"), (scale, "Scale"), (tint, "Tint")):
        g.link(a, "", col, b)
    g.out(col, "", MP.MP_BASE_COLOR)

    nor = g.custom(HULL_NORMAL, ["WP", "N", "Tex", "Top", "Scale", "Strength"], description="HullNormal")
    for a, b in ((wp, "WP"), (n, "N"), (tn, "Tex"), (pn, "Top"), (scale, "Scale"), (strength, "Strength")):
        g.link(a, "", nor, b)
    g.out(nor, "", MP.MP_NORMAL)

    arm = g.custom(HULL_ARM, ["WP", "N", "Tex", "Top", "Scale"], description="HullARM")
    for a, b in ((wp, "WP"), (n, "N"), (ta, "Tex"), (pa, "Top"), (scale, "Scale")):
        g.link(a, "", arm, b)
    rs = g.scalar("RoughnessScale", 1.0)
    metal = g.scalar("Metallic", 0.7)
    rough = g.custom("return saturate(ARM.g * RS);", ["ARM", "RS"], F1, "Rough")
    g.link(arm, "", rough, "ARM"); g.link(rs, "", rough, "RS")
    g.out(rough, "", MP.MP_ROUGHNESS)
    ao = g.custom("return ARM.r;", ["ARM"], F1, "AO")
    g.link(arm, "", ao, "ARM")
    g.out(ao, "", MP.MP_AMBIENT_OCCLUSION)
    g.out(metal, "", MP.MP_METALLIC)
    return g.finish()


def build_hull_uv(default):
    """Scanned metal on the mesh's own UVs (kit pieces carry 1 m = 1 UV): stays put on moving parts."""
    g = Graph(MAT, "M_HullUV", used_with_instanced_static_meshes=True, used_with_nanite=True)
    uv = g.node(unreal.MaterialExpressionTextureCoordinate)
    scale = g.scalar("TileMeters", 2.0)
    uvs = g.custom("return UV / S;", ["UV", "S"], unreal.CustomMaterialOutputType.CMOT_FLOAT2, "UVScale")
    g.link(uv, "", uvs, "UV"); g.link(scale, "", uvs, "S")
    S = unreal.MaterialSamplerType
    base = g.tex_param("BaseColor", default["base"], S.SAMPLERTYPE_COLOR, uvs)
    nor = g.tex_param("Normal", default["normal"], S.SAMPLERTYPE_LINEAR_COLOR, uvs)
    arm = g.tex_param("ARM", default["arm"], S.SAMPLERTYPE_MASKS, uvs)
    tint = g.vector("Tint", (1, 1, 1, 1))
    col = g.node(unreal.MaterialExpressionMultiply)
    g.link(base, "RGB", col, "A"); g.link(tint, "", col, "B")
    g.out(col, "", MP.MP_BASE_COLOR)
    strength = g.scalar("NormalStrength", 1.0)
    n = g.custom("float3 t = N * 2.0 - 1.0; t.xy *= S; return normalize(t);", ["N", "S"], description="Unpack")
    g.link(nor, "RGB", n, "N"); g.link(strength, "", n, "S")
    g.out(n, "", MP.MP_NORMAL)
    rs = g.scalar("RoughnessScale", 1.0)
    rough = g.custom("return saturate(ARM.g * RS);", ["ARM", "RS"], F1, "Rough")
    g.link(arm, "RGB", rough, "ARM"); g.link(rs, "", rough, "RS")
    g.out(rough, "", MP.MP_ROUGHNESS)
    g.out(arm, "R", MP.MP_AMBIENT_OCCLUSION)
    g.out(g.scalar("Metallic", 0.3), "", MP.MP_METALLIC)
    return g.finish()


def build_leaf():
    """Overgrowth: two-sided leaves shaded by the kit's vertex color, swaying a little in the stale air."""
    g = Graph(MAT, "M_Leaf", two_sided=True, shading_model=unreal.MaterialShadingModel.MSM_TWO_SIDED_FOLIAGE,
              used_with_instanced_static_meshes=True, used_with_nanite=True)
    col = g.vector("Color", (0.08, 0.2, 0.06, 1))
    vc = g.node(unreal.MaterialExpressionVertexColor)
    shaded = g.custom("return Color * lerp(0.35, 1.25, VC.r);", ["Color", "VC"], description="LeafShade")
    g.link(col, "", shaded, "Color"); g.link(vc, "", shaded, "VC")
    g.out(shaded, "", MP.MP_BASE_COLOR)
    sub = g.custom("return C * 0.35;", ["C"], description="Subsurface")
    g.link(shaded, "", sub, "C")
    g.out(sub, "", MP.MP_SUBSURFACE_COLOR)
    g.out(g.scalar("Roughness", 0.5), "", MP.MP_ROUGHNESS)
    wp = g.node(unreal.MaterialExpressionWorldPosition)
    lp = g.node(unreal.MaterialExpressionLocalPosition)
    t = g.node(unreal.MaterialExpressionTime)
    sway = g.scalar("Sway", 0.02)
    wpo = g.custom(
        "float h = abs(LP.z);\n"
        "float a = sin(Time * 1.1 + WP.x * 0.013 + WP.z * 0.007) + 0.5 * sin(Time * 2.3 + WP.x * 0.031);\n"
        "return float3(a * h * Sway, 0.0, 0.0);", ["WP", "LP", "Time", "Sway"], description="Sway")
    g.link(wp, "", wpo, "WP"); g.link(lp, "", wpo, "LP"); g.link(t, "", wpo, "Time"); g.link(sway, "", wpo, "Sway")
    g.out(wpo, "", MP.MP_WORLD_POSITION_OFFSET)
    return g.finish()


def build_mpc():
    """The robot, visible to every material: where it is and what color its light has."""
    path = f"{MAT}/MPC_Spark"
    if EAL.does_asset_exist(path):
        return unreal.load_asset(path)
    mpc = unreal.AssetToolsHelpers.get_asset_tools().create_asset("MPC_Spark", MAT, unreal.MaterialParameterCollection,
                                                                  unreal.MaterialParameterCollectionFactoryNew())
    mpc.set_editor_property("vector_parameters", [
        struct(unreal.CollectionVectorParameter, parameter_name="PlayerPos", default_value=unreal.LinearColor(0, 0, -100000, 0)),
        struct(unreal.CollectionVectorParameter, parameter_name="PlayerColor", default_value=unreal.LinearColor(0.1, 0.75, 1.0, 1)),
    ])
    EAL.save_loaded_asset(mpc)
    return mpc


def build_line_glow(mpc):
    """Light strips on the machinery: asleep until the robot comes near, then lit in its color."""
    g = Graph(MAT, "M_LineGlow", shading_model=UNLIT, used_with_instanced_static_meshes=True, used_with_nanite=True)
    wp = g.node(unreal.MaterialExpressionWorldPosition)
    t = g.node(unreal.MaterialExpressionTime)
    pos = g.mpc(mpc, "PlayerPos")
    col = g.mpc(mpc, "PlayerColor")
    reach = g.scalar("Reach", 1100.0)
    bright = g.scalar("Intensity", 22.0)
    em = g.custom(
        "float d = length(WP.xz - Pos.xz);\n"
        "float near = saturate(1.0 - d / Reach); near = near * near;\n"
        "// Each strip stutters on with its own rhythm.\n"
        "float seed = frac(sin(dot(floor(WP.xz / 100.0), float2(12.9898, 78.233))) * 43758.5453);\n"
        "float flick = near < 0.5 ? step(0.25, frac(Time * (6.0 + seed * 9.0) + seed)) : 1.0;\n"
        "float3 idle = float3(0.25, 0.5, 0.7) * 0.25;\n"
        "return idle + Color * Intensity * near * lerp(0.35, 1.0, flick);", ["WP", "Time", "Pos", "Color", "Reach", "Intensity"], description="LineGlow")
    for a, b in ((wp, "WP"), (t, "Time"), (pos, "Pos"), (col, "Color"), (reach, "Reach"), (bright, "Intensity")):
        g.link(a, "", em, b)
    g.out(em, "", MP.MP_EMISSIVE_COLOR)
    return g.finish()


def build_flat():
    g = Graph(MAT, "M_Flat", used_with_instanced_static_meshes=True, used_with_nanite=True)
    g.out(g.vector("Color", (0.5, 0.5, 0.5, 1)), "", MP.MP_BASE_COLOR)
    g.out(g.scalar("Roughness", 0.5), "", MP.MP_ROUGHNESS)
    g.out(g.scalar("Metallic", 0.0), "", MP.MP_METALLIC)
    return g.finish()


def build_glow():
    """Pure light: Color x Intensity. Bloom does the rest."""
    g = Graph(MAT, "M_Glow", shading_model=UNLIT, used_with_instanced_static_meshes=True, used_with_nanite=True)
    col = g.vector("Color", (1, 1, 1, 1))
    inten = g.scalar("Intensity", 10.0)
    mul = g.node(unreal.MaterialExpressionMultiply)
    g.link(col, "", mul, "A"); g.link(inten, "", mul, "B")
    g.out(mul, "", MP.MP_EMISSIVE_COLOR)
    return g.finish()


def build_glow_inst():
    """Particles: each instance carries its own color and brightness."""
    g = Graph(MAT, "M_GlowInst", shading_model=UNLIT, used_with_instanced_static_meshes=True)
    c = [g.node(unreal.MaterialExpressionPerInstanceCustomData, data_index=i, const_default_value=1.0) for i in range(3)]
    rgb = g.custom("return float3(R, G, B);", ["R", "G", "B"], description="InstanceColor")
    for node, pin in zip(c, "RGB"):
        g.link(node, "", rgb, pin)
    g.out(rgb, "", MP.MP_EMISSIVE_COLOR)
    return g.finish()


HOLO = """
float2 cell = abs(frac(WP.xz / 50.0) - 0.5);
float edge = smoothstep(0.40, 0.5, max(cell.x, cell.y));
float scan = 0.5 + 0.5 * sin(WP.z * 0.25 - Time * 5.0);
float e = lerp(0.12, 1.0, edge);
"""


def build_holo():
    """Light blocks: a bright hard-light slab when solid, a faint ghost when not."""
    g = Graph(MAT, "M_Holo", blend_mode=unreal.BlendMode.BLEND_TRANSLUCENT, shading_model=UNLIT, two_sided=True)
    wp = g.node(unreal.MaterialExpressionWorldPosition)
    t = g.node(unreal.MaterialExpressionTime)
    col = g.vector("Color", (0.1, 0.75, 1.0, 1))
    solid = g.scalar("Solid", 1.0)
    g.scalar("Intensity", 1.0)
    em = g.custom(HOLO + "return Color * (e * lerp(0.5, 9.0, Solid) + scan * 1.5 * Solid);", ["WP", "Time", "Color", "Solid"], description="HoloGlow")
    op = g.custom(HOLO + "return lerp(0.07, 0.8, Solid) * lerp(0.45, 1.0, edge);", ["WP", "Time", "Solid"], F1, "HoloOpacity")
    for a, b in ((wp, "WP"), (t, "Time"), (col, "Color"), (solid, "Solid")):
        g.link(a, "", em, b)
    for a, b in ((wp, "WP"), (t, "Time"), (solid, "Solid")):
        g.link(a, "", op, b)
    g.out(em, "", MP.MP_EMISSIVE_COLOR)
    g.out(op, "", MP.MP_OPACITY)
    return g.finish()


def build_shade():
    """A soft round patch of dark, hung behind the robot in bright places so a pale robot never
    dissolves into a pale wall. Drawn on the engine's Plane (UV 0..1)."""
    g = Graph(MAT, "M_Shade", blend_mode=unreal.BlendMode.BLEND_TRANSLUCENT, shading_model=UNLIT, two_sided=True)
    uv = g.node(unreal.MaterialExpressionTextureCoordinate)
    strength = g.scalar("Strength", 0.4)
    black = g.vector("Color", (0.0, 0.0, 0.0, 1))
    op = g.custom("float d = saturate(1.0 - length(UV - 0.5) * 2.0); return Strength * d * d * (3.0 - 2.0 * d);", ["UV", "Strength"], F1, "ShadeOpacity")
    g.link(uv, "", op, "UV")
    g.link(strength, "", op, "Strength")
    g.out(black, "", MP.MP_EMISSIVE_COLOR)
    g.out(op, "", MP.MP_OPACITY)
    return g.finish()


def build_beam():
    """Light barriers: a curtain of streaming light."""
    g = Graph(MAT, "M_Beam", blend_mode=unreal.BlendMode.BLEND_ADDITIVE, shading_model=UNLIT, two_sided=True)
    wp = g.node(unreal.MaterialExpressionWorldPosition)
    t = g.node(unreal.MaterialExpressionTime)
    col = g.vector("Color", (1.0, 0.5, 0.1, 1))
    inten = g.scalar("Intensity", 30.0)
    em = g.custom(
        "float streak = 0.6 + 0.4 * sin(WP.y * 0.09 + sin(WP.z * 0.01 + Time * 2.0) * 3.0);\n"
        "float flow = 0.75 + 0.25 * sin(WP.z * 0.05 - Time * 12.0);\n"
        "return Color * Intensity * streak * flow * 0.2;", ["WP", "Time", "Color", "Intensity"], description="Beam")
    for a, b in ((wp, "WP"), (t, "Time"), (col, "Color"), (inten, "Intensity")):
        g.link(a, "", em, b)
    g.out(em, "", MP.MP_EMISSIVE_COLOR)
    return g.finish()


def main():
    tex = import_textures()
    hull = build_hull(tex["metal_plate"])
    flat = build_flat()
    build_glow()
    build_glow_inst()
    build_holo()
    build_shade()
    build_beam()

    def hull_mi(name, tex_name, meters, tint, rough=1.0, metal=0.7, normal=1.0, top="metal_plate"):
        t = tex[tex_name]
        p = tex[top]
        make_instance(hull, MAT, name, scalars={"TileMeters": meters, "RoughnessScale": rough, "Metallic": metal, "NormalStrength": normal},
                      vectors={"Tint": tint}, textures={"BaseColor": t["base"], "Normal": t["normal"], "ARM": t["arm"],
                                                        "TopBaseColor": p["base"], "TopNormal": p["normal"], "TopARM": p["arm"]})

    # Sides are painted or rusted steel; only the faces you walk on are tread plate.
    hull_mi("MI_Hull_Dark", "metal_plate_02", 2.0, (0.6, 0.68, 0.8, 1), 0.7, 0.3, 1.2)
    hull_mi("MI_Hull_Rust", "rusty_metal_04", 2.5, (1.0, 0.85, 0.75, 1), 0.85, 0.2, 1.3)
    hull_mi("MI_Hull_Green", "green_metal_rust", 2.5, (0.8, 1.0, 0.9, 1), 0.8, 0.2, 1.3)
    hull_mi("MI_Metal_Bare", "metal_plate_02", 1.5, (0.9, 0.9, 0.95, 1), 0.6, 0.6, 1.0, top="metal_plate_02")
    hull_mi("MI_Wall", "concrete_wall_006", 5.0, (0.3, 0.36, 0.45, 1), 1.0, 0.0, 1.5, top="concrete_wall_006")
    hull_mi("MI_Pipe", "rusty_metal_04", 2.0, (0.5, 0.42, 0.4, 1), 1.2, 0.1, 1.0, top="rusty_metal_04")
    hull_mi("MI_Concrete", "concrete_wall_006", 3.0, (0.6, 0.6, 0.6, 1), 1.0, 0.0, 1.0, top="concrete_wall_006")
    make_instance(flat, MAT, "MI_Robot_Shell", scalars={"Roughness": 0.3, "Metallic": 0.5}, vectors={"Color": (0.8, 0.82, 0.86, 1)})
    make_instance(flat, MAT, "MI_Metal_Brass", scalars={"Roughness": 0.32, "Metallic": 1.0}, vectors={"Color": (0.72, 0.45, 0.16, 1)})
    make_instance(flat, MAT, "MI_Rubber_Black", scalars={"Roughness": 0.85, "Metallic": 0.0}, vectors={"Color": (0.02, 0.02, 0.02, 1)})

    # Materials for the Blender kit, by slot name.
    hull_uv = build_hull_uv(tex["metal_plate"])
    leaf = build_leaf()
    glow = unreal.load_asset(f"{MAT}/M_Glow")

    def kit_hull(slot, tex_name, meters, tint, rough=1.0, metal=0.3, normal=1.0):
        t = tex[tex_name]
        make_instance(hull_uv, MAT, f"MI_Kit_{slot}", scalars={"TileMeters": meters, "RoughnessScale": rough, "Metallic": metal, "NormalStrength": normal},
                      vectors={"Tint": tint}, textures={"BaseColor": t["base"], "Normal": t["normal"], "ARM": t["arm"]})

    def kit_flat(slot, color, rough, metal):
        make_instance(flat, MAT, f"MI_Kit_{slot}", scalars={"Roughness": rough, "Metallic": metal}, vectors={"Color": color})

    def kit_glow(slot, color, intensity):
        make_instance(glow, MAT, f"MI_Kit_{slot}", scalars={"Intensity": intensity}, vectors={"Color": color})

    kit_hull("Hull_Dark", "metal_plate_02", 1.5, (0.5, 0.56, 0.64, 1), 0.75, 0.4, 1.0)
    kit_hull("Hull_Rust", "rusty_metal_04", 2.0, (1.0, 0.85, 0.75, 1), 0.85, 0.2, 1.2)
    kit_hull("Hull_Green", "green_metal_rust", 2.0, (0.8, 1.0, 0.9, 1), 0.8, 0.2, 1.2)
    kit_hull("Metal_Bare", "metal_plate_02", 1.0, (1.0, 1.0, 1.05, 1), 0.55, 0.8, 0.8)
    kit_hull("Concrete", "concrete_wall_006", 3.0, (0.7, 0.7, 0.7, 1), 1.0, 0.0, 1.0)
    kit_flat("Metal_Brass", (0.78, 0.5, 0.18, 1), 0.3, 1.0)
    kit_flat("Rubber_Black", (0.02, 0.02, 0.022, 1), 0.8, 0.0)
    kit_flat("Robot_Shell", (0.78, 0.76, 0.7, 1), 0.32, 0.15)
    kit_flat("Glass_Dark", (0.01, 0.012, 0.015, 1), 0.05, 0.0)
    kit_glow("Emissive_Core", (0.1, 0.75, 1.0, 1), 8.0)
    kit_glow("Emissive_Lamp", (1.0, 0.75, 0.45, 1), 0.2)
    make_instance(build_line_glow(build_mpc()), MAT, "MI_Kit_Emissive_Line")
    kit_glow("Crystal", (0.75, 0.5, 1.0, 1), 14.0)
    kit_glow("Emissive_Enemy", (1.0, 0.12, 0.06, 1), 14.0)
    kit_flat("Enemy_Shell", (0.045, 0.04, 0.05, 1), 0.38, 0.85)
    kit_flat("Hazard_Paint", (0.75, 0.42, 0.03, 1), 0.5, 0.2)
    # The brighter places: the glasshouse, the data core, the cleanroom. And the robot's augments.
    kit_flat("Paint_White", (0.8, 0.82, 0.84, 1), 0.38, 0.0)
    kit_flat("Steel_Brushed", (0.6, 0.62, 0.65, 1), 0.3, 1.0)
    kit_flat("Glass_Frost", (0.5, 0.72, 0.68, 1), 0.08, 0.0)
    kit_flat("Glass_Black", (0.012, 0.014, 0.02, 1), 0.04, 0.0)
    kit_flat("Soil", (0.05, 0.035, 0.025, 1), 0.95, 0.0)
    kit_flat("Plastic_Orange", (0.85, 0.3, 0.04, 1), 0.4, 0.0)
    kit_flat("Carbon", (0.02, 0.02, 0.024, 1), 0.45, 0.3)
    kit_flat("Enamel_Red", (0.62, 0.04, 0.03, 1), 0.28, 0.2)
    kit_flat("Chrome", (0.9, 0.9, 0.92, 1), 0.07, 1.0)
    kit_glow("Neon_Magenta", (1.0, 0.1, 0.7, 1), 9.0)
    kit_glow("Neon_Cyan", (0.1, 0.85, 1.0, 1), 9.0)
    kit_glow("Neon_Violet", (0.55, 0.3, 1.0, 1), 9.0)
    kit_glow("Light_Panel", (1.0, 0.98, 0.94, 1), 5.0)
    make_instance(leaf, MAT, "MI_Kit_Leaf_Lush", vectors={"Color": (0.07, 0.24, 0.05, 1)}, scalars={"Roughness": 0.45, "Sway": 0.03})
    make_instance(leaf, MAT, "MI_Kit_Flower_Warm", vectors={"Color": (0.85, 0.22, 0.1, 1)}, scalars={"Roughness": 0.5, "Sway": 0.03})
    make_instance(leaf, MAT, "MI_Kit_Flower_Cool", vectors={"Color": (0.45, 0.3, 0.9, 1)}, scalars={"Roughness": 0.5, "Sway": 0.03})
    make_instance(leaf, MAT, "MI_Kit_Moss", vectors={"Color": (0.035, 0.075, 0.025, 1)}, scalars={"Roughness": 0.9, "Sway": 0.0})
    make_instance(leaf, MAT, "MI_Kit_Leaf_Fern", vectors={"Color": (0.035, 0.1, 0.035, 1)}, scalars={"Roughness": 0.5, "Sway": 0.03})
    make_instance(leaf, MAT, "MI_Kit_Vine", vectors={"Color": (0.03, 0.085, 0.03, 1)}, scalars={"Roughness": 0.6, "Sway": 0.035})
    log("BUILD_MATERIALS_OK")


main()
