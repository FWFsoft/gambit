#!/usr/bin/env python3
"""STUDY ONLY: builds the sketch (sketch_rooms.py) as a map you can play.

    tools/sprite_forge/.venv/bin/python tools/maps/build_rooms_study.py

Writes assets/maps/instance0_rooms.tmx. The game's own map is not touched:
    ./build/Client --embedded --instance --map assets/maps/instance0_rooms.tmx
Packs, bosses, gates and forces come from instance0_layout.py unchanged.

Two extra layers only this study reads: "Deep" (sixteen levels down for each
step, so the vault can lie 23 m under the temple) and "Biome" used as a zone:
"""
import math
import re
import sys
from pathlib import Path

import numpy as np

sys.path.insert(0, str(Path(__file__).resolve().parent))
import generate_instance as G  # noqa: E402
import generate_planet as P  # noqa: E402
import instance0_dress as D  # noqa: E402
import instance0_layout as L  # noqa: E402
import sketch_rooms as S  # noqa: E402

TEMPLE, VAULT, LAIR, COLUMN, MAGMA, BANK = 1, 2, 3, 4, 5, 6
STEPS_AT = 8          # 8..11 temple, 12..15 vault: + 0 u up, 1 u down, 2 v up, 3 v down
M = L.METRE_PX
OUT = G.MAPS / "instance0_rooms.tmx"
COLUMN_R = 1.25

# Floor heights along the tunnels and in the lair's rooms (metres).
TUNNEL_H = [[1.5, .6, -3.2, -5, -8.6, -10.8, -12], [-12, -12, -12.4, -12, -12.6, -14],
            [-12, -13], [-12, -13], [-12, -13], [-14, -14.6, -15.6, -16.6, -17.4, -18]]
BLOB_H = [-13] * 4 + [-14] * 5 + [-13] * 5 + [-7, -15]
# Arches over the ways through: axis the wall runs along, where, from, to, style.
ARCH = [("u", 20, 10, 20, 0), ("u", 20, 48, 56, 0), ("u", 14, 100, 110, 0), ("v", 8, 65, 73, 0),
        ("u", 95, 28, 42, 0), ("v", 10, 100, 108, 0), ("u", 95, 76, 86, 1),
        ("v", 326, -281, -269, 2), ("v", 358, -281, -269, 2), ("v", 421, -261, -251, 3),
        ("u", -246, 424, 436, 2), ("v", 448, -262, -250, 2), ("v", 474, -290, -278, 2),
        ("v", 446, -184, -178, 2), ("u", -208, 478, 488, 2), ("u", -176, 477, 489, 3)]
# Shut doors: the line each one closes, in (x, y) metres.
GATES = [(0, S.xy(75, 97), S.xy(87, 97)), (1, S.xy(110, 131.5), S.xy(122, 131.5)),
         (2, (57, 151), (63, 166)), (3, S.xy(419, -262), S.xy(419, -250))]
MAGMA_POOLS = [(*S.xy(361, -299), 5.5), (*S.xy(414, -299), 3.6), (*S.xy(503, -293), 4.2),
               (*S.xy(456.5, -132.5), 4), (*S.xy(503, -132.5), 4), (*S.xy(448, -178), 2.6)]
EGG_BANKS = [(62, 136, 15, 9), (62, 179, 14, 9), (82, 129, 15, 6), (104, 127, 13, 7),
             (112, 178, 12, 8), (90, 184, 15, 5), (118, 139, 6, 5), (190, 111, 7, 4), (218, 119, 4, 5),
             (156, 199, 8, 5), (184, 183, 5, 6), (145, 102, 9, 5), (117, 121, 6, 6)]


CLUTCH = []


def uvm(w):
    return w["gx"] / 2 + w["gy"], w["gx"] / 2 - w["gy"]


def relax(value, fixed, free, passes=900):
    """Fills `free` smoothly between the fixed heights next to it."""
    v = np.where(fixed | free, value, 0.0)
    known = fixed | free
    for _ in range(passes):
        total, n = np.zeros_like(v), np.zeros_like(v)
        for dy, dx in ((0, 1), (0, -1), (1, 0), (-1, 0)):
            k = P.shift(known, dy, dx)
            total += np.where(k, np.roll(v, (dy, dx), (0, 1)), 0)
            n += k
        v = np.where(free & (n > 0), total / np.maximum(n, 1), v)
    return v


