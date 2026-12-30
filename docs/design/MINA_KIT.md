# Mina, the Professional: kit sheet

**Status:** built, needs review (2026-12-05). The design was agreed with the
human in conversation; the numbers are a first pass from ArenaSim and need
a playtest. Playable in training and pack trials. Her moves are Mixamo
soccer takes (see Art).

## The fantasy

A former football star turned space bounty hunter. She is the crew's
**Striker** and plays like a marksman: ranged, but not a caster. Her weapon
is a C4 ball that she bounces off enemies' heads and back to her feet, like
a thrown shield, and sets off when she chooses.

## The ball

- **Kick it out.** Kick (Q) sends the ball at the enemy nearest the cursor.
  It bounces off **3 heads** and comes back to her feet. **Each head adds
  +1 Heat** (0 to 10).
- **Time the return.** As the ball comes back, a band lies on the ground
  around her and a ring closes through it. Kick while the ring is in the band:
  it turns white (the HUD reads "KICK NOW") from 150 ms before the ball lands to
  200 ms after. A Kick then is **Perfect**: +1 Heat, one more head, 1.5x
  damage and a faster ball.
- **Same move, different outcome.** Every ball move has a weaker form in the
  same motion when the ball is not at her feet: a **mini ball** that
  explodes on contact. It still deals a little damage, but **never adds
  Heat**. A Kick pressed too early is a mini ball, so mistiming costs the
  Heat, not the damage.
- **The auto never takes it.** Boot Shot (the auto) is always a mini ball.
  The ball is left for her buttons, so a ball at her feet is a choice:
  Kick it on, or spend its Heat with Penalty, Stick or Scatter Shot.
- **The ball's trip is made to be watched.** Fast out, a stop on each head,
  then a slow lob back whose landing is the Perfect window. The timings are
  in `include/config/MinaConfig.h`.
- **Energy.** Kick, her main builder, costs 25 energy (100 max, 12 back a
  second). A Perfect Kick gives 15 back, so good timing nearly pays for
  itself and mashing runs dry. Everything else is free.
- **Three jobs (the 2026-12-08 rework).**
  - **Build Heat:** Kick (+1 a head), Stick (the ball rides one enemy:
    +1 every 1.5 s, and its blast ramps), Call for It (+1 for every enemy
    the ball passes on the way back).
  - **Cash in without spending:** Penalty (an execute) and Scatter Shot
    (two or more targets) read the ball's Heat and leave it on the ball.
  - **Spend:** Detonate (and the Big One) set the ball off. A spent ball
    re-forms at her feet, cold, after 1.2 s.
- **The nuke:** Stick a priority target, Call for It back through the pack
  to fill the ball, Penalty the target (the ball goes in and stays on it,
  the target is primed), then Detonate: an execute on everyone it catches
  (every enemy in the blast below 40% takes x2.5).

A Striker has no crowd control (`ARCHETYPES.md`): none of her moves stun,
root or move enemies. Like every Striker, she gets +50% damage on stunned,
airborne or grappled enemies.

## Buttons

Each ball move does something different to the ball's Heat and hits a
different shape:

| Key | Ability | Cooldown | Heat | With the ball | Without |
| --- | --- | --- | --- | --- | --- |
| Auto | **Boot Shot** | 0.65 s | none | mini ball, 10 in 40 (never takes the ball) | same |
| Q | **Kick** | GCD, 25 energy | **builds**, +1 a head | 3 heads (12 each), back; Perfect: +1 Heat, 4 heads, 18 each, 15 energy back. The Big One first when it is hers to kick | mini ball, 14 in 60 |
| W | **Stick** | 8 s | **builds** | a ball (the Big One first) flies to one enemy and rides it: +1 Heat every 1.5 s, and its blast +10% a second, up to +60% | mini sticky bomb: 30 in 70 after 1 s |
| E | **Detonate** | none, off GCD | **spends**, area | off where it is: (20 + 10 per Heat) x Stick's ramp, radius 70 + 9 per Heat. If it catches Penalty's primed target: x2.5 on everyone in it below 40%, x1.5 on the primed target above. At 10 Heat a Golazo: allies within 300 +1 Empowered | (needs a ball) |
| Shift+Q | **Penalty** | 8 s, 1 s cast (she runs up to 100 px) | **reads**, one target | an execute: 30 + 12 per Heat on one enemy, x2.5 below 40%; no Heat spent. The mark first. With the ball at her feet it goes in and stays on the target. Primes the target for 4 s: her next Detonate or Big One that catches it is an execute on everyone it hits, and burns red. The target wears a draining red ring and the bombs that would catch it count down | same, the ball stays |
| Shift+E | **Scatter Shot** | 10 s | **reads** | five balls in a fan, each 10 + 6 per Heat in 60, going off on the first enemy; no Heat spent | (a ball forming) three mini balls |
| Shift+W | **Bicycle Kick** | 14 s, off GCD | **leaves it** | flips back 160; the ball stays armed where she stood | a mini mine (30 in 80) where she stood |
| Shift+F | **Call for It** | 10 s, off GCD | **builds** | every ball away (hers and the Big One) lobs back to her, hitting everything it passes over (15 + 2 per Heat) and +1 Heat a head, ramp kept; lands in the Perfect window | (needs a ball away) |
| R | **The Big One** | 60 s | its own | a second ball drops at her feet. Kick and Stick send it first: 18 a head (Perfect 1.5×), +1 Heat a head, back with its own Perfect window. Her blasts near it heat it. R again sets it off wherever it is: (40 + 14 per Heat) x its Stick ramp, in 140 + 10 per Heat; it cashes in Penalty's prime too. Off by itself after 12 s | same |
| D | **Step-over** | 8 s, off GCD | | a quick dash; running over the ball takes it, ready for a Perfect Kick | same |
| F | **Mark Your Man** | 3 s, off GCD | | a bounty for 12 s, quick to move: the ball and Penalty go to the mark first. When it dies, allies within 600 get +1 Empowered and her ball gains +2 Heat | same |
| Shift+R | **In the Zone** | 60 s, off GCD | | 10 s: the ball flies 40% faster, every Kick gets +1 head, and the Perfect window is twice as wide | same |
| Shift+D | **Dive** | 25 s, off GCD | | she goes down: 1 s of no damage, and every enemy forgets her | same |

