# Wade — The Boxer: design dossier v0.1

Dec 18, 2026 · Noah Denier

## Status

Wade’s fantasy, core systems, twelve-button layout and every design question from the first draft are settled as of Dec 19; the numbers and the build paths are still proposals. Noah’s Dec 23 design (procs, finishers off the combos, seven corner combos) is in “Procs, finishers and corner combos” below; every number in it is marked first pass, not Noah’s. This is enough to build a first playable sandbox and the tutorial’s teaching order, not a balanced release kit.

He is on the roster since Dec 26: pickable on hero select. An empty Striker seat is still a CPU Mina (DECISIONS.md).

- **DECIDED:** Noah set it in the session, in his words or by his pick.
- **PROPOSED:** a default suggested to make testing possible. Build it as data or config and flag it for review.
- **OPEN:** needs Noah’s call.
- **REJECTED:** considered and dropped.

**Dec 24 damage pass:** Noah asked for Wade’s damage to come close to Mina’s. Every damage number raised for that is listed in “Damage pass against Mina” below and marked *(first pass, Dec 24)*; the values are not Noah’s.

All numbers are first-pass prototype values, not balance. The current prototype kit in the repo (Simple Punches, Uppercuts, Slip, Roll) is raw material that this dossier replaces.

## Character brief

- **Name:** Wade, the Old Head.
- **Role:** Striker. Melee, short range, sustained single-target damage with pack cleave from hooks.
- **Primary fantasy (DECIDED):** the Boxer, the whole archetype. Wade is the only Boxer on the roster, so his kit covers every element of boxing rather than one style.
- **Player promise:** “I’m playing the Boxer, so I should be able to work behind my jab, throw real combinations, go to the body, slip and counter, sit in my corner between rounds, and get up off the canvas when they think I’m done.”
- **Core tension (DECIDED):** where the momentum is swinging. He moves between the back foot, biding his time, and pressing when momentum swings his way, instead of exhausting himself on constant offense.
- **Demeanor (DECIDED):** less flashy than Nolan, by the book and simple, no unnecessary flair.
- **Story role:** the game’s main character and the tutorial hero. The game opens in a “fear of the unknown” tone after the crash; Wade is the player’s first body in the world, and his kit teaches Striker basics while still having depth.
- **Look (from ART\_DIRECTION.md):** a veteran boxer with a tight white crop, a full dark beard, black tiger stripes from the left shoulder to the wrist, white forearm wraps, a brown belt over baggy khakis and bandaged shins. Peek-a-boo guard: gloves at the cheeks, elbows tucked, chin down, slight forward crouch.
- **Signature moments (DECIDED):** sitting on his stool between rounds with the bucket, and beating the count to get up off the canvas, Rocky style.
- **Anti-fantasy (PROPOSED):** no kicks (Nolan’s), no throws or grapples (El Presidente’s), no weapons, no magic, no flashy flourishes.
- **Distinct from the other Strikers:** Mina is a ranged marksman with a C4 ball, Heat and a timing ring. Judas is timed blade draws and delayed damage. Wade is close-range punching, a stamina economy and a momentum tug-of-war. Volgore owns “stronger when hurt”, so Wade’s momentum never reads missing health.

## Core systems

Wade runs on one rhythm: a round starts fresh, he fades as it runs long, and going to the corner ends it and resets him. Gas, fatigue and momentum all hang on that round clock.

He can sit any time, but sitting early wastes a fresh round, and sitting late means he fought tired.

### Rounds (DECIDED)

- A round runs from one corner to the next. There is no separate timer bell.
- Going to the corner ends the round: the bell rings when he sits, and the HUD shows the next round number.
- **PROPOSED:** the round clock only counts time in combat, so walking between pulls does not tire him.

### Gas (PROPOSED)

- A stamina bar that punches spend. Footwork, Slip and Guard cost little or nothing.
- Prototype values: 100 max, 12 back a second while fresh.
- Constant swinging empties it, so a smart Wade waits for momentum instead of mashing.

### Fatigue (DECIDED: both effects)

- A long round tires him two ways: his gas comes back slower and his punches lose snap, and his chin weakens so he takes more damage.
- **PROPOSED values:** no fatigue for the first 30 s of combat time in a round, then it ramps to full by 90 s. At full: gas regen −50%, punch damage −20%, punch speed −15%, damage taken +20%.

### Momentum (DECIDED: swings both ways)

- A tug-of-war bar from the back foot to on top. It starts at the middle after each corner.
- **On top:** his power shots open up (F becomes available, see below).
- **On the back foot:** his guard and counters get stronger, and a clean counter swings it hard back his way.
- **What moves it (DECIDED):** landed punches and combos pull it his way; hits taken push it back; it also drifts toward the back foot as he tires in a long round.
- **PROPOSED values:** range −100 to +100. On top at +40 or more, back foot at −40 or less. Landed punch +2, cross +4, called combo landed +12, counter +25; hit taken −5 per 5% of max health; drift −1 a second once fatigue starts, rising to −3 at full fatigue.

