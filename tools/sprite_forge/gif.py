"""Animated GIF of one clip from a baked sheet, as the game will draw it.

Reads assets/sprites/actors/manifest.txt and <Name>.png, so it needs no
Blender and takes a second. Directions sit side by side, in the sheet's
order (S, SE, E, NE, N, NW, W, SW). Cell index in the sheet is
  start + direction * frames + frame
(the same as ArenaView and the forge bake loop).

  python3 tools/sprite_forge/gif.py VenoxaridElite attack out        # out.gif + out_slow.gif
  python3 tools/sprite_forge/gif.py Kade run out --dirs 0,2,4,6 --scale 2

Two files are written:
  <out>.gif       game timing: the clip's fps; for the attack, frames 0..HOLD
                  are shown as the telegraph hold (see --hold)
  <out>_slow.gif  every frame for --slow ms (default 300) to judge the poses

Needs Pillow only (the forge venv has it).
"""

import argparse
import os

from PIL import Image

REPO = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", ".."))
ACTORS = os.path.join(REPO, "assets", "sprites", "actors")
BG = (34, 42, 30, 255)


def read_manifest(name, clip):
    actor = anim = None
    for line in open(os.path.join(ACTORS, "manifest.txt")):
        t = line.split()
        if len(t) >= 9 and t[:2] == ["actor", name]:
            actor = dict(path=t[2], w=int(t[3]), h=int(t[4]), cols=int(t[7]))
        elif len(t) >= 7 and t[:3] == ["anim", name, clip]:
            anim = dict(start=int(t[3]), frames=int(t[4]), fps=int(t[5]),
                        loop=t[6] == "1")
    assert actor, f"{name}: no actor line in manifest"
    assert anim, f"{name}: no clip {clip!r} in manifest"
    return actor, anim


def main():
    p = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    p.add_argument("actor")
    p.add_argument("clip")
    p.add_argument("out", help="output path without extension")
    p.add_argument("--dirs", default="0,1,2,3", help="direction indices, comma list")
    p.add_argument("--scale", type=int, default=1, help="integer upscale")
    p.add_argument("--slow", type=int, default=300, help="ms per frame, slow GIF")
    p.add_argument("--hold", type=int, default=None,
                   help="frame the telegraph holds up to (default 45%% of an "
                        "attack clip, else none); held 500 ms")
    a = p.parse_args()

    actor, anim = read_manifest(a.actor, a.clip)
    sheet = Image.open(os.path.join(REPO, actor["path"])).convert("RGBA")
    w, h, cols, n = actor["w"], actor["h"], actor["cols"], anim["frames"]
    dirs = [int(d) for d in a.dirs.split(",")]

    def frame(f):
        out = Image.new("RGBA", (w * len(dirs), h), BG)
        for k, d in enumerate(dirs):
            i = anim["start"] + d * n + f
            x, y = (i % cols) * w, (i // cols) * h
            out.alpha_composite(sheet.crop((x, y, x + w, y + h)), (k * w, 0))
        out = out.convert("RGB")
        if a.scale > 1:
            out = out.resize((out.width * a.scale, out.height * a.scale), Image.NEAREST)
        return out

    def save(seq, path):
        imgs = [frame(f) for f, _ in seq]
        imgs[0].save(path, save_all=True, append_images=imgs[1:],
                     duration=[ms for _, ms in seq], loop=0)
        print("wrote", path, f"({len(imgs)} frames)")

    ms = max(20, round(1000 / anim["fps"]))
    hold = a.hold
    if hold is None and a.clip == "attack":
        hold = round(0.45 * (n - 1)) if n > 1 else 0
    if hold:   # telegraph: the guard, the wind-up held, then the strike
        seq = [(0, 500), (hold, 500)] + [(f, ms) for f in range(hold + 1, n)] + [(0, 500)]
    else:
        seq = [(f, ms) for f in range(n)]
    save(seq, a.out + ".gif")
    save([(f, a.slow) for f in range(n)] + [(0, 2 * a.slow)], a.out + "_slow.gif")


if __name__ == "__main__":
    main()
