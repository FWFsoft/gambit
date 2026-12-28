"""Lamps (Prop_lamp): Meshy draft props (art/models/scenery/meshy/), a camp
lamp post and a chained fire bowl. Replaces the code-drawn street lamp.
"""
from _prop_set import build_set, idle, world_grade

NAME = "Prop_lamp"
STYLE = "ink"
GRADE = world_grade
CELL = (300, 420, 390)
SET = [
    ("scenery/meshy/CampLamp.glb", 3.6, 0),
    ("scenery/meshy/Brazier.glb", 1.8, 40),
    ("scenery/meshy/CampLamp.glb", 3.0, 180),
]


def build():
    return build_set(NAME, SET)


def clips():
    return idle(SET)
