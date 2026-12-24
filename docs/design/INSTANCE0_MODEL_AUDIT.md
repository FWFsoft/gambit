# Instance 0 model audit: who wears whose body

Instance 0 has 19 enemy kinds (`instanceMobDef`, `src/ArenaData.cpp`) and
**9 bodies** between them. Most kinds are a borrowed body with a tint and
a size. This lists who shares what, and which new models would add the
most, ranked, with what each should look like. Noah makes or sources the
models; they go through the usual route (`art/models/README.md`, the
`/character-art` skill).

Counts are mobs on the planned route (`instance0_layout.py`, packs with a
pull), so they show how often a player sees each body in one run.

## Who shares a body today

*Update 2026-12-19: the Cutter, the Altar Chosen and the Altar Fiend now
have their own bodies (numbers 1 to 3 of the ranked list below), with no
tint. The table shows how it was before.*

| Body (model) | Wears it | On the route | How they are told apart |
|---|---|---|---|
| **VenoxaridElite** | Enforcer (seg 1), **Cutter** (seg 3), **Ringleader** (seg 1-3) | 20 + 20 + 6 = **46** | Cutter: white paint tint. Ringleader: gold, drawn 1.35x |
| **VenoxaridGrunt** | Gutter Thug (seg 1), **Bleeder** (seg 2), **Hatchling** (eggs, Slag Spray), **Coil Spawn** (Boss 2) | 13 + 12 + 14 eggs and every Spray + every Death Coil | Bleeder red, Hatchling green at 0.6x, Coil Spawn violet |
| **VenoxaridChanneler** | Hexer (seg 1), **Brood Hexer** (seg 2-3), **Altar Chosen** (seg 3) | 10 + 9 + 3 = 22 | Brood Hexer green; Chosen paint tint, 1.3x |
| **VenoxaridBehemoth** | Yard Hulk, **Brood Overlord (Boss 2)** | 5 + boss | Overlord violet, 1.25x |
| **VenoxaridWarden** | Chain Warden, **The Altar Fiend (Boss 3)** | 2 + boss | Fiend crimson, 1.5x |
| **VenoxaridHexTotem** | Hex Pylon (seg 1, the den door), **Conduit Pylon** (seg 3) | 4 + 4 | Conduit orange |
| VenoxaridPrisoner | Venomling | 16 | its own |
| MagnarokBurner | Slag Colossus | 1 | its own (the Quenched sheet exists too) |
| VenoxaridJuggernaut (+ Breached) | Iron Juggernaut (Boss 1) | boss | its own |

**Bodies made and not used in Instance 0:** `VenoxaridOverlord` (a sheet
in `assets/sprites/actors/`; the layout names it Boss 2's body, but the
mob is drawn as a Behemoth), `VenoxaridDiver` (a sheet; the Hatchling was
planned on it), and `MordrynDemon` (the layout names it Boss 3's body,
but it is a hero's form: `INSTANCE_0.md` flags this, and it would make
the last boss look like a player).

What the sharing costs, by the pillars:

- **Clarity.** A tint is the only thing between kinds with different
  answers. A Cutter and an Enforcer are the same shape; a Bleeder (step
  away from its pools) is a red Thug; two of three bosses are trash
  bodies drawn bigger. At a glance in a fight, shape reads before colour,
  and our tints sit under hit flashes and coloured light (the look pass
  lights segment 2 green and segment 3 red, which shifts every tint).
- **Story** (`INSTANCE0_NARRATIVE.md`). Segment 3's cast, the painted
  Cutters, the Chosen and the Fiend, is the payoff of the instance, and
  it is the part most made of borrowed bodies.

## Free wins first (no new model)

