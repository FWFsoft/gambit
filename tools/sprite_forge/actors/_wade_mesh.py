"""Wade's body from his generated model, on his existing motion.

The body is art/models/Wade.glb (Meshy, from the A-pose concept art), on
the joints a human placed (art/models/Wade.fit.json). Nothing here changes
his proportions: the only scaling is the stretch on a punch's smear frames.

The motion is data (anim.py): controls, which say where the hips, hands and
feet are, and the clips that use them. The starting point is the shipped
Wade's motion (_wade_boxing.py) solved for this body, from the guard a human posed
on it. Once a human has saved from the pose editor,
art/models/Wade.anim.json replaces the starting point.

The production wade.py exports this actor. _wade_boxing.py retains the
original motion controls used as the starting point when no saved animation
exists. Preview this actor with preview.py wade idle out.png 0,6.

"""

import math
import os

import bpy

import _rig
import anim
import forge
from forge import Model
import skin
import _mixamo_kit as mk
import _wade_boxing as wade

REPO = os.path.dirname(os.path.dirname(os.path.dirname(os.path.dirname(
    os.path.abspath(__file__)))))

NAME = "Wade"
MODEL = "art/models/Wade.glb"
HEIGHT = 1.95
YAW = 0.0
STYLE = "ink"
RIM = wade.RIM
CELL = wade.CELL
FOLLOW = {}      # the sash is part of the mesh here, so nothing swings yet

# Saved from the joint editor (fit.py --editor) as art/models/Wade.fit.json.
# Until a human saves one this is empty and the automatic guess is used.
FIT = skin.load_fit(os.path.join(REPO, MODEL))


def build():
    m = Model(NAME)
    skin.attach(m, os.path.join(REPO, MODEL), HEIGHT, FIT, yaw=YAW, mixamo=True)
    # The clips key these two; on the mesh body they carry nothing.
    m.joint("hair", "head", m.rest_world("head"))
    m.joint("sash", "hips", m.rest_world("hips"))
    return m, guard()


_TABLE = None


def joint_table():
    """This body's joints as [(name, parent, rest position)], for the rig.
    The same positions build() gives the model."""
    global _TABLE
    if _TABLE is None:
        data = skin.prepare(os.path.join(REPO, MODEL), HEIGHT, FIT, yaw=YAW, log=lambda *a: None, mixamo=True)
        bpy.data.objects.remove(data["obj"], do_unlink=True)
        _TABLE = mk.table_of(data)
    return _TABLE


def rig():
    return _rig.Rig(joint_table())


def current():
    """The saved animation if there is one, else the starting point."""
    data = anim.load(os.path.join(REPO, MODEL)) or animation()
    anim.check(data)
    return data


# The sheet plays every take whole (its moving part) at its own speed, drawn
# at GAME_FPS: "looks right first" (the human, 2026-12-29). Fitting the punches
# to the kit's timing, and the effects to the fists, comes after, move by move.
GAME_FPS = 12


def clips():
    """What the game's sheet plays: each Mixamo take cut by _mixamo_kit.cut,
    its moving part at the take's own speed, GAME_FPS frames a second. The
    bench (takes()) shows the same takes at every frame."""
    import _mixamo_kit as mk
    out = []
    for name, take, loop in [("idle", "idle", True), ("run", "run", True),
                             ("hit", "hit", False), ("death", "death", False)] + \
            [(n, spec[0], False) for n, spec in MOCAP_KIT.items()]:
        src = mk.load("Wade", take)
        last = len(src["frames"]) - 1
        window = (0.0, 1.0) if loop else mk.moving(src["frames"], 0.02, 0.98)
        seconds = (window[1] - window[0]) * last / src["fps"]
        frames = max(6, round(seconds * GAME_FPS))
        out.append(mk.cut(name, "Wade", take, frames, GAME_FPS, window, loop,
                          mirrored=name in MIRRORED))
    return out


def takes():
    """Every clip as the whole Mixamo take, every frame at its own rate: what
    the rig bench plays to check the rig (the skeleton is Mixamo's)."""
    return [full_take("idle", "idle", True), full_take("run", "run", True),
            full_take("hit", "hit", False), full_take("death", "death", False)] + mocap_kit()


# ---------------------------------------------------------------------------
# The kit from Mixamo (docs/design/wade-mixamo-list.md)
# ---------------------------------------------------------------------------

