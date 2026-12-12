# Zephyr, the Galewalker: kit sheet

**Status:** built, needs review (2026-12-02): playable in training and
pack trials, with Mixamo animation. Names and tooltips are working
text for a human's pass, as with Volgore (`VOLGORE_KIT.md`); numbers are
starting points for a playtest. Where the build differs from this sheet, it
says so below and in `DECISIONS.md`.

**Role:** Playmaker, and the game's **first dedicated caster**. A burst
caster in the line of WoW's Arcane Mage: casts that build charge, an
instant that spends it, and a **big burn / mini burn / big burn**
cooldown cycle. Outside his windows he stun-locks the priority target;
inside them he mass-breaks the pack. Gathering the pack is the
Defender's job; Zephyr's hurricane does it too, but only while it rages.

**Fantasy:** a wind monk with a pack of six turbines on his back: a
storm-caller. Outside his windows the weather is building; inside them it
breaks. His mana is his breath.

**Playstyle:** chaos on a clock. Between windows he is precise: one
target held broken, breaks saved for the Brute's windup, the crew's
Tailwind kept up. In a window everything moves: the pack drifts in toward
him, lightning throws it back, the hurricane collapses and the storm cell
bursts outward, and the whole pack breaks at once. Played badly, he
spends a window on a pull that did not need it, or lets the crew's Haste
lapse while he hoards charge.

---

## The shared system: Poise (enemy side, new)

Poise is how a Playmaker's control becomes a rotation instead of a few
panic buttons. It is enemy-side engine work, so every later Playmaker
(Kade and others) uses it too.

- **The bar.** Every pack enemy has poise, 0 to 100, drawn as a thin bar
  under its health bar, shown only while above 0. Poise drains (15 per
  second) after 3 s without poise damage.
- **Who builds it.** Mostly Zephyr. Every other ability hit adds a little
  (2), so a crew without a Playmaker still breaks the odd enemy and still
  clears, more roughly (Comradery: a Playmaker is wanted, never required).
- **Winded (60 and up).** The enemy attacks 20% slower and deals 15% less
  damage. This is what smooths the incoming damage curve.
- **Break (100).** In order:
  1. its current cast or windup is **interrupted** (a Crushing Blow or a
     Venom Volley is cancelled);
  2. it is **Stunned** for 2 s and **Off Balance**: +25% damage taken from
     everyone. The Stun turns on the Striker opening (+50%) as well;
  3. when the Stun ends it is **Silenced** for 3 s: the lockout comes
     after the break, so the caster cannot simply start again.
  Its poise then resets to 0, and **anyone can start building it again
  at once**, at full rate, while it is still stunned. A Playmaker is never
  locked out of his own job: the moment a break lands, he is ramping the
  next one, on this enemy or another.
- **Stun-locking is allowed.** A Playmaker good enough to keep an enemy
  broken has earned it: each break costs a full ramp of mana and time,
  and the rest of the pack is still asking for him. Bosses and Behemoths
  are never stunned by a break, so the skill ceiling holds a pack down,
  not a boss fight.
- **Shatter (2026-12-10).** A break on an enemy that is **still Off
  Balance** from the last break (a stun-locked mob, or a boss inside its
  5 s window) shatters it: a burst of 25 damage on it and 10 on every mob
  within 160 px (the burst carries no poise, so it cannot chain), and
  every mob it caught is **Shattered** for 2 s: an **Opening** for a
  Striker (+50%), stunned or not, bosses too. A "SHATTER" word and a
  burst the size of its reach show it. So a re-break is no longer wasted:
  holding one mob down in the middle of the pack opens the pack for the
  Striker; on a lone mob it overwrites a Stun for a small burst, and
  spreading breaks is better. The burst is modest on purpose: the payoff
  is the Striker's follow-up (Comradery: "when I win, we win"), and
  Strikers stay the crew's damage.
