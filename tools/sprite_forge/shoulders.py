#!/usr/bin/env python3
"""Where each hero's shoulders are in every baked cell, so the game can put a
worn piece on anyone (Valthor's relic on the ally he makes Regent).

    <forge python> tools/sprite_forge/shoulders.py           # everyone in the file
    <forge python> tools/sprite_forge/shoulders.py wade mina # these, added to it

No rendering: it poses the same skeletons the bake does, so a whole cast takes
seconds. build.py runs it for any hero already in the file, so a rebake keeps
the two in step.

Writes assets/sprites/actors/shoulders.txt:

    shoulders <Actor> <width>
    worn <Actor> <clip> x,y,turn,roll ...     one per direction x frame

width: shoulder joint to shoulder joint, in world units, at rest.
x,y:   sheet pixels from the feet pivot to the middle of the shoulders.
turn:  which way the chest faces, in 16ths clockwise from the camera.
roll:  degrees the chest leans on the screen, clockwise.
"""

import importlib
import math
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
sys.path.insert(0, os.path.join(HERE, "actors"))

import bpy  # noqa: E402
from mathutils import Vector  # noqa: E402

import forge  # noqa: E402

REPO = os.path.dirname(os.path.dirname(HERE))
OUT = os.path.join(REPO, "assets", "sprites", "actors", "shoulders.txt")
TURNS = 16

_EL = math.radians(forge.CAMERA_ELEVATION_DEG)
SCREEN_UP = Vector((0.0, math.sin(_EL), math.cos(_EL)))
TOWARD_CAMERA = Vector((0.0, -math.cos(_EL), math.sin(_EL)))


def read():
    """{actor name: its lines}, as last written."""
    kept = {}
    if os.path.exists(OUT):
        for line in open(OUT).read().splitlines():
            kept.setdefault(line.split()[1], []).append(line)
    return kept


def baked_frames(name):
    """{clip: frames} of the actor's sheet, from the manifest."""
    manifest = os.path.join(os.path.dirname(OUT), "manifest.txt")
    rows = [line.split() for line in open(manifest)]
    return {r[2]: int(r[4]) for r in rows if r[0] == "anim" and r[1] == name}


def measure(mod):
    """The lines for one actor module."""
    name = getattr(mod, "NAME", mod.__name__.capitalize())
    assert getattr(mod, "DIRECTIONS", 8) == 8, f"{name}: needs 8 directions"
    bpy.ops.wm.read_factory_settings(use_empty=True)
    model, base = mod.build()
    model.skins = []        # joints only: nothing is drawn
    pixel = forge.PIXEL_SIZE * getattr(mod, "PIXEL_SCALE", 1.0)
    left, right = model.joints["shoulder_L"], model.joints["shoulder_R"]
    chest = model.joints["chest"]
    width = math.dist(model.rest_world("shoulder_L"),
                      model.rest_world("shoulder_R"))
    lines = [f"shoulders {name} {width:.3f}"]
    clips = mod.clips()
    # The sheet and the code can drift apart (Volgore's is baked with
    # VOLGORE_MOCAP=1); shoulders for other poses would float beside him.
    ours, sheet = {c.name: c.frames for c in clips}, baked_frames(name)
    assert ours == sheet, f"{name}: clips are {ours}, his sheet has {sheet}"
    for clip in clips:
        cells = []
        poses = forge.clip_frames(clip, base, model, getattr(mod, "FOLLOW", None))
        for direction in range(8):
            for pose, offset, rot in poses:
                model.pose(pose, offset, rot, direction * 45.0)
                mid = (left.matrix_world.translation +
                       right.matrix_world.translation) * 0.5
                turned = chest.matrix_world.to_3x3()
                side = turned @ Vector((1, 0, 0))
                up = turned @ Vector((0, 0, 1))
                turn = round(math.atan2(side.y, side.x) / (2 * math.pi) * TURNS) % TURNS
                roll = math.degrees(math.atan2(up.x, up.dot(SCREEN_UP)))
                cells.append(f"{mid.x / pixel:.0f},{-mid.dot(SCREEN_UP) / pixel:.0f},"
                             f"{turn},{roll:.0f}")
        lines.append(f"worn {name} {clip.name} " + " ".join(cells))
    return lines


def update(modules):
    kept = read()
    for mod in modules:
        lines = measure(mod)
        kept[lines[0].split()[1]] = lines
        print(f"shoulders: {lines[0].split()[1]}, {len(lines) - 1} clips")
    with open(OUT, "w") as out:
        for name in sorted(kept):
            out.write("\n".join(kept[name]) + "\n")


def main():
    wanted = sys.argv[1:] or [name.lower() for name in read()]
    if "volgore" in wanted:
        os.environ.setdefault("VOLGORE_MOCAP", "1")
    update([importlib.import_module(a) for a in wanted])


if __name__ == "__main__":
    main()
