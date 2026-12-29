# Spell effects: how to draw a move

Making or changing one? Follow the `/ability-fx` skill: it covers the process,
the timing and how to record a move. This page is the reference; the
research it came from is `SPELL_FX_RESEARCH.md`.

Ability effects are drawn by one shader (`SpellFx`) instead of ImGui's flat
circles and lines. This page is how it works, the rules every move follows,
and how to add one.

## The rules

1. **Hard tones and ink.** Four flat tones per colour, cut at a torn edge,
   with an ink line. No soft sprites, no gradients.
2. **Noise moves inside the shape.** Two scrolling noises multiplied; the
   shape itself is redrawn 12 times a second, like cels. Where it is stays
   smooth.
3. **Shapes are eaten away, not faded.** `erosion` tears a shape to nothing.
4. **The effect follows the body.** Trails are drawn from the fists in the
   baked art (`fists.txt`), on the clip's own clock. Never guess where a hand
   is or which way it went.
5. **Loudness is a budget.** A jab is a tick. Only the biggest moment of a
   kit may be the biggest thing on screen (Clarity: four heroes share it).
6. **Shape follows the source.** Fire is torn, sound is clean thin rings
   (`Kind::Wave`), rest is slow and nearly still.
7. **Light has the move's colour.** White floor light bleaches the shapes
   (`HeroFx::punchLight`).
8. **Colour has a meaning already.** Red is an enemy's attack. Wade: amber
   stripes for the lead hand, white wraps for the rear. Valthor's void is
   blue-black with stars and a hard pale rim, never ooze.

## How it works

`SpellFx` is a batch. While `ArenaView` draws the world, a move adds shapes in
the same layout pixels as the sprites, then `flushSpells(dl)` queues them into
the ImGui draw list, so they sort with the bodies around them. All shapes
share one vertex buffer, one shader and one premultiplied blend, so light and
ink overlap in one batch. The scene's emissive mask makes the bright tones
bloom (`SPELL_EMISSIVE` in `LookConfig.h`).

Nothing is remembered between frames: a move is a pure function of its age.
That makes it cheap to scrub, record and test.

| File | What it holds |
| --- | --- |
| `include/SpellFx.h`, `src/SpellFx.cpp` | Shapes, colours, the shader |
| `include/HeroFx.h`, `src/HeroFx.cpp` | The moves, built from shapes |
| `include/PunchFx.h` | Which hand, which way, which frame lands (tested) |
| `tools/sprite_forge/fists.py` | Measures a boxer's fists in every cell |

## Adding a move

1. Write it in `HeroFx.cpp` as a function of positions and times. Compose
   existing shapes first; a new `Kind` is a few lines in the shader.
2. In `ArenaView`, call it where the body is drawn (`drawPlayer`,
   `drawEntities`) so it sorts by depth, or in `drawAir` to be over everyone,
   then `flushSpells(dl)`.
3. Hide the stock effect it replaces in `drawAir`.
4. Look at it in the game, and log it in `DECISIONS.md`:
   `./build/Client --embedded --training --autoplay Wade --test-mode`.
