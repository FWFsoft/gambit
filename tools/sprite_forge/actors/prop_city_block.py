"""City blocks (Prop_city_block): the coalition city's buildings, baked from
Kenney's CC0 City Kit (Commercial) and City Kit (Suburban)
(art/models/scenery/kenney/). Were dark prisms with code-drawn windows.

The map's blocks (generate_planet.py, "The city") are grid-aligned lots of
three shapes, each 2 to 5 storeys tall:

    square  22 x 22 tiles (14 m x 14 m)
    long_x  9-10 x 22 tiles: narrow along the tile x axis, long along y
    long_y  22 x 9-10 tiles: the same lot turned

Each frame is one lot filled with one to four buildings, laid out on the
lot's own grid so walls line up with the tile diamond. The sheet holds 27
frames: shape * 9 + tier * 3 + pick, where tier is 0 for up to 3 storeys,
1 for 4 and 2 for 5 (ArenaWorld.cpp, drawCityArt). Taller buildings stand
at the back of a lot, lower ones in front, so the street side stays open.

Scale: Kenney's kits are 8 m to the unit (a door is 0.28 units, 2.2 m;
a storey 0.4 units, 3.2 m), so a hero is a door high, as before. A model
is scaled to fit its spot, at most 1.25 times up (doors 2.75 m).

Only direction 0 is baked: a prop slot draws nothing else.
"""
import math
import os

from forge import Clip, Key, Model
from kade_mirror import attach_prop
from _prop_set import REPO

NAME = "Prop_city_block"
STYLE = "ink"
DIRECTIONS = 1
PIXEL_SCALE = 2.0     # chunkier pixels: a 14 m lot is 940 px across at 1x
CELL = (1520, 1800, 1440)
S_MAX = 1.25          # a building may grow this much to fill its spot

U = 8.0               # metres per Kenney unit
GAP = 0.6             # metres kept clear between buildings and to the kerb

C = "scenery/kenney/city_commercial"
S = "scenery/kenney/city_suburban"
# Model extents in Kenney units: (x = width, y = depth, z = height), from
# their bounding boxes. The front (doors, shopfront) faces -y.
SIZE = {
    "building-a": (0.88, 0.94, 1.29), "building-b": (0.97, 0.94, 1.29),
    "building-c": (0.88, 1.09, 0.89), "building-d": (0.84, 0.90, 1.29),
    "building-e": (1.64, 1.01, 0.89), "building-f": (0.84, 1.03, 1.69),
    "building-g": (0.97, 0.92, 1.69), "building-h": (0.88, 1.01, 1.29),
    "building-i": (1.24, 1.30, 1.68), "building-j": (2.08, 1.34, 1.69),
    "building-k": (2.08, 0.94, 1.47), "building-l": (1.37, 1.40, 2.27),
    "building-m": (1.24, 1.24, 3.15), "building-n": (2.32, 1.82, 2.48),
    "building-skyscraper-a": (1.36, 1.36, 2.88),
    "building-skyscraper-e": (1.29, 1.24, 4.08),
    "building-type-b": (1.83, 1.14, 1.14),
    "building-type-d": (1.76, 1.03, 1.24), "building-type-f": (1.43, 1.41, 1.14),
    "building-type-n": (1.78, 1.38, 1.14), "building-type-t": (1.31, 1.41, 1.16),
}

# The map's ground is drawn 1.5 times larger than the forge's camera sees
# it: a tile is 64 world units wide for a 0.65 m edge, where the forge's
# 30 degree camera would make it 43 px. So a lot is laid out 1.5 times its
# map size here, and it lands on the map's tile diamond.
G = 1.5
LOT = 22 * 0.6505 * G     # a 14.3 m lot on the map
NARROW = 9.5 * 0.6505 * G  # 6.2 m


def _path(key):
    kit = S if key.startswith("building-type") else C
    return f"{kit}/{key}.glb"


