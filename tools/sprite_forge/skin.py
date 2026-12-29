"""Skinned, textured meshes for the forge.

Code-built blobs cannot carry a character design: nobody sculpts a face or
cloth folds by typing coordinates. The drawing has to come from the concept
art. An image-to-3D tool (Meshy, Tripo, Hunyuan3D, ...) turns a splash or a
turnaround into a textured mesh; this module puts that mesh on the forge's
joints so every existing clip, direction, socket and shading rule applies
to it.

    body = skin.attach(m, "art/models/Wade.glb", height=1.95, fit=FIT)

What attach() does:

  1. imports the file, merges it into one mesh, stands it on the ground,
     scales it to `height` and centres it (model faces -Y, its left is +X);
  2. places the joints from `fit` (positions in that normalised space, in
     the pose the mesh was generated in, usually an A-pose). Missing joints
     are estimated; see auto_fit() and tools/sprite_forge/fit.py;
  3. computes skin weights (Blender's bone-heat on a voxel proxy, so
     non-manifold AI meshes work), cached next to the model file;
  4. re-poses the mesh into the forge rest pose (arms and legs straight
     down), so poses written for the body kit mean the same thing here;
  5. creates the forge joints and registers the mesh on the Model. From
     then on Model.pose() deforms it.

The mesh keeps its own texture. The renderer adds an albedo pass for it
and the "ink" style shades it (see forge.shade_ink).
"""

import hashlib
import math
import os

import bpy
import numpy as np
from mathutils import Vector
from mathutils.kdtree import KDTree

# The body kit's skeleton (actors/_body.py): (joint, parent).
HUMANOID = [
    ("hips", None), ("abdomen", "hips"), ("chest", "abdomen"),
    ("neck", "chest"), ("head", "neck"),
    ("shoulder_L", "chest"), ("elbow_L", "shoulder_L"), ("wrist_L", "elbow_L"),
    ("shoulder_R", "chest"), ("elbow_R", "shoulder_R"), ("wrist_R", "elbow_R"),
    ("hip_L", "hips"), ("knee_L", "hip_L"), ("ankle_L", "knee_L"),
    ("hip_R", "hips"), ("knee_R", "hip_R"), ("ankle_R", "knee_R"),
]
# Where each joint's bone ends, for weighting: another joint or a tip point.
HUMANOID_TAILS = {
    "hips": "abdomen", "abdomen": "chest", "chest": "neck", "neck": "head",
    "head": "head_top",
    "shoulder_L": "elbow_L", "elbow_L": "wrist_L", "wrist_L": "hand_L",
    "shoulder_R": "elbow_R", "elbow_R": "wrist_R", "wrist_R": "hand_R",
    "hip_L": "knee_L", "knee_L": "ankle_L", "ankle_L": "toe_L",
    "hip_R": "knee_R", "knee_R": "ankle_R", "ankle_R": "toe_R",
}
# Bones that point straight down in the forge rest pose.
HUMANOID_DOWN = {
    "shoulder_L": "elbow_L", "elbow_L": "wrist_L",
    "shoulder_R": "elbow_R", "elbow_R": "wrist_R",
    "hip_L": "knee_L", "knee_L": "ankle_L",
    "hip_R": "knee_R", "knee_R": "ankle_R",
}
# Joints that keep their orientation while their parents straighten (feet
# stay flat on the floor).
HUMANOID_LEVEL = ("ankle_L", "ankle_R")

# Opt-in hands that close (prepare/attach with hands=True): each hand splits
# into a palm (the wrist joint), the fingers from the knuckles (fingers_L)
# and their ends from the middle joints (tips_L). Folding both into the
# palm makes a fist; one bend alone sticks the fingers straight out of the
# palm like a bill. In a control the angles are "j:fingers_L", "j:tips_L".
# The joints sit KNUCKLE and MID_FINGER of the way from the wrist to the
# fingertips unless the fit places them.
# The thumb (thumb_L, from the wrist to thumb_end_L) closes over the curled
# fingers; without it a fist reads as a mitten. Its base and end are guessed
# from the mesh (the hand's point furthest from the hand's axis, forward of
# the palm) unless the fit places them.
HUMANOID_HANDS = HUMANOID + [("fingers_L", "wrist_L"), ("tips_L", "fingers_L"),
                             ("fingers_R", "wrist_R"), ("tips_R", "fingers_R"),
                             ("thumb_L", "wrist_L"), ("thumb_R", "wrist_R")]
HUMANOID_HANDS_TAILS = dict(HUMANOID_TAILS, wrist_L="fingers_L", wrist_R="fingers_R",
                            fingers_L="tips_L", fingers_R="tips_R",
                            tips_L="hand_L", tips_R="hand_R",
                            thumb_L="thumb_end_L", thumb_R="thumb_end_R")
KNUCKLE = 0.5
MID_FINGER = 0.75
# A hand at ease (what a pose that leaves the hand out gets, forge.Model
# .at_rest): fingers a little curled. A Meshy hand is sculpted flat and open.
RELAXED_HAND = {"fingers": (-30.0, 0.0, 0.0), "tips": (-40.0, 0.0, 0.0)}
THUMB_BASE = 0.2          # of the way from the wrist to the thumb's end


def guess_thumb(v, wrist, tip):
    """(base, end) of a thumb: the end is the hand's vertex furthest from the
    wrist-to-fingertip axis on the forward (-y) side, in the hand's first
    80%; the base sits THUMB_BASE of the way to it from the wrist."""
    wr, tp = np.asarray(wrist, float), np.asarray(tip, float)
    ax = tp - wr
    L = float(np.linalg.norm(ax))
    ax /= max(L, 1e-9)
    d = v - wr
    t = d @ ax
    r = d - t[:, None] * ax
    rn = np.linalg.norm(r, axis=1)
    near = (t > 0.1 * L) & (t < 0.8 * L) & (rn < 0.6 * L)
    fwd = near & (r[:, 1] < 0)
    pick = fwd if fwd.sum() >= 3 else near
    if pick.sum() == 0:
        end = wr + 0.5 * L * ax + np.array([0.0, -0.3 * L, 0.0])
    else:
        i = np.flatnonzero(pick)[np.argmax(rn[pick] - 0.2 * r[pick, 1] / max(L, 1e-9))]
        end = v[i]
    base = wr + THUMB_BASE * (end - wr) + 0.15 * L * ax
    return tuple(base), tuple(end)

