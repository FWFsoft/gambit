---
name: hero-playbook
description: The playbook for making, changing or tuning a hero's ability or kit in Alien Arena, in priority order - fantasy, animation, effects and sound, a feel review the human plays, kit fit, CPU pilot, then sims and balance. Use before any work on an ability, an animation's timing, a hero's numbers, cooldowns or GCD, a combo, a CPU pilot, a sim run or a balance question, to know which play you are in and what comes first.
---

# The hero playbook

Thirty-plus heroes will go through this. The order matters more than any one
play: **character fantasy and buttons that feel good come first; balance comes
last and never blocks them.** A balanced move that feels bad to press is
worthless; a move that feels great and is a bit strong is a good day.

Find the play you are in, finish it, show the human, then move on. A later
play never blocks an earlier one: don't hold an animation or an effect hostage
to sim numbers.

**Show it before you build it.** The human decides whether a button stays by
pressing it, so get something pressable in front of them first: a mock-up
page where a key plays the animation, the effect, the shake and the hitstop,
with the choices you're unsure of (speed, timing, size) as switches. Don't
plumb it through the server, fix tests, or think about its cost, cooldown or
resource until they've pressed it and said "keep it" (Noah, 2026-12-29: "I
could delete this ability tomorrow, and why would the gas cost have
mattered?"). Plays 1 to 4 are one loop around that mock-up. Engine work comes
after the yes.

**Keep that loop fast and cheap.** The human says something, you change the
mock-up, they press it, they say the next thing: minutes per turn, not hours.
Don't wander the codebase or reason about how it fits the engine during the
loop; pull only the assets you need (baked sprite frames, existing sounds)
into a standalone page. How to get it into the product is a separate, later
step.

## Play 1. Fantasy

One line: what should pressing this button feel like, and what moment of the
hero's fantasy is it? (Wade: a Rocky movie in one session; the jab is a tick,
the Power Shot is the knockout.) Where it sits on the kit's loudness budget,
quiet to loud. Ask the human if it isn't written in the kit sheet
(`docs/design/<HERO>_KIT.md`).

## Play 2. Animation sets the timing

- The model's animation is the source of truth for when things happen.
  Canned takes (Mixamo) play whole; the hit lands on the frame the strike
  lands, the move ends when the take ends. Don't trim a take to fit a kit
  number: change the number. (`/character-art` for the body itself.)
- **Too slow?** Compress the take: speed it up and blend, keeping its key
  moments (wind-up, contact, follow-through) and everything tied to them. The
  same mechanism plays a hero's speed-up states (Wade's Final Round, 2x).
- Expect this to change balance. That is fine (see Play 7).

## Play 3. Effects and sound on the animation's beats

- Effects: the `/ability-fx` skill; rules in `docs/design/SPELL_FX.md`,
  research in `docs/design/SPELL_FX_RESEARCH.md`. Fast, stop, release:
  hit-stop and the biggest shapes on contact, shake only for the player who
  landed it.
- Sound: `docs/design/SFX.md`. If there is a sound, its attack sits on the
  contact frame.
- Effects follow the body (the fists, the weapon in the real clip), never a
  guess.

## Play 4. The feel review: the human presses the button

This is the gate. Give the human something to press: boot the game for them
(`./build/Client --embedded`, in the background) or a Claude artifact where a
key plays the animation, effect and sound together. Ask how it feels; don't
assume. Screenshots, not videos, when you show it yourself. Iterate here until
they say it feels right.

**What they tune in a tester ships exactly as tuned** (CLAUDE.md, the most
important rule). In practice:

- **Before they tune:** the tester shows the game's real look. That means
  frames recorded from the engine (`./build/Client --embedded --training
  --autoplay <Hero> --scripted --test-mode --record 1`), real effects, real
  sounds. Not a hand-drawn stand-in. If you started simple, bring it up to
  the game's look first and say what still differs.
- **While they tune:** every control in the tester maps to a named constant
  in the game's config. The tester shows those names. When they settle on a
  value, write that number to the config, and nothing else.
- **After the port:** record the same key presses in the game and put them
  beside the tester's in one artifact. Compare them yourself before you say
  it's in, and list every difference you know of.

Wade's punch feel, December 2026, is the failure this guards against. It was
tuned on an old sprite with synthesized sparks. Ported by hand, the game
looked and played nothing like the tester.

## Play 5. Kit fit

How it chains: combos, what it builds or spends, cooldown, whether it is on
the GCD or off it, how long it locks the hero. Look at a couple of the combos
in game. If combos look slow, compress (Play 2); don't cut the motion.

Input rules every hero follows (Noah, 2026-12-29, from Wade's feel review):

- **Cancel on the hit.** Once a move connects and its damage is out, the
  next GCD move may cut its follow-through. Pressed nothing, the whole
  animation plays.
- **Locked until the hit, with a buffer.** Before the hit a press does
  nothing, except within the buffer (0.25 s for Wade): that press is kept
  and comes out on the hit. It never breaks the move in progress.
- **The GCD sweep means "press now and it goes at once."** It ends the
  moment a press would fire immediately, never at the buffer's opening.
  The buffer is a safety net for a player who is slightly early, not
  something to draw.
- **Off the GCD: no sweep, and no cancel.** A move that is not on the GCD
  shows lit (no GCD sweep on its tile), works when pressed, and does not
  interrupt the animation that is playing.
- **Hitstop by weight.** None on light hits; it starts at the medium ones
  and grows with power.

## Play 6. CPU pilot

How does the CPU play it, and where does it rank among the hero's other
tools? The pilot trees are in `assets/ai/`. A move the pilot never uses can't
be measured in Play 7.

## Play 7. Sims: does every button get pressed?

Run the instance sim (`/character-tuning` has the commands). **Every sim
result goes to the human as a Claude artifact with the chart viewer and the
world/event log** (the typical run), not just a table in chat.

1. **Press counts first.** Does the hero press each button about as often as
   it should? How often "should" is the human's call: ask, and write the
   answer in the kit sheet.
2. **Then totals against the role:** damage, healing, survivability, against
   the benchmarks for the role (striker, winger, defender). Benchmarks live in
   `docs/design/SIM_METRICS.md`; where one is missing, say so and ask.
3. **Then where the damage comes from.** Bad shapes to flag:
   - auto-attacks ~95%, buttons ~5%: why press anything?
   - filler ~90%: why use the cool spells?
   - filler ~1%, spender ~90%: the filler feels like a chore.
   Which shape is right depends on who the hero is (ultimate-heavy, uptime,
   timing, tool choice). Ask the human.

## Play 8. Balance: a check-in, not a fix order

Balance is deep and slow; do it top-down. Get the big, easy-to-move things
right first (role totals, source shares), then slice away what doesn't work.
Before a merge, check in where the hero stands and report it. **Do not start
fixing balance unless the human asks:** "he's a bit out of whack but feels
good, circle back later" is a valid outcome.

## Writing it down

- Log what changed how the game plays, looks or feels in
  `docs/design/DECISIONS.md` (`/design-review`), naming the pillar.
- When the human teaches a new rule for this kind of work, add it to the play
  it belongs to, here, so the next session has it.
