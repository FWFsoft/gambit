# Isaac, the Beacon: kit sheet

**Status:** built, needs review (2026-12-03). Playable in training and pack
trials, with Mixamo animation for his moves. Names and tooltips are working
copy for a human's pass, as with Volgore and Zephyr. Numbers are starting
points for a playtest.

## The idea

Isaac is the Winger who heals in **big, slow, deliberate pieces**, inspired
by WoW's Holy Paladin but built around what that spec lost:

- **Thick heals.** Few heals, each one a commitment. A Benediction is half a
  health bar on a 2.5 second cast; the crew sees it coming.
- **Clutch saves on long cooldowns.** Sanctuary, Last Light, Martyr's Vow,
  Intercession and Answered Prayer are powerful and scarce: spend them all on
  one ally and there is nothing left for the next.
- **A beacon you play, not one you set and forget.** His lantern stores what
  he pours into it, and Kindle (off the global cooldown, even mid-cast)
  throws it open over everyone in its light. It is how he saves someone
  other than the ally he is casting on.

Every global cooldown is a choice of three useful things: heal someone now,
store it in the lantern, or fight (Palm) to build Devotion, which makes
his next Benediction fast.

**Permadeath.** A hero at 0 health is dead for the rest of the run; nobody
stands a body up. Rekindle is the one way back, once per crewmate.

## Resources

| Resource | Range | How it moves |
| --- | --- | --- |
| **Mana** | 0-100 | Regen 2/s in combat, 8/s out. Palm +4 on an ally, +2 on an enemy; Intercession and Martyr's Vow give back half the damage he takes for them. |
| **Devotion** | 0-5 | Palm +0.34 an enemy hit; Mending pulse +0.25; Hallowing pulse on a hurt ally +0.5. Benediction spends it all. |
| **Light** | 0-225 | Overheal from any of his heals; heals cast at the lantern store whole. Kindle spends it. |

Devotion shortens Benediction's cast by 20% a point; at 5 it is instant.

## Buttons

| Key | Ability | Cast | Mana | Cooldown | What it does |
| --- | --- | --- | --- | --- | --- |
| Auto | **Palm of Light** | - | +1.5 | 0.8 s | Open-handed strike of light (a Winger: no base damage, counts for infusions). On an ally: 4% heal. |
| Q | **Benediction** | 2.5 s | 4 | GCD | Half the target's health. Devotion shortens the cast; Grace halves it. On the lantern: stores 75 Light and smites every enemy in its light for 25 (his bread and butter in a fight; cheap enough to cast all fight). |
| W | **Mending** | 1.2 s | 10 | GCD | Cast only into the lantern, wherever the cursor is, and only one at a time (2026-12-10). The next Kindle puts Mending on every ally it reaches: light on them for 10 s, on landing and each second a 2% heal, cleanses their debuffs, +0.25 Devotion. (Grace, from a Mending cast on an ally, no longer comes up.) |
| E | **Hallowing** | instant | 3 | GCD, 2 charges (5 s each) | 5 pulses of 4% over 10 s. Pulses on a hurt ally give Devotion. Two can be out at once. |
| Shift+Q | **Rekindle** (battle rez) | 2 s | 20 | 60 s | Raise a dead crewmate he reaches, or one the lantern's light falls on. They rise with 40% health plus all the lantern's Light, Soul Spent: no battle rez works on them again this run. (Replaced Ray of Benevolence, 2026-12-09.) |
| Shift+W | **Sanctuary** | - | 8 | 45 s | 4 s of no damage on an ally (a huge shield), or stored in the lantern. |
| Shift+E | **Martyr's Vow** | - | 5 | 60 s | For 8 s he takes 30% of the damage dealt to an ally. |
| R | **Dawn** | - | 15 | 120 s | 10 s: Devotion held full; every heal also gives 30% of it to everyone in the lantern's light. |
| D | **Kindle** | off GCD, mid-cast | 0 | 2.5 s | Everyone in the lantern's light is healed by its Light, and every enemy in it burns for 20% of the Light; a stored Sanctuary, Last Light or Mending lands on each ally. |
| F | **Lantern** | off GCD, mid-cast | 0 | 1.5 s | Set the lantern on an ally near the cursor, or on the ground. It starts on his back. |
| Shift+R | **Last Light** | - | 0 | 180 s | Instantly heal an ally to full, or store it in the lantern. |
| Shift+D | **Answered Prayer** | off GCD, mid-cast | 0 | 20 s | Arms the heal he is casting: if its target would die before it lands, it lands at once and they live. |
| Shift+F | **Intercession** | - | 5 | 30 s | Leap to an ally; the next hit on them worth 10%+ of their health is his. |

