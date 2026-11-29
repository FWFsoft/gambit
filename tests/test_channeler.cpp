// The Venoxarid Channeler (issue #110) on the real server systems: once a
// hero is near its pack it plants behind it and channels a 3 s rally; a
// finished rally heals the pack and makes it Berserk, Empowered and Hasted;
// a stun, a real shove or an enemy knocked into it interrupts the cast, a
// hit's nudge does not; two Channelers take turns.

#include <cassert>
#include <cmath>
#include <iostream>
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
namespace T = Arena::Tuning;
using Arena::EnemyKind;

struct World {
  std::unordered_map<uint32_t, Player> players;
  std::vector<EnemySpawn> noSpawns;
  EnemySystem enemies{noSpawns};
  EffectManager effects;
  AbilitySystem combat;

  World()
      : combat(players, &enemies, &effects, nullptr, 8000.0f, 8000.0f,
               [](const GameEventPacket&) {}) {
    enemies.setCombat(&combat);
    Player hero;
    hero.id = HERO;
    hero.characterId = Arena::CharacterId::Wade;
    hero.health = hero.maxHealth = 100000.0f;
    hero.godMode = true;
    hero.x = 0.0f;
    hero.y = 0.0f;
    players[HERO] = hero;
  }
  Enemy& at(uint32_t id) {
    Enemy* e = enemies.find(id);
    assert(e);
    return *e;
  }
  // A Channeler at (x, y) with two hurt grunts in front of it (toward the
  // hero), standing still. Returns the Channeler's id.
  uint32_t pack(float x, float y, std::vector<uint32_t>* grunts = nullptr) {
    uint32_t id = enemies.spawn(EnemyKind::VenoxaridChanneler, x, y);
    for (int i = 0; i < 2; i++) {
      uint32_t g = enemies.spawn(EnemyKind::VenoxaridGrunt, x - 120.0f,
                                 y - 30.0f + 60.0f * i);
      at(g).health = at(g).maxHealth * 0.5f;
      at(g).passive = true;  // they hold still, so only the Channeler moves
      if (grunts) grunts->push_back(g);
    }
    return id;
  }
  void tick() {
    combat.update(TICK_MS);
    enemies.update(TICK_MS, players, &effects);
    effects.update(TICK_MS, players, enemies.getEnemies(), &enemies);
  }
  // Runs until the Channeler starts its cast; false if it never does.
  bool untilChanneling(uint32_t id, float maxMs = 6000.0f) {
    for (float t = 0.0f; t < maxMs; t += TICK_MS) {
      tick();
      if (at(id).channeling) return true;
    }
    return false;
  }
  void run(float ms) {
    for (float t = 0.0f; t < ms; t += TICK_MS) tick();
  }
};

void testRallyHealsAndEnrages() {
  World w;
  std::vector<uint32_t> grunts;
  uint32_t id = w.pack(400.0f, 0.0f, &grunts);
  assert(w.untilChanneling(id));
  Enemy& c = w.at(id);
  // Planted behind its pack: further from the hero than the pack is.
  const Player& hero = w.players[HERO];
  auto from = [&](float x, float y) { return std::hypot(x - hero.x, y - hero.y); };
  float packX = (w.at(grunts[0]).x + w.at(grunts[1]).x) * 0.5f;
  float packY = (w.at(grunts[0]).y + w.at(grunts[1]).y) * 0.5f;
  assert(from(c.x, c.y) > from(packX, packY) + 40.0f);
  assert((c.netFlags2 & EnemyFlags2::Channeling) != 0);
  w.run(T::CHANNELER_CHANNEL_MS + 100.0f);
  assert(w.at(id).castsCompleted == 1);
  assert(!w.at(id).channeling);
  for (uint32_t g : grunts) {
    const Enemy& e = w.at(g);
    assert(e.health >= e.maxHealth - 0.5f);
    const ActiveEffects& fx = w.effects.getEnemyEffects(g);
    assert(fx.hasEffect(EffectType::Berserk));
    assert(fx.getStacks(EffectType::Empowered) == T::CHANNELER_RALLY_EMPOWER);
    assert(fx.hasEffect(EffectType::Haste));
  }
  std::cout << "  ok: a finished rally heals and enrages the pack\n";
}

