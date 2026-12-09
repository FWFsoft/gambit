# Alien Arena design pillars

Source of truth: the "Design Pillars" and "PHILOSOPHY" docs in the team
Google Drive. The pillar statements and example applications below are
copied from there word for word. The "In practice" parts are how agents and
contributors apply them to day-to-day decisions. If the two ever disagree,
the Drive wording wins: update this file to match.

Every gameplay, balance, UI, content or art decision should be made with
these four pillars in mind, including the small ones nobody will review.

---

## 1. Strategic Crunch

> Every decision must carry weight and urgency. Design mechanics that
> encourage players to make swift yet thoughtful choices, maintaining a
> balance between strategy and action.
>
> *Example application:* Implement scenarios where players face multiple
> choices under time constraints, ensuring that each choice has meaningful
> consequences on the game's outcome. Use countdown timers, limited
> resources, and escalating challenges to sustain pressure.

**What it means (Noah, 2026-12-09; this overrides older readings)**

Strategic Crunch is a pillar simply because you don't have unlimited time
to decide which direction you are going to take, and you don't have
infinite time in the game to decide what the best build is. Limited time
forces real choices between valuable options. The focus is on providing
**value for time investment**, and **multiple options with limited time**.

Walk time between camps, or kill speed being long, in no way affects
Strategic Crunch, and is not a meaningful source of churn. Do not reach for
walk speed, pack spacing or fight length in the name of this pillar.

**Good crunch**

- Instances take ~5 minutes to clear, but rounds only last 5 minutes.
  Choosing to do an instance is a commitment: you are choosing it over
  something else.
- You have a long-cooldown move that heals your target to full, and their
  health bar is moving down rapidly.
- Valuable items are placed far away from each other on the map; you only
  have time to grab one.

**Things that hurt crunch**

- Making combat turn-based.
- Clumping everything players want together, so they can get everything
  without having to make a choice. ("Cluster it so there's less boring
  walking" is the opposite of this pillar.)

**How to apply it now: imagine the clock**

Limited time doesn't even have to exist yet. Apply the pillar by
*imagining* how time pressure would shape the choice:

1. Ask: "If I had 30 s to do this, what would I skip and what would I do?"
2. Make the skippable stuff more valuable, until it is hard to know which
   you would choose when put under the gun.
3. Build multiple paths or options now, and note that timing will need to
   be squeezed later to create the crunch.

**Not now**

- Do not tune walk speed, pack spacing, travel time, timers, kill speed or
  difficulty. Difficulty waits until the four heroes, and the way the CPU
  pilots them, look like a beta version of gameplay for one character in
  each role.
- Do not cite this pillar to push back on a design call about pace or
  layout. If you think something truly costs crunch, say it in the terms
  above: which valuable option is the player no longer choosing between?

## 2. Comradery in Competition

> Cultivate a cooperative yet competitive environment where players push
> each other to excel. Encourage teamwork while also providing
> opportunities for players to showcase their individual skills. (Think of
> the dynamic between Gimli and Legolas.)
>
> *Example application:* Avoid mechanics where players can *deny* the fun of
> others, but support metrics and group-oriented rewards based on
> individual performances. "When I win, we win."

**In practice**

- Never add a way for one player to grief or block another (stealing
  kills that end someone's combo, taking loot from someone mid-fight,
  friendly fire that ruins a play). Competition is about *outdoing*
  each other, not *undoing* each other.
- Reward individual excellence in ways that also help the team: the top
  scorer's bonus, buffs that land on allies, revives that score points.
- Make individual contribution visible: score, damage, revives,
  objectives.
- Helping a teammate should always be worth something, even when it costs
  you score.

## 3. Creative Builds & Dynamic Play

> Embrace variability in gameplay through dynamic build systems. Encourage
> players to adapt to and experiment with different builds, rewarding
> creative problem-solving and strategic use of available resources.
>
> *Example application:* Develop a wide array of abilities, items, and
> power-ups that change with each playthrough. Create synergies and combos
> that reward players for experimenting and mastering different
> playstyles. Ensure that no two playthroughs feel the same by randomizing
> elements and providing unique challenges.

**In practice**

- Prefer mechanics that interact (statuses, combos, infusion synergies)
  over isolated numbers. A new ability should combine with at least one
  existing system: effects, infusions, another character's kit.
- Avoid a single dominant build. If one option is clearly best, nerf it,
  give it a cost, or make the alternatives better.
- "Play the hand you are dealt": randomness in drops, spawns and
  objectives is good; too much control over what you get is not (the
  Risk of Rain lesson in the GDD).
- Characters should play differently, not just look different. A kit that
  plays like an existing kit is a red flag.

## 4. Clarity (Feedback and Recognition)

> Maintain visual and mechanical clarity to ensure players can quickly
> understand the game state and make informed decisions. Prioritize
> intuitive design and clear communication of game mechanics.
>
> *Example application:* Use distinct visual cues, colors, and animations
> to differentiate between various game elements and actions. Implement a
> clean UI that highlights critical information without clutter.
> Regularly playtest to identify and resolve any areas of confusion,
> ensuring that the game remains accessible and enjoyable even in the heat
> of battle.

**In practice**

- Every hit needs feedback: animation, flash, number and, eventually, sound.
  If you cannot tell an attack landed, it did not happen.
- Enemy attacks that hurt must be telegraphed (red) and dodgeable; avoid
  "random unavoidable BS".
- Readability beats spectacle: when effects pile up (several bursts on one
  landing) remove some until the important thing reads.
- Critical state is always visible: your health, ship health, the zone,
  round time, where the objectives are.
- Each element has one look: the same colour or shape always means the same
  thing.

---

## When pillars conflict

They will. For example, adding a timer (Crunch) can add clutter (Clarity).

1. Say which pillars are in tension and why, in the decision log.
2. Pick the option that serves the pillar this feature exists for, and
   keep the cost to the others small.
3. If the trade-off is big or hard to undo, ask a human before building it.

## Where the rest of the design lives

- Google Drive: GDD, CORE GAMEPLAY, COMPETITIVE PLAY, Controls/HUD, and the
  Genera and Infusion System.
- `PLAYTEST.md`: what is built, and the questions to ask in a playtest.
- `docs/design/DECISIONS.md`: design decisions made in this repository.