### The corner (DECIDED)

- **Go to the Corner** can be used any time. Players usually use it between pulls, and can try it during a boss fight. Long boss fights get no special rule: picking a lull to sit is part of the skill (DECIDED).
- He flips out a stool and a bucket of water, pats his head, and gets back out there.
- Finishing it gives a burst of temporary speed, to catch up to the party or dodge out of something.
- Sitting ends the round, refills gas and clears fatigue, and resets momentum to even (DECIDED).
- Sitting works like a WoW channel (DECIDED): each hit knocks the meter back and he loses ticks of the refill. A hit never knocks him off the stool.
- **PROPOSED:** a 4 s channel in 8 ticks, and a 15 s cooldown to stop stool spam.

### Corner advice (DECIDED: pick one of three)

- Each time he sits, the corner offers three calls and he takes one for the next round.
- A call names a combo and a lean, for example “1-1-2, keep your hands up”, “work the body” or “go for the knockout”.
- **DECIDED tension:** following the called combo pays off, but each punch also has its own job, so the player keeps choosing between the call and what the fight needs.
- **PROPOSED:** landing the called combo gives +12 momentum and +25% damage on its last punch. The lean is a small bonus for the round, such as cheaper body shots or a stronger guard.
- **DECIDED (Noah, Dec 23):** the corner offers the seven corner combos below, each with its own reward on its last punch. See “Procs, finishers and corner combos”.

### Called combos (DECIDED: numbered punches on keys)

- Q is the 1 (jab), W the 2 (cross), E the 3 (hook). Shift on a punch key throws the same punch to the body.
- Real boxing combos pay off: 1-2, 1-2-3, 1-1-2, 2-3-2, and body-then-head. Mashing one key does not.
- **DECIDED (Noah, Dec 23):** Liver Shot and Power Shot are finishers, not part of any combo.
- **DECIDED (Noah, Dec 27):** a combo has no timer. Press the punches in order and it pays, however long he takes. It used to need each punch within 1.2 s of the last; Noah: "I don't think we need to be too tough on it." It ends when it completes or when he goes to the corner.
- **DECIDED (Noah, Dec 27):** a combo counts only the abilities he presses. The Pawing Jab neither counts nor breaks one: 1, 2, auto, 3 is a 1-2-3. A wrong order (1-1-2 or 1-2-1 on a 1-2-3 call) does not complete it.
- **Built as (Dec 27, a call made here, for review):** the auto no longer locks his keys for 80 ms, and a key pressed up to 0.6 s early is kept and thrown as soon as it can be; the newest press wins. The auto's hit no longer freezes him either. Before this, each landed punch's hitstop stretched his 0.6 s GCD to 0.8 to 0.9 s, the autos' hitstop stretched it further, and any key pressed meanwhile was dropped. A dropped key takes a punch out of the order, so this still matters without a timer.

### Worn Down (PROPOSED)

- Body shots stack Worn Down on an enemy: up to 5 stacks, 8 s, refreshed by each body shot.
- Each stack makes Wade’s head shots deal +4% to that enemy, so body work early makes them fold later.
- The liver shot (Shift-E) cashes in all stacks for a burst. Since Dec 23 it is a finisher: pressed on a proc, for max damage, or before stacks go to waste.

## Procs, finishers and corner combos (Noah, Dec 23)

Noah’s Dec 23 design. The structure is DECIDED. **Every number in this section is a first pass, not Noah’s**, marked “(first pass)” where it appears; build them as config (`include/config/WadeConfig.h`).

### Finishers off the combos (DECIDED)

- Liver Shot (Shift-E) and Power Shot (F) are no longer part of any combo.
- They are pressed only: on a proc, to cash in for max damage, or to avoid overcapping (momentum near the top, Worn Down stacks about to expire or piling up).
- **Built as:** a finisher neither extends, breaks nor completes a combination: 1-1, Liver Shot, 2 still lands 1-1-2. A finisher still uses up a loaded counter and still moves momentum as a landed punch does.

### Procs (DECIDED; the chances are first pass, not Noah’s)

A proc rolls when the punch lands. The Hook and the Pawing Jab have none.

| Punch | Chance (first pass, not Noah’s) | What it does |
| --- | --- | --- |
| Jab (Q) | 15% | Resets Power Shot’s cooldown, and the next Power Shot deals 20% (first pass) more damage |
| Cross (W) | 20% | The next Power Shot is free: no momentum spent |
| Body Jab (Shift-Q) | 15% | Resets Liver Shot’s cooldown, and the next Liver Shot counts each stack 20% (first pass) harder |
| Body Cross (Shift-W) | 20% | The next Liver Shot leaves half its stacks behind |

**Built as (calls made here, for review):**

