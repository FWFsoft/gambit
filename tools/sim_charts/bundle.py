#!/usr/bin/env python3
"""Inline one ArenaSim metrics file into the chart viewer, for sharing.

    python3 tools/sim_charts/bundle.py run.json out.html ["Page title"] [--batch batch.json]
        [--kit-seeds name.seed1.json name.seed2.json ...]

The output is one self-contained HTML file that opens with that run loaded.
Without bundling, open tools/sim_charts/index.html and pick the file.
--batch adds the --seeds batch the run came from (its means and 95%
intervals), which some cards show beside the run's own numbers.
--kit-seeds adds every hero's kit counters and pilot press rules from each
of those per-seed files, so the kit card can show batch totals beside the
run's own (the batch file itself has no kit counters).
"""
import base64
import json
import pathlib
import sys

batch = None
kit_seeds = []
if "--kit-seeds" in sys.argv:
    k = sys.argv.index("--kit-seeds")
    j = k + 1
    while j < len(sys.argv) and not sys.argv[j].startswith("--"):
        kit_seeds.append(sys.argv[j])
        j += 1
    if not kit_seeds:
        sys.exit(__doc__)
    del sys.argv[k:j]
if "--batch" in sys.argv:
    k = sys.argv.index("--batch")
    if k + 1 >= len(sys.argv):
        sys.exit(__doc__)
    batch = json.loads(pathlib.Path(sys.argv[k + 1]).read_text())
    del sys.argv[k:k + 2]
if len(sys.argv) not in (3, 4):
    sys.exit(__doc__)
here = pathlib.Path(__file__).resolve().parent
page = (here / "index.html").read_text()
data = json.loads(pathlib.Path(sys.argv[1]).read_text())
if "series" not in data:
    sys.exit("no 'series' in that file: use a single-run file (name.seedN.json for batches)")
data.pop("hits", None)  # the hit log is for scripts; the viewer never reads it
# The ability icons, inlined so the file works anywhere.
root = here.parent.parent
icons = {}
for hero in data.get("heroes", []):
    for button in hero.get("kitButtons", []):
        icon = button.get("icon")
        if icon and icon not in icons and (root / icon).is_file():
            raw = (root / icon).read_bytes()
            icons[icon] = "data:image/png;base64," + base64.b64encode(raw).decode()
data["icons"] = icons
if batch is not None:
    data["batch"] = {"seeds": batch.get("seeds"), "firstSeed": batch.get("firstSeed"),
                     "metrics": batch.get("metrics", {})}
if kit_seeds:
    # Per hero: each kit counter and each press rule, one value per seed.
    per = {}
    for n, path in enumerate(kit_seeds):
        one = json.loads(pathlib.Path(path).read_text())
        for hero in one.get("heroes", []):
            h = per.setdefault(hero["name"], {"kit": {}, "rules": {}})
            for key, v in (hero.get("kit") or {}).items():
                h["kit"].setdefault(key, [0.0] * len(kit_seeds))[n] = v
        for e in one.get("events", []):
            if e.get("kind") != "press" or not e.get("rule"):
                continue
            h = per.setdefault(e["hero"], {"kit": {}, "rules": {}})
            key = f'{e["slot"]}|{e["rule"]}'
            h["rules"].setdefault(key, [0] * len(kit_seeds))[n] += 1
    data["kitSeeds"] = {"files": [pathlib.Path(f).name for f in kit_seeds], "heroes": per}
marker = '<script id="embedded" type="application/json">null</script>'
assert page.count(marker) == 1, "viewer page lost its embed marker"
blob = json.dumps(data, separators=(",", ":")).replace("</", "<\\/")
page = page.replace(marker, f'<script id="embedded" type="application/json">{blob}</script>')
if len(sys.argv) == 4:
    import html
    page = page.replace("<title>Arena sim charts</title>",
                        f"<title>{html.escape(sys.argv[3])}</title>", 1)
pathlib.Path(sys.argv[2]).write_text(page)
print(f"wrote {sys.argv[2]} ({len(page) // 1024} KiB)")
