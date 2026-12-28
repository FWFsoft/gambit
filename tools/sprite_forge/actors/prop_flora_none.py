"""Flora of an unclaimed region (Prop_flora_none): a dead alien tree and a
glowing fungus (Meshy draft props, art/models/scenery/meshy/).
"""
from _prop_set import build_set, idle, world_grade

NAME = "Prop_flora_none"
STYLE = "ink"
GRADE = world_grade
CELL = (320, 360, 330)
SET = [
    ("scenery/meshy/DeadTree.glb", 3.0, 0),
    ("scenery/meshy/Fungus.glb", 1.4, 30),
    ("scenery/meshy/DeadTree.glb", 2.4, 200),
    ("scenery/meshy/Fungus.glb", 1.1, 260),
]


def build():
    return build_set(NAME, SET)


def clips():
    return idle(SET)
