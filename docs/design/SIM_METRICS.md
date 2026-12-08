# Reading the sim's metrics

`ArenaSim --instance --brain --seed N [--metrics out.json]` runs the
instance's pulls with the CPU crew and reports what every hero's every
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
| fizzle/cc | casts that ended with no target or mana (the target died mid-cast) / casts crowd control stopped. A cast roots the caster and cannot be called off, so moving never stops one. |

## Mitigation and amps

**Mitigation**, per hero: *in* is the damage that came at them before
anything reduced it (a Weakened enemy's blow counted at full strength),
then the share kept off, by kind:

| Kind | What it is | Credited to |
| --- | --- | --- |
| kit | the hero's own damage reduction (`onTakeDamage`) | self, passive |
| plate | Defender plate on melee hits | self, passive |
| dodge | intangible | self, passive |
| guard | a hero's guard (`onAllyAttacked`) | the guard's hero and button |
| shared | damage another hero took on (`onCreatureDamaged`) | that hero and button |
| Guard | a Guard stack spent | who put it on |
| Fortified | Fortified | who put it on |
| Weakened | Weakened on the enemy that hit | who put it on |
| winded | the enemy was Winded (poise) | whoever hit it last (the crew filled it) |
| infusion | the hero's infusions | self, passive |
| shield | a shield absorbed it | who cast the shield |

*gave mitigation* is what that hero's buttons kept off anyone (own
included), by button; *to allies* is the part on others.

**Amps**: the extra damage multipliers added. For each hit, every
multiplier above 1 is noted with whose it was: Empowered on the attacker,
Vulnerable or a spent Expose on the enemy (who put it on), a Striker's
opening (who stunned, grabbed or knocked it up), Off Balance (the
breaker, as *poise break*), and the attacker's own kit and infusions. The
extra, `damage × (1 − 1/product)`, is split across them by each one's
share of the log of the product, so stacked amps share fairly and the
parts add up to the whole. *gave amp* is what a hero's buttons added to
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
- **Casts stopped**, per button and reason: `fizzled`, `<effect> by
  <enemy>`, or `knocked` (forced motion stops a cast; its enemy is not
  known).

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

## Debugging a pull

`GAMBIT_SIM_CREW=<pull>` prints the crew's mode and every hero's position,
health and target every 2 s of that pull. Two bugs that this found: the
crew walked back to the ship mid-fight, and left a straggler behind.

Seeds currently change little: a run plays out almost the same whatever
the seed, so one run is one sample. Judge a change by more than one map
or crew until there is real variance.

## JSON

`--metrics FILE` writes the run: `pulls` (result, time, deaths, volleys),
`pullHeroes` (each attempt's per-hero DPS, HPS, TPS, PPS, mitigation and
amp per second alive), `enemyControl` (engaged, immune, hard CC and
silence seconds, debuff seconds), `heroes` (totals, `mitigatedOnMe`,
`ampByKind`, `ccTakenBy`, `castStops`, `buffUptime`, `gaveHeroes`,
`gaveEnemies`, `signals`, and `abilities` with every ledger field per
button; slot -1 is the passive bucket, -2 the poise break) and `deaths`
(the recaps).
