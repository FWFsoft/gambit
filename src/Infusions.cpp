#include "Infusions.h"

#include <algorithm>
#include <cmath>
#include <memory>

#include "EffectManager.h"
#include "EnemySystem.h"
#include "HealthLedger.h"
#include "TalentTuning.h"

using Arena::Genus;
using Arena::InfusionPart;
using Arena::InfusionTree;
using Arena::Talent;
namespace TT = Arena::TalentTuning;
using Infusions::STASIS_MS;

// Player::infusionTimer / infusionCounter are indexed [tree][genus], so two
// genera sharing a tree never share state. What each one holds:
//   Offense   Venoxarid/Cerebrian timer: internal cooldown of the splash
//   Defense   Cerebrian timer: Mind Barrier time since hit
//             Magnarok timer: Slow Burn damage still to drain
//   Mobility  Venoxarid timer/counter: Speed Siphon recount / enemy count
//             Frigidariant timer: Glacial Path drop timer
//             Magnarok timer/counter: Burning Rush time left / kills
// Player::talentTimer / talentCounter are indexed by Talent; see each talent.
//
// Refined/Exalted effects (specs/infusion-grades.md) keep their state in
// Player::gradeTimer / gradeCounter [tree][genus]:
//   Offense   Venoxarid timer: Rupture internal cooldown
//             Cerebrian counter: Dominate hits on Player::dominateTarget
//             Frigidariant timer: Glacier, time standing still
//             Magnarok timer: Inferno Heart patch cooldown
//   Defense   Venoxarid timer: Corrosion pulse
//             Cerebrian timer: Backlash cooldown
//             Frigidariant timer: Cryo Sanctuary cooldown
//             Magnarok timer: Heat Sink heat (not a countdown)
//   Mobility  Venoxarid timer: Toxic Wake pulse
//             Cerebrian timer: Phantom contact pulse
//             Frigidariant timer/counter: Avalanche momentum / flags
//               (MOMENTUM_READY, ON_ICE)
//             Magnarok timer: Firewalker recount
//   Genealogy Venoxarid timer: Miasma Heart pulse
//             Magnarok counter: core casts, for Supernova

