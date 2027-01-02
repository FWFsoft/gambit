#!/usr/bin/env python3
"""Sound audit: how busy is the mix, and what does it sound like? No audio device.

Drives the same pure rules the game uses (HitSounds, AbilitySounds) with the
game events of a real Instance 0 run, then counts the sounds that would play
and can mix them into a WAV a person can listen to.

  cmake --build build --target ArenaSim SfxAudit
  ./build/ArenaSim --seed 1 --sfx-log events.txt --sfx-listener Volgore
  tools/sprite_forge/.venv/bin/python tools/sfx/sfx_audit.py events.txt \
      --out-dir ~/dev/gambit-sfx-samples [--seconds 45]

Prints a table per configuration (sounds per second, peak simultaneous
sounds, share by kind, busiest 5 s window). With --out-dir, also writes
before.wav, after.wav (the new defaults) and after_strict.wav (tints
off, cap 3) from the busiest stretch. The listener's hero is
the local player, so that hero's own casts play at full volume, teammates'
at 40 percent, as in the game. Custom Wade and Mina sounds, the boss cues
and the music are not in the pure rules and are not mixed in.

Needs numpy (the sprite forge venv has it), ffmpeg and ffprobe.
"""
import argparse
import csv
import os
import subprocess
import sys
from collections import Counter

import numpy as np

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", ".."))
SFX = os.path.join(ROOT, "assets", "sfx")
RATE = 44100

# name: (SfxAudit arguments). "before" is the rules as they were.
CONFIGS = {
    "before (tints, blips, no cap)": ["--tints", "on", "--blip", "on", "--cap", "0"],
    "tints off": ["--tints", "off", "--blip", "on", "--cap", "0"],
    "tints mine only": ["--tints", "mine", "--blip", "on", "--cap", "0"],
    "blips off": ["--tints", "on", "--blip", "off", "--cap", "0"],
    "cap 3 only": ["--tints", "on", "--blip", "on", "--cap", "3"],
    "cap 4 only": ["--tints", "on", "--blip", "on", "--cap", "4"],
    "cap 5 only": ["--tints", "on", "--blip", "on", "--cap", "5"],
    "tints mine, cap 4": ["--tints", "mine", "--blip", "on", "--cap", "4"],
    "tints mine, cap 3": ["--tints", "mine", "--blip", "on", "--cap", "3"],
    "tints off, cap 3": ["--tints", "off", "--blip", "on", "--cap", "3"],
}
BEFORE = "before (tints, blips, no cap)"


def clip_path(bank, variant):
    if bank in ("hit", "crit", "hurt"):
        return os.path.join(SFX, f"{bank}_{variant}.ogg")
    return os.path.join(SFX, "ability", f"{bank}_{variant}.ogg")


def bank_variants(bank):
    n = 0
    while os.path.exists(clip_path(bank, n + 1)):
        n += 1
    return n


def all_banks():
    banks = ["hit", "crit", "hurt"]
    for f in sorted(os.listdir(os.path.join(SFX, "ability"))):
        b = f.rsplit("_", 1)[0]
        if b not in banks:
            banks.append(b)
    return banks


def write_durations(path):
    with open(path, "w") as out:
        for bank in all_banks():
            for v in range(1, bank_variants(bank) + 1):
                r = subprocess.run(
                    ["ffprobe", "-v", "error", "-show_entries", "format=duration",
                     "-of", "csv=p=0", clip_path(bank, v)],
                    capture_output=True, text=True, check=True)
                out.write(f"{bank} {v} {float(r.stdout.strip()):.4f}\n")


def read_timeline(path):
    rows = []
    with open(path) as f:
        for r in csv.DictReader(f):
            rows.append({"t": float(r["t_ms"]), "bank": r["bank"], "kind": r["kind"],
                         "variant": int(r["variant"]), "gain": float(r["gain"]),
                         "pan": float(r["pan"]), "local": r["local"] == "1"})
    return rows


def durations_of(path):
    d = {}
    for line in open(path):
        b, v, s = line.split()
        d[(b, int(v))] = float(s)
    return d


def window_max(times, width_ms):
    """Most sounds starting in any window of width_ms: (count, start_ms)."""
    best, best_t, j = 0, 0.0, 0
    for i, t in enumerate(times):
        while times[j] < t - width_ms:
            j += 1
        if i - j + 1 > best:
            best, best_t = i - j + 1, times[j]
    return best, best_t


def peak_overlap(rows, dur):
    ev = []
    for r in rows:
        ev.append((r["t"], 1))
        ev.append((r["t"] + dur[(r["bank"], r["variant"])] * 1000.0, -1))
    ev.sort(key=lambda e: (e[0], e[1]))
    cur = peak = 0
    for _, d in ev:
        cur += d
        peak = max(peak, cur)
    return peak


