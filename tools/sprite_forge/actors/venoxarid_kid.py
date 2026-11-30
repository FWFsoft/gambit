"""Bake the city civilian from its textured GLB."""
from _civilian import KID, CELL, RIM, STYLE, build_civilian, civilian_clips

NAME = "VenoxaridKid"
HEIGHT = 1.2
STOOP = 0


def build():
    return build_civilian(NAME, HEIGHT, KID, STOOP)


def clips():
    return civilian_clips(HEIGHT, KID, STOOP, stride=37, pace=16)
