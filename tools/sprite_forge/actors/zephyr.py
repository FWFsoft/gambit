"""Zephyr, the Galewalker (Playmaker). Body from art/models/Zephyr.glb;
the speaker pack on his back is art/models/ZephyrPack.glb.

Shape brief: a white-haired wind monk in goggles, a high-collared navy
vest over bare orange arms with turbine gauntlets, and a long, ragged
violet robe from the belt down. The pack on his back, six orange turbine
speakers in a black frame, is the signature piece: a square block behind
his shoulders from the side and the back. Light and ready, weight
forward on the balls of his feet, one gauntlet raised.

His robe hem hangs beside his hands; FLOORS keeps the wrists off it.

Kit (src/ArenaData.cpp):
  attack     Wind Slash: a fast horizontal chop of the arm.
  secondary  Vortex (hold): both hands circling in front of him, drawing
             the air in; the first 45% is held while charging.
  special    Gale's Embrace: arms sweep up and round, wrapping air.
  mobility   Tempest Dash: a low, long lunge forward.
"""

import math
import os

from forge import Model
import _hero as h
from _hero import with_
import skin

NAME = "Zephyr"
MODEL = "art/models/Zephyr.glb"
PACK = "art/models/ZephyrPack.glb"
HEIGHT = 1.95
YAW = 0.0
STYLE = "ink"
RIM = (120, 230, 255)                # storm blue
CELL = (204, 180, 140)
K = HEIGHT / 1.95
ARMS = [f"{j}_{s}" for j in ("shoulder", "elbow", "wrist") for s in "LR"]
FLOORS = ((ARMS, 0.95 * K, "hips", 0.09 * K),)

FIT = skin.load_fit(os.path.join(h.REPO, MODEL))


def build():
    m = Model(NAME)
    skin.attach(m, os.path.join(h.REPO, MODEL), HEIGHT, FIT, yaw=YAW,
                floors=FLOORS)
    # Square to his back, turbines facing out behind him.
    h.prop(m, PACK, "pack", "chest", h.back(m, 0.24, 0.10), 0.62 * K,
           turn=(0, 0, 180))
    return m, stand()


_TABLE = None


def joint_table():
    """The humanoid joints and their rest positions (mixamo.py retargets
    onto these): the same positions build() gives the model."""
    global _TABLE
    if _TABLE is None:
        import bpy
        data = skin.prepare(os.path.join(h.REPO, MODEL), HEIGHT, FIT, yaw=YAW,
                            floors=FLOORS, log=lambda *a: None)
        bpy.data.objects.remove(data["obj"], do_unlink=True)
        _TABLE = [(n, p, tuple(float(c) for c in data["rest_pos"][n]))
                  for n, p in skin.HUMANOID]
    return _TABLE


def stand(breath=0.0):
    """Weight forward, knees soft, right gauntlet raised at the shoulder,
    left arm loose."""
    return {
        "pack": (0, 0, 0),
        "hips": (-6, 0, 8),
        "abdomen": (4 + 1 * breath, 0, -4),
        "chest": (6 + 2 * breath, 0, -6),
        "neck": (0, 0, 0),
        "head": (-4, 0, 6),
        "shoulder_L": (-10, -16 - 2 * breath, 0), "elbow_L": (-30, 0, 0),
        "shoulder_R": (-50, 24, 0), "elbow_R": (-100, 0, 0),
        "hip_L": (-14, -8, -6), "knee_L": (18, 0, 0), "ankle_L": (-6, 6, 0),
        "hip_R": (-6, 8, 6), "knee_R": (16, 0, 0), "ankle_R": (-10, -6, 0),
    }


def o(x, y, z):
    return (x * K, y * K, z * K)


def clips():
    """The twelve-button kit (docs/design/ZEPHYR_KIT.md) from Mixamo's magic
    pack, retargeted onto him (tools/sprite_forge/mixamo.py). Each clip is a
    window of a take, picked from the take's motion profile (where the body
    moves), sampled down to the game's frame rate."""
    ready = stand()
    out = []
    for name, spec in MOCAP_KIT.items():
        c = mocap_clip(name, spec, ready)
        if c is not None:
            out.append(c)
    return out


# name: (take, window of the take (0..1), frames, fps, loop). The game plays
# "cast" / "hurricane_cast" while a cast winds up and "vortex_hold" while
# Vortex is held; the rest play on the release (src/ArenaView.cpp).
MOCAP_KIT = {
    "idle": ("idle", (0.0, 1.0), 12, 6, True),
    "run": ("run", (0.0, 1.0), 8, 11, True),
    "hit": ("hit", (0.0, 0.5), 5, 14, False),
    "death": ("death", (0.0, 1.0), 10, 10, False),
    "gust": ("m1h_01", (0.1, 0.5), 6, 16, False),          # auto
    "gale": ("m1h_02", (0.0, 0.5), 7, 16, False),          # Q
    "thunderbolt": ("m2h_01", (0.1, 0.6), 8, 16, False),   # Q at 4 Static
    "cast": ("cast1h", (0.0, 0.6), 10, 12, True),          # a cast winding up
    "vortex_hold": ("cast2h", (0.2, 0.7), 10, 12, True),   # W held
    "vortex": ("area_01", (0.0, 0.6), 9, 14, False),       # W released
    "squall": ("m2h_04", (0.0, 0.35), 7, 14, False),       # E
    "hurricane_cast": ("area_02", (0.0, 0.4), 10, 12, True),
    "hurricane": ("area_02", (0.4, 0.8), 8, 12, False),    # R
    "dash": ("sprint", (0.0, 1.0), 6, 14, False),          # D, Shift+D
    "storm_cell": ("m1h_03", (0.1, 0.6), 7, 14, False),    # F
    "breath": ("m1h_01", (0.15, 0.45), 5, 18, False),      # Shift+Q
    "pressure": ("m2h_02", (0.2, 0.6), 7, 14, False),      # Shift+W
    "thunderclap": ("m2h_05", (0.0, 0.6), 9, 14, False),   # Shift+E
    "calm": ("cast2h", (0.0, 0.5), 8, 8, False),           # Shift+R
    "updraft": ("m2h_03", (0.05, 0.4), 7, 14, False),      # Shift+F
}


