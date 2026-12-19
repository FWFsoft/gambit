#!/usr/bin/env python3
"""Generate an instance map from its authored layout: assets/maps/instance0.tmx.

Reads tools/maps/instance0_layout.py (rooms, corridors, pillars, doors,
packs; the same source tools/maps/plan_instance.py renders for review) and
writes a normal Tiled map the server hosts with --instance. Design notes:
docs/design/INSTANCE_0.md and docs/design/INSTANCE_0_PLAN.md.

What goes in the map:
  - Floor where the layout has rooms and corridors; everything else is
    blocked wall (raised cliff tiles a few tiles deep, then nothing drawn).
  - Pillars: blocked and raised. They stop bodies and line of sight.
  - The ship at the crash room, four player spawns beside it.
  - One enemy spawn per mob, with properties: mob (the layout's key),
    pack (the pack's index), pull (the planned route's pull, 0 = off the
    route), forces, and gate (the door a pylon holds shut, -1 = none).
  - Doors: collision boxes of type "door<n>", solid until every spawn of
    gate n is dead (the server opens them).
  - Map properties: instance name, forces_required, and the finish disc
    (finish_x, finish_y, finish_r): reaching it with the doors open ends
    the run.

--segments picks which segments are built (default 1,2,3: the whole
instance, which is what assets/maps/instance0.tmx holds; 1 is the yard).
Rooms and corridors of other segments are left out; a door that would
lead into them is left as wall.

Usage:
  python3 tools/maps/generate_instance.py [--segments 1,2,3] [--out assets/maps/instance0.tmx]
"""

import argparse
import math
import sys
from pathlib import Path

import numpy as np

sys.path.insert(0, str(Path(__file__).resolve().parent))
import generate_planet as P  # noqa: E402  (tile size, materials, tmx helpers)
import instance0_layout as L  # noqa: E402
import instance0_dress as D  # noqa: E402

REPO = Path(__file__).resolve().parents[2]
MAPS = REPO / "assets" / "maps"
M = L.METRE_PX
WALL_TILES = 4           # raised wall band drawn around the floor
WALL_LIFT = 5            # levels above the floor (a wall reads as a wall)
PILLAR_LIFT = 7

# Which rooms and corridors belong to which segment (the layout's names).
SEGMENT_ROOMS = {
    1: ["crash", "yard_w", "yard_c", "yard_e", "yard_n", "yard_s", "yard_sw",
        "yard_nw", "boss1"],
    2: ["pen_ne", "pen_s", "pen_nw", "boss2"],
    3: ["gate", "court", "boss3"],
}
SEGMENT_CORRIDORS = {
    1: ["entry", "den"],
    2: ["walk1", "pens", "pen_ne", "pen_s", "pen_nw"],
    3: ["walk2", "gate_exit", "fork_n", "fork_s", "altar"],
}
# The room each build's run ends in: where the finish disc is.
SEGMENT_FINISH = {1: "boss1", 2: "boss2", 3: "boss3"}
# Doors and the gate groups that open them (index = door number). The last
# boss holds no door (gate -1): the run finishes in its room.
DOOR_GATE = {"pylons": 0, "boss1": 1, "boss2": 2, "colossus": 3, "boss3": -1}
# The segment each door leads into: a door into a segment that is not built
# stays wall.
DOOR_LEADS_TO = {"pylons": 1, "boss1": 2, "boss2": 3, "colossus": 3}
# The mob that holds a door shut, other than pylons and bosses.
GATE_MOBS = {"colossus": "colossus"}
# Bosses on the map: layout key -> mob. Only the Iron Juggernaut has a
# script (src/EnemyBoss.cpp); the others fight in melee for now.
BOSS_MOBS = {"boss1": "iron_juggernaut", "boss2": "brood_overlord",
             "boss3": "altar_fiend"}


def segment_of(pack_id):
    return int(pack_id.split("-")[0])


