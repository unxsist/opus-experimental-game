"""Builds all textures, master materials and material instances under /Game/Generated.

Run headless with the editor's Python commandlet: Tools\\Editor\\build_materials.py
Rerunnable: it replaces what it made before.
"""
import json
import os
import sys

sys.path.append(os.path.dirname(__file__))
import unreal  # noqa: E402
from content_lib import ART_DIR, EAL, GEN, MEL, Graph, import_texture, log, make_instance  # noqa: E402

TEX = f"{GEN}/Textures"
MAT = f"{GEN}/Materials"
MI = f"{GEN}/Materials/Instances"
PH_TEX = os.path.join(ART_DIR, "Downloaded", "polyhaven", "textures")

MP = unreal.MaterialProperty
SAMPLER = unreal.MaterialSamplerType
WHITE = unreal.load_asset("/Engine/EngineResources/WhiteSquareTexture.WhiteSquareTexture")
FLAT_NORMAL = unreal.load_asset("/Engine/EngineMaterials/FlatNormal.FlatNormal")


# ---------------------------------------------------------------------------------------------
# Textures

def import_polyhaven_textures():
    sets = {}
    manifest = json.load(open(os.path.join(ART_DIR, "polyhaven.json")))
    for name in manifest["textures"]:
        folder = os.path.join(PH_TEX, name)
        if not os.path.isdir(folder):
            log(f"missing texture folder {folder}")
            continue
        files = os.listdir(folder)
        pick = lambda key: next((os.path.join(folder, f) for f in files if f"_{key}_" in f), None)  # noqa: E731
        dest = f"{TEX}/{name}"
        sets[name] = {
            "base": import_texture(pick("diff"), dest, f"T_{name}_D", "color"),
            "normal": import_texture(pick("nor_dx"), dest, f"T_{name}_N", "normal"),
            "arm": import_texture(pick("arm"), dest, f"T_{name}_ARM", "mask"),
        }
    log(f"imported {len(sets)} texture sets")
    return sets


def import_generated_textures():
    gen = os.path.join(ART_DIR, "Generated")
    return {
        "noise": import_texture(os.path.join(gen, "T_Noise_Storm.png"), f"{TEX}/Generated", "T_Noise_Storm", "data"),
        "water_n": import_texture(os.path.join(gen, "T_Water_Normal.png"), f"{TEX}/Generated", "T_Water_Normal", "normal"),
    }


# ---------------------------------------------------------------------------------------------
# Material parameter collection: the storm, visible to every material

def build_mpc():
    path = f"{MAT}/MPC_Storm"
    if EAL.does_asset_exist(path):
        mpc = unreal.load_asset(path)
    else:
        mpc = unreal.AssetToolsHelpers.get_asset_tools().create_asset("MPC_Storm", MAT, unreal.MaterialParameterCollection,
                                                                      unreal.MaterialParameterCollectionFactoryNew())
    existing = {str(p.get_editor_property("parameter_name")) for p in mpc.get_editor_property("vector_parameters")}

    def vec(name, c):
        p = unreal.CollectionVectorParameter()
        p.set_editor_property("parameter_name", name)
        p.set_editor_property("default_value", unreal.LinearColor(*c))
        return p

    # StormPos: xyz = storm ground position (cm), w = core radius (cm)
    # StormParams: x = strength 0..1, y = influence radius (cm), z = funnel height (cm), w = tier
    # StormVel: xyz = storm velocity (cm/s)
    wanted = [vec("StormPos", (0, 0, -100000, 150)), vec("StormParams", (0, 600, 900, 0)), vec("StormVel", (0, 0, 0, 0))]
    if existing != {"StormPos", "StormParams", "StormVel"}:
        mpc.set_editor_property("vector_parameters", wanted)
    EAL.save_loaded_asset(mpc)
    log("MPC_Storm")
    return mpc


# ---------------------------------------------------------------------------------------------
# Master materials

