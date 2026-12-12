"""Arctic conifers (Prop_snow_conifer): 8 to 11.5 m, a little narrower than
the PNW pines. The same Quaternius CC0 pines, graded cold and frosted:
lighter, bluer and greyer than the forest below, and still darker than
the heroes (ART_DIRECTION.md).
"""
from _prop_set import build_set, idle, frost_grade

NAME = "Prop_snow_conifer"
STYLE = "ink"
GRADE = frost_grade
WIDTH = 0.55
CELL = (330, 760, 720)
Q = "scenery/quaternius/nature"
SET = [
    (f"{Q}/Pine_1.gltf", 9.5, 30),
    (f"{Q}/Pine_3.gltf", 8.0, 150),
    (f"{Q}/Pine_4.gltf", 11.5, 250),
    (f"{Q}/Pine_5.gltf", 8.5, 320),
]


def build():
    return build_set(NAME, SET, WIDTH)


def clips():
    return idle(SET, WIDTH)
