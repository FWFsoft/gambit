// Instance bosses (docs/design/INSTANCE_0_PLAN.md, "The bosses"). Boss 1,
// the Iron Juggernaut, built as the plan writes it (a human, 2026-12-10):
//
//   Piston Stomp   every ~20 s, hits every hero          be topped up
//   Salvage        cores on two of the three heaps       the tank drags it
//                                                        to the dull heap
//   Refit          at full energy it climbs its nearest heap and shields
//                  itself; on a cored heap it is also Overclocked
//   Overload Cells one per hero during Refit; standing   everyone soaks
//                  in one tears off part of the shield
//   Breached       the shield broken: it takes more      burst now
//                  damage for 20 s
//   Rivet Spray    cones at three random heroes          spread loosely
//   Oil Slick      a wave at a random hero; a hit        dodge; dispel
//                  leaves Corroded (a damage over time)
//   Hammer Arm     heavy melee (every Nth swing)         tank defensive,
//                                                        healer attention
//
// Part of EnemySystem; the numbers are Arena::Tuning::Inst::JUG_*.
//
// Boss 2, the Brood Overlord, built as the plan writes it (2026-12-13):
//
//   Brood Venom     ticks on every hero, all fight      the healer's load
//   Toxic Atrophy   three hard casts back to back       kick every one
//   Vindictive      a burrowing charge along a line,    step out of the
//   Lunge           then a venom jet aimed at the hero  line, then the jet
//   Tail Lash       its melee on the tank               (minor)
//   Death Coil      at 66% and 33%: a tether on every   get away from it
//                   hero until it snaps                 (or dash)
//   Coil Spawn      five, fixed on heroes; damage on    stack, CC, burst;
//                   them is mirrored onto it; three     kick or CC the
//                   cast Toxic Atrophy                  casters
//   Recoil          after 25 s the Spawn burrow to the  dodge the lines
//                   centre and send out lines
//
// The numbers are Arena::Tuning::Inst::OVL_*.

#include <algorithm>
#include <cassert>
#include <cmath>

#include "AbilitySystem.h"
#include "CollisionSystem.h"
#include "EnemySystem.h"
#include "Ground.h"
#include "HealthLedger.h"
#include "Logger.h"

namespace Inst = Arena::Tuning::Inst;
using BossPhase = Enemy::BossPhase;

namespace {
constexpr float TAU = 6.2831853f;

bool alive(const Player& p) { return p.isAlive() && p.characterId != 0; }

uint32_t noteBossDanger(const Enemy& boss, const char* mechanic,
                        const Enemy::Telegraph& t, float windupMs,
                        uint32_t targetId, bool basic) {
  HealthLedger::Danger d;
  d.enemyId = boss.id;
  d.mechanic = mechanic;
  d.shape = t.cone ? HealthLedger::Danger::Shape::Cone
                   : HealthLedger::Danger::Shape::Circle;
  d.x = t.x;
  d.y = t.y;
  d.dirX = t.dirX;
  d.dirY = t.dirY;
  d.radius = t.radius;
  d.halfAngleDeg = t.halfAngleDeg;
  d.windupMs = windupMs;
  d.targetId = targetId;
  d.basic = basic;
  return HealthLedger::noteDanger(d);
}
}  // namespace

const char* EnemySystem::bossPhaseName(BossPhase phase) {
  switch (phase) {
    case BossPhase::Fight: return "Fight";
    case BossPhase::Salvage: return "Salvage";
    case BossPhase::Climb: return "Climb";
    case BossPhase::Refit: return "Refit";
    case BossPhase::Coil: return "Death Coil";
  }
  return "?";
}

void EnemySystem::configureBoss(Enemy& e) {
  assert(e.isBoss());
  e.boss = Enemy::Boss{};
  Enemy::Boss& b = e.boss;
  if (e.mob == Arena::InstanceMob::BroodOverlord) {
    b.venomMs = Inst::OVL_VENOM_EVERY_MS;
    b.atrophyMs = Inst::OVL_ATROPHY_EVERY_MS * 0.4f;
    b.lungeMs = Inst::OVL_LUNGE_EVERY_MS * 0.5f;
    e.packRole = Arena::PackRole::None;  // Tail Lash: a plain swing
    e.speed = Arena::enemyDef(e.type).speed;
    e.damage = Arena::instanceMobDef(e.mob).damage * damageMultiplier;
    return;
  }
  if (e.mob == Arena::InstanceMob::AltarFiend) {
    b.riteMs = Inst::ALT_RITE_FIRST_MS;
    b.brandMs = Inst::ALT_BRAND_FIRST_MS;
    b.chopMs = Inst::ALT_CHOP_FIRST_MS;
    e.packRole = Arena::PackRole::None;
    e.speed = Arena::enemyDef(e.type).speed;
    e.damage = Arena::instanceMobDef(e.mob).damage * damageMultiplier;
    return;
  }
  // The heaps stand around where it waits, a third of a turn apart.
  for (int i = 0; i < 3; i++) {
    const float a = TAU * (0.25f + i / 3.0f);
    b.heapX[i] = e.homeX + std::cos(a) * Inst::JUG_HEAP_RING;
    b.heapY[i] = e.homeY + std::sin(a) * Inst::JUG_HEAP_RING;
  }
  b.stompMs = Inst::JUG_STOMP_EVERY_MS * 0.5f;
  b.sprayMs = Inst::JUG_SPRAY_EVERY_MS * 0.6f;
  b.slickMs = Inst::JUG_SLICK_EVERY_MS * 0.8f;
  e.packRole = Arena::PackRole::Brute;  // Hammer Arm: Crushing Blow's rule
  e.speed = Arena::enemyDef(e.type).speed;
  e.damage = Arena::instanceMobDef(e.mob).damage * damageMultiplier;
}

void EnemySystem::bossEvent(const Enemy& e, const char* what,
                            const std::string& detail) {
  if (onBossEvent) onBossEvent(e, what, detail);
}

void EnemySystem::endRefit(Enemy& e, bool broken) {
  Enemy::Boss& b = e.boss;
  b.shield = 0.0f;
  b.cells.clear();
  b.energy = 0.0f;
  b.phase = BossPhase::Fight;
  b.phaseMs = 0.0f;
  b.heap = -1;
  if (b.overclocked) {
    b.overclocked = false;
    e.damage = Arena::instanceMobDef(e.mob).damage * damageMultiplier;
  }
  e.speed = Arena::enemyDef(e.type).speed;
  if (broken) {
    b.shieldsBroken++;
    b.breachedMs = Inst::JUG_BREACHED_MS;
    if (combat) combat->fxBurst(e.x, e.y, 160.0f, VfxTheme::Steel);
    bossEvent(e, "Breached", "shield broken: takes more damage for 20 s");
  } else {
    bossEvent(e, "Refit ended", "the shield held");
  }
}

float EnemySystem::bossTakes(Enemy& e, float damage) {
  if (!e.isBoss() || damage <= 0.0f) return damage;
  Enemy::Boss& b = e.boss;
  if (b.phase == BossPhase::Refit && b.shield > 0.0f) {
    const float soaked = std::min(b.shield, damage);
    b.shield -= soaked;
    b.shieldDamage += soaked;
    damage -= soaked;
    if (b.shield <= 0.0f) endRefit(e, true);
  }
  return damage;
}

