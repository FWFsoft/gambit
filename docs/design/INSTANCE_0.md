# Instance 0: the Mythic+ control

**Status: proposed, not built.** A human asked (2026-12-07) to replace the
open planet, its biomes and its objectives with an instanced dungeon near
the crash site, built like a World of Warcraft dungeon. The first instance is
a **control**: an original dungeon built to the measured shape of a real
Mythic+ dungeon, so that when a run feels wrong we can tell whether the
fault is our kits and numbers or our enemy and layout design.

## What a control means here

If a crew cannot clear a dungeon built to proven M+ proportions at the
target ratios below, the problem is the kits, the role tools or the tuning.
If it clears it on target and the run still feels flat, the problem is
enemy design, mechanics or layout. Every later instance is compared against
this one.

**Reference:** Altar of Fangs (WoW: Midnight, season 2), a +17 community
route on keystone.guru and Method's dungeon guide. Read 2026-12-07.

**What we take, and what we don't.** We take the *shape*: pull count,
forces, boss gates, pack sizes and spacing, travel between pulls, where
packs overlap so they can be chain-pulled, and which *answer* each mechanic
asks for (interrupt, dispel, sidestep, soak, kite, defensive). We do not
take their floor plans, enemy coordinates, boss fights move for move,
names or art. Rooms, enemies and bosses are our own, in our setting, with
our own bodies.

## The measured shape

