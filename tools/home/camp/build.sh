#!/usr/bin/env bash
# Renders the camp and bakes it into assets/home/ (about six minutes on 4 cores).
# PY needs numpy, scipy, pillow, skia-python and OpenEXR; BPY needs bpy (the
# sprite forge's environment has it).
set -euo pipefail
cd "$(dirname "$0")"
PY=${PY:-python3}
BPY=${BPY:-../../sprite_forge/.venv/bin/python}
"$PY" textures.py
"$BPY" horizon.py
"$PY" backdrop.py
"$BPY" scene.py 2560 16 bare noseats
"$BPY" scene.py 2560 16 full
"$PY" bake.py