- A proc waits until its finisher is thrown; a second proc of the same kind while one waits does nothing more (no stacking). Procs are not cleared by the corner.
- The free Power Shot can be thrown off the top: the momentum gate is the cost, and a shot that spends no momentum has nothing to pay. It still costs its gas.
- Liver Shot shares the Hook’s cooldown, so the Body Jab proc resets both.
- “Each stack 20% harder”: 75 a stack becomes 90 a stack *(first pass, Dec 24)*.
- “Half its stacks behind”: half rounded down (5 leaves 2, 3 leaves 1, 1 leaves none); the stacks left keep their timer.
- A proc shows as a ring on Wade (a light for the jab and body jab, a flame for the crosses). The arcs round him and the action bar show it too (“What he tracks, around him”).

### Corner combos (DECIDED; the numbers are first pass, not Noah’s)

Keys: 1 = Jab (Q), 2 = Cross (W), 3 = Hook (E), 1B = Body Jab (Shift-Q), 2B = Body Cross (Shift-W), 1H = head Jab. The reward lands on completing the combo, on its last punch.

| Combo | Reward on the last punch (numbers first pass, not Noah’s) |
| --- | --- |
| 1-1-2 | The final Cross grants a stack of a head buff: +3% to the Jab and Cross proc chances, up to 5 stacks. Stacks last until Go to the Corner. |
| 1-2-3 | The final Hook hits 50% harder *(first pass, Dec 24; was 20%)* and up to 10 targets instead of 5. |
| 2-3-2 | The final Cross adds 3% of the target’s max health (capped at 390) plus 8% of its missing health (capped at 650) *(caps first pass, Dec 24; were 90 and 150)*. An execute and priority-target tool. |
| 1H-1B-1H | Grants both a head buff stack (as 1-1-2) and a body buff stack (as 1-1B-2B). Proc fishing for both, light on gas, less damage. |
| 1B-2B | The final Body Cross applies two extra Worn Down stacks. |
| 1-1B-2B | The final Body Cross grants a stack of a body buff: +3% to the Body Jab and Body Cross proc chances, up to 5 stacks, lasting until Go to the Corner. |
| 2-1B-2 | Takes 3 seconds off Slip’s and Guard’s cooldowns. |

**Built as (calls made here, for review):**

- Only the combo taken at the corner pays its reward, as before; the old calls “work the body” (with the liver shot), “body, body, then the hook” and “1-2, then move” are gone with their leans.
- The three combos that were calls before keep their old leans unchanged: 1-1-2 keep your hands up (Guard blocks more), 1-2-3 cheap jabs, 2-3-2 a harder Power Shot.
- The general call reward stays on top of each combo’s own: +12 momentum and the last punch 25% harder. The 2-3-2 execute is added after that, not multiplied by it.
- Buff stacks clear when he sits on the stool. At 5 stacks a combo adds no more.
- The 2-3-2 execute works on bosses too, up to its caps: 1,040 at most, about two and a half Power Shots. The CPU has not taken 2-3-2 in the sims, so these caps are untested.
- “Real combinations” that are not the call (+6 momentum) no longer include the liver shot.

### Corner offer (DECIDED; the weights are first pass, not Noah’s)

- Each sit draws three of the seven combos, no two alike, loosely random: each starts at weight 1 (first pass).
- 1-1-2, 1H-1B-1H and 1-1B-2B are one family. Once one of them is drawn, the other two get a quarter of their usual weight for the rest of that offer.
- The rest are plain random.

### What he tracks, around him (Noah, Dec 27)

Noah asked, after playing him, for the combo, the Power Shot and Worn Down to be readable around the character, without looking down at the bars. That is his; the layout is a first pass, for review. Only the player who is Wade sees it.

- **Under his feet, the combination.** With a corner call: its punches as keys, filled as each lands, the next one outlined, and a white frame when the call completes. Before the first corner there is no call, so it shows the last three punches landed. It shows no countdown: Noah wants no timer on the combo (Dec 27). His gas is below that once he has spent some.
- **On his left, the Power Shot.** A gold arc fills with momentum toward +40. It lights, with its key, only when F would go off now (momentum or a free proc, gas and cooldown). A second arc beats outside it while a proc waits.
- **On his right, the Liver Shot.** The same in violet-pink, filling with the target's Worn Down. Lit at five stacks, or on a proc with at least one stack.
- **Over each enemy, Worn Down:** five pips, blinking in the last 2 s, shown even with nameplates off, and under the target frame.
- Gold is the head and the Power Shot; violet-pink is the body, Worn Down and the Liver Shot.
- Tiredness and the back foot are not in it: Noah is fine with those being learned.

### The CPU pilot (DECIDED)

- It takes the called combo as filler.
- It fires finishers only by the rules above, and logs the rule that fired each press, as the other heroes’ presses do. The finisher rules (thresholds first pass, not Noah’s):
  - **proc:** a proc is waiting for that finisher.
  - **max damage:** Power Shot with a slip counter loaded (×1.75); Liver Shot at 5 stacks.
  - **overcap, momentum:** Power Shot at +90 momentum or more.
  - **overcap, stacks expiring:** Liver Shot with under 1.5 s left on the stacks.
  - **overcap, stacks piling up:** Liver Shot when the next body shot of the call would push the stacks past 5.
