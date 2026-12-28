"""Valthor, the Sovereign (Defender). Body from art/models/Valthor.glb.

Shape brief: a white-haired commander in a long, high-collared royal blue
greatcoat with gold buttons and belt, a glowing visor, armoured gauntlets.
He stands like he owns the ground: chest out, chin up, left fist planted
on his hip with the elbow jutting out, the right gauntlet hanging
clenched and a little forward.

His auto (`attack`) is a keyed gauntlet thrust. The rest of his buttons are
Mixamo takes, cut down to his manner: see KIT.
"""

import json
import math
import os

from mathutils import Euler

from forge import Clip, Key, Model
import _hero as h
from _hero import with_
import skin

NAME = "Valthor"
MODEL = "art/models/Valthor.glb"
HEIGHT = 2.0
YAW = 0.0
STYLE = "ink"
RIM = (190, 200, 210)                # his silver
CELL = (188, 172, 136)
K = HEIGHT / 1.95

FIT = skin.load_fit(os.path.join(h.REPO, MODEL))


def build():
    m = Model(NAME)
    skin.attach(m, os.path.join(h.REPO, MODEL), HEIGHT, FIT, yaw=YAW)
    return m, stand()


def stand(breath=0.0):
    """Feet apart, chest out, left fist on the hip, right gauntlet
    clenched at his side."""
    return {
        "hips": (0, 0, 0),
        "abdomen": (-4 + 1 * breath, 0, 0),
        "chest": (-6 + 2 * breath, 0, 0),
        "neck": (2, 0, 0),
        "head": (-6, 0, 0),
        "shoulder_L": (6, -42 - 2 * breath, 0), "elbow_L": (-100, 0, 0),
        "shoulder_R": (-12, 10 + 2 * breath, 0), "elbow_R": (-24, 0, 0),
        "hip_L": (-2, -8, -4), "knee_L": (2, 0, 0), "ankle_L": (0, 6, 0),
        "hip_R": (-2, 8, 4), "knee_R": (2, 0, 0), "ankle_R": (0, -6, 0),
    }


def o(x, y, z):
    return (x * K, y * K, z * K)


# ---------------------------------------------------------------------------
# His twelve buttons (docs/design/valthor-kit.md), from Mixamo's magic pack
# ---------------------------------------------------------------------------
# The takes are Isaac's and Zephyr's (art/models/mocap), and Zephyr plays most
# of them whole. Played the same way he would read as Zephyr in a blue coat,
# so he takes only what a ruler would lift: his feet stay planted and, for a
# one-handed gesture, his left fist stays on his hip. The exceptions bend the
# knee to the ground he is claiming.
#
# clip: (take, first and last frame of it, the parts it moves, frames, fps).
ARM = ("shoulder_R", "elbow_R", "wrist_R")
BOTH = ARM + ("shoulder_L", "elbow_L", "wrist_L")
STANDING = -0.11            # the hips of someone just standing, in these takes
KIT = {
    "iron": ("Isaac_m1h_02", (11, 28), ARM, 7, 16),          # Q: a hard shove
    "blood": ("Isaac_m1h_03", (14, 36), ARM, 7, 16),         # W: torn up and out
    "abyss": ("Isaac_cast1h", (14, 34), ARM, 7, 16),         # E: the raised hand
    "aegis": ("Isaac_block_start", (3, 15), BOTH, 7, 16),    # Shift+W
    "portal": ("Isaac_m2h_05", (15, 56), None, 10, 14),      # Shift+Q: hauled up
    "domain": ("Isaac_area_01", (28, 52), None, 9, 14),     # Shift+D: struck down
    "regent": ("Isaac_area_02", (47, 68), BOTH, 9, 14),     # R: the relic thrown
    "spare": ("Isaac_cast2h", (26, 52), None, 10, 12),       # Shift+R: raised up
}


def take(name):
    """One KIT clip: the take's window, then back to his stance."""
    source, (first, last), moves, frames, fps = KIT[name]
    with open(os.path.join(h.REPO, f"art/models/mocap/{source}.json")) as f:
        film = json.load(f)["frames"][first:last + 1]
    ready = stand()
    acting = frames - 2                    # the rest is the way back
    keys = []
    for i in range(acting):
        shot = film[round(i * (len(film) - 1) / (acting - 1))]
        pose = {j: tuple(v) for j, v in shot["pose"].items()}
        off = (0.0, 0.0, shot["offset"][2] - STANDING)
        if moves:
            # The turn his hips made goes into his waist, so the gesture still
            # points where it did with his feet where they were.
            waist = turned(pose["hips"]) @ turned(pose["abdomen"])
            pose = {j: pose[j] for j in ("chest", "neck", "head") + moves}
            pose["abdomen"] = tuple(math.degrees(a) for a in waist.to_euler("XYZ"))
            off = o(0, 0, 0)
        keys.append(Key(i / (frames - 1), {**ready, **pose}, off, ease="linear"))
    keys.append(Key(1.0, ready, o(0, 0, 0)))
    return Clip(name, frames, fps, False, keys)


def turned(degrees):
    return Euler([math.radians(a) for a in degrees], "XYZ").to_matrix()


def clips():
    s = stand()
    march = h.run_pose(lambda b=0.0: with_(stand(b), shoulder_L=(0, -10, 0),
                                           shoulder_R=(0, 10, 0)),
                       lean=4, arm=30, leg=32, knee=56)

    draw = with_(s, chest=(-4, 0, -20), hips=(0, 0, -10),
                 shoulder_R=(10, 30, 0), elbow_R=(-110, 0, 0),
                 shoulder_L=(-20, -20, 0), elbow_L=(-40, 0, 0))
    thrust = with_(s, chest=(6, 0, 16), hips=(0, 0, 10),
                   shoulder_R=(-90, 4, 0), elbow_R=(-4, 0, 0),
                   shoulder_L=(10, -24, 0), elbow_L=(-50, 0, 0),
                   hip_L=(-26, -8, 0), knee_L=(24, 0, 0))

    return [
        h.breathe(stand, K),
        h.stride(march, K, fps=11),
        h.shot("attack", 7, 14, [
            (0.0, s, o(0, 0, 0)),
            (0.4, draw, o(0, 0.03, 0)),
            (0.6, thrust, o(0, -0.06, -0.02), "out"),
            (1.0, s, o(0, 0, 0))]),
    ] + [take(name) for name in KIT] + h.hit_and_death(stand, K)
