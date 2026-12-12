"""Draw the images for the round 240x240 displays (ESP32-2424S012).

hue_ring.png: background of the round light popup. A hue ring along the rim (red at the top,
going clockwise like the LVGL arc on top of it) around the popup's dark panel colour.
The ring geometry must match the arc in include/round_light_popup.yaml:
240 px arc with pad_all 6 and arc_width 22 -> outer radius 114, inner radius 92.

Run: uv run --with pillow --with numpy round/make_images.py
"""

from pathlib import Path

import numpy as np
from PIL import Image

SIZE = 240
OUTER = 114.0
INNER = 92.0
PANEL = (0x22, 0x1B, 0x36)  # popup panel colour, same as include/light_popup.yaml
SUPERSAMPLE = 4

HERE = Path(__file__).parent


def hsv_to_rgb(h, s, v):
    """Vectorised HSV (h in degrees) to RGB in 0..1."""
    h = (h % 360.0) / 60.0
    i = np.floor(h).astype(int)
    f = h - i
    p = v * (1 - s)
    q = v * (1 - s * f)
    t = v * (1 - s * (1 - f))
    r = np.choose(i % 6, [v, q, p, p, t, v])
    g = np.choose(i % 6, [t, v, v, q, p, p])
    b = np.choose(i % 6, [p, p, t, v, v, q])
    return np.stack([r, g, b], axis=-1)


def hue_ring():
    n = SIZE * SUPERSAMPLE
    coords = (np.arange(n) + 0.5) / SUPERSAMPLE - SIZE / 2
    x, y = np.meshgrid(coords, coords)
    radius = np.hypot(x, y)
    # Clockwise from 12 o'clock in screen coordinates (y grows downwards)
    angle = np.degrees(np.arctan2(x, -y)) % 360.0

    ring = hsv_to_rgb(angle, np.ones_like(angle), np.ones_like(angle))
    panel = np.broadcast_to(np.array(PANEL) / 255.0, ring.shape)
    black = np.zeros_like(ring)

    in_ring = (radius >= INNER) & (radius <= OUTER)
    inside = radius < INNER
    img = np.where(in_ring[..., None], ring, np.where(inside[..., None], panel, black))

    # Average the supersampled pixels, which anti-aliases both ring edges
    img = img.reshape(SIZE, SUPERSAMPLE, SIZE, SUPERSAMPLE, 3).mean(axis=(1, 3))
    out = Image.fromarray(np.round(img * 255).astype(np.uint8))
    out.save(HERE / "hue_ring.png")
    print("wrote", HERE / "hue_ring.png")


if __name__ == "__main__":
    hue_ring()
