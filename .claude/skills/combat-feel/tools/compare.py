"""Compare deterministic combat exports using only the Python standard library."""
import argparse
import json
import math
import statistics
import sys
from pathlib import Path

CUES = {"visual_ms", "audio_ms"}


def unique(pairs):
    obj = {}
    for key, value in pairs:
        if key in obj:
            raise ValueError("duplicate field " + key)
        obj[key] = value
    return obj


def canonical(value):
    return json.dumps(value, sort_keys=True, allow_nan=False, separators=(",", ":"))


def number(value):
    return type(value) in (int, float) and math.isfinite(value)


def string(value):
    return type(value) is str and bool(value.strip())


def read(path):
    doc = json.loads(Path(path).read_text(encoding="utf8"), object_pairs_hook=unique)
    canonical(doc)
    if not isinstance(doc, dict) or set(doc) != {"scenario", "actor", "duration_ms", "events"}:
        raise ValueError("expected scenario, actor, duration_ms and events")
    if not all(string(doc[k]) for k in ("scenario", "actor")):
        raise ValueError("scenario and actor must be nonempty strings")
    span = doc["duration_ms"]
    events = doc["events"]
    if not number(span) or span <= 0 or not isinstance(events, list) or not events:
        raise ValueError("positive duration and nonempty event list required")
    seen = set()
    prev = -1
    for i, event in enumerate(events):
        if not isinstance(event, dict) or not all(string(event.get(k)) for k in
                ("id", "actor", "action", "kind", "target")):
            raise ValueError(f"event {i} needs id, actor, action, kind and target strings")
        key = event["id"]
        if key in seen:
            raise ValueError("duplicate event id " + key)
        seen.add(key)
        t = event.get("t_ms")
        if not number(t) or not (0 <= t < span and t >= prev):
            raise ValueError(f"{key} needs ordered time in [0, duration_ms)")
        prev = t
        if event["kind"] in ("damage", "effective_heal"):
            if not number(event.get("amount")) or event["amount"] < 0:
                raise ValueError("missing or invalid amount for " + key)
        for field in CUES.intersection(event):
            if not number(event[field]) or event[field] < 0:
                raise ValueError(f"invalid {field} for {key}")
    if not any(e["actor"] == doc["actor"] for e in events):
        raise ValueError("no events for the selected actor")
    return doc


def summarize(doc, label):
    rows = [r for r in doc["events"] if r["actor"] == doc["actor"]]
    print(f'{label}  {doc["actor"]}  {doc["duration_ms"]/1000:g} s')
    for kind, name in [("damage", "DPS"), ("effective_heal", "effective HPS")]:
        data = [r["amount"] for r in rows if r["kind"] == kind]
        print(" ", name, f'{sum(data)*1000/doc["duration_ms"]:.3f}' if data else "no rows")
    groups = {}
    for r in rows:
        groups.setdefault((r["action"], r["kind"]), []).append(r)
    for group, records in sorted(groups.items()):
        for field in sorted(CUES):
            diff = [r[field]-r["t_ms"] for r in records if field in r]
            if not diff:
                continue
            print(" ", *group, field, f'n={len(diff)}/{len(records)}',
                  f'median signed={statistics.median(diff):+.2f} ms',
                  f'max absolute={max(map(abs,diff)):.2f} ms')


def compare(a, b):
    for key in ("scenario", "actor", "duration_ms"):
        if a[key] != b[key]:
            raise ValueError("unmatched " + key)
    summarize(a, "Baseline")
    summarize(b, "Candidate")
    for i, (left, right) in enumerate(zip(a["events"], b["events"])):
        fields = sorted(set(left).union(right) - CUES)
        changed = [k for k in fields if k not in left or k not in right or
                   canonical(left[k]) != canonical(right[k])]
        if changed:
            print("DIFFERENT at row", i+1, left["id"], "/", right["id"])
            for k in changed:
                print(" ", k, left.get(k, "<missing>"), "->", right.get(k, "<missing>"))
            return 1
    if len(a["events"]) != len(b["events"]):
        print("DIFFERENT event counts", len(a["events"]), len(b["events"]))
        return 1
    print("MATCH for exported mechanics only. Perception and unlogged state remain untested.")
    return 0


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("baseline")
    parser.add_argument("candidate")
    args = parser.parse_args()
    try:
        return compare(read(args.baseline), read(args.candidate))
    except (OSError, ValueError, OverflowError) as exc:
        print("INVALID", exc, file=sys.stderr)
        return 2


if __name__ == "__main__":
    sys.exit(main())
