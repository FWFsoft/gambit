"""Signs (Prop_sign): the Meshy draft terminal (art/models/scenery/meshy/) as
street furniture, in place of the code-drawn neon sign.
"""
from _prop_set import build_set, idle, world_grade

NAME = "Prop_sign"
STYLE = "ink"
GRADE = world_grade
CELL = (200, 260, 230)
SET = [
    ("scenery/meshy/Terminal.glb", 2.0, 0),
    ("scenery/meshy/Terminal.glb", 1.7, 30),
]


def build():
    return build_set(NAME, SET)


def clips():
    return idle(SET)
