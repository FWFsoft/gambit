#!/usr/bin/env python3
"""Export a hero for live 3D drawing in the client (src/LiveHero.cpp).

    tools/sprite_forge/.venv/bin/python tools/sprite_forge/live_export.py Wade
    tools/sprite_forge/.venv/bin/python tools/sprite_forge/live_export.py Wade --from rigs/Wade.json

Reads the rig bench's export (rig_editor.py: the Meshy body, its weights on
our Mixamo skeleton, the fit and the Mixamo clips), does the same maths as
the look lab (docs/design/TOON_LINES.md; the lab is the rig bench's
"straighten" and "rebuild" ported to three.js), and writes:

    assets/live/<Name>.live   mesh, skeleton and clips, little endian
    assets/live/<Name>.png    the Meshy texture

Everything that costs time is done here, once: the rest pose, the two normal
sets (smooth for lighting, smoother for the ASW inverse hull), the line weight
per vertex, and every clip frame as one quaternion per joint. The client only
skins and draws.

Format (version 1), all little endian:
    char[4] "GLIV", u32 version
    u32 corners, u32 indices, u32 joints, u32 clips, f32 height
    corners x: f32 pos[3], f32 shade normal[3], f32 hull normal[3], f32 uv[2],
               f32 line weight, u8 joint[4], f32 weight[4]
    indices x u32
    joints  x: i32 parent (-1 for the root), f32 rest position[3] (model space)
    clips   x: u8 name length, name bytes, f32 fps, u32 frames,
               frames x (f32 root height, f32 root quat[4] xyzw,
                         joints x f32 quat[4] xyzw)
Space: z up, metres, feet on z = 0, the hero facing -y (toward the camera of
the forge, which looks from -y down 30 degrees).
"""
import argparse
import base64
import io
import json
import os
import re
import struct
import subprocess
import sys
import tempfile

import numpy as np
from PIL import Image

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.abspath(os.path.join(HERE, "..", ".."))
VERSION = 1

# Smoothing passes over the vertex neighbours: a little for the light, a lot
# for the hull, so the line stays in one piece where the light normals split
# (ASW slides 57-61).
SHADE_PASSES = 3
HULL_PASSES = 24


def dec(b64, dtype):
    return np.frombuffer(base64.b64decode(b64), dtype=dtype)


def unit(v):
    n = np.linalg.norm(v, axis=-1, keepdims=True)
    return v / np.where(n < 1e-12, 1.0, n)


def from_unit_vectors(a, b):
    """The rotation matrix taking unit vector a onto b (three.js
    Quaternion.setFromUnitVectors)."""
    r = float(np.dot(a, b)) + 1.0
    if r < 1e-6:
        if abs(a[0]) > abs(a[2]):
            q = np.array([-a[1], a[0], 0.0, 0.0])
        else:
            q = np.array([0.0, -a[2], a[1], 0.0])
    else:
        c = np.cross(a, b)
        q = np.array([c[0], c[1], c[2], r])
    q /= np.linalg.norm(q)
    return quat_matrix(q)


def quat_matrix(q):
    x, y, z, w = q
    return np.array([
        [1 - 2 * (y * y + z * z), 2 * (x * y - z * w), 2 * (x * z + y * w)],
        [2 * (x * y + z * w), 1 - 2 * (x * x + z * z), 2 * (y * z - x * w)],
        [2 * (x * z - y * w), 2 * (y * z + x * w), 1 - 2 * (x * x + y * y)],
    ])


def rot_z(deg):
    t = np.radians(deg)
    c, s = np.cos(t), np.sin(t)
    return np.array([[c, -s, 0.0], [s, c, 0.0], [0.0, 0.0, 1.0]])


def euler_zyx_quats(deg):
    """Euler angles in degrees, (..., 3) as x, y, z, in three.js order "ZYX"
    (the matrix is Rz Ry Rx) to quaternions (..., 4) xyzw."""
    h = np.radians(deg) / 2.0
    c1, c2, c3 = np.cos(h[..., 0]), np.cos(h[..., 1]), np.cos(h[..., 2])
    s1, s2, s3 = np.sin(h[..., 0]), np.sin(h[..., 1]), np.sin(h[..., 2])
    return np.stack([
        s1 * c2 * c3 - c1 * s2 * s3,
        c1 * s2 * c3 + s1 * c2 * s3,
        c1 * c2 * s3 - s1 * s2 * c3,
        c1 * c2 * c3 + s1 * s2 * s3,
    ], axis=-1)


