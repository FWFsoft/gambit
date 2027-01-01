// Instance mobs (docs/design/INSTANCE_0.md, INSTANCE_0_PLAN.md): the kits of
// Instance 0's yard, linked pack aggro, line of sight and walking around
// walls. Part of EnemySystem; the shared AI is in EnemySystem.cpp.

#include <algorithm>
#include <cassert>
#include <cmath>
#include <cstring>

#include "AbilitySystem.h"
#include "CollisionSystem.h"
#include "EffectManager.h"
#include "EnemySystem.h"
#include "Ground.h"
#include "HealthLedger.h"
#include "PathFinder.h"

using Arena::InstanceMob;
namespace Inst = Arena::Tuning::Inst;

namespace {
constexpr float BODY_RADIUS = 16.0f;  // against walls (as ENEMY_TERRAIN_RADIUS)
constexpr float PATH_CELL = 40.0f;
constexpr int PATH_BUDGET = 2500;
constexpr float REPLAN_MS = 450.0f;
constexpr float PI = 3.14159265f;
}  // namespace

void EnemySystem::configureInstanceMob(Enemy& enemy, const EnemySpawn& spawn) {
  assert(spawn.mob != InstanceMob::None);
  const Arena::InstanceMobDef& def = Arena::instanceMobDef(spawn.mob);
  enemy.mob = spawn.mob;
  enemy.pack = spawn.pack;
  enemy.pull = spawn.pull;
  enemy.forces = spawn.forces;
  enemy.gate = spawn.gate;
  enemy.ccImmune = def.ccImmune;
  enemy.maxHealth = enemy.health = def.health;
  enemy.damage = def.damage * damageMultiplier;
  enemy.radius *= def.drawScale;
  // Nothing in an instance marches on the ship: the Hulk wears the
  // Behemoth's body, not its orders.
  enemy.targetShip = false;
  enemy.fromRaid = false;
  enemy.detectionRange = instanceAggro * 1.5f;
  std::uniform_real_distribution<float> jitter(0.0f, 1500.0f);
  switch (spawn.mob) {
    case InstanceMob::Thug:
      enemy.packRole = Arena::PackRole::None;
      break;
    case InstanceMob::Enforcer:
      enemy.packRole = Arena::PackRole::None;  // Frenzy, not Crushing Blow
      break;
    case InstanceMob::Hexer:
      enemy.packRole = Arena::PackRole::Hexer;
      enemy.specialMs = Inst::SPIT_EVERY_MS * 0.5f + jitter(rng);
      break;
    case InstanceMob::Hulk:
      enemy.packRole = Arena::PackRole::Brute;  // Crushing Blow
      enemy.specialMs = Inst::BREATH_EVERY_MS * 0.4f + jitter(rng);
      enemy.special2Ms = Inst::BIND_EVERY_MS * 0.5f + jitter(rng);
      break;
    case InstanceMob::Ringleader:
      enemy.packRole = Arena::PackRole::Brute;  // Gut Hook
      enemy.specialMs = Inst::TOLL_EVERY_MS * 0.35f + jitter(rng);
      break;
    case InstanceMob::Pylon:
      enemy.packRole = Arena::PackRole::None;
      enemy.specialMs = Inst::PULSE_EVERY_MS;
      break;
    case InstanceMob::IronJuggernaut:
    case InstanceMob::BroodOverlord:
    case InstanceMob::AltarFiend:
      configureBoss(enemy);
      break;
    // Segments 2 and 3. The two casters run the Hexer's hard cast (the
    // crew kicks it): the Brood Hexer's Venom Bolt, the Chosen's Mass
    // Envenom.
    case InstanceMob::BroodHexer:
      enemy.packRole = Arena::PackRole::Hexer;
      enemy.specialMs = Inst::EVOLVE_EVERY_MS * 0.4f + jitter(rng);
      break;
    case InstanceMob::Chosen:
      enemy.packRole = Arena::PackRole::Hexer;
      enemy.specialMs = Inst::SURGE_EVERY_MS * 0.35f + jitter(rng);
      break;
    case InstanceMob::ChainWarden:
      enemy.packRole = Arena::PackRole::None;
      enemy.specialMs = Inst::BITE_EVERY_MS * 0.4f + jitter(rng);
      enemy.special2Ms = Inst::RATTLE_EVERY_MS * 0.5f + jitter(rng);
      break;
    case InstanceMob::Cutter:
      enemy.packRole = Arena::PackRole::None;
      enemy.specialMs = Inst::LACED_EVERY_MS * 0.5f + jitter(rng);
      break;
    // The Bleeder's kit is in its swing (Bloodletting,
    // EnemySystem::resolveAttack); the rest run in EnemyBoss.cpp or below.
    case InstanceMob::Hatchling:
      // From the map, an egg (it hatches when stepped on or when its pack
      // is pulled); spawnHatchling hatches its own at once.
      enemy.packRole = Arena::PackRole::None;
      enemy.egg = spawn.pack >= 0;
      break;
    case InstanceMob::Bleeder:
    case InstanceMob::Sapper:
    case InstanceMob::CoilSpawn:
    case InstanceMob::Colossus:
    case InstanceMob::Conduit:
      enemy.packRole = Arena::PackRole::None;
      break;
    case InstanceMob::Venomling:
      // The Prisoner's body never fights: give it a claw's reach.
      enemy.packRole = Arena::PackRole::None;
      enemy.attackRange =
          Arena::enemyDef(Arena::EnemyKind::VenoxaridGrunt).attackRange;
      break;
    case InstanceMob::None:
      break;
  }
}

