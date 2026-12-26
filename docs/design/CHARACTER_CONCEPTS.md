# Character concepts: the eight characters without a kit

**Snapshot** of the team's Google Doc "Character Concepts" (status "UP TO
DATE"), taken 2026-11-29. Text only; the concept images stay in the Doc.
Only the eight characters with no built kit are copied here (issue #114).

**Which source wins:**
1. Until a kit is approved, the **Google Doc** wins. If it changes,
   refresh this file from it rather than editing this one.
2. Once a kit is approved, its entry in `docs/design/DECISIONS.md` wins
   (it records where and why it departs from the concept).
3. Once a kit is built, the code (`src/CharacterKits.cpp`) wins, as it
   already does for the twelve built characters, whose kits have
   deliberately moved on from the Doc (auto-attacks, taunts, tuning).

The Doc spells Namora "Nemora" and lists Fagan under "Characters that
probably won't work". A human chose (2026-11-29) to make Fagan a Playmaker
whose relics are short-lived tools, not a one-relic lock-in.

## Valthor, the Sovereign

**Archetype:** Defender

**Passive: Dreadnaught** *Whenever Valthor gains **Vulnerable:** Purify **Vulnerable***

**LMB: Dominion Pulse** Valthor radiates a pulse of energy from his gauntlet that damages enemies and shields himself and allies

**RMB (Hold): Aegis of Retribution** Valthor emits a large barrier in front of him that initially pushes back enemies While out, the barrier absorbs incoming damage and reflects a portion of it back to the attackers The longer the charge, the larger and more durable the barrier *Enemies may walk through the barrier once it reaches its stopping location.*

**Q: Sovereign Domain** Valthor designates an area as his sovereign domain Valthor receives **+1 Fortified** and **+1 Mend** every second he remains in his sovereign domain If any allies (including Valthor) are attacked within the sovereign domain, the attacker gains **+1 Vulnerable**

**LSHIFT: Judgment of the Sovereign** Valthor invokes the full authority of his dominion Apply **Stun** to all enemies that are either within his sovereign domain or are **Vulnerable** This ability is global, stunning **Vulnerable** enemies wherever they are

## Mordryn, the Shadowguard

**Archetype:** Striker

**Passive - Demonic Rage** *Mordryn starts the battle in his Guardian form As he deals or takes damage, he builds Demonic Rage Upon reaching full Demonic Rage, he transforms into his Demon form for a limited time, gaining new abilities and significantly increased damage When his Demonic Rage bar reaches zero, he reverts to his Guardian form*

In Guardian Form:

**LMB: Shadow Slash** Deals damage in a narrow arc. If an enemy is slain by this ability, gain **Stealth**

**RMB (Hold): Nightfall Strike** Charges a powerful strike that deals increased damage in a cone. The longer it's charged, the larger the cone.

**Q: Midnight Ward** Creates a protective shield around Mordryn for a short duration.

Passive: While affected by Shields, Mordyn gains additional Demonic Rage from being hit.

**LSHIFT: Phantom Assault** Mordryn targets an enemy and leaps towards them, dealing damage to everyone between him and his target Generate Demonic Rage for each enemy hit with Phantom Assault

In Demon Form:

**LMB: Infernal Cleave** Mordryn unleashes a devastating cleave with his demonic claws, dealing massive damage to all enemies in front of him

**RMB (Hold): Hellfire Burst** Releases a burst of hellfire around him, dealing damage to nearby enemies. The longer it's charged, the larger and more powerful the burst

**Q: Demonic Frenzy** Gain **+2 Haste**

Passive: While **Hasted**, generate additional Demonic Rage **on-hit**

**LSHIFT:** **Abyssal Eruption** Mordryn channels the abyss's power, dashing forward slightly and uppercutting causing an eruption of demonic energy to surge forward in a straight line

## Eliana, the Witch

**Archetype:** Winger

**Passive: Catharsis** *Damage taken by nearby **Weakened** enemies is returned to Eliana as health. Any healing that overflows Eliana’s health pool is spread to nearby allies*

**LMB:** **Hex** Apply **+1 Weakened** to targets in a small area

**RMB (Hold): Weft and Weave** Apply **Anchored** and **+1 Empowered** to nearby allies. Apply **+1 Vulnerable** to nearby enemies Hold to increase the area of effect

**Q: Unmake Corrupt** all effects on the target *then* **Contaminate** all effects to nearby enemies

**LSHIFT: Sanctuary Totem** Drop a totem on the ground. Allies who approach the totem pick it up and gain **+3 Haste** while holding the totem. Press again to immediately teleport to the totem and reclaim it When Eliana reclaims her totem, reset the cooldown of **Sanctuary Totem**

## Stan “Stitches” Stanislofsky, the Stowaway

**Archetype:** Winger

**Passive: Flesh Wound** *Stitches gains increase healing done for every stack of **Wound** on himself*

**LMB: Shrug Off** Stitches heals himself and gains a **Wound** equal to the amount healed

**RMB (Hold): I’ll patch you up.** Stitches leaps to target ally Upon landing, heal the ally and apply **Wound** to them for half the amount healed Leap distance, and strength of heal scale with charge duration At max charge, the ally gains an additional bonus heal - this healing does not contribute to the **Wound** applied by **I’ll patch you up** If targeting self, he will not leap and instead apply the healing (and **Wound**) to himself

**Q: Let me see that** **Contaminate** all stacks of **Wound** on the target to self **Cleanse** all stacks of **Wound** from the target

**LSHIFT: Bloody Blur** Gain **+1 Haste** for every stack of **Wound** currently on self

## Lilith

**Archetype:** Winger

Passive: Original Sin Allies within range of Lilith gain +1 Mend whenever they deal damage to an enemy affected by a debuff. Enemies within range of Lilith take +1 Wound whenever they receive healing.

LMB: Serpent's Whisper Lilith sends out a wave of dark energy in a cone, healing the lowest health ally in the area. Enemies hit by Serpent's Whisper gain +1 Vulnerable.

RMB (Hold): Forbidden Fruit Lilith channels dark ritual energy in an area around herself. Hold to increase radius. Upon release: Allies in the area gain +2 Mend and Blessed Enemies in the area gain +2 Wound and Cursed

Q: The Lovers Lilith forms a bond with target ally, creating a tether of dark energy between them for 8 seconds. While bonded: Both Lilith and the bonded ally share 50% of healing received When the bonded ally hits an enemy, that enemy gains +1 Weakened When Lilith hits an enemy, the bonded ally gains +1 Empowered Reactivate to Corrupt all buffs on enemies between Lilith and her bonded ally, then break the bond.

LSHIFT: Veil of Night Lilith dissolves into shadow, becoming untargetable and gaining significantly increased movement speed. During Veil of Night, Lilith leaves a trail of dark energy that: Grants +1 Stealth to allies who enter it Applies +1 Slow to enemies who enter it Reappearing applies +1 Mend to all nearby allies.

## Nemora, the Dragon Monk

**Archetype:** Defender

**Passive: Defensive Stance** *Hitting any target in close range generates stacks of **Guard** based on the number of nearby enemies.*

**LMB:**.**Expel Soul Closed fist:** Strike a target at close range, applying **+ 1 Vulnerable** and doing minor damage to them. **Open hand:** Send a blast of wind at range, striking an enemy for minor damage

**RMB (Hold): Dragon Breath Exhale:** Release a gust of wind that pushes back enemies in all directions. Resets the cooldown of Rebuke the Infirm (Q) and enters the Open Hand stance. If fully charged, **Corrupt** **Empowered** on all enemies hit and **Purify** **Vulnerable** on all allies hit, including self. **Inhale:** With the power of wind, pull enemies all around Nemora towards her. Resets the cooldown of Rebuke the Infirm (Q) and enters the Closed Fist stance. If fully charged, gain **+1 Guard** for each enemy pulled.

**Q: Rebuke the Infirm Closed fist:** Nemora swings her tail in a circle, doing moderate damage and applying **Stun** to **Vulnerable** targets. If the target has **Berserk**, this ability does 8x damage. **Open hand:** Nemora summons a heavy downdraft on her enemies in a line, causing moderate damage and applying **Vulnerable** to targets.

**LSHIFT: Ward the Innocent Radiate** all stacks of **Guard** to the lowest health ally **Cleanse** all stacks of **Guard** from Nemora

## (Multifunctional Intelligent Logistical Entity for Security) Miles, the Overmind

**Replaced (December 2026):** MILES is now a human hacker who types his kit. See `miles-kit.md`. The concept below is history.

**Archetype:** Winger

**Passive: Overclock Mend** has its durations reduced (healing faster) when Miles is nearby

**LMB: White Hat/Black Hat** Miles enters an ally or an enemy for a short time. When entering an ally, radiate all **Mend** from self to that ally While inside allies, every second apply **+1 Mend** and **cleanse 1** debuff While inside enemies, apply **Confusion** and **Overclock** applies to all **Wound** on the target When exiting **Code Infiltration**, **Radiate** all **Mend** on the target to self

**RMB (Hold): Exploit** Miles grants target ally, or self **+1-5 Haste** and **+1-5 Mend** Stacks of **Haste** and **Mend** increase with charge time

**Q: Man-in-the-Middle** Gain **Resonance** Double **Mend** and **Haste** on target ally

Passive: If Miles has **Resonance**, **Radiate** will apply to all effects and then discharge **Resonance**

**LSHIFT: XSS** Miles enters the network and exits nearby an ally. (This ability is global)

## Fagan, Purveyor of Relics (base)

**Archetype:** Playmaker… ish

**Passive: Curator** *Fagan carries three relics and can activate one at a time. When exiting a relic stance, that relic and all of its abilities are placed on cooldown.*

**LMB: I’ll Knife Ya!** Fagan knifes ya, dealing damage. What did you think would happen?

**RMB (Hold): Activate Relic** Hold and tap another ability key to select the relic. Using the relic’s Q ability will deactivate it and place it on cooldown.

LMB: Time Crystal (Winger)

Q: Vial of Stardust (Defender)

LSHIFT: Box of Living Metal (Striker)

**Q: N/A**

**LSHIFT: Pocket Sand** Fagan tosses a handful of glittering sand in a cone. Enemies caught in the cone are **Exposed**.

## Fagan, Purveyor of Relics (Time Crystal)

**Archetype:** Winger

**Passive: Curator** *Fagan carries three relics and can activate one at a time. When exiting a relic stance, that relic and all of its abilities are placed on cooldown.*

**LMB: I’ll Fix Ya!** Fagan reverses the target’s injuries, appling **Mend**.

**RMB (Hold): Instant Gratification** Fagan resolves all over time effects on the target instantly. Hold to affect targets in a larger area.

**Q: Superposition** Fagan and nearby allies received **+2 Haste** and may pass through units and objects for a short time. This effect ends when they enter an unoccupied space.

**LSHIFT: Magic Sand** Fagan tosses a handful of glittering sand in a cone. Enemies caught in the cone are **Exposed** and **Slowed**.

## Fagan, Purveyor of Relics (Horn of the Druids)

**Archetype:** Defender

**Passive: Curator** *Fagan carries three relics and can activate one at a time. When exiting a relic stance, that relic and all of its abilities are placed on cooldown.*

**LMB: That’s Not a Knife!** Fagan knife is now a staff that swings in an arc. Hitting enemies makes them **Dulled**. Hitting **Confused** enemies topples (**Stunning**) them.

**RMB (Hold): Call Vines** Thick vines grow rapidly in a wide area around Fagan. Enemies in this area are **Slowed** and **Exposed**. All allies are **Fortified**.

**Q: A Grand Stampede** Animal spirits appear behind Fagan and charge forward, doing damage in a wide area. Each enemy hit provides Fagan and his allies **Inspired**

**LSHIFT: Weird Sand** Fagan tosses a handful of glittering sand in a cone. Enemies caught in the cone are **Exposed** and **Confused**.

## Fagan, Purveyor of Relics (Box of Living Metal)

**Archetype:** Striker

**Passive: Curator** *Fagan carries three relics and can activate one at a time. When exiting a relic stance, that relic and all of its abilities are placed on cooldown.*

**LMB: Now That’s a Knife!** Fagan’s knife extends, increasing range. Hits extend the duration of **Wounded**.

**RMB (Hold): Channel Minigun** Holding this button fires a minigun at an increasing rate of fire. Tapping this button has no effect.

**Q: Ballistic Space Magic** Fagan manifests and tosses a shrapnel grenade. Enemies hit receive **+3 Wounded**.

**LSHIFT: Sharp Sand** Fagan tosses a handful of glittering sand in a cone. Enemies caught in the cone are **Exposed** and **Wounded**.
