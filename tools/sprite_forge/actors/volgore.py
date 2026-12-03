"""Volgore, the Berserker (Defender). Body from art/models/Volgore.glb.

Shape brief: a roaring mountain of muscle in camouflage cargo pants and
combat boots, blue war paint over orange skin, a short blue mohawk,
heavy wrist wraps. He is the widest human in the cast: shoulders and
arms make a broad triangle, and he stands hunched forward with the arms
hanging wide and the fists half-closed, mouth open, ready to grab.

Kit (src/ArenaData.cpp):
  attack     Hamstring: a low backhand swing across the shins.
  secondary  Hooked (hold): reach out with both hands, then haul back
             into his chest; the first 45% is the reach held while
             charging.
  special    Ferocious Bellow: chest up, arms flung back, roaring.
  mobility   Rage Unending: he beats his chest, two blows, and goes
             Berserk.
"""

import os

from forge import Model
import anim
import _hero as h
import _rig
from _hero import with_
import skin

NAME = "Volgore"
MODEL = "art/models/Volgore.glb"
HEIGHT = 2.2
YAW = 0.0
STYLE = "ink"
RIM = (255, 50, 50)                  # his rage red
CELL = (220, 196, 152)
K = HEIGHT / 1.95

FIT = skin.load_fit(os.path.join(h.REPO, MODEL))
# His model was sculpted mid-roar; the jaw lets him close it (measured from
# the centre-line profile of the mesh: chin z 1.90-1.96, the open mouth
# 1.975-2.02, upper lip 2.035).
JAW = {"hinge": (0.05, 2.02), "throat": 1.86, "mouth": 1.99,
       "width": 0.06, "back": 0.05}


HOOK = "art/models/VolgoreHook.glb"
LINK = "art/models/VolgoreChainLink.glb"
HOOK_SIZE = 0.50      # longest side, forge units (he is 2.2): a big meat hook
LINK_SIZE = 0.12      # one link; heavy, so it reads at sprite size
LINKS = 5             # hanging from the fist to the hook's eye
LINK_STEP = 0.72      # links interlock: each pivot this far down the last

# The hanging chain: pivots c1..c3 and the hook's eye. c1 is turned against
# the arm so the chain hangs plumb (hang()); the rest lag on springs, so a
# swing ripples down the chain and the hook whips last.
CHAIN = ["c1", "c2", "c3", "c4", "c5", "hook_eye"]
FOLLOW = {
    "c2": ("c1", 1.0, 140.0, 9.0, 0.0),
    "c3": ("c2", 1.0, 120.0, 8.0, 0.0),
    "c4": ("c3", 1.0, 110.0, 7.5, 0.0),
    "c5": ("c4", 1.0, 100.0, 7.0, 0.0),
    "hook_eye": ("c5", 1.0, 90.0, 6.0, 0.0),
}
ARM_R = ("hips", "abdomen", "chest", "shoulder_R", "elbow_R", "wrist_R")


def build():
    m = Model(NAME)
    skin.attach(m, os.path.join(h.REPO, MODEL), HEIGHT, FIT, yaw=YAW, jaw=JAW,
                hands=True)
    import numpy as np
    # The chain leaves the bottom of the closed fist: the knuckles, a little
    # below (the fingers fold up round it).
    top = np.array(m.rest_world("fingers_R")) + np.array((0.0, 0.0, -0.05))
    down = np.array((0.0, 0.0, -1.0))
    step = LINK_SIZE * LINK_STEP
    parent = "wrist_R"
    for i, name in enumerate(CHAIN[:-1]):
        pivot = top + down * step * i
        m.joint(name, parent, tuple(pivot))
        # Each link turned a quarter from the last, as a real chain hangs.
        h.prop(m, LINK, f"link{i + 1}", name, tuple(pivot + down * LINK_SIZE * 0.5),
               LINK_SIZE, turn=(0, 0, 90 * (i % 2)), material="chain")
        parent = name
    eye = top + down * step * LINKS
    m.joint("hook_eye", parent, tuple(eye))
    h.prop(m, HOOK, "hook", "hook_eye", tuple(eye + down * HOOK_SIZE * 0.5),
           HOOK_SIZE, material="hook")
    return m, stand()


def hang(pose):
    """Turn c1 so the chain hangs straight down whatever the arm does: the
    arm's world rotation (hips to wrist, composed as the forge composes
    them: XYZ Euler, each joint's turn in its parent's frame) inverted."""
    import math
    from mathutils import Euler, Matrix
    world = Matrix.Identity(3)
    for j in ARM_R:
        r = pose.get(j, (0, 0, 0))
        world = world @ Euler([math.radians(a) for a in r[:3]], "XYZ").to_matrix()
    e = world.inverted().to_euler("XYZ")
    pose["c1"] = tuple(math.degrees(a) for a in e)
    return pose