void EnemySystem::resolveBossTell(Enemy& e, const Enemy::Boss::Tell& t,
                                  std::unordered_map<uint32_t, Player>& players) {
  if (!combat) return;
  Enemy::Boss& b = e.boss;
  HealthLedger::DangerScope danger(t.dangerId);
  const float over = (b.overclocked ? Inst::JUG_OVERCLOCK_DAMAGE : 1.0f) *
                     (b.overdrive ? Inst::JUG_OVERDRIVE_DAMAGE : 1.0f);
  const uint32_t self = e.id;
  switch (t.kind) {
    case 1: {  // Rivet Spray
      combat->fxCone(t.shape.x, t.shape.y, t.shape.dirX, t.shape.dirY,
                     t.shape.radius, t.shape.halfAngleDeg * 2.0f,
                     VfxTheme::Steel);
      const float dmg = Inst::JUG_SPRAY_DAMAGE * damageMultiplier * over;
      int hits = 0;
      combat->playersInCone(t.shape.x, t.shape.y, t.shape.dirX, t.shape.dirY,
                            t.shape.radius, t.shape.halfAngleDeg,
                            [&](Player& victim) {
                              combat->damagePlayer(victim, dmg, self);
                              hits++;
                            });
      b.sprayCones++;
      b.sprayHits += hits;
      // Spread loosely: each cone should find only the hero it was aimed
      // at; anyone else in it was standing too close.
      b.sprayExtra += std::max(0, hits - 1);
      break;
    }
    case 2: {  // Oil Slick
      combat->fxCone(t.shape.x, t.shape.y, t.shape.dirX, t.shape.dirY,
                     t.shape.radius, t.shape.halfAngleDeg * 2.0f,
                     VfxTheme::Shadow);
      const float dmg = Inst::JUG_SLICK_DAMAGE * damageMultiplier * over;
      combat->playersInCone(t.shape.x, t.shape.y, t.shape.dirX, t.shape.dirY,
                            t.shape.radius, t.shape.halfAngleDeg,
                            [&](Player& victim) {
                              combat->damagePlayer(victim, dmg, self);
                              if (victim.isAlive()) {
                                // Corroded: Poison stacks (a Winger's
                                // Mending cleanses them).
                                combat->applyToPlayer(victim, EffectType::Poison,
                                                      Inst::JUG_SLICK_CORRODED,
                                                      self);
                              }
                              b.slickHits++;
                            });
      break;
    }
    case 3: {  // Piston Stomp
      combat->fxRing(e.x, e.y, 700.0f, VfxTheme::Steel);
      const float dmg = Inst::JUG_STOMP_DAMAGE * damageMultiplier * over;
      for (auto& [id, p] : players) {
        if (!alive(p)) continue;
        combat->damagePlayer(p, dmg, self);
      }
      break;
    }
    case 11: {  // Vindictive Lunge: through the line, then the jet
      const float dmg = Inst::OVL_LUNGE_DAMAGE * damageMultiplier;
      combat->playersInCone(t.shape.x, t.shape.y, t.shape.dirX, t.shape.dirY,
                            t.shape.radius, t.shape.halfAngleDeg,
                            [&](Player& victim) {
                              combat->damagePlayer(victim, dmg, self);
                              b.lungeHits++;
                            });
      // It surfaces as far along the line as the pit lets it.
      const CollisionSystem* solid = combat->collisionSystem();
      const float fromX = e.x, fromY = e.y;
      for (float d = 20.0f; d <= t.shape.radius * 0.85f; d += 20.0f) {
        const float nx = t.shape.x + t.shape.dirX * d;
        const float ny = t.shape.y + t.shape.dirY * d;
        if (solid && !solid->isPositionValid(nx, ny, 30.0f)) break;
        e.x = nx;
        e.y = ny;
      }
      combat->fxDashTrail(fromX, fromY, e.x, e.y, VfxTheme::Poison);
      e.vx = e.vy = 0.0f;
      e.hasWay = false;
      float ax = t.shape.dirX, ay = t.shape.dirY;
      auto it = players.find(t.targetId);
      if (it != players.end() && alive(it->second)) {
        const float dx = it->second.x - e.x, dy = it->second.y - e.y;
        const float d = std::hypot(dx, dy);
        if (d > 1.0f) {
          ax = dx / d;
          ay = dy / d;
        }
      }
      overlordTell(e, 12, "Venom Jet", e.x, e.y, ax, ay, Inst::OVL_JET_RANGE,
                   Inst::OVL_JET_HALF_DEG, Inst::OVL_JET_WINDUP_MS, t.targetId);
      b.jets++;
      break;
    }
    case 12:    // Venom Jet
    case 13: {  // Recoil
      const bool jet = t.kind == 12;
      combat->fxCone(t.shape.x, t.shape.y, t.shape.dirX, t.shape.dirY,
                     t.shape.radius, t.shape.halfAngleDeg * 2.0f,
                     VfxTheme::Poison);
      const float dmg =
          (jet ? Inst::OVL_JET_DAMAGE : Inst::OVL_RECOIL_DAMAGE) *
          damageMultiplier;
      combat->playersInCone(t.shape.x, t.shape.y, t.shape.dirX, t.shape.dirY,
                            t.shape.radius, t.shape.halfAngleDeg,
                            [&](Player& victim) {
                              combat->damagePlayer(victim, dmg, self);
                              if (jet && victim.isAlive()) {
                                combat->applyToPlayer(victim, EffectType::Poison,
                                                      Inst::OVL_JET_POISON, self);
                              }
                              (jet ? b.jetHits : b.recoilHits)++;
                            });
      break;
    }
    case 21: {  // Slag Spray: a cleave around the hero, and a Hatchling
      combat->fxBurst(t.shape.x, t.shape.y, t.shape.radius, VfxTheme::Fire);
      const float dmg = Inst::COL_SPRAY_DAMAGE * damageMultiplier;
      combat->playersInCircle(t.shape.x, t.shape.y, t.shape.radius,
                              [&](Player& victim) {
                                combat->damagePlayer(victim, dmg, self);
                              });
      spawnHatchling(&e, t.shape.x, t.shape.y, e.pull, players);
      break;
    }
    case 22: {  // Searing Breath
      combat->fxCone(t.shape.x, t.shape.y, t.shape.dirX, t.shape.dirY,
                     t.shape.radius, t.shape.halfAngleDeg * 2.0f,
                     VfxTheme::Fire);
      const float dmg = Inst::COL_BREATH_DAMAGE * damageMultiplier;
      combat->playersInCone(t.shape.x, t.shape.y, t.shape.dirX, t.shape.dirY,
                            t.shape.radius, t.shape.halfAngleDeg,
                            [&](Player& victim) {
                              combat->damagePlayer(victim, dmg, self);
                            });
      break;
    }
    case 31: {  // Flaying Sweep: hurts, and strips Hellbrand
      combat->fxCone(t.shape.x, t.shape.y, t.shape.dirX, t.shape.dirY,
                     t.shape.radius, t.shape.halfAngleDeg * 2.0f,
                     VfxTheme::Blood);
      const float dmg = Inst::ALT_SWEEP_DAMAGE * damageMultiplier *
                        (1.0f + Inst::ALT_EMPOWER * b.empower);
      combat->playersInCone(
          t.shape.x, t.shape.y, t.shape.dirX, t.shape.dirY, t.shape.radius,
          t.shape.halfAngleDeg, [&](Player& victim) {
            combat->damagePlayer(victim, dmg, self);
            b.sweepHits++;
            for (Enemy::Boss::Brand& br : b.brands) {
              if (br.playerId != victim.id) continue;
              const int cleared = std::min(br.stacks, Inst::ALT_SWEEP_CLEARS);
              br.stacks -= cleared;
              b.stacksCleared += cleared;
            }
          });
      break;
    }
    default:
      break;
  }
}

uint32_t EnemySystem::spawnHatchling(
    Enemy* owner, float x, float y, int pull,
    std::unordered_map<uint32_t, Player>& players) {
  if (combat) {
    if (const CollisionSystem* solid = combat->collisionSystem()) {
      if (!solid->isPositionValid(x, y, 16.0f) && owner) {
        x = owner->x;
        y = owner->y;
      }
    }
  }
  const uint32_t id = spawn(Arena::EnemyKind::VenoxaridGrunt, x, y);
  Enemy& h = enemies[id];
  EnemySpawn how{};
  how.mob = Arena::InstanceMob::Hatchling;
  how.pack = -1;
  how.pull = pull;
  how.forces = 0;
  how.gate = -1;
  configureInstanceMob(h, how);
  h.campGuard = false;
  h.egg = false;
  // Nascent Hunger: fixed on a random hero.
  std::vector<uint32_t> heroes;
  for (const auto& [pid, p] : players) {
    if (alive(p)) heroes.push_back(pid);
  }
  if (!heroes.empty()) {
    std::uniform_int_distribution<size_t> pick(0, heroes.size() - 1);
    h.fixateId = heroes[pick(rng)];
    h.threatEntry(h.fixateId).threat = 1e6f;
  }
  if (owner) owner->boss.spawn.push_back(id);
  if (combat) combat->fxBurst(x, y, 40.0f, VfxTheme::Fire);
  return id;
}

