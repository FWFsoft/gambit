#include "EnemySystem.h"

#include <algorithm>
#include <cassert>
#include <cmath>

#include "AbilitySystem.h"
#include "CollisionSystem.h"
#include "EffectManager.h"
#include "Ground.h"
#include "HealthLedger.h"
#include "Infusions.h"
#include "Logger.h"

using Arena::EnemyKind;
using Arena::EnemyTier;
using Arena::Genus;

namespace {
// An instance mob (INSTANCE_0.md): it wears a body, not the body's rules.
bool isInstanceMob(const Enemy& e) { return e.mob != Arena::InstanceMob::None; }

constexpr float DEAD_LINGER_MS = 1200.0f;  // corpse stays for the death anim
constexpr float ENEMY_TERRAIN_RADIUS = 16.0f;  // body size against terrain
constexpr float AGGRO_RANGE = 620.0f;
constexpr float CAMP_AGGRO_RANGE = 300.0f;
constexpr float INSTANCE_COMBAT_REACH = 3000.0f;
// Civilians run from players inside this range, farther once hurt.
constexpr float CIVILIAN_FEAR_RANGE = 280.0f;
constexpr float CIVILIAN_PANIC_RANGE = 520.0f;
constexpr float CIVILIAN_HOME_SLACK = 40.0f;  // close enough to home
constexpr float SHIP_REACH = 60.0f;  // from the centre (a map with no hull)
constexpr float HULL_REACH = 24.0f;  // from the face of the hull
constexpr float PI = 3.14159265f;

VfxTheme themeFor(Genus genus) {
  switch (genus) {
    case Genus::Venoxarid:
      return VfxTheme::Poison;
    case Genus::Cerebrian:
      return VfxTheme::Psychic;
    case Genus::Frigidariant:
      return VfxTheme::Ice;
    case Genus::Magnarok:
      return VfxTheme::Fire;
    default:
      return VfxTheme::Shadow;
  }
}

}  // namespace

EnemySystem::EnemySystem(const std::vector<EnemySpawn>& spawns)
    : spawns(spawns), nextEnemyId(1), accumulatedTime(0.0f) {
  Logger::info("EnemySystem initialized with " + std::to_string(spawns.size()) +
               " spawn points");
}

void EnemySystem::spawnAllEnemies() {
  for (size_t i = 0; i < spawns.size(); ++i) {
    const auto& spawnPoint = spawns[i];
    if (!spawnPoint.activeFor(activeSite)) continue;  // out of reach
    SpawnOptions options;
    options.campGuard = true;
    options.elite = spawnPoint.elite;
    // An instance mob on the Warden's body drags no prisoners.
    if (spawnPoint.mob != Arena::InstanceMob::None) options.prisoners = 0;
    uint32_t id = spawn(spawnPoint.type, spawnPoint.x, spawnPoint.y, options);
    enemies[id].spawnIndex = static_cast<uint32_t>(i);
    if (spawnPoint.mob != Arena::InstanceMob::None) {
      configureInstanceMob(enemies[id], spawnPoint);
    }
  }
}

void EnemySystem::setDamageMultiplier(float multiplier) {
  const float ratio = multiplier / damageMultiplier;
  for (auto& [id, enemy] : enemies) enemy.damage *= ratio;
  damageMultiplier = multiplier;
}

void EnemySystem::setQuestionDamageMultiplier(float multiplier) {
  assert(multiplier > 0.0f);
  const float ratio = multiplier / questionDamageMultiplier;
  for (auto& [id, enemy] : enemies)
    if (Arena::questionFor(enemy.type)) enemy.damage *= ratio;
  questionDamageMultiplier = multiplier;
}

uint32_t EnemySystem::spawn(EnemyKind kind, float x, float y,
                            const SpawnOptions& options) {
  const Arena::EnemyKindDef& def = Arena::enemyDef(kind);

  Enemy enemy;
  enemy.id = nextEnemyId++;
  enemy.type = kind;
  enemy.state = EnemyState::Idle;
  enemy.x = x;
  enemy.y = y;
  enemy.homeX = x;
  enemy.homeY = y;
  enemy.maxHealth = def.maxHealth * options.healthScale;
  enemy.damage = def.damage * options.damageScale * damageMultiplier;
  if (Arena::questionFor(kind)) enemy.damage *= questionDamageMultiplier;
  enemy.speed = def.speed;
  enemy.radius = def.radius;
  enemy.attackRange = def.attackRange;
  enemy.detectionRange = AGGRO_RANGE;
  // The Behemoth only ever goes for the ship; the Bruiser (#126) never
  // does: it hunts the crew, even when it comes with a raid.
  enemy.targetShip = (options.targetShip &&
                      kind != EnemyKind::VenoxaridBruiser) ||
                     kind == EnemyKind::VenoxaridBehemoth;
  enemy.fromRaid = options.targetShip;
  enemy.prowler = options.prowler;
  enemy.campGuard = options.campGuard;
  enemy.fromCamp = options.campGuard;
  enemy.elite = options.elite;
  if (options.elite) {
    const Arena::EliteTuning& tuning = Arena::eliteTuning(kind);
    enemy.maxHealth *= tuning.health;
    enemy.damage *= tuning.damage;
    enemy.radius *= tuning.size;
    enemy.speed *= tuning.speed;
    enemy.attackRange *= tuning.attackRange;
  }
  // The Venoxarid enforcer is the Mythic+ pack Brute everywhere, not only
  // in the test pack: its health, its swing, its Crushing Blow and its
  // capped Wound (playtest 2026-12-06: camps died before a spell went off).
  if (kind == EnemyKind::VenoxaridGrunt && options.elite) {
    enemy.packRole = Arena::PackRole::Brute;
    enemy.maxHealth = Arena::Tuning::BRUTE_HEALTH * options.healthScale;
    enemy.damage =
        Arena::Tuning::BRUTE_DAMAGE * options.damageScale * damageMultiplier;
  }
  enemy.maxHealth *= Arena::Tuning::ENEMY_HEALTH_SCALE;
  enemy.health = enemy.maxHealth;
  // Stagger first attacks so a pack does not strike on the same frame.
  std::uniform_real_distribution<float> stagger(0.0f, 500.0f);
  enemy.cooldownMs = 300.0f + stagger(rng);
  // A Hex totem's field keeps one debuff, picked as it arrives (#126).
  if (kind == EnemyKind::VenoxaridHexTotem) {
    enemy.hexDebuff = static_cast<Enemy::HexDebuff>(
        std::uniform_int_distribution<int>(0, 2)(rng));
  }

  uint32_t id = enemy.id;
  enemies[id] = enemy;
  // A Warden comes with its prisoners on chains behind it (issue #108).
  if (kind == EnemyKind::VenoxaridWarden) {
    for (int i = 0; i < options.prisoners; i++) {
      SpawnOptions chained;
      uint32_t pid = spawn(EnemyKind::VenoxaridPrisoner, x, y + 40.0f, chained);
      Enemy& p = enemies[pid];
      p.wardenId = id;
      p.chainSlot = i;
      p.targetShip = false;
    }
  }
  return id;
}

std::vector<Enemy*> EnemySystem::chainedPrisoners(uint32_t wardenId) {
  std::vector<Enemy*> out;
  for (auto& [id, e] : enemies) {
    if (e.type == EnemyKind::VenoxaridPrisoner && e.wardenId == wardenId &&
        !e.freed && e.state != EnemyState::Dead) {
      out.push_back(&e);
    }
  }
  return out;
}

int EnemySystem::freePrisonersNear(float x, float y, float reach,
                                   uint32_t freerId) {
  // One heal or buff frees one prisoner: the nearest in reach.
  Enemy* nearest = nullptr;
  float best = reach;
  for (auto& [id, e] : enemies) {
    if (e.type != EnemyKind::VenoxaridPrisoner || e.freed ||
        e.state == EnemyState::Dead) {
      continue;
    }
    float d = distance(x, y, e.x, e.y) - e.radius;
    if (d <= best) {
      best = d;
      nearest = &e;
    }
  }
  int freedCount = 0;
  if (nearest) {
    Enemy& e = *nearest;
    uint32_t id = e.id;
    e.freed = true;
    e.fleeMs = Arena::Tuning::PRISONER_FLEE_MS;
    pendingFreed.push_back({id, e.wardenId, freerId, e.x, e.y});
    if (Enemy* warden = find(e.wardenId)) {
      warden->prisonersFreed++;
      if (chainedPrisoners(warden->id).empty()) {
        warden->exposedAtMs = accumulatedTime;
      }
    }
    if (combat) combat->fxRing(e.x, e.y, 46.0f, VfxTheme::Heal);
    freedCount++;
  }
  return freedCount;
}

void EnemySystem::updatePrisoner(Enemy& enemy, float deltaTime) {
  const float dt = deltaTime / 1000.0f;
  Enemy* warden = find(enemy.wardenId);
  bool wardenAlive = warden && warden->state != EnemyState::Dead;
  // Its Warden fell: the chain is loose.
  if (!enemy.freed && !wardenAlive) {
    enemy.freed = true;
    enemy.fleeMs = Arena::Tuning::PRISONER_FLEE_MS;
  }
  if (enemy.freed) {
    enemy.netFlags2 |= EnemyFlags2::PrisonerFreed;
    enemy.targetPlayerId = 0;
    enemy.state = EnemyState::Chase;
    enemy.fleeMs -= deltaTime;
    if (enemy.fleeMs <= 0.0f) {
      enemy.fleeMs = 0.0f;  // gone: update() removes it (no body, no loot)
      return;
    }
    // Away from the Warden (or where it was).
    float fx = wardenAlive ? enemy.x - warden->x : enemy.x - enemy.homeX;
    float fy = wardenAlive ? enemy.y - warden->y : enemy.y - enemy.homeY;
    float d = std::sqrt(fx * fx + fy * fy);
    if (d < 1.0f) {
      fx = 0.0f;
      fy = 1.0f;
      d = 1.0f;
    }
    enemy.vx = fx / d * enemy.speed;
    enemy.vy = fy / d * enemy.speed;
    enemy.x += enemy.vx * dt;
    enemy.y += enemy.vy * dt;
    if (combat) combat->clampToWorld(enemy.x, enemy.y);
    return;
  }
  // Chained: trails behind its Warden, fanned out by slot.
  enemy.homeX = warden->x;  // where to flee from if the Warden falls
  enemy.homeY = warden->y;
  enemy.state = EnemyState::Chase;
  enemy.targetPlayerId = warden->id;  // the chain, for the client
  float back = std::atan2(-warden->faceY, -warden->faceX);
  float spread = 0.55f;
  int n = static_cast<int>(chainedPrisoners(warden->id).size());
  float angle = back + (enemy.chainSlot - (n - 1) * 0.5f) * spread;
  float gx = warden->x + std::cos(angle) * Arena::Tuning::WARDEN_CHAIN;
  float gy = warden->y + std::sin(angle) * Arena::Tuning::WARDEN_CHAIN;
  float dx = gx - enemy.x, dy = gy - enemy.y;
  float d = std::sqrt(dx * dx + dy * dy);
  float step = std::min(d, std::max(warden->speed * 1.6f, 120.0f) * dt);
  if (d > 0.5f) {
    enemy.vx = dx / d * step / std::max(0.001f, dt);
    enemy.vy = dy / d * step / std::max(0.001f, dt);
    enemy.x += dx / d * step;
    enemy.y += dy / d * step;
  } else {
    enemy.vx = enemy.vy = 0.0f;
  }
}

namespace {
EffectType hexEffect(Enemy::HexDebuff d) {
  switch (d) {
    case Enemy::HexDebuff::Weakened:
      return EffectType::Weakened;
    case Enemy::HexDebuff::Wound:
      return EffectType::Wound;
    case Enemy::HexDebuff::Slow:
    default:
      return EffectType::Slow;
  }
}
}  // namespace

void EnemySystem::updateHexField(Enemy& enemy,
                                 std::unordered_map<uint32_t, Player>& players,
                                 float deltaTime) {
  namespace T = Arena::Tuning;
  // A fixture: nothing moves it, nothing lifts it.
  enemy.state = EnemyState::Idle;
  enemy.vx = enemy.vy = 0.0f;
  enemy.knockMs = enemy.airMs = enemy.hitStopMs = enemy.windupMs = 0.0f;
  enemy.hexTickMs -= deltaTime;
  if (enemy.hexTickMs > 0.0f) return;
  enemy.hexTickMs = std::max(enemy.hexTickMs + T::HEX_TICK_MS, 0.0f);
  if (!combat) return;
  const EffectType type = hexEffect(enemy.hexDebuff);
  const int cap = type == EffectType::Slow       ? T::HEX_SLOW_STACKS
                  : type == EffectType::Weakened ? T::HEX_WEAKENED_STACKS
                                                 : T::HEX_WOUND_CAP;
  for (auto& [id, player] : players) {
    if (player.isDead() || player.characterId == 0) continue;
    if (!combat->isTargetable(player)) continue;
    if (!Ground::inCircle(enemy.x, enemy.y, T::HEX_FIELD_RADIUS, player.x,
                          player.y, T::PLAYER_RADIUS)) {
      continue;
    }
    enemy.hexedMs += T::HEX_TICK_MS;
    int have = combat->effects().getPlayerEffects(id).getStacks(type);
    if (have < cap) {
      if (type == EffectType::Wound) {
        woundPlayer(enemy.type, enemy.id, player, 1, cap);
      } else {
        combat->applyToPlayer(player, type, 1, enemy.id, T::HEX_DEBUFF_MS);
      }
    }
    // At its cap it still holds: the field keeps the debuff from running
    // out while they stand in it.
    if (EffectInstance* e =
            combat->effects().mutableEffects(id, false).findEffect(type)) {
      e->remainingDuration = std::max(e->remainingDuration, T::HEX_DEBUFF_MS);
    }
  }
}

Enemy* EnemySystem::hexFieldAt(float x, float y) {
  for (auto& [id, e] : enemies) {
    if (e.type != EnemyKind::VenoxaridHexTotem || !e.hexPlanted ||
        e.state == EnemyState::Dead) {
      continue;
    }
    if (Ground::inCircle(e.x, e.y, Arena::Tuning::HEX_FIELD_RADIUS, x, y,
                         Arena::Tuning::PLAYER_RADIUS)) {
      return &e;
    }
  }
  return nullptr;
}

int EnemySystem::cleanseHexAt(float x, float y, uint32_t heroId) {
  int n = 0;
  while (Enemy* totem = hexFieldAt(x, y)) {
    totem->hexEnd = Enemy::HexEnd::Cleansed;
    if (combat) {
      combat->fxBurst(totem->x, totem->y, 70.0f, VfxTheme::Heal);
      combat->fxRing(totem->x, totem->y, Arena::Tuning::HEX_FIELD_RADIUS,
                     VfxTheme::Heal);
    }
    kill(*totem, heroId);
    n++;
  }
  return n;
}

int EnemySystem::purifyHexAt(float x, float y, uint32_t heroId) {
  namespace T = Arena::Tuning;
  int n = 0;
  while (Enemy* totem = hexFieldAt(x, y)) {
    totem->hexEnd = Enemy::HexEnd::Purified;
    const EffectType was = hexEffect(totem->hexDebuff);
    const EffectType becomes = EffectRegistry::get(was).oppositeEffect;
    if (combat) {
      // The same field, flipped: the debuff's opposite for the crew.
      AbilitySystem::Zone zone;
      zone.fromEnemy = false;
      zone.ownerId = heroId;
      zone.x = totem->x;
      zone.y = totem->y;
      zone.radius = T::HEX_FIELD_RADIUS;
      zone.lifeMs = T::HEX_BUFF_MS;
      zone.tickMs = T::HEX_TICK_MS;
      zone.theme = VfxTheme::Heal;
      zone.variant = 2;  // a domain ring
      AbilitySystem* sys = combat;
      zone.onPlayerTick = [sys, becomes, heroId](AbilitySystem::Zone&,
                                                Player& ally) {
        const int have = sys->effects().getPlayerEffects(ally.id).getStacks(becomes);
        if (have < 2) {
          sys->applyToPlayer(ally, becomes, 1, heroId,
                             Arena::Tuning::HEX_DEBUFF_MS);
        }
        if (EffectInstance* e = sys->effects()
                                    .mutableEffects(ally.id, false)
                                    .findEffect(becomes)) {
          e->remainingDuration =
              std::max(e->remainingDuration, Arena::Tuning::HEX_DEBUFF_MS);
        }
      };
      combat->spawnZone(zone);
      combat->fxBurst(totem->x, totem->y, 70.0f, VfxTheme::Heal);
    }
    kill(*totem, heroId);
    n++;
  }
  return n;
}

