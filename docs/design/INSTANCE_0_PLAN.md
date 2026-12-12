# Instance 0: floor plans, packs and bosses (for review)

**Status: proposed, for a human's smell test before anything is built.**
The direction and the measured shape are in `INSTANCE_0.md`. This file is
the concrete design. Every room, pack and number comes from
`tools/maps/instance0_layout.py`, the same data the map generator will
build from, so what is approved here is what gets built. Regenerate the
plans and the tables with `python3 tools/maps/plan_instance.py`.

- Full mob and pack tables, with every mechanic and the answer it asks for:
  `INSTANCE_0_PACKS.md` (generated).
- Reference: Altar of Fangs, a +17 route on keystone.guru, Method's guide.
  We match its shape, its pack counts and sizes, its pull sizes and the
  *answers* its mechanics ask for. Rooms, mobs and bosses are our own.

## Review outcome (2026-12-07)

A human's priority is the **feel of M+ trash packs**. Build order:
segment 1's trash slice first (four pulls, the pylon gate), with line of
sight added to the yard; bosses deferred and to be redesigned further from
the reference. Health target: every hero cycles their full rotation **two or
three times** before anything in a pull dies (not a kill time). One
dedicated interrupter (the Playmaker) is the intended interrupt economy.

## How it compares to the reference

| | Reference | Instance 0 |
| --- | --- | --- |
| Pulls on the planned route | 15 (3 boss) | 15 (3 boss), plus a mini-boss pull |
| Boss gates (forces) | 43%, 61%, 100% | 43%, 61%, 100% |
| Forces needed of the map's total | 81% | 79% (820 of 1,032) |
| Forces by segment | 42%, 17%, 38% | 43%, 18%, 40% |
| Packs | 46 | 40 (10 off the route) |
| Pack size | median 3, 1 to 9 | median 3, 1 to 8 |
| Opening pull | 17 mobs, 3 packs, 15% | 17 mobs, 3 packs, 15% |
| Pull forces | | within a point of the reference's on every pull (table below) |
| Nearest pack | about 4.5 pack widths | median 22 m (aggro 18 m) |

The pull table, with the walk to each pull along the floor (hero speed
4.6 m/s):

| Pull | Packs | Mobs | Forces (share) | Reference share | Running | Walk from last |
| --- | --- | --- | --- | --- | --- | --- |
| 1 | 1-01 + 1-02 + 1-03 | 17 | 119 (14.5%) | 14.6% | 14.5% | 62 m (13 s) |
| 2 | 1-04 + 1-05 | 9 | 57 (7.0%) | 7.2% | 21.5% | 45 m (10 s) |
| 3 | 1-06 + 1-07 + 1-08 | 11 | 63 (7.7%) | 7.7% | 29.1% | 40 m (9 s) |
| 4 | 1-09 + 1-10 | 7 | 99 (12.1%) | 12.1% | 41.2% | 69 m (15 s) |
| 5 | **Iron Juggernaut** + 1-11 | 5 | 13 (1.6%) | 1.6% | 42.8% | 88 m (19 s) |
| 6 | 2-01 + 2-02 + 2-03 + 2-04 | 11 | 81 (9.9%) | 9.9% | 52.7% | 252 m (54 s) |
| 7 | 2-05 | 6 | 54 (6.6%) | 6.6% | 59.3% | 72 m (16 s) |
| 8 | **Brood Overlord** + 2-06 | 2 | 10 (1.2%) | 1.2% | 60.5% | 109 m (24 s) |
| 9 | 3-01 + 3-02 + 3-03 | 11 | 43 (5.2%) | 5.3% | 65.7% | 258 m (56 s) |
| 10 | **Slag Colossus** (mini-boss) + 3-05 | 3 | 40 (4.9%) | 4.9% | 70.6% | 30 m (6 s) |
| 11 | 3-06 + 3-07 | 9 | 41 (5.0%) | 5.0% | 75.6% | 85 m (18 s) |
| 12 | 3-08 + 3-09 | 9 | 41 (5.0%) | 5.0% | 80.6% | 44 m (9 s) |
| 13 | 3-10 + 3-11 | 8 | 64 (7.8%) | 7.2% | 88.4% | 48 m (10 s) |
| 14 | 3-12 | 5 | 85 (10.4%) | 10.4% | 98.8% | 39 m (8 s) |
| 15 | **The Altar Fiend** + 3-13 | 2 | 10 (1.2%) | 1.2% | 100.0% | 54 m (12 s) |