void EnemySystem::engagePack(Enemy& puller, uint32_t playerId) {
  puller.campGuard = false;
  if (playerId != 0) {
    Enemy::ThreatEntry& entry = puller.threatEntry(playerId);
    entry.threat = std::max(entry.threat, 1.0f);
  }
  if (!instance || puller.pack < 0) return;
  for (auto& [id, other] : enemies) {
    if (id == puller.id || other.pack != puller.pack ||
        other.state == EnemyState::Dead || !other.campGuard ||
        other.linkMs >= 0.0f) {
      continue;
    }
    other.linkMs = Inst::LINK_DELAY_MS;
    other.linkTo = playerId;
  }
}

bool EnemySystem::pullInstanceBoss(Arena::InstanceMob mob, uint32_t heroId) {
  for (auto& [id, e] : enemies) {
    if (e.mob != mob || e.state == EnemyState::Dead || !e.campGuard) continue;
    assert(e.isBoss());
    engagePack(e, heroId);
    e.state = EnemyState::Chase;
    e.targetPlayerId = heroId;
    return true;
  }
  return false;
}

void EnemySystem::resetInstanceMobs() {
  for (auto& [id, e] : enemies) {
    if (e.mob == InstanceMob::None || e.state == EnemyState::Dead) continue;
    e.x = e.homeX;
    e.y = e.homeY;
    resetInstanceMob(e);
  }
}

// Back to its camp state: full health, no threat, no stacks. The wipe
// reset sets it home first; a mob that lost every target (evade) walks.
void EnemySystem::resetInstanceMob(Enemy& e) {
  // A Coil Spawn or a Hatchling from the Colossus's spray (no pack) has no
  // camp: a reset puts it back in the ground. An egg's Hatchling goes back
  // to being an egg.
  if (e.mob == InstanceMob::Hatchling && e.pack >= 0) e.egg = true;
  if (e.mob == InstanceMob::CoilSpawn ||
      (e.mob == InstanceMob::Hatchling && e.pack < 0)) {
    e.health = 0.0f;
    e.state = EnemyState::Dead;
    e.deathTime = accumulatedTime;
    e.vx = e.vy = 0.0f;
    return;
  }
  {
    const uint32_t id = e.id;
    const Arena::InstanceMobDef& def = Arena::instanceMobDef(e.mob);
    e.vx = e.vy = 0.0f;
    e.health = e.maxHealth = def.health;
    e.state = EnemyState::Idle;
    e.campGuard = true;
    e.linkMs = -1.0f;
    e.linkTo = 0;
    e.targetPlayerId = 0;
    e.lastHitBy = 0;
    for (Enemy::ThreatEntry& t : e.threatTable) t = Enemy::ThreatEntry{};
    e.tauntMs = 0.0f;
    e.tauntedBy = 0;
    e.frenzy = 0;
    e.special = 0;
    e.evolved = false;
    e.surgeArmed = false;
    e.channeling = false;
    e.hardCast = false;
    e.channelCdMs = -1.0f;
    e.windupMs = 0.0f;
    e.cooldownMs = 500.0f;
    e.swings = 0;
    e.heavyBlow = false;
    e.poise = 0.0f;
    e.poiseBy.clear();
    e.offBalanceMs = 0.0f;
    e.knockMs = e.airMs = 0.0f;
    e.hasWay = false;
    if (e.scriptedBoss()) configureBoss(e);
    if (e.mob == InstanceMob::Colossus) {
      e.boss = Enemy::Boss{};
      e.bound = false;
    }
    if (combat) combat->effects().clearEntity(id, true);
  }
}

bool EnemySystem::lineOfSight(float x0, float y0, float x1, float y1) const {
  if (!combat || !combat->collisionSystem()) return true;
  const TerrainGrid* terrain = combat->collisionSystem()->getTerrain();
  if (!terrain || !terrain->active()) return true;
  const float dx = x1 - x0, dy = y1 - y0;
  const float d = std::sqrt(dx * dx + dy * dy);
  const int n = std::max(1, static_cast<int>(d / Inst::SIGHT_STEP));
  for (int i = 1; i < n; i++) {
    const float t = static_cast<float>(i) / static_cast<float>(n);
    if (terrain->blockedAt(x0 + dx * t, y0 + dy * t)) return false;
  }
  return true;
}

Player* EnemySystem::randomHeroInSight(
    const Enemy& enemy, std::unordered_map<uint32_t, Player>& players,
    float range) {
  std::vector<Player*> seen;
  for (auto& [id, p] : players) {
    if (!p.isAlive() || p.characterId == 0) continue;
    if (distance(p.x, p.y, enemy.x, enemy.y) > range) continue;
    if (!lineOfSight(enemy.x, enemy.y, p.x, p.y)) continue;
    seen.push_back(&p);
  }
  if (seen.empty()) return nullptr;
  std::uniform_int_distribution<size_t> pick(0, seen.size() - 1);
  return seen[pick(rng)];
}

