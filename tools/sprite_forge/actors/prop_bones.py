"""Bones (Prop_bones): the Meshy draft bone arch (art/models/scenery/meshy/),
the rib cage of a large beast, sparse in the desert.
"""
from _prop_set import build_set, idle, world_grade

NAME = "Prop_bones"
STYLE = "ink"
GRADE = world_grade
CELL = (260, 300, 270)
SET = [
    ("scenery/meshy/BoneArch.glb", 2.4, 0),
    ("scenery/meshy/BoneArch.glb", 1.9, 60, 12),
]


def build():
    return build_set(NAME, SET)


def clips():
    return idle(SET)