# The Mixamo skeleton (prepare/attach with mixamo=True; the heroes,
# 2026-12-29): our joints bone for bone with Mixamo's, so every Mixamo take
# drives every bone and nothing is folded or guessed in retargeting (the
# human: "make our rig match whatever Mixamo is expecting ... I'll lay the
# bones out properly"). Ours -> Mixamo's:
#   hips Hips, abdomen Spine, spine1 Spine1, chest Spine2, neck Neck,
#   head Head (tip head_top = HeadTop_End),
#   collar_L LeftShoulder, shoulder_L LeftArm, elbow_L LeftForeArm,
#   wrist_L LeftHand, <finger><1-3>_L LeftHand<Finger><1-3> (tips
#   <finger>4_L = LeftHand<Finger>4) for thumb, index, middle, ring, pinky,
#   hip_L LeftUpLeg, knee_L LeftLeg, ankle_L LeftFoot, ball_L LeftToeBase
#   (tip toe_L = LeftToe_End).
# The hands are placed per side (the human: hands are neither square to the
# arm nor symmetrical), so complete_fit never mirrors a finger joint that
# the fit gives on both sides.
FINGERS = ("thumb", "index", "middle", "ring", "pinky")
HAND_JOINTS = tuple(f"{f}{i}" for f in FINGERS for i in (1, 2, 3))
HAND_TIPS = tuple(f"{f}4" for f in FINGERS)


def is_hand_point(name):
    """A finger joint or fingertip of the Mixamo skeleton (any side)."""
    return name[:-2] in HAND_JOINTS + HAND_TIPS and name[-2:] in ("_L", "_R")


def _mixamo_skeleton():
    out = [("hips", None), ("abdomen", "hips"), ("spine1", "abdomen"),
           ("chest", "spine1"), ("neck", "chest"), ("head", "neck")]
    tails = {"hips": "abdomen", "abdomen": "spine1", "spine1": "chest",
             "chest": "neck", "neck": "head", "head": "head_top"}
    for s in "LR":
        out += [(f"collar_{s}", "chest"), (f"shoulder_{s}", f"collar_{s}"),
                (f"elbow_{s}", f"shoulder_{s}"), (f"wrist_{s}", f"elbow_{s}")]
        tails.update({f"collar_{s}": f"shoulder_{s}", f"shoulder_{s}": f"elbow_{s}",
                      f"elbow_{s}": f"wrist_{s}", f"wrist_{s}": f"middle1_{s}"})
        for f in FINGERS:
            for i in (1, 2, 3):
                out.append((f"{f}{i}_{s}", f"wrist_{s}" if i == 1 else f"{f}{i - 1}_{s}"))
                tails[f"{f}{i}_{s}"] = f"{f}{i + 1}_{s}"
    for s in "LR":
        out += [(f"hip_{s}", "hips"), (f"knee_{s}", f"hip_{s}"),
                (f"ankle_{s}", f"knee_{s}"), (f"ball_{s}", f"ankle_{s}")]
        tails.update({f"hip_{s}": f"knee_{s}", f"knee_{s}": f"ankle_{s}",
                      f"ankle_{s}": f"ball_{s}", f"ball_{s}": f"toe_{s}"})
    return out, tails


MIXAMO_SKELETON, MIXAMO_TAILS = _mixamo_skeleton()
# Mixamo's bone for each of our joints (mixamo.py), and for the tip points.
MIXAMO_BONES = {"hips": "Hips", "abdomen": "Spine", "spine1": "Spine1",
                "chest": "Spine2", "neck": "Neck", "head": "Head",
                "head_top": "HeadTop_End"}
for _s, _side in (("L", "Left"), ("R", "Right")):
    MIXAMO_BONES.update({
        f"collar_{_s}": f"{_side}Shoulder", f"shoulder_{_s}": f"{_side}Arm",
        f"elbow_{_s}": f"{_side}ForeArm", f"wrist_{_s}": f"{_side}Hand",
        f"hip_{_s}": f"{_side}UpLeg", f"knee_{_s}": f"{_side}Leg",
        f"ankle_{_s}": f"{_side}Foot", f"ball_{_s}": f"{_side}ToeBase",
        f"toe_{_s}": f"{_side}Toe_End"})
    for _f in FINGERS:
        for _i in (1, 2, 3, 4):
            MIXAMO_BONES[f"{_f}{_i}_{_s}"] = f"{_side}Hand{_f.capitalize()}{_i}"


def palm_frame(p, side):
    """(d, w, n) of a hand from points p (joint name -> xyz): d along the
    hand (wrist to middle knuckle), w across it toward the index finger,
    n out of the palm. Orthonormal."""
    wr, mid = np.array(p[f"wrist_{side}"]), np.array(p[f"middle1_{side}"])
    d = mid - wr
    d /= max(np.linalg.norm(d), 1e-9)
    w = np.array(p[f"index1_{side}"]) - np.array(p[f"pinky1_{side}"])
    w -= (w @ d) * d
    w /= max(np.linalg.norm(w), 1e-9)
    n = np.cross(d, w) if side == "L" else np.cross(w, d)
    return d, w, n


def guess_hand(v, wrist, tip, side):
    """First guesses for one hand's finger joints and tips (a seed for the
    human to place on the rig bench): knuckles half way down the hand,
    spread across its width with the index forward (the thumb side), each
    finger in three bones to its tip, the thumb from beside the wrist to
    the point guess_thumb() finds."""
    wr, tp = np.asarray(wrist, float), np.asarray(tip, float)
    ax = tp - wr
    L = float(np.linalg.norm(ax))
    ax /= max(L, 1e-9)
    fwd = np.array((0.0, -1.0, 0.0))
    w = fwd - (fwd @ ax) * ax
    w /= max(np.linalg.norm(w), 1e-9)
    n = np.cross(ax, w) if side == "L" else np.cross(w, ax)
    d = v - wr
    t = d @ ax
    r = d - t[:, None] * ax
    band = (t > 0.35 * L) & (t < 0.65 * L) & (np.linalg.norm(r, axis=1) < 0.6 * L)
    if band.sum() >= 8:
        across = r[band] @ w
        deep = r[band] @ n
        lo, hi = np.percentile(across, (8, 92))
        mid_w, mid_n = 0.5 * (lo + hi), float(np.median(deep))
        span = 0.85 * (hi - lo)
    else:
        mid_w, mid_n, span = 0.0, 0.0, 0.35 * L
    out = {}
    lengths = {"index": 0.95, "middle": 1.0, "ring": 0.96, "pinky": 0.8}
    for k, f in enumerate(("index", "middle", "ring", "pinky")):
        at = 0.5 * L - (0.03 * L if f == "pinky" else 0.0)
        base = wr + at * ax + (mid_w + span * (0.375 - 0.25 * k)) * w + mid_n * n
        reach = (L - at) * lengths[f]
        for i, frac in ((1, 0.0), (2, 0.45), (3, 0.75), (4, 1.0)):
            out[f"{f}{i}_{side}"] = tuple(base + frac * reach * ax)
    _, end = guess_thumb(v, wr, tp)
    end = np.asarray(end)
    t1 = wr + 0.12 * L * ax + (mid_w + 0.3 * span) * w + mid_n * n
    for i, frac in ((1, 0.0), (2, 0.4), (3, 0.72), (4, 1.0)):
        out[f"thumb{i}_{side}"] = tuple(t1 + frac * (end - t1))
    return out


