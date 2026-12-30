# Volgore, the Berserker: kit sheet

**Status:** built, needs review (Fellowship-style 12-button design,
2026-12-01). The game's names and tooltips are the human's copy pass
(`src/ArenaData.cpp`); icons are in `assets/ui/abilities/`. The working text
below is the earlier draft and may differ in wording.

**Role:** Defender (tank).
**Fantasy:** he turns pain into fury. A Viking berserker in the line of
Garrosh Hellscream, Olaf and Sabretooth. His weapon is a hook on a chain.
**Playstyle:** high risk, high reward. He plays his health low to raise his
impact; knowing your limits is richly rewarded. Played on the edge he deals
Striker damage; played safe, little.

Every entry below has its current working text. Rewrite the **name** and
**tooltip** freely; the mechanics and numbers are what the game does today
or will do. **Icon file** is where the game will look for the art: a square
PNG, 64x64 or larger, in `assets/ui/abilities/`.

---

## Passive: Pain into Fury

- **Tooltip (working):** The lower your health, the harder you hit, the
  faster you swing and the farther your chain reaches.
- **Mechanics:** missing health raises damage (up to +120%), attack speed
  (up to +50%) and **Reach**, the length of his chain (125 px at full health
  to 290 px near death). A bubbling red ring at his feet shows his Reach to
  everyone. No lifesteal.
- **Icon file:** `volgore_passive.png`
- **Icon idea:** a chained hook dripping blood, or a cracked heart on fire.

## Resource: Fury

