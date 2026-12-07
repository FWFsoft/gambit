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
- **The health ledger** (`HealthLedger`): every hit a hero takes, with its
  source. Used for death recaps.
- **The sim** (`tests/sim_metrics.h`): ready time, cancels, saves and the
  play signals below.

## The per-hero table (per second alive in a fight)

| Column | Meaning |
| --- | --- |
| DPS | damage to enemies, after armour |
| open% | share of it into a stunned, airborne, grappled or Off Balance enemy |
| HPS, over% | healing done; share of healing that found no missing health |
| eaten | healing eaten by heal absorbs (Leech Bite) |
| prev/s | damage kept off **allies**: shields by who cast them, guards |
| self/s | own defences (damage reduction, Defender plate, own shields) |
| taken | damage taken |
| poise, brk | poise added; poise breaks |
| kick h/s | interrupts: **hard** (lockout: kick or poise break) / **soft** (stun or knock, no lockout) |
| buttons | buttons pressed at least once, of the kit's (no auto-attack, no Flash) |
| cancels | own casts cancelled by the hero / by crowd control |

## The abilities table

Per button: uses, then what it did. **idle** is the share of fight time a
button with a cooldown of 3 s or more sat ready. A defensive at 100% idle
on a hero who died is a pilot gap; a burn cooldown at 60% idle is lost
damage.

## Play signals

- **Mina:** Heat on the ball and on the Big One when spent. Low Heat at
  spend means she detonates early.
- **Zephyr:** Storm Cells, how many came after a Calm and how soon, how
  many paired with a Hurricane (the big burn), casts he cancelled himself.
- **Isaac:** saves (Sanctuary, Martyr's Vow, Last Light, Answered Prayer,
  Intercession), how many went on an ally above 60% health, how many went
  on an ally who then took under 15% of their health in 4 s (wasted), and
  how many still died. The save's target is a guess (the lowest ally): a
  cast does not record it.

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
| Damage spread onto the anchor while casters live | target choice |
| Many own cancels on Zephyr | movement breaking his casts |
| Storm Cells without a Calm before them | his cycle out of sync |

## JSON

`--metrics FILE` writes the run: `pulls` (result, time, deaths, volleys),
`heroes` (totals, `signals`, and `abilities` with every ledger field per
button; slot -1 is the passive bucket) and `deaths` (the recaps).