- **Bosses and Behemoths.** A larger bar (300). A break interrupts and
  gives a 5 s Off Balance window (+20% damage taken), with no Stun and no
  Silence. It still cancels a telegraphed attack, which makes the break a
  thing to save for the boss's big swing.
- **Juggernauts.** A break also staggers its armour open for the crew, as
  a stun does today.

**Lockout is the Playmaker's.** Only Playmaker interrupts lock out
casting (Stolen Breath, and breaks). Other roles' kicks stop a cast, and
the caster can start again. That makes the Playmaker the crew's answer to
casters, and gives other roles' reactions room to be about their own jobs.
(Today only Zephyr has a true interrupt in `ArenaData.cpp`, so nothing
else changes yet; Volgore's Howl silences, which is a different tool.)


---

## Resources

Two things stack in his kit, kept apart on purpose:

- **Static** is **his**: 0 to 4 charges over his mana bar. Rising Gale
  builds it, Squall spends it, Hurricane and Storm Cell fill it **on
  cast**: the moment the cast completes, not when anything lands (Storm
  Cell is instant, so that is the press; Hurricane is when its channel
  finishes).
  Each charge gives him +1 Haste for his casts only (they speed up as he
  builds; his feet do not), and at
  4 his Q is Thunderbolt.
- **Tailwind** is **the crew's**: 0 to 5 Haste on every ally near him.
  Spending Static on Squall builds it.

### Mana (Breath)

- 100 mana. Regenerates 3 per second in combat, 8 out of combat. A blue
  bar under his health frame, where Volgore's Fury bar sits.
- A light budget, not his gameplay: he is not a mana-management
  character. Calm Before the Storm (Shift+R) is his main way back, and it
  is also a burst window, so he never chooses between breath and power.
- Out of mana: he can still auto-attack and interrupt. Nothing else.

### Keep or spend Static

- **Keep (for his target):** at 4 Static, Q is **Thunderbolt**: double a
  full Rising Gale's poise (50 a cast), at his fastest cast speed. Two
  Thunderbolts break a pack enemy. Sitting at 4 and chaining Thunderbolts
  is how he stun-locks a priority target.
- **Spend (for the crew):** Squall spends all Static and gives every ally
  near him Tailwind, one stack per 2 Static spent. Tailwind lasts 10 s
  from the last Squall, then the crew loses a stack every 2 s.
- Spending also costs him: Static is his own Haste and his Thunderbolt,
  so every Squall slows him and drops him back to Rising Gale.
- So the question every few seconds: hold the Hexer down, or keep the
  crew fast? Static does not fade in combat, so holding is a choice, not
  a race. Holding too long, the crew's Haste lapses; spending too early,
  the priority target gets up (Strategic Crunch, with Comradery on the
  spending side).

## Cast times (new to the game)

- A cast roots him and shows his cast bar to the whole crew (the HUD's
  cast strip, and a small bar over his head).
- He cannot move while casting (built: rooted, rather than a move cancelling
  it, so click-to-move does not stop casts by accident). An enemy Stun,
  Knockback or Silence on him stops the cast;
  no mana is spent.
- Haste shortens cast times as well as cooldowns, so Tailwind speeds him
  too.
- The Shift row and his interrupt are always instant (`MPLUS_SPIKE.md`).

## Passive: Tailwind

- **Tooltip (working):** Spending Static gives allies near you Tailwind:
  Haste that builds up to five times.
- **Mechanics:** as above: +1 Haste per stack, up to 5, for every ally
  within 500, him included. Replaces Wind's Favor.
- **Icon file:** `zephyr_passive.png`

## Auto-attack: Gust (right-click an enemy)

- **Tooltip (working):** A punch of compressed air from the turbines.
- **Mechanics:** ranged 330 (his range before the redesign), single target, no knockback. 3 poise per
  hit. Free.
- **Icon file:** `zephyr_auto.png`

---

## Plain keys

| Key | Spell | Mana | Cast | Cooldown |
| --- | --- | --- | --- | --- |
| Q | Rising Gale (Thunderbolt at 4 Static) | 2, +1 per Static (Thunderbolt 6) | 1.0 s, less with Haste | GCD |
| W | Vortex | 10 | hold (charge) | 9 s |
| E | Squall | free | instant (slow projectile) | GCD |
| R | Hurricane | 20 | 1.0 s channel | 90 s |
| D | Tempest Dash | 5 | instant | 6 s |
| F | Storm Cell | 10 | instant, off the GCD | 45 s |

### Q: Rising Gale (builder), Thunderbolt (at 4 Static)

- **Tooltip (working):** Cast: a rising gust at your target. Adds Static.
  At full Static it becomes Thunderbolt.
- **Mechanics:** 1.0 s cast before Haste, single target (the enemy under
  the cursor, else his target), range 400. Poise 10, +5 per Static (10,
  15, 20, 25). Damage grows the same way. Mana 2, 3, 4, 5.
- **Thunderbolt:** whenever he has 4 Static, Q is Thunderbolt instead:
  lightning from the sky onto the target, still single target, **50
  poise** (double a full Gale) and more damage. 6 mana. Does not spend
  Static. With +4 Haste from his Static it is his fastest cast. In the
  Hurricane (poise x2) each Thunderbolt is a break.
- **Icon files:** `zephyr_q_rising_gale.png`, `zephyr_q_thunderbolt.png`

### W: Vortex (gather)

- **Tooltip (working):** Hold: spin up a vortex that drags enemies to its
  centre. Release to set them down together.
- **Mechanics:** today's Vortex (charged pull; he can walk while it
  charges). The release gives 10 poise and no Stun, so it does not spend
  a break nobody asked for.
