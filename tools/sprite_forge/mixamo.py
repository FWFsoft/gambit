#!/usr/bin/env python3
"""Retarget a Mixamo animation onto a forge actor's skeleton.

    <forge python> tools/sprite_forge/mixamo.py <actor> <clip.fbx> <out.json>

Mixamo hands out motion capture and keyed animations as FBX ("Without
Skin" is enough). Its skeleton is not ours: other bone names, a T-pose rest
with the arms out where ours hang down, its own bone axes, its own size.
This reads the FBX in Blender and, for every frame, takes how far each
bone has turned in the world from Mixamo's rest pose, corrects for the
different rest poses (an arm that rests straight out on Mixamo and straight
down on us), and turns that into our joints' angles in their parents'
frames, the forge's convention (XYZ Euler degrees). The hips' movement is
scaled to the actor's hip height.

The result is plain JSON next to the actor's model
(art/models/mocap/<Actor>_<name>.json), so baking does not need the FBX or
Blender's importer:

    {"source": "...fbx", "fps": 30, "frames": [{"pose": {joint: [x, y, z]},
     "offset": [x, y, z]}, ...]}

Both skeletons face -y with the character's left at +x and z up, as
Blender's FBX importer leaves a Mixamo file.
"""

import json
import math
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
sys.path.insert(0, os.path.join(HERE, "actors"))

import bpy  # noqa: E402
from mathutils import Matrix, Vector  # noqa: E402

# Our joint <- the Mixamo bone whose world turn drives it. The collarbones
# (LeftShoulder) and Spine1 are folded in: the arm and chest take their
# world turn, which already includes them.
BONES = {
    "hips": "Hips", "abdomen": "Spine", "chest": "Spine2",
    "neck": "Neck", "head": "Head",
    "shoulder_L": "LeftArm", "elbow_L": "LeftForeArm", "wrist_L": "LeftHand",
    "shoulder_R": "RightArm", "elbow_R": "RightForeArm", "wrist_R": "RightHand",
    "hip_L": "LeftUpLeg", "knee_L": "LeftLeg", "ankle_L": "LeftFoot",
    "hip_R": "RightUpLeg", "knee_R": "RightLeg", "ankle_R": "RightFoot",
}
# Which joint each of ours points at in our rest pose (to line its rest
# direction up with Mixamo's). Joints not here keep Mixamo's rest as ours.
CHILD = {
    "shoulder_L": "elbow_L", "elbow_L": "wrist_L",
    "shoulder_R": "elbow_R", "elbow_R": "wrist_R",
    "hip_L": "knee_L", "knee_L": "ankle_L",
    "hip_R": "knee_R", "knee_R": "ankle_R",
}
# A hand rests like its forearm.
SAME_AS = {"wrist_L": "elbow_L", "wrist_R": "elbow_R"}
# Fingers (bodies built with hands=True): our fingers and tips joints follow
# Mixamo's middle finger, so fists close and casting hands open with the
# take. Used only when the actor's joint table has them.
FINGERS = {
    "fingers_L": "LeftHandMiddle1", "tips_L": "LeftHandMiddle2",
    "fingers_R": "RightHandMiddle1", "tips_R": "RightHandMiddle2",
    "thumb_L": "LeftHandThumb1", "thumb_R": "RightHandThumb1",
}
CHILD.update({"fingers_L": "tips_L", "fingers_R": "tips_R",
              "thumb_L": "thumb_end_L", "thumb_R": "thumb_end_R"})
SAME_AS.update({"tips_L": "fingers_L", "tips_R": "fingers_R"})


def bone(arm, short):
    for prefix in ("mixamorig:", "mixamorig1:", "mixamorig2:", ""):
        if prefix + short in arm.pose.bones:
            return prefix + short
    raise KeyError(f"no Mixamo bone {short} in {arm.name}")


def _frame(d, n):
    """3x3 with columns d, n, d x n (orthonormalised)."""
    d = d.normalized()
    n = (n - d * n.dot(d)).normalized()
    return Matrix((d, n, d.cross(n))).transposed()


def _palm(p, side):
    """(d, n) of a hand from points p: along the hand, out of the palm (the
    same rule as skin.palm_frame)."""
    d = (p[f"middle1_{side}"] - p[f"wrist_{side}"]).normalized()
    w = p[f"index1_{side}"] - p[f"pinky1_{side}"]
    w = (w - d * w.dot(d)).normalized()
    return d, (d.cross(w) if side == "L" else w.cross(d))