void EnemySystem::updateBurner(Enemy& enemy,
                               std::unordered_map<uint32_t, Player>& players,
                               float deltaTime) {
  namespace T = Arena::Tuning;
  if (!enemy.quenched && combat) {
    const CollisionSystem* solid = combat->collisionSystem();
    const TerrainGrid* grid = solid ? solid->getTerrain() : nullptr;
    if (grid &&
        grid->waterNear(enemy.x, enemy.y, enemy.radius + T::BURNER_QUENCH_REACH)) {
      // Quenched for good: a hiss of steam, and it is Brittle from now on.
      enemy.quenched = true;
      enemy.speed *= T::BURNER_QUENCHED_SPEED;
      combat->fxBurst(enemy.x, enemy.y, 80.0f, VfxTheme::Ice);
      combat->fxRing(enemy.x, enemy.y, T::BURNER_AURA_RADIUS, VfxTheme::Ice);
    }
  }
  if (enemy.quenched) {
    enemy.netFlags2 |= EnemyFlags2::BurnerQuenched;
    return;
  }
  enemy.netFlags2 |= EnemyFlags2::BurnerBurning;
  enemy.burnTickMs -= deltaTime;
  if (enemy.burnTickMs > 0.0f) return;
  enemy.burnTickMs = std::max(enemy.burnTickMs + T::BURNER_AURA_TICK_MS, 0.0f);
  if (!combat) return;
  // The fire scales like its claws (the global and question multipliers).
  const float scale =
      enemy.damage / std::max(1.0f, Arena::enemyDef(enemy.type).damage);
  const float burn = T::BURNER_AURA_DAMAGE * scale;
  for (auto& [id, player] : players) {
    if (player.isDead() || player.characterId == 0) continue;
    if (!combat->isTargetable(player)) continue;
    if (!Ground::inCircle(enemy.x, enemy.y, T::BURNER_AURA_RADIUS, player.x,
                          player.y, T::PLAYER_RADIUS)) {
      continue;
    }
    enemy.burned += combat->damagePlayer(player, burn, enemy.id, DamageFlag::Dot);
  }
}

void EnemySystem::resolveBruiser(Enemy& enemy, float damage, float dirX,
                                 float dirY) {
  const AbilitySystem::HitNote note = combat->hitNoteFor(enemy);
  namespace T = Arena::Tuning;
  const uint32_t selfId = enemy.id;
  const EnemyKind kind = enemy.type;
  combat->fxSlash(enemy.x, enemy.y, dirX, dirY, T::BRUISER_REACH,
                  T::BRUISER_CONE_HALF_DEG * 2.0f, VfxTheme::Blood);
  int downs = 0;
  combat->playersInCone(
      enemy.x, enemy.y, dirX, dirY, T::BRUISER_REACH, T::BRUISER_CONE_HALF_DEG,
      [&](Player& victim) {
        // Checked before the hit eats the Guard.
        const bool firm = standsFirm(victim);
        AbilitySystem::HitScope hit(*combat, note);
        const float dealt = combat->damagePlayer(
            victim, damage * (firm ? T::BRUISER_FIRM_DAMAGE_TAKEN : 1.0f),
            selfId, DamageFlag::Melee);
        if (dealt <= 0.0f) return;
        woundPlayer(kind, selfId, victim,
                    firm ? T::BRUISER_FIRM_WOUND : T::BRUISER_WOUND);
        if (!firm) {
          combat->applyToPlayer(victim, EffectType::Weakened,
                                T::BRUISER_WEAKENED, selfId);
          combat->applyToPlayer(victim, EffectType::Vulnerable,
                                T::BRUISER_VULNERABLE, selfId);
          // The first squishy it catches, it grabs (at most once a while).
          Enemy* self = find(selfId);
          if (self && self->grabbedId == 0 && self->grabCooldownMs <= 0.0f &&
              !victim.isDead()) {
            self->grabbedId = victim.id;
            self->grabMs = T::BRUISER_GRAB_MS;
            self->grabHealth = self->health;
            self->grabSlamDamage = damage * T::BRUISER_SLAM_MULT;
            self->bruiserGrabs++;
            combat->applyToPlayer(victim, EffectType::Stunned, 1, selfId,
                                  T::BRUISER_GRAB_MS + 100.0f);
            // The tell: where a Defender must stand to break it, and when
            // the slam lands.
            combat->fxTelegraphCircle(
                self->x, self->y,
                self->radius + T::PLAYER_RADIUS + T::BRUISER_GRAB_RESCUE_REACH,
                T::BRUISER_GRAB_MS, VfxTheme::Danger);
          }
        }
        if (victim.isDead()) downs++;
      });
  if (Enemy* still = find(selfId)) still->bruiserDowns += downs;
}

void EnemySystem::releaseGrab(Enemy& enemy, Player* victim, bool broken) {
  namespace T = Arena::Tuning;
  if (victim && combat) {
    combat->effects().removeEffect(victim->id, false, EffectType::Stunned);
  }
  if (broken) {
    enemy.bruiserGrabsBroken++;
    if (combat) combat->fxRing(enemy.x, enemy.y, enemy.radius + 40.0f,
                               VfxTheme::Steel);
  }
  enemy.grabbedId = 0;
  enemy.grabMs = 0.0f;
  enemy.grabCooldownMs = T::BRUISER_GRAB_COOLDOWN_MS;
}

bool EnemySystem::updateBruiserGrab(
    Enemy& enemy, std::unordered_map<uint32_t, Player>& players, bool canAct,
    float deltaTime) {
  namespace T = Arena::Tuning;
  enemy.grabCooldownMs = std::max(0.0f, enemy.grabCooldownMs - deltaTime);
  if (enemy.grabbedId == 0) return false;
  auto it = players.find(enemy.grabbedId);
  Player* victim = it != players.end() ? &it->second : nullptr;
  if (!victim || victim->isDead() || !combat ||
      !combat->isTargetable(*victim)) {
    releaseGrab(enemy, victim, false);
    return false;
  }
  // What breaks the hold: a stun, enough damage, or a hero who stands firm
  // shouldering in.
  bool broken = !canAct ||
                enemy.grabHealth - enemy.health >= T::BRUISER_GRAB_BREAK_DAMAGE;
  if (!broken) {
    const float reach = enemy.radius + T::PLAYER_RADIUS + T::BRUISER_GRAB_RESCUE_REACH;
    for (const auto& [id, p] : players) {
      if (id == victim->id || p.isDead() || p.characterId == 0) continue;
      if (!standsFirm(p)) continue;
      if (distance(enemy.x, enemy.y, p.x, p.y) <= reach) {
        broken = true;
        break;
      }
    }
  }
  if (broken) {
    releaseGrab(enemy, victim, true);
    return false;
  }
  enemy.vx = enemy.vy = 0.0f;
  enemy.grabMs -= deltaTime;
  if (enemy.grabMs > 0.0f) return true;
  // The slam.
  const uint32_t selfId = enemy.id;
  combat->fxBurst(victim->x, victim->y, 90.0f, VfxTheme::Blood);
  const float dealt = combat->damagePlayer(*victim, enemy.grabSlamDamage, selfId,
                                           DamageFlag::Melee);
  if (dealt > 0.0f) {
    woundPlayer(enemy.type, selfId, *victim, T::BRUISER_SLAM_WOUND);
  }
  Enemy* still = find(selfId);
  if (!still) return false;
  still->bruiserSlams++;
  if (victim->isDead()) still->bruiserDowns++;
  releaseGrab(*still, victim, false);
  return false;
}

void EnemySystem::resetCamps() {
  despawnAll(true);
  disabledZones.clear();
  spawnAllEnemies();
}

void EnemySystem::despawnAll(bool includeCampGuards) {
  for (auto it = enemies.begin(); it != enemies.end();) {
    // Instance mobs are the map's, pulled or not: only a reset clears them.
    if (includeCampGuards || (!it->second.campGuard &&
                              it->second.mob == Arena::InstanceMob::None)) {
      it = enemies.erase(it);
    } else {
      ++it;
    }
  }
  pendingDeaths.clear();
}

Enemy* EnemySystem::find(uint32_t enemyId) {
  auto it = enemies.find(enemyId);
  return it == enemies.end() ? nullptr : &it->second;
}

int EnemySystem::livingCount() const {
  int count = 0;
  for (const auto& [id, enemy] : enemies) {
    if (enemy.state != EnemyState::Dead && !enemy.isPrisoner())
      count++;
  }
  return count;
}

std::vector<EnemySystem::EnemyDeath> EnemySystem::takeDeaths() {
  std::vector<EnemyDeath> out;
  out.swap(pendingDeaths);
  return out;
}

void EnemySystem::update(float deltaTime,
                         std::unordered_map<uint32_t, Player>& players,
                         EffectManager* effectManager) {
  accumulatedTime += deltaTime;
  venomBursts(players);

  // Corpses linger briefly so clients can play the death animation.
  for (auto it = enemies.begin(); it != enemies.end();) {
    Enemy& enemy = it->second;
    // A freed prisoner that has fled is simply gone (issue #108).
    if (enemy.type == EnemyKind::VenoxaridPrisoner && enemy.freed &&
        enemy.fleeMs <= 0.0f) {
      it = enemies.erase(it);
      continue;
    }
    if (enemy.state == EnemyState::Dead) {
      enemy.deadMs += deltaTime;
      if (enemy.deadMs >= DEAD_LINGER_MS) {
        it = enemies.erase(it);
        continue;
      }
    }
    ++it;
  }

  // Attacks can spawn enemies (boss summons), so iterate a snapshot of ids.
  std::vector<uint32_t> ids;
  ids.reserve(enemies.size());
  for (const auto& [id, enemy] : enemies) {
    if (enemy.state != EnemyState::Dead) ids.push_back(id);
  }
  for (uint32_t id : ids) {
    auto it = enemies.find(id);
    if (it == enemies.end() || it->second.state == EnemyState::Dead) continue;
    updateEnemy(it->second, players, deltaTime, effectManager);
    it = enemies.find(id);
    if (it != enemies.end() && it->second.state != EnemyState::Dead) {
      creditControl(it->second, players, effectManager, deltaTime);
      blockOnHeroes(it->second, players, effectManager);
    }
    // A cast that left its windup without finishing was interrupted.
    if (it != enemies.end() && it->second.channeling &&
        it->second.state != EnemyState::Attack) {
      if (it->second.state == EnemyState::Dead) {
        it->second.channeling = false;
      } else {
        interruptChannel(it->second);
        // Stopped by a stun or a knock, no lockout: a soft interrupt,
        // credited to the control's source (else whoever hit it last).
        if (combat) combat->noteSoftInterrupt(it->second);
      }
    }
  }
  updateMiasma(players, effectManager, deltaTime);
}

EnemySystem::Target EnemySystem::pickTarget(
    const Enemy& enemy, const std::unordered_map<uint32_t, Player>& players,
    bool confused) const {
  Target target;

  if (confused) {
    // Confused: attack the nearest other enemy.
    float best = 400.0f;
    for (const auto& [id, other] : enemies) {
      if (id == enemy.id || other.state == EnemyState::Dead ||
          other.isPrisoner()) {
        continue;
      }
      float d = distance(enemy.x, enemy.y, other.x, other.y);
      if (d < best) {
        best = d;
        target.valid = true;
        target.isEnemy = true;
        target.id = id;
        target.x = other.x;
        target.y = other.y;
        target.radius = other.radius;
      }
    }
    if (target.valid) return target;
  }

  // A passive guardian (Little John) waits until its gate is touched or it
  // is hit.
  if (enemy.passive && enemy.lastHitBy == 0) return target;

  // The top of its threat table among the heroes in reach (issue #106).
  // Nearer heroes get a little extra, so with no threat it takes the
  // nearest; it switches only to a clearly bigger threat; a taunt wins.
  namespace T = Arena::Tuning;
  float aggro = enemy.campGuard
                    ? (enemy.mob != Arena::InstanceMob::None ? instanceAggro
                                                             : CAMP_AGGRO_RANGE)
                    : enemy.detectionRange;
  if (enemy.type == EnemyKind::Boss) aggro = 4000.0f;
  // Anything that has been hit knows where the fight is.
  if (enemy.lastHitBy != 0) aggro = std::max(aggro, 900.0f);
  // An instance mob in combat follows the fight wherever it goes (M+ mobs
  // do not leash; a wipe resets them).
  if (enemy.mob != Arena::InstanceMob::None && !enemy.campGuard) {
    aggro = std::max(aggro, INSTANCE_COMBAT_REACH);
  }

  const Player* bestPlayer = nullptr;
  float bestScore = -1.0f;
  float bestThreat = 0.0f;
  const Player* current = nullptr;
  float currentScore = 0.0f;
  float nearestDist = 1e9f;  // for ship raiders: is anyone in the way?
  const Player* taunter = nullptr;
  for (const auto& [id, player] : players) {
    if (player.isDead()) continue;
    if (combat && !combat->isTargetable(player)) continue;
    float d = distance(enemy.x, enemy.y, player.x, player.y);
    float threat = enemy.threatOf(id);
    bool inReach = d <= aggro || (threat > 0.0f && d <= T::THREAT_REACH);
    if (!inReach) continue;
    if (enemy.tauntMs > 0.0f && id == enemy.tauntedBy) taunter = &player;
    nearestDist = std::min(nearestDist, d);
    float score = threat;
    // The Bruiser (#126) fixates on whoever cannot stand up to it: their
    // threat does not count; only a firm hero's threat can pull it off.
    if (enemy.type == EnemyKind::VenoxaridBruiser && !standsFirm(player)) {
      score = T::BRUISER_PREY_SCORE;
    }
    if (combat && combat->effects().getPlayerEffects(id).hasEffect(
                      EffectType::Marked)) {
      score = score * T::THREAT_MARKED_MULT + T::THREAT_MARKED_FLAT;
    }
    score += T::THREAT_PROXIMITY * std::max(0.0f, 1.0f - d / aggro);
    if (id == enemy.targetPlayerId) {
      current = &player;
      currentScore = score;
    }
    if (score > bestScore) {
      bestScore = score;
      bestPlayer = &player;
      bestThreat = threat;
    }
  }
  if (current && bestPlayer != current &&
      bestScore < currentScore * T::THREAT_SWITCH) {
    bestPlayer = current;
    bestThreat = enemy.threatOf(current->id);
  }
  if (taunter) {
    bestPlayer = taunter;
    bestThreat = enemy.threatOf(taunter->id);
  }

  if (enemy.targetShip && shipAttackable) {
    // Ship raiders keep to the ship until someone makes them angry enough
    // (threat or a taunt: that pulls them off the hull too) or stands right
    // in their way before they reach it.
    float hullX, hullY;
    shipPoint(enemy.x, enemy.y, hullX, hullY);
    bool hull = hullX != shipX || hullY != shipY;
    float shipDist = distance(enemy.x, enemy.y, hullX, hullY);
    bool provoked = taunter != nullptr || bestThreat >= T::THREAT_RAIDER_PEEL;
    bool inTheWay = nearestDist <= 170.0f;
    if (bestPlayer == nullptr || !(provoked || inTheWay) ||
        (!provoked && shipDist < (hull ? 60.0f : 140.0f))) {
      target.valid = true;
      target.isShip = true;
      target.x = hullX;
      target.y = hullY;
      target.radius = hull ? HULL_REACH : SHIP_REACH;
      return target;
    }
  }

  if (bestPlayer != nullptr) {
    target.valid = true;
    target.id = bestPlayer->id;
    target.x = bestPlayer->x;
    target.y = bestPlayer->y;
    target.radius = Arena::Tuning::PLAYER_RADIUS;
  }
  return target;
}