def guess_mixamo(v, full, height):
    """Fill in the Mixamo skeleton's joints that the fit (or auto_fit) has
    not placed: spine1, collars, the fingers and the ball of each foot."""
    out = dict(full)
    ab, ch = np.array(out["abdomen"]), np.array(out["chest"])
    out.setdefault("spine1", tuple(0.5 * (ab + ch)))
    for s in "LR":
        sh = out[f"shoulder_{s}"]
        out.setdefault(f"collar_{s}", (COLLAR_IN * sh[0], sh[1], sh[2]))
        an, toe = np.array(out[f"ankle_{s}"]), np.array(out[f"toe_{s}"])
        ball = an + 0.68 * (toe - an)
        ball[2] = max(toe[2], 0.3 * an[2])
        out.setdefault(f"ball_{s}", tuple(ball))
    for s in "LR":
        if all(f"{j}_{s}" in out for j in HAND_JOINTS + HAND_TIPS):
            continue
        for k, p in guess_hand(v, out[f"wrist_{s}"], out[f"hand_{s}"], s).items():
            out.setdefault(k, p)
    return out


# How the forge's older hand keys (fingers_L, tips_L, thumb_L, written for
# the three-joint hand) drive a Mixamo hand: "fingers" bends every knuckle,
# "tips" the two joints past it, "thumb" curls the thumb, all toward the
# palm about each finger's own hinge. The pinky side closes a little more,
# as a hand at rest does.
_CASCADE = {"index": 0.85, "middle": 1.0, "ring": 1.06, "pinky": 1.12}


def hand_axes(rest, side):
    """Per finger joint, its hinge (unit axis, rest frame) such that a
    positive turn curls the finger into the palm."""
    d, w, n = palm_frame(rest, side)
    out = {}
    # The thumb folds across the palm, about an axis along the hand (tilted
    # a little toward the palm), not toward the palm like a finger: fitted to
    # land a fist's thumb tip over the curled index and middle fingers.
    k = 0.95 * d + 0.3 * n
    k /= np.linalg.norm(k)
    for i in (1, 2, 3):
        out[f"thumb{i}_{side}"] = -k if side == "L" else k
    for f in FINGERS:
        if f == "thumb":
            continue
        for i in (1, 2, 3):
            a = np.array(rest[f"{f}{i}_{side}"])
            b = np.array(rest.get(f"{f}{i + 1}_{side}", a + 0.02 * d))
            fd = b - a
            fd /= max(np.linalg.norm(fd), 1e-9)
            k = np.cross(fd, n)
            k /= max(np.linalg.norm(k), 1e-9)
            out[f"{f}{i}_{side}"] = k
    return out


def _euler_about(axis, deg):
    from mathutils import Matrix
    e = Matrix.Rotation(math.radians(deg), 3, Vector(axis)).to_euler("XYZ")
    return tuple(math.degrees(a) for a in e)


def _curl(v):
    return max(abs(float(a)) for a in v[:3])


def expand_hand_keys(pose, axes):
    """pose with the older hand keys (fingers_/tips_/thumb_<side>) turned
    into Mixamo finger joints. The older keys win over finger joints in the
    same pose: they are only ever set on purpose (a fist, a typing hand)."""
    if not any(k[:-2] in ("fingers", "tips", "thumb") for k in pose):
        return pose
    out = dict(pose)
    for s in "LR":
        f_ = out.pop(f"fingers_{s}", None)
        t_ = out.pop(f"tips_{s}", None)
        th = out.pop(f"thumb_{s}", None)
        if f"index1_{s}" not in axes:
            continue
        for f in ("index", "middle", "ring", "pinky"):
            c = _CASCADE[f]
            # The older keys bent about whichever axis suited that body
            # (x on most, y on Judas): only how far counts here, and
            # fingers only ever curl into the palm.
            if f_ is not None:
                out[f"{f}1_{s}"] = _euler_about(axes[f"{f}1_{s}"], _curl(f_) * c)
            if t_ is not None:
                out[f"{f}2_{s}"] = _euler_about(axes[f"{f}2_{s}"], _curl(t_) * c)
                out[f"{f}3_{s}"] = _euler_about(axes[f"{f}3_{s}"], 0.75 * _curl(t_) * c)
        if th is not None:
            amount = _curl(th)
            for i, k in ((1, 0.4), (2, 0.6), (3, 0.6)):
                out[f"thumb{i}_{s}"] = _euler_about(axes[f"thumb{i}_{s}"], amount * k)
    return out


# Opt-in collarbones (prepare/attach with collars=True): a joint on each side
# between the chest and the shoulder, so a shoulder can shrug, roll forward
# or pull back without bending the spine. In a control: "j:collar_L". The
# joint sits on the chest, COLLAR_IN of the way from the centre line to the
# shoulder, at the shoulder's height and depth, unless the fit places it.
COLLAR_IN = 0.3

# Opt-in jaw (prepare/attach with jaw={...}): a joint under the head, hinged
# below the ears, that carries the lower face, so a model sculpted with its
# mouth open can close it (Volgore). In a control: "j:jaw" (pitch). The jaw
# is painted over the automatic weights, with soft edges so the cheeks
# stretch rather than tear. Keys, all in the imported model's units:
#   hinge   (y, z) of the pivot on the centre line, below the ears
#   throat  z below which the neck keeps everything; full jaw FADE above it
#   mouth   z of the mouth's opening: full jaw below it, none FADE above
#   width   half-width of the jaw; it fades out over FADE beyond it
#   back    y behind which nothing is jaw (the face points to -y)
JAW_FADE = 0.025


def jaw_weights(v, spec):
    """0..1 per vertex: how much of it the jaw carries."""
    def ramp(x, lo, hi):
        return np.clip((x - lo) / (hi - lo), 0.0, 1.0)
    f = JAW_FADE
    up = ramp(v[:, 2], spec["throat"], spec["throat"] + f)
    down = 1.0 - ramp(v[:, 2], spec["mouth"], spec["mouth"] + f)
    side = 1.0 - ramp(np.abs(v[:, 0]), spec["width"], spec["width"] + f)
    front = 1.0 - ramp(v[:, 1], spec["back"] - f, spec["back"])
    return up * down * side * front


def with_collars(skeleton, tails):
    """The skeleton and tails with collar_L/R between chest and shoulders."""
    out = []
    for name, parent in skeleton:
        if name in ("shoulder_L", "shoulder_R"):
            out.append(("collar_" + name[-1], parent))
            out.append((name, "collar_" + name[-1]))
        else:
            out.append((name, parent))
    return out, dict(tails, collar_L="shoulder_L", collar_R="shoulder_R")

MAX_TEXTURE = 1024      # px; sprites are ~100 px tall, more only aliases
VOXEL_DIVISIONS = 110   # proxy voxels per model height
WEIGHTS_PER_VERTEX = 4


# --------------------------------------------------------------------------
# Loading
# --------------------------------------------------------------------------

def _activate(obj):
    for o in bpy.context.view_layer.objects:
        o.select_set(False)
    obj.select_set(True)
    bpy.context.view_layer.objects.active = obj


