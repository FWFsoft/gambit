"""The Venoxarid thugs' motion as data (anim.py), shared by the grunt and the
elite. The starting point is the code-posed clips in _venox_thug.py, solved
for the body; once a human has saved from the pose editor,
art/models/<Name>.anim.json replaces it.

An actor module passes itself in and must define:

    NAME, MODEL, HEIGHT, YAW, HEAD_TURN, FIT   the body (as for forge actors)
    SIZE                  the body's size relative to the grunt (root offsets)
    stand_pose(), code_clips()   optional: a body with its own rest stance and
                          code-posed clips (the diver); else the thug's
    ATTACK_NAMES          optional: the attack's control names, one per key
    ATTACK_FRAMES         the attack's keys: code-pose key index -> frame
    FIST_DEG, FIST_AXIS   how the fingers close: up to FIST_DEG at each
                          knuckle and middle joint, about FIST_AXIS[side]
                          (the axis that carries them into this model's palm;
                          R mirrors L)
    LOOSE                 (left, right) grip of controls not in GRIPS
    GRIPS                 control name -> (left, right) grip, 0 open, 1 a fist

and wires its build(), joint_table(), rig(), stance(), clips() to the
functions here. The grunt (venoxarid_grunt.py) is the worked example; to make a
new thug data-driven, copy it and change the constants, then:

    pose_editor.py <actor> out.html --ref attack:4=<wind-up>.glb=Wind-up ...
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


def build(a):
    m = Model(a.NAME)
    skin.attach(m, os.path.join(thug.REPO, a.MODEL), a.HEIGHT, a.FIT,
                yaw=a.YAW, hands=True)
    return m, stance(a)


_TABLES = {}


def joint_table(a):
    """This body's joints as [(name, parent, rest position)], for the rig.
    The same positions build() gives the model."""
    if a.NAME not in _TABLES:
        data = skin.prepare(os.path.join(thug.REPO, a.MODEL), a.HEIGHT, a.FIT,
                            yaw=a.YAW, log=lambda *x: None, hands=True)
        bpy.data.objects.remove(data["obj"], do_unlink=True)
        _TABLES[a.NAME] = [(n, p, tuple(float(c) for c in data["rest_pos"][n]))
                           for n, p in data["skeleton"]]
    return _TABLES[a.NAME]


def rig(a):
    return _rig.Rig(joint_table(a))


def stance(a):
    if hasattr(a, "stand_pose"):          # a body with its own rest stance
        return a.stand_pose()
    return thug.straighten(thug.stand(), a.HEAD_TURN)


def fist(a, side, k):
    """Finger angles for a hand closed k of the way."""
    from mathutils import Matrix, Vector
    if abs(k) < 1e-6:
        return (0.0, 0.0, 0.0)
    e = Matrix.Rotation(math.radians(a.FIST_DEG * k), 3,
                        Vector(a.FIST_AXIS[side]).normalized()).to_euler("XYZ")
    return tuple(math.degrees(x) for x in e)


def add_grips(a, data):
    """Close the hands on every control that does not set its fingers."""
    for name, c in data["controls"].items():
        if "j:fingers_L" in c:
            continue
        for side, k in zip("LR", a.GRIPS.get(name, a.LOOSE)):
            angles = [round(x, 3) for x in fist(a, side, k)]
            c[f"j:fingers_{side}"] = angles
            c[f"j:tips_{side}"] = list(angles)
    return data


def current(a):
    """The saved animation if there is one, else the starting point."""
    data = add_grips(a, anim.load(os.path.join(thug.REPO, a.MODEL))
                     or animation(a))
    anim.check(data)
    return data


def clips(a):
    return anim.bake(current(a), rig(a), stance(a))


def animation(a):
    """The code-posed clips, solved for this body as controls. The attack
    gets one control per key (wind-up, strike, follow-through) so a human
    can pose it; the rest get one control per frame, which reproduces them."""
    r = rig(a)
    base = stance(a)
    out = anim.Builder()
    code = a.code_clips() if hasattr(a, "code_clips") else \
        thug.clips(a.SIZE, a.HEAD_TURN)
    for c in code:
        if c.name == "attack":
            assert len(c.keys) == len(a.ATTACK_FRAMES), "attack keys changed"
            names = getattr(a, "ATTACK_NAMES",
                            ("guard", "windup", "strike", "follow", "guard"))
            assert len(names) == len(c.keys), "attack names changed"
            keys = []
            for k, frame, label in zip(c.keys, a.ATTACK_FRAMES, names):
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