void EnemySystem::updateEnemy(Enemy& enemy,
                              std::unordered_map<uint32_t, Player>& players,
                              float deltaTime, EffectManager* effectManager) {
  const Arena::EnemyKindDef& def = Arena::enemyDef(enemy.type);
  float dt = deltaTime / 1000.0f;

  EffectManager::StatModifiers mods;
  bool confused = false;
  if (effectManager) {
    mods = effectManager->calculateModifiers(enemy.id, true);
    confused =
        effectManager->getEnemyEffects(enemy.id).hasEffect(EffectType::Confused);
  }

  enemy.netFlags = 0;
  enemy.netFlags2 =
      enemy.droppedCivilianProps ? EnemyFlags2::DroppedCivilianProps : 0;
  if (!mods.canAct) enemy.netFlags |= EnemyFlags::Stunned;
  if (confused) enemy.netFlags |= EnemyFlags::Confused;
  if (enemy.elite) enemy.netFlags |= EnemyFlags::Elite;
  if (enemy.targetShip) enemy.netFlags |= EnemyFlags::AttackingShip;

  // Instance mobs (EnemyInstance.cpp): their own kits first.
  if (enemy.mob != Arena::InstanceMob::None &&
      updateInstanceMob(enemy, players, deltaTime, mods.canAct)) {
    if (enemy.mob != Arena::InstanceMob::Pylon) separate(enemy);
    return;
  }

  // Poise (docs/design/ZEPHYR_KIT.md): it settles once nobody has shaken
  // it for a while, and Off Balance runs down.
  enemy.offBalanceMs = std::max(0.0f, enemy.offBalanceMs - deltaTime);
  enemy.shatteredMs = std::max(0.0f, enemy.shatteredMs - deltaTime);
  enemy.poiseIdleMs += deltaTime;
  if (enemy.poise > 0.0f &&
      enemy.poiseIdleMs >= Arena::Tuning::POISE_DRAIN_DELAY_MS) {
    const float was = enemy.poise;
    enemy.poise =
        std::max(0.0f, enemy.poise - Arena::Tuning::POISE_DRAIN_PER_S * dt);
    // Everyone's share drains alike.
    for (Enemy::PoiseShare& share : enemy.poiseBy) {
      share.amount *= enemy.poise / was;
    }
    if (enemy.poise <= 0.0f) enemy.poiseBy.clear();
  }
  // Winded: its windups and recovery run slower.
  const float attackRate =
      enemy.winded() ? Arena::Tuning::WINDED_ATTACK_RATE : 1.0f;

  // The Diver plays by its own rules: nothing hurts it, any control kills
  // it (issue #107).
  if (enemy.type == EnemyKind::VenoxaridDiver) {
    updateDiver(enemy, players, effectManager, deltaTime);
    return;
  }
  if (enemy.isPrisoner()) {
    updatePrisoner(enemy, deltaTime);
    return;
  }
  // Instance stand-ins on these bodies (the Chain Warden, the Altar Fiend)
  // drag no prisoners: they are never exposed.
  if (enemy.type == EnemyKind::VenoxaridWarden && !isInstanceMob(enemy)) {
    if (std::abs(enemy.vx) + std::abs(enemy.vy) > 5.0f) {
      float v = std::sqrt(enemy.vx * enemy.vx + enemy.vy * enemy.vy);
      enemy.faceX = enemy.vx / v;
      enemy.faceY = enemy.vy / v;
    }
    if (chainedPrisoners(enemy.id).empty()) {
      enemy.netFlags2 |= EnemyFlags2::WardenExposed;
      if (enemy.exposedAtMs < 0.0f) enemy.exposedAtMs = accumulatedTime;
    }
  }
  if (effectManager &&
      effectManager->getEnemyEffects(enemy.id).hasEffect(EffectType::Grappled)) {
    enemy.netFlags |= EnemyFlags::Grappled;
    enemy.netFlags &= ~EnemyFlags::Stunned;
    if (enemy.heldLow) enemy.netFlags |= EnemyFlags::HeldLow;
    if (enemy.tiedUp) enemy.netFlags2 |= EnemyFlags2::TiedUp;
  }

  // The Hex totem (#126): once planted it is a fixture, and only its field
  // runs. Before that it walks in like any caster, and planting is its
  // one "attack" (a windup a stun or shove can stop).
  if (enemy.type == EnemyKind::VenoxaridHexTotem) {
    enemy.netFlags2 |= static_cast<uint8_t>(
        (static_cast<int>(enemy.hexDebuff) << EnemyFlags2::HexDebuffShift) &
        EnemyFlags2::HexDebuffMask);
    if (enemy.hexPlanted) {
      enemy.netFlags2 |= EnemyFlags2::HexPlanted;
      updateHexField(enemy, players, deltaTime);
      return;
    }
  }
  // The Burner's fire burns whatever else it is doing (#126).
  // The Slag Colossus wears the Burner's body, not its fire (yet).
  if (enemy.type == EnemyKind::MagnarokBurner && !isInstanceMob(enemy)) {
    updateBurner(enemy, players, deltaTime);
  }
  // A Bruiser holding someone does nothing else until it slams or the hold
  // breaks (#126).
  if (enemy.type == EnemyKind::VenoxaridBruiser &&
      updateBruiserGrab(enemy, players, mods.canAct, deltaTime)) {
    return;
  }

  // The Juggernaut closes its wounds whenever nobody keeps hitting it.
  if (enemy.type == EnemyKind::VenoxaridJuggernaut &&
      enemy.mob == Arena::InstanceMob::None) {  // not Boss 1's body
    enemy.sinceHurtMs += deltaTime;
    if (enemy.sinceHurtMs >= Arena::Tuning::JUGGERNAUT_REGEN_DELAY_MS &&
        enemy.health < enemy.maxHealth) {
      enemy.health = std::min(
          enemy.maxHealth,
          enemy.health + enemy.maxHealth *
                             Arena::Tuning::JUGGERNAUT_REGEN_PER_SECOND * dt);
      enemy.netFlags |= EnemyFlags::Regenerating;
    }
  }

  // The Behemoth's winded spell runs down whatever else is going on, and a
  // smash on its blocker counts toward holding it.
  if (enemy.type == EnemyKind::VenoxaridBehemoth) {
    if (enemy.bracedMs > 0.0f) {
      enemy.bracedMs = std::max(0.0f, enemy.bracedMs - deltaTime);
      enemy.netFlags |= EnemyFlags::Braced;
    } else if (enemy.state == EnemyState::Attack && !enemy.aimedAtShip) {
      auto blocker = players.find(enemy.targetPlayerId);
      if (blocker != players.end() && standsFirm(blocker->second)) {
        enemy.holdMs += deltaTime;
        enemy.heldTotalMs += deltaTime;
      }
    }
  }

  // Threat fades, and a taunt runs out.
  {
    float keep = std::pow(0.5f, deltaTime / Arena::Tuning::THREAT_HALF_LIFE_MS);
    for (Enemy::ThreatEntry& e : enemy.threatTable) {
      if (e.playerId == 0) continue;
      e.threat *= keep;
      e.hitBy *= keep;
      if (e.threat < 0.05f && e.hitBy < 0.05f) e = Enemy::ThreatEntry{};
    }
    if (enemy.tauntMs > 0.0f) {
      enemy.tauntMs = std::max(0.0f, enemy.tauntMs - deltaTime);
      if (enemy.tauntMs <= 0.0f) enemy.tauntedBy = 0;
    }
    if (enemy.tauntMs > 0.0f) enemy.netFlags2 |= EnemyFlags2::Taunted;
  }

  // The Channeler's timers, and confusion breaks its concentration.
  if (enemy.type == EnemyKind::VenoxaridChanneler) {
    enemy.interruptedMs = std::max(0.0f, enemy.interruptedMs - deltaTime);
    enemy.rallyFxMs = std::max(0.0f, enemy.rallyFxMs - deltaTime);
    if (enemy.channelCdMs > 0.0f) {
      enemy.channelCdMs = std::max(0.0f, enemy.channelCdMs - deltaTime);
    }
    if (enemy.channeling && confused && !enemy.hardCast) {
      enemy.state = EnemyState::Chase;
      enemy.windupMs = 0.0f;
    }
    if (enemy.channeling) enemy.netFlags2 |= EnemyFlags2::Channeling;
    if (enemy.packRole == Arena::PackRole::Hexer) {
      enemy.netFlags2 |= EnemyFlags2::Hexer;
    }
    if (enemy.interruptedMs > 0.0f) enemy.netFlags2 |= EnemyFlags2::Interrupted;
    if (enemy.rallyFxMs > 0.0f) enemy.netFlags2 |= EnemyFlags2::Rallying;
  }

  if (enemy.heavyBlow && enemy.state == EnemyState::Attack) {
    enemy.netFlags |= EnemyFlags::HeavyBlow;
  }

  // Hitstop: held mid-flinch. Everything waits (windup, knockback, time in
  // the air) and picks up where it was once the hold ends.
  if (enemy.hitStopMs > 0.0f) {
    enemy.hitStopMs = std::max(0.0f, enemy.hitStopMs - deltaTime);
    if (enemy.airMs > 0.0f) enemy.netFlags |= EnemyFlags::Airborne;
    enemy.vx = 0.0f;
    enemy.vy = 0.0f;
    return;
  }

  enemy.cooldownMs = std::max(0.0f, enemy.cooldownMs - deltaTime);

  // A hard cast (a Hexer's Venom Volley) shrugs off stuns, shoves and
  // knock-ups: only an Interrupt (EnemySystem::interrupt) ends it.
  if (enemy.channeling && enemy.hardCast) {
    enemy.vx = 0.0f;
    enemy.vy = 0.0f;
    enemy.knockMs = 0.0f;
    enemy.airMs = 0.0f;
    enemy.windupMs -= deltaTime * attackRate;
    if (enemy.windupMs <= 0.0f) {
      resolveAttack(enemy, players, effectManager);
      if (enemy.state != EnemyState::Dead) {
        enemy.state = EnemyState::Chase;
        enemy.cooldownMs = def.cooldownMs / attackRate;
      }
    }
    return;
  }

  // Knocked up: in the air it cannot act, and only a knockback moves it.
  if (enemy.airMs > 0.0f) {
    enemy.netFlags |= EnemyFlags::Airborne;
    enemy.airMs = std::max(0.0f, enemy.airMs - deltaTime);
    if (enemy.state == EnemyState::Attack && enemy.type != EnemyKind::Boss) {
      enemy.state = EnemyState::Chase;
      enemy.windupMs = 0.0f;
      enemy.cooldownMs = std::max(enemy.cooldownMs, 400.0f);
    }
    if (enemy.knockMs <= 0.0f) {
      enemy.vx = 0.0f;
      enemy.vy = 0.0f;
      return;
    }
  }

  // Knockback / pull overrides everything else.
  if (enemy.knockMs > 0.0f) {
    float step = std::min(enemy.knockMs, deltaTime) / 1000.0f;
    enemy.x += enemy.knockVx * step;
    enemy.y += enemy.knockVy * step;
    enemy.knockMs -= deltaTime;
    enemy.vx = 0.0f;
    enemy.vy = 0.0f;
    if (combat) {
      combat->clampToWorld(enemy.x, enemy.y);
      if (const CollisionSystem* solid = combat->collisionSystem()) {
        solid->pushOutOfTerrain(enemy.x, enemy.y, ENEMY_TERRAIN_RADIUS);
      }
    }
    // Thrown into a channelling Channeler, it knocks it out of the cast.
    if (!enemy.knockSoft && enemy.type != EnemyKind::VenoxaridChanneler) {
      float kv = std::sqrt(enemy.knockVx * enemy.knockVx +
                           enemy.knockVy * enemy.knockVy);
      for (auto& [otherId, other] : enemies) {
        if (otherId == enemy.id || !other.channeling ||
            other.state == EnemyState::Dead || kv < 1.0f) {
          continue;
        }
        float ox = other.x - enemy.x, oy = other.y - enemy.y;
        float reach = other.radius + enemy.radius + 6.0f;
        if (ox * ox + oy * oy > reach * reach) continue;
        pushEnemy(other, enemy.knockVx / kv, enemy.knockVy / kv, 50.0f,
                  180.0f);
      }
    }
    // Being thrown around interrupts a windup (bosses, the Behemoth and
    // the Bruiser shrug it off; a nudge does not break a Channeler's cast).
    bool nudged = enemy.knockSoft && enemy.channeling;
    if (enemy.state == EnemyState::Attack && enemy.type != EnemyKind::Boss &&
        enemy.type != EnemyKind::VenoxaridBehemoth &&
        enemy.type != EnemyKind::VenoxaridBruiser && !nudged) {
      enemy.state = EnemyState::Chase;
      enemy.windupMs = 0.0f;
      enemy.cooldownMs = std::max(enemy.cooldownMs, 400.0f);
    }
    return;
  }

  // Stunned: drop whatever it was doing.
  if (!mods.canAct) {
    enemy.vx = 0.0f;
    enemy.vy = 0.0f;
    if (enemy.state == EnemyState::Attack) {
      enemy.state = EnemyState::Chase;
      enemy.windupMs = 0.0f;
      enemy.cooldownMs = std::max(enemy.cooldownMs, 500.0f);
    }
    return;
  }

  // Mid-windup: stand still until the hit lands.
  if (enemy.state == EnemyState::Attack) {
    enemy.vx = 0.0f;
    enemy.vy = 0.0f;
    enemy.windupMs -= deltaTime * attackRate;
    if (enemy.windupMs <= 0.0f) {
      resolveAttack(enemy, players, effectManager);
      // resolveAttack can kill this enemy (reflected damage, traps).
      if (enemy.state != EnemyState::Dead) {
        enemy.state = EnemyState::Chase;
        enemy.cooldownMs = def.cooldownMs / attackRate;
      }
    }
    return;
  }

  if (enemy.trainingDummy != 0) {
    updateTrainingDummy(enemy, players, mods.canMove, deltaTime);
    return;
  }

  if (enemy.script.on) {
    updateScripted(
        enemy, players, mods.canMove,
        effectManager && effectManager->getEnemyEffects(enemy.id).hasEffect(
                             EffectType::Silenced),
        mods.movementSpeedMultiplier, deltaTime);
    return;
  }

  if (enemy.passive) {
    enemy.vx = 0.0f;
    enemy.vy = 0.0f;
    return;
  }

  if (Arena::isCivilian(enemy.type)) {
    updateCivilian(enemy, players, mods.canMove, mods.movementSpeedMultiplier,
                   dt);
    return;
  }

  if (enemy.type == EnemyKind::VenoxaridBehemoth && !confused &&
      enemy.mob == Arena::InstanceMob::None) {
    updateBehemoth(enemy, players, mods.canMove, mods.movementSpeedMultiplier,
                   deltaTime);
    return;
  }

  // Silenced (Berserker's Howl): a caster cannot cast, so it walks in to
  // melee and does nothing until it can again.
  const bool silenced = !mods.canUseAbilities && def.tier == EnemyTier::Caster;
  if (enemy.packRole == Arena::PackRole::Hexer) {
    if (!confused && !silenced && updateHexer(enemy, players, deltaTime)) {
      return;
    }
  } else if (enemy.type == EnemyKind::VenoxaridChanneler && !confused &&
             !silenced && !isInstanceMob(enemy) &&
             updateChanneler(enemy, players, mods.canMove,
                             mods.movementSpeedMultiplier, deltaTime)) {
    return;
  }

  Target target = pickTarget(enemy, players, confused);
  const bool instanceMob = enemy.mob != Arena::InstanceMob::None;
  if (!target.valid) {
    // A pulled instance mob that lost every target evades: back to full
    // and to its camp, as M+ trash does when the group drops it.
    if (instanceMob && !enemy.campGuard && enemy.mob != Arena::InstanceMob::Pylon) {
      resetInstanceMob(enemy);
    }
    enemy.state = EnemyState::Idle;
    enemy.targetPlayerId = 0;
    // Drift home (camp guards and instance mobs) or toward the ship
    // (everything else).
    const bool home = enemy.campGuard || instanceMob;
    float goalX = home ? enemy.homeX : shipX;
    float goalY = home ? enemy.homeY : shipY;
    float dx = goalX - enemy.x;
    float dy = goalY - enemy.y;
    float d = std::sqrt(dx * dx + dy * dy);
    float stopAt = home ? 20.0f : 260.0f;
    if (d > stopAt && mods.canMove) {
      float speed = enemy.speed * 0.6f * mods.movementSpeedMultiplier;
      float ux = dx / d, uy = dy / d;
      if (instanceMob) steer(enemy, goalX, goalY, deltaTime, ux, uy);
      enemy.vx = ux * speed;
      enemy.vy = uy * speed;
      enemy.x += enemy.vx * dt;
      enemy.y += enemy.vy * dt;
    } else {
      enemy.vx = 0.0f;
      enemy.vy = 0.0f;
    }
    separate(enemy);
    return;
  }

  enemy.state = EnemyState::Chase;
  enemy.targetPlayerId = (target.isShip || target.isEnemy) ? 0 : target.id;
  if (target.isShip) enemy.netFlags2 |= EnemyFlags2::OnShip;
  // An instance mob that sees a hero pulls its whole pack.
  if (instanceMob && enemy.campGuard && enemy.targetPlayerId != 0) {
    engagePack(enemy, enemy.targetPlayerId);
  }
  // An instance caster needs sight of its target to cast: out of sight it
  // walks in (the line-of-sight pull).
  const bool blind = instanceMob &&
                     Arena::instanceMobDef(enemy.mob).caster &&
                     !target.isShip && !target.isEnemy &&
                     !lineOfSight(enemy.x, enemy.y, target.x, target.y);

  float dx = target.x - enemy.x;
  float dy = target.y - enemy.y;
  float dist = std::sqrt(dx * dx + dy * dy);
  // A swing is a cone on the ground: judge its reach there too, or they
  // would swing at heroes above and below them whom it cannot touch.
  if ((def.tier == EnemyTier::Swarmer ||
       enemy.type == EnemyKind::VenoxaridBruiser) &&
      !target.isShip && !target.isEnemy) {
    dist = target.radius + Ground::gap(enemy.x, enemy.y, target.x, target.y,
                                       target.radius);
  }
  float reach = enemy.attackRange + target.radius * 0.5f;
  if (target.isShip) reach = target.radius + enemy.attackRange;
  if (silenced) reach = enemy.radius + target.radius + 10.0f;

  if (dist <= reach && enemy.cooldownMs <= 0.0f && !silenced && !blind) {
    beginAttack(enemy, target);
    return;
  }

  // Movement. Casters hold their range and back off if crowded.
  float moveX = 0.0f, moveY = 0.0f;
  if (const float away = std::sqrt(dx * dx + dy * dy); away > 0.001f) {
    moveX = dx / away;
    moveY = dy / away;
  }
  bool hold = false;
  if (def.tier == EnemyTier::Caster && !target.isShip && !silenced && !blind) {
    if (dist < enemy.attackRange * 0.45f) {
      moveX = -moveX;
      moveY = -moveY;
    } else if (dist <= reach) {
      hold = true;
    }
  } else if (dist <= reach * 0.8f) {
    hold = true;  // in range, waiting on cooldown
  }

  // Instance mobs walk around walls and pillars (not when backing off).
  if (instanceMob && !hold && mods.canMove &&
      moveX * dx + moveY * dy >= 0.0f) {
    steer(enemy, target.x, target.y, deltaTime, moveX, moveY);
  }
  if (hold || !mods.canMove) {
    enemy.vx = 0.0f;
    enemy.vy = 0.0f;
  } else {
    float speed = enemy.speed * mods.movementSpeedMultiplier;
    enemy.vx = moveX * speed;
    enemy.vy = moveY * speed;
    enemy.x += enemy.vx * dt;
    enemy.y += enemy.vy * dt;
  }
  separate(enemy);
  if (combat) {
    combat->clampToWorld(enemy.x, enemy.y);
    // Terrain is solid for them too: they slide off its faces.
    if (const CollisionSystem* solid = combat->collisionSystem()) {
      solid->pushOutOfTerrain(enemy.x, enemy.y, ENEMY_TERRAIN_RADIUS);
    }
  }
}