def build_surface(mask_default):
    """Scanned PBR surface. UVScale 1 for unique UVs; 1/meters for world-scale kit UVs."""
    g = Graph(MAT, "M_Surface", used_with_instanced_static_meshes=True, used_with_nanite=True)
    uv = g.node(unreal.MaterialExpressionTextureCoordinate)
    scale = g.scalar("UVScale", 1.0)
    uvs = g.node(unreal.MaterialExpressionMultiply)
    g.link(uv, "", uvs, "A"); g.link(scale, "", uvs, "B")

    base = g.tex_param("BaseColor", WHITE, SAMPLER.SAMPLERTYPE_COLOR, uvs)
    normal = g.tex_param("Normal", FLAT_NORMAL, SAMPLER.SAMPLERTYPE_NORMAL, uvs)
    arm = g.tex_param("ARM", mask_default, SAMPLER.SAMPLERTYPE_MASKS, uvs)

    tint = g.vector("Tint", (1, 1, 1, 1))
    col = g.node(unreal.MaterialExpressionMultiply)
    g.link(base, "RGB", col, "A"); g.link(tint, "", col, "B")
    g.out(col, "", MP.MP_BASE_COLOR)

    strength = g.scalar("NormalStrength", 1.0)
    n = g.custom("return normalize(lerp(float3(0,0,1), N, S));", ["N", "S"], description="NormalStrength")
    g.link(normal, "RGB", n, "N"); g.link(strength, "", n, "S")
    g.out(n, "", MP.MP_NORMAL)

    use_arm = g.scalar("UseARM", 0.0)
    rough = g.scalar("Roughness", 0.6)
    rough_scale = g.scalar("RoughnessScale", 1.0)
    metal = g.scalar("Metallic", 0.0)
    pbr = g.custom(
        "float ao = lerp(1.0, ARM.r, UseARM);\n"
        "float r = saturate(lerp(Rough, ARM.g, UseARM) * RS);\n"
        "float m = lerp(Metal, ARM.b, UseARM);\n"
        "return float3(ao, r, m);",
        ["ARM", "UseARM", "Rough", "RS", "Metal"], description="ARM")
    g.link(arm, "RGB", pbr, "ARM"); g.link(use_arm, "", pbr, "UseARM"); g.link(rough, "", pbr, "Rough")
    g.link(rough_scale, "", pbr, "RS"); g.link(metal, "", pbr, "Metal")
    for i, prop in ((0, MP.MP_AMBIENT_OCCLUSION), (1, MP.MP_ROUGHNESS), (2, MP.MP_METALLIC)):
        mask = g.node(unreal.MaterialExpressionComponentMask, r=(i == 0), g=(i == 1), b=(i == 2), a=False)
        g.link(pbr, "", mask, "")
        g.out(mask, "", prop)
    return g.finish()


