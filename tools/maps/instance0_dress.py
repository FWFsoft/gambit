"""Instance 0's look: floor, height and set pieces, segment by segment.

The story each segment tells is in docs/design/INSTANCE0_NARRATIVE.md; this
is how the map generator (tools/maps/generate_instance.py) builds it. It
never changes what plays: the walkable floor, walls, pillars, doors and
spawns are the layout's (instance0_layout.py). Height is gameplay-neutral
in the engine (TerrainGrid.h: it lifts what is drawn, climbing is free),
and props are looks only (the Props layer; none of these kinds is a tether
anchor, CollisionSystem::anchorForProp).

What a segment gets:
  - its own ground materials (each has its own photo texture in the
    client, tools/maps/ground_detail.py), so its floor and palette differ;
  - height: platforms, ramps and drops, as level offsets from the base;
  - set pieces and light sources: props the client draws and lights
    (src/ArenaWorld.cpp, drawProp and sceneryLights).

DRESSED lists the segments built so far; the rest keep the plain floor.
"""

import math

import numpy as np

import instance0_layout as L

DRESSED = {1, 2, 3}

M = L.METRE_PX


# ---------------------------------------------------------------------------
# Shapes on the tile grid (gx, gy: each tile's centre in layout metres)
# ---------------------------------------------------------------------------

def disc(w, x, y, r):
    return np.hypot(w["gx"] - x, w["gy"] - y) <= r


def corridor(w, name, pad=0.0):
    """(mask, t): the corridor's floor, and how far along it each tile is
    (0 at its first point, 1 at its last)."""
    pts, width = L.CORRIDORS[name]
    gx, gy = w["gx"], w["gy"]
    lengths = [math.hypot(bx - ax, by - ay) for (ax, ay), (bx, by) in zip(pts, pts[1:])]
    total = sum(lengths)
    best = np.full(gx.shape, np.inf)
    along = np.zeros(gx.shape)
    done = 0.0
    for ((ax, ay), (bx, by)), seg in zip(zip(pts, pts[1:]), lengths):
        dx, dy = bx - ax, by - ay
        t = np.clip(((gx - ax) * dx + (gy - ay) * dy) / (dx * dx + dy * dy), 0, 1)
        d = np.hypot(gx - (ax + t * dx), gy - (ay + t * dy))
        closer = d < best
        best = np.where(closer, d, best)
        along = np.where(closer, (done + t * seg) / total, along)
        done += seg
    return best <= width / 2 + pad, along


def room(w, name, pad=0.0):
    x, y, r = L.ROOMS[name]
    return disc(w, x, y, r + pad)


# ---------------------------------------------------------------------------
# Floor and height
# ---------------------------------------------------------------------------

