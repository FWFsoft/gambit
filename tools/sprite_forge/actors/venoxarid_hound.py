"""Venoxarid hound: the fast one that runs you down. Body from
art/models/VenoxaridHound.glb (a Meshy draft from the Hound concept).

Shape brief: a four-legged hunter, low and long: about 1.3 m to the tip
of its curled spike tail, shoulder at 0.85 m (a hero's hip), and about
1.7 m nose to rump. Squid-face with a crest and hanging tendrils where a
hound would have a muzzle, a plum harness with studs and a gang banner
under the chest, a glowing lime venom canister on the back, spiked
cuffs on all four ankles. Acid-green skin with dark spots; the tail
curls up over the back and ends in a hook.

The model is a quadruped and the forge skeleton is a person's, so it is
mapped like this (art/models/VenoxaridHound.fit.json): the arms are the
forelegs (shoulder, elbow, wrist, paw), the legs are the hind legs (hip,
knee, ankle, paw), and the spine runs flat, rump (hips) to withers
(chest), then the neck and head forward and down. The mesh is NOT
straightened into the forge's standing rest pose (OPTIONS): it keeps the
crouch it was drawn in, and every clip below is a change from that. The
tail has no joint of its own; it follows the hips and rump.

Clips: idle (breathing, weight shifting), run (a fast trot, diagonal
pairs), attack (crouch and coil, the first 45% is the telegraph, then a
lunge with the head; art only, no behaviour attached), hit, death.

Art only. This actor is not spawned anywhere in the game yet and its
clips are a first pass for the hand-animation pass to replace.
"""

import math
import os

import _hero as h
from _hero import with_
from forge import Clip, Key, Model
import skin

NAME = "VenoxaridHound"
MODEL = "art/models/VenoxaridHound.glb"
HEIGHT = 1.3                         # to the tip of the tail; shoulder 0.85
YAW = 40.0                           # drawn three-quarter view; turned to face -Y
STYLE = "ink"
RIM = (150, 232, 64)                 # Venoxarid acid green
CELL = (176, 140, 110)
K = HEIGHT / 1.95
# Keep the drawn crouch instead of standing the legs up straight.
OPTIONS = {"down": {}, "level": ()}

FIT = skin.load_fit(os.path.join(h.REPO, MODEL))


def build():
    m = Model(NAME)
    skin.attach(m, os.path.join(h.REPO, MODEL), HEIGHT, FIT, yaw=YAW, **OPTIONS)
    return m, stand()


def stand(breath=0.0):
    """The drawn crouch, head low, breathing in the ribs."""
    return {
        "hips": (0, 0, 0),
        "abdomen": (1 * breath, 0, 0),
        "chest": (2 * breath, 0, 0),
        "neck": (-2 * breath, 0, 0),
        "head": (0, 0, 0),
        "shoulder_L": (0, 0, 0), "elbow_L": (0, 0, 0),
        "shoulder_R": (0, 0, 0), "elbow_R": (0, 0, 0),
        "hip_L": (0, 0, 0), "knee_L": (0, 0, 0), "ankle_L": (0, 0, 0),
        "hip_R": (0, 0, 0), "knee_R": (0, 0, 0), "ankle_R": (0, 0, 0),
    }


def o(x, y, z):
    return (x * K, y * K, z * K)


def trot(phase):
    """Diagonal pairs: front left with back right, then the other two."""
    s = math.sin(phase * 2 * math.pi)
    lift = lambda v: max(0.0, v)  # noqa: E731
    p = stand()
    p.update({
        "hips": (-4 * abs(s), 0, 5 * s),
        "abdomen": (0, 0, -4 * s),
        "chest": (-3, 0, -6 * s),
        "neck": (6, 0, 4 * s),
        "head": (-4, 0, 6 * s),
        "shoulder_L": (-36 * s, 0, 0), "elbow_L": (6 + 40 * lift(s), 0, 0),
        "shoulder_R": (36 * s, 0, 0), "elbow_R": (6 + 40 * lift(-s), 0, 0),
        "hip_L": (36 * s, 0, 0), "knee_L": (6 + 40 * lift(-s), 0, 0),
        "hip_R": (-36 * s, 0, 0), "knee_R": (6 + 40 * lift(s), 0, 0),
    })
    return p