Shares are of the 820 forces required. The planned route is one route; the 10
packs off it (212 forces) are the room teams have to plan their own.

## Floor plans

![Whole instance](img/instance0_plan.png)

Dots are mobs, coloured by tier: green fodder, blue mid, red anchor,
orange mini-boss. Yellow diamonds are gate pylons, pale ovals eggs, blue
bars doors, pink pentagons bosses. "P<n>" is the planned pull; "skip" is off
the route. The grey line is the planned route along the floor. The dark
blue pool in the gate room is coolant.

### Segment 1: the Approach

![Segment 1](img/instance0_plan_seg1.png)

The gang's yard in front of their den. Four Hex Pylons, each guarded by a
pack, keep the den door sealed (the reference's totem field). The opening
pull chains three packs (17 mobs). Four packs sit off the route at the
yard's edges. Red rings are the 18 m aggro range: where they overlap, a
careless tank pulls two packs; a careful one takes them apart.

### Segment 2: the Brood Pens

![Segment 2](img/instance0_plan_seg2.png)

After the long walk, one corridor with three egg rooms off it. Pull 6 is
four packs strung along the corridor plus the first egg room. The north-west
room (two packs, six eggs) is optional forces.

### Segment 3: the gate room, the fork, the court

![Segment 3](img/instance0_plan_seg3.png)

The gate room holds the Slag Colossus, bound by four Conduit Pylons, and a
coolant pool. Its door opens on the Colossus's death. Past it the path
forks: the **south fork** is longer and richer (the planned route, 5 packs);
the **north fork** is shorter with four packs off the route. Both meet in
the court before the altar. A team that takes the north fork must find the
forces elsewhere (the optional packs in segments 1 and 2).

## The mobs

Thirteen trash mobs, a mini-boss, two kinds of gate pylon and two kinds of
adds, each with one to three mechanics and a clear answer. Full table
(forces, bodies, every mechanic): `INSTANCE_0_PACKS.md`.

| Segment | Fodder | Mid | Anchor (CC-immune unless noted) |
| --- | --- | --- | --- |
| 1, the Approach | **Gutter Thug**: heals on hit, acid splash on death | **Enforcer**: Frenzy stacks, CC resets them. **Hexer**: Venom Volley (must kick, built), Spit | **Yard Hulk**: Crushing Blow (built), sweeping frontal, roots two (dispel). **Ringleader**: Blood Toll (group hit + healing absorb), Gut Hook (tank) |
| 2, the Brood Pens | **Hatchlings** from eggs: fixate; CC and slows | **Bleeder**: puddles under its target. **Brood Hexer**: Venom Bolt (kick, dispel the Poison), Evolve (CC stops it) | **Chain Warden**: Corrosive Bite (tank), Rattle Chains (4 s group channel) |
| 3, the Altar approach | **Venomling**: bursts on death (stagger kills) | **Cutter**: cuts random heroes. Brood Hexers return | **Altar Chosen** (not CC-immune: can be kicked): Mass Envenom (must kick), Toxic Surge (line attacks + pulsing damage). Hulks and Ringleaders return, as the reference brings its first anchors back |

What every pull asks for, so no pull is just "hit things":

| Pull | Answers in play |
| --- | --- |
| 1 | kick Volleys; reset Frenzy with CC; face the Hulk's breath away; dispel the roots; healer cooldown for Blood Toll; kill thugs early |
| 2 | kick; Blood Toll; Frenzy |
| 3 | kick two Hexers at once; Blood Toll; Frenzy |
| 4 | two Hulks: two breaths, two roots, two Crushing Blows; Blood Toll; kick |
| 6 | four packs on the move: puddles, kick bolts and dispel Poison, stop Evolve, Rattle Chains, eggs |
| 7 | the same, in a small egg room |
| 9 | the gate room: Cutters, Venomlings to stagger, Brood Hexer kicks |
| 11, 12 | the Chosen's Mass Envenom (kick) and Toxic Surge (dodge + healer); Venomling bursts |
| 13 | a Hulk again, with two Brood Hexers |
| 14 | two Ringleaders and a Chosen: two Blood Tolls, Mass Envenom |

## The bosses

Each boss tests something different, as the reference's three do. Numbers
(health, timings) are set in the sim; the fight lengths are targets.

### Boss 1: the Iron Juggernaut (VenoxaridJuggernaut, then its Breached body)

**Built as written (a human, 2026-12-10):** `src/EnemyBoss.cpp`, numbers in
`Arena::Tuning::Inst::JUG_*`, on the map after pull 5's trash; the sim
fights it as its own step. Corroded is five Poison stacks for now. See
DECISIONS.md, 2026-12-10.

The gang's armoured enforcer, in a scrapyard arena with three scrap heaps.
**Tests:** tank positioning before a phase, a group soak-and-burst check,
spreading, dodging, a dispel. Target length about 2 minutes, two Refits.

| Ability | What happens | Answer | Reference role |
| --- | --- | --- | --- |
| Piston Stomp | every ~20 s, hits every hero | be topped up | Ravenous Stomp |
| Salvage | two of the three heaps get a glowing core dropped on them; the third stays dull | the tank drags it to the dull heap before it Refits | Bone Piles |
| Refit | at full energy it climbs its nearest heap and shields itself. On a cored heap it is also Overclocked (more damage, faster) until the phase ends | (above) | Ssscavenging / Feeding Frenzy |
| Overload Cells | during Refit one cell per hero appears; standing in one hits that hero and tears off part of the shield | everyone soaks, and pools damage on the shield | Messy Eater |
| Breached | when the shield breaks its armour cracks (the Breached body): it takes more damage for 20 s | burst cooldowns now | (our reward) |
| Rivet Spray | cones at three random heroes | spread loosely | Triple Shot |
| Oil Slick | waves roll toward a random hero; a hit leaves Corroded (a damage over time) | dodge; dispel it | Regurgitate |
| Hammer Arm | heavy melee | tank defensive and healer attention | Hydrastrike |

### Boss 2: the Brood Overlord (VenoxaridOverlord)

The brood's mother, many-armed and tentacled, in a round pit.
**Tests:** sustained healing, an interrupt chain, dodging a combo, breaking
tethers by moving, an add phase. Target length about 2.5 minutes, two Death
Coils.

| Ability | What happens | Answer | Reference role |
| --- | --- | --- | --- |
| Brood Venom | ticking damage on every hero for most of the fight | the healer's steady load | Synchronized Venom |
| Toxic Atrophy | three casts back to back | interrupt every one (a kick rotation) | Toxic Atrophy |
| Vindictive Lunge | at a random hero: a burrowing line charge, then a venom jet frontal aimed at them | step out of the line, point the frontal away, then step out of it | Vindictive Onslaught |
| Tail Lash | a light hit on the tank | (minor) | Tail Scythe |
| Death Coil | tentacles tether every hero to it; heavy damage until each tether snaps; moving far or dashing snaps it. Then five Coil Spawn appear | dash or Flash (D) out | Death Rattle |
| Coil Spawn | fixate random heroes; damage to them is mirrored onto the Overlord; three of them cast Toxic Atrophy | stack them, crowd control them, use damage cooldowns; kick or CC the casters | Uncoiled Writhe |
| Recoil | after 25 s the Spawn crawl to the centre and send out shockwave lines | dodge the lines | Undermining |

**Control flag:** the reference expects several interrupters. Our crew has
**one** (Zephyr's Stolen Breath, 4 s lockout); Volgore's hooks and drags
and Zephyr's control can stop soft casts, not hard ones. Three Atrophies
back to back, plus three Spawn casting it, will expose that. That is the
point of a control, so the design keeps the reference's demand. Expect this
fight, the Hexer packs and the Chosen to be where the crew fails first.

### Mini-boss: the Slag Colossus (MagnarokBurner, then its Quenched body)

Bound in the gate room by four Conduit Pylons; break them to free it.
**Tests:** spread, then stack; moving hazards; a frontal with pushback.

| Ability | What happens | Answer | Reference role |
| --- | --- | --- | --- |
| Slag Spray | spits on three random heroes: a cleave around each | spread loosely | Infest |
| Brood | each spray hatches small adds where it lands | group up to cleave them | Hatchlings |
| Slag Whirls | three slow fire tornadoes wander the room | dodge | Virulent Whirl |
| Searing Breath | a frontal with pushback | tank faces it away and uses a defensive | Noxious Spray |
| Quench (built) | kited into the coolant pool, its fire goes out and it turns Brittle | an optional, rewarded play (ours) | none |

### Boss 3: the Altar Fiend (MordrynDemon)

The thing the altar was built to call, in a wide ritual court.
**Tests:** soaks, a debuff you clear by taking a hit on purpose, a tank
combo, moving hazards. Target length about 3 minutes.

| Ability | What happens | Answer | Reference role |
| --- | --- | --- | --- |
| Altar Rite | four beams streak from the altar's corners to the Fiend; each must be intercepted by a hero; an unblocked beam empowers it | soak all four; healer cooldown | Ritual of the Fang |
| Hellbrand | stacks on every hero and ticks; at expiry the stacks burst | clear them before then by taking a hit | Ritual Venom |
| Flaying Sweep | cast twice per cycle: a wide arc that hits hard and clears up to 8 Hellbrand stacks on whoever it hits | stand in one on purpose, defensives ready | Boneslicer |
| Chop Down | a three-hit tank combo; each hit leaves a puddle if the tank still has Hellbrand stacks | tank defensive; clear stacks first | Chop Down |
| Whirling Cleavers | three spinning blades bounce around the court | dodge | Axegrinder |

## What it needs that does not exist yet

Built today: Venom Volley and hard casts, Crushing Blow, the Channeler's
soft cast, Poison, Wound, the Diver's fixate-and-catch, the Juggernaut's
Breached and the Burner's Quenched bodies, Interrupt, taunt, threat.

New, roughly in order of how many pulls use them:

1. **Packs that aggro together** (social aggro), and 18 m aggro for camps.
2. **CC immunity** as a flag.
3. **Frontal cones** and sweeps on trash; **line attacks**.
4. **Random-target debuffs that a Winger dispels** (Binding Spit, Venom
   Bolt's Poison, Corroded). Note Isaac's cleanse rides on Mending, a 1.2 s
   heal on the GCD, not an instant dispel: another control flag.
5. **Stacking enrage reset by CC** (Frenzy).
6. **Ground puddles** (Acid Splash, Bloodletting, Chop Down).
7. **On-death bursts** (Venomling) and **heal-on-hit** (Thug).
8. **Healing absorbs** (Blood Toll).
9. **Gate groups and doors**, pylons, eggs.
10. Three boss scripts and the mini-boss script: soaks, tethers, mirrored
    damage, bouncing hazards, beams, stack-clearing hits.

## Clarity costs, flagged

- **Shared bodies.** Twelve bodies cover eighteen roles, so some share a body
  with a tint: Enforcer, Ringleader (gold, larger) and Cutter (white paint)
  all use the Elite body; Hexer, Brood Hexer (green) and Altar Chosen
  (painted, larger) use the Channeler; Thug, Bleeder (red) and Coil Spawn
  (violet) use the Grunt. The reference reuses models too, but "one look, one
  thing" suffers. New models later would fix it.
- **Prisoner body as an enemy.** Venomlings use the Prisoner body, which on
  the planet means a prisoner to free, not an enemy. With the planet shelved
  this matters less, but it is a reversal.
- **The Warden without prisoners.** The Chain Warden uses the Warden body
  but none of the Warden's prisoner mechanic.
- **Hatchlings are Divers.** The Diver's built rule (any crowd control
  catches and kills it) makes hatchlings easy for a Playmaker. That fits
  "CC and slows to lock them down" but is stronger than the reference.
- **Off-genus and borrowed bodies.** The Colossus is Magnarok; the Altar
  Fiend is Mordryn's summon.

## For the smell test

1. Does the **floor plan** read like a dungeon: a yard with a sealed den, a
   corridor of pens, a gate room and a fork?
2. Are the **packs** right: sizes, spacing (aggro rings overlapping where a
   chain pull is meant), the opening chain, the off-route packs?
3. Do the **mobs** ask enough different questions per segment?
4. Do the **bosses** feel like the reference's three in what they test?
5. The **interrupt load** against our one-interrupt crew: keep it (the
   control's job is to expose that) or soften it?