**Targeting.** A heal goes to what is hovered: a crewmate's body or crew
frame within 480, else the lantern if the cursor is on it (only while it
stands on the ground), else the selected crewmate, else himself. Never "the
ally nearest the cursor". Rekindle targets a dead crewmate the same way.
The lantern holds one stored cooldown at a time.

**Lantern light:** 380 around it, lying flat, so 190 up and down (330 until 2026-12-24). Its Light cap (225, was 150 until 2026-12-10) is about two thirds of a Defender's
bar, given to everyone in the light.

## A fight with him

1. Set the lantern on the Defender (or on the ground where the crew will
   stand). Hallowing on the Defender before the pull.
2. Palm (on allies between casts, on the pack in a lull): Devotion builds,
   mana comes back.
3. A spike: Mending (Grace, cleanse), then a fast Benediction. If the next
   blow could kill them, Answered Prayer mid-cast.
4. Benediction's overheal fills the lantern. When the pack's damage spreads
   onto everyone, Kindle, still casting on the Defender.
5. The big cooldowns are the "who gets it" decisions: Last Light on the one
   dying, or into the lantern for everyone; Sanctuary the same.
6. Dawn for the worst stretch: every heal is instant and shared.

## Differences from the conversation

- **Answered Prayer** has one 20 s cooldown, not two charges. Charges can
  come later if it feels stingy.
- **Sanctuary** is a shield three times the ally's health for 4 s: in effect
  no damage, and it shows as hatched health on every frame.
- **Purify** folded into Mending's cleanse.
- **Hallowing** is one per ally (a new one on the same ally replaces it).
- **Targeting:** heals go to the crewmate whose body or crew frame is under
  the cursor, else the lantern under the cursor, else the selected
  crewmate, else Isaac himself. Never "the ally nearest the cursor".
- **Lifeline, the Blessing and Flash of Sanctity are gone.** Rocks no longer
  light up for him.

## Art

Idle, hit and death keep his hand-keyed motion: the open-palm stance is his
outline (silhouette.py). His moves are his own: he and Zephyr were once cut
from the same Mixamo magic pack, with ten moves on the same take and window,
and read as the same caster. Now neither shares a take with the other. Isaac
moves like a paladin and a priest: big, two-handed, deliberate, and he prays
through the long heal. Three keyed moves made for him come back (Ray,
Kindle, Answered Prayer). The takes are retargeted onto him
(`art/models/mocap/Isaac_*.json`, `tools/sprite_forge/actors/isaac.py`
`MOCAP_KIT`).

| Clip | Move | Motion |
| --- | --- | --- |
| run | moving | Mixamo Slow Run: upright, a long stride (was a keyed jog that read as sliding) |
| palm | Palm of Light | Casting Spell, the throw |
| cast (loop) | W, E winding up | Magic Spell Casting, one hand held out (a seamless stretch) |
| benediction_cast (loop) | Q winding up | Praying, standing and swaying |
| benediction | Benediction | Two Hand Spell Casting |
| mending | Mending | Magic Heal |
| hallowing | Hallowing | Sword And Shield Casting: a hand raised overhead |
| sanctuary | Sanctuary | Sword And Shield Power Up |
| vow | Martyr's Vow | Sword And Shield Block: braced |
| dawn | Dawn | Wide Arm Spell Casting: arms flung wide |
| last_light | Last Light | Spell Casting (resurrection) |
| ray | Ray of Benevolence | keyed: a two-palm push |
| kindle | Kindle | keyed: hands at the heart, then arms flung wide |
| prayer | Answered Prayer | keyed: a raised hand comes down in blessing |
| lantern | Lantern | Standing Idle To Crouch: sets it down |
| intercession | Intercession | Standing Jump Running |

Icons: `assets/ui/abilities/isaac_*.png` (paths are in the kit; the files
come from the human's icon sheet).