def floor_and_height(w, MAT):
    """Paint the dressed segments' materials into w["mat"] and their height
    into w["level"] (walkable floor only; walls keep theirs)."""
    floor = w["floor"]
    mat = w["mat"]
    rise = np.zeros(floor.shape)        # levels above the base, before smoothing

    def paint(mask, name):
        mat[mask & floor] = MAT[name]

    def lift(mask, levels):
        m = mask & floor
        rise[m] = levels if np.isscalar(levels) else levels[m]

    if 1 in DRESSED:
        # The Crest's yard: packed dirt, a beaten path to the den door.
        yard = np.zeros(floor.shape, bool)
        for n in ("yard_w", "yard_c", "yard_e", "yard_n", "yard_s", "yard_sw", "yard_nw"):
            yard |= room(w, n)
        entry, _ = corridor(w, "entry")
        den, den_t = corridor(w, "den")
        paint(yard | entry, "dust")
        paint(entry, "path")
        paint(den, "path")
        # The scrapyard (Boss 1): dark gravel, embers in the grit.
        paint(room(w, "boss1"), "scar")
        # Height: the yard's edge rooms are terraces a level up, where the
        # main yard (west, centre, east) does not reach them: three levels
        # (48 px), high enough to read as a ledge.
        main = room(w, "yard_w", -2) | room(w, "yard_c", -2) | room(w, "yard_e", -2)
        for n in ("yard_n", "yard_s", "yard_sw", "yard_nw"):
            lift(room(w, n) & ~main, 3)
        # The den steps climb to the scrapyard, raised well above the yard.
        lift(den, 4.0 * den_t)
        lift(room(w, "boss1"), 4)

    if 2 in DRESSED:
        # The Brood Pens: the yard's dirt gives way to wet floor.
        walk1, walk1_t = corridor(w, "walk1")
        pens, _ = corridor(w, "pens")
        paint(walk1, "mud")
        paint(pens, "mud")
        egg_rooms = np.zeros(floor.shape, bool)
        for n in ("pen_ne", "pen_s", "pen_nw"):
            side, side_t = corridor(w, n)
            paint(side, "mud")
            egg_rooms |= room(w, n)
            # The side passages ramp down into the sunken pens.
            lift(side & ~pens, -2.0 * side_t)
        paint(egg_rooms, "moss")
        lift(egg_rooms, -2)
        # The long walk down from the scrapyard (four levels up) to the pens.
        lift(walk1 & ~room(w, "boss1"), 4.0 * np.clip(1.0 - walk1_t / 0.45, 0.0, 1.0))
        # The Overlord's pit: a rim at floor level, a drop to a ring two
        # levels down, and its floor three down.
        bx, by, br = L.ROOMS["boss2"]
        d = np.hypot(w["gx"] - bx, w["gy"] - by)
        pit = room(w, "boss2")
        paint(pit, "marsh")
        lift(pit & (d <= br - 3.5), -2)
        lift(pit & (d <= br * 0.45), -3)


    if 3 in DRESSED:
        # The way to the altar: the pens' wet floor gives way to dark stone,
        # then to the red rock of the court.
        walk2, _ = corridor(w, "walk2")
        gate = room(w, "gate")
        gate_exit, _ = corridor(w, "gate_exit")
        paint(walk2, "rock")
        # The gate room: black basalt, embers in the grit from the bound
        # Colossus's fire.
        paint(gate | gate_exit, "scar")
        # The gate room is ringed by a ledge two levels up, open where the
        # ways in and out meet it.
        gx_, gy_, gr = L.ROOMS["gate"]
        d_gate = np.hypot(w["gx"] - gx_, w["gy"] - gy_)
        ways = corridor(w, "walk2", 2.0)[0] | corridor(w, "gate_exit", 2.0)[0]
        lift(gate & (d_gate >= gr - 4.0) & ~ways, 2)
        # The processional forks climb to the court; the stone reddens.
        for n in ("fork_n", "fork_s"):
            fork, fork_t = corridor(w, n)
            paint(fork & (fork_t < 0.5), "rock")
            paint(fork & (fork_t >= 0.5), "redrock")
            lift(fork & ~gate, 3.0 * fork_t)
        court = room(w, "court") | corridor(w, "altar")[0]
        paint(court, "redrock")
        lift(court, 3)
        # The altar: a raised dais of scorched stone in the Fiend's room.
        bx, by, br = L.ROOMS["boss3"]
        d_b3 = np.hypot(w["gx"] - bx, w["gy"] - by)
        boss3 = room(w, "boss3")
        paint(boss3, "redrock")
        lift(boss3, 3)
        paint(boss3 & (d_b3 <= 9.0), "scar")
        lift(boss3 & (d_b3 <= 9.0), 5)

    # Platforms keep a sharp edge (a ledge the client draws a lip on,
    # ArenaView::drawBlockedEdges); ramps are graded where they are laid
    # (the den steps), one level at a time.
    value = rise
    levels = np.rint(value).astype(np.int64)
    w["level"][floor] = w["level"][floor] + levels[floor]


# ---------------------------------------------------------------------------
# Set pieces and lights: (kind, x_m, y_m, props) in layout metres
# ---------------------------------------------------------------------------

def edge_spots(w, mask, every_m, rng, inset=1.4):
    """Floor spots along the walls inside `mask`, about `every_m` apart:
    where things lean against a wall. Returns [(x, y, nx, ny)]: the spot and
    the direction from the wall into the room."""
    floor, gx, gy = w["floor"], w["gx"], w["gy"]
    wall = ~floor
    near = np.zeros_like(floor)
    from generate_planet import dilate
    grown = wall.copy()
    for _ in range(2):
        grown = dilate(grown)
    near = grown & floor & mask
    ys, xs = np.nonzero(near)
    order = rng.permutation(len(xs))
    out = []
    for i in order:
        x, y = float(gx[ys[i], xs[i]]), float(gy[ys[i], xs[i]])
        if any(math.hypot(x - a, y - b) < every_m for a, b, _, _ in out):
            continue
        # Into the room: away from the wall tiles around this spot.
        y0, x0 = ys[i], xs[i]
        win = wall[max(0, y0 - 4):y0 + 5, max(0, x0 - 4):x0 + 5]
        wy_, wx_ = np.nonzero(win)
        if len(wx_) == 0:
            continue
        cx = float(gx[max(0, y0 - 4) + wy_, max(0, x0 - 4) + wx_].mean())
        cy = float(gy[max(0, y0 - 4) + wy_, max(0, x0 - 4) + wx_].mean())
        nx, ny = x - cx, y - cy
        n = math.hypot(nx, ny) or 1.0
        out.append((x, y, nx / n, ny / n))
    return out