namespace {

constexpr int OFFENSE = static_cast<int>(InfusionTree::Offense);
constexpr int DEFENSE = static_cast<int>(InfusionTree::Defense);
constexpr int MOBILITY = static_cast<int>(InfusionTree::Mobility);
constexpr int GENEALOGY = static_cast<int>(InfusionTree::Genealogy);

constexpr int VENOXARID = static_cast<int>(Genus::Venoxarid);
constexpr int CEREBRIAN = static_cast<int>(Genus::Cerebrian);
constexpr int FRIGIDARIANT = static_cast<int>(Genus::Frigidariant);
constexpr int MAGNAROK = static_cast<int>(Genus::Magnarok);

constexpr int SHIFT_SLOT = 3;
constexpr int CORE_SLOT = static_cast<int>(Arena::AbilitySlot::Core);

constexpr int BURNING_RUSH_KILLS = 12;
// Refined/Exalted tuning (specs/infusion-grades.md; first guesses).
constexpr int RUPTURE_STACKS = 10;
constexpr int DOMINATE_HITS = 6;
constexpr float GLACIER_STILL_MS = 500.0f;
constexpr int FLASHPOINT_STACKS = 5;
constexpr float AVALANCHE_MOVE_MS = 2000.0f;
constexpr float CRYO_COOLDOWN_MS = 25000.0f;
constexpr float HEAT_SINK_HEAT = 100.0f;
constexpr int SUPERNOVA_EVERY = 3;
constexpr uint8_t INVENTORY_MAX = 99;

int t(Talent talent) { return static_cast<int>(talent); }

float& talentTimer(Player& player, Talent talent) {
  return player.talentTimer[t(talent)];
}
int& talentCounter(Player& player, Talent talent) {
  return player.talentCounter[t(talent)];
}

int level(const Player& player, Genus genus, InfusionTree tree) {
  return player.infusionLevel(genus, tree);
}

// Whether the player has `genus`'s effect of `grade` in `tree`.
bool has(const Player& player, Genus genus, InfusionTree tree, int grade) {
  return player.infusionGrade(genus, tree) >= grade;
}
constexpr int REFINED = Arena::GRADE_REFINED;
constexpr int EXALTED = Arena::GRADE_EXALTED;

// Avalanche flags in gradeCounter[MOBILITY][FRIGIDARIANT].
constexpr int MOMENTUM_READY = 1;
constexpr int ON_ICE = 2;

int poisonStacks(AbilitySystem& sys, const Enemy& enemy) {
  return sys.effects().getEnemyEffects(enemy.id).getStacks(EffectType::Poison);
}

// True if `player` stands in one of their own zones of this theme/variant.
bool inOwnZone(AbilitySystem& sys, const Player& player, VfxTheme theme,
               uint8_t variant) {
  for (const AbilitySystem::Zone& zone : sys.allZones()) {
    if (zone.ownerId != player.id || zone.theme != theme ||
        zone.variant != variant || zone.fromEnemy) {
      continue;
    }
    if (std::hypot(zone.x - player.x, zone.y - player.y) <= zone.radius) {
      return true;
    }
  }
  return false;
}

// Recompute the derived counts after the suit changes.
void recount(Player& player) {
  for (auto& row : player.genusInTree) {
    for (uint8_t& count : row) count = 0;
  }
  for (auto& row : player.genusGradeInTree) {
    for (uint8_t& grade : row) grade = 0;
  }
  for (uint8_t& count : player.partsSlotted) count = 0;
  for (uint8_t& count : player.crownCount) count = 0;
  for (uint8_t& grade : player.crownGrade) grade = 0;
  auto countCrown = [&player](Genus genus, InfusionPart part, uint8_t grade) {
    if (part != InfusionPart::Crown) return;
    int g = static_cast<int>(genus);
    player.crownCount[g]++;
    player.crownGrade[g] = std::max(player.crownGrade[g], grade);
  };
  if (player.coreGenus != Genus::None) {
    player.partsSlotted[static_cast<int>(player.corePart)] +=
        Arena::gradeRawCount(player.coreGrade);
    countCrown(player.coreGenus, player.corePart, player.coreGrade);
  }
  for (int i = 0; i < Arena::suitNodeCount(); i++) {
    Genus genus = player.nodeGenus[i];
    if (genus == Genus::None) continue;
    int tree = static_cast<int>(Arena::suitNode(i).tree);
    int g = static_cast<int>(genus);
    player.genusInTree[tree][g]++;
    player.genusGradeInTree[tree][g] =
        std::max(player.genusGradeInTree[tree][g], player.nodeGrade[i]);
    player.partsSlotted[static_cast<int>(player.nodePart[i])] +=
        Arena::gradeRawCount(player.nodeGrade[i]);
    countCrown(genus, player.nodePart[i], player.nodeGrade[i]);
  }
  Arena::SuitSlots suit = player.suitSlots();
  for (int t = 0; t < Arena::TREE_COUNT; t++) {
    player.treeAttunement[t] =
        Arena::treeAttunement(suit, static_cast<InfusionTree>(t));
  }
  player.ascendedGenus = Arena::ascendedGenus(suit);
}

// The pack count for one item, or nullptr if the item is out of range.
uint8_t* packCount(Player& player, Genus genus, InfusionPart part, int grade) {
  int g = static_cast<int>(genus);
  int p = static_cast<int>(part);
  if (g < 1 || g > Arena::GENUS_COUNT || p < 0 || p >= Arena::PART_COUNT ||
      !Arena::validGrade(grade)) {
    return nullptr;
  }
  return &player.infusionInventory[g - 1][p][grade - 1];
}

// Sum of one part stat over every slotted item, scaled by archetype.
float partTotal(const Player& player, float Arena::InfusionPartInfo::*stat) {
  float total = 0.0f;
  for (int p = 0; p < Arena::PART_COUNT; p++) {
    InfusionPart part = static_cast<InfusionPart>(p);
    total += player.partsSlotted[p] * (Arena::partInfo(part).*stat) *
             Arena::partMultiplier(part, player.characterId);
  }
  return total;
}

int slottedOfGenus(const Player& player, Genus genus) {
  int count = player.coreGenus == genus ? 1 : 0;
  for (int i = 0; i < Arena::suitNodeCount(); i++) {
    if (player.nodeGenus[i] == genus) count++;
  }
  return count;
}

int distinctGenera(const Player& player) {
  bool seen[Arena::GENUS_COUNT + 1] = {};
  seen[static_cast<int>(player.coreGenus)] = true;
  for (int i = 0; i < Arena::suitNodeCount(); i++) {
    seen[static_cast<int>(player.nodeGenus[i])] = true;
  }
  int count = 0;
  for (int g = 1; g <= Arena::GENUS_COUNT; g++) count += seen[g] ? 1 : 0;
  return count;
}

// Distinct buffs on the player (Hybrid Vigor's rework counts them).
int distinctBuffs(AbilitySystem& sys, const Player& player) {
  int count = 0;
  for (const EffectInstance& e :
       sys.effects().getPlayerEffects(player.id).effects) {
    if (EffectRegistry::getCategory(e.type) == EffectCategory::Buff) count++;
  }
  return count;
}
using TT::HYBRID_VIGOR_MAX_BUFFS;

// Hybrid Vigor's count: genera in the suit plus buffs on you (up to
// HYBRID_VIGOR_MAX_BUFFS), at most the limit in force (--hv-max in ArenaSim).
int hybridVigorMaxCount = TT::HYBRID_VIGOR_MAX_COUNT;
int hybridVigorCount(AbilitySystem& sys, const Player& player) {
  return std::min(hybridVigorMaxCount,
                  distinctGenera(player) +
                      std::min(HYBRID_VIGOR_MAX_BUFFS, distinctBuffs(sys, player)));
}

// Hold `type` at `stacks` or more for `durationMs`: tops it up without
// stacking past it, and refreshes it (a pulse every tick must not climb).
void holdAtLeast(AbilitySystem& sys, Player& player, EffectType type,
                 int stacks, uint32_t sourceId, float durationMs) {
  ActiveEffects& fx = sys.effects().mutableEffects(player.id, false);
  int held = fx.getStacks(type);
  if (held < stacks) {
    sys.applyToPlayer(player, type, stacks - held, sourceId, durationMs);
    return;
  }
  if (EffectInstance* e = fx.findEffect(type)) {
    e->remainingDuration = std::max(e->remainingDuration, durationMs);
  }
}

// Every effect type on a player with its stacks (Lifeblood's before and
// after).
std::vector<std::pair<EffectType, int>> effectStacks(AbilitySystem& sys,
                                                     uint32_t playerId) {
  std::vector<std::pair<EffectType, int>> out;
  for (const EffectInstance& e :
       sys.effects().getPlayerEffects(playerId).effects) {
    out.emplace_back(e.type, static_cast<int>(e.stacks));
  }
  return out;
}

// Effect types gained, lost or restacked between two snapshots.
int changedEffects(const std::vector<std::pair<EffectType, int>>& was,
                   const std::vector<std::pair<EffectType, int>>& now) {
  auto stacksIn = [](const std::vector<std::pair<EffectType, int>>& list,
                     EffectType type) {
    for (const auto& [t, n] : list) {
      if (t == type) return n;
    }
    return 0;
  };
  int changed = 0;
  for (const auto& [type, n] : was) {
    if (stacksIn(now, type) != n) changed++;
  }
  for (const auto& [type, n] : now) {
    if (stacksIn(was, type) == 0 && n > 0) changed++;
  }
  return changed;
}

bool hasAffliction(const ActiveEffects& fx) {
  for (EffectType type :
       {EffectType::Poison, EffectType::Wound, EffectType::Slow,
        EffectType::Snared, EffectType::Stunned, EffectType::Confused}) {
    if (fx.hasEffect(type)) return true;
  }
  return false;
}

void spawnMoltenPatch(AbilitySystem& sys, uint32_t ownerId, float x, float y,
                      float radius, float lifeMs, float damagePerTick) {
  AbilitySystem::Zone patch;
  patch.ownerId = ownerId;
  patch.x = x;
  patch.y = y;
  patch.radius = radius;
  patch.lifeMs = lifeMs;
  patch.tickMs = 500.0f;
  patch.theme = VfxTheme::Fire;
  patch.variant = 1;
  AbilitySystem* s = &sys;
  patch.onEnemyTick = [s, ownerId, damagePerTick](AbilitySystem::Zone&,
                                                  Enemy& enemy) {
    s->damageEnemy(ownerId, enemy, damagePerTick,
                   DamageFlag::Dot | DamageFlag::Proc);
  };
  sys.spawnZone(patch);
}

// Slow -> Snare -> Stun escalation shared by Icy Strikes and Arctic Aura.
void frostEscalate(AbilitySystem& sys, Player& player, Enemy& enemy, int lvl) {
  const ActiveEffects& fx = sys.effects().getEnemyEffects(enemy.id);
  float scale = 1.0f + 0.25f * (lvl - 1);
  if (fx.hasEffect(EffectType::Snared)) {
    sys.applyToEnemy(enemy, EffectType::Stunned, 1, player.id, 800.0f * scale);
    sys.effects().removeEffect(enemy.id, true, EffectType::Snared);
  } else if (fx.hasEffect(EffectType::Slow)) {
    sys.applyToEnemy(enemy, EffectType::Snared, 1, player.id, 1200.0f * scale);
  } else {
    sys.applyToEnemy(enemy, EffectType::Slow, 1, player.id);
  }
}

// Living allies (not `self`) within `radius` of `self`.
template <typename Fn>
void forAllies(AbilitySystem& sys, const Player& self, float radius, Fn fn) {
  uint32_t selfId = self.id;
  sys.playersInCircle(self.x, self.y, radius, [&](Player& other) {
    if (other.id == selfId || other.isDead() || other.trainingDummy) return;
    fn(other);
  });
}

// ---- the verb cores (specs/infusion-builds.md, Part 0; issue #112) --------

constexpr float MIND_ECHO_DELAY_MS = 1500.0f;
constexpr float MIND_ECHO_POTENCY = 0.4f;
constexpr float OVERMIND_MS = 4000.0f;
constexpr float OVERMIND_SHARE = 0.3f;
constexpr float OVERMIND_REACH = 600.0f;
constexpr int OVERMIND_MAX_LINKED = 8;
constexpr float CARRIER_REACH = 300.0f;
constexpr float BRITTLE_MS = 3000.0f;

std::vector<uint32_t> enemiesInArea(AbilitySystem& sys, float x, float y,
                                    float radius) {
  std::vector<uint32_t> ids;
  sys.enemiesInCircle(x, y, radius,
                      [&](Enemy& enemy) { ids.push_back(enemy.id); });
  return ids;
}

// Living crew in the area, the caster included.
std::vector<uint32_t> alliesInArea(AbilitySystem& sys, float x, float y,
                                   float radius) {
  std::vector<uint32_t> ids;
  sys.playersInCircle(x, y, radius, [&](Player& player) {
    if (!player.isDead()) ids.push_back(player.id);
  });
  return ids;
}

int debuffStacks(const ActiveEffects& fx) {
  int total = 0;
  for (const EffectInstance& e : fx.effects) {
    if (EffectRegistry::getCategory(e.type) == EffectCategory::Debuff) {
      total += e.stacks;
    }
  }
  return total;
}

// A debuff that can be copied to another enemy (a grapple belongs to its
// holder).
bool copyable(EffectType type) {
  return EffectRegistry::getCategory(type) == EffectCategory::Debuff &&
         type != EffectType::Grappled;
}

// Outbreak (Venoxarid, Contaminate): the enemy carrying the most debuff
// stacks is the source; every other enemy in the area gets its pile.
void outbreak(AbilitySystem& sys, const std::vector<uint32_t>& ids,
              float potency) {
  uint32_t sourceId = 0;
  int most = 0;
  for (uint32_t id : ids) {
    int stacks = debuffStacks(sys.effects().getEnemyEffects(id));
    if (stacks > most) {
      most = stacks;
      sourceId = id;
    }
  }
  Enemy* source = sys.findEnemy(sourceId);
  if (!source) return;
  std::vector<EffectInstance> pile;
  for (const EffectInstance& e :
       sys.effects().getEnemyEffects(sourceId).effects) {
    if (copyable(e.type)) pile.push_back(e);
  }
  float fromX = source->x, fromY = source->y;
  for (uint32_t id : ids) {
    if (id == sourceId) continue;
    for (const EffectInstance& e : pile) {
      Enemy* other = sys.findEnemy(id);
      if (!other) break;
      int before = sys.effects().getEnemyEffects(id).getStacks(e.type);
      int give = std::max(1, static_cast<int>(e.stacks * potency));
      float durationMs =
          e.remainingDuration > 0.0f ? e.remainingDuration : -1.0f;
      sys.applyToEnemy(*other, e.type, give, e.sourceId, durationMs);
      other = sys.findEnemy(id);
      if (!other) break;
      int after = sys.effects().getEnemyEffects(id).getStacks(e.type);
      if (after > before) {
        sys.fxEffectVerb(EffectVerb::Spread, e.type, id, true, other->x,
                         other->y, static_cast<float>(before),
                         static_cast<float>(after), sourceId, fromX, fromY);
      }
    }
  }
}

// Cauterize (Magnarok, Detonate).
void cauterize(AbilitySystem& sys, Player& self,
               const std::vector<uint32_t>& enemyIds,
               const std::vector<uint32_t>& allyIds, float potency) {
  uint32_t selfId = self.id;
  struct Blast {
    float x, y, radius, damage;
  };
  std::vector<Blast> blasts;
  for (uint32_t id : enemyIds) {
    Enemy* enemy = sys.findEnemy(id);
    if (!enemy) continue;
    ActiveEffects& fx = sys.effects().mutableEffects(id, true);
    int stacks = 0;
    float remainingMs = 0.0f;
    for (EffectType dot : {EffectType::Wound, EffectType::Poison}) {
      if (const EffectInstance* e = fx.findEffect(dot)) {
        stacks += e->stacks;
        remainingMs = std::max(remainingMs, e->remainingDuration);
      }
    }
    if (stacks == 0) continue;
    // More stacks and more time left make a bigger blast.
    float remaining = std::max(1.0f, remainingMs / 1000.0f);
    float damage = stacks * 5.0f * std::min(remaining, 6.0f) * 0.6f;
    blasts.push_back({enemy->x, enemy->y, 55.0f + std::min(stacks, 30) * 9.0f,
                      std::max(12.0f, damage) * potency});
    fx.removeEffect(EffectType::Wound);
    fx.removeEffect(EffectType::Poison);
  }
  float mendPerStack = EffectRegistry::get(EffectType::Mend).baseIntensity;
  for (uint32_t id : allyIds) {
    Player* ally = sys.findPlayer(id);
    if (!ally) continue;
    ActiveEffects& fx = sys.effects().mutableEffects(id, false);
    const EffectInstance* mend = fx.findEffect(EffectType::Mend);
    if (!mend) continue;
    // Every tick still to come, now: Mend ticks each whole second
    // (EffectManager::tickWoundMend), and one with no end ticks once more.
    float ticks =
        mend->remainingDuration < 0.0f
            ? 1.0f
            : std::floor((mend->remainingDuration + mend->lastTickTime) /
                         1000.0f);
    float heal = mend->stacks * mendPerStack * ticks * potency;
    fx.removeEffect(EffectType::Mend);
    sys.fxBurst(ally->x, ally->y, 50.0f, VfxTheme::Fire);
    sys.healPlayer(selfId, *ally, heal);
  }
  for (const Blast& blast : blasts) {
    sys.fxBurst(blast.x, blast.y, blast.radius, VfxTheme::Fire);
    sys.enemiesInCircle(blast.x, blast.y, blast.radius, [&](Enemy& enemy) {
      sys.damageEnemy(selfId, enemy, blast.damage,
                      DamageFlag::Core | DamageFlag::Explosion);
    });
  }
}

// The verb itself. potency 1 is the cast; Mind Echo repeats it at 40% as
// an echo: no starter stacks, and (proc depth 1) no Genealogy.
void coreVerb(AbilitySystem& sys, uint32_t selfId, Genus genus, float x,
              float y, float radius, float potency, bool echo) {
  Player* self = sys.findPlayer(selfId);
  if (!self) return;
  std::vector<uint32_t> enemyIds = enemiesInArea(sys, x, y, radius);
  std::vector<uint32_t> allyIds = alliesInArea(sys, x, y, radius);
  auto each = [&](EffectType type, int stacks, float durationMs = -1.0f) {
    for (uint32_t id : enemyIds) {
      if (Enemy* enemy = sys.findEnemy(id)) {
        sys.applyToEnemy(*enemy, type, stacks, selfId, durationMs);
      }
    }
  };
  switch (genus) {
    case Genus::Venoxarid:
      // So it works alone: 2 Poison first.
      if (!echo) each(EffectType::Poison, 2);
      outbreak(sys, enemyIds, potency);
      break;
    case Genus::Cerebrian:
      if (!echo) each(EffectType::Expose, 2);
      for (uint32_t id : enemyIds) sys.corruptBuffs(selfId, id, true);
      for (uint32_t id : allyIds) sys.purifyDebuffs(selfId, id, false);
      break;
    case Genus::Frigidariant: {
      if (!echo) each(EffectType::Slow, 2);
      float ms = STASIS_MS * potency;
      // Doomed and Anchored override their duration: a shorter echo must
      // not cut short the Stasis already running.
      auto lasting = [&](uint32_t id, bool isEnemy, EffectType mark) {
        const EffectInstance* held =
            sys.effects().mutableEffects(id, isEnemy).findEffect(mark);
        return std::max(ms, held ? held->remainingDuration : 0.0f);
      };
      for (uint32_t id : enemyIds) {
        Enemy* enemy = sys.findEnemy(id);
        if (!enemy) continue;
        sys.applyToEnemy(*enemy, EffectType::Doomed, 1, selfId,
                         lasting(id, true, EffectType::Doomed));
        if (!sys.findEnemy(id)) continue;
        ActiveEffects& fx = sys.effects().mutableEffects(id, true);
        fx.stasisMs = std::max(fx.stasisMs, ms);
        fx.stasisCategory = EffectCategory::Debuff;
      }
      for (uint32_t id : allyIds) {
        Player* ally = sys.findPlayer(id);
        if (!ally) continue;
        sys.applyToPlayer(*ally, EffectType::Anchored, 1, selfId,
                          lasting(id, false, EffectType::Anchored));
        ActiveEffects& fx = sys.effects().mutableEffects(id, false);
        fx.stasisMs = std::max(fx.stasisMs, ms);
        fx.stasisCategory = EffectCategory::Buff;
      }
      break;
    }
    case Genus::Magnarok:
      cauterize(sys, *self, enemyIds, allyIds, potency);
      break;
    default:
      break;
  }
}

VfxTheme genusTheme(Genus genus) {
  switch (genus) {
    case Genus::Venoxarid:
      return VfxTheme::Poison;
    case Genus::Cerebrian:
      return VfxTheme::Psychic;
    case Genus::Frigidariant:
      return VfxTheme::Ice;
    default:
      return VfxTheme::Fire;
  }
}

// Stoke (Magnarok Refined Genealogy).
void stoke(AbilitySystem& sys, float x, float y, float radius) {
  for (uint32_t id : enemiesInArea(sys, x, y, radius)) {
    sys.amplifyEffect(id, true, EffectType::Wound, 2.0f);
    sys.amplifyEffect(id, true, EffectType::Poison, 2.0f);
  }
  for (uint32_t id : alliesInArea(sys, x, y, radius)) {
    sys.amplifyEffect(id, false, EffectType::Mend, 2.0f);
  }
}

// Carrier (Venoxarid Refined Genealogy).
void carrier(AbilitySystem& sys, const std::vector<uint32_t>& ids, float x,
             float y, float radius) {
  for (uint32_t id : ids) {
    Enemy* from = sys.findEnemy(id);
    if (!from) continue;
    const EffectInstance* heaviest = nullptr;
    for (const EffectInstance& e : sys.effects().getEnemyEffects(id).effects) {
      if (copyable(e.type) && (!heaviest || e.stacks > heaviest->stacks)) {
        heaviest = &e;
      }
    }
    if (!heaviest) continue;
    EffectInstance pass = *heaviest;
    float fromX = from->x, fromY = from->y;
    uint32_t nearest = 0;
    float best = CARRIER_REACH;
    sys.enemiesInCircle(fromX, fromY, CARRIER_REACH, [&](Enemy& other) {
      if (std::hypot(other.x - x, other.y - y) <= radius) return;  // inside
      float d = std::hypot(other.x - fromX, other.y - fromY);
      if (d < best) {
        best = d;
        nearest = other.id;
      }
    });
    Enemy* to = sys.findEnemy(nearest);
    if (!to) continue;
    int before = sys.effects().getEnemyEffects(nearest).getStacks(pass.type);
    sys.applyToEnemy(
        *to, pass.type, pass.stacks, pass.sourceId,
        pass.remainingDuration > 0.0f ? pass.remainingDuration : -1.0f);
    if (Enemy* still = sys.findEnemy(nearest)) {
      int after = sys.effects().getEnemyEffects(nearest).getStacks(pass.type);
      sys.fxEffectVerb(EffectVerb::Spread, pass.type, nearest, true, still->x,
                       still->y, static_cast<float>(before),
                       static_cast<float>(after), id, fromX, fromY);
    }
  }
}

// The Genealogy column (spec, "Genus effects"): it modifies the core
// through the shared "act on an area" shape, so it works on every core.
void genealogyAfterCore(AbilitySystem& sys, Player& self, float x, float y,
                        float radius, const std::vector<uint32_t>& ids,
                        bool repeat) {
  uint32_t selfId = self.id;
  auto each = [&](auto fn) {
    for (uint32_t id : ids) {
      if (Enemy* enemy = sys.findEnemy(id)) fn(*enemy);
    }
  };
  int venom = level(self, Genus::Venoxarid, InfusionTree::Genealogy);
  if (venom > 0) {
    // Venom Infusion
    each([&](Enemy& e) {
      sys.applyToEnemy(e, EffectType::Poison, 1 + venom, selfId);
    });
  }
  if (has(self, Genus::Venoxarid, InfusionTree::Genealogy, REFINED)) {
    carrier(sys, ids, x, y, radius);
  }
  int psychic = level(self, Genus::Cerebrian, InfusionTree::Genealogy);
  if (psychic > 0) {
    // Mass Confusion
    each([&](Enemy& e) {
      sys.applyToEnemy(e, EffectType::Confused, 1, selfId,
                       250.0f + 250.0f * psychic);
    });
  }
  if (has(self, Genus::Cerebrian, InfusionTree::Genealogy, EXALTED) &&
      ids.size() > 1) {
    // Overmind: one link group per cast, unique across casters (CPU
    // player ids start at 0x40000000, so ids cannot be packed into it).
    if (++sys.overmindGroup == 0) sys.overmindGroup = 1;
    uint32_t group = sys.overmindGroup;
    float until = sys.nowMs() + OVERMIND_MS;
    each([&](Enemy& e) {
      e.overmindGroup = group;
      e.overmindUntilMs = until;
    });
  }
  int frost = level(self, Genus::Frigidariant, InfusionTree::Genealogy);
  int affected = 0;
  each([&](Enemy&) { affected++; });
  if (frost > 0 && affected > 0) {
    // Unbreakable
    sys.grantShield(self, 5.0f * frost * affected, 4000.0f);
  }
  if (has(self, Genus::Frigidariant, InfusionTree::Genealogy, REFINED)) {
    // Brittle
    each([&](Enemy& e) {
      sys.applyToEnemy(e, EffectType::Vulnerable, 1, selfId, BRITTLE_MS);
    });
  }
  if (has(self, Genus::Frigidariant, InfusionTree::Genealogy, EXALTED)) {
    // Diamond Heart
    each([&](Enemy& e) {
      sys.applyToEnemy(e, EffectType::Stunned, 1, selfId, 1200.0f);
    });
  }
  int molten = level(self, Genus::Magnarok, InfusionTree::Genealogy);
  if (molten > 0) {
    // Cataclysm
    spawnMoltenPatch(sys, selfId, x, y, radius * 0.8f, 3000.0f, 4.0f * molten);
  }
  // Mind Echo. One per cast: a repeat (Nyx's swarm) does not echo again.
  if (!repeat &&
      has(self, Genus::Cerebrian, InfusionTree::Genealogy, REFINED)) {
    AbilitySystem* s = &sys;
    Genus genus = self.coreGenus;
    sys.schedule(MIND_ECHO_DELAY_MS, [s, selfId, genus, x, y, radius]() {
      const Player* caster = s->findPlayer(selfId);
      if (!caster || caster->isDead()) return;
      s->fxRing(x, y, radius, VfxTheme::Psychic);
      coreVerb(*s, selfId, genus, x, y, radius, MIND_ECHO_POTENCY, true);
    });
  }
}

// Lockdown (Playmaker Genealogy signature): crowd control on the enemies
// the core affected lasts longer, and is Doomed so nothing cleanses it.
void lockdown(AbilitySystem& sys, uint32_t selfId,
              const std::vector<uint32_t>& ids) {
  for (uint32_t id : ids) {
    if (!sys.findEnemy(id)) continue;
    ActiveEffects& fx = sys.effects().mutableEffects(id, true);
    float longest = 0.0f;
    for (EffectInstance& e : fx.effects) {
      if (e.type != EffectType::Stunned && e.type != EffectType::Snared &&
          e.type != EffectType::Slow && e.type != EffectType::Confused &&
          e.type != EffectType::Silenced) {
        continue;
      }
      if (e.remainingDuration <= 0.0f) continue;
      e.remainingDuration *= Infusions::LOCKDOWN_EXTEND;
      longest = std::max(longest, e.remainingDuration);
    }
    if (longest <= 0.0f) continue;
    if (Enemy* enemy = sys.findEnemy(id)) {
      const EffectInstance* doom = fx.findEffect(EffectType::Doomed);
      if (!doom || doom->remainingDuration < longest) {
        sys.applyToEnemy(*enemy, EffectType::Doomed, 1, selfId, longest);
      }
    }
  }
}

void offenseOnHit(AbilitySystem& sys, Player& player, Enemy& enemy) {
  uint32_t playerId = player.id;
  uint32_t enemyId = enemy.id;
  float ex = enemy.x, ey = enemy.y;

  // Rupture: a heavily poisoned target pops before more venom goes on.
  float& rupture = player.gradeTimer[OFFENSE][VENOXARID];
  if (has(player, Genus::Venoxarid, InfusionTree::Offense, REFINED) &&
      rupture <= 0.0f) {
    int stacks = poisonStacks(sys, enemy);
    if (stacks >= RUPTURE_STACKS) {
      rupture = 300.0f;
      sys.effects().removeEffect(enemyId, true, EffectType::Poison);
      sys.fxBurst(ex, ey, 90.0f, VfxTheme::Poison);
      sys.enemiesInCircle(ex, ey, 90.0f, [&](Enemy& other) {
        if (other.id != enemyId) {
          sys.applyToEnemy(other, EffectType::Poison, stacks / 2, playerId);
        }
      });
      if (Enemy* still = sys.findEnemy(enemyId)) {
        sys.damageEnemy(playerId, *still, 6.0f * stacks,
                        DamageFlag::Proc | DamageFlag::Explosion);
      }
      if (!sys.findEnemy(enemyId)) return;
    }
  }

  // Dominate: every 6th hit on one enemy turns it.
  if (has(player, Genus::Cerebrian, InfusionTree::Offense, REFINED)) {
    int& hits = player.gradeCounter[OFFENSE][CEREBRIAN];
    if (player.dominateTarget != enemyId) {
      player.dominateTarget = enemyId;
      hits = 0;
    }
    if (++hits >= DOMINATE_HITS) {
      hits = 0;
      if (Enemy* still = sys.findEnemy(enemyId)) {
        sys.fxRing(still->x, still->y, 45.0f, VfxTheme::Psychic);
        sys.applyToEnemy(*still, EffectType::Confused, 1, playerId, 2000.0f);
      }
    }
  }

  int venom = level(player, Genus::Venoxarid, InfusionTree::Offense);
  if (venom > 0) {
    // Toxic Blade: venom splashes to nearby enemies.
    sys.applyToEnemy(enemy, EffectType::Poison, venom, playerId);
    float& icd = player.infusionTimer[OFFENSE][VENOXARID];
    if (icd <= 0.0f) {
      icd = 200.0f;
      sys.enemiesInCircle(ex, ey, 75.0f, [&](Enemy& other) {
        if (other.id != enemyId) {
          sys.applyToEnemy(other, EffectType::Poison, 1, playerId);
        }
      });
    }
  }
  int psychic = level(player, Genus::Cerebrian, InfusionTree::Offense);
  float& shockwave = player.infusionTimer[OFFENSE][CEREBRIAN];
  if (psychic > 0 && shockwave <= 0.0f) {
    // Psychic Shockwave: small burst around the target.
    shockwave = 180.0f;
    sys.fxRing(ex, ey, 80.0f, VfxTheme::Psychic);
    sys.enemiesInCircle(ex, ey, 80.0f, [&](Enemy& other) {
      sys.damageEnemy(playerId, other, 6.0f * psychic, DamageFlag::Proc);
    });
  }
  int frost = level(player, Genus::Frigidariant, InfusionTree::Offense);
  if (frost > 0) {
    Enemy* still = sys.findEnemy(enemyId);
    bool frozen = still && sys.effects().getEnemyEffects(enemyId).hasEffect(
                               EffectType::Stunned);
    if (still && frozen &&
        has(player, Genus::Frigidariant, InfusionTree::Offense, REFINED)) {
      // Splinter: the freeze shatters outward.
      float burst = std::min(60.0f, still->maxHealth * 0.12f);
      float sx = still->x, sy = still->y;
      sys.effects().removeEffect(enemyId, true, EffectType::Stunned);
      sys.fxBurst(sx, sy, 80.0f, VfxTheme::Ice);
      sys.enemiesInCircle(sx, sy, 80.0f, [&](Enemy& other) {
        sys.damageEnemy(playerId, other, burst,
                        DamageFlag::Proc | DamageFlag::Explosion);
      });
    } else if (still &&
               has(player, Genus::Frigidariant, InfusionTree::Offense,
                   EXALTED) &&
               player.gradeTimer[OFFENSE][FRIGIDARIANT] >= GLACIER_STILL_MS) {
      // Glacier: planted, every hit freezes outright.
      sys.applyToEnemy(*still, EffectType::Stunned, 1, playerId,
                       800.0f * (1.0f + 0.25f * (frost - 1)));
    } else if (still) {
      // Icy Strikes
      frostEscalate(sys, player, *still, frost);
    }
  }
  int molten = level(player, Genus::Magnarok, InfusionTree::Offense);
  if (molten > 0) {
    // Eruptive Strikes: ignite. Burn time grows with each infusion.
    if (Enemy* still = sys.findEnemy(enemyId)) {
      sys.applyToEnemy(*still, EffectType::Wound, 1, playerId,
                       4000.0f + 2000.0f * molten);
      sys.damageEnemy(playerId, *still, 3.0f * molten, DamageFlag::Proc);
    }
    Enemy* still = sys.findEnemy(enemyId);
    const EffectInstance* burn =
        still ? sys.effects().getEnemyEffects(enemyId).findEffect(
                    EffectType::Wound)
              : nullptr;
    if (burn && burn->stacks >= FLASHPOINT_STACKS &&
        has(player, Genus::Magnarok, InfusionTree::Offense, REFINED)) {
      // Flashpoint: the burn goes up all at once.
      float blast = std::min(
          150.0f, burn->remainingDuration / 1000.0f * burn->stacks * 2.0f);
      float bx = still->x, by = still->y;
      sys.effects().removeEffect(enemyId, true, EffectType::Wound);
      sys.fxBurst(bx, by, 70.0f, VfxTheme::Fire);
      sys.enemiesInCircle(bx, by, 70.0f, [&](Enemy& other) {
        sys.damageEnemy(playerId, other, blast,
                        DamageFlag::Proc | DamageFlag::Explosion);
      });
    }
    float& inferno = player.gradeTimer[OFFENSE][MAGNAROK];
    if (has(player, Genus::Magnarok, InfusionTree::Offense, EXALTED) &&
        inferno <= 0.0f) {
      // Inferno Heart: hits leave molten ground.
      if (Enemy* target = sys.findEnemy(enemyId)) {
        inferno = 500.0f;
        spawnMoltenPatch(sys, playerId, target->x, target->y, 55.0f, 3000.0f,
                         4.0f);
      }
    }
  }
}

// Swarm Rider: enough poisoned enemies around (counted by Speed Siphon).
bool swarmRiding(const Player& player) {
  return has(player, Genus::Venoxarid, InfusionTree::Mobility, EXALTED) &&
         player.infusionCounter[MOBILITY][VENOXARID] >= 5;
}

// ---- Crown (G4, #125) -------------------------------------------------------
// A Crown listens: when an enemy within Arena::CROWN_RADIUS gets its genus
// status from anyone, the wearer gains the genus buff, one stack per Crown
// of that genus (up to CROWN_STACKS_PER_FIRE), at most once per
// CROWN_GATE_MS. The buff's own cap is the limit (5; Sharpened 1). Crowns
// only grant buffs to players, and only enemy statuses reach here, so they
// cannot loop (proc depth 1).
void crownListen(AbilitySystem& sys, const Enemy& enemy, EffectType type,
                 uint32_t sourceId) {
  struct Fire {
    uint32_t wearerId;
    Genus genus;
  };
  std::vector<Fire> fires;
  sys.playersInCircle(enemy.x, enemy.y, Arena::CROWN_RADIUS,
                      [&](Player& wearer) {
                        if (wearer.isDead()) return;
                        for (int g = 1; g <= Arena::GENUS_COUNT; g++) {
                          Genus genus = static_cast<Genus>(g);
                          if (wearer.crownCount[g] == 0 ||
                              wearer.crownGateMs[g] > 0.0f ||
                              Arena::crownStatus(genus) != type) {
                            continue;
                          }
                          fires.push_back({wearer.id, genus});
                        }
                      });
  for (const Fire& fire : fires) {
    Player* wearer = sys.findPlayer(fire.wearerId);
    assert(wearer != nullptr);
    int g = static_cast<int>(fire.genus);
    wearer->crownGateMs[g] = Arena::CROWN_GATE_MS;
    EffectType buff = Arena::crownBuff(fire.genus);
    int stacks = std::min<int>(wearer->crownCount[g],
                               Arena::CROWN_STACKS_PER_FIRE);
    sys.applyToPlayer(*wearer, buff, stacks, wearer->id, -1.0f);
    // Share (Refined): the ally who applied the status gets the buff too.
    if (wearer->crownGrade[g] >= REFINED && sourceId != wearer->id) {
      Player* applier = sys.findPlayer(sourceId);
      if (applier && !applier->isDead()) {
        sys.applyToPlayer(*applier, buff, 1, wearer->id, -1.0f);
      }
    }
  }
}

// Throne (Exalted): every CROWN_THRONE_PULSE_MS, allies within
// CROWN_THRONE_RADIUS are raised to the wearer's stacks of each Exalted
// Crown's buff.
void crownThrone(AbilitySystem& sys, Player& wearer, float dtMs) {
  bool throne = false;
  for (int g = 1; g <= Arena::GENUS_COUNT; g++) {
    if (wearer.crownCount[g] > 0 && wearer.crownGrade[g] >= EXALTED) {
      throne = true;
    }
  }
  if (!throne || wearer.isDead()) {
    wearer.crownPulseMs = 0.0f;
    return;
  }
  wearer.crownPulseMs += dtMs;
  if (wearer.crownPulseMs < Arena::CROWN_THRONE_PULSE_MS) return;
  wearer.crownPulseMs -= Arena::CROWN_THRONE_PULSE_MS;
  std::vector<uint32_t> allies;
  uint32_t wearerId = wearer.id;
  sys.playersInCircle(wearer.x, wearer.y, Arena::CROWN_THRONE_RADIUS,
                      [&](Player& other) {
                        if (other.id != wearerId && !other.isDead()) {
                          allies.push_back(other.id);
                        }
                      });
  for (int g = 1; g <= Arena::GENUS_COUNT; g++) {
    if (wearer.crownCount[g] == 0 || wearer.crownGrade[g] < EXALTED) continue;
    EffectType buff = Arena::crownBuff(static_cast<Genus>(g));
    int mine = sys.effects().getPlayerEffects(wearerId).getStacks(buff);
    if (mine == 0) continue;
    for (uint32_t id : allies) {
      Player* ally = sys.findPlayer(id);
      if (!ally) continue;
      int theirs = sys.effects().getPlayerEffects(id).getStacks(buff);
      if (theirs < mine) {
        sys.applyToPlayer(*ally, buff, mine - theirs, wearerId, -1.0f);
      }
    }
  }
}

}  // namespace