def build_ground(noise, mask_default):
    """World-aligned ground with distance blending and macro variation to kill tiling."""
    g = Graph(MAT, "M_Ground", used_with_nanite=True)
    wp = g.node(unreal.MaterialExpressionWorldPosition)
    depth = g.node(unreal.MaterialExpressionPixelDepth)
    tile = g.scalar("TileMeters", 2.0)
    far_dist = g.scalar("FarDistance", 6000.0)
    uvn = g.custom("return WP.xy / (Tile * 100.0);", ["WP", "Tile"], unreal.CustomMaterialOutputType.CMOT_FLOAT2, "NearUV")
    g.link(wp, "", uvn, "WP"); g.link(tile, "", uvn, "Tile")
    uvf = g.custom("return WP.xy / (Tile * 100.0 * 9.7) + 0.37;", ["WP", "Tile"], unreal.CustomMaterialOutputType.CMOT_FLOAT2, "FarUV")
    g.link(wp, "", uvf, "WP"); g.link(tile, "", uvf, "Tile")
    farf = g.custom("return saturate((D - F * 0.5) / F);", ["D", "F"], unreal.CustomMaterialOutputType.CMOT_FLOAT1, "FarBlend")
    g.link(depth, "", farf, "D"); g.link(far_dist, "", farf, "F")

    bn = g.tex_param("BaseColor", WHITE, SAMPLER.SAMPLERTYPE_COLOR, uvn)
    bf = g.tex_param("BaseColor", WHITE, SAMPLER.SAMPLERTYPE_COLOR, uvf)
    nn = g.tex_param("Normal", FLAT_NORMAL, SAMPLER.SAMPLERTYPE_NORMAL, uvn)
    nf = g.tex_param("Normal", FLAT_NORMAL, SAMPLER.SAMPLERTYPE_NORMAL, uvf)
    arm = g.tex_param("ARM", mask_default, SAMPLER.SAMPLERTYPE_MASKS, uvn)

    uvm = g.custom("return WP.xy / 9000.0 + float2(sin(WP.y / 31000.0), cos(WP.x / 27000.0)) * 0.3;", ["WP"], unreal.CustomMaterialOutputType.CMOT_FLOAT2, "MacroUV")
    g.link(wp, "", uvm, "WP")
    macro = g.tex_param("MacroNoise", noise, SAMPLER.SAMPLERTYPE_LINEAR_COLOR, uvm)

    tint = g.vector("Tint", (1, 1, 1, 1))
    tint2 = g.vector("MacroTint", (0.85, 0.95, 0.75, 1))
    macro_amt = g.scalar("MacroStrength", 0.35)
    col = g.custom(
        "float3 c = lerp(Near, Far, Blend);\n"
        "float m = saturate(Noise.r * 0.65 + Noise.g * 0.35);\n"
        "c *= lerp(1.0 - Amt, 1.0 + Amt, m);\n"
        "c = lerp(c, c * Tint2, saturate(Noise.b - 0.35) * Amt * 2.0);\n"
        "return c * Tint;",
        ["Near", "Far", "Blend", "Noise", "Amt", "Tint", "Tint2"], description="GroundColor")
    g.link(bn, "RGB", col, "Near"); g.link(bf, "RGB", col, "Far"); g.link(farf, "", col, "Blend")
    g.link(macro, "RGB", col, "Noise"); g.link(macro_amt, "", col, "Amt"); g.link(tint, "", col, "Tint"); g.link(tint2, "", col, "Tint2")
    g.out(col, "", MP.MP_BASE_COLOR)

    nb = g.custom("return normalize(lerp(N1, N2, Blend) * float3(S, S, 1));", ["N1", "N2", "Blend", "S"], description="GroundNormal")
    strength = g.scalar("NormalStrength", 1.0)
    g.link(nn, "RGB", nb, "N1"); g.link(nf, "RGB", nb, "N2"); g.link(farf, "", nb, "Blend"); g.link(strength, "", nb, "S")
    g.out(nb, "", MP.MP_NORMAL)

    rs = g.scalar("RoughnessScale", 1.0)
    rough = g.node(unreal.MaterialExpressionMultiply)
    g.link(arm, "G", rough, "A"); g.link(rs, "", rough, "B")
    g.out(rough, "", MP.MP_ROUGHNESS)
    g.out(arm, "R", MP.MP_AMBIENT_OCCLUSION)
    return g.finish()


STORM_BEND_HLSL = """
// Bend vegetation around the storm: swirl tangentially, lean inward, flatten near the core.
float h = max(LocalPos.z, 0.0) * 0.01;                       // meters above the plant's base
float3 basePos = WorldPos - float3(0, 0, LocalPos.z);
float2 d = StormPos.xy - basePos.xy;
float dist = length(d) + 1.0;
float2 inward = d / dist;
float2 swirl = float2(-inward.y, inward.x);
float R = max(StormPos.w, 1.0);
float infl = max(StormParams.y, R * 1.5);
float s = saturate(1.0 - (dist - R) / (infl - R)) * StormParams.x;
s = s * s;
float gust = sin(Time * 6.0 + dist * 0.004) * 0.25 + 0.75;
float2 storm = normalize(swirl * 1.3 + inward * 0.7) * s * gust;
float2 sway = float2(sin(Time * 1.7 + basePos.x * 0.011 + basePos.y * 0.007),
                     sin(Time * 1.3 + basePos.y * 0.013)) * 0.035;
float bend = h * h * 100.0 * Stiffness;
float3 offset = float3((storm * 0.9 + sway) * bend, -length(storm) * bend * 0.35);
return offset;
"""


