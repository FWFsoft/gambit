"""MinaBombs: Mina's C4 ball and the Big One, away from her.

The game draws her ball in flight, stuck on a head or planted, the Big One
where she lobbed it, and the mini balls (her ball's small form) from this
sheet. Same models as the ones she carries (mina.BALL and mina.BIG):

  ball   her C4 ball (art/models/MinaBomb.glb), rolling forward over 8
         frames; direction d rolls it along direction d. The game draws the
         mini balls with this same clip, smaller.
  big    the Big One (art/models/MinaBigBomb.glb), rolling the same way.

Each is centred on the cell's pivot, so the game places it by its middle.
Both are drawn bigger than on her (BALL_SCALE) so they read at game size:
exaggerated, as ART_DIRECTION.md asks, rather than detailed.
"""

from forge import Clip, Key, Model
import _hero as h
import mina

NAME = "MinaBombs"
STYLE = "ink"
RIM = mina.RIM
CELL = (96, 96, 48)

BALL_SCALE = 1.6
BALL_SIZE = mina.BALL_SIZE * BALL_SCALE
BIG_SIZE = mina.BIG_SIZE * 1.15

PARTS = ("ball", "big")
ROLL_FRAMES = 8


def build():
    m = Model(NAME)
    m.joint("base", None, (0.0, 0.0, 0.0))
    h.prop(m, mina.BALL, "ball", "base", (0.0, 0.0, 0.0), BALL_SIZE,
           material="ball")
    h.prop(m, mina.BIG, "big", "base", (0.0, 0.0, 0.0), BIG_SIZE,
           material="big")
    return m, {p: (0, 0, 0, 0) for p in PARTS}


def clips():
    out = []
    for part in PARTS:
        def pose(turn, part=part):
            # A forward roll: a turn about x tips the top toward -y (forward).
            return {p: (-turn if p == part else 0, 0, 0, 1 if p == part else 0)
                    for p in PARTS}
        out.append(Clip(part, ROLL_FRAMES, 12, True,
                        [Key(0.0, pose(0.0), ease="linear"),
                         Key(1.0, pose(360.0 * (ROLL_FRAMES - 1) / ROLL_FRAMES),
                             ease="linear")]))
    return out
