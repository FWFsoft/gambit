"""Mixamo takes as forge clips, shared by the heroes (2026-12-29).

A take is retargeted once per hero with tools/sprite_forge/mixamo.py into
art/models/mocap/<Hero>_<take>.json (our joints' angles, XYZ Euler degrees,
plus the hips' offset scaled to the hero). This module turns those files into
clips the same way for everyone:

  take(...)  THE DEFAULT (the human, 2026-12-29): the whole take, every frame,
             at its own fps, as Mixamo made it on our skeleton (which is
             Mixamo's). Use it for every Mixamo clip. loop() and shot()
             below cut, resample and blend; they are the old way, kept only
             until each hero moves to take().

  loop(...)  a cycle (idle, run): the whole take, or a window of it, looped
             at the take's own speed.
  shot(...)  a one-off (attack, hit, death): a window of the take, eased in
             from the hero's idle and, if asked, back out to it.

Every clip is in place: the game moves the hero, so the hips keep their
height from the take but no horizontal travel.
"""

import json
import math
import os

import _hero as h
import skin

_TABLES = {}


def joint_table(name, model, height, fit, **options):
    """The body's joints (fingers too, with hands=True) and their rest
    positions, for mixamo.py: the same positions build() gives the model
    (pass the same skin options)."""
    if name not in _TABLES:
        import bpy
        data = skin.prepare(os.path.join(h.REPO, model), height, fit,
                            log=lambda *a: None, **options)
        bpy.data.objects.remove(data["obj"], do_unlink=True)
        _TABLES[name] = table_of(data)
    return _TABLES[name]


def table_of(data):
    """A joint table from skin.prepare's result: the joints, then the thumbs'
    end points (parented to the thumb), which mixamo.py needs to turn a bone
    that has no child joint. mixamo.py writes angles for joints only."""
    out = [(n, p, tuple(float(c) for c in data["rest_pos"][n]))
           for n, p in data["skeleton"] if n != "jaw"]
    owner = {}
    for n, _ in data["skeleton"]:
        for j, tail in (skin.MIXAMO_TAILS if "spine1" in data["rest_pos"] else
                        skin.HUMANOID_HANDS_TAILS).items():
            owner.setdefault(tail, j)
    for tail, p in data.get("rest_tails", {}).items():
        if tail in owner and owner[tail] in data["rest_pos"]:
            out.append((tail, owner[tail], tuple(float(c) for c in p)))
    return out


def path(hero, take):
    return os.path.join(h.REPO, f"art/models/mocap/{hero}_{take}.json")


def have(hero, take):
    return os.path.exists(path(hero, take))


def load(hero, take):
    p = path(hero, take)
    assert os.path.exists(p), f"missing {p}: retarget it with mixamo.py"
    with open(p) as f:
        return json.load(f)


def _mix(a, b, w):
    """Joint angles from a toward b, each the short way round."""
    out = []
    for x, y in zip(a, b):
        d = (y - x + 180.0) % 360.0 - 180.0
        out.append(x + d * w)
    return tuple(out)


def _smooth(x):
    x = min(1.0, max(0.0, x))
    return x * x * (3 - 2 * x)


def pose_at(hero, take, frame=0, base=None):
    """One frame of a take as a full pose (base fills joints it lacks)."""
    fr = load(hero, take)["frames"][frame]
    out = dict(base or {})
    out.update({j: tuple(v) for j, v in fr["pose"].items()})
    return out, fr["offset"][2]


def loop(name, hero, take, frames, base=None, window=(0.0, 1.0), fps=None,
         post=None, bob=0.0, lift=None):
    """A looping clip from a cycle take. The last source frame usually
    repeats the first, so the window's end is left out of the cycle."""
    from forge import Clip, Key
    data = load(hero, take)
    src = data["frames"]
    last = len(src) - 1
    a, b = int(round(window[0] * last)), int(round(window[1] * last))
    span = max(1, b - a)
    keys = []
    for i in range(frames + 1):
        fr = src[a + int(round(i * span / frames)) % span]
        pose = dict(base or {})
        pose.update({j: tuple(v) for j, v in fr["pose"].items()})
        hands(pose)
        if post:
            pose = post(pose, i / frames)
        z = (fr["offset"][2] if lift is None else lift) + bob * math.sin(2 * math.pi * i / frames)
        keys.append(Key(i / frames, pose, (0.0, 0.0, z), (0, 0, 0), "linear"))
    if fps is None:
        fps = max(1, round(frames * data["fps"] / span))
    return Clip(name, frames, fps, True, keys, overlap=0.0)


def moving(frames, lo=0.03, hi=0.97):
    """The window (0..1) where the body moves: between lo and hi of the
    take's summed joint turning, so still frames at either end drop out."""
    import numpy as np
    joints = sorted(frames[0]["pose"])
    a = np.array([[frames[i]["pose"][j][:3] for j in joints] for i in range(len(frames))])
    d = np.abs((np.diff(a, axis=0) + 180.0) % 360.0 - 180.0).sum((1, 2))
    c = np.concatenate([[0.0], np.cumsum(d)])
    c /= max(c[-1], 1e-9)
    last = len(frames) - 1
    return (int(np.searchsorted(c, lo)) / last,
            min(last, int(np.searchsorted(c, hi)) + 1) / last)


