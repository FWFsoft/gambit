"""Shared civilian motion and the props mounted on their wrists."""
import math
import os

from forge import Clip, Key, Model
from nyx import attach_prop
from _venox_thug import REPO, with_
import skin

STYLE = "ink"
RIM = (177, 157, 181)
CELL = (112, 108, 91)

# Model, height in forge units, hand. The ground sheet uses the same sizes.
GRANDMA = (("GrandmaBagA", 0.39, "L"), ("GrandmaBagB", 0.36, "R"))
KID = (("KidLollipop", 0.29, "R"),)
BUSINESSMAN = (("BusinessmanBriefcase", 0.32, "L"),
               ("BusinessmanPhone", 0.23, "R"))


def model_path(name):
    return os.path.join(REPO, "art", "models", name + ".glb")


def build_civilian(name, height, props, stoop):
    model = Model(name)
    path = model_path(name)
    skin.attach(model, path, height, skin.load_fit(path))
    for prop, size, hand in props:
        wrist = "wrist_" + hand
        model.joint(prop, wrist, model.rest_world(wrist))
        attach_prop(model, model_path(prop), prop, size,
                    (0.0, -0.035, -size * 0.34), material=prop)
    return model, stand(stoop)


def stand(stoop, breath=0):
    return {
        "abdomen": (stoop, 0, 0), "chest": (breath * 3, 0, 0),
        "neck": (-stoop * 0.6, 0, 0),
        "shoulder_L": (0, -10, 0), "elbow_L": (-12, 0, 0),
        "shoulder_R": (0, 10, 0), "elbow_R": (-12, 0, 0),
    }


def civilian_clips(height, props, stoop, stride, pace):
    hidden = {prop: (0, 0, 0, 0) for prop, _, _ in props}
    carried = {prop: (0, 0, 0, 1) for prop, _, _ in props}
    if props == KID:
        carried.update(shoulder_R=(-20, 12, 0), elbow_R=(-30, 0, 0),
                       KidLollipop=(150, 0, 0, 1))
    elif props == BUSINESSMAN:
        carried.update(shoulder_R=(-24, 13, 0), elbow_R=(-42, 0, 0),
                       BusinessmanPhone=(135, 0, 0, 1))

    def idle_keys(mounts):
        return [Key(i / 6, dict(stand(stoop, math.sin(i * math.tau / 6)),
                                **mounts), ease="linear")
                for i in range(7)]

    run = []
    for i in range(9):
        phase = i * math.tau / 8
        swing = math.sin(phase)
        pose = with_(stand(stoop + 13), **hidden,
                     hips=(0, 0, 7 * swing), chest=(5, 0, -9 * swing),
                     shoulder_L=(-14 - 32 * swing, -16, 0),
                     shoulder_R=(-14 + 32 * swing, 16, 0),
                     elbow_L=(-57, 0, 0), elbow_R=(-57, 0, 0),
                     hip_L=(stride * swing - 8, -4, 0),
                     hip_R=(-stride * swing - 8, 4, 0),
                     knee_L=(10 + max(0, swing) * stride * 1.4, 0, 0),
                     knee_R=(10 + max(0, -swing) * stride * 1.4, 0, 0))
        run.append(Key(i / 8, pose, (0, 0, 0.03 * height * abs(math.cos(phase))),
                       ease="linear"))

    neutral = dict(stand(stoop), **hidden)
    flinch = with_(neutral, chest=(-16, 0, 10), head=(-15, 0, 0),
                   shoulder_L=(-26, -28, 0), shoulder_R=(-26, 28, 0),
                   elbow_L=(-54, 0, 0), elbow_R=(-54, 0, 0))
    return [
        Clip("idle", 6, 7, True, idle_keys(hidden)),
        Clip("carry", 6, 7, True, idle_keys(carried)),
        Clip("run", 8, pace, True, run),
        Clip("hit", 4, 16, False, [
            Key(0, neutral), Key(0.33, flinch), Key(1, neutral)]),
        Clip("death", 7, 12, False, [
            Key(0, flinch),
            Key(0.4, with_(flinch, knee_L=(48, 0, 0), knee_R=(48, 0, 0)),
                (0, 0, -0.13 * height)),
            Key(1, neutral, (0, -0.44 * height, 0.12 * height),
                rot=(-88, 0, 0))]),
    ]
