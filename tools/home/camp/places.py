"""Where the camp's files live."""

import os
import pathlib

HERE = pathlib.Path(__file__).resolve().parent
REPO = HERE.parents[2]
OUT = REPO / "assets" / "home"
# Renders and textures on the way (about 400 MB, not committed).
WORK = pathlib.Path(os.environ.get("CAMP_WORK", REPO / "build" / "camp"))
WORK.mkdir(parents=True, exist_ok=True)
