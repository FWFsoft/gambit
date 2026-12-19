# Mythic+ spike: roles, controls and kits

**Status: spike, proposed.** A human asked (2026-11-30) for the game to feel
more like a World of Warcraft Mythic+ pack fight, with heroes that play like
League of Legends champions. For this spike the old bounds are off:
controller support, the archetype restrictions in `ARCHETYPES.md` and the
four-slot kits. What this shifts about the rest of the game is a later
question. Characters are redesigned one at a time, not migrated.

## The fight we want

A crew of four, one per role, against a pack:

- **Defender (tank):** picks the pack up and holds it. A pack on anyone else
  kills them; on the Defender it is survivable.
- **Winger (healer):** keeps the Defender alive and handles what hits the
  whole crew: debuffs to dispel, rot, bursts.
- **Striker (damage):** masters damage out: burst on key targets, or mass
  area damage.
- **Playmaker (our own role):** helps the Defender clump the pack, interrupts
  casts, layers crowd control to cut the pack's damage, and sets up the
  Striker's big moments.

## Controls

League's layout with WoW's depth.

| Input | Does |
| --- | --- |
| Right-click | Move; on an enemy, auto-attack; on an ally, a Winger's ally action |
| A then click | Attack-move (kit interactions with it may change in redesigns) |
| Q W E | **Rotation:** the character's own three spells (builder, spender, area attack and so on). This is where heroes feel different. |
| Shift+Q W E | **Reactions:** the role's three verbs, in the same place for every hero of a role, each flavoured by the kit (below) |
| R | **Ultimate:** every character's one big moment |
| D | **Suit move:** a flash everyone has |
| F | **Infusion core** (was E) |
| 1-6 | Usable items (later, not this spike) |

**Controller (twelve-slot kits).** Same slots, one pad column. LT held is
Shift, so every button below also has its Shift version.

| Pad | Keyboard | Does |
| --- | --- | --- |
| RT | Space / auto | Auto-attack |
| X, Y, B | Q, W, E | Rotation (LT+X, LT+Y, LT+B: the reactions) |
| RB | R | Ultimate (LT+RB: Shift+R) |
| A | D | Flash (LT+A: Shift+D) |
| LB | F | Infusion core (LT+LB: Shift+F) |
| D-pad down | F (interact) | Interact. Up, left and right still walk; the left stick walks every way |
| Back, tap | B | Suit screen |
| Back, hold (0.25 s) | O | Scoreboard |
| Start, R3 | Esc, I | Menu, inventory (unchanged) |

Heroes that are not twelve-slot keep the old pad layout (RT, LT, RB, LB, A,
X to interact, Y for scores). Ally targeting follows the buttons, because it
keys on the same wire buttons as the keyboard.

**Global cooldown (GCD), from WoW:** rotation spells and the ultimate share a
short global cooldown (first guess 0.6 s). Reactions, D, F and items are off
it, so reacting is never blocked by a filler. **Cast times:** a spell may
have one (the hero stands still and can be interrupted by enemy control).
Most Defender and Playmaker spells are instant; cast times suit a Winger's
big heals and a Striker's nukes.

### Reactions by role (Shift layer)

| Role | Shift+Q | Shift+W | Shift+E |
| --- | --- | --- | --- |
| Defender | Taunt (snap one enemy back) | Brace (active mitigation) | Gather (pull a spread pack in) |
| Playmaker | Interrupt | Control (stun or root) | Herd (move enemies) |
| Winger | Dispel | Emergency heal | Save (shield or move an ally) |
| Striker | Execute or burst | Escape | Area burst |

The Playmaker, Winger and Striker rows are first guesses, to be settled when
those kits are redesigned.

## Role rules that are on for everyone

Built in the first pass of this spike:

- **Defender plate:** enemy melee hits on a Defender are halved.
- **Defender threat:** x4 (was x1.5).
- **Striker opening:** +50% damage from a Striker on a stunned, airborne or
  grappled enemy.

Proposed, not built:

- **Defender presence:** every enemy within 220 px of a Defender gains threat
  on them each second, so what is clumped on the tank stays on the tank. Sim
  evidence: without it, the brutes spent 37% of their time on Mina, because
  Volgore only holds what he personally hits.

