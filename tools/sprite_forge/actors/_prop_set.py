"""Static scenery props baked from CC0 model packs into a map prop slot.

A prop slot (`Prop_<kind>`, docs/design/MAP_PIPELINE.md, "Asset slots")
draws frame `variant % frames` of the sheet's `idle` clip, direction 0.
So a prop set is one model per frame: every model hangs on its own joint
and each frame shows one of them (scale 1) with the rest hidden (scale 0).

Each entry is (model file under art/models/, height in metres, yaw in
degrees[, tilt in degrees, to knock a piece over[, width scale, which
replaces the set's `width` for that entry]]). Heights are real sizes from MAP_PIPELINE.md, "Biomes" and
"Scale"; the map scales each placed prop again by 0.75 to 1.3.
"""

import os

from forge import Clip, Key, Model
from kade_mirror import attach_prop

REPO = os.path.dirname(os.path.dirname(os.path.dirname(os.path.dirname(
    os.path.abspath(__file__)))))


def build_set(name, entries, width=1.0):
    model = Model(name)
    for i, (path, height, *_) in enumerate(entries):
        joint = f"v{i}"
        model.joint(joint, None, (0.0, 0.0, 0.0))
        attach_prop(model, os.path.join(REPO, "art", "models", path), joint,
                    height, material=joint)
    return model, {f"v{i}": _show(entries, i, i, width) for i in range(len(entries))}


def _show(entries, i, shown, width=1.0):
    """Pose of model i when model `shown` is on: hidden at scale 0. `width`
    narrows a model across the ground (a pack tree wider than the real size
    in MAP_PIPELINE.md) without changing its height."""
    yaw = entries[i][2]
    tilt = entries[i][3] if len(entries[i]) > 3 else 0
    w = entries[i][4] if len(entries[i]) > 4 else width
    k = 1 if i == shown else 0
    return (tilt, 0, yaw, k * w, k * w, k)


def idle(entries, width=1.0):
    """One frame per model. Keys sit exactly on the frame times (a looping
    clip samples frame f at f / frames), so no frame blends two models."""
    n = len(entries)
    keys = []
    for f in range(n):
        pose = {f"v{i}": _show(entries, i, f, width) for i in range(n)}
        keys.append(Key(f / n, pose, (0, 0, 0)))
    keys.append(Key(1.0, keys[-1].pose, (0, 0, 0)))
    return [Clip("idle", n, 1, True, keys)]


# The world layer stays out of the way (ART_DIRECTION.md, "The look"): props
# are darker, cooler and less saturated than the heroes, who must stay the
# brightest things on screen. The pack art is bright, flat-lit kit colour, so
# every prop sheet is graded after the bake. The ink line is already near
# black and survives the grade.
WORLD_VALUE = 0.62        # overall brightness kept
WORLD_SATURATION = 0.60   # how much of the pack's hue survives
WORLD_TINT = (0.88, 0.94, 1.10)   # cool slate, like the floor's tint


def world_grade(png_path):
    import numpy as np
    from PIL import Image
    im = Image.open(png_path).convert("RGBA")
    a = np.asarray(im).astype(np.float32)
    rgb, alpha = a[..., :3] / 255.0, a[..., 3:]
    grey = (rgb * np.array([0.299, 0.587, 0.114])).sum(-1, keepdims=True)
    rgb = grey + (rgb - grey) * WORLD_SATURATION
    rgb = rgb * WORLD_VALUE * np.array(WORLD_TINT)
    out = np.concatenate([np.clip(rgb, 0, 1) * 255.0, alpha], -1)
    Image.fromarray(out.astype(np.uint8), "RGBA").save(png_path)


def frost_grade(png_path):
    """The world grade, then frost: toward a cool, pale grey-blue, for the
    Arctic's trees. Snow is the one light ground (MAP_PIPELINE.md)."""
    import numpy as np
    from PIL import Image
    world_grade(png_path)
    im = Image.open(png_path).convert("RGBA")
    a = np.asarray(im).astype(np.float32)
    rgb, alpha = a[..., :3] / 255.0, a[..., 3:]
    grey = (rgb * np.array([0.299, 0.587, 0.114])).sum(-1, keepdims=True)
    frost = np.array([0.55, 0.62, 0.72]) * (0.35 + grey)
    rgb = rgb * 0.55 + frost * 0.45
    out = np.concatenate([np.clip(rgb, 0, 1) * 255.0, alpha], -1)
    Image.fromarray(out.astype(np.uint8), "RGBA").save(png_path)
