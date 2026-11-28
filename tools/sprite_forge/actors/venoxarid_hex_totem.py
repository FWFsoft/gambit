"""Venoxarid hex totem: a curse you can clean. Body is
art/models/VenoxaridHexTotem.glb (Meshy, cut down with shrink.py to
15,000 triangles).

Shape brief: a gang shrine on a rubble cairn: a pole of riveted rust-iron
bands round a glowing acid-green core, crowned with curved horns and
spikes, hung with chains, two glowing canisters and the gang's glyph on a
purple banner. Narrow and tall, 0.9x a hero: it reads as an object, not a
creature, from every side.

A static prop: no skeleton, no animation. The enemy that drops it places
it. Code adds the debuff glyph (Slow, Weakened, Silenced or Wound), the
pulsing aura ring, the gold purified state and the break-apart (New Enemy
Models brief, "Hex totem").

Clips: idle, one still frame per direction.
"""

import os

import numpy as np

from forge import Clip, Key, Model
import skin

REPO = os.path.dirname(os.path.dirname(os.path.dirname(os.path.dirname(
    os.path.abspath(__file__)))))

NAME = "VenoxaridHexTotem"
MODEL = "art/models/VenoxaridHexTotem.glb"
STYLE = "ink"
RIM = (150, 232, 64)         # Venoxarid acid green: the core's glow
HEIGHT = 1.75                # 0.9x a hero's height
CELL = (120, 156, 136)       # narrow and tall: w, h, ground line from the top


def build():
    m = Model(NAME)
    m.joint("totem", None, (0.0, 0.0, 0.0))
    obj, v = skin.load_mesh(os.path.join(REPO, MODEL), HEIGHT)
    rest = np.array(m.rest_world("totem"))
    v = v + rest
    m.material("totem", (220, 214, 200))
    m.materials["totem"].textured = True
    s = skin.Skin(obj, v, ["totem"], {"totem": rest}, np.ones((len(v), 1)),
                  m.materials["totem"].bmat)
    s.obj.name = f"{NAME}_totem"
    skin._set_coords(s.obj.data, v)
    m.skins.append(s)
    return m, {"totem": (0, 0, 0)}


def clips():
    still = {"totem": (0, 0, 0)}
    return [Clip("idle", 1, 1, True, [Key(0.0, still, (0, 0, 0)),
                                      Key(1.0, still, (0, 0, 0))])]
