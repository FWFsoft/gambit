#!/usr/bin/env python3
"""How a CPU Wade spent his runs: punches, combinations, why he held back.

    python3 tools/sim_charts/wade_report.py wade/s*.json [--vs mina/s*.json]

Each file is one seed's run (`ArenaSim --seed N --bots
Volgore,Isaac,Wade,Zephyr --metrics sN.json`, or a batch's
`<name>.seedN.json`). Prints a column per run and one for all of them
(counts and seconds: the mean per run). --vs adds the uptime table for the
crews that have Mina instead. Keys: docs/design/SIM_METRICS.md.
"""
import json
import pathlib
import sys

PUNCHES = [("paw", 0, "Pawing Jab (free)"), ("jab", 1, "Jab"),
           ("cross", 2, "Cross"), ("hook", 3, "Hook"),
           ("bodyJab", 5, "Body Jab"), ("bodyCross", 6, "Body Cross"),
           ("liver", 7, "Liver Shot"), ("power", 11, "Power Shot")]
OTHER = [(8, "The Final Round"), (10, "Footwork"), (12, "Guard"),
         (13, "Slip"), (14, "Go to the Corner")]


def hero(run, name):
    return next(h for h in run["heroes"] if h["name"] == name)


def uptime(run, name):
    """Per second of fight: did damage, or at least pressed or cast."""
    s = run["series"]
    me = s["heroes"][name]
    alive = damaging = idle = 0.0
    busy = set()
    for e in run["events"]:
        if e["hero"] != name:
            continue
        # The auto-attack swings by itself: it is not a press.
        if e["kind"] in ("press", "cast", "channel") and e.get("slot", -1) > 0:
            for k in range(int(e["t"]), int(e["t"] + e["dur"]) + 1):
                busy.add(k)
    presses = sum(1 for e in run["events"] if e["hero"] == name and
                  e["kind"] == "press" and e.get("slot", -1) > 0)
    for t, dt, dmg, up in zip(s["t"], s["dt"], me["damage"], me["alive"]):
        alive += up
        if dmg > 0:
            damaging += min(dt, up)
        if int(t) not in busy:
            idle += min(dt, up)
    late = [h["firstDamage"] for p in run["pullHeroes"] for h in p["heroes"]
            if h["name"] == name and h["firstDamage"] >= 0]
    lag = []
    for p in run["pullHeroes"]:
        first = [h["firstDamage"] for h in p["heroes"] if h["firstDamage"] >= 0]
        mine = [h["firstDamage"] for h in p["heroes"]
                if h["name"] == name and h["firstDamage"] >= 0]
        if first and mine:
            lag.append(mine[0] - min(first))
    h = hero(run, name)
    fight = max(1.0, h["fightSeconds"])
    dmg = sum(a["damage"] for a in h["abilities"])
    return {
        "damage a second": dmg / fight,
        "fight seconds": fight,
        "seconds dealing damage %": 100 * damaging / max(1.0, alive),
        "seconds with no button pressed %": 100 * idle / max(1.0, alive),
        "buttons pressed a minute": 60 * presses / fight,
        "moving %": 100 * h["movement"]["movingSeconds"] / fight,
        "stunned or held %": 100 * h["ccTakenSeconds"] / fight,
        "first damage, s into a pull": sum(late) / max(1, len(late)),
        "s behind the crew's first damage": sum(lag) / max(1, len(lag)),
    }


