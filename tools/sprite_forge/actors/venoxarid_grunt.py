"""Venoxarid grunt: the street thug. Body from art/models/VenoxaridGrunt.glb.

Shape brief: a hero-sized brawler, upright and slouched. The swept-back
green crest is the top of his outline; the open purple vest and baggy
striped track pants make the middle. The starting motion is in
_venox_thug.py.

His motion is data (anim.py), like Kade's and El Presidente's: controls that
say where the hips, hands and feet are, and the clips that use them. The
starting point is the code-posed motion in _venox_thug.py, solved for this
body. Once a human has saved from the pose editor,
art/models/VenoxaridGrunt.anim.json replaces it. The Elite still plays the
code-posed clips (venoxarid_elite.py).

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

import math
import os

import bpy

import _rig
import _venox_thug as thug
import anim
import forge
from forge import Model
import skin

NAME = "VenoxaridGrunt"
MODEL = "art/models/VenoxaridGrunt.glb"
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


def build():
    m = Model(NAME)
    skin.attach(m, os.path.join(thug.REPO, MODEL), HEIGHT, FIT, yaw=YAW,
                hands=True)
    return m, stance()


_TABLE = None


def joint_table():
    """This body's joints as [(name, parent, rest position)], for the rig.
    The same positions build() gives the model."""
    global _TABLE
    if _TABLE is None:
        data = skin.prepare(os.path.join(thug.REPO, MODEL), HEIGHT, FIT,
                            yaw=YAW, log=lambda *a: None, hands=True)
        bpy.data.objects.remove(data["obj"], do_unlink=True)
        _TABLE = [(n, p, tuple(float(c) for c in data["rest_pos"][n]))
                  for n, p in data["skeleton"]]
    return _TABLE


def rig():
    return _rig.Rig(joint_table())


def stance():
    return thug.straighten(thug.stand(), HEAD_TURN)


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


def fist(side, k):
    """Finger angles for a hand closed k of the way."""
    from mathutils import Matrix, Vector
    if abs(k) < 1e-6:
        return (0.0, 0.0, 0.0)
    e = Matrix.Rotation(math.radians(FIST_DEG * k), 3,
                        Vector(FIST_AXIS[side]).normalized()).to_euler("XYZ")
    return tuple(math.degrees(a) for a in e)


def add_grips(data):
    """Close the hands on every control that does not set its fingers."""
    for name, c in data["controls"].items():
        if "j:fingers_L" in c:
            continue
        for side, k in zip("LR", GRIPS.get(name, LOOSE)):
            angles = [round(a, 3) for a in fist(side, k)]
            c[f"j:fingers_{side}"] = angles
            c[f"j:tips_{side}"] = list(angles)
    return data


def current():
    """The saved animation if there is one, else the starting point."""
    data = add_grips(anim.load(os.path.join(thug.REPO, MODEL)) or animation())
    anim.check(data)
    return data


def clips():
    return anim.bake(current(), rig(), stance())


def animation():
    """The code-posed clips, solved for this body as controls. The attack
    gets one control per key (wind-up, strike, follow-through) so a human
    can pose it; the rest get one control per frame, which reproduces them."""
    r = rig()
    base = stance()
    out = anim.Builder()
    for c in thug.clips(head_turn=HEAD_TURN):
        if c.name == "attack":
            assert len(c.keys) == len(ATTACK_FRAMES), "attack keys changed"
            names = ("guard", "windup", "strike", "follow", "guard")
            keys = []
            for k, frame, label in zip(c.keys, ATTACK_FRAMES, names):
                ctl = r.control({**base, **k.pose}, k.offset)
                out.control(ctl, f"attack {label}" if label != "guard"
                            else "guard")
                keys.append((frame, ctl, k.ease, tuple(k.rot)))
        else:
            keys = []
            for f in range(c.frames):
                t = f / c.frames if c.loop else f / max(1, c.frames - 1)
                pose, off, rot = forge.sample(c, t, base)
                keys.append((f, r.control(pose, off), "linear", tuple(rot)))
            if c.loop:
                keys.append((c.frames, keys[0][1], "linear", keys[0][3]))
        out.clip(c.name, c.frames, c.fps, c.loop, c.overlap, keys)
    return out.data()
