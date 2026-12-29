#!/usr/bin/env python3
"""Write the data for the rig editor page: a hero's body, its props and its
clips, so a human can place the joints and watch the clips play on the
body as they drag.

    <forge python> tools/sprite_forge/rig_editor.py wade out_dir/
    <forge python> tools/sprite_forge/rig_editor.py wade out_dir/ --clips idle,run,jab,cross

Writes out_dir/<Name>.json. The page is rig_editor.html (no data slot: it
fetches one JSON per hero, listed in its HEROES array), published as an
Artifact with every hero's JSON beside it and capabilities db and user.

What the page does, so the human sees what the forge will do:

  * the body comes in the pose it was generated in (A-pose), with the
    joints of the fit on it, front and side, like the joint editor;
  * from the fit it computes what skin.prepare() computes: skin weights
    (distance weights, skin._distance_weights; the bake uses Blender's bone
    heat, which is close but not equal, so check fit.py's weights panel
    after saving), the straightened rest pose (skin.straighten) and the
    lift onto the floor;
  * each clip is the forge's joint angles per frame (forge.clip_frames,
    springs and overlap included), played on that rest pose the way
    Model.pose() plays them. The angles were solved for the fit the actor
    had when this file was written; IK clips re-solve on the new body only
    when they are re-baked;
  * props (hook, lantern, keyboard, swords, relic) are drawn in flat
    colour, each vertex pinned to its joint at the offset it has now.

Saving stores {name, model_id, fit} in collection "rigs", doc id the
actor's NAME: the same shape fit.py --editor saves. The agent writes it to
art/models/<Name>.fit.json.
"""

import argparse
import base64
import hashlib
import importlib
import io
import json
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(os.path.dirname(HERE))
sys.path.insert(0, HERE)
sys.path.insert(0, os.path.join(HERE, "actors"))

import bpy  # noqa: E402
import numpy as np  # noqa: E402
from PIL import Image  # noqa: E402

import forge  # noqa: E402
import pose_editor  # noqa: E402
import skin  # noqa: E402

# Clip names that mean "standing" and "moving", in order of preference.
IDLE = ("idle", "stand", "ready")
RUN = ("run", "walk", "move", "jog")
NOT_ATTACKS = ("idle", "stand", "ready", "run", "walk", "move", "jog", "hit",
               "hurt", "death", "die", "dead", "down", "revive", "rez", "dash",
               "dodge", "roll", "emote", "victory", "turn", "spawn", "carry",
               "stun", "fall", "getup", "knock", "sit")
ATTACKS = 3


def forge_weights(w):
    w = np.asarray(w, np.float64)
    order = np.argsort(-w, axis=1)[:, :4]
    ww = np.take_along_axis(w, order, axis=1)
    ww = ww / ww.sum(1, keepdims=True)
    assert w.shape[1] < 256
    return {"idx": b64(order.astype(np.uint8)), "w": b64(ww.astype(np.float32))}


def b64(a):
    return base64.b64encode(np.ascontiguousarray(a).tobytes()).decode()


def pick_clips(names, wanted):
    if wanted:
        missing = [n for n in wanted if n not in names]
        assert not missing, f"no clip {missing}; the actor has {names}"
        return wanted
    out = []
    for group in (IDLE, RUN):
        hit = next((n for g in group for n in names if n == g), None) or \
            next((n for g in group for n in names if n.startswith(g)), None)
        if hit:
            out.append(hit)
    # Every clip the hero plays, idle and run first: nothing hidden.
    return out + [n for n in names if n not in out]


def body_mesh(s, imported):
    """The body in its imported pose, one vertex per (mesh vertex, UV) pair,
    and the mesh-vertex index of each, for the page's own weights."""
    mesh = s.obj.data
    mesh.calc_loop_triangles()
    tris = np.empty(len(mesh.loop_triangles) * 3, dtype=np.int32)
    mesh.loop_triangles.foreach_get("loops", tris)
    loop_vert = np.empty(len(mesh.loops), dtype=np.int32)
    mesh.loops.foreach_get("vertex_index", loop_vert)
    uv = np.zeros((len(mesh.loops), 2), dtype=np.float32)
    if mesh.uv_layers.active is not None:
        flat = np.empty(len(mesh.loops) * 2, dtype=np.float32)
        mesh.uv_layers.active.data.foreach_get("uv", flat)
        uv = flat.reshape(-1, 2)
    corner = np.concatenate([loop_vert[:, None].astype(np.float64), np.round(uv, 5)], 1)
    unique, inverse = np.unique(corner, axis=0, return_inverse=True)
    vert = unique[:, 0].astype(np.int64)
    # The page skins the mesh vertices (fewer than corners) and copies.
    return {
        "verts": int(len(imported)),
        "position": b64(imported.astype(np.float32)),
        "corner_vert": b64(vert.astype(np.uint32)),
        "uv": b64(unique[:, 1:3].astype(np.float32)),
        "index": b64(inverse.reshape(-1)[tris].astype(np.uint32)),
    }