def summarize(rows, dur, total_s):
    times = sorted(r["t"] for r in rows)
    n = len(rows)
    kinds = Counter(r["kind"] for r in rows)
    per_s = Counter(int(t // 1000) for t in times)
    peak5, at = window_max(times, 5000)
    return {
        "total": n, "per_s_avg": n / total_s, "per_s_max": max(per_s.values()),
        "peak_overlap": peak_overlap(rows, dur), "busiest5": peak5,
        "busiest5_at_s": at / 1000.0, "kinds": kinds,
        "per_minute": Counter(int(t // 60000) for t in times),
    }


def busiest_window(rows, seconds):
    """Start (ms) of the window of the given length with the most sounds."""
    times = sorted(r["t"] for r in rows)
    _, start = window_max(times, seconds * 1000.0)
    return start


def decode(bank, variant, cache):
    key = (bank, variant)
    if key not in cache:
        raw = subprocess.run(
            ["ffmpeg", "-v", "error", "-i", clip_path(bank, variant), "-f", "f32le",
             "-ac", "1", "-ar", str(RATE), "-"], capture_output=True, check=True).stdout
        cache[key] = np.frombuffer(raw, dtype=np.float32)
    return cache[key]


def render(rows, start_ms, seconds, path, cache):
    """Mix the sounds in [start, start+seconds) as SDL_mixer does: per-channel
    volume (x/128), panning (far side down to 0.3 at full pan), summed and
    clipped."""
    n = int(seconds * RATE)
    buf = np.zeros((n, 2), dtype=np.float32)
    for r in rows:
        t = (r["t"] - start_ms) / 1000.0
        if t < -3.0 or t >= seconds:
            continue
        clip = decode(r["bank"], r["variant"], cache)
        vol = int(r["gain"] * 128) / 128.0
        pan = r["pan"]
        left = (1.0 - 0.7 * pan if pan > 0 else 1.0)
        right = (1.0 + 0.7 * pan if pan < 0 else 1.0)
        left, right = int(left * 255) / 255.0, int(right * 255) / 255.0
        s = int(round(t * RATE))
        a, b = max(s, 0), min(s + len(clip), n)
        if b <= a:
            continue
        seg = clip[a - s:b - s] * vol
        buf[a:b, 0] += seg * left
        buf[a:b, 1] += seg * right
    clipped = float((np.abs(buf) > 1.0).mean())
    buf = np.clip(buf, -1.0, 1.0)
    pcm = (buf * 32767).astype("<i2")
    import wave
    with wave.open(path, "wb") as w:
        w.setnchannels(2)
        w.setsampwidth(2)
        w.setframerate(RATE)
        w.writeframes(pcm.tobytes())
    return clipped, float(np.sqrt((buf ** 2).mean()))


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("events")
    ap.add_argument("--audit", default=os.path.join(ROOT, "build", "SfxAudit"))
    ap.add_argument("--work", default=os.environ.get("TMPDIR", "/tmp"))
    ap.add_argument("--out-dir")
    ap.add_argument("--seconds", type=float, default=45.0)
    ap.add_argument("--after", default="tints mine, cap 4",
                    help="which configuration after.wav renders")
    args = ap.parse_args()

    durations = os.path.join(args.work, "sfx_durations.txt")
    write_durations(durations)
    dur = durations_of(durations)
    ticks = sum(1 for l in open(args.events) if l.startswith("L "))
    total_s = ticks / 60.0

    results = {}
    for name, extra in CONFIGS.items():
        out = os.path.join(args.work, "timeline_%d.csv" % len(results))
        r = subprocess.run([args.audit, "--log", args.events, "--durations", durations,
                            "--out", out] + extra, capture_output=True, text=True)
        if r.returncode:
            sys.exit(r.stderr)
        results[name] = (read_timeline(out), r.stderr.strip())

    print(f"run length {total_s:.0f} s\n")
    order = ["shape", "tint", "blip", "hit", "crit", "hurt"]
    print(f"{'configuration':32} {'total':>6} {'avg/s':>6} {'max/s':>6} "
          f"{'peak':>5} {'best 5s':>8}  " + " ".join(f"{k:>5}" for k in order))
    for name, (rows, note) in results.items():
        s = summarize(rows, dur, total_s)
        print(f"{name:32} {s['total']:6d} {s['per_s_avg']:6.2f} {s['per_s_max']:6d} "
              f"{s['peak_overlap']:5d} {s['busiest5']:8d}  "
              + " ".join(f"{s['kinds'][k]:5d}" for k in order))
    rows, note = results[BEFORE]
    s = summarize(rows, dur, total_s)
    print(f"\nbefore: busiest 5 s window starts at {s['busiest5_at_s']:.1f} s "
          f"with {s['busiest5']} sounds; shares: "
          + ", ".join(f"{k} {100 * s['kinds'][k] / s['total']:.1f}%" for k in order))
    print("before, sounds per minute: "
          + " ".join(f"{m}:{c}" for m, c in sorted(s["per_minute"].items())))
    print("before, local (your own) casts:",
          sum(1 for r in rows if r["local"] and r["kind"] in ("shape", "blip")),
          "; teammates' casts:",
          sum(1 for r in rows if not r["local"] and r["kind"] in ("shape", "blip")))
    print("drops (before):", note)

    if args.out_dir:
        os.makedirs(args.out_dir, exist_ok=True)
        start = busiest_window(results[BEFORE][0], args.seconds)
        print(f"\nsample window: {start / 1000:.1f} s to {start / 1000 + args.seconds:.1f} s")
        cache = {}
        for label, cfg in (("before", BEFORE), ("after", args.after),
                           ("after_strict", "tints off, cap 3")):
            clipped, rms = render(results[cfg][0], start, args.seconds,
                                  os.path.join(args.out_dir, f"{label}.wav"), cache)
            print(f"{label}.wav ({cfg}): {100 * clipped:.2f}% of samples clipped, "
                  f"rms {rms:.3f}")


if __name__ == "__main__":
    main()
