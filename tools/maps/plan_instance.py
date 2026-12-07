#!/usr/bin/env python3
"""Floor plans and numbers for Instance 0, for design review.

    python3 tools/maps/plan_instance.py [--out docs/design/img]

Reads tools/maps/instance0_layout.py and writes:
  instance0_plan.png          the whole instance, the planned route and every pack
  instance0_plan_seg<N>.png   each segment up close, with aggro rings
and prints the numbers the control is checked against (forces per pull and
segment, pack spacing, walking distance along the floor).
"""
import argparse
import heapq
import math
import sys
from collections import Counter
from pathlib import Path

import numpy as np
from PIL import Image, ImageDraw, ImageFont

sys.path.insert(0, str(Path(__file__).resolve().parent))
import instance0_layout as L  # noqa: E402

REPO = Path(__file__).resolve().parents[2]
CELL = 1.0  # metres per floor-grid cell
HERO_SPEED_M = 255.0 / L.METRE_PX  # Config::Player::SPEED in metres a second

TIER_COLOUR = {
    "fodder": (150, 200, 120), "mid": (90, 170, 240), "anchor": (240, 90, 80),
    "add": (200, 160, 240), "gate": (250, 200, 60), "miniboss": (255, 120, 40),
}

# The reference's planned route (keystone.guru, +17), forces per pull as a
# share of the requirement, for comparison. Pulls 5, 8 and 15 are bosses.
REFERENCE_PULLS = [14.6, 7.2, 7.7, 12.1, 1.6, 9.9, 6.6, 1.2, 5.3, 4.9, 5.0, 5.0, 7.2, 10.4, 1.2]


def bounds():
    xs, ys = [], []
    for x, y, r in L.ROOMS.values():
        xs += [x - r, x + r]
        ys += [y - r, y + r]
    for pts, w in L.CORRIDORS.values():
        for x, y in pts:
            xs += [x - w, x + w]
            ys += [y - w, y + w]
    pad = 12
    return min(xs) - pad, min(ys) - pad, max(xs) + pad, max(ys) + pad


def floor_mask():
    x0, y0, x1, y1 = bounds()
    w, h = int((x1 - x0) / CELL) + 1, int((y1 - y0) / CELL) + 1
    gx, gy = np.meshgrid(x0 + np.arange(w) * CELL, y0 + np.arange(h) * CELL)
    floor = np.zeros((h, w), bool)
    for x, y, r in L.ROOMS.values():
        floor |= np.hypot(gx - x, gy - y) <= r
    for pts, width in L.CORRIDORS.values():
        for (ax, ay), (bx, by) in zip(pts, pts[1:]):
            dx, dy = bx - ax, by - ay
            seg = dx * dx + dy * dy
            t = np.clip(((gx - ax) * dx + (gy - ay) * dy) / seg, 0, 1)
            floor |= np.hypot(gx - (ax + t * dx), gy - (ay + t * dy)) <= width / 2
    pool = np.zeros_like(floor)
    for x, y, r in L.POOLS:
        pool |= np.hypot(gx - x, gy - y) <= r
    return floor & ~pool, pool, (x0, y0)


def walk_distances(floor, origin, sources):
    """Shortest walk on the floor grid from each source to every cell."""
    x0, y0 = origin
    h, w = floor.shape
    steps = [(-1, 0, 1), (1, 0, 1), (0, -1, 1), (0, 1, 1),
             (-1, -1, math.sqrt(2)), (1, 1, math.sqrt(2)), (-1, 1, math.sqrt(2)), (1, -1, math.sqrt(2))]

    def cell(x, y):
        cx, cy = int(round((x - x0) / CELL)), int(round((y - y0) / CELL))
        if not floor[cy, cx]:  # nudge onto the floor
            best = None
            for r in range(1, 12):
                for dy in range(-r, r + 1):
                    for dx in range(-r, r + 1):
                        if 0 <= cy + dy < h and 0 <= cx + dx < w and floor[cy + dy, cx + dx]:
                            d = dx * dx + dy * dy
                            if best is None or d < best[0]:
                                best = (d, cx + dx, cy + dy)
                if best:
                    return best[1], best[2]
        return cx, cy

    def dijkstra(sx, sy):
        dist = np.full(floor.shape, np.inf)
        sx, sy = cell(sx, sy)
        dist[sy, sx] = 0
        heap = [(0.0, sx, sy)]
        while heap:
            d, x, y = heapq.heappop(heap)
            if d > dist[y, x]:
                continue
            for dx, dy, c in steps:
                nx, ny = x + dx, y + dy
                if 0 <= nx < w and 0 <= ny < h and floor[ny, nx] and d + c < dist[ny, nx]:
                    dist[ny, nx] = d + c
                    heapq.heappush(heap, (d + c, nx, ny))
        return dist

    return {name: (dijkstra(x, y), cell) for name, (x, y) in sources.items()}