- **Built as (calls made here, for review):** in the middle of a combination only the two stack-overcap rules may fire; the rest wait for the combination to finish. When several rules hold at once, the overcap rules for stacks win over the proc. On the stool the pilot ranks the offer: 1-2-3, then 1-1-2, then 1H-1B-1H; 1-1B-2B and 1B-2B rise against tough targets; it takes 2-3-2 and 2-1B-2 only when nothing else is offered. That ranking was set while the Cross had a cooldown and the two could not finish; it is unchanged since the cooldown went (see below) and is up for review.

### Two crosses in three punches (DECIDED: the Cross has no cooldown)

2-3-2 and 2-1B-2 throw the Cross twice in three punches. With its old 2 s cooldown the second Cross was still cooling when the combo's 1.2 s timer ran out, so only a Footwork step could land them. That timer is gone too (Dec 27).

- **DECIDED (Noah, Dec 23):** the Cross (W) has no cooldown. It stays on the GCD and keeps its 15 gas, so the GCD and gas are what pace it. No other number changed.
- **Built as (a call made here, for review):** the Body Cross (Shift-W) keeps its own 2 s cooldown, and the two no longer share one: a Cross does not reset the Body Cross's cooldown, and a Body Cross does not put the Cross on cooldown.
- The sim counts how often each combo is offered, taken and completed.

## Damage pass against Mina (Dec 24, first pass)

Noah: “make Wade deal similar DPS/damage to Mina”. The goal is DECIDED; **every value below is a first pass, not Noah’s**. Only damage moved: gas, cooldowns, proc chances, momentum and reach are unchanged.

| Number | Was | Now (first pass) |
| --- | --- | --- |
| Pawing Jab | 8 | 20 |
| Jab | 14 | 60 |
| Cross | 30 | 185 |
| Hook, each enemy | 22 | 175 |
| Body Jab | 10 | 45 |
| Body Cross | 22 | 110 |
| Liver Shot | 25 + 15 a stack | 125 + 75 a stack |
| Power Shot | 90 | 430 |
| 1-2-3’s final Hook | 20% harder | 50% harder |
| 2-3-2’s caps (max health, missing health) | 90, 150 | 390, 650 |
| Guard’s release | 30 + 60% soaked, up to 120 | 130 + 260% soaked, up to 520 |

**Why these shapes:**

- **The Hook rose most (about 8 times)**, because it is his only regular answer to a pack. The other punches rose 4 to 6 times.
- **The Cross stays above the Hook on one target** (185 against 175), so it is still his biggest regular single-target punch.
- **The Pawing Jab rose least (2.5 times)**, so his damage comes from buttons he presses.
- **Guard and 2-3-2 rose about as much as the Power Shot** so they keep their worth. The CPU almost never uses Guard and has not taken 2-3-2, so the sims do not test them.

**What it did** (instance sim, seeds 1 to 8, Volgore, Isaac and Zephyr with each):

| Per run | Mina | Wade before | Wade after |
| --- | --- | --- | --- |
| Total damage | 206,941 | 71,026 | 198,967 |
| Damage a second, trash | 342 | 58 | 250 |
| Damage a second, boss fights | 111 | 57 | 231 |

## Twelve-button overview

Punches live on Q, W and E, their Shift versions go to the body, and the rest of the board covers footwork, defense, the power shot, the corner and the ultimate. Noah accepted this layout on Dec 18; rows marked “Layout accepted” have their slot and job agreed but their details still proposed.

| Key | Name | What it does | Status |
| --- | --- | --- | --- |
| Passive | Beat the Count | A lethal hit knocks him down instead. The ref counts to 9, nearby allies speed it up, and he gets back up. Long cooldown. | Decided |
| Auto | Pawing Jab | A light jab that costs no gas, so a tired Wade can still keep them honest. | Layout accepted |
| Q | Jab (1) | Cheap, fast, longest reach, low damage. Grants a Footwork charge. | Decided |
| W | Cross (2) | Costs more gas, his biggest single-target hit, pulls momentum the most. | Decided |
| E | Hook (3) | Costs the most gas, short cooldown, hits its target and cleaves the pack around it. Alternates hands. | Decided |
| Shift-Q | Body Jab | Cheap. One stack of Worn Down. | Decided |
| Shift-W | Body Cross | Two stacks of Worn Down and a slow, because their legs go. | Decided |
| Shift-E | Liver Shot | A finisher: cashes in all Worn Down stacks for a burst. The enemy doubles over and slows, not a stun. Not part of any combo (Dec 23). | Decided |
| D | Footwork | A short step in, out or around. Two charges. | Layout accepted |
| Shift-D | Slip | Head movement. If he slips a hit, his next punch is a counter that swings momentum hard. | Layout accepted |
| F | Power Shot | A finisher: the uppercut. Only while on top: spends momentum for a big hit. Not part of any combo (Dec 23). | Layout accepted |
| Shift-F | Go to the Corner | Stool, bucket, bell. Refills gas, clears fatigue, ends the round, speed burst after. | Decided |
| R | The Final Round | Ultimate. For 12 s his cooldowns and his GCD are halved: the rotation he has mastered, twice as fast. Spent after. | Decided (Dec 24) |
| Shift-R | Guard | Hold to shell up, rope-a-dope style. Damage he soaks charges a counter, and letting go unloads it. Up close, it’s a clinch. | Layout accepted |