def build_foliage(mpc):
    """Tulips and plants: two-sided foliage, per-instance color, bends around the storm."""
    g = Graph(MAT, "M_Foliage", shading_model=unreal.MaterialShadingModel.MSM_TWO_SIDED_FOLIAGE, two_sided=True,
              used_with_instanced_static_meshes=True, used_with_nanite=True)
    base = g.vector("BaseColor", (0.12, 0.25, 0.07, 1))
    use_inst = g.scalar("UseInstanceColor", 0.0)
    c0 = g.node(unreal.MaterialExpressionPerInstanceCustomData, data_index=0, const_default_value=1.0)
    c1 = g.node(unreal.MaterialExpressionPerInstanceCustomData, data_index=1, const_default_value=1.0)
    c2 = g.node(unreal.MaterialExpressionPerInstanceCustomData, data_index=2, const_default_value=1.0)
    vc = g.node(unreal.MaterialExpressionVertexColor)
    grad = g.scalar("GradientAmount", 0.35)
    sss = g.scalar("SubsurfaceStrength", 0.6)
    col = g.custom(
        "float3 inst = float3(R, G, B);\n"
        "float3 c = lerp(Base, inst, Use);\n"
        "return c * lerp(1.0 - Grad, 1.0, VC);",
        ["Base", "R", "G", "B", "Use", "VC", "Grad"], description="FoliageColor")
    g.link(base, "", col, "Base"); g.link(c0, "", col, "R"); g.link(c1, "", col, "G"); g.link(c2, "", col, "B")
    g.link(use_inst, "", col, "Use"); g.link(vc, "R", col, "VC"); g.link(grad, "", col, "Grad")
    g.out(col, "", MP.MP_BASE_COLOR)
    sub = g.node(unreal.MaterialExpressionMultiply)
    g.link(col, "", sub, "A"); g.link(sss, "", sub, "B")
    g.out(sub, "", MP.MP_SUBSURFACE_COLOR)
    rough = g.scalar("Roughness", 0.45)
    g.out(rough, "", MP.MP_ROUGHNESS)

    wp = g.node(unreal.MaterialExpressionWorldPosition)
    lp = g.node(unreal.MaterialExpressionLocalPosition)
    t = g.node(unreal.MaterialExpressionTime)
    sp = g.mpc(mpc, "StormPos")
    pp = g.mpc(mpc, "StormParams")
    stiff = g.scalar("Stiffness", 1.0)
    wpo = g.custom(STORM_BEND_HLSL, ["WorldPos", "LocalPos", "Time", "StormPos", "StormParams", "Stiffness"], description="StormBend")
    g.link(wp, "", wpo, "WorldPos"); g.link(lp, "", wpo, "LocalPos"); g.link(t, "", wpo, "Time")
    g.link(sp, "", wpo, "StormPos"); g.link(pp, "", wpo, "StormParams"); g.link(stiff, "", wpo, "Stiffness")
    g.out(wpo, "", MP.MP_WORLD_POSITION_OFFSET)
    return g.finish()


FUNNEL_HLSL = """
// Soft, twisting volume of dust and condensation, faked on nested shells.
float swirl = Time * Params.x;
float rise = Time * Params.y;
float twist = UV.y * 0.55;                                  // spiral, not rings
float2 uv1 = float2((UV.x + twist) * Params.w + swirl, UV.y * 1.4 - rise);
float2 uv2 = float2((UV.x + twist * 1.4) * Params.w * 2.1 + swirl * 1.6, UV.y * 3.1 - rise * 1.7);
float2 uv3 = float2((UV.x + twist * 0.7) * Params.w * 0.5 + swirl * 1.2, UV.y * 0.8 - rise * 0.45);
float4 n1 = Texture2DSample(Tex, TexSampler, uv1);
float4 n2 = Texture2DSample(Tex, TexSampler, uv2);
float4 n3 = Texture2DSample(Tex, TexSampler, uv3);
float d = n1.r * 0.5 + n2.b * 0.35 + n3.g * 0.3 + n3.a * 0.15;
d = saturate((d - Params.z) * 2.4);
d = d * d * (3.0 - 2.0 * d);
float vfade = smoothstep(0.0, Fade.x, UV.y) * (1.0 - smoothstep(Fade.y, 1.0, UV.y));
float facing = saturate(1.0 - Edge);                        // 1 facing the camera, 0 at the silhouette
float soft = smoothstep(0.0, Fade.z, facing);               // wispy, transparent silhouettes
float a = saturate(d * vfade * soft * Soft) * Opacity;
float3 col = lerp(ColorBottom, ColorTop, saturate(UV.y)) * lerp(0.6, 1.15, n2.g) * lerp(0.85, 1.05, n1.b);
return float4(col, a);
"""