**Passive, Not the Goalie:** an explosion near her gives her +1 Fortified.
Her own blasts count.

## A fight with her

1. Kick into the pack, then Kick again as the ball lands (Perfect: energy
   back). Stick the elite; Call for It back through the pack.
2. Drop the Big One at her feet and Kick (or Stick) it into the pack. Set
   it off when hot, or once its ramp is up.
3. Cash in without spending, as often as they are ready:
   - Anything below 40% (the most health left first): move the mark onto
     it. Early in the window, while it would live through Penalty, get
     the ball hot (Call it home through the pack if it is away), Penalty
     it, then Detonate onto it: Penalty reads the Heat, Detonate spends
     it, so Penalty first, and the blast executes everyone it catches.
     Late in the window Penalty would just kill it: then it is only a
     finisher, and only if less than half of it is overkill.
   - Two or more in front of her: Scatter Shot.
   - One alone, or a big one: Penalty, then Detonate onto it (primed).
4. Spend: Detonate mid-bounce in a clump, on a ramped Stick, or on a
   primed target.
5. The pack comes for her: Bicycle Kick out, leaving the ball armed behind
   her, then Detonate it on them. Or Dive.
6. Call for It brings a ball back from far away, hitting everything on the
   way, ready for a Perfect Kick.

## The 2026-12-08 rework in the instance batch (8 seeds, crew brain)

Per run: Detonate 59 presses, 47% of her damage (was 61%); Penalty 38
(28 executes, 25 primes cashed by a Detonate); Scatter Shot 20 (12%);
Stick 38; Call for It 30 (+72 Heat); Kick 147 (was 337). DPS 262 ±32
(was 286 ±31).

## Tuning so far (ArenaSim, `--pack 6`, crew Volgore, Isaac, Mina, Zephyr)

| Build | Mean clear |
| --- | --- |
| Old four-button Mina (seed 7) | 16.9 s |
| 2026-12-04 draft (one bomb-ball, no design talk) | 11.8 s |
| This kit, seeds 3, 5, 7, 11, 13, 17, 23, 31 | about 17.8 s, 1 wipe in 48 pulls |

- **How the pilot plays it.** The pilot lands about 80% of its Kicks as
  Perfect and keeps the ball at or near 10 Heat. It spends the Heat about
  once every six seconds.
- **Where her damage comes from:** about 35% Kick heads, 20% mini balls,
  20% Detonate, 15% the Big One and 10% Penalty. The Big One goes off at
  about 8 Heat (kicked about 17 times a run, 7 of them Perfect).
- **The numbers are conservative.** The pilot still holds a full ball too
  long, and a person will not land 80% Perfect Kicks.
- **What to tune after a playtest:** Kick damage, Detonate scaling and the
  Perfect window.

### 2026-12-08: Detonate off the global cooldown (instance route, 8 seeds)

Detonate was on the GCD. A Kick starts the 600 ms GCD and the ball's trip
out and back takes about 580 ms, so after a Kick, Detonate was never ready
while the ball was in the pack: "Detonate mid-bounce" could not be done,
by a person or the bot. The bot looped Perfect Kicks at a full 10 Heat
(81% of her fight time was spent full) and spent once every 14 s.

| Seeds 1 to 8, crew Volgore, Isaac, Mina, Zephyr | Before | After |
| --- | --- | --- |
| Mina DPS | 152 ± 12 | 244 ± 34 |
| Volgore DPS | 187 ± 16 | 173 ± 16 |
| Ball spends per run | 28, at 9.7 Heat | 98, at 8.8 Heat |
| Hero deaths per run | 1.8 | 1.2 |
| Pulls 2 to 4 | 64, 85, 119 s | 48, 73, 89 s |