- **Mechanics:** 0-100. Built by Chain Lash (5 per hit), Blood Price, Gore,
  Grit Teeth and Open the Veins; spent by Reaver's Cleave. Shown as a bar
  right under his health frame, with a tick at 40 (Reaver's Cleave).

## Auto-attack: Chain Lash (right-click an enemy)

- **Tooltip (working):** Strike your target with the hook. Builds Fury.
- **Mechanics:** hits only its target, from a fixed range
  (`VOLGORE_AUTO_RANGE`, 125): Reach does not grow it, so when he auto-kites
  at max range his Q, W and D still land past where he strikes from. Swings
  faster the lower he is. +5 Fury per hit. No hitstop: it is the steady
  rhythm under the rotation.
- **Icon file:** `volgore_auto.png`

---

## Plain keys (pressed often, or in a hurry)

### Q: Blood Price

- **Tooltip (working):** A vicious swing out to your Reach. Costs you
  health and builds Fury.
- **Mechanics:** cone hit out to his Reach. The hook comes down
  across the arc in one steep rip, over about 0.2 s, and stops on each enemy
  it meets (hitstop, as Gravon's slash). One blow, where Chain Sweep is a
  level whirl. Costs 8% of max health (straight from health, never the
  shield), +20 Fury.
  Each cast takes 1 s off Chain Sweep. No cooldown: global cooldown only.
  His builder and filler: the more you press it, the lower you go.
- **Icon file:** `volgore_q_blood_price.png`
- **Icon idea:** the hook slashing across his own forearm.

### W: Chain Sweep

- **Tooltip (working):** Whirl the chain around you at full Reach. A lot of
  threat, more the lower you are.
- **Mechanics:** the chain whirls once around him from where he faces, over
  about 0.75 s, and stops on each enemy within his Reach as it meets it; big
  threat that grows with missing health; +10 Fury. Each enemy hit takes 0.5 s off Chain Drag.
  Cooldown 6 s.
- **Icon file:** `volgore_w_chain_sweep.png`
- **Icon idea:** a chain whirling in a full circle.

### E: Reaver's Cleave

- **Tooltip (working):** Spend your Fury: heal a little, leap onto your
  target and send out a shockwave that heals you for each enemy it hits.
- **Mechanics:** needs at least 40 Fury and a target within twice his Reach;
  spends all of it. Heals 5% of max health on the press, leaps onto the
  target (his current target, else the enemy nearest the cursor), and on
  landing a molten shockwave rolls forward in a straight strip (about 100
  wide, out to his Reach plus 60) the way he leapt, stopping on each enemy it hits
  and healing him 2% of max health per enemy, plus up to 4% more with Fury.
  Damage scales with Fury spent. Each 10 Fury spent takes 1 s off Scar Tissue.
  No cooldown: global cooldown only. The button that pulls him back from the
  edge, at the cost of the edge's power.
- **Icon file:** `volgore_e_reavers_cleave.png`
- **Icon idea:** a wide red arc of a blow, blood turning to light.

### R: Into the Red (ultimate)

- **Tooltip (working):** For 6 s your passive's damage and attack speed are
  quadrupled and your strikes steal life. While ready and unused, it saves
  you from death instead.
- **Mechanics:** pressed: x4 passive damage and attack speed (not Reach) and
  lifesteal for 6 s. Ready: when he would die he goes into the red instead,
  with a red bar he must fill within 6 s. Damage he takes, Blood Price,
  Reaver's Cleave and healing all fill it; fill it and he stands up at full
  health, fail and he dies. Either way its icon and time left show with his
  other effects and over his head. Pressed, he rears back and slams down.
  Saved, the world goes dark, he buckles, then tears himself up. One 90 s cooldown for both uses.
- **Icon file:** `volgore_r_into_the_red.png`
- **Icon idea:** his face in silhouette, eyes and mouth glowing red.

### D: Gore

- **Tooltip (working):** Your hooks tear the enemies in front of you. They
  bleed, and you gain Fury while they do.
- **Mechanics:** cone out to his Reach. He stabs two hooks in, grips, and
  tears them apart to the edges of the cone at 0.21 s; that is when they are
  hit. They bleed for 8 s (a Wound to
  everything that reads bleeds, shown with Gore's own icon and clock); Fury
  trickles in while they bleed. Cooldown 6 s, shorter than the bleed, so it
  can be kept on. Pressing it again refreshes the bleed and adds nothing.
- **Icon file:** `volgore_d_gore.png`
- **Icon idea:** three hooks tearing through, red streaks.

### F: Chain Hook

- **Tooltip (working):** Hook one enemy and taunt it: it fights you for
  3 s. Yank it to you; if it cannot be moved, you haul yourself to it.
- **Mechanics:** single target, out to twice his Reach; big threat spike
  and a **taunt** for 3 s (`DEFENDER_TAUNT_MS`, the same as every
  Defender's): it attacks him whoever has more threat. Pulls the enemy to
  him, or him to it if it is too heavy (a Behemoth, the boss). His taunt
  and snap-back for a loose enemy: the one thing chained to him fights him.
  Cooldown 8 s, off the global cooldown. (Taunt added 2026-12-12; until
  then he had none.)
- **Icon file:** `volgore_f_chain_hook.png`
- **Icon idea:** a hook on a taut chain, flying outward.

---

## Shift keys (planned ahead)

### Shift+Q: Chain Drag (was Hooked)

- **Tooltip (working):** A cone of chains drags everyone in it to you.
- **Mechanics:** cone grip, 500 px long at full health and growing as his
  Reach does (665 near death), 50 degrees wide; pulls everything in it to
  him. He throws his arm out and the hooks bite at 0.17 s; he hauls at 0.29 s
  and they come with him. Longer than the 300 px at which a camp notices him. No taunt. Cooldown 12 s, off the global cooldown.
- **Icon file:** `volgore_sq_chain_drag.png`
- **Icon idea:** a fan of chains pulling inward.

### Shift+W: Scar Tissue

- **Tooltip (working):** A shield that grows with your missing health.
- **Mechanics:** shield for 6 s: 15% of max health plus 70% of missing
  health. Drawn inside the health bar as white cross-hatched bonus health;
  hits take it first.
  2 charges, 15 s each. Off the global cooldown.
- **Icon file:** `volgore_sw_scar_tissue.png`
- **Icon idea:** scarred skin hardening like armour plates.

### Shift+E: Grit Your Teeth

- **Tooltip (working):** Brace: take much less damage for a moment, and
  turn the pain you blocked into Fury.
- **Mechanics:** 3 s of 40% less damage taken; damage prevented becomes Fury.
  Made for telegraphed Crushing Blows. Cooldown 30 s, off the global
  cooldown.
- **Icon file:** `volgore_se_grit_your_teeth.png`
- **Icon idea:** clenched teeth, a bloodied grin.

### Shift+R: Berserker's Howl

- **Tooltip (working):** A roar that silences casters around you and
  turns everything on you.
- **Mechanics:** out to twice his Reach: casters are silenced for 4 s (so
  they walk in to melee) and everything gets a big threat spike. Gathers,
  protects the crew and grabs threat in one press. Cooldown 30 s.
- **Icon file:** `volgore_sr_berserkers_howl.png`
- **Icon idea:** open mouth roaring, sound rings.

### Shift+D: Take the Pain

- **Tooltip (working):** Leap to an ally. For a few seconds, the damage
  they take is yours.
- **Mechanics:** leaps to the target ally; for 4 s, damage they take is
  redirected to him (which feeds his pain). His peel for a healer under a
  loose enemy. Cooldown 20 s. He lands with a short molten strip in the
  direction he jumped (looks only, no damage).
- **Icon file:** `volgore_sd_take_the_pain.png`
- **Icon idea:** his hand on a friend's shoulder, wounds moving across.

### Shift+F: Open the Veins

- **Tooltip (working):** Open your own wounds: lose a chunk of health, gain
  Fury, and ready your sweep and your bleed again.
- **Mechanics:** loses 25% of max health at once, +50 Fury, resets the
  cooldowns of Chain Sweep and Gore. Going low on purpose. Cooldown 25 s,
  off the global cooldown.
- **Icon file:** `volgore_sf_open_the_veins.png`
- **Icon idea:** a knife drawn down his own chest, red glow.

---

## At a glance

| Key | Name | Job | Cooldown |
| --- | --- | --- | --- |
| Passive | Pain into Fury | Low health: more damage, speed, Reach | |
| Right-click | Chain Lash | Auto-attack | Swing |
| Q | Blood Price | Builder / filler (costs health) | GCD |
| W | Chain Sweep | Area threat | 6 s |
| E | Reaver's Cleave | Spender / leap / self-heal | GCD |
| R | Into the Red | Ultimate / death save | 90 s |
| D | Gore | Bleed (8 s), Fury over time | 6 s |
| F | Chain Hook | Taunt: snap back one enemy | 8 s |
| Shift+Q | Chain Drag | Gather | 12 s |
| Shift+W | Scar Tissue | Shield (2 charges) | 15 s |
| Shift+E | Grit Your Teeth | Big defensive | 30 s |
| Shift+R | Berserker's Howl | Silence casters, threat | 30 s |
| Shift+D | Take the Pain | Peel for an ally | 20 s |
| Shift+F | Open the Veins | Go low on purpose | 25 s |

Flash (everyone's suit blink) and the infusion core are not part of his
kit and are left out here.
