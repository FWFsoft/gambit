"""Boulders (Prop_boulder): cover-sized rocks, 0.7 to 1.5 m, in every biome.

Quaternius CC0 models (art/models/scenery/quaternius/): the Stylized Nature
MegaKit's medium rocks and the Ultimate Space Kit's rocks. One frame per
model; the map picks one per boulder (frame = variant).
"""
from _prop_set import build_set, idle, world_grade

NAME = "Prop_boulder"
STYLE = "ink"
GRADE = world_grade
CELL = (200, 160, 130)
SET = [
    ("scenery/quaternius/nature/Rock_Medium_1.gltf", 1.2, 0),
    ("scenery/quaternius/nature/Rock_Medium_2.gltf", 1.0, 40),
    ("scenery/quaternius/nature/Rock_Medium_3.gltf", 1.4, 80),
    ("scenery/quaternius/space/Rock.glb", 0.9, 0),
    ("scenery/quaternius/space/Rock-34W5ymEePk.glb", 1.1, 30),
    ("scenery/quaternius/space/Rock_Large.glb", 1.5, 60),
]


def build():
    return build_set(NAME, SET)


def clips():
    return idle(SET)
