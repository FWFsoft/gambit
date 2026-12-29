---
name: character-tuning
description: Tune, redesign or balance an Alien Arena hero's kit (damage numbers, cooldowns, resources, what each button is for) or its CPU pilot, measured with the instance sim, and present the run to the user as a Claude artifact with the chart viewer (line charts, ability timeline, event log). Use when asked to tune or balance a character, check whether a kit or rotation works, compare before/after numbers, or "run the sim and show me".
---

# Character tuning, design and balance

The loop: understand the intent, measure, change, measure again, show the
run, log the decision. A person reviews the numbers and the timeline, not
the diff.

## 0. Rules that always apply

- Read `docs/design/PILLARS.md` and the hero's kit sheet
  (`docs/design/<HERO>_KIT.md`). Skim the newest entries in
  `docs/design/DECISIONS.md` so you don't undo an accepted decision.
- **Intent comes from the human.** Ask what each button is *for* (build,
  cash in, spend, utility, defence) before re-tuning numbers. A button
  nobody presses is usually a missing job, not a small number.
- **Pillar 3 check:** no single dominant button. If one button is over
  ~50% of a hero's damage, or a kit button is pressed ~0 times a run, say
  so and propose a fix; don't silently tune around it.
- **Feel first, balance last** (Noah, 2026-12-29; the `/hero-playbook`).
  This skill is Plays 7 and 8 of the playbook. While the work is about how a
  move looks and feels (animation, effects, timing), don't sim every change
  and don't tune to win numbers back: sim once as a check-in before merge,
  report it, and fix balance only when asked.
- **When the work is tuning, every change gets a sim** (a human,
  2026-12-09). After a change to numbers, a pilot tree or the pilot's
  sensors, run the 8-seed batch, compare it with the last one
  (`compare.py`), republish the typical run to the artifact, and report the
  before/after in the same reply. Run kit tests in a Debug build: Release
  compiles `assert` out.
- **Every sim you report goes out as the artifact** (chart viewer, ability
  timeline, event log), not only as numbers in chat.
- Name the pillar behind each choice. Flag the calls you made on your own
  ("Calls made here, for review") in the summary and in the log.
- Ask before big, hard-to-undo trade-offs (a new resource, removing a
  mechanic, changing another hero).
- Log every change to how the game plays in `docs/design/DECISIONS.md`
  (status "Accepted (requested by a human)" if a human asked for it, else
  "Built, needs review"). Update the kit sheet and the in-game text
  (`assets/text/en.txt`, `kit.<hero>.*`).

## 1. Where things live

| What | Where |
| --- | --- |
| Kit logic (one class per hero) | `src/CharacterKits.cpp` (`<Hero>Kit`) |
| Cooldowns, GCD flag, cast times, icons | `src/ArenaData.cpp` (the hero's `KitInfo`) |
| Shared tuning constants | `include/ArenaData.h` (`Arena::Tuning`) |
| CPU rotation (behaviour tree) | `assets/ai/crew/<Hero>.xml` (read from the source tree at run time: no rebuild needed) |
| CPU sensors for the tree | `src/CrewBrain.cpp` (`rotate`, the hero's block) |
| Fallback pilot (no `--brain`) | `src/CrewPilot.cpp` (`<hero>Input`) |
| Kit counters for the sim | `sys.kitNote(playerId, "key", amount)` in the kit; listed in `docs/design/SIM_METRICS.md` |
| Unit tests for the kit | `tests/test_<hero>_kit.cpp` |
| Metric definitions | `docs/design/SIM_METRICS.md` |

Pilot gotchas: a `Cast` node returns SUCCESS even when the kit refuses
the press, so it blocks every rule below it. Gate each rule on range,
readiness (`readyN`) and resources. A rule that never fires is usually
ordered under one that always does.

## 2. Build

```bash
cmake --build build -j8          # Release: use this for the sim
cmake --build build-check -j8    # asserts on: use this for tests
(cd build-check && ctest -j4)
```

Damage tests: crits exist (5%, x1.75), so assert "x or x*1.75". Allies in
the test world can amp her hits; measure a hero's own button from
`combat.ledgers().at(id).damage[slot]`.

## 3. Measure: before, change, after

Use the session scratchpad for run files (`$S` below). One run is noise:
always a batch of 8 seeds.

```bash
./build/ArenaSim --instance --brain --seed 1 --seeds 8 --metrics $S/base.json > $S/base.txt 2>&1
# ...make the change, build, test...
./build/ArenaSim --instance --brain --seed 1 --seeds 8 --metrics $S/new.json > $S/new.txt 2>&1
python3 tools/sim_charts/compare.py $S/base.json $S/new.json --hero <Hero>
```

`compare.py` prints the batch metrics with 95% intervals (a change smaller
than the interval is noise), each button's presses, damage share and DPS,
the kit counters per run, and the **typical run**: the seed whose DPS is
closest to the batch mean. Each `<name>.txt` also has the full text
report (per-hero table, control, pack gathering, play signals).

If a question needs a number the sim doesn't count yet, add a `kitNote`
(or a ledger field) rather than guessing, document the key in
`SIM_METRICS.md`, and re-run.

## 4. Show the run as an artifact

Bundle the typical run into the chart viewer (one self-contained HTML
file: charts, per-pull table, ability timeline with icons, cast bars and
stop marks, per-ability bars with a metric drop-down, ability tooltips,
and drag-to-select a time range that scopes everything), then publish it
with the claude-artifacts tools. The run must be `metricsVersion` 3 or
later for time-scoped ability bars and tooltips, and 4 or later for the
health views (lowest health each second, damage as % of max health, the
health profile): re-run the sim if it is older.

```bash
python3 tools/sim_charts/bundle.py $S/new.seedN.json $S/<hero>-run.html "<Hero> tuning: <what changed>" --batch $S/new.json
```

- Read the artifact server's `guide` (topic `pages`) once per session
  before the first publish.
- Publish with `publish_files`: `{as: "index.html", path: "$S/<hero>-run.html"}`,
  a title matching the page title, icon `chart`. Re-running the same
  study later: republish to the same slug (pass `base_version`) instead of
  making a new artifact each time.
- Give the user the link. The artifact is private to them until they
  share it.
- If artifacts are unavailable, send the HTML with `SendUserFile`
  (display `render`) instead.

## 5. Report to the user

Keep it short and lead with the answer:

1. What changed (one line per button).
2. A before/after table: the hero's DPS (with ±), damage share of the top
   buttons, presses of the buttons the change was about, deaths.
3. What the numbers mean; anything still dominant or unused.
4. "Calls made here, for review": every number or rule you chose.
5. One line per pillar affected.
6. The artifact link.

Then commit and push (decision log, kit sheet, text, tests included).