(± is a 95% interval.) **Open:** Detonate is now 65% of her damage, and
Penalty, Scatter Shot, Stick and Call for It are rarely pressed. Instance
trash comes in clumps, where Detonate is the right answer, so this may be
the content, not the kit; check against single elites and the boss before
retuning.

### 2026-12-08: Rotation audit (8 seeds)

- Kit: matches this sheet; no bugs found in the code.
- Pilot: catches about 91% of returns as Perfect Kicks (a person will
  catch fewer). It now Detonates only at 10 Heat, so every spend is a
  Golazo: 83 spends a run at 9.8 Heat on average. Mina 281 DPS, Volgore
  204, her amp to the crew 93 per second.
- Fixed: Mark Your Man on a target out of range, and presses into the
  action lock, used to freeze her rotation.
- Her ball is away or re-forming about 85% of her fight time (gone 38%,
  out 47%); while it is, her Kicks are mini balls.
- Still rarely pressed on trash: Penalty, Scatter Shot, Stick, Call for It.

## Clarity

- **Away from her**, the ball shows the blast Detonate would make there: an
  orange ring as wide as its Heat makes it, with Heat pips over the ball (two
  rows of five). Stuck on an enemy, it sits on its head.
- **Coming back**, a band on the ground shows the Perfect window to scale
  and a ring closes through it, always at the same speed. While the ring is in
  the band both are white and a Kick is Perfect; in the hole in the middle it
  is too late, and it goes grey. In the Zone doubles the band.
- **The balls are her models.** Her C4 ball (`art/models/MinaBomb.glb`)
  and the Big One (`MinaBigBomb.glb`) are drawn from the MinaBombs sheet
  (`tools/sprite_forge/actors/mina_bombs.py`), rolling while they fly. A
  mini ball is the same C4 ball, smaller, so it reads as "her ball, but
  less".
- **The Big One** is its own model, twice the ball's size, with its own
  blast ring and pips. At her feet it sits on the side away from her ball;
  its own gold zone and ring show when a Kick is Perfect off it.
- **Her blasts** fill exactly what they hit. Detonate is a round dome that
  throws out one fireball per Heat. The Big One goes dark for 450 ms, flashes
  white, and stands up a mushroom cloud; its damage lands with the flash.
  Set off from inside its blast, she backflips clear of it first.
- **Her mark** has a bounty reticle over it.
- **In the Zone** puts a gold ring at her feet.
- **Her HUD** shows a 10-pip Heat bar and where the ball is: "KICK NOW",
  "at your feet", "bouncing", "coming back", "stuck on", "planted" or
  "forming". It also shows the Big One's Heat while it is out, and
  "KICK NOW" for its Perfect window.

**Open Clarity questions for a playtest:**

- Do the with-ball and without-ball forms read apart? They share one
  animation by design, and only the result differs (a heavy hit and a Heat
  pip, or a small puff).
- The pips over the ball are small at game size. The HUD bar is the
  reliable read.

## Art

Her body is the existing model (`art/models/Mina.glb`, actor
`tools/sprite_forge/actors/mina.py`). Her moves are takes from Mixamo's
Soccer Game Pack, retargeted onto her (`tools/sprite_forge/mixamo.py`,
`art/models/mocap/Mina_*.json`), and picked in `src/ArenaView.cpp`
(`actionClip`):

| Clip | Take | Moves |
| --- | --- | --- |
| pass | Soccer Pass | Boot Shot, Mark Your Man |
| strike | Strike Forward Jog | Kick, Scatter Shot |
| chip | Chip | Stick |
| penalty | Soccer Penalty Kick | Penalty: the run-up fills its cast, her foot meets the ball as it ends |
| bicycle | Scissor Kick up to the kick, then a hand-keyed landing | Bicycle Kick |
| throw_in | Throw In | The Big One, dropped |
| backflip | hand-keyed | The Big One, set off from inside its blast |
| step_over | Soccer Spin | Step-over |
| zone | Kick Soccerball (juggle) | In the Zone |
| dive | Soccer Trip, Fallen Idle, Standing Up | Dive (12 frames at 12 fps: the 1 s she cannot be hurt) |
| call | Kick Up Soccerball | Call for It |
| run | Soccer Jog Forward (in place) | running |
| special | hand-keyed, fists up | Detonate; the Big One, set off from clear of it |

Her idle (hands on hips), hit and death stay hand-keyed: the idle is her
outline (silhouette.py). Each take is trimmed so contact lands early.

**Known gaps:**

- **Kick and Scatter Shot share a clip.** No take fits a fan of balls.
- **The Big One on her back hides the Throw In's arms** from behind, and
  it stays on her back through the throw.
- **In the Zone and Call for It are small motions** at game size. Their
  rings and the HUD carry the read.

**Icons:** the kit points at `assets/ui/abilities/mina_*.png`. The files
will come from the human's icon sheet; until then her buttons show text.