def _coords(mesh):
    co = np.empty(len(mesh.vertices) * 3, dtype=np.float32)
    mesh.vertices.foreach_get("co", co)
    return co.reshape(-1, 3).astype(np.float64)


def _set_coords(mesh, co):
    mesh.vertices.foreach_set("co", np.ascontiguousarray(co, dtype=np.float32).ravel())
    mesh.update()


def load_mesh(path, height, yaw_deg=0.0, centre_x=0.0):
    """Import a model file as one mesh object, normalised: feet on z = 0,
    `height` tall, centred, facing -Y. Returns (object, vertices Nx3).

    Centring uses the torso's width, which a lopsided costume (a backpack
    on one shoulder, a cape on one side) pulls off the body's real centre
    line. `centre_x` is where that line sits after the automatic centring
    (measure it from the head and feet); it is moved to x = 0, so the
    mirrored right-hand joints land on the body."""
    assert os.path.exists(path), f"model file not found: {path}"
    before = set(bpy.data.objects)
    ext = os.path.splitext(path)[1].lower()
    if ext in (".glb", ".gltf"):
        bpy.ops.import_scene.gltf(filepath=path)
    elif ext == ".fbx":
        bpy.ops.import_scene.fbx(filepath=path)
    elif ext == ".obj":
        bpy.ops.wm.obj_import(filepath=path)
    else:
        raise AssertionError(f"unsupported model format: {ext}")
    new = [o for o in bpy.data.objects if o not in before]
    meshes = [o for o in new if o.type == "MESH" and len(o.data.vertices) > 0]
    assert meshes, f"{path}: no mesh in the file"
    bpy.context.view_layer.update()

    for o in meshes:                       # bake transforms, drop any rig
        world = o.matrix_world.copy()
        o.parent = None
        for mod in list(o.modifiers):
            o.modifiers.remove(mod)
        o.matrix_world = world
    bpy.context.view_layer.update()
    obj = meshes[0]
    if len(meshes) > 1:
        for o in bpy.context.view_layer.objects:
            o.select_set(False)
        for o in meshes:
            o.select_set(True)
        bpy.context.view_layer.objects.active = obj
        bpy.ops.object.join()
    obj.data.transform(obj.matrix_world)
    obj.matrix_world.identity()
    obj.vertex_groups.clear()
    for o in new:                          # armatures, empties, cameras
        if o is not obj and o.name in bpy.data.objects and o.type != "MESH":
            bpy.data.objects.remove(o, do_unlink=True)

    mesh = obj.data
    # Imported custom normals would go stale as the mesh deforms.
    attr = mesh.attributes.get("custom_normal")
    if attr is not None:
        mesh.attributes.remove(attr)
    for poly in mesh.polygons:
        poly.use_smooth = True

    v = _coords(mesh)
    if yaw_deg:
        a = math.radians(yaw_deg)
        c, s = math.cos(a), math.sin(a)
        v = np.stack([v[:, 0] * c - v[:, 1] * s, v[:, 0] * s + v[:, 1] * c, v[:, 2]], 1)
    v[:, 2] -= v[:, 2].min()
    tall = v[:, 2].max()
    assert tall > 1e-6, f"{path}: the mesh is flat"
    v *= height / tall
    torso = (v[:, 2] > 0.45 * height) & (v[:, 2] < 0.75 * height)
    core = v[torso] if torso.sum() > 10 else v
    v[:, 0] -= (core[:, 0].min() + core[:, 0].max()) / 2 + centre_x
    v[:, 1] -= np.median(core[:, 1])
    _set_coords(mesh, v)

    for img in {n.image for m in mesh.materials if m and m.node_tree
                for n in m.node_tree.nodes if n.type == "TEX_IMAGE" and n.image}:
        w, h = img.size
        if max(w, h) > MAX_TEXTURE:
            k = MAX_TEXTURE / max(w, h)
            img.scale(max(1, round(w * k)), max(1, round(h * k)))
    return obj, v


# --------------------------------------------------------------------------
# Fitting the skeleton
# --------------------------------------------------------------------------

def auto_fit(v, height):
    """A first guess at joint positions for a humanoid standing in an A- or
    T-pose. It is a seed: look at it with fit.py and correct it by hand."""
    H = height

    def band(z, half=0.012):
        return v[np.abs(v[:, 2] - z) < half * H]

    def centre_y(z, max_x=0.10):
        b = band(z, 0.02)
        b = b[np.abs(b[:, 0]) < max_x * H]
        return float(np.median(b[:, 1])) if len(b) else 0.0

    # Neck: the narrowest slice between the shoulders and the skull.
    best, neck_z = 1e9, 0.86 * H
    for z in np.linspace(0.80 * H, 0.92 * H, 25):
        b = band(z)
        b = b[np.abs(b[:, 0]) < 0.12 * H]
        if len(b) > 4:
            width = b[:, 0].max() - b[:, 0].min()
            if width < best:
                best, neck_z = width, float(z)
    # Crotch: the highest slice with a gap in the middle.
    crotch_z = 0.47 * H
    for z in np.linspace(0.56 * H, 0.30 * H, 53):
        b = band(z, 0.006)
        if len(b) > 4 and not (np.abs(b[:, 0]) < 0.012 * H).any():
            crotch_z = float(z)
            break
    hips_z = crotch_z + 0.06 * H
    sh_z = neck_z - 0.035 * H

    fit = {
        "hips": (0, centre_y(hips_z), hips_z),
        "abdomen": (0, centre_y(hips_z + 0.08 * H), hips_z + 0.08 * H),
        "chest": (0, centre_y(hips_z + 0.17 * H), hips_z + 0.17 * H),
        "neck": (0, centre_y(neck_z, 0.05), neck_z),
        "head": (0, centre_y(neck_z + 0.04 * H, 0.05), neck_z + 0.04 * H),
        "head_top": (0, centre_y(0.95 * H, 0.08), H),
    }
    for side, sx in (("L", 1.0), ("R", -1.0)):
        half = v[v[:, 0] * sx > 0]
        tip = half[np.argmax(half[:, 0] * sx)]                 # fingertips
        shoulder = np.array((sx * 0.105 * H, centre_y(sh_z), sh_z))
        wrist = tip + (shoulder - tip) * (0.095 * H / max(1e-6, np.linalg.norm(shoulder - tip)))
        elbow = shoulder + (wrist - shoulder) * 0.52
        fit[f"shoulder_{side}"] = tuple(shoulder)
        fit[f"elbow_{side}"] = tuple(elbow)
        fit[f"wrist_{side}"] = tuple(wrist)
        fit[f"hand_{side}"] = tuple(tip)

        def leg_centre(z, fallback_x):
            b = half[np.abs(half[:, 2] - z) < 0.02 * H]
            b = b[np.abs(b[:, 0]) < 0.22 * H]                  # not the hands
            if len(b) < 4:
                return np.array((fallback_x, 0.0, z))
            return np.array(((b[:, 0].min() + b[:, 0].max()) / 2,
                             (b[:, 1].min() + b[:, 1].max()) / 2, z))
        knee = leg_centre(0.29 * H, sx * 0.06 * H)
        ankle = leg_centre(0.055 * H, sx * 0.07 * H)
        foot = half[half[:, 2] < 0.04 * H]
        toe_y = float(foot[:, 1].min()) if len(foot) else ankle[1] - 0.1 * H
        ankle[1] = max(ankle[1], toe_y + 0.07 * H) if len(foot) else ankle[1]
        fit[f"hip_{side}"] = (sx * 0.055 * H, fit["hips"][1], crotch_z + 0.045 * H)
        fit[f"knee_{side}"] = tuple(knee)
        fit[f"ankle_{side}"] = tuple(ankle)
        fit[f"toe_{side}"] = (ankle[0], toe_y, 0.0)
    return {k: tuple(round(float(c), 3) for c in p) for k, p in fit.items()}


