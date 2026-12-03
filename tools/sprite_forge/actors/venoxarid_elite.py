"""Venoxarid elite: the enforcer. Body from art/models/VenoxaridElite.glb.

Shape brief: the grunt's boss, one and a half times his height and twice
his width. Spiked leather shoulders and gauntlets square off the outline,
and the glowing venom tank on his back with its hose is the signature
piece: it shows over his shoulder from every side.

His motion is data (anim.py), the grunt's way (see _venox_data.py and
venoxarid_grunt.py): the code-posed clips in _venox_thug.py are the starting
point, and art/models/VenoxaridElite.anim.json, once a human has saved from
the pose editor, replaces them. The attack keys on the client's telegraph:
wind-up on frame 4, the hit on 5, the follow-through on 6. The three posed
Meshy models in art/models/refs (ElitePunch1..3) are the references:

    pose_editor.py venoxarid_elite out.html \\
        --ref attack:4=art/models/refs/ElitePunch1.glb=Wind-up \\
        --ref attack:5=art/models/refs/ElitePunch2.glb=Mid-punch \\
        --ref attack:6=art/models/refs/ElitePunch3.glb=Overshot
"""

import os
import sys

import _venox_data as data
import _venox_thug as thug
import skin

NAME = "VenoxaridElite"
MODEL = "art/models/VenoxaridElite.glb"
SIZE = 1.5                           # times the grunt
HEIGHT = 1.95 * SIZE
YAW = 0.0
# Degrees the model's head is turned to its own left in the A-pose; the
# poses turn it back (measured by eye from the fit render; tune by looking).
HEAD_TURN = 12.0
STYLE = "ink"
RIM = (190, 255, 60)                 # the venom tank's glow
CELL = (264, 234, 192)               # the grunt's cell, times SIZE

# Joint positions: art/models/<Name>.fit.json (placed by a human in the
# joint editor, fit.py --editor).
FIT = skin.load_fit(os.path.join(thug.REPO, MODEL))

# The attack's keys: code-pose key index -> frame.
ATTACK_FRAMES = (0, 4, 5, 6, 8)

# Closing the hands: the grunt's axis as the starting guess. Not yet checked
# on this model's rest pose: look at a closed hand (see the grunt's notes in
# docs/design/DECISIONS.md) before trusting it.
FIST_DEG = 80.0
FIST_AXIS = {"L": (-1.0, -1.0, 0.0), "R": (-1.0, 1.0, 0.0)}
LOOSE = (0.3, 0.3)
GRIPS = {
    "attack windup": (0.5, 1.0),
    "attack strike": (1.0, 1.0),
    "attack follow": (0.9, 0.9),
}


def _me():
    return sys.modules[__name__]


def build():
    return data.build(_me())


def joint_table():
    return data.joint_table(_me())


def rig():
    return data.rig(_me())


def stance():
    return data.stance(_me())


def current():
    return data.current(_me())


def animation():
    return data.animation(_me())


def clips():
    return data.clips(_me())
