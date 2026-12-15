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
Breath 66, avoidable, its slam 38 and its bleed 50). **Not yet classified:**
it has not been traced. It is the next one to read.

The random draws differ once anything changes, so a seed that wiped before
is not the same run after; the five seeds above were each checked on their
own (all clear, no deaths) as well as in the batch.
