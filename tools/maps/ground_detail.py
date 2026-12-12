"""Ground detail for the planet: one CC0 photo texture per ground material.

The tile shader (src/TileRenderer.cpp) lays these flat across the ground in
world space and multiplies the tile's own colour by them, so the palette and
the dark world values (ART_DIRECTION.md, LookConfig.h) hold on average while
the ground gets real grass, needles, sand and rock instead of flat colour.

Input: colour maps in art/textures/ground/ambientcg/<texture>_color.jpg
(ambientCG, CC0). Output: assets/maps/planet_tiles_detail.png, one
SIZE x SIZE layer per row of planet_tiles.png (MATERIALS order), stacked
top to bottom. A material with no texture gets a flat layer (no change).

    python3 tools/maps/ground_detail.py            # write the atlas
    python3 tools/maps/ground_detail.py --preview out.png
"""

import argparse
import os
import sys

import numpy as np
from PIL import Image

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(os.path.dirname(HERE))
sys.path.insert(0, HERE)
from generate_planet import MATERIALS  # noqa: E402

SRC = os.path.join(REPO, "art", "textures", "ground", "ambientcg")
OUT = os.path.join(REPO, "assets", "maps", "planet_tiles_detail.png")
SIZE = 256

# Ground material -> texture.
TEXTURE = {
    "dust": "dirt", "scrub": "meadow", "rock": "rock", "high": "rock",
    "wet": "mud", "path": "dirt", "pad": "gravel", "scar": "gravel",
    "street": "street", "grass": "grass", "meadow": "meadow", "moss": "moss",
    "needles": "needles", "snow": "snow", "ice": "ice", "sand": "sand",
    "redrock": "redrock", "beach": "sand", "jungle": "jungle", "mud": "mud",
    "marsh": "mud", "vine": "jungle", "cliff": "cliff", "ash": "gravel",
}
# Water: the shader scrolls two samples of this texture against each other
# for moving ripples and glints. Marked by alpha 0 in the atlas.
WATER = {"river", "water", "sea", "tidepool", "bog"}
WATER_TEXTURE = "ice"
# How much of the photo's own colour survives (the rest is its light and
# dark only); the tile keeps the material's hue either way.
HUE = 0.35
# Contrast of the detail around its mean: the world is low in contrast.
CONTRAST = 1.4


def layer(texture):
    if texture is None:
        return np.full((SIZE, SIZE, 3), 0.5, dtype=np.float32)
    path = os.path.join(SRC, f"{texture}_color.jpg")
    assert os.path.exists(path), f"missing ground texture: {path}"
    im = Image.open(path).convert("RGB").resize((SIZE, SIZE), Image.LANCZOS)
    rgb = np.asarray(im).astype(np.float32) / 255.0
    lum = (rgb * np.array([0.299, 0.587, 0.114])).sum(-1, keepdims=True)
    lum_n = lum / max(1e-4, lum.mean())
    rgb_n = rgb / np.maximum(1e-4, rgb.reshape(-1, 3).mean(0))
    d = lum_n * (1 - HUE) + rgb_n * HUE          # mean 1
    d = 1.0 + (d - 1.0) * CONTRAST
    return np.clip(d * 0.5, 0.0, 1.0)            # stored around 0.5


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--preview", help="also write a labelled contact sheet")
    args = ap.parse_args()
    layers, alphas = [], []
    for name, *_ in MATERIALS:
        water = name in WATER
        tex = WATER_TEXTURE if water else TEXTURE.get(name)
        d = layer(tex)
        if water:  # grey: the ripple pattern only, the tile keeps its blue
            d = np.repeat(d.mean(-1, keepdims=True), 3, -1)
        layers.append(d)
        alphas.append(np.full((SIZE, SIZE, 1), 0.0 if water else 1.0, np.float32))
        print(f"  {name:9s} <- {tex or '(flat)'}{' (water)' if water else ''}")
    atlas = np.concatenate([np.concatenate(layers, 0), np.concatenate(alphas, 0)], -1)
    Image.fromarray((atlas * 255).astype(np.uint8), "RGBA").save(OUT)
    print(f"wrote {OUT} ({len(layers)} layers of {SIZE}px)")
    if args.preview:
        cols = 6
        rows = (len(layers) + cols - 1) // cols
        sheet = Image.new("RGB", (cols * 128, rows * 128))
        for i, (name, base, *_r) in enumerate(MATERIALS):
            tint = np.array(base, dtype=np.float32) / 255.0
            img = np.clip(layers[i] * 2.0 * tint, 0, 1)
            tile = Image.fromarray((img * 255).astype(np.uint8)).resize((128, 128))
            sheet.paste(tile, ((i % cols) * 128, (i // cols) * 128))
        sheet.save(args.preview)


if __name__ == "__main__":
    main()