def wade(run):
    h = hero(run, "Wade")
    kit = h["kit"]
    k = lambda key: kit.get(key, 0.0)
    by = {a["slot"]: a for a in h["abilities"]}
    fight = max(1.0, h["fightSeconds"])
    pct = lambda s: 100 * s / fight
    sits = max(1.0, k("corner.sits"))
    out = {}
    dmg_all = sum(a["damage"] for a in h["abilities"]) or 1.0
    for key, slot, name in PUNCHES:
        # Not the slot's uses: a key also picks a call on the stool, and a
        # called combination in The Final Round throws a free Power Shot.
        out[f"{name}: thrown"] = k("hit." + key) + k("whiff." + key)
        out[f"{name}: hit"] = k("hit." + key)
        out[f"{name}: whiffed"] = k("whiff." + key)
        out[f"{name}: damage"] = by[slot]["damage"]
        out[f"{name}: share %"] = 100 * by[slot]["damage"] / dmg_all
    for slot, name in OTHER:
        out[f"{name}: used"] = by[slot]["uses"]
    out["Guard: damage"] = by[12]["damage"]
    out["enemies hit per hook"] = k("hook.enemiesHit") / max(1, k("hit.hook"))
    out["-- combinations"] = None
    out["called combos started"] = k("pilot.callsTried")
    out["called combos landed"] = k("combo.called")
    out["called combos he thinks he landed"] = k("pilot.callsDone")
    out["own combos started"] = k("pilot.combosTried")
    out["other real combos landed"] = k("combo.real")
    drops = sorted({x for x in kit if x.startswith("pilot.callDropped.")})
    for d in drops:
        out["call given up: " + d.split(".")[-1]] = k(d)
    out["liver shots with nothing to cash"] = k("liver.empty")
    out["Worn Down per liver shot"] = (k("liver.stacksCashed") /
                                       max(1, k("hit.liver")))
    out["-- presses"] = None
    out["punches pressed"] = k("pilot.presses")
    out["refused, and he knew"] = k("pilot.refused")
    out["refused, counted as thrown"] = k("pilot.miscounted")
    out["-- where his time went, % of the fight"] = None
    for key in sorted(x for x in kit if x.startswith("pilot.why.")):
        out[key[len("pilot.why."):] + " %"] = pct(k(key))
    out["-- gas and rounds"] = None
    out["gas spent a second"] = k("gas.spent") / fight
    out["average gas"] = k("gas.seconds") / fight
    out["gas full %"] = pct(k("gas.fullSeconds"))
    out["on top %"] = pct(k("momentum.onTopSeconds"))
    out["back foot %"] = pct(k("momentum.backFootSeconds"))
    out["slipped a hit"] = k("slip.slipped")
    out["counters landed"] = k("slip.counters")
    out["corner sits"] = k("corner.sits")
    out["stool seconds"] = k("corner.stoolSeconds")
    out["corner ticks landed"] = k("corner.ticksLanded")
    out["corner ticks lost"] = k("corner.ticksLost")
    out["round length at the sit, combat s"] = k("round.secondsAtSit") / sits
    out["tiredness at the sit %"] = 100 * k("round.fatigueAtSit") / sits
    out["tiredness while fighting %"] = (100 * k("round.fatigueSeconds") /
                                         max(1, k("round.combatSeconds")))
    pulls = [h for p in run["pullHeroes"] for h in p["heroes"]
             if h["name"] == "Wade" and h["alive"] > 0]
    out["pulls"] = len(pulls)
    out["on the stool at the crew's first hit"] = sum(
        h["stoolAtOpen"] for h in pulls)
    out["pulls with any stool time"] = sum(h["stool"] > 0 for h in pulls)
    out["knockdowns"] = k("count.knockdowns")
    out["stood up"] = k("count.beaten")
    out["seconds on the canvas"] = k("count.downSeconds")
    return out


def table(rows, names):
    keys = []
    for r in rows:
        keys += [k for k in r if k not in keys]
    width = max(len(k) for k in keys) + 1
    print(" " * width + "".join(f"{n:>9}" for n in names) + f"{'all':>10}")
    for key in keys:
        if key.startswith("--"):
            print(key[3:] + ":")
            continue
        v = [r.get(key, 0.0) for r in rows]
        print(f"{key:{width}}" + "".join(f"{x:9.1f}" for x in v) +
              f"{sum(v) / len(v):10.1f}")


def load(files):
    return [json.loads(pathlib.Path(f).read_text()) for f in files]


def main():
    args = sys.argv[1:]
    vs = []
    if "--vs" in args:
        i = args.index("--vs")
        args, vs = args[:i], args[i + 1:]
    if not args:
        sys.exit(__doc__)
    runs = load(args)
    names = [f"seed {r['seed']}" for r in runs]
    table([wade(r) for r in runs], names)
    print("\nUptime, Wade")
    table([uptime(r, "Wade") for r in runs], names)
    if vs:
        others = load(vs)
        print("\nUptime, Mina in his place")
        table([uptime(r, "Mina") for r in others],
              [f"seed {r['seed']}" for r in others])
    for label, group in (("Wade's crews", runs), ("Mina's crews", load(vs))):
        if group:
            secs = [sum(p["seconds"] for p in r["pulls"]) for r in group]
            print(f"\n{label}: {sum(r['wipes'] == 0 for r in group)}/"
                  f"{len(group)} without a wipe, "
                  f"{sum(len(r['deaths']) for r in group) / len(group):.2f} deaths, "
                  f"{sum(secs) / len(secs):.0f} s of pulls a run")


if __name__ == "__main__":
    main()