R as the ultimate follows the game’s convention. Shift-F for the corner keeps the frequent F free for the power shot; the corner is mostly used between pulls.

## Ability specs and prototype values

Every number here is PROPOSED, a first pass sized against the current prototype (a 15-damage punch, a 70-damage haymaker). Build them as config.

### Global cooldown

- **DECIDED (Noah, Dec 22):** every pressed ability is on the global cooldown, the same 0.6 s the other twelve-slot heroes use (`Arena::GLOBAL_COOLDOWN_MS`): Q W E, Shift-Q W E, D, Shift-D, F, Shift-F, R and Shift-R. Two pressed abilities can never go off inside one GCD.
- **DECIDED (Dec 29), replaces the flat 0.6 s for punches:** the feel of the motion sets how long a punch lasts, and the GCD on the bar shows exactly that. Built as (first pass, for review): Jab 0.35 s, Cross 0.4 s, Hook 0.5 s, Body Jab and Body Cross 0.4 s, Liver Shot 0.5 s, Power Shot 0.64 s; half that in The Final Round. A landed hit's freeze comes on top and holds both. His other abilities keep 0.6 s.
- The Pawing Jab is off it: it is his auto-attack. Since Dec 29 it waits for a pressed punch to finish its motion, so it never cuts one off.
- The per-punch cooldowns below still apply on top.
- On the stool, Q W E take one of the corner's calls; that is a choice, not a punch, and still goes whatever the cooldowns.

### Punches

The Damage column is *(first pass, Dec 24)*; the old values are in “Damage pass against Mina”.

| Key | Punch | Damage | Gas | Cooldown | Reach and shape | Extra |
| --- | --- | --- | --- | --- | --- | --- |
| Auto | Pawing Jab | 20 | 0 | 0.8 s swing | 90, one target | Fills gaps; never counts toward a called combo |
| Q | Jab | 60 | 8 | none (0.35 s lockout) | 110, one target | +1 Footwork charge, up to 2 |
| W | Cross | 185 | 15 | none (GCD only; Noah, Dec 23) | 95, one target | +4 momentum on hit |
| E | Hook | 175 each | 20 | 1.5 s | 90, its target, then a 140° arc toward it and everyone within 90 of it, up to 5 in all | Alternates lead and rear hand |
| Shift-Q | Body Jab | 45 | 8 | none | 100, one target | +1 Worn Down |
| Shift-W | Body Cross | 110 | 15 | 2 s | 95, one target | +2 Worn Down, 30% slow for 2 s |
| Shift-E | Liver Shot | 125 + 75 a stack | 22 | 1.5 s | 90, one target | Spends all Worn Down; 40% slow for 2 s |

- **PROPOSED:** a head punch and its body version share one cooldown, so Q or Shift-Q, and E or Shift-E, is a choice, not a double. The Cross is the exception: it has no cooldown (Noah, Dec 23), and the Body Cross keeps its own 2 s.
- Fatigue scales punch damage and speed as Core systems says.
- **DECIDED (Noah, Dec 27): every punch is targeted.** Jab, Cross, Hook, both body punches, Liver Shot and Power Shot cannot be used without a target, and they hit that target. Footwork, Slip, Guard, Go to the Corner and The Final Round need none. A press with nobody to hit costs nothing and breaks no combo, so the old whiff (gas and −3 momentum) is gone.
- **Built as (calls made here, for review):** the target is the enemy under the cursor, else the selected one. A selected enemy out of reach is not swapped for another: the punch is refused. With nobody selected it is the enemy nearest the cursor (within 150), else the last one he punched. He turns to face it.
- **The Liver Shot lands in two beats (DECIDED, Dec 29).** The fist does 125. Then both stop while the Worn Down marks fly into his fist one by one (140 ms plus 70 ms a mark), and he drives them in for 75 each. If the fist kills, or he goes down during the stop, there is no second beat.
- **The blast hits behind the target (DECIDED, Dec 29).** Driving the marks in bursts out of its back: up to 5 enemies in a 60° cone behind it take half the marks' damage. The cone reaches 95 plus 18 a mark (185 at five). It comes even if a crewmate kills the target while the marks load, and it never wakes a pack nobody has pulled.
- The Hook hits its target, then cleaves the enemies in front of him and everyone packed around the target (within 90, Dec 29), the ones nearest the target first. Up to 5 in all, 10 on the 1-2-3.
- Guard's release is still a cone in front of him.