def module_name(actor):
    """The forge module for an actor: VenoxaridGrunt -> venoxarid_grunt,
    MILES -> miles."""
    return re.sub(r"(?<=[a-z0-9])(?=[A-Z])", "_", actor).lower()


def bench_json(actor, given):
    if given:
        with open(given) as f:
            return json.load(f)
    out = tempfile.mkdtemp(prefix="live_export_")
    py = os.path.join(HERE, ".venv", "bin", "python")
    # Actor modules are lower case (actors/wade.py); the bench names its
    # output after the actor's own name.
    r = subprocess.run([py, "rig_editor.py", module_name(actor), out], cwd=HERE,
                       capture_output=True, text=True)
    if r.returncode != 0:
        sys.exit(f"rig_editor.py {actor} failed:\n{r.stdout}\n{r.stderr}")
    made = [n for n in os.listdir(out) if n.endswith(".json")]
    assert len(made) == 1, made
    with open(os.path.join(out, made[0])) as f:
        return json.load(f)


def rest_pose(P):
    """rig_editor.html straighten + rebuild: each joint's rest transform, the
    body in rest pose with its feet on z = 0, and every joint's rest
    position."""
    full = {k: np.array(v, float) for k, v in P["fit"].items()}
    rot, rpos, xf = {}, {}, {}
    level = set(P["level"])
    Z = np.array([0.0, 0.0, -1.0])
    for name, parent in P["skeleton"]:
        p = full[name]
        if parent is None:
            rp = np.eye(3)
            nw = p.copy()
        else:
            rp = rot[parent]
            nw = rpos[parent] + rp @ (p - full[parent])
        r = rp
        down = P["down"].get(name)
        if down:
            d = rp @ (full[down] - p)
            if np.linalg.norm(d) > 1e-6:
                r = from_unit_vectors(d / np.linalg.norm(d), Z) @ rp
        if name in level:
            out = (P.get("flare") or {}).get(name, 0)
            r = rot_z(-out if name.endswith("_L") else out)
        rot[name], rpos[name] = r, nw
        m = np.eye(4)
        m[:3, :3] = r
        m[:3, 3] = nw - r @ p
        xf[name] = m
    names = [s[0] for s in P["skeleton"]]

    b = P["body"]
    n = b["verts"]
    pos0 = dec(b["position"], np.float32).reshape(n, 3).astype(float)
    wi = dec(P["forge_weights"]["idx"], np.uint8).reshape(n, 4)
    ww = dec(P["forge_weights"]["w"], np.float32).reshape(n, 4).astype(float)
    mats = np.stack([xf[k] for k in names])  # (bones, 4, 4)
    h = np.concatenate([pos0, np.ones((n, 1))], axis=1)
    rest = np.zeros((n, 3))
    for k in range(4):
        m = mats[wi[:, k]]
        rest += ww[:, k:k + 1] * np.einsum("nij,nj->ni", m, h)[:, :3]
    minz = rest[:, 2].min()
    rest[:, 2] -= minz

    rest_pos = {k: np.array([rpos[k][0], rpos[k][1], rpos[k][2] - minz]) for k in names}
    by_name = {j["name"]: j for j in P["joints"]}
    jr = {}
    for j in P["joints"]:
        if j["name"] in rest_pos:
            jr[j["name"]] = rest_pos[j["name"]]
        elif j["parent"] and j["parent"] in jr:
            pr = np.array(by_name[j["parent"]]["rest"])
            jr[j["name"]] = jr[j["parent"]] + np.array(j["rest"]) - pr
        else:
            jr[j["name"]] = np.array(j["rest"], float)
    return names, rest, wi, ww, jr


def neighbours(cv, index, n):
    tri = cv[index].reshape(-1, 3)
    e = np.concatenate([tri[:, [0, 1]], tri[:, [1, 2]], tri[:, [2, 0]]])
    e = np.concatenate([e, e[:, ::-1]])
    e = np.unique(e, axis=0)
    return e[:, 0], e[:, 1]


def smooth(normals, src, dst, passes):
    a = normals.copy()
    for _ in range(passes):
        acc = a.copy()
        np.add.at(acc, src, a[dst])
        a = unit(acc)
    return a


