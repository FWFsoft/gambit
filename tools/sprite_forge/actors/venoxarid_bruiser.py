"""Venoxarid bruiser: one giant fist. Body from
art/models/VenoxaridBruiser.glb.

Shape brief: as tall as the Elite and much wider, hunched, the head sunk
between his shoulders. Lopsided: his right forearm and fist, cast in iron
and chained, are twice the size of the left and hang by his knees. The fist
is the signature piece; it must show from every side, so the arms are held
well clear of the body.

He moves like the other thugs (_venox_thug.py), heavier: every clip is the
thugs', leaned further forward with the arms carried wide. The attack is
their overhand right, which here swings the iron fist: the haymaker that
src/ArenaView.cpp telegraphs. The hit lands on frame 5.
"""

import os

from forge import Model
import _venox_thug as thug
import skin

NAME = "VenoxaridBruiser"
MODEL = "art/models/VenoxaridBruiser.glb"
HEIGHT = 2.9
YAW = 0.0
STYLE = "ink"
RIM = (190, 255, 60)                 # the venom canisters' glow
CELL = (320, 256, 204)

# Joint positions: art/models/<Name>.fit.json. Both arms are placed: they
# are not mirror images.
FIT = skin.load_fit(os.path.join(thug.REPO, MODEL))

# The automatic weights fail on this mesh, and the fallback (distance to the
# bones) ties the fists to the thighs they hang beside and the boots to each
# other: those follow their own joint alone.
BOLTED = (
    ("wrist_R", (-9, -9, 0.40), (-0.86, 9, 0.77)),
    ("wrist_R", (-9, -9, 0.77), (-0.777, 9, 1.05)),
    ("wrist_L", (0.91, -9, 0.40), (9, 9, 1.15)),
    # The head and its tentacles turn as one, not with the jacket.
    ("head", (-0.29, -9, 1.85), (0.29, -0.15, 9)),
    ("ankle_R", (-9, -9, -1), (0, 9, 0.28)),
    ("ankle_L", (0, -9, -1), (9, 9, 0.28)),
)

# Added to every standing pose: (pitch, roll, yaw). Arms out, hunched.
CARRY = {
    "abdomen": (3, 0, 0), "chest": (5, 0, 0), "neck": (-10, 0, 0), "head": (-30, 0, 0),
    "shoulder_L": (0, -16, 0), "shoulder_R": (0, 20, 0),
    "elbow_R": (18, 0, 0),
    "hip_L": (0, -8, 0), "hip_R": (0, 8, 0),
    "ankle_L": (0, 8, 0), "ankle_R": (0, -8, 0),
}


def carried(pose):
    out = dict(pose)
    for joint, add in CARRY.items():
        at = out.get(joint, (0, 0, 0))
        out[joint] = tuple(a + b for a, b in zip(at[:3], add)) + tuple(at[3:])
    return out


def build():
    m = Model(NAME)
    skin.attach(m, os.path.join(thug.REPO, MODEL), HEIGHT, FIT, yaw=YAW,
                bolted=BOLTED)
    return m, carried(thug.stand())


def clips():
    out = thug.clips(k=HEIGHT / 1.95)
    for clip in out:
        for key in clip.keys:
            key.pose = carried(key.pose)
    return out
