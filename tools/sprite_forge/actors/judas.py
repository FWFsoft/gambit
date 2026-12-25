"""Judas, the Fallen Ronin (docs/design/JUDAS_DOSSIER.md). Body from
art/models/Judas.glb, on the joints Noah placed (Judas.fit.json).

Shape brief: a wide straw hat over a long ragged red-lined cape, white
armour underneath, and two samurai swords sheathed at the left hip. Calm and
upright at rest, the left hand on the hilts; low, wide and loaded when he is
about to cut. The cut itself is a flash: no blade is ever seen but in R. No
great-sword swings, never both blades at once.
"""

import os

import numpy as np
from mathutils import Matrix, Vector

from forge import Model
import _hero as h
import _rig
import anim
import skin

NAME = "Judas"
MODEL = "art/models/Judas.glb"
HEIGHT = 1.95
YAW = 0.0
STYLE = "ink"
RIM = (255, 90, 70)
CELL = (220, 190, 150)
ARMS = [f"{j}_{s}" for j in ("shoulder", "elbow", "wrist", "fingers", "tips")
        for s in "LR"]
# His cape and sleeves hang beside his arms: cloth away from the arm itself
# follows the chest up high and the hips lower down, not the hands.
FLOORS = ((ARMS, 1.15, "hips", 0.085), (ARMS, 1.95, "chest", 0.10))
EDIT_PROPS = True      # the pose editor shows his swords
FIT = skin.load_fit(os.path.join(h.REPO, MODEL))


OWL, DARK = "Owl", "Dark"
SWORD = 0.98           # hilt end to tip, forge units (he is 1.95)
SHEATH = 0.74          # its sheath: the blade's length and a little over
GUARD = 0.26           # how far down the sword the guard sits, of its length
HANG = (16, -14, 0)    # how the sheaths hang: tips back and a little out


MOUTH = (0.20, -0.22, 1.20)     # the sheaths' mouths, at his belt, ahead of the hip
# x, y from the mouth. The Owl blade is outside, so the hand drawing it shows.
SIDE_BY_SIDE = {OWL: (0.085, 0.0), DARK: (0.0, 0.03)}
PALM = 0.085                    # from the wrist to the middle of the fist


def hand(m, side):
    x, y, z = m.rest_world(f"wrist_{side}")
    return (x, y, z - PALM)


def part(m, path, joint, parent, at, size, pivot, turn):
    """A sword or sheath as a rigid part. The files stand upright, hilt or
    mouth up. `pivot` is how far down from the top the joint holds it, of
    its length; `turn` is in degrees about x, y, z."""
    obj, v = skin.load_mesh(os.path.join(h.REPO, path), 1.0)
    v = v - (v.max(0) + v.min(0)) / 2.0
    v[:, 2] += pivot - 0.5
    v = (v * size) @ h._rotation(*turn).T
    m.joint(joint, parent, tuple(float(c) for c in at))
    rest = np.array(m.rest_world(joint))
    m.material(joint, (200, 200, 200))
    m.materials[joint].textured = True
    s = skin.Skin(obj, v + rest, [joint], {joint: rest}, np.ones((len(v), 1)),
                  m.materials[joint].bmat)
    s.obj.name = f"{m.name}_{joint}"
    skin._set_coords(s.obj.data, v + rest)
    m.skins.append(s)


def cut_cloth(body, data_arm):
    """Remove the faces that join his arms to the cape: once the arm moves
    and the cape stays, they stretch into shards."""
    import bmesh
    bm = bmesh.new()
    bm.from_mesh(body.obj.data)
    bm.verts.ensure_lookup_table()
    torn = [f for f in bm.faces
            if max(data_arm[v.index] for v in f.verts)
            - min(data_arm[v.index] for v in f.verts) > 0.45]
    bmesh.ops.delete(bm, geom=torn, context="FACES_ONLY")
    bm.to_mesh(body.obj.data)
    bm.free()
    assert len(body.obj.data.vertices) == len(body.rest)


def build():
    m = Model(NAME)
    body = skin.attach(m, os.path.join(h.REPO, MODEL), HEIGHT, FIT, yaw=YAW,
                       floors=FLOORS, hands=True)
    arm = np.isin(body.idx, [body.joints.index(j) for j in ARMS])
    cut_cloth(body, (body.w * arm).sum(1))
    # Both sheaths on his left hip, the Owl blade outside.
    m.joint("belt", "hips", MOUTH)
    for name, (dx, dy) in SIDE_BY_SIDE.items():
        at = (MOUTH[0] + dx, MOUTH[1] + dy, MOUTH[2])
        key = name.lower()
        part(m, f"art/models/Judas{name}Sheath.glb", f"{key}_sheath", "belt",
             at, SHEATH, 0.0, HANG)
        part(m, f"art/models/Judas{name}Blade.glb", f"{key}_worn", f"{key}_sheath",
             at, SWORD, GUARD, HANG)
        # In the hand: gripped mid-hilt, the blade square to the forearm.
        part(m, f"art/models/Judas{name}Blade.glb", f"{key}_drawn", "wrist_R",
             hand(m, "R"), SWORD, GUARD * 0.5, (-90, 0, 0))
    return m, stand()


