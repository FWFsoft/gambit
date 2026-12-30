"""Volgore, the Berserker (Defender). Body from art/models/Volgore.glb.

Shape brief: a roaring mountain of muscle in camouflage cargo pants and
combat boots, blue war paint over orange skin, a short blue mohawk,
heavy wrist wraps. He is the widest human in the cast: shoulders and
arms make a broad triangle, and he stands hunched forward with the arms
hanging wide and the fists half-closed, mouth open, ready to grab.

Kit (src/ArenaData.cpp):
  attack     Hamstring: a low backhand swing across the shins.
  secondary  Hooked (hold): reach out with both hands, then haul back
             into his chest; the first 45% is the reach held while
             charging.
  special    Ferocious Bellow: chest up, arms flung back, roaring.
  mobility   Rage Unending: he beats his chest, two blows, and goes
             Berserk.
"""

import os

from forge import Model
import _hero as h
import _rig
from _hero import with_
import skin
import _mixamo_kit as mk

NAME = "Volgore"
MODEL = "art/models/Volgore.glb"
HEIGHT = 2.36                        # 7'0" plus the topknot; forge units to the mesh top; Wade's 6'1" = 1.95 (height chart, 2026-12-28)
YAW = 0.0
STYLE = "ink"
RIM = (255, 50, 50)                  # his rage red
CELL = (220, 196, 152)
K = HEIGHT / 1.95

FIT = skin.load_fit(os.path.join(h.REPO, MODEL))
# The 2026-12-28 model (from the A-pose turnaround) has his mouth closed, so
# he needs no jaw joint. The earlier model was sculpted mid-roar and used
# skin's jaw={...} to close it.
JAW = None


HOOK = "art/models/VolgoreHook.glb"
LINK = "art/models/VolgoreChainLink.glb"
HOOK_SIZE = 0.50      # longest side, forge units (he is 2.2): a big meat hook
LINK_SIZE = 0.12      # one link; heavy, so it reads at sprite size
LINKS = 5             # hanging from the fist to the hook's eye
LINK_STEP = 0.72      # links interlock: each pivot this far down the last

# The hanging chain: pivots c1..c3 and the hook's eye. c1 is turned against
# the arm so the chain hangs plumb (hang()); the rest lag on springs, so a
# swing ripples down the chain and the hook whips last.
CHAIN = ["c1", "c2", "c3", "c4", "c5", "hook_eye"]
FOLLOW = {
    "c2": ("c1", 1.0, 140.0, 9.0, 0.0),
    "c3": ("c2", 1.0, 120.0, 8.0, 0.0),
    "c4": ("c3", 1.0, 110.0, 7.5, 0.0),
    "c5": ("c4", 1.0, 100.0, 7.0, 0.0),
    "hook_eye": ("c5", 1.0, 90.0, 6.0, 0.0),
}
ARM_R = ("hips", "abdomen", "chest", "shoulder_R", "elbow_R", "wrist_R")
ARMS = [f"{j}_{s}" for j in ("shoulder", "elbow", "wrist") + skin.HAND_JOINTS
        for s in "LR"]
# His back and flanks follow the chest, not the arms: bone heat let the
# arms recruit his lats and back, which stretched in the sweeps and lashes
# (the human, 2026-12-29). Anything farther than 0.16 (his arm's own
# thickness) from every arm bone hands its arm share to the chest.
FLOORS = ((ARMS, 2.0 * HEIGHT, "chest", 0.16),)


