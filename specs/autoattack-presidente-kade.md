# El Presidente and Kade in a world of auto-attacks

Status: the human's notes from a playtest (2026-11-28), with how each one is
being built. Issue #101 (C5) asked how these two LMBs become auto-attacks;
this is the answer. Animations come later (the human will add wrestling
clips once the moves behave); this pass is about behaviour.

Controls are the classic (click-to-move) scheme unless marked otherwise:
RMB moves or attacks, A then LMB attack-moves, W is the second ability, Q
the third, LSHIFT the fourth.

## El Presidente

### Lucha Libre is his auto-attack
- RMB on an enemy: he walks up to it and grabs it with Lucha Libre. LMB is
  no longer needed for the grab.
- Grabbing gives Resonance, as before. With Resonance his moves change to
  their alternate forms (below).

### The grapple: a collar-and-elbow tie-up
- Holding a foe is no longer a Donkey Kong overhead carry. They are locked
  head to head (both grabbing each other high on the body), at ground
  level in front of him.
- Both are slowed: he can walk them forward, but slowly.

### Látigo: throwing a held foe
- RMB on another enemy while holding: if it is in throw range he throws
  the held foe at it (walks into range first if not).
- Attack-move while holding: throws the held foe at the spot he
  attack-moved to.
- The throw: first a distinct spin that knocks away everyone near him,
  then an Irish whip at the target.
- The thrown foe runs (on its feet, not flying) toward where it was thrown,
  like being whipped into the ropes.
- When it collides with something, the first creature it hits is
  Stunned; the thrown foe flips forward, hits the ground, and knocks up
  everyone else it hit. If it reaches the spot without hitting anything,
  it still flips and lands there.

### Pesado (W): a Sion-style run
- Holding W starts him running toward the cursor, steering after it as
  long as W is held, like Sion's ultimate in League of Legends.
- He builds up to full speed over a short time; he does not start at full
  speed.
- No cooldown, and it can be held indefinitely.
- The first enemy he runs into is grabbed (grappled). Picking someone up
  this way takes some speed off the run.
- Running while carrying a foe: his speed ramps up more slowly, and every
  enemy he runs through is knocked up.
- Releasing W while carrying a foe ends with a Látigo straight in the
  direction he was running. Releasing empty-handed just stops the run.
- Already holding a foe from Lucha Libre and pressing W: he picks them up
  and runs with them (carrying).
- While running he can still: attack-move (throws, Látigo), RMB an enemy
  (Látigo), LSHIFT (Grande Rana Bomba). Any of these ends the run.
- Carry pose while running: like the Rock Bottom set-up or a spear while
  carrying, his head under their arm, arm across their body gripping their
  back, their arms and legs out ahead of them.
- The old Bomba (W while holding) is gone: W while holding is now the run.

### Grande Cajones (Q): a targeted chop
- Now that there is targeting, Q is a chest chop on one enemy instead of a
  cone: it slaps the buffs off them (purges buffs, Vulnerable, Weakened,
  as the cone did).
- Abrazo de Oso (Q while holding) stays exactly as it is.

### El Splash de Rana and Grande Rana Bomba (LSHIFT)
- Unchanged: both work as wanted.

### The action bar follows the form
- While he holds a foe, each button shows the name of the move it now does
  (Látigo, the carry run, Abrazo de Oso, Grande Rana Bomba), and hovering
  it shows that move's description.

## Kade

His LMB placed a Refraction Wall mirror, which does not fit an auto-attack.

### Auto-attack: plant, blast, hop (Kalista-style)
The heart of his auto-attack is a ranged shot with a hop, like Kalista's in
League: plant your feet, blast, hop. It stands still to shoot like any
ranged auto, then hops. (Human's correction, 2026-11-28: the earlier
"two leaps every time" build was wrong.)
- **Dropping a mirror (two leaps).** Only when he drops one: RMB on an
  enemy that none of his mirrors reaches, with a charge ready; or a mirror
  placed with attack-move. (1) He leaps to where the mirror goes (the
  target's feet, or the attack-move spot) and slams it down, knocking the
  target back a little. (2) He plants, blasts the mirror, and hops away:
  the shot carries on into the target he dropped it on, else the nearest
  enemy (a 500 ms stun).
- **An enemy within reach of one of his mirrors** (or no charge left):
  just (2): plant, blast it directly (300 ms stun), hop.
- **RMB on a mirror**: just (2): plant, blast the mirror, and the shot
  carries on to the nearest enemy within the mirror's reach (300 ms stun).
  A mirror's reach equals his own (240 px), so mirror then enemy is about
  twice his range. Each mirror shows that reach as a ring (faint, bright
  when hovered or with attack-move armed), so he can see who it reaches.
- **Mirror chains extend his range on their own.** RMB on an enemy out of
  his direct reach that a chain of his mirrors reaches (him to a mirror,
  mirror to mirror, the last mirror to the enemy, each hop at most 240
  px): he stays where he is, plants, and the shot ricochets through the
  mirrors into it (300 ms stun), then hops. Hovering such an enemy draws
  the path the shot would take. Out of reach of any chain, he walks in as
  usual.
- Like Kalista: a ground right-click during the wind-up does not cancel
  the attack; it sets which way he hops. With none he hops straight back
  from what he shot.
- Mirror charges come back every 12 s (was 5 s, too fast to be a choice).

### Placing mirrors: attack-move
- Placing a mirror no longer has a button of its own. Attack-move (A) for
  Kade shows a mirror under the cursor and a ring for the maximum range
  (El Presidente, holding a foe, gets a ring for his throw's reach the
  same way).
- LMB with that preview up places a Refraction Wall there (charges as
  before), and if an enemy is within range of the new mirror he shoots a
  blast off it into that enemy.
- Modern controls: LMB on the ground (no enemy under the cursor) places
  the mirror; LMB on an enemy attacks it.

## Open questions
- Kade: an enemy within a mirror's reach is shot directly, not through
  the mirror.
- El Presidente: Q's chop picks the enemy under the cursor, else his
  current attack target, within 120 px; it does not walk him into range.
