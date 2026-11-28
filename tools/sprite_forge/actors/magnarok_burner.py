"""Magnarok burner: on fire, stay away, unless you can get it wet. Body from
art/models/MagnarokBurner.glb; quenched (doused with water, or a captive
of the Venoxarid Warden) it is magnarok_burner_quenched.py, the same mesh
in cold grey stone.

Shape brief: the first Magnarok enemy, so it sets the genus's look:
hunched, rocky and heavy. A body of dark basalt blocks split by molten
orange cracks, huge fists, a small head sunk between the shoulders, a
leather belt and a tattered red loincloth. 1x a hero but squat and broad.

Clips (New Enemy Models brief, "Burner"): idle (burning: a slow heat
sway, looped), run (the trudge), attack (a swipe; the first 45% is the
telegraph), ignite (freed from the Warden's chains: it rises out of the
quenched crouch and flares up; the game then plays idle), hit, death.
Code adds the burn aura and heat shimmer.
"""

import math
import os

from forge import Clip, Key, Model
import _hero as h
from _hero import with_
import skin

NAME = "MagnarokBurner"
MODEL = "art/models/MagnarokBurner.glb"
HEIGHT = 1.6                         # a hero's width, squat
YAW = 0.0
STYLE = "ink"
RIM = (255, 128, 40)                 # molten orange
CELL = (220, 172, 140)
K = HEIGHT / 1.95

FIT = skin.load_fit(os.path.join(h.REPO, MODEL))


def build():
    m = Model(NAME)
    skin.attach(m, os.path.join(h.REPO, MODEL), HEIGHT, FIT, yaw=YAW)
    return m, stand()


def stand(breath=0.0, sway=0.0):
    """Hunched, fists hanging forward, swaying in its own heat."""
    return {
        "hips": (-6, 0, sway),
        "abdomen": (10 + 2 * breath, 0, -sway),
        "chest": (14 + 3 * breath, sway * 0.5, -sway),
        "neck": (-12, 0, 0),
        "head": (-8, 0, sway),
        "shoulder_L": (-18, -12 - 2 * breath, 0), "elbow_L": (-20, 0, 0),
        "shoulder_R": (-18, 12 + 2 * breath, 0), "elbow_R": (-20, 0, 0),
        "hip_L": (-14, -10, -6), "knee_L": (20, 0, 0), "ankle_L": (-6, 8, 0),
        "hip_R": (-14, 10, 6), "knee_R": (20, 0, 0), "ankle_R": (-6, -8, 0),
    }


def crouch():
    """The quenched crouch: cold, stiff, hunched over its fists."""
    return with_(stand(), hips=(-16, 0, 0), abdomen=(24, 0, 0), chest=(28, 0, 0),
                 neck=(6, 0, 0), head=(12, 0, 0),
                 shoulder_L=(-30, -6, 0), elbow_L=(-60, 0, 0),
                 shoulder_R=(-30, 6, 0), elbow_R=(-60, 0, 0),
                 hip_L=(-50, -10, 0), knee_L=(80, 0, 0), ankle_L=(-20, 0, 0),
                 hip_R=(-50, 10, 0), knee_R=(80, 0, 0), ankle_R=(-20, 0, 0))


def o(x, y, z):
    return (x * K, y * K, z * K)


def clips():
    s = stand()
    idle = []
    for f in range(9):
        b = 0.5 - 0.5 * math.cos(2 * math.pi * f / 8)
        idle.append(Key(f / 8, stand(b, 5 * math.sin(2 * math.pi * f / 8)),
                        o(0, 0, -0.015 * b), ease="linear"))
    trudge = h.run_pose(stand, lean=14, arm=24, leg=26, knee=44, twist=10)

    wind = with_(s, hips=(-6, 0, 24), chest=(10, 0, 30),
                 shoulder_R=(-40, 60, 0), elbow_R=(-60, 0, 0))
    swipe = with_(s, hips=(-10, 0, -20), abdomen=(16, 0, -10), chest=(20, 0, -34),
                  shoulder_R=(-80, -10, 0), elbow_R=(-10, 0, 0),
                  hip_L=(-30, -10, 0), knee_L=(40, 0, 0))

    flare = with_(s, abdomen=(-8, 0, 0), chest=(-16, 0, 0), head=(-20, 0, 0),
                  shoulder_L=(-40, -70, 0), elbow_L=(-30, 0, 0),
                  shoulder_R=(-40, 70, 0), elbow_R=(-30, 0, 0),
                  hip_L=(-10, -14, 0), hip_R=(-10, 14, 0))

    return [
        Clip("idle", 8, 8, True, idle, overlap=0.03),
        h.stride(trudge, K, fps=9, bounce=0.02),
        h.shot("attack", 9, 14, [
            (0.0, s, o(0, 0, 0)),
            (0.45, wind, o(0, 0.04, 0)),
            (0.6, swipe, o(0, -0.08, -0.04), "out"),
            (1.0, s, o(0, 0, 0))], overlap=0.02),
        h.shot("ignite", 10, 12, [
            (0.0, crouch(), o(0, 0, -0.22)),
            (0.4, crouch(), o(0, 0, -0.24)),
            (0.7, flare, o(0, 0, 0.04), "out"),
            (1.0, s, o(0, 0, 0))], overlap=0.02),
    ] + h.hit_and_death(stand, K)
