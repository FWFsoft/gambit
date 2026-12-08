#!/usr/bin/env python3
"""Compare ArenaSim instance batches, and pick a run to show.

    python3 tools/sim_charts/compare.py base.json new.json [--hero Mina]

base.json and new.json are batch files from
`ArenaSim --instance --brain --seed 1 --seeds 8 --metrics <name>.json`
(each seed's run sits beside them as <name>.seedN.json).

Prints, for each batch: the headline metrics (mean ± 95% interval; a change
smaller than the interval is noise), then for --hero: each button's presses
a run, share of the hero's damage and DPS, the kit counters (kitNote keys,
per run), and the seed whose DPS is closest to the batch mean (the run to
bundle and show).
"""
import glob
import json
import pathlib
import sys

args = sys.argv[1:]
hero = None
if "--hero" in args:
    i = args.index("--hero")
    hero = args[i + 1]
    del args[i:i + 2]
if not args:
    sys.exit(__doc__)

batches = [json.loads(pathlib.Path(f).read_text())["metrics"] for f in args]
names = [pathlib.Path(f).stem for f in args]
keys = [k for k in batches[-1] if not k.endswith(" cleared")]
print(f"{'metric':34}" + "".join(f"{n[:16]:>22}" for n in names))
for k in keys:
    row = ""
    for m in batches:
        v = m.get(k)
        row += f"{v['mean']:12.1f} ±{v['ci95']:7.1f} " if v else f"{'-':>22}"
    print(f"{k:34}{row}")

if not hero:
    sys.exit(0)
for f, name in zip(args, names):
    seeds = sorted(glob.glob(str(pathlib.Path(f).with_suffix("")) + ".seed*.json"))
    buttons, kit, n, secs, dps = {}, {}, 0, 0.0, []
    for sf in seeds:
        for h in json.loads(pathlib.Path(sf).read_text())["heroes"]:
            if h["name"] != hero:
                continue
            n += 1
            secs += h["fightSeconds"]
            total = 0.0
            for a in h["abilities"]:
                b = buttons.setdefault(a["name"], [0, 0.0])
                b[0] += a["uses"]
                b[1] += a["damage"]
                total += a["damage"]
            dps.append((total / max(1.0, h["fightSeconds"]), sf))
            for k, v in h.get("kit", {}).items():
                kit[k] = kit.get(k, 0.0) + v
    if not n:
        print(f"\n{name}: no {hero} in its runs")
        continue
    alldmg = sum(b[1] for b in buttons.values()) or 1.0
    print(f"\n{name}: {hero}, {n} runs, per run")
    for btn, (uses, dmg) in sorted(buttons.items(), key=lambda x: -x[1][1]):
        if uses or dmg:
            print(f"  {btn:22} {uses / n:7.1f} presses {100 * dmg / alldmg:5.1f}%"
                  f" {dmg / secs:7.1f} dps")
    print("  kit: " + ", ".join(f"{k} {v / n:.1f}" for k, v in sorted(kit.items())))
    mean = sum(d for d, _ in dps) / len(dps)
    best = min(dps, key=lambda x: abs(x[0] - mean))
    print(f"  typical run (DPS {best[0]:.0f}, batch mean {mean:.0f}): {best[1]}")
