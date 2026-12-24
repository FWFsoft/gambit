#!/usr/bin/env python3
"""The "what changed" half of a demo (tools/demo/capture.sh).

Lists the pull requests merged into the current branch since the last
check-in, and the design decisions logged since, then writes CHANGES.md and
index.html (the video, the contact sheet and the list on one page) into the
demo folder.

The last check-in defaults to 09:00 US Eastern on the weekday before today
(Friday's, on a Monday); --since takes a git date ("2026-12-11 09:00 -0500")
or a ref (a tag or commit) instead.
"""

import argparse
import datetime as dt
import html
import re
import subprocess
from pathlib import Path
from zoneinfo import ZoneInfo

ET = ZoneInfo("America/New_York")


def git(*args):
    return subprocess.run(["git", *args], check=True, capture_output=True,
                          text=True).stdout


def last_checkin(now):
    day = now.astimezone(ET).date() - dt.timedelta(days=1)
    while day.weekday() >= 5:  # Saturday, Sunday
        day -= dt.timedelta(days=1)
    return dt.datetime.combine(day, dt.time(9, 0), ET)


def since_args(since):
    """git log arguments for "after the last check-in", and its label."""
    if not since:
        t = last_checkin(dt.datetime.now(dt.timezone.utc))
        return [f"--since={t.isoformat()}"], t.strftime("%a %b %d, 09:00 ET")
    try:
        git("rev-parse", "--verify", "--quiet", since + "^{commit}")
        return [f"{since}..HEAD"], since
    except subprocess.CalledProcessError:
        return [f"--since={since}"], since


def merged_prs(args):
    out = git("log", "--first-parent", "--merges", "--format=%H%x1f%s%x1f%b%x1e",
              *args)
    prs = []
    for rec in out.split("\x1e"):
        rec = rec.strip()
        if not rec:
            continue
        sha, subject, body = (rec.split("\x1f") + ["", ""])[:3]
        m = re.match(r"Merge pull request #(\d+)", subject)
        if not m:
            continue  # a branch merge, not a pull request
        title = body.strip().splitlines()[0] if body.strip() else subject
        prs.append({"number": int(m.group(1)) if m else None, "title": title,
                    "sha": sha[:7]})
    return prs


def new_decisions(args):
    """Headings added to docs/design/DECISIONS.md in that range."""
    if args[0].startswith("--since="):
        base = git("rev-list", "-1", f"--before={args[0][8:]}",
                   "--first-parent", "HEAD").strip()
    else:
        base = args[0].split("..")[0]
    if not base:
        return []
    diff = git("diff", base, "HEAD", "--", "docs/design/DECISIONS.md")
    return [line[4:].strip() for line in diff.splitlines()
            if line.startswith("+## ")]


def run_facts(log_path, frames):
    text = Path(log_path).read_text(errors="replace") if log_path else ""
    facts = []
    m = re.search(r"Demo: the instance run ended \((\w+)\)", text)
    if m:
        facts.append("The run ended: " + ("the crew wiped" if m.group(1) == "wiped"
                                          else "the crew finished the instance"))
    m = re.search(r"Demo: closing after (\d+) s of play", text)
    if m:
        s = int(m.group(1))
        facts.append(f"{s // 60} min {s % 60:02d} s of play recorded "
                     f"({frames} frames, shown at 2x speed)")
    if "the crew is dead" in text:
        facts.append("The whole crew died (permadeath ends the run).")
    masks = [int(m) for m in re.findall(r"Instance: a door opens \(doors (\d+)\)", text)]
    facts.append(f"Doors open at the end: {bin(masks[-1]).count('1') if masks else 0} of 4")
    return facts