From the route data (the dungeon's own enemy and forces table):

| Measure | Reference |
| --- | --- |
| Timer | 29:00 |
| Forces required | 817 of 1,008 on the map: **81%**, so about a fifth of the trash is skippable |
| Pulls | 15 (12 trash, 3 boss) |
| Bosses | 3, at **43%, 61% and 100%** of forces |
| Packs | 46; size median 3 (1 to 9) |
| Mobs per pull | median 7 (3 to 17); the opening pull chains 3 packs, 17 mobs |
| Forces per trash pull | median 7% of the requirement (5% to 15%) |
| Forces per segment | 42%, 17%, 38% (then boss) |
| Pack spacing | nearest neighbour about **4.5 pack radii** away |
| Walk between pulls | about **2 pack gaps** inside a segment; **7 to 9** after a boss |
| Floors | one in practice; boss rooms are arenas off the path |

What a pull is made of, nearly every time:

- **Fodder:** 1 force each, several per pull, a nuisance (heals on hit,
  explodes on death).
- **Mid mobs:** 5 to 7 forces, the bulk, each with one thing to answer
  (a must-kick cast, an enrage).
- **One or two anchors:** 25 to 30 forces, usually immune to crowd control,
  and the real kill target. They are where the tank-buster, the frontal and
  the big group hit come from.

The route's own notes are about anchors and timing: kill the anchors
first, pull the next pack only after the anchor's breath, chain the next
pack in on the way.

Each segment has **its own enemy cast**, so each stretch asks a different
question, and each ends in a boss that tests something new.

## The answers the dungeon asks for

Every mechanic in the reference, reduced to the answer it wants. This is
the list our instance must cover, on our own enemies. "Have" means our
engine already has it.

| Answer | Mechanic type | Our tool | Have? |
| --- | --- | --- | --- |
| Interrupt | Must-kick cast on a mid mob | Playmaker Shift+Q; Hexer's Venom Volley | Yes |
| Control (CC) | A channel that upgrades a spell if not stopped | Playmaker Shift+W; Channeler's rally | Yes |
| Interrupt chain | A boss casts 3 kickable casts back to back | Rotate kicks across the crew | Partly (one Playmaker) |
| Dispel | A random-player debuff that roots or ticks | Winger Shift+Q | Needs enemy debuffs |
| Reset an enrage | Stacking enrage on a mid mob; CC resets it | Any CC | No |
| Tank defensive | Tank-buster on a timer | Defender Shift+W; Brute's Crushing Blow | Yes |
| Face it away | Frontal cone or sweep from a CC-immune anchor | Tank positioning | No (trash has no frontal) |
| Sidestep | Puddles on melee hits, death puddles, line attacks, waves | Move | No |
| Stagger kills | Fodder that bursts on death | Kill order, damage control | No |
| Kill priority | Fodder that heals on hit | Focus, cleave | No |
| Healer cooldown | Big group hit plus a healing absorb | Winger | No absorb |
| Spread / stack | Cleave on random players; adds that want stacking | Positioning | No |
| Soak | Circles or beams that must be stood in | Positioning, defensives | No |
| Lock down adds | Hatchlings that fixate a random player | CC, slow, Herd | No fixate |
| Break a tether | Movement snaps a damaging link | Flash (D), dashes | No |
| Take the hit on purpose | Standing in an attack clears a stacking debuff | Choice | No |
| Gate | Destroy guarded nodes to open the path | Objective interact | Yes (objectives) |

So the role tools exist; the enemies mostly do not ask for them yet. That
alone is a strong guess at why pulls feel flat (decision 2026-12-06: "a
one-minute fight needs something to decide in it").

## Layout

**The concrete floor plans, packs and bosses are in `INSTANCE_0_PLAN.md`**
(generated from `tools/maps/instance0_layout.py`); the sketch below was the
first outline.

One floor. A room graph, authored as data, built into a map by a generator
(the same split as `MAP_PIPELINE.md`: the designer decides every pull, code
does the geometry and art). Our own setting: the entrance is a short walk
from the crash site.

```
 crash site
     |
 [A] Approach: open yard, 3 guarded pylons gate the way on   (seg 1, ~42%)
     |   4 trash pulls, packs overlap at two spots
 [B1] Boss 1 arena
     |   long walk (the only long one)
 [C] The Warrens: corridor and side rooms                    (seg 2, ~17%)
     |   2 trash pulls; one side room is skippable forces
 [B2] Boss 2 arena
     |   long walk
 [D] Gate room: mini-boss behind a sealed door               (seg 3, ~38%)
     |   then 5 trash pulls, a fork: two routes, one cheaper in time,
     |   one richer in forces; both meet at the last room
 [B3] Boss 3 arena
```

**Aggro range: about 20 yards (18 m, 990 px).** A human set it
(2026-12-07) to feel like WoW's. At 55 px a metre (`Config::World::METRE`)
that is 990 px, up from our 620 px. The whole layout is sized from it.

**Spacing, translated to our scale.** In the reference a neighbour pack sits
about 4.5 pack radii away, and packs are placed so that a careful pull takes
one pack and a deliberate one drags the next in. With an 18 m aggro range
that puts neighbour packs about 25 m apart (1,375 px) and a pack about 5 m
across its middle. Then:

| | Metres | Pixels | Walk at hero speed |
| --- | --- | --- | --- |
| Aggro range | 18 | 990 | |
| Neighbour packs | ~25 | ~1,375 | |
| Between pulls, in a segment | ~50 | ~2,750 | ~11 s |
| After a boss | ~200 | ~11,000 | ~44 s |

Hero speed is from `MAP_PIPELINE.md` (3,000 px in about 12 s, so about
4.5 m/s). WoW's run speed is about 6.4 m/s, so the same distances take us
about 40% longer. **Accepted trade (a human, 2026-12-07):** the walks,
44 s after a boss included, are dead time against Strategic Crunch, and
are accepted for now so the control keeps the reference's proportions.
Revisit once the pulls and bosses play well.

The map-unit to metre scale of the reference is inferred from its pack
spacing, not given, so these are starting numbers to check in play.

## Segments, enemies and bosses

**Superseded in detail by `INSTANCE_0_PLAN.md`.**

**Bodies: existing models only** (a human, 2026-12-07). Every body below is
checked in under `art/models/` and already baked to a sprite in
`assets/sprites/actors/`. No Meshy spend is planned.

| Body | Silhouette | Instance 0 role |
| --- | --- | --- |
| VenoxaridGrunt | street thug, light | Seg 1 fodder: heals on hit |
| VenoxaridElite | spiked jacket, bigger thug | Seg 1 mid: the enraging brawler |
| VenoxaridChanneler | robed, ringed staff | Seg 1 mid: the Hexer (must-kick) |
| VenoxaridBehemoth | hunched, clawed brute | Seg 1 anchor: CC-immune, sweeping frontal, dispellable root |
| VenoxaridHexTotem | spiked shrine | Seg 1 gate: the pylons |
| VenoxaridJuggernaut / Breached | armoured walker; armour cracked | **Boss 1**: the shield phase cracks it into the Breached body |
| VenoxaridDiver | gaunt, skittering | Seg 2: hatchling adds that fixate |
| VenoxaridWarden | keys, chains, heavy coat | Seg 2 anchor: CC-immune, channelled group damage, bite |
| VenoxaridOverlord | tentacled, many-armed | **Boss 2**: tethers, adds that mirror damage |
| VenoxaridPrisoner | thin, ragged | Seg 3 fodder: bursts on death |
| MagnarokBurner / Quenched | rock golem; cooled | Seg 3 mini-boss behind the gate |
| MordrynDemon | winged demon | **Boss 3** |

Three things to settle (flagged, not decided):

- **One look, one thing (Clarity).** Segment 2's caster and segment 3's
  caster have no bodies of their own, so they would reuse the Channeler
  with different spells. A tint per role (and the cast bar's colour) would
  keep them apart; otherwise a new model later.
- **Off-genus bodies.** The Burner is Magnarok, and only Venoxarid spawn
  today (decision 2026-11-15). Fine for a boss room, but it is a break.
- **A hero's form as a boss.** MordrynDemon is the summon of Mordryn, a
  kit in development. If Mordryn returns to the roster, the same body on
  both sides breaks "one look, one thing". Swap Boss 3's body then.

**Segment 1, the Approach (Venoxarid):** our existing cast plus answers.
- Fodder: grunt that heals a share of its hits (kill priority).
- Mid: Hexer (must-kick), a new enraging brawler (stacks; CC resets).
- Anchor: Brute (Crushing Blow) and a new CC-immune anchor with a sweeping
  frontal and a two-player dispellable root.
- Gate: three pylons, each guarded, pulse damage to anyone near; destroy
  all three to open the way.

**Boss 1 tests:** tank positioning (move the boss to a marked spot before a
phase or it empowers), a shield phase broken by soaks (group damage check),
spread for a cleave, dodge waves whose hit leaves a dispellable debuff.

**Segment 2, the Warrens (new cast):**
- Mid: a caster whose bolt must be kicked, and whose channel (CC to stop)
  upgrades the bolt to hit the whole crew.
- Anchor: CC-immune, channelled group damage, tank-buster bite.
- Melee whose hits leave puddles; eggs that hatch fixating adds.

**Boss 2 tests:** constant group damage (healer load), a three-cast
interrupt chain, a random-player combo (a line charge, then a frontal),
tethers broken by movement, an add phase where adds mirror damage to the
boss (stack them, CC them, use cooldowns), adds that cast kickable spells.

**Segment 3, the Gate room and the fork:**
- Mini-boss (CC-immune): spread for its cleave, group for the adds it
  spawns, dodge moving hazards, a frontal with pushback.
- Fodder that bursts on death (stagger kills).
- Mid: a must-kick group-damage caster with a channelled line attack.

**Boss 3 tests:** soak beams, a stacking debuff cleared only by taking a
particular hit on purpose, a tank combo for a defensive, bouncing hazards.

## Run rules

- **Forces bar** to 100%, plus all three bosses, to finish. The map holds
  about 123%.
- **Run clock, no stakes yet:** a human chose (2026-12-07) to dial back
  rounds and the timer until the instance plays well. The run clock is shown
  and recorded, deaths add their penalty to it, but nothing fails or upgrades
  on it. A real timer comes back once pulls and bosses feel right, set from
  the sim (the reference's ratio is about 1.9 minutes a pull, bosses
  included).
- **Key levels, difficulty scaling and affixes: not now** (a human,
  2026-12-07). The instance is tuned at one difficulty first. When they
  come, key levels scale enemy health and damage, and each affix should
  make a different build or role tool shine.
- **Off for now:** the storm, rounds, raids on the ship, night and scrap
  banking. A match is: land at the crash site, walk into the instance, clear
  it. What comes back, and in what form, is decided after the instance plays
  well.

## What we measure (ArenaSim)

The control is only useful if the same numbers are read every run:

| Measure | Target to start from |
| --- | --- |
| Trash pull length | 45 to 75 s (decision 2026-12-06) |
| Boss fight length | 90 to 150 s, to set |
| Tank damage taken | a share of max health per second, to set |
| Healer time casting | over 60% in a pull |
| Interrupts needed | per minute, per segment |
| Deaths and wipes | per segment |
| Clear time | per run |
| Dead time | walking with nothing to decide, as a share of the run |

## Build order

1. **Instance framework:** a match mode with no rounds, storm or raids;
   instance map loaded from the crash site, forces bar, run clock (shown,
   unscored), death penalty, 990 px aggro inside instances, boss doors
   that open on a kill. Planet code shelved behind a flag, not deleted.
2. **Room-graph generator:** data file (rooms, corridors, pack spots, gates)
   to a Tiled map, in `tools/maps/`.
3. **Segment 1 and Boss 1** with the missing answers it needs (frontals on
   trash, enrage, heal-on-hit, dispellable root, pylons). First playable
   slice; measure it.
4. Segments 2 and 3, bosses 2 and 3.

## Open questions for a human

1. ~~The run loop~~ (answered 2026-12-07): rounds and the timer are dialled
   back; a run is crash site to last boss, with an unscored clock.
2. ~~Progression~~ (answered): no key levels or scaling yet.
3. ~~Aggro range~~ (answered): about 20 yards, 18 m, 990 px.
4. ~~Bodies~~ (answered): existing models; the casting above needs a look.
