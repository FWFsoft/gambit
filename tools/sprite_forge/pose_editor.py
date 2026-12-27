#!/usr/bin/env python3
"""Write the pose editor page for an actor whose motion is data (anim.py).

    <forge python> tools/sprite_forge/pose_editor.py _wade_mesh out.html

The page shows the skinned model from the front, the side and the game's
camera. A human steps through each clip's keys and drags: a hand or a foot
goes where it is put and the limb follows (the same solver as
actors/_rig.py), the hips move the body over planted feet, the spine turns.
Bones keep their length, so nothing changes proportion. Saving stores the
whole animation dictionary.

An agent publishes the page as an Artifact (capabilities db and user), gives
the human the link, then reads the save back (ArtifactData get, collection
"anims", doc id the actor's NAME) and writes its `anim_json`, parsed, to
art/models/<Name>.anim.json. The steps are in
.claude/skills/character-art/SKILL.md, step 4.

The actor module needs: build(), rig(), current() returning the animation
dictionary, MODEL, FIT, NAME. EDIT_PROPS = True shows the rigid parts it
carries too (swords), not only the body. Add --check to embed the rig's own answers so
the page's solver can be compared with it (window.__pose.verify()).

Reference poses: --ref "<clip>:<frame>=<model file>[=<label>]" (repeatable)
adds a posed model (an image-to-3D render of the key, say) as a
see-through ghost in all three views. It shows on that key by default; the
page's Reference card picks any ghost for any key and sets its size,
position and opacity. Ghosts are scaled to the rig's surface area (so a
crouch or a leap is the same size as a stand), times --ref-scale (default 1;
use it when the references are drawn with a bigger head than the model, say
0.67). The Size slider tunes each ghost.
"""

import base64
import hashlib
import importlib
import io
import json
import math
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
import skin  # noqa: E402

TEXTURE = 1024


def b64(array):
    return base64.b64encode(np.ascontiguousarray(array).tobytes()).decode()


def mesh_payload(s):
    """The skin as flat arrays: one vertex per (mesh vertex, UV) pair."""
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
    corner = np.concatenate([loop_vert[:, None].astype(np.float64),
                             np.round(uv, 5)], axis=1)
    unique, inverse = np.unique(corner, axis=0, return_inverse=True)
    vert = unique[:, 0].astype(np.int64)
    weights = np.round(s.w[vert] * 255).astype(np.uint8)
    return {
        "count": int(len(unique)),
        "position": b64(s.rest[vert].astype(np.float32)),
        "uv": b64(unique[:, 1:3].astype(np.float32)),
        "index": b64(inverse.reshape(-1)[tris].astype(np.uint32)),
        "skin_index": b64(s.idx[vert].astype(np.uint8)),
        "skin_weight": b64(weights),
        "skin_joints": list(s.joints),
        "skin_rest": [[round(float(c), 5) for c in p] for p in s.rest_pos],
    }


def texture_uri(s):
    """The mesh's base colour as a small JPEG."""
    # The forge swaps the mesh's own material for its render passes; the
    # texture lives on in the albedo pass materials.
    for mat in list(s.albedo_mats) + list(s.obj.data.materials):
        if mat is None or mat.node_tree is None:
            continue
        for node in mat.node_tree.nodes:
            if node.type == "TEX_IMAGE" and node.image:
                img = node.image
                w, h = img.size
                px = np.empty(w * h * 4, dtype=np.float32)
                img.pixels.foreach_get(px)
                rgb = (np.clip(px.reshape(h, w, 4)[::-1, :, :3], 0, 1) * 255).astype(np.uint8)
                out = Image.fromarray(rgb)
                out.thumbnail((TEXTURE, TEXTURE), Image.LANCZOS)
                buf = io.BytesIO()
                out.save(buf, "JPEG", quality=88)
                return "data:image/jpeg;base64," + base64.b64encode(buf.getvalue()).decode()
    return None