def shot(name, hero, take, home, home_z, frames=None, fps=None, window="auto",
         blend="both", blend_in=0.2, blend_out=0.3, post=None, rate=12.0,
         most=16):
    """A one-off clip: the take's window, eased from `home` (the idle's first
    pose, at hips height home_z) into the take and, for "both", back out.
    window "auto" keeps where the body moves (moving()). frames and fps
    default to the take's own speed sampled at `rate` a second, at most
    `most` frames (a longer move plays faster)."""
    from forge import Clip, Key
    assert blend in ("in", "out", "both", "none"), blend
    data = load(hero, take)
    src = data["frames"]
    if window == "auto":
        window = moving(src)
    last = len(src) - 1
    a, b = int(round(window[0] * last)), int(round(window[1] * last))
    seconds = max(1, b - a) / data["fps"]
    if frames is None:
        frames = max(6, min(most, int(round(seconds * rate))))
    if fps is None:
        fps = max(6, int(round(frames / seconds)))
    keys = []
    for i in range(frames):
        u = i / max(1, frames - 1)
        fr = src[min(last, int(round(a + (b - a) * u)))]
        w = 1.0
        if blend in ("in", "both"):
            w = min(w, _smooth(u / blend_in))
        if blend in ("out", "both"):
            w = min(w, _smooth((1.0 - u) / blend_out))
        pose = dict(home)
        for j, v in fr["pose"].items():
            pose[j] = _mix(home[j][:3], v, w) if j in home else tuple(v)
        hands(pose)
        if post:
            pose = post(pose, u)
        z = home_z + (fr["offset"][2] - home_z) * w
        keys.append(Key(u, pose, (0.0, 0.0, z), (0, 0, 0), "linear"))
    return Clip(name, frames, fps, False, keys, overlap=0.0)


RELAXED = {"fingers": (-30, 0, 0), "tips": (-40, 0, 0)}


def hands(pose):
    """Fingers a little curled where nothing else sets them: a Meshy hand is
    modelled flat and open, which reads as a paddle."""
    for s in "LR":
        if f"index1_{s}" in pose or f"fingers_{s}" in pose:
            continue                     # the take moves these fingers
        for j, v in RELAXED.items():
            pose.setdefault(f"{j}_{s}", v)
    return pose


def fists(pose, curl=(-80, 0, 0), tips=(-90, 0, 0)):
    """Both hands closed (bodies built with hands=True)."""
    for s in "LR":
        pose[f"fingers_{s}"], pose[f"tips_{s}"] = curl, tips
    return pose


def mirror(frame):
    """A take's frame seen in a mirror: left and right change places, the same
    as Mixamo's own Mirror box. For a move only one hand has (a lead-hand
    body jab played as the rear-hand body cross)."""
    other = {"_L": "_R", "_R": "_L"}
    x, y, z = frame["offset"]
    return {"offset": [-x, y, z],
            "pose": {j[:-2] + other[j[-2:]] if j[-2:] in other else j:
                     [v[0], -v[1], -v[2]] for j, v in frame["pose"].items()}}


def take(name, hero, take_name, loop=False, mirrored=False):
    """A Mixamo take exactly as Mixamo made it: every frame at the take's own
    frame rate, nothing cut, resampled or blended. Only the horizontal root
    travel is dropped (the game moves the hero). A loop drops its last frame,
    which repeats the first."""
    from forge import Clip, Key
    src = load(hero, take_name)
    assert src is not None, f"missing {path(hero, take_name)}: retarget it with mixamo.py"
    frames = src["frames"][:-1] if loop else src["frames"]
    if mirrored:
        frames = [mirror(f) for f in frames]
    n = len(frames)
    assert n >= 2, f"{hero}_{take_name}: too short"
    steps = n if loop else n - 1
    keys = []
    for i in range(steps + 1):
        fr = frames[i % n]
        keys.append(Key(i / steps, {j: tuple(v) for j, v in fr["pose"].items()},
                        (0.0, 0.0, fr["offset"][2]), (0, 0, 0), "linear"))
    return Clip(name, n, src["fps"], loop, keys, overlap=0.0)


def _slerp_pose(a, b, w):
    """Between two of the take's own frames: each joint turned the short way
    round as a whole rotation (no per-angle easing, which bends arms that
    Mixamo never bent)."""
    from mathutils import Euler
    out = {}
    for j, va in a.items():
        vb = b.get(j, va)
        qa = Euler([math.radians(x) for x in va], "XYZ").to_quaternion()
        qb = Euler([math.radians(x) for x in vb], "XYZ").to_quaternion()
        e = qa.slerp(qb, w).to_euler("XYZ", Euler([math.radians(x) for x in va], "XYZ"))
        out[j] = tuple(math.degrees(x) for x in e)
    return out


def cut(name, hero, take_name, frames, fps, window=(0.0, 1.0), loop=False,
        mirrored=False):
    """The game's sheet version of a take: step 2 of the procedure, after the
    take plays right on the rig as a whole. `frames` evenly spaced samples of
    the take between `window` (fractions of its length), played at `fps`.
    The motion is the take's, between its own frames; nothing is blended into
    a code pose. Which part of the take, how many frames and how fast are game
    feel, tuned per move with the human."""
    from forge import Clip, Key
    src = load(hero, take_name)
    assert src is not None, f"missing {path(hero, take_name)}: retarget it with mixamo.py"
    raw = src["frames"]
    if mirrored:
        raw = [mirror(f) for f in raw]
    last = len(raw) - 1
    a, b = window
    assert 0.0 <= a < b <= 1.0, window
    assert frames >= 2
    steps = frames if loop else frames - 1
    keys = []
    for i in range(steps + 1):
        u = (i % frames) / steps if loop else i / steps
        x = (a + (b - a) * u) * last
        k = min(int(x), last - 1)
        w = x - k
        f0, f1 = raw[k], raw[k + 1]
        pose = _slerp_pose(f0["pose"], f1["pose"], w)
        z = f0["offset"][2] + (f1["offset"][2] - f0["offset"][2]) * w
        keys.append(Key(i / steps, pose, (0.0, 0.0, z), (0, 0, 0), "linear"))
    return Clip(name, frames, fps, loop, keys, overlap=0.0)
