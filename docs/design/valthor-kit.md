# Valthor, the Sovereign: kit handoff

Dec 27, 2026 · from the design thread with Noah

- **Splash art (final, Noah: "exactly right for him"):** `assets/previews/Valthor.png`
- **Icon:** `assets/home/icons/Valthor.png`. Head and collar, with the gold star badge and no relic
- **Camp picture:** `assets/home/heroes/Valthor.png`. Noah chose a standing pose instead of a seated one: seen from behind, hands clasped, with the relic taken off and set on the ground under his boots like a pedestal
- **Replaces:** the four-button Valthor in the repo (DECISIONS.md, 2026-11-29; `kit.valthor.*` in `assets/text/en.txt`).

## How to read this

- **DECIDED:** Noah asked for it or approved it.
- **PROPOSED:** Claude's suggestion. Noah has seen it but hasn't confirmed it, unless it is marked *new*, which means it was written for this file.
- **OPEN:** needs Noah's answer.

## What is in the game (2026-12-28)

**Built:** all twelve buttons and The Whisper. The kit is `src/ValthorKit.cpp`, its numbers `include/config/ValthorConfig.h` (first guesses: simmed, not tuned or playtested), its tests `tests/test_valthor_kit.cpp`.

**The ten spells are built as proposed below so they can be judged in play. Noah has not approved the list.** He stays off the roster (`Arena::isOnRoster`) until he does. To swap a spell: its row in `Arena::Tuning::valthorSpell`, its case in `ValthorKit::perform`, its numbers in the config, and its `kit.valthor.spellN` text.

**How rituals and Regent work (built):** a ritual lasts 12 s. It needs 10 s untouched to reach full size, and each hit he takes undoes 3.5 s of that. While a Regent is active it grows 2.5 times as fast, so it is full in 4 s. At full size The Hand Below strikes for 600 every 1.2 s, about what the rest of the crew does together; at half size it does a third of that. Noah's direction (2026-12-28): a Regent should let him channel a ritual to full, and a full one should be extremely powerful. The faster growth is Claude's way of getting there.

**Rules added to make the spells work:** Invoke has one 6 s cooldown for all ten. Aegis and Usurp can at most double the next spell. Dark Bargain stops costing health at 30%. Whoever joins the fight during a Regent is taunted too. Spells from a Beacon pick the nearest enemy to it.

**Not built (PROPOSED):** the bonuses for holding a sigil, Q W E shortening other buttons, the portal's taunt, Aegis carrying a genus, ending Regent early, and The Spare on someone already dead.

**Stand-in looks:** the Hand is drawn in code until it has a model. The Beacon is a ring on the ground. Invoke, Beacon, Scheme and Contingency borrow the moves of other buttons, and no button has an icon yet: they show the spell's name.

**PROPOSED parts built because a DECIDED part could not work without them:** the three-sigil limit, sigils with no enemy around, the domain walking with him between fights, the domain following the Regent, one ally promise a run, and the mixed return for one of each.

**Stand-ins for OPEN points:** the Blood return stops draining after 10 s. Regent is refused when there is no ally to give it to. Regent taunts only enemies already in the fight, so it cannot wake the next pack.

## Who he is

- **Role:** Defender. High skill floor, high skill ceiling. (DECIDED)
- **Fantasy (DECIDED):** Doctor Doom's appeal: magic merged with technology, a ruler, plots, contingencies, control, inevitability, gravitas. Always three steps ahead. He uses dangerous power because he believes he can control it. Slow and heavy. No time travel.
- **Personality (DECIDED):** right, brilliant and arrogant. He wants to lead, passes the hits to someone else when it gets too hot, and never takes responsibility.
- **Anti-fantasy (DECIDED):** no oozy purple tentacles.

## The look, from the splash art

