# Design decision log

Every decision that changes how the game plays, looks or feels gets an entry
here: mechanics, tuning, UI, content, art direction. This is how humans who
did not see the work can review it. Pure engine or tooling changes do not
need an entry.

Newest first. Use this format:

```
## YYYY-MM-DD: <short title>
- **Decision:** what was decided (and the numbers, if any)
- **Pillars:** which pillars it serves, and any it trades against
- **Why:** the reasoning, including alternatives rejected
- **Status:** Proposed | Built, needs review | Accepted (by whom) | Reverted
- **Where:** files, PR
```

Leave the status at **Built, needs review** until a human accepts it. When a
decision goes against a pillar or a design doc, say so plainly in **Why**.

**This is a log, not law.** Only entries a human marked **Accepted** are
decisions; the rest record what an agent did and can be changed freely. An
offhand remark written up here is not a ruling, and anything the human says
now beats any entry. If an entry stands in the way of what the human is
asking for, say so and supersede it with a new entry. How the project's
rules are ranked: CLAUDE.md, "How this project remembers".

---

## 2027-01-01: Declutter ability sounds (tints on your casts only, a cap on cast sounds)
- **Decision:** Playtest complaint (Noah): "a clown car rolling down a
  staircase made of pianos". Measured on a real Instance 0 run (seed 1, 851 s,
  CPU crew Volgore/Isaac/Mina/Zephyr, listener Volgore): 15,849 sounds, 18.6
  a second, 33 in the busiest second, 145 in the busiest 5 s, up to 21 ringing
  at once. 41% are cast shape sounds, **27% are theme tints** (bell, glass,
  computer noise; 4,345 stacked under 6,500 casts), 27% hits, 3% crits, 2%
  your hurt grunt. 77% of cast sounds are teammates' (mostly basic attacks).
  The generic blip is not the problem: 3 in 14 minutes. New defaults: the
  tint plays only under **your own** casts (teammates' keep their shape sound);
  at most **4** cast sounds ring at once (350 ms each), over that a
  **teammate's** cast is dropped, yours never are; the blip stays on. Result:
  11,857 sounds (-25%), 13.9 a second, busiest 5 s 102 (-30%), peak 15. All three
  are switchable in Esc > Settings > Audio (Ability tints: Off / Your casts only
  / Everyone's; Blip for casts with no effect; Cast sounds at once 0-8) and
  in `settings.ini` (`sfx_tints`, `sfx_blip`, `sfx_cast_cap`). Hit, crit and
  hurt sounds and all clips are untouched. Noah's Wade and Mina sounds are untouched.
- **Pillars:** Serves Clarity: yours and the hits that matter (crit, hurt)
  now stand out from a crowd of small layers. Trades against Clarity's "read
  who did what" a little: a teammate's element is no longer heard under their
  cast, and a crowded moment may drop a teammate's cast sound (their hit
  sounds and all visuals remain). Danger: enemy telegraph sounds do not exist yet
  (SFX.md, Not done), so nothing in the cap can bury them; they must bypass the
  cap when added.
- **Why:** Audit first, so the default is what the numbers support: the tint layer
  is the largest single removable share; a cap trims the crowd without touching
  your own feedback. Rejected: removing tints for everyone by default (one
  sound per cast, cleanest, -32% sounds, but loses the theme colour on
  your own casts, which is the Clarity cue for "which ability was that"; it
  is one setting away, and `after_strict.wav` previews it with cap 3); thinning
  hits (27% of sounds, but "every hit has feedback" is the pillar, so left for
  a listen-and-decide). Caveat: the audit is one seed of a CPU crew that casts more
  steadily than people; nobody has listened to the result yet, and loudness
  (RMS) barely changes (0.133 to 0.131): fewer stacked small sounds, not a quieter fight.
  Samples are outside the repo (`gambit-sfx-samples/`).
- **Status:** Built, needs review (by ear)
- **Where:** `include/AbilitySounds.h` (Mix, CastLimiter), `src/AbilitySounds.cpp`,
  `src/SfxSystem.cpp`, `include/Settings.h`, `src/UISystem.cpp`, tests
  `tests/test_ability_sounds.cpp`, `tests/test_settings.cpp`; audit:
  `ArenaSim --sfx-log`, `tools/sfx/sfx_audit.cpp`, `tools/sfx/sfx_audit.py`

## 2026-12-31: Venoxarid Sapper in Instance 0 (reuse version, no detonation)
- **Decision:** The Sapper is now an Instance 0 mob (`InstanceMob::Sapper`,
  key `sapper`): the Grunt's rules (a melee rush, no special ability) on its
  own live body (`instanceMobActor` gives `VenoxaridSapper`). 1,400 health,
  12 damage per swing, forces 2 each. One optional pack, 1-16, three
  Sappers beside the west end of the yard (off the pull-2 route, `pull=None`),
  added to `tools/maps/instance0_layout.py` and `assets/maps/instance0.tmx`
  regenerated. **It does not explode.** The human picked the Sapper's role
  (suicide demolitionist) to go first; the cheap reuse route was asked for,
  so it ships as a fast-to-kill melee rusher. Picked the Grunt's rules as
  the simplest melee kind (Bleeder and Coil Spawn do the same with no
  kit). There are no text strings to add: mob names live in
  `InstanceMobDef`, and no other mob has an entry in `assets/text`.
- **Follow-up, not built:** a real detonation needs new behaviour: a fuse
  state in `EnemySystem`/`EnemyInstance` (run at the nearest hero, wind up
  with a telegraph cone or ring from `fxTelegraphCone`/`noteTelegraph`, then
  die and deal area damage like the Venomling's Venom Burst at
  `EnemySystem.cpp` near line 2328, with a kick or kill counter-play before
  the fuse ends), a hand-made attack clip (the current one is a
  placeholder), and a sim metric entry. Decide the answer first (kill it
  in the rush, or dodge the ring) then build.
- **Pillars:** Strategic Crunch decided the placement: the pack is optional
  and off-route, 6 forces for a detour, so with a short clock the crew can
  skip it (the ArenaSim crew brain did: its numbers are identical before and
  after). Clarity is where it costs: `silhouette.py --legacy` flags the
  Sapper as a look-alike of VenoxaridGrandma, MILES, Jeff, Kade, Eliana and
  the Juggernaut (shape alone; plum and lime canisters are its separator).
  Not fixed here; art is not touched. Without the detonation there is no
  threat to telegraph yet, so the canister vest reads as a promise the mob
  does not keep. Creative Builds and Comradery: neutral.
- **Why:** Numbers are not tuned (no difficulty pass asked). Health is
  below the Thug's 2,000 so it reads as fragile, its damage above it to
  suit a charger. Because the pack is skipped by the sim crew, the route
  numbers are unchanged; the pack itself has not been balanced against a
  crew that fights it.
- **Status:** Built, needs review
- **Where:** `include/ArenaData.h`, `src/ArenaData.cpp`, `src/EnemyInstance.cpp`, `tools/maps/instance0_layout.py`, `assets/maps/instance0.tmx` (regenerated: spawn ids renumbered and some prop variants reshuffled by the generator's random dressing)

## 2026-12-30: Gore tears them open
- **Decision:** Gore has its own move: he stabs two hooks in, folds over them,
  then flings both arms wide, and the wound splits from the middle to the edges
  of the cone. The hit and the bleed land at the tear, 0.21 s after the press,
  where they used to land on the press. Damage, reach and arc are unchanged.
- **Pillars:** Clarity: each of his chain moves now goes a different way. Blood
  Price comes down, Chain Sweep goes round, Chain Drag pulls in, Gore opens
  outward.
- **Why:** Asked for by a human. The timing is an agent's, taken from the clip.
  Over 20 instance runs before and after: won 19 both times, deaths per run
  0.50 to 0.30 (+/-0.43), Volgore's damage per second 110.1 to 112.0 (+/-6.2),
  all within noise.
- **Status:** Accepted (requested by a human); the look and timing need review
- **Where:** `include/config/VolgoreConfig.h`, `src/HeroFx.cpp`,
  `src/CharacterKits.cpp`, `tools/sprite_forge/actors/volgore.py`

## 2026-12-30: Volgore's big moves get their own look
- **Decision:** Blood Price is one steep downward rip instead of a second
  chain whirl; Chain Sweep keeps the whirl. Chain Drag throws five hooks,
  which bite at 0.17 s, and he hauls the pack in at 0.29 s (it used to pull on
  the press). Pressing Into the Red is a rear back and a slam with a blood
  burst. Being saved by it is longer and louder: the world goes dark, he
  buckles, then bursts back up at 0.62 s. Filling the red bar pays off in
  gold. His effects use a new dark blood colour, kept in the air: red on the
  floor still means an enemy attack, so his floor marks are stone and dust.
- **Pillars:** Clarity: each button can be told apart by its shape, and the
  death save cannot be missed. It trades a little Clarity for allies, whose
  screens darken slightly when he is saved (0.18, against 0.62 on his own).
- **Why:** Asked for by a human. The timings are an agent's, taken from the
  animation clips. The damage and range of every move are unchanged. No new
  sounds were made.
- **Status:** Accepted (requested by a human); the look and timings need review
- **Where:** `include/config/VolgoreConfig.h`, `src/HeroFx.cpp`,
  `src/ArenaView.cpp`, `src/CharacterKits.cpp`,
  `tools/sprite_forge/actors/volgore.py`

## 2026-12-30: Gore can be kept up, and shows its own icon
- **Decision:** Gore's bleed lasts 8 s and its cooldown is 6 s. Pressing it
  early refreshes the bleed and adds nothing. It is still a Wound to anything
  that reads bleeds, but players see Gore's icon and its time left. Into the
  Red shows its own icon and time left with his other effects and over his
  head, in place of the bar under his health bar. Computer-played Volgore
  reapplies Gore when it is about to run out.
- **Pillars:** Crunch: pressing it early wastes bleed time, pressing it late
  leaves a gap. Clarity: he can see when it runs out.
- **Why:** Asked for by a human: the bleed was shorter than the cooldown, so
  it could not be maintained. Open the Veins resets Gore's cooldown, which is
  worth less now that Gore is ready more often. Over 20
  instance runs before and after this and the Chain Drag delay together: won
  19 both times, deaths per run 0.65 to 0.50 (+/-0.44), Volgore's damage per
  second 112.7 to 110.1 (+/-3.8). None of those moved beyond noise. Wound and
  poison ticks from the chain wardens and the ringleader took more of the
  crew's health than before, which is worth a look in the balance pass.
- **Status:** Accepted (requested by a human); the exact 8 s and 6 s need review
- **Where:** `src/ArenaData.cpp`, `include/EffectInstance.h`,
  `src/EffectManager.cpp`, `src/EffectVisuals.cpp`, `src/ArenaHud.cpp`,
  `assets/ai/crew/Volgore.xml`

## 2026-12-30: Volgore's tutorial covers his spender and his death save
- **Decision:** Reaver's Cleave is now part of the base priority: lose health
  to hit harder and build Fury, then spend the Fury to heal. The Into the Red
  lesson has two scenes. In the first a blow that should kill him triggers the
  save, and the player fills the red bar to live. In the second they press it
  and give up the save. A card about something that just happened waits for it
  to play out before it stops the fight. In the first lesson, a Chain Drag
  click that just misses the pack is steered onto it.
- **Pillars:** Crunch: teaches the choice between the save and the burst.
- **Why:** Asked for by a human.
- **Status:** Accepted (requested by a human); the wording needs review
- **Where:** `src/HeroTutorialLessons.cpp`, `src/HeroTutorial.cpp`,
  `assets/text/en.txt`

## 2026-12-30: Chain Drag is aimed with a cone, then clicked, and reaches further
- **Decision:** Pressing Chain Drag (Shift+Q) shows the cone it covers, with a
  ring under every enemy it would pull. A left click casts it. Escape, a right
  click, another ability or Shift+Q again puts it away. On a controller,
  holding the buttons shows the cone and letting go casts. Its range at full
  health went from 250 to 500 (580 to 665 near death) and its cone from 80 to
  50 degrees wide.
- **Pillars:** Clarity: the cone drawn is the cone the server pulls with.
  Crunch: the narrower cone has to be lined up. It trades some speed, since
  the ability now takes two inputs.
- **Why:** Asked for by a human: the old range was "pathetically short", and
  the press should show the area. The 50 degree cone is an agent's choice, so
  the extra length does not also become extra width. The computer-played heroes
  cast it as before, so sims cover the range and not the aiming. Over 20
  instance runs before and after the range change: won 20 then 19 (one wipe,
  within noise), deaths per run 0.25 to 0.65 (+/-0.53), Volgore's damage per
  second 107.5 to 112.7 (+/-5.8). Balance is still to be checked before merge.
- **Status:** Accepted (requested by a human); the numbers and the controller
  behaviour need review
- **Where:** `include/AimedCast.h`, `src/InputSystem.cpp`, `src/ArenaView.cpp`,
  `src/ArenaData.cpp`, `src/CharacterKits.cpp`, `src/HeroTutorial.cpp`

## 2026-12-30: Volgore pulls packs with Chain Drag and saves Chain Hook
- **Decision:** Volgore opens a pack with Chain Drag, once two or more
  enemies are in its cone. Chain Hook, his taunt, is kept for an enemy that is
  on an ally, or a caster hanging back while Chain Drag is on cooldown. His
  rule tree and his tutorial both changed: the first lesson drags the pack in,
  and "Protecting Your Crew" teaches both uses of the hook.
- **Pillars:** Clarity: each button has one job. Crunch: the taunt is worth
  holding.
- **Why:** Asked for by a human: a single-target pull that is also his taunt
  makes no sense as an opener. Over 20 instance runs before and after (seeds 1
  to 20), every run was won both times and his damage per second did not
  measurably change (107.2 to 107.5, +/-3). The crew lost about 3% more health
  per run (34,058 to 34,936, +/-550), just outside the noise. Deaths per run
  went from 0.20 to 0.25 (+/-0.2, within noise).
- **Status:** Accepted (requested by a human); the caster rule is an agent's
  reading of "problem enemy" and needs review
- **Where:** `assets/ai/crew/Volgore.xml`, `src/CrewBrain.cpp`,
  `src/HeroTutorialLessons.cpp`, `assets/text/en.txt`

## 2026-12-30: The tutorial guide is quiet, after Cowboy Bebop
- **Decision:** The guide's frame is worn black with a hairline edge and faint
  film grain. The key is in one faded colour per hero, the move beside it in
  small serif type (Liberation Serif), the words under it in grey. It fades up; nothing
  slides, blinks or bounces. A hairline marks the target and the button, and
  the dimmed screen does the rest. The screens outside a run keep their sleek
  modern look.
- **Pillars:** Clarity: the lit target and button carry it. It trades some
  away, since the key to press is no longer the loudest thing on screen.
- **Why:** Asked for by a human: moody and subtle, like Cowboy Bebop. A first
  version in big poster capitals on flat colour was rejected as modern shonen.
  They also dislike most of the in-run HUD; it is unchanged here.
- **Status:** Built, needs review
- **Where:** `src/HeroTutorialClient.cpp`

## 2026-12-30: Volgore puts Gore on first and keeps it on
- **Decision:** In Volgore's rule tree, Gore now comes before Chain Sweep
  whenever an enemy within his Reach is not bleeding (new sensor `unbled`).
  It used to come after Chain Sweep and Reaver's Cleave, whenever it was
  ready. His tutorial teaches the same order.
- **Pillars:** Clarity: "something is not bleeding" is a cue the player can
  see. Neutral on the others.
- **Why:** Asked for by a human: apply Gore first, then maintain it. Over 20
  instance runs before and after (seeds 1 to 20), every run was won both
  times, and his damage per second went from 105.9 to 107.2 (±2, so no
  measurable change). Deaths per run went from 0.10 to 0.20 (±0.19, also
  within noise).
- **Status:** Accepted (requested by a human)
- **Where:** `assets/ai/crew/Volgore.xml`, `src/CrewBrain.cpp`,
  `src/HeroTutorialLessons.cpp`

## 2026-12-30: Volgore's tutorial tells a story, and the player drives
- **Decision:** His first lesson introduces him, his job as the Defender and
  how health and Fury run his kit. Then the player walks up to a pack, pulls
  it, and learns the priority one press at a time, with the reason for each.
  In his lessons the player walks and auto-attacks freely while the fight
  runs. For every hero, the window is only the button, a line or two and an
  X: no title, step count or Back, Skip and Leave. Pressing the button closes
  it, and it comes back at the next moment.
- **Pillars:** Clarity: the player learns the why before the button.
- **Why:** Human feedback on the first version: too much business, no
  context, and then far too much text on the screen. The cost: a lesson can no
  longer be skipped. The other six heroes still have the first version's
  words, until the human has played this one.
- **Status:** Built, needs review
- **Where:** `src/HeroTutorial.cpp`, `src/HeroTutorialLessons.cpp`,
  `assets/text/en.txt`

## 2026-12-30: Every playable hero has a tutorial, taught by decisions
- **Decision (asked for by a human):** the Tutorial button on the Heroes page
  works for Volgore, Zephyr, Isaac, Mina, MILES, Wade and Judas. A lesson is a
  decision the hero keeps making (the rotation, when to spend, the execute
  window, which save), shown in each situation that changes the answer. The
  fight freezes, the words say what to press and why, and the button, the
  target and the hero's own bars stay lit. Then the situations come back in
  another order with no pause and no button named, only the lesson's rule.
- **First version, rejected by the human:** one lesson per ability with its
  description and a single still enemy. No lesson teaches the basic attack.
- **Pillars:** Clarity (the player sees what the choice is made on: health,
  poise, resource); Strategic Crunch (most lessons put the same spender in two
  situations, one where it is wrong); Creative Builds (**traded against**: it
  teaches one good way to play each kit, not the only one).
- **Calls made here:** enemy health and poise bars always show in a tutorial.
  In practice, spending what the lesson says to hold ends the try and shows
  the words again. Zone banners are hidden. Enemies follow a script and have
  far more health than in a run, so a scene is about the play.
- **Doubles as a sim check:** every rule in the heroes' behaviour trees and
  pilots belongs to a situation, and a test fails if one is missing.
  `HERO_TUTORIALS.md` lists them, with whether the sim's own pilot makes that
  play there.
- **Left out:** Nolan (being redesigned), Valthor (not playable), and how a
  crew works together (`assets/ai/crew/crew.xml`).
- **Status:** Built, needs review
- **Where:** `src/HeroTutorialLessons.cpp`, `src/HeroTutorial.cpp`,
  `src/HeroTutorialClient.cpp`, `assets/text/en.txt` (`tut.*`),
  `tests/test_hero_tutorial.cpp`

## 2026-12-30: Penalty is a cast she runs up through, and its window shows
- **Decision (both asked for by a human):**
  - **A cast with a real run-up:** 1 s, was 0.6 s on the spot. She knocks the
    ball ahead, runs up to 100 px to it, and her foot meets it as the cast
    ends. A cast bar fills over her. A new move order stops it: she keeps the
    ground she ran, and the ball.
  - **Penalty's 4 s window is visible:** the enemy it hit wears a red ring that
    drains, and each of her bombs that would catch that enemy shows a flashing
    red countdown.
  - **A blast that cashes it in burns red**, Detonate and the Big One alike.
- **Pillars:** Clarity (the cast, the window and the payoff can all be seen);
  Strategic Crunch (a longer commitment, walking her toward the enemy).
- **Flagged:** red is otherwise only for enemy attacks. Asked for here, so it
  stays off the floor: her ground rings and cracks remain amber and gold.
- **Calls made here:** the run stops 34 px short of the target and at walls,
  and rooted she kicks from where she stands. A bomb that would not catch the
  enemy shows no number, and its blast is not red, because it gets no bonus.
  Set off inside the window, the Big One keeps the bonus through its fuse.
- **Sim (instance route, seeds 1-12 and 101-124):** crews won 36 of 36, 35 of
  36 before. No clear effect.
- **Status:** Accepted (requested by a human, "happy with everything")
- **Where:** `include/config/MinaConfig.h`, `src/CharacterKits.cpp`,
  `src/ArenaCrewHud.cpp`, `src/HeroFx.cpp`

## 2026-12-30: Mina's Penalty run-up and Bicycle Kick landing
- **Decision (both fixes asked for by a human):**
  - **Penalty:** her run-up plays through the 0.6 s cast and her foot meets
    the ball as it ends. She stood still, then ran up after the shot landed.
  - **Bicycle Kick:** Mixamo's jump and overhead kick, then she goes on round
    and lands on her feet. The take fell flat on its back and got up.
  - Walking cuts the end of both, once the kick or the landing is done.
- **Pillars:** Clarity (the cast shows itself; the shot leaves her foot).
- **Calls made here, for review:** Bicycle Kick's flip takes 450 ms, was 260:
  the same 160 px, but she can act 190 ms later. 260 is too short for a
  take-off, a kick and a landing. She passes through enemies but can be hit,
  as before, so it is a slightly weaker escape. Penalty's run-up was on
  the spot; she really runs now (entry above).
- **Sim (instance route, seeds 1-12 and 101-124):** crews won 35 of 36, 34 of
  36 before; Mina's damage about the same (199 to 211 a second). No clear
  effect.
- **Status:** The requests: Accepted (requested by a human). The
  rest: Accepted (a human, "happy with everything")
- **Where:** `include/config/MinaConfig.h`, `src/ArenaView.cpp`,
  `tools/sprite_forge/actors/mina.py`

## 2026-12-30: Mina's blasts are her big moments, the Big One the biggest
- **Decision (requested by a human):**
  - **Detonate** is instant: a flash, a round dome of fire out to exactly what
    it hits, and one fireball thrown out for every Heat it spent.
  - **The Big One** goes dark, then flashes (asked for: "like when a nuclear
    bomb goes off"). R starts a 450 ms fuse: the world blacks out and light is
    pulled into the bomb. Then the floor burns white with every body in black
    outline, and a mushroom cloud stands up. **Its damage waits for the
    flash.**
  - **She backflips out of her own Big One** (asked for): pressing R from
    inside its blast flips her straight away from it, to 30 px past the edge,
    landing before the flash. She stays lit in the dark. From outside, or
    when it goes off by itself, she does not move.
  - The rest of her kit has its own effects, kept quieter. Quiet to loud: a
    head, a Perfect, a mini ball, Penalty, Detonate, the Big One.
- **Pillars:** Clarity (every enemy caught shows its own hit; the shape is the
  area that hits). Trades against Clarity too: the dark hides enemy warnings
  for up to 450 ms (80% black for her player, 35% for the crew), and each
  blast hides the bodies in it for a moment.
- **Why:** both blasts drew the same stock fire circle, one a bit larger.
- **Calls made here, for review:** the fuse length; the Big One goes off where
  it was when R was pressed, even off a moving enemy; everyone caught stops
  (90 ms Detonate, 180 ms the Big One), which is more crowd control on a
  Striker; "Reduce flashes and shake" removes the white flash, not the dark.
  The flip is a free escape of up to 270 px on top of the blast; it goes
  round walls where it can. The flip is hand-keyed, not a Mixamo take.
  The sounds are placeholders.
- **Sim (instance route, seeds 1-12 and 101-124):** crews won 36 of 36
  without the fuse and the blast freezes, 32 of 36 with them, 34 of 36 with
  the backflip too. How often the CPU flips was not counted. Could be luck
  (p about 0.1 for the 32); the cause is not known. Balance not touched.
- **Status:** The requests: Accepted (requested by a human). The
  rest: Accepted (a human, "happy with everything")
- **Where:** `src/HeroFx.cpp` (`minaFloor`, `minaAir`), `src/ArenaView.cpp`
  (`drawMinaDark`), `include/config/MinaConfig.h`, `src/CharacterKits.cpp`

## 2026-12-30: Mina's ball stops on heads and lobs back to her
- **Decision (requested by a human):**
  - **Kick bounces in beats.** The ball flies fast (1400), stops 120 ms on
    each head, then goes on. After the last head it lobs back through the air
    in 900 ms from any distance, 150 px high, its shadow on the ground.
  - **Call for It lobs too,** in 1100 ms. The Big One moves the same way.
  - **The press answers.** The ball leaves on the frame her foot meets it
    (100 ms), with its own kick sound and a small camera kick; a Perfect is
    louder with a white ring. Head hits rise in pitch. A press up to 200 ms
    early is kept.
  - **A zone on the ground times the Perfect Kick** (asked for after the
    first play). It is the Perfect window drawn to scale: a band around her
    with an open middle. A ring closes at a constant speed, and while it is
    passing through the band both turn white and a Kick is Perfect. Once it
    is in the hole it is too late, and it all goes grey. (It was a filled
    circle first; a human could not tell when it was too late.) The Big One's
    is gold. Perfect is 150 ms before landing to 200 after.
- **Pillars:** Clarity (the ball can be followed and its landing read).
  Creative Builds (timing two balls is the skill). Trades against: Archetypes
  says a Striker has no crowd control, and each head stop holds that enemy
  for 120 ms.
- **Why:** the whole trip took about 580 ms, inside one 600 ms GCD, so
  mashing Q worked as well as watching the ball.
- **Calls made here, for review:** every number above; an early Q still
  throws a mini ball for 25 energy; Call for It still hits enemies along the
  ground under the ball. Balance is not tuned and no before/after was run.
  The sounds are placeholders.
- **Status:** The requests: Accepted (requested by a human). The
  rest: Accepted (a human, "happy with everything")
- **Where:** `include/config/MinaConfig.h`, `src/CharacterKits.cpp`,
  `src/ArenaCrewHud.cpp`, `src/SfxSystem.cpp`, `tools/sfx/make_mina_ball.sh`

## 2026-12-29: A slipped blow stops the moment; the Liver Shot hits behind its target
- **Decision (requested by a human, from the second move review):**
  - **Slip has a clear pause and effect.** When a blow misses, Wade and
    whoever threw it freeze for 300 ms: the swing cuts over his head, the
    opening glints, then a gold ring lets go. Nothing can hit him during the
    stop, and the counter's 1.5 s starts after it. The attacker does not
    flash or shake, because it was not hurt.
  - **The Liver Shot's blast is real.** Up to 5 enemies in a 60 degree cone
    behind the target take half the marks' damage. The cone is 95 long plus
    18 a mark, and the drawn blast is as long as the cone.
- **Pillars:** Clarity (you know you slipped it; what you see is what hits).
  Creative Builds (stacking Worn Down now pays off against a pack, and where
  you stand matters).
- **Measured:** 36 instance runs each on the same fresh seeds, with Volgore,
  Isaac and Zephyr. Runs won: 34 before, 32 with Slip alone, 33 with both, all
  within noise. Wade's DPS 275 ±6 before, 285 ±7 with both.
- **Calls made here, for review:** 300 ms; the half share, the angle, the
  reach and the cap of 5; the blast still comes if a crewmate kills the target
  during the load; it never wakes a pack nobody has pulled.
- **Status:** The requests: Accepted (requested by a human). The numbers:
  Built, needs review
- **Where:** `src/WadeKit.cpp`, `src/HeroFx.cpp`, `src/AbilitySystem.cpp`,
  `src/ArenaClient.cpp`, `include/config/WadeConfig.h`

## 2026-12-29: Wade's cash-ins match the mock-up; the hook hits the whole pack
- **Decision (requested by a human, from the move review):**
  - **Liver Shot lands in two beats.** The fist (125), then both stop while
    the Worn Down marks fly into his fist one by one (140 ms plus 70 ms a
    mark, 300 ms more in The Final Round), then he drives them in (75 each).
    Same total damage, later.
  - **Power Shot is the approved mock-up again**, at its size and in its
    orange: burst and stop, then the rising scoop and the broken floor. It is
    80 ms longer (0.64 s) and he stays on the contact pose longer. His
    animation is unchanged. The Final Round stop is 500 ms, was 450.
  - **The hook also hits everyone within 90 of its target**, not only the arc
    in front. Still 5 in all, 10 on the 1-2-3.
  - **The stool is calm** (one slow breath of light). **The bell is clean
    sound rings**, no fire.
- **Pillars:** Clarity (you see the marks being spent; sound looks like sound;
  the quiet move is quiet). Creative Builds (the hook is a dependable answer
  to a pack). Watch for Clarity: a hook on five enemies is a bright flash.
- **Tried and dropped:** Power Shot really knocking its target up. Crews won
  27 of 36 instance runs with it, 33 of 36 without. The target now pops up on
  screen only, and not if it is a boss or showing an attack.
- **Measured:** Volgore, Isaac, Wade, Zephyr: Wade's DPS 272 ±10 before, 278 ±5
  after, within noise.
- **Calls made here, for review:** the load time per mark, the hook's 90
  radius, no second beat if the fist kills or he goes down mid-load.
- **Status:** The requests: Accepted (requested by a human). The numbers:
  Built, needs review
- **Where:** `src/WadeKit.cpp`, `src/HeroFx.cpp`, `src/ArenaView.cpp`,
  `src/ArenaClient.cpp`, `include/PunchFx.h`, `include/config/WadeConfig.h`

## 2026-12-29: The rest of Wade's kit gets the new effects; The Final Round really doubles him
- **Decision (requested by a human):** in The Final Round his moves run at
  twice the speed, except the two cash-ins, which move fast and then stop dead
  on contact, a little slower than normal overall. And the rest of his kit
  moves to the shader effects.
  - **The Final Round.** The freeze on each hit used to stay full length, so
    the round was nowhere near double. It now halves too. Liver Shot stops for
    550 ms and Power Shot for 450 ms: 0.83 s against 0.78 normally, and 0.88
    against 0.83. A key pressed during the stop is kept.
  - **Body Cross lands with his right hand.** It played the Body Jab's clip,
    so it hit with the left. New mirrored clip `body_cross`.
  - **Colours mean something.** Amber: lead hand. White: rear hand. Magenta:
    the body and Worn Down. Gold: a payoff (counter, called combo, cash-in,
    The Final Round).
  - **Red is for enemies.** The Power Shot's red floor cone is gone; its
    wind-up is strokes rushing into his low fist instead.
  - Step and Slip leave ink copies of him; Guard, the stool, the bell, knocked
    down and getting up have their own looks.
- **Pillars:** Clarity (what a colour means, no friendly red, the cash-ins
  read as the big moment); Creative Builds (the round changes the rhythm of the
  rotation, not only its speed).
- **Measured:** 8 instance runs with Volgore, Isaac and Zephyr, before and
  after: Wade 272 ±12 to 275 ±18 DPS, within noise.
- **Calls made here, for review:** the two hold lengths; Slip is not shortened
  in The Final Round (its length is its protection); his auto keeps its pace.
- **Status:** The rule: Accepted (requested by a human). The look and the hold
  numbers: Built, needs review
- **Where:** `src/HeroFx.cpp`, `src/ArenaView.cpp`, `src/WadeKit.cpp`,
  `include/PunchFx.h`, `include/config/WadeConfig.h`,
  `tools/sprite_forge/actors/_wade_mesh.py`

## 2026-12-29: The motion decides how long a punch lasts, and the bar shows it
- **Decision (requested by a human):** the animation and feel of a move set
  its length and when control comes back, and the GCD on the bar shows exactly
  when the next key goes.
  - Wade's punches replace the flat 0.6 s GCD with their own: Jab 0.35 s,
    Cross 0.4, Hook 0.5, Body Jab and Body Cross 0.4, Liver Shot 0.5, Power
    Shot 0.56; half of that in The Final Round. One table (`wadePunchMs`)
    drives both the GCD and the pace of the clip. Hitstop holds both.
  - His auto (Pawing Jab) waits for a pressed punch to finish. It used to swing
    under the GCD and cut the follow-through off.
  - For every hero, the sweep on the bar now covers the length of the GCD they
    are in. Judas's is 0.8 s, but the bar could only show 0.6.
- **Pillars:** Clarity (what you see, what you can press and the bar agree);
  Creative Builds (light and heavy punches now differ in tempo). Crunch is
  unchanged: gas still paces him.
- **Measured:** 8 instance runs with Volgore, Isaac and Zephyr, before and
  after: Wade 267 ±14 to 272 ±12 DPS, within noise. He finishes slightly
  more of the corner's combos (137 to 153 a run).
- **Calls made here, for review:** the seven numbers, and the auto waiting
  (it changes the Dec 22 note that the auto swings under the GCD). His other
  abilities (Footwork, Slip, Guard, the corner) keep 0.6 s.
- **Status:** The rule: Accepted (requested by a human). The numbers: Built,
  needs review
- **Where:** `include/config/WadeConfig.h`, `src/ArenaData.cpp`,
  `src/WadeKit.cpp`, `src/ArenaView.cpp`, `src/ArenaHud.cpp`,
  `src/ServerGameState.cpp`, `docs/design/wade-kit.md`

## 2026-12-29: Wade's 1-2-3 and The Hand Below are the first shader effects
- **Decision (requested by a human after a browser prototype):** a new effect
  renderer (`SPELL_FX.md`) with two first users.
  - **Wade.** The effect belongs to the hit, not to him: air, sweat and ink.
    His lead (left) hand cuts amber tiger stripes through the air, his rear
    hand trails its white wraps. The jab is a small tick, the cross a gold
    burst with ink leaving the far side of the head, the hook a wide sweep
    over the arc it hits.
  - **Trails follow his real fist** (the request: "make sure the hook direction
    matches the direction he is punching in"). His fists are measured in every
    baked cell; a lead hook sweeps from his left to his right, a rear hook the
    other way, in all eight facings. A test holds the two together. The sweep
    is drawn over the pack, so its direction is never hidden, and only his
    target gets a full-size burst; the rest get half.
  - **His punch clips now start where the fist lands.** The server lands a
    punch the moment it is pressed, but the clips held the fist back for up to
    a quarter of a second, so number, hitstop and fist disagreed. The freeze
    now holds the moment of impact; the wind-up is no longer seen and the
    trail stands in for it.
  - **The Hand Below** is a hole in the world shaped like a hand: stars that
    stay still while it moves, hard pale rim. It grows with the ritual, sinks
    through its own rift to strike, and comes up as a fist under whoever it
    hits. The prototype slammed down beside him, but in the game it reaches
    600 away, so it goes under the floor instead.
- **Pillars:** Clarity (you can tell each punch and each hand apart, and who
  the Hand struck). It trades a little Clarity for size: a full Hand is about
  three heroes tall for up to 12 s. The struck enemy is drawn in front of it.
- **Why:** ImGui circles and lines could not carry the anime look. Not in the
  game: the prototype's darkened impact frame, which would hit all four
  players' screens for one player's punch.
- **Status:** Built, needs review
- **Where:** `src/SpellFx.cpp`, `src/HeroFx.cpp`, `include/PunchFx.h`,
  `src/ArenaView.cpp`, `tools/sprite_forge/fists.py`,
  `assets/sprites/actors/fists.txt`, `tests/test_punch_fx.cpp`

## 2026-12-29: The heroes' rig is Mixamo's skeleton, bone for bone
- **Decision:** Every hero's body is rigged on Mixamo's own skeleton:
  - two spine bones;
  - collarbones;
  - fifteen finger joints a hand, all five fingers;
  - a toe bone at the ball of each foot.

  Every bone of a Mixamo take now drives its own joint: fingers curl,
  shoulders shrug and feet roll off the toes in a run. A human places the
  bones once per hero on the rig bench, which now has orbiting 3D views
  and a view for each hand. Hands are placed per side and never mirrored.
  Older hand keys (a fist, a typing hand) still work: they are translated
  onto the five fingers.
- **Pillars:** Clarity: a character reads by its silhouette and motion,
  and stiff paddle hands and flat feet read as wrong. It costs a one-off
  rigging pass per hero.
- **Why:** The human asked for it: "make our rig match whatever Mixamo is
  expecting ... I'll lay the bones out properly". The three-joint hand
  could not follow the takes.
- **Status:** Built, needs review (the bones need the human's placement)
- **Where:** `tools/sprite_forge/skin.py` (MIXAMO_SKELETON),
  `tools/sprite_forge/mixamo.py`, `tools/sprite_forge/rig_editor.html`

## 2026-12-29: Every hero gets articulated hands; hand-keyed clips replaced by Mixamo
- **Decision:** Every hero body has finger joints (knuckles, finger ends)
  and a thumb, driven by Mixamo's own finger bones, so fists close in
  punches and hands open in casts. A clip that never sets the hands gets a
  relaxed curl, never a flat paddle. Wade's fists are always closed. The
  hand-keyed clips the human rejected are gone: Valthor and Nolan have full
  Mixamo kits (Nolan's run is the Ninja Run), MILES runs and idles like
  anyone else with the keyboard out only while typing, Volgore runs the
  Mutant Run, Zephyr floats and glides (head first, legs trailing). In every
  hero's rest pose the toes point where the body faces.
- **Pillars:** Clarity: hands are what read an attack at sprite size (a
  fist means a punch, an open hand means a cast), and a normal run makes
  MILES's typing pose stand out as the moment he hacks. Creative Builds is
  not touched.
- **Status:** Built, needs review (the jab, Valthor's casts and the thumb
  positions still need checking by eye on the rig bench)
- **Where:** `tools/sprite_forge/skin.py`, `mixamo.py`,
  `actors/_mixamo_kit.py`, `actors/{valthor,nolan,miles,zephyr,volgore,_wade_mesh}.py`,
  `art/models/mocap/`

## 2026-12-28: Zephyr's new design; Isaac's body regenerated; Mina's turnaround redone
- **Decision:** Zephyr takes his new base splash: an 8'6" lanky figure in a
  helmet, breathing mask and hose, grey jumpsuit and a long blue scarf. The
  speaker pack and the violet robe are gone (the pack prop is removed from
  his actor, and the robe's FLOORS weighting with it); his scarf hangs down
  his back in the model rather than streaming as in the splash, so it can be
  skinned. His sprite cell grows to (224, 216, 176) for his height. Isaac's
  first new model came out with his shoulders twisted (one arm forward, one
  back), so it was regenerated from the front and back views only. Mina's
  turnaround was redone with Noah's correction (the jacket knotted in front
  only, its flat navy-and-white bottom showing at the back); her model waits
  for Noah's approval. The rig bench gains a mirror switch, for bodies that
  are not symmetrical (Judas's cloak and stance).
- **Pillars:** Clarity: Zephyr's scarf is a single bright stripe of colour on
  an otherwise grey figure, readable at sprite size; his height makes him
  the easiest hero to pick out. Creative Builds untouched: his kit is
  unchanged.
- **Why:** the splash is the canon; the speaker pack belonged to an older
  design. A streaming scarf would need its own animated piece; it can be
  added later as a separate part on springs if the still scarf reads flat.
- **Status:** Built, needs review
- **Where:** `art/models/Zephyr.glb`, `art/models/Isaac.glb`,
  `art/models/refs/Mina_turnaround.png`, `tools/sprite_forge/actors/zephyr.py`,
  `docs/design/ART_DIRECTION.md`

## 2026-12-28: Heroes are sized to the canonical height chart
- **Decision:** Each hero's forge height follows Noah's height chart, with
  Wade's 6'1" = 1.95 units (0.0267 per inch). The forge measures to the top
  of the mesh, so hair, hats and hoods that rise above the skull are added
  on, measured from each turnaround: MILES 4'8" + hood = 1.59; Nolan 5'7",
  hair to almost 6' = 1.91; Mina 5'8" + bun = 1.97; Wade 1.95; Judas 6'2" +
  hat crown = 2.07; Valthor 6'4" = 2.05; Isaac 6'8" = 2.14; Volgore 7'0" +
  topknot = 2.36; Zephyr 8'6" = 2.72. Fits scale with height (Mina's kept
  fit and any rig saved on the bench before the change are rescaled).
- **Pillars:** Clarity: each hero's size reads at a glance and matches the
  canon. Zephyr at 2.72 trades against it a little: his sprite needs a
  taller cell, and he covers more of the floor behind him.
- **Why:** the old heights were set one by one by eye (MILES was 1.85, a
  head taller than his canon; Zephyr 1.95 for an 8'6" design). The
  above-the-skull amounts are estimates from the side views and can be
  nudged per hero.
- **Status:** Built, needs review
- **Where:** `HEIGHT` in `tools/sprite_forge/actors/{miles,nolan,mina,judas,valthor,isaac,volgore,zephyr}.py`,
  `art/models/Mina.fit.json`

## 2026-12-28: Seven heroes get new bodies from A-pose turnarounds
- **Decision:** Wade, Volgore, MILES, Valthor, Isaac, Judas and Nolan get new
  Meshy models made from a three-view A-pose turnaround (front, side, back,
  neutral face, empty hands), one turnaround per hero drawn from the splash
  art. Noah approved each turnaround on a review page; Mina's was rejected
  (her jacket was tied at the back as well as the front) and keeps her old
  body for now. The hook, lantern, keyboard, swords and relic stay separate
  props on their own joints. The old fits are deleted; Noah places the new
  joints on the rig bench (`tools/sprite_forge/rig_editor.py`), which plays
  idle, run and three attacks on the body while the joints are dragged.
  Volgore loses his jaw joint (the new model's mouth is closed); Isaac's
  centre-line offset is 0 (the new model is symmetric).
- **Pillars:** Clarity: one model per hero, drawn from the concept art, so
  the sprite reads as the splash. Comradery and Creative Builds untouched.
- **Why:** the earlier models came from splashes in action poses, which
  baked props and stances into the bodies and made arms hard to weight.
  Noah approved Nolan's turnaround although it puts his tiger-striped shin
  on his right leg from the front and his left from the back, leaves both
  pant legs down, and shows a swoosh on the sneakers; the model carries
  those differences from the splash. Sprites are not rebaked until Noah has
  saved the rigs; clips that depend on reach (IK poses) are re-measured
  after that.
- **Status:** Built, needs review
- **Where:** `art/models/{Wade,Volgore,MILES,Valthor,Isaac,Judas,Nolan}.glb`,
  `art/models/refs/*_turnaround.png`, `tools/sprite_forge/split_turnaround.py`,
  `tools/sprite_forge/rig_editor.{py,html}`, `actors/volgore.py`, `actors/isaac.py`

## 2026-12-28: The camp is lit by the game: moon, fire, real shadows, film finish
- **Decision:** The home screen's painted camp is replaced by the scene Noah
  approved in the browser mock-up, ported to the engine:
  - Unlit drawings with normal maps, one moon and one flickering fire. Each
    hero, prop, stone, the post and its wire cast a shadow from both lights,
    starting where they touch the ground. A new RV, two crash-site props, and
    mountains in layers that fade into haze.
  - One film finish over the picture (soft line, colour bleed, glow, tinted
    blacks, grain). It covers the scene, never the menu text.
  - Heroes are data: two files and an entry in `assets/home/heroes.txt` each.
  - Claude's calls, not in the mock-up: the shade behind the menu text is
    lighter than before so the moon still shines; a little shade under the
    crew's names; the sky and mountains follow the mouse by up to 8 and 3
    pixels; an empty seat is a crate **as a stand-in**, because no empty
    seats were drawn in the new style.
- **Pillars:** Clarity: the crew is the brightest thing in the picture and
  everyone sits on the ground they are drawn on. It decided the lighter shade
  and the shade under the names. No effect on the other three.
- **Why:** Light painted into each picture could not agree between heroes, or
  with a fire that moves. This differs from `ART_DIRECTION.md` ("heavy black
  shadow shapes"): the newer art guide asks for tinted darks and a softer
  finish, and Noah approved this look. That document still needs his update.
  The mock-up draws every shadow again each frame; here they are drawn once
  for each crew, so the fire's shadows breathe in length but no longer shift
  sideways by a pixel or two.
- **Status:** Built, needs review
- **Where:** `src/CampScene.cpp`, `src/CampLayout.cpp`, `src/CampMenu.cpp`,
  `assets/home/`, `tools/home/camp/README.md`

## 2026-12-28: Nolan's splash: jacket fixed
- **Decision:** Noah redrew part of Nolan's splash on the Heroes page: the
  raised sleeve now has the same stripe as the other one, and the tiger sits
  inside the back of the jacket instead of running past its edge.
- **Pillars:** Clarity: the outline of the jacket reads cleanly.
- **Why:** Noah spotted the jacket problems and supplied the new picture.
- **Status:** Accepted (Noah)
- **Where:** `assets/home/splash/Nolan.jpg`

## 2026-12-28: Nolan is in the menus, with a placeholder kit
- **Decision:** Nolan is the second Playmaker: at the camp, on the pick
  screen, on the Heroes page and wherever faces show. **His kit is a
  placeholder.** Picking him plays the four-move prototype exactly as it was,
  and his in-match look does not match his new art yet. Noah will change both.
  - The Heroes page, pick screen and hero select say "Kit in the works"
    instead of listing the old moves. Practice works with them.
  - Seats, role locks, the CPU crew that joins and the role shown on screen
    follow a new `Arena::crewRole` (Playmaker). What he does in a fight still
    follows his kit (Striker): suit nodes, par score, armour rules. So he does
    not set up plays as a Playmaker should, and a crew with him has none.
  - Nolan and a Striker can now be in one crew; Nolan and Zephyr cannot.
  - CPU crews never pick him, and the balance sim's crew is unchanged.
  - His story is a draft, marked NEEDS REVIEW.
- **Pillars:** Clarity: the menus do not present old moves as his. It trades
  against Clarity in a match, where he is labelled Playmaker and plays as a
  Striker, and against Creative Builds until he has a kit of his own.
- **Why:** Asked for by Noah, who will design the kit later.
- **Status:** Built, needs review
- **Where:** `src/ArenaData.cpp` (`crewRole`, `kitInTheWorks`),
  `src/MatchDirector.cpp`, `src/HeroesPage.cpp`, `src/CampPick.cpp`,
  `assets/home/heroes.txt`

## 2026-12-28: Heroes page: a splash, and one hero at a time
- **Decision:** The Heroes page follows the layout Noah approved: the splash
  fills the left half; on the right are four role buttons, that role's icons,
  name and title, a Lore / Abilities switch, and Tutorial and Practice.
  - Abilities are read from the real kits: passive and auto, then each button
    over the same one with Shift. Pointing at one describes it.
  - It opens on your hero. Practice starts Training as the one on show, who
    also becomes your hero at the camp. Tutorial is greyed out ("Coming later"): the game has none.
  - Valthor can be read about but not practised, since his kit is not approved
    and he is off the roster. He has no ability icons yet, so his tiles show
    letters.
  - Hero titles are the game's, not the mock-up's.
  - The stories are drafts, marked NEEDS REVIEW in the story file.
  - Gone from the page: health and speed, and the empty suit tree place.
- **Pillars:** Clarity: one hero and one ability at a time instead of a wall
  of text. It costs a little: you can no longer read two abilities side by
  side. Creative Builds: Practice is one press from reading a kit.
- **Why:** Noah's approved design. This replaces "Heroes page: buttons, suit
  tree place and story" (2026-12-18). The ability icons still show the heroes'
  older designs (Wade's hand wraps, for one).
- **Status:** Built, needs review
- **Where:** `src/HeroesPage.cpp`, `include/HeroesPage.h`,
  `assets/text/stories/en.txt`, `assets/home/splash/`

## 2026-12-28: New hero icons, made at the size they are shown
- **Decision:** The eight new icons replace the old faces on the pick screen,
  hero select, the crew frames, the run recap and the Heroes page. Each is
  made from a 512 px master at exactly the pixels it covers, averaged as light
  and sharpened a touch. Heroes without a new icon keep their portrait card.
- **Pillars:** Clarity: who is who at a glance, at 48 units in a fight.
- **Why:** Noah: the icons looked pixelated. A 740 px card was squeezed to
  about 50 px in one step with no filtering, which drops lines.
- **Status:** Built, needs review
- **Where:** `src/HeroArt.cpp`, `src/ImageResize.cpp`, `assets/home/icons/`,
  `tools/home/camp/add_icon.py`

## 2026-12-28: Meshy draft props baked into the map's prop slots
- **Decision:** The 14 Meshy draft props Noah reviewed (all usable) are
  baked as `Prop_*` sheets, no code change: `Prop_lamp` (CampLamp,
  Brazier), `Prop_sign` (Terminal), `Prop_bones` (BoneArch),
  `Prop_flora_none` (DeadTree, Fungus), `Prop_flora_venoxarid` (VenomPod),
  and as extra variants on slots that already had Quaternius art:
  `Prop_debris` (Crates, Barricade, WreckedHull; 6 to 9 frames) and
  `Prop_ruin` (Obelisk, Shrine, Altar, CrystalPylon; 6 to 10 frames).
  Landmark slots (monolith 14 m, spire 24 m, ribcage 24 m, freighter 28 m)
  are not filled: these models are prop-sized and would blow up to
  soft, huge sprites. No new slot kinds. Same world grade as the other
  props.
- **Pillars:** Clarity decided the slot choices: set dressing goes to
  slots that are never objectives or enemies, and everything is graded
  darker than heroes. Risks: Altar and VenomPod carry bright lime glow and
  a banner/egg look that can read as an objective or an enemy pod, and
  CrystalPylon glows violet in a ruin slot. Watch them in play; drop the
  frame (one line in the actor file) if they confuse. Creative Builds /
  Strategic Crunch: not affected, no gameplay change.
- **Why:** Props are the low-commitment place to try the Meshy look (Noah):
  easy to remove if the scene aesthetic changes. Models were shrunk free
  (`shrink.py`, 20k triangles, 1K texture, under 1 MB each).
- **Status:** Built, needs review (not yet checked in a running client)
- **Where:** `art/models/scenery/meshy/`, `tools/sprite_forge/actors/prop_{lamp,sign,bones,flora_none,flora_venoxarid,debris,ruin}.py`, `_prop_set.py` (optional per-entry width), `assets/sprites/actors/`

## 2026-12-28: Venoxarid Sapper sprite (art only, not in the game yet)
- **Decision:** Baked the Sapper (suicide runner: stocky, welding helmet,
  vest of glowing venom canisters with a clock, spark lighter in one
  raised fist) from Noah's approved concept through a Meshy draft
  (`art/models/VenoxaridSapper.glb`, 40k triangles). Actor
  `tools/sprite_forge/actors/venoxarid_sapper.py`, 1.5 m tall (a head and a
  half under a hero), clips idle, run, attack, hit, death like the other
  Venoxarid. **Art only: no enemy kind, stats, AI or spawn exists; nothing
  in the game loads this sheet yet.** Putting it in and hand-animating it
  are separate tasks. The attack clip is a placeholder, with no behaviour
  attached. No existing enemy plays a Sapper's role under another name
  (searched src, assets, docs/design).
- **Pillars:** Clarity decides: the canister vest and the raised lighter are
  the signature shapes, and acid-green rim matches the genus. The model is
  asymmetric (one arm up), so both arms are fitted by hand and poses are
  small changes from the drawn stance.
- **Why:** `silhouette.py --legacy` flags 12 look-alike pairs with the
  Sapper (VenoxaridGrunt, Grandma, Prisoner, Kid, Businessman, Juggernaut
  and several heroes), mostly on shape alone: it is a compact humanoid,
  like most of the cast. This weakens Clarity at small size; the colour
  (plum, lime canisters) is what separates it in play, and the raised
  lighter arm is the only outline break. Needs a human look before it
  ships; not a change to the game's look until it is spawned.
  The run and attack are first-pass code poses, and only previews of the
  sheet were checked; the game was not run.
- **Status:** Built, needs review
- **Where:** `art/models/VenoxaridSapper.*`, `tools/sprite_forge/actors/venoxarid_sapper.py`, `assets/sprites/actors/VenoxaridSapper.png`, `assets/sprites/actors/manifest.txt`

## 2026-12-28: Venoxarid Hound sprite (art only, not in the game yet)
- **Decision:** Baked the Hound (the fast four-legged hunter: squid-face
  with a crest and tendrils, plum studded harness with a gang banner, a
  glowing lime venom canister on its back, spiked cuffs on all four
  ankles, a curled hook-tipped tail) from Noah's approved concept through
  a Meshy draft (`art/models/VenoxaridHound.glb`, 40k triangles). Actor
  `tools/sprite_forge/actors/venoxarid_hound.py`, 1.3 m to the tail tip
  (shoulder about 0.85 m, about 1.7 m long), clips idle, run (a trot),
  attack, hit, death. **Art only: no enemy kind, stats, AI or spawn
  exists; nothing in the game loads this sheet yet.** Putting it in and
  hand-animating it are separate tasks. The attack clip is a placeholder
  (crouch and coil for the first 45%, then a lunge) with no behaviour
  attached. No existing enemy plays a Hound's role under another name
  (searched src, assets, docs/design).
- **Pillars:** Clarity decides: a long, low, four-legged body with a
  hooked tail is the one outline in the Venoxarid cast that is not a
  standing person, so it reads as "the fast one" before anything else;
  the canister, plum harness and acid-green rim match the genus.
- **Why:** The forge skeleton is a person's, so the quadruped is mapped
  onto it (arms are forelegs, legs are hind legs, the spine runs flat) and
  the mesh keeps its drawn crouch instead of being stood up
  (`OPTIONS = {"down": {}, "level": ()}`, and `fit.py` now passes an
  actor's `OPTIONS` to the fit). The tail has no joint and follows the
  hips, so it does not whip in the run; the shared "fall onto the back"
  death would stand a quadruped on end, so the Hound has its own
  collapse onto its side. The joints were placed by eye from point plots,
  so the legs bend a little loosely at the knees. `silhouette.py --legacy`
  flags no look-alike pair with the Hound (highest shape overlap 0.66, with
  Prop_bones, Presidente and Judas; the flag is above 0.80). At game size
  the face is a tendril blob: the crest and the lime canister are what
  read, not the eyes. Only previews and the baked sheet were looked at;
  the game was not run.
- **Status:** Built, needs review
- **Where:** `art/models/VenoxaridHound.*`, `tools/sprite_forge/actors/venoxarid_hound.py`, `tools/sprite_forge/fit.py` (`OPTIONS`), `assets/sprites/actors/VenoxaridHound.png`, `assets/sprites/actors/manifest.txt`

## 2026-12-28: Valthor's ten spells, and rituals that a Regent lets him finish
- **Decision:** Invoke, Beacon, Scheme, Contingency, The Whisper and the ten
  spells of `docs/design/valthor-kit.md` are built as proposed. Noah has NOT
  approved the list: it is in so it can be judged in play, and he stays off
  the roster. Noah's direction is that a Regent should let him channel a
  ritual to full and that a full one is extremely powerful. Claude's calls:
  - A ritual lasts 12 s, needs 10 s untouched to fill, loses 35% to each hit,
    and grows 2.5 times as fast while a Regent has the danger.
  - Strength goes with the square of its size. A full Hand Below hits for 600
    every 1.2 s, a full Dark Bargain gives the crew 5 Empowered (+75%).
  - One 6 s cooldown on Invoke for all ten spells; none was proposed.
  - A Beacon's copy of a ritual cannot be hit but has 35% of the strength.
  - Dark Bargain takes 1 health a hit and stops at 30%.
- **Pillars:** Comradery in Competition (his biggest moment needs a crewmate
  to take the danger, and Dark Bargain, Tribute and Bloodline pay out through
  the crew's own hits), Creative Builds (ten spells that feed each other) and
  Strategic Crunch (three sigils, one spell). **Trades against Clarity:** ten
  spells behind one key is a lot to read. The bar names the spell he holds,
  the ritual has a ring at his feet and a bar, but there are no icons yet.
- **Why:** with the first numbers (a hit cost 12%, 6 s to fill) the sims
  filled rituals nearly as often without a Regent as with one, so Regent did
  not matter. Now (16 instance runs,
  `ArenaSim --bots Valthor,Isaac,Mina,Zephyr --seed 1, 5, 101, 105 --seeds 4`)
  80% fill with a Regent and 12% when the pilot never uses one, and a blow of
  the Hand lands for 614 against 226. **Conflict:** rituals take the crew from
  503 to 694 damage a second and Valthor to 232, level with the Striker
  (Mina, 245) and twice the Playmaker (Zephyr, 109). Noah leans toward
  Defenders level with Playmakers. Left strong on purpose: fantasy first,
  and Noah asked for extremely powerful. Dark Bargain and the Hand carry it;
  Bloodline is the strongest spell that is not a ritual.
- **Where:** `src/ValthorKit.cpp`, `include/config/ValthorConfig.h`,
  `include/ArenaData.h` (`valthorSpell`), `src/ArenaView.cpp`
  (`drawVoidHand`), `src/ArenaHud.cpp`, `src/ArenaCrewHud.cpp`,
  `src/CrewPilot.cpp` (`valthorInput`), `tests/test_valthor_kit.cpp`
- **Status:** Built, needs review

## 2026-12-28: Valthor's buttons get their own moves, from Mixamo takes
- **Decision:** Q, W, E, Shift+Q, W, D, R and R each have a clip, cut from
  the magic pack takes already in the repo. His feet stay planted, and on
  Q, W and E his left fist stays on his hip; only the portal, the domain and
  The Spare bend his knees. Regent throws his arms wide as the relic leaves.
  The auto, idle, run, hit and death are still his keyed ones.
- **Pillars:** Clarity (seven of these shared three clips, so a press told
  the crew nothing).
- **Why:** Zephyr plays most of the same takes whole, and two heroes cut from
  this pack read as one caster before. A ruler who does not move his feet
  reads as Valthor. New takes made for him would still be better; the ten
  spells will need some.
- **Where:** `tools/sprite_forge/actors/valthor.py` (`KIT`),
  `src/ArenaView.cpp` (`actionClip`)
- **Status:** Built, needs review

## 2026-12-28: Valthor's relic is worn by his Regent
- **Decision (Noah):** for the length of Regent the relic sits on the ally's
  shoulders, then snaps back to Valthor, who wears it the rest of the time.
  The model is Noah's. Claude's calls: the flight times (0.35 s out, 0.22 s
  back), drawing it about a third larger than the splash does, and lighting
  the blue eyes and mouth, because at game size the face was lost.
- **Pillars:** Clarity (who the tank is reads off the body) and Comradery in
  Competition (he hands the ally his own armor). One trade against Clarity:
  it is drawn over the wearer, so an arm or weapon held in front of the chest
  passes behind it.
- **Why:** measured shoulders and one small sheet fit any hero. Baking the
  relic into every hero's sheet would draw arms in front of it, but double
  those sheets. It replaces the emblem that floated over the Regent.
- **Where:** `src/ArenaView.cpp` (`drawWornRelic`, `drawRelicsInFlight`),
  `tools/sprite_forge/shoulders.py`, `assets/sprites/actors/shoulders.txt`,
  `tools/sprite_forge/actors/valthor_relic.py`, `art/models/ValthorRelic.glb`
- **Status:** Built, needs review

## 2026-12-28: Valthor's new art, and the decided half of his twelve-button kit
- **Decision:** Noah's new splash art, pick icon and camp picture are in. At
  the camp he stands on the relic, seen from behind, 470 units tall where the
  seated heroes are 290 to 372. His four-button kit is gone; in its place are
  the parts of the new one Noah has decided (`docs/design/valthor-kit.md`):
  - **Q Iron, W Blood, E Abyss:** hits on his one target (30, 22 plus 12
    healing, 34). Each leaves a sigil orbiting him, and he holds three.
  - **Sovereign Domain (Shift+D):** in it he takes 35% of every hit and cannot
    be controlled. Outside it he has 240 health and no Defender plate. It
    walks with him between fights and stays put during one.
  - **You Will Come to Me (Shift+Q):** a portal on the ground; every enemy on
    it but a boss falls into the domain.
  - **Aegis (Shift+W):** swallows the next hit whole and keeps its strength.
  - **Regent (R):** an ally gets the domain and its protection for 10 s, and
    every enemy in the fight on his screen is taunted to them.
  - **The Spare:** his own second life, once a run, in the domain; and
    (Shift+R) one for an ally for three sigils, returning them by what he
    spent.
  Invoke, Beacon, Scheme, Contingency and The Whisper are not built: they need
  the list of ten spells, which Noah has not confirmed. So he is not on the
  roster yet.
- **Pillars:** Serves Comradery (Regent and The Spare make a crewmate the
  hero), Creative Builds (what he spends decides how an ally returns) and
  Clarity (sigils differ in shape as well as colour, the domain is drawn for
  everyone).
- **Why:** Noah's direction: a Doctor Doom who is a tank only where he rules.
  Q W E hit one target, by the twelve-button targeting rule; only the portal
  and the domain are areas. Regent leaves sleeping packs alone, although "all
  on screen" was asked for: waking the next pull would punish the ally. With
  no taunt but Regent's he may struggle to hold a pack. That is an open
  question for Noah, not tuned around. All numbers are first guesses, and no
  balance sim was run on half a kit.
- **Status:** Built, needs review
- **Where:** `src/ValthorKit.cpp`, `include/config/ValthorConfig.h`,
  `tests/test_valthor_kit.cpp`, `src/AbilitySystem.cpp` (shelter,
  `onAllyLethal`), `src/ArenaView.cpp`, `src/ArenaCrewHud.cpp`,
  `assets/previews/Valthor.png`, `assets/home/`

## 2026-12-27: One player save (profile.json) on desktop and in the browser
- **Decision:** The client keeps the player's own progress in one versioned
  JSON file (`PlayerProfile`): whether they finished the opening tutorial
  (and when), the one-time prompts they have seen, and the meter window
  layout. It replaces three separate things: `~/.gambit/prompts_seen`,
  `~/.gambit/meter_layout` (both imported once, then left alone) and the
  never-written `tutorial_done` line in settings.ini. Settings (volume,
  controls, host) stay in settings.ini: that belongs to the machine. Desktop:
  the per-user app-data folder (`SDL_GetPrefPath`), written atomically. Browser:
  IDBFS at `/persist`, synced after each write (written, not yet run). A
  missing, damaged or too-new file is a fresh player, never a crash. A
  `--reset-profile` flag and a Settings button "Replay the intro next launch"
  (clears only the tutorial flag).
- **Pillars:** None directly: this is infrastructure. It indirectly serves
  Clarity (a player is not shown a lesson they have already had, and their
  window layout is where they left it). It changes nothing about play, art
  or tuning.
- **Why:** The next card (boot routing) needs one trustworthy answer to "has
  this player done the tutorial?", and the two existing remember-things-locally
  features each had their own file format and path rules. A new JSON library
  was not added (none is in the repo): the format is small and a 150-line
  reader beats a dependency. Not a cookie: IDBFS survives reloads and is not
  sent to a server. Trade-off: clearing site data in the browser resets
  progress, and there is no cross-device save (out of scope). Nothing yet marks
  the tutorial finished; that arrives with the tutorial and the boot routing.
- **Status:** Built, needs review
- **Where:** `include/PlayerProfile.h`, `src/PlayerProfile.cpp`,
  `tests/test_player_profile.cpp`, `web/idbfs_pre.js`, `src/client_main.cpp`,
  `src/UISystem.cpp`, `src/ArenaView.cpp`, `src/PromptsClient.cpp`

## 2026-12-27: A first launch goes title, crash, tutorial as Wade
- **Decision:** Until the tutorial is finished, any press on the title rolls
  into the crash cutscene and fades into Instance 0 as Wade, with three CPU
  crewmates and the one-time prompts on. No menu, no hero pick. The title's
  picture becomes the cutscene's first shot with no cut or black, and First
  Contact plays on unbroken from the title through the crash into the run.
  This crash cannot be skipped. Sprites load while the title is up, so
  neither the press nor the fade-in stalls. Winning the run as Wade finishes
  the tutorial (`tutorial_done`); later launches open on the home screen.
  Esc, Leave to Main Menu still works, and does not finish it.
- **Pillars:** Clarity serves: a new player gets one path, not a menu of
  modes and heroes they know nothing about. Trades against Clarity for now:
  there is no authored tutorial yet, so a beginner is taught only by the
  prompts in a full-strength dungeon. Creative Builds: neutral, the hero
  choice comes after the first run. Crunch and Comradery: neutral.
- **Why:** requested by a human. A first launch no longer looks for a server
  on this machine: joining one would need a hero pick and cut the music. The
  dev scripts now pass `--connect 127.0.0.1`. "Finished" is a win, so a
  player who keeps wiping sees the opening on every launch; whether a wipe
  should count is open. The hand-off from First Contact to an action track
  is not chosen: it plays to its end.
- **Status:** Flow and unbroken music: Accepted (requested by a human).
  Unskippable crash, win-to-finish, CPU crew and prompts: Built, needs
  review
- **Where:** `src/TitleScreen.cpp`, `src/InputSystem.cpp`,
  `src/MatchDirector.cpp` (`openingCrash`), `src/ArenaIntro.cpp`,
  `src/ArenaView.cpp` (`preload`), `src/TextureManager.cpp`,
  `src/MusicSystem.cpp`, `src/client_main.cpp`, `src/wasm_client_main.cpp`

## 2026-12-27: Wade's combo, Power Shot and Worn Down are drawn around him
- **Decision:** the player on Wade sees his combination under his feet (the
  call's keys filling as punches land, with no countdown, and his gas), a
  gold arc on his left that fills with momentum and lights with its key only
  when the Power Shot would go off now, and a violet-pink arc on his right for
  the Liver Shot (filled by the target's Worn Down, lit at 5 stacks or on a
  proc). Worn Down shows as five pips over every enemy that carries it, with
  nameplates off too, and under the target frame. No kit numbers changed.
- **Pillars:** Clarity decided it: his state was on small bars at the bottom,
  and Worn Down was shown nowhere at all (the server never sent it). Serves
  Strategic Crunch too: spend the finisher now or keep building is a choice
  you can only make if you see both. Trades against Clarity in a crowded
  fight, since it adds marks at the centre of the screen; so the arcs and gas
  are hidden when nothing is building, and only the player on Wade sees them.
- **Why:** requested by a human (Noah's playtest: "it would be nice to have
  like the combo displayed underneath my character", like WoW's proc
  graphics). Claude's calls, for review: keys rather than punch numbers;
  before the first corner, when there is no call, the last three punches; the
  Liver Shot arc; the colours. Tiredness and the back foot are left out (Noah:
  fine to learn). Rejected: showing Worn Down with the debuff icons (it is
  Wade's own resource, not a crew debuff), and showing it to the whole crew
  (clutter). Wade only for now; other heroes would need their own version.
- **Status:** Tracking it around him: Accepted (requested by a human); the
  layout and the calls above: Built, needs review
- **Where:** `src/WadeTrackerUi.cpp`, `src/ArenaCrewHud.cpp`,
  `src/ArenaView.cpp`, `src/ArenaHud.cpp`, `src/WadeKit.cpp` (mirror),
  `include/NetworkProtocol.h`, `tests/test_wade_kit.cpp`

## 2026-12-27: Wade's combos have no timer
- **Decision:** A combination no longer needs each punch within 1.2 s of the
  last. The punches in order are the combination, however long he takes. It
  ends when it completes or he goes to the corner. Footwork's 0.4 s grace,
  which only stretched the timer, is gone.
- **Pillars:** Creative Builds serves: every corner combo can be finished in a
  real fight, with a step, a slip or a finisher in the middle. Clarity
  serves: no hidden clock to lose to. Trades against Crunch slightly: he can
  hold a combo open until its last punch is worth the most.
- **Why:** Noah, playtesting: "as long as you press those 3 buttons in that
  order, you get the combo reward." The 1.2 s was our own first-pass number;
  loosen a limit like that before building around it.
- **Status:** Accepted (requested by a human)
- **Where:** `src/WadeKit.cpp`, `src/WadePilot.cpp`,
  `include/config/WadeConfig.h`

## 2026-12-27: Wade's punches are targeted, and his auto leaves combos alone
- **Decision:** Every Wade punch (Jab, Cross, Hook, both body punches, Liver
  Shot, Power Shot) needs a target and hits it. The Hook hits its target, then
  cleaves the enemies in front of him nearest to it (5 in all, 10 on the
  1-2-3). Footwork, Slip, Guard, the corner and The Final Round stay
  untargeted; Slip still loads the next punch as the counter. A press with no
  target is refused for free, so whiffs and their -3 momentum are gone. The
  target is the enemy under the cursor, else the selected one (refused if out
  of reach), else the one nearest the cursor within 150, else the last one
  punched. Only pressed punches count toward a combo, and the auto no longer
  locks his keys for 80 ms or freezes him when it hits. A key pressed up to
  0.6 s early is kept and thrown when it can be (Wade only).
- **Pillars:** Clarity serves: a punch goes where you point it, faces its
  target, and a key press is never silently lost. Creative Builds serves: the
  corner combos can be finished. Trades against Crunch slightly: a badly
  placed punch no longer costs gas or momentum.
- **Why:** Noah's playtest: the auto broke his combos and everything hit an
  area. The combo code never counted the auto. But each landed hit freezes him
  (hitstop), which stretched the 0.6 s GCD to 0.8 to 0.9 s, and keys pressed
  meanwhile were dropped, so a punch went missing from the order. Autos added
  their own freeze and key lock. An untargeted fallback was rejected: Noah
  wants no punch without a target.
- **Status:** Targeting, cleave and the auto rule: Accepted (requested by a
  human); how the target is picked, the early-press window and dropping the
  whiff penalty: Built, needs review
- **Where:** `src/WadeKit.cpp`, `src/AbilitySystem.cpp`,
  `include/config/WadeConfig.h`, `docs/design/wade-kit.md`

## 2026-12-27: The Shift row is as bright as the plain row
- **Decision:** The top row of the ability bar (Shift with Q W E R D F, or LT
  on a pad) is drawn at full brightness all the time, for every twelve-slot
  hero. It no longer dims until Shift is held. A dark tile now means one
  thing on both rows: the ability is on its own cooldown or waiting on the
  global cooldown. Replaces "the Shift row dims until Shift is held"
  (2026-12-01) and "the Shift row lights while LT is held" (2026-12-18).
- **Pillars:** Clarity serves: ready abilities look ready at a glance.
  Trades against Clarity: the bar no longer reacts to Shift or LT being
  held; the key label on each tile still says which row needs it.
- **Why:** a human's playtest: the dimmed top row looked unusable.
- **Status:** Accepted (Noah)
- **Where:** `src/ArenaHud.cpp`

## 2026-12-27: MILES' ability icons, with ddos on F while breach cools down
- **Decision:** MILES' twelve buttons, ping and his Flow State passive use the
  human-made icon sheet (15 tiles, cropped square to 128 px like the other
  heroes'). While breach cools down, F shows the ddos icon instead, unshaded,
  with breach's seconds small in the corner; the "ddos" word on the button is
  gone. During Lock In, F shows breach, because that is what it runs. No
  number, pilot rule or text changed. `restore` has no icon: it has no button
  of its own.
- **Pillars:** Clarity: the button shows the command F will run now. The usual
  cooldown shade would have darkened the ddos icon and made a ready command
  look unavailable. Trades slightly against Clarity: breach's return is a
  small number here, not the large one the other buttons use.
- **Why:** a human supplied the sheet and asked for ddos to have its own icon
  so that F visibly changes during breach's cooldown.
- **Status:** Icons and the F swap: Accepted (requested by a human); no shade
  and the small corner clock: Built, needs review
- **Where:** `assets/ui/abilities/miles_*.png`, `src/ArenaData.cpp`
  (`milesSlotIcon`), `src/ArenaHud.cpp`, `tests/test_miles_kit.cpp`

## 2026-12-27: You choose your hero at the camp, role first
- **Decision:** "Change hero" under your own name at the fire (or a click on
  your hero) opens the pick screen in the same scene. First the role: its
  seat gets a faint glow in the role's colour, with the role's job and
  "moment". Then the hero: one centred row of that role's icons, and the hero
  you are on sits down at once. Choose goes back to the plain camp. The row
  holds ten icons at full size, then shrinks, so it stays balanced. Heroes
  whose kits are not finished are hidden until you can play them. Icons have a plain
  dark frame with the Play button's cut corner, orange for your pick,
  instead of the neon blue broken edge. Play then goes straight into Solo
  and Training: hero select and the role page after it no longer come up
  there. With other humans in the lobby (Direct), hero select still does,
  starting on your hero.
- **Pillars:** Clarity serves: role, seat and hero are one picture, and Play
  starts what you see. Creative Builds serves: trying another hero is two
  presses. Comradery serves: you see who you sit down with. Trades against
  Clarity: the role page's four tips on how to play a role no longer show
  before a solo run.
- **Why:** requested by a human: role first, a faint glow on the seat, the
  plain view once chosen, balance with five or more heroes per role, and no
  heroes on show that you cannot play. The
  neon frame fought the firelight, and blue already means Defender.
- **Status:** Flow, glow, icon frame and hidden unfinished heroes: Accepted
  (requested by a human); skipping the role page and the one-line hero
  texts: Built, needs review
- **Where:** `include/CampPick.h`, `src/CampPick.cpp`, `src/UISystem.cpp`,
  `src/CampScene.cpp`, `assets/home/icons/`

## 2026-12-27: The home screen is the camp
- **Decision:** The home screen is a painted night camp: the four heroes of
  the crew round a fire by the RV, one seat per role (Winger, Defender,
  Striker, Playmaker). The fire is animated, its light flickers over the
  scene, and each hero casts a shadow. A plain menu lies over it: Solo with
  AI, Training, Direct (and Dungeon where it applies), then Play. The seats
  show who plays: you and the CPU crew for Solo, only you for Training, you
  and open seats for Direct. You sit as the hero you chose
  (`last_hero` in `settings.ini`; Volgore at first). Replaces the lobby with
  mode tiles and the Blue Zone title art, which is deleted. Modes that do
  not exist yet are one line of text; Shop is in the top bar, marked "coming
  later".
- **Pillars:** Clarity serves: one glance says what Play starts and who comes
  along. Comradery in Competition serves: the crew is the screen. Crunch and
  Creative Builds are neutral.
- **Why:** requested by a human, who chose the camp from three mock-ups and
  approved its look: a place to hang out between games. Shadows lean away
  from the viewer more than a real fire's would, so they never cross a hero
  or a name. The menu stays on Dear ImGui with its own fonts; a UI library
  (RmlUi) was not needed for one screen and can still come with the store
  and hero pages. Against `ART_DIRECTION.md`'s dark, quiet world: the RV is
  brighter than a map would be, because nothing has to be read against it.
  The Heroes and Settings pages still have the old look. All seven heroes have
  their own seated picture, drawn by a human.
- **Status:** Look and seats: Accepted (requested by a human); menu, labels,
  last-hero rule and shadow angle: Built, needs review
- **Where:** `src/CampScene.cpp`, `src/CampMenu.cpp`, `src/CampLayout.cpp`,
  `include/CampHome.h`, `assets/home/`, `tools/home/camp/README.md`

## 2026-12-26: After the tutorial, the game opens on the home screen
- **Decision:** Until a player has finished the tutorial, every launch opens
  on the planet title ("Press any button to continue"), as before. Once they
  have, launches open on the home screen with Play focused. The setting is
  `tutorial_done` in `settings.ini` (`Title::launchState`). The tutorial is
  not built yet, so nothing sets it: today every player still sees the
  title, and a developer can set it by hand. The tutorial card must set it
  when the player finishes. "Menu" on the lost-connection panel goes to the
  home screen. Buttons on the home screen ignore the first 0.35 s after
  launch, so the Enter that started the game does not also press Play.
- **Pillars:** Clarity serves: a returning player's first screen says what
  they can do. Crunch, Comradery and Creative Builds are neutral.
- **Why:** requested by a human: the title is the intended first screen until
  the tutorial is finished, and launches after it go to the home screen.
- **Status:** Accepted (requested by a human); the 0.35 s guard and the
  lost-connection route: Built, needs review
- **Where:** `include/TitleScreen.h`, `include/Settings.h`,
  `src/client_main.cpp`, `src/wasm_client_main.cpp`, `src/UISystem.cpp`,
  `src/Window.cpp`, PR 333

## 2026-12-26: Wade can be picked
- **Decision:** Wade (Striker, the Boxer) is on the roster: hero select and
  the Heroes page. He is added to `Arena::isOnRoster`; no kit number or pilot
  rule changes. As with Judas, an empty Striker seat is still filled by a CPU
  Mina: he is kept out of `MatchDirector::fillCrew`.
- **Pillars:** Creative Builds & Dynamic Play serves: a third way to play
  the Striker, close-range punching on a gas and momentum economy. Clarity
  holds: he plays on the same twelve-button layout as the rest of the
  roster, and the role screen's "Mina (CPU)" stays true.
- **Why:** requested by a human once his kit had its damage pass (about
  Mina's, `7c653a5`) and his CPU pilot was in. A CPU Wade could fill seats
  later: instance sim, seeds 1 to 8, with Volgore, Isaac and Zephyr, Wade
  217 DPS (±19) against Mina's 229 (±25), inside the noise; runs won 8/8
  with Wade, 6/8 with Mina. That waits on the role screen saying which
  Striker is coming (the Judas entry below).
- **Status:** Accepted (requested by a human); the CPU seat staying Mina:
  Built, needs review
- **Where:** `src/ArenaData.cpp` (`isOnRoster`), `src/MatchDirector.cpp`
  (`fillCrew`), `assets/text/stories/en.txt` (his empty story line),
  `tests/test_heroes_page.cpp`

## 2026-12-26: Judas can be picked
- **Decision:** Judas is on the roster as the second Striker, on hero select
  and the Heroes page. His portrait is Noah's; the full-body picture is cut out
  of Noah's splash art until there is a finished one. An empty Striker seat is
  still filled by a CPU Mina. A long passive now pushes the divider on the
  select sheet down instead of printing over it.
- **Pillars:** Creative Builds: a second way to play the Striker, built on
  timing and stored wounds instead of a bouncing ball. Clarity: the role screen
  says "Mina (CPU)" for an empty seat, so the server must not send Judas.
- **Why:** Noah asked for him to be selectable. His CPU pilot won as often as
  Mina (38 of 40 runs each), so CPU crews could use him later; the role screen
  would have to say which of the two is coming. The hero's story is left for
  Noah to write.
- **Status:** Selectable: accepted (requested by a human). The CPU seat staying
  Mina: Built, needs review
- **Where:** `src/ArenaData.cpp` (`isOnRoster`), `src/MatchDirector.cpp`
  (`fillCrew`), `src/UISystem.cpp`, `assets/portraits/Judas.png`,
  `assets/previews/Judas.png`

## 2026-12-25: Wade's stack badge and cooldown number no longer collide
- **Decision:** on Wade's Power Shot (F) and Liver Shot (Shift+E) slots, when
  the `xN` stack badge (top-right) is showing and the slot is on cooldown,
  the cooldown number moves under the badge, right-aligned. With no badge it
  stays centred as before. Nothing about procs, stacks or timing changes.
- **Pillars:** Clarity (feedback and recognition): both the stacks and the
  seconds left read at a glance. No trade against another pillar.
- **Why:** the centred number overlapped the badge on a 30 px slot (seen at
  x3 with 4.6 s left). Alternatives: moving the badge (the corner is where
  the other kit counters live) or shrinking the number (harder to read).
- **Status:** Built, needs review
- **Where:** `src/ArenaHud.cpp` (`ArenaView::drawCompactHud`)

## 2026-12-25: Training runs offline (checked, nothing to build)
- **Decision:** no code change. Training from the lobby already runs with no
  server and no network: a client that finds no server on this machine runs
  the server in-process, and Training relaunches it as `--embedded --training`.
  Checked end to end with nothing on port 1234. Tutorial is still locked
  (`LobbyScreen::tutorialReady` is false; no tutorial exists), so only
  Training is covered. PLAYTEST.md now says so. Direct still uses the real host.
- **Pillars:** Strategic Crunch and Creative Builds: a tester can practice
  kits between sessions without finding a host. Clarity: the lobby says what
  is locked.
- **Why:** the ask was to build offline Training; reading the code showed it
  was built. Alternative rejected: a second code path for "offline", which
  would only duplicate `--embedded`.
- **Status:** Built, needs review
- **Where:** PLAYTEST.md, this entry; behaviour is in src/client_main.cpp,
  include/LobbyScreen.h, src/SoloLaunch.cpp

## 2026-12-25: Combat words never overlap each other or a banner
- **Decision:** the words drawn in the world (BREAK xN, STAGGERED, SHATTER,
  IMMUNE, "can't cast", the Diver's warning...) are laid out on screen, oldest
  first. A word that would land on another word moves up until it is clear,
  and a word that would land on a banner (PLAY MADE, role moments) moves just
  below it. Nothing is dropped, so every break and shatter still has its
  word; only where it sits changed. Follows the one-word-per-enemy rule of
  the entry below, which did not help words of different enemies in a pack.
  Draw-only; no gameplay.
- **Pillars:** Clarity (state readable at a glance, no clutter, every hit
  keeps its feedback). No pillar traded against.
- **Why:** in a big pack SHATTER drew over "BREAK x5", two BREAKs sat on
  each other, and SHATTER drew over the banner. Alternative rejected:
  dropping the lower-priority word (loses information the crew acts on).
  The first in a stack keeps its spot; later ones step up, so a crowded pack
  shows a short column of words instead of a pile.
- **Status:** Built, needs review
- **Where:** src/ArenaView.cpp (the world words); PR (this change)

## 2026-12-24: Fewer combat words in the world
- **Decision:** in a busy fight only words a player must act on are drawn
  in the world. Kept: the Diver's warning, "can't cast", IMMUNE, SHATTER.
  BREAK, STAGGERED and SHATTER are one word at a time per enemy, the
  strongest wins (BREAK < STAGGERED < SHATTER), so they no longer draw on
  top of each other; the burst still plays for every break. Dropped from the
  world: effect names (EffectText, and the CORRUPTED / PURIFIED callouts;
  the unit-frame icons already show effects), and the second floating copy
  of PLAY MADE and the role moments (the banner stays). SPREAD xN and
  amplify counts stay for now. Only what is drawn changed; no gameplay.
- **Pillars:** Clarity (Noah's playthrough: "way too many words on the
  screen"; the words that remain are the ones to act on). Touches Creative
  Builds lightly: the per-effect callouts were feedback for build
  interactions, so the burst and the shake carry them now.
- **Why:** the Striker still sees a Shatter: the SHATTER word was added on
  purpose as that cue, so it is the word that wins over BREAK and STAGGERED
  on the same enemy. Alternative rejected: removing the break words
  entirely (a lone BREAK is the cue for the crew to hit it now).
- **Status:** Built, needs review
- **Where:** src/ArenaClient.cpp, src/EffectVisuals.cpp,
  include/ArenaClient.h; PR (this change)

## 2026-12-24: Wade's waiting procs and buff stacks on the action bar
- **Decision:** on Wade's bar, the Power Shot (F) and the Liver Shot
  (Shift+E) get a gold glow and border while a proc for them waits (Jab or
  Cross proc for the Power Shot, Body Jab or Body Cross proc for the Liver
  Shot). Each also shows an `xN` badge with the buff stacks that raise its
  proc chances: head stacks on the Power Shot, body stacks on the Liver Shot
  (0-5, gone at Go to the Corner, as in the kit). No kit or balance numbers
  changed. The procs and stacks ride in the replicated `propX` above the
  corner calls (bits 11-20), so the wire format is unchanged.
- **Pillars:** Clarity (feedback and recognition): holding a finisher for a
  proc was guesswork when the proc showed only as a ring on his body. Also
  serves Strategic Crunch, since "spend the finisher now or wait for the
  proc" is now an informed choice. No pillar traded against.
- **Why:** the numbers were server-side only. Alternatives rejected: a new
  protocol field (a wire change for one hero), or a separate proc meter
  (more screen to read than lighting the button the proc affects).
- **Status:** Built, needs review
- **Where:** `include/ArenaData.h` (wadePackHud), `src/WadeKit.cpp` (mirror),
  `src/ArenaHud.cpp` (drawCompactHud), `tests/test_wade_kit.cpp`

## 2026-12-25: MILES types his kit (the terminal)
- **Decision:** MILES is rebuilt as a hacker at a keyboard and joins the
  roster as the second Winger. Ability keys open a command line over his
  head. Every correct keystroke does a little, Enter runs the command, the
  Shift row adds flags, a pipe and `sudo`, and clean typing builds Flow
  State. Lock In (R) heals the whole crew on every key. The full kit is in
  `miles-kit.md`. Numbers are a first pass. Replaces the possession kit
  ("Proposed kit: MILES", 2026-11-29).
- **Pillars:** Creative Builds: any command on any key, stacked flags and
  piped lines; `kill -b` throws a crewmate's debuff at the enemy, and
  Breached is Vulnerable, so infusions and the crew's hits work with it.
  Strategic Crunch: typing roots him, and each line is time not spent on
  another. Comradery: his typing skill shows (the streak is visible to
  everyone) and pays out as healing, shields and openings for the crew.
  **Trades against Clarity:** a prompt, a streak and up to six modifiers
  over one head, and names under everybody while he types. Kept down by
  showing names only to him and only while the prompt is open.
- **Why:** Noah's design session. Choices made while building, to review:
  Breached is two stacks of Vulnerable (20%) rather than a new effect, so it
  keeps an icon players already know. CPU crews never fill the Winger slot
  with MILES: in the sim he won 20 of 32 runs where Isaac won 31.
  Firewalls draw as a hexagon round the hero. He is keyboard only, so
  controller players cannot pick him (Noah's call).
- **Damage:** about 72 a second in the sim, a regular way to help when the
  crew is healthy (Noah's ask), within ARCHETYPES.md's "low, never a
  Striker's".
- **Status:** Built, needs review
- **Where:** src/MilesKit.cpp, src/MilesTerminal.cpp, src/TerminalClient.cpp,
  src/MilesTerminalUi.cpp, src/MilesPilot.cpp, include/config/MilesConfig.h;
  PR (this change)

## 2026-12-24: The Iron Juggernaut slams the floor in his reveal
- **Decision:** when the camera reaches him he turns to the crew, raises both
  fists, holds them, and brings them down: dust, sparks, one light jolt and a
  heavy thud. The shot is 5.0 s (was 4.5) and frames all of him; before, the
  letterbox bars cut off his head. The gold elite ring is hidden while any
  camera moment plays. He is not pulled, and he stays outside his aggro range.
- **Pillars:** Clarity: the shot now says who he is and shows the windup the
  crew will have to read. Neutral on the other three: no fight rule changed.
- **Why:** Noah's Dec 24 playthrough: the boss pan did little because he only
  stood there. The pose is his own attack clip, so no new art was needed. A
  roar was rejected: that is the Altar Fiend's. The final boss keeps the
  closest shot. The sound is a placeholder; the final one is Noah's.
- **Status:** Built, needs review
- **Where:** `assets/camera_moments.csv` (cue `slam`), `include/BossReveal.h`,
  `src/ArenaView.cpp`, `tools/sfx/make_slam.sh`;
  frames in `docs/design/img/boss1_reveal_slam.jpg`

## 2026-12-24: The ending flies over blended ground, not tiles
- **Decision:** in the flyover after a won run, grounds grade into each other
  along ragged lines, riverbanks too. The camera path, its length and the title
  picture are unchanged, and so is the dungeon.
- **Pillars:** Clarity: the last picture of a run reads as a planet, not as a
  grid. Neutral on the other three: nothing is played here.
- **Why:** Noah's Dec 24 playthrough: the ending ground looked jagged. The
  cause was a shortcut that builds the planet's ground early and skipped the
  blend the dungeon floor already had. Roads now wander a little, because the
  blend bends every border.
- **Status:** Built, needs review
- **Where:** `src/TileRenderer.cpp` (`prime`, `setOpenGround`),
  `src/RenderSystem.cpp`; before and after in
  `docs/design/img/ending_ground_before_after.jpg`

## 2026-12-24: Full screen, and the cursor stays in the window while the camera is unlocked
- **Decision:** a Full screen switch in Settings (Display) and Alt+Enter, both
  borderless at the desktop's resolution, saved as `fullscreen=` and restored
  at the next start. The picture keeps its 16:9 shape: a 16:10 screen gets
  bars above and below, an ultrawide gets bars at the sides, and clicks and
  hover are mapped to the picture (not stretched, not offset). While you play
  with the camera unlocked the cursor is confined to the window (mouse grab,
  not the keyboard), so the screen edges keep scrolling; it is released in
  menus, on the title screen, when paused, in a scripted camera moment and the
  moment the window loses focus (Alt+Tab). Not in the browser build, which
  has its own F11.
- **Pillars:** Clarity: edge scroll works to the last pixel of the screen
  instead of dying when the cursor slips out, and the picture is never
  distorted. Trade, said plainly: a wider screen gets bars, not a wider view,
  so an ultrawide player sees no more world than a 16:9 one (fair for a co-op
  game where players compare screens; a wider view can be a later call).
  Strategic Crunch, Comradery, Creative Builds: no rule changed.
- **Why:** stretching distorts the sprites and the telegraphs; showing more
  world on wide screens changes what a player can see and plan around, which
  is a balance decision this change should not make. A confined cursor is
  what the genre does for edge scroll. Confining only while the unlocked
  camera plays means menus, other windows and Alt+Tab are never fought over.
- **Status:** Built, needs review
- **Where:** `include/Letterbox.h`, `src/Window.cpp`, `src/InputSystem.cpp`,
  `src/UISystem.cpp`, `src/PresentationLayer.cpp`, `src/TileRenderer.cpp`,
  `src/imgui_backends/` (viewport and mouse offset), `tests/test_letterbox.cpp`

## 2026-12-25: Judas's CPU pilot uses all of his buttons
- **Decision:** no numbers changed, only when the pilot presses. Parting Heaven
  when an enemy shot is coming at him (let go once it is in reach) or three
  enemies stand in front. Drift to leave danger in the middle of a technique,
  if the step is 60 px or more. Unmoved when a blow aimed at him lands within
  1.35 s; it used to wait for two at once, or one below half health.
- **Pillars:** Creative Builds: the sim now measures the whole kit. Comradery:
  cutting shots down protects whoever stands behind him. Crunch and Clarity:
  neutral.
- **Why:** over 40 runs the old pilot never chose Parting Heaven or Drift, and
  rarely Unmoved. Every button is now pressed in every run. His damage did not
  move beyond noise (279 +-11 to 271 +-4 a second), and neither did deaths.
  Against Mina in the same seat and crew (215 +-6), he does about a quarter
  more damage, takes about twice as much, and gives his crew far less: 0.9
  damage a second added to allies against her 36. Noah
  kept his numbers as they are: a Striker should out-damage the others.
- **Status:** His damage: accepted (Noah, 2026-12-26). The pilot's rules: Built,
  needs review
- **Where:** `src/JudasPilot.cpp`, `src/CrewBrain.cpp` (`shotComing`),
  `tests/test_judas_kit.cpp`

## 2026-12-25: Judas has a body in the game
- **Decision:** his sprite replaces the red capsule, with 13 clips. He holds
  the loaded stance for as long as he charges, and walks in it. R takes the
  Dark Blade out, wipes it on his left forearm, raises it, and puts it away as
  the wounds pay out. The auto drives the hilt in, then swings the sheaths.
  He faces the way a cut will go from the press to the click, even while he
  walks another way, and the burst of a release shows for 0.22 s before the
  next charge covers it. His 14 icons are Noah's.
- **Pillars:** Clarity: charging, the long sheathe, R and Unmoved each have a
  pose of their own, and the sheathe and R follow the server's clock, so the
  click is seen when the damage lands. Creative Builds: neutral.
- **Why:** the blade is held out from his body in R because it is dark red and
  vanished against the cape. The fall and the jog's legs are Isaac's takes
  rather than new ones; the hat, cape and pinned sword make them his. Weakens
  Clarity a little: he slides if he walks during R, which has no walking clip,
  and the silhouette check calls him a look-alike of 17 others (Lilith closest,
  0.80); his red cape and pale hat are what tell him apart.
- **Status:** Built, needs review
- **Where:** `tools/sprite_forge/actors/judas.py`, `src/ArenaView.cpp`,
  `assets/ui/abilities/judas_*.png`, `docs/design/judas-mixamo-list.md`

## 2026-12-25: Judas's blade is a flash; his stance is the wind-up
- **Decision:** the draw never shows a sword. He charges in a low, wide stance
  with his fist on the hilt, bursts forward over his front knee, and the blade
  is already back in the sheath; the game draws the cut as light. Only R,
  Moment of Silence, shows a blade for longer. Both hands close on the outer
  sword, the Owl Blade: right on the hilt, left around the top of the sheath.
  The sheaths sit at his belt, where both hands can reach.
- **Pillars:** Clarity: the crouch tells allies he is charging, and the flash
  marks the moment and shape of the hit. Creative Builds: no other hero attacks
  from a sheathed weapon.
- **Why:** Noah's review of the first draw: it needed more of an action stance,
  and being lightning fast is more of the fantasy than a visible slash. The
  dossier agrees that the swords "normally appear only as flashes". It also
  said "no stance poses"; this replaces that. Risk to Clarity: with no swing to
  read, the flash has to match each technique's hit area.
- **Status:** Direction accepted (Noah). Stance accepted (Noah)
- **Where:** `tools/sprite_forge/actors/judas.py`, `art/models/Judas.fit.json`

## 2026-12-24: Ground shapes hit where they are drawn, all of them
- **Decision:** circles, cones and lines on the ground are drawn lying flat,
  and they hit exactly that flat shape: a radius of r reaches r left and right
  and r/2 up and down. It covers hero abilities, enemy and boss attacks,
  infusions, objectives, field stations, the roof turrets, the ship's own
  rings and the CPU crew's dodging. The flat shape is tested against the round
  body, so touching the edge counts. Projectiles, explosions, movement and
  body collision still use screen distance. **Ship rings, 1.5x longer so they
  clear the hull:** safe ring 630 / 720 / 840 by tier (was 420 / 480 / 560),
  scrap drop-off 450 (was 300), finale shield 1425 (was 950). The lobby leash
  is the first safe ring, as before. **Hero areas, about 15% longer:** the
  instance crew's (Volgore, Isaac, Mina, Zephyr) and the frost shatter.
- **Pillars:** Clarity: the shape on the floor is the shape that hurts, with
  no exceptions to learn.
- **Why:** Noah's playtest: flat circles and cones did not look like they were
  on the ground, and the targeting should match the drawing. Then: "everything
  should project onto the real ground of the game", and "sure, can widen their
  areas a bit", since a flat area covers half the height it did. Over 80 sim
  runs on the same seeds, round / flat / flat and wider: wins 70 / 64 / 73,
  deaths a run 1.00 / 1.15 / 0.46, damage per second Mina 228 / 204 / 218,
  Volgore 119 / 111 / 108, Zephyr 102 / 92 / 96, Isaac 93 / 87 / 91. The
  difference in wins could be chance. Fewer deaths probably come from Isaac's
  wider lantern; that was not tested on its own. The ship's rings hold about
  as much ground as before, but 1.5x wider and three quarters as tall.
- **Status:** Accepted (requested by a human). The 15% and the ring sizes are
  mine and need review. Other heroes' areas are flat but not widened yet:
  they are not in the crew the sims measure.
- **Where:** `include/Ground.h`, `layOnGround` in `include/ArenaDraw.h`,
  `SHIP_*` in `include/ArenaData.h`, `tests/test_ground.cpp`,
  `tests/test_crew_dodge.cpp`

## 2026-12-24: Judas, the Fallen Ronin: all twelve buttons and his auto
- **Decision:** Judas is playable with the Art of the Draw, every button in
  Noah's dossier and Shift row, and an auto attack: he strikes with the hilt
  or the sheathed sword, taking turns, only between techniques, with no
  Mastery and no global cooldown. Where the design gives no rule, the
  prototype picks one: Shift+Q also draws, so Shift can stay held; Still Water
  only works while preparing, and is worth at least a golden draw; Unmoved
  roots him for 1.5 s, takes 60% off, and a stun or dash ends it with no
  answer; Drift is refused during Moment of Silence and Unmoved; Parting
  Heaven has no reflection; Inherit splits what is owed among up to 4 enemies,
  keeps each owner's name on the damage and never copies it. All his areas lie
  flat on the ground and are about 15% wider, like the instance crew's.
- **Pillars:** Comradery: he cashes in allies' wounds and the damage stays
  theirs, and Parting Heaven covers whoever stands beside him. Creative
  Builds: any kit that wounds or poisons feeds him. Strategic Crunch: early,
  golden, late or full is a choice on every cast. Clarity: a draw bar over his
  head with the golden window marked.
- **Why:** all damage, ranges and most cooldowns are placeholders; the
  dossier has none. F's cooldown is 5.5 s, not the 6 s the dossier recommends:
  6 fits its 8 s cycle with nothing to spare, so one late tick lost a whole
  Sever. Works against Clarity for now: he has no art, ability icons or wound
  preview on enemy health bars. Unmoved could tread on Defenders; its long
  cooldown and root are there for that.
- **Sims (40 runs a seat, CPU crew, instance route):** in Mina's seat 34 of 40
  won, 0.98 deaths a run, Judas 273 damage per second. In Zephyr's seat 30 of
  40 won, 1.50 deaths, 189 damage per second. The usual crew on the same
  branch wins 73 of 80 with 0.46 deaths, and Mina does 218. So he hits hardest
  of anyone in her seat and the crew still dies more. Nothing was tuned.
- **Status:** Built, needs review. The auto is Noah's idea; its numbers are
  not.
- **Where:** `src/JudasKit.cpp`, `include/config/JudasConfig.h`,
  `src/JudasPilot.cpp`, `tests/test_judas_kit.cpp`

## 2026-12-24: The built rooms are Instance 0 now (Noah's call)
- **Decision:** every instance run plays `instance0_rooms.tmx`: the game, the
  browser build, a hosted server and the balance sim. It ships untuned. The
  first map stays in the repo and loads with `--map`.
- **Pillars:** Clarity: the look now follows the map that loads, so a player
  who joins a hosted run sees the walls that block them. The Juggernaut's
  reveal plays again (the new map lacked its door marker). Strategic Crunch,
  Comradery and Creative Builds: no rule changed.
- **Why:** Noah played it and asked for it as is. The cost, said plainly: the
  run is harder. Before Wade's damage went up, CPU crews won 21 of 24 on this
  map against 22 of 24, with 1.38 deaths a run against 0.33. Sim baselines
  taken on the old map do not compare with new ones.
- **Status:** Accepted (Noah, Dec 24)
- **Where:** `INSTANCE_MAP` in `include/MapSelectionState.h`, `LookStudy::useMap`

## 2026-12-19: Optional password for a hosted server
- **Decision:** A host may set a password (`GAMBIT_SERVER_PASSWORD`, or
  `--password-file <path>`; never a command-line value, and an empty one or
  an unreadable file stops the server). With none set, joining is exactly as
  before. A locked server hands each new connection a challenge (a random
  salt per server start, a fresh nonce per connection) and reports the
  connection to the game only after it answers right, so no player, seat,
  host role or broadcast exists for anyone who has not. The answer is
  `crypto_auth(context || salt || nonce)` under an Argon2id key (libsodium),
  so the password is never sent. A wrong answer is refused and disconnected,
  a connection that never answers is dropped after 5 s, and after 3 misses an
  address is refused for 1 s, 2 s, 4 s ... up to 60 s. Direct asks for the
  password in a small panel when the host needs one, says when it was wrong
  or tries were too many, and asks again without a restart. A controller
  cannot type: the panel says to use a keyboard (as the host address field
  does). The joining client gets the password in its environment
  (`GAMBIT_JOIN_PASSWORD`), not its command line, and keeps it in memory so a
  dropped link rejoins without asking. Linux hosts:
  `tools/host/setup.sh --set-password` (a root-only file read by the unit).
- **Pillars:** Clarity (the panel names the problem: needs a password, wrong,
  wait); Comradery in Competition (a host can keep a session to the people
  they invited). Trades nothing against Strategic Crunch or Creative Builds.
  Does not touch play.
- **Why:** The card asked for a password people can use today; Tailscale
  stays the recommended way to host. Rejected: sending the password (or a
  hash of it) as text; our own cryptography; hashing on every attempt on the
  server (an attacker could use it to burn CPU: the key is derived once).
  **Known limits, plainly:** someone who records a join can guess the
  password offline (Argon2 makes each guess slow, a weak password still
  falls); the server does not prove itself to the client; the game traffic
  after the join is not encrypted; the limiter keys on the address, so
  players behind one NAT share a wait; the password is in the joining
  client's environment while it runs (readable by the same user and root),
  and in the lobby window's memory until wiped.
- **Status:** Built, needs review
- **Where:** `include/transport/PasswordAuth.h`, `TryLimiter.h`,
  `src/transport/ENetServerTransport.cpp` (the gate), `ENetTransport.cpp`,
  `src/DirectJoin.cpp`, `UISystem::drawPasswordPanel`, `SoloLaunch.cpp`,
  `tools/host/`, `tests/test_host_password.cpp`; PR (draft)

## 2026-12-12: A suit holds two tier-3 talents (breadth, G5 #127)
- **Decision:** a suit can hold at most **2 tier-3 talents**
  (`SUIT_TIER3_CAP` in `include/ArenaData.h`). Once two are filled, every
  other tier-3 slot shows as **Full** and refuses an infusion; tiers 1, 2
  and 4 are untouched. A deep build already takes exactly two (its deep
  tree's and its shallow tree's), so only a wide suit feels it. The suit
  screen says so: a Full slot's tooltip reads "Full: a suit holds 2 tier-3
  talents, and yours has them", and slotting a tier 3 shows "Tier-3 talent
  N of the 2 a suit holds". The CPU Chimera now takes Hybrid Vigor, its
  engine in the spec, instead of whichever tier-2 node came first.
  `HYBRID_VIGOR_MAX_COUNT` (genera and buffs counted together) is added
  as a knob but left at 10, which is no limit.
- **Pillars:** serves **Creative Builds** (no single dominant build:
  Chimera was top or within 1-2% of top for every hero; now it is a
  middle pick for most and ties the top only on Isaac) and **Crunch**
  (infusions never come back out, so which two trees get a tier 3 is a
  real commitment). **Clarity**: one number, stated where you slot. It
  trades a little Creative Builds away too: a wide suit now has a lower
  ceiling, which is what the spec says Chimera should be ("reliable, with
  a lower ceiling").
- **Why:** #176's build lab showed 17 infusions bought Chimera four tier-3
  talents, against one tier 3, one tier 4 and a capstone for a deep build,
  and its tier-3 count, not Hybrid Vigor, drove it. Tried in ArenaSim
  (`--tier3-cap N`, `--hv-max N`; each hero given its build's whole end
  state, 80 seeds: 20 each from 1, 101, 201, 301):

  Default crew (Suds, Gravon, Isaac, Zephyr), before #178. Chimera's score,
  and the hero's best other build:

  | Option | Zephyr | Isaac | Suds | Gravon |
  |---|---|---|---|---|
  | No limit (Chimera takes Hybrid Vigor) | **9023** / 8819 | **6654** / 4308 | 6685 / **7146** | **9238** / 9215 |
  | Tier-3 cap 3 | **8912** / 8822 | **6792** / 4306 | 6748 / **7134** | 8956 / **9215** |
  | Hybrid Vigor counts at most 5 | 8688 / **8781** | **6744** / 4339 | 6744 / **7182** | 9031 / **9215** |
  | **Tier-3 cap 2** | 8277 / **8864** | **4517** / 4312 | 5594 / **7152** | 7494 / **9215** |
  | Cap 2 + Hybrid Vigor at most 5 | | 4372 / 4312 | | |

  Roster crew (Volgore, Zephyr, Isaac, Mina) on current main (after #178
  and #194), no limit -> cap 2:

  | Hero | Chimera | Best other build | Chimera's rank |
  |---|---|---|---|
  | Volgore | 39552 -> 34860 | Thornwall 36730 | 1st -> 2nd of 5 |
  | Mina | 41027 -> 37232 | Glacier Turret 49406 | 4th -> 6th of 9 |
  | Isaac | 7692 -> 7066 | Plague Doctor 6972 | 1st -> tie (within 1%) |
  | Zephyr | 30609 -> 26451 | Puppet Master 32290 | 2nd -> 4th of 7 |

  Every build, Chimera included, still beats its bare kit by 100% or more
  on the roster crew. A cap of 3 and a Hybrid Vigor limit each moved
  Chimera by noise only. Rejected: a depth bonus for finished trees (it
  raises every deep build instead of fixing the one outlier) and a higher
  cost per extra tree (harder to read on the suit screen than one number).
- **Status:** Accepted (requested by a human) for the direction, weaken
  breadth; the cap of 2 needs review in a playtest.
- **Where:** `include/ArenaData.h` (`SUIT_TIER3_CAP`, `NodeState::Capped`),
  `src/ArenaData.cpp` (`nodeState`, `filledTier3`), `src/ArenaHud.cpp`,
  `src/CpuBuilds.cpp` (wide builds), `include/TalentTuning.h`,
  `src/Infusions.cpp` (`HYBRID_VIGOR_MAX_COUNT`), `tests/arena_sim.cpp`
  (`--tier3-cap`, `--hv-max`), `tests/test_infusions.cpp`,
  `tests/test_cpu_builds.cpp`, `assets/text/en.txt`.

---

## 2026-12-24: Instance 0 as built rooms (a second map)
- **Decision:** a second map, `instance0_rooms.tmx`, builds the approved
  floor sketch: temple, queen's lair, sealed vault. Packs, bosses and gates
  stand where they do today. What changes in play:
  - Sight stops at walls and reaches 1,300 px (was 640), so a doorway hides
    and reveals a room. Telegraphs, and enemies already fighting, still show
    within normal sight range.
  - Columns, egg clutches and magma pools block movement. The clutches stand
    about 11 m from the Overlord.
  - The floor falls 25 m from temple to vault (drawing only).
- **Pillars:** Clarity decided the limits: near walls are cut low, arches and
  columns fade when a hero is behind them, live eggs glow and old ones do
  not, and nothing on open floor looks like a pool to step out of. It trades
  against Clarity in two places: seeing further shows packs earlier, and the
  fire channel in the vault is a bright line on a fighting floor. Strategic
  Crunch: route length is about the same (1,306 m against 1,294 m). Comradery
  and Creative Builds: neutral.
- **Why:** Noah's playthrough: "it doesn't feel like I'm in a real place".
  Not tuned. CPU crews, 24 seeds each: 21 wins on this map, 22 on today's.
  Deaths per run rose from 0.33 to 1.38 and health lost by about 13%.
- **Status:** Look accepted (Noah, Dec 24, after playing it). Balance is not
  tuned. Live since the entry above.
- **Where:** `tools/maps/build_rooms_study.py`, `src/RoomsStudy.cpp`

## 2026-12-24: Instance 0 look study (off by default)
- **Decision:** four rough look ideas behind `GAMBIT_LOOK=floor,story,dress,air`:
  blended ground, marks that tell the story, wreck debris and wall rock from
  sprites already baked, and dust plus firelight. Unset, the crash site
  draws the same pixels as before.
- **Pillars:** Clarity decided the strengths: marks are dark or dull bone,
  never red, green or glowing; loose debris stays out of the lane out of the
  crash; mist thins over anything bright. It also trades against Clarity:
  the oil stains and the boss floor's crest sit where telegraphs land.
- **Why:** so Noah can judge each idea by eye before anyone builds it well.
  Looks only: no collision, spawn or map change. The gang's crest shape is a
  placeholder for Noah's own drawing.
- **Status:** Accepted as part of the rooms map above (Noah, Dec 24)
- **Where:** `include/LookStudy.h`

## 2026-12-24: Scrap count moves to a corner tracker
- **Decision:** the scrap you carry is shown as a small tracker (a scrap
  icon and a number) in the top left corner, at (10, 10) in the 1280x720
  layout, above the crew frames. It is hidden at zero. The count no longer
  floats over heroes. The carried bundle over a hero at 10 or more scrap
  stays, without a number, because it still shows who is slowed. Nothing
  about what scrap does, drop sizes, the heavy-load slow or banking changed.
- **Pillars:** Clarity: Noah's full playthrough (2026-12-24) found the
  floating count added to the clutter; a resource you track belongs in one
  fixed place, as in a strategy game. The slowed state is still readable at
  a glance from the bundle.
- **Why:** top left as the first guess (Noah's suggestion). The crew frames
  start at y=92 and the status bar is centred, so the corner is free. The
  tracker shows your own count only; before, you could read a crewmate's
  count over their head. That is a small loss of information about others,
  taken to cut clutter; the bundle still tells you they are heavy.
- **Status:** Built, needs review
- **Where:** src/ArenaHud.cpp (drawScrapTracker), src/ArenaView.cpp
  (drawOverhead), include/TextKeys.def and assets/text/en.txt
  (`hud.scrap_carried` replaces `world.scrap_carried`)

## 2026-12-24: Wade's damage raised to about Mina's (first pass)
- **Decision:** Wade's damage numbers go up so a run's total comes close to
  Mina's. Old to new: Pawing Jab 8 to 20, Jab 14 to 60, Cross 30 to 185,
  Hook 22 to 175 an enemy, Body Jab 10 to 45, Body Cross 22 to 110, Liver
  Shot 25 + 15 a stack to 125 + 75, Power Shot 90 to 430, 1-2-3's last Hook
  +20% to +50%, 2-3-2's caps 90 and 150 to 390 and 650, Guard's release
  30 + 60% (cap 120) to 130 + 260% (cap 520). Nothing else moved: not gas,
  cooldowns, procs or momentum, and no other hero.
- **Pillars:** Creative Builds & Dynamic Play serves: Wade becomes a real
  pick next to Mina, with no button over 36% of his damage. Strategic Crunch
  serves: Hook for the pack or Cross and finishers for the priority target is
  now a choice with weight. Comradery trades a little: he takes a bigger
  share of a fixed pool of enemy health, so the other three heroes' totals
  drop. Clarity: neutral, but his numbers on screen are 2.5 to 8 times
  bigger.
- **Why:** Noah's call (Dec 24): "make Wade deal similar DPS/damage to
  Mina". Instance sim, seeds 1 to 8, with Volgore, Isaac and Zephyr:
  - Total a run: Mina 206,941; Wade 71,026 before, 198,967 after (4% under).
  - Trash damage a second: Mina 342; Wade 58 before, 250 after.
  - Boss-fight damage a second: Mina 111; Wade 57 before, 231 after.
  - Boss kills (Juggernaut, Brood Overlord, Altar Fiend): Mina's crew 99,
    90, 121 s; Wade's 106, 137, 131 s before, 59, 86, 67 s after.
  - Runs won: 8 of 8 in all three, no deaths. Over 104 seeds (1 to 104):
    Mina 2 wipes, Wade before 5, Wade after 6; nearly all start with Isaac
    dying.
  Calls made here, for review:
  - Matching her total while she stays ahead on packs means he is about
    twice her damage in boss fights, and the last boss falls in about half
    the time. If that is too fast, lower Liver Shot and Power Shot first.
  - A Hook of 200 with a Cross of 135 also matched her total. Rejected: it
    made the Hook his best punch on one target too, against Noah's "the
    Cross is his biggest single-target hit".
  - Guard and 2-3-2 were scaled with the rest, but the CPU almost never uses
    one and has not taken the other, so they are untested.
  - The CPU plays both heroes; a player's Wade or Mina may land elsewhere.
- **Status:** Built, needs review (requested by Noah; the values are not
  Noah's)
- **Where:** `include/config/WadeConfig.h`, `docs/design/wade-kit.md`,
  `assets/text/en.txt`; the per-hit log behind the target counts is in
  `tests/sim_metrics.h`

---

## 2026-12-24: Loading a run no longer drops players from the host
- **Decision:** while a client reads a run's art (about 7 s on a fast PC, on
  its main thread) it answers the server after each sheet, so the server
  keeps its place. Nothing the game hears is acted on until loading is done.
- **Pillars:** Comradery in Competition: friends stay in the run they started
  together. Clarity: no "Connection lost" at the start of a run.
- **Why:** a server drops a client that is silent for 5 s or more. In the
  first two-client test on one PC both players were dropped as the run began.
  Rejected: a longer server timeout, which would leave a hero whose player
  really is gone standing idle for longer before a CPU takes over. The screen
  still stands still while it loads; loading in the background is a bigger
  change.
- **Status:** Built, needs review
- **Where:** `INetworkTransport::keepAlive`, `TextureManager::onLoaded`,
  `src/client_main.cpp`, `tests/test_loading_keepalive.cpp`

## 2026-12-24: Wade's The Final Round is his rotation at double speed (Noah's design)
- **Decision:** The Final Round (R) is now 12 s of halved cooldowns and a
  halved GCD (0.6 s to 0.3 s), and nothing else. Every cooldown that starts
  in the window is halved (Q W E, Shift-Q W E, Shift-D, F, Shift-F, Shift-R);
  R's own 100 s, the Pawing Jab's swing and Footwork's charges are not.
  Removed: no fatigue, momentum held on top, half gas costs, and the free
  Power Shot at the end of called combos. Kept: when it ends he is fully
  tired until he next sits in the corner, and the 100 s cooldown. Wade's CPU
  pilot presses it as a damage window (as before: a boss, a big target or a
  pack of four or more) and, inside it, throws the Power Shot whenever he is
  on top, to spend the momentum down. No other number changed.
- **Pillars:** Strategic Crunch serves: inside the window gas and fatigue
  still bite, so he must choose what to spend the doubled tempo on, which
  is Noah's intent ("force him to actually fatigue and spend the momentum
  down"). Creative Builds & Dynamic Play serves: it doubles whatever
  rotation the player has built ("take their rotation they have mastered
  and 2x it") instead of adding its own effects. Clarity: a visible damage
  window (see the numbers); one risk, flagged below. Comradery: neutral.
- **Why:** Noah's call (Dec 24): "I don't think he needs those effects with
  the new design". Numbers (instance sim, 8 seeds, Volgore, Isaac, Wade,
  Zephyr; main before, this change after): Wade's DPS 58.2 ± 4.2 before,
  58.1 ± 1.9 after; runs won 8 of 8 both; deaths 0 both. Inside the windows
  Wade averages about 80 damage a second against 54 outside (×1.49 across
  the 8 seeds, ×1.32 to ×1.66 per seed); the old Final Round's windows were
  ×1.69. Power Shot presses 68.5 to 90.8 a run. Calls made here, for review:
  - "Halved" means a cooldown that starts inside the window is halved; one
    already running when R is pressed keeps its time. The auto-attack's
    swing is left alone (it is not a pressed ability).
  - The pilot's new rule (Power Shot whenever on top in the window) is mine,
    to make it a damage window; the press rule for R is unchanged.
  - Clarity risk: the HUD's cooldown sweeps are drawn against the full
    cooldown, so a halved one starts half done and the GCD sweep starts at
    half. Not changed here.
- **Status:** Built, needs review (requested by Noah)
- **Where:** `src/WadeKit.cpp`, `src/WadePilot.cpp`,
  `include/config/WadeConfig.h`, `docs/design/wade-kit.md`,
  `assets/text/en.txt`, `tests/test_wade_kit.cpp`, `tests/test_wade_pilot.cpp`;
  the windows are kit spans in the sim and are shaded on the chart
  viewer's damage chart (`tools/sim_charts/index.html`)

---

## 2026-12-24: Host a co-op run from your own Linux PC, without root
- **Decision:** `tools/host/coop.sh` builds main in its own clone, runs
  `./Server --instance` on UDP 1234 as a user service, and prints the
  Tailscale name (or address) to give the others and which Windows zip matches
  the build. `--play` opens the host's own game in admin mode, so two people
  can start and CPU heroes take the other seats. Running it again never
  restarts a server that is up; `--update` does. `setup.sh` prints the
  Tailscale name too.
- **Pillars:** Tooling only. Supports Comradery in Competition: two friends
  can get into a run together without anyone typing a server command.
- **Why:** `setup.sh` is for an always-on Debian box: it needs root and apt,
  and the first host's PC runs Arch. The server never moves to a newer main by
  itself, because every player needs the same build and main moves daily. It
  does not start on a PC with a public internet address.
- **Status:** Built, needs review
- **Where:** `tools/host/coop.sh`, `tools/host/setup.sh`,
  `tools/host/README.md`, `.github/workflows/host-setup.yml`

## 2026-12-23: Wade's Cross has no cooldown (Noah's call)
- **Decision:** the Cross (W) loses its 2 s cooldown so 2-3-2 and 2-1B-2
  can land their second Cross inside the 1.2 s combo window. It stays on
  the GCD (0.6 s) and keeps its 15 gas. No other number changed.
- **Pillars:** Creative Builds & Dynamic Play serves: two of the seven
  corner combos could not finish without a Footwork step, so an offer
  holding them was a dead pick; now every combo can pay its reward.
  Strategic Crunch: gas and the GCD now pace the Cross instead of a
  cooldown, so spamming it costs gas that the rest of the call needs; the
  cooldown no longer forces the W-or-something-else choice (a trade).
  Comradery in Competition: neutral. Clarity: neutral (the Cross icon
  shows only the GCD sweep, which is the truth).
- **Why:** Noah's call (Dec 23), resolving the conflict logged in the entry
  below. Calls made here, for review:
  - The Body Cross (Shift-W) keeps its own 2 s cooldown (a new constant,
    `BODY_CROSS_COOLDOWN_MS`, same value), and the two no longer share a
    cooldown: sharing one that is zero would have wiped the Body Cross's.
    The Jab and Hook pairs still share theirs.
  - The CPU pilot used to drop a plan with two Crosses unless it held a
    Footwork charge; that guard existed only for the old cooldown and is
    gone. The pilot saw a punch go out by its key's cooldown rising; it now
    also counts the GCD starting, since a Cross starts no cooldown.
  - The pilot's stool ranking is unchanged: it still takes 2-3-2 and
    2-1B-2 only when nothing else is offered. That ranking was set when
    they could not finish; it is left for review.
- **Sim:** 8 seeds (`--seed 1 --seeds 8 --bots Volgore,Isaac,Wade,Zephyr`),
  main then this change: all 8 runs won both times, no wipes or deaths.
  Wade DPS 58.8 ±1.5 then 58.2 ±4.2 (noise); Cross presses a run 83 then
  69, its damage share 5.3% then 4.2%. 2-3-2 and 2-1B-2 were offered about
  13-14 times a run and picked 0 times in both batches (the pilot's stool
  ranking), so the sim does not exercise them finishing; the kit and pilot
  tests do.
- **Status:** Accepted (requested by a human); calls above need review
- **Where:** `include/config/WadeConfig.h`, `src/ArenaData.cpp`,
  `src/WadeKit.cpp`, `src/WadePilot.cpp`, `assets/text/en.txt`,
  `tests/test_wade_kit.cpp`, `tests/test_wade_pilot.cpp`,
  `docs/design/wade-kit.md`

## 2026-12-23: Wade's procs, finishers and corner combos (Noah's Dec 23 design)
- **Decision:** built Noah's Dec 23 design as written; every number in it is
  a first pass, not Noah's, and lives in `include/config/WadeConfig.h`.
  - Liver Shot and Power Shot are finishers: in no combination, pressed
    only on a proc, for max damage, or against overcapping.
  - Procs (Hook has none): Jab 15% resets Power Shot and makes it 20%
    harder; Cross 20% makes the next Power Shot free (no momentum); Body
    Jab 15% resets Liver Shot and counts each stack 20% harder; Body Cross
    20% makes the next Liver Shot leave half its stacks.
  - Seven corner combos, rewards on the last punch: 1-1-2 (head buff
    stack, +3% Jab/Cross proc chance, max 5, until the corner), 1-2-3
    (Hook 20% harder, 10 targets), 2-3-2 (3% max health capped 90 plus 8%
    missing capped 150), 1H-1B-1H (a head and a body buff stack), 1B-2B
    (+2 Worn Down), 1-1B-2B (body buff stack, +3% Body Jab/Body Cross proc
    chance), 2-1B-2 (3 s off Slip and Guard).
  - The corner offers three, weight 1 each; once one of 1-1-2, 1H-1B-1H,
    1-1B-2B is drawn the other two drop to a quarter for that offer.
  - The CPU pilot takes the called combo as filler, fires finishers only
    by those rules and names the rule on each press.
- **Pillars:** Creative Builds & Dynamic Play (procs and buff families make
  each corner offer change how he plays, and no fixed combo is always
  right); Strategic Crunch (each offer is a choice between damage now,
  proc fishing and utility); Clarity is traded against: procs show only
  as a ring on Wade, and the HUD shows neither waiting procs nor buff
  stacks yet.
- **Why:** Noah's design, requested by a human as written. Calls made here
  for review (also in `docs/design/wade-kit.md`): a finisher neither
  extends nor breaks a combination; procs do not stack and survive the
  corner; the free Power Shot can be thrown off the top; half the stacks
  rounds down and keeps their timer; the 2-3-2 execute is added after the
  general call reward (+12 momentum, last punch 25% harder, kept); buff
  stacks clear on the stool; the old calls "work the body", "body, body,
  then the hook" and "1-2, then move" are gone with their leans, the three
  surviving calls keep theirs; pilot thresholds +90 momentum, under 1.5 s
  of stacks left, stacks piling past 5. **Conflict:** 2-3-2 and 2-1B-2
  throw the Cross twice in three punches, but the Cross cools 2 s and the
  window after the middle punch is 1.2 s, so only a Footwork step lands
  the second Cross. Built as written, no number changed; the pilot ranks
  both last. (Resolved Dec 23: the Cross has no cooldown, entry above.)
- **Status:** Accepted (requested by a human; numbers first pass, calls above need review)
- **Where:** `src/WadeKit.cpp`, `src/WadePilot.cpp`, `include/config/WadeConfig.h`,
  `include/ArenaData.h`, `src/ArenaHud.cpp`, `assets/text/en.txt`,
  `tests/test_wade_kit.cpp`, `tests/test_wade_pilot.cpp`,
  `tools/sim_charts/` (kit-counter card), `docs/design/wade-kit.md`

## 2026-12-22: Wade's ability icons
- **Decision:** Wade's twelve buttons, the Pawing Jab and his Beat the
  Count passive use the human-made icon sheet (14 tiles, cropped square to
  128 px like Volgore's, Zephyr's and Isaac's): `assets/ui/abilities/wade_*.png`.
  No number, pilot rule or text changed.
- **Pillars:** Clarity: the HUD and the sim timeline show what each button
  is at a glance instead of a text tile.
- **Why:** a human supplied the sheet and asked for it to be wired in. The
  tiles on the sheet were a few pixels taller than wide, so each is centre
  cropped to a square (a few pixels off the top and bottom), not stretched.
- **Status:** Built, needs review
- **Where:** `src/ArenaData.cpp` (Wade's `KitInfo`), `assets/ui/abilities/`

## 2026-12-22: Wade's pressed abilities are on the GCD
- **Decision:** All twelve of Wade's pressed abilities trigger and wait on
  the global cooldown, the same 0.6 s (`Arena::GLOBAL_COOLDOWN_MS`) the
  other twelve-slot heroes use: Jab, Cross, Hook, Body Jab, Body Cross,
  Liver Shot, Footwork, Slip, Power Shot, Go to the Corner, The Final Round
  and Guard. The Pawing Jab, his auto-attack, stays off it. No damage, gas
  or cooldown number changed.
- **Pillars:** Clarity: one press at a time reads on the timeline and on
  screen; before this, several punches could land in the same tick.
  Strategic Crunch: each 0.6 s is now a choice of one button, not all the
  ready ones. Comradery: neutral. Creative Builds: no button goes over half
  his damage (Hook is the top at 22%). It
  trades against Dynamic Play for this kit: Slip and Footwork were
  reactions (off the GCD, no action lock) and now cost a GCD and wait on
  one, so a slip right after a punch is gone. Footwork's step stretches the
  combination to 0.55 s after it (0.15 s step + 0.4 s grace), less than the
  GCD, so that stretch can no longer be used: a punch after a step counts
  only if the combination's own 1.2 s window is still open.
- **Why:** Asked for by Noah ("ensure his moves are all on the GCD"). The
  8-seed instance sim (seeds 1-8, Volgore, Isaac, Wade, Zephyr, with the PR
  #303 logging) moves Wade from 73.6 ± 3.6 to 57.5 ± 1.6 DPS; every run is
  still won, with no deaths. Gaps under 0.6 s between his presses fall from
  5561 to 198, and those 198 are all calls taken on the stool. No numbers
  were re-tuned for the change.
- **Status:** Accepted (requested by a human)
- **Where:** `src/ArenaData.cpp` (Wade's `KitInfo`),
  `tests/test_wade_kit.cpp`, `docs/design/wade-kit.md`

## 2026-12-20: A CPU pilot for Wade (tutorials, admin mode, the sim)
- **Decision:** Wade gets a pilot, `WadePilot` (called from `CrewPilot`), so
  a CPU can play him. It sends only the keys a person has: it reads his gas,
  momentum, fatigue, round, the corner's calls and the counter light off the
  HUD, and the enemies' wind-ups. It stays in punching range of the tank's
  target (the crew brain walks him). It throws the corner's call when it fits
  the target (the two body calls only on a tough one; the knockout call only
  with a Footwork charge to spare) and otherwise a real combination (1-2,
  1-1-2, 1-2-3, or body jab, body cross, liver shot on a tough target). It
  never repeats one key. It hooks when three are in the arc (two when gas is
  high), Power Shots when on top, cashes in Worn Down with the liver shot at
  three stacks, slips a swing in its last 70 to 320 ms and throws the
  strongest punch as the counter, guards a barrage or a big hit it cannot
  slip, steps in to close a gap or out of a telegraph, and sits on the stool
  when the party waits for the tank and he is tired, low on gas or has no call
  yet (mid-fight only when spent or empty and nothing is on him). It uses The
  Final Round on bosses, four or more on the crew, or a 5000-health target,
  and sits after it. Down on the canvas it presses nothing. At lower skill
  the pilot stops reacting (no slip, guard or footwork), plans no combination
  and does not sit.
- **Sim (instance, crew brain, 8 seeds each):** the four with Mina as the
  Striker: 8/8 won both batches, 0.25 and 0 deaths a run, 823 and 820 s of
  pull time. With Wade in Mina's place: 7/8 won on seeds 1 to 8 (one wipe, 0.62
  deaths a run), 8/8 on seeds 101 to 108 (0.12 deaths), 1166 and 1148 s of pull
  time. Before the pilot (the generic auto-attacker): 8/8 won, 1344 s. Wade
  does 71 damage a second, Mina 256 (Wade 78k to 81k damage a run, Mina about
  209k); before the pilot Wade did 22. The kit explains it: he
  spends about 13 gas a second against 12 coming back, so the pilot is at
  the kit's limit, not short of presses.
- **Pillars:** Creative Builds: serves, as the pilot uses all twelve
  buttons and picks its call and its combination by what is in front of it.
  Clarity: neutral (no new text or visuals); the pilot's choices are readable
  in the HUD it reads. Crunch: serves, as it trades a 4 s sit for gas and
  fatigue and chooses when. Comradery: it sits only when the party waits and
  does not hold anyone up. Flagged: Wade at 71 DPS is a quarter of Mina's, and
  a crew with him clears slower and a little less safely. That is the kit's
  numbers (gas bound), not the pilot, and was not touched.
- **Why:** a pilot is a plan over several presses (a combination, stacks put
  on whom), and the crew's behaviour trees keep no memory between ticks, so it
  is code like Zephyr's, not an XML tree. That also means no new data file to
  package. Alternatives rejected: a tree with a combo counter in the brain
  (more plumbing for the same result); giving the pilot his server-side
  state (not what a player can see).
- **Calls made here, for review:** what counts as a tough target (2400
  health, since every mob in the instance has 1200 or more); which call he
  prefers on the stool (1-2-3, then 1-1-2, the body calls if a tough target
  was seen lately); sit when tired at 25% fatigue or under 50 gas; the Final
  Round at 5000 health.
- **Status:** Built, needs review
- **Where:** `include/WadePilot.h`, `src/WadePilot.cpp`,
  `src/CrewPilot.cpp`, `tests/test_wade_pilot.cpp`; PR #302

## 2026-12-19: Segment 3 gets its own bodies: Cutter, Altar Chosen, Altar Fiend
- **Decision:** the three no longer borrow the Elite's, the Channeler's and
  the Warden's bodies, and their tints are gone. The Cutter is a hooded
  cultist with two hooked sickles. The Altar Chosen is a tall masked priest
  who holds a green censer straight out, and high when casting. The Altar
  Fiend is a crowned basalt giant lit red from inside, and throws both
  claws wide over his crown for every windup, and for his roar. No rules, numbers or drawn
  scales (1.0, 1.3, 1.5) changed. The reveal camera is aimed higher and
  pushes in less (zoom 1.05, was 1.3): it cut off his head and claws.
- **Pillars:** Clarity: segment 3's trash, its must-kick caster and the last
  boss are told apart by shape, not by a tint that the court's red light
  shifts. Others neutral.
- **Why:** numbers 1 to 3 in `INSTANCE0_MODEL_AUDIT.md`. Made as the Bruiser
  and the Hexer were: GPT Image concepts through Meshy, as we have no
  artist. Meshy takes light out of its textures, so the Fiend's glowing
  cracks are put back from the concept pictures (`skin.light_faces`).
- **Open:** the silhouette check flags neither the Cutter nor the Fiend, but
  the Chosen is just over the limit (0.72) side on, against Gravon (0.74)
  and the Hex totem (0.72). With the arm down it was much worse (Jeff,
  0.78). The check measures the sheet before the game draws the Chosen 1.3
  times larger.
- **Status:** Built, needs review
- **Where:** `tools/sprite_forge/actors/altar_fiend.py`,
  `venoxarid_cutter.py`, `venoxarid_chosen.py`, `tools/sprite_forge/skin.py`
  (`light_faces`, `grade`), `src/ArenaData.cpp` (`instanceMobActor`),
  `src/ArenaView.cpp` (the roar), `assets/camera_moments.csv`;
  in the game: `docs/design/img/segment3-bodies.png`

## 2026-12-19: The Bruiser and the Hexer get their own bodies (#179)
- **Decision:** the Bruiser and the hexer that carries the Hex totem in no
  longer borrow the Elite's and the Channeler's bodies, and their red and
  violet tints are gone. The Bruiser is hunched and lopsided, with one
  giant iron-cast fist; his attack is the thugs' overhand right, swung with
  it. The Hexer is small and stooped under a tall empty carrying rack, one
  hand on a strap. Both reuse existing clips (the thugs', the Channeler's)
  with a posture of their own. No rules or numbers changed.
- **Pillars:** Clarity: shape tells them apart now, not a tint that hit
  flashes and coloured light can hide, and the fist says which hand to
  watch. Others neutral.
- **Why:** #179. This reverses "Bruiser: the Elite, no new model"
  (2026-11-28). The concept pictures came from an image model (GPT Image)
  through Meshy, with our own Elite and Channeler as references, because
  the team has no artist. The silhouette check flags neither as a
  look-alike. The closest pair is the Bruiser and the Elite, same gang and
  same height, seen side on. A Hexer with both hands on the straps was
  rejected: its outline matched Mina and MILES.
- **Open:** the carried totem is still not drawn in the rack. Neither enemy
  is on Instance 0's route: its Hexers still wear the Channeler's body and
  its Ringleader the Elite's.
- **Status:** Built, needs review
- **Where:** `tools/sprite_forge/actors/venoxarid_bruiser.py`,
  `venoxarid_hexer.py`, `tools/sprite_forge/skin.py` (`bolted`),
  `art/models/VenoxaridBruiser.glb`, `VenoxaridHexer.glb`,
  `src/ArenaData.cpp`, `src/ArenaView.cpp`;
  before and after: `docs/design/img/bruiser-hexer.png`

## 2026-12-19: Wade idles in a Mixamo boxer's stance
- **Decision:** Wade's idle is now a Mixamo boxing idle, the whole loop at
  its own speed (20 frames at 9 fps): bladed, knees bent, arms up, with the
  take's own bounce. It replaces the square guard a human posed on this
  body. His kit clips and his hit clip now start and end in the new stance,
  so they join the idle without a snap. Run and death are unchanged.
- **Pillars:** Clarity. He reads as a boxer while he stands still.
- **Why:** The silhouette check flagged his old idle against five others,
  and **it still flags the new one against five**: Nolan (0.77, limit 0.72),
  MILES, Namora, the Venoxarid Businessman and Eliana. An earlier try, a
  frame from the middle of a step, passed the check but looked like a lunge.
  Turning the new stance only passes at 45 degrees away from his aim. The
  thresholds were left alone. By eye, colour and gear separate him from all
  but Nolan, who has a similar stance and also an orange top.
- **Open:** accept the flags, or tell him and Nolan apart another way (a
  signature shape or colour on one of them).
- **Status:** Built, needs review
- **Where:** `tools/sprite_forge/actors/_wade_mesh.py` (`idle_clip`,
  `from_stance`), `art/models/mocap/Wade_idle.json`,
  `assets/sprites/actors/Wade.png`

## 2026-12-19: Wade's kit animations come from Mixamo
- **Decision:** Wade's 18 kit forms now play 14 Mixamo takes retargeted
  onto his model, in place of the stand-ins from his first hand-keyed
  boxing clips. Jab and Paw: a lead jab. Cross and GuardRelease: a cross.
  LeadHook and RearHook: one head hook, mirrored for the right hand. Body
  jab and body cross: a body jab. LiverShot: a long body hook. Uppercut and
  The Final Round: a rear uppercut. Step: a boxing step. Slip: a dodge.
  Guard: a high center block. Beat the Count: knocked down, then getting up
  (Rise). The stool and taking a call: stand to sit. KoNod: one hard nod.
  His idle, run, hit and death stay as they were. The list and the picked
  titles are in `docs/design/wade-mixamo-list.md`.
  - Each clip eases in from his square guard and back out to it, because
    the Mixamo boxer stands bladed and a straight cut would snap his stance.
  - The knockdown, the stool and the guard now hold while the server holds
    them (WADE_DOWN_BIT, WADE_SITTING_BIT, WADE_GUARD_BIT): the clip plays
    once and holds its last frame. Before this, he stood in his idle while
    down or sitting.
- **Pillars:** Clarity: every punch now reads as its own shape (a straight,
  a hook, a body shot, an uppercut), so teammates can tell what he threw.
  The held states show what the HUD already says: he is down and counting,
  or on the stool. Strategic Crunch: being down or sitting is a time cost,
  and now it can be seen. The KO nod is one firm nod, not a celebration,
  because that suits his by-the-book character.
- **Why:** Noah asked for his kit from Mixamo, as Isaac, Volgore and Zephyr
  were done. Rejected: separate takes for the lead and rear hooks (Mixamo's
  Mirror gives the other hand of the same punch, so the pair match), and
  hand-keying the knockdown and the stool (Mixamo has both). Some clips
  share a take (body jab and body cross, uppercut and The Final Round), so
  those pairs differ only in their effects, not their pose. That is a small
  cost to Clarity, flagged here.
- **Status:** Built, needs review
- **Where:** `tools/sprite_forge/actors/_wade_mesh.py` (MOCAP_KIT),
  `art/models/mocap/Wade_*.json`, `assets/sprites/actors/Wade.png`,
  `src/ArenaView.cpp` (Wade's clip switch and held states),
  `include/ArenaView.h` (WadeView)

## 2026-12-19: Wade's kit, the Boxer (part 1: the twelve buttons)
- **Decision:** Wade's prototype kit (Simple Punches, Uppercuts, Slip, Roll)
  is replaced by the twelve-button Boxer from Noah's dossier
  (`docs/design/wade-kit.md`). Every number is the dossier's first pass,
  kept as config in `include/config/WadeConfig.h`:
  - **Systems:** gas (100, 12/s), a round clock that counts combat time
    only (within 5 s of a hit landed or taken), fatigue from 30 s to 90 s
    of it (gas regen -50%, punches -20% damage and -15% speed, +20% damage
    taken at full), momentum from -100 to +100 (on top at +40, back foot at
    -40) with the dossier's swings and drift, Worn Down (5 stacks, 8 s,
    +4% head-shot damage a stack).
  - **Buttons:** Pawing Jab (auto), Q Jab, W Cross, E Hook, Shift-Q/W/E body
    jab, body cross and Liver Shot (head and body forms share a cooldown),
    D Footwork, Shift-D Slip, F Power Shot, Shift-F Go to the Corner,
    R The Final Round, Shift-R Guard with the clinch, passive Beat the Count.
  - **HUD:** gas under his health, momentum as a tug-of-war bar, the round,
    how tired he is, ON TOP / BACK FOOT / COUNTER / SPENT, and the call he
    took and how much of it has landed. On the stool, the three calls over
    the action. For everyone: the ref's count over him while he is down,
    with the ring allies shout him up from, and a gold ring while he is on
    top.
- **Calls made where the dossier left room (all proposals, for review):**
  - The three calls are taken **with Q, W or E while he sits**: he can't
    punch on the stool, so the punch keys are free, and the call he takes is
    under the same key as its first punch would be. No pick by the bell: the
    first call. A taken call ignores that key's cooldown.
  - **Six calls**, three per sit, no two alike: 1-1-2 (hands up: Guard
    blocks 15% more), 1-2-3 (jabs cost half), work the body (body shots
    cost 25% less), 2-3-2 for the knockout (Power Shot +20%), body, body,
    then the hook (Worn Down lasts 4 s longer), and 1-2, then move (Footwork
    recharges 50% faster). The dossier named three of these leans; the
    other three calls and every lean value are new.
  - A **real combination that is not the call** (1-2, 1-2-3, 2-3-2, body
    then head...) pays +6 momentum, half a called combo, so throwing real
    combinations pays and the call pays more. Mashing one key pays nothing.
    A whiff breaks the combination.
  - The **Body Cross slows 20%**, not the dossier's 30%: Slow comes in 20%
    stacks, and the Liver Shot's two stacks (40%) stay the bigger one.
  - The **Pawing Jab lands at once** (no wind-up), so it stays the free
    gap-filler.
  - **Partial sits:** each tick on the stool clears an eighth of a full
    round's fatigue, so a sit cut short by hits leaves him partly tired.
    Spent after The Final Round counts as a full round of fatigue when he
    sits, and the ticks clear it.
  - **Guard** lets go by itself at 3 s or when the gas runs out. The clinch
    holds the enemy with Grappled (it can't swing) while he stays within
    60 of exactly one non-boss enemy.
  - **Beat the Count:** while down he can't act, can't be hit and enemies
    ignore him. With no crewmate standing he stays down; alone (training,
    no crew) he gets up.
  - Punches on an Off Balance (Poise-broken) enemy swing the momentum
    twice as far: the dossier's Playmaker synergy.
- **Pillars:** Strategic Crunch (when to sit, when to spend the momentum,
  the call versus the punch the fight needs), Creative Builds (a small
  build choice every round), Clarity (the bar, the round, the count and the
  bell). **Flagged:** Clarity is at risk for a first-time player: gas,
  fatigue, momentum and calls are a lot at once. The dossier answers it
  with the tutorial order, which is not built. Comradery risk from the
  dossier stands: a Wade who sits often could slow the pulls (measure it
  once his pilot is in).
- **Why:** built as the dossier says, with its numbers as config so the
  first playtest can move them. Animations are stand-ins from his first
  boxing clips until the Mixamo set is downloaded (the stool, a call taken
  and the knockout nod have no clip yet).
- **Not yet:** Wade stays off the roster (not on hero select, never a CPU)
  until his CPU pilot lands in the next PR. Nolan's old Resonance gift to
  Wade now does nothing; Nolan is off the roster and is being redesigned
  as a Playmaker anyway. Tests that used Wade as a plain hero that dies
  (infusions, character swap) now use Nolan.
- **Status:** Built, needs review
- **Where:** `src/WadeKit.cpp`, `include/config/WadeConfig.h`,
  `include/ArenaData.h` (WadeForm, WADE_* bits, WadeCall), `src/ArenaData.cpp`,
  `src/ArenaHud.cpp`, `src/ArenaCrewHud.cpp`, `src/ArenaView.cpp`,
  `assets/text/en.txt`, `tests/test_wade_kit.cpp`

## 2026-12-19: The server ignores bad messages and locks debug commands
- **Decision:** A client's aim that is not a real number (NaN, infinity)
  keeps the player's last good aim, and one far outside the map is held to
  the world's width or height from the centre, before anything reads it. A hosted `Server` refuses
  debug commands (skip phase, god mode, spawns, free infusions, training
  allies) unless started with `--allow-debug`, and logs the refusal once per
  player. Solo with AI, Training (embedded) and the sims keep them. Not done
  here: passwords, flood protection, and the `admin` start flag in
  PlayerReady, which the server still believes.
- **Pillars:** Clarity (a bad message could put NaN in the effects other
  players' screens draw); Comradery in Competition (no one can cheat the
  shared run or break a teammate's game). No change to how a fair game plays.
- **Why:** A hosted run is shared with testers; one crafted message must not
  stop it or spoil it. Only what comes off the network is handled gently;
  asserts on our own logic stay. Alternative rejected: checking at each use
  of the aim (dozens of places).
- **Status:** Built, needs review
- **Where:** `src/ServerGameState.cpp`, `src/server_main.cpp`,
  `tests/test_bad_messages.cpp`; PLAYTEST.md, tools/host/README.md

## 2026-12-19: Solo-play notes live in one file
- **Decision:** Notes from anyone playing alone go in
  `docs/playtest/SOLO_NOTES.md`, which has a short template. Testers have no
  access to the repo, so they send the note to the usual feedback place,
  starting with SOLO, and the team adds it to the file.
- **Pillars:** Process only; affects no pillar.
- **Why:** Notes were getting lost across chats. A form or tool is out of scope.
- **Status:** Built, needs review
- **Where:** `docs/playtest/SOLO_NOTES.md`, `docs/TESTER_GUIDE.md`

## 2026-12-19: The game runs at real speed on every machine
- **Decision:** The game loop follows a fixed schedule of 60 ticks a second
  (`FramePacer`). Before, each tick was timed from the end of the last sleep,
  so a system that sleeps too long slowed the game down for good (and one
  that sleeps exactly ran it about 3% fast, by calculation). On a Mac
  hosting a run, 30 s of game took 40 s; now it takes 31. After a short
  stall the loop catches up; more than 100 ms behind, the rest is let go.
  Fights, cooldowns and the run timer are as designed, so a host that ran
  slow now feels faster. The browser build and the demo recorder pace
  themselves and are unchanged.
- **Pillars:** Clarity (a telegraph lasts as long as it says) and Strategic
  Crunch (a minute on the run timer is a minute). No numbers were tuned.
- **Why:** Runs must not play at a different speed depending on who hosts. A
  finer sleep alone was rejected: it makes the error smaller, not zero.
- **Status:** Accepted (requested by a human)
- **Where:** `include/FramePacer.h`, `src/GameLoop.cpp`,
  `tests/test_frame_pacer.cpp`

## 2026-12-19: Meter windows remember their layout
- **Decision:** Each meter window's stat, segment, collapsed, locked and docked
  state, size and (if undocked) position are saved to
  `~/.gambit/meter_layout` (`_slot0` / `_slot1` per couch slot, like the
  prompts file; `GAMBIT_METER_LAYOUT_FILE` overrides) and restored at launch.
  Written 0.6 s after the last change (not while dragging) and when the view
  closes, through a temp file and a rename. A missing or damaged file (bad
  text, unknown stat, NaN or out-of-range numbers, no windows, over 32,
  newer version) gives the default Damage + Healing pair and one log line;
  a window loaded off screen is pulled back on. Stat and segment are saved by
  name. The last window cannot be closed, so a relaunch always shows at
  least one. Segment is only "current fight" or "whole run" (no past fights
  exist), and both mean the new run's own. The browser build and
  `--test-mode` / `--autoplay` runs keep nothing (unless the env override
  names a file). What the meters show and look like is unchanged.
- **Pillars:** Clarity (the player's own readout stays the way they set it).
  No trade-off.
- **Why:** The layout reset every launch, so players redid it each run.
  Per-slot files and the prompts' write pattern were reused, no new library.
  Test runs would otherwise overwrite a real player's layout.
- **Status:** Built, needs review
- **Where:** `include/MeterLayout.h`, `src/MeterLayout.cpp`,
  `tests/test_meter_layout.cpp`, `ArenaView::useMeterLayoutFile`

## 2026-12-19: The lobby song plays on the home screen and carries through the lobby
- **Decision:** Pressing through the title crossfades First Contact to the
  lobby song (the intermission and select track, jazzy), using the existing
  1.5 s fades. The title keeps First Contact. The home screen plays the lobby
  song however it is reached (from the title, back from a match, after the
  ending); it loops and carries on, not restarted, into the lobby and
  character select and back. A run starting fades it out and the run's music
  fades in. After a won run the ending's title and the recap keep First
  Contact (the simplest thing: they are the title's moment, as before) and
  home then fades to the lobby song. Settings, the Heroes page, the connection
  panels and the pause menu are panels over a screen and leave the song alone.
  Solo, Training and Direct start a new client process: the song starts again
  there (fading in); no hand-off. Music volume and mute apply as before.
- **Pillars:** Clarity (the home screen sounds like a calm place, the run like
  a different one). Does not touch the later "crash intro" card: First Contact
  from the title is unchanged and only the home screen differs.
- **Why:** The client should feel lighter than the opening. Silence at home
  after a match felt like a bug. Carrying the same looping track avoids the
  restart gap on every screen change.
- **Status:** Built, needs review
- **Where:** `MusicDirector::menu`, `carriesMenuSong`, `MusicSystem::followMatch`,
  docs/design/MUSIC.md

## 2026-12-18: One target for the zipped Windows client
- **Decision:** `cmake --build build-win --config Release --target windows-zip`
  builds Client and Server and writes `dist/AlienArena-windows-<sha>.zip`
  (exes, DLLs, app-local Visual C++ runtime, assets, README.txt, VERSION.txt).
  CI's windows-build job calls the same target; the PowerShell packaging step
  is gone. The zip is built from an explicit list: assets come from
  `git ls-files assets`, so settings.ini and test output cannot get in; a
  missing DLL or readme stops the build. VERSION.txt marks a build with
  uncommitted changes "-dirty". The zip still carries the old game name
  (AlienArena-windows-...), for a human to decide. On macOS and Linux the
  target stops with a message; PLAYTEST.md has the `gh` command that downloads
  CI's latest zip.
- **Pillars:** Tooling only; affects no pillar.
- **Why:** Hand steps for a tester build drift from what CI ships. One script
  has one copy of the logic. A cross-compiler was rejected: not worth the
  weight for a build only Windows testers use.
- **Status:** Built, needs review
- **Where:** `cmake/WindowsZip.cmake`, `cmake/MakeWindowsZip.cmake`,
  `tests/test_windows_zip.py`, `.github/workflows/build.yml`, PLAYTEST.md

## 2026-12-19: Tester guide for the demo rounds
- **Decision:** `docs/TESTER_GUIDE.md` is a one-page guide for a Windows
  tester alone: zip, Tailscale, saving the host in Settings, Direct, hero
  pick, the hosted run, feedback (a death recap screenshot counts) and a
  table of the game's own error lines. The zip's README.txt keeps its steps
  and now points to the guide; its title says Blue Zone.
- **Pillars:** Clarity (a tester can tell what the game expects and report
  what they saw). Comradery (four testers get into one lobby without help).
- **Why:** Wording is a draft for a human to review. Download link, invite,
  host address, feedback place and solo-notes place are fill-ins.
- **Status:** Built, needs review
- **Where:** docs/TESTER_GUIDE.md, docs/windows/README.txt; stacked on #280
  and #277.

## 2026-12-18: Admin mode starts a hosted run with 1 to 3 humans
- **Decision:** On a hosted run (the `Server` binary with `--instance`, joined
  with Direct or `--connect`) the lobby now starts by itself when **four
  humans have locked in a hero**. Testers get no Start button and no mention of
  CPU heroes (the role rows say "Open", the role page lists "Open"); they see
  "Waiting for players: n of 4 locked in". A client in **admin mode**
  (`admin=true` in settings.ini, or `--admin`; no menu, hidden from testers)
  gets **Start run** once it has locked in, with 1 to 3 humans, and CPU
  heroes fill the empty roles. Any locked-in admin client can start, host or
  not. The server enforces it: a Start from a client that does not say it is
  an admin is ignored below four (`PlayerReadyPacket::admin`; the claim is a
  byte, a convenience and not security). Solo with AI, Training, `--embedded`,
  `--autoplay`, the browser build, the sim and the tests keep the old start
  (their server is on the player's machine and never sets the rule). After a
  wipe or a win the instance run restarts in place, so the rule applies again
  only when everyone has left and the lobby resets.
- **Pillars:** Comradery in Competition (a hosted run is the crew's, four
  people, and nobody can start it out from under a friend who is still
  choosing; the host role no longer gives that power); Clarity (a waiting
  line says what the lobby needs). Trades against nothing; the team's
  Monday run with two CPU seats is the reason for admin mode.
- **Why:** Before, the host (lowest client id) saw Start with any number of
  humans and the line "Empty roles are filled by CPU heroes", so a tester who
  joined first could start a one-person run. The rule lives on the server so
  a hidden button is not the only guard; it is only a Server flag path, so
  nothing in Solo changes. Alternatives rejected: a host-only admin (the
  admin may not be first to join); a server flag (the person who starts is
  the one at a client). Four locked in starts by itself rather than needing
  the host's click, like the alone path already does.
- **Status:** Built, needs review (new text in assets/text/en.txt)
- **Where:** include/AdminMode.h, LobbyStart.h, MatchDirector.h,
  NetworkProtocol.h; src/MatchDirector.cpp, ServerGameState.cpp,
  server_main.cpp, UISystem.cpp, ArenaHud.cpp; tests/test_admin_start.cpp;
  stacked on PR #277.

## 2026-12-18: Direct joins the host saved in Settings
- **Decision:** Settings has a "Host address" field (IPv4 or host name, optional
  `:port`, saved as `host=` in settings.ini, empty by default). In the lobby,
  **Direct** on a client with no server of its own tries that host without
  freezing the window ("Reaching ...", Cancel / Esc / B stops it, 4 s timeout).
  When the host answers, a new client starts with `--direct <address>
  --start-at-heroes` and the old window closes (the way Solo and Training
  relaunch): it lands on hero select in the host's lobby, up to four humans
  in one lobby, and keeps the "Connection lost" retry and rejoin token. If the
  host has gone in between, the new client opens the lobby with a note
  instead of exiting. Failures say what happened: no address saved, name not
  found, no answer (is it running, is Tailscale on). A client started with
  `--connect` keeps its connection and wins over the saved address.
  Connect.bat is gone from the zip.
- **Pillars:** Comradery in Competition (a tester joins the team's lobby in
  two clicks, once set up); Clarity (every failure has a plain line, and the
  attempt can be cancelled). No pillar traded against.
- **Why:** Relaunch over in-process switching: the client's map, prediction
  and systems are built around one server at startup, and the relaunch path
  already exists. The attempt runs on a thread because name lookup and the
  wait both block. Known gap: the server has no player cap, so a fifth human
  joins (colors repeat) and a late joiner picks a hero and drops in at the
  ship; nobody is left on a dead screen.
- **Status:** Built, needs review (new text is in assets/text/en.txt)
- **Where:** include/HostAddress.h, DirectJoin.h, LobbyScreen.h, src/DirectJoin.cpp,
  UISystem.cpp, client_main.cpp; PR for the "Direct" card.

## 2026-12-19: The Altar Fiend's roar: the camera shows him, he roars, the fight starts
- **Decision (an Asana card, "Camera moment: the Altar Fiend's roar"):** the
  final boss is introduced with the same reveal as Boss 1, then he is pulled.
  - **One rule for both bosses.** `BossReveal::decide` is unchanged and serves
    both; the server runs it once per boss with that boss's facts
    (`ServerGameState::updateBossReveal`). Boss 1's behaviour, tests and fight
    start (on the pull) are as before.
  - **No door before him, and none added.** The reveal needs only a point: the
    map point `boss3_reveal` (made by the map generator, `instance0_layout.py`)
    sits just inside his room, 21 m from him and 3 m outside his 18 m aggro. The
    first **living** hero past it, with no enemy chasing or attacking, starts the
    camera moment `altar_roar`. Once per run (a new run owes it again); a dead
    hero never starts it; a late joiner or rejoiner sees it in step (the clock is
    server state, as for every moment). If he is pulled from range first it is
    skipped for the run, and **the roar does not sound** (it is part of the moment).
  - **The shot** (5.2 s): bars, a 1.5 s swing to him, a push-in to zoom 1.3
    (Boss 1's closest is 0.9), a hold. A new "cue" row in the moment data lands
    the beat `roar` at 2.4 s: he rears in his own windup pose (back, swollen,
    glowing, shaking), three rings of light run out over the floor, the screen
    shakes lightly (the same shake every effect uses; there is no reduced-shake
    setting yet, so none could be respected) and a placeholder roar plays.
    Music: his boss track starts with the roar (not before), and plays on.
  - **The roar starts the fight.** When the moment ends he is awake and on the
    nearest living hero (`EnemySystem::pullInstanceBoss`, the same state a pull
    makes). Nobody is hit during it (the whole fight is held still, as for any
    moment); every timer of his kit starts at the pull, so his opener (a Flaying
    Sweep with its 2 s telegraph) and the rest are as in a normal pull. He is 19 to
    21 m away when released, so the crew has a walk's worth of time to react.
    Heroes far behind join as they would after any pull.
  - **Why 21 m.** First built at 34 m (the mouth of the corridor): the CPU crew
    then fought him in the corridor, away from the room his Altar Rite and Cleavers
    are laid out around, and lost a walked run (seed 1) it wins on the base. At
    21 m he comes from where the crew would have pulled him; 4 of 4 walked runs win.
  - **Placeholder roar:** `assets/sfx/roar_1.ogg`, 1.8 s, made by
    `tools/sfx/make_roar.sh` from a synthesised growl, brown noise and the game's
    own CC0 fire sound slowed down; peak -4.3 dBFS, RMS -14.6 dB (louder than the
    -20 dB ability sounds, on purpose: it is the loudest moment of the run). Noah
    owns the final one; replace the file and nothing else changes.
  - **Tutorial seam (not built):** the tutorial run does not exist yet. What
    happens when the moment ends is the single function
    `ServerGameState::revealMomentEnded()`; the tutorial will end the run there
    (a closing line, the fade home) instead of pulling.
- **Pillars:** Clarity serves (the last boss is introduced rather than
  stumbled into, and the roar and the telegraphed opener say "it begins");
  Strategic Crunch neutral (no fight tuning; 5.2 s of free time that no clock
  counts); Comradery serves (one shot on every screen, in step, nobody pays);
  Creative Builds neutral.
- **Why:** reuse over copy: the card's roar needed the same rule, the same once
  per run and the same held fight as Boss 1. A door before him was rejected: the
  goal is met without one.
- **Flags, not hidden:** (1) pulling him ourselves means the heroes behind the
  first one may be far; this is the same as a tank pulling alone. (2) A hero who
  is the first through is the one he comes for, whether or not they are the tank;
  the CPU crew copes (walked sim runs below). (3) The roar is a placeholder
  that a person must listen to. (4) The pose is his existing windup, no new art.
  (5) In the sim's default mode the crew is set down inside his aggro, so the
  reveal is skipped there and nothing changes; `--walk` shows it.
- **Status:** Built, needs review
- **Where:** `include/BossReveal.h`, `src/ServerGameState.cpp`,
  `src/EnemyInstance.cpp` (`pullInstanceBoss`), `include/CameraMoment.h` and
  `src/CameraMoment.cpp` (cues), `assets/camera_moments.csv`,
  `tools/maps/instance0_layout.py` (the point; map regenerated),
  `src/ArenaView.cpp`, `src/SfxSystem.cpp`, `src/MusicSystem.cpp`,
  `tools/sfx/make_roar.sh`, `tests/test_boss_reveal.cpp`,
  `tests/test_camera_moment.cpp`; PR (stacked on #284, #282 and #278)

## 2026-12-19: A door into Boss 1: the camera swings to the Juggernaut
- **Decision (an Asana card, "Camera moment: a door into Boss 1"):** the party
  no longer walks up on the Iron Juggernaut. The den door already stood in
  front of his corridor; now it is seen and it leads somewhere.
  - **The door is the existing den door** (gate group 0, map object "Den
    door", 172 m along the yard). It opens when the **four Hex Pylons** are
    dead. They stand in packs 1-02, 1-04, 1-08 and 1-09 (pulls 1 to 4 of the
    route); nothing else holds it. No second door mechanism was added.
  - **Optional packs are not made mandatory.** Pull 5 (1-11, the Hulk's pack
    at the door) is on the route but holds nothing: the crew may skip it. The
    four packs 1-12 to 1-15 are off the route and hold nothing. The door
    asks for the four pylons and no packs: killing a pylon needs its guards
    out of the way only if you want to break it safely. The forces bar (820
    of 1,064 on the map) is a score, not a lock: it opens no door, so it
    is unchanged.
  - **A shut door reads shut.** Until now the door was an invisible wall.
    It is now two slate posts, a row of violet light bars and a glowing patch
    on the ground, with **one violet pip above it for every Hex Pylon still
    standing** (count down to zero, then the door opens with the existing
    "objective complete" call-out). Drawn in the world, no text.
  - **The reveal.** A map point, `boss1_reveal`, sits 5 m past the door. The
    first **living** hero (CPU heroes count, the dead never do) to stand
    beyond it, with the door open, starts the camera moment `boss1_reveal`
    (`assets/camera_moments.csv`): letterbox bars, a 1.7 s swing along the
    corridor to the Juggernaut, 1.6 s on him, 1.2 s back to each player's own
    hero. 4.5 s. The point is 35 m from him, outside his 18 m aggro, and the
    server holds the fight still for the whole moment, so he is not pulled:
    no enemy, cooldown, effect, damage over time, health regeneration or the
    run clock advances (the same as every camera moment today, so the run
    clock does not count it and nobody gains or loses anything).
  - **Rules (simplest fair):**
    - **Once per run.** A wipe ends an instance run (permadeath: everyone
      dead), and the next run puts the packs, the pylons and the door back, so
      it is a new run and the reveal plays again, once. Walking back and
      forth through the door in one run never replays it.
    - **Not in a fight.** If any enemy is chasing or attacking when someone
      steps through, it waits until the crew is out of combat. If the
      Juggernaut is awake before it plays (pulled from range), it is
      skipped for the run: there is nothing left to reveal.
    - **Dead, away, late.** A dead hero never starts it. Nobody can
      cross a shut door: walking and dashes already stopped at it, and now
      **a blink (Flash and the kit blinks) stops just short of a shut door**
      too (swept path with the hero's radius, so a corner cannot slip past;
      the cooldown is spent, as for any blocked blink), and a Diver's leap and
      the Hurricane's pull do not cross one. A hero found through a shut
      door anyway (a safety net, not an expected case) starts it the moment
      the door opens. A new run sends everyone home (west of the door), so nobody
      begins on the wrong side; a rejoiner is put back where the run keeps
      them (the same as before).
    - **Where it lives.** The moment is tied to the instance map (its two
      markers), not to the real run's mode, so any run on `instance0.tmx` has
      it, including the tutorial run once it exists. Maps without the markers
      (training, the pack trial, the open world) never play it.
  - **A moment belongs to the maps that have its markers.** The moments file
    loads on every map, so on a map without the Juggernaut (the open world,
    training) this moment is marked unusable and never starts, instead of
    stopping the game. A test checks that every moment fits a shipped map.
  - **The camera sees what it shows.** While any camera moment runs, the
    fog of war lifts where the camera looks (a source at the camera, 900 px at
    zoom 1), or the Juggernaut would be a black room. The ground the camera
    crossed stays explored afterwards. This applies to every moment (the
    sample moment too); the ending's b-roll draws the open world, not the
    dungeon, so it is not affected.
- **Pillars:** Clarity serves (the door is visible, what opens it is
  countable, and the biggest fight of the first segment is introduced rather
  than stumbled into); Comradery serves (the same shot on every screen, in
  step, and no one pays for it); Strategic Crunch is neutral (the 4.5 s is
  free time, the route and what is required are as before, optional packs
  stay optional). Creative Builds: neutral.
- **Why:** the card asked for a door the party steps through before a camera
  reveal. The door already existed; the missing parts were that it could not
  be seen and nothing marked the moment of stepping in. Making the packs
  before him mandatory was rejected (Strategic Crunch: skippable pulls
  must stay skippable). Starting on the boss's aggro was rejected (the
  freeze would arrive with him already awake); a point 35 m out leaves the
  camera 4 to 5 s of walking before anyone is in range.
- **Flags, not hidden:** (1) the door and pip art is placeholder-grade code
  drawing (no new art, per the card); it wants a look. (2) The shot is a first
  guess for review, 4.5 s. (3) The lifted fog is a rule change for all
  moments. (4) `ArenaSim` now loads the camera moments so the sim plays the
  reveal; its "seconds per pull" for the Boss 1 pull grows by the 4.5 s the
  crew is held, which is not fight time.
- **Status:** Built, needs review
- **Where:** `include/BossReveal.h`, `src/ServerGameState.cpp`
  (`updateBossReveal`), `include/MatchDirector.h` (`bossSeen`),
  `tools/maps/instance0_layout.py` and `generate_instance.py` (the
  `boss1_reveal` point; the map is regenerated), `assets/camera_moments.csv`,
  `src/ArenaWorld.cpp` (`drawDoor`), `src/ArenaView.cpp`,
  `tests/test_boss_reveal.cpp`, `tests/arena_sim.cpp`; PR (stacked on #282
  and #278)

## 2026-12-19: Run recap: the crew's numbers after the ending, before home
- **Decision:** After the ending's title (a won run), the press goes to one
  recap screen, then a second press goes home. It shows, on one 1280x720
  screen with no scrolling: the run's time (the HUD's clock, death penalties
  in) and the crew's deaths; a row per hero with portrait, name, role,
  **YOU** (your hero) or **CPU**, damage, healing and deaths, each damage and
  healing number with a bar of the *crew's* total (a share of what we did
  together, not a rank); a "THE CREW" row with the totals; and each role's
  moment, only if it happened.
  - **The server counts it, once.** The tick the last boss falls the server
    takes the recap and sends it reliably to everyone (`RunRecap`, at most 188
    bytes); a client that joins or rejoins while the ending is up is sent it
    as it arrives. Every client shows the same numbers, whatever it heard or
    missed. A client keeps its own copy before it leaves the run (the press on
    the title sends `AbandonMatch`, and the others may start a new run), and a
    client with no copy goes straight home.
  - **"Already shown" is per server and run.** A run is named by the server's
    run number together with a random per-process epoch (the number restarts
    with every server process, so on its own it swallowed the recap of run 1
    on another host or after a restart). A recap that was shown is not shown
    again when a rejoin hears it a second time; a recap that was never shown
    is dropped on a lost or remade connection (the server sends it again if it
    is still at its ending) and when the client is at home without the
    ending's title up. A second run on the same host has a new run number and
    shows its own.
  - **Where the numbers come from.** Damage and healing are the meters'
    ledger on the server (the same count as the live meters, summed over every
    button, less the ledger when the run began), so a recap row equals the
    meter's Overall number for a client that watched all run (tested). They are
    damage to enemies *after armour and after overkill* (capped at the enemy's
    health) and healing *actually applied* (overheal is not counted; self-heals
    are). The game has no pets; what a hero's projectiles, zones and effects
    deal is booked to that hero, exactly as the meters book it. A leaver's last few tenths of a second may be missing from
    a client's live meter (it only sends for heroes in the run); the recap has
    them. Deaths are counted per hero per run in the director, the same
    count as the HUD's crew total (a hero revived and downed again counts
    twice). The older `damageDone` / `healingDone` fields in `MatchState` are
    never reset between runs and are not used.
  - **Against the HUD.** The recap is taken on the tick the last boss falls.
    The live meters keep counting what is already in flight after it, so a
    recap can read a little under the meter a client was watching (measured in
    one real run: Volgore, Isaac and Zephyr identical, Mina 5,334 in the recap
    against 5,407 on the HUD shortly after, about 1%). Deaths and time are
    exactly the HUD's: the run stops counting both at the win.
  - **Debug.** `Server --autopilot` lets the CPU pilot fly the humans' heroes
    (to get real numbers with `--exit-now`); `--exit-now` now also keeps the
    exit on under autopilot and re-arms for a second run; the pilot stops
    flying once the run is won in that mode (the crew near the exit made the
    server bake a navmesh for 8 s and drop the clients). Also fixed, in
    the PR this is stacked on: the "RUN COMPLETE" line passed a `place` that
    its string has no slot for, which asserts on a debug client the moment a
    run is won.
  - **Who is listed.** Every hero that was in the run at any tick of it, a
    player or a CPU, in the order: people, then CPU heroes, each by id. A
    player who left or dropped keeps their row (their numbers are part of the
    run), with the hero they last played; a CPU that took over is its own
    row. A hero who is gone and did nothing (a CPU stand-in replaced by a
    player at the start; someone who left at once) is not listed or counted.
    **At most 8 rows, chosen like this:** anyone in the run at the win is
    always listed (people, then CPU, by id); a hero a role moment names comes
    next, so a moment never names someone who is not on screen; the places
    left go to the heroes who left, those who gave most first (damage plus
    healing, then deaths, then the lower id). On screen the rows are people
    first, then CPU, each by id. **The crew row is everyone's**, listed or not:
    the server sends the crew's damage, healing and deaths over all heroes, and
    the number not listed, so the crew row never disagrees with the rows
    quietly (it reads "+ N more" beside THE CREW). A listed hero's bar is still
    a share of that crew total. Numbers of a billion or more read "4.3B", of
    100 million or more "123.4M".
  - **Role moments** (provisional): the recap names what the game already
    announces, from the same events, over the whole run. OPENING BURST
    (Striker): the biggest of the run, who and how much. CLEAN PULL
    (Defender): the pull that held the most enemies (the faster if tied), who,
    how many, how fast. SAVE (Winger): the hero with the most saves (lower id
    if tied) and how many. PLAY MADE (Playmaker): the hero with the most plays
    and how many. Each shows only if it happened. Nothing is scored or ranked
    against another role.
  - **Press rules.** Any key, click or controller button, as on the title
    (modifiers alone do not count), after a 0.7 s guard, so the press that left
    the title does not also skip the recap. Settings and Quit are not on this
    screen. The title's music carries on. A second run starts clean: the
    server clears the recap, the moments and the roster when a run starts, and
    a client drops an unshown recap when the result goes away.
  - **Not built:** a wipe keeps today's behaviour (the result, then the 20 s
    restart, no recap). It would be easy to add: `MatchDirector::takeRecap()`
    could run at the wipe and the client could show the screen when
    `finished == 2`; left out because the card asks for a party that exits.
- **Pillars:** Comradery in Competition (serves): the screen shows what each
  player gave the crew, as a share of the crew's total, in the order people
  joined, with no ranking, no "worst" label, and a crew row: "When I win, we
  win". Clarity (serves): one screen, big numbers, the role colours and
  portraits from the crew frames, YOU and CPU marked, and every number is one
  the HUD showed. Strategic Crunch and Creative Builds: neutral, nothing is
  tuned and no scoring is added. Trade-off: damage numbers still invite
  comparison; the bars are shares of the crew's total, and the order is by id,
  not by value.
- **Why:** The meters are counted on the server and sent to every client, so
  the server is the one place that cannot disagree with itself, and a late
  joiner or a client that dropped packets gets the same screen. The
  alternatives rejected: counting on each client from events (a rejoiner
  would show different numbers) and sending the totals in every state packet
  (wasteful, and a run has one result). The recap is its own game state, so
  the title and the home screen are untouched. Flag for review: the layout, the
  0.7 s guard, the moment rules above (what counts is a guess from the
  existing banners), and the strings (copy needs a human pass).
- **Status:** Built, needs review
- **Where:** `include/RunRecap.h`, `include/RunRecapStore.h`,
  `include/RunRecapScreen.h`, `src/RunRecapScreen.cpp`, `src/MatchDirector.cpp`
  (`takeRecap`), `src/ServerGameState.cpp` (`fillRecap`, `sendRecap`),
  `src/AbilitySystem.cpp` (moments), `src/RunEndingClient.cpp`,
  `src/InputSystem.cpp`, `src/UISystem.cpp`, `include/NetworkProtocol.h`
  (`RunRecap`), `assets/text/en.txt` (`run_recap.*`); stacked on PR #282 and
  #278; debug flag `Server --autopilot`

## 2026-12-18: Dungeon exit: a way out, an ending on every screen, home
- **Decision:** After the Altar Fiend falls (a won Direct run), an exit opens
  in the last room: a green ring with a light column, an "EXIT" label, a dot on
  the minimap, and the line "The way out is open. Walk to the ring." in the
  run-complete panel. Players keep today's loot and result moment. The rule:
  - **Nobody left behind, nobody can block.** The first living human to stand
    in the ring (330 px) starts a visible 8 s countdown ("Leaving in 6 s,
    1 of 2 at the ring"). When every living human is in the ring it is cut to
    2 s. If nobody walks in for 90 s it starts anyway. Once started it cannot
    be cancelled (stepping out, dying, or disconnecting changes nothing).
    Dead and disconnected players are not counted; CPU heroes are not
    counted.
  - **The ending is server-driven, in step.** The server then plays the
    camera moment `exit_broll` (about 11 s): the camera flies over the open
    world (the planet map, drawn read-only by the client from `planet.tmx`),
    then dissolves into, and zooms off to, exactly the title picture (the
    shared IntroShot code) with "Press any button to continue", and the same
    music rule as the title (First Contact). Late joiners catch up from the
    moment packets; lost packets are harmless (the clock is state, resent
    every tick).
  - **No skip.** The moment holds everyone's input; a skip would break the
    "in step on every screen" requirement.
  - **After the press:** the recap hook (`RunEnding::afterPress()`, goes
    straight home until the recap screen exists), then **home**, which is the
    home screen (main menu) for every client type: Direct / `--connect`, Solo
    (embedded), Training, and the browser build all send AbandonMatch and
    reset their hero choice, then land on the home screen. Solo and Training
    are fixed at process start, so choosing them again from home relaunches
    as before; Direct picks go to hero select against the reset server.
    The server returns to its lobby when everyone has pressed, or after 60 s
    at the title. If a player goes home and picks a hero again while others
    still sit at the title, the old run is closed for everyone first.
  - **Unchanged:** a wipe keeps the result and the 20 s restart. Maps with no
    `run_exit` marker (every map but `instance0`), pack-trial, training,
    open-world, `--autoplay` and the sim keep the old restart loop, so
    nothing hangs at an exit.
  - Debug: `--exit-now [s]` on Server or Client wins the run after `s`
    seconds (default 5), puts the crew 700 px from the exit and keeps them up.
  - Music: the match music runs through the b-roll, then fades out as First
    Contact fades in on the title (a fade, not a crossfade).
- **Pillars:** Comradery in Competition (nobody left behind, nobody can block
  or be held up by a dead or dropped teammate, the 8 s clock is public).
  Clarity (the exit is visible and on the minimap, a line says where to go,
  the countdown names how many are at the ring, the ending is the same shot
  for everyone). Strategic Crunch: untimed, a note only; the walk to the exit
  and the countdown are not tuned, and the run clock is already stopped when
  the run is won.
- **Why:** The first draft of an ending that closes a run for the whole
  party must not let one player trap the others, so a first-in timer that
  cannot be cancelled beats "everyone must stand in the ring". Playing the
  b-roll as a camera moment reuses the existing sync, late-join and loss
  handling instead of a new channel. The server and client each load one map
  for the life of the process, so the b-roll is a client-only read-only
  scene rather than a map switch. A skip was rejected for sync. Existing art
  only: the overworld uses the planet tiles, the title picture is the
  existing shot. Flag for review: first-guess camera path, the 60 s / 90 s /
  8 s numbers, and the strings (copy needs a human pass).
- **Status:** Built, needs review
- **Where:** `include/RunExit.h`, `src/RunExit.cpp`,
  `src/RunEndingClient.cpp`, `src/ArenaEnding.cpp`, `src/OverworldBroll.cpp`,
  `src/MatchDirector.cpp`, `src/ServerGameState.cpp`,
  `assets/camera_moments.csv`, `assets/maps/instance0.tmx`
  (`run_exit` marker), `tests/test_run_exit.cpp`

## 2026-12-18: First boot: the planet title with First Contact
- **Decision:** The title screen is the crash intro's opening shot, the stars
  and the planet with the intro's letterbox bars, held still, with "Press any
  button to continue" in the lower bar, swelling about once a second (0.4 to
  1.0 brightness, a sine; no hard on and off). First Contact plays from the
  title and loops for as long as the player waits. Any key or pad button moves
  on, except a modifier or lock key alone (Shift, Ctrl, Alt, Cmd, Caps Lock,
  Num Lock) and anything in the first 0.35 s of the title (a key still down
  from launching the game). A left click anywhere but on Settings and Quit
  moves on too, except the click that gives the window focus. Esc never does. Today every press goes to the home screen. "Where a press
  goes" is one function (`Title::pressDestination`, `include/TitleScreen.h`)
  with a first-boot branch (the crash intro) for the next card, "Press any
  button: crash intro into Wade waking up", which also needs the saved
  first-boot flag; `Title::firstBoot()` is false until then.
  - **Held still, not drifting.** The intro's sky drifts about 24 px over
    its first 12.7 s; the title draws the shot at its starting position
    (the same code, `Arena::Intro::drawOpeningShot`), so the intro, when it
    follows, begins from exactly this picture with no jump. A drift on the
    title would have to be unwound or jumped. The only motion is the prompt.
  - **The game's name leaves the title.** The key art and the BLUE ZONE logo
    are gone from the title; the planet shot has no name. The home screen,
    one press later, still has both (it is unchanged). Not added back: the
    card asks for the planet and the prompt only, and a logo over the shot
    would break the match with the intro's first frame. Flagged for review:
    if the name should show on the first screen, a small wordmark in the top
    bar is the least invasive place.
  - **Music on the way home.** The title plays First Contact, looping.
    Pressing through to the home screen keeps the same track playing (no
    restart); character select then crossfades to the lobby song as before.
    A home screen reached from a match is silent, as before. The crash still
    starts First Contact from the beginning (the next card makes it unbroken).
    The old title song (`assets/music/landing_screen.ogg`) is no longer used.
  - **The loop.** `first_contact.ogg` starts at full level within 50 ms and
    its last 8 s fade from a mean level of 0.12 to 0.015 (not silence), 262 s
    long. Looping it is a drop from the quiet tail to the loud opening: no
    gap and no click (the sample step at the join is 0.036), but it is a cut,
    not a crossfade. Nobody has listened to it.
  - **Shown round at any window shape.** The UI is laid out at 1280x720 and
    stretched; the title draws the shot at the window's smaller scale, centred
    with black around it, so the planet is never an oval (the intro and the
    home screen still stretch).
- **Pillars:** Clarity (the first screen says what to do and nothing else
  competes; a gentle prompt that is readable on black). Strategic Crunch and
  Comradery are not touched. It serves the tone, "the fear of the unknown",
  with the planet and the music before anything else. It trades away the
  game's name on the first screen (see above).
- **Why:** The brief for the first boot is tone: the planet, the music, one
  instruction. Rejected: a slow drift (a jump into the intro), a logo over the
  planet (not what the card asks for; the intro's first frame has none), a
  fast blink (harsh; 1 Hz swell is gentle).
- **Status:** Built, needs review
- **Where:** `include/TitleScreen.h`, `src/TitleScreen.cpp`,
  `include/IntroShot.h`, `src/ArenaIntro.cpp`, `src/UISystem.cpp`,
  `src/InputSystem.cpp`, `src/MusicSystem.cpp`, `src/MusicDirector.cpp`,
  `docs/design/MUSIC.md`, `assets/text/en.txt`
  (`menu.title.press_any_key`: "Press any button to continue"),
  `tests/test_title_screen.cpp`

## 2026-12-18: One-time tutorial prompts
- **Decision:** a system for short on-screen prompts that teach one thing at
  the moment it matters, shown once per player. Prompts are **off by
  default** (a normal run never shows one): the tutorial run turns them on
  with `Prompts::setEnabled(true)`, and `--prompts` turns them on in any run
  to try them (`--prompts-reset` forgets what was seen). Each prompt is a row
  in `assets/prompts.csv` (id, trigger, text key, seconds, priority, optional
  `ends_on`); the wording is in `assets/text/en.txt` under `prompt.*`, with
  the rest of the game's text, so there is one place to edit words and a
  translation can reword them. Five example prompts are wired, all
  provisional: first pull (an enemy gives chase), first telegraph, first
  gear (an infusion picked up), first slot into the suit, first boss.
  - One at a time, in the top-left corner (clear of the round panel and
    banners at the top middle, the meters top right, the crew frames from
    y 92, the ability bar at the bottom, and the hero in the middle). Others
    queue by priority; one whose moment has passed (10 s of waiting) is
    dropped and not marked seen. It closes after its time, on `H` or the
    pad's left-stick click (neither is used in play), or when the player
    does the thing it teaches (`ends_on`).
  - It counts as seen after 1 s on screen, and is remembered in
    `~/.gambit/prompts_seen` (per couch slot, like the rejoin token; never in
    settings.ini). A missing or damaged file means nothing seen.
  - Held (clock stopped, nothing drawn) during a camera moment, pause and
    menus, death, and the reconnect panel.
  - `{key:interact}`, `{key:suit}`, `{key:scoreboard}`, `{key:attack}`,
    `{key:dismiss}` in text show the player's own key or button (classic,
    modern or controller).
- **Pillars:** Clarity (feedback and recognition): the player is told what a
  red mark or a pickup is when it first matters, and the line says how to
  close it. Trades against Creative Builds and Dynamic Play only in that
  the first run is guided; once per player and off by default keep that
  small.
- **Why:** the tutorial must teach without walls of text. Wording in en.txt
  rather than in the csv keeps a single place for words and for
  translations; the csv holds behaviour only. Alternatives rejected: prompts
  on in every run (would interrupt players who know the game mid-fight), and
  a pop-up in the middle of the screen (covers the hero and telegraphs).
  The wording is provisional: a human rewrites it. The tutorial's route and
  content are out of scope until the design questions are answered.
- **Status:** Built, needs review
- **Where:** include/Prompts.h, src/Prompts.cpp, include/PromptsClient.h,
  src/PromptsClient.cpp, assets/prompts.csv, assets/text/en.txt,
  tests/test_prompts.cpp, hooks in src/ArenaHud.cpp, src/ArenaClient.cpp,
  src/client_main.cpp, src/wasm_client_main.cpp

## 2026-12-18: Heroes page: buttons, suit tree place and story
- **Decision:** the Heroes tile on the home screen opens a full-screen page
  (replacing the roster placeholder). Left: the playable heroes grouped by
  role, in hero select's role order (Playmaker, Striker, Winger, Defender),
  each with portrait, name and title. Right: the chosen hero's art, title,
  role, health and speed, passive, the auto-attack and the twelve buttons
  (plain row Q W E R D F, then the Shift row), each with the key for the
  control scheme in use (classic, modern, or controller when a pad is
  active), its icon, name, cooldown and text, all read from the kit data
  hero select uses. Also a "Suit tree" box and a "Story" section.
  - **Who is listed:** hero select's rule (`Arena::isOnRoster` with a kit), so
    a new hero appears by itself when their kit lands. Kits in development
    are not listed: hero select shows them dimmed with "kit in development"
    but there is nothing to browse for them (no buttons, no suit), and a
    page of blanks would be noise (Clarity).
  - **Suit tree: not built.** The suit rework is not designed, so the box
    says "Coming with the suit rework." and shows nothing of today's suit.
    The place is `drawHero` in `src/HeroesPage.cpp` (the "Suit tree" block
    in the right column); the card's done-when item for the suit tree is not
    met until the rework lands.
  - **Stories:** `assets/text/stories/en.txt`, one `hero.<name>.story = text`
    line per hero in the text-file format, with the format explained at the
    top. A subfolder, so it follows the language setting (a translation in
    `stories/<locale>.txt` lays over English) without landing in `en.txt`,
    where the test that checks every key against the code would flag it. A
    hero with no story (missing or empty line) shows "No story yet." No story
    is written: the four lines are empty for the writer to fill.
  - **Controls:** arrows, D-pad or mouse move through heroes and the detail
    follows focus; Esc, controller B and the Back button return to the home
    screen with the Heroes tile selected. Page Up/Down and LB/RB scroll the
    detail, which scrolls only where it does not fit (every hero's kit text
    is longer than one screen at 1280x720).
  - The key labels moved from `ArenaHud.cpp` to `include/SlotKeys.h` so the
    HUD and this page share them. The Heroes tile hint is now "Buttons, suit
    and story."
- **Pillars:** Clarity (a hero's buttons and what they do are readable
  before a run, with the same key labels as the HUD); Creative Builds &
  Dynamic Play (players can compare kits to plan a crew). No pillar traded.
- **Why:** reuse the data hero select already shows rather than copying
  text, so a kit change cannot leave this page stale. Listing only roster
  heroes avoids pages with missing buttons. Not inventing a suit tree
  avoids showing today's suit as if it were the new one.
- **Status:** Built, needs review
- **Where:** `include/HeroesPage.h`, `src/HeroesPage.cpp`,
  `include/SlotKeys.h`, `assets/text/stories/en.txt`, `tests/test_heroes_page.cpp`;
  screenshots `docs/design/img/heroes_page_*.jpg`; PR

## 2026-12-18: Play opens a lobby with a mode picker
- **Decision:** Play on the home screen now opens a lobby: four player
  boxes (you first, then any other humans this client knows of, then
  "Open") over five mode tiles in the home screen's own look: **Training**,
  **Tutorial**, **Direct**, and **Quick play** and **Ranked** locked
  ("Coming later."). Esc, B or the Back button return to the home screen
  with focus on Play; Esc on hero select returns to the lobby, on the mode
  you chose. Choices:
  - **Training** starts for real: it relaunches the client as
    `--embedded --training --start-at-heroes` (the way Solo with AI does) and
    closes the old window, so the player needs no server. Training takes one
    player, so the three other boxes dim and say "Not in this mode" while it
    is focused. If the new process cannot start, the lobby says so.
  - **Tutorial is locked, "Coming later."** There is no tutorial content, so
    nothing is faked. One hook for the tutorial card: flip
    `LobbyScreen::tutorialReady` and add its start to `LobbyScreen::modeAction`.
  - **Direct** goes to today's hero select when this client is connected to a
    server over the network. With no host (the client started its own
    in-process server), it says "No host found. Start a host, then pick Direct
    again." in the lobby (the line says "restart the game": the check is made once
    at startup, and the Direct card replaces it with a live attempt). That
    replaces #271's "No server found" panel on Play, so the message is shown
    once, and where the player asked to join someone. The "Direct: join the host saved in Settings" card changes
    `LobbyScreen::modeAction` (the one test of "is there a host") and adds the
    four-player join.
  - **Connection lost in the lobby.** The line "Connection lost. Trying again."
    shows (on a dark backing, so it reads over the art) while the client's
    reconnect is retrying, and goes when the link returns. Direct while it is
    retrying stays in the lobby; once the client has given up, picking Direct
    calls retry() and the same line shows. Direct works again as soon as the
    link is back. Training and the locked modes ignore the link.
  - **Starting focus** is Direct when a host answered, else Training, so a
    tester who ran `--connect` is one Enter from hero select (the Windows CI
    launch test sends that extra Enter).
  - **Browser:** Play still goes straight to hero select, as before. Training
    needs a second process and Direct a host, and the browser link's one mode
    is the dungeon.
  - **Player name:** none exists in the game (no accounts, no setting), so the
    box says "You". Other humans show as "Player <id>".
  - The `--training`, `--instance` and `--connect` flags stay: the lobby
    relaunches with them and developers use them.
- **Pillars:** Clarity (serves): every way into the game is one screen with
  the locked ones visibly locked and a reason when a mode cannot start.
  Comradery in Competition (serves, a little): the four boxes show the crew a
  player is about to run with. No pillar traded against.
- **Why:** The card asked for the picker; Tutorial and in-process Training
  (no relaunch) are their own cards. Rejected: a fake tutorial tile, and
  keeping the offline panel on Play (it would warn about a host the player
  never asked for).
- **Status:** Built, needs review
- **Where:** `include/LobbyScreen.h`, `src/UISystem.cpp` (`renderLobby`),
  `src/HomeTiles.cpp`, `src/SoloLaunch.cpp`, `tests/test_lobby_screen.cpp`,
  `assets/text/en.txt`, `.github/workflows/build.yml`

## 2026-12-18: Scripted camera moments (engine, one sample)
- **Decision:** The server can take every player's camera for a few seconds,
  swing it through a list of points (a map position, a map object, the boss,
  or back to your own hero), and hand it back. Moments are rows in
  `assets/camera_moments.csv` (points, zoom, travel, hold, easing, letterbox
  timing); new ones need no code. The server holds the clock and sends the
  moment and its elapsed time every tick; every client plays that moment from
  that time. Choices:
  - **The fight waits completely.** While a moment runs the server advances
    nothing but the clock: no damage, no cooldown, effect or damage-over-time
    ticking, projectiles and ground zones stand still, enemies and CPU heroes
    do not act. Everything resumes where it was.
  - **The run timer waits too** (round clock, instance run clock, storm,
    spawns). A scene the crew cannot act in must not cost them time, or a
    story beat would be a hidden penalty on the run.
  - **Input is held, not queued.** Keys, mouse and pad are neutral for the
    moment (the server also ignores what a client sends). Whatever button was
    down when it ends stays dead until it is let go, so nothing fires on
    return; a fresh press works at once. Walking carries on if the key is
    still down.
  - **The HUD hides** (frames, bars, minimap, banners) and only the letterbox
    bars show: the moment is a shot, and the HUD would cover the scene and
    show controls the player cannot use. World-space things (enemy health
    bars, damage numbers) stay: they are part of the scene.
  - **Camera hand-back:** the previous Locked / Unlocked mode and zoom come
    back. The last leg swings to the player's own hero, so a locked camera
    resumes without a jump; an unlocked one stays over the hero.
  - **Safe against loss:** the moment is state, not an event, sent every tick,
    so a late joiner or rejoiner is caught up by the next packet, and a
    client lets go by itself 0.5 s after the packets stop.
  - **Browser build covered.** The native and browser clients share one
    wiring helper (`CameraMomentClient`), the CSV is in the WASM preload
    (all of `assets/`), and the in-page server finds the same table. Checked
    by compiling the WASM target in CI only; not run in a browser. There is
    no option mechanism in the browser build, so a moment cannot be
    triggered there yet (the flag is native-only).
  - **A client that does not know the moment** (a different build, or no
    data) still holds input and shows the letterbox bars while the server
    holds its hero, and lets go with the server, so a freeze is never
    unexplained. The camera is left alone.
  - Reachable only by the debug flag `--moment <name> [seconds]` (Server, or
    Client with `--embedded`); normal play never starts one. One sample moment
    ships (`sample`); the three real moments have their own cards.
- **Pillars:** Clarity (a telegraphed, shared shot: everyone sees the same
  thing at the same time, and dangerous things are not hidden by a fight that
  keeps going). Comradery in Competition (nobody is ahead or behind for
  looking away; the whole crew is held together). Trades against Strategic
  Crunch only in that a moment adds a few seconds in which nothing can be
  chosen; the timer waiting keeps that from costing run time.
- **Why:** The simplest fair rule is "the world stops": it needs no per-system
  freeze flags, and nothing in flight can drift. Letting the timer run was
  rejected (a free penalty for a cutscene); running enemies was rejected
  (deaths while the player cannot act). The first points come from each
  player's own camera, so the opening swing differs slightly by where each
  was looking; every point after is the same on every screen. All timings in
  the sample are first guesses for review.
- **Status:** Built, needs review
- **Where:** include/CameraMoment.h, src/CameraMoment.cpp,
  assets/camera_moments.csv, include/Camera.h, src/ServerGameState.cpp,
  src/InputSystem.cpp, src/ArenaHud.cpp, include/NetworkProtocol.h
  (CameraMomentPacket), tests/test_camera_moment.cpp

## 2026-12-18: Host setup script runs the game server as a service
- **Decision:** `tools/host/setup.sh` builds the server (CI's pinned vcpkg) and
  installs it as the systemd service `gambit-server`, running
  `./Server --instance` on UDP 1234 as a dedicated unprivileged user, started
  on boot, restarted on crash (3 s delay, no start limit). Re-running is the
  update; a restart ends any run in progress. Tailscale and the firewall are
  never touched; the script prints the address and the firewall command.
- **Pillars:** None directly (tooling). Supports Comradery in Competition by
  keeping a shared server up for the team.
- **Why:** Testers join a host directly, and a hand-started server dies with
  the host's terminal or a reboot. A restart drops a run in progress (state is
  in memory), so updates should happen between sessions; accepted for now.
- **Status:** Built, needs review
- **Where:** tools/host/, .github/workflows/host-setup.yml, PLAYTEST.md

## 2026-12-18: A dropped connection reconnects inside the running client
- **Decision:** When a native client loses its connection mid-run it says
  "Connection lost" over the match (what try it is on, and when the next
  one is), tries again by itself, and on success lands back on its own hero
  where it stands. Tries come 1, 2, 4, 8, 8, 8, 8, 8 s apart (8 in all,
  about 40 s), well inside the five minutes the server holds the hero. If
  all fail it says so and offers "Try again" (Enter, or A on a pad,
  lit as the default) and "Main menu" (Esc, or B); the labels show the
  pad's buttons once a pad is in use, and the panel owns the pad while it
  is up (nothing reaches the hero, the pause menu or the suit screen). The
  panel stays live while a try waits for a dead host (connect is polled
  across frames); from the menu the client keeps
  trying quietly. Everything the old session left on the client (prediction,
  remote players, enemies, effects, match view, damage numbers) is cleared
  before the new session's welcome arrives, so nothing is doubled.
  - A server may not know yet that the old connection died (up to its own
    30 s timeout). It then deals a new player; a client that was in a run
    does not believe that for 35 s, drops the try and asks again, so a
    flaky link cannot end with two heroes.
  - Identity: the token lives in memory for the session and is only
    written to `~/.gambit/rejoin_token`, never read back, so two clients
    sharing one file cannot take each other's hero. `scripts/dev.sh` now
    gives each of its clients its own token file. The server already gave a
    new token to a client showing the token of a live hero.
  - Browser: not done. The WASM build runs the server in the same page
    (embedded) and has no network transport, so there is no connection to
    lose and no one to rejoin. A browser rejoin needs a WebSocket transport
    and server listener first (specs/001-wasm-cross-platform/); the token
    would then go in localStorage.
- **Pillars:** Comradery in Competition (serves): a hiccup no longer costs
  the crew a hero or a player their place, with no relaunch. Clarity
  (serves): the player is told plainly what is happening and what they can
  do, with a way out on keys and pad. Neutral on Strategic Crunch and
  Creative Builds.
- **Why:** #239 made a relaunch rejoin; a flaky link should not need one.
  Tries are not tuned for difficulty; the spacing is a connection policy.
  The 35 s patience trades a slower comeback in one case (server restarted
  mid-run: ~35 s before the client accepts a new player) for never
  duplicating a hero.
- **Status:** Built, needs review (the on-screen wording is a first pass for
  a human copy pass).
- **Where:** `include/ClientReconnect.h`, `src/ClientReconnect.cpp`,
  `NetworkClient::reopen`, `ENetTransport` (reports the drop),
  `UISystem::renderReconnectOverlay`, `src/client_main.cpp`, tests
  `Reconnect` and `RejoinMidPull`.

## 2026-12-18: Client home screen with tiles
- **Decision:** After the title, any key or pad button opens a home screen:
  tiles Play, Solo with AI, Heroes, Settings and a locked Shop ("Coming
  later"), plus a Quit button (not in the browser). Play goes to hero select
  (the lobby) until the mode picker card lands. Solo with AI runs Instance 0
  with CPU heroes in the other seats on the player's machine: from a client
  that is not already running its own Instance 0 server it starts a new
  client (`--embedded --instance --start-at-heroes`) and closes itself. A
  client started with no flags and no server running now runs its own server
  in-process instead of exiting, so the home screen opens with nothing else
  running (`--connect` still fails loudly). Esc on hero select returns to the
  home screen. Heroes opens a roster list as a placeholder. The browser build
  hides Solo; Quit sits under the tiles (not in the browser) so a pad and the
  keyboard reach it. Solo also relaunches on Windows (CreateProcessW). The
  look: one slim row below the heroes' faces and above the BLUE ZONE logo,
  dark translucent tiles with a single cyan accent from the logo, a bright
  frame on the focused or hovered tile, Play focused on arrival, the Shop
  dimmed with a padlock. With no server found, Play says "No server found.
  You will play alone with CPU heroes." and asks Continue or Back.
- **Pillars:** Clarity: one screen says what can be done and what is not
  ready yet (locked Shop). Comradery: Play (with others) is the first tile.
  No pillar is traded against.
- **Why:** The server a client talks to is chosen at process start, so a true
  in-process Solo from a network client needs the "Training and Tutorial run
  with no server" card; relaunching is the smallest honest version. Copy
  needs a human pass.
- **Status:** Built, needs review
- **Where:** include/HomeScreen.h, src/UISystem.cpp, src/InputSystem.cpp,
  src/client_main.cpp, tests/test_home_screen.cpp, assets/text/en.txt

## 2026-12-18: Controller gets the full twelve-slot kit
- **Decision:** A twelve-slot hero on a pad plays RT auto-attack, X Y B =
  Q W E, A = D (Flash), RB = R (Ultimate), LB = F, and LT held is Shift
  (each button then gives its Shift version). Interact moves to D-pad down
  (down no longer walks; up, left, right and the stick still do). Back tap
  opens the suit screen, Back held 0.25 s shows the scoreboard (was Y). Start
  and R3 are unchanged. The bar shows pad glyphs (X, Y, B, RB, A, LB and
  LT+X ...), the Shift row lights while LT is held, and the suit/scores hint
  names the Back tap and hold. Heroes that are not twelve-slot keep the old
  pad layout.
- **Pillars:** Clarity: every ability is reachable and labelled, and the
  reactions sit on the same buttons for every hero of a role. Creative
  Builds: a pad player is no longer locked out of R, D, F and the Shift row.
  Trades against: reactions need LT plus a face button
  (two fingers), and interact is on the D-pad, a slower reach than a face
  button. Reactions are the urgent verbs, so this is worth watching in play.
- **Why:** The pad could not reach six of the twelve slots. Face buttons
  take the rotation because it is pressed most; LT as a layer is the common
  pad convention. Interact on D-pad down was the request; alternatives
  were L3 (pressed by accident while walking) and Back (hold/tap already used).
  Back tap vs hold splits cleanly at 250 ms with the scoreboard only showing
  after the threshold. Interact text still reads "[DOWN]". Copy needs a human
  pass.
- **Status:** Accepted (requested by a human)
- **Where:** src/InputSystem.cpp, src/ArenaHud.cpp, include/PadState.h,
  tests/test_inputsystem.cpp, docs/design/MPLUS_SPIKE.md

## 2026-12-08: Venoxarid Diver gets a hand-keyed pounce
- **Decision:** The Diver's `attack` is now data
  (`art/models/VenoxaridDiver.anim.json`), keyed on frames 5 (coil), 6 (leap),
  8 (flight), 10 (landing) and 11 (recovery); frame 0 is the idle stance. A
  human posed the keys in the pose editor against three Meshy reference models
  (`art/models/refs/DiverLeap1..3.glb`) made from one key-pose sheet. Timing
  is unchanged (12 frames at 14 fps), so the server telegraph and client hold
  are untouched. Idle, run, maul, caught, hit and death are the old code-posed
  motion solved into controls.
  - **Hand-tuned after posing:** the leap and landing hand targets were pushed
    forward (y -1.25 and -1.3) because the strongly pitched trunk left the
    posed arms trailing behind the shoulders; the landing root was raised.
  - **Tooling (affects every actor):** the pose editor's ghosts are scaled to
    the rig's surface area (a crouch or leap no longer blows up), and the
    "This key" card has a Body tilt (pitch, roll, turn) saved as the key's
    `rot`. The tilt control was only syntax-checked, not exercised in a
    browser. `gif.py` makes the preview GIFs.
- **Pillars:** Clarity serves: a visible crouch, then a long dive and a braced
  landing, reads as "something is about to jump at me", the telegraph the
  pouncer needs. Strategic Crunch, Comradery and Creative Builds: neutral.
- **Why:** Next Venoxarid enemy after the Grunt and Elite. Meshy cost: 102
  credits (12 for the key-pose sheet, 90 for three 30-credit models).
  Checks: `silhouette.py --legacy` still flags the Diver as a look-alike of
  Fagan, Kade, the Grunt, the Hex Totem and Wade; this is the idle shape,
  unchanged and pre-existing. Looked at the attack in four directions
  (`docs/prototype/diver_attack.gif`). **Honest assessment:** the human
  reviewer called it "good enough, not great". From the front (S) the dive and
  landing are end-on and collapse into a head-and-shoulders cluster; the
  landing hands were adjusted by number, not posed; frame 9 was not closely
  inspected. Not seen in the game (it does not build here).
- **Status:** Built, needs review
- **Where:** `tools/sprite_forge/actors/venoxarid_diver.py`,
  `tools/sprite_forge/actors/_venox_data.py`,
  `tools/sprite_forge/pose_editor.py`, `tools/sprite_forge/pose_editor.html`,
  `art/models/VenoxaridDiver.anim.json`, `art/models/refs/Diver*`,
  `assets/sprites/actors/VenoxaridDiver.png`,
  `docs/prototype/diver_attack.gif`, `docs/prototype/diver_attack_slow.gif`

---

## 2026-12-18: The death recap shows the last 5 s and which cooldowns were ready
- **Decision:** When your hero goes down, the "What hit you" box shows,
  in order: the killing blow (source and amount), your health at 5, 4,
  3, 2, 1 and 0 s before the down, damage taken in the last 5 s by
  source (top three), the biggest hit, "Own ready:" your cooldowns of
  3 s or more that were off cooldown, and "Still cooling:" the rest with
  the seconds left (four names a line, then "+N more"). Clicking a dead
  crew or party frame opens the same recap for that hero in a small
  window. The data comes from the combat log the client already keeps,
  plus the last state the server sent before the down (the server
  already sends every hero's cooldowns, so no packet changed). Fields
  and labels follow the sim's recap (`tests/sim_metrics.h`,
  SIM_METRICS.md "Death recaps"), including the 3 s "own ready" line.
  The old hit-by-hit list moved out of the box; it stays in the L log.
  Layout fixes from the screenshots: the box sits above the party
  frames and the ability bar, and a downed Isaac no longer reads "Only
  Isaac's Rekindle can raise you" (it now says no one can raise him).
- **Pillars:** Clarity serves: the recap answers "what hit me, how fast,
  and what could I have pressed?", so a death with Last Light ready
  reads as a lesson, not bad luck. Comradery serves a little: anyone
  can open a crewmate's recap from their frame and see why they fell,
  without blame text. Creative Builds serves a little: it shows which
  defensive tools a kit has. Crunch: neutral. Clutter: the box shows
  only while you are down, and the crew window only on a click.
- **Why:** Matching the sim's fields means the numbers players see and
  the numbers we tune with are the same. Summing by source reads faster
  than a list of hits. Rejected: reading cooldowns on the server at the
  moment of the hit and sending them in the CombatLog packet (a bigger
  packet for a value every client already has, at most one state update
  old); a second recording path for the recap (the card asks for the
  combat log as the one source).
- **Status:** Built, needs review
- **Where:** `include/ArenaClient.h` (`Recap`, `recapOf`, `longCooldowns`,
  `cooldownsAtDown`), `src/ArenaClient.cpp`, `src/ArenaHud.cpp`
  (`drawDeathRecap`, `drawRecapPanel`, party frames, `drawDownedOverlay`),
  `src/ArenaCrewHud.cpp` (dead frame opens the recap),
  `include/TextKeys.def`, `assets/text/en.txt`,
  `tests/test_crew_clarity.cpp`; screenshot of a real death in an instance
  run: `docs/design/img/death_recap.png`

## 2026-12-18: The crew kills Coil Spawn before the Overlord
- **Decision:** In the Brood Overlord fight, the CPU crew turns to a Coil
  Spawn fixed on a crewmate before the boss: those on whoever is lowest
  first (how many are on them counts for less), the weakest Spawn first.
  No enemy numbers changed.
- **Pillars:** Clarity and Comradery serve: the crew now answers the
  mechanic the way the plan writes it ("stack, CC, burst") and protects
  the healer the Spawn picked, which reads as a team. Crunch and Creative
  Builds: neutral.
- **Why:** The Boss 2 wipes on main were Isaac dying under two or three
  Spawn the crew never focused (`docs/design/WIPES.md`, 2026-12-18). Damage
  on a Spawn is mirrored 35% onto the Overlord, so the kill slows by about
  1.4 s on average. 48 seeds, main / fixed: clears 45 / 48, Overlord
  deaths 6 / 0. Rejected: weighting the number of Spawn on a hero most
  (seed 6 lost Isaac to one Spawn while the crew cleared three off a
  healthy Mina).
- **Status:** Accepted (requested by a human)
- **Where:** `src/CrewPilot.cpp` (focus scoring)

## 2026-12-17: Death Coil's tether gives 2.5 s to walk out before it bites
- **Decision:** the Brood Overlord's Death Coil tether no longer hurts
  for its first 2.5 s (`OVL_COIL_GRACE_MS`). The line still draws from
  the cast, and walking past the reach (or dashing) still snaps it at
  once. Every tick after the grace counts toward bar line 8; the old
  "first two ticks are not counted" rule is gone. The CPU crew also
  looks round the whole ring for a way out, past the boss, when a wall
  is behind them.
- **Pillars:** Clarity (serves): the tether only hurts heroes who had
  time to leave, so a hit means "you stayed". Crunch: neutral. Comradery:
  neutral; less healing work in the coil (tether damage about 180 to
  under 20 a run), which trades a little of the healer's pressure at
  Boss 2. Creative Builds: neutral.
- **Why:** bar line 8. Over 48 seeds on main (378 tethers) the crew
  walked out in 1.0 s median, 2.2 s at the 90th percentile, but ticks
  landed every 0.5 s from the cast: even walking straight out at the
  cast left 8.9 counted ticks a run. Separately, 7 tethers were held the
  full 8 s by a hero backed against the pit wall (the crew found no way
  out), about 1.5 ticks a run; fixed. A 2.0 s grace would leave 1.4 a
  run, 2.5 s leaves 0.3. Flag: over 192 seeds the grace build wiped at
  Boss 2 four times (Coil Spawn wounds, all in seeds 1-96), the build
  without it never; healer casts and cleanses there are the same, and
  no cause was found, so it is read as noise but worth watching.
- **Status:** Accepted (requested by a human)
- **Where:** include/ArenaData.h, src/EnemyBoss.cpp, src/CrewBrain.cpp,
  tests/sim_metrics.h, docs/design/SIM_METRICS.md

## 2026-12-16: Telegraphs keep their contrast on the new floors
- **Decision:** enemy telegraphs (circles and cones) and the edges of
  enemy ground hazards get a dark ink stroke under them, and the
  telegraph rim is its colour lifted a little toward white (still danger
  red), with a slightly stronger fill. The pens' light, ambient and brood
  sacs, moves from green to a sickly teal, so poison's green stays its
  own colour.
- **Pillars:** **Clarity: serves.** Resolves both trades flagged in the
  segment 2 and 3 look passes: the Fiend's red cone faded into the
  altar's red floor, and poison green sat on a green-lit floor. The game's
  colour language (red danger, green poison) is kept; the scenery and the
  outline give way, not the telegraphs. **Departs from the narrative:**
  the pens are "sick green" in `INSTANCE0_NARRATIVE.md`; they are teal.
  Crunch, Comradery, Creative Builds: neutral.
- **Why:** requested by a human. Walk check 8/8; ctest 46/46. Client only.
- **Status:** Accepted (requested by a human)
- **Where:** include/ArenaDraw.h (themeRim), src/ArenaView.cpp (zones and
  telegraphs), src/ArenaWorld.cpp (the pens' light). Before/after:
  `docs/design/img/telegraph_contrast.jpg`

## 2026-12-16: Hatchlings are drawn with the Diver's body
- **Decision:** Hatchlings are drawn with the `VenoxaridDiver` forge
  sheet (a small, fast Venoxarid, the body they were first planned on)
  instead of a shrunken Grunt, still tinted the brood's green and at 0.6x.
  Client only: they keep the Grunt's rules. The Brood Overlord's tint is
  set to none, as it now has its own sheet in its own colours; mob tints
  apply on top of an own sheet again, so the green stays on Hatchlings.
- **Pillars:** **Clarity: serves.** A Hatchling no longer shares a shape
  with the Thugs, Bleeders and Coil Spawn; green still marks it as brood.
  Crunch, Comradery, Creative Builds: neutral.
- **Why:** requested by a human (the model audit's free win 2). Walk
  check 8/8; ctest 46/46.
- **Status:** Accepted (requested by a human)
- **Where:** src/ArenaData.cpp, src/ArenaView.cpp, include/ArenaData.h.
  Before/after: `docs/design/img/hatchling_diver_body.jpg`

## 2026-12-16: Boss 2 is drawn with its own Overlord body
- **Decision:** the Brood Overlord is drawn with the `VenoxaridOverlord`
  forge sheet (made for it, never used) instead of a violet-tinted Yard
  Hulk, at 1.6x so it stands over the Hulks the crew fought on the way.
  Client only: it keeps the Behemoth's rules (`instanceMobActor`). The
  sheet has idle, run, attack, hit and death; the Hulk's braced and
  blocked poses fall back to idle.
- **Pillars:** **Clarity: serves.** The boss no longer reads as a big
  copy of trash; its own shape at a glance. Crunch, Comradery, Creative
  Builds: neutral.
- **Why:** requested by a human (the model audit's free win 1,
  `INSTANCE0_MODEL_AUDIT.md`). Walk check 8/8; ctest 46/46.
- **Status:** Accepted (requested by a human)
- **Where:** include/ArenaData.h, src/ArenaData.cpp, src/ArenaView.cpp.
  Before/after: `docs/design/img/boss2_overlord_body.jpg`

## 2026-12-16: Instance 0 look pass, segment 3: the way to the altar
- **Decision:** segment 3 and Boss 3 get their own floor, light, height
  and set pieces, from the story in `INSTANCE0_NARRATIVE.md`.
  - **Floor and palette:** the walk from the pit is grey stone under a
    cold light; the gate room is black basalt with embers in the grit
    (the bound Colossus's fire); the forks redden halfway; the court and
    the altar are red rock under red light.
  - **Height:** the gate room is ringed by a ledge two levels up (open
    where the ways in and out meet it); both forks climb three levels to
    the court; the altar is a dais two levels above the court.
  - **Light sources:** processional braziers along both forks, closer
    together near the altar (orange, then red), and four around the
    court; molten seams glowing in the gate room's walls; the altar's own
    red light, the brightest scenery light on the map.
  - **Set pieces:** the binding (seams in the walls around the
    Colossus); the processional; four standing stones on the dais, one at
    each corner Altar Rite's beams come from.
- **Pillars:** **Clarity: serves.** The stones show where the beams will
  start before the first cast. **Departs from the narrative, for
  Clarity:** the story puts the molten cracks on the floor between the
  conduits; they are in the walls instead, because Slag Spray's circles
  and the Slag Whirls are on that floor. **Trade, flagged:** the Fiend's
  red telegraphs sit on a red-lit floor; they still read (outlined, in
  the screenshots), but with less contrast than on the old blue. If that
  shows in play, cool the altar light before touching the telegraphs.
  Crunch, Comradery, Creative Builds: neutral (nothing that plays changes).
- **Why it changes nothing that plays:** floor plan, walls, spawns,
  collision unchanged; height is gameplay-neutral; the new kinds (brazier,
  magma_seam, altar_stone, altar_heart) are looks only and not tether
  anchors. ArenaSim seed 3 writes byte-identical metrics on main's map and
  this one; walk check 8/8; ctest 46/46.
- **Status:** Accepted (requested by a human) for the direction; Built,
  needs review for the look.
- **Where:** tools/maps/instance0_dress.py, src/ArenaWorld.cpp,
  assets/maps/instance0.tmx. Before/after: `docs/design/img/instance0_look_seg3.jpg`

## 2026-12-16: Instance 0 look pass, segment 2: the Brood Pens
- **Decision:** segment 2 gets its own floor, light, height and set
  pieces, from the story in `INSTANCE0_NARRATIVE.md` (same request as
  segment 1).
  - **Floor and palette:** the pens and their corridors are mud; the egg
    rooms are moss; the Overlord's pit is marsh. Ambient props set the
    sight light to a sick green through the pens and violet in the pit.
  - **Height:** the walk down from the scrapyard ramps four levels to
    pen level; the egg rooms are sunk two levels (their side corridors
    ramp down); the Overlord's room is a pit, two levels down at the rim
    and three at its middle, so the rim reads as a ledge.
  - **Light sources:** brood sacs, veined pods half sunk into the walls,
    pulse and light the floor green in the egg rooms and corridors and
    violet around the pit.
  - **Set pieces:** old cell bars along the pens corridor walls, the
    station the Crest took over; the sunken egg rooms; the violet pit.
- **Pillars:** **Clarity: serves.** Each room reads as a place, and the
  sacs sit in the walls, never on walkable floor, so their glow can't be
  mistaken for a ground hazard. **Trade, flagged:** green light in the
  pens is close to the green of poison zones; the sacs are kept in the
  walls and their pools dim (strength 5.5) so the zones stay brighter.
  Crunch, Comradery, Creative Builds: neutral (nothing that plays changes).
- **Why it changes nothing that plays:** walkable floor, walls, spawns
  are unchanged; height is gameplay-neutral; the new props are looks only
  and not tether anchors. ArenaSim seed 3 writes byte-identical metrics on
  main's map and this one; walk check 8/8; ctest 46/46.
- **Status:** Accepted (requested by a human) for the direction; Built,
  needs review for the look.
- **Where:** tools/maps/instance0_dress.py, src/ArenaWorld.cpp,
  assets/maps/instance0.tmx. Before/after: `docs/design/img/instance0_look_seg2.jpg`

## 2026-12-16: Instance 0 look pass, segment 1: the Crest's yard
- **Decision:** segment 1 gets its own floor, light, height and set
  pieces, from the story in `INSTANCE0_NARRATIVE.md` (requested by a
  human: "atmosphere for Instance 0... real care, no spend").
  - **Floor and palette:** the yard is packed dirt with a beaten path to
    the den; the scrapyard (Boss 1) is dark gravel. Each place sets the
    colour of the crew's sight light through invisible `ambient` props
    (the yard: warm dust), and dims it to half, so fires carry the scene.
    Places without ambient props (the planet) keep the cool default.
  - **Height:** the yard's four edge rooms are terraces three levels up,
    with a sharp ledge; walkable ground that drops two or more levels
    gets a lit lip (`drawBlockedEdges`). The den steps ramp up four levels
    to the scrapyard, which stands above the yard.
  - **Light sources:** a burn barrel beside every yard pack and two at
    the entry, each lighting a warm pool with falloff; hull plates cut from
    the crew's ship (in the ship's orange, with a stencil stripe) along
    the den approach and the scrapyard's rim, sparking blue-white now and
    then.
  - **Set piece:** the Juggernaut's three Refit heaps, drawn where its
    script puts them (they were invisible).
- **Pillars:** **Clarity: serves.** You can tell where you are from one
  frame, the scrapyard heaps show where the boss will climb, and ledges
  read as high ground. Nothing new glows on the walkable floor that could
  be mistaken for a hazard: fires stand on barrels, sparks on plates.
  Crunch, Comradery, Creative Builds: neutral (nothing that plays changes).
  **Trade, flagged:** the yard is darker away from fires and heroes (sight
  light at half strength). Heroes and enemies stay the brightest things on
  screen. **Not yet:** terrace edges follow the tile grid and zigzag; a
  ledge you walk up anywhere pops a hero up three levels in one tile.
- **Why it changes nothing that plays:** the walkable floor, walls,
  pillars, doors and spawns are the same; height is gameplay-neutral in
  the engine; props are looks only and no new kind is a tether anchor.
  ArenaSim seed 3 writes byte-identical metrics on the old and new map;
  walk check 8/8.
- **Status:** Accepted (requested by a human) for the direction; Built,
  needs review for the look.
- **Where:** tools/maps/instance0_dress.py (new), tools/maps/generate_instance.py,
  assets/maps/instance0.tmx, src/ArenaWorld.cpp (drawSetPiece, ambientAt,
  sceneryLights), src/ArenaView.cpp (sight light tint, ledge lips),
  include/ArenaView.h

## 2026-12-16: Bloodletting puddles keep clear floor between them
- **Decision:** a Bleeder's blood puddle never lands touching a live one:
  every two puddles keep at least 70 px (about a body and a half) of
  clean floor between their edges (`Inst::BLOOD_GAP`). A hit that would
  break this leaves no puddle, and the Bleeder's next hit tries again.
  The puddle's size, damage and life are unchanged.
- **Pillars:** **Clarity: serves.** Puddles no longer merge into one
  blood field, so a hero standing in one can see a way out that does not
  run through the next. Comradery: serves (fewer deaths). Crunch and
  Creative Builds: neutral. **Trade, flagged:** the floor holds fewer
  puddles, so Bloodletting asks less of the tank. Damage taken from it
  falls from 190 to 61 a run (80 seeds). If the pens should press harder,
  raise `BLOOD_DPS` or shorten `BLOOD_EVERY_MS` rather than let puddles
  touch again.
- **Why:** requested by a human ("fix Bloodletting so the way out of one
  pool doesn't cross the next"). Two crew-side tries (escape spots that
  avoid other pools, path costs) did not move the number. Over 80 seeds
  against main after #252: Bloodletting avoidable hits 1.75 -> 0.66 a run
  (-1.09 +- 0.45), clean runs 75 -> 79, deaths 20 -> 5. Rattle Chains rose
  1.00 -> 1.45 (+- 0.40, at the edge of noise); the line-8 count leaves
  Rattle Chains out as a design call. No other mechanic moved beyond the
  noise.
- **Status:** Accepted (requested by a human)
- **Where:** include/ArenaData.h (`BLOOD_GAP`), src/EnemyInstance.cpp
  (`bloodPuddle`)

## 2026-12-16: Toxic Surge's lines land where they were drawn
- **Decision:** the Altar Chosen's Toxic Surge lines now land from the
  spot the Chosen stood on when they were drawn, the tell, not from where
  it has drifted to by then. The crew's workaround of judging the lines
  from the Chosen's current spot (#250) is removed: it reads the drawn
  lines, as a player does.
- **Pillars:** **Clarity: serves.** It resolves the conflict flagged in
  "The crew dodges Toxic Surge's lines where they really land": a player
  who steps out of a drawn line is now safe. Comradery: serves (fewer
  deaths to a dodge that was right). Crunch and Creative Builds: neutral.
- **Why:** requested by a human. Over the same 80 seeds against main
  after #252: Toxic Surge avoidable hits 0.60 -> 0.09 a run, all
  mechanics 55.21 -> 54.62, clean runs 75 -> 76, deaths 20 -> 16. No
  other mechanic moved beyond the noise.
- **Status:** Accepted (requested by a human)
- **Where:** include/Enemy.h (surgeX, surgeY), src/EnemyInstance.cpp,
  src/CrewBrain.cpp

## 2026-12-16: Blood Toll's circle shows its real reach
- **Decision:** the Ringleader's Blood Toll telegraph is drawn at
  TOLL_RANGE (900), the reach it actually hits, instead of a 120 ring at
  its feet. The tint covers most of the screen while it winds up: the
  answer is to heal through it, not to step out.
- **Pillars:** Clarity (serves): a telegraph that drew 120 and hit 900
  read as a dodge nobody could make. Comradery: neutral; the healer's
  job is unchanged. Crunch and Creative Builds: neutral.
- **Why:** requested with the line 8 counting call (Blood Toll is healed
  through, so it is not counted as avoidable). No numbers changed.
- **Status:** Accepted (requested by a human)
- **Where:** src/EnemyInstance.cpp
## 2026-12-16: Line 8 counts only hits a player could dodge
- **Decision:** the instance sim's avoidable-hit count (bar line 8)
  leaves out Unstable Pulse, Blood Toll and Rattle Chains (healed
  through, not walked out of), Crushing Blow and Corrosive Bite on the
  tank (a defensive answers them), and the first two ticks of a Death
  Coil tether on each hero (they land before anyone can react). The
  hits are still recorded, with the verdict "not counted (design
  call)", and still count toward health lost. No gameplay changed.
- **Pillars:** Clarity (serves): line 8 now asks one question, could a
  player have walked away from it. Comradery: neutral; the healer and
  tank answers stay their jobs. Crunch and Creative Builds: neutral.
- **Why:** the call on what counts was the open question behind line 8.
  Over 80 seeds on the same runs: all mechanics 55.2 -> 16.4 avoidable
  hits a run; Death Coil 25.1 -> 9.8 (ticks after the first two, while
  the hero walks out), Crushing Blow 3.3 -> 0.2 and Corrosive Bite
  3.4 -> 0.6 (hits on the other heroes). Still over 1: Death Coil and
  Bloodletting (1.75).
- **Status:** Accepted (requested by a human)
- **Where:** tests/sim_metrics.h, docs/design/SIM_METRICS.md

## 2026-12-16: A ground-zone tick on a hero held by control is not counted as avoidable
- **Decision:** the instance sim's avoidable-damage count (bar line 8)
  judges a ground zone's tick on a hero held by control (stunned,
  snared, grappled, confused) as "locked (CC)", not "stood in it", when
  the control caught them before they could have walked out. A hero who
  had time to leave before they were caught still counts. Nothing in the
  game changed; this is how the sim counts.
- **Pillars:** Clarity (neutral, measurement only): the line 8 number
  should count hits a player could have walked away from. **Flag:** this
  is a counting change, like Isaac's shares and Flaying Sweep before it.
  It moves Acid Splash under the bar by how it is counted, not by how the
  crew plays.
- **Why:** bar line 8. Most Acid Splash ticks left after #251 were one
  tank snared among three puddles: in seed 3, Volgore could not move for
  four seconds and took 18 "stood in it" ticks. Over 80 seeds with the
  same runs (deaths and every other mechanic identical), Acid Splash
  goes from 1.16 to 0.60 avoidable hits a run. Bloodletting is unchanged
  (1.75): none of its hits were on a held hero.
- **Status:** Built, needs review
- **Where:** tests/sim_metrics.h, docs/design/SIM_METRICS.md

## 2026-12-16: Volgore's CPU pilot holds a full-bar leap that would land in a puddle
- **Decision:** the CPU Volgore no longer spends a full fury bar on
  Reaver's Cleave while the spot the leap lands on (beside his target) is
  in an enemy ground zone or a telegraph. He waits for the target to step
  out, or walks in. When he is low or in the red, he still leaps for the
  heal, puddle or not. The crew brain gains a `landHarmed` sensor for
  this. No kit or enemy numbers changed.
- **Pillars:** Comradery (serves): the tank stops eating hits a player
  would see coming. Clarity (serves): the puddles mean what they show.
  Creative Builds (neutral): the leap is unchanged for players. Crunch:
  neutral.
- **Why:** bar line 8. Most avoidable Acid Splash hits were not slow
  walking: the tank walked out of the puddle, then Reaver's Cleave leapt
  him back into it (seed 1, pull 2; six of eight later-tick hits over
  seeds 2-9). The same leap was landing in Bleeder blood pools. Over 80
  seeds: Acid Splash 1.98 -> 1.16 avoidable hits a run, Bloodletting
  3.02 -> 1.75, Hellbrand Puddle 0.20 -> 0.06, every other mechanic within
  noise. Clean runs 77 -> 75 (five wipes against three, on five other
  seeds; no seed wiped in both, which reads as the usual reshuffle, not a
  cause). Holding the leap in every case, the heal included, cut the same
  hits but went 77 -> 74 with 25 deaths, so the heal is kept.
- **Status:** Built, needs review
- **Where:** src/CrewBrain.cpp, assets/ai/crew/Volgore.xml

## 2026-12-16: The crew dodges Toxic Surge's lines where they really land
- **Decision:** the CPU crew judges the Altar Chosen's Toxic Surge lines
  from where the Chosen stands when they land, not where they were drawn.
  The instance sim records each of the three lines as its own danger, a
  band like the game's hit test, so a hit is judged against the line that
  dealt it. No enemy numbers changed.
- **Pillars:** Comradery (serves): fewer crew deaths to a dodgeable hit.
  Crunch and Creative Builds: neutral. **Clarity (conflict, flagged, not
  changed):** the Chosen drifts about 40 px a second while it channels,
  and its lines land from where it is then, not where they were drawn. A
  player who steps out of the drawn line can still be hit. The crew now
  dodges the real lines; the telegraph is still off. Needs a call: land
  the lines from where they were drawn, or keep the Chosen still while it
  channels.
- **Why:** bar line 8. A healer stepped out of the drawn line and was hit
  by the moved one (seed 1, pull 13). Over 80 seeds, Toxic Surge avoidable
  hits drop from 2.88 to 0.57 a run, under the bar. Clean runs 78 -> 77
  and deaths 9 -> 13 (one seed, 29, loses Isaac to poison on pull 16 and
  wipes at the Altar Fiend), within the noise. Every other mechanic is
  unchanged. Judging every line against the first, as a thin cone, read
  most of these hits as walk-ins; they were heroes inside a line who did
  not get out.
- **Status:** Built, needs review
- **Where:** src/CrewBrain.cpp, src/EnemyInstance.cpp,
  src/EnemySystem.cpp, include/HealthLedger.h, tests/sim_metrics.h

## 2026-12-16: Isaac's shares of a crewmate's hit are marked shared
- **Decision:** the health Isaac takes for a crewmate (Intercession takes
  the whole heavy hit, Martyr's Vow a share of every hit) is now dealt as
  a shared hit, as Share the Load's already is. So the combat log shows it
  as shared rather than as "other", and Share the Load does not pass it on
  a second time. The instance sim no longer judges a shared hit by where
  Isaac stood. No numbers changed.
- **Pillars:** Clarity (serves): the log says what happened, Isaac paying
  for the tank. Comradery: neutral (the save works as before). Crunch and
  Creative Builds: neutral. A Share the Load carrier next to a vowed Isaac
  no longer takes a cut of Isaac's share; that combination was never
  designed, and passing one ally's sacrifice on to a third is what the
  shared flag is there to stop.
- **Why:** bar line 8 (one avoidable hit or fewer per mechanic). The sim
  counted Isaac's shares as hits he walked into: 32 of his 40 Crushing
  Blow "walk-ins" were 7.2-damage Vow shares, and his full-size Corrosive
  Bites were Intercessions. Over 40 seeds, avoidable hits drop from 70.9
  to 63.0 a run, on every mechanic (Bloodletting 5.2 to 3.4, Crushing Blow
  4.8 to 3.9, Corrosive Bite 4.0 to 3.3). Runs are the same: 40/40 clean,
  1 death in both.
- **Status:** Built, needs review
- **Where:** src/CharacterKits.cpp (Isaac), tests/sim_metrics.h,
  docs/design/SIM_METRICS.md

## 2026-12-16: Isaac saves himself before he is low, not after
- **Decision:** the CPU Isaac casts Sanctuary on himself when he is the
  crewmate in most danger, under 50% health and under 6 s from death at
  the rate he is losing health, if no save went on him in the last 4 s.
  Before, his Sanctuary waited for under 30% or under 2 s to death,
  whoever was in danger. No kit numbers changed.
- **Pillars:** Comradery (serves): with permadeath, the healer falling
  first ends the run for everyone. Every wipe classified so far began
  with Isaac dying. Crunch and Creative Builds are untouched: this is CPU
  behaviour, not tuning. Clarity: neutral.
- **Why:** bar line 7 (crew mistakes fixed). The one wipe left with #246,
  seed 12, began with Isaac at 46% with 12 Wound stacks starting a long
  heal beside the tank. The Overlord's slam took him to 19% and stunned
  him, and he died stunned with every save ready (docs/design/WIPES.md).
  With the change, seeds 1-48: 48/48 won (was 47/48), deaths 5 -> 1,
  no wipes. The 2026-12-14 note rejected treating any low ally as in
  danger because it spent the saves early; this applies only to himself
  and still needs damage coming in.
- **Status:** Built, needs review
- **Where:** `assets/ai/crew/Isaac.xml` (Sanctuary (himself, falling)),
  `src/CrewBrain.cpp` (`dangerSelf`)

## 2026-12-16: The crew walks out of a Death Coil tether
- **Decision:** A CPU hero tethered by the Brood Overlord's Death Coil now
  walks straight out of its reach (520 px, to 580 from the Overlord,
  turning up to 90 degrees around a wall) to snap the tether, as a player
  would, then waits outside until the coil ends. Before, the crew's dodge
  only looked 240 px around a hero and left out any harm it could not
  clear in that step, so the whole crew stood tethered for the full 8 s of
  both coils. No enemy numbers changed.
- **Pillars:** Clarity (serves): the crew answers the mechanic the way its
  telegraph asks, so a human learns the answer by watching. Comradery
  (serves): the healer is no longer topping up eight seconds of avoidable
  ticks on everyone.
- **Why:** Bar line 8 ("one avoidable hit or fewer per mechanic"). Death
  Coil was the worst mechanic by far: 111 avoidable hits a run on main
  (20 seeds), 27.9 with this change. Each tether tick (every 0.5 s)
  counts as a hit, so the walk out still costs about three ticks per hero
  per coil; getting under one would need the crew to dash (a step over
  22 px in a tick snaps it at once), which is later work. Wins
  unchanged: 19/20 seeds (the one wipe moved from seed 9 to seed 12,
  pull 11) and 47/48 over seeds 1-48 (main also 47/48).
- **Status:** Built, needs review
- **Where:** `src/CrewBrain.cpp` (`CrewBrain::dodge`)

## 2026-12-16: The dungeon HUD names the segment, without the arena's prompts
- **Decision:** In an instance run the header names the segment you are in
  (THE YARD, THE BROOD PENS, THE ALTAR APPROACH, from the doors opened)
  instead of THE YARD all run. The arena's "Carrying N scrap: bank it in
  the ring around the ship" line and the DAYBREAK "Go anywhere. Night
  falls where you stand" banner no longer show there.
- **Pillars:** Clarity (serves): the screen says where you are and drops
  instructions for systems the dungeon doesn't have (INSTANCE_0.md: scrap
  banking and night are off for now).
- **Why:** Found while checking the bar's "rooms read as a place" line on
  main. Scrap still drops in the dungeon; whether it should is a separate
  question for a human (it no longer tells you to bank it).
- **Status:** Built, needs review
- **Where:** `src/ArenaHud.cpp`, `src/MatchDirector.cpp`,
  `assets/text/en.txt` (`hud.instance.*`)

## 2026-12-16: TAUNTED over a taunted enemy
- **Decision:** While an enemy is taunted, the word TAUNTED sits over it
  (14 px, white), popping in larger for 0.35 s when the taunt lands. Before, the only sign was a thicker white edge on the
  5 px "who it's on" diamond.
- **Pillars:** Clarity (serves): the Defender's taunt reads in the fight,
  for them and for the crew. Comradery (serves): the crew sees the tank
  take the enemy off them. Clutter: one word per taunted enemy, only while
  the taunt lasts (Volgore's hook: one enemy, 3 s).
- **Why:** The ready-to-show bar asks to show Volgore's taunt; on main it
  could not be seen in a screenshot. White, not the taunter's crew colour:
  for a tick after the taunt the enemy's target can still be the hero it
  was on, and the word showed in their colour. Rejected: a tether line from enemy to
  taunter (the hook already draws its chain, and a second line would clash
  with beams and telegraphs).
- **Status:** Built, needs review
- **Where:** `src/ArenaView.cpp`, `assets/text/en.txt` (`enemy.taunted`)

## 2026-12-16: The down screen says how you come back
- **Decision:** When a hero goes down, the screen now says "Only Isaac's
  Rekindle (his battle rez) can raise you. Otherwise you are out until the
  next run." and the crew's PLAYER DOWN banner says "Only Isaac's Rekindle
  can raise them". Before, both told players to stand over the body to
  revive and promised a return "next round".
- **Pillars:** Clarity (serves): the text matches the rules (permadeath,
  one battle rez). Comradery (serves a little): it names who can save a
  fallen crewmate, so the healer knows it is on them.
- **Why:** Found while checking the ready-to-show bar's death-recap line on
  main: the old arena text survived the move to permadeath and the dungeon
  has no rounds.
- **Status:** Built, needs review
- **Where:** `assets/text/en.txt` (`down.how_to_revive`,
  `banner.player_down.sub`)

## 2026-12-16: The dungeon plays trash music per segment and each boss's own
- **Decision:** In Instance 0, after First Contact, each segment plays its
  own trash playlist (`yard.trash`, `brood_pens.trash`, `altar.trash`,
  from the doors opened), and a boss in a fight plays its own playlist
  (`juggernaut.boss`, `overlord.boss`, `colossus.boss`,
  `altar_fiend.boss`, else `boss`), cutting in over First Contact. Once a
  boss joins the fight its music holds until it dies (bosses step out
  between phases; the Brood Overlord does), then 8 s more before the trash
  music returns.
  Stand-ins from the old biome tracks fill every key until Noah's tracks
  arrive; the importer takes his folders (`The Yard`, `Iron Juggernaut`,
  ...) with no renaming.
- **Pillars:** Clarity (the music says where you are and that a boss is
  up, so a fight's start reads without looking at the HUD).
- **Why:** The ready-to-show bar asks that "trash and bosses play Noah's
  music", with his tracks due Thu. Before this the dungeon played First
  Contact, then the landing playlist for the whole run: the dungeon has
  no biomes, so the arena's place rules never changed track and no boss
  track ever played (the dungeon's boss fights are pulls, not the arena's
  BossFight phase). A boss counts as fighting while it chases or attacks;
  the stand-ins are placeholders, not a choice of tone.
- **Status:** Accepted (requested by a human)
- **Where:** `src/MusicDirector.cpp`, `src/MusicSystem.cpp`,
  `assets/music/music.txt`, `tools/music/import_music.py`,
  `docs/design/MUSIC.md` ("The dungeon"), `tests/test_music_director.cpp`

---

## 2026-12-16: The browser link opens the dungeon
- **Decision:** The browser build (the GitHub Pages link) now plays the
  Instance 0 dungeon run with the CPU crew, the same as the native
  `--embedded --instance`. Before, it opened the old planet arena.
- **Pillars:** Clarity (serves): a friend who opens the link plays the game
  the team is showing, not an older mode.
- **Known cost:** the download is large (about 380 MB of assets, mostly
  sprites and music), so the first load is slow. Trimming it is later work.
- **Status:** Accepted (requested by a human).
- **Where:** `src/wasm_client_main.cpp`; PR #240

## 2026-12-16: One page on your role, and a way back
- **Decision:** After Confirm (or Lock in, co-op) on hero select, one page
  tells you your role: your job in one line, four tips on how to do it,
  your role's moment (CLEAN PULL, SAVE, OPENING BURST, PLAY MADE: the same
  banners the game shows) and who plays the other three roles (CPU heroes
  marked). It has two buttons: **Back to hero select** and **Into the run**.
  In an instance run, the pause menu adds **Change hero** (give up your
  place and pick again; alone, the run starts over) and **Restart run**
  (from the entrance, for the whole crew; only the host can, others see it
  greyed with why).
- **Pillars:** Comradery in Competition (serves): the page frames every
  role as what it does *for the crew*, and names the moment that shows it.
  Clarity (serves): a new player knows their job before the first pull.
  Creative Builds (neutral): the page is about the role, not the kit, so it
  doesn't steer builds. Crunch (neutral).
- **Note:** the tips are written from `ARCHETYPES.md` and the role-moment
  rules, not from playtests; they are text in `assets/text/en.txt`
  (`role.*`), easy to change.
- **Status:** Accepted (requested by a human).

## 2026-12-16: Rejoin mid-run keeps your place
- **Decision:** A player who drops out of a run (crash, closed window, lost
  connection) gets their hero back by launching the client again. The server
  hands each client a token when it connects; the native client keeps it in
  `~/.gambit/rejoin_token` (one per couch slot) and shows it on the next
  launch. While the player is gone, their hero stays in the run, flown by the
  CPU crew brain, for up to five minutes; after that, or once the run ends,
  the hero leaves as before. A rejoining client lands straight in play on the
  same hero, with its health, cooldowns, items and meters intact.
  - Leaving to the menu on purpose is not a drop: that hero is not held.
  - Not yet: reconnecting inside a running client (it must be relaunched),
    and the browser client (it doesn't keep a token, so it joins fresh).
- **Pillars:** Comradery in Competition (serves): one player's bad
  connection no longer costs the crew a hero, and their score and place on
  the meters wait for them. Clarity (neutral): the CPU flies the held hero
  the way it flies any crew member, so the party frames don't change.
- **Status:** Accepted (requested by a human).

## 2026-12-15: Meter windows you arrange yourself
- **Decision:** Every meter window has a collapse arrow at the left of its
  header (header only, one click) and a window menu (the dots at the
  right, or a right click anywhere on it): **Duplicate** (a copy right
  after it, so two views of the same stat or segment can sit side by
  side), **Collapse/Show the bars**, **Unlock/Lock** and **Close**.
  Close is greyed out on the last window ("The last meter window stays
  open"). An unlocked window gets a dashed gold edge and a resize grip;
  it can be dragged anywhere and resized, and it keeps that place and
  size once locked again. Windows never moved stay stacked under the
  scoreboard and close up when one leaves the stack. Layouts are not
  saved between sessions yet.
- **Pillars:** Clarity serves: each player puts the numbers they care
  about where they can read them and collapses the rest, and the dashed
  edge says plainly when a window will move. Clarity trades a little: a
  player can now cover the fight with meters; the default layout still
  sits out of the way under the scoreboard. Comradery, Creative Builds
  and Crunch: neutral.
- **Why:** Noah asked for duplicate, collapse, close (unless it is the
  last window) and lock/unlock with move and resize. The four window
  actions sit in one small menu rather than four header icons, because
  the 220 px header already holds the stat and the segment clock, the
  two things clicked most; collapse keeps its own arrow because it is
  the one used mid-fight.
- **Status:** Accepted (requested by a human)

## 2026-12-15: Meters you can point at any number
- **Decision:** The meters under the scoreboard become windows. Each
  window shows one stat, picked from its header: Damage done, DPS,
  Healing, HPS, Damage taken, Threat or Interrupts (the list is a table,
  so more can follow). Its other header button switches between the
  **Current fight** (from the first number after 5 s of quiet; it stays
  up, frozen, until the next fight) and **Overall** (the whole run; its
  clock and rates count fight time only, not the walk between pulls).
  Hovering a hero's bar lists the sources behind the number with their
  share: for damage, healing, threat and interrupts the abilities that
  did it (plus "Passives and other" and "Poise breaks"); for damage taken
  the enemy and mechanic that dealt it. Two windows open by default,
  Damage done and Healing, as before. Numbers come from the server's
  combat ledger (the one the sim reads) since the run started, so every
  client shows the same totals; damage taken comes from the combat log.
  Duplicating, collapsing, closing and moving windows come next.
- **Pillars:** Clarity serves: who is doing what, and why, is a hover
  away, and the tank can see their threat and the kicker their stops.
  Comradery serves, carefully: the meter shows each role's own work
  (heals, threat, interrupts, damage taken), not only damage, so a good
  healer or kicker is seen too. It trades a little: a damage meter invites
  comparing, and the pillar says never deny each other's fun. The
  defaults (your damage and the crew's healing) keep that as it was.
  Creative Builds serves: hovering shows which buttons carry a build,
  so players can learn and compare builds. Crunch: neutral.
- **Why:** Noah asked for a per-window stat switch (healing, damage,
  DPS, damage taken, threat, interrupts, maybe more), current-fight and
  overall segments, and a hover that shows the sources. HPS was added as
  DPS's pair. The server sends each hero's ledger by ability about twice
  a second, only when it moved (MeterLedgerPacket), rather than tagging
  every damage event with its ability. Interrupts count every enemy cast
  a hero stopped, hard (kick, break) or soft (stun, knock), as the
  ledger does.
- **Status:** Accepted (requested by a human)

## 2026-12-15: Co-op hero select, chosen together
- **Decision:** With two or more people in the lobby, everyone stays on
  the hero select screen until the host starts. Each person sees, live,
  what the others are looking at (an outlined tag, "P3?"), holding (a
  filled tag, "P2") and have locked in ("P1 IN"), on the portraits and in
  a crew row under the grid ("P1 (host, you): Locked in: Volgore", "P2:
  Holding Mina", "P3: Looking at Isaac"). Each player has a colour by
  slot, and the host is always P1. Confirm becomes **Lock in**, then
  **Change hero**. The host's **Start run** sits beside it, enabled once
  their own pick has landed; everyone else reads "Waiting for P1 (the
  host) to start the run". On Start, everyone locked in goes in together.
  Anyone still choosing stays on the screen and drops in at the ship when
  they lock in, and empty roles fill with CPU heroes, as before. Alone,
  nothing changes. The in-world lobby panel (#231) stays for a player who
  locked in alone and was joined later.
- **Pillars:** Comradery serves: picking is done together; you see a
  friend eyeing the Striker before you take it, and nobody is dropped
  into the crash alone. Clarity serves: who is who, who is ready and who
  starts is on screen. Creative Builds serves a little: the crew can see
  the roles fill and talk about a line-up before anyone commits. Crunch:
  neutral.
- **Why:** Noah asked for a character select screen where everyone sees
  each other's hover and selection, and the host starts from it. Players
  have no names yet, so they are P1 to P4. Rejected: showing only locked
  picks (the asked-for part is seeing people choose), and letting anyone
  start (one click would pull a friend in mid-read). A locked-in player
  cannot click other portraits until Change hero, so a tag never claims
  something they are not holding. The portraits are still small (40 px on
  a 720 px screen): the grid's height is shared by the 15 kits in
  development. Not changed here.
- **Status:** Accepted (requested by a human)
- **Where:** `src/UISystem.cpp` (`renderCharacterSelect`),
  `LobbyCursorPacket` (`include/NetworkProtocol.h`),
  `src/ServerGameState.cpp` (relay, sent on join), `src/ArenaClient.cpp`
  (`lobbyCursors`), `assets/text/en.txt` (`lobby.*`),
  `tests/test_network_protocol.cpp`.

## 2026-12-15: The host starts a co-op run
- **Decision:** With two or more people connected, the lobby no longer
  starts the run when everyone has picked. The host (whoever has been
  connected longest; if they leave, the next one) sees "YOU'RE THE HOST"
  and a **Start run** button (R works too), enabled once they have picked
  a hero. Everyone else sees "WAITING FOR THE HOST: Isaac (the host)
  starts the run". The host can start before everyone has picked: anyone
  still choosing drops in at the ship when they pick, as late joiners
  already do. Alone, nothing changes: the run starts as soon as you pick.
  The black "about to start" hold the client shows after picking now
  happens only when alone, so in co-op the lobby (and the button) stays
  on screen.
- **Pillars:** Comradery serves: nobody is pulled into the crash while a
  friend is still reading kits, and the crew can talk before the run; one
  slow picker cannot hold everyone hostage either, because the host can
  go and they drop in late. Clarity serves: everyone sees who starts it
  and what they are waiting for. Crunch and Creative Builds: neutral.
- **Why:** Rejected: everyone readying up (one AFK player blocks the
  whole crew), and a countdown once everyone has picked (still starts
  before people have talked). The host is the lowest client id, so it
  needs no election and passes on cleanly when they leave. Solo keeps the
  auto-start, since one more click there buys nothing.
- **Status:** Built, needs review
- **Where:** `src/MatchDirector.cpp` (`updateLobby`, `onReady`,
  `hostId`), `MatchStatePacket::hostId`, `src/ArenaHud.cpp` (`drawLobby`),
  `src/ArenaIntro.cpp` (the hold), `tests/test_character_swap.cpp`,
  `tests/arena_sim.cpp` (managed crew).

## 2026-12-15: Death recap and a combat log
- **Decision:** When your hero goes down, under "YOU ARE DOWN" a box says
  what did it ("Downed by Iron Juggernaut: Rivet Spray") and lists the
  last 6 s, newest first: each hit's amount, mechanic, enemy and the health
  left, with heals in green. **L** opens a combat log, a window you can
  scroll back through: every hit on a hero (named), every down, and heals
  if you tick them. It shows only you by default and the crew with one
  click. The server now sends each hit on a hero with the enemy's and
  mechanic's names (a new CombatLog packet); mechanic names come from the
  telegraphs the enemies already note.
- **Pillars:** Clarity serves: a death you can read is one you can learn
  from, and "what hit me" was the question the wipe review needed a
  debugger to answer. Comradery serves a little: the crew view shows who
  is taking what, so a healer can see why a tank fell. Crunch and Creative
  Builds: neutral. Clutter: the recap shows only while you are down, and
  the log only when opened.
- **Why:** Rejected: building names from the existing damage numbers (they
  carry no attacker or mechanic), and a fixed mechanic-id table (names come
  from many places; a table would drift). Names travel as text, cut at 23
  characters.
- **Status:** Built, needs review
- **Where:** `include/NetworkProtocol.h` (CombatLogPacket),
  `include/HealthLedger.h` (names kept), `src/AbilitySystem.cpp`,
  `src/ServerGameState.cpp`, `src/ArenaClient.cpp`, `src/ArenaHud.cpp`,
  `assets/text/en.txt`; PR (combat log)

## 2026-12-15: The crew steps out of harm the way a player would
- **Decision:** Six fixes to how the CPU crew dodges, from the review of
  every wipe in the 48-seed deaths-on batch (`docs/design/WIPES.md`). No
  enemy numbers changed.
  1. Out of a telegraph, a hero does not walk back through it to reach
     their spot.
  2. While dodging, a held button cannot start a new cast.
  3. A hero planted by a cast costs the walk out at walking pace (a move
     cancels the cast), not at speed 0.
  4. A dodge blocked by a body for 250 ms tries another way out.
  5. Toxic Surge's lines are judged as the 45-wide bands they are, not as
     thin cones.
  6. A dodge to a spot 40 away sets off at once.
- **Pillars:** Clarity serves: the fights' telegraphs now mean to the CPU
  crew what they mean to a player, so the sim measures the fights, not the
  crew's blind spots. Comradery serves a little: a CPU crewmate in a human
  crew no longer dies to a cone it was already out of. Strategic Crunch and
  Creative Builds: neutral.
- **Why:** All five wipes began with Isaac dying to something he could
  have walked out of; none was the fight winning. Classed and fixed one by
  one, never by making enemies weaker. Clear counts were not the goal.
  Measured (48 seeds, deaths on): clears 43 to 47, hero deaths on pulls 21
  to 5, wipes 5 to 1 (the one left is not yet classified). Caveat: the sim's
  difficulty reads lower now, because the crew stops dying to its own
  mistakes; any earlier tuning judged against the old numbers was judged
  against a weaker crew.
- **Status:** Built, needs review
- **Where:** `src/CrewBrain.cpp`, `docs/design/WIPES.md`,
  `tests/arena_sim.cpp` (finer crew trace), PR (wipe review)

## 2026-12-14: Each role's moment is called out on screen
- **Decision:** the server notices three moments, and every client shows
  each one as a banner and a floating word over the hero, coloured by
  role:
  - **OPENING BURST** (Striker, orange): when a fight starts (an enemy
    engages after 3 s with none), the crew's most damage in its first 6 s,
    if a Striker did it and it is at least 300. "Mina: 1498 damage in the
    first 6 s."
  - **CLEAN PULL** (Defender, steel blue): within 6 s of the start, every
    enemy of the packs in the fight (3 or more) is on one Defender. "Volgore
    has all 5 in 3.1 s."
  - **SAVE** (mint): the game's existing save rule (a hit that would have
    downed an ally, survived thanks to another hero's prevention or
    healing). "Isaac kept Mina standing." It was only a number on the
    scoreboard before.

  Each fires at most once a fight (saves keep their own cooldown), so they
  stay rare.
- **Pillars:** Comradery serves: it makes individual contribution visible,
  and all three moments are ones that help the crew ("when I win, we
  win"). The burst is the only one that ranks, and it names only the
  Striker, never who did less. Clarity serves (who did what, where), with
  a small clutter cost: a banner can stack with PLAY MADE and boss
  banners. Crunch and Creative Builds are neutral.
- **Why:** asked for Friday's demo: "make each role's moment visible:
  Mina's opening burst, Isaac's saves, Volgore's fast pulls." Checked in a
  recorded instance run (240 s, Volgore autoplay): three clean pulls and
  three opening bursts fired, and the banner and word read over the fight.
  No save happened in that window, so the save banner was not seen on
  screen (same code path). The thresholds (3 s, 6 s, 300, 3) are
  presentation, not tuning: no number of the game changed.
- **Status:** Built, needs review
- **Where:** `src/AbilitySystem.cpp` (`updateRoleMoments`, the save
  site), `include/ArenaData.h` (ROLE_*), `include/NetworkProtocol.h`
  (GameEventKind::RoleMoment), `src/ArenaClient.cpp`, `assets/text/en.txt`

## 2026-12-14: Zephyr stops the Overlord's whole Toxic Atrophy chain himself
- **Decision:** the CPU Zephyr plays the Brood Overlord's Toxic Atrophy
  chain (three 2 s casts) as one kick and two poise breaks:
  - **Before the chain:** he fills the boss's poise bar (300) to just short
    of a break. He holds off any Thunderbolt that would break it before the
    first cast.
  - **During a cast:** he pours poise into it (Pressure Drop, Thunderclap,
    Thunderbolt). He kicks with Stolen Breath only late in a cast (0.4 s
    left) that no break will reach, counting a bolt already on its way.
  - **Between casts:** he never breaks the bar (that stops nothing), and he
    starts no Gale that would land after the cast ends.

  No enemy or kit number changed. The thresholds are the pilot's own
  (`zephyrInput`: ATROPHY_*).
- **Pillars:** Clarity (the chain's banner says "kick each one", and now
  the crew's Playmaker answers it). Comradery (his breaks and kick spare
  the whole crew three Atrophy hits and their poison; "when I win, we
  win"). Creative Builds (the answer uses the kit's poise system, not only
  the kick button).
- **Correction to the entry below ("Zephyr keeps Stolen Breath..."):**
  its "a third stop is out of his reach" was measured with a sim bug.
  Zephyr's Rising Gale stayed locked on a dead mob after the sim's
  between-pull reset, so he had no Gale or Thunderbolt at the Overlord
  (#226). With his kit working, a Thunderbolt is about 70 poise and the
  crew chips about 13 a second, so two breaks fit inside one chain.
- **Why / numbers:** 48 deaths-on seeds each, on top of #226. Atrophy
  casts stopped went from 91/157 (58%) to 133/159 (84%). Overlord fights
  with every cast stopped went from 3/46 to 22/46. Full clears stayed at
  43/48 (Overlord wipes 1 to 1). Not every chain yet: when the bar is low
  at the first cast, or a crewmate's chip breaks it in a gap, one cast
  still lands.
- **Status:** Built, needs review
- **Where:** `src/CrewPilot.cpp` (`zephyrInput`, the Atrophy block);
  `tests/arena_sim.cpp` (GAMBIT_SIM_ATROPHY)

## 2026-12-14: The mini-map draws the dungeon
- **Decision:** in an instance run the mini-map follows the hero (2,400
  px around them) instead of centring on the ship. It draws the instance's
  floor: lit where the crew has been, dim where it has not; walls and void
  stay dark. The whole floor shows from the start. The ship sits where it
  really is (at the route's start). The three bosses always show, as
  purple markers, pinned to the rim when they are off the map, so they
  point the way.
- **Pillars:** Clarity: "the mini-map just looks black the whole time,
  never shows the dungeon map" (2026-12-14 demo review), and "are the
  other two bosses on the map?". The planet's rule (unexplored land is
  blank, to be found by going) is kept for the planet. An instance's route
  is known in advance, as in the genre's dungeons, so there is nothing
  to discover there.
- **Why:** the planet code skipped every cell with no region (the sea),
  and the instance map has no regions, so nothing was drawn. Centring on
  a ship 10,000+ px behind also shrank the map to nothing.
- **Status:** Built, needs review
- **Where:** `include/ArenaMinimap.h`, `src/ArenaHud.cpp` (drawMinimap),
  `tests/test_arena_minimap.cpp`

## 2026-12-14: Live damage and healing meters
- **Decision:** a meter panel under the scoreboard (top right) shows,
  for the current fight, each hero's damage and healing: total and per
  second, as bars in the hero's frame colour, highest first, you in
  gold. A fight starts at the first damage or healing after 5 s of quiet;
  the clock is gold while it runs, and the last fight stays up, greyed,
  until the next one starts. Healing counts heals on others and on
  yourself, so Volgore's self-sustain shows. The server sends each hero's
  run totals in the match state; the client splits them into fights. The
  demo recordings capture the window, so they show it too.
- **Pillars:** Clarity: "I'm not seeing any meters to get live feedback
  on your numbers" (the 2026-12-14 demo review). Comradery in Competition
  trade: a meter is a ranking, and rankings can turn a crew on its
  weakest player. It is per fight, not per run, and shows healing next
  to damage, so a support player's work is visible too. Worth watching
  in playtests.
- **Why:** players of the genre expect meters, and they are how a
  playtester checks a build (Creative Builds) against the sim's numbers.
  Rejected: a pop-up summary after each pull (not live), and
  run totals only (a bad pull hides in a long run).
- **Status:** Built, needs review
- **Where:** `src/ArenaHud.cpp` (drawMeters), `include/NetworkProtocol.h`
  (`MatchPlayerState::damageDone`, `healingDone`), `src/MatchDirector.cpp`
## 2026-12-14: Cleanse credit counted once; saves made rare (#198)
- **Decision:** two scoring fixes on damage prevented. (1) Cleansing a
  Wound or Poison credits at most what it would still have dealt, and each
  stretch of its life only once: the credit looks ahead at most 3 s
  (`CLEANSE_HORIZON_MS`, was the whole remaining duration), remembers per
  target and debuff how far ahead it has already credited (and with how
  many stacks), so a second cast, or a refresh before the timer runs out,
  only scores the new stacks or the new time, and it never exceeds the
  target's health. (2) A save needs the hit to leave the crewmate under 40%
  of their health (`SAVE_BELOW_FRACTION`), and the per-crewmate cooldown is
  10 s (was 8). `SAVE_SCORE` stays 100. Winger par moved with Isaac's score:
  `ROLE_PAR` Winger 25300 -> 20000 (others unchanged).
- **Pillars:** Comradery in Competition: "when I win, we win" only holds if
  the score is the help given, not a counter that runs up on its own;
  Isaac's cleanse was 16k HP a run against 6.3k HP of Wound and Poison that
  ticked, and 37 saves a run were noise. Clarity: a save is a moment you
  can point at. Trades a little against Strategic Crunch for the healer
  (cleansing is worth less, so it is a closer call against healing).
- **Why:** instance sim, 20 seeds. Isaac cleanse prevented HP 16k -> 11.7k
  (credit once, 6 s horizon) -> 7.5k (3 s horizon; Wound and Poison ticks
  that landed: 7.2k); saves 37 -> 0.45 (under 25%) -> 1.2 (under 40%, 10 s);
  prevented points 4826 -> 3505; Isaac raw score 25.3k -> 20.0k, so his
  Rating at the old par would be 79%. Par is set to the new Winger mean
  (the old par was about the old mean). Rejected: lowering `SAVE_SCORE`
  (the rate was the problem, not the size).
  Not re-measured: the top-by-Rating split with the new par (it was Zephyr
  11, Mina 5, Volgore 4, Isaac 0 of 20 at the old par).
- **Status:** Built, needs review
- **Where:** `src/AbilitySystem.cpp` (`creditCleanse`, saves),
  `include/ArenaData.h`, `tests/test_damage_prevented.cpp`, PR #198

## 2026-12-14: Volgore takes back what is on his allies
- **Decision:** three changes to the CPU tank (Volgore):
  1. The arena duty "stand in the Behemoth's path to the ship" no longer
     fires on instance mobs. The Yard Hulk is built on the Behemoth, so
     the tank parked beside a Hulk asleep in its camp (up to 1,400 px
     away) while a pack ate the backline. That is the demo's "Volgore ran
     on and never pulled them off".
  2. His target choice puts any enemy on a crewmate that he does not
     hold (his threat on it is below its top) ahead of the rest (+900),
     from up to 1,400 px instead of 800, if it is within 500 px of that
     crewmate. He hits those first, because his hits build threat fast.
  3. Chain Hook (his taunt) peels only what hitting cannot take back:
     a mob on an ally that is out of his swing, or on an ally under half
     health. Before, it fired on any loose mob, even one in his swing.
- **Pillars:** Clarity: the tank visibly answers a pack on the backline.
  Comradery: the backline's mistake is the tank's to fix, not a wipe.
  No change to enemy damage (the review left that open on purpose).
- **Why:** from the 2026-12-14 demo review ("he should prioritize hitting
  mobs he doesn't have the highest threat on"). Traced in the real client
  with `--autoplay`: the pack that a ranged hero pulled stayed on her for
  about 35 s; now the tank has all but one off her in about 13 s.
  Instance sim, 48 seeds with deaths on: wins 35 to 38, mob time on the
  tank 73.6% to 77.2%, hero deaths in pulls 63 to 49. Walk check 8/8.
  The add pick-up range was tried at 1,400 px and reverted: it sent him
  after a far camp and back.
- **Status:** Built, needs review
- **Where:** `src/CrewPilot.cpp` (focus scoring, Behemoth blocking),
  `src/CrewBrain.cpp` (`hookable` sensor, `GAMBIT_CREW_TRACE`),
  `assets/ai/crew/Volgore.xml`

## 2026-12-14: A server-driven hero runs, not slides
- **Decision:** your own hero's walk animation and facing follow the
  server's velocity when your keys are not moving you but the server
  is. That happens with `--autoplay`, which every demo uses: the server
  pilot drives the human hero, the client predicts no movement, and the
  hero slid along in its idle pose. Hand play is unchanged (your keys
  still lead).
- **Pillars:** Clarity: the demo is how the team reads the game, and a
  sliding hero reads as broken.
- **Why:** from the 2026-12-14 demo review. Checked in a recording of the
  opening walk: the run cycle plays.
- **Status:** Built, needs review
- **Where:** `src/ArenaView.cpp` (drawPlayer)

## 2026-12-14: Isaac's saves fire on low health, not only on a short time to death
- **Decision:** the CPU Isaac's Sanctuary on the ally in danger now
  goes out under 30% health whatever the time to death says. Before,
  it waited for under 2 s. It also goes out under 20% even if a lesser
  save (a Martyr's Vow) went on them in the last 4 s. Last Light: under
  20% (was 15%), or under 12% after another save. Martyr's Vow: under
  40% health as well as under 5 s to death. A fix in the brain: a save
  cast before a blow lands (Intercession, a Sanctuary or Vow before a
  hit) no longer marks whoever is in danger at that moment as saved. It
  marks only the ally it went on. Until now, the ally in danger could
  be someone else entirely, and got no save for 4 s. The cleanse
  threshold is unchanged, as the director asked.
- **Pillars:** Comradery (a healer whose big buttons sit ready while a
  friend dies is the opposite of "when I win, we win"). Clarity is
  untouched. This is CPU behaviour, not tuning: the kit's numbers are
  the same.
- **Why:** over 48 deaths-on seeds, 11 of Isaac's own 17 deaths came
  with Sanctuary or Last Light ready. A trace showed why. Wound and
  Poison drip slowly, so time to death reads as several seconds right
  up to the last burst. And after one save, the 4 s "saved" mark kept
  the others in the pocket while he went from 28% to 0. With the
  change, over the same 48 seeds: deaths 79 -> 63, Isaac's own 17 ->
  12, of them with a save ready 11 -> 4, crew deaths after Isaac fell
  43 -> 32, Overlord wipes 3 -> 3, gate-room wipes 5 -> 2, full clears
  31 -> 35 (within the noise of 48 seeds, about +/- 7). Not fixed:
  ally deaths with Isaac alive but out of his 480 px reach (13, the
  same), and 5 in reach with a save ready, some of them a burst of
  40% or more in under a second. Tried and rejected: treating any ally
  under 8 s x their health share as in danger (low is danger even with
  nothing hitting them). It spent the saves early: 29/48 clears, 6
  Juggernaut wipes against 1. Applied only under 20% health, it changed
  no decision in 48 seeds.
- **Status:** Built, needs review
- **Where:** `assets/ai/crew/Isaac.xml` (Martyr's Vow, Sanctuary, Last
  Light), `src/CrewBrain.cpp` (the saved mark)

## 2026-12-14: The Overlord's Toxic Atrophy gets a named cast bar
- **Decision:** while the Brood Overlord casts Toxic Atrophy, a 180 px
  violet bar in a silver frame shows over it, on a dark plate, with
  "TOXIC ATROPHY - INTERRUPT". It uses the Hexer's hard-cast look,
  which means only an Interrupt stops it. When it is kicked or broken,
  "INTERRUPTED" shows for 0.9 s, as over a Channeler. The bar stays on
  screen under the zone panel when the boss's head is above the top
  edge. Before, the cast was only a 90 px ring at its feet, often
  behind the crashed ship, and its kick showed for one tick. The
  target frame's cast bar now says Toxic Atrophy, not "RALLY".
- **Pillars:** Clarity: dangerous attacks are telegraphed, and every
  stop gets feedback. It was asked for so the chain can be judged in a
  demo clip.
- **Why:** frames from the B2 demo clip showed no sign of the chain.
  The Overlord is tall enough that its head, where enemy cast bars
  go, is above the screen. Checked in a 60 s clip at
  `GAMBIT_START_AT=B2_brood_overlord`: cast 1 at 0:14 with its bar,
  "INTERRUPTED", then cast 2's bar filling. Gameplay is unchanged: the
  0.9 s timer the server now counts down on the Overlord was set by
  every kick already and read by nothing.
- **Status:** Built, needs review
- **Where:** `src/ArenaView.cpp` (drawOverhead), `src/ArenaHud.cpp`
  (target frame), `src/EnemyBoss.cpp` (updateOverlord),
  `world.cast.atrophy` in `assets/text/en.txt`

## 2026-12-14: Zephyr keeps Stolen Breath for the Overlord's Toxic Atrophy chain
- **Decision:** the CPU Zephyr holds Stolen Breath for the Brood
  Overlord's Toxic Atrophy chain from 8 s before it is due (its
  cooldown) until the chain ends, and kicks the Overlord's cast ahead of
  any other. With Stolen Breath cooling during the chain, he pours his
  poise tools (Pressure Drop, Thunderclap, Thunderbolt) into the cast
  for a break. And his key presses no longer fire Stolen Breath by
  accident. On a twelve-slot kit the server counts Shift held on the
  last two ticks into a new press. A plain Thunderbolt one tick after a
  Shift chord (Pressure Drop) therefore came out as Stolen Breath too,
  wasted on whatever stood near his aim. That was 245 of his 391
  Stolen Breaths over seeds 1 to 8. He now lets Shift up for a tick first
  (`Crew::pressKeys`). No design change: the Overlord, its chain and
  Zephyr's kit are as they were.
- **What his kit cannot do (8 s cooldown, casts 2.7 s apart):** the
  chain is three 2.0 s hard casts with 0.7 s between them, so a cast
  starts every 2.7 s. A kick ends a cast at once, so kicking only
  speeds the chain up. Kick cast 1 as it starts (t = 0) and cast 2
  starts at 0.7 s, cast 3 at 3.4 s, and the chain is over by 5.4 s.
  Stolen Breath is back at 8.0 s. Kick each cast as late as possible
  and cast 3 still ends by 7.4 s. **Zephyr can stop at most one cast
  of three with Stolen Breath.** Kicking all three would need a cooldown
  of about 2.6 s or less. Kicking two would need about 5 s. The 4 s
  Silence a kick leaves does not slow the chain: the Overlord's next
  Atrophy cast does not check Silenced. A second stop has to come from
  a poise break. The boss's poise bar is 300, and the crew has it at
  about 130 to 260 when the chain starts. Zephyr pouring poise in did
  not turn that into a regular second stop (see below). A third stop
  is out of his reach.
- **Pillars:** Clarity (the chain is the Overlord's telegraphed
  "kick every cast" moment, and a Zephyr who kicks at random beforehand
  reads as broken). Comradery (the Playmaker's kick is his job for the
  team). The design question (is one stop in three right for a
  "kick every cast" mechanic?) is left to a demo, as asked. Flagged:
  the boss's own text says "three casts: kick each one", and no single
  hero can do that.
- **Why / numbers:** 48 deaths-on seeds each, the same seeds:
  before 96 of 289 Atrophy casts stopped (33%), 14 chains with no stop,
  29/48 full clears. With the reserve and the poise pour only: 94/283,
  13 chains with no stop, 34/48. With the press fix too (shipped): 114
  of 321 stopped (35.5%), 8 chains with no stop, 31/48 clears, 3
  Overlord wipes. Clears move within the noise of 48 seeds (about +/-
  7). The chain numbers are the real change. Rejected: applying the
  press fix to every CPU hero's presses. It cut clears to 23/48, with
  6 pull 1 wipes against 1, so Mina's and Isaac's presses stay as they
  were until that is understood.
- **Status:** Built, needs review
- **Where:** `src/CrewPilot.cpp` (`atrophyDue`, `kickDuty`,
  `zephyrInput`), `src/CrewBrain.cpp` (`Crew::pressKeys`),
  `tests/arena_sim.cpp` (GAMBIT_SIM_KICK prints the boss's poise)

## 2026-12-14: CPU crew no longer waits out a Venom Bolt, and sees every Surge line
- **Decision:** the CPU crew no longer treats a Brood Hexer's plain Venom
  Bolt as ground to keep off. It hits one hero anywhere in its 750 reach,
  so walking cannot dodge it; the answers are a kick, line of sight or a
  heal. The evolved bolt, which hits everyone in reach, is still avoided.
  The crew also now sees all three lines of an Altar Chosen's Toxic Surge,
  not only the first one the enemy reports.
- **Pillars:** Comradery (a CPU teammate who stands out of the fight for
  30 s while its friends die is the opposite of "when I win, we win").
  Clarity is not affected.
- **Why:** in the gate-room pull (the sim's pull 11: 5 Cutters, 2 Brood
  Hexers, 4 Venomlings), two hexers taking turns casting kept a CPU
  hero's fight spot inside a 750 circle for the whole fight. It waited at
  the edge, did nothing, and the rest bled out. Over 24 deaths-on seeds,
  pull 11 wipes went from 5 to 0, and full clears from 14 to 15 (the runs
  that used to wipe there now fall later: at the Altar Chosen pulls, the
  Overlord and pulls 5 and 6). Over 48 seeds the full-clear rate is
  unchanged within noise (26 on main, 24 with both fixes): about half.
  These fixes take one way the crew fails out of the run; they do not make
  the run winnable on their own. This is the CPU's behaviour, not the
  game's difficulty: no enemy number changed.
- **Status:** Built, needs review
- **Where:** `src/CrewBrain.cpp` (harmsAround); `tests/arena_sim.cpp`
  (`GAMBIT_SIM_CREW` now prints each hero's reason)

## 2026-12-14: The Altar Rite's beams are drawn as beams
- **Decision:** during the Rite's 5 s windup, each of the four beams is
  drawn as a straight line of light from a ring at its corner of the court
  (the corner's altar). An open beam runs on to the Fiend; once a hero
  stands in its cell, it stops at that hero. The beams swell as the Rite
  nears. When the Rite lands, a blocked beam flares white into its cell,
  and an unblocked one pours into the Fiend in blood with a burst, so it is
  clear why the Fiend is Empowered. These replace the wavy tethers. There
  are no new rules or numbers.
- **Pillars:** Clarity (the Boss 3 review flagged the beams as tethers:
  nothing showed where they came from or which ones were blocked).
  Comradery: a glance shows which beam still needs a body, so the crew can
  split up without a call.
- **Why:** the mechanic is "put a body in each beam", so the beam has to
  look like something a body can stop. It is drawn with the existing
  `fxBeam` event, so the client and the protocol are unchanged. Still flat
  pending art: the corner altars are rings for now, not set pieces.
- **Status:** Built, needs review
- **Where:** `src/EnemyBoss.cpp` (updateAltarFiend)

## 2026-12-13: Hellbrand shows on the branded hero
- **Decision:** every hero carrying the Altar Fiend's Hellbrand now shows
  it, on every client. There is a burning ring at their feet that closes and
  pulses faster as the burst nears, an inked brand sigil over their head
  (redder with more stacks), and "HELLBRAND xN  Ns" (stacks, and seconds
  until it bursts). Your own hero also gets "stand in the Flaying Sweep". The server sends the stacks and
  seconds in the player state, which grows by 2 bytes to 111.
- **Pillars:** Clarity (the Boss 3 design review flagged that Hellbrand had
  no icon, so a hero could carry 12 stacks without knowing it). Comradery:
  the mark shows on allies too, so the crew can call who needs the Sweep.
- **Why:** the brand is the fight's main personal mechanic, and the cure
  (step into a hit you would normally dodge) goes against instinct. It needs
  to read at a glance, together with what to do about it. The mark goes over
  the head because the effect frames are easy to miss in the middle of a
  boss fight. Not done yet: drawing the Rite beams (still
  tethers) and the Warden body.
- **Status:** Built, needs review
- **Where:** `src/ArenaView.cpp` (drawOverhead), `include/NetworkProtocol.h`,
  `src/NetworkProtocol.cpp`, `src/ServerGameState.cpp`, text keys
  `world.hellbrand` and `world.hellbrand_cure`

## 2026-12-13: Instance mobs wear their own tint and size; eggs look like eggs
- **Decision:**
  - **Tints and sizes:** the client now draws each instance mob with its
    tint and size from `instanceMobDef`. The server already sent them (the
    packet's `mob`), but nothing drew them. Hatchlings are now small and
    green, Coil Spawn purple, Bleeders red, the Ringleader gold and
    larger, the Overlord purple and larger, and the Fiend red and 1.5x.
  - **Eggs:** an unhatched egg is drawn as the plan's pale oval: a dull
    shell with an ink outline and a slow green pulse where the brood
    stirs. It is no longer a sleeping Grunt, and it shows no health bar.
  - **Dev switch:** `GAMBIT_START_AT=<spawn name>` (with
    `GAMBIT_START_OFFSET=dx,dy`) starts an instance run beside a spawn.
    Use it to look at one place without playing up to it.
- **Pillars:** serves **Clarity**. Mobs that share a body can now be
  told apart in a fight, and an egg reads as something to step around,
  not an enemy to fight. It pays down the Clarity costs flagged in the
  eggs, Overlord, Colossus and Fiend entries, though borrowed bodies are
  still borrowed.
- **Why:** The packet comment already said "the client draws its body,
  tint and size", but nothing did. Checked by eye in the client with the
  crew beside pack 2-02 (aggro shortened locally for the look, not
  committed): two eggs as ovals, a red Bleeder. The pulse is the only
  glow, in keeping with "the world is dark and quiet"
  (ART_DIRECTION.md). Hatchlings are 0.6x Grunts and green. Earlier
  frames showed them before the egg drawing changed.
- **Status:** Built, needs review
- **Where:** `src/ArenaView.cpp` (`drawEnemy`), `EnemyFlags3::Egg`,
  `src/ServerGameState.cpp`, PR "Instance mobs wear their own tint and size"

## 2026-12-13: The run ends when the last boss falls, then starts over
- **Decision:**
  - **Winning:** an instance run is won when every door is open and the
    Altar Fiend is dead. Before, walking into the last boss room with the
    doors open was enough, so a crew could skip the final boss.
  - **End screen:** a finished run, won or wiped, shows its result
    ("RUN COMPLETE" or "THE CREW WIPED", with the run clock) in the
    middle of the screen.
  - **Restart:** 20 s after a run finishes (`Tuning::Inst::RUN_RESTART_MS`),
    a fresh run starts at the entrance. Every mob is back in place, the
    crew is healed and revived, and cooldowns and battle rezzes are reset.
- **Pillars:**
  - **Clarity: serves.** The run has an ending you can read: the boss
    falls, the result shows, and the next run is counted down.
  - **Strategic Crunch: serves.** The last boss can no longer be skipped,
    so the clock covers the whole dungeon.
  - Comradery and Creative Builds: neutral.
- **Why:**
  - "Playable start to finish" needs a finish. Before this, a wipe or a
    win left the crew standing in a dead run until someone restarted the
    server.
  - The plan's win condition is the boss's death (CLAUDE.md: "a run is won
    when the boss falls").
  - Measured: the 8-seed walk check passes 8/8, and every seed starts a
    fresh run after the win (the Fiend standing again, forces at 0).
  - Not checked by eye yet: the end panel's look. The next demo capture
    will show it.
- **Status:** Built, needs review
- **Where:** `src/MatchDirector.cpp` (`updateInstance`,
  `restartInstanceRun`), the match-state packet (`finished` is now
  1 won / 2 wiped, plus `restartIn`), `src/ArenaHud.cpp`, `tests/arena_sim.cpp`,
  PR "The run ends when the last boss falls"

## 2026-12-13: Boss 3, the Altar Fiend
- **Decision:** The last boss fights with the plan's kit (INSTANCE_0_PLAN.md,
  Boss 3), in `EnemyBoss.cpp`, numbers `Tuning::Inst::ALT_*` (first calls,
  for review). It runs on a 30 s cycle: Hellbrand, then two Flaying Sweeps,
  then the Altar Rite.
  - **Hellbrand**: every 30 s, 4 stacks on every hero (up to 12). Each
    stack ticks 1 damage a second, and after 17 s the stacks left burst
    for 10 each.
  - **Flaying Sweep**: 5 s and 10.5 s after each Hellbrand, a 2 s
    telegraphed arc (300 px, 130°) aimed at the most-branded hero. It
    deals 25 damage and clears up to 8 stacks on each hero it hits.
  - **Altar Rite**: 22 s into each cycle, four beams from the court's
    corners. Each needs a hero standing halfway along it within 5 s.
    Blockers split 50 damage. Each unblocked beam Empowers it: +25% damage
    for 20 s, stacking.
  - **Chop Down**: every 18 s, three hits of 30 on its target, 0.6 s
    apart. Each hit on a hero still carrying Hellbrand leaves a 9 s
    puddle under them.
  - **Whirling Cleavers**: three blades bounce around the court for the
    whole fight. They share the Slag Whirls' code, now
    `EnemySystem::moveWhirls`.
  - **Health**: 20,000 to 25,000, for the plan's ~3 minutes.
  - **Crew brain**: a branded hero steps into a Sweep instead of dodging
    it. The crew blocks one beam each, as with the Juggernaut's cells.
- **Pillars:**
  - **Comradery: serves.** Every hero has a beam to block, and missing one
    makes the boss hit the tank harder. The Sweep turns a hit taken on
    purpose into the team's cure.
  - **Clarity: mostly serves.** Every mechanic is telegraphed, and the
    cycle comes in a fixed order. Clarity costs, flagged:
    - The Fiend still wears the Warden's body.
    - Hellbrand stacks have no icon over a hero yet; its tick and burst
      are hits like any other.
    - The beams are drawn as tethers and circles, not as the plan's
      beams from the altar's corners.
  - **Creative Builds: serves.** Defensives and movement both have a job
    (stepping in, blocking beams).
  - **Crunch: neutral.**
- **Why:** Measured, 8 seeds of the instance walk:
  - Deaths off: 8/8 clear the dungeon. The Fiend dies in 176–193 s.
    Beams blocked: 15–19 of 20. Hellbrand bursts: 0–2 of 20–24
    applications.
  - Deaths on: the 5 runs that reach it kill it in 161–177 s with no
    deaths. The other 3 wipe on pull 11, as before.
  - So the fight is easy for the crew brain. Per the pillars, difficulty
    is not being tuned yet.
  - The Rite first came every 32 s from 14 s. It then overlapped the
    Sweeps, and the crew missed whole Rites choosing between them. A
    fixed cycle with its own slot for each mechanic (Clarity) fixed that.
  - Fixed on the way: a scripted boss's timers were only set on a reset,
    not when the map first spawned it, so the Overlord and the Fiend
    opened their fights with every ability ready. Both are configured at
    spawn now. The Overlord's fight now runs 110–130 s.
  - Not built, against the plan: the Rite's healer-cooldown answer (there
    is no such cooldown to answer with).
- **Status:** Built, needs review
- **Where:** `src/EnemyBoss.cpp` (`updateAltarFiend`, `moveWhirls`, tell
  31), `include/ArenaData.h` (`ALT_*`), `include/Enemy.h`,
  `src/CrewBrain.cpp`, `src/ArenaData.cpp`, `tests/arena_sim.cpp` (its
  boss report), PR "Boss 3, the Altar Fiend"

## 2026-12-13: Eggs in the Brood Pens
- **Decision:** The plan's 14 eggs are on the map: four by pack 2-02, four
  by 2-05 (both on the route) and six by the optional north-west pack
  2-07, on an 8 m ring around each pack. An egg sits still, can't be hit
  and isn't targeted. It hatches when a hero comes within 70 px
  (`Tuning::Inst::EGG_STEP_RADIUS`) or when its pack is pulled. The
  Hatchling is fixed on the hero who stepped on it, or on a random hero
  (Nascent Hunger, as for the spray's Hatchlings). Eggs give no forces. A
  reset turns a hatched egg back into an egg.
- **Pillars:** serves **Strategic Crunch** (the optional room's six eggs
  make its forces cost more: is it worth it?) and **Clarity** (eggs only
  wake from things the crew can see coming: walking on them or pulling
  their pack). **Comradery:** a Hatchling's fixate gives a teammate with
  CC a clear job, saving the hero it chases. **Clarity cost, flagged:**
  eggs and Hatchlings use the small Grunt body with a tint the renderer
  doesn't draw yet, so an unhatched egg looks like a sleeping Grunt, not
  a pale oval.
- **Why:** The packs doc puts eggs in segment 2 ("Hatchlings from eggs:
  fixate; CC and slows"). Hatching on a pull, as well as on a step,
  keeps eggs from being skipped by pulling the pack away from them; the
  plan leaves that open. Measured, 8 seeds of the instance walk: 8/8
  with deaths off. With deaths on, 5/8 clear the dungeon and 3/8 wipe on
  pull 11 (the pack before the Colossus, a known wall). No run wipes at
  an egg pull. Pull 8 (2-05 with its eggs) clears in 22-43 s.
  Fixed after merging: the Bleeder fell through into the egg case, so
  every map Bleeder started as an egg (unhittable until its pack was
  pulled, then fixed on a random hero). ArenaSim now checks that the 14
  eggs, and only they, start as eggs.
- **Status:** Built, needs review
- **Where:** `tools/maps/generate_instance.py`, `assets/maps/instance0.tmx`,
  `src/EnemyInstance.cpp` (egg and hatch), `src/CrewBrain.cpp` and
  `src/CrewPilot.cpp` (eggs aren't targets), PR "Eggs in the Brood Pens"

## 2026-12-13: The Slag Colossus, bound by its conduits
- **Decision:** The segment 3 mini-boss fights with the packs doc's kit,
  in `EnemyBoss.cpp`, numbers `Tuning::Inst::COL_*` (first calls, for
  review):
  - **Bound**: while any of its four Conduit Pylons stands, it takes no
    damage and does not move or attack. Chains from each conduit show the
    binding. The conduits are fixtures the crew breaks.
  - **Slag Spray**: every 14 s, a 1.4 s circle (110 px) on each of three
    random heroes, 40 damage. Each landing hatches a **Hatchling**
    (Brood).
  - **Hatchlings** have Nascent Hunger: each is fixed on a random hero.
  - **Slag Whirls**: once it is free, three fire tornadoes wander the room
    at 70 px/s. They deal 10 damage every half second inside them and
    turn back at walls and at 650 px from its post.
  - **Searing Breath**: every 16 s, a 1.6 s frontal on its target, 65
    damage.
- **Not built, against the packs doc:**
  - Searing Breath's **pushback**. Nothing in the engine moves heroes from
    the server yet, and adding it touches client prediction; it is its
    own piece of work.
  - **Quench**. The instance map has no coolant pool yet, so the Burner's
    fire and quench are left off the Colossus as before.
  - Both are Creative Builds and Clarity costs: one less answer and one
    less readable hit.
- **Changed:** Hatchlings now wear a small Grunt body (0.6 scale) instead
  of the Diver's. The Diver can never be hurt (#107), so a Hatchling on it
  could not be killed. That is a Clarity cost: an untinted small Grunt
  reads as trash, as the Coil Spawn do.
- **Pillars:**
  - Comradery serves: breaking the conduits is shared work, and each hero
    handles their own Hatchling.
  - Creative Builds serves: spread for the spray, AoE for the Brood, and
    walking around the whirls.
  - Clarity serves: every hit is telegraphed or always visible (the
    whirls are drawn every half second).
  - Strategic Crunch is neutral.
- **Map:** the four Conduit Pylons were missing from the map. The
  generator now places them on a 9 m ring around the Colossus. The plan
  draws them at 14 m, but that put one past the room's edge, where the
  crew never went.
- **Health:** conduits 1,500 each (they take full damage; the Hex
  totem's slow break does not apply to them), Colossus 15,000 (was
  18,000), so the whole fight fits.
- **Crew:** the CPU crew does not target a bound Colossus; it breaks the
  conduits first.
- **Measured** (ArenaSim `--instance --brain --walk`, seeds 1-8):
  - Deaths off: 8 of 8 reach the last boss room. The conduits fall in
    45-65 s; the whole Colossus step (with its two Cutters and 15-24
    Hatchlings) takes 123-172 s.
  - Deaths on: 2 of 8 finish, against 3 of 8 with Boss 2 alone (#205).
    No run wipes at the Colossus. The regenerated map shifts every
    object id, and that reshuffles the shared random generator: seed 1
    now wipes on pull 1, and the Juggernaut and the Overlord take the
    rest, as before.
  - Typical hits taken from the Colossus per run: Slag Spray 5-11,
    Searing Breath 3-4, whirl ticks 20-40.
- **Status:** Built, needs review
- **Where:** `tools/maps/generate_instance.py` and
  `assets/maps/instance0.tmx` (conduits), `src/EnemyBoss.cpp`
  (`updateColossus`, `spawnHatchling`), `src/AbilitySystem.cpp`,
  `src/EnemyInstance.cpp` (conduits, Hatchling fixate), `src/EnemySystem.cpp`
  (bound: no damage), `src/CrewBrain.cpp` and `src/CrewPilot.cpp` (the
  crew sees any mob's extra telegraphs and skips a bound mob),
  `src/ArenaData.cpp` (Hatchling body, health), `tests/test_instance_map.cpp`

## 2026-12-13: Boss 2, the Brood Overlord, built as the plan writes it
- **Decision:** The Overlord fights with the INSTANCE_0_PLAN.md script
  (`EnemyBoss.cpp`, numbers `Tuning::Inst::OVL_*`, all first calls for
  review):
  - **Brood Venom**: 5 damage to every hero every 2 s, all fight except
    while the tethers are up.
  - **Toxic Atrophy**: every 32 s, three 2 s hard casts back to back,
    0.7 s apart. Each one not kicked does 24 damage and 2 Poison to every
    hero.
  - **Vindictive Lunge**: every 19 s at a random hero, a 1.5 s line, then
    it burrows along it (40 damage on the line) and surfaces as far as the
    pit allows. From there, a 1.3 s Venom Jet frontal aimed at that hero
    (45 damage and 2 Poison).
  - **Tail Lash**: its plain melee swing.
  - **Death Coil**, at 66% and 33% health: it stops, and a tether goes to
    every hero (14 damage a second). A tether snaps when its hero is more
    than 520 px away or dashes. All snapped, or 8 s up, then five **Coil
    Spawn** appear around it. Each is fixed on a random hero, and 35% of
    the damage dealt to one also hits the Overlord. Three of them cast
    Toxic Atrophy every 9 s: a 2.5 s soft channel, stopped by a kick or
    any crowd control, that does 12 damage and 1 Poison to every hero.
  - **Recoil**: 25 s after the Spawn appear, the living ones burrow to the
    centre of the pit and each sends out four lines (1.5 s, 35 damage).
    Then they are gone.
  - Health 26,000, not the Juggernaut's 20,000, because mirrored damage
    feeds it. At 20,000 the crew killed it in about 85 s; the target is
    about 2.5 minutes.
- **Pillars:**
  - Comradery serves: each hero snaps their own tether, damage on the Spawn
    helps the whole crew kill the boss ("when I win, we win"), and the kick
    chain needs the kicker and the controllers to share the work.
  - Creative Builds serves: kicks, crowd control, AoE on the Spawn and
    damage cooldowns all have a job.
  - Clarity mostly serves: every avoidable hit is telegraphed (lines, the
    jet cone, the 520 px reach circle while tethered, cast bars on the
    Atrophies), and Brood Venom is deliberately unavoidable, as the plan
    says.
  - Clarity weakens: the Coil Spawn wear the Gutter Thug's body and the
    client does not draw mob tints yet, so in a fight they look like
    trash. The Overlord still borrows the Yard Hulk's body (flagged
    2026-12-12).
  - Strategic Crunch is neutral.
- **Why:** The plan is the design. The plan's own control flag holds: the
  crew has one hard interrupter (Zephyr's Stolen Breath), so most
  Atrophies get through. That is kept on purpose.
- **Measured** (ArenaSim `--instance --brain --walk`, seeds 1-8):
  - Deaths off: 8 of 8 reach the last boss room. The Overlord dies in
    115-176 s, and Recoil fired in 2 of 8 seeds (in the others the crew
    killed every Spawn first).
  - Deaths on: 3 of 8 finish. The Overlord wipes the crew in 1 seed, and
    in 2 more seeds it kills 3 heroes, who then wipe on pull 11. That is
    against 6 of 8 with the trash kits alone (#204).
  - Typical cast counts: 2 to 4 of 6 to 10 Atrophies kicked. 2 of 8
    tethers snap; the rest run for the full 8 s.
- **Flag:** Boss 2 is now where the CPU crew fails, as the plan expected.
  Teaching the crew's pilots to snap tethers and to share kicks belongs to
  the walking-crew card.
- **Not checked by eye:** the fight has not been recorded in the client
  yet. The Monday demo (12 minutes of play) may reach segment 2.
- **Status:** Built, needs review
- **Where:** `src/EnemyBoss.cpp`, `src/EnemyInstance.cpp` (Coil Spawn fixate
  and cast), `src/EnemySystem.cpp` (mirror, cleanup), `include/ArenaData.h`
  (`OVL_*`), `tests/arena_sim.cpp` (the Overlord's boss report)

## 2026-12-13: Segments 2 and 3 trash get their kits
- **Decision:** The stand-ins of segments 2 and 3 fight with the kits in
  INSTANCE_0_PACKS.md, built as written. Every number is an agent's first
  call (`Tuning::Inst`, "Segments 2 and 3"), for review, not tuned:
  - **Brood Hexer**: Venom Bolt, a 2 s hard cast (kick it): 34 damage and
    3 Poison on a random hero in sight. Evolve, a 3 s soft channel every
    18 s: any crowd control or a kick stops it; if it finishes, the next
    bolt hits every hero in sight.
  - **Chain Warden** (CC-immune): Corrosive Bite, a 1.2 s wound-up 70
    damage hit on its target, every 11 s. Rattle Chains, a 4 s channel
    every 21 s: 12 damage a second to every hero within 900 px.
  - **Bleeder**: Bloodletting. A landed hit leaves an 8 s blood puddle
    (16 a second) under the hero it hit, at most one per Bleeder every
    2.5 s.
  - **Cutter**: Laced Edge, every 6 s a cut on a random hero within
    450 px: 14 damage and 2 Wound stacks.
  - **Altar Chosen**: Mass Envenom, a 2.5 s hard cast every 12 s: 28
    damage and 2 Poison on every hero in sight within 900 px (kick every
    one). Toxic Surge, a 5 s channel every 24 s that nothing stops: each
    second it pulses every hero in reach for 8, and three lines (turning
    35° a second) land 40 damage one second after they are drawn.
  - **Venomling**: Venom Burst, 16 damage to every hero within 700 px when
    it dies.
  - Not built: eggs and Hatchlings (the map has no eggs yet), the
    Colossus and its conduits, and Bosses 2 and 3. Those are their own
    pieces.
- **Pillars:** Clarity: every new hit is drawn before it lands
  (telegraph circles, cones and lines, cast bars on the hard casts and
  channels), except Venom Burst and Laced Edge, which are fast hits
  shown as bursts. Comradery: the kits are built around roles: kicks,
  dispels, tank defensives and healer cooldowns. Creative Builds: packs
  now ask for different answers (kicks on the Hexers, movement on the
  Bleeders, staggered kills on the Venomlings). Strategic Crunch is
  unchanged.
- **Why:** The packs doc is the design; this is its first build. The two
  casters reuse the yard Hexer's hard-cast frame, so the CPU crew already
  kicks them. Evolve is a soft channel, as the doc says: crowd control
  stops it.
- **Measured** (ArenaSim `--instance --brain --walk`, seeds 1-8): with
  deaths off, 8 of 8 reach the last boss room (no dead end or stuck walk).
  With deaths on, 6 of 8 finish, against 3 of 8 on main. That is not the
  kits making the run easier: the new mobs draw from the shared random
  generator at spawn, which reshuffles the Juggernaut fight in segment 1,
  and every wipe on either build is at the Juggernaut or on pull 1.
  Segments 2 and 3 now cost deaths (seed 1: 3, none on main) but no wipes.
  In one run (seed 5) the crew kicked most Venom Bolts and Mass Envenoms;
  Toxic Surge's lines landed 19 times, mostly on heroes who walked into
  them.
- **Flag:** The walking CPU crew's survival is the separate walking-crew
  card. The 8-seed navigation check runs with deaths off (`--god`), as
  agreed.
- **Status:** Built, needs review
- **Where:** `src/EnemyInstance.cpp`, `src/EnemySystem.cpp` (Venom Bolt and
  Mass Envenom on the Hexer cast, Bloodletting in the swing, Venom Burst),
  `include/ArenaData.h` (`Tuning::Inst`)

## 2026-12-13: Instance 0 difficulty pass: telegraphed threat, a Hulk in pull 5, the boss turns up at 40%
- **Decision:** the default crew won 90% of the full route (36/40) and
  almost never died (0.45 deaths a run, Rekindle used in 1 of 40 runs), so
  Pillar 1's "every decision carries weight" was not being tested. Target
  after the pass: win 70 to 85%, a real share of runs with a death, wipes
  spread over the route, pulls about a minute, no-healer and no-tank crews
  still lose clearly. Five levers, all behind tuning constants
  (`include/ArenaData.h`, `Arena::Tuning::Inst`):
  1. **Unstable Pulse is a charged hit, not a tick.** The Hex Pylon used to
     tick 9 every 2.5 s with no warning (an invisible damage over time, the
     biggest single source of health lost after the bleed). Now a ring
     charges for `PULSE_WINDUP_MS` 1200, then it lands `PULSE_DAMAGE` 40
     every `PULSE_EVERY_MS` 8000 (was 9 / 2500: 5.0 a second against 3.6, a
     little more damage, all of it seen coming). It only charges when a hero
     is in reach. The healer's pilot books it as a coming spike.
  2. **Telegraphed anchor and boss hits are bigger** (every one has a cone,
     ring or windup already): Sweeping Breath 70 to 115, Blood Toll 30 to
     45 with its healing absorb 60 to 80, Piston Stomp 45 to 60, Rivet Spray
     50 to 85, Oil Slick 30 to 45. Anchor melee up so the tank has something
     to answer: Yard Hulk 24 to 38, Ringleader 20 to 32, Enforcer 10 to 12,
     Juggernaut melee 22 to 36. No Wound or Poison change (enemy Wound was
     already about a third of health lost).
  3. **Pull 5 carries an anchor.** 1-11 was 2 Enforcer + 3 Gutter Thug (13
     forces, 15 s). Now a Yard Hulk and a Hexer join (45 forces, 39 s): its
     Sweeping Breath, Binding Spit (a dispel) and Venom Volley (a kick) make
     the pull before the first boss ask something. The generator's layout
     (`tools/maps/instance0_layout.py`) and `assets/maps/instance0.tmx` are
     regenerated, `INSTANCE_0_PACKS.md` too. 39 s is still short of a
     minute: the pack's mob count, not its health, is what fits that spot.
  4. **Overdrive.** At 40% of its health (`JUG_OVERDRIVE_AT`) the Iron
     Juggernaut's Stomp, Spray and Slick come 1.5x as often
     (`JUG_OVERDRIVE_RATE`) and hit 1.15x as hard (`JUG_OVERDRIVE_DAMAGE`),
     and a Stomp lands within 3 s so the change is announced by a hit
     the crew can see. It adds no health and no new attack: the last third
     is the test, so a crew that has been losing heroes cannot coast. (No
     player banner yet: see Art and UI below.)
  5. **Pilot: the healer reads boss telegraphs, and does not leap into a
     hit that could kill him.** `CrewBrain` booked only trash windups as
     incoming spikes; Isaac now also sees a Stomp, Spray cone or Slick in
     its windup, and pre-heals or shields on it. His Intercession (he takes
     the ally's next heavy hit) used to be cast whenever he was above 60%
     health; it now needs his health left after what is already on him to
     exceed twice the hit (`spikeSurvivable`). This is a pilot fix, not a
     design change: in every crew that lost anyone Isaac was the first to
     die (11 of 12 first deaths at one setting), which makes the only battle
     rez unusable.
- **Result** (instance route, default crew, 4 seed groups x 10: seeds
  1, 101, 201, 301; 10 per group, not 20, because the full route is about 30 s
  of CPU a seed; the "before" is origin/main at #203 with the same flags):

  | crew | runs won | not won (step) | deaths/run | runs with a death | rezzes/run | dead time | pull seconds 1..6 |
  |---|---|---|---|---|---|---|---|
  | default, before | 36/40 (90%) | 4 (6, 17, 18, 18) | 0.45 | not recorded | 0.03 | 0.6% | 56, 36, 43, 92, 16, 132 |
  | default, after | 33/40 (82%) | 7 (4, 6, 7, 10, 15, 16, 18) | 0.78 | 10 of 40 | 0.08 | 0.7% | 56, 39, 44, 89, 39, 129 |
  | `--idle Isaac` (no healer), before | 0/10 | 10 (steps 1 to 7) | 3.90 | all | 0.00 | 1.4% | 55, 41, 41, 66, 19 |
  | `--idle Isaac`, after | 0/10 | 10 (5 at step 1, 4 at 2, 1 at 3) | 4.00 | all | 0.00 | 1.4% | 55, 30, 70 |
  | Gravon for Volgore (no tank), before | 0/10 | 10 (4 at step 1, 2 at 2, 4 at 4) | 6.10 | all | 2.10 | 3.2% | 170, 59, 174, 48 |
  | Gravon, after | 0/10 | 10 (3, 1, 3, 2, 1 at steps 1, 3, 4, 5, 10) | 5.20 | all | 1.20 | 4.1% | 126, 64, 121, 115, 58 |

  (No-healer and no-tank crews: seeds 1 to 10 only.) What kills now, per
  run, from the health ledger: Blood Toll 1.6k, Piston Stomp 1.5k, Unstable
  Pulse 1.45k, Sweeping Breath 0.75k (all telegraphed), against Wound and
  Poison ticks 5.9k across the whole route (was 5.9k: untouched), Volgore's
  bleed 16k (a kit cost, untouched). Top damage sources before: Unstable
  Pulse 1.07k, Piston Stomp 1.0k, Blood Toll 1.1k, then Wound ticks.
  For scale, the sim at `--enemy-damage 1.5` (everything, Wound included;
  seed group 1 only, before the map change) gave 8/10 and at 2.0 gave 4/10: the five levers above get the same effect without
  doubling the invisible damage.
- **Pillars:** Strategic Crunch (the point: a quarter of the runs now lose a
  hero and a real decision about who to save, and the last stretch of the
  boss is a test); Clarity (every added point of damage is on a hit with a
  ring, cone or windup, and the pylon no longer ticks unseen); Comradery in
  Competition (a lost hero is a team problem, "when I win, we win"). It
  trades against Creative Builds & Dynamic Play only in the sense that a
  harder Stomp favours crews with a shield or a heal ready; nothing was
  taken from a hero.
- **What I did not do, and why:** no hero nerfs; `ENEMY_HEALTH_SCALE` stays
  4.0 and permadeath stays (decisions #180 and #187). No new Wound or
  Poison. The boss has no extra health, no second Refit.
- **Open (for a human, and for the teammate who owns #180 and #187):**
  - **Isaac still dies first** (7 of the 10 runs with a death; the other
    three were Zephyr twice and Volgore once), and only 3 of 31 deaths were
    rezzed. He has the lowest health (220) of a crew whose group hits (Stomp,
    Toll, Pulse) land on everyone alike, and four of his buttons spend his
    own health. With one rezzer, "the healer dies" is a loss, not a
    Rekindle moment. Options: give Isaac a defensive of his own, a second
    rez source (a Winger-only rule today, #187), or make group hits scale
    on max health. Not done: it is a kit and a #187 question.
  - **Pull 5 is 39 s, not 60** (was 16). A second anchor would get closer
    but is a bigger change to the layout than this pass should make.
  - **The sim's limits stand** (see #202): `--pilot` skill does nothing for
    crew-brain pilots, the crew perfectly dodges every cone and ring, and
    the harness teleports the crew back to a pull and does not measure the
    walk. A human crew misses more telegraphs, so a human win rate on
    this tuning will be lower than 82%. Segments 2 and 3 are still stand-in
    mobs with no mechanics; 4 of the 7 non-wins are theirs.
  - Noise: 40 runs is about +/- 12 points at 95%, and seed groups ranged
    from 70% to 90%.
- **Art and UI the mechanics want (none made):** a boss banner and a short
  "OVERDRIVE" read on the Juggernaut (a hot-red tint and steam on its
  actor); the ring for Unstable Pulse could use its own colour (it reuses the
  shadow ring); Sweeping Breath on the Hulk in pull 5 has no new asset. No
  new player-facing text: mechanic names are the existing ledger and
  telegraph names.
- **Status:** Built, needs review. The teammate who owns the Mythic+
  direction (#180 health, #187 permadeath) should review the numbers and the
  Isaac question above.
- **Where:** `include/ArenaData.h` (Inst tuning), `src/EnemyInstance.cpp`
  (pylon), `src/EnemyBoss.cpp` (Overdrive), `src/ArenaData.cpp` (anchor
  melee), `src/CrewBrain.cpp` and `assets/ai/crew/Isaac.xml` (the healer's
  reads), `tools/maps/instance0_layout.py` and `assets/maps/instance0.tmx`
  (pull 5), `tests/test_instance_tuning.cpp` and `tests/test_instance_map.cpp`.

## 2026-12-13: The CPU crew walks the instance route; demos with nobody playing
- **Decision:** in an instance the CPU crew now follows the planned route
  (INSTANCE_0_PACKS.md) pull by pull: the CPU tank opens on the lowest-
  numbered planned pull that still has a mob standing, wherever it is (the
  planet rule, "the nearest pack within 25 m", left the crew milling at the
  crash site: pull 1 is 62 m away). Skippable packs (pull 0) are fought
  only when they come to the crew. The crew's navmesh is baked around the
  crew and that pull, not around the ship. With `--autoplay` every hero is
  CPU-driven, so the brain leads them all (it used to wait for the "human"
  tank to pull). New tooling: `tools/demo/capture.sh` records a captioned
  autoplay demo for check-ins (tools/demo/README.md).
- **Pillars:** Comradery: CPU teammates can now run the dungeon with a
  solo player instead of standing at the ship. Strategic Crunch, traded
  for now: the crew takes the planned route and never chooses a skip (that
  choice is the players'; a human leading still goes where they like).
  Clarity: neutral.
- **Status:** Built, needs review
- **Where:** `src/CrewBrain.cpp`, `include/CrewBrain.h`,
  `src/ServerGameState.cpp`, `src/client_main.cpp` (`--quit-after`, demo
  captions), `tools/demo/`

## 2026-12-12: All of Instance 0 on the map, segments 2 and 3 as stand-ins
- **Decision (an Asana card, "Put segments 2 and 3 on the map with
  stand-in mobs"):** `assets/maps/instance0.tmx` now holds the whole
  instance: three segments, all 40 packs (15 planned pulls, the skippable
  packs too), three boss rooms and four doors (den door: the four pylons;
  boss 1 exit: the Iron Juggernaut; boss 2 exit: the Brood Overlord; gate
  room exit: the Slag Colossus). The Altar Fiend holds no door; the run
  finishes in its room. Every segment 2 and 3 mob that stands in a pack is
  a plain stand-in on its planned body (INSTANCE_0_PACKS.md): it walks in
  and swings, or keeps its range and throws the body's bolt. No mechanics.
  Health on the yard's scale: Bleeder 2,600, Brood Hexer 2,200, Cutter
  2,800, Venomling 2,000, Chain Warden 5,500, Altar Chosen 5,000, Slag
  Colossus 18,000, Brood Overlord and Altar Fiend 20,000 (the Juggernaut's).
  Hatchlings, Coil Spawn and Conduit Pylons are defined but not placed:
  eggs, Boss 2's adds and the conduits are later cards.
- **Stand-ins wear a body, not its rules:** the Chain Warden and the Altar
  Fiend (Warden body) drag no prisoners and show no CHAINED/EXPOSED label;
  the Colossus (Burner body) has no fire aura and no quench (no pool on the
  map yet); the Brood Hexer and Altar Chosen (Channeler body) do not
  rally. The Venomling keeps the Prisoner body, which is untargetable on the
  planet: `Enemy::isPrisoner()` is now false for an instance mob, so the
  crew and players can target and hit it.
- **Bosses 2 and 3 have no model:** the Brood Overlord borrows the
  Behemoth's body, the Altar Fiend the Warden's, each tinted and drawn
  larger in its data (x1.25 and x1.5; violet and crimson), each on a body no
  other mob in its own segment wears. Only the Juggernaut runs a script;
  the other two fight in melee (`Enemy::scriptedBoss()`).
- **Pillars:** Strategic Crunch serves (the full route exists, with its
  skippable packs and the south/north fork: the choices the plan was built
  around can now be made on the map). Clarity **weakens** for now (below).
  Comradery and Creative Builds: neutral (no mechanics yet).
- **Clarity cost, flagged:** the client draws an instance mob by its body
  only; mob tints and draw scales are not drawn (already true of the
  Ringleader's gold). So on screen Boss 2 is a plain Behemoth, Boss 3 a
  plain Warden, the Bleeder and Coil Spawn look like Gutter Thugs, the
  Cutter like an Enforcer, the Brood Hexer and Altar Chosen like Hexers.
  The larger bosses are larger in the game (their hit radius), not on
  screen. Drawing tints and draw scales on the client is the fix; it also
  changes how segment 1 looks (the Juggernaut is set to x1.6), so it wants
  its own card and a look at the result.
- **Flag (the card's call):** with no door on Boss 3, the run ends when a
  hero steps into its room with the four doors open; it does not have to
  die. Giving it a gate number without a door would make the kill required.
- **Sim (`ArenaSim --instance --brain --seed 1 --seeds 8`):** every one of
  the 15 planned pulls is fought (18 sim steps: the three bosses are steps of
  their own). 7 of 8 seeds clear the whole route, all 4 doors open, forces
  103-107%; boss fights 126.8 s mean (Overlord 137 s, Altar Fiend 132 s,
  Juggernaut 138 s); 0.6 deaths a run. Seed 6 lost two heroes in the first
  brood-pens pull (step 7, the four-pack chain) and, with permadeath, the
  other two wiped on the Brood Overlord at 54% of its health: 63% forces,
  doors 2 of 4. Not tuned: difficulty waits (PILLARS.md, 12-09).
- **Spawns moved out of walls (segment 1 too):** walking the route on foot
  found the 1-08 Hex Pylon spawned inside a wall, where melee could not
  reach it, so the den door could never open in the live game (the
  teleporting sim had hidden it). The generator now moves any spawn that
  is not on open floor (2 tiles from any wall) to the nearest open tile: 24
  spawns moved, most under 3 m, the 1-08 pylon 14.5 m back into its nook
  (also the 1-09 pylon and some 1-08, 1-12, 1-14 and segment 3 mobs).
  `test_instance_map` now fails on any spawn in a wall. Clarity and Crunch
  serve: every pylon you are told to break can be broken.
- **Walk check (`ArenaSim --instance --brain --walk [--god]`, CTest
  `InstanceWalk`):** the crew walks the whole instance on foot with the
  server's path finder over the collision map (no teleports), the tank in
  front, crash site to the last boss room, and fights each pull where it
  meets it. It fails on a dead end (no path), a stuck walk (3 re-plans), a
  walk that times out, or a door that never opens. With `--god` it checks
  the route alone: **8 of 8 seeds reach the last boss room** with all 4
  doors open, 0 dead ends, 0 stuck, 0 re-clicks, 539-666 m walked,
  forces 101-106% (on main after the CPU Isaac healing fix). It checks the map, not the live CPU crew's steering:
  in the game the crew steers by a navmesh baked around a focus point
  (`CrewNav`), not by this path finder.
- **Flag, walking is harder than the set-down sim:** with deaths on, the
  walking crew reaches the last room on 3 of 8 seeds (the set-down route,
  same code and map: 8 of 8). Four of the five wipes are on the Juggernaut
  (two with no adds), one on the 18-mob crash-site pull. Two causes found:
  (1) the walk from the yard to the den
  passes close enough to **pack 12** (a skippable hulk pack) to pull it,
  and once seen it chases a hero up to 49 m from its home and joins the den
  pulls and the Juggernaut; so on foot that "skippable" pack is not
  skippable, against Strategic Crunch (a skip should be a choice). (2) the
  Juggernaut is on the edge for the CPU crew: the same fight from the same
  start is won or lost on small differences. Not tuned here (difficulty waits); moving pack 12 off the den path
  or checking the leash is its own card.
- **Status:** Built, needs review
- **Where:** `include/ArenaData.h`, `src/ArenaData.cpp`, `include/Enemy.h`,
  `src/EnemyInstance.cpp`, `src/EnemySystem.cpp` (and the prisoner checks
  in `src/AbilitySystem.cpp`, `src/CrewBrain.cpp`, `src/CrewPilot.cpp`,
  `src/CharacterKits.cpp`, `src/EffectManager.cpp`, `src/ArenaView.cpp`,
  `src/ClientPrediction.cpp`), `tools/maps/generate_instance.py`,
  `assets/maps/instance0.tmx`, `tests/test_instance_map.cpp`,
  `tests/arena_sim.cpp` (`--walk`), `CMakeLists.txt` (`InstanceWalk`)
## 2026-12-12: ArenaSim regression traced; the default CPU Isaac heals again
- **Decision:** the CPU crew in ArenaSim went from 77-79 wins of 80 (Dec 2)
  to 0 of 40. Bisected over main (10 seeds each, default crew):

  | commit | change | wins | downs/run | heal covers |
  |---|---|---|---|---|
  | f3bd9ea, c133a5e (#174, #177) | last good | 10/10 | 0.4-0.6 | 51-52% |
  | 2e80d4d (#180) | every enemy 4x health, grunt 70 to 500, elite grunt is the pack Brute; pacing not retuned (the commit says so) | 2/10 | 7.9 | 45% |
  | ce84e9f (#183) | heals go to the **hovered** crewmate (new `hoverAllyId`) | 6/10 | 11.2 | 19.5% |
  | d6f2655 (#187) | permadeath, bodies no longer stand up | 0/10 | 5.3 | 7.6% |

  Two of the three are intended design changes (health scale, permadeath,
  both by a human) that nobody re-tuned the arena match for. The third was a
  bug: ce84e9f made the kit take the heal target from `hoverAllyId`, and set
  it in the behaviour-tree pilot, but ArenaSim's default crew uses the
  legacy `isaacInput`, which only set the aim point. Every Benediction,
  Sanctuary and Last Light then fell back to Isaac himself. d6f2655 also
  turned slot 5 into Rekindle, which the legacy pilot kept pressing at
  enemies (about 2,000 presses a match, no effect).
  **Fix:** `isaacInput` names the ally it aims at (`hoverAllyId`), and casts
  Rekindle on a body in reach instead of at an enemy. No game rule changed.
- **Result (40 seeds from 7, arena.tmx):**
  - Default crew: wins 0/40 to 10/40; downs 4.72 to 4.62; heal covers 9% to
    50%; Gravon score 1587 to 4335, Isaac 77 to 1384.
  - Suds/Gravon/Stitches/Zephyr: unchanged, 1/40, wiped at 171 s. Stitches
    has no battle rez, so under permadeath the crew only loses heroes and
    the ship falls with the crew alive. That is a design call (below).
- **Pillars:** Clarity (the sim must show the game as a player would play it:
  a healer whose heals reach the crew).
- **Open (needs a human):**
  - Enemy health x4 with unchanged damage lengthens every fight; the arena
    match's round timers, ship health and Wound pressure were built for
    one-second enemies. Wound is about two thirds of health lost.
  - Permadeath applies to the arena match (bodies no longer stand up) with
    one battle rez per hero and only Isaac has one. Crews without a
    Rekindle (Stitches, MILES, Eliana flavors are proposed, not built)
    cannot recover.
- **Status:** Built, needs review
- **Where:** `src/CrewPilot.cpp` (`isaacInput`)

## 2026-12-13: ArenaSim measures the instance run by default; the old arena match is --legacy-arena
- **Decision:** tooling only, no gameplay change. `ArenaSim` with no mode
  flag now plays the mode the team plays: the Instance 0 run
  (`instance0.tmx`: five trash pulls, then the Iron Juggernaut), the
  roster of four (Volgore, Isaac, Mina, Zephyr) on the crew brain
  (`assets/ai/crew/*.xml`), 4x enemy health, permadeath (only Isaac's
  Rekindle, once per hero), a wipe ends the run. **A run is won** when the
  boss falls and nobody wiped. The old arena match (arena.tmx, three rounds
  and a boss, legacy crew Suds/Gravon/Isaac/Zephyr, legacy pilots) is
  `--legacy-arena`; its flags (`--juggernaut`, `--rounds`, `--matches`...)
  now error without it. `--instance` and `--brain` still work (no-ops);
  `--no-brain` selects the legacy pilots. `--idle`, `--pilot`, `--preset`,
  `--bare`, `--enemy-damage`, `--no-party-healing`, `--god` now also work in
  the instance run.
  - **New batch headline** (`--seeds N`): runs won, pulls cleared, wipes by
    step, seconds per pull, deaths, battle rezzes used, dead time, health
    lost by source (`<mob>: <mechanic>`, `<mob> (<cause>)`; Volgore's bleed
    reported apart as kit costs), time to kill by enemy kind, per hero
    DPS/HPS, damage and healing totals, damage prevented and score. The full
    mean/95% table follows. About 30 s of CPU per seed for the whole route (12 s
    for segment 1; the old planet or arena runs took 3 to 7 s).
  - **Why the instance run and not the planet:** it is what the Mythic+
    health spike (#180), permadeath (#187), the instance commits (57d9172
    and after) and the crew brain were all built for; the planet and its
    tests were cut from the build (57d9172). The old match is dead mode with
    no 4x-health tuning behind it, so its numbers said nothing.
- **Baseline** (taken on segment 1 only, 6 steps, before main's route
  walk/extension landed; after rebasing on the three-segment route, the same
  default crew on seeds 1..10 wins 9/10 over 18 steps, one wipe at step 6
  (the first boss), 0.40 deaths a run, 28 s of CPU per seed, segment-1 pull
  times unchanged: 57, 37, 44, 94, 14; boss 129 s. Rebased on #201; 4 seed groups: 1, 101, 201, 301; default
  crew 20 seeds each, the others 10 each):

  | crew | runs won | wipes (step) | pulls cleared | deaths/run | rezzes/run | dead time | pull seconds 1..5, boss |
  |---|---|---|---|---|---|---|---|
  | Volgore, Isaac, Mina, Zephyr | 78/80 | 2 (both at the boss) | 5.97 of 6 | 0.14 | 0.00 | 1.9% | 55, 37, 49, 83, 17; 134 |
  | same, all pilots `--pilot 50` (10 seeds each; no effect, see flags) | 40/40 | 0 | 6.00 | 0.00 | 0.00 | 1.8% | 56, 35, 49, 74, 17; 131 |
  | Gravon, Isaac, Mina, Zephyr (legacy tank) | 2/40 | 37 (19 at pull 1, 8 at 3, 9 at 4) | 1.48 | 5.12 | 1.40 | 3.4% | 123, 58, 106, 102, 12; 178 |
  | default, `--idle Isaac` (no healer) | 2/40 | 38 (7, 6, 3, 9 at pulls 1 to 4; 13 at the boss) | 2.90 | 3.92 | 0.00 | 2.3% | 59, 36, 56, 55, 20; 109 (15 runs reached it) |

  Default crew per hero (mean per run): Volgore 113 DPS, 42k damage, 6.6k
  score; Isaac 86 DPS and 26 HPS, 9.7k healing, 445 damage prevented, 6.3k
  score; Mina 226 DPS, 84k damage, 11.8k score; Zephyr 63 DPS, 23k damage,
  14.0k score. Health lost per run 13.6k, of which 5.4k is Volgore's bleed
  (kit cost); the rest is led by the Iron Juggernaut's Piston Stomp (1.05k)
  and the pylons' Unstable Pulse (0.98k), then Wound/Poison ticks and the
  Ringleader's Blood Toll. Time to kill from the pull's start: thug 18 s,
  hexer 24 s, enforcer 28 s, ringleader 35 s, hulk 40 s, pylon 55 s, boss
  134 s.
- **What it says (not tuned; measured only):**
  - **The crew wins 98% and almost never dies** (11 deaths in 80 runs).
    Permadeath and the battle rez are therefore barely exercised: Isaac, the
    only rezzer, died first in all three runs that had an early death
    (stacked Wound ticks in pull 4, once the boss), so a rez was never
    used with the roster of four. A pull takes 17 to 83 s, the boss 134 s;
    the "about a minute" target holds for trash. Whatever balance work
    follows has to be about the boss and the deaths, not about winning.
  - **Flags, for review, not fixed:** (1) `--pilot Name:N` does nothing to
    a crew-brain pilot (the 50-skill crew plays the same as skill 100: the
    skill is read only by the legacy `CrewPilot` decision timer). (2) The
    harness teleports the crew back onto the fight (`regroups`) 5 times a run
    in pull 4 (it chains 9 more mobs in: the pilots do not walk to packs
    that are not yet fighting) and once in pulls 1 and 3; in the real game the
    crew follows a human, so this is a harness limit, not a pilot bug. (3)
    The crew is set down 12 m short of every pull and healed between pulls,
    so walking time and dead time between pulls (Pillar 1's "dead time") are
    not measured; 1.9% is only the walk in. (4) The Gravon crew shows what a
    non-tank costs here: Gravon is a Striker, so the crew has no Defender,
    nothing holds the packs (0% of enemy time on a tank) and the crew
    wipes at pull 1 half the time.
- **Pillars:** Strategic Crunch and Clarity serve: balance now gets
  measured on what players see (a pull's length, who died where and to what).
  No pillar is traded; nothing in the game changed.
- **Status:** Built, needs review
- **Where:** `tests/arena_sim.cpp`, `tests/sim_metrics.h`, `CLAUDE.md`
  (Balance sim), `docs/design/SIM_METRICS.md` (batch headline)

## 2026-12-12: The Bruiser grabs; a Burner only comes where there is water; ArenaSim runs the planet (#126 follow-ups)
- **Decision:** three follow-ups to the H4 questions (#177):
  - **The Bruiser grabs.** A haymaker that lands on a hero who cannot
    stand firm grabs them (once per 7 s): held and stunned for 1.6 s under
    a red ground ring, then slammed for 3x the haymaker plus Wound 3. The
    hold breaks if the Bruiser is stunned, takes 700 damage, or a hero who
    stands firm (a Defender, or Guard, Fortified or Berserk) gets inside the
    ring. CPU Defenders now run to a Bruiser that is holding someone.
    Tuning: `Tuning::BRUISER_GRAB_*`, `BRUISER_SLAM_*`.
  - **A Burner only comes where there is water.** A pack brings a Magnarok
    Burner only if open water is within 900 px of where it arrives
    (`BURNER_WATER_RANGE`); otherwise the director picks another question.
    CPU Playmakers lead it there: they stand on its land side so each gust
    shoves it toward the nearest shore and aim the Vortex at the shore
    (`BURNER_LURE_*`).
  - **ArenaSim on planet.tmx no longer looks hung.** Every enemy push-out
    and every move scanned all ~5,400 of the planet's collision shapes and
    parsed each one's type string. Shapes now sit in a 256 px grid (results
    identical to the full scan; a test checks that), the box test comes
    first, and the sim prints per-seed progress and reports any tick slower
    than `--slow-tick-ms` (250). A planet seed went from about 57 s to 7 s
    of CPU.
- **Numbers** (ArenaSim, 80 seeds per crew on arena.tmx: seeds 1, 101, 201,
  301; before = #177 with only the speed-up):

  | crew | wins | crew downs | dead time | Bruiser downs/match |
  |---|---|---|---|---|
  | default, before → after | 78 → 79/80 | 1.18 → 1.01 | 27.4 → 28.1% | 0.01 → 0.20 |
  | Suds/Gravon/Stitches/Zephyr, before → after | 79 → 77/80 | 3.13 → 3.07 | 29.3 → 29.7% | 0.15 → 0.16 |

  Does the Defender matter (default crew, 40 seeds, arena.tmx): with Suds
  answering, the Bruiser downs 0.28 heroes per match (23 grabs, 9 broken);
  with Suds idle, 0.58 (54 grabs, 11 broken), and wins fall from 40 to
  37/40. Before the grab it downed about 0.03 either way.

  Planet.tmx, default crew, 20 seeds: Burners fall from 1.2 to 0.2 per match
  (quenched 2 of 25 before; 1 of 4 after). 40 seeds with and without the
  Playmaker idle quenched 6 of 13 and 6 of 10: the lure does not yet
  measurably beat a Burner that walks to the crew at the shore.
- **Pillars:** Clarity and Comradery serve: the grab is the Bruiser's
  question made readable (a ring that says "a Defender stands here, now"),
  and the Defender's answer shows in the numbers. Strategic Crunch serves:
  the Bruiser now costs real health when nobody answers it. **Creative
  Builds / Comradery weaken for the Playmaker on the planet:** most crash
  sites are thousands of pixels from water, so the Playmaker's third
  question now rarely comes there (and never on arena.tmx, which has no
  water). The alternative, a Burner with no answer, was worse for Clarity.
  The real fix is map side (water near crash sites, or a quench source the
  crew can carry); not done here.
- **Why:** #177 left the Bruiser harmless (about 140 health a match, almost
  never a down) and the Burner untestable. A grab is the strongest readable
  threat that still has a Defender answer; damage tuning alone had not
  worked in three passes.
- **Status:** Built, needs review (no grab animation: the Bruiser still
  borrows the Elite body, issue #179)
- **Where:** `src/EnemySystem.cpp`, `include/Enemy.h`, `include/ArenaData.h`,
  `src/MatchDirector.cpp`, `include/QuestionMix.h`, `include/TerrainGrid.h`,
  `src/CrewPilot.cpp`, `src/CollisionSystem.cpp`, `tests/arena_sim.cpp`,
  `tests/test_h4_followups.cpp`, `tests/test_collision.cpp`

## 2026-12-12: Damage prevented scores, and saves (G5 follow-up, #127)
- **Decision:** enemy damage a hero keeps off a crewmate scores for that
  hero at **1.5x** what the same healing scores (`PREVENTED_SHARE`, 0.375
  points per point). It counts: their Guard or Fortified soaking it, their
  shield absorbing it, stepping in or redirecting it, taking a share of it,
  cleansing or purifying an enemy's Wound or Poison (what it had left to
  tick), a taunted enemy hitting its taunter instead of the crew (Taunt),
  and a hasted crewmate outrunning a telegraphed hit (Kite, to the Haste's
  giver). Keeping it off yourself scores 0.3 of that. A **save** (an enemy
  hit that leaves a crewmate standing but would have downed them without
  that help, or without another hero's healing in the last 3 s) scores
  **100** to whoever helped most, once per crewmate per 8 s. Damage with no
  enemy behind it, and cleansing a hero's own Wound (Stitches, Suds,
  Patch Up), never count. No one earns more than 120 prevention points in
  any 5 s. The scoreboard and end screen show **Prevented** and **Saves**
  columns (string table).
- **Pillars:** Comradery serves ("When I win, we win": keeping the crew up
  now shows on your score). Clarity serves (two new columns say who held
  the line). Creative Builds serves slightly (protective builds score).
  Crunch neutral.
- **Why:** ArenaSim, 80 seeds per row (20 each from 1, 101, 201, 301), on
  main with #178 (Isaac/Mina kits), before #177. Weights tried, default crew
  (Suds / Gravon / Isaac / Zephyr), mean score and top-score count:

  | Prevented x heal, save | Suds (Def) | Gravon (Str) | Isaac (Win) | Zephyr (Play) | Top D/S/W/P |
  |---|---|---|---|---|---|
  | off | 4002 | 7720 | 1581 | 4809 | 3/76/0/1 |
  | 1.0, 40 | 4294 | 7738 | 2070 | 4820 | 4/75/0/1 |
  | **1.5, 100 (chosen)** | 4425 | 7753 | 2350 | 4821 | 4/75/0/1 |
  | 2.0, 100 | 4546 | 7761 | 2502 | 4825 | 4/75/0/1 |
  | 3.0, 150 | 4743 | 7748 | 2768 | 4854 | 4/75/0/1 |

  Suds / Gravon / Stitches / Zephyr: off 4142 / 5766 / 3329 / 4822, top
  15/44/2/19; chosen 4570 / 5664 / 3462 / 4792, top 18/41/4/17; 3.0 and 150
  top 22/43/3/12.

  Winger and Defender builds vs the bare kit, chosen weight (off in
  brackets): Isaac bare 2307 (1508); Battery 4030 (3442); Plague Doctor
  4602 (4173); Courier **2072 (1452)**; Core Loop 3764 (3060); Chimera 5266
  (4444). Suds bare 4122 (3638); Thornwall 6828 (6487); Pressure Keg 7014
  (6615); Glacier Turret 8392 (7995); Core Loop 6828 (6182); Chimera 7862
  (7366).

  1.5x is where the user pointed ("weighted more"). Higher weights add
  little: no weight up to 3x changes who tops the default crew, and the cap
  starts eating Isaac's cleanses above that. The ceiling is structural: the
  crew loses a few thousand health a match while a Striker deals tens of
  thousands, so any score for health kept off the crew is bounded by how
  much trouble the crew gets into.
- **Not met: Courier still scores below Isaac's bare kit** (2072 vs 2307;
  it was 1452 vs 1508 with prevention off). Courier cuts crew downs
  (1.50 to 0.78) through tempo and its Frigidariant Slow, so the crew gets
  into less trouble and there is less to prevent or save. Rejected: a
  "boost" credit for crew damage dealt under your Haste (about 20-35 points
  a match: allies are rarely hasted when they hit), and higher weights
  (bare Isaac gains more than Courier). Kite almost never fires in the sim
  (the bots don't dodge telegraphs); it should matter more with humans.
  A fix needs a different signal (e.g. credit for enemies Slowed or held
  while they would have hit someone): that is the crowd control credit
  added below.
- **Added after review (requested by a human): crowd control credit and
  Rating.** (1) A hero who holds an enemy that is in attack range of a
  crewmate (Stun, Grapple, knockback/pull/knock-up, a Root or Slow on the
  way in, an interrupt) is credited the hits it would have landed, from the
  enemy's own damage and cadence, in the same pool and cap as the rest.
  Taunt stays where a hit lands on the taunter, so no time is paid twice.
  (2) **Rating**: each hero's score as a percent of par for their role,
  `ROLE_PAR` (first calibrated on the old arena match, now re-calibrated on
  the instance run, below). Shown beside the
  raw score on the scoreboard and end screen; the end screen ranks by it,
  and the round's top-scorer infusion goes to the best rating gained.
  Crew score is unchanged. Pillars: Comradery serves (a Winger can be the
  top of the match for doing a Winger's job), Clarity serves (a number that
  means the same for every role), Creative Builds serves (support builds
  are no longer scored out of the running). Strategic Crunch trades
  slightly (holding a pack near the crew is worth points, which nudges
  the pilots, not the player, to stay close).
- **Result of the additions on the old arena match** (superseded: that mode
  is `--legacy-arena` now). One par per role could not balance both legacy
  crews (Isaac and Stitches are both Wingers and score 147 and 1260; a par
  fitted to one crew left the other with one hero on top in 80 of 80).
- **Re-measured on the instance run (2026-12-13).** The default mode is now
  Instance 0, all three segments (18 steps incl. the bosses), crew Volgore /
  Isaac / Mina / Zephyr on the crew-brain pilots, permadeath, Rekindle only.
  ArenaSim's `--prevented-share`, `--control-share` and `--save-score` now
  work on that run and its batch headline prints, per hero, prevented points,
  CC points, saves, Rating and how often each hero tops by raw score and by
  Rating. 80 seeds (20 each from 1, 101, 201, 301) for the default crew with
  #198 on and off (`--prevented-share 0 --save-score 0`); 40 seeds (10 each)
  for the idle contrasts. Default crew: 93% wins, 0.34 deaths a run, same
  with #198 on or off (scoring does not change play).

  | per run, #198 on | Volgore (Def) | Isaac (Win) | Mina (Str) | Zephyr (Play) |
  |---|---|---|---|---|
  | raw score, on | 16770 | 25312 | 26488 | 30146 |
  | raw score, off | 16546 | 14877 | 26419 | 29486 |
  | prevented points (saves incl.) | 224 | 10435 | 69 | 660 |
  | of which CC points | 16 | 21 | 45 | 350 |
  | saves | 0 | 37.2 | 0 | 0 |
  | Rating at the new par | 101% | 100% | 102% | 99% |
  | top by raw score, on / off (of 80) | 0 / 0 | 3 / 0 | 2 / 6 | 75 / 74 |
  | top by Rating, on (new par) | 20 | 19 | 22 | 19 |
  | top by Rating, off (same par) | 23 | 0 | 39 | 18 |

  New `ROLE_PAR` (Defender, Striker, Winger, Playmaker) = **16600, 25900,
  25300, 30500**: each hero's mean raw score with #198 on, divided by 1.4
  (the divisor that fits the four tops to a quarter each; a bare mean as par
  leaves Mina on top in 10% of runs). Per seed batch the tops range 2 to 9
  of 20 for every hero, so 15-40% holds in every batch. This is fitted to
  these 80 seeds, so it is in-sample: it says the four pars are consistent
  with a fair split, not that the split is robust to the next balance pass.
  With one hero per role this is **a per-kit par in all but name**: if the
  roster or a kit changes, `ROLE_PAR` has to be re-measured. A per-kit par
  (a field on `KitInfo`, measured per hero) is the better long-term design
  once there are two heroes of one role, which the legacy crews already had.
  **Idle contrasts** (40 seeds each, #198 on): with Isaac idle the crew wins
  0 of 40 (3.98 deaths a run, wipes early); with Volgore idle 2 of 40 (3.77
  deaths). The scores then: Isaac idle, others Volgore 5610 / Mina 4876 /
  Zephyr 6476 (top by raw: Zephyr 72%, Volgore 20%); Volgore idle, Isaac
  8754 (3014 prevented points, 3.2 saves, Rating 35%) / Mina 13514 /
  Zephyr 12261. An idle hero scores about nothing (-95 and -23: only the
  deaths cost); the crew's raw scores shrink to a third because the run ends
  at the wipe.
- **Problem found: Isaac's prevented score is mostly cleanse and saves.** Of
  Isaac's 10435 prevention points a run, about 6000 are cleansing Wound and
  Poison (about 16,000 HP "kept off" a run, against about 6,300 HP of Wound and
  Poison that actually ticked on the crew in a one-seed headline) and about 3,700 are saves (37 a run, a
  save every 40 s of a ~25 minute run); shields, shares, Kite and CC are the
  rest. That lifts Isaac from 14.9k to 25.3k, so he rates level with the
  Striker only because #198 pays him this much. The likely cause (not
  verified) is that a cleanse is credited with the Wound's whole remaining
  damage every time, and a Wound that is re-applied and cleansed again is
  paid again. The cap (120 per 5 s) held back
  only ~600 points a run, so it is not what bounds him. Needs a human call:
  credit cleanses once per Wound, or by damage that would have landed in a
  short horizon; and/or lower the save score or raise the save cooldown for
  a run this long. Not changed here, because it changes how Isaac plays and
  scores, not just the numbers.
- **Status:** Accepted (requested by a human) for scoring damage prevented
  and the Rating; the 1.5x weight, the 100-point save, the 120-per-5 s cap
  and the par numbers (re-calibrated on the instance run) are **needs
  review**; so is the cleanse and save credit for Isaac (above).
- **Where:** `include/ArenaData.h` (`PREVENTED_*`, `SAVE_*`),
  `src/AbilitySystem.cpp` (`creditPrevented`, `creditCleanse`,
  `creditDodge`, saves in `damagePlayer`), `src/EnemySystem.cpp` (Kite),
  `src/ArenaHud.cpp`, `include/NetworkProtocol.h`, `tests/arena_sim.cpp`
  (`--prevented-share`, `--save-score`, the prevented table),
  `tests/test_damage_prevented.cpp`, `specs/scoring-and-economy.md`;
  crowd control: `EnemySystem::creditControl`, `Tuning::CONTROL_*`; Rating:
  `Tuning::ROLE_PAR`, `Arena::ratingPercent`, `MatchPlayerState::rating`.

## 2026-12-12: Volgore's taunt goes on Chain Hook (F)
- **Decision:** Chain Hook now **taunts** the enemy it hooks for 3 s
  (`DEFENDER_TAUNT_MS`, the same as Suds' and Namora's), on top of its
  threat spike and its pull. No new button and no button repurposed; the
  cooldown stays 8 s. Chain Sweep, Chain Drag and Berserker's Howl stay
  threat-only, so his only taunt is single-target.
- **Pillars:** Comradery serves (a Winger or Striker who pulls an enemy off
  him is now saved for certain, not just if his 600 threat outweighs
  theirs). Clarity serves (one button, one job: "hook it and it's mine";
  the target plate already says TAUNTED BY). Strategic Crunch serves
  mildly: one 8 s taunt is a resource to spend on the right enemy, not a
  wide net. Creative Builds: neutral.
- **Why:** asked by a human: build his taunt, either by repurposing a button
  that does not fit or is unused in the sims, or by adding it to an existing
  one. Sim (`ArenaSim --pack 20`, seeds 1 to 3, casts per pull): Chain Hook
  ~2, Howl ~1.8, Chain Drag ~1, Take the Pain ~0.9, Scar Tissue ~0.8. Every
  button is used, so none is dead weight. Chain Hook was already "the
  snap-back for a loose enemy", which is exactly the Defender taunt job in
  MPLUS_SPIKE.md ("snap back the one enemy that went for the healer"). It
  just could not *keep* the enemy once a Striker out-threatened him.
  Rejected: (1) repurposing Take the Pain (Shift+D, least used, and its
  peel overlaps a taunt's) would cost him his only ally-protecting leap and
  his "feed on pain" link. Not needed to get a taunt, and harder to undo.
  (2) An area taunt on Berserker's Howl would undo "he holds a pack by
  being the most dangerous thing in it", and Howl already silences and
  spikes threat. **Reverses** the 2026-11-29/30 call that Volgore has no
  taunt (MPLUS_SPIKE.md pillar notes, the 2026-11-30 spike entry), on a
  human's request. Kept: his *pack* hold is still by threat. **Sim effect:**
  none measurable with today's bots (seeds 1 and 3 are identical; seed 2
  within noise). The hook's 600 threat already turns a loose enemy, so
  the taunt only matters when an ally has outrun that, which the bot crew
  rarely does. It is a guarantee for human Strikers, not a number change
  in the sim.
- **Status:** Built, needs review
- **Where:** `src/CharacterKits.cpp` (Volgore, case F),
  `tests/test_threat.cpp` (`testVolgoreChainHookTaunts`),
  `assets/text/en.txt` (`kit.volgore.ability11.desc`, draft copy),
  docs/design/VOLGORE_KIT.md, docs/design/MPLUS_SPIKE.md,
  docs/copy/REVIEW.md

## 2026-12-12: City buildings from Kenney's City Kits
- **Decision (a human asked for a better city):** The city's blocks are
  no longer code-drawn prisms with painted windows. They are buildings
  from Kenney's CC0 City Kit (Commercial) and City Kit (Suburban), baked
  by the sprite forge into one sheet, `Prop_city_block` (27 frames: three
  lot shapes x three height tiers x three layouts). A lot holds one to
  four buildings on the lot's own grid, taller ones at the back so the
  street side stays open. Scale is 8 m to the Kenney unit (a door is
  2.2 to 2.75 m, a hero is a door high, as before), and a building may
  grow up to 1.25x to fill its lot. Grade: darker and cooler than other
  props (value 0.42), windows keep a little more light. The district's
  genus neon stays as a faint kerb line along the two street sides we
  see; the rooftop trim and coloured windows are gone.
- **Pillars:** Clarity: serves. Real facades read as a city at a glance,
  the world stays darker than the heroes, buildings still ghost with a
  hero behind them. Trades: genus neon on each district is now only the
  kerb line, so which genus holds a district reads less strongly than
  before (lamps and signs still carry it). Crunch, Comradery, Creative
  Builds: neutral (looks only; the blocks' footprints and collision are
  unchanged).
- **Why:** The towers were the clunkiest thing left on the map. Kenney's
  kits are CC0, built to a 1 unit grid that tiles cleanly on our lots,
  and have doors and windows at a believable size. Mixed suburban houses
  fill the low (2 to 3 storey) tier. Skyscrapers are scaled to fit, so
  the tallest block is about 20 m, a little above the old 5-storey cap
  (17.5 m); they ghost like everything else. Found on the way: the map's
  ground is drawn 1.5x larger than the forge's camera sees it, so lots
  are laid out 1.5x in the bake (`G` in the actor). Prop sheets can now
  bake one direction only (`DIRECTIONS = 1`): the city sheet is 7600 x
  2700 instead of 8x that.
- **Status:** Built, needs review
- **Where:** `tools/sprite_forge/actors/prop_city_block.py`,
  `src/ArenaWorld.cpp` (`drawCityArt`), `art/models/scenery/kenney/`,
  PR #193

## 2026-12-12: Water ripples, rocks at cliff feet, and the clunky prisms replaced
- **Decision (a human asked for cliffs, water, and better versions of the
  clunky rocks):** (1) Water materials (river, lakes, sea, tide pools,
  bog) get moving ripples and cool glints in the tile shader
  (`WATER_RIPPLE` 0.35, `WATER_GLINT` 1.0). (2) The generator puts a new
  looks-only prop, `cliff_rock` (1.6 to 2.6 m Quaternius rocks), along
  the foot of every wall, 2.2 m apart: 275 on the planet. It is added
  last, so every other prop keeps its place (the regenerated map was
  checked identical apart from these). (3) Code-drawn prisms are replaced
  by baked CC0 models: `ruin` (rocks stood on end as 1.8 to 4.2 m standing
  stones), `sea_stack` (6.5 to 12 m rock pillars) and `snow_conifer` (the
  pines, frosted). Boulders are now all grey nature rocks; the space kit's
  orange rocks clashed with the grey cliff ground. (4) Slot art picks its
  model from the prop's place as well as its variant, so sets larger than
  the map's 4 variants all show. Every number is the agent's call.
- **Pillars:** Clarity serves (walls read as rock where they meet the
  ground, water reads as a moving surface, landmarks read as stone, not
  as UI-like shapes). `cliff_rock` is not a tether anchor, so gameplay is
  unchanged; ruins and sea stacks keep their anchors. Crunch, Comradery,
  Creative Builds: neutral.
- **Why:** these were the shapes a human called clunky. The ruins lose
  their pulsing cyan line (it read as tech; the stones read as old). The
  standing stones and sea stacks are the same three rock models narrowed
  and turned, so they repeat. A dedicated pillar or ruin model would be
  better.
- **Status:** Built, needs review
- **Where:** src/TileRenderer.cpp, include/config/LookConfig.h,
  tools/maps/ground_detail.py, tools/maps/generate_planet.py (dress),
  assets/maps/planet.tmx, src/ArenaWorld.cpp (drawSlotArt, drawProp),
  tools/sprite_forge/actors/prop_{cliff_rock,ruin,sea_stack,snow_conifer,boulder}.py

## 2026-12-12: A brighter floor, so the ground textures show
- **Decision (a human picked "try a brighter floor" from a preview):** the
  floor's world values go from 0.045 + 0.200 x tile to 0.060 + 0.320 x tile
  (`FLOOR_VALUE_MIN`, `FLOOR_VALUE_RANGE` in LookConfig.h). The new values
  are the agent's calls.
- **Pillars:** Clarity, both ways. It serves Clarity because ground, paths and
  materials read outside the light pools. It costs a little because there is
  less value gap between the floor and the heroes; they stay well
  brighter (checked in game: crash site, plains, forest).
- **Why:** with the CC0 ground textures in, most of the screen was still
  near black away from the heroes' light, so the new ground barely showed.
  This moves away from ART_DIRECTION.md's "floor values in the bottom
  fifth of the range": the brightest floor texel is now about 0.38 before
  light, up from 0.25. Revert by restoring the two constants.
- **Status:** Accepted (requested by a human) for the direction; Built,
  needs review for the numbers.
- **Where:** include/config/LookConfig.h, PR 193

## 2026-12-12: Ground gets CC0 photo textures; grass slot gets Quaternius tufts
- **Decision (a human picked "ground textures plus grass tufts"):** every
  walkable ground material gets a CC0 ambientCG texture (15 textures for 24
  materials; water, sea, river, tidepool and bog stay flat), laid flat
  across the world in the tile shader at one repeat per 5 tiles (~3.3 m),
  with a second larger, turned sample to hide the repeat. The texture
  multiplies the floor's own colour around 1 after the world values, so
  the palette and the dark floor hold on average (LookConfig
  GROUND_DETAIL_*; tools/maps/ground_detail.py keeps 35% of the photo's
  hue, contrast 1.4). `Prop_grass` is filled with Quaternius grass tufts
  widened to ~1 m clumps. These numbers are the agent's calls.
- **Pillars:** Clarity serves (ground reads as gravel, grass or rock in
  the light pools; materials differ by texture as well as hue). Clarity
  trade: more texture is more busy, so the contrast stays low and the
  floor stays dark. Crunch, Comradery, Creative Builds: neutral.
- **Why:** the ground was flat colour per 0.65 m tile with a few code
  lines, and per-tile textures would repeat every tile. World-space
  textures fix both. Under the dark floor (ART_DIRECTION: bottom fifth)
  the texture only shows well inside light pools; out of the light the
  ground is still near black. Raising the floor's values would show it
  more but changes the art direction, so it is left for a human. The
  fern was dropped from the grass set: its pale leaf edges outshone the
  heroes. `needles` has no real pine-needle texture yet (ambientCG has
  none; Ground037 is mossy grass). Cliffs only get the rock texture; the
  rocks along cliff edges and the water shader are not done.
- **Status:** Built, needs review
- **Where:** src/TileRenderer.cpp, include/config/LookConfig.h,
  tools/maps/ground_detail.py, assets/maps/planet_tiles_detail.png,
  art/textures/ground/ambientcg/, tools/sprite_forge/actors/prop_grass.py,
  docs/prototype/ground_detail_crash.png

## 2026-12-12: Scenery from free CC0 model packs (Quaternius), baked into prop slots
- **Decision (a human picked this route: "is there a Mixamo for scenery?"):**
  scenery props get their art from free CC0 3D model packs, baked by the
  sprite forge into the existing `Prop_<kind>` slots, the way characters
  get theirs from models. First test: Quaternius's Stylized Nature MegaKit
  (free tier) and Ultimate Space Kit, in three slots: `Prop_conifer` (5
  pines, 9.5 to 13.5 m), `Prop_boulder` (6 rocks, 0.9 to 1.5 m) and
  `Prop_debris` (6 knocked-over space-base parts, 0.8 to 1.4 m). The
  agent's calls: every prop sheet is graded after the bake to 62% value
  and 60% saturation with a cool tint (`_prop_set.py`, WORLD_*), and pines
  are narrowed to 0.62 of their width (3 to 5 m wide, MAP_PIPELINE.md).
  Baked slot art now fades to a ghost with a hero behind it, like the
  placeholders did.
- **Pillars:** Clarity serves: the forest floor and paths read between the
  trunks where the placeholder cones were a wall of colour; props stay
  darker and quieter than heroes; tall props ghost. Crunch, Comradery,
  Creative Builds: neutral (no gameplay change; placement and collision are
  unchanged).
- **Why:** code cannot draw (ART_DIRECTION.md), and image-to-3D costs Meshy
  credits per prop. CC0 packs are free, commercial-use and already in
  glTF, which the forge loads. Rejected for now: KayKit (narrower range),
  CC0 ground textures (next step, separate). Tension: pack art is a generic
  low-poly look, not the inked comic look; the forge's ink style and the
  grade pull it closer but not all the way. The crash debris is the weakest
  of the three: intact kit pieces, small at game scale. `ruin` columns,
  other biomes' trees and the ground are still placeholders.
  Licence: the nature kit is from Quaternius's own OpenGameArt upload
  (CC0, licence file included); the space kit is a CC0 copy on
  OpenGameArt uploaded by someone else, because the official Drive
  download hit its quota. Swap in the official download before shipping.
- **Status:** Built, needs review
- **Where:** tools/sprite_forge/actors/_prop_set.py, prop_conifer.py,
  prop_boulder.py, prop_debris.py; art/models/scenery/quaternius/;
  src/ArenaWorld.cpp (drawSlotArt); docs/prototype/scenery_quaternius_forest.png

## 2026-12-10: Shatter: a re-break while Off Balance bursts and opens the pack for the Striker
- **Decision (a human approved the design: "Yeah I like that design"):**
  a poise break on an enemy that is still Off Balance from its last break
  Shatters it. It takes 25 damage, every mob within 160 px takes 10 (the
  burst carries no poise and no procs, so it cannot chain), and every mob
  caught is Shattered for 2 s: an Opening for a Striker (+50%), stunned or
  not, bosses included. The client shows a "SHATTER" word and a burst the
  size of its reach. The Opening's extra is credited to the breaker's
  break in the amp ledger.
- **Pillars:** Comradery (serves: the Playmaker's re-breaks now pay out
  through the Striker's follow-up, "when I win, we win"). Creative
  Builds (serves: stun-lock one mob in the middle of the pack vs spread
  breaks becomes a real choice, and any Off Balance source combines with
  it). Clarity (serves, small risk: a third burst word on top of BREAK
  and BREAK xN; not yet looked at in a running client). Crunch: neutral.
- **Why:** Zephyr made ~150 breaks a run and ~27% re-broke a mob still
  stunned, wasting the break. The human wants re-breaks rewarded and all
  archetypes to deal decent damage, with Strikers the best. The burst is
  kept modest so the Striker's follow-up is the payoff. The first try
  (40 on it, 20 splash) made the burst 30% of Zephyr's damage and twice
  what it opened for Mina, so it was cut to 25/10.
- **Sim (8 seeds through Boss 1, vs PR 191's baseline):** 41 Shatters a
  run (27% of breaks, ~1 on the boss), 4.3k burst damage, 3.0k Striker
  extra through Shattered mobs. Trash crew DPS 634 to 666 (inside the
  interval), trash time 257 s to 243 s, boss unchanged (153 DPS, 136 s).
  Zephyr DPS 54 to 62, his trash share 10.9% to 12.5%; Mina 215 to 225,
  still top on trash (48%). The burst is 18% of Zephyr's damage.
- **Pilot:** a rule that sends Zephyr's Gale/Thunderbolt to another mob
  when the re-break would shatter a lone target changed nothing
  (lone Shatters 12.5 to 14.1 a run, noise), because the pack is usually
  gathered when he re-breaks. It was left out; `shatters_lone` tracks it.
- **Calls made here, for review:** 25 on it and 10 splash; 160 px reach;
  2 s Opening (the length of a break's Stun); Shatter works on bosses
  too; the burst is not itself a poise source; Shatter text sits in
  Zephyr's passive tooltip.
- **Not changed, flagged:** on Boss 1 Volgore out-damages Mina (43% vs 38%
  of crew damage), before and after this change.
- **Status:** Accepted (requested by a human), numbers built, need review
- **Where:** `src/AbilitySystem.cpp` (`breakPoise`, `shatter`, Striker
  opening), `include/ArenaData.h` (`SHATTER_*`), `include/Enemy.h`,
  `src/EnemySystem.cpp`, `src/ArenaClient.cpp`, `tests/test_zephyr_kit.cpp`,
  `docs/design/ZEPHYR_KIT.md`, `docs/design/SIM_METRICS.md`

## 2026-12-10: Boss 1, the Iron Juggernaut, built as written; the sim runs through it
- **Decision (a human: "extend the sim up through the first boss and see
  how they do"; they chose the plan's Iron Juggernaut as written over a
  trimmed version):** the first boss exists. It waits in the boss 1 arena
  on the map (`tools/maps/generate_instance.py`, mob `iron_juggernaut`,
  holding gate 1) and the instance sim fights it after pull 5's trash as
  its own step (pull 6 in the reports). Its kit is `INSTANCE_0_PLAN.md`'s
  table, one answer each: Piston Stomp (everyone, every 20 s: be topped
  up), Salvage (cores on two of three scrap heaps at 70% energy) and Refit
  (at full energy, about every 45 s, it climbs its nearest heap and shields
  itself for 15% of its health; on a cored heap it is Overclocked, x1.5
  damage and x1.35 speed: the tank drags it to the dull heap), Overload
  Cells (one per hero during Refit; stepping in one costs 40 health and
  tears 25% of the shield: everyone soaks), Breached (a broken shield:
  x1.5 damage taken for 20 s: burst), Rivet Spray (cones at three random
  heroes every 14 s: spread), Oil Slick (a line at a random hero every
  17 s; a hit leaves Corroded, five Poison stacks: dodge, dispel) and
  Hammer Arm (every fourth swing, Crushing Blow's rule, x2.5 on the tank:
  defensive, healer). Health 20,000, set for a ~2 minute fight at the
  crew's measured single-target damage. The crew pilots learned each
  answer: soak the nearest free cell, the tank stands past the dull heap
  during Salvage, everyone keeps 30 degrees of bearing from the others
  around a boss, and the boss's extra telegraphs are dodged.
- **Pillars:** Clarity (each mechanic is telegraphed and asks for one
  answer; the boss card in the chart viewer shows each answer given or
  missed). Comradery (the shield breaks only if every hero soaks; the
  tank's drag spares the whole crew an Overclock; Breached is a shared
  burst window). Creative Builds: neutral. Strategic Crunch: neutral (no
  timer yet).
- **Why:** bosses were deferred (12-07) until trash felt right; the human
  now wants to see the crew on a boss. Built as written, not trimmed, by
  their choice: no kickable cast, so Zephyr's interrupt has no job in this
  fight, and the Corroded dispel stays.
- **8-seed batch (main + this change, seeds 1 to 8):** 8 of 8 kills, 0
  deaths, 0 wipes, 136.5 s +/- 6.5 per kill. Every Refit landed on the dull
  heap (0 Overclocks), 94% of cells soaked, 2 of 2 shields broken per
  fight, 0.4 extra heroes caught by Rivet Spray per fight, Corroded always
  cleansed. Oil Slick is the one answer the pilots miss: 4.0 hits per
  fight (about half its casts), 27 of 33 hits judged avoidable.
- **Read it with care:** the pilots were taught each answer, so a clean
  kill says the fight is answerable and readable, not that it is hard
  (difficulty waits, per the 12-09 ruling). The bigger finding: the crew's
  single-target damage is about 150 a second, against about 650 on trash
  packs (Mina 60 on the boss vs 300+ on packs; her kit leans on bouncing
  between enemies). A 60,000-health first try timed out at 4 minutes.
- **Flags:** Corroded is Poison stacks (no effect of its own: it reads as
  Poison; Clarity). Five stacks crosses Isaac's "bank Mending past 4
  debuffs" rule, so his current rule answers it. The heaps have no props:
  they show only as rings during Salvage (fire for cored, plain for dull).
  Overclocked has no visual on the boss. The Breached body now also shows
  while Breached (`EnemyFlags2::JuggernautBreached`).
- **Calls made here, for review:** every `JUG_*` number in
  `include/ArenaData.h` (energy 45 s, Salvage at 70%, shield 15%, cells 40
  damage and 25% each, Breached x1.5 for 20 s, Overclock x1.5/x1.35,
  Stomp 45, Spray 50 in 22-degree cones, Slick 30 + 5 stacks, melee 22),
  health 20,000, the 30-degree spread, the cell assignment by id order.
- **Status:** Built, needs review
- **Where:** `src/EnemyBoss.cpp`, `src/EnemyInstance.cpp`,
  `src/CrewBrain.cpp`, `tests/arena_sim.cpp`, `tests/sim_metrics.h`,
  `tools/sim_charts/index.html`, `assets/maps/instance0.tmx`,
  `docs/design/SIM_METRICS.md`

## 2026-12-10: The tank goes to get adds; a chased hero brings them to the tank
- **Decision (a human: "why isn't the tank picking up that add and/or why
  aren't they bringing the add to the tank?"):** two crew pilot changes.
  (1) Tank: when an enemy is on a crewmate, outside twice his Reach (where
  Chain Hook, Chain Drag and Berserker's Howl reach) but within 1,000 px,
  his fight post walks toward it until it is in grip; the pack on him
  follows him. (2) Anyone else with an enemy on them within 350 px makes
  their post a spot beside the tank, on the crew's side, instead of their
  usual post off their target. The 1,000 px and 350 px are the agent's calls.
- **Pillars:** Comradery (each role covers the others: the tank holds what
  hits the crew, the crew brings it to him). Clarity (the fight stays in
  one place, readable at a glance). Creative Builds: neutral.
- **Why:** a trace of seed 1 showed the split: Volgore held 6 enemies while
  about 10 chased Mina 550-800 px away. Volgore never reacted, because his
  peel rules only look within twice his Reach (220 px at full health, and
  the healer keeps him full), and his target pick prefers what is on him.
  Mina kept backing off: the ranged post sits on the crew's side of her own
  target, so an add chasing her pushes her straight away from the tank
  (out to 2,000 px), and Zephyr followed. 8-seed batch, before / after:
  deaths 1.4 / 0, wipes 0.2 / 0, pack gathered 38% / 53%, pack spread
  379 / 231 px, Mina DPS 224 / 308, Isaac DPS 106 / 133 (further past
  "Wingers Low DMG", already flagged).
- **Status:** Accepted (requested by a human) for the behaviour; Built,
  needs review for the ranges.
- **Where:** src/CrewBrain.cpp (CrewBrain::fightSpot), PR 190

## 2026-12-10: Isaac goes to whoever is getting hurt before he casts
- **Decision (a human: "his priorities were wrong"):** the healer's fight
  post closes in on any crewmate out of heal range who is under 90% health
  or carries 3+ cleansable debuff stacks (was: under 60% health only), the
  most urgent first; while such a crewmate is out of reach, he starts no
  lantern Benediction that roots him (unless it is near-instant). The
  thresholds (90%, 3 stacks) are the agent's calls.
- **Pillars:** Comradery (the healer covers the crew, not only the tank).
  Clarity (deaths now read as a split crew, not an idle healer).
- **Why:** the death recaps showed every death with Isaac alive happened
  817-1,740 px from him (heal range 480), mostly Mina and Zephyr on a
  second pack about 1,400 px from the tank, dying to 10 Wound + Poison
  stacks with Last Light ready. He walked only under 60% health; Wounds
  take a hero from 75% to dead in about 4 s. 8-seed batch, before / after:
  deaths 2.9 / 1.4, wipes 0.5 / 0.2, Isaac DPS 130 / 106, HPS 22 / 23.
  Still open: the crew splits across two packs; the remaining deaths are
  621-1,248 px from him.
- **Status:** Accepted (requested by a human) for the priority; Built,
  needs review for the thresholds.
- **Where:** src/CrewBrain.cpp, include/CrewBrain.h,
  assets/ai/crew/Isaac.xml, PR 190

## 2026-12-10: Mending only through Kindle, 10 s, and only for heavy debuffs
- **Decision (a human's direction):** Mending lasts 10 s (was 6). The kit
  casts it only into the lantern, wherever the cursor is, and refuses a
  second one until a Kindle spreads it; Kindle puts the full 10 s on every
  ally it reaches. The pilot banks it only for an ally with more than 4
  debuffs (counted as cleansable stacks*, the agent's reading); fewer, he
  heals through them.
- **Pillars:** Strategic Crunch (a cleanse is a deliberate GCD, saved for
  when it matters). Comradery (one Mending covers the crew). Trades:
  Grace (a faster Benediction after a Mending on that ally) no longer
  happens; it needs a new trigger or removal.
- **Why:** the human wants Mending to be a lantern tool, not a single-target
  spell. 8-seed batch, before / after this change: Mending 61 / 12 casts,
  Kindle 87 / 63, crew debuffed more (Volgore 36% / 57%, Mina 11% / 27%),
  deaths 1.4 / 2.9, wipes 0.1 / 0.5, Isaac DPS 101 / 130 (±36), HPS
  19.6 / 22.2. Deaths rise as he heals through Wounds and Poison; CPU wipes
  are accepted while the pilots mature, but the 4-debuff bar may be high
  for this content (few allies carry 5+ stacks).
- **Status:** Accepted (requested by a human); the stack-count reading,
  for review.
- **Where:** src/CharacterKits.cpp, src/CrewBrain.cpp,
  assets/ai/crew/Isaac.xml, assets/text/en.txt, docs/design/ISAAC_KIT.md,
  tests/test_isaac_kit.cpp, PR 190

## 2026-12-10: Isaac's mana, Kindle and Light rescaled: Benediction is the filler
- **Decision (a human's direction; numbers marked * are the agent's calls):**
  - **Mana costs** (pool 100, regen unchanged): Benediction 22 -> 4,
    Mending 6 -> 10 (the expensive one: ten in a row empty him),
    Hallowing 9 -> 3*. Long cooldowns unchanged.
  - **Kindle cooldown 10 s -> 2.5 s.**
  - **Light:** cap 150 -> 225; a Benediction into the lantern stores 75
    Light (was half his health, 110).
  - **Damage, to keep Wingers at Low DMG*:** lantern smite 80 -> 25,
    Kindle burn 50% -> 20% of the Light it spends. At the old numbers
    the cheap Benediction took him to 231 DPS (smite) and the short Kindle
    to 181 DPS (burn).
  - **Pilot:** mana gates rescaled to the new costs*; a lantern Benediction
    no longer waits for room in the lantern; under Dawn Kindle waits for
    210 Light.
- **Pillars:** Strategic Crunch (his GCD is a choice between a lantern
  Benediction, a banked Mending and a save, not a wait for mana).
  Comradery (Kindle every 2.5 s spreads Mending and Light to the crew).
  Clarity (tooltips and kit sheet updated).
- **Why:** mana was far too pinched (WoW's least efficient spammable spell
  costs about 10% of the pool; here the filler cost 22%), and a 10 s
  Kindle could not keep up with banked Mending. 8-seed instance sim, before
  this PR / now: Benediction 40.6 / 115 casts (110 into the lantern),
  Kindle 39 / 87, Mending 48 direct / 61 all banked (Kindle cleanses 131
  allies a run), near-idle seconds 74% / 46%, Isaac DPS 95 / 101, HPS
  18.0 / 19.6, crew debuffed less (Isaac 14% / 8%, Volgore 40% / 36%),
  Light lost at the cap 1420 / 616, mana lost at the cap 195 / 197
  (loose by design). Deaths 2.1 / 1.4, wipes 0.2 / 0.1 (noise).
- **Status:** Accepted (requested by a human) for costs, Kindle and Light;
  Built, needs review for the starred numbers.
- **Where:** src/CharacterKits.cpp, src/ArenaData.cpp, include/ArenaData.h,
  src/CrewBrain.cpp, assets/ai/crew/Isaac.xml, assets/text/en.txt,
  docs/design/ISAAC_KIT.md, tests/test_isaac_kit.cpp, PR 190

## 2026-12-09: Isaac's lantern rotation: Benediction on the lantern, banked Mending, Dawn to burn
- **Decision:**
  - **Pilot** (assets/ai/crew/Isaac.xml, sensors in src/CrewBrain.cpp), as
    the human asked:
    - Benediction into the lantern is his filler: gated on Devotion 1+
      (was 3+), mana 44+ (one heal kept in reserve, was 40), and room for
      the Light or Kindle back by the time the cast lands (was Light under
      140). A second rule spends Devotion at 4.5+ before Hallowing.
    - Mending is banked, not hard-cast: the lantern is thrown to where it
      reaches the most allies a Mending would help, Mending goes into it,
      and Kindle spreads it. The only direct Mending left is on the ally in
      danger (heavy debuff, under 6 s to live) when Kindle is not back in
      1.5 s. The old bank rule never fired: it only counted allies where
      the lantern already stood.
    - Dawn (lantern burst): pack of 3+ in the light, Kindle back within
      2 s, 80+ mana. Under Dawn, Benediction into the lantern every GCD.
    - Kindle: not under 80 Light unless something is stored or Dawn is up,
      and the lantern moves to a better spot first unless it is within 5%
      (was 25% + 10).
  - **Kit** (src/CharacterKits.cpp): a Mending banked in the lantern now
    puts the full Mending (6 s of light, a pulse a second: heal, purify,
    Devotion) on every ally Kindle reaches, not just a one-off cleanse.
    The human described Kindle "applying Mending to them".
  - **Tooltips and kit sheet:** Benediction (lantern smite), Kindle (burn,
    stored Mending), Lantern, Martyr's Vow and Intercession (mana back)
    now say what they do.
- **Pillars:** Clarity (tooltips match the kit). Creative Builds and
  Strategic Crunch: every GCD is a real choice between a lantern
  Benediction, a banked Mending and a save. Trades: Wingers "Low DMG"
  (ARCHETYPES.md): Isaac's DPS rises 95 to 111, now about double
  Zephyr's. Flagged for the human.
- **Why:** the sim showed him Palming most of the fight: Benediction 40.6
  casts a run, Devotion 3+ only 30% of the time, Mending hard-cast 48 times.
  8-seed instance sim, before / after: Isaac DPS 94.9 / 110.8 (±20),
  HPS 18.0 / 24.8, Benediction 40.6 / 53.0 casts (into the lantern 28.6 /
  37.2), Mending 48.4 / 30.4 (12.2 banked, Kindle cleansing 48 allies a
  run), Dawn 0.5 / 3.9, deaths 2.1 / 1.1 (noise), wipes 0.2 / 0.1.
  Worse: debuffed time on the crew rose (Volgore 40% / 48%), Light lost at
  the cap 1420 / 2609 a run (Dawn chains spill on purpose), Devotion lost
  at the cap 31 / 53 (spread Mending pulses build it). Tried and reverted:
  a Kindle mid-cast to make room for a lantern Benediction's Light; it
  spent Kindles the banked Mending needed, debuffs doubled and the crew
  wiped in 4 of 8 seeds.
  Calls made here, for review: Devotion 1+, mana 44, Kindle floor 80 Light,
  Dawn burst at 3+ enemies / 80 mana / Kindle within 2 s, the danger
  exception for direct Mending.
- **Follow-up (a human reviewed the opener, 2026-12-10):** no direct
  Mending at all (the danger exception is gone); Kindle waits while a
  Mending is going into the lantern or should be; under Dawn, Kindle only
  once the lantern is full; Martyr's Vow for a pack on the tank only under
  60 mana (it is a mana tool); Dawn burst at 95+ mana. 8-seed batch:
  Mending 20 a run, all banked (Kindle cleanses 107 allies a run);
  Benediction 45.8; Kindle 27.5 (was 35, it now waits for the bank);
  Volgore debuffed 56% (was 40% before this PR); deaths 2.4, wipes 0.4
  (within noise of the 2.1 / 0.2 baseline). Open: a Dawn burst runs out of
  mana after about five Benedictions (22 each, 100 max), so he Palms
  through the rest of it; making it last the 10 s needs a kit change.
- **Status:** Accepted (requested by a human) for the ideas; Built, needs
  review for the numbers.
- **Where:** assets/ai/crew/Isaac.xml, src/CrewBrain.cpp,
  src/CharacterKits.cpp, assets/text/en.txt, docs/design/ISAAC_KIT.md,
  tests/test_isaac_kit.cpp

## 2026-12-09: Strategic Crunch redefined; Defenders taunt; no timing or difficulty tuning yet
- **Decision (a human's rulings, recorded as given):**
  - **Every Defender gets a taunt.** This settles the back and forth
    (11-29 "every Defender has a taunt", 11-30 Volgore without one).
    Volgore's taunt is not built yet.
  - **Strategic Crunch means limited time forces choices between valuable
    options.** It is not about walk time, pack spacing or kill speed; those
    are not sources of churn. Apply it by imagining a clock ("with 30 s,
    what would you skip?") and making the skippable things more valuable
    until the choice is hard. Offer multiple paths now; squeeze the timing
    later. Clustering content to save walking is the opposite of crunch.
    The rewritten section is in `PILLARS.md`.
  - **No tuning of timing or difficulty yet:** not walk speed, pack
    spacing, timers, kill speed or difficulty, until the four heroes and
    their CPU pilots look like beta gameplay for one hero per role.
  - **"No two runs alike" is not a fundamental goal.** What is wanted
    instead are tunable variance knobs, such as how well the crew avoids
    avoidable damage, or how fast healers react to or pre-empt big damage.
  - **Focus, in order:**
    1. The four heroes feel like real characters with rewarding moments:
       button presses, DPS/HPS curves (spikes and downtime) checked against
       high-level WoW play. Levers: role design (e.g. Wingers get a brez
       and a damage rotation to weigh healing against), hero design (e.g.
       Mina's heat and bombs), numbers, and pilot priority logic. Watch
       autoplay for flow.
    2. Instance and monster design: flows like a real dungeon, with the
       right challenge. Tank, gather and burn on trash packs comes first.
    3. Later: rewards for instances, tough mobs and objectives.
  - **Out of focus** until pulling packs and bosses is wildly entertaining:
    build scaling, roguelike death handling (can others scale up to fill a
    dead hero's place), and everything else in the game.
- **Pillars:**
  - **Strategic Crunch:** redefined around value per unit of time and
    multiple options, not travel or fight length.
  - **Creative Builds & Dynamic Play:** "no two playthroughs feel the
    same" is set aside for now in favour of variance knobs. `PILLARS.md`
    section 3 still quotes the Drive wording; this entry overrides it for
    current work.
- **Why (requested by a human):** agents misread Crunch as "less walking"
  and "faster kills", clustered content to cut travel, and fought design
  calls with it. The core loop of pulling and killing packs isn't fun yet,
  so pacing and difficulty numbers are premature.
- **Status:** Accepted (by a human, 2026-12-09)
- **Where:** `docs/design/PILLARS.md` (Strategic Crunch)

## 2026-12-09: Permadeath; a Winger's battle rez is the one way back, once per hero
- **Decision:** a hero at 0 health is dead for the rest of the run. Nobody
  stands a body up: the 3 s "stand over the body" revive is gone in every
  mode, and in an instance the dead no longer get up at the ship after
  12 s. When the whole crew is dead the run is over (a wipe no longer
  resets the pull). The one way back is a Winger's battle rez. A raised
  hero is Soul Spent (`Player::soulSpent`, sent as the `SoulSpent` player
  flag), and no battle rez works on them again that run. There are no
  charges: the limit is once per hero. The shared rule is
  `AbilitySystem::battleRez`; each Winger gets their own flavor of it.
  - **Isaac: Rekindle** replaces Ray of Benevolence (Shift+Q): a 2 s cast,
    20 mana, 60 s cooldown. It raises a dead crewmate he reaches, or one
    the lantern's light falls on (a carrier who dies drops the lantern
    where they fell). They rise with 40% health plus all the lantern's
    Light.
  - The pilot sets the lantern on a body out of reach, casts when nobody
    else is about to die in the 2 s cast, and walks to a body he cannot
    reach, even after the fight.
  - Rekindle is high priority (a human, 2026-12-09): only Answered Prayer
    and the stored-save Kindle come before it. Bodies stay where they
    fell.
- **Proposed flavors for the other Wingers** (not built; their kits are
  still four-slot arena kits with no key free):
  - **Eliana, Rewoven:** raises a body inside her Sanctuary Totem's field.
    They rise Anchored and Empowered for a few seconds, and Weakened
    enemies nearby are Unmade.
  - **Stitches, Back on the Table:** a channel beside the body. They rise
    high (70%), but every Wound on Stitches goes onto them; his kit then
    takes it back (Let Me See That).
  - **MILES, Restore from Backup:** XSS to the body from anywhere and
    inhabit it (White Hat). They rise as MILES leaves, with his Mend and
    Haste; he is exposed while inside.
- **Pillars:**
  - **Strategic Crunch:** every death now costs the run, and the rez is
    scarce and timed: cast now, mid-pull, or after the fight.
  - **Comradery in Competition:** the healer carries each crewmate's one
    second chance.
  - **Trade-off:** a dead player has nothing to do for the rest of the
    run. That is the permadeath you asked for, and it is dead time.
- **Why (requested by a human):** death did not feel punishing with free
  revives, and this is a roguelike with permadeath. Tried and dropped
  along the way:
  - the M+ "release and run back" after 12 s;
  - staying down until the pull ends: in a 200 s pull a Striker sat dead
    for 160 s.
- **Sim (8 seeds, ArenaSim --instance --brain):**
  - **Before:** deaths 1.0 a run, every one free.
  - **After:**
    - 11 deaths in all;
    - 7 raised by Rekindle, each within 1.6 to 8.8 s;
    - 4 dead for good: every one a crewmate already raised once who died
      again;
    - no wipes;
    - Isaac's DPS 111 → 88 (Ray is gone);
    - pull 4 runs 106 → 138 s.
  - The sim now keeps the dead dead, where they fell. After a cleared
    pull, the crew waits up to 75 s while Isaac walks to a body he can
    still raise. A wipe ends the run.
  - For the walk to a body, Isaac follows the pilot's own grid path. The
    crowd's navmesh is baked only around the ship, and instance pulls run
    past it, so there the crowd found no path and he stood still. The
    rest of the crew still has that limit in instance fights (open).
- **Open:**
  - Arena mode still stands everyone up between rounds
    (`bringPlayersHome`).
  - Devotion lost Ray's ~60 a run, and Mending and Hallowing now carry
    it.
- **Status:** Accepted (requested by a human); the flavors are Proposed;
  the numbers are Built, needs review
- **Where:** `src/MatchDirector.cpp`, `src/AbilitySystem.cpp`,
  `src/CharacterKits.cpp` (IsaacKit), `src/CrewBrain.cpp`,
  `src/CrewPilot.cpp`, `assets/ai/crew/Isaac.xml`, `tests/arena_sim.cpp`,
  `tests/test_isaac_kit.cpp`, `docs/design/ISAAC_KIT.md`

## 2026-12-09: Heals go to what is hovered; Hallowing is instant with two charges; lantern 1.5x
- **Decision:** an ally-targeted heal goes to the crewmate whose body or
  crew frame is under the cursor, else the lantern under the cursor, else
  the selected crewmate, else the caster (Isaac). It no longer goes to "the
  ally nearest the cursor" anywhere in range. The lantern goes on a
  crewmate's back only when they are hovered. Hallowing is instant with two
  charges, one back every 5 s. The lantern's light grows from 220 to 330.
  The CPU pilot scores a Kindle spot and a rest spot for the lantern, moves
  it and Kindles a tick later (both off the GCD), and keeps one Hallowing on
  the tank and one on the most hurt other crewmate.
- **Pillars:** Clarity (you heal exactly who you point at, body or frame);
  Strategic Crunch (two Hallowings to place, no 1.5 s cast to wait on);
  Creative Builds (lantern placement matters: what a Kindle there reaches).
  Trades a little forgiveness: a sloppy cursor no longer snaps to someone.
- **Why:** the human asked for hover-only targeting, two-charge instant
  Hallowing and a wider lantern. The selected crewmate and self as
  fallbacks, the 45 px lantern hover and the pilot's lantern scoring are
  the agent's calls, for review. Only Isaac's kit reads the new hover so
  far; other kits' ally abilities still use the cursor point.
- **Status:** Accepted (requested by a human) for targeting, charges and
  radius; Built, needs review for the fallbacks and the pilot.
- **Where:** include/NetworkProtocol.h, src/ClientPrediction.cpp,
  src/ArenaCrewHud.cpp, src/ArenaHud.cpp, src/CharacterKits.cpp,
  src/CrewBrain.cpp, assets/ai/crew/Isaac.xml, tests/test_isaac_kit.cpp

## 2026-12-09: CPU crew step out of telegraphs and ground zones
- **Decision:** The crew brain's pilots (`CrewBrain::dodge`) now get out of
  enemy mechanics:
  - **Telegraphs:** 300 ms after a non-basic telegraph shows (a human's
    reaction), a hero inside its true area walks to the nearest clear spot
    within 240 px, if they can get there before it lands. They then do not
    walk back in while it is up, and start no cast that would root them.
  - **Ground zones:** they leave enemy ground zones (Acid Splash) at once.
    Fight spots inside a harm score lower.
  - **Casts:** a cast already under way is finished if there is time to
    finish it and still get out; otherwise a new move order cancels it.
  - **Not dodged:**
    - Basic swings and slams: the melee give-and-take.
    - Anything nobody could leave within 240 px, such as Blood Toll's 900 px
      reach.
    - Unstable Pulse, which has no warning.
- **Results (8-seed instance batch, before → after):**
  - Avoidable damage: 16.7% ±1.0 → 7.5% ±1.2 of all damage taken.
  - Avoidable hits: 18.1 → 5.7 a minute.
  - Per run:
    - Acid 778 → 159.
    - Sweeping Breath 1293 → 458.
    - Crushing Blow 480 → 169.
    - Venom Volley 340 → 251.
  - Volgore takes 16.1/s → 11.1/s.
  - Pull times are within noise and there are no wipes.
  - Deaths: 1.8 ±0.7 → 2.5 ±1.3, inside the spread. None of the new ones
    came from a dodgeable mechanic: they were hulk hits and poison ticks.
  - Isaac heals 20.5 → 17.7 HPS, mostly because there is less to heal.
    About one of his casts a run is now cut by a step-out.
- **Pillars:**
  - **Clarity:** a telegraph now means something to the CPU crew as it does
    to a player, and the avoidable-damage metric now measures the content
    (how fair each warning is) rather than pilots who never moved.
  - **Strategic Crunch:** a step-out costs a CPU hero damage time
    (Volgore 154 → 148 DPS, Zephyr 62 → 53, both within noise), the same
    trade a player makes.
  - **Comradery:** CPU teammates no longer eat every cone, so the humans
    beside them are not carrying bots that stand in fire.
- **Why:** The pilots stood in everything: 55% of mechanic damage was
  avoidable. Rejected alternatives:
  - Dodging on sight, with no reaction delay: superhuman, and it would hide
    mechanics whose warning is too short.
  - Dodging basic swings: melee would never land.
  - Using the drawn telegraph instead of the true area: Blood Toll is drawn
    at 120 px but reaches 900, and Venom Volley is drawn at 90 but reaches
    650. **Flag:** that gap is a Clarity problem for human players, left for
    review.
  - **Flag:** Unstable Pulse has no warning at all and is now the largest
    mechanic loss after Blood Toll (about 1,070 a run). PILLARS.md asks that
    attacks that hurt be telegraphed and dodgeable, so it is a Clarity
    conflict in the content, not something the pilots can fix.
- **Limits for review:**
  - The navmesh is baked around the ship only, about 22% of the instance,
    so off it the walk out is checked against the collision map along a
    straight line.
  - The fallback pilot (no `--brain`) does not dodge.
  - The numbers to review are the 300 ms reaction, the 240 px step and
    finishing a cast when there is time.
- **Status:** Built, needs review
- **Where:** `src/CrewBrain.cpp` (`dodge`, `holdCasts`, `harmsAround`),
  `src/CrewPilot.cpp`, `include/Enemy.h` (`Telegraph`),
  `src/EnemySystem.cpp`, `tests/test_crew_dodge.cpp`

## 2026-12-09: Isaac moves as himself: his own takes, and a real run
- **Decision:** Isaac and Zephyr no longer share a single animation. Both
  had been cut from Mixamo's magic pack, and ten of Isaac's moves played the
  same take, at the same window, as one of Zephyr's (Palm was Gust, Dawn was
  Hurricane, Ray was Squall...). Isaac now has 11 new takes picked for a
  paladin-priest (prayer for the 2.5 s Benediction wind-up, Magic Heal for
  Mending, sword-and-shield casting, power-up and block for Hallowing,
  Sanctuary and the Vow, wide arms for Dawn, a resurrection cast for Last
  Light) and his own keyed Ray, Kindle and Answered Prayer back. His run is
  Mixamo's Slow Run; the keyed jog had a short stride that read as sliding.
- **Pillars:** Clarity. Two casters doing the same gesture blur who did
  what; a healer who prays while the big heal winds up tells the crew it is
  coming. Each clip's window is trimmed so the release shows early (Palm's
  throw lands on frame 2).
- **Why:** the human reported he looked like Zephyr and slid around.
- **Status:** Built, needs review. Seen in previews and in a recorded fight
  (`docs/prototype/isaac_own_moves.png`). Gaps: Sanctuary's power-up is a
  small motion at game size; Benediction and Dawn come from takes that start
  alike, so Dawn begins at the arms-wide part. His sheet is 6808 x 6624,
  over the forge's 4096 guide, as it already was (6440 square).
- **Where:** `tools/sprite_forge/actors/isaac.py` (`MOCAP_KIT`, `KEEP`),
  `art/models/mocap/Isaac_*.json`, `assets/sprites/actors/Isaac.png`,
  `docs/design/ISAAC_KIT.md` (Art).

## 2026-12-09: Isaac reworked: Benediction heals, Mending cleanses, the lantern fights, pain pays mana
- **Decision:**
  - **Wingers can deal damage** (ARCHETYPES.md: "No DMG" becomes "Low
    DMG", well below a Striker's). Isaac's first: a Benediction cast on the
    lantern smites every enemy in its light for 80, and Kindle burns the
    enemies in its light for 50% of the Light it spends.
  - **Mending is a cleanse, not a heal:** its heal drops from 15% to 5% of
    the target's health (no cooldown). A Mending cast on the lantern is
    stored, and the next Kindle cleanses every ally it reaches.
  - **Mana:** Palm of Light pays 4 mana on an ally (and heals 4%), 2 on an
    enemy (was 1.5, enemies only). Intercession and Martyr's Vow give back
    50% of the damage he takes for the ally as mana.
  - **Pilot** (assets/ai/crew/Isaac.xml): Benediction is the heal; Mending
    only for a debuff worth 8% of the ally's bar (12% on the one in danger),
    never on the tank while hit and never the same ally twice in 5 s; saves
    before a telegraphed blow lands (Sanctuary, Intercession, Martyr's Vow);
    the lantern stands between the tank and the pack; Palm weaves onto the
    most hurt ally in reach. The ranged heroes no longer lean into the
    lantern's light (it now stands on the pack).
  - The sim shows his mana, Devotion and Light, and Answered Prayer as a
    bar ending in a check or a cross.
- **Pillars:** Strategic Crunch (Mending is a choice made for a debuff; he
  is never stuck waiting on mana; saves are spent before the blow).
  Comradery (his damage in a lull and his autos on allies help the team;
  bleeding for an ally refuels him). Creative Builds (lantern build and
  spend). Clarity (the gauges and prayer bars in the sim). Trades: Wingers
  now take a little of the damage space the archetype table kept for
  Strikers.
- **Why:** in the sim he auto-attacked for nothing, spammed Mending (it was
  his most mana-efficient heal: 15% for 6 mana) and cast Benediction 11
  times a run. With Mending weak, mana ran dry 57% of the time (income
  ~1050 a run, spend ~1430), which is a broken design, not a choice. The
  human asked for Benediction-first healing, lantern damage, a stored
  cleanse, mana from his autos on allies and from Intercession and Vow.
  The numbers (5%, 80, 50%, 4/2 mana, 50% pain to mana, cleanse
  thresholds) are the agent's calls, for review.
  8-seed instance sim, before / after: Isaac HPS 26.5 / 41, DPS 0 / 29,
  Benediction 11 / 65 casts a run, Mending 144 / 22, mana under 22 for
  57% / 11% of the fight (57% was the first rework pass). Open: deaths
  rose from 0.4 to 2.4 a run, chains of Wound and Poison deaths in pulls 4
  and 5; not yet explained.
- **Status:** Accepted (requested by a human) for the ideas; Built, needs
  review for the numbers and the pilot.
- **Where:** src/CharacterKits.cpp (IsaacKit), src/CrewBrain.cpp,
  assets/ai/crew/Isaac.xml, docs/design/ARCHETYPES.md, tests/sim_metrics.h,
  tools/sim_charts/index.html

## 2026-12-08: Mina plays football: her moves are Mixamo soccer takes
- **Decision:** her twelve moves use 13 takes from Mixamo's Soccer Game
  Pack, retargeted onto her model (the human approved the download). Soccer
  Pass for Boot Shot, Strike Forward Jog for Kick and Scatter Shot, Chip
  for Stick, Penalty Kick, Scissor Kick for Bicycle Kick, Throw In for the
  Big One, Spin for Step-over, a juggle for In the Zone, Kick Up for Call
  for It, Trip into a short lie and Standing Up for Dive, and a soccer jog
  for her run. Her idle, hit, death and Detonate (fists up) stay
  hand-keyed. Each take is trimmed so contact lands early.
- **Pillars:** serves Clarity (each button has its own motion, and they
  read as football, which is her fantasy) and Strategic Crunch (trimmed
  lead-ins, and Dive's clip is as long as its 1 s of safety). Trades a
  little Clarity: Kick and Scatter Shot share a clip, and In the Zone and
  Call for It are small motions at game size.
- **Why:** before this, twelve moves shared four keyed clips, so most
  buttons looked alike. The soccer pack fits her kit nearly move for move.
  The hands-on-hips idle stays because it is her outline (silhouette.py).
  Known gap: the Big One on her back hides the Throw In's arms from behind
  and stays on her back through the throw.
- **Status:** Built, needs review
- **Where:** `tools/sprite_forge/actors/mina.py` (`MOCAP_KIT`,
  `joint_table`), `art/models/mocap/Mina_*.json`,
  `assets/sprites/actors/Mina.png`, manifest, `src/ArenaView.cpp`
  (`actionClip`), `docs/design/MINA_KIT.md`,
  `docs/prototype/mina_soccer_ingame.png`, `mina_bicycle_kick.png`

## 2026-12-08: Mina's pilot times Penalty across the execute window
- **Decision:** Her CPU predicts Penalty's damage ((30 + 12 per Heat) x
  2.5, with 20% headroom for amps and crits) against the execute target.
  - **Early in the window** (the target would live through Penalty):
    Penalty is top priority, to set up the primed Detonate that executes
    everyone in the blast. It waits for a hot ball (6+ Heat) unless the
    target is under 25% (the window is closing) or alone (3+ Heat).
  - **Late in the window** (Penalty would kill it): Penalty is only a
    finisher, low in the list, and only if under half of it would be
    overkill. Otherwise the target is left to anything else.
  - The execute target is the enemy with the most health left below 40%
    (no longer the mark first: Mark moves onto it anyway).
  - Penalty's numbers moved into `Arena::Tuning` so the kit and the pilot
    read the same ones.
- **Pillars:** Strategic Crunch (when to press Penalty depends on how far
  into the window the target is), Creative Builds & Dynamic Play (Penalty
  is pressed to set up Detonate, not as a stand-alone nuke).
- **Why:** A human asked for overkill-aware Penalty use, prioritised early
  in the window and lower as it closes, since a Penalty that kills loses
  the Detonate empower. In 8 seeds against the previous pilot: Penalty
  overkill 655 to 283 a run (10% to 4% of its damage); Penalty presses 29
  to 36, executes 18 to 24; primes cashed by a blast 24 to 30; execute
  bonus from Detonates 5.9k to 8.6k a run; enemies caught by the spread
  12 to 25 (kills through it 4 to 8). DPS 277 ±22 to 266 ±35 (within
  noise); deaths 1.0 to 0.4. **Calls made here, for review:** the 20%
  headroom, the 25% "window closing" line, and the 50% overkill limit.
- **Status:** Accepted (requested by a human); thresholds built, need review
- **Where:** `assets/ai/crew/Mina.xml`, `src/CrewBrain.cpp` (`execSurvives`,
  `execOverkill`, `penaltyDamage`), `include/ArenaData.h`,
  `src/CharacterKits.cpp` (`penalty.damage`, `penalty.overkill` counters)

## 2026-12-08: Mina: Penalty first, then a primed blast executes everyone
- **Decision:**
  - **Kit:** a Detonate or Big One that catches Penalty's primed target
    (within 4 s) is an execute on every enemy it hits: everyone in it
    below 40% takes x2.5 too (the primed target keeps x2.5 below 40%,
    x1.5 above). Penalty's tooltip says so.
  - **Pilot, the execute:** Penalty waits for a hot ball (6+ Heat, 3+ on
    a lone target) and skips slivers (10% health or less). It picks the
    enemy with the most health left below 40% (was the lowest share). A
    hot ball that is away is called home first (Call for It), so Penalty
    puts it in on the target, then Detonate cashes the prime. A ramped
    Stick no longer goes off while Penalty is ready for an execute.
  - **Pilot, Stick:** only with a purpose: with both balls in play, the
    one at her feet (one less to juggle); a hot ball (4+ Heat) on a big
    one at 40-60% health (about to be executed) or with poise over 60%
    (about to break); or a lone target. No longer "any big one, or short
    of energy". Call for It to build needs 3+ enemies on the way (was 2).
  - Unchanged: the ball re-forms 1.2 s after a Detonate (the human asked
    for "a second or two"; it already was).
- **Pillars:** Strategic Crunch (the order matters: build, Penalty,
  Detonate, inside a 4 s window), Creative Builds & Dynamic Play (Penalty
  and Detonate now multiply each other instead of competing), Clarity
  (every press in the sim's timeline now says which pilot rule made it and
  what the kit did: which ball, Heat, ramp).
- **Why:** A human read the timeline and found the order backwards:
  Penalty fired at 0 Heat the moment anything dropped below 40% (often a
  sliver), and Detonate spent the Heat before it. They asked for Penalty
  then Detonate, for the primed execute to reach everyone in the blast,
  and for Stick to be used to set up an execute or a break, or to park one
  of two balls. In 8 seeds: DPS 262 ±32 to 277 ±22 (within noise); Heat
  read by a Penalty 4.3 to 7.4; Penalty presses 38 to 29 a run, its
  damage up 15%; execute bonus damage from Detonates 2.7k to 5.9k a run,
  12 enemies a run caught by the spread (4 killed); Stick 38 to 20
  presses. **Calls made here, for review:** the thresholds (6 Heat, 10%
  health, 40-60% for the Stick setup, 60% poise); that the spread needs
  the blast to catch the primed target (not just any blast within 4 s);
  that a primed target above 40% still gets only x1.5.
- **Status:** Accepted (requested by a human); thresholds built, need review
- **Where:** `src/CharacterKits.cpp` (MinaKit::blast), `assets/ai/crew/Mina.xml`,
  `src/CrewBrain.cpp` (execute pick, `tHp`, `tPoise`, `execHp`),
  `assets/text/en.txt`, `tests/test_mina_kit.cpp`

## 2026-12-08: Mina's rework: build, cash in without spending, spend
- **Decision:** Mina's buttons get three jobs (`MINA_KIT.md`).
  - **Build:** Kick costs 25 energy (100 max, 12 a second; a Perfect Kick
    gives 15 back). Stick sends a ball (the Big One first) to ride one
    enemy: +1 Heat every 1.5 s and +10% blast a second, up to +60%. Call
    for It brings every ball back, +1 Heat for each enemy it passes.
  - **Cash in without spending:** Penalty is an execute: 30 + 12 per Heat,
    x2.5 below 40% health, no Heat spent, cooldown 8 s (was 10). With the
    ball at her feet it goes in and stays on the target; the target is
    primed for 4 s (her next Detonate or Big One on it: x2.5 below 40%,
    else x1.5). Scatter Shot: five balls of 10 + 6 per Heat, no Heat spent,
    cooldown 10 s (was 12).
  - **Spend:** Detonate and the Big One, now scaled by Stick's ramp.
  - Mark Your Man: cooldown 15 s to 3 s (still off the GCD), so she can
    move it onto who she is executing; Penalty goes to the mark first.
  - Her CPU: mark and Penalty anything below 40% in reach, Detonate onto a
    primed target, Scatter Shot on 2+ in the fan, Penalty a lone or big
    one, Call for It through 2+, Stick big ones or when short of energy,
    Kick only with energy.
- **Pillars:** Creative Builds & Dynamic Play (no dominant button:
  Detonate 61% to 47% of her damage; Penalty, Scatter Shot, Stick and Call
  for It all pressed 20-38 times a run), Strategic Crunch (energy makes
  each Kick a choice; the nuke is a sequence with a 4 s window), Clarity
  (each button has one job), Comradery (executes and Golazos still feed
  the crew).
- **Why:** A human set the intent: build (Kick, Stick, Call for It), cash
  in without spending (Penalty, Scatter Shot), spend (Detonate); Kick with
  a cost; Penalty an execute that primes a Detonate; Mark quick to move.
  In 8 seeds her DPS is 262 ±32 (was 286 ±31, noise), Kicks 147 a run
  (was 337). **Calls made here, for review:** the energy numbers; Penalty
  moves the ball onto its target when it is at her feet (so "Penalty into
  Detonate" lands on it); the prime's x1.5 above 40%; Call for It returns
  both balls; Scatter Shot needs only a ball (not at her feet). Energy is
  a new replicated field (`kitMeter`), shown as text on her HUD for now.
- **Status:** Accepted (requested by a human)
- **Where:** `src/CharacterKits.cpp` (MinaKit), `src/ArenaData.cpp`,
  `include/Player.h`, `include/NetworkProtocol.h`, `src/NetworkProtocol.cpp`,
  `src/CrewBrain.cpp`, `assets/ai/crew/Mina.xml`, `src/CrewPilot.cpp`,
  `src/ArenaHud.cpp`, `assets/text/en.txt`, `tests/test_mina_kit.cpp`,
  `docs/design/MINA_KIT.md`

## 2026-12-08: The CPU crew gathers the pack, tank first
- **Decision:** CPU Volgore uses Chain Drag to gather: when 2+ enemies on
  the crew are inside its grip (twice his Reach) but out of his swing, he
  drags them in (aimed at their centre). CPU Zephyr holds Vortex to full
  (1.2 s, radius 240) on the pack's centre when 3+ engaged enemies are
  spread out, but only while the tank's Chain Drag is cooling (not ready,
  and not used in the last second): the tank gathers first, the others
  fill in, as a human crew would call it.
- **Pillars:** Comradery in Competition (the tank sets up the crew's area
  damage; the others follow his lead instead of racing him), Strategic
  Crunch (gathers spent where they matter, not on cooldown), Creative
  Builds & Dynamic Play (area buttons and gathers combine). Clarity is
  unchanged.
- **Why:** A human asked for both heroes to gather at the start of a pull,
  with the tank going first. In 8 seeds: Vortex 0 to 13 presses a run,
  Chain Drag 8 to 15 (4.3 enemies a press); Chain Drag opened all 40 pulls.
  Mina's Detonate hits 4.3 enemies a press (was 3.8) and her DPS went 238
  to 286 (±31-41); deaths 2.1 to 1.5. The pack's "gathered %" did not move
  (46 vs 50, noise): it counts 3/4 of the pack within 170 of one enemy,
  which a pack on the tank mostly is anyway. A human tank gets the same
  deference: Zephyr waits while a human Volgore's Chain Drag is ready.
- **Status:** Accepted (requested by a human)
- **Where:** `src/CrewBrain.cpp` (Volgore `outer`, `outerCenter`),
  `assets/ai/crew/Volgore.xml`, `src/CrewPilot.cpp` (`tankGathering`,
  Zephyr's Vortex)

## 2026-12-08: Mina's Boot Shot never takes her ball
- **Decision:** Mina's auto (Boot Shot) is always a mini ball (10 in 40).
  It used to kick her ball at the target when it sat at her feet (one head,
  16 damage, no Heat), about 50 times a run. Her CPU now spends a full ball
  as it lands (at her feet or in its Perfect window) on Penalty (a big or
  nearly dead target), Stick (a big one in a thin pack) or Scatter Shot (a
  spread pack). A clump still gets Kick and Detonate mid-bounce.
- **Pillars:** Strategic Crunch (a ball at her feet is now a decision, not
  something the auto spends for her), Creative Builds & Dynamic Play (room
  for her other buttons). Trades a little Clarity of feel: the auto no
  longer touches the ball she is watching, which is simpler to read.
- **Why:** A human asked: the auto should not use her main ball, so she
  has reason to press her other buttons. **Flagged:** in an 8-seed run it
  barely moved them: Penalty 4 to 7 a run, Stick 1 to 2, Scatter Shot 0
  to 0.2, while her DPS went 269 to 238 (inside the noise, ±40-49). The
  ball reaches 10 Heat mid-bounce and Detonate, which has no cooldown and
  hits about 4 enemies a press, cashes it in first; Penalty, Stick and
  Scatter Shot are on 10-12 s cooldowns. That is a kit design question
  (Pillar 3: no dominant option), left for a human.
- **Status:** Accepted (requested by a human)
- **Where:** `src/CharacterKits.cpp` (MinaKit case 0),
  `assets/ai/crew/Mina.xml`, `assets/text/en.txt`,
  `tests/test_mina_kit.cpp`, `docs/design/MINA_KIT.md`

## 2026-12-08: Mina's Big One is a second ball at her feet
- **Decision:** R drops the Big One at Mina's feet as a second ball with
  its own Heat. Kick (Q) sends it first when it is hers to kick, else her
  own ball. It flies like her ball: 3 heads (+1 Perfect, +1 In the Zone),
  18 damage a head (×1.5 Perfect), +1 Heat a head (+1 more Perfect), then
  back to her with its own Perfect window (a white ring and "KICK NOW").
  Step-over picks up either ball. R again sets it off wherever it is (40 +
  14 per Heat, in 140 + 10 per Heat); after 12 s it goes off by itself.
  The CPU sets it off among 2+ enemies at 8+ Heat, or at 10 near any.
- **Pillars:** Strategic Crunch (two balls to juggle, and when to cash the
  big one in), Creative Builds & Dynamic Play (the ultimate now plays
  through her core loop instead of beside it), Clarity (the Big One shows
  where it is, at her feet or out, and when it can be Kicked Perfect).
- **Why:** A human asked for it, and it matches the original design ("the
  Big One as a second ball with its own Heat"). The built version was a
  lobbed, stationary bomb: her ball reached it only 3 times a run, because
  the Kick picks an enemy first. In an 8-seed run the Big One now does
  about 5,000 damage a run (was about 3,000), is Kicked about 17 times a
  run (7 Perfect) and goes off at about 8 Heat (was 5). Mina's total DPS is within noise (260-269 vs 281 ±
  23-49). **Flagged:** her ball no longer bounces off the Big One (the
  "+1 to both" rule is gone), and Kick sends the Big One first even when
  her own ball is the one with the Perfect window.
- **Status:** Accepted (requested by a human)
- **Where:** `src/CharacterKits.cpp` (MinaKit), `include/ArenaData.h`
  (`MINA_BIG_PERFECT_BIT`), `src/CrewBrain.cpp`, `src/CrewPilot.cpp`,
  `assets/ai/crew/Mina.xml`, `src/ArenaCrewHud.cpp`, `src/ArenaHud.cpp`,
  `tests/test_mina_kit.cpp`, `docs/design/MINA_KIT.md`

## 2026-12-08: Mina's pilot holds the ball for a Golazo; bot presses match the server
- **Decision:** Mina's CPU pilot Detonates in the pack only at 10 Heat
  (a Golazo: allies close by get Empowered), not at 8. Her Mark Your Man,
  Penalty and Stick rules first check the target is in range. For every
  CPU hero, a button counts as ready only when the server would take the
  press: the action lock now holds off-GCD buttons too, as it does on the
  server.
- **Pillars:** Comradery in Competition (her best play now pays the crew:
  "when I win, we win"); Strategic Crunch (hold for the Golazo or cash in
  now is the decision her kit is built around).
- **Why:** An audit of her rotation found two bugs and one choice. A
  press the kit refuses (target out of range, or the action lock) still
  "fired" its rule, so every rule below it was skipped: Mark Your Man on a
  far target froze her whole rotation for up to 36 s, about 7% of her
  fight time. Spending at 8 Heat rarely reached the Golazo. Over seeds 1
  to 8, holding for 10: her amp to the crew 28 to 93 per second, Mina DPS
  259 to 281, Volgore 168 to 204, the route about 356 s to 295 s.
- **Status:** Built, needs review
- **Where:** `assets/ai/crew/Mina.xml`, `src/CrewBrain.cpp` and
  `src/CrewPilot.cpp` (`slotReady`)

## 2026-12-08: Mina's Detonate is off the global cooldown
- **Decision:** Detonate no longer triggers or waits on the global
  cooldown, so Mina can set the ball off mid-bounce right after a Kick.
  Her CPU pilot also cashes in a full ball at her feet (Penalty, Stick,
  Scatter Shot, point-blank Detonate) instead of Perfect Kicking at 10
  Heat, where a Kick adds nothing.
- **Pillars:** Strategic Crunch (the "when do I set it off" call is now a
  live, split-second decision); Creative Builds is at risk, because
  Detonate is now 65% of her damage (see Why).
- **Why:** The kit sheet's core play, "Detonate mid-bounce", was
  impossible: a Kick's 600 ms GCD outlasts the ball's ~580 ms trip, so
  Detonate only came ready once the ball was home. A person could not do
  it either. The sim showed her full 81% of the time and below the tank on
  damage. Over 8 seeds her DPS goes from 152 ± 12 to 244 ± 34 (Volgore
  173); pulls 2 to 4 clear 20 to 30% faster. Rejected: a bot-only fix
  (spend at her feet) reached 194 and left the kit broken for players.
  Flag: Penalty, Scatter Shot, Stick and Call for It are now rarely used;
  check them against elites and the boss before retuning.
- **Status:** Built, needs review
- **Where:** `src/ArenaData.cpp` (Mina's ability 3), `assets/ai/crew/Mina.xml`,
  `tests/test_mina_kit.cpp`, `docs/design/MINA_KIT.md`

## 2026-12-08: A new move order cancels a cast; casting roots you
- **Decision:** While a hero casts they cannot move (unchanged). A *new*
  move order (a key pressed, a stick pushed or a click) during the cast
  stops it, exactly as if it had been interrupted (cooldown and kit
  stop rules unchanged). A move held since before the cast began does not cancel it until
  it is let go and given again (the latch), so holding a direction while
  pressing a cast still casts. The CPU crew stands still while casting.
- **Pillars:** Strategic Crunch (committing to a cast is a real choice,
  and backing out of it is a split-second decision you can make);
  Clarity (the player's own input decides; casts are never eaten by a
  movement key they were already holding).
- **Why:** Asked for by a human. The alternative, any movement input
  cancels, would make casting while holding a direction impossible, so
  the latch was added. Caveat: click-to-move sends a steady analog
  direction, so a second click in the same direction mid-cast may not
  read as a new order. Worth a playtest.
- **Status:** Accepted (requested by a human); the latch and the crew
  standing still are agent choices, needs review
- **Where:** `src/ServerGameState.cpp` (`applyClientInput`),
  `src/AbilitySystem.cpp` (`cancelCastByMove`, `stopCast`),
  `src/CrewPilot.cpp`

## 2026-12-08: Combat dice follow the match seed
- **Decision:** The combat RNG (crits, dodges, procs) is seeded from the
  server's match seed instead of a fixed number.
- **Pillars:** Creative Builds & Dynamic Play (no two runs alike). It
  also makes balance work honest: sims now vary by seed.
- **Why:** Every run rolled the same dice, so the sim's "one run" was one
  fixed sample that flattered some heroes (Zephyr's DPS was ~121 on the
  old dice, ~60 to 70 averaged over seeds). Balance is now judged on
  seed batches (`ArenaSim --seeds N`, mean with 95% interval).
- **Status:** Built, needs review
- **Where:** `src/ServerGameState.cpp`, `AbilitySystem::reseed`

## 2026-12-08: Match metrics are exact, time-stamped and charted
- **Decision:** The combat ledger books every reduction and amp exactly,
  step by step, and checks per hero that damage in equals damage taken
  plus overkill plus mitigation. It records one sample per second and an
  event list (presses, cast stops with reason and source, breaks, kicks,
  deaths), and a chart viewer draws them. This is the base for a
  post-match stats screen.
- **Pillars:** Comradery in Competition (credit for helping others:
  mitigation and amps you gave are counted and shown); Clarity (after a
  match, players can see what happened and why).
- **Why:** Asked for by a human: the data drives balance and will be
  shown to players, so it must be accurate. Read-only: no gameplay
  changed. Gap found, not fixed: instance mob specials and boss attacks
  do not apply Weakened, so Weakened does nothing against them.
- **Status:** Accepted (requested by a human)
- **Where:** `src/AbilitySystem.cpp`, `src/EnemySystem.cpp`,
  `tests/sim_metrics.h`, `tools/sim_charts/`, `docs/design/SIM_METRICS.md`

## 2026-12-07: Wound and Poison are damage; the CPU crew stays together in instances
- **Decision:**
  - **Wound and Poison ticks on a hero now go through the normal damage
    path.** They used to take health directly, so Sanctuary's shield,
    Martyr's Vow, Answered Prayer, damage-taken reductions and Isaac's
    saves could not touch them, though they were what killed the crew
    (the death recaps: almost every death was ticks). Now a shield soaks a
    bleed, the Vow shares it, and a prayer-armed heal lands before the
    killing tick. Enemies' Wound is unchanged.
  - **Instance runs drop the planet's "go back to the ship" rules** for
    the CPU crew: no retreating to the ship under 35% health and no walking
    home as the round clock runs down. In the yard they walked healthy
    heroes 6000 px out of the fight while the tank died alone.
  - **A caster on one of the crew is the crew's fight** even if it stands
    far from the rest of them (a Hexer poisoned Mina to death while the
    crew walked on).
  - **Isaac's CPU:** Answered Prayer only when the heal he is casting is on
    the ally in danger (it arms that heal; on anyone else it saved no one);
    once an ally's time to death is short, his heals go to them; no long
    cast on someone else while an ally is in danger (a cast cannot be
    called off and his saves are on the GCD); his post keeps the whole crew
    in reach and closes on a dying ally out of range.
- **Pillars:** Clarity (a save does what its tooltip says against what is
  actually killing you); Comradery (Isaac's saves now matter in the fights
  that need them).
- **Result (seeds 3 and 7, which play out the same):** from 4-11 deaths and
  a timed-out pull 4 to 0 deaths, all five pulls cleared, pull 4 in 72 s,
  crew DPS about doubled. Isaac presses 11 of 12 buttons; Last Light is
  never needed.
- **Conflicts / open:** with the crew finally playing together, segment 1
  looks **too easy**: nobody dies and first kills come at 12-40 s, below
  the "every loop two or three times before things die" target. Tuning is
  the next step, not done here. Volgore never presses Into the Red: a
  cautious pilot keeps the passive; a risk dial for pilots (and a skill
  dial, to see how high the execution bar is) is proposed, not built.
- **Status:** Built, needs review
- **Where:** `src/EffectManager.cpp`, `src/AbilitySystem.cpp`,
  `src/CrewPilot.cpp`, `src/CrewBrain.cpp`, `assets/ai/crew/Isaac.xml`,
  `src/CharacterKits.cpp`

## 2026-12-07: Sims judge play, not just outcomes: a combat ledger per button
- **Decision:** `ArenaSim --instance` now reports, per hero and per
  button: damage (and how much went into a stunned, airborne, grappled or
  Off Balance enemy), healing, overheal, healing eaten by heal absorbs,
  damage kept off allies (shields by who cast them, guards like
  Intercession and Martyr's Vow), own defences, poise, poise breaks, and
  interrupts split **hard** (a lockout: a kick, or a poise break, which
  silences) and **soft** (a stun or knock that stops a cast, no lockout).
  Also: casts per button, buttons used of the kit, how long each cooldown
  sat ready, casts the hero cancelled on themselves vs. ones crowd control
  cancelled, damage share by mob kind, and a recap of every death (health
  over the last 5 s, what hit them, their own buttons ready, Isaac's saves
  and distance, his last save). `--metrics FILE` writes it as JSON. Guide:
  `docs/design/SIM_METRICS.md`.
- **Pillars:** none directly; it serves all four by letting us tell a
  badly piloted hero from a badly tuned fight. A sim with bots that play
  wrong tunes the game wrong.
- **Why:** outcomes alone (deaths, clear time) cannot say whether Isaac
  wasted Last Light or whether Mina hit the wrong target. First reads from
  seeds 3 and 7: Isaac never casts Last Light (it was ready at every
  death); more than half his saves land on an ally above 60%; one death had
  him 1500 px away; Zephyr cancels about 10 of his own casts a run; most
  deaths are Wound and Poison ticks, not big hits. Those are pilot
  problems to fix before tuning health or damage.
- **Gaps:** a save's target is guessed (the lowest ally) because a cast
  does not record it; Answered Prayer only counts when it stops a lethal
  hit; Tailwind's and Hurricane's crew value is not measured.
- **Status:** Built, needs review
- **Where:** `tests/sim_metrics.h`, `tests/arena_sim.cpp`,
  `src/AbilitySystem.cpp` (Ledger), `src/EnemySystem.cpp` (interrupts)

## 2026-12-07: Instance 0, segment 1 built; trash health, evade, and pilots that play the kits
- **Decision:** the yard (segment 1) is playable in instance mode: 15
  pulls of trash, four pylons sealing gate 0, pillars that break casters'
  line of sight. Bosses are deferred. Built with it:
  - **Trash health** up so every hero runs their gameplay loop two or
    three times before things die: thug 2000, enforcer 2800, hexer 2200
    (hulk 6000, ringleader 5000, pylon 2500 unchanged).
  - **Evade:** an instance mob that loses every target walks home and
    resets (not pylons, not camp guards), as in the M+ reference.
  - **Zephyr's cycle** (per the user, modelled on Arcane Mage): Hurricane
    lasts 15 s on a 90 s cooldown, Storm Cell 12 s on 45 s, so burn and
    mini burn alternate; Calm Before the Storm takes 3 s to full effect,
    45 s cooldown, and refills his mana; the Hurricane adds high mana
    regen. His CPU holds 4 Static, cashes it in only before a refill, loads
    the Storm Cell with a Squall just before it erupts, and keeps Tailwind
    up with occasional Squalls between burns.
  - **Playmakers stand in kick range** (380 px from the caster they must
    kick, 480 px leash), and fall back to Pressure Drop, Thunderclap or
    Thunderbolt when Stolen Breath is on cooldown.
  - **Isaac's behaviour tree:** a save ladder by time-to-death (Answered
    Prayer, Kindle a stored save, Intercession on a big telegraphed hit,
    Martyr's Vow, Sanctuary, Last Light, then Dawn and the heals), and the
    crew's ranged posts lean into his lantern's light.
- **Pillars:** Strategic Crunch (pulls long enough to make decisions,
  short enough to stay urgent); Comradery (kicks and saves are team
  plays); Creative Builds (Zephyr's burns line up with the crew's).
- **Conflicts (Clarity):** frenzy stacks and heal absorbs are not shown
  on screen; the Hulk uses the Behemoth body; the ringleader's tint is not
  drawn; the sim's bots still need harness help (a regroup when the crew
  loses the fight). Pull 4 (two Hulks) can time out at 240 s.
- **Status:** Built, needs review
- **Where:** `src/EnemyInstance.cpp`, `src/ArenaData.cpp`,
  `src/CharacterKits.cpp`, `src/CrewPilot.cpp`, `src/CrewBrain.cpp`,
  `assets/ai/crew/Isaac.xml`, `docs/design/ZEPHYR_KIT.md`

## 2026-12-07: Instance 0's floor plans, packs and bosses, for review
- **Decision (proposed):** the concrete Instance 0, written as data
  (`tools/maps/instance0_layout.py`) so the reviewed plan is what gets
  built: three segments (a yard sealed by four pylons, a corridor of egg
  pens, a gate room with a bound mini-boss and a fork), 40 packs (median 3
  mobs), 15 planned pulls whose forces match the reference's pull for pull,
  boss gates at 43/61/100%, 79% of the map's forces needed. Thirteen trash
  mobs, a mini-boss and three bosses, each mechanic written with the answer
  it asks for and the reference role it fills.
- **Pillars:** Strategic Crunch (route planning: 10 off-route packs, a fork
  of short against rich, chain pulls where aggro rings overlap); Clarity
  traded (twelve bodies for eighteen roles: tints on shared bodies; the
  Prisoner body as an enemy); Creative Builds (each segment asks different
  questions).
- **Why:** a human asked to see the floor plans, the packs and the bosses
  before the instance is built, to check they pass the smell test for a
  control. Finding while designing: our crew has one interrupt and no
  instant dispel, where the reference expects several kicks; the design
  keeps the reference's demand so the control can show the gap.
- **Review (a human, same day):** the priority is the *feel of M+ trash
  packs*. Agreed plan: build segment 1's trash first (the yard's four pulls
  and the pylon gate), add line of sight (pillars, corners; casters need
  sight to cast) so a tank can pull casters around a corner, and defer the
  bosses (which also tracked the reference too closely). Health is not
  tuned to kill times (every attempt so far had packs evaporating before
  anything moved or cast): the target is that **every hero goes through
  their full rotation two or three times before anything in a pull dies**.
  The interrupt economy stands: the Playmaker's *entire* job is crowd
  control and interrupts, so one dedicated stopper is the design, measured
  rather than changed.
- **Status:** Proposed; segment 1 slice approved to build (a human)
- **Where:** `docs/design/INSTANCE_0_PLAN.md`, `docs/design/INSTANCE_0_PACKS.md`,
  `tools/maps/instance0_layout.py`, `tools/maps/plan_instance.py`,
  `docs/design/img/instance0_plan*.png`

## 2026-12-07: The planet gives way to instances; Instance 0 is an M+ control
- **Decision:** the open planet, its biomes and its objectives are to be
  replaced by instanced dungeons near the crash site, built like WoW
  dungeons: authored pulls, choke points, boss gates, a forces bar and a
  timer. The first, Instance 0, is a **control**: an original dungeon built
  to the measured shape of a real Mythic+ dungeon (Altar of Fangs: pull
  count, forces, boss gates at 43/61/100%, pack sizes and spacing, travel
  between pulls, and the answer each mechanic asks for). Its layout, enemies
  and bosses are our own; nothing is copied beat for beat. The planet code
  is shelved behind a flag, not deleted: biomes come back later, around the
  instances.
- **Pillars:**
  - **Strategic Crunch** decided it: route planning, which packs to chain or
    skip, and where to spend cooldowns, under a timer, with no empty
    walking. One-minute pulls (2026-12-06) made the open map's dead time
    worse.
  - **Clarity:** serves. A fixed instance can be learned.
  - **Creative Builds & Dynamic Play:** traded against. A fixed layout
    goes against "no two runs alike", and against `MAP_PIPELINE.md`'s
    premise that the map is the game, with a different route every run.
    Variety has to come from other layers: key levels, affixes, infusion
    drops, pack variants. Fights asking different questions in each segment
    is also how builds start to matter (horizontal scaling).
  - **Comradery in Competition:** serves; a shared timer and one result.
- **Why:** a human: there is no reason to scale builds horizontally, and so
  little difficulty scaling that vertical scaling barely matters. The
  control separates the two possible causes. If the crew fails a dungeon
  built to proven proportions, the fault is kits and numbers. If it clears
  on target and still feels flat, the fault is enemy and layout design.
  Mapping the reference's mechanics to answers shows our role tools exist
  (interrupt, control, dispel, taunt, brace), but most of our enemies never
  ask for them: no frontals on trash, no enrage, no dispellable debuffs, no
  soaks, no death bursts. A beat-for-beat recreation was ruled out; the
  shape and the answers are enough for a control.
- **Follow-up (a human, same day):** rounds and the timer are dialled back
  until the instance plays well. A match is crash site to last boss; the
  storm, rounds, raids, night and scrap banking are off. The run clock is
  shown and recorded but has no stakes. This trades against **Strategic
  Crunch** for now (no clock pressure; the pressure is the pulls
  themselves) to isolate the instance's design, which is the point of a
  control. The timer comes back once pulls and bosses feel right.
- **Follow-up 2 (a human, same day):** no key levels or difficulty
  scaling yet; aggro range about 20 yards (18 m, 990 px, from 620 px), and
  the layout's spacing is sized from it; existing models only. Casting
  from the checked-in bodies is in `INSTANCE_0.md`. Clarity flags: two
  casters would share the Channeler's body, the Burner is off-genus, and
  Boss 3 uses Mordryn's demon form.
- **Follow-up 3 (a human, same day):** the walks between packs (about 11 s
  in a segment, about 44 s after a boss, at our hero speed) are accepted
  for now. This trades against **Strategic Crunch** (dead time) to keep
  the control true to the reference's proportions; revisit once pulls and
  bosses play well.
- **Status:** Proposed (direction, the rounds/timer pause, aggro range,
  existing models and the walk times accepted by a human; casting and
  details need review)
- **Where:** `docs/design/INSTANCE_0.md`

## 2026-12-06: A pull lasts about a minute (enemy health x4)
- **Decision:** every enemy's health is multiplied by
  `Tuning::ENEMY_HEALTH_SCALE` = **4.0** at spawn. That covers every
  `ENEMY_DEFS` row, the pack Brute (now 5600) and Hexer (2600), the boss
  and the objectives' questions. The grunt is 2000. Training dummies are
  not scaled. Roof turret damage is multiplied by the same factor, so it is
  still two shots a grunt and six a Brute. Enemy damage is unchanged.
- **Target:** the Mythic+ test pack takes about 60 s against a CPU crew of
  four. A human timed a real M+ opening pull at 45 s, then pointed out
  that 45 s is a trained group burning it down under Bloodlust (playtest
  2026-12-06, after "3 s kill times? That's barely time to make a single
  cast"). Time does not grow in step with health:

  | Multiplier | Test pack clear time |
  | --- | --- |
  | x1 | 16 to 20 s |
  | x2.5 | 31 to 34 s |
  | x3 | 35 to 45 s |
  | x4 | 51 to 62 s, one pull in 18 timed out |
  | x4.5 | 47 to 61 s, no longer than x4 (seed noise) |
- **Pillars:**
  - **Strategic Crunch:** serves, at risk. A one-minute fight needs
    something to decide in it, or it is dead time, so the intentional-packs
    work is now urgent. Match pacing (rounds, objectives, the boss) was
    built around fast kills and has not been retuned (below).
  - **Creative Builds:** serves. Rotations, combos and cooldowns play out
    inside one fight.
  - **Clarity:** neutral.
- **Results:** ArenaSim on the planet, CPU crew with the crew brain
  (Volgore, Isaac, Mina, Zephyr), seeds 1 to 3, time from first hit to
  death, median:
  - **Grunt:** 3 s before, now 13 to 27 s.
  - **Brute:** 6 s before, now 18 to 28 s.
  - **Matriarch:** 17 to 25 s before, now 21 to 242 s.
  - **Matches:** three wins, but they run 618 to 1014 s against 523 to
    621 s before.
- **Conflict, not yet resolved:** the `PlanetMatches` test fails. It is
  the legacy crew (Suds, Gravon, Isaac, Zephyr) with no crew brain, in god
  mode. It loses in round 3 after 35 minutes, completing 3 objectives, and
  the boss takes 275 s. It passed at x3. Match pacing needs a decision
  from a human: retune the rounds, objectives and boss for longer fights,
  or keep that test on the brain crew.
- **Sim fix:** the pack trial (`--pack`) counted every enemy with a pack
  role as part of the pull. With map elites now Brutes, every pull timed
  out. It now counts only the enemies the trial spawns.
- **Status:** Built, needs review. The target is the human's; x4.0 is
  measured against it.
- **Where:** `include/ArenaData.h` (`ENEMY_HEALTH_SCALE`, roof turrets),
  `src/EnemySystem.cpp` (`spawn`, Hexer), `tests/arena_sim.cpp` (pack
  trial); branch `crew-ai-libs`.

## 2026-12-06: Every creature on the map uses the Mythic+ pack tuning
- **Decision:** the enemies on the planet and the arena use the numbers the
  twelve-slot kits were tested against (`MPLUS_SPIKE.md`, the test pack):
  - **Elite Venoxarid grunt (the enforcer):** now the pack Brute wherever it
    spawns: 1400 health (was 280), 22 damage (was 18), a Crushing Blow every
    fourth swing, and a Wound capped at 3. Map camps, outposts and raid
    leaders included. Two things come with the Brute role: its **Miasma**
    (heroes within 200 px of it gain Poison every 3 s, up to 2 stacks), and
    CPU damage dealers waiting for the tank before they hit it.
  - **Venoxarid grunt:** 500 health (was 70). The test pack has no grunt;
    500 sits under the Hexer (650) and puts a camp of three or four grunts
    and a Brute at about 15 to 20 s, near the test pack's 25 s.
  - **Roof turrets:** 250 / 315 / 385 damage by ship tier (was 75 / 95 /
    115): two shots a grunt, six a Brute. Not the x7 that would keep the
    one-shot, because the turrets shoot anything and would melt the
    Behemoth, the Defender's question.
  - Damage is unchanged apart from the Brute's: grunt and caster hits were
    already on the pack's scale. The Channeler, Juggernaut, Warden,
    Behemoth and the boss already had Mythic+-era health and are unchanged.
  - The other genera's swarmers, casters and brutes (24 to 400 health) are
    not fielded on any map, only by cheats, and are untouched.
- **Pillars:** Strategic Crunch serves: a pull now lasts long enough to
  need decisions (who to kick, when to use the cooldown). Creative Builds
  serves: rotations, combos and infusions get time to play out. Clarity
  serves: the Brute's Crushing Blow telegraph now appears in the overworld.
- **Why:** playtest (a human): "packs and mobs die before I can even cast a
  single spell". The map's 216 camp enemies were all Venoxarid grunts on
  the old 70-health number: the kits were retuned for the test pack, and
  the overworld was never moved with them. ArenaSim, all-CPU crew with the
  crew brain, three seeds on the planet (time from first hit to death,
  median):
  - **Grunt:** 0.6 s, then 3.0 to 3.5 s.
  - **Enforcer:** 1.6 to 2.2 s, then 5.6 to 6.8 s.
  - **Outcomes:** all six planet and four arena matches won before and
    after, with 0 hero deaths after.
  - **Not fixed:** the crew still never dies, so the packs bite no harder
    than before. Damage, pack makeup and pack mechanics are the next step
    (intentional packs), not this one.
- **Status:** Accepted (requested by a human) for following the test pack's
  tuning; the grunt's 500 and the turret numbers are Built, needs review.
- **Where:** `src/ArenaData.cpp` (grunt), `src/EnemySystem.cpp` (an elite
  grunt is a pack Brute), `include/ArenaData.h` (roof turrets),
  `tests/test_roof_turrets.cpp`, `tests/arena_sim.cpp` (time-to-kill
  report); branch `crew-ai-libs`.

## 2026-12-06: The tank leads the crew to objectives, over the player
- **Decision:** the crew brain leads the crew to objectives:
  - **Who leads:** the tank leads the crew whenever there is one, CPU or
    human, even with a human damage dealer or healer in the crew. With no
    tank, the human leads.
  - **What the CPU tank picks:** an objective by walking distance, skipping
    any that would not leave time to get home before night. Derelict
    turrets come first, because they hold the ship in the finale. It
    re-picks twice a second.
  - **How the crew does it:** the tank pulls the objective's guards first
    (an outpost is its camp; kills count inside the ring, so the tank holds
    the pack there). Then one CPU works it on the interact timer while the
    tank stands guard on the side facing the nearest threat and the rest
    cover from behind, holding. The worker keeps working through the fight
    the repair's alarm draws.
  - **Who works it:** not the healer if anyone else can. The tank only when
    nobody else can (the tank kills most, so it carries most scrap: a
    turret repair costs 8). A worker carrying a heavy load spends it on the
    turret instead of walking home to bank it.
  - **Covering the human:** a human already working an objective is always
    covered by the crew.
  - **What is covered:** derelict turret, capture outpost and pit trap so
    far.
  - **Safety rules:** a pull the tank cannot close on for 4 s is given up
    for 30 s, with its objective. Enemies attacking the ship pull the crew
    into a fight wherever it is.
- **Pillars:** Comradery in Competition serves: the crew plays the map with
  you instead of only fighting. It also trades a little: with a CPU tank,
  you follow rather than choose. A human decided it (the WoW dungeon model,
  where the tank sets the route). Strategic Crunch serves: the crew uses the
  round's time on objectives and heads home in time. It weakens a little
  for a human who wants another objective, because the CPUs do not follow
  them there.
- **Why:** before, no bot code read objectives at all. ArenaSim, all-CPU
  crew, three seeds on each map (classic, then brain):
  - **Matches won:** 4 of 6, then 6 of 6.
  - **Derelict turrets:** 0 of 12, then 8 of 12.
  - **Outposts:** the same or one more.
  - **Little John:** sometimes fewer (not on the crew's list yet; the old
    bots get it by fighting its guardian).
  With a stand-in human damage dealer, a match completed 1 objective with
  the classic crew and 9 with the brain (both turrets). Scrapyards, probes,
  frogs, gas and medpacks are not handled yet. Neither are pings to send
  the crew somewhere.
- **Status:** Accepted (requested by a human): the tank leads; the rest is
  Built, needs review
- **Where:** `src/CrewBrain.cpp` (Objectives), `assets/ai/crew/crew.xml`,
  `src/CrewPilot.cpp` (worker), `src/ServerGameState.cpp`
  (`startObjectiveInteraction`), `tests/arena_sim.cpp` (objectives line).

## 2026-12-06: CPU crew on a shared brain: tank-led pulls, posts around the pack (spike)
- **Decision:** CPU heroes run on a crew brain (`CrewBrain.h`) built on two
  libraries: Recast/Detour (navmesh plus DetourCrowd for walking and
  avoidance) and BehaviorTree.CPP (a coordinator tree, and rotation trees
  in `assets/ai/crew/`). The coordinator picks one crew mode per tick:
  - **Travel:** formation slots around the tank (else the human; see the
    entry above, the tank leads); melee on the flanks, ranged 110 px back,
    healer 175 px back.
  - **Pull:** a CPU tank picks the camp ahead of the human (or the nearest
    real pack) and opens on it, hooking it with Chain Hook when in reach.
    The other CPUs hold 220 px behind and do not touch the pack, even a
    channelling caster, until something is on someone.
  - **Fight:** the tank holds the pack's far side; melee stand behind the
    pack, ranged fan out 25 degrees off the axis at 85% of their range, the
    healer within reach of the tank. Each spot is scored over 33 nearby
    points: walkable, out of the front arc of enemies hitting someone else,
    ranged off melee range, not on an ally, sticky so it does not jitter.
  Volgore's and Mina's rotations moved to tree files, rule for rule. Zephyr
  and Isaac keep their C++ rotations (no tree yet). Revive, back to the
  ship, block a Behemoth and free prisoners keep the old rules. The healer
  now stops at heal range of a hurt ally instead of walking onto them. On
  by default; `Client --embedded --classic-crew` turns it off to compare.
- **Pillars:** Comradery in Competition (the human plays with a crew that
  waits for the tank, peels and stands where a teammate would; solo
  playtests now give feedback on the game, not on the bots). Clarity (the
  pack visibly faces the tank, the crew's spots are readable). Strategic
  Crunch is touched: CPUs wait behind the tank before a pull, a short pause
  that is intended.
- **Why:** playtest: CPUs followed in single file, did not let the tank
  lead, and stood anywhere in pack fights. ArenaSim, all-CPU crew, eight
  camp pulls on each of three seeds (classic, then brain): single file
  21-30% of walking time, then 2-9%. Non-tanks in an enemy's front arc 42-58%
  of fight time, then 6-11%. Ranged and healer in melee 15-44%, then 0-3%.
  The pack on the tank 51-92%, then 95-99%. Outcomes are mixed and not yet a
  clear win: mean clear 14-21 s (classic 19-20 s); one seed has 3 of 8
  pulls that never finish, because the tank goes after stray enemies; on
  another seed the brain crew dies more (Volgore 3, Zephyr 2, classic 0).
  Libraries over our own code: the user asked not to reinvent wheels.
  HFSM2 and AI Toolkit were rejected, because the ability system already
  owns cast states and utility scoring is a few lines.
- **Status:** Built, needs review (spike on branch `crew-ai-libs`)
- **Where:** `include/CrewNav.h`, `src/CrewNav.cpp`, `include/CrewBrain.h`,
  `src/CrewBrain.cpp`, `src/CrewPilot.cpp`, `src/ServerGameState.cpp`,
  `assets/ai/crew/`, `tests/arena_sim.cpp` (`--brain`, `--human`, `--camp`,
  `--snapshot`), `docs/design/img/crew_brain_spike.png`.

## 2026-12-06: The roster is cut to the four twelve-button heroes
- **Decision:** only Volgore (Defender), Zephyr (Playmaker), Isaac (Winger)
  and Mina (Striker) can be picked on the select screen or fill a CPU crew
  slot. Every other hero sits in the "Kits in development" row, which
  cannot be picked, until its kit is redesigned. The old kits stay in the
  code, the tests and ArenaSim; `Arena::isOnRoster` (`src/ArenaData.cpp`)
  is the one list to extend.
- **Pillars:** Creative Builds & Dynamic Play is traded away for now: one
  hero per role means no choice within a role, and every crew is the same
  four. Clarity serves: every hero on the roster plays on the same
  twelve-button layout, so players learn one set of controls. Requested by
  a human to playtest the new kits together.
- **Why:** the twelve-button kits are the direction for everyone; mixing
  them with four-button kits in one crew tests neither well.
- **Status:** Accepted (requested by a human)
- **Where:** `include/ArenaData.h`, `src/ArenaData.cpp` (`isOnRoster`),
  `src/UISystem.cpp` (select screen), `src/MatchDirector.cpp` (`fillCrew`).

## 2026-12-05: Mina becomes a twelve-button Striker with a C4 ball
- **Decision:** Mina's kit is twelve buttons built around **one C4 ball**
  (`docs/design/MINA_KIT.md`), designed with the human in this session. The
  character fantasy: a former football star turned space bounty hunter, a
  marksman who is ranged but not a caster, bouncing a ball off heads like a
  thrown shield.
  - **Kick (Q)** sends the ball at the enemy nearest the cursor. It bounces
    off 3 heads (+1 Heat each, 0 to 10) and comes back. Pressed as it lands
    (150 ms before to 200 ms after), the Kick is **Perfect**: +1 Heat, one
    more head, 1.5x damage, faster.
  - **Same move, different outcome.** Every ball move has a weaker form in
    the same motion when the ball is not at her feet: a mini ball that
    explodes on contact and never adds Heat. A mistimed Kick still deals a
    little damage, but builds nothing.
  - **Boot Shot (auto)** kicks the ball at her target when it is at her feet
    (no Heat; one head, then back), else a mini ball. So if she is late to
    Kick the returning ball, her auto takes it and that trip's Heat is lost.
    The auto leaves the ball alone for the 200 ms Perfect window.
  - **Each ball move does something different to the Heat:**
    - Kick builds it.
    - Stick (W) holds it, riding one enemy.
    - Detonate (E) spends it in an area (20 + 10 per Heat, 70 + 9 per Heat
      radius; a Golazo at 10 Empowers allies).
    - Penalty (Shift+Q) spends it on one target with no splash
      (40 + 16 per Heat, x1.5 below 40%).
    - Scatter Shot (Shift+E) splits it into five blasts.
    - Bicycle Kick (Shift+W) leaves it armed where she stood as she flips
      away.
    - Call for It (Shift+F) brings it back through the pack, keeping Heat.
  - **The Big One (R)** is a second bomb with its own Heat. Her ball
    bounces off it and her blasts near it heat it. R again sets it off;
    otherwise it goes off by itself after 12 s.
  - **The rest:** Mark Your Man (F) is a bounty. The ball goes to the mark
    first, and its death Empowers the crew and gives +2 Heat. In the Zone
    (Shift+R) gives a faster ball, +1 head and a doubled Perfect window. Step-
    over (D) is unchanged. Dive (Shift+D) is unchanged.
  - **Replaced from the 2026-12-04 draft:** Through Ball, Strike, the Long
    Shot, GOAL!!!!, Handball!, Set Piece, Extra Time and Give-and-Go.
- **Pillars:** Strategic Crunch (keep the rally going for Heat, or cash in
  now? The returning ball is a timing beat every second, and the auto takes
  it if she is late). Creative Builds (Detonate, Penalty and Scatter Shot
  spend the same Heat three different ways, each for a different shape of
  pack, so no one of them dominates; all her blasts are Explosions for
  infusions). Comradery (the bounty and a Golazo Empower the crew; Stick
  can pin the brute that is chasing the healer). Clarity (a ring closes on
  her feet as the ball returns and turns white when a Kick will be Perfect;
  the HUD reads "KICK NOW"; a ball away from her shows the blast Detonate
  would make there).
- **Why:**
  - **The human's design.** These are the human's choices:
    - Captain America with a ball.
    - Moves have with-ball and without-ball forms.
    - A timed kick rewards skill, and mistiming only costs the Heat, not the
      damage.
    - The auto can take the ball but adds no Heat.
    - A C4 ball she triggers herself.
    - The Big One as a second ball with its own Heat.
  - **No two ball moves alike.** The human warned that the ball moves must
    not feel the same, so each was given one job on the Heat: build, hold,
    spend in an area, spend on one target, split, leave behind, or recall.
  - **Two open questions were left to defaults:** the ball bounces off
    enemies only, and the auto's kick hits one target.
  - **Balance:** about the old four-button Mina's pace. ArenaSim `--pack 6`
    over 8 seeds has a mean clear of about 17.8 s (16.9 s before), with
    1 wipe in 48 pulls.
    - Her pilot lands about 80% of its Kicks as Perfect, which a human will
      not match, so a person playing her will likely be a little slower.
    - The pilot is the reason the numbers are conservative: it holds the
      ball at 10 Heat too long.
  - **Trade-off flagged (Clarity):** with- and without-ball forms share one
    animation by design. The difference is shown only by the result: a heavy
    hit and a Heat pip, or a small puff. Playtest whether that reads.
  - **Trade-off flagged (Clarity):** the 10 Heat pips over the ball are
    small at game size; the HUD bar is the reliable read.
  - **Art:** her moves still share her four old clips.
  - **The balls are her models** (asked for by the human): her C4 ball, the
    Big One and the mini balls are drawn from `MinaBomb.glb` and
    `MinaBigBomb.glb` through the MinaBombs prop sheet
    (`tools/sprite_forge/actors/mina_bombs.py`), rolling while they fly. A
    mini ball is the C4 ball at about two thirds of its size (Clarity: a
    mini reads as "her ball, but less", and the Big One's harness and lights
    tell it apart from her ball at a glance).
- **Status:** Built, needs review (design agreed with the human; numbers and
  feel need a playtest)
- **Where:** `src/CharacterKits.cpp` (`MinaKit`), `src/ArenaData.cpp`,
  `include/ArenaData.h` (`MINA_*`), `src/CrewPilot.cpp` (`minaInput`),
  `src/ArenaCrewHud.cpp` (ball, timing ring, Big One, mark),
  `src/ArenaHud.cpp` (Heat bar), `src/ArenaView.cpp` (clip map),
  `tests/test_mina_kit.cpp`, `docs/design/MINA_KIT.md`

## 2026-12-03: Training gets a healer drill
- **Decision:** when a Winger is in the training room, three practice allies
  appear (a Gravon tanking the tank dummy, a Mina at the clump, a Zephyr
  behind). They take real damage on a 24 s script: the tank dummy's own
  swings and Crushing Blows on the tank, 2% chip a second on two of them, a
  30% volley on all three at 8 s (red rings for 1.5 s first), and a 75%
  killing blow on Mina at 18 s (red rings for 2 s). One who goes down is
  back 3 s later. The training panel's Healing and HPS already count it.
- **Pillars:** Clarity (every big hit is telegraphed, so the drill teaches
  reading a spike and answering it); Strategic Crunch (the volley and the
  killing blow come close enough together that spending every save on one
  leaves the other uncovered).
- **Why:** a human asked for something in training for a healer to work
  on; the room only had enemy dummies and effect-lab allies who never take
  damage. A new `Player::drillPatient` lets a training ally take damage.
- **Status:** Built, needs review
- **Where:** `src/ServerGameState.cpp` (`updateHealerDrill`),
  `include/Player.h`, `src/AbilitySystem.cpp`, `src/MatchDirector.cpp`

## 2026-12-03: Isaac becomes a twelve-button lantern healer
- **Decision:** Isaac's four-button kit (Ray spam, Lifeline, the Blessing,
  Flash of Sanctity) is replaced by a twelve-slot kit with mana
  (`docs/design/ISAAC_KIT.md`): slow, thick heals (Benediction 2.5 s for
  half a bar; Mending; Hallowing), Devotion from fighting that makes
  Benediction fast, Grace from Mending, and a lantern that stores overheal,
  heals cast at it, and one Sanctuary or Last Light, released by Kindle (off
  the global cooldown, mid-cast). Saves on long cooldowns: Sanctuary,
  Martyr's Vow, Last Light, Answered Prayer, Intercession; Dawn as his
  window. Ray is now an 8 s cooldown. Mixamo magic-pack animation for the
  moves; his hand-keyed idle and run are kept. A new engine hook lets a kit
  scale a cast's time as it begins (`Kit::castTimeScale`), and
  `AbilitySystem::finishCastNow` lands a cast at once.
- **Pillars:** Strategic Crunch (every cast is a bet on who needs it; the big
  saves are one-of-each, so spending them on one ally leaves the next
  uncovered; mana makes Benediction spam run dry). Comradery (the crew sees
  a heal coming, Answered Prayer and Intercession are "he saved me"
  moments, Kindle saves the ones he is not casting on). Creative Builds
  (the lantern stores any heal or save; Devotion, Grace and Light link the
  heals). Clarity: watch it. Grace, Hallowing and Intercession show only as
  short gold rings on the ally. His buttons and passive use the human-made
  icon sheet (`assets/ui/abilities/isaac_*.png`).
- **Why:** a human's design (this conversation): Holy Paladin's beacon is
  set-and-forget and its big heals faded; Isaac keeps big heals and makes
  the beacon a thing he plays. Ray was spammed as the auto and looked odd,
  so it became a cooldown and Palm of Light is the auto. Judgment was
  dropped for big careful tools. Answered Prayer has one 20 s cooldown
  instead of two charges; Sanctuary is a large shield (it shows on every
  health bar). Lifeline and the Blessing are gone: the rocks no longer
  matter to him. Sim (`ArenaSim --pack 6`, crew Volgore, Isaac, Mina,
  Zephyr): 6/6 cleared, no deaths, mean 16.9 s.
- **Status:** Built, needs review
- **Where:** `src/CharacterKits.cpp` (IsaacKit), `src/ArenaData.cpp`,
  `include/ArenaData.h`, `src/AbilitySystem.cpp`, `src/ArenaCrewHud.cpp`
  (the lantern), `src/ArenaHud.cpp`, `src/ArenaView.cpp`,
  `src/CrewPilot.cpp`, `tests/test_isaac_kit.cpp`, `tests/arena_sim.cpp`,
  `tools/sprite_forge/actors/isaac.py`, `art/models/mocap/Isaac_*.json`

## 2026-12-02: Zephyr's ability icons, with Thunderbolt and Storm Front swaps
- **Decision:** Zephyr's twelve buttons and his Tailwind passive use the
  human-made icon sheet (cropped to 128 px, like Volgore's). Rising Gale's
  button shows Thunderbolt's icon and name at 4 Static; Calm Before the
  Storm's shows Storm Front while that window is open. Gust, the auto-attack,
  has no icon yet.
- **Pillars:** Clarity: the button says what Q will do now, and that the
  burst window is open, without reading the pips.
- **Why:** the swaps reuse the HUD's alternate-form path (El Presidente,
  Mordryn), read from Zephyr's replicated kitMode.
- **Status:** Built, needs review
- **Where:** `assets/ui/abilities/zephyr_*.png`, `src/ArenaData.cpp`
  (`zephyrAlternate`), `src/ArenaHud.cpp`

## 2026-12-02: Poise: control a Playmaker builds, breaks and times
- **Decision:** every pack enemy has a poise bar (0-100; 300 for bosses and
  the Behemoth). Any hero's hit adds 2; a Playmaker adds most of it.
  - **Winded** from 60: its windups and recovery run 20% slower and its hits
    deal 15% less.
  - **Break** at full: its cast is interrupted (hard casts too), it is
    Stunned and **Off Balance** (+25% damage taken from everyone, so the
    Striker opening is on too) for 2 s, then Silenced for 3 s. Poise starts
    again from 0 at once and anyone may fill it, while it is still down:
    stun-locking is allowed (a human's call). A boss or the Behemoth only has
    its telegraphed blow cancelled and is Off Balance (+20%) for 5 s.
  - Drains 15/s once nobody has shaken it for 3 s.
  - Drawn as a thin bar under the enemy's health, hidden at 0, amber once
    Winded, flashing white while Off Balance. A break shows "BREAK" where it
    happened; breaks close together in time and place merge into
    "BREAK xN" (a mass break was an unreadable pile of words).
  - Only Playmakers lock out casting (breaks, Stolen Breath). No other role
    has a true interrupt today, so nothing else changed.
- **Pillars:** Strategic Crunch (control becomes a rotation: build, hold,
  release on the windup; a reactive button on a long cooldown is not).
  Comradery (a break opens the Striker's window and stops the Brute's blow;
  every hero chips at the bar, so a crew without a Playmaker still breaks
  the odd enemy). Clarity is the risk: one more bar on every enemy. It is
  thin, hidden at 0, and needs a look in a full fight with a human.
- **Why:** the Playmaker conversation (ZEPHYR_KIT.md): crowd control has to
  be what keeps the damage curve smooth and what ramps the crew's damage.
  Interrupts and stuns on cooldowns made a Playmaker a panic-button role.
  Poise is enemy-side, so every later Playmaker reuses it.
- **Status:** Built, needs review
- **Where:** `include/Enemy.h`, `include/ArenaData.h` (Tuning POISE_*,
  OFF_BALANCE_*, WINDED_*), `src/AbilitySystem.cpp` (`addPoise`,
  `breakPoise`, Off Balance and Winded in the damage paths),
  `src/EnemySystem.cpp` (drain, Winded attack rate), network (enemy state
  +3 bytes, `PoiseBreak` event), `src/ArenaView.cpp`, `src/ArenaClient.cpp`,
  `tests/test_zephyr_kit.cpp`

## 2026-12-02: Zephyr becomes a twelve-button caster: the storm that builds
- **Decision:** Zephyr's kit is rebuilt to ZEPHYR_KIT.md (copy and numbers
  are working text for a human's pass; no icons yet):
  - **Mana** (his breath), 100, back 3/s in combat and 8/s out. A light
    budget, not his game (a human's call): a gale ramp roughly pays for
    itself; holding Thunderbolt does not.
  - **Static** 0-4: Rising Gale (Q, 1 s cast) builds it; Squall (E) spends
    it; Hurricane and Storm Cell fill it on cast. Each Static is +1 Haste for
    his casts only. At 4, Q is **Thunderbolt** (50 poise, no Static spent).
  - **Squall**: a slow squall (450 px/s) at the target, 10 poise per Static
    around it, double on the target; gives the crew **Tailwind** (Haste, a
    stack per 2 Static, up to 5; fades a stack every 2 s, 10 s after the
    last Squall).
  - **Hurricane** (R, 1 s channel, 90 s): Static fills when the channel
    completes; for 10 s enemies within 450 drift in at 40 px/s and his
    poise is doubled. A Storm Cell seeded in it erupts as it collapses.
  - **Storm Cell** (F, instant, off the GCD, 45 s): fills Static; stores
    half of all poise its target takes, from anyone, for 6 s; then every
    enemy within 300 gains all of it at once (and a short shove).
  - Shift row: Stolen Breath (interrupt, 4 s Silence), Pressure Drop (+35
    poise), Thunderclap (lightning on him: knockback, poise by closeness),
    Calm Before the Storm (mana ramps for 6 s, then Storm Front: +30%
    damage and poise for 8 s), Slipstream (dash to an ally, they get 2
    Haste, enemies blown back), Updraft (1 s knock-up, poise on landing).
  - **Cast times** are new to the game: a cast starts the global cooldown,
    roots him, shows its progress as his cast bar (the HUD's cast strip),
    and a Stun, Silence or being thrown stops it with nothing spent.
  - HUD: a blue mana bar under his health, four Static pips, a Tailwind
    count. In the world: the Hurricane's wind wall around him, a growing
    swirl with the stored number on a Storm Cell's carrier.
  - His CPU pilot plays the rotation (kicks, Pressure Drop on a Crushing
    Blow, Tailwind upkeep, Thunderbolt stun-lock, the Hurricane entry).
- **Differences from the sheet, all small, for a human to confirm:**
  - Casting **roots** him (WASD does nothing) instead of movement
    cancelling the cast: with click-to-move, a cancel on any move order
    would stop most casts by accident.
  - The squall **aims ahead** of its target rather than homing: clients
    draw projectiles on a straight line.
  - Static's Haste speeds **his casts only**, not his feet: the game's Haste
    is also +20% move speed per stack and caps at 5, so +4 from Static would
    have doubled his speed and left no room for Tailwind.
  - Gust keeps his old 330 range (the sheet said 240; that was a misread).
- **Pillars:** Strategic Crunch (keep Static for his target or spend it for
  the crew; burn now or save the Hurricane). Comradery (Squall is a crew
  buff; Storm Cell grows with the crew's hits; breaks open the Striker's
  window). Creative Builds (Static, Tailwind, poise and mana are new axes).
  Clarity is the risk in a big burn (pull in, Thunderclap out, eruption);
  the merged BREAK callout was one fix, and it needs a human's eye.
- **Why:** the conversation that designed him (ZEPHYR_KIT.md): an Arcane
  Mage-style ramper, big burn / mini burn cycles, a stun-locker between.
  Trades: he is weaker outside his windows. If that time plays as dead
  time, that is the first thing to fix.
- **Status:** Built, needs review
- **Where:** `src/CharacterKits.cpp` (ZephyrKit), `src/ArenaData.cpp`,
  `include/ArenaData.h`, `src/AbilitySystem.cpp` (cast times),
  `include/Player.h`, `src/CrewPilot.cpp` (`zephyrInput`),
  `src/ArenaHud.cpp`, `src/ArenaView.cpp`, `tests/test_zephyr_kit.cpp`,
  `docs/prototype/zephyr_break_in_hurricane.png`,
  `docs/prototype/zephyr_play_made.png`

## 2026-12-02: Zephyr animated from Mixamo's magic pack
- **Decision:** Zephyr's sprite is baked from Mixamo animation (the Pro
  Magic Pack) retargeted onto his fitted skeleton, one clip per button:
  `gust`, `gale`, `thunderbolt`, `vortex_hold`, `vortex`, `squall`,
  `hurricane_cast`, `hurricane`, `storm_cell`, `breath`, `pressure`,
  `thunderclap`, `calm`, `updraft`, `dash`, plus `idle`, `run`, `hit`,
  `death` and a `cast` loop played while any cast winds up. Each clip is a
  window of a take picked from its motion profile. His hand-keyed clips are
  kept as `legacy_clips()` but no longer baked.
- **Pillars:** Clarity (a caster reads as a caster: a raised hand for a
  gale, both arms overhead for Thunderbolt, a crouch and burst for
  Thunderclap, a visible wind-up while a cast runs).
- **Why:** the human asked for Mixamo animation as Volgore had. The sheet is
  6936 x 6840, over the 4096 guideline in ART_DIRECTION.md, but smaller than
  Volgore's (7700 x 7448), Wade's and Gravon's. **Clarity flag:** the
  silhouette lineup now marks Jeff / Zephyr as a look-alike (size 0.73,
  shape 0.73): Mixamo's plain standing idle dropped his raised-gauntlet
  stance from the shape brief. Fix by keying his idle back to that stance,
  or picking a more distinctive idle take.
- **Status:** Built, needs review
- **Where:** `tools/sprite_forge/actors/zephyr.py` (`MOCAP_KIT`,
  `joint_table`), `art/models/mocap/Zephyr_*.json`,
  `assets/sprites/actors/Zephyr.png`, manifest
## 2026-12-05: Every build beats its bare kit; Chimera is the one to watch; Overkill's dead half fixed (G5, #127)
- **Decision:**
  - **Build lab (sim only):** `ArenaSim --preset Hero=Build` hands a bot
    its build's whole end state as round 1 starts, through the normal slot
    rules: core, deep tree to tier 4 (Exalted), shallow tree to tier 3,
    other trees to tier 2. A wide build takes every tree to tier 3, with one
    genus per tree. `--bare Hero` keeps the suit empty. Either way that bot
    never slots again. Every build costs the same 17 Raw infusions.
  - **Result:** 80 seeds per row (20 each from seeds 1, 101, 201, 301), the
    default crew. Score vs the same hero's bare kit; z is the difference
    over its standard error.

    | Build | Hero | Score (bare) | vs bare | Dmg out | Heal out | Hero downs | Crew downs |
    |---|---|---|---|---|---|---|---|
    | bare kit | Suds / Gravon / Isaac / Zephyr | 3115 / 4774 / 1468 / 5974 | | 4049 / 12727 / 0 / 9044 | 0 / 0 / 2319 / 0 | 0.23 / 0.71 / 0.83 / 0.35 | 1.75 / 2.46 / 1.65 / 1.52 |
    | 1. Permafrost Lockdown | Zephyr | 7157 | +20% (z 5.8) | 14100 | 0 | 0.08 | 0.85 |
    | 2. Puppet Master | Zephyr | 8393 | +40% (z 11.7) | 26055 | 0 | 0.00 | 0.70 |
    | 3. Gravity Well | Zephyr | 8380 | +40% (z 12.6) | 9470 | 110 | 0.09 | 1.04 |
    | 4. Hot Potato | Zephyr | 8824 | +48% (z 14.4) | 12584 | 0 | 0.17 | 1.24 |
    | 5. Battery | Isaac | 4289 | +192% (z 36.7) | 11170 | 1403 | 0.19 | 0.53 |
    | 6. Plague Doctor | Isaac | 4052 | +176% (z 23.5) | 0 | 516 | 0.00 | 0.03 |
    | 7. Courier | Isaac | 1214 | **-17% (z -6.8)** | 0 | 1318 | 0.06 | 0.19 |
    | 7. Courier | Zephyr | 6732 | +13% (z 4.2) | 11050 | 0 | 0.11 | 1.34 |
    | 8. Thornwall | Suds | 5748 | +85% (z 17.4) | 13571 | 0 | 0.03 | 1.01 |
    | 9. Pressure Keg | Suds | 5370 | +72% (z 15.3) | 15709 | 30 | 0.01 | 1.19 |
    | 10. Glacier Turret | Suds | 7134 | +129% (z 26.0) | 26704 | 0 | 0.01 | 0.30 |
    | 10. Glacier Turret | Gravon | 8381 | +76% (z 22.2) | 27666 | 0 | 0.01 | 0.81 |
    | 11. Haymaker | Gravon | 9215 | +93% (z 27.2) | 33281 | 8 | 0.09 | 0.85 |
    | 12. Glass Comet | Gravon | 7968 | +67% (z 22.0) | 26093 | 0 | 0.05 | 0.85 |
    | 13. Momentum | Gravon | 8151 | +71% (z 22.4) | 27147 | 0 | 0.06 | 0.76 |
    | 14. Plague Chain | Gravon | 8276 | +73% (z 21.8) | 24836 | 0 | 0.08 | 1.04 |
    | 15. Cauterizer | Gravon | 8825 | +85% (z 24.6) | 31725 | 5 | 0.05 | 0.59 |
    | 16. Overkill | Gravon | 7498 | +57% (z 18.0) | 24164 | 0 | 0.03 | 0.84 |
    | 17. Core Loop | Suds / Gravon / Isaac / Zephyr | 5032 / 7332 / 4294 / 8221 | +62 / +54 / +193 / +38% | | | | 0.66 / 0.86 / 0.53 / 0.96 |
    | 18. Chimera | Suds / Gravon / Isaac / Zephyr | 6565 / 9152 / 6668 / 8721 | +111 / +92 / +354 / +46% | | | | 0.59 / 0.72 / 0.16 / 0.80 |

    For context, normal play (drops, random build) scores 3284 / 7206 / 1812
    / 6500. Builds there are rarely finished; only Gravon gets most of his.
  - **Overkill:** the "crit chance over 100% becomes crit damage" half could
    never pay out, because crit chance tops out at 45% (Sharpened 40% + Killer
    Instinct 5%). Now each Overkill stack also adds 10% crit chance
    (`OVERKILL_STACK_CRIT`), so stacking Sharpened is the way past 100%. The
    line (`OVERKILL_CRIT_LINE`, 100%) and ratio (`OVERKILL_CRIT_RATIO`, 1) are
    constants. The tooltip says both rules.
- **Pillars:**
  - **Creative Builds:** serves, with a warning. Every build beats its bare
    kit, but Chimera (wide, one genus per tree) is first or second on every
    hero: top for Isaac (+354%) and near the top for the rest (Gravon 9152 vs
    Haymaker 9215; Zephyr 8721 vs Hot Potato 8824; Suds 6565, second to
    Glacier Turret). That is a dominant-option risk.
  - **Comradery:** serves. Most builds cut crew downs a lot, Courier and
    Plague Doctor most of all (1.65 to 0.19 and 0.03).
  - **Clarity:** neutral. The Overkill tooltip is longer; it's flagged for the
    human copy pass (#85).
- **Why:**
  - **Courier on Isaac** is the one build that loses score to its bare kit
    (-17%). It still makes the crew far safer (crew downs 1.65 to 0.19), and
    Isaac heals less because there is less to heal. Winger score doesn't
    count prevented damage, so this is a scoring gap more than a weak build.
  - **Chimera's edge** probably comes from four tier-3 talents (one per tree)
    against a deep build's one tier-3 and one tier-4 for the same 17
    infusions, plus Hybrid Vigor counting four genera. Not changed here; it
    needs a design call: cap the wide path, or make depth pay more.
  - **Overkill:** three options were compared on Gravon. (a) Keep the 100%
    line and drop the dead half from the text. (b) Move the line to 40% with
    4x conversion, which is a hidden flat +20% crit damage while Sharpened.
    (c) Stacks add crit chance, so the 100% line becomes reachable. Results
    (score, 80 seeds): Overkill build 7498 / 7586 / 7633 (±125), all within
    noise; Haymaker 9215 in all three. (c) keeps the spec's fantasy ("stack
    Sharpened until every hit crits, then crits get bigger") and rewards
    combining Sharpened sources (Crown, Focused, Inspired), so it was chosen.
  - **Sim limit:** the CPU pilot never fully charges Gravon's Ravager's Edge,
    his only Sharpened. So in the sim Haymaker's Overkill never fires, and
    the Overkill build only gets Sharpened from its Crown. A human Gravon will
    see more of it; check it in a playtest.
- **Status:** Built, needs review (Chimera's lead and the Overkill rework).
- **Where:** `include/CpuBuilds.h`, `src/CpuBuilds.cpp` (`presetEndState`),
  `tests/arena_sim.cpp` (`--preset`, `--bare`, dmg out and score ±se
  columns), `include/TalentTuning.h`, `src/Infusions.cpp`,
  `src/ArenaData.cpp`, `assets/text/en.txt`, `tests/test_cpu_builds.cpp`,
  `tests/test_signature_talents.cpp`, `tools/text/review_sheet.py`,
  `docs/copy/REVIEW.md`.
## 2026-12-05: The next questions: Bruiser, Hex totem, Magnarok Burner (H4, #126)
- **Decision:** three more enemy questions join the mix (QuestionMix:
  archetype first, live cap, no repeats):
  - **Bruiser** (Defender, from round 2): 2400 health, 190 px/s (slower
    than any hero who walks away). A telegraphed haymaker (115 px cone,
    35° each side) that puts Wound 2, Weakened 1 and Vulnerable 1 on whoever
    it lands on. Someone who stands firm (a Defender, or Guard, Fortified
    or Berserk) takes 60% and only Wound 1. It fixates on whoever cannot
    stand firm: their threat does not count, so only a firm hero's threat
    (more than 120) or a taunt pulls it off. Shoves do not break its
    windup; stuns do. It never goes for the hull, even with a raid.
  - **Hex totem** (Winger, from round 1): carried in by a hexer, it plants
    itself once a hero (or the hull) is within 230 px, after a 0.9 s
    telegraph of its whole field (a stun or shove delays it). Then it
    never moves. It keeps one debuff (Slow ×2, Weakened ×2 or Wound up to
    3, picked as it arrives) on every hero within 210 px. A Winger's heal
    on anyone in the field burns it out; a purify there turns it into a
    20 s buff zone (the debuff's opposite); damage breaks it slowly (35%).
  - **Magnarok Burner** (Playmaker, from round 1): burns every hero within
    120 px (4 per 0.5 s, scaled like its claws). At the water's edge it is
    quenched for good: no fire, 75% speed, takes 175% damage.
- **Pillars:**
  - **Comradery:** serves. Each archetype now has two questions (the
    Playmaker three), and the Winger's two ask different things (free the
    prisoners; read the field and heal into it).
  - **Creative Builds:** serves. Purify (the Purifier talent, purify
    effects) now has an enemy to turn into a buff zone; Defender
    low-health builds get the Bruiser to stand in front of.
  - **Clarity:** serves on the mechanics (the hex field is drawn in its
    debuff's colour; the Burner's burn radius flickers; the totem's
    planting telegraphs its whole field). **Weakens on looks for now:**
    the Bruiser has no model and borrows the elite thug's body, tinted red.
  - **Strategic Crunch:** slightly weakens for now. The new questions are
    softer than the ones they share the rotation with, so crew downs fell
    and dead time rose about 2–3 points (table below).
- **Why:** the three questions #126 asks for, built on the
  `specs/enemy-roles.md` designs. Choices made:
  - The totem's "cleanse" is a **Winger's heal** in its field: kits have
    no common cleanse, but every Winger heals, so the Winger is the
    answer with today's kits.
  - The Bruiser **ignores the threat of heroes who cannot stand firm.**
    With a bonus on top of threat it simply fought whoever hit hardest,
    which asks nothing.
  - The Burner is filed as the Playmaker's (displacement to the shore is
    its best answer). Silenced was left out of the hex debuffs: a field
    that silences a whole crew is too much for a first pass.
- **Results** (ArenaSim, 80 seeds per crew, seeds 1, 101, 201, 301 × 20):

  | Crew | Wins | Crew downs | Dead time |
  | --- | --- | --- | --- |
  | Default, before → after | 80 → 78 / 80 | 1.60 → 1.19 | 25.3% → 27.5% |
  | Suds, Gravon, Stitches, Zephyr, before → after | 75 → 79 / 80 | 3.66 → 3.14 | 26.3% → 29.3% |

  Questions per match by archetype (default crew), before → after:
  Defender 3.3 → 4.1, Playmaker 3.6 → 3.7, Striker 4.2 → 4.0, Winger
  3.8 → 3.2.
  - **Hex totem passes the #91 test.** With the crew: about half are
    burnt out by a Winger's heal and heroes spend about 2 s each under its
    hex. With the Winger idle: none burnt out, about 13.5 s each.
  - **The Bruiser does not pass yet.** It lands 140–150 health per match
    and almost never downs anyone, with the Defender idle or not: the crew
    focuses it down in 30–40 s. Needs a human playtest; the sim's crew
    may simply be better at this than players.
  - **The Burner was never quenched in ArenaSim:** its default map
    (`arena.tmx`) has no terrain, so no water. The game's `planet.tmx` has
    a coast and lakes. The CPU heroes do not kite or shove it toward
    water either. Its fire did 80–95 health per match to the crew.
- **Art:** the Hex totem and the Burner (lit and quenched) use their own
  sheets, baked in #87; the hexer carrying the totem borrows the
  Channeler's body, tinted violet. The Bruiser borrows the elite thug's
  body, tinted red. The silhouette check cannot separate a borrowed
  sheet from its owner, so the Bruiser and the hexer are look-alikes of
  the Elite and the Channeler until they have models.
- **Status:** Built, needs review (placeholder Bruiser and hexer art)
- **Where:** `include/ArenaData.h` (Tuning: `BRUISER_*`, `HEX_*`,
  `BURNER_*`; `QUESTIONS`), `src/EnemySystem.cpp`, `src/AbilitySystem.cpp`,
  `src/Infusions.cpp`, `include/TerrainGrid.h` (water), `src/CrewPilot.cpp`,
  `src/ArenaView.cpp`, `src/ArenaClient.cpp`, `tests/test_h4_questions.cpp`

## 2026-12-02: Venoxarid Elite gets a hand-keyed overhand right, like the Grunt
- **Decision:** The Elite's `attack` is now data
  (`art/models/VenoxaridElite.anim.json`), keyed the same way as the Grunt's:
  wind-up on frame 4, strike on 5, follow-through on 6, guard on 0 and 8,
  frames 1-3 and 7 eased by the bake. A human posed the three keys in the
  pose editor against three Meshy reference models
  (`art/models/refs/ElitePunch1..3.glb`) made from one gpt-image-2 key-pose
  sheet. Timing is unchanged (9 frames at 16 fps), so the server telegraph and
  the client's 45% hold are untouched. Idle, run, hit and death are the old
  code-posed motion solved into controls. The Elite has finger joints now
  and closes its fists at the strike (grips copied from the Grunt).
  - **Shared code:** the thugs' data-driven logic moved to
    `tools/sprite_forge/actors/_venox_data.py`; the Grunt's baked keys hash
    the same before and after (`e09a9071d059`).
  - **Tooling:** `meshy.py image` (Meshy image-to-image) made the key-pose
    sheet. The three nano-banana sheets were rejected (duplicate panels, a
    jab, a drifting design); gpt-image-2 gave a consistent one.
- **Pillars:** Clarity serves: the Elite now has a readable telegraph (coil
  back, then a driven forward punch) that matches the Grunt's, so the same
  warning means the same thing across the Venoxarid line. Strategic Crunch:
  neutral, timing unchanged. Comradery and Creative Builds: neutral.
- **Why:** Next enemy closest to the Grunt without a hand-keyed attack. Kept
  the Grunt's timing and grips so the two read alike. Meshy cost: 114 credits
  (image sheets plus three 30-credit models).
  Checks: silhouette lineup (`silhouette.py --legacy`) still flags the Elite
  as a look-alike of the Grunt, the Juggernauts and others, as before; the
  idle shape is unchanged, so this is pre-existing and not made worse by
  this change (not re-scored per frame). Looked at the attack frames in four
  directions (`docs/prototype/elite_attack.gif`). **Not verified:** the
  fist axis is copied from the Grunt and the closed hands were not checked
  in close-up; the game does not build here, so it has not been seen in the
  game.
- **Status:** Built, needs review
- **Where:** `tools/sprite_forge/actors/venoxarid_elite.py`,
  `tools/sprite_forge/actors/_venox_data.py`,
  `art/models/VenoxaridElite.anim.json`, `art/models/refs/ElitePunch1..3.glb`,
  `assets/sprites/actors/VenoxaridElite.png`,
  `docs/prototype/elite_attack.gif`, `docs/prototype/elite_attack_slow.gif`

---

## 2026-12-02: Player-facing text moves to a string table (#85)
- **Decision:** every string a player reads on the main surfaces now lives in
  `assets/text/en.txt` (886 keys), not in the code. Covered: HUD (top bar,
  action bar, target plate, threat, prompts, camp panel, downed and end
  screens), banners and floating text, the suit screen and its tooltips, the
  pack view, menus (title, character select, main, settings, pause), crew
  cards, world labels, and every kit, core, infusion, part and talent
  name and description, plus genus, tree, grade, role and enemy names.
  - Format: `key = text`, one per line, with named placeholders
    (`{damage}`). Code names keys through `Text::Id` (`include/TextKeys.def`),
    so a typo fails to compile; table text is keyed by string and checked by
    `tests/test_text.cpp`, which also checks there are no unused keys and that
    every placeholder is filled.
  - Talent numbers now come from `include/TalentTuning.h`, which the rules in
    `src/Infusions.cpp` use too, so a talent tooltip cannot drift from what it
    does. The G5 signature talents' tuning moved there from
    `include/Infusions.h` (which now aliases it). Part and Crown text use the
    existing constants.
  - A translation is a new `assets/text/<locale>.txt` and `language=<locale>`
    in settings.ini; missing keys fall back to English. None is added.
  - Wording is unchanged, except three fixes where the text was wrong:
    Toxic Blade said enemies "gain Wound" (the code applies Poison); the Crown
    part said "(up to 5)" (Sharpened caps at 1); five kit strings used curly
    apostrophes that the default font draws as "?".
  - `docs/copy/REVIEW.md` lists every string with where it shows and 122
    flags (unclear, jargon, inconsistent names, too long, numbers not tied to
    the code) for the human copy pass. #85 stays open for that pass.
- **Pillars:** Clarity (one place to fix wording; numbers in tooltips match
  the rules). Neutral on the others: nothing looks or plays differently.
- **Why:** the user asked for a human touch on the wording and for the text
  to be in one place for translation and de-slopping, instead of an agent
  rewording it. A JSON file was considered; no JSON library is in vcpkg, and
  `key = text` is easier for a writer to edit.
- **Not yet extracted:** status effect names in `src/Effect.cpp` (chips,
  tooltips), ability key labels (LMB, Q...), the dev panels (training meter,
  effect lab), the prototype arena's compass labels, the legacy prototype UI
  in `src/UISystem.cpp` (inventory, objectives window, YOU DIED), hero names
  (also used as ids), and the numbers inside kit and genus-effect
  descriptions (written in the text; the review sheet flags each).
- **Status:** Built, needs review
- **Where:** `include/Text.h`, `src/Text.cpp`, `include/TextKeys.def`,
  `assets/text/en.txt`, `include/TalentTuning.h`, `tests/test_text.cpp`,
  `tools/text/review_sheet.py`, `docs/copy/REVIEW.md`

## 2026-12-02: The 16 signature talents, and CPU builds take them (G5, #127)
- **Decision:** every tree's tier 3 gets a third option that only one
  archetype sees (specs/infusion-builds.md, "Signature talents"), plus the
  Hybrid Vigor rework. Another archetype's signature is not drawn in the
  suit and cannot be slotted; yours wears a gold second ring and says
  "<Archetype> signature talent" in its tooltip.
  - **Playmaker:** Setup (grab, throw, pull or knock up: Vulnerable x3 for
    3 s), Crowd Shield (+1 Fortified per enemy you control within 300, up
    to 5), Gather (a thrown enemy strips the debuffs off what it touches
    for 0.6 s of flight; Doomed ones are copied, not taken), Lockdown (CC
    on enemies your core affects lasts 50% longer, Doomed meanwhile).
  - **Winger:** Conduit (heals hand the ally 1 stack of each buff you
    carry, never more than you hold), Purifier (heals turn the ally's
    heaviest debuff into its opposite buff, once a second per ally),
    Arrival (0.35 s after SHIFT, allies within 150 get Haste x2 and 5% max
    health), Lifeblood (the core heals each ally it touches 3% max health
    per effect it changed on them, up to 5; Stasis counts the buffs it
    freezes).
  - **Defender:** Retribution (damage Guard, shields and Fortified keep
    off is stored, up to 60, and dealt by your next hit), Lightning Rod
    (SHIFT: Marked and Fortified x2 for 3 s, enemies within 300 taunted),
    Anchor (after 1 s still, allies within 250 are Fortified and
    Unbounded), Bastion (1 Guard every 2 s up to 3, +1 cap per 25 max
    health above base).
  - **Striker:** Overkill (crit chance over 100% becomes crit damage;
    Sharpened re-applied while Sharpened adds 10% crit damage, up to 10,
    until it ends), Overclock (always Vulnerable x3 unless Fortified;
    Empowered counts 3 stacks past its cap; an enemy within 400 after 5 s
    with none Empowers you x2), Momentum (+1% damage per 1% move speed
    above base, up to 40%), Opportunist (killing an enemy carrying a
    crewmate's debuff takes 1 s off your core).
  - **Hybrid Vigor** also counts distinct buffs on you (up to 6).
  - **CPU builds** take the signature where the spec names it, in the deep
    tree or the shallow tree's tier 3; a two-archetype build falls back
    (a Playmaker Courier takes Tailwind, a Striker Glacier Turret skips
    Anchor). Retribution is in no build: the spec gives none to the
    Defender's Offense signature.
- **Pillars:** Creative Builds (each archetype now has four ways to bend a
  tree its own way, and the same item tree reads differently per hero);
  Comradery (most signatures pay off through the crew: Setup, Conduit,
  Arrival, Anchor, Lightning Rod, Opportunist); Clarity (the gold ring
  marks yours; other archetypes' nodes are hidden so the suit is not
  crowded). Trades against Clarity a little: tier 3 now shows three options
  instead of two, and Gather, Conduit and Purifier add more effect-verb
  flashes in fights.
- **Why:** #127 and the spec's order of work, item 5. Readings the table
  left open, each a first guess:
  - "Grab, throw, slam or knock up" is any displacement the Playmaker
    causes (the setup-credit hook) plus a grab.
  - Overkill: Sharpened is one stack and flat 40% crit today, so "crit
    over 100%" never fires yet, and "stacks past the cap" counts
    re-applications. It waits on the crit system in the spec.
  - Overclock's "each fight" is "an enemy within 400 after 5 s with none";
    any Fortified (not only your own Inversion) holds the Vulnerable off.
  - **Conflict with the spec:** build 3 (Gravity Well) lists Crowd Shield
    in its Genealogy tree, but the signature table puts it in Defense. As
    built it is the shallow Defense pick, and Genealogy tier 3 stays Shared
    Gift (noted in the spec).
  - ArenaSim (80 seeds, starts 1/101/201/301), before -> after:
    default crew wins 79 -> 80/80, crew downs 1.68 -> 1.60, dead time
    25.5% -> 25.3%; Suds/Gravon/Stitches/Zephyr wins 77 -> 75/80, downs
    3.61 -> 3.66, dead time 25.9% -> 26.3% (both within batch noise).
    Gravon's builds score 6.6k-8.1k (default crew; was 6.5k-7.9k), Haymaker
    still on top, no new runaway. Only Gravon reliably reaches tier 3 (the
    top scorer collects the drops); Isaac, Suds and Zephyr finish 10-40% of
    their builds, so most signatures barely show in the sim yet.
- **Status:** Built, needs review
- **Where:** `include/ArenaData.h` and `src/ArenaData.cpp` (Talent,
  SuitNode::archetype, nodeOpenTo, SuitSlots::archetype),
  `include/Infusions.h` and `src/Infusions.cpp` (tuning and behaviour),
  `src/AbilitySystem.cpp` (displace, heal, buff, crit and
  damage-prevented hooks), `src/ArenaHud.cpp`, `src/CpuBuilds.cpp`,
  `tests/test_signature_talents.cpp`, `tests/test_cpu_builds.cpp`,
  `tests/arena_sim.cpp` (score per build), `specs/infusion-builds.md`
## 2026-12-02: Enemy Wound rules are switchable; defaults unchanged until a human picks (H4, #126)
- **Decision:** every Wound an enemy applies now goes through one place
  (`EnemySystem::woundPlayer`) with three switches, all off by default so
  the game plays exactly as before:
  - **Refresh** (`ENEMY_WOUND_REFRESHES`, default on): off means a new enemy
    stack joins the Wound already there without resetting its 6 s timer, so
    enemy Wound "hurts more, never lasts longer".
  - **Caps** (`GRUNT_WOUND_CAP`, `BEHEMOTH_WOUND_CAP`,
    `OTHER_ENEMY_WOUND_CAP`, default 0 = none): that enemy's Wound stops
    adding stacks at this many on the target, like a pack Brute's 3.
  - **Scaling** (`ENEMY_WOUND_SCALES`, default off): enemy Wound stacks
    follow the global and question damage multipliers, fractions carried
    per enemy.
  Heroes' own Wound (Stitches, Suds) is never affected. ArenaSim compares
  them with `--wound-refresh 0|1`, `--wound-cap N`, `--wound-cap-all N`,
  `--wound-scale 0|1`.
- **Pillars:** Clarity is the aim: enemy Wound is about two thirds of the
  default crew's lost health and arrives as ticks, not hits. Crunch is the
  cost: every Wound cut removes pressure the game is already short of.
- **Why:** 80 seeds per row (20 each from seeds 1, 101, 201, 301). Default
  crew = Suds, Gravon, Isaac, Zephyr; Stitches crew = Suds, Gravon,
  Stitches, Zephyr. "<half" is seconds per hero below half health (target
  15-40 s, issue #126).

  | variant | crew | wins | downs | dead | enemy Wound share | hits | <half s (per hero) |
  |---|---|---|---|---|---|---|---|
  | today | default | 79/80 | 1.68 | 25.5% | 67% | 1070 | 14 / 13 / 7 / 7 |
  | today | Stitches | 77/80 | 3.61 | 25.9% | 31% | 1227 | 39 / 80 / 168 / 25 |
  | A: no refresh | default | 79/80 | 0.62 | 30.9% | 63% | 887 | 8 / 7 / 6 / 4 |
  | A | Stitches | 80/80 | 2.02 | 30.5% | 29% | 1096 | 34 / 69 / 119 / 24 |
  | B3: Grunt+Behemoth cap 3 | default | 80/80 | 0.71 | 30.5% | 60% | 995 | 4 / 10 / 5 / 6 |
  | B3 | Stitches | 80/80 | 1.71 | 30.0% | 24% | 1167 | 21 / 87 / 88 / 21 |
  | B5: cap 5 | default | 79/80 | 0.90 | 30.2% | 64% | 960 | 6 / 14 / 7 / 4 |
  | B5 | Stitches | 73/80 | 2.69 | 27.3% | 28% | 1259 | 34 / 75 / 123 / 23 |
  | cap 3, every enemy | default | 80/80 | 0.26 | 30.7% | 55% | 996 | 2 / 8 / 5 / 3 |
  | cap 3, every enemy | Stitches | 80/80 | 1.04 | 29.4% | 16% | 1096 | 18 / 88 / 91 / 15 |
  | C: scales | default | 79/80 | 2.46 | 25.4% | 71% | 1078 | 18 / 14 / 8 / 8 |
  | C | Stitches | 76/80 | 4.30 | 26.6% | 33% | 1233 | 44 / 72 / 174 / 28 |
  | A+B3 | default | 80/80 | 0.30 | 31.4% | 57% | 902 | 4 / 4 / 3 / 3 |
  | A+B3 | Stitches | 80/80 | 1.73 | 30.5% | 20% | 1165 | 23 / 56 / 95 / 19 |
  | A+B5 | default | 79/80 | 0.53 | 31.1% | 61% | 898 | 6 / 7 / 7 / 3 |
  | A+B5 | Stitches | 80/80 | 1.65 | 30.5% | 23% | 1091 | 29 / 67 / 113 / 24 |
  | A+B3+C | default | 79/80 | 0.69 | 31.2% | 60% | 970 | 6 / 6 / 5 / 5 |
  | A+B3+C | Stitches | 79/80 | 1.79 | 30.5% | 22% | 1156 | 20 / 53 / 91 / 16 |
  | A+B3, questions x2.0 | default | 80/80 | 0.56 | 31.4% | 53% | 1162 | 6 / 4 / 6 / 4 |
  | A+B3, questions x2.0 | Stitches | 79/80 | 1.89 | 29.9% | 20% | 1329 | 25 / 53 / 90 / 22 |
  | A+B3, questions x2.5 | default | 79/80 | 0.53 | 31.1% | 50% | 1249 | 5 / 6 / 7 / 4 |
  | A+B3, questions x2.5 | Stitches | 77/80 | 2.00 | 30.6% | 20% | 1508 | 29 / 56 / 97 / 24 |
  | A+B3, all hits x1.5 | default | 77/80 | 0.65 | 31.0% | 48% | 1426 | 6 / 10 / 7 / 4 |
  | A+B3, all hits x1.5 | Stitches | 78/80 | 2.59 | 27.6% | 19% | 1876 | 31 / 72 / 132 / 22 |
  | **A+B3, all hits x2.0** | default | 77/80 | 1.15 | 30.9% | 43% | 1843 | 10 / 15 / 10 / 6 |
  | **A+B3, all hits x2.0** | Stitches | 73/80 | 3.70 | 28.3% | 17% | 2324 | 39 / 94 / 159 / 31 |

  Healing off (the #126 test "switching healing off doubles downs"): today
  1.68 to 5.94 downs (default) and 3.61 to 8.81 (Stitches); A+B3 with all
  hits x2.0: 1.15 to 6.97. Both pass.

  What it shows:
  - Every Wound cut (A, B, caps) lowers pressure a lot: downs fall from 1.68
    to 0.3-0.9 and time below half health drops further under the 15-40 s
    target. Dead time rises about 5 points because fights end sooner.
  - Raising question-enemy damage (the direction a human chose for #167)
    cannot buy that pressure back: question hits are too small a share
    (x2.0 or x2.5 adds about 0.25 downs).
  - Only raising every enemy's hit damage moves the pressure from Wound
    ticks to readable hits while keeping it: A+B3 with all hits x2.0 keeps
    wins at 96% / 91%, cuts the Wound share from 67% to 43%, and gets the
    nearest to the #126 targets. But that is the global raise a human ruled
    out for #167, so it is not shipped.
  - Scaling (C) on its own adds pressure through Wound, the opposite of the
    Clarity aim.
  - Stitches' own Wound (about 4.6-6.9k per run, his 90-170 s below half
    health) is out of scope here and untouched.
  So the defaults stay as today. **A human should choose** between (1) no
  change, (2) A+B3 alone (clearer and much easier), or (3) A+B3 with every
  enemy's hits x2.0 (clearer, same pressure, reverses the "questions only"
  call). Readability: the HUD already shows Wound as an icon with its stack
  count and clock, on yourself and over crewmates, so nothing new was built.
- **Status:** Accepted (requested by a human): merged with every switch
  off (option 1). Revisit after a playtest shows whether enemy Wound feels
  unfair or unreadable.
- **Where:** `include/ArenaData.h` (Tuning: `ENEMY_WOUND_*`, `*_WOUND_CAP`),
  `include/EnemySystem.h`, `src/EnemySystem.cpp` (`woundPlayer`),
  `include/EffectManager.h`, `src/EffectManager.cpp`, `include/AbilitySystem.h`,
  `src/AbilitySystem.cpp` (`refresh` flag), `tests/arena_sim.cpp`,
  `tests/test_enemy_wound.cpp`

## 2026-12-02: Volgore's chain is drawn, and his landings send a molten line
- **Decision:** two visual changes from the second playtest:
  - **Blood Price and Chain Sweep throw the real chain.** The hook head
    rides the tip of the swing and the gap back to his fist fills with
    alternating links, drawn from a new sheet (`VolgoreChain`, baked from
    the same hook and link models he carries, scaled up about 2.2-2.6x so
    they read at game size). Only the newest swing of each Volgore draws a
    chain, so trails do not stack.
  - **Reaver's Cleave lands with a molten, bloody shockwave in a straight
    strip** in front of him, the way he leapt (about 100 wide, out to his
    Reach plus 60): scorched ground, cracks, a glowing front and flung
    drops. Its hits now come from that strip, in order along it, instead of
    a circle. Take the Pain lands with a shorter strip, for looks only.
- **Pillars:** Clarity (the chain shows exactly where Q and W reach; the
  strip telegraphs where E hits before the holds land, and its shape
  matches its hit area). Creative Builds / Strategic Crunch: a line instead
  of a circle makes the leap's direction a choice, at the cost of fewer
  enemies hit when surrounded.
- **Why:** the user's notes ("animate the hook head at the tip ... with
  links between his hand and it"; "the shockwave should be like a
  rectangular line in front of him"). The user has seen both in game.
- **Status:** Built, needs review
- **Where:** `src/ArenaView.cpp` (`drawThrownChain`,
  `drawMoltenShockwave`), `src/AbilitySystem.cpp` (`fxShockwave`, chain
  flag on `fxSlash`), `src/CharacterKits.cpp` (VolgoreKit E and Take the
  Pain), `tools/sprite_forge/actors/volgore_chain.py`,
  `assets/sprites/actors/VolgoreChain.png`

## 2026-12-02: Volgore feel pass: Fury bar, fixed auto, real shield, travelling hits, a leaping E
- **Decision:** from a training-room playtest:
  - **Fury** is a bar under his health frame (tick at 40 for Reaver's
    Cleave), no longer a counter above the ultimate. His auto builds 5 Fury
    per hit.
  - **Shields** (everyone's, not just his) are drawn inside the health bar
    as white cross-hatched bonus health after the health; the bar's scale
    grows when health plus shield would overflow. Scar Tissue was working
    but tiny (20 at full health against the tank dummy's 22-damage swing,
    gone after one hit, for 4 s): it is now 15% of max health plus 70% of
    missing health, for 6 s. Health costs (Blood Price, Open the Veins)
    still come straight out of health.
  - **Chain Lash** hits only its target, from a fixed 110 range: Reach no
    longer grows the auto, only Q, W, D and the chain abilities.
  - **Blood Price, Chain Sweep and the Reaver's shockwave travel**, as
    Gravon's slash does: they meet enemies in turn and hold on each
    (hitstop from the hit's damage, divided by Haste and now by his
    passive's attack speed, so he snaps faster as he bleeds; the passive's
    extra damage does not lengthen the hold). The auto and Gore never hold.
    While Q or W plays out he moves at half speed and cannot press another
    button.
  - **Reaver's Cleave** becomes a leap: 5% heal on the press, a leap onto
    his target, a shockwave out to his Reach healing 2-6% max health (by
    Fury) per enemy hit. It needs a target within twice his Reach.
  - Animation: the W, Q and leap clips were baked 2-4x faster than the
    Mixamo takes; they are re-windowed to about real speed (Chain Sweep is
    now the spin itself, 1.4 s). Gore keeps its fast throw.
- **Pillars:** Clarity (Fury and shields readable at a glance, every
  ability hit lands with weight, the sweep reads as a spin instead of a
  burst); Strategic Crunch (auto-kiting at max range while Q/W/D reach past
  it is a positioning choice; the leap trades Fury for a gap close and
  heal); Creative Builds (Haste and his passive both shorten holds, so
  speed builds feel faster). Trade-off against Strategic Crunch: holds and
  the half-speed swing make Q and W commit him for longer (about 0.4 s and
  0.9 s plus holds), and the leap adds a target requirement to his spender.
  The hatched-shield look changes every hero's bars, not only his.
- **Why:** the user's playtest notes. The leap's ability name stays
  "Reaver's Cleave" for now (icon unchanged); rename if it should read as a
  leap.
- **Status:** Built, needs review
- **Where:** `src/CharacterKits.cpp` (VolgoreKit), `src/AbilitySystem.cpp`
  (`DamageFlag::NoHitStop`, `Kit::hitStopSpeed`), `src/ArenaData.cpp`
  (`volgoreReach`, tooltips), `include/ArenaDraw.h` (`healthBar`,
  `shieldHatch`), `src/ArenaHud.cpp`, `src/ArenaCrewHud.cpp`,
  `src/ArenaView.cpp`, `tools/sprite_forge/actors/volgore.py`,
  `tests/test_threat.cpp` (testVolgoreFeel), `docs/design/VOLGORE_KIT.md`

## 2026-12-02: Volgore baked with off-the-shelf Mixamo animation (trial)
- **Decision:** to see the kit with library motion, every Volgore clip
  (idle, run, hit, death and all 13 kit clips) is baked from Mixamo
  animations retargeted onto his skeleton by `tools/sprite_forge/mixamo.py`
  (`VOLGORE_MOCAP=1 build.py volgore`). Mostly the Mutant/Creature set
  (idle, run, death, swipe, punch, roar, flex, jump attack) plus generic
  combat moves (360 attack, downward and horizontal attacks, throw, rope
  pull, block react, stab, gut hit) and the Standing Taunt Battlecry for
  the Howl. Long takes are cut to the stretch where the body moves most;
  every clip is kept in place sideways (the game moves him). The
  hand-built set is unchanged in code and rebuilds without the switch.
- **Pillars:** Clarity: the big swings, the run and the death read
  clearly. Trades against the art direction's "expressive, exaggerated"
  motion and his kit's specific gestures (Blood Price and Open the Veins
  read as a generic punch and stab), and the Mutant idle drops the planted
  stance from the human's reference.
- **Status:** Built, needs review (a trial the human asked for)
- **Where:** `art/models/mocap/Volgore_*.json`, `actors/volgore.py`
  (`MOCAP_KIT`), `assets/sprites/actors/Volgore.png`

## 2026-12-01: Volgore's sprite: hook and chain, a jaw, a planted stance, one animation per button
- **Decision:** Volgore's in-game sprite is rebuilt for the twelve-button kit.
  - **Weapon:** a meat hook (`art/models/VolgoreHook.glb`) on a chain of
    five links (`VolgoreChainLink.glb`, one link repeated) in his right
    fist. Both were made by the human on Meshy and cut down locally with
    `shrink.py` (no credits spent). The chain hangs plumb from the fist
    whatever the arm does and swings on springs, so the hook trails,
    overshoots and settles.
  - **Jaw:** the forge's skinning gains an opt-in `jaw` joint
    (`skin.py`, `jaw_weights`), because his model was sculpted mid-roar.
    His resting face is shut (-38 deg); breathing parts it to gritted teeth;
    roars open it.
  - **Idle:** reposed from the human's isometric pose reference: a
    fighter's stance with the left foot forward, the right back under him
    and turned out, knees over toes, the chest up, both fists closed, the
    hook by his ankle. The feet are placed on the floor and the rig solves
    the legs, so they stay planted while his weight rocks between them.
    The idle is motion data (`art/models/Volgore.anim.json` once saved
    from the pose editor; the starting point is in `volgore.py`).
  - **Abilities:** one clip per button (`kit_clips` in
    `tools/sprite_forge/actors/volgore.py`), mapped in
    `ArenaView::actionClip`: lash (auto), blood_price (Q), sweep (W, a
    full spin), cleave (E), into_red (R), gore (D), hook_throw (F), drag
    (Shift+Q), scar (Shift+W), grit (Shift+E), howl (Shift+R), leap
    (Shift+D), veins (Shift+F). Each starts and ends in the idle stance,
    with a wind-up, a snap into the strike, a held impact and recovery;
    the hips lead. The old four-button clips are gone; run, hit and death
    are kept until redone.
- **Pillars:** Clarity (Recognition): each button reads as its own move
  at a glance, the tank's big tells (Grit's brace, the Howl, Into the Red)
  are unmistakable, and the hook is his signature shape. Strategic Crunch:
  attacks are 0.5-1 s so they never hold the game up past the global
  cooldown.
- **Not yet:** the chain past his fist on Chain Lash, Sweep, Hook and Drag
  (drawn by the game at his Reach) is not built; the run, hit and death
  are the old poses; the "in the red" death-save state has no pose; the
  keys were authored in code by Claude, not posed by the human, and want
  an artist's pass in the pose editor.
- **Status:** Built, needs review
- **Where:** `tools/sprite_forge/actors/volgore.py`, `tools/sprite_forge/skin.py`,
  `src/ArenaView.cpp` (`actionClip`), `art/models/Volgore*`

## 2026-12-01: Training mode: one hero against training dummies
- **Decision:** `--training` (with `--embedded`) puts you alone by the ship,
  with no crew bots, no clock and no raids, against training dummies 420 px
  east of the ship: one lone dummy (single-target rotation), a clump of
  five (area damage, cleaves, grips), and a tank dummy apart from them that
  swings like a pack Brute, Crushing Blows and Wound included (for a tank
  who plays low, and for a healer to heal through). Dummies have 100,000
  health and never die: they go back to full under 10% or after 5 s without
  a hit, and walk home when pulled or knocked away. You get back up 3 s
  after going down, at full health with cooldowns ready. A meter, top
  right, shows your damage, DPS, healing, HPS and fight length; a fight
  ends after 5 s with nothing dealt.
- **Pillars:** Clarity (Recognition): a place to learn a kit and its
  rotation before a real pull, and to see in numbers what a choice is
  worth. Creative Builds: lets a player measure one build against another.
  It is a practice room, not a mode to play for its own sake; it shows
  numbers only to you, so it does not work against Comradery.
- **The room (a human's call):** training loads `assets/maps/training.tmx`
  unless `--map` names another: 48 x 48 tiles of one plain ground tile and
  nothing else. In training the client also hides the wreck, the ship's
  ring, fog, distant scenery, the round bar, the scoreboard and the
  minimap, and the crash intro is skipped. You spawn in the middle.
- **The dummies (a human's call):** a placeholder drawn in code: a post,
  a canvas sack with a painted target and a head; the tank dummy is
  iron-grey with a red band, glows red with "CRUSH!" through a Crushing
  Blow's wind-up. They sway and flash when hit. Named "Training Dummy" and
  "Tank Dummy" on the target frames. The server sends which enemy is a
  dummy in a new byte on the enemy state (39 bytes, was 38).
  **Conflict with ART_DIRECTION.md**, which wants bodies from concept art
  through the model pipeline, not code: this is chosen as a stand-in, to
  replace with real dummy art. Kept dull (dark canvas) so the hero stays
  the brightest thing on screen.
- **Not yet:** no allies to heal (a healer heals themself under the tank
  dummy); no per-ability breakdown; no in-game way to choose training or
  switch hero (relaunch).
- **Status:** Built, needs review
- **Where:** `MatchDirector::updateTraining`,
  `EnemySystem::spawnTrainingDummies` / `updateTrainingDummy`,
  `ArenaClient::Meter`, `ArenaView::drawTrainingMeter` /
  `drawTrainingDummy`, `assets/maps/training.tmx`

## 2026-12-01: Enemies cannot stand inside heroes; numbers and status words are personal
- **Decision:** (1) **Body blocking.** After each move, a ground enemy is
  pushed out of any hero it overlaps (enemy radius + hero radius), so a pack
  rings the tank instead of stacking inside him. Exempt: the Behemoth (its
  own blocking rules), a Diver (it rides its victim), the boss, prisoners,
  airborne and Grappled enemies. Heroes are not blocked by enemies, and
  heroes still overlap each other. (2) **Personal combat text.** You see
  only damage you deal and healing you do, never your allies' and never
  damage you take (your health bar shows that). The numbers are a
  three-line ticker beside your hero: the newest slides up from below into
  the centre, the one before moves to a dimmer top line, the oldest fades
  off the top. Every hit and every tick is its own line. Status words
  ("Stunned") show only to whoever applied them and whoever has them.
- **Pillars:** Clarity: the human's playtest found a dog pile where you
  could not tell who was where, and every ally's numbers drowned your own.
  **Trade-off with Strategic Crunch:** with blocking on, the ArenaSim pack
  trial clears about 6 s slower (seed 4: 25.9 s vs 19.7 s; seed 7: 23.3 s
  vs 17.4 s), because a spread-out pack takes fewer AoE hits. On seed 4 the
  brutes spent 36% of their time on Volgore (65% without blocking); seed 7
  held at 67%. Gathering (Chain Drag, Chain Sweep) now matters more, which
  suits the Playmaker and Defender jobs, but the slower clear and the weaker
  tank hold need a playtest.
- **Status:** Built, needs review (the three-line ticker and dropping
  incoming numbers were the human's calls)
- **Where:** `EnemySystem::blockOnHeroes` (`src/EnemySystem.cpp`),
  `src/ArenaClient.cpp` (FloatText lanes), `src/ArenaView.cpp` (ticker),
  `AbilitySystem::fxEffectText`

## 2026-12-01: Volgore becomes a twelve-button, Fellowship-style tank
- **Decision:** After a human's playtest ("my rotation was always on
  cooldown, I never went low; the grip was useless") and a look at
  Fellowship (a Mythic+-style game), Volgore is rebuilt with twelve
  abilities on Q W E R D F and Shift with each (docs/design/VOLGORE_KIT.md):
  Blood Price is a global-cooldown-only builder that costs 8% health, Reaver's
  Cleave a global-cooldown-only spender, Gore a bleed that feeds Fury, Chain
  Hook (F) his snap-back, plus Chain Drag, Scar Tissue (2 charges), Grit
  Your Teeth, Berserker's Howl (silences casters, who then walk in), Take
  the Pain (leap to an ally, take their hits) and Open the Veins (go low on
  purpose; resets Chain Sweep and Gore). Spells shorten each other's
  cooldowns. Names, tooltips and icons are the human's. The HUD shows two
  rows of icon tiles that mirror the keys (the Shift row dims until Shift is
  held). Enemy casters now obey Silence (no casts; they walk in). A Hexer's
  volley tell shrank from 650 px to 90 px (it only tinted the screen).
  Flash and the infusion core have no key for twelve-slot kits for now. F
  still also interacts with objectives. **Compact HUD** for twelve-slot
  heroes, laid out after a human's Fellowship screenshot: everything gathered
  round the hero (your frame and cast strip left, the target with its
  effects, target-of-target and cast right, your effects as large icons left
  of you, the crew's health in a row above a tight two-row bar of 30 px
  icons, the ultimate big on the bar's left with Fury, the passive on its
  right, a clock sweep for the global cooldown). Prompts move under the
  round panel. Target names drop the genus prefix. **Overheads
  decluttered** (a human's call): effect icons no longer show over heads at
  all (the target frame, party row and your own effect icons carry them);
  nameplates (health bars and names) are a saved setting, off by default, Z
  toggles them (Settings, Display); your selected target always keeps its
  bar. Casts, telegraphs, damage numbers and crew alerts always show.
- **Pillars:** Crunch serves (always something to press, and it costs
  health). Comradery serves (Take the Pain; the Howl and Chain Drag keep the
  pack off the crew). Clarity is mixed: icons and two rows read well, but
  fourteen buttons is WoW density on a League screen, the dogpile remains,
  and there is no global-cooldown sweep on the bar yet. Creative Builds
  neutral (Gore uses Wound, so Wound interactions apply).
- **Why:** Fellowship's tanks have 12 abilities, several builders that feed
  each other's cooldowns, and two or three mitigation buttons on different
  timers; Volgore had one of each. Sim (6-8 pulls, bots): clears in 20-23 s,
  brutes on Volgore 57-65% of the time (up from about 40-50%), about 14
  global-cooldown casts a pull. The bot Winger still keeps him near full.
- **Status:** Built, needs review
- **Where:** `ArenaData.cpp` (kit, `slotsFromButtons`), `CharacterKits.cpp`
  (`VolgoreKit`), `ArenaHud.cpp` (two-row bar, icons), `EnemySystem.cpp`
  (Silence), `CrewPilot.cpp`, `assets/ui/abilities/`

## 2026-11-30: Mythic+ spike: roles, a nine-button layout, Volgore redesign
- **Decision:** A spike (docs/design/MPLUS_SPIKE.md) toward WoW Mythic+
  pack fights with League-like heroes, crew Volgore / Isaac / Mina / Zephyr.
  Controls become QWE (rotation), Shift+QWE (role reactions: same place for
  every hero of a role), R (ultimate), D (a flash for everyone), F (infusion
  core), with a global cooldown and cast times. Built so far: a test pack
  (Brutes with Crushing Blows, Hexers with hard-cast volleys, Miasma),
  Shift+F9 pack trial, `ArenaSim --pack`; role rules Defender plate (melee
  x0.5), Defender threat x4, Striker opening (+50% on helpless enemies);
  Zephyr's Q is Stolen Breath (an Interrupt) in place of Gale's Embrace;
  Isaac's Flash of Sanctity purifies. Proposed: Defender presence (area
  threat) and the Volgore kit in the spike doc.
- **Pillars:** Comradery serves (each role has a job the others need).
  Strategic Crunch serves (interrupts, Brace timing and Rage are choices
  under a clock). Clarity: the hard cast's framed bar and "CRUSH!" serve;
  nine buttons weaken it. **Conflicts, accepted by a human for the spike:**
  controller and couch co-op are not supported by the new layout; D gives
  every role a flash, against "Defender: no mobility" (ARCHETYPES.md);
  heroes are redesigned one at a time rather than kept within four slots.
  Zephyr's Gale's Embrace is gone for now (its fling scattered the pack).
- **Why:** with today's enemy damage anyone could tank, the Winger had
  little crew-wide damage to answer, and interrupting was a side effect of
  any control. The sim showed the old Volgore only holds what he hits.
- **Volgore (built, same day):** redesigned with a human, fantasy first:
  pain into fury, a hook on a chain. Missing health raises his damage,
  attack speed and Reach (110 to 250 px; one radius for his auto-attack,
  sweep, hook and grip, shown as a bubbling ring). Fury from Blood Price (Q,
  costs health) spent by Reaver's Cleave (E, heals a share of missing
  health); Chain Sweep (W) holds by threat, no taunt (a departure from
  "every Defender has a taunt", 2026-11-29); Chain Hook, Scar Tissue and
  Hooked on Shift; R, Into the Red: x4 passive and lifesteal for 6 s, or,
  while ready, a death save where pain fills a red bar. Engine: ten slots,
  keys mapped per kit on the server, a 600 ms global cooldown, Flash on D
  for everyone. Bot crews wait for the Defender to pull a Mythic+ pack.
- **Status:** Built, needs review (Volgore, the engine layer, the pack and
  role rules); Proposed (the other three spike heroes' redesigns, Defender
  presence)
- **Where:** docs/design/MPLUS_SPIKE.md, `EnemySystem.cpp` (pack),
  `AbilitySystem.cpp` (role rules), `CharacterKits.cpp` (Zephyr, Isaac),
  `CrewPilot.cpp`, `tests/arena_sim.cpp` (`--pack`), `ArenaData.cpp`
  (`slotsFromButtons`, Volgore), `ArenaHud.cpp`, `ArenaView.cpp` (Reach
  ring), `tests/test_threat.cpp`
---

## 2026-11-30: Venoxarid Grunt's overhand right keyed by hand, with closed fists
- **Decision:** The Grunt's `attack` is now keyed as data
  (`art/models/VenoxaridGrunt.anim.json`), like Kade's and El Presidente's.
  A human posed three keys in the pose editor against three Meshy reference
  models made from ChatGPT key-pose images: wind-up (frame 4), strike
  (frame 5), follow-through (frame 6). Frames 1-3 and 7 are the in-betweens;
  0 and 8 are his guard. Timing is unchanged (9 frames at 16 fps). The
  client holds frames 0-4 (45% of the clip) for the server's telegraph and
  plays 4-8 as the strike, so the wind-up sits on frame 4 on purpose.
  His idle, run, hit and death are the old code-posed motion, solved into
  controls (no change in look except the hands, below).
  - **Hands:** the Grunt now has finger joints (`hands=True`). Every
    control carries a grip: a loose half-curl (0.3) by default, both fists
    (1.0) at the strike, the right fist closed and the left half-closed
    (0.5) at the wind-up. The clip's overlap lags the fingers about a frame
    and a half behind the arm, so the back hand finishes closing on
    frame 6; kept, it is the "fist arrives last" feel. The fist axis for
    this model is (-1, -1, 0) for the left hand, mirrored for the right
    (opposite axes hook the fingers out like claws).
  - The wind-up's chest saved as -700 degrees pitch; wrapped to 20 (same
    rotation) so the in-betweens do not spin the torso.
  - **Not changed:** the Elite still plays the code-posed clips, so for now
    the Elite and the Grunt wind up differently.
- **Pillars:** Clarity serves: a deeper coil on the telegraph frame (right
  fist cocked behind the head, torso turned away) and a fully extended arm
  with a closed fist at the hit make "this is the attack and this is where
  it lands" readable at about 100 px tall. Strategic Crunch: neutral, the
  telegraph and strike timing are unchanged. Comradery and Creative Builds:
  neutral.
- **Why:** Asked for by the human, following the team's animation process
  (key-pose images, Meshy poses, pose editor, hands last). Kept the clip
  length so the server telegraph and the client's 45% hold do not move.
  Checks: silhouette lineup (`silhouette.py --legacy`) flags the Grunt as a
  look-alike of Kade, Fagan, Jeff and others both before and after; the
  scores are unchanged because the idle shape is unchanged (a pre-existing
  flag, not new). Looked at the baked sheet at game size and at close-ups
  of the fists. **Not seen in the game:** the game does not build on this
  machine (SDL2_image, SDL2_mixer, glad, glm, imgui and tmxlite from vcpkg
  are missing), so the clip is verified in sprite previews only. The sheet
  keeps the same layout (manifest unchanged, 2992 x 2808).
- **Status:** Built, needs review
- **Where:** `tools/sprite_forge/actors/venoxarid_grunt.py`,
  `art/models/VenoxaridGrunt.anim.json`, `art/models/refs/GruntPunch1..3.glb`
  (Meshy tasks d171954c, c23dd0c4, 9fd5f5c4, shrunk with `shrink.py`),
  `assets/sprites/actors/VenoxaridGrunt.png`,
  `docs/prototype/grunt_attack_before_after.png`,
  `docs/prototype/grunt_attack.gif` (the clip played out, four directions)

---
## 2026-11-30: Question enemies hit 1.5x harder (H4, #126)
- **Decision:** The five enemy questions (Behemoth, Channeler, Juggernaut,
  Diver, Warden) deal **1.5x** damage (`Tuning::QUESTION_DAMAGE_MULT`),
  including the Diver's fixed pounce and maul. Camp trash and prowlers are
  unchanged, and there is no global damage increase. ArenaSim gets
  `--question-damage x` (and keeps `--enemy-damage x` for a global
  comparison), a total ship damage line, and crew damage split into
  "from questions" and "from other enemies".
- **Pillars:** Clarity: the extra danger sits on the enemies that
  telegraph it, so a hurt hero can tell what hurt them. Crunch: answering
  the question matters more, and walking between camps does not get
  harsher. Comradery: a Defender holding the Behemoth off the ship now
  matters more, because its ship hits scale too. Creative Builds: neutral.
- **Why:** The user chose the question-only direction ("question enemies
  sounds right") and asked for a comparison in the sim first. Default crew
  (Suds, Gravon, Isaac, Zephyr), 80 seeds (20 each from seeds 1, 101, 201
  and 301):

  | config | wins | dead time | crew downs/run | ship dmg/run | crew dmg from questions | from other enemies |
  |---|---|---|---|---|---|---|
  | baseline | 79/80 | 32.2% | 2.21 | 114 | 465 | 440 |
  | questions x1.25 | 79/80 | 32.4% | 2.21 | 100 | 575 | 448 |
  | **questions x1.5** | 78/80 | 33.1% | 1.89 | 94 | 613 | 456 |
  | questions x1.75 | 79/80 | 32.8% | 2.10 | 116 | 754 | 438 |
  | questions x2.0 | 77/80 | 32.5% | 2.26 | 119 | 824 | 417 |
  | global x1.15 | 80/80 | 33.4% | 2.14 | 124 | 468 | 437 |
  | global x1.25 | 76/80 | 33.6% | 1.84 | 142 | 490 | 474 |

  Crew of Suds, Gravon, Stitches and Zephyr, same seeds:

  | config | wins | crew downs/run | ship dmg/run | crew dmg from questions | from other enemies |
  |---|---|---|---|---|---|
  | baseline | 79/80 | 2.46 | 110 | 472 | 604 |
  | questions x1.5 | 75/80 | 3.05 | 213 | 690 | 618 |
  | global x1.15 | 77/80 | 3.19 | 132 | 625 | 875 |

  With the default crew, downs barely move at any setting; batch noise
  (about 0.3 downs) is bigger than the effect. The Stitches crew, which
  has no dedicated healer, feels it: x1.5 on questions costs 4 wins and
  adds 0.6 downs, but global x1.15 costs about as much and spreads the
  hurt onto camp trash. x1.5 was the largest question-only value tested
  on both crews (x1.75 and x2.0 on the default crew only) that keeps wins
  at 90% or above and downs well under double. Raising damage everywhere
  was rejected: it costs as much and lands on enemies with no telegraph
  (Clarity).
  **Finding (not yet broken down):** only about 900 of the ~4,100 HP the
  default crew loses per match is credited to a living enemy's hit. The
  rest (likely damage-over-time effects, shots landing after their
  shooter died, and the heroes' own health costs) is outside both
  multipliers. That is probably why damage multipliers move pressure so
  little here;
  more pressure from damage would have to come from those sources or from
  the planned Bruiser, hex totem and Burner.
- **Status:** Accepted (requested by a human) for the question-only
  direction; **the 1.5x value needs review** in play.
- **Where:** `include/ArenaData.h` (`QUESTION_DAMAGE_MULT`),
  `include/EnemySystem.h`, `src/EnemySystem.cpp`
  (`setQuestionDamageMultiplier`, the Diver's pounce and maul),
  `include/AbilitySystem.h`, `src/AbilitySystem.cpp` (crew damage by enemy
  kind, a sim tally), `tests/arena_sim.cpp`, `tests/test_diver.cpp`.
## 2026-11-30: The Behemoth joins stray and prowler packs (F6 follow-up)
- **Decision:** The Behemoth, the Defender's only question, is no longer
  raid-only. From round 2 it may join stray packs (dawn ambush, repair
  noise) like the other questions, and a prowler pack in rounds 2-3 brings
  it with chance **0.3** (`Tuning::PROWLER_BEHEMOTH_CHANCE`). Still not in
  round 1, and never in the boss fight (`QuestionDef::marchesOnShip`). The
  live cap and the no-repeat rule apply. It still only ever marches on the
  ship, now sometimes from out in the field.
- **Pillars:** Comradery serves; Crunch serves. Measured on its own
  (before "Question enemies hit 1.5x harder"), default crew, 80 seeds (20
  at each of 1/101/201/301): Behemoths a match 2.30 to 3.18, Playmaker
  4.30 to 4.15, Striker 3.65 to 3.88, Winger 3.45 to 3.35, so the Defender
  goes from clearly last to level; but wins 79/80 to 76/80 and Behemoth
  hull damage 29 to 42. Measured again on top of the 1.5x question damage
  (and the kits merge), 80 seeds each, prowler Behemoth chance 0.3 / 0.15
  / 0 (stray packs only):
  - Default crew: wins 79 / 78 / 77 of 80, downs 1.68 / 1.69 / 1.65,
    dead time 25.5 / 26.3 / 28.1%, ship damage 136 / 138 / 128 a run,
    Behemoths 3.27 / 2.88 / 2.35 a match.
  - Suds, Gravon, Stitches, Zephyr: wins 77 / 77 / 76 of 80, downs
    3.61 / 3.35 / 3.50, dead time 25.9 / 26.6 / 28.2%, ship damage
    174 / 170 / 171, Behemoths 3.12 / 2.73 / 2.23.
  Combined, 0.3 costs no wins against 0 and holds well above 90% on both
  crews, so 0.3 stays. Prowler Behemoths cut dead time about 2.5 points
  too. Clarity neutral: same banner ("Defenders: stand firm in its path"),
  and a long, readable walk in. Creative Builds neutral.
- **Why:** A human asked to let the Behemoth join packs. Stray packs alone
  moved nothing (2.30 to 2.33): in live rounds almost every stray is a dawn
  ambush (4 in 20 matches); most stray packs come in the boss fight, where
  the ship cannot be attacked and a Behemoth stood still all finale. So it
  is kept out of the boss fight, and prowlers (the only frequent stray in
  live rounds) may bring it. That goes against the #165 rule "prowlers
  bring no questions"; it is narrow: the Behemoth only, never in round 1.
  ArenaSim's "with raids"
  count is not a raid count for the Behemoth (it reads `targetShip`, always
  set for it).
- **Status:** Accepted (requested by a human; the prowler exception OK'd
  provided the combined numbers held, which they do at 0.3).
- **Where:** `include/ArenaData.h`, `include/QuestionMix.h`,
  `include/MatchDirector.h`, `src/MatchDirector.cpp`,
  `tests/test_question_mix.cpp`, `tests/test_points_of_interest.cpp`,
  `tests/arena_sim.cpp`

## 2026-11-30: Prowlers fill long quiet gaps in a round (H4, #126)
- **Decision:** When no enemy has been within **600 px** of any living
  crewmate for **8 s** (only while someone is out of the ship's ring), a
  small pack (**2-3 / 2-4 / 3-4** by round, no questions) lands **480-580
  px** from one crewmate out in the field: inside its 620 px aggro range,
  never within 430 px of anyone, never near the ship. The clock resets
  whenever an enemy is near and holds while everyone rests at the ship.
  Constants are `Tuning::PROWLER_*` in `ArenaData.h`; ArenaSim has
  `--no-prowlers` to compare and reports prowler packs per run.
- **Pillars:** Strategic Crunch serves: dead time, default crew (Suds,
  Gravon, Isaac, Zephyr), 20 seeds at each of 1/101/201/301, fell from
  39.0 / 38.5 / 39.1 / 37.4% to 35.8 / 34.2 / 33.1 / 35.5% (mean 38.5% to
  34.7%, the ~35% target), about 12.6 prowler packs a match. Wins 77/80
  to 79/80, crew downs 1.89 to 1.65 a run. Stitches crew (Suds, Gravon,
  Stitches, Zephyr): 39.5% to 32.6%, wins 80/80 both, downs 2.34 to 2.45.
  Comradery neutral (the pack picks a random crewmate in the field, so a
  straggler gets company sooner). Creative Builds neutral. Clarity
  neutral: prowlers arrive with the usual spawn puffs, about half a
  screen away.
- **Why:** #126 asks to fill long gaps with roaming packs, not empty
  walking. Always-on roaming packs (`--roaming-packs`) took dead time to
  7.6% but cost wins (71/80) and nearly doubled downs (3.75): that is the
  horde the 2026-11-15 decision removed. A gap filler only acts on the
  walks themselves. Quiet thresholds tried: 9 s gave 35.3%, 8 s 32.6-34.7%,
  6 s 31.4%, 4 s 25.6% with 27 packs a match (back toward a horde). 8 s
  was picked as the smallest change that reaches the target. Resting at
  the ship does not count, so the ship cannot become a prowler farm
  (compare #51). **Departure:** the 2026-11-15 entry says "No roaming
  spawns in a round"; this is a narrow exception, flagged here for review.
  Prowler kills drop and score like any other kill. The issue's other
  parts (raising incoming damage; Bruiser, hex totem, Burner) are not in
  this change, and its open question (damage everywhere or only on the
  questions) still needs a human.
- **Status:** Built, needs review
- **Where:** `include/ArenaData.h` (`Tuning::PROWLER_*`),
  `src/MatchDirector.cpp` (`updateProwlers`, `spawnProwlers`),
  `include/MatchDirector.h`, `tests/test_points_of_interest.cpp`,
  `tests/arena_sim.cpp`
## 2026-11-30: Rejoining a match does not restart its landing music (#52)
- **Decision:** Leaving a running match for the main menu and pressing
  **Rejoin** continues the same run's music: First Contact (the landing
  theme) does not start again, the music picks up where the hero stands.
  A new match after **Abandon** still opens with First Contact. Ability
  sounds that were waiting for their swing when you left are dropped, not
  played all at once when you come back. The rest of #52 (the world is not
  drawn, match sound and music stop at the menu, Rejoin/Abandon, the match
  keeps running for the crew) was already built and was checked again in
  the native client with the embedded server.
- **Pillars:** Clarity serves: the landing theme means "a new run is
  starting"; replaying it mid-round misreported the match, and a burst of
  stale cast sounds was noise with no hit behind it. Comradery neutral:
  the match still keeps running for the crew. Crunch and Creative Builds
  neutral.
- **Why:** Playtest issue #52. Leaving the match reset the music director
  as if the run had ended, so Rejoin was heard as a fresh landing.
- **Status:** Built, needs review
- **Where:** `src/MusicDirector.cpp` (`leaveMatch`), `src/MusicSystem.cpp`,
  `include/AbilitySounds.h` (`CastGrouper::clear`), `src/SfxSystem.cpp`
## 2026-11-30: Questions rotate the spotlight by archetype (F6, issue #119)
- **Decision:** When a raid or stray pack picks its enemy question, it
  now picks the **archetype** first (evenly among those with a question
  that fits), then one of that archetype's questions. It also avoids the
  archetype the last question asked, and a two-question raid asks two
  different archetypes. If nothing else fits it falls back to "not the same
  question", then to the same question again. Counts, round gates
  (Behemoth and Diver from round 2, Behemoth raids-only) and the live cap
  are unchanged. The rule lives in `include/QuestionMix.h` as pure
  functions with unit tests (`QuestionMix`).
- **Pillars:** Comradery in Competition serves: each archetype gets its
  moment about as often as the others. Before, the pick was uniform by
  question, so the Playmaker (Channeler and Diver) was asked 5.4 times a
  match and the Defender 1.9. Now it's Defender 2.4, Playmaker 3.7,
  Striker 3.9, Winger 3.8 (ArenaSim, default crew, 60 seeds in 3 batches
  of 20). Strategic Crunch neutral: 59/60 victories before and after,
  dead time 37.7% → 37.6%, crew downs 1.68 → 2.00 a match (Behemoth ship
  damage 11 → 17 a match, since it comes more often). Clarity and
  Creative Builds neutral (same banners, same enemies).
- **Why:** The issue's "done when" (every archetype gets its question
  several times a match, reported by ArenaSim) was met already, but
  unevenly, and the composition rules had no tests. The Defender is still
  the lowest because no Defender question fits round 1 or stray packs (the
  Behemoth's own gates). Lifting that needs a second Defender question or
  a stray-safe Behemoth, which is a design call, not tuning.
- **Status:** Built, needs review
- **Where:** `include/QuestionMix.h`, `MatchDirector::addQuestions`,
  `tests/test_question_mix.cpp`

## 2026-11-30: Stitches' Flesh Wound floor; Let Me See That cap and heal
- **Decision:** (1) **Flesh Wound:** Wound never takes Stitches below
  **1 health**; enemies can still down him. (2) **Let Me See That** moves
  an ally's Wound onto him only until he has **5** stacks (the rest stays
  on the ally) and now heals the ally **10 per stack moved, at least 20**
  (boosted by Flesh Wound like his other heals). The heal was asked for on
  2026-11-29 and was in the kit docs, but had not been built.
- **Pillars:** Clarity and Crunch decided (1): going down to your own
  fuel is neither readable nor a real trade-off. His Wound now costs him
  health and margin against enemies, not his life. **Trades against
  Clarity a little:** he now spends much longer below half health
  (ArenaSim: 165 s a match, was 56), so his bar often looks critical
  while he is in no danger from himself. Comradery: Let Me See That's heal
  makes taking an ally's Wound a gift to them, not just a cleanse.
- **Why:** after the Shrug Off cap (#161) he still went down 4.2 times a
  match (ArenaSim, Suds/Gravon/Stitches/Zephyr, 20 seeds; Isaac 1.15 in
  the default crew). With no self-Wound at all he went down 1.8 times, so
  the bleed caused most of his downs, from all his sources together.
  Capping Let Me See That alone (at 3, 4 or 5) was within noise (3.2 to
  4.4). With the floor: **0.15 downs**, crew downs 6.15 to 2.70, 20/20
  wins. Rejected: removing the self-Wound (it is his identity), and a
  higher floor (25%) which would make Wound nearly free.
- **Status:** Accepted (requested by a human)
- **Where:** `src/EffectManager.cpp`, `include/EffectManager.h`,
  `src/CharacterKits.cpp`, `include/ArenaData.h`,
  `tests/test_auto_attack.cpp`

## 2026-11-30: Crew personal space; Stitches' Shrug Off Wound cap (playtest)
- **Decision:** (1) Living heroes closer than **64 px** centre to centre
  are eased apart on the server at up to **150 px/s**, never into a wall;
  a stunned or grabbed hero holds still. A CPU gives way to a human (so a
  human's own movement is never fought); two CPUs or two humans share the
  push. (2) Stitches' Shrug Off (LMB) adds Wound to himself only while he
  has fewer than **3** stacks, as his kit always said; the code had no cap.
- **Pillars:** Clarity decided (1): a crew stacked into one blob hides who
  is who, who is hurt and who is being hit. 64 px is where the sprites stop
  overlapping on screen (44 px still overlapped). Comradery: the CPU gives
  way, so CPU spacing never pushes a player around. (2) is a bug fix for
  Crunch and Clarity: dying to your own auto-attack is neither a trade-off
  nor readable.
- **Why:** playtest: "the characters all bunch up" and "Stitches seems to
  kill himself by attacking". Without the cap he climbed to 10 Wound (50 a
  second) from attacking alone. ArenaSim, Suds/Gravon/Stitches/Zephyr, 10
  seeds: Stitches' downs per match 7.9 to 4.4. **Still open:** 4.4 is
  three times Isaac's 1.4; the rest comes from Let Me See That and the
  patches moving Wound onto him, which is his design, and may need a
  tuning pass. Two humans pushed apart are corrected by the server only
  (client prediction does not know about the push), so they may see a
  small nudge; CPUs, the usual case, are unaffected.
- **Status:** Accepted (requested by a human)
- **Where:** `include/CrewSpacing.h`, `src/ServerGameState.cpp`,
  `include/ArenaData.h`, `src/CharacterKits.cpp`,
  `tests/test_crew_spacing.cpp`, `tests/test_auto_attack.cpp`

## 2026-11-30: CPUs build toward a named end state (H3, issue #123)
- **Decision:** every CPU teammate (server CPUs and ArenaSim bots) picks
  one of its archetype's end-state builds at the start of each match,
  seeded, from `specs/infusion-builds.md` (Playmaker 7 options, Winger 5,
  Defender 5, Striker 9, counting the any-archetype Core Loop and
  Chimera). It then works its suit one step every 0.3 s, through the same
  director calls a player's suit screen reaches, so it only slots where
  the suit opens (the ship, or a field station at night):
  1. **Core:** the build's core genus (Stasis = Frigidariant, Outbreak =
     Venoxarid, Inversion = Cerebrian, Cauterize = Magnarok), from its
     least favourite part. It waits for that genus through round 1 while
     it holds fewer than 3 items, then takes any core.
  2. **Deep tree:** the build's tree and genus, tier by tier, on the
     build's talents, combining ahead toward the Refined (tier 3) and
     Exalted (tier 4) it will need even while the round caps the tier.
     Combining keeps the build's favourite part (Talons for Haymaker,
     Crowns for Battery and Glass Comet).
  3. **The rest:** the shallow tree to tier 3, then the other trees to
     tier 2. Deep-genus items stay in the pack until the deep tree is
     done. Chimera goes wide to tier 3 everywhere and never Ascends.
  ArenaSim prints each hero's builds, items owned and how complete each
  build got (core genus plus the four deep tiers).
- **Minimal build table, not G5:** signature talents and the new
  part-grade rules are not built (#127), so where a build names a
  signature talent the CPU takes the nearest built talent at that tier
  (Lockdown → Overcharge, Setup → Executioner, Crowd Shield and
  Opportunist → Shared Gift, Purifier → Guardian, Arrival → Tailwind,
  Lightning Rod → Thorns, Momentum → Hit and Run). Core Loop, which the
  spec leaves on any core, uses Inversion.
- **Pillars:** Creative Builds decided it: CPU suits used to be random
  nodes, so every run's CPUs played the same shapeless build; now they
  differ run to run and work toward real synergies, and ArenaSim can
  tune builds against each other. Comradery: CPUs are better teammates
  (fewer crew downs) and take nothing extra from anyone; pickups are
  unchanged. **Crunch weakens:** ArenaSim (20 seeds, Suds/Gravon/Isaac/
  Zephyr) dead time rose from 40.0% to 45.3% of fighting time as the crew
  got stronger (downs 1.95 → 1.20 per run). Same cause as #158; the fix
  belongs to pacing (H4, #126), not to weaker CPU suits. Clarity:
  neutral (no new effects; the server log names each CPU's build).
- **Why:** issue #123 asks for a named build by the last round. **The
  limit is supply, not the policy:** Gravon ends a match with about 17
  Raw infusions and reaches 70% of his build; Suds (3.6), Isaac (3.1)
  and Zephyr (7) can't finish any 9-Raw end state. Who gets drops is
  decided by who walks over them. Rejected: steering CPUs toward their
  genus' territory (more dead time, and a bigger change than #123).
- **Status:** Built, needs review
- **Where:** `include/CpuBuilds.h`, `src/CpuBuilds.cpp`,
  `src/ServerGameState.cpp` (`driveCpuSuits`), `tests/arena_sim.cpp`,
  `tests/test_cpu_builds.cpp`
## 2026-11-30: The Crown did not raise dead time; ArenaSim now shows the spread (#158)
- **Decision:** No gameplay change. ArenaSim's batch summary now prints
  the per-run spread of dead time (standard deviation and standard error)
  under the dead-time line.
- **Pillars:** Strategic Crunch (dead time is the measure of it) and the
  honesty of the balance lab: a noisy number read as a regression would
  have sent pacing work after the wrong cause.
- **Why:** #158 saw dead time go from 34.6% to 40.0% when the Crown
  merged (seeds 7..26). Over 100 seeds (five ranges of 20):
  - main with the Crown: 42.2% (batches 40.0 to 43.9)
  - main with no Crown drops (identical to main before #156): 37.2%
    (batches 34.6 to 39.6)
  - Crown drops but the Crown's effect off: the same as main
    (40.1, 42.7 on two ranges), so the Crown itself adds nothing
  - Crown drops turned into Talon, Hide, Eye or Sinew instead: 40.3 to
    44.7, so it is not a missing stat
  - no Crown drops but one extra random draw per part roll: 39.8% (35.9
    to 41.8); on seeds 7..26 that draw alone moves 34.6% to 41.8%
  The rise is mostly how sensitive a 20-seed batch is to the random
  sequence: changing the part roll from four ways to five reshuffles
  every later roll. Some part of it may still be real (up to ~2 points),
  but nothing points at the Crown or a stronger crew. Rejected: a
  spawn-pacing fix aimed at a stronger crew, since the crew is not
  stronger (downs and wins do not move consistently).
  **Still open:** dead time sits around 37 to 42% across seeds with or
  without the Crown, above the ~35% we read as healthy. That is pacing
  work for H4 (#126), judged over several seed ranges, not one batch.
- **Status:** Built, needs review
- **Where:** `tests/arena_sim.cpp`; issue #158

## 2026-11-30: The Crown part (G4, issue #125)
- **Decision:** A fifth infusion part, the **Crown**, per
  `specs/infusion-builds.md` ("Parts and part grades"). It has no stat
  line; it is a listener. When an enemy within **300** gets the Crown's
  genus status **from anyone** (crew, the wearer, an echo), the wearer
  gains the genus buff:

  | Genus | Listens for | Gives |
  | --- | --- | --- |
  | Venoxarid | Poison | Haste |
  | Cerebrian | Expose | Sharpened |
  | Frigidariant | Slow | Fortified |
  | Magnarok | Wound | Empowered |

  - One stack per Crown of that genus slotted, up to 3 per firing. The
    buff's own cap is the limit (5; Sharpened is 1).
  - Each genus' Crown fires at most once per **0.25 s**, so an area status
    landing on a pack is one firing, not one per enemy (the spec's 0.25 s
    visual budget).
  - **Refined (Share):** the ally who applied the status also gains 1
    stack, wherever they are.
  - **Exalted (Throne):** every **2 s**, allies within **250** are raised
    to the wearer's stacks of that buff.
  - Crowns drop like any part (1 in 5 drops now), slot anywhere, and show
    a genus-specific tooltip in the suit and the pack.
- **Not done / spec gaps:**
  - Throne's "up to 10 stacks": every buff caps at 5 in `EffectRegistry`
    (Sharpened at 1), and there is no per-player cap raise yet. It needs
    the same engine work as Overclock's "Empowered caps 3 higher" (G5,
    #127), so it waits for that.
  - The other parts' Refined and Exalted rules (Escalate, Echo, Wake,
    Bodyguard, ...) are still to build; this issue was the Crown.
  - Crowns are not scaled by archetype (`Trait::None`): stacks are whole
    numbers, and the Refined Share is how the spec gives Playmakers and
    Wingers value from a buff they don't use.
  - CPUs slot Crowns like any other part; aiming for a build is H3, #123.
- **Pillars:** Comradery serves: a Crown pays off for what the crew does
  around you, and Share hands the buff to the crewmate who set it up
  ("when I win, we win"). Creative Builds serves: it ties any status
  source (other kits, Talons, cores) to a buff, and four Crowns of four
  genera are a distinct build. Clarity is neutral to slightly weaker: the
  buff appears on your buff bar with no line back to its cause; a small
  crown flash would help and is left for a visual pass. Crunch is neutral.
- **ArenaSim (20 seeds, Suds/Gravon/Isaac/Zephyr, same seeds as main):**
  20/20 victories (was 19/20), 2.05 downs per run (was 2.45), healing
  covers 46.7% of health lost (was 53.8%). Top score: Gravon 10, Zephyr 9,
  Suds 1 (was Gravon 18, Zephyr 2). Much of that is drops, not Crowns:
  1 in 5 drops is now a part with no stat line, so CPU Talons are rarer
  and the Striker's lead shrinks. Recheck after #154 (setup share 1.5).
- **Status:** Built, needs review
- **Where:** `include/ArenaData.h`, `src/ArenaData.cpp` (`InfusionPart::Crown`,
  `crownStatus`, `crownBuff`, `crownText`, `CROWN_*`), `include/Player.h`
  (`crownCount`, `crownGrade`, `crownGateMs`, `crownPulseMs`),
  `src/Infusions.cpp` (`recount`, `crownListen` from `onEnemyDebuffed`,
  `crownThrone` from `tick`), `src/ArenaHud.cpp` (Crown tooltips),
  `tests/test_crown.cpp`
## 2026-11-30: The suit away from the ship is look-only, and says so (#82)
- **Decision:** During a round the suit (B) still opens anywhere, so you
  can read your build, but away from the ship it says **AWAY FROM THE
  SHIP** and "Look only: installing and combining work only beside the
  ship. Return to the ship to slot." Slots stop glowing, the Combine
  button and C go dim, drag-to-combine is off, and the hover text says
  "Return to the ship to slot ..." instead of "Click to slot". At the
  ship the header reads **AT THE SHIP**. The rule itself is unchanged
  (`MatchDirector::canWorkOnSuit`: the ship during play, the ship or a
  field station at night).
- **Pillars:** Clarity: before, every control looked live and the server
  silently refused it, so the playtester thought the menu was broken.
  Strategic Crunch is kept: slotting still means going back to the ship.
  Rejected: closing the suit away from the ship (reading your build
  mid-fight is useful).
- **Status:** Built, needs review
- **Where:** `src/ArenaHud.cpp` (`drawSuitScreen`),
  `docs/prototype/suit_away_from_ship.png`, issue #82
## 2026-11-30: Setup credit share 1.0 to 1.5 (follow-up to G2, #120)
- **Decision:** `SETUP_CREDIT_SHARE` goes from 1.0 to **1.5**: crew damage
  on an enemy a Playmaker controlled or moved in the last 3 s scores 0.18
  points per damage for the Playmaker (the dealer still keeps all of their
  own 0.12).
- **Pillars:** Comradery decided it. With G2 and G3 (archetype trait
  scaling) both in, the Striker topped the score in 18 of 20 ArenaSim runs
  (Suds/Gravon/Isaac/Zephyr, seeds 7..26) and the Playmaker in 2. At 1.5
  it is Gravon 13, Zephyr 7: neither role owns the top, and setup is 41%
  of Zephyr's score. Trades against nothing for the crew: no one loses
  points.
- **Why:** G3 raised the Striker's damage multiplier, so the 1.0 share
  that balanced G2 alone no longer did. Rejected: cutting the Striker's
  DMG multiplier (punishes the role for doing its job). **Still open:**
  Defenders and Wingers never top the score (Suds 0/20, Isaac 0/20);
  they need their own way to score (taunt held, damage absorbed, healing),
  not a bigger Playmaker share.
- **Status:** Accepted (requested by a human)
- **Where:** `include/ArenaData.h` (`SETUP_CREDIT_SHARE`),
  `specs/scoring-and-economy.md`

## 2026-11-29: Setup credit and PLAY MADE (G2, issue #120)
- **Decision:** A Playmaker who controls an enemy (stun, snare, confuse,
  grab, taunt) or moves it (knockback, knock-up, pull, throw) owns it for
  3 s: other heroes' damage to it also scores for the Playmaker at a share
  of **1.0** (0.12 points per damage, the same as damage itself), shown
  as its own Setup line (scoreboard and end screen columns, a gold `+N` in
  the compact list). One ability use catching **3+** enemies within
  **3.5 s** is a play: PLAY MADE with caught, kills and crew damage. No
  score bonus for a play; the setup credit is the reward.
  Credit follows the ability use through timers, projectiles and zones
  (an "acting player" carried on each), so a delayed stun from the same
  cast joins the same play.
- **Pillars:** Comradery decided the share: the crew's damage is the
  Playmaker's win ("when I win, we win"), and nothing is taken from the
  dealer. At 0.5 the Striker still topped the score 8 matches in 10; at
  1.0 it is Zephyr 6, Gravon 4 (ArenaSim, 10 seeds), so neither role owns
  the top. Creative Builds: control and displacement now pay, which makes
  Setup / Gather builds worth taking. Clarity: plays happen about every
  17 s, so a crew-wide banner each time would be clutter; the maker gets
  the banner, the crew only for big plays (3+ kills or 6+ caught), and
  everyone sees "PLAY MADE" float up on the spot.
- **Why:** Rejected a score bonus per play (the spec asks for a callout
  and the credit already pays) and counting Slow (too common to mean a
  setup). Damage over time does not earn setup credit yet (it scores
  through a separate path); worth adding if Poison builds feel left out.
  Defenders and Wingers still never top the score in ArenaSim: a known
  gap outside this issue.
- **Status:** Built, needs review
- **Where:** `src/AbilitySystem.cpp` (`noteSetup`, `creditSetup`,
  `updatePlays`, the acting player), `include/ArenaData.h` (tuning),
  `src/ArenaClient.cpp` + `src/ArenaHud.cpp` (callout, columns),
  `src/NetworkProtocol.cpp` (two fields per player),
  `specs/scoring-and-economy.md`, `tests/test_setup_credit.cpp`,
  `tests/arena_sim.cpp` (scoring table)

## 2026-11-29: Archetype multipliers on part effects (G3, issue #121)
- **Decision:** Each infusion part's own effect is scaled by the wearer's
  archetype, per the table in `specs/infusion-builds.md` ("Trait
  multipliers"): Very High x1.25, High x1.0, Mid x0.75, Low x0.5, Very
  Low x0.25.
  - Talon (+6% damage) is tagged DMG: +7.5% on a Striker, +3% on a
    Defender, +1.5% on a Winger or Playmaker.
  - Hide (+12 max health) is tagged Resilience: +15 on a Defender, +9 on
    everyone else.
  - Sinew (+4% move speed) is tagged Mobility: +5% Playmaker, +4% Winger,
    +3% Striker, +1% Defender.
  - Eye (recharge 6% faster) is untagged and stays the same for everyone:
    the spec's tag list has no trait for general ability recharge, and its
    "Eyes everywhere" build is meant for any archetype.
  - The multiplier uses the kit's own archetype, not its combat one
    (Fagan's relics), so a suit's numbers never change mid-fight.
  - The suit screen and every item tooltip show the hero's own numbers
    with the reason, e.g. "+7.5% damage (Striker x1.25)".
  - One table in `ArenaData.cpp` (archetype x trait) plus a trait tag on
    each part; later outputs (G4's Crown, signature talents) can reuse
    `Arena::traitMultiplier`.
- **Not done:** threat for Defenders riding the same table. Threat already
  has its own Defender multiplier (`AbilitySystem::threatMultiplier`,
  #106), and no infusion output makes threat yet. Genus effects and core
  verbs are not scaled yet either; the issue asked for part effects.
- **Pillars:** Creative Builds serves (the same item means a different job
  on each role) and Comradery serves (the archetype maxima hold: a Winger
  stacking Talons does not out-damage the Striker). Clarity serves: the
  tooltip names the multiplier. Crunch is neutral.
- **ArenaSim (10 seeds, Suds/Gravon/Isaac/Zephyr):** most CPU parts now
  scale under x1, so the crew is a little weaker: downs 1.7 to 2.7 per
  run, healing covers 54.9% of health lost (was 59.9%), still 10/10
  victories. Worth rechecking once CPUs slot toward a build (H3, #123).
- **Status:** Built, needs review
- **Where:** `include/ArenaData.h`, `src/ArenaData.cpp` (`Trait`,
  `TRAIT_MULTIPLIERS`, `partMultiplier`, `partDescription`),
  `src/Infusions.cpp` (`partTotal`, Hide on slotting), `src/ArenaHud.cpp`
  (`SuitView::partText`), `tests/test_infusions.cpp`
  (`testArchetypeMultipliers`)

## 2026-11-29: Verb-core fixes from the #148 review (G1, issue #112)
- **Decision:** Six fixes the review of the verb cores found:
  - Nyx's swarm repeat of a core no longer heals with Shared Gift a second
    time or schedules a second Mind Echo. It still does the verb and the
    rest of Genealogy where the swarm is.
  - Mind Echo does nothing if its caster has died in the 1.5 s before it
    goes off.
  - Death ends a Stasis, so a revived hero's buffs are not still frozen.
  - Cauterize pays out only the whole Mend ticks still to come (it rounded
    up to a fraction of a tick, and always paid at least one).
  - The cooldown floors also stop recharge bonuses from speeding up an
    ability whose base cooldown is already at or under the floor.
  - Overmind's link-group counter and its "sharing now" guard live on the
    AbilitySystem instead of in process-wide statics.
- **Pillars:** Comradery (Nyx no longer double-dips on Shared Gift) and
  Clarity (no echo from a dead hero, no frozen buffs after a revive).
  Nothing else changes in play.
- **Status:** Built, needs review
- **Where:** `src/Infusions.cpp`, `src/AbilitySystem.cpp`,
  `include/AbilitySystem.h`, `src/EffectManager.cpp`,
  `tests/test_infusions.cpp`

## 2026-11-29: Core aim ring (G1 follow-up, issue #112)
- **Decision:** While your core (E) is ready, a faint dashed ring in its
  genus colour shows where it would land: radius 200 at the cursor,
  clamped to 500 px from you, the same `Infusions::coreCentre` the server
  uses. Only you see your own ring, and it hides while the core recharges
  or you are down. It is dashed and nearly unfilled so it never reads as
  an enemy telegraph, which is solid and filled. Requested by a human.
- **Pillars:** Clarity serves: you see what the area verb will catch
  before you commit. Risk: one more ring on the ground; it is local,
  faint and only shown while the core is ready.
- **Status:** Accepted (requested by a human)
- **Where:** `src/ArenaView.cpp` (`drawCoreAim`).
  [In-game frame](../prototype/core_aim_ring.png) (the pink dashed ring at
  right).

## 2026-11-29: The four cores are genus verbs (G1, issue #112)
- **Decision:** Built `specs/infusion-builds.md` Part 0, which a human
  approved. Every core (E) is now an area of radius 200 at the cursor
  (clamped to 500 px away) that does its genus's verb to everything in it:
  - **Outbreak** (Venoxarid, 12 s) replaces Toxic Miasma: 2 Poison, then
    the enemy carrying the most debuff stacks passes a copy of its whole
    pile (stacks, time left and who applied each) to every other enemy
    there. Grapples are not copied.
  - **Inversion** (Cerebrian, 14 s) replaces Mind Flay: 2 Expose; enemies'
    buffs become their opposite debuffs, allies' debuffs their opposite
    buffs.
  - **Stasis** (Frigidariant, 14 s) replaces Diamond Fortress: 2 Slow; for
    4 s enemies are Doomed and their debuff timers stand still, allies are
    Anchored and their buff timers stand still (over-time effects keep
    ticking, so a frozen Wound keeps burning).
  - **Cauterize** (Magnarok, 10 s to 12 s) is kept but moves to the shared
    shape: enemies' Wound and Poison go off at once, and allies' Mend now
    heals at once. It no longer blows up the caster's own Wound, Poison and
    Mend as damage.

  The **Genealogy column is rewritten** to act on "what the core
  affected" instead of "what core damage hit", since three of the four
  cores now deal no damage: Venom Infusion (2 Poison, +1 per level), Carrier
  (new, replaces Toxic Catalyst: each affected enemy passes its heaviest
  debuff to the nearest enemy outside the area), Miasma Heart (kept), Mass
  Confusion (0.5 s, +0.25 s per level), Mind Echo (the core repeats 1.5 s
  later at 40%), Overmind (affected enemies are linked for 4 s and share
  30% of every hit; a debuff on one spreads to the linked enemies that
  lack it, as 1 stack. A human chose this after review found that sharing
  every debuff in full multiplied an area debuff by the group size, e.g.
  +1 Slow over 8 linked enemies gave each 8), Unbreakable (a shield of 5 per enemy
  affected, per level; it no longer comes from stuns), Brittle (affected
  enemies, and anything you stun or root, are Vulnerable for 3 s, was 2 s),
  Diamond Heart (the core stuns what it affects), Cataclysm (molten ground
  over the area), Stoke (new, replaces Fuel: the core first doubles every
  over-time effect in its area), Supernova (every third cast covers double
  the area and leaves a molten field).

  **Rules from the spec:** proc depth 1 (Mind Echo's repeat and Overmind's
  shared debuffs are echoes that set off nothing further); cooldown floors
  (no recharge bonus takes the core below 3 s or SHIFT below 1 s).
  **Effect rules from `specs/effects_system.md`, now enforced:** Doomed
  debuffs cannot be cleansed or purified; Anchored buffs cannot be purged
  or corrupted. Nyx's swarm echo now repeats the core at the same offset
  from her swarm, and works for Stasis too.
- **Pillars:**
  - **Creative Builds** decided it: each core reads what anyone applied, so
    the crew's effects feed your core and the cores chain (Stasis keeps
    time on the Wound Cauterize scales with; Inversion makes debuffs that
    Outbreak spreads), and three no-damage cores work on every archetype.
  - **Comradery:** Outbreak keeps who applied each copied debuff, so credit
    (and #120's setup credit) goes to the crewmate who set it up.
  - **Strategic Crunch:** a cursor area you aim, not a self-centred burst,
    so where you put it is a decision.
  - **Clarity, weakens slightly:** there is no aim preview, so you only see
    the area when it goes off (a ring and burst in the genus colour, plus
    the existing spread, corrupt and purify markers on each target). A
    preview ring while E is held is the obvious follow-up. Frozen timers
    show frozen on the target plate, but nothing says *why* yet.
  - **Trades:** this **goes against the Genera and Infusion doc**, which
    defines Toxic Miasma, Mind Flay and Diamond Fortress; the human
    approved the replacement in the 2026-11-25 session.
- **Why:** the old cores were a ticket to their genus: only Cauterize read
  the game state. ArenaSim, 10 seeds with today's CPUs, before and after:
  10/10 victories both, 1.70 downs per run both, healing covers 56% then
  60% of health lost, dead time 38% then 36%. Juggernauts are killed less
  often (60% to 46%; the damage cores are gone), Behemoths and Wardens
  more often (54% to 68%, 43% to 51%). The CPUs still fire E at their
  target without regard to what is on it, so these numbers say "nothing
  broke", not how good the cores are; H3 (#123) teaches CPUs builds.
- **Review fixes (PR #148):** three bugs fixed, no new rules. Nyx's
  swarm repeat of a core no longer counts as a cast toward Supernova (each press
  counted twice, so the nova came about every other press), and it goes
  nova together with the cast it repeats. Mind Echo's weaker Stasis no
  longer cuts the first one's Doomed and Anchored short. Overmind link
  groups no longer collide between a human and a CPU caster. All three
  serve **Clarity**: what the tooltip says is what happens.
- **Status:** Built, needs review (the cores themselves: Accepted by a
  human in the 2026-11-25 session)
- **Where:** `src/Infusions.cpp` (`castCore`, `coreVerb`,
  `genealogyAfterCore`, `onEnemyDebuffed`), `include/Infusions.h`,
  `src/EffectManager.cpp` + `include/EffectInstance.h` (Stasis, Doomed,
  Anchored), `src/AbilitySystem.cpp` (cooldown floors, flip guards),
  `src/ArenaData.cpp` (text), `src/CharacterKits.cpp` (Nyx),
  `tests/test_infusions.cpp` (`testVerbCores` and the Genealogy cases)

## 2026-11-29: Proposed kit: Valthor (I1, issue #114)
- **Decision (the kit):** Valthor, the Sovereign, Defender. 330 health,
  240 speed (the Defender norm: Suds 320/240, Volgore 340/240). He claims
  ground, makes anything that strikes his crew there Vulnerable, then cashes
  that Vulnerable in as a stun.
  - **Passive, Dreadnaught:** whenever Valthor gains Vulnerable, it is
    Purified into the same number of Fortified stacks (Vulnerable x3 becomes
    Fortified x3).
  - **LMB, Dominion Pulse (auto-attack):** attack range 130. Every 650 ms a
    pulse from his gauntlet hits the target and enemies within 70 px of it
    for 12 damage (about 18 DPS; Volgore's Hamstring is about 31). Each
    pulse that hits an enemy adds 3 shield to Valthor and every ally
    within 150 px of him, at most 12 shield from Dominion Pulse. The pulse
    shield fades 2 s after his last pulse. (Review fix: it was "a 6-point
    shield for 2 s, stacking to 24". A pulse every 650 ms refreshes the
    2 s long before it runs out, so that was a permanent 24 shield on
    every hero beside him, refilling at about 9 a second each, about 37 a
    second across a crew, as much as Isaac's Ray hitting one or two
    enemies. Now it refills at most about 4.6 a second, and only matters
    while they are being hit.)
  - **RMB (hold), Aegis of Retribution:** charge 0.4 to 1.5 s, cooldown 9 s.
    A barrier 60 px in front of him, 160 to 280 px wide, with 120 to 300
    health, lasting 4 s. When it goes up it shoves every enemy in front of
    it back 80 to 160 px and **taunts** them for 3 s (`DEFENDER_TAUNT_MS`).
    Enemy hits and shots that cross it from the far side land on the
    barrier instead of the hero behind it, and 30% of what it absorbs is
    dealt back to the attacker. The reflected damage is an echo (proc
    depth 1): it fires no on-hit infusions and is never reflected again.
    Once it has settled, enemies can walk through it (as in the concept).
  - **Q, Sovereign Domain:** cooldown 16 s. A domain ring of radius 220 at
    the cursor (up to 400 px away), lasting 8 s. Each second Valthor
    stands inside it he gains +1 Fortified (at most 3 stacks from the
    domain) and +1 Mend (at most 2 stacks from the domain, so 10 health a
    second). Any enemy that attacks a hero inside it gains +1 Vulnerable
    (5 s), at most 2 stacks from the domain. (Review fix: uncapped, every
    attacker in the ring reached 5 stacks, +50% damage taken, which was a
    Low-DMG Defender's biggest damage output. The crew can still add
    more, and Judgment rewards them for it.)
  - **LSHIFT, Judgment of the Sovereign:** cooldown 20 s. Stuns every
    enemy inside his domain, and every enemy on his screen (within about
    1100 px of him) that carries Vulnerable. Map-wide only if something
    enhances it (an infusion or a signature talent, later); a human chose
    this on 2026-11-29 rather than the concept's global stun. The stun lasts 0.6 s plus 0.3 s per Vulnerable
    stack (at most 1.5 s), and it **consumes** the Vulnerable on every
    enemy it stuns.
- **Departs from concept:** (1) Dominion Pulse becomes a targeted
  auto-attack centred on the target. The concept's pulse radiates from
  him; the shield half still does. (2) The taunt goes on Aegis: a wall
  that shoves enemies back and dares them to hit it fits "Retribution",
  and their taunted hits land on the barrier and get reflected. (3) The
  domain's Fortified and Mend are capped. Uncapped, +1 Mend a second
  stacks to 10 (50 health a second, more than any Winger) and Fortified
  stacks to 5 (50% damage taken off, permanently). (4) Judgment consumes
  Vulnerable and its stun scales with stacks. As written, a global stun
  on every Vulnerable enemy on a 20 s cooldown is more crowd control than
  any Playmaker has. Consuming the Vulnerable makes the crew choose
  between the stun and the damage bonus (Crunch). (5) Dominion Pulse's
  shield is small and capped, and the domain's Vulnerable is capped (the
  review fixes above).
- **Archetype check:** No mobility: none (the barrier and the domain stay
  where he puts them). CC is Mid: one shove and taunt every 9 s, and one
  stun every 20 s that depends on the crew having applied Vulnerable,
  less than Zephyr's 9 s Vortex or Kade's stuns. DMG is Low: 18 DPS plus
  the reflect, below Volgore. Healing is Mid: at most 10 health a second,
  self only, and only in his domain (Isaac is around 20 or more to every
  ally). Resilience is Very High: shields, Fortified and Purify. The
  shared pulse shield is the one piece that reaches the crew: at most 12
  each, refilling at most about 4.6 a second while they are hit.
- **Answers:** **Behemoth** (hold it back). Inside his domain he stands
  firm with Fortified x3 and Mend, and the barrier soaks its smashes for
  the crew behind. He is also the future **Bruiser**'s answer: Dreadnaught
  turns its Vulnerable into Fortified. Backup answers: Judgment
  interrupts a Vulnerable **Channeler** from anywhere, and the Aegis
  shove interrupts one nearby and catches a **Diver** (a real shove).
- **Combos:** Thornwall (`specs/infusion-builds.md`): the domain makes
  attackers Vulnerable and Hides fire on them. Glacier Turret and the
  Anchor signature talent: the domain is a place to stand still. Lightning
  Rod (Marked) pulls hits into the domain. Mina's GOAL!!!! and Grande
  Cajones (Vulnerable) feed a map-wide Judgment, and a Striker gets to
  choose whether Valthor spends that Vulnerable. Mordryn gains extra rage
  while shielded, so Dominion Pulse's shields feed his rage. Valthor
  never shares a crew with Namora, Suds or Volgore (one per archetype).
- **Engine work:** The barrier is new: a segment test in `damagePlayer`
  and projectile collision for "hit from the far side", a pool of
  barrier health, the reflect, and pass-through once it settles (**M/L**).
  The domain reuses the domain-ring zone (variant 2) (**S**). Purifying
  one effect type (only purifying all of them exists) (**S**). A global
  query for Vulnerable enemies (**S**). Shields that add up to a cap
  (`AbilitySystem::grantShield` keeps the larger of two shields today)
  (**S**). Overall **M**, with the barrier as the risk.
- **Pillars:**
  - **Crunch:** serves. Spend the crew's Vulnerable on a stun, or keep it
    for the damage.
  - **Comradery:** serves. The barrier and taunt protect the crew, and
    Judgment turns everyone's Vulnerable into his play.
  - **Creative Builds:** serves. He reads what the crew applies.
  - **Clarity:** at risk. Which side of the barrier blocks needs a clear
    front face, and a map-wide stun needs a "JUDGMENT" mark on every enemy
    it hits.
- **Answered by a human (2026-11-29):** Judgment reaches his domain or his
  screen, not the whole map, unless something enhances it. Dominion Pulse
  **does** shield the crew. Mordryn's "rage doubled while shielded" counts
  **any** shield, so Valthor beside Mordryn is an intended combo.
- **Open questions:** Should Judgment consume Vulnerable (my proposal), or
  keep it as written in the concept? What enhances it to map-wide? Do taunted enemies attack the barrier
  or Valthor? Should allies' Vulnerable also be Purified while they stand
  in his domain (more Defender support, but it overlaps the Winger's
  Purifier)? Even limited to the screen, a stun of up to 1.5 s every 20 s
  on a Mid-CC Defender may out-control the Playmaker with a
  Vulnerable-heavy crew (Mina, El Presidente, Fagan, Eliana, Lilith).
  Watch it in the sim.
- **Status:** Proposed
- **Where:** `docs/design/KIT_PROPOSALS.md`, `docs/design/CHARACTER_CONCEPTS.md`,
  issue #114

## 2026-11-29: Proposed kit: Namora (I1, issue #114)
- **Decision (the kit):** Namora, the Dragon Monk, Defender (spelled
  "Nemora" in the Doc). 320 health, 240 speed. She switches between two
  stances with her breath. **Closed Fist** is melee and builds Guard.
  **Open Hand** is ranged and spreads Vulnerable. She ends her combos by
  handing her Guard to the ally who needs it.
  - **Passive, Defensive Stance:** each hit on a target within 140 px
    gives her +1 Guard, or +2 if 3 or more enemies are within 200 px (Guard
    is capped at 5).
  - **LMB, Expel Soul (auto-attack):** In Closed Fist: range 100, every
    600 ms, 10 damage and +1 Vulnerable (Expel Soul adds at most 2
    stacks; review fix: uncapped, each jab refreshes Vulnerable, so one
    Defender held her target at 5 stacks, +50% damage taken, for as long
    as she hit it). In Open Hand: a wind blast with
    range 360, every 700 ms, 8 damage. Open Hand builds Guard only when
    the target is within 140 px.
  - **RMB (hold), Dragon Breath:** charge 0.3 to 1.2 s, cooldown 7 s. The
    breath depends on her stance. In Closed Fist she **Exhales**: every
    enemy within 160 to 260 px is shoved 120 to 220 px away, and she enters
    Open Hand. At full charge, enemies hit have their Empowered Corrupted
    (into Weakened) and allies hit, Namora included, have their Vulnerable
    Purified (into Fortified). In Open Hand she **Inhales**: every enemy
    within 200 to 340 px is pulled to 50 px from her and **taunted** for 3 s,
    and she enters Closed Fist. Exhale also gives a **minor taunt** (1.5 s)
    to what it shoves (a human's call, 2026-11-29), so a taunt is never
    more than one breath away. At full charge she gains +1 Guard per enemy
    pulled. Either breath resets Rebuke the Infirm's cooldown.
  - **Q, Rebuke the Infirm:** cooldown 8 s, reset by Dragon Breath. In
    Closed Fist: a tail sweep of radius 150 for 20 damage. It Stuns
    Vulnerable targets for 1.2 s and takes away 1 of their Vulnerable.
    Against Berserk targets it does 8x damage, at most 160 each. In Open
    Hand: a downdraft in a line 400 long and 60 wide, for 15 damage and +1
    Vulnerable.
  - **LSHIFT, Ward the Innocent:** cooldown 10 s. Radiates all her Guard to
    the lowest-health ally within 600 px, and clears it from herself.
- **Departs from concept:** (1) The concept doesn't say how she picks
  Exhale or Inhale. Proposal: one RMB that alternates with her stance
  (Closed Fist exhales, Open Hand inhales), so the stance is the choice
  and the button is simple. (2) The taunt goes on Inhale: "come here" is
  a pull, as with Volgore's Hooked and Bellow. Because Inhale only comes
  every other breath, she can taunt about every 14 s, close to Volgore's
  12 s. (3) Concrete numbers, Guard per hit capped at +2, and the 8x
  capped at 160. (4) The Stun removes 1 Vulnerable, so Rebuke cannot stun
  the same pack again and again. (5) Expel Soul's Vulnerable is capped at
  2 stacks (review fix above).
- **Archetype check:** No mobility: none (the push and pull move enemies,
  not her). CC is Mid-high: one push or pull every 7 s, plus a stun that
  depends on Vulnerable. That is more than Volgore (pull 8 s, snare 12 s),
  but each piece is conditional; watch it in the sim. A breath always
  switches stance, so the Rebuke it resets is the other stance's: the
  Closed Fist stun comes at most every 8 s (Rebuke's own cooldown), not
  twice in a row. The best combo, downdraft (Vulnerable in a line), then
  Inhale (pull and taunt), then the Closed Fist sweep (stun), is a
  1.2 s area stun on a gathered pack about every 14 s. DMG is Low: 15 to
  17 DPS, with a 160 spike only against Berserk targets. Healing is
  Mid-low: no heals, Guard instead. Resilience is Very High through Guard.
- **Answers:** **Behemoth.** Guard means she stands firm. Ward gives the
  ally holding it Guard, and Guard counts as standing firm, so she can
  hand off the hold. **Channeler** (backup): Exhale's shove interrupts the
  rally, and if the rally goes off, Rebuke's 8x against Berserk punishes
  the enraged pack. **Diver** (backup): Exhale and Inhale displace for real,
  so they catch it.
- **Combos:** Pressure Keg (Cauterize; the spec names her for her Guard
  stances). The Bastion signature talent regenerates the Guard she hands
  out. Corrupting Empowered on a rallied pack, together with the
  Inversion core, unpicks a whole rally. Zephyr's Vortex followed by
  Inhale gathers a whole screen. Mina's GOAL!!!! and El Presidente's
  Vulnerable set up Rebuke's stun. Mordryn's shield rage: does Guard
  count? (open question below).
- **Engine work:** Stance swap with alternate HUD names, using the
  `alternateAbility` and form-sprite precedents from El Presidente and
  Jeff (**S/M**). A Radiate verb that moves effects to an ally (**S**).
  Corrupting or Purifying one effect type (**S**). Six abilities' worth of
  clips; the tail sweep clip already exists. Overall **M**.
- **Pillars:**
  - **Crunch:** serves. Which breath, and whether to spend Guard on an
    ally or keep it.
  - **Comradery:** serves. Ward turns her tanking into someone else's
    survival.
  - **Creative Builds:** serves. Guard, Berserk and Vulnerable all
    interact with her.
  - **Clarity:** risk. The stance must show on her body and on the action
    bar, as El Presidente's forms do.
- **Open questions:** Does the alternating RMB read well, or does she need
  explicit Inhale and Exhale (for example, by charge direction)? Should the
  8x against Berserk stay? It is the one big damage number on a Defender.
  Should Guard count as a "shield" for Mordryn's rage passive? (Answered:
  Exhale gets a 1.5 s minor taunt, so she taunts every breath.)
- **Status:** Proposed
- **Where:** `docs/design/KIT_PROPOSALS.md`, `docs/design/CHARACTER_CONCEPTS.md`,
  issue #114

## 2026-11-29: Proposed kit: Mordryn (I1, issue #114)
- **Decision (the kit):** Mordryn, the Shadowguard, Striker. 250 health,
  215 speed (Gravon: 240/205). The Guardian form builds Demonic Rage, and
  at full rage he becomes the Demon, a damage spike he keeps up for as
  long as he keeps hitting. Uptime is the skill.
  - **Passive, Demonic Rage:** a bar from 0 to 100. In Guardian form he
    gains 1 rage per 10 damage dealt and 1 per 5 damage taken (doubled
    while he has a shield). At 100 he becomes the **Demon**. In Demon form
    the bar drains 10 a second (10 s), and he reverts at 0. In Demon form
    damage dealt and taken build no rage; only Demonic Frenzy's Hasted
    hits refill the bar (review clarification: otherwise a 160° cleave
    hitting two enemies refills 10 a second and the drain never wins).
    The Demon form lasts at most 16 s. Outside combat (no hit for 4 s),
    Guardian rage decays 5 a second.
  - **Guardian form:**
    - **LMB, Shadow Slash (auto-attack):** range 120, a 120° arc, 22
      damage, every 700 ms (about 31 DPS; Gravon's Titan's Slash is 38
      every 1000 ms). A kill grants Stealth for 2 s, set to 2 s rather
      than added, at most once per swing. (Review fix: Stealth *extends*
      in `EffectConfig.h`, each application adding its time, so a cleave
      through a swarm, 2 s per kill, would have chained into long
      stretches where nothing targets him.)
    - **RMB (hold), Nightfall Strike:** charge 0.3 to 1.4 s, cooldown 6 s.
      A cone 160 to 240 px long, 60° to 110° wide, for 40 to 110 damage.
    - **Q, Midnight Ward:** cooldown 12 s. A 60-point shield for 3 s.
      While shielded, rage from hits taken is doubled.
    - **LSHIFT, Phantom Assault:** cooldown 8 s. He leaps to a target enemy
      up to 420 px away, dealing 30 damage to every enemy along the path
      (40 px wide) and to the target, and gains +8 rage per enemy hit.
  - **Demon form:**
    - **LMB, Infernal Cleave (auto-attack):** range 140, a 160° arc, 40
      damage, every 800 ms (about 50 DPS to everything in front of him).
    - **RMB (hold), Hellfire Burst:** charge 0.3 to 1.2 s, cooldown 5 s.
      Radius 140 to 240 around him, 50 to 140 damage.
    - **Q, Demonic Frenzy:** cooldown 10 s. +2 Haste for 4 s. While
      Hasted, each hit gives +2 rage, which extends the form (still capped
      at 16 s).
    - **LSHIFT, Abyssal Eruption:** cooldown 7 s. A 120 px dash forward,
      then an eruption in a line 420 long and 60 wide, for 80 damage.
- **Departs from concept:** (1) **Abyssal Eruption loses its uppercut
  knock-up**, because Strikers have no crowd control; it is a damage line.
  Hellfire Burst does not push anything back either. (2) The concept
  gives no rage rates, cap or decay; the numbers above are mine. The 16 s
  cap keeps the Demon form a window to set up, not a permanent state.
  (3) "While Hasted, more rage on hit" works with Haste from anyone, not
  only Frenzy (see Combos). (4) Stealth on a kill is set, not stacked,
  and the Demon form only refills from Hasted hits (review fixes above).
- **Archetype check:** No CC: none (Stealth is not CC, and nothing
  knocks enemies up or back). DMG is Very High: in Guardian form a little
  under Gravon, in Demon form above him, for 10 to 16 s. Mobility is Mid:
  a targeted 420 px leap every 8 s (Gravon's Blade Rush is 7 s), plus
  Haste only in Demon form. Resilience is Mid: a 60-point shield every
  12 s (Zephyr hands out 70). Healing is Low: none.
- **Answers:** **Juggernaut** (keep the pressure on). Only a Striker's
  hits land in full, and the Demon form rewards never letting up, because
  hits extend it. The Juggernaut's slams also build his rage. The
  **Swarm**: Infernal Cleave and Hellfire Burst. Divers are not his
  question (he has no control): he needs his Playmaker.
- **Combos:** Glass Comet (Stealth as i-frames; the spec names him).
  Haymaker: a full-charge RMB counts as three hits. Momentum: Frenzy's
  Haste. The Overclock signature talent: always Vulnerable means more hits
  taken, so more rage. Comradery hooks: a Winger's Haste (MILES' Exploit,
  Eliana's totem, Lilith's Veil) and a Defender's or Playmaker's shields
  (Valthor's Dominion Pulse, Zephyr's Gale's Embrace) feed his rage, so
  "when you help me, I transform".
- **Engine work:** Rage meter in `Player::resource`, replicated and drawn
  (**S**). Two forms with swapped abilities and sprites (`Mordryn` and
  `MordrynDemon` sheets exist; Jeff's legs and treads and El Presidente's
  `alternateAbility` are the precedents) (**M**). Stealth on a player
  dropping their threat (**S**, to check). Overall **M**.
- **Pillars:**
  - **Crunch:** serves. When to spend Frenzy to stretch the form.
  - **Comradery:** serves. Allies' Haste and shields extend his demon.
  - **Creative Builds:** serves. Two kits in one, plus rage hooks.
  - **Clarity:** risk. The form, the rage bar and the time left must
    read at a glance; the demon model makes the form unmistakable.
- **Open questions:** Should the Demon form be capped at 16 s, or
  unbounded while he keeps hitting? Can he end it early? Does Guard count
  as a "shield" for rage? Does Stealth drop all threat? (Answered by a
  human, 2026-11-29: any shield counts, as in the concept; Valthor beside
  him is an intended combo.)
- **Status:** Proposed
- **Where:** `docs/design/KIT_PROPOSALS.md`, `docs/design/CHARACTER_CONCEPTS.md`,
  issue #114

## 2026-11-29: Proposed kit: Fagan (I1, issue #114)
- **Decision (the kit):** Fagan, Purveyor of Relics, Playmaker (a human's
  decision: relics are short-lived tools). 240 health, 265 speed. A
  con-man with a knife that does nothing, a sack of sand and three relics,
  each pulled out for a few seconds and cashed in.
  - **Passive, Curator:** Hold RMB and tap LMB, Q or LSHIFT to pull out
    that relic (as in the concept). A relic lasts **6 s**, and its Q ends it
    early as a finisher. When a relic is put away, it goes on cooldown for
    **18 s**; the other two stay available. Only one relic can be out at
    a time. While a relic is out, RMB is that relic's RMB; each relic's
    RMB can be used once per pull, and its sand (LSHIFT) shares Pocket
    Sand's 6 s cooldown. (Review fix: the relic abilities had no
    cooldowns.) Rotating all three relics keeps one out 18 s in every
    24 s; pulling and cashing in all three at once is three finishers in
    about 2 s, then 18 s with only the base kit (a real choice).
  - **Base kit:**
    - **LMB, I'll Knife Ya! (auto-attack):** range 90, every 550 ms. **No
      damage.** It counts as a hit, so on-hit infusions still fire. Each jab
      adds +1 Expose, and every 4th jab on the same target pins it
      (Snared, 0.6 s). "What did you think would happen?"
    - **Q:** empty in the base kit (as in the concept). It is the active
      relic's finisher.
    - **LSHIFT, Pocket Sand:** cooldown 6 s. A cone 220 long and 60° wide:
      +2 Expose on enemies, and Fagan **hops back 180 px**.
  - **Time Crystal (Winger relic):**
    - **LMB, I'll Fix Ya!:** his jab can target an ally: +1 Mend (at most 2
      stacks from Fagan).
    - **RMB, Instant Gratification:** radius 120 to 260. Every over-time
      effect resolves at once: Mend on allies becomes an instant heal.
      Wound and Poison on enemies resolve as damage **credited to whoever
      applied them**, as damage over time (no on-hit infusions; proc
      depth 1).
    - **Q, Superposition (finisher):** Fagan and allies within 200 px gain
      +2 Haste and pass through units for 2.5 s.
    - **LSHIFT, Magic Sand:** the sand applies Expose and Slow.
  - **Horn of the Druids (Defender relic):**
    - **LMB, That's Not a Knife!:** a staff arc (range 120, 100°): Dulled,
      and Confused enemies are toppled (Stunned 1 s), which uses up their
      Confused. (Review fix: Stunned overrides, so without using up the
      Confused, a swing every 550 ms stun-locked every Confused enemy in
      the arc for as long as Confused lasted.) Note: Dulled does nothing
      yet (`DULLED_INTENSITY` is 0 until the crit system exists).
    - **RMB, Call Vines:** radius 220 for 4 s. Enemies inside gain +1
      Slow a second (at most 3 from the Vines) and +1 Expose when they
      first enter; allies gain +2 Fortified. (Review clarification: how
      often it applies was unstated; Slow 5 is a full stop.)
    - **Q, A Grand Stampede (finisher):** spirits charge forward in a band
      300 long and 200 wide, shoving enemies 150 px. Fagan and allies
      within 400 px gain Inspired for 1.5 s per enemy hit, at most 6 s,
      set rather than added. (Review fix: Inspired extends, so "Inspired
      per enemy hit" through a pack of 10 was a minute of it.)
    - **LSHIFT, Weird Sand:** Expose and Confused (2 s).
  - **Box of Living Metal (Striker relic, as a setup):**
    - **LMB, Now That's a Knife!:** range 200. Each hit adds 1 s to Wound on
      the target (Wound the crew applied), at most +3 s per target per
      pull. (Review fix: a hit every 550 ms adds time faster than it runs
      out, so uncapped, the crew's Wound never expired while he jabbed.)
      Kept, as a human chose (2026-11-29): like Kade's Expose, Fagan deals
      no damage of his own but makes the crew's damage count for more.
    - **RMB (channel), Rivet Gun:** rivets that deal no damage, faster the
      longer he fires. Each rivet adds +1 Slow, and at 5 Slow the target is
      Snared for 1.5 s and its Slow is used up. (Review fix: Snared
      extends, so every rivet into a target already at 5 Slow added
      another 1.5 s of Snare.)
    - **Q, Ballistic Space Magic (finisher):** a shrapnel grenade, radius
      120: +2 Vulnerable and Marked.
    - **LSHIFT, Sharp Sand:** Expose and Vulnerable.
- **Departs from concept:** (1) **No damage anywhere**, as the
  Playmaker's limits require. The knife, the Stampede, the minigun and the
  Wound grenade lose their damage; the Box of Living Metal becomes a
  relic that sets up the Strikers (Vulnerable, longer Wound, rivet
  Snare). (2) The relic is a **6 s tool**, not a stance (the human's
  decision). (3) Pocket Sand gains a backstep: Playmakers are Very High
  mobility, and the concept gives Fagan none outside Superposition.
  (4) Superposition passes through units only, not terrain (terrain
  pass-through is new collision work; it can come later). (5) The Doc's
  base list names "Vial of Stardust" for the Defender relic, but its
  section is "Horn of the Druids". This proposal uses the Horn.
  (6) Sharp Sand applies Vulnerable instead of the concept's Wound
  (damage). The review added cooldowns and caps: relic abilities once per
  pull, the topple uses up Confused, the rivet Snare uses up Slow, the
  Stampede's Inspired and the Wound extension are capped.
- **Archetype check:** No DMG: none of his own. Instant Gratification only
  resolves the crew's Wound, credited to them (see open questions). CC is
  Very High: Snare, Slow, Confused, topple, shove, rivets. Mobility is
  meant to be Very High, but a 180 px backstep every 6 s plus
  Superposition's Haste (2.5 s, once per Time Crystal pull) is probably
  the least of the Playmakers (Zephyr's Tempest Dash, Kade's Mirror Step,
  Nyx's swarm form); flagged in open questions. Healing is
  Mid at most: +1 Mend per jab capped at 2, and resolving others' Mend
  (less than Isaac). Resilience is Mid: Vines give Fortified.
- **Answers:** **Diver.** Magic Sand's Slow, the 4th jab's Snare, the
  Stampede's shove and the rivets' Snare all catch it, whatever relic is
  out. **Channeler.** Weird Sand's Confusion, the topple's stun and the
  Stampede's shove all interrupt it.
- **Combos:** Expose and Vulnerable set up Haymaker, Glass Comet and
  Mordryn's Demon. Instant Gratification with Stitches' or Lilith's Mend,
  and with Wound from any Striker, is a Cauterize in his kit. That
  overlaps the Magnarok core (a Creative Builds risk: Cauterize on Fagan
  is redundant, or a double dip). Superposition fits Courier and the
  Stasis core. Confused plus the Puppet Master build.
- **Engine work:** The relic system: four ability sets, a timed swap,
  per-relic cooldowns, a HUD that shows the relic and its time left
  (**L**). Credited over-time resolution (**S/M**; Cauterize exists in
  `Infusions.cpp`). Ghosting through units (`dashPlayer` has ghost)
  (**S**). Rivet channel (**S**). **Art:** two of his three relics have no
  model ("Mordryn (both forms) and Fagan get generated bodies",
  2026-11-28), which is a human's Meshy spend. Overall **L**. Suggested
  build order: the base kit plus one relic, then the other two.
- **Pillars:**
  - **Crunch:** serves. Which relic, when, and when to cash it in with Q.
  - **Comradery:** serves. Every relic sets up someone else.
  - **Creative Builds:** serves strongly (three toolkits), with the risk
    of overlapping Cauterize.
  - **Clarity:** risk. 15 abilities is the most of any kit. The lantern
    and an icon must show which relic is out, and the sands need distinct
    colours.
- **Open questions:** Keep the Box of Living Metal as a no-damage setup
  relic, or cut Fagan to two relics? Vial of Stardust or Horn of the
  Druids? Should base Q stay empty? Should Instant Gratification resolve
  enemy Wound at all? Is 6 s out and 18 s cooldown right? (Answered by a
  human, 2026-11-29: **Now That's a Knife!** keeps extending the crew's
  Wound, capped at +3 s per target per pull, the way Kade's Expose
  amplifies the crew without dealing damage.) Does
  Fagan need more mobility (a longer hop, or Superposition outside the
  Time Crystal) to be a Very High Mobility Playmaker?
- **Status:** Proposed
- **Where:** `docs/design/KIT_PROPOSALS.md`, `docs/design/CHARACTER_CONCEPTS.md`,
  issue #114; "Fagan is a Playmaker whose relics are short-lived tools"
  (2026-11-29)

## 2026-11-29: Proposed kit: Eliana (I1, issue #114)
- **Decision (the kit):** Eliana, the Witch, Winger. 220 health, 265 speed
  (Isaac: 220/260). She weakens the pack so that the crew's hits on it heal
  her, and passes the overflow on. Her totem is a gift she hands to a
  teammate, and she can follow it.
  - **Passive, Catharsis:** 20% of the damage that Weakened enemies within
    300 px of her take heals her, at most 30 health a second. Healing past
    her full health is split among allies within 250 px.
  - **LMB, Hex (auto-attack):** range 320, every 650 ms, no damage (it
    counts as a hit). +1 Weakened on the target and on enemies within 60
    px of it. Hex stacks at most 3 Weakened (45% less damage dealt).
  - **RMB (hold), Weft and Weave:** charge 0.3 to 1.5 s, cooldown 8 s.
    Radius 160 to 320. Allies gain Anchored and +1 Empowered (+2 at full
    charge). Enemies gain +1 Vulnerable (+2 at full charge).
  - **Q, Unmake:** cooldown 12 s, on an enemy within 400 px. It Corrupts
    every buff on the target into its opposite debuff, then Contaminates
    all its debuffs onto enemies within 200 px, at **half** the stacks
    (at least 1).
  - **LSHIFT, Sanctuary Totem:** cooldown 14 s. Throw a totem up to 400
    px. An ally who walks over it picks it up and carries it for up to 8 s:
    +3 Haste, and a pulse that heals the holder and allies within 120 px
    for 6 every second. After 8 s it drops at the holder's feet and stays
    for 6 s. Press again to teleport to the totem, wherever it is (up to
    1400 px), and reclaim it: a 25 heal within 150 px. Reclaiming after an
    ally carried it for 1.5 s or more sets the cooldown to **4 s**
    (otherwise the full 14 s). (Review fix: with a full reset, throwing it
    at an ally's feet and reclaiming 1.5 s later looped into a 25-heal
    burst about every 1.6 s with near-permanent Haste; now the fastest
    loop is about every 5.5 s, about 4.5 healing a second to each ally
    near her.)
- **Departs from concept:** (1) Catharsis returns 20% (capped), not all
  the damage. All of it would make her the strongest healer by far behind
  any Striker. (2) Hex's own Weakened is capped at 3 stacks, so she can't
  hold a pack at 75% less damage by herself. (3) Unmake spreads half
  stacks. At full stacks it is the Inversion and Outbreak cores in one
  button, which would make those cores pointless on her. (4) The totem
  heals (the holder's pulse and the reclaim burst), and a reclaim after a
  real carry cuts the cooldown to 4 s rather than resetting it (the
  concept). A full reset is an endless drop, reclaim, drop loop even with
  a minimum carry. The heals are also how she answers the Warden (below).
- **Archetype check:** No DMG: none (Hex and the totem only touch).
  Vulnerable on enemies counts as a DMG trait in the infusion spec. It is
  a setup for others, as Kade's Expose is, but it is flagged. Healing is
  Very High but conditional: 10 to 30 a second from the crew's hits, plus
  6 a second from the totem and a 25 burst. That is around Isaac's level,
  never above his 5-enemy Ray. Mobility is High: the totem teleport. Up
  to 1400 px is a lot, but it only goes where an ally took it. CC is Mid,
  and not "none": Unmake turns a rallied target's Berserk into Stunned
  and then spreads its debuffs (that Stun, and the crew's Slow, Snare
  and Confused) to every enemy within 200 px, an area stun on a rallied
  pack every 12 s. It depends on what is on the target, so it stays Mid;
  watch it in the sim. Resilience is Mid: Weakened and Anchored.
- **Answers:** **Warden.** Hand the totem to the Striker beside the
  Warden: its heal pulse frees a prisoner each second. Or teleport in and
  reclaim it for a burst. Her other answer: Weakened packs that the crew
  beats on keep her alive in a **Bruiser** fight.
- **Combos:** Plague Doctor (`specs/infusion-builds.md`, built for her):
  Outbreak copies Weakened to the pack. Courier: the totem's Haste with
  Stasis. Unmake after a Channeler's rally turns the rallied buffs into
  debuffs (Berserk into Stunned, Empowered into Weakened) and spreads
  them. Volgore's Hamstring and Suds' What's In This Stuff? add Weakened
  that Catharsis reads. Weft and Weave's Empowered with Gravon or
  Mordryn. Anchored keeps an ally's buffs safe from Purge.
- **Engine work:** Catharsis through `Kit::onCreatureDamaged` (**S**). A
  carried totem: Gravon's blade, carried on an ally's back, is the
  precedent (**M**). A blink to a moving point (**S**). Unmake: the
  existing `corruptBuffs` and `spreadEffect` (**S**). Overall **M**.
- **Pillars:**
  - **Crunch:** serves. Who gets the totem, and when to reclaim it.
  - **Comradery:** serves strongly. The crew's damage is her healing, and
    her totem is their speed.
  - **Creative Builds:** serves. She is the Weakened hub; watch the
    overlap with Outbreak.
  - **Clarity:** risk. Who is holding the totem must show on the map and
    the crew frames, and the source of a Catharsis heal must read.
- **Open questions:** Is 20% Catharsis right? Can an enemy pick up the
  totem? (No, proposed.) Should Unmake work on an ally (Corrupt would hurt
  them; no, proposed)? Is a 1400 px teleport too much for a Winger
  (Playmakers are meant to be the fastest)? Is a 4 s cooldown after a
  real carry the right middle ground between the concept's full reset and
  no reset?
- **Status:** Proposed
- **Where:** `docs/design/KIT_PROPOSALS.md`, `docs/design/CHARACTER_CONCEPTS.md`,
  issue #114

## 2026-11-29: Proposed kit: Stitches (I1, issue #114)
- **Decision (the kit):** Stan "Stitches" Stanislofsky, the Stowaway,
  Winger. 230 health, 255 speed. A field medic who takes the pain himself.
  Wound on him is his fuel: it makes his heals stronger and his feet
  faster, and it is killing him.
  - **Passive, Flesh Wound:** +10% healing done per Wound stack on himself
    (Wound tops out at 10 stacks, so at most +100%).
  - **LMB, Shrug Off (auto-attack):** he flicks a scalpel at the target
    enemy. Range 300, every 700 ms, no damage (it counts as a hit). Each
    hit heals Stitches for 10 and gives him +1 Wound. Shrug Off stops
    adding Wound at 3 stacks. At 3 stacks his healing (about 14 a second)
    and the Wound (15 a second) roughly cancel out, so auto-attacking holds
    him at +30% healing.
  - **RMB (hold), I'll Patch You Up:** charge 0.3 to 1.5 s, cooldown 6 s.
    He leaps to the ally nearest the cursor, 200 to 450 px, and heals them
    for 40 to 90 on landing (raised from 25 to 60 every 8 s: a human
    asked for more healing). They gain Wound for half of that, one stack
    (30 over 6 s) per 60 healed, rounded: a 30 to 89 heal gives 1 stack,
    a 90 to 149 heal gives 2, a 150 or more (Wound-boosted) heal 3. At full charge they get a
    bonus 20 heal that adds no Wound. On himself: no leap, the same heal
    and Wound. (Review clarification: "1 stack at 30 healed or more" did
    not say what a boosted heal gives.)
  - **Q, Let Me See That:** cooldown 9 s, on an ally within 300 px.
    Every Wound stack on them moves onto Stitches, and they are healed
    for 10 per stack moved (at least 20, so it is never wasted).
  - **LSHIFT, Bloody Blur:** cooldown 10 s. +1 Haste per Wound stack on
    himself (at most 5, so +100%) for 3 s.
- **Departs from concept:** (1) **Shrug Off becomes his auto-attack.** The
  concept's LMB is a self-heal. Here each scalpel hit is a Shrug Off, so
  it still feels like an attack (the core direction named his LMB as one
  to adapt). The self-Wound cap of 3 keeps a repeating attack from killing
  him. (2) "A Wound equal to the amount healed" becomes stacks: 1 Wound
  stack deals 30 over 6 s, so each heal is paid back over time.
  (3) Concrete leap and heal numbers.
- **Archetype check:** No DMG: none. Healing is Very High: a single-target
  burst of 40 to 110 every 6 s, boosted up to +100% by his Wound, plus
  Let Me See That (20 to 100 healing and up to 300 damage prevented per
  Q). Sustained healing on one ally is about 12 to 30 a second, close to
  what Isaac's Ray gives each ally, but on one target.
  Mobility is High: a 450 px leap to an ally every 6 s, plus Bloody Blur.
  CC: none. Resilience: low; he trades health for power.
- **Answers:** **Warden.** Shrug Off is a direct heal on every hit, so
  standing within 160 px of a chained prisoner frees one every 0.7 s. The
  leap gets him there. The future **Bruiser**: he takes the Wound it
  stacks on the Defender.
- **Combos:** Plague Doctor (the spec names him, with Wound). The
  Inversion core Purifies his banked Wound into Mend (10 Wound becomes 50
  healing a second). Suds' Frothy Cleanse can clear his Wound: a
  Defender plus Winger pair. Volgore's Berserk gains Wound, which
  Stitches can take off him. Cauterize detonates Wound into a blast on
  enemies. Fagan's Instant Gratification resolves it. Wound on Stitches
  is a reason for crewmates to heal the healer.
- **Engine work:** A "take this effect onto me" transfer verb (**S**). A
  leap to an ally (Isaac's Lifeline pull and `dashPlayer` exist) (**S**).
  Heal scaling from Wound (**S**). Overall **S**: the smallest of the
  eight.
- **Pillars:**
  - **Crunch:** serves strongly. How much Wound he can carry before he
    drops is his whole game.
  - **Comradery:** serves. He takes his crewmates' pain on purpose.
  - **Creative Builds:** serves. Wound becomes a resource.
  - **Clarity:** risk. A heal that also puts Wound on an ally can read as
    "Stitches hurt me". The Wound he gives needs his own colour or
    sparkle.
- **Open questions:** Should Let Me See That also take Poison (Venoxarid
  venom), not just Wound? Is self-Wound capped at 3 on Shrug Off right?
  Is putting Wound on allies acceptable at all (Comradery), given the
  heal is always a net gain? **Is he enough healer for a crew?**
  Answered (human, 2026-11-29): he needs more healing. The leap heal is
  now 40 to 90 every 6 s (was 25 to 60 every 8 s) and Let Me See That
  heals 10 per Wound stack it moves (at least 20). That is about 12 a
  second on one ally, up to about 30 with his own Wound high, against
  Isaac's 8 to 38 to every ally within 300 px. He stays a single-target
  healer; ArenaSim should check a crew with him as its only Winger once he
  is built. Bloody Blur at 5 Wound is +100%
  speed for 3 s (about 1500 px), a Playmaker-sized burst of mobility,
  paid for in health: acceptable?
- **Status:** Proposed
- **Where:** `docs/design/KIT_PROPOSALS.md`, `docs/design/CHARACTER_CONCEPTS.md`,
  issue #114

## 2026-11-29: Proposed kit: Lilith (I1, issue #114)
- **Decision (the kit):** Lilith, Winger. 220 health, 265 speed. A
  temptress whose blessings ride on sin: allies heal by hurting debuffed
  enemies, and enemies who are healed are Cursed. Her bond turns an ally's
  hits into Weakened, and snapping it tears the buffs off a pack.
  - **Passive, Original Sin:** range 350. An ally who damages a debuffed
    enemy gains +1 Mend (once a second per ally, at most 2 stacks from
    Original Sin, so 10 health a second). An enemy who is healed gains
    Cursed (it blocks buffs) for 3 s, refreshed rather than added, at
    most once every 2 s per enemy. (Review fix: Cursed extends by
    default, 8 s per application, so a pack healed every 2 s would have
    built up Cursed without end.)
  - **LMB, Serpent's Whisper (auto-attack):** a wave toward the target.
    Range 260, a 50° cone, every 650 ms. It heals the lowest-health ally in
    the cone or within 200 px of her for 10, and enemies hit gain +1
    Vulnerable (Lilith adds at most 2 stacks).
  - **RMB (hold), Forbidden Fruit:** charge 0.3 to 1.5 s, cooldown 9 s.
    Radius 140 to 300. Allies gain +2 Mend, and Blessed for 2 s at full
    charge. Enemies gain Cursed (3 s) and Doomed (4 s).
  - **Q, The Lovers:** cooldown 14 s, on an ally within 500 px, an 8 s
    bond. 50% of healing either of them receives echoes to the other. An
    echoed heal does not echo again (proc depth 1; review fix: otherwise
    each heal bounces back and forth, 50%, 25%, 12% and so on, and the
    pair is healed twice over).
    The bonded ally's hits give the enemy +1 Weakened (once a second).
    Lilith's hits give the ally +1 Empowered (once a second, at most 3).
    **Reactivate:** every enemy on the line between them (60 px wide) has
    its buffs Corrupted, and the bond breaks.
  - **LSHIFT, Veil of Night:** cooldown 10 s. For 2 s she is untargetable,
    with +80% speed, and leaves a trail that lasts 2.5 s. Allies who enter
    it gain Stealth for 2 s, and enemies gain +1 Slow, once each per Veil.
    (Review fix: the trail is a chain of zones; entering each one would
    have added Stealth time (it extends) and stacked Slow toward a full
    stop.) When she reappears, allies within 200 px gain +1 Mend.
- **Departs from concept:** (1) **No Wound on enemies.** The concept's
  passive and Forbidden Fruit Wound enemies, and Wound on an enemy is
  damage, which a Winger may not have. The passive's enemy side becomes
  Cursed (on a healed enemy, which blocks the rally's buffs), and the
  Fruit gives enemies Cursed and Doomed instead of Wound. (2) Caps on the
  passive's Mend: uncapped, three allies could stack 10 Mend each (50 a
  second), far above Isaac. (3) Serpent's Whisper also heals near her,
  not only in the cone, because allies are rarely in a cone aimed at
  enemies. (4) Blessed is 2 s and only at full charge: the base 8 s
  blocks every debuff, which is far too strong.
- **Archetype check:** No DMG: none. Vulnerable (at most 2 stacks) is a
  DMG-tagged setup, flagged as with Eliana. Healing is Very High: about 15
  a second to one ally from LMB, 10 a second to each ally from the
  passive while they attack debuffed enemies, a 60 Mend burst and the
  shared heals. That is close to Isaac, not above his 5-enemy Ray.
  Mobility is High: Veil covers about 550 px in 2 s. CC is Mid: the
  trail's Slow and the Corrupt on the snap (Berserk becomes Stunned).
- **Answers:** **Warden.** Serpent's Whisper is a direct heal, so it frees
  prisoners. Mend ticks do not, today (see engine work). **Channeler**
  (backup): Cursed blocks a finished rally's buffs if the heal lands first,
  and snapping The Lovers through a rallied pack Corrupts its Berserk into
  Stunned. **Diver** (backup): the trail's Slow catches it, which counts
  as long as Slow does.
- **Combos:** Battery (the spec names her): Conduit and The Lovers' shared
  heals. Original Sin pays off when the crew applies debuffs: Mina's
  Vulnerable, Nyx's Weakened. Doomed from the Fruit keeps them on, and it
  pairs with Volgore's Bellow. The Lovers bonded to Mordryn gives Weakened
  on every cleave and Empowered from her. The Inversion core also
  Corrupts, so the snap is a mini Inversion.
- **Engine work:** The bond is close to existing code: Isaac's Blessing
  already echoes 50% of heals, and `fxTether` and `linkId` exist (**S**).
  Corrupt along a line (`enemiesInLine` plus `corruptBuffs`) (**S**).
  Untargetable movement, using Wade's intangible state (**S**). The trail
  as chained zones (**M**). Overall **M**.
- **Pillars:**
  - **Crunch:** serves. When to snap the bond.
  - **Comradery:** serves. Allies heal by fighting, and the bond rewards
    both of them.
  - **Creative Builds:** serves. She reads debuffs and can be Cursed.
  - **Clarity:** risk. **She plays a little like Isaac** (a cone at
    enemies that heals allies). Her single lowest-health target and
    Vulnerable must read as different from his area heal and Slow.
- **Open questions:** Is dropping Wound on enemies acceptable, or should
  it come back on the condition that it only follows enemy heals? Should
  The Lovers work on any ally, or only one within sight? Should Mend
  ticks free Warden prisoners (an engine rule that affects all Mend
  kits)?
- **Status:** Proposed
- **Where:** `docs/design/KIT_PROPOSALS.md`, `docs/design/CHARACTER_CONCEPTS.md`,
  issue #114

## 2026-11-29: Proposed kit: MILES (I1, issue #114)
- **Superseded** by "MILES types his kit" (2026-12-25).
- **Decision (the kit):** MILES (Multifunctional Intelligent Logistical
  Entity for Security), the Overmind, Winger. 210 health, 260 speed. A
  network intelligence that pings enemies to bank Mend, then uploads
  itself into an ally anywhere on the map to deliver it, doubled.
  - **Passive, Overclock:** Mend on allies within 300 px of MILES (not on
    MILES himself) ticks twice as fast (every 0.5 s, for half the time).
    One application heals the same total, sooner. But adding a stack
    refreshes Mend's time (`StackBehavior::Stacks`), so Mend that keeps
    being reapplied heals **twice as much per second**: Overclock doubles
    sustained Mend near him. (Review correction: "the same total, sooner"
    held only for a single application. Not on himself: his pings keep 3
    Mend on him, and doubled that was 30 a second of self-healing.)
  - **LMB, Black Hat (auto-attack):** a data ping at the target enemy.
    Range 340, every 650 ms, no damage (it counts as a hit). Each hit
    gives MILES +1 Mend (at most 3 stacks from pings). Every 4th ping on the
    same enemy Confuses it for 1 s.
  - **RMB (hold), Exploit:** charge 0.4 s per stack, up to 2.0 s, cooldown
    9 s. The ally nearest the cursor (within 450 px), or himself, gains +1
    to +5 Haste and +1 to +5 Mend by charge, and a direct heal of 5 per
    stack on release. (Review fix: the Answers section proposed this
    heal for the Warden but the kit text left it out. Drop it if Mend
    ticks are made to free prisoners.)
  - **Q, Man-in-the-Middle:** cooldown 14 s, on an ally within 450 px.
    It doubles their Mend (at most 8 stacks) and their Haste, and MILES
    gains Resonance. Passive: with Resonance, his next Radiate moves all
    his buffs (Empowered, Fortified, Guard...), not only Mend, then uses
    up the Resonance.
  - **LSHIFT, XSS / White Hat:** cooldown 18 s. **Global**, on an ally
    picked by the cursor or by clicking their crew frame. A 0.6 s upload
    (he can be interrupted), then MILES enters the ally and rides them for
    up to 4 s (press again to leave early). He is untargetable while
    inside. On entry he Radiates all his Mend to them. Each second inside,
    they gain +1 Mend (at most 3 stacks from this) and 1 debuff is
    cleansed. He comes out beside them.
- **Departs from concept:** (1) **Possession moves from LMB to LSHIFT**
  and merges with XSS. A possession on a repeating auto-attack does not
  work, and XSS ("enters the network and exits near an ally") and White
  Hat (enter an ally) are the same fantasy, so XSS becomes a global White
  Hat. (2) **Black Hat on enemies becomes the auto-attack**: pings,
  with a Confuse every 4th hit. "Overclock applies to Wound on the
  target" is dropped: speeding up Wound is damage. (3) Leaving no longer
  Radiates the ally's Mend back to him. Taking the heal away works
  against Comradery. (4) Caps (8 Mend from Man-in-the-Middle, 3 from
  pings), and an upload time on the global jump.
- **Archetype check:** No DMG: none. Healing is Very High, with the
  biggest single-target burst in the cast: Exploit's 5 Mend doubled to 8
  is 40 a second for 6 s (80 a second for 3 s with Overclock), 240 total,
  on 9 s and 14 s cooldowns, using both buttons on one ally. That is above
  Isaac's burst but below his sustained area heal. Watch it in the sim.
  **Mobility** is the conflict: a global jump makes him faster across the
  map than any Playmaker (Very High). The 18 s cooldown, the 0.6 s upload
  and "only to an ally" are the mitigations; this is flagged as an
  archetype risk. CC is Mid: a 1 s Confuse every 2.6 s on one target.
- **Answers:** **Channeler** (backup): the Confuse interrupts a rally.
  **Warden:** weak today. All his healing is Mend, and **Mend ticks do not
  free prisoners** (only `healPlayer` heals do). He needs either that rule
  changed or a direct heal: proposed, Exploit's release heals 5 per stack
  directly. Divers: he has no answer (Confused does not catch one).
- **Combos:** Battery and Courier (the spec names him for both): Radiate
  and doubling. Nyx: her kit has unbuilt "Miles clauses" in Plague Bringer
  and Nanite Cloud, waiting for someone who can possess. A Playmaker and
  a Winger can share a crew, so those clauses can be built with him.
  Exploit's Haste extends Mordryn's Demon. The Stasis core freezes Mend
  timers, which works against Overclock (a real choice). Fagan's Instant
  Gratification resolves the banked Mend at once.
- **Engine work:** The global ally ride: Nyx's Become the Swarm is the
  precedent, plus picking a target from the crew frames (**M**). A
  per-area Mend tick rate in `EffectManager` (**S/M**). Radiate, and
  Radiate everything with Resonance (**S**). Overall **L** (the global
  jump, the ride and the network UI).
- **Pillars:**
  - **Crunch:** serves. Who to upload into, on an 18 s cooldown.
  - **Comradery:** serves strongly. The cross-map rescue is the Winger
    "arrive in time" moment from `specs/enemy-roles.md`.
  - **Creative Builds:** serves. Doubling and Radiate hooks.
  - **Clarity:** risk. Where MILES is while he is inside an ally must
    show on the ally and on the crew frames. **Name clash:** "Overclock"
    is also the Striker signature talent in `specs/infusion-builds.md`;
    one of them needs renaming (suggested: the talent becomes "Redline").
- **Open questions:** Is a global jump acceptable for a Winger given the
  mobility maxima? Should Mend ticks free Warden prisoners? Which keeps
  the name "Overclock"? Does riding inside an ally overlap Nyx too much
  (she rides allies and enemies too)?
- **Status:** Proposed
- **Where:** `docs/design/KIT_PROPOSALS.md`, `docs/design/CHARACTER_CONCEPTS.md`,
  issue #114

## 2026-11-29: Fagan is a Playmaker whose relics are short-lived tools
- **Decision:** The concept (`docs/design/CHARACTER_CONCEPTS.md`) has Fagan
  swap between three relic stances, each in a different archetype, and
  lists him under "probably won't work". A human chose: Fagan is a
  **Playmaker**, and his relics are **short-lived tools** he pulls out for a
  few seconds, not a stance picked once per match. Rejected: lock in one
  relic at select ("seems annoying"). His kit proposal (#114) works out
  which relic effects stay, within the Playmaker's limits (no damage).
- **Pillars:** Creative Builds (a relic per moment, not per match) and
  Strategic Crunch (when to spend a relic). It trades against the concept's
  three-archetype Fagan, which would break "one per archetype" (Comradery).
- **Status:** Accepted (requested by a human)
- **Where:** `docs/design/CHARACTER_CONCEPTS.md`, issue #114

## 2026-11-29: City civilians carry and drop props (#57)
- **Decision:** Bake the grandma, kid and businessman GLBs as animated
  civilian sprites. On their first scare, civilians leave their carried
  objects on the street for the rest of the match. Their existing flee AI
  and infusion rolls on death still apply.
- **Pillars:** Clarity serves. The shawl, cap and business clothes identify
  the civilians, and dropped groceries and accessories have the look of
  scenery. Strategic Crunch serves through the existing choice to spend
  time chasing infusion loot. Creative Builds & Dynamic Play serves
  through the city's distinct encounters and its existing infusion drops.
  Comradery in Competition is neutral.
- **Why:** The objects make the moment a civilian panics visible. They
  are decorative, so approaching a civilian does not grant loot.
- **Check:** The client showed all five props on the ground after the three
  civilians fled. The unladen grandma and businessman still score as a
  look-alike pair from behind in the silhouette check.
- **Status:** Built, needs review
- **Where:** `tools/sprite_forge/actors/_civilian.py`, `EnemySystem.cpp`,
  `ServerGameState.cpp`, `ArenaView.cpp`. [In-game frames](../prototype/civilian_props.png).

## 2026-11-29: The Venoxarid Warden and its prisoners: free them (F2, issue #108)
- **Decision:** Two new kinds, drawn with their baked sheets (no new art
  spend): the **Warden** (1400 health, slow, a chain-yank swing) and its
  **withered prisoners** (2 / 3 / 4 by round), which trail it on chains
  drawn link by link from its hip to their collars. Prisoners are not
  enemies: nothing targets, hits, selects or counts them, and they are
  never hurt (not even by the damage over time they carry). While any
  prisoner is chained the Warden takes **5%** of every hit (grey
  "glanced" numbers, "CHAINED" over it) and **every debuff put on it moves
  down a chain onto a prisoner** (a tether shows where). **A hero's heal
  frees a prisoner**: a heal that lands on anyone (the healer included)
  within 160 px of a chained prisoner frees the nearest one, one per heal;
  pickups don't count. A freed prisoner drops 4 scrap and, 35% of the
  time, an infusion of the territory's genus, then flees for 2.6 s and is
  gone (a human's answer: "drop something and flee"); its freer scores
  20. With no prisoners left the Warden is **EXPOSED**: debuffs stick and
  hits land in full. If the Warden dies first, its prisoners flee with no
  gift. It is the Winger's question in F6 from round 1, so every
  archetype now has one. Shift+F11 spawns one where you aim; `ArenaSim
  --warden` runs trials; a Winger bot walks to the nearest prisoner and
  heals there.
- **Pillars:** Comradery serves strongly: the Winger opens it and the
  crew's damage finishes it. Done when met (ArenaSim, 10 seeds,
  `--warden`): with the full crew 88% of Wardens were killed, in 16 s,
  exposed 7 s after they came; with Isaac idle only 19% were killed, in
  55 s, exposed after 49 s. Crunch serves (free them or chip at 5%).
  Clarity serves (chains, CHAINED / EXPOSED, glanced numbers, the tether
  as debuffs move; checked in the client). Creative Builds: any healing
  infusion lets another archetype answer it.
- **Why (departures from the spec):** **Buffs do not free prisoners**,
  only heals: with buffs counting, Suds' auto-attack (+3 Guard on allies
  in each splash) freed 80% of prisoners with no Winger, so the Warden
  was no longer the Winger's question. **One prisoner per heal**: they
  trail 40 px apart, so a heal splash freed all of them at once.
  **Prisoners are immune to their debuffs' damage**: the moved Wound and
  Poison killed them, which exposed the Warden without anyone freeing it.
  Purifying a prisoner (the spec's second answer) is not built: no kit
  can target one yet. The damage reduction went from the first guess of
  85% to 95%: at 85% the crew killed most Wardens without exposing them.
- **Status:** Built, needs review
- **Where:** `EnemySystem` (prisoners, `freePrisonersNear`),
  `AbilitySystem` (shield, debuff transfer, heal hook), `EffectManager`,
  `MatchDirector::onPrisonerFreed`, `ArenaView.cpp` (chains, clips,
  labels), `CrewPilot.cpp`, `tests/test_warden.cpp`, `ArenaSim --warden`

## 2026-11-29: The Venoxarid Diver: catch it (F1, issue #107)
- **Decision:** A new enemy kind, the Venoxarid Diver, drawn with its baked
  sheet (`VenoxaridDiver`, from the assassin model; no new art spend). It
  **stalks** 780 px beyond the crew (past a hero's 640 px sight), circling
  slowly. Every 7 s (5 s for the first) it picks the hero within 1150 px
  who is most alone (distance to the nearest crewmate, up to 800 px) or
  most hurt, **marks** them for 1 s (a red ring closing on their feet and
  "! DIVER !" over them, drawn even when the Diver is in the fog), then
  **leaps** (0.45 s, homing) and **mauls**: 20 on landing, then 22 every
  second on their back until it is caught or they go down; then it slinks
  off to stalk again. **Hits and effects do nothing** ("IMMUNE" in grey;
  nothing but a catching effect even applies). **Any control catches it**,
  killing it on the spot ("CAUGHT!", credited to whoever did it): stun,
  snare, grab, knock-up, a real shove or pull (a hit's nudge does not, as
  for the Channeler), and **Slow** (a human's answer, "for now": easy to
  reverse in `EnemySystem::diverCaughtBy` and `AbilitySystem::applyToEnemy`).
  It joins F6's questions from round 2 (the Playmaker's, with raids and
  strays). Shift+F2 spawns one where you aim; `ArenaSim --diver` runs
  trials. Bots: a Playmaker goes for a Diver on a crewmate from 900 px,
  a Defender or Winger from 450 px, Strikers leave it; nobody swings at a
  stalking Diver.
- **Pillars:** Comradery serves strongly: it punishes wandering off alone
  and is answered by a teammate, mostly the Playmaker. Done when met
  (ArenaSim, 10 seeds, `--diver`): with the full crew, Divers downed 0.2
  heroes a match and dealt 954 damage; with Zephyr idle, 2.9 heroes and
  2116. With the role-aware CPUs merged since (#140, much better healing)
  the gap in downs shrinks (0 vs 0.2 a match) but the damage gap holds
  (640 vs 1478); with all four questions the crew won 10/10 (F6 had been
  7/10 with the old bots). Crunch serves (a 1 s warning to group up or get control ready).
  Clarity serves (mark, warning, IMMUNE, CAUGHT, all checked in the
  client). Creative Builds: any control from any kit or infusion answers
  it; with Slow counting, many builds do, which **weakens** it as a
  Playmaker question (the human's trade-off, noted to revisit).
- **Why:** Spec departures: it marks the most alone **or** most hurt as
  the spec says, but by one score; it shreds on a 1 s tick with a landing
  hit; it has 200 health only for display. In full matches (F6) it came
  2.7 times a match, was always caught, and downed 0.1 heroes a match:
  with a full crew it is a scare more than a threat, which is right for a
  question the crew can answer. Its stalk does not path around terrain.
- **Status:** Built, needs review
- **Where:** `EnemySystem::updateDiver`, `AbilitySystem` (immune hits,
  effect filter), `ArenaView.cpp` (clips, mark, CAUGHT), `CrewPilot.cpp`,
  `tests/test_diver.cpp`, `ArenaSim --diver`

## 2026-11-29: Every Defender has a taunt
- **Decision:** A human asked that every Defender have a taunt. Each
  Defender's taunt goes on an existing ability that already fits it, not a
  new slot: **Volgore's Ferocious Bellow** (12 s) now taunts every enemy it
  snares, and **Suds' Round's On Me!** (10 s) taunts everything each of its
  six brews splashes. A taunt lasts 3 s (`DEFENDER_TAUNT_MS`) and works as
  E1 set out: the enemy fights the Defender for its duration, and the
  Defender's threat is lifted 10% above the top, so they keep it until
  someone out-threatens them. A taunted enemy's aggro diamond gets a white
  edge, and the target plate says "TAUNTED BY SUDS" ("TAUNTED BY YOU").
  Kit text updated (it departs from the Character Concepts doc).
- **Pillars:** Comradery serves: the Defender protects the crew on purpose
  instead of by being nearest. In ArenaSim (10 seeds, no enemy questions),
  of the time enemies were not on their hardest hitter, 90% was on a
  Defender (61% before); Gravon lost 157 health a match (243) and Zephyr
  178 (256). Crunch serves (when to spend the taunt is a choice: Suds' is
  also his burst of brews). Clarity serves (white edge, plate text).
  Creative Builds neutral to slightly positive (taunt plus Guard and
  Wound on Suds' brews; plus Snare and Doomed on Volgore's bellow).
- **Why:** The bellow is a natural challenge, and "the round's on me"
  calls everyone over; both are AoE, the Defender's way. Rejected: a new
  taunt button (the kits have no free slot) and a passive "every Defender
  ability taunts" (it would make the taunt free and constant, removing
  the choice). Future Defender kits (I1/I2) need one too.
- **Status:** Accepted (requested by a human) for "every Defender has a
  taunt"; the choice of abilities and the 3 s are Built, needs review
- **Where:** `CharacterKits.cpp` (Suds, Volgore), `AbilitySystem::tauntEnemy`,
  `EnemyFlags2::Taunted`, `ArenaView.cpp`, `ArenaHud.cpp`, `tests/test_threat.cpp`

## 2026-11-29: Raids bring enemy questions (F6, issue #119)
- **Decision:** The match director now mixes the built enemy questions
  into the swarm (`Arena::QUESTIONS`): the Behemoth (the Defender's), the
  Channeler (the Playmaker's) and the Juggernaut (the Striker's). Every
  ship raid (every 45 s in a round) brings one, and a second with chance
  0 / 35% / 70% by round; a stray pack (repair noise, dawn ambush, the
  boss fight's top-ups) brings one with chance 20 / 30 / 40%. At most 3
  are alive at once, never the same question twice in a row nor twice in
  one pack. The Behemoth comes with raids only (it marches on the hull)
  and **not before round 2**. The Channeler stands 110 px behind its pack
  (away from the ship). Each arrival gets a banner that names it and says
  how to answer it ("A CHANNELER: interrupt its rally: stun, shove,
  grab"), coloured like the question. Questions keep their own tuning (no
  round health scaling): the round scales how many come. The Diver (F1)
  and the Warden (F2, the Winger's question) join the table when built.
- **Pillars:** Strategic Crunch serves strongly: in ArenaSim (10 seeds,
  Suds, Gravon, Isaac, Zephyr) dead time fell from 388 s to 188 s a match
  (70% to 38% of fighting time) and the crew went from 10/10 victories,
  losing almost no health, to 7/10. Comradery serves: each archetype gets
  its moment 2.6 to 3.8 times a match. Clarity serves (each question is
  announced with its answer). Creative Builds neutral.
- **Why:** Without questions the match was nearly empty (Suds lost 118
  health a match). The round gate on the Behemoth came from the sim: in
  round 1 the hull is a 525-health wreck, its hull smashes do 105, and the
  crew is out exploring, so one round-1 Behemoth ended a match alone. All
  three remaining defeats are the ship falling (one to Behemoths, others
  to raids whose Channeler finished its rally). That is the pressure the
  questions are meant to add, but 7/10 for a full bot crew is on the hard
  side: the levers are `QUESTION_SECOND_CHANCE` and `QUESTION_MAX_LIVE`.
  **Departures:** the questions are Venoxarid kinds, so they also join the
  thug packs of other genera until those get their own; the Winger has no
  question until the Warden (F2) is built, so the issue's "every
  archetype" is not met yet. Stray packs are rare with this bot crew, so
  nearly all questions came with raids.
- **Status:** Built, needs review
- **Where:** `ArenaData.h` (`QUESTIONS`, tuning), `MatchDirector::addQuestions`,
  `ArenaClient.cpp` (banners), `ArenaSim` (the "Enemy questions" report,
  `--no-questions`)
## 2026-11-28: Show who holds aggro (E2, issue #118)
- **Decision:** Each enemy's state now carries the hero it is fighting and
  the top four entries of its threat table (rounded). Three signals:
  (1) over every enemy that is on a hero, a small diamond in that hero's
  crew colour (the archetype colour the crew frames already use:
  Defender steel blue, Striker red-orange, Winger aqua, Playmaker violet),
  left of its health bar's row; (2) a thin red ring on the ground under
  every enemy that is on you; (3) on the target plate, a row with "ON
  <HERO>" in that hero's colour ("ON YOU" in red, "ON THE SHIP",
  "CONFUSED", "IDLE") and your threat as a bar in your colour. The bar
  fills toward a white tick at what it takes to pull the enemy (its
  holder's threat x1.1); when you hold it, the tick is the runner-up
  ("YOU HOLD IT"), so a Defender sees how safe their hold is.
- **Pillars:** Clarity (the E1 gap: threat was invisible), in service of
  Comradery (a Defender can see what is loose and go get it) and Crunch
  (pull or peel is now a read, not a guess).
- **Why:** The ring under enemies on you is the strongest signal because
  it answers the question that matters most ("what is coming for me");
  it is thin and red so it reads apart from the selection rim (white),
  the hover glow (body red) and the Behemoth's winded ring (thick orange).
  The holder marker is a small diamond, not a line to the hero: a swarm of
  lines would bury the fight (Clarity, clutter). Crew colours are by
  archetype, not per player, because the crew frames already teach them
  and the role-locked lobby (A1, #95) makes them unique per crew; until
  then two heroes of one archetype share a colour (the plate still names
  the hero). The plate bar ignores proximity and Marked, which also move
  targeting slightly, and a taunt beats it outright; it is a guide, not
  the exact rule. Rejected: threat numbers over enemies (noise) and a
  full threat list on the plate (too much to read mid-fight).
- **Status:** Built, needs review
- **Where:** `NetworkEnemyState` (targetId, threat entries),
  `ServerGameState.cpp`, `ArenaView.cpp` (`drawEnemy`, `drawOverhead`),
  `ArenaHud.cpp` (`drawPlateAggro`), `ArenaDraw.h` (`crewRgb`)

## 2026-11-28: Threat tables replace nearest-player targeting (E1, issue #106)
- **Decision:** Each enemy keeps a threat table (up to 8 heroes). Damage
  adds its amount times the hero's threat multiplier: 1.5 for a
  Defender, times `Player::threatBonus` (1 by default, for infusions and
  kits to raise; nothing raises it yet). Healing adds half the amount
  healed (times the healer's multiplier) to every enemy fighting the
  healed hero (a human's answer). Threat halves every 6 s. An enemy
  fights the top of its table among heroes within its aggro range, or
  within 1200 px once they have threat on it. Nearer heroes get up to 15
  extra, so with no threat it still takes the nearest, and it switches
  only to a hero 10% above the current one. `EnemySystem::taunt` puts the
  taunter 10% above the top and keeps the enemy on them for the taunt's
  duration; afterwards the threat stays. Marked no longer makes a hero
  "look 60% closer": it counts their threat x1.5 + 30. Ship raiders keep
  to the ship until a hero has 40 threat on them or taunts them, which
  pulls them off the hull too (a human's answer: "ship first, threat if
  hit"), or until a hero stands in their way before they reach it. The
  Behemoth ignores threat; it fights whoever blocks it.
- **Pillars:** Strategic Crunch serves: burst on a fresh enemy pulls it
  onto you, so who opens on what is a choice, and a healer trades heals
  against attention. Comradery serves: the Defender's 1.5x makes holding
  enemies a service to the crew ("when I win, we win"). Creative Builds
  serves: `threatBonus` is the hook for threat builds, and Marked now
  stacks with threat instead of replacing it. Clarity weakens: threat is
  invisible. Nothing shows whom an enemy is after except its movement,
  and the direction decision (2026-11-27) asked for visible aggro. That
  is the next piece of work; it is not in this change.
- **Why:** The direction decision of 2026-11-27 asked for it. The decay
  half-life, the 10% switch margin (so enemies do not flip between two
  close heroes every frame), the proximity bonus and the raider
  threshold are first guesses. ArenaSim, 10 seeds, full crew: enemies
  that had been hit fought whoever hit them hardest 91% of the time;
  about a third of the rest was the Defender's 1.5x at work, the rest
  the switch margin and proximity. No kit taunts yet, so the taunt is
  covered by unit tests only. A Defender taunt is archetype work for a
  human to design. Side effects in the sim: per-hero damage taken barely
  moved (Isaac, the healer, already took the most: 1293 health lost
  before, 1382 after, with 1.83 and 1.67 downs). Behemoth trials went
  from 0/10 victories to 3/10, with 17 ship damage per Behemoth instead
  of 81.
- **Status:** Built, needs review
- **Where:** `include/Enemy.h`, `include/EnemySystem.h`,
  `src/EnemySystem.cpp`, `include/AbilitySystem.h`,
  `src/AbilitySystem.cpp`, `include/Player.h`, `include/ArenaData.h`,
  `tests/test_threat.cpp`, `tests/arena_sim.cpp`

## 2026-11-28: The Venoxarid Channeler: interrupt the rally (F4, issue #110)
- **Decision:** A new enemy kind, the Venoxarid Channeler
  (`specs/enemy-roles.md`, on the plan branch), drawn with its baked sheet
  (run/plant/channel/interrupted/rally): a hero-sized caster, 480 health,
  speed 120, a weak bolt (8 damage, 300 px) between rallies. Its pack is
  every fighter within 380 px (not civilians, the boss or other
  Channelers). Once a hero is within 520 px of the pack, it waits 1.5 s,
  walks to a spot 110 px behind the pack (away from that hero, at most
  2.5 s) and channels for 3 s. Any control or displacement interrupts the
  cast: a stun, a grab, a knock-up, confusion, a shove of 30 px or more,
  or an enemy knocked into it. A hit's nudge (under 30 px) and hitstop do
  not. Interrupted, it reels for 0.9 s and tries again 3.5 s later. A
  finished rally heals it and its pack to full and gives the pack
  Berserk (stun-immune), Empowered x5 (+75% damage) and Haste (+20%
  speed) for 8 s; the next rally waits 9 s. Two Channelers never cast at
  once, and a second starts at least 2.5 s after the first. In the
  client: a gold "RALLY" cast bar above its health, a gold ring on the
  ground that tightens as the cast fills, "INTERRUPTED" or "RALLIED!"
  above it, and its health bar always shows. Shift+F7 spawns one with
  four grunts where you aim; `ArenaSim --channeler` runs trials (a
  Channeler and four grunts 500 px out, the Playmaker bot goes for its
  cast).
- **Pillars:** Strategic Crunch serves: a 3 s window with a visible
  clock, and a Playmaker who spent their control on the pack has nothing
  for the cast. Comradery serves: the Playmaker's interrupt is their
  moment, and it saves the whole crew a Berserk, Empowered pack.
  Creative Builds serves: any control counts, from any kit (Suds' stun
  cone interrupts it too), including throwing an enemy into it, so a
  Defender's stun or a Striker's infusion stun is a real backup. Clarity
  mostly serves (the cast bar, ring and words read in a fight, checked
  in the client); it weakens slightly in that the rally's 380 px reach
  is not drawn, so who will be rallied is not telegraphed.
- **Why:** ArenaSim, 10 seeds: with the full crew 109 rallies began, 60%
  were interrupted and 37% finished (crew 10/10 victories). With the
  Playmaker idle, 189 began, 29% interrupted, 61% finished (8/10); with
  no Playmaker, 61% finished (6/10). Per Channeler that is 0.10 finished
  rallies with the Playmaker against 0.45 without, which meets the "done
  when". Departures from the issue, each from a run where the first
  version did not work: 240 health let the crew kill it before most
  casts began (4.6 s to kill), so it has 480. "Any displacement" counts
  only shoves of 30 px or more, because most hits nudge enemies and
  every hero interrupted it by accident. Empowered is x5, its most
  stacks, not the spec's x6, and Haste is one stack (+20%), not 25%.
  The plant spot is picked once, so a milling pack does not keep it
  walking. Only the "heal and enrage" rally is built; the spec's
  per-genus shield and ship-shot rallies are not. Slow does not
  interrupt (the spec's open question 1, for the Diver, is still open).
  ArenaSim's `--idle` now also clears an idle auto-attacker's attack
  order: before, an idle auto-attacker still swung. Re-checked F5 with
  it: with the Striker idle, 50% of Juggernauts are killed (40 s on
  average) against 89% (14 s), so F5's conclusion stands. Nothing spawns
  Channelers in a real match until F6 (#119); tune it against real raids
  then.
- **Status:** Built, needs review
- **Where:** `include/ArenaData.h`, `src/ArenaData.cpp`, `include/Enemy.h`,
  `include/EnemySystem.h`, `src/EnemySystem.cpp`, `src/ArenaView.cpp`,
  `src/ArenaHud.cpp`, `src/MatchDirector.cpp`, `include/NetworkProtocol.h`,
  `tests/test_channeler.cpp`, `tests/arena_sim.cpp`, `PLAYTEST.md`

## 2026-11-28: The Venoxarid Behemoth: hold it back or lose the hull (F3, issue #109)
- **Decision:** A new enemy kind, the Venoxarid Behemoth
  (`specs/enemy-roles.md`, on the plan branch), drawn with its baked
  sheet: 6000 health, slow (55), radius 44, a telegraphed two-fist smash
  (70 damage in a 100 px circle, 1.3 s wind-up, 2.6 s cooldown), 200
  score. It walks straight at the ship's hull and never chases anyone;
  its smashes on the hull hit 3x as hard (105 after hull armour, of 1500
  at tier 0). **Holding it:** a hero touching its front who *stands firm*
  (a Defender, or anyone with Guard, Fortified or Berserk) stops it, and
  it smashes them ("blocked" clip). Anyone else in its way makes it stop
  for one smash, which flattens them (stunned 1.2 s), and it walks over
  them; once it reaches the hull only a firm hero pulls it off. Held for
  3 s (wind-ups count) it is **Braced** for 3 s: it stops attacking and
  takes 3x damage ("braced" clip, a thick orange ring, steam, a warm
  tint), then walks on. It takes 15% of knockback, and knockback no
  longer cancels its wind-up (as for the boss). Its health bar always
  shows. Nothing spawns it in a normal match yet (F6, #119); Shift+F1
  spawns one where you aim, and `ArenaSim --behemoth` runs trials (the
  Defender bot body-blocks it).
- **Pillars:** Comradery serves: it is the Defender's question, and the
  Defender's hold is what gives the Strikers their burn window. ArenaSim,
  20 seeds, Behemoths walking in from 900 px: full crew (Suds, Gravon,
  Isaac, Zephyr) holds each for 12 s, kills 66% in 50 s, and the ship
  takes 37 damage per Behemoth; with no Defender (Gravon, Isaac, Zephyr)
  it is never held, none die, and the ship takes 514 per Behemoth.
  Strategic Crunch serves: holding costs the Defender a 70-damage smash
  every 2.6 s, so "how long can I hold before I must step out" is a real
  call. Creative Builds mostly serves: Guard, Fortified and Berserk let
  any hero hold it (Suds's Brew Toss hands out Guard), and knockback
  and stuns still buy time; **weakens slightly:** the Defender clause is
  an archetype check. Clarity: the blocked and braced poses, the ring and
  the steam read in the client; **weakens:** at its size its body hides
  the hero holding it (already flagged in the art decision of
  2026-11-27).
- **Why:** Departs from the issue in five ways, all found in ArenaSim:
  (1) Braced is a cycle (hold 3 s, then Braced 3 s) rather than "while
  held", to use both baked clips and to reward holding longer; (2) with
  2400 health the crew killed it before it reached the ship whether or
  not anyone held it, so it has 6000 (the party sim had it living 83 s
  unheld, 24 s held); (3) at first every hero held it just by standing
  in front, so only firm heroes hold; (4) Zephyr's gusts held it better
  than the Defender did, by pushing it back and cancelling every
  smash, so it shrugs off knockback; (5) heroes resting by the hull kept
  it off the ship forever, so only a firm hero pulls it off the hull.
  Enemies have no pathfinding: it slides along terrain like the raiders
  do, and on the arena map it can wedge from some sides (the trials use
  the four clear lanes). Health and ship damage are for F6 to tune
  against real raids.
- **Status:** Built, needs review
- **Where:** `include/ArenaData.h`, `src/ArenaData.cpp`,
  `src/EnemySystem.cpp`, `include/EnemySystem.h`, `include/Enemy.h`,
  `src/AbilitySystem.cpp`, `src/ArenaView.cpp`, `src/ArenaHud.cpp`,
  `src/MatchDirector.cpp`, `include/NetworkProtocol.h`,
  `tests/arena_sim.cpp`

## 2026-11-28: Kade's shot and mirror reach 400 px; mirror rings you can see
- **Decision** (a human's playtest): Kade's shot range and a mirror's
  reach go from 240 to 400 px (his attack range 390), so ricochets matter:
  one mirror nearly doubles his reach, a chain goes much further. Leaping
  in to drop a mirror now takes as long as the distance needs (1500 px/s,
  at least 150 ms) and the slam waits for him to land. The ring showing a
  mirror's reach was too faint to notice; it is now a 2 px line with a
  faint fill (3 px and brighter when the mirror is hovered or attack-move
  is armed).
- **Pillars:** **Creative Builds** decided it (mirror placement decides
  his reach); **Clarity** the rings. Trade: a chain of three mirrors can
  now reach about 1600 px; watch whether he can fight from too far away.
- **Status:** Accepted (requested by a human); built, needs review
- **Where:** `include/ArenaData.h` (`KADE_SHOT_RANGE`),
  `src/CharacterKits.cpp` (`LEAP_IN_SPEED`), `src/ArenaView.cpp`

## 2026-11-28: Kade's mirrors chain his shots automatically
- **Decision** (a human's idea): an enemy out of Kade's direct reach that
  a chain of his mirrors reaches counts as in range. Him to a mirror,
  mirror to mirror, the last mirror to the enemy, each hop at most 240 px,
  fewest hops first (`Arena::KadeMode::mirrorChain`, shared by the server
  and the client so they agree). He stays put, plants, and the shot
  ricochets through the chain into the enemy (300 ms stun), then hops.
  Hovering such an enemy draws the shot's path. The server allows 20 px of
  slack per hop for a target that stepped.
- **Pillars:**
  - **Creative Builds** decided it: where he sets his mirrors decides how
    far he can reach, so placing them becomes the skill of his kit.
  - **Clarity:** serves. The hover path shows the ricochet before he
    commits to it.
  - **Crunch:** serves. Mirrors are scarce (12 s charges), so a long
    chain is an investment that enemies can walk out of.
  - **Trades:** a set-up chain lets him shoot from very far and stay safe;
    worth watching with three mirrors in a line (up to four hops).
- **Status:** Accepted (requested by a human); built, needs review
- **Where:** `include/ArenaData.h` (`mirrorChain`), `src/CharacterKits.cpp`
  (`KadeKit::reachesBeyondRange`, the chain shot), `include/ClickOrders.h`
  (`ReachFn`), `src/ArenaView.cpp` (the hover path)

## 2026-11-28: Kade's auto-attack: plant, blast, hop; two leaps only to drop a mirror
- **Decision** (the human's corrections after playing the two-leap build):
  - His auto-attack is a ranged shot with a hop, like Kalista's: plant
    (200 ms), blast, hop 110 px (a ground click during the wind-up aims the
    hop instead of cancelling the attack).
  - **Dropping a mirror** is the only time he leaps twice: RMB on an enemy
    none of his mirrors reaches, with a charge ready (or a mirror placed
    with attack-move): leap in and slam it at the target's feet, then
    plant, blast the mirror into the target (500 ms stun), hop away.
  - An enemy within a mirror's reach, or no charge: plant, blast it
    directly (300 ms stun), hop. RMB on a mirror: plant, blast the mirror,
    on to the nearest enemy within its reach (300 ms stun).
  - A mirror's reach is his own (240 px, his attack range raised from 190
    to 230), so mirror then enemy roughly doubles his range; this also
    replaces the 180 px "near a mirror" check, which was far too short.
  - Mirror charges come back every 12 s instead of 5 s: fast enough that
    dropping one was not a choice.
  - The shot is drawn brighter and longer (10 px wide, 380 ms) with a
    muzzle flash; the human could not see it before.
  - Kept from the last round: a hero's own dash does not cancel its swing;
    El Presidente gets a throw-range ring for attack-move.
  - Each of his mirrors shows its reach (240 px) as a ring around it, for
    the Kade player only: faint always, bright on the mirror under the
    cursor and while attack-move is armed, so he can see who a mirror lets
    him shoot.
- **Pillars:**
  - **Strategic Crunch** decided the recharge: with 12 s charges, where
    to drop a mirror is a choice.
  - **Creative Builds:** serves. Mirrors placed by his autos feed his
    barrier and Full Release; shooting through mirrors stretches his reach.
  - **Clarity:** serves. A visible shot, and his movement reads as a
    ranged attacker's hop rather than constant leaping.
  - **Trades:** a short stun on every shot is still a lot of control on
    one target; watch it in playtests.
- **Status:** Accepted (requested by a human); built, needs review
- **Where:** `src/CharacterKits.cpp` (`KadeKit::autoShot`, `blastMirror`,
  `hop`, `placeHeldMirror`), `include/ArenaData.h` (`CHARGE_MS`,
  `KADE_SHOT_RANGE`)

## 2026-11-28: El Presidente and Kade become auto-attackers (issue #101)
- **Decision** (a human's design notes from playtesting, captured in full in
  `specs/autoattack-presidente-kade.md`):
  - **El Presidente.** Lucha Libre is his auto-attack: RMB on an enemy, he
    walks up and locks it in a tie-up (standing, not lifted overhead; both
    move at 55% speed). Holding a foe, RMB on another enemy or attack-move
    to a spot throws it with **Látigo**: a whirl that knocks back everyone
    near (240 ms), then an Irish whip: the foe runs (520 px/s, up to 420
    px) until it hits something. The first creature hit is Stunned 1.2 s;
    the foe flips and knocks up everyone else within 90 px.
  - **Pesado (W)** is a Sion-style run: held, he runs toward the cursor
    (turning 150°/s), building from 230 to 540 px/s over 1.3 s (2.4 s when
    carrying). No cooldown, held as long as you like. The first enemy he
    runs into is picked up (keeping 60% of his speed); carrying, everyone
    he runs through is knocked up. Letting go while carrying throws them
    straight ahead (Látigo). W while holding a foe from Lucha Libre picks
    them up and runs. While running he can still throw (RMB, attack-move)
    and Grande Rana Bomba (LSHIFT). The old Bomba is gone.
  - **Grande Cajones (Q)** is a chest chop on one enemy (under the cursor,
    else his attack target, within 120 px) instead of a cone; it refuses
    with nobody there. Abrazo de Oso, El Splash de Rana and Grande Rana
    Bomba are unchanged.
  - **The action bar shows the form**: holding a foe, each button's name
    and tooltip are the move it now does.
  - **Kade.** His auto-attack is an uncharged Focused Blast at the enemy;
    RMB on one of his mirrors bounces it off into the nearest enemy (it
    does not follow the glass). Mirrors are set with attack-move: A shows
    his reach and a ghost mirror; LMB down pins it, holding turns the glass
    (the old hologram), letting go sets it and fires a shot off it into an
    enemy in reach. Charges unchanged.
- **Pillars:**
  - **Creative Builds** decided most of it: both kits keep what made them
    distinct (Presidente's grapple chain, Kade's mirror geometry) inside
    the auto-attack controls instead of flattening into a basic hit.
  - **Clarity:** serves. The tie-up and carry read as wrestling holds, the
    whip shows where the foe is going, Kade's ghost mirror shows where it
    will stand.
  - **Crunch:** serves. Pesado's ramp makes committing to a run a choice;
    Kade spends charges for each mirror.
  - **Comradery:** neutral. Playmaker setups (stuns, knock-ups) are for the
    crew to cash in.
  - **Trades / open:** the tie-up and the run carry use placeholder poses
    until the human adds the wrestling animations (the foe stands in front
    in the tie-up; chest height while carried). The hold timer (3.8 s)
    still runs while carrying, so a long run can lose its foe. Kade's
    leap-back idea is not built (spec, open questions). In ArenaSim
    (Presidente, Kade, Suds, Wade): victory, no deaths; Presidente top
    scorer with 43 kills; Kade 0 kills, as a Playmaker without base damage.
- **Status:** Accepted (requested by a human); built, needs review
- **Where:** `src/CharacterKits.cpp` (`PresidenteKit`, `KadeKit`),
  `src/ArenaData.cpp` (`attackRange`, `attackMoveCasts`,
  `alternateAbility`), `src/AbilitySystem.cpp` (`primaryPress`, mirror
  targets, casts during a channel), `src/ClientPrediction.cpp`,
  `tests/test_auto_attack.cpp`

## 2026-11-28: Playtest three: the target is outlined, hover glows, both can show
- **Decision** (from a human's third playtest):
  - **The selected target has a true outline**: a white line of light
    around its silhouette, drawn by an edge shader that lights only the
    band just outside the sprite (`PresentationLayer::outlineCallback`).
    The body itself is untouched. Last round's whole-body white light read
    as "biofluorescent" and is gone.
  - **Hover and selection are separate and can show together.** Under the
    cursor an enemy's whole body glows red (a crewmate's green); the
    selected one has the rim. Hovering your target shows both.
  - **No rings at the feet** for the target or the enemy being attacked:
    noise once the rim exists. Attacking a new enemy (RMB, attack-move's
    pickups) selects it, so the rim always marks what you are hitting.
- **Pillars:** Clarity decided it: one glance tells you what a click would
  hit (red glow) and what you are on (rim), without extra marks on the
  ground.
- **Status:** Accepted (requested by a human); built, needs review
- **Where:** `src/PresentationLayer.cpp` (`outlineCallback`),
  `src/ArenaView.cpp` (`drawSprite`, `SELECTED_RIM`),
  `src/ClientPrediction.cpp` (attacking selects)

## 2026-11-28: Playtest two: a bigger click box, a standard cursor, a white rim on the target
- **Decision** (from a human's second playtest):
  - **The click box is bigger than the body**, and a box rather than an
    ellipse: 4.5 radii tall (at least 70), plus 40 px either side and 24 px
    above and below. Clicks in the gaps between an enemy's arms attack it.
    In a crowd the body whose centre is nearest wins.
  - **One standard cursor.** The circular reticle is gone: the cursor is
    the system arrow, replaced by the game's sword over an enemy and by the
    attack-move reticle while A waits for its click (the arrow is hidden
    then, so only one cursor shows).
  - **The selected target gets a strong white rim light** (enemy or
    crewmate; additive, alpha 215, because additive light scales with the
    sprite's own colour and the Venoxarid bodies are dark), and its ring at
    the feet is white with a dark edge instead of a thin gold line. The red
    hover light wins while the cursor is on it.
  - **Quits are logged** (window closed, or a Quit button), so a window
    that vanishes can be told apart from a crash.
- **Pillars:** Clarity decided all three. Trade: with a box this generous,
  an RMB meant for the ground right beside an enemy attacks the enemy.
- **Status:** Accepted (requested by a human); built, needs review
- **Where:** `include/ClickOrders.h` (`pickFoe`, `PICK_*`),
  `src/ArenaHud.cpp` (cursor), `src/ArenaView.cpp` (`SELECTED_LIGHT`)

## 2026-11-28: Click-to-move after the first playtest: paths, minimap, hover, generous picking
- **Decision** (from a human's playtest of the controls below):
  - **Path finding.** Click orders walk around the ship, rocks and cliffs:
    a grid A* (24 px cells, capped search) run only when the straight line
    is blocked, pulled tight to a few corners. A click on something solid
    walks to the nearest open ground. Chases re-plan at most every 20
    ticks once the target has moved 48 px. CPU players use the same paths.
  - **RMB on the minimap** walks to that spot; A then a minimap click
    attack-moves there. Nothing on the minimap is picked or selected.
  - **Hover feedback.** The creature under the cursor gets a warm red rim
    light (a crewmate a green one), and over an enemy the cursor becomes a
    sword. What is highlighted is exactly what a click picks.
  - **Generous picking.** Clicks pick a creature's whole body (from its
    feet up about 3.5 radii, plus 26 px either side and 18 px above and
    below), not a small circle at its feet, so a click near an enemy means
    the enemy, not the ground beside it.
  - **Your target dies, you stop.** (It already ended the attack order;
    the misses the playtest saw were clicks that fell on the ground next
    to the enemy, so this is fixed by the picking.)
  - **HUD clicks stay on the HUD**: a press while the mouse is over HUD
    (crew frames, menus) is no longer also an order in the world.
- **Pillars:**
  - **Clarity** decided it: you see what you are about to click, and the
    cursor says "attack" before you do.
  - **Crunch:** serves. No dead time pushing into the ship's hull.
  - **Comradery, Creative Builds:** neutral.
  - **Trades:** the rim light is additive brightening, not a true outline
    (sprites go through ImGui's fixed shader); a real outline needs a
    shader. Picking a whole body means a click into a crowd picks the
    nearest body, not the ground behind it.
- **Why:** the human's playtest: straight-line walks into the ship, no
  minimap clicks, no hover feedback, and clicks near enemies that walked
  instead of attacking. In the bot match Gravon went from 22 swings and 7
  kills to 62 swings and 35 kills once paths stopped him snagging on
  terrain.
- **Status:** Accepted (requested by a human); built, needs review
- **Where:** `include/PathFinder.h`, `include/WalkBlocker.h`,
  `include/ClickOrders.h` (`pickFoe`, `walkTo`), `src/ClientPrediction.cpp`,
  `src/ArenaView.cpp` (rim light), `src/ArenaHud.cpp` (`drawSwordCursor`);
  branch `playtest-controls-clarity`

## 2026-11-28: League-style controls: auto-attacks, click to move, attack-move, a selected target
- **Decision** (builds the human's 2026-11-27 "Core gameplay direction",
  item 2, and the targeting part of item 3; issues #88 C1/C2 and parts of
  C3/C4, #89 D1):
  - **Auto-attack framework (server).** For kits with an auto-attack, slot
    0 no longer fires on the button: the client names an enemy
    (`ClientInput.attackTargetId`) and the server swings at it whenever it
    is in range (plus 30 px of slack) and ready, until the target changes.
    Each kit says when its hit lands (`Kit::attackReleaseMs`: Gravon's
    sweep, Nolan's frame-2 kick; the rest land at once). Before that point
    a new target, a stun or (classic) a move order cancels the swing: what
    it scheduled is dropped, the attack is not spent, clients cut the
    animation (`AttackCancelled`). Shots and lobs aim where the target
    will be (`Kit::attackTravelMs`). The swing faces its target, not the
    cursor; abilities still aim at the cursor.
  - **Nine kits converted** with ranges a little inside what each LMB
    reaches: Suds 380, Gravon 115, Isaac 215, Jeff 420, Zephyr 330, Mina
    400, Volgore 90, Nolan 100, Wade 72. Their attack code is unchanged.
  - **Not converted: Kade, El Presidente, Nyx.** They keep the pressed,
    cursor-aimed LMB in both schemes until #101 (C5) is approved by a human.
  - **Classic controls (default)**, with League as the baseline: RMB walks
    (held: steers) or attacks the enemy under it; A then LMB attack-moves
    (fights the nearest enemy within range + 110 on the way, then carries
    on); S stops; W is the old RMB ability; WASD does nothing. Moving right
    after a swing lands is free (the animation cancel). A walk that makes no
    progress for 0.75 s is dropped (no path finding yet). Through its own
    wind-up the hero holds still and keeps the target, so a target stepping
    away does not cancel a committed swing.
  - **Modern controls**: WASD, LMB attacks the enemy under the cursor, the
    selected one, or the nearest in reach; a swing roots you until 150 ms
    after it lands (no cancelling). Esc → Settings → Controls switches;
    saved in settings.ini.
  - **Targeting (D1)**: a selected target with a gold ring (green on an
    ally), a target plate under the status bar (name, health and shield,
    every effect with stacks and a clock sweeping down). Classic: LMB
    selects (ground clears) and attacking selects. Modern: LMB selects what
    it attacks. Tab cycles the enemies within 700 px, nearest first; in
    modern it also moves the attack. Selection alone never attacks.
  - **Feedback**: a green (move) or red (attack) ring where you click, a
    faint mark at the end of a walk, a red ring under the enemy you are
    going for (solid while swinging), a red reticle while A waits for its
    click. The HUD key caps follow the scheme (AUTO / W in classic).
  - **The scoreboard moved from Tab to O** (Tab is targeting now).
  - **CPUs** (ArenaSim bots) fight through the same orders, target id and
    server swing as a classic player.
- **Pillars:**
  - **Clarity** decided most of it: a selected target, a plate with effect
    timers, a ring on what you are attacking and click markers make the
    fight readable; every swing still has its hit feedback.
  - **Crunch:** serves. Positioning and animation cancelling become the
    skill; modern mode trades the cancel for simpler movement.
  - **Comradery:** neutral. Nothing here lets one player block another.
  - **Creative Builds:** neutral. Kits keep their attack code, so infusions
    and effects on basic hits work as before.
  - **Trades / risks:** (1) Melee auto-attackers must stand in range to
    swing. In ArenaSim (Suds, Gravon, Isaac, Zephyr, victory, no team
    wipes) the slow Gravon spent 95% of his fighting time chasing and swung
    22 times in nine minutes, against 200+ for the ranged heroes. Bots
    chase the nearest enemy, which is often running at someone else; a
    player who lets enemies come to them will fare better, but slow melee
    heroes need a playtest and maybe range or speed. (2) Tab no longer
    opens the scoreboard. (3) Without path finding, a click behind a rock
    walks into the rock and gives up. (4) Ally selection only feeds the
    plate; whether ally abilities use it is still open (#103).
- **Why:** the human chose League's controls as the on-ramp for their
  group. Kits keep their own timing (the release hook) instead of a generic
  wind-up, so the forge clips stay in sync with the hit. Classic controls
  steer on the client and send an analog direction plus the target id, so
  prediction and the server agree, and the CPUs can use the same path.
  Kade, El Presidente and Nyx wait for a human's approval of #101 rather
  than getting a guessed design.
- **Status:** Built, needs review
- **Where:** `include/ClickOrders.h`, `src/AbilitySystem.cpp`
  (`updateAutoAttack`, `cancelSwing`), `src/ClientPrediction.cpp`
  (`steer`), `src/InputSystem.cpp`, `src/ArenaHud.cpp`
  (`drawTargetPlate`), `src/ArenaView.cpp` (`drawOrders`),
  `tests/test_auto_attack.cpp`; branch `click-move-auto-attacks`

## 2026-11-28: Crew frames down the left, clickable (issue #103, D2)
- **Decision:** A frame per crew member down the left of the HUD (x 10,
  from y 92, 214 x 56 px each): select-screen portrait (head crop), name,
  archetype word and colour (Defender steel blue, Striker red-orange,
  Winger aqua, Playmaker violet, as a strip down the frame's edge and the
  portrait ring), health with numbers and shield, up to 7 effect badges.
  The bar is green, yellow at 65% and red at 40% (the same line as "low" in
  D4). A single hit of 12% of max health or more flashes the frame red for
  0.45 s. Downed: grey portrait, "DOWN", revive progress. **You are in the
  list too** (first), so a self-cast ally ability has a frame to click.
  Clicking a frame publishes `AllyFrameClickedEvent{playerId}` and shows a
  white outline; it selects nothing yet: target selection is #102 (D1,
  another session), which will subscribe to the event. The F12 effect-lab
  panel moved below the frames.
- **Pillars:** Clarity (the crew's state at a glance; big hits flagged) and
  Comradery (you can only help a crewmate you can see is in trouble).
- **Why:** Frames for everyone including yourself follow the issue's "all
  four crew frames"; your own frame duplicates the health on the ability
  bar, which is the cost. **Open question for a human (left open on
  purpose):** do ally abilities (Isaac's Blessing and Lifeline, Nyx's
  swarm) use the selected ally before the cursor? Nothing changes how they
  aim yet.
- **Status:** Built, needs review
- **Where:** `src/ArenaCrewHud.cpp`, `include/EventBus.h`

## 2026-11-28: Rolling counters, Blessing column, Lifeline bond (issue #104, D3)
- **Decision:** Beside each hero's overhead health bar, a red "-n" (damage
  taken) and a green "+n" (healing received) that add up while hits keep
  coming, count up toward the total, stay 1.5 s after the last number and
  fade over 0.45 s. Isaac's Blessing is now replicated (`PlayerState::linkId`)
  and drawn as a soft gold column of light (about twice the hero's height)
  with a ring at the feet and rising motes on the blessed ally, plus a
  gold star on their crew frame; each heal the Blessing echoes to them
  (Heal events now carry `param 1` for an echo and the healer in
  `extraId`) bursts gold sparkles from the body and the frame. While
  Lifeline is held, everyone sees a gold line with three pulses running
  along the bond (outward to an ally, inward from a rock) and a channel
  bar labelled LIFELINE at its middle. Rocks in reach were already rimmed
  by #54's work and are unchanged.
- **Pillars:** Clarity (who Isaac blessed and how much each hero is taking
  and getting healed, from one screenshot), Comradery (a Winger's work is
  visible to the crew, not just to the Winger).
- **Why:** The column is kept faint (15% / 26% alpha) because a strong veil
  washed out the blessed hero's ink in the first screenshots; heroes must
  stay the brightest thing on screen (ART_DIRECTION.md). The existing
  floating numbers stay; the counters are the sum, the floaters the beat.
  Design review: Clarity is weakened slightly in a crowded fight, where
  the counters, the overhead names and the existing floating numbers
  share the space above a hero; if playtests find it busy, the first
  thing to cut is the per-heal floaters on crewmates, not the counters.
- **Status:** Built, needs review
- **Where:** `src/ArenaCrewHud.cpp`, `src/ArenaClient.cpp`,
  `src/CharacterKits.cpp`, `src/AbilitySystem.cpp`,
  `include/NetworkProtocol.h`

## 2026-11-28: Edge arrows to a crewmate in trouble; G calls for help (issue #105, D4)
- **Decision:** A crewmate off screen who is at 40% health or less, down,
  or calling for help gets an arrow at the screen edge pointing to them,
  with a card: name, LOW / DOWN / HELP!, health bar and up to 5 effect
  badges. Red for low or down, orange for a help call; cards to the same
  side stack instead of covering each other, and never sit under the crew
  frames. **G** sends a new `HelpPing` packet; the server stamps who and
  where, allows one per player per 3 s, and sends it to everyone. Each
  client shows it for 6 s: rings on the ground where they called, "HELP!"
  over their head ("HELP CALLED" over your own), an orange pulsing outline
  on their frame, a ring on the minimap, the edge arrow, and a two-note
  rising chime panned toward the caller (synthesised,
  `tools/sfx/make_help_ping.sh`). The effect lab gained Backspace: wound
  every other crewmate to 30% (training allies keep it until healed full)
  to show these cues.
- **Pillars:** Comradery (gives Wingers the vision half of their job, and
  a way to ask for help that is never a way to deny anyone's fun),
  Clarity (one cue per reason, each with its own colour). Crunch: a call
  pulls a teammate away from what they were doing, a real trade-off, and
  the 3 s limit keeps it from becoming noise.
- **Why:** The issue also asks for the cue when "a Diver is on them";
  **no Diver enemy exists yet**, so that trigger is not built (add it to
  the low / down / help test in `drawCrewEdgeCues` when it does). G was
  chosen because it is free and is the ping key players know from other
  games; H and S were avoided so the click-to-move work (#88) can use them
  for hold / stop. The chime could not be heard in testing (no audio
  device on the test machine); the code path and the file were checked.
- **Status:** Built, needs review
- **Where:** `src/ArenaCrewHud.cpp`, `src/ServerGameState.cpp`,
  `src/SfxSystem.cpp`, `src/ArenaHud.cpp`, `include/NetworkProtocol.h`,
  `assets/sfx/help_ping_1.ogg`

## 2026-11-28: Couch co-op windows split the screen and scale the game
- **Decision:** `scripts/couch.sh` now opens each client with
  `--couch-slot 0|1`: the window takes half the desktop's usable width at
  16:9 (864x486 on a 16" MacBook Pro), left and right. The game still lays
  everything out at 1280x720 (camera, HUD, aim); the picture and the
  mouse are scaled to the window. Resized windows draw at full Retina
  density so the smaller picture stays sharp. `--window-size <w> <h>`
  does the same for any size. A normal single client is unchanged.
- **Pillars:** Comradery serves: two players on one screen can both see
  their game, which is what couch co-op needs. **Trade-off with Clarity:**
  everything is drawn at about two-thirds size on a laptop, so HUD text
  and small effects are harder to read; the world view is not wider, just
  smaller. Crunch and Creative Builds neutral.
- **Why:** Requested by a human: on a laptop the two 1280x720 windows
  overlapped and only one could be seen. Scaling the whole frame was the
  smallest change that works everywhere. Rejected for now: one window
  drawing a real split screen (sharper and no title bars, but the client
  would have to draw two views); a bigger HUD in small windows is a
  follow-up if the text proves too small in play.
- **Status:** Accepted (requested by a human)
- **Where:** `src/Window.cpp`, `include/Window.h`, `src/UISystem.cpp`,
  `src/client_main.cpp`, `src/imgui_backends/imgui_impl_sdl2.*`,
  `scripts/couch.sh`

## 2026-11-28: The Venoxarid Juggernaut: only a Striker cuts it (F5, issue #111)
- **Decision:** A new enemy kind, the Venoxarid Juggernaut (`specs/enemy-roles.md`,
  on the plan branch): 1600 health, slow (70), radius 30, a telegraphed
  overhead slam (30 damage, 1 s wind-up, 2.8 s cooldown), 150 score.
  **Armour (departs from the spec):** a Striker's hits land in full;
  everyone else's glance off for 15% unless it is staggered (stunned,
  grappled or in the air), when the whole crew hits it in full. Glancing
  hits show as small grey numbers. **Regeneration:** once nothing has
  *really* hurt it for 1 s (glancing hits don't count) it heals 6% of its
  health a second. It draws with its own generated body; while its armour
  is open it switches to the breached sheet (chest slab gone; the stagger
  clip while stunned), and while it regenerates it glows Venoxarid green
  with rising motes. Its health bar always shows. Nothing spawns it in a
  normal match yet (raids mixing questions is F6, #119); F1 spawns one
  where you aim, and `ArenaSim --juggernaut [--idle Name]` runs trials.
- **Pillars:** Comradery serves: it is now the Striker's question, and
  the Playmaker's stun is how the rest of the crew gets to help. ArenaSim
  (10 seeds, Juggernauts near the ship all match long): full crew kills
  82% in 24 s, damage Gravon 60%, Zephyr 20%, Suds 18%; Striker (Gravon)
  idle, 0 of 10 killed (the crew's stun windows get it to 28% at best,
  then it heals back); Defender idle, 50% in 85 s; Playmaker idle, 67%
  in 32 s. Clarity mostly serves: breached body, green glow and grey
  glancing numbers say "hit it now", "you stopped hurting it" and "this
  isn't working"; the grey numbers are small (1 to 2 damage) and easy to
  miss on its busy body, so the glow and a health bar that won't move do
  most of the telling. **Weakens Creative Builds:** a hard archetype check
  means no build lets a non-Striker answer it except through staggers.
- **Why:** The spec's rule (half damage, any hit stops regeneration) let
  any steady damage dealer answer it: with the Striker idle the crew still
  killed 81%. A human said F5 could leave the spec to meet its "done
  when". Rejected: flat per-hit armour (punishes fast-hitting Strikers
  like Jeff and Mina); only Striker hits pausing regeneration (the others
  would still deal half damage through stun windows and between pauses).
- **Status:** Accepted (requested by a human)
- **Where:** `include/ArenaData.h`, `src/ArenaData.cpp`,
  `src/EnemySystem.cpp`, `src/AbilitySystem.cpp`, `src/ArenaClient.cpp`,
  `src/ArenaView.cpp`, `src/MatchDirector.cpp`, `src/ArenaHud.cpp`,
  `include/NetworkProtocol.h`, `tests/arena_sim.cpp`

## 2026-11-28: The lobby keeps the crew inside the ship's ring
- **Decision:** While the match is in the lobby (heroes being picked),
  anyone who has picked a hero can walk freely but cannot leave the
  ship's safe ring: `LOBBY_LEASH_RADIUS` = the tier-0 safe radius,
  420 px around the ship. Walking into the edge stops you on it. The
  green ring that marks "home" during a round is now also drawn in the
  lobby, so the edge can be seen. The server and client prediction share
  the clamp (`applyInput`), so there is no rubber-banding at the edge.
- **Pillars:** Clarity serves: before this, a player who had picked
  could wander out to a camp and meet enemies with abilities still
  switched off, which reads as the game being broken; now the lobby
  has a visible edge. Strategic Crunch neutral: the lobby was never
  meant to have stakes, and it lasts only until the last player picks.
  Comradery neutral: nobody can get ahead before the drop. Creative
  Builds neutral.
- **Why:** Requested by a human after couch co-op testing. Rejected:
  turning abilities on in the lobby (enemies could still be fought and
  scored before the match started) and locking movement completely
  (players like to walk around while the others choose). 420 px is the
  existing ring rather than a new number, so the same circle keeps one
  meaning: around the ship. Not yet seen in a running game.
- **Status:** Accepted (requested by a human)
- **Where:** `include/MovementInput.h`, `include/Player.h` (`applyInput`),
  `include/ArenaData.h`, `src/ServerGameState.cpp`,
  `src/ClientPrediction.cpp`, `src/ArenaView.cpp`, `tests/test_player.cpp`

## 2026-11-28: Venoxarid civilians flee in the city; the boss gets the Overlord body
- **Decision:** Three new enemy kinds, the city's civilians: Venoxarid
  Grandma (30 hp, 95 speed, two grocery bags), Kid (20 hp, 190 speed,
  lollipop) and Businessman (40 hp, 150 speed, phone and briefcase). They
  never attack (0 damage, 0 reach). Any living player within 280 px makes
  them run directly away (520 px once hurt); with the street quiet they
  walk home at 40% speed. They are Venoxarid swarmers, so loot is the
  thug rule unchanged: 0.16 infusion chance, counted toward the round's
  pity drop. 5 score each. Their kills do not count toward clearing a camp
  or salvage objective. The map generator puts them at 14 seeded street
  crossings in the city, a third of them in pairs (18 in all). The final
  boss (still named The Matriarch) now draws with the user's generated
  VenoxaridOverlord model, 4.8 tall (about 2.5x a hero, above the
  Behemoth's 4.2), baked at full size with 2x pixels instead of drawn at
  the kind's 2.0 drawScale (forge sheets now ignore drawScale; only the
  boss had one). Its purple tint stays only on the fallback Synaptogon
  cut-out used while that sheet is missing. One "attack" clip (rear up,
  claws high, drive down) telegraphs all four boss moves, because the
  client is not told which move is coming.
- **Pillars:** Clarity: a civilian has no telegraph, no attack and holds
  props instead of weapons, so it reads as harmless at a glance; the
  fleeing crowd is a readable sign of where players are. Creative Builds &
  Dynamic Play: a few panicking bystanders make the city streets feel
  different from the wild camps. **Trade-off with Strategic Crunch:**
  with the same 0.16 chance as a grunt and a third to a half of the
  health, a civilian is a cheaper infusion per hit than a grunt. Chasing
  one down (the Kid outruns most heroes) is the cost that keeps that from
  becoming a farm; if playtests show players farming the city, lower
  their chance rather than drop the loot. Also flagged: they stand in the
  same faint Venoxarid ground pool as hostile enemies.
- **Why:** The user asked for it: a tongue-in-cheek hint that the
  players, landing and attacking everything, may not be on the right
  side. Fleeing (not cowering in place) was chosen so they are not free
  kills and so the reveal is something you see happen as you walk in.
- **Status:** Built, needs review. The civilian sprites wait on
  human-placed fits; until then they draw as plain circles.
- **Where:** `include/ArenaData.h`, `src/ArenaData.cpp`,
  `src/EnemySystem.cpp` (`updateCivilian`), `src/TiledMap.cpp`,
  `src/ServerGameState.cpp`, `src/ArenaView.cpp`,
  `tools/maps/generate_planet.py`, `assets/maps/planet.tmx`

## 2026-11-28: Juggernaut, hex totem and Magnarok Burner bodies; the Bruiser is the Elite
- **Decision:** The Bruiser role uses the existing Venoxarid Elite (the
  brief's open question 2). New generated models, fitted by a human:
  the Venoxarid Juggernaut (3.3 tall) and its breached form (chest slab
  gone, veins bare) as two sheets the game swaps between; the hex totem
  as a static prop; the Magnarok Burner (1.6 tall, squat) and its
  quenched form, the same mesh in cold stone, sharing one fit. Clips:
  Juggernaut idle/march/overhead swing; breached adds stagger and a
  looped regenerate; Burner idle (heat sway)/trudge/swipe/ignite;
  quenched quench (steam flinch into a crouch)/idle (stiff crouch)/stiff
  shuffle. Named MagnarokBurner, as in the brief (the human called it a
  Magnarok Bruiser).
- **Also decided by the human (design, not built):** the Venoxarid Warden
  can drag a captured Magnarok Burner as a prisoner. It starts chained and
  quenched; freed, it ignites and gains Burning, and starts with high
  threat on the nearby Venoxarid, fighting them until they are dead, then
  the players; a taunt or pulled threat turns it on the players sooner.
  Noted on FWFsoft/gambit#108 with what it needs: a threat system and
  taunt, enemy-vs-enemy targeting, and a prisoner kind on the Warden.
- **Pillars:** Clarity serves: the breached and quenched states are
  separate sheets, so the damage window and the vulnerable state read at
  a glance. Comradery and Creative Builds serve (the prisoner idea):
  freeing a Burner turns a hazard into a temporary ally the crew chooses
  when to fight.
- **Why:** The Elite already is a 1.5x enforcer, and one model fewer keeps
  the roster readable. The Burner keeps its brief name so "Bruiser" stays
  the Elite's role.
- **Status:** Built, needs review (art); Proposed (the prisoner design)
- **Where:** `tools/sprite_forge/actors/{venoxarid_juggernaut,venoxarid_juggernaut_breached,venoxarid_hex_totem,magnarok_burner,magnarok_burner_quenched}.py`,
  `art/models/`, issues FWFsoft/gambit#87, #108

---

## 2026-11-28: El Splash de Rana: he stays down; what he hits stays up
- **Decision:** Landing the empty-handed splash now holds Presidente flat
  for `SPLASH_RECOVER_MS` = 700 ms (he cannot move or act), and every
  enemy in the 110 px splash circle is knocked airborne for the same
  700 ms (a real knock-up, drawn in the air) instead of Stunned for
  600 ms. Brutes and bosses keep the existing knock-up cut (x0.6, x0.25),
  so they come down while he is still getting up. Damage, radius and
  cooldown are unchanged; Grande Rana Bomba (holding a foe) is unchanged.
  The clip grows from 14 to 24 frames: belly-flop, a still beat flat on
  the floor, then a push-up, knees, crouch, standing by the window's end.
- **Pillars:** Strategic Crunch serves: a real trade-off. Land on the
  pack and they hang helpless while you rise; whiff, and anything you
  missed gets 700 ms on you. Clarity serves: the knock-up now matches
  the tooltip ("knocking up"), and lying flat shows he is open. Creative
  Builds serves a little: airborne foes are set up for allies' follow-ups
  (Nolan's Black-out Kick hits airborne targets).
- **Why:** Asked for by the human, replacing the instant pop-up. Equal
  durations make the read simple: his downtime is their downtime. 700 ms
  is a first number (the old stun was 600); tune it in
  src/CharacterKits.cpp with the clip (frames 11-23 at 18 fps). Not
  checked in a match or in ArenaSim: the game did not build here (vcpkg
  setup was blocked); the changed files compile on their own.
- **Status:** Accepted (requested by a human)
- **Where:** `src/CharacterKits.cpp` (PresidenteKit), `src/ArenaData.cpp`
  (tooltip), `art/models/Presidente.anim.json`

---

## 2026-11-28: El Splash de Rana keyed by hand against reference poses
- **Decision:** Presidente's empty-handed LSHIFT ("splash", 14 frames at
  18 fps, landing 0.6 s in as the server expects) is now keyed as data
  (art/models/Presidente.anim.json). A human posed four keys in the pose
  editor against four reference models (jump squat f0, initial leap f3,
  mid-air tuck f6, splash spread f10). In-betweens added: a deeper load
  (f1), a push-off with the feet still planted (f2), rising into the tuck
  on the jump's arc (f4-5), tipping forward (f7), unfolding to the spread
  (f8-9), a flat belly-flop impact (f11), and a snap back up to a crouch
  (f12-13) so he is ready to run when the game frees him. As he tips
  forward the root slides back, so the flat body (not his feet) lands on
  the target. His cell is wider and deeper below the feet (144x196 to
  210x250) so the flat splash fits; his sheet is now 5460x5365 (under
  the 8192 limit, over the ~4096 hero guideline).
- **Pillars:** Clarity serves: a big readable wind-up (the squat), a
  cannonball at the top, and the whole body landing on the spot the
  telegraph circle marks. Strategic Crunch: neutral, timing unchanged.
- **Why:** The human asked to key it from reference poses. The landing
  pops him up in two frames rather than leaving him flat, because the
  empty-handed splash has no recovery time on the server: lying down
  while he can already move would misreport his state.
- **Status:** Built, needs review
- **Where:** `tools/sprite_forge/actors/presidente.py`,
  `art/models/Presidente.anim.json`, `art/models/refs/`,
  `docs/prototype/presidente_splash.gif`

---

## 2026-11-28: Mordryn (both forms) and Fagan get generated bodies
- **Decision:** Mordryn's Guardian and Demon forms are two generated
  models, each with its own actor and sheet (`Mordryn`, `MordrynDemon`),
  swapped the way Jeff's legs and treads are; the demon is 2.3 tall
  against his 1.95. Fagan is a generated model with his knife (right
  hand) and lantern (left hip; raised in front at head height for his
  relic moves) as separate props. Clips follow the Character Concepts
  kits under the generic names (attack, secondary, special, mobility).
  Both Mordryn models were remeshed on Meshy (10 credits, approved by a
  human): their original download links had expired.
- **Pillars:** Clarity serves: Mordryn's red demon leg foreshadows the
  transformation and the demon's single wing makes it unmistakable;
  Fagan's glowing lantern marks his relic. Creative Builds: neutral.
- **Why:** Lane B: every hero on a generated model. Fagan's lantern is
  raised in front, not overhead, because a full overhead raise dragged
  his duster's upper panel with the shoulder. Neither hero is in the
  arena yet, and Fagan has two of his three relics without models; only
  previews were checked. The demon's wing and Mordryn's cape pulled the
  automatic centring off their bodies; both actors carry CENTRE_X.
  Also: the `floors` skinning rule now gives the wrist twice the
  radius, because a thumb tip counted as cloth stretched a strip from
  hand to hip; Lilith, Zephyr and Presidente were rebaked with it.
- **Status:** Built, needs review
- **Where:** `tools/sprite_forge/actors/{mordryn,mordryn_demon,fagan}.py`,
  `tools/sprite_forge/skin.py`, `art/models/`, issue FWFsoft/gambit#99

---

## 2026-11-28: Namora, Volgore and Zephyr get generated bodies; Presidente and Suds swap theirs
- **Decision:** Namora, Volgore and Zephyr are generated models on
  human-placed fits with new actors shaped after their kits (generic
  clip names). Presidente and Suds keep every clip they had (the game
  asks them for their own names) and swap the code-built body for their
  generated models. Props on their own joints: Zephyr's speaker pack and
  Suds' cooler (at his hip, as in his old design); Suds' can is still
  built in code, because the model's hands are empty. Namora's tail is a
  separate model straightened in code and bound to an eight-joint chain
  off her hips: it trails along the floor, sways in the run and sweeps a
  full circle in Rebuke the Infirm. Heights: Namora 1.85, Volgore 2.2,
  Zephyr 1.95, Presidente 2.2, Suds 2.0.
- **Pillars:** Clarity serves: each keeps one signature piece (Namora's
  tail, Volgore's width, Zephyr's pack, Presidente's cape and fists at the
  belt, Suds' raised can and cooler). The tail's sweep shows the area
  Rebuke the Infirm hits. Creative Builds: neutral, no kit changed.
- **Why:** Lane B: every hero on a generated model. Presidente's old idle
  folded the forearms to the hips by rolling the elbows; on the skinned
  arm a roll swings the other way, so his idle now bends the elbows and
  his other elbow rolls were flipped and scaled (0.8). His fists now sit
  at his belt, not on his hips; a human should check his grapple clips in
  a match, since only previews were checked. The cape, robe and coat hems
  that hang beside hands (Presidente, Zephyr) use the `floors` skinning
  rule. Volgore and Zephyr, both in the arena, get their new art by name.
- **Status:** Built, needs review
- **Where:** `tools/sprite_forge/actors/{namora,volgore,zephyr,presidente,suds,_tail}.py`,
  `art/models/`, `docs/design/ART_DIRECTION.md`, issue FWFsoft/gambit#99

---

## 2026-11-27: Core gameplay direction: threat, auto-attacks, targeting, fixed crew, full roster
- **Decision** (a human's, after watching the party sim; nothing built):
  1. **Threat.** Enemies choose targets from a threat table fed by attacks
     and abilities, not the nearest player. Taunting puts you at the top
     of it, instead of being an effect. Threat generation is a stat that
     can reward Defenders.
  2. **Auto-attacks.** LMB stops being a skill shot and becomes a targeted
     auto-attack that repeats until cancelled, modelled on League of
     Legends. Classic mode (click-move, the default): RMB moves and
     attacks, attack-move auto-attacks the nearest enemy, attacks can be
     animation-cancelled, and the RMB ability moves to W. Modern mode
     (WASD, and controller): movement is locked until the swing ends. A
     toggle in the in-game menu; later maybe a choice in the tutorial.
     Odd LMBs (Kade's mirror, El Presidente's grab, Stitches' self-hit)
     should still feel like auto-attacks.
  3. **Targeting.** A current target with Tab cycling, a target plate that
     shows its effects with clock timers, and ally frames down the left
     side that can be clicked to target.
  4. **New enemy models.** The human made Venoxarid models for the warden,
     withered prisoner, behemoth, channeler and an assassin on Meshy.
  5. **Every character playable** in character select, with the human
     making all hero models, so the game is not built around one hero per
     role.
  6. **One per archetype.** Every match has exactly one Playmaker,
     Striker, Winger and Defender; CPUs fill the roles players did not
     take.
  7. **Build system.** Implement `specs/infusion-builds.md` (verb cores,
     Gather, Crown, archetype multipliers, signature talents). It is not
     final, but it is better than what is there now.
- **Pillars:**
  - **Clarity** decided 1 to 3: a locked target, visible aggro and timers
    on effects make the fight readable.
  - **Comradery** decided 1 and 6: the Defender protects through threat,
    and a fixed crew shape lets each role be balanced to need the others.
  - **Creative builds** decided 5 and 7: the whole roster and real build
    choices keep runs from repeating.
  - **Trades:** auto-attacks give up skill-shot aim as a skill; positioning
    and animation cancelling replace it. Modern mode cannot cancel, so it
    is a little slower by design. A fixed crew rules out double-Striker
    and similar comps.
- **Why:** the prototypes felt floaty with skill shots. The human's group
  plays League, so its controls are a familiar on-ramp. Balancing 1 to 4
  heroes of any role is much harder than one fixed crew.
- **Open:** whether healing makes threat; whether ship raiders follow
  threat; whether ally abilities use the selected ally; how the 8
  characters without kits get them (Eliana, Fagan, Lilith, MILES, Mordryn,
  Namora, Stitches, Valthor). The risk to watch is CPU quality: a weak CPU
  Winger would deny the player's fun (Comradery).
- **Status:** Accepted (by a human, as direction); not built
- **Where:** plan doc "From Prototypes to the Real Game: Plan"

## 2026-11-27: Mina, MILES, Stitches, Eliana, Lilith and Valthor get generated bodies
- **Decision:** Five heroes are now generated models (made on Meshy by a
  human, fitted by a human in the joint editor) with forge actors and
  baked sheets. Their props are separate models on their own joints:
  Mina's big bomb on her back (it comes off for the Long Shot) and small
  ball (at her foot for the pass, under her arm for Handball), MILES's
  keyboard held at his belly, Stitches' bag across his back, Lilith's
  fruit (a crimson orb) in her right hand, raised for Forbidden Fruit.
  Heights: Mina 1.8, MILES 1.85, Stitches 2.05, Eliana 1.9, Lilith 1.95,
  Valthor 2.0. Valthor has no movement ability; his "mobility" clip is
  Judgment of the Sovereign (a fist raised and brought down). Clips are
  idle, run, hit, death and one per ability under the generic names the
  game asks for (attack, secondary, special, mobility), each shaped after
  the kit in the Character Concepts doc. Mina is the only one of the five
  in the arena; the game picks her new sheet up by name.
- **Pillars:** Clarity serves: each has one signature piece that breaks
  the outline (Mina's bomb, MILES's keyboard, Stitches' bag, Eliana's
  hair, Lilith's hat brim), and ability clips show the ability (the Long
  Shot's bomb set down and kicked, MILES plunging forward into a target).
  Creative Builds: neutral; no kit changed.
- **Why:** Lane B of the plan: every hero on a generated model. Choices a
  human should check: MILES holding the keyboard at his belly all the
  time (it makes his outline, but no doc says how he carries it); Mina's
  Long Shot has no held charge pose (the game plays generic clips on
  release); Lilith's apple is not attached yet (her Forbidden Fruit raise
  is empty-handed until it lands). Eliana's and Lilith's long coats are
  on the body, so the tails follow the legs instead of swinging (the
  model README prefers loose cloth off the body); regenerating without
  them would cost credits. Lilith's hem hung beside her hands and tore
  with them; a new skinning option (`floors` in skin.prepare) gives the
  hem to her hips instead. These are first-pass motions, verified in
  previews only, not in a match.
- **Status:** Built, needs review
- **Where:** `tools/sprite_forge/actors/{mina,miles,stitches,eliana,lilith,_hero}.py`,
  `art/models/`, `docs/design/ART_DIRECTION.md` (Shape briefs), issue
  FWFsoft/gambit#99

---

## 2026-11-27: Five Venoxarid role enemies get their bodies and motion
- **Decision:** The Diver, Warden, Prisoner, Behemoth and Channeler are
  generated models (made on Meshy by a human, fetched and shrunk for free),
  fitted by a human in the joint editor and animated in the sprite forge.
  Baked sheets: `assets/sprites/actors/Venoxarid<Role>.png`. Sizes: Diver
  1.85, Warden 2.6, Prisoner 1.4, Channeler 1.85, Behemoth 4.2 (a hero is
  1.95). Clips follow the brief's poses: Diver idle/run/attack (wind-up,
  spread leap, land)/maul/caught; Warden run (dragging)/attack
  (yank)/exposed; Prisoner idle (cower)/run (dragged)/freed/flee and no
  attack; Behemoth run (lumber)/attack (two-fist smash)/blocked/braced;
  Channeler run/plant/channel/interrupted/rally. All have idle, hit and
  death. The model file named `alien_assassin` on Meshy is the Diver.
- **Pillars:** Clarity serves: each role reads by pose and body plan (the
  Diver's spread leap, the Warden's clamped fist, the Prisoner folding
  inward so nobody wastes hits on it, the Behemoth's raised fists as the
  smash telegraph, the Channeler's V of arms). Attack wind-ups are the
  first 45% of `attack`, as for the thugs, so the client can hold them
  for the server telegraph. Comradery serves: one body per role archetype
  so each archetype gets its moment.
- **Why:** Two models differ from the brief and a human kept both
  (2026-11-27): the Channeler is a robed priest with a halo, not a hype
  man with a megaphone (it still reads "caster"; no prop to drop when
  interrupted, so the interrupt reads from the stagger and code's
  INTERRUPTED alone); the Behemoth is an upright gorilla, not a low
  knuckle-walker (its arms still swing near the ground). The human asked
  for the Behemoth "way bigger" than a hero: 4.2 makes it about 2.15x a
  hero's height and roughly 3x the width, past the brief's 2.7x width.
  That works against Clarity in a crowd (the brief's open question 6:
  it can hide the crew); the per-player outline is more urgent now. It is
  drawn at PIXEL_SCALE 2 to fit the sheet under 8192 px and to keep a
  hero's pixel density. silhouette.py first flagged the Channeler's plain
  upright idle against the Grunt (0.83), Kade and Jeff; its idle is now a
  preacher's wide A of arms, claws spread, and none of those pairs is
  flagged. Two shape-only flags remain and were accepted: Prisoner/Jeff
  and Behemoth/Isaac, whose real-size overlap is 0.42 and 0.18 (size
  tells them apart). No game code uses these sheets yet: the roles'
  behaviour is separate work, and the clip names here are what it should
  ask for.
- **Status:** Built, needs review
- **Where:** `tools/sprite_forge/actors/venoxarid_{diver,warden,prisoner,behemoth,channeler}.py`,
  `art/models/Venoxarid*.{glb,fit.json}`, `docs/design/ART_DIRECTION.md`
  (Enemies), issue FWFsoft/gambit#98

---

## 2026-11-25: Field stations: the suit opens at a wild camp for 8 scrap
- **Decision:** At night, a player camped away from the ship can spend 8
  carried scrap to set up a **field station** at their camp. Until dawn,
  every living crewmate within 500 px of it (the camp-sharing radius) can
  install and combine infusions exactly as at the ship. One station per
  player per night; it can't be built at the ship or inside another
  station, and the price is taken from the builder's own carried scrap
  (never the bank or a teammate). It stays if the builder leaves. It is
  gone at dawn, at the finale and at the end of the match. Ship upgrades,
  the full heal and banking stay at the ship. The camp panel says why the
  suit is locked and offers "SET UP FIELD STATION - 8 scrap (you carry N)
  [V]", or says how to fix it next time when you carry too little. The
  station draws a faint green ring of its reach and a small marker.
  New client-to-server packet `BuildFieldStation` (id 32); match state
  carries the night's stations.
- **Pillars:** Strategic Crunch serves: no more sitting through a long
  night with nothing to do while the crew upgrades, and "carry scrap out
  or bank it at home" becomes a real choice. **Trade-off:** it weakens
  the pull back to the ship and competes with turret repairs and ship
  tiers for scrap; the price is the brake. Comradery serves: one player
  pays, the whole camp benefits. Creative Builds serves: wild campers can
  act on infusions they just found. Clarity serves: the panel names the
  rule ("the ship or a field station") and the fix.
- **Why:** Issue #45. Numbers (8 scrap, 500 px, until dawn) approved by
  a human on 2026-11-25. 8 matches a turret repair and is under the
  10-scrap heavy load. Rejected: free field access (removes the ship's
  pull) and a client-only unlock (the server gates every install and
  combine, and now also checks the station on each request).
- **Status:** Accepted (requested by a human)
- **Where:** `include/ArenaData.h` (`FIELD_STATION_*`),
  `src/MatchDirector.cpp` (`onBuildFieldStation`, `atFieldStation`,
  `canWorkOnSuit`), `NetworkProtocol`, `src/ArenaHud.cpp`
  (`drawCampPanel`, `localAtFieldStation`), `src/ArenaView.cpp`,
  `tests/test_camping.cpp`, `tests/test_network_protocol.cpp`,
  `specs/infusion-grades.md`

## 2026-11-25: Snow lies on the fir's ledges, not along its outline
- **Decision:** Snowy conifers no longer have pale slivers down both
  outer edges of each tier. Each tier now carries a band of snow across
  its face on the ledge just under the tier above (36 to 62% of the tier's
  height), with four small lumps draping over its lower edge and a thin
  ink line under it; the top tier has a cap on its tip. Lit on the left
  (0.62 of the snow colour), shaded on the right (0.44), like the
  foliage. Snow colour unchanged (cool, dim).
- **Pillars:** Clarity serves: snow reads as snow, not as a rim light or
  a glowing outline that competes with heroes and effects (playtest
  2026-11-22, #55). Others neutral.
- **Why:** Snow settles on what faces up and toward the camera, so the
  ledges carry it. A first try at full brightness bloomed through the
  post-process and made every tree glow, which breaks "the world is dark,
  heroes are the brightest things" (ART_DIRECTION.md); it was dimmed.
  Checked in a rendered frame of the arctic coast (N tour).
- **Status:** Built, needs review
- **Where:** `src/ArenaWorld.cpp` (`snowOnTier`)

## 2026-11-25: Leaving to the main menu leaves the match; Rejoin or Abandon
- **Decision:** The pause menu's "Main Menu" is now "Leave to Main Menu".
  It takes you out of the fight on the server (the existing
  return-from-menu rules: carried scrap dropped, and if you come back the
  same round, abilities start on cooldown and a downed hero comes back
  down), and on your client the match stops: the world is no longer
  drawn, every sound still ringing fades out in 0.12 s, new match sounds
  are ignored, and the match music fades out. The main menu then says
  what your crew is doing ("Your crew is out in round 2 without you") and
  offers **Rejoin** (pick the same character again: back at the ship) and
  **Abandon** (give up your place; back to character select). The match
  keeps running for everyone else. When the last player abandons and
  nobody else is playing or away, the match resets to the lobby, so a
  solo player who abandons starts fresh. New client-to-server packet
  `AbandonMatch` (id 31).
- **Pillars:** Comradery serves: one player leaving never ends or pauses
  the crew's match, and Rejoin keeps the door open. Clarity serves: the
  menu says plainly that the match is still running and what each button
  does, and the game is no longer heard behind a menu. Strategic Crunch
  is protected: the menu is no free cooldown reset or escape from being
  downed (rules unchanged). Creative Builds is neutral.
- **Why:** Issue #52: the old button sent you to character select while
  the match kept playing audibly, with no way back except picking again.
  Rejected: keeping the avatar in the world while away (it would be a
  free target or a free body-blocker, and needs new server state), and
  pausing the server (shared by the crew). Rejoin works while this client
  stays connected; rejoining after a disconnect would need a resume token
  and is not built. Rejoining in round 1 may restart First Contact music
  (the music director resets at the menu).
- **Status:** Built, needs review
- **Where:** `src/UISystem.cpp` (pause and main menus), `src/SfxSystem.cpp`,
  `src/MusicSystem.cpp`, `src/RenderSystem.cpp`, `include/GameState.h`,
  `src/MatchDirector.cpp` (`onAbandon`, `away`), `NetworkProtocol`,
  `tests/test_character_swap.cpp`, `tests/test_network_protocol.cpp`

## 2026-11-25: Objectives cover the whole map; the land ends in a coast
- **Decision:** Two map-generator changes, regenerated into
  `assets/maps/planet.tmx`:
  1. **Coverage (#49).** After each landing site's near/mid/far rings, the
     generator adds "fill" objectives in the biggest empty stretches until,
     for every landing site, no walkable spot is more than 3,000 px (~12 s
     at hero speed, straight line) from an objective in play. Fill
     objectives are in play every match. 36 were needed (cap 40). In play
     per match: 63 to 70 (was 28 to 34). The worst spot is now 2,987 px
     from an objective; it was over 10,000 px (~40 s) for landing sites 1
     and 3, which had no city objectives at all. Each fill objective is
     the errand its biome is known for. The city gets three of its own,
     on existing mechanics with smaller pads that fit a crossroads:
     "transit depot" (scrap haul), "clinic cache" (clear camp, open the
     med pod) and "plaza" (wipe the camp and its enforcer).
  2. **Map edge (#50).** The continent keeps its shape and size in world
     px, but the tile grid grows from 720 to 800 so the land that used to
     run into the grid's edge now ends in a natural coast with drawn sea
     beyond. A guaranteed sea belt keeps every walkable tile at least
     800 px from the edge (it was 14 px). The default camera sees about
     610 px past the hero square to the edge, so the edge stays out of
     sight. Walkable area, biomes and the four landing sites are unchanged.
  Also: enemies whose network state has not changed are re-sent at 5 Hz
  instead of 60 Hz, so twice the camps cost less bandwidth than before
  (ArenaSim, 4 bots: 142 KB/s before, 284 KB/s with the new camps and no
  change, 51 KB/s now).
- **Pillars:** Strategic Crunch serves: the playtest walked through whole
  biomes and found nothing, and "dead time feels very bad". Creative
  Builds & Dynamic Play serves: far places are worth going to, and the
  city has its own errands. Clarity serves: the world has no visible
  edge, only a coast. Comradery is neutral.
  **Trade-off:** about twice the objectives and camps (peak enemies alive
  in ArenaSim: 78 before, 158 now) mean more infusions on offer per match.
  Time still limits how many a crew can reach, but this is an economy
  change a human should check in play. `COVER_GAP` is the dial: 3,000 px
  was chosen over 2,500 (48 fills, still not fully covered) because it
  cost a quarter fewer camps for nearly the same 95th-percentile gap.
- **Why:** Whole-map coverage needs about 70 objectives in play however
  it is done: the rings cover only the half of the map near each site.
  Rejected: activating every ring objective in every match (still leaves
  gaps where no ring reaches, and makes ring sizes meaningless) and simply
  raising the reach (no coverage guarantee, and does not fix the city's
  street fit). For the edge, rejected: pushing land down near the edge
  (cost 15 to 30% of the land and a landing site, and made the continent
  a diamond) and an invisible wall. City blocks still reject the bigger
  objective pads; the city kinds have smaller ones. Not done: brand new
  objective mechanics per biome (these are new names and placements on
  existing mechanics), and path-distance coverage (straight line only).
- **Status:** Built, needs review
- **Where:** `tools/maps/generate_planet.py` (`fill_coverage`,
  `FILL_KINDS`, `COVER_GAP`, `CONTINENT_TILES`, `border_sea`),
  `assets/maps/planet.tmx`, `src/ServerGameState.cpp` (enemy resend),
  `src/ArenaHud.cpp` (N tour visits the coasts),
  `tests/test_planet_map.cpp`, `docs/design/MAP_PIPELINE.md`

## 2026-11-25: Lifeline bonds to the map's trees, cacti and ruins
- **Decision:** Isaac's Lifeline (RMB) can now bond to decorative props
  from the map's Props layer, not only to solid rocks and the hull. Each
  tree, cactus, boulder, sea stack, ruin, monolith, spire, ribcage,
  freighter wreck, lamp and sign gets a trunk-sized anchor box (for
  example 36 x 18 px for a conifer at scale 1, bigger for bigger props).
  The boxes block nothing: players and enemies still walk through
  scenery as before. Ground cover (grass, reeds, flora, debris, bones,
  craters) holds nothing. A solid shape wins a tie with a prop. On the
  planet map that is 1,960 new anchors. Pull speed, range, arc, release
  and cooldown are unchanged.
- **Pillars:** Creative Builds & Dynamic Play serves: forests become
  Isaac's travel network, which was the intent of #54 ("feel like flying
  around the map"). Clarity serves: what looks like something to grab
  can be grabbed, and the existing valid/invalid preview ring shows it
  before the press. Strategic Crunch serves: less dead walking for a solo
  Isaac. Comradery is neutral.
- **Why:** The earlier #54 patch made all solid props anchors, but the
  generated planet's trees are visual only, so in play almost nothing
  outside rocks worked. Making the trees solid would have blocked
  movement across every forest. A separate anchor list keeps collision
  as it was. City blocks are not anchors yet: they block as terrain
  cells (an isometric footprint, not a box) and need their own query.
  Still open for a human playtest: whether the pull feels fluid (speed,
  arc, keeping momentum on release), and what a solo Isaac does besides
  move (raised in the 2026-11-24 Lifeline entry).
- **Status:** Built, needs review
- **Where:** `include/CollisionSystem.h`, `src/CollisionSystem.cpp`
  (`setAnchors`, `anchorForProp`, `terrainNear`), `src/ServerGameState.cpp`,
  `tests/test_lifeline_anchors.cpp`, `tests/test_isaac_kit.cpp`

## 2026-11-24: Browser build fills the window, has fullscreen, and no Quit
- **Decision:** The web page scales the game (still drawn at 1280x720) to
  fit the browser window at 16:9, letterboxed in near-black, with a small
  Fullscreen button in the top-left corner and a plain loading bar; logs
  go only to the browser console. Quit is gone from the title screen, the
  main menu and the pause menu in the browser build; the pause menu's
  Main Menu is the way out of a match. Native builds are unchanged.
- **Pillars:** Clarity (a bigger picture, no dead button). Neutral on the
  others.
- **Why:** A tab cannot close itself, so Quit only stopped the game loop
  and left a frozen frame, which read as a crash. The button sits top-left
  because the scoreboard owns the top-right. Upscaling 1280x720 is a
  little soft on large screens; rendering at the real screen size would
  need the engine to handle a resizable window, which it does not yet.
  In fullscreen, Esc still pauses in Chrome and Edge (hold Esc to leave
  fullscreen); in Firefox and Safari the first Esc leaves fullscreen.
- **Status:** Accepted (requested by a human)
- **Where:** `web/shell.html`, `CMakeLists.txt`, `src/UISystem.cpp`

## 2026-11-24: The I screen is a quick look at the infusion pack
- **Decision:** In the arena, I no longer opens the legacy 20-slot
  consumable/weapon/armor inventory. It opens a small "PACK" window over
  the live HUD: one 44px square per infusion (genus colour, part initial,
  grade pips, count), then an "IN YOUR SUIT" row of what is installed.
  Hovering a pack square shows the same tooltip as the suit's pack.
  "OPEN SUIT TO INSTALL [B]" (or B) swaps to the suit. Away from the ship,
  the window says installing and combining only work beside the ship.
  Opening I closes a B suit screen. In intermission at the ship, the suit
  already holds the pack, so I does nothing there. The legacy screen
  stays only for the non-arena client.
- **Pillars:** Creative Builds serves: infusions are the one item and
  build system, and there is no second build system with no effect.
  Clarity serves: a quick check reads the whole build at a glance, with
  details on hover and no talent-tree screen. Strategic Crunch serves:
  checking the pack is fast and leaves the world visible. Comradery is
  neutral.
- **Why:** Issue #41. A playtester did not know what the I screen was
  for. In the arena it showed demo items seeded at spawn
  (`ServerGameState.cpp` "test items ... for demonstration"). Weapon and
  armor stats are never read by combat, and nothing in the arena adds to
  that inventory: infusion pickups go to the pack and medkits heal on
  pickup. The human direction was to keep a quick inventory view, behind
  the single item system, as small squares with hover text and a button
  to open the suit. The suit stays the talent-tree view. Rejected:
  relabelling the old screen ("Items & Equipment"), which kept items that
  look meaningful but do nothing, and removing I entirely. Not done here:
  the server still seeds the legacy demo items and the legacy
  UseItem/EquipItem packets remain. Retiring them is a separate engine
  cleanup.
- **Status:** Built, needs review. Type-checked only: a full build and
  visual check were not possible in this environment. Check in a match
  that the window fits and the tooltips read well, and that I, Esc and B
  each switch screens.
- **Where:** `src/ArenaHud.cpp` (`drawPackScreen`, shared
  `packItemTooltip`), `include/ArenaView.h`, `src/ArenaView.cpp`,
  `src/UISystem.cpp` (`renderArenaInventory`), `include/UISystem.h`,
  `PLAYTEST.md` (controls). This matches the infusion spec
  (`specs/genera-and-infusion-system.md`: hovering infusions in your
  inventory explains what slotting them gives).

## 2026-11-24: Hero sprite sheets load when a hero first appears
- **Decision:** Load each hero's actor sheets (with its extra parts, e.g.
  JeffTreads, KadeMirror) the first time that hero is drawn, not all 20 at
  startup. Enemies, the ship and props still load up front. Art is
  unchanged: full resolution, no downscaling.
- **Pillars:** Strategic Crunch and Clarity serve on the web: the browser
  build holds ~300 MB of actor textures instead of ~1.06 GB, so weaker
  machines stall less. Trades against both, slightly: the first time a hero
  appears (your own at the intro fade-in, a teammate joining or swapping),
  that frame pauses while the sheet decodes. Enemies stay preloaded so
  that pause never lands mid-fight on a spawn.
- **Why:** Requested by a human (web build was very slow). Rejected:
  half-resolution web sheets (softer heroes, against the inked-hero look in
  ART_DIRECTION.md); loading only the picked hero (a teammate's hero would
  still have to load when they join, so first use covers both).
- **Status:** Accepted (requested by a human); the first-appearance pause
  needs a look on a slow machine.
- **Where:** `src/ArenaView.cpp` (`actorFor`, `loadHeroSheets`), PR

## 2026-11-24: Lifeline target preview, refusal and solid-prop anchors
- **Decision:** Share Lifeline selection between its idle preview, cast gate
  and initial bond. Show the local Isaac a valid ring or invalid crossed ring
  with a label, using the server's replicated target. An empty/out-of-range
  selection cannot begin charging or spend cooldown. Extend anchor queries
  to all currently solid rectangular collision props, retaining active hull
  tier/site filtering. Do not change pull speed, arc, release or healing.
- **Pillars:** Clarity serves: the same selection drives the preview and cast
  eligibility; shape and text supplement colour. Creative Builds & Dynamic
  Play serves: existing solid props join mirrors/allies as mobility anchors.
  Strategic Crunch neutral: no mobility range/cooldown tuning. Comradery in
  Competition neutral: no ally healing or damage rules change.
- **Why:** Issue #54. Previously an empty hold animated and spent a partially
  refunded cooldown. The query only accepted enemy-blocking rocks/hulls,
  overlooking other player-solid rectangles. Scope is explicit: decorative
  trees in the generated map's visual-only Props layer are NOT collision
  shapes and remain unsupported, as do TerrainGrid-only cells and polygons.
  Do not silently make scenery solid to claim full tree support. This is a
  partial implementation, not closure of #54. Snapshot latency and marker
  clutter need visual review; no rendered fluid-feel claim is made.
- **Open human design question:** Isaac has no ally to support when solo.
  Should mobility alone be his solo loop, or should another solo interaction
  be added while keeping the Winger's no-base-damage identity? Defer this and
  flight-feel tuning to a human playtest rather than invent combat buffs.
- **Status:** Built, needs review
- **Where:** `src/CharacterKits.cpp`, `src/ArenaView.cpp`,
  `include/CollisionSystem.h`, `src/CollisionSystem.cpp`,
  `tests/test_isaac_kit.cpp`, `tests/test_lifeline_anchors.cpp`

## 2026-11-24: Minimap follows exploration by zooming out; mirrors are targets
- **Decision:** Keep the ship-centered minimap and existing minimum/zone
  range, expanding it to include the local hero and every active Kade mirror
  with 15% margin. Draw mirrors as hollow cyan panes, distinct from filled
  objectives and pickups. Kade's Shift over the map uses the inverse of the
  same transform, without world-camera zoom, terrain lift or aim-height bias.
- **Pillars:** Clarity serves: the hero and mirrors no longer disappear beyond
  the fixed ship circle, and map aiming agrees with marker positions.
  Strategic Crunch is neutral: no travel costs or cooldowns change.
  Comradery in Competition is neutral: team markers grant no denial mechanic.
  Creative Builds & Dynamic Play is neutral: mirror rules and kits are unchanged.
- **Why:** Zooming preserves the ship/zone/quadrant anchor and global mirror
  targeting without duplicating coordinate math. Enemy/terrain discovery rules
  remain unchanged. Trade-off within Clarity: distant targets compress nearby
  detail; dense-marker readability still needs rendered review. Focused C++
  transform tests pass; full build/tests are blocked by missing CMake, and no
  rendered verification was possible without a native/WASM client build.
- **Status:** Built, needs review
- **Where:** `include/ArenaMinimap.h`, `src/ArenaHud.cpp`,
  `src/ClientPrediction.cpp`, `include/ClientPrediction.h`, `src/ArenaView.cpp`,
  `tests/test_arena_minimap.cpp`

## 2026-11-23: End the run's music at game over
- **Decision:** Victory and defeat fade the current music out over the existing
  1.5 s playlist fade. Cancel queued transitions and forget the old run's
  playlist, radio clock/channels and First Contact state. A new run starts
  First Contact from the beginning, even if it follows game over directly.
  Individual knockdowns during an ongoing co-op run retain party mood music.
- **Pillars:** Clarity serves: the soundtrack marks the end of a run instead
  of sounding like play continued. Strategic Crunch neutral: no extra wait
  is imposed before restarting. Comradery in Competition neutral: a teammate
  going down does not silence the survivors' soundtrack. Creative Builds &
  Dynamic Play neutral: no builds or music-selection variety are changed.
- **Why:** Playtest issue #53 requests a fade and fresh tracks on a new run.
  This intentionally replaces MUSIC.md's old victory/defeat carry-on rule.
  Use authoritative match end rather than local death so revives and co-op
  mood changes keep working. No pillar is weakened. Audio-only review:
  focused director tests pass; full client/listening and visual verification
  are blocked by missing CMake/dependencies and no WASM build.
- **Status:** Built, needs review
- **Where:** `src/MusicSystem.cpp`, `src/MusicDirector.cpp`,
  `include/MusicDirector.h`, `tests/test_music_director.cpp`,
  `docs/design/MUSIC.md`

## 2026-11-23: Mirror Step requires a live mirror and preserves its destination
- **Decision:** Keep Mirror Step gated on an existing live mirror. A refused
  attempt now shows "CAN'T CAST" above Kade without spending cooldown or
  creating a mirror. At the three-mirror cap, keep the destination and replace
  the oldest other mirror with the one dropped at his departure point.
- **Pillars:** Strategic Crunch serves: placing a mirror remains a prerequisite
  for mobility. Comradery in Competition neutral: no teammate rules change.
  Creative Builds & Dynamic Play serves: teleporting uses the existing mirror
  network consistently. Clarity serves: refusal is visible and the chosen
  destination remains in the world. No pillar is weakened.
- **Why:** Issue #47's requested rules are already implemented at the base
  revision, but refusal was silent. Preserve those rules rather than rewrite
  them; add explicit feedback and regressions for dead mirrors and each target
  position at the cap (including eviction order and departure placement).
  No art, tuning, or balance values change. Runtime/visual validation is
  blocked locally by missing CMake and SDL2 headers; no claim of visual review
  or ArenaSim results is made.
- **Status:** Built, needs review
- **Where:** `src/CharacterKits.cpp`, `include/NetworkProtocol.h`,
  `src/ArenaClient.cpp`, `tests/test_kade_kit.cpp`

## 2026-11-24: Read before readying; a longer but bounded night
- **Decision:** Raise the intermission hard cap from 40 s to 90 s. Keep the
  existing immediate next-tick start when every selected player is ready,
  and start at the cap even if someone never readies. Both the ship's suit
  screen and the wild camp panel show `2/4 ready` beside the existing
  READY UP / READY [R] button and explain the all-ready shortcut.
- **Pillars:** Strategic Crunch weakens slightly: 50 s more potential night
  time reduces reading pressure and can lengthen an AFK wait. This explicit,
  reversible trade buys informed decisions, not extra combat time; the hard
  cap and all-ready shortcut bound dead time. Comradery in Competition
  serves: one AFK cannot hold the crew forever, and a ready crew need not
  wait out the cap. Creative Builds & Dynamic Play serves: players have
  time to understand unfamiliar infusions. Clarity serves: readiness count,
  button, shortcut and deadline are visible in both night screens.
- **Why:** Issue #43 asks for decision pressure rather than a reading test.
  90 s is a first tuning pass, not a required wait. All-ready, R toggling,
  clickable buttons and timeout already existed; preserve that server flow
  rather than adding another ready protocol. Spectators with no selected
  character are excluded from the displayed quorum, as on the server.
  No claim of runtime visual or pacing verification: CMake and SDL headers
  are absent, no client/WASM build is available. Human playtest needed.
- **Status:** Built, needs review
- **Where:** `include/ArenaData.h`, `include/MatchReadiness.h`,
  `src/ArenaHud.cpp`, `tests/test_match_readiness.cpp`,
  `tests/test_camping.cpp`, `CMakeLists.txt`

## 2026-11-23: Infusion ground labels one step larger
- **Decision:** Increase dropped infusion part-name text from 13 to 14 px;
  keep its position, colour, outline, bob and all other pickup labels unchanged.
- **Pillars:** Clarity serves: slightly larger text targets the playtest
  readability feedback (#42). Strategic Crunch is neutral: no timing or loot
  rules change. Comradery in Competition is neutral: access to loot is
  unchanged. Creative Builds & Dynamic Play is neutral: no infusion effects
  or drop variety change.
- **Why:** A one-pixel local increase is the smallest size step; changing the
  shared text helper would enlarge unrelated UI. No pillar conflict identified;
  larger labels could overlap in dense loot, so rendered review is still needed.
  `make build` and `make test` are blocked by missing CMake. Visual testing
  is blocked by no native client or WASM build; no visual result is claimed.
- **Status:** Built, needs review
- **Where:** `src/ArenaView.cpp` (`ArenaView::drawPickup`)

## 2026-11-16: Controller reticle reaches as far as the hero does; ally abilities snap
- **Decision:** (both requested by a human after a question from Noah; the
  numbers are the agent's call.)
  - **Reach:** at full tilt the right stick puts the reticle as far out as
    the longest ability in that hero's kit that lands on a chosen spot,
    instead of a fixed 320 px for everyone: Suds 420, Zephyr and Presidente
    460, Isaac 520, Nyx 560, Mina 580. Heroes with no such ability keep 320.
    The near end stays at 110 px, and aiming by walking stays at 200 px.
  - **Ally snap:** Isaac's Lifeline and Blessing and Zephyr's Gale's Embrace
    go to the ally closest in angle to the way the stick points, within 35
    degrees and within range (520 px for Isaac, 700 for Zephyr), not the
    ally nearest the reticle. That ally wears a green ring the whole time
    the controller is in use, and the reticle jumps onto them while the
    button is held. Nobody in the cone: the ability behaves as before
    (Blessing and Embrace on yourself, Lifeline on the ground).
- **Pillars:** Clarity: the reticle now shows where a placed ability will
  really land, and the ring shows who gets a support ability before it is
  spent. Comradery in Competition: a support on a controller can reach a
  team-mate across the fight as a mouse player can.
- **Why:** with the fixed 320 px reticle a controller player could not use
  the full range of five kits, and landing a reticle within 130 px of a
  moving team-mate with a stick is hard. Rejected: raising the reach to
  580 for everyone (melee heroes would aim at space they cannot hit). Costs
  to know about: long-range heroes get coarser close-in placement, since
  the same stick travel covers more ground; on a controller Isaac's
  Blessing stops at 520 px where the mouse has no limit; while an ally
  button is held, any other ability fired aims at that ally too; and the
  ring is one more mark on screen for Isaac and Zephyr. The reach table in
  `include/PadAim.h` is a copy of numbers in `src/CharacterKits.cpp` and
  must be kept in step by hand. Not yet tried on a real controller.
- **Status:** Accepted (requested by a human); numbers need review
- **Where:** `include/PadAim.h`, `include/PadState.h`, `src/InputSystem.cpp`,
  `src/ClientPrediction.cpp`, `src/ArenaHud.cpp`, `tests/test_inputsystem.cpp`

## 2026-11-24: Crash intro shows the planet's pink-cracked side
- **Decision** (requested by a human, issue #46, playtest 2026-11-22): the
  intro planet is turned so the side with the glowing pink cracks faces the
  camera, just left of the disc's centre on the day side (rotation
  X -5°, Z 353°, was X 15°, Z 200°). The light, rim, framing and the ship's
  impact point (lower right, night side) are unchanged.
- **Pillars:** Clarity / tone: the first frame of a match reads as an alien
  world, not an Earth clone. No other pillar is affected.
- **Why:** The cracks are one small patch of the Meshy texture; the old
  rotation put them on the far side. They were placed on the lit side
  rather than near the impact point, because the impact is on the night
  side where they would be lost in shadow. The patch is small, roughly 60 to 100 px
  across on a 1440 x 810 screen, so it reads but is subtle. If it should
  read more strongly, a follow-up could boost the pink in the bake or add a
  glow; that was left alone here because the issue asked for orientation
  only.
- **Status:** Accepted (requested by a human)
- **Where:** `tools/cutscene/render_intro.py`, `assets/cutscene/planet.png`

## 2026-11-23: Infusion grades step 2: the 32 Refined and Exalted effects
- **Decision** (requested by a human: "move to step 2" of issue #44): every
  genus now has a Refined and an Exalted effect in every tree, as tabled in
  `specs/infusion-grades.md` section 3. Raw builds something, Refined pays
  it off, Exalted changes how you play. Numbers are first guesses.
  Differences from the tables (listed in the spec under "Built as"):
  - **Rupture** pops at 10 poison stacks (the poison cap is 30, which play
    never reaches) and **Flashpoint** at 5 burn stacks (burns refresh
    their time instead of adding to it, so a 10 s burn never happens).
  - **Puppeteer** doubles the confused enemy's already-doubled hits on its
    friends and gives you the kill. **Ghost Step** hides you from
    targeting. **Phantom** is contact damage only: nothing body-blocks
    players already. **Supernova** is a 300-radius blast plus the molten
    field on every third cast, since the four cores differ too much for
    "double radius".
  - Cryo Sanctuary does not fire on the blow Last Stand catches (the
    overlap the spec flagged).
- **Pillars:**
  - **Creative Builds:** serves; this is what step 1 was waiting for. Deep
    builds now play differently (Glacier plants you, Phantom wants you in
    the crowd, Avalanche wants you moving), and several cross genera:
    Brittle and Corrosion help any teammate, Splinter and Diamond Heart
    feed on any freeze, Fuel feeds a Magnarok core's Cauterize. Risk: some
    effects may dominate; nothing is balance-tested yet.
  - **Strategic Crunch:** serves. Combining now buys a real new effect, so
    wide vs deep is a real choice instead of "deep is a trap".
  - **Comradery:** serves. Corrosion, Symbiote, Psychic Link, Brittle and
    Cryo Sanctuary help the crew; none hurts or blocks an ally. Puppeteer
    gives you kills your confused enemies make, which were nobody's before;
    it takes nothing from a teammate.
  - **Clarity:** weakens slightly. Each effect shows with existing effect
    visuals (rings, bursts, beams, zones, status icons), but Miasma Heart
    pulses a ring every second and several Exalted auras stack around one
    player; that may be busy with four ascended players. Not checked on
    screen in this step.
- **Why:** Alternatives rejected: changing burns to add duration (would
  change the Raw effect and the Cauterize core, out of scope);
  per-core "double radius" Supernovas (four special cases for one
  effect).
- **Verified:** one test per effect plus the Last Stand overlap in
  `test_infusions` (Debug, asserts on); full suite passes. `ArenaSim
  --suits` (new: bots start with every item at every grade) ran two full
  matches in a Debug build with each bot ascending a different genus, no
  crashes. Balance is not measured: the sim's bots do not play well
  enough to judge it.
- **Status:** Accepted (requested by a human); numbers Built, needs review
- **Where:** `src/Infusions.cpp` (effects), `include/Player.h`
  (`gradeTimer`, `gradeCounter`, `dominateTarget`), `include/Infusions.h`
  (`onEnemyDied`, `puppeteerOf`), `src/AbilitySystem.cpp`,
  `src/EnemySystem.cpp` (Puppeteer), `src/ArenaData.cpp` (text),
  `tests/test_infusions.cpp`, `tests/arena_sim.cpp` (`--suits`),
  `specs/infusion-grades.md`

## 2026-11-23: Infusion grades: combine to go deep; deeper effects differ and lock you in
- **Decision** (issue #44; full text in
  `specs/infusion-grades.md`):
  - **Grades.** Drops are Raw (I). Two infusions of the same genus and
    grade combine into one of the next grade at the ship: Raw → Refined
    (II) → Exalted (III). The target item's part survives; part stats
    scale with the Raw inside (×1, ×2, ×4), so combining moves stats but
    never loses them. Nothing splits back.
  - **Depth needs grade.** Tree tiers 1 and 2 take any grade, tier 3
    needs Refined, tier 4 needs Exalted. A full tree costs 8 Raw (was 4).
  - **Different effects per grade.** Each genus × tree gets a Refined and
    an Exalted effect (32 new effects) on top of today's Raw effect.
    Raw builds something (stacks, a status), Refined pays it off in a new
    way (a burst, a team effect), Exalted changes how you play (Plague
    Carrier, Phantom, Glacier, Inferno Heart...).
  - **Lock-outs.** Combining is permanent. The first Refined in a tree
    attunes it to that genus (only that genus after). The first Exalted
    slotted makes you that genus's Ascendant: one capstone genus per
    match.
  - The round depth cap (2 / 3 / 4) stays for the first build, to be
    removed if sims show it never binds.
- **Pillars:**
  - **Creative Builds** decided it (main pillar of the issue): builds now
    form over the match instead of all being open the whole time, and
    Exalted effects make a deep build play differently, not just hit
    harder. It trades a little of the 2026-11-17 freedom to mix genera:
    a tree's deep half is now one genus. The shallow suit stays mixed, so
    Purebred vs Hybrid Vigor is still a real fork.
  - **Strategic Crunch:** serves. Every pair of infusions is wide (two
    slots, two talents) vs deep (one slot, a tier-3 node, a new effect),
    and Ascension is a one-way door with a confirm step.
  - **Comradery:** serves. Five of the new effects help the team
    (Corrosion, Symbiote, Psychic Link, Brittle, Cryo Sanctuary); none can
    hurt or block an ally. The Ascendant title shows off a player's build.
  - **Clarity:** weakens slightly. Grades and attunement are two more
    rules on the suit screen; the spec answers with one pip language
    everywhere, a "why is this blocked" tooltip and a confirm before
    Ascension. 32 new effects need hit feedback of their own when built.
- **Why:** Playtest 2026-11-22: upgrades came too fast; with one slot per
  drop a player fills 13 to 17 of 17 slots in a match (estimate from the
  drop code; the sim could not be built here). Rejected: 3 → 1 recipe
  (an Exalted would cost 9 Raw, so almost nobody would reach a capstone);
  locking the whole suit to one genus at the first Refined (kills mixed
  builds); starving drops instead (makes exploring less rewarding, against
  the camping decision of 2026-11-19). **Against the Genera and Infusion
  doc:** the doc's scaling is "more infusions of the genus, a stronger
  effect" and the doc never mentions grades or lock-outs; this keeps that
  rule for Raw effects and adds grades on top. Pacing numbers are
  estimates and must be measured with ArenaSim once built. Four open
  questions are listed at the end of the spec.
- **Built (step 1, 2026-11-23):** grades, combining (drag an item onto a
  twin in the pack, or press C), the depth requirements, attunement,
  Ascension with a confirm step, grade dots on every item and slot, the
  "why is this blocked" tooltips, an Ascension flash plus a banner the
  whole crew sees, and the Ascendant title on the scoreboard and suit
  summary. F6 now gives one of every item at every grade. Checked in the
  running client (slot, block reasons, combine by key and by drag,
  Ascension, banner, scoreboard) and in `test_infusions`.
  - **Step 2** (the 32 Refined and Exalted effects) is built: see the
    entry above.
  - **Differs from the spec:** the Ascendant title is not drawn over the
    health bar at night (scoreboard, suit and banner only). An Exalted or
    Refined item in a shallow slot also attunes that tree (the rule is
    "the first Refined-or-better in a tree"); the slot tooltip warns.
  - **Pacing still unmeasured.** ArenaSim bots now combine when nothing
    else fits, but they only collect 1 to 9 infusions a match (they do not
    chase loot or objectives), so the sim cannot judge pacing. One bot
    reached tier 3 in a seed-11 run; none ascended. Needs a human
    playtest.
- **Status:** Accepted (spec approved by a human, 2026-11-23); step 1
  Built, needs review
- **Where:** `specs/infusion-grades.md`; `include/ArenaData.h`,
  `src/ArenaData.cpp` (grades, `slotBlock`, attunement, Ascension, graded
  text), `include/Player.h`, `src/Infusions.cpp` (`combineInfusions`,
  grade-aware `slotInfusion`), `include/NetworkProtocol.h`,
  `src/NetworkProtocol.cpp` (`InfusionCombinePacket`, grades on the
  wire), `src/MatchDirector.cpp`, `src/ServerGameState.cpp`,
  `src/ArenaHud.cpp` (suit screen, scoreboard, banner),
  `tests/test_infusions.cpp`, `tests/test_network_protocol.cpp`,
  `tests/arena_sim.cpp`

## 2026-11-22: Scrap is a counted currency; turret repairs cost scrap
- **Decision:** Scrap is a count, not one heavy piece.
  - Every kill can drop a little: swarmers 35% for 1, casters 50% for 2,
    brutes always 3, elites always 4.
  - A scrapyard pays a bundle of 10.
  - Carried scrap is banked by walking into the ship's ring, as before.
  - Carrying 10 or more slows you; less is light.
  - Going down drops your whole pile as one pickup.
  - Units went up tenfold: ship tiers cost 30 and 50 (were 3 and 5), the
    hull repairs 18 per scrap (was 180 per piece), score is 10 per scrap
    banked.
  - A derelict turret repair costs 8 carried scrap and takes 1 s (was
    free and a 10 s channel). The cost is checked when you start and paid
    when you finish, so walking away costs nothing.
  - Anyone who goes down, leaves or disconnects now stops working on an
    objective, before its timer ticks.
- **Pillars:** Strategic Crunch serves: every kill moves you toward a
  choice, and scrap in hand is a live trade-off (repair a turret now,
  carry it home for the ship, or stay light). The 10 s sit-and-channel was
  dead time, and is gone. Clarity serves: the carry prompt says how much
  you hold and the crew's progress toward the next tier ("ship 18/30"),
  the turret says its price, and drops are labelled "SCRAP +n".
  Comradery: neutral; scrap is per carrier, banked for the crew.
- **Why:** Playtest (#37, #38). Kill income is tuned to match the old one:
  a thug pack used to pay about 5 units (a 10-unit piece at 50% from the
  elite) and now pays about 5.75. Turrets now compete with the ship for
  scrap, so ship tiers come a little later if the crew buys turrets. The
  heavy-load slow keeps the old "the haul home is the cost" for big loads
  without punishing pocket change. **Trade-off:** the repair noise's pack
  used to arrive mid-repair (fight while you channel); it now arrives
  after a 1 s repair, so you fight it on the way home. Bots in ArenaSim
  kill too little to measure the economy; it needs a playtest.
- **Status:** Built, needs review
- **Where:** `include/ArenaData.h` (Tuning, PickupId::scrap),
  `src/MatchDirector.cpp`, `src/ServerGameState.cpp`, `src/ArenaHud.cpp`,
  `tests/test_points_of_interest.cpp`

## 2026-11-22: Derelict turrets are the roof turret, broken; scrap has a model
- **Decision:**
  - The derelict turret objective draws the roof turret's own sprites,
    dimmed. The gun slumps on its mount with the barrel tipped down,
    smoking and sparking. Once repaired, only the empty mount is left (the
    gun is on the ship's roof).
  - Scrap pickups and big carried loads use a new baked sprite from the
    team's Meshy model (`art/models/Scrap.glb`, fetched free and cut from
    3 million to 20,000 triangles with `shrink.py`; actor
    `tools/sprite_forge/actors/scrap.py`). The pile grows with the amount
    and sits in a soft amber glow.
- **Pillars:** Clarity: one turret look to learn, broken and then fixed on
  the roof; loot reads on the dark ground.
- **Why:** Playtest (#39): the objective had its own code-drawn gun that
  looked nothing like the turret it becomes. The scrap model was supplied
  by a human.
- **Status:** Accepted (requested by a human)
- **Where:** `src/ArenaView.cpp` (`drawDerelictTurret`, `drawPickup`),
  `src/ArenaWorld.cpp`, `assets/sprites/actors/Scrap.png`

## 2026-11-22: Esc always closes whatever is on top
- **Decision:** Esc closes the top-most thing on screen before it does
  anything else, in this order: the settings panel, the suit screen (B),
  the inventory (I), the pause menu. With nothing open, it pauses. The
  intermission suit screen is the night itself, so Esc there still opens
  the pause menu. On the title screen, Esc with settings open closes them
  instead of moving on to character select.
- **Pillars:** Clarity: one key always gets you out, with no menu that
  traps you (playtest, issue #40).
- **Why:** In playtest, Esc did nothing on the inventory screen, and with
  the suit screen open it paused the game behind the suit. Each system that
  draws an overlay closes its own (`UISystem::closeTopOverlay`), and
  `InputSystem` asks it first, so the input code doesn't need to know
  every panel.
- **Status:** Accepted (requested by a human)
- **Where:** `src/InputSystem.cpp`, `src/UISystem.cpp`, `src/ArenaHud.cpp`,
  `tests/test_inputsystem.cpp`

## 2026-11-20: Crash intro between character select and the first round
- **Decision:** When the whole crew has picked, the match plays a 16.8 s
  crash intro (new `MatchPhase::Intro`) in place of the 3 s lobby count-in:
  - 0 to 7 s: the planet from space, fading up out of black over 3.5 s,
    still, letterboxed; distress sirens far off behind the camera, getting
    closer.
  - About 7 s: the ship (ShipPatched, the intact RV, before it crashes)
    bursts past the camera from the lower right on fire, hull burning and
    boosters streaming flame, and falls away into the planet over 5.5 s.
    The siren and fire roar peak, sweep across the speakers and drop in
    pitch (Doppler).
  - 12.5 s: a flash where it hits. 12.7 s: cut to black, the crash.
  - 13.3 to 16 s: the world fades in on the burning wreck; every player
    gets up off the ground (their death clip played backwards).
  - 16.8 s: round 1 starts and control unlocks. No count-in.
  - Between confirming a character and the intro starting, the screen holds
    black (the lobby used to flash for a frame while sprites loaded).
  - **Hold Space 0.6 s to skip**, for the whole crew. Skipping jumps to the
    fade-in, so everyone still sees the crew get up.
  - The server owns the clock; every client draws the same moment, and the
    round timer only starts after the intro. **First Contact starts with
    the intro** (under the sirens) and plays on into round 1 without a
    break, as the landing's music.
  - First playtest (2026-11-20): 12 s felt rushed and jarring; lengthened
    to 16.8 s with a slower fade-up and a slower fall.
- **Pillars:** Clarity: it shows where you are (a planet), why (you
  crashed) and that the burning wreck is your ship, before the HUD asks
  anything of you. Comradery: one shared moment for the crew, and one
  skip for everyone, so nobody waits on anyone. It trades against
  **Strategic Crunch**: 16.8 s of no decisions at the start of every match.
  To limit that, it is short, skippable by anyone, replaces the old 3 s
  count-in, and the round clock does not run during it.
- **Why:** Requested. The art is not hand-painted. The planet is the Meshy
  model "Earthlike Planet" (fetched free, cut down with `shrink.py`, no
  credits spent) and the ship is ShipPatched, both rendered by
  `tools/cutscene/render_intro.py`. The planet's day/night line and rim are
  computed, not lit in Blender, so they can be placed exactly. Flames,
  smoke and glow are drawn live by the game (effects are light, per the art
  direction). The soundtrack is synthesised (`make_intro_audio.py`), so
  nothing needs crediting; it is the weakest part and a recorded siren and
  crash would improve it. Rejected: a pre-rendered video (big, and it
  cannot cut to the live world for the get-up); skip by Esc (Esc opens the
  pause menu); a skip vote (slower, and the intro is short).
  Known shortcut: the get-up is the death clip reversed, not a real
  get-up animation; a proper `getup` clip per character would read better.
- **Status:** Accepted (requested by a human)
- **Where:** `src/ArenaIntro.cpp`, `MatchDirector::startIntro`,
  `SfxSystem::onMatchState`, `MusicSystem`, `Arena::Intro` in
  `include/ArenaData.h`, `tools/cutscene/`, `assets/cutscene/`

## 2026-11-19: Playtest round two: readable ground, drops, pacing, probe, turrets, music
- **Decision:** The rest of the same playtest's notes.
  - **Walls and water read as walls and water.** Impassable ground that is
    not water (peaks, and land the generator seals off as unreachable) was
    painted with the walkable "high" ground, so it read as a gentle shaded
    slope you could not climb. It now has its own dark, cracked `cliff`
    tile. In game every walkable/blocked edge gets a rim: pale rock with an
    ink shadow on walls, a cyan foam line on water.
  - **Ground colours:** the PNW forest floor ("moss") was a dark blue-teal,
    close to the lakes; it is now a dark green. Damp ground by water is
    earthy instead of blue-grey. Lakes and sea keep the blue and get
    brighter glints.
  - **Infusion drops** are a dark token ringed in the genus colour with the
    genus's mark inside (Venoxarid a venom drop, Cerebrian an eye,
    Frigidariant a snowflake, Magnarok a flame), a pillar of the genus's
    light, and the part's name. Picking one up shows a banner ("+ VENOXARID
    EYE / Infusion! Slot it into your suit at the ship") and the mark
    bursts out of the hero in a ring; a burst of pickups shows one banner.
  - **Suit depth is paced by the match:** tree tiers 1 and 2 can be filled
    from night 1, tier 3 from night 2, tier 4 from night 3. Locked-by-round
    slots show dimmed with "Tier N opens on night M".
  - **Derelict turrets** are a hold: 10 s (was 4 s) in a 110 px circle (was
    70), and starting a repair draws one pack (4 bodies, +1 per extra
    crewmate) from 650 px out on the side away from the ship, once per
    turret.
  - **Crashed probes scan instead of being hauled.** Dig it out (4 s) and
    it boots where it lies: the land within 3,000 px is mapped for the
    whole crew (objectives there appear on the map and minimap), plus the
    usual score and infusion. Scrap is still the one thing you haul.
  - **A crash site** around every landing: ash ground with a ragged edge to
    about 1,300 px, cleared of plants, strewn with wreckage. The landing
    music plays there: it starts inside 1,300 px and holds out to 1,700 px
    (was a plain 2,000 px circle, which cut across biomes).
  - **Music is a radio.** Every place playlist is a channel that keeps
    playing on the match clock. Moving between places is a 0.6 s fade, and
    the channel picks up where its song would be now; a channel first heard
    mid-match joins a song partway in.
- **Pillars:**
  - **Clarity** decided most of it: invisible walls, water that looked like
    ground, a drop that did not look like loot, and a pickup with no
    feedback were all things the playtest could not read. The rims are a
    line per edge and can look busy in a maze of blocked tiles (the edges
    are tile steps, so they zigzag on diagonals).
  - **Creative Builds:** serves. With objectives paying one or two
    infusions, one tree filled in round 1; capping depth by round keeps
    early luck going wide across trees, so builds form over the match.
    Trades a little Crunch: an early lucky run can no longer cash in.
  - **Strategic Crunch:** serves. A turret is now a defend-the-point
    trade-off (time and a fight for a permanent ship gun) instead of a
    free 4 s tap next to the ship. The probe's scan is a time-for-intel
    choice that suits the explore-and-camp rounds; it no longer plays the
    same as a scrapyard.
  - **Comradery:** serves. A turret repair goes best with someone guarding;
    a probe's map is shared by everyone.
- **Why:** Alternatives rejected: starving infusion drops (would make the
  map less rewarding to explore, against the camping change); making the
  probe a second haul with a different reward (still the same verb as
  scrap); true overlapping crossfades (SDL_mixer plays one music stream;
  would need decoding to sound channels). Not verified by playing: the
  music was only unit tested (no audio device here); the other three
  genus marks were not seen on screen (only Venoxarid spawns now); the
  turret pack and probe scan are covered by tests and logs, not a live
  look. The rims, the crash site, drops and the pickup banner were checked
  in the running client.
- **Status:** Built, needs review
- **Where:** `tools/maps/generate_planet.py` (materials `cliff`, `ash`,
  crash site, turret props, probe text) and the regenerated
  `assets/maps/planet.tmx` / `planet_tiles.png`; `src/ArenaView.cpp`
  (`drawBlockedEdges`, `drawPickup`, `onLocalPickup`), `include/ArenaDraw.h`
  (`drawGenusGlyph`), `include/ArenaData.h` (`suitTierCap`, turret and
  probe tuning), `src/ArenaData.cpp`, `src/Infusions.cpp`,
  `src/ArenaHud.cpp`, `src/MatchDirector.cpp` (`onRepairNoise`),
  `src/ServerGameState.cpp`, `src/TiledMap.cpp`, `src/FogOfWar.cpp`,
  `src/ArenaClient.cpp`, `include/NetworkProtocol.h` (`Reveal`),
  `src/MusicDirector.cpp`, `src/MusicSystem.cpp`, `docs/design/MUSIC.md`,
  `docs/design/MAP_PIPELINE.md`; tests in `test_infusions`,
  `test_roof_turrets`, `test_music_director`

## 2026-11-19: No Blue Zone; the crew camps where night finds it
- **Decision:** A round has no zone. The planet is open, nothing hurts you
  for being far out, and nobody is teleported home or killed at nightfall.
  Night falls where each player stands, and nobody can move until dawn.
  - **At the ship** (inside its safe radius): full heal, carried scrap is
    banked, the suit opens, and the ship's next tier can be bought (only by
    someone camped there).
  - **In the wild:** heal 40% of max health, +20% per crewmate within
    500 px (one camp). Scrap stays in hand. The suit stays shut.
  - **The downed:** carried into a crewmate's camp if one is within 500 px
    (revived there at the camp's heal); otherwise they wake at the ship at
    full health and lose any scrap they carried.
  - **Dawn:** the next round starts where everyone camped. Each wild camp
    (crewmates within 500 px count as one) gets an ambush 420 px away: a
    pack of size 4 at dawn 2 and 5 at dawn 3 (a thug genus fields about two
    thirds of that). Nothing comes for the ship's camp. The first morning
    and the boss fight still start at the ship.
  - **The finale keeps its shield** (950 px, deadly outside), shown as
    before. Banners now say "DAYBREAK", "NIGHT IS FALLING" (25 s left) and
    "NIGHT"; the HUD shows distance to the ship instead of to the zone edge.
    Away from the ship the night shows a camp panel (who is in camp, the
    heal, the dawn threat) instead of the suit screen.
  - The debug skip-phase key no longer sends everyone home.
- **Pillars:**
  - **Requested by a human (Noah) after a playtest:** the zone felt small,
    even in round 3, and the run home every night cut exploration short.
  - **Strategic Crunch:** trades. The closing zone was the round's main time
    pressure and is gone. In its place, every nightfall is a decision with a
    real cost on both sides: walk home (dead time, but full heal, banked
    scrap, suit, ship tier) or camp out (keep your position and the time,
    pay with a thinner heal, unslotted infusions and a dawn fight). Removing
    the forced walk home also removes dead time.
  - **Comradery in Competition:** serves. Camping together heals more and
    is the only way a downed crewmate wakes where they fell; a split crew
    faces more ambushes. Nobody is punished for a teammate's choice.
  - **Creative Builds & Dynamic Play:** serves. Runs differ by where the
    crew ends each day; mobile kits can range farther.
  - **Clarity:** neutral. The rules are new, so the night panel and banners
    spell them out. The ship's ring still marks the safe camp.
- **Why:** Requested. The alternative (keep the zone, widen it) kept a
  pressure that worked against the isolation and exploration the playtest
  asked for. Risks to watch:
  - The rounds may feel slack without a closing edge. If so, add pressure
    that grows with distance from the ship (stronger packs far out) rather
    than bringing back a wall.
  - The ship takes raids while the crew is away; that is part of the
    trade-off.
  - Bots in `ArenaSim` still head home at dusk; a full match runs to
    victory, but bot camping behaviour is not simulated.
  - The numbers (40%, +20%, 500 px, ambush size) are first guesses.
  - **Not yet playtested.**
- **Status:** Accepted (requested by a human) for removing the zone and
  camping in place; the heal, ambush and downed rules are built, need review
- **Where:** `src/MatchDirector.cpp` (`makeCamp`, `dawnAmbush`,
  `updateRound`, `updateZoneDamage`), `include/MatchDirector.h`,
  `include/ArenaData.h` (camp tuning), `include/AbilitySystem.h` and
  `src/AbilitySystem.cpp` (night movement lock), `src/ArenaHud.cpp`
  (`drawCampPanel`, HUD line, minimap), `src/ArenaView.cpp`,
  `src/ArenaClient.cpp` (banners), `tests/test_camping.cpp`, `PLAYTEST.md`

## 2026-11-19: Playtest fixes: stuck objectives say what they want; Jeff stands up to harvest
- **Decision:** From a playtest where four objectives could not be
  finished:
  - **Crashed Probe** drops off at the ship where this match landed. The
    drop-off was the ship's spot when the map loaded, so after "every match
    lands somewhere new" it pointed at an empty site.
  - **Outpost / Med Pod**: a camp guard counts for its camp wherever it
    dies, even after it was provoked into chasing someone out (it used to
    count only where it fell). A camp cleared by fighting, with nobody
    pressing F, now pays the player who landed the last kill (score, loot,
    camp spawns off); before, it completed with no payout.
  - **Guarded Gate**: killing the guardian opens the gate. Pressing F at the
    gate still opens it early and enrages him (Berserk x5), as before.
  - **Prompts**: each objective says what it wants: outpost and med pod show
    guards down (n/m); the med pod says when it is unlocked; the gate names
    both ways to open it; frogs say catch, carry, release, with a POND ring
    and label drawn while a frog is carried; the probe says "dig out".
  - **Jeff**: pressing Acquire Biomass on treads stands him back up on legs
    (dropping the treads' Haste) and harvests, instead of being greyed out.
- **Pillars:** Clarity (the main one: the game state did not say what to
  do, and the player was told "hold your ground" at a gate that needed a
  key press). Comradery: fighting a camp clear pays the team, not nobody.
  Strategic Crunch: no dead time standing at a finished objective. Jeff's
  change trades a little of the treads' commitment (Creative Builds:
  choosing a mode had a cost) for one less disabled button.
- **Why:** These were bugs or missing feedback rather than tuning. For the
  gate, opening on the guardian's death was chosen over a "[F] open" prompt
  after the kill because the player had already done the hard part. The
  remaining playtest notes (zone and night return, landing-zone biome,
  music, terrain readability, drops, offence-track pace, turret and probe
  design) are open questions, not decided here.
- **Status:** Built, needs review. Not yet checked in a live match.
- **Where:** `src/ObjectiveSystem.cpp`, `include/ObjectiveSystem.h`,
  `include/Objective.h`, `src/TiledMap.cpp`, `src/ServerGameState.cpp`,
  `include/Enemy.h`, `src/EnemySystem.cpp`, `src/ArenaHud.cpp`
  (`drawPrompts`), `src/ArenaView.cpp`, `src/CharacterKits.cpp` (JeffKit),
  `src/ArenaData.cpp`, `tests/test_points_of_interest.cpp`,
  `tests/test_jeff_kit.cpp`

## 2026-11-19: Audio settings in the Esc menu
- **Decision:** Esc > Settings shows Master, Music and Sound effects
  sliders (percent) and Mute all. Changes apply live while dragging and are
  saved to `settings.ini` on release; no Save or Cancel. Slider levels are
  squared (50 % is about -12 dB), master multiplies both channels. The M
  key and the checkbox are one mute, now saved. The panel's Graphics
  fields (window size, fullscreen, VSync) and its controls list were
  removed from it: nothing applied the Graphics fields, and the controls
  list was out of date (it said Space attacks). They stay in
  `settings.ini`.
- **Pillars:** Clarity: you hear each change as you make it, the mute
  state is visible, and the panel no longer offers settings that do
  nothing. Strategic Crunch: in a match the pause menu is a quick in and
  out; live apply with no Save step keeps it short, and Esc can't throw
  changes away.
- **Why:** The sliders already existed but were not connected to any
  audio, and mute was a separate per-session toggle in each system. The
  committed `settings.ini` had `muted=true` (someone's saved file), which
  would have muted everyone once mute was saved and applied; it is now
  `muted=false`. A squared curve was chosen over linear because linear
  amplitude sounds almost unchanged across the top half of the slider.
- **Status:** Accepted (requested by a human) for the sliders; the live
  apply, the curve and removing the Graphics fields are built, need review
- **Where:** `src/UISystem.cpp` (`renderSettingsPanel`), `include/Settings.h`,
  `src/MusicSystem.cpp`, `src/SfxSystem.cpp`, `include/EventBus.h`,
  `tests/test_settings.cpp`, `docs/design/SFX.md`

## 2026-11-19: Every ability sounds like what it draws
- **Decision:** Ability casts make sounds, built from what the cast draws
  rather than picked per ability. The shape (slash, cone, burst, ring,
  beam, projectile, lob, zone, dash, tether, shield, or a generic blip for
  a cast that draws nothing) gives the main sound. The theme (Holy, Optic,
  Fire, Nanite...) adds a tint at 55 % volume, so a theme always sounds the
  same, as it always has the same colour. Your casts play up front (basic
  attack 60 %, the rest 90 %); teammates' play at 40 % of that, fading
  with distance and panned. A cast with nothing drawn yet waits up to
  450 ms and sounds when its shape appears (wind-ups). Shapes no cast
  claims (enemy attacks, ship effects, delayed blasts) stay silent. The
  clips are CC0 placeholders from four Kenney packs. The per-ability
  result is the table in `docs/design/SFX.md`.
- **Pillars:** Clarity: every cast is heard and tells you its kind (beam,
  dash, blast) and its theme, with yours distinct from your teammates'.
  Creative Builds: new kits, infusion core casts and theme combinations
  sound with no extra work, and themes keep one identity. Comradery:
  teammates' casts are audible nearby but never cover yours. Trades
  against Clarity in one way: with four players there is more sound, so
  every shape and tint has gaps and voice caps. Enemy telegraphs still have
  no sound, so for now nothing guarantees an enemy wind-up cuts through.
  Trades against character identity ("characters should play differently,
  not just look different"): kits that share a theme and shape sound alike
  (Isaac's and El Presidente's Holy cones, Wade's and Jeff's Steel), which
  signature sounds per character should fix.
- **Why:** About 50 abilities across 12 kits; hand-picking each from stock
  packs would be slow and would not survive kit changes. The shape and
  theme are already in the events the client gets. Alternatives rejected:
  one sound per slot (says nothing about the ability), and per-ability
  picks now (left for signature sounds). Four abilities send no cast event
  when tested without their setup and stay silent until they do. Your own
  casts sound when the server confirms them, so online they lag by the
  round trip.
- **Status:** Accepted (requested by a human) for having ability sounds;
  the rules and numbers above are built, need review
- **Where:** `include/AbilitySounds.h`, `src/AbilitySounds.cpp`,
  `src/SfxSystem.cpp`, `assets/sfx/ability/`,
  `tools/sfx/make_ability_sounds.py`, `docs/design/SFX.md`

## 2026-11-19: Placeholder hit sounds
- **Decision:** Hits make sounds. A short punch when an enemy is hit
  (louder for bigger hits), a heavier impact on a crit, and a grunt when
  your own hero is hit. Teammates being hit and damage-over-time ticks
  are silent. Enemy hits fade with distance from your hero (silent past
  1,400 px) and pan with where they land. Each sound has three pitch
  variants, a minimum gap (35 / 60 / 250 ms) and a voice cap (4 / 2 / 1).
  The clips are CC0 placeholders from Kenney's Impact Sounds pack.
- **Pillars:** Clarity: every hit now has sound as well as a flash and a
  number, and your own hurt sound stands apart from everyone else's hits.
  Gaps, caps and silent ticks keep a four-player fight readable rather than
  loud. Comradery is traded a little: you don't hear a teammate getting
  hit. That keeps the mix clean, but a later "teammate in trouble" cue
  could fill the gap.
- **Why:** The user asked for hit feedback from a free library to get
  started. Kenney's site was unreachable from the build environment, so the
  clips came from an npm package that bundles Kenney's CC0 packs (credited
  in `assets/sfx/CREDITS.md`). These are generic clips, not sounds made for
  this game's inked-heroes-on-a-dark-world look; replace them when real
  sound design starts. Enemy attack telegraphs are the next sound Clarity
  needs. Known gap: your own hits on enemies sound the same as your
  teammates' hits, because the server's Damage event does not say who
  dealt the hit. Adding the attacker to that event would let your hits be
  crisp and up front and theirs quieter, which serves both Clarity and
  Comradery (your contribution is audible).
- **Status:** Accepted (requested by a human) for having hit sounds; the
  rules and numbers above are built, need review
- **Where:** `include/HitSounds.h`, `src/HitSounds.cpp`, `src/SfxSystem.cpp`,
  `assets/sfx/`, `tools/sfx/make_hit_sounds.py`, `docs/design/SFX.md`

## 2026-11-18: Every match lands somewhere new; objectives are fixed places
- **Decision:** The planet has four landing sites; each match lands on a
  different one (random, never the last), so the storm, the zone and the
  run home move with it. The ship brings its own: its hull, player spawns
  and the two derelict turrets. Objectives and their camps are fixed places
  on the planet, the same every match; one is in play when the ship lands
  within 9,000 px of it, so neighbouring sites share ground. Each site's
  near ring is its own; its mid and far rings are filled to their usual
  counts, counting what neighbours already put there. A match has 28 to 34
  objectives in play (one site had 32 before) and peaks at about 74
  enemies (85 before). The zone's size, the round times and the return to
  the ship are unchanged.
- **Pillars:** serves Creative Builds & Dynamic Play (each run lands among
  a different mix of biomes, genus ground and objectives; across four
  sites, all eight biomes are in play) and keeps Strategic Crunch (the zone
  and the return home are as tight as before; the bigger planet adds no
  running). Fixed objectives serve the "learn the planet over months" idea:
  places are known, which ones matter changes with the landing. Neutral for
  Comradery and Clarity.
- **Why:** The designer asked whether the zone and the return to the ship
  were too limiting on the bigger map. They were not: the limit was one
  fixed landing, which left most of the planet (and half the biomes and
  their music) out of play. First built with each site carrying its own
  objectives; the designer asked for objectives in fixed places with only
  the ship's own (the turrets) coming with the landing, which is what this
  is. A first fixed version over-shared (81 objectives at one site); the
  ring quotas fixed that. Not built: the crew choosing the landing (a vote
  would add a decision), a flight between sites (the ship jumps at the end
  of a match). The unused sites' crash trenches stay on the ground as old
  scars.
- **Status:** Built, needs review
- **Where:** `tools/maps/generate_planet.py`, `src/ServerGameState.cpp`
  (`chooseLandingSite`), `src/MatchDirector.cpp` (`moveShip`),
  `src/CollisionSystem.cpp` (hull per site), `src/TiledMap.cpp`,
  `src/ClientPrediction.cpp`, `tests/arena_sim.cpp` (`--matches`),
  `tests/test_planet_map.cpp`; ctest `PlanetMatches`

## 2026-11-18: Music follows the match, the party and the biome
- **Decision:** The designer's music rules are built (`docs/design/MUSIC.md`,
  `MusicDirector`): the intermission/character select song in the lobby and
  between rounds; First Contact from landing until it ends; the landing
  zone's two songs in the ship's home ring (2,000 px); the biome's songs
  elsewhere; the ship biome's boss music in the boss fight (any boss music
  if it has none). Mood: Confident while everyone stands (always, solo),
  Alone for the last one, Weakened between. Decided with the designer: 3 of
  4 alive is Weakened; the landing zone is the home ring, not the small
  crash basin; boss music comes from the ship's biome. Added by me: a new
  place needs 5 s of standing in it, a worse mood 1.5 s, a better one 6 s,
  and a biome without music keeps what plays; tracks shuffle and crossfade
  over 1.5 s. 31 tracks imported (133 min of playlist time, 96 MB of OGG at
  -16 LUFS) with `tools/music/import_music.py`.
- **Pillars:** serves Strategic Crunch (the music turns as the crew falls,
  pressure you hear) and Clarity (the party's state is audible: Weakened
  and Alone tell you without looking at the HUD). The holds trade a little
  Clarity (the music lags a death by 1.5 s) for steadiness; without them a
  revive or a trip home flips the track.
- **Why:** The designer's spec, with the three open points asked and
  answered. First Contact (4.4 min) is longer than round 1 (2.5 min): it
  fades out as the intermission starts, accepted by the designer. Short of six minutes: every Tidal
  category (no boss track), PNW Alone, City Boss. The web build preloads
  every asset, so it now downloads 96 MB more before it starts; streaming
  music on demand there is a follow-up.
- **Status:** Accepted (requested by a human) for the rules; Built, needs
  review for the holds, crossfade and fallbacks
- **Where:** `include/MusicDirector.h`, `src/MusicDirector.cpp`,
  `src/MusicSystem.cpp`, `assets/music/`, `tools/music/import_music.py`,
  `tests/test_music_director.cpp`

## 2026-11-18: Genus territories actually load; biome dressing is drawn
- **Decision:** (1) Fixed the map loader reading every land tile as
  region 15: the generator paints regions with row 1 of `terrain_data`
  and the loader ignored the row. Since planet v1 the whole planet has
  been one territory each match (one genus everywhere); now its 15
  territories each get their own genus as designed. (2) The engine reads
  the Biome layer (`TerrainGrid::biomeAt`, `include/Biome.h`). (3) Code
  placeholders for the biome dressing: fir 9 to 14 m, snowy fir 8 to 11 m
  with snow on the bough tips, rainforest tree 6 to 9 m trunk under a 6
  to 9 m canopy, moss-hung cypress 6 to 10 m, palm 6 to 9 m, saguaro 3 to
  5 m, grass 0.7 m, reeds 1.2 m, sea stacks 6 to 15 m. All dark and
  inked, with a slight sway; everything taller than a hero thins to a
  ghost with a hero behind it.
- **Pillars:** serves Creative Builds & Dynamic Play (the genus patchwork
  now differs every match, so drops, camps and infusions vary by where you
  go, as the region design intended) and Clarity (each biome reads by its
  silhouettes, heroes stay the brightest thing and are never hidden by
  trees). Trades a little against Clarity: forests add screen clutter
  around fights; the dressing stays off pads and trails, and density can
  be lowered in `VEGETATION`.
- **Why:** Asked to make the biomes visible in game and readable by the
  engine for music. The region bug was found while adding the biome layer
  and is fixed in the same place; `tests/test_planet_map.cpp` guards it.
  The client was not run here; the loader and the dressing code were
  compiled and checked outside the game.
- **Status:** Built, needs review
- **Where:** `src/TiledMap.cpp`, `include/TerrainGrid.h`, `include/Biome.h`,
  `src/ArenaWorld.cpp` (`drawVegetation`), `tests/test_planet_map.cpp`

## 2026-11-18: The planet is laid out in earth-like biomes
- **Decision:** The planet is a continent of eight biomes laid out like a
  compressed North America: Pacific Northwest on the west coast, Arctic as
  its colder, higher northern part, a mountain spine down the continent
  with the desert in its rain shadow, the tidal coast (San Diego) south of
  where the spine meets the sea, with a Baja-like peninsula, plains through
  the middle, the city on the north-east shore, swamp around the east bay
  and jungle in the hot south-east. Genera do not drive biomes: up to 15
  genus territories sit inside biomes and are still dealt per match.
  Numbers: 720 x 720 tiles (about 840 m by 420 m, ~3.6 times the old
  tiles); biome shares 6% (tidal) to 28% (plains); a straight sprint
  through a biome takes 17 to 28 s at the median; a match's storm covers
  two to four biomes. The ship sits on crash site 0 (plains, PNW, desert);
  two more candidate sites are written to the map. Each biome has its own
  ground (same low value, different hue), relief, water (walkable ice,
  marsh and tide pools; deep lakes block) and dressing kinds. The city
  grows from 9 to 23 buildings. Objectives also weigh biome (frogs and
  gas by the swamp, scrap and med pods in the city).
- **Pillars:** serves Clarity (each biome reads at a glance by ground
  hue; the spine is a readable wall with four passes) and Creative Builds
  & Dynamic Play (crash sites at different junctions give different biome
  mixes, once the game picks one per match). Trades against Strategic
  Crunch: the land is bigger, and most of it sits outside a match's storm
  until crash sites vary per match; the objective rings around the ship
  are unchanged, so a match's travel is not longer. The spine adds detours
  to reach the far side; trails go through its passes.
- **Why:** The designer asked for biomes big enough that music (three
  categories, at least six minutes each) does not switch every few
  seconds, and for the layout to feel real and natural. The first layout
  put the tidal coast west of the forest (San Diego on the Oregon coast),
  let snow meet grassland directly, and had mountains that did not explain
  the climate. The spine and the wet/dry sides fixed all three. Kept small
  on purpose: the ground is one draw batch without culling, so a much
  bigger map needs renderer work first. The tidal coast, PNW and Arctic
  are the smallest (17 to 18 s straight runs). Snow is the one light
  ground and pushes the dark-world rule; it is kept cool and below the UI.
  Not done: biome props are not drawn by the engine yet (no placeholders),
  the engine does not read the Biome layer, music does not follow biomes,
  and the genus deal ignores biology. The map was not loaded in game here
  (no build environment).
- **Status:** Built, needs review
- **Where:** `tools/maps/generate_planet.py`, `assets/maps/planet.tmx`,
  `docs/design/MAP_PIPELINE.md` ("Biomes"),
  `docs/prototype/planet_overview_biomes.png`

## 2026-11-18: Scenery at real scale against the heroes
- **Decision:** Everything the planet draws is sized in real metres
  against a 1.8 m hero (1 m = 55 world px, `Config::World::METRE`, same
  constant in `generate_planet.py`). Reference sizes are in
  `MAP_PIPELINE.md`, "Scale". Highlights:
  - **Town:** 8 m streets around 14 m blocks (half split by a 2 m alley),
    buildings two storeys at the edge to five in the middle (3.5 m each),
    with 2.2 m doors and a window per storey. The city region now holds 9
    buildings instead of 158 toy blocks. Lamps are 4.5 m, about one per
    15 m of street; signs hang 2.5 to 4.2 m up.
  - **Set pieces:** the outpost is a watchtower with its hut on a deck 6 m
    up, on legs a hero stands between. The scrapyard has a 9 m crane, and
    its heaps stay below waist height and behind the zone. Med pod 1.3 m,
    probe 1.9 m, turret 2.5 m, gate 6 m.
  - **Landmarks:** monolith 14 m, spire 24 m, ribcage 24 m long, freighter
    28 m long. Their cleared pads and solid cores grow to match.
  - **Wilds:** boulders 0.7 to 1.5 m, ruin columns 1.5 to 4.5 m, flora about
    2.2 times bigger, crash wreckage ~2 m pieces at half the old count with
    room to walk between them.
  - The buildings' fade-to-ghost now also covers the monolith, spire, crater
    shard and freighter (`ArenaView::ghostAlpha`).
- **Pillars:** serves Clarity (scale reads at a glance; objectives read as
  places; heroes are never hidden by scenery). Neutral for Crunch, Comradery
  and Creative Builds: no rules, timings or zone radii changed. Trades
  slightly against Clarity: taller scenery covers more of the screen, and
  an *enemy* behind a building or landmark is still hidden.
- **Why:** The human playtest found the hero "the size of a kaiju" next to
  the town, lamps and outposts: lamps were 58 px (about 1 m), towers two
  heroes high, a tile 0.65 m. Asked for real scale. The tallest things
  were kept below "real city" heights on purpose: five storeys at most,
  so a building stays on screen and the ghost fade can cover it. Sprawl was
  not kept: at real scale the city region fits only a few blocks, so it
  now reads as the city's outskirts. That trades against `MAP_PIPELINE.md`'s
  "streets and towers"; a denser city needs a bigger city region. The
  scrapyard heaps were first drawn up to 1.6 m and hid heroes walking past,
  so they were cut to waist height. Terrain height (peaks under 5 m) and
  the ship (~11 m) were left alone and are noted as known gaps.
- **Status:** Accepted (requested by a human: real scale). The exact sizes
  are Built, needs review.
- **Where:** `include/config/WorldScale.h`, `src/ArenaWorld.cpp`,
  `tools/maps/generate_planet.py`, `assets/maps/planet.tmx`,
  `docs/design/MAP_PIPELINE.md`

## 2026-11-18: The planet replaces the arena: a place, not a training room
- **Decision:** The default map is now a generated planet
  (`assets/maps/planet.tmx`, from `tools/maps/generate_planet.py`), built
  against the first-pass "SPEC: Map Design" and "On Setting" docs. The
  prototype arena stays loadable with `--map`.
  - **Bigger and not round:** an island in a dark sea, about 2.2 times the
    arena across (380 tiles), with fingers and a bay. The storm's radii
    scale with the map (`zone_scale` 1.75: 3,500 / 4,375 / 5,075 by round),
    and so does the "far objective" distance (3,325). Some far places sit
    in fingers past round 3's storm.
  - **Elevation:** terraced hills and ridged mountain ranges, drawn as a
    lifted, slope-shaded ground mesh. Gameplay-neutral as the spec defines
    elevation: free to climb, attacks unaffected. Peaks, lakes and the sea
    are impassable and shape the routes; passes are carved so all land
    connects to the ship.
  - **Discovery:** the compass of genus quadrants is gone. The planet has a
    fixed zone template (a crash basin, seven wild regions, the city) and
    the server deals the four genera to the regions in shuffled hands
    **every match**. Drops, camps and objective rewards follow the region.
    The minimap shows only explored land, tinted by the genus that holds
    it. Unvisited places and landmarks glow through the fog as columns of
    light (amber for far places).
  - **Objectives are places:** each type has a set piece instead of the
    reticle (outpost watchtower, med pod, scrap heap and crane, probe in a
    dent, frog pond, spore vents, sealed gate, turret). Their ring is faint
    until you are close or it is in play. Placement follows context: frogs
    and spores by water, outposts on high ground, scrap in the crash field
    and the city. 30 places in three rings (8 near, 12 mid, 10 far), 73
    camp guards.
  - **Rhyme and reason:** a scorched crash trench, trails from the ship to
    every place (merging into roads home), five landmarks on sight lines,
    the city's outskirts on the north-east shore with neon in the district
    genus's colour and the real city's skyline past the shore, and about
    1,900 props (flora dressed per genus, boulders, ruins, bones, debris,
    lamps, signs) kept off pads and trails.
  - **Rocks** (Isaac's Lifeline anchors) keep their rules and spacing but
    are drawn as broken outcrops instead of cut octagonal blocks.
  - **Asset slots:** every prop kind, landmark and objective type draws
    real art from the sprite manifest if it exists (`Prop_<kind>`,
    `Prop_flora_<genus>`, `Objective_<type>`), else a code placeholder.
  - **N** jumps a free camera between the city and the landmarks, for
    reviewing the scenery.
- **Pillars:**
  - **Clarity** and **Creative Builds & Dynamic Play** decided it. The
    human's problems: flat, tiny, round, the genus layout given away, every
    objective the same reticle, no reason to the layout, "a dead training
    room". Objectives now say what they are by silhouette (Clarity), and
    the per-match genus deal means no two runs route alike (Dynamic Play).
  - **Strategic Crunch serves and weakens.** Serves: far places beyond the
    storm are a real gamble, and the genus deal makes "where do we go for
    the build we want" a fresh decision each match. **Weakens:** the
    2026-11-15 decision kept places 600 to 900 px apart to limit dead
    time; on the planet they are at least 850 px apart and often 1,200 or
    more, with trails, props and beacons along the way but no fights. Watch
    walking time in playtests; the fixes are more places per ring, patrols
    on trails, or traversal (zip lines, Lifeline-style tools).
  - **Clarity, small costs:** city towers can hide a hero behind them (they
    fade to a ghost when one is); mountain faces do not fade yet. The fog
    image is drawn flat, so its edge sits a little low on high ground.
  - **Comradery in Competition:** neutral; a bigger map makes splitting up
    a stronger option.
  - **Art direction:** the world stays dark and low in value, with genus
    colour arriving as light (flora glow, neon, landmark pools), as
    `ART_DIRECTION.md` asks. The placeholders are inked prisms, not the
    comic look; real art comes through the slots. The old PixelLab tiles
    and WFC generator (pixel art) are not used.
- **Why:** The human asked to fix the map's feel now and be set up to
  layer in art in parallel, AI-first, with Tiled kept as an option for hand
  fixes. A generator gives a whole planet from rules in one command, so
  improving a rule improves every place at once. Verticality (cliffs that
  block melee but not shots) was not built: enemies have no pathfinding and
  would snag on cliffs. Per-match objective site selection and several
  seeds per map are the next steps for variety. Checked: full bot matches
  on the planet finish (god mode reaches Victory; a normal match finishes),
  unit tests pass, frames from the WASM client reviewed.
- **Status:** Built, needs review
- **Where:** `tools/maps/generate_planet.py`, `assets/maps/planet.tmx`,
  `include/TerrainGrid.h`, `src/TileRenderer.cpp` (height mesh),
  `src/ArenaWorld.cpp` (scenery, set pieces, beacons), `src/ArenaView.cpp`
  (`toScreen` lift, rings, rocks), `src/ArenaHud.cpp` (minimap, N tour),
  `src/MatchDirector.cpp` (region deal, zone scale), `src/CollisionSystem.cpp`
  (blocked cells), `docs/design/MAP_PIPELINE.md`

## 2026-11-18: Jeff (G3F-0427, the Recycler Bot), a ranged Striker
- **Decision:** Jeff is playable, with the kit as the human specified it.
  Prototype numbers: 260 health, 240 speed.
  - **Biomass Reactor (passive):** +3% move speed and +5% damage per
    Resonance stack, up to 10. Resonance fades 20s after the last harvest.
  - **LMB, Thermal Disassembly:** a beam that hits the first enemy in line
    (470 reach, 12 damage every 180ms). Each shot adds 7 heat; at 100 it
    overheats into a 1.6s reload. Heat drains at 45/s once he has not fired
    for 0.3s.
  - **RMB (hold), Acquire Biomass:** every enemy that dies, killed by
    anyone, leaves a pile of remains for 12s. Releasing vacuums up every
    pile within 90 to 280 reach (growing with a 1.4s hold), +1 Resonance
    each. With nothing in reach, most of the cooldown comes back.
  - **Q, Reverse of Installation:** a wide (46 half-width), 620-long
    piercing beam. It discharges all Resonance first, then deals 40 + 16
    per stack to everything in the line (200 at 10 stacks); the passive
    does not count the discharged stacks a second time.
  - **LSHIFT, They See Me Rollin':** toggles tank treads: double base run
    speed and +2 Haste, but no Acquire Biomass. Pressing it again returns
    the legs and removes that Haste. He goes back to legs on death and at
    round start.
- **Pillars:**
  - Strategic Crunch: serves. Heat makes every burst a choice of when to
    stop. Resonance is a trade-off: keep the stacks for speed and damage,
    or cash them in on Q. The remains rot in 12s, so harvesting is urgent,
    and treads trade the harvest for speed.
  - Comradery in Competition: serves. Anyone's kill feeds Jeff, so the
    team's fight is his fuel ("when I win, we win"). Only Jeffs use the
    remains, so no one is denied anything.
  - Creative Builds: serves. His damage scales with stacks, so it combines
    with every damage infusion, and the tread Haste works with Haste-based
    talents.
  - Clarity: serves, with one risk. The remains glow cyan and pulse when
    about to rot, the vacuum's reach is drawn while RMB is held, and heat
    shows beside him and on the LMB button (red and steaming while
    venting). The risk: in big fights the remains add clutter on the floor.
  - **Against ARCHETYPES.md (flagged):** Strikers have mid mobility.
    Treads (x2 speed and +2 Haste, x1.4) with 10 Resonance (x1.3) come to
    about 3.6x base speed, faster than any Playmaker or Winger. Built as
    requested. If it proves too much, cap the Resonance speed on treads or
    lower the tread multiplier.
- **Why:** this is the kit from the character design; the numbers are
  first-pass tuning. The engine gained two generic kit hooks: an enemy
  died anywhere (Jeff's remains), and a multiplier on all the damage a
  player deals (Resonance).
- **Art:** two generated bodies, `Jeff.glb` (legs) and `JeffTreads.glb`,
  fetched from Meshy and shrunk locally (no credits spent). Each is its
  own sheet, and the game swaps them on the toggle. The nozzle arm makes
  the model lopsided, so each actor sets its centre line by hand
  (`CENTRE_X`, as Isaac does). The joint fits are waiting on a human,
  and the sheets are not baked yet.
- **Status:** Built, needs review
- **Where:** `src/CharacterKits.cpp` (JeffKit), `src/ArenaData.cpp`,
  `src/ArenaView.cpp`, `src/ArenaHud.cpp`, `tests/test_jeff_kit.cpp`,
  `tools/sprite_forge/actors/_jeff_body.py`, `jeff.py`, `jeff_treads.py`

## 2026-11-18: Isaac's Lifeline anchors to Kade's mirrors
- **Decision:** Kade's mirrors (anyone's) count as terrain for Lifeline.
  Isaac bonds to whichever rock, hull face or mirror is nearest the
  cursor (an ally near the cursor still comes first), heals as he would
  from a rock, and on release is pulled to the mirror's glass, stopping
  against it. If the mirror goes while he is bonded (Kade sets a fourth
  one down, or the round ends), the bond breaks and there is no pull.
- **Pillars:**
  - Creative Builds: serves. A cross-kit combo: Kade places anchors
    where Isaac needs them, in open ground with no rock.
  - Comradery in Competition: serves, with a small risk. It rewards the
    two players working together, but Kade replacing his oldest mirror
    can break Isaac's bond mid-cast. That is a side effect, not a way to
    grief, but watch for it in playtests.
  - Clarity: slightly weaker. As with the ship, mirrors in reach are not
    rimmed for Isaac the way rocks are.
- **Status:** Accepted (requested by a human)
- **Where:** `src/CharacterKits.cpp` (IsaacKit), `tests/test_isaac_kit.cpp`

## 2026-11-18: Isaac's Lifeline anchors to the ship
- **Decision:** The ship's hull counts as terrain for Lifeline: aim at
  the ship and Isaac bonds to the nearest face of its current tier's
  footprint, heals, and is pulled there on release, exactly as with a
  rock. Only the current tier counts.
- **Pillars:**
  - Strategic Crunch: serves. A Lifeline to the ship is a fast way home
    at the end of a round, and cuts dead time walking back.
  - Creative Builds: serves. Isaac's mobility now works with the match's
    home base, not just with rocks.
  - Clarity: slightly weaker. Rocks in reach are rimmed for Isaac; the
    ship is not. Its size makes it an obvious anchor, but add a hint if
    playtesters miss it.
- **Status:** Accepted (requested by a human)
- **Where:** `src/CollisionSystem.cpp` (terrainNear),
  `tests/test_isaac_kit.cpp`

## 2026-11-18: Scrap upgrades the ship: dug out, then a fort
- **Decision:** Scrap delivered to the ship still repairs 180 hull, and
  now also goes into the crew's bank. Between rounds (intermission only)
  anyone can spend the bank on the ship's next tier: the UPGRADE SHIP
  button on the suit screen, or U. Tier 1, "dug out and loosely patched"
  (`art/models/ShipPatched.glb`), costs 3 scrap; tier 2, the fort
  (`art/models/ShipFort.glb`), costs 5 more. Each tier:
  - raises max hull 1500 / 2000 / 2600 and repairs it fully;
  - widens the safe zone 420 / 480 / 560 and its healing 4% / 5% / 6% of
    max health a second;
  - makes the roof turrets hit harder and reach further (75 / 95 / 115
    damage, range 560 / 620 / 680);
  - swaps the ship's look and its collision footprint (Tiled types
    `hull`, `hull1`, `hull2`; only the current tier's is solid). The new
    hull stands on the crash site, level, facing the same way. Anyone
    left standing inside it is moved out in front.
  After an upgrade the suit screen stands aside for 3.5 s and a "SHIP
  UPGRADED" banner plays, so the crew sees what it built. A new tier
  is repaired in full, so its fires are out until raiders hurt it again.
  The old 3-scrap reward (an invisible 14-damage gun at the ship's
  centre, "SHIP TURRETS ONLINE") is removed.
- **Pillars:**
  - Strategic Crunch: serves. Every haul home is now worth twice
    (repair now, upgrade later), which makes the "one more objective or
    head back" choice weightier. Higher tiers ease late pressure (more
    hull, bigger safe zone), which the later rounds' bigger raids are
    meant to offset; watch whether a fort makes round 3 too safe.
  - Comradery in Competition: serves. The bank is shared and anyone
    can spend it, and the hauler still scores 100 per scrap.
  - Clarity: serves. The ship's look says its tier at a glance, the HUD
    shows "Scrap n/cost" in green with [U] when an upgrade is affordable,
    and the removed invisible gun was the least readable thing about the
    ship.
  - Creative Builds: neutral. Upgrades are a fixed path, not a choice of
    build.
- **Why:** Requested by a human, who supplied both models and picked the
  rules (upgrades at intermission, all four kinds of perk, costs 3 then 5,
  remove the old scrap gun). The numbers for each perk are first guesses.
  The fort's look hints that the crew may never leave the planet; how
  that plays into a match ending is an open question.
- **Status:** Accepted (requested by a human); the per-tier numbers need
  playtesting
- **Where:** `include/ArenaData.h` (SHIP_TIER_*), `src/MatchDirector.cpp`
  (onShipUpgrade), `src/CollisionSystem.cpp` (hull tiers),
  `assets/maps/arena.tmx`, `src/ArenaView.cpp` (SHIP_TIER_LOOK,
  WRECK_SPOTS), `src/ArenaHud.cpp`,
  `tools/sprite_forge/actors/ship_patched.py`, `ship_fort.py`,
  `tests/test_roof_turrets.cpp`

## 2026-11-18: The match opens just after the crash, with the hull at 35%
- **Decision:** The ship starts every match at 35% hull (525 of 1500),
  heavily damaged and burning, instead of at full health. Each scrap
  banked still repairs 180, so about five hauls bring it back to full.
- **Pillars:**
  - Strategic Crunch: serves. The hull is in danger from the first raid,
    so hauling scrap home competes with exploring from the start.
  - Clarity: serves. The opening shot is a smoking, burning wreck, which
    tells the story, and the fires die down as the crew repairs it.
  - Comradery: neutral. Creative Builds: neutral.
- **Why:** Requested by a human ("the ship has just crashed and is
  heavily damaged"). 35% is a first guess. Risk: a raid early in round 1
  can now end the match (the ship being destroyed is a loss). The bot
  simulator cannot judge this, because its bots neither bank scrap nor let
  raiders reach the hull; 5 seeds all ended in victory with the hull
  untouched. Playtest the first raid.
- **Status:** Accepted (requested by a human); the 35% needs playtesting
- **Where:** `include/ArenaData.h` (SHIP_START_HEALTH),
  `src/MatchDirector.cpp` (resetMatch)

## 2026-11-18: Repaired Derelict Turrets become roof turrets on the ship
- **Decision:** Each Derelict Turret objective the crew repairs stands up
  one cannon on the ship's roof (two mounts; the human's Meshy model
  "RV Spaceship Roof Cannon", `art/models/ShipTurret.glb`). Nothing stays
  at the objective; the old 3-second Wound aura there is gone. A roof
  turret swivels on its round base to the nearest enemy within 560 of its
  mount (300 deg/s, 16 drawn headings), fires once it is within 12 deg,
  and deals 75 a shot every 1.1 s (a grunt, 70 health, in one shot). It
  kicks back and flashes at the muzzle. A kill goes to the player who last
  hit the enemy (score, kill count, loot, on-kill infusions); an enemy no
  player touched dies with no credit. Turrets fire during rounds and the
  boss fight and come down with the next match. Banner: "ROOF TURRET
  ONLINE".
- **Pillars:**
  - Comradery in Competition: the turret never steals a kill. It finishes
    what a player started and the credit is theirs, so it backs up fights
    near home instead of competing with the crew.
  - Clarity: the guns are visible on the roof, turn toward their target
    before firing and recoil with a flash; the hit shows a damage number.
  - Strategic Crunch, slightly weakened: two guns at 68 DPS each make
    the ship much safer against raids and make fighting near home easier.
    The trade-off is the time spent repairing them instead of scavenging.
    Watch whether players camp by the ship once both are up.
- **Why:** Requested by a human ("high damage", kill credit to the last
  player to hit). 60 damage was tried first and does not one-shot the
  grunts on the arena map, so it went to 75. The older scrap reward
  ("SHIP TURRETS ONLINE" after 3 scrap) was removed on 2026-11-18 when
  scrap started buying ship tiers.
- **Status:** Accepted (requested by a human); the numbers (75 damage,
  1.1 s, range 560, turn rate) are first guesses and need review
- **Where:** `src/MatchDirector.cpp` (onTurretRepaired, updateRoofTurrets),
  `include/ArenaData.h` (ROOF_TURRET_*), `src/ArenaView.cpp`
  (drawRoofTurrets), `tools/sprite_forge/actors/ship_turret*.py`,
  `tests/test_roof_turrets.cpp`. Playtest cheat: F2.

## 2026-11-18: The crashed ship is solid, and it burns
- **Decision:** The hull has a collision footprint: 11 stepped boxes
  ("ShipHull_*", Tiled type `hull`) following the lower body of the
  hull as drawn, from the rubble at the nose to the rockets. Players and
  enemies are blocked; raiders now attack the nearest face of the hull
  instead of walking to its centre. Anything standing south of the
  footprint is drawn in front of the whole ship. Spawns and the "bring
  everyone home" spot moved to open ground in front of the hull. The
  wreck smokes and burns: the cab and a rocket nozzle always smoulder
  (it crashed), and as hull health drops the smoke thickens and up to four
  more spots catch fire (at 25%, 45%, 65% and 80% damage).
- **Pillars:**
  - Clarity: the ship's health can be read at a glance from how much of it
    is on fire, and you can no longer walk over the hull.
  - Strategic Crunch, slightly weakened: going around the 11 m hull is
    a few seconds' walk. The drop-off and safe rings still reach past it,
    so delivering scrap is no slower.
- **Why:** Requested by a human; the previous entry flagged the missing
  collision as the next fix. The footprint follows the hull image rather
  than the model's true ground contact: the rockets point up into the air,
  so the true contact is only the nose and a strip of empty-looking
  ground below the hull, which would block where nothing is drawn.
- **Status:** Accepted (requested by a human); the footprint shape and
  the fire thresholds need review
- **Where:** `assets/maps/arena.tmx`, `include/CollisionSystem.h`,
  `src/EnemySystem.cpp` (shipPoint), `src/ArenaView.cpp`
  (drawShipWreckage, depth sort), `src/MatchDirector.cpp`
  (bringPlayersHome)

## 2026-11-17: The ship is a crashed RV with rockets, at true scale
- **Decision:** The ship is now the human's model (`art/models/Ship.glb`, a
  crashed RV-turned-spaceship nose down in rubble). It is baked by the
  sprite forge at the heroes' scale: about 11 m bumper to nozzles, some
  510 px on screen, against heroes under 2 m. The old flat sprite was a
  192 px sailing ship and stays only as a fallback. The ship's radii grow
  to reach past the bigger hull:
  - enemies attack it within 240 (was 110);
  - drop-off within 300 (was 190);
  - "inside for the night" within 420 (was 300).
- **Pillars:**
  - Clarity: home base is unmistakable and in the same inked style as the
    cast.
  - Strategic Crunch, slightly weakened: the bigger safe and drop-off
    circles make the trip home a little shorter. Revisit the numbers if
    rounds feel loose.
- **Why:** The human said the ship was far too small and the wrong kind of
  ship, and supplied the model. The radii had to grow, or drop-off would
  sit inside the hull's image. Nothing blocks movement yet: players and
  enemies walk over the hull, which reads worse now that it is big. That
  needs a collision footprint next.
- **Status:** Built, needs review
- **Where:** `tools/sprite_forge/actors/ship.py`,
  `assets/sprites/actors/Ship.png`, `src/ArenaView.cpp` (drawShip),
  `include/ArenaData.h` (SHIP_* radii), `tools/sprite_forge/forge.py`
  (one-row sheets for big props)

## 2026-11-17: Kade's mirrors: held placement, out-of-the-glass reflection, Full Release, Mirror Step
- **Decision:** The rest of Kade's kit.
  - **Mirrors (passive):** person-high (1.9 m, his height) panes that stand
    until replaced, 3 at most; a 4th replaces the oldest. Each faces one
    of 8 ways. Anything that strikes one leaves **straight out of its
    glass**: his beams (RMB and Q) and allies' projectiles. Each mirror
    turns a beam once.
  - **LMB, Refraction Wall:** held. The press pins a blue hologram of the
    mirror at the cursor (reach 240), and circling the cursor around it
    turns the glass, snapped to 8 ways. A floor arrow shows where struck
    things will go. On release he dashes (150 ms) to arm's length, slaps
    the floor, and the mirror swings up out of it.
    - The new mirror joins his previous one with a beam (push 160) that
      stays as a barrier between consecutive mirrors, oldest to newest.
      Crossing it gives Knockback 120 and +1 Expose, at most once per
      enemy every 0.9 s.
    - **Charges, not a cooldown** (the human's call): 3 charges, one per
      mirror, with a 350 ms lockout between drops, so three can go down
      almost at once. A spent charge comes back after 5 s, one at a time.
      With 3 mirrors standing, the next drop replaces the oldest, but only
      once a charge is back. He moves slowly while aiming.
  - **Q, Full Release:** a 3 s beam that follows the cursor at 200°/s,
    reach 620. After each mirror it turns, at least 320 is left. Stuns
    whatever it touches (0.8 s, refreshed every 0.5 s). He moves at 30%
    while it runs and can cast nothing.
    - Then he is **spent** for 1.2 s: rooted, hunched over his knees,
      violet smoke curling off him. Cooldown 16 s.
  - **LSHIFT, Mirror Step:** needs a mirror. He leaves a mirror where he
    stands (facing the way he went) and comes out just past the mirror
    nearest the cursor. That mirror is never the one replaced. Cooldown
    8 s.
  - **HUD:** three charge pips on the LMB box. A lit pip is a charge
    ready, and the next charge fills from the bottom as it comes back. With
    none left, the box greys out with a countdown. While he aims a 4th
    mirror, the one it will replace flickers in the world.
  - A mirror Kade is standing in does not catch his own beam as it leaves
    him; the human's playtest showed that confusing.
- **Pillars:**
  - Creative Builds: mirror angles make a geometry puzzle. Beams can be
    routed round corners and allies' shots bounced. The barrier, the Q and
    the step all depend on where the mirrors stand.
  - Comradery: teammates' projectiles use his mirrors too, so placing them
    for the team is "when I win, we win".
  - Clarity: the hologram, the facing arrows, the slot pips and the
    "next to go" flicker. The Q telegraphs its whole bent path.
  - Strategic Crunch: the spent window is a real cost after the Q, and
    Mirror Step spends a mirror slot.
- **Why:**
  - **Pinned by the human:** reflection out of the glass, the held
    hologram with 8 facings, the slot indicator, the dash-and-slap, the
    mirror's height, and the Q's recovery with smoke.
  - **Trade-off, flagged:** the slap puts the mirror where his hand lands,
    so placement reach dropped from 380 to 240 and placing moves him
    toward it. That is less safe and less far, and takes him toward
    danger. Raise MIRROR_RANGE in KadeKit if it feels cramped; the dash
    lengthens to match.
  - **My calls, not asked for:**
    - the barrier joins consecutive mirrors whatever their facing;
    - enemy projectiles pass through mirrors (only the players' turn);
    - mirrors cannot be destroyed yet, although the passive says "until
      destroyed";
    - a mirror whose Kade is down keeps standing, but its barrier stops.
  - **Replaced:** my first Q relayed light through every mirror,
    nearest-next. The human's facing rule is predictable and gives the
    player control, so it replaced that.
  - Numbers are prototype tuning.
  - **Checks:**
    - `silhouette.py --legacy` flags no look-alike for the mirror.
    - It does flag Kade himself against VenoxaridGrunt (0.85), Wade and
      old Presidente. That comes from his idle pose, not this change, and
      weakens Clarity until his idle gets a stronger shape.
    - ArenaSim's bots do not play Kade, so there is no balance run.
- **Status:** Built, needs review
- **Where:**
  - `src/CharacterKits.cpp` (KadeKit), `src/AbilitySystem.cpp`
    (findZone/endZone, mirror-turned projectiles),
    `include/ArenaData.h` (KadeMode, mirrorFacing), `src/ArenaData.cpp`;
  - `src/ArenaView.cpp` (mirrors, hologram, barrier, smoke, clips),
    `src/ArenaHud.cpp` (pips), `src/ArenaClient.cpp`;
  - `tests/test_kade_kit.cpp`, including the human's mirror-to-mirror
    bounce;
  - sprites from `tools/sprite_forge/actors/kade.py` (slap, release_hold,
    spent, step, all code-posed, for the human to polish) and
    `kade_mirror.py` (model `art/models/KadeMirror.glb`);
  - `docs/prototype/kade_kit.gif`.

## 2026-11-17: Kade joins the roster with Focused Blast (RMB) only
- **Decision:** Kade (the Prism) is playable as a **Playmaker** (240 HP,
  255 speed), with the human's kit text on the HUD. Only **Focused Blast**
  works: hold up to 1.5s, release an optic beam from the visor along the
  aim. Reach 200 to 430, half-width 16 to 46, push 70 to 240, all growing
  with the charge; a full charge also Stuns for 1s. Cooldown 6s. No
  damage (Playmakers deal none); hits still count for on-hit infusions.
  Refraction Wall, Full Release and Mirror Step are listed but refuse to
  cast ("Not in the game yet"), as is the passive (mirrors). (Since built:
  see "Kade's mirrors" above.)
- **Pillars:** Clarity: the charge reads at a glance (his pose follows
  the charge level, a dashed ring builds round his head, the visor
  brightens, arcs crackle) and the beam shows its reach and width before
  it pushes. Strategic Crunch: a 6s cooldown and a 1.5s hold make the
  full-charge stun a commitment. Creative Builds / Comradery are **weak
  until the mirrors exist**: the kit's identity (beams reflecting off
  mirrors, barriers) is not built, so today he is a pusher with a stun.
- **Why:** The human asked for the RMB in the game first. "Blast radius"
  follows the KADE RMB reference sheet: a wider, longer beam, not an
  explosion at the cursor. Playmaker because the kit is all crowd control
  (knockback, stun, barriers), per ARCHETYPES.md. The numbers are
  prototype tuning. A new effect colour, Optic (VHS blue, magenta
  streaks), keeps his light distinct from Wind and Ice.
- **Status:** Built, needs review
- **Where:** `src/CharacterKits.cpp` (KadeKit), `src/ArenaData.cpp`,
  `src/ArenaView.cpp` (clips, charge effects, optic beam),
  `include/NetworkProtocol.h`, `include/ArenaDraw.h`; sprite
  `assets/sprites/actors/Kade.png` (poses posed by hand in the pose
  editor; run, hit and death are code-built stand-ins);
  `docs/prototype/kade_focused_blast.gif`

## 2026-11-17: Kade's rig gets collarbones and closing fists (opt-in)
- **Decision:** The sprite forge's skin can add finger joints (hands that
  close into fists) and collarbones (shoulders that shrug and roll) for an
  actor that asks for them. Only Kade uses them; no other actor changes.
- **Pillars:** Clarity: fists and shoulder posture read in the silhouette
  (a clenched charge, a hunched brace).
- **Why:** The human could not pose Kade's release key without moving the
  shoulders, and asked for fists that close as the move charges.
- **Status:** Built, needs review
- **Where:** `tools/sprite_forge/skin.py`, `tools/sprite_forge/actors/_rig.py`,
  `tools/sprite_forge/pose_editor.html`

## 2026-11-17: Infusions are items; the suit is a core plus four tiered trees
- **Decision** (requested by a human, from the Genera and Infusion doc):
  - **Items.** An infusion is a genus plus a body part: Talon (+6%
    damage), Hide (+12 max health), Eye (abilities recharge 6% faster),
    Sinew (+4% move speed). Drops roll the part at random; the genus still
    follows the territory. The part's effect applies wherever the item is
    slotted (core or tree), per copy. Items in the pack do nothing yet.
  - **Core.** The first infusion must go in the core and gives that
    genus's core ability (E), as before. Permanent for the match.
  - **Trees.** Offense, Defense, Mobility and Genealogy are each four tiers
    deep. Tier 1 is one slot (the "leg" out of the core); tiers 2 to 4 are
    two options each, and taking one closes the other. A tier opens once
    the tier above is filled. Every slot gives its **talent** plus the
    infusion's **genus effect for that tree**; each infusion of the same
    genus in the same tree raises that effect's level. Different genera can
    now share a tree (both effects run); nothing is ever overwritten.
    Slots are permanent for the match (no respec).
  - **28 talents** (`SUIT_NODES` in `src/ArenaData.cpp`): Offense: Killer
    Instinct; Opening Strike / Relentless; Affliction / Executioner;
    Bloodlust / Focus Fire. Defense: Plating; Second Wind / Regrowth;
    Guardian / Thorns; Last Stand / Share the Load. Mobility: Light Frame;
    Quick Recovery / Slipstream; Hit and Run / Tailwind; Blitz / Escape
    Artist. Genealogy: Bloodline; Purebred / Hybrid Vigor; Overcharge /
    Shared Gift; Apex Mutation / Feedback Loop. Numbers are first guesses.
  - **Built to grow.** The layout is one data table; adding options to a
    tier (width) or tiers to a tree (depth) is a table row plus the
    talent's code. Up to 64 nodes fit without changing the network format.
  - **Suit screen** follows the doc's sketch: core in the middle, each tree
    growing into its own corner, pack on the left, a "your suit" summary on
    the right. Hovering a pack item shows the doc's tooltip (the item's own
    effect, then the genus effect for each tree with its next level).
- **Pillars:**
  - Crunch: serves. Each tier is a permanent either/or, and with about 0
    to 6 tree slots filled per match in the bot sims, where to spend
    scarce infusions is a real choice.
  - Comradery: serves. Five talents pay off for the team (Focus Fire,
    Guardian, Share the Load, Tailwind, Shared Gift); none can hurt an
    ally. Share the Load can bring its owner down, by their own choice.
  - Creative Builds: serves, with a caveat. Genera now mix inside a tree,
    and Purebred vs Hybrid Vigor makes mono-genus vs mixed suits a real
    fork. But a third of the talents are flat numbers (Plating, Light
    Frame, Killer Instinct, Bloodline...), and the doc asks for talents
    "really impactful like League runes": those are the first to replace.
  - Clarity: mostly serves on the suit screen (open slots pulse in the
    selected item's colour; closed options grey out). In combat, the
    damage talents (Opening Strike, Executioner, Affliction, Relentless,
    Blitz) have no hit feedback of their own yet, and Share the Load's
    beam borrows the ice colour.
- **Why:** The doc decided "BOTH" (talent plus genus effect per slot) and
  showed per-item stat lines; the earlier build had neither. Against the
  doc: (1) the doc's example items carry specials (Talon: on-hit
  Lacerate; Eye: reveal a key location; Hide: on-hit 5% effective health)
  that are not built; parts are stats only. (2) Two options per tier, as
  in the doc's "pick 1 of 2" diagram (the paper sketch shows three).
  (3) The doc does not say whether items help while still in the pack; we
  chose slotted-only so the ship trip stays the moment you power up.
  Rejected: one talent tree per genus (too many trees to read); free
  respec (removes the weight of each pick).
- **Status:** Accepted (requested by a human); talent list and numbers
  Built, needs review
- **Where:** `include/ArenaData.h`, `src/ArenaData.cpp` (items, layout),
  `src/Infusions.cpp` (rules, talents), `src/ArenaHud.cpp` (suit screen),
  `tests/test_infusions.cpp`

## 2026-11-17: Terrain on the arena; Isaac's Lifeline anchors to it
- **Decision** (requested by Noah, who picked Isaac to force terrain in):
  the arena has terrain: 51 rock outcrops (rectangles of Tiled type
  `terrain` in a new "Terrain" layer of `arena.tmx`, 70 to 150 by 45 to 95
  units). They are about 560 apart, inside the round-3 zone, clear of the
  ship's ring, every objective circle and every spawn; 6 sit inside the
  boss ring. `tools/maps/place_terrain.py` places them from a seed.
  Players collide with them (they load as collision, so dashes and
  prediction agree), and enemies slide off them. Lifeline now needs an
  anchor: an ally within 120 of the cursor, else the rock nearest the
  cursor (within 140), and either must be within 520 of Isaac (to the
  rock's nearest face). Release pulls him to the ally or against the rock.
  A rock still heals Isaac more than an ally bond (7 vs 4 per pulse). With
  no anchor the hold does nothing, a small spark marks the cursor, and the
  cooldown drops to 1.5 s instead of 8 s. The "anywhere on the ground"
  anchor is gone. Rocks are drawn in code as inked stone; when you play
  Isaac, rocks in reach get a faint amber rim and the one you bond to
  pulses.
- **Pillars:** Strategic Crunch serves: crossing explored open ground is
  dead time, and Isaac now chains rock to rock across it. The 560 spacing
  is just under Lifeline's reach on purpose, so each pull is a choice of
  route, not a free teleport. The rocks also give everyone cover and
  corners to fight around. Creative Builds serves: terrain is a new system
  other kits can use later (knock foes into rocks, perch on them). Clarity
  serves: the reach rim and the bond pulse show what Lifeline will do
  before you commit. Small trade against Crunch: the miss refund takes the
  sting out of a wasted Lifeline; without it, misreading the rim would cost
  8 s.
- **Why:** The kit says "an ally or terrain", and the map had none. Rocks
  are collision rectangles because the map, the server, the client
  prediction and the dashes already share that system: no network changes.
  Simplifications to review:
  - Rocks block bodies but not projectiles or sight.
  - Enemies slide off them with no pathfinding. Rocks are kept small and
    apart so nothing gets trapped.
  - The rocks are code-drawn stand-ins, against ART_DIRECTION's rule that
    drawing comes from concept art. They need terrain concept art.

  Bots (Wade, Nolan, Nyx, Isaac; seeds 1 to 3) won every full match with
  and without terrain (559 to 566 s with rocks, 573 to 601 s without), so
  the rocks do not stall the enemy flow or the match. The sim bot now aims
  Lifeline at the rock nearest its fight, else an ally.
- **Status:** Accepted (requested by a human); placement and tuning need
  review
- **Where:** `assets/maps/arena.tmx` (Terrain layer),
  `tools/maps/place_terrain.py`, `src/CollisionSystem.cpp` (`terrainNear`,
  `pushOutOfTerrain`), `src/EnemySystem.cpp`, `src/CharacterKits.cpp`
  (`IsaacKit`), `src/ArenaView.cpp` (`drawRock`), `include/ArenaData.h`
  (`LIFELINE_RANGE`), `tests/test_isaac_kit.cpp`, `tests/arena_sim.cpp`,
  `docs/prototype/isaac_lifeline_rock.png`

## 2026-11-17: Isaac's body and motion
- **Decision:** Isaac's in-game sprite comes from his generated model
  (`art/models/Isaac.glb`, shrunk from 3.2M to 40k triangles for free), on
  joints Noah placed. His motion is a brawler's body that never makes a
  fist (shape brief in ART_DIRECTION.md):
  - idle: an open-palmed stance;
  - Ray: a two-handed push from the chest;
  - Lifeline: a hand out on the rope while he leans back, then pulled
    off his feet on release;
  - Blessing: a hand raised, then brought down toward the target;
  - Flash: hands meet at the heart, then he arrives arms flung wide.
  The run turns his legs in so the toes point where he goes (Noah's
  correction; the rule is now in ART_DIRECTION.md). His cell is 184 by 184
  with the feet higher in it, so his fall stays inside it.
- **Pillars:** Clarity serves: each ability has its own outline. The
  canister rack and cape make him lopsided from every side, and the
  open-handed pose reads as a healer at a glance. Silhouette check:
  Isaac/Suds was flagged at 0.73 facing south-east. Opening his stance
  brought it to 0.72, exactly at the limit, so it passes, but only just.
- **Why:** He needed real art to be playtested. His sheet is 4968 px
  square, over the ~4096 guideline but smaller than Wade's and Gravon's.
  Model-level problem: the weights use the distance fallback, because the
  mesh's holes defeat automatic weighting; the cape follows his left
  shoulder and hip and has not torn in any preview.
- **Status:** Built, needs review
- **Where:** `tools/sprite_forge/actors/isaac.py`, `art/models/Isaac.*`,
  `assets/sprites/actors/Isaac.png`, `src/ArenaView.cpp` (`actionClip`,
  `lifeline_charge`), `tools/sprite_forge/skin.py` (`centre_x`)

## 2026-11-17: Isaac's Ray of Benevolence deals no damage; archetype rules checked in
- **Decision** (requested by Noah): Ray of Benevolence no longer deals 9
  damage per enemy. It still slows (+1) and heals allies per enemy hit, and
  each enemy it touches still counts as a hit for on-hit infusions, through
  a new zero-damage `AbilitySystem::touchEnemy`. The conclusions of
  DD-AA-003 (character archetypes) are now in `docs/design/ARCHETYPES.md`.
- **Pillars:** Creative Builds serves: Wingers have no base damage, so an
  on-hit damage infusion on a slowing cone cannot steamroll from minute
  one, and Isaac's damage now comes only from his build. Comradery, mixed:
  Isaac's score in ArenaSim fell from about 820 to 275 (Wade, Nolan, Nyx,
  Isaac; 8 minutes; seeds 1 to 3), because healing scores far less than
  damage. The team result did not change (round 3 in every run). A Winger
  who heals well should not be last on the scoreboard. That is a scoring
  question for all Wingers, left open. Clarity, slight trade: Ray hits
  no longer pop a damage number. The light cone and the Slow remain the
  feedback.
- **Why:** The kit broke the Winger rule "no DMG in the base kit". Going
  through the damage path with 0 damage would have skipped infusions, which
  only fire on damage above 0. Zephyr and El Presidente (Playmakers) also
  deal base damage, which goes against the same doc; they are not changed
  here.
- **Status:** Accepted (requested by a human)
- **Where:** `src/CharacterKits.cpp` (`IsaacKit`), `src/AbilitySystem.cpp`,
  `include/AbilitySystem.h` (`touchEnemy`), `docs/design/ARCHETYPES.md`

## 2026-11-16: Heroes face where they walk, and turn to the cursor to cast
- **Decision** (requested by Noah): a hero's sprite faces their movement
  direction in 8 ways (W = N, W+A = NW, A = W, ...). While an ability is
  casting or charging they face the cursor instead. Standing still keeps the
  last facing. Before, heroes always faced the cursor. Visual only: aim and
  ability direction on the server are unchanged.
- **Pillars:** Clarity serves: you read where a hero is going from the
  sprite, and the turn to the cursor at cast time shows what an attack is
  aimed at. Small trade against Clarity: an idle hero no longer shows where
  their player is aiming between casts.
- **Why:** Human direction. Movement and aim are separate inputs, and the
  body following the cursor while walking the other way read as sliding.
- **Status:** Accepted (requested by a human)
- **Where:** `src/ArenaView.cpp` (`drawPlayer`), `include/ArenaView.h`

## 2026-11-16: Main menu lets you pick a new character mid-match
- **Decision:** Pause → Main Menu now takes you out of the fight on the
  server (character 0). Your next pick is accepted and you drop in at the
  ship like a late joiner. Leaving drops any scrap you carry and clears
  your effects. Picking again in the same round starts the new kit with
  every ability on full cooldown, and if you left while down you come back
  down where you fell, waiting for a revive (the death is not counted
  twice). Picks are still locked in the fight
  otherwise. Before this, the server ignored the new pick and snapped you
  back to your old character (a bug).
- **Pillars:** Creative Builds (you can try a different hero without
  restarting the match). Trades a little against Strategic Crunch: a
  living player can still use the menu to leave a bad spot and reappear at
  the ship. The price is full cooldowns and the walk back out; the
  down-stays-down rule closes the worst escape (skipping a revive).
- **Why:** Requested fix: the menu offered a character select that did
  nothing. Rejected: only allowing swaps in the lobby/intermission (the
  menu would still lie mid-round).
- **Status:** Built, needs review
- **Where:** `src/MatchDirector.cpp` (`leaveToMenu`, `onCharacterSelected`),
  `src/ClientPrediction.cpp` (`resetCharacterSelection`),
  `tests/test_character_swap.cpp`

## 2026-11-16: Hitstop on every melee hit, and Titan's Slash sweeps through a crowd
- **Decision** (requested by Noah; numbers mine):
  - **Hitstop:** every melee hit (DamageFlag::Melee, not procs or damage
    over time) holds both sides for a beat:
    `min(250, 60 + 2 × power) / (1 + 0.3 × Haste stacks)` ms, where power
    is the hit's damage after crit and Empowered, before armour. Wade's
    punch (15) holds 90 ms, 36 ms at 5 Haste; Gravon's slash (38) 136 ms,
    heave (46) 152 ms, a crit slash 192 ms; capped at 250 ms. (First
    built at roughly half this; Noah could barely see it in play.)
  - **The attacker:** cooldowns, the action lock and channel rhythm stand
    still, the attack clip freezes on the client, and so does the swing's
    slash trail (which also now sweeps the way the blade does). Your own
    hits kick the camera a little (2-3.5 px). Movement does not
    stop (stopping it would fight client prediction). Several targets hit
    in the same instant hold once, not once each.
  - **The target:** frozen in place: AI, windup, knockback and air time all
    wait, then resume. On the client it freezes, shudders and stays lit
    for the whole hold. The boss
    holds a quarter as long, so four players cannot pin it.
  - **Titan's Slash** no longer hits the whole cone at once. The blade
    crosses the half-circle in 120 ms, centred on the old impact time,
    and meets each enemy in order (forehand and run heave right to left,
    backhand and back heave left to right), holding on each: a crowd goes
    boom, boom, boom. The swing's slow lasts as long as the holds.
- **Pillars:**
  - Clarity serves: every hit lands with weight, and heavy hits read as
    heavier than light ones.
  - Creative Builds serves: Haste now changes the feel of a melee kit,
    not just its numbers (Wade accelerates from boom-pause to
    bap-bap-bap as he stacks it).
  - Crunch serves slightly: a sweep through a crowd is a longer
    commitment.
  - Comradery: neutral to watch. Enemy hold is short (max 250 ms, and 25%
    on the boss), but four melee players chain-holding regular enemies
    could stun-lock them.
- **Why:** Gravon lacked hit feedback. Holds make melee DPS fall
  slightly, because cooldowns wait out each hold. A crowd costs Gravon
  most (a 3-enemy slash adds ~450 ms). Wade's rhythm early in a fight
  slows ~24% before Haste. ArenaSim (at the first, shorter numbers) (Gravon, Wade, Suds, Zephyr, seeds
  1-3) won all runs before and after. Wade's score fell (avg 1639 → 986)
  but the sim varies a lot between runs, so it needs more runs before
  anyone tunes on it. Not yet checked in a running client.
  Rejected: holding per target at the same instant (stacks into
  long freezes on wide hits); freezing the attacker's movement (rubber
  bands against prediction).
- **Status:** Built, needs review (playtest the feel; watch Wade's damage
  and enemy stun-lock with several melee players)
- **Where:** `include/ArenaData.h` (HITSTOP_*), `src/AbilitySystem.cpp`
  (`hitStop`, `damageEnemy`), `src/EnemySystem.cpp`,
  `src/CharacterKits.cpp` (Gravon sweep), `src/ArenaClient.cpp`,
  `src/ArenaView.cpp`

## 2026-11-16: Gravon made heavy: the blade out, a flat half-circle, a slam that throws him
- **Decision** (requested by Noah; numbers mine):
  - **Slow:** base speed 205 (it was 255; the cast is 250-260), and 15%
    slower again with the blade out (174). 35% speed through every swing.
  - **Blade out or on his back:** any attack draws it; after 4 s without
    one (counted once a swing or landing ends) he puts it back. Out, he
    stands braced over it with both hands on the grip and the point on
    the floor ("guard"), and runs dragging it behind him in one hand, the
    point scraping sparks ("drag_run"). The game plays "sheathe" when it
    goes back.
  - **Titan's Slash** is one flat 180-degree arc (half-angle 90, range
    135), the blade parallel to the floor, 1 s cooldown. The first swing
    depends on where the blade is: from his back, he drops his left
    shoulder and heaves it off one-handed into a backhand (420 ms, 46
    damage); out of a run (0.25 s on the move with it out), he heaves it
    up from the drag into a forehand (380 ms, 46). After that, two hands,
    back and forth (300 ms, 38), each swing the other way from the last.
  - **Ravager's Edge** release is two motions: he throws it over with his
    feet planted, then its weight pulls him over his planted left foot,
    head below his waist and right leg high, as it slams down flat ahead.
    The server moves him a 15 px lurch (after playtest round 2: 70 px read
    as jumping), the slam landing 300 ms after release on a spot 110 px
    ahead (shown with a violet circle). Then he is rooted and cannot act until 1.2 s after
    release, on his knees behind it, hauling it out of the floor and onto
    his shoulder. Damage unchanged.
- **Pillars:** Clarity and the character's identity (a hero who looks and
  plays heavy; the slam lands where the circle says, and the 1.2 s
  recovery is a window enemies and allies can read). Crunch on the
  attacks: every swing and slam is a commitment. **Trades against
  Crunch's "dead time":** 205 speed makes crossing explored ground slower
  for him than anyone, and every swing slows him to a crawl. Blade Rush
  is his only fast move. If it feels bad in a playtest, the first lever
  is the 0.85 drag multiplier, not the swings.
- **Why:** asked for directly. The heave-first combo makes sheathing a
  real state (opening from the back is slower than opening drawn), so
  keeping the blade out has a cost (speed) and a benefit (quicker swings).
  **Balance check** (ArenaSim, Gravon + Wade + Nyx + Suds, seeds 1-3):
  Gravon 1,575 to 2,230, second in two of three, 1 to 5 deaths. The last
  version was first in two of three, with 1 death each.
- **Art:** the actor now solves the arms with two-bone IK from where the
  hands and blade should be, so both hands are on the grip in every
  two-handed pose (within 8 cm; 10 cm in the stab's chamber). After
  Noah's first look ("he's gesturing with his hand"), the body drives every
  move: in a swing the hips and chest turn first and the blade trails
  them, he coils low on the back leg, lunges and leans into the cut, his
  arms pulled straight by the blade, and the follow-through drags him on
  past it. In the slam he swings about the grip, not his feet, so the blade
  pulls him off the floor. The stab chambers at the hip during the slide,
  then drives through in a deep lunge. The guard hunches lower and heaves;
  the drag run hauls. Swing keys sit on frame times, so no frame blends two
  blade angles. Playtest round 2: the idles are a still power stance that
  only breathes (they swayed like a bowling pin); at rest with the blade
  out, it stands point-down beside him under his right hand. Everything he
  swings he holds in both hands, the heave from a run included; the swings
  start lower and drive from the legs, the back leg straightening, the
  side crunching into the pull. Blade Rush slides two-handed; in the beat
  he sinks into a low stance with the blade raised level with his
  shoulders, hands by his right cheek, and thrusts it straight out at
  shoulder height (round 3). Round 3 also: running (sheathed or with the
  blade out) the legs turn in at the hip so his toes point where he runs
  (the model's feet turn out about 17 degrees, right for the stance only);
  the sheathed run is the same hard, leaning run as the drag, arms
  pumping clear of his sides.
  **Bug fixed (round 3):** the host dying to damage over time ended a
  solo match with the blade still whole: the match director judged the
  team before the kit turned him into the blade. AbilitySystem now settles
  deaths (every kit's lethal hook) at the start of each server tick, before
  the director runs; a match test covers it.
  New clips: guard, drag_run, sheathe,
  heave, heave_run, slash_f, slash_b, hit_drawn, and a 12-frame ravager.
  The sheet bakes at pixel scale 1.55 in a taller cell, to fit the slam's
  reach toward the camera.
- **Status:** Built, needs review
- **Where:** `src/CharacterKits.cpp`, `include/ArenaData.h`
  (GravonMode::DrawnBit, GravonForm), `src/ArenaData.cpp`,
  `src/ArenaView.cpp`, `tests/test_gravon_kit.cpp`,
  `tools/sprite_forge/actors/gravon.py`

## 2026-11-16: Gravon rebuilt: the blade is the hero, the host is its body
- **Decision:** Gravon (id 3, Striker, 240 HP, 255 speed) rebuilt from the
  kit sheet; the earlier prototype is replaced, not extended.
  - **Soulblade (passive):** the blade and the host have separate health.
    The host has the kit's 240; the blade 120, kept between falls and shown
    as his meter while the host stands. When the host falls the player *is*
    the blade: it stands point-first in the floor where he fell, exposed
    (enemies target and hit it), and cannot move or act. After 15 s, 1 s
    less per enemy that dies within 450 px, it raises the host where it is,
    at 60% health, and becomes untargetable again. Any ally who walks over
    it (55 px, after 0.6 s) picks it up and carries it on their back, where
    nothing can touch it; if the carrier falls it drops. If the blade
    breaks, Gravon is down like anyone else and is revived as the host.
    **Interpretations:** no once-per-round limit (the sheet gives none), so
    every fall is a blade phase; carrying costs the carrier nothing; a
    death from damage over time also leaves the blade (the death hook now
    fires for every kit, not only on hits).
  - **LMB Titan's Slash** (0.95 s): a 260 ms wind-up (he moves at 35%
    speed through the swing), then 38 damage and a short knockback in a
    150-degree arc out to 135 px. Alternates backhand and forehand clips.
    Cancelled if the host falls mid-swing.
  - **RMB Ravager's Edge** (hold up to 1.5 s, 5 s): **roots him** while it
    builds. On release the blade slams down 95 px ahead: 35 to 150 damage
    in a 110 to 160 px circle. At full charge, +1 Sharpened and a
    guaranteed crit (so 300 at full, about 8 times a slash).
  - **Q Fury of the Blade** (14 s): +1 Empowered and +1 Haste for 6 s.
    While either is on him, each hit takes 0.7 s off Blade Rush. Dark
    violet ooze runs off him while it lasts.
  - **Shift Blade Rush** (7 s): two beats. A 190 px slide (170 ms,
    through enemies), a 90 ms beat, then a 45 px lunge and a stab of 62 to
    the first enemy within 140 px ahead.
- **Pillars:** Comradery (the carry: picking him up is a way to help that
  only an ally can give, and it is drawn on them for everyone to see);
  Crunch (a heavy slash and a rooted charge are commitments; the slash's
  wind-up and slow make positioning matter); Creative Builds (Fury's
  refunds and the full-charge Sharpened feed crit and Haste builds);
  Clarity (the blade is the tallest thing on the field, with a ring that
  fills as the host returns). **Trades against Crunch:** the 15 s blade
  phase is waiting with little to decide for Gravon's own player. Kills
  nearby shorten it and being carried keeps him in the fight, but it is
  dead time; watch it in playtests.
- **Why:** built from the kit sheet and the request ("slow weighty arcing
  strike", "a charge that locks him in place... a large slam", purple ooze
  on Q, "two distinct chunky motions" on Shift). The blade as its own
  sheet follows Nyx's CRT. Rejected: drawing the host's body at the fall
  spot for the whole phase (he would then rise somewhere else when the
  blade has been carried away); the body sinks into violet smoke instead
  and the host re-forms at the blade.
  **Balance check** (ArenaSim, Gravon + Wade + Nyx + Suds, seeds 1-3):
  Gravon scored 2,762 to 3,296, first in two of three, with 1 death each
  game. Host falls are not counted as deaths, so that number hides how
  often he goes down. He may be strong; the open questions are the
  missing once-per-round limit and the free carry.
- **Art:** body from the Meshy host model, on the joints Noah placed in the
  fit editor. The model was shrunk locally (1.24M to 40k triangles), and
  the wrist chains were cut out (`tools/sprite_forge/cut.py`): they hang
  straight down in the A-pose and the forearms swung them through his legs.
  The blade (Meshy, 20k triangles) is 2.4 m long against his 2.0 m, worn on a
  30-degree diagonal per Noah's reference. The sheet bakes at pixel scale
  1.25 to fit the reach of the blade in a reasonable sheet.
- **Status:** Built, needs review
- **Where:** `src/CharacterKits.cpp` (GravonKit), `include/ArenaData.h`
  (GravonMode, GravonForm), `src/ArenaData.cpp`, `src/AbilitySystem.cpp`
  (the death hook), `src/ArenaView.cpp`, `tests/test_gravon_kit.cpp`,
  `tools/sprite_forge/actors/gravon.py`, `gravon_blade.py`,
  `tools/sprite_forge/cut.py`, `art/models/Gravon*`

## 2026-11-16: Nyx, the Hive Mother: a nanite swarm, a CRT she sets down
- **Decision:** Nyx (id 13) is playable as a Playmaker, 230 HP, 258 speed,
  built from Noah's ability sheet. Her body and CRT are Noah's Meshy models
  (`art/models/Nyx.glb`, `NyxCRT.glb`, shrunk locally for free).
  - **Hive Mother (passive):** her swarm rides one target. On an enemy it
    reapplies Silenced each second; Silenced's existing secondaries add +1
    Dulled and +1 Weakened. On an ally it reapplies Focused, whose
    secondary adds +1 Sharpened. The swarm holds the status (1.4 s) and
    does not bank time on it. If the status is gone (cleansed, purged, or
    blocked by Inspired or Cursed), or the host dies, the swarm flies home.
    It also flies home if Nyx is more than 760 px from it. Area abilities
    go off from both Nyx and the swarm, and area core abilities (Miasma,
    Mind Flay, Cauterize) go off a second time at the swarm. Diamond
    Fortress is armour on her, so it does not repeat.
  - **LMB Nanite Swarm** (0.45 s): sends the swarm up to 560 px, at
    900 px/s, to the cursor. It attaches to the enemy or ally whose body
    is within 70 px of the cursor. Enemies entering it gain +1 Slow, once
    per pass.
  - **RMB Plague Bringer** (hold up to 0.9 s, 6 s): a wave of 150-260 px
    from Nyx and from the swarm. Enemies gain +2 Weakened, allies
    (Nyx included) +1 Empowered. Up to 3 debuffs on each swarm host, the
    largest stacks first, are **contaminated** onto every enemy hit: they
    are copied, with an Effect Spread bolt from host to victim. On an enemy
    host this is the swarm's own Silence, Dulled and Weakened, so Plague
    Bringer spreads the infection. **Interpretation:** an ally host loses
    the debuffs it passes on; an enemy host keeps them.
  - **Q Nanite Cloud** (9 s): every target a swarm rides becomes Marked
    (enemy) or gains Stealth (ally). Refused, with no cooldown spent, if
    nothing is attached.
  - **Shift Become the Swarm** (8 s): she picks an enemy or ally within
    460 px of her and 70 px of the cursor. She sets the CRT down (0.28 s),
    flies there as a cloud (1500 px/s, untouchable), and rides the target.
    While riding she can still cast but cannot be hit directly, and she
    takes half of every hit on her host: an ally is spared that half, an
    enemy still takes all of it. Recast, host death, or a cleanse sends
    her streaming back to the CRT, where she reforms and lifts it (0.45 s).
    If she dies riding, she falls beside the CRT. **Interpretation:** she
    counts as a swarm on her host, so the passive applies to her too.
  - **Not built:** the Miles clauses (Plague Bringer contaminating every
    debuff off a possessed target, Nanite Cloud's Stun), because Miles has
    no kit yet.
  - **Look:** a forge actor from her model on a joint fit Noah placed in
    the fit editor (`art/models/Nyx.fit.json`). The CRT is a rigid prop on
    two mounts (shoulder, hand); the carry and heave arm poses are solved
    numerically for that fit, and the drop's crouch keeps her feet on the
    floor. Clips: idle, run, swarm, plague_charge,
    plague, cloud, drop, lift, hit, death. A NyxCRT sheet shows the set on
    the floor where she left it. At runtime she frays into square pixels in
    her palette (coat magenta, screen cyan, skin orange) from the coat's
    edges and hem. Swarms are pixel clouds, magenta on a foe and cyan on a
    friend, joined to her by a thread of pixels. As a cloud, she draws no
    body. New VfxTheme `Nanite`.
- **Pillars:**
  - **Creative Builds** serves: the kit is all interactions. It spreads
    and stacks existing effects, combos with any Cleanse, Purge or
    Contaminate in other kits, and echoes infusion cores from a second
    origin. It plays like no other kit.
  - **Comradery in Competition** serves: Focus, Sharpened, Empowered and
    Stealth land on allies, and riding an ally soaks half their damage.
    **Trades against it:** she deals no damage, and score here comes from
    damage and heals. In an 8-minute ArenaSim (Nyx, Wade, Nolan, Isaac)
    she scored 45 against 728-1195. Her help is invisible on the board
    until support contribution scores. Needs a decision.
  - **Strategic Crunch** serves: the CRT is a real anchor. Riding far from
    it costs a long, untouchable trip home, and the swarm's leash forces a
    choice between staying near the fight and covering the host.
  - **Clarity** serves, with a risk: the swarm's colour says enemy or
    ally, the thread says whose it is, and the CRT on the floor says where
    she will reappear. The steady pixel dissolve adds screen noise. Watch
    it in a crowded fight.
- **Conflicts with the sheet (not changed, need a human):**
  - Dulled and Sharpened are on/off crit modifiers engine-wide (max 1
    stack), so "up to 5 stacks" of each cannot happen. Weakened does reach
    5. Raising their caps changes every character's crits.
  - Marked on an enemy and Silenced on an enemy do little today. Enemies
    have no abilities to silence, and per the effects spec Marked means
    "nearby enemies will attack this target", which is not built for
    enemies. The Dulled and Weakened from Silence do work.
- **Known art issue:** automatic (bone-heat) weighting fails on this mesh,
  so it falls back to distance weights and the long coat's hem follows
  her legs. The fix, if it shows in play, is a model without the long coat,
  with the coat added in code on springs (a new Meshy generation: credits).
- **Why:** built as the sheet says where it is unambiguous. The two
  interpretations above are the readings that keep the ally side helpful
  (Comradery). Prototype numbers. Covered by `tests/test_nyx_kit.cpp`
  (13 cases) and an 8-minute ArenaSim match with no asserts. **Not
  playtested by a human; the client effects are checked by build only.**
- **Status:** Built, needs review
- **Where:** `src/CharacterKits.cpp` (`NyxKit`), `src/ArenaData.cpp`,
  `include/ArenaData.h` (`NyxMode`), `src/AbilitySystem.cpp`
  (`shareDamage`, `onCoreCast`, `kitAnchored`), `include/NetworkProtocol.h`
  (`PlayerState` kit point, prop, mode; `VfxTheme::Nanite`),
  `src/ArenaView.cpp` (Nyx drawing), `tools/sprite_forge/actors/nyx.py`,
  `nyx_crt.py`, `docs/design/ART_DIRECTION.md`

## 2026-11-15: Controller play, and couch co-op as two windows
- **Decision:** (requested by a human for a playtest; the button layout and
  the numbers are the agent's call.)
  - **Layout:** left stick or D-pad moves (snapped to 8 directions, stick
    deadzone 0.40). RT / LT are Primary / Secondary, RB is Special, LB is
    Core, A is Mobility, X is Interact, Start pauses, Back opens the suit
    screen, holding Y shows the scoreboard, clicking the right stick opens
    the inventory (kept off the face buttons because it stops your hero).
    Every ability slot has a button; nothing in a kit is
    unreachable on a controller.
  - **Aim:** the right stick aims, 110 to 320 world pixels from the hero
    depending on tilt (deadzone 0.30). With the right stick at rest the aim
    follows the direction you walk (200 px out), and when you stand still
    it stays where it was. A reticle is drawn at the aim point, because
    there is no cursor. It sits at body height, like the cursor does.
  - **Prompts:** the ability bar and the objective prompts show the
    controller buttons (RT, LT, RB, A, LB, [X]) while the controller is
    the device in use, and switch back when the mouse or keyboard is used.
  - **Menus:** any button leaves the title; D-pad or stick picks a
    character and A confirms; pause, suit infusions and the end screen are
    navigated with D-pad / A / B. A button held through a menu does
    nothing in the game until it is pressed again, and a menu that opens
    mid-fight ignores the controller until it is let go.
  - **Suit screen toggle (keyboard too):** B / Back only opens and closes
    the suit screen during play. In the intermission and on the end screen
    it does nothing, and the screen is closed when the next round starts.
    Before, pressing B there left it open, unseen, to cover the next round.
  - **Couch co-op:** `make couch` runs the server and two clients side by
    side on one machine, each bound to its own controller
    (`--controller 0` / `1`). The second window is silent so sound is not
    doubled. It is two windows, not split screen.
- **Pillars:** Comradery (two people on one couch can play together at
  all). Clarity (prompts match the device in your hands; the reticle shows
  where a stick is aiming; aim-follows-movement means a new player who
  never touches the right stick still attacks the way they face). Creative
  Builds is neutral: all five slots are mapped, so no build is closed to a
  controller player.
- **Why:** Two windows was chosen over true split screen because the client
  assumes one local player throughout (camera, fog, HUD, prediction);
  split screen is a refactor of a week or more, this was a day. Known
  costs, flagged rather than hidden:
  - **Crunch, slightly weaker on a controller.** There is no camera
    unlock on the controller (panning needs the cursor), so a controller
    player cannot scout with the camera. And while the suit screen is
    open the controller navigates it, so the hero stands still; a
    keyboard player can still walk with WASD while clicking.
  - **Clarity gaps.** Some labels still name keys whatever you hold: the
    camera line ("[Y] camera"), "[R]" on the ready buttons, and the
    ability key list on the character select screen.
  - **No remapping yet.** The layout is fixed in code; a human has asked
    for remapping eventually.
  - **Movement is 8-way**, not analog: the input packet carries four
    direction flags. Analog would be a protocol change.
  - **Each window is 1280x720**, so both only fit side by side on a
    desktop at least 2560 wide. (Since fixed: the windows now split the
    screen; see "Couch co-op windows split the screen" above.)
  - **Not tested on a real controller yet.** The mapping and menu rules
    are covered by unit tests; the SDL device layer and the feel of the
    aim numbers need a human with a controller.
- **Status:** Built, needs review
- **Where:** `src/InputSystem.cpp`, `src/Window.cpp`, `include/PadState.h`,
  `src/ClientPrediction.cpp`, `src/ArenaHud.cpp`, `src/UISystem.cpp`,
  `scripts/couch.sh`, `tests/test_inputsystem.cpp`

## 2026-11-15: The scrap haul reads, and banking it pays off
- **Decision:** Salvaging a scrapyard finishes the objective and puts the
  scrap in your hands; you bank it by walking into a ring around the ship.
  - **Carrying:** a scrap crate bobs over the carrier's head (all players
    see it), and the carrier is Slowed until the scrap is banked. A
    "SCRAP SALVAGED" banner says to haul it home. You cannot salvage a
    second piece with your hands full, and a downed carrier drops it.
  - **Getting home:** while you carry anything, the drop-off ring around
    the ship (190 px) glows and pulses with ticks sweeping inward, and a
    chevron at your feet points to the ship.
  - **Delivering:** step inside the ring: no button. The scrap is lobbed
    onto the hull, which flares (burst and rings), a green "+180" repair
    number rises over the ship, and the "SCRAP DELIVERED" banner shows.
    Crashed probes deliver the same way.
  - **Bug fixed:** the old drop-off was a 70 px circle around the ship's
    centre, mostly inside the solid hull, and needed a button press there.
- **Pillars:**
  - **Clarity** decided it: requested by Noah after a playtest found no cue
    for hauling, for being in range or for success. Every step now has a
    cue that reads at a glance, for teammates too.
  - **Strategic Crunch** serves: the Slow makes the haul a real cost (a
    slowed player far out is exposed), and choosing who carries is a team
    decision.
  - **Comradery in Competition:** serves slightly; teammates can see who
    is carrying and escort them.
- **Why:** The haul is the scrapyard's whole gameplay, so it has to read.
  Scrap uses the match director's carry state (as scrap dropped by elites
  already did) instead of the objective's separate deposit step, so there
  is one way to carry scrap. Covered by `tests/test_points_of_interest.cpp`;
  **not playtested**.
- **Status:** Built, needs review
- **Where:** `src/MatchDirector.cpp` (`startCarryingScrap`, `bankScrap`),
  `src/ObjectiveSystem.cpp` (`deliverOnArrival`), `src/ServerGameState.cpp`,
  `src/TiledMap.cpp`, `src/ArenaView.cpp`, `src/ArenaHud.cpp`,
  `src/ArenaClient.cpp`

## 2026-11-15: Points of interest replace the horde; the zone holds until late
- **Decision:** A round is now about choosing where to go, not surviving
  a stream of enemies.
  - **No roaming spawns in a round.** Enemies live in camps at points of
    interest and stay dead once cleared, for the whole match. Raids on the
    ship (every 45 s) are the only other pressure. The boss fight keeps
    its top-up.
  - **21 points of interest in three rings** around the ship (about 900,
    1,550 and 2,350 px out), each on a pale clearing that stands out of the
    dark ground: scrapyards, med pods and outposts behind camps, crashed
    probes, frogs, toxic spores, and gates watched by a sleeping elite
    (Little John). The far ring has bigger camps with elites, and any
    objective 1,900 px or more from the ship pays two infusions. 44 camp
    guards in all.
  - **The map is bigger** (176 tiles, from 120) and the **zone is wider
    and holds longer:** start radius 2,000 / 2,500 / 2,900 by round (was
    1,150 / 1,500 / 1,850), shrinking only after 75% of the round (was
    35%).
  - **Discovery:** an objective's label and minimap marker only appear
    once the crew has seen it; before, every objective showed on the
    minimap from the start.
  - **Fixes this needed:** a camp's kills count for its objective even if
    it was cleared before anyone pressed interact; a Little John guardian
    actually waits until its gate is touched or it is hit (the flag was
    set but ignored); and a new match brings camps and objectives back.
- **Pillars:**
  - **Strategic Crunch** decided it. Requested by Noah after a playtest:
    the constant horde left no choices, just "do the nearest objective
    while fighting". Now each trip is a trade: near and cheap or far and
    rich, this camp or that one, keep exploring or go defend the ship from
    a raid, and when to turn back before the zone closes.
  - **Clarity** serves: fights happen where you chose to go, and clearings
    mark places worth visiting.
  - **Creative Builds & Dynamic Play:** neutral. Every objective type the
    code had is now on the map, but the layout is the same every match.
  - **Comradery in Competition:** neutral to serves; splitting up to cover
    more of the map is now a real option.
  - **Trades against Strategic Crunch:** walking between cleared places
    is dead time. Points of interest are about 600 to 900 px apart (3 to 4
    seconds of walking) to keep that short, but there are no patrols on
    the way, so the quiet stretches may feel empty.
- **Why:** Matches far fewer kills: about 90 for a 4-bot ArenaSim match,
  against about 560 before. The bots do not seek out objectives, so the
  simulation says little about pacing; **not playtested**. Also: the
  server now sends 44 more enemies all match (about 80 KB/s to four
  clients in the sim, from about 30), the layout is fixed rather than
  randomised per match, and clearings are ground colour only: no
  landmark props exist yet.
- **Status:** Built, needs review (open: patrols between points of
  interest, randomised layouts, landmark art, camp health scaling by
  round)
- **Where:** `tools/arena_map/generate_arena.py`, `assets/maps/arena.tmx`,
  `include/ArenaData.h` (zone tuning), `src/MatchDirector.cpp`,
  `src/EnemySystem.cpp`, `src/ObjectiveSystem.cpp`,
  `src/ServerGameState.cpp`, `src/TiledMap.cpp`, `src/ArenaView.cpp`,
  `src/ArenaHud.cpp`

## 2026-11-15: Only Venoxarid thugs spawn until the other genera have models
- **Decision:** Every pack, in every direction from the ship, is Venoxarid
  grunts and elites. Cerebrian, Frigidariant and Magnarok aliens no longer
  spawn in a match (the boss's brood is thugs too); they come back one
  genus at a time as each gets its real models. Their code, stats and old
  sheets are kept, and the playtest cheat keys can still call them up.
  - **Infusions still follow the map.** A kill drops the infusion of the
    territory it happened in (south Venoxarid, west Cerebrian, north
    Frigidariant, east Magnarok), not of the body.
  - **Drop rates re-fitted for all-thug packs:** 16% per grunt (a mixed
    pack was 7% / 24% / 75% by tier), an elite always drops, the pity drop
    comes every 4 kills instead of 6, and an elite has the brute's 50%
    chance of scrap.
- **Pillars:**
  - **Creative Builds & Dynamic Play** decided the infusion rule: with one
    genus on the field, tying drops to the body would leave only Venoxarid
    infusions and one build. Tying them to territory keeps all four.
  - **Trades against Creative Builds & Dynamic Play** all the same: every
    fight is now the same enemy with the same Wound on hit. Slow, Snare,
    Silence and Weakened from enemies are gone, and so are ranged shots
    and slams, so runs are more alike. This is temporary and was asked for.
  - **Trades against Clarity, slightly:** nothing on screen now says which
    territory you are in except the ground and the drop itself.
  - **Strategic Crunch:** neutral. Where to fight still decides what you
    can build.
- **Why:** Requested by Noah: pare back to just the Venoxarids rather than
  four genera of placeholder aliens, and bring the others back with their
  own models. Drop numbers keep a pack's expected infusions about where
  they were; **not playtested**. A full ArenaSim match and the unit tests
  pass.
- **Status:** Built, needs review
- **Where:** `fieldedGenus()` in `src/ArenaData.cpp`,
  `src/MatchDirector.cpp` (`spawnPack`, `dropLoot`), `src/EnemySystem.cpp`

## 2026-11-15: Venoxarid simplified to street thugs: a grunt and an elite
- **Decision:** The Venoxarid genus fields one enemy, the **grunt**, a
  hero-sized street thug (think a beat-'em-up's back-alley muscle), plus an
  **elite** enforcer one and a half times his size. Both are the team's
  generated models. The Toxlith swarmer, Venomire caster and Serpentide
  brute no longer spawn. The other three genera were unchanged by this entry (the entry above
  then took them off the field).
  - **Grunt:** 70 health, speed 150, radius 16, 9 damage, reach 48, a
    450 ms wind-up and 1.5 s between attacks, 25 points. (Toxlith was 28
    health, speed 195, radius 12, 5 damage, 350 ms, 10 points.) He still
    Wounds on hit.
  - **Elite:** 4x the grunt's health (280), 2x damage (18), 1.5x radius and
    sprite height, 0.85x speed, 1.3x reach. Double score and a guaranteed
    drop, as for any elite.
  - **Packs:** about two thirds as many bodies as before (minimum 2). At
    most one elite per pack, 5% per round for each member, never in a ship
    raid or the cheat crowd.
  - **One attack:** a big overhand right. The wind-up rears the fist far
    back and is held for the whole telegraph.
- **Pillars:**
  - **Clarity** decided the size and the attack: a body as big as a hero
    with one large, slow tell is easier to read than a carpet of
    knee-high biters, and the elite reads as "the dangerous one" by size
    and by the glowing tank on his back, not only by a ring.
  - **Strategic Crunch:** each kill is now a small decision (who do I
    commit a cooldown to) instead of mowing.
  - **Trades against Creative Builds & Dynamic Play:** Venoxarid fights
    lose the ranged caster and the slam brute, so they have less variety
    than the other genera, and area-damage builds have fewer bodies to
    hit. This was asked for ("simplify the enemies down"); the elite takes
    the brute's place as the pack's heavy, but nothing replaces the
    caster.
  - **Trades against Clarity, in crowds:** hero-sized enemies hide players
    more than small ones did. The per-player rim that ART_DIRECTION asks
    for is still not built.
- **Why:** Requested by Noah: fewer, bigger, more characterful enemies,
  with the real models in the game. Numbers were set so a round-1 pack has
  about the same total health and score as before (3 grunts at 70 against
  4 mixed aliens averaging about 50). They are **not playtested**.
  Simplifications to know about: the boss's Venoxarid brood and the map's
  camp guards are also grunts now; the old kind slots stay in the enum so
  network values do not move; the grunt and elite share one set of
  animations; both skeletons were placed by Noah in the joint editor; both models look slightly
  to their left in the A-pose, which every pose turns back (`HEAD_TURN`).
  **Checks:** unit tests and a full ArenaSim match pass. The silhouette
  check flags the grunt against Wade and Gravon (as black outlines a
  hero-sized humanoid looks like a hero; only colour separates them) and
  the grunt against the elite (same shape, told apart by size). Seen in
  forge previews and a size line-up only, **not in a running fight**.
- **Status:** Built, needs review (open: tuning after a playtest; whether
  Venoxarid wants a second ranged unit back)
- **Where:** `src/ArenaData.cpp`, `src/EnemySystem.cpp`,
  `src/MatchDirector.cpp`, `src/ArenaView.cpp`,
  `tools/sprite_forge/actors/_venox_thug.py`, `venoxarid_grunt.py`,
  `venoxarid_elite.py`, `art/models/VenoxaridGrunt.glb`,
  `art/models/VenoxaridElite.glb`

## 2026-11-15: Enable Nolan for in-game animation playtests
- **Decision:** Register Nolan as a playable Striker with 250 HP and 262
  movement speed. Add a clearly labeled prototype kit: Sweep (26 damage,
  600 ms cooldown), charged Lotus (35–90 damage, 4 s cooldown), Blackout
  (55 damage, 6 s cooldown), and Blink (up to 240 units, 26 nearby damage,
  5 s cooldown). Kicks hit on frame 2 at 24 fps. No passive yet.
- **Why:** The user requested making Nolan selectable to test the new art.
  His final combat design is not implemented; these temporary moves let
  every existing animation be exercised with the real combat system.
- **Pillars:** Clarity serves: slots play their matching kick clips and the
  charge pose plays while holding Lotus. Strategic Crunch and Creative
  Builds are provisional: damage and cooldowns are playtest values, not
  balance decisions. Comradery in Competition is neutral.
- **Status:** Built, needs review
- **Where:** `src/ArenaData.cpp`, `src/CharacterKits.cpp`, `src/ArenaView.cpp`,
  `include/ArenaData.h`, `tests/test_nolan_kit.cpp`.

## 2026-11-15: Nolan's kit is playable, and enemies can be knocked into the air
- **Decision:** Nolan's designed kit replaces the placeholder playtest kit.
  - **Airborne** is a new enemy state (`Enemy::airMs`,
    `AbilitySystem::knockUpEnemy`): it cannot act, its windup is cancelled,
    and only a knockback moves it. Brutes stay up 60% as long, the boss 25%.
    Clients draw it rising about 70 px above its shadow, which stays where
    it will land.
  - **Passive:** knock-ups and knockbacks last 35% longer per Expose stack
    on the target, read before the hit consumes one.
  - **LMB, Lower Limb Devastation** (650 ms): an 80-degree half-angle sweep,
    120 px reach, 16 damage, 650 ms knock-up, +1 Expose, then an 80 px hop
    back.
  - **RMB, Sky Splitter** (hold up to 1 s, 5 s cooldown): no damage;
    knockback of 90 to 260 px with charge, all around him within 150 px,
    +1 Expose.
  - **Q, Black-out Kick** (8 s): only on an airborne foe within 230 px. He
    steps in, kicks it down for 48 damage and Stuns it and everything within
    140 px for 1.4 s. Every living Wade on the team gains 1 Resonance for 8 s
    (his Roll already spends it).
  - **Shift, Anime Shit** (4 s): only on an airborne foe within 520 px;
    teleports to where it will land and gives it +1 Expose.
  - A kit can now refuse a press with nothing to act on (`Kit::canCast`):
    the cooldown is not spent, and Nolan shows his reach as a ring.
  - The HUD button shows an ability's short name when the full one does not
    fit ("Lower Limb", "Sky Splitter", "Black-out Kick"); the passive line is
    cut with an ellipsis; the tooltip and character select show the names in
    full.
- **Pillars:**
  - Strategic Crunch serves: Q and Shift work only while a foe is in the air
    (about 0.65 s without Expose), so the combo is a timing decision.
  - Comradery serves: every Expose he stacks is +15% damage on a teammate's
    next hit, and Black-out Kick charges Wade's Roll. It also trades against
    Comradery in one place: the full-charge Lotus can throw enemies 260 px
    out of a melee teammate's reach.
  - Creative Builds serves: airborne is a state any later kit or infusion
    can create or read.
  - Clarity serves: the foe rises off its shadow, Stun shows, and a refused
    press shows why. It is weakened slightly by the long names on the HUD,
    and by bars and numbers piling up when several foes are in the air.
- **Why:** The kit text is the design lead's. Interpretations that are mine,
  to check:
  - "If Wade is an ally" is read as any living Wade in the match, at any
    distance.
  - "End location" is the end of the foe's knockback, and he arrives just
    short of its body.
  - Q also steps him in beside the target, since the kit does not say how a
    kick reaches it.
  - Only enemies can be airborne, so Shift cannot follow an ally.
  - RMB and Shift deal no damage, because the kit text gives them none.
    That is also what lets Expose build: his own damage consumes a stack as
    it adds one.
  - The title "the Prodigy" is mine.
  - Balance from `ArenaSim` (3 seeds each): in a mixed team Nolan's kills are
    51 to 101 against Wade's 33 to 118. An all-Nolan team lasts about as
    long as an all-Wade team (120 to 151 s against 79 to 138 s). The bots
    press Q and Shift blindly, so most presses were refused.
  - Checked in the running game: selectable, the kit text on character
    select, sweep, knock-up above shadows, the Stun from Black-out Kick, the
    Lotus ring. The HUD fixes were built after that run and are not yet seen
    in game.
- **Status:** Built, needs review
- **Where:** `src/CharacterKits.cpp` (NolanKit), `src/ArenaData.cpp`,
  `include/Enemy.h`, `src/EnemySystem.cpp`, `src/AbilitySystem.cpp`,
  `include/AbilitySystem.h`, `include/NetworkProtocol.h`, `src/ArenaClient.cpp`,
  `src/ArenaView.cpp`, `src/ArenaHud.cpp`, `src/UISystem.cpp`,
  `tests/test_nolan_kit.cpp`, `tests/arena_sim.cpp`

## 2026-11-15: Nolan's body and a kick-only starting moveset
- **Decision:** Nolan's body is the fitted `art/models/Nolan.glb` (Meshy,
  shrunk locally to 40,000 triangles), 1.9 units to the top of his hair, on
  joints a human placed. His motion is themed on firebending as Zuko does
  it: a low, wide, bladed stance (lead palm out, rear hand chambered), a
  hand planted on the floor, and the legs drawing big arcs. Every attack is
  a kick. Starting clips, named for his kit: `sweep` (LMB: floor sweep, then
  a hop back), `lotus_charge` and `lotus` (RMB hold and release: a coil,
  then a full airborne turn with the leg out flat), `blackout` (Q: an axe
  kick down through an airborne target), `blink` (Shift: fold up, arrive
  mid-air knee first), plus `idle`, `run` (chest forward, arms trailing),
  `hit` and `death`. Kicks land on frame 2, as Wade's punches do.
- **Pillars:** Clarity: his low stance, flat-out leg and blue hair give him
  an outline no one else has, and each ability has its own shape (floor
  arc, flat spin, vertical leg). Creative Builds: he is the hype foil to
  Wade's plain boxing, so the two do not move alike. Strategic Crunch and
  Comradery in Competition are neutral: no kit rule or timing is built yet.
- **Why:** The first pass put Wade's boxing clips on Nolan's body as a
  placeholder; the design lead rejected that (he is kick oriented, anime,
  Zuko-like), so they were replaced. `hit` and `death` still reuse Wade's
  poses. These are starting poses for the pose editor, not final
  animation: the design lead opened the pose editor and chose to bake
  them unchanged. Baked to `assets/sprites/actors/Nolan.png` (9 clips, 8
  directions, 4576 x 4524, a little over the 4096 guide). Checked in
  previews and the silhouette lineup only: Nolan is not flagged against
  anyone (closest is Wade, shape 0.72). **Clarity is weakened in one
  place:** at game size his face does not read from the front, because the
  hair crest covers it; he is recognised by hair, bare chest and white
  trousers. The model's hands are open, so he never shows a fist. Nolan's
  kit is not in the game, so the clip names and the frame-2 hit timing are
  not checked against code, and he has not been seen in a fight.
- **Status:** Built, needs review
- **Where:** `art/models/Nolan.glb`, `art/models/Nolan.fit.json`,
  `tools/sprite_forge/actors/nolan.py`, `assets/sprites/actors/Nolan.png`,
  `assets/sprites/actors/manifest.txt`, `docs/design/ART_DIRECTION.md`

## 2026-11-15: Ship Wade's generated body
- **Decision:** Make the fitted `art/models/Wade.glb` actor the default for
  `build.py wade`, and bake it into the sprite sheet the game already loads.
  Keep the original boxing controls in `_wade_boxing.py` for the mesh adapter.
- **Pillars:** Clarity serves: Wade uses the textured character model and
  fitted guard already prepared for him. Strategic Crunch, Comradery in
  Competition, and Creative Builds are neutral: kit rules and timing stay the same.
- **Why:** The generated body was only available as an excluded trial actor;
  compiling the client continued to show the older procedural sprite sheet.
  The user requested promoting the model to the in-game actor.
- **Validation:** Baked all 15 clips in eight directions; inspected sampled
  front, side, and back frames. The silhouette check flags six existing
  pairs, none involving the new Wade. The native client loaded the new sheet;
  its scripted match selected Gravon, so Wade combat was checked in previews.
  Before/after: `docs/prototype/wade_mesh_before_after.png`.
- **Status:** Built, needs review
- **Where:** `tools/sprite_forge/actors/wade.py`, `_wade_mesh.py`,
  `_wade_boxing.py`, `assets/sprites/actors/Wade.png`.

## 2026-11-13: Wade's kit rebuilt on real boxing
- **Decision:** (requested by a human, with wireframe references for each
  move; the numbers and the points marked *agent's call* are mine.)
  - **Simple Punches (LMB):** the server picks the punch. He throws
    three-punch combinations chosen at random from ten (1-2-3, 1-1-2,
    1-2-3b, 1-2b-3, 1-3-2, 1-4-3, 2-3-2, 2-3-4, 3-2-3, 3b-3-2; b = to the
    body), never the same one twice running. Each of the six punches (jab,
    cross, lead hook, rear hook, cross to the body, lead hook to the body)
    has its own animation. Damage, range and cooldown are unchanged and
    identical for all six; the third punch still grants +1 Haste and
    resets Roll. *Agent's call:* the punches differ only in picture.
  - **Uppercuts (hold RMB):** alternating 5s and 6s, lead hand first, as a
    loop that stays low between punches. He is now planted: move speed is
    0 while the channel runs (was 55%).
  - **Slip (Q):** he slips to the rear side with the rear hand chambered
    and holds it for the 0.5 s window. Struck in the window, he throws a
    haymaker at the attacker. It now takes 210 ms to land (was instant);
    he is locked in place and cannot be hit until it does. Damage, range
    and the cooldown refresh are unchanged.
  - **Roll (Shift):** a boxing roll (slip, duck, under, up the other side)
    instead of a tumble. New, from the kit doc: with Resonance, Roll spends
    it to travel 430 instead of 190.
- **Pillars:**
  - Clarity, the pillar that decided most of this: you can read which punch
    was thrown; the chamber shows the Slip window is open; the haymaker's
    damage lands on the frame the fist does.
  - Crunch: planted Uppercuts and the haymaker's lock are commitments.
  - Creative Builds: combinations vary run to run; Roll gains a Resonance
    hook.
  - Comradery: neutral.
- **Why:**
  - The old kit alternated jab/cross, had no hooks or body shots, a duck
    for Slip and a forward tumble for Roll, and did not match the kit doc
    in three places (not planted, no Resonance roll, counter with no
    visible punch).
  - Combinations are fixed threes because the Haste trigger is every third
    punch: the finisher of each combination is the punch that pays out.
  - Rejected: per-punch damage or reach (head vs body, straight vs hook).
    The kit doc gives them one effect, and six sets of numbers would hide
    a dominant punch the player cannot choose anyway.
  - Rejected: an instant haymaker. A punch with no travel cannot be seen.
- **Known gaps:**
  - Nothing in the game gives Wade Resonance yet (only El Presidente gains
    it, from his own grab), so the long Roll cannot happen in play. It is
    covered by a test only.
  - Bots: over 6 seeds with Wade + Suds + Gravon + Isaac the team got as
    far as before (rounds 2 to 3), but the Wade bot scored lower in most.
    The bots hold Uppercuts while being hit and spam Slip; whether planted
    Uppercuts are too punishing for people needs a playtest.
  - Not seen in the running game: the client could not be built on the
    machine this was made on. Server logic is covered by
    `tests/test_wade_kit.cpp`; the art was checked in forge previews and
    on the baked sheet.
  - The sheet grew to 5984 x 5772 (15 clips), over the 4096 guideline but
    under the forge's 8192 limit and smaller than Gravon's.

  ![Wade's boxing clips](../prototype/wade_boxing_clips.png)
- **Status:** Built, needs review.
- **Where:** `src/CharacterKits.cpp` (WadeKit), `include/ArenaData.h`
  (`Arena::WadeForm`), `src/AbilitySystem.cpp` (cast events carry the
  form), `src/ArenaView.cpp` (`actionClip`), `tools/sprite_forge/actors/wade.py`,
  `tools/sprite_forge/actors/_rig.py`, `tests/test_wade_kit.cpp`

## 2026-11-13: Fog of war with shared crew sight
- **Decision:** The crew shares sight. Every living hero sees 640 world
  pixels around themselves, a downed hero 260 (enough to see the revive),
  the ship 520. Ground is in one of three states: seen now (clear, and
  lifted by a faint cool light), explored (dimmed; enemies, shots and
  their light are hidden) or unexplored (solid fog). Hidden with the fog:
  enemies and their health bars, enemy shots, damage numbers, enemy dots
  on the minimap. Always shown: teammates, the ship, objectives, the zone
  ring, and pickups anywhere the crew has been. An attack or telegraph is
  shown as soon as any part of it reaches into sight. F3 turns the fog off
  for comparison. A new match starts unexplored.
- **Pillars:** Crunch (what you know is now scarce: scouting and where you
  stand are decisions). Comradery (a teammate's sight is yours, so
  spreading out helps everyone: "when I win, we win"). Clarity is traded
  against on purpose, since fog hides state; the cost is kept small by
  never hiding objectives, the ship, teammates or an attack that can reach
  you.
- **Why:** Requested by a human together with the unlocked camera: a free
  camera with no fog would show the whole map for free. Choices made here
  that were **not** specified and need review:
  - Sight is a plain circle. **Walls do not block it yet**; the arena map
    has one collision shape, so it would change little today.
  - The fog is drawn by the client. The server still sends every enemy, so
    this is presentation, not an anti-cheat boundary (fine for co-op PvE).
  - The minimap hides enemies out of sight but does not draw the explored
    area yet.
  - Before this, the minimap showed every enemy in range. It no longer
    does.
  - All radii are first guesses (`include/config/CameraConfig.h`).
- **Status:** Built, needs review (the feature was requested by a human;
  the rules and numbers above were not)
- **Where:** `include/FogOfWar.h`, `src/FogOfWar.cpp`, `src/ArenaView.cpp`,
  `src/ArenaHud.cpp`, `include/config/CameraConfig.h`,
  `docs/prototype/camera_fog_of_war.png`

## 2026-11-13: Locked and unlocked camera
- **Decision:** Y switches the camera between locked (centred on your hero,
  the default) and unlocked (it stays where you leave it; the cursor within
  28px of a screen edge pans it at up to 1600 world pixels a second, and it
  cannot leave the map). While unlocked, holding Space brings the camera
  back to your hero. A white "YOU" arrow at the screen edge points to your
  hero whenever they are off screen, and the HUD says which mode you are
  in. Aiming follows the camera, so the cursor always aims where it points.
- **Pillars:** Crunch (looking away from your hero to scout is a choice
  with a cost). Clarity (the arrow and the mode label mean you never lose
  your hero or wonder why the view stopped following).
- **Why:** Requested by a human, and it brings the game in line with the
  Controls/HUD doc (unlocked, edge-panning camera, Space to re-centre),
  which the 2026-11-11 entry below departed from. One conflict to flag:
  **Space now means two things.** Locked, it is still the basic attack
  (kept for trackpads); unlocked, it re-centres and does not attack, as the
  doc says. A key that changes meaning with a mode costs some Clarity; the
  alternative (a different re-centre key) would go against the doc. The
  mode is not saved between sessions, and there is no minimap click or
  drag panning yet.
- **Status:** Built, needs review (requested by a human; the Space rule and
  the pan numbers were not specified)
- **Where:** `include/Camera.h`, `src/InputSystem.cpp`,
  `src/ClientPrediction.cpp`, `src/ArenaHud.cpp`

## 2026-11-13: The camera is pulled back (world zoom 1.5 to 0.75)
- **Decision:** The world is drawn at 0.75x instead of 1.5x. About 1700x960
  world pixels are in view (four times the area), and a hero is about 8% of
  the screen height instead of 15%, matched to the reference frame a human
  supplied.
- **Pillars:** Crunch and Clarity of the game state (you can read the room,
  see a pack coming and plan a route, so less of a run is spent walking
  blind). It trades against Clarity of the characters: sprites are half the
  size on screen and are scaled down from their authored size, so fine
  detail and small effects read less well. Health bars and text are drawn
  at a fixed size and are unaffected.
- **Why:** Requested by a human with a reference image. The window is a
  fixed 1280x720; if it becomes resizable, zoom should scale with height so
  the field of view stays the same. Art authored for the old zoom
  (silhouettes, effect sizes, the 300px hero light pool, the floor
  vignette) has not been re-tuned for the new one.
- **Status:** Accepted (requested by a human); the exact value needs review
- **Where:** `include/config/ScreenConfig.h`

## 2026-11-12: The look: inked heroes on a dark world
- **Decision:** The in-game look is set as three layers:
  - **World:** dark, cool, low contrast (floor values in the bottom fifth
    of the range); genus colour arrives as light and glow, not bright
    tiles.
  - **Characters:** the brightest, most saturated things on screen, with
    solid ink shadows, a thick contour and a signature rim light.
  - **Effects:** additive light with bloom that lights the ground.
- **Built 2026-11-13 (the world and effects layers, in the engine):**
  - **World values:** the floor shader pushes every tileset dark and cool
    (texel value 0.045 to 0.245, slate tint), with a floor-only vignette.
    80% of the tile's hue is kept, not the mock-up's near-grey, so the
    map's genus regions still read on the floor (see Why).
  - **Grounding:** a soft contact shadow and a sheared silhouette shadow
    under every player and enemy, from the forge's `KEY_LIGHT`. All
    shadows are drawn under all bodies.
  - **Light pools:** a warm pool around each player; a faint genus-colour
    pool under each enemy that turns danger red as it winds up a hit;
    hits, bursts, swings, beams, projectiles, zones, telegraphs and
    infusion pickups light the floor. Pools add up in a quarter-size
    light map and roll off, so a swarm cannot white out the ground.
  - **Bloom and grade:** the world is drawn offscreen; only what is drawn
    as light (effects, telegraphs, auras) blooms, sprites do not. A mild
    grade and a weak whole-scene vignette (0.12) follow. Health bars,
    names, numbers and the HUD are drawn after it, untouched.
  - **F4** switches the look off and on in game, to compare.
  - Every strength is a named constant in `include/config/LookConfig.h`.
- **Pillars:** Clarity decided it: value separates floor, fighters and
  danger at a glance. It trades nothing against the other pillars. One
  risk for Clarity: a dark floor can hide dark enemies, so enemies need
  the same rim and ink treatment as heroes. Choices made while building,
  all decided by Clarity:
  - Floor hue kept at 80% (above), against the art direction's "never
    bright floor tiles" taken to its limit: the regions are gameplay
    information.
  - Bloom is weighted by coverage squared and telegraph pools were
    halved: at first a filled telegraph circle bloomed into an opaque
    blob over the fight. Readability beats spectacle.
  - The strong vignette is on the floor only, so enemies entering from
    the screen edge are not dimmed.
  - Shadows fall up and to the right, as `KEY_LIGHT` says. The mock-up
    flipped them toward the viewer; that would disagree with the light
    baked into the sprites.
- **Why:** The splash art promises comic inking on black with neon
  accents; the game showed smooth clay figures on a flat brown floor. A
  mock-up with the game's own sprites showed the presentation layer
  alone closes much of the gap (`docs/prototype/styleframe_target.png`).
  Real frames, look off and on, beside the mock-up:
  `docs/prototype/look_before_after.png`.
- **Not achieved / open:**
  - No rim light or outline on enemies. In the frames looked at (Toxlith
    and the old recoloured enemy sheets, on all four floor regions) they
    stayed readable thanks to their pools, so it was left out; a dark
    enemy on a dark floor is still the risk to watch. A rim needs a
    sprite shader (ImGui can only multiply a sprite's colour).
  - The boss (a dark purple body) was seen once, at the screen edge, and
    read as a dark mass on the dark floor. Its pool was then raised
    (`BOSS_POOL_STRENGTH`), but the boss was not seen on screen again
    after that: **unverified**, and the first thing to check.
  - The floor has no seams, cracks or leaking genus glow: the tileset is
    flat colour, and that detail is art, not code.
  - Effects are still alpha-blended shapes that bloom, not true additive
    light; hit flashes still tint red, not white.
  - The Blue Zone ring and the white ring under the local player are
    fainter against the graded world than before; not retuned.
  - Effect "verb" moments (detonate, spread) do not cast pools yet.
  - Looked at only in the WASM client (Edge, one map, Wade, about 20
    enemies). Not measured for frame time; not seen on the native client.
- **Status:** Built, needs review.
- **Where:** `docs/design/ART_DIRECTION.md` ("The look"),
  `tools/sprite_forge/styleframe.py`, `include/config/LookConfig.h`,
  `src/PresentationLayer.cpp`, `src/TileRenderer.cpp`,
  `src/ArenaView.cpp`, `src/RenderSystem.cpp`, `src/UISystem.cpp`

## 2026-11-12: Character bodies come from generated models; ink style
- **Decision:**
  - **Bodies:** a character's body is an image-to-3D model made from its
    concept art (`art/models/<Name>.glb`). The forge puts it on the
    existing skeleton, so clips, eight directions and carry sockets are
    unchanged. Code-built parts remain for props, springy cloth and
    simple creatures.
  - **Shading:** a new `ink` style: lit tone, cool shadow tone, solid ink
    in the shadow cores.
  - **This reverses** the earlier ruling against image-to-3D tools
    ("Heroic body kit" entry below). A human reopened and decided it.
- **Pillars:** Clarity: a character that matches its splash art is
  recognised at once, and ink blacks hold shapes together at 100 px.
  Creative Builds is helped indirectly: a 30-character cast is only
  reachable if a body costs a generation and a fit, not days of code
  modelling.
- **Why:** After many passes the code-built bodies still read as clay
  figures; code cannot draw a face or cloth. At game size the AI-drawn
  Wade turnaround already matches the splash art
  (`docs/prototype/styleframe_closeup.png`). Rejected: 2D frames from the
  image pipeline (every move in eight directions must stay consistent,
  which has not been tenable) and more shading on code-built bodies (the
  mock-up shows its ceiling).
- **Not yet shown:** the route is proven end to end only with a stand-in
  model exported from the code-built Wade. **No real generated model has
  been baked**, so the quality claim is untested. No shipped sprite
  changed; the five existing actors are still code-built.
- **Status:** Accepted (route chosen by a human); the pipeline is Built,
  needs review
- **Where:** `tools/sprite_forge/skin.py`, `fit.py`, `selftest_skin.py`,
  `forge.py` (`shade_ink`, albedo pass), `actors/_mesh_template.py`,
  `art/models/README.md`, `.claude/skills/character-art/SKILL.md`

## 2026-11-12: Wade's boxer guard and likeness restored
- **Decision:**
  - **Guard:** a boxer's guard, not Ken's stance. Chin tucked behind high,
    tight fists, elbows in, shoulders hunched, slight lean.
  - **Likeness:** a tight short white crop instead of spiked hair, a full
    dark beard and hard brows, bold tiger stripes on the left arm (on the
    skin, not floating), and forearm hand-wraps, a brown belt and bandaged
    lower legs, all from the splash art.
- **Pillars:** Clarity: a recognisable character at a glance. It is also
  the character's identity.
- **Why:** Human feedback: the stance was too stiff and upright for a
  boxer, and the likeness had drifted.
- **Status:** Accepted (requested by a human); the exact pose values are
  Built, needs review
- **Where:** `tools/sprite_forge/actors/wade.py`

## 2026-11-12: Proportions retuned to 3rd Strike, not DBZ
- **Decision:** Wade is retuned from bodybuilder to martial-artist
  proportions, using a 3rd Strike Ken reference from the human:
  - longer legs and arms,
  - squared capped shoulders (a new `square` clavicle bar in the body
    kit) over a real waist,
  - smaller deltoids and pecs, normal-sized fists,
  - an upright wide-stance guard with the fists in front of the chest.
- **Pillars:** Clarity: a familiar fighting-game silhouette. It is also
  the target look.
- **Why:** The first body-kit pass read as "muscly DBZ".
- **Status:** Accepted (requested by a human); the exact values are
  Built, needs review
- **Where:** `tools/sprite_forge/actors/_body.py`, `tools/sprite_forge/actors/wade.py`

## 2026-11-12: Heroic body kit and fighting-game motion; Wade rebuilt
- **Decision:** Characters build on a shared heroic body kit: a spine
  chain, curved muscle and proportion parameters. The forge gains:
  - overlapping action,
  - spring-driven secondary motion,
  - squash and stretch.

  Wade is rebuilt as the test, in the toon style: a broad, heavy-handed
  veteran with oversized wrapped mitts. His idle is a boxer's bounce. His
  punches have anticipation, a stretched smear, a held impact and a
  recoil. His hair and sash swing on springs.
- **Pillars:** Clarity: strikes read as strikes (the stretch and hold show
  the hit). It also gives the cast its feel.
- **Why:** Human feedback: proportions and rigid movement were what kept
  the characters from feeling like 3rd Strike / MvC2. The human ruled
  out image-to-3D tools.
- **Status:** Accepted (requested by a human); Wade's specific look and
  timing are Built, needs review
- **Where:** `tools/sprite_forge/actors/_body.py`, `tools/sprite_forge/actors/wade.py`,
  `tools/sprite_forge/forge.py` (`clip_frames`)

## 2026-11-12: Art style moves from pixel art to toon-shaded 3D
- **Decision:**
  - **Pixel art is dropped.** The forge gains a toon render: anti-aliased
    cel shading, ink outlines and creases, and a signature rim light.
  - **Organic shapes:** a `tube` primitive gives curved, tapering forms.
  - **Gravon rebuilt as the test case:** heroic proportions, smooth
    muscle, flared torn trousers, chunky hair, and the blade on his
    spine.
  - **Inspirations:** 3rd Strike / MvC2, Hades, Risk of Rain 2,
    Battlerite.
- **Pillars:** Clarity serves: bolder shapes, outlines and rim light. It
  also gives the game a visual identity.
- **Why:** Human direction. Blocky primitives at about 60 px could not
  give 30+ characters distinct, appealing shapes.
- **Open question (needs a human):** pre-rendered sprites or real-time
  3D?
  - At this resolution, Gravon's sheet is about 200 MB of GPU memory,
    with eight directions and 63 frames. That doesn't scale to four heroes
    in a match plus enemies, or to the WASM build.
  - Options:
    (a) keep pre-rendering, but mirror to five directions, trim frames and
    compress textures;
    (b) render these same jointed models in real time in Gambit with a
    toon shader. That is the Battlerite / Risk of Rain 2 approach: tiny
    memory, smooth turning at any angle, and dynamic light. It is engine
    work.
- **Status:** Proposed
- **Where:** `tools/sprite_forge/forge.py`, `tools/sprite_forge/actors/gravon.py`,
  `src/Texture.cpp`, `src/ArenaView.cpp`

## 2026-11-12: Poses carry personality; Gravon's silhouette is a sword
- **Decision:**
  - **Gravon:** the sword runs down his spine at rest (pommel above the
    head, crossguard at the shoulders), so his silhouette reads as a sword.
    The host slumps underneath. He draws the sword only to attack, using
    the new per-joint show/hide in the forge.
  - **Suds:** idles with a toast.
  - **Wade:** a compact, unbothered guard instead of a lunge.
  - **Presidente:** chest out and chin up, on sturdier legs.
- **Pillars:** Clarity: each character is still distinct, and now also
  in character. Presidente and Suds side-on sit exactly at the
  look-alike line (0.72): two heavy bruisers from the side are both thick
  columns. Front, back and three-quarter views are clearly different.
- **Why:** Human feedback: the silhouettes were distinct but did not show
  personality, and the postures looked odd. The sword silhouette was the
  human's idea, and it fits the Soulblade passive in Character Concepts.
- **Status:** Accepted (requested by a human); the specific poses are
  Built, needs review
- **Where:** `tools/sprite_forge/actors/`, `tools/sprite_forge/forge.py`

## 2026-11-12: Suds and Gravon get forge art; Toxlith restyled
- **Decision:**
  - **Suds** is "the barrel and the cooler": a cooler at his hip and a can
    raised high. His abilities play toss, belch, rounds and chug.
  - **Gravon** is "the blade": a sword longer than he is tall, resting
    across his back. His abilities play alternating slashes, the Ravager
    overhead smash, Fury and Rush.
  - **Toxlith** follows the reference image: a warty acid-green toad-lizard
    with a magenta spine crest, venom beads and a hanging tongue.
- **Pillars:** Clarity serves. The silhouette check flags no pair among
  the forge cast; Presidente and Suds side-on are the closest at 0.66.
  Creative Builds: the characters are visually distinct, and each move has
  its own animation.
- **Why:** Requested by a human. Suds is the MVP's lead character, and
  Gravon's blade is the cast's strongest silhouette hook.
- **Status:** Accepted (requested by a human); the specific looks are
  Built, needs review
- **Where:** `tools/sprite_forge/actors/`, `src/ArenaView.cpp` (`actionClip`)

## 2026-11-12: Silhouette-first art direction; Presidente and Wade reshaped
- **Decision:** Every in-game asset must pass the "who's that?" silhouette
  test from the art on-ramp. `tools/sprite_forge/silhouette.py` checks it.
  - Presidente is now an inverted triangle: boulder shoulders, small legs
    planted wide, a tall striped crest, and a fists-on-hips idle.
  - Wade is a lean lunge: a long bladed stance, oversized white wrapped
    mitts by his face, and swept-back hair.
  - Both render with chunkier pixels (`PIXEL_SCALE` 1.35), at the same size
    on screen, putting Wade near the 64 px target in DD-AA-007.
- **Pillars:** Clarity serves: the heroes now read as different shapes.
  It does not fix finding yourself in a swarm, because enemy bodies cover
  any outline; that needs a player rim or outline (not built).
- **Why:** The forge actors had shared one skeleton and posture, and their
  identity lived inside the outline. A cape flare was tried on Presidente
  and removed because it read as debris. The chunkier pixels look almost
  the same as standard pixels at play size, so they were kept for
  consistency with DD-AA-007.
- **Status:** Accepted (requested by a human); the specific shapes are
  Built, needs review
- **Where:** `tools/sprite_forge/actors/`, `tools/sprite_forge/silhouette.py`,
  `docs/design/ART_DIRECTION.md`

## 2026-11-12: Effect visual language and effect verbs
- **Decision:** Every effect gets its own colour, motion and icon. Stacks
  drive the size of its aura, its particles and the body tint. Six verbs
  have their own moments: apply, amplify, spread, detonate, corrupt
  (buff → debuff) and purify (debuff → buff). Ordinary enemies show
  small pips instead of icons; damage-over-time numbers are smaller and
  dimmer. There is an effect lab on F12 for trying it all.
- **Pillars:** Clarity serves: effects were text tags before. Creative
  Builds serves: this is the substrate for spread, detonate and corrupt
  builds. Clarity trades a little at scale: a big poisoned crowd makes a
  large green blob of auras. That reads as "the crowd is poisoned", but
  watch it in playtests.
- **Why:** Requested as a slice to judge before designing build pools. See
  `docs/design/EFFECT_VISUALS.md`.
- **Status:** Accepted (requested by a human); the specific look is Built,
  needs review
- **Where:** `src/EffectVisuals.cpp`, `src/AbilitySystem.cpp`, `src/MatchDirector.cpp`

## 2026-11-12: Poison is its own effect, separate from Wound
- **Decision:** Venoxarid infusions (Toxic Miasma, Toxic Blade, Acidic
  Shell, Speed Siphon, Venom Infusion) now apply Poison instead of Wound.
  Poison does 5 damage per tick per stack like Wound, but caps at 30
  stacks instead of 10. Cauterize consumes both. Mend purifies Poison.
- **Pillars:** Clarity: poison and bleeding look different. Creative
  Builds: a higher cap leaves room for amplify and spread builds.
- **Why:** Weaker per-stack values were tried. At 2 per stack the
  Suds/Gravon/Isaac/Zephyr bots won 1 of 3, and at 4 per stack 4 of 10.
  At 5 per stack they win 7 of 10, whether the cap is 10 or 30, the same
  as before the change. Mina/Volgore/Wade/Isaac still lose all 10, as
  before. Magnarok burn still uses Wound and should be split the same way.
- **Status:** Built, needs review
- **Where:** `include/config/EffectConfig.h`, `src/Infusions.cpp`

## 2026-11-11: El Presidente's leaps go higher and farther; Bomba is a sit-out powerbomb
- **Decision:** Leap height up about 60%. Bomba range is 170 to 420 by
  charge (was 120 to 320), Splash range 460 (was 360). Air time is 620ms
  for Bomba and 600ms for Splash, and he sits for 260ms after Bomba.
- **Pillars:** Clarity (a big, readable wind-up and landing) and Creative
  Builds (a distinct mobility-and-grapple playstyle). Crunch takes a small
  cost: the longer air time and the seated recovery are a deliberate
  commitment window.
- **Why:** Requested by a human. The commitment window keeps the extra
  range from being free.
- **Status:** Accepted (requested by a human)
- **Where:** `src/CharacterKits.cpp`, `tools/sprite_forge/actors/presidente.py`, FWFsoft/gambit#9

## 2026-11-11: Grappled foes are pinned to the carrier's hands
- **Decision:** The sprite tool exports a per-frame hand position, and the
  held foe is drawn there, in front of or behind the carrier.
- **Pillars:** Clarity: you can always see who is held and where they
  will land.
- **Status:** Built, needs review
- **Where:** `tools/sprite_forge/forge.py`, `src/ArenaView.cpp`

## 2026-11-11: El Presidente's kit (grappler Playmaker)
- **Decision:** 330 hp, speed 238. While holding a foe (up to 3.8s) he
  moves 15% slower and every button switches to a finisher. The boss cannot
  be grabbed. Abrazo (bear hug) has its own 7s cooldown.
- **Pillars:** Creative Builds (a hold-state kit unlike any other), Crunch
  (the hold timer forces you to choose a finisher quickly), Comradery
  (a held foe is helpless, which sets up teammates).
- **Why:** Built from his splash art and the Character Concepts doc. All
  numbers are first guesses and have not been through the bot simulator.
- **Status:** Built, needs review
- **Where:** `src/CharacterKits.cpp`, `src/ArenaData.cpp`

## 2026-11-11: Prototype match is co-op win/lose, not last player standing
- **Decision:** The crew wins by killing the boss and loses if everyone is
  down at once or the ship is destroyed. Score is per player, and the top
  scorer each round gets a bonus infusion.
- **Pillars:** Comradery in Competition is only half served. The GDD and
  CORE GAMEPLAY list "one player is left alive" as an end condition; that
  is **not built**, so the competitive tension the pillar asks for is
  weak.
- **Why:** The co-op loop came first so the core systems could be tested.
- **Status:** Built, needs review (open question: add a last-standing
  ending?)
- **Where:** `src/MatchDirector.cpp`

## 2026-11-11: Space is basic attack; the camera is locked to the player
- **Decision:** Space and LMB both basic attack. The camera follows the
  player.
- **Pillars:** Clarity (you never lose your character). Crunch is
  slightly weaker, because you cannot scout with the camera.
- **Why:** Simpler for the first prototype. This **differs from the
  Controls/HUD doc**, which has an unlocked, edge-panning camera and Space
  to re-centre it.
- **Status:** Superseded in part by "Locked and unlocked camera"
  (2026-11-13): the camera can now be unlocked, and Space re-centres it
  while it is.
- **Where:** `src/InputSystem.cpp`, `src/RenderSystem.cpp`

## 2026-11-11: Infusions give genus effects only, with no slot talents
- **Superseded** on 2026-11-17 by "Infusions are items; the suit is a core
  plus four tiered trees".
- **Decision:** Each infusion applies its genus effect in the tree you put
  it in (Offense, Defense, Mobility or Genealogy). More infusions of the
  same genus level it up.
- **Pillars:** Creative Builds is only partly served. The Genera and
  Infusion doc decided on "BOTH" (a slot talent plus the genus effect) and
  per-item stat lines; neither is built.
- **Status:** Built, needs review
- **Where:** `src/Infusions.cpp`

## 2026-11-11: The input latch keeps quick taps
- **Decision:** A press is remembered until the server reads it, even if
  the press and release arrive in the same tick.
- **Pillars:** Clarity: every press you make does something.
- **Status:** Accepted (a bug fix)
- **Where:** `src/AbilitySystem.cpp`

## 2026-12-29: Heroes' hands come from Mixamo, not from code

Status: Built, needs review

Wade's clips now play Mixamo's own finger animation (all 15 takes downloaded again with every bone, converted against the rig the human laid out on the bench). The code fist that was stamped on every frame is gone, except on the two clips that are not from Mixamo (hit, death); there the thumb now folds across the palm instead of sticking out. Pillar: Clarity. A boxer's hands are the read of his kit, and hands that bend wrong read as broken. Following on: the other heroes get the same treatment.

## 2026-12-29: Wade's game sheet plays his Mixamo takes whole; fit to the kit comes next

- **Decision (requested by a human):** "looks right first, game feel second."
  - Every clip on Wade's sheet is the moving part of its Mixamo take, at the take's own speed, drawn at 12 frames a second. That is 400 frames, on two sheet pages (`Wade.png`, `Wade.1.png`); the forge and the engine now support pages.
  - His punches play straight through from their first frame, wind-up included (`Config::Wade::PUNCHES_AT_TAKE_SPEED`), instead of starting on contact and squeezing the way back into 0.35 to 0.64 s.
  - The kit's own timing is unchanged: the GCD, when the server lands the hit, the hitstop and the effects. A punch takes 1.4 to 2.5 s to play out, so the next press cuts it off, and the hit and its burst come before the fist arrives.
- **Next, with the human, move by move:** pick each punch's part of its take and its speed so it feels responsive, then line the hit, the hitstop and the effects up with the fist (the contact frames in `include/PunchFx.h`).
- **Pillars:** Clarity, for now: the motion reads as the boxer it is. It trades against Strategic Crunch and game feel until the per-move pass; flagged here.
- **Cost:** about 2.6 sheets' worth of texture memory for Wade, against 1 before. Watch it on the web build.
- **Status:** Built, needs review.

## 2026-12-29: Wade's hit and death are Mixamo takes; Mixamo first for every hero

**Decision:** Wade's hand-made hit and death are replaced by Mixamo's "Head Hit" (a medium straight to the head) and "Knocked Out" (falling to his back), played whole. From now on every hero's moves come from Mixamo where Mixamo has them, and are hand-made only where it doesn't (El Presidente's kit, probably). The procedure is in tools/sprite_forge/README.md, "Heroes on Mixamo".

**Pillars:** Clarity (a hit and a knockout that read as a boxer's). The death is 5 s long: dead time for the player to weigh against Strategic Crunch when the kit's timings are fitted.

**Status:** Built, needs review.

## 2026-12-29: Mixamo takes play whole, every frame, at their own speed

**Decision:** every Mixamo clip of Wade's (idle, run and the 14 kit moves) is the whole take, every frame, at the take's own 30 fps, on our skeleton (which is Mixamo's). No windows, no resampling to fewer frames, no easing in from a stance. Only the horizontal root travel is dropped (the game moves him). This replaces the 13-frame cross below.

**Pillars:** Clarity (motion that reads cleanly, as animated). Trades against Strategic Crunch for now: moves are their take's length (the jab 1.5 s, the cross 2.0 s), not the ability timings; fitting them to the kit is later polish on top of the clean import.

**Why:** the human: "same skeleton, same animation", start from canned animation that imports cleanly, polish later. Cutting and resampling made the cross snap.

**Open:** the game's sprite sheets aren't rebaked yet; when they are, they'll be larger (30 fps), and the kit's timings need matching.

**Status:** Built, needs review.

## 2026-12-29: Wade's cross keeps 13 frames, and takes ease in as whole rotations

**Decision:** the cross clip samples every other frame of Mixamo's take (13 frames at 32 fps, the same 0.41 s) instead of every third (9 at 22). Easing a take in from the idle and back out now blends each joint as one rotation (slerp), not angle by angle.

**Pillars:** Clarity (a punch that reads as a punch, not an arm that teleports). Trades a little sprite sheet size.

**Why:** the human saw the cross's arm "snapping around". Mixamo's own take straightens the elbow 85 degrees in two frames; sampling every third frame skipped the extension (an 82 degree jump between sprite frames). Angle-by-angle easing could also swing a shoulder the long way round.

**Status:** Built, needs review.

## 2026-12-29: Live 3D heroes get one splash colour grade

**Decision:** in the look lab (live 3D heroes, Arc System Works inverse-hull lines), every hero's lit colour goes through the same grade: 25% less saturation, 10% darker, and blues and violets taken down further by a hue-vs-saturation curve. The room's ambient light is less blue. The grade is one setting for all heroes, not tuned per hero. Also settled in the lab: no rim light, no "simplified forms" capsule normals, no toned inner hull lines (the hull only draws the outer contour). The film finish's grain is fine (one pixel), moves at 8 frames a second with short blends between them, and shows occasional white specks.

**Pillars:** Clarity (heroes read as the same characters as their splash art). Creative Builds & Dynamic Play is unaffected.

**Why:** Meshy paints textures about a third more saturated than the splash art (Wade's pants 0.45 vs 0.30). The human saw Wade, Valthor and Mina with the grade and said they look exactly like their splash art. Rim light was rejected as unmotivated light that cheapens cel shading; the capsule normals looked worse.

**Status:** Built, needs review. It is a browser lab only so far; the engine still draws baked sprites.

## 2026-12-29: The engine draws heroes with the look lab's techniques, word for word

**Decision:** live 3D heroes in the engine (`LiveHero.cpp`) use the look lab's own shaders, copied without changes: the inverse hull outline on its own smooth normals, width per body part, width that follows the camera (2.2/1080 of the screen's height times the part weight), hard-edged key and room fill tones, the key light cut by the blinds where a scene has a window, cast shadows from a 2048 shadow map with 3x3 PCF, the splash colour grade, and the film finish (`FilmFinish.cpp`) over the whole world under the HUD. Each technique is a switch, named and ordered as the lab's panel, in a debug panel (F3, in game and in `Client --look-lab`). `Client --look-lab [Hero]` rebuilds the lab's scene in the engine (room, blinds, light, splash framing, pose); its render matches the lab's to within the random grain (with the film off, 99.95% of pixels match). The game keeps the world's key light direction and a flat ground shadow; the blinds and the painted room belong to the lab scene, and a per-map window light is future work. Also: the mouse wheel zooms the world (0.75x to 2x), as in League of Legends, instead of making heroes bigger.

**Pillars:** Clarity (heroes look like their splash art at every zoom; one look, checkable technique by technique).

**Conflict (flagged, needs a human):** the film finish was tuned on a dark room with the hero 1,300 px tall. Copied verbatim over the game, where a hero is about 250 px tall on a bright floor, its line softening, colour offset and wide glow wash the hero out and blur the outline (screenshots in the session). This weakens Clarity until decided: keep it verbatim, scale its blur sizes to the hero's size on screen, or keep only its grain, blacks and whites in play.

**Status:** Built, needs review.

## 2026-12-29: One way to draw a character: every rigged body is live 3D

**Decided.** `ArenaView::drawActorFrame`, the one call every character
already goes through, draws the actor's live 3D model whenever it has one
that plays all of its clips. Heroes, every Venoxarid enemy, the boss, the
civilians and Wade's afterimages all take that path; there is no
hero-only branch any more. Exported 34 more actors with
`tools/sprite_forge/live_export.py` (40 live in all). Actors drawn live
skip decoding their sprite sheets at boot (61 fewer sheet textures). The
game's colours carry over: the tint multiplies the body (hit flash,
status), its alpha fades the figure, and a target or ally outline draws
the inverse-hull line in that colour at twice the width. The F3 panel and
the log show how many figures a frame draws and the frame time.

**Still sprites:** rigid props with no skeleton (Scrap, the hex totem,
the ship, dropped blades, bombs, chain links). Toxlith has no model (not
in the game).

**Pillars.** Clarity: one look, one scale and one light for everything on
screen; heroes and enemies no longer read as two art styles, and enemies
now stand at the same metres-to-pixels as heroes. Targeting still reads
through the coloured line.

**Trade-offs, flagged.** A lifted or airborne enemy no longer spins (the
sprite's `rotation` is not applied to the model yet), and the hover
brightening (`light`) is not applied to live figures; the target line
still shows. Measured 12 figures at the same frame time as all sprites
(18-24 ms in test mode both ways); bigger crowds not yet measured.

Status: Built, needs review.

## 2026-12-29: Wade cancels on the hit, with a 0.25 s buffer

**Status:** Built, needs review. Picked by Noah in the "Wade punch feel"
mock-up (three cancel rules side by side), then built into the game.

- A punch's hit opens his next punch: the GCD runs from the press to the
  contact frame, and the next punch cuts the follow-through off. Pressed
  nothing, the take plays whole.
- Before the hit a key does nothing, except within 0.25 s of it
  (`PRESS_BUFFER_MS`): then it is kept and thrown on the hit. So the GCD
  sweep on his bar ends exactly when a press would go at once.
- His auto (off the GCD) waits for the whole take, so it never cuts the
  animation off. Rule for every hero: moves off the GCD show no sweep and
  do not animation cancel (/hero-playbook Play 5).
- Hitstop by weight: none on the Jab and Body Jab, 50 ms on the Cross and
  Body Cross, 70 ms on the hooks; the Liver Shot and Power Shot keep the
  engine's.
- The Cross winds up in two jabs' time (667 ms, was 833); its
  follow-through keeps the take's speed.
- His own hits kick the camera: one sideways jolt that settles in a third
  of a second, bigger with the hitstop (none on the Jab).
- Enemy hit sounds are qubodup's "Punch" recordings (CC0), for every hero
  (SFX.md already says an enemy hit is "a short punch").

**Pillars:** Clarity (every hit is felt; the sweep tells the truth about
when a press goes), Strategic Crunch (light punches are quick, heavy ones
cost a beat of hitstop). **Trade-off flagged:** he now throws punches much
faster than his gas refills, and the Final Round's cash-ins last a little
longer than normal (fast hands, then the longer dead stop). Both are for
the balance check-in, per the playbook, not fixed here.

## 2026-12-29: Wade in the game as tuned: wind-up fix, lab sounds, idle, move-cancel

**Status:** Accepted (requested by a human: Noah played each change)

- **Wind-up pause fixed.** The client's contact time divided two integers
  (`contact / fps` = 4/12 = 0), so Wade held frame 0 for the whole wind-up
  and only punched at the hit. Now a float. Pillar 4 (Clarity): the fist
  lands when the hit does.
- **Punch sounds are the sound lab's mix.** `tools/sfx/bake_wade_punches.py`
  runs the lab page itself (whoosh, snap, body, weight, tail, suck-in,
  Noah's voice, bus compressor) offline into `assets/sfx/wade/*.ogg`, one
  file per punch per voice take, starting at the press with the hit at the
  game's contact time (the script stops if the lab's hit times differ from
  `WadeConfig.h`). Mix values: `tools/sfx/wade_punch_mix.json` (voice 0.55,
  down from 0.8 after Noah heard it in game). Wade's own moves no longer play
  the generic placeholder cast/hit bleeps, which Noah found immersion-breaking.
  Pillar 4. Known gaps: the Final Round's double speed is not in the sound's
  timing; the paw auto uses the jab sound.
- **Idle at 60% speed** (`Config::Wade::IDLE_SPEED`): the bounce read as
  hyperactive. Noah: "way better, ship it".
- **Moving after the hit cancels the take into the run**, like a new punch;
  before the hit the server already holds him (planted). The paw lands at
  once, so moving always cancels its animation. Pillar 4 and feel (Play 5).

## 2026-12-29: Wade's Liver Shot loads in the wind-up; one big cone; tiger only on power punches

**Status:** Built, needs review (requested by a human, Noah, in play)

- **Liver Shot timing:** the Worn Down marks are named at the press and fly from over the target's head into his fist as he draws it back. At contact the fist, the marks' drive-in and the cone all land together. The old stop-and-load hold after the thud is gone, and the marks no longer fly a second time.
- **Liver cone:** three times the reach. `LIVER_CONE_REACH` goes 95 to 285, and `LIVER_CONE_MARK` goes 18 to 54 per mark, so at 5 marks it reaches 555 px. The angle stays 60° and the target cap stays 5. It is drawn as one solid striped wedge that matches the hit area exactly, with hard edges and a front that travels out. This replaces the three separate tiger stripes, which read as slits.
- **Paw auto-attack:** it winds up like a jab, and the hit lands on fist contact. Moving before contact cancels it.
- **Facing:** facing stays locked toward the punch until it lands.
- **Hooks:** both hooks get the silver streak. The tiger stripe is saved for the power punches: the Power Shot and the Liver Shot's dig.
- **Power Shot:** the uppercut's tiger arc is bigger, lasts longer (0.42 s to 0.75 s), always draws over Wade, and swings out to the side so it shows from every angle.

**Pillars:**
- **Clarity (4):** the telegraph reads, the hit area is visible, and power punches look different from fillers.
- **Creative Builds (3):** the larger cone makes stacking Worn Down before the Liver Shot a stronger choice. The sims need re-running to check that it doesn't dominate. The cap of 5 targets now limits a much larger area.
- **Liver cone damage (follow-up):** the cone now fires on every Liver Shot, with or without Worn Down marks and even when the fist kills the target. It hits everyone in it, up to 5, for half of the whole punch (fist plus marks). Before, it skipped at 0 marks and dealt only half of the marks' damage, so the cone you could see often hurt nobody. Pillar 4, "what you see is what hits." This is a buff to Wade's area damage, so the sims need re-running.
- **Liver cone fizzle:** the cone keeps rolling outward as it burns out. The holes open through its whole area instead of eating from the root, and the noise moves every frame instead of every other one, so it no longer looks choppy or lags backwards.
- **Liver cone hit rule (Noah, 2026-12-29):** the cone hits every enemy it touches and nothing else. The skip for packs nobody had pulled is gone, and so is the cap of 5 targets. The drawn cone now points the way the damage goes, from Wade through the target, and uses the same reach and angle, so the shape you see is the area that hits. Pillar 4. The cap's removal is a balance change for the sims.
- **Liver cone size jump fixed:** the full-size cone went to whichever hit counted as "first" in his newest punch slot. When he threw his next auto-attack, the slot changed and the cone jumped to half size. Now it counts per punch, and only the target's hit draws the cone.
- **Liver cone, rebuilt so it can be trusted (Noah, 2026-12-29: "verify it yourself"):** the server now sends the cone it hits with (`fxCone`, moment `LiverCone`: origin, direction, reach, angle). The client draws that cone where it hit and at that size. It goes out in 0.12 s and then fades without changing size. Checked in a recording from the real game: into the training pack (`GAMBIT_AT_DUMMY=pack`), the server hit exactly the two dummies inside the drawn cone, and when Wade walked away the cone stayed where it was.
- **Liver Shot pips:** during the wind-up, each Worn Down pip leaves the tracker over the target's head, the last one first, and flies into his fist; the tracker empties as they go. Checked in the same recording.
- **Liver cone hits show on every victim (Noah, 2026-12-29, Clarity):** the damage was already landing (137 each, server log), but it was invisible: the client dropped the hit sparks of the cone's victims as the punch's "second beat", the cone's bright core covered their flash, and dummies had 100000 health. Now each victim the server hits gets a `LiverConeHit` moment: a flash, a blast and smoke thrown down the cone, timed to the cone's front, plus a freeze (`holdHit`). Training dummies have 3000 health, and the target frame shows "-N" taken. Status: Built, needs review.
- **Worn Down pips without a bar (Noah, 2026-12-29, Clarity):** lit pips are inked, empties are ghosts. Pressing Liver Shot drops the empties, and the lit ones leave one at a time into his fist. Status: Built, needs review.

## 2026-12-29: The spell effects playbook's finishing techniques are in the game

**Status:** Built, needs review (Noah: "make it all work")

From the spell effects playbook (artifact 9Re6iuNhrHHsex69hndmrd), the items that were not yet built:

- **16-bit float scene** (`PresentationLayer`, probed at start; falls back to 8-bit, `GAMBIT_LOOK_8BIT=1` forces the old path). Effect cores above 1 keep their heat into the glow. The world's look does not change, because only light above 1 feeds the new glow.
- **Third, warm, widest glow** (1/16 size, fed only by light above 1, warmed at the edge, `BLOOM_GAIN_HALO`, `HALO_WARMTH`) and **burn to white** in linear light in the composite (`BURN_FROM/TO/AMOUNT`).
- **Impact frames** (`include/ImpactFrame.h`): for about 4 frames (`IMPACT_SECONDS` 0.07) the floor goes flat in the move's tone, every body goes to ink, radial speed lines in the core tone spring from the blow, the glow is off, and the effects keep drawing. At most once a second. Only the local player's Power Shot and Liver Shot cone fire one. The floor tone is 0.14 of the core, not the lab's 0.35, because 0.35 read in the game as a near-white flash rather than the mock-up's dark beat. Pillar 4 (the biggest hits read at a glance) and feel.
- **"Reduce flashes and shake"** setting: no impact frames, and 30% shake (`CALM_SHAKE`). Pillar 4: accessibility.
- **Other players' effects at 60% alpha** (`ALLY_FX_ALPHA`). Pillar 4 (your own hit reads first) and Pillar 2 (a teammate's big move doesn't hide yours).
- **Bodies under an effect drawn again faintly on top** (`COVERED_BODY_ALPHA` 0.45). This covers enemy sprites only; live 3D heroes are not redrawn. Pillar 4.
- **Switches** for each of these in the F3 look panel, plus a "Fire one" impact-frame button, to compare on and off in the game.

Not built yet: the effect lab's pause and scrub, the optic beam moved onto SpellFx, Volgore's flame and smoke family, and the tentacle, skull and rune shapes.

Test fixed: `AutoAttack` expected Wade's punch to hurt on the press. It now waits for the take's contact frame, which is the intended behaviour since the Mixamo takes went in.

## 2026-12-29: Every hero on the full Mixamo skeleton, snapped to Mixamo

**Status:** Built, needs review (Noah: "propagate that feature to all... run the snap to Mixamo for each")

- The rig bench's Mixamo guides (blue rings) and Snap to Mixamo now show for every hero, not only Wade: their bench files are re-exported from actors that already use the full Mixamo skeleton.
- Snap to Mixamo (the bench's own maths: spine, neck, head, collarbones, balls and toe tips onto Mixamo's rest skeleton) was run on Isaac, Judas, MILES, Nolan, Zephyr, Mina, Valthor and Volgore, and written to `art/models/<Name>.fit.json`, the bench's saved rigs and `assets/live/`. Isaac, Judas, MILES, Nolan and Zephyr go from the old 14 joints to the full 58; their fingers and collarbones are the forge's automatic guess until a human places them. Wade is unchanged.
- ~~Known gap: only Wade's takes retargeted~~ Closed the same day: every hero's Mixamo takes are retargeted onto the snapped rigs (see the next entry).
- Pillar 4 (Clarity: animation reads as Mixamo made it) and the team rule "our skeleton is Mixamo's".

## 2026-12-29: Every hero's Mixamo takes retargeted onto the snapped rigs

**Status:** Built, needs review (Noah: "get it done"; "don't be precious with it, just best effort based on the hero identity and look")

- All 113 takes Isaac, MILES, Mina, Nolan, Valthor, Volgore, Wade and Zephyr play are now solved against the snapped rigs (`mixamo.py`), so they play Mixamo's motion on Mixamo's skeleton. Live models (`assets/live/`) and the rig bench files are re-exported. Wade's takes and live model come out unchanged (his rig was already on Mixamo).
- 63 takes were downloaded from Mixamo again (only Wade's FBX were on this machine). Zephyr's magic pack uses the same Mixamo takes as Isaac's, so his come from Isaac's files.
- **Where the old takes' Mixamo names were lost, they were picked to fit the hero, not recovered.** Mina's came from `docs/design/MINA_KIT.md`, and frame counts match the old clips (boot_shot and kick were the wrong way round at first; fixed). About 100 takes match their old frame counts within a few frames. These do not match, and may differ from what was there:
  - Isaac's conjure (Praying, kneel to stand), resurrect (Praying, kneeling), spell1h and spell2h (Standing 1H/2H Cast Spell 01). A search of Mixamo by clip length found no take that fits.
  - Volgore's idle (Mutant Idle), hit (Hit To Body), lash (Standing Melee Attack Horizontal), gore (Mutant Swiping) and veins (Stabbing). His clip windows in `actors/volgore.py` were tuned on the old takes, so they may now cut a move early or late.
- Not retargeted, because no actor plays them: Mina_idle (her idle is hand-keyed) and Volgore_run (Mutant Run replaced it).
- Pillar 4 (Clarity: animation reads as Mixamo made it). Trade-off: guessed takes may read differently from the ones the human approved. This is reversible: swap the FBX and run `mixamo.py`.
