"""Venoxarid cutter: the altar's knife. Body from
art/models/VenoxaridCutter.glb; the two sickles are built here.

Shape brief: lean and fast where the Enforcer is an armoured brawler. A
peaked bone-white hood, bare painted arms, and a big hooked sickle in each
fist, held wide: the hood and the two hooks are the signature pieces.
Crouched forward on its toes.

Clips: idle, run (low, blades trailing), attack (one blade reared back high,
the other out front, then both scissor across: the first 45% is the
telegraph), hit, death.
"""

import math
import os

import numpy as np

import _hero as h
from _hero import with_
from forge import Model
import skin

NAME = "VenoxaridCutter"
MODEL = "art/models/VenoxaridCutter.glb"
HEIGHT = 2.35                        # to the hood's peak
YAW = 0.0
STYLE = "ink"
RIM = (232, 224, 208)                # ritual paint
CELL = (264, 216, 164)
K = HEIGHT / 1.95

FIT = skin.load_fit(os.path.join(h.REPO, MODEL))


def _sickle(m, side):
    """A grip through the fist, then a wide hook that curls away from the
    body and down, flat in the plane of the arm's swing."""
    out = 1.0 if side == "L" else -1.0
    wrist = np.array(h.palm(m, side))
    joint = f"sickle_{side}"
    m.joint(joint, f"wrist_{side}", tuple(float(c) for c in wrist))

    def at(x, z):
        return tuple(float(c) for c in wrist + np.array((out * x, -0.03, z)))
    m.limb(joint, "grip", at(-0.12, 0.06), at(0.16, -0.05), 0.035, 0.035)
    # Three quarters of a circle, thick at the root and sharp at the point.
    cx, cz, r = 0.42, -0.02, 0.27
    points, radii = [], []
    for i in range(8):
        a = math.radians(200 - 38 * i + 360)
        points.append(at(cx + r * math.cos(a), cz - r * math.sin(a)))
        radii.append(0.062 * (1.0 - i / 7.0) ** 0.6 + 0.006)
    m.tube(joint, "steel", points, radii, sides=6)


def build():
    m = Model(NAME)
    skin.attach(m, os.path.join(h.REPO, MODEL), HEIGHT, FIT, yaw=YAW)
    m.material("steel", (196, 204, 214))
    m.material("grip", (104, 30, 38))
    _sickle(m, "L")
    _sickle(m, "R")
    return m, stand()


def stand(breath=0.0):
    return {
        "hips": (4, 0, 14),
        "abdomen": (12 + 2 * breath, 0, -4),
        "chest": (14 + 3 * breath, 0, -6),
        "neck": (-12, 0, 0),
        "head": (-16, 0, -4),
        "shoulder_L": (-22, -44 - 4 * breath, 0), "elbow_L": (-30, 0, 0),
        "shoulder_R": (2, 48 + 4 * breath, 0), "elbow_R": (-30, 0, 0),
        "hip_L": (-34, -12, -8), "knee_L": (44, 0, 0), "ankle_L": (-14, 8, 0),
        "hip_R": (-4, 12, 12), "knee_R": (34, 0, 0), "ankle_R": (-30, -8, 0),
    }


def o(x, y, z):
    return (x * K, y * K, z * K)


def clips():
    s = stand()
    dash = h.run_pose(stand, lean=22, arm=22, leg=40, knee=60, elbow=-26,
                      twist=10)
    coil = with_(s, hips=(0, 0, -10), abdomen=(-2, 0, -10), chest=(-8, 0, -20),
                 neck=(-4, 0, 10), head=(-8, 0, 16),
                 shoulder_R=(-128, 46, 0), elbow_R=(-56, 0, 0),
                 shoulder_L=(-70, -30, 0), elbow_L=(-24, 0, 0),
                 hip_L=(-30, -12, 0), knee_L=(34, 0, 0),
                 hip_R=(20, 12, 10), knee_R=(34, 0, 0))
    slash = with_(s, hips=(8, 0, 18), abdomen=(16, 0, 10), chest=(22, 0, 22),
                  neck=(-10, 0, -10), head=(-14, 0, -18),
                  shoulder_R=(-76, -18, 0), elbow_R=(-10, 0, 0),
                  shoulder_L=(-40, -78, 0), elbow_L=(-12, 0, 0),
                  hip_L=(-46, -12, 0), knee_L=(56, 0, 0),
                  hip_R=(26, 12, 10), knee_R=(20, 0, 0))
    return [
        h.breathe(stand, K, fps=9, sink=0.02),
        h.stride(dash, K, fps=14, bounce=0.05, low=0.05),
        h.shot("attack", 9, 16, [
            (0.0, s, o(0, 0, 0)),
            (0.45, coil, o(0, 0.06, 0)),
            (0.6, slash, o(0, -0.18, -0.08), "out"),
            (0.8, slash, o(0, -0.19, -0.09)),
            (1.0, s, o(0, 0, 0))], overlap=0.012),
    ] + h.hit_and_death(stand, K)