// City civilians never attack. They run from any player who comes close
// (farther once they have been hurt) and drift home when the street is
// quiet again.
void EnemySystem::updateCivilian(
    Enemy& enemy, const std::unordered_map<uint32_t, Player>& players,
    bool canMove, float speedMultiplier, float dt) {
  assert(Arena::isCivilian(enemy.type));
  enemy.state = EnemyState::Idle;
  enemy.targetPlayerId = 0;
  float fear = enemy.lastHitBy != 0 ? CIVILIAN_PANIC_RANGE
                                    : CIVILIAN_FEAR_RANGE;
  float awayX = 0.0f, awayY = 0.0f;
  for (const auto& [id, player] : players) {
    if (player.isDead()) continue;
    float dx = enemy.x - player.x;
    float dy = enemy.y - player.y;
    float d = std::sqrt(dx * dx + dy * dy);
    if (d >= fear) continue;
    // Closer players push harder; a player standing on it still counts.
    float push = (fear - d) / fear;
    if (d > 0.001f) {
      awayX += dx / d * push;
      awayY += dy / d * push;
    } else {
      awayX += push;
    }
  }
  float moveX = 0.0f, moveY = 0.0f, speed = 0.0f;
  float pushLength = std::sqrt(awayX * awayX + awayY * awayY);
  if (pushLength > 0.001f) {
    enemy.state = EnemyState::Chase;  // the client plays the run clip
    if (!enemy.droppedCivilianProps) {
      enemy.droppedCivilianProps = true;
      enemy.netFlags2 |= EnemyFlags2::DroppedCivilianProps;
      if (onCivilianDrop) onCivilianDrop(enemy);
    }
    moveX = awayX / pushLength;
    moveY = awayY / pushLength;
    speed = enemy.speed;
  } else {
    float hx = enemy.homeX - enemy.x;
    float hy = enemy.homeY - enemy.y;
    float home = std::sqrt(hx * hx + hy * hy);
    if (home > CIVILIAN_HOME_SLACK) {
      moveX = hx / home;
      moveY = hy / home;
      speed = enemy.speed * 0.4f;
    }
  }
  if (speed <= 0.0f || !canMove) {
    enemy.vx = 0.0f;
    enemy.vy = 0.0f;
  } else {
    speed *= speedMultiplier;
    enemy.vx = moveX * speed;
    enemy.vy = moveY * speed;
    enemy.x += enemy.vx * dt;
    enemy.y += enemy.vy * dt;
  }
  separate(enemy);
  if (combat) {
    combat->clampToWorld(enemy.x, enemy.y);
    if (const CollisionSystem* solid = combat->collisionSystem()) {
      solid->pushOutOfTerrain(enemy.x, enemy.y, ENEMY_TERRAIN_RADIUS);
    }
  }
}

// The Behemoth walks on the ship and never chases anyone. Whoever stands in
// front of it stops it, and it smashes them; held long enough it is winded
// (Braced), stands open to damage, then walks on.
void EnemySystem::updateBehemoth(
    Enemy& enemy, const std::unordered_map<uint32_t, Player>& players,
    bool canMove, float speedMultiplier, float deltaTime) {
  assert(enemy.type == EnemyKind::VenoxaridBehemoth);
  enemy.state = EnemyState::Chase;
  enemy.vx = 0.0f;
  enemy.vy = 0.0f;
  if (enemy.bracedMs > 0.0f) {
    enemy.targetPlayerId = 0;
    return;
  }

  Target ship;
  ship.valid = true;
  ship.isShip = true;
  shipPoint(enemy.x, enemy.y, ship.x, ship.y);
  bool hull = ship.x != shipX || ship.y != shipY;
  ship.radius = hull ? HULL_REACH : SHIP_REACH;
  float dx = ship.x - enemy.x;
  float dy = ship.y - enemy.y;
  float d = std::sqrt(dx * dx + dy * dy);
  float dirX = d > 0.001f ? dx / d : 0.0f;
  float dirY = d > 0.001f ? dy / d : 0.0f;

  // A living hero touching its front holds it.
  const Player* blocker = nullptr;
  float best = enemy.radius + Arena::Tuning::PLAYER_RADIUS +
               Arena::Tuning::BEHEMOTH_BLOCK_SLACK;
  for (const auto& [id, player] : players) {
    if (player.isDead()) continue;
    if (combat && !combat->isTargetable(player)) continue;
    if (combat && combat->effects().getPlayerEffects(id).hasEffect(
                      EffectType::Stunned)) {
      continue;  // flattened: it walks over them
    }
    float px = player.x - enemy.x;
    float py = player.y - enemy.y;
    float pd = std::sqrt(px * px + py * py);
    if (pd > best) continue;
    if (pd > 0.001f && (px * dirX + py * dirY) / pd < 0.2f) continue;
    best = pd;
    blocker = &player;
  }

  // Anyone in its way makes it stop for one smash (not once it has reached
  // the hull); only a hero who stands firm holds it, and only a hold winds
  // it.
  bool atHull = shipAttackable && d <= ship.radius + enemy.attackRange;
  if (blocker && !standsFirm(*blocker)) {
    if (enemy.cooldownMs <= 0.0f && !atHull) {
      Target target;
      target.valid = true;
      target.id = blocker->id;
      target.x = blocker->x;
      target.y = blocker->y;
      target.radius = Arena::Tuning::PLAYER_RADIUS;
      enemy.targetPlayerId = blocker->id;
      enemy.holdMs = 0.0f;
      beginAttack(enemy, target);
      return;
    }
    blocker = nullptr;  // it walks over them
  }

  if (blocker) {
    enemy.targetPlayerId = blocker->id;
    enemy.holdMs += deltaTime;
    enemy.heldTotalMs += deltaTime;
    if (enemy.holdMs >= Arena::Tuning::BEHEMOTH_HOLD_TO_BRACE_MS) {
      enemy.holdMs = 0.0f;
      enemy.bracedMs = Arena::Tuning::BEHEMOTH_BRACED_MS;
      enemy.netFlags |= EnemyFlags::Braced;
      if (combat) {
        combat->fxRing(enemy.x, enemy.y, enemy.radius + 40.0f,
                       VfxTheme::Neutral);
      }
      return;
    }
    if (enemy.cooldownMs <= 0.0f) {
      Target target;
      target.valid = true;
      target.id = blocker->id;
      target.x = blocker->x;
      target.y = blocker->y;
      target.radius = Arena::Tuning::PLAYER_RADIUS;
      beginAttack(enemy, target);
    }
    return;
  }

  enemy.holdMs = 0.0f;
  enemy.targetPlayerId = 0;
  if (!shipAttackable) return;
  if (atHull) {
    if (enemy.cooldownMs <= 0.0f) beginAttack(enemy, ship);
    return;
  }
  if (!canMove) return;
  float speed = enemy.speed * speedMultiplier;
  float dt = deltaTime / 1000.0f;
  enemy.vx = dirX * speed;
  enemy.vy = dirY * speed;
  enemy.x += enemy.vx * dt;
  enemy.y += enemy.vy * dt;
  separate(enemy);
  if (combat) {
    combat->clampToWorld(enemy.x, enemy.y);
    if (const CollisionSystem* solid = combat->collisionSystem()) {
      solid->pushOutOfTerrain(enemy.x, enemy.y, ENEMY_TERRAIN_RADIUS);
    }
  }
}

bool EnemySystem::standsFirm(const Player& player) const {
  const Arena::KitInfo* kit = Arena::kitInfo(player.characterId);
  // Valthor stands firm in his domain only, as does whoever he lends it to.
  if (player.shelterMs > 0.0f) return true;
  if (kit && kit->archetype == Arena::Archetype::Defender &&
      player.characterId != Arena::CharacterId::Valthor)
    return true;
  if (!combat) return false;
  const ActiveEffects& fx = combat->effects().getPlayerEffects(player.id);
  return fx.hasEffect(EffectType::Guard) ||
         fx.hasEffect(EffectType::Fortified) ||
         fx.hasEffect(EffectType::Berserk);
}

bool EnemySystem::shipPoint(float x, float y, float& outX, float& outY) const {
  outX = shipX;
  outY = shipY;
  const CollisionSystem* solid = combat ? combat->collisionSystem() : nullptr;
  if (!solid) return false;
  float best = -1.0f;
  for (const auto& shape : solid->getShapes()) {
    if (!solid->isActiveHull(shape)) continue;
    float cx, cy;
    CollisionSystem::closestPoint(shape.aabb, x, y, cx, cy);
    float d = distance(x, y, cx, cy);
    if (best < 0.0f || d < best) {
      best = d;
      outX = cx;
      outY = cy;
    }
  }
  return best >= 0.0f && best < 0.5f;
}

void EnemySystem::separate(Enemy& enemy) {
  // Cheap crowd separation so packs surround instead of stacking.
  for (auto& [id, other] : enemies) {
    if (id == enemy.id || other.state == EnemyState::Dead) continue;
    float dx = enemy.x - other.x;
    float dy = enemy.y - other.y;
    float minDist = (enemy.radius + other.radius) * 0.85f;
    float d2 = dx * dx + dy * dy;
    if (d2 >= minDist * minDist) continue;
    float d = std::sqrt(d2);
    if (d < 0.01f) {
      // Perfectly stacked: nudge along a stable direction.
      dx = (enemy.id % 2 == 0) ? 1.0f : -1.0f;
      dy = (enemy.id % 3 == 0) ? 1.0f : -0.5f;
      d = std::sqrt(dx * dx + dy * dy);
    }
    float push = (minDist - d) * 0.5f;
    // Heavier enemies give way less.
    float share = other.radius / (enemy.radius + other.radius);
    enemy.x += dx / d * push * share * 2.0f;
    enemy.y += dy / d * push * share * 2.0f;
  }
}

void EnemySystem::noteTelegraph(Enemy& enemy, const char* mechanic, float x,
                                float y, float dirX, float dirY, float radius,
                                float halfAngleDeg, float windupMs,
                                bool basic, float lineHalfWidth) {
  enemy.tell.active = true;
  enemy.tell.basic = basic;
  enemy.tell.cone = halfAngleDeg < 180.0f;
  enemy.tell.x = x;
  enemy.tell.y = y;
  enemy.tell.dirX = dirX;
  enemy.tell.dirY = dirY;
  enemy.tell.radius = radius;
  enemy.tell.halfAngleDeg = halfAngleDeg;
  HealthLedger::Danger danger;
  danger.enemyId = enemy.id;
  danger.mechanic = mechanic;
  danger.shape = halfAngleDeg < 180.0f ? HealthLedger::Danger::Shape::Cone
                                       : HealthLedger::Danger::Shape::Circle;
  danger.x = x;
  danger.y = y;
  danger.dirX = dirX;
  danger.dirY = dirY;
  danger.radius = radius;
  danger.halfAngleDeg = halfAngleDeg;
  if (lineHalfWidth > 0.0f) {
    danger.shape = HealthLedger::Danger::Shape::Line;
    danger.halfWidth = lineHalfWidth;
  }
  danger.windupMs = windupMs;
  danger.targetId = enemy.targetPlayerId;
  danger.basic = basic;
  enemy.dangerId = HealthLedger::noteDanger(danger);
}

void EnemySystem::beginAttack(Enemy& enemy, const Target& target) {
  const Arena::EnemyKindDef& def = Arena::enemyDef(enemy.type);
  enemy.dangerId = 0;
  enemy.tell = Enemy::Telegraph{};

  enemy.state = EnemyState::Attack;
  enemy.windupTotalMs = def.windupMs;
  enemy.windupMs = def.windupMs;
  enemy.aimX = target.x;
  enemy.aimY = target.y;
  enemy.aimedAtShip = target.isShip;
  enemy.vx = 0.0f;
  enemy.vy = 0.0f;
  // An Enforcer's Frenzy: each swing adds a stack.
  if (enemy.mob == Arena::InstanceMob::Enforcer) {
    enemy.frenzy = std::min(Arena::Tuning::Inst::FRENZY_MAX, enemy.frenzy + 1);
  }
  // A Brute's every Nth swing is a Crushing Blow, with a long tell.
  enemy.heavyBlow = false;
  if (enemy.packRole == Arena::PackRole::Brute && !target.isShip) {
    enemy.swings++;
    if (enemy.swings % Arena::Tuning::BRUTE_HEAVY_EVERY == 0) {
      enemy.heavyBlow = true;
      packTally.heavyStarted++;
      enemy.windupMs = enemy.windupTotalMs =
          Arena::Tuning::BRUTE_HEAVY_WINDUP_MS;
    }
  }

  if (!combat) return;

  float dx = target.x - enemy.x;
  float dy = target.y - enemy.y;
  float d = std::sqrt(dx * dx + dy * dy);
  float dirX = d > 0.001f ? dx / d : 1.0f;
  float dirY = d > 0.001f ? dy / d : 0.0f;

  GameEventPacket attack;
  attack.kind = GameEventKind::EnemyAttack;
  attack.sourceId = enemy.id;
  attack.sourceIsEnemy = true;
  attack.x = enemy.x;
  attack.y = enemy.y;
  attack.x2 = target.x;
  attack.y2 = target.y;
  attack.value = enemy.windupMs;
  combat->emit(attack);
  if (enemy.heavyBlow) {
    // The Crushing Blow's tell: a wide red cone, held for the long wind-up.
    combat->fxTelegraphCone(enemy.x, enemy.y, dirX, dirY,
                            enemy.attackRange + 60.0f, 70.0f, enemy.windupMs);
    // What it really hits (resolveAttack): a swarmer body's wide bite, or
    // a brute body's slam on where the target stood.
    if (enemy.isBoss()) {
      // Hammer Arm: the tank takes it (a defensive, the healer's
      // attention); noted as basic, so nobody steps out of it.
      noteTelegraph(enemy, "Hammer Arm", enemy.aimX, enemy.aimY, 0, 0, 100.0f,
                    180.0f, enemy.windupMs, true);
      enemy.boss.hammers++;
    } else if (!target.isShip && def.tier == EnemyTier::Brute) {
      noteTelegraph(enemy, "Crushing Blow", enemy.aimX, enemy.aimY, 0, 0,
                    100.0f, 180.0f, enemy.windupMs, false);
    } else if (!target.isShip && def.tier == EnemyTier::Swarmer) {
      noteTelegraph(enemy, "Crushing Blow", enemy.x, enemy.y, dirX, dirY,
                    enemy.attackRange + 60.0f, 70.0f, enemy.windupMs, false);
    }
    return;
  }
  // A Hex totem planting itself (#126): its whole field lights up for the
  // windup, so the crew sees where not to stand before it takes hold.
  if (enemy.type == EnemyKind::VenoxaridHexTotem) {
    enemy.aimX = enemy.x;
    enemy.aimY = enemy.y;
    combat->fxTelegraphCircle(enemy.x, enemy.y, Arena::Tuning::HEX_FIELD_RADIUS,
                              enemy.windupMs, VfxTheme::Shadow);
    return;
  }
  // The Bruiser's haymaker (#126): a short cone at its target.
  if (enemy.type == EnemyKind::VenoxaridBruiser) {
    combat->fxTelegraphCone(enemy.x, enemy.y, dirX, dirY,
                            Arena::Tuning::BRUISER_REACH,
                            Arena::Tuning::BRUISER_CONE_HALF_DEG,
                            enemy.windupMs);
    if (!target.isShip) {
      noteTelegraph(enemy, "Bruiser haymaker", enemy.x, enemy.y, dirX, dirY,
                    Arena::Tuning::BRUISER_REACH,
                    Arena::Tuning::BRUISER_CONE_HALF_DEG, enemy.windupMs,
                    false);
    }
    return;
  }

  switch (def.tier) {
    case EnemyTier::Swarmer:
      // Quick bite: a small cone so the direction is readable.
      combat->fxTelegraphCone(enemy.x, enemy.y, dirX, dirY,
                              enemy.attackRange + 26.0f, 40.0f, def.windupMs);
      if (!target.isShip) {
        noteTelegraph(enemy, "swing", enemy.x, enemy.y, dirX, dirY,
                      enemy.attackRange + 26.0f, 45.0f, def.windupMs, true);
      }
      break;
    case EnemyTier::Caster:
      // The shot itself is the tell; a thin cone shows the firing line.
      combat->fxTelegraphCone(enemy.x, enemy.y, dirX, dirY, 90.0f, 12.0f,
                              def.windupMs);
      break;
    case EnemyTier::Brute: {
      // Slam lands a little in front of the brute.
      enemy.aimX = enemy.x + dirX * 55.0f;
      enemy.aimY = enemy.y + dirY * 55.0f;
      combat->fxTelegraphCircle(enemy.aimX, enemy.aimY, 100.0f, def.windupMs);
      if (!target.isShip) {
        noteTelegraph(enemy, "slam", enemy.aimX, enemy.aimY, 0, 0, 100.0f,
                      180.0f, def.windupMs, true);
      }
      break;
    }
    case EnemyTier::Boss: {
      bool enraged = enemy.health < enemy.maxHealth * 0.35f;
      enemy.bossMove = (enemy.bossMove + 1) % 4;
      float windup = enraged ? def.windupMs * 0.75f : def.windupMs;
      enemy.windupMs = enemy.windupTotalMs = windup;
      if (enemy.bossMove == 0) {
        // Slam on the target's position.
        combat->fxTelegraphCircle(enemy.aimX, enemy.aimY, 190.0f, windup);
        noteTelegraph(enemy, "boss Slam", enemy.aimX, enemy.aimY, 0, 0, 190.0f,
                      180.0f, windup, false);
      } else if (enemy.bossMove == 1) {
        // Nova: ring of projectiles from the boss.
        combat->fxTelegraphCircle(enemy.x, enemy.y, 120.0f, windup);
      } else if (enemy.bossMove == 2) {
        // Sweep: wide cone in front.
        combat->fxTelegraphCone(enemy.x, enemy.y, dirX, dirY, 330.0f, 50.0f,
                                windup);
        noteTelegraph(enemy, "boss Sweep", enemy.x, enemy.y, dirX, dirY, 330.0f,
                      50.0f, windup, false);
      } else {
        // Summon: brood erupts around the boss.
        combat->fxTelegraphCircle(enemy.x, enemy.y, 240.0f, windup,
                                  VfxTheme::Shadow);
      }
      break;
    }
  }
}

