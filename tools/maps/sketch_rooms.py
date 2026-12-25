#!/usr/bin/env python3
"""STUDY ONLY: a sketch of Instance 0's rooms as real architecture.

    python3 tools/maps/sketch_rooms.py OUT_DIR

Draws the proposed floor over the packs of instance0_layout.py (which do not
move) and checks that everything still fits and connects. Nothing in the game
reads this file.

Built rooms are boxes in (u, v), the two directions the floor tiles run on
screen: u grows down-right, v grows up-right. x = u + v, y = (u - v) / 2.
The camera sees the inner faces of a room's u-min (up-left) and v-max
(up-right) walls, so those two carry the story; the other two stay low.
"""
import heapq
import math
import random
import subprocess
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import instance0_layout as L  # noqa: E402


def xy(u, v):
    return u + v, (u - v) / 2


def uv(x, y):
    return x / 2 + y, x / 2 - y


# name: (zone, u0, u1, v0, v1, floor height in metres, label)
ROOMS = {
    "forecourt": ("temple", -20, 22, -22, 20, 0, "Side court (the crash)"),
    "hall": ("temple", 8, 96, 24, 95, 0, "Great hall"),
    "terrace": ("temple", 96, 120, 18, 46, -1, "Lower terrace"),
    "chapel_s": ("temple", 42, 62, -20, 20, 1, "South shrine"),
    "robing": ("temple", 74, 120, -14, 14, -1, "Store rooms"),
    "chapel_nw": ("temple", -28, 4, 58, 80, 1, "West shrine"),
    "gallery": ("temple", 10, 60, 98, 122, 1, "Upper gallery"),
    "chapel_n": ("temple", -14, 6, 94, 114, 1, "North shrine"),
    "altar_room": ("temple", 66, 130, 99, 130, 1.5, "Old altar room"),
    "gate": ("vault", 358, 417, -302, -242, -20, "Binding room"),
    "vestibule": ("vault", 421, 444, -266, -246, -20, "Fork"),
    "north_1": ("vault", 386, 412, -222, -186, -21, "Clergy way"),
    "north_0": ("vault", 408, 438, -222, -208, -21, ""),
    "north_2": ("vault", 398, 444, -188, -156, -21, "Candle room"),
    "south_1": ("vault", 448, 470, -298, -246, -22, "Cells"),
    "south_2": ("vault", 474, 506, -296, -260, -23, "Offering hall"),
    "south_3": ("vault", 474, 494, -260, -222, -23, "The straight way"),
    "south_4": ("vault", 466, 500, -224, -208, -23, ""),
    "court": ("vault", 446, 494, -204, -176, -22, "Court"),
    "sanctum": ("vault", 454, 506, -172, -130, -21, "Sanctum"),
}
# Openings through walls: (number or None, u0, u1, v0, v1). A number is an
# archway that hides what is past it until someone walks through.
OPENINGS = [
    (1, 10, 20, 18, 26), (None, 48, 56, 18, 26), (None, 92, 98, 28, 40),
    (None, 100, 110, 12, 20), (None, 2, 10, 65, 73), (None, 28, 42, 93, 100),
    (None, 4, 12, 100, 108), (2, 76, 86, 93, 101),
    (6, 415, 423, -261, -251), (None, 424, 436, -248, -220),
    (None, 442, 450, -262, -250), (None, 400, 410, -190, -184),
    (7, 468, 476, -290, -278), (8, 442, 448, -184, -178),
    (8, 478, 488, -210, -202),
    (9, 477, 489, -178, -170),
    (5, 324, 360, -281, -269),  # the cut stair down into the vault
]
# Rock and lair: blobs (x, y, r) and tunnels (points, widths), eaten not built.
BLOBS = [
    (205, 122, 14), (168, 184, 15), (133, 117, 18), (141, 112, 12),
    (88, 155, 28), (72, 140, 16), (104, 172, 16), (76, 172, 14), (100, 138, 15),
    (195, 115, 8), (214, 129, 8), (159, 194, 9), (180, 179, 9), (122, 126, 10),
    (278, 84, 9), (24, 212, 8),
]
TUNNELS = [
    ([(247, -7), (262, -9), (274, 6), (280, 45), (279, 84), (270, 122), (240, 150)],
     [9, 9, 10, 9, 12, 10, 13]),
    ([(240, 150), (208, 152), (186, 148), (160, 152), (134, 149), (112, 152)],
     [13, 14, 12, 13, 14, 10]),
    ([(205, 150), (205, 128)], [9, 8]), ([(168, 150), (168, 172)], [9, 8]),
    ([(134, 150), (134, 128)], [9, 8]),
    ([(62, 158), (40, 166), (27, 190), (22, 240), (32, 276), (50, 300)],
     [9, 9, 10, 9, 9, 10]),
]
DOORS = [xy(81, 97), (247, -7), (60, 158), xy(419, -256)]
# Steps: (u0, u1, v0, v1, axis the steps climb along)
STEPS = [
    (94, 98, 28, 40, "u"), (76, 86, 94, 100, "v"), (48, 56, 19, 25, "v"),
    (3, 9, 65, 73, "u"), (28, 42, 94, 99, "v"), (326, 356, -281, -269, "u"),
    (442, 450, -262, -250, "u"), (424, 436, -244, -224, "v"), (468, 476, -290, -278, "u"),
    (478, 488, -209, -203, "v"), (477, 489, -177, -171, "v"),
]
COLUMN_R = 1.6


