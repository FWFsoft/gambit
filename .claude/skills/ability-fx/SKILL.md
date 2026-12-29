---
name: ability-fx
description: Design, build and review the visual effect and timing of an ability in Alien Arena (impacts, trails, ground breaks, auras, casts) so it hits as hard as Wade's and Valthor's and matches the rest of the game. Use when asked to make, redo, improve or fix an ability's effect, its impact, its game feel or its hit-stop, or to give a whole kit its look.
---

# Ability effects

The renderer, its rules and its file map are in `docs/design/SPELL_FX.md`;
the research behind them (what WoW, Diablo, Arc System Works, Smash, 80s
anime and Riot do, eight techniques, seven recipes) is in
`docs/design/SPELL_FX_RESEARCH.md`. This skill is Play 3 of the
`/hero-playbook`: the animation sets the timing first.
Read that first. This is how to get from an idea to a move people like.

## The steps

1. **Say what the move is for.** One line: what the player should feel, and
   how loud it may be next to the hero's other moves.
2. **Mock it up** in a browser page if it is new or a big change, and get a
   yes before building it in the game.
3. **Build it** in `src/HeroFx.cpp` from existing shapes.
4. **Set the timing** (below). This does more for impact than any particle.
5. **Record it in the real game and look at it** (below).
6. **Show it early.** A private review page with one clip per move, before
   everything is finished. Say what is new.
7. **Finish:** tests, sim, `/design-review`, `DECISIONS.md`.

## An approved mock-up is the spec

Port its numbers; don't redraw it from memory. Size, colour, ray count, order
of events and hold length all count. If the mock-up's hero is drawn bigger
than the game's, scale lengths by the ratio (Wade's was x0.8).

Put a mock-up frame and a game frame of the same moment side by side before
calling it done. Wade's Power Shot was first rebuilt smaller, gold instead of
orange and without its floor light. Each change had a reason, and together
they lost the move. If you think something should differ, show both versions
and ask.

## Timing makes the hit

- **Leave the model's animation alone** unless asked. Work with the frames it
  has: hold one, linger on one, hurry through another
  (`Punch::linger`, `frameAt` in `include/PunchFx.h`).
- **Fast, stop, release.** Quick wind-up, a dead stop on contact, and then the
  burst leaves. The biggest shapes belong to the stop, the moving ones to the
  release.
- The effect's clock stops with the hero (`fx.ageMs` while he is held).
- **A defensive win needs a stop too.** A slipped blow freezes both fighters,
  shows the miss, then lets go. The hero can't be hit during a stop he didn't
  choose, and timers he needs start after it.
- **What you see is what hits.** If a shape looks like it should hurt whoever
  it covers, it should, and its size comes from the same number as the rule.
- **Everything an area hits shows its own hit.** One impact on the target and
  silence on the rest reads as "it missed", whatever the damage log says
  (the Liver cone, 2026-12-29: two hours lost to this). Each victim gets the
  research's three beats on itself (flash, blast, smoke, thrown the way the
  area travels), its own freeze (`holdHit`), and lands when the front of the
  shape reaches it, not all at once. The server sends who it hit (a kit
  moment per victim); the client never guesses.
- **The effect must not hide who it hit.** A bright wedge over a pack
  bleaches the hit flash off the bodies inside it. Keep the area's core off
  the bodies, or draw covered bodies again on top (research: "Bodies vanish
  inside fire").
- **Damage must be visible where the player looks.** Training dummies have
  3000 health and the target frame shows "-N" taken, so a hit moves a bar.
  At 100000, every hit read as no hit.
- **When the human says "it doesn't hit", ask what they can see first.**
  Check the log and the screen: a rule that works but can't be seen is a
  feel bug, not a rules bug.
- **A payoff shows what it spends.** Liver Shot: the marks above the target fly
  into the fist one by one, then get driven in. The damage lands in the same
  beats.
- The motion decides how long the move is and when control returns. The GCD on
  the bar shows exactly that moment, freezes included.
- **An area that hits is sent by the server, and drawn where it landed.**
  The server emits the shape it actually hits with, such as `fxCone` with
  its origin, direction, reach and angle, under a kit moment. The client
  draws that event in world space, at that size. Never rebuild the shape on
  the client from the hero's pose, cursor or mark count. That rule came from
  the Liver Shot cone, which did three things wrong: it followed Wade when
  he moved, jumped to half size when the mark count it depended on was lost,
  and pointed at the cursor while the damage went the other way. Check it
  by recording a hit into a pack (`GAMBIT_AT_DUMMY=pack`) and comparing who
  the server hit with what the cone covers.

## The look

- Four hard tones, ink, torn edges, eaten away instead of faded.
- **Shape follows the source.** Fire is torn. Sound is clean thin rings
  (`Kind::Wave`). Rest is slow and nearly still. Not every move is a burst.
- **Loudness is a budget.** Rank the kit from quietest to loudest and check
  the ranking holds on screen.
- **Colour means something**, the same thing all through a kit. Red is only
  for enemy attacks.
- **Colour the light too.** A white flash bleaches the shapes around it. Use
  the move's own colour (`HeroFx::punchLight`).
- Follow the fist, the hand and the travel direction that are really in the
  clip. Never guess them.

## Looks must not change the fight

If something is only there to look good (a target popping up, a shake), do it
on the client. Wade's Power Shot briefly used a real knock-up for show, and
crews won 27 of 36 runs, against 33 of 36 without it. Camera shake plays only for
the player who landed the hit.

When the design does change what a move does, measure it:
`./build/ArenaSim --bots Volgore,Isaac,Wade,Zephyr --seed 1 --seeds 8`,
before and after on the same seeds. Read runs won, not only the hero's DPS.
Runs won is a noisy number: 4 losses in 36 can be luck. Before blaming a
change, run both versions on 36 or more fresh seeds.

## Record and look

```bash
cmake --build build --target Client -j4
D=.claude/skills/ability-fx
OUT=<scratch folder> $D/capture.sh hook Wade $D/example_input.txt 8
python3 $D/sheet.py <scratch folder>/hook 195 260 6 hook.png
```

Read the picture. Then check:

- Can you still find the hero and the target at the biggest moment?
- Freeze the contact frame: does it look like a comic panel?
- Does it still read on the real map (`MODE=--instance`)?
- Does the clip show the move **doing its job**? A dodge needs a real attack to
  dodge. In the training room the grey dummy north of the start swings at
  anyone standing right next to it.
- Is anything else in the clip? The auto attack lands between presses, so cut
  the clip to the one move, or say what the extra hit is.

`--scripted` turns the CPU pilot off so `test_input.txt` drives the hero:
`WAIT n`, `KEY_DOWN x`, `KEY_UP x`, `MOUSE_MOVE x y`, `MOUSE_CLICK right`.