### Footwork (D)

- A 120-unit step toward the cursor in 0.15 s. Two charges, 6 s each to come back, 3 gas.
- Usable during Guard to reposition the shell.

### Slip (Shift-D)

- **A slipped blow stops the moment (DECIDED, Dec 29).** He and whoever swung freeze for 300 ms while the miss is shown. Nothing can hit him during the stop, and the counter's 1.5 s starts after it.
- A 0.4 s head-movement window, 0.6 s while on the back foot. No gas, 8 s cooldown.
- If an attack would hit him in the window, he takes no damage and the cooldown resets.
- His next punch within 1.5 s, on its target like any other, is a Counter: ×1.75 damage and +25 momentum.
- Replaces the prototype’s automatic haymaker: the counter is the player’s own punch, so the player chooses jab, cross or hook.

### Power Shot (F)

- Usable only while on top (momentum +40 or more). Spends 40 momentum.
- Targeted: it lands on the enemy it was thrown at, unless that one dies in the wind-up.
- The target pops off its feet on screen only (Dec 29); it is not knocked up and keeps acting.
- A 0.25 s wind-up uppercut: 430 damage *(first pass, Dec 24; was 90)*, 90 reach, a short knockback. 25 gas, 6 s cooldown.
- Dec 23: a finisher. The Jab’s proc resets its cooldown and adds 20% (first pass, not Noah’s) to the next one; the Cross’s proc makes the next one free, usable off the top.

### Go to the Corner (Shift-F)

- A 4 s channel in 8 ticks of 0.5 s: stool, bucket, a pat on the head. He can’t move or punch while sitting.
- Each tick gives back an eighth of his gas and clears an eighth of his fatigue.
- Pushback, like a WoW channel (DECIDED): each hit costs him the next tick, so the channel ends sooner with less refilled. A hit never knocks him off the stool.
- When the channel ends, however many ticks landed: momentum to even, the round number goes up, and the corner offers three calls for the next round.
- Then the bell: +40% move speed for 2.5 s.
- 15 s cooldown.

### Guard (Shift-R)

- Hold to shell up for up to 3 s. Takes 60% less damage from the front (75% on the back foot). Moves at half speed, can’t punch.
- Damage soaked is stored. Letting go throws a counter haymaker in a 60° cone: 130 + 260% of the stored damage, capped at 520 *(first pass, Dec 24; was 30 + 60%, capped at 120)*.
- Costs 5 gas a second held. 10 s cooldown, starting when he lets go.
- **The clinch (DECIDED: folded into Guard):** guarding right up against one enemy ties them up. Neither of them attacks while he holds, and he gets gas back instead of spending it. PROPOSED: within 60 units, +15 gas a second, and bosses can’t be clinched.

### The Final Round (R, ultimate)

- **DECIDED (Noah, Dec 24):** 12 s. Every regular ability's cooldown is halved, and so is his global cooldown (then 0.6 s to 0.3 s; since Dec 29, half of each punch's own length). The same rotation, twice as fast: in his words, "take their rotation they have mastered and 2x it".
- Nothing else. Fatigue still builds, momentum still moves, gas costs are full and called combos end in no free Power Shot. Noah: "I don't think he needs those effects with the new design"; the intent is to "force him to actually fatigue and spend the momentum down".
- Halved: any cooldown that starts inside the window, on Q W E, Shift-Q W E, Shift-D, F, Shift-F and Shift-R. Not halved: R's own 100 s, the Pawing Jab's swing, and Footwork's charges, which recharge as before.
- **DECIDED (Dec 29):** his moves really run at double speed, the freeze on each hit included. The exceptions are the cash-ins, Liver Shot and Power Shot: fast hands, then a dead stop on contact (first pass: Liver Shot 300 ms on top of its usual stop, Power Shot 500 ms), a little longer than normal overall.
- When it ends he is spent (DECIDED): full fatigue until he next goes to the corner. That makes the corner the natural follow-up.
- 100 s cooldown.

### Beat the Count (passive, DECIDED: long cooldown only)

- A lethal hit knocks him down instead of killing him. He can’t act, and enemies ignore him.
- The ref counts from 1 to 9 over his head, about 9 s. Each ally within 250 units makes the count 50% faster, so the crew can shout him up.
- He rises with 40% health, full gas and momentum fully on top, untouchable for 1.5 s.
- 180 s cooldown, and the corner does not shorten it.
- If the whole party goes down during the count, he stays down.

### Knockout flourish (passive, DECIDED)

- His swagger is quiet and earned, to fit a by-the-book veteran. A knockout earns a nod and a glove tap, plus a little momentum. No button.
- **PROPOSED:** +8 momentum per kill; the nod plays only when he isn’t mid-punch, so it never costs him time.