namespace Infusions {

void setHybridVigorMaxCount(int count) {
  assert(count >= 1);
  hybridVigorMaxCount = count;
}

// ---------------------------------------------------------------------------
// Loadout
// ---------------------------------------------------------------------------

bool addToInventory(Player& player, Genus genus, InfusionPart part, int grade) {
  uint8_t* count = packCount(player, genus, part, grade);
  if (!count || *count >= INVENTORY_MAX) return false;
  (*count)++;
  return true;
}

bool combineInfusions(Player& player, Genus genus, int grade,
                      InfusionPart targetPart, InfusionPart otherPart) {
  if (!Arena::canCombine(player.ascendedGenus, genus, grade)) return false;
  uint8_t* target = packCount(player, genus, targetPart, grade);
  uint8_t* other = packCount(player, genus, otherPart, grade);
  if (!target || !other) return false;
  // Two items: both counts are the same slot when the parts match.
  int needed = target == other ? 2 : 1;
  if (*target < needed || *other < 1) return false;
  uint8_t* result = packCount(player, genus, targetPart, grade + 1);
  assert(result != nullptr);
  if (*result >= INVENTORY_MAX) return false;
  (*target)--;
  (*other)--;
  (*result)++;
  return true;
}

bool slotInfusion(Player& player, Genus genus, InfusionPart part, int grade,
                  int node, int maxTier) {
  uint8_t* count = packCount(player, genus, part, grade);
  if (!count || *count == 0) return false;
  if (node != Arena::CORE_NODE &&
      (node < 0 || node >= Arena::suitNodeCount())) {
    return false;
  }
  if (Arena::slotBlock(player.suitSlots(), node, genus, grade, maxTier) !=
      Arena::SlotBlock::None) {
    return false;
  }

  if (node == Arena::CORE_NODE) {
    // The first infusion must go in the core, and the core is permanent.
    player.coreGenus = genus;
    player.corePart = part;
    player.coreGrade = static_cast<uint8_t>(grade);
  } else {
    player.nodeGenus[node] = genus;
    player.nodePart[node] = part;
    player.nodeGrade[node] = static_cast<uint8_t>(grade);
  }
  (*count)--;
  recount(player);

  // A Hide raises max health at once, and fills the new health in.
  float hide = Arena::partInfo(part).maxHealthBonus *
               Arena::partMultiplier(part, player.characterId) *
               static_cast<float>(Arena::gradeRawCount(grade));
  if (hide > 0.0f) {
    player.maxHealth += hide;
    if (!player.isDead()) player.health += hide;
  }
  return true;
}

void resetLoadout(Player& player) {
  for (auto& genusRow : player.infusionInventory) {
    for (auto& partRow : genusRow) {
      for (uint8_t& count : partRow) count = 0;
    }
  }
  player.coreGenus = Genus::None;
  player.corePart = InfusionPart::Talon;
  player.coreGrade = Arena::GRADE_RAW;
  for (int i = 0; i < Arena::MAX_SUIT_NODES; i++) {
    player.nodeGenus[i] = Genus::None;
    player.nodePart[i] = InfusionPart::Talon;
    player.nodeGrade[i] = 0;
  }
  for (auto& row : player.infusionCounter) {
    for (int& counter : row) counter = 0;
  }
  for (auto& row : player.gradeCounter) {
    for (int& counter : row) counter = 0;
  }
  player.dominateTarget = 0;
  recount(player);
  resetForRound(player);
}

void resetForRound(Player& player) {
  for (auto& row : player.infusionTimer) {
    for (float& timer : row) timer = 0.0f;
  }
  for (auto& row : player.gradeTimer) {
    for (float& timer : row) timer = 0.0f;
  }
  for (float& timer : player.talentTimer) timer = 0.0f;
  for (int& counter : player.talentCounter) counter = 0;
  for (float& gate : player.crownGateMs) gate = 0.0f;
  player.crownPulseMs = 0.0f;
}

float maxHealthBonus(const Player& player) {
  return partTotal(player, &Arena::InfusionPartInfo::maxHealthBonus);
}

// ---------------------------------------------------------------------------
// Core ability
// ---------------------------------------------------------------------------

void coreCentre(const Player& player, float aimX, float aimY, float& x,
                float& y) {
  float dx = aimX - player.x, dy = aimY - player.y;
  float d = std::hypot(dx, dy);
  float k = d > CORE_RANGE ? CORE_RANGE / d : 1.0f;
  x = player.x + dx * k;
  y = player.y + dy * k;
}

void castCore(AbilityContext& ctx, bool repeat) {
  AbilitySystem& sys = ctx.sys;
  Player& self = ctx.self;
  uint32_t selfId = self.id;
  Genus genus = self.coreGenus;
  if (genus == Genus::None) return;

  float x = 0.0f, y = 0.0f;
  coreCentre(self, ctx.aimX, ctx.aimY, x, y);
  float radius = CORE_RADIUS;

  bool supernova = false;
  if (has(self, Genus::Magnarok, InfusionTree::Genealogy, EXALTED)) {
    // Supernova. A repeat (Nyx's swarm) is not a cast of its own: it
    // matches the cast it repeats, which reset the count if it went nova.
    int& casts = self.gradeCounter[GENEALOGY][MAGNAROK];
    if (repeat) {
      supernova = casts == 0;
    } else if (++casts >= SUPERNOVA_EVERY) {
      casts = 0;
      supernova = true;
    }
    if (supernova) radius *= 2.0f;
  }
  if (has(self, Genus::Magnarok, InfusionTree::Genealogy, REFINED)) {
    stoke(sys, x, y, radius);
  }

  VfxTheme theme = genusTheme(genus);
  sys.fxRing(x, y, radius, theme);
  sys.fxBurst(x, y, radius * 0.5f, theme);
  // Taken before the verb acts, which can kill.
  std::vector<uint32_t> affected = enemiesInArea(sys, x, y, radius);
  // Lifeblood reads what the cast changes on each ally.
  struct Held {
    uint32_t id;
    std::vector<std::pair<EffectType, int>> effects;
  };
  std::vector<Held> before;
  if (self.hasTalent(Talent::Lifeblood)) {
    for (uint32_t id : alliesInArea(sys, x, y, radius)) {
      before.push_back({id, effectStacks(sys, id)});
    }
  }
  coreVerb(sys, selfId, genus, x, y, radius, 1.0f, false);
  if (Player* still = sys.findPlayer(selfId)) {
    genealogyAfterCore(sys, *still, x, y, radius, affected, repeat);
  }
  if (Player* still = sys.findPlayer(selfId);
      still && still->hasTalent(Talent::Lockdown)) {
    lockdown(sys, selfId, affected);
  }
  for (const Held& held : before) {
    Player* ally = sys.findPlayer(held.id);
    if (!ally || ally->isDead()) continue;
    int changed = changedEffects(held.effects, effectStacks(sys, held.id));
    if (genus == Genus::Frigidariant) {
      // Stasis changes every buff it freezes.
      for (const EffectInstance& e :
           sys.effects().getPlayerEffects(held.id).effects) {
        if (e.type != EffectType::Anchored &&
            EffectRegistry::getCategory(e.type) == EffectCategory::Buff) {
          changed++;
        }
      }
    }
    changed = std::min(changed, LIFEBLOOD_MAX_EFFECTS);
    if (changed > 0) {
      sys.healPlayer(selfId, *ally, ally->maxHealth * LIFEBLOOD_HEAL * changed);
    }
  }
  if (supernova) {
    sys.fxRing(x, y, radius + 30.0f, VfxTheme::Fire);
    spawnMoltenPatch(sys, selfId, x, y, radius, 6000.0f, 6.0f);
  }

  // Shared Gift: the core ability heals the team around you, once per cast.
  if (!repeat && self.hasTalent(Talent::SharedGift)) {
    forAllies(sys, self, TT::SHARED_GIFT_RADIUS, [&](Player& ally) {
      sys.healPlayer(selfId, ally, ally.maxHealth * TT::SHARED_GIFT_HEAL);
    });
  }
}

void onEnemyDebuffed(AbilitySystem& sys, Enemy& enemy, EffectType type,
                     int stacks, uint32_t sourceId, float durationMs) {
  crownListen(sys, enemy, type, sourceId);
  // Overmind: a debuff one linked enemy gets spreads to the others that
  // lack it, as 1 stack. Presence spreads, stacks do not: an area debuff
  // over the whole group would otherwise land once per member. The copies
  // are echoes (proc depth 1): they are not shared again.
  (void)stacks;
  if (sys.overmindSharing || enemy.overmindGroup == 0 || !copyable(type) ||
      sys.nowMs() >= enemy.overmindUntilMs) {
    return;
  }
  sys.overmindSharing = true;
  uint32_t group = enemy.overmindGroup;
  uint32_t enemyId = enemy.id;
  float ex = enemy.x, ey = enemy.y;
  std::vector<uint32_t> linked;
  sys.enemiesInCircle(ex, ey, OVERMIND_REACH, [&](Enemy& other) {
    if (other.id != enemyId && other.overmindGroup == group &&
        sys.nowMs() < other.overmindUntilMs &&
        static_cast<int>(linked.size()) < OVERMIND_MAX_LINKED) {
      linked.push_back(other.id);
    }
  });
  for (uint32_t id : linked) {
    Enemy* other = sys.findEnemy(id);
    if (!other || sys.effects().getEnemyEffects(id).hasEffect(type)) continue;
    sys.applyToEnemy(*other, type, 1, sourceId, durationMs);
  }
  sys.overmindSharing = false;
}

// ---------------------------------------------------------------------------
// Combat
// ---------------------------------------------------------------------------

float damageMultiplier(AbilitySystem& sys, const Player& player,
                       const Enemy& enemy, uint32_t flags) {
  float mult = 1.0f + partTotal(player, &Arena::InfusionPartInfo::damageBonus);
  bool direct = !(flags & (DamageFlag::Dot | DamageFlag::Proc));

  if (player.hasTalent(Talent::Purebred) && player.coreGenus != Genus::None) {
    mult += TT::PUREBRED_PER_INFUSION * slottedOfGenus(player, player.coreGenus);
  }
  if (player.hasTalent(Talent::HybridVigor)) {
    mult += TT::HYBRID_VIGOR_PER_GENUS * hybridVigorCount(sys, player);
  }
  if (player.hasTalent(Talent::Momentum)) {
    // Momentum: speed above base is damage. Read from what moves you now:
    // effects (Haste, Slow) and the suit (Light Frame, Speed Siphon ...).
    float speed =
        sys.effects().calculateModifiers(player.id, false).movementSpeedMultiplier *
        speedMultiplier(player);
    mult += std::clamp(speed - 1.0f, 0.0f, MOMENTUM_CAP);
  }
  if (player.hasTalent(Talent::Overclock)) {
    // Overclock: Empowered past its cap, kept as extra stacks.
    mult += player.talentCounter[t(Talent::Overclock)] *
            EffectRegistry::get(EffectType::Empowered).baseIntensity;
  }
  if (player.hasTalent(Talent::Relentless)) {
    mult += TT::RELENTLESS_PER_HIT * player.talentCounter[t(Talent::Relentless)];
  }
  if (player.hasTalent(Talent::Overcharge) && (flags & DamageFlag::Core)) {
    mult += TT::OVERCHARGE_BONUS;
  }

  if (player.hasTalent(Talent::OpeningStrike) && direct &&
      enemy.health >= enemy.maxHealth) {
    mult += TT::OPENING_STRIKE_BONUS;
  }
  if (player.hasTalent(Talent::Executioner) &&
      enemy.health < enemy.maxHealth * TT::EXECUTIONER_BELOW) {
    mult += TT::EXECUTIONER_BONUS;
  }
  if (player.hasTalent(Talent::Affliction) &&
      hasAffliction(sys.effects().getEnemyEffects(enemy.id))) {
    mult += TT::AFFLICTION_BONUS;
  }
  if (player.hasTalent(Talent::Blitz) && direct &&
      player.talentTimer[t(Talent::Blitz)] > 0.0f) {
    mult += TT::BLITZ_BONUS;
  }
  return mult;
}

float critChanceBonus(const Player& player) {
  float bonus =
      player.hasTalent(Talent::KillerInstinct) ? TT::KILLER_INSTINCT_CRIT : 0.0f;
  // Overkill: each stack (Sharpened again while Sharpened) is crit chance
  // too, so a long Sharpened pushes crit past OVERKILL_CRIT_LINE.
  if (player.hasTalent(Talent::Overkill)) {
    bonus += OVERKILL_STACK_CRIT *
             static_cast<float>(player.talentCounter[t(Talent::Overkill)]);
  }
  return bonus;
}

float rechargeMultiplier(const Player& player, int slot) {
  float mult =
      1.0f + partTotal(player, &Arena::InfusionPartInfo::rechargeBonus);
  if (slot == SHIFT_SLOT && player.hasTalent(Talent::QuickRecovery)) {
    mult += TT::QUICK_RECOVERY;
  }
  if (slot == CORE_SLOT && player.hasTalent(Talent::Bloodline)) {
    mult += TT::BLOODLINE_RECHARGE;
  }
  if (slot == SHIFT_SLOT && swarmRiding(player)) mult += 0.5f;
  return mult;
}

void onHitEnemy(AbilitySystem& sys, Player& player, Enemy& enemy, float damage,
                uint32_t flags) {
  (void)damage;
  uint32_t enemyId = enemy.id;

  // ---- talents --------------------------------------------------------------
  float& stored = talentTimer(player, Talent::Retribution);
  if (player.hasTalent(Talent::Retribution) && stored >= 1.0f &&
      !(flags & DamageFlag::Core)) {
    // Retribution: what your armour kept off comes back in one blow.
    float payback = stored;
    stored = 0.0f;
    sys.fxBurst(enemy.x, enemy.y, 70.0f, VfxTheme::Steel);
    sys.damageEnemy(player.id, enemy, payback, DamageFlag::Proc);
    if (!sys.findEnemy(enemyId)) return;
  }
  if (player.hasTalent(Talent::FocusFire) &&
      !sys.effects().getEnemyEffects(enemyId).hasEffect(
          EffectType::Vulnerable)) {
    sys.applyToEnemy(enemy, EffectType::Vulnerable, 1, player.id,
                     TT::FOCUS_FIRE_MS);
  }
  if (player.hasTalent(Talent::Blitz) &&
      player.talentTimer[t(Talent::Blitz)] > 0.0f) {
    talentTimer(player, Talent::Blitz) = 0.0f;
    if (Enemy* still = sys.findEnemy(enemyId)) {
      sys.applyToEnemy(*still, EffectType::Slow, 1, player.id);
    }
  }
  if (player.hasTalent(Talent::Relentless) && (flags & DamageFlag::Basic)) {
    int& stacks = talentCounter(player, Talent::Relentless);
    stacks = std::min(TT::RELENTLESS_MAX_STACKS, stacks + 1);
    talentTimer(player, Talent::Relentless) = TT::RELENTLESS_MS;
  }

  Enemy* still = sys.findEnemy(enemyId);
  if (!still) return;
  if (damage > 0.0f && still->overmindGroup != 0 &&
      sys.nowMs() < still->overmindUntilMs) {
    // Overmind
    float share = damage * OVERMIND_SHARE;
    float sx = still->x, sy = still->y;
    uint32_t group = still->overmindGroup;
    uint32_t playerId = player.id;
    std::vector<uint32_t> linked;
    sys.enemiesInCircle(sx, sy, OVERMIND_REACH, [&](Enemy& other) {
      if (other.id != enemyId && other.overmindGroup == group &&
          sys.nowMs() < other.overmindUntilMs &&
          static_cast<int>(linked.size()) < OVERMIND_MAX_LINKED) {
        linked.push_back(other.id);
      }
    });
    for (uint32_t id : linked) {
      Enemy* other = sys.findEnemy(id);
      if (!other) continue;
      sys.fxBeam(sx, sy, other->x, other->y, 6.0f, 160.0f, VfxTheme::Psychic);
      sys.damageEnemy(playerId, *other, share, DamageFlag::Proc);
    }
    still = sys.findEnemy(enemyId);
    if (!still) return;
  }
  // Core ability damage never triggers Offense (Genealogy acts on the
  // whole cast: genealogyAfterCore).
  if (flags & DamageFlag::Core) return;
  int& momentum = player.gradeCounter[MOBILITY][FRIGIDARIANT];
  if ((momentum & MOMENTUM_READY) &&
      has(player, Genus::Frigidariant, InfusionTree::Mobility, EXALTED)) {
    // Avalanche: the built-up momentum breaks over the target and a cone.
    momentum &= ~MOMENTUM_READY;
    player.gradeTimer[MOBILITY][FRIGIDARIANT] = 0.0f;
    uint32_t playerId = player.id;
    float dx = still->x - player.x, dy = still->y - player.y;
    float d = std::max(1.0f, std::hypot(dx, dy));
    sys.applyToEnemy(*still, EffectType::Stunned, 1, playerId, 1200.0f);
    sys.fxCone(player.x, player.y, dx / d, dy / d, 170.0f, 90.0f,
               VfxTheme::Ice);
    sys.enemiesInCone(
        player.x, player.y, dx / d, dy / d, 170.0f, 45.0f, [&](Enemy& other) {
          sys.applyToEnemy(other, EffectType::Stunned, 1, playerId, 1000.0f);
          sys.damageEnemy(playerId, other, 20.0f, DamageFlag::Proc);
        });
    still = sys.findEnemy(enemyId);
    if (!still) return;
  }
  offenseOnHit(sys, player, *still);
}

float onPlayerDamaged(AbilitySystem& sys, Player& player, float damage,
                      Enemy* source, uint32_t flags) {
  bool melee = (flags & DamageFlag::Melee) != 0 && source != nullptr;
  bool shared = (flags & DamageFlag::Shared) != 0;

  // ---- talents: less damage -------------------------------------------------
  float reduction = 0.0f;
  if (player.hasTalent(Talent::Plating)) reduction += TT::PLATING_REDUCTION;
  if (player.hasTalent(Talent::HybridVigor)) {
    reduction += TT::HYBRID_VIGOR_PER_GENUS * hybridVigorCount(sys, player);
  }
  bool guarded = false;
  forAllies(sys, player, TT::GUARDIAN_RADIUS, [&](Player& ally) {
    if (ally.hasTalent(Talent::Guardian)) guarded = true;
  });
  if (guarded) reduction += TT::GUARDIAN_REDUCTION;
  damage *= std::max(0.3f, 1.0f - reduction);

  // Share the Load: the nearest ally who took it on takes a quarter.
  if (!shared && damage > 0.0f) {
    Player* carrier = nullptr;
    float best = 1e9f;
    forAllies(sys, player, TT::SHARE_THE_LOAD_RADIUS, [&](Player& ally) {
      if (!ally.hasTalent(Talent::ShareTheLoad)) return;
      float d = std::hypot(ally.x - player.x, ally.y - player.y);
      if (d < best) {
        best = d;
        carrier = &ally;
      }
    });
    if (carrier) {
      float share = damage * TT::SHARE_THE_LOAD_SHARE;
      damage -= share;
      sys.fxBeam(player.x, player.y, carrier->x, carrier->y, 10.0f, 200.0f,
                 VfxTheme::Ice);
      sys.damagePlayer(*carrier, share, source ? source->id : 0,
                       (flags & DamageFlag::Dot) | DamageFlag::Shared);
    }
  }

  // ---- genus effects in the Defense tree ------------------------------------
  int venom = level(player, Genus::Venoxarid, InfusionTree::Defense);
  if (venom > 0) {
    // Acidic Shell
    if (melee) sys.applyToEnemy(*source, EffectType::Poison, venom, player.id);
    if (source && sys.effects()
                      .getEnemyEffects(source->id)
                      .hasEffect(EffectType::Poison)) {
      damage *= std::max(0.4f, 1.0f - 0.12f * venom);
    }
  }
  if (level(player, Genus::Cerebrian, InfusionTree::Defense) > 0) {
    // Mind Barrier: any hit restarts the recharge delay.
    player.infusionTimer[DEFENSE][CEREBRIAN] = 0.0f;
  }
  int frost = level(player, Genus::Frigidariant, InfusionTree::Defense);
  if (frost > 0 && melee)
    frostEscalate(sys, player, *source, frost);  // Arctic Aura
  int molten = level(player, Genus::Magnarok, InfusionTree::Defense);
  if (molten > 0 && !(flags & DamageFlag::Dot)) {
    // Slow Burn: part of the hit is deferred and dealt over time.
    float fraction = std::min(0.7f, 0.3f + 0.1f * molten);
    player.infusionTimer[DEFENSE][MAGNAROK] += damage * fraction;
    if (has(player, Genus::Magnarok, InfusionTree::Defense, EXALTED)) {
      // Heat Sink: held-back damage builds heat that vents as a nova.
      float& heat = player.gradeTimer[DEFENSE][MAGNAROK];
      heat += damage * fraction;
      if (heat >= HEAT_SINK_HEAT) {
        heat = 0.0f;
        uint32_t playerId = player.id;
        sys.fxBurst(player.x, player.y, 200.0f, VfxTheme::Fire);
        sys.enemiesInCircle(player.x, player.y, 200.0f, [&](Enemy& enemy) {
          sys.damageEnemy(playerId, enemy, 40.0f,
                          DamageFlag::Proc | DamageFlag::Explosion);
        });
        sys.applyToPlayer(player, EffectType::Fortified, 3, playerId, 3000.0f);
      }
    }
    damage *= (1.0f - fraction);
  }

  if (melee && player.hasTalent(Talent::Thorns)) {
    sys.damageEnemy(player.id, *source, TT::THORNS_DAMAGE, DamageFlag::Proc);
  }
  talentTimer(player, Talent::Regrowth) = 0.0f;

  // ---- talents: thresholds --------------------------------------------------
  float healthAfter = player.health - std::max(0.0f, damage - player.shield);
  bool lastStood = false;
  if (player.hasTalent(Talent::LastStand) && healthAfter < 1.0f &&
      talentCounter(player, Talent::LastStand) == 0) {
    lastStood = true;
    talentCounter(player, Talent::LastStand) = 1;
    damage = std::max(0.0f, player.shield + player.health - 1.0f);
    healthAfter = 1.0f;
    player.intangibleMs = std::max(player.intangibleMs, TT::LAST_STAND_MS);
    GameEventPacket bubble;
    bubble.kind = GameEventKind::ShieldBubble;
    bubble.sourceId = player.id;
    bubble.x = player.x;
    bubble.y = player.y;
    bubble.value2 = 1500.0f;
    bubble.param2 = static_cast<uint8_t>(VfxTheme::Fire);
    sys.emit(bubble);
  }
  float& cryo = player.gradeTimer[DEFENSE][FRIGIDARIANT];
  if (has(player, Genus::Frigidariant, InfusionTree::Defense, EXALTED) &&
      cryo <= 0.0f && healthAfter > 0.0f && !lastStood &&
      healthAfter < player.maxHealth * 0.5f) {
    // Cryo Sanctuary: an ice dome that roots enemies and shelters allies.
    // Not on the blow Last Stand just caught: one big save per hit.
    cryo = CRYO_COOLDOWN_MS;
    uint32_t playerId = player.id;
    AbilitySystem* s = &sys;
    AbilitySystem::Zone dome;
    dome.ownerId = playerId;
    dome.x = player.x;
    dome.y = player.y;
    dome.radius = 160.0f;
    dome.lifeMs = 5000.0f;
    dome.tickMs = 250.0f;
    dome.theme = VfxTheme::Ice;
    dome.variant = 2;
    dome.onEnemyTick = [s, playerId](AbilitySystem::Zone&, Enemy& enemy) {
      s->applyToEnemy(enemy, EffectType::Snared, 1, playerId, 600.0f);
    };
    dome.onPlayerTick = [s, playerId](AbilitySystem::Zone&, Player& ally) {
      if (ally.isDead()) return;
      // Fortified is 10% a stack: two is the dome's 20%.
      s->applyToPlayer(ally, EffectType::Fortified, 2, playerId, 400.0f);
    };
    sys.spawnZone(dome);
    sys.fxRing(player.x, player.y, 160.0f, VfxTheme::Ice);
  }

  // Backlash: the barrier breaking stuns whatever broke it.
  float& backlash = player.gradeTimer[DEFENSE][CEREBRIAN];
  if (has(player, Genus::Cerebrian, InfusionTree::Defense, REFINED) &&
      backlash <= 0.0f && player.shield > 0.0f && damage >= player.shield) {
    backlash = 4000.0f;
    uint32_t playerId = player.id;
    sys.fxBurst(player.x, player.y, 150.0f, VfxTheme::Psychic);
    sys.enemiesInCircle(player.x, player.y, 150.0f, [&](Enemy& enemy) {
      sys.applyToEnemy(enemy, EffectType::Stunned, 1, playerId, 1000.0f);
    });
  }

  bool wasAbove35 =
      player.health >= player.maxHealth * TT::SECOND_WIND_BELOW;
  bool wasAbove40 =
      player.health >= player.maxHealth * TT::ESCAPE_ARTIST_BELOW;
  if (player.hasTalent(Talent::SecondWind) && wasAbove35 &&
      healthAfter < player.maxHealth * TT::SECOND_WIND_BELOW &&
      healthAfter > 0.0f && talentTimer(player, Talent::SecondWind) <= 0.0f) {
    talentTimer(player, Talent::SecondWind) = TT::SECOND_WIND_COOLDOWN_MS;
    sys.grantShield(player, player.maxHealth * TT::SECOND_WIND_SHIELD, 6000.0f);
  }
  if (player.hasTalent(Talent::EscapeArtist) && wasAbove40 &&
      healthAfter < player.maxHealth * TT::ESCAPE_ARTIST_BELOW &&
      healthAfter > 0.0f && talentTimer(player, Talent::EscapeArtist) <= 0.0f) {
    talentTimer(player, Talent::EscapeArtist) = TT::ESCAPE_ARTIST_COOLDOWN_MS;
    sys.applyToPlayer(player, EffectType::Haste, 2, player.id,
                      TT::ESCAPE_ARTIST_MS);
    sys.applyToPlayer(player, EffectType::Unbounded, 1, player.id,
                      TT::ESCAPE_ARTIST_MS);
  }
  return damage;
}

void onHardCrowdControl(AbilitySystem& sys, Player& player, Enemy& enemy) {
  if (has(player, Genus::Frigidariant, InfusionTree::Genealogy, REFINED) &&
      !sys.effects().getEnemyEffects(enemy.id).hasEffect(
          EffectType::Vulnerable)) {
    // Brittle: what you lock down, the team hits harder.
    sys.applyToEnemy(enemy, EffectType::Vulnerable, 1, player.id, BRITTLE_MS);
  }
}

void onKill(AbilitySystem& sys, Player& player, const Enemy& enemy) {
  (void)enemy;
  int molten = level(player, Genus::Magnarok, InfusionTree::Mobility);
  if (molten > 0) {
    // Burning Rush
    int& kills = player.infusionCounter[MOBILITY][MAGNAROK];
    kills++;
    if (kills >= BURNING_RUSH_KILLS) {
      kills = 0;
      player.infusionTimer[MOBILITY][MAGNAROK] =
          5000.0f * (1.0f + 0.3f * (molten - 1));
      sys.fxRing(player.x, player.y, 90.0f, VfxTheme::Fire);
    }
  }
  if (player.hasTalent(Talent::Bloodlust) &&
      sys.effects().getPlayerEffects(player.id).getStacks(
          EffectType::Empowered) < TT::BLOODLUST_MAX_STACKS) {
    sys.applyToPlayer(player, EffectType::Empowered, 1, player.id,
                      TT::BLOODLUST_MS);
  }
  if (player.hasTalent(Talent::HitAndRun)) {
    talentTimer(player, Talent::HitAndRun) = TT::HIT_AND_RUN_MS;
  }
  if (player.hasTalent(Talent::FeedbackLoop)) {
    float& cooldown = player.cooldownMs[CORE_SLOT];
    cooldown = std::max(0.0f, cooldown - TT::FEEDBACK_LOOP_MS);
  }
}

void onEnemyDied(AbilitySystem& sys, const Enemy& enemy, uint32_t killerId) {
  const ActiveEffects& fx = sys.effects().getEnemyEffects(enemy.id);
  const EffectInstance* poison = fx.findEffect(EffectType::Poison);
  bool burning = fx.hasEffect(EffectType::Wound);
  uint32_t deadId = enemy.id;
  float ex = enemy.x, ey = enemy.y;
  int stacks = poison ? poison->stacks : 0;
  uint32_t poisoner = poison ? poison->sourceId : 0;

  Player* killer = sys.findPlayer(killerId);
  if (killer && killer->hasTalent(Talent::Opportunist)) {
    // Opportunist: a kill a crewmate set up hands your core back sooner.
    for (const EffectInstance& e : fx.effects) {
      if (EffectRegistry::getCategory(e.type) != EffectCategory::Debuff ||
          e.sourceId == killerId) {
        continue;
      }
      const Player* setter = sys.findPlayer(e.sourceId);
      if (!setter || setter->characterId == 0) continue;
      float& cooldown = killer->cooldownMs[CORE_SLOT];
      cooldown = std::max(0.0f, cooldown - OPPORTUNIST_MS);
      break;
    }
  }

  for (auto& [id, player] : sys.allPlayers()) {
    if (player.characterId == 0 || player.isDead()) continue;
    uint32_t playerId = player.id;
    if (stacks > 0 && poisoner == playerId &&
        has(player, Genus::Venoxarid, InfusionTree::Offense, EXALTED)) {
      // Plague Carrier: the poison jumps to the two nearest enemies.
      for (int jump = 0; jump < 2; jump++) {
        Enemy* next = nullptr;
        float best = 250.0f;
        sys.enemiesInCircle(ex, ey, 250.0f, [&](Enemy& other) {
          if (other.id == deadId) return;
          if (sys.effects().getEnemyEffects(other.id).getStacks(
                  EffectType::Poison) >= stacks) {
            return;  // already carries as much: try someone else
          }
          float d = std::hypot(other.x - ex, other.y - ey);
          if (d < best) {
            best = d;
            next = &other;
          }
        });
        if (!next) break;
        sys.fxBeam(ex, ey, next->x, next->y, 8.0f, 220.0f, VfxTheme::Poison);
        int held = sys.effects().getEnemyEffects(next->id).getStacks(
            EffectType::Poison);
        sys.applyToEnemy(*next, EffectType::Poison, stacks - held, playerId);
      }
    }
    if (stacks > 0 &&
        has(player, Genus::Venoxarid, InfusionTree::Defense, EXALTED) &&
        std::hypot(player.x - ex, player.y - ey) <= 200.0f) {
      // Symbiote: a poisoned death near you feeds you and your crew.
      sys.healPlayer(playerId, player, player.maxHealth * 0.02f);
      forAllies(sys, player, 200.0f, [&](Player& ally) {
        sys.healPlayer(playerId, ally, ally.maxHealth * 0.02f);
      });
    }
    if (burning && playerId == killerId &&
        has(player, Genus::Magnarok, InfusionTree::Defense, REFINED)) {
      // Cauterizing Wounds
      player.infusionTimer[DEFENSE][MAGNAROK] *= 0.7f;
    }
  }
}

uint32_t puppeteerOf(AbilitySystem& sys, const Enemy& enemy) {
  const EffectInstance* confused =
      sys.effects().getEnemyEffects(enemy.id).findEffect(EffectType::Confused);
  if (!confused) return 0;
  Player* owner = sys.findPlayer(confused->sourceId);
  if (!owner || owner->isDead() ||
      !has(*owner, Genus::Cerebrian, InfusionTree::Offense, EXALTED)) {
    return 0;
  }
  return owner->id;
}

void onDash(AbilitySystem& sys, Player& player, float x0, float y0, float x1,
            float y1) {
  uint32_t playerId = player.id;
  int psychic = level(player, Genus::Cerebrian, InfusionTree::Mobility);
  if (psychic > 0) {
    // Phase Shift: everything along the path takes psychic damage.
    sys.fxBeam(x0, y0, x1, y1, 26.0f, 260.0f, VfxTheme::Psychic);
    sys.enemiesInLine(x0, y0, x1, y1, 30.0f, [&](Enemy& enemy) {
      sys.damageEnemy(playerId, enemy, 18.0f * psychic, DamageFlag::Proc);
    });
  }
  if (has(player, Genus::Cerebrian, InfusionTree::Mobility, REFINED)) {
    // Ghost Step: enemies lose you for a moment.
    player.hiddenMs = std::max(player.hiddenMs, 1500.0f);
  }
  if (has(player, Genus::Magnarok, InfusionTree::Mobility, REFINED)) {
    // Eruption Dash: land in a molten burst.
    sys.fxBurst(x1, y1, 90.0f, VfxTheme::Fire);
    sys.enemiesInCircle(x1, y1, 90.0f, [&](Enemy& enemy) {
      sys.damageEnemy(playerId, enemy, 20.0f,
                      DamageFlag::Proc | DamageFlag::Explosion);
    });
    spawnMoltenPatch(sys, playerId, x1, y1, 70.0f, 2500.0f, 5.0f);
  }
}

void onAbilityUsed(AbilitySystem& sys, Player& player, int slot) {
  if (slot != SHIFT_SLOT) return;
  uint32_t playerId = player.id;
  if (player.hasTalent(Talent::LightningRod)) {
    // Lightning Rod: everything near you turns on you; you brace.
    sys.applyToPlayer(player, EffectType::Marked, 1, playerId,
                      LIGHTNING_ROD_MS);
    sys.applyToPlayer(player, EffectType::Fortified, 2, playerId,
                      LIGHTNING_ROD_MS);
    sys.fxRing(player.x, player.y, LIGHTNING_ROD_RADIUS, VfxTheme::Steel);
    sys.enemiesInCircle(player.x, player.y, LIGHTNING_ROD_RADIUS,
                        [&](Enemy& enemy) {
                          sys.tauntEnemy(playerId, enemy, LIGHTNING_ROD_MS);
                        });
  }
  if (player.hasTalent(Talent::Arrival)) {
    // Arrival: where the SHIFT ends (a dash takes a moment), allies close
    // by get a lift.
    AbilitySystem* s = &sys;
    sys.schedule(ARRIVAL_CHECK_MS, [s, playerId]() {
      Player* self = s->findPlayer(playerId);
      if (!self || self->isDead()) return;
      bool any = false;
      forAllies(*s, *self, ARRIVAL_RADIUS, [&](Player& ally) {
        any = true;
        s->applyFrom(*self, ally, EffectType::Haste, 2);
        s->healPlayer(playerId, ally, ally.maxHealth * ARRIVAL_HEAL);
      });
      if (any) s->fxRing(self->x, self->y, ARRIVAL_RADIUS, VfxTheme::Heal);
    });
  }
  if (player.hasTalent(Talent::Slipstream)) {
    sys.applyToPlayer(player, EffectType::Haste, 1, player.id,
                      TT::SLIPSTREAM_MS);
  }
  if (player.hasTalent(Talent::Tailwind)) {
    forAllies(sys, player, TT::TAILWIND_RADIUS, [&](Player& ally) {
      sys.applyFrom(player, ally, EffectType::Haste, 1);
    });
  }
  if (player.hasTalent(Talent::Blitz)) {
    talentTimer(player, Talent::Blitz) = TT::BLITZ_MS;
  }
}

// The signature talents that run on a clock (G5, #127). Talent state:
//   Crowd Shield  timer: recount pulse
//   Anchor        timer: time standing still
//   Bastion       timer: time to the next Guard
//   Overkill      counter: extra crit stacks (cleared when Sharpened ends)
//   Overclock     timer: time with no enemy near; counter: Empowered past
//                 the cap (cleared when Empowered ends)
//   Retribution   timer: damage stored (not a clock)
//   Purifier      timer: gate on the one healed (see tick)
static void signatureTick(AbilitySystem& sys, Player& player, float dtMs) {
  uint32_t playerId = player.id;
  // Read fresh each time: effects applied below can create the entry.
  auto own = [&]() -> const ActiveEffects& {
    return sys.effects().getPlayerEffects(playerId);
  };
  if (player.hasTalent(Talent::CrowdShield)) {
    float& pulse = talentTimer(player, Talent::CrowdShield);
    pulse -= dtMs;
    if (pulse <= 0.0f) {
      pulse = 250.0f;
      float now = sys.nowMs();
      int held = sys.countEnemies(
          player.x, player.y, CROWD_SHIELD_RADIUS, [&](const Enemy& enemy) {
            if (enemy.setupBy == playerId && now < enemy.setupUntilMs) {
              return true;
            }
            for (const EffectInstance& e :
                 sys.effects().getEnemyEffects(enemy.id).effects) {
              if (e.sourceId != playerId) continue;
              switch (e.type) {
                case EffectType::Stunned:
                case EffectType::Snared:
                case EffectType::Slow:
                case EffectType::Confused:
                case EffectType::Silenced:
                case EffectType::Grappled:
                  return true;
                default:
                  break;
              }
            }
            return false;
          });
      held = std::min(held, CROWD_SHIELD_MAX);
      if (held > 0) {
        holdAtLeast(sys, player, EffectType::Fortified, held, playerId, 400.0f);
      }
    }
  }
  if (player.hasTalent(Talent::Anchor)) {
    bool moving = std::abs(player.vx) + std::abs(player.vy) > 1.0f;
    float& still = talentTimer(player, Talent::Anchor);
    bool wasPlanted = still >= ANCHOR_STILL_MS;
    still = moving ? 0.0f : still + dtMs;
    if (still >= ANCHOR_STILL_MS) {
      if (!wasPlanted) {
        sys.fxRing(player.x, player.y, ANCHOR_RADIUS, VfxTheme::Steel);
      }
      forAllies(sys, player, ANCHOR_RADIUS, [&](Player& ally) {
        holdAtLeast(sys, ally, EffectType::Fortified, 1, playerId, 400.0f);
        holdAtLeast(sys, ally, EffectType::Unbounded, 1, playerId, 400.0f);
      });
    }
  }
  if (player.hasTalent(Talent::Bastion)) {
    float& regen = talentTimer(player, Talent::Bastion);
    regen += dtMs;
    if (regen >= BASTION_REGEN_MS) {
      regen = 0.0f;
      const Arena::KitInfo* kit = Arena::kitInfo(player.characterId);
      float base = kit ? kit->maxHealth : player.maxHealth;
      int cap = BASTION_BASE_CAP +
                static_cast<int>(std::max(0.0f, player.maxHealth - base) /
                                 BASTION_HEALTH_PER_GUARD);
      if (own().getStacks(EffectType::Guard) < cap) {
        sys.applyToPlayer(player, EffectType::Guard, 1, playerId);
      }
    }
  }
  if (player.hasTalent(Talent::Overkill) &&
      !own().hasEffect(EffectType::Sharpened)) {
    talentCounter(player, Talent::Overkill) = 0;
  }
  if (player.hasTalent(Talent::Overclock)) {
    if (!own().hasEffect(EffectType::Empowered)) {
      talentCounter(player, Talent::Overclock) = 0;
    }
    // Always Vulnerable, unless something turned it to Fortified (your own
    // Inversion: timing it is how a Glass Comet plays the downside).
    if (!own().hasEffect(EffectType::Fortified)) {
      holdAtLeast(sys, player, EffectType::Vulnerable, OVERCLOCK_VULNERABLE,
                  playerId, 600.0f);
    }
    // A fresh fight: an enemy comes close after a quiet spell.
    float& quiet = talentTimer(player, Talent::Overclock);
    bool near = sys.countEnemies(player.x, player.y, OVERCLOCK_FIGHT_RADIUS,
                                 [](const Enemy&) { return true; }) > 0;
    if (!near) {
      quiet += dtMs;
    } else {
      if (quiet >= OVERCLOCK_QUIET_MS) {
        sys.applyToPlayer(player, EffectType::Empowered, OVERCLOCK_OPENER,
                          playerId);
        sys.fxRing(player.x, player.y, 70.0f, VfxTheme::Fire);
      }
      quiet = 0.0f;
    }
  }
}

void tick(AbilitySystem& sys, Player& player, float dtMs) {
  uint32_t playerId = player.id;
  AbilitySystem* s = &sys;
  auto countDown = [dtMs](float& timer) {
    timer = std::max(0.0f, timer - dtMs);
  };

  for (int g = 1; g <= Arena::GENUS_COUNT; g++) {
    countDown(player.infusionTimer[OFFENSE][g]);
    countDown(player.crownGateMs[g]);
  }
  crownThrone(sys, player, dtMs);
  countDown(player.infusionTimer[GENEALOGY][MAGNAROK]);
  countDown(player.infusionTimer[GENEALOGY][FRIGIDARIANT]);
  // Refined/Exalted cooldowns and pulses (Heat and Glacier/Avalanche
  // timers are not countdowns).
  countDown(player.gradeTimer[OFFENSE][VENOXARID]);
  countDown(player.gradeTimer[OFFENSE][MAGNAROK]);
  countDown(player.gradeTimer[DEFENSE][CEREBRIAN]);
  countDown(player.gradeTimer[DEFENSE][FRIGIDARIANT]);

  // ---- talents --------------------------------------------------------------
  // Purifier's timer is a gate on the one healed (anyone can be), so it
  // runs down for everyone.
  for (Talent cooldown : {Talent::SecondWind, Talent::EscapeArtist,
                          Talent::HitAndRun, Talent::Blitz,
                          Talent::Purifier}) {
    countDown(talentTimer(player, cooldown));
  }
  signatureTick(sys, player, dtMs);
  if (player.hasTalent(Talent::Relentless)) {
    float& window = talentTimer(player, Talent::Relentless);
    countDown(window);
    if (window <= 0.0f) talentCounter(player, Talent::Relentless) = 0;
  }
  if (player.hasTalent(Talent::Regrowth)) {
    // Time since the last hit; heals once a second after three seconds.
    float& quiet = talentTimer(player, Talent::Regrowth);
    quiet += dtMs;
    if (quiet >= TT::REGROWTH_DELAY_MS + 1000.0f) {
      quiet -= 1000.0f;
      if (player.health < player.maxHealth) {
        sys.healPlayer(playerId, player,
                       player.maxHealth * TT::REGROWTH_PER_SECOND, false);
      }
    }
  }

  // ---- Defense ------------------------------------------------------------
  int barrierLevel = level(player, Genus::Cerebrian, InfusionTree::Defense);
  if (barrierLevel > 0) {
    // Mind Barrier: recharges after six seconds without taking a hit.
    float& sinceHit = player.infusionTimer[DEFENSE][CEREBRIAN];
    sinceHit += dtMs;
    float barrier = 28.0f * barrierLevel;
    if (sinceHit >= 6000.0f && player.shield < barrier) {
      sys.grantShield(player, barrier, 600000.0f);
      sinceHit = 0.0f;
      if (has(player, Genus::Cerebrian, InfusionTree::Defense, EXALTED)) {
        // Psychic Link: the crew nearby gets half a barrier.
        forAllies(sys, player, 250.0f, [&](Player& ally) {
          if (ally.shield >= barrier * 0.5f) return;
          sys.fxBeam(player.x, player.y, ally.x, ally.y, 6.0f, 200.0f,
                     VfxTheme::Psychic);
          sys.grantShield(ally, barrier * 0.5f, 600000.0f);
        });
      }
    }
  }
  if (has(player, Genus::Venoxarid, InfusionTree::Defense, REFINED)) {
    // Corrosion: poisoned enemies near you are Weakened.
    float& pulse = player.gradeTimer[DEFENSE][VENOXARID];
    pulse -= dtMs;
    if (pulse <= 0.0f) {
      pulse = 500.0f;
      sys.enemiesInCircle(player.x, player.y, 200.0f, [&](Enemy& enemy) {
        if (sys.effects().getEnemyEffects(enemy.id).hasEffect(
                EffectType::Poison)) {
          sys.applyToEnemy(enemy, EffectType::Weakened, 1, playerId, 1000.0f);
        }
      });
    }
  }
  if (has(player, Genus::Frigidariant, InfusionTree::Defense, REFINED)) {
    // Permafrost: a standing chill around you. (Its pulse uses the unused
    // genus-None column; Cryo Sanctuary owns the Frigidariant one.)
    float& pulse = player.gradeTimer[DEFENSE][0];
    pulse -= dtMs;
    if (pulse <= 0.0f) {
      pulse = 400.0f;
      sys.enemiesInCircle(player.x, player.y, 120.0f, [&](Enemy& enemy) {
        sys.applyToEnemy(enemy, EffectType::Slow, 1, playerId, 700.0f);
      });
    }
  }
  if (level(player, Genus::Magnarok, InfusionTree::Defense) > 0) {
    // Slow Burn: drain the deferred damage. It can hurt but never kill.
    float& pool = player.infusionTimer[DEFENSE][MAGNAROK];
    if (pool > 0.0f) {
      float drain = std::min(pool, (pool * 0.5f + 4.0f) * dtMs / 1000.0f);
      pool -= drain;
      const float before = player.health;
      player.health = std::max(1.0f, player.health - drain);
      HealthLedger::record({player.id, HealthLedger::Cause::DeferredHits,
                            before - player.health, 0, -1});
    }
  }

  // ---- Mobility -----------------------------------------------------------
  bool moving = std::abs(player.vx) + std::abs(player.vy) > 1.0f;

  if (has(player, Genus::Frigidariant, InfusionTree::Offense, EXALTED)) {
    // Glacier: time standing still; planted, you are Fortified.
    float& still = player.gradeTimer[OFFENSE][FRIGIDARIANT];
    bool wasPlanted = still >= GLACIER_STILL_MS;
    still = moving ? 0.0f : still + dtMs;
    if (still >= GLACIER_STILL_MS) {
      if (!wasPlanted) sys.fxRing(player.x, player.y, 50.0f, VfxTheme::Ice);
      // Fortified is 10% a stack: four is Glacier's 40%.
      sys.applyToPlayer(player, EffectType::Fortified, 4, playerId, 300.0f);
    }
  }
  if (has(player, Genus::Venoxarid, InfusionTree::Mobility, REFINED)) {
    // Toxic Wake: running past enemies poisons them, once a second.
    float& pulse = player.gradeTimer[MOBILITY][VENOXARID];
    pulse -= dtMs;
    if (moving && pulse <= 0.0f) {
      int touched = 0;
      sys.enemiesInCircle(player.x, player.y, 60.0f, [&](Enemy& enemy) {
        sys.applyToEnemy(enemy, EffectType::Poison, 1, playerId);
        touched++;
      });
      if (touched > 0) pulse = 1000.0f;
    }
  }
  if (swarmRiding(player)) {
    sys.applyToPlayer(player, EffectType::Unbounded, 1, playerId, 300.0f);
  }
  if (has(player, Genus::Cerebrian, InfusionTree::Mobility, EXALTED)) {
    // Phantom: touching enemies hurts them.
    float& pulse = player.gradeTimer[MOBILITY][CEREBRIAN];
    pulse -= dtMs;
    if (pulse <= 0.0f) {
      pulse = 500.0f;
      sys.enemiesInCircle(
          player.x, player.y, Arena::Tuning::PLAYER_RADIUS + 12.0f,
          [&](Enemy& enemy) {
            sys.fxRing(enemy.x, enemy.y, 28.0f, VfxTheme::Psychic);
            sys.damageEnemy(playerId, enemy, 12.0f, DamageFlag::Proc);
          });
    }
  }
  if (has(player, Genus::Frigidariant, InfusionTree::Mobility, REFINED)) {
    int& flags = player.gradeCounter[MOBILITY][FRIGIDARIANT];
    // Ice Skate: on your own ice you are fast and cannot be slowed.
    bool onIce = inOwnZone(sys, player, VfxTheme::Ice, 1);
    flags = onIce ? (flags | ON_ICE) : (flags & ~ON_ICE);
    if (onIce) {
      sys.applyToPlayer(player, EffectType::Unbounded, 1, playerId, 300.0f);
    }
    if (has(player, Genus::Frigidariant, InfusionTree::Mobility, EXALTED) &&
        !(flags & MOMENTUM_READY)) {
      // Avalanche: two seconds on the move builds momentum.
      float& moved = player.gradeTimer[MOBILITY][FRIGIDARIANT];
      moved = moving ? moved + dtMs : 0.0f;
      if (moved >= AVALANCHE_MOVE_MS) {
        flags |= MOMENTUM_READY;
        sys.fxRing(player.x, player.y, 60.0f, VfxTheme::Ice);
      }
    }
  }
  if (has(player, Genus::Frigidariant, InfusionTree::Genealogy, EXALTED) &&
      player.shield > 0.0f && player.shieldMs > 0.0f) {
    // Diamond Heart: shields hold while something frozen is near.
    int frozen =
        sys.countEnemies(player.x, player.y, 300.0f, [&](const Enemy& enemy) {
          return sys.effects().getEnemyEffects(enemy.id).hasEffect(
              EffectType::Stunned);
        });
    if (frozen > 0) player.shieldMs = std::max(player.shieldMs, 250.0f);
  }
  if (has(player, Genus::Magnarok, InfusionTree::Offense, EXALTED) &&
      inOwnZone(sys, player, VfxTheme::Fire, 1)) {
    // Inferno Heart: standing on your molten ground Empowers you.
    sys.applyToPlayer(player, EffectType::Empowered, 1, playerId, 300.0f);
  }
  if (has(player, Genus::Venoxarid, InfusionTree::Genealogy, EXALTED)) {
    // Miasma Heart: a small cloud that never leaves you.
    float& pulse = player.gradeTimer[GENEALOGY][VENOXARID];
    pulse -= dtMs;
    if (pulse <= 0.0f) {
      pulse = 1000.0f;
      sys.fxRing(player.x, player.y, 90.0f, VfxTheme::Poison);
      sys.enemiesInCircle(player.x, player.y, 90.0f, [&](Enemy& enemy) {
        sys.applyToEnemy(enemy, EffectType::Poison, 1, playerId);
      });
    }
  }
  if (has(player, Genus::Magnarok, InfusionTree::Mobility, EXALTED)) {
    // Firewalker: among burning enemies, always in Burning Rush.
    float& recount = player.gradeTimer[MOBILITY][MAGNAROK];
    recount -= dtMs;
    if (recount <= 0.0f) {
      recount = 250.0f;
      int burning =
          sys.countEnemies(player.x, player.y, 300.0f, [&](const Enemy& enemy) {
            return sys.effects().getEnemyEffects(enemy.id).hasEffect(
                EffectType::Wound);
          });
      if (burning >= 3) {
        float& rushLeft = player.infusionTimer[MOBILITY][MAGNAROK];
        rushLeft = std::max(rushLeft, 400.0f);
      }
    }
  }

  if (level(player, Genus::Venoxarid, InfusionTree::Mobility) > 0) {
    // Speed Siphon: recount poisoned enemies a few times per second.
    float& recount = player.infusionTimer[MOBILITY][VENOXARID];
    recount -= dtMs;
    if (recount <= 0.0f) {
      recount = 250.0f;
      int poisoned =
          sys.countEnemies(player.x, player.y, 420.0f, [&](const Enemy& enemy) {
            return sys.effects().getEnemyEffects(enemy.id).hasEffect(
                EffectType::Poison);
          });
      player.infusionCounter[MOBILITY][VENOXARID] = std::min(poisoned, 8);
    }
  }
  int frost = level(player, Genus::Frigidariant, InfusionTree::Mobility);
  if (frost > 0) {
    // Glacial Path: drop ice behind the player while moving.
    float& drop = player.infusionTimer[MOBILITY][FRIGIDARIANT];
    drop -= dtMs;
    if (moving && drop <= 0.0f) {
      drop = 220.0f;
      AbilitySystem::Zone ice;
      ice.ownerId = playerId;
      ice.x = player.x;
      ice.y = player.y;
      ice.radius = 42.0f;
      ice.lifeMs = 2400.0f + 500.0f * frost;
      ice.tickMs = 450.0f;
      ice.theme = VfxTheme::Ice;
      ice.variant = 1;
      ice.onEnemyTick = [s, playerId, frost](AbilitySystem::Zone&,
                                             Enemy& enemy) {
        s->applyToEnemy(enemy, EffectType::Slow, frost, playerId);
      };
      sys.spawnZone(ice);
    }
  }
  int molten = level(player, Genus::Magnarok, InfusionTree::Mobility);
  float& rush = player.infusionTimer[MOBILITY][MAGNAROK];
  if (molten > 0 && rush > 0.0f) {
    // Burning Rush: the timer is the time left; patches drop every 200 ms.
    float before = rush;
    rush = std::max(0.0f, before - dtMs);
    bool crossed =
        static_cast<int>(before / 200.0f) != static_cast<int>(rush / 200.0f);
    if (moving && crossed) {
      spawnMoltenPatch(sys, playerId, player.x, player.y, 44.0f, 2500.0f,
                       5.0f * molten);
    }
  }
}

float speedMultiplier(const Player& player) {
  float mult = 1.0f + partTotal(player, &Arena::InfusionPartInfo::speedBonus);
  if (player.hasTalent(Talent::LightFrame)) mult += TT::LIGHT_FRAME_SPEED;
  if (player.hasTalent(Talent::HitAndRun) &&
      player.talentTimer[t(Talent::HitAndRun)] > 0.0f) {
    mult += TT::HIT_AND_RUN_SPEED;
  }
  int siphon = level(player, Genus::Venoxarid, InfusionTree::Mobility);
  if (siphon > 0) {
    mult *= 1.0f + 0.04f * siphon * player.infusionCounter[MOBILITY][VENOXARID];
  }
  if (level(player, Genus::Magnarok, InfusionTree::Mobility) > 0 &&
      player.infusionTimer[MOBILITY][MAGNAROK] > 0.0f) {
    mult *= 1.4f;
  }
  if (player.gradeCounter[MOBILITY][FRIGIDARIANT] & ON_ICE) {
    mult *= 1.2f;  // Ice Skate
  }
  return mult;
}

bool blocksCrowdControl(const Player& player) {
  return level(player, Genus::Cerebrian, InfusionTree::Defense) > 0 &&
         player.shield > 0.0f;
}

// ---------------------------------------------------------------------------
// Signature talents (G5, #127): event hooks
// ---------------------------------------------------------------------------

void onDisplaced(AbilitySystem& sys, Player& player, Enemy& enemy) {
  uint32_t playerId = player.id;
  uint32_t enemyId = enemy.id;
  if (player.hasTalent(Talent::Setup)) {
    // Setup: what you throw around, the crew hits harder.
    ActiveEffects& fx = sys.effects().mutableEffects(enemyId, true);
    int held = fx.getStacks(EffectType::Vulnerable);
    if (held < SETUP_VULNERABLE) {
      sys.applyToEnemy(enemy, EffectType::Vulnerable, SETUP_VULNERABLE - held,
                       playerId, SETUP_MS);
    } else if (EffectInstance* e = fx.findEffect(EffectType::Vulnerable)) {
      e->remainingDuration = std::max(e->remainingDuration, SETUP_MS);
    }
  }
  if (player.hasTalent(Talent::Gather) && sys.findEnemy(enemyId)) {
    // Gather: for its flight, the thrown enemy strips the debuffs off
    // everything it touches and carries them (Doomed ones are copied:
    // nothing cleanses them).
    auto swept = std::make_shared<std::vector<uint32_t>>();
    AbilitySystem* s = &sys;
    for (float at = 100.0f; at <= GATHER_MS; at += 100.0f) {
      sys.schedule(at, [s, enemyId, swept]() {
        Enemy* carrier = s->findEnemy(enemyId);
        if (!carrier) return;
        float cx = carrier->x, cy = carrier->y;
        std::vector<uint32_t> touched;
        s->enemiesInCircle(cx, cy, carrier->radius + GATHER_REACH,
                           [&](Enemy& other) {
                             if (other.id == enemyId) return;
                             if (std::find(swept->begin(), swept->end(),
                                           other.id) != swept->end()) {
                               return;
                             }
                             touched.push_back(other.id);
                           });
        for (uint32_t id : touched) {
          swept->push_back(id);
          ActiveEffects& from = s->effects().mutableEffects(id, true);
          bool doomed = from.hasEffect(EffectType::Doomed);
          std::vector<EffectInstance> pile;
          for (const EffectInstance& e : from.effects) {
            if (copyable(e.type) && e.type != EffectType::Doomed) {
              pile.push_back(e);
            }
          }
          if (pile.empty()) continue;
          Enemy* other = s->findEnemy(id);
          float ox = other ? other->x : cx, oy = other ? other->y : cy;
          if (!doomed) {
            for (const EffectInstance& e : pile) {
              s->effects().removeEffect(id, true, e.type);
            }
          }
          for (const EffectInstance& e : pile) {
            Enemy* to = s->findEnemy(enemyId);
            if (!to) return;
            int before = s->effects().getEnemyEffects(enemyId).getStacks(e.type);
            s->applyToEnemy(
                *to, e.type, e.stacks, e.sourceId,
                e.remainingDuration > 0.0f ? e.remainingDuration : -1.0f);
            to = s->findEnemy(enemyId);
            if (!to) return;
            int after = s->effects().getEnemyEffects(enemyId).getStacks(e.type);
            if (after > before) {
              s->fxEffectVerb(EffectVerb::Spread, e.type, enemyId, true, to->x,
                              to->y, static_cast<float>(before),
                              static_cast<float>(after), id, ox, oy);
            }
          }
        }
      });
    }
  }
}

void onHealDone(AbilitySystem& sys, Player& healer, Player& target,
                float amount) {
  if (amount <= 0.0f || target.isDead()) return;
  uint32_t healerId = healer.id;
  uint32_t targetId = target.id;
  if (healer.hasTalent(Talent::Conduit)) {
    // Conduit: every buff you carry, a stack at a time, until the ally
    // holds as many as you.
    std::vector<EffectInstance> carried;
    for (const EffectInstance& e :
         sys.effects().getPlayerEffects(healerId).effects) {
      if (EffectRegistry::getCategory(e.type) != EffectCategory::Buff ||
          e.type == EffectType::Stealth || e.type == EffectType::Anchored) {
        continue;
      }
      carried.push_back(e);
    }
    for (const EffectInstance& e : carried) {
      Player* ally = sys.findPlayer(targetId);
      if (!ally || ally->isDead()) break;
      int theirs = sys.effects().getPlayerEffects(targetId).getStacks(e.type);
      if (theirs >= e.stacks) continue;
      float ms = e.remainingDuration > 0.0f ? e.remainingDuration : -1.0f;
      int before = theirs;
      sys.applyToPlayer(*ally, e.type, 1, healerId, ms);
      int after = sys.effects().getPlayerEffects(targetId).getStacks(e.type);
      if (after > before) {
        sys.fxEffectVerb(EffectVerb::Apply, e.type, targetId, false, ally->x,
                         ally->y, static_cast<float>(before),
                         static_cast<float>(after), healerId, healer.x,
                         healer.y);
      }
    }
  }
  float& gate = talentTimer(target, Talent::Purifier);
  if (healer.hasTalent(Talent::Purifier) && gate <= 0.0f) {
    // Purifier: the ally's heaviest debuff becomes its opposite buff.
    ActiveEffects& fx = sys.effects().mutableEffects(targetId, false);
    if (fx.hasEffect(EffectType::Doomed)) return;
    const EffectInstance* worst = nullptr;
    for (const EffectInstance& e : fx.effects) {
      const EffectDefinition& def = EffectRegistry::get(e.type);
      if (def.category != EffectCategory::Debuff || !def.hasOpposite ||
          EffectRegistry::getCategory(def.oppositeEffect) !=
              EffectCategory::Buff) {
        continue;
      }
      if (!worst || e.stacks > worst->stacks) worst = &e;
    }
    if (!worst) return;
    EffectType was = worst->type;
    EffectType becomes = EffectRegistry::get(was).oppositeEffect;
    int stacks = worst->stacks;
    gate = PURIFIER_GATE_MS;
    sys.effects().removeEffect(targetId, false, was);
    Player* ally = sys.findPlayer(targetId);
    if (!ally) return;
    sys.applyToPlayer(*ally, becomes, stacks, healerId);
    int after = sys.effects().getPlayerEffects(targetId).getStacks(becomes);
    sys.fxEffectVerb(EffectVerb::Purify, becomes, targetId, false, ally->x,
                     ally->y, static_cast<float>(stacks),
                     static_cast<float>(after), healerId, healer.x, healer.y);
    // ... and a Hex totem's field over them turns into a buff zone (#126).
    sys.enemySystem().purifyHexAt(ally->x, ally->y, healerId);
  }
}

void onPlayerBuffed(AbilitySystem& sys, Player& player, EffectType type,
                    int stacks, int before) {
  (void)sys;
  const EffectDefinition& def = EffectRegistry::get(type);
  int overflow = std::max(0, before + stacks - static_cast<int>(def.maxStacks));
  if (overflow == 0) return;
  if (type == EffectType::Sharpened && player.hasTalent(Talent::Overkill)) {
    // Overkill: Sharpened past its cap is crit damage.
    int& extra = talentCounter(player, Talent::Overkill);
    extra = std::min(OVERKILL_MAX, extra + overflow);
  }
  if (type == EffectType::Empowered && player.hasTalent(Talent::Overclock)) {
    // Overclock: Empowered goes past its cap (the extra lasts as long as
    // Empowered does).
    int& extra = talentCounter(player, Talent::Overclock);
    extra = std::min(OVERCLOCK_EXTRA_EMPOWERED, extra + overflow);
  }
}

void onDamagePrevented(Player& player, float amount) {
  if (amount <= 0.0f || !player.hasTalent(Talent::Retribution)) return;
  float& stored = talentTimer(player, Talent::Retribution);
  stored = std::min(RETRIBUTION_CAP, stored + amount);
}

float critDamageBonus(const Player& player, float critChance) {
  if (!player.hasTalent(Talent::Overkill)) return 0.0f;
  return OVERKILL_CRIT_RATIO * std::max(0.0f, critChance - OVERKILL_CRIT_LINE) +
         OVERKILL_PER_STACK * player.talentCounter[t(Talent::Overkill)];
}

}  // namespace Infusions
