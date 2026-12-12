"""Standing stones (Prop_ruin): 1.5 to 4.5 m, on high ground.

Were slate prisms drawn by code. Quaternius CC0 rocks stood on end and
narrowed into weathered pillars (art/models/scenery/quaternius/nature/).
"""
from _prop_set import build_set, idle, world_grade

NAME = "Prop_ruin"
STYLE = "ink"
GRADE = world_grade
WIDTH = 0.5   # pillars: the rocks narrowed to half their width
CELL = (200, 340, 300)
Q = "scenery/quaternius/nature"
SET = [
    (f"{Q}/Rock_Medium_1.gltf", 3.2, 0),
    (f"{Q}/Rock_Medium_2.gltf", 2.2, 50),
    (f"{Q}/Rock_Medium_3.gltf", 4.2, 110),
    (f"{Q}/Rock_Medium_1.gltf", 2.8, 170, 8),
    (f"{Q}/Rock_Medium_3.gltf", 1.8, 230),
    (f"{Q}/Rock_Medium_2.gltf", 3.8, 300, -6),
]


def build():
    return build_set(NAME, SET, WIDTH)


def clips():
    return idle(SET, WIDTH)