def _load_mocap(src):
    import json
    full = os.path.join(h.REPO, f"art/models/mocap/Zephyr_{src}.json")
    if not os.path.exists(full):
        return None
    with open(full) as f:
        return json.load(f)


def mocap_clip(name, spec, ready):
    from forge import Clip, Key
    src, (w0, w1), frames, fps, loop = spec
    data = _load_mocap(src)
    if data is None:
        return None
    all_frames = data["frames"]
    last = len(all_frames) - 1
    a, b = int(round(w0 * last)), int(round(w1 * last))
    keys = []
    for i in range(frames + (1 if loop else 0)):
        u = i / frames if loop else i / max(1, frames - 1)
        pick = u if u < 1 else (0 if loop else 1)
        fr = all_frames[min(last, int(round(a + (b - a) * pick)))]
        pose = dict(ready)
        pose.update({j: tuple(v) for j, v in fr["pose"].items()})
        # In place: the game moves him; height is kept relative to the
        # window's first frame.
        base = all_frames[a]["offset"]
        off = (0.0, 0.0, fr["offset"][2] - base[2])
        keys.append(Key(min(u, 1.0), pose, off, (0, 0, 0), "linear"))
    return Clip(name, frames, fps, loop, keys, overlap=0.0)


def legacy_clips():
    s = stand()
    run = h.run_pose(stand, lean=16, arm=36, leg=40, knee=72)

    chamber = with_(s, chest=(0, 0, 30), hips=(-6, 0, 20),
                    shoulder_R=(-80, -30, 0), elbow_R=(-110, 0, 0))
    chop = with_(s, chest=(8, 0, -30), hips=(-6, 0, -14),
                 shoulder_R=(-86, 60, 0), elbow_R=(-4, 0, 0),
                 hip_L=(-30, -8, 0), knee_L=(30, 0, 0))

    def circle(t):
        a = 30 * math.sin(t * 2 * math.pi)
        b = 30 * math.cos(t * 2 * math.pi)
        return with_(s, chest=(4, 0, 0),
                     shoulder_L=(-70 + a, -30 + b * 0.5, 0), elbow_L=(-50, 0, 0),
                     shoulder_R=(-70 - a, 30 - b * 0.5, 0), elbow_R=(-50, 0, 0),
                     hip_L=(-20, -12, 0), hip_R=(-20, 12, 0))

    gather = with_(s, chest=(10, 0, 0), shoulder_L=(-20, -10, 0),
                   shoulder_R=(-20, 10, 0), elbow_L=(-80, 0, 0), elbow_R=(-80, 0, 0),
                   hip_L=(-30, -10, 0), knee_L=(40, 0, 0),
                   hip_R=(-30, 10, 0), knee_R=(40, 0, 0))
    wrap = with_(s, chest=(-14, 0, 0), head=(-14, 0, 0),
                 shoulder_L=(-160, -40, 0), elbow_L=(-40, 0, 0),
                 shoulder_R=(-160, 40, 0), elbow_R=(-40, 0, 0))

    lunge = with_(s, hips=(-10, 0, 0), abdomen=(24, 0, 0), chest=(30, 0, 0),
                  head=(-20, 0, 0),
                  shoulder_L=(40, -16, 0), elbow_L=(-10, 0, 0),
                  shoulder_R=(40, 16, 0), elbow_R=(-10, 0, 0),
                  hip_L=(-70, -8, 0), knee_L=(70, 0, 0),
                  hip_R=(30, 8, 0), knee_R=(10, 0, 0), ankle_R=(30, 0, 0))

    return [
        h.breathe(stand, K),
        h.stride(run, K, fps=13),
        h.shot("attack", 6, 18, [
            (0.0, s, o(0, 0, 0)),
            (0.4, chamber, o(0, 0.02, 0)),
            (0.6, chop, o(0, -0.05, -0.02), "out"),
            (1.0, s, o(0, 0, 0))]),
        h.shot("secondary", 12, 12, [(i / 12, circle(i / 6), o(0, 0, -0.03), "linear")
                                     for i in range(13)], overlap=0.02),
        h.shot("special", 8, 12, [
            (0.0, s, o(0, 0, 0)),
            (0.35, gather, o(0, 0, -0.12)),
            (0.65, wrap, o(0, 0, 0.06), "out"),
            (1.0, s, o(0, 0, 0))]),
        h.shot("mobility", 6, 14, [
            (0.0, s, o(0, 0, 0)),
            (0.4, lunge, o(0, -0.35, -0.22), "out"),
            (0.8, lunge, o(0, -0.55, -0.22)),
            (1.0, s, o(0, -0.6, 0))]),
    ] + h.hit_and_death(stand, K)