def load_fit(model_path):
    """The joint fit a human saved from the joint editor (fit.py --editor),
    kept next to the model as <Name>.fit.json. Empty if there is none, which
    means the automatic guess."""
    path = os.path.splitext(model_path)[0] + ".fit.json"
    if not os.path.exists(path):
        return {}
    import json
    with open(path) as f:
        return {k: tuple(p) for k, p in json.load(f)["fit"].items()}


def complete_fit(fit, guess):
    """Fill in what the actor did not specify: the right side mirrors the
    left, and anything still missing comes from the automatic guess."""
    out = dict(fit or {})
    for name, p in list(out.items()):
        if name.endswith("_L") and name[:-2] + "_R" not in out:
            out[name[:-2] + "_R"] = (-p[0], p[1], p[2])
    for name, p in guess.items():
        out.setdefault(name, p)
    return {k: tuple(float(c) for c in p) for k, p in out.items()}


# --------------------------------------------------------------------------
# Weights
# --------------------------------------------------------------------------

def _segment_distance(v, a, b):
    ab = b - a
    t = np.clip(((v - a) @ ab) / max(1e-9, ab @ ab), 0, 1)
    return np.linalg.norm(v - (a + t[:, None] * ab), axis=1)


def _distance_weights(v, segments):
    d = np.stack([_segment_distance(v, a, b) for a, b in segments], 1)
    w = 1.0 / (d ** 4 + 1e-9)
    return w / w.sum(1, keepdims=True)


def split_hands(v, w, names, tails, full):
    """Each hand's share of the weights (palm and fingers together, as bone
    heat gives it) re-split among its own bones by distance. Bone heat
    works on voxels wider than a finger, so it leaves whole fingers on the
    palm; inside a hand, nearness to the bone is what counts."""
    w = w.copy()
    for s in "LR":
        own = [f"wrist_{s}"] + [f"{j}_{s}" for j in HAND_JOINTS]
        cols = [names.index(j) for j in own]
        total = w[:, cols].sum(1)
        hand = total > 1e-4
        if not hand.any():
            continue
        segs = [(np.array(full[j], float), np.array(full[tails[j]], float)) for j in own]
        w[np.ix_(hand, cols)] = total[hand, None] * _distance_weights(v[hand], segs)
    return w


def _bone_heat(obj, skeleton, segments, height):
    """Blender's automatic weights, computed on a watertight voxel copy of
    the mesh and carried back to the real vertices. Returns NxJ or None."""
    names = [n for n, _ in skeleton]
    proxy = bpy.data.objects.new("forge_proxy", obj.data.copy())
    bpy.context.scene.collection.objects.link(proxy)
    arm = None
    try:
        _activate(proxy)
        mod = proxy.modifiers.new("remesh", "REMESH")
        mod.mode = "VOXEL"
        mod.voxel_size = height / VOXEL_DIVISIONS
        bpy.ops.object.modifier_apply(modifier=mod.name)
        if len(proxy.data.vertices) < 50:
            return None

        arm = bpy.data.objects.new("forge_bind", bpy.data.armatures.new("forge_bind"))
        bpy.context.scene.collection.objects.link(arm)
        _activate(arm)
        bpy.ops.object.mode_set(mode="EDIT")
        for (name, parent), (a, b) in zip(skeleton, segments):
            bone = arm.data.edit_bones.new(name)
            bone.head = Vector(a)
            bone.tail = Vector(b)
            if parent is not None:
                bone.parent = arm.data.edit_bones[parent]
        bpy.ops.object.mode_set(mode="OBJECT")

        for o in bpy.context.view_layer.objects:
            o.select_set(False)
        proxy.select_set(True)
        arm.select_set(True)
        bpy.context.view_layer.objects.active = arm
        bpy.ops.object.parent_set(type="ARMATURE_AUTO")

        index = {g.index: names.index(g.name) for g in proxy.vertex_groups
                 if g.name in names}
        pw = np.zeros((len(proxy.data.vertices), len(names)))
        for vert in proxy.data.vertices:
            for g in vert.groups:
                if g.group in index:
                    pw[vert.index, index[g.group]] = g.weight
        good = pw.sum(1) > 1e-6
        if good.mean() < 0.9:
            return None
        pv = _coords(proxy.data)[good]
        pw = pw[good]
        tree = KDTree(len(pv))
        for i, p in enumerate(pv):
            tree.insert(p, i)
        tree.balance()
        v = _coords(obj.data)
        out = np.zeros((len(v), len(names)))
        for i, p in enumerate(v):
            for _, j, dist in tree.find_n(p, 3):
                out[i] += pw[j] / (dist + 1e-4)
        return out / out.sum(1, keepdims=True)
    except RuntimeError as err:
        print(f"  skin: bone heat failed ({err})")
        return None
    finally:
        if bpy.context.object and bpy.context.object.mode != "OBJECT":
            bpy.ops.object.mode_set(mode="OBJECT")
        for o in (proxy, arm):
            if o is not None:
                bpy.data.objects.remove(o, do_unlink=True)