def stand(breath=0.0, shift=0.0, sway=0.0):
    """His idle stance, from the human's isometric pose reference
    (2026-12-01): planted wide, his left foot forward and out, the right
    back, knees soft; the torso upright with the chest out and the chin
    tucked into a scowl; both arms hanging out from his sides (the lats
    push them out), elbows a little bent, both hands fists, the right one
    holding the chain so the hook hangs by his ankle. Each leg keeps
    hip + knee + ankle = 0 so the feet stay flat. breath 0..1 heaves the
    chest and parts the clenched jaw to gritted teeth; shift -1..1 rocks
    his weight between his feet (the spine counters it so the head stays
    level); sway -1..1 swings the hook arm."""
    return hang({
        "hips": (0, 2 * shift, 8 + 2 * shift),
        "abdomen": (4 + 2 * breath, -1.5 * shift, -3),
        "chest": (2 + 3 * breath, -1.5 * shift, -4 - 2 * shift),
        "neck": (-2 - 2 * breath, 0, 0),
        "head": (8 + 2 * breath, 1 * shift, 0),
        "jaw": (-38 + 8 * breath, 0, 0),
        "shoulder_L": (-14 + 2 * breath, -28 - 4 * breath, 0),
        "elbow_L": (-24 - 3 * breath, 0, 0),
        "shoulder_R": (-4 + 6 * sway, 24 + 4 * breath, 0),
        "elbow_R": (-20 - 4 * sway, 0, 0),
        # Front leg (his left), forward and out; back leg (right) behind.
        "hip_L": (-22 - 2 * shift, -9, -14), "knee_L": (30 + 4 * shift, 0, 0),
        "ankle_L": (-8 - 2 * shift, 9, 0),
        "hip_R": (4 + 2 * shift, 6, 10), "knee_R": (18 - 4 * shift, 0, 0),
        "ankle_R": (-22 + 2 * shift, -6, 0),
        "fingers_R": (-80, 0, 0), "tips_R": (-90, 0, 0),
        "fingers_L": (-80, 0, 0), "tips_L": (-90, 0, 0),
    })


GROUND = -0.042   # o() units: stand()'s soles sit 0.047 above the floor


def o(x, y, z):
    return (x * K, y * K, z * K)


def idle(frames=16, fps=8):
    """Two seconds of a caged animal: his weight rocks foot to foot once,
    and he takes two heavy breaths through clenched teeth in that time
    (each exhale parts the jaw and drops the shoulders). The hook arm swings
    a beat behind the rock. Overlap: hips lead, the fists and head trail."""
    from forge import Clip, Key
    import math
    keys = []
    for f in range(frames + 1):
        t = f / frames
        shift = math.sin(2 * math.pi * t)
        breath = 0.5 - 0.5 * math.cos(4 * math.pi * t)
        sway = math.sin(2 * math.pi * t - 1.2)
        # GROUND: bent knees lift the soles; drop him back onto them.
        keys.append(Key(t, stand(breath, shift, sway),
                        o(0.018 * shift, 0, GROUND - 0.012 * breath),
                        ease="linear"))
    return Clip("idle", frames, fps, True, keys, overlap=0.045)


# ---- motion as data (the pose editor) ------------------------------------
# The idle is posed by a human in the pose editor (pose_editor.py) as two
# controls, "weight left" and "weight right"; the rig solves them and the
# code adds what the rig does not drive: breathing, the jaw, the fists and
# the chain (post()). Saved to art/models/Volgore.anim.json.

_TABLE = None


def joint_table():
    """The humanoid joints and their rest positions, for the rig: the same
    positions build() gives the model."""
    global _TABLE
    if _TABLE is None:
        import bpy
        data = skin.prepare(os.path.join(h.REPO, MODEL), HEIGHT, FIT, yaw=YAW,
                            jaw=JAW, hands=True, log=lambda *a: None)
        bpy.data.objects.remove(data["obj"], do_unlink=True)
        _TABLE = [(n, p, tuple(float(c) for c in data["rest_pos"][n]))
                  for n, p in skin.HUMANOID]
    return _TABLE


def rig():
    return _rig.Rig(joint_table())


