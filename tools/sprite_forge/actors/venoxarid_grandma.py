"""Bake the city civilian from its textured GLB."""
from _civilian import GRANDMA, CELL, RIM, STYLE, build_civilian, civilian_clips

NAME = "VenoxaridGrandma"
HEIGHT = 1.52
STOOP = 13


def build():
    return build_civilian(NAME, HEIGHT, GRANDMA, STOOP)


def clips():
    return civilian_clips(HEIGHT, GRANDMA, STOOP, stride=24, pace=11)