def in_box(u, v, b):
    return b[0] <= u <= b[1] and b[2] <= v <= b[3]


def spots():
    out = []
    for p in L.PACKS:
        for m, x, y in L.mob_spots(p):
            out.append((f"{p['id']} {m}", x, y))
        if "pylon" in p:
            out.append((f"{p['id']} pylon", *p["pylon"]))
        for k in range(p.get("conduits", 0)):
            a = math.pi / 4 + k * math.pi / 2
            out.append((f"{p['id']} conduit", p["x"] + 14 * math.cos(a), p["y"] + 14 * math.sin(a)))
        for k in range(p.get("eggs", 0)):
            a = 2 * math.pi * k / p["eggs"] + 0.4
            out.append((f"{p['id']} egg", p["x"] + 8 * math.cos(a), p["y"] + 8 * math.sin(a)))
    out += [(b["name"], b["x"], b["y"]) for b in L.BOSSES]
    return out


SPOTS = spots()


def columns():
    """Rows of columns, a bay left out wherever one would crowd a spawn."""
    want = [(u, v) for u in (24, 46, 71, 91) for v in range(34, 95, 10)]
    want += [(u, v) for u in (18, 52) for v in (110, 118)]
    want += [(u, v) for u in (74, 90) for v in (104, 125)]
    want += [(u, v) for u in (366, 380, 394) for v in (-298, -246)]
    want += [(u, v) for u in (477.5, 490.5) for v in range(-250, -208, 10)]
    want += [(u, v) for u in (462, 498) for v in (-164, -152, -140)]
    out = []
    for u, v in want:
        x, y = xy(u, v)
        if any(in_box(u, v, (s[0] - 2, s[1] + 2, s[2] - 2, s[3] + 2)) for s in STEPS):
            continue
        if all(math.hypot(x - sx, y - sy) >= 4.5 for _n, sx, sy in SPOTS):
            out.append((x, y))
    return out


COLUMNS = columns()


def on_floor(x, y, cols=True):
    if cols and any(math.hypot(x - a, y - b) < COLUMN_R for a, b in COLUMNS):
        return False
    u, v = uv(x, y)
    if any(in_box(u, v, r[1:5]) for r in ROOMS.values()):
        return True
    if any(in_box(u, v, o[1:5]) for o in OPENINGS):
        return True
    if any(math.hypot(x - a, y - b) <= r for a, b, r in BLOBS):
        return True
    for pts, ws in TUNNELS:
        for (a, b), (c, d), w0, w1 in zip(pts, pts[1:], ws, ws[1:]):
            dx, dy = c - a, d - b
            t = min(1, max(0, ((x - a) * dx + (y - b) * dy) / (dx * dx + dy * dy)))
            if math.hypot(x - a - t * dx, y - b - t * dy) <= (w0 + t * (w1 - w0)) / 2:
                return True
    return False


