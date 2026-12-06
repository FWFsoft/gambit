"""Venoxarid grunt: the street thug. Body from art/models/VenoxaridGrunt.glb.

Shape brief: a hero-sized brawler, upright and slouched. The swept-back
green crest is the top of his outline; the open purple vest and baggy
striped track pants make the middle. The starting motion is in
_venox_thug.py.

His motion is data (anim.py), like Kade's and El Presidente's: controls that
say where the hips, hands and feet are, and the clips that use them. The
shared code is _venox_data.py; once a human has saved from the pose editor,
art/models/VenoxaridGrunt.anim.json replaces the code-posed starting point.

The attack is keyed on the client's telegraph: it holds frames 0..4 (45% of
the clip) for the server's wind-up, then plays 4..8 as the strike. So the
wind-up is key 4, the hit is key 5 and the follow-through is key 6; frames
1-3 and 7 are the in-betweens. The three posed Meshy models in art/models/refs
(GruntPunch1..3) are the references for those three keys:

    pose_editor.py venoxarid_grunt out.html \\
        --ref attack:4=art/models/refs/GruntPunch1.glb=Wind-up \\
        --ref attack:5=art/models/refs/GruntPunch2.glb=Strike \\
        --ref attack:6=art/models/refs/GruntPunch3.glb=Follow-through
"""

import os

import _venox_data as data
import _venox_thug as thug
import skin

NAME = "VenoxaridGrunt"
MODEL = "art/models/VenoxaridGrunt.glb"
SIZE = 1.0
HEIGHT = 1.95                        # the average hero (Wade 1.95, Nolan 1.9)
YAW = 0.0
# Degrees the model's head is turned to its own left in the A-pose; the
# poses turn it back (measured by eye from the fit render; tune by looking).
HEAD_TURN = 18.0
STYLE = "ink"
RIM = (150, 232, 64)                 # Venoxarid acid green
CELL = (176, 156, 128)               # the heroes' cell

# Joint positions: art/models/<Name>.fit.json (placed by a human in the
# joint editor, fit.py --editor).
FIT = skin.load_fit(os.path.join(thug.REPO, MODEL))

# The attack's keys: code-pose key index -> frame. See the module docstring.
ATTACK_FRAMES = (0, 4, 5, 6, 8)

# Closing the hands (skin hands=True): the fingers fold at the knuckles and
# again at the middle joints, each by up to FIST_DEG, about FIST_AXIS (the
# axis that carries them into this model's palm; R mirrors L). Tested on this
# model's rest pose: the opposite axes hook the fingers out like claws.
FIST_DEG = 80.0
FIST_AXIS = {"L": (-1.0, -1.0, 0.0), "R": (-1.0, 1.0, 0.0)}
# How closed each hand is (0 open, 1 a fist) in the controls that are not
# listed: a loose, half-curled hand, like a thug's.
LOOSE = (0.3, 0.3)
GRIPS = {                       # control -> (left, right)
    # Left hand half-curled, measuring the distance. The clip's overlap lags
    # the fingers behind the arm by about a frame and a half, so a hand that
    # is open at the wind-up is still open at the hit.
    "attack windup": (0.5, 1.0),
    "attack strike": (1.0, 1.0),
    "attack follow": (0.9, 0.9),
}


def _me():
    import sys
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
