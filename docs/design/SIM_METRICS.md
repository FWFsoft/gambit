# Reading the sim's metrics

`ArenaSim --seed N [--metrics out.json]` (the instance run with the crew
brain is the default; `--instance --brain` still works, and the old arena
match is `--legacy-arena`) runs the instance's pulls with the CPU crew and reports what every hero's every
button did. Use it to answer two questions before changing any tuning:

1. **Are the bots playing their heroes properly?** If they aren't, the sim
   is tuning the game for bad play. Fix the pilot first.
2. **Is the content tuned right?** Only once (1) holds.

## Where the numbers come from

- **The combat ledger** (`AbilitySystem::Ledger`, one per hero): every
  damage, heal, shield absorb, poise point and interrupt is booked to the
  button that caused it. Projectiles, zones, channels and kit timers carry
  the button with them (Storm Cell's eruption, Mina's ball in flight, the
  Hallowing pulses). Whatever no button owns goes to *(passive, guards)*.
  What a **poise break** does (its stun, silence, interrupt, Off Balance
  and anything else it sets off) goes to its own bucket, *(poise break)*,
  of the hero whose hit broke it; the break itself stays with that button.
- **Effect credit**: every effect carries who last put it on and with which
  button (`EffectInstance::creditId`, `creditSlot`). CC time, buff uptime,
  amps and mitigation from effects read it. Knocks, pulls and throws note
  the button on the enemy (`Enemy::movedBy`); a break notes the breaker
  (`Enemy::brokenBy`).
- **Threat**: everything `EnemySystem` adds to a threat table (damage,
  healing, taunts) is booked to the button acting.
- **The health ledger** (`HealthLedger`): every hit a hero takes, with its
  source. Used for death recaps.
- **The sim** (`tests/sim_metrics.h`): ready time, cancels, saves and the
  play signals below.

## Pulls

One line per pull attempt: result, time from the pull to the last kill
(or the wipe), deaths, and every hero's DPS / HPS / TPS (threat) / PPS
(poise) per second alive in that pull. Use it to see which pull a change
moved.

## The per-hero table (per second alive in a fight)

| Column | Meaning |
| --- | --- |
| DPS | damage to enemies, after armour |
| HPS | healing done |
| TPS | threat generated (damage, healing and taunts, after threat multipliers) |
| PPS | poise added |
| open% | share of it into a stunned, airborne, grappled or Off Balance enemy |
| over% | share of healing that found no missing health |
| eaten | healing eaten by heal absorbs (Leech Bite) |
| taken | damage taken |
| brk | poise breaks |
| kick h/s | interrupts: **hard** (lockout: kick or poise break) / **soft** (stun or knock, no lockout) |
| buttons | buttons pressed at least once, of the kit's (no auto-attack, no Flash) |
| fizzle/cc | casts that ended with no target or mana (the target died mid-cast) / casts crowd control stopped. A cast roots the caster; a new move order stops it (nothing is spent), a move held since before it began does not. |

## Mitigation and amps

**Mitigation**, per hero: *in* is the damage that came at them before
anything reduced it (a Weakened enemy's blow counted at full strength),
then the share kept off, by kind:

| Kind | What it is | Credited to |
| --- | --- | --- |
| kit | the hero's own damage reduction (`onTakeDamage`) | self; the button whose state did it when the kit names one (Mina's Dive, Volgore's Grit) |
| plate | Defender plate on melee hits | self, passive |
| dodge | intangible | self, passive |
| guard | a hero's guard (`onAllyAttacked`) | the guard's hero and button |
| shared | damage another hero took on (`onCreatureDamaged`) | that hero and button |
| Guard | a Guard stack spent | who put it on |
| Fortified | Fortified | who put it on |
| Weakened | Weakened on the enemy when the attack fired (not when it lands) | who put it on |
| winded | the enemy was Winded (poise) | split by each hero's share of the poise that winded it |
| infusion | the hero's infusions | self, passive |
| shield | a shield absorbed it | split across the shield's parts by what each giver put in and is still left |
| cheat death | damage past the last health point that something stopped from killing | self, passive |

Each reduction is booked exactly, step by step in the order the game
applies it: what the hit was before the step, minus what it was after.
A step that raises the damage (Vulnerable, a spent Expose) goes to
*amp on me* instead. So for every hero, always:

`in + amp on me = taken + overkill + Σ mitigated on me`

The report checks this for every hero and prints `ledger balance: ok`,
or `LEDGER OUT OF BALANCE` (the InstanceRoute test fails on it, and the
sim exits with code 3). If it ever fails, a damage path is missing from
the ledger: fix the booking, not the check.

*gave mitigation* is what that hero's buttons kept off anyone (own
included), by button; *to allies* is the part on others.

