#!/usr/bin/env python3
"""One picture of many frames, numbered, to read a move at a glance.

    sheet.py <capture folder> <first> <last> <step> <out.png> [x0,y0,x1,y1] [columns]
"""
import sys

from PIL import Image, ImageDraw

folder, first, last, step, out = sys.argv[1], *map(int, sys.argv[2:5]), sys.argv[5]
box = tuple(map(int, (sys.argv[6] if len(sys.argv) > 6 else "440,170,860,460").split(",")))
cols = int(sys.argv[7]) if len(sys.argv) > 7 else 6
cells = []
for i in range(first, last, step):
    im = Image.open(f"{folder}/test_output/rec_{i:05d}.png").convert("RGB").crop(box)
    im = im.resize((400, im.height * 400 // im.width))
    ImageDraw.Draw(im).text((4, 4), str(i), fill="white")
    cells.append(im)
h = cells[0].height
sheet = Image.new("RGB", (cols * 400, h * -(-len(cells) // cols)))
for k, im in enumerate(cells):
    sheet.paste(im, (k % cols * 400, k // cols * h))
sheet.save(out)
