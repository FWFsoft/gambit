"""Grass tufts (Prop_grass): knee to waist high, 0.5 to 1.2 m, mostly plains.

Stylized Nature MegaKit grass (the fern's pale leaf edges outshone the
heroes' rim light, so it is left out) (Quaternius, CC0,
art/models/scenery/quaternius/nature/).
"""
from _prop_set import build_set, idle, world_grade

NAME = "Prop_grass"
STYLE = "ink"
GRADE = world_grade
CELL = (200, 110, 90)
# The pack's tufts are thin (0.3 to 0.4 m across); widened to a ~1 m
# clump, the size of the placeholder they replace.
WIDTH = 1.8
Q = "scenery/quaternius/nature"
SET = [
    (f"{Q}/Grass_Common_Tall.gltf", 0.9, 0),
    (f"{Q}/Grass_Wispy_Tall.gltf", 0.9, 50),
    (f"{Q}/Grass_Common_Tall.gltf", 0.7, 130),
    (f"{Q}/Grass_Common_Tall.gltf", 0.8, 200),
    (f"{Q}/Grass_Wispy_Tall.gltf", 1.1, 260),
]


def build():
    return build_set(NAME, SET, WIDTH)


def clips():
    return idle(SET, WIDTH)