- **Icon file:** `zephyr_w_vortex.png`

### E: Squall (spender)

- **Tooltip (working):** Spend your Static: a squall rolls at your target
  and bursts over everything around it. Gives your allies Tailwind.
- **Mechanics:** instant, needs at least 1 Static, spends it all on
  release. A slow, heavy squall rolls at the target (about 450 px/s, so
  roughly 0.8 s at range 400; built: aimed where the target will be, not
  homing) and bursts where it
  lands: radius 100 + 20 per Static, 10 poise per Static to everything
  hit, double on the target itself (80 at full). Tailwind: one stack per 2
  Static spent. The caster's cast-then-instant combo: Q, Q, Q, Q, E. The
  travel time is the window for Storm Cell (F): mark the target while the
  squall is in the air and its whole hit is stored.
- **Icon file:** `zephyr_e_squall.png`

### R: Hurricane (ultimate, the big burn)

- **Tooltip (working):** Cast: become the eye of a hurricane. Your Static
  fills, and for 15 s enemies are drawn slowly toward you and your poise
  is doubled.
- **Mechanics:** a 1.0 s channel (shorter with Haste). **Static is set
  to 4 when the channel completes**, on cast. If the channel is stopped,
  no Static and no Hurricane, and the cooldown is refunded. Then 15 s
  of:
  - **The pull.** Every enemy within 450 drifts toward him at a slow,
    steady 40 px/s (bosses and Behemoths are not moved). Slow on purpose:
    the crew can read where the pack is going (Clarity), and it ends up
    on top of him, ready for Thunderclap.
  - **Breath:** 12 mana a second while it rages, so the window's
    Thunderbolts pay for themselves (a human, 2026-12-07).
  - **Poise x2** on everything he does. That is the whole buff: Static,
    Tailwind and mana are still his to manage, so the window rewards
    playing it well, not just pressing it.
  - **The collapse.** A Storm Cell placed during the Hurricane lasts
    until the Hurricane ends, and erupts as it collapses: inhale for 15 s,
    exhale once.
  Cooldown 90 s.
