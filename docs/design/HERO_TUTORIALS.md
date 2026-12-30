# Hero tutorials: rule by rule

Written by `./build/test_hero_tutorial --sheet`. Do not edit by hand.

Each hero's tutorial teaches every rule the balance sims play that hero by, so reading this sheet (or playing the lesson) is a check on the sims. The hero's own sim pilot was also dropped into each situation for up to 12 seconds:

- **Yes**: it pressed every button the situation teaches.
- **No**: it never pressed the ones listed, or it first spent something the lesson says to hold. That can be a gap in the pilot, or a scene that does not set off its rule (one staged fight is not a dungeon pull). Each needs a human's eye.

## Volgore

| Lesson | Situation, and the play | Rules it teaches | Sim pilot makes the play |
|---|---|---|---|
| The Rotation | A pack is on you. Chain Sweep always goes first: it costs nothing, builds Fury and keeps them all on you. *(Chain Sweep, Gore, Blood Price, Blood Price, Chain Sweep)* | Chain Sweep; Gore; Blood Price | Yes |
| When to Spend Fury | You have enough Fury for Reaver's Cleave, but you are healthy, and it hits harder the more you spend. Hold it. Keep building with Blood Price. *(Blood Price)* | *none of its own* | **No**: Blood Price |
|  | 90 Fury. Any more would be wasted. Cleave now, into as many of them as you can reach. *(Reaver's Cleave)* | Reaver's Cleave | Yes |
|  | Under half a bar, but you are below 35% health. Now Cleave is a heal: you get health for each enemy it catches. Do not wait for more Fury, and do not pay for a Blood Price. *(Reaver's Cleave)* | *none of its own* | Yes |
| Opening a Pull | Start every fight on your terms. Hook the first enemy, so the pack runs to you and not to your crew. *(Chain Hook, Chain Drag, Chain Sweep)* | Chain Hook (pull); Chain Drag (gather) | **No**: Chain Hook |
| Keeping Them Off Your Crew | One enemy got past you and is on Isaac. For a single one, use Chain Hook: it comes to you and has to fight you. *(Chain Hook)* | Chain Hook (peel) | Yes |
|  | More than one on Mina. A hook only fetches one of them. Chain Drag brings the whole group. *(Chain Drag)* | Chain Drag | Yes |
|  | Three on Mina, and Mina is going down. There is no time to collect them: Take the Pain, and their hits land on you. Only with more than half your own health. *(Take the Pain)* | Take the Pain | Yes |
|  | Two casters out of your swing, between casts. Howl Silences them for 4 sec. It will not stop a cast that has already begun, so do it early. Howl is also the answer to three or more loose enemies. *(Berserker's Howl)* | Berserker's Howl | Yes |
| Surviving Big Hits | A heavy blow, and you are healthy. Grit Your Teeth just before it lands: you take less, and what you prevent becomes Fury. Save your shield. *(Grit Your Teeth)* | Grit Your Teeth | Yes |
|  | The same blow, but you are already hurt. Scar Tissue grows as your health falls, so this is where it is worth most. *(Scar Tissue)* | Scar Tissue | Yes |
|  | No heavy blow this time, but you are below 25% and small hits will finish you. Use a Scar Tissue charge now. *(Scar Tissue)* | *none of its own* | Yes |
| Open the Veins | You are at full health with a pack on you. Start as always: Chain Sweep. *(Chain Sweep, Gore, Open the Veins, Chain Sweep, Gore)* | Open the Veins | Yes |
| Into the Red | You are nearly dead, but there are three enemies to hit. Go Into the Red: for 6 sec you are far stronger and your hits heal you. If you leave it ready, it also saves you from one killing blow. *(Into the Red, Chain Sweep, Reaver's Cleave, Blood Price)* | *none of its own* | **No**: Into the Red |

When each rule fires, highest first:

- Grit Your Teeth: `crush and ready7`
- Scar Tissue: `ready6 and ((crush and 0.6 > hp) || (0.25 > hp and !inRed))`
- Berserker's Howl: `(casters >= 1 || loose >= 3) and ready12`
- Chain Drag (gather): `outer >= 2 and ready5`
- Chain Drag: `loose >= 2 and ready5`
- Chain Hook (peel): `hookable >= 1 and ready11`
- Chain Hook (pull): `pulling and tUnengaged and tInHookReach and ready11`
- Take the Pain: `allyMobbed and hp > 0.5 and ready13`
- Open the Veins: `near >= 2 and hp > 0.7 and ready14`
- Chain Sweep: `near >= 1 and ready2`
- Reaver's Cleave: `ready3 and fury >= 40 and (inRed || 0.35 > hp || (fury >= 90 and !landHarmed))`
- Gore: `near >= 1 and ready10`
- Blood Price: `near >= 1 and ready1 and (inRed || hp > 0.3)`

## Zephyr

| Lesson | Situation, and the play | Rules it teaches | Sim pilot makes the play |
|---|---|---|---|
| Build, Then Hold Your Static | Your Static sets your damage. Build it with Rising Gale, standing still until each cast lands. *(Rising Gale, Rising Gale, Squall)* | gale and thunderbolt; let the cast land; tailwind upkeep | Yes |
|  | 4 Static again, but this time Tailwind has plenty left. A Squall now would throw away your Static for nothing. Hold it: at 4, Gale is Thunderbolt. *(Rising Gale, Rising Gale)* | *none of its own* | Yes |
| Stopping a Cast | It is casting and its poise bar is empty. Only Stolen Breath stops this one. *(Stolen Breath)* | stolen breath | Yes |
|  | Another cast, but look at the poise bar: nearly full. Fill it and the cast breaks as well, so Pressure Drop does the job and Stolen Breath stays ready. A Thunderbolt works too. *(Pressure Drop)* | break the cast: pressure drop; break the cast: thunderbolt | **No**: Pressure Drop |
|  | The same, but this caster is right next to you. Thunderclap is instant, and it breaks it. *(Thunderclap)* | break the cast: thunderclap | **No**: Thunderclap |
|  | A heavy blow for Volgore. Stolen Breath cannot stop a swing, but a break can, and the bar is over half full. Pressure Drop, now. *(Pressure Drop)* | pressure drop on a heavy blow | Yes |
| Casts That Keep Coming | This one casts again and again, and you have one interrupt. Let the first cast run and stop it at the very end: that buys the most time. *(Stolen Breath, Rising Gale)* | cast chain: late breath; cast chain: pressure drop; cast chain: thunderclap; cast chain: thunderbolt; cast chain: hold the bolt; breath kept for the chain | Yes |
| Where They Stand | Three enemies, all apart. Your crew cannot hit them together. Hold Vortex to drag them in, then let go. If your tank is already gathering them, save it. *(Vortex)* | vortex | Yes |
|  | These two are already together, on top of you. Do not pull. Thunderclap throws them off. *(Thunderclap)* | thunderclap | Yes |
|  | Volgore has three of them held in one place. Updraft lifts them all, and your crew gets free hits. *(Updraft)* | updraft | Yes |
|  | A caster far out of reach, about to start. Dash in first. *(Tempest Dash, Stolen Breath)* | tempest dash | **No**: Tempest Dash |
|  | Two are on Mina. Slipstream takes you there, speeds Mina up and blows the enemies back. *(Slipstream)* | *none of its own* | **No**: Slipstream |
| The Short Burst | Storm Cell will be ready soon, so prepare for it. Calm first: your mana fills, and when it ends you hit 30% harder for 8 sec. *(Calm Before the Storm, Squall, Storm Cell)* | calm before a burn; mini burn: squall; mini burn: storm cell | Yes |
| Feeding the Storm Cell | One big target. Storm Cell stores half the poise it takes and gives it back when it bursts after 12 sec. Plant it early. *(Storm Cell, Rising Gale, Rising Gale, Squall)* | squall into the cell | **No**: Squall, Storm Cell |
| The Big Burst | A full pack, and Hurricane is ready. Hurricane fills your Static, so never press it at 4. First get to 4... *(Rising Gale, Squall, Hurricane, Squall, Storm Cell)* | big burn: squall; big burn: hurricane; big burn: top up; hurricane: second squall; hurricane: storm cell | Yes |

## Isaac

| Lesson | Situation, and the play | Rules it teaches | Sim pilot makes the play |
|---|---|---|---|
| Between Emergencies | Volgore is fighting. Keep a Hallowing on your tank at all times: it heals while you do something else. *(Hallowing, Hallowing, Lantern, Benediction)* | Hallowing (tank); Hallowing (ally); Lantern (rest); Benediction | Yes |
| Spending Devotion | Full Devotion makes this Benediction instant, and Volgore is at 40%. A hurt ally always comes first. *(Benediction)* | *none of its own* | Yes |
|  | Full Devotion again, and everyone is healthy. Holding it wastes it. Cast Benediction on the lantern: it burns the whole pack and stores Light for later. *(Benediction)* | Benediction (into the lantern); Benediction (into the lantern, Devotion full) | Yes |
| Opening the Lantern | Your lantern is full of Light, but it stands in the pack and your crew is the one hurting. Do not open it there. Move it first: that is instant. *(Lantern, Kindle)* | Lantern (to Kindle); Kindle | **No**: Lantern |
|  | Two allies badly poisoned. It is the same play: lantern to them first. *(Lantern, Mending, Kindle)* | Lantern (to the dirty); Mending (into the lantern) | **No**: Kindle, Lantern |
| Which Save? | A heavy blow, and Volgore is too low to live through it. Only Sanctuary will do: nothing can hurt them for 4 sec. *(Sanctuary)* | Sanctuary (before a hit); Sanctuary | **No**: Sanctuary |
|  | The same blow, but Volgore is healthy enough to take it. Keep Sanctuary. Share the hit with Martyr's Vow: you take 30%, and half of that comes back as mana. *(Martyr's Vow)* | Martyr's Vow (before a hit); Martyr's Vow | **No**: Martyr's Vow |
|  | Now it is aimed at Mina, who is no tank. Leap in and take it yourself. You need more than 60% health. *(Intercession)* | Intercession (before a hit) | **No**: Intercession |
|  | Two allies, two blows, one Sanctuary. Put it into the lantern while there is still time. *(Sanctuary, Kindle)* | Sanctuary (into the lantern); Sanctuary (into the lantern, before a hit); Kindle (stored save, before a hit) | **No**: Sanctuary, Kindle |
|  | They are on you this time, and you are falling. If you die, everyone does. Sanctuary on yourself, while you can still cast. *(Sanctuary)* | Sanctuary (himself, falling) | **No**: Sanctuary |
| Racing a Falling Ally | Volgore is dropping fast. Start the big heal straight away. *(Benediction, Answered Prayer)* | Benediction (danger); Answered Prayer; Let the cast land | **No**: Benediction |
|  | Falling again, and Sanctuary is ready. Always spend it before Last Light. *(Sanctuary, Last Light)* | Last Light | **No**: Last Light |
| The Dawn Window | Three allies hurt at once is too many to heal one by one. Dawn: for 10 sec your Devotion stays full. *(Dawn, Benediction, Benediction)* | Dawn; Benediction (into the lantern, Dawn) | Yes |
|  | This time nobody is hurt, and you have the mana. Then Dawn is a weapon. The pack is standing in your light. *(Dawn, Benediction, Benediction, Kindle)* | Dawn (lantern burst) | Yes |
| Bringing Someone Back | Mina is down and out of reach. Send the lantern: you can raise from its light, and the Light in it becomes Mina's health. *(Lantern, Rekindle)* | Lantern (onto the fallen); Rekindle | **No**: Lantern |

When each rule fires, highest first:

- Answered Prayer: `casting and castOnDanger and 1.5 > ttd and !prayer and ready13`
- Lantern (onto the fallen): `fallen and fallenLanternable and ready5 and ready11 and mana >= 20`
- Rekindle: `fallen and fallenReach and ready5 and mana >= 20 and ttd > 2 and !casting`
- Kindle (stored save, before a hit): `lanternHolds and spikeInLight >= 2 and 0.5 > spikeIn and ready10`
- Kindle: `ready10 and !bankPending and kindleHere >= kindleNeed and (light >= 80 || lanternHolds || cleanseStored) and (!dawnUp || light >= 210 || lanternHolds || cleanseStored) and (kindleHere * 1.05 >= kindleBest || !ready11)`
- Lantern (to Kindle): `!(fallen and ready5) and ready10 and ready11 and !bankPending and kindleBest >= kindleNeed and (light >= 80 || lanternHolds || cleanseStored) and (!dawnUp || light >= 210 || lanternHolds || cleanseStored)`
- Lantern (rest): `!(fallen and ready5) and ready11 and restBest >= restHere + 1.5 and restMove > 120`
- Let the cast land: `casting`
- Sanctuary (before a hit): `spike and spikePct > 0.7 and 1.2 > spikeIn and mana >= 8 and ready6`
- Sanctuary (into the lantern, before a hit): `spikeInLight >= 2 and !lanternHolds and lanternInReach and mana >= 8 and ready6 and ready10`
- Intercession (before a hit): `spike and spikeOther and spikeOfMax > 0.2 and spikeSurvivable and hp > 0.6 and mana >= 5 and ready14`
- Martyr's Vow (before a hit): `tankInReach and ((spike and spikeTank) || (tankAttackers >= 3 and 60 > mana)) and hp > 0.75 and mana >= 5 and ready7`
- Martyr's Vow: `dangerOther and (5 > ttd || 0.4 > dangerHp) and hp > 0.7 and !dangerSaved and mana >= 5 and ready7`
- Sanctuary (into the lantern): `hurtInLight >= 2 and dangerInLight and 3 > ttd and !lanternHolds and lanternInReach and mana >= 8 and ready6 and ready10`
- Sanctuary (himself, falling): `dangerSelf and 0.5 > dangerHp and 6 > ttd and !dangerSaved and mana >= 8 and ready6`
- Sanctuary: `(2 > ttd || 0.3 > dangerHp) and (!dangerSaved || 0.2 > dangerHp) and mana >= 8 and ready6`
- Last Light: `(1.2 > ttd || 0.2 > dangerHp) and (!dangerSaved || 0.12 > dangerHp) and !ready6 and ready12`
- Dawn: `hurtNear >= 3 and mana >= 15 and ready8`
- Dawn (lantern burst): `lanternInReach and enemiesInLight >= 3 and 2 > kindleIn and mana >= 60 and ready8`
- Lantern (to the dirty): `dirtyGroup >= 1 and dirtyGroup > dirtyHere and !cleanseStored and 1.2 > kindleIn and ready11 and ready2 and mana >= 10`
- Mending (into the lantern): `dirtyHere >= 1 and dirtyHere >= dirtyGroup and !cleanseStored and lanternInReach and 1.2 > kindleIn and mana >= 10 and ready2`
- Benediction (danger): `4 > ttd and 0.7 > dangerHp and mana >= 4 and ready1`
- Benediction: `mana >= 4 and ready1 and (ttd > 4 || dangerPatient) and (0.6 > pf || (0.75 > pf and devotion >= 4))`
- Benediction (into the lantern, Devotion full): `lanternInReach and enemiesInLight >= 2 and devotion >= 4.5 and mana >= 14 and (40 > light || kindleBy) and ready1`
- Hallowing (tank): `tankInReach and !tankHallowed and 0.9 > tankHp and hallowCharges >= 1 and mana >= 13 and ready3`
- Hallowing (ally): `0.8 > hallowAllyHp and hallowCharges >= 1 and mana >= 13 and ready3`
- Benediction (into the lantern, Dawn): `dawnUp and lanternInReach and enemiesInLight >= 1 and mana >= 4 and ready1`
- Benediction (into the lantern): `lanternInReach and enemiesInLight >= 2 and devotion >= 1 and mana >= 14 and (!reachNeeded || devotion >= 4.5) and ready1`

## Mina

| Lesson | Situation, and the play | Rules it teaches | Sim pilot makes the play |
|---|---|---|---|
| Keep the Rally Going | Your rotation is one ball that never stops. Kick it into the pack: it gains Heat for every head it hits, and it comes back. *(Kick, Kick, Kick)* | Kick; Perfect Kick | Yes |
| Four Ways to Spend Heat | Full Heat, and the ball is in the middle of them. That is what Detonate is for. At full Heat it also Empowers allies near you. *(Detonate)* | Detonate (in the pack) | Yes |
|  | Now they are spread out and the ball is with you. One blast would miss most of them. Scatter Shot sends five balls, and you keep your Heat. *(Scatter Shot)* | Scatter Shot | Yes |
|  | Only one target, so a blast is wasted. Penalty puts it all into that one, and you keep the Heat for what comes next. *(Penalty)* | Penalty (lone) | Yes |
|  | Two of them are right on top of you with a hot ball at your feet. No need to kick it away first. Detonate. *(Detonate)* | Detonate (point blank) | Yes |
| The Execute Window | Watch for the first one to fall under 40% health. That is your biggest chance in a fight. Do not blow it up yet: Mark it, so your ball goes there. *(Mark Your Man, Penalty, Detonate)* | Mark the execute; Mark Your Man; Penalty (set up the blast); Detonate (primed) | Yes |
|  | Another one in the window, but your hot ball is lying far away. Call it home first, so that Penalty can use its Heat. *(Call for It, Penalty, Detonate)* | Call for It (for the execute) | Yes |
|  | This one is too low to survive a Penalty, and no one is near it. Then there is nothing to set up. Just finish it. *(Penalty)* | Penalty (finish it) | Yes |
| One Big Target | One brute, no heads to bounce between. Stick the ball on it: it heats up by itself and its blast grows every second. Best of all when the target is close to breaking, or close to 40%. *(Stick, Detonate)* | Stick (lone); Stick (before the break); Stick (before the execute); Detonate (ramped) | Yes |
| The Big One | A crowd that will live for a while is worth a second ball. Drop it. *(The Big One, Stick, The Big One)* | The Big One; Stick (one less to juggle); The Big One (set off) | Yes |
|  | A crowd again, and one of them is just under 40%. This is the biggest thing you can do. Drop The Big One. *(The Big One, Stick, Penalty, The Big One)* | The Big One (primed) | Yes |
| In the Zone | A fresh pack. For 10 sec your ball is faster, bounces once more, and Perfect is twice as easy. Start it before your first kick. *(In the Zone, Kick, Kick, Kick)* | In the Zone | Yes |
| You Lost the Ball | You missed one, and your ball is behind the pack. Call it back over their heads: every one it passes adds Heat. *(Call for It, Kick)* | Call for It | Yes |
|  | This time it is lying right there. Keep Call for It, and dash over the ball with Step-over. *(Step-over, Kick)* | Step-over | **No**: Kick, Step-over |
| When They Catch You | They caught you, but you are healthy. Turn it around: flip away and leave the ball under them. *(Bicycle Kick, Detonate)* | Bicycle Kick | Yes |
|  | Now you are low, with a heavy blow on the way. This is not the time to be clever. Dive: for 1 sec nothing hurts you, and every enemy forgets you. *(Dive)* | Dive; Let the cast land | Yes |

When each rule fires, highest first:

- Dive: `ready13 and ((onMe >= 2 and close >= 1) || (0.35 > hp and onMe > 0))`
- Bicycle Kick: `close >= 2 and ready6 and chased`
- Let the cast land: `casting`
- Mark the execute: `execAvail and !execMarked and ready11`
- Call for It (for the execute): `ready14 and execAvail and ready5 and execSurvives and heat >= 6 and (ballFlying || ballGround)`
- Penalty (set up the blast): `execAvail and ready5 and execSurvives and !ballReturning and (heat >= 6 || 0.25 > execHp || (1 >= spread and heat >= 3))`
- Detonate (primed): `primed and primedInBlast and heat >= 2 and ready3`
- The Big One (primed): `primed and primedInBig`
- The Big One (set off): `bigOut and ((nearBig >= 2 and bigHeat >= 8) || (nearBig >= 1 and (bigHeat >= heatMax || bigRamp >= 0.5)))`
- The Big One: `!big and ready8 and ready1 and energy >= 25 and clump >= 2 and 540 > tDist`
- Mark Your Man: `!marked and ready11 and (tBig || tLow) and 680 > tDist`
- In the Zone: `ready12 and clump >= 2`
- Scatter Shot: `fan >= 2 and heat >= 4 and ready7 and 450 > tDist`
- Penalty (lone): `heat >= 5 and ready5 and 540 > tDist and (1 >= spread || (tBig and heat >= 8 and ballFeet))`
- Penalty (finish it): `execAvail and ready5 and !execSurvives and 0.5 > execOverkill and !ballReturning`
- Call for It: `ready14 and (callHits >= 3 || ballGround)`
- Detonate (ramped): `ballStuck and ready3 and nearBall >= 1 and (ramp >= 0.5 || heat >= heatMax) and !(execAvail and ready5 and execSurvives)`
- Detonate (in the pack): `heat >= heatMax and ready3 and (ballFlying || ballReturning) and nearBall >= 2`
- Perfect Kick: `(perfect || bigPerfect) and ready1 and energy >= 25`
- Stick (one less to juggle): `ready2 and big and ((ballFeet and bigOut) || (bigFeet and !ballFeet)) and 540 > tDist`
- Stick (before the execute): `ready2 and ballFeet and !big and heat >= 4 and tBig and 0.6 > tHp and tHp > 0.4 and 540 > tDist`
- Stick (before the break): `ready2 and ballFeet and !big and heat >= 4 and tBig and tPoise > 0.6 and 540 > tDist`
- Stick (lone): `ready2 and ballFeet and 1 >= spread and 540 > tDist`
- Detonate (point blank): `heat >= 8 and ballFeet and close >= 2 and ready3`
- Step-over: `ballGround and 170 >= ballDist and ready10`
- Kick: `ready1 and energy >= 25 and (ballFeet || bigFeet || (ballFlying and energy >= 75))`

## MILES

| Lesson | Situation, and the play | Rules it teaches | Sim pilot makes the play |
|---|---|---|---|
| What Does the Crew Need? | Volgore is at half health. That is a save. *(save)* | save | Yes |
|  | Volgore is nearly full, so a save would be wasted. But a heavy blow is winding up. Patch, before it lands: the shield eats it. *(patch)* | patch | Yes |
|  | Not hurt, not about to be hit, but poisoned. Kill the poison now, and there is less to heal later. *(kill)* | kill | Yes |
|  | Nobody needs you. Then make the fight shorter: breach cracks this one open for the whole crew. *(breach, ddos)* | breach; ddos | Yes |
| Which Flag? | One ally, nearly dead. You need a bigger heal: -f for force. *(save -f force)* | save: -f | Yes |
|  | All three are hurt and close together. Three saves are too slow: -r reaches everyone near your target. It works on kill too. *(save -r recursive)* | save: -r; kill: -r | Yes |
|  | Volgore is losing health slowly and will be for a while. -l runs the same save again 4 sec later, while you type something else. *(save -l loop)* | save: -l | Yes |
|  | This poison is too deep for a plain kill. -f clears much more of it. *(kill -f force)* | kill: -f | **No**: -f force |
|  | The crew is fine and these three stand together. -b makes your breach blast all of them. *(breach -b logic bomb)* | breach: -b and -f | Yes |
| Two Commands, Right Now | Volgore is dying. Save, as fast as you can type it. *(save, save sudo)* | save: sudo | **No**: sudo |
|  | Very low, and still being hit. A heal alone will not last. Put a \| between two commands, and one Enter runs both. *(save\|patch)* | save \| patch | **No**: \| pipe |
| Never Stop Typing | Clear the poison. *(kill, keyboard)* | long words on cooldown; drop the line | Yes |
| Getting to Someone | Two of them are on you, and Mina is hurt over there. ssh solves both: you are gone, and next to Mina. *(ssh)* | *none of its own* | **No**: ssh |
|  | Mina is down and nobody else is dying. Now you have time to restore. Stay close until you are done. *(restore)* | restore | **No**: ssh |
| Lock In | Three allies in trouble at once, too much for one line at a time. Lock In: for 8 sec every key heals everyone and nothing has a cooldown. *(Lock In, save, save)* | lock in; lock in: repeat the line | **No**: Lock In |

## Wade

| Lesson | Situation, and the play | Rules it teaches | Sim pilot makes the play |
|---|---|---|---|
| Working the Body | One big target is won downstairs. Every body punch leaves a stack, and at 5 you cash in. Body Jab. *(Body Jab, Body Cross, Body Jab, Body Cross, Liver Shot)* | finisher: max damage (5 stacks) | Yes |
|  | Three of them. Body work only hits one. The Hook hits your target and everyone beside it. *(Hook)* | hook: the pack in the arc | Yes |
|  | Out of reach, and every second there is lost. Step in. *(Footwork, Jab, Cross)* | footwork: close the gap; (no call yet) | **No**: Jab, Cross |
| Hear the Call | The fight is over and you are out of gas. Now, and never with someone on you, go to the corner. *(Go to the Corner, Jab)* | corner: between pulls; corner: spent or empty, nothing on him; stool: take | **No**: Jab, Go to the Corner |
|  | The call was 1-1-2. While you have one, it comes before anything else. Jab. *(Jab, Jab, Cross)* | combo:; (the call) | Yes |
| Which Finisher? | Your momentum is nearly full. The next punches would add nothing, so spend it: Power Shot. Always keep some gas back for this. *(Power Shot)* | finisher: overcap (momentum) | Yes |
|  | No momentum at all, but a Cross just made your next Power Shot free. It will not wait. Take it. *(Power Shot)* | finisher: proc | Yes |
|  | This time it is the body that is full: 5 stacks, soon to run out, and Liver Shot is lit up. Cash in before you lose them. *(Liver Shot)* | finisher: overcap (stacks piling up); finisher: overcap (stacks expiring) | Yes |
| Slip, Guard or Step | A single, ordinary punch. Slip it just before it lands and you take nothing. *(Slip, Power Shot)* | slip: a swing about to land; finisher: max damage (counter loaded) | Yes |
|  | This one is a heavy blow. Get your guard up and hold it, then hit back with what you soaked. The same goes for a storm of punches. *(Guard)* | guard: a barrage or a big hit | Yes |
|  | The same blow, but you are hurt, and what gets through your guard would cost too much. Step out of the way. *(Footwork)* | footwork: out of a telegraph | Yes |
| The Final Round | Boss, big target or big pack, and nothing about to hit you. For 12 sec your cooldowns are halved. You are spent afterwards, so do not start it on a target that is almost dead. *(The Final Round, Jab, Cross, Hook, Power Shot)* | final round: a damage window (boss, big pack or big target); finisher: final round, spend the momentum | **No**: Jab, Cross, Hook |

## Judas

| Lesson | Situation, and the play | Rules it teaches | Sim pilot makes the play |
|---|---|---|---|
| One Golden, One Late | Everything you do is a technique and a Draw. Press Crescent to prepare it. A bar starts to fill. *(Crescent, Draw, Passing Cut, Draw, Crescent, Draw)* | crescent: gold; draw: golden; passing cut: gold; crescent: late; draw: late | **No**: Crescent, Passing Cut |
|  | A crowd in front of you. Parting Heaven is wider than Crescent, so it goes first whenever it is ready. *(Parting Heaven, Draw)* | parting: a crowd in front | Yes |
| Cashing In Rot | A big target full of Rot. First make the wounds last longer: Crosscut. *(Crosscut, Draw, Sever)* | crosscut: gold; sever: cash in | Yes |
|  | Now three of them are rotting. Sever only pays on one. Eight Ways cuts and pays on them all. Let it finish too. *(Eight Ways)* | eight: cash in the crowd | Yes |
| Ending Them | One more hit will do it. Do not waste a technique: a plain Draw is faster. *(Draw)* | draw: finish | Yes |
|  | Also nearly dead, but this one is full of Rot and has company. Kill it now and the Rot is lost. Mark it with Inherit first. *(Inherit, Draw)* | inherit: others near it | Yes |
| Answering an Attack | It is about to swing at you. Do not stop: prepare a technique as usual. *(Crescent, Still Water)* | still water: a swing about to land | Yes |
|  | This is a heavy blow, and a second enemy is swinging too. One parry is not enough. Unmoved: you take 60% less, then strike back harder for every hit. *(Unmoved)* | unmoved: a blow coming | Yes |
|  | You are already preparing a technique... *(Crescent, Drift, Draw)* | drift: out of danger, technique kept | **No**: Drift |
|  | This one shoots. Prepare Parting Heaven. *(Parting Heaven, Draw)* | parting: a shot coming; draw: cut the shot down | Yes |
| Silence | Surrounded, or facing a boss. For 4 sec everyone near you gathers Rot, and it all pays out when you sheathe. *(Silence, Crescent, Draw, Parting Heaven, Draw)* | silence: boss or crowd | **No**: Crescent |
