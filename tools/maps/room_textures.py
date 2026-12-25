#!/usr/bin/env python3
"""STUDY ONLY: draws the textures the rooms study uses, from code (no spend).

    tools/sprite_forge/.venv/bin/python tools/maps/room_textures.py

Writes assets/look_study/{wall_temple,wall_vault,scrawl,egg}.png. Walls are
8 m wide (they tile sideways) and 4.6 m tall, bottom edge on the floor.
"""
import math
import random
from pathlib import Path

import numpy as np
from PIL import Image, ImageChops, ImageDraw, ImageFilter

OUT = Path(__file__).resolve().parents[2] / "assets" / "look_study"
W, H = 1024, 589                       # 128 px a metre
PX = 128


def noise(w, h, cell, seed, octaves=4):
    """Tiling value noise, 0..1."""
    rng = np.random.default_rng(seed)
    out, total = np.zeros((h, w)), 0
    for o in range(octaves):
        n = max(2, int(w / cell * 2 ** o))
        m = max(2, int(h / cell * 2 ** o))
        g = rng.random((m + 1, n))
        g = np.concatenate([g, g[:, :1]], 1)
        im = Image.fromarray((g * 255).astype(np.uint8)).resize((w, h), Image.BICUBIC)
        out += np.asarray(im) / 255 * 0.5 ** o
        total += 0.5 ** o
    return out / total


def bevel(mask_img, depth):
    """Light from the upper left on the edges of a mask of raised stone."""
    m = np.asarray(mask_img.filter(ImageFilter.GaussianBlur(depth)), float) / 255
    gy, gx = np.gradient(m)
    return (gx + gy) * depth * 2.2


def compose(base, tone, light, ink, rough, name):
    col = np.array(base, float)[None, None, :] * tone[..., None]
    col = col * (0.72 + 0.56 * rough[..., None]) * (1 + light[..., None])
    col = col * (1 - ink[..., None]) + np.array((9, 8, 11)) * ink[..., None]
    # Grime and shadow gather at the foot; the top falls into the dark.
    y = np.linspace(1, 0, H)[:, None]           # 0 at the floor
    grade = np.clip(0.55 + y * 3.2, 0, 1) * np.clip(1.25 - y * 0.75, 0.3, 1)
    col *= grade[..., None]
    Image.fromarray(np.clip(col, 0, 255).astype(np.uint8)).convert("RGBA").save(OUT / name)


def wrap_poly(d, pts, **kw):
    for dx in (-W, 0, W):
        d.polygon([(x + dx, y) for x, y in pts], **kw)


def fret(d, x, y, s, flip):
    """A stepped fret: stairs meeting a square spiral, cut as a groove."""
    k = -1 if flip else 1
    p = [(0, 6), (1, 6), (1, 5), (2, 5), (2, 4), (3, 4), (3, 3), (4, 3), (4, 0),
         (8, 0), (8, 5), (6, 5), (6, 2)]
    d.line([(x + (4 + k * (a - 4)) * s, y + b * s) for a, b in p], fill=255, width=9, joint="curve")


def temple():
    rng = random.Random(3)
    stone, groove = Image.new("L", (W, H), 0), Image.new("L", (W, H), 0)
    tone = np.ones((H, W))
    d, g = ImageDraw.Draw(stone), ImageDraw.Draw(groove)
    # Courses from the floor up: a tall plinth, blocks, the carved band, blocks.
    courses = [("block", 74, 4), ("block", 52, 6), ("block", 52, 7), ("band", 92, 1),
               ("block", 50, 7), ("block", 50, 6), ("block", 62, 7), ("block", 90, 5), ("block", 70, 6)]
    y = H
    for i, (kind, tall, n) in enumerate(courses):
        top = y - tall
        if kind == "band":
            d.rectangle((0, top + 4, W, y - 4), fill=255)
            for k in range(8):
                fret(g, k * 128 + 26, top + 21, 9, k % 2)
        else:
            xs = [0]
            while len(xs) < n:
                xs.append(xs[-1] + W / n * rng.uniform(.8, 1.2))
            xs = [x * W / (xs[-1] + W / n) + (i % 2) * 47 for x in xs]
            for a, b in zip(xs, xs[1:] + [xs[0] + W]):
                j = lambda: rng.uniform(-3, 3)
                pts = [(a + 3 + j(), top + 3 + j()), (b - 3 + j(), top + 3 + j()),
                       (b - 3 + j(), y - 3 + j()), (a + 3 + j(), y - 3 + j())]
                if rng.random() < .3:            # a chipped corner
                    pts[1:2] = [(b - 20, top + 3), (b - 4, top + 17)]
                wrap_poly(d, pts, fill=255)
                k = rng.uniform(.74, 1.12)
                m = Image.new("L", (W, H), 0)
                wrap_poly(ImageDraw.Draw(m), pts, fill=255)
                tone = np.where(np.asarray(m) > 0, k, tone)
        y = top
    rough = noise(W, H, 90, 1, 5)
    light = bevel(stone, 4) * 1.1 - bevel(groove, 3) * 1.4
    ink = np.maximum(1 - np.asarray(stone) / 255.0, np.asarray(groove.filter(ImageFilter.GaussianBlur(1.2))) / 255 * .85)
    crack = np.abs(noise(W, H, 210, 9, 4) - .5)
    ink = np.maximum(ink, (crack < .004) * .8)
    compose((168, 154, 128), tone, light, np.clip(ink * .93, 0, 1), rough, "wall_temple.png")