# Where his feet stand in the idle, from the human's isometric pose
# reference: a fighter's stance facing his target. The left foot is
# forward, pointing where he faces, the leg reaching forward nearly
# straight; the right foot is back under his body, turned out toward his
# right, its knee bent and carrying his weight. In model space (his left is
# +x, forward is -y); z is the ankle's height when the sole is on the
# floor. Knees aim over the toes.
FEET = {"R": ((-0.20, 0.10, 0.239), -65.0),
        "L": ((0.22, -0.26, 0.239), 20.0)}
HIPS_DROP = -0.09     # forge units: the bent back knee lowers him
HIPS_OVER = -0.03     # his weight sits over the back (right) foot
HIPS_BACK = 0.02


def plant(c):
    """A control's legs replaced by the planted stance: feet on the floor
    where FEET puts them, toes turned out, knees over the toes."""
    import math
    out = dict(c)
    for s_, (at, yaw) in FEET.items():
        out[f"foot_{s_}"] = at
        out[f"footrot_{s_}"] = (0.0, 0.0, yaw)
        toe = (math.sin(math.radians(yaw)), -math.cos(math.radians(yaw)), 0.0)
        hip = (at[0] * 0.6, 0.035, 1.0)
        out[f"knee_{s_}"] = _rig.aim(hip, (toe[0], toe[1] - 0.3, 0.0))
    return out


def animation():
    """The starting point: the planted stance, his weight leaning onto one
    foot and then the other (the feet stay where they are)."""
    r = rig()
    out = anim.Builder()
    keys = []
    for name, shift in (("weight left", 1.0), ("weight right", -1.0)):
        offset = (HIPS_OVER + 0.02 * shift, HIPS_BACK, HIPS_DROP)
        c = plant(r.control(stand(0.0, shift, 0.0), offset))
        out.control(c, name)
        keys.append(c)
    none = (0, 0, 0)
    out.clip("idle", 16, 8, True, 0.045,
             [(0, keys[0], "smooth", none), (8, keys[1], "smooth", none),
              (16, keys[0], "smooth", none)])
    return out.data()


def current():
    """The saved animation if there is one, else the starting point."""
    data = anim.load(os.path.join(h.REPO, MODEL)) or animation()
    anim.check(data)
    return data


def post(clip):
    """What the rig does not drive, laid on every solved frame: the idle's
    breathing (chest and clenched jaw, two breaths a loop), the fists, and
    the chain hanging plumb from the right fist."""
    import math
    for k in clip.keys:
        p = k.pose
        breath = 0.0
        if clip.name == "idle":
            breath = 0.5 - 0.5 * math.cos(4 * math.pi * k.t)
            c = p.get("chest", (0, 0, 0))
            p["chest"] = (c[0] + 3 * breath,) + tuple(c[1:])
        p["jaw"] = (-38 + 8 * breath, 0, 0)
        p["fingers_R"], p["tips_R"] = (-80, 0, 0), (-90, 0, 0)
        p["fingers_L"], p["tips_L"] = (-80, 0, 0), (-90, 0, 0)
        hang(p)
    return clip


def clips():
    if os.environ.get("VOLGORE_MOCAP"):
        return mocap_kit()
    baked = [post(c) for c in anim.bake(current(), rig(), stand())]
    idle_clip = next(c for c in baked if c.name == "idle")
    ready, home = dict(idle_clip.keys[0].pose), tuple(idle_clip.keys[0].offset)
    attacks = kit_clips(ready, home)
    for c in attacks:
        for k in c.keys:
            hang(k.pose)
    attacks += mocap_clips(ready)
    for c in attacks:
        for k in c.keys:
            hang(k.pose)
    names = {c.name for c in baked} | {c.name for c in attacks}
    # The four-button kit's attack/secondary/special/mobility are replaced
    # by the kit clips; run, hit and death stay until they are redone.
    keep = [c for c in legacy_clips() if c.name not in names
            and c.name in ("run", "hit", "death")]
    for c in keep:
        for k in c.keys:
            hang(k.pose)
    return baked + attacks + keep