def build():
    m = Model(NAME)
    skin.attach(m, os.path.join(h.REPO, MODEL), HEIGHT, FIT, yaw=YAW, jaw=JAW, floors=FLOORS,
                mixamo=True)
    import numpy as np
    # The chain leaves the bottom of the closed fist: the knuckles, a little
    # below (the fingers fold up round it).
    top = np.array(m.rest_world("middle1_R")) + np.array((0.0, 0.0, -0.05))
    down = np.array((0.0, 0.0, -1.0))
    step = LINK_SIZE * LINK_STEP
    parent = "wrist_R"
    for i, name in enumerate(CHAIN[:-1]):
        pivot = top + down * step * i
        m.joint(name, parent, tuple(pivot))
        # Each link turned a quarter from the last, as a real chain hangs.
        h.prop(m, LINK, f"link{i + 1}", name, tuple(pivot + down * LINK_SIZE * 0.5),
               LINK_SIZE, turn=(0, 0, 90 * (i % 2)), material="chain")
        parent = name
    eye = top + down * step * LINKS
    m.joint("hook_eye", parent, tuple(eye))
    h.prop(m, HOOK, "hook", "hook_eye", tuple(eye + down * HOOK_SIZE * 0.5),
           HOOK_SIZE, material="hook")
    return m, stand()


def hang(pose):
    """Turn c1 so the chain hangs straight down whatever the arm does: the
    arm's world rotation (hips to wrist, composed as the forge composes
    them: XYZ Euler, each joint's turn in its parent's frame) inverted."""
    import math
    from mathutils import Euler, Matrix
    world = Matrix.Identity(3)
    for j in ARM_R:
        r = pose.get(j, (0, 0, 0))
        world = world @ Euler([math.radians(a) for a in r[:3]], "XYZ").to_matrix()
    e = world.inverted().to_euler("XYZ")
    pose["c1"] = tuple(math.degrees(a) for a in e)
    return pose


def stand(breath=0.0, shift=0.0, sway=0.0):
    """His idle stance, from the human's isometric pose reference
    (2026-12-01): planted wide, his left foot forward and out, the right
    back, knees soft; the torso upright with the chest out and the chin
    tucked into a scowl; both arms hanging out from his sides (the lats
    push them out), elbows a little bent, both hands fists, the right one
    holding the chain so the hook hangs by his ankle. Each leg keeps
    hip + knee + ankle = 0 so the feet stay flat. breath 0..1 heaves the
    chest; shift -1..1 rocks
    his weight between his feet (the spine counters it so the head stays
    level); sway -1..1 swings the hook arm."""
    return hang({
        "hips": (0, 2 * shift, 8 + 2 * shift),
        "abdomen": (4 + 2 * breath, -1.5 * shift, -3),
        "chest": (2 + 3 * breath, -1.5 * shift, -4 - 2 * shift),
        "neck": (-2 - 2 * breath, 0, 0),
        "head": (8 + 2 * breath, 1 * shift, 0),
        "shoulder_L": (-14 + 2 * breath, -28 - 4 * breath, 0),
        "elbow_L": (-24 - 3 * breath, 0, 0),
        "shoulder_R": (-4 + 6 * sway, 24 + 4 * breath, 0),
        "elbow_R": (-20 - 4 * sway, 0, 0),
        # Front leg (his left), forward and out; back leg (right) behind.
        "hip_L": (-22 - 2 * shift, -9, -14), "knee_L": (30 + 4 * shift, 0, 0),
        "ankle_L": (-8 - 2 * shift, 9, 0),
        "hip_R": (4 + 2 * shift, 6, 10), "knee_R": (18 - 4 * shift, 0, 0),
        "ankle_R": (-22 + 2 * shift, -6, 0),
        "fingers_R": (-80, 0, 0), "tips_R": (-90, 0, 0),
        "fingers_L": (-80, 0, 0), "tips_L": (-90, 0, 0),
    })


_TABLE = None


def joint_table():
    """The humanoid joints and their rest positions, for the rig: the same
    positions build() gives the model."""
    global _TABLE
    if _TABLE is None:
        import bpy
        data = skin.prepare(os.path.join(h.REPO, MODEL), HEIGHT, FIT, yaw=YAW,
                            jaw=JAW, floors=FLOORS, mixamo=True, log=lambda *a: None)
        bpy.data.objects.remove(data["obj"], do_unlink=True)
        _TABLE = mk.table_of(data)
    return _TABLE


def rig():
    return _rig.Rig(joint_table())