1. **Boss 2 on its own body.** Draw the Brood Overlord with the existing
   `VenoxaridOverlord` sheet instead of a violet Behemoth. A code change
   (the mob's actor name), plus a check that the sheet has the poses its
   casts need. It also stops the boss looking like the Yard Hulks the
   crew killed five of on the way.
2. **Hatchlings on the Diver's body.** The `VenoxaridDiver` sheet is a
   small fast Venoxarid, which is what a Hatchling is. Only the drawing
   would change; the Hatchling keeps the Grunt's rules. Check it against
   the Coil Spawn and the Thug with `tools/sprite_forge/silhouette.py`.

## New models, ranked

Ranked by what each adds: how often it is on screen, how different its
answer is from the kind it shares a body with (Clarity), and how much of
the story it carries.

1. **The Altar Fiend (Boss 3).** *Done 2026-12-19.* The end of the instance, on a Chain
   Warden's body. *Look:* the thing the altar was built to call: taller
   than the Juggernaut, gaunt and long-armed, black basalt skin cracked
   with the altar's red light (the same red as the court's light and the
   four corner stones), a crown of horn or broken stone, chains from the
   altar trailing off its wrists (it is bound to the altar, as the
   Colossus was to its conduits). It should never read as a hero, so not
   Mordryn's demon. Poses: idle, walk, melee, a two-arm cast (Altar
   Rite), a death.
2. **Cutter.** *Done 2026-12-19.* 20 on the route, all of segment 3's trash, on the
   Enforcer's body. *Look:* a lean, painted Venoxarid cultist: bare
   arms in white ritual paint (bands and handprints), a hooked blade in
   each hand, a cloth hood, hunched forward. Lighter and faster-looking
   than the Enforcer's armoured brawler, so seg 1 and seg 3 read as two
   different gangs, the second one devoted.
3. **Altar Chosen.** *Done 2026-12-19.* Only 3 on the route, but each one casts Toxic
   Surge, the lines a player must read. *Look:* a robed priest taller
   than the Hexer, a bone mask, a censer or a burning staff held high
   (the cast reads from the raised arm), toxic green smoke from the
   censer. Distinct from the Hexer at a glance: robe and mask, not the
   Hexer's crouch.
4. **Bleeder.** 12 on the route, and Bloodletting is a dodge. *Look:* a
   wiry Venoxarid with a long curved knife, blood-soaked wraps, glass
   vials of blood across its chest (they are what spills into the
   pools). Never a red Thug: a thinner frame and a blade held low.
5. **Brood Hexer.** 9 on the route, on the Hexer's body in green. *Look:*
   a brood keeper: an egg sac strapped to its back, glowing faintly
   green like the brood sacs on the pens' walls, a staff of grown pods.
   Ties the pens' dressing to the enemy that tends them.
6. **Conduit Pylon.** 4, all at the Colossus, on the Hex Pylons' body in
   orange. *Look:* the Coalition's own containment pylon, repurposed: a
   steel column with hazard stripes and a cracked glass core glowing
   orange, chains or cables running off it toward the Colossus. It
   should look like station machinery, not a gang totem, because that is
   the story: the Crest is using the station's own binding rig.
7. **Ringleader.** 6, a gold Enforcer drawn larger. *Look:* the gang's
   boss in the yard: a crest-shaped headdress (the gang's name), a heavy
   coat with trophies on it, a chalice or bowl it raises for Blood Toll.
   Lower than the above: its size and gold already separate it from the
   Enforcer.
8. **Coil Spawn.** Comes from Boss 2's Death Coil, a violet Thug.
   *Look:* a coiled serpent larva, low to the ground, violet like the
   pit. Lower priority if the Hatchling moves to the Diver (2 above):
   then a violet Diver may do.

Not on the list: Venomling (its own body; a dosed prisoner fits the
story), Yard Hulk, Chain Warden, Hex Pylon, Thug, Enforcer (each is the
original owner of its body), the Juggernaut and the Colossus (their own).

## For whoever makes them

- Follow `docs/design/ART_DIRECTION.md`: characters are the brightest
  things on screen; enemies read against the dark world.
- Each new body needs a silhouette check against what it used to share
  with: `python3 tools/sprite_forge/silhouette.py`.
- Making a model with Meshy spends credits. Ask first; see
  `art/models/README.md`, "Spending credits".
