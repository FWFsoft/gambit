"""The Altar Fiend: Boss 3 of Instance 0. Body from art/models/AltarFiend.glb.

Shape brief: the thing the altar was built to call. Gaunt and long-armed,
a wasp waist under an open ribcage, clawed hands at its knees, and a crown
of broken standing stones and horn: the crown and the claws are the
signature pieces. Black basalt lit from inside by the altar's red. Broken
shackles on both wrists: it was bound to the altar. It must never read as a
hero, so it has no clothes, no weapon and no human stance.

The light is not in Meshy's texture (it strips light out): skin.light_faces
takes it from the concept pictures.

Clips: idle (a slow loom), run (a stalk), attack (both claws up and wide
of the crown, then driven down: the first 45% is the telegraph, which the game
holds for every windup, Altar Rite included), hit, death.
"""

import os

import _hero as h
from _hero import with_
from forge import Model
import skin

NAME = "AltarFiend"
MODEL = "art/models/AltarFiend.glb"
REFS = os.path.join(h.REPO, "art", "models", "refs")
HEIGHT = 4.4                         # the game draws it 1.5x: over the Juggernaut
YAW = 0.0
STYLE = "ink"
RIM = (255, 48, 32)                  # the altar's red
LIGHT = (255, 62, 30)
CORE = (255, 176, 84)
CELL = (440, 420, 340)
PIXEL_SCALE = 2.0                    # chunky pixels, like the Overlord
K = HEIGHT / 1.95

FIT = skin.load_fit(os.path.join(h.REPO, MODEL))
_F = HEIGHT / 3.0                    # the boxes were measured at 3.0 tall


def _box(joint, low, high):
    return (joint, tuple(c * _F for c in low), tuple(c * _F for c in high))


# Hard parts that follow one joint: the crown, the claws, and the chains,
# which hang between the claws and the legs.
BOLTED = (
    _box("head", (-0.46, -9, 2.50), (0.46, 9, 9)),
    _box("wrist_L", (0.82, -9, 0.2), (9, 9, 1.02)),
    _box("wrist_R", (-9, -9, 0.2), (-0.82, 9, 1.02)),
    _box("elbow_L", (0.58, -9, 0.4), (0.82, 9, 1.35)),
    _box("elbow_R", (-0.82, -9, 0.4), (-0.58, 9, 1.35)),
)


def _lit(rgb):
    r, g, b = rgb[:, 0], rgb[:, 1], rgb[:, 2]
    return (r > 190) & (r - b > 120) & (r - g > 70)


def build():
    m = Model(NAME)
    path = os.path.join(h.REPO, MODEL)
    s = skin.attach(m, path, HEIGHT, FIT, yaw=YAW, bolted=BOLTED)
    m.material("light", LIGHT, glow=True)
    skin.light_faces(m, s, path, HEIGHT,
                     os.path.join(REFS, "AltarFiend_front.png"),
                     os.path.join(REFS, "AltarFiend_back.png"), "light", _lit,
                     widen=7)
    skin.grade(s, 1.05, 0.40)        # grey-black basalt, not brown clay
    # The altar's light inside the ribs, and the eyes.
    m.material("core", CORE, glow=True)
    c = FIT["chest"]
    m.blob("chest", "core", (0, c[1] - 0.30 * _F, c[2] - 0.02 * _F),
           (0.17 * _F, 0.14 * _F, 0.26 * _F))
    e = FIT["head"]
    for side in (-1, 1):
        m.blob("head", "core", (side * 0.085 * _F, e[1] - 0.15 * _F, e[2] - 0.02 * _F),
               (0.045 * _F, 0.06 * _F, 0.035 * _F))
    return m, stand()


def stand(breath=0.0):
    """Looming: bent at the waist over whoever is below, head forward,
    the long arms hanging out in front, claws open."""
    return {
        "hips": (6, 0, 0),
        "abdomen": (8 + 2 * breath, 0, 0),
        "chest": (10 + 3 * breath, 0, 0),
        "neck": (-14, 0, 0),
        "head": (-24 - 2 * breath, 0, 0),
        "shoulder_L": (-26, -26 - 4 * breath, 0), "elbow_L": (-22, 0, 0),
        "shoulder_R": (-26, 26 + 4 * breath, 0), "elbow_R": (-22, 0, 0),
        "hip_L": (-22, -14, -6), "knee_L": (28, 0, 0), "ankle_L": (-12, 10, 0),
        "hip_R": (-22, 14, 6), "knee_R": (28, 0, 0), "ankle_R": (-12, -10, 0),
    }


def o(x, y, z):
    return (x * K, y * K, z * K)


def clips():
    s = stand()
    stalk = h.run_pose(stand, lean=16, arm=20, leg=24, knee=34, elbow=-28,
                       twist=8)
    rear = with_(s, hips=(0, 0, 0), abdomen=(-10, 0, 0), chest=(-18, 0, 0),
                 neck=(-4, 0, 0), head=(-8, 0, 0),
                 shoulder_L=(-30, -132, 0), elbow_L=(-30, 0, 0),
                 shoulder_R=(-30, 132, 0), elbow_R=(-30, 0, 0),
                 hip_L=(-10, -14, 0), knee_L=(14, 0, 0),
                 hip_R=(-10, 14, 0), knee_R=(14, 0, 0))
    drive = with_(s, hips=(12, 0, 0), abdomen=(16, 0, 0), chest=(22, 0, 0),
                  neck=(-10, 0, 0), head=(-14, 0, 0),
                  shoulder_L=(-72, -16, 0), elbow_L=(-8, 0, 0),
                  shoulder_R=(-72, 16, 0), elbow_R=(-8, 0, 0),
                  hip_L=(-46, -16, 0), knee_L=(56, 0, 0),
                  hip_R=(-30, 16, 0), knee_R=(46, 0, 0))
    return [
        h.breathe(stand, K, fps=5, sink=0.012),
        h.stride(stalk, K, fps=8, bounce=0.02),
        h.shot("attack", 12, 12, [
            (0.0, s, o(0, 0, 0)),
            (0.45, rear, o(0, 0.05, 0.02), "out"),
            (0.6, drive, o(0, -0.1, -0.12), "in"),
            (0.8, drive, o(0, -0.1, -0.13)),
            (1.0, s, o(0, 0, 0))], overlap=0.02),
    ] + h.hit_and_death(stand, K)
