import unreal
def names(e):
    return [n for n in dir(e) if n.isupper() or (n[:1].isupper() and "_" in n)]
for e in ("MaterialShadingModel", "TranslucencyLightingMode", "BlendMode", "MaterialSamplerType", "CustomMaterialOutputType"):
    unreal.log(f"PROBE {e}: {names(getattr(unreal, e))}")
for cls in ("MaterialExpressionPerInstanceCustomData", "MaterialExpressionDepthFade", "MaterialExpressionFresnel",
            "MaterialExpressionComponentMask", "MaterialExpressionConstant", "MaterialExpressionLocalPosition",
            "MaterialExpressionPixelDepth", "MaterialExpressionWorldPosition", "MaterialExpressionVertexColor",
            "MaterialExpressionTextureObjectParameter", "MaterialExpressionCollectionParameter"):
    c = getattr(unreal, cls, None)
    if c is None:
        unreal.log(f"PROBE {cls}: MISSING")
        continue
    props = [p for p in dir(c) if not p.startswith("_") and p.islower() and p not in ("get_editor_property", "set_editor_property")]
    unreal.log(f"PROBE {cls}: {props[:40]}")
