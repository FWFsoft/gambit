#!/usr/bin/env python3
"""Inline one ArenaSim metrics file into the chart viewer, for sharing.

    python3 tools/sim_charts/bundle.py run.json out.html ["Page title"]

The output is one self-contained HTML file that opens with that run loaded.
Without bundling, open tools/sim_charts/index.html and pick the file.
"""
import base64
import json
import pathlib
import sys

if len(sys.argv) not in (3, 4):
    sys.exit(__doc__)
here = pathlib.Path(__file__).resolve().parent
page = (here / "index.html").read_text()
data = json.loads(pathlib.Path(sys.argv[1]).read_text())
if "series" not in data:
    sys.exit("no 'series' in that file: use a single-run file (name.seedN.json for batches)")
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
