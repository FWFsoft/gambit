"""ValthorRelic: his iron epaulettes, off his body.

The game draws this sheet over whoever is wearing the relic: Valthor, or the
ally he makes Regent (ArenaView::drawWornRelic). The pivot is the middle of
the wearer's shoulders, not their feet; where that is in every cell of every
hero comes from shoulders.py.

One still frame in 16 facings: `worn` holds the usual eight, `worn_half` the
ones halfway between, because chests turn further than sprites do. A plain
head and torso stand inside it and are cut out of the picture, so the back
of the collar passes behind the wearer's head.
"""

import os

import numpy as np
from PIL import Image

from forge import Clip, Key, Model
import _hero as h
from nyx import attach_prop
import valthor

NAME = "ValthorRelic"
MODEL = "art/models/ValthorRelic.glb"
HEIGHT = 0.76              # horn tips to rod ends; the splash's is nearer 0.55,
                           # which is lost at game size
ON_SHOULDERS = (0.0, -0.02, 0.06)   # the model's centre from the pivot
STYLE = "ink"
RIM = valthor.RIM
PIXEL_SCALE = 0.75         # finer than the cast: the face is the point of it
CELL = (84, 84, 46)

# The blue lights in the fanged face, measured off the model's texture, as
# fractions of HEIGHT from its centre: (centre, size). Drawn larger than they
# are and lit, so the face still looks back at you from across the room.
LIGHTS = [((0.09, -0.31, -0.13), (0.12, 0.08, 0.065)),
          ((-0.09, -0.31, -0.13), (0.12, 0.08, 0.065)),
          ((0.0, -0.27, -0.31), (0.10, 0.08, 0.13))]


def build():
    m = Model(NAME)
    m.joint("mount", None, (0.0, 0.0, 0.0))
    attach_prop(m, os.path.join(h.REPO, MODEL), "mount", HEIGHT, ON_SHOULDERS,
                material="relic")
    m.material("void", (84, 150, 255), glow=True)
    for centre, size in LIGHTS:
        at = [o + c * HEIGHT for o, c in zip(ON_SHOULDERS, centre)]
        m.blob("mount", "void", at, [s * HEIGHT for s in size])
    m.material("wearer", (0, 0, 0))
    m.materials["wearer"].holdout = True
    m.blob("mount", "wearer", (0, -0.03, 0.27), (0.25, 0.28, 0.32), segments=18)
    # Taller than a head: side on, the far horn's tip alone would sit on top
    # of it like a pointed hat.
    m.blob("mount", "wearer", (0, 0.0, 0.54), (0.28, 0.28, 0.52), segments=14)
    m.blob("mount", "wearer", (0, 0.0, 0.08), (0.16, 0.16, 0.24), segments=14)
    m.blob("mount", "wearer", (0, 0.0, -0.22), (0.46, 0.27, 0.62), segments=18)
    return m, {"mount": (0, 0, 0)}


def clips():
    def still(name, turn):
        pose = {"mount": (0, 0, turn)}
        return Clip(name, 1, 1, True, [Key(0.0, pose), Key(1.0, pose)])
    return [still("worn", 0.0), still("worn_half", 22.5)]


IRON = (0.80, 0.68, 0.60)   # the game lifts characters off the dark floor, which
                            # turned the model's grey to silver


def GRADE(path):
    """Dark, warm iron like the splash's; the blue lights stay as they are."""
    art = np.array(Image.open(path).convert("RGBA")).astype(np.float32)
    lit = art[..., 2] > art[..., 0] * 1.35 + 20
    art[..., :3] = np.where(lit[..., None], art[..., :3], art[..., :3] * IRON)
    Image.fromarray(art.round().astype(np.uint8), "RGBA").save(path)