def clips():
    s = stand()
    coil = with_(s, hips=(10, 0, 0), abdomen=(8, 0, 0), chest=(10, 0, 0),
                 neck=(10, 0, 0), head=(6, 0, 0),
                 shoulder_L=(8, 0, 0), elbow_L=(24, 0, 0),
                 shoulder_R=(8, 0, 0), elbow_R=(24, 0, 0),
                 hip_L=(14, 0, 0), knee_L=(20, 0, 0),
                 hip_R=(14, 0, 0), knee_R=(20, 0, 0))
    lunge = with_(s, hips=(-14, 0, 0), abdomen=(-8, 0, 0), chest=(-10, 0, 0),
                  neck=(-14, 0, 0), head=(-12, 0, 0),
                  shoulder_L=(-44, 0, 0), elbow_L=(-8, 0, 0),
                  shoulder_R=(-44, 0, 0), elbow_R=(-8, 0, 0),
                  hip_L=(-30, 0, 0), knee_L=(-8, 0, 0),
                  hip_R=(-30, 0, 0), knee_R=(-8, 0, 0))
    return [
        h.breathe(stand, K, fps=9, sink=0.015),
        h.stride(trot, K, fps=16, bounce=0.04, low=0.0),
        h.shot("attack", 9, 16, [
            (0.0, s, o(0, 0, 0)),
            (0.45, coil, o(0, 0.06, -0.06)),
            (0.6, lunge, o(0, -0.35, 0.02), "out"),
            (0.8, lunge, o(0, -0.37, 0.0)),
            (1.0, s, o(0, 0, 0))], overlap=0.012),
        flinch(s),
        collapse(s),
    ]


def flinch(s):
    """Jolted: head and chest snap up and back, forelegs lift."""
    hurt = with_(s, hips=(4, 0, 0), abdomen=(-4, 0, 4), chest=(-12, 0, 8),
                 neck=(-12, 0, 6), head=(-16, 0, 10),
                 shoulder_L=(18, 0, 0), elbow_L=(30, 0, 0),
                 shoulder_R=(14, 0, 0), elbow_R=(30, 0, 0),
                 hip_L=(8, 0, 0), knee_L=(10, 0, 0),
                 hip_R=(8, 0, 0), knee_R=(10, 0, 0))
    return h.shot("hit", 4, 16, [(0.0, s, o(0, 0, 0)),
                                 (0.3, hurt, o(0, 0.07, -0.02), "out"),
                                 (1.0, s, o(0, 0, 0))], overlap=0.0)


def collapse(s):
    """The legs fold and it rolls onto its side (a person's fall onto the
    back would stand a four-legged body on end)."""
    hurt = with_(s, chest=(-12, 0, 8), neck=(-12, 0, 6), head=(-16, 0, 10))
    fold = with_(hurt, hips=(14, 0, 0), abdomen=(10, 0, 0), chest=(8, 0, 0),
                 neck=(14, 0, 0), head=(18, 0, 6),
                 shoulder_L=(20, 0, 0), elbow_L=(60, 0, 0),
                 shoulder_R=(20, 0, 0), elbow_R=(60, 0, 0),
                 hip_L=(24, 0, 0), knee_L=(50, 0, 0),
                 hip_R=(24, 0, 0), knee_R=(50, 0, 0))
    side = with_(fold, shoulder_L=(-10, 0, 0), elbow_L=(30, 0, 0),
                 shoulder_R=(-30, 0, 0), elbow_R=(50, 0, 0),
                 hip_L=(-10, 0, 0), knee_L=(30, 0, 0),
                 hip_R=(-20, 0, 0), knee_R=(40, 0, 0))
    keys = [Key(0.0, hurt, o(0, 0.05, -0.02)),
            Key(0.35, fold, o(0, 0.08, -0.16)),
            Key(0.7, side, o(0, 0.0, -0.12), (0, 80, 0), "in"),
            Key(1.0, side, o(0, 0.0, -0.12), (0, 84, 0))]
    return Clip("death", 9, 12, False, keys, overlap=0.0)