- White swept-back hair, gold metal mask, glowing pale blue eyes.
- Royal blue double-breasted greatcoat with gold buttons, a gold belt with a round buckle, dark trousers, heavy boots, mechanical gauntlets.
- **The relic:** one dark iron piece worn over the coat. It is a neck ring, huge pointed epaulettes with a fringe of engraved iron rods, and a fanged face on the chest with blue eyes and a starry void in its mouth. It replaces the gold star badge from his old art.
- **The relic is his silhouette, and it is what he hands to an ally.** Noah wants it to read clearly on whoever wears it. (DECIDED)
- **What the relic does (Noah's direction):** it is a stolen mystical artifact. It makes its wearer tough and drives enemies to attack them. Valthor uses his own magic and technology to make the Sovereign Domain and to keep chosen people immune to the relic.

**Element colors (DECIDED):** Iron is dark steel. Blood is dark crimson. Abyss is a slightly bluish black, like the relic's mouth.

## How his casting works

Invoker-style, from Dota. (DECIDED)

- Q, W and E are attacks on his current target. Each one also leaves a sigil orbiting him.
- He holds three sigils. A fourth pushes out the oldest. (PROPOSED)
- With no enemy around, the keys still give sigils, so he can prepare before a pull. (PROPOSED)
- F crushes the three sigils into one of ten spells. Order doesn't matter: QQW, QWQ and WQQ are the same spell.

| Key | Sigil | The attack | While he holds it |
| --- | --- | --- | --- |
| Q | Iron | A crushing gauntlet blast | He takes less damage |
| W | Blood | Drains life from his target | His damage heals him |
| E | Abyss | A lash from the void at his target | He hits harder and holds enemies on him more |

The three sources and the Q/W/E design are DECIDED. The passive bonuses are PROPOSED.

## The twelve buttons

| Key | Name | Type | Targeting | What it does | Status |
| --- | --- | --- | --- | --- | --- |
| Passive | The Whisper | Proc | None | Now and then one source glows. His next spell made mostly of that source gains an extra effect | Idea DECIDED, effects PROPOSED |
| Auto | Iron Fist | Auto | Target | A slow, crushing blow | PROPOSED |
| Q | Iron | Builder | Target | Gauntlet blast, Iron sigil. Shortens Aegis | DECIDED, shortening PROPOSED |
| W | Blood | Builder | Target | Life drain, Blood sigil. Shortens Beacon | DECIDED, shortening PROPOSED |
| E | Abyss | Builder | Target | Void lash, Abyss sigil. Shortens You Will Come to Me | DECIDED, shortening PROPOSED |
| F | Invoke | Spender | Depends on the spell | Spends three sigils to cast one of ten spells | DECIDED |
| D | Beacon | Power | Placed | Throws down a pylon that casts his last spell again from where it stands | DECIDED |
| R | Regent | Ultimate | Ally | Makes an ally the tank | DECIDED |
| Shift+Q | You Will Come to Me | Gather | Ground reticle | Click a spot. A portal the size of his domain opens there, and everything on it falls out of the air into his domain | DECIDED. That it also taunts is PROPOSED |
| Shift+W | Aegis | Defensive | Self | Absorbs the next hit and powers his next spell. That spell also carries the attacker's genus | DECIDED. Genus PROPOSED |
| Shift+E | Scheme | Spender | None | Stores a spell. Press again to cast it once, at will | DECIDED, name PROPOSED |
| Shift+D | Sovereign Domain | Major | Ground | Sends his domain to a new spot | DECIDED |
| Shift+F | Contingency | Spender | None | Stores a spell that casts itself when he drops low | DECIDED |
| Shift+R | The Spare | Spender | Ally | Spends three sigils to promise an ally a second life | DECIDED |

## The ten spells

Noah's rule (DECIDED): every spell needs a moment where you want it and only it. They should mix effects on himself, allies and enemies, and combine with each other. Noah said they like two of these effects: Tribute's healing brand and Kneel's stun followed by a taunt. **The rest of this list is PROPOSED, and Noah has not reacted to it yet.**

| Keys | Spell | What it does | The moment for it |
| --- | --- | --- | --- |
| QQQ | All Blows Are Mine | For a few seconds, every hit meant for a crewmate lands on him | The whole crew is about to be hit |
| QQW | Conscript | A plate of armor on one ally or himself. It's a shield, and each hit it takes heals the wearer | One person is being singled out |
| QQE | Summons | Breaks an enemy's cast and drags it into the domain | A caster is out of reach and mid-cast |
| WWW | Exsanguinate (ritual) | Drains one enemy, faster the closer it is to death. Life he can't hold goes to the most hurt ally | One enemy is nearly dead and must not recover |
| WWQ | Tribute | Brands an enemy. Anyone in the crew who hits it is healed | Everyone is hurt and the Winger can't keep up |
| WWE | Bloodline | Ties his target to the enemies around it. Part of the damage any one takes bleeds into the rest | A full pack, and the crew is hitting one at a time |
| EEE | The Hand Below (ritual) | A giant hand reaches up out of the void and fights beside him, growing for as long as the ritual lasts | A long fight is just starting |
| EEQ | Kneel | Stuns everything in the domain. When they rise, they can fight only whoever holds the domain | Enemies are getting loose |
| EEW | Usurp | Rips out an enemy's rage or buff and puts it into his next spell. With no buff to take, he steals some of its strength | An enemy has powered up |
| QWE | Dark Bargain (ritual) | The crew hits harder every second, and each hit costs them a little health | The crew is about to spend everything |

**Rituals.** Once started, a ritual runs by itself and grows each second. Each hit he takes shrinks it, so these spells open up when an ally is tanking. The idea is DECIDED. Which spells are rituals is PROPOSED. Two ways to grow one while tanking (PROPOSED): Aegis swallows a hit before it reaches the ritual, and Beacon performs a weaker copy that can't be hit.

**Combinations (PROPOSED).** Tribute's brand spreads along Bloodline. Tribute pays back what Dark Bargain costs. A crew-wide hit taken with Aegis and All Blows Are Mine powers his next spell. Beacon repeats a spell carrying Usurp's stolen power.

## The Whisper

DECIDED: the proc adds an effect to the next spell of one type, and he can hold it for a while. It must never change which spell he gets. PROPOSED: casting another type doesn't use it up, storing a spell in Scheme or Contingency stores the Whisper with it, and Dark Bargain counts as any type.

| Whisper | The spell also (PROPOSED) |
| --- | --- |
| Iron | Shields every ally |
| Blood | Heals every ally |
| Abyss | Holds his target, and it takes more damage for a few seconds |

## Sovereign Domain

- **The domain is what makes him a tank (DECIDED).** Outside it he has normal health and takes normal damage. Inside it he has tank stats and is unstoppable.
- It moves (DECIDED). PROPOSED: it follows him between fights, stays put during a fight, and Shift+D sends it to a new spot.
- Invoke is instant inside and outside it. (PROPOSED)

## Regent, the ultimate

- **DECIDED:** he makes an ally the tank. They get the domain and its tank stats, and everything on screen is taunted to them. Noah wants the relic to be the thing that visibly moves to them.
- **DECIDED (Noah, 2026-12-28), and built:** the whole relic leaves his shoulders and locks onto the ally over their own outfit. Valthor is left in the plain blue coat. This replaces the draft's version, where his whole armor flew off and an ooze creature was left behind.
- **PROPOSED:** the domain follows the ally, who keeps their own buttons. Valthor has normal health and nobody hitting him, so his rituals reach full size. It ends after a short time, when he presses R again, or if the ally falls, and the relic returns to him.

## The Spare

- **His own life (DECIDED):** passive, once. The armor clatters to the ground, then he steps out of a portal.
- **An ally's life (DECIDED):** it needs a built spell, so it can't be used purely on reaction. PROPOSED: once, and he can use it on someone already dead if he has three sigils in hand. What he spent decides how they return:

| Mostly | They come back with (DECIDED) | The catch |
| --- | --- | --- |
| Iron | A sliver of health behind a huge shield | The shield lasts a couple of seconds |
| Blood | Revived, but their health ticks down. Full health is PROPOSED | The healer has to outrun it |
| Abyss | A quarter of their health, and more damage for a short time | They're fragile |

QWE gives a modest amount of all three. (PROPOSED)

## Targeting rule (DECIDED)

Abilities hit his current target by default. The deliberate areas are the portal, the domain and Kneel. Bloodline spreads from a single target.

## OPEN: Noah's call

1. **The ten spells.** Is the list right? This is the biggest unconfirmed piece.
2. **His taunt.** Kneel costs three sigils, and the portal taunts. Is that enough, or does he need a taunt on its own key?
3. **Is there a man inside?** Noah's earlier call was living armor with nobody in it. The icon and camp picture show a metal head and metal ears, which fits living armor. The bare orange-brown forearms could be skin or copper. This decides how his death looks.
4. **The Blood return on The Spare.** Does the draining stop after a while, or only once a healer fills them up?
5. **Regent when he is the last one alive.** What does R do?
6. **His story.** No version of the lore has been picked. Don't use any of the backstory drafts.
7. **Party damage.** Noah leans toward Defenders level with Playmakers, behind Strikers. The written role rules in `docs/design/ARCHETYPES.md` still say otherwise.

## For whoever builds this

- Defenders take half damage from melee all the time (the Defender plate). Valthor does not: his reduction comes from the domain (`Player::shelterMs`).
- Nothing marks abilities as builders or spenders yet (checked at a806b6c). Noah wants talents to tell them apart. The Type column is a proposal for that.
- Red marks enemy attacks and enemies wear purple, so Blood effects should stay dark and close to him.
- The in-game body (`art/models/Valthor.glb`) is the old one, without the relic. The relic is its own model (`art/models/ValthorRelic.glb`), worn over it: by Valthor, and by the Regent for the length of the ultimate. It is fitted to the roster by `tools/sprite_forge/shoulders.py`; a hero who joins the roster needs one run of it.
- Log the kit in `docs/design/DECISIONS.md` as "Built, needs review", and run `/design-review`.
