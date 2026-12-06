#include "ArenaData.h"

#include <algorithm>
#include <cassert>
#include <cmath>
#include <cstdio>

namespace Arena {

const char* genusName(Genus g) {
  switch (g) {
    case Genus::Venoxarid:
      return "Venoxarid";
    case Genus::Cerebrian:
      return "Cerebrian";
    case Genus::Frigidariant:
      return "Frigidariant";
    case Genus::Magnarok:
      return "Magnarok";
    default:
      return "None";
  }
}

Genus fieldedGenus(Genus territory) {
  if (territory == Genus::None) return Genus::None;
  return hasThugRoster(territory) ? territory : Genus::Venoxarid;
}

Genus genusForDirection(float dx, float dy) {
  // Screen space, y grows downward. Quadrants are split along the diagonals
  // so each genus owns one compass direction from the ship.
  if (std::abs(dx) >= std::abs(dy)) {
    return dx >= 0.0f ? Genus::Magnarok : Genus::Cerebrian;  // east / west
  }
  return dy >= 0.0f ? Genus::Venoxarid : Genus::Frigidariant;  // south / north
}

// Stats follow the alien-arena .yml files (25 / 100 / 300 health, 1.0 / 0.5 /
// 0.35 relative speed) with numbers tuned for this prototype.
static const EnemyKindDef ENEMY_DEFS[static_cast<int>(EnemyKind::Count)] = {
    // name, genus, tier, hp, speed, radius, dmg, range, windup, cooldown,
    // score, scale
    // The Venoxarid grunt: a hero-sized street thug. Fewer and tougher than
    // the swarmers of the other genera, with a slower, bigger tell.
    {"Venoxarid Grunt", Genus::Venoxarid, EnemyTier::Swarmer, 70, 150, 16, 9,
     48, 450, 1500, 25, 1.0f},
    // Retired with the Venoxarid simplification; kept so indices hold.
    {"Venomire", Genus::Venoxarid, EnemyTier::Caster, 95, 115, 18, 12, 330, 600,
     2300, 30, 1.0f},
    {"Serpentide", Genus::Venoxarid, EnemyTier::Brute, 340, 85, 34, 30, 85, 950,
     2900, 100, 1.0f},

    {"Psymite", Genus::Cerebrian, EnemyTier::Swarmer, 24, 205, 12, 5, 36, 330,
     1250, 10, 1.0f},
    {"Cerebrax", Genus::Cerebrian, EnemyTier::Caster, 85, 120, 18, 13, 360, 650,
     2400, 30, 1.0f},
    {"Synaptogon", Genus::Cerebrian, EnemyTier::Brute, 310, 88, 34, 28, 85, 900,
     3000, 100, 1.0f},

    {"Glacili", Genus::Frigidariant, EnemyTier::Swarmer, 32, 185, 12, 5, 36,
     370, 1350, 10, 1.0f},
    {"Cryothor", Genus::Frigidariant, EnemyTier::Caster, 110, 110, 18, 11, 320,
     650, 2500, 30, 1.0f},
    {"Frosthulm", Genus::Frigidariant, EnemyTier::Brute, 400, 78, 34, 28, 85,
     1000, 3100, 100, 1.0f},

    {"Emberclad", Genus::Magnarok, EnemyTier::Swarmer, 26, 200, 12, 7, 36, 350,
     1300, 10, 1.0f},
    {"Pyroclast", Genus::Magnarok, EnemyTier::Caster, 90, 118, 18, 16, 340, 600,
     2300, 30, 1.0f},
    {"Lavaforge", Genus::Magnarok, EnemyTier::Brute, 330, 85, 34, 38, 85, 950,
     2800, 100, 1.0f},

    {"The Matriarch", Genus::None, EnemyTier::Boss, 4200, 92, 62, 55, 130, 1100,
     2300, 500, 2.0f},

    // City civilians. No damage and no reach: they cannot attack. Frail,
    // and worth little score, so they are never the efficient kill.
    {"Venoxarid Grandma", Genus::Venoxarid, EnemyTier::Swarmer, 30, 95, 14, 0,
     0, 0, 0, 5, 1.0f},
    {"Venoxarid Kid", Genus::Venoxarid, EnemyTier::Swarmer, 20, 190, 11, 0, 0,
     0, 0, 5, 1.0f},
    {"Venoxarid Businessman", Genus::Venoxarid, EnemyTier::Swarmer, 40, 150,
     15, 0, 0, 0, 0, 5, 1.0f},

    // The Juggernaut: twice a hero, slow, a big telegraphed overhead slam.
    // Its hide turns everyone but a Striker until it is staggered, and it
    // heals whenever nobody is really hurting it (Tuning::JUGGERNAUT_*).
    {"Venoxarid Juggernaut", Genus::Venoxarid, EnemyTier::Brute, 1600, 70, 30,
     30, 90, 1000, 2800, 150, 1.0f},
    // The Behemoth: three heroes wide, slow, walks on the ship and smashes
    // it; a two-fist smash on whoever blocks it (Tuning::BEHEMOTH_*).
    {"Venoxarid Behemoth", Genus::Venoxarid, EnemyTier::Brute, 6000, 55, 44,
     70, 70, 1300, 2600, 200, 1.0f},
    // The Channeler: a hero-sized priest. A weak bolt between rallies
    // (Tuning::CHANNELER_*); the rally is what it is for.
    {"Venoxarid Channeler", Genus::Venoxarid, EnemyTier::Caster, 480, 120, 16,
     8, 300, 700, 2600, 80, 1.0f},
    // The Diver: a lean runner that is never hurt, only caught
    // (Tuning::DIVER_*). Health is for the bar; damage does nothing.
    {"Venoxarid Diver", Genus::Venoxarid, EnemyTier::Caster, 200, 210, 15,
     22, 60, 1000, 1000, 120, 1.0f},
    // The Warden: a jailer one and a half heroes big, slow under its load,
    // a chain-yank swing (Tuning::WARDEN_*).
    {"Venoxarid Warden", Genus::Venoxarid, EnemyTier::Brute, 1400, 85, 34, 26,
     95, 900, 2600, 160, 1.0f},
    // A withered prisoner: dragged on a chain; never fights.
    {"Withered prisoner", Genus::Venoxarid, EnemyTier::Swarmer, 60, 170, 13, 0,
     0, 1000, 1000, 0, 1.0f},
};

const EnemyKindDef& enemyDef(EnemyKind kind) {
  int index = static_cast<int>(kind);
  assert(index >= 0 && index < static_cast<int>(EnemyKind::Count));
  return ENEMY_DEFS[index];
}

EnemyKind enemyKindFor(Genus genus, EnemyTier tier) {
  if (tier == EnemyTier::Boss || genus == Genus::None) return EnemyKind::Boss;
  if (genus == Genus::Venoxarid) return EnemyKind::VenoxaridGrunt;
  int index = (static_cast<int>(genus) - 1) * 3 + static_cast<int>(tier);
  return static_cast<EnemyKind>(index);
}

bool isCivilian(EnemyKind kind) {
  return kind == EnemyKind::VenoxaridGrandma ||
         kind == EnemyKind::VenoxaridKid ||
         kind == EnemyKind::VenoxaridBusinessman;
}

bool hasThugRoster(Genus genus) { return genus == Genus::Venoxarid; }

const EliteTuning& eliteTuning(EnemyKind kind) {
  // The Venoxarid elite is the enforcer: 1.5x the grunt's size, and the
  // pack's heavy now that the brute is gone.
  static const EliteTuning THUG = {4.0f, 2.0f, 1.5f, 0.85f, 1.3f};
  static const EliteTuning REGULAR = {2.2f, 1.3f, 1.15f, 1.0f, 1.0f};
  return kind == EnemyKind::VenoxaridGrunt ? THUG : REGULAR;
}

bool eliteHasOwnActor(EnemyKind kind) {
  return kind == EnemyKind::VenoxaridGrunt;
}

const char* enemyActorName(EnemyKind kind, bool elite) {
  if (kind == EnemyKind::VenoxaridGrunt) {
    return elite ? "VenoxaridElite" : "VenoxaridGrunt";
  }
  switch (kind) {
    case EnemyKind::Boss:
      return "VenoxaridOverlord";
    case EnemyKind::VenoxaridGrandma:
      return "VenoxaridGrandma";
    case EnemyKind::VenoxaridKid:
      return "VenoxaridKid";
    case EnemyKind::VenoxaridBusinessman:
      return "VenoxaridBusinessman";
    case EnemyKind::VenoxaridJuggernaut:
      return "VenoxaridJuggernaut";
    case EnemyKind::VenoxaridBehemoth:
      return "VenoxaridBehemoth";
    case EnemyKind::VenoxaridChanneler:
      return "VenoxaridChanneler";
    case EnemyKind::VenoxaridDiver:
      return "VenoxaridDiver";
    case EnemyKind::VenoxaridWarden:
      return "VenoxaridWarden";
    case EnemyKind::VenoxaridPrisoner:
      return "VenoxaridPrisoner";
    default:
      return enemyDef(kind).name;
  }
}

const char* archetypeName(Archetype a) {
  switch (a) {
    case Archetype::Defender:
      return "Defender";
    case Archetype::Striker:
      return "Striker";
    case Archetype::Winger:
      return "Winger";
    case Archetype::Playmaker:
      return "Playmaker";
  }
  return "";
}

// Kit text mirrors the "Character Concepts" design doc. Numbers are prototype
// tuning; the behaviour is implemented in src/CharacterKits.cpp.
static const KitInfo KITS[] = {
    {CharacterId::Suds,
     "Suds",
     "the Brew Brawler",
     Archetype::Defender,
     320.0f,
     240.0f,
     "Frothy",
     "When a nearby creature loses Guard it gains Wound for the damage the "
     "Guard prevented.",
     {
         {"Brew Toss",
          "Lob a brew. Small splash damage; everything hit gains +3 Guard.",
          550.0f, AbilityMode::Tap, 0.0f},
         {"Frothy Cleanse",
          "Hold: belch in a cone. Cleanses Wound and purges Guard. Allies go "
          "Berserk, enemies are Stunned.",
          6000.0f, AbilityMode::Charge, 900.0f},
         {"Round's On Me!",
          "Toss six brews in quick succession. Everything splashed is "
          "taunted: it fights Suds for 3s.",
          10000.0f, AbilityMode::Tap, 0.0f},
         {"What's In This Stuff?",
          "Double Guard and Wound stacks nearby. Allies gain Fortified, "
          "enemies gain Weakened.",
          12000.0f, AbilityMode::Tap, 0.0f},
     }},
    {CharacterId::Gravon,
     "Gravon",
     "the Undying Blade",
     Archetype::Striker,
     240.0f,
     205.0f,
     "Soulblade",
     "Gravon is the blade; the man is its host, with his own health. When "
     "the host falls the blade lies exposed for 15s (-1s per nearby enemy "
     "death), then raises him. An ally who touches the blade carries it "
     "safely on their back.",
     {
         {"Titan's Slash",
          "A slow, heavy, flat swing through the whole half-circle in front "
          "of him. The first heaves the blade off his back.",
          1000.0f, AbilityMode::Tap, 0.0f},
         {"Ravager's Edge",
          "Hold, rooted: throw the blade over into a wide area ahead; its "
          "weight drags him down after it, and he must heave it out again. "
          "Full charge "
          "grants Sharpened and a guaranteed critical hit.",
          5000.0f, AbilityMode::Charge, 1500.0f},
         {"Fury of the Blade",
          "Gain Empowered and Haste. While either is active, hits reduce "
          "Blade Rush's cooldown.",
          14000.0f, AbilityMode::Tap, 0.0f},
         {"Blade Rush", "Slide forward, then stab the first enemy ahead.",
          7000.0f, AbilityMode::Tap, 0.0f},
     }},
    // Twelve-slot, the lantern healer (docs/design/ISAAC_KIT.md): thick,
    // slow heals, big saves on long cooldowns, and a lantern that stores
    // what he pours into it for Kindle. Working copy for a human's pass.
    {CharacterId::Isaac,
     "Isaac",
     "the Beacon",
     Archetype::Winger,
     220.0f,
     260.0f,
     "Beacon",
     "Healing past full pours into your lantern as Light, up to its capacity. "
     "Kindle sets it free.",
     {
         {"Palm of Light",
          "Auto-attack: an open-handed strike of light. Restores a little "
          "mana and builds Devotion. On an ally, a small heal.",
          800.0f, AbilityMode::Tap, 0.0f, nullptr, false,
          "assets/ui/abilities/isaac_auto_palm_of_light.png"},
         {"Benediction",
          "Cast: a great blessing on one ally, healing half their health. "
          "Devotion shortens the cast; at full Devotion it is instant. "
          "Healing past full pours into your lantern.",
          0.0f, AbilityMode::Tap, 0.0f, nullptr, true,
          "assets/ui/abilities/isaac_q_benediction.png", 2500.0f},
         {"Mending",
          "Cast: a quick heal that also cleanses one debuff. Leaves Grace: "
          "your next Benediction on that ally casts 50% faster.",
          0.0f, AbilityMode::Tap, 0.0f, nullptr, true,
          "assets/ui/abilities/isaac_w_mending.png", 1200.0f},
         {"Hallowing",
          "Cast: blesses an ally with light that heals over 10 sec. Each "
          "pulse on a hurt ally builds Devotion; pulses on a healthy one fill "
          "your lantern instead.",
          0.0f, AbilityMode::Tap, 0.0f, nullptr, true,
          "assets/ui/abilities/isaac_e_hallowing.png", 1500.0f},
     },
     true,
     {
         {},  // 4: the infusion core (not keyed on this layout yet)
         {"Ray of Benevolence",
          "A two-handed push of light in a cone. Slows enemies, lightly heals "
          "allies in it, and gives Devotion and mana for each enemy hit.",
          8000.0f, AbilityMode::Tap, 0.0f, "Ray", true,
          "assets/ui/abilities/isaac_sq_ray_of_benevolence.png"},
         {"Sanctuary",
          "An ally takes no damage for 4 sec. Cast it on your lantern to store "
          "it for Kindle.",
          45000.0f, AbilityMode::Tap, 0.0f, nullptr, true,
          "assets/ui/abilities/isaac_sw_sanctuary.png"},
         {"Martyr's Vow",
          "For 8 sec, you take 30% of the damage dealt to an ally.",
          60000.0f, AbilityMode::Tap, 0.0f, "Martyr's Vow", true,
          "assets/ui/abilities/isaac_se_martyrs_vow.png"},
         {"Dawn",
          "For 10 sec, your Devotion stays full, and every heal you land also "
          "heals everyone in your lantern's light.",
          120000.0f, AbilityMode::Tap, 0.0f, nullptr, true,
          "assets/ui/abilities/isaac_r_dawn.png"},
         {},  // 9: Flash (not keyed on this layout yet)
         {"Kindle",
          "Off the global cooldown, even mid-cast: throw open your lantern. "
          "Its Light heals everyone in its light, and a stored Sanctuary or "
          "Last Light lands on each of them.",
          10000.0f, AbilityMode::Tap, 0.0f, nullptr, false,
          "assets/ui/abilities/isaac_d_kindle.png"},
         {"Lantern",
          "Off the global cooldown, even mid-cast: set your lantern on an "
          "ally or the ground. Press again to move it. It stores your "
          "overflowing healing as Light.",
          1500.0f, AbilityMode::Tap, 0.0f, nullptr, false,
          "assets/ui/abilities/isaac_f_lantern.png"},
         {"Last Light",
          "Instantly heal an ally to full. Cast it on your lantern to store "
          "it for Kindle.",
          180000.0f, AbilityMode::Tap, 0.0f, nullptr, true,
          "assets/ui/abilities/isaac_sr_last_light.png"},
         {"Answered Prayer",
          "Off the global cooldown, mid-cast: arm the heal you are casting. If "
          "its target would die before it lands, it lands at once and they "
          "live.",
          20000.0f, AbilityMode::Tap, 0.0f, "Answered Prayer", false,
          "assets/ui/abilities/isaac_sd_answered_prayer.png"},
         {"Intercession",
          "Leap to an ally and take the next heavy hit meant for them.",
          30000.0f, AbilityMode::Tap, 0.0f, nullptr, true,
          "assets/ui/abilities/isaac_sf_intercession.png"},
     },
     "assets/ui/abilities/isaac_passive.png"},
    {CharacterId::Jeff,
     "Jeff",
     "G3F-0427, the Recycler Bot",
     Archetype::Striker,
     260.0f,
     240.0f,
     "Biomass Reactor",
     "Each stack of Resonance (up to 10) makes G3F 3% faster and its damage "
     "5% higher. Resonance fades 20s after the last harvest.",
     {
         {"Thermal Disassembly",
          "A cutting beam that damages the first enemy in line. Firing "
          "builds heat; at full heat it overheats and must reload. Heat "
          "drains when not firing.",
          180.0f, AbilityMode::Tap, 0.0f, "Thermal Beam"},
         {"Acquire Biomass",
          "Hold, then release: vacuum up the remains of slain enemies around "
          "you, +1 Resonance each. Hold longer to reach farther. Any enemy "
          "killed by anyone leaves remains for 12s.",
          800.0f, AbilityMode::Charge, 1400.0f, "Acquire Biomass"},
         {"Reverse of Installation",
          "Fire a wide, piercing beam of radiation that damages every enemy "
          "in its line. Discharges all Resonance: +16 damage per stack.",
          11000.0f, AbilityMode::Tap, 0.0f, "Reverse Install"},
         {"They See Me Rollin'",
          "Reassemble the legs into tank treads: double base run speed and "
          "+2 Haste. Press again, or use Acquire Biomass, to stand back up on "
          "legs.",
          1200.0f, AbilityMode::Tap, 0.0f, "Rollin'"},
     }},
    // Twelve-slot, the first caster (docs/design/ZEPHYR_KIT.md). Working
    // copy for a human's pass, as Volgore's was.
    {CharacterId::Zephyr,
     "Zephyr",
     "the Galewalker",
     Archetype::Playmaker,
     240.0f,
     265.0f,
     "Tailwind",
     "Spending Static with Squall gives you and allies near you Tailwind: "
     "Haste, a stack per 2 Static spent, up to 5. It fades a stack at a time "
     "10 sec after your last Squall. Each Static you hold also speeds your "
     "casts.",
     {
         {"Gust", "Auto-attack: a punch of compressed air. A little poise.",
          700.0f, AbilityMode::Tap, 0.0f},
         {"Rising Gale",
          "Cast: a rising gust at your target that adds Static. Each Static "
          "makes it hit harder, shake harder and cost more. At 4 Static it is "
          "Thunderbolt: lightning on your target for double a full gale's "
          "poise, without spending Static.",
          0.0f, AbilityMode::Tap, 0.0f, "Rising Gale", true,
          "assets/ui/abilities/zephyr_q_rising_gale.png", 1000.0f},
         {"Vortex",
          "Hold: spin up a vortex that drags enemies to its centre. Release "
          "to set them down together, a little shaken.",
          9000.0f, AbilityMode::Charge, 1200.0f, nullptr, true,
          "assets/ui/abilities/zephyr_w_vortex.png"},
         {"Squall",
          "Spend all your Static: a slow squall rolls at your target and "
          "bursts over everything around it, 10 poise per Static (double on "
          "your target). Gives the crew Tailwind.",
          0.0f, AbilityMode::Tap, 0.0f, nullptr, true,
          "assets/ui/abilities/zephyr_e_squall.png"},
     },
     true,
     {
         {},  // 4: the infusion core (not keyed on this layout yet)
         {"Stolen Breath",
          "Interrupt: a blade of wind at the enemy under the cursor (casters "
          "first). Stops any cast and Silences it for 4 sec. Costs no mana.",
          8000.0f, AbilityMode::Tap, 0.0f, "Stolen Breath", false,
          "assets/ui/abilities/zephyr_sq_stolen_breath.png"},
         {"Pressure Drop",
          "The air collapses on one enemy: a large burst of poise. Break it "
          "the moment it winds up.",
          12000.0f, AbilityMode::Tap, 0.0f, "Pressure Drop", false,
          "assets/ui/abilities/zephyr_sw_pressure_drop.png"},
         {"Thunderclap",
          "Lightning strikes you. Enemies around you are thrown back and "
          "shaken, the closer the harder.",
          15000.0f, AbilityMode::Tap, 0.0f, "Thunder clap", false,
          "assets/ui/abilities/zephyr_se_thunderclap.png"},
         {"Hurricane",
          "Channel: become the eye of a hurricane. Your Static fills, and for "
          "10 sec enemies drift toward you and your poise is doubled. A Storm "
          "Cell seeded in it erupts as it collapses.",
          90000.0f, AbilityMode::Tap, 0.0f, nullptr, true,
          "assets/ui/abilities/zephyr_r_hurricane.png", 1000.0f},
         {},  // 9: Flash (not keyed on this layout yet)
         {"Tempest Dash", "Dash a long distance through enemies.", 6000.0f,
          AbilityMode::Tap, 0.0f, "Tempest Dash", false,
          "assets/ui/abilities/zephyr_d_tempest_dash.png"},
         {"Storm Cell",
          "Seed a storm cell in your target and fill your Static. It stores "
          "half the poise the target takes, from anyone, for 6 sec (or until "
          "your Hurricane collapses), then erupts: every enemy around it takes "
          "all of it at once.",
          45000.0f, AbilityMode::Tap, 0.0f, "Storm Cell", false,
          "assets/ui/abilities/zephyr_f_storm_cell.png"},
         {"Calm Before the Storm",
          "The air goes still: your mana returns faster and faster for 6 sec. "
          "When the calm ends, the storm breaks: 30% more damage and poise "
          "for 8 sec.",
          45000.0f, AbilityMode::Tap, 0.0f, "Calm", false,
          "assets/ui/abilities/zephyr_sr_calm_before_the_storm.png"},
         {"Slipstream",
          "Ride the wind to an ally. They gain 2 Haste, and the enemies "
          "around them are blown back.",
          18000.0f, AbilityMode::Tap, 0.0f, nullptr, false,
          "assets/ui/abilities/zephyr_sd_slipstream.png"},
         {"Updraft",
          "A column of rising air throws every enemy in it into the air for "
          "1 sec. They land shaken.",
          20000.0f, AbilityMode::Tap, 0.0f, nullptr, false,
          "assets/ui/abilities/zephyr_sf_updraft.png"},
     },
     "assets/ui/abilities/zephyr_passive.png"},
    {CharacterId::Kade,
     "Kade",
     "the Prism",
     Archetype::Playmaker,
     240.0f,
     255.0f,
     "Prismatic Advantage",
     "Deploys reflective prismatic mirrors that remain active until "
     "destroyed or replaced (maximum 3 active).",
     {
         {"Refracting Shot",
          "Auto-attack: plant, shoot (a short Stun), hop. An enemy no mirror "
          "reaches: leap in and slam a mirror at its feet first, then shoot "
          "the mirror into it for a longer Stun. On one of your mirrors: the "
          "shot carries on from it to the nearest enemy. Attack-move (A, then "
          "LMB) sets a mirror where you choose. Mirrors turn anything that "
          "strikes them out of their glass and are joined by a barrier of "
          "light (Knockback, +1 Expose). 3 mirror charges, each back 12s "
          "after use.",
          700.0f, AbilityMode::Tap, 0.0f, "Refract Shot"},
         {"Focused Blast",
          "Hold: charge an optic blast from the visor and release it toward "
          "the target. Its reach, width and knockback grow with the charge. "
          "Full charge also Stuns for 1s.",
          6000.0f, AbilityMode::Charge, 1500.0f, "Focused Blast"},
         {"Full Release",
          "Remove your beam limiters for 3s: a huge beam you aim freely, "
          "turned by every mirror it strikes. Everything it strikes is "
          "Stunned. "
          "Afterwards you are spent: rooted for a moment.",
          16000.0f, AbilityMode::Tap, 0.0f, "Full Release"},
         {"Mirror Step",
          "Leave a mirror where you stand and teleport through the mirror "
          "nearest the target.",
          8000.0f, AbilityMode::Tap, 0.0f, "Mirror Step"},
     }},
    // Twelve-slot (docs/design/MINA_KIT.md): a C4 ball that bounces head to
    // head and comes back. Designed with a human; numbers are a first pass.
    {CharacterId::Mina,
     "Mina",
     "the Professional",
     Archetype::Striker,
     230.0f,
     265.0f,
     "Not the Goalie",
     "Explosions going off near Mina grant her +1 Fortified.",
     {
         {"Boot Shot",
          "Auto-attack. With the ball at your feet, kick it at the target: it "
          "hits once and comes back, but adds no Heat. Otherwise a mini ball "
          "that explodes on contact.",
          650.0f, AbilityMode::Tap, 0.0f, nullptr, false,
          "assets/ui/abilities/mina_auto_boot_shot.png"},
         {"Kick",
          "Kick your ball at the enemy nearest the cursor. It bounces off 3 "
          "heads, +1 Heat each, and comes back to you. Kick it as it lands "
          "for a Perfect Kick: faster, one more head, +1 Heat, harder. "
          "Without the ball: a mini ball that explodes in a small area.",
          0.0f, AbilityMode::Tap, 0.0f, nullptr, true,
          "assets/ui/abilities/mina_q_kick.png"},
         {"Stick",
          "Your ball flies to one enemy and sticks to it, going where it "
          "goes. Its Heat is held until you set it off. Without the ball: a "
          "mini sticky bomb that pops after 1 sec.",
          8000.0f, AbilityMode::Tap, 0.0f, nullptr, true,
          "assets/ui/abilities/mina_w_stick.png"},
         {"Detonate",
          "Set your ball off wherever it is: damage and radius grow with its "
          "Heat. At 10 Heat it is a Golazo: allies close by are Empowered. A "
          "new ball forms at your feet, cold.",
          0.0f, AbilityMode::Tap, 0.0f, nullptr, true,
          "assets/ui/abilities/mina_e_detonate.png"},
     },
     true,
     {
         {},  // 4: the infusion core (not keyed on this layout yet)
         {"Penalty",
          "Cast: all your ball's Heat into one enemy, no splash. x1.5 on an "
          "enemy below 40% health. Without the ball: a weak shot.",
          10000.0f, AbilityMode::Tap, 0.0f, nullptr, true,
          "assets/ui/abilities/mina_sq_penalty.png", 600.0f},
         {"Bicycle Kick",
          "Off the global cooldown: flip backwards. Your ball stays where you "
          "stood, armed, keeping its Heat. Without the ball: a mini mine that "
          "pops when an enemy steps on it.",
          14000.0f, AbilityMode::Tap, 0.0f, "Bicycle", false,
          "assets/ui/abilities/mina_sw_bicycle_kick.png"},
         {"Scatter Shot",
          "Your ball splits into five, each with a share of its Heat, each "
          "going off on the first enemy it meets. Without the ball: three "
          "mini balls.",
          12000.0f, AbilityMode::Tap, 0.0f, "Scatter", true,
          "assets/ui/abilities/mina_se_scatter_shot.png"},
         {"The Big One",
          "Lob the big bomb off your back: a second ball with its own Heat. "
          "Your ball bouncing off it and your blasts near it heat it. Press "
          "again to set it off; after 12 sec it goes off by itself.",
          60000.0f, AbilityMode::Tap, 0.0f, "Big One", true,
          "assets/ui/abilities/mina_r_big_one.png"},
         {},  // 9: Flash (not keyed on this layout yet)
         {"Step-over",
          "Off the global cooldown: a quick dash. Running over your ball "
          "takes it, ready for a Perfect Kick.",
          8000.0f, AbilityMode::Tap, 0.0f, nullptr, false,
          "assets/ui/abilities/mina_d_step_over.png"},
         {"Mark Your Man",
          "Off the global cooldown: put a bounty on an enemy for 12 sec. "
          "Your ball goes to it first. When it dies, allies close by are "
          "Empowered and your ball gains 2 Heat.",
          15000.0f, AbilityMode::Tap, 0.0f, "Mark", false,
          "assets/ui/abilities/mina_f_mark_your_man.png"},
         {"In the Zone",
          "Off the global cooldown. For 10 sec your ball flies faster, every "
          "Kick bounces off one more head, and the Perfect window is twice "
          "as wide.",
          60000.0f, AbilityMode::Tap, 0.0f, nullptr, false,
          "assets/ui/abilities/mina_sr_in_the_zone.png"},
         {"Dive",
          "Off the global cooldown: go down. For 1 sec nothing hurts you, "
          "and every enemy forgets you.",
          25000.0f, AbilityMode::Tap, 0.0f, nullptr, false,
          "assets/ui/abilities/mina_sd_dive.png"},
         {"Call for It",
          "Off the global cooldown: your ball comes straight back to you from "
          "wherever it is, hitting every enemy on the way and keeping its "
          "Heat. It lands ready for a Perfect Kick.",
          10000.0f, AbilityMode::Tap, 0.0f, "Call", false,
          "assets/ui/abilities/mina_sf_call_for_it.png"},
     },
     "assets/ui/abilities/mina_passive.png"},
    {CharacterId::Presidente,
     "El Presidente",
     "the Presidente",
     Archetype::Playmaker,
     330.0f,
     238.0f,
     "The Presidente",
     "Grappling a foe grants Resonance. With Resonance every move becomes "
     "its alternate form. Resonance ends when the foe is thrown, slammed or "
     "slips free.",
     {
         {"Lucha Libre",
          "Auto-attack: walk up to the enemy and lock it in a tie-up. You both "
          "move slowly while you hold it (Resonance: your moves change).",
          600.0f, AbilityMode::Tap, 0.0f},
         {"Pesado",
          "Hold: run toward the cursor, building up speed, for as long as you "
          "hold it. The first enemy you run into is picked up and carried, "
          "which costs you some speed. Let go while carrying to Latigo them "
          "straight ahead.",
          0.0f, AbilityMode::Channel, 1.0e9f},
         {"Grande Cajones",
          "A chest chop on one enemy (under the cursor, or your target): it "
          "loses its buffs and becomes Vulnerable and Weakened; you gain "
          "Fortified.",
          9000.0f, AbilityMode::Tap, 0.0f},
         {"El Splash de Rana",
          "Leap to the cursor and body-splash. Foes you land on are knocked "
          "airborne while you get back up; you are open to anything you "
          "missed. Holding a foe: Grande Rana Bomba - land on them for a much "
          "bigger slam.",
          9000.0f, AbilityMode::Tap, 0.0f},
     }},
    // The first twelve-slot kit (docs/design/VOLGORE_KIT.md). Copy and
    // icons from a human, 2026-12-01.
    {CharacterId::Volgore,
     "Volgore",
     "the Berserker",
     Archetype::Defender,
     340.0f,
     240.0f,
     "Pain into Fury",
     "As your health falls, your damage increases by up to 120%, your attack "
     "speed increases by up to 50% (your hits hold for less), and your "
     "abilities' Reach extends.",
     {
         {"Chain Lash", "Strike your target with your chain hook. Gain 5 Fury per hit. Its "
          "range does not grow with Reach.",
          900.0f, AbilityMode::Tap, 0.0f, nullptr, false,
          "assets/ui/abilities/volgore_auto.png"},
         {"Blood Price",
          "Swing your hook across a cone within Reach, striking each enemy in "
          "turn. Spend 8% of your maximum health, gain 20 Fury, and reduce "
          "Chain Sweep's cooldown by 1 sec.",
          0.0f, AbilityMode::Tap, 0.0f, nullptr, true,
          "assets/ui/abilities/volgore_q_blood_price.png"},
         {"Chain Sweep",
          "Whirl your chain once around you, striking each enemy within Reach in "
          "turn and "
          "generating more threat the lower your health. Gain 10 Fury. Each "
          "enemy hit reduces Chain Drag's cooldown by 0.5 sec.",
          6000.0f, AbilityMode::Tap, 0.0f, nullptr, true,
          "assets/ui/abilities/volgore_w_chain_sweep.png"},
         {"Reaver's Cleave",
          "Spend all Fury: heal a little, leap onto your target and send out a "
          "shockwave that heals you for each enemy it hits. Damage and healing "
          "increase with Fury spent. Every 10 Fury "
          "spent reduces Scar Tissue's cooldown by 1 sec. Requires at least 40 "
          "Fury.",
          0.0f, AbilityMode::Tap, 0.0f, "Reaver Cleave", true,
          "assets/ui/abilities/volgore_e_reavers_cleave.png"},
     },
     true,
     {
         {},  // 4: the infusion core (not keyed on this layout yet)
         {"Chain Drag",
          "Pull all enemies in a cone within twice your Reach toward you.",
          12000.0f, AbilityMode::Tap, 0.0f, nullptr, false,
          "assets/ui/abilities/volgore_sq_chain_drag.png"},
         {"Scar Tissue",
          "Gain a shield for 6 sec. The lower your health, the more damage it "
          "absorbs. Holds 2 charges and recharges 1 charge every 15 sec.",
          15000.0f, AbilityMode::Tap, 0.0f, nullptr, false,
          "assets/ui/abilities/volgore_sw_scar_tissue.png"},
         {"Grit Your Teeth",
          "Take 40% less damage for 3 sec. Damage you prevent with this "
          "ability generates Fury.",
          30000.0f, AbilityMode::Tap, 0.0f, "Grit Teeth", false,
          "assets/ui/abilities/volgore_se_grit_your_teeth.png"},
         {"Into the Red",
          "Activate: For 6 sec, quadruple the damage and attack speed bonuses "
          "from Pain into Fury and gain lifesteal. While ready: Survive fatal "
          "damage and get 6 sec to fill your survival meter. Taking damage, "
          "receiving healing, and using Blood Price or Reaver's Cleave fill the "
          "meter. Fill it to recover to full health. If time runs out, you "
          "die. Both effects share a 90 sec cooldown.",
          90000.0f, AbilityMode::Tap, 0.0f, "Into Red", true,
          "assets/ui/abilities/volgore_r_into_the_red.png"},
         {},  // 9: Flash (not keyed on this layout yet)
         {"Gore",
          "Wound enemies in a cone within Reach, causing them to bleed. Gain "
          "Fury while they bleed.",
          8000.0f, AbilityMode::Tap, 0.0f, nullptr, true,
          "assets/ui/abilities/volgore_d_gore.png"},
         {"Chain Hook",
          "Hook one enemy within twice your Reach, generating high threat. "
          "Pull the enemy to you. If the enemy is too heavy to move, pull "
          "yourself to it.",
          8000.0f, AbilityMode::Tap, 0.0f, nullptr, false,
          "assets/ui/abilities/volgore_f_chain_hook.png"},
         {"Berserker's Howl",
          "Roar, generating high threat against all enemies within twice your "
          "Reach and silencing enemy casters in that area for 4 sec.",
          30000.0f, AbilityMode::Tap, 0.0f, "Howl", false,
          "assets/ui/abilities/volgore_sr_berserkers_howl.png"},
         {"Take the Pain",
          "Leap to an ally. For 4 sec, you take the damage they would take.",
          20000.0f, AbilityMode::Tap, 0.0f, nullptr, false,
          "assets/ui/abilities/volgore_sd_take_the_pain.png"},
         {"Open the Veins",
          "Spend 25% of your maximum health to gain 50 Fury. Reset the "
          "cooldowns of Chain Sweep and Gore.",
          25000.0f, AbilityMode::Tap, 0.0f, "Open Veins", false,
          "assets/ui/abilities/volgore_sf_open_the_veins.png"},
     },
     "assets/ui/abilities/volgore_passive.png"},
    {CharacterId::Nolan,
     "Nolan",
     "the Prodigy",
     Archetype::Striker,
     250.0f,
     262.0f,
     "No guys, I don't need a passive either",
     "(Okay, I'll take it, that's kind of cool.) Knock-ups and knockbacks "
     "last longer for every stack of Expose on the target.",
     {
         {"Look up! Secret Technique: Lower Limb Devastation!",
          "A sweeping kick, then a hop backwards. Briefly knocks up everything "
          "hit and applies +1 Expose.",
          650.0f, AbilityMode::Tap, 0.0f, "Lower Limb"},
         {"[TWIN DRAGON MODE ACTIVATED] Spinning Lotus Crane Tortoise Sky "
          "Splitter",
          "Hold: kick in a full arc, knocking back everything nearby. +1 "
          "Expose. Knockback distance grows with charge.",
          5000.0f, AbilityMode::Charge, 1000.0f, "Sky Splitter"},
         {"Sun Slaying Black-out Kick of the Demon God",
          "Kick an airborne foe into the ground. Stuns it and every enemy "
          "nearby. If Wade is an ally, he gains Resonance.",
          8000.0f, AbilityMode::Tap, 0.0f, "Black-out Kick"},
         {"Anime Shit",
          "Teleport to where an airborne foe will land. +1 Expose to it.",
          4000.0f, AbilityMode::Tap, 0.0f},
     }},
    {CharacterId::Nyx,
     "Nyx",
     "the Hive Mother",
     Archetype::Playmaker,
     230.0f,
     258.0f,
     "Hive Mother",
     "Nyx directs a nanite swarm. On an enemy: Silenced, and +1 Dulled and "
     "+1 Weakened each second. On an ally: Focused, and +1 Sharpened each "
     "second. Cleansing or purging it, or Nyx straying too far, sends it "
     "home. Her abilities radiate from her and from the swarm.",
     {
         {"Nanite Swarm",
          "Send the swarm to the cursor. It attaches to an enemy or ally "
          "there. Enemies that pass through it gain +1 Slow.",
          450.0f, AbilityMode::Tap, 0.0f, "Swarm"},
         {"Plague Bringer",
          "Hold: a wave of nanites. Enemies gain +2 Weakened, allies +1 "
          "Empowered. Up to 3 debuffs on the swarm's target are contaminated "
          "onto every enemy hit.",
          6000.0f, AbilityMode::Charge, 900.0f},
         {"Nanite Cloud",
          "Everything a swarm rides is affected: enemies are Marked, allies "
          "gain Stealth.",
          9000.0f, AbilityMode::Tap, 0.0f, "Cloud"},
         {"Become the Swarm",
          "Set down the CRT and ride an enemy or ally as a swarm, taking half "
          "the damage dealt to them. Again: stream back to the CRT.",
          8000.0f, AbilityMode::Tap, 0.0f, "Swarm Form"},
     }},
    {CharacterId::Wade,
     "Wade",
     "the Old Head",
     Archetype::Striker,
     250.0f,
     262.0f,
     "Stuck in His Ways",
     "Wade told the designers he doesn't need a passive. His punches are "
     "good enough.",
     {
         {"Simple Punches",
          "A 1, 2, 3 or 4, to the head or the body, in three-punch "
          "combinations. The third punch grants +1 Haste and resets Roll.",
          380.0f, AbilityMode::Tap, 0.0f},
         {"Uppercuts",
          "Hold: plant your feet and throw alternating 5s and 6s. Faster "
          "with Haste.",
          1500.0f, AbilityMode::Channel, 260.0f},
         {"Slip",
          "Go intangible for 0.5s. If struck, counter with a haymaker "
          "shockwave and refresh Slip.",
          7000.0f, AbilityMode::Tap, 0.0f},
         {"Roll",
          "Cleanse Slow, Snare and Stun, then roll under and toward the "
          "cursor. With Resonance: discharge it to roll much farther.",
          5000.0f, AbilityMode::Tap, 0.0f},
     }},
    {CharacterId::Fagan,
     "Fagan",
     "Purveyor of Relics",
     Archetype::Playmaker,
     215.0f,
     300.0f,
     "Curator",
     "Start as a Playmaker. The Time Crystal makes you a Winger, the Horn a "
     "Defender, and Living Metal a Striker. Retired relics recover "
     "independently.",
     {
         {"Pocket Knife", "Tag foes with Expose.", 650.0f, AbilityMode::Tap,
          0.0f},
         {"Activate Relic",
          "Release for Time Crystal. While holding, primary selects the "
          "Crystal, Q the Horn, and "
          "Shift Living Metal. These chords also switch active relics.",
          0.0f, AbilityMode::Charge, 1200.0f},
         {"Relic Release", "Trigger the active relic and retire it.", 750.0f,
          AbilityMode::Tap, 0.0f},
         {"Pocket Sand", "Expose, Slow, and briefly Stun foes in a cone.",
          6000.0f, AbilityMode::Tap, 0.0f},
     }},
    {CharacterId::Valthor,
     "Valthor",
     "the Sovereign",
     Archetype::Defender,
     340.0f,
     218.0f,
     "Dreadnaught",
     "Automatically purify Vulnerable.",
     {
         {"Dominion Pulse",
          "Pulse beneath the target's feet, damaging foes and shielding "
          "allies.",
          850.0f, AbilityMode::Tap, 0.0f},
         {"Aegis of Retribution",
          "Hold for a wider, stronger barrier. It advances, reflects absorbed "
          "damage, and travels to the edge of your domain when cast inside.",
          7000.0f, AbilityMode::Charge, 1300.0f},
         {"Sovereign Domain",
          "Place a lasting domain at the cursor. It taunts foes, fortifies "
          "and heals you, and marks attackers with Vulnerable.",
          10000.0f, AbilityMode::Tap, 0.0f},
         {"Judgment of the Sovereign",
          "Stun foes in your domain or affected by Vulnerable anywhere.",
          13500.0f, AbilityMode::Tap, 0.0f},
     }},
    {CharacterId::Mordryn,
     "Mordryn",
     "the Shadowguard",
     Archetype::Striker,
     240.0f,
     260.0f,
     "Demonic Rage",
     "Dealing and taking damage builds Rage. At full Rage, transform into a "
     "stronger demon.",
     {
         {"Shadow Slash",
          "Cleave foes. Guardian kills grant Stealth. Demon form cleaves in a "
          "wider arc.",
          750.0f, AbilityMode::Tap, 0.0f},
         {"Nightfall Strike",
          "Charge a widening cone. In demon form, release a burst around "
          "yourself.",
          5500.0f, AbilityMode::Charge, 1200.0f},
         {"Midnight Ward",
          "Gain a shield and build extra Rage if hit while shielded. Demon "
          "form gains Haste.",
          8000.0f, AbilityMode::Tap, 0.0f},
         {"Phantom Assault",
          "Leap toward a foe and strike through the path. Demon form dashes "
          "and strikes in a line.",
          7200.0f, AbilityMode::Tap, 0.0f},
     }},
    {CharacterId::Eliana,
     "Eliana",
     "the Witch",
     Archetype::Winger,
     205.0f,
     290.0f,
     "Catharsis",
     "Damage dealt to nearby Weakened foes heals you and overflows to nearby "
     "allies.",
     {
         {"Hex", "Apply Weakened in a small area around your target.", 750.0f,
          AbilityMode::Tap, 0.0f},
         {"Weft and Weave",
          "Hold to widen the area. Anchor and Empower allies and make foes "
          "Vulnerable.",
          6500.0f, AbilityMode::Charge, 1100.0f},
         {"Unmake",
          "Corrupt a foe’s buffs and spread its debuffs to nearby enemies.",
          8500.0f, AbilityMode::Tap, 0.0f},
         {"Sanctuary Totem",
          "Place a totem at the cursor. Allies can carry it for Haste. Recast "
          "to teleport to it and reclaim it.",
          11000.0f, AbilityMode::Tap, 0.0f},
     }},
    {CharacterId::Namora,
     "Namora",
     "the Dragon Monk",
     Archetype::Defender,
     310.0f,
     225.0f,
     "Defensive Stance",
     "Close-range hits generate Guard based on nearby enemies.",
     {
         {"Expel Soul",
          "Closed fist strikes and applies Vulnerable. Open hand strikes at "
          "range.",
          750.0f, AbilityMode::Tap, 0.0f},
         {"Dragon Breath",
          "Alternate between pushing foes away and drawing foes in. Refresh "
          "Rebuke the Infirm.",
          6500.0f, AbilityMode::Charge, 1100.0f},
         {"Rebuke the Infirm",
          "Closed fist sweeps, Stunning Vulnerable foes. Open hand strikes a "
          "line and applies Vulnerable.",
          6000.0f, AbilityMode::Tap, 0.0f},
         {"Ward the Innocent",
          "Pass your Guard to the lowest-health nearby ally.", 8000.0f,
          AbilityMode::Tap, 0.0f},
     }},
    {CharacterId::Stitches,
     "Stitches",
     "the Stowaway",
     Archetype::Winger,
     235.0f,
     280.0f,
     "Flesh Wound",
     "Each Wound on you increases your direct healing.",
     {
         {"Shrug Off",
          "Heal the targeted ally. Healing yourself applies Wound.", 850.0f,
          AbilityMode::Tap, 0.0f},
         {"I’ll Patch You Up",
          "Charge to reach farther and heal more. Leap to an ally and patch "
          "them up at the cost of Wound.",
          5800.0f, AbilityMode::Charge, 1200.0f},
         {"Let Me See That", "Take a nearby ally’s Wound stacks onto yourself.",
          5200.0f, AbilityMode::Tap, 0.0f},
         {"Bloody Blur", "Gain Haste for every Wound currently on you.",
          7600.0f, AbilityMode::Tap, 0.0f},
     }},
    {CharacterId::Lilith,
     "Lilith",
     "",
     Archetype::Winger,
     210.0f,
     282.0f,
     "Original Sin",
     "Nearby allies gain Mend when they damage a foe with a debuff.",
     {
         {"Serpent’s Whisper",
          "Heal the lowest-health ally in a cone and make foes in it "
          "Vulnerable.",
          850.0f, AbilityMode::Tap, 0.0f},
         {"Forbidden Fruit",
          "Hold to widen the ritual. Grant Mend and Blessed to allies and "
          "Weaken and Curse foes.",
          6800.0f, AbilityMode::Charge, 1200.0f},
         {"The Lovers",
          "Bond to an ally to share received healing. Recast to Corrupt foes "
          "along the bond and break it.",
          9000.0f, AbilityMode::Tap, 0.0f},
         {"Veil of Night",
          "Move unseen and untargetable, leaving a trail that hides allies and "
          "Slows foes. Grant Mend when you reappear.",
          10500.0f, AbilityMode::Tap, 0.0f},
     }},
    {CharacterId::Miles,
     "MILES",
     "the Overmind",
     Archetype::Winger,
     210.0f,
     285.0f,
     "Overclock",
     "Mend heals faster near MILES.",
     {
         {"White Hat / Black Hat",
          "Inhabit an enemy to Confuse it, or an ally to heal and cleanse "
          "them. "
          "Press primary again to leave.",
          1250.0f, AbilityMode::Tap, 0.0f},
         {"Exploit",
          "Heal an ally or yourself and grant Haste and Mend. Hold for more.",
          5200.0f, AbilityMode::Charge, 1200.0f},
         {"Man-in-the-Middle",
          "Gain Resonance and double an ally’s Mend and Haste. Resonance "
          "broadens the next effect copy.",
          7800.0f, AbilityMode::Tap, 0.0f},
         {"XSS",
          "Teleport to the ally nearest your cursor, anywhere on the map.",
          11500.0f, AbilityMode::Tap, 0.0f},
     }},
};

const AbilityInfo& flashAbility() {
  static const AbilityInfo FLASH = {
      "Flash", "Blink a short way toward the cursor. Everyone has it.",
      40000.0f, AbilityMode::Tap, 0.0f};
  return FLASH;
}

const AbilityInfo* slotAbility(const KitInfo& kit, int slot) {
  if (slot >= 0 && slot < KIT_SLOT_COUNT) return &kit.abilities[slot];
  if (!kit.twelveSlot) {
    return slot == static_cast<int>(AbilitySlot::Flash) ? &flashAbility()
                                                        : nullptr;
  }
  if (slot <= KIT_SLOT_COUNT || slot >= SLOT_COUNT) return nullptr;
  const AbilityInfo& info = kit.extra[slot - KIT_SLOT_COUNT];
  return info.name ? &info : nullptr;
}

uint16_t slotsFromButtons(const KitInfo& kit, uint8_t b) {
  auto bit = [](int s) { return static_cast<uint16_t>(1u << s); };
  if (!kit.twelveSlot) {
    uint16_t slots = b & 0x1F;
    if (b & 0x40) slots |= bit(static_cast<int>(AbilitySlot::Flash));  // D
    return slots;
  }
  const bool shift = (b & 0x08) != 0;  // InputButtons::Mobility
  uint16_t slots = 0;
  if (b & 0x01) slots |= bit(0);
  if (b & 0x04) slots |= bit(shift ? 5 : 1);    // Q
  if (b & 0x02) slots |= bit(shift ? 6 : 2);    // W
  if (b & 0x10) slots |= bit(shift ? 7 : 3);    // E
  if (b & 0x20) slots |= bit(shift ? 12 : 8);   // R
  if (b & 0x40) slots |= bit(shift ? 13 : 10);  // D
  if (b & 0x80) slots |= bit(shift ? 14 : 11);  // F
  return slots;
}

const KitInfo* kitInfo(uint32_t characterId) {
  for (const KitInfo& kit : KITS) {
    if (kit.characterId == characterId) return &kit;
  }
  return nullptr;
}

bool isPlayable(uint32_t characterId) { return kitInfo(characterId) != nullptr; }

bool isOnRoster(uint32_t characterId) {
  switch (characterId) {
    case CharacterId::Volgore:
    case CharacterId::Zephyr:
    case CharacterId::Isaac:
    case CharacterId::Mina:
      return true;
    default:
      return false;
  }
}

std::vector<uint32_t> charactersForRole(Archetype role) {
  std::vector<uint32_t> characters;
  for (const KitInfo& kit : KITS) {
    if (kit.archetype == role) characters.push_back(kit.characterId);
  }
  return characters;
}

Archetype combatArchetype(const KitInfo& kit, uint8_t resource) {
  if (kit.characterId == CharacterId::Fagan) {
    switch (static_cast<FaganRelic>(resource)) {
      case FaganRelic::TimeCrystal:
        return Archetype::Winger;
      case FaganRelic::Horn:
        return Archetype::Defender;
      case FaganRelic::LivingMetal:
        return Archetype::Striker;
      default:
        break;
    }
  }
  return kit.archetype;
}

bool canAutoAttackAllies(uint32_t characterId, uint8_t resource) {
  const KitInfo* kit = kitInfo(characterId);
  return kit && combatArchetype(*kit, resource) == Archetype::Winger;
}

float volgoreReach(uint8_t resource) {
  // Reach (MPLUS_SPIKE.md): resource is his pain, 0 at full health, 255
  // near death or in the red.
  return Tuning::VOLGORE_REACH_MIN +
         (Tuning::VOLGORE_REACH_MAX - Tuning::VOLGORE_REACH_MIN) *
             (resource / 255.0f);
}

float attackRange(uint32_t characterId, uint8_t resource) {
  // A little inside what each LMB actually reaches (CharacterKits.cpp), so a
  // swing started at the edge of range still lands.
  switch (characterId) {
    case CharacterId::Suds:
      return 380.0f;  // Brew Toss lobs up to 420
    case CharacterId::Gravon:
      return 115.0f;  // Titan's Slash, 135
    case CharacterId::Isaac:
      return 215.0f;  // Palm of Light, 235
    case CharacterId::Jeff:
      return 420.0f;  // Thermal Disassembly, 470
    case CharacterId::Zephyr:
      return 330.0f;  // Gust flies about 370 (ZEPHYR_KIT.md)
    case CharacterId::Mina:
      return 400.0f;  // Boot Shot's mini ball flies 480
    case CharacterId::Volgore:
      // His auto strikes the target from a fixed range; Reach (below) is
      // only for the abilities, so they land past where he auto-kites from.
      return Tuning::VOLGORE_AUTO_RANGE;
    case CharacterId::Nolan:
      return 100.0f;  // Lower Limb Devastation, 120
    case CharacterId::Wade:
      return 72.0f;  // Simple Punches, 88
    case CharacterId::Presidente:
      // Lucha Libre grabs at arm's length; Látigo throws from range.
      return resource >= 200 ? 360.0f : 60.0f;
    case CharacterId::Kade:
      return Tuning::KADE_SHOT_RANGE - 10.0f;
    case CharacterId::Fagan:
      return resource == static_cast<uint8_t>(FaganRelic::LivingMetal) ? 185.0f
                                                                       : 125.0f;
    case CharacterId::Valthor:
      return 495.0f;
    case CharacterId::Mordryn:
      return resource == 255 ? 145.0f : 105.0f;
    case CharacterId::Eliana:
      return 260.0f;
    case CharacterId::Namora:
      return resource > 0 ? 315.0f : 100.0f;
    case CharacterId::Stitches:
      return 95.0f;
    case CharacterId::Lilith:
      return 240.0f;
    case CharacterId::Miles:
      return 255.0f;
    default:
      return 0.0f;  // Nyx: issue #101
  }
}

bool attackMoveCasts(uint32_t characterId, uint8_t resource) {
  if (characterId == CharacterId::Kade) return true;
  return characterId == CharacterId::Presidente && resource >= 200;
}

const AbilityInfo* zephyrAlternate(int slot, uint8_t kitMode) {
  if (slot == 1 &&
      (kitMode & Tuning::ZEPHYR_STATIC_MASK) >= Tuning::ZEPHYR_STATIC_MAX) {
    static const AbilityInfo THUNDERBOLT = {
        "Thunderbolt",
        "Cast: lightning on your target for double a full gale's poise. "
        "Keeps your Static.",
        0.0f, AbilityMode::Tap, 0.0f, nullptr, true,
        "assets/ui/abilities/zephyr_q_thunderbolt.png", 1000.0f};
    return &THUNDERBOLT;
  }
  if (slot == 12 && (kitMode & Tuning::ZEPHYR_FRONT_BIT)) {
    static const AbilityInfo STORM_FRONT = {
        "Storm Front",
        "The storm has broken: 30% more damage and poise until it passes.",
        45000.0f, AbilityMode::Tap, 0.0f, "Storm Front", false,
        "assets/ui/abilities/zephyr_sr_storm_front.png"};
    return &STORM_FRONT;
  }
  return nullptr;
}

const AbilityInfo* alternateAbility(uint32_t characterId, int slot,
                                    uint8_t resource) {
  if (slot < 0 || slot >= KIT_SLOT_COUNT) return nullptr;
  if (characterId == CharacterId::Mordryn && resource == 255) {
    static const AbilityInfo DEMON[] = {
        {"Infernal Cleave", "Cleave nearby foes with demonic claws.", 750.0f,
         AbilityMode::Tap, 0.0f},
        {"Hellfire Burst",
         "Hold for a wider and more powerful burst around you.", 5500.0f,
         AbilityMode::Charge, 1200.0f},
        {"Demonic Frenzy", "Gain +2 Haste.", 8000.0f, AbilityMode::Tap, 0.0f},
        {"Abyssal Eruption", "Dash forward and strike foes in a line.", 7200.0f,
         AbilityMode::Tap, 0.0f},
    };
    return &DEMON[slot];
  }
  if (characterId == CharacterId::Namora && resource > 0 && slot == 1) {
    static const AbilityInfo INHALE = {
        "Dragon Breath: Inhale",
        "Pull enemies inward and close your fist. "
        "At full charge, gain Guard for each foe pulled.",
        6500.0f, AbilityMode::Charge, 1100.0f};
    return &INHALE;
  }
  if (characterId == CharacterId::Fagan) {
    static const AbilityInfo CRYSTAL[] = {
        {"I'll Fix Ya!", "Heal the lowest-health nearby ally and grant Mend.",
         650.0f, AbilityMode::Tap, 0.0f},
        {"Instant Gratification",
         "Heal allies and grant Mend. Hold for more healing over a wider area.",
         4500.0f, AbilityMode::Charge, 1200.0f},
        {"Superposition",
         "Grant Haste and Unbounded to nearby allies, then retire the relic.",
         750.0f, AbilityMode::Tap, 0.0f},
        {"Magic Sand", "Expose and Slow foes in a cone.", 6000.0f,
         AbilityMode::Tap, 0.0f},
    };
    static const AbilityInfo HORN[] = {
        {"That's Not a Knife!", "Strike and Dull foes. Stun Confused foes.",
         650.0f, AbilityMode::Tap, 0.0f, "Staff Strike"},
        {"Call Vines",
         "Shield and Fortify allies and Slow foes. Hold for a stronger, wider "
         "shield.",
         4500.0f, AbilityMode::Charge, 1200.0f},
        {"Grand Stampede",
         "Taunt and damage foes in a line, gain Guard, then retire the relic.",
         750.0f, AbilityMode::Tap, 0.0f},
        {"Weird Sand", "Expose and Confuse foes in a cone.", 6000.0f,
         AbilityMode::Tap, 0.0f},
    };
    static const AbilityInfo METAL[] = {
        {"Now That's a Knife!", "Cleave with extended reach and apply Wound.",
         650.0f, AbilityMode::Tap, 0.0f, "Long Blade"},
        {"Channel Minigun", "Fire down a line. Hold for damage and reach.",
         4500.0f, AbilityMode::Charge, 1200.0f},
        {"Ballistic Space Magic",
         "Blast and Wound foes at the cursor, then retire the relic.", 750.0f,
         AbilityMode::Tap, 0.0f, "Shrapnel"},
        {"Sharp Sand", "Damage and Wound foes in a cone.", 6000.0f,
         AbilityMode::Tap, 0.0f},
    };
    switch (static_cast<FaganRelic>(resource)) {
      case FaganRelic::TimeCrystal:
        return &CRYSTAL[slot];
      case FaganRelic::Horn:
        return &HORN[slot];
      case FaganRelic::LivingMetal:
        return &METAL[slot];
      default:
        return nullptr;
    }
  }
  if (characterId != CharacterId::Presidente || resource < 200) return nullptr;
  // El Presidente holding a foe (Resonance).
  static const AbilityInfo FORMS[4] = {
      {"Latigo",
       "Whirl, knocking back everyone near you, then Irish-whip your foe at "
       "an enemy (RMB) or a spot (attack-move). They run until they hit "
       "something: the first thing hit is Stunned, then they flip and knock "
       "up everyone else there.",
       600.0f, AbilityMode::Tap, 0.0f},
      {"Pesado",
       "Hold: pick your foe up and run with them toward the cursor, building "
       "speed more slowly under the weight. Everyone you run through is "
       "knocked up. Let go to Latigo them straight ahead.",
       0.0f, AbilityMode::Channel, 1.0e9f},
      {"Abrazo de Oso",
       "A crushing bear hug: three squeezes, then drop them Stunned. Its "
       "own cooldown, separate from Grande Cajones.",
       7000.0f, AbilityMode::Tap, 0.0f, "Abrazo"},
      {"Grande Rana Bomba",
       "Leap to the cursor and land on your foe for a huge slam.", 9000.0f,
       AbilityMode::Tap, 0.0f, "Rana Bomba"},
  };
  return &FORMS[slot];
}

const char* treeName(InfusionTree t) {
  switch (t) {
    case InfusionTree::Offense:
      return "Offense";
    case InfusionTree::Defense:
      return "Defense";
    case InfusionTree::Mobility:
      return "Mobility";
    case InfusionTree::Genealogy:
      return "Genealogy";
  }
  return "";
}

// Text follows specs/infusion-builds.md, Part 0 (the verb cores, #112).
static const AbilityInfo CORE_ABILITIES[GENUS_COUNT + 1] = {
    {"No Core", "Slot your first infusion to gain a core ability.", 0.0f,
     AbilityMode::Tap, 0.0f},
    {"Outbreak",
     "At the cursor: enemies gain 2 Poison, then the enemy carrying the "
     "most debuffs passes a copy of all of them to every other enemy there.",
     12000.0f, AbilityMode::Tap, 0.0f},
    {"Inversion",
     "At the cursor: enemies gain 2 Expose and their buffs turn into the "
     "opposite debuffs; allies' debuffs turn into the opposite buffs.",
     14000.0f, AbilityMode::Tap, 0.0f},
    {"Stasis",
     "At the cursor, for 4 s: enemies gain 2 Slow, are Doomed and their "
     "debuffs stop running down; allies are Anchored and their buffs hold.",
     14000.0f, AbilityMode::Tap, 0.0f},
    {"Cauterize",
     "At the cursor: every enemy's Wound and Poison goes off at once, bigger "
     "for more stacks and time left; allies' Mend heals at once.",
     12000.0f, AbilityMode::Tap, 0.0f},
};

static const InfusionText INFUSION_TEXT[GENUS_COUNT + 1][TREE_COUNT] = {
    {{"", ""}, {"", ""}, {"", ""}, {"", ""}},
    {
        {"Toxic Blade",
         "Attacks splash venom: the target and enemies around it gain Wound."},
        {"Acidic Shell",
         "Melee attackers are poisoned. Poisoned enemies deal less damage to "
         "you."},
        {"Speed Siphon", "Move faster for every poisoned enemy nearby."},
        {"Venom Infusion",
         "Your core gives every enemy it affects 2 Poison, +1 per level."},
    },
    {
        {"Psychic Shockwave",
         "Attacks emit a shockwave that damages enemies around the target."},
        {"Mind Barrier",
         "A recharging psychic shield. While it holds you cannot be "
         "crowd-controlled."},
        {"Phase Shift",
         "Dashes and blinks leave you ghosted: enemies you pass through take "
         "psychic damage."},
        {"Mass Confusion",
         "Your core Confuses every enemy it affects for 0.5 s, +0.25 s per "
         "level."},
    },
    {
        {"Icy Strikes",
         "Attacks Slow. Hitting Slowed enemies Snares them; hitting Snared "
         "enemies Stuns them."},
        {"Arctic Aura",
         "Melee attackers are Slowed; Slowed attackers are Snared; Snared "
         "attackers are Stunned."},
        {"Glacial Path", "Leave a trail of ice that Slows enemies."},
        {"Unbreakable",
         "Your core shields you for 5 per enemy it affects, per level."},
    },
    {
        {"Eruptive Strikes",
         "Attacks ignite the target, burning it for damage over time."},
        {"Slow Burn",
         "Part of every hit you take is dealt over time instead of at once."},
        {"Burning Rush",
         "Every 12 kills: a burst of speed and a trail of molten ground."},
        {"Cataclysm",
         "Your core leaves molten ground over its area that burns enemies."},
    },
};

// Eye's recharge has no trait in the spec's tag list, so it is the same
// for everyone ("Eyes everywhere" builds work on any archetype).
static const InfusionPartInfo PARTS[PART_COUNT] = {
    {"Talon", "+6% damage", 0.06f, 0.0f, 0.0f, 0.0f, Trait::Damage},
    {"Hide", "+12 max health", 0.0f, 12.0f, 0.0f, 0.0f, Trait::Resilience},
    {"Eye", "Abilities recharge 6% faster", 0.0f, 0.0f, 0.06f, 0.0f,
     Trait::None},
    {"Sinew", "+4% move speed", 0.0f, 0.0f, 0.0f, 0.04f, Trait::Mobility},
    {"Crown",
     "When an enemy within 300 gets this genus' status from anyone, you "
     "gain its buff (up to 5)",
     0.0f, 0.0f, 0.0f, 0.0f, Trait::None},
};

EffectType crownStatus(Genus genus) {
  switch (genus) {
    case Genus::Venoxarid:
      return EffectType::Poison;
    case Genus::Cerebrian:
      return EffectType::Expose;
    case Genus::Frigidariant:
      return EffectType::Slow;
    case Genus::Magnarok:
      return EffectType::Wound;
    default:
      break;
  }
  assert(false && "crownStatus: no genus");
  return EffectType::Slow;
}

// Names here rather than EffectRegistry: some targets link ArenaData
// without Effect.cpp.
std::string crownText(Genus genus, int grade) {
  assert(validGrade(grade));
  static const char* STATUS[] = {"", "Poison", "Expose", "Slow", "Wound"};
  static const char* BUFF[] = {"", "Haste", "Sharpened", "Fortified",
                               "Empowered"};
  int g = static_cast<int>(genus);
  assert(g >= 1 && g <= GENUS_COUNT);
  char text[320];
  std::snprintf(text, sizeof text,
                "When an enemy within %g gets %s from anyone, you gain %s "
                "(1 per %s Crown, up to %d at once)",
                CROWN_RADIUS, STATUS[g], BUFF[g], genusName(genus),
                CROWN_STACKS_PER_FIRE);
  std::string out = text;
  if (grade >= GRADE_REFINED) {
    out += std::string(". Share: the ally who applied it gains ") + BUFF[g];
  }
  if (grade >= GRADE_EXALTED) {
    std::snprintf(text, sizeof text,
                  ". Throne: every %g s, allies within %g are raised to "
                  "your %s",
                  CROWN_THRONE_PULSE_MS / 1000.0f, CROWN_THRONE_RADIUS,
                  BUFF[g]);
    out += text;
  }
  return out;
}

EffectType crownBuff(Genus genus) {
  switch (genus) {
    case Genus::Venoxarid:
      return EffectType::Haste;
    case Genus::Cerebrian:
      return EffectType::Sharpened;
    case Genus::Frigidariant:
      return EffectType::Fortified;
    case Genus::Magnarok:
      return EffectType::Empowered;
    default:
      break;
  }
  assert(false && "crownBuff: no genus");
  return EffectType::Haste;
}

const InfusionPartInfo& partInfo(InfusionPart part) {
  int index = static_cast<int>(part);
  assert(index >= 0 && index < PART_COUNT);
  return PARTS[index];
}

// Very High x1.25, High x1.0, Mid x0.75, Low x0.5, Very Low x0.25, from
// ARCHETYPES.md. Rows in Archetype order.
static const float TRAIT_MULTIPLIERS[4][TRAIT_COUNT] = {
    // Damage Healing Control Resilience Mobility
    {0.5f, 0.75f, 0.75f, 1.25f, 0.25f},   // Defender
    {1.25f, 0.5f, 0.25f, 0.75f, 0.75f},   // Striker
    {0.25f, 1.25f, 0.75f, 0.75f, 1.0f},   // Winger
    {0.25f, 0.75f, 1.25f, 0.75f, 1.25f},  // Playmaker
};

float traitMultiplier(Archetype archetype, Trait trait) {
  if (trait == Trait::None) return 1.0f;
  int a = static_cast<int>(archetype);
  int t = static_cast<int>(trait);
  assert(a >= 0 && a < 4 && t >= 0 && t < TRAIT_COUNT);
  return TRAIT_MULTIPLIERS[a][t];
}

// The kit's own archetype, not its combat one (Fagan's relics), so a suit
// does not change its numbers mid-fight.
float partMultiplier(InfusionPart part, uint32_t characterId) {
  const KitInfo* kit = kitInfo(characterId);
  return kit ? traitMultiplier(kit->archetype, partInfo(part).trait) : 1.0f;
}

std::string partDescription(InfusionPart part, uint32_t characterId) {
  const InfusionPartInfo& info = partInfo(part);
  const KitInfo* kit = kitInfo(characterId);
  if (!kit || info.trait == Trait::None) return info.description;
  float k = partMultiplier(part, characterId);
  char amount[64];
  switch (part) {
    case InfusionPart::Talon:
      std::snprintf(amount, sizeof amount, "+%g%% damage",
                    info.damageBonus * 100.0f * k);
      break;
    case InfusionPart::Hide:
      std::snprintf(amount, sizeof amount, "+%g max health",
                    info.maxHealthBonus * k);
      break;
    case InfusionPart::Eye:
      std::snprintf(amount, sizeof amount, "Abilities recharge %g%% faster",
                    info.rechargeBonus * 100.0f * k);
      break;
    case InfusionPart::Sinew:
      std::snprintf(amount, sizeof amount, "+%g%% move speed",
                    info.speedBonus * 100.0f * k);
      break;
    case InfusionPart::Crown:
      return info.description;  // unscaled (Trait::None); kept for -Wswitch
  }
  char text[128];
  std::snprintf(text, sizeof text, "%s (%s x%g)", amount,
                archetypeName(kit->archetype), k);
  return text;
}

// The suit layout: one entry per node, in Talent order. Tier 1 is the single
// "leg" out of the core into each tree; every later tier is a choice.
// Talent behaviour lives in src/Infusions.cpp.
static const SuitNode SUIT_NODES[] = {
    // ---- Offense -----------------------------------------------------------
    {InfusionTree::Offense, 1, Talent::KillerInstinct, "Killer Instinct",
     "+5% critical strike chance."},
    {InfusionTree::Offense, 2, Talent::OpeningStrike, "Opening Strike",
     "Hits on enemies at full health deal 50% more damage."},
    {InfusionTree::Offense, 2, Talent::Relentless, "Relentless",
     "Each basic attack hit adds 3% damage for 2 s, up to 15%."},
    {InfusionTree::Offense, 3, Talent::Affliction, "Affliction",
     "20% more damage to enemies carrying Poison, Wound, Slow, Snare, Stun "
     "or Confusion."},
    {InfusionTree::Offense, 3, Talent::Executioner, "Executioner",
     "35% more damage to enemies below 30% health."},
    {InfusionTree::Offense, 4, Talent::Bloodlust, "Bloodlust",
     "Kills Empower you for 3 s (stacks up to 3)."},
    {InfusionTree::Offense, 4, Talent::FocusFire, "Focus Fire",
     "Your hits make enemies Vulnerable for 2 s, so the whole team hits "
     "them harder."},
    // ---- Defense -----------------------------------------------------------
    {InfusionTree::Defense, 1, Talent::Plating, "Plating",
     "Take 8% less damage."},
    {InfusionTree::Defense, 2, Talent::SecondWind, "Second Wind",
     "Dropping below 35% health grants a shield of 25% max health. Once "
     "every 30 s."},
    {InfusionTree::Defense, 2, Talent::Regrowth, "Regrowth",
     "After 3 s without taking damage, regenerate 3% max health per second."},
    {InfusionTree::Defense, 3, Talent::Guardian, "Guardian",
     "Allies within 250 take 10% less damage."},
    {InfusionTree::Defense, 3, Talent::Thorns, "Thorns",
     "Melee attackers take 8 damage back."},
    {InfusionTree::Defense, 4, Talent::LastStand, "Last Stand",
     "Once per round, a killing blow leaves you at 1 health and untouchable "
     "for 1.5 s."},
    {InfusionTree::Defense, 4, Talent::ShareTheLoad, "Share the Load",
     "You take a quarter of the damage dealt to allies within 300."},
    // ---- Mobility ----------------------------------------------------------
    {InfusionTree::Mobility, 1, Talent::LightFrame, "Light Frame",
     "+6% move speed."},
    {InfusionTree::Mobility, 2, Talent::QuickRecovery, "Quick Recovery",
     "Your SHIFT ability recharges 25% faster."},
    {InfusionTree::Mobility, 2, Talent::Slipstream, "Slipstream",
     "Using your SHIFT ability Hastes you for 2 s."},
    {InfusionTree::Mobility, 3, Talent::HitAndRun, "Hit and Run",
     "Kills give 20% move speed for 2 s."},
    {InfusionTree::Mobility, 3, Talent::Tailwind, "Tailwind",
     "Using your SHIFT ability Hastes allies within 250 for 2 s."},
    {InfusionTree::Mobility, 4, Talent::Blitz, "Blitz",
     "After your SHIFT ability, your next hit within 2 s deals 60% more "
     "damage and Slows."},
    {InfusionTree::Mobility, 4, Talent::EscapeArtist, "Escape Artist",
     "Dropping below 40% health Hastes you twice and makes you immune to "
     "crowd control for 3 s. Once every 20 s."},
    // ---- Genealogy ---------------------------------------------------------
    {InfusionTree::Genealogy, 1, Talent::Bloodline, "Bloodline",
     "Your core ability recharges 15% faster."},
    {InfusionTree::Genealogy, 2, Talent::Purebred, "Purebred",
     "+3% damage for every slotted infusion of your core's genus."},
    {InfusionTree::Genealogy, 2, Talent::HybridVigor, "Hybrid Vigor",
     "+4% damage and 4% less damage taken for every different genus in your "
     "suit."},
    {InfusionTree::Genealogy, 3, Talent::Overcharge, "Overcharge",
     "Your core ability deals 30% more damage."},
    {InfusionTree::Genealogy, 3, Talent::SharedGift, "Shared Gift",
     "Casting your core ability heals allies within 300 for 8% of their max "
     "health."},
    {InfusionTree::Genealogy, 4, Talent::ApexMutation, "Apex Mutation",
     "Genus effects of your core's genus count one level higher."},
    {InfusionTree::Genealogy, 4, Talent::FeedbackLoop, "Feedback Loop",
     "Kills take 0.5 s off your core ability's cooldown."},
};
static_assert(sizeof(SUIT_NODES) / sizeof(SUIT_NODES[0]) == TALENT_COUNT,
              "one suit node per talent");

int suitNodeCount() { return TALENT_COUNT; }

const SuitNode& suitNode(int index) {
  assert(index >= 0 && index < TALENT_COUNT);
  const SuitNode& node = SUIT_NODES[index];
  assert(static_cast<int>(node.talent) == index);
  return node;
}

int treeTierCount(InfusionTree tree) {
  int tiers = 0;
  for (const SuitNode& node : SUIT_NODES) {
    if (node.tree == tree) tiers = std::max(tiers, static_cast<int>(node.tier));
  }
  return tiers;
}

NodeState nodeState(const Genus* nodeGenus, bool coreFilled, int node,
                    int maxTier) {
  assert(nodeGenus != nullptr);
  assert(maxTier >= 1);
  const SuitNode& self = suitNode(node);
  if (nodeGenus[node] != Genus::None) return NodeState::Filled;
  if (!coreFilled) return NodeState::Locked;
  bool parentFilled = self.tier == 1;
  for (int i = 0; i < TALENT_COUNT; i++) {
    const SuitNode& other = SUIT_NODES[i];
    if (other.tree != self.tree || nodeGenus[i] == Genus::None) continue;
    if (other.tier == self.tier) return NodeState::Closed;
    if (other.tier + 1 == self.tier) parentFilled = true;
  }
  if (!parentFilled) return NodeState::Locked;
  return self.tier > maxTier ? NodeState::Later : NodeState::Open;
}

const AbilityInfo& coreAbility(Genus g) {
  int index = static_cast<int>(g);
  assert(index >= 0 && index <= GENUS_COUNT);
  return CORE_ABILITIES[index];
}

// Refined and Exalted effects (specs/infusion-grades.md, section 3). Raw
// builds something, Refined pays it off in a new way, Exalted changes how
// you play. Behaviour in src/Infusions.cpp.
static const InfusionText GRADED_TEXT[GENUS_COUNT + 1][TREE_COUNT][2] = {
    {{{"", ""}, {"", ""}},
     {{"", ""}, {"", ""}},
     {{"", ""}, {"", ""}},
     {{"", ""}, {"", ""}}},
    // Venoxarid
    {
        {{"Rupture",
          "Hitting an enemy carrying 10 or more poison stacks pops them for "
          "burst damage and spreads half of them to enemies nearby."},
         {"Plague Carrier",
          "A poisoned enemy that dies passes its full poison to the two "
          "nearest enemies. Kills chain through a pack."}},
        {{"Corrosion",
          "Poisoned enemies near you are Weakened: they deal less damage to "
          "everyone."},
         {"Symbiote",
          "A poisoned enemy that dies near you heals you and allies nearby "
          "for 2% of max health."}},
        {{"Toxic Wake",
          "Running past an enemy poisons it. You poison by moving."},
         {"Swarm Rider",
          "With 5 or more poisoned enemies nearby you cannot be slowed or "
          "rooted, and your SHIFT recharges 50% faster."}},
        {{"Carrier",
          "Each enemy your core affects passes its heaviest debuff to the "
          "nearest enemy outside the area."},
         {"Miasma Heart",
          "You always exude a small poison cloud. You are the plague."}},
    },
    // Cerebrian
    {
        {{"Dominate", "Every 6th hit on the same enemy Confuses it for 2 s."},
         {"Puppeteer",
          "Enemies you Confused deal double damage to other enemies, and "
          "their kills count as yours for loot."}},
        {{"Backlash",
          "When your barrier breaks, enemies close to you are Stunned for "
          "1 s."},
         {"Psychic Link",
          "When your barrier recharges, allies nearby get a barrier of half "
          "its strength."}},
        {{"Ghost Step", "After a dash, enemies lose track of you for 1.5 s."},
         {"Phantom",
          "You walk through enemies like a ghost, and touching one deals "
          "psychic damage."}},
        {{"Mind Echo",
          "1.5 s after your core, it happens again in the same place at 40% "
          "(an echo: it sets off no Genealogy)."},
         {"Overmind",
          "Enemies your core affects are linked for 4 s: 30% of every hit "
          "is shared, and a debuff on one spreads to the others as 1 stack."}},
    },
    // Frigidariant
    {
        {{"Splinter",
          "Hitting a frozen enemy ends the freeze and bursts for part of "
          "its max health to enemies around it."},
         {"Glacier",
          "Stand still for half a second: you take 40% less damage and your "
          "hits freeze at once, until you move."}},
        {{"Permafrost",
          "Enemies close to you are always Slowed, so a melee attacker's "
          "first hit roots it."},
         {"Cryo Sanctuary",
          "Hit below half health, an ice dome forms around you: enemies "
          "entering are rooted, allies inside take 20% less damage. Once "
          "every 25 s."}},
        {{"Ice Skate",
          "On your own ice you cannot be slowed or rooted and move 20% "
          "faster."},
         {"Avalanche",
          "Moving for 2 s builds momentum: your next hit freezes the target "
          "and hits every enemy in a cone."}},
        {{"Brittle",
          "Enemies your core affects, and any you stun or root, are "
          "Vulnerable for 3 s: the whole team hits them harder."},
         {"Diamond Heart",
          "Your core Stuns everything it affects for 1.2 s, and your shields "
          "do not expire while a stunned enemy is near."}},
    },
    // Magnarok
    {
        {{"Flashpoint",
          "A burn that reaches 5 stacks detonates: the rest of it is dealt "
          "at once to enemies around the target."},
         {"Inferno Heart",
          "Your hits leave molten ground under the target, and you are "
          "Empowered while you stand on molten ground."}},
        {{"Cauterizing Wounds",
          "Killing a burning enemy clears 30% of the damage Slow Burn is "
          "holding back."},
         {"Heat Sink",
          "Damage you hold back builds Heat; at 100 you release a fire nova "
          "and take less damage for 3 s."}},
        {{"Eruption Dash",
          "Your dash or blink ends in a molten burst where you land."},
         {"Firewalker",
          "While 3 or more burning enemies are near, you are always in "
          "Burning Rush."}},
        {{"Stoke",
          "Before your core acts, every over-time effect in its area "
          "doubles."},
         {"Supernova",
          "Every third core cast covers double the area and leaves a molten "
          "field."}},
    },
};

const InfusionText& infusionText(Genus g, InfusionTree tree, int grade) {
  int gi = static_cast<int>(g);
  int ti = static_cast<int>(tree);
  assert(gi >= 0 && gi <= GENUS_COUNT && ti >= 0 && ti < TREE_COUNT);
  assert(validGrade(grade));
  if (grade == GRADE_RAW) return INFUSION_TEXT[gi][ti];
  return GRADED_TEXT[gi][ti][grade - 2];
}

const char* gradeName(int grade) {
  switch (grade) {
    case GRADE_RAW:
      return "Raw";
    case GRADE_REFINED:
      return "Refined";
    case GRADE_EXALTED:
      return "Exalted";
  }
  assert(false && "bad grade");
  return "?";
}

Genus treeAttunement(const SuitSlots& suit, InfusionTree tree) {
  assert(suit.nodeGenus != nullptr && suit.nodeGrade != nullptr);
  for (int i = 0; i < TALENT_COUNT; i++) {
    if (SUIT_NODES[i].tree != tree || suit.nodeGenus[i] == Genus::None) {
      continue;
    }
    if (suit.nodeGrade[i] >= GRADE_REFINED) return suit.nodeGenus[i];
  }
  return Genus::None;
}

Genus ascendedGenus(const SuitSlots& suit) {
  assert(suit.nodeGenus != nullptr && suit.nodeGrade != nullptr);
  if (suit.core != Genus::None && suit.coreGrade >= GRADE_EXALTED) {
    return suit.core;
  }
  for (int i = 0; i < TALENT_COUNT; i++) {
    if (suit.nodeGenus[i] != Genus::None &&
        suit.nodeGrade[i] >= GRADE_EXALTED) {
      return suit.nodeGenus[i];
    }
  }
  return Genus::None;
}

SlotBlock slotBlock(const SuitSlots& suit, int node, Genus genus, int grade,
                    int maxTier) {
  assert(genus != Genus::None);
  assert(validGrade(grade));
  Genus ascended = ascendedGenus(suit);
  if (grade >= GRADE_EXALTED && ascended != Genus::None && ascended != genus) {
    return SlotBlock::Ascended;
  }
  if (node == CORE_NODE) {
    return suit.core == Genus::None ? SlotBlock::None : SlotBlock::NodeNotOpen;
  }
  assert(node >= 0 && node < TALENT_COUNT);
  if (nodeState(suit.nodeGenus, suit.core != Genus::None, node, maxTier) !=
      NodeState::Open) {
    return SlotBlock::NodeNotOpen;
  }
  const SuitNode& self = suitNode(node);
  if (grade < tierMinGrade(self.tier)) return SlotBlock::GradeTooLow;
  Genus attuned = treeAttunement(suit, self.tree);
  if (attuned != Genus::None && attuned != genus) return SlotBlock::Attuned;
  return SlotBlock::None;
}

bool canCombine(Genus ascended, Genus genus, int grade) {
  if (genus == Genus::None || grade < GRADE_RAW || grade >= GRADE_EXALTED) {
    return false;
  }
  // One capstone genus per match: no Exalted of another genus once
  // Ascendant.
  if (grade + 1 == GRADE_EXALTED && ascended != Genus::None &&
      ascended != genus) {
    return false;
  }
  return true;
}

}  // namespace Arena
