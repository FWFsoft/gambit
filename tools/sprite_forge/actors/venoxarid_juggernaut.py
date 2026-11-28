"""Venoxarid juggernaut: never stop hitting it. Body from
art/models/VenoxaridJuggernaut.glb; once its armour is breached the game
swaps to venoxarid_juggernaut_breached.py (VenoxaridJuggernautBreached).

Shape brief: a huge enforcer, 2x a hero, upright and top-heavy, in riot
armour bolted from scrap: a purple chest slab with the gang's glyph,
square stacked pauldrons, plated forearms and shins, a crest of spines
over a tusked face. Venom-green veins glow in the seams. Flat plates where
the Elite has spikes and a tank: it is a wall, not a brawler.

Clips (New Enemy Models brief, "Juggernaut"): idle, run (the slow march),
attack (overhead two-handed swing; the first 45% is the telegraph), hit,
death. Its stagger and regenerate belong to the breached sheet.
"""

import os

from forge import Model
import _hero as h
from _hero import with_
import skin

NAME = "VenoxaridJuggernaut"
MODEL = "art/models/VenoxaridJuggernaut.glb"
HEIGHT = 3.3                         # 2x a hero
YAW = 0.0
STYLE = "ink"
RIM = (150, 232, 64)                 # the veins' venom green
CELL = (300, 300, 236)
K = HEIGHT / 1.95

FIT = skin.load_fit(os.path.join(h.REPO, MODEL))


def build():
    m = Model(NAME)
    skin.attach(m, os.path.join(h.REPO, MODEL), HEIGHT, FIT, yaw=YAW)
    return m, stand()


def stand(breath=0.0):
    """Upright, chest out, arms hanging a little wide of the plates."""
    return {
        "hips": (0, 0, 0),
        "abdomen": (2 + 1 * breath, 0, 0),
        "chest": (2 + 2 * breath, 0, 0),
        "neck": (-4, 0, 0),
        "head": (-2, 0, 0),
        "shoulder_L": (-6, -14 - 2 * breath, 0), "elbow_L": (-24, 0, 0),
        "shoulder_R": (-6, 14 + 2 * breath, 0), "elbow_R": (-24, 0, 0),
        "hip_L": (-6, -8, -4), "knee_L": (8, 0, 0), "ankle_L": (-2, 6, 0),
        "hip_R": (-6, 8, 4), "knee_R": (8, 0, 0), "ankle_R": (-2, -6, 0),
    }


def o(x, y, z):
    return (x * K, y * K, z * K)


def clips():
    s = stand()
    march = h.run_pose(stand, lean=6, arm=18, leg=22, knee=36, twist=4)

    lift = with_(s, chest=(-12, 0, 0), head=(-10, 0, 0),
                 shoulder_L=(-170, 20, 0), elbow_L=(-50, 0, 0),
                 shoulder_R=(-170, -20, 0), elbow_R=(-50, 0, 0),
                 hip_L=(-16, -8, 0), knee_L=(16, 0, 0))
    chop = with_(s, hips=(-14, 0, 0), abdomen=(20, 0, 0), chest=(28, 0, 0),
                 shoulder_L=(-60, 10, 0), elbow_L=(-10, 0, 0),
                 shoulder_R=(-60, -10, 0), elbow_R=(-10, 0, 0),
                 hip_L=(-40, -8, 0), knee_L=(50, 0, 0),
                 hip_R=(-20, 8, 0), knee_R=(40, 0, 0))

    return [
        h.breathe(stand, K, fps=6),
        h.stride(march, K, fps=8, bounce=0.02),
        h.shot("attack", 12, 12, [
            (0.0, s, o(0, 0, 0)),
            (0.45, lift, o(0, 0.06, 0.02), "out"),
            (0.6, chop, o(0, -0.12, -0.12), "in"),
            (0.8, chop, o(0, -0.12, -0.13)),
            (1.0, s, o(0, 0, 0))], overlap=0.02),
    ] + h.hit_and_death(stand, K)
