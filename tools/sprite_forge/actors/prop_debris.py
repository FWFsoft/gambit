"""Crash wreckage (Prop_debris): ~2 m pieces strewn around the landing.

Ultimate Space Kit (CC0, art/models/scenery/quaternius/space/) base parts,
knocked over (pitched and rolled in the pose) so they read as wreckage
rather than standing kit.
"""
from _prop_set import build_set, idle, world_grade

NAME = "Prop_debris"
STYLE = "ink"
GRADE = world_grade
CELL = (220, 170, 130)
SET = [
    ("scenery/quaternius/space/Solar_Panel_Ground.glb", 0.9, 20, 25),
    ("scenery/quaternius/space/Metal_Support.glb", 0.9, 70),
    ("scenery/quaternius/space/Connector.glb", 1.3, 10, 15),
    ("scenery/quaternius/space/Pickup_Crate.glb", 0.8, 35),
    ("scenery/quaternius/space/Roof_Antenna.glb", 1.4, 120, 80),
    ("scenery/quaternius/space/Solar_Panel_Structure.glb", 1.2, 200),
    # Meshy draft props (art/models/scenery/meshy/), added as variants.
    ("scenery/meshy/Crates.glb", 1.1, 20),
    ("scenery/meshy/Barricade.glb", 1.3, 0),
    ("scenery/meshy/WreckedHull.glb", 1.5, 150, 6),
]


def build():
    return build_set(NAME, SET)


def clips():
    return idle(SET)