def sim_route(path):
    """The headless walk of the whole route: one line per pull, and how it
    ended."""
    p = Path(path) if path else None
    if not p or not p.exists():
        return [], []
    text = p.read_text(errors="replace")
    pulls = []
    for m in re.finditer(r"^pull (\d+): (CLEARED|WIPED|TIMED OUT) in ([\d.]+)s, "
                         r"(\d+) mobs.*?hero deaths (\d+)", text, re.M):
        pulls.append(f"Step {m.group(1)}: {m.group(2).lower()} in "
                     f"{float(m.group(3)):.0f} s, {m.group(4)} mobs, "
                     f"{m.group(5)} hero deaths")
    for m in re.finditer(r"^boss (.+?): (\w+) in ([\d.]+)s", text, re.M):
        pulls.append(f"Boss {m.group(1)}: {m.group(2)} in {float(m.group(3)):.0f} s")
    summary = []
    m = re.search(r"^  forces .*$", text, re.M)
    if m:
        summary.append(m.group(0).strip().capitalize())
    m = re.search(r"^  walk: (.*?), (\d+) dead ends", text, re.M)
    if m:
        summary.append("Walked " + m.group(1))
    return summary, pulls


VIDEO_FPS = 12   # capture.sh: frames shown per second of video
EVERY = 10       # capture.sh: one recorded frame per this many game frames
INTRO_S = 6.0    # the opening card


def read_events(path):
    """(recorded frame, text) pairs the client wrote while recording."""
    p = Path(path) if path else None
    if not p or not p.exists():
        return []
    out = []
    for line in p.read_text(errors="replace").splitlines():
        frame, _, text = line.partition("\t")
        if frame.strip().isdigit() and text.strip():
            out.append((int(frame), text.strip()))
    return out


def clock(seconds):
    return f"{int(seconds) // 60}:{int(seconds) % 60:02d}"


def srt_time(seconds):
    ms = int(round(seconds * 1000))
    return f"{ms // 3600000:02d}:{ms // 60000 % 60:02d}:{ms // 1000 % 60:02d},{ms % 1000:03d}"


def write_captions(out, events, prs, hero):
    """captions.srt: an opening card (what is new, what to watch), then a
    caption at each event. Video time = intro + recorded frame / VIDEO_FPS."""
    cues = []
    def short(t):
        return t if len(t) <= 64 else t[:61].rstrip() + "..."
    new = [short(p["title"]) for p in prs[:3]] or ["nothing merged since the last check-in"]
    if len(prs) > 3:
        new.append(f"and {len(prs) - 3} more (see the page)")
    places = []
    for _, t in events:
        if t.startswith("Into "):
            places.append(t[5:])
        elif t.startswith("Boss: "):
            places.append(t[6:].replace(" is pulled", ""))
    intro = ["What's new:"] + ["- " + n for n in new]
    intro.append(f"Watch: the CPU crew ({hero} on autopilot) runs the instance"
                 + (": " + ", ".join(places[:4]) if places else ""))
    cues.append((0.0, INTRO_S, "\n".join(intro)))
    # Events of the same moment share one caption.
    merged = []
    for frame, text in events:
        if merged and frame - merged[-1][0] <= 3:
            merged[-1] = (merged[-1][0], merged[-1][1] + "\n" + text)
        else:
            merged.append((frame, text))
    for frame, text in merged:
        t = INTRO_S + frame / VIDEO_FPS
        cues.append((t, t + 4.0, text))
    lines = []
    for i, (a, b, text) in enumerate(cues, 1):
        lines += [str(i), f"{srt_time(a)} --> {srt_time(b)}", text, ""]
    (out / "captions.srt").write_text("\n".join(lines))
    # The timeline: video time, play time, what happened.
    return [(clock(INTRO_S + f / VIDEO_FPS), clock(f * EVERY / 60.0), t)
            for f, t in events]


# The role-moment clips capture.sh records (moment_<name>.mp4): who, and
# what to watch for, so the viewer knows what each clip is trying to show.
MOMENTS = [
    ("mina", "Mina's opening burst",
     "The pilot plays Mina into a fresh pull. Watch her damage bar race "
     "ahead in the first 6 s; the OPENING BURST banner names her total."),
    ("volgore", "Volgore's fast pull",
     "The pilot plays Volgore into the same pull. Watch every enemy of the "
     "pack turn onto him in the first seconds; the CLEAN PULL banner says "
     "how many he holds."),
    ("isaac", "Isaac's save",
     "The pilot plays Isaac at the bosses until he makes a save (rare). "
     "Watch the crewmate's health bar: a hit that would have downed them "
     "leaves them standing, and the SAVE banner names who Isaac kept up."),
    ("zephyr", "Zephyr stops Boss 2's cast chain alone",
     "The pilot plays Zephyr at the Brood Overlord, and the clip is cut "
     "around a Toxic Atrophy chain he stopped all three casts of himself "
     "(the game logs who stops each). Watch the big violet cast bar: it "
     "comes three times in a row, and reads INTERRUPTED each time he "
     "kicks it or breaks the boss's poise."),
]


