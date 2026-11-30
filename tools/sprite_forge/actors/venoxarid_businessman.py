"""Bake the city civilian from its textured GLB."""
from _civilian import BUSINESSMAN, CELL, RIM, STYLE, build_civilian, civilian_clips

NAME = "VenoxaridBusinessman"
HEIGHT = 1.88
STOOP = 2


def build():
    return build_civilian(NAME, HEIGHT, BUSINESSMAN, STOOP)


def clips():
    return civilian_clips(HEIGHT, BUSINESSMAN, STOOP, stride=33, pace=14)