## What every Defender needs

| Tool | Job in a pull | Where it lives |
| --- | --- | --- |
| Gather | Start the pull; bring a spread pack to one spot | Shift+E |
| Hold | Keep a clump on him through the Striker's burst | Presence, plus rotation threat |
| Taunt | Snap back the one enemy that went for the healer | Shift+Q |
| Active mitigation | Answer a telegraphed tank-buster, timed | Shift+W |
| Big cooldown | The emergency button | R, or a rotation spell |
| A need for the Winger | Damage he cannot heal alone, with a sustain hook to the healer | Kit |
| Peel | Step between an ally and danger | Taunt or gather usually covers it |

## Volgore, the Berserker (redesign proposal, fantasy first)

**Fantasy:** he turns pain into fury. A Viking berserker in the line of
Garrosh Hellscream, Olaf and Sabretooth. His weapon is a hook on a chain.

**Gameplay (from a human, 2026-11-30):** a high-risk, high-reward tank who
plays his health low to raise his impact. Knowing your limits is richly
rewarded. Played on the edge he deals Striker damage; played safe, little.
Healer tension is fine: with a good Winger he takes bigger, more dangerous
pulls.

**The theme in one number: his Reach.** The lower his health, the farther
his chain reaches. One radius drives his auto-attack, his area swing, his
hook and his grip, and a faint, bubbling ring on the ground always shows it.
As he bleeds the ring visibly grows: everyone can read how dangerous (and
how endangered) he is at a glance (Clarity).

**Fury** is his resource: Q builds it, E spends it.

| Key | Spell | The beat |
| --- | --- | --- |
| Passive | Pain into Fury | Missing health raises his damage, his Reach and his attack speed. No lifesteal: his sustain is E and his Winger. |
| Right-click | Chain lash | Auto-attack with the hook, out to his Reach. |
| Q | Blood Price | His builder: a vicious swing that costs him some health and builds Fury. Going low is his choice. |
| W | Chain Sweep | Instant: whirls the chain around him at full Reach, damaging everything in the ring. No taunt: it makes a lot of threat, more the lower he is. His way of holding a pack. Does not touch Fury. |
| E | Reaver's Cleave | His spender: spends Fury on a heavy hit and heals a share of his missing health. The button that pulls him back from the edge, at the cost of the power the edge gave him. |
| Shift+Q | Chain Hook | Single target, out to his Reach: yank it to him. If it cannot be moved (a Behemoth, the boss), he pulls himself to it instead. |
| Shift+W | Scar Tissue | A shield that grows with his missing health: small at full health, huge near death. |
| Shift+E | Hooked | A cone grip out to his Reach: drags everyone in it to him. No taunt. |
| R | Into the Red | Press: passive x4 (not Reach) and lifesteal for a few seconds. Ready and unused: a death save (Death Refused). One cooldown for both. See below. |
| D / F | Flash / infusion core | |

**Into the Red (ultimate).** One cooldown, two uses: a death save while it
is ready, or a power spike he chooses to spend it on.