# Mixamo takes retargeted onto him (tools/sprite_forge/mixamo.py) and saved
# as art/models/mocap/Wade_<take>.json. name: (take, window of the take
# (0..1), frames, fps, blend). Windows were picked from each take's motion
# profile (where the body moves). None loop: the held states (guard, the
# stool, the canvas) hold their last frame (src/ArenaView.cpp). The game
# names which clip each Arena::WadeForm plays in src/ArenaView.cpp.
#
# The Mixamo boxer stands bladed (hips about 45 degrees side-on) and Wade's
# guard is a square peek-a-boo, so a clip cut straight in would snap his
# stance. `blend` eases from his guard into the take ("in"), back out to it
# at the end ("out"), or both. The punches keep the take's own aim: the jab
# lands straight ahead because of the blade.
MOCAP_KIT = {
    "jab": ("jab", (0.0, 0.5), 8, 20, "both"),                # Q, the auto
    # 13 frames (every other frame of the take), not 9: with 9 the arm's
    # extension fell between two frames and the cross snapped. Same 0.41 s.
    "cross": ("cross", (0.3, 0.72), 13, 32, "both"),          # W, Guard's counter
    "hook_L": ("hook", (0.08, 0.55), 9, 20, "both"),          # E, lead hand
    "hook_R": ("hook_mirror", (0.08, 0.55), 9, 20, "both"),   # E, rear hand
    "body": ("body_jab", (0.0, 0.5), 8, 20, "both"),          # Shift-Q
    "liver": ("liver", (0.22, 0.55), 9, 18, "both"),          # Shift-E
    "uppercut": ("uppercut", (0.05, 0.5), 10, 18, "both"),    # F, R
    "step": ("step", (0.0, 1.0), 6, 24, "both"),              # D
    "slip": ("slip", (0.18, 0.42), 7, 16, "both"),            # Shift-D
    "guard": ("guard", (0.0, 0.25), 6, 16, "in"),             # Shift-R held
    "knockdown": ("knockdown", (0.15, 0.9), 12, 12, "in"),    # Beat the Count: down
    "get_up": ("get_up", (0.0, 0.8), 14, 14, "out"),          # ...and up
    "sit": ("sit", (0.0, 0.92), 12, 12, "in"),                # Shift-F, the stool
    "ko_nod": ("ko_nod", (0.0, 0.5), 8, 14, "both"),          # the knockout nod
    "body_cross": ("body_jab", (0.0, 0.5), 8, 20, "both"),    # Shift-W, rear hand
}
# Clips that play their take the other way round: a cross is thrown with the
# rear hand, and the only body punch we have is a lead-hand one.
MIRRORED = {"body_cross"}
# His idle is a Mixamo boxing idle (Wade_idle.json), the whole loop at its own
# speed. Every kit clip eases out of its first frame and back into it, so they
# join the idle without a snap.
IDLE_FRAMES, IDLE_FPS = 20, 9
BLEND_IN = 0.25     # of the clip, eased from the idle into the take
BLEND_OUT = 0.3     # ...and from the take back to the idle


def _load_mocap(take):
    import json
    path = os.path.join(REPO, f"art/models/mocap/Wade_{take}.json")
    assert os.path.exists(path), f"missing {path}: retarget it with mixamo.py"
    with open(path) as f:
        return json.load(f)


def _mirror(frame):
    """A take's frame seen in a mirror: left and right change places. The same
    as Mixamo's own Mirror box (compare Wade_hook with Wade_hook_mirror)."""
    other = {"_L": "_R", "_R": "_L"}
    x, y, z = frame["offset"]
    return {"offset": [-x, y, z],
            "pose": {j[:-2] + other[j[-2:]] if j[-2:] in other else j:
                     [v[0], -v[1], -v[2]] for j, v in frame["pose"].items()}}


def _weight(u, blend):
    """How much of the take shows at u (0..1): 0 is his idle."""
    def smooth(x):
        x = min(1.0, max(0.0, x))
        return x * x * (3 - 2 * x)
    w = 1.0
    if blend in ("in", "both"):
        w = min(w, smooth(u / BLEND_IN))
    if blend in ("out", "both"):
        w = min(w, smooth((1.0 - u) / BLEND_OUT))
    return w