def smooth(value, mask, passes):
    v = value.astype(float)
    for _ in range(passes):
        total, n = np.zeros_like(v), np.zeros_like(v)
        for dy in (-1, 0, 1):
            for dx in (-1, 0, 1):
                k = P.shift(mask, dy, dx)
                total += np.where(k, np.roll(v, (dy, dx), (0, 1)), 0)
                n += k
        v = np.where(mask, total / np.maximum(n, 1), v)
    return v


def build():
    w = BASE_BUILD([1, 2, 3])
    gx, gy = w["gx"], w["gy"]
    u, v = uvm(w)
    shape = gx.shape
    rng = np.random.default_rng(12)
    box = lambda b: (u >= b[0]) & (u <= b[1]) & (v >= b[2]) & (v <= b[3])
    zone = np.zeros(shape, int)
    rise = np.zeros(shape)
    # Rock first: wavy edges, so nothing eaten out of the ground is a circle.
    wave = sum(np.sin(gx * a + gy * b + c) * k for a, b, c, k in
               ((.61, .35, 1, .55), (-.33, .72, 2, .55), (1.3, -1.1, 4, .3), (.17, .12, 5, .6)))
    best = np.full(shape, 1e9)
    for (pts, ws), hs in zip(S.TUNNELS, TUNNEL_H):
        for (a, b), (c, d), w0, w1, h0, h1 in zip(pts, pts[1:], ws, ws[1:], hs, hs[1:]):
            dx, dy = c - a, d - b
            t = np.clip(((gx - a) * dx + (gy - b) * dy) / (dx * dx + dy * dy), 0, 1)
            dist = np.hypot(gx - a - t * dx, gy - b - t * dy)
            inside = dist <= (w0 + t * (w1 - w0)) / 2 + wave * .7
            # Down in drops, not one long slope: worn ledges to climb.
            tt = t * max(1, round(abs(h1 - h0) / 1.5))
            ease = (np.floor(tt) + np.clip((tt % 1 - .55) / .45, 0, 1)) / max(1, round(abs(h1 - h0) / 1.5))
            closer = inside & (dist < best)
            zone[inside] = LAIR
            rise = np.where(closer, h0 + (h1 - h0) * ease, rise)
            best = np.where(closer, dist, best)
    for (a, b, r), h in zip(S.BLOBS, BLOB_H):
        inside = np.hypot(gx - a, gy - b) <= r + wave
        zone[inside] = LAIR
        rise = np.where(inside & (np.hypot(gx - a, gy - b) < r - 1), h, rise)
    # Rims of the chambers take their height from the floor beside them, then
    # the whole cave is worn smooth: ledges stay, cliffs underfoot go.
    lair = zone == LAIR
    rise = relax(rise, lair & (rise != 0), lair & (rise == 0), 60)
    rise = np.where(lair, smooth(rise, lair, 5), rise)
    fixed = np.zeros(shape, bool)
    for z, u0, u1, v0, v1, h, _n in S.ROOMS.values():
        m = box((u0, u1, v0, v1))
        zone[m] = TEMPLE if z == "temple" else VAULT
        rise[m] = h
        fixed |= m
    free = np.zeros(shape, bool)
    for _n, *b in S.OPENINGS:
        m = box(b) & ~fixed
        zone[m & (zone != LAIR)] = TEMPLE if b[1] < 200 else VAULT
        free |= m
    steps = np.full(shape, -1)
    for u0, u1, v0, v1, axis in S.STEPS:
        m = box((u0, u1, v0, v1)) & (zone > 0)
        free |= m
        steps[m] = 0 if axis == "u" else 2
    fixed = (zone > 0) & ~free
    rise = relax(rise, fixed, free)
    # The queen's old eggs lie in banks along her walls: solid, so the floor
    # keeps its room and only the glowing ones underfoot are alive.
    near_spot = np.zeros(shape, bool)
    for n, sx, sy in S.SPOTS:
        near_spot |= np.hypot(gx - sx, gy - sy) < (12.5 if n == "Brood Overlord" else 4.5)
    bank = np.zeros(shape, bool)
    for a, b, rx, ry in EGG_BANKS:
        k = 1.3 if a < 125 and b > 125 else 1      # her own room is packed
        bank |= np.hypot((gx - a) / rx / k, (gy - b) / ry / k) < 1 + wave * .09
    lane = np.zeros(shape, bool)
    for pts, ws in S.TUNNELS:
        for (a, b), (c, d) in zip(pts, pts[1:]):
            dx, dy = c - a, d - b
            t = np.clip(((gx - a) * dx + (gy - b) * dy) / (dx * dx + dy * dy), 0, 1)
            lane |= np.hypot(gx - a - t * dx, gy - b - t * dy) < 4.2
    bank &= (zone == LAIR) & ~near_spot & ~lane
    # Clutches out in her room too: islands to fight around, still 8 m off her.
    qx, qy = next((x, y) for n, x, y in S.SPOTS if n == "Brood Overlord")
    for ang, d, rx in ((.5, 13, 2.6), (1.25, 11.5, 2.0), (2.5, 12.5, 3.0), (3.9, 12, 2.3), (4.75, 10.5, 2.8), (5.6, 13.5, 2.2)):
        a, b = qx + math.cos(ang) * d, qy + math.sin(ang) * d * .8
        isle = np.hypot((gx - a) / rx, (gy - b) / rx / .62) < 1 + wave * .12
        CLUTCH.append((a, b, rx, rx * .62))
        bank |= isle & (zone == LAIR)
    magma = np.zeros(shape, bool)
    for a, b, r in MAGMA_POOLS:
        magma |= np.hypot(gx - a, (gy - b) * 2) < r + wave * .8
    magma &= (zone == VAULT) & ~near_spot
    column = np.zeros(shape, bool)
    for a, b in S.COLUMNS:
        column |= np.hypot(gx - a, gy - b) < COLUMN_R
    column &= zone > 0
    floor = zone > 0
    walkable = floor & ~bank & ~magma & ~column

    level = np.rint(rise * M / 16).astype(int) + P.BASE_LEVEL
    known = floor.copy()
    lift = np.where(floor, level, 0)
    for _ in range(10):                      # walls stand on the floor beside them
        grown = known.copy()
        nxt = lift.copy()
        for dy, dx in ((0, 1), (0, -1), (1, 0), (-1, 0), (1, 1), (-1, -1)):
            k = P.shift(known, dy, dx) & ~grown
            nxt[k] = np.roll(lift, (dy, dx), (0, 1))[k]
            grown |= k
        known, lift = grown, nxt
    # Cave walls: tall behind the floor, a low lip in front of it.
    rock = np.zeros(shape, bool)
    dist = np.full(shape, 99)
    ring = zone == LAIR
    for k in range(1, 8):
        nxt = P.dilate(ring)
        dist[nxt & ~ring & (dist == 99)] = k
        ring = nxt
    rock = (dist < 99) & ~floor
    behind = np.zeros(shape, bool)
    for k in range(1, 8):
        for dy, dx in ((-k, -k), (-k, 0), (0, -k)):
            behind |= P.shift(zone == LAIR, dy, dx)
    rough = np.rint(rng.random(shape) * 3).astype(int)
    up = np.where(behind, np.minimum(15, 5 + 4 * dist), np.where(dist <= 2, 1, 0)) + np.where(behind, rough, 0)
    # Rock never stands so tall that it covers floor further up the screen.
    cap = np.full(shape, 99)
    for k in range(1, 10):
        for dy, dx in ((-k, -k), (-k, 1 - k), (1 - k, -k)):
            other = P.shift(floor, -dy, -dx)
            far = np.roll(level, (-dy, -dx), (0, 1))
            cap = np.where(other, np.minimum(cap, 2 * k - 2 + far - lift), cap)
    up = smooth(np.maximum(0, np.minimum(up, cap)), rock, 2)
    up = np.rint(np.maximum(0, np.minimum(up, cap))).astype(int)
    level = np.where(floor, level, lift + np.where(rock, up, 0))
    rock &= behind | (dist <= 2)

    mat = np.full(shape, P.MAT["cliff"])
    mat[zone == TEMPLE] = P.MAT["pad"]
    mat[zone == VAULT] = P.MAT["street"]
    mat[zone == LAIR] = P.MAT["marsh"]
    mat[(zone == LAIR) & (gy < 125)] = P.MAT["rock"]
    for a, b, r in S.BLOBS[:14]:
        mat[(zone == LAIR) & (np.hypot(gx - a, gy - b) < r - 1.5 + wave)] = P.MAT["marsh"]
    mat[(zone == TEMPLE) & (np.hypot(gx - 2, (gy - 1) * 1.6) < 15 + wave * 2)] = P.MAT["ash"]
    mat[(zone == VAULT) & (u > 440) & (v > -206)] = P.MAT["redrock"]
    mat[rock] = P.MAT["cliff"]

    code = np.where(floor, zone, 0)
    # Which way each flight climbs, from the heights either side of it.
    gu = np.roll(rise, -2, 1) - np.roll(rise, 2, 1)
    gv = np.roll(rise, 2, 0) - np.roll(rise, -2, 0)
    for u0, u1, v0, v1, axis in S.STEPS:
        m = box((u0, u1, v0, v1)) & floor
        if not m.any():
            continue
        g = (gu if axis == "u" else gv)[m].mean()
        code[m] = STEPS_AT + (0 if u1 < 200 else 4) + (0 if axis == "u" else 2) + (0 if g > 0 else 1)
    code[column] = COLUMN
    code[magma] = MAGMA
    code[bank] = BANK

    edge = ~walkable
    for _ in range(2):
        edge = P.dilate(edge)
    w.update(floor=walkable, wall=~walkable, near=(rock | bank | magma | column), mat=mat,
             inner=walkable & ~edge, zone=zone, code=code, deep=level, all_floor=floor,
             level=np.full(shape, P.BASE_LEVEL), rise=rise)
    return w


