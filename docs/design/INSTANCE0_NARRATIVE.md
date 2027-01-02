# Instance 0: the story of the place

**Status: direction agreed with Noah, 2026-12-24.** This replaces the
2026-12-16 proposal (a street gang in a sealed Coalition station). The map
and set pieces in the game were built from that older story; "What the look
still has to change" lists the gaps. Read `SETTING.md` first for the tone.

Every beat is told by the place itself: the floor, the light, the set pieces
and the enemies in it. There is no text on screen and no cutscene inside the
instance. A player who never reads a word should still come out knowing what
happened here.

## The story

1. **The cult.** Under the outskirts of the mega-city, a Venoxarid cult digs,
   breeds and sacrifices in secret. They believe something sleeps below, and
   that venom will wake it.
2. **The crash.** In the middle of a ritual, the crew's ship comes through
   their ceiling. The cult takes it as **the sign they prayed for**.
3. **The relic.** The crew is out cold for a few hours. By the time they
   wake, the cult has stripped the wreck and carried the warp drive down to
   the altar as a holy relic.
4. **The way out is down.** Without the drive there is no leaving the planet,
   so the crew goes after it.
5. **The god is real.** The cult wires the drive into the altar, and what was
   sleeping starts to wake.

## What the player should take away

- **These aliens are evil and deadly.** The first ones the crew meets
  deserve it. The crew decides they all do, which is the mistake the city
  plays on later.
- **Both sides misread each other.** The cult thinks the crew is a sign. The
  crew thinks the cult is the whole planet.
- **The deeper you go, the less it is a hideout.** Scrap and fires give way
  to pens, then to ritual paint, then to the altar.
- **The horror is the place's, not the crew's.** The heroes stay cocky all
  the way down. That contrast is the tone.

## The route, beat by beat

Each part has its own floor, palette and light, so a player knows where they
are from one screenshot. The floor plan and the pulls do not move
(`MAP_PIPELINE.md`).

### The crash site

- **Beat:** *you came through their roof.* A shrine lies broken under the
  ship.
- **Light:** cold city neon falling through the hole far above, and the
  warm, smouldering wreck. The hole is the landmark you leave behind.

### Segment 1: the Approach

- **Beat:** *they are worshipping our ship.* The cult strips the wreck and
  prays to the pieces. Drag trails lead down like a procession.
- **Set pieces:** fires at the packs; stacked hull plates along the den
  approach, tended as offerings; the Hex Pylons, the shrines that seal the
  den door.
- **Boss 1, the Iron Juggernaut:** the cult's champion, wearing the ship's
  hull as sacred armour. Break it and the plates come off (the Breached
  body). Its scrap heaps are piles of our ship.

### Segment 2: the Brood Pens

- **Beat:** *they are breeding the faithful.* Wet floor, eggs and slime, lit
  venom green by the brood itself.
- **Set pieces:** glowing egg beds, so you see eggs before you step on them;
  pen bars along the corridor.
- **Boss 2, the Brood Overlord:** the cult's living saint, chained in her pit
  and worshipped there.

### Segment 3: the gate room, the fork, the court

- **Beat:** *they are feeding something.* Dark stone and ritual paint, with
  light that turns redder toward the altar.
- **The Slag Colossus:** a captured Magnarok, bound by four conduits, its
  fire drained toward the altar.
- **The prisoners (the Venomlings):** thin figures in tatters, dosed with
  venom until they burst. Keep who they are **vague**: no props or clothes
  that explain them. Some may be other genera from the planet.
- **Set pieces:** the binding rig with molten cracks running toward the
  altar; red braziers along both forks, closer together near the end.
- **Boss 3, the Altar Fiend:** the god, awake. The warp drive is wired into
  its altar, the brightest scenery light on the map.

## What the look still has to change

None of this is built. Each item needs its own review before it ships.

| Now | The story needs |
| --- | --- |
| An open yard that reads as outdoors | Underground: cave and carved temple |
| Nothing overhead at the crash | The roof hole and its cold neon light |
| Gang yard and scrapyard dressing | Offerings, procession trails, ritual paint |
| Nothing of the ship at the altar | The warp drive, wired in |
| One Prisoner body, Venoxarid | Possibly bodies from other genera |

Crash scorch, real wreckage, firelight and blended ground from the look study
(branch `instance0-look-study`) still fit.

A look change moves no floor plan, pull, pack, aggro range, collision or line
of sight. The sim's walk check runs on every change to prove it.

## Open questions

- **Names.** The cult and its god have none. "The Crest" and "the containment
  station" belonged to the old story; do not use them in new work.
- **Freeing prisoners.** Today they are enemies that burst when killed.
  Letting players free some would be a gameplay change, not agreed.
- **Sarah.** Whether any trace of her turns up here is undecided.
- **After the altar.** Whether the crew leaves with a working drive is
  undecided. The setting expects the repairs to drag on.
- **The coolant pool.** `INSTANCE_0_PLAN.md` puts one in the gate room for
  the Colossus's Quench. It is not on the map, and adding it changes
  gameplay.
- **Boss 3's body.** `INSTANCE_0.md` plans Mordryn's demon form;
  `ART_DIRECTION.md` describes a newer body made for the Altar Fiend. The
  story fits either.
