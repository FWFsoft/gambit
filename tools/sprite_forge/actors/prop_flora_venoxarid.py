"""Flora of a Venoxarid region (Prop_flora_venoxarid): the Meshy draft venom
pod (art/models/scenery/meshy/).
"""
from _prop_set import build_set, idle, world_grade

NAME = "Prop_flora_venoxarid"
STYLE = "ink"
GRADE = world_grade
CELL = (200, 190, 160)
SET = [
    ("scenery/meshy/VenomPod.glb", 1.5, 0),
    ("scenery/meshy/VenomPod.glb", 1.2, 90),
]


def build():
    return build_set(NAME, SET)


def clips():
    return idle(SET)