void EnemySystem::steer(Enemy& enemy, float gx, float gy, float deltaTime,
                        float& outX, float& outY) {
  outX = outY = 0.0f;
  const CollisionSystem* solid = combat ? combat->collisionSystem() : nullptr;
  auto towards = [&](float tx, float ty) {
    const float dx = tx - enemy.x, dy = ty - enemy.y;
    const float d = std::sqrt(dx * dx + dy * dy);
    if (d > 0.001f) {
      outX = dx / d;
      outY = dy / d;
    }
  };
  if (!solid) {
    towards(gx, gy);
    return;
  }
  Path::BlockedFn blocked = [solid](float x, float y) {
    return !solid->isPositionValid(x, y, BODY_RADIUS);
  };
  if (Path::clearLine(enemy.x, enemy.y, gx, gy, blocked, PATH_CELL * 0.5f)) {
    enemy.hasWay = false;
    towards(gx, gy);
    return;
  }
  enemy.pathMs -= deltaTime;
  if (enemy.hasWay &&
      distance(enemy.x, enemy.y, enemy.wayX, enemy.wayY) < 24.0f) {
    enemy.pathMs = 0.0f;  // reached the corner: the next one
  }
  if (!enemy.hasWay || enemy.pathMs <= 0.0f) {
    std::vector<Path::Point> way =
        Path::find(enemy.x, enemy.y, gx, gy, blocked, PATH_CELL, PATH_BUDGET);
    enemy.pathMs = REPLAN_MS;
    enemy.hasWay = !way.empty();
    if (enemy.hasWay) {
      enemy.wayX = way.front().x;
      enemy.wayY = way.front().y;
    }
  }
  if (enemy.hasWay) {
    towards(enemy.wayX, enemy.wayY);
  } else {
    towards(gx, gy);  // boxed in: walk straight and slide
  }
}

void EnemySystem::acidSplash(const Enemy& thug) {
  if (!combat) return;
  AbilitySystem::Zone pool;
  pool.fromEnemy = true;
  pool.ownerId = thug.id;
  pool.x = thug.x;
  pool.y = thug.y;
  pool.radius = Inst::ACID_RADIUS;
  pool.lifeMs = Inst::ACID_MS;
  pool.tickMs = 500.0f;
  pool.theme = VfxTheme::Poison;
  pool.variant = 1;
  pool.dangerName = "Acid Splash";
  AbilitySystem* sys = combat;
  const uint32_t owner = thug.id;
  const float tick = Inst::ACID_DPS * 0.5f * damageMultiplier;
  pool.onPlayerTick = [sys, owner, tick](AbilitySystem::Zone&, Player& victim) {
    sys->damagePlayer(victim, tick, owner, DamageFlag::Dot);
  };
  combat->spawnZone(pool);
}

