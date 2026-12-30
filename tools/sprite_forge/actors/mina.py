"""Mina, the Professional (Striker). Body from art/models/Mina.glb; her
bombs are art/models/MinaBomb.glb (the small ball she passes) and
art/models/MinaBigBomb.glb (the oversized one she carries on her back and
kicks with the Long Shot).

Shape brief: a street footballer in tactical kit. Bandaged and armoured
legs, shoulder-mounted grenade canisters, a high ponytail. The big bomb
on her back is the signature piece: it rounds off her outline from every
side and says "bombs" before she does anything. She stands like a player
waiting for the pass: weight on the left leg, right foot forward and
turned out, hands loose on the hips.

Kit (Character Concepts doc; src/ArenaData.cpp):
  attack     Pass the Ball: a quick side-foot pass along the ground.
  secondary  The Long Shot (hold): she swings the big bomb off her back,
             drops it, steps back and blasts it. The first 45% is the
             wind-up the client holds while charging.
  special    GOAL!!!!: the celebration, arms up, as the bombs rain.
  mobility   Handball!: the ball tucked under her arm, sprinting.
"""

import math
import os

from forge import Model
import _hero as h
from _hero import HIDE, SHOW, with_
import skin
import _mixamo_kit as mk

NAME = "Mina"
MODEL = "art/models/Mina.glb"
BALL = "art/models/MinaBomb.glb"
BIG = "art/models/MinaBigBomb.glb"
HEIGHT = 1.97                        # 5'8" plus the bun; forge units to the mesh top; Wade's 6'1" = 1.95 (height chart, 2026-12-28)
YAW = 0.0
STYLE = "ink"
RIM = (255, 150, 180)                # her pink
CELL = (192, 176, 136)
K = HEIGHT / 1.95
BALL_SIZE = 0.30
BIG_SIZE = 0.72

FIT = skin.load_fit(os.path.join(h.REPO, MODEL))
_TABLE = None


def joint_table():
    """The humanoid joints and their rest positions (mixamo.py retargets
    onto these): the same positions build() gives the model."""
    global _TABLE
    if _TABLE is None:
        import bpy
        data = skin.prepare(os.path.join(h.REPO, MODEL), HEIGHT, FIT, yaw=YAW,
                            log=lambda *a: None, mixamo=True)
        bpy.data.objects.remove(data["obj"], do_unlink=True)
        _TABLE = mk.table_of(data)
    return _TABLE


def build():
    m = Model(NAME)
    skin.attach(m, os.path.join(h.REPO, MODEL), HEIGHT, FIT, yaw=YAW, mixamo=True)
    h.prop(m, BIG, "big_back", "chest", h.back(m, 0.30, 0.12), BIG_SIZE)
    # On the ground in front of her right foot, ready for the Long Shot.
    h.prop(m, BIG, "big_ground", None, (-0.10, -0.55, BIG_SIZE / 2), BIG_SIZE,
           material="big_ground")
    # The pass: a ball at her right instep.
    h.prop(m, BALL, "ball", None, (-0.14, -0.30, BALL_SIZE / 2), BALL_SIZE)
    # Handball: tucked under the right arm.
    h.prop(m, BALL, "ball_hand", "wrist_R", h.palm(m, "R"), BALL_SIZE,
           material="ball_hand")
    return m, stand()


def props(big_back=SHOW, big_ground=HIDE, ball=HIDE, ball_hand=HIDE):
    return {"big_back": (0, 0, 0, big_back), "big_ground": (0, 0, 0, big_ground),
            "ball": (0, 0, 0, ball), "ball_hand": (0, 0, 0, ball_hand)}