def retarget(actor, fbx):
    mod = __import__(actor)
    table = mod.joint_table()                 # [(name, parent, rest pos)]
    rest = {n: Vector(p) for n, _, p in table}
    parent = {n: par for n, par, _ in table}

    bpy.ops.wm.read_factory_settings(use_empty=True)
    bpy.ops.import_scene.fbx(filepath=fbx)
    arm = next(o for o in bpy.context.scene.objects if o.type == "ARMATURE")
    import skin
    full_rig = "spine1" in rest
    if full_rig:
        # Our skeleton is Mixamo's, bone for bone (skin.MIXAMO_SKELETON).
        wanted = {j: skin.MIXAMO_BONES[j] for j, _, _ in table if j in dict(skin.MIXAMO_SKELETON)}
        out = _retarget_full(table, rest, parent, wanted, skin)
        out["source"] = os.path.basename(fbx)
        return out
    wanted = dict(BONES)
    wanted.update({j: b for j, b in FINGERS.items() if j in rest})
    names = {}
    for j, b in wanted.items():
        try:
            names[j] = bone(arm, b)
        except KeyError:
            assert j in FINGERS, f"no Mixamo bone for {j}"
    W = arm.matrix_world

    def rest_world(bn):
        return (W @ arm.data.bones[bn].matrix_local).to_3x3().normalized()

    def rest_dir(bn):
        b = arm.data.bones[bn]
        return ((W @ b.tail_local) - (W @ b.head_local)).normalized()

    # C: turns our rest bone onto Mixamo's rest bone (world).
    C = {}
    for j in names:
        src = SAME_AS.get(j, j)
        if src in CHILD and CHILD[src] in rest:
            ours = (rest[CHILD[src]] - rest[src]).normalized()
            C[j] = ours.rotation_difference(rest_dir(names[src])).to_matrix()
        else:
            C[j] = Matrix.Identity(3)

    hips = names["hips"]
    hip_rest = W @ arm.data.bones[hips].head_local
    scale = rest["hips"].z / hip_rest.z

    scene = bpy.context.scene
    action = arm.animation_data.action
    first, last = (int(round(x)) for x in action.frame_range)
    frames, prev = [], {}
    for f in range(first, last + 1):
        scene.frame_set(f)
        world = {}
        for j, bn in names.items():
            pb = arm.pose.bones[bn]
            posed = (W @ pb.matrix).to_3x3().normalized()
            world[j] = posed @ rest_world(bn).inverted() @ C[j]
        pose = {}
        for j, _, _ in table:
            if j not in world:
                continue
            p = parent[j]
            local = world[j] if p is None else world[p].inverted() @ world[j]
            near = prev.get(j)
            e = local.to_euler("XYZ", near) if near else local.to_euler("XYZ")
            prev[j] = e
            pose[j] = [round(math.degrees(a), 3) for a in e]
        at = W @ arm.pose.bones[hips].head
        off = (at - hip_rest) * scale
        frames.append({"pose": pose, "offset": [round(c, 4) for c in off]})
    return {"source": os.path.basename(fbx), "fps": scene.render.fps,
            "frames": frames}


def _retarget_full(table, rest, parent, wanted, skin):
    """retarget() for a body on the Mixamo skeleton. Every joint is lined up
    with its Mixamo bone in the rest poses: along the bone (our joint to its
    tail point, Mixamo's head to the next bone's head), and for the hands
    also round it, by the palm (wrist and fingers keep the palm's frame),
    so a finger curls about its own hinge."""
    arm = next(o for o in bpy.context.scene.objects if o.type == "ARMATURE")
    names, have_mix = {}, {}
    for j, b in skin.MIXAMO_BONES.items():
        try:
            have_mix[j] = bone(arm, b)
        except KeyError:
            pass
    for j in wanted:
        if j in have_mix:
            names[j] = have_mix[j]
        else:
            assert skin.is_hand_point(j), f"no Mixamo bone for {j}"
    W = arm.matrix_world
    head = {j: W @ arm.data.bones[b].head_local for j, b in have_mix.items()}

    def rest_world(bn):
        return (W @ arm.data.bones[bn].matrix_local).to_3x3().normalized()

    tails = skin.MIXAMO_TAILS
    palms = {}
    for s in "LR":
        if all(k in rest for k in (f"wrist_{s}", f"middle1_{s}", f"index1_{s}", f"pinky1_{s}")) \
                and all(k in head for k in (f"wrist_{s}", f"middle1_{s}", f"index1_{s}", f"pinky1_{s}")):
            palms[s] = (_palm(rest, s), _palm(head, s))
    C = {}
    for j in names:
        t = tails.get(j)
        if t not in rest or t not in head:
            C[j] = Matrix.Identity(3)
            continue
        ours, theirs = rest[t] - rest[j], head[t] - head[j]
        s = j[-1]
        if (j.startswith("wrist_") or skin.is_hand_point(j)) and s in palms:
            (_, n_o), (_, n_m) = palms[s]
            C[j] = _frame(theirs, n_m) @ _frame(ours, n_o).transposed()
        else:
            C[j] = ours.normalized().rotation_difference(theirs.normalized()).to_matrix()

    hips = names["hips"]
    hip_rest = W @ arm.data.bones[hips].head_local
    scale = rest["hips"].z / hip_rest.z
    scene = bpy.context.scene
    action = arm.animation_data.action
    first, last = (int(round(x)) for x in action.frame_range)
    frames, prev = [], {}
    for f in range(first, last + 1):
        scene.frame_set(f)
        world = {}
        for j, bn in names.items():
            posed = (W @ arm.pose.bones[bn].matrix).to_3x3().normalized()
            world[j] = posed @ rest_world(bn).inverted() @ C[j]
        pose = {}
        for j, _, _ in table:
            if j not in world:
                continue
            p = parent[j]
            local = world[j] if p is None else world[p].inverted() @ world[j]
            near = prev.get(j)
            e = local.to_euler("XYZ", near) if near else local.to_euler("XYZ")
            prev[j] = e
            pose[j] = [round(math.degrees(a), 3) for a in e]
        at = W @ arm.pose.bones[hips].head
        frames.append({"pose": pose, "offset": [round(c, 4) for c in (at - hip_rest) * scale]})
    return {"source": "", "fps": scene.render.fps, "frames": frames}


def main():
    actor, fbx, out = sys.argv[1], sys.argv[2], sys.argv[3]
    data = retarget(actor, fbx)
    os.makedirs(os.path.dirname(os.path.abspath(out)), exist_ok=True)
    with open(out, "w") as f:
        json.dump(data, f, separators=(",", ":"))
    print(f"wrote {out}: {len(data['frames'])} frames at {data['fps']} fps")


if __name__ == "__main__":
    main()