def bind_weights(obj, v, skeleton, tails, fit, height, cache_path=None, log=print):
    """NxJ skin weights for the mesh in its imported pose."""
    names = [n for n, _ in skeleton]
    segments = []
    for name, parent in skeleton:
        a = np.array(fit[name], dtype=np.float64)
        tail = tails.get(name)
        if tail in fit:
            b = np.array(fit[tail], dtype=np.float64)
        elif parent is not None:       # no tip given: continue the parent bone
            b = a + (a - np.array(fit[parent])) * 0.5
        else:
            b = a + np.array((0, 0, 0.1 * height))
        if np.linalg.norm(b - a) < 1e-3:
            b = a + np.array((0, 0, 0.02 * height))
        segments.append((a, b))

    key = hashlib.sha1()
    key.update(np.round(v, 4).astype(np.float32).tobytes())
    key.update(repr([(n, np.round(a, 4).tolist(), np.round(b, 4).tolist())
                     for n, (a, b) in zip(names, segments)]).encode())
    key.update(f"{VOXEL_DIVISIONS}".encode())
    digest = key.hexdigest()
    if cache_path and os.path.exists(cache_path):
        data = np.load(cache_path, allow_pickle=False)
        if str(data["key"]) == digest:
            return data["weights"].astype(np.float64)

    w = _bone_heat(obj, skeleton, segments, height)
    if w is None:
        log("  skin: automatic weights unavailable; using distance weights "
            "(check the weights panel in fit.py)")
        w = _distance_weights(v, segments)
    # Keep the strongest few influences per vertex.
    if w.shape[1] > WEIGHTS_PER_VERTEX:
        cut = np.sort(w, axis=1)[:, -WEIGHTS_PER_VERTEX][:, None]
        w = np.where(w >= cut, w, 0.0)
    w = w / w.sum(1, keepdims=True)
    if cache_path:
        np.savez_compressed(cache_path, key=digest, weights=w.astype(np.float32))
    return w


# --------------------------------------------------------------------------
# Rest pose
# --------------------------------------------------------------------------

def _rotation_between(a, b):
    return np.array(Vector(a).rotation_difference(Vector(b)).to_matrix())


def toe_flare(v, fit, height, max_deg=40.0):
    """How far each foot of the imported mesh is turned out, in degrees
    about z (+ is the toe turned toward his outside), from the long axis of
    the sole: the vertices within 3.5% of the height of the floor, beside
    that ankle. Image-to-3D bodies stand with their toes out (16-32 degrees
    on the 2026-12-28 heroes), and every clip inherited it."""
    out = {}
    for side, sign in (("L", 1.0), ("R", -1.0)):
        ankle = np.array(fit[f"ankle_{side}"])
        sole = v[(v[:, 2] < 0.035 * height) & (sign * v[:, 0] > 0.0)
                 & (np.abs(v[:, 0] - ankle[0]) < 0.12 * height)]
        if len(sole) < 20:
            out[f"ankle_{side}"] = 0.0
            continue
        c = sole[:, :2] - sole[:, :2].mean(0)
        _, vec = np.linalg.eigh(c.T @ c)
        ax = vec[:, 1] if vec[1, 1] < 0 else -vec[:, 1]      # toward -y, ahead
        deg = math.degrees(math.atan2(ax[0], -ax[1])) * sign
        out[f"ankle_{side}"] = float(max(-max_deg, min(max_deg, deg)))
    return out


def _turn_z(deg):
    c, s = math.cos(math.radians(deg)), math.sin(math.radians(deg))
    return np.array(((c, -s, 0.0), (s, c, 0.0), (0.0, 0.0, 1.0)))


def straighten(skeleton, fit, down, level, flare=None):
    """Transforms that take the imported pose to the forge rest pose: every
    bone in `down` points straight down, joints in `level` keep their
    orientation, turned about z by `flare` ({joint: degrees out}, from
    toe_flare) so the toes point straight ahead. Returns ({joint: 4x4},
    {joint: new position})."""
    rot, pos, xf = {}, {}, {}
    for name, parent in skeleton:
        p = np.array(fit[name], dtype=np.float64)
        if parent is None:
            r_parent, new = np.eye(3), p.copy()
        else:
            r_parent = rot[parent]
            new = pos[parent] + r_parent @ (p - np.array(fit[parent]))
        r = r_parent
        if name in down:
            d = r_parent @ (np.array(fit[down[name]]) - p)
            n = np.linalg.norm(d)
            if n > 1e-6:
                r = _rotation_between(d / n, (0, 0, -1)) @ r_parent
        if name in level:
            out_deg = (flare or {}).get(name, 0.0)
            # Turn the toe back in: a left foot turned out points toward +x
            # and turns back by a negative turn about z; a right one mirrors.
            r = _turn_z(-out_deg if name.endswith("_L") else out_deg)
        rot[name], pos[name] = r, new
        m = np.eye(4)
        m[:3, :3] = r
        m[:3, 3] = new - r @ p
        xf[name] = m
    return xf, pos


def _apply(v, idx, w, mats):
    """Linear blend skinning. idx, w: NxK; mats: Jx4x4."""
    vh = np.concatenate([v, np.ones((len(v), 1))], 1)
    out = np.zeros((len(v), 3))
    for k in range(idx.shape[1]):
        m = mats[idx[:, k]]
        out += w[:, k, None] * np.einsum("nab,nb->na", m[:, :3, :], vh)
    return out


# --------------------------------------------------------------------------
# The skin on a Model
# --------------------------------------------------------------------------

def _texture_emission(source, name):
    """A flat, unlit copy of a material: its base colour texture (or vertex
    colours, or plain colour) as emission."""
    mat = bpy.data.materials.new(name)
    mat.use_nodes = True
    nt = mat.node_tree
    nt.nodes.clear()
    out = nt.nodes.new("ShaderNodeOutputMaterial")
    em = nt.nodes.new("ShaderNodeEmission")
    nt.links.new(em.outputs[0], out.inputs[0])
    image, colour = None, (0.5, 0.5, 0.5, 1.0)
    if source is not None and source.node_tree:
        nodes = source.node_tree.nodes
        bsdf = next((n for n in nodes if n.type == "BSDF_PRINCIPLED"), None)
        if bsdf is not None:
            base = bsdf.inputs["Base Color"]
            colour = tuple(base.default_value)
            seen, stack = set(), [l.from_node for l in base.links]
            while stack and image is None:
                n = stack.pop()
                if n in seen:
                    continue
                seen.add(n)
                if n.type == "TEX_IMAGE" and n.image:
                    image = n.image
                stack.extend(l.from_node for i in n.inputs for l in i.links)
        if image is None:
            image = next((n.image for n in nodes if n.type == "TEX_IMAGE" and n.image), None)
    if image is not None:
        tex = nt.nodes.new("ShaderNodeTexImage")
        tex.image = image
        tex.interpolation = "Linear"
        nt.links.new(tex.outputs["Color"], em.inputs["Color"])
        return mat, "texture"
    em.inputs["Color"].default_value = colour
    return mat, "colour"


