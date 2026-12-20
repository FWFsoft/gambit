"""The Altar Chosen: segment 3's high priest. Body from
art/models/VenoxaridChosen.glb; the censer is built here.

Shape brief: tall, upright and thin, all vertical: a split bone mitre, a
blank bone mask, a robe to the floor. In its right hand a censer of
glowing green on a chain. The mitre and the censer are the signature
pieces. The Hexers crouch; this one stands, and it glides: the robe is one
stiff bell and no feet show.

Clips are the Channeler's (the game runs it as one): idle, run, plant,
channel (the cast: the censer held high and shaking, the read for Mass
Envenom and Toxic Surge), interrupted, rally, hit, death.
"""

import math
import os

from mathutils import Euler, Matrix
import numpy as np

import _hero as h
from forge import Model
import skin
import venoxarid_channeler as channeler

NAME = "VenoxaridChosen"
MODEL = "art/models/VenoxaridChosen.glb"
HEIGHT = 2.3                         # the game draws it 1.3x
YAW = 0.0
STYLE = "ink"
RIM = (150, 255, 70)                 # the censer's light
CELL = (224, 220, 164)

FIT = skin.load_fit(os.path.join(h.REPO, MODEL))
_F = HEIGHT / 2.6                    # the boxes were measured at 2.6 tall
# The robe is a bell that turns with the hips: legs never push through it.
# The mitre, mask and beard are one with the head.
BOLTED = (
    ("hips", (-9, -9, -1), (9, 9, 0.80 * _F)),
    ("hips", (-0.40 * _F, -9, 0.79 * _F), (0.40 * _F, 9, 1.22 * _F)),
    ("head", (-0.22 * _F, -9, 2.0 * _F), (0.22 * _F, 9, 9)),
)


def _censer(m):
    hand = np.array(h.palm(m, "R"))
    m.joint("censer", "wrist_R", tuple(float(c) for c in hand))

    def at(x, y, z):
        return tuple(float(c) for c in hand + np.array((x, y, z)))
    m.limb("censer", "iron", at(0, 0, 0.10), at(0, 0, -0.10), 0.03, 0.03)
    for dx, dy in ((0.07, 0.0), (-0.035, 0.06), (-0.035, -0.06)):
        m.limb("censer", "iron", at(0, 0, -0.08), at(dx, dy, -0.27), 0.014, 0.014)
    m.blob("censer", "smoulder", at(0, 0, -0.40), (0.15, 0.15, 0.15))
    for z, r in ((-0.30, 0.10), (-0.40, 0.165), (-0.50, 0.10)):
        m.blob("censer", "iron", at(0, 0, z), (r, r, 0.026))
    m.limb("censer", "iron", at(0, 0, -0.53), at(0, 0, -0.64), 0.04, 0.004)


def build():
    m = Model(NAME)
    skin.attach(m, os.path.join(h.REPO, MODEL), HEIGHT, FIT, yaw=YAW,
                bolted=BOLTED)
    m.material("iron", (116, 78, 72))
    m.material("smoulder", (190, 255, 70), glow=True)
    _censer(m)
    return m, upright(channeler.stand())


def upright(pose, name="idle"):
    """The Channeler's pose, kept tall. Standing and gliding it holds the
    censer straight out to its right, the left hand reaching ahead; the
    legs stay still under the robe. (Arms at its sides its outline is a plain bell, and
    the silhouette check took it for Jeff and the Hex totem.)"""
    out = dict(pose)
    for side in "LR":
        out[f"hip_{side}"] = out[f"knee_{side}"] = out[f"ankle_{side}"] = (0, 0, 0)
    if name in ("idle", "run"):
        out.update(shoulder_R=(-12, 84, 0), elbow_R=(-14, 0, 0),
                   shoulder_L=(-66, -12, 0), elbow_L=(-12, 0, 0))
    elif name == "channel":
        # One arm does the casting: the censer held up and out, clear of the
        # mask and the mitre from every side. It keeps the Channeler's shake.
        shake = out["shoulder_R"][0] + 110
        out.update(shoulder_R=(-30 + shake, 128, 0), elbow_R=(-16, 0, 0),
                   shoulder_L=(-40, -50, 0), elbow_L=(-30, 0, 0))
        out.update(neck=(0, 0, 0), head=(0, 0, 0))     # mitre straight up
    # The censer hangs: undo every turn above it.
    turn = Matrix.Identity(3)
    for j in ("hips", "abdomen", "chest", "shoulder_R", "elbow_R", "wrist_R"):
        turn = turn @ Euler([math.radians(a) for a in out.get(j, (0, 0, 0))[:3]],
                            "XYZ").to_matrix()
    out["censer"] = tuple(math.degrees(a) for a in turn.inverted().to_euler("XYZ"))
    return out


def clips():
    out = channeler.clips()
    for clip in out:
        for key in clip.keys:
            key.pose = upright(key.pose, clip.name)
    return out
