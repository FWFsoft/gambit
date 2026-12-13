// Instance mobs (docs/design/INSTANCE_0.md, INSTANCE_0_PLAN.md): the kits of
// Instance 0's yard, linked pack aggro, line of sight and walking around
// walls. Part of EnemySystem; the shared AI is in EnemySystem.cpp.

#include <algorithm>
#include <cassert>
#include <cmath>

#include "AbilitySystem.h"
#include "CollisionSystem.h"
#include "EffectManager.h"
#include "EnemySystem.h"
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
      configureBoss(enemy);
      break;
    // Segments 2 and 3: plain stand-ins (no kits yet). The melee ones walk
    // in and swing, the casters (Brood Hexer, Altar Chosen) keep their
    // range and throw the body's bolt. Bosses 2 and 3 fight in melee.
    case InstanceMob::BroodHexer:
    case InstanceMob::ChainWarden:
    case InstanceMob::Bleeder:
    case InstanceMob::Hatchling:
    case InstanceMob::CoilSpawn:
    case InstanceMob::Cutter:
    case InstanceMob::Chosen:
    case InstanceMob::Colossus:
    case InstanceMob::Conduit:
    case InstanceMob::BroodOverlord:
    case InstanceMob::AltarFiend:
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
  if (enemy.hasWay && distance(enemy.x, enemy.y, enemy.wayX, enemy.wayY) < 24.0f) {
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
  if (!canAct || enemy.airborne() || (enemy.knockMs > 0.0f && !enemy.knockSoft)) {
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
      const float d = distance(p.x, p.y, enemy.x, enemy.y);
      if (d < nearest) {
        nearest = d;
        enemy.targetPlayerId = id;
      }
    }
    if (enemy.targetPlayerId != 0) enemy.state = EnemyState::Chase;
    enemy.specialMs -= deltaTime;
    if (enemy.specialMs <= 0.0f) {
      enemy.specialMs = Inst::PULSE_EVERY_MS;
      bool anyone = false;
      // No warning: the pylon and its reach are always there to see.
      HealthLedger::Danger pulse;
      pulse.enemyId = enemy.id;
      pulse.mechanic = "Unstable Pulse";
      pulse.x = enemy.x;
      pulse.y = enemy.y;
      pulse.radius = Inst::PULSE_RADIUS;
      HealthLedger::DangerScope danger(HealthLedger::noteDanger(pulse));
      for (auto& [id, p] : players) {
        if (!p.isAlive() || p.characterId == 0) continue;
        if (distance(p.x, p.y, enemy.x, enemy.y) > Inst::PULSE_RADIUS) continue;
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
    }
    return true;
  }

  if (enemy.campGuard) return false;  // not pulled yet: the shared AI waits
  // Boss 1 runs its own fight (EnemyBoss.cpp); the shared AI walks and
  // swings for it. Bosses 2 and 3 have no script yet: the shared AI is
  // their whole fight.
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

  // Winding up a special: it stands and finishes it.
  if (enemy.special != 0) {
    if (!canAct && !enemy.ccImmune) {
      enemy.special = 0;
      enemy.state = EnemyState::Chase;
      return false;
    }
    enemy.vx = enemy.vy = 0.0f;
    enemy.state = EnemyState::Attack;
    enemy.specialWindMs -= deltaTime;
    enemy.windupMs = std::max(0.0f, enemy.specialWindMs);
    if (enemy.special == 2) enemy.netFlags2 |= EnemyFlags2::Channeling;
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
    } else if (which == 2) {
      // Blood Toll: every hero in reach, and a healing absorb on each.
      combat->fxRing(enemy.x, enemy.y, Inst::TOLL_RANGE, VfxTheme::Blood);
      for (auto& [id, p] : players) {
        if (!p.isAlive() || p.characterId == 0) continue;
        if (distance(p.x, p.y, enemy.x, enemy.y) > Inst::TOLL_RANGE) continue;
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
          distance(target->x, target->y, enemy.x, enemy.y) <=
              Inst::BREATH_RANGE + 60.0f) {
        // Sweeping Breath: a wide cone where it faces its target.
        enemy.specialMs = Inst::BREATH_EVERY_MS;
        enemy.special = 1;
        enemy.specialWindMs = Inst::BREATH_WINDUP_MS;
        enemy.windupMs = enemy.windupTotalMs = Inst::BREATH_WINDUP_MS;
        enemy.faceAngle =
            std::atan2(target->y - enemy.y, target->x - enemy.x);
        enemy.state = EnemyState::Attack;
        enemy.vx = enemy.vy = 0.0f;
        if (combat) {
          combat->fxTelegraphCone(enemy.x, enemy.y, std::cos(enemy.faceAngle),
                                  std::sin(enemy.faceAngle), Inst::BREATH_RANGE,
                                  Inst::BREATH_HALF_DEG, Inst::BREATH_WINDUP_MS);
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
            distance(p.x, p.y, enemy.x, enemy.y) <= Inst::TOLL_RANGE) {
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
        combat->fxTelegraphCircle(enemy.x, enemy.y, 120.0f, Inst::TOLL_CAST_MS,
                                  VfxTheme::Blood);
      }
      // It hits every hero in TOLL_RANGE, not the drawn circle.
      noteTelegraph(enemy, "Blood Toll", enemy.x, enemy.y, 0, 0,
                    Inst::TOLL_RANGE, 180.0f, Inst::TOLL_CAST_MS, false);
      return true;
    }
    default:
      break;
  }
  (void)PI;
  return false;
}
