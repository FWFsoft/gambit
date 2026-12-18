# Wipe review

Every wipe in a deaths-on batch gets a line here, with a verdict:

- **Crew mistake:** the CPU crew did something a player who knows the fight
  would not: stood in a telegraph it had time to leave, walked into one, held
  a cast through it. These are fixed in the crew brain
  (`src/CrewBrain.cpp`, `src/CrewPilot.cpp`), never by changing the enemy.
- **Fight winning:** the crew played it as well as can be asked, and the
  fight beat it anyway. These stay as they are, and are the fights'
  difficulty speaking. They are not a bug list.

Clear counts are not the goal. A wipe the crew could not have avoided is
fine, and a clear the crew got by luck is not counted as a fix.

How to read a wipe: the run report's `deaths:` block names each death, the
damage in its last 5 s and how much of it was avoidable. Then trace the pull:
`GAMBIT_SIM_CREW=<pull> GAMBIT_SIM_CREW_EVERY=6 ./build/ArenaSim --seed N`
prints the crew's spots, casts and dodge reasons ten times a second, with
any boss telegraphs in flight.

## 2026-12-18: Boss 2's Coil Spawn on Isaac (main 86f7ecd, 48 seeds)

Three wipes (seeds 3, 14, 26), one story: **Isaac died first at the Brood
Overlord**, at 75 to 91 s, and with permadeath the crew wiped without a
healer on the next pull (or, in seed 26, two pulls on). His last 5 s were
Coil Spawn Wound and Poison ticks and swings, 0 of it avoidable, with Last
Light and Rekindle ready.

**Verdict: crew mistake.** A trace of each Spawn wave (fixed-on hero,
health, distance, every 0.5 s) showed two or three of the five Spawn fixed
on Isaac, and all five losing health at the same slow rate: nobody was
killing them, they only took cleave. The crew's targeting gave the boss
+1600 and the Spawn nothing, so everyone hit the Overlord. A Spawn cannot
be taunted (it is fixed on its hero), so the tank could not take them off
him either. Isaac's Spawn were still at 40 to 70% when he died. The
fight's answer is "stack, CC, burst", and damage on a Spawn is mirrored
35% onto the Overlord, so killing them first costs little.

Fixed in `src/CrewPilot.cpp`: a Coil Spawn fixed on a living crewmate
outranks the boss, first those on whoever is lowest (how many are on them
counts for less), the weakest first, so they die one at a time. A first
version weighted the count more and left seed 6's Isaac (one Spawn on
him, three on a healthy Mina) to die; the lowest crewmate now comes first.

Same 48 seeds (deaths on), main / fixed: clears 45 / 48, deaths on pulls
12 / 0, deaths at the Brood Overlord 6 / 0, its kill 90.6 / 92.0 s
(mean). No enemy changed.

## 2026-12-15: main after #228, 48 seeds deaths on (43 clears)

Five wipes. All five began the same way: **Isaac died first**, and with
permadeath the crew went on without a healer until the next hard fight
ended the run. In three of them Isaac died one to three pulls before the
wipe. So the verdict is on Isaac's death, not on the boss that finished the
crew off. All five were crew mistakes, each a different flaw in how the crew
steps out of harm.

| Seed | Wipe | Isaac's death | Verdict | Mistake |
|---|---|---|---|---|
| 23 | Iron Juggernaut (pull 6) | pull 6 at 73 s, from full health, Rivet Spray 220 (two cones) | Crew mistake | He stepped out of the cones, was let go toward his healing spot on the far side, and walked straight back in as they landed. Zephyr, also in a cone, started a new Gale cast mid-dodge (his held button repeated) and was planted in it. |
| 38 | Iron Juggernaut (pull 6) | pull 6 at 65 s, at 41%, Rivet Spray aimed at him | Crew mistake | He was channelling a 2.5 s heal. A cast plants the hero (speed 0), and the dodge costed the walk at speed 0: "can't get out in time", so he stayed and finished the cast. A move cancels a cast; there were 1000 ms to walk 118. |
| 27 | Brood Overlord (pull 10) | pull 7 at 18 s, a Bleeder's Bloodletting pool and its bleed | Crew mistake | He walked toward a spot out of the blood pool and pushed into the Bleeder's body for four seconds. The dodge checks walls, not bodies, so it kept the same spot. |
| 44 | The Altar Fiend (pull 18) | pull 16 at 17 s, Toxic Surge 186 (six line hits) | Crew mistake | The crew brain drew the Surge lines as thin cones. They are bands 45 wide on each side. Standing 10 to 100 from the Chosen, he was inside the band and "clear" of the cone. |
| 45 | pull 16 (Altar trash) | pull 15 at 10 s, in a ground zone, health 77% to 0 over 2 s | Crew mistake | His dodge spot was 40 away. Steering only sets off again once the goal is 48 away from where it arrived, so he stood in the zone and was never moved. |

Fixes (one PR, crew brain only, no enemy numbers changed):

1. Out of a harm, the way back to the goal is checked too: if the straight
   walk crosses a telegraph that is still up, wait at the dodge spot (23).
2. While dodging, a held button cannot start a new cast; a cast already under
   way is still the dodge's call (23, Zephyr).
3. A planted caster's dodge is costed at walking pace plus 50 ms to cancel
   (38).
4. A dodge that has not moved for 250 ms bars that direction for a second and
   picks another way out (27).
5. Toxic Surge's lines are judged as the bands they are, landing on the
   channel's next whole second (44).
