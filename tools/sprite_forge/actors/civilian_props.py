"""Ground poses of the items dropped by spooked city civilians."""
from forge import Clip, Key, Model
from nyx import attach_prop
from _civilian import BUSINESSMAN, GRANDMA, KID, RIM, STYLE, model_path

NAME = "CivilianProps"
CELL = (44, 44, 31)
PROPS = GRANDMA + KID + BUSINESSMAN


def build():
    model = Model(NAME)
    for name, height, _ in PROPS:
        model.joint(name, None, (0, 0, height / 2))
        attach_prop(model, model_path(name), name, height, (0, 0, 0),
                    material=name)
    return model, {}


def clips():
    clips = []
    for name, _, _ in PROPS:
        pose = {prop: (0, 0, 0, 0) for prop, _, _ in PROPS}
        pose[name] = (0, 0, 0, 1)
        root = (0, 0, 0)
        if name in ("KidLollipop", "BusinessmanPhone"):
            pose[name] = (76, 0, 0, 1)
            root = (0, 0, -0.08)
        clips.append(Clip(name, 1, 1, True, [Key(0, pose, root), Key(1, pose, root)]))
    return clips