def old_floor(x, y):
    if any(math.hypot(x - a, y - b) < r for a, b, r in L.PILLARS):
        return False
    if any(math.hypot(x - a, y - b) <= r for a, b, r in L.ROOMS.values()):
        return True
    for pts, w in L.CORRIDORS.values():
        for (a, b), (c, d) in zip(pts, pts[1:]):
            dx, dy = c - a, d - b
            t = min(1, max(0, ((x - a) * dx + (y - b) * dy) / (dx * dx + dy * dy)))
            if math.hypot(x - a - t * dx, y - b - t * dy) <= w / 2:
                return True
    return False


def grid(test):
    return {(x, y) for x in range(-50, 370) for y in range(-90, 410) if test(x, y)}


def walk(cells, start):
    start = min(cells, key=lambda c: math.hypot(c[0] - start[0], c[1] - start[1]))
    dist, heap = {start: 0.0}, [(0.0, start)]
    while heap:
        d, (x, y) = heapq.heappop(heap)
        if d > dist[(x, y)]:
            continue
        for dx in (-1, 0, 1):
            for dy in (-1, 0, 1):
                n = (x + dx, y + dy)
                if n in cells and d + math.hypot(dx, dy) < dist.get(n, 1e9):
                    dist[n] = d + math.hypot(dx, dy)
                    heapq.heappush(heap, (dist[n], n))
    return dist


def check():
    bad = 0
    for name, x, y in SPOTS:
        ring = [(x + 1.2 * math.cos(a), y + 1.2 * math.sin(a)) for a in (0, 1.57, 3.14, 4.71)]
        if not all(on_floor(a, b) for a, b in ring):
            bad += 1
            print(f"  in or against a wall: {name} ({x:.0f}, {y:.0f})")
    was = sum(1 for _n, x, y in SPOTS if not old_floor(x, y))
    print(f"spots {len(SPOTS)}: {bad} in or against a wall in the sketch; {was} off today's floor")
    new, old = grid(on_floor), grid(old_floor)
    reach = walk(new, (0, 0))
    print(f"floor {len(new)} m2 (today {len(old)}); reachable {len(reach)}; columns {len(COLUMNS)}")
    seg = lambda c: 1 if c[1] < 75 and c[0] < 258 else (2 if c[1] < 200 else 3)
    for s in (1, 2, 3):
        print(f"  part {s}: {sum(seg(c) == s for c in new)} m2, today {sum(seg(c) == s for c in old)}")
    pulls = {}
    for p in L.PACKS:
        if p["pull"]:
            pulls.setdefault(p["pull"], []).append((p["x"], p["y"]))
    where = {n: (sum(a for a, _ in q) / len(q), sum(b for _, b in q) / len(q)) for n, q in pulls.items()}
    for n, key in L.BOSS_PULLS.items():
        where[n] = next((b["x"], b["y"]) for b in L.BOSSES if b["key"] == key)
    prev, tot = (0, 0), [0, 0]
    for n in sorted(where):
        row = []
        for i, cells in enumerate((old, new)):
            d = walk(cells, prev)
            end = min(cells, key=lambda c: math.hypot(c[0] - where[n][0], c[1] - where[n][1]))
            row.append(d.get(end, float("inf")))
            tot[i] += row[-1]
        print(f"  walk to pull {n}: {row[0]:.0f} -> {row[1]:.0f} m")
        prev = where[n]
    print(f"  whole route {tot[0]:.0f} -> {tot[1]:.0f} m")
    return bad


