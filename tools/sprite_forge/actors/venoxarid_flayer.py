"""Venoxarid flayer: the four-armed slasher. Body from
art/models/VenoxaridFlayer.glb (a Meshy draft from the Flayer concept).

Shape brief: tall and lean, about a hero's height (1.9 m), wide across the
arms: two pairs of long, muscled arms, each ending in a pale, notched,
curved bone blade as long as the forearm. Squid-face with a green crest and
hanging tendrils under a plague-doctor beak mask, a torn plum scarf and
loincloth, spiked bracers wrapped in plum cloth, two small lime venom
canisters at the shoulder and belt, clawed bird feet. Acid-green skin with
dark spots and white warpaint stripes. The four blades splayed out are the
read: no other Venoxarid has that outline.

The forge skeleton has two arms, so the model is mapped like this
(art/models/VenoxaridFlayer.fit.json): the UPPER pair is the forge's arms
(shoulder, elbow, wrist, hand), and the LOWER pair has no joints of its
own and rides the chest and abdomen. The mesh is NOT straightened into the
forge's rest pose (OPTIONS): it keeps the spread it was drawn in, and every
clip below is a change from that. The lower blades therefore sway with the
torso only; giving them their own joints is the hand-animation pass's job.

Clips: idle (a breathing crouch, blades weaving), run (a low scuttle,
upper blades trailing), attack (the upper blades sweep up and back, the
torso winds, the first 45% is the telegraph; then a crossing slash;
art only, no behaviour attached), hit, death.

Art only. This actor is not spawned anywhere in the game yet and its
clips are a first pass for the hand-animation pass to replace.
"""

import math
import os

import _hero as h
from _hero import with_
from forge import Clip, Key, Model
import skin

NAME = "VenoxaridFlayer"
MODEL = "art/models/VenoxaridFlayer.glb"
HEIGHT = 1.9                         # to the crest; a hero is 1.95
YAW = 0.0
STYLE = "ink"
RIM = (150, 232, 64)                 # Venoxarid acid green
CELL = (240, 196, 148)               # wide: four blades out to the sides
K = HEIGHT / 1.95
# Keep the drawn spread instead of dropping the arms to the sides.
OPTIONS = {"down": {}, "level": ()}

FIT = skin.load_fit(os.path.join(h.REPO, MODEL))


def build():
    m = Model(NAME)
    skin.attach(m, os.path.join(h.REPO, MODEL), HEIGHT, FIT, yaw=YAW, **OPTIONS)
    return m, stand()


def stand(breath=0.0):
    """The drawn stance: wide, knees soft, blades low and out."""
    return {
        "hips": (0, 0, 0),
        "abdomen": (2 * breath, 0, 0),
        "chest": (3 * breath, 0, 0),
        "neck": (-1 * breath, 0, 0),
        "head": (0, 0, 0),
        "shoulder_L": (0, 0, -2 * breath), "elbow_L": (0, 0, 0),
        "shoulder_R": (0, 0, 2 * breath), "elbow_R": (0, 0, 0),
        "hip_L": (0, 0, 0), "knee_L": (0, 0, 0), "ankle_L": (0, 0, 0),
        "hip_R": (0, 0, 0), "knee_R": (0, 0, 0), "ankle_R": (0, 0, 0),
    }


def o(x, y, z):
    return (x * K, y * K, z * K)


def scuttle(phase):
    s = math.sin(phase * 2 * math.pi)
    lift = lambda v: max(0.0, v)  # noqa: E731
    p = stand()
    p.update({
        "hips": (6, 0, 4 * s),
        "abdomen": (6, 0, -3 * s),
        "chest": (8, 0, -4 * s),
        "neck": (-6, 0, 3 * s),
        "head": (-4, 0, 4 * s),
        "shoulder_L": (-18 * s, 0, 0), "elbow_L": (-10 + 8 * lift(s), 0, 0),
        "shoulder_R": (18 * s, 0, 0), "elbow_R": (-10 + 8 * lift(-s), 0, 0),
        "hip_L": (-34 * s, 0, 0), "knee_L": (8 + 46 * lift(s), 0, 0),
        "hip_R": (34 * s, 0, 0), "knee_R": (8 + 46 * lift(-s), 0, 0),
    })
    return p