WORN = {"owl_drawn": (0, 0, 0, 0), "dark_drawn": (0, 0, 0, 0),
        "owl_worn": (0, 0, 0), "dark_worn": (0, 0, 0)}


def out(pose, blade):
    """The pose with one blade in his right hand and out of its sheath."""
    key = blade.lower()
    return dict(pose, **{f"{key}_drawn": (0, 0, 0), f"{key}_worn": (0, 0, 0, 0)})


def stand():
    """His idle: upright and still, the left hand around the top of a sheath."""
    return dict(rig().solve(standing())[0], **WORN)


def rig():
    return _rig.Rig(joint_table())


# Where things are (actors/_rig.py): +x is his left, -y is ahead.
STAND = {
    "offset": (0.0, 0.0, -0.012),
    "hips": (0, 0, 10), "abdomen": (2, 0, -3), "chest": (1, 0, -4),
    "neck": (4, 0, 0), "head": (3, 0, -3),
    # Set below: around the top of the sheaths.
    "hand_L": (0.24, -0.25, 1.0), "elbow_L": (3.0, 4.0, 1.4),
    "j:belt": (24, 0, -22),
    # Loose at his side.
    "hand_R": (-0.27, -0.04, 1.11), "elbow_R": (-2.0, 4.0, 1.0),
    "wrist_R": (0, 0, 0),
    "foot_L": (0.17, -0.07, 0.169), "footrot_L": (0, 0, 14), "knee_L": (1.0, -5, 0.6),
    "foot_R": (-0.17, 0.06, 0.169), "footrot_R": (0, 0, -18), "knee_R": (-1.2, -5, 0.6),
}


CUP = 0.085      # from the middle of his hand to the middle of what it holds
REACH_SLACK = 0.02   # how far a hand may fall short of its grip


def curl(side, k):
    """His fingers closed k of the way. His palms face in, toward his body."""
    turn = -80.0 * k if side == "R" else 80.0 * k
    return {f"j:fingers_{side}": (0, turn, 0), f"j:tips_{side}": (0, turn, 0)}


def hold(c, side, centre, axis, close=0.75):
    """Close a hand around a stick through `centre`: `axis` is the stick's
    direction from the thumb to the little finger. The stick lies in the
    palm, and the hand carries on from the forearm as far as that allows, so
    the wrist stays natural."""
    c, r = dict(c, **curl(side, close)), rig()
    y = Vector(axis).normalized()
    c[f"wrist_{side}"] = (0, 0, 0)
    c.setdefault(f"hand_{side}", tuple(centre))
    for _ in range(12):
        pose, off = r.solve(c)
        w = r.fk(pose, off)
        fore, wrist = w[f"elbow_{side}"][0], w[f"wrist_{side}"][1]
        reach = wrist - w[f"elbow_{side}"][1]
        z = -(reach - y * reach.dot(y)).normalized()
        x = y.cross(z)
        palm = x if side == "R" else -x
        world = Matrix((x, y, z)).transposed()
        c[f"hand_{side}"] = tuple(Vector(centre) + z * PALM - palm * CUP)
        c[f"wrist_{side}"] = _rig._deg(fore.transposed() @ world)
    pose, off = r.solve(c)
    miss = (r.fk(pose, off)[f"wrist_{side}"][1] - Vector(c[f"hand_{side}"])).length
    assert miss < REACH_SLACK, f"his {side} hand falls {miss:.3f} short of its grip"
    return c


def rest_hand(c):
    """His left hand closed around the top of the front sheath."""
    mouth, up = sheath_line(c, OWL)
    return hold(c, "L", mouth - up * 0.07, -up)


def sheath_line(c, sword):
    """Where a worn sword's mouth is for control c, and the way its hilt
    points."""
    r = rig()
    turn, at = r.fk({n: c[n] for n in _rig.SPINE}, c["offset"])["hips"]
    mouth = at + turn @ (Vector(MOUTH) - r.rest["hips"])
    turn = turn @ _rig._mat(c.get("j:belt", (0, 0, 0)))
    dx, dy = SIDE_BY_SIDE[sword]
    up = Vector(h._rotation(*HANG) @ np.array((0, 0, 1.0)))
    return mouth + turn @ Vector((dx, dy, 0)), (turn @ up).normalized()


STANDING = None


def standing():
    """STAND with its hands set."""
    global STANDING
    if STANDING is None:
        STANDING = dict(rest_hand(STAND), **curl("R", 0.35))
    return STANDING