void EnemySystem::woundPlayer(Arena::EnemyKind kind, uint32_t enemyId,
                              Player& victim, int stacks, int capOverride) {
  if (!combat || stacks <= 0) return;
  if (woundRules.scales) {
    float mult = damageMultiplier;
    if (Arena::questionFor(kind)) mult *= questionDamageMultiplier;
    float owed = stacks * mult + woundCarry[enemyId];
    stacks = static_cast<int>(owed);
    woundCarry[enemyId] = owed - stacks;
    if (stacks <= 0) return;
  }
  int cap = woundRules.otherCap;
  if (kind == Arena::EnemyKind::VenoxaridGrunt) cap = woundRules.gruntCap;
  if (kind == Arena::EnemyKind::VenoxaridBehemoth) cap = woundRules.behemothCap;
  if (capOverride > 0) cap = cap > 0 ? std::min(cap, capOverride) : capOverride;
  if (cap > 0) {
    const int have =
        combat->effects().getPlayerEffects(victim.id).getStacks(EffectType::Wound);
    stacks = std::min(stacks, cap - have);
    if (stacks <= 0) return;
  }
  combat->applyToPlayer(victim, EffectType::Wound, stacks, enemyId, -1.0f,
                        woundRules.refresh);
}

void EnemySystem::resolveAttack(Enemy& enemy,
                                std::unordered_map<uint32_t, Player>& players,
                                EffectManager* effectManager) {
  // The hits landing now came from the telegraph it wound up (shots and
  // pools it leaves land later, outside this).
  HealthLedger::DangerScope danger(enemy.dangerId);
  enemy.dangerId = 0;
  enemy.tell.active = false;
  if (enemy.channeling) {
    if (enemy.packRole == Arena::PackRole::Hexer) {
      finishVolley(enemy, players);
    } else {
      finishRally(enemy, effectManager);
    }
    return;
  }
  // A Hex totem's windup was its planting (#126): from now on it is a
  // fixture and its field is live.
  if (enemy.type == EnemyKind::VenoxaridHexTotem) {
    enemy.hexPlanted = true;
    enemy.hexTickMs = 0.0f;
    enemy.vx = enemy.vy = 0.0f;
    enemy.targetPlayerId = 0;
    if (combat) {
      combat->fxRing(enemy.x, enemy.y, Arena::Tuning::HEX_FIELD_RADIUS,
                     VfxTheme::Shadow);
    }
    return;
  }
  if (!combat) return;
  const Arena::EnemyKindDef& def = Arena::enemyDef(enemy.type);
  Genus genus = def.genus;
  VfxTheme theme = themeFor(genus);
  uint32_t selfId = enemy.id;

  float damage = enemy.damage;
  bool confused = false;
  if (effectManager) {
    auto mods = effectManager->calculateModifiers(enemy.id, true);
    damage *= mods.damageDealtMultiplier;
    confused = effectManager->getEnemyEffects(enemy.id)
                   .hasEffect(EffectType::Confused);
  }
  // Weakened's share of every blow below, wherever it lands (metrics).
  const AbilitySystem::HitNote note = combat->hitNoteFor(enemy);
  const bool heavy = enemy.heavyBlow;
  enemy.heavyBlow = false;
  if (heavy) damage *= Arena::Tuning::BRUTE_HEAVY_MULT;
  const bool brute = enemy.packRole == Arena::PackRole::Brute;

  float dx = enemy.aimX - enemy.x;
  float dy = enemy.aimY - enemy.y;
  float d = std::sqrt(dx * dx + dy * dy);
  float dirX = d > 0.001f ? dx / d : 1.0f;
  float dirY = d > 0.001f ? dy / d : 0.0f;

  // Genus flavour applied to whoever gets hit.
  const Arena::EnemyKind kind = enemy.type;
  auto afflict = [this, genus, selfId, brute, kind](Player& victim,
                                                    bool heavy) {
    switch (genus) {
      case Genus::Venoxarid:
        // A Brute's bleed stops stacking at a cap the healer can see.
        woundPlayer(kind, selfId, victim, heavy ? 2 : 1,
                    brute ? Arena::Tuning::BRUTE_WOUND_CAP : 0);
        break;
      case Genus::Cerebrian:
        combat->applyToPlayer(victim, EffectType::Weakened, 1, selfId);
        if (heavy) {
          combat->applyToPlayer(victim, EffectType::Silenced, 1, selfId,
                                1500.0f);
        }
        break;
      case Genus::Frigidariant:
        combat->applyToPlayer(victim, EffectType::Slow, heavy ? 2 : 1, selfId);
        if (heavy) {
          combat->applyToPlayer(victim, EffectType::Snared, 1, selfId, 900.0f);
        }
        break;
      case Genus::Magnarok:
        if (heavy) woundPlayer(kind, selfId, victim, 2);
        break;
      default:
        break;
    }
  };

  if (def.tier == EnemyTier::Boss) {
    resolveBossAttack(enemy, players);
    return;
  }

  // Confused enemies hit their neighbours instead of players.
  if (confused) {
    combat->fxBurst(enemy.aimX, enemy.aimY, 50.0f, VfxTheme::Psychic);
    std::vector<uint32_t> victims;
    for (auto& [id, other] : enemies) {
      if (id == selfId || other.state == EnemyState::Dead) continue;
      if (Ground::inCircle(enemy.aimX, enemy.aimY, 60.0f, other.x, other.y,
                           other.radius)) {
        victims.push_back(id);
      }
    }
    // Puppeteer: the player who confused it owns the hit (double damage,
    // and kills count as theirs).
    uint32_t owner = Infusions::puppeteerOf(*combat, enemy);
    float mult = owner != 0 ? 4.0f : 2.0f;
    for (uint32_t id : victims) {
      if (Enemy* other = find(id)) {
        combat->damageEnemy(owner, *other, damage * mult, DamageFlag::Proc);
      }
    }
    return;
  }

  // Raiders chewing on the ship: the nearest face of the hull (or its
  // centre, on a map without a hull), if they are still in reach of it.
  float hullX = shipX, hullY = shipY;
  if (enemy.targetShip && shipAttackable && enemy.aimedAtShip) {
    shipPoint(enemy.x, enemy.y, hullX, hullY);
  }
  bool hasHull = hullX != shipX || hullY != shipY;
  if (enemy.targetShip && shipAttackable && enemy.aimedAtShip &&
      distance(enemy.x, enemy.y, hullX, hullY) <=
          (hasHull ? HULL_REACH : SHIP_REACH) + enemy.attackRange + 30.0f) {
    combat->fxBurst(hullX + dirX * -20.0f, hullY + dirY * -20.0f, 40.0f, theme);
    if (enemy.type == EnemyKind::VenoxaridBehemoth) {
      damage *= Arena::Tuning::BEHEMOTH_SHIP_DAMAGE;
    }
    shipDamage[static_cast<int>(enemy.type)] += damage;
    if (onShipDamaged) onShipDamaged(damage);
    return;
  }

  if (enemy.type == EnemyKind::VenoxaridBruiser) {
    resolveBruiser(enemy, damage, dirX, dirY);
    return;
  }
  // Damage prevented (Kite): the hero this telegraphed hit was aimed at got
  // clear of it. Checked after the hit; casters' shots are not counted.
  const uint32_t aimedAt = enemy.targetPlayerId;
  bool aimedHit = false;
  auto creditDodge = [&]() {
    if (aimedAt == 0 || aimedHit) return;
    auto it = players.find(aimedAt);
    if (it != players.end()) combat->creditDodge(it->second, damage);
  };

  switch (def.tier) {
    case EnemyTier::Swarmer: {
      float reach = enemy.attackRange + 26.0f + (heavy ? 34.0f : 0.0f);
      combat->fxSlash(enemy.x, enemy.y, dirX, dirY, reach, heavy ? 140.0f : 80.0f,
                      theme);
      if (heavy) combat->fxBurst(enemy.aimX, enemy.aimY, 60.0f, theme);
      combat->playersInCone(
          enemy.x, enemy.y, dirX, dirY, reach, heavy ? 70.0f : 45.0f,
          [&](Player& victim) {
            if (victim.id == aimedAt) aimedHit = true;
            AbilitySystem::HitScope hit(*combat, note);
            float dealt =
                combat->damagePlayer(victim, damage, selfId, DamageFlag::Melee);
            if (dealt > 0.0f) afflict(victim, heavy);
            // A Gutter Thug's Leech Bite heals it.
            // A Bleeder's Bloodletting: a puddle under whoever it hit.
            if (dealt > 0.0f && enemy.mob == Arena::InstanceMob::Bleeder) {
              bloodPuddle(enemy, victim);
            }
            if (dealt > 0.0f && enemy.mob == Arena::InstanceMob::Thug) {
              enemy.health = std::min(
                  enemy.maxHealth,
                  enemy.health + dealt * Arena::Tuning::Inst::LEECH_SHARE);
            }
            if (heavy) {
              packTally.heavyBlows++;
              if (const Arena::KitInfo* kit = Arena::kitInfo(victim.characterId)) {
                packTally.heavyBlowDamage[static_cast<int>(
                    Arena::combatArchetype(*kit, victim.resource))] += dealt;
              }
            }
          });
      creditDodge();
      break;
    }
    case EnemyTier::Caster: {
      AbilitySystem::Projectile shot;
      shot.fromEnemy = true;
      shot.ownerId = selfId;
      shot.x = enemy.x + dirX * 20.0f;
      shot.y = enemy.y + dirY * 20.0f;
      const float speed = 380.0f;
      shot.vx = dirX * speed;
      shot.vy = dirY * speed;
      shot.radius = 11.0f;
      shot.lifeMs = 1500.0f;
      shot.theme = theme;
      AbilitySystem* sys = combat;
      shot.onHitPlayer = [sys, damage, selfId, afflict, note](
                             AbilitySystem::Projectile&, Player& victim) {
        AbilitySystem::HitScope hit(*sys, note);
        float dealt = sys->damagePlayer(victim, damage, selfId);
        if (dealt > 0.0f) afflict(victim, false);
      };
      // Poison and fire shots leave a hazard where they land.
      if (genus == Genus::Venoxarid || genus == Genus::Magnarok) {
        shot.onEnd = [this, sys, genus, theme, selfId,
                      kind](AbilitySystem::Projectile& p) {
          AbilitySystem::Zone pool;
          pool.fromEnemy = true;
          pool.ownerId = selfId;
          pool.x = p.x;
          pool.y = p.y;
          pool.radius = 55.0f;
          pool.lifeMs = 3000.0f;
          pool.tickMs = 600.0f;
          pool.theme = theme;
          pool.variant = 1;
          pool.onPlayerTick = [this, sys, genus, selfId,
                               kind](AbilitySystem::Zone&, Player& victim) {
            if (genus == Genus::Venoxarid) {
              woundPlayer(kind, selfId, victim, 1);
            } else {
              sys->damagePlayer(victim, 6.0f, selfId, DamageFlag::Dot);
            }
          };
          sys->spawnZone(pool);
        };
      }
      combat->spawnProjectile(shot);
      break;
    }
    case EnemyTier::Brute: {
      const float radius = 100.0f;
      const bool behemoth = enemy.type == EnemyKind::VenoxaridBehemoth;
      combat->fxBurst(enemy.aimX, enemy.aimY, radius, theme);
      combat->fxRing(enemy.aimX, enemy.aimY, radius + 20.0f, theme);
      combat->playersInCircle(enemy.aimX, enemy.aimY, radius,
                              [&](Player& victim) {
                                if (victim.id == aimedAt) aimedHit = true;
                                // Checked before the hit eats the Guard.
                                if (behemoth && !standsFirm(victim)) {
                                  combat->applyToPlayer(
                                      victim, EffectType::Stunned, 1, selfId,
                                      Arena::Tuning::BEHEMOTH_FLATTEN_MS);
                                }
                                AbilitySystem::HitScope hit(*combat, note);
                                float dealt = combat->damagePlayer(
                                    victim, damage, selfId, DamageFlag::Melee);
                                if (dealt > 0.0f) afflict(victim, true);
                              });
      creditDodge();
      if (genus == Genus::Magnarok || genus == Genus::Venoxarid) {
        AbilitySystem* sys = combat;
        AbilitySystem::Zone pool;
        pool.fromEnemy = true;
        pool.ownerId = selfId;
        pool.x = enemy.aimX;
        pool.y = enemy.aimY;
        pool.radius = 80.0f;
        pool.lifeMs = 3500.0f;
        pool.tickMs = 600.0f;
        pool.theme = theme;
        pool.variant = 1;
        pool.onPlayerTick = [this, sys, genus, selfId,
                             kind](AbilitySystem::Zone&, Player& victim) {
          if (genus == Genus::Venoxarid) {
            woundPlayer(kind, selfId, victim, 1);
          } else {
            sys->damagePlayer(victim, 8.0f, selfId, DamageFlag::Dot);
          }
        };
        combat->spawnZone(pool);
      }
      break;
    }
    default:
      break;
  }
}