def clips():
    s = stand()
    wind = with_(s, hips=(4, 0, -4), abdomen=(4, 0, -6), chest=(2, 0, -10),
                 neck=(0, 0, 8), head=(0, 0, 10),
                 shoulder_L=(0, 0, -24), elbow_L=(-14, 0, 0),
                 shoulder_R=(0, 0, 24), elbow_R=(-14, 0, 0),
                 hip_L=(-8, 0, 0), knee_L=(16, 0, 0),
                 hip_R=(-8, 0, 0), knee_R=(16, 0, 0))
    slash = with_(s, hips=(6, 0, 5), abdomen=(8, 0, 7), chest=(10, 0, 10),
                  neck=(-6, 0, -8), head=(-8, 0, -10),
                  shoulder_L=(-34, 0, 16), elbow_L=(-24, 0, 0),
                  shoulder_R=(-34, 0, -16), elbow_R=(-24, 0, 0),
                  hip_L=(-14, 0, 0), knee_L=(24, 0, 0),
                  hip_R=(6, 0, 0), knee_R=(12, 0, 0))
    return [
        h.breathe(stand, K, fps=9, sink=0.015),
        h.stride(scuttle, K, fps=14, bounce=0.04, low=0.03),
        h.shot("attack", 9, 16, [
            (0.0, s, o(0, 0, 0)),
            (0.45, wind, o(0, 0.04, -0.03)),
            (0.6, slash, o(0, -0.22, -0.03), "out"),
            (0.8, slash, o(0, -0.24, -0.04)),
            (1.0, s, o(0, 0, 0))], overlap=0.012),
        flinch(s),
        collapse(s),
    ]


def flinch(s):
    """Jolted: head and chest snap back, the blades flare a little."""
    hurt = with_(s, hips=(2, 0, 0), abdomen=(-8, 0, 4), chest=(-14, 0, 8),
                 neck=(-8, 0, 0), head=(-16, 0, 10),
                 shoulder_L=(0, 0, 10), shoulder_R=(0, 0, -10),
                 hip_L=(4, 0, 0), knee_L=(10, 0, 0),
                 hip_R=(4, 0, 0), knee_R=(10, 0, 0))
    return h.shot("hit", 4, 16, [(0.0, s, o(0, 0, 0)),
                                 (0.3, hurt, o(0, 0.07, -0.03), "out"),
                                 (1.0, s, o(0, 0, 0))], overlap=0.0)


def collapse(s):
    """Knees go, then it falls onto its back. The arms stay close to the
    drawn pose: swinging them far stretches the thin blades."""
    hurt = with_(s, abdomen=(-8, 0, 4), chest=(-14, 0, 8), head=(-16, 0, 10))
    buckle = with_(hurt, abdomen=(-14, 0, 0), chest=(-20, 0, 0),
                   head=(-24, 0, 0),
                   hip_L=(-24, -6, 0), knee_L=(64, 0, 0),
                   hip_R=(-16, 6, 0), knee_R=(58, 0, 0))
    lying = with_(s, abdomen=(-4, 0, 0), chest=(-6, 0, 0), head=(-8, 0, 12),
                  shoulder_L=(0, 0, 14), elbow_L=(-10, 0, 0),
                  shoulder_R=(0, 0, -14), elbow_R=(-10, 0, 0),
                  hip_L=(-8, -10, 0), knee_L=(10, 0, 0), ankle_L=(20, 0, 0),
                  hip_R=(-28, 12, 0), knee_R=(54, 0, 0), ankle_R=(20, 0, 0))
    keys = [Key(0.0, hurt, o(0, 0.05, -0.03)),
            Key(0.35, buckle, o(0, 0.10, -0.22)),
            Key(0.7, lying, o(0, -1.15, 0.20), (-86, 0, 8), "in"),
            Key(1.0, lying, o(0, -1.15, 0.20), (-90, 0, 8))]
    return Clip("death", 9, 12, False, keys, overlap=0.0)
