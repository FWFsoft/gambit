"""Makes a hero's splash for the left half of the Heroes page.

    add_splash.py <Name> <picture> [--across 50] [--down 50]

The page shows an 8 : 9 part of the picture. --across and --down say which:
0 keeps the left / top edge, 100 the right / bottom, 50 the middle. Writes
assets/home/splash/<Name>.jpg, at most 1280 x 1440.
"""

import argparse
import os

import cv2
import numpy as np

import art

W, H = 1280, 1440


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("name")
    p.add_argument("picture")
    p.add_argument("--across", type=float, default=50)
    p.add_argument("--down", type=float, default=50)
    a = p.parse_args()
    i = cv2.imread(a.picture, cv2.IMREAD_COLOR)
    if i is None:
        raise SystemExit(f"{a.picture}: cannot be read")
    h, w = i.shape[:2]
    cw, ch = min(w, round(h * W / H)), min(h, round(w * H / W))
    x, y = round((w - cw) * a.across / 100), round((h - ch) * a.down / 100)
    i = i[y:y + ch, x:x + cw]
    if ch > H:
        light = cv2.resize((i.astype(np.float32) / 255) ** 2.2, (W, H),
                           interpolation=cv2.INTER_AREA)
        i = (light ** (1 / 2.2) * 255).round().astype(np.uint8)
    out = os.path.join(art.HOME, "splash", f"{a.name}.jpg")
    os.makedirs(os.path.dirname(out), exist_ok=True)
    cv2.imwrite(out, i, [cv2.IMWRITE_JPEG_QUALITY, 90])
    print(f"{a.name}: {i.shape[1]} x {i.shape[0]}, "
          f"{os.path.getsize(out) // 1024} KB")


if __name__ == "__main__":
    main()