# ---- motion capture (tools/sprite_forge/mixamo.py) -------------------------
# Mixamo animations retargeted onto his skeleton and saved as JSON. Each is
# sampled down to the game's frame rate; the jaw, fists and chain are laid
# on top as in his other clips.
# The whole kit from Mixamo, off the shelf (the human asked to see it,
# 2026-12-01). Set VOLGORE_MOCAP=1 to build with these in place of the
# hand-built clips. name: (source, window of the source (0..1), frames,
# fps, loop, jaw open from..to as a fraction of the clip). The window cuts
# a long take down to the move itself; frames are sampled evenly in it.
MOCAP_KIT = {
    "idle": ("idle", (0.0, 1.0), 12, 6, True, (2.0, 2.0)),
    "run": ("run", (0.0, 1.0), 8, 11, True, (2.0, 2.0)),
    "hit": ("hit", (0.0, 0.6), 5, 14, False, (0.1, 0.6)),
    "death": ("death", (0.0, 1.0), 10, 10, False, (0.0, 0.4)),
    "lash": ("lash", (0.1, 0.75), 8, 14, False, (0.4, 0.7)),
    # Blood Price and Chain Sweep at about the take's own speed (the first
    # bake ran them 2-3x fast: the sweep read as a burst, not a spin).
    "blood_price": ("blood_price", (0.0, 1.0), 9, 10, False, (0.4, 0.8)),
    "sweep": ("sweep", (0.03, 0.5), 14, 10, False, (0.1, 0.6)),
    "cleave": ("cleave", (0.05, 0.85), 9, 14, False, (0.35, 0.7)),
    # Windows below were picked from the take's motion profile (where the
    # body actually moves), not by guessing.
    "into_red": ("into_red", (0.05, 0.38), 11, 12, False, (0.3, 0.95)),
    "gore": ("gore", (0.05, 0.8), 9, 14, False, (0.4, 0.7)),
    "hook_throw": ("hook_throw", (0.0, 0.85), 10, 14, False, (0.4, 0.7)),
    "drag": ("drag", (0.45, 0.62), 10, 12, False, (0.3, 0.8)),
    "scar": ("scar", (0.3, 0.72), 9, 12, False, (2.0, 2.0)),
    "grit": ("grit", (0.0, 0.6), 8, 14, False, (2.0, 2.0)),
    "howl": ("battlecry", (0.15, 0.6), 11, 12, False, (0.2, 0.9)),
    "leap": ("leap", (0.0, 0.85), 12, 12, False, (0.4, 0.7)),
    "veins": ("veins", (0.0, 0.9), 9, 14, False, (0.5, 0.9)),
}
MOCAP = {}  # extra test clips outside the kit


def _load_mocap(src):
    import json
    full = os.path.join(h.REPO, f"art/models/mocap/Volgore_{src}.json")
    if not os.path.exists(full):
        return None
    with open(full) as f:
        return json.load(f)


def mocap_clip(name, spec, ready):
    from forge import Clip, Key
    src, (w0, w1), frames, fps, loop, (j0, j1) = spec
    data = _load_mocap(src)
    if data is None:
        return None
    all_frames = data["frames"]
    last = len(all_frames) - 1
    a, b = int(round(w0 * last)), int(round(w1 * last))
    count = frames if loop else frames
    keys = []
    for i in range(count + (1 if loop else 0)):
        u = i / count if loop else i / max(1, count - 1)
        fr = all_frames[min(last, int(round(a + (b - a) * (u if u < 1 else 0 if loop else 1))))]
        pose = dict(ready)
        pose.update({j: tuple(v) for j, v in fr["pose"].items()})
        pose["jaw"] = (12 if j0 <= u <= j1 else -38, 0, 0)
        # In place: the game moves him, so the sprite keeps no horizontal
        # travel; height is kept relative to the window's first frame (a
        # jump still leaves the ground and lands where it started).
        base = all_frames[a]["offset"]
        off = (0.0, 0.0, fr["offset"][2] - base[2])
        keys.append(Key(min(u, 1.0), pose, off, (0, 0, 0), "linear"))
    return Clip(name, frames, fps, loop, keys, overlap=0.0)


def mocap_clips(ready):
    out = []
    for name, (path, step, fps, (j0, j1)) in MOCAP.items():
        c = mocap_clip(name, (os.path.basename(path)[8:-5], (0, 1), 12, fps,
                              False, (j0, j1)), ready)
        if c:
            out.append(c)
    return out


def mocap_kit():
    """Every clip off the shelf (MOCAP_KIT), with his fists, jaw and chain."""
    ready = stand()
    out = []
    for name, spec in MOCAP_KIT.items():
        c = mocap_clip(name, spec, ready)
        if c is None:
            continue
        for k in c.keys:
            k.pose["fingers_R"], k.pose["tips_R"] = (-80, 0, 0), (-90, 0, 0)
            k.pose["fingers_L"], k.pose["tips_L"] = (-80, 0, 0), (-90, 0, 0)
            hang(k.pose)
        out.append(c)
    return out


