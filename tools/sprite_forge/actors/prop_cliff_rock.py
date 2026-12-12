"""Rocks at the foot of walls (Prop_cliff_rock): 1.5 to 2.6 m, so a cliff or
peak reads as rock where it meets walkable ground (Clarity). Looks only:
not a tether anchor (CollisionSystem::anchorForProp).

Quaternius CC0 nature rocks (art/models/scenery/quaternius/nature/), grey
like the cliff ground; the space kit's orange rocks clashed with it.
"""
from _prop_set import build_set, idle, world_grade

NAME = "Prop_cliff_rock"
STYLE = "ink"
GRADE = world_grade
CELL = (300, 240, 200)
Q = "scenery/quaternius/nature"
SET = [
    (f"{Q}/Rock_Medium_1.gltf", 2.2, 0),
    (f"{Q}/Rock_Medium_2.gltf", 1.8, 70),
    (f"{Q}/Rock_Medium_3.gltf", 2.6, 140),
    (f"{Q}/Rock_Medium_1.gltf", 1.6, 210, 12),
    (f"{Q}/Rock_Medium_3.gltf", 2.0, 280, -10),
    (f"{Q}/Rock_Medium_2.gltf", 2.4, 330),
]


def build():
    return build_set(NAME, SET)


def clips():
    return idle(SET)