void EnemySystem::resolveBossAttack(
    Enemy& enemy, std::unordered_map<uint32_t, Player>& players) {
  (void)players;
  uint32_t selfId = enemy.id;
  float damage = enemy.damage;
  AbilitySystem* sys = combat;

  float dx = enemy.aimX - enemy.x;
  float dy = enemy.aimY - enemy.y;
  float d = std::sqrt(dx * dx + dy * dy);
  float dirX = d > 0.001f ? dx / d : 1.0f;
  float dirY = d > 0.001f ? dy / d : 0.0f;
  bool enraged = enemy.health < enemy.maxHealth * 0.35f;

  if (enemy.bossMove == 0) {
    // Slam
    const float radius = 190.0f;
    combat->fxBurst(enemy.aimX, enemy.aimY, radius, VfxTheme::Shadow);
    combat->fxRing(enemy.aimX, enemy.aimY, radius + 40.0f, VfxTheme::Blood);
    combat->playersInCircle(enemy.aimX, enemy.aimY, radius,
                            [&](Player& victim) {
                              sys->damagePlayer(victim, damage, selfId,
                                                DamageFlag::Melee);
                              sys->applyToPlayer(victim, EffectType::Vulnerable,
                                                 1, selfId);
                            });
  } else if (enemy.bossMove == 1) {
    // Nova: one projectile per genus colour, twice as many when enraged.
    int count = enraged ? 20 : 12;
    float offset = sys->randomRange(0.0f, 2.0f * PI);
    static const VfxTheme THEMES[4] = {VfxTheme::Poison, VfxTheme::Psychic,
                                       VfxTheme::Ice, VfxTheme::Fire};
    for (int i = 0; i < count; i++) {
      float angle = offset + (2.0f * PI * i) / count;
      AbilitySystem::Projectile shot;
      shot.fromEnemy = true;
      shot.ownerId = selfId;
      shot.x = enemy.x + std::cos(angle) * 50.0f;
      shot.y = enemy.y + std::sin(angle) * 50.0f;
      shot.vx = std::cos(angle) * 300.0f;
      shot.vy = std::sin(angle) * 300.0f;
      shot.radius = 13.0f;
      shot.lifeMs = 2600.0f;
      shot.theme = THEMES[i % 4];
      int flavour = i % 4;
      shot.onHitPlayer = [sys, damage, selfId, flavour](
                             AbilitySystem::Projectile&, Player& victim) {
        if (sys->damagePlayer(victim, damage * 0.45f, selfId) <= 0.0f) return;
        static const EffectType AFFLICTIONS[4] = {
            EffectType::Wound, EffectType::Weakened, EffectType::Slow,
            EffectType::Vulnerable};
        sys->applyToPlayer(victim, AFFLICTIONS[flavour], 1, selfId);
      };
      combat->spawnProjectile(shot);
    }
    combat->fxRing(enemy.x, enemy.y, 140.0f, VfxTheme::Shadow);
  } else if (enemy.bossMove == 2) {
    // Sweep
    const float range = 330.0f;
    combat->fxCone(enemy.x, enemy.y, dirX, dirY, range, 100.0f,
                   VfxTheme::Blood);
    combat->playersInCone(enemy.x, enemy.y, dirX, dirY, range, 50.0f,
                          [&](Player& victim) {
                            sys->damagePlayer(victim, damage * 0.8f, selfId,
                                              DamageFlag::Melee);
                            sys->applyToPlayer(victim, EffectType::Slow, 2,
                                               selfId);
                          });
  } else {
    // Summon a brood of swarmers from a random genus.
    std::uniform_int_distribution<int> genusPick(1, Arena::GENUS_COUNT);
    Genus genus = Arena::fieldedGenus(static_cast<Genus>(genusPick(rng)));
    int count = enraged ? 7 : 5;
    combat->fxRing(enemy.x, enemy.y, 240.0f, VfxTheme::Shadow);
    for (int i = 0; i < count; i++) {
      float angle = (2.0f * PI * i) / count;
      float sx = enemy.x + std::cos(angle) * 170.0f;
      float sy = enemy.y + std::sin(angle) * 170.0f;
      combat->clampToWorld(sx, sy);
      EnemyKind kind = Arena::enemyKindFor(genus, EnemyTier::Swarmer);
      spawn(kind, sx, sy);
      GameEventPacket puff;
      puff.kind = GameEventKind::SpawnPuff;
      puff.x = sx;
      puff.y = sy;
      puff.param2 = static_cast<uint8_t>(themeFor(genus));
      combat->emit(puff);
    }
  }
}

void EnemySystem::damageEnemy(uint32_t enemyId, float damage,
                              uint32_t attackerId) {
  auto it = enemies.find(enemyId);
  if (it == enemies.end()) return;
  Enemy& enemy = it->second;
  if (enemy.state == EnemyState::Dead) return;

  // The Diver is never hurt (issue #107), but it knows who swung at it:
  // whoever catches it with a shove gets the kill.
  if (enemy.type == EnemyKind::VenoxaridDiver) {
    if (attackerId != 0) enemy.lastHitBy = attackerId;
    return;
  }

  damage = bossTakes(enemy, damage);  // a Refit shield first
  if (enemy.bound || enemy.egg) damage = 0.0f;     // the Colossus, while a conduit stands
  enemy.health -= damage;
  // A Coil Spawn's wounds are its Overlord's too.
  if (enemy.mob == Arena::InstanceMob::CoilSpawn) {
    mirrorToOverlord(enemy, std::min(damage, damage + enemy.health), attackerId);
  }
  enemy.sinceHurtMs = 0.0f;
  if (attackerId != 0) {
    enemy.lastHitBy = attackerId;
    enemy.passive = false;
    // Provoked: leave the camp and give chase (an instance mob brings its
    // pack).
    if (enemy.campGuard && enemy.mob != Arena::InstanceMob::None &&
        enemy.mob != Arena::InstanceMob::Pylon) {
      engagePack(enemy, attackerId);
    }
    enemy.campGuard = false;
  }
  if (enemy.health <= 0.0f) kill(enemy, attackerId);
}

// ---------------------------------------------------------------------------
// The Diver (issue #107)
// ---------------------------------------------------------------------------

bool EnemySystem::diverCaughtBy(const Enemy& enemy,
                                EffectManager* effectManager,
                                uint32_t& catcher) const {
  catcher = 0;
  // Stun, snare, slow (a human's call, for now) or a grab.
  if (effectManager) {
    for (const EffectInstance& e :
         effectManager->getEnemyEffects(enemy.id).effects) {
      if (e.type == EffectType::Stunned || e.type == EffectType::Snared ||
          e.type == EffectType::Slow || e.type == EffectType::Grappled) {
        catcher = e.sourceId;
        return true;
      }
    }
  }
  // Knocked up, or shoved or pulled for real (a hit's nudge is not enough).
  if (enemy.airMs > 0.0f || (enemy.knockMs > 0.0f && !enemy.knockSoft)) {
    catcher = enemy.lastHitBy;
    return true;
  }
  return false;
}

const Player* EnemySystem::pickDiveVictim(
    const Enemy& enemy,
    const std::unordered_map<uint32_t, Player>& players) const {
  // The most alone, or the most hurt: how far to the nearest crewmate
  // (up to 800 px counts) plus how much health is missing.
  const Player* best = nullptr;
  float bestScore = -1.0f;
  for (const auto& [id, p] : players) {
    if (p.isDead() || p.characterId == 0) continue;
    if (combat && !combat->isTargetable(p)) continue;
    if (distance(enemy.x, enemy.y, p.x, p.y) > Arena::Tuning::DIVER_POUNCE_RANGE) {
      continue;
    }
    float nearest = 800.0f;
    for (const auto& [otherId, other] : players) {
      if (otherId == id || other.isDead() || other.characterId == 0) continue;
      nearest = std::min(nearest, distance(p.x, p.y, other.x, other.y));
    }
    float hurt = 1.0f - p.health / std::max(1.0f, p.maxHealth);
    float score = nearest / 800.0f + hurt;
    if (score > bestScore) {
      bestScore = score;
      best = &p;
    }
  }
  return best;
}

void EnemySystem::updateDiver(Enemy& enemy,
                              std::unordered_map<uint32_t, Player>& players,
                              EffectManager* effectManager, float deltaTime) {
  namespace T = Arena::Tuning;
  const float dt = deltaTime / 1000.0f;
  // The pounce and maul are fixed amounts; scale them like enemy.damage.
  const float diverScale = damageMultiplier * questionDamageMultiplier;

  uint32_t catcher = 0;
  if (diverCaughtBy(enemy, effectManager, catcher)) {
    enemy.caught = true;
    enemy.netFlags2 |= EnemyFlags2::DiverCaught;
    enemy.airMs = 0.0f;
    enemy.knockMs = 0.0f;
    if (combat) combat->fxBurst(enemy.x, enemy.y, 60.0f, VfxTheme::Steel);
    kill(enemy, catcher);
    return;
  }
  // Nothing else sticks: hits, damage over time, buffs and debuffs.
  if (effectManager) {
    effectManager->mutableEffects(enemy.id, true).effects.clear();
  }
  enemy.knockMs = 0.0f;  // a nudge does not move it either
  enemy.hitStopMs = 0.0f;
  enemy.health = enemy.maxHealth;

  auto victimIt = players.find(enemy.diveVictim);
  Player* victim = victimIt != players.end() ? &victimIt->second : nullptr;
  bool victimGone = !victim || victim->isDead() ||
                    (combat && !combat->isTargetable(*victim));

  switch (enemy.dive) {
    case Enemy::Dive::Stalk: {
      enemy.state = EnemyState::Chase;
      enemy.targetPlayerId = 0;
      // Out past the crew's sight, circling slowly.
      float cx = 0.0f, cy = 0.0f;
      int n = 0;
      for (const auto& [id, p] : players) {
        if (p.isDead() || p.characterId == 0) continue;
        cx += p.x;
        cy += p.y;
        n++;
      }
      if (n == 0) {
        enemy.state = EnemyState::Idle;
        enemy.vx = enemy.vy = 0.0f;
        return;
      }
      cx /= n;
      cy /= n;
      float spread = 0.0f;
      for (const auto& [id, p] : players) {
        if (p.isDead() || p.characterId == 0) continue;
        spread = std::max(spread, distance(cx, cy, p.x, p.y));
      }
      if (enemy.diveCdMs < 0.0f) {
        enemy.diveCdMs = T::DIVER_FIRST_MS;
        enemy.stalkAngle = std::atan2(enemy.y - cy, enemy.x - cx);
      }
      enemy.stalkAngle += 0.15f * dt;
      float gx = cx + std::cos(enemy.stalkAngle) * (spread + T::DIVER_STALK_RANGE);
      float gy = cy + std::sin(enemy.stalkAngle) * (spread + T::DIVER_STALK_RANGE);
      if (combat) combat->clampToWorld(gx, gy);
      float dx = gx - enemy.x, dy = gy - enemy.y;
      float d = std::sqrt(dx * dx + dy * dy);
      if (d > 12.0f) {
        enemy.vx = dx / d * enemy.speed;
        enemy.vy = dy / d * enemy.speed;
        enemy.x += enemy.vx * dt;
        enemy.y += enemy.vy * dt;
        if (combat) {
          combat->clampToWorld(enemy.x, enemy.y);
          if (const CollisionSystem* solid = combat->collisionSystem()) {
            solid->pushOutOfTerrain(enemy.x, enemy.y, ENEMY_TERRAIN_RADIUS);
          }
        }
      } else {
        enemy.vx = enemy.vy = 0.0f;
      }
      enemy.diveCdMs = std::max(0.0f, enemy.diveCdMs - deltaTime);
      if (enemy.diveCdMs > 0.0f) return;
      const Player* pick = pickDiveVictim(enemy, players);
      if (!pick) return;
      enemy.dive = Enemy::Dive::Mark;
      enemy.diveVictim = pick->id;
      enemy.diveMs = 0.0f;
      enemy.divesStarted++;
      return;
    }

    case Enemy::Dive::Mark: {
      // Crouched, marking its victim (the client draws the mark on them).
      if (victimGone) {
        enemy.dive = Enemy::Dive::Stalk;
        enemy.diveCdMs = 1500.0f;
        return;
      }
      enemy.state = EnemyState::Attack;
      enemy.targetPlayerId = victim->id;
      enemy.windupTotalMs = T::DIVER_TELEGRAPH_MS;
      enemy.diveMs += deltaTime;
      enemy.windupMs = std::max(0.0f, T::DIVER_TELEGRAPH_MS - enemy.diveMs);
      enemy.vx = enemy.vy = 0.0f;
      if (enemy.diveMs < T::DIVER_TELEGRAPH_MS) return;
      // A shut door is a wall to a leap: no jump across it.
      if (const CollisionSystem* solid = combat ? combat->collisionSystem() : nullptr) {
        if (solid->closedDoorOnPath(enemy.x, enemy.y, victim->x, victim->y,
                                    enemy.radius) < 1.0f) {
          enemy.dive = Enemy::Dive::Stalk;
          enemy.diveCdMs = 1500.0f;
          return;
        }
      }
      enemy.dive = Enemy::Dive::Leap;
      enemy.diveMs = 0.0f;
      enemy.diveFromX = enemy.x;
      enemy.diveFromY = enemy.y;
      return;
    }

    case Enemy::Dive::Leap: {
      // Homing on the victim: wherever they ran, it lands on them.
      if (victimGone) {
        enemy.dive = Enemy::Dive::Stalk;
        enemy.diveCdMs = 1500.0f;
        return;
      }
      enemy.state = EnemyState::Chase;
      enemy.targetPlayerId = victim->id;
      enemy.netFlags2 |= EnemyFlags2::DiverLeaping;
      enemy.diveMs += deltaTime;
      float t = std::min(1.0f, enemy.diveMs / T::DIVER_LEAP_MS);
      float px = enemy.x, py = enemy.y;
      enemy.x = enemy.diveFromX + (victim->x - enemy.diveFromX) * t;
      enemy.y = enemy.diveFromY + (victim->y - enemy.diveFromY) * t;
      enemy.vx = (enemy.x - px) / std::max(0.001f, dt);
      enemy.vy = (enemy.y - py) / std::max(0.001f, dt);
      if (t < 1.0f) return;
      enemy.dive = Enemy::Dive::Latched;
      enemy.diveMs = 0.0f;
      enemy.divesLanded++;
      if (combat) {
        enemy.mauled += combat->damagePlayer(*victim, T::DIVER_LAND_DAMAGE * diverScale,
                                             enemy.id);
        combat->fxBurst(victim->x, victim->y, 50.0f, VfxTheme::Blood);
      }
      return;
    }

    case Enemy::Dive::Latched: {
      if (victimGone) {
        if (victim && victim->isDead()) enemy.victimsDowned++;
        enemy.dive = Enemy::Dive::Stalk;
        enemy.diveVictim = 0;
        enemy.diveCdMs = T::DIVER_STALK_MS;
        return;
      }
      // On their back, mauling, until someone catches it.
      enemy.state = EnemyState::Attack;
      enemy.targetPlayerId = victim->id;
      enemy.windupMs = 0.0f;
      enemy.windupTotalMs = 0.0f;
      enemy.netFlags2 |= EnemyFlags2::DiverLatched;
      enemy.x = victim->x + 8.0f;
      enemy.y = victim->y + 4.0f;
      enemy.vx = victim->vx;
      enemy.vy = victim->vy;
      enemy.diveMs += deltaTime;
      if (enemy.diveMs >= T::DIVER_SHRED_MS && combat) {
        enemy.diveMs -= T::DIVER_SHRED_MS;
        enemy.mauled += combat->damagePlayer(*victim, T::DIVER_SHRED_DAMAGE * diverScale,
                                             enemy.id);
        if (victim->isDead()) enemy.victimsDowned++;
      }
      if (victim->isDead()) {
        enemy.dive = Enemy::Dive::Stalk;
        enemy.diveVictim = 0;
        enemy.diveCdMs = T::DIVER_STALK_MS;
      }
      return;
    }
  }
}

void EnemySystem::kill(Enemy& enemy, uint32_t killerId) {
  enemy.health = 0.0f;
  enemy.state = EnemyState::Dead;
  enemy.vx = 0.0f;
  enemy.vy = 0.0f;
  enemy.deadMs = 0.0f;
  enemy.deathTime = accumulatedTime;
  // A Hex totem that nobody cleansed or purified was broken by damage.
  if (enemy.type == EnemyKind::VenoxaridHexTotem &&
      enemy.hexEnd == Enemy::HexEnd::None) {
    enemy.hexEnd = Enemy::HexEnd::Broken;
  }
  if (killerId == 0) killerId = enemy.lastHitBy;
  if (enemy.mob == Arena::InstanceMob::Thug) acidSplash(enemy);
  // A Venomling's Venom Burst goes off on the next update (it needs the
  // heroes).
  if (enemy.mob == Arena::InstanceMob::Venomling) {
    pendingBursts.push_back({enemy.id, enemy.x, enemy.y});
  }
  if (enemy.mob == Arena::InstanceMob::Colossus) {
    enemy.boss.tells.clear();
    enemy.boss.whirls.clear();
  }
  if (enemy.isBoss()) {
    enemy.boss.tells.clear();
    enemy.boss.cells.clear();
    enemy.boss.whirls.clear();   // the Altar Fiend's Cleavers
    enemy.boss.brands.clear();
    // Its Coil Spawn go back into the ground with it.
    for (uint32_t id : enemy.boss.spawn) {
      auto it = enemies.find(id);
      if (it == enemies.end() || it->second.state == EnemyState::Dead) continue;
      it->second.health = 0.0f;
      it->second.state = EnemyState::Dead;
      it->second.deathTime = accumulatedTime;
    }
    enemy.boss.spawn.clear();
    bossEvent(enemy, "Defeated", "");
  }
  pendingDeaths.push_back({enemy.id, killerId});
}

void EnemySystem::pushEnemy(Enemy& enemy, float dirX, float dirY,
                            float distance, float durationMs) {
  if (enemy.state == EnemyState::Dead) return;
  const Arena::EnemyKindDef& def = Arena::enemyDef(enemy.type);
  // Big things move less; the boss barely budges.
  if (def.tier == EnemyTier::Brute) distance *= 0.45f;
  if (def.tier == EnemyTier::Boss) distance *= 0.08f;
  // The Behemoth is held by bodies, not pushed back by gusts (issue #109).
  if (enemy.type == EnemyKind::VenoxaridBehemoth) distance *= 0.15f;
  // A planted Hex totem is a fixture (#126).
  if (enemy.type == EnemyKind::VenoxaridHexTotem && enemy.hexPlanted) return;
  if (enemy.ccImmune) return;  // instance anchors are not shoved about
  enemy.knockSoft = distance < Arena::Tuning::CHANNELER_NUDGE_PX;
  if (durationMs < 16.0f) durationMs = 16.0f;
  float speed = distance / (durationMs / 1000.0f);
  enemy.knockVx = dirX * speed;
  enemy.knockVy = dirY * speed;
  enemy.knockMs = durationMs;
}