# ---- the twelve-button kit (docs/design/VOLGORE_KIT.md) ---------------------
# One clip per button, each starting and ending in the idle's planted stance
# (`ready`, the idle's first frame) so they blend in and out. Keys are
# deltas on that stance: anticipation, a snap ("out" ease) into the strike,
# a held impact, then recovery; overlap makes the hips lead and the fist
# and hook arrive last. The jaw clenches on effort and opens on the roar.
# The thrown chain past his fist is drawn by the game, at his Reach.

def kit_clips(ready, home):
    from forge import Clip, Key

    def P(jaw=None, **d):
        p = dict(ready)
        for j, (a, b, c) in d.items():
            r = p.get(j, (0, 0, 0))
            p[j] = (r[0] + a, r[1] + b, r[2] + c) + tuple(r[3:])
        if jaw is not None:
            p["jaw"] = (jaw, 0, 0)
        return p

    def at(dx=0.0, dy=0.0, dz=0.0):
        return (home[0] + dx * K, home[1] + dy * K, home[2] + dz * K)

    def clip(name, frames, fps, beats, overlap=0.02):
        keys = [Key(b[0], b[1], b[2], b[3] if len(b) > 3 else (0, 0, 0),
                    b[4] if len(b) > 4 else "smooth") for b in beats]
        return Clip(name, frames, fps, False, keys, overlap=overlap)

    rest = P()
    out = []

    # Auto: Chain Lash. Wind the hook arm back as the body turns away, then
    # whip it forward at full stretch as the hips turn through.
    wind = P(jaw=-38, hips=(0, 0, -10), chest=(4, 0, -22),
             shoulder_R=(30, 30, 0), elbow_R=(-60, 0, 0))
    lash = P(jaw=4, hips=(0, 0, 10), chest=(10, 0, 24), head=(4, 0, 0),
             shoulder_R=(-85, 8, 0), elbow_R=(10, 0, 0),
             shoulder_L=(10, -6, 0))
    out.append(clip("lash", 8, 16, [
        (0.0, rest, at()), (0.35, wind, at(0, 0.02, -0.01)),
        (0.55, lash, at(0, -0.05, -0.02), (0, 0, 0), "out"),
        (0.7, lash, at(0, -0.05, -0.02)), (1.0, rest, at())]))

    # Q, Blood Price: the left forearm comes up; the hook rakes across it.
    bare = P(jaw=-38, chest=(10, 0, 10), head=(14, 0, 0),
             shoulder_L=(-55, 10, 0), elbow_L=(-85, 0, 0),
             shoulder_R=(-55, -18, 0), elbow_R=(-105, 0, 0))
    rake = P(jaw=-28, chest=(14, 0, -14), head=(18, 0, 0),
             shoulder_L=(-50, 10, 0), elbow_L=(-85, 0, 0),
             shoulder_R=(-35, 45, 0), elbow_R=(-25, 0, 0))
    roar = P(jaw=12, chest=(-12, 0, 0), head=(-14, 0, 0),
             shoulder_L=(-10, -10, 0), shoulder_R=(-10, 10, 0))
    out.append(clip("blood_price", 9, 16, [
        (0.0, rest, at()), (0.3, bare, at(0, 0, -0.01)),
        (0.5, rake, at(0, 0, -0.02), (0, 0, 0), "out"),
        (0.75, roar, at(0, 0.01, 0.0)), (1.0, rest, at())]))

    # W, Chain Sweep: arm out level, a full turn on the planted feet, the
    # hook whirling at the end of it.
    out_arm = P(jaw=6, chest=(6, 0, 0), shoulder_R=(-10, 75, 0),
                elbow_R=(5, 0, 0), shoulder_L=(-20, -30, 0),
                hip_L=(-6, 0, 0), knee_L=(10, 0, 0), hip_R=(-6, 0, 0),
                knee_R=(10, 0, 0))
    out.append(clip("sweep", 10, 16, [
        (0.0, rest, at()),
        (0.15, out_arm, at(0, 0, -0.03), (0, 0, 20)),
        (0.45, out_arm, at(0, 0, -0.03), (0, 0, -150), "linear"),
        (0.75, out_arm, at(0, 0, -0.03), (0, 0, -330), "linear"),
        (1.0, rest, at(), (0, 0, -360))], overlap=0.03))

    # E, Reaver's Cleave: both hands up over his head, then the whole body
    # comes down into the blow, knees and all.
    up = P(jaw=16, chest=(-16, 0, 0), head=(-14, 0, 0),
           shoulder_L=(-160, -10, 0), elbow_L=(-40, 0, 0),
           shoulder_R=(-160, 10, 0), elbow_R=(-40, 0, 0))
    down = P(jaw=6, abdomen=(14, 0, 0), chest=(26, 0, 0), head=(8, 0, 0),
             shoulder_L=(-50, 6, 0), elbow_L=(-12, 0, 0),
             shoulder_R=(-50, -6, 0), elbow_R=(-12, 0, 0),
             hip_L=(-12, 0, 0), knee_L=(22, 0, 0), ankle_L=(-10, 0, 0),
             hip_R=(-12, 0, 0), knee_R=(22, 0, 0), ankle_R=(-10, 0, 0))
    out.append(clip("cleave", 10, 16, [
        (0.0, rest, at()), (0.35, up, at(0, 0.03, 0.03)),
        (0.55, down, at(0, -0.06, -0.09), (0, 0, 0), "out"),
        (0.75, down, at(0, -0.06, -0.09)), (1.0, rest, at())]))

    # R, Into the Red: he folds in on himself, fists to chest, then bursts
    # open, arms flung wide, roaring.
    fold = P(jaw=-40, abdomen=(12, 0, 0), chest=(24, 0, 0), head=(16, 0, 0),
             shoulder_L=(-40, 10, 0), elbow_L=(-115, 0, 0),
             shoulder_R=(-40, -10, 0), elbow_R=(-115, 0, 0),
             knee_L=(14, 0, 0), knee_R=(14, 0, 0))
    burst = P(jaw=18, abdomen=(-10, 0, 0), chest=(-22, 0, 0), head=(-24, 0, 0),
              shoulder_L=(-20, -95, 0), elbow_L=(-20, 0, 0),
              shoulder_R=(-20, 95, 0), elbow_R=(-20, 0, 0))
    out.append(clip("into_red", 12, 14, [
        (0.0, rest, at()), (0.3, fold, at(0, 0, -0.06)),
        (0.45, burst, at(0, 0, 0.03), (0, 0, 0), "out"),
        (0.8, burst, at(0, 0, 0.02)), (1.0, rest, at())]))

    # D, Gore: low and forward, the hook rakes up from behind the hip.
    low = P(jaw=-36, abdomen=(14, 0, 0), chest=(22, 0, -18),
            shoulder_R=(40, 25, 0), elbow_R=(-30, 0, 0),
            knee_L=(14, 0, 0), knee_R=(14, 0, 0))
    rip = P(jaw=10, abdomen=(18, 0, 0), chest=(28, 0, 20),
            shoulder_R=(-75, 12, 0), elbow_R=(-30, 0, 0),
            shoulder_L=(15, -10, 0), knee_L=(14, 0, 0), knee_R=(14, 0, 0))
    out.append(clip("gore", 8, 16, [
        (0.0, rest, at()), (0.3, low, at(0, 0.01, -0.05)),
        (0.5, rip, at(0, -0.07, -0.05), (0, 0, 0), "out"),
        (0.7, rip, at(0, -0.07, -0.05)), (1.0, rest, at())]))

    # F, Chain Hook: wind high, throw straight at the target, hold the line,
    # then yank it back, leaning his weight away.
    cock = P(jaw=-36, hips=(0, 0, -12), chest=(-4, 0, -26),
             shoulder_R=(-30, 70, 0), elbow_R=(-100, 0, 0))
    throw = P(jaw=6, hips=(0, 0, 10), chest=(12, 0, 22),
              shoulder_R=(-95, 6, 0), elbow_R=(5, 0, 0))
    yank = P(jaw=14, chest=(-16, 0, -10), head=(-10, 0, 0),
             shoulder_R=(-30, 20, 0), elbow_R=(-125, 0, 0),
             knee_R=(12, 0, 0))
    out.append(clip("hook_throw", 12, 16, [
        (0.0, rest, at()), (0.2, cock, at(0, 0.02, 0)),
        (0.35, throw, at(0, -0.05, -0.01), (0, 0, 0), "out"),
        (0.55, throw, at(0, -0.05, -0.01)),
        (0.7, yank, at(0, 0.05, -0.02), (0, 0, 0), "out"),
        (1.0, rest, at())]))

    # Shift+Q, Chain Drag: both arms fling wide and forward, then haul in
    # hand over hand, leaning back.
    fling = P(jaw=10, chest=(14, 0, 0),
              shoulder_L=(-80, -40, 0), elbow_L=(-8, 0, 0),
              shoulder_R=(-80, 40, 0), elbow_R=(-8, 0, 0))
    haul = P(jaw=-34, chest=(-18, 0, 0), head=(-6, 0, 0),
             shoulder_L=(8, -16, 0), elbow_L=(-120, 0, 0),
             shoulder_R=(8, 16, 0), elbow_R=(-120, 0, 0),
             knee_L=(10, 0, 0), knee_R=(10, 0, 0))
    out.append(clip("drag", 12, 16, [
        (0.0, rest, at()), (0.3, fling, at(0, -0.04, 0), (0, 0, 0), "out"),
        (0.45, fling, at(0, -0.04, 0)),
        (0.65, haul, at(0, 0.06, -0.03), (0, 0, 0), "out"),
        (1.0, rest, at())]))

    # Shift+W, Scar Tissue: he flexes everything, fists in front of the
    # belly, chest crunched, teeth clenched: the skin hardens.
    flex = P(jaw=-40, abdomen=(10, 0, 0), chest=(16, 0, 0), head=(14, 0, 0),
             shoulder_L=(-40, -35, 0), elbow_L=(-110, 0, 0),
             shoulder_R=(-40, 35, 0), elbow_R=(-110, 0, 0),
             knee_L=(8, 0, 0), knee_R=(8, 0, 0))
    out.append(clip("scar", 10, 14, [
        (0.0, rest, at()), (0.3, flex, at(0, 0, -0.03), (0, 0, 0), "out"),
        (0.75, flex, at(0, 0, -0.03)), (1.0, rest, at())]))

    # Shift+E, Grit Your Teeth: brace, forearms crossed in front of the
    # face, knees down.
    brace = P(jaw=-42, abdomen=(10, 0, 0), chest=(18, 0, 0), head=(16, 0, 0),
              shoulder_L=(-75, 12, 0), elbow_L=(-120, 0, 0),
              shoulder_R=(-75, -12, 0), elbow_R=(-120, 0, 0),
              hip_L=(-10, 0, 0), knee_L=(20, 0, 0), ankle_L=(-10, 0, 0),
              hip_R=(-10, 0, 0), knee_R=(20, 0, 0), ankle_R=(-10, 0, 0))
    out.append(clip("grit", 10, 14, [
        (0.0, rest, at()), (0.25, brace, at(0, 0, -0.07), (0, 0, 0), "out"),
        (0.8, brace, at(0, 0, -0.07)), (1.0, rest, at())]))

    # Shift+R, Berserker's Howl: chest up, arms thrown back, roaring.
    draw = P(jaw=-30, chest=(14, 0, 0), head=(12, 0, 0),
             shoulder_L=(-20, -10, 0), elbow_L=(-60, 0, 0),
             shoulder_R=(-20, 10, 0), elbow_R=(-60, 0, 0))
    howl = P(jaw=18, abdomen=(-12, 0, 0), chest=(-22, 0, 0), head=(-26, 0, 0),
             shoulder_L=(35, -55, 0), elbow_L=(-30, 0, 0),
             shoulder_R=(35, 55, 0), elbow_R=(-30, 0, 0))
    out.append(clip("howl", 14, 14, [
        (0.0, rest, at()), (0.2, draw, at(0, 0, -0.03)),
        (0.35, howl, at(0, 0.02, 0.01), (0, 0, 0), "out"),
        (0.85, howl, at(0, 0.02, 0.01)), (1.0, rest, at())]))

    # Shift+D, Take the Pain: crouch, leap reaching forward (the game moves
    # him to the ally), land heavy.
    crouch = P(jaw=-36, abdomen=(14, 0, 0), chest=(18, 0, 0),
               shoulder_L=(20, -10, 0), shoulder_R=(20, 10, 0),
               hip_L=(-24, 0, 0), knee_L=(46, 0, 0), ankle_L=(-22, 0, 0),
               hip_R=(-24, 0, 0), knee_R=(46, 0, 0), ankle_R=(-22, 0, 0))
    air = P(jaw=10, chest=(8, 0, 0),
            shoulder_L=(-100, -10, 0), elbow_L=(-20, 0, 0),
            shoulder_R=(-100, 10, 0), elbow_R=(-20, 0, 0),
            hip_L=(-50, 0, 0), knee_L=(70, 0, 0),
            hip_R=(-20, 0, 0), knee_R=(60, 0, 0))
    out.append(clip("leap", 12, 14, [
        (0.0, rest, at()), (0.2, crouch, at(0, 0, -0.12)),
        (0.45, air, at(0, -0.06, 0.32), (0, 0, 0), "out"),
        (0.7, crouch, at(0, -0.04, -0.12), (0, 0, 0), "in"),
        (1.0, rest, at())]))

    # Shift+F, Open the Veins: the hook from his left shoulder down across
    # his chest; he curls over it, then roars.
    raise_ = P(jaw=-38, chest=(-8, 0, 12), head=(-12, 0, 0),
               shoulder_R=(-105, -40, 0), elbow_R=(-120, 0, 0))
    gash = P(jaw=-20, abdomen=(12, 0, 0), chest=(20, 0, -10), head=(16, 0, 0),
             shoulder_R=(-20, 15, 0), elbow_R=(-40, 0, 0))
    out.append(clip("veins", 12, 14, [
        (0.0, rest, at()), (0.3, raise_, at(0, 0.01, 0.01)),
        (0.5, gash, at(0, 0, -0.04), (0, 0, 0), "out"),
        (0.75, roar, at(0, 0.01, 0.0)), (1.0, rest, at())]))
    return out