# Layouts are written for the square lot and for the long lot narrow along
# x (front toward +x, the street on its long side). Each building is
# (model, centre x, centre y, cell x, cell y, front) in metres on the lot's
# grid, origin at the lot's centre; +x and +y run toward the camera.
# front "x" or "y": which way its doors face. A cell is the room it may
# fill; it is scaled down to fit.
h = LOT / 2
q = LOT / 4
SQUARE = [
    # tier 0: up to 3 storeys
    [("building-type-n", 0, 0, LOT, LOT, "y")],
    [("building-a", -q, -q, h, h, "x"), ("building-h", q, -q, h, h, "x"),
     ("building-d", -q, q, h, h, "y"), ("building-c", q, q, h, h, "y")],
    [("building-type-b", 0, -q * 0.6, LOT, h * 1.3, "y"),
     ("building-e", 0, q * 1.3, LOT, h * 0.7, "y")],
    # tier 1: 4 storeys
    [("building-g", -q, -q, h, h, "x"), ("building-f", q, -q, h, h, "x"),
     ("building-b", -q, q, h, h, "y"), ("building-h", q, q, h, h, "y")],
    [("building-j", 0, -q, LOT, h, "y"), ("building-k", 0, q, LOT, h, "y")],
    [("building-i", -q * 0.5, -q * 0.5, h * 1.5, h * 1.5, "x"),
     ("building-c", q * 1.4, q * 1.4, h * 0.6, h * 0.6, "y")],
    # tier 2: 5 storeys
    [("building-n", 0, 0, LOT, LOT, "y")],
    [("building-l", -q * 0.5, -q * 0.5, h * 1.5, h * 1.5, "y"),
     ("building-e", q * 1.4, 0, h * 0.6, LOT, "x")],
    [("building-skyscraper-a", -q, -q, h * 1.15, h * 1.15, "y"),
     ("building-a", q, -q, h, h, "x"), ("building-c", 0, q, LOT, h, "y")],
]
n = NARROW
L4 = LOT / 4
LONG = [
    # tier 0
    [("building-k", 0, 0, n, LOT, "x")],
    [("building-a", 0, -L4, n, LOT / 2, "x"), ("building-c", 0, L4, n, LOT / 2, "x")],
    [("building-h", 0, -L4, n, LOT / 2, "x"), ("building-c", 0, L4, n, LOT / 2, "x")],
    # tier 1
    [("building-f", 0, -L4, n, LOT / 2, "x"), ("building-g", 0, L4, n, LOT / 2, "x")],
    [("building-h", 0, -L4, n, LOT / 2, "x"), ("building-g", 0, L4, n, LOT / 2, "x")],
    [("building-d", 0, -L4, n, LOT / 2, "x"), ("building-f", 0, L4, n, LOT / 2, "x")],
    # tier 2
    [("building-skyscraper-a", 0, -L4, n, LOT / 2, "x"),
     ("building-c", 0, L4, n, LOT / 2, "x")],
    [("building-m", 0, -L4, n, LOT / 2, "x"), ("building-a", 0, L4, n, LOT / 2, "x")],
    [("building-skyscraper-e", 0, -L4, n, LOT / 2, "x"),
     ("building-b", 0, L4, n, LOT / 2, "x")],
]


def _turn(layout):
    """The long lot turned: narrow along y instead of x."""
    return [[(k, y, x, cy, cx, "y" if f == "x" else "x")
             for (k, x, y, cx, cy, f) in frame] for frame in layout]


FRAMES = SQUARE + LONG + _turn(LONG)

# Lot grid to Blender: the camera looks along +y, so the tile x axis (right
# and down on screen) is (1, -1)/sqrt2 and tile y (left and down) (-1, -1)/sqrt2.
R = math.sqrt(0.5)


def _place(key, x, y, cx, cy, front):
    w, d, z = SIZE[key]
    # front "x": yaw +45 turns the model's -y (its doors) toward tile +x, so
    # its width runs along tile y. front "y": yaw -45, width along tile x.
    along_x, along_y = (d, w) if front == "x" else (w, d)
    s = min(S_MAX, (cx - GAP) / (along_x * U), (cy - GAP) / (along_y * U))
    yaw = 45.0 if front == "x" else -45.0
    pos = (R * (x - y), -R * (x + y), 0.0)
    return z * U * s, yaw, pos


PARTS = []   # (frame, key, height m, yaw, position)
for f, frame in enumerate(FRAMES):
    for b in frame:
        PARTS.append((f, b[0]) + _place(*b))


def build():
    model = Model(NAME)
    for i, (f, key, height, yaw, pos) in enumerate(PARTS):
        joint = f"b{i}"
        model.joint(joint, None, pos)
        attach_prop(model, os.path.join(REPO, "art", "models", _path(key)), joint,
                    height, material=joint)
    return model, _pose(0)


def _pose(frame):
    return {f"b{i}": (0, 0, yaw) + ((1, 1, 1) if f == frame else (0, 0, 0))
            for i, (f, _, _, yaw, _) in enumerate(PARTS)}


def clips():
    n = len(FRAMES)
    keys = [Key(f / n, _pose(f), (0, 0, 0)) for f in range(n)]
    keys.append(Key(1.0, keys[-1].pose, (0, 0, 0)))
    return [Clip("idle", n, 1, True, keys)]


# The city is dark and quiet (ART_DIRECTION.md): Kenney's white walls are
# pulled well down and cooled; its pale blue windows keep more light so the
# blocks still read as lived in.
CITY_VALUE = 0.42
CITY_SATURATION = 0.55
CITY_TINT = (0.86, 0.92, 1.10)


def GRADE(png_path):
    import numpy as np
    from PIL import Image
    im = Image.open(png_path).convert("RGBA")
    a = np.asarray(im).astype(np.float32)
    rgb, alpha = a[..., :3] / 255.0, a[..., 3:]
    grey = (rgb * np.array([0.299, 0.587, 0.114])).sum(-1, keepdims=True)
    # Windows: bluish and lighter than the walls around them.
    blue = np.clip((rgb[..., 2:3] - rgb[..., 0:1]) * 6.0, 0, 1) * (grey > 0.35)
    rgb = grey + (rgb - grey) * CITY_SATURATION
    rgb = rgb * CITY_VALUE * np.array(CITY_TINT) * (1.0 + 0.6 * blue)
    out = np.concatenate([np.clip(rgb, 0, 1) * 255.0, alpha], -1)
    Image.fromarray(out.astype(np.uint8), "RGBA").save(png_path)
