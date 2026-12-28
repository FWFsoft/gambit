"""Makes a hero's icon, the face shown everywhere outside the arena.

    add_icon.py <Name> <picture.png> <Winger|Defender|Striker|Playmaker>

The picture is square, head and shoulders; where it is transparent it gets
the role's colour behind it. Writes assets/home/icons/<Name>.jpg at 512 x 512.
The game makes the exact size each screen needs from that (src/HeroArt.cpp),
so an icon is never shrunk by the graphics card.
"""

import os
import sys

import cv2
import numpy as np

import art

SIDE = 512
# Behind the drawing, by role (blue, green, red).
BACK = {"Winger": (76, 83, 38),
        "Defender": (94, 64, 47),
        "Striker": (39, 47, 98),
        "Playmaker": (96, 54, 71)}


def main():
    name, path, role = sys.argv[1:4]
    i = cv2.imread(path, cv2.IMREAD_UNCHANGED)
    if i is None or i.shape[0] != i.shape[1]:
        sys.exit(f"{path}: icons are square pictures")
    c = i[..., :3].astype(np.float32)
    if i.shape[2] == 4:
        a = i[..., 3:].astype(np.float32) / 255
        c = c * a + np.float32(BACK[role]) * (1 - a)
    # Averaged as light, not as screen values, so thin ink keeps its weight.
    light = cv2.resize((c / 255) ** 2.2, (SIDE, SIDE),
                       interpolation=cv2.INTER_AREA)
    out = os.path.join(art.HOME, "icons", f"{name}.jpg")
    cv2.imwrite(out, (light ** (1 / 2.2) * 255).round().astype(np.uint8),
                [cv2.IMWRITE_JPEG_QUALITY, 93,
                 cv2.IMWRITE_JPEG_SAMPLING_FACTOR,
                 cv2.IMWRITE_JPEG_SAMPLING_FACTOR_444])
    print(f"{name}: {os.path.normpath(out)}")


if __name__ == "__main__":
    main()
