"""Venoxarid sapper: the suicide runner. Body from
art/models/VenoxaridSapper.glb (a Meshy draft from the Sapper concept).

Shape brief: small, stocky and frantic, about 0.77x a hero (1.5 m) but as
wide as one. The cracked welding helmet pushed back over the tentacle beard,
and the vest of glowing lime venom canisters with the clock on the chest are
the signature pieces. The right fist (the model's left in the image) is
held up by the head with a spark lighter; the left arm hangs, hand open.
Plum track pants, scrap-plate shin guards, wide boots.

The model is asymmetric (one arm up), so the fit places both arms by hand
(art/models/VenoxaridSapper.fit.json) and the poses below are small
changes from the drawn pose: the raised arm stays raised.

Clips: idle, run (a low, hurried scuttle, lighter hand held up), attack
(the lighter rears up and the body hunches over the canisters; the first
45% is the telegraph; art only, no behaviour is attached), hit, death.

Art only. This actor is not spawned anywhere in the game yet and its
clips are a first pass for the hand-animation pass to replace.
"""

import os

import _hero as h
from _hero import with_
from forge import Model
import skin

NAME = "VenoxaridSapper"
MODEL = "art/models/VenoxaridSapper.glb"
HEIGHT = 1.5                         # a head and a half under a hero
YAW = 0.0
STYLE = "ink"
RIM = (150, 232, 64)                 # Venoxarid acid green
CELL = (176, 140, 110)
K = HEIGHT / 1.95

FIT = skin.load_fit(os.path.join(h.REPO, MODEL))


def build():
    m = Model(NAME)
    skin.attach(m, os.path.join(h.REPO, MODEL), HEIGHT, FIT, yaw=YAW)
    return m, stand()


def stand(breath=0.0):
    """Hunched and wired: knees soft, weight forward, the lighter hand
    (right) kept up by the head, the left arm loose."""
    return {
        "hips": (4, 0, 0),
        "abdomen": (6 + 2 * breath, 0, 0),
        "chest": (6 + 3 * breath, 0, 0),
        "neck": (-6, 0, 0),
        "head": (-4, 0, 0),
        "shoulder_L": (0, -4 - 3 * breath, 0), "elbow_L": (-6, 0, 0),
        "shoulder_R": (0, 0, 0), "elbow_R": (0, 0, 0),
        "hip_L": (-10, -2, -4), "knee_L": (14, 0, 0), "ankle_L": (-4, 0, 0),
        "hip_R": (-10, 2, 4), "knee_R": (14, 0, 0), "ankle_R": (-4, 0, 0),
    }


def o(x, y, z):
    return (x * K, y * K, z * K)


def clips():
    s = stand()
    scuttle = h.run_pose(stand, lean=16, arm=26, leg=38, knee=56, elbow=-30,
                         twist=8)

    def run(phase):
        p = scuttle(phase)
        # The lighter arm stays up; only the free arm swings.
        p["shoulder_R"] = s["shoulder_R"]
        p["elbow_R"] = s["elbow_R"]
        return p

    rear = with_(s, hips=(6, 0, -4), abdomen=(14, 0, -6), chest=(16, 0, -8),
                 neck=(-10, 0, 4), head=(-12, 0, 6),
                 shoulder_R=(-24, 0, 0), elbow_R=(-14, 0, 0),
                 shoulder_L=(-30, -12, 0), elbow_L=(-50, 0, 0),
                 hip_L=(-18, -2, -4), knee_L=(30, 0, 0),
                 hip_R=(-18, 2, 4), knee_R=(30, 0, 0))
    lunge = with_(s, hips=(10, 0, 6), abdomen=(20, 0, 8), chest=(24, 0, 10),
                  neck=(-12, 0, -6), head=(-16, 0, -8),
                  shoulder_R=(-50, 0, 0), elbow_R=(-30, 0, 0),
                  shoulder_L=(-40, -10, 0), elbow_L=(-30, 0, 0),
                  hip_L=(-30, -2, -4), knee_L=(40, 0, 0),
                  hip_R=(14, 2, 4), knee_R=(18, 0, 0))
    return [
        h.breathe(stand, K, fps=9, sink=0.02),
        h.stride(run, K, fps=14, bounce=0.05, low=0.04),
        h.shot("attack", 9, 16, [
            (0.0, s, o(0, 0, 0)),
            (0.45, rear, o(0, 0.04, -0.02)),
            (0.6, lunge, o(0, -0.14, -0.04), "out"),
            (0.8, lunge, o(0, -0.15, -0.05)),
            (1.0, s, o(0, 0, 0))], overlap=0.012),
    ] + h.hit_and_death(stand, K)