def stand(breath=0.0):
    """Waiting for the pass: weight on the left leg, the right foot out
    front and turned out, hands on her hips."""
    return dict(props(), **{
        "hips": (0, 0, 6),
        "abdomen": (2 + 1 * breath, 0, -2),
        "chest": (2 + 2 * breath, 0, -4),
        "neck": (0, 0, 0),
        "head": (-4, 0, 4),
        "shoulder_L": (6, -26 - 2 * breath, 0), "elbow_L": (-86, 0, 0),
        "shoulder_R": (6, 26 + 2 * breath, 0), "elbow_R": (-86, 0, 0),
        "hip_L": (2, -4, -4), "knee_L": (6, 0, 0), "ankle_L": (-2, 2, 0),
        "hip_R": (-14, 10, 18), "knee_R": (8, 0, 0), "ankle_R": (-4, -4, 0),
    })


def loose(breath=0.0):
    """The run's base: arms free (the hands-on-hips idle would lock them)."""
    return with_(stand(breath), shoulder_L=(0, -10, 0), shoulder_R=(0, 10, 0),
                 hip_R=(-4, 4, 0))


def o(x, y, z):
    return (x * K, y * K, z * K)


def clips():
    s = stand()
    run = h.run_pose(loose, lean=10, arm=40, leg=38, knee=70)

    # Pass the Ball: plant the left foot, swing the right leg through and
    # strike with the inside of the foot.
    plant = with_(s, **props(ball=SHOW), hips=(0, 0, -16), chest=(6, 0, 14),
                  shoulder_L=(-30, -36, 0), elbow_L=(-30, 0, 0),
                  shoulder_R=(20, 40, 0), elbow_R=(-30, 0, 0),
                  hip_L=(-10, -6, 0), knee_L=(22, 0, 0),
                  hip_R=(36, 8, 20), knee_R=(70, 0, 0), ankle_R=(10, 0, 0))
    pas = with_(s, **props(ball=HIDE), hips=(0, 0, 14), chest=(4, 0, -12),
                shoulder_L=(10, -44, 0), elbow_L=(-30, 0, 0),
                shoulder_R=(-30, 30, 0), elbow_R=(-30, 0, 0),
                hip_L=(-10, -6, 0), knee_L=(24, 0, 0),
                hip_R=(-56, 2, 30), knee_R=(12, 0, 0), ankle_R=(-6, 0, 0))

    # The Long Shot: reach back for the bomb, set it down, step back, and
    # a full laces-through blast.
    reach = with_(s, chest=(-6, 0, 20), head=(-8, 0, 30),
                  shoulder_R=(-150, 40, 0), elbow_R=(-60, 0, 0),
                  shoulder_L=(-150, -40, 0), elbow_L=(-60, 0, 0))
    drop = with_(s, **props(big_back=HIDE, big_ground=SHOW),
                 hips=(-10, 0, 0), abdomen=(14, 0, 0), chest=(18, 0, 0),
                 shoulder_L=(-50, -16, 0), elbow_L=(-20, 0, 0),
                 shoulder_R=(-50, 16, 0), elbow_R=(-20, 0, 0),
                 hip_L=(-24, -6, 0), knee_L=(40, 0, 0),
                 hip_R=(-20, 6, 0), knee_R=(40, 0, 0))
    cock = with_(s, **props(big_back=HIDE, big_ground=SHOW),
                 hips=(4, 0, -10), abdomen=(-6, 0, 0), chest=(-12, 0, 10),
                 head=(10, 0, 0),
                 shoulder_L=(-70, -50, 0), elbow_L=(-20, 0, 0),
                 shoulder_R=(40, 50, 0), elbow_R=(-20, 0, 0),
                 hip_L=(-20, -6, 0), knee_L=(30, 0, 0),
                 hip_R=(50, 6, 0), knee_R=(100, 0, 0), ankle_R=(30, 0, 0))
    blast = with_(s, **props(big_back=HIDE, big_ground=HIDE),
                  hips=(-8, 0, 10), abdomen=(-10, 0, 0), chest=(-16, 0, -8),
                  head=(-6, 0, 0),
                  shoulder_L=(-40, -70, 0), elbow_L=(-10, 0, 0),
                  shoulder_R=(-10, 70, 0), elbow_R=(-10, 0, 0),
                  hip_L=(-10, -6, 0), knee_L=(24, 0, 0),
                  hip_R=(-100, 4, 0), knee_R=(6, 0, 0), ankle_R=(-20, 0, 0))

    # GOAL!!!!: knee slide energy without the slide: both fists up, head
    # back, a jump.
    cheer = with_(s, hips=(0, 0, 0), abdomen=(-8, 0, 0), chest=(-16, 0, 0),
                  head=(-24, 0, 0),
                  shoulder_L=(-170, -24, 0), elbow_L=(-30, 0, 0),
                  shoulder_R=(-170, 24, 0), elbow_R=(-30, 0, 0),
                  hip_L=(-4, -8, 0), knee_L=(10, 0, 0), ankle_L=(30, 0, 0),
                  hip_R=(-4, 8, 0), knee_R=(10, 0, 0), ankle_R=(30, 0, 0))
    crouch = with_(s, hips=(-20, 0, 0), abdomen=(20, 0, 0), chest=(20, 0, 0),
                   shoulder_L=(20, -20, 0), elbow_L=(-60, 0, 0),
                   shoulder_R=(20, 20, 0), elbow_R=(-60, 0, 0),
                   hip_L=(-60, -8, 0), knee_L=(90, 0, 0), ankle_L=(-20, 0, 0),
                   hip_R=(-60, 8, 0), knee_R=(90, 0, 0), ankle_R=(-20, 0, 0))

    # Handball!: the ball tucked under the right arm, sprinting low.
    def handball(phase):
        p = run(phase)
        return with_(p, **props(ball_hand=SHOW), chest=(18, 0, p["chest"][2]),
                     shoulder_R=(-20, 20, 0), elbow_R=(-100, 0, 0))

    out = [h.breathe(stand, K)]
    if _load_mocap("run") is None:
        out.append(h.stride(run, K))
    out.append(h.shot("special", 10, 12, [
        (0.0, s, o(0, 0, 0)),
        (0.25, crouch, o(0, 0, -0.22)),
        (0.5, cheer, o(0, 0, 0.30), "out"),
        (0.7, cheer, o(0, 0, 0.18)),
        (1.0, s, o(0, 0, 0), "in")]))
    # The way out of the Big One's blast (R from inside it): a backflip, the
    # spin on the hips joint so she turns about her middle. The game moves
    # her; her feet touch down at 0.4 s (MinaConfig.h, FLIP_CLIP_LAND_MS).
    arms_up = dict(shoulder_L=(-165, -14, 0), elbow_L=(-12, 0, 0),
                   shoulder_R=(-165, 14, 0), elbow_R=(-12, 0, 0))
    launch = with_(s, hips=(-35, 0, 0), abdomen=(-14, 0, 0),
                   chest=(-20, 0, 0), head=(-26, 0, 0), **arms_up,
                   hip_L=(12, -5, 0), knee_L=(6, 0, 0), ankle_L=(38, 0, 0),
                   hip_R=(12, 5, 0), knee_R=(6, 0, 0), ankle_R=(38, 0, 0))
    tucked = dict(abdomen=(24, 0, 0), chest=(20, 0, 0), head=(16, 0, 0),
                  shoulder_L=(-62, -14, 0), elbow_L=(-70, 0, 0),
                  shoulder_R=(-62, 14, 0), elbow_R=(-70, 0, 0),
                  hip_L=(-112, -8, 0), knee_L=(118, 0, 0), ankle_L=(24, 0, 0),
                  hip_R=(-112, 8, 0), knee_R=(118, 0, 0), ankle_R=(24, 0, 0))
    spot = with_(s, hips=(-315, 0, 0), abdomen=(4, 0, 0), chest=(4, 0, 0),
                 head=(-10, 0, 0),
                 shoulder_L=(-70, -50, 0), elbow_L=(-20, 0, 0),
                 shoulder_R=(-70, 50, 0), elbow_R=(-20, 0, 0),
                 hip_L=(-62, -10, 0), knee_L=(40, 0, 0), ankle_L=(10, 0, 0),
                 hip_R=(-62, 10, 0), knee_R=(40, 0, 0), ankle_R=(10, 0, 0))
    land = with_(s, hips=(-346, 0, 0), abdomen=(14, 0, 0), chest=(12, 0, 0),
                 head=(-14, 0, 0),
                 shoulder_L=(-40, -58, 0), elbow_L=(-24, 0, 0),
                 shoulder_R=(34, 52, 0), elbow_R=(-24, 0, 0),
                 hip_L=(-74, -12, 0), knee_L=(98, 0, 0), ankle_L=(-38, 0, 0),
                 hip_R=(-74, 12, 0), knee_R=(98, 0, 0), ankle_R=(-38, 0, 0))
    out.append(h.shot("backflip", 18, 24, [
        (0.0, crouch, o(0, 0, -0.22)),
        (0.12, launch, o(0, 0, 0.16), "out"),
        (0.26, with_(s, hips=(-150, 0, 0), **tucked), o(0, 0, 0.62), "linear"),
        (0.38, with_(s, hips=(-245, 0, 0), **tucked), o(0, 0, 0.60), "linear"),
        (0.48, spot, o(0, 0, 0.30), "linear"),
        (0.565, land, o(0, 0, -0.30), "linear"),
        (0.72, land, o(0, 0, -0.34)),
        (1.0, with_(s, hips=(-360, 0, 6)), o(0, 0, 0))], overlap=0.0))
    # Bicycle Kick: Mixamo's jump and overhead kick, but the take then falls
    # flat on its back; here she goes on round and lands on her feet, at
    # 0.451 s (MinaConfig.h, BICYCLE_CLIP_LAND_MS).
    take = _load_mocap("bicycle")
    if take is not None:
        def kick(u, frame, up):
            pose = dict(s)
            pose.update({j: tuple(v) for j, v in
                         take["frames"][frame]["pose"].items()})
            return (u, pose, o(0, 0, up), "linear")
        out.append(h.shot("bicycle", 20, 24, [
            kick(0.0, 10, -0.20), kick(0.07, 14, -0.06),
            kick(0.12, 16, 0.12), kick(0.16, 18, 0.30),
            kick(0.20, 20, 0.44), kick(0.24, 22, 0.54),
            kick(0.28, 24, 0.60), kick(0.32, 26, 0.62),
            (0.41, with_(s, hips=(-215, 0, 0), **tucked), o(0, 0, 0.60),
             "linear"),
            (0.50, spot, o(0, 0, 0.30), "linear"),
            (0.57, land, o(0, 0, -0.30), "linear"),
            (0.70, land, o(0, 0, -0.34)),
            (1.0, with_(s, hips=(-360, 0, 6)), o(0, 0, 0))], overlap=0.0))
    out += h.hit_and_death(stand, K)
    # Until a take is retargeted, its move falls back to the old keyed one.
    if _load_mocap("kick") is None:
        out += [h.shot("attack", 7, 16, [
                    (0.0, s, o(0, 0, 0)),
                    (0.45, plant, o(0, 0.04, -0.04)),
                    (0.65, pas, o(0, -0.06, -0.02), "out"),
                    (1.0, s, o(0, 0, 0))]),
                h.shot("secondary", 12, 14, [
                    (0.0, s, o(0, 0, 0)),
                    (0.2, reach, o(0, 0, 0)),
                    (0.32, drop, o(0, 0, -0.10)),
                    (0.45, cock, o(0, 0.18, -0.03)),
                    (0.6, blast, o(0, -0.10, 0.02), "out"),
                    (0.8, blast, o(0, -0.12, 0.0)),
                    (1.0, s, o(0, 0, 0))]),
                h.stride(handball, K, name="mobility", fps=14, bounce=0.05)]
    ready = stand()
    for name, (segments, frames, fps, loop) in MOCAP_KIT.items():
        c = mocap_clip(name, segments, frames, fps, loop, ready)
        if c is not None:
            out.append(c)
    return out