6. A hero still in harm sets off for the dodge spot at once and walks all
   the way: no arrival hysteresis (45), and no 16 px "close enough" short of
   a spot with 10 to spare (20, below). Waiting a telegraph out, out of
   harm, keeps the old arrival: tried with an exact arrival everywhere,
   heroes jittered round their spots, every step cancelled a cast, and the
   batch got worse (44 clears, 16 deaths).

After: the five seeds clear with no deaths. The full batch is below.

### After the fixes, same 48 seeds

| | main (#228) | after |
|---|---|---|
| Clears | 43 | 47 |
| Hero deaths on pulls | 21 | 5 |
| Wipes | 5 | 1 |

The one wipe left (seed 9, The Altar Fiend on pull 18) again began with
Isaac dying, three pulls earlier (pull 15 at 24 s: a Yard Hulk's Sweeping
Breath 66, avoidable, its slam 38 and its bleed 50). Classified below: a
crew mistake.

The random draws differ once anything changes, so a seed that wiped before
is not the same run after; the five seeds above were each checked on their
own (all clear, no deaths) as well as in the batch.

## 2026-12-16: seed 12, the pull after the Brood Overlord (pull 11), with #246

**Crew mistake, fixed** by Isaac's self-save (seeds 1-48: 48/48, deaths
5 -> 1). With the Death Coil snap (#246) seed 9
clears and the one wipe in 20 seeds moves to seed 12. It starts the same way
as the others: **Isaac dies first**, on the Brood Overlord (pull 10) at
87.2 s.

The trace (`GAMBIT_SIM_CREW=10 ./build/ArenaSim --seed 12`): Isaac drifts
from 98% to 46% over five seconds on Wound and Poison ticks (12 Wound stacks)
while he heals others. At 46% he starts a 923 ms heal next to Volgore. At
86.3 s the Overlord's slam takes him from 35% to 19% and stuns him, which
breaks the cast. He stays stunned and dies at 87.2 s. Sanctuary, Last Light,
Martyr's Vow, Answered Prayer and Rekindle were all ready. His last save was
a Sanctuary on Volgore 33 s before. None of the damage was a telegraph, so
the avoidance count shows 0.

Two crew mistakes, the same family as the 2026-12-14 note on Isaac's saves.
He stood in reach of the boss's slam beside the tank. And he started a long
heal at 46% with Wound stacking instead of saving himself first. His
Sanctuary fires under 30%, and the slam jumped him past that while stunned.

With no healer, Mina and Zephyr die to coil spawn Wound ticks ten seconds
later. Volgore kills the Overlord alone and dies on the next pack (pull 11,
4 volleys, nobody left to kick), which is the wipe the report names.

What a fix needs: Isaac keeps out of the boss's slam reach when he is not
the tank, and he saves himself before a long cast when he is under half
health with stacks on. Either change has to clear the 48-seed batch without
spending saves early, which the 2026-12-14 attempt at "low is danger" did.

## 2026-12-15: seed 9, The Altar Fiend (pull 18)

**Crew mistake.** Main after #231 still wipes here, and it starts the same
way: Isaac dies on pull 15 at 23.9 s, Mina dies on pull 16 to Blood Toll with
no healer left, and the Altar Fiend ends the run on pull 18.

Isaac's last 5 s: Sweeping Breath 66 (avoidable), bleed 50, slam 38. The
slam was a Yard Hulk's basic swing aimed at Volgore; the crew does not dodge
basic attacks, by design. The Breath is the mistake. It is a cone 300 long,
45 degrees each side, with a 1650 ms wind-up, and Isaac started inside it:

1. He was finishing a 923 ms heal while crew spacing drifted him across the
   cone. A cast that ends inside the dodge's time budget is allowed to
   finish, and it was.
2. He then stepped out, but was let go at the edge with no margin at all.
   His next step toward his healing spot (and the crew's spacing push) took
   him back over the line, he started another heal there, and the Breath
   landed on his body.

**Not fixed yet.** Five crew-brain fixes were tried. Each cleared seed 9
with no deaths, and each made the 48-seed batch worse, so none was merged:

| Try | What it did | Clears | Deaths on pulls | Wipes |
|---|---|---|---|---|
| main (#231) | | 47 | 5 | 1 (seed 9) |
| 1 | Out of any harm, wait at the dodge spot until clear by 10 px; a cast finishing in a telegraph stands still for it | 42 | 24 | 6 |
| 2 | The same, telegraphs only (not ground zones) | 44 | 16 | 4 |
| 3 | The edge wait only, telegraphs only | 44 | 16 | 4 |
| 4 | The edge wait only for a hero leaving a telegraph it dodged | 45 | 12 | 3 |
| 5 | Try 4, only in the last 1.2 s before the telegraph lands | 45 | 14 | 3 |

Why they hurt: waiting at the edge of a telegraph keeps a hero off its
goal. For a healer that means away from where it heals, standing in bleed
and wound ticks. Seed 23, pull 3 (clean on main) lost Isaac at 11.8 s in
tries 2 to 5: on main he walks off and heals himself, while with the wait he
is held 2.5 s at a long telegraph's edge and dies to ticks. The new deaths
are mostly to ticks and unavoidable hits, not to the telegraphs the wait
was for.

What a fix needs: let go at the edge without walking back in. That means
moving along the edge toward the goal, or letting the spacing push skip a
hero standing at a telegraph's edge, rather than holding the hero still.
That is the next thing to try. The wipe stays classified as a crew
mistake until then.