def walls(w):
    """Every built edge as short runs: (kind, x, y, props)."""
    zone, floor, level = w["zone"], w["all_floor"], w["deep"]
    size = w["size"]
    built = (zone == TEMPLE) | (zone == VAULT)
    out = []
    g = w["g"]
    origin = (float(w["gx"][0, 0]), float(w["gy"][0, 0]))

    def corner(cx, cy):                      # tile corner in layout metres
        x = origin[0] + (cx - cy) * 32 / M
        return x, origin[1] + (cx + cy - 1) * 16 / M

    def free(tx, ty):
        """Room to stand a wall here before it covers the next floor (m)."""
        here = level[ty, tx]
        for k in range(1, 9):
            for a, b in ((tx - k, ty - k), (tx - k, ty - k + 1), (tx - k + 1, ty - k)):
                if (a, b) == (tx, ty) or a < 0 or b < 0:
                    continue
                if floor[b, a]:
                    return max(0, k - .5) * 32 / M + (level[b, a] - here) * 16 / M
        return 4.6

    for side, (dx, dy) in enumerate(((-1, 0), (0, -1), (1, 0), (0, 1))):
        lines = {}
        for ty, tx in zip(*np.nonzero(built)):
            if not floor[ty + dy, tx + dx]:
                lines.setdefault(tx if dx else ty, []).append(ty if dx else tx)
        for at, cells in lines.items():
            cells.sort()
            runs, run = [], [cells[0]]
            for c in cells[1:]:
                if c == run[-1] + 1:
                    run.append(c)
                else:
                    runs.append(run)
                    run = [c]
            runs.append(run)
            for run in runs:
                tile = (lambda c: (at, c)) if dx else (lambda c: (c, at))
                tall = .55
                if side < 2:
                    room = sorted(free(*tile(c)) for c in run)
                    tall = float(np.clip(room[len(room) // 10], 2.0, 4.6))
                for k in range(0, len(run), 3):
                    part = run[k:k + 3]
                    a, b = part[0], part[-1] + 1
                    line = at + (1 if (dx + dy) > 0 else 0)
                    p, q = ((corner(line, a), corner(line, b)) if dx else (corner(a, line), corner(b, line)))
                    if p[0] > q[0]:
                        p, q = q, p
                    t = tile(part[0])
                    out.append(("wall", *p, dict(
                        variant=side + (0 if zone[t[1], t[0]] == TEMPLE else 4),
                        width=(q[0] - p[0]) * M, depth=(q[1] - p[1]) * M, tall=tall * M,
                        scale=round((part[0] * .65) % 8 + .001, 3))))
    return out


def dressing(w, snap, spawn_at):
    rng = np.random.default_rng(5)
    out = walls(w)
    floor, gx, gy = w["all_floor"], w["gx"], w["gy"]
    walk = w["floor"]

    def put(kind, x, y, **p):
        out.append((kind, float(x), float(y), p))

    def on_uv(kind, u, v, **p):
        put(kind, *S.xy(u, v), **p)

    def light(x, y, reach, colour, power):
        """colour: 0 sky, 1 fire, 2 brood, 3 magma, 4 candle, 5 altar red."""
        put("light", x, y, scale=reach, variant=colour, tall=power)

    def mood(x, y, r, variant, power):
        put("ambient", x, y, scale=r, variant=variant, tall=power)

    def is_free(x, y):
        i = np.unravel_index(np.argmin(np.hypot(gx - x, gy - y)), gx.shape)
        return bool(walk[i])

    def candles(x, y, n=9, spread=1.1):
        put("candles", x, y, variant=int(rng.integers(0, 90)), width=n, scale=spread)
        light(x, y, 5.5, 4, 3.4)

    for k, (x, y) in enumerate(S.COLUMNS):
        put("column", x, y, variant=(0 if y < 200 else 1) + 2 * int(rng.random() < .16), tall=4.4 * M)
    for axis, at, a, b, style in ARCH:
        p, q = (S.xy(a, at), S.xy(b, at)) if axis == "u" else (S.xy(at, a), S.xy(at, b))
        if p[0] > q[0]:
            p, q = q, p
        put("arch", *p, width=(q[0] - p[0]) * M, depth=(q[1] - p[1]) * M, tall=(4.6 if style % 2 else 3.7) * M,
            variant=style)
        if style % 2 == 0:
            continue
        for e in (p, q):
            put("brazier", e[0], e[1] + 2.2, variant=0 if at < 200 and at > 0 else 1)
    for n, p, q in GATES:
        if p[0] > q[0]:
            p, q = q, p
        put("gate", *p, width=(q[0] - p[0]) * M, depth=(q[1] - p[1]) * M, tall=3.1 * M, variant=n)

    # Torches on the far walls: what lets a room be seen from its door.
    for n, (z, u0, u1, v0, v1, _h, _t) in S.ROOMS.items():
        if n in ("crash", "sanctum") or n.startswith("crash"):
            continue
        gap = 11 if z == "temple" else 15
        for side, a0, a1 in ((0, v0, v1), (1, u0, u1)):
            count = max(1, int((a1 - a0) / gap))
            for k in range(count):
                t = a0 + (a1 - a0) * (k + .5) / count
                p = S.xy(u0, t) if side == 0 else S.xy(t, v1)
                q = S.xy(u0 - 1.5, t) if side == 0 else S.xy(t, v1 + 1.5)
                i = np.unravel_index(np.argmin(np.hypot(gx - q[0], gy - q[1])), gx.shape)
                if floor[i]:            # a way through, not a wall
                    continue
                put("sconce", p[0], p[1], variant=1 if side == 0 else -1)
                light(p[0] + (1.4 if side == 0 else -1.4), p[1] + .9, 7.5, 1, 4.6)

    # --- 1. The temple. Cold light from the hole she fell through.
    put("skyshaft", 0, 0, scale=13)
    light(0, 1, 17, 0, 6.5)
    light(9, 5, 7, 1, 6)
    for k in range(26):                       # the roof, lying round the ship
        a = rng.uniform(0, math.tau)
        d = rng.uniform(10, 17)
        x, y = math.cos(a) * d, math.sin(a) * d * .62
        if is_free(x, y) and not (x > 14 and -4 < y < 6):
            put(("boulder", "debris", "cliff_rock")[k % 3], x, y, scale=rng.uniform(.45, 1.0), variant=k % 4)
    # The front door, choked by the fall that closed it long ago.
    for k in range(30):
        u = rng.normal(82, 5)
        on_uv("cliff_rock" if k % 3 else "boulder", u, 24 + abs(rng.normal(0, 1.8)), scale=rng.uniform(.7, 1.5), variant=k % 4)
    for u, v in ((29, 34), (29, 58), (29, 82), (41, 46), (41, 70), (76, 44), (76, 66), (76, 86), (86, 54)):
        on_uv("brazier", u, v, variant=0)     # the aisle, still lit
    # Three shrines: an altar on the far wall, offerings, the mark above it.
    for u, v, side in ((52, 18, "v"), (-12, 78, "v"), (-4, 112, "v"), (36, 120, "v")):
        on_uv("shrine", u, v, variant=0)
        on_uv("mark", u, 20 if v == 18 else {78: 80, 112: 114, 120: 122}[v], variant=1, scale=2.4, tall=.7 * M)
        for d in (-3.2, 3.2):
            candles(*S.xy(u + d, v - .5), 11)
        light(*S.xy(u, v - 3), 7, 1, 2.6)
    # Store rooms: where they sleep, and what they cut off the ship.
    for k in range(9):
        on_uv("bedroll", 78 + (k % 5) * 6.5, 11.5 if k < 5 else -10.5, variant=k)
    for k in range(15):
        on_uv("crate", 114 + rng.uniform(-3, 4), rng.uniform(-12, 12), variant=k, scale=rng.uniform(.8, 1.2))
    for k in range(7):
        on_uv("hull_plate", 76 + k * 1.4, -12 + (k % 3), variant=k % 4, width=0, depth=1)
    candles(*S.xy(90, 11), 7)
    light(*S.xy(96, 0), 13, 1, 4)
    light(*S.xy(112, 6), 9, 1, 4)
    for u, v in ((104, 40), (114, 24)):
        on_uv("brazier", u, v, variant=0)
    for k in range(6):
        on_uv("crate", 117 + rng.uniform(-1, 1), 22 + k * 3.6, variant=k)
    # The old altar room: the altar they built the place for, then the wall
    # behind it broken outward into the room by what lived under it.
    on_uv("shrine", 96, 127, variant=1)
    on_uv("mark", 96, 130, variant=1, scale=4.2, tall=.35 * M)
    for u in (90.5, 101.5):
        candles(*S.xy(u, 126), 16, 1.6)
        on_uv("brazier", u + (5 if u > 96 else -5), 127.5, variant=0)
    light(*S.xy(96, 120), 13, 1, 3.6)
    bx, by = spawn_at("boss1")
    for i in range(3):                        # the heaps its Refit climbs
        a = 2 * math.pi * (.25 + i / 3)
        put("scrap_heap", bx + math.cos(a) * 600 / M, by + math.sin(a) * 600 / M, variant=i)
    on_uv("breach", 110.6, 130, width=(122.6 - 110.6) * M, depth=(122.6 - 110.6) / 2 * M, tall=4.6 * M)
    for k in range(34):                       # thrown into the room, not out of it
        u, v = rng.normal(116.5, 5.2), 130 - abs(rng.normal(0, 4.2)) - .8
        if u < 108 or 112 < u < 121 and v > 117:         # the way through is clear
            continue
        on_uv("cliff_rock" if k % 3 else "boulder", u, v, scale=rng.uniform(.4, 1.35), variant=k % 4)
    light(*S.xy(116.5, 133), 10, 2, 7)
    for n in ("hall", "chapel_s", "robing", "chapel_nw", "gallery", "chapel_n", "altar_room", "terrace"):
        z, u0, u1, v0, v1, *_r = S.ROOMS[n]
        mood(*S.xy((u0 + u1) / 2, (v0 + v1) / 2), max(u1 - u0, v1 - v0) * .8, 0, .42)
    mood(0, 0, 24, 3, .5)

    # --- 2. The lair. The only light is what grows here.
    def rim(zone_mask, every, seed):
        r = np.random.default_rng(seed)
        ww = dict(w, floor=floor)
        return D.edge_spots(ww, zone_mask, every, r)

    lair = w["zone"] == LAIR
    for x, y, nx, ny in rim(lair & (gy > 24), 8.5, 3):
        if ny > -.2:                          # far side only: on the wall face
            put("brood_sac", x - nx * 1.2, y - ny * 1.2, variant=0, width=nx, depth=ny)
    for x, y, nx, ny in rim(lair & (gy > 8), 5.2, 8):
        if ny > .1:
            put("goo", x - nx * 1.1, y - ny * 1.1, variant=int(rng.integers(0, 90)), scale=rng.uniform(.8, 1.5))
    # Strands across the way in, in front of whoever walks through.
    for (x, y), wdt in (((281, 30), 9), ((279, 70), 11), ((272, 112), 10), ((224, 150), 12), ((117, 152), 11),
                        ((205, 137), 8), ((168, 163), 8), ((134, 139), 8), ((36, 170), 9)):
        put("strands", x, y, width=wdt * M, variant=int(rng.integers(0, 90)), tall=4.3 * M)
    ys, xs = np.nonzero(w["code"] == BANK)
    taken = []
    order = rng.permutation(len(xs))
    for i in order:
        x, y = float(gx[ys[i], xs[i]]) + rng.uniform(-.35, .35), float(gy[ys[i], xs[i]]) + rng.uniform(-.2, .2)
        k = 1.3 if x < 125 and y > 125 else 1
        deep_in = min(math.hypot((x - a) / rx / k, (y - b) / ry / k) for a, b, rx, ry in EGG_BANKS)
        if any(math.hypot((x - a) / rx, (y - b) / ry) < 1.25 for a, b, rx, ry in CLUTCH):
            deep_in = .72
        size = np.clip((1.12 - deep_in) * (4.6 if k > 1 else 3.1), .55, 3.9 if k > 1 else 2.7) * rng.uniform(.75, 1.1) * (1 if x < 125 else .66)
        if any(math.hypot(x - a, (y - b) * 1.7) < (size + s) * (.46 if k > 1 else .55) for a, b, s in taken):
            continue
        taken.append((x, y, size))
        put("old_egg", x, y, scale=round(size, 2), variant=int(rng.choice([0, 1, 2, 3], p=[.3, .3, .3, .1])))
    print(f"  old eggs: {len(taken)}")
    # Shells already hatched, trodden into the floor: dead, small and flat, so
    # nothing on the ground looks like a live egg but a live egg.
    ox, oy = spawn_at("boss2")
    for k in range(70):
        a, d = rng.uniform(0, math.tau), rng.uniform(4, 26)
        x, y = ox + math.cos(a) * d, oy + math.sin(a) * d * .7
        if is_free(x, y):
            put("shell", x, y, scale=round(rng.uniform(.3, .62), 2), variant=k)
    # Broken rock along the sides of every passage: a cave face, not an edge.
    for x, y, nx, ny in rim(lair, 1.7, 21):
        if ny > .75 or (ny > .2 and gy.min() > 0):
            continue
        s = rng.uniform(.45, .95)
        put("cliff_rock" if rng.random() < .75 else "boulder", x - nx * .9, y - ny * .7, scale=round(s, 2), variant=int(rng.integers(0, 4)))
    bx, by = spawn_at("boss2")
    light(bx, by - 6, 15, 2, 6)
    light(70, 146, 13, 2, 6)
    light(100, 170, 12, 2, 5)
    for x, y in ((205, 118), (167, 188), (134, 112), (279, 60), (262, 134), (24, 212)):
        light(x, y, 9, 2, 5)
    for pts, _w in S.TUNNELS:
        for x, y in pts[1:]:
            mood(x, y, 24, 1, .36)
    for a, b, r in S.BLOBS[:5]:
        mood(a, b, r + 8, 1, .4)

    # --- 3. The vault. Magma, and the candles the clergy carry down.
    for x, y, r in MAGMA_POOLS:
        light(x, y, r * 2.6, 3, 8.5)
        put("embers", x, y, scale=r, variant=int(rng.integers(0, 90)))
    for u, v, wdt, tall in ((361, -242, 3, 4.6), (460, -130, 4.5, 4.6), (499, -130, 4.5, 4.6), (412, -242, 2.2, 4.6)):
        on_uv("magmafall", u - wdt / 2, v, width=wdt * M, depth=wdt / 2 * M, tall=tall * M, variant=int(u))
        light(*S.xy(u, v - 2), 9, 3, 8)
    for u, v, n in ((331, -271, 7), (343, -271, 7), (354, -279, 7), (362, -262, 12), (424, -248, 10), (441, -264, 8),
                    (389, -189, 14), (409, -211, 9), (435, -210, 10), (401, -160, 18), (420, -158, 22),
                    (441, -160, 16), (442, -174, 9), (451, -249, 7), (468, -249, 7), (478, -263, 9), (503, -263, 12),
                    (476, -224, 8), (492, -238, 8), (469, -211, 10), (497, -210, 10),
                    (450, -178, 10), (474, -179, 9), (492, -179, 12), (492, -200, 9)):
        candles(*S.xy(u, v), n, 1.0 + n * .03)
    # The bound one's four chains, down to the anchors that drain it.
    cx, cy = next((p["x"], p["y"]) for p in L.PACKS if p.get("conduits"))
    for k in range(4):
        a = math.pi / 4 + k * math.pi / 2
        put("chain", cx, cy, width=math.cos(a) * 12 * M, depth=math.sin(a) * 12 * M, variant=0)
    for x, y in ((450.4, -296), (450.4, -290), (450.4, -284), (450.4, -278), (450.4, -272)):
        on_uv("cell_bars", x, y, width=.894, depth=.447)
    for x in (453, 459, 465):
        on_uv("cell_bars", x, -247.6, width=-.894, depth=.447)
    for k in range(10):                        # what the prisoners left behind
        on_uv("crate", rng.uniform(476, 504), -294 + rng.uniform(0, 2.4), variant=k, scale=.8)
    on_uv("shrine", 490, -262, variant=2)
    # The scrawlings start past the fork and crowd together near the god.
    for (u, v), pic, size in (((430, -246.0), 1, 2.4), ((398.5, -186), 0, 2.4), ((408, -156), 1, 3.4), ((416, -156), 0, 3.4),
                              ((428, -156), 3, 3.4), ((437, -156), 1, 3.0), ((470.5, -208), 2, 2.6), ((494, -208), 0, 2.6),
                              ((455, -176), 2, 3.0), ((463, -176), 1, 3.0), ((471, -176), 2, 3.0),
                              ((468, -130), 2, 3.6), ((475, -130), 0, 4.0), ((483.5, -130), 3, 4.4), ((492, -130), 0, 4.0)):
        on_uv("mark", u, v, variant=2 + pic, scale=size, tall=.4 * M)
    hx, hy = spawn_at("boss3")
    corner = 320 / M
    for k in range(4):
        put("altar_stone", hx + (corner if k & 1 else -corner), hy + (corner if k & 2 else -corner), variant=k)
    put("altar_heart", hx, hy)
    for u, v in ((461, -131), (500, -131), (455.5, -168), (505, -160)):   # still held, by one hand each
        x, y = S.xy(u, v)
        put("chain", hx, hy, width=(x - hx) * M, depth=(y - hy) * M, variant=1)
    for n in ("gate", "vestibule", "north_1", "north_0", "south_1"):
        z, u0, u1, v0, v1, *_r = S.ROOMS[n]
        mood(*S.xy((u0 + u1) / 2, (v0 + v1) / 2), max(u1 - u0, v1 - v0) * .85, 4, .3)
    for n in ("north_2", "south_2", "south_3", "south_4", "court", "sanctum"):
        z, u0, u1, v0, v1, *_r = S.ROOMS[n]
        mood(*S.xy((u0 + u1) / 2, (v0 + v1) / 2), max(u1 - u0, v1 - v0) * .85, 4, .34)
    return out


def swap_layer(text, name, values):
    data = P.encode_layer(values)
    pat = re.compile(r'(name="%s"[^>]*>\s*<data[^>]*>\n)(.*?)(\n\s*</data>)' % name, re.S)
    text, n = pat.subn(lambda m: m.group(1) + data + m.group(3), text)
    assert n == 1, name
    return text


BASE_BUILD = G.build


def main():
    w = build()
    L.DOORS = []
    L.MARKERS = [dict(m) for m in L.MARKERS]
    for m in L.MARKERS:
        if m["name"] == "boss1_reveal":
            m["x"], m["y"] = S.xy(81, 102)
    # The server judges "through the door" from this point toward boss1_reveal.
    _n, p, q = GATES[0]
    L.MARKERS.append(dict(name="Den door", x=(p[0] + q[0]) / 2, y=(p[1] + q[1]) / 2, segment=1))
    D.set_pieces = dressing
    G.write(w, OUT)
    text = OUT.read_text()
    gid = len(P.MATERIALS) * P.VARIANTS + 1
    level = w["deep"]
    # Drawn level = Height + 16 - 16 * Deep.
    deep = 1 - np.floor_divide(level, 16)
    assert deep.min() >= 0 and deep.max() < 16, (level.min(), level.max())
    fine = level + 16 * deep - 16
    text = swap_layer(text, "Height", gid + fine)
    text = swap_layer(text, "Biome", gid + 48 + w["code"])
    size = w["size"]
    text = text.replace('  <objectgroup', f'''  <layer id="90" name="Deep" width="{size}" height="{size}" visible="0">
    <data encoding="base64" compression="zlib">
{P.encode_layer(gid + deep)}
    </data>
  </layer>
  <objectgroup''', 1)
    boxes, oid = [], 100000
    cy = w["g"].cy
    for n, p, q in GATES:
        count = int(math.hypot(q[0] - p[0], q[1] - p[1]) / .8) + 1
        for k in range(count + 1):
            t = k / count
            x, y = w["to_world"](p[0] + (q[0] - p[0]) * t, p[1] + (q[1] - p[1]) * t)
            half = .9 * M
            boxes.append(f'    <object id="{oid}" name="Door {n}" type="door{n}" x="{x - half:.1f}" '
                         f'y="{y - half + cy:.1f}" width="{2 * half:.0f}" height="{2 * half:.0f}" />')
            oid += 1
    text = re.sub(r'(name="Collision">\n)', lambda m: m.group(1) + "\n".join(boxes) + "\n", text, count=1)
    text = re.sub(r'nextobjectid="\d+"', f'nextobjectid="{oid}"', text)
    text = text.replace("generate_instance.py --segments 1,2,3", "build_rooms_study.py")
    OUT.write_text(text)
    # Every spawn must be walkable from the crash (doors taken as open).
    seen = np.zeros_like(w["floor"])
    gx, gy = w["gx"], w["gy"]
    seen[np.unravel_index(np.argmin(np.hypot(gx, gy)), gx.shape)] = True
    while True:
        grown = P.dilate(seen) & w["floor"] | seen
        for _ in range(40):
            grown = P.dilate(grown) & w["floor"] | grown
        if grown.sum() == seen.sum():
            break
        seen = grown
    lost = [n for n, x, y in S.SPOTS
            if not seen[np.unravel_index(np.argmin(np.hypot(gx - x, gy - y)), gx.shape)]]
    print(f"reachable {int(seen.sum())} of {int(w['floor'].sum())} tiles; spots cut off: {lost}")
    print(f"floor {int(w['floor'].sum())} tiles, levels {level[w['floor']].min()}..{level[w['floor']].max()}")


if __name__ == "__main__":
    main()
