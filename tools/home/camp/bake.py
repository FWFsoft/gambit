"""Bakes the camp into the pictures the game draws (assets/home/).

    sky.jpg         the backdrop, on its own so it can drift with the mouse
    near_low.jpg    the camp with the fire low, over black
    near_high.jpg   the same with the fire high; the game mixes the two
    near_alpha.png  how much of the backdrop the camp covers
    seats_low.jpg, seats_high.jpg   the part of the camp with the empty seats
    fire.png        the flame, FIRE_COLS x FIRE_ROWS drawings
    stones.png      the fire's ring of stones, which hides what is behind it
    camp.txt        where everything is, in a 1920 x 1080 picture
"""

import concurrent.futures
import json

import numpy as np
from PIL import Image
from scipy import ndimage

import paint
from ink import load
from places import OUT, WORK

LOW, HIGH = 0.60, 1.30          # the fire's strength in the two pictures
FIRE_COLS, FIRE_ROWS = 6, 4
QUALITY = 90
# The part of the picture with the four seats: left, top, right, bottom.
SEATS = (580, 640, 1840, 960)
STONES = (1050, 810, 1450, 950)


def picture(a):
    return Image.fromarray((np.clip(a, 0, 1) * 255 + 0.5).astype("u1"))


def flames(scale):
    n = FIRE_COLS * FIRE_ROWS
    return [paint.flame(scale, i / n) for i in range(n)]


def front_mask(depth, marks):
    """The flame's cell, 0 where the stones in front of it hide it."""
    s = depth.shape[0] / 1080
    fx, fy, fz = marks["fire"]
    side, up, down = paint.FLAME
    y0, x0 = int((fy + 6 - up) * s), int((fx - side) * s)
    cell = depth[y0:y0 + int((up + down) * s), x0:x0 + int(2 * side * s)]
    return (cell >= fz - 0.40).astype("f4"), (y0, x0)


def stones(ids, marks, s):
    """The ring of stones with its pen line, soft at the edge."""
    ring = np.isin(np.rint(ids), marks["ring"])
    ring = ndimage.binary_dilation(ring, iterations=round(2.5 * s))
    return ndimage.gaussian_filter(ring.astype("f4"), 0.5 * s)


def main():
    OUT.mkdir(parents=True, exist_ok=True)
    marks = json.load(open(WORK / "bare.json"))
    bare, full = load(str(WORK / "bare.exr")), load(str(WORK / "full.exr"))
    h, w = bare["Depth"].shape
    s = h / 1080
    back = Image.open(WORK / "backdrop.png").convert("RGB")
    back = np.asarray(back.resize((w, h), Image.LANCZOS)).astype("f4") / 255

    frames = flames(s)
    hidden, (y0, x0) = front_mask(bare["Depth"], marks)
    fh, fw = hidden.shape
    sheet = np.zeros((fh * FIRE_ROWS, fw * FIRE_COLS, 4), "f4")
    mean = np.zeros((h, w), "f4")
    for i, (colour, alpha) in enumerate(frames):
        r, c = divmod(i, FIRE_COLS)
        cell = sheet[r * fh:(r + 1) * fh, c * fw:(c + 1) * fw]
        cell[..., :3], cell[..., 3] = colour, alpha * hidden
        mean[y0:y0 + fh, x0:x0 + fw] += alpha * hidden / len(frames)
    picture(sheet).save(OUT / "fire.png")

    full_marks = json.load(open(WORK / "full.json"))

    def one(job):
        kind, name, gain = job
        seated = kind == "seats"
        whole, sky, cover = paint.paint(full if seated else bare,
                                        full_marks if seated else marks,
                                        back, gain, mean)
        near = picture(whole - sky * (1 - cover[..., None]))
        if seated:
            near = near.crop([int(v * s) for v in SEATS])
        near.save(OUT / f"{kind}_{name}.jpg", quality=QUALITY)
        if (kind, name) == ("near", "high"):
            picture(sky).save(OUT / "sky.jpg", quality=QUALITY)
            picture(cover).convert("RGB").save(OUT / "near_alpha.png")

    jobs = [(kind, name, gain) for kind in ("near", "seats")
            for name, gain in (("low", LOW), ("high", HIGH))]
    with concurrent.futures.ThreadPoolExecutor(4) as pool:
        list(pool.map(one, jobs))

    ring = stones(bare["Object Index"], marks, s)
    picture(ring).crop([int(v * s) for v in STONES]).convert("RGB").save(
        OUT / "stones.png")

    fx, fy, _ = marks["fire"]
    side, up, down = paint.FLAME
    with open(OUT / "camp.txt", "w") as f:
        f.write("# Written by tools/home/camp/bake.py. Places are in a 1920 x 1080 picture.\n")
        f.write(f"fire {fx - side:.1f} {fy + 6 - up:.1f} {2 * side} {up + down}"
                f" {FIRE_COLS} {FIRE_ROWS}\n")
        f.write("seats " + " ".join(str(v) for v in SEATS) + "\n")
        f.write("stones " + " ".join(str(v) for v in STONES) + "\n")
        for role, (ground, metre) in marks["spots"].items():
            f.write(f"spot {role} {ground[0]:.1f} {ground[1]:.1f}"
                    f" {ground[1] - metre[1]:.1f}\n")
        for x, y, z in marks["bulbs"]:
            f.write(f"bulb {x:.1f} {y:.1f} {105 / z:.1f}\n")


if __name__ == "__main__":
    main()