def vault():
    rng = random.Random(8)
    # Big many-sided basalt blocks fitted without mortar: nearest-point cells.
    pts = [(rng.uniform(0, W), rng.uniform(0, H)) for _ in range(46)]
    yy, xx = np.mgrid[0:H, 0:W]
    wx = xx + (noise(W, H, 160, 4, 3) - .5) * 46
    wy = yy + (noise(W, H, 160, 5, 3) - .5) * 46
    best, second = np.full((H, W), 1e9), np.full((H, W), 1e9)
    own = np.zeros((H, W), int)
    for i, (a, b) in enumerate(pts):
        dx = np.abs(wx - a)
        dx = np.minimum(dx, np.abs(W - dx))
        dist = np.maximum(dx * .92, np.abs(wy - b) * 1.25) + .35 * np.hypot(dx, wy - b)
        closer = dist < best
        second = np.where(closer, best, np.minimum(second, dist))
        own = np.where(closer, i, own)
        best = np.where(closer, dist, best)
    edge = second - best
    stone = Image.fromarray(((edge > 5) * 255).astype(np.uint8))
    tones = np.array([rng.uniform(.66, 1.2) for _ in pts])[own]
    ink = np.clip(1 - edge / 7, 0, 1)
    compose((94, 82, 94), tones, bevel(stone, 4) * 1.2, ink * .95, noise(W, H, 70, 6, 5), "wall_vault.png")