**Amps**: the extra damage multipliers added. For each hit, every
multiplier above 1 is noted with whose it was: Empowered on the attacker,
Vulnerable or a spent Expose on the enemy (who put it on), a Striker's
opening (who stunned, grabbed or knocked it up), Off Balance (the
breaker, as *poise break*), and the attacker's own kit and infusions. The
extra, `damage × (1 − 1/product)`, is split across them by each one's
share of the log of the product, so stacked amps share fairly and the
parts add up to the whole. Each multiplier is the true marginal one:
Empowered is the attacker's damage with it over without it (so a
Weakened attacker's Empowered is not overstated); Vulnerable on a
Fortified enemy is `(1 + v − f) / (1 − f)`; Sharpened (a crit chance
buff) counts at its expected value, `1 + c·(m − 1)` with it over
without, so a lucky crit is not credited to the buff. *gave amp* is what a hero's buttons added to
anyone's hits; *to allies* the part on others' hits; *got* what others
added to this hero's. Crits are not amps.

## Control

- **Enemies hard CC'd**: share of the time enemies with a target were
  stunned, grappled, airborne or being knocked, one source per enemy per
  tick (stun, then grab, then the knock-up or knock). Enemies immune to
  control (instance anchors) are left out of the share and listed apart.
  Silence is counted separately. Per hero, the CC and silence seconds each
  button held.
