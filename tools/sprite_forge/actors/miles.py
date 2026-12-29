"""MILES, the Overmind (Winger). Body from art/models/MILES.glb; his
keyboard is art/models/MILESKeyboard.glb.

Shape brief: a hooded hacker in an oversized cream parka, gas-mask
respirator, cargo pants and chunky orange-soled sneakers. The keyboard is
the signature piece: he holds it in front of his belly like a tray and is
always typing, so his outline has a flat slab at the waist that nobody
else has. Shoulders hunched, head down over the keys.

Kit (Character Concepts doc):
  attack     White Hat/Black Hat: he dives into a target (code takes him
             off the field): a forward plunge, arms out, into the screen.
  secondary  Exploit (hold): typing furiously, keyboard up at the chest.
  special    Man-in-the-Middle: arms flung wide, keyboard raised in one
             hand, the other pointing.
  mobility   XSS: slam the enter key and drop into the network: a crouch
             that sinks.
"""

import math
import os

from forge import Model
import _hero as h
from _hero import with_
import skin
import _mixamo_kit as mk

NAME = "MILES"
MODEL = "art/models/MILES.glb"
KEYBOARD = "art/models/MILESKeyboard.glb"
HEIGHT = 1.59                        # 4'8" plus the hood; forge units to the mesh top; Wade's 6'1" = 1.95 (height chart, 2026-12-28)
YAW = 0.0
STYLE = "ink"
RIM = (255, 220, 0)                  # his bright yellow
CELL = (184, 168, 132)
K = HEIGHT / 1.95

FIT = skin.load_fit(os.path.join(h.REPO, MODEL))


def build():
    m = Model(NAME)
    skin.attach(m, os.path.join(h.REPO, MODEL), HEIGHT, FIT, yaw=YAW, mixamo=True)
    a = m.rest_world("abdomen")
    # Held up under his hands at chest height, keys tipped toward the game
    # camera so it reads as a keyboard at a glance (Clarity), as in his
    # splash. (The 2026-12-29 model, from that splash, is built standing on
    # edge with its keys facing -y.)
    c = m.rest_world("chest")
    h.prop(m, KEYBOARD, "kb", "abdomen", (a[0], c[1] - 0.24, c[2] - 0.02),
           0.55, turn=(-60, 0, 0))
    return m, stand()


def typing(breath=0.0, tap=0.0):
    """Hands on the keys: forearms forward, elbows in. `tap` (-1..1)
    alternates the hands."""
    return {
        "shoulder_L": (-34 - 4 * tap, -10, 0), "elbow_L": (-62 + 6 * tap, 0, 0),
        "shoulder_R": (-34 + 4 * tap, 10, 0), "elbow_R": (-62 - 6 * tap, 0, 0),
    }


def stand(breath=0.0, tap=0.0):
    """Hunched over the keyboard, head down, knees soft."""
    p = {
        "kb": (0, 0, 0),
        "hips": (-2, 0, 0),
        "abdomen": (6 + 1 * breath, 0, 0),
        "chest": (10 + 2 * breath, 0, 0),
        "neck": (6, 0, 0),
        "head": (14, 0, 0),
        "hip_L": (-4, -4, -4), "knee_L": (8, 0, 0), "ankle_L": (-2, 2, 0),
        "hip_R": (-4, 4, 4), "knee_R": (8, 0, 0), "ankle_R": (-2, -2, 0),
    }
    p.update(typing(breath, tap))
    return p


def o(x, y, z):
    return (x * K, y * K, z * K)


# Mixamo takes (2026-12-29, the human: the keyboard comes out only while he
# types; everything else is a normal body). clip: (take, kind). Retargeted
# with mixamo.py into art/models/mocap/MILES_<take>.json.
MIXAMO = {
    "idle": ("idle2", "loop"),
    "run": ("run", "loop"),               # the Running take Wade's run uses
    "attack": ("dive", "shot"),           # White Hat/Black Hat: the plunge
    "mobility": ("crouch", "shot"),       # XSS: drop into the network
    "hit": ("hit", "shot"),
    "death": ("death", "fall"),
}
NO_KB = (0, 0, 0, 0.0)                    # scale 0 hides the keyboard


def joint_table():
    return mk.joint_table(NAME, MODEL, HEIGHT, FIT, yaw=YAW, mixamo=True)


def clips():
    from forge import Clip, Key
    s = stand()

    def hammer(t):
        return with_(stand(0.0, t), chest=(4, 0, 0), head=(6, 0, 0),
                     kb=(-20, 0, 0),
                     shoulder_L=(-50 - 6 * t, -12, 0), elbow_L=(-80, 0, 0),
                     shoulder_R=(-50 + 6 * t, 12, 0), elbow_R=(-80 + 8 * t, 0, 0),
                     fingers_L=(-35, 0, 0), tips_L=(-30, 0, 0),
                     fingers_R=(-35, 0, 0), tips_R=(-30, 0, 0))

    spread = with_(s, chest=(-10, 0, 0), head=(-10, 0, 0), kb=NO_KB,
                   shoulder_L=(-80, -70, 0), elbow_L=(-10, 0, 0),
                   shoulder_R=(-80, 70, 0), elbow_R=(-10, 0, 0),
                   fingers_L=(-5, 0, 0), tips_L=(-5, 0, 0),
                   fingers_R=(-5, 0, 0), tips_R=(-5, 0, 0))     # both hands flung open
    no_kb = lambda p, u: dict(p, kb=NO_KB)
    home, z = mk.pose_at(NAME, "idle2", 0, {"kb": NO_KB})
    out = []
    for name, (take, kind) in MIXAMO.items():
        if kind == "loop":
            out.append(mk.loop(name, NAME, take, 10 if name == "run" else 16,
                               post=no_kb))
        else:
            out.append(mk.shot(name, NAME, take, home, z, post=no_kb,
                               blend="in" if kind == "fall" else "both"))
    # Typing (hold): the one clip with the keyboard out.
    out.append(h.shot("secondary", 8, 16, [(i / 8, hammer((-1) ** i), o(0, 0, 0), "linear")
                                           for i in range(9)], overlap=0.0))
    out.append(h.shot("special", 8, 12, [
        (0.0, dict(home), o(0, 0, 0)),
        (0.35, spread, o(0, 0, 0.02), "out"),
        (0.75, spread, o(0, 0, 0.02)),
        (1.0, dict(home), o(0, 0, 0))]))
    return out
