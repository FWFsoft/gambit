"""Puts a hero's finished picture into the camp.

    add_hero.py <Name> <picture.png> --x 1714 --feet 936 --tall 384
                [--thick 30] [--reach 0.12]

The picture has a transparent background and shows the hero with whatever they
sit on, seen straight on, with no ground, no shadow and NO LIGHT painted on
it: the game lights it from the moon and the fire. --x and --feet are the
middle and the lowest point in the 1920 x 1080 scene, --tall the height there.

Writes assets/home/heroes/<Name>.png and <Name>_n.jpg, and puts the hero's
entry in assets/home/heroes.txt (replacing the one they had, whose extra lines
such as `glow` are kept).
"""

import argparse
import os
import re

import art


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("name")
    p.add_argument("picture")
    p.add_argument("--x", type=float, required=True)
    p.add_argument("--feet", type=float, required=True)
    p.add_argument("--tall", type=float, required=True)
    p.add_argument("--thick", type=float, default=30,
                   help="how deep they are on the ground, front to back")
    p.add_argument("--reach", type=float, default=.12,
                   help="how far up from the lowest point a part still "
                        "touches the ground, of the height")
    a = p.parse_args()
    q = art.read(a.picture)
    q = art.even(art.resize(q, a.tall * art.TEXELS / q.shape[0]))
    art.write(f"heroes/{a.name}", q)
    made = art.entry("hero", a.name, (a.x, a.feet), q, a.thick, a.reach)

    path = os.path.join(art.HOME, "heroes.txt")
    text = open(path).read()
    old = re.search(rf"^hero {re.escape(a.name)}\n(?:  .*\n)*", text, re.M)
    if old:
        keep = [l for l in old[0].splitlines()[1:]
                if l.split()[0] not in ("at", "size", "thick", "ground")]
        made += "".join(l + "\n" for l in keep)
        text = text[:old.start()] + made + text[old.end():]
    else:
        text = text.rstrip("\n") + "\n\n" + made
    open(path, "w").write(text)
    print(made)


if __name__ == "__main__":
    main()
