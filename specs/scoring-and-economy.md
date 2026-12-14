# Scoring & Economy

[Goals](#goals)

[Definitions](#definitions)

[Damage Prevented](#damage-prevented)

[Map Concept \#1](#wagers-in-detail)

[Open Questions](#open-questions)

## Goals {#goals}

Players should always feel rewarded for playing the game. They should feel further rewarded for playing the game well and they should feel *maximally* rewarded when the whole team plays well together. Even when players end up with suboptimal builds, they should eventually be beaten by hordes of enemies or a big boss, ideally not the storm timer or some random minion.

In between games, players should be able to track meta-progression on their account. This way, they can track personal goals, compare stats with friends, and see how their effort compares to other players.

## Definitions {#definitions}

**As of yet, there is no in-game currency. That is, players acquire items only from drops in the game and there is no determinism outside of event-specific drops.**

**Points** are the metric we use to reflect how well a player performs. Players earn points in three ways:

1. During a round by completing objectives, participating in combat, or solving puzzles.  
2. At the end of a round by fulfilling conditions of a **wager**   
3. At the end of the game by meeting the requirements of a multi-round goal.  
   1. I.e. “Doom Slayer” \- do at least 5000 damage to elite monsters

A **wager** is a contest that can be initiated by one player and accepted by another in between rounds. The wager requires a number of points to bet and the condition to win. If a participant dies and does not finish the round, they are considered the loser. Here are some hypothetical examples:

1. A wagers 100 points that B will defeat fewer enemies than A this round.  
2. A wagers 200 points that B will defeat fewer enemies than A this round with the handicap that B cannot use their charged ability.

**Player stats** should be tracked on their profile and accessible in game. This allows the player to see the summary of their journey with sensible breakdowns (i.e. by character, by map, etc). Some examples:

* Total enemies slain  
* Total healing done  
* Most played character  
* Average survival time

## Setup Credit and Plays {#setup-credit}

Built for issue #120, from `specs/infusion-builds.md` ("Playmaker feel: plays, not damage"). A Playmaker's big moment is a setup the crew cashes in, so the score has to see it.

* **Setup credit.** When a Playmaker controls an enemy (stun, snare, confuse, grab, taunt) or moves it (knockback, knock-up, pull, throw), it is theirs for **3 s**. Damage any *other* hero deals to it in that window also scores for the Playmaker, at one and a half times the rate damage scores (0.18 points per point of damage, a share of **1.5**). The hero who dealt it keeps all of their own points: nothing is taken from anyone. It is its own line: the scoreboard and the end screen show a **Setup** column, and the compact score list shows it as a gold `+N` beside the score. A Slow is not a setup, and a Playmaker's own damage is not setup credit.
* **Plays.** One ability use (one press, one channel, and everything it spawns or schedules) that catches **3 or more** enemies within **3.5 s** is a play. When the window closes the game calls out **PLAY MADE** with how many were caught, how many of them died and the crew's damage on them. The maker always gets the banner; the crew gets it only for a big play (3+ kills, or 6+ caught), and everyone sees "PLAY MADE" float up where it happened. Plays have no score bonus of their own (the spec asks for a callout, not points): the setup credit is the reward. The scoreboard and end screen count them in a **Plays** column.

In ArenaSim (20 seeds, Suds/Gravon/Isaac/Zephyr, no infusion bias, with G3 trait scaling) setup credit is about 40% of Zephyr's score, he makes about 31 plays a match catching about 4 each, and the top score goes to Gravon 13 times in 20 and Zephyr 7. With a share of 1.0 it was Gravon 18 and Zephyr 2 once G3 raised Striker damage.

## Damage Prevented {#damage-prevented}

Built as a follow-up to G5 (#127): a Winger or Defender who keeps the crew standing should see it in their score ("When I win, we win"). Enemy damage a hero keeps off a crewmate scores for that hero like healing does, at **1.5 times** the rate (0.375 points per point kept off, `PREVENTED_SHARE`). The scoreboard and end screen show it as a **Prevented** column (points) and a **Saves** column.

* **What counts.** The hero who applied the Guard or Fortified that soaked the hit; who granted the shield that absorbed it; who stepped in or redirected it (a kit's `onAllyAttacked`); who took a share of it (`onCreatureDamaged`); who cleansed or purified an *enemy's* Wound or Poison (what it had left to tick); and a Defender whose taunted enemy hits them instead of the crew (**Taunt**). A hit a hasted crewmate outruns (the attack was aimed at them and missed while they carried another hero's Haste) counts for the Haste's giver (**Kite**).
* **Yourself.** Keeping damage off yourself scores at 0.3 of that, like healing yourself. A taunted enemy's hit on its taunter is not "yourself": the crew is who it was kept off.
* **Never counts.** Damage with no enemy behind it (kit health costs, the zone, a crewmate's share passed on), and cleansing a hero's own Wound (Stitches' Shrug Off and Patch Up, Suds' Frothy). A Wound counts as a hero's when its opener's id is a hero's.
* **Crowd control.** A hero who holds an enemy that is in attack range of a crewmate (a Stun or Grapple, a Knockback, pull or knock-up, a Root or Snare close enough to arrive within 1.5 s, a Slow on the way in) is credited the hits it would have landed on that crewmate in that time: the enemy's damage over its windup plus cooldown, times the time held (for a Slow, times the speed it lost; a Slow does not stop an attack, so it scores nothing once the enemy is in reach). An interrupt scores the one cast it stopped (a Hexer's volley, or the enemy's hit). One control counts per enemy per tick, hardest first. It feeds the same pool and cap, and a controlled enemy that is also taunted scores only the control here: **Taunt** scores where a hit lands on the taunter, so the same time is never paid twice. Control that only protects the controller scores at the self share. `CONTROL_SHARE` scales it (`--control-share` in ArenaSim).
* **Cap.** No hero earns more than **120** prevention points in any **5 s** (`PREVENTED_CAP_*`), so a stack of shields on one target can't be farmed.
* **Saves.** An enemy hit that leaves a crewmate standing but would have downed them without the help they got (prevention on that hit, or another hero's healing in the last 3 s) scores **100** for whoever helped most, but only when the hit leaves them under 40% of their health. One save per crewmate per 10 s (about one a run for Isaac on the instance run).

### Rating (score against par for the role)

A Striker's 8000 and a Winger's 1500 are not comparable, so each hero also gets a **Rating**: their raw score as a percent of **par** for their role (Defender, Striker, Winger, Playmaker; `Tuning::ROLE_PAR`, `Arena::ratingPercent`). 100% is an average score for that role. The scoreboard and end screen show it beside the raw score; the end screen ranks by it and marks the top rating, and the round's infusion for the top scorer ("When I win, we win") goes to the best rating gained that round. The crew's score is still the sum of raw scores. Par is calibrated on the instance run (ArenaSim's default mode, all three segments, Volgore/Isaac/Mina/Zephyr, 80 seeds): Defender 16600, Striker 25900, Winger 20000, Playmaker 30500, each the role's mean raw score divided by 1.4, which gives each hero about a quarter of the top Ratings (20, 19, 22 and 19 of 80). With one hero per role this is a per-kit par: re-measure when scoring, the roster or a kit changes (`ArenaSim` prints `ROLEMEAN` and per-match `RUNSCORE` lines).

On the instance run (80 seeds, #198 on / off) raw score per run is Volgore 16770 / 16546, Isaac 25312 / 14877, Mina 26488 / 26419, Zephyr 30146 / 29486. Prevention adds ~10.4k to Isaac, almost all of it cleansing Wound and Poison (about 6000 points) and saves (37 a run, about 3700 points); Volgore gains 224, Mina 69, Zephyr 660 (350 of it crowd control). By raw score Zephyr tops 75 of 80 either way; by Rating each hero tops 19 to 22 (off, with the same par, Isaac never tops). The Isaac figure is high enough that it needs a design call (see `docs/design/DECISIONS.md`, "Problem found"). `ArenaSim --prevented-share`, `--control-share` and `--save-score` work on the instance run and the batch headline prints each hero's prevented, CC, saves, Rating and top counts.

## Wagers in Detail {#wagers-in-detail}

Wagers are probably not trivial to get players to engage with so we want to keep them pretty straightforward. In between rounds, each player can create one wager with one other player. More than one player can offer wagers to the same player and that player can accept as many as they choose. In the interest of keeping the math simple, players cannot propose wagers with more points than they have. If one player is the subject of multiple wagers and would go negative when failing all of them, they instead go to 0 points.

## Open Questions {#open-questions}

1. Should we have the concept of “medals” for end of round scoring? For example:  
   1. “Can’t touch this” (+50pts) \- took 0 damage this round  
   2. “Teacher’s pet” (+100pts) \- completed the most objectives  
2. Should we allow wagers to be a point multiplier rather than just *n* points? So a 2x wager would mean that whoever wins gets double points this round.  
3. Players must choose between preset conditions for a wager. Should we make some of these unlockable over time? Perhaps there’s an internal progression system where earning points or winning wagers allows the player to use new conditions.