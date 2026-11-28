"""Venoxarid juggernaut, armour breached. Body from
art/models/VenoxaridJuggernautBreached.glb: the chest slab is gone and the
glowing venom veins under it are bare. The game swaps to this sheet when
the armour is broken (venoxarid_juggernaut.py is the armoured one).

Shape brief: the same enforcer, open: bare green chest and arms webbed
with glowing veins, the plates hanging on only at the shoulders, belt and
shins. Code adds the regen glow and the armour-down highlight.

Clips (New Enemy Models brief, "Juggernaut"): idle, run, attack (the same
overhead swing, now unguarded), stagger (plates knocked open, reeling: the
damage window), regenerate (stands still, shoulders heaving, looped), hit,
death.
"""

import math
import os

from forge import Clip, Key, Model
import _hero as h
from _hero import with_
import skin
import venoxarid_juggernaut as armoured

NAME = "VenoxaridJuggernautBreached"
MODEL = "art/models/VenoxaridJuggernautBreached.glb"
HEIGHT = armoured.HEIGHT
YAW = 0.0
STYLE = "ink"
RIM = armoured.RIM
CELL = armoured.CELL
K = armoured.K

FIT = skin.load_fit(os.path.join(h.REPO, MODEL))
stand = armoured.stand


def build():
    m = Model(NAME)
    skin.attach(m, os.path.join(h.REPO, MODEL), HEIGHT, FIT, yaw=YAW)
    return m, stand()


def o(x, y, z):
    return (x * K, y * K, z * K)


def clips():
    s = stand()
    base = armoured.clips()

    reel = with_(s, hips=(4, 0, 10), abdomen=(-14, 0, 8), chest=(-24, 0, 14),
                 neck=(-10, 0, 0), head=(-24, 0, 10),
                 shoulder_L=(-20, -60, 0), elbow_L=(-30, 0, 0),
                 shoulder_R=(-10, 50, 0), elbow_R=(-40, 0, 0),
                 hip_L=(10, -8, 0), knee_L=(30, 0, 0),
                 hip_R=(-30, 8, 0), knee_R=(40, 0, 0))
    sag = with_(reel, abdomen=(10, 0, 0), chest=(14, 0, 0), head=(10, 0, 0),
                shoulder_L=(-10, -20, 0), shoulder_R=(-10, 20, 0),
                hip_L=(-20, -8, 0), knee_L=(40, 0, 0),
                hip_R=(-20, 8, 0), knee_R=(40, 0, 0))

    def heave(b):
        return with_(s, abdomen=(8 + 6 * b, 0, 0), chest=(10 + 10 * b, 0, 0),
                     neck=(4, 0, 0), head=(8 - 6 * b, 0, 0),
                     shoulder_L=(-10, -20 - 8 * b, 0), elbow_L=(-40, 0, 0),
                     shoulder_R=(-10, 20 + 8 * b, 0), elbow_R=(-40, 0, 0),
                     hip_L=(-14, -8, 0), knee_L=(20, 0, 0),
                     hip_R=(-14, 8, 0), knee_R=(20, 0, 0))
    regen = []
    for f in range(9):
        b = 0.5 - 0.5 * math.cos(2 * math.pi * f / 6 * 1.5)
        regen.append(Key(f / 8, heave(b), o(0, 0, -0.03 * b), ease="linear"))

    return base + [
        h.shot("stagger", 10, 12, [
            (0.0, s, o(0, 0, 0)),
            (0.25, reel, o(0, 0.14, -0.04), "out"),
            (0.7, sag, o(0, 0.14, -0.10)),
            (1.0, s, o(0, 0, 0))], overlap=0.02),
        Clip("regenerate", 8, 8, True, regen, overlap=0.03),
    ]