bool EnemySystem::updateColossus(Enemy& e,
                                 std::unordered_map<uint32_t, Player>& players,
                                 float deltaTime, bool canAct) {
  Enemy::Boss& b = e.boss;
  // Bound while any Conduit Pylon stands: unhurt, still, silent.
  bool bound = false;
  for (const auto& [id, c] : enemies) {
    if (c.mob == Arena::InstanceMob::Conduit && c.state != EnemyState::Dead) {
      bound = true;
      // The binding shows: a chain from each conduit, now and then.
      if (combat && !e.campGuard && b.whirlTickMs <= 0.0f) {
        combat->fxTether(c.x, c.y, e.x, e.y, 1000.0f, VfxTheme::Fire);
      }
    }
  }
  e.bound = bound;
  b.whirlTickMs -= deltaTime;
  if (bound) {
    if (b.whirlTickMs <= 0.0f) b.whirlTickMs = 1000.0f;
    e.vx = e.vy = 0.0f;
    e.state = EnemyState::Idle;
    e.health = e.maxHealth;
    return true;
  }
  if (e.campGuard) return false;  // not pulled yet
  if (!combat) return false;
  if (!b.freed) {
    // Free: the whirls rise around where it stood bound.
    b.freed = true;
    b.colSprayMs = Inst::COL_SPRAY_EVERY_MS * 0.4f;
    b.breathMs = Inst::COL_BREATH_EVERY_MS * 0.6f;
    std::uniform_real_distribution<float> spin(0.0f, TAU);
    for (int i = 0; i < Inst::COL_WHIRLS; i++) {
      Enemy::Boss::Whirl w;
      const float a = TAU * i / Inst::COL_WHIRLS + spin(rng) * 0.2f;
      w.x = e.homeX + std::cos(a) * 300.0f;
      w.y = e.homeY + std::sin(a) * 300.0f;
      const float d = spin(rng);
      w.dirX = std::cos(d);
      w.dirY = std::sin(d);
      b.whirls.push_back(w);
    }
    bossEvent(e, "Freed", "the conduits are broken");
  }

  // Telegraphs winding down; each lands where it was aimed.
  for (size_t i = 0; i < b.tells.size();) {
    b.tells[i].windupMs -= deltaTime;
    if (b.tells[i].windupMs > 0.0f) {
      i++;
      continue;
    }
    const Enemy::Boss::Tell t = b.tells[i];
    b.tells.erase(b.tells.begin() + static_cast<long>(i));
    resolveBossTell(e, t, players);
  }

  // Slag Whirls: they wander, turning off walls and back towards the room.
  moveWhirls(e, players, deltaTime, "Slag Whirl", Inst::COL_WHIRL_SPEED,
             Inst::COL_WHIRL_RADIUS, Inst::COL_WHIRL_DAMAGE,
             Inst::COL_WHIRL_LEASH, VfxTheme::Fire);

  if (!canAct) return false;
  b.colSprayMs -= deltaTime;
  b.breathMs -= deltaTime;
  if (b.colSprayMs <= 0.0f) {
    b.colSprayMs = Inst::COL_SPRAY_EVERY_MS;
    std::vector<Player*> picked;
    for (int tries = 0; tries < 12 && static_cast<int>(picked.size()) <
                                          Inst::COL_SPRAY_TARGETS;
         tries++) {
      Player* v = randomHeroInSight(e, players, 2000.0f);
      if (!v) break;
      if (std::find(picked.begin(), picked.end(), v) == picked.end()) {
        picked.push_back(v);
      }
    }
    for (Player* v : picked) {
      overlordTell(e, 21, "Slag Spray", v->x, v->y, 0.0f, 0.0f,
                   Inst::COL_SPRAY_RADIUS, 180.0f, Inst::COL_SPRAY_WINDUP_MS,
                   v->id);
    }
  }
  Player* target = nullptr;
  {
    auto it = players.find(e.targetPlayerId);
    if (it != players.end() && alive(it->second)) target = &it->second;
  }
  bool breathing = false;
  for (const Enemy::Boss::Tell& t : b.tells) breathing |= t.kind == 22;
  if (b.breathMs <= 0.0f && target && !breathing &&
      Ground::dist(e.x, e.y, target->x, target->y) <=
          Inst::COL_BREATH_RANGE + 60.0f) {
    b.breathMs = Inst::COL_BREATH_EVERY_MS;
    const float dx = target->x - e.x, dy = target->y - e.y;
    const float d = std::max(1.0f, std::hypot(dx, dy));
    overlordTell(e, 22, "Searing Breath", e.x, e.y, dx / d, dy / d,
                 Inst::COL_BREATH_RANGE, Inst::COL_BREATH_HALF_DEG,
                 Inst::COL_BREATH_WINDUP_MS, target->id);
    breathing = true;
  }
  // It holds still while it breathes; otherwise the shared AI walks and
  // swings.
  if (breathing) {
    e.vx = e.vy = 0.0f;
    e.state = EnemyState::Idle;
    return true;
  }
  return false;
}

void EnemySystem::moveWhirls(Enemy& e,
                             std::unordered_map<uint32_t, Player>& players,
                             float deltaTime, const char* mechanic, float speed,
                             float radius, float damage, float leash,
                             VfxTheme theme) {
  Enemy::Boss& b = e.boss;
  const CollisionSystem* solid = combat->collisionSystem();
  // b.whirlTickMs is counted down by the caller.
  const bool tick = b.whirlTickMs <= 0.0f;
  if (tick) b.whirlTickMs = 500.0f;
  std::uniform_real_distribution<float> spin(0.0f, TAU);
  auto caught = [&](const Enemy::Boss::Whirl& w, const Player& p) {
    return alive(p) && Ground::inCircle(w.x, w.y, radius, p.x, p.y,
                                        Arena::Tuning::PLAYER_RADIUS * 0.5f);
  };
  for (Enemy::Boss::Whirl& w : b.whirls) {
    const float step = speed * deltaTime / 1000.0f;
    const float nx = w.x + w.dirX * step, ny = w.y + w.dirY * step;
    const bool far = std::hypot(nx - e.homeX, ny - e.homeY) > leash;
    if ((solid && !solid->isPositionValid(nx, ny, 20.0f)) || far) {
      float a = spin(rng);
      if (far) {
        a = std::atan2(e.homeY - w.y, e.homeX - w.x) +
            0.6f * (spin(rng) / TAU - 0.5f);
      }
      w.dirX = std::cos(a);
      w.dirY = std::sin(a);
      continue;
    }
    w.x = nx;
    w.y = ny;
    if (!tick) continue;
    combat->fxTelegraphCircle(w.x, w.y, radius, 520.0f, theme);
    Enemy::Telegraph shape;
    shape.x = w.x;
    shape.y = w.y;
    shape.radius = radius;
    bool anyone = false;
    for (auto& [id, p] : players) {
      if (caught(w, p)) anyone = true;
    }
    if (!anyone) continue;
    HealthLedger::DangerScope danger(
        noteBossDanger(e, mechanic, shape, 0.0f, 0, false));
    for (auto& [id, p] : players) {
      if (!caught(w, p)) continue;
      combat->damagePlayer(p, damage * damageMultiplier, e.id, DamageFlag::Dot);
      b.cleaverTicks++;
    }
  }
}