def clips():
    """His whole kit is Mixamo takes (MOCAP_KIT). The hand-keyed clips were
    deleted on 2026-12-29 at the human's request: they read as a squat with
    the feet fanned out."""
    return mocap_kit()


# ---- motion capture (tools/sprite_forge/mixamo.py) -------------------------
# Mixamo animations retargeted onto his skeleton and saved as JSON. Each is
# sampled down to the game's frame rate; the jaw, fists and chain are laid
# on top as in his other clips.
# The whole kit from Mixamo, off the shelf (the human asked to see it,
# 2026-12-01), and since 2026-12-29 the only clips he has. name: (source, window of the source (0..1), frames,
# fps, loop, jaw open from..to as a fraction of the clip). The window cuts
# a long take down to the move itself; frames are sampled evenly in it.
MOCAP_KIT = {
    "idle": ("idle", (0.0, 1.0), 12, 6, True, (2.0, 2.0)),
    # Mutant Run (2026-12-29: the human called the old run trash): a heavy,
    # forward-driving brute's run instead of the squatting one.
    "run": ("mutant_run", (0.0, 1.0), 8, 11, True, (2.0, 2.0)),
    "hit": ("hit", (0.0, 0.6), 5, 14, False, (0.1, 0.6)),
    "death": ("death", (0.0, 1.0), 10, 10, False, (0.0, 0.4)),
    "lash": ("lash", (0.1, 0.75), 8, 14, False, (0.4, 0.7)),
    # Blood Price and Chain Sweep at about the take's own speed (the first
    # bake ran them 2-3x fast: the sweep read as a burst, not a spin).
    "blood_price": ("blood_price", (0.0, 1.0), 9, 10, False, (0.4, 0.8)),
    "sweep": ("sweep", (0.03, 0.5), 14, 10, False, (0.1, 0.6)),
    "cleave": ("cleave", (0.05, 0.85), 9, 14, False, (0.35, 0.7)),
    # Windows below were picked from the take's motion profile (where the
    # body actually moves), not by guessing.
    # His two ultimates are the biggest moves he has (the human, 2026-12-30).
    # Pressed: he rears all the way back, then slams down into a wide roar
    # and stays there. SPLICED below holds the parts.
    "into_red": ("SPLICE", None, 21, 24, False, (0.35, 0.95)),
    # The killing blow that does not kill him: he buckles, hangs there, then
    # tears himself back upright, roaring.
    "red_save": ("SPLICE", None, 28, 24, False, (0.45, 1.0)),
    # Gore (the human asked for its own move, 2026-12-30): he stabs the hooks
    # in, folds over them, then flings both arms wide and tears them apart.
    # The tear is GORE_TEAR_MS in include/config/VolgoreConfig.h.
    "gore": ("SPLICE", None, 17, 24, False, (0.3, 0.7)),
    "hook_throw": ("hook_throw", (0.0, 0.85), 10, 14, False, (0.4, 0.7)),
    # Chain Drag: the throw, a beat with his arm out while the chains bite,
    # then the whole body hauls them back.
    "drag": ("SPLICE", None, 20, 24, False, (0.35, 0.8)),
    "scar": ("scar", (0.3, 0.72), 9, 12, False, (2.0, 2.0)),
    "grit": ("grit", (0.0, 0.6), 8, 14, False, (2.0, 2.0)),
    "howl": ("battlecry", (0.15, 0.6), 11, 12, False, (0.2, 0.9)),
    "leap": ("leap", (0.0, 0.85), 12, 12, False, (0.4, 0.7)),
    "veins": ("veins", (0.0, 0.9), 9, 14, False, (0.5, 0.9)),
}


