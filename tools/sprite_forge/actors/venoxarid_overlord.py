"""Venoxarid Overlord: the final boss (the game still calls it The
Matriarch). Body from art/models/VenoxaridOverlord.glb, the user's
generated model.

Shape brief: the tallest thing in the game, about 2.5x a hero. A
long-limbed tyrant in a torn magenta coat over riveted plate, a fur mantle
across the shoulders, a crown of pale spines around a tendrilled face, and
four venom tanks on its back that glow acid green. Hands are long hooked
claws that hang to the knees.

The human placed the joints in the editor at 2.4 tall; the boss is drawn
at twice that in the game, so the fit is scaled up with it and the sheet
is baked at full size with chunky pixels (as the Behemoth is), not
stretched on screen.

Clips: idle (a slow, looming breath), run (an unhurried stalk: it never
needs to hurry), attack (rears up, both claws high over the crown, then
drives them down; the first 45% is the telegraph, which the game holds
for the whole windup of every boss move: slam, nova, sweep and summon),
hit, death.
"""

import os

import _hero as h
from _hero import with_
from forge import Model
import skin

NAME = "VenoxaridOverlord"
MODEL = "art/models/VenoxaridOverlord.glb"
FIT_HEIGHT = 2.4                     # the height the human fitted it at
HEIGHT = 4.8                         # in-game: ~2.5x a hero, above the Behemoth
YAW = 0.0
STYLE = "ink"
RIM = (150, 232, 64)                 # the tanks' venom green
CELL = (440, 400, 320)               # the hero cell x2.46
PIXEL_SCALE = 2.0                    # chunky pixels, like the Behemoth
# The tail hangs behind and below the right claw: below the shoulders, nothing
# but the arm itself may follow an arm, so the tail stays with the hips.
ARMS = [f"{j}_{s}" for j in ("shoulder", "elbow", "wrist") for s in "LR"]
FLOORS = ((ARMS, 3.0, "hips", 0.4),)
K = HEIGHT / 1.95

FIT = {j: tuple(c * HEIGHT / FIT_HEIGHT for c in p)
       for j, p in skin.load_fit(os.path.join(h.REPO, MODEL)).items()}


def build():
    m = Model(NAME)
    skin.attach(m, os.path.join(h.REPO, MODEL), HEIGHT, FIT, yaw=YAW,
                floors=FLOORS)
    return m, stand()


def stand(breath=0.0):
    """Tall and looming: chest high, head tipped down at you, the claws
    hanging a little out from the coat."""
    return {
        "hips": (0, 0, 0),
        "abdomen": (3 + 1 * breath, 0, 0),
        "chest": (4 + 2 * breath, 0, 0),
        "neck": (6, 0, 0),
        "head": (8, 0, 0),
        "shoulder_L": (-4, -10 - 3 * breath, 0), "elbow_L": (-14, 0, 0),
        "shoulder_R": (-4, 10 + 3 * breath, 0), "elbow_R": (-14, 0, 0),
        "hip_L": (-4, -6, -4), "knee_L": (6, 0, 0), "ankle_L": (-2, 4, 0),
        "hip_R": (-4, 6, 4), "knee_R": (6, 0, 0), "ankle_R": (-2, -4, 0),
    }


def o(x, y, z):
    return (x * K, y * K, z * K)


def clips():
    s = stand()
    stalk = h.run_pose(stand, lean=4, arm=14, leg=20, knee=30, elbow=-20,
                       twist=6)

    rear = with_(s, hips=(4, 0, 0), abdomen=(-10, 0, 0), chest=(-16, 0, 0),
                 neck=(-8, 0, 0), head=(-10, 0, 0),
                 shoulder_L=(-115, -30, 0), elbow_L=(-75, 0, 0),
                 shoulder_R=(-115, 30, 0), elbow_R=(-75, 0, 0),
                 hip_L=(-10, -8, 0), knee_L=(10, 0, 0),
                 hip_R=(-2, 8, 0), knee_R=(6, 0, 0))
    drive = with_(s, hips=(-10, 0, 0), abdomen=(12, 0, 0), chest=(16, 0, 0),
                  neck=(10, 0, 0), head=(10, 0, 0),
                  shoulder_L=(-55, -18, 0), elbow_L=(-12, 0, 0),
                  shoulder_R=(-55, 18, 0), elbow_R=(-12, 0, 0),
                  hip_L=(-36, -10, 0), knee_L=(46, 0, 0),
                  hip_R=(-18, 10, 0), knee_R=(36, 0, 0))

    return [
        h.breathe(stand, K, fps=5, sink=0.008),
        h.stride(stalk, K, fps=8, bounce=0.015),
        h.shot("attack", 12, 12, [
            (0.0, s, o(0, 0, 0)),
            (0.45, rear, o(0, 0.04, 0.03), "out"),
            (0.6, drive, o(0, -0.1, -0.1), "in"),
            (0.8, drive, o(0, -0.1, -0.11)),
            (1.0, s, o(0, 0, 0))], overlap=0.02),
    ] + h.hit_and_death(stand, K)