void testStunInterrupts() {
  World w;
  std::vector<uint32_t> grunts;
  uint32_t id = w.pack(400.0f, 0.0f, &grunts);
  assert(w.untilChanneling(id));
  w.effects.applyEffect(id, EffectType::Stunned, 1, 800.0f, HERO,
                        w.enemies.getEnemies());
  w.tick();
  assert(w.at(id).castsInterrupted == 1);
  assert(!w.at(id).channeling);
  assert((w.at(id).netFlags2 & EnemyFlags2::Interrupted) != 0);
  // No rally went off: the grunts are still hurt.
  w.run(T::CHANNELER_CHANNEL_MS);
  assert(w.at(id).castsCompleted == 0);
  assert(w.at(grunts[0]).health < w.at(grunts[0]).maxHealth);
  std::cout << "  ok: a stun interrupts the cast\n";
}

void testShoveInterruptsNudgeDoesNot() {
  World w;
  uint32_t id = w.pack(400.0f, 0.0f);
  assert(w.untilChanneling(id));
  w.enemies.pushEnemy(w.at(id), 1.0f, 0.0f, 12.0f, 120.0f);
  w.run(200.0f);
  assert(w.at(id).channeling);
  assert(w.at(id).castsInterrupted == 0);
  w.enemies.pushEnemy(w.at(id), 1.0f, 0.0f, 90.0f, 170.0f);
  w.tick();
  assert(!w.at(id).channeling);
  assert(w.at(id).castsInterrupted == 1);
  std::cout << "  ok: a shove interrupts, a hit's nudge does not\n";
}

void testThrownEnemyInterrupts() {
  World w;
  uint32_t id = w.pack(400.0f, 0.0f);
  assert(w.untilChanneling(id));
  Enemy& c = w.at(id);
  uint32_t thrown = w.enemies.spawn(EnemyKind::VenoxaridGrunt, c.x - 70.0f,
                                    c.y);
  w.enemies.pushEnemy(w.at(thrown), 1.0f, 0.0f, 200.0f, 250.0f);
  w.run(300.0f);
  assert(w.at(id).castsInterrupted == 1);
  std::cout << "  ok: an enemy knocked into it interrupts the cast\n";
}

void testChannelersTakeTurns() {
  World w;
  uint32_t a = w.pack(400.0f, -200.0f);
  uint32_t b = w.pack(400.0f, 200.0f);
  float firstAt = -1.0f, secondAt = -1.0f;
  for (float t = 0.0f; t < 12000.0f; t += TICK_MS) {
    w.tick();
    bool ca = w.at(a).channeling, cb = w.at(b).channeling;
    assert(!(ca && cb));
    if ((ca || cb) && firstAt < 0.0f) firstAt = t;
    if (firstAt >= 0.0f && secondAt < 0.0f &&
        w.at(a).castsStarted + w.at(b).castsStarted == 2) {
      secondAt = t;
    }
  }
  assert(firstAt >= 0.0f && secondAt >= 0.0f);
  assert(secondAt - firstAt >= T::CHANNELER_STAGGER_MS);
  std::cout << "  ok: two Channelers never cast at once\n";
}

}  // namespace

int main() {
  Logger::init();
  std::cout << "Channeler (issue #110)\n";
  testRallyHealsAndEnrages();
  testStunInterrupts();
  testShoveInterruptsNudgeDoesNot();
  testThrownEnemyInterrupts();
  testChannelersTakeTurns();
  std::cout << "All Channeler tests passed\n";
  return 0;
}