FLOOR = {"temple": "#6f6a60", "rock": "#4d5a45", "vault": "#4f434a"}
FACE = {"temple": "#a89f8d", "vault": "#7d6570"}
LIGHTS = [  # x, y, radius m, colour
    (0, 0, 24, "#8fc7ff"), (12, 8, 12, "#ff8a3c"),
    *[(*xy(u, v), 9, "#ffb45a") for u, v in ((14, 60), (81, 40), (81, 60), (81, 80), (52, -12), (-22, 70), (-8, 108), (20, 116), (112, 26))],
    (88, 155, 34, "#8dff4a"), (205, 120, 16, "#8dff4a"), (168, 186, 17, "#8dff4a"), (137, 114, 20, "#8dff4a"),
    (281, 60, 9, "#8dff4a"), (262, 134, 10, "#8dff4a"), (24, 212, 11, "#8dff4a"),
    (128, 334, 24, "#ff5a26"), *[(*xy(u, v), 7, "#ffc46b") for u, v in ((340, -275), (396, -216), (408, -192), (420, -162), (440, -160), (452, -292), (452, -250), (492, -264), (478, -246), (490, -226), (450, -200), (490, -200))],
    (*xy(483, -140), 34, "#ff3d1c"), (*xy(500, -292), 11, "#ff5a26"),
]
EGGS = [
    (64, 137, 17, 190, 3.6), (66, 178, 15, 150, 3.2), (82, 131, 14, 90, 2.4), (102, 128, 14, 110, 2.0),
    (113, 176, 13, 90, 1.8), (92, 183, 14, 90, 1.7), (114, 139, 6, 24, 1.2), (190, 112, 8, 22, 1.3), (216, 120, 5, 9, .9), (156, 198, 9, 26, 1.4),
    (183, 184, 6, 12, 1.0), (145, 104, 9, 30, 1.5), (118, 122, 7, 14, 1.0), (273, 88, 4, 6, .8),
    (250, 152, 5, 8, .9), (180, 156, 4, 5, .8), (148, 145, 4, 6, .8), (28, 208, 5, 8, 1.0),
]
POOLS = [(112, 352, 5, "#ff7a2c"), (*xy(503, -293), 4, "#ff7a2c"), (*xy(460, -134), 4, "#ff7a2c"),
         (*xy(502, -134), 4, "#ff7a2c"), (72, 176, 5, "#a6e34f"), (106, 178, 5, "#a6e34f"), (146, 106, 3, "#a6e34f")]
LIFT_LABEL = {"Cells": 12, "Court": 9, "Candle room": 12, "Great hall": 24, "West shrine": 6, "Binding room": -4, "Offering hall": -4}
ARCHES = [(1, *xy(15, 22)), (2, *xy(81, 97)), (3, 247, -7), (4, 116, 152), (5, *xy(328, -275)),
          (6, *xy(419, -256)), (7, *xy(472, -284)), (8, *xy(483, -206)), (8, *xy(445, -181)), (9, *xy(483, -174))]
CHANNELS = [((128, 334), xy(417, -256)), (xy(483, -256), xy(483, -140))]