bool EnemySystem::updateInstanceMob(
    Enemy& enemy, std::unordered_map<uint32_t, Player>& players,
    float deltaTime, bool canAct) {
  // A packmate was pulled: join it.
  if (enemy.linkMs >= 0.0f) {
    enemy.linkMs -= deltaTime;
    if (enemy.linkMs < 0.0f && enemy.campGuard) {
      auto hero = players.find(enemy.linkTo);
      const bool alive = hero != players.end() && hero->second.isAlive();
      engagePack(enemy, alive ? enemy.linkTo : 0);
    }
  }
  // Any crowd control clears an Enforcer's Frenzy; each stack speeds its
  // recovery between swings.
  if (!canAct || enemy.airborne() ||
      (enemy.knockMs > 0.0f && !enemy.knockSoft)) {
    enemy.frenzy = 0;
  }
  if (enemy.mob == InstanceMob::Enforcer && enemy.frenzy > 0 &&
      enemy.cooldownMs > 0.0f) {
    enemy.cooldownMs = std::max(
        0.0f, enemy.cooldownMs - deltaTime * Inst::FRENZY_STEP * enemy.frenzy);
  }

  // The Hex Pylon: a fixture. It pulses on whoever is near, pulled or not.
  if (enemy.mob == InstanceMob::Pylon) {
    enemy.vx = enemy.vy = 0.0f;
    enemy.state = EnemyState::Idle;
    enemy.netFlags2 |= EnemyFlags2::HexPlanted;
    // Whoever stands in its pulse is who it is fighting (so the crew and
    // the HUD see it as part of the fight).
    enemy.targetPlayerId = 0;
    float nearest = Inst::PULSE_RADIUS;
    for (const auto& [id, p] : players) {
      if (!p.isAlive() || p.characterId == 0) continue;
      const float d = Ground::dist(p.x, p.y, enemy.x, enemy.y);
      if (d < nearest) {
        nearest = d;
        enemy.targetPlayerId = id;
      }
    }
    if (enemy.targetPlayerId != 0) enemy.state = EnemyState::Chase;
    enemy.specialMs -= deltaTime;
    auto heroesInPulse = [&]() {
      int n = 0;
      for (const auto& [id, p] : players) {
        if (!p.isAlive() || p.characterId == 0) continue;
        if (Ground::dist(p.x, p.y, enemy.x, enemy.y) <= Inst::PULSE_RADIUS) n++;
      }
      return n;
    };
    if (enemy.special == 3) {
      // Charging: a ring on the ground, then the hit.
      enemy.state = EnemyState::Attack;
      enemy.specialWindMs -= deltaTime;
      enemy.windupMs = std::max(0.0f, enemy.specialWindMs);
      if (enemy.specialWindMs > 0.0f) return true;
      enemy.special = 0;
      enemy.state = EnemyState::Idle;
      enemy.specialMs = Inst::PULSE_EVERY_MS;
      HealthLedger::DangerScope danger(enemy.dangerId);
      enemy.dangerId = 0;
      bool anyone = false;
      for (auto& [id, p] : players) {
        if (!p.isAlive() || p.characterId == 0) continue;
        if (Ground::dist(p.x, p.y, enemy.x, enemy.y) > Inst::PULSE_RADIUS)
          continue;
        anyone = true;
        if (combat) {
          combat->damagePlayer(p, Inst::PULSE_DAMAGE * damageMultiplier,
                               enemy.id, DamageFlag::Dot);
        }
      }
      if (anyone && combat) {
        combat->fxRing(enemy.x, enemy.y, Inst::PULSE_RADIUS, VfxTheme::Shadow);
        enemy.specialsLanded++;
      }
    } else if (enemy.specialMs <= 0.0f && heroesInPulse() > 0) {
      // Reach is a circle no one can walk out of in time: noted as a danger
      // (so recaps name it) but not as a shape for the pilots to flee.
      enemy.special = 3;
      enemy.specialWindMs = Inst::PULSE_WINDUP_MS;
      enemy.windupMs = enemy.windupTotalMs = Inst::PULSE_WINDUP_MS;
      HealthLedger::Danger pulse;
      pulse.enemyId = enemy.id;
      pulse.mechanic = "Unstable Pulse";
      pulse.x = enemy.x;
      pulse.y = enemy.y;
      pulse.radius = Inst::PULSE_RADIUS;
      pulse.windupMs = Inst::PULSE_WINDUP_MS;
      enemy.dangerId = HealthLedger::noteDanger(pulse);
      if (combat) {
        combat->fxTelegraphCircle(enemy.x, enemy.y, Inst::PULSE_RADIUS,
                                  Inst::PULSE_WINDUP_MS, VfxTheme::Shadow);
      }
    }
    return true;
  }

  // An egg: it sits until a hero steps on it or its pack is pulled.
  if (enemy.egg) {
    enemy.vx = enemy.vy = 0.0f;
    enemy.state = EnemyState::Idle;
    enemy.targetPlayerId = 0;
    uint32_t stepper = 0;
    for (const auto& [id, p] : players) {
      if (p.isAlive() && p.characterId != 0 &&
          distance(p.x, p.y, enemy.x, enemy.y) <= Inst::EGG_STEP_RADIUS) {
        stepper = id;
      }
    }
    if (enemy.campGuard && stepper == 0) return true;
    // Hatch: Nascent Hunger fixes it on a random hero.
    enemy.egg = false;
    enemy.campGuard = false;
    Player* first = randomHeroInSight(enemy, players, 3000.0f);
    enemy.fixateId = stepper != 0 ? stepper : (first ? first->id : 0);
    if (enemy.fixateId != 0) enemy.threatEntry(enemy.fixateId).threat = 1e6f;
    if (combat) combat->fxBurst(enemy.x, enemy.y, 50.0f, VfxTheme::Poison);
    return true;
  }
  // A Coil Spawn or a Hatchling (Nascent Hunger) goes for the hero it is
  // fixed on (another if they fell).
  if (enemy.mob == InstanceMob::CoilSpawn ||
      enemy.mob == InstanceMob::Hatchling) {
    auto fixed = players.find(enemy.fixateId);
    if (fixed == players.end() || !fixed->second.isAlive()) {
      Player* next = randomHeroInSight(enemy, players, 3000.0f);
      enemy.fixateId = next ? next->id : 0;
    }
    if (enemy.fixateId != 0) {
      Enemy::ThreatEntry& t = enemy.threatEntry(enemy.fixateId);
      t.threat = std::max(t.threat, 1e6f);
    }
  }

  // A Conduit Pylon: a fixture that binds the Colossus (updateColossus).
  // Whoever is near is who it is fighting, so the crew sees it.
  if (enemy.mob == InstanceMob::Conduit) {
    enemy.vx = enemy.vy = 0.0f;
    enemy.state = EnemyState::Idle;
    enemy.netFlags2 |= EnemyFlags2::HexPlanted;
    enemy.targetPlayerId = 0;
    if (enemy.campGuard) return true;
    float nearest = 1200.0f;
    for (const auto& [id, p] : players) {
      if (!p.isAlive() || p.characterId == 0) continue;
      const float d = distance(p.x, p.y, enemy.x, enemy.y);
      if (d < nearest) {
        nearest = d;
        enemy.targetPlayerId = id;
      }
    }
    if (enemy.targetPlayerId != 0) enemy.state = EnemyState::Chase;
    return true;
  }
  if (enemy.mob == InstanceMob::Colossus &&
      updateColossus(enemy, players, deltaTime, canAct)) {
    return true;
  }

  if (enemy.campGuard) return false;  // not pulled yet: the shared AI waits
  // The bosses run their own fights (EnemyBoss.cpp); the shared AI walks
  // and swings for them.
  if (enemy.mob == InstanceMob::BroodOverlord) {
    return updateOverlord(enemy, players, deltaTime);
  }
  if (enemy.mob == InstanceMob::AltarFiend) {
    return updateAltarFiend(enemy, players, deltaTime, canAct);
  }
  if (enemy.scriptedBoss()) return updateJuggernaut(enemy, players, deltaTime);
  if (canAct) {
    enemy.specialMs -= deltaTime;
    enemy.special2Ms -= deltaTime;
  }
  Player* target = nullptr;
  {
    auto it = players.find(enemy.targetPlayerId);
    if (it != players.end() && it->second.isAlive()) target = &it->second;
  }

  // Winding up a special: it stands and finishes it. Crowd control stops
  // it, unless the mob is immune or it is Toxic Surge (nothing stops that).
  if (enemy.special != 0) {
    if (!canAct && !enemy.ccImmune && enemy.special != 6) {
      enemy.special = 0;
      enemy.surgeArmed = false;
      enemy.tell.active = false;
      enemy.dangerId = 0;
      enemy.state = EnemyState::Chase;
      return false;
    }
    enemy.vx = enemy.vy = 0.0f;
    enemy.state = EnemyState::Attack;
    // The channels tick once a second of their run.
    const float before = enemy.windupTotalMs - enemy.specialWindMs;
    enemy.specialWindMs -= deltaTime;
    const float after = enemy.windupTotalMs - enemy.specialWindMs;
    enemy.windupMs = std::max(0.0f, enemy.specialWindMs);
    if (enemy.special == 2 || enemy.special == 3 || enemy.special == 5 ||
        enemy.special == 6 || enemy.special == 7) {
      enemy.netFlags2 |= EnemyFlags2::Channeling;
    }
    if ((enemy.special == 5 || enemy.special == 6) &&
        std::floor(after / 1000.0f) > std::floor(before / 1000.0f)) {
      channelTick(enemy, players, after >= enemy.windupTotalMs);
    }
    if (enemy.specialWindMs > 0.0f) return true;
    const uint8_t which = enemy.special;
    enemy.special = 0;
    HealthLedger::DangerScope danger(enemy.dangerId);
    enemy.dangerId = 0;
    enemy.tell.active = false;
    enemy.state = EnemyState::Chase;
    enemy.cooldownMs = std::max(enemy.cooldownMs, 600.0f);
    if (!combat) return true;
    enemy.specialsLanded++;
    if (which == 1) {
      // Sweeping Breath: the cone it aimed when it began.
      const float dirX = std::cos(enemy.faceAngle);
      const float dirY = std::sin(enemy.faceAngle);
      const float damage = Inst::BREATH_DAMAGE * damageMultiplier;
      const uint32_t self = enemy.id;
      combat->fxCone(enemy.x, enemy.y, dirX, dirY, Inst::BREATH_RANGE,
                     Inst::BREATH_HALF_DEG * 2.0f, VfxTheme::Poison);
      combat->playersInCone(enemy.x, enemy.y, dirX, dirY, Inst::BREATH_RANGE,
                            Inst::BREATH_HALF_DEG, [&](Player& victim) {
                              combat->damagePlayer(victim, damage, self);
                            });
    } else if (which == 3) {
      // Evolve went through: the next Venom Bolt hits every hero.
      enemy.evolved = true;
      combat->fxRing(enemy.x, enemy.y, 140.0f, VfxTheme::Poison);
    } else if (which == 7) {
      // A Coil Spawn's Toxic Atrophy went through: every hero.
      combat->fxRing(enemy.x, enemy.y, 500.0f, VfxTheme::Poison);
      for (auto& [id, p] : players) {
        if (!p.isAlive() || p.characterId == 0) continue;
        combat->damagePlayer(p, Inst::OVL_SPAWN_CAST_DAMAGE * damageMultiplier,
                             enemy.id);
        if (p.isAlive()) {
          combat->applyToPlayer(p, EffectType::Poison, 1, enemy.id);
        }
      }
    } else if (which == 4) {
      // Corrosive Bite: on whoever it bit at, if they stayed in reach.
      if (target && Ground::dist(target->x, target->y, enemy.x, enemy.y) <=
                        Inst::BITE_RANGE + 40.0f) {
        combat->fxBurst(target->x, target->y, 60.0f, VfxTheme::Poison);
        combat->damagePlayer(*target, Inst::BITE_DAMAGE * damageMultiplier,
                             enemy.id, DamageFlag::Melee);
      } else {
        enemy.specialsLanded--;
      }
    } else if (which == 2) {
      // Blood Toll: every hero in reach, and a healing absorb on each.
      combat->fxRing(enemy.x, enemy.y, Inst::TOLL_RANGE, VfxTheme::Blood);
      for (auto& [id, p] : players) {
        if (!p.isAlive() || p.characterId == 0) continue;
        if (Ground::dist(p.x, p.y, enemy.x, enemy.y) > Inst::TOLL_RANGE)
          continue;
        combat->fxBurst(p.x, p.y, 40.0f, VfxTheme::Blood);
        const float dealt = combat->damagePlayer(
            p, Inst::TOLL_DAMAGE * damageMultiplier, enemy.id);
        if (dealt > 0.0f || p.isAlive()) p.healAbsorb += Inst::TOLL_ABSORB;
      }
    }
    return true;
  }
  if (!canAct || enemy.state == EnemyState::Attack) return false;

  switch (enemy.mob) {
    case InstanceMob::Hexer: {
      // Spit: a bolt at a random hero it can see, between volleys.
      if (enemy.specialMs > 0.0f || enemy.channeling || !combat) break;
      Player* victim = randomHeroInSight(enemy, players, Inst::SPIT_RANGE);
      if (!victim) break;
      enemy.specialMs = Inst::SPIT_EVERY_MS;
      const float dx = victim->x - enemy.x, dy = victim->y - enemy.y;
      const float d = std::max(1.0f, std::sqrt(dx * dx + dy * dy));
      AbilitySystem::Projectile shot;
      shot.fromEnemy = true;
      shot.ownerId = enemy.id;
      shot.x = enemy.x + dx / d * 20.0f;
      shot.y = enemy.y + dy / d * 20.0f;
      shot.vx = dx / d * 460.0f;
      shot.vy = dy / d * 460.0f;
      shot.radius = 13.0f;
      shot.lifeMs = Inst::SPIT_RANGE / 460.0f * 1000.0f + 200.0f;
      shot.theme = VfxTheme::Poison;
      AbilitySystem* sys = combat;
      const float damage = Inst::SPIT_DAMAGE * damageMultiplier;
      const uint32_t self = enemy.id;
      shot.onHitPlayer = [sys, damage, self](AbilitySystem::Projectile&,
                                             Player& hit) {
        sys->damagePlayer(hit, damage, self);
      };
      combat->spawnProjectile(shot);
      enemy.specialsLanded++;
      break;
    }
    case InstanceMob::Hulk: {
      if (enemy.special2Ms <= 0.0f && combat) {
        // Binding Spit: roots heroes it can see (a dispel frees them).
        enemy.special2Ms = Inst::BIND_EVERY_MS;
        std::vector<uint32_t> hit;
        for (int i = 0; i < Inst::BIND_TARGETS * 3 &&
                        static_cast<int>(hit.size()) < Inst::BIND_TARGETS;
             i++) {
          Player* victim = randomHeroInSight(enemy, players, Inst::BIND_RANGE);
          if (!victim) break;
          if (std::find(hit.begin(), hit.end(), victim->id) != hit.end()) {
            continue;
          }
          hit.push_back(victim->id);
          combat->fxTether(enemy.x, enemy.y, victim->x, victim->y, 500.0f,
                           VfxTheme::Poison);
          combat->applyToPlayer(*victim, EffectType::Snared, 1, enemy.id,
                                Inst::BIND_MS);
        }
        if (!hit.empty()) enemy.specialsLanded++;
      }
      if (enemy.specialMs <= 0.0f && target &&
          Ground::dist(target->x, target->y, enemy.x, enemy.y) <=
              Inst::BREATH_RANGE + 60.0f) {
        // Sweeping Breath: a wide cone where it faces its target.
        enemy.specialMs = Inst::BREATH_EVERY_MS;
        enemy.special = 1;
        enemy.specialWindMs = Inst::BREATH_WINDUP_MS;
        enemy.windupMs = enemy.windupTotalMs = Inst::BREATH_WINDUP_MS;
        enemy.faceAngle = std::atan2(target->y - enemy.y, target->x - enemy.x);
        enemy.state = EnemyState::Attack;
        enemy.vx = enemy.vy = 0.0f;
        if (combat) {
          combat->fxTelegraphCone(enemy.x, enemy.y, std::cos(enemy.faceAngle),
                                  std::sin(enemy.faceAngle), Inst::BREATH_RANGE,
                                  Inst::BREATH_HALF_DEG,
                                  Inst::BREATH_WINDUP_MS);
        }
        noteTelegraph(enemy, "Sweeping Breath", enemy.x, enemy.y,
                      std::cos(enemy.faceAngle), std::sin(enemy.faceAngle),
                      Inst::BREATH_RANGE, Inst::BREATH_HALF_DEG,
                      Inst::BREATH_WINDUP_MS, false);
        return true;
      }
      break;
    }
    case InstanceMob::Ringleader: {
      if (enemy.specialMs > 0.0f) break;
      bool anyone = false;
      for (const auto& [id, p] : players) {
        if (p.isAlive() && p.characterId != 0 &&
            Ground::dist(p.x, p.y, enemy.x, enemy.y) <= Inst::TOLL_RANGE) {
          anyone = true;
        }
      }
      if (!anyone) break;
      enemy.specialMs = Inst::TOLL_EVERY_MS;
      enemy.special = 2;
      enemy.specialWindMs = Inst::TOLL_CAST_MS;
      enemy.windupMs = enemy.windupTotalMs = Inst::TOLL_CAST_MS;
      enemy.state = EnemyState::Attack;
      enemy.vx = enemy.vy = 0.0f;
      if (combat) {
        // Drawn at its real reach: every hero in TOLL_RANGE is hit. It
        // used to draw 120 and hit 900, so it read as a dodge.
        combat->fxTelegraphCircle(enemy.x, enemy.y, Inst::TOLL_RANGE,
                                  Inst::TOLL_CAST_MS, VfxTheme::Blood);
      }
      noteTelegraph(enemy, "Blood Toll", enemy.x, enemy.y, 0, 0,
                    Inst::TOLL_RANGE, 180.0f, Inst::TOLL_CAST_MS, false);
      return true;
    }
    case InstanceMob::CoilSpawn: {
      // Three of the five cast Toxic Atrophy: a soft channel (a kick or any
      // crowd control stops it).
      if (!enemy.spawnCaster || enemy.specialMs > 0.0f) break;
      enemy.specialMs = Inst::OVL_SPAWN_CAST_EVERY_MS;
      startSpecial(enemy, 7, Inst::OVL_SPAWN_CAST_MS);
      if (combat) {
        combat->fxTelegraphCircle(enemy.x, enemy.y, 70.0f,
                                  Inst::OVL_SPAWN_CAST_MS, VfxTheme::Poison);
      }
      noteTelegraph(enemy, "Toxic Atrophy (Spawn)", enemy.x, enemy.y, 0, 0,
                    6000.0f, 180.0f, Inst::OVL_SPAWN_CAST_MS, false);
      return true;
    }
    case InstanceMob::BroodHexer: {
      // Evolve: a soft channel between bolts. Not while a cast is up, and
      // not twice before the evolved bolt goes off.
      if (enemy.specialMs > 0.0f || enemy.channeling || enemy.evolved ||
          enemy.interruptedMs > 0.0f) {
        break;
      }
      if (!randomHeroInSight(enemy, players, Inst::BOLT_RANGE)) break;
      enemy.specialMs = Inst::EVOLVE_EVERY_MS;
      startSpecial(enemy, 3, Inst::EVOLVE_MS);
      if (combat) {
        combat->fxTelegraphCircle(enemy.x, enemy.y, 80.0f, Inst::EVOLVE_MS,
                                  VfxTheme::Poison);
      }
      return true;
    }
    case InstanceMob::ChainWarden: {
      if (enemy.special2Ms <= 0.0f) {
        bool anyone = false;
        for (const auto& [id, p] : players) {
          if (p.isAlive() && p.characterId != 0 &&
              Ground::dist(p.x, p.y, enemy.x, enemy.y) <= Inst::RATTLE_RANGE) {
            anyone = true;
          }
        }
        if (anyone) {
          // Rattle Chains: four seconds of hits on every hero in reach.
          enemy.special2Ms = Inst::RATTLE_EVERY_MS;
          startSpecial(enemy, 5, Inst::RATTLE_MS);
          if (combat) {
            combat->fxTelegraphCircle(enemy.x, enemy.y, 120.0f, Inst::RATTLE_MS,
                                      VfxTheme::Shadow);
          }
          noteTelegraph(enemy, "Rattle Chains", enemy.x, enemy.y, 0, 0,
                        Inst::RATTLE_RANGE, 180.0f, 1000.0f, false);
          return true;
        }
      }
      if (enemy.specialMs <= 0.0f && target &&
          Ground::dist(target->x, target->y, enemy.x, enemy.y) <=
              Inst::BITE_RANGE) {
        // Corrosive Bite: a heavy hit on its target, wound up.
        enemy.specialMs = Inst::BITE_EVERY_MS;
        enemy.faceAngle = std::atan2(target->y - enemy.y, target->x - enemy.x);
        startSpecial(enemy, 4, Inst::BITE_WINDUP_MS);
        const float dx = std::cos(enemy.faceAngle);
        const float dy = std::sin(enemy.faceAngle);
        if (combat) {
          combat->fxTelegraphCone(enemy.x, enemy.y, dx, dy, Inst::BITE_RANGE,
                                  40.0f, Inst::BITE_WINDUP_MS);
        }
        noteTelegraph(enemy, "Corrosive Bite", enemy.x, enemy.y, dx, dy,
                      Inst::BITE_RANGE, 40.0f, Inst::BITE_WINDUP_MS, false);
        return true;
      }
      break;
    }
    case InstanceMob::Cutter: {
      // Laced Edge: a cut on a random hero in reach, between swings.
      if (enemy.specialMs > 0.0f || !combat) break;
      Player* victim = randomHeroInSight(enemy, players, Inst::LACED_RANGE);
      if (!victim) break;
      enemy.specialMs = Inst::LACED_EVERY_MS;
      combat->fxDashTrail(enemy.x, enemy.y, victim->x, victim->y,
                          VfxTheme::Blood);
      combat->fxBurst(victim->x, victim->y, 40.0f, VfxTheme::Blood);
      const float dealt = combat->damagePlayer(
          *victim, Inst::LACED_DAMAGE * damageMultiplier, enemy.id);
      if (dealt > 0.0f) {
        combat->applyToPlayer(*victim, EffectType::Wound, Inst::LACED_WOUND,
                              enemy.id);
      }
      enemy.specialsLanded++;
      break;
    }
    case InstanceMob::Chosen: {
      // Toxic Surge: five seconds, lines sweeping out and pulses.
      if (enemy.specialMs > 0.0f || enemy.channeling ||
          enemy.interruptedMs > 0.0f) {
        break;
      }
      if (!randomHeroInSight(enemy, players, Inst::SURGE_RANGE)) break;
      enemy.specialMs = Inst::SURGE_EVERY_MS;
      startSpecial(enemy, 6, Inst::SURGE_MS);
      std::uniform_real_distribution<float> turn(0.0f, 2.0f * PI);
      enemy.surgeAngle = turn(rng);
      armSurge(enemy);
      return true;
    }
    default:
      break;
  }
  return false;
}