def build_funnel(noise):
    """Translucent, lit, swirling condensation funnel and dust. Driven per layer by instance params."""
    g = Graph(MAT, "M_Funnel", blend_mode=unreal.BlendMode.BLEND_TRANSLUCENT, two_sided=True,
              translucency_lighting_mode=unreal.TranslucencyLightingMode.TLM_VOLUMETRIC_NON_DIRECTIONAL)
    uv = g.node(unreal.MaterialExpressionTextureCoordinate)
    t = g.node(unreal.MaterialExpressionTime)
    tex = g.node(unreal.MaterialExpressionTextureObjectParameter, parameter_name="Noise", texture=noise)
    params = g.vector("Params", (0.35, 0.25, 0.30, 3.0))      # swirl speed, rise speed, density threshold, tiling
    fade = g.vector("Fade", (0.06, 0.85, 0.45, 0))            # bottom fade, top fade start, silhouette softness
    cb = g.vector("ColorBottom", (0.20, 0.17, 0.13, 1))
    ct = g.vector("ColorTop", (0.35, 0.36, 0.38, 1))
    opacity = g.scalar("Opacity", 0.9)
    fres = g.node(unreal.MaterialExpressionFresnel, exponent=1.0)
    soft = g.node(unreal.MaterialExpressionDepthFade, fade_distance_default=400.0)
    one = g.node(unreal.MaterialExpressionConstant, r=1.0)
    g.link(one, "", soft, "Opacity")
    f = g.custom(FUNNEL_HLSL, ["UV", "Time", "Tex", "Params", "Fade", "ColorBottom", "ColorTop", "Edge", "Soft", "Opacity"],
                 unreal.CustomMaterialOutputType.CMOT_FLOAT4, "Funnel")
    for a, b in ((uv, "UV"), (t, "Time"), (tex, "Tex"), (cb, "ColorBottom"), (ct, "ColorTop"), (fres, "Edge"), (soft, "Soft"), (opacity, "Opacity")):
        g.link(a, "", f, b)
    g.link(params, "RGBA", f, "Params")
    g.link(fade, "RGBA", f, "Fade")
    rgb = g.node(unreal.MaterialExpressionComponentMask, r=True, g=True, b=True, a=False)
    alpha = g.node(unreal.MaterialExpressionComponentMask, r=False, g=False, b=False, a=True)
    g.link(f, "", rgb, ""); g.link(f, "", alpha, "")
    g.out(rgb, "", MP.MP_BASE_COLOR)
    g.out(alpha, "", MP.MP_OPACITY)
    glow = g.scalar("Emissive", 0.15)
    em = g.node(unreal.MaterialExpressionMultiply)
    g.link(rgb, "", em, "A"); g.link(glow, "", em, "B")
    g.out(em, "", MP.MP_EMISSIVE_COLOR)
    rough = g.node(unreal.MaterialExpressionConstant, r=1.0)
    g.out(rough, "", MP.MP_ROUGHNESS)
    return g.finish()


WATER_HLSL = """
float2 d = StormPos.xy - WP.xy;
float s = saturate(1.0 - (length(d) - StormPos.w) / max(StormParams.y * 1.5, 1.0)) * StormParams.x;
return lerp(Calm, 1.0, s);
"""