// Boss 3: Altar Rite (soak the beams), Hellbrand (clear it in a Flaying
// Sweep), Chop Down on the tank and Whirling Cleavers all fight long.
bool EnemySystem::updateAltarFiend(
    Enemy& e, std::unordered_map<uint32_t, Player>& players, float deltaTime,
    bool canAct) {
  Enemy::Boss& b = e.boss;
  if (e.campGuard || !combat) return false;  // not pulled yet
  const float power = 1.0f + Inst::ALT_EMPOWER * b.empower;
  if (b.whirls.empty() && b.rites == 0 && b.brandsDealt == 0) {
    // Pulled: the Cleavers start to spin.
    std::uniform_real_distribution<float> spin(0.0f, TAU);
    for (int i = 0; i < Inst::ALT_CLEAVERS; i++) {
      Enemy::Boss::Whirl w;
      const float a = TAU * i / Inst::ALT_CLEAVERS + spin(rng) * 0.2f;
      w.x = e.homeX + std::cos(a) * 280.0f;
      w.y = e.homeY + std::sin(a) * 280.0f;
      const float d = spin(rng);
      w.dirX = std::cos(d);
      w.dirY = std::sin(d);
      b.whirls.push_back(w);
    }
    bossEvent(e, "Whirling Cleavers", "three blades loose in the court");
  }

  // Telegraphs winding down.
  for (size_t i = 0; i < b.tells.size();) {
    b.tells[i].windupMs -= deltaTime;
    if (b.tells[i].windupMs > 0.0f) {
      i++;
      continue;
    }
    const Enemy::Boss::Tell t = b.tells[i];
    b.tells.erase(b.tells.begin() + static_cast<long>(i));
    resolveBossTell(e, t, players);
  }

  b.whirlTickMs -= deltaTime;
  moveWhirls(e, players, deltaTime, "Whirling Cleavers",
             Inst::ALT_CLEAVER_SPEED, Inst::ALT_CLEAVER_RADIUS,
             Inst::ALT_CLEAVER_DAMAGE, Inst::ALT_CLEAVER_LEASH,
             VfxTheme::Steel);

  // Empowered wears off.
  if (b.empower > 0) {
    b.empoweredMs -= deltaTime;
    if (b.empoweredMs <= 0.0f) b.empower = 0;
  }
  e.damage = Arena::instanceMobDef(e.mob).damage * damageMultiplier * power;

  // Altar Rite: the beams land.
  if (!b.cells.empty()) {
    bool landed = false;
    for (size_t ci = 0; ci < b.cells.size(); ci++) {
      Enemy::Boss::Cell& c = b.cells[ci];
      const int k = static_cast<int>(ci);
      const float cornerX =
          e.homeX + ((k & 1) ? 1.0f : -1.0f) * Inst::ALT_RITE_CORNER;
      const float cornerY =
          e.homeY + ((k & 2) ? 1.0f : -1.0f) * Inst::ALT_RITE_CORNER;
      c.lifeMs -= deltaTime;
      if (c.lifeMs > 0.0f) continue;
      landed = true;
      std::vector<Player*> in;
      for (auto& [id, p] : players) {
        if (alive(p) &&
            Ground::inCircle(c.x, c.y, Inst::ALT_RITE_RADIUS, p.x, p.y,
                             Arena::Tuning::PLAYER_RADIUS * 0.5f)) {
          in.push_back(&p);
        }
      }
      b.beams++;
      if (in.empty()) {
        // Unblocked: it drinks the beam.
        b.empower++;
        b.empoweredMs = Inst::ALT_EMPOWER_MS;
        // Unblocked: the whole beam pours into the Fiend, in blood.
        combat->fxBeam(cornerX, cornerY, e.x, e.y, 16.0f, 700.0f,
                       VfxTheme::Blood);
        combat->fxBurst(e.x, e.y, 70.0f, VfxTheme::Blood);
        continue;
      }
      b.beamsSoaked++;
      Enemy::Telegraph shape;
      shape.x = c.x;
      shape.y = c.y;
      shape.radius = Inst::ALT_RITE_RADIUS;
      HealthLedger::DangerScope danger(
          noteBossDanger(e, "Altar Rite", shape, 0.0f, 0, false));
      const float dmg = Inst::ALT_RITE_DAMAGE * damageMultiplier /
                        static_cast<float>(in.size());
      for (Player* p : in) combat->damagePlayer(*p, dmg, e.id);
      combat->fxBeam(cornerX, cornerY, c.x, c.y, 16.0f, 500.0f,
                     VfxTheme::Holy);
      combat->fxBurst(c.x, c.y, Inst::ALT_RITE_RADIUS, VfxTheme::Holy);
    }
    if (landed) {
      b.cells.clear();
      if (b.empower > 0) {
        bossEvent(e, "Empowered",
                  std::to_string(b.empower) + " beams reached it");
      }
    } else if (b.whirlTickMs >= 499.0f) {
      // The beams show as light from each corner of the court. A beam runs
      // on to the Fiend until a hero steps into its cell; then it stops at
      // that hero, so the crew can see at a glance which are blocked. It
      // swells as the Rite nears.
      for (int k = 0; k < 4 && k < static_cast<int>(b.cells.size()); k++) {
        const Enemy::Boss::Cell& c = b.cells[static_cast<size_t>(k)];
        const float cx = e.homeX + ((k & 1) ? 1.0f : -1.0f) * Inst::ALT_RITE_CORNER;
        const float cy = e.homeY + ((k & 2) ? 1.0f : -1.0f) * Inst::ALT_RITE_CORNER;
        const float grow =
            1.0f - std::max(0.0f, c.lifeMs) / Inst::ALT_RITE_WINDUP_MS;
        const Player* blocker = nullptr;
        for (const auto& [id, p] : players) {
          if (alive(p) &&
              Ground::inCircle(c.x, c.y, Inst::ALT_RITE_RADIUS, p.x, p.y,
                               Arena::Tuning::PLAYER_RADIUS * 0.5f)) {
            blocker = &p;
            break;
          }
        }
        combat->fxRing(cx, cy, 26.0f, VfxTheme::Holy);  // the corner's altar
        if (blocker != nullptr) {
          combat->fxBeam(cx, cy, blocker->x, blocker->y, 6.0f + 8.0f * grow,
                         520.0f, VfxTheme::Holy);
        } else {
          combat->fxBeam(cx, cy, e.x, e.y, 3.0f + 5.0f * grow, 520.0f,
                         VfxTheme::Holy);
        }
      }
    }
  }

  // Hellbrand: the stacks tick, and burst when their time runs out.
  b.brandTickMs -= deltaTime;
  const bool brandTick = b.brandTickMs <= 0.0f;
  if (brandTick) b.brandTickMs = 1000.0f;
  for (size_t i = 0; i < b.brands.size();) {
    Enemy::Boss::Brand& br = b.brands[i];
    auto it = players.find(br.playerId);
    if (it == players.end() || !alive(it->second) || br.stacks <= 0) {
      b.brands.erase(b.brands.begin() + static_cast<long>(i));
      continue;
    }
    Player& p = it->second;
    br.ms -= deltaTime;
    if (br.ms <= 0.0f) {
      Enemy::Telegraph shape;
      shape.x = p.x;
      shape.y = p.y;
      shape.radius = 40.0f;
      HealthLedger::DangerScope danger(
          noteBossDanger(e, "Hellbrand", shape, 0.0f, p.id, false));
      combat->fxBurst(p.x, p.y, 60.0f, VfxTheme::Blood);
      combat->damagePlayer(p, Inst::ALT_BRAND_BURST * br.stacks *
                                  damageMultiplier, e.id);
      b.bursts++;
      b.burstStacks += br.stacks;
      b.brands.erase(b.brands.begin() + static_cast<long>(i));
      continue;
    }
    if (brandTick) {
      Enemy::Telegraph shape;
      shape.x = p.x;
      shape.y = p.y;
      shape.radius = 40.0f;
      HealthLedger::DangerScope danger(
          noteBossDanger(e, "Hellbrand", shape, 0.0f, p.id, false));
      combat->damagePlayer(p, Inst::ALT_BRAND_TICK * br.stacks *
                                  damageMultiplier, e.id, DamageFlag::Dot);
    }
    i++;
  }

  // Chop Down: the combo, hit by hit.
  if (b.chopLeft > 0) {
    e.vx = e.vy = 0.0f;
    e.state = EnemyState::Idle;
    b.chopGapMs -= deltaTime;
    if (b.chopGapMs > 0.0f) return true;
    b.chopLeft--;
    b.chopGapMs = Inst::ALT_CHOP_GAP_MS;
    auto it = players.find(b.chopOn);
    if (it != players.end() && alive(it->second) &&
        std::hypot(it->second.x - e.x, it->second.y - e.y) <=
            Inst::ALT_CHOP_REACH) {
      Player& p = it->second;
      Enemy::Telegraph shape;
      shape.x = p.x;
      shape.y = p.y;
      shape.radius = 60.0f;
      HealthLedger::DangerScope danger(
          noteBossDanger(e, "Chop Down", shape, 0.0f, p.id, true));
      combat->fxBurst(p.x, p.y, 50.0f, VfxTheme::Blood);
      combat->damagePlayer(p, Inst::ALT_CHOP_DAMAGE * damageMultiplier * power,
                           e.id);
      if (b.brandStacks(p.id) > 0) {
        // Branded flesh splits: a puddle where they stood.
        AbilitySystem::Zone pool;
        pool.fromEnemy = true;
        pool.ownerId = e.id;
        pool.x = p.x;
        pool.y = p.y;
        pool.radius = Inst::ALT_PUDDLE_RADIUS;
        pool.lifeMs = Inst::ALT_PUDDLE_MS;
        pool.tickMs = 500.0f;
        pool.theme = VfxTheme::Blood;
        pool.variant = 1;
        pool.dangerName = "Hellbrand Puddle";
        AbilitySystem* sys = combat;
        const uint32_t owner = e.id;
        const float tick = Inst::ALT_PUDDLE_DPS * 0.5f * damageMultiplier;
        pool.onPlayerTick = [sys, owner, tick](AbilitySystem::Zone&, Player& v) {
          sys->damagePlayer(v, tick, owner, DamageFlag::Dot);
        };
        combat->spawnZone(pool);
        b.puddles++;
      }
    }
    if (b.chopLeft == 0) e.state = EnemyState::Chase;
    return true;
  }

  if (!canAct) return false;
  b.riteMs -= deltaTime;
  b.brandMs -= deltaTime;
  b.chopMs -= deltaTime;
  b.sinceBrandMs += deltaTime;

  if (b.riteMs <= 0.0f && b.cells.empty()) {
    b.riteMs = Inst::ALT_RITE_EVERY_MS;
    b.rites++;
    // Each beam runs from a corner of the court to it: stand halfway.
    for (int k = 0; k < 4; k++) {
      const float cx = e.homeX + ((k & 1) ? 1.0f : -1.0f) * Inst::ALT_RITE_CORNER;
      const float cy = e.homeY + ((k & 2) ? 1.0f : -1.0f) * Inst::ALT_RITE_CORNER;
      Enemy::Boss::Cell c;
      c.x = (cx + e.x) * 0.5f;
      c.y = (cy + e.y) * 0.5f;
      c.lifeMs = Inst::ALT_RITE_WINDUP_MS;
      b.cells.push_back(c);
      combat->fxTelegraphCircle(c.x, c.y, Inst::ALT_RITE_RADIUS,
                                Inst::ALT_RITE_WINDUP_MS, VfxTheme::Holy);
      Enemy::Telegraph shape;
      shape.x = c.x;
      shape.y = c.y;
      shape.radius = Inst::ALT_RITE_RADIUS;
      noteBossDanger(e, "Altar Rite", shape, Inst::ALT_RITE_WINDUP_MS, 0, false);
    }
    bossEvent(e, "Altar Rite", "four beams: block each one");
  }

  if (b.brandMs <= 0.0f) {
    b.brandMs = Inst::ALT_BRAND_EVERY_MS;
    b.sinceBrandMs = 0.0f;
    b.sweepsThisBrand = 0;
    for (auto& [id, p] : players) {
      if (!alive(p)) continue;
      Enemy::Boss::Brand* br = nullptr;
      for (Enemy::Boss::Brand& x : b.brands) {
        if (x.playerId == id) br = &x;
      }
      if (!br) {
        b.brands.push_back({id, 0, 0.0f});
        br = &b.brands.back();
      }
      br->stacks = std::min(Inst::ALT_BRAND_MAX, br->stacks + Inst::ALT_BRAND_STACKS);
      br->ms = Inst::ALT_BRAND_MS;
      b.brandsDealt++;
      combat->fxBurst(p.x, p.y, 36.0f, VfxTheme::Blood);
    }
    bossEvent(e, "Hellbrand", "take a Flaying Sweep to clear it");
  }

  const bool sweeping = std::any_of(
      b.tells.begin(), b.tells.end(),
      [](const Enemy::Boss::Tell& t) { return t.kind == 31; });
  const float sweepAt =
      b.sweepsThisBrand == 0 ? Inst::ALT_SWEEP_AT_1_MS : Inst::ALT_SWEEP_AT_2_MS;
  if (!sweeping && b.sweepsThisBrand < 2 && b.sinceBrandMs >= sweepAt) {
    b.sweepsThisBrand++;
    b.sweeps++;
    // Aimed at a branded hero (the others can join it).
    Player* v = nullptr;
    float most = 0.0f;
    for (auto& [id, p] : players) {
      if (!alive(p)) continue;
      const float stacks = static_cast<float>(b.brandStacks(id));
      if (stacks > most) {
        most = stacks;
        v = &p;
      }
    }
    if (!v) v = randomHeroInSight(e, players, 2000.0f);
    if (v) {
      const float dx = v->x - e.x, dy = v->y - e.y;
      const float d = std::max(1.0f, std::hypot(dx, dy));
      overlordTell(e, 31, "Flaying Sweep", e.x, e.y, dx / d, dy / d,
                   Inst::ALT_SWEEP_RANGE, Inst::ALT_SWEEP_HALF_DEG,
                   Inst::ALT_SWEEP_WINDUP_MS, v->id);
    }
  }

  if (b.chopMs <= 0.0f && !sweeping) {
    auto it = players.find(e.targetPlayerId);
    if (it != players.end() && alive(it->second) &&
        std::hypot(it->second.x - e.x, it->second.y - e.y) <=
            Inst::ALT_CHOP_REACH) {
      b.chopMs = Inst::ALT_CHOP_EVERY_MS;
      b.chops++;
      b.chopLeft = 3;
      b.chopOn = it->first;
      b.chopGapMs = Inst::ALT_CHOP_WINDUP_MS;
      combat->fxTelegraphCircle(it->second.x, it->second.y, 60.0f,
                                Inst::ALT_CHOP_WINDUP_MS, VfxTheme::Blood);
      bossEvent(e, "Chop Down", "three hits on the tank");
      e.vx = e.vy = 0.0f;
      e.state = EnemyState::Idle;
      return true;
    }
  }
  // While a Sweep winds up it holds still.
  if (sweeping) {
    e.vx = e.vy = 0.0f;
    e.state = EnemyState::Idle;
    return true;
  }
  return false;  // the shared AI walks and swings
}