def svg(path, view, scale, title, detail):
    x0, y0, x1, y1 = view
    W, H = (x1 - x0) * scale, (y1 - y0) * scale + 46
    P = lambda x, y: f"{(x - x0) * scale:.1f},{(y - y0) * scale + 46:.1f}"
    o = [f'<svg xmlns="http://www.w3.org/2000/svg" width="{W:.0f}" height="{H:.0f}" font-family="DejaVu Sans">',
         f'<rect width="{W:.0f}" height="{H:.0f}" fill="#121116"/><defs>']
    cols = sorted({c for *_a, c in LIGHTS})
    for i, c in enumerate(cols):
        o.append(f'<radialGradient id="g{i}"><stop offset="0" stop-color="{c}" stop-opacity=".62"/>'
                 f'<stop offset="1" stop-color="{c}" stop-opacity="0"/></radialGradient>')
    o.append("</defs>")
    quad = lambda b: " ".join(P(*xy(u, v)) for u, v in ((b[0], b[2]), (b[0], b[3]), (b[1], b[3]), (b[1], b[2])))
    for stroke in (True, False):  # walls under everything, then floors
        for pts, ws in TUNNELS:
            for (a, b), (c, d), w0, w1 in zip(pts, pts[1:], ws, ws[1:]):
                n = 12
                for k in range(n + 1):
                    t = k / n
                    w = w0 + t * (w1 - w0) + 0.7 * math.sin(a + k * 1.9)
                    q = P(a + t * (c - a), b + t * (d - b)).split(",")
                    o.append(f'<circle cx="{q[0]}" cy="{q[1]}" r="{(w / 2 + 2 * stroke) * scale:.1f}" '
                             f'fill="{"#2c3328" if stroke else FLOOR["rock"]}"/>')
        for a, b, r in BLOBS:
            q = P(a, b).split(",")
            o.append(f'<circle cx="{q[0]}" cy="{q[1]}" r="{(r + 2 * stroke) * scale:.1f}" '
                     f'fill="{"#2c3328" if stroke else FLOOR["rock"]}"/>')
        for z, *b in [(r[0], *r[1:5]) for r in ROOMS.values()] + [
                ("temple" if q[1] < 200 else "vault", *q[1:5]) for q in OPENINGS]:
            line = f'stroke="#35313a" stroke-width="{4 * scale:.1f}"' if stroke else ""
            o.append(f'<polygon points="{quad(b)}" fill="{"#35313a" if stroke else FLOOR[z]}" {line}/>')
    for x, y, r, c in LIGHTS:
        q = P(x, y).split(",")
        o.append(f'<circle cx="{q[0]}" cy="{q[1]}" r="{r * scale:.1f}" fill="url(#g{cols.index(c)})"/>')
    for a, b in CHANNELS:
        o.append(f'<polyline points="{P(*a)} {P(*b)}" stroke="#ff7a2c" stroke-width="{0.9 * scale:.1f}" opacity=".75"/>')
    for x, y, r, c in POOLS:
        q = P(x, y).split(",")
        o.append(f'<ellipse cx="{q[0]}" cy="{q[1]}" rx="{r * scale:.1f}" ry="{r * scale / 2:.1f}" fill="{c}" opacity=".9"/>')
    # Eggs in drifts of uneven size and depth, with bare rock between, thickest
    # behind the Overlord. (x, y, spread m, how many, biggest m)
    rng = random.Random(4)
    for a, b, spread, n, top in EGGS:
        drift = []
        for _ in range(n):
            x, y = rng.gauss(a, spread * .5), rng.gauss(b, spread * .38)
            if any(math.hypot(x - sx, y - sy) < 5 for _n, sx, sy in SPOTS if "egg" not in _n):
                continue
            if not any(on_floor(x + i, y + j) for i in (-1.5, 1.5) for j in (-1.5, 1.5)):
                continue
            near = max(0, 1 - math.hypot(x - a, y - b) / spread)
            drift.append((y, x, .5 + (top - .5) * near * rng.uniform(.45, 1)))
        for y, x, size in sorted(drift):
            q = P(x, y).split(",")
            o.append(f'<ellipse cx="{q[0]}" cy="{q[1]}" rx="{size * .74 * scale:.1f}" ry="{size * scale:.1f}" '
                     f'fill="#e6efb4" stroke="#39442a"/>')
    # Tall faces on the two far walls of built rooms, cut where a way passes.
    for name, (z, u0, u1, v0, v1, *_r) in ROOMS.items():
        for axis in ("u", "v"):
            lo, hi = (v0, v1) if axis == "u" else (u0, u1)
            k = lo
            while k < hi:
                at = xy(u0 - 1, k + .5) if axis == "u" else xy(k + .5, v1 + 1)
                a = xy(u0, k) if axis == "u" else xy(k, v1)
                b = xy(u0, k + 1) if axis == "u" else xy(k + 1, v1)
                k += 1
                if on_floor(*at, cols=False):
                    continue
                shade = 1 if axis == "v" else .72
                o.append(f'<polygon points="{P(*a)} {P(*b)} {P(b[0], b[1] - 4)} {P(a[0], a[1] - 4)}" '
                         f'fill="{FACE[z]}" opacity="{shade}"/>')
    for u0, u1, v0, v1, axis in STEPS:
        lo, hi = (u0, u1) if axis == "u" else (v0, v1)
        k = lo
        while k <= hi:
            a, b = (xy(k, v0), xy(k, v1)) if axis == "u" else (xy(u0, k), xy(u1, k))
            o.append(f'<polyline points="{P(*a)} {P(*b)}" stroke="#efe6d2" stroke-width="{.35 * scale:.1f}"/>')
            k += 1.5
    for x, y in COLUMNS:
        a = 1.5
        o.append(f'<polygon points="{P(x - a, y)} {P(x, y - a / 2)} {P(x + a, y)} {P(x, y + a / 2)}" fill="#d8cfbc"/>'
                 f'<polygon points="{P(x - a, y)} {P(x, y + a / 2)} {P(x + a, y)} {P(x + a, y - 4)} {P(x, y - 4 - a / 2)} {P(x - a, y - 4)}" fill="#c2b8a3" stroke="#35313a"/>')
    if view[1] < 20:
        o.append(f'<polygon points="{P(-14, 6)} {P(-4, -6)} {P(12, -8)} {P(17, 0)} {P(6, 8)}" fill="#7d93a8" stroke="#dfe9f2"/>')
        for u, v in ((79, 27), (84, 28), (76, 25), (88, 26)):
            o.append(f'<circle cx="{P(*xy(u, v)).split(",")[0]}" cy="{P(*xy(u, v)).split(",")[1]}" r="{2.4 * scale:.1f}" fill="#8b8577" stroke="#35313a"/>')
    for name, x, y in SPOTS:
        q = P(x, y).split(",")
        kind = name.split(" ")[-1]
        if name in {b["name"] for b in L.BOSSES}:
            o.append(f'<circle cx="{q[0]}" cy="{q[1]}" r="{3 * scale:.1f}" fill="#ff3ca0" stroke="#fff"/>')
        elif kind in ("pylon", "conduit"):
            o.append(f'<circle cx="{q[0]}" cy="{q[1]}" r="{1.3 * scale:.1f}" fill="#ffd23c" stroke="#222"/>')
        elif kind != "egg":
            o.append(f'<circle cx="{q[0]}" cy="{q[1]}" r="{.8 * scale:.1f}" fill="#63b3ff" stroke="#10202c"/>')
    for n, x, y in ARCHES:
        q = [float(t) for t in P(x, y).split(",")]
        o.append(f'<circle cx="{q[0]:.1f}" cy="{q[1]:.1f}" r="13" fill="#fff" stroke="#111" stroke-width="2"/>'
                 f'<text x="{q[0]:.1f}" y="{q[1] + 6:.1f}" font-size="16" font-weight="bold" text-anchor="middle">{n}</text>')
    def label(x, y, lines, size):
        q = [float(t) for t in P(x, y).split(",")]
        for i, t in enumerate(lines):
            o.append(f'<text x="{q[0]:.1f}" y="{q[1] + i * size * 1.2:.1f}" font-size="{size}" text-anchor="middle" '
                     f'fill="#fff" stroke="#121116" stroke-width="4" paint-order="stroke">{t}</text>')
    fs = 17 if detail else 15
    for z, u0, u1, v0, v1, h, name in ROOMS.values():
        if not name:
            continue
        x, y = xy(u1, v0)
        y -= LIFT_LABEL.get(name, 0)
        label((xy(u0, v0)[0] + xy(u1, v1)[0]) / 2, y + (-3 if detail else 3), [f"{name}", f"{h:+g} m" if h else "0 m"], fs)
    for x, y, name in ((262, 60, "The climb down|+1.5 to -12 m"), (190, 166, "Brood tunnel|-12 m"),
                       (228, 136, "Egg room|-13 m"), (168, 208, "Egg room|-13 m"), (134, 92, "Egg room|-13 m"),
                       (88, 194, "Overlord's lair|-14 m"), (44, 236, "Her deepest tunnel|-14 to -18 m"),
                       (58, 314, "Cut stair|-18 to -20 m")):
        label(x, y, name.split("|"), fs)
    o.append(f'<rect width="{W:.0f}" height="40" fill="#0b0a0e"/><text x="14" y="27" font-size="19" fill="#fff">{title}</text>')
    o.append(f'<polyline points="14,{H - 16} {14 + 25 * scale},{H - 16}" stroke="#fff" stroke-width="3"/>'
             f'<text x="{22 + 25 * scale}" y="{H - 11}" font-size="14" fill="#fff">25 m</text></svg>')
    path.write_text("\n".join(o))
    subprocess.run(["rsvg-convert", str(path), "-o", str(path.with_suffix(".png"))], check=True)


if __name__ == "__main__":
    out = Path(sys.argv[1])
    out.mkdir(parents=True, exist_ok=True)
    failures = check()
    svg(out / "map_all.svg", (-50, -80, 384, 412), 3.4, "Instance 0 sketch: temple, lair, vault (white numbers: archways that hide what is past them)", False)
    svg(out / "map_1_temple.svg", (-48, -78, 278, 72), 5.6, "1. The temple", True)
    svg(out / "map_2_lair.svg", (0, -20, 300, 250), 5.2, "2. The brood lair", True)
    svg(out / "map_3_vault.svg", (30, 268, 384, 412), 5.2, "3. The vault", True)
    sys.exit(1 if failures else 0)