## A round in play, and the tutorial order

### A representative 15 seconds (PROPOSED values)

The corner’s call for this round is “1-1-2, keep your hands up”. Wade starts fresh, with full gas and momentum in the middle.

1. **0 to 2 s:** jab, jab, cross on the lead enemy. The called 1-1-2 lands: +12 momentum and a harder cross. The two jabs also bank two Footwork charges. Gas 100 to 69.
2. **2 to 4 s:** the pack bunches on the tank. A hook clips three of them. He steps behind the elite and throws a body jab and a body cross: 3 Worn Down stacks and a slow.
3. **4 to 6 s:** momentum crosses +40, so he’s on top. Power Shot on the elite for 430, spending 40 momentum.
4. **6 to 8 s:** gas is low. He paws with the free auto while it recovers. The elite winds up on him; he slips it, and his next cross is a counter at ×1.75 for +25 momentum.
5. **8 to 10 s:** liver shot cashes in the 3 stacks for 350 and folds the elite.
6. **10 to 15 s:** the pack is down. While the tank sets up the next pull, he sits on the stool for 4 s, picks “work the body” for round 2, hears the bell, and the speed burst catches him up.

Every press had a reason: the jabs bought footwork and the call, the hook answered the pack, the body work set up the liver shot, the slip turned defense into momentum, and the corner reset the clock before fatigue began at 30 s.

### Tutorial teaching order (PROPOSED)

The tutorial is a streamlined first dungeon after the crash. Each beat adds one idea:

1. **The jab and the 1-2** on the first grunt at the crash site.
2. **Footwork**, earned by jabbing.
3. **The hook** on the first small pack.
4. **Body shots and the liver shot** on a tougher enemy that shrugs off head shots.
5. **Momentum and the Power Shot** once the bar first swings on top.
6. **Slip and the counter** against one slow, clearly telegraphed swing.
7. **Go to the Corner** after the first real pull: the stool and bucket moment, and the first pick of three calls.
8. **Guard** against a barrage he can’t slip.
9. **Beat the Count** as a scripted beat: the tutorial boss drops him, the crew shouts him up, and he rises. It is the game’s first story moment, the main character refusing to stay down in the face of the unknown.
10. **The Final Round** unlocks for the end of that boss fight.

## Party play, pillars and builds

### Party synergy (PROPOSED)

- **Nolan, a Playmaker (DECIDED):** Wade’s partner. Nolan sets up, Wade cashes in: his Poise breaks are Wade’s knockdown windows. The repo’s prototype has Nolan as a Striker, which changes with his own kit.
- **Any Playmaker (PROPOSED):** Wade’s punches on a Poise-broken enemy give double momentum, so the Playmaker’s setup feeds his Power Shot.
- **Defender:** a held pack lets him land called combos, and the tank’s pull pacing is what gives him corner time. “Give the champ a breather” becomes a group conversation.
- **Winger and everyone:** standing near Wade while he’s down speeds up the count, so the crew gets to be part of the Rocky moment.

### Pillars check

- **Strategic Crunch:** when to sit, when to spend momentum, and whether to throw the corner’s call or the punch the fight needs. Two good players will time rounds differently.
- **Comradery in Competition:** allies shout him up and set up his knockdown windows. **Risk:** a Wade who sits too often slows the group; watch pull pace in playtests.
- **Creative Builds:** the pick of three calls is a small build choice every round, and the four boxing styles below give run-long directions.
- **Clarity:** the momentum bar, round number, count over his head and the bell give clear cues. **Risk:** gas, fatigue, momentum and calls are a lot for a first-time player, so the tutorial adds them one at a time.

### Build directions (PROPOSED): the four boxing styles

The classic styles become his upgrade paths, so a run can shape him into any of them.

- **Out-boxer:** the jab grants 2 Footwork charges, steps leave a small hit on enemies passed, and the jab’s reach grows.
- **Swarmer:** Worn Down holds up to 8 stacks, and the liver shot spreads half its stacks to nearby enemies.
- **Counterpuncher:** a longer Slip window, counters refund gas, and Guard’s release scales harder.
- **Slugger:** Power Shot opens at +20 momentum, and a Power Shot kill swings momentum fully on top.

**Horizontal options (PROPOSED):** “Cut man”, where allies near his stool heal a little while he sits, covers some healing after the Winger falls. A “ref’s break” upgrade could make Guard’s release a lockout interrupt after the Playmaker falls.

**Late-run power (OPEN):** “championship rounds”, where later rounds bring more fatigue but more heart.

## Open questions, decision log and tests

### Open questions

- [ ] Championship rounds for late-run power.
- [ ] The details of each build direction.
- [ ] Every prototype number in this dossier, after the first playtest.

### Decision log (Dec 18, 2026)