// The end of a Toxic Atrophy chain, in the log: how many casts were stopped
// and, when one hero stopped every one, who (the demo capture's cue for
// the Playmaker's moment).
void EnemySystem::logAtrophyChain(const Enemy::Boss &b) const {
  std::string line =
      "Toxic Atrophy chain ends: " + std::to_string(b.atrophyChainStops) +
      " of " + std::to_string(Inst::OVL_ATROPHY_CHAIN) + " stopped";
  if (b.atrophyChainStops == Inst::OVL_ATROPHY_CHAIN && !b.atrophyChainShared) {
    line += ", all by hero " + std::to_string(b.atrophyChainBy);
  }
  Logger::info(line + " (" + b.atrophyChainLog + ") at " +
               std::to_string(nowMs() / 1000.0f) + " s");
}

// One of the Overlord's telegraphs: a cone (a line when narrow) that lands
// after `windupMs`.
void EnemySystem::overlordTell(Enemy& boss, uint8_t kind, const char* mechanic,
                               float x, float y, float dirX, float dirY,
                               float range, float halfDeg, float windupMs,
                               uint32_t targetId) {
  Enemy::Boss::Tell t;
  t.kind = kind;
  t.windupMs = t.totalMs = windupMs;
  t.targetId = targetId;
  t.shape.active = true;
  t.shape.cone = halfDeg < 180.0f;
  t.shape.x = x;
  t.shape.y = y;
  t.shape.dirX = dirX;
  t.shape.dirY = dirY;
  t.shape.radius = range;
  t.shape.halfAngleDeg = halfDeg;
  t.dangerId = noteBossDanger(boss, mechanic, t.shape, windupMs, targetId, false);
  if (combat) {
    if (t.shape.cone) {
      combat->fxTelegraphCone(x, y, dirX, dirY, range, halfDeg, windupMs);
    } else {
      combat->fxTelegraphCircle(x, y, range, windupMs, VfxTheme::Poison);
    }
  }
  boss.boss.tells.push_back(t);
}

void EnemySystem::startDeathCoil(Enemy& e,
                                 std::unordered_map<uint32_t, Player>& players) {
  Enemy::Boss& b = e.boss;
  b.coils++;
  b.phase = BossPhase::Coil;
  b.phaseMs = 0.0f;
  b.tetherTickMs = 0.0f;
  b.tethers.clear();
  // A Lunge or a jet in flight still lands; the Atrophy chain stops.
  b.atrophyLeft = 0;
  b.atrophyCasting = false;
  b.atrophyMs = std::max(b.atrophyMs, Inst::OVL_ATROPHY_EVERY_MS * 0.5f);
  e.channeling = false;
  e.hardCast = false;
  e.windupMs = 0.0f;
  e.state = EnemyState::Chase;
  e.tell.active = false;
  e.dangerId = 0;
  for (auto& [id, p] : players) {
    if (!alive(p)) continue;
    Enemy::Boss::Tether t;
    t.playerId = id;
    t.lastX = p.x;
    t.lastY = p.y;
    b.tethers.push_back(t);
    b.tethersMade++;
    if (combat) {
      combat->fxTether(e.x, e.y, p.x, p.y, 520.0f, VfxTheme::Poison);
    }
  }
  // The reach to leave: what the crew's pilots step out of.
  overlordTell(e, 14, "Death Coil", e.x, e.y, 0.0f, 0.0f,
               Inst::OVL_COIL_SNAP_RANGE, 180.0f, Inst::OVL_COIL_MAX_MS, 0);
  bossEvent(e, "Death Coil",
            std::to_string(b.tethers.size()) + " tethers (coil " +
                std::to_string(b.coils) + " of 2)");
}

void EnemySystem::spawnCoilSpawn(Enemy& e,
                                 std::unordered_map<uint32_t, Player>& players) {
  Enemy::Boss& b = e.boss;
  std::vector<uint32_t> heroes;
  for (const auto& [id, p] : players) {
    if (alive(p)) heroes.push_back(id);
  }
  if (heroes.empty()) return;
  std::uniform_int_distribution<size_t> pick(0, heroes.size() - 1);
  std::uniform_real_distribution<float> spin(0.0f, TAU);
  const float a0 = spin(rng);
  const CollisionSystem* solid = combat ? combat->collisionSystem() : nullptr;
  for (int i = 0; i < Inst::OVL_SPAWN_COUNT; i++) {
    float x = e.x, y = e.y;
    for (int tries = 0; tries < 8; tries++) {
      const float a = a0 + TAU * i / Inst::OVL_SPAWN_COUNT + 0.25f * tries;
      const float r = Inst::OVL_SPAWN_RING * (1.0f - 0.1f * tries);
      x = e.x + std::cos(a) * r;
      y = e.y + std::sin(a) * r;
      if (!solid || solid->isPositionValid(x, y, 20.0f)) break;
      x = e.x;
      y = e.y;
    }
    const uint32_t id = spawn(Arena::EnemyKind::VenoxaridGrunt, x, y);
    Enemy& s = enemies[id];
    EnemySpawn how{};
    how.mob = Arena::InstanceMob::CoilSpawn;
    how.pack = -1;
    how.pull = e.pull;
    how.forces = 0;
    how.gate = -1;
    configureInstanceMob(s, how);
    s.campGuard = false;
    s.fixateId = heroes[pick(rng)];
    s.spawnCaster = i < Inst::OVL_SPAWN_CASTERS;
    s.specialMs = Inst::OVL_SPAWN_CAST_EVERY_MS * 0.4f + 900.0f * i;
    s.threatEntry(s.fixateId).threat = 1e6f;
    b.spawn.push_back(id);
    b.spawnsMade++;
    if (combat) combat->fxBurst(x, y, 50.0f, VfxTheme::Poison);
  }
  b.recoilMs = Inst::OVL_RECOIL_AFTER_MS;
  bossEvent(e, "Coil Spawn",
            std::to_string(Inst::OVL_SPAWN_COUNT) + " Spawn, " +
                std::to_string(Inst::OVL_SPAWN_CASTERS) + " casting");
}