def build_water(water_n, mpc):
    """Polder water: dark, mirror-like, ripples grow when the storm is near."""
    g = Graph(MAT, "M_Water", used_with_nanite=True)
    wp = g.node(unreal.MaterialExpressionWorldPosition)
    t = g.node(unreal.MaterialExpressionTime)
    uvs = g.custom("return WP.xy / 900.0 + float2(T * 0.010, T * 0.006);", ["WP", "T"], unreal.CustomMaterialOutputType.CMOT_FLOAT2, "UV1")
    uvs2 = g.custom("return WP.xy / 2300.0 + float2(-T * 0.004, T * 0.009);", ["WP", "T"], unreal.CustomMaterialOutputType.CMOT_FLOAT2, "UV2")
    for c in (uvs, uvs2):
        g.link(wp, "", c, "WP"); g.link(t, "", c, "T")
    n1 = g.tex_param("Normal", water_n, SAMPLER.SAMPLERTYPE_NORMAL, uvs)
    n2 = g.tex_param("Normal", water_n, SAMPLER.SAMPLERTYPE_NORMAL, uvs2)
    sp = g.mpc(mpc, "StormPos")
    pp = g.mpc(mpc, "StormParams")
    calm = g.scalar("CalmStrength", 0.12)
    strength = g.custom(WATER_HLSL, ["WP", "StormPos", "StormParams", "Calm"], unreal.CustomMaterialOutputType.CMOT_FLOAT1, "Ripple")
    g.link(wp, "", strength, "WP"); g.link(sp, "", strength, "StormPos"); g.link(pp, "", strength, "StormParams"); g.link(calm, "", strength, "Calm")
    nb = g.custom("float3 n = normalize(N1 + N2); return normalize(float3(n.xy * S, 1));", ["N1", "N2", "S"], description="WaterNormal")
    g.link(n1, "RGB", nb, "N1"); g.link(n2, "RGB", nb, "N2"); g.link(strength, "", nb, "S")
    g.out(nb, "", MP.MP_NORMAL)
    col = g.vector("Color", (0.012, 0.018, 0.016, 1))
    g.out(col, "", MP.MP_BASE_COLOR)
    rough = g.scalar("Roughness", 0.03)
    g.out(rough, "", MP.MP_ROUGHNESS)
    spec = g.scalar("Specular", 0.7)
    g.out(spec, "", MP.MP_SPECULAR)
    return g.finish()


def build_bolt():
    """Lightning bolt: unlit, additive, very bright. Brightness driven per strike."""
    g = Graph(MAT, "M_Bolt", blend_mode=unreal.BlendMode.BLEND_ADDITIVE, shading_model=unreal.MaterialShadingModel.MSM_UNLIT, two_sided=True)
    col = g.vector("Color", (0.75, 0.82, 1.0, 1))
    glow = g.scalar("Brightness", 0.0)
    uv = g.node(unreal.MaterialExpressionTextureCoordinate)
    core = g.custom("float v = abs(UV.y * 2.0 - 1.0); return pow(saturate(1.0 - v), 2.5) * B;", ["UV", "B"],
                    unreal.CustomMaterialOutputType.CMOT_FLOAT1, "BoltCore")
    g.link(uv, "", core, "UV"); g.link(glow, "", core, "B")
    em = g.node(unreal.MaterialExpressionMultiply)
    g.link(col, "", em, "A"); g.link(core, "", em, "B")
    g.out(em, "", MP.MP_EMISSIVE_COLOR)
    return g.finish()


def build_glass():
    g = Graph(MAT, "M_Glass", blend_mode=unreal.BlendMode.BLEND_TRANSLUCENT, two_sided=True,
              translucency_lighting_mode=unreal.TranslucencyLightingMode.TLM_SURFACE_PER_PIXEL_LIGHTING,
              used_with_instanced_static_meshes=True)
    col = g.vector("Color", (0.75, 0.85, 0.82, 1))
    g.out(col, "", MP.MP_BASE_COLOR)
    op = g.scalar("Opacity", 0.18)
    fres = g.node(unreal.MaterialExpressionFresnel, exponent=3.0)
    o = g.custom("return saturate(O + F * 0.5);", ["O", "F"], unreal.CustomMaterialOutputType.CMOT_FLOAT1, "GlassOpacity")
    g.link(op, "", o, "O"); g.link(fres, "", o, "F")
    g.out(o, "", MP.MP_OPACITY)
    r = g.scalar("Roughness", 0.04)
    g.out(r, "", MP.MP_ROUGHNESS)
    s = g.scalar("Specular", 1.0)
    g.out(s, "", MP.MP_SPECULAR)
    return g.finish()


# ---------------------------------------------------------------------------------------------
# Instances, one per material slot name used by the asset kit

