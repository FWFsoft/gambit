"""PNW conifers (Prop_conifer): 9 to 14 m, 3 to 5 m wide.

Stylized Nature MegaKit pines (Quaternius, CC0,
art/models/scenery/quaternius/nature/). Taller than a hero, so the game
fades them to a ghost with a hero behind (ArenaView::drawSlotArt).
"""
from _prop_set import build_set, idle, world_grade

NAME = "Prop_conifer"
STYLE = "ink"
GRADE = world_grade
CELL = (360, 820, 780)
# The pack's pines are about 0.6 times as wide as tall: 6 to 8 m at these
# heights. Narrowed to 3 to 5 m wide (MAP_PIPELINE.md), so a stand of them
# leaves ground and heroes visible between the trunks (Clarity).
WIDTH = 0.62
SET = [
    ("scenery/quaternius/nature/Pine_1.gltf", 11.0, 0),
    ("scenery/quaternius/nature/Pine_2.gltf", 11.5, 60),
    ("scenery/quaternius/nature/Pine_3.gltf", 10.0, 120),
    ("scenery/quaternius/nature/Pine_4.gltf", 13.5, 200),
    ("scenery/quaternius/nature/Pine_5.gltf", 9.5, 280),
]


def build():
    return build_set(NAME, SET, WIDTH)


def clips():
    return idle(SET, WIDTH)
