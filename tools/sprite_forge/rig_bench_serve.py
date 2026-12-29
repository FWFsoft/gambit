"""Serve the rig bench locally, with saving.

On claude.ai the bench saves rigs to the artifact's database. Opened from
this server instead (http://localhost:8765), Save writes the rig straight to
art/models/<Name>.fit.json, the file the forge reads, and the bench loads the
saved rig back from there.

    python3 tools/sprite_forge/rig_bench_serve.py <bench dir> [port]

<bench dir> holds index.html and rigs/<Name>.json (rig_editor.py's export).
"""
import concurrent.futures
import glob
import http.server
import json
import os
import re
import subprocess
import sys
import threading
import time

REPO = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", ".."))
MODELS = os.path.join(REPO, "art", "models")
NAME = re.compile(r"^[A-Za-z][A-Za-z0-9]*$")
HERE = os.path.dirname(os.path.abspath(__file__))
PY = os.path.join(HERE, ".venv", "bin", "python")
# Mixamo downloads, kept: <Name>_<take>.fbx (raw, with fingers).
FBX_DIR = os.environ.get("MIXAMO_FBX_DIR", os.path.join(MODELS, "mocap", "fbx"))
# The actor a hero's retarget reads its rig from, when it is not the hero's
# own module (actors/<name lowercased>.py). Every hero with downloads in
# FBX_DIR is rebuilt on save.
RETARGET_ACTOR = {"Wade": "_wade_mesh"}


def has_takes(name):
    return bool(glob.glob(os.path.join(FBX_DIR, f"{name}_*.fbx")))
JOBS = {}            # hero -> {"state", "done", "total", "error", "at"}
LOCK = threading.Lock()


def rebuild(name, bench):
    """After a save: retarget every Mixamo take onto the saved rig, then
    re-export the bench's rig file, so the loops play the new rig."""
    actor = name.lower()
    mesh = RETARGET_ACTOR.get(name, actor)
    fbxs = sorted(glob.glob(os.path.join(FBX_DIR, f"{name}_*.fbx")))
    job = JOBS[name]
    job.update(total=len(fbxs) + 1, done=0)

    def one(fbx):
        take = os.path.splitext(os.path.basename(fbx))[0]
        out = os.path.join(MODELS, "mocap", take + ".json")
        r = subprocess.run([PY, "mixamo.py", mesh, fbx, out], cwd=HERE, capture_output=True, text=True)
        assert r.returncode == 0 and "wrote" in r.stdout, f"{take}: {r.stderr[-400:] or r.stdout[-400:]}"
        with LOCK:
            job["done"] += 1
    try:
        with concurrent.futures.ThreadPoolExecutor(4) as ex:
            list(ex.map(one, fbxs))
        r = subprocess.run([PY, "rig_editor.py", actor, os.path.join(bench, "rigs")], cwd=HERE,
                           capture_output=True, text=True)
        assert r.returncode == 0 and "wrote" in r.stdout, f"export: {r.stderr[-400:] or r.stdout[-400:]}"
        job.update(state="done", done=job["total"])
        print(f"rebuilt {name}: {len(fbxs)} takes", flush=True)
    except Exception as e:  # reported to the bench, not swallowed
        job.update(state="error", error=str(e))
        print(f"rebuild {name} failed: {e}", flush=True)


def fit_path(name):
    """The fit file of a hero that has a model, or None."""
    if not NAME.match(name) or not os.path.exists(os.path.join(MODELS, name + ".glb")):
        return None
    return os.path.join(MODELS, name + ".fit.json")


class Bench(http.server.SimpleHTTPRequestHandler):
    def _json(self, code, body):
        data = json.dumps(body).encode()
        self.send_response(code)
        self.send_header("Content-Type", "application/json")
        self.send_header("Cache-Control", "no-store")
        self.send_header("Content-Length", str(len(data)))
        self.end_headers()
        self.wfile.write(data)

    def do_GET(self):
        j = re.match(r"^/job/([^/]+)$", self.path.split("?")[0])
        if j:
            return self._json(200, JOBS.get(j.group(1), {"state": "none"}))
        m = re.match(r"^/saved/([^/]+)\.json$", self.path.split("?")[0])
        if not m:
            return super().do_GET()
        path = fit_path(m.group(1))
        if not path or not os.path.exists(path):
            return self._json(404, {"error": "no saved rig"})
        with open(path) as f:
            return self._json(200, json.load(f))

    def do_POST(self):
        m = re.match(r"^/save/([^/]+)$", self.path)
        path = fit_path(m.group(1)) if m else None
        if not path:
            return self._json(404, {"error": "no such hero"})
        doc = json.loads(self.rfile.read(int(self.headers.get("Content-Length", 0))))
        fit = doc.get("fit")
        assert isinstance(fit, dict) and fit, "a save carries the fit"
        for k, p in fit.items():
            assert isinstance(k, str) and len(p) == 3 and all(isinstance(c, (int, float)) for c in p), k
        out = {"name": m.group(1), "model_id": doc.get("model_id"), "saved_at": doc.get("at"),
               "height": doc.get("height"), "fit": fit}
        tmp = path + ".tmp"
        with open(tmp, "w") as f:
            json.dump(out, f, indent=2)
            f.write("\n")
        os.replace(tmp, path)
        print(f"saved {path}: {len(fit)} joints", flush=True)
        name = m.group(1)
        rebuilding = has_takes(name) and not (JOBS.get(name, {}).get("state") == "running")
        if rebuilding:
            JOBS[name] = {"state": "running", "done": 0, "total": 1, "at": time.time()}
            threading.Thread(target=rebuild, args=(name, os.getcwd()), daemon=True).start()
        return self._json(200, {"saved": os.path.relpath(path, REPO), "rebuilding": rebuilding})


if __name__ == "__main__":
    root = sys.argv[1]
    port = int(sys.argv[2]) if len(sys.argv) > 2 else 8765
    os.chdir(root)
    print(f"rig bench on http://localhost:{port}, saving to {MODELS}", flush=True)
    http.server.ThreadingHTTPServer(("127.0.0.1", port), Bench).serve_forever()
