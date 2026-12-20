"""Venoxarid hexer: the totem bearer. Body from
art/models/VenoxaridHexer.glb.

Shape brief: a small, skinny cultist bent under a tall empty carrying rack
that rises well above its head, hooks and chains swinging from it. The rack
is the signature piece and tops its outline from every side, where the
Channeler has a round halo. It carries the Hex totem in (issue #126), so it
always looks loaded: stooped, short steps.

The clips are the Channeler's (same cult, same casts), bent forward at the
waist with the head lifted to see ahead.
"""

import os

from forge import Model
import _venox_thug as thug
import skin
import venoxarid_channeler as channeler

NAME = "VenoxaridHexer"
MODEL = "art/models/VenoxaridHexer.glb"
HEIGHT = 2.2                         # to the top of the rack; the body is 1.7
YAW = 0.0
STYLE = "ink"
RIM = (190, 255, 60)
CELL = (208, 200, 160)

FIT = skin.load_fit(os.path.join(thug.REPO, MODEL))
# The rack is wood and iron: it follows the chest and never bends: three
# boxes, in forge units of the imported pose: everything above the head,
# and the frame behind the back (clear of the arms).
BOLTED = (
    ("chest", (-9, -9, 1.72), (9, 9, 9)),
    ("chest", (-0.42, 0.06, 0.95), (0.42, 9, 9)),
    ("chest", (-0.30, 0.03, 1.25), (0.30, 9, 9)),
    # The claws hang beside the shins: keep their tips off the legs.
    ("wrist_R", (-9, -9, 0.40), (-0.36, 9, 0.76)),
    ("wrist_L", (0.36, -9, 0.40), (9, 9, 0.76)),
)

STOOP = {
    "abdomen": (8, 0, 0), "chest": (10, 0, 0), "neck": (-6, 0, 0),
    "head": (-8, 0, 0),
    "knee_L": (8, 0, 0), "knee_R": (8, 0, 0),
    "hip_L": (-6, 0, 0), "hip_R": (-6, 0, 0),
}


def stooped(pose):
    out = dict(pose)
    for joint, add in STOOP.items():
        at = out.get(joint, (0, 0, 0))
        out[joint] = tuple(a + b for a, b in zip(at[:3], add)) + tuple(at[3:])
    return out


def hauling(pose):
    """Standing and walking it grips a pack strap with one hand and holds
    the other arm out for balance: it says the rack is heavy. (Both hands on
    the straps closed its outline into a hero's: silhouette.py flagged it
    against Mina and MILES.)"""
    return dict(pose,
                shoulder_L=(-14, -62, 0), elbow_L=(-10, 0, 0),
                shoulder_R=(-8, 42, 0), elbow_R=(-118, 0, 0))


def build():
    m = Model(NAME)
    skin.attach(m, os.path.join(thug.REPO, MODEL), HEIGHT, FIT, yaw=YAW,
                bolted=BOLTED)
    return m, hauling(stooped(channeler.stand()))


def clips():
    out = channeler.clips()
    for clip in out:
        for key in clip.keys:
            key.pose = stooped(key.pose)
            if clip.name in ("idle", "run"):
                key.pose = hauling(key.pose)
    return out