def trace(dist, cx, cy):
    """Cells from (cx, cy) back down the distance map to its source."""
    h, w = dist.shape
    path = [(cx, cy)]
    while dist[cy, cx] > 0:
        best = None
        for dx in (-1, 0, 1):
            for dy in (-1, 0, 1):
                nx, ny = cx + dx, cy + dy
                if (dx or dy) and 0 <= nx < w and 0 <= ny < h and (best is None or dist[ny, nx] < best[0]):
                    best = (dist[ny, nx], nx, ny)
        if best is None or best[0] >= dist[cy, cx]:
            break
        cx, cy = best[1], best[2]
        path.append((cx, cy))
    return path[::-1]


_ROUTE = None


def route():
    """Per planned pull: (number, label, packs, forces, mobs, xy, walk m, path in metres)."""
    global _ROUTE
    if _ROUTE is not None:
        return _ROUTE
    floor, _pool, origin = floor_mask()
    pulls = pull_list()
    sources = {f"pull{n}": xy for n, _l, _p, _f, _m, xy in pulls}
    sources["start"] = (L.ROOMS["crash"][0], L.ROOMS["crash"][1])
    dists = walk_distances(floor, origin, sources)
    out, prev = [], "start"
    for n, label, packs, forces, mobs, xy in pulls:
        dist_map, cell = dists[prev]
        cx, cy = cell(*xy)
        cells = trace(dist_map, cx, cy)
        path = [(origin[0] + x * CELL, origin[1] + y * CELL) for x, y in cells]
        out.append((n, label, packs, forces, mobs, xy, float(dist_map[cy, cx]), path))
        prev = f"pull{n}"
    _ROUTE = out
    return out


def pack_forces(pack):
    return sum(L.MOBS[m]["forces"] * n for m, n in pack["mobs"].items())


def pack_count(pack):
    return sum(pack["mobs"].values())


def pull_list():
    """Planned pulls in order: (number, label, packs, forces, mob count, (x, y))."""
    by_pull = {}
    for p in L.PACKS:
        if p["pull"] is not None:
            by_pull.setdefault(p["pull"], []).append(p)
    boss_xy = {b["key"]: (b["x"], b["y"]) for b in L.BOSSES}
    boss_name = {b["key"]: b["name"] for b in L.BOSSES}
    pulls = []
    for n in range(1, max(list(by_pull) + list(L.BOSS_PULLS)) + 1):
        packs = by_pull.get(n, [])
        forces = sum(pack_forces(p) for p in packs)
        mobs = sum(pack_count(p) for p in packs)
        if n in L.BOSS_PULLS:
            key = L.BOSS_PULLS[n]
            label = boss_name[key] + (" + trash" if packs else "")
            xy = boss_xy[key]
        else:
            label = " + ".join(p["id"] for p in packs)
            xy = (sum(p["x"] for p in packs) / len(packs), sum(p["y"] for p in packs) / len(packs))
        pulls.append((n, label, packs, forces, mobs, xy))
    return pulls