void EnemySystem::disableSpawnsInRadius(float x, float y, float radius) {
  disabledZones.push_back({x, y, radius});
  // Clear out any camp guards still idling inside the zone.
  for (auto& [id, enemy] : enemies) {
    if (enemy.state == EnemyState::Dead) continue;
    if (!enemy.campGuard) continue;
    if (distance(enemy.x, enemy.y, x, y) <= radius) {
      kill(enemy, 0);
    }
  }
}

float EnemySystem::distance(float x1, float y1, float x2, float y2) const {
  float dx = x2 - x1;
  float dy = y2 - y1;
  return std::sqrt(dx * dx + dy * dy);
}

std::vector<Enemy*> EnemySystem::channelerPack(const Enemy& channeler) {
  std::vector<Enemy*> pack;
  const float r = Arena::Tuning::CHANNELER_PACK_RADIUS;
  for (auto& [id, other] : enemies) {
    if (id == channeler.id || other.state == EnemyState::Dead ||
        Arena::isCivilian(other.type) || other.isPrisoner() ||
        other.type == EnemyKind::Boss ||
        other.type == EnemyKind::VenoxaridChanneler) {
      continue;
    }
    float dx = other.x - channeler.x, dy = other.y - channeler.y;
    if (dx * dx + dy * dy <= r * r) pack.push_back(&other);
  }
  return pack;
}

bool EnemySystem::updateChanneler(
    Enemy& enemy, const std::unordered_map<uint32_t, Player>& players,
    bool canMove, float speedMultiplier, float deltaTime) {
  namespace T = Arena::Tuning;
  // Reeling from an interrupt: it does nothing until it gathers itself.
  if (enemy.interruptedMs > 0.0f) {
    enemy.vx = 0.0f;
    enemy.vy = 0.0f;
    enemy.plantMs = -1.0f;
    return true;
  }
  std::vector<Enemy*> pack = channelerPack(enemy);
  if (pack.empty()) {
    enemy.plantMs = -1.0f;
    return false;
  }
  float cx = 0.0f, cy = 0.0f;
  for (const Enemy* e : pack) {
    cx += e->x;
    cy += e->y;
  }
  cx /= pack.size();
  cy /= pack.size();
  // The hero nearest the pack, if one is close enough to be fighting it.
  const Player* hero = nullptr;
  float heroDist = T::CHANNELER_ENGAGE_RANGE;
  for (const auto& [id, p] : players) {
    if (!p.isAlive() || p.characterId == 0) continue;
    float d = distance(p.x, p.y, cx, cy);
    if (d < heroDist) {
      heroDist = d;
      hero = &p;
    }
  }
  if (!hero) {
    enemy.plantMs = -1.0f;
    return false;
  }
  if (enemy.channelCdMs < 0.0f) enemy.channelCdMs = T::CHANNELER_FIRST_CAST_MS;

  // Channelers in a wave take turns, so a crew can rotate interrupts.
  bool myTurn = accumulatedTime - lastChannelStartMs >= T::CHANNELER_STAGGER_MS;
  for (const auto& [id, other] : enemies) {
    if (other.channeling && other.state != EnemyState::Dead &&
        other.packRole != Arena::PackRole::Hexer) {
      myTurn = false;
    }
  }
  if (enemy.plantMs < 0.0f) {
    if (enemy.channelCdMs > 0.0f || !myTurn) return false;
    // Its spot: behind its pack, away from the hero it is fighting. Picked
    // once, so the pack milling about does not keep it walking.
    enemy.plantMs = 0.0f;
    float ax = cx - hero->x, ay = cy - hero->y;
    float ad = std::max(1.0f, std::sqrt(ax * ax + ay * ay));
    enemy.plantX = cx + ax / ad * T::CHANNELER_PLANT_BEHIND;
    enemy.plantY = cy + ay / ad * T::CHANNELER_PLANT_BEHIND;
    if (combat) combat->clampToWorld(enemy.plantX, enemy.plantY);
  }

  float dx = enemy.plantX - enemy.x, dy = enemy.plantY - enemy.y;
  float d = std::sqrt(dx * dx + dy * dy);
  enemy.plantMs += deltaTime;
  if (d > 16.0f && enemy.plantMs < T::CHANNELER_PLANT_MAX_MS && canMove) {
    float speed = enemy.speed * speedMultiplier;
    enemy.state = EnemyState::Chase;
    enemy.vx = dx / d * speed;
    enemy.vy = dy / d * speed;
    float dt = deltaTime / 1000.0f;
    enemy.x += enemy.vx * dt;
    enemy.y += enemy.vy * dt;
    separate(enemy);
    if (combat) {
      combat->clampToWorld(enemy.x, enemy.y);
      if (const CollisionSystem* solid = combat->collisionSystem()) {
        solid->pushOutOfTerrain(enemy.x, enemy.y, ENEMY_TERRAIN_RADIUS);
      }
    }
    return true;
  }

  // Planted. Another Channeler may have begun on the way: wait for a turn.
  if (!myTurn) {
    enemy.vx = 0.0f;
    enemy.vy = 0.0f;
    enemy.state = EnemyState::Chase;
    return true;
  }
  // The cast begins.
  enemy.plantMs = -1.0f;
  enemy.state = EnemyState::Attack;
  enemy.channeling = true;
  enemy.windupMs = enemy.windupTotalMs = T::CHANNELER_CHANNEL_MS;
  enemy.aimX = hero->x;
  enemy.aimY = hero->y;
  enemy.aimedAtShip = false;
  enemy.targetPlayerId = 0;
  enemy.vx = 0.0f;
  enemy.vy = 0.0f;
  enemy.castsStarted++;
  lastChannelStartMs = accumulatedTime;
  enemy.netFlags2 |= EnemyFlags2::Channeling;
  return true;
}

void EnemySystem::interruptChannel(Enemy& enemy) {
  enemy.channeling = false;
  enemy.hardCast = false;
  enemy.castsInterrupted++;
  enemy.interruptedMs = Arena::Tuning::CHANNELER_INTERRUPTED_MS;
  enemy.channelCdMs = enemy.packRole == Arena::PackRole::Hexer
                          ? Arena::Tuning::HEXER_RETRY_MS
                          : Arena::Tuning::CHANNELER_RETRY_MS;
  if (enemy.packRole == Arena::PackRole::Hexer) packTally.volleysInterrupted++;
  enemy.windupMs = 0.0f;
  enemy.netFlags2 &= ~EnemyFlags2::Channeling;
  enemy.netFlags2 |= EnemyFlags2::Interrupted;
  if (combat) {
    combat->fxBurst(enemy.x, enemy.y - enemy.radius * 2.5f, 34.0f,
                    VfxTheme::Holy);
  }
}

void EnemySystem::finishRally(Enemy& enemy, EffectManager* effectManager) {
  namespace T = Arena::Tuning;
  enemy.channeling = false;
  enemy.castsCompleted++;
  enemy.channelCdMs = T::CHANNELER_COOLDOWN_MS;
  enemy.rallyFxMs = 900.0f;
  enemy.health = enemy.maxHealth;
  for (Enemy* member : channelerPack(enemy)) {
    member->health = member->maxHealth;
    if (!effectManager) continue;
    effectManager->applyEffect(member->id, EffectType::Berserk, 1,
                               T::CHANNELER_RALLY_MS, enemy.id, enemies);
    effectManager->applyEffect(member->id, EffectType::Empowered,
                               T::CHANNELER_RALLY_EMPOWER, T::CHANNELER_RALLY_MS,
                               enemy.id, enemies);
    effectManager->applyEffect(member->id, EffectType::Haste,
                               T::CHANNELER_RALLY_HASTE, T::CHANNELER_RALLY_MS,
                               enemy.id, enemies);
  }
  if (combat) {
    combat->fxRing(enemy.x, enemy.y, T::CHANNELER_PACK_RADIUS,
                   themeFor(Arena::enemyDef(enemy.type).genus));
  }
}

void EnemySystem::addThreat(uint32_t enemyId, uint32_t playerId, float amount,
                            float raw) {
  if (playerId == 0 || amount <= 0.0f) return;
  Enemy* enemy = find(enemyId);
  if (!enemy || enemy->state == EnemyState::Dead) return;
  Enemy::ThreatEntry& e = enemy->threatEntry(playerId);
  e.threat += amount;
  e.hitBy += raw;
  if (combat) combat->noteThreat(playerId, amount);
}

void EnemySystem::addHealThreat(uint32_t healerId, uint32_t healedId,
                                float amount) {
  float threat = amount * Arena::Tuning::THREAT_HEAL_RATE;
  if (healerId == 0 || threat <= 0.0f) return;
  for (auto& [id, enemy] : enemies) {
    if (enemy.state == EnemyState::Dead || enemy.targetPlayerId != healedId) {
      continue;
    }
    enemy.threatEntry(healerId).threat += threat;
    if (combat) combat->noteThreat(healerId, threat);
  }
}

void EnemySystem::taunt(uint32_t enemyId, uint32_t playerId,
                        float durationMs) {
  Enemy* enemy = find(enemyId);
  if (!enemy || enemy->state == EnemyState::Dead || playerId == 0) return;
  float top = enemy->topThreat();
  Enemy::ThreatEntry& e = enemy->threatEntry(playerId);
  const float was = e.threat;
  e.threat = std::max(e.threat, top * Arena::Tuning::THREAT_TAUNT_MARGIN + 1.0f);
  if (combat) combat->noteThreat(playerId, e.threat - was);
  enemy->tauntedBy = playerId;
  enemy->tauntMs = std::max(enemy->tauntMs, durationMs);
}

// ---------------------------------------------------------------------------
// Mythic+ pack spike (docs/design/MPLUS_SPIKE.md)
// ---------------------------------------------------------------------------

std::vector<uint32_t> EnemySystem::spawnMythicPack(float x, float y) {
  namespace T = Arena::Tuning;
  std::vector<uint32_t> ids;
  auto place = [&](float angle, float radius, float& px, float& py) {
    px = x + std::cos(angle) * radius;
    py = y + std::sin(angle) * radius;
    if (combat) combat->clampToWorld(px, py);
  };
  // Brutes in front, spread so a Defender has to gather them.
  for (int i = 0; i < T::PACK_BRUTES; i++) {
    float px, py;
    place(i * 2.094f, 70.0f, px, py);
    SpawnOptions o;
    o.elite = true;
    // An elite grunt is a pack Brute (spawn() gives it the Brute tuning).
    ids.push_back(spawn(EnemyKind::VenoxaridGrunt, px, py, o));
  }
  // Hexers and the Channeler behind them.
  for (int i = 0; i < T::PACK_HEXERS; i++) {
    float px, py;
    place(1.0f + i * 2.6f, 170.0f, px, py);
    uint32_t id = spawn(EnemyKind::VenoxaridChanneler, px, py);
    Enemy& e = enemies[id];
    e.packRole = Arena::PackRole::Hexer;
    e.maxHealth = e.health = T::HEXER_HEALTH * T::ENEMY_HEALTH_SCALE;
    e.damage = T::HEXER_BOLT_DAMAGE * damageMultiplier;
    ids.push_back(id);
  }
  {
    float px, py;
    place(3.6f, 150.0f, px, py);
    ids.push_back(spawn(EnemyKind::VenoxaridChanneler, px, py));
  }
  return ids;
}

std::vector<uint32_t> EnemySystem::spawnTrainingDummies(float x, float y) {
  namespace T = Arena::Tuning;
  std::vector<uint32_t> ids;
  auto dummy = [&](float px, float py, uint8_t kind) {
    if (combat) combat->clampToWorld(px, py);
    SpawnOptions o;
    o.elite = true;
    uint32_t id = spawn(EnemyKind::VenoxaridGrunt, px, py, o);
    Enemy& e = enemies[id];
    e.trainingDummy = kind;
    e.maxHealth = e.health = T::DUMMY_HEALTH;
    e.homeX = e.x;
    e.homeY = e.y;
    e.faceX = -1.0f;
    e.faceY = 0.0f;
    // The tank dummy swings like a pack Brute (Crushing Blows, the Wound
    // bleed); the rest only stand there (no Miasma around them).
    if (kind != 2) e.packRole = Arena::PackRole::None;
    ids.push_back(id);
  };
  dummy(x, y, 1);  // the lone target
  for (int i = 0; i < T::DUMMY_CLUMP; i++) {
    float a = i * 2.0f * 3.14159265f / T::DUMMY_CLUMP;
    dummy(x + 200.0f + std::cos(a) * 44.0f, y + 260.0f + std::sin(a) * 34.0f,
          1);
  }
  dummy(x - 40.0f, y - 300.0f, 2);  // the tank dummy, apart from the rest
  return ids;
}

void EnemySystem::updateTrainingDummy(
    Enemy& enemy, const std::unordered_map<uint32_t, Player>& players,
    bool canMove, float deltaTime) {
  namespace T = Arena::Tuning;
  enemy.vx = 0.0f;
  enemy.vy = 0.0f;
  enemy.state = EnemyState::Idle;
  enemy.targetPlayerId = 0;
  // Never dies; back to full once left alone.
  enemy.sinceHurtMs += deltaTime;
  if (enemy.sinceHurtMs >= T::DUMMY_RESET_MS ||
      enemy.health < enemy.maxHealth * T::DUMMY_FLOOR) {
    enemy.health = enemy.maxHealth;
  }
  // Pulled or knocked away: walk back home.
  float hx = enemy.homeX - enemy.x, hy = enemy.homeY - enemy.y;
  float hd = std::sqrt(hx * hx + hy * hy);
  if (hd > 6.0f && canMove) {
    float step = std::min(hd, 140.0f * deltaTime / 1000.0f);
    enemy.x += hx / hd * step;
    enemy.y += hy / hd * step;
    enemy.vx = hx / hd * 140.0f;
    enemy.vy = hy / hd * 140.0f;
    enemy.state = EnemyState::Chase;
  }
  if (enemy.trainingDummy != 2) return;
  // The tank dummy swings at the nearest hero in reach.
  const Player* hero = nullptr;
  float best = enemy.attackRange + enemy.radius + T::PLAYER_RADIUS;
  for (const auto& [id, p] : players) {
    if (!p.isAlive() || p.characterId == 0) continue;
    float d = T::PLAYER_RADIUS + Ground::gap(enemy.x, enemy.y, p.x, p.y,
                                             T::PLAYER_RADIUS);
    if (d <= best) {
      best = d;
      hero = &p;
    }
  }
  if (!hero) return;
  enemy.targetPlayerId = hero->id;
  float fx = hero->x - enemy.x, fy = hero->y - enemy.y;
  float fd = std::sqrt(fx * fx + fy * fy);
  if (fd > 0.001f) {
    enemy.faceX = fx / fd;
    enemy.faceY = fy / fd;
  }
  if (enemy.cooldownMs > 0.0f) return;
  Target target;
  target.valid = true;
  target.id = hero->id;
  target.x = hero->x;
  target.y = hero->y;
  target.radius = T::PLAYER_RADIUS;
  beginAttack(enemy, target);
}

void EnemySystem::beginHardCast(Enemy& enemy, float heroX, float heroY,
                                const char* name, float reach, float castMs) {
  enemy.state = EnemyState::Attack;
  enemy.channeling = true;
  enemy.hardCast = true;
  enemy.windupMs = enemy.windupTotalMs = castMs;
  enemy.aimX = heroX;
  enemy.aimY = heroY;
  enemy.aimedAtShip = false;
  enemy.vx = 0.0f;
  enemy.vy = 0.0f;
  enemy.castsStarted++;
  packTally.volleysStarted++;
  enemy.netFlags2 |= EnemyFlags2::Channeling;
  if (combat) {
    // A small tell at its feet: the volley reaches most of the screen, so
    // a full-size circle would only tint it. The framed cast bar says what
    // is coming.
    combat->fxTelegraphCircle(enemy.x, enemy.y, 90.0f, castMs,
                              VfxTheme::Shadow);
    // What it really hits: every hero in range (and, in an instance, in
    // sight; cover is not counted here). A plain Venom Bolt hits one of
    // them.
    noteTelegraph(enemy, name, enemy.x, enemy.y, 0, 0, reach, 180.0f, castMs,
                  false);
  }
}

