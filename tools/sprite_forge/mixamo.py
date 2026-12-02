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


def bone(arm, short):
    for prefix in ("mixamorig:", "mixamorig1:", "mixamorig2:", ""):
        if prefix + short in arm.pose.bones:
            return prefix + short
    raise KeyError(f"no Mixamo bone {short} in {arm.name}")


def retarget(actor, fbx):
    mod = __import__(actor)
    table = mod.joint_table()                 # [(name, parent, rest pos)]
    rest = {n: Vector(p) for n, _, p in table}
    parent = {n: par for n, par, _ in table}

    bpy.ops.wm.read_factory_settings(use_empty=True)
    bpy.ops.import_scene.fbx(filepath=fbx)
    arm = next(o for o in bpy.context.scene.objects if o.type == "ARMATURE")
    names = {j: bone(arm, b) for j, b in BONES.items()}
    W = arm.matrix_world

    def rest_world(bn):
        return (W @ arm.data.bones[bn].matrix_local).to_3x3().normalized()

    def rest_dir(bn):
        b = arm.data.bones[bn]
        return ((W @ b.tail_local) - (W @ b.head_local)).normalized()

    # C: turns our rest bone onto Mixamo's rest bone (world).
    C = {}
    for j in BONES:
        src = SAME_AS.get(j, j)
        if src in CHILD:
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


def main():
    actor, fbx, out = sys.argv[1], sys.argv[2], sys.argv[3]
    data = retarget(actor, fbx)
    os.makedirs(os.path.dirname(os.path.abspath(out)), exist_ok=True)
    with open(out, "w") as f:
        json.dump(data, f, separators=(",", ":"))
    print(f"wrote {out}: {len(data['frames'])} frames at {data['fps']} fps")


if __name__ == "__main__":
    main()
