"""Puts a hero's icon into the pick screen's frame.

    add_icon.py <Name> <picture.png>

The picture is square with a transparent background: head and shoulders, no
frame (the game draws it). Writes assets/home/icons/<Name>.png with the
frame's lower right corner cut off.
"""

import sys

import numpy as np
from PIL import Image, ImageDraw

from places import OUT

SIDE = 384    # shown 75 units wide: enough for a 4K screen
CUT = 0.2     # CampStyle::cutRect's corner, as a part of the side


def main():
    name, path = sys.argv[1:3]
    art = Image.open(path).convert("RGBA")
    if art.width != art.height:
        sys.exit(f"{path} is {art.width} x {art.height}: icons are square")
    if np.array(art)[..., 3].min() > 0:
        sys.exit(f"{path} has no transparent background")
    art = art.resize((SIDE, SIDE), Image.LANCZOS)
    big, cut = SIDE * 4, SIDE * 4 * CUT
    shape = Image.new("L", (big, big), 0)
    ImageDraw.Draw(shape).polygon(
        [(0, 0), (big, 0), (big, big - cut), (big - cut, big), (0, big)],
        fill=255)
    shape = np.array(shape.resize((SIDE, SIDE), Image.LANCZOS)) / 255
    pixels = np.array(art)
    pixels[..., 3] = (pixels[..., 3] * shape).astype("u1")
    Image.fromarray(pixels).save(f"{OUT}/icons/{name}.png")
    print(f"{name}: assets/home/icons/{name}.png")


if __name__ == "__main__":
    main()
