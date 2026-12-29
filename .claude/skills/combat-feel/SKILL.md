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
the `character-tuning` skill instead of hiding it in presentation. A new
ability or hero starts in the `hero-playbook`; this skill is for reacting
to how an existing one feels.

## Fit it to the hero playbook

The `hero-playbook` sets the order of work, and this skill sits inside its
Play 4, the feel review. Use the playbook here to find the cause, then fix
it in the play the cause belongs to:

- **Animation timing** (Play 2): the animation is the source of truth.
  Compress a take that is too slow; don't trim it to fit a number.
- **Effects and hit-stop** (Play 3): the `ability-fx` skill.
- **Sound** (Play 3): `docs/design/SFX.md`. The sound's attack sits on the
  contact frame.
- **Input rules** (Play 5): cancel on the hit, the buffer, GCD sweep and
  hitstop by weight are written there. A complaint like "it eats my keys"
  is checked against those rules first.

## Follow Gambit's rules while you do it

- **The human presses it.** When Noah is there, launch your best attempt
  (the client, or a tester) and ask "does this work?" before checking it
  yourself. When he is away, record it in the real game
  (`--test-mode --record`) and show a few frames, not a video.
- **What is tuned in a tester ships as tuned.** A tester must look like
  the game before anyone tunes in it, and every value it exposes is read
  from the game's config. See CLAUDE.md.
- **Pillars.** Feel work mostly serves **Clarity** (every hit has
  feedback, dangerous attacks are telegraphed). Check it does not cost
  **Comradery in Competition**: one player's effects must not bury an
  ally's hits or an enemy's telegraph. Read `docs/design/PILLARS.md`.
- **Report what moved; don't fix balance.** Feel comes before balance. Run
  `ArenaSim` on the same seeds before and after
  (`./build/ArenaSim --seed 1 --seeds 20 --metrics out.json`) and report any
  number that moved, as the playbook's Play 8 check-in. A pure presentation
  change should move nothing; if it did, you changed a rule, so say so.
  Don't start balancing unless asked.
- **Keep the record.** Save one case per real investigation in
  `docs/design/feel-cases/`, named after the hero, ability and symptom,
  using [cases/TEMPLATE.md](cases/TEMPLATE.md). Read the earlier cases
  there first. A change to how the game looks or feels also gets an
  entry in `docs/design/DECISIONS.md` (status "Built, needs review").
  Then run the `design-review` skill.
- **Tiger Style.** New trace points and debug toggles are welcome. Keep
  them behind existing debug or logging paths, and assert on states that
  must not happen, such as a success cue on a cancelled cast.