def _mix(a, b, w):
    """A joint's rotation from a toward b, the shortest way round as one
    rotation (slerp). Easing the three angles one by one swung a shoulder
    the long way round: Mixamo's cross reads (79, 101, 84) mid-punch, a
    fine pose that per-angle easing toward the idle whipped about."""
    import math
    from mathutils import Euler
    if w <= 0.0:
        return tuple(a)
    if w >= 1.0:
        return tuple(b)
    ea = Euler([math.radians(x) for x in a], "XYZ")
    eb = Euler([math.radians(x) for x in b], "XYZ")
    # Written near whichever end it is closer to, so neighbouring frames
    # (the idle's, or the take's own) read as the same rotation.
    e = ea.to_quaternion().slerp(eb.to_quaternion(), w).to_euler("XYZ", eb if w >= 0.5 else ea)
    return tuple(math.degrees(x) for x in e)


def mocap_clip(name, spec, base):
    from forge import Clip, Key
    take, (w0, w1), frames, fps, blend = spec
    assert 0.0 <= w0 < w1 <= 1.0, f"{name}: bad window {w0}..{w1}"
    assert blend in ("in", "out", "both"), f"{name}: bad blend {blend}"
    data = _load_mocap(take)
    src = data["frames"]
    last = len(src) - 1
    a, b = int(round(w0 * last)), int(round(w1 * last))
    keys = []
    for i in range(frames):
        u = i / max(1, frames - 1)
        fr = src[min(last, int(round(a + (b - a) * u)))]
        if name in MIRRORED:
            fr = _mirror(fr)
        w = _weight(u, blend)
        pose = dict(base)
        for j, v in fr["pose"].items():
            pose[j] = _mix(base[j][:3], v, w) if j in base else tuple(v)
        # In place: the game moves him, so no horizontal travel. Height is
        # the take's own: his knees bend with it, and the canvas and the
        # stool are low.
        home = stance_height()
        z = home + (fr["offset"][2] - home) * w
        keys.append(Key(u, pose, (0.0, 0.0, z), (0, 0, 0), "linear"))
    return Clip(name, frames, fps, False, keys, overlap=0.0)


def stance(frame=0):
    """His idle stance: one frame of the Mixamo boxing idle on his body."""
    out = dict(guard())
    for j, v in _load_mocap("idle")["frames"][frame]["pose"].items():
        out[j] = tuple(v)
    return out


def stance_height(frame=0):
    return _load_mocap("idle")["frames"][frame]["offset"][2]


def idle_clip():
    from forge import Clip, Key
    last = len(_load_mocap("idle")["frames"]) - 1      # the same pose as frame 0
    keys = []
    for i in range(IDLE_FRAMES + 1):
        f = int(round(last * i / IDLE_FRAMES)) % last
        keys.append(Key(i / IDLE_FRAMES, stance(f), (0.0, 0.0, stance_height(f)),
                        (0, 0, 0), "linear"))
    return Clip("idle", IDLE_FRAMES, IDLE_FPS, True, keys, overlap=0.0)


def from_stance(clip):
    """A clip made for the old guard, eased out of his idle stance and back."""
    from forge import Clip, Key
    home, z0, keys = stance(), stance_height(), []
    for k in clip.keys:
        w = _weight(k.t, "both")
        pose = {j: _mix(home[j][:3], v[:3], w) + tuple(v[3:]) if j in home else v
                for j, v in k.pose.items()}
        x, y, z = k.offset
        keys.append(Key(k.t, pose, (x * w, y * w, z0 + (z - z0) * w), k.rot, "linear"))
    return Clip(clip.name, clip.frames, clip.fps, clip.loop, keys, overlap=0.0)


RUN_FRAMES = 10     # one stride cycle of Wade_run.json (Mixamo "Running")


def run_clip():
    """Mixamo's "Running" (Male Weighted Run), one full stride cycle, looped
    at the take's own speed. In place: the game moves him."""
    from forge import Clip, Key
    src = _load_mocap("run")
    frames = src["frames"][:-1]            # the last frame repeats the first
    n, base = len(frames), dict(stance())
    keys = []
    for i in range(RUN_FRAMES + 1):
        fr = frames[int(round(i * n / RUN_FRAMES)) % n]
        pose = dict(base)
        pose.update({j: tuple(v) for j, v in fr["pose"].items()})
        keys.append(Key(i / RUN_FRAMES, pose, (0.0, 0.0, fr["offset"][2]),
                        (0, 0, 0), "linear"))
    fps = max(1, round(RUN_FRAMES * src["fps"] / n))
    return Clip("run", RUN_FRAMES, fps, True, keys, overlap=0.0)