- **Passive, while ready: Death Refused.** When his health would drop below
  0, he does not die: his health bar turns into a red bar that he has a few
  seconds to fill. In the red, pain is what brings him back: **damage he
  takes, the health Q costs him, E's heal and his Winger's healing all fill
  it.** So he pulls more, takes more and mashes Q and E. Filling it counts as
  going deeper into the negative, so his passive (normal strength, not Into
  the Red's) keeps climbing as the bar fills. Fill it in time and he stands
  up at full health; run out of time and he dies. No lifesteal and no x4:
  dying is a last stand, not a power spike.
- **R, Into the Red:** for a few seconds his passive's damage and attack
  speed are **quadrupled** (Reach is not) and his strikes gain **lifesteal**,
  the only time he has any. It puts the ultimate on cooldown, so until it is
  back he has no death save: the choice is extra damage now against being a
  squishier, riskier tank with no safety net.
- **Numbers to start from:** cooldown 90 s (set in balancing against the
  other heroes and the game's difficulty); Into the Red lasts 6 s; the red
  bar is half his maximum health deep, with 6 s to fill it.

**Where the risk and the skill are:**

- **Blood Price** spends health for Fury; **Reaver's Cleave** trades the
  edge's power back for health. Riding the line between them is the skill.
- **Scar Tissue** at low health is huge: using it at the right moment, not
  the first moment, is the read.
- **Death Refused** turns a death into a last stand, but only if he and his
  Winger can earn it back. Pressing **Into the Red** is the all-in: burn the
  safety net for the biggest swing of the fight.

**Pillar notes:** he holds a *pack* by threat alone (W, and the Defender
presence rule), because he holds it by being the most dangerous thing in
it, not by commanding it. Since 2026-12-12 he has one single-target taunt,
on Chain Hook (F): the enemy he hooks is chained to him and fights him for
3 s. (Until then he had no taunt at all, a departure from "every Defender
has a taunt" of 2026-11-29; see DECISIONS.md.) Comradery: a human accepted that peak Volgore can match a
Striker's damage, and that healing him lowers his damage (a good Winger lets
him take bigger pulls instead). Clarity: the Reach ring and the red bar must
read in a busy fight.

**Numbers to start from (to tune in the sim):** per 10% of health missing,
+12% damage, +5% attack speed and +15 px Reach (from about 110 px at full
health to about 250 px near death).

Effects come last: which of these other heroes and infusions should touch
(Scar Tissue as a shield others can grow? Fury readable by infusions?) is
decided after the kit plays well.

## Engine work (built for Volgore)

- **Ten slots.** 0 auto-attack, 1-3 Q W E, 4 infusion core, 5-7 Shift+Q W E,
  8 R, 9 D. The client still sends physical keys (Q, W, E, Shift, and new R,
  D and F bits); the server maps them to slots per kit
  (`Arena::slotsFromButtons`), so the old four-slot kits are untouched. A
  kit opts in with `KitInfo::nineSlot`.
- **Global cooldown** (600 ms) on spells marked `onGcd` (Volgore's Q W E and
  R). Reactions are off it and do not lock the next one.
- **Flash on D** for every hero, old kits included (classic controls only:
  in modern controls D walks). 300 px, 40 s.
- **HUD:** ten buttons for a nine-slot kit (six for the rest: they gain D),
  Volgore's Fury meter on E, the red bar over his health, and "INTO THE RED".
  His Reach ring is drawn at his feet for everyone.
- **Not built yet:** cast times (none of Volgore's spells needs one); a
  F still also interacts with objectives. The controller mapping for the
  new slots is built (Controls, above).
- **Bots:** Volgore has his own pilot. Against a Mythic+ pack the rest of
  the crew waits for the Defender to pull.

## The test pack (built)

`ArenaSim --pack N` and Shift+F9 in game (the round stops, the crew is
healed, a fresh pack drops where you aim):

- 3 **Brutes:** the Venoxarid enforcer, 1400 health, 22 damage a swing;
  every fourth swing is a **Crushing Blow** (1.4 s red wind-up, 2.5x
  damage). Their bleed (Wound) stops stacking at 3.
- 2 **Hexers** (on the Channeler body): a weak bolt, and **Venom Volley**: a
  2.5 s **hard cast** (violet bar, silver frame) that only an Interrupt stops.
  22 damage and 3 Poison to every hero within 650 px.
- 1 **Channeler:** its rally (soft cast: any control stops it).
- **Miasma:** every 3 s, each hero gains Poison for each pack member within
  200 px, up to 2 stacks.

Sim with the redesigned Volgore (bots; 16 pulls over two seeds): about 25
s a clear, 1 wipe; brutes on Volgore 36-65% of the time; Zephyr kicked about
80% of volleys. The bot Winger heals Volgore back to full, so he averages
only 7-15% missing health and rarely plays the edge: real players will
play it differently, so this needs a hands-on playtest more than more bot
tuning.

## Training mode

`./build/Client --embedded --training`: pick a hero and you are alone in
a plain room (`assets/maps/training.tmx`) with training dummies to the
east: one lone dummy, a clump of five, and an iron tank dummy apart that
hits back (with Crushing Blows). The dummies are placeholder drawings. They
never die and reset after 5 s left alone. A meter at the top right shows
your damage, DPS, healing and HPS for the current fight. Add
`--autoplay <Hero>` to watch the CPU pilot play the hero instead.