// Hero tutorials: an enemy that follows its lesson's script.
void EnemySystem::updateScripted(
    Enemy& enemy, const std::unordered_map<uint32_t, Player>& players,
    bool canMove, bool silenced, float speedMult, float deltaTime) {
  namespace T = Arena::Tuning;
  Enemy::Script& script = enemy.script;
  assert(script.on);
  enemy.vx = enemy.vy = 0.0f;
  enemy.state = EnemyState::Idle;
  // A taunt works on it as on any enemy.
  const uint32_t on = enemy.tauntMs > 0.0f ? enemy.tauntedBy : script.targetId;
  auto it = players.find(on);
  if (it == players.end() || !it->second.isAlive()) {
    enemy.targetPlayerId = 0;
    return;
  }
  const Player& hero = it->second;
  enemy.targetPlayerId = hero.id;
  const float dx = hero.x - enemy.x, dy = hero.y - enemy.y;
  const float d = std::sqrt(dx * dx + dy * dy);
  if (d > 0.001f) {
    enemy.faceX = dx / d;
    enemy.faceY = dy / d;
  }
  const float reach = enemy.attackRange + enemy.radius + T::PLAYER_RADIUS;
  using Act = Enemy::Script::Act;
  const bool ranged = script.act == Act::Cast || script.act == Act::Shoot;
  if (script.chase && canMove && !ranged && d > reach * 0.8f) {
    const float step =
        std::min(d, enemy.speed * speedMult * deltaTime / 1000.0f);
    enemy.x += dx / d * step;
    enemy.y += dy / d * step;
    enemy.vx = dx / d * enemy.speed * speedMult;
    enemy.vy = dy / d * enemy.speed * speedMult;
    enemy.state = EnemyState::Chase;
  }
  if (script.act == Act::Stand) return;
  if (silenced && ranged) return;
  script.timerMs -= deltaTime;
  if (script.timerMs > 0.0f || (!ranged && d > reach)) return;
  const Act act = script.act;
  if (script.everyMs > 0.0f) {
    script.timerMs = script.everyMs;
  } else {
    script.act = Act::Stand;  // it attacks once
  }
  if (act == Act::Cast) {
    beginHardCast(enemy, hero.x, hero.y, "Venom Volley", T::HEXER_VOLLEY_RANGE,
                  T::HEXER_CAST_MS);
    return;
  }
  // beginAttack makes every Nth swing of a Brute the Crushing Blow.
  enemy.swings = act == Act::Heavy ? T::BRUTE_HEAVY_EVERY - 1 : 0;
  Target target;
  target.valid = true;
  target.id = hero.id;
  target.x = hero.x;
  target.y = hero.y;
  target.radius = T::PLAYER_RADIUS;
  beginAttack(enemy, target);
}

bool EnemySystem::updateHexer(
    Enemy& enemy, const std::unordered_map<uint32_t, Player>& players,
    float deltaTime) {
  namespace T = Arena::Tuning;
  (void)deltaTime;
  if (enemy.interruptedMs > 0.0f) {
    enemy.vx = 0.0f;
    enemy.vy = 0.0f;
    return true;
  }
  const Player* hero = nullptr;
  float heroDist = T::HEXER_ENGAGE_RANGE;
  const bool instanceMob = enemy.mob != Arena::InstanceMob::None;
  if (instanceMob && enemy.campGuard) return false;  // not pulled yet
  for (const auto& [id, p] : players) {
    if (!p.isAlive() || p.characterId == 0) continue;
    float d = distance(p.x, p.y, enemy.x, enemy.y);
    // In an instance a hexer casts only at what it can see.
    if (d < heroDist &&
        (!instanceMob || lineOfSight(enemy.x, enemy.y, p.x, p.y))) {
      heroDist = d;
      hero = &p;
    }
  }
  if (!hero) return false;
  // Engaged: the first volley waits a beat, and each further Hexer in the
  // fight waits a gap more, so their volleys come in turn.
  if (enemy.channelCdMs < 0.0f) {
    int engaged = 0;
    for (const auto& [id, other] : enemies) {
      if (id != enemy.id && other.packRole == Arena::PackRole::Hexer &&
          other.state != EnemyState::Dead && other.channelCdMs >= 0.0f) {
        engaged++;
      }
    }
    enemy.channelCdMs = T::HEXER_FIRST_CAST_MS + engaged * T::HEXER_CAST_GAP_MS;
  }
  if (enemy.channelCdMs > 0.0f || enemy.state == EnemyState::Attack) {
    return false;  // bolts and kiting, as any caster
  }
  // Segments 2 and 3 cast on the same frame: the Brood Hexer's Venom Bolt
  // and the Altar Chosen's Mass Envenom.
  namespace Inst = T::Inst;
  const bool bolt = enemy.mob == Arena::InstanceMob::BroodHexer;
  const bool envenom = enemy.mob == Arena::InstanceMob::Chosen;
  const float castMs = bolt      ? Inst::BOLT_CAST_MS
                       : envenom ? Inst::ENVENOM_CAST_MS
                                 : T::HEXER_CAST_MS;
  const float reach = bolt      ? Inst::BOLT_RANGE
                      : envenom ? Inst::ENVENOM_RANGE
                                : T::HEXER_VOLLEY_RANGE;
  const char* name = bolt      ? (enemy.evolved ? "Venom Bolt (evolved)"
                                                : "Venom Bolt")
                     : envenom ? "Mass Envenom"
                               : "Venom Volley";
  beginHardCast(enemy, hero->x, hero->y, name, reach, castMs);
  return true;
}

void EnemySystem::finishVolley(Enemy& enemy,
                               std::unordered_map<uint32_t, Player>& players) {
  namespace T = Arena::Tuning;
  namespace Inst = T::Inst;
  enemy.channeling = false;
  enemy.hardCast = false;
  enemy.castsCompleted++;
  enemy.channelCdMs = T::HEXER_COOLDOWN_MS;
  enemy.rallyFxMs = 900.0f;
  packTally.volleysLanded++;
  if (!combat) return;
  VfxTheme theme = themeFor(Arena::enemyDef(enemy.type).genus);
  if (enemy.mob == Arena::InstanceMob::BroodHexer ||
      enemy.mob == Arena::InstanceMob::Chosen) {
    const bool bolt = enemy.mob == Arena::InstanceMob::BroodHexer;
    const bool everyone = !bolt || enemy.evolved;
    enemy.channelCdMs = bolt ? Inst::BOLT_COOLDOWN_MS : Inst::ENVENOM_COOLDOWN_MS;
    const float reach = bolt ? Inst::BOLT_RANGE : Inst::ENVENOM_RANGE;
    const float damage =
        (bolt ? Inst::BOLT_DAMAGE : Inst::ENVENOM_DAMAGE) * damageMultiplier;
    const int poison = bolt ? Inst::BOLT_POISON : Inst::ENVENOM_POISON;
    enemy.evolved = false;
    auto hit = [&](Player& p) {
      combat->fxBeam(enemy.x, enemy.y, p.x, p.y, 14.0f, 250.0f, theme);
      combat->fxBurst(p.x, p.y, 36.0f, theme);
      combat->damagePlayer(p, damage, enemy.id);
      combat->applyToPlayer(p, EffectType::Poison, poison, enemy.id);
    };
    if (!everyone) {
      if (Player* victim = randomHeroInSight(enemy, players, reach)) {
        hit(*victim);
      }
      return;
    }
    combat->fxRing(enemy.x, enemy.y, reach, theme);
    for (auto& [id, p] : players) {
      if (!p.isAlive() || p.characterId == 0) continue;
      if (Ground::dist(p.x, p.y, enemy.x, enemy.y) > reach) continue;
      if (!lineOfSight(enemy.x, enemy.y, p.x, p.y)) continue;
      hit(p);
    }
    return;
  }
  combat->fxRing(enemy.x, enemy.y, T::HEXER_VOLLEY_RANGE, theme);
  for (auto& [id, p] : players) {
    if (!p.isAlive() || p.characterId == 0) continue;
    if (Ground::dist(p.x, p.y, enemy.x, enemy.y) > T::HEXER_VOLLEY_RANGE) {
      continue;
    }
    // Out of sight, out of the volley (instances: a pillar is cover).
    if (enemy.mob != Arena::InstanceMob::None &&
        !lineOfSight(enemy.x, enemy.y, p.x, p.y)) {
      continue;
    }
    combat->fxBurst(p.x, p.y, 36.0f, theme);
    combat->damagePlayer(p, T::HEXER_VOLLEY_DAMAGE * damageMultiplier,
                         enemy.id);
    combat->applyToPlayer(p, EffectType::Poison, T::HEXER_VOLLEY_POISON,
                          enemy.id);
  }
}

void EnemySystem::creditControl(
    const Enemy& enemy, const std::unordered_map<uint32_t, Player>& players,
    EffectManager* effectManager, float deltaTimeMs) {
  if (!combat || !effectManager || enemy.state == EnemyState::Dead ||
      enemy.ccImmune || enemy.passive || enemy.trainingDummy != 0 ||
      enemy.targetShip || Arena::isCivilian(enemy.type) ||
      Arena::isPrisoner(enemy.type)) {
    return;
  }
  const Arena::EnemyKindDef& def = Arena::enemyDef(enemy.type);
  const float period = def.windupMs + def.cooldownMs;
  if (period <= 0.0f || enemy.damage <= 0.0f) return;

  // One control per enemy per tick, the hardest first.
  const ActiveEffects& fx = effectManager->getEnemyEffects(enemy.id);
  uint32_t by = 0;
  AbilitySystem::Prevent kind = AbilitySystem::Prevent::Stun;
  float factor = 0.0f;
  bool approach = false;  // counts only on the way in, not in range
  if (const EffectInstance* e = fx.findEffect(EffectType::Stunned)) {
    by = e->sourceId;
    factor = 1.0f;
  } else if (const EffectInstance* e2 = fx.findEffect(EffectType::Grappled)) {
    by = e2->sourceId;
    factor = 1.0f;
  } else if (enemy.airMs > 0.0f || enemy.knockMs > 0.0f) {
    by = enemy.movedBy;
    kind = AbilitySystem::Prevent::Shove;
    factor = 1.0f;
  } else if (const EffectInstance* e3 = fx.findEffect(EffectType::Snared)) {
    by = e3->sourceId;
    kind = AbilitySystem::Prevent::Root;
    factor = 1.0f;
    approach = true;
  } else if (const EffectInstance* e4 = fx.findEffect(EffectType::Slow)) {
    by = e4->sourceId;
    kind = AbilitySystem::Prevent::Slow;
    factor = 1.0f - effectManager->calculateModifiers(enemy.id, true)
                        .movementSpeedMultiplier;
    approach = true;
  }
  if (by == 0 || factor <= 0.0f) return;
  auto source = players.find(by);
  if (source == players.end() || source->second.characterId == 0) return;

  // The crewmate it threatens: the nearest in reach (or about to be), a
  // crewmate before the controller themself.
  const Player* victim = nullptr;
  float victimDist = 0.0f;
  for (const auto& [pid, hero] : players) {
    if (!hero.isAlive() || hero.characterId == 0) continue;
    const float d =
        Arena::Tuning::PLAYER_RADIUS + Ground::gap(enemy.x, enemy.y, hero.x, hero.y,
                                    Arena::Tuning::PLAYER_RADIUS);
    const float reach = enemy.attackRange + 15.0f;
    const bool inReach = d <= reach;
    const bool coming =
        d > reach && d <= reach + enemy.speed * Arena::Tuning::CONTROL_APPROACH_S;
    if (approach ? !coming : !inReach) continue;
    const bool better = !victim ||
                        (victim->id == by && pid != by) ||
                        ((victim->id == by) == (pid == by) && d < victimDist);
    if (better) {
      victim = &hero;
      victimDist = d;
    }
  }
  if (!victim) return;
  const float damage =
      enemy.damage * (deltaTimeMs / period) * factor * combat->controlShare();
  combat->creditPrevented(by, *victim, damage, kind);
}

bool EnemySystem::interrupt(Enemy& enemy, uint32_t byPlayerId) {
  if (enemy.state == EnemyState::Dead) return false;
  // A Brood Hexer's Evolve is a soft channel: a kick stops it as any
  // crowd control does.
  if (enemy.special == 3 || enemy.special == 7) {
    enemy.special = 0;
    enemy.state = EnemyState::Chase;
    enemy.windupMs = 0.0f;
    enemy.netFlags2 |= EnemyFlags2::Interrupted;
    packTally.interruptsBy[byPlayerId]++;
    if (combat) combat->noteInterrupt(byPlayerId, true);
    return true;
  }
  if (!enemy.channeling) return false;
  if (enemy.boss.atrophyCasting)
    enemy.boss.atrophyCastStopBy = byPlayerId;
  bool hexer = enemy.packRole == Arena::PackRole::Hexer;
  enemy.state = EnemyState::Chase;
  interruptChannel(enemy);
  // Locked out: Silenced, and its next cast waits.
  if (combat) {
    combat->applyToEnemy(enemy, EffectType::Silenced, 1, byPlayerId,
                         Arena::Tuning::INTERRUPT_SILENCE_MS);
  }
  if (hexer) {
    enemy.channelCdMs =
        std::max(enemy.channelCdMs, Arena::Tuning::INTERRUPT_SILENCE_MS);
  }
  packTally.interruptsBy[byPlayerId]++;
  if (combat) {
    combat->noteInterrupt(byPlayerId, true);  // locked out
    // The cast it stopped, kept off the nearest crewmate.
    const float cast = hexer ? Arena::Tuning::HEXER_VOLLEY_DAMAGE *
                                   damageMultiplier
                             : enemy.damage;
    const Player* near = nullptr;
    float best = 0.0f;
    for (const auto& [pid, hero] : combat->allPlayers()) {
      if (!hero.isAlive() || hero.characterId == 0) continue;
      const float dx = hero.x - enemy.x, dy = hero.y - enemy.y;
      const float d2 = dx * dx + dy * dy;
      if (!near || (near->id == byPlayerId && pid != byPlayerId) ||
          ((near->id == byPlayerId) == (pid == byPlayerId) && d2 < best)) {
        near = &hero;
        best = d2;
      }
    }
    if (near) {
      combat->creditPrevented(byPlayerId, *near,
                              cast * combat->controlShare(),
                              AbilitySystem::Prevent::Interrupt);
    }
  }
  return true;
}

void EnemySystem::updateMiasma(std::unordered_map<uint32_t, Player>& players,
                               EffectManager* effectManager, float deltaTime) {
  namespace T = Arena::Tuning;
  if (!combat || !effectManager) return;
  miasmaMs += deltaTime;
  if (miasmaMs < T::MIASMA_PULSE_MS) return;
  miasmaMs = 0.0f;
  for (auto& [pid, p] : players) {
    if (!p.isAlive() || p.characterId == 0) continue;
    int near = 0;
    uint32_t source = 0;
    for (const auto& [eid, e] : enemies) {
      if (e.packRole == Arena::PackRole::None || e.state == EnemyState::Dead ||
          e.mob != Arena::InstanceMob::None) {
        continue;
      }
      if (distance(p.x, p.y, e.x, e.y) <= T::MIASMA_RADIUS + e.radius) {
        near++;
        source = eid;
      }
    }
    if (near == 0) continue;
    const EffectInstance* poison =
        effectManager->getPlayerEffects(pid).findEffect(EffectType::Poison);
    int have = poison ? poison->stacks : 0;
    int add = std::min(near, T::MIASMA_CAP - have);
    if (add > 0) combat->applyToPlayer(p, EffectType::Poison, add, source);
  }
}

void EnemySystem::blockOnHeroes(
    Enemy& enemy, const std::unordered_map<uint32_t, Player>& players,
    EffectManager* effectManager) {
  // The Behemoth blocks by its own rules, a Diver rides its victim, the
  // boss is too big to shove.
  if (enemy.type == EnemyKind::VenoxaridBehemoth ||
      enemy.type == EnemyKind::VenoxaridDiver ||
      enemy.type == EnemyKind::Boss || enemy.isPrisoner() ||
      enemy.airborne() ||
      (enemy.type == EnemyKind::VenoxaridHexTotem && enemy.hexPlanted)) {
    return;
  }
  if (effectManager && effectManager->getEnemyEffects(enemy.id)
                           .hasEffect(EffectType::Grappled)) {
    return;  // held by a hero: it goes where they carry it
  }
  for (const auto& [id, p] : players) {
    if (!p.isAlive() || p.characterId == 0) continue;
    float dx = enemy.x - p.x, dy = enemy.y - p.y;
    const float minDist = enemy.radius + Arena::Tuning::PLAYER_RADIUS;
    float d2 = dx * dx + dy * dy;
    if (d2 >= minDist * minDist) continue;
    float d = std::sqrt(d2);
    if (d < 0.01f) {
      dx = (enemy.id % 2 == 0) ? 1.0f : -1.0f;
      dy = 0.3f;
      d = std::sqrt(dx * dx + dy * dy);
    }
    enemy.x = p.x + dx / d * minDist;
    enemy.y = p.y + dy / d * minDist;
  }
  if (combat) {
    combat->clampToWorld(enemy.x, enemy.y);
    if (const CollisionSystem* solid = combat->collisionSystem()) {
      solid->pushOutOfTerrain(enemy.x, enemy.y, ENEMY_TERRAIN_RADIUS);
    }
  }
}