def key(base, blade=None, point=None, edge=(0, 0, -1), grip=None, **changes):
    """A control made from another. `grip` closes his right hand on that worn
    sword's hilt and his left around the top of its sheath. `blade` is the
    sword in his right hand, `point` where its tip points and `edge` which way
    it cuts: the wrist is turned to match."""
    c = dict(base, **changes)
    r = rig()
    if grip:
        mouth, up = sheath_line(c, grip)
        c = hold(c, "R", mouth + up * SWORD * GUARD * 0.52, up)
        c = hold(c, "L", mouth - up * 0.06, -up)
    if blade:
        pose, off = r.solve(c)
        fore = r.fk(pose, off)["elbow_R"][0]
        y = -Vector(point).normalized()
        x = -Vector(edge)
        x = (x - y * x.dot(y)).normalized()
        world = Matrix((x, y, x.cross(y))).transposed()
        c["wrist_R"] = _rig._deg(fore.transposed() @ world)
    for sword in (OWL, DARK):
        n, shown = sword.lower(), sword == blade
        c[f"j:{n}_drawn"] = (0, 0, 0, 1.0 if shown else 0.0)
        c[f"j:{n}_worn"] = (0, 0, 0, 0.0 if shown else 1.0)
    return c


# ---- the draw, one key at a time --------------------------------------------
# Noah, Dec 25, 2026: the blade is never seen. A loaded stance, a flash, and
# it is already back in the sheath. His fist stays on the hilt throughout;
# the game draws the cut as light. Only R shows a blade.

def coil(blade=OWL):
    """Loaded: low and wide, weight on the back leg, turned into the swords
    with the sheaths levelled behind him. Held while a technique charges."""
    return key(standing(), grip=blade,
               offset=(0.02, 0.10, -0.25),
               hips=(14, 0, 34), abdomen=(12, -2, 8), chest=(8, -4, 10),
               neck=(-6, 3, -18), head=(-8, 3, -28),
               elbow_L=(3.0, 4.0, 1.6), elbow_R=(-3.6, -3.0, 1.6),
               foot_R=(-0.20, -0.36, 0.169), footrot_R=(0, 0, -4), knee_R=(-1.4, -5, 0.8),
               foot_L=(0.30, 0.40, 0.19), footrot_L=(8, 0, 48), knee_L=(4.0, -3.0, 0.6),
               **{"j:belt": (48, 0, -34)})


def draw_keys(blade=OWL):
    load = coil(blade)
    # The burst: everything over the front knee, back leg driven straight.
    burst = key(load, grip=blade,
                offset=(-0.04, -0.24, -0.31),
                hips=(26, 0, 12), abdomen=(12, -2, 2), chest=(6, -3, 2),
                neck=(-12, 2, -4), head=(-14, 3, -8),
                elbow_L=(3.5, 3.5, 1.2),
                foot_R=(-0.18, -0.52, 0.169), footrot_R=(0, 0, 0),
                foot_L=(0.26, 0.46, 0.24), footrot_L=(28, 0, 30), knee_L=(1.5, -5, 0.2),
                **{"j:belt": (44, 0, -30)})
    # The click: still low, head bowed under the hat, the enemy forgotten.
    click = key(burst, grip=blade,
                offset=(-0.02, -0.14, -0.22),
                hips=(18, 0, 18), abdomen=(9, -2, 4), chest=(5, -3, 4),
                neck=(5, 2, -8), head=(11, 3, -12),
                **{"j:belt": (40, 0, -32)})
    return {"coil": load, "burst": burst, "click": click}


def take(name):
    import json
    with open(os.path.join(h.REPO, f"art/models/mocap/Judas_{name}.json")) as f:
        return json.load(f)["frames"]


def animation():
    """The starting point: every key placed by hand (draw_keys), as data the
    pose editor can open."""
    b = anim.Builder()
    still = (0, 0, 0)
    rest = key(standing())
    b.control(rest, "standing")
    breath = key(rest_hand(dict(rest, offset=(0.0, 0.0, -0.004), abdomen=(1, 0, -3),
                                chest=(-1, 0, -4), head=(4, 0, -3))))
    b.clip("idle", 12, 6, True, 0.0, [
        (0, rest, "smooth", still), (6, breath, "smooth", still),
        (12, rest, "smooth", still)])
    k = draw_keys(OWL)
    b.clip("draw", 8, 16, False, 0.0, [
        (0, k["coil"], "smooth", still), (1, k["burst"], "linear", still),
        (3, k["burst"], "linear", still), (5, k["click"], "smooth", still),
        (7, k["click"], "smooth", still)])
    return b.data()


def current():
    """What a human saved from the pose editor, else the starting point."""
    data = anim.load(os.path.join(h.REPO, MODEL)) or animation()
    anim.check(data)
    return data


def clips():
    return anim.bake(current(), rig(), dict(WORN))


_TABLE = None


def joint_table():
    """The humanoid joints and their rest positions, for mixamo.py."""
    global _TABLE
    if _TABLE is None:
        import bpy
        data = skin.prepare(os.path.join(h.REPO, MODEL), HEIGHT, FIT, yaw=YAW,
                            floors=FLOORS, hands=True, log=lambda *a: None)
        bpy.data.objects.remove(data["obj"], do_unlink=True)
        _TABLE = [(n, p, tuple(float(c) for c in data["rest_pos"][n]))
                  for n, p in skin.HUMANOID_HANDS]
    return _TABLE


def pose_of(name):
    """A named control solved into a pose and offset (for previews)."""
    c = draw_keys()[name] if name in draw_keys() else key(standing())
    pose, off = rig().solve(c)
    return dict(WORN, **pose), off
