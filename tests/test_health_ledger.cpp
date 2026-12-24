// The health ledger (#126 follow-up): every point of health a hero loses
// is reported once with its cause, so ArenaSim can say where the crew's
// health goes. Also the raid and prowler tags it relies on.

#include <cassert>
#include <cstring>
#include <cmath>
#include <iostream>
#include <unordered_map>
#include <vector>

#include "AbilitySystem.h"
#include "ArenaData.h"
#include "EffectManager.h"
#include "EnemySystem.h"
#include "HealthLedger.h"
#include "Logger.h"
#include "sim_metrics.h"

namespace {

constexpr float TICK_MS = 1000.0f / 60.0f;
using Arena::EnemyKind;
using HealthLedger::Cause;
namespace C = Arena::CharacterId;

constexpr uint32_t HERO = 1;

struct World {
  std::unordered_map<uint32_t, Player> players;
  std::vector<EnemySpawn> noSpawns;
  EnemySystem enemies{noSpawns};
  EffectManager effects;
  AbilitySystem combat;
  std::vector<HealthLedger::Entry> entries;
  std::vector<HealthLedger::Stacks> stacks;

  World()
      : combat(players, &enemies, &effects, nullptr, 8000.0f, 8000.0f,
               [](const GameEventPacket&) {}) {
    enemies.setCombat(&combat);
    Player p;
    p.id = HERO;
    p.characterId = C::Zephyr;
    p.health = p.maxHealth = 500.0f;
    players[HERO] = p;
    HealthLedger::sink() = [this](const HealthLedger::Entry& e) {
      entries.push_back(e);
    };
    HealthLedger::stacksSink() = [this](const HealthLedger::Stacks& s) {
      stacks.push_back(s);
    };
  }
  ~World() {
    HealthLedger::sink() = nullptr;
    HealthLedger::stacksSink() = nullptr;
  }
  Player& hero() { return players.at(HERO); }
  float total(Cause cause) const {
    float sum = 0.0f;
    for (const auto& e : entries) {
      if (e.cause == cause) sum += e.amount;
    }
    return sum;
  }
  float total() const {
    float sum = 0.0f;
    for (const auto& e : entries) sum += e.amount;
    return sum;
  }
};

bool near(float a, float b) { return std::fabs(a - b) < 0.01f; }

void testHitsByCause() {
  World w;
  uint32_t grunt = w.enemies.spawn(EnemyKind::VenoxaridGrunt, 900.0f, 0.0f);

  // A live enemy's hit, after a shield soaks part of it.
  w.hero().shield = 4.0f;
  w.combat.damagePlayer(w.hero(), 10.0f, grunt);
  assert(w.entries.size() == 1);
  assert(w.entries[0].cause == Cause::EnemyHit);
  assert(w.entries[0].sourceId == grunt);
  assert(w.entries[0].detail == static_cast<int>(EnemyKind::VenoxaridGrunt));
  assert(near(w.entries[0].amount, 500.0f - w.hero().health));
  assert(near(w.entries[0].amount, 6.0f));

  // Its own ground damage over time.
  w.combat.damagePlayer(w.hero(), 5.0f, grunt, DamageFlag::Dot);
  assert(w.entries.back().cause == Cause::EnemyHazard);

  // Passed on from a crewmate.
  w.combat.damagePlayer(w.hero(), 5.0f, grunt, DamageFlag::Shared);
  assert(w.entries.back().cause == Cause::Shared);

  // No enemy, tagged by the caller (the finale's zone).
  {
    HealthLedger::Scope zone(Cause::ZoneDamage);
    w.combat.damagePlayer(w.hero(), 5.0f, 0, DamageFlag::Dot);
  }
  assert(w.entries.back().cause == Cause::ZoneDamage);
  w.combat.damagePlayer(w.hero(), 5.0f, 0);
  assert(w.entries.back().cause == Cause::Other);

  // A shot landing after its enemy died.
  w.enemies.find(grunt)->state = EnemyState::Dead;
  w.combat.damagePlayer(w.hero(), 5.0f, grunt);
  assert(w.entries.back().cause == Cause::EnemyHitOrphan);

  // A killing blow counts only the health there was.
  w.hero().health = 3.0f;
  const size_t before = w.entries.size();
  uint32_t other = w.enemies.spawn(EnemyKind::VenoxaridGrunt, 900.0f, 0.0f);
  w.combat.damagePlayer(w.hero(), 50.0f, other);
  assert(w.entries.size() == before + 1);
  assert(near(w.entries.back().amount, 3.0f));
  std::cout << "  ok: hits are ledgered by cause, after shields\n";
}

void testWoundTicksAndStacks() {
  World w;
  uint32_t grunt = w.enemies.spawn(EnemyKind::VenoxaridGrunt, 900.0f, 0.0f);
  w.combat.applyToPlayer(w.hero(), EffectType::Wound, 2, grunt);
  w.combat.applyToPlayer(w.hero(), EffectType::Wound, 1, HERO);
  assert(w.stacks.size() == 2);
  assert(w.stacks[0].added == 2 && w.stacks[0].sourceId == grunt);
  assert(w.stacks[1].added == 1 && w.stacks[1].sourceId == HERO);
  // At the cap, nothing more is added.
  w.combat.applyToPlayer(w.hero(), EffectType::Wound, 50, grunt);
  const int cap = EffectRegistry::get(EffectType::Wound).maxStacks;
  assert(w.stacks.back().added == cap - 3);

  for (int i = 0; i < 70; i++) {
    w.effects.update(TICK_MS, w.players, w.enemies.getEnemies(), &w.enemies);
  }
  assert(w.total(Cause::EffectDot) > 0.0f);
  for (const auto& e : w.entries) {
    assert(e.cause == Cause::EffectDot);
    assert(e.detail == static_cast<int>(EffectType::Wound));
    assert(e.sourceId == grunt);  // whoever opened the instance
  }
  assert(near(w.total(), 500.0f - w.hero().health));
  std::cout << "  ok: Wound ticks and the stacks behind them are ledgered\n";
}

void testEverythingAddsUp() {
  World w;
  uint32_t grunt = w.enemies.spawn(EnemyKind::VenoxaridGrunt, 900.0f, 0.0f);
  w.combat.applyToPlayer(w.hero(), EffectType::Poison, 3, grunt);
  for (int i = 0; i < 400; i++) {
    if (i % 30 == 0) w.combat.damagePlayer(w.hero(), 7.0f, grunt);
    w.combat.update(TICK_MS);
    w.effects.update(TICK_MS, w.players, w.enemies.getEnemies(), &w.enemies);
  }
  assert(w.total(Cause::EnemyHit) > 0.0f);
  assert(w.total(Cause::EffectDot) > 0.0f);
  assert(near(w.total(), 500.0f - w.hero().health));
  std::cout << "  ok: the ledger adds up to the health lost\n";
}

void testRaidAndProwlerTags() {
  World w;
  // The Behemoth always walks on the ship; only a raid makes it a raider.
  uint32_t stray = w.enemies.spawn(EnemyKind::VenoxaridBehemoth, 0.0f, 0.0f);
  assert(w.enemies.find(stray)->targetShip);
  assert(!w.enemies.find(stray)->fromRaid);
  EnemySystem::SpawnOptions raid;
  raid.targetShip = true;
  uint32_t raider =
      w.enemies.spawn(EnemyKind::VenoxaridBehemoth, 0.0f, 0.0f, raid);
  assert(w.enemies.find(raider)->fromRaid);
  EnemySystem::SpawnOptions prowl;
  prowl.prowler = true;
  uint32_t prowler = w.enemies.spawn(EnemyKind::VenoxaridGrunt, 0.0f, 0.0f, prowl);
  assert(w.enemies.find(prowler)->prowler);
  assert(!w.enemies.find(prowler)->fromRaid);
  assert(!w.enemies.find(stray)->prowler);
  std::cout << "  ok: raid and prowler tags\n";
}

void testNoSinkNoCost() {
  World w;
  HealthLedger::sink() = nullptr;
  HealthLedger::stacksSink() = nullptr;
  w.combat.damagePlayer(w.hero(), 10.0f, 0);
  assert(w.entries.empty() && near(w.hero().health, 490.0f));
  std::cout << "  ok: with no sink the game is unchanged\n";
}

}  // namespace