def build(segments):
    rooms = [L.ROOMS[n] for s in segments for n in SEGMENT_ROOMS[s]]
    corridors = [L.CORRIDORS[n] for s in segments for n in SEGMENT_CORRIDORS[s]]
    # Bounds in metres, with room for the wall band.
    pad = WALL_TILES * 1.0 + 6.0
    xs = [x - r for x, _, r in rooms] + [x + r for x, _, r in rooms]
    ys = [y - r for _, y, r in rooms] + [y + r for _, y, r in rooms]
    for pts, width in corridors:
        xs += [p[0] for p in pts]
        ys += [p[1] for p in pts]
    x0, x1 = min(xs) - pad, max(xs) + pad
    y0, y1 = min(ys) - pad, max(ys) + pad
    # The layout's centre goes to the map's centre (world 0, 0); a diamond
    # of N tiles holds a box when |x|/32 + |y|/16 < N everywhere in it.
    cx_m, cy_m = (x0 + x1) / 2, (y0 + y1) / 2
    half_w, half_h = (x1 - x0) / 2 * M, (y1 - y0) / 2 * M
    size = int(math.ceil((half_w / P.HALF_W + half_h / P.QUARTER_H))) + 8
    size += size % 2
    g = P.Grid(size)

    def to_world(xm, ym):
        return (xm - cx_m) * M, (ym - cy_m) * M

    # Each tile's centre in layout metres.
    gx = g.wx / M + cx_m
    gy = g.wy / M + cy_m
    floor = np.zeros((size, size), bool)
    for x, y, r in rooms:
        floor |= np.hypot(gx - x, gy - y) <= r
    for pts, width in corridors:
        for (ax, ay), (bx, by) in zip(pts, pts[1:]):
            dx, dy = bx - ax, by - ay
            t = np.clip(((gx - ax) * dx + (gy - ay) * dy) / (dx * dx + dy * dy), 0, 1)
            floor |= np.hypot(gx - (ax + t * dx), gy - (ay + t * dy)) <= width / 2
    pillar = np.zeros_like(floor)
    for x, y, r in L.PILLARS:
        pillar |= np.hypot(gx - x, gy - y) <= r
    walkable = floor & ~pillar
    wall = ~walkable
    ring = walkable.copy()
    for _ in range(WALL_TILES):
        ring = P.dilate(ring)
    near = ring & wall

    mat = np.full((size, size), P.MAT["street"], dtype=np.int64)
    crash_x, crash_y, crash_r = L.ROOMS["crash"]
    mat[np.hypot(gx - crash_x, gy - crash_y) <= crash_r] = P.MAT["ash"]
    for name in ("entry", "den"):
        pts, width = L.CORRIDORS[name]
        for (ax, ay), (bx, by) in zip(pts, pts[1:]):
            dx, dy = bx - ax, by - ay
            t = np.clip(((gx - ax) * dx + (gy - ay) * dy) / (dx * dx + dy * dy), 0, 1)
            mat[np.hypot(gx - (ax + t * dx), gy - (ay + t * dy)) <= width / 2] = P.MAT["path"]
    for key in (k for s in segments for k in SEGMENT_ROOMS[s]):
        if key.startswith("boss"):
            x, y, r = L.ROOMS[key]
            mat[np.hypot(gx - x, gy - y) <= r] = P.MAT["pad"]
    mat[wall] = P.MAT["cliff"]

    level = np.full((size, size), P.BASE_LEVEL, dtype=np.int64)
    level[near] = P.BASE_LEVEL + WALL_LIFT
    level[pillar] = P.BASE_LEVEL + PILLAR_LIFT

    # Where a spawn may stand: open floor a little way in from every wall
    # and pillar (two tiles, about a metre), so nothing stands in a wall.
    blocked_or_edge = ~walkable
    for _ in range(2):
        blocked_or_edge = P.dilate(blocked_or_edge)
    inner = walkable & ~blocked_or_edge
    w = dict(g=g, size=size, floor=walkable, wall=wall, near=near, mat=mat,
             level=level, to_world=to_world, segments=segments, inner=inner,
             gx=gx, gy=gy)
    # The look (docs/design/INSTANCE0_NARRATIVE.md): each segment's floor,
    # palette and height. Never the walkable floor or anything that plays.
    D.floor_and_height(w, P.MAT)
    return w