def set_pieces(w, snap, spawn_at):
    """Props for the dressed segments. `snap(x, y)` moves a spot onto open
    floor (metres); `spawn_at(name)` is where a named spawn landed."""
    rng = np.random.default_rng(1207)
    out = []

    def put(kind, x, y, **props):
        out.append((kind, x, y, props))

    if 1 in DRESSED:
        # Burn barrels: every yard pack stands around a fire, so the yard
        # is lit where the fights are. Off to one side of the pack, on open
        # floor, never on a mob's spot.
        for pack in L.PACKS:
            if not pack["id"].startswith("1-"):
                continue
            ang = rng.uniform(0, 2 * math.pi)
            for _ in range(12):
                x, y, moved = snap(pack["x"] + math.cos(ang) * 4.5,
                                   pack["y"] + math.sin(ang) * 4.5)
                if not moved:
                    break
                ang += 0.9
            put("burn_barrel", x, y, variant=int(rng.integers(0, 4)))
        # Two by the entry, where the crew first sees the yard.
        for x, y in ((46, -9), (46, 9)):
            x, y, _ = snap(x, y)
            put("burn_barrel", x, y, variant=int(rng.integers(0, 4)))
        # The hull wall: plates torn off the crew's ship, stacked along the
        # walls of the den approach, still sparking where they were cut.
        near_den = disc(w, 160, -6, 14) | corridor(w, "den", 1.0)[0]
        for x, y, nx, ny in edge_spots(w, near_den, 3.2, rng):
            put("hull_plate", x, y, variant=int(rng.integers(0, 4)),
                width=round(nx, 3), depth=round(ny, 3))
        # The scrapyard's three heaps, where the Juggernaut's Refit climbs
        # them (EnemyBoss.cpp: a third of a turn apart, JUG_HEAP_RING from
        # where it waits). The heaps were invisible; now they are the room.
        bx, by = spawn_at("boss1")
        ring_m = 600.0 / M
        for i in range(3):
            a = 2 * math.pi * (0.25 + i / 3.0)
            put("scrap_heap", bx + math.cos(a) * ring_m, by + math.sin(a) * ring_m,
                variant=i)
        # The yard's own light: dust and firelight, dim under the fires.
        for n in ("yard_w", "yard_c", "yard_e", "yard_n", "yard_s", "yard_sw",
                  "yard_nw", "boss1"):
            x, y, r = L.ROOMS[n]
            put("ambient", x, y, variant=0, scale=r + 14.0, tall=0.5)
        for x, y in ((32, 0), (175, -5)):
            put("ambient", x, y, variant=0, scale=18.0, tall=0.5)
        # Sparking wreckage around the scrapyard's rim.
        for x, y, nx, ny in edge_spots(w, room(w, "boss1"), 7.0, rng):
            put("hull_plate", x, y, variant=int(rng.integers(0, 4)),
                width=round(nx, 3), depth=round(ny, 3))
    if 2 in DRESSED:
        # Brood sacs: clusters of glowing pods grown into the pens' walls,
        # the brood's own light. Set into the wall, never on the floor, so
        # they are never taken for the eggs (which are enemies).
        def into_wall(spots, depth_m=1.3):
            return [(x - nx * depth_m, y - ny * depth_m, nx, ny) for x, y, nx, ny in spots]

        egg_rooms = room(w, "pen_ne") | room(w, "pen_s") | room(w, "pen_nw")
        for x, y, nx, ny in into_wall(edge_spots(w, egg_rooms, 5.0, rng)):
            put("brood_sac", x, y, variant=0, width=round(nx, 3), depth=round(ny, 3))
        pens = corridor(w, "pens")[0] | corridor(w, "walk1")[0] & disc(w, 255, 140, 30)
        for x, y, nx, ny in into_wall(edge_spots(w, pens, 11.0, rng)):
            put("brood_sac", x, y, variant=0, width=round(nx, 3), depth=round(ny, 3))
        # The pit glows violet from the Overlord's own brood.
        for x, y, nx, ny in into_wall(edge_spots(w, room(w, "boss2"), 8.0, rng)):
            put("brood_sac", x, y, variant=1, width=round(nx, 3), depth=round(ny, 3))
        # Cell bars: the Coalition's old pens line the corridor walls.
        for x, y, nx, ny in edge_spots(w, corridor(w, "pens")[0], 7.0, rng):
            put("cell_bars", x - nx * 0.9, y - ny * 0.9, width=round(nx, 3), depth=round(ny, 3))
        # The pens' light: the brood's sick green; the pit's violet.
        for x, y in ((262, 60), (268, 115), (240, 150), (205, 150), (168, 150), (134, 150)):
            put("ambient", x, y, variant=1, scale=20.0, tall=0.45)
        for n in ("pen_ne", "pen_s", "pen_nw"):
            x, y, r = L.ROOMS[n]
            put("ambient", x, y, variant=1, scale=r + 8.0, tall=0.45)
        x, y, r = L.ROOMS["boss2"]
        put("ambient", x, y, variant=2, scale=r + 10.0, tall=0.5)
        put("ambient", 248, 10, variant=0, scale=16.0, tall=0.5)  # leaving the yard
    if 3 in DRESSED:
        # The gate room: molten seams in its walls, the Colossus's fire
        # drained through the stone toward the altar. In the walls, not on
        # the floor: Slag Spray's circles and the Whirls are on the floor.
        for x, y, nx, ny in edge_spots(w, room(w, "gate"), 6.0, rng):
            put("magma_seam", x - nx * 0.9, y - ny * 0.9, variant=int(rng.integers(0, 4)),
                width=round(nx, 3), depth=round(ny, 3))
        # Processional braziers along both forks, closer together as the
        # way nears the altar, and around the court.
        for n in ("fork_n", "fork_s"):
            pts, width = L.CORRIDORS[n]
            segs = list(zip(pts, pts[1:]))
            lengths = [math.hypot(bx - ax, by - ay) for (ax, ay), (bx, by) in segs]
            total = sum(lengths)
            along = 6.0
            side = 1
            while along < total - 2.0:
                done = 0.0
                for ((ax, ay), (bx, by)), seg in zip(segs, lengths):
                    if along <= done + seg:
                        u = (along - done) / seg
                        dx, dy = (bx - ax) / seg, (by - ay) / seg
                        cx, cy = ax + dx * seg * u, ay + dy * seg * u
                        break
                    done += seg
                off = (width / 2 - 1.3) * side
                x, y, _ = snap(cx - dy * off, cy + dx * off)
                t = along / total
                put("brazier", x, y, variant=0 if t < 0.5 else 1)
                side = -side
                along += 13.0 - 7.0 * t
        cx_, cy_, cr = L.ROOMS["court"]
        for k in range(4):
            a = math.pi * (0.25 + 0.5 * k)
            x, y, _ = snap(cx_ + math.cos(a) * (cr - 3.0), cy_ + math.sin(a) * (cr - 3.0))
            put("brazier", x, y, variant=1)
        # The altar: a standing stone at each corner Altar Rite's beams come
        # from (EnemyBoss.cpp, ALT_RITE_CORNER from the Fiend's home), and
        # the altar's own red light, the brightest scenery light on the map.
        hx, hy = spawn_at("boss3")
        corner = 320.0 / M
        for k in range(4):
            put("altar_stone", hx + (corner if k & 1 else -corner),
                hy + (corner if k & 2 else -corner), variant=k)
        put("altar_heart", hx, hy)
        # The light turns from cold to red the deeper you go.
        for x, y in ((24, 215), (40, 285), (75, 318)):
            put("ambient", x, y, variant=3, scale=20.0, tall=0.5)
        x, y, r = L.ROOMS["gate"]
        put("ambient", x, y, variant=3, scale=r + 8.0, tall=0.5)
        for x, y in ((185, 330), (195, 300), (190, 385)):
            put("ambient", x, y, variant=3, scale=16.0, tall=0.5)
        for x, y in ((240, 302), (232, 385), (262, 350)):
            put("ambient", x, y, variant=4, scale=18.0, tall=0.5)
        for n in ("court", "boss3"):
            x, y, r = L.ROOMS[n]
            put("ambient", x, y, variant=4, scale=r + 8.0, tall=0.5)
    return out