def line_weights(names, wi, ww):
    """Line width per vertex from its bones (ASW slides 49-51): thin on the
    head, hands and feet, full on the big volumes. Stands in for painted
    vertex colour."""
    def w(n):
        if re.match(r"^(head|neck)$", n):
            return 0.32
        if re.match(r"^(wrist|thumb|index|middle|ring|pinky)", n):
            return 0.3
        if re.match(r"^(ankle|ball)", n):
            return 0.4
        if re.match(r"^(elbow|knee)", n):
            return 0.5
        return 0.6
    bw = np.array([w(n) for n in names])
    return (ww * bw[wi]).sum(axis=1)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("actor")
    ap.add_argument("--from", dest="given", help="a rig bench JSON to use instead of running rig_editor.py")
    ap.add_argument("--out", default=os.path.join(ROOT, "assets", "live"))
    a = ap.parse_args()

    P = bench_json(a.actor, a.given)
    names, rest, wi, ww, jr = rest_pose(P)
    joint_index = {j["name"]: i for i, j in enumerate(P["joints"])}
    body_to_model = np.array([joint_index[k] for k in names])

    b = P["body"]
    n = b["verts"]
    cv = dec(b["corner_vert"], np.uint32).astype(np.int64)
    uv = dec(b["uv"], np.float32).reshape(-1, 2)
    index = dec(b["index"], np.uint32)
    assert len(uv) == len(cv), (len(uv), len(cv))
    assert index.max() < len(cv)

    # Face normals summed onto the vertices (area weighted), then smoothed.
    tri = cv[index].reshape(-1, 3)
    fa = rest[tri[:, 1]] - rest[tri[:, 0]]
    fb = rest[tri[:, 2]] - rest[tri[:, 0]]
    fn = np.cross(fa, fb)
    raw = np.zeros((n, 3))
    for k in range(3):
        np.add.at(raw, tri[:, k], fn)
    raw = unit(raw)
    src, dst = neighbours(cv, index, n)
    shade = smooth(raw, src, dst, SHADE_PASSES)
    hull = smooth(raw, src, dst, HULL_PASSES)
    lw = line_weights(names, wi, ww)
    height = float(rest[:, 2].max())

    os.makedirs(a.out, exist_ok=True)
    path = os.path.join(a.out, f"{a.actor}.live")
    J = len(P["joints"])
    with open(path, "wb") as f:
        f.write(b"GLIV")
        f.write(struct.pack("<I", VERSION))
        f.write(struct.pack("<IIIIf", len(cv), len(index), J, len(P["clips"]), height))
        corners = np.zeros(len(cv), dtype=[
            ("pos", "<f4", 3), ("shade", "<f4", 3), ("hull", "<f4", 3), ("uv", "<f4", 2),
            ("line", "<f4"), ("joint", "u1", 4), ("weight", "<f4", 4)])
        corners["pos"] = rest[cv]
        corners["shade"] = shade[cv]
        corners["hull"] = hull[cv]
        corners["uv"] = uv
        corners["line"] = lw[cv]
        corners["joint"] = body_to_model[wi[cv]]
        corners["weight"] = ww[cv]
        f.write(corners.tobytes())
        f.write(index.astype("<u4").tobytes())
        for j in P["joints"]:
            parent = joint_index[j["parent"]] if j["parent"] else -1
            f.write(struct.pack("<i3f", parent, *jr[j["name"]]))
        for c in P["clips"]:
            name = c["name"].encode()
            f.write(struct.pack("<B", len(name)) + name)
            f.write(struct.pack("<fI", float(c["fps"]), c["frames"]))
            rot = np.array(c["rot"], float).reshape(c["frames"], J, 3)
            quats = euler_zyx_quats(rot).astype("<f4")
            root = np.array(c["root"], float).reshape(c["frames"], 6)
            root_q = euler_zyx_quats(root[:, 3:6]).astype("<f4")
            for fi in range(c["frames"]):
                f.write(struct.pack("<f", root[fi, 2]))
                f.write(root_q[fi].tobytes())
                f.write(quats[fi].tobytes())

    tex = P["texture"].split(",", 1)[1]
    Image.open(io.BytesIO(base64.b64decode(tex))).convert("RGB").save(
        os.path.join(a.out, f"{a.actor}.png"))
    print(f"{path}: {len(cv)} corners, {len(index) // 3} triangles, {J} joints, "
          f"{len(P['clips'])} clips ({', '.join(c['name'] for c in P['clips'])}), "
          f"height {height:.2f} m, {os.path.getsize(path) / 1e6:.1f} MB")


if __name__ == "__main__":
    main()