def texture_colours(s, uvs):
    """Colour per UV from a prop skin's own texture."""
    uri = pose_editor.texture_uri(s)
    if not uri:
        return np.full((len(uvs), 3), 160, np.uint8)
    img = np.asarray(Image.open(io.BytesIO(base64.b64decode(uri.split(",", 1)[1]))).convert("RGB"))
    h, w, _ = img.shape
    x = np.clip((uvs[:, 0] % 1.0) * (w - 1), 0, w - 1).astype(int)
    y = np.clip((1 - uvs[:, 1] % 1.0) * (h - 1), 0, h - 1).astype(int)
    return img[y, x]


def props_mesh(model, body_joints):
    """Everything but the body, as one flat-coloured mesh: per vertex its
    rest position (world, forge rest pose), its joint and its colour."""
    pos, joint, col, idx, n = [], [], [], [], 0
    names = list(model.joints)
    for s in model.skins[1:]:
        mesh = s.obj.data
        mesh.calc_loop_triangles()
        tris = np.empty(len(mesh.loop_triangles) * 3, dtype=np.int32)
        mesh.loop_triangles.foreach_get("vertices", tris)
        uv = np.zeros((len(mesh.vertices), 2), np.float32)
        if mesh.uv_layers.active is not None:
            flat = np.empty(len(mesh.loops) * 2, dtype=np.float32)
            mesh.uv_layers.active.data.foreach_get("uv", flat)
            lv = np.empty(len(mesh.loops), dtype=np.int32)
            mesh.loops.foreach_get("vertex_index", lv)
            uv[lv] = flat.reshape(-1, 2)
        j = np.array([names.index(s.joints[k]) for k in s.idx[:, 0]])
        pos.append(np.asarray(s.rest, np.float32))
        joint.append(j)
        col.append(texture_colours(s, uv))
        idx.append(tris + n)
        n += len(s.rest)
    model.pose({})
    for obj in model.parts:
        if obj.parent is None or not obj.data.vertices:
            continue
        jname = next((k for k, o in model.joints.items() if o == obj.parent), None)
        if jname is None:
            continue
        mw = np.array(obj.matrix_world)
        co = np.empty(len(obj.data.vertices) * 3, np.float32)
        obj.data.vertices.foreach_get("co", co)
        co = co.reshape(-1, 3) @ mw[:3, :3].T + mw[:3, 3]
        obj.data.calc_loop_triangles()
        tris = np.empty(len(obj.data.loop_triangles) * 3, dtype=np.int32)
        obj.data.loop_triangles.foreach_get("vertices", tris)
        mat = obj.data.materials[0] if obj.data.materials else None
        rgb = next((m.base for m in model.materials.values() if m.bmat == mat), (150, 150, 150))
        pos.append(co.astype(np.float32))
        joint.append(np.full(len(co), names.index(jname)))
        col.append(np.tile(np.array(rgb, np.uint8), (len(co), 1)))
        idx.append(tris + n)
        n += len(co)
    if not n:
        return None
    return {"count": n,
            "position": b64(np.concatenate(pos).astype(np.float32)),
            "joint": b64(np.concatenate(joint).astype(np.uint16)),
            "colour": b64(np.concatenate(col).astype(np.uint8)),
            "index": b64(np.concatenate(idx).astype(np.uint32))}


def clip_payload(clip, base, model, follow, joints):
    frames = forge.clip_frames(clip, base, model, follow)
    rot, scale, root = [], [], []
    for pose, off, rr in frames:
        r, s = [], []
        pose = model.resolve(pose)
        for j in joints:
            v = pose.get(j, (0, 0, 0))
            r += [round(float(a), 3) for a in v[:3]]
            if len(v) >= 6:
                s += [round(float(x), 3) for x in v[3:6]]
            else:
                k = float(v[3]) if len(v) > 3 else 1.0
                s += [round(k, 3)] * 3
        rot.append(r)
        scale.append(s)
        root.append([round(float(x), 4) for x in off] + [round(float(x), 3) for x in rr])
    # Most frames scale nothing: send scale only when it matters.
    any_scale = any(abs(x - 1) > 1e-6 for f in scale for x in f)
    return {"name": clip.name, "fps": clip.fps, "loop": clip.loop,
            "frames": len(frames), "rot": rot, "root": root,
            "scale": scale if any_scale else None}