// Recoil: the living Spawn burrow to the centre of the pit and each sends
// out its lines; then they are gone.
void EnemySystem::recoil(Enemy& e) {
  Enemy::Boss& b = e.boss;
  std::uniform_real_distribution<float> spin(0.0f, TAU);
  std::uniform_real_distribution<float> near(-120.0f, 120.0f);
  int burrowed = 0;
  for (uint32_t id : b.spawn) {
    auto it = enemies.find(id);
    if (it == enemies.end() || it->second.state == EnemyState::Dead) continue;
    Enemy& s = it->second;
    float x = e.homeX + near(rng), y = e.homeY + near(rng);
    if (combat) {
      if (const CollisionSystem* solid = combat->collisionSystem()) {
        if (!solid->isPositionValid(x, y, 20.0f)) {
          x = e.homeX;
          y = e.homeY;
        }
      }
      combat->fxDashTrail(s.x, s.y, x, y, VfxTheme::Poison);
    }
    const float a0 = spin(rng);
    for (int k = 0; k < Inst::OVL_RECOIL_LINES; k++) {
      const float a = a0 + TAU * k / Inst::OVL_RECOIL_LINES;
      overlordTell(e, 13, "Recoil", x, y, std::cos(a), std::sin(a),
                   Inst::OVL_RECOIL_RANGE, Inst::OVL_RECOIL_HALF_DEG,
                   Inst::OVL_RECOIL_WINDUP_MS, 0);
      b.recoilLines++;
    }
    // Gone into the ground: no forces, no corpse to loot.
    s.health = 0.0f;
    s.state = EnemyState::Dead;
    s.deathTime = accumulatedTime;
    s.vx = s.vy = 0.0f;
    burrowed++;
  }
  b.spawn.clear();
  b.recoilMs = 0.0f;
  if (burrowed > 0) {
    bossEvent(e, "Recoil", std::to_string(burrowed) + " Spawn burrowed");
  }
}

void EnemySystem::mirrorToOverlord(const Enemy& s, float damage,
                                   uint32_t attackerId) {
  if (damage <= 0.0f) return;
  for (auto& [id, o] : enemies) {
    if (o.mob != Arena::InstanceMob::BroodOverlord ||
        o.state == EnemyState::Dead) {
      continue;
    }
    if (std::find(o.boss.spawn.begin(), o.boss.spawn.end(), s.id) ==
        o.boss.spawn.end()) {
      continue;
    }
    const float m = damage * Inst::OVL_MIRROR_SHARE;
    o.health -= m;
    o.boss.mirrored += m;
    o.sinceHurtMs = 0.0f;
    if (o.health <= 0.0f) kill(o, attackerId);
    return;
  }
}

bool EnemySystem::updateOverlord(Enemy& e,
                                 std::unordered_map<uint32_t, Player>& players,
                                 float deltaTime) {
  Enemy::Boss& b = e.boss;
  if (e.campGuard) return false;  // not pulled yet
  b.phaseMs += deltaTime;
  // A kicked Atrophy cast shows "INTERRUPTED" for a moment, as a
  // Channeler's does (EnemySystem::interruptChannel starts the timer).
  e.interruptedMs = std::max(0.0f, e.interruptedMs - deltaTime);
  if (e.interruptedMs > 0.0f)
    e.netFlags2 |= EnemyFlags2::Interrupted;
  if (!combat) return false;

  // Telegraphs winding down; each lands where it was aimed.
  for (size_t i = 0; i < b.tells.size();) {
    b.tells[i].windupMs -= deltaTime;
    if (b.tells[i].windupMs > 0.0f) {
      i++;
      continue;
    }
    const Enemy::Boss::Tell t = b.tells[i];
    b.tells.erase(b.tells.begin() + static_cast<long>(i));
    resolveBossTell(e, t, players);
  }

  // Its Spawn: the dead are dropped; the rest Recoil in time.
  for (size_t i = 0; i < b.spawn.size();) {
    auto it = enemies.find(b.spawn[i]);
    if (it == enemies.end() || it->second.state == EnemyState::Dead) {
      b.spawnsKilled++;
      b.spawn.erase(b.spawn.begin() + static_cast<long>(i));
      continue;
    }
    i++;
  }
  if (!b.spawn.empty()) {
    b.recoilMs -= deltaTime;
    if (b.recoilMs <= 0.0f) recoil(e);
  }

  // Death Coil: it holds still while the tethers last.
  if (b.phase == BossPhase::Coil) {
    e.vx = e.vy = 0.0f;
    e.state = EnemyState::Idle;
    e.netFlags2 |= EnemyFlags2::Channeling;
    b.tetherTickMs -= deltaTime;
    const bool tick = b.tetherTickMs <= 0.0f;
    if (tick) b.tetherTickMs = 500.0f;
    uint32_t dangerId = 0;
    for (const Enemy::Boss::Tell& t : b.tells) {
      if (t.kind == 14) dangerId = t.dangerId;
    }
    HealthLedger::DangerScope danger(dangerId);
    int live = 0;
    for (Enemy::Boss::Tether& t : b.tethers) {
      if (!t.live) continue;
      auto it = players.find(t.playerId);
      if (it == players.end() || !alive(it->second)) {
        t.live = false;
        continue;
      }
      Player& p = it->second;
      const float step = std::hypot(p.x - t.lastX, p.y - t.lastY);
      t.lastX = p.x;
      t.lastY = p.y;
      if (std::hypot(p.x - e.x, p.y - e.y) > Inst::OVL_COIL_SNAP_RANGE ||
          step > Inst::OVL_COIL_DASH_STEP) {
        t.live = false;
        b.tethersSnapped++;
        combat->fxBurst(p.x, p.y, 40.0f, VfxTheme::Poison);
        continue;
      }
      live++;
      if (tick) {
        // In the grace the line still shows (you are tethered) but does
        // not hurt yet.
        if (b.phaseMs >= Inst::OVL_COIL_GRACE_MS) {
          const float dmg = Inst::OVL_COIL_DPS * 0.5f * damageMultiplier;
          b.tetherDamage +=
              combat->damagePlayer(p, dmg, e.id, DamageFlag::Dot);
        }
        combat->fxTether(e.x, e.y, p.x, p.y, 520.0f, VfxTheme::Poison);
      }
    }
    if (live == 0 || b.phaseMs >= Inst::OVL_COIL_MAX_MS) {
      b.tells.erase(std::remove_if(b.tells.begin(), b.tells.end(),
                                   [](const Enemy::Boss::Tell& t) {
                                     return t.kind == 14;
                                   }),
                    b.tells.end());
      b.tethers.clear();
      b.phase = BossPhase::Fight;
      b.phaseMs = 0.0f;
      spawnCoilSpawn(e, players);
    }
    return true;
  }

  // Brood Venom: no dodging it, only healing through it.
  b.venomMs -= deltaTime;
  if (b.venomMs <= 0.0f) {
    b.venomMs = Inst::OVL_VENOM_EVERY_MS;
    Enemy::Telegraph everywhere;
    everywhere.x = e.x;
    everywhere.y = e.y;
    everywhere.radius = 6000.0f;
    HealthLedger::DangerScope danger(
        noteBossDanger(e, "Brood Venom", everywhere, 0.0f, 0, false));
    for (auto& [id, p] : players) {
      if (!alive(p)) continue;
      combat->damagePlayer(p, Inst::OVL_VENOM_DAMAGE * damageMultiplier, e.id,
                           DamageFlag::Dot);
    }
    b.venomTicks++;
  }

  // Toxic Atrophy: the chain of hard casts.
  if (b.atrophyCasting) {
    e.vx = e.vy = 0.0f;
    if (!e.channeling) {
      // Kicked (EnemySystem::interrupt): on to the next cast.
      b.atrophyKicked++;
      const uint32_t by = b.atrophyCastStopBy;
      if (by == 0 || (b.atrophyChainBy != 0 && b.atrophyChainBy != by)) {
        b.atrophyChainShared = true;
      }
      b.atrophyChainBy = by;
      b.atrophyChainStops++;
      b.atrophyChainLog += (b.atrophyChainLog.empty() ? "" : ", ") +
                           std::string("hero ") + std::to_string(by);
      b.atrophyCasting = false;
      b.atrophyLeft--;
      if (b.atrophyLeft == 0)
        logAtrophyChain(b);
      b.atrophyGapMs = Inst::OVL_ATROPHY_GAP_MS;
      e.state = EnemyState::Chase;
      e.tell.active = false;
      e.dangerId = 0;
    } else {
      e.state = EnemyState::Attack;
      e.netFlags2 |= EnemyFlags2::Channeling;
      e.windupMs -= deltaTime;
      if (e.windupMs > 0.0f) return true;
      HealthLedger::DangerScope danger(e.dangerId);
      e.dangerId = 0;
      e.tell.active = false;
      e.channeling = false;
      e.hardCast = false;
      e.windupMs = 0.0f;
      e.castsCompleted++;
      b.atrophyChainLog += b.atrophyChainLog.empty() ? "landed" : ", landed";
      e.state = EnemyState::Chase;
      b.atrophyCasting = false;
      b.atrophyLeft--;
      if (b.atrophyLeft == 0)
        logAtrophyChain(b);
      b.atrophyGapMs = Inst::OVL_ATROPHY_GAP_MS;
      combat->fxRing(e.x, e.y, 700.0f, VfxTheme::Poison);
      for (auto& [id, p] : players) {
        if (!alive(p)) continue;
        combat->fxBurst(p.x, p.y, 36.0f, VfxTheme::Poison);
        combat->damagePlayer(p, Inst::OVL_ATROPHY_DAMAGE * damageMultiplier,
                             e.id);
        if (p.isAlive()) {
          combat->applyToPlayer(p, EffectType::Poison, Inst::OVL_ATROPHY_POISON,
                                e.id);
        }
      }
    }
    if (b.atrophyLeft <= 0) b.atrophyMs = Inst::OVL_ATROPHY_EVERY_MS;
    return true;
  }

  // Death Coil at its thresholds (not in the middle of a swing's landing:
  // the shared AI finishes that first).
  const float share = e.maxHealth > 0.0f ? e.health / e.maxHealth : 1.0f;
  if ((b.coils == 0 && share <= Inst::OVL_COIL_AT_1) ||
      (b.coils == 1 && share <= Inst::OVL_COIL_AT_2)) {
    startDeathCoil(e, players);
    return true;
  }

  b.atrophyMs -= deltaTime;
  b.lungeMs -= deltaTime;
  if (b.atrophyLeft == 0 && b.atrophyMs <= 0.0f) {
    b.atrophyLeft = Inst::OVL_ATROPHY_CHAIN;
    b.atrophyGapMs = 0.0f;
    b.atrophyCastStopBy = b.atrophyChainBy = 0;
    b.atrophyChainStops = 0;
    b.atrophyChainShared = false;
    b.atrophyChainLog.clear();
    b.atrophyMs = 1e9f;  // set again when the chain ends
    bossEvent(e, "Toxic Atrophy", "three casts: kick each one");
  }
  if (b.atrophyLeft > 0 && e.state != EnemyState::Attack) {
    b.atrophyGapMs -= deltaTime;
    if (b.atrophyGapMs <= 0.0f) {
      b.atrophyCasting = true;
      b.atrophyCastStopBy = 0;
      b.atrophyCasts++;
      e.channeling = true;
      e.hardCast = true;
      e.state = EnemyState::Attack;
      e.windupMs = e.windupTotalMs = Inst::OVL_ATROPHY_CAST_MS;
      e.castsStarted++;
      e.vx = e.vy = 0.0f;
      e.netFlags2 |= EnemyFlags2::Channeling;
      combat->fxTelegraphCircle(e.x, e.y, 90.0f, Inst::OVL_ATROPHY_CAST_MS,
                                VfxTheme::Poison);
      // Every hero, wherever they stand: the answer is the kick.
      noteTelegraph(e, "Toxic Atrophy", e.x, e.y, 0, 0, 6000.0f, 180.0f,
                    Inst::OVL_ATROPHY_CAST_MS, false);
      return true;
    }
  }
  bool lungePending = false;
  for (const Enemy::Boss::Tell& t : b.tells) {
    if (t.kind == 11 || t.kind == 12) lungePending = true;
  }
  if (b.lungeMs <= 0.0f && !lungePending && b.atrophyLeft == 0) {
    b.lungeMs = Inst::OVL_LUNGE_EVERY_MS;
    if (Player* v = randomHeroInSight(e, players, 2500.0f)) {
      const float dx = v->x - e.x, dy = v->y - e.y;
      const float d = std::max(1.0f, std::hypot(dx, dy));
      overlordTell(e, 11, "Vindictive Lunge", e.x, e.y, dx / d, dy / d,
                   Inst::OVL_LUNGE_RANGE, Inst::OVL_LUNGE_HALF_DEG,
                   Inst::OVL_LUNGE_WINDUP_MS, v->id);
      b.lunges++;
    }
  }
  // While a Lunge winds up it holds still (it burrows along the line).
  for (const Enemy::Boss::Tell& t : b.tells) {
    if (t.kind == 11) {
      e.vx = e.vy = 0.0f;
      e.state = EnemyState::Idle;
      return true;
    }
  }
  // Otherwise the shared AI walks and swings: Tail Lash.
  return false;
}

