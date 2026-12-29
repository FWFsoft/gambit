# Spell effects: the research

The research behind `SPELL_FX.md` and the `/ability-fx` skill, copied here
from the "Spell effects playbook" artifact (2026-12-29) so it outlives the
artifact. The artifact has a live lab: press 1 to 7 to cast a spell, scrub it
frame by frame and switch each technique off to see what it adds:
https://claude.ai/artifact/9Re6iuNhrHHsex69hndmrd (Noah's account).

Great spells are not made of more particles. They are a few big, readable
shapes with moving noise inside them, cut into flat anime tones, on a strict
clock of wind-up, hit and fade.

## What the greats do, and what we take

- **World of Warcraft (Luis Aguas): dark behind, bright in front.** A spell is
  a play with a beginning, middle and end. Darkest layers at the back,
  brightest in front, small sparkles on top at the end. Channelled beams have
  three parts (hand, beam, target) and hand and target match. Start at 11 and
  dial back; check values in greyscale.
  *Take:* a dark shape behind every glow, matching hand and hit effects, a
  greyscale check on every spell.
- **Diablo 3: noise times noise times two.** Two or three scrolling noise
  textures multiplied, doubled to restore brightness. The motion never visibly
  repeats, so 7 particles look like a living flame. One blend that can cover
  and glow at once, because pure additive light turns a busy screen white.
  Smoke has its light painted in (fixed camera, fixed sun).
  *Take:* all three. Gambit also has a fixed camera and one key light.
- **Guilty Gear, FighterZ, Tokon (Arc System Works): drawn frames in 3D
  space.** Poses are held instead of smoothed; most hit effects are 2D images
  swapped each frame. Tokon's Optic Blast can be charged and bounces off the
  floor.
  *Take:* hold effect shapes for several frames while movement stays smooth;
  give a beam a real surface to bounce off.
- **Smash Bros (Sakurai): flash, blast, smoke.** A bright burst of light, then
  the boom, then a puff of smoke. Orange fire alone is not enough. Freeze the
  action briefly at big moments; Ultimate's Special Zoom adds a coloured
  background and sparks that point at the hit.
  *Take:* three beats on every hit, plus a short freeze scaled to the hit.
- **80s anime: light through a hole in the cel.** Beams were shot in several
  exposures, lit from under the table, with a second out-of-focus pass. Film
  added a red/orange halo round the brightest light, and grain. Kanada's
  school: angular, geometric fire and impact frames. Obari and Itano: round
  explosions, stark shading, irregular timing.
  *Take:* stacked glows of different sizes with a warm outer halo, spiky star
  flashes, round inked blast clouds.
- **League of Legends (Riot): hierarchy before beauty.** Every effect has
  primary parts (bright, sharp, strong shape) and secondary ones (dimmer,
  softer, smaller). No pure white or black. The drawn area matches the real
  hit area. A projectile is brightest and sharpest at its front edge.
  *Take:* decide the one thing a player must see; make everything else
  quieter.

## Eight techniques

1. **Erode, never fade.** Raise a threshold through noise so the shape burns
   away with a crisp edge (`field = mask + (noise-0.5)*rough - erosion`).
2. **Multiply two noises, times two.** Scroll at similar speeds and doubling
   scales (1, 2, 4). Very different speeds look like two sliding pictures;
   close scales pulse. Keep mid-grey: black eats the motion.
3. **Four tones and an ink line.** Deep, mid, hot, core, cut with hard steps;
   the outermost sliver is near-black ink. This is what makes a flame anime and
   ties it to the inked heroes.
4. **Merge puffs by tone, not by puff.** Every puff's ink first, then every
   deep tone, then mid, hot, core. Dozens of circles fuse into one flame with
   one outline. Puff by puff gives fish scales.
5. **One premultiplied blend for fire and smoke.** One number decides cover
   or add; smoke, ink and glow share a draw call.
6. **Stack the glow, warm the edge.** Three blurs of different widths, the
   widest pushed toward red. Colours above 1 so only the hottest parts bloom.
   Tint the core; don't let it go white.
7. **Shapes on twos, travel on ones.** Hold each noise drawing for 1/12 s
   while position updates every frame. Hand-drawn feel; controls and hit
   timing stay at 60.
8. **Each spell is a function of time.** No stored particles: positions come
   from a hash of the index and the spell's age. Pause, scrub, replay; late
   frames can't drift.

## Seven recipes (timings are starting points for the eye)

