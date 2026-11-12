"""Material slots of the brighter places (the data core first), mirroring the engine's
`MI_Kit_<slot>` instances in Spark/Tools/Editor/build_materials.py. kit/core.py merges every
kit/slots_*.py into MATERIALS (existing names win), so a level kit can bring its slots without
editing the shared table. Colors here are the engine's LINEAR values; SLOTS holds them as sRGB."""


def _srgb(c):
    return 12.92 * c if c <= 0.0031308 else 1.055 * c ** (1 / 2.4) - 0.055


def _flat(color, rough, metal):
    return (tuple(round(_srgb(c), 4) for c in color), rough, metal, {})


def _glow(color, emit):
    return (tuple(round(_srgb(c), 4) for c in color), 0.4, 0.0, {"emit": emit})


SLOTS = {
    "Paint_White": _flat((0.8, 0.82, 0.84), 0.38, 0.0),
    "Steel_Brushed": _flat((0.6, 0.62, 0.65), 0.3, 1.0),
    "Glass_Black": _flat((0.012, 0.014, 0.02), 0.04, 0.0),
    "Carbon": _flat((0.02, 0.02, 0.024), 0.45, 0.3),
    "Chrome": _flat((0.9, 0.9, 0.92), 0.07, 1.0),
    "Neon_Magenta": _glow((1.0, 0.1, 0.7), 9.0),
    "Neon_Cyan": _glow((0.1, 0.85, 1.0), 9.0),
    "Neon_Violet": _glow((0.55, 0.3, 1.0), 9.0),
    "Light_Panel": _glow((1.0, 0.98, 0.94), 5.0),
}
