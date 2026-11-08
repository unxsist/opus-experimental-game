# /// script
# requires-python = ">=3.10"
# dependencies = ["numpy", "pillow"]
# ///
"""Generates tileable noise textures used by the storm, cloud and water materials.

T_Noise_Storm.png  R: low-frequency fbm, G: mid fbm, B: billowy (abs) fbm, A: stretched streaks
T_Water_Normal.png tileable ripple normal map (DirectX convention, +Y down)
Run: uv run Tools/Assets/make_noise_textures.py
"""
import os
import numpy as np
from PIL import Image

OUT = os.path.join(os.path.dirname(__file__), "..", "..", "Art", "Generated")
N = 1024
rng = np.random.default_rng(1953)


def tileable_value_noise(freq_x, freq_y):
    """Bicubic-smoothed value noise on a torus: tiles perfectly at N."""
    grid = rng.random((freq_y, freq_x))
    ys = np.linspace(0, freq_y, N, endpoint=False)
    xs = np.linspace(0, freq_x, N, endpoint=False)
    y0 = np.floor(ys).astype(int); x0 = np.floor(xs).astype(int)
    fy = ys - y0; fx = xs - x0
    sy = fy * fy * (3 - 2 * fy); sx = fx * fx * (3 - 2 * fx)
    y1 = (y0 + 1) % freq_y; x1 = (x0 + 1) % freq_x
    a = grid[np.ix_(y0, x0)]; b = grid[np.ix_(y0, x1)]
    c = grid[np.ix_(y1, x0)]; d = grid[np.ix_(y1, x1)]
    top = a + (b - a) * sx[None, :]
    bot = c + (d - c) * sx[None, :]
    return top + (bot - top) * sy[:, None]


def fbm(base_x, base_y, octaves, gain=0.5, billow=False):
    total = np.zeros((N, N)); amp = 1.0; norm = 0.0
    for o in range(octaves):
        n = tileable_value_noise(base_x * 2 ** o, base_y * 2 ** o)
        if billow:
            n = np.abs(n * 2 - 1)
        total += n * amp; norm += amp; amp *= gain
    total /= norm
    total -= total.min(); total /= total.max()
    return total


def to8(a):
    return (np.clip(a, 0, 1) * 255 + 0.5).astype(np.uint8)


os.makedirs(OUT, exist_ok=True)
r = fbm(4, 4, 5)
g = fbm(8, 8, 5, 0.55)
b = 1 - fbm(6, 6, 5, 0.5, billow=True)
streaks = fbm(2, 24, 4, 0.5)  # stretched along X: wind streaks when panned
Image.fromarray(np.dstack([to8(r), to8(g), to8(b), to8(streaks)]), "RGBA").save(os.path.join(OUT, "T_Noise_Storm.png"))

h = fbm(10, 10, 5, 0.5) * 0.7 + fbm(24, 24, 3, 0.5) * 0.3
dx = (np.roll(h, -1, 1) - np.roll(h, 1, 1)) * 6.0
dy = (np.roll(h, -1, 0) - np.roll(h, 1, 0)) * 6.0
nz = np.ones_like(h)
length = np.sqrt(dx * dx + dy * dy + nz * nz)
nx, ny, nz = -dx / length, dy / length, nz / length  # DirectX: green flipped
Image.fromarray(np.dstack([to8(nx * 0.5 + 0.5), to8(ny * 0.5 + 0.5), to8(nz * 0.5 + 0.5)]), "RGB").save(os.path.join(OUT, "T_Water_Normal.png"))
print("wrote", os.listdir(OUT))