// Dangers (the sim's avoidable damage): hits inside a DangerScope carry
// its id, and an enemy's ground zone is noted with its area and its ticks
// carry it. With no sink a danger still gets an id and keeps its name (the
// combat log names the mechanic), but nobody is called.
void testDangers() {
  World w;
  uint32_t grunt = w.enemies.spawn(EnemyKind::VenoxaridGrunt, 900.0f, 0.0f);
  {
    HealthLedger::Danger unheard;
    unheard.mechanic = "unheard";
    const uint32_t quiet = HealthLedger::noteDanger(unheard);  // no sink yet
    assert(quiet != 0 && std::strcmp(HealthLedger::mechanicOf(quiet), "unheard") == 0);
  }

  std::vector<HealthLedger::Danger> noted;
  HealthLedger::dangerSink() = [&](const HealthLedger::Danger& d) {
    noted.push_back(d);
  };
  HealthLedger::Danger breath;
  breath.enemyId = grunt;
  breath.mechanic = "test breath";
  breath.windupMs = 1800.0f;
  const uint32_t id = HealthLedger::noteDanger(breath);
  assert(id != 0 && noted.size() == 1 && noted[0].id == id);
  {
    HealthLedger::DangerScope scope(id);
    w.combat.damagePlayer(w.hero(), 10.0f, grunt);
  }
  assert(w.entries.back().dangerId == id);
  w.combat.damagePlayer(w.hero(), 10.0f, grunt);
  assert(w.entries.back().dangerId == 0);  // the scope is gone

  // An enemy pool under the hero: noted at spawn, its ticks carry it.
  AbilitySystem::Zone pool;
  pool.fromEnemy = true;
  pool.ownerId = grunt;
  pool.x = w.hero().x;
  pool.y = w.hero().y;
  pool.radius = 60.0f;
  pool.dangerName = "test pool";
  AbilitySystem* sys = &w.combat;
  pool.onPlayerTick = [sys, grunt](AbilitySystem::Zone&, Player& victim) {
    sys->damagePlayer(victim, 5.0f, grunt, DamageFlag::Dot);
  };
  w.combat.spawnZone(pool);
  assert(noted.size() == 2 && noted[1].ground && noted[1].radius == 60.0f);
  const size_t before = w.entries.size();
  for (int i = 0; i < 20; i++) w.combat.update(TICK_MS);
  assert(w.entries.size() > before);
  assert(w.entries.back().dangerId == noted[1].id);
  HealthLedger::dangerSink() = nullptr;

  // The sim's way out: a circle from its edge, a cone sideways or out the
  // far end, nothing from outside.
  using SimMetrics::Avoidance;
  const float R = Arena::Tuning::PLAYER_RADIUS;
  HealthLedger::Danger circle;
  circle.radius = 100.0f;
  assert(near(Avoidance::escape(circle, 40.0f, 0.0f), 100.0f + R - 40.0f));
  assert(Avoidance::escape(circle, 200.0f, 0.0f) == 0.0f);
  HealthLedger::Danger cone;
  cone.shape = HealthLedger::Danger::Shape::Cone;
  cone.radius = 300.0f;
  cone.halfAngleDeg = 45.0f;
  assert(Avoidance::escape(cone, 0.0f, -200.0f) == 0.0f);  // beside it
  assert(Avoidance::escape(cone, 400.0f, 0.0f) == 0.0f);   // past it
  const float mid = Avoidance::escape(cone, 200.0f, 0.0f);
  assert(mid > 0.0f && mid < 116.0f + 0.01f);  // the far end is 116 away
  // A ground zone's tick: too fresh to have left, stood in it, or held in
  // it by control from before they could have walked out.
  using V = Avoidance::Verdict;
  Avoidance::Taken tick;
  tick.ground = true;
  tick.groundWalkMs = 400.0f;  // reaction 300: leaving took 700 ms
  tick.ageMs = 600.0f;
  assert(Avoidance::judge(tick, 300.0f) == V::LandedUnder);
  tick.ageMs = 1100.0f;
  assert(Avoidance::judge(tick, 300.0f) == V::StayedIn);
  tick.heldMs = 900.0f;  // snared at 200 ms, before they could leave
  assert(Avoidance::judge(tick, 300.0f) == V::Locked);
  tick.heldMs = 300.0f;  // snared at 800 ms: they had time to go
  assert(Avoidance::judge(tick, 300.0f) == V::StayedIn);
  // The line 8 design call: what is left out of the count.
  assert(Avoidance::designCall("Blood Toll", false, 1));
  assert(Avoidance::designCall("Unstable Pulse", false, 5));
  assert(Avoidance::designCall("Rattle Chains", false, 1));
  assert(Avoidance::designCall("Crushing Blow", true, 1));
  assert(!Avoidance::designCall("Crushing Blow", false, 1));
  assert(!Avoidance::designCall("Corrosive Bite", false, 1));
  // Death Coil has a grace to walk out in: every tick counts.
  assert(!Avoidance::designCall("Death Coil", false, 1));
  assert(!Avoidance::designCall("Death Coil", false, 3));
  assert(!Avoidance::designCall("Acid Splash", true, 1));
  Avoidance::Taken called = tick;
  called.byDesign = true;
  assert(Avoidance::judge(called, 300.0f) == V::ByDesign);
  assert(!Avoidance::avoidable(V::ByDesign));
  std::cout << "  ok: dangers tag their hits; the way out is measured\n";
}

int main() {
  Logger::init();
  std::cout << "Health ledger (#126)\n";
  testHitsByCause();
  testWoundTicksAndStacks();
  testEverythingAddsUp();
  testRaidAndProwlerTags();
  testNoSinkNoCost();
  testDangers();
  std::cout << "All health ledger tests passed\n";
  return 0;
}