def report():
    total = sum(pack_forces(p) for p in L.PACKS)
    lines = []
    out = lines.append
    out(f"Forces on the map {total}, required {L.FORCES_REQUIRED}: "
        f"{100 * L.FORCES_REQUIRED / total:.0f}% needed (reference 81%)")
    out("")
    out("| Pull | Packs | Mobs | Forces | Running | Reference | Walk from last |")
    out("| --- | --- | --- | --- | --- | --- | --- |")
    running = 0
    seg_forces = Counter()
    for n, label, packs, forces, mobs, xy, walk, _path in route():
        running += forces
        for p in packs:
            seg_forces[int(p["id"][0])] += pack_forces(p)
        ref = REFERENCE_PULLS[n - 1] if n <= len(REFERENCE_PULLS) else None
        out(f"| {n} | {label} | {mobs} | {forces} ({100 * forces / L.FORCES_REQUIRED:.1f}%) | "
            f"{100 * running / L.FORCES_REQUIRED:.1f}% | "
            f"{'' if ref is None else f'{ref:.1f}%'} | {walk:.0f} m ({walk / HERO_SPEED_M:.0f} s) |")
    out("")
    out("Planned forces by segment: " + ", ".join(
        f"{s}: {100 * f / L.FORCES_REQUIRED:.0f}%" for s, f in sorted(seg_forces.items()))
        + " (reference 42%, 17%, 38%)")
    skippable = sum(pack_forces(p) for p in L.PACKS if p["pull"] is None)
    out(f"Skippable packs: {sum(1 for p in L.PACKS if p['pull'] is None)}, "
        f"{skippable} forces")
    sizes = sorted(pack_count(p) for p in L.PACKS)
    out(f"Packs {len(L.PACKS)} (reference 46); size median "
        f"{np.median(sizes):.0f}, range {sizes[0]}-{sizes[-1]} (reference median 3, 1-9)")
    nn = []
    for p in L.PACKS:
        d = [math.hypot(p["x"] - q["x"], p["y"] - q["y"]) for q in L.PACKS if q is not p]
        nn.append(min(d))
    out(f"Nearest pack: median {np.median(nn):.0f} m, min {min(nn):.0f} m "
        f"(aggro {L.AGGRO_M:.0f} m; target about 25 m)")
    return "\n".join(lines)


# ---------------------------------------------------------------------------
# Drawing
# ---------------------------------------------------------------------------
def font(size):
    for name in ("DejaVuSans.ttf", "/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf"):
        try:
            return ImageFont.truetype(name, size)
        except OSError:
            continue
    return ImageFont.load_default()