- **Chaos bolt.** A rune draws on under the caster while sparks curve into the
  hand; the orb swells, then shrinks just before release. Sideways star flash
  at launch; the bolt eases in so it seems to accelerate. Give it a face (a
  horned skull, jaw opening as it flies). A wide flame ribbon and two thin ones
  coiling round it. Hit: spiky star for 120 ms, round inked blast, ground
  ring, smoke. *The excitement is in the silhouette.*
- **Fire breath.** Quick inhale; white-hot jet for the first third; ~84 puffs
  in a cone merged by tone; tips cool to red then to black smoke lit from the
  upper left; floor cracks stay hot after. *Hot at the source, dark at the
  tips.* Bodies inside the flame are drawn again faintly on top (Clarity).
- **Optic beam.** Visor glint grows into a thin aim line (the telegraph).
  Widest in its first tenth, then settles: that overshoot is the punch. Noise
  eats the edges, the core stays solid, two arcs coil round it. Pressure
  rings slide along; the splash at the target flares wider than the beam.
  Ends by collapsing to a thread, leaving a molten groove and steam. *The
  impact end is bigger than the muzzle.*
- **Rune seal.** Draw the circle on by sweeping its angle with a bright pen
  tip; an inner circle turns the other way. Glints lock onto the rim in
  sequence. Ignite: overbright, star flash, ring. A light pillar in two halves,
  behind and in front of the targets. *The circle is the hit area.*
- **Tentacles.** Rift opens (black hole, torn bright rim, cracks); bubbles,
  then a splash. Each tentacle is a tapering ribbon whose bend travels root to
  tip, overshooting on the way up. Two rear back, then slam in 55 ms. *Sort
  them with the characters, some behind, some in front.*
- **Phantom hand.** Rift first, wisps rising. The hand rises half-closed, the
  fingers spread and hold (the hold is the threat), then it clenches in 80 ms
  with two afterimages. Crush flash, two staggered rings, erodes from the
  wrist up. *Stillness before the grab makes the clench frightening.*
- **Fire geysers.** Cracks glow in eruption order (the telegraph); vents spit
  sparks as pressure builds; each column reaches full height in its first
  quarter, then thins. Rocks arc out and cool to grey; smoke last. *Three in
  rhythm, each bigger, beats one large one.*

## Where spectacle fights the pillars

- **Four players cast at once.** Draw allies' spells dimmer and thinner than
  your own, enemy telegraphs above all player effects, and test with four
  casters.
- **Bodies vanish inside fire.** Draw covered targets again faintly on top.
- **Colours are spoken for.** Red is enemy danger, acid green Poison, violet
  Weakened.
- **Flashing can cause seizures.** Xbox guideline 118: more than about three
  flashes a second, or flashes over ~20% of the screen, are a problem
  (stricter for saturated red). Cap full-screen flashes across all players.
  Ship a "reduce flashes and shake" setting with impact frames.

## Build order, and where it stands

1. Effect renderer (one shader, one premultiplied blend). **Done:** `SpellFx`.
2. Float target and a third, warm glow. Open.
3. An effect lab in game (pause, scrub, layer switches). Open; the artifact
   lab and `/ability-fx` capture stand in.
4. Flame and smoke family (Volgore's shockwave, wreck fire). Open.
5. Creatures of magic (tentacles, hand, skull); Valthor's Hand Below first.
   Partly done.
6. Impact frames, with the reduce-flashes setting. Open.

Off the shelf: Effekseer (MIT, OpenGL/WebGL) gives artists a UI but adds a
dependency and cuts against "APIs over UIs". Reconsider if an effects artist
joins.

## Sources

Read directly: Luis Aguas on WoW VFX (80 Level, 2018); "The VFX methods of
Diablo 3" (JangaFX, after Julian Love's GDC 2013 talk); 80 Level's anime laser
and fire beam breakdowns; "Dangerous Light" (Animation Obsessive); Masami
Obari (Animétudes); Simon Schreibt on Fallout 4's explosions and RiME;
Real Time VFX on blend-add as premultiplied alpha.
From summaries only: Riot's VFX style guide; the Guilty Gear Xrd GDC 2015
talk; Sakurai on explosions; Special Zoom; Cyclops in Marvel Tokon; Xbox
accessibility guideline 118. No developer breakdown was found for Chaos Bolt,
Bowser's fire breath or Tokon's Optic Blast: those recipes are
reconstructions.