- **The entry** (timing is the skill; every Squall goes out at 4 Static):
  1. **Squall** at 4 Static: spent, the crew gets Tailwind.
  2. **Hurricane**: he channels at 0 Static (and none of its Haste);
     the channel completes and he is back to 4.
  3. **Squall** again as the channel finishes: the first double-poise
     Squall, spent, more Tailwind.
  4. **Storm Cell**, off the GCD, before that Squall lands: back to 4, and
     the Squall lands into the cell (80 poise, x2, half of it stored).
  Two full Squalls of Tailwind, a Storm Cell already holding 80, and he
  is at 4 Static with Thunderbolt ready for the whole window. Late on any
  step and a Squall goes out at less than 4, or lands before the cell.
- **The risk:** the pull brings the pack to him. A caster with the pack on
  top of him has to trust his Defender, or Thunderclap it away.
- **Icon file:** `zephyr_r_hurricane.png`

### D: Tempest Dash (kept)

- **Tooltip (working):** Dash a long distance through enemies.
- **Mechanics:** as today. 10 mana.
- **Icon file:** `zephyr_d_tempest_dash.png`

### F: Storm Cell (his Touch of the Magi)

- **Tooltip (working):** Instant: seed a storm cell in your target and
  fill your Static. Half the poise it takes is stored, and when it erupts
  every enemy around it takes all of it.
- **Mechanics:** instant, off the GCD, no travel: it lands the moment it
  is pressed, so a Squall already in flight lands into it. Range 400.
  Sets Static to 4 on cast, that is on the press (Thunderbolt ready). For 12 s, or until the
  Hurricane ends if placed during one, it stores **50% of all poise
  applied to the target**, from anyone (Comradery: the crew's hits on the
  marked target feed it), counting every point applied even past a
  break.
- **The eruption:** an outward burst from the target to radius 300 over
  about half a second, with a short knockback (80 px). Every enemy it
  reaches **instantly gains the stored poise**. Store 100 and the whole
  clump breaks at once. The marked target is not hit by its own
  eruption.
- **The arithmetic** (to tune in playtest): a mini burn of Squall (80 on
  the target), then Thunderbolt x3 (150) stores about 115: a pack
  eruption that breaks everything. In the Hurricane (poise x2) it is
  roughly twice that, so it breaks bosses' larger bars too, or a pack
  that has been half broken already. If mini burns break whole packs too
  easily, lower the stored share, not the instant delivery.
- **Reads:** a swirl on the target that grows and spins faster as it
  stores, with the stored number over it, so the crew sees how big the
  eruption will be and when.
- Cooldown 45 s.
- **Icon file:** `zephyr_f_storm_cell.png`

---

## Shift keys (reactions, all instant)

| Key | Spell | Mana | Cooldown |
| --- | --- | --- | --- |
| Shift+Q | Stolen Breath | free | 8 s |
| Shift+W | Pressure Drop | 10 | 12 s |
| Shift+E | Thunderclap | 10 | 15 s |
| Shift+R | Calm Before the Storm | free | 45 s |
| Shift+D | Slipstream | 5 | 18 s |
| Shift+F | Updraft | 10 | 20 s |

### Shift+Q: Stolen Breath (interrupt with lockout)

- **Tooltip (working):** Interrupt: a blade of wind at the enemy under the
  cursor. Stops its cast and Silences it for 4 s. Costs no mana.
- **Mechanics:** as today, with a 4 s lockout. Free on purpose: the crew
  never loses a kick to his mana (Comradery).
- **Icon file:** `zephyr_sq_stolen_breath.png`

### Shift+W: Pressure Drop (break it now)

- **Tooltip (working):** The air collapses on one enemy: a large burst of
  poise.
- **Mechanics:** +35 poise to one target, range 400. For the enemy he held
  near full: when the Brute starts its Crushing Blow, this finishes the
  break without waiting on a cast.
- **Icon file:** `zephyr_sw_pressure_drop.png`

### Shift+E: Thunderclap (punish the close)

- **Tooltip (working):** Lightning strikes you. Enemies around you are
  thrown back and shaken, the closer the harder.
