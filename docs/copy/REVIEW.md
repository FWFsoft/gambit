# Copy review sheet (#85)

Every player-facing string the game reads from `assets/text/en.txt`,
with where it shows and a flag where it may need a human's pen. The
flags are suggestions; nothing here has been reworded. To change a
string, edit `assets/text/en.txt` (keep every `{placeholder}`), then
run `ctest -R Text`. Regenerate this sheet with
`python3 tools/text/review_sheet.py`.

**1313 strings, 163 flagged.**

| Key | Where it shows | Text | Flag |
|---|---|---|---|
| `genus.none` | Genus names: suit, tooltips, scoreboard | None |  |
| `genus.venoxarid` | Genus names: suit, tooltips, scoreboard | Venoxarid |  |
| `genus.cerebrian` | Genus names: suit, tooltips, scoreboard | Cerebrian |  |
| `genus.frigidariant` | Genus names: suit, tooltips, scoreboard | Frigidariant |  |
| `genus.magnarok` | Genus names: suit, tooltips, scoreboard | Magnarok |  |
| `tree.offense` | Suit tree names | Offense |  |
| `tree.defense` | Suit tree names | Defense |  |
| `tree.mobility` | Suit tree names | Mobility |  |
| `tree.genealogy` | Suit tree names | Genealogy |  |
| `grade.1` | Infusion grade names | Raw |  |
| `grade.2` | Infusion grade names | Refined |  |
| `grade.3` | Infusion grade names | Exalted |  |
| `archetype.defender` | Role names: character select, HUD | Defender |  |
| `archetype.striker` | Role names: character select, HUD | Striker |  |
| `archetype.winger` | Role names: character select, HUD | Winger |  |
| `archetype.playmaker` | Role names: character select, HUD | Playmaker |  |
| `status.poison` | Crown tooltip (status names) | Poison |  |
| `status.expose` | Crown tooltip (status names) | Expose |  |
| `status.slow` | Crown tooltip (status names) | Slow |  |
| `status.wound` | Crown tooltip (status names) | Wound |  |
| `status.haste` | Crown tooltip (status names) | Haste |  |
| `status.sharpened` | Crown tooltip (status names) | Sharpened |  |
| `status.fortified` | Crown tooltip (status names) | Fortified |  |
| `status.empowered` | Crown tooltip (status names) | Empowered |  |
| `crown.listen` | Crown item tooltip | When an enemy within {radius} gets {status} from anyone, you gain {buff} (1 per {genus} Crown, up to {max} at once) | Long: the tooltip runs to three or four lines with Share and Throne. |
| `crown.share` | Crown item tooltip | . Share: the ally who applied it gains {buff} |  |
| `crown.throne` | Crown item tooltip | . Throne: every {seconds} s, allies within {radius} are raised to your {buff} |  |
| `part.scaled` | Infusion part names and effects (pack tooltips) | {amount} ({archetype} x{mult}) | Jargon: 'x1.25' role multiplier. |
| `enemy.venoxarid_grunt` | Enemy name on the target plate / boss bar | Venoxarid Grunt |  |
| `enemy.venomire` | Enemy name on the target plate / boss bar | Venomire |  |
| `enemy.serpentide` | Enemy name on the target plate / boss bar | Serpentide |  |
| `enemy.psymite` | Enemy name on the target plate / boss bar | Psymite |  |
| `enemy.cerebrax` | Enemy name on the target plate / boss bar | Cerebrax |  |
| `enemy.synaptogon` | Enemy name on the target plate / boss bar | Synaptogon |  |
| `enemy.glacili` | Enemy name on the target plate / boss bar | Glacili |  |
| `enemy.cryothor` | Enemy name on the target plate / boss bar | Cryothor |  |
| `enemy.frosthulm` | Enemy name on the target plate / boss bar | Frosthulm |  |
| `enemy.emberclad` | Enemy name on the target plate / boss bar | Emberclad |  |
| `enemy.pyroclast` | Enemy name on the target plate / boss bar | Pyroclast |  |
| `enemy.lavaforge` | Enemy name on the target plate / boss bar | Lavaforge |  |
| `enemy.the_matriarch` | Enemy name on the target plate / boss bar | The Matriarch |  |
| `enemy.venoxarid_grandma` | Enemy name on the target plate / boss bar | Venoxarid Grandma |  |
| `enemy.venoxarid_kid` | Enemy name on the target plate / boss bar | Venoxarid Kid |  |
| `enemy.venoxarid_businessman` | Enemy name on the target plate / boss bar | Venoxarid Businessman |  |
| `enemy.venoxarid_juggernaut` | Enemy name on the target plate / boss bar | Venoxarid Juggernaut |  |
| `enemy.venoxarid_behemoth` | Enemy name on the target plate / boss bar | Venoxarid Behemoth |  |
| `enemy.venoxarid_channeler` | Enemy name on the target plate / boss bar | Venoxarid Channeler |  |
| `enemy.venoxarid_diver` | Enemy name on the target plate / boss bar | Venoxarid Diver |  |
| `enemy.venoxarid_warden` | Enemy name on the target plate / boss bar | Venoxarid Warden |  |
| `enemy.withered_prisoner` | Enemy name on the target plate / boss bar | Withered prisoner |  |
| `enemy.venoxarid_bruiser` | Enemy name on the target plate / boss bar | Venoxarid Bruiser |  |
| `enemy.hex_totem` | Enemy name on the target plate / boss bar | Hex totem |  |
| `enemy.magnarok_burner` | Enemy name on the target plate / boss bar | Magnarok Burner |  |
| `kit.eliana.title` | Character select sheet, action bar tooltips | the Witch |  |
| `kit.eliana.passive.name` | Character select sheet, action bar tooltips | Catharsis |  |
| `kit.eliana.passive.desc` | Character select sheet, action bar tooltips | Damage dealt to nearby Weakened foes heals you and overflows to nearby allies. |  |
| `kit.eliana.ability0.name` | Character select sheet, action bar tooltips | Hex |  |
| `kit.eliana.ability0.desc` | Character select sheet, action bar tooltips | Apply Weakened in a small area around your target. |  |
| `kit.eliana.ability1.name` | Character select sheet, action bar tooltips | Weft and Weave |  |
| `kit.eliana.ability1.desc` | Character select sheet, action bar tooltips | Hold to widen the area. Anchor and Empower allies and make foes Vulnerable. |  |
| `kit.eliana.ability2.name` | Character select sheet, action bar tooltips | Unmake |  |
| `kit.eliana.ability2.desc` | Character select sheet, action bar tooltips | Corrupt a foe's buffs and spread its debuffs to nearby enemies. |  |
| `kit.eliana.ability3.name` | Character select sheet, action bar tooltips | Sanctuary Totem |  |
| `kit.eliana.ability3.desc` | Character select sheet, action bar tooltips | Place a totem at the cursor. Allies can carry it for Haste. Recast to teleport to it and reclaim it. |  |
| `kit.fagan.title` | Character select sheet, action bar tooltips | Purveyor of Relics |  |
| `kit.fagan.passive.name` | Character select sheet, action bar tooltips | Curator |  |
| `kit.fagan.passive.desc` | Character select sheet, action bar tooltips | Start as a Playmaker. The Time Crystal makes you a Winger, the Horn a Defender, and Living Metal a Striker. Retired relics recover independently. |  |
| `kit.fagan.ability0.name` | Character select sheet, action bar tooltips | Pocket Knife |  |
| `kit.fagan.ability0.desc` | Character select sheet, action bar tooltips | Tag foes with Expose. |  |
| `kit.fagan.ability1.name` | Character select sheet, action bar tooltips | Activate Relic |  |
| `kit.fagan.ability1.desc` | Character select sheet, action bar tooltips | Release for Time Crystal. While holding, primary selects the Crystal, Q the Horn, and Shift Living Metal. These chords also switch active relics. |  |
| `kit.fagan.ability2.name` | Character select sheet, action bar tooltips | Relic Release |  |
| `kit.fagan.ability2.desc` | Character select sheet, action bar tooltips | Trigger the active relic and retire it. |  |
| `kit.fagan.ability3.name` | Character select sheet, action bar tooltips | Pocket Sand |  |
| `kit.fagan.ability3.desc` | Character select sheet, action bar tooltips | Expose, Slow, and briefly Stun foes in a cone. |  |
| `kit.gravon.title` | Character select sheet, action bar tooltips | the Undying Blade |  |
| `kit.gravon.passive.name` | Character select sheet, action bar tooltips | Soulblade |  |
| `kit.gravon.passive.desc` | Character select sheet, action bar tooltips | Gravon is the blade; the man is its host, with his own health. When the host falls the blade lies exposed for 15s (-1s per nearby enemy death), then raises him. An ally who touches the blade carries it safely on their back. | Number in the text, not filled from the code. Long tooltip (223 chars). |
| `kit.gravon.ability0.name` | Character select sheet, action bar tooltips | Titan's Slash |  |
| `kit.gravon.ability0.desc` | Character select sheet, action bar tooltips | A slow, heavy, flat swing through the whole half-circle in front of him. The first heaves the blade off his back. |  |
| `kit.gravon.ability1.name` | Character select sheet, action bar tooltips | Ravager's Edge |  |
| `kit.gravon.ability1.desc` | Character select sheet, action bar tooltips | Hold, rooted: throw the blade over into a wide area ahead; its weight drags him down after it, and he must heave it out again. Full charge grants Sharpened and a guaranteed critical hit. |  |
| `kit.gravon.ability2.name` | Character select sheet, action bar tooltips | Fury of the Blade |  |
| `kit.gravon.ability2.desc` | Character select sheet, action bar tooltips | Gain Empowered and Haste. While either is active, hits reduce Blade Rush's cooldown. |  |
| `kit.gravon.ability3.name` | Character select sheet, action bar tooltips | Blade Rush |  |
| `kit.gravon.ability3.desc` | Character select sheet, action bar tooltips | Slide forward, then stab the first enemy ahead. |  |
| `kit.isaac.title` | Character select sheet, action bar tooltips | the Beacon |  |
| `kit.isaac.passive.name` | Character select sheet, action bar tooltips | Beacon |  |
| `kit.isaac.passive.desc` | Character select sheet, action bar tooltips | Healing past full pours into your lantern as Light, up to its capacity. Kindle sets it free. |  |
| `kit.isaac.ability0.name` | Character select sheet, action bar tooltips | Palm of Light |  |
| `kit.isaac.ability0.desc` | Character select sheet, action bar tooltips | Auto-attack: an open-handed strike of light. Restores a little mana and builds Devotion. On an ally, a small heal. |  |
| `kit.isaac.ability1.name` | Character select sheet, action bar tooltips | Benediction |  |
| `kit.isaac.ability1.desc` | Character select sheet, action bar tooltips | Cast: a great blessing on one ally, healing half their health. Devotion shortens the cast; at full Devotion it is instant. Healing past full pours into your lantern. Cast on your lantern: stores 75 Light, and smites every enemy in its light for 25. | Number in the text, not filled from the code. Long tooltip (248 chars). |
| `kit.isaac.ability2.name` | Character select sheet, action bar tooltips | Mending |  |
| `kit.isaac.ability2.desc` | Character select sheet, action bar tooltips | Cast into your lantern, one at a time: your next Kindle puts Mending on everyone it reaches, light that stays on them for 10 sec. Every second it heals a little, cleanses their debuffs and builds Devotion. | Number in the text, not filled from the code. |
| `kit.isaac.ability3.name` | Character select sheet, action bar tooltips | Hallowing |  |
| `kit.isaac.ability3.desc` | Character select sheet, action bar tooltips | Instant, 2 charges (one back every 5 sec): blesses an ally with light that heals over 10 sec. Each pulse on a hurt ally builds Devotion; pulses on a healthy one fill your lantern instead. | Number in the text, not filled from the code. |
| `kit.isaac.ability5.name` | Character select sheet, action bar tooltips | Rekindle |  |
| `kit.isaac.ability5.desc` | Character select sheet, action bar tooltips | Battle rez. Raise a fallen crewmate you can reach, or one the lantern's light falls on. They rise with 40% health plus all the lantern's Light, and their soul is spent: no battle rez works on them again this run. 2 sec cast. | Number in the text, not filled from the code. Long tooltip (224 chars). |
| `kit.isaac.ability5.short` | Character select sheet, action bar tooltips | Rekindle |  |
| `kit.isaac.ability6.name` | Character select sheet, action bar tooltips | Sanctuary |  |
| `kit.isaac.ability6.desc` | Character select sheet, action bar tooltips | An ally takes no damage for 4 sec. Cast it on your lantern to store it for Kindle. | Number in the text, not filled from the code. |
| `kit.isaac.ability7.name` | Character select sheet, action bar tooltips | Martyr's Vow |  |
| `kit.isaac.ability7.desc` | Character select sheet, action bar tooltips | For 8 sec, you take 30% of the damage dealt to an ally. Half of what you take for them comes back as mana. | Number in the text, not filled from the code. |
| `kit.isaac.ability7.short` | Character select sheet, action bar tooltips | Martyr's Vow |  |
| `kit.isaac.ability8.name` | Character select sheet, action bar tooltips | Dawn |  |
| `kit.isaac.ability8.desc` | Character select sheet, action bar tooltips | For 10 sec, your Devotion stays full, and every heal you land also heals everyone in your lantern's light. | Number in the text, not filled from the code. |
| `kit.isaac.ability10.name` | Character select sheet, action bar tooltips | Kindle |  |
| `kit.isaac.ability10.desc` | Character select sheet, action bar tooltips | Off the global cooldown, even mid-cast: throw open your lantern. Its Light heals everyone in its light and burns every enemy in it for a fifth as much. A stored Sanctuary, Last Light or Mending lands on each ally. |  |
| `kit.isaac.ability11.name` | Character select sheet, action bar tooltips | Lantern |  |
| `kit.isaac.ability11.desc` | Character select sheet, action bar tooltips | Off the global cooldown, even mid-cast: set your lantern on an ally or the ground. Press again to move it. It stores your overflowing healing as Light. A Benediction cast on it smites the enemies in its light. |  |
| `kit.isaac.ability12.name` | Character select sheet, action bar tooltips | Last Light |  |
| `kit.isaac.ability12.desc` | Character select sheet, action bar tooltips | Instantly heal an ally to full. Cast it on your lantern to store it for Kindle. |  |
| `kit.isaac.ability13.name` | Character select sheet, action bar tooltips | Answered Prayer |  |
| `kit.isaac.ability13.desc` | Character select sheet, action bar tooltips | Off the global cooldown, mid-cast: arm the heal you are casting. If its target would die before it lands, it lands at once and they live. |  |
| `kit.isaac.ability13.short` | Character select sheet, action bar tooltips | Answered Prayer |  |
| `kit.isaac.ability14.name` | Character select sheet, action bar tooltips | Intercession |  |
| `kit.isaac.ability14.desc` | Character select sheet, action bar tooltips | Leap to an ally and take the next heavy hit meant for them. Half of that hit comes back as mana. |  |
| `kit.jeff.title` | Character select sheet, action bar tooltips | G3F-0427, the Recycler Bot | Number in the text, not filled from the code. |
| `kit.jeff.passive.name` | Character select sheet, action bar tooltips | Biomass Reactor |  |
| `kit.jeff.passive.desc` | Character select sheet, action bar tooltips | Each stack of Resonance (up to 10) makes G3F 3% faster and its damage 5% higher. Resonance fades 20s after the last harvest. | Number in the text, not filled from the code. |
| `kit.jeff.ability0.name` | Character select sheet, action bar tooltips | Thermal Disassembly |  |
| `kit.jeff.ability0.desc` | Character select sheet, action bar tooltips | A cutting beam that damages the first enemy in line. Firing builds heat; at full heat it overheats and must reload. Heat drains when not firing. |  |
| `kit.jeff.ability0.short` | Character select sheet, action bar tooltips | Thermal Beam |  |
| `kit.jeff.ability1.name` | Character select sheet, action bar tooltips | Acquire Biomass |  |
| `kit.jeff.ability1.desc` | Character select sheet, action bar tooltips | Hold, then release: vacuum up the remains of slain enemies around you, +1 Resonance each. Hold longer to reach farther. Any enemy killed by anyone leaves remains for 12s. | Number in the text, not filled from the code. |
| `kit.jeff.ability1.short` | Character select sheet, action bar tooltips | Acquire Biomass |  |
| `kit.jeff.ability2.name` | Character select sheet, action bar tooltips | Reverse of Installation |  |
| `kit.jeff.ability2.desc` | Character select sheet, action bar tooltips | Fire a wide, piercing beam of radiation that damages every enemy in its line. Discharges all Resonance: +16 damage per stack. | Number in the text, not filled from the code. |
| `kit.jeff.ability2.short` | Character select sheet, action bar tooltips | Reverse Install |  |
| `kit.jeff.ability3.name` | Character select sheet, action bar tooltips | They See Me Rollin' |  |
| `kit.jeff.ability3.desc` | Character select sheet, action bar tooltips | Reassemble the legs into tank treads: double base run speed and +2 Haste. Press again, or use Acquire Biomass, to stand back up on legs. | Number in the text, not filled from the code. |
| `kit.jeff.ability3.short` | Character select sheet, action bar tooltips | Rollin' |  |
| `kit.kade.title` | Character select sheet, action bar tooltips | the Prism |  |
| `kit.kade.passive.name` | Character select sheet, action bar tooltips | Prismatic Advantage |  |
| `kit.kade.passive.desc` | Character select sheet, action bar tooltips | Deploys reflective prismatic mirrors that remain active until destroyed or replaced (maximum 3 active). | Number in the text, not filled from the code. |
| `kit.kade.ability0.name` | Character select sheet, action bar tooltips | Refracting Shot |  |
| `kit.kade.ability0.desc` | Character select sheet, action bar tooltips | Auto-attack: plant, shoot (a short Stun), hop. An enemy no mirror reaches: leap in and slam a mirror at its feet first, then shoot the mirror into it for a longer Stun. On one of your mirrors: the shot carries on from it to the nearest enemy. Attack-move (A, then LMB) sets a mirror where you choose. Mirrors turn anything that strikes them out of their glass and are joined by a barrier of light (Knockback, +1 Expose). 3 mirror charges, each back 12s after use. | Number in the text, not filled from the code. Long tooltip (463 chars). |
| `kit.kade.ability0.short` | Character select sheet, action bar tooltips | Refract Shot |  |
| `kit.kade.ability1.name` | Character select sheet, action bar tooltips | Focused Blast |  |
| `kit.kade.ability1.desc` | Character select sheet, action bar tooltips | Hold: charge an optic blast from the visor and release it toward the target. Its reach, width and knockback grow with the charge. Full charge also Stuns for 1s. | Number in the text, not filled from the code. |
| `kit.kade.ability1.short` | Character select sheet, action bar tooltips | Focused Blast |  |
| `kit.kade.ability2.name` | Character select sheet, action bar tooltips | Full Release |  |
| `kit.kade.ability2.desc` | Character select sheet, action bar tooltips | Remove your beam limiters for 3s: a huge beam you aim freely, turned by every mirror it strikes. Everything it strikes is Stunned. Afterwards you are spent: rooted for a moment. | Number in the text, not filled from the code. |
| `kit.kade.ability2.short` | Character select sheet, action bar tooltips | Full Release |  |
| `kit.kade.ability3.name` | Character select sheet, action bar tooltips | Mirror Step |  |
| `kit.kade.ability3.desc` | Character select sheet, action bar tooltips | Leave a mirror where you stand and teleport through the mirror nearest the target. |  |
| `kit.kade.ability3.short` | Character select sheet, action bar tooltips | Mirror Step |  |
| `kit.lilith.passive.name` | Character select sheet, action bar tooltips | Original Sin |  |
| `kit.lilith.passive.desc` | Character select sheet, action bar tooltips | Nearby allies gain Mend when they damage a foe with a debuff. |  |
| `kit.lilith.ability0.name` | Character select sheet, action bar tooltips | Serpent's Whisper |  |
| `kit.lilith.ability0.desc` | Character select sheet, action bar tooltips | Heal the lowest-health ally in a cone and make foes in it Vulnerable. |  |
| `kit.lilith.ability1.name` | Character select sheet, action bar tooltips | Forbidden Fruit |  |
| `kit.lilith.ability1.desc` | Character select sheet, action bar tooltips | Hold to widen the ritual. Grant Mend and Blessed to allies and Weaken and Curse foes. |  |
| `kit.lilith.ability2.name` | Character select sheet, action bar tooltips | The Lovers |  |
| `kit.lilith.ability2.desc` | Character select sheet, action bar tooltips | Bond to an ally to share received healing. Recast to Corrupt foes along the bond and break it. |  |
| `kit.lilith.ability3.name` | Character select sheet, action bar tooltips | Veil of Night |  |
| `kit.lilith.ability3.desc` | Character select sheet, action bar tooltips | Move unseen and untargetable, leaving a trail that hides allies and Slows foes. Grant Mend when you reappear. |  |
| `kit.miles.title` | Character select sheet, action bar tooltips | the Hacker |  |
| `kit.miles.passive.name` | Character select sheet, action bar tooltips | Flow State |  |
| `kit.miles.passive.desc` | Character select sheet, action bar tooltips | Type without mistakes to build a streak. Every 10 clean keys make each keystroke 5% stronger, up to 25%. A typo resets it, and so does pressing Q and typing something else. | Number in the text, not filled from the code. |
| `kit.miles.ability0.name` | Character select sheet, action bar tooltips | ping |  |
| `kit.miles.ability0.desc` | Character select sheet, action bar tooltips | Right-click an enemy for a little damage, or an ally for a small heal. Keeps Flow State from fading. The last enemy you pinged is ready on F. |  |
| `kit.miles.ability1.name` | Character select sheet, action bar tooltips | save |  |
| `kit.miles.ability1.desc` | Character select sheet, action bar tooltips | Every correct key heals an ally a little, anywhere. Enter: a big heal. |  |
| `kit.miles.ability2.name` | Character select sheet, action bar tooltips | patch |  |
| `kit.miles.ability2.desc` | Character select sheet, action bar tooltips | Every correct key shields a nearby ally. Enter: a firewall that eats their next big hit. |  |
| `kit.miles.ability3.name` | Character select sheet, action bar tooltips | kill |  |
| `kit.miles.ability3.desc` | Character select sheet, action bar tooltips | Every correct key runs an ally's debuff down and heals a little. Enter: removes a debuff. |  |
| `kit.miles.ability5.name` | Character select sheet, action bar tooltips | -f force |  |
| `kit.miles.ability5.desc` | Character select sheet, action bar tooltips | Your next command does more. |  |
| `kit.miles.ability5.short` | Character select sheet, action bar tooltips | -f |  |
| `kit.miles.ability6.name` | Character select sheet, action bar tooltips | -r recursive |  |
| `kit.miles.ability6.desc` | Character select sheet, action bar tooltips | Your next command also reaches others near its target. |  |
| `kit.miles.ability6.short` | Character select sheet, action bar tooltips | -r |  |
| `kit.miles.ability7.name` | Character select sheet, action bar tooltips | -l loop |  |
| `kit.miles.ability7.desc` | Character select sheet, action bar tooltips | Your next command runs again 4 seconds later. | Number in the text, not filled from the code. |
| `kit.miles.ability7.short` | Character select sheet, action bar tooltips | -l |  |
| `kit.miles.ability8.name` | Character select sheet, action bar tooltips | Lock In |  |
| `kit.miles.ability8.desc` | Character select sheet, action bar tooltips | For 8 seconds every key you press heals every ally. Commands run the moment they are typed and have no cooldowns. Up brings back your last line, / searches older ones. | Number in the text, not filled from the code. |
| `kit.miles.ability10.name` | Character select sheet, action bar tooltips | ssh |  |
| `kit.miles.ability10.desc` | Character select sheet, action bar tooltips | Every correct key speeds up you and a nearby ally. Enter: teleport to them. |  |
| `kit.miles.ability11.name` | Character select sheet, action bar tooltips | breach |  |
| `kit.miles.ability11.desc` | Character select sheet, action bar tooltips | Every correct key damages a nearby enemy and cracks its defenses. Enter: the crew deals much more damage to it. While it cools down, ddos is a burst of damage with no cooldown. |  |
| `kit.miles.ability12.name` | Character select sheet, action bar tooltips | sudo |  |
| `kit.miles.ability12.desc` | Character select sheet, action bar tooltips | Your next command runs even if it is on cooldown. |  |
| `kit.miles.ability13.name` | Character select sheet, action bar tooltips | -b logic bomb |  |
| `kit.miles.ability13.desc` | Character select sheet, action bar tooltips | Your next command also blasts the enemies around its target. |  |
| `kit.miles.ability13.short` | Character select sheet, action bar tooltips | -b |  |
| `kit.miles.ability14.name` | Character select sheet, action bar tooltips | \| pipe |  |
| `kit.miles.ability14.desc` | Character select sheet, action bar tooltips | Run a second command with the same Enter. |  |
| `kit.miles.ability14.short` | Character select sheet, action bar tooltips | \| |  |
| `kit.mina.title` | Character select sheet, action bar tooltips | the Professional |  |
| `kit.mina.passive.name` | Character select sheet, action bar tooltips | Not the Goalie |  |
| `kit.mina.passive.desc` | Character select sheet, action bar tooltips | Explosions going off near Mina grant her +1 Fortified. | Number in the text, not filled from the code. |
| `kit.mina.ability0.name` | Character select sheet, action bar tooltips | Boot Shot |  |
| `kit.mina.ability0.desc` | Character select sheet, action bar tooltips | Auto-attack. A mini ball that explodes on contact. It never takes your ball. |  |
| `kit.mina.ability1.name` | Character select sheet, action bar tooltips | Kick |  |
| `kit.mina.ability1.desc` | Character select sheet, action bar tooltips | Costs 25 energy. Kick your ball at the enemy nearest the cursor. It bounces off 3 heads, +1 Heat each, and comes back to you. Kick it as it lands for a Perfect Kick: faster, one more head, +1 Heat, harder, and 15 energy back. The Big One goes first when it is at your feet. Without a ball: a mini ball that explodes in a small area. | Number in the text, not filled from the code. Long tooltip (332 chars). |
| `kit.mina.ability2.name` | Character select sheet, action bar tooltips | Stick |  |
| `kit.mina.ability2.desc` | Character select sheet, action bar tooltips | A ball flies to one enemy and rides it: +1 Heat every 1.5 sec, and its blast grows 10% a second (up to 60%) until you set it off. The Big One goes first when it is at your feet. Without a ball: a mini sticky bomb that pops after 1 sec. | Number in the text, not filled from the code. Long tooltip (235 chars). |
| `kit.mina.ability3.name` | Character select sheet, action bar tooltips | Detonate |  |
| `kit.mina.ability3.desc` | Character select sheet, action bar tooltips | Set your ball off wherever it is: damage and radius grow with its Heat, and with Stick's ramp. At 10 Heat it is a Golazo: allies close by are Empowered. A new ball forms at your feet, cold. | Number in the text, not filled from the code. |
| `kit.mina.ability5.name` | Character select sheet, action bar tooltips | Penalty |  |
| `kit.mina.ability5.desc` | Character select sheet, action bar tooltips | Cast: an execute. 30 + 12 per Heat on one enemy, x2.5 below 40% health; your ball's Heat is not spent. With the ball at your feet it goes in and stays on the target. Your next Detonate or Big One that catches that target within 4 sec is an execute on every enemy it hits. Goes to your mark first. | Number in the text, not filled from the code. Long tooltip (296 chars). |
| `kit.mina.ability6.name` | Character select sheet, action bar tooltips | Bicycle Kick |  |
| `kit.mina.ability6.desc` | Character select sheet, action bar tooltips | Off the global cooldown: flip backwards. Your ball stays where you stood, armed, keeping its Heat. Without the ball: a mini mine that pops when an enemy steps on it. |  |
| `kit.mina.ability6.short` | Character select sheet, action bar tooltips | Bicycle |  |
| `kit.mina.ability7.name` | Character select sheet, action bar tooltips | Scatter Shot |  |
| `kit.mina.ability7.desc` | Character select sheet, action bar tooltips | Five balls in a fan, each 10 + 6 per Heat, each going off on the first enemy it meets. Your ball's Heat is not spent. Without a ball: three mini balls. | Number in the text, not filled from the code. |
| `kit.mina.ability7.short` | Character select sheet, action bar tooltips | Scatter |  |
| `kit.mina.ability8.name` | Character select sheet, action bar tooltips | The Big One |  |
| `kit.mina.ability8.desc` | Character select sheet, action bar tooltips | A second ball drops at your feet with its own Heat. Kick and Stick send it first; it comes back like yours. Your blasts near it heat it. Press again to set it off; after 12 sec it goes off by itself. | Number in the text, not filled from the code. |
| `kit.mina.ability8.short` | Character select sheet, action bar tooltips | Big One |  |
| `kit.mina.ability10.name` | Character select sheet, action bar tooltips | Step-over |  |
| `kit.mina.ability10.desc` | Character select sheet, action bar tooltips | Off the global cooldown: a quick dash. Running over your ball takes it, ready for a Perfect Kick. |  |
| `kit.mina.ability11.name` | Character select sheet, action bar tooltips | Mark Your Man |  |
| `kit.mina.ability11.desc` | Character select sheet, action bar tooltips | Off the global cooldown: put a bounty on an enemy for 12 sec (moving it is quick). Your ball and Penalty go to it first. When it dies, allies close by are Empowered and your ball gains 2 Heat. | Number in the text, not filled from the code. |
| `kit.mina.ability11.short` | Character select sheet, action bar tooltips | Mark |  |
| `kit.mina.ability12.name` | Character select sheet, action bar tooltips | In the Zone |  |
| `kit.mina.ability12.desc` | Character select sheet, action bar tooltips | Off the global cooldown. For 10 sec your ball flies faster, every Kick bounces off one more head, and the Perfect window is twice as wide. | Number in the text, not filled from the code. |
| `kit.mina.ability13.name` | Character select sheet, action bar tooltips | Dive |  |
| `kit.mina.ability13.desc` | Character select sheet, action bar tooltips | Off the global cooldown: go down. For 1 sec nothing hurts you, and every enemy forgets you. | Number in the text, not filled from the code. |
| `kit.mina.ability14.name` | Character select sheet, action bar tooltips | Call for It |  |
| `kit.mina.ability14.desc` | Character select sheet, action bar tooltips | Off the global cooldown: every ball of yours that is away comes straight back, hitting every enemy on the way, +1 Heat for each. It keeps its Heat and lands ready for a Perfect Kick. | Number in the text, not filled from the code. |
| `kit.mina.ability14.short` | Character select sheet, action bar tooltips | Call |  |
| `kit.mordryn.title` | Character select sheet, action bar tooltips | the Shadowguard |  |
| `kit.mordryn.passive.name` | Character select sheet, action bar tooltips | Demonic Rage |  |
| `kit.mordryn.passive.desc` | Character select sheet, action bar tooltips | Dealing and taking damage builds Rage. At full Rage, transform into a stronger demon. |  |
| `kit.mordryn.ability0.name` | Character select sheet, action bar tooltips | Shadow Slash |  |
| `kit.mordryn.ability0.desc` | Character select sheet, action bar tooltips | Cleave foes. Guardian kills grant Stealth. Demon form cleaves in a wider arc. |  |
| `kit.mordryn.ability1.name` | Character select sheet, action bar tooltips | Nightfall Strike |  |
| `kit.mordryn.ability1.desc` | Character select sheet, action bar tooltips | Charge a widening cone. In demon form, release a burst around yourself. |  |
| `kit.mordryn.ability2.name` | Character select sheet, action bar tooltips | Midnight Ward |  |
| `kit.mordryn.ability2.desc` | Character select sheet, action bar tooltips | Gain a shield and build extra Rage if hit while shielded. Demon form gains Haste. |  |
| `kit.mordryn.ability3.name` | Character select sheet, action bar tooltips | Phantom Assault |  |
| `kit.mordryn.ability3.desc` | Character select sheet, action bar tooltips | Leap toward a foe and strike through the path. Demon form dashes and strikes in a line. |  |
| `kit.namora.title` | Character select sheet, action bar tooltips | the Dragon Monk |  |
| `kit.namora.passive.name` | Character select sheet, action bar tooltips | Defensive Stance |  |
| `kit.namora.passive.desc` | Character select sheet, action bar tooltips | Close-range hits generate Guard based on nearby enemies. |  |
| `kit.namora.ability0.name` | Character select sheet, action bar tooltips | Expel Soul |  |
| `kit.namora.ability0.desc` | Character select sheet, action bar tooltips | Closed fist strikes and applies Vulnerable. Open hand strikes at range. |  |
| `kit.namora.ability1.name` | Character select sheet, action bar tooltips | Dragon Breath |  |
| `kit.namora.ability1.desc` | Character select sheet, action bar tooltips | Alternate between pushing foes away and drawing foes in. Refresh Rebuke the Infirm. |  |
| `kit.namora.ability2.name` | Character select sheet, action bar tooltips | Rebuke the Infirm |  |
| `kit.namora.ability2.desc` | Character select sheet, action bar tooltips | Closed fist sweeps, Stunning Vulnerable foes. Open hand strikes a line and applies Vulnerable. |  |
| `kit.namora.ability3.name` | Character select sheet, action bar tooltips | Ward the Innocent |  |
| `kit.namora.ability3.desc` | Character select sheet, action bar tooltips | Pass your Guard to the lowest-health nearby ally. |  |
| `kit.nolan.title` | Character select sheet, action bar tooltips | the Prodigy |  |
| `kit.nolan.passive.name` | Character select sheet, action bar tooltips | No guys, I don't need a passive either |  |
| `kit.nolan.passive.desc` | Character select sheet, action bar tooltips | (Okay, I'll take it, that's kind of cool.) Knock-ups and knockbacks last longer for every stack of Expose on the target. |  |
| `kit.nolan.ability0.name` | Character select sheet, action bar tooltips | Look up! Secret Technique: Lower Limb Devastation! |  |
| `kit.nolan.ability0.desc` | Character select sheet, action bar tooltips | A sweeping kick, then a hop backwards. Briefly knocks up everything hit and applies +1 Expose. | Number in the text, not filled from the code. |
| `kit.nolan.ability0.short` | Character select sheet, action bar tooltips | Lower Limb |  |
| `kit.nolan.ability1.name` | Character select sheet, action bar tooltips | [TWIN DRAGON MODE ACTIVATED] Spinning Lotus Crane Tortoise Sky Splitter |  |
| `kit.nolan.ability1.desc` | Character select sheet, action bar tooltips | Hold: kick in a full arc, knocking back everything nearby. +1 Expose. Knockback distance grows with charge. | Number in the text, not filled from the code. |
| `kit.nolan.ability1.short` | Character select sheet, action bar tooltips | Sky Splitter |  |
| `kit.nolan.ability2.name` | Character select sheet, action bar tooltips | Sun Slaying Black-out Kick of the Demon God |  |
| `kit.nolan.ability2.desc` | Character select sheet, action bar tooltips | Kick an airborne foe into the ground. Stuns it and every enemy nearby. If Wade is an ally, he gains Resonance. |  |
| `kit.nolan.ability2.short` | Character select sheet, action bar tooltips | Black-out Kick |  |
| `kit.nolan.ability3.name` | Character select sheet, action bar tooltips | Anime Shit |  |
| `kit.nolan.ability3.desc` | Character select sheet, action bar tooltips | Teleport to where an airborne foe will land. +1 Expose to it. | Number in the text, not filled from the code. |
| `kit.nyx.title` | Character select sheet, action bar tooltips | the Hive Mother |  |
| `kit.nyx.passive.name` | Character select sheet, action bar tooltips | Hive Mother |  |
| `kit.nyx.passive.desc` | Character select sheet, action bar tooltips | Nyx directs a nanite swarm. On an enemy: Silenced, and +1 Dulled and +1 Weakened each second. On an ally: Focused, and +1 Sharpened each second. Cleansing or purging it, or Nyx straying too far, sends it home. Her abilities radiate from her and from the swarm. | Number in the text, not filled from the code. Long tooltip (260 chars). |
| `kit.nyx.ability0.name` | Character select sheet, action bar tooltips | Nanite Swarm |  |
| `kit.nyx.ability0.desc` | Character select sheet, action bar tooltips | Send the swarm to the cursor. It attaches to an enemy or ally there. Enemies that pass through it gain +1 Slow. | Number in the text, not filled from the code. |
| `kit.nyx.ability0.short` | Character select sheet, action bar tooltips | Swarm |  |
| `kit.nyx.ability1.name` | Character select sheet, action bar tooltips | Plague Bringer |  |
| `kit.nyx.ability1.desc` | Character select sheet, action bar tooltips | Hold: a wave of nanites. Enemies gain +2 Weakened, allies +1 Empowered. Up to 3 debuffs on the swarm's target are contaminated onto every enemy hit. | Number in the text, not filled from the code. |
| `kit.nyx.ability2.name` | Character select sheet, action bar tooltips | Nanite Cloud |  |
| `kit.nyx.ability2.desc` | Character select sheet, action bar tooltips | Everything a swarm rides is affected: enemies are Marked, allies gain Stealth. |  |
| `kit.nyx.ability2.short` | Character select sheet, action bar tooltips | Cloud |  |
| `kit.nyx.ability3.name` | Character select sheet, action bar tooltips | Become the Swarm |  |
| `kit.nyx.ability3.desc` | Character select sheet, action bar tooltips | Set down the CRT and ride an enemy or ally as a swarm, taking half the damage dealt to them. Again: stream back to the CRT. |  |
| `kit.nyx.ability3.short` | Character select sheet, action bar tooltips | Swarm Form |  |
| `kit.presidente.title` | Character select sheet, action bar tooltips | the Presidente |  |
| `kit.presidente.passive.name` | Character select sheet, action bar tooltips | The Presidente |  |
| `kit.presidente.passive.desc` | Character select sheet, action bar tooltips | Grappling a foe grants Resonance. With Resonance every move becomes its alternate form. Resonance ends when the foe is thrown, slammed or slips free. |  |
| `kit.presidente.ability0.name` | Character select sheet, action bar tooltips | Lucha Libre |  |
| `kit.presidente.ability0.desc` | Character select sheet, action bar tooltips | Auto-attack: walk up to the enemy and lock it in a tie-up. You both move slowly while you hold it (Resonance: your moves change). |  |
| `kit.presidente.ability1.name` | Character select sheet, action bar tooltips | Pesado |  |
| `kit.presidente.ability1.desc` | Character select sheet, action bar tooltips | Hold: run toward the cursor, building up speed, for as long as you hold it. The first enemy you run into is picked up and carried, which costs you some speed. Let go while carrying to Latigo them straight ahead. |  |
| `kit.presidente.ability2.name` | Character select sheet, action bar tooltips | Grande Cajones |  |
| `kit.presidente.ability2.desc` | Character select sheet, action bar tooltips | A chest chop on one enemy (under the cursor, or your target): it loses its buffs and becomes Vulnerable and Weakened; you gain Fortified. |  |
| `kit.presidente.ability3.name` | Character select sheet, action bar tooltips | El Splash de Rana |  |
| `kit.presidente.ability3.desc` | Character select sheet, action bar tooltips | Leap to the cursor and body-splash. Foes you land on are knocked airborne while you get back up; you are open to anything you missed. Holding a foe: Grande Rana Bomba - land on them for a much bigger slam. |  |
| `kit.stitches.title` | Character select sheet, action bar tooltips | the Stowaway |  |
| `kit.stitches.passive.name` | Character select sheet, action bar tooltips | Flesh Wound |  |
| `kit.stitches.passive.desc` | Character select sheet, action bar tooltips | Each Wound on you increases your direct healing. |  |
| `kit.stitches.ability0.name` | Character select sheet, action bar tooltips | Shrug Off |  |
| `kit.stitches.ability0.desc` | Character select sheet, action bar tooltips | Heal the targeted ally. Healing yourself applies Wound. |  |
| `kit.stitches.ability1.name` | Character select sheet, action bar tooltips | I'll Patch You Up |  |
| `kit.stitches.ability1.desc` | Character select sheet, action bar tooltips | Charge to reach farther and heal more. Leap to an ally and patch them up at the cost of Wound. |  |
| `kit.stitches.ability2.name` | Character select sheet, action bar tooltips | Let Me See That |  |
| `kit.stitches.ability2.desc` | Character select sheet, action bar tooltips | Take a nearby ally's Wound stacks onto yourself. |  |
| `kit.stitches.ability3.name` | Character select sheet, action bar tooltips | Bloody Blur |  |
| `kit.stitches.ability3.desc` | Character select sheet, action bar tooltips | Gain Haste for every Wound currently on you. |  |
| `kit.suds.title` | Character select sheet, action bar tooltips | the Brew Brawler |  |
| `kit.suds.passive.name` | Character select sheet, action bar tooltips | Frothy |  |
| `kit.suds.passive.desc` | Character select sheet, action bar tooltips | When a nearby creature loses Guard it gains Wound for the damage the Guard prevented. |  |
| `kit.suds.ability0.name` | Character select sheet, action bar tooltips | Brew Toss |  |
| `kit.suds.ability0.desc` | Character select sheet, action bar tooltips | Lob a brew. Small splash damage; everything hit gains +3 Guard. | Number in the text, not filled from the code. |
| `kit.suds.ability1.name` | Character select sheet, action bar tooltips | Frothy Cleanse |  |
| `kit.suds.ability1.desc` | Character select sheet, action bar tooltips | Hold: belch in a cone. Cleanses Wound and purges Guard. Allies go Berserk, enemies are Stunned. |  |
| `kit.suds.ability2.name` | Character select sheet, action bar tooltips | Round's On Me! |  |
| `kit.suds.ability2.desc` | Character select sheet, action bar tooltips | Toss six brews in quick succession. Everything splashed is taunted: it fights Suds for 3s. | Number in the text, not filled from the code. |
| `kit.suds.ability3.name` | Character select sheet, action bar tooltips | What's In This Stuff? |  |
| `kit.suds.ability3.desc` | Character select sheet, action bar tooltips | Double Guard and Wound stacks nearby. Allies gain Fortified, enemies gain Weakened. |  |
| `kit.valthor.title` | Character select sheet, action bar tooltips | the Sovereign |  |
| `kit.valthor.passive.name` | Character select sheet, action bar tooltips | The Spare |  |
| `kit.valthor.passive.desc` | Character select sheet, action bar tooltips | Once a run, a killing blow only empties your armor. You step out of a portal in your domain. |  |
| `kit.valthor.ability0.name` | Character select sheet, action bar tooltips | Iron Fist |  |
| `kit.valthor.ability0.desc` | Character select sheet, action bar tooltips | A slow, crushing blow. |  |
| `kit.valthor.ability1.name` | Character select sheet, action bar tooltips | Iron |  |
| `kit.valthor.ability1.desc` | Character select sheet, action bar tooltips | A crushing gauntlet blast at your target. Leaves an Iron sigil orbiting you. You hold three. |  |
| `kit.valthor.ability2.name` | Character select sheet, action bar tooltips | Blood |  |
| `kit.valthor.ability2.desc` | Character select sheet, action bar tooltips | Drain life from your target. Leaves a Blood sigil orbiting you. |  |
| `kit.valthor.ability3.name` | Character select sheet, action bar tooltips | Abyss |  |
| `kit.valthor.ability3.desc` | Character select sheet, action bar tooltips | Lash your target from the void. Leaves an Abyss sigil orbiting you. |  |
| `kit.valthor.ability5.name` | Character select sheet, action bar tooltips | You Will Come to Me |  |
| `kit.valthor.ability5.short` | Character select sheet, action bar tooltips | Portal |  |
| `kit.valthor.ability5.desc` | Character select sheet, action bar tooltips | Open a portal on the ground. Every enemy standing on it falls out of the air into your domain. |  |
| `kit.valthor.ability6.name` | Character select sheet, action bar tooltips | Aegis |  |
| `kit.valthor.ability6.desc` | Character select sheet, action bar tooltips | Swallow the next hit whole. Its strength is kept for your next spell. |  |
| `kit.valthor.ability8.name` | Character select sheet, action bar tooltips | Regent |  |
| `kit.valthor.ability8.desc` | Character select sheet, action bar tooltips | Make an ally the tank. Your domain and all its protection go to them, and every enemy in the fight turns on them. |  |
| `kit.valthor.ability12.name` | Character select sheet, action bar tooltips | The Spare |  |
| `kit.valthor.ability12.short` | Character select sheet, action bar tooltips | Spare |  |
| `kit.valthor.ability12.desc` | Character select sheet, action bar tooltips | Spend three sigils to promise an ally a second life, once a run. Mostly Iron: a huge, brief shield. Mostly Blood: full health that drains away. Mostly Abyss: a quarter of their health and more damage. |  |
| `kit.valthor.ability13.name` | Character select sheet, action bar tooltips | Sovereign Domain |  |
| `kit.valthor.ability13.short` | Character select sheet, action bar tooltips | Domain |  |
| `kit.valthor.ability13.desc` | Character select sheet, action bar tooltips | Send your domain to a new spot. Inside it you take far less damage and nothing can stop you. Outside it you take hits like anyone else. |  |
| `kit.volgore.title` | Character select sheet, action bar tooltips | the Berserker |  |
| `kit.volgore.passive.name` | Character select sheet, action bar tooltips | Pain into Fury |  |
| `kit.volgore.passive.desc` | Character select sheet, action bar tooltips | As your health falls, your damage increases by up to 120%, your attack speed increases by up to 50% (your hits hold for less), and your abilities' Reach extends. | Number in the text, not filled from the code. |
| `kit.volgore.ability0.name` | Character select sheet, action bar tooltips | Chain Lash |  |
| `kit.volgore.ability0.desc` | Character select sheet, action bar tooltips | Strike your target with your chain hook. Gain 5 Fury per hit. Its range does not grow with Reach. | Number in the text, not filled from the code. |
| `kit.volgore.ability1.name` | Character select sheet, action bar tooltips | Blood Price |  |
| `kit.volgore.ability1.desc` | Character select sheet, action bar tooltips | Swing your hook across a cone within Reach, striking each enemy in turn. Spend 8% of your maximum health, gain 20 Fury, and reduce Chain Sweep's cooldown by 1 sec. | Number in the text, not filled from the code. |
| `kit.volgore.ability2.name` | Character select sheet, action bar tooltips | Chain Sweep |  |
| `kit.volgore.ability2.desc` | Character select sheet, action bar tooltips | Whirl your chain once around you, striking each enemy within Reach in turn and generating more threat the lower your health. Gain 10 Fury. Each enemy hit reduces Chain Drag's cooldown by 0.5 sec. | Number in the text, not filled from the code. |
| `kit.volgore.ability3.name` | Character select sheet, action bar tooltips | Reaver's Cleave |  |
| `kit.volgore.ability3.desc` | Character select sheet, action bar tooltips | Spend all Fury: heal a little, leap onto your target and send out a shockwave that heals you for each enemy it hits. Damage and healing increase with Fury spent. Every 10 Fury spent reduces Scar Tissue's cooldown by 1 sec. Requires at least 40 Fury. | Number in the text, not filled from the code. Long tooltip (249 chars). |
| `kit.volgore.ability3.short` | Character select sheet, action bar tooltips | Reaver Cleave |  |
| `kit.volgore.ability5.name` | Character select sheet, action bar tooltips | Chain Drag |  |
| `kit.volgore.ability5.desc` | Character select sheet, action bar tooltips | Pull all enemies in a cone within twice your Reach toward you. |  |
| `kit.volgore.ability6.name` | Character select sheet, action bar tooltips | Scar Tissue |  |
| `kit.volgore.ability6.desc` | Character select sheet, action bar tooltips | Gain a shield for 6 sec. The lower your health, the more damage it absorbs. Holds 2 charges and recharges 1 charge every 15 sec. | Number in the text, not filled from the code. |
| `kit.volgore.ability7.name` | Character select sheet, action bar tooltips | Grit Your Teeth |  |
| `kit.volgore.ability7.desc` | Character select sheet, action bar tooltips | Take 40% less damage for 3 sec. Damage you prevent with this ability generates Fury. | Number in the text, not filled from the code. |
| `kit.volgore.ability7.short` | Character select sheet, action bar tooltips | Grit Teeth |  |
| `kit.volgore.ability8.name` | Character select sheet, action bar tooltips | Into the Red |  |
| `kit.volgore.ability8.desc` | Character select sheet, action bar tooltips | Activate: For 6 sec, quadruple the damage and attack speed bonuses from Pain into Fury and gain lifesteal. While ready: Survive fatal damage and get 6 sec to fill your survival meter. Taking damage, receiving healing, and using Blood Price or Reaver's Cleave fill the meter. Fill it to recover to full health. If time runs out, you die. Both effects share a 90 sec cooldown. | Number in the text, not filled from the code. Long tooltip (374 chars). |
| `kit.volgore.ability8.short` | Character select sheet, action bar tooltips | Into Red |  |
| `kit.volgore.ability10.name` | Character select sheet, action bar tooltips | Gore |  |
| `kit.volgore.ability10.desc` | Character select sheet, action bar tooltips | Wound enemies in a cone within Reach, causing them to bleed. Gain Fury while they bleed. |  |
| `kit.volgore.ability11.name` | Character select sheet, action bar tooltips | Chain Hook |  |
| `kit.volgore.ability11.desc` | Character select sheet, action bar tooltips | Hook one enemy within twice your Reach and taunt it: it fights you for 3s. Pull the enemy to you. If the enemy is too heavy to move, pull yourself to it. | Number in the text, not filled from the code. |
| `kit.volgore.ability12.name` | Character select sheet, action bar tooltips | Berserker's Howl |  |
| `kit.volgore.ability12.desc` | Character select sheet, action bar tooltips | Roar, generating high threat against all enemies within twice your Reach and silencing enemy casters in that area for 4 sec. | Number in the text, not filled from the code. |
| `kit.volgore.ability12.short` | Character select sheet, action bar tooltips | Howl |  |
| `kit.volgore.ability13.name` | Character select sheet, action bar tooltips | Take the Pain |  |
| `kit.volgore.ability13.desc` | Character select sheet, action bar tooltips | Leap to an ally. For 4 sec, you take the damage they would take. | Number in the text, not filled from the code. |
| `kit.volgore.ability14.name` | Character select sheet, action bar tooltips | Open the Veins |  |
| `kit.volgore.ability14.desc` | Character select sheet, action bar tooltips | Spend 25% of your maximum health to gain 50 Fury. Reset the cooldowns of Chain Sweep and Gore. | Number in the text, not filled from the code. |
| `kit.volgore.ability14.short` | Character select sheet, action bar tooltips | Open Veins |  |
| `kit.wade.title` | Character select sheet, action bar tooltips | the Old Head |  |
| `kit.wade.passive.name` | Character select sheet, action bar tooltips | Beat the Count |  |
| `kit.wade.passive.desc` | Character select sheet, action bar tooltips | A lethal hit knocks you down instead. The ref counts to 9, faster for every ally near you, and you get up with 40% health, full gas and the momentum. Once every 180 sec. Punches spend gas. A long round tires you: after 30 sec of fighting, gas comes back slower, punches lose snap and you take more damage. Every punch needs a target. Landing punches and combinations puts you on top; taking hits puts you on the back foot. | Number in the text, not filled from the code. Long tooltip (422 chars). |
| `kit.wade.ability0.name` | Character select sheet, action bar tooltips | Pawing Jab |  |
| `kit.wade.ability0.desc` | Character select sheet, action bar tooltips | A light jab that costs no gas, so a tired Wade can still keep them honest. Never part of a combination, and never breaks one. |  |
| `kit.wade.ability1.name` | Character select sheet, action bar tooltips | Jab |  |
| `kit.wade.ability1.desc` | Character select sheet, action bar tooltips | The 1. Cheap, fast and long. Grants a Footwork charge. On the stool: take the corner's first call. | Number in the text, not filled from the code. |
| `kit.wade.ability2.name` | Character select sheet, action bar tooltips | Cross |  |
| `kit.wade.ability2.desc` | Character select sheet, action bar tooltips | The 2. Your biggest single hit, and it swings the momentum most. On the stool: take the second call. | Number in the text, not filled from the code. |
| `kit.wade.ability3.name` | Character select sheet, action bar tooltips | Hook |  |
| `kit.wade.ability3.desc` | Character select sheet, action bar tooltips | The 3. Hits your target, then up to 4 more enemies near it in front of you. Alternates hands. On the stool: take the third call. | Number in the text, not filled from the code. |
| `kit.wade.ability5.name` | Character select sheet, action bar tooltips | Body Jab |  |
| `kit.wade.ability5.desc` | Character select sheet, action bar tooltips | The 1 to the body. Cheap. +1 Worn Down: each stack makes your head shots hit that enemy 4% harder, for 8 sec. Shares the Jab's cooldown. | Number in the text, not filled from the code. |
| `kit.wade.ability6.name` | Character select sheet, action bar tooltips | Body Cross |  |
| `kit.wade.ability6.desc` | Character select sheet, action bar tooltips | The 2 to the body. +2 Worn Down and a Slow: their legs go. Has its own cooldown: the Cross has none. | Number in the text, not filled from the code. |
| `kit.wade.ability7.name` | Character select sheet, action bar tooltips | Liver Shot |  |
| `kit.wade.ability7.desc` | Character select sheet, action bar tooltips | A finisher, in no combination. Cashes in every Worn Down stack for a burst, 75 more damage a stack. The enemy doubles over: Slowed, not stunned. Shares the Hook's cooldown. A Body Jab can reset it and make each stack hit harder; a Body Cross can make it leave half the stacks behind. | Number in the text, not filled from the code. Long tooltip (283 chars). |
| `kit.wade.ability8.name` | Character select sheet, action bar tooltips | The Final Round |  |
| `kit.wade.ability8.desc` | Character select sheet, action bar tooltips | For 12 sec your cooldowns and global cooldown are halved: your rotation, twice as fast. Then you are spent, fully tired, until you next go to the corner. | Number in the text, not filled from the code. |
| `kit.wade.ability8.short` | Character select sheet, action bar tooltips | Final Round |  |
| `kit.wade.ability10.name` | Character select sheet, action bar tooltips | Footwork |  |
| `kit.wade.ability10.desc` | Character select sheet, action bar tooltips | A short step toward the cursor. Two charges. A Jab gives one back. |  |
| `kit.wade.ability11.name` | Character select sheet, action bar tooltips | Power Shot |  |
| `kit.wade.ability11.desc` | Character select sheet, action bar tooltips | A finisher, in no combination: the uppercut. Only while you are on top: spend momentum for a big hit that knocks them back. A Jab can reset it and make it hit harder; a Cross can make the next one free, on top or not. |  |
| `kit.wade.ability12.name` | Character select sheet, action bar tooltips | Guard |  |
| `kit.wade.ability12.desc` | Character select sheet, action bar tooltips | Hold to shell up for up to 3 sec: 60% less damage from the front (75% on the back foot), at half speed. Letting go unloads a counter made from what you soaked. Up against one enemy, it is a clinch: neither of you swings, and you get gas back. | Number in the text, not filled from the code. Long tooltip (242 chars). |
| `kit.wade.ability13.name` | Character select sheet, action bar tooltips | Slip |  |
| `kit.wade.ability13.desc` | Character select sheet, action bar tooltips | Head movement. Slip a hit and take no damage, and your next punch is a counter: harder, and it swings the momentum your way. A slip resets the cooldown. |  |
| `kit.wade.ability14.name` | Character select sheet, action bar tooltips | Go to the Corner |  |
| `kit.wade.ability14.desc` | Character select sheet, action bar tooltips | Sit on your stool for 4 sec: gas back, fatigue cleared, the round ends and the momentum resets to even. Each hit costs you a tick. The corner offers three calls for the next round: take one with Q, W or E. Then the bell, and a burst of speed. | Number in the text, not filled from the code. Long tooltip (242 chars). |
| `kit.wade.ability14.short` | Character select sheet, action bar tooltips | Corner |  |
| `kit.judas.title` | Character select sheet, action bar tooltips | the Fallen Ronin |  |
| `kit.judas.passive.name` | Character select sheet, action bar tooltips | Art of the Draw |  |
| `kit.judas.passive.desc` | Character select sheet, action bar tooltips | Press a technique to prepare it, then Q to draw. Early or in the golden window you cut with the Owl blade: direct damage, and a golden draw gives Mastery (6% sword damage, up to 5). After the window the Dark blade leaves Rot. Let it finish for the most Rot and a long sheathe: on the click, every wound on the enemies you struck pays out at once, your allies' too. | Number in the text, not filled from the code. Long tooltip (364 chars). |
| `kit.judas.ability0.name` | Character select sheet, action bar tooltips | Hilt Strike |  |
| `kit.judas.ability0.desc` | Character select sheet, action bar tooltips | Between techniques, strike with the hilt or the sheathed sword. |  |
| `kit.judas.ability1.name` | Character select sheet, action bar tooltips | Draw |  |
| `kit.judas.ability1.desc` | Character select sheet, action bar tooltips | Slash in a line with the Owl blade. While preparing a technique, release it instead. |  |
| `kit.judas.ability2.name` | Character select sheet, action bar tooltips | Crescent |  |
| `kit.judas.ability2.desc` | Character select sheet, action bar tooltips | Prepare a wide crescent that cuts every enemy in its path. Q draws early. |  |
| `kit.judas.ability3.name` | Character select sheet, action bar tooltips | Crosscut |  |
| `kit.judas.ability3.desc` | Character select sheet, action bar tooltips | Prepare a cut through one enemy's wounds: they last 3 sec longer, then the cut lands. Q draws early. | Number in the text, not filled from the code. |
| `kit.judas.ability5.name` | Character select sheet, action bar tooltips | Parting Heaven |  |
| `kit.judas.ability5.desc` | Character select sheet, action bar tooltips | Prepare a wide sweep that destroys enemy projectiles in front of you, for you and your allies. Q draws early. |  |
| `kit.judas.ability6.name` | Character select sheet, action bar tooltips | Eight Ways |  |
| `kit.judas.ability6.desc` | Character select sheet, action bar tooltips | Eight Directions: prepare a cut all around you. Fully prepared, it cashes in the wounds of everyone it hits. Q draws early. |  |
| `kit.judas.ability7.name` | Character select sheet, action bar tooltips | Inherit |  |
| `kit.judas.ability7.desc` | Character select sheet, action bar tooltips | Mark an enemy for 12 sec. When it dies, the damage its wounds had left passes to up to 4 enemies near it. | Number in the text, not filled from the code. |
| `kit.judas.ability8.name` | Character select sheet, action bar tooltips | Silence |  |
| `kit.judas.ability8.desc` | Character select sheet, action bar tooltips | Draw the Dark blade and clean it. For 4 sec enemies near you gather Rot and their wounds last longer. When you sheathe it, every wound on them pays out at once. | Number in the text, not filled from the code. |
| `kit.judas.ability10.name` | Character select sheet, action bar tooltips | Passing Cut |  |
| `kit.judas.ability10.desc` | Character select sheet, action bar tooltips | Prepare a dash through an enemy, always the same distance, cutting everyone on the way. Q draws early. 3 charges. | Number in the text, not filled from the code. |
| `kit.judas.ability11.name` | Character select sheet, action bar tooltips | Sever |  |
| `kit.judas.ability11.desc` | Character select sheet, action bar tooltips | Prepare a heavy narrow cut: full damage to the first enemy, half to those behind. Q draws early. |  |
| `kit.judas.ability12.name` | Character select sheet, action bar tooltips | Unmoved |  |
| `kit.judas.ability12.desc` | Character select sheet, action bar tooltips | Stand your ground for 1.5 sec: you cannot walk and take 60% less damage. Then strike everyone around you, harder for every hit you stood through. | Number in the text, not filled from the code. |
| `kit.judas.ability13.name` | Character select sheet, action bar tooltips | Drift |  |
| `kit.judas.ability13.desc` | Character select sheet, action bar tooltips | Glide a short way toward the cursor. It does not interrupt a preparation or a sheathe. |  |
| `kit.judas.ability14.name` | Character select sheet, action bar tooltips | Still Water |  |
| `kit.judas.ability14.desc` | Character select sheet, action bar tooltips | Only while preparing. Parry the next hit within 0.4 sec: you take no damage, your technique is drawn as if golden, and you gain Mastery. | Number in the text, not filled from the code. |
| `kit.zephyr.title` | Character select sheet, action bar tooltips | the Galewalker |  |
| `kit.zephyr.passive.name` | Character select sheet, action bar tooltips | Tailwind |  |
| `kit.zephyr.passive.desc` | Character select sheet, action bar tooltips | Spending Static with Squall gives you and allies near you Tailwind: Haste, a stack per 2 Static spent, up to 5. It fades a stack at a time 10 sec after your last Squall. Each Static you hold also speeds your casts. Breaking an enemy that is still Off Balance Shatters it: a burst around it, and every enemy it hits is open to Strikers for 2 sec. | Number in the text, not filled from the code. Long tooltip (345 chars). |
| `kit.zephyr.ability0.name` | Character select sheet, action bar tooltips | Gust |  |
| `kit.zephyr.ability0.desc` | Character select sheet, action bar tooltips | Auto-attack: a punch of compressed air. A little poise. |  |
| `kit.zephyr.ability1.name` | Character select sheet, action bar tooltips | Rising Gale |  |
| `kit.zephyr.ability1.desc` | Character select sheet, action bar tooltips | Cast: a rising gust at your target that adds Static. Each Static makes it hit harder, shake harder and cost more. At 4 Static it is Thunderbolt: lightning on your target for double a full gale's poise, without spending Static. | Number in the text, not filled from the code. Long tooltip (226 chars). |
| `kit.zephyr.ability1.short` | Character select sheet, action bar tooltips | Rising Gale |  |
| `kit.zephyr.ability2.name` | Character select sheet, action bar tooltips | Vortex |  |
| `kit.zephyr.ability2.desc` | Character select sheet, action bar tooltips | Hold: spin up a vortex that drags enemies to its centre. Release to set them down together, a little shaken. |  |
| `kit.zephyr.ability3.name` | Character select sheet, action bar tooltips | Squall |  |
| `kit.zephyr.ability3.desc` | Character select sheet, action bar tooltips | Spend all your Static: a slow squall rolls at your target and bursts over everything around it, 10 poise per Static (double on your target). Gives the crew Tailwind. | Number in the text, not filled from the code. |
| `kit.zephyr.ability5.name` | Character select sheet, action bar tooltips | Stolen Breath |  |
| `kit.zephyr.ability5.desc` | Character select sheet, action bar tooltips | Interrupt: a blade of wind at the enemy under the cursor (casters first). Stops any cast and Silences it for 4 sec. Costs no mana. | Number in the text, not filled from the code. |
| `kit.zephyr.ability5.short` | Character select sheet, action bar tooltips | Stolen Breath |  |
| `kit.zephyr.ability6.name` | Character select sheet, action bar tooltips | Pressure Drop |  |
| `kit.zephyr.ability6.desc` | Character select sheet, action bar tooltips | The air collapses on one enemy: a large burst of poise. Break it the moment it winds up. |  |
| `kit.zephyr.ability6.short` | Character select sheet, action bar tooltips | Pressure Drop |  |
| `kit.zephyr.ability7.name` | Character select sheet, action bar tooltips | Thunderclap |  |
| `kit.zephyr.ability7.desc` | Character select sheet, action bar tooltips | Lightning strikes you. Enemies around you are thrown back and shaken, the closer the harder. |  |
| `kit.zephyr.ability7.short` | Character select sheet, action bar tooltips | Thunder clap |  |
| `kit.zephyr.ability8.name` | Character select sheet, action bar tooltips | Hurricane |  |
| `kit.zephyr.ability8.desc` | Character select sheet, action bar tooltips | Channel: become the eye of a hurricane. Your Static fills, and for 15 sec enemies drift toward you, your poise is doubled and your mana flows back fast. A Storm Cell seeded in it erupts as it collapses. | Number in the text, not filled from the code. |
| `kit.zephyr.ability10.name` | Character select sheet, action bar tooltips | Tempest Dash |  |
| `kit.zephyr.ability10.desc` | Character select sheet, action bar tooltips | Dash a long distance through enemies. |  |
| `kit.zephyr.ability10.short` | Character select sheet, action bar tooltips | Tempest Dash |  |
| `kit.zephyr.ability11.name` | Character select sheet, action bar tooltips | Storm Cell |  |
| `kit.zephyr.ability11.desc` | Character select sheet, action bar tooltips | Seed a storm cell in your target and fill your Static. It stores half the poise the target takes, from anyone, for 12 sec (or until your Hurricane collapses), then erupts: every enemy around it takes all of it at once. | Number in the text, not filled from the code. |
| `kit.zephyr.ability11.short` | Character select sheet, action bar tooltips | Storm Cell |  |
| `kit.zephyr.ability12.name` | Character select sheet, action bar tooltips | Calm Before the Storm |  |
| `kit.zephyr.ability12.desc` | Character select sheet, action bar tooltips | The air goes still: your mana returns faster and faster for 3 sec, filling it. When the calm ends, the storm breaks: 30% more damage and poise for 8 sec. | Number in the text, not filled from the code. |
| `kit.zephyr.ability12.short` | Character select sheet, action bar tooltips | Calm |  |
| `kit.zephyr.ability13.name` | Character select sheet, action bar tooltips | Slipstream |  |
| `kit.zephyr.ability13.desc` | Character select sheet, action bar tooltips | Ride the wind to an ally. They gain 2 Haste, and the enemies around them are blown back. | Number in the text, not filled from the code. |
| `kit.zephyr.ability14.name` | Character select sheet, action bar tooltips | Updraft |  |
| `kit.zephyr.ability14.desc` | Character select sheet, action bar tooltips | A column of rising air throws every enemy in it into the air for 1 sec. They land shaken. | Number in the text, not filled from the code. |
| `ability.flash.name` | Action bar tooltip (Flash, D) | Flash |  |
| `ability.flash.desc` | Action bar tooltip (Flash, D) | Blink a short way toward the cursor. Everyone has it. |  |
| `kit.mordryn.demon.ability0.name` | Character select sheet, action bar tooltips | Infernal Cleave |  |
| `kit.mordryn.demon.ability0.desc` | Character select sheet, action bar tooltips | Cleave nearby foes with demonic claws. |  |
| `kit.mordryn.demon.ability1.name` | Character select sheet, action bar tooltips | Hellfire Burst |  |
| `kit.mordryn.demon.ability1.desc` | Character select sheet, action bar tooltips | Hold for a wider and more powerful burst around you. |  |
| `kit.mordryn.demon.ability2.name` | Character select sheet, action bar tooltips | Demonic Frenzy |  |
| `kit.mordryn.demon.ability2.desc` | Character select sheet, action bar tooltips | Gain +2 Haste. | Number in the text, not filled from the code. |
| `kit.mordryn.demon.ability3.name` | Character select sheet, action bar tooltips | Abyssal Eruption |  |
| `kit.mordryn.demon.ability3.desc` | Character select sheet, action bar tooltips | Dash forward and strike foes in a line. |  |
| `kit.namora.inhale.name` | Character select sheet, action bar tooltips | Dragon Breath: Inhale |  |
| `kit.namora.inhale.desc` | Character select sheet, action bar tooltips | Pull enemies inward and close your fist. At full charge, gain Guard for each foe pulled. |  |
| `kit.fagan.crystal.ability0.name` | Character select sheet, action bar tooltips | I'll Fix Ya! |  |
| `kit.fagan.crystal.ability0.desc` | Character select sheet, action bar tooltips | Heal the lowest-health nearby ally and grant Mend. |  |
| `kit.fagan.crystal.ability1.name` | Character select sheet, action bar tooltips | Instant Gratification |  |
| `kit.fagan.crystal.ability1.desc` | Character select sheet, action bar tooltips | Heal allies and grant Mend. Hold for more healing over a wider area. |  |
| `kit.fagan.crystal.ability2.name` | Character select sheet, action bar tooltips | Superposition |  |
| `kit.fagan.crystal.ability2.desc` | Character select sheet, action bar tooltips | Grant Haste and Unbounded to nearby allies, then retire the relic. |  |
| `kit.fagan.crystal.ability3.name` | Character select sheet, action bar tooltips | Magic Sand |  |
| `kit.fagan.crystal.ability3.desc` | Character select sheet, action bar tooltips | Expose and Slow foes in a cone. |  |
| `kit.fagan.horn.ability0.name` | Character select sheet, action bar tooltips | That's Not a Knife! |  |
| `kit.fagan.horn.ability0.desc` | Character select sheet, action bar tooltips | Strike and Dull foes. Stun Confused foes. |  |
| `kit.fagan.horn.ability0.short` | Character select sheet, action bar tooltips | Staff Strike |  |
| `kit.fagan.horn.ability1.name` | Character select sheet, action bar tooltips | Call Vines |  |
| `kit.fagan.horn.ability1.desc` | Character select sheet, action bar tooltips | Shield and Fortify allies and Slow foes. Hold for a stronger, wider shield. |  |
| `kit.fagan.horn.ability2.name` | Character select sheet, action bar tooltips | Grand Stampede |  |
| `kit.fagan.horn.ability2.desc` | Character select sheet, action bar tooltips | Taunt and damage foes in a line, gain Guard, then retire the relic. |  |
| `kit.fagan.horn.ability3.name` | Character select sheet, action bar tooltips | Weird Sand |  |
| `kit.fagan.horn.ability3.desc` | Character select sheet, action bar tooltips | Expose and Confuse foes in a cone. |  |
| `kit.fagan.metal.ability0.name` | Character select sheet, action bar tooltips | Now That's a Knife! |  |
| `kit.fagan.metal.ability0.desc` | Character select sheet, action bar tooltips | Cleave with extended reach and apply Wound. |  |
| `kit.fagan.metal.ability0.short` | Character select sheet, action bar tooltips | Long Blade |  |
| `kit.fagan.metal.ability1.name` | Character select sheet, action bar tooltips | Channel Minigun |  |
| `kit.fagan.metal.ability1.desc` | Character select sheet, action bar tooltips | Fire down a line. Hold for damage and reach. |  |
| `kit.fagan.metal.ability2.name` | Character select sheet, action bar tooltips | Ballistic Space Magic |  |
| `kit.fagan.metal.ability2.desc` | Character select sheet, action bar tooltips | Blast and Wound foes at the cursor, then retire the relic. |  |
| `kit.fagan.metal.ability2.short` | Character select sheet, action bar tooltips | Shrapnel |  |
| `kit.fagan.metal.ability3.name` | Character select sheet, action bar tooltips | Sharp Sand |  |
| `kit.fagan.metal.ability3.desc` | Character select sheet, action bar tooltips | Damage and Wound foes in a cone. |  |
| `kit.presidente.grab.ability0.name` | Character select sheet, action bar tooltips | Latigo |  |
| `kit.presidente.grab.ability0.desc` | Character select sheet, action bar tooltips | Whirl, knocking back everyone near you, then Irish-whip your foe at an enemy (RMB) or a spot (attack-move). They run until they hit something: the first thing hit is Stunned, then they flip and knock up everyone else there. | Long tooltip (223 chars). |
| `kit.presidente.grab.ability1.name` | Character select sheet, action bar tooltips | Pesado |  |
| `kit.presidente.grab.ability1.desc` | Character select sheet, action bar tooltips | Hold: pick your foe up and run with them toward the cursor, building speed more slowly under the weight. Everyone you run through is knocked up. Let go to Latigo them straight ahead. |  |
| `kit.presidente.grab.ability2.name` | Character select sheet, action bar tooltips | Abrazo de Oso |  |
| `kit.presidente.grab.ability2.desc` | Character select sheet, action bar tooltips | A crushing bear hug: three squeezes, then drop them Stunned. Its own cooldown, separate from Grande Cajones. |  |
| `kit.presidente.grab.ability2.short` | Character select sheet, action bar tooltips | Abrazo |  |
| `kit.presidente.grab.ability3.name` | Character select sheet, action bar tooltips | Grande Rana Bomba |  |
| `kit.presidente.grab.ability3.desc` | Character select sheet, action bar tooltips | Leap to the cursor and land on your foe for a huge slam. |  |
| `kit.presidente.grab.ability3.short` | Character select sheet, action bar tooltips | Rana Bomba |  |
| `core.none.name` | Core ability (E): suit, action bar | No Core |  |
| `core.none.desc` | Core ability (E): suit, action bar | Slot your first infusion to gain a core ability. |  |
| `core.venoxarid.name` | Core ability (E): suit, action bar | Outbreak |  |
| `core.venoxarid.desc` | Core ability (E): suit, action bar | At the cursor: enemies gain 2 Poison, then the enemy carrying the most debuffs passes a copy of all of them to every other enemy there. | Number in the text, not filled from the code. |
| `core.cerebrian.name` | Core ability (E): suit, action bar | Inversion |  |
| `core.cerebrian.desc` | Core ability (E): suit, action bar | At the cursor: enemies gain 2 Expose and their buffs turn into the opposite debuffs; allies' debuffs turn into the opposite buffs. | Number in the text, not filled from the code. |
| `core.frigidariant.name` | Core ability (E): suit, action bar | Stasis |  |
| `core.frigidariant.desc` | Core ability (E): suit, action bar | At the cursor, for 4 s: enemies gain 2 Slow, are Doomed and their debuffs stop running down; allies are Anchored and their buffs hold. | Number in the text, not filled from the code. |
| `core.magnarok.name` | Core ability (E): suit, action bar | Cauterize |  |
| `core.magnarok.desc` | Core ability (E): suit, action bar | At the cursor: every enemy's Wound and Poison goes off at once, bigger for more stacks and time left; allies' Mend heals at once. |  |
| `infusion.venoxarid.offense.name` | Genus effects: suit tooltips, scoreboard | Toxic Blade |  |
| `infusion.venoxarid.offense.desc` | Genus effects: suit tooltips, scoreboard | Attacks poison the target, and the venom splashes Poison onto enemies around it. | Fixed in this PR: said 'gain Wound'; the code applies Poison. |
| `infusion.venoxarid.offense.refined.name` | Genus effects: suit tooltips, scoreboard | Rupture |  |
| `infusion.venoxarid.offense.refined.desc` | Genus effects: suit tooltips, scoreboard | Hitting an enemy carrying 10 or more poison stacks pops them for burst damage and spreads half of them to enemies nearby. | Number in the text, not filled from the code. |
| `infusion.venoxarid.offense.exalted.name` | Genus effects: suit tooltips, scoreboard | Plague Carrier |  |
| `infusion.venoxarid.offense.exalted.desc` | Genus effects: suit tooltips, scoreboard | A poisoned enemy that dies passes its full poison to the two nearest enemies. Kills chain through a pack. |  |
| `infusion.venoxarid.defense.name` | Genus effects: suit tooltips, scoreboard | Acidic Shell |  |
| `infusion.venoxarid.defense.desc` | Genus effects: suit tooltips, scoreboard | Melee attackers are poisoned. Poisoned enemies deal less damage to you. |  |
| `infusion.venoxarid.defense.refined.name` | Genus effects: suit tooltips, scoreboard | Corrosion |  |
| `infusion.venoxarid.defense.refined.desc` | Genus effects: suit tooltips, scoreboard | Poisoned enemies near you are Weakened: they deal less damage to everyone. |  |
| `infusion.venoxarid.defense.exalted.name` | Genus effects: suit tooltips, scoreboard | Symbiote |  |
| `infusion.venoxarid.defense.exalted.desc` | Genus effects: suit tooltips, scoreboard | A poisoned enemy that dies near you heals you and allies nearby for 2% of max health. | Number in the text, not filled from the code. |
| `infusion.venoxarid.mobility.name` | Genus effects: suit tooltips, scoreboard | Speed Siphon |  |
| `infusion.venoxarid.mobility.desc` | Genus effects: suit tooltips, scoreboard | Move faster for every poisoned enemy nearby. |  |
| `infusion.venoxarid.mobility.refined.name` | Genus effects: suit tooltips, scoreboard | Toxic Wake |  |
| `infusion.venoxarid.mobility.refined.desc` | Genus effects: suit tooltips, scoreboard | Running past an enemy poisons it. You poison by moving. |  |
| `infusion.venoxarid.mobility.exalted.name` | Genus effects: suit tooltips, scoreboard | Swarm Rider |  |
| `infusion.venoxarid.mobility.exalted.desc` | Genus effects: suit tooltips, scoreboard | With 5 or more poisoned enemies nearby you cannot be slowed or rooted, and your SHIFT recharges 50% faster. | Number in the text, not filled from the code. |
| `infusion.venoxarid.genealogy.name` | Genus effects: suit tooltips, scoreboard | Venom Infusion |  |
| `infusion.venoxarid.genealogy.desc` | Genus effects: suit tooltips, scoreboard | Your core gives every enemy it affects 2 Poison, +1 per level. | Number in the text, not filled from the code. |
| `infusion.venoxarid.genealogy.refined.name` | Genus effects: suit tooltips, scoreboard | Carrier |  |
| `infusion.venoxarid.genealogy.refined.desc` | Genus effects: suit tooltips, scoreboard | Each enemy your core affects passes its heaviest debuff to the nearest enemy outside the area. |  |
| `infusion.venoxarid.genealogy.exalted.name` | Genus effects: suit tooltips, scoreboard | Miasma Heart |  |
| `infusion.venoxarid.genealogy.exalted.desc` | Genus effects: suit tooltips, scoreboard | You always exude a small poison cloud. You are the plague. |  |
| `infusion.cerebrian.offense.name` | Genus effects: suit tooltips, scoreboard | Psychic Shockwave |  |
| `infusion.cerebrian.offense.desc` | Genus effects: suit tooltips, scoreboard | Attacks emit a shockwave that damages enemies around the target. |  |
| `infusion.cerebrian.offense.refined.name` | Genus effects: suit tooltips, scoreboard | Dominate |  |
| `infusion.cerebrian.offense.refined.desc` | Genus effects: suit tooltips, scoreboard | Every 6th hit on the same enemy Confuses it for 2 s. | Number in the text, not filled from the code. |
| `infusion.cerebrian.offense.exalted.name` | Genus effects: suit tooltips, scoreboard | Puppeteer |  |
| `infusion.cerebrian.offense.exalted.desc` | Genus effects: suit tooltips, scoreboard | Enemies you Confused deal double damage to other enemies, and their kills count as yours for loot. |  |
| `infusion.cerebrian.defense.name` | Genus effects: suit tooltips, scoreboard | Mind Barrier |  |
| `infusion.cerebrian.defense.desc` | Genus effects: suit tooltips, scoreboard | A recharging psychic shield. While it holds you cannot be crowd-controlled. |  |
| `infusion.cerebrian.defense.refined.name` | Genus effects: suit tooltips, scoreboard | Backlash |  |
| `infusion.cerebrian.defense.refined.desc` | Genus effects: suit tooltips, scoreboard | When your barrier breaks, enemies close to you are Stunned for 1 s. | Number in the text, not filled from the code. |
| `infusion.cerebrian.defense.exalted.name` | Genus effects: suit tooltips, scoreboard | Psychic Link |  |
| `infusion.cerebrian.defense.exalted.desc` | Genus effects: suit tooltips, scoreboard | When your barrier recharges, allies nearby get a barrier of half its strength. |  |
| `infusion.cerebrian.mobility.name` | Genus effects: suit tooltips, scoreboard | Phase Shift |  |
| `infusion.cerebrian.mobility.desc` | Genus effects: suit tooltips, scoreboard | Dashes and blinks leave you ghosted: enemies you pass through take psychic damage. |  |
| `infusion.cerebrian.mobility.refined.name` | Genus effects: suit tooltips, scoreboard | Ghost Step |  |
| `infusion.cerebrian.mobility.refined.desc` | Genus effects: suit tooltips, scoreboard | After a dash, enemies lose track of you for 1.5 s. | Number in the text, not filled from the code. |
| `infusion.cerebrian.mobility.exalted.name` | Genus effects: suit tooltips, scoreboard | Phantom |  |
| `infusion.cerebrian.mobility.exalted.desc` | Genus effects: suit tooltips, scoreboard | You walk through enemies like a ghost, and touching one deals psychic damage. |  |
| `infusion.cerebrian.genealogy.name` | Genus effects: suit tooltips, scoreboard | Mass Confusion |  |
| `infusion.cerebrian.genealogy.desc` | Genus effects: suit tooltips, scoreboard | Your core Confuses every enemy it affects for 0.5 s, +0.25 s per level. | Number in the text, not filled from the code. |
| `infusion.cerebrian.genealogy.refined.name` | Genus effects: suit tooltips, scoreboard | Mind Echo |  |
| `infusion.cerebrian.genealogy.refined.desc` | Genus effects: suit tooltips, scoreboard | 1.5 s after your core, it happens again in the same place at 40% (an echo: it sets off no Genealogy). | Number in the text, not filled from the code. |
| `infusion.cerebrian.genealogy.exalted.name` | Genus effects: suit tooltips, scoreboard | Overmind |  |
| `infusion.cerebrian.genealogy.exalted.desc` | Genus effects: suit tooltips, scoreboard | Enemies your core affects are linked for 4 s: 30% of every hit is shared, and a debuff on one spreads to the others as 1 stack. | Number in the text, not filled from the code. |
| `infusion.frigidariant.offense.name` | Genus effects: suit tooltips, scoreboard | Icy Strikes |  |
| `infusion.frigidariant.offense.desc` | Genus effects: suit tooltips, scoreboard | Attacks Slow. Hitting Slowed enemies Snares them; hitting Snared enemies Stuns them. |  |
| `infusion.frigidariant.offense.refined.name` | Genus effects: suit tooltips, scoreboard | Splinter |  |
| `infusion.frigidariant.offense.refined.desc` | Genus effects: suit tooltips, scoreboard | Hitting a frozen enemy ends the freeze and bursts for part of its max health to enemies around it. |  |
| `infusion.frigidariant.offense.exalted.name` | Genus effects: suit tooltips, scoreboard | Glacier |  |
| `infusion.frigidariant.offense.exalted.desc` | Genus effects: suit tooltips, scoreboard | Stand still for half a second: you take 40% less damage and your hits freeze at once, until you move. | Number in the text, not filled from the code. |
| `infusion.frigidariant.defense.name` | Genus effects: suit tooltips, scoreboard | Arctic Aura |  |
| `infusion.frigidariant.defense.desc` | Genus effects: suit tooltips, scoreboard | Melee attackers are Slowed; Slowed attackers are Snared; Snared attackers are Stunned. |  |
| `infusion.frigidariant.defense.refined.name` | Genus effects: suit tooltips, scoreboard | Permafrost |  |
| `infusion.frigidariant.defense.refined.desc` | Genus effects: suit tooltips, scoreboard | Enemies close to you are always Slowed, so a melee attacker's first hit roots it. |  |
| `infusion.frigidariant.defense.exalted.name` | Genus effects: suit tooltips, scoreboard | Cryo Sanctuary |  |
| `infusion.frigidariant.defense.exalted.desc` | Genus effects: suit tooltips, scoreboard | Hit below half health, an ice dome forms around you: enemies entering are rooted, allies inside take 20% less damage. Once every 25 s. | Number in the text, not filled from the code. |
| `infusion.frigidariant.mobility.name` | Genus effects: suit tooltips, scoreboard | Glacial Path |  |
| `infusion.frigidariant.mobility.desc` | Genus effects: suit tooltips, scoreboard | Leave a trail of ice that Slows enemies. |  |
| `infusion.frigidariant.mobility.refined.name` | Genus effects: suit tooltips, scoreboard | Ice Skate |  |
| `infusion.frigidariant.mobility.refined.desc` | Genus effects: suit tooltips, scoreboard | On your own ice you cannot be slowed or rooted and move 20% faster. | Number in the text, not filled from the code. |
| `infusion.frigidariant.mobility.exalted.name` | Genus effects: suit tooltips, scoreboard | Avalanche |  |
| `infusion.frigidariant.mobility.exalted.desc` | Genus effects: suit tooltips, scoreboard | Moving for 2 s builds momentum: your next hit freezes the target and hits every enemy in a cone. | Number in the text, not filled from the code. |
| `infusion.frigidariant.genealogy.name` | Genus effects: suit tooltips, scoreboard | Unbreakable |  |
| `infusion.frigidariant.genealogy.desc` | Genus effects: suit tooltips, scoreboard | Your core shields you for 5 per enemy it affects, per level. | Number in the text, not filled from the code. |
| `infusion.frigidariant.genealogy.refined.name` | Genus effects: suit tooltips, scoreboard | Brittle |  |
| `infusion.frigidariant.genealogy.refined.desc` | Genus effects: suit tooltips, scoreboard | Enemies your core affects, and any you stun or root, are Vulnerable for 3 s: the whole team hits them harder. | Number in the text, not filled from the code. |
| `infusion.frigidariant.genealogy.exalted.name` | Genus effects: suit tooltips, scoreboard | Diamond Heart |  |
| `infusion.frigidariant.genealogy.exalted.desc` | Genus effects: suit tooltips, scoreboard | Your core Stuns everything it affects for 1.2 s, and your shields do not expire while a stunned enemy is near. | Number in the text, not filled from the code. |
| `infusion.magnarok.offense.name` | Genus effects: suit tooltips, scoreboard | Eruptive Strikes |  |
| `infusion.magnarok.offense.desc` | Genus effects: suit tooltips, scoreboard | Attacks ignite the target, burning it for damage over time. |  |
| `infusion.magnarok.offense.refined.name` | Genus effects: suit tooltips, scoreboard | Flashpoint |  |
| `infusion.magnarok.offense.refined.desc` | Genus effects: suit tooltips, scoreboard | A burn that reaches 5 stacks detonates: the rest of it is dealt at once to enemies around the target. | Number in the text, not filled from the code. |
| `infusion.magnarok.offense.exalted.name` | Genus effects: suit tooltips, scoreboard | Inferno Heart |  |
| `infusion.magnarok.offense.exalted.desc` | Genus effects: suit tooltips, scoreboard | Your hits leave molten ground under the target, and you are Empowered while you stand on molten ground. |  |
| `infusion.magnarok.defense.name` | Genus effects: suit tooltips, scoreboard | Slow Burn |  |
| `infusion.magnarok.defense.desc` | Genus effects: suit tooltips, scoreboard | Part of every hit you take is dealt over time instead of at once. |  |
| `infusion.magnarok.defense.refined.name` | Genus effects: suit tooltips, scoreboard | Cauterizing Wounds |  |
| `infusion.magnarok.defense.refined.desc` | Genus effects: suit tooltips, scoreboard | Killing a burning enemy clears 30% of the damage Slow Burn is holding back. | Number in the text, not filled from the code. |
| `infusion.magnarok.defense.exalted.name` | Genus effects: suit tooltips, scoreboard | Heat Sink |  |
| `infusion.magnarok.defense.exalted.desc` | Genus effects: suit tooltips, scoreboard | Damage you hold back builds Heat; at 100 you release a fire nova and take less damage for 3 s. | Number in the text, not filled from the code. |
| `infusion.magnarok.mobility.name` | Genus effects: suit tooltips, scoreboard | Burning Rush |  |
| `infusion.magnarok.mobility.desc` | Genus effects: suit tooltips, scoreboard | Every 12 kills: a burst of speed and a trail of molten ground. | Number in the text, not filled from the code. |
| `infusion.magnarok.mobility.refined.name` | Genus effects: suit tooltips, scoreboard | Eruption Dash |  |
| `infusion.magnarok.mobility.refined.desc` | Genus effects: suit tooltips, scoreboard | Your dash or blink ends in a molten burst where you land. |  |
| `infusion.magnarok.mobility.exalted.name` | Genus effects: suit tooltips, scoreboard | Firewalker |  |
| `infusion.magnarok.mobility.exalted.desc` | Genus effects: suit tooltips, scoreboard | While 3 or more burning enemies are near, you are always in Burning Rush. | Number in the text, not filled from the code. |
| `infusion.magnarok.genealogy.name` | Genus effects: suit tooltips, scoreboard | Cataclysm |  |
| `infusion.magnarok.genealogy.desc` | Genus effects: suit tooltips, scoreboard | Your core leaves molten ground over its area that burns enemies. |  |
| `infusion.magnarok.genealogy.refined.name` | Genus effects: suit tooltips, scoreboard | Stoke |  |
| `infusion.magnarok.genealogy.refined.desc` | Genus effects: suit tooltips, scoreboard | Before your core acts, every over-time effect in its area doubles. |  |
| `infusion.magnarok.genealogy.exalted.name` | Genus effects: suit tooltips, scoreboard | Supernova |  |
| `infusion.magnarok.genealogy.exalted.desc` | Genus effects: suit tooltips, scoreboard | Every third core cast covers double the area and leaves a molten field. |  |
| `part.talon.name` | Infusion part names and effects (pack tooltips) | Talon |  |
| `part.talon.desc` | Infusion part names and effects (pack tooltips) | +{pct}% damage |  |
| `part.hide.name` | Infusion part names and effects (pack tooltips) | Hide |  |
| `part.hide.desc` | Infusion part names and effects (pack tooltips) | +{health} max health |  |
| `part.eye.name` | Infusion part names and effects (pack tooltips) | Eye |  |
| `part.eye.desc` | Infusion part names and effects (pack tooltips) | Abilities recharge {pct}% faster |  |
| `part.sinew.name` | Infusion part names and effects (pack tooltips) | Sinew |  |
| `part.sinew.desc` | Infusion part names and effects (pack tooltips) | +{pct}% move speed |  |
| `part.crown.name` | Infusion part names and effects (pack tooltips) | Crown |  |
| `part.crown.desc` | Infusion part names and effects (pack tooltips) | When an enemy within {radius} gets this genus's status from anyone, you gain its buff | Fixed in this PR: said '(up to 5)'; wrong for Sharpened (cap 1). |
| `talent.killer_instinct.name` | Suit slot (talent) names and tooltips | Killer Instinct |  |
| `talent.killer_instinct.desc` | Suit slot (talent) names and tooltips | +{crit}% critical strike chance. |  |
| `talent.opening_strike.name` | Suit slot (talent) names and tooltips | Opening Strike |  |
| `talent.opening_strike.desc` | Suit slot (talent) names and tooltips | Hits on enemies at full health deal {bonus}% more damage. |  |
| `talent.relentless.name` | Suit slot (talent) names and tooltips | Relentless |  |
| `talent.relentless.desc` | Suit slot (talent) names and tooltips | Each basic attack hit adds {per_hit}% damage for {seconds} s, up to {max}%. |  |
| `talent.affliction.name` | Suit slot (talent) names and tooltips | Affliction |  |
| `talent.affliction.desc` | Suit slot (talent) names and tooltips | {bonus}% more damage to enemies carrying Poison, Wound, Slow, Snare, Stun or Confusion. | The status list is fixed text; check it against hasAffliction(). |
| `talent.executioner.name` | Suit slot (talent) names and tooltips | Executioner |  |
| `talent.executioner.desc` | Suit slot (talent) names and tooltips | {bonus}% more damage to enemies below {below}% health. |  |
| `talent.bloodlust.name` | Suit slot (talent) names and tooltips | Bloodlust |  |
| `talent.bloodlust.desc` | Suit slot (talent) names and tooltips | Kills Empower you for {seconds} s (stacks up to {max}). |  |
| `talent.focus_fire.name` | Suit slot (talent) names and tooltips | Focus Fire |  |
| `talent.focus_fire.desc` | Suit slot (talent) names and tooltips | Your hits make enemies Vulnerable for {seconds} s, so the whole team hits them harder. |  |
| `talent.plating.name` | Suit slot (talent) names and tooltips | Plating |  |
| `talent.plating.desc` | Suit slot (talent) names and tooltips | Take {pct}% less damage. |  |
| `talent.second_wind.name` | Suit slot (talent) names and tooltips | Second Wind |  |
| `talent.second_wind.desc` | Suit slot (talent) names and tooltips | Dropping below {below}% health grants a shield of {shield}% max health. Once every {cooldown} s. |  |
| `talent.regrowth.name` | Suit slot (talent) names and tooltips | Regrowth |  |
| `talent.regrowth.desc` | Suit slot (talent) names and tooltips | After {delay} s without taking damage, regenerate {pct}% max health per second. |  |
| `talent.guardian.name` | Suit slot (talent) names and tooltips | Guardian |  |
| `talent.guardian.desc` | Suit slot (talent) names and tooltips | Allies within {radius} take {pct}% less damage. |  |
| `talent.thorns.name` | Suit slot (talent) names and tooltips | Thorns |  |
| `talent.thorns.desc` | Suit slot (talent) names and tooltips | Melee attackers take {damage} damage back. |  |
| `talent.last_stand.name` | Suit slot (talent) names and tooltips | Last Stand |  |
| `talent.last_stand.desc` | Suit slot (talent) names and tooltips | Once per round, a killing blow leaves you at 1 health and untouchable for {seconds} s. | '1 health' fixed in text. |
| `talent.share_the_load.name` | Suit slot (talent) names and tooltips | Share the Load |  |
| `talent.share_the_load.desc` | Suit slot (talent) names and tooltips | You take a quarter of the damage dealt to allies within {radius}. | Number in words ('a quarter'), not filled from the code (TalentTuning SHARE_THE_LOAD_SHARE). |
| `talent.light_frame.name` | Suit slot (talent) names and tooltips | Light Frame |  |
| `talent.light_frame.desc` | Suit slot (talent) names and tooltips | +{pct}% move speed. |  |
| `talent.quick_recovery.name` | Suit slot (talent) names and tooltips | Quick Recovery |  |
| `talent.quick_recovery.desc` | Suit slot (talent) names and tooltips | Your SHIFT ability recharges {pct}% faster. |  |
| `talent.slipstream.name` | Suit slot (talent) names and tooltips | Slipstream |  |
| `talent.slipstream.desc` | Suit slot (talent) names and tooltips | Using your SHIFT ability Hastes you for {seconds} s. |  |
| `talent.hit_and_run.name` | Suit slot (talent) names and tooltips | Hit and Run |  |
| `talent.hit_and_run.desc` | Suit slot (talent) names and tooltips | Kills give {pct}% move speed for {seconds} s. |  |
| `talent.tailwind.name` | Suit slot (talent) names and tooltips | Tailwind |  |
| `talent.tailwind.desc` | Suit slot (talent) names and tooltips | Using your SHIFT ability Hastes allies within {radius} for 2 s. | '2 s' is fixed text; the code uses Haste's default duration. |
| `talent.blitz.name` | Suit slot (talent) names and tooltips | Blitz |  |
| `talent.blitz.desc` | Suit slot (talent) names and tooltips | After your SHIFT ability, your next hit within {seconds} s deals {pct}% more damage and Slows. |  |
| `talent.escape_artist.name` | Suit slot (talent) names and tooltips | Escape Artist |  |
| `talent.escape_artist.desc` | Suit slot (talent) names and tooltips | Dropping below {below}% health Hastes you twice and makes you immune to crowd control for {seconds} s. Once every {cooldown} s. | 'twice' (2 Haste stacks) in words, not from the code. |
| `talent.bloodline.name` | Suit slot (talent) names and tooltips | Bloodline |  |
| `talent.bloodline.desc` | Suit slot (talent) names and tooltips | Your core ability recharges {pct}% faster. |  |
| `talent.purebred.name` | Suit slot (talent) names and tooltips | Purebred |  |
| `talent.purebred.desc` | Suit slot (talent) names and tooltips | +{pct}% damage for every slotted infusion of your core's genus. |  |
| `talent.hybrid_vigor.name` | Suit slot (talent) names and tooltips | Hybrid Vigor |  |
| `talent.hybrid_vigor.desc` | Suit slot (talent) names and tooltips | +{pct}% damage and {pct}% less damage taken for every different genus in your suit and every different buff on you (up to {max_buffs} buffs). | Long for a slot tooltip after the G5 rework; '{pct}%' appears twice. |
| `talent.overcharge.name` | Suit slot (talent) names and tooltips | Overcharge |  |
| `talent.overcharge.desc` | Suit slot (talent) names and tooltips | Your core ability deals {pct}% more damage. |  |
| `talent.shared_gift.name` | Suit slot (talent) names and tooltips | Shared Gift |  |
| `talent.shared_gift.desc` | Suit slot (talent) names and tooltips | Casting your core ability heals allies within {radius} for {pct}% of their max health. |  |
| `talent.apex_mutation.name` | Suit slot (talent) names and tooltips | Apex Mutation |  |
| `talent.apex_mutation.desc` | Suit slot (talent) names and tooltips | Genus effects of your core's genus count one level higher. |  |
| `talent.feedback_loop.name` | Suit slot (talent) names and tooltips | Feedback Loop |  |
| `talent.feedback_loop.desc` | Suit slot (talent) names and tooltips | Kills take {seconds} s off your core ability's cooldown. |  |
| `talent.setup.name` | Suit slot (talent) names and tooltips | Setup |  |
| `talent.setup.desc` | Suit slot (talent) names and tooltips | Enemies you grab, throw, pull or knock up are Vulnerable x{stacks} for {seconds} s, so the crew hits them harder. |  |
| `talent.crowd_shield.name` | Suit slot (talent) names and tooltips | Crowd Shield |  |
| `talent.crowd_shield.desc` | Suit slot (talent) names and tooltips | +1 Fortified for each enemy within {radius} you have crowd-controlled (up to {max}). |  |
| `talent.gather.name` | Suit slot (talent) names and tooltips | Gather |  |
| `talent.gather.desc` | Suit slot (talent) names and tooltips | An enemy you throw, pull or knock up takes the debuffs off every enemy it flies into. | Incomplete: it gathers for 0.6 s of flight, and Doomed debuffs are copied, not taken. |
| `talent.lockdown.name` | Suit slot (talent) names and tooltips | Lockdown |  |
| `talent.lockdown.desc` | Suit slot (talent) names and tooltips | Crowd control on enemies your core affects lasts {pct}% longer, and they are Doomed (no cleansing) while it holds. |  |
| `talent.conduit.name` | Suit slot (talent) names and tooltips | Conduit |  |
| `talent.conduit.desc` | Suit slot (talent) names and tooltips | Your heals also give the ally 1 stack of every buff you carry. | '1 stack' fixed text; it also never gives more than you hold (not said). |
| `talent.purifier.name` | Suit slot (talent) names and tooltips | Purifier |  |
| `talent.purifier.desc` | Suit slot (talent) names and tooltips | Your heals Purify the ally's heaviest debuff into its opposite buff (once a second per ally). | 'once a second' in words, not from the code (PURIFIER_GATE_MS). |
| `talent.arrival.name` | Suit slot (talent) names and tooltips | Arrival |  |
| `talent.arrival.desc` | Suit slot (talent) names and tooltips | Ending your SHIFT within {radius} of an ally Hastes them x2 and heals them for {pct}% of their max health. | 'x2' Haste is fixed text, not from the code. |
| `talent.lifeblood.name` | Suit slot (talent) names and tooltips | Lifeblood |  |
| `talent.lifeblood.desc` | Suit slot (talent) names and tooltips | Your core heals each ally it affects for {pct}% of their max health per effect it changes on them (up to {max}). |  |
| `talent.retribution.name` | Suit slot (talent) names and tooltips | Retribution |  |
| `talent.retribution.desc` | Suit slot (talent) names and tooltips | Damage your Guard, shields and Fortified prevent builds up, to {cap}; your next hit deals it. |  |
| `talent.lightning_rod.name` | Suit slot (talent) names and tooltips | Lightning Rod |  |
| `talent.lightning_rod.desc` | Suit slot (talent) names and tooltips | Your SHIFT Marks you for {seconds} s: enemies within {radius} attack you, and you are Fortified x2 while it lasts. | 'x2' Fortified is fixed text; 'attack you' is a taunt (jargon elsewhere). |
| `talent.anchor.name` | Suit slot (talent) names and tooltips | Anchor |  |
| `talent.anchor.desc` | Suit slot (talent) names and tooltips | After {seconds} s without moving, allies within {radius} are Fortified and cannot be slowed or rooted. |  |
| `talent.bastion.name` | Suit slot (talent) names and tooltips | Bastion |  |
| `talent.bastion.desc` | Suit slot (talent) names and tooltips | Regain 1 Guard every {seconds} s, up to {cap}; every {health} max health above your base raises that cap by 1. | '1 Guard' and 'by 1' fixed text. |
| `talent.overkill.name` | Suit slot (talent) names and tooltips | Overkill |  |
| `talent.overkill.desc` | Suit slot (talent) names and tooltips | Sharpened again while Sharpened adds {pct}% crit damage and {crit}% crit chance (up to {max} times) while it lasts. Crit chance over {line}% becomes crit damage. | Long: two rules in one tooltip (stacks give crit damage and chance; chance past 100% turns into damage). Wording rewritten by an agent for the G5 Overkill fix; needs a human pass. |
| `talent.overclock.name` | Suit slot (talent) names and tooltips | Overclock |  |
| `talent.overclock.desc` | Suit slot (talent) names and tooltips | Always Vulnerable x{vulnerable}, but Empowered goes {extra} stacks past its cap, and you start each fight Empowered x{opener}. | 'each fight' means an enemy within 400 after 5 s with none (not said); Fortified holds the Vulnerable off (not said). |
| `talent.momentum.name` | Suit slot (talent) names and tooltips | Momentum |  |
| `talent.momentum.desc` | Suit slot (talent) names and tooltips | +1% damage for every 1% move speed above your base (up to +{cap}%). | '1% per 1%' ratio is fixed text. |
| `talent.opportunist.name` | Suit slot (talent) names and tooltips | Opportunist |  |
| `talent.opportunist.desc` | Suit slot (talent) names and tooltips | Killing an enemy that carries a crewmate's debuff takes {seconds} s off your core's cooldown. |  |
| `hud.connecting` | HUD before the match state arrives | Connecting to the match... |  |
| `banner.daybreak.title` | Centre-screen banner (title 34 px, subtitle 15 px) | DAYBREAK |  |
| `banner.daybreak.sub` | Centre-screen banner (title 34 px, subtitle 15 px) | Go anywhere. Night falls where you stand | Unclear (the example in #85): it means that wherever you are at nightfall is where you camp. |
| `banner.zone_closing.title` | Centre-screen banner (title 34 px, subtitle 15 px) | THE BLUE ZONE IS CLOSING | Never shown: nothing sends ZoneShrinking any more. |
| `banner.zone_closing.sub` | Centre-screen banner (title 34 px, subtitle 15 px) | Stay inside the shield or the planet takes you | Never shown (see the title). |
| `banner.nightfall.title` | Centre-screen banner (title 34 px, subtitle 15 px) | NIGHT IS FALLING |  |
| `banner.nightfall.sub` | Centre-screen banner (title 34 px, subtitle 15 px) | Camp together, or make for the ship to heal fully |  |
| `banner.ship_attacked.title` | Centre-screen banner (title 34 px, subtitle 15 px) | SHIP UNDER ATTACK |  |
| `banner.ship_upgraded.title` | Centre-screen banner (title 34 px, subtitle 15 px) | SHIP UPGRADED |  |
| `banner.ship_upgraded.sub` | Centre-screen banner (title 34 px, subtitle 15 px) | Tougher hull, a wider safe zone, harder-hitting turrets | Inconsistent name: 'safe zone'; the HUD calls it 'the ring around the ship'. Turrets: only the roof turrets, once repaired. Long for a banner (55 chars; the dark band is sized to the title). |
| `banner.behemoth.title` | Centre-screen banner (title 34 px, subtitle 15 px) | A BEHEMOTH |  |
| `banner.behemoth.sub` | Centre-screen banner (title 34 px, subtitle 15 px) | Defenders: stand firm in its path |  |
| `banner.channeler.title` | Centre-screen banner (title 34 px, subtitle 15 px) | A CHANNELER |  |
| `banner.channeler.sub` | Centre-screen banner (title 34 px, subtitle 15 px) | Interrupt its rally: stun, shove, grab |  |
| `banner.diver.title` | Centre-screen banner (title 34 px, subtitle 15 px) | A DIVER |  |
| `banner.diver.sub` | Centre-screen banner (title 34 px, subtitle 15 px) | Catch it: any stun, snare, slow, grab or shove kills it | Incomplete: a knock-up also catches it. Long for a banner (55 chars; the dark band is sized to the title). |
| `banner.warden.title` | Centre-screen banner (title 34 px, subtitle 15 px) | A WARDEN |  |
| `banner.warden.sub` | Centre-screen banner (title 34 px, subtitle 15 px) | Heal beside its prisoners to free them |  |
| `banner.juggernaut.title` | Centre-screen banner (title 34 px, subtitle 15 px) | A JUGGERNAUT |  |
| `banner.juggernaut.sub` | Centre-screen banner (title 34 px, subtitle 15 px) | Strikers cut its armour. Stagger it for everyone | Jargon: 'Stagger' means stun, grab or knock-up. 'armour' (UK) where items say 'armor'. |
| `banner.bruiser.title` | Centre-screen banner (title 34 px, subtitle 15 px) | A BRUISER |  |
| `banner.bruiser.sub` | Centre-screen banner (title 34 px, subtitle 15 px) | Defenders: stand in front of it. It hunts whoever can't | Long for a banner (55 chars; the dark band is sized to the title). |
| `banner.hex_totem.title` | Centre-screen banner (title 34 px, subtitle 15 px) | A HEX TOTEM |  |
| `banner.hex_totem.sub` | Centre-screen banner (title 34 px, subtitle 15 px) | Wingers: heal someone in its field to burn it out |  |
| `banner.burner.title` | Centre-screen banner (title 34 px, subtitle 15 px) | A BURNER |  |
| `banner.burner.sub` | Centre-screen banner (title 34 px, subtitle 15 px) | Drive it to the water's edge to put its fire out |  |
| `banner.roof_turret.title` | Centre-screen banner (title 34 px, subtitle 15 px) | ROOF TURRET ONLINE |  |
| `banner.roof_turret.sub` | Centre-screen banner (title 34 px, subtitle 15 px) | It guards the ship. Hit a foe last and its kill is yours | Unclear: its kills go to whoever hit the foe last. Long for a banner (56 chars; the dark band is sized to the title). |
| `banner.night.title` | Centre-screen banner (title 34 px, subtitle 15 px) | NIGHT |  |
| `banner.night.sub` | Centre-screen banner (title 34 px, subtitle 15 px) | At the ship: heal and slot infusions. In the wild: rest, and watch for dawn | Vague: says nothing of what camping gives (a partial heal, more with crew near). Long for a banner (75 chars; the dark band is sized to the title). |
| `banner.boss.title` | Centre-screen banner (title 34 px, subtitle 15 px) | SOMETHING IS COMING |  |
| `banner.boss.sub` | Centre-screen banner (title 34 px, subtitle 15 px) | The ship is lost. Kill it. | Unclear: 'it' is the Matriarch, unnamed; 'the ship is lost' (it just cannot be attacked in the finale). |
| `banner.victory.title` | Centre-screen banner (title 34 px, subtitle 15 px) | VICTORY |  |
| `banner.defeat.title` | Centre-screen banner (title 34 px, subtitle 15 px) | DEFEAT |  |
| `banner.player_down.title` | Centre-screen banner (title 34 px, subtitle 15 px) | PLAYER DOWN |  |
| `banner.player_down.sub` | Centre-screen banner (title 34 px, subtitle 15 px) | Only Isaac's Rekindle can raise them |  |
| `banner.revived.title` | Centre-screen banner (title 34 px, subtitle 15 px) | REVIVED |  |
| `banner.scrap_delivered.title` | Centre-screen banner (title 34 px, subtitle 15 px) | SCRAP DELIVERED |  |
| `banner.scrap_delivered.sub` | Centre-screen banner (title 34 px, subtitle 15 px) | The hull is patched |  |
| `banner.scrap_salvaged.title` | Centre-screen banner (title 34 px, subtitle 15 px) | SCRAP SALVAGED |  |
| `banner.scrap_salvaged.sub` | Centre-screen banner (title 34 px, subtitle 15 px) | It's heavy: haul it to the ship |  |
| `banner.objective_complete.title` | Centre-screen banner (title 34 px, subtitle 15 px) | OBJECTIVE COMPLETE |  |
| `banner.play_made.title` | Centre-screen banner (title 34 px, subtitle 15 px) | PLAY MADE |  |
| `banner.play_made.sub` | Centre-screen banner (title 34 px, subtitle 15 px) | {name}: {caught} caught  -  {kills} kills  -  {damage} crew damage | Long: may run past the banner band with a long hero name. Long for a banner (66 chars; the dark band is sized to the title). |
| `banner.probe.title` | Centre-screen banner (title 34 px, subtitle 15 px) | PROBE ONLINE |  |
| `banner.probe.sub` | Centre-screen banner (title 34 px, subtitle 15 px) | Its scan maps the land around it |  |
| `float.play_made` | Floating text over the world | PLAY MADE |  |
| `banner.role_burst.title` | Centre-screen banner (title 34 px, subtitle 15 px) | OPENING BURST |  |
| `banner.role_burst.sub` | Centre-screen banner (title 34 px, subtitle 15 px) | {name}: {damage} damage in the first 6 s |  |
| `float.role_burst` | Floating text over the world | BURST |  |
| `banner.role_save.title` | Centre-screen banner (title 34 px, subtitle 15 px) | SAVE |  |
| `banner.role_save.sub` | Centre-screen banner (title 34 px, subtitle 15 px) | {name} kept {ally} standing |  |
| `float.role_save` | Floating text over the world | SAVE |  |
| `banner.role_pull.title` | Centre-screen banner (title 34 px, subtitle 15 px) | CLEAN PULL |  |
| `banner.role_pull.sub` | Centre-screen banner (title 34 px, subtitle 15 px) | {name} has all {count} in {seconds} s |  |
| `float.role_pull` | Floating text over the world | PULLED |  |
| `float.cant_cast` | Floating text over the world | CAN'T CAST |  |
| `hud.target.elite_name` | Target plate | Elite {name} |  |
| `hud.target.tank_dummy` | Target plate | Tank Dummy |  |
| `hud.target.worn_down` | Target plate | Worn Down |  |
| `hud.target.training_dummy` | Target plate | Training Dummy |  |
| `hud.target.crewmate` | Target plate | Crewmate |  |
| `hud.aggro.idle` | Target plate: who the enemy is on | IDLE |  |
| `hud.aggro.taunted_by_you` | Target plate: who the enemy is on | TAUNTED BY YOU |  |
| `hud.aggro.on_you` | Target plate: who the enemy is on | ON YOU |  |
| `hud.aggro.taunted_by` | Target plate: who the enemy is on | TAUNTED BY {hero} |  |
| `enemy.taunted` | Enemy name on the target plate / boss bar | TAUNTED |  |
| `hud.aggro.on` | Target plate: who the enemy is on | ON {hero} |  |
| `hud.aggro.a_crewmate` | Target plate: who the enemy is on | A CREWMATE |  |
| `hud.aggro.confused` | Target plate: who the enemy is on | CONFUSED |  |
| `hud.aggro.on_ship` | Target plate: who the enemy is on | ON THE SHIP |  |
| `hud.aggro.casting` | Target plate: who the enemy is on | CASTING |  |
| `hud.aggro.no_hero` | Target plate: who the enemy is on | NOT ON A HERO |  |
| `hud.threat.nearest_you` | Target plate: threat bar | NEAREST: YOU |  |
| `hud.threat.you_hold` | Target plate: threat bar | YOU HOLD IT |  |
| `hud.threat.none` | Target plate: threat bar | NO THREAT |  |
| `hud.threat.yours` | Target plate: threat bar | YOUR THREAT |  |
| `hud.threat.pulling` | Target plate: threat bar | PULLING |  |
| `hud.bar.into_the_red` | Action bar and own health bar | INTO THE RED |  |
| `hud.bar.hero_and_role` | Action bar and own health bar | {hero}  -  {role} |  |
| `hud.bar.fagan_relic_chords` | Action bar and own health bar | LMB  Time Crystal    Q  Horn of the Druids    Shift  Living Metal |  |
| `hud.bar.no_core` | Action bar and own health bar | no core | Lower case, unlike the other slot labels. |
| `hud.bar.vent` | Action bar and own health bar | VENT |  |
| `hud.bar.legs` | Action bar and own health bar | legs | Unclear: lower-case 'legs' on Jeff's slot (it stands him up). |
| `hud.miles.flow` | ? | Flow {keys}  +{percent}% |  |
| `hud.miles.lock_in` | ? | LOCKED IN {seconds}s |  |
| `hud.miles.restore_wait` | ? | restore in {seconds}s |  |
| `hud.miles.restore_ready` | ? | restore ready |  |
| `hud.wade.round` | ? | Round {round} |  |
| `hud.wade.gas` | ? | Gas {gas} |  |
| `hud.wade.on_top` | ? | ON TOP |  |
| `hud.wade.back_foot` | ? | BACK FOOT |  |
| `hud.wade.tired` | ? | Tired {percent}% |  |
| `hud.wade.counter` | ? | COUNTER |  |
| `hud.wade.final_round` | ? | THE FINAL ROUND |  |
| `hud.wade.spent` | ? | SPENT |  |
| `hud.wade.clinch` | ? | CLINCH |  |
| `hud.wade.corner` | ? | In the corner. Take a call: |  |
| `hud.wade.call_option` | ? | {key}  {call} |  |
| `hud.wade.call_now` | ? | Call: {call}  {landed}/{total} |  |
| `hud.wade.call.1` | ? | 1-1-2, keep your hands up |  |
| `hud.wade.call.2` | ? | 1-2-3, double up the jab |  |
| `hud.wade.call.3` | ? | 2-3-2, go for the knockout |  |
| `hud.wade.call.4` | ? | 1H-1B-1H, head, body, head |  |
| `hud.wade.call.5` | ? | 1B-2B, work the body |  |
| `hud.wade.call.6` | ? | 1-1B-2B, jab, then the body |  |
| `hud.wade.call.7` | ? | 2-1B-2, cross, body, cross |  |
| `hud.wade.count` | ? | {count} |  |
| `hud.tooltip.cooldown` | Action bar tooltips | Cooldown {seconds}s |  |
| `hud.bar.passive` | Action bar and own health bar | Passive: {name} |  |
| `hud.bar.infusions_in_pack` | Action bar and own health bar | Infusions in pack: {count} |  |
| `hud.bar.suit_scores_pad` | Action bar and own health bar | [BACK] suit   [Y] scores |  |
| `hud.bar.suit_scores_pad_twelve` | Action bar and own health bar | [BACK] tap: suit   [BACK] hold: scores |  |
| `hud.bar.suit_scores` | Action bar and own health bar | [B] suit   [O] scores |  |
| `hud.scrap_carried` | ? | {scrap} |  |
| `hud.top.crash_site` | Top bar: round, ship, scrap | CRASH SITE |  |
| `hud.top.round` | Top bar: round, ship, scrap | ROUND {round} / {rounds}     {time} | Spacing done with runs of spaces; a translation must keep them. |
| `hud.top.night` | Top bar: round, ship, scrap | NIGHT {night}     {time} | Spacing done with runs of spaces; a translation must keep them. |
| `hud.top.final_stand` | Top bar: round, ship, scrap | FINAL STAND |  |
| `hud.top.victory` | Top bar: round, ship, scrap | VICTORY |  |
| `hud.top.defeat` | Top bar: round, ship, scrap | DEFEAT |  |
| `hud.top.ship` | Top bar: round, ship, scrap | SHIP |  |
| `hud.instance.title` | ? | {place}     {time} |  |
| `hud.instance.yard` | ? | THE YARD |  |
| `hud.instance.brood_pens` | ? | THE BROOD PENS |  |
| `hud.instance.altar` | ? | THE ALTAR APPROACH |  |
| `hud.instance.forces` | ? | Enemy forces {forces} / {required}  ({pct}%) |  |
| `hud.instance.deaths` | ? | Deaths {deaths}  (+{penalty} s) |  |
| `hud.instance.done` | ? | RUN COMPLETE     {time} |  |
| `hud.instance.wiped` | ? | THE CREW WIPED     {time} |  |
| `hud.instance.restart` | ? | A fresh run starts in {seconds} s |  |
| `hud.exit.open` | ? | The way out is open. Walk to the ring. |  |
| `hud.exit.leaving` | ? | Leaving in {seconds} s   ({here} of {counted} at the ring) |  |
| `hud.exit.label` | ? | EXIT |  |
| `hud.top.scrap_maxed` | Top bar: round, ship, scrap | Scrap {scrap}  FORT | Jargon: 'FORT' for a fully upgraded ship. |
| `hud.top.scrap_upgrade` | Top bar: round, ship, scrap | Scrap {scrap}/{cost}  [U] UPGRADE |  |
| `hud.top.scrap` | Top bar: round, ship, scrap | Scrap {scrap}/{cost} |  |
| `hud.top.ship_and_shield` | Top bar: round, ship, scrap | Ship {ship}m   Shield edge {edge}m | Inconsistent name: 'Shield edge' vs 'Blue Zone' warning. |
| `hud.top.ship_distance` | Top bar: round, ship, scrap | Ship {ship}m |  |
| `hud.top.outside_zone` | Top bar: round, ship, scrap | OUTSIDE THE BLUE ZONE | Inconsistent name: 'Blue Zone' here, 'Shield edge' on the line above. |
| `hud.top.ship_arrow` | Top bar: round, ship, scrap | SHIP |  |
| `score.title` | Scoreboard (O) and end screen | SCOREBOARD |  |
| `meter.damage` | ? | DAMAGE |  |
| `meter.healing` | ? | HEALING |  |
| `meter.stat.damage` | ? | Damage done |  |
| `meter.stat.dps` | ? | DPS |  |
| `meter.stat.healing` | ? | Healing |  |
| `meter.stat.hps` | ? | HPS |  |
| `meter.stat.taken` | ? | Damage taken |  |
| `meter.stat.threat` | ? | Threat |  |
| `meter.stat.interrupts` | ? | Interrupts |  |
| `meter.seg.current` | ? | Current fight |  |
| `meter.seg.current_short` | ? | Fight |  |
| `meter.seg.overall` | ? | Overall |  |
| `meter.seg.tip` | ? | Click: current fight or the whole run |  |
| `meter.stat.tip` | ? | Click: choose what this meter shows |  |
| `meter.no_fight` | ? | No numbers yet |  |
| `meter.source.other` | ? | Passives and other |  |
| `meter.source.break` | ? | Poise breaks |  |
| `meter.source.flash` | ? | Flash |  |
| `meter.source.slot` | ? | Ability {slot} |  |
| `meter.taken.shared` | ? | Shared from a crewmate |  |
| `meter.taken.other` | ? | Other (the storm, own costs) |  |
| `meter.taken.dot` | ? | {effect} (over time) |  |
| `meter.tip.total` | ? | {hero}: {stat} |  |
| `meter.collapse` | ? | Collapse to the header |  |
| `meter.expand` | ? | Show the bars |  |
| `meter.menu.tip` | ? | Window: duplicate, collapse, lock, close (or right click) |  |
| `meter.duplicate` | ? | Duplicate |  |
| `meter.lock` | ? | Lock |  |
| `meter.unlock` | ? | Unlock (move and resize) |  |
| `meter.close` | ? | Close |  |
| `meter.close_last` | ? | The last meter window stays open |  |
| `score.col.character` | Scoreboard (O) and end screen | Character |  |
| `score.col.score` | Scoreboard (O) and end screen | Score |  |
| `score.col.setup` | Scoreboard (O) and end screen | Setup |  |
| `score.col.plays` | Scoreboard (O) and end screen | Plays |  |
| `score.col.prevented` | Scoreboard (O) and end screen | Prevented |  |
| `score.col.saves` | Scoreboard (O) and end screen | Saves |  |
| `score.col.rating` | Scoreboard (O) and end screen | Rating |  |
| `score.col.kills` | Scoreboard (O) and end screen | Kills |  |
| `score.col.deaths` | Scoreboard (O) and end screen | Deaths |  |
| `score.col.core` | Scoreboard (O) and end screen | Core |  |
| `score.col.infusions` | Scoreboard (O) and end screen | Infusions |  |
| `suit.ascendant_name` | Suit screen (B) | {genus} Ascendant |  |
| `score.effect_graded` | Scoreboard (O) and end screen | {effect} {level} + {top} |  |
| `score.effect_graded_soon` | Scoreboard (O) and end screen | {effect} {level} + {top} (soon) | Placeholder '(soon)' shown to players. |
| `hud.camera.locked` | Camera hint, bottom left | [Y] camera: locked |  |
| `hud.camera.free` | Camera hint, bottom left | [Y] camera: free   edges pan   hold [SPACE] to recentre |  |
| `hud.camera.you` | Camera hint, bottom left | YOU |  |
| `suit.item_name` | Suit screen (B) | {genus} {part} |  |
| `suit.item_name_graded` | Suit screen (B) | {grade} {genus} {part} |  |
| `suit.effect_level` | Suit screen (B) | {tree}  {effect} (level {level}) |  |
| `suit.effect_grade` | Suit screen (B) | {tree}  {effect} ({grade}) |  |
| `suit.not_built` | Suit screen (B) |   (designed, not in the game yet) | Placeholder shown to players. |
| `suit.block.not_open` | Suit screen (B) | This slot is not open. |  |
| `suit.block.grade` | Suit screen (B) | Tier {tier} needs a {need} infusion; yours is {have}. Combine two of a genus and grade in your pack to raise it. |  |
| `suit.block.attuned` | Suit screen (B) | {tree} is attuned to {genus}: only that genus goes in it now. |  |
| `suit.block.ascended` | Suit screen (B) | You are a {genus} Ascendant: no other genus can be Exalted in your suit. |  |
| `suit.always` | Suit screen (B) | Always: {effect} |  |
| `suit.always_graded` | Suit screen (B) | Always: {effect}  (x{raw}: made of {raw} Raw) |  |
| `suit.in_the_core` | Suit screen (B) | In the core: {ability} [E] |  |
| `suit.in_a_tree` | Suit screen (B) | In a tree, plus that slot's talent: |  |
| `suit.tree_attuned_to` | Suit screen (B) | {tree}: attuned to {genus} |  |
| `suit.dead_weight` | Suit screen (B) | You are a {genus} Ascendant: this can never be slotted. |  |
| `suit.combine_hint` | Suit screen (B) | Two of these (any parts) combine into a {grade} {genus}. |  |
| `suit.cannot_exalt` | Suit screen (B) | Cannot become Exalted: you are a {genus} Ascendant. |  |
| `banner.ascendant.title` | Centre-screen banner (title 34 px, subtitle 15 px) | {genus} ASCENDANT |  |
| `banner.ascendant.you` | Centre-screen banner (title 34 px, subtitle 15 px) | You are Exalted in {genus} for the rest of the match |  |
| `banner.ascendant.other` | Centre-screen banner (title 34 px, subtitle 15 px) | {hero} is Exalted in {genus} for the rest of the match |  |
| `suit.title` | Suit screen (B) | SUIT INFUSIONS |  |
| `suit.field_station` | Suit screen (B) | FIELD STATION  (until dawn) | Two spaces before '(until dawn)': house style or slip? |
| `suit.upgrade_ship` | Suit screen (B) | UPGRADE SHIP  {scrap}/{cost} scrap  [U] |  |
| `suit.ship_maxed` | Suit screen (B) | Ship fully upgraded  (scrap {scrap}) |  |
| `suit.next_round` | Suit screen (B) | Next round in {time} |  |
| `ready.on` | Ready button (suit screen, camp) | READY  [R] |  |
| `ready.off` | Ready button (suit screen, camp) | READY UP  [R] |  |
| `suit.ready_count` | Suit screen (B) | {ready}/{crew} ready - Everyone ready starts now; timer is the hard limit. | Jargon: 'hard limit'. Long for its line. |
| `suit.at_ship` | Suit screen (B) | AT THE SHIP  [B] closes |  |
| `suit.away_from_ship` | Suit screen (B) | AWAY FROM THE SHIP  [B] closes |  |
| `suit.look_only` | Suit screen (B) | Look only: installing and combining work only beside the ship. Return to the ship to slot. |  |
| `suit.how_to` | Suit screen (B) | Pick an item, then a glowing slot (the first is your CORE, on E). One per row. Tier 3 needs 2 dots, tier 4 needs 3: drag an item onto a twin (same genus and dots) or press C to combine. | Too long for its box: runs off the right edge of the suit window at 1280 px. 'dots' is jargon for the grade pips (Refined, Exalted). |
| `suit.pack` | Suit screen (B) | PACK |  |
| `suit.pack_item` | Suit screen (B) | {item}  x{count} |  |
| `suit.combine_with` | Suit screen (B) | Combine {item} with... |  |
| `suit.pack_empty` | Suit screen (B) | Empty. Kill aliens and finish objectives to find infusions; each territory drops its own genus. |  |
| `suit.combine_button` | Suit screen (B) | COMBINE -> {grade}  [C] | '->' arrow: fine in the default font; check in a translation. |
| `suit.return_to_combine` | Suit screen (B) | Return to the ship to combine. |  |
| `suit.combine_uses` | Suit screen (B) | Uses {first} and {second}; makes one {result}. |  |
| `suit.combine_permanent` | Suit screen (B) | Permanent: it never splits back. |  |
| `suit.combine_ascended` | Suit screen (B) | You are a {genus} Ascendant: no other genus can be Exalted. |  |
| `suit.combine_needs_second` | Suit screen (B) | Needs a second {grade} {genus} infusion. |  |
| `suit.core` | Suit screen (B) | CORE |  |
| `suit.core_tooltip` | Suit screen (B) | CORE: {ability}  [E] |  |
| `suit.item_and_effect` | Suit screen (B) | {item}: {effect} |  |
| `suit.click_to_slot_core` | Suit screen (B) | Click to slot {item} as your core: |  |
| `suit.return_to_slot_core` | Suit screen (B) | Return to the ship to slot {item} as your core: |  |
| `suit.core_ability` | Suit screen (B) | {ability}  [E] |  |
| `suit.core_permanent` | Suit screen (B) | The core is permanent for this match. |  |
| `suit.core_grade_note` | Suit screen (B) | A higher grade gives the core ability nothing extra (only its part stat). |  |
| `suit.core_empty` | Suit screen (B) | Your first infusion powers the core. |  |
| `suit.node.title` | Suit screen: slot tooltips | {talent}  ({tree}, tier {tier}) |  |
| `suit.node.signature` | Suit screen: slot tooltips | {role} signature talent. | Gold ring has no words; this line is the only label for it. |
| `suit.node.needs_grade` | Suit screen: slot tooltips | Needs a {grade} infusion or better. |  |
| `suit.node.holds` | Suit screen: slot tooltips | Holds {item} ({effect}). |  |
| `suit.node.opens_later` | Suit screen: slot tooltips | Tier {tier} opens on night {night}. |  |
| `suit.node.click_to_slot` | Suit screen: slot tooltips | Click to slot {item} here. You get: |  |
| `suit.node.closes_row` | Suit screen: slot tooltips | Closes the other options in this row. |  |
| `suit.node.attunes` | Suit screen: slot tooltips | Attunes {tree} to {genus}: only {genus} goes in it after. |  |
| `suit.node.makes_ascendant` | Suit screen: slot tooltips | Makes you a {genus} Ascendant. |  |
| `suit.node.return_to_slot` | Suit screen: slot tooltips | Return to the ship to slot it here. |  |
| `suit.node.open` | Suit screen: slot tooltips | Open. Pick an infusion from your pack. |  |
| `suit.node.closed` | Suit screen: slot tooltips | Closed: another option in this row was taken. |  |
| `suit.node.capped` | Suit screen: slot tooltips | Full: a suit holds {cap} tier-3 talents, and yours has them. |  |
| `suit.node.tier3_count` | Suit screen: slot tooltips | Tier-3 talent {n} of the {cap} a suit holds. |  |
| `suit.node.fill_core` | Suit screen: slot tooltips | Fill the core first. |  |
| `suit.node.fill_row_above` | Suit screen: slot tooltips | Fill a slot in the row before it first. |  |
| `suit.summary.title` | Suit screen: right-hand summary | YOUR SUIT |  |
| `suit.summary.core` | Suit screen: right-hand summary | Core: {ability} [E] |  |
| `suit.summary.core_empty` | Suit screen: right-hand summary | Core: empty |  |
| `suit.summary.attuned` | Suit screen: right-hand summary | {tree} attuned to {genus} |  |
| `suit.summary.effects` | Suit screen: right-hand summary | Genus effects |  |
| `suit.effect_and_level` | Suit screen (B) | {effect} {level} |  |
| `suit.summary.graded` | Suit screen: right-hand summary |   + {effect} |  |
| `suit.summary.graded_soon` | Suit screen: right-hand summary |   + {effect} (soon) | Placeholder '(soon)' shown to players. |
| `suit.summary.none_yet` | Suit screen: right-hand summary |   none yet |  |
| `suit.summary.talents` | Suit screen: right-hand summary | Talents |  |
| `suit.summary.parts` | Suit screen: right-hand summary | From the items themselves |  |
| `suit.summary.part_line` | Suit screen: right-hand summary | {count} x {part}: {effect} each |  |
| `ascend.title` | Ascension confirm popup | Ascend as {genus}? |  |
| `ascend.body` | Ascension confirm popup | Your first Exalted infusion makes you a {genus} Ascendant for the rest of the match. No other genus can ever be Exalted in your suit. |  |
| `ascend.confirm` | Ascension confirm popup | ASCEND |  |
| `ascend.cancel` | Ascension confirm popup | Not yet |  |
| `pack.quick_hint` | Pack quick view (I) | Infusions you carry.  [I] closes |  |
| `pack.no_match` | Pack quick view (I) | No match running. |  |
| `pack.in_your_suit` | Pack quick view (I) | IN YOUR SUIT |  |
| `pack.installed_where` | Pack quick view (I) | {tree} tier {tier}: {talent} |  |
| `pack.nothing_installed` | Pack quick view (I) | Nothing installed yet. |  |
| `pack.open_suit` | Pack quick view (I) | OPEN SUIT TO INSTALL  [B] |  |
| `pack.where_to_install` | Pack quick view (I) | Installing and combining only work beside the ship, or at night at a field station. |  |
| `lobby.deploying` | Lobby panel before landing | DEPLOYING IN {seconds} |  |
| `lobby.waiting` | Lobby panel before landing | WAITING FOR THE CREW |  |
| `lobby.picked` | Lobby panel before landing | {picked} of {total} players have picked a character |  |
| `lobby.host_pick` | Lobby panel before landing | PICK A CHARACTER, THEN START |  |
| `lobby.host_ready` | Lobby panel before landing | YOU'RE THE HOST |  |
| `lobby.waiting_host` | Lobby panel before landing | WAITING FOR THE HOST |  |
| `lobby.host_starts` | Lobby panel before landing | {name} (the host) starts the run |  |
| `lobby.host_starts_plain` | Lobby panel before landing | The host starts the run |  |
| `lobby.start` | Lobby panel before landing | Start run |  |
| `lobby.start_hint` | Lobby panel before landing | Everyone's in. Start when the crew is ready (R). |  |
| `lobby.start_late` | Lobby panel before landing | Anyone still choosing drops in at the ship (R starts). |  |
| `lobby.crew.locked` | Lobby panel before landing | Locked in: {name} |  |
| `lobby.crew.holding` | Lobby panel before landing | Holding {name} |  |
| `lobby.crew.looking` | Lobby panel before landing | Looking at {name} |  |
| `lobby.crew.choosing` | Lobby panel before landing | Choosing |  |
| `lobby.crew.host` | Lobby panel before landing | host |  |
| `lobby.crew.you` | Lobby panel before landing | you |  |
| `lobby.lock_in` | Lobby panel before landing | Lock in |  |
| `lobby.change_hero` | Lobby panel before landing | Change hero |  |
| `lobby.waiting_for` | Lobby panel before landing | Waiting for {slot} (the host) to start the run |  |
| `lobby.waiting_crew` | Lobby panel before landing | Waiting for players: {locked} of {needed} locked in. The run starts when all {needed} are. |  |
| `lobby.admin_ready` | Lobby panel before landing | ADMIN: START WHEN READY |  |
| `lobby.cpu_fill` | Lobby panel before landing | Empty roles are filled by CPU heroes. Anyone still choosing drops in at the ship. |  |
| `lobby.lock_first` | Lobby panel before landing | Lock in a hero to start |  |
| `role.brief.title` | ? | {hero}  -  {role} |  |
| `role.brief.job_heading` | ? | Your job |  |
| `role.brief.how_heading` | ? | How you do it |  |
| `role.brief.moment_heading` | ? | Your moment |  |
| `role.brief.crew_heading` | ? | Your crew |  |
| `role.brief.crew_line` | ? | {role}: {hero} |  |
| `role.brief.crew_cpu` | ? | Roles nobody else picked are played by CPU heroes. |  |
| `role.brief.back` | ? | Back to hero select |  |
| `role.brief.start` | ? | Into the run |  |
| `role.defender.job` | ? | Hold every enemy on you, so the rest of the crew can work. |  |
| `role.defender.how` | ? | Go in first: grab the whole pack before it reaches anyone else.\|Keep enemies off your crewmates: when one is hit, pull its attacker back onto you.\|Stay where your Winger can reach you. You can't run, so pick where the fight happens.\|Your health is the crew's shield. Big hits are telegraphed: step out of them. |  |
| `role.defender.moment` | ? | CLEAN PULL: every enemy in the fight is on you within 6 seconds. |  |
| `role.winger.job` | ? | Keep the crew standing. |  |
| `role.winger.how` | ? | Watch the party frames and heal whoever is about to drop.\|You are fast: get to a crewmate in trouble before the hit lands.\|In a lull, add some damage. You are a healer first.\|A crewmate who falls can be raised once per run with your battle rez. |  |
| `role.winger.moment` | ? | SAVE: a hit that would have downed a crewmate, and they're still standing because of you. |  |
| `role.striker.job` | ? | Kill fast once the opening comes. |  |
| `role.striker.how` | ? | Let the Defender gather the pack and the Playmaker set it up, then burst.\|The first seconds of a fight count most: save your big hits for them.\|Don't pull enemies off the Defender. If they turn on you, back off.\|Kill the dangerous enemy first: casters and healers before the brutes. |  |
| `role.striker.moment` | ? | OPENING BURST: the crew's most damage in the first 6 seconds of a fight. |  |
| `role.playmaker.job` | ? | Control the fight. You deal no damage; you make the plays. |  |
| `role.playmaker.how` | ? | Stop the dangerous casts: interrupt them before they go off.\|Gather and hold enemies where the Striker can hit them all.\|Pull crewmates out of danger and push enemies away from them.\|You are fast: be where the fight needs you next. |  |
| `role.playmaker.moment` | ? | PLAY MADE: one of your abilities catches 3 or more enemies, and the crew piles in. |  |
| `menu.pause.change_hero` | Pause menu | Change hero |  |
| `menu.pause.restart_run` | Pause menu | Restart run |  |
| `menu.pause.restart_host_only` | Pause menu | Only the host can restart the run |  |
| `end.victory` | Victory / defeat screen | VICTORY |  |
| `end.defeat` | Victory / defeat screen | DEFEAT |  |
| `end.victory_line` | Victory / defeat screen | The Matriarch is dead. You made it off-world. | 'off-world' vs 'off world'. |
| `end.ship_destroyed` | Victory / defeat screen | The ship was destroyed. |  |
| `end.crew_down` | Victory / defeat screen | The whole crew went down. |  |
| `end.tag_cpu` | Victory / defeat screen |   (CPU) |  |
| `end.tag_ready` | Victory / defeat screen |   (ready) |  |
| `end.tag_top` | Victory / defeat screen |   (top for their role) |  |
| `end.waiting` | Victory / defeat screen | WAITING FOR CREW...  [R] |  |
| `end.play_again` | Victory / defeat screen | PLAY AGAIN  [R] |  |
| `down.title` | Downed overlay | YOU ARE DOWN |  |
| `down.reviving` | Downed overlay | Being revived... |  |
| `down.how_to_revive` | Downed overlay | Only Isaac's Rekindle (his battle rez) can raise you. Otherwise you are out until the next run. |  |
| `down.no_reviver` | Downed overlay | Rekindle is yours, so no one can raise you. You are out until the next run. |  |
| `recap.title` | ? | WHAT HIT YOU |  |
| `recap.hint` | ? | L: combat log |  |
| `recap.killing_blow` | ? | Killing blow: {source} ({amount}) |  |
| `recap.health` | ? | Health 5s..0s: {trail} |  |
| `recap.last5` | ? | Last 5s, by source: |  |
| `recap.biggest` | ? | Biggest hit: {amount} from {source} |  |
| `recap.panel_title` | ? | {name}: death recap |  |
| `recap.open_hint` | ? | Click: death recap |  |
| `recap.ready` | ? | Own ready: {list} |  |
| `recap.none_ready` | ? | Own ready: none |  |
| `recap.cooling` | ? | Still cooling: {list} |  |
| `recap.more` | ? | +{count} more |  |
| `log.title` | ? | Combat log (L) |  |
| `log.only_me` | ? | Only me |  |
| `log.heals` | ? | Heals |  |
| `log.empty` | ? | Nothing has happened yet. |  |
| `log.hit` | ? | hit |  |
| `log.shared` | ? | shared from a crewmate |  |
| `log.other` | ? | other |  |
| `log.down` | ? | DOWN |  |
| `log.healed_by` | ? | healed by {name} |  |
| `log.healed` | ? | healed |  |
| `log.left` | ? | {percent}% left |  |
| `prompt.outpost` | Prompt line above the action bar (objectives) | Outpost: kill every guard in the camp  ({done}/{need} down) |  |
| `prompt.med_pod_open` | Prompt line above the action bar (objectives) | [F] Open the med pod: healing for the crew |  |
| `prompt.med_pod_locked` | Prompt line above the action bar (objectives) | Med pod is locked: kill its guards first  ({done}/{need} down) |  |
| `prompt.gate` | Prompt line above the action bar (objectives) | [F] Open the gate now (wakes its guardian in a rage), or kill the guardian to open it |  |
| `prompt.frog_release` | Prompt line above the action bar (objectives) | [F] Release the frog into the pond  ({done}/{need} saved) |  |
| `prompt.frog_carry` | Prompt line above the action bar (objectives) | Carrying a frog: take it to the POND marker and press [F]  ({done}/{need} saved) |  |
| `prompt.frog_catch` | Prompt line above the action bar (objectives) | [F] Catch a frog (stay close), then carry it to the pond  ({done}/{need} saved) |  |
| `prompt.salvage` | Prompt line above the action bar (objectives) | [F] Salvage a bundle of scrap (+{scrap})  (stay close while you work) |  |
| `prompt.turret_short` | Prompt line above the action bar (objectives) | Repairing this turret takes {cost} scrap: you carry {carried}. Kill aliens for scrap |  |
| `prompt.turret_repair` | Prompt line above the action bar (objectives) | [F] Repair the turret for {cost} scrap  (you carry {carried}) |  |
| `prompt.probe_dig` | Prompt line above the action bar (objectives) | [F] Dig out the probe and boot it: its scan maps the land around it  (stay close) |  |
| `prompt.start_objective` | Prompt line above the action bar (objectives) | [F] Start objective  (stay close while you work) |  |
| `prompt.working` | Prompt line above the action bar (objectives) | Working... stay close |  |
| `prompt.probe_carry` | Prompt line above the action bar (objectives) | Probe recovered: carry it into the ring around the ship |  |
| `prompt.drop_off` | Prompt line above the action bar (objectives) | [F] Drop it off |  |
| `prompt.carry_to_drop_off` | Prompt line above the action bar (objectives) | Carry it to the drop-off and press [F] |  |
| `prompt.scrap_bank` | Prompt line above the action bar (objectives) | Carrying {scrap} scrap{heavy}: bank it in the ring around the ship  (ship {total}/{cost} to the next tier) |  |
| `prompt.scrap_heavy` | Prompt line above the action bar (objectives) |  (heavy) |  |
| `prompt.scrap_patch` | Prompt line above the action bar (objectives) | Carrying {scrap} scrap{heavy}: bank it at the ship to patch the hull |  |
| `prompt.open_suit` | Prompt line above the action bar (objectives) | [B] You have an infusion: open your suit beside the ship |  |
| `camp.title` | Night camp panel (camped away from the ship) | CAMPED IN THE WILD |  |
| `camp.allies_one` | Night camp panel (camped away from the ship) | {count} crewmate by your fire: a better night's rest. | Vague: 'a better night's rest' (a bigger heal). |
| `camp.allies_many` | Night camp panel (camped away from the ship) | {count} crewmates by your fire: a better night's rest. | Vague: 'a better night's rest' (a bigger heal). |
| `camp.alone` | Night camp panel (camped away from the ship) | Alone out here. Rest is thin. | Vague: 'Rest is thin'; the line below gives the number. |
| `camp.healed` | Night camp panel (camped away from the ship) | Healed {pct}% of your health tonight (the ship heals fully). |  |
| `camp.suit_where` | Night camp panel (camped away from the ship) | Your suit opens only at the ship or at a field station. |  |
| `camp.field_station_button` | Night camp panel (camped away from the ship) | SET UP FIELD STATION  -  {cost} scrap (you carry {carried})  [V] |  |
| `camp.field_station_hint` | Night camp panel (camped away from the ship) | Opens the suit for everyone within {metres} m of you until dawn. |  |
| `camp.not_enough_scrap` | Night camp panel (camped away from the ship) | Not enough scrap in hand. Next time: carry {cost} out, or head home before nightfall. |  |
| `camp.scrap_stays` | Night camp panel (camped away from the ship) | Your {scrap} scrap stays in your hands until you bank it. |  |
| `camp.ambush_warning` | Night camp panel (camped away from the ship) | Something is circling the camp. Expect it at dawn. | Vague: 'Something' is a dawn ambush pack. |
| `camp.finale_warning` | Night camp panel (camped away from the ship) | The finale is at the ship: you will be called home. |  |
| `camp.ready_count` | Night camp panel (camped away from the ship) | {ready}/{crew} ready - Everyone ready starts now. | Wording differs from suit.ready_count for the same thing. |
| `camp.dawn_in` | Night camp panel (camped away from the ship) | Dawn in {time} (hard limit) | Jargon: '(hard limit)'. |
| `hud.compact.death_refused` | Compact HUD | Death Refused |  |
| `hud.compact.into_the_red` | Compact HUD | Into the Red |  |
| `hud.compact.passive_key` | Compact HUD | Passive |  |
| `hud.compact.you` | Compact HUD | You |  |
| `hud.cast.volley` | Enemy cast bar | Volley - interrupt |  |
| `hud.cast.rally` | Enemy cast bar | Rally |  |
| `menu.title.press_any_key` | Title screen | Press any button to continue |  |
| `menu.charsel.in_development_row` | Character select | Kits in development | Dev wording. |
| `menu.charsel.title` | Character select | Select Your Character |  |
| `menu.charsel.role_taken` | Character select | Taken |  |
| `menu.charsel.role_your_pick` | Character select | Your pick |  |
| `menu.charsel.role_cpu` | Character select | CPU |  |
| `menu.charsel.role_row` | Character select | {role}  \|  {who} |  |
| `menu.charsel.keyboard_short` | Character select | Keys |  |
| `menu.charsel.keyboard_only` | Character select | Keyboard only |  |
| `menu.charsel.archetype_taken` | Character select | Archetype taken |  |
| `menu.charsel.kit_in_development` | Character select | Kit in development |  |
| `menu.charsel.stats` | Character select | Health {health}   Speed {speed} |  |
| `menu.charsel.concept_only` | Character select | Concept only |  |
| `menu.charsel.concept_body` | Character select | This character is designed but does not have a playable kit in the prototype yet. | Dev wording: 'prototype'. |
| `menu.charsel.key_lmb` | Character select | LMB |  |
| `menu.charsel.key_rmb_hold` | Character select | RMB (hold) |  |
| `menu.charsel.key_q` | Character select | Q |  |
| `menu.charsel.key_shift` | Character select | SHIFT |  |
| `menu.charsel.cooldown` | Character select | ({seconds}s) |  |
| `menu.charsel.core_hint` | Character select | E: core ability from your first alien infusion |  |
| `menu.charsel.pick_hint` | Character select | Pick a character. Green frames are playable in this prototype. | Dev wording: 'prototype'. |
| `menu.charsel.confirm` | Character select | Confirm Selection |  |
| `menu.charsel.select_prompt` | Character select | Select a Character |  |
| `menu.main.window_title` | Main menu | Blue Zone | Name: 'Blue Zone' (the title art's name) vs 'Alien Arena' in the design docs. Decide the game's name. |
| `menu.main.heading` | Main menu | Main Menu |  |
| `menu.away.running` | Main menu while your match runs on | Your crew's match is still running. |  |
| `menu.away.ended` | Main menu while your match runs on | The match you left has ended. |  |
| `menu.away.landing` | Main menu while your match runs on | Your crew is landing without you. |  |
| `menu.away.round` | Main menu while your match runs on | Your crew is out in round {round} without you. |  |
| `menu.away.night` | Main menu while your match runs on | Your crew is camped for the night {night} without you. |  |
| `menu.away.boss` | Main menu while your match runs on | Your crew is fighting the Matriarch without you. |  |
| `menu.away.over` | Main menu while your match runs on | Your crew's match is over. |  |
| `menu.away.hint` | Main menu while your match runs on | Rejoin drops you back in at the ship. Abandon gives up your place. |  |
| `menu.main.rejoin` | Main menu | Rejoin |  |
| `menu.main.play_again` | Main menu | Play again |  |
| `menu.main.abandon` | Main menu | Abandon |  |
| `menu.main.settings` | Main menu | Settings |  |
| `menu.main.quit` | Main menu | Quit |  |
| `menu.home.game_name` | ? | BLUE ZONE |  |
| `menu.home.here` | ? | Home |  |
| `menu.home.dungeon` | ? | Instance 0 |  |
| `menu.home.change_hero` | ? | Change hero |  |
| `menu.home.needs_keyboard` | ? | {hero} needs a keyboard. Change hero to play with a controller. |  |
| `menu.home.cpu` | ? | CPU |  |
| `menu.home.later` | ? | {modes}: coming later. |  |
| `menu.home.play` | ? | Play |  |
| `menu.home.solo` | ? | Solo with AI |  |
| `menu.home.solo_hint` | ? | Fight down through Instance 0 with a CPU crew. |  |
| `menu.home.solo_failed` | ? | Could not start a solo run. |  |
| `menu.home.heroes` | ? | Heroes |  |
| `menu.home.shop` | ? | Shop |  |
| `menu.home.shop_hint` | ? | coming later |  |
| `menu.home.back` | ? | Back |  |
| `menu.pick.role` | ? | Choose your role |  |
| `menu.pick.hero` | ? | Choose your hero |  |
| `menu.pick.choose` | ? | Choose |  |
| `menu.pick.abilities` | ? | See all abilities |  |
| `menu.pick.isaac` | ? | Healing past full fills your lantern, and Kindle spends it. |  |
| `menu.pick.miles` | ? | You type your abilities. Every clean streak makes them stronger. |  |
| `menu.pick.valthor` | ? | Hold your domain and nothing moves you. Then hand the danger to a friend. |  |
| `menu.pick.volgore` | ? | The more you are hurt, the harder and faster your blows land. |  |
| `menu.pick.mina` | ? | Explosions near you make you tougher, so stay close to the blast. |  |
| `menu.pick.wade` | ? | A lethal hit only knocks you down. Beat the count and get back up. |  |
| `menu.pick.judas` | ? | Prepare a technique, then draw. Strike in the golden window for Mastery. |  |
| `menu.pick.zephyr` | ? | Spend Static with Squall to speed up the crew around you. |  |
| `heroes.buttons` | ? | Buttons |  |
| `heroes.row_plain` | ? | Plain keys |  |
| `heroes.row_shift_key` | ? | With Shift held |  |
| `heroes.row_shift_pad` | ? | With LT held |  |
| `heroes.auto` | ? | Auto-attack |  |
| `heroes.slot_empty` | ? | Not set |  |
| `heroes.suit_tree` | ? | Suit tree |  |
| `heroes.suit_soon` | ? | Coming with the suit rework. |  |
| `heroes.story` | ? | Story |  |
| `heroes.story_none` | ? | No story yet. |  |
| `heroes.none` | ? | No heroes yet. |  |
| `heroes.scroll` | ? | Scroll: mouse wheel, Page Up and Down, LB and RB. |  |
| `menu.lobby.you` | ? | You |  |
| `menu.lobby.player` | ? | Player {number} |  |
| `menu.lobby.open` | ? | Open |  |
| `menu.lobby.training` | ? | Training |  |
| `menu.lobby.training_hint` | ? | Practice on dummies. Just you. |  |
| `menu.lobby.tutorial` | ? | Tutorial |  |
| `menu.lobby.tutorial_hint` | ? | Coming later. |  |
| `menu.lobby.direct` | ? | Direct |  |
| `menu.lobby.direct_hint` | ? | Join a host. |  |
| `menu.lobby.quick_play` | ? | Quick play |  |
| `menu.lobby.ranked` | ? | Ranked |  |
| `menu.lobby.later_hint` | ? | Coming later. |  |
| `menu.lobby.no_address` | ? | No host address. Set one in Settings. |  |
| `menu.lobby.direct_trying` | ? | Reaching {host}... |  |
| `menu.lobby.direct_cancel` | ? | Cancel |  |
| `menu.lobby.direct_not_found` | ? | Could not find {host}. Check the address in Settings. |  |
| `menu.lobby.direct_no_answer` | ? | {host} did not answer. Is it running, and is Tailscale on? |  |
| `menu.lobby.direct_launch_failed` | ? | Could not join the host. Try Direct again. |  |
| `menu.lobby.direct_host_gone` | ? | {host} stopped answering. Pick Direct to try again. |  |
| `menu.lobby.password_title` | ? | {host} needs a password. |  |
| `menu.lobby.password_hint` | ? | Password |  |
| `menu.lobby.password_join` | ? | Join |  |
| `menu.lobby.password_wrong` | ? | That password was not accepted. Try again. |  |
| `menu.lobby.password_wait` | ? | Too many tries. Wait a moment, then try again. |  |
| `menu.lobby.password_pad` | ? | A password needs a keyboard. Plug one in, or cancel. |  |
| `menu.lobby.link_lost` | ? | Connection lost. Trying again. |  |
| `menu.lobby.training_failed` | ? | Could not start Training. |  |
| `menu.settings.window_title` | Settings window | Settings |  |
| `menu.settings.audio` | Settings window | Audio |  |
| `menu.settings.master` | Settings window | Master |  |
| `menu.settings.music` | Settings window | Music |  |
| `menu.settings.sfx` | Settings window | Sound effects |  |
| `menu.settings.mute` | Settings window | Mute all (M) |  |
| `menu.settings.controls` | Settings window | Controls |  |
| `menu.settings.classic` | Settings window | Classic: click to move |  |
| `menu.settings.classic_tip` | Settings window | RMB moves, or attacks the enemy under the cursor. A then LMB attack-moves; S stops. W casts your second ability. Move before a swing lands to cancel it. | Long tooltip; check it fits. |
| `menu.settings.modern` | Settings window | Modern: WASD |  |
| `menu.settings.modern_tip` | Settings window | WASD moves. LMB auto-attacks the enemy under the cursor, or the nearest. RMB casts your second ability. A swing roots you until it ends. | Long tooltip; check it fits. |
| `menu.settings.display` | Settings window | Display |  |
| `menu.settings.fullscreen` | Settings window | Full screen (Alt+Enter) |  |
| `menu.settings.fullscreen_tip` | Settings window | Borderless, at your desktop's size. The picture keeps its shape: a wider screen gets bars at the sides, not a wider view. While you play with the camera unlocked the cursor stays in the window so the edges can scroll it; Alt+Tab or a menu lets it go. |  |
| `menu.settings.nameplates` | Settings window | Nameplates (Z) |  |
| `menu.settings.terminal_cancel` | Settings window | MILES: right-click cancels the line |  |
| `menu.settings.terminal_cancel_tip` | Settings window | Off: a right-click does nothing while MILES is typing. Esc always cancels. |  |
| `menu.settings.nameplates_tip` | Settings window | Health bars and names over heads. Casts, warnings and damage numbers always show. |  |
| `menu.settings.replay_intro` | Settings window | Replay the intro next launch |  |
| `menu.settings.replay_intro_tip` | Settings window | Forgets that you finished the tutorial, so the game opens on the title next time. Nothing else is reset. (Greyed out until you have finished it.) |  |
| `menu.settings.direct` | Settings window | Direct |  |
| `menu.settings.host` | Settings window | Host address |  |
| `menu.settings.host_hint` | Settings window | 100.64.0.10 or my-host |  |
| `menu.settings.host_tip` | Settings window | The host Direct joins. An address like 100.64.0.10, or a name like my-host. Add :port if it is not 1234. |  |
| `menu.settings.host_bad` | Settings window | Not an address. Use 100.64.0.10 or my-host. |  |
| `menu.settings.host_pad` | Settings window | Type this with a keyboard. |  |
| `menu.settings.done` | Settings window | Done |  |
| `menu.pause.window_title` | Pause menu | Paused |  |
| `menu.pause.heading` | Pause menu | Game Paused |  |
| `menu.pause.resume` | Pause menu | Resume (ESC) |  |
| `menu.pause.leave` | Pause menu | Leave to Main Menu |  |
| `reconnect.title` | ? | Connection lost |  |
| `reconnect.trying` | ? | Reconnecting: try {n} of {max} |  |
| `reconnect.next` | ? | Next try in {seconds} s |  |
| `reconnect.kept` | ? | Your hero is held while you are away. |  |
| `reconnect.gave_up` | ? | Could not reconnect. |  |
| `reconnect.now` | ? | Trying now... |  |
| `reconnect.retry` | ? | Try again ({key}) |  |
| `reconnect.menu` | ? | Main menu ({key}) |  |
| `crew.down` | Crew cards (left) and help pings | DOWN |  |
| `crew.help` | Crew cards (left) and help pings | HELP! |  |
| `crew.low` | Crew cards (left) and help pings | LOW |  |
| `crew.card_line` | Crew cards (left) and help pings | {hero}  {status} |  |
| `crew.help_called` | Crew cards (left) and help pings | HELP CALLED |  |
| `intro.skip` | Landing intro | Hold SPACE to skip |  |
| `world.objective.scrapyard` | Labels in the world | Scrapyard |  |
| `world.objective.derelict_turret` | Labels in the world | Derelict Turret |  |
| `world.objective.outpost` | Labels in the world | Outpost |  |
| `world.objective.med_pod` | Labels in the world | Med Pod |  |
| `world.objective.crashed_probe` | Labels in the world | Crashed Probe |  |
| `world.objective.frogs` | Labels in the world | Frogs | Short label vs the prompt's wording ('Save the frogs'). |
| `world.objective.toxic_spores` | Labels in the world | Toxic Spores |  |
| `world.objective.guarded_gate` | Labels in the world | Guarded Gate |  |
| `world.objective.pit_trap` | Labels in the world | Pit Trap |  |
| `world.objective.tripwire` | Labels in the world | Tripwire |  |
| `world.objective.generic` | Labels in the world | Objective |  |
| `banner.pickup.title` | Centre-screen banner (title 34 px, subtitle 15 px) | + {genus} {part} |  |
| `banner.pickup.sub` | Centre-screen banner (title 34 px, subtitle 15 px) | Infusion! Slot it into your suit at the ship  [B] |  |
| `world.scrap_pile` | Labels in the world | SCRAP +{amount} |  |
| `world.lifeline` | Labels in the world | LIFELINE |  |
| `world.no_anchor` | Labels in the world | NO ANCHOR |  |
| `world.diver_warning` | Labels in the world | ! DIVER ! |  |
| `world.hellbrand` | Labels in the world | HELLBRAND x{stacks}  {seconds} s |  |
| `world.hellbrand_cure` | Labels in the world | stand in the Flaying Sweep |  |
| `world.cast.volley` | Labels in the world | VOLLEY - INTERRUPT |  |
| `world.cast.rally` | Labels in the world | RALLY |  |
| `world.cast.atrophy` | Labels in the world | TOXIC ATROPHY - INTERRUPT |  |
| `run_recap.title` | ? | RUN COMPLETE |  |
| `run_recap.time` | ? | Time {time} |  |
| `run_recap.no_deaths` | ? | No deaths |  |
| `run_recap.col.damage` | ? | DAMAGE |  |
| `run_recap.col.healing` | ? | HEALING |  |
| `run_recap.col.deaths` | ? | DEATHS |  |
| `run_recap.you` | ? | YOU |  |
| `run_recap.cpu` | ? | CPU |  |
| `run_recap.crew` | ? | THE CREW |  |
| `run_recap.more` | ? | + {count} more |  |
| `run_recap.moments` | ? | ROLE MOMENTS |  |
| `run_recap.moment.burst` | ? | OPENING BURST  {name}: {damage} damage in the first 6 s |  |
| `run_recap.moment.save` | ? | SAVES  {name}: {count} |  |
| `run_recap.moment.pull` | ? | CLEAN PULL  {name}: all {count} in {seconds} s |  |
| `run_recap.moment.play` | ? | PLAY MADE  {name}: {count} |  |
| `prompt.hint` | Prompt line above the action bar (objectives) | {key:dismiss} to close |  |
| `prompt.first_pull` | Prompt line above the action bar (objectives) | A pack is coming for the crew. Fight it together. |  |
| `prompt.first_telegraph` | Prompt line above the action bar (objectives) | A red mark on the ground is an attack about to land. Step out of it before it fills. |  |
| `prompt.first_gear` | Prompt line above the action bar (objectives) | You picked up gear. Press {key:suit} to open your suit and slot it in. |  |
| `prompt.first_suit_slot` | Prompt line above the action bar (objectives) | Slotted. Gear in your suit changes what your abilities do. |  |
| `prompt.first_boss` | Prompt line above the action bar (objectives) | The boss is here. Watch for its red marks and keep moving. |  |