def with_props(skins):
    """One mesh and one texture for a body and the rigid parts it carries
    (Judas's swords), so the page shows a hand landing on a hilt. The parts'
    textures sit in a strip of tiles under the body's."""
    tile, wide = TEXTURE // 4, TEXTURE
    pictures, where = [], []
    for s in skins:
        uri = texture_uri(s)
        assert uri, "a part has no texture"
        if uri not in pictures:
            pictures.append(uri)
        where.append(pictures.index(uri))
    high = wide + tile * math.ceil((len(pictures) - 1) / 4)
    sheet, boxes = Image.new("RGB", (wide, high)), []
    for i, uri in enumerate(pictures):
        size = wide if i == 0 else tile
        at = (0, 0) if i == 0 else ((i - 1) % 4 * tile, wide + (i - 1) // 4 * tile)
        img = Image.open(io.BytesIO(base64.b64decode(uri.split(",", 1)[1])))
        sheet.paste(img.resize((size, size), Image.LANCZOS), at)
        boxes.append((at, size))
    raw = {"position": (np.float32, 3), "uv": (np.float32, 2), "index": (np.uint32, 1)}
    out = {k: [] for k in list(raw) + ["skin_index", "skin_weight"]}
    joints, rests, count = [], [], 0
    for s, pic in zip(skins, where):
        part = mesh_payload(s)
        got = {k: np.frombuffer(base64.b64decode(part[k]), dtype=t).reshape(-1, n).copy()
               for k, (t, n) in raw.items()}
        (x, y), size = boxes[pic]
        uv = got["uv"] % 1.0
        got["uv"] = np.stack([(x + uv[:, 0] * size) / wide,
                              1 - (y + (1 - uv[:, 1]) * size) / high], 1).astype(np.float32)
        got["index"] = got["index"] + np.uint32(count)
        for k in ("skin_index", "skin_weight"):
            a = np.frombuffer(base64.b64decode(part[k]), dtype=np.uint8)
            a = a.reshape(part["count"], -1)
            a = np.pad(a, ((0, 0), (0, 4 - a.shape[1])))
            got[k] = a + np.uint8(len(joints)) if k == "skin_index" else a
        for k in out:
            out[k].append(got[k])
        joints += part["skin_joints"]
        rests += part["skin_rest"]
        count += part["count"]
    buf = io.BytesIO()
    sheet.save(buf, "JPEG", quality=88)
    mesh = {k: b64(np.concatenate(v)) for k, v in out.items()}
    mesh.update(count=count, skin_joints=joints, skin_rest=rests)
    return mesh, "data:image/jpeg;base64," + base64.b64encode(buf.getvalue()).decode()


def tips(model, fit):
    """Bone ends that are not joints (top of head, fingertips, toes), in the
    forge rest pose, so the head, hands and feet can be turned by dragging."""
    full = skin.complete_fit(fit, {})
    missing = [n for n, _ in skin.HUMANOID if n not in full]
    assert not missing, f"the fit has no position for {missing}; save one from the joint editor"
    xf, pos = skin.straighten(skin.HUMANOID, full, skin.HUMANOID_DOWN, skin.HUMANOID_LEVEL)
    out = {}
    for joint, tip in skin.HUMANOID_TAILS.items():
        if tip in dict(skin.HUMANOID) or tip not in full:
            continue
        lift = np.array(model.rest_world(joint)) - pos[joint]
        p = xf[joint][:3, :3] @ np.array(full[tip]) + xf[joint][:3, 3] + lift
        out[joint] = [round(float(c), 5) for c in p]
    return out


def surface_area(v, tris):
    t = v[tris.reshape(-1, 3)]
    return float(np.linalg.norm(np.cross(t[:, 1] - t[:, 0], t[:, 2] - t[:, 0]),
                                axis=1).sum() / 2)


def ref_payload(spec, area):
    """One --ref: the posed model as a light, untextured ghost mesh, scaled
    so its surface area equals the rig's (area): the same body whatever the
    pose, where its height would blow a crouch or a leap up."""
    key, path = spec.split("=", 1)
    label = None
    if "=" in path:
        path, label = path.split("=", 1)
    clip, frame = key.rsplit(":", 1)
    obj, v = skin.load_mesh(path, 1.0)
    mesh = obj.data
    mesh.calc_loop_triangles()
    tris = np.empty(len(mesh.loop_triangles) * 3, dtype=np.int32)
    mesh.loop_triangles.foreach_get("vertices", tris)
    bpy.data.objects.remove(obj, do_unlink=True)
    v = v * math.sqrt(area / surface_area(v, tris))
    return {"clip": clip, "frame": int(frame),
            "label": label or f"{clip} {frame}",
            "position": b64(v.astype(np.float32)),
            "index": b64(tris.astype(np.uint32)),
            "count": int(len(v))}


def main():
    refs = []
    argv = []
    it = iter(sys.argv[1:])
    ref_scale = 1.0
    for a in it:
        if a == "--ref":
            refs.append(next(it))
        elif a == "--ref-scale":
            ref_scale = float(next(it))
        else:
            argv.append(a)
    sys.argv = [sys.argv[0]] + argv
    actor, out = sys.argv[1], sys.argv[2]
    mod = importlib.import_module(actor)
    bpy.ops.wm.read_factory_settings(use_empty=True)
    data = mod.current()
    rig = mod.rig()
    bpy.ops.wm.read_factory_settings(use_empty=True)
    model, _base = mod.build()
    assert model.skins, f"{actor} has no skinned mesh; the editor needs one"
    s = model.skins[0]
    path = mod.MODEL if os.path.isabs(mod.MODEL) else os.path.join(REPO, mod.MODEL)
    with open(path, "rb") as f:
        model_id = hashlib.sha1(f.read()).hexdigest()[:12]
    sm = s.obj.data
    sm.calc_loop_triangles()
    st = np.empty(len(sm.loop_triangles) * 3, dtype=np.int32)
    sm.loop_triangles.foreach_get("vertices", st)
    rig_area = surface_area(np.asarray(s.rest, dtype=np.float64), st)
    if getattr(mod, "EDIT_PROPS", False):
        mesh, texture = with_props(model.skins)
    else:
        mesh, texture = mesh_payload(s), texture_uri(s)
    payload = {
        "name": mod.NAME, "model_id": model_id, "height": mod.HEIGHT,
        "elevation": forge.CAMERA_ELEVATION_DEG,
        "max_reach": getattr(rig, "max_reach", 0.997),
        "joints": [{"name": n, "parent": model.parent_of[n],
                    "rest": [round(float(c), 5) for c in model.rest_world(n)]}
                   for n in model.joints],
        "tips": tips(model, mod.FIT),
        "mesh": mesh,
        "texture": texture,
        "anim": data,
        "refs": [ref_payload(r, rig_area) for r in refs],
        "ref_scale": ref_scale,
    }
    if "--check" in sys.argv:
        payload["check"] = {}
        for name, c in data["controls"].items():
            c = {k: tuple(v) for k, v in c.items()}
            pose, off = rig.solve(c)
            payload["check"][name] = {j: [round(float(x), 5) for x in p]
                                      for j, (_r, p) in rig.fk(pose, off).items()}
    with open(os.path.join(HERE, "pose_editor.html")) as f:
        page = f.read()
    assert "/*POSE_DATA*/null" in page, "pose_editor.html lost its data slot"
    page = page.replace("/*POSE_DATA*/null", json.dumps(payload, separators=(",", ":")))
    page = page.replace("<title>Pose Editor</title>", f"<title>{mod.NAME} Pose Editor</title>")
    with open(out, "w") as f:
        f.write(page)
    print(f"wrote {out}: {os.path.getsize(out) / 1e6:.1f} MB, "
          f"{payload['mesh']['count']} vertices, {len(data['controls'])} controls, "
          f"{len(data['clips'])} clips")


if __name__ == "__main__":
    main()