# Her football takes: Mixamo's Soccer Game Pack, retargeted onto her
# (tools/sprite_forge/mixamo.py, art/models/mocap/Mina_*.json). The ball is
# drawn by the game (the MinaBombs sheet), so the props she carries stay
# hidden except the Big One on her back.
# name: ([(take, window of the take (0..1)), ...], frames, fps, loop). A
# clip with several takes plays them in order, frames shared by length.
# Windows trim the still lead-in and follow-through so the contact lands
# early; Dive is 12 frames at 12 fps, the 1 s she cannot be hurt.
MOCAP_KIT = {
    "run": ([("run", (0.0, 1.0))], 8, 12, True),
    "pass": ([("kick", (0.2, 0.8))], 6, 16, False),            # auto
    "strike": ([("boot_shot", (0.15, 0.85))], 8, 14, False),     # Q, Shift+E
    "chip": ([("stick", (0.1, 0.65))], 7, 14, False),           # W
    # Penalty's right foot meets the ball at 0.784 s (MinaConfig.h,
    # PENALTY_CLIP_CONTACT_MS); the game fits that run-up to the cast.
    # Bicycle Kick (Shift+W) is keyed with the flips, above.
    "penalty": ([("penalty", (0.0, 1.0))], 24, 15, False),     # Shift+Q
    "throw_in": ([("big_one", (0.2, 0.8))], 8, 12, False),    # R
    "step_over": ([("step_over", (0.1, 0.9))], 7, 16, False),  # D
    "zone": ([("in_the_zone", (0.0, 1.0))], 8, 14, False),     # Shift+R
    "dive": ([("dive_trip", (0.0, 1.0)), ("dive_fallen", (0.0, 0.3)),
              ("dive_up", (0.0, 1.0))], 12, 12, False),        # Shift+D
    "call": ([("call_for_it", (0.0, 1.0))], 8, 14, False),     # Shift+F
}