bool EnemySystem::updateJuggernaut(Enemy& e,
                                   std::unordered_map<uint32_t, Player>& players,
                                   float deltaTime) {
  Enemy::Boss& b = e.boss;
  if (e.campGuard) return false;  // not pulled yet
  b.breachedMs = std::max(0.0f, b.breachedMs - deltaTime);
  if (b.breachedMs > 0.0f) e.netFlags2 |= EnemyFlags2::JuggernautBreached;
  b.phaseMs += deltaTime;

  // Telegraphs winding down; each lands where it was aimed.
  for (size_t i = 0; i < b.tells.size();) {
    b.tells[i].windupMs -= deltaTime;
    if (b.tells[i].windupMs > 0.0f) {
      i++;
      continue;
    }
    const Enemy::Boss::Tell t = b.tells[i];
    b.tells.erase(b.tells.begin() + static_cast<long>(i));
    resolveBossTell(e, t, players);
  }

  // Overload Cells: a hero who steps in soaks it.
  for (size_t i = 0; i < b.cells.size();) {
    Enemy::Boss::Cell& c = b.cells[i];
    c.lifeMs -= deltaTime;
    Player* soaker = nullptr;
    for (auto& [id, p] : players) {
      if (!alive(p)) continue;
      if (Ground::inCircle(c.x, c.y, Inst::JUG_CELL_RADIUS, p.x, p.y,
                           Arena::Tuning::PLAYER_RADIUS * 0.5f)) {
        soaker = &p;
        break;
      }
    }
    if (soaker && combat && b.phase == BossPhase::Refit) {
      // A deliberate soak, not a mistake: noted as basic so the sim's
      // avoidable damage leaves it out.
      Enemy::Telegraph shape;
      shape.x = c.x;
      shape.y = c.y;
      shape.radius = Inst::JUG_CELL_RADIUS;
      HealthLedger::DangerScope danger(
          noteBossDanger(e, "Overload Cell", shape, 0.0f, soaker->id, true));
      combat->fxBurst(c.x, c.y, Inst::JUG_CELL_RADIUS * 1.6f, VfxTheme::Holy);
      combat->damagePlayer(*soaker, Inst::JUG_CELL_DAMAGE * damageMultiplier,
                           e.id);
      b.cellsSoaked++;
      b.cells.erase(b.cells.begin() + static_cast<long>(i));
      b.shield -= Inst::JUG_CELL_TEAR * b.shieldMax;
      if (b.shield <= 0.0f) {
        endRefit(e, true);
        break;
      }
      continue;
    }
    if (c.lifeMs <= 0.0f) {
      b.cells.erase(b.cells.begin() + static_cast<long>(i));
      continue;
    }
    i++;
  }

  // Energy, Salvage, the climb, Refit.
  if (b.phase == BossPhase::Fight || b.phase == BossPhase::Salvage) {
    b.energy = std::min(1.0f, b.energy + deltaTime / Inst::JUG_ENERGY_FILL_MS);
  }
  if (b.phase == BossPhase::Fight && b.energy >= Inst::JUG_SALVAGE_AT) {
    std::uniform_int_distribution<int> pick(0, 2);
    const int dull = pick(rng);
    b.cored = static_cast<uint8_t>(0x7 & ~(1 << dull));
    b.phase = BossPhase::Salvage;
    b.phaseMs = 0.0f;
    const float left =
        (1.0f - b.energy) * Inst::JUG_ENERGY_FILL_MS + Inst::JUG_CLIMB_MS;
    if (combat) {
      for (int h = 0; h < 3; h++) {
        combat->fxTelegraphCircle(b.heapX[h], b.heapY[h], 110.0f, left,
                                  (b.cored >> h) & 1 ? VfxTheme::Fire
                                                     : VfxTheme::Neutral);
      }
    }
    bossEvent(e, "Salvage",
              "cores on two heaps; heap " + std::to_string(dull + 1) +
                  " stays dull");
  }
  if (b.phase == BossPhase::Salvage && b.energy >= 1.0f) {
    // Climb its nearest heap, whatever it was doing.
    int nearest = 0;
    float best = 1e9f;
    for (int h = 0; h < 3; h++) {
      const float d = std::hypot(e.x - b.heapX[h], e.y - b.heapY[h]);
      if (d < best) {
        best = d;
        nearest = h;
      }
    }
    b.heap = nearest;
    b.phase = BossPhase::Climb;
    b.phaseMs = 0.0f;
    b.climbFromX = e.x;
    b.climbFromY = e.y;
    e.state = EnemyState::Chase;
    e.windupMs = 0.0f;
    e.heavyBlow = false;
    e.tell.active = false;
    e.dangerId = 0;
  }
  if (b.phase == BossPhase::Climb) {
    const float f = std::min(1.0f, b.phaseMs / Inst::JUG_CLIMB_MS);
    e.x = b.climbFromX + (b.heapX[b.heap] - b.climbFromX) * f;
    e.y = b.climbFromY + (b.heapY[b.heap] - b.climbFromY) * f;
    e.vx = e.vy = 0.0f;
    if (f < 1.0f) return true;
    // On the heap: shield up, cells out, Overclocked on a core.
    b.phase = BossPhase::Refit;
    b.phaseMs = 0.0f;
    b.refits++;
    b.shieldMax = b.shield = Inst::JUG_SHIELD_SHARE * e.maxHealth;
    b.overclocked = ((b.cored >> b.heap) & 1) != 0;
    b.cored = 0;
    if (b.overclocked) {
      b.overclocks++;
      e.damage *= Inst::JUG_OVERCLOCK_DAMAGE;
    }
    e.speed = 0.0f;  // it holds the heap
    int heroes = 0;
    for (const auto& [id, p] : players) heroes += alive(p) ? 1 : 0;
    std::uniform_real_distribution<float> spin(0.0f, TAU);
    std::uniform_real_distribution<float> ring(Inst::JUG_CELL_RING_MIN,
                                               Inst::JUG_CELL_RING_MAX);
    const float a0 = spin(rng);
    const CollisionSystem* solid = combat ? combat->collisionSystem() : nullptr;
    for (int k = 0; k < heroes; k++) {
      Enemy::Boss::Cell c;
      c.lifeMs = Inst::JUG_CELL_MS;
      for (int tries = 0; tries < 8; tries++) {
        const float a = a0 + TAU * k / std::max(1, heroes) + 0.2f * tries;
        const float r = ring(rng);
        c.x = e.x + std::cos(a) * r;
        c.y = e.y + std::sin(a) * r;
        if (!solid || solid->isPositionValid(c.x, c.y, 30.0f)) break;
      }
      b.cells.push_back(c);
      b.cellsMade++;
      if (combat) {
        combat->fxTelegraphCircle(c.x, c.y, Inst::JUG_CELL_RADIUS,
                                  Inst::JUG_CELL_MS, VfxTheme::Holy);
      }
    }
    bossEvent(e, b.overclocked ? "Refit (Overclocked)" : "Refit",
              "on heap " + std::to_string(b.heap + 1) + ", " +
                  std::to_string(heroes) + " cells, shield " +
                  std::to_string(static_cast<int>(b.shieldMax)));
  }
  if (b.phase == BossPhase::Refit) {
    e.vx = e.vy = 0.0f;
    e.x = b.heapX[b.heap];
    e.y = b.heapY[b.heap];
    if (b.overclocked && e.cooldownMs > 0.0f) {
      e.cooldownMs = std::max(
          0.0f, e.cooldownMs - deltaTime * (Inst::JUG_OVERCLOCK_SPEED - 1.0f));
    }
    if (b.phaseMs >= Inst::JUG_REFIT_MS) endRefit(e, false);
  }

  // Specials, on their own clocks (faster when Overclocked).
  // Overdrive: below JUG_OVERDRIVE_AT of its health the last stretch of the
  // fight runs hotter. Same three telegraphed attacks, sooner and harder,
  // and a Stomp right away so the change reads (Clarity).
  if (!b.overdrive && e.health > 0.0f &&
      e.health <= Inst::JUG_OVERDRIVE_AT * e.maxHealth) {
    b.overdrive = true;
    b.overdrives++;
    b.stompMs = std::min(b.stompMs, Inst::JUG_OVERDRIVE_STOMP_IN_MS);
    if (combat) combat->fxBurst(e.x, e.y, 200.0f, VfxTheme::Fire);
    bossEvent(e, "Overdrive", "attacks come faster and hit harder");
  }
  float rate = b.overclocked ? Inst::JUG_OVERCLOCK_SPEED : 1.0f;
  if (b.overdrive) rate *= Inst::JUG_OVERDRIVE_RATE;
  b.stompMs -= deltaTime * rate;
  b.sprayMs -= deltaTime * rate;
  b.slickMs -= deltaTime * rate;
  if (!combat) return false;
  auto pending = [&](uint8_t kind) {
    for (const Enemy::Boss::Tell& t : b.tells) {
      if (t.kind == kind) return true;
    }
    return false;
  };
  if (b.stompMs <= 0.0f && !pending(3)) {
    b.stompMs = Inst::JUG_STOMP_EVERY_MS;
    Enemy::Boss::Tell t;
    t.kind = 3;
    t.windupMs = t.totalMs = Inst::JUG_STOMP_WINDUP_MS;
    // It reaches everyone: drawn as a ring, noted as a circle no one can
    // leave (unavoidable: the answer is to be topped up).
    t.shape.active = true;
    t.shape.x = e.x;
    t.shape.y = e.y;
    t.shape.radius = 6000.0f;
    t.dangerId = noteBossDanger(e, "Piston Stomp", t.shape, t.totalMs, 0, false);
    t.shape.active = false;  // nothing to step out of
    combat->fxTelegraphCircle(e.x, e.y, 700.0f, t.totalMs, VfxTheme::Steel);
    b.tells.push_back(t);
    b.stomps++;
  }
  if (b.sprayMs <= 0.0f && !pending(1)) {
    b.sprayMs = Inst::JUG_SPRAY_EVERY_MS;
    std::vector<Player*> picked;
    for (int tries = 0; tries < 12 &&
                        static_cast<int>(picked.size()) < Inst::JUG_SPRAY_TARGETS;
         tries++) {
      Player* v = randomHeroInSight(e, players, 2500.0f);
      if (!v) break;
      if (std::find(picked.begin(), picked.end(), v) == picked.end()) {
        picked.push_back(v);
      }
    }
    for (Player* v : picked) {
      const float dx = v->x - e.x, dy = v->y - e.y;
      const float d = std::max(1.0f, std::hypot(dx, dy));
      Enemy::Boss::Tell t;
      t.kind = 1;
      t.windupMs = t.totalMs = Inst::JUG_SPRAY_WINDUP_MS;
      t.shape.active = true;
      t.shape.cone = true;
      t.shape.x = e.x;
      t.shape.y = e.y;
      t.shape.dirX = dx / d;
      t.shape.dirY = dy / d;
      t.shape.radius = Inst::JUG_SPRAY_RANGE;
      t.shape.halfAngleDeg = Inst::JUG_SPRAY_HALF_DEG;
      t.dangerId = noteBossDanger(e, "Rivet Spray", t.shape, t.totalMs, v->id,
                                  false);
      combat->fxTelegraphCone(e.x, e.y, t.shape.dirX, t.shape.dirY,
                              t.shape.radius, t.shape.halfAngleDeg, t.totalMs);
      b.tells.push_back(t);
    }
    if (!picked.empty()) b.sprays++;
  }
  if (b.slickMs <= 0.0f && !pending(2)) {
    b.slickMs = Inst::JUG_SLICK_EVERY_MS;
    if (Player* v = randomHeroInSight(e, players, 2500.0f)) {
      const float dx = v->x - e.x, dy = v->y - e.y;
      const float d = std::max(1.0f, std::hypot(dx, dy));
      Enemy::Boss::Tell t;
      t.kind = 2;
      t.windupMs = t.totalMs = Inst::JUG_SLICK_WINDUP_MS;
      t.shape.active = true;
      t.shape.cone = true;
      t.shape.x = e.x;
      t.shape.y = e.y;
      t.shape.dirX = dx / d;
      t.shape.dirY = dy / d;
      t.shape.radius = Inst::JUG_SLICK_RANGE;
      t.shape.halfAngleDeg = Inst::JUG_SLICK_HALF_DEG;
      t.dangerId = noteBossDanger(e, "Oil Slick", t.shape, t.totalMs, v->id,
                                  false);
      combat->fxTelegraphCone(e.x, e.y, t.shape.dirX, t.shape.dirY,
                              t.shape.radius, t.shape.halfAngleDeg, t.totalMs);
      b.tells.push_back(t);
      b.slicks++;
    }
  }
  // The climb took the frame; otherwise the shared AI walks and swings
  // (held on its heap during Refit: speed 0).
  return false;
}