void EnemySystem::startSpecial(Enemy& enemy, uint8_t which, float ms) {
  enemy.special = which;
  enemy.specialWindMs = ms;
  enemy.windupMs = enemy.windupTotalMs = ms;
  enemy.state = EnemyState::Attack;
  enemy.vx = enemy.vy = 0.0f;
}

// Toxic Surge's next lines: drawn now, they land a second later.
void EnemySystem::armSurge(Enemy& enemy) {
  enemy.surgeArmed = true;
  // They land from here, where they are drawn, even if the Chosen drifts
  // while it channels: a player who steps out of the drawn line is safe.
  enemy.surgeX = enemy.x;
  enemy.surgeY = enemy.y;
  const float halfDeg =
      std::atan2(Inst::SURGE_LINE_HALF_WIDTH, Inst::SURGE_LINE_LENGTH) *
      180.0f / PI;
  for (int i = 0; i < Inst::SURGE_LINES; i++) {
    const float a = enemy.surgeAngle + i * 2.0f * PI / Inst::SURGE_LINES;
    const float dx = std::cos(a), dy = std::sin(a);
    if (combat) {
      combat->fxTelegraphCone(enemy.x, enemy.y, dx, dy, Inst::SURGE_LINE_LENGTH,
                              halfDeg, 1000.0f);
    }
  }
  // Each line is its own Danger, a band as the hit test below is, so a hit
  // is judged against the line that landed it. Judged against the first
  // line as a thin cone, most hits read as walk-ins. The mob holds one
  // tell: noted last, the first line stands for all.
  static_assert(Inst::SURGE_LINES <= 3, "Enemy::surgeDangers holds three");
  for (int i = Inst::SURGE_LINES - 1; i >= 0; i--) {
    const float a = enemy.surgeAngle + i * 2.0f * PI / Inst::SURGE_LINES;
    noteTelegraph(enemy, "Toxic Surge", enemy.x, enemy.y, std::cos(a),
                  std::sin(a), Inst::SURGE_LINE_LENGTH, halfDeg, 1000.0f, false,
                  Inst::SURGE_LINE_HALF_WIDTH);
    enemy.surgeDangers[i] = enemy.dangerId;
  }
}