- **Mechanics:** every enemy within 260 is knocked back 120 px and takes
  **poise by closeness**: 80 at his feet, falling to 10 at the edge;
  damage falls off the same way. Outside a window it is his peel, a
  caster's answer to a pack on top of him. In the Hurricane, after the
  pull has drawn the pack in, it is a mass-poise button (x2: up to 160 at
  his feet). Replaces Muffle (poise and Winded now cut a pack's damage).
- **Conflict to flag:** the knockback spreads a gathered pack. Pushing
  them out of the Defender's clump is a real cost of pressing it, and
  the Hurricane's pull brings them back. If it plays as scattering, cut
  the knockback and keep the poise.
- **Icon file:** `zephyr_se_thunderclap.png`

### Shift+R: Calm Before the Storm (mana, then a window)

- **Tooltip (working):** Instant. The air goes still: your mana returns
  faster and faster for 6 s. When the calm ends, the storm breaks: for
  8 s you deal more damage and poise.
- **Mechanics:** instant, free, no channel: he keeps playing through it.
  For 3 s his mana regeneration ramps from 3 to 64 per second: a full
  breath, about 100 mana (was 6 s and about 50; a human, 2026-12-07). When it ends, **Storm Front**: +30% damage and poise
  dealt for 8 s. Cooldown 45 s, so it lines up with every Storm Cell: press it
  3 s before a burn, and the burn lands in the Storm Front.
  A similar feel to Evocation (refill, then power) without the standing
  still: he is not a high-risk mana character.
- **Icon file:** `zephyr_sr_calm_before_the_storm.png`

### Shift+D: Slipstream (peel)

- **Tooltip (working):** Ride the wind to an ally. They gain Tailwind and
  the enemies around them are blown back.
- **Mechanics:** dash to an ally within 400; the ally gains 2 Tailwind
  stacks (to the cap of 5); enemies within 120 of the ally are pushed
  100 px away. His save for a healer.
- **Icon file:** `zephyr_sd_slipstream.png`

### Shift+F: Updraft (a window without a break)

- **Tooltip (working):** A column of rising air throws every enemy in it
  into the air. They land shaken.
- **Mechanics:** instant, range 400, radius 120 on the ground. Every
  enemy in it is airborne for 1 s (bosses and Behemoths are not moved),
  then takes 15 poise on landing (x2 in the Hurricane).
- **Why:** airborne already turns on the Striker opening (+50%), so
  Updraft hands the Striker a window without spending a break. He can
  keep the Brute's poise for its Crushing Blow and still set the Striker
  up (Comradery, Strategic Crunch). Airborne enemies cannot swing, so it
  is also a 1 s peel.
- Replaces Crosswind (herding); the Hurricane's pull now does his
  gathering.
- **Icon file:** `zephyr_sf_updraft.png`

---

## The cycle: big burn, mini burn, big burn

| Time | Window | What he does |
| --- | --- | --- |
| 0 s | **Big burn** | Calm Before the Storm; 3 s later the entry (below): Squall, Hurricane, Squall, Storm Cell, at 4 Static for every Squall. Thunderbolts at double poise, one break a cast, while the pack drifts in; Thunderclap when it arrives; the cell erupts as the Hurricane collapses and breaks the whole pack. |
| 45 s | **Mini burn** | Calm Before the Storm, then in the Storm Front: Squall, Storm Cell while it flies (Static full), Thunderbolt x3. The target breaks twice and the eruption gives the clump its stored poise. |
| 90 s | **Big burn** | Again. |
| Between | **Stun-lock** | Hold 4 Static and Thunderbolt the priority target; Pressure Drop on windups, Stolen Breath on casts. Static is spent only when a refill is coming (the burns), on a Squall that lands just before a Storm Cell erupts (then a couple of Gales to build back), or when Tailwind is nearly gone: some Squalls, never every fourth cast (a human, 2026-12-07). |

A pull lasts about 30 to 60 s, so the big burn lands about every other
pull. Choosing which pull gets it is the big call (Strategic Crunch).

## A pull, played well

Against the spike pack (two Brutes, two Hexers, a Channeler):

1. **Stun-lock.** The Defender gathers. Zephyr ramps to 4 Static on a
   Hexer and chains Thunderbolts: it breaks, and breaks again before
   it can cast.
2. **Spend.** Before the crew's Tailwind lapses, Squall into the clump:
   poise on everything, Tailwind refreshed. Back to the Hexer.
3. **Hold.** A Brute sits at 70 poise. He leaves it until its Crushing
   Blow starts, then Pressure Drop: the Defender takes nothing and the
   Striker gets a stunned, Off Balance Brute.
4. **Big burn.** With the Striker's ultimate ready: Calm Before the
   Storm, then the entry: Squall, Hurricane, Squall, Storm Cell. Thunderbolts, each one a break at double
   poise, while the pack drifts in; Thunderclap throws it back near Winded; the Hurricane
   collapses and the cell erupts, breaking every enemy at once. The pack
   dies inside the Striker's burst.

Played badly: Hurricane on an easy pull, Static hoarded while the crew
runs slow, or the Hexer let up because every Squall went into the clump.

## Engine work this needs

- **Poise** on enemies: bar, drain, Winded, break (interrupt, Stun, Off
  Balance, Silence after), the boss variant, poise from every ability hit.
- **Mana** as a player resource (pool, regeneration, costs per slot, the
  out-of-mana refusal) with a HUD bar; **Static** pips; **Tailwind**, a
  crew buff with stacks and decay on each ally's buff row.
- **Cast times** for players: a cast state on the server, rooted while
  casting, stopped by movement, Stun, Knockback and Silence, a cast bar on
  the HUD and over his head. **Haste on cast times.**
- **A slow player projectile** that follows its target (Squall).
- **Storm Cell**: a mark that stores half of all poise applied to its
  target, a growing swirl showing the stored poise, and the outward
  eruption that gives that poise (and a short knockback) to every enemy
  it reaches.
- **The Hurricane**: a 10 s state that doubles his poise and pulls
  enemies slowly toward him.
- **Thunderclap**: knockback and poise by distance from him.
- **Updraft**: an area airborne (the state exists) with poise on landing.
- **Calm Before the Storm**: a ramping regeneration buff that turns into
  a damage buff when it ends.
- Setup credit: a break or an eruption that teammates' damage lands on
  counts toward PLAY MADE (G2).

## Pillar notes

- **Strategic Crunch:** every few seconds, keep Static for the target or
  spend it for the crew; every pull, burn now or save it. Risk: he is
  weaker outside his windows. The stun-lock loop, held breaks and
  Tailwind upkeep must stay real work there, or the time between windows
  is dead time. First thing to check in a playtest.
- **Comradery:** Squall is a crew buff, Storm Cell grows with the crew's
  damage, breaks open the Striker's window and stop the Brute's blow.
  Other roles build a little poise, so no crew is locked out for lacking
  a Playmaker.
- **Creative Builds:** Static, Tailwind, poise and Haste are new axes for
  infusions.
- **Clarity:** risk. A big burn is a lot of motion: the pack drifts in,
  Thunderclap throws it out, the cell erupts. The pull is slow on purpose,
  the Hurricane's edge, the cell's swirl and every break need strong,
  distinct effects, and the poise bars need a look in a full fight.
- **Identity change:** he was drafted as the crew's clumper. Gathering is
  now the Defender's job; Zephyr gathers only inside his Hurricane.

## Questions for a human

1. How much poise should other roles build (2 per hit is the floor)?
2. Does every Playmaker get poise, or is it Zephyr's for now?
3. The art brief (`ART_DIRECTION.md`) calls his pack speakers; with the
   names now storm and wind, should the pack read as turbines?