def old_fit(path):
    """The fit committed for this model's file before it was replaced (git
    HEAD), as a seed when the new body is close to the old one. None if
    there is none or it is the same model."""
    import subprocess
    rel = os.path.relpath(os.path.splitext(path)[0] + ".fit.json", REPO)
    try:
        text = subprocess.run(["git", "-C", REPO, "show", f"HEAD:{rel}"], check=True,
                              capture_output=True, text=True).stdout
    except (subprocess.CalledProcessError, FileNotFoundError):
        return None
    return json.loads(text).get("fit")


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("actor")
    ap.add_argument("out_dir")
    ap.add_argument("--clips", help="comma-separated clip names (default: "
                    "all of them, idle and run first)")
    args = ap.parse_args()
    mod = importlib.import_module(args.actor)

    bpy.ops.wm.read_factory_settings(use_empty=True)
    # The bench plays whole takes where the actor has them (takes()).
    clips = mod.takes() if hasattr(mod, "takes") else mod.clips()
    names = [c.name for c in clips]
    chosen = pick_clips(names, args.clips.split(",") if args.clips else None)

    # Build again, catching what skin.prepare() made for the body.
    bpy.ops.wm.read_factory_settings(use_empty=True)
    caught = []
    real_prepare = skin.prepare

    def catching(*a, **k):
        d = real_prepare(*a, **k)
        caught.append(d)
        return d
    skin.prepare = catching
    try:
        model, base = mod.build()
    finally:
        skin.prepare = real_prepare
    assert model.skins and caught, f"{args.actor} has no skinned body"
    body, prep = model.skins[0], caught[0]
    assert len(prep["imported"]) == len(body.rest), "caught the wrong mesh"

    # Civilians share one module and keep their body at the usual path.
    glb = getattr(mod, "MODEL", None) or os.path.join(
        "art", "models", mod.NAME + ".glb")
    path = glb if os.path.isabs(glb) else os.path.join(REPO, glb)
    with open(path, "rb") as f:
        model_id = hashlib.sha1(f.read()).hexdigest()[:12]
    joints = list(model.joints)
    body_names = prep["names"]
    skeleton = [[n, p] for n, p in prep["skeleton"]]
    extra = [n for n, _ in prep["skeleton"] if n not in dict(skin.HUMANOID)]
    # The tails prepare() used: hands and collars extend the humanoid's.
    mixamo = "spine1" in extra
    if mixamo:
        tails = dict(skin.MIXAMO_TAILS)
    else:
        tails = dict(skin.HUMANOID_HANDS_TAILS if "fingers_L" in extra else skin.HUMANOID_TAILS)
        if "collar_L" in extra:
            tails.update(collar_L="shoulder_L", collar_R="shoulder_R")
    known = {n for n, _ in skin.MIXAMO_SKELETON} | {
        "fingers_L", "fingers_R", "tips_L", "tips_R", "thumb_L", "thumb_R", "jaw"}
    assert set(extra) <= known, f"unknown body joints {set(extra) - known}"
    payload = {
        "name": mod.NAME, "actor": args.actor, "model_id": model_id,
        "height": mod.HEIGHT, "elevation": forge.CAMERA_ELEVATION_DEG,
        "skeleton": skeleton, "tails": tails,
        "knuckle": skin.KNUCKLE, "mid_finger": skin.MID_FINGER, "collar_in": skin.COLLAR_IN,
        "mixamo": mixamo,
        "down": skin.HUMANOID_DOWN, "level": list(skin.HUMANOID_LEVEL),
        "fit": {k: [round(float(c), 4) for c in p] for k, p in prep["fit"].items()},
        "old_fit": old_fit(path),
        # Mixamo's rest skeleton (from a downloaded take), drawn as rings.
        "mixamo_rest": json.load(open(os.path.join(REPO, "art/models/mocap/mixamo_rest.json"))) if mixamo else None,
        "extra_body_joints": extra,
        "joints": [{"name": n, "parent": model.parent_of[n],
                    "rest": [round(float(c), 5) for c in model.rest_world(n)]}
                   for n in joints],
        "body": body_mesh(body, np.asarray(prep["imported"], np.float64)),
        # The forge's own weights (bone heat, then the actor's rigid, bolted,
        # floors and jaw rules), the strongest 4 per vertex over `skeleton`.
        "forge_weights": forge_weights(prep["weights"]),
        "flare": prep.get("flare", {}),
        "texture": pose_editor.texture_uri(body),
        "props": props_mesh(model, body_names),
        "clips": [clip_payload(c, base, model, getattr(mod, "FOLLOW", None), joints)
                  for c in clips if c.name in chosen],
        "all_clips": names,
    }
    payload["clips"].sort(key=lambda c: chosen.index(c["name"]))
    os.makedirs(args.out_dir, exist_ok=True)
    out = os.path.join(args.out_dir, f"{mod.NAME}.json")
    with open(out, "w") as f:
        json.dump(payload, f, separators=(",", ":"))
    print(f"wrote {out}: {os.path.getsize(out) / 1e6:.1f} MB, "
          f"{payload['body']['verts']} vertices, clips {chosen} of {names}")


if __name__ == "__main__":
    main()