// A second of Rattle Chains or Toxic Surge.
void EnemySystem::channelTick(Enemy& enemy,
                              std::unordered_map<uint32_t, Player>& players,
                              bool last) {
  if (!combat) return;
  if (enemy.special == 5) {
    HealthLedger::DangerScope danger(enemy.dangerId);
    combat->fxRing(enemy.x, enemy.y, Inst::RATTLE_RANGE, VfxTheme::Shadow);
    for (auto& [id, p] : players) {
      if (!p.isAlive() || p.characterId == 0) continue;
      if (Ground::dist(p.x, p.y, enemy.x, enemy.y) > Inst::RATTLE_RANGE)
        continue;
      combat->damagePlayer(p, Inst::RATTLE_DAMAGE * damageMultiplier, enemy.id,
                           DamageFlag::Dot);
    }
    if (!last) {
      noteTelegraph(enemy, "Rattle Chains", enemy.x, enemy.y, 0, 0,
                    Inst::RATTLE_RANGE, 180.0f, 1000.0f, false);
    }
    return;
  }
  assert(enemy.special == 6);
  // The pulse: no dodging it, only healing through it.
  combat->fxRing(enemy.x, enemy.y, Inst::SURGE_RANGE, VfxTheme::Poison);
  for (auto& [id, p] : players) {
    if (!p.isAlive() || p.characterId == 0) continue;
    if (Ground::dist(p.x, p.y, enemy.x, enemy.y) > Inst::SURGE_RANGE) continue;
    combat->damagePlayer(p, Inst::SURGE_PULSE * damageMultiplier, enemy.id,
                         DamageFlag::Dot);
  }
  // The lines drawn a second ago land.
  if (enemy.surgeArmed) {
    enemy.dangerId = 0;
    enemy.tell.active = false;
    for (int i = 0; i < Inst::SURGE_LINES; i++) {
      HealthLedger::DangerScope danger(enemy.surgeDangers[i]);
      const float a = enemy.surgeAngle + i * 2.0f * PI / Inst::SURGE_LINES;
      const float dx = std::cos(a), dy = std::sin(a);
      const Ground::Vec far = Ground::along(dx, dy, Inst::SURGE_LINE_LENGTH);
      const float ex = enemy.surgeX + far.x, ey = enemy.surgeY + far.y;
      combat->fxBeam(enemy.surgeX, enemy.surgeY, ex, ey,
                     Inst::SURGE_LINE_HALF_WIDTH * 2.0f, 300.0f,
                     VfxTheme::Poison);
      for (auto& [id, p] : players) {
        if (!p.isAlive() || p.characterId == 0) continue;
        if (!Ground::inBand(enemy.surgeX, enemy.surgeY, dx, dy,
                            Inst::SURGE_LINE_LENGTH,
                            Inst::SURGE_LINE_HALF_WIDTH, p.x, p.y)) {
          continue;
        }
        combat->damagePlayer(p, Inst::SURGE_LINE_DAMAGE * damageMultiplier,
                             enemy.id);
      }
    }
    enemy.surgeArmed = false;
  }
  if (last) return;
  enemy.surgeAngle += Inst::SURGE_TURN_DEG * PI / 180.0f;
  armSurge(enemy);
}

