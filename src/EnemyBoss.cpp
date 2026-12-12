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

#include <algorithm>
#include <cassert>
#include <cmath>

#include "AbilitySystem.h"
#include "CollisionSystem.h"
#include "EnemySystem.h"
#include "HealthLedger.h"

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
  }
  return "?";
}

void EnemySystem::configureBoss(Enemy& e) {
  assert(e.isJuggernaut());
  e.boss = Enemy::Boss{};
  Enemy::Boss& b = e.boss;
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
  if (!e.isJuggernaut() || damage <= 0.0f) return damage;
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
  const float over = b.overclocked ? Inst::JUG_OVERCLOCK_DAMAGE : 1.0f;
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
    default:
      break;
  }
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
      if (std::hypot(p.x - c.x, p.y - c.y) <=
          Inst::JUG_CELL_RADIUS + Arena::Tuning::PLAYER_RADIUS * 0.5f) {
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
  const float rate = b.overclocked ? Inst::JUG_OVERCLOCK_SPEED : 1.0f;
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
