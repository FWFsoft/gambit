#!/usr/bin/env python3
"""Cut a three-view turnaround into the front, side and back pictures that
`meshy.py generate` takes (front first).

    <forge python> tools/sprite_forge/split_turnaround.py Wade
    <forge python> tools/sprite_forge/split_turnaround.py art/models/refs/Wade_turnaround.png

Reads art/models/refs/<Name>_turnaround.png (three full-body views in one
row on a plain light background: front, side, back) and writes
art/models/refs/<Name>_front.png, _side.png and _back.png, each the figure
centred on a square of the same background, all three at one scale with
the feet on one line, so the model sees one consistent body. Also writes
<Name>_split.png, the three cuts side by side, to look at.

The views are found by the empty columns between them. It fails loudly if
it does not find exactly three: look at the turnaround and cut it by hand.
"""

import os
import sys

import numpy as np
from PIL import Image

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(os.path.dirname(HERE))
REFS = os.path.join(REPO, "art", "models", "refs")
VIEWS = ("front", "side", "back")
INK = 38          # how far from the background a pixel must be to count
GAP = 0.004       # a column is empty below this share of ink pixels
MARGIN = 0.06     # padding around the figure, of the square's side


def figure_mask(rgb):
    h, w, _ = rgb.shape
    border = np.concatenate([rgb[:8].reshape(-1, 3), rgb[-8:].reshape(-1, 3),
                             rgb[:, :8].reshape(-1, 3), rgb[:, -8:].reshape(-1, 3)])
    bg = np.median(border, axis=0)
    return np.abs(rgb.astype(np.int16) - bg).max(axis=2) > INK, bg


def runs(filled):
    out, start = [], None
    for i, f in enumerate(list(filled) + [False]):
        if f and start is None:
            start = i
        elif not f and start is not None:
            out.append((start, i))
            start = None
    return out


def split(path, name):
    img = Image.open(path).convert("RGB")
    rgb = np.asarray(img)
    mask, bg = figure_mask(rgb)
    cols = mask.mean(axis=0) > GAP
    spans = [r for r in runs(cols) if r[1] - r[0] > rgb.shape[1] * 0.06]
    assert len(spans) == 3, (f"{path}: found {len(spans)} figures, not 3 "
                             f"({spans}); cut it by hand")
    boxes = []
    for x0, x1 in spans:
        rows = np.where(mask[:, x0:x1].mean(axis=1) > 0.002)[0]
        boxes.append((x0, int(rows[0]), x1, int(rows[-1]) + 1))
    # One scale for all three: the tallest figure fills the square.
    tallest = max(b[3] - b[1] for b in boxes)
    widest = max(b[2] - b[0] for b in boxes)
    side = int(max(tallest, widest) / (1 - 2 * MARGIN))
    floor = int(side * (1 - MARGIN))
    colour = tuple(int(c) for c in bg)
    outs = []
    for view, (x0, y0, x1, y1) in zip(VIEWS, boxes):
        crop = img.crop((x0, y0, x1, y1))
        sq = Image.new("RGB", (side, side), colour)
        sq.paste(crop, ((side - (x1 - x0)) // 2, floor - (y1 - y0)))
        dst = os.path.join(REFS, f"{name}_{view}.png")
        sq.save(dst)
        outs.append(sq)
        print("wrote", dst, f"{side}x{side}")
    strip = Image.new("RGB", (side * 3, side), colour)
    for i, sq in enumerate(outs):
        strip.paste(sq, (i * side, 0))
    strip.thumbnail((1500, 500))
    strip.save(os.path.join(REFS, f"{name}_split.png"))


def main():
    for arg in sys.argv[1:]:
        if os.path.splitext(arg)[1]:
            path = arg
            name = os.path.basename(arg).replace("_turnaround.png", "")
        else:
            name = arg
            path = os.path.join(REFS, f"{name}_turnaround.png")
        split(path, name)


if __name__ == "__main__":
    main()
