"""Puts a hero's finished picture into the camp.

    add_hero.py <Name> <picture.png>

The picture has a transparent background and shows the hero with whatever they
sit on, seen straight on, with no ground and no shadow (the game casts it).
Writes assets/home/heroes/<Name>.png, trimmed; then give the hero a line in
assets/home/heroes.txt, or change the one it has.
"""

import sys

import numpy as np
from PIL import Image
from scipy import ndimage

from places import OUT

TALL = 760      # enough for a hero 440 units tall on a 1440p screen, and to spare
SOLID = 40      # alpha below this is haze left by the cut-out


def main():
    name, path = sys.argv[1:3]
    art = np.array(Image.open(path).convert("RGBA"))
    solid = art[..., 3] > SOLID
    parts, count = ndimage.label(solid)
    if count == 0:
        sys.exit(f"{path} is empty: is the background transparent?")
    if solid.all():
        sys.exit(f"{path} has no transparent background")
    sizes = ndimage.sum(solid, parts, range(1, count + 1))
    hero = parts == 1 + int(np.argmax(sizes))
    # Keep the soft edge round the hero, drop specks elsewhere.
    art[..., 3] = art[..., 3] * ndimage.binary_dilation(hero, iterations=3)
    rows, cols = np.where(hero)
    picture = Image.fromarray(art).crop(
        (cols.min(), rows.min(), cols.max() + 1, rows.max() + 1))
    if picture.height > TALL:
        picture = picture.resize(
            (round(picture.width * TALL / picture.height), TALL), Image.LANCZOS)
    (OUT / "heroes").mkdir(parents=True, exist_ok=True)
    picture.save(OUT / "heroes" / f"{name}.png")
    print(f"{name}: {picture.width} x {picture.height}")


if __name__ == "__main__":
    main()