# Clips made of parts of his takes: (take, (from, to), frames). The parts run
# on into each other; a part whose window is one point is a held pose.
SPLICED = {
    "gore": [("cleave", (0.28, 0.38), 3), ("battlecry", (0.07, 0.10), 2),
             ("battlecry", (0.13, 0.19), 2), ("battlecry", (0.19, 0.21), 5),
             ("battlecry", (0.64, 0.86), 5)],
    "drag": [("hook_throw", (0.24, 0.38), 4), ("hook_throw", (0.38, 0.39), 3),
             ("into_red", (0.40, 0.60), 8), ("into_red", (0.60, 0.72), 5)],
    "into_red": [("into_red", (0.14, 0.33), 5), ("into_red", (0.33, 0.34), 1),
                 ("into_red", (0.42, 0.58), 4), ("into_red", (0.58, 0.60), 5),
                 ("into_red", (0.62, 0.78), 6)],
    "red_save": [("death", (0.12, 0.34), 8), ("death", (0.34, 0.35), 3),
                 ("battlecry", (0.16, 0.40), 5), ("battlecry", (0.40, 0.52), 7),
                 ("battlecry", (0.56, 0.80), 5)],
}


def _load_mocap(src):
    import json
    full = os.path.join(h.REPO, f"art/models/mocap/Volgore_{src}.json")
    if not os.path.exists(full):
        return None
    with open(full) as f:
        return json.load(f)


def mocap_clip(name, spec, ready):
    from forge import Clip, Key
    src, window, frames, fps, loop, (j0, j1) = spec
    if src == "SPLICE":
        return spliced_clip(name, spec, ready)
    w0, w1 = window
    data = _load_mocap(src)
    if data is None:
        return None
    all_frames = data["frames"]
    last = len(all_frames) - 1
    a, b = int(round(w0 * last)), int(round(w1 * last))
    count = frames if loop else frames
    keys = []
    for i in range(count + (1 if loop else 0)):
        u = i / count if loop else i / max(1, count - 1)
        fr = all_frames[min(last, int(round(a + (b - a) * (u if u < 1 else 0 if loop else 1))))]
        pose = dict(ready)
        pose.update({j: tuple(v) for j, v in fr["pose"].items()})
        pose["jaw"] = (12 if j0 <= u <= j1 else -38, 0, 0)
        # In place: the game moves him, so the sprite keeps no horizontal
        # travel; height is kept relative to the window's first frame (a
        # jump still leaves the ground and lands where it started).
        base = all_frames[a]["offset"]
        off = (0.0, 0.0, fr["offset"][2] - base[2])
        keys.append(Key(min(u, 1.0), pose, off, (0, 0, 0), "linear"))
    return Clip(name, frames, fps, loop, keys, overlap=0.0)


def spliced_clip(name, spec, ready):
    from forge import Clip, Key
    _, _, frames, fps, loop, (j0, j1) = spec
    parts = SPLICED[name]
    assert not loop and sum(p[2] for p in parts) == frames, name
    keys = []
    for take, (w0, w1), count in parts:
        data = _load_mocap(take)
        assert data, take
        all_frames = data["frames"]
        last = len(all_frames) - 1
        # Height is kept against the take's own standing first frame, so the
        # parts agree on where the floor is.
        floor = all_frames[0]["offset"][2]
        for i in range(count):
            fr = all_frames[int(round((w0 + (w1 - w0) * i / max(1, count - 1))
                                      * last))]
            u = len(keys) / (frames - 1)
            pose = dict(ready)
            pose.update({j: tuple(v) for j, v in fr["pose"].items()})
            pose["jaw"] = (12 if j0 <= u <= j1 else -38, 0, 0)
            keys.append(Key(u, pose, (0.0, 0.0, fr["offset"][2] - floor),
                            (0, 0, 0), "linear"))
    return Clip(name, frames, fps, loop, keys, overlap=0.0)


def mocap_kit():
    """Every clip off the shelf (MOCAP_KIT), with his fists, jaw and chain."""
    ready = stand()
    out = []
    for name, spec in MOCAP_KIT.items():
        c = mocap_clip(name, spec, ready)
        if c is None:
            continue
        for k in c.keys:
            k.pose["fingers_R"], k.pose["tips_R"] = (-80, 0, 0), (-90, 0, 0)
            k.pose["fingers_L"], k.pose["tips_L"] = (-80, 0, 0), (-90, 0, 0)
            hang(k.pose)
        out.append(c)
    return out