def moments_html(out):
    clips = [m for m in MOMENTS if (out / f"moment_{m[0]}.mp4").exists()]
    if not clips:
        return ""
    return ("<h2>Each role's moment</h2><p class=\"meta\">One short clip a "
            "role, at twice real speed, the camera on that hero. Cut around "
            "the moment the game called out.</p>" +
            "".join(f"<h3>{html.escape(t)}</h3><p>{html.escape(w)}</p>"
                    f"<video src=\"moment_{n}.mp4\" controls muted "
                    "playsinline></video>" for n, t, w in clips))


def moments_page(a, out):
    missing = [t for n, t, _ in MOMENTS
               if not (out / f"moment_{n}.mp4").exists()]
    note = ("" if not missing else "<p class=\"meta\">No clip (the moment "
            "did not happen in the time given): " +
            html.escape(", ".join(missing)) + ".</p>")
    page = f"""<!DOCTYPE html>
<html lang="en"><head><meta charset="utf-8">
<meta name="viewport" content="width=device-width, initial-scale=1">
<title>Alien Arena role moments, {html.escape(a.started[:10])}</title>
<meta name="claude:search" content="Short recorded clips from the game Alien Arena, one per hero role: a striker's opening burst, a healer's save, a tank's pull and an interrupt on a boss's chained cast. Each clip has a caption saying what to watch for. Dark page of videos.">
<style>
:root {{ color-scheme:dark; }}
* {{ box-sizing:border-box; min-width:0; }}
body {{ background:#101218; color:#e6e6ea; font:16px/1.5 system-ui,sans-serif;
       margin:0 auto; max-width:1000px; padding:24px; }}
h1 {{ font-size:24px; margin:0 0 4px; }} h2 {{ font-size:18px; margin:28px 0 8px; }}
h3 {{ font-size:15px; margin:20px 0 4px; }} p {{ margin:0 0 8px; }}
.meta {{ color:#9a9caa; }} video {{ width:100%; border-radius:6px; background:#000; }}
</style></head><body>
<h1>Each role's moment</h1>
<p class="meta">Main at {html.escape(a.commit)}, recorded {html.escape(a.started)}.
Nobody playing: the CPU pilot plays the hero named, the CPU crew the rest.</p>
{note}
{moments_html(out)}
</body></html>
"""
    (out / "index.html").write_text(page)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--since", default="")
    ap.add_argument("--out", required=True)
    ap.add_argument("--commit", required=True)
    ap.add_argument("--started", required=True)
    ap.add_argument("--hero", default="")
    ap.add_argument("--moments-only", action="store_true")
    ap.add_argument("--frames", type=int, default=0)
    ap.add_argument("--log", default="")
    ap.add_argument("--sim", default="")
    ap.add_argument("--events", default="")
    a = ap.parse_args()
    if a.moments_only:
        moments_page(a, Path(a.out))
        return

    args, label = since_args(a.since)
    prs = merged_prs(args)
    decisions = new_decisions(args)
    facts = run_facts(a.log, a.frames)
    route, steps = sim_route(a.sim)
    out = Path(a.out)
    timeline = write_captions(out, read_events(a.events), prs, a.hero)

    md = [f"# Demo at {a.commit} ({a.started})", "",
          f"Autoplay: the CPU pilot plays {a.hero}, the CPU crew the rest, "
          "one instance run from the crash site.", ""]
    md += [f"- {f}" for f in facts] + [""]
    if timeline:
        md += ["## Timeline (video time / play time)", ""]
        md += [f"- {v} / {p}: {t}" for v, p, t in timeline] + [""]
    if route:
        md += ["## The whole route (headless sim, deaths on)", ""]
        md += [f"- {r}" for r in route] + [""]
        md += [f"  - {s}" for s in steps] + [""]
    md += [f"## Merged since the last check-in ({label})", ""]
    md += [f"- #{p['number']}: {p['title']}" if p["number"] else
           f"- {p['title']} ({p['sha']})" for p in prs] or ["- Nothing merged."]
    md += ["", "## Design decisions logged since", ""]
    md += [f"- {d}" for d in decisions] or ["- None."]
    (out / "CHANGES.md").write_text("\n".join(md) + "\n")

    def li(items):
        return "".join(f"<li>{html.escape(i)}</li>" for i in items)

    pr_items = [f"#{p['number']}: {p['title']}" if p["number"] else p["title"]
                for p in prs] or ["Nothing merged."]
    timeline_html = ""
    if timeline:
        timeline_html = ("<h2>Timeline</h2><p class=\"meta\">Video time, then "
                         "play time.</p><ul>" + "".join(
                             f"<li>{v} ({p} in): {html.escape(t)}</li>"
                             for v, p, t in timeline) + "</ul>")
    route_html = ""
    if route:
        route_html = ("<h2>The whole route (headless sim, deaths on)</h2>"
                      f"<ul>{li(route)}</ul><details><summary>Every step"
                      f"</summary><ul>{li(steps)}</ul></details>")
    bosses = [("B1_iron_juggernaut", "Boss 1, the Iron Juggernaut"),
              ("B2_brood_overlord", "Boss 2, the Brood Overlord"),
              ("B3_altar_fiend", "Boss 3, the Altar Fiend")]
    clips = [(f, t) for f, t in bosses if (out / f"{f}.mp4").exists()]
    boss_html = ""
    if clips:
        boss_html = ("<h2>The bosses</h2><p class=\"meta\">The crew starts "
                     "beside each boss and fights it, at twice real speed: "
                     "a close look at each, apart from the run above.</p>" +
                     "".join(f"<h3>{html.escape(t)}</h3><video src=\"{f}.mp4\""
                             " controls muted playsinline></video>"
                             for f, t in clips))
    page = f"""<!DOCTYPE html>
<html lang="en"><head><meta charset="utf-8">
<meta name="viewport" content="width=device-width, initial-scale=1">
<title>Alien Arena demo, {html.escape(a.started[:10])}</title>
<meta name="claude:search" content="A recorded demo of the game Alien Arena with nobody playing: a video of a CPU crew playing a dungeon run to its end, a contact sheet of frames, how far a simulated crew gets through the whole dungeon, and the changes merged since the last check-in. Dark page, video on top.">
<style>
:root {{ color-scheme:dark; }}
* {{ box-sizing:border-box; min-width:0; }}
body {{ background:#101218; color:#e6e6ea; font:16px/1.5 system-ui,sans-serif;
       margin:0 auto; max-width:1000px; padding:24px; }}
h1 {{ font-size:24px; margin:0 0 4px; }} h2 {{ font-size:18px; margin:28px 0 8px; }} h3 {{ font-size:15px; margin:16px 0 6px; }}
.meta {{ color:#9a9caa; }} video, img {{ width:100%; border-radius:6px;
       background:#000; }} li {{ margin:4px 0; }}
</style></head><body>
<h1>Alien Arena demo</h1>
<p class="meta">Main at {html.escape(a.commit)}, recorded {html.escape(a.started)}.
Nobody playing: the CPU pilot plays {html.escape(a.hero)} and the CPU crew the
other three, one instance run from the crash site.</p>
<ul>{li(facts)}</ul>
<video src="demo.mp4" controls muted playsinline></video>
{timeline_html}
<h2>Through the run</h2>
<img src="contact.jpg" alt="Twelve frames from the run, in order">
{boss_html}
{moments_html(out)}
{route_html}
<h2>Merged since the last check-in ({html.escape(label)})</h2>
<ul>{li(pr_items)}</ul>
<h2>Design decisions logged since</h2>
<ul>{li(decisions or ["None."])}</ul>
</body></html>
"""
    (out / "index.html").write_text(page)


if __name__ == "__main__":
    main()