void EnemySystem::venomBursts(std::unordered_map<uint32_t, Player>& players) {
  for (const Burst& b : pendingBursts) {
    if (!combat) break;
    combat->fxRing(b.x, b.y, Inst::BURST_RANGE, VfxTheme::Poison);
    for (auto& [id, p] : players) {
      if (!p.isAlive() || p.characterId == 0) continue;
      if (Ground::dist(p.x, p.y, b.x, b.y) > Inst::BURST_RANGE) continue;
      combat->damagePlayer(p, Inst::BURST_DAMAGE * damageMultiplier, b.id,
                           DamageFlag::Dot);
    }
  }
  pendingBursts.clear();
}

void EnemySystem::bloodPuddle(Enemy& bleeder, const Player& victim) {
  if (!combat || bleeder.special2Ms > 0.0f) return;
  // Clean floor between puddles (Inst::BLOOD_GAP), so a way out of one
  // always exists that does not cross the next.
  const float apart = 2.0f * Inst::BLOOD_RADIUS + Inst::BLOOD_GAP;
  for (const AbilitySystem::Zone& z : combat->allZones()) {
    if (z.dangerName == nullptr ||
        std::strcmp(z.dangerName, "Bloodletting") != 0) {
      continue;
    }
    if (distance(z.x, z.y, victim.x, victim.y) < apart) return;
  }
  bleeder.special2Ms = Inst::BLOOD_EVERY_MS;
  AbilitySystem::Zone pool;
  pool.fromEnemy = true;
  pool.ownerId = bleeder.id;
  pool.x = victim.x;
  pool.y = victim.y;
  pool.radius = Inst::BLOOD_RADIUS;
  pool.lifeMs = Inst::BLOOD_MS;
  pool.tickMs = 500.0f;
  pool.theme = VfxTheme::Blood;
  pool.variant = 1;
  pool.dangerName = "Bloodletting";
  AbilitySystem* sys = combat;
  const uint32_t owner = bleeder.id;
  const float tick = Inst::BLOOD_DPS * 0.5f * damageMultiplier;
  pool.onPlayerTick = [sys, owner, tick](AbilitySystem::Zone&, Player& p) {
    sys->damagePlayer(p, tick, owner, DamageFlag::Dot);
  };
  combat->spawnZone(pool);
  bleeder.specialsLanded++;
}