def _load_mocap(src):
    import json
    full = os.path.join(h.REPO, f"art/models/mocap/Mina_{src}.json")
    if not os.path.exists(full):
        return None
    with open(full) as f:
        return json.load(f)


def mocap_clip(name, segments, frames, fps, loop, ready):
    """Sample `frames` poses evenly through the takes' windows, in order.
    In place: the game moves her; height is relative to each window's
    first frame."""
    from forge import Clip, Key
    spans = []
    for src, (w0, w1) in segments:
        data = _load_mocap(src)
        if data is None:
            return None
        fr = data["frames"]
        last = len(fr) - 1
        a, b = int(round(w0 * last)), int(round(w1 * last))
        spans.append((fr, a, b))
    total = sum(b - a for _, a, b in spans) or 1
    keys = []
    count = frames + (1 if loop else 0)
    for i in range(count):
        u = i / frames if loop else i / max(1, frames - 1)
        t = (u if u < 1 else (0 if loop else 1)) * total
        for fr, a, b in spans:
            if t <= (b - a) or (fr, a, b) == spans[-1]:
                pick = fr[min(len(fr) - 1, int(round(a + min(t, b - a))))]
                base = fr[a]["offset"]
                break
            t -= (b - a)
        pose = dict(ready)
        pose.update({j: tuple(v) for j, v in pick["pose"].items()})
        off = (0.0, 0.0, pick["offset"][2] - base[2])
        keys.append(Key(min(u, 1.0), pose, off, (0, 0, 0), "linear"))
    return Clip(name, frames, fps, loop, keys, overlap=0.0)