| When (ET) | Decision | Status |
| --- | --- | --- |
| Dec 24 | Wade’s damage per run should come close to Mina’s, strongest on single and priority targets, with the Hook and pack combos for crowds; the values are first pass, not Noah’s | DECIDED |
| Dec 24 | The Final Round is now halved cooldowns and GCD for 12 s; no fatigue stop, no momentum hold, no free Power Shots, no gas discount | DECIDED |
| Dec 23 | Liver Shot and Power Shot are finishers, off every combo; pressed on a proc, for max damage, or against overcapping | DECIDED |
| Dec 23 | Procs on Jab, Cross, Body Jab and Body Cross (none on Hook); chances first pass, not Noah’s | DECIDED |
| Dec 23 | Seven corner combos (1-1-2, 1-2-3, 2-3-2, 1H-1B-1H, 1B-2B, 1-1B-2B, 2-1B-2), each with its reward on its last punch; numbers first pass, not Noah’s | DECIDED |
| Dec 23 | The corner offers three, loosely random; the 1-1-2 family is damped to a quarter once one is drawn | DECIDED |
| Dec 23 | The Cross (W) has no cooldown, so 2-3-2 and 2-1B-2 can finish; it stays on the GCD and keeps its gas cost | DECIDED |
| Dec 19, 10:03 AM | Nolan, Wade’s partner, is a Playmaker | DECIDED |
| Dec 19, 10:02 AM | No special rule for long boss fights | DECIDED |
| Dec 18, 11:36 PM | The Final Round leaves him fully tired until the corner | DECIDED |
| Dec 18, 10:35 PM | Sitting works like a WoW channel: hits cost ticks, never knock him off | DECIDED |
| Dec 18, 9:56 PM | The corner resets momentum to even | DECIDED |
| Dec 18, 9:56 PM | Swagger is a quiet knockout flourish | DECIDED |
| Dec 18, 9:40 PM | The clinch folds into Guard | DECIDED |
| Dec 18, 6:13 PM | Beat the Count re-arms on a long cooldown only; the corner doesn’t touch it | DECIDED |
| Dec 18, 6:13 PM | Beat the Count re-arms in the corner | REJECTED |
| Dec 18, 6:12 PM | Corner advice: pick one of three calls each time he sits | DECIDED |
| Dec 18, 6:11 PM | Punch jobs: jab, cross, hook, body jab, body cross, liver shot as specified | DECIDED |
| Dec 18, 6:09 PM | Layout tracks; build tension between the corner’s call and each punch’s own job | DECIDED |
| Dec 18, 6:05 PM | Shift on a punch key throws the same punch to the body | DECIDED |
| Dec 18, 6:04 PM | Numbered punches on keys | DECIDED |
| Dec 18, 6:03 PM | Momentum also drifts toward the back foot as he tires | DECIDED |
| Dec 18, 6:02 PM | Momentum swings both ways | DECIDED |
| Dec 18, 6:01 PM | A long round slows his gas and punches and weakens his chin | DECIDED |
| Dec 18, 6:00 PM | Going to the corner ends the round | DECIDED |
| Dec 18, 6:00 PM | A timer bell that ends rounds on its own | REJECTED |
| Dec 18, 5:58 PM | Go to the Corner usable any time; speed burst on finishing | DECIDED |
| Dec 18, 5:54 PM | Rounds and the corner, and getting up off the canvas, are core; momentum tension is the core fantasy; by the book, no flair | DECIDED |
| Dec 18, 5:44 PM | The Boxer, whole archetype, as his only fantasy | DECIDED |
| Dec 18, 5:44 PM | Narrow fantasies (counterpuncher, pressure fighter, first into the dark) | REJECTED |

### Test cases

- A fresh player clears the tutorial’s first pull using only jab, cross and hook, and can say what the 1-2 did.
- Mashing one punch key empties gas faster than throwing the corner’s call, and lands less damage.
- With a good tank and no hits taken, momentum still drifts to the back foot by about 60 s into a round.
- Sitting between pulls never makes Wade lag behind a normal pull pace; time it with a real tank.
- Sitting mid-boss is a real gamble: each hit visibly costs a tick, and players can read from the meter how much refill they lost.
- Beat the Count: a lethal hit gives a count of about 9 s alone and about 6 s with one ally near; the knockdown can’t fire twice inside 180 s.
- Slip a projectile, a melee swing and a ground telegraph: each counts as a slip or not, as the effect list says.
- Liver shot at 0, 3 and 5 stacks; Worn Down falls off after 8 s without a body shot.
- Each proc fires and is spent by its finisher; Hook never procs; a finisher never completes or breaks a combo.
- Each of the seven corner combos pays its own reward on its last punch, and only when it is the call.
- Over many offers, the 1-1-2 family rarely shows two of its three together.
- The Final Round’s end leaves him at full fatigue, and going to the corner right after clears it.
- Readability: in a four-player fight, teammates can tell when Wade is down and counting, and when he’s on top.
