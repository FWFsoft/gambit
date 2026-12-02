"""VolgoreChain: Volgore's hook and chain links, thrown out flat.

When he swings the chain (Blood Price, Chain Sweep) the game draws the
hook at the tip of the swing and fills the gap back to his fist with links,
from this sheet. Same models as the chain he carries (volgore.HOOK and
volgore.LINK), lying level and pointing away from him ("forward" in the
forge, so direction d of a clip points the hook along direction d):

  hook     the hook head, its eye toward him and its point outward
  link_a   one link lying flat along the chain
  link_b   the next link, turned a quarter about the chain (they alternate)

Each is centred on the cell's pivot, so the game places it by its middle.
The hook and links are drawn a little bigger than on his hip
(THROWN_SCALE, about a quarter of his height) so they read at game size
in flight: exaggerated, as ART_DIRECTION.md asks, rather than detailed.
"""

from forge import Clip, Key, Model
import _hero as h
import volgore

NAME = "VolgoreChain"
STYLE = "ink"
RIM = volgore.RIM
CELL = (140, 140, 70)

THROWN_SCALE = 2.2
HOOK_SIZE = volgore.HOOK_SIZE * THROWN_SCALE
LINK_SIZE = volgore.LINK_SIZE * 2.6  # chunkier still: it must read at game size

# Turns (degrees about x, y, z) that lay each model down pointing forward
# (-y). The models stand with their long side up (z): a quarter turn about
# x lays them along y.
HOOK_TURN = (-90, 0, 0)
LINK_TURN = (90, 0, 0)

PARTS = ("hook", "link_a", "link_b")


def build():
    m = Model(NAME)
    m.joint("base", None, (0.0, 0.0, 0.0))
    h.prop(m, volgore.HOOK, "hook", "base", (0.0, 0.0, 0.0), HOOK_SIZE,
           turn=HOOK_TURN, material="hook")
    h.prop(m, volgore.LINK, "link_a", "base", (0.0, 0.0, 0.0), LINK_SIZE,
           turn=LINK_TURN, material="chain")
    h.prop(m, volgore.LINK, "link_b", "base", (0.0, 0.0, 0.0), LINK_SIZE,
           turn=(LINK_TURN[0], 90, 0), material="chain_b")
    return m, {p: (0, 0, 0, 0) for p in PARTS}


def clips():
    out = []
    for part in PARTS:
        pose = {p: (0, 0, 0, 1 if p == part else 0) for p in PARTS}
        out.append(Clip(part, 1, 1, True,
                        [Key(0.0, pose, (0, 0, 0)), Key(1.0, pose, (0, 0, 0))]))
    return out
