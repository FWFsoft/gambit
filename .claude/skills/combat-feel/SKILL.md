---
name: combat-feel
description: Diagnose and improve combat feel in Alien Arena from loose player feedback ("Volgore Q feels floaty", "hits feel soft", "it eats my keys", "healing feels empty", "fine solo, messy in a pull"), or from a selected hero, ability, animation, VFX, sound or combat system. Finds the likely cause among competing ones, makes the smallest justified presentation change, and checks that the mechanics did not change. Use for game feel, juice, impact, responsiveness and readability of actions. Not for balance or kit tuning (use character-tuning) or for making sprites (use character-art).
---

# Combat feel

The playbook lives next to this file. Start with
[Combat-Feel.md](Combat-Feel.md) and follow its five steps. Read the other
files only when the case needs them:

- [diagnosis.md](diagnosis.md): tests by action (movement, casting,
  contact, healing and utility, rotation).
- [pulls.md](pulls.md): long pulls, party readability, and keeping
  feedback separate from DPS and HPS.
- [cases/EXAMPLES.md](cases/EXAMPLES.md): worked routes for Volgore,
  Prismatic Advantage, MILES and Mina. They are fictional; the code
  decides what is true.
- [cases/TEMPLATE.md](cases/TEMPLATE.md): the case record.
- [research.md](research.md): what each source can and cannot establish.
- [tools/README.md](tools/README.md): optional replay comparison
  (`python3 .claude/skills/combat-feel/tools/compare.py base.json candidate.json`).

## When to use it

Use it when someone gives feedback on how an action feels, looks or sounds
in play, or asks to make one feel better. A short comment is enough: look
up the hero's kit doc in `docs/design/` (for example `VOLGORE_KIT.md`),
the ability's data and its runtime path yourself before asking anything.

Don't use it when the request is about numbers rather than perception
(damage, cooldowns, win rates), or when the fix is clearly a bug with one
cause. If the feedback turns out to be about a rule, say so and hand it to
the `character-tuning` skill instead of hiding it in presentation.

## Follow Gambit's rules while you do it

- **Pillars.** Feel work mostly serves **Clarity** (every hit has
  feedback, dangerous attacks are telegraphed). Check it does not cost
  **Comradery in Competition**: one player's effects must not bury an
  ally's hits or an enemy's telegraph. Read `docs/design/PILLARS.md`.
  Don't tune timing or difficulty to fix feel: the pillars say timing
  isn't tuned yet.
- **Mechanics stay fixed.** Compare before and after with `ArenaSim` on
  the same seeds (`./build/ArenaSim --seed 1 --seeds 20 --metrics out.json`).
  A presentation change should leave the numbers unchanged. If they move,
  you changed a rule: report it as a trade-off.
- **Look at it.** Use the `visual-test` skill or a client screenshot to
  see the change in the real game, with the normal camera and HUD. Show
  the user a few frames, not a video. Art changes follow
  `docs/design/ART_DIRECTION.md` and the `character-art` skill.
- **Keep the record.** Save one case per real investigation in
  `docs/design/feel-cases/`, named after the hero, ability and symptom,
  using [cases/TEMPLATE.md](cases/TEMPLATE.md). Read the earlier cases
  there first. A change to how the game looks or feels also gets an
  entry in `docs/design/DECISIONS.md` (status "Built, needs review").
  Then run the `design-review` skill.
- **Tiger Style.** New trace points and debug toggles are welcome. Keep
  them behind existing debug or logging paths, and assert on states that
  must not happen, such as a success cue on a cancelled cast.