def legacy_clips():
    """Clips still authored as joint angles, until each is redone."""
    s = stand()
    run = h.run_pose(stand, lean=20, arm=40, leg=36, knee=66)

    wind = with_(s, hips=(-10, 0, 30), chest=(16, 0, 30),
                 shoulder_R=(-40, 70, 0), elbow_R=(-40, 0, 0))
    swing = with_(s, hips=(-14, 0, -20), abdomen=(20, 0, 0), chest=(26, 0, -30),
                  shoulder_R=(-50, -10, 0), elbow_R=(-10, 0, 0),
                  hip_L=(-40, -14, 0), knee_L=(56, 0, 0))

    reach = with_(s, chest=(24, 0, 0), head=(-20, 0, 0),
                  shoulder_L=(-90, -20, 0), elbow_L=(-6, 0, 0),
                  shoulder_R=(-90, 20, 0), elbow_R=(-6, 0, 0),
                  hip_L=(-40, -14, 0), knee_L=(44, 0, 0))
    haul = with_(s, chest=(-10, 0, 0), head=(-6, 0, 0),
                 shoulder_L=(10, -40, 0), elbow_L=(-120, 0, 0),
                 shoulder_R=(10, 40, 0), elbow_R=(-120, 0, 0),
                 hip_R=(10, 14, 0), knee_R=(30, 0, 0))

    bellow = with_(s, abdomen=(-10, 0, 0), chest=(-20, 0, 0), neck=(-10, 0, 0),
                   head=(-20, 0, 0),
                   shoulder_L=(30, -60, 0), elbow_L=(-30, 0, 0),
                   shoulder_R=(30, 60, 0), elbow_R=(-30, 0, 0),
                   hip_L=(-20, -18, 0), hip_R=(-20, 18, 0))

    beat_l = with_(s, chest=(-6, 0, 6), head=(-20, 0, 0),
                   shoulder_L=(-70, -10, 0), elbow_L=(-130, 0, 0),
                   shoulder_R=(-30, 40, 0), elbow_R=(-70, 0, 0))
    beat_r = with_(s, chest=(-6, 0, -6), head=(-20, 0, 0),
                   shoulder_R=(-70, 10, 0), elbow_R=(-130, 0, 0),
                   shoulder_L=(-30, -40, 0), elbow_L=(-70, 0, 0))

    return [
        idle(),
        h.stride(run, K, fps=11),
        h.shot("attack", 7, 16, [
            (0.0, s, o(0, 0, 0)),
            (0.4, wind, o(0, 0.03, -0.02)),
            (0.6, swing, o(0, -0.06, -0.08), "out"),
            (1.0, s, o(0, 0, 0))]),
        h.shot("secondary", 10, 12, [
            (0.0, s, o(0, 0, 0)),
            (0.45, reach, o(0, -0.10, -0.04)),
            (0.62, haul, o(0, 0.08, 0), "out"),
            (0.85, haul, o(0, 0.08, 0)),
            (1.0, s, o(0, 0, 0))]),
        h.shot("special", 9, 12, [
            (0.0, s, o(0, 0, 0)),
            (0.3, bellow, o(0, 0.02, 0.02), "out"),
            (0.8, bellow, o(0, 0.02, 0.02)),
            (1.0, s, o(0, 0, 0))]),
        h.shot("mobility", 8, 12, [
            (0.0, s, o(0, 0, 0)),
            (0.25, beat_l, o(0, 0, 0), "out"),
            (0.5, beat_r, o(0, 0, 0), "out"),
            (0.75, bellow, o(0, 0, 0.02), "out"),
            (1.0, s, o(0, 0, 0))]),
    ] + h.hit_and_death(stand, K)