class Skin:
    """A textured mesh bound to a Model's joints."""

    def __init__(self, obj, rest, joints, rest_pos, weights, id_material):
        self.obj = obj
        self.rest = rest                                  # Nx3, forge rest pose
        self.joints = joints                              # joint names
        self.rest_pos = np.array([rest_pos[j] for j in joints])
        order = np.argsort(-weights, axis=1)[:, :WEIGHTS_PER_VERTEX]
        self.idx = order
        self.w = np.take_along_axis(weights, order, axis=1)
        self.w = self.w / self.w.sum(1, keepdims=True)
        mesh = obj.data
        if not mesh.materials:
            mesh.materials.append(None)
        self.albedo_mats, kinds = [], []
        for i, src in enumerate(mesh.materials):
            mat, kind = _texture_emission(src, f"{obj.name}_albedo_{i}")
            # Vertex colours, when the file has them and no texture.
            if kind == "colour" and mesh.color_attributes:
                nt = mat.node_tree
                em = next(n for n in nt.nodes if n.type == "EMISSION")
                attr = nt.nodes.new("ShaderNodeAttribute")
                attr.attribute_name = mesh.color_attributes[0].name
                nt.links.new(attr.outputs["Color"], em.inputs["Color"])
                kind = "vertex colours"
            self.albedo_mats.append(mat)
            kinds.append(kind)
        self.colour_source = ", ".join(sorted(set(kinds)))
        self.id_mats = [id_material] * len(self.albedo_mats)
        self.show_albedo(False)

    def show_albedo(self, on):
        mats = self.albedo_mats if on else self.id_mats
        for i, mat in enumerate(mats):
            self.obj.data.materials[i] = mat

    def deform(self, model):
        mats = np.empty((len(self.joints), 4, 4))
        for k, name in enumerate(self.joints):
            m = np.array(model.joints[name].matrix_world)
            m[:3, 3] -= m[:3, :3] @ self.rest_pos[k]
            mats[k] = m
        _set_coords(self.obj.data, _apply(self.rest, self.idx, self.w, mats))


def grade(skin, gain, saturation):
    """Darken and grey a body's own texture, where Meshy's version came back
    lighter or browner than the concept art. Changes the loaded image only."""
    images = {n.image for m in skin.albedo_mats if m.node_tree
              for n in m.node_tree.nodes if n.type == "TEX_IMAGE" and n.image}
    assert images, "grade: the body has no texture"
    for image in images:
        px = np.empty(len(image.pixels), dtype=np.float32)
        image.pixels.foreach_get(px)
        rgba = px.reshape(-1, 4)
        grey = rgba[:, :3] @ np.array((0.299, 0.587, 0.114), np.float32)
        rgba[:, :3] = np.clip(
            (grey[:, None] + (rgba[:, :3] - grey[:, None]) * saturation) * gain, 0, 1)
        image.pixels.foreach_set(px)
        image.update()


def light_faces(model, skin, path, height, front, back, material, is_lit, yaw=0.0, widen=1):
    """Make the parts that glow in the concept art glow on the model.

    Meshy strips light out of its textures, so a body lit from inside (the
    Altar Fiend's cracks) comes back dark. This lays the front and back
    concept pictures over the mesh, matching their outlines, and gives every
    face whose picture is lit to `material` (a glow material: no shadow, no
    ink). is_lit(rgb) takes an Nx3 array of 0-255 and returns N booleans.
    widen grows the lit lines to that many picture pixels: a crack thinner
    than an art pixel only shows as specks.
    Returns how many faces were lit."""
    from PIL import Image, ImageFilter
    obj, v = load_mesh(path, height, yaw)
    me = obj.data
    tri = np.empty(len(me.loops), dtype=np.int64)
    me.loops.foreach_get("vertex_index", tri)
    assert len(tri) == 3 * len(me.polygons), f"{path}: not all triangles"
    assert len(me.polygons) == len(skin.obj.data.polygons)
    corners = v[tri.reshape(-1, 3)]
    centre = corners.mean(1)
    facing = np.cross(corners[:, 1] - corners[:, 0], corners[:, 2] - corners[:, 0])[:, 1]
    lit = np.zeros(len(centre), dtype=bool)
    low, high = v.min(0), v.max(0)
    for picture, flip, seen in ((front, False, facing < 0), (back, True, facing >= 0)):
        rgb = np.asarray(Image.open(picture).convert("RGB")).astype(np.int32)
        ys, xs = np.nonzero(rgb.min(2) < 200)          # on a white page
        u = (centre[:, 0] - low[0]) / (high[0] - low[0])
        if flip:
            u = 1.0 - u
        t = (high[2] - centre[:, 2]) / (high[2] - low[2])
        px = np.round(xs.min() + u * (xs.max() - xs.min())).astype(int)
        py = np.round(ys.min() + t * (ys.max() - ys.min())).astype(int)
        mask = is_lit(rgb.reshape(-1, 3)).reshape(rgb.shape[:2])
        if widen > 1:
            grown = Image.fromarray(mask.astype(np.uint8) * 255)
            mask = np.asarray(grown.filter(ImageFilter.MaxFilter(widen))) > 0
        lit |= seen & mask[py, px]
    bpy.data.objects.remove(obj, do_unlink=True)
    slot = len(skin.id_mats)
    skin.obj.data.materials.append(model.materials[material].bmat)
    skin.id_mats.append(model.materials[material].bmat)
    skin.albedo_mats.append(model.materials[material].bmat)
    index = np.empty(len(lit), dtype=np.int32)
    skin.obj.data.polygons.foreach_get("material_index", index)
    index[lit] = slot
    skin.obj.data.polygons.foreach_set("material_index", index)
    skin.obj.data.update()
    return int(lit.sum())