def snap(w, mx, my):
    """(mx, my) in metres, moved to the nearest open floor if it is in or
    against a wall (the layout's mob rings can poke past a room's edge)."""
    gx, gy, inner = w["gx"], w["gy"], w["inner"]
    d = np.hypot(gx - mx, gy - my)
    here = np.unravel_index(np.argmin(d), d.shape)
    if inner[here]:
        return mx, my, False
    d = np.where(inner, d, np.inf)
    best = np.unravel_index(np.argmin(d), d.shape)
    return float(gx[best]), float(gy[best]), True


def write(w, path):
    g, size = w["g"], w["size"]
    cy = g.cy
    to_world = w["to_world"]
    n_ground = len(P.MATERIALS) * P.VARIANTS
    data_gid = n_ground + 1
    rng = np.random.default_rng(7)
    roll = rng.random((size, size))
    variant = np.where(roll < 0.5, 0, np.where(roll < 0.85, 1, np.where(roll < 0.95, 2, 3)))
    ground = w["mat"] * P.VARIANTS + variant + 1
    ground[w["wall"] & ~w["near"]] = 0          # past the wall band: nothing drawn
    height = np.where(ground > 0, data_gid + w["level"], 0)
    blocked = np.where(w["wall"], data_gid + 32, 0)
    zeros = np.zeros((size, size), dtype=np.int64)

    groups = {}
    next_id = [1]

    def add(layer, xml):
        groups.setdefault(layer, []).append(xml)
        next_id[0] += 1

    sx, sy = to_world(*L.ROOMS["crash"][:2])
    add("Ship", P.point_object(next_id[0], "The Ship", sx, sy, cy))
    for name, typ, x, y, wdt, hgt in P.ship_collision_from_arena(cy):
        add("Collision", f'    <object id="{next_id[0]}" name="{name}" type="{typ}" '
                         f'x="{x + sx:.1f}" y="{y + sy + cy:.1f}" '
                         f'width="{wdt:g}" height="{hgt:g}" />')
    for i in range(4):
        # East of the ship, toward the yard.
        add("PlayerSpawns", P.point_object(next_id[0], f"Spawn_{i + 1}",
                                           sx + 520 + (i % 2) * 90,
                                           sy - 90 + i * 60, cy))

    # Doors: a box across the corridor, solid until its gate group is dead.
    built = set(w["segments"])
    for door in L.DOORS:
        n = DOOR_GATE[door["opens_on"]]
        if DOOR_LEADS_TO[door["opens_on"]] not in built:  # stays wall
            continue
        dx, dy = to_world(door["x"], door["y"])
        half_w, half_h = 1.2 * M, 7.0 * M
        add("Collision", f'    <object id="{next_id[0]}" name="{door["name"]}" type="door{n}" '
                         f'x="{dx - half_w:.1f}" y="{dy - half_h + cy:.1f}" '
                         f'width="{2 * half_w:.0f}" height="{2 * half_h:.0f}" />')

    moved = []

    placed = {}  # spawn name -> where it landed, in metres (set pieces)

    def spot(label, mx, my):
        sx_m, sy_m, was = snap(w, mx, my)
        if was:
            moved.append(f"{label} ({mx:.1f}, {my:.1f}) -> ({sx_m:.1f}, {sy_m:.1f})")
        placed[label] = (sx_m, sy_m)
        return to_world(sx_m, sy_m)

    pull_of = {}
    for index, pack in enumerate(L.PACKS):
        if segment_of(pack["id"]) not in built:
            continue
        pull = pack["pull"] or 0
        for k, (mob, mx, my) in enumerate(L.mob_spots(pack)):
            wx, wy = spot(f"{pack['id']} {mob}", mx, my)
            add("EnemySpawns", P.point_object(next_id[0], f"P{pack['id']}_{mob}_{k + 1}",
                                              wx, wy, cy, [
                ("enemy_type", "string", "venoxarid_grunt"),
                ("mob", "string", mob), ("pack", "int", str(index)),
                ("pull", "int", str(pull)),
                ("forces", "int", str(L.MOBS[mob]["forces"])),
                ("gate", "int", str(DOOR_GATE[GATE_MOBS[mob]] if mob in GATE_MOBS else -1))]))
        if "pylon" in pack:
            wx, wy = spot(f"{pack['id']} pylon", *pack["pylon"])
            add("EnemySpawns", P.point_object(next_id[0], f"P{pack['id']}_pylon",
                                              wx, wy, cy, [
                ("enemy_type", "string", "venoxarid_grunt"),
                ("mob", "string", "pylon"), ("pack", "int", str(index)),
                ("pull", "int", str(pull)), ("forces", "int", "0"),
                ("gate", "int", "0")]))
        # The Colossus's Conduit Pylons: on a 9 m ring around it, inside its
        # room (the plan draws them at 14 m; that put one past the room's
        # edge, out of the fight). Gate -1: the Colossus holds the door.
        for k in range(pack.get("conduits", 0)):
            ang = math.pi / 4 + k * math.pi / 2
            wx, wy = spot(f"{pack['id']} conduit {k + 1}",
                          pack["x"] + math.cos(ang) * 9,
                          pack["y"] + math.sin(ang) * 9)
            add("EnemySpawns", P.point_object(next_id[0], f"P{pack['id']}_conduit_{k + 1}",
                                              wx, wy, cy, [
                ("enemy_type", "string", "venoxarid_grunt"),
                ("mob", "string", "conduit"), ("pack", "int", str(index)),
                ("pull", "int", str(pull)), ("forces", "int", "0"),
                ("gate", "int", "-1")]))
        # Eggs (Hatchlings asleep): on an 8 m ring around the pack, as the
        # plan draws them. They hatch when stepped on or when the pack is
        # pulled; no forces.
        for k in range(pack.get("eggs", 0)):
            ang = 2 * math.pi * k / pack["eggs"] + 0.4
            wx, wy = spot(f"{pack['id']} egg {k + 1}",
                          pack["x"] + math.cos(ang) * 8,
                          pack["y"] + math.sin(ang) * 8)
            add("EnemySpawns", P.point_object(next_id[0], f"P{pack['id']}_egg_{k + 1}",
                                              wx, wy, cy, [
                ("enemy_type", "string", "venoxarid_grunt"),
                ("mob", "string", "hatchling"), ("pack", "int", str(index)),
                ("pull", "int", str(pull)), ("forces", "int", "0"),
                ("gate", "int", "-1")]))
        pull_of[pack["id"]] = pull

    # Bosses (key -> the mob key it plays as). Each holds its segment's exit
    # door (gate group = DOOR_GATE; the last holds none) and is pulled on
    # its planned pull, after that pull's trash.
    boss_pull = {key: pull for pull, key in L.BOSS_PULLS.items()}
    for b, boss in enumerate(L.BOSSES):
        mob = BOSS_MOBS.get(boss["key"])
        seg = int(boss["key"][-1])
        if mob is None or seg not in built:
            continue
        wx, wy = spot(boss["key"], boss["x"], boss["y"])
        add("EnemySpawns", P.point_object(next_id[0], f"B{seg}_{mob}", wx, wy, cy, [
            ("enemy_type", "string", "venoxarid_grunt"),
            ("mob", "string", mob), ("pack", "int", str(len(L.PACKS) + b)),
            ("pull", "int", str(boss_pull[boss["key"]])),
            ("forces", "int", "0"),
            ("gate", "int", str(DOOR_GATE[boss["key"]]))]))

    # Set pieces and light sources (looks only: the Props layer), after
    # every spawn so their object ids stay as they were.
    for kind, mx, my, props in D.set_pieces(w, lambda x, y: snap(w, x, y),
                                            lambda key: placed[key]):
        px, py = to_world(mx, my)
        fields = [("variant", "int", str(props.get("variant", 0)))]
        for key in ("scale", "width", "depth", "tall"):
            if key in props:
                fields.append((key, "float", f"{props[key]:g}"))
        add("Props", P.point_object(next_id[0], kind, px, py, cy, fields)
            .replace(f'name="{kind}"', f'name="{kind}" type="{kind}"', 1))

    finish = L.ROOMS[SEGMENT_FINISH[max(built)]]
    fx, fy = to_world(finish[0], finish[1])
    required = L.FORCES_REQUIRED

    # The way out of a won run (docs/design/DECISIONS.md, "Dungeon exit"):
    # 16 m inside the last room on the side the crew came in by, clear of
    # the altar. Added after every other object so their ids stay as they were.
    ex, ey = to_world(finish[0] - 16.0, finish[1])
    add("Exits", P.point_object(next_id[0], "run_exit", ex, ey, cy))
    # Named points the server looks for (the reveal of Boss 1): only when the
    # door they sit beside is on the map. Added last, so no id above moves.
    for marker in L.MARKERS:
        if DOOR_LEADS_TO["pylons"] in built:
            mx_, my_ = to_world(marker["x"], marker["y"])
            add("Exits", P.point_object(next_id[0], marker["name"], mx_, my_, cy))

    order = ["Ship", "PlayerSpawns", "EnemySpawns", "Collision", "Props",
             "Exits"]
    xml_groups = []
    layer_id = 6
    for name in order:
        xml_groups.append(f'  <objectgroup id="{layer_id}" name="{name}">\n' +
                          "\n".join(groups.get(name, [])) + "\n  </objectgroup>")
        layer_id += 1

    def layer(lid, name, values, visible=True):
        vis = "" if visible else ' visible="0"'
        return (f'  <layer id="{lid}" name="{name}" width="{size}" height="{size}"{vis}>\n'
                f'    <data encoding="base64" compression="zlib">\n'
                f'{P.encode_layer(values)}\n    </data>\n  </layer>')

    segs = ",".join(str(s) for s in sorted(built))
    tmx = f'''<?xml version="1.0" encoding="UTF-8"?>
<map version="1.10" tiledversion="1.10.2" orientation="isometric" renderorder="right-down" width="{size}" height="{size}" tilewidth="{P.TILE}" tileheight="{P.TILE}" infinite="0" nextlayerid="{layer_id}" nextobjectid="{next_id[0]}">
  <properties>
    <property name="generator" value="tools/maps/generate_instance.py --segments {segs}" />
    <property name="instance" value="instance0" />
    <property name="forces_required" type="float" value="{required}" />
    <property name="aggro_range" type="float" value="{L.AGGRO_M * M:.0f}" />
    <property name="finish_x" type="float" value="{fx:.1f}" />
    <property name="finish_y" type="float" value="{fy:.1f}" />
    <property name="finish_r" type="float" value="{finish[2] * M * 0.6:.1f}" />
  </properties>
  <tileset firstgid="1" name="planet_tiles" tilewidth="{P.TILE}" tileheight="{P.TILE}" tilecount="{n_ground}" columns="{P.VARIANTS}">
    <image source="planet_tiles.png" width="{P.TILE * P.VARIANTS}" height="{P.TILE * len(P.MATERIALS)}" />
  </tileset>
  <tileset firstgid="{data_gid}" name="terrain_data" tilewidth="{P.TILE}" tileheight="{P.TILE}" tilecount="{16 * P.DATA_ROWS}" columns="16">
    <image source="terrain_data.png" width="{P.TILE * 16}" height="{P.TILE * P.DATA_ROWS}" />
  </tileset>
{layer(1, "Ground", ground)}
{layer(2, "Height", height, False)}
{layer(3, "Region", zeros, False)}
{layer(4, "Blocked", blocked, False)}
{layer(5, "Biome", zeros, False)}
{chr(10).join(xml_groups)}
</map>
'''
    path.write_text(tmx)
    mobs = sum(1 for x in groups.get("EnemySpawns", []))
    for line in moved:
        print(f"  off the floor, moved: {line}")
    print(f"wrote {path}: {size}x{size} tiles, {mobs} spawns, "
          f"{int(w['floor'].sum())} floor tiles, segments {segs}")


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--segments", default="1,2,3")
    ap.add_argument("--out", default=str(MAPS / "instance0.tmx"))
    a = ap.parse_args()
    segments = sorted(int(s) for s in a.segments.split(","))
    assert segments == list(range(1, len(segments) + 1)), "segments run 1..n"
    write(build(segments), Path(a.out))


if __name__ == "__main__":
    main()