def build_instances(m, tex):
    surf, ground, foliage, funnel, water, glass = m["surface"], m["ground"], m["foliage"], m["funnel"], m["water"], m["glass"]

    def scanned(name, tex_name, meters=2.0, tint=(1, 1, 1, 1), rough_scale=1.0, normal=1.0):
        t = tex[tex_name]
        return make_instance(surf, MI, f"MI_{name}",
                             scalars={"UVScale": 1.0 / meters, "UseARM": 1.0, "RoughnessScale": rough_scale, "NormalStrength": normal},
                             vectors={"Tint": tint}, textures={"BaseColor": t["base"], "Normal": t["normal"], "ARM": t["arm"]})

    def flat(name, color, rough=0.6, metal=0.0):
        return make_instance(surf, MI, f"MI_{name}", scalars={"Roughness": rough, "Metallic": metal}, vectors={"Tint": color})

    scanned("Brick_Red", "brick_wall_02", 3.0)
    scanned("Brick_Dark", "dark_brick_wall", 3.0)
    scanned("Mortar", "beige_wall_001", 2.0, (0.7, 0.68, 0.64, 1))
    scanned("RoofTile_Orange", "clay_roof_tiles_02", 3.0)
    scanned("RoofTile_Black", "grey_roof_tiles", 3.0, (0.55, 0.55, 0.58, 1))
    scanned("Thatch", "riet_01", 2.5)
    scanned("Plaster_White", "beige_wall_001", 2.0, (1.15, 1.13, 1.08, 1))
    scanned("Wood_Painted_Green", "green_rough_planks", 2.0)
    scanned("Wood_Painted_White", "white_planks_clean", 2.0)
    scanned("Wood_Painted_Black", "black_painted_planks", 2.0)
    scanned("Wood_Raw", "wood_planks", 2.0)
    scanned("Wood_Weathered", "weathered_planks", 2.0)
    scanned("Metal_Painted_Black", "metal_plate", 1.5, (0.08, 0.08, 0.085, 1))
    scanned("Metal_Galvanized", "corrugated_iron", 2.0)
    scanned("Bark_Willow", "bark_willow", 1.5)
    scanned("Bark_Poplar", "bark_brown_01", 1.5)
    scanned("Fabric_Canvas", "hessian_230", 1.0, (0.9, 0.85, 0.75, 1))
    scanned("Sail_Canvas", "hessian_230", 1.5, (0.75, 0.68, 0.58, 1))
    scanned("Wool_Sheep", "curly_teddy_natural", 0.4, (0.95, 0.92, 0.85, 1))
    flat("Window_Glass", (0.02, 0.025, 0.03, 1), 0.04)
    flat("Metal_Chrome", (0.9, 0.9, 0.92, 1), 0.12, 1.0)
    flat("Metal_Painted_Color", (0.45, 0.06, 0.05, 1), 0.35)
    flat("Rubber_Black", (0.02, 0.02, 0.02, 1), 0.8)
    flat("Leather_Brown", (0.22, 0.12, 0.06, 1), 0.5)
    flat("Plastic_White", (0.85, 0.85, 0.83, 1), 0.35)
    flat("Plastic_Wrap_White", (0.88, 0.88, 0.86, 1), 0.25)
    flat("Skin_Sheep_Dark", (0.08, 0.07, 0.06, 1), 0.7)
    flat("Horn_Hoof", (0.12, 0.1, 0.08, 1), 0.5)
    flat("Hay", (0.55, 0.45, 0.22, 1), 0.85)
    flat("Hide_Cow_Holstein", (0.9, 0.9, 0.88, 1), 0.6)
    flat("Hide_Cow_Pink", (0.75, 0.5, 0.45, 1), 0.55)
    make_instance(glass, MI, "MI_Greenhouse_Glass")
    make_instance(foliage, MI, "MI_Tulip_Petal", scalars={"UseInstanceColor": 1.0, "GradientAmount": 0.45, "Stiffness": 0.6, "SubsurfaceStrength": 0.8})
    make_instance(foliage, MI, "MI_Tulip_Stem", vectors={"BaseColor": (0.16, 0.28, 0.14, 1)}, scalars={"GradientAmount": 0.25, "Stiffness": 0.6})
    make_instance(foliage, MI, "MI_Leaf_Green", vectors={"BaseColor": (0.20, 0.32, 0.17, 1)}, scalars={"GradientAmount": 0.2, "Stiffness": 0.6})
    make_instance(foliage, MI, "MI_Foliage_Poplar", vectors={"BaseColor": (0.10, 0.18, 0.05, 1)}, scalars={"Stiffness": 0.004})
    make_instance(foliage, MI, "MI_Foliage_Willow", vectors={"BaseColor": (0.17, 0.24, 0.13, 1)}, scalars={"Stiffness": 0.02})
    make_instance(foliage, MI, "MI_Grass_Blades", vectors={"BaseColor": (0.11, 0.2, 0.05, 1)}, scalars={"Stiffness": 1.0})

    def ground_mi(name, tex_name, meters, tint=(1, 1, 1, 1), macro=0.35):
        t = tex[tex_name]
        return make_instance(ground, MI, f"MI_Ground_{name}", scalars={"TileMeters": meters, "MacroStrength": macro},
                             vectors={"Tint": tint}, textures={"BaseColor": t["base"], "Normal": t["normal"], "ARM": t["arm"]})

    ground_mi("Grass", "leafy_grass", 2.5, (0.22, 0.43, 0.27, 1), 0.3)
    ground_mi("Soil", "farm_soil", 2.0)
    ground_mi("Gravel", "gravel_road", 3.0, (0.72, 0.7, 0.68, 1), 0.2)
    ground_mi("Klinker", "brick_pavement", 2.0, (0.85, 0.8, 0.78, 1), 0.2)
    ground_mi("Asphalt", "asphalt_02", 4.0)
    ground_mi("Sand", "coast_sand_01", 3.0)

    make_instance(water, MI, "MI_Water")
    # Storm layers: condensation funnel, dust column, ground dust skirt, wall cloud.
    # Params: swirl speed, rise speed, density threshold, tiling. Fade: bottom fade, top fade start, silhouette softness.
    make_instance(funnel, MI, "MI_Funnel_Core", vectors={"Params": (0.55, 0.30, 0.18, 3.0), "Fade": (0.02, 0.86, 0.35, 0),
                                                          "ColorBottom": (0.20, 0.19, 0.17, 1), "ColorTop": (0.30, 0.31, 0.33, 1)},
                  scalars={"Opacity": 0.95, "Emissive": 0.12})
    make_instance(funnel, MI, "MI_Funnel_Sheath", vectors={"Params": (0.45, 0.60, 0.30, 2.0), "Fade": (0.02, 0.45, 0.55, 0),
                                                            "ColorBottom": (0.33, 0.26, 0.18, 1), "ColorTop": (0.42, 0.37, 0.31, 1)},
                  scalars={"Opacity": 0.75, "Emissive": 0.12})
    make_instance(funnel, MI, "MI_Funnel_Dust", vectors={"Params": (0.30, 0.55, 0.26, 4.0), "Fade": (0.0, 0.30, 0.12, 0),
                                                          "ColorBottom": (0.36, 0.29, 0.20, 1), "ColorTop": (0.40, 0.35, 0.28, 1)},
                  scalars={"Opacity": 0.8, "Emissive": 0.1})
    make_instance(funnel, MI, "MI_Funnel_WallCloud", vectors={"Params": (0.06, 0.02, 0.20, 2.0), "Fade": (0.25, 0.75, 0.6, 0),
                                                               "ColorBottom": (0.11, 0.12, 0.14, 1), "ColorTop": (0.20, 0.21, 0.24, 1)},
                  scalars={"Opacity": 0.95, "Emissive": 0.05})
    log("instances done")


