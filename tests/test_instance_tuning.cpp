// Instance 0 tuning (2026-12-13): the Hex Pylon's Unstable Pulse is a charge
// with a warning (a ring and a windup), not a tick; the Iron Juggernaut turns
// up at JUG_OVERDRIVE_AT of its health.
#undef NDEBUG
#include <cassert>
#include <cmath>
#include <iostream>
#include <memory>
#include <unordered_map>
#include <vector>

#include "AbilitySystem.h"
#include "ArenaData.h"
#include "EffectManager.h"
#include "EnemySystem.h"
#include "Logger.h"

namespace {

constexpr float TICK_MS = 1000.0f / 60.0f;
constexpr uint32_t HERO = 1;
namespace Inst = Arena::Tuning::Inst;
using Arena::InstanceMob;

struct World {
  std::unordered_map<uint32_t, Player> players;
  std::vector<EnemySpawn> spawns;
  std::unique_ptr<EnemySystem> enemies;
  EffectManager effects;
  std::unique_ptr<AbilitySystem> combat;
  uint32_t foe = 0;

  explicit World(InstanceMob mob) {
    EnemySpawn s;
    s.mob = mob;
    s.type = Arena::instanceMobDef(mob).body;
    s.x = 1000.0f;
    s.y = 1000.0f;
    s.name = "test";
    s.pack = 0;
    spawns.push_back(s);
    enemies = std::make_unique<EnemySystem>(spawns);
    combat = std::make_unique<AbilitySystem>(
        players, enemies.get(), &effects, nullptr, 8000.0f, 8000.0f,
        [](const GameEventPacket&) {});
    enemies->setCombat(combat.get());
    enemies->setInstance(true, Inst::AGGRO_RANGE);
    Player p;
    p.id = HERO;
    p.characterId = Arena::CharacterId::Volgore;
    p.health = p.maxHealth = 100000.0f;
    p.x = 1200.0f;  // well inside the pylon's reach
    p.y = 1000.0f;
    players[HERO] = p;
    enemies->spawnAllEnemies();
    assert(enemies->getEnemies().size() == 1);
    foe = enemies->getEnemies().begin()->first;
  }
  Enemy& e() { return enemies->getEnemies().at(foe); }
  Player& hero() { return players[HERO]; }
  void run(float ms) {
    for (float t = 0.0f; t < ms; t += TICK_MS) {
      enemies->update(TICK_MS, players, &effects);
    }
  }
};

void testPylonPulseIsCharged() {
  World w(InstanceMob::Pylon);
  const float full = w.hero().health;
  // Quiet until it charges: no tick, no damage.
  w.run(Inst::PULSE_EVERY_MS - 500.0f);
  assert(w.hero().health == full);
  assert(w.e().special == 0);
  // It charges: the windup runs, and still no damage.
  w.run(1000.0f);
  assert(w.e().special == 3);
  assert(w.e().windupMs > 0.0f);
  assert(w.hero().health == full);
  // It lands once, for PULSE_DAMAGE.
  w.run(Inst::PULSE_WINDUP_MS);
  assert(w.e().special == 0);
  assert(std::fabs((full - w.hero().health) - Inst::PULSE_DAMAGE) < 0.01f);
  // And nothing else until the next charge.
  const float after = w.hero().health;
  w.run(Inst::PULSE_EVERY_MS * 0.5f);
  assert(w.hero().health == after);
  std::cout << "  ok: the pylon's pulse charges for " << Inst::PULSE_WINDUP_MS
            << " ms, then lands " << Inst::PULSE_DAMAGE << " once\n";
}

void testPylonWaitsForSomeone() {
  World w(InstanceMob::Pylon);
  w.hero().x = 9000.0f;  // out of reach
  w.run(Inst::PULSE_EVERY_MS + 2000.0f);
  assert(w.e().special == 0);  // it does not charge at no one
  w.hero().x = 1200.0f;
  w.run(100.0f);
  assert(w.e().special == 3);  // it charges as soon as someone is there
  std::cout << "  ok: the pylon only charges when a hero is in reach\n";
}

void testJuggernautOverdrive() {
  World w(InstanceMob::IronJuggernaut);
  w.e().campGuard = false;
  w.e().targetPlayerId = HERO;
  w.run(100.0f);
  assert(!w.e().boss.overdrive);
  const float full = w.e().maxHealth;
  w.e().health = full * (Inst::JUG_OVERDRIVE_AT + 0.05f);
  w.run(100.0f);
  assert(!w.e().boss.overdrive);  // not yet
  w.e().boss.stompMs = 15000.0f;
  w.e().health = full * (Inst::JUG_OVERDRIVE_AT - 0.01f);
  w.run(100.0f);
  assert(w.e().boss.overdrive);
  assert(w.e().boss.overdrives == 1);
  // A Stomp is on the way within a few seconds, to announce it.
  assert(w.e().boss.stompMs <= Inst::JUG_OVERDRIVE_STOMP_IN_MS);
  // It happens once, and a wipe reset puts it back.
  w.run(500.0f);
  assert(w.e().boss.overdrives == 1);
  w.enemies->resetInstanceMobs();
  assert(!w.e().boss.overdrive);
  std::cout << "  ok: the Juggernaut overdrives below " << Inst::JUG_OVERDRIVE_AT
            << " of its health, once, and a reset clears it\n";
}

}  // namespace

int main() {
  Logger::init();
  std::cout << "Instance tuning\n";
  testPylonPulseIsCharged();
  testPylonWaitsForSomeone();
  testJuggernautOverdrive();
  std::cout << "All instance tuning tests passed\n";
  return 0;
}
