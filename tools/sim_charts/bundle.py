#!/usr/bin/env python3
"""Inline one ArenaSim metrics file into the chart viewer, for sharing.

    python3 tools/sim_charts/bundle.py run.json out.html

The output is one self-contained HTML file that opens with that run loaded.
Without bundling, open tools/sim_charts/index.html and pick the file.
"""
import json
import pathlib
import sys

if len(sys.argv) != 3:
    sys.exit(__doc__)
here = pathlib.Path(__file__).resolve().parent
page = (here / "index.html").read_text()
data = json.loads(pathlib.Path(sys.argv[1]).read_text())
if "series" not in data:
    sys.exit("no 'series' in that file: use a single-run file (name.seedN.json for batches)")
marker = '<script id="embedded" type="application/json">null</script>'
assert page.count(marker) == 1, "viewer page lost its embed marker"
blob = json.dumps(data, separators=(",", ":")).replace("</", "<\\/")
page = page.replace(marker, f'<script id="embedded" type="application/json">{blob}</script>')
pathlib.Path(sys.argv[2]).write_text(page)
print(f"wrote {sys.argv[2]} ({len(page) // 1024} KiB)")