- **Interrupts**, per hero and button: hard (kick or poise break, with a
  lockout) and soft (a stun, grab or knock stopped the cast; credited to
  whoever's control it was, else to whoever hit it last).
- **Hard CC'd**: share of a hero's fight time stunned, grappled or
  confused, by effect and the enemy that put it on; silence apart.
- **Casts stopped**, per button, reason and source. The game reports
  every stop (`AbilitySystem::castStopSink`) with one of: `moved` (the
  player gave a new move order), `control` (stun, grapple or confuse,
  with who put it on), `silenced` (with who), `forced` (knocked, pulled
  or thrown, with who; "by the game" when a teleport or reset moved
  them), `died`, `fizzled` (the target was gone or out of reach when it
  finished) and `other`. Casts that finish count as *landed*.

- **Enemies open**: share of engaged enemy time an enemy was stunned,
  grappled, airborne or Off Balance (after a poise break). Compare it with
  each hero's **open%** (damage into an opening) in the per-hero table: a
  hero at the baseline hits openings by chance; above it, they line damage
  up with them. Per button, `intoOpening` in the JSON.
- **The pack** (ticks with 3+ engaged enemies): how many, their mean
  distance from the pack's centre, the most within 170 of one enemy, and
  **gathered %**, the share of time 3/4 of the pack was that close
  together. This is how well the crew gathers for area damage.
- **Enemies hit a press**, per hero and button: enemy hits divided by
  presses (a zone's ticks each count). An area button into a gathered
  pack reads high; 1.0 means it only ever found one. The JSON has `hits`
  and `hitTicks` (ticks with a hit) per button.
- Batch keys: `enemies open %`, `pack gathered %`, `pack spread`, and
  `<hero> into opening %`.

## Buff uptime

Per hero: every buff's share of their fight time alive and who it came
from (hero and button, in seconds). *gave heroes* and *gave enemies*: the
effects that hero's buttons kept on allies (own included) and on engaged
enemies, in seconds summed over targets. Then each debuff's share of
enemy time. Only effects (`EffectManager`) count: a kit's own state (a
stance, a charge) is not a buff here.

## The abilities table

Per button: presses, then what it did (damage, healing, threat,
mitigation given, amp given, poise, breaks, interrupts, CC and silence
seconds). **idle** is the share, and the seconds, of fight time a button
with a cooldown of 3 s or more sat off cooldown and unpressed. A defensive at 100% idle
on a hero who died is a pilot gap; a burn cooldown at 60% idle is lost
damage.

## Play signals

- **Mina:** Heat on the ball and on the Big One when spent. Low Heat at
  spend means she detonates early.
- **Zephyr:** Storm Cells, how many came after a Calm and how soon, how
  many paired with a Hurricane (the big burn), casts that fizzled.
- **Isaac:** saves (Sanctuary, Martyr's Vow, Last Light, Answered Prayer,
  Intercession), how many went on an ally above 60% health, how many went
  on an ally who then took under 15% of their health in 4 s (wasted), and
  how many still died. The target is the one the kit reports
  (`AbilitySystem::castTarget`). "Early" counts only the emergency saves
  (Sanctuary, Last Light, Answered Prayer): Martyr's Vow and Intercession
  go out ahead of the damage by design.

## Death recaps

For every death: health 5 s to 0 s before, the damage taken by source,
the biggest hit, the hero's own cooldowns that were ready, Isaac's save
cooldowns, his distance, and his last save (which, on whom, how long ago).

The recap also has the cleansable debuff stacks on them at the last tick
alive (`stacks`, and which: `debuffs`), the most in the last 5 s
(`maxStacks`), and whether Isaac's Mending light was on them then
(`mending`) or at any time in the last 5 s (`mendingIn5`), read from the
kit (`Kit::lastingHealMs`).

For each death, too, how much of the health lost in those 5 s came from
avoidable hits (below). A death that is mostly avoidable damage is a
positioning death, not a healing or tuning one.

A hit from a noted mechanic is named by it: `hexer: Venom Volley`,
`iron_juggernaut: Rivet Spray`. Hits with no mechanic keep the cause:
`thug (enemy hits)`.

## Bosses

`--instance` fights each planned pull's trash, then its boss as a step of
its own, numbered after the pull (segment 1: pulls 1 to 5, then the Iron
Juggernaut as pull 6). The boss's fight is in the text report (`boss
<name>: killed in Ns`, each mechanic, each phase) and in the JSON as
`bosses`:

- `trail`: one sample a second: health and Refit shield (shares of max
  health), energy (0 to 1), phase, Breached, Overclocked.
- `phases`: spans on the run clock: Fight, Salvage (cores are down),
  Refit (the climb included), and Breached (overlapping the Fight after a
  broken shield).
- `mechanics`: each with the answer it asks for, how many times it came,
  how often the crew gave the answer (`handled`) and how often not
  (`missed`):

| Mechanic | Handled | Missed |
| --- | --- | --- |
| Piston Stomp | stomps not leading a death | stomps that were the biggest source in a death's last 5 s |
| Salvage / Refit | Refits on the dull heap | Refits on a cored heap (Overclocked) |
| Overload Cells | cells soaked | cells left to expire |
| Breached | shields broken | shields that held for the whole Refit |
| Rivet Spray | cones that found only their own target | extra heroes caught in a cone (standing too close) |
| Oil Slick | lines nobody was in | heroes hit |
| Corroded | Corroded (a jump of 5+ Poison stacks) cleansed before it ran out | Corroded that ran its course |
| Hammer Arm | heavy swings not leading a death | heavy swings that led a death |

A `--seeds` batch adds `boss reached`, `boss killed`, `boss seconds`,
`boss deaths`, `boss refits`, `boss refits overclocked`, `boss cells soaked
%`, `boss shields broken`, `boss spray extra hits`, `boss slick hits` and
`boss health left %`. The chart viewer draws a boss card: the phases as
bands with the boss's health and shield, a per-phase table (crew DPS,
damage taken, deaths; click a row to scope every chart to it), the
mechanics table, and the fight's death recaps.

The pilots' boss duties (`src/CrewBrain.cpp`): during Refit each hero
takes the nearest cell nobody earlier in id order took; during Salvage the
tank stands past the dull heap so the boss follows him onto it; around a
boss everyone keeps 30 degrees of bearing from each other (Rivet Spray);
the boss's extra telegraphs are dodged like any other.

## Avoidable damage

How much of the crew's health went to hits they could have walked out of.
Every enemy telegraph and every enemy ground zone is noted as a danger
(`HealthLedger::Danger`) with the area it **really** hits, which is not
always the size of its drawing (Blood Toll draws a 120 circle and hits
everyone within 900; Venom Volley draws 90 and reaches 650). The hits it
lands carry its id (`HealthLedger::Entry::dangerId`). Nothing in the game
reads either.

When a telegraph starts, the sim measures each hero's way out: the
distance to walk to be clear of it (counting the hero's radius, as the
hit tests do), at their speed then, after the time they cannot move (a
swing lock; stunned, grappled, rooted or confused). A cast under way
does not count: a new move order stops it and spends nothing. A hit from it is judged:

| Verdict | Avoidable | Meaning |
| --- | --- | --- |
| walked in | yes | outside it when it started, hit anyway |
| time to walk out | yes | reaction + locked time + the walk fit in the warning |
| stood in it | yes | a ground zone that had been down long enough to walk out of from its centre |
| locked (CC) | no | the walk fit, but control held them too long; for a ground zone, control (stunned, snared, grappled, confused) caught them in it before they could have walked out, and still held them when it ticked |
| too far in | no | even free to move, the warning was too short |
| landed under them | no | a ground zone too fresh to have left yet |
| no warning | no | no telegraph (the Hex Pylon's always-on pulse) |
| taken on purpose | no | the mechanic's answer is to take it: a hero carrying Hellbrand when a Flaying Sweep starts (the sweep clears it) |
| not counted (design call) | no | the line 8 decision (2026-12-16): count only hits a player could dodge. Unstable Pulse, Blood Toll and Rattle Chains (healed through, not walked out of); Crushing Blow and Corrosive Bite on the tank (a defensive answers them). Death Coil ticks all count: since 2026-12-17 the tether bites only after a 2.5 s grace to walk out in |

A ground zone is judged at each tick: a hero who had time to leave
before control caught them stood in it; one caught before they could
have left, and still held, was locked in. Volgore snared in three Acid
Splash puddles for four seconds (seed 3) was all "stood in it" before.

A hit passed on from a crewmate (Isaac's Intercession and Martyr's Vow, the
Share the Load talent) is not judged at all: where the hero who took the
share stood had nothing to do with it. It still counts toward health lost.

The reaction allowed is 300 ms (`SimMetrics::REACTION_MS`); the report
also gives the headline at 0 and 600 ms. Only walking counts: breaking
line of sight (Venom Volley), a dash or a kick are not credited, so this
is a floor on what the crew could have avoided, and the tank walking out
of a Crushing Blow counts as avoidable (it is). A **basic** attack (an
ordinary swing or slam, marked in the table) is listed but left out of
the headline: walking away from those is kiting, not dodging a mechanic.
Shots (Spit, caster bolts) and Wound from Venoxarid pools are not
dangers yet: they count in health lost but never as avoidable.

The report prints the headline (avoidable health and its share of all
health lost; how much the mechanics did and the share of it avoidable),
a row per mechanic (hits, hits on the attack's target, damage, damage by
verdict) and each hero's avoidable share. Batch keys: `avoidable % of
taken`, `avoidable % of mechanic dmg`, `mechanic % of taken`, `avoidable
hits`, `avoidable hits /min` (per minute of pull), `deaths mostly
avoidable` (over half the last 5 s) and `<Hero> avoidable % of taken`.
The JSON (`metricsVersion` 5) has `avoidance`: the totals, every hit
from a danger with its time on the fight clock (`t`), verdict, warning,
locked and walk times, and `lostBySecond` (each hero's health lost, any
cause, per whole second of the fight clock); each death has `avoidable`
and `lastFive`. The chart viewer's **Avoidable damage** card reads them,
scoped to the view and the dragged time range; bundle with `--batch
out.json` to show the batch's means beside the run.

The crew's pilots step out (`CrewBrain::dodge`, decision log
2026-12-09): 300 ms after a non-basic telegraph shows, a hero inside its
true area walks to the nearest clear spot within 240 px, if it can get
there before it lands, and does not walk back in while it is up; out of
an enemy's ground zone at once. Basic swings and slams are not dodged,
nor is anything nobody could leave within 240 px (Blood Toll's 900). So
what is still avoidable is mostly what they could not reach in time:
read a mechanic's leftover share as how fair its warning is.

## Reading them together

| What you see | What it suggests |
| --- | --- |
| No deaths, Isaac uses few of his buttons | too easy |
| Deaths, Isaac uses every button, saves do real healing or prevention | too hard, or a mechanic is not handled |
| Deaths with saves ready, or saves spent on healthy allies just before | Isaac's pilot: timing or targeting |
| Deaths with the hero's own defensive ready | that hero's pilot |
| Low DPS with low open% | not lining up with poise-break windows |
| A Playmaker's CC seconds high but little amp from *opening* | the crew is not hitting the opening |
| A button idle for long with little done when pressed | cut it from the tree, or the button is weak |
| High mitigation % on the tank from plate alone | the tank's active defensives are not doing the work |
| A buff with low uptime from its owner's button | the pilot presses it late or rarely |
| Casts stopped by an enemy's control | the crew is not kicking or breaking that enemy |
| Damage spread onto the anchor while casters live | target choice |
| Many fizzles on Zephyr | casting at enemies about to die |
| Storm Cells without a Calm before them | his cycle out of sync |
| A high avoidable share from one mechanic | its warning is too short (or its drawn area too small) to read, or the pilots cannot reach a clear spot in time |
| Deaths mostly avoidable | positioning, not healing or tuning |

## Debugging a pull

`GAMBIT_SIM_CREW=<pull>` prints the crew's mode and every hero's position,
health and target every 2 s of that pull. Two bugs that this found: the
crew walked back to the ship mid-fight, and left a straggler behind.

## Variance: judge by batches

The seed sets the map layout and the combat dice (crits, dodges, procs).
Runs are chaotic: a tiny change moves a pull by 30 to 40 s and deaths
range from 0 to 7 across seeds. **One run is one sample; never tune on
one.** Use a batch:

`ArenaSim --seed S --seeds N [--metrics out.json]` (about 30 s of CPU per seed)

runs seeds S..S+N−1 (S defaults to 7) and prints, for every headline number, the mean, a 95%
confidence interval (Student's t), the standard deviation, min and max.
With `--metrics` it writes the batch summary to `out.json` and each run
to `out.seedK.json`. Compare two versions by whether their intervals
overlap; with 6 seeds a hero's DPS interval is about ±20%, so a smaller
change needs more seeds.

### The batch headline

A `--seeds` batch prints a headline before the table. **A run is won** when
the last boss of the route is down and nobody wiped (`run won`); `pulls
cleared` counts the route's steps (trash pulls and bosses, 18 on Instance
0 with all three segments); `wiped at step k` says where a wipe ended a run; `battle rezzes
used` counts spent souls (Rekindle, once per hero); `dead time %` is the
share of fight time with no live mob of the pull within 600 px of any
living hero (the crew is set down 12 m short of each pull, so a little is
built in). `health lost: <mob>: <mechanic>` and `<mob> (<cause>)` split
every point of health lost in pulls by source; "world (kit health costs)"
is Volgore's bleed, spent on purpose, and is reported apart from damage
taken. `kill s <mob>` is the mean seconds from the pull's start to that
kind's deaths (a pack that chains in later reads longer). Per hero: DPS,
HPS, `damage total`, `healing total` (effective), `damage prevented total`
(shields and guards given) and `score` (the match score the hero ends with).
Keys for causes and mobs that did not occur in a seed count as 0 there.

Known limits: the harness sets the crew down short of every pull and heals
them between pulls, so walking time between pulls and the CPUs' follow
behaviour are not measured; `regroups` counts the times the harness had to
put a crew that lost its fight back on it.

## Time series and charts

Every run's JSON (`metricsVersion` 5) has:

- `series`: one sample per second of fight time, column by column. `t`
  is the run's fight clock (it only runs during pulls), `dt` the sample's
  length (the last of a pull is shorter), `pull` and `attempt`. Per hero:
  amounts in that second (`damage`, `heal`, `overheal`, `threat`,
  `poise`, `mitigationGiven`, `ampGiven`, `taken`, `rawIn`,
  `mitigatedOnMe`; divide by `dt` for a rate) and states averaged over
  it (`hp` as a share of max and `shield`, both at the end of the
  second, `alive`, `hardCc`, `casting`). Health within the second
  (version 4): `hpMin`, the lowest health as a share of max (0 once
  dead), `below50` and `below25`, seconds alive under half and a quarter
  health, and `maxHp`, max health at the end of the second (so `taken /
  maxHp` is the share of the health bar lost). For enemies: `engaged`, `hardCc`, `silenced` (counts).
  Per hero, `bySlot` splits the first seven amounts (`damage` to
  `ampGiven`) by button, keyed by slot as in `abilities` (`-1` passive
  and other sources, `-2` poise break), with only the amounts that are
  ever nonzero. Each slot's column sums to that ability's total.
- `events`: pull start and end, every press, cast stop, poise break,
  kick (hard or soft) and death, with time, hero and detail.
- `hits`: every hit a hero landed, column by column: `tick`, `pull`,
  `hero` (a player id; `hits.heroes` maps ids to names), `slot`, `enemy`, `boss`, `applied`
  (health removed) and `full` (before overkill). Use it to count the
  targets one cast hit. `bundle.py` leaves it out of the viewer page.
- `balance`: the ledger check above, per hero.
- `events` also holds a `cast` for every cast (start `t`, `dur`, and
  `detail`: `landed`, or why it stopped) and a `channel` for every held
  button; every press, cast and stop carries its `slot`. A press also
  carries `rule`, the pilot rule that made it (with `--brain`), and, for
  kits that say (`AbilitySystem::pressNote`; Mina so far), `detail`: what
  it did and the state before it, as "what | before" ("her ball (flying,
  Heat 10), a target primed | ball flying, Heat 10 · energy 42").
- Per hero: `kitButtons` (slot, name, icon, cast time, cooldown, GCD,
  and `desc`, the tooltip text the HUD shows), `passive` (name, desc),
  `movement` (seconds moving and distance in fights) and `kit`, the
  kit's own counts and seconds (below).

**Kit counts** (`AbilitySystem::kitNote`): what only the kit can see,
booked to the hero's ledger by name, summed over pulls. Mina's:

| Key | What |
| --- | --- |
| `kick.perfect`, `kick.ball`, `kick.mini` | Kicks by form |
| `boot.ball`, `boot.mini` | Boot Shot: took the ball, or a mini ball |
| `heat.gained`, `heat.lostAtCap` | Heat onto the ball, and Heat past 10 |
| `detonate.count`, `.heat`, `.golazo`, `.atFeet` | Detonates, Heat spent, how many at 10, how many at her feet |
| `penalty.execute`, `penalty.plain`, `penalty.heat`, `penalty.onMark`, `penalty.primeCashed` | Penalty below 40% or not; Heat read; on her mark; primes a blast cashed |
| `boost.penalty.execute`, `boost.detonate.execute`, `boost.detonate.primed`, `boost.big.execute`, `boost.big.primed` | hits that got Penalty's execute boost (x2.5 below 40%) or the prime's x1.5 above it |
| `boost.penalty.extra`, `boost.detonate.extra`, `boost.big.extra` | damage the boost added (applied minus what it would have been) |
| `penalty.damage`, `penalty.overkill` | Penalty's base damage (before amps and crits), and how much of it went past the target's last health |
| `boost.detonate.spread`, `boost.big.spread` | other enemies below 40% in a blast that caught the primed target (x2.5 too) |
| `penalty.executeKill`, `penalty.plainKill`, `penalty.primeKill`, `penalty.spreadKill` | Penalties that killed (execute or not); primed blasts that killed the primed target, or another enemy through the spread |
| `scatter.*`, `stick.ball`, `stick.big`, `stick.heat`, `stick.bigHeat`, `bicycle.*` | with the ball or the mini form; Heat read; Heat Stick built |
| `detonate.ramp`, `recall.heads` | Stick's ramp when set off; enemies Call for It passed (+1 Heat each) |
| `big.placed`, `big.upSeconds` | Big Ones brought out, and how long they were out |
| `big.heads`, `big.heatFromHeads`, `big.heatFromBlasts` | how the Big One got its Heat |
| `bigKick.ball`, `bigKick.perfect` | Kicks that sent the Big One, by form |
| `bigUp.kick.*` | Kicks of her own ball while the Big One was out, by form |
| `big.offPressed`, `big.offByItself`, `big.heatAtOff`, `big.golazo` | how it went off, and its Heat |
| `ball.feet`, `.out`, `.back`, `.gone`, `.ground`, `.stuck` | seconds the ball spent in each state |
| `stepover.pickup`, `recall.count`, `mark.paid` | Step-over took the ball; Call for It; a bounty paid |

Wade's procs, finishers and corner combos (Dec 23):

| Key | What |
| --- | --- |
| `proc.jab`, `proc.cross`, `proc.bodyJab`, `proc.bodyCross` | Procs fired, by the punch that rolled them |
| `proc.spent.jab`, `proc.spent.cross`, `proc.spent.bodyJab`, `proc.spent.bodyCross` | Procs cashed in by the finisher they feed |
| `combo.offered.<combo>`, `combo.picked.<combo>`, `combo.completed.<combo>` | Corner combos drawn, taken on the stool, and landed (the reward paid); `<combo>` is `1-1-2`, `1-2-3`, `2-3-2`, `1H-1B-1H`, `1B-2B`, `1-1B-2B` or `2-1B-2` |
| `buff.headStacks`, `buff.bodyStacks` | Buff stacks gained (the gauges `head buff stacks` and `body buff stacks` show them over time) |
| `combo.123.hookTargets`, `combo.232.execute` | Targets the 1-2-3's last Hook hit; damage the 2-3-2's execute added |
| `liver.stacksCashed`, `liver.stacksLeft` | Worn Down stacks a Liver Shot cashed, and the stacks the Body Cross proc left behind |

His pilot names a rule on every press; the finisher rules start with `finisher:` (`proc`, `max damage (...)`, `overcap (...)`).

Wade's (punches: `paw`, `jab`, `cross`, `hook`, `bodyJab`, `bodyCross`,
`liver`, `power`):

| Key | What |
| --- | --- |
| `hit.<punch>` | punches that hit (every punch needs a target) |
| `whiff.power`, `whiff.paw` | Power Shots whose target died in the wind-up, and autos whose target was gone |
| `punch.noTarget` | punch presses refused for want of a target in reach |
| `hook.enemiesHit` | enemies hit by hooks, summed |
| `liver.empty` | Liver Shots with no Worn Down to cash |
| `gas.spent`, `gas.fullSeconds` | gas paid, and seconds at full gas (regen wasted) |
| `corner.stoolSeconds`, `count.downSeconds` | seconds on the stool, and on the canvas |
| `round.secondsAtSit`, `round.fatigueAtSit` | the round's combat seconds and his tiredness when he sat, summed over sits |
| `round.fatigueSeconds` | tiredness (0 to 1) summed over the fight's seconds |

What his CPU pilot was thinking is in the same `kit` table (`WadePilot::Log`;
absent when a person plays):

| Key | What |
| --- | --- |
| `pilot.why.<reason>` | seconds by the reason he pressed no punch that tick: `recovering`, `defending`, `moving`, `outOfRange`, `noTarget`, `cooldown`, `gasEmpty` (cannot pay the next punch), `gasSaving` (can pay it, but not the whole combination), `stool`, `canvas`; `punching` is the ticks he pressed one |
| `pilot.callsTried`, `.callsDone`, `.combosTried`, `.combosDone` | called combinations and his own, started and finished by his count (`combo.called` is the kit's) |
| `pilot.callDropped.<reason>`, `pilot.comboDropped.<reason>` | why he gave one up (`counter`, `power` and `liver` stay 0 since the Dec 23 finishers: a finisher breaks no combination) |
| `pilot.presses`, `.thrown`, `.refused` | punches pressed, and how he booked them |
| `pilot.miscounted` | of `thrown`, the ones that started neither their cooldown nor the GCD (only the free jab's action lock): the server had refused them |

`python3 tools/sim_charts/wade_report.py wade/s*.json --vs mina/s*.json`
prints all of it, one column a seed.

Poise breaks and Shatter, booked to the breaker (Zephyr, mostly):

| Key | What |
| --- | --- |
| `breaks` | poise breaks |
| `shatters`, `shatters_heavy` | breaks on an enemy still Off Balance (a Shatter); of them, on a boss or Behemoth |
| `shatters_lone` | Shatters that caught fewer than two other mobs (a stun-lock that a spread break would have beaten) |
| `shatter_damage`, `shatter_splash_hits` | the bursts' damage (after amps), and mobs caught around the broken one |
| `shatter_opening_damage` | the Striker's extra (+50%) on Shattered mobs that were not already open (stunned, grappled or airborne) |

`movement.chasingBallSeconds` is Mina moving toward a ball that will not
come back by itself (lying, or riding an enemy).

The series sums to the same totals as the tables, because it is read
from the same ledger.

To look at a run, open `tools/sim_charts/index.html` in a browser and
pick the file (or drop it on the page). It draws DPS, HPS, TPS, poise,
health, damage taken, mitigation and amp given, hard CC on heroes,
casting, enemies engaged and controlled, and an event timeline, for the
whole run with pull bands or one pull at a time (uncheck a hero in the
legend to hide their lines on the line charts), with a shared cursor,
smoothing and a table view. The Health chart draws `hpMin`, and the
**Damage taken, % of max health** chart draws `taken / maxHp`, both not
smoothed, so a one-second dip or spike shows. Below the charts (and in the
table view), the **health profile**, one row per hero over the chosen
scope: the lowest health and when, deaths, seconds under 50% and 25%,
the average health lost per second alive, the worst 1, 3 and 5 s bursts
(as a share of max health), peak ÷ average (worst second over the
average: how spiky the damage is), and top-off: a dip starts when health
falls under 80%, and top-off is the time from its lowest point back to
95% (any healing counts, the hero's own included; 1 s resolution), with
the median, the longest, and the dips that never got there (the pull
ended or the hero died first). The table replaces the line charts (the events
and the ability timeline stay): one row per hero over the chosen pulls (and
any selected time range), with totals (damage, healing, damage taken,
mitigation given; poise breaks, kicks and deaths counted from the events),
the rates over those fight seconds, and hard CC and casting as shares of
them.
Click a column header to sort by it: high to low, again for low to high, a
third time for the crew's order. The **ability timeline** shows one hero at a
time: every button as a row with its icon and how many times it was
pressed, time across the top, the icon at every press, a bar for every
cast as long as it ran, and a mark where a cast did not land (✕ an
enemy stopped it, ⊘ fizzled, ↩ cancelled by moving, ✝ died). Zoom from
the whole view to 200 px a second, and scroll. Above it, the hero's
**by ability** bars: damage, healing, overheal, threat, poise,
mitigation or amp given (pick in the drop-down) per button, with its
share, rate, casts in view (casts that went off; the Big One counts its
drop and its set-off) and the average per cast. A button that casts many
spells (Valthor's Invoke) gets a row and a bar per spell, counting every
button that cast it (Invoke, Beacon, Scheme, Contingency): the file's
`spells`, and `parts` in the hero's series (damage by slot and spell, from
the kit notes `part.<slot>.<spell>`). Hover a button's name or icon for what it does. **Drag
across any chart** to select a time range: every chart, the events, the
ability timeline and the by-ability bars narrow to it. The pinned header
shows the range; Clear selection (or Esc) gives back the whole view. `python3 tools/sim_charts/bundle.py run.json
out.html` makes one file with the run inside, to share. Add `--kit-seeds name.seed1.json ... name.seedN.json` to give the
kit-counter card (each hero's `kit` counts, with procs, finishers by rule and
corner combos laid out as tables) the batch's totals beside the run's own.

## JSON

`--metrics FILE` writes the run: `pulls` (result, time, deaths, volleys),
`pullHeroes` (each attempt's per-hero DPS, HPS, TPS, PPS, mitigation and
amp per second alive; `firstDamage`, the second of the pull his first
damage landed, -1 for never; Wade's `stool` seconds and `stoolAtOpen`,
whether he sat when the crew's first damage landed), `enemyControl` (engaged, immune, hard CC and
silence seconds, debuff seconds), `heroes` (totals, `mitigatedOnMe`,
`ampByKind`, `ccTakenBy`, `castStops`, `buffUptime`, `gaveHeroes`,
`gaveEnemies`, `signals`, and `abilities` with every ledger field per
button; slot -1 is the passive bucket, -2 the poise break), `deaths`
(the recaps) and `bosses` (above).
