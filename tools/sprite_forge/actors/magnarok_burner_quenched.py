"""Magnarok burner, quenched. Body from art/models/MagnarokBurnerQuenched.glb:
the same mesh as magnarok_burner.py with the fire out, cold grey cracked
stone (it shares the burning one's fit). The model carries the cold
state; code only adds the steam. The game swaps to this sheet when water puts
the Burner out, and a Burner captured by the Venoxarid Warden starts in it
(issue FWFsoft/gambit#108); freed, it plays the burning sheet's "ignite".

Clips (New Enemy Models brief, "Burner"): quench (the steam burst: a
flinch, then it seizes into the stiff, cracked crouch), idle (that crouch,
looped: Brittle and open), run (a stiff shuffle; also the walk when the
Warden drags it in chains), hit, death.
"""

import math
import os

from forge import Clip, Key, Model
import _hero as h
from _hero import with_
import skin
import magnarok_burner as hot

NAME = "MagnarokBurnerQuenched"
MODEL = "art/models/MagnarokBurnerQuenched.glb"
HEIGHT = hot.HEIGHT
YAW = 0.0
STYLE = "ink"
RIM = (170, 176, 186)                # cold stone
CELL = hot.CELL
K = hot.K

FIT = skin.load_fit(os.path.join(h.REPO, MODEL))


def build():
    m = Model(NAME)
    skin.attach(m, os.path.join(h.REPO, MODEL), HEIGHT, FIT, yaw=YAW)
    return m, hot.crouch()


def o(x, y, z):
    return (x * K, y * K, z * K)


def clips():
    s = hot.stand()
    c = hot.crouch()

    def seized(b):
        """The crouch with a stiff, slow breath and a faint shiver."""
        return with_(c, chest=(28 + 2 * b, 0, 0), head=(12, 0, 1.5 * math.sin(b * 6)))
    idle = []
    for f in range(9):
        b = 0.5 - 0.5 * math.cos(2 * math.pi * f / 8)
        idle.append(Key(f / 8, seized(b), o(0, 0, -0.22 - 0.005 * b), ease="linear"))

    def shuffle(phase):
        sn = math.sin(phase * 2 * math.pi)
        return with_(c, hips=(-16, 0, 4 * sn),
                     hip_L=(-50 + 10 * sn, -10, 0), knee_L=(80, 0, 0),
                     hip_R=(-50 - 10 * sn, 10, 0), knee_R=(80, 0, 0))

    flinch = with_(s, abdomen=(-14, 0, 0), chest=(-24, 0, 0), head=(-26, 0, 0),
                   shoulder_L=(-60, -40, 0), elbow_L=(-90, 0, 0),
                   shoulder_R=(-60, 40, 0), elbow_R=(-90, 0, 0))

    return [
        Clip("idle", 8, 6, True, idle, overlap=0.02),
        h.stride(shuffle, K, fps=7, bounce=0.01, low=0.22),
        h.shot("quench", 10, 12, [
            (0.0, s, o(0, 0, 0)),
            (0.25, flinch, o(0, 0.06, 0.02), "out"),
            (0.6, c, o(0, 0, -0.24), "in"),
            (1.0, c, o(0, 0, -0.22))], overlap=0.0),
    ] + h.hit_and_death(lambda b=0.0: hot.crouch(), K)