def build_clouds():
    """Our own instance of the engine cloud material, so it gets cooked and can be art-directed."""
    parent = unreal.load_asset("/Engine/EngineSky/VolumetricClouds/m_SimpleVolumetricCloud_Inst")
    if parent is None:
        log("engine cloud material missing")
        return None
    names = [str(n) for n in MEL.get_scalar_parameter_names(parent)]
    vnames = [str(n) for n in MEL.get_vector_parameter_names(parent)]
    log(f"cloud scalar params: {[(n, MEL.get_material_instance_scalar_parameter_value(parent, n)) for n in names]}")
    log(f"cloud vector params: {vnames}")
    return make_instance(parent, MAT, "MI_Clouds")


def main():
    tex = import_polyhaven_textures()
    gen = import_generated_textures()
    mpc = build_mpc()
    m = {
        "surface": build_surface(tex["leafy_grass"]["arm"]),
        "ground": build_ground(gen["noise"], tex["leafy_grass"]["arm"]),
        "foliage": build_foliage(mpc),
        "funnel": build_funnel(gen["noise"]),
        "water": build_water(gen["water_n"], mpc),
        "glass": build_glass(),
        "bolt": build_bolt(),
    }
    build_instances(m, tex)
    build_clouds()
    log("BUILD_MATERIALS_OK")


main()
