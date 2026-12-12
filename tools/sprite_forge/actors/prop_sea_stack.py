"""Sea stacks (Prop_sea_stack): 6 to 15 m rock pillars standing in the surf
off the tidal coast. Were tall slate prisms drawn by code.

Quaternius CC0 rocks stood on end and narrowed (art/models/scenery/quaternius/nature/).
"""
from _prop_set import build_set, idle, world_grade

NAME = "Prop_sea_stack"
STYLE = "ink"
GRADE = world_grade
WIDTH = 0.42
CELL = (420, 860, 800)
Q = "scenery/quaternius/nature"
SET = [
    (f"{Q}/Rock_Medium_3.gltf", 12.0, 0),
    (f"{Q}/Rock_Medium_1.gltf", 8.0, 90),
    (f"{Q}/Rock_Medium_2.gltf", 10.0, 180),
    (f"{Q}/Rock_Medium_3.gltf", 6.5, 270, 6),
]


def build():
    return build_set(NAME, SET, WIDTH)


def clips():
    return idle(SET, WIDTH)