def render(path, view=None, scale=4.0, aggro=False, title=""):
    floor, pool, (x0, y0) = floor_mask()
    if view is None:
        vx0, vy0, vx1, vy1 = bounds()
    else:
        vx0, vy0, vx1, vy1 = view
    W, H = int((vx1 - vx0) * scale), int((vy1 - vy0) * scale) + 40
    img = Image.new("RGB", (W, H), (18, 18, 24))
    d = ImageDraw.Draw(img, "RGBA")

    def px(x, y):
        return (x - vx0) * scale, (y - vy0) * scale + 40

    # Floor.
    sub = np.zeros((H - 40, W), bool)
    ys = ((np.arange(H - 40) / scale + vy0 - y0) / CELL).astype(int)
    xs = ((np.arange(W) / scale + vx0 - x0) / CELL).astype(int)
    ok_y = (ys >= 0) & (ys < floor.shape[0])
    ok_x = (xs >= 0) & (xs < floor.shape[1])
    yy, xx = np.meshgrid(np.clip(ys, 0, floor.shape[0] - 1), np.clip(xs, 0, floor.shape[1] - 1), indexing="ij")
    sub = floor[yy, xx] & ok_y[:, None] & ok_x[None, :]
    wet = pool[yy, xx] & ok_y[:, None] & ok_x[None, :]
    arr = np.array(img)
    arr[40:][sub] = (58, 54, 60)
    arr[40:][wet] = (30, 60, 96)
    img = Image.fromarray(arr)
    d = ImageDraw.Draw(img, "RGBA")
    # Rooms named.
    f_small, f_mid, f_big = font(int(max(10, scale * 2.6))), font(int(max(11, scale * 3.2))), font(18)
    # Grid every 25 m.
    for gx in range(int(vx0 // 25) * 25, int(vx1) + 1, 25):
        a, _ = px(gx, vy0)
        d.line([(a, 40), (a, H)], fill=(255, 255, 255, 14))
    for gy in range(int(vy0 // 25) * 25, int(vy1) + 1, 25):
        _, b = px(vx0, gy)
        d.line([(0, b), (W, b)], fill=(255, 255, 255, 14))
    # Planned route.
    for *_r, trail in route():
        d.line([px(x, y) for x, y in trail[::2]], fill=(255, 255, 255, 80), width=max(2, int(scale / 2)))
    # Doors.
    for door in L.DOORS:
        a, b = px(door["x"], door["y"])
        s = 6 * scale / 4
        d.rectangle([a - s, b - 3 * s, a + s, b + 3 * s], fill=(120, 220, 255, 230))
    # Packs.
    for p in L.PACKS:
        a, b = px(p["x"], p["y"])
        if aggro:
            r = L.AGGRO_M * scale
            d.ellipse([a - r, b - r, a + r, b + r], outline=(255, 90, 80, 70), width=1)
        mobs = []
        for m, n in sorted(p["mobs"].items(), key=lambda kv: -L.MOBS[kv[0]]["forces"]):
            mobs += [m] * n
        ring = max(3.0, 1.2 + 0.55 * len(mobs)) * scale
        for i, m in enumerate(mobs):
            ang = 2 * math.pi * i / len(mobs)
            rr = 0 if len(mobs) == 1 else ring * 0.55
            mx, my = a + math.cos(ang) * rr, b + math.sin(ang) * rr
            tier = L.MOBS[m]["tier"]
            dot = scale * (1.5 if tier in ("anchor", "miniboss") else 1.0)
            d.ellipse([mx - dot, my - dot, mx + dot, my + dot], fill=TIER_COLOUR[tier] + (255,),
                      outline=(0, 0, 0, 255))
        col = (255, 255, 255, 230) if p["pull"] else (170, 170, 170, 200)
        tag = p["id"] + (f"  P{p['pull']}" if p["pull"] else "  skip")
        d.text((a + ring + 3, b - ring - 2), tag, fill=col, font=f_small)
        if "pylon" in p:
            qx, qy = px(*p["pylon"])
            s = 2.2 * scale
            d.polygon([(qx, qy - s), (qx + s, qy), (qx, qy + s), (qx - s, qy)],
                      fill=TIER_COLOUR["gate"] + (255,), outline=(0, 0, 0, 255))
        if p.get("conduits"):
            for k in range(p["conduits"]):
                ang = math.pi / 4 + k * math.pi / 2
                qx, qy = px(p["x"] + math.cos(ang) * 14, p["y"] + math.sin(ang) * 14)
                s = 2.2 * scale
                d.polygon([(qx, qy - s), (qx + s, qy), (qx, qy + s), (qx - s, qy)],
                          fill=TIER_COLOUR["gate"] + (255,), outline=(0, 0, 0, 255))
        if p.get("eggs"):
            for k in range(p["eggs"]):
                ang = 2 * math.pi * k / p["eggs"] + 0.4
                qx, qy = px(p["x"] + math.cos(ang) * 8, p["y"] + math.sin(ang) * 8)
                s = 0.8 * scale
                d.ellipse([qx - s, qy - s * 1.3, qx + s, qy + s * 1.3], fill=(230, 220, 170, 220))
    # Bosses.
    for boss in L.BOSSES:
        a, b = px(boss["x"], boss["y"])
        s = 3.5 * scale
        d.regular_polygon((a, b, s), 5, fill=(255, 60, 160, 255), outline=(0, 0, 0, 255))
        d.text((a - 4 * scale, b + s + 2), boss["name"], fill=(255, 150, 210, 255), font=f_mid)
    # Start.
    a, b = px(*L.ROOMS["crash"][:2])
    d.text((a - 18, b - 6), "CRASH", fill=(255, 170, 90, 255), font=f_mid)
    # Title and legend.
    d.rectangle([0, 0, W, 40], fill=(10, 10, 14, 255))
    d.text((10, 10), title, fill=(255, 255, 255, 255), font=f_big)
    lx = W - 560
    for i, (label, colour) in enumerate([("fodder", TIER_COLOUR["fodder"]), ("mid", TIER_COLOUR["mid"]),
                                          ("anchor", TIER_COLOUR["anchor"]), ("add / egg", TIER_COLOUR["add"]),
                                          ("gate pylon", TIER_COLOUR["gate"]), ("door", (120, 220, 255))]):
        x = lx + i * 92
        d.ellipse([x, 15, x + 10, 25], fill=colour + (255,))
        d.text((x + 14, 12), label, fill=(220, 220, 220, 255), font=font(13))
    # Scale bar.
    a, b = 10, H - 16
    d.line([(a, b), (a + 25 * scale, b)], fill=(255, 255, 255, 200), width=2)
    d.text((a + 25 * scale + 6, b - 8), "25 m", fill=(255, 255, 255, 200), font=font(13))
    img.save(path)


def mechanics_of(mob):
    return "; ".join(f"**{n}**: {what} (*{answer}*)" for n, what, answer in L.MOBS[mob]["mechanics"])


def packs_markdown():
    lines = ["# Instance 0: mobs and packs", "",
             "Generated by `tools/maps/plan_instance.py` from `tools/maps/instance0_layout.py`;",
             "do not edit by hand. Design notes and boss designs: `INSTANCE_0_PLAN.md`.", "",
             "## Mobs", "",
             "| Mob | Seg | Tier | Forces | Body (tint) | CC | Mechanics (*answer*) | Fills the role of |",
             "| --- | --- | --- | --- | --- | --- | --- | --- |"]
    for key, m in L.MOBS.items():
        body = m["body"] + (f" ({m['tint']})" if m["tint"] else "")
        cc = "immune" if m["cc_immune"] else "yes"
        lines.append(f"| {m['name']} | {m['seg']} | {m['tier']} | {m['forces']} | {body} | {cc} | "
                     f"{mechanics_of(key)} | {m['ref']} |")
    lines += ["", "## Packs", "",
              "Pull = the planned route's pull (skip = off the route; players choose their own).",
              "Answers = what the crew must manage in that pack.", "",
              "| Pack | Pull | Mobs | Forces | Answers it asks for |", "| --- | --- | --- | --- | --- |"]
    for p in L.PACKS:
        mobs = ", ".join(f"{n} {L.MOBS[m]['name']}" for m, n in p["mobs"].items())
        extras = []
        if "pylon" in p:
            extras.append("guards a Hex Pylon")
        if p.get("eggs"):
            extras.append(f"{p['eggs']} eggs")
        if p.get("conduits"):
            extras.append(f"{p['conduits']} Conduit Pylons")
        answers = sorted({a for m in p["mobs"] for _n, _w, a in L.MOBS[m]["mechanics"]})
        if p.get("eggs"):
            answers += [a for _n, _w, a in L.MOBS["hatchling"]["mechanics"]]
        lines.append(f"| {p['id']} | {p['pull'] or 'skip'} | {mobs}" + (f" ({'; '.join(extras)})" if extras else "")
                     + f" | {pack_forces(p)} | {'; '.join(answers)} |")
    lines += ["", "## Numbers", "", report(), ""]
    return "\n".join(lines)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--out", default=str(REPO / "docs" / "design" / "img"))
    args = ap.parse_args()
    out = Path(args.out)
    out.mkdir(parents=True, exist_ok=True)
    print(report())
    (REPO / "docs" / "design" / "INSTANCE_0_PACKS.md").write_text(packs_markdown())
    render(out / "instance0_plan.png", scale=3.0,
           title="Instance 0: floor plan and planned route (P = pull number)")
    views = {
        1: (-30, -75, 240, 70, "Segment 1: the Approach (yard) and boss 1"),
        2: (50, 95, 290, 205, "Segment 2: the Brood Pens and boss 2"),
        3: (85, 280, 355, 400, "Segment 3: gate room, the fork, the court and boss 3"),
    }
    for seg, (a, b, c, e, title) in views.items():
        render(out / f"instance0_plan_seg{seg}.png", view=(a, b, c, e), scale=6.5, aggro=True,
               title=title + " (red rings: 18 m aggro)")


if __name__ == "__main__":
    main()
