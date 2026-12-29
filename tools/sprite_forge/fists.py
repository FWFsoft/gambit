#!/usr/bin/env python3
"""Where a boxer's fists are in every baked cell, so a punch's trail follows
the hand that threw it, the way it went, in all eight facings (SpellFx, Wade).

    <forge python> tools/sprite_forge/fists.py wade

Like shoulders.py it renders nothing: it poses the skeleton the bake uses, so
it takes seconds. build.py runs it for any hero already in the file.

Writes assets/sprites/actors/fists.txt, a line per clip:

    fists <Actor> <clip> lx,ly,lnear,rx,ry,rnear ...  one per direction x frame

x,y:   sheet pixels from the feet pivot to the middle of the left, then the
       right, fist (his left, not the camera's).
near:  1 when that fist is nearer the camera than his chest: its trail is
       drawn over him, else behind him.
"""

import importlib
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
sys.path.insert(0, os.path.join(HERE, "actors"))

import bpy  # noqa: E402

import forge  # noqa: E402
import shoulders  # noqa: E402

OUT = os.path.join(os.path.dirname(shoulders.OUT), "fists.txt")
# From the wrist joint to the knuckles, as a share of the forearm.
KNUCKLES = 0.35


def read():
    """{actor name: its lines}, as last written."""
    kept = {}
    if os.path.exists(OUT):
        for line in open(OUT).read().splitlines():
            kept.setdefault(line.split()[1], []).append(line)
    return kept


def fist(model, side):
    elbow = model.joints[f"elbow_{side}"].matrix_world.translation
    wrist = model.joints[f"wrist_{side}"].matrix_world.translation
    return wrist + (wrist - elbow) * KNUCKLES


def measure(mod):
    name = getattr(mod, "NAME", mod.__name__.capitalize())
    assert getattr(mod, "DIRECTIONS", 8) == 8, f"{name}: needs 8 directions"
    bpy.ops.wm.read_factory_settings(use_empty=True)
    model, base = mod.build()
    model.skins = []        # joints only: nothing is drawn
    pixel = forge.PIXEL_SIZE * getattr(mod, "PIXEL_SCALE", 1.0)
    clips = mod.clips()
    ours, sheet = {c.name: c.frames for c in clips}, shoulders.baked_frames(name)
    assert ours == sheet, f"{name}: clips are {ours}, his sheet has {sheet}"
    toward_camera = shoulders.TOWARD_CAMERA
    lines = []
    for clip in clips:
        cells = []
        poses = forge.clip_frames(clip, base, model, getattr(mod, "FOLLOW", None))
        for direction in range(8):
            for pose, offset, rot in poses:
                model.pose(pose, offset, rot, direction * 45.0)
                chest = model.joints["chest"].matrix_world.translation
                cell = []
                for side in "LR":
                    at = fist(model, side)
                    near = (at - chest).dot(toward_camera) > 0.0
                    cell.append(f"{at.x / pixel:.0f},"
                                f"{-at.dot(shoulders.SCREEN_UP) / pixel:.0f},"
                                f"{int(near)}")
                cells.append(",".join(cell))
        lines.append(f"fists {name} {clip.name} " + " ".join(cells))
    return lines


def update(modules):
    kept = read()
    for mod in modules:
        lines = measure(mod)
        kept[lines[0].split()[1]] = lines
        print(f"fists: {lines[0].split()[1]}, {len(lines)} clips")
    with open(OUT, "w") as out:
        for name in sorted(kept):
            out.write("\n".join(kept[name]) + "\n")


def main():
    wanted = sys.argv[1:] or [name.lower() for name in read()]
    update([importlib.import_module(a) for a in wanted])


if __name__ == "__main__":
    main()