def full_take(name, take, loop):
    """A Mixamo take as Mixamo made it (_mixamo_kit.take, the shared way);
    MIRRORED clips play it with left and right swapped."""
    import _mixamo_kit
    return _mixamo_kit.take(name, "Wade", take, loop, mirrored=name in MIRRORED)


def mocap_kit():
    return [full_take(name, spec[0], False) for name, spec in MOCAP_KIT.items()]


# ---------------------------------------------------------------------------
# The starting point
# ---------------------------------------------------------------------------

# The guard as a human posed it on this body in the pose editor.
GUARD = {
    "hips": (0, 0, 10), "abdomen": (13, -1.3, -3.2), "chest": (6.6, 1.5, -14.7),
    "neck": (7, 0, -2), "head": (8, 0, -2),
    "shoulder_L": (-75.8, -3.5, 8.3), "elbow_L": (-123.1, -0.5, 0),
    "wrist_L": (-6, 0, 0),
    "shoulder_R": (-78.6, 2.5, -1.9), "elbow_R": (-115.5, -0.3, -1),
    "wrist_R": (-6, 0, 0),
    "hip_L": (-24, -6, -6), "knee_L": (28, 0, 0), "ankle_L": (-6, 6, 0),
    "hip_R": (12, 6, 10), "knee_R": (32, 0, 0), "ankle_R": (-20, -6, 0),
    "hair": (0, 0, 0), "sash": (0, 0, 0),
}


def guard(bounce=0.0, roll=0.0):
    """The guard, with the idle's motion on top: `bounce` 0..1 sinks into
    the knees, `roll` -1..1 weaves the head and shoulders."""
    add = {
        "hips": (0, 0, 3 * roll), "abdomen": (2 * bounce, 0, 0),
        "chest": (3 * bounce, 0, -4 * roll), "head": (0, 0, 4 * roll),
        "shoulder_L": (-2 * roll, 0, 0), "shoulder_R": (2 * roll, 0, 0),
        "hip_L": (-6 * bounce, 0, 0), "knee_L": (14 * bounce, 0, 0),
        "ankle_L": (-8 * bounce, 0, 0),
        "hip_R": (-6 * bounce, 0, 0), "knee_R": (14 * bounce, 0, 0),
        "ankle_R": (-8 * bounce, 0, 0),
    }
    return {j: tuple(r[i] + add.get(j, (0, 0, 0))[i] for i in range(3)) + tuple(r[3:])
            for j, r in GUARD.items()}


class _Recorder(_rig.Rig):
    """A rig that keeps the control keys of every clip it is asked for."""

    def __init__(self, table):
        super().__init__(table)
        self.recorded = {}

    def clip(self, name, frames, fps, keys, base=None):
        self.recorded[name] = [(k[0], k[1], k[2] if len(k) > 2 else "smooth") for k in keys]
        return super().clip(name, frames, fps, keys, base)


def animation():
    """The original boxing clips, solved for this body. _wade_boxing.py authors its
    punches as controls built from its guard, so it is run here with this
    body's rig and guard in place of its own."""
    recorder = _Recorder(joint_table())
    theirs = wade.RIG, wade.guard
    wade.RIG, wade.guard = recorder, guard
    try:
        source = wade.clips()
        home = wade.stance()
    finally:
        wade.RIG, wade.guard = theirs
    base = guard()
    out = anim.Builder()
    # The original punches start and end in its own stance, whose spine is not
    # quite the guard posed on this body. They start and end in that guard.
    posed = recorder.control(base, wade.LOW)
    out.control(posed, "guard")
    for c in source:
        if c.name in recorder.recorded:
            keys = [(f, posed if ctl == home else ctl, how, (0, 0, 0))
                    for f, ctl, how in recorder.recorded[c.name]]
        else:
            # Authored as joint angles: one control per frame reproduces it.
            keys = []
            for f in range(c.frames):
                t = f / c.frames if c.loop else f / max(1, c.frames - 1)
                pose, off, rot = forge.sample(c, t, base)
                keys.append((f, recorder.control(pose, off), "linear", rot))
            if c.loop:
                keys.append((c.frames, keys[0][1], "linear", keys[0][3]))
        out.clip(c.name, c.frames, c.fps, c.loop, c.overlap, keys)
    return out.data()
