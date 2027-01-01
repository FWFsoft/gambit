#include "ArenaData.h"

#include <algorithm>
#include <cassert>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <deque>
#include <string>
#include <vector>

#include "TalentTuning.h"
#include "Text.h"
#include "config/JudasConfig.h"
#include "config/MilesConfig.h"
#include "config/MinaConfig.h"
#include "config/ValthorConfig.h"
#include "config/WadeConfig.h"

namespace Arena {

const char* genusName(Genus g) {
  switch (g) {
    case Genus::Venoxarid:
      return Text::cstr("genus.venoxarid");
    case Genus::Cerebrian:
      return Text::cstr("genus.cerebrian");
    case Genus::Frigidariant:
      return Text::cstr("genus.frigidariant");
    case Genus::Magnarok:
      return Text::cstr("genus.magnarok");
    default:
      return Text::cstr("genus.none");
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
    // the swarmers of the other genera, with a slower, bigger tell. Health
    // on the Mythic+ pack's scale (Brute 1400, Hexer 650): it was 70 and
    // died in 0.6 s; at 500 a crew takes about 3.5 s (ArenaSim, planet).
    // Its elite is the pack Brute (EnemySystem::spawn).
    {"Venoxarid Grunt", Genus::Venoxarid, EnemyTier::Swarmer, 500, 150, 16, 9,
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
    {"Venoxarid Businessman", Genus::Venoxarid, EnemyTier::Swarmer, 40, 150, 15,
     0, 0, 0, 0, 5, 1.0f},

    // The Juggernaut: twice a hero, slow, a big telegraphed overhead slam.
    // Its hide turns everyone but a Striker until it is staggered, and it
    // heals whenever nobody is really hurting it (Tuning::JUGGERNAUT_*).
    {"Venoxarid Juggernaut", Genus::Venoxarid, EnemyTier::Brute, 1600, 70, 30,
     30, 90, 1000, 2800, 150, 1.0f},
    // The Behemoth: three heroes wide, slow, walks on the ship and smashes
    // it; a two-fist smash on whoever blocks it (Tuning::BEHEMOTH_*).
    {"Venoxarid Behemoth", Genus::Venoxarid, EnemyTier::Brute, 6000, 55, 44, 70,
     70, 1300, 2600, 200, 1.0f},
    // The Channeler: a hero-sized priest. A weak bolt between rallies
    // (Tuning::CHANNELER_*); the rally is what it is for.
    {"Venoxarid Channeler", Genus::Venoxarid, EnemyTier::Caster, 480, 120, 16,
     8, 300, 700, 2600, 80, 1.0f},
    // The Diver: a lean runner that is never hurt, only caught
    // (Tuning::DIVER_*). Health is for the bar; damage does nothing.
    {"Venoxarid Diver", Genus::Venoxarid, EnemyTier::Caster, 200, 210, 15, 22,
     60, 1000, 1000, 120, 1.0f},
    // The Warden: a jailer one and a half heroes big, slow under its load,
    // a chain-yank swing (Tuning::WARDEN_*).
    {"Venoxarid Warden", Genus::Venoxarid, EnemyTier::Brute, 1400, 85, 34, 26,
     95, 900, 2600, 160, 1.0f},
    // A withered prisoner: dragged on a chain; never fights.
    {"Withered prisoner", Genus::Venoxarid, EnemyTier::Swarmer, 60, 170, 13, 0,
     0, 1000, 1000, 0, 1.0f},
    // The Bruiser (#126): an enforcer the elite thug's size, quick on its
    // feet (it runs down a hero who stands and shoots; one who walks away
    // still gets away), a short haymaker that loads its target with
    // debuffs (Tuning::BRUISER_*).
    {"Venoxarid Bruiser", Genus::Venoxarid, EnemyTier::Brute, 2400, 190, 26, 46,
     70, 650, 1500, 140, 1.0f},
    // The Hex totem (#126): walks in with its pack, then plants itself and
    // never moves again (Tuning::HEX_*). It does no damage of its own;
    // attackRange is where it plants.
    {"Hex totem", Genus::Venoxarid, EnemyTier::Caster, 900, 140, 18, 0,
     Tuning::HEX_PLANT_RANGE, Tuning::HEX_PLANT_MS, 0, 90, 1.0f},
    // The Burner (#126): a hero-sized Magnarok brawler wreathed in fire
    // (Tuning::BURNER_*). Its claws are ordinary; the fire is the threat.
    {"Magnarok Burner", Genus::Magnarok, EnemyTier::Swarmer, 750, 125, 22, 14,
     52, 500, 1400, 110, 1.0f},
};

// "Venoxarid Grunt" -> "enemy.venoxarid_grunt".
static std::string enemyKey(EnemyKind kind);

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
  // pack's heavy now that the brute is gone. Its health and damage here are
  // overridden: an elite grunt is the pack Brute (Tuning::BRUTE_*).
  static const EliteTuning THUG = {4.0f, 2.0f, 1.5f, 0.85f, 1.3f};
  static const EliteTuning REGULAR = {2.2f, 1.3f, 1.15f, 1.0f, 1.0f};
  return kind == EnemyKind::VenoxaridGrunt ? THUG : REGULAR;
}

bool eliteHasOwnActor(EnemyKind kind) {
  return kind == EnemyKind::VenoxaridGrunt;
}

static std::string enemyKey(EnemyKind kind) {
  std::string key = "enemy.";
  for (const char* c = enemyDef(kind).name; *c; c++) {
    char ch = *c;
    if (ch >= 'A' && ch <= 'Z') ch = static_cast<char>(ch - 'A' + 'a');
    bool alnum = (ch >= 'a' && ch <= 'z') || (ch >= '0' && ch <= '9');
    if (alnum) {
      key += ch;
    } else if (key.back() != '_' && key.back() != '.') {
      key += '_';
    }
  }
  return key;
}

const char* enemyName(EnemyKind kind) { return Text::cstr(enemyKey(kind)); }

// Instance 0's mobs (docs/design/INSTANCE_0_PACKS.md). Health is
// a first guess: the target is that every hero goes through their whole
// rotation two or three times before anything in a pull dies (a human,
// 2026-12-07), measured with ArenaSim --instance, not a kill time.
const InstanceMobDef& instanceMobDef(InstanceMob mob) {
  static const InstanceMobDef DEFS[INSTANCE_MOB_COUNT] = {
      {"none", "", EnemyKind::VenoxaridGrunt, false, 0, 0, 1.0f, false, false,
       0},
      {"thug", "Gutter Thug", EnemyKind::VenoxaridGrunt, false, 2000.0f, 8.0f,
       1.0f, false, false, 0},
      {"enforcer", "Enforcer", EnemyKind::VenoxaridGrunt, true, 2800.0f, 12.0f,
       1.0f, false, false, 0},
      {"hexer", "Hexer", EnemyKind::VenoxaridChanneler, false, 2200.0f, 10.0f,
       1.0f, false, true, 0},
      {"hulk", "Yard Hulk", EnemyKind::VenoxaridBehemoth, false, 6000.0f, 38.0f,
       0.85f, true, false, 0},
      {"ringleader", "Ringleader", EnemyKind::VenoxaridGrunt, true, 5000.0f,
       32.0f, 1.35f, true, false, 0xFFC850},
      {"pylon", "Hex Pylon", EnemyKind::VenoxaridHexTotem, false, 2500.0f, 0.0f,
       1.2f, true, false, 0},
      // Boss 1. Health: about 2 minutes at the crew's measured single-target
      // damage (~150 a second on 2026-12-10, a quarter of what they deal to
      // packs). An agent's call, for review; not tuned to the crew's
      // survival.
      {"iron_juggernaut", "Iron Juggernaut", EnemyKind::VenoxaridJuggernaut,
       true, 20000.0f, Tuning::Inst::JUG_MELEE_DAMAGE, 1.6f, true, false, 0},
      // Segments 2 and 3: stand-ins with no mechanics yet, health on the
      // yard's scale (mid 2,200-2,800, anchor 5,000-6,000, mini-boss and
      // bosses near the Juggernaut). Bodies and tints from
      // INSTANCE_0_PACKS.md; the client does not draw mob tints yet.
      {"brood_hexer", "Brood Hexer", EnemyKind::VenoxaridChanneler, false,
       2200.0f, 10.0f, 1.0f, false, true, 0x9CD25A},
      {"chain_warden", "Chain Warden", EnemyKind::VenoxaridWarden, false,
       5500.0f, 22.0f, 1.0f, true, false, 0},
      {"bleeder", "Bleeder", EnemyKind::VenoxaridGrunt, false, 2600.0f, 10.0f,
       1.0f, false, false, 0xC83232},
      // Hatchlings hatch from eggs in the Brood Pens (stepped on, or their
      // pack pulled) and from the Colossus's Slag Spray. Coil Spawn come from
      // Boss 2's Death Coil (EnemyBoss.cpp). A small killable body: the Diver's
      // (its first plan) is never hurt.
      {"hatchling", "Hatchling", EnemyKind::VenoxaridGrunt, false, 1200.0f,
       8.0f, 0.6f, false, false, 0x80C040},
      {"coil_spawn", "Coil Spawn", EnemyKind::VenoxaridGrunt, false, 2400.0f,
       10.0f, 1.0f, false, false, 0xA070FF},
      {"cutter", "Cutter", EnemyKind::VenoxaridGrunt, true, 2800.0f, 10.0f,
       1.0f, false, false, 0},
      {"chosen", "Altar Chosen", EnemyKind::VenoxaridChanneler, false, 5000.0f,
       12.0f, 1.3f, false, true, 0},
      // The Prisoner body, made a foe (Enemy::isPrisoner() is false for an
      // instance mob): it can be targeted and hit.
      {"venomling", "Venomling", EnemyKind::VenoxaridPrisoner, false, 2000.0f,
       8.0f, 1.0f, false, false, 0x80FF80},
      // The Colossus: its four conduits first (1,500 each), then it.
      {"colossus", "Slag Colossus", EnemyKind::MagnarokBurner, false, 15000.0f,
       24.0f, 1.6f, true, false, 0},
      {"conduit", "Conduit Pylon", EnemyKind::VenoxaridHexTotem, false, 1500.0f,
       0.0f, 1.2f, true, false, 0xFF9040},
      // Bosses 2 and 3 borrow a kind's rules but wear their own sheets
      // (instanceMobActor), drawn larger.
      // Boss 2: more health than the Juggernaut, as its Coil Spawn feed it
      // mirrored damage (about 2.5 minutes is the plan's target).
      // Drawn with its own Overlord sheet (instanceMobActor), 1.6x so it
      // stands over the Yard Hulks, in its own colours (no tint).
      {"brood_overlord", "Brood Overlord", EnemyKind::VenoxaridBehemoth, false,
       26000.0f, Tuning::Inst::JUG_MELEE_DAMAGE, 1.6f, true, false, 0},
      {"altar_fiend", "The Altar Fiend", EnemyKind::VenoxaridWarden, false,
       25000.0f, Tuning::Inst::JUG_MELEE_DAMAGE, 1.5f, true, false, 0},
      // The Sapper: the Grunt's rules (a melee rush) on its own body. Quick
      // to die, a little harder hit than a Thug. Detonation is a follow-up.
      {"sapper", "Venoxarid Sapper", EnemyKind::VenoxaridGrunt, false, 1400.0f,
       12.0f, 1.0f, false, false, 0},
  };
  const int i = static_cast<int>(mob);
  assert(i >= 0 && i < INSTANCE_MOB_COUNT);
  return DEFS[i];
}

const char* instanceMobActor(InstanceMob mob) {
  switch (mob) {
    // Boss 2 on its own body, not a violet Yard Hulk
    // (INSTANCE0_MODEL_AUDIT.md, free win 1).
    case InstanceMob::BroodOverlord:
      return "VenoxaridOverlord";
    // Hatchlings on the Diver's sheet: a small, fast Venoxarid, not a
    // shrunken Thug (free win 2), still tinted the brood's green. They
    // keep the Grunt's rules.
    case InstanceMob::Hatchling:
      return "VenoxaridDiver";
    // Segment 3's own bodies, in their own colours.
    case InstanceMob::Cutter:
      return "VenoxaridCutter";
    case InstanceMob::Chosen:
      return "VenoxaridChosen";
    case InstanceMob::AltarFiend:
      return "AltarFiend";
    case InstanceMob::Sapper:
      return "VenoxaridSapper";
    default:
      return nullptr;
  }
}

InstanceMob instanceMobFromKey(const char* key) {
  for (int i = 1; i < INSTANCE_MOB_COUNT; i++) {
    const InstanceMob mob = static_cast<InstanceMob>(i);
    if (std::strcmp(instanceMobDef(mob).key, key) == 0) return mob;
  }
  return InstanceMob::None;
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
    // The H4 questions (#126, bodies #179). The totem is carried in by a
    // hexer with its own sheet (ArenaView), then planted as its own prop;
    // a quenched Burner has its own sheet too (ArenaView).
    case EnemyKind::VenoxaridBruiser:
      return "VenoxaridBruiser";
    case EnemyKind::VenoxaridHexTotem:
      return "VenoxaridHexTotem";
    case EnemyKind::MagnarokBurner:
      return "MagnarokBurner";
    default:
      return enemyDef(kind).name;
  }
}

const char* archetypeName(Archetype a) {
  switch (a) {
    case Archetype::Defender:
      return Text::cstr("archetype.defender");
    case Archetype::Striker:
      return Text::cstr("archetype.striker");
    case Archetype::Winger:
      return Text::cstr("archetype.winger");
    case Archetype::Playmaker:
      return Text::cstr("archetype.playmaker");
  }
  return "";
}

// Kit text mirrors the "Character Concepts" design doc. Numbers are prototype
// tuning; the behaviour is implemented in src/CharacterKits.cpp. Text fields
// hold keys into assets/text/<locale>.txt (Text.h); the accessors below
// hand out copies with the text filled in (localised(), further down).
static const KitInfo KITS[] = {
    {CharacterId::Suds,
     "Suds",
     "kit.suds.title",
     Archetype::Defender,
     320.0f,
     240.0f,
     "kit.suds.passive.name",
     "kit.suds.passive.desc",
     {
         {"kit.suds.ability0.name", "kit.suds.ability0.desc", 550.0f,
          AbilityMode::Tap, 0.0f},
         {"kit.suds.ability1.name", "kit.suds.ability1.desc", 6000.0f,
          AbilityMode::Charge, 900.0f},
         {"kit.suds.ability2.name", "kit.suds.ability2.desc", 10000.0f,
          AbilityMode::Tap, 0.0f},
         {"kit.suds.ability3.name", "kit.suds.ability3.desc", 12000.0f,
          AbilityMode::Tap, 0.0f},
     }},
    {CharacterId::Gravon,
     "Gravon",
     "kit.gravon.title",
     Archetype::Striker,
     240.0f,
     205.0f,
     "kit.gravon.passive.name",
     "kit.gravon.passive.desc",
     {
         {"kit.gravon.ability0.name", "kit.gravon.ability0.desc", 1000.0f,
          AbilityMode::Tap, 0.0f},
         {"kit.gravon.ability1.name", "kit.gravon.ability1.desc", 5000.0f,
          AbilityMode::Charge, 1500.0f},
         {"kit.gravon.ability2.name", "kit.gravon.ability2.desc", 14000.0f,
          AbilityMode::Tap, 0.0f},
         {"kit.gravon.ability3.name", "kit.gravon.ability3.desc", 7000.0f,
          AbilityMode::Tap, 0.0f},
     }},
    // Twelve-slot, the lantern healer (docs/design/ISAAC_KIT.md): thick,
    // slow heals, big saves on long cooldowns, and a lantern that stores
    // what he pours into it for Kindle. Working copy for a human's pass.
    {CharacterId::Isaac,
     "Isaac",
     "kit.isaac.title",
     Archetype::Winger,
     220.0f,
     260.0f,
     "kit.isaac.passive.name",
     "kit.isaac.passive.desc",
     {
         {"kit.isaac.ability0.name", "kit.isaac.ability0.desc", 800.0f,
          AbilityMode::Tap, 0.0f, nullptr, false,
          "assets/ui/abilities/isaac_auto_palm_of_light.png"},
         {"kit.isaac.ability1.name", "kit.isaac.ability1.desc", 0.0f,
          AbilityMode::Tap, 0.0f, nullptr, true,
          "assets/ui/abilities/isaac_q_benediction.png", 2500.0f},
         {"kit.isaac.ability2.name", "kit.isaac.ability2.desc", 0.0f,
          AbilityMode::Tap, 0.0f, nullptr, true,
          "assets/ui/abilities/isaac_w_mending.png", 1200.0f},
         {"kit.isaac.ability3.name", "kit.isaac.ability3.desc", 0.0f,
          AbilityMode::Tap, 0.0f, nullptr, true,
          "assets/ui/abilities/isaac_e_hallowing.png"},  // instant, 2 charges
     },
     true,
     {
         {},  // 4: the infusion core (not keyed on this layout yet)
         // Rekindle, his battle rez (replaced Ray of Benevolence).
         {"kit.isaac.ability5.name", "kit.isaac.ability5.desc", 60000.0f,
          AbilityMode::Tap, 0.0f, "kit.isaac.ability5.short", true,
          "assets/ui/abilities/isaac_sq_rekindle.png", 2000.0f},
         {"kit.isaac.ability6.name", "kit.isaac.ability6.desc", 45000.0f,
          AbilityMode::Tap, 0.0f, nullptr, true,
          "assets/ui/abilities/isaac_sw_sanctuary.png"},
         {"kit.isaac.ability7.name", "kit.isaac.ability7.desc", 60000.0f,
          AbilityMode::Tap, 0.0f, "kit.isaac.ability7.short", true,
          "assets/ui/abilities/isaac_se_martyrs_vow.png"},
         {"kit.isaac.ability8.name", "kit.isaac.ability8.desc", 120000.0f,
          AbilityMode::Tap, 0.0f, nullptr, true,
          "assets/ui/abilities/isaac_r_dawn.png"},
         {},  // 9: Flash (not keyed on this layout yet)
         {"kit.isaac.ability10.name", "kit.isaac.ability10.desc", 2500.0f,
          AbilityMode::Tap, 0.0f, nullptr, false,
          "assets/ui/abilities/isaac_d_kindle.png"},
         {"kit.isaac.ability11.name", "kit.isaac.ability11.desc", 1500.0f,
          AbilityMode::Tap, 0.0f, nullptr, false,
          "assets/ui/abilities/isaac_f_lantern.png"},
         {"kit.isaac.ability12.name", "kit.isaac.ability12.desc", 180000.0f,
          AbilityMode::Tap, 0.0f, nullptr, true,
          "assets/ui/abilities/isaac_sr_last_light.png"},
         {"kit.isaac.ability13.name", "kit.isaac.ability13.desc", 20000.0f,
          AbilityMode::Tap, 0.0f, "kit.isaac.ability13.short", false,
          "assets/ui/abilities/isaac_sd_answered_prayer.png"},
         {"kit.isaac.ability14.name", "kit.isaac.ability14.desc", 30000.0f,
          AbilityMode::Tap, 0.0f, nullptr, true,
          "assets/ui/abilities/isaac_sf_intercession.png"},
     },
     "assets/ui/abilities/isaac_passive.png"},
    {CharacterId::Jeff,
     "Jeff",
     "kit.jeff.title",
     Archetype::Striker,
     260.0f,
     240.0f,
     "kit.jeff.passive.name",
     "kit.jeff.passive.desc",
     {
         {"kit.jeff.ability0.name", "kit.jeff.ability0.desc", 180.0f,
          AbilityMode::Tap, 0.0f, "kit.jeff.ability0.short"},
         {"kit.jeff.ability1.name", "kit.jeff.ability1.desc", 800.0f,
          AbilityMode::Charge, 1400.0f, "kit.jeff.ability1.short"},
         {"kit.jeff.ability2.name", "kit.jeff.ability2.desc", 11000.0f,
          AbilityMode::Tap, 0.0f, "kit.jeff.ability2.short"},
         {"kit.jeff.ability3.name", "kit.jeff.ability3.desc", 1200.0f,
          AbilityMode::Tap, 0.0f, "kit.jeff.ability3.short"},
     }},
    // Twelve-slot, the first caster (docs/design/ZEPHYR_KIT.md). Working
    // copy for a human's pass, as Volgore's was.
    {CharacterId::Zephyr,
     "Zephyr",
     "kit.zephyr.title",
     Archetype::Playmaker,
     240.0f,
     265.0f,
     "kit.zephyr.passive.name",
     "kit.zephyr.passive.desc",
     {
         {"kit.zephyr.ability0.name", "kit.zephyr.ability0.desc", 700.0f,
          AbilityMode::Tap, 0.0f},
         {"kit.zephyr.ability1.name", "kit.zephyr.ability1.desc", 0.0f,
          AbilityMode::Tap, 0.0f, "kit.zephyr.ability1.short", true,
          "assets/ui/abilities/zephyr_q_rising_gale.png", 1000.0f},
         {"kit.zephyr.ability2.name", "kit.zephyr.ability2.desc", 9000.0f,
          AbilityMode::Charge, 1200.0f, nullptr, true,
          "assets/ui/abilities/zephyr_w_vortex.png"},
         {"kit.zephyr.ability3.name", "kit.zephyr.ability3.desc", 0.0f,
          AbilityMode::Tap, 0.0f, nullptr, true,
          "assets/ui/abilities/zephyr_e_squall.png"},
     },
     true,
     {
         {},  // 4: the infusion core (not keyed on this layout yet)
         {"kit.zephyr.ability5.name", "kit.zephyr.ability5.desc", 8000.0f,
          AbilityMode::Tap, 0.0f, "kit.zephyr.ability5.short", false,
          "assets/ui/abilities/zephyr_sq_stolen_breath.png"},
         {"kit.zephyr.ability6.name", "kit.zephyr.ability6.desc", 12000.0f,
          AbilityMode::Tap, 0.0f, "kit.zephyr.ability6.short", false,
          "assets/ui/abilities/zephyr_sw_pressure_drop.png"},
         {"kit.zephyr.ability7.name", "kit.zephyr.ability7.desc", 15000.0f,
          AbilityMode::Tap, 0.0f, "kit.zephyr.ability7.short", false,
          "assets/ui/abilities/zephyr_se_thunderclap.png"},
         {"kit.zephyr.ability8.name", "kit.zephyr.ability8.desc", 90000.0f,
          AbilityMode::Tap, 0.0f, nullptr, true,
          "assets/ui/abilities/zephyr_r_hurricane.png", 1000.0f},
         {},  // 9: Flash (not keyed on this layout yet)
         {"kit.zephyr.ability10.name", "kit.zephyr.ability10.desc", 6000.0f,
          AbilityMode::Tap, 0.0f, "kit.zephyr.ability10.short", false,
          "assets/ui/abilities/zephyr_d_tempest_dash.png"},
         {"kit.zephyr.ability11.name", "kit.zephyr.ability11.desc",
          Tuning::ZEPHYR_CELL_COOLDOWN_MS, AbilityMode::Tap, 0.0f,
          "kit.zephyr.ability11.short", false,
          "assets/ui/abilities/zephyr_f_storm_cell.png"},
         {"kit.zephyr.ability12.name", "kit.zephyr.ability12.desc",
          Tuning::ZEPHYR_CALM_COOLDOWN_MS, AbilityMode::Tap, 0.0f,
          "kit.zephyr.ability12.short", false,
          "assets/ui/abilities/zephyr_sr_calm_before_the_storm.png"},
         {"kit.zephyr.ability13.name", "kit.zephyr.ability13.desc", 18000.0f,
          AbilityMode::Tap, 0.0f, nullptr, false,
          "assets/ui/abilities/zephyr_sd_slipstream.png"},
         {"kit.zephyr.ability14.name", "kit.zephyr.ability14.desc", 20000.0f,
          AbilityMode::Tap, 0.0f, nullptr, false,
          "assets/ui/abilities/zephyr_sf_updraft.png"},
     },
     "assets/ui/abilities/zephyr_passive.png"},
    {CharacterId::Kade,
     "Kade",
     "kit.kade.title",
     Archetype::Playmaker,
     240.0f,
     255.0f,
     "kit.kade.passive.name",
     "kit.kade.passive.desc",
     {
         {"kit.kade.ability0.name", "kit.kade.ability0.desc", 700.0f,
          AbilityMode::Tap, 0.0f, "kit.kade.ability0.short"},
         {"kit.kade.ability1.name", "kit.kade.ability1.desc", 6000.0f,
          AbilityMode::Charge, 1500.0f, "kit.kade.ability1.short"},
         {"kit.kade.ability2.name", "kit.kade.ability2.desc", 16000.0f,
          AbilityMode::Tap, 0.0f, "kit.kade.ability2.short"},
         {"kit.kade.ability3.name", "kit.kade.ability3.desc", 8000.0f,
          AbilityMode::Tap, 0.0f, "kit.kade.ability3.short"},
     }},
    // Twelve-slot (docs/design/MINA_KIT.md): a C4 ball that bounces head to
    // head and comes back. Designed with a human; numbers are a first pass.
    {CharacterId::Mina,
     "Mina",
     "kit.mina.title",
     Archetype::Striker,
     230.0f,
     265.0f,
     "kit.mina.passive.name",
     "kit.mina.passive.desc",
     {
         {"kit.mina.ability0.name", "kit.mina.ability0.desc", 650.0f,
          AbilityMode::Tap, 0.0f, nullptr, false,
          "assets/ui/abilities/mina_auto_boot_shot.png"},
         {"kit.mina.ability1.name", "kit.mina.ability1.desc", 0.0f,
          AbilityMode::Tap, 0.0f, nullptr, true,
          "assets/ui/abilities/mina_q_kick.png"},
         {"kit.mina.ability2.name", "kit.mina.ability2.desc", 8000.0f,
          AbilityMode::Tap, 0.0f, nullptr, true,
          "assets/ui/abilities/mina_w_stick.png"},
         {"kit.mina.ability3.name", "kit.mina.ability3.desc", 0.0f,
          AbilityMode::Tap, 0.0f, nullptr, false,
          "assets/ui/abilities/mina_e_detonate.png"},
     },
     true,
     {
         {},  // 4: the infusion core (not keyed on this layout yet)
         {"kit.mina.ability5.name", "kit.mina.ability5.desc", 8000.0f,
          AbilityMode::Tap, 0.0f, nullptr, true,
          "assets/ui/abilities/mina_sq_penalty.png",
          Config::Mina::PENALTY_CAST_MS},
         {"kit.mina.ability6.name", "kit.mina.ability6.desc", 14000.0f,
          AbilityMode::Tap, 0.0f, "kit.mina.ability6.short", false,
          "assets/ui/abilities/mina_sw_bicycle_kick.png"},
         {"kit.mina.ability7.name", "kit.mina.ability7.desc", 10000.0f,
          AbilityMode::Tap, 0.0f, "kit.mina.ability7.short", true,
          "assets/ui/abilities/mina_se_scatter_shot.png"},
         {"kit.mina.ability8.name", "kit.mina.ability8.desc", 60000.0f,
          AbilityMode::Tap, 0.0f, "kit.mina.ability8.short", true,
          "assets/ui/abilities/mina_r_big_one.png"},
         {},  // 9: Flash (not keyed on this layout yet)
         {"kit.mina.ability10.name", "kit.mina.ability10.desc", 8000.0f,
          AbilityMode::Tap, 0.0f, nullptr, false,
          "assets/ui/abilities/mina_d_step_over.png"},
         {"kit.mina.ability11.name", "kit.mina.ability11.desc", 3000.0f,
          AbilityMode::Tap, 0.0f, "kit.mina.ability11.short", false,
          "assets/ui/abilities/mina_f_mark_your_man.png"},
         {"kit.mina.ability12.name", "kit.mina.ability12.desc", 60000.0f,
          AbilityMode::Tap, 0.0f, nullptr, false,
          "assets/ui/abilities/mina_sr_in_the_zone.png"},
         {"kit.mina.ability13.name", "kit.mina.ability13.desc", 25000.0f,
          AbilityMode::Tap, 0.0f, nullptr, false,
          "assets/ui/abilities/mina_sd_dive.png"},
         {"kit.mina.ability14.name", "kit.mina.ability14.desc", 10000.0f,
          AbilityMode::Tap, 0.0f, "kit.mina.ability14.short", false,
          "assets/ui/abilities/mina_sf_call_for_it.png"},
     },
     "assets/ui/abilities/mina_passive.png"},
    {CharacterId::Presidente,
     "El Presidente",
     "kit.presidente.title",
     Archetype::Playmaker,
     330.0f,
     238.0f,
     "kit.presidente.passive.name",
     "kit.presidente.passive.desc",
     {
         {"kit.presidente.ability0.name", "kit.presidente.ability0.desc",
          600.0f, AbilityMode::Tap, 0.0f},
         {"kit.presidente.ability1.name", "kit.presidente.ability1.desc", 0.0f,
          AbilityMode::Channel, 1.0e9f},
         {"kit.presidente.ability2.name", "kit.presidente.ability2.desc",
          9000.0f, AbilityMode::Tap, 0.0f},
         {"kit.presidente.ability3.name", "kit.presidente.ability3.desc",
          9000.0f, AbilityMode::Tap, 0.0f},
     }},
    // The first twelve-slot kit (docs/design/VOLGORE_KIT.md). Copy and
    // icons from a human, 2026-12-01.
    {CharacterId::Volgore,
     "Volgore",
     "kit.volgore.title",
     Archetype::Defender,
     340.0f,
     240.0f,
     "kit.volgore.passive.name",
     "kit.volgore.passive.desc",
     {
         {"kit.volgore.ability0.name", "kit.volgore.ability0.desc", 900.0f,
          AbilityMode::Tap, 0.0f, nullptr, false,
          "assets/ui/abilities/volgore_auto.png"},
         {"kit.volgore.ability1.name", "kit.volgore.ability1.desc", 0.0f,
          AbilityMode::Tap, 0.0f, nullptr, true,
          "assets/ui/abilities/volgore_q_blood_price.png"},
         {"kit.volgore.ability2.name", "kit.volgore.ability2.desc", 6000.0f,
          AbilityMode::Tap, 0.0f, nullptr, true,
          "assets/ui/abilities/volgore_w_chain_sweep.png"},
         {"kit.volgore.ability3.name", "kit.volgore.ability3.desc", 0.0f,
          AbilityMode::Tap, 0.0f, "kit.volgore.ability3.short", true,
          "assets/ui/abilities/volgore_e_reavers_cleave.png"},
     },
     true,
     {
         {},  // 4: the infusion core (not keyed on this layout yet)
         {"kit.volgore.ability5.name", "kit.volgore.ability5.desc", 12000.0f,
          AbilityMode::Tap, 0.0f, nullptr, false,
          "assets/ui/abilities/volgore_sq_chain_drag.png"},
         {"kit.volgore.ability6.name", "kit.volgore.ability6.desc", 15000.0f,
          AbilityMode::Tap, 0.0f, nullptr, false,
          "assets/ui/abilities/volgore_sw_scar_tissue.png"},
         {"kit.volgore.ability7.name", "kit.volgore.ability7.desc", 30000.0f,
          AbilityMode::Tap, 0.0f, "kit.volgore.ability7.short", false,
          "assets/ui/abilities/volgore_se_grit_your_teeth.png"},
         {"kit.volgore.ability8.name", "kit.volgore.ability8.desc", 90000.0f,
          AbilityMode::Tap, 0.0f, "kit.volgore.ability8.short", true,
          "assets/ui/abilities/volgore_r_into_the_red.png"},
         {},  // 9: Flash (not keyed on this layout yet)
         {"kit.volgore.ability10.name", "kit.volgore.ability10.desc",
          Tuning::VOLGORE_GORE_COOLDOWN_MS, AbilityMode::Tap, 0.0f, nullptr,
          true, "assets/ui/abilities/volgore_d_gore.png"},
         {"kit.volgore.ability11.name", "kit.volgore.ability11.desc", 8000.0f,
          AbilityMode::Tap, 0.0f, nullptr, false,
          "assets/ui/abilities/volgore_f_chain_hook.png"},
         {"kit.volgore.ability12.name", "kit.volgore.ability12.desc", 30000.0f,
          AbilityMode::Tap, 0.0f, "kit.volgore.ability12.short", false,
          "assets/ui/abilities/volgore_sr_berserkers_howl.png"},
         {"kit.volgore.ability13.name", "kit.volgore.ability13.desc", 20000.0f,
          AbilityMode::Tap, 0.0f, nullptr, false,
          "assets/ui/abilities/volgore_sd_take_the_pain.png"},
         {"kit.volgore.ability14.name", "kit.volgore.ability14.desc", 25000.0f,
          AbilityMode::Tap, 0.0f, "kit.volgore.ability14.short", false,
          "assets/ui/abilities/volgore_sf_open_the_veins.png"},
     },
     "assets/ui/abilities/volgore_passive.png"},
    {CharacterId::Nolan,
     "Nolan",
     "kit.nolan.title",
     Archetype::Striker,
     250.0f,
     262.0f,
     "kit.nolan.passive.name",
     "kit.nolan.passive.desc",
     {
         {"kit.nolan.ability0.name", "kit.nolan.ability0.desc", 650.0f,
          AbilityMode::Tap, 0.0f, "kit.nolan.ability0.short"},
         {"kit.nolan.ability1.name", "kit.nolan.ability1.desc", 5000.0f,
          AbilityMode::Charge, 1000.0f, "kit.nolan.ability1.short"},
         {"kit.nolan.ability2.name", "kit.nolan.ability2.desc", 8000.0f,
          AbilityMode::Tap, 0.0f, "kit.nolan.ability2.short"},
         {"kit.nolan.ability3.name", "kit.nolan.ability3.desc", 4000.0f,
          AbilityMode::Tap, 0.0f},
     }},
    {CharacterId::Nyx,
     "Nyx",
     "kit.nyx.title",
     Archetype::Playmaker,
     230.0f,
     258.0f,
     "kit.nyx.passive.name",
     "kit.nyx.passive.desc",
     {
         {"kit.nyx.ability0.name", "kit.nyx.ability0.desc", 450.0f,
          AbilityMode::Tap, 0.0f, "kit.nyx.ability0.short"},
         {"kit.nyx.ability1.name", "kit.nyx.ability1.desc", 6000.0f,
          AbilityMode::Charge, 900.0f},
         {"kit.nyx.ability2.name", "kit.nyx.ability2.desc", 9000.0f,
          AbilityMode::Tap, 0.0f, "kit.nyx.ability2.short"},
         {"kit.nyx.ability3.name", "kit.nyx.ability3.desc", 8000.0f,
          AbilityMode::Tap, 0.0f, "kit.nyx.ability3.short"},
     }},
    // Twelve-slot (docs/design/wade-kit.md): the Boxer. Numbers in
    // include/config/WadeConfig.h. Punches on Q W E, the same punch to the
    // body with Shift; the head and body forms share a cooldown (the kit).
    {CharacterId::Wade,
     "Wade",
     "kit.wade.title",
     Archetype::Striker,
     250.0f,
     262.0f,
     "kit.wade.passive.name",
     "kit.wade.passive.desc",
     {
         {"kit.wade.ability0.name", "kit.wade.ability0.desc",
          Config::Wade::PAW_SWING_MS, AbilityMode::Tap, 0.0f, nullptr, false,
          "assets/ui/abilities/wade_auto_pawing_jab.png"},
         {"kit.wade.ability1.name", "kit.wade.ability1.desc",
          Config::Wade::JAB_LOCKOUT_MS, AbilityMode::Tap, 0.0f, nullptr, true,
          "assets/ui/abilities/wade_q_jab.png"},
         {"kit.wade.ability2.name", "kit.wade.ability2.desc",
          Config::Wade::CROSS_COOLDOWN_MS, AbilityMode::Tap, 0.0f, nullptr,
          true, "assets/ui/abilities/wade_w_cross.png"},
         {"kit.wade.ability3.name", "kit.wade.ability3.desc",
          Config::Wade::HOOK_COOLDOWN_MS, AbilityMode::Tap, 0.0f, nullptr, true,
          "assets/ui/abilities/wade_e_hook.png"},
     },
     true,
     {
         {},  // 4: the infusion core (not keyed on this layout yet)
         {"kit.wade.ability5.name", "kit.wade.ability5.desc",
          Config::Wade::JAB_LOCKOUT_MS, AbilityMode::Tap, 0.0f, nullptr, true,
          "assets/ui/abilities/wade_sq_body_jab.png"},
         {"kit.wade.ability6.name", "kit.wade.ability6.desc",
          Config::Wade::BODY_CROSS_COOLDOWN_MS, AbilityMode::Tap, 0.0f, nullptr,
          true, "assets/ui/abilities/wade_sw_body_cross.png"},
         {"kit.wade.ability7.name", "kit.wade.ability7.desc",
          Config::Wade::HOOK_COOLDOWN_MS, AbilityMode::Tap, 0.0f, nullptr, true,
          "assets/ui/abilities/wade_se_liver_shot.png"},
         {"kit.wade.ability8.name", "kit.wade.ability8.desc",
          Config::Wade::FINAL_ROUND_COOLDOWN_MS, AbilityMode::Tap, 0.0f,
          "kit.wade.ability8.short", true,
          "assets/ui/abilities/wade_r_final_round.png"},
         {},  // 9: Flash (not keyed on this layout yet)
         {"kit.wade.ability10.name", "kit.wade.ability10.desc", 0.0f,
          AbilityMode::Tap, 0.0f, nullptr, true,
          "assets/ui/abilities/wade_d_footwork.png"},
         {"kit.wade.ability11.name", "kit.wade.ability11.desc",
          Config::Wade::POWER_COOLDOWN_MS, AbilityMode::Tap, 0.0f, nullptr,
          true, "assets/ui/abilities/wade_f_power_shot.png"},
         {"kit.wade.ability12.name", "kit.wade.ability12.desc",
          Config::Wade::GUARD_COOLDOWN_MS, AbilityMode::Charge,
          Config::Wade::GUARD_MAX_MS, nullptr, true,
          "assets/ui/abilities/wade_sr_guard.png"},
         {"kit.wade.ability13.name", "kit.wade.ability13.desc",
          Config::Wade::SLIP_COOLDOWN_MS, AbilityMode::Tap, 0.0f, nullptr, true,
          "assets/ui/abilities/wade_sd_slip.png"},
         {"kit.wade.ability14.name", "kit.wade.ability14.desc",
          Config::Wade::CORNER_COOLDOWN_MS, AbilityMode::Tap, 0.0f,
          "kit.wade.ability14.short", true,
          "assets/ui/abilities/wade_sf_go_to_the_corner.png"},
     },
     "assets/ui/abilities/wade_passive.png"},
    // Twelve-slot (docs/design/JUDAS_DOSSIER.md): the Fallen Ronin. Numbers
    // in include/config/JudasConfig.h. The kit runs its own preparations, so
    // none of these has a cast time here.
    {CharacterId::Judas,
     "Judas",
     "kit.judas.title",
     Archetype::Striker,
     215.0f,
     262.0f,
     "kit.judas.passive.name",
     "kit.judas.passive.desc",
     {
         {"kit.judas.ability0.name", "kit.judas.ability0.desc",
          Config::Judas::HILT_SWING_MS, AbilityMode::Tap, 0.0f, nullptr, false,
          "assets/ui/abilities/judas_auto_hilt.png"},
         {"kit.judas.ability1.name", "kit.judas.ability1.desc", 0.0f,
          AbilityMode::Tap, 0.0f, nullptr, true,
          "assets/ui/abilities/judas_q_draw.png"},
         {"kit.judas.ability2.name", "kit.judas.ability2.desc", 0.0f,
          AbilityMode::Tap, 0.0f, nullptr, true,
          "assets/ui/abilities/judas_w_crescent_moon.png"},
         {"kit.judas.ability3.name", "kit.judas.ability3.desc",
          Config::Judas::CROSSCUT_COOLDOWN_MS, AbilityMode::Tap, 0.0f, nullptr,
          true, "assets/ui/abilities/judas_e_crosscut.png"},
     },
     true,
     {
         {},  // 4: the infusion core (not keyed on this layout yet)
         {"kit.judas.ability5.name", "kit.judas.ability5.desc",
          Config::Judas::PARTING_COOLDOWN_MS, AbilityMode::Tap, 0.0f, nullptr,
          true, "assets/ui/abilities/judas_sq_parting_heaven.png"},
         {"kit.judas.ability6.name", "kit.judas.ability6.desc",
          Config::Judas::EIGHT_COOLDOWN_MS, AbilityMode::Tap, 0.0f, nullptr,
          true, "assets/ui/abilities/judas_sw_eight_directions.png"},
         {"kit.judas.ability7.name", "kit.judas.ability7.desc",
          Config::Judas::INHERIT_COOLDOWN_MS, AbilityMode::Tap, 0.0f, nullptr,
          false, "assets/ui/abilities/judas_se_inherit.png"},
         {"kit.judas.ability8.name", "kit.judas.ability8.desc",
          Config::Judas::SILENCE_COOLDOWN_MS, AbilityMode::Tap, 0.0f, nullptr,
          true, "assets/ui/abilities/judas_r_moment_of_silence.png"},
         {},  // 9: Flash (not keyed on this layout yet)
         {"kit.judas.ability10.name", "kit.judas.ability10.desc", 0.0f,
          AbilityMode::Tap, 0.0f, nullptr, true,
          "assets/ui/abilities/judas_d_passing_cut.png"},
         {"kit.judas.ability11.name", "kit.judas.ability11.desc",
          Config::Judas::SEVER_COOLDOWN_MS, AbilityMode::Tap, 0.0f, nullptr,
          true, "assets/ui/abilities/judas_f_sever.png"},
         {"kit.judas.ability12.name", "kit.judas.ability12.desc",
          Config::Judas::UNMOVED_COOLDOWN_MS, AbilityMode::Tap, 0.0f, nullptr,
          false, "assets/ui/abilities/judas_sr_unmoved.png"},
         {"kit.judas.ability13.name", "kit.judas.ability13.desc",
          Config::Judas::DRIFT_COOLDOWN_MS, AbilityMode::Tap, 0.0f, nullptr,
          false, "assets/ui/abilities/judas_sd_drift.png"},
         {"kit.judas.ability14.name", "kit.judas.ability14.desc",
          Config::Judas::STILL_COOLDOWN_MS, AbilityMode::Tap, 0.0f, nullptr,
          false, "assets/ui/abilities/judas_sf_still_water.png"},
     },
     "assets/ui/abilities/judas_passive.png"},
    {CharacterId::Fagan,
     "Fagan",
     "kit.fagan.title",
     Archetype::Playmaker,
     215.0f,
     300.0f,
     "kit.fagan.passive.name",
     "kit.fagan.passive.desc",
     {
         {"kit.fagan.ability0.name", "kit.fagan.ability0.desc", 650.0f,
          AbilityMode::Tap, 0.0f},
         {"kit.fagan.ability1.name", "kit.fagan.ability1.desc", 0.0f,
          AbilityMode::Charge, 1200.0f},
         {"kit.fagan.ability2.name", "kit.fagan.ability2.desc", 750.0f,
          AbilityMode::Tap, 0.0f},
         {"kit.fagan.ability3.name", "kit.fagan.ability3.desc", 6000.0f,
          AbilityMode::Tap, 0.0f},
     }},
    // Twelve-slot (docs/design/valthor-kit.md): the Sovereign. Numbers in
    // include/config/ValthorConfig.h.
    {CharacterId::Valthor,
     "Valthor",
     "kit.valthor.title",
     Archetype::Defender,
     Config::Valthor::MAX_HEALTH,
     218.0f,
     "kit.valthor.passive.name",
     "kit.valthor.passive.desc",
     {
         {"kit.valthor.ability0.name", "kit.valthor.ability0.desc",
          Config::Valthor::FIST_SWING_MS, AbilityMode::Tap, 0.0f, nullptr,
          false},
         {"kit.valthor.ability1.name", "kit.valthor.ability1.desc", 0.0f,
          AbilityMode::Tap, 0.0f, nullptr, true},
         {"kit.valthor.ability2.name", "kit.valthor.ability2.desc", 0.0f,
          AbilityMode::Tap, 0.0f, nullptr, true},
         {"kit.valthor.ability3.name", "kit.valthor.ability3.desc", 0.0f,
          AbilityMode::Tap, 0.0f, nullptr, true},
     },
     true,
     {
         {},  // 4: the infusion core (not keyed on this layout yet)
         {"kit.valthor.ability5.name", "kit.valthor.ability5.desc",
          Config::Valthor::PORTAL_COOLDOWN_MS, AbilityMode::Tap, 0.0f,
          "kit.valthor.ability5.short", true},
         {"kit.valthor.ability6.name", "kit.valthor.ability6.desc",
          Config::Valthor::AEGIS_COOLDOWN_MS, AbilityMode::Tap, 0.0f, nullptr,
          false},
         {"kit.valthor.ability7.name", "kit.valthor.ability7.desc",
          Config::Valthor::SCHEME_COOLDOWN_MS, AbilityMode::Tap, 0.0f, nullptr,
          false},
         {"kit.valthor.ability8.name", "kit.valthor.ability8.desc",
          Config::Valthor::REGENT_COOLDOWN_MS, AbilityMode::Tap, 0.0f, nullptr,
          true},
         {},  // 9: Flash (not keyed on this layout yet)
         {"kit.valthor.ability10.name", "kit.valthor.ability10.desc",
          Config::Valthor::BEACON_COOLDOWN_MS, AbilityMode::Tap, 0.0f, nullptr,
          true},
         {"kit.valthor.ability11.name", "kit.valthor.ability11.desc",
          Config::Valthor::INVOKE_COOLDOWN_MS, AbilityMode::Tap, 0.0f, nullptr,
          true},
         {"kit.valthor.ability12.name", "kit.valthor.ability12.desc",
          Config::Valthor::PROMISE_COOLDOWN_MS, AbilityMode::Tap, 0.0f,
          "kit.valthor.ability12.short", true},
         {"kit.valthor.ability13.name", "kit.valthor.ability13.desc",
          Config::Valthor::DOMAIN_COOLDOWN_MS, AbilityMode::Tap, 0.0f,
          "kit.valthor.ability13.short", false},
         {"kit.valthor.ability14.name", "kit.valthor.ability14.desc",
          Config::Valthor::CONTINGENCY_COOLDOWN_MS, AbilityMode::Tap, 0.0f,
          "kit.valthor.ability14.short", false},
     }},
    {CharacterId::Mordryn,
     "Mordryn",
     "kit.mordryn.title",
     Archetype::Striker,
     240.0f,
     260.0f,
     "kit.mordryn.passive.name",
     "kit.mordryn.passive.desc",
     {
         {"kit.mordryn.ability0.name", "kit.mordryn.ability0.desc", 750.0f,
          AbilityMode::Tap, 0.0f},
         {"kit.mordryn.ability1.name", "kit.mordryn.ability1.desc", 5500.0f,
          AbilityMode::Charge, 1200.0f},
         {"kit.mordryn.ability2.name", "kit.mordryn.ability2.desc", 8000.0f,
          AbilityMode::Tap, 0.0f},
         {"kit.mordryn.ability3.name", "kit.mordryn.ability3.desc", 7200.0f,
          AbilityMode::Tap, 0.0f},
     }},
    {CharacterId::Eliana,
     "Eliana",
     "kit.eliana.title",
     Archetype::Winger,
     205.0f,
     290.0f,
     "kit.eliana.passive.name",
     "kit.eliana.passive.desc",
     {
         {"kit.eliana.ability0.name", "kit.eliana.ability0.desc", 750.0f,
          AbilityMode::Tap, 0.0f},
         {"kit.eliana.ability1.name", "kit.eliana.ability1.desc", 6500.0f,
          AbilityMode::Charge, 1100.0f},
         {"kit.eliana.ability2.name", "kit.eliana.ability2.desc", 8500.0f,
          AbilityMode::Tap, 0.0f},
         {"kit.eliana.ability3.name", "kit.eliana.ability3.desc", 11000.0f,
          AbilityMode::Tap, 0.0f},
     }},
    {CharacterId::Namora,
     "Namora",
     "kit.namora.title",
     Archetype::Defender,
     310.0f,
     225.0f,
     "kit.namora.passive.name",
     "kit.namora.passive.desc",
     {
         {"kit.namora.ability0.name", "kit.namora.ability0.desc", 750.0f,
          AbilityMode::Tap, 0.0f},
         {"kit.namora.ability1.name", "kit.namora.ability1.desc", 6500.0f,
          AbilityMode::Charge, 1100.0f},
         {"kit.namora.ability2.name", "kit.namora.ability2.desc", 6000.0f,
          AbilityMode::Tap, 0.0f},
         {"kit.namora.ability3.name", "kit.namora.ability3.desc", 8000.0f,
          AbilityMode::Tap, 0.0f},
     }},
    {CharacterId::Stitches,
     "Stitches",
     "kit.stitches.title",
     Archetype::Winger,
     235.0f,
     280.0f,
     "kit.stitches.passive.name",
     "kit.stitches.passive.desc",
     {
         {"kit.stitches.ability0.name", "kit.stitches.ability0.desc", 850.0f,
          AbilityMode::Tap, 0.0f},
         {"kit.stitches.ability1.name", "kit.stitches.ability1.desc", 5800.0f,
          AbilityMode::Charge, 1200.0f},
         {"kit.stitches.ability2.name", "kit.stitches.ability2.desc", 5200.0f,
          AbilityMode::Tap, 0.0f},
         {"kit.stitches.ability3.name", "kit.stitches.ability3.desc", 7600.0f,
          AbilityMode::Tap, 0.0f},
     }},
    {CharacterId::Lilith,
     "Lilith",
     "",
     Archetype::Winger,
     210.0f,
     282.0f,
     "kit.lilith.passive.name",
     "kit.lilith.passive.desc",
     {
         {"kit.lilith.ability0.name", "kit.lilith.ability0.desc", 850.0f,
          AbilityMode::Tap, 0.0f},
         {"kit.lilith.ability1.name", "kit.lilith.ability1.desc", 6800.0f,
          AbilityMode::Charge, 1200.0f},
         {"kit.lilith.ability2.name", "kit.lilith.ability2.desc", 9000.0f,
          AbilityMode::Tap, 0.0f},
         {"kit.lilith.ability3.name", "kit.lilith.ability3.desc", 10500.0f,
          AbilityMode::Tap, 0.0f},
     }},
    // MILES types his abilities (docs/design/miles-kit.md): the keys open a
    // command line, and these cooldowns belong to its commands and flags.
    {CharacterId::Miles,
     "MILES",
     "kit.miles.title",
     Archetype::Winger,
     210.0f,
     285.0f,
     "kit.miles.passive.name",
     "kit.miles.passive.desc",
     {
         {"kit.miles.ability0.name", "kit.miles.ability0.desc",
          Config::Miles::PING_MS, AbilityMode::Tap, 0.0f, nullptr, false,
          "assets/ui/abilities/miles_auto_ping.png"},
         {"kit.miles.ability1.name", "kit.miles.ability1.desc",
          Config::Miles::SAVE_COOLDOWN_MS, AbilityMode::Tap, 0.0f, nullptr,
          false, "assets/ui/abilities/miles_q_save.png"},
         {"kit.miles.ability2.name", "kit.miles.ability2.desc",
          Config::Miles::PATCH_COOLDOWN_MS, AbilityMode::Tap, 0.0f, nullptr,
          false, "assets/ui/abilities/miles_w_patch.png"},
         {"kit.miles.ability3.name", "kit.miles.ability3.desc",
          Config::Miles::KILL_COOLDOWN_MS, AbilityMode::Tap, 0.0f, nullptr,
          false, "assets/ui/abilities/miles_e_kill.png"},
     },
     true,
     {
         {},  // 4: the infusion core (not keyed on this layout yet)
         {"kit.miles.ability5.name", "kit.miles.ability5.desc",
          Config::Miles::FORCE_COOLDOWN_MS, AbilityMode::Tap, 0.0f,
          "kit.miles.ability5.short", false,
          "assets/ui/abilities/miles_sq_force.png"},
         {"kit.miles.ability6.name", "kit.miles.ability6.desc",
          Config::Miles::RECURSIVE_COOLDOWN_MS, AbilityMode::Tap, 0.0f,
          "kit.miles.ability6.short", false,
          "assets/ui/abilities/miles_sw_recursive.png"},
         {"kit.miles.ability7.name", "kit.miles.ability7.desc",
          Config::Miles::LOOP_COOLDOWN_MS, AbilityMode::Tap, 0.0f,
          "kit.miles.ability7.short", false,
          "assets/ui/abilities/miles_se_loop.png"},
         {"kit.miles.ability8.name", "kit.miles.ability8.desc",
          Config::Miles::LOCK_IN_COOLDOWN_MS, AbilityMode::Tap, 0.0f, nullptr,
          false, "assets/ui/abilities/miles_r_lock_in.png"},
         {},  // 9: Flash (not keyed on this layout yet)
         {"kit.miles.ability10.name", "kit.miles.ability10.desc",
          Config::Miles::SSH_COOLDOWN_MS, AbilityMode::Tap, 0.0f, nullptr,
          false, "assets/ui/abilities/miles_d_ssh.png"},
         {"kit.miles.ability11.name", "kit.miles.ability11.desc",
          Config::Miles::BREACH_COOLDOWN_MS, AbilityMode::Tap, 0.0f, nullptr,
          false, "assets/ui/abilities/miles_f_breach.png"},
         {"kit.miles.ability12.name", "kit.miles.ability12.desc",
          Config::Miles::SUDO_COOLDOWN_MS, AbilityMode::Tap, 0.0f, nullptr,
          false, "assets/ui/abilities/miles_sr_sudo.png"},
         {"kit.miles.ability13.name", "kit.miles.ability13.desc",
          Config::Miles::BOMB_COOLDOWN_MS, AbilityMode::Tap, 0.0f,
          "kit.miles.ability13.short", false,
          "assets/ui/abilities/miles_sd_logic_bomb.png"},
         {"kit.miles.ability14.name", "kit.miles.ability14.desc",
          Config::Miles::PIPE_COOLDOWN_MS, AbilityMode::Tap, 0.0f,
          "kit.miles.ability14.short", false,
          "assets/ui/abilities/miles_sf_pipe.png"},
     },
     "assets/ui/abilities/miles_passive.png"},
};

static const AbilityInfo FLASH = {"ability.flash.name", "ability.flash.desc",
                                  40000.0f, AbilityMode::Tap, 0.0f};

// Forms a kit switches into (alternateAbility).
static const AbilityInfo MORDRYN_DEMON[KIT_SLOT_COUNT] = {
    {"kit.mordryn.demon.ability0.name", "kit.mordryn.demon.ability0.desc",
     750.0f, AbilityMode::Tap, 0.0f},
    {"kit.mordryn.demon.ability1.name", "kit.mordryn.demon.ability1.desc",
     5500.0f, AbilityMode::Charge, 1200.0f},
    {"kit.mordryn.demon.ability2.name", "kit.mordryn.demon.ability2.desc",
     8000.0f, AbilityMode::Tap, 0.0f},
    {"kit.mordryn.demon.ability3.name", "kit.mordryn.demon.ability3.desc",
     7200.0f, AbilityMode::Tap, 0.0f},
};
static const AbilityInfo NAMORA_INHALE = {"kit.namora.inhale.name",
                                          "kit.namora.inhale.desc", 6500.0f,
                                          AbilityMode::Charge, 1100.0f};
static const AbilityInfo FAGAN_CRYSTAL[KIT_SLOT_COUNT] = {
    {"kit.fagan.crystal.ability0.name", "kit.fagan.crystal.ability0.desc",
     650.0f, AbilityMode::Tap, 0.0f},
    {"kit.fagan.crystal.ability1.name", "kit.fagan.crystal.ability1.desc",
     4500.0f, AbilityMode::Charge, 1200.0f},
    {"kit.fagan.crystal.ability2.name", "kit.fagan.crystal.ability2.desc",
     750.0f, AbilityMode::Tap, 0.0f},
    {"kit.fagan.crystal.ability3.name", "kit.fagan.crystal.ability3.desc",
     6000.0f, AbilityMode::Tap, 0.0f},
};
static const AbilityInfo FAGAN_HORN[KIT_SLOT_COUNT] = {
    {"kit.fagan.horn.ability0.name", "kit.fagan.horn.ability0.desc", 650.0f,
     AbilityMode::Tap, 0.0f, "kit.fagan.horn.ability0.short"},
    {"kit.fagan.horn.ability1.name", "kit.fagan.horn.ability1.desc", 4500.0f,
     AbilityMode::Charge, 1200.0f},
    {"kit.fagan.horn.ability2.name", "kit.fagan.horn.ability2.desc", 750.0f,
     AbilityMode::Tap, 0.0f},
    {"kit.fagan.horn.ability3.name", "kit.fagan.horn.ability3.desc", 6000.0f,
     AbilityMode::Tap, 0.0f},
};
static const AbilityInfo FAGAN_METAL[KIT_SLOT_COUNT] = {
    {"kit.fagan.metal.ability0.name", "kit.fagan.metal.ability0.desc", 650.0f,
     AbilityMode::Tap, 0.0f, "kit.fagan.metal.ability0.short"},
    {"kit.fagan.metal.ability1.name", "kit.fagan.metal.ability1.desc", 4500.0f,
     AbilityMode::Charge, 1200.0f},
    {"kit.fagan.metal.ability2.name", "kit.fagan.metal.ability2.desc", 750.0f,
     AbilityMode::Tap, 0.0f, "kit.fagan.metal.ability2.short"},
    {"kit.fagan.metal.ability3.name", "kit.fagan.metal.ability3.desc", 6000.0f,
     AbilityMode::Tap, 0.0f},
};
// El Presidente holding a foe (Resonance).
static const AbilityInfo PRESIDENTE_GRAB[KIT_SLOT_COUNT] = {
    {"kit.presidente.grab.ability0.name", "kit.presidente.grab.ability0.desc",
     600.0f, AbilityMode::Tap, 0.0f},
    {"kit.presidente.grab.ability1.name", "kit.presidente.grab.ability1.desc",
     0.0f, AbilityMode::Channel, 1.0e9f},
    {"kit.presidente.grab.ability2.name", "kit.presidente.grab.ability2.desc",
     7000.0f, AbilityMode::Tap, 0.0f, "kit.presidente.grab.ability2.short"},
    {"kit.presidente.grab.ability3.name", "kit.presidente.grab.ability3.desc",
     9000.0f, AbilityMode::Tap, 0.0f, "kit.presidente.grab.ability3.short"},
};

namespace {
struct Localised;
const Localised& localised();
}  // namespace

const AbilityInfo& flashAbility();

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

const KitInfo* kitInfo(uint32_t characterId);

bool isPlayable(uint32_t characterId) {
  return kitInfo(characterId) != nullptr;
}

bool isOnRoster(uint32_t characterId) {
  switch (characterId) {
    case CharacterId::Volgore:
    case CharacterId::Zephyr:
    case CharacterId::Isaac:
    case CharacterId::Mina:
    case CharacterId::Miles:
    case CharacterId::Wade:
    case CharacterId::Judas:
    case CharacterId::Nolan:
      return true;
    default:
      return false;
  }
}

Archetype crewRole(const KitInfo& kit) {
  // His new design is a Playmaker; the kit is still the prototype Striker.
  if (kit.characterId == CharacterId::Nolan) return Archetype::Playmaker;
  return kit.archetype;
}

Archetype shownRole(const KitInfo& kit, uint8_t resource) {
  const Archetype now = combatArchetype(kit, resource);
  return now == kit.archetype ? crewRole(kit) : now;
}

bool kitInTheWorks(uint32_t characterId) {
  return characterId == CharacterId::Nolan;
}

std::vector<uint32_t> charactersForRole(Archetype role) {
  std::vector<uint32_t> characters;
  for (const KitInfo& kit : KITS) {
    if (crewRole(kit) == role) characters.push_back(kit.characterId);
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

float rolePar(Archetype role) {
  const size_t index = static_cast<size_t>(role);
  assert(index < 4 && "an archetype has a par score");
  const float par = Tuning::ROLE_PAR[index];
  assert(par > 0.0f && "par scores are positive");
  return par;
}

int ratingPercent(Archetype role, int score) {
  return static_cast<int>(
      std::lround(100.0f * static_cast<float>(score) / rolePar(role)));
}

int ratingPercent(uint32_t characterId, uint8_t resource, int score) {
  const KitInfo* kit = kitInfo(characterId);
  if (!kit) {
    float mean = 0.0f;
    for (float par : Tuning::ROLE_PAR) mean += par / 4.0f;
    return static_cast<int>(std::lround(100.0f * score / mean));
  }
  return ratingPercent(combatArchetype(*kit, resource), score);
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

float volgoreDragRange(uint8_t resource) {
  return Tuning::VOLGORE_DRAG_MIN + volgoreReach(resource) -
         Tuning::VOLGORE_REACH_MIN;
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
      return Config::Wade::PAW_REACH - 10.0f;  // the Pawing Jab
    case CharacterId::Judas:
      return Config::Judas::HILT_REACH - 10.0f;  // the hilt strike
    case CharacterId::Presidente:
      // Lucha Libre grabs at arm's length; Látigo throws from range.
      return resource >= 200 ? 360.0f : 60.0f;
    case CharacterId::Kade:
      return Tuning::KADE_SHOT_RANGE - 10.0f;
    case CharacterId::Fagan:
      return resource == static_cast<uint8_t>(FaganRelic::LivingMetal) ? 185.0f
                                                                       : 125.0f;
    case CharacterId::Valthor:
      return Config::Valthor::FIST_REACH - 10.0f;  // Iron Fist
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
      return Config::Miles::PING_RANGE;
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
        0.0f,
        AbilityMode::Tap,
        0.0f,
        nullptr,
        true,
        "assets/ui/abilities/zephyr_q_thunderbolt.png",
        1000.0f};
    return &THUNDERBOLT;
  }
  if (slot == 12 && (kitMode & Tuning::ZEPHYR_FRONT_BIT)) {
    static const AbilityInfo STORM_FRONT = {
        "Storm Front",
        "The storm has broken: 30% more damage and poise until it passes.",
        45000.0f,
        AbilityMode::Tap,
        0.0f,
        "Storm Front",
        false,
        "assets/ui/abilities/zephyr_sr_storm_front.png"};
    return &STORM_FRONT;
  }
  return nullptr;
}

static std::string valthorSpellKey(int spell, const char* part) {
  assert(spell >= 1 && spell <= Tuning::VALTHOR_SPELLS);
  return "kit.valthor.spell" + std::to_string(spell) + "." + part;
}

ValthorSpellText valthorSpellText(int spell) {
  return {Text::cstr(valthorSpellKey(spell, "name")),
          Text::cstr(valthorSpellKey(spell, "short")),
          Text::cstr(valthorSpellKey(spell, "desc"))};
}

const char* milesSlotIcon(int slot, float cooldownMs, uint8_t kitMode) {
  if (slot != 11 || cooldownMs <= 0.0f || (kitMode & MilesMode::LockInBit)) {
    return nullptr;
  }
  return "assets/ui/abilities/miles_f_ddos.png";
}

const AbilityInfo* alternateAbility(uint32_t characterId, int slot,
                                    uint8_t resource);

const char* treeName(InfusionTree t) {
  switch (t) {
    case InfusionTree::Offense:
      return Text::cstr("tree.offense");
    case InfusionTree::Defense:
      return Text::cstr("tree.defense");
    case InfusionTree::Mobility:
      return Text::cstr("tree.mobility");
    case InfusionTree::Genealogy:
      return Text::cstr("tree.genealogy");
  }
  return "";
}

// Text follows specs/infusion-builds.md, Part 0 (the verb cores, #112).
static const AbilityInfo CORE_ABILITIES[GENUS_COUNT + 1] = {
    {"core.none.name", "core.none.desc", 0.0f, AbilityMode::Tap, 0.0f},
    {"core.venoxarid.name", "core.venoxarid.desc", 12000.0f, AbilityMode::Tap,
     0.0f},
    {"core.cerebrian.name", "core.cerebrian.desc", 14000.0f, AbilityMode::Tap,
     0.0f},
    {"core.frigidariant.name", "core.frigidariant.desc", 14000.0f,
     AbilityMode::Tap, 0.0f},
    {"core.magnarok.name", "core.magnarok.desc", 12000.0f, AbilityMode::Tap,
     0.0f},
};

static const InfusionText INFUSION_TEXT[GENUS_COUNT + 1][TREE_COUNT] = {
    {{"", ""}, {"", ""}, {"", ""}, {"", ""}},
    {
        {"infusion.venoxarid.offense.name", "infusion.venoxarid.offense.desc"},
        {"infusion.venoxarid.defense.name", "infusion.venoxarid.defense.desc"},
        {"infusion.venoxarid.mobility.name",
         "infusion.venoxarid.mobility.desc"},
        {"infusion.venoxarid.genealogy.name",
         "infusion.venoxarid.genealogy.desc"},
    },
    {
        {"infusion.cerebrian.offense.name", "infusion.cerebrian.offense.desc"},
        {"infusion.cerebrian.defense.name", "infusion.cerebrian.defense.desc"},
        {"infusion.cerebrian.mobility.name",
         "infusion.cerebrian.mobility.desc"},
        {"infusion.cerebrian.genealogy.name",
         "infusion.cerebrian.genealogy.desc"},
    },
    {
        {"infusion.frigidariant.offense.name",
         "infusion.frigidariant.offense.desc"},
        {"infusion.frigidariant.defense.name",
         "infusion.frigidariant.defense.desc"},
        {"infusion.frigidariant.mobility.name",
         "infusion.frigidariant.mobility.desc"},
        {"infusion.frigidariant.genealogy.name",
         "infusion.frigidariant.genealogy.desc"},
    },
    {
        {"infusion.magnarok.offense.name", "infusion.magnarok.offense.desc"},
        {"infusion.magnarok.defense.name", "infusion.magnarok.defense.desc"},
        {"infusion.magnarok.mobility.name", "infusion.magnarok.mobility.desc"},
        {"infusion.magnarok.genealogy.name",
         "infusion.magnarok.genealogy.desc"},
    },
};

// Eye's recharge has no trait in the spec's tag list, so it is the same
// for everyone ("Eyes everywhere" builds work on any archetype).
static const InfusionPartInfo PARTS[PART_COUNT] = {
    {"part.talon.name", "part.talon.desc", 0.06f, 0.0f, 0.0f, 0.0f,
     Trait::Damage},
    {"part.hide.name", "part.hide.desc", 0.0f, 12.0f, 0.0f, 0.0f,
     Trait::Resilience},
    {"part.eye.name", "part.eye.desc", 0.0f, 0.0f, 0.06f, 0.0f, Trait::None},
    {"part.sinew.name", "part.sinew.desc", 0.0f, 0.0f, 0.0f, 0.04f,
     Trait::Mobility},
    {"part.crown.name", "part.crown.desc", 0.0f, 0.0f, 0.0f, 0.0f, Trait::None},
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

// Status names by key rather than EffectRegistry: some targets link
// ArenaData without Effect.cpp.
std::string crownText(Genus genus, int grade) {
  assert(validGrade(grade));
  static const char* STATUS[] = {"", "status.poison", "status.expose",
                                 "status.slow", "status.wound"};
  static const char* BUFF[] = {"", "status.haste", "status.sharpened",
                               "status.fortified", "status.empowered"};
  int g = static_cast<int>(genus);
  assert(g >= 1 && g <= GENUS_COUNT);
  const std::string& buff = Text::get(BUFF[g]);
  std::string out = Text::fmt("crown.listen", {{"radius", CROWN_RADIUS},
                                               {"status", Text::get(STATUS[g])},
                                               {"buff", buff},
                                               {"genus", genusName(genus)},
                                               {"max", CROWN_STACKS_PER_FIRE}});
  if (grade >= GRADE_REFINED) {
    out += Text::fmt("crown.share", {{"buff", buff}});
  }
  if (grade >= GRADE_EXALTED) {
    out +=
        Text::fmt("crown.throne", {{"seconds", CROWN_THRONE_PULSE_MS / 1000.0f},
                                   {"radius", CROWN_THRONE_RADIUS},
                                   {"buff", buff}});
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

const InfusionPartInfo& partInfo(InfusionPart part);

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

// A part's own effect, its numbers scaled by `scale` (1 for the plain
// tooltip). PARTS holds keys; this reads the raw table.
static std::string partAmount(InfusionPart part, float scale) {
  const InfusionPartInfo& info = PARTS[static_cast<int>(part)];
  switch (part) {
    case InfusionPart::Talon:
      return Text::fmt(info.description,
                       {{"pct", info.damageBonus * 100.0f * scale}});
    case InfusionPart::Hide:
      return Text::fmt(info.description,
                       {{"health", info.maxHealthBonus * scale}});
    case InfusionPart::Eye:
      return Text::fmt(info.description,
                       {{"pct", info.rechargeBonus * 100.0f * scale}});
    case InfusionPart::Sinew:
      return Text::fmt(info.description,
                       {{"pct", info.speedBonus * 100.0f * scale}});
    case InfusionPart::Crown:
      return Text::fmt(info.description, {{"radius", CROWN_RADIUS}});
  }
  assert(false && "partAmount: no part");
  return "";
}

std::string partDescription(InfusionPart part, uint32_t characterId) {
  const InfusionPartInfo& info = partInfo(part);
  const KitInfo* kit = kitInfo(characterId);
  if (!kit || info.trait == Trait::None) return info.description;
  float k = partMultiplier(part, characterId);
  return Text::fmt("part.scaled", {{"amount", partAmount(part, k)},
                                   {"archetype", archetypeName(kit->archetype)},
                                   {"mult", k}});
}

// The suit layout: one entry per node, in Talent order. Tier 1 is the single
// "leg" out of the core into each tree; every later tier is a choice.
// Talent behaviour lives in src/Infusions.cpp.
static const SuitNode SUIT_NODES[] = {
    // ---- Offense -----------------------------------------------------------
    {InfusionTree::Offense, 1, Talent::KillerInstinct,
     "talent.killer_instinct.name", "talent.killer_instinct.desc"},
    {InfusionTree::Offense, 2, Talent::OpeningStrike,
     "talent.opening_strike.name", "talent.opening_strike.desc"},
    {InfusionTree::Offense, 2, Talent::Relentless, "talent.relentless.name",
     "talent.relentless.desc"},
    {InfusionTree::Offense, 3, Talent::Affliction, "talent.affliction.name",
     "talent.affliction.desc"},
    {InfusionTree::Offense, 3, Talent::Executioner, "talent.executioner.name",
     "talent.executioner.desc"},
    {InfusionTree::Offense, 4, Talent::Bloodlust, "talent.bloodlust.name",
     "talent.bloodlust.desc"},
    {InfusionTree::Offense, 4, Talent::FocusFire, "talent.focus_fire.name",
     "talent.focus_fire.desc"},
    // ---- Defense -----------------------------------------------------------
    {InfusionTree::Defense, 1, Talent::Plating, "talent.plating.name",
     "talent.plating.desc"},
    {InfusionTree::Defense, 2, Talent::SecondWind, "talent.second_wind.name",
     "talent.second_wind.desc"},
    {InfusionTree::Defense, 2, Talent::Regrowth, "talent.regrowth.name",
     "talent.regrowth.desc"},
    {InfusionTree::Defense, 3, Talent::Guardian, "talent.guardian.name",
     "talent.guardian.desc"},
    {InfusionTree::Defense, 3, Talent::Thorns, "talent.thorns.name",
     "talent.thorns.desc"},
    {InfusionTree::Defense, 4, Talent::LastStand, "talent.last_stand.name",
     "talent.last_stand.desc"},
    {InfusionTree::Defense, 4, Talent::ShareTheLoad,
     "talent.share_the_load.name", "talent.share_the_load.desc"},
    // ---- Mobility ----------------------------------------------------------
    {InfusionTree::Mobility, 1, Talent::LightFrame, "talent.light_frame.name",
     "talent.light_frame.desc"},
    {InfusionTree::Mobility, 2, Talent::QuickRecovery,
     "talent.quick_recovery.name", "talent.quick_recovery.desc"},
    {InfusionTree::Mobility, 2, Talent::Slipstream, "talent.slipstream.name",
     "talent.slipstream.desc"},
    {InfusionTree::Mobility, 3, Talent::HitAndRun, "talent.hit_and_run.name",
     "talent.hit_and_run.desc"},
    {InfusionTree::Mobility, 3, Talent::Tailwind, "talent.tailwind.name",
     "talent.tailwind.desc"},
    {InfusionTree::Mobility, 4, Talent::Blitz, "talent.blitz.name",
     "talent.blitz.desc"},
    {InfusionTree::Mobility, 4, Talent::EscapeArtist,
     "talent.escape_artist.name", "talent.escape_artist.desc"},
    // ---- Genealogy ---------------------------------------------------------
    {InfusionTree::Genealogy, 1, Talent::Bloodline, "talent.bloodline.name",
     "talent.bloodline.desc"},
    {InfusionTree::Genealogy, 2, Talent::Purebred, "talent.purebred.name",
     "talent.purebred.desc"},
    {InfusionTree::Genealogy, 2, Talent::HybridVigor,
     "talent.hybrid_vigor.name", "talent.hybrid_vigor.desc"},
    {InfusionTree::Genealogy, 3, Talent::Overcharge, "talent.overcharge.name",
     "talent.overcharge.desc"},
    {InfusionTree::Genealogy, 3, Talent::SharedGift, "talent.shared_gift.name",
     "talent.shared_gift.desc"},
    {InfusionTree::Genealogy, 4, Talent::ApexMutation,
     "talent.apex_mutation.name", "talent.apex_mutation.desc"},
    {InfusionTree::Genealogy, 4, Talent::FeedbackLoop,
     "talent.feedback_loop.name", "talent.feedback_loop.desc"},
    // ---- Signature talents (G5, #127): tier 3, one archetype each ----------
    {InfusionTree::Offense, 3, Talent::Setup, "talent.setup.name",
     "talent.setup.desc", static_cast<int8_t>(Archetype::Playmaker)},
    {InfusionTree::Defense, 3, Talent::CrowdShield, "talent.crowd_shield.name",
     "talent.crowd_shield.desc", static_cast<int8_t>(Archetype::Playmaker)},
    {InfusionTree::Mobility, 3, Talent::Gather, "talent.gather.name",
     "talent.gather.desc", static_cast<int8_t>(Archetype::Playmaker)},
    {InfusionTree::Genealogy, 3, Talent::Lockdown, "talent.lockdown.name",
     "talent.lockdown.desc", static_cast<int8_t>(Archetype::Playmaker)},
    {InfusionTree::Offense, 3, Talent::Conduit, "talent.conduit.name",
     "talent.conduit.desc", static_cast<int8_t>(Archetype::Winger)},
    {InfusionTree::Defense, 3, Talent::Purifier, "talent.purifier.name",
     "talent.purifier.desc", static_cast<int8_t>(Archetype::Winger)},
    {InfusionTree::Mobility, 3, Talent::Arrival, "talent.arrival.name",
     "talent.arrival.desc", static_cast<int8_t>(Archetype::Winger)},
    {InfusionTree::Genealogy, 3, Talent::Lifeblood, "talent.lifeblood.name",
     "talent.lifeblood.desc", static_cast<int8_t>(Archetype::Winger)},
    {InfusionTree::Offense, 3, Talent::Retribution, "talent.retribution.name",
     "talent.retribution.desc", static_cast<int8_t>(Archetype::Defender)},
    {InfusionTree::Defense, 3, Talent::LightningRod,
     "talent.lightning_rod.name", "talent.lightning_rod.desc",
     static_cast<int8_t>(Archetype::Defender)},
    {InfusionTree::Mobility, 3, Talent::Anchor, "talent.anchor.name",
     "talent.anchor.desc", static_cast<int8_t>(Archetype::Defender)},
    {InfusionTree::Genealogy, 3, Talent::Bastion, "talent.bastion.name",
     "talent.bastion.desc", static_cast<int8_t>(Archetype::Defender)},
    {InfusionTree::Offense, 3, Talent::Overkill, "talent.overkill.name",
     "talent.overkill.desc", static_cast<int8_t>(Archetype::Striker)},
    {InfusionTree::Defense, 3, Talent::Overclock, "talent.overclock.name",
     "talent.overclock.desc", static_cast<int8_t>(Archetype::Striker)},
    {InfusionTree::Mobility, 3, Talent::Momentum, "talent.momentum.name",
     "talent.momentum.desc", static_cast<int8_t>(Archetype::Striker)},
    {InfusionTree::Genealogy, 3, Talent::Opportunist, "talent.opportunist.name",
     "talent.opportunist.desc", static_cast<int8_t>(Archetype::Striker)},
};
static_assert(sizeof(SUIT_NODES) / sizeof(SUIT_NODES[0]) == TALENT_COUNT,
              "one suit node per talent");

int suitNodeCount() { return TALENT_COUNT; }

bool nodeOpenTo(int node, int archetype) {
  int8_t owner = suitNode(node).archetype;
  return owner == ANY_ARCHETYPE || owner == archetype;
}

int suitArchetype(uint32_t characterId) {
  const KitInfo* kit = kitInfo(characterId);
  return kit ? static_cast<int>(kit->archetype) : ANY_ARCHETYPE;
}

const SuitNode& suitNode(int index);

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
  if (self.tier == 3 && suitTier3Cap() > 0 &&
      filledTier3(nodeGenus) >= suitTier3Cap()) {
    return NodeState::Capped;
  }
  return self.tier > maxTier ? NodeState::Later : NodeState::Open;
}

namespace {
int tier3CapInForce = SUIT_TIER3_CAP;
}

int suitTier3Cap() { return tier3CapInForce; }

void setSuitTier3Cap(int cap) {
  assert(cap >= 0 && cap <= TREE_COUNT);
  tier3CapInForce = cap;
}

int filledTier3(const Genus* nodeGenus) {
  assert(nodeGenus != nullptr);
  int filled = 0;
  for (int i = 0; i < TALENT_COUNT; i++) {
    if (SUIT_NODES[i].tier == 3 && nodeGenus[i] != Genus::None) filled++;
  }
  return filled;
}

const AbilityInfo& coreAbility(Genus g);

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
        {{"infusion.venoxarid.offense.refined.name",
          "infusion.venoxarid.offense.refined.desc"},
         {"infusion.venoxarid.offense.exalted.name",
          "infusion.venoxarid.offense.exalted.desc"}},
        {{"infusion.venoxarid.defense.refined.name",
          "infusion.venoxarid.defense.refined.desc"},
         {"infusion.venoxarid.defense.exalted.name",
          "infusion.venoxarid.defense.exalted.desc"}},
        {{"infusion.venoxarid.mobility.refined.name",
          "infusion.venoxarid.mobility.refined.desc"},
         {"infusion.venoxarid.mobility.exalted.name",
          "infusion.venoxarid.mobility.exalted.desc"}},
        {{"infusion.venoxarid.genealogy.refined.name",
          "infusion.venoxarid.genealogy.refined.desc"},
         {"infusion.venoxarid.genealogy.exalted.name",
          "infusion.venoxarid.genealogy.exalted.desc"}},
    },
    // Cerebrian
    {
        {{"infusion.cerebrian.offense.refined.name",
          "infusion.cerebrian.offense.refined.desc"},
         {"infusion.cerebrian.offense.exalted.name",
          "infusion.cerebrian.offense.exalted.desc"}},
        {{"infusion.cerebrian.defense.refined.name",
          "infusion.cerebrian.defense.refined.desc"},
         {"infusion.cerebrian.defense.exalted.name",
          "infusion.cerebrian.defense.exalted.desc"}},
        {{"infusion.cerebrian.mobility.refined.name",
          "infusion.cerebrian.mobility.refined.desc"},
         {"infusion.cerebrian.mobility.exalted.name",
          "infusion.cerebrian.mobility.exalted.desc"}},
        {{"infusion.cerebrian.genealogy.refined.name",
          "infusion.cerebrian.genealogy.refined.desc"},
         {"infusion.cerebrian.genealogy.exalted.name",
          "infusion.cerebrian.genealogy.exalted.desc"}},
    },
    // Frigidariant
    {
        {{"infusion.frigidariant.offense.refined.name",
          "infusion.frigidariant.offense.refined.desc"},
         {"infusion.frigidariant.offense.exalted.name",
          "infusion.frigidariant.offense.exalted.desc"}},
        {{"infusion.frigidariant.defense.refined.name",
          "infusion.frigidariant.defense.refined.desc"},
         {"infusion.frigidariant.defense.exalted.name",
          "infusion.frigidariant.defense.exalted.desc"}},
        {{"infusion.frigidariant.mobility.refined.name",
          "infusion.frigidariant.mobility.refined.desc"},
         {"infusion.frigidariant.mobility.exalted.name",
          "infusion.frigidariant.mobility.exalted.desc"}},
        {{"infusion.frigidariant.genealogy.refined.name",
          "infusion.frigidariant.genealogy.refined.desc"},
         {"infusion.frigidariant.genealogy.exalted.name",
          "infusion.frigidariant.genealogy.exalted.desc"}},
    },
    // Magnarok
    {
        {{"infusion.magnarok.offense.refined.name",
          "infusion.magnarok.offense.refined.desc"},
         {"infusion.magnarok.offense.exalted.name",
          "infusion.magnarok.offense.exalted.desc"}},
        {{"infusion.magnarok.defense.refined.name",
          "infusion.magnarok.defense.refined.desc"},
         {"infusion.magnarok.defense.exalted.name",
          "infusion.magnarok.defense.exalted.desc"}},
        {{"infusion.magnarok.mobility.refined.name",
          "infusion.magnarok.mobility.refined.desc"},
         {"infusion.magnarok.mobility.exalted.name",
          "infusion.magnarok.mobility.exalted.desc"}},
        {{"infusion.magnarok.genealogy.refined.name",
          "infusion.magnarok.genealogy.refined.desc"},
         {"infusion.magnarok.genealogy.exalted.name",
          "infusion.magnarok.genealogy.exalted.desc"}},
    },
};

const InfusionText& infusionText(Genus g, InfusionTree tree, int grade);

const char* gradeName(int grade) {
  switch (grade) {
    case GRADE_RAW:
      return Text::cstr("grade.1");
    case GRADE_REFINED:
      return Text::cstr("grade.2");
    case GRADE_EXALTED:
      return Text::cstr("grade.3");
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
  // Another archetype's signature node does not exist for this suit.
  if (!nodeOpenTo(node, suit.archetype)) return SlotBlock::NodeNotOpen;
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

// ---- Localised copies of the tables ---------------------------------------
// The tables above name their text by key. These copies, built once on first
// use, hold the text itself, so every caller (HUD, menus, tests, the sim)
// reads plain strings. Talent and part text with {numbers} is filled from
// the rules' own constants (TalentTuning.h, PARTS) here.
namespace {

const char* local(const char* key) {
  if (key == nullptr || *key == '\0') return key;
  return Text::cstr(key);
}

AbilityInfo localAbility(const AbilityInfo& a) {
  AbilityInfo out = a;
  if (a.name == nullptr) return out;  // an empty twelve-slot entry
  out.name = local(a.name);
  out.description = local(a.description);
  out.shortName = local(a.shortName);
  return out;
}

InfusionText localInfusion(const InfusionText& t) {
  InfusionText out = t;
  out.name = local(t.name);
  out.description = local(t.description);
  return out;
}

double pct(float fraction) { return fraction * 100.0; }
double secs(float ms) { return ms / 1000.0; }

std::string talentText(const SuitNode& node) {
  namespace T = TalentTuning;
  const char* key = node.description;
  switch (node.talent) {
    case Talent::KillerInstinct:
      return Text::fmt(key, {{"crit", pct(T::KILLER_INSTINCT_CRIT)}});
    case Talent::OpeningStrike:
      return Text::fmt(key, {{"bonus", pct(T::OPENING_STRIKE_BONUS)}});
    case Talent::Relentless:
      return Text::fmt(
          key,
          {{"per_hit", pct(T::RELENTLESS_PER_HIT)},
           {"seconds", secs(T::RELENTLESS_MS)},
           {"max", pct(T::RELENTLESS_PER_HIT * T::RELENTLESS_MAX_STACKS)}});
    case Talent::Affliction:
      return Text::fmt(key, {{"bonus", pct(T::AFFLICTION_BONUS)}});
    case Talent::Executioner:
      return Text::fmt(key, {{"bonus", pct(T::EXECUTIONER_BONUS)},
                             {"below", pct(T::EXECUTIONER_BELOW)}});
    case Talent::Bloodlust:
      return Text::fmt(key, {{"seconds", secs(T::BLOODLUST_MS)},
                             {"max", T::BLOODLUST_MAX_STACKS}});
    case Talent::FocusFire:
      return Text::fmt(key, {{"seconds", secs(T::FOCUS_FIRE_MS)}});
    case Talent::Plating:
      return Text::fmt(key, {{"pct", pct(T::PLATING_REDUCTION)}});
    case Talent::SecondWind:
      return Text::fmt(key, {{"below", pct(T::SECOND_WIND_BELOW)},
                             {"shield", pct(T::SECOND_WIND_SHIELD)},
                             {"cooldown", secs(T::SECOND_WIND_COOLDOWN_MS)}});
    case Talent::Regrowth:
      return Text::fmt(key, {{"delay", secs(T::REGROWTH_DELAY_MS)},
                             {"pct", pct(T::REGROWTH_PER_SECOND)}});
    case Talent::Guardian:
      return Text::fmt(key, {{"radius", T::GUARDIAN_RADIUS},
                             {"pct", pct(T::GUARDIAN_REDUCTION)}});
    case Talent::Thorns:
      return Text::fmt(key, {{"damage", T::THORNS_DAMAGE}});
    case Talent::LastStand:
      return Text::fmt(key, {{"seconds", secs(T::LAST_STAND_MS)}});
    case Talent::ShareTheLoad:
      return Text::fmt(key, {{"radius", T::SHARE_THE_LOAD_RADIUS}});
    case Talent::LightFrame:
      return Text::fmt(key, {{"pct", pct(T::LIGHT_FRAME_SPEED)}});
    case Talent::QuickRecovery:
      return Text::fmt(key, {{"pct", pct(T::QUICK_RECOVERY)}});
    case Talent::Slipstream:
      return Text::fmt(key, {{"seconds", secs(T::SLIPSTREAM_MS)}});
    case Talent::HitAndRun:
      return Text::fmt(key, {{"pct", pct(T::HIT_AND_RUN_SPEED)},
                             {"seconds", secs(T::HIT_AND_RUN_MS)}});
    case Talent::Tailwind:
      return Text::fmt(key, {{"radius", T::TAILWIND_RADIUS}});
    case Talent::Blitz:
      return Text::fmt(
          key, {{"seconds", secs(T::BLITZ_MS)}, {"pct", pct(T::BLITZ_BONUS)}});
    case Talent::EscapeArtist:
      return Text::fmt(key, {{"below", pct(T::ESCAPE_ARTIST_BELOW)},
                             {"seconds", secs(T::ESCAPE_ARTIST_MS)},
                             {"cooldown", secs(T::ESCAPE_ARTIST_COOLDOWN_MS)}});
    case Talent::Bloodline:
      return Text::fmt(key, {{"pct", pct(T::BLOODLINE_RECHARGE)}});
    case Talent::Purebred:
      return Text::fmt(key, {{"pct", pct(T::PUREBRED_PER_INFUSION)}});
    case Talent::HybridVigor:
      return Text::fmt(key, {{"pct", pct(T::HYBRID_VIGOR_PER_GENUS)},
                             {"max_buffs", T::HYBRID_VIGOR_MAX_BUFFS}});
    case Talent::Overcharge:
      return Text::fmt(key, {{"pct", pct(T::OVERCHARGE_BONUS)}});
    case Talent::SharedGift:
      return Text::fmt(key, {{"radius", T::SHARED_GIFT_RADIUS},
                             {"pct", pct(T::SHARED_GIFT_HEAL)}});
    case Talent::ApexMutation:
      return Text::get(key);
    case Talent::FeedbackLoop:
      return Text::fmt(key, {{"seconds", secs(T::FEEDBACK_LOOP_MS)}});
    // Signature talents (G5, #127)
    case Talent::Setup:
      return Text::fmt(key, {{"stacks", T::SETUP_VULNERABLE},
                             {"seconds", secs(T::SETUP_MS)}});
    case Talent::CrowdShield:
      return Text::fmt(key, {{"radius", T::CROWD_SHIELD_RADIUS},
                             {"max", T::CROWD_SHIELD_MAX}});
    case Talent::Gather:
    case Talent::Conduit:
    case Talent::Purifier:
      return Text::get(key);
    case Talent::Lockdown:
      return Text::fmt(key, {{"pct", pct(T::LOCKDOWN_EXTEND - 1.0f)}});
    case Talent::Arrival:
      return Text::fmt(
          key, {{"radius", T::ARRIVAL_RADIUS}, {"pct", pct(T::ARRIVAL_HEAL)}});
    case Talent::Lifeblood:
      return Text::fmt(key, {{"pct", pct(T::LIFEBLOOD_HEAL)},
                             {"max", T::LIFEBLOOD_MAX_EFFECTS}});
    case Talent::Retribution:
      return Text::fmt(key, {{"cap", T::RETRIBUTION_CAP}});
    case Talent::LightningRod:
      return Text::fmt(key, {{"seconds", secs(T::LIGHTNING_ROD_MS)},
                             {"radius", T::LIGHTNING_ROD_RADIUS}});
    case Talent::Anchor:
      return Text::fmt(key, {{"seconds", secs(T::ANCHOR_STILL_MS)},
                             {"radius", T::ANCHOR_RADIUS}});
    case Talent::Bastion:
      return Text::fmt(key, {{"seconds", secs(T::BASTION_REGEN_MS)},
                             {"cap", T::BASTION_BASE_CAP},
                             {"health", T::BASTION_HEALTH_PER_GUARD}});
    case Talent::Overkill:
      return Text::fmt(key, {{"pct", pct(T::OVERKILL_PER_STACK)},
                             {"crit", pct(T::OVERKILL_STACK_CRIT)},
                             {"max", T::OVERKILL_MAX},
                             {"line", pct(T::OVERKILL_CRIT_LINE)}});
    case Talent::Overclock:
      return Text::fmt(key, {{"vulnerable", T::OVERCLOCK_VULNERABLE},
                             {"extra", T::OVERCLOCK_EXTRA_EMPOWERED},
                             {"opener", T::OVERCLOCK_OPENER}});
    case Talent::Momentum:
      return Text::fmt(key, {{"cap", pct(T::MOMENTUM_CAP)}});
    case Talent::Opportunist:
      return Text::fmt(key, {{"seconds", secs(T::OPPORTUNIST_MS)}});
    case Talent::Count:
      break;
  }
  assert(false && "talentText: no talent");
  return key;
}

struct Localised {
  std::vector<KitInfo> kits;
  AbilityInfo flash;
  AbilityInfo demon[KIT_SLOT_COUNT];
  AbilityInfo inhale;
  AbilityInfo crystal[KIT_SLOT_COUNT];
  AbilityInfo horn[KIT_SLOT_COUNT];
  AbilityInfo metal[KIT_SLOT_COUNT];
  AbilityInfo grab[KIT_SLOT_COUNT];
  AbilityInfo core[GENUS_COUNT + 1];
  InfusionText infusion[GENUS_COUNT + 1][TREE_COUNT];
  InfusionText graded[GENUS_COUNT + 1][TREE_COUNT][2];
  InfusionPartInfo parts[PART_COUNT];
  SuitNode nodes[TALENT_COUNT];
  // Text filled with numbers, kept for the run (the tables point into it).
  std::deque<std::string> owned;

  const char* keep(std::string text) {
    owned.push_back(std::move(text));
    return owned.back().c_str();
  }
};

Localised build() {
  Localised L;
  for (const KitInfo& kit : KITS) {
    KitInfo copy = kit;
    copy.title = local(kit.title);
    copy.passiveName = local(kit.passiveName);
    copy.passiveDescription = local(kit.passiveDescription);
    for (int i = 0; i < KIT_SLOT_COUNT; i++) {
      copy.abilities[i] = localAbility(kit.abilities[i]);
    }
    for (int i = 0; i < 11; i++) copy.extra[i] = localAbility(kit.extra[i]);
    L.kits.push_back(copy);
  }
  L.flash = localAbility(FLASH);
  for (int i = 0; i < KIT_SLOT_COUNT; i++) {
    L.demon[i] = localAbility(MORDRYN_DEMON[i]);
    L.crystal[i] = localAbility(FAGAN_CRYSTAL[i]);
    L.horn[i] = localAbility(FAGAN_HORN[i]);
    L.metal[i] = localAbility(FAGAN_METAL[i]);
    L.grab[i] = localAbility(PRESIDENTE_GRAB[i]);
  }
  L.inhale = localAbility(NAMORA_INHALE);
  for (int g = 0; g <= GENUS_COUNT; g++) {
    L.core[g] = localAbility(CORE_ABILITIES[g]);
    for (int t = 0; t < TREE_COUNT; t++) {
      L.infusion[g][t] = localInfusion(INFUSION_TEXT[g][t]);
      for (int k = 0; k < 2; k++) {
        L.graded[g][t][k] = localInfusion(GRADED_TEXT[g][t][k]);
      }
    }
  }
  for (int p = 0; p < PART_COUNT; p++) {
    L.parts[p] = PARTS[p];
    L.parts[p].name = local(PARTS[p].name);
    L.parts[p].description =
        L.keep(partAmount(static_cast<InfusionPart>(p), 1.0f));
  }
  for (int i = 0; i < TALENT_COUNT; i++) {
    L.nodes[i] = SUIT_NODES[i];
    L.nodes[i].name = local(SUIT_NODES[i].name);
    L.nodes[i].description = L.keep(talentText(SUIT_NODES[i]));
  }
  return L;
}

const Localised& localised() {
  static const Localised L = build();  // thread-safe, once
  return L;
}

}  // namespace

const KitInfo* kitInfo(uint32_t characterId) {
  for (const KitInfo& kit : localised().kits) {
    if (kit.characterId == characterId) return &kit;
  }
  return nullptr;
}

const AbilityInfo& flashAbility() { return localised().flash; }

const AbilityInfo* alternateAbility(uint32_t characterId, int slot,
                                    uint8_t resource) {
  if (slot < 0 || slot >= KIT_SLOT_COUNT) return nullptr;
  const Localised& L = localised();
  if (characterId == CharacterId::Mordryn && resource == 255) {
    return &L.demon[slot];
  }
  if (characterId == CharacterId::Namora && resource > 0 && slot == 1) {
    return &L.inhale;
  }
  if (characterId == CharacterId::Fagan) {
    switch (static_cast<FaganRelic>(resource)) {
      case FaganRelic::TimeCrystal:
        return &L.crystal[slot];
      case FaganRelic::Horn:
        return &L.horn[slot];
      case FaganRelic::LivingMetal:
        return &L.metal[slot];
      default:
        return nullptr;
    }
  }
  if (characterId != CharacterId::Presidente || resource < 200) return nullptr;
  return &L.grab[slot];
}

const AbilityInfo& coreAbility(Genus g) {
  int index = static_cast<int>(g);
  assert(index >= 0 && index <= GENUS_COUNT);
  return localised().core[index];
}

const InfusionText& infusionText(Genus g, InfusionTree tree, int grade) {
  int gi = static_cast<int>(g);
  int ti = static_cast<int>(tree);
  assert(gi >= 0 && gi <= GENUS_COUNT && ti >= 0 && ti < TREE_COUNT);
  assert(validGrade(grade));
  if (grade == GRADE_RAW) return localised().infusion[gi][ti];
  return localised().graded[gi][ti][grade - 2];
}

const InfusionPartInfo& partInfo(InfusionPart part) {
  int index = static_cast<int>(part);
  assert(index >= 0 && index < PART_COUNT);
  return localised().parts[index];
}

const SuitNode& suitNode(int index) {
  assert(index >= 0 && index < TALENT_COUNT);
  const SuitNode& node = localised().nodes[index];
  assert(static_cast<int>(node.talent) == index);
  return node;
}

std::vector<std::string> textKeys() {
  std::vector<std::string> keys;
  auto add = [&keys](const char* key) {
    if (key != nullptr && *key != '\0') keys.push_back(key);
  };
  auto ability = [&](const AbilityInfo& a) {
    if (a.name == nullptr) return;
    add(a.name);
    add(a.description);
    add(a.shortName);
  };
  for (const KitInfo& kit : KITS) {
    add(kit.title);
    add(kit.passiveName);
    add(kit.passiveDescription);
    for (const AbilityInfo& a : kit.abilities) ability(a);
    for (const AbilityInfo& a : kit.extra) ability(a);
  }
  for (int spell = 1; spell <= Tuning::VALTHOR_SPELLS; spell++) {
    for (const char* part : {"name", "short", "desc"})
      keys.push_back(valthorSpellKey(spell, part));
  }
  ability(FLASH);
  ability(NAMORA_INHALE);
  for (int i = 0; i < KIT_SLOT_COUNT; i++) {
    ability(MORDRYN_DEMON[i]);
    ability(FAGAN_CRYSTAL[i]);
    ability(FAGAN_HORN[i]);
    ability(FAGAN_METAL[i]);
    ability(PRESIDENTE_GRAB[i]);
  }
  for (int g = 0; g <= GENUS_COUNT; g++) {
    ability(CORE_ABILITIES[g]);
    for (int t = 0; t < TREE_COUNT; t++) {
      add(INFUSION_TEXT[g][t].name);
      add(INFUSION_TEXT[g][t].description);
      for (int k = 0; k < 2; k++) {
        add(GRADED_TEXT[g][t][k].name);
        add(GRADED_TEXT[g][t][k].description);
      }
    }
  }
  for (const InfusionPartInfo& part : PARTS) {
    add(part.name);
    add(part.description);
  }
  for (const SuitNode& node : SUIT_NODES) {
    add(node.name);
    add(node.description);
  }
  for (int k = 0; k < static_cast<int>(EnemyKind::Count); k++) {
    keys.push_back(enemyKey(static_cast<EnemyKind>(k)));
  }
  // Keys named in code in this file.
  for (const char* key : {"genus.none",
                          "genus.venoxarid",
                          "genus.cerebrian",
                          "genus.frigidariant",
                          "genus.magnarok",
                          "archetype.defender",
                          "archetype.striker",
                          "archetype.winger",
                          "archetype.playmaker",
                          "tree.offense",
                          "tree.defense",
                          "tree.mobility",
                          "tree.genealogy",
                          "grade.1",
                          "grade.2",
                          "grade.3",
                          "status.poison",
                          "status.expose",
                          "status.slow",
                          "status.wound",
                          "status.haste",
                          "status.sharpened",
                          "status.fortified",
                          "status.empowered",
                          "crown.listen",
                          "crown.share",
                          "crown.throne",
                          "part.scaled"}) {
    add(key);
  }
  return keys;
}

namespace {
const Config::Wade::Take* wadeTake(uint8_t form) {
  namespace W = Config::Wade;
  switch (form) {
    case WadeForm::Jab:
      return &W::JAB_TAKE;
    case WadeForm::Cross:
      return &W::CROSS_TAKE;
    case WadeForm::LeadHook:
    case WadeForm::RearHook:
      return &W::HOOK_TAKE;
    case WadeForm::BodyJab:
      return &W::BODY_JAB_TAKE;
    case WadeForm::BodyCross:
      return &W::BODY_CROSS_TAKE;
    case WadeForm::LiverShot:
      return &W::LIVER_TAKE;
    case WadeForm::Uppercut:
      return &W::POWER_TAKE;
    default:
      return nullptr;
  }
}
}  // namespace

// The Final Round plays everything twice as fast, wind-ups included.
float wadePunchMs(uint8_t form, bool finalRound) {
  const Config::Wade::Take* take = wadeTake(form);
  if (!take) return 0.0f;
  return take->ms() / (finalRound ? Config::Wade::FINAL_ROUND_SPEED : 1.0f);
}

float wadeContactMs(uint8_t form, bool finalRound) {
  const Config::Wade::Take* take = wadeTake(form);
  if (!take) return 0.0f;
  return take->contactMs() /
         (finalRound ? Config::Wade::FINAL_ROUND_SPEED : 1.0f);
}

float wadeLiverHoldMs(int marks, bool finalRound) {
  namespace W = Config::Wade;
  assert(marks >= 0 && marks <= W::WORN_MAX);
  const float load =
      marks > 0 ? W::LIVER_LOAD_MS + W::LIVER_LOAD_MARK_MS * marks : 0.0f;
  if (!finalRound) return load;
  return std::max(load, Arena::Tuning::HITSTOP_MAX_MS) +
         W::FINAL_LIVER_EXTRA_HOLD_MS;
}

}  // namespace Arena