def prepare(path, height, fit=None, yaw=0.0, skeleton=HUMANOID,
            tails=HUMANOID_TAILS, down=HUMANOID_DOWN, level=HUMANOID_LEVEL,
            cache=True, log=print, centre_x=0.0, hands=False, collars=False,
            rigid=(), floors=(), jaw=None, bolted=(), mixamo=False):
    """Everything attach() does short of touching a Model. Returns a dict:
    obj, imported (Nx3), fit, weights, rest (Nx3), rest_pos, skeleton.
    hands=True adds the fingers joints (HUMANOID_HANDS); collars=True adds
    collarbones between chest and shoulders; jaw={...} adds a jaw under the
    head (see JAW_FADE).

    rigid: boxes of the imported mesh bolted to one joint, overriding the
    automatic weights, for hard parts that are not limbs (Jeff's tank
    treads). Each is (joint, z_max, abs_x_max): every vertex below z_max
    and within abs_x_max of the centre line follows `joint` alone.

    bolted: the same for a hard part that is not under the body (the
    Hexer's carrying rack). Each is (joint, (x0, y0, z0), (x1, y1, z1)), a
    box in the imported pose: every vertex inside it follows `joint` alone.

    floors: heights below which some joints may not pull the surface, for
    loose cloth that hangs beside a limb (Lilith's coat hem by her hands).
    Each is (joints, z_min, to, keep): below z_min, a vertex farther than
    `keep` (forge units) from every bone of `joints` hands its share of
    `joints` to the joint `to` (usually "hips", which keeps a hem steady).
    Vertices within `keep` of those bones are the limb itself (a hand
    hanging low) and are left alone."""
    humanoid = skeleton is HUMANOID
    if mixamo:
        assert humanoid and not hands and not collars, \
            "mixamo=True is the whole Mixamo skeleton (fingers and collars included)"
        skeleton, tails = MIXAMO_SKELETON, MIXAMO_TAILS
    if hands:
        assert humanoid, "hands=True extends the humanoid skeleton only"
        skeleton, tails = HUMANOID_HANDS, HUMANOID_HANDS_TAILS
    if collars:
        assert humanoid, "collars=True extends the humanoid skeleton only"
        skeleton, tails = with_collars(skeleton, tails)
    obj, v = load_mesh(path, height, yaw, centre_x)
    guess = auto_fit(v, height) if humanoid else {}
    full = complete_fit(fit, guess)
    if mixamo:
        # Drop the three-joint hand's keys a fit may still carry.
        for k in [k for k in full if k[:-2] in ("fingers", "tips", "thumb", "thumb_end")]:
            del full[k]
        full = guess_mixamo(v, full, height)
    if hands:
        for s in "LR":
            wr, tip = np.array(full[f"wrist_{s}"]), np.array(full[f"hand_{s}"])
            for joint, at in ((f"fingers_{s}", KNUCKLE), (f"tips_{s}", MID_FINGER)):
                if joint not in full:
                    full[joint] = tuple(wr + at * (tip - wr))
            if f"thumb_{s}" not in full or f"thumb_end_{s}" not in full:
                if s == "R" and "thumb_L" in full and "thumb_end_L" in full:
                    # The left's guess, mirrored, as complete_fit mirrors
                    # everything else: a guess per side comes out lopsided.
                    for n in ("thumb", "thumb_end"):
                        p = full[f"{n}_L"]
                        full.setdefault(f"{n}_R", (-p[0], p[1], p[2]))
                    continue
                base, end = guess_thumb(v, wr, tip)
                full.setdefault(f"thumb_{s}", base)
                full.setdefault(f"thumb_end_{s}", end)
    if collars:
        for s in "LR":
            if f"collar_{s}" not in full:
                sh = full[f"shoulder_{s}"]
                full[f"collar_{s}"] = (COLLAR_IN * sh[0], sh[1], sh[2])
    missing = [n for n, _ in skeleton if n not in full]
    assert not missing, f"{path}: fit has no position for {missing}"
    cache_path = path + ".weights.npz" if cache else None
    w = bind_weights(obj, v, skeleton, tails, full, height, cache_path, log)
    names_ = [n for n, _ in skeleton]
    if mixamo:
        w = split_hands(v, w, names_, tails, full)
    for joint, z_max, x_max in rigid:
        assert joint in names_, f"rigid: no joint {joint}"
        inside = (v[:, 2] < z_max) & (np.abs(v[:, 0]) <= x_max)
        w = w.copy()
        w[inside] = 0.0
        w[inside, names_.index(joint)] = 1.0
    for joint, low, high in bolted:
        assert joint in names_, f"bolted: no joint {joint}"
        inside = ((v >= np.array(low)) & (v <= np.array(high))).all(1)
        assert inside.any(), f"bolted: the box for {joint} is empty"
        w = w.copy()
        w[inside] = 0.0
        w[inside, names_.index(joint)] = 1.0
    for joints, z_min, to, keep in floors:
        cols = [names_.index(j) for j in joints]
        assert to in names_ and to not in joints, f"floors: bad joint {to}"
        # The limb itself (a hand hanging below z_min) lies on its own
        # bones; cloth hangs away from them.
        near = np.full(len(v), np.inf)
        for j in joints:
            a, b = np.array(full[j]), np.array(full[tails[j]])
            # A hand is wider than the bone that runs down it: a thumb
            # sits well off the wrist-to-fingertip line.
            reach = 2.0 if j.startswith("wrist") else 1.0
            near = np.minimum(near, _segment_distance(v, a, b) / reach)
        cloth = (v[:, 2] < z_min) & (near > keep)
        w = w.copy()
        w[cloth, names_.index(to)] += w[np.ix_(cloth, cols)].sum(1)
        w[np.ix_(cloth, cols)] = 0.0
    if jaw is not None:
        # Bound after the automatic weights, which never see the jaw.
        hy, hz = jaw["hinge"]
        full["jaw"] = (0.0, hy, hz)
        skeleton = list(skeleton) + [("jaw", "head")]
        names_ = names_ + ["jaw"]
        j = jaw_weights(v, jaw)
        w = np.concatenate([w * (1.0 - j)[:, None], j[:, None]], 1)
    # Toes straight ahead in the rest pose (the human, 2026-12-29: feet
    # should square with the body, never fan out).
    flare = toe_flare(v, full, height) if humanoid else {}
    xf, rest_pos = straighten(skeleton, full, down or {}, level or (), flare)
    names = [n for n, _ in skeleton]
    order = np.argsort(-w, axis=1)[:, :WEIGHTS_PER_VERTEX]
    ww = np.take_along_axis(w, order, axis=1)
    rest = _apply(v, order, ww / ww.sum(1, keepdims=True),
                  np.array([xf[n] for n in names]))
    lift = -rest[:, 2].min()                 # straight legs reach lower
    rest[:, 2] += lift
    rest_pos = {n: p + np.array((0, 0, lift)) for n, p in rest_pos.items()}
    # Where each bone ends in the rest pose (a tail point carried by its
    # joint): mixamo.py turns bones that have no child joint, like the thumb.
    rest_tails = {}
    for j, tail in tails.items():
        if j in xf and tail in full and tail not in xf:
            m = xf[j]
            rest_tails[tail] = m[:3, :3] @ np.array(full[tail]) + m[:3, 3] + np.array((0, 0, lift))
    return {"obj": obj, "imported": v, "fit": full, "weights": w,
            "rest": rest, "rest_pos": rest_pos, "names": names,
            "skeleton": skeleton, "flare": flare, "rest_tails": rest_tails}


def attach(model, path, height, fit=None, material="mesh", **options):
    """Put a model file on `model` as its body. Creates the skeleton's joints
    (do not also call _body.skeleton) and returns the Skin. Add props and
    costume parts to the joints afterwards, as with any forge model."""
    data = prepare(path, height, fit, **options)
    for name, parent in data["skeleton"]:
        model.joint(name, parent, tuple(float(c) for c in data["rest_pos"][name]))
    if options.get("mixamo"):
        rest = {n: tuple(float(c) for c in p) for n, p in data["rest_pos"].items()}
        rest.update({n: tuple(float(c) for c in p) for n, p in data["rest_tails"].items()})
        axes = {}
        for side in "LR":
            axes.update(hand_axes(rest, side))
            for j, v in RELAXED_HAND.items():
                model.at_rest.setdefault(f"{j}_{side}", v)
        model.pose_filters.append(lambda p, axes=axes: expand_hand_keys(p, axes))
    if options.get("hands"):
        for side in "LR":
            for j, v in RELAXED_HAND.items():
                model.at_rest.setdefault(f"{j}_{side}", v)
    model.material(material, (128, 128, 128))
    model.materials[material].textured = True
    s = Skin(data["obj"], data["rest"], data["names"], data["rest_pos"],
             data["weights"], model.materials[material].bmat)
    s.obj.name = f"{model.name}_skin"
    _set_coords(s.obj.data, s.rest)
    model.skins.append(s)
    return s