def scrawl():
    """Four pictures daubed by hand: the chained one, the kneeling, the feeding
    line, the broken chain. Pictures, not words."""
    size = 384
    sheet = Image.new("RGBA", (size * 4, size))
    rng = random.Random(21)

    def stroke(d, pts, w):
        for (a, b), (c, e) in zip(pts, pts[1:]):
            n = max(2, int(math.hypot(c - a, e - b) / 3))
            for k in range(n + 1):
                t = k / n
                r = w * rng.uniform(.6, 1.05) / 2
                x, y = a + (c - a) * t + rng.uniform(-1.6, 1.6), b + (e - b) * t + rng.uniform(-1.6, 1.6)
                d.ellipse((x - r, y - r, x + r, y + r), fill=255)

    def giant(d, cx, cy, k, arms):
        stroke(d, [(cx, cy - 60 * k), (cx, cy + 40 * k)], 30 * k)
        for s in (-1, 1):
            stroke(d, [(cx, cy - 45 * k), (cx + s * 55 * k, cy - (75 if arms else 20) * k), (cx + s * 78 * k, cy - (130 if arms else 5) * k)], 15 * k)
            stroke(d, [(cx, cy + 40 * k), (cx + s * 30 * k, cy + 100 * k)], 17 * k)
            stroke(d, [(cx + s * 10 * k, cy - 95 * k), (cx + s * 34 * k, cy - 128 * k), (cx + s * 22 * k, cy - 155 * k)], 10 * k)
        stroke(d, [(cx - 14 * k, cy - 85 * k), (cx + 14 * k, cy - 85 * k)], 34 * k)

    def small(d, x, y, bow):
        stroke(d, [(x, y), (x + bow * 16, y - 26)], 11)
        stroke(d, [(x + bow * 22, y - 34), (x + bow * 24, y - 36)], 13)
        stroke(d, [(x, y), (x + bow * 20, y + 3)], 8)

    def chain(d, a, b, n=9):
        for k in range(n):
            t = (k + .5) / n
            x, y = a[0] + (b[0] - a[0]) * t, a[1] + (b[1] - a[1]) * t
            d.ellipse((x - 8, y - 6, x + 8, y + 6), outline=255, width=4)

    for i in range(4):
        m = Image.new("L", (size, size), 0)
        d = ImageDraw.Draw(m)
        if i == 0:
            giant(d, 192, 205, 1.0, True)
            for c in ((20, 40), (364, 40), (20, 330), (364, 330)):
                chain(d, (192 + (c[0] - 192) * .34, 200 + (c[1] - 200) * .34), c)
        elif i == 1:
            for r in (52, 74):
                stroke(d, [(192 + r * math.cos(a / 14 * math.tau), 120 + r * math.sin(a / 14 * math.tau)) for a in range(15)], 9)
            for a in range(12):
                q = a / 12 * math.tau
                stroke(d, [(192 + 88 * math.cos(q), 120 + 88 * math.sin(q)), (192 + 112 * math.cos(q), 120 + 112 * math.sin(q))], 8)
            for k in range(7):
                small(d, 48 + k * 48, 320 + rng.uniform(-8, 8), 1 if k < 3 else -1)
        elif i == 2:
            giant(d, 300, 200, .8, False)
            for k in range(5):
                small(d, 30 + k * 42, 285 - k * 5, 1)
            chain(d, (30, 268), (250, 210), 14)
        else:
            giant(d, 192, 215, 1.0, True)
            for s in (-1, 1):
                chain(d, (192 + s * 90, 80), (192 + s * 165, 190), 5)
            for a in range(9):
                q = math.pi + a / 8 * math.pi
                stroke(d, [(192 + 150 * math.cos(q), 170 + 140 * math.sin(q)), (192 + 180 * math.cos(q), 170 + 168 * math.sin(q))], 9)
        # Runs of paint, then worn away where the stone is rough.
        a = np.asarray(m, float)
        for _ in range(16):
            x = rng.randrange(30, size - 30)
            ys = np.nonzero(a[:, x])[0]
            if len(ys):
                y0 = int(ys.max())
                a[y0:min(size, y0 + rng.randrange(20, 80)), x - 2:x + 2] = 200
        a *= np.clip((noise(size, size, 40, 40 + i, 4) - .33) * 6, .15, 1)
        im = np.zeros((size, size, 4), np.uint8)
        im[..., 0], im[..., 1], im[..., 2] = 150, 38, 26
        im[..., 3] = np.clip(np.asarray(Image.fromarray(a.astype(np.uint8)).filter(ImageFilter.GaussianBlur(.8)), float), 0, 235)
        sheet.paste(Image.fromarray(im), (i * size, 0))
    sheet.save(OUT / "scrawl.png")


def egg():
    """Four of the queen's old eggs: leathery and dark. The live ones glow."""
    w, h = 192, 240
    sheet = Image.new("RGBA", (w * 4, h))
    for i in range(4):
        yy, xx = np.mgrid[0:h, 0:w]
        cx, cy = w / 2, h * .54
        ry = np.where(yy < cy, h * .47, h * .40)
        nx, ny = (xx - cx) / (w * .42), (yy - cy) / ry
        r = np.hypot(nx, ny)
        nz = np.sqrt(np.clip(1 - r * r, 0, 1))
        lum = np.clip(-.5 * nx - .62 * ny + .5 * nz, 0, 1)
        vein = np.abs(noise(w, h, 60, 70 + i, 3) - .5)
        skin = .7 + .5 * noise(w, h, 26, 90 + i, 3)
        shade = np.where(lum > .46, 1.0, np.where(lum > .2, .62, .3)) * .7 + lum * .4
        col = np.array((140, 146, 104))[None, None] * (shade * skin)[..., None]
        col = np.where((vein < .018)[..., None], col * .45, col)
        rim = (nx > .35) & (r > .8) & (r < .93)                  # bounce light
        col = np.where(rim[..., None], col + np.array((22, 52, 34)), col)
        if i == 3:                                                 # hatched: a torn top
            tear = ny < -.35 + .22 * np.abs(((xx / 20) % 2) - 1)
            col = np.where(tear[..., None], np.array((16, 18, 15)), col)
        col = np.where((r > .93)[..., None], np.array((8, 9, 10)), col)
        a = np.clip((1.0 - r) * 60, 0, 1) * 255
        im = np.dstack([np.clip(col, 0, 255), a]).astype(np.uint8)
        sheet.paste(Image.fromarray(im, "RGBA"), (i * w, 0))
    sheet.save(OUT / "egg.png")


if __name__ == "__main__":
    temple()
    vault()
    scrawl()
    egg()
