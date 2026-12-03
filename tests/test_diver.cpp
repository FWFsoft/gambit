// The Venoxarid Diver (issue #107) on the real server systems: it stalks
// out of sight, marks the hero most alone, leaps on them and mauls them;
// hits and debuffs do nothing; a stun, snare, slow, grab, knock-up or a
// real shove catches it (kills it, credited to whoever did it); a hit's
// nudge does not.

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
namespace T = Arena::Tuning;
using Arena::EnemyKind;
namespace C = Arena::CharacterId;

// A and B stand together; L stands alone.
constexpr uint32_t A = 1, B = 2, L = 3;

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
  }
  void add(uint32_t id, uint32_t character, float x, float y) {
    Player p;
    p.id = id;
    p.characterId = character;
    p.health = p.maxHealth = 5000.0f;
    p.x = x;
    p.y = y;
    players[id] = p;
  }
  Enemy& at(uint32_t id) {
    Enemy* e = enemies.find(id);
    assert(e);
    return *e;
  }
  void tick() {
    combat.update(TICK_MS);
    enemies.update(TICK_MS, players, &effects);
    effects.update(TICK_MS, players, enemies.getEnemies(), &enemies);
  }
  void run(float ms) {
    for (float t = 0.0f; t < ms; t += TICK_MS) tick();
  }
  bool until(uint32_t id, Enemy::Dive dive, float maxMs) {
    for (float t = 0.0f; t < maxMs; t += TICK_MS) {
      tick();
      Enemy* e = enemies.find(id);
      if (e && e->dive == dive) return true;
    }
    return false;
  }
  // The crew: A and B together at the origin, L alone 700 px off.
  uint32_t crewAndDiver() {
    add(A, C::Gravon, 0.0f, 0.0f);
    add(B, C::Zephyr, 60.0f, 0.0f);
    add(L, C::Isaac, 0.0f, 700.0f);
    return enemies.spawn(EnemyKind::VenoxaridDiver, 500.0f, 300.0f);
  }
};

void testImmune() {
  World w;
  uint32_t id = w.crewAndDiver();
  w.combat.damageEnemy(A, w.at(id), 500.0f, 0);
  w.combat.applyToEnemy(w.at(id), EffectType::Vulnerable, 3, A);
  w.combat.applyToEnemy(w.at(id), EffectType::Wound, 5, A);
  w.tick();
  const Enemy& d = w.at(id);
  assert(d.state != EnemyState::Dead);
  assert(d.health == d.maxHealth);
  assert(w.effects.getEnemyEffects(id).effects.empty());
  std::cout << "  ok: hits and debuffs do nothing to it\n";
}

void testStalksAndMaulsTheLoneHero() {
  World w;
  uint32_t id = w.crewAndDiver();
  w.run(T::DIVER_FIRST_MS * 0.8f);
  // Stalking past the crew's sight.
  for (const auto& [pid, p] : w.players) {
    assert(std::hypot(w.at(id).x - p.x, w.at(id).y - p.y) > 640.0f);
  }
  assert(w.until(id, Enemy::Dive::Mark, T::DIVER_FIRST_MS));
  assert(w.at(id).diveVictim == L);  // the one standing alone
  w.tick();
  assert(w.at(id).targetPlayerId == L);
  // A full second of warning before it leaps.
  w.run(T::DIVER_TELEGRAPH_MS - 100.0f);
  assert(w.at(id).dive == Enemy::Dive::Mark);
  assert(w.until(id, Enemy::Dive::Latched,
                 200.0f + T::DIVER_LEAP_MS + 100.0f));
  const Enemy& d = w.at(id);
  assert(std::hypot(d.x - w.players[L].x, d.y - w.players[L].y) < 20.0f);
  float before = w.players[L].health;
  w.run(T::DIVER_SHRED_MS * 3.0f + 50.0f);
  assert(before - w.players[L].health >= T::DIVER_SHRED_DAMAGE * 3.0f - 1.0f);
  assert(w.at(id).dive == Enemy::Dive::Latched);
  std::cout << "  ok: it stalks out of sight, marks the lone hero, leaps and "
               "mauls\n";
}

// Catches it with `how` while it mauls; returns true if it died, crediting
// `expectKiller` (0 = don't check).
template <typename F>
bool caughtBy(F how, uint32_t expectKiller) {
  World w;
  uint32_t id = w.crewAndDiver();
  assert(w.until(id, Enemy::Dive::Latched,
                 T::DIVER_FIRST_MS + T::DIVER_TELEGRAPH_MS + T::DIVER_LEAP_MS + 500.0f));
  how(w, w.at(id));
  w.tick();
  w.tick();
  Enemy* e = w.enemies.find(id);
  bool dead = e && e->state == EnemyState::Dead;
  if (dead) {
    assert(e->caught);
    assert((e->netFlags2 & EnemyFlags2::DiverCaught) != 0);
    if (expectKiller) {
      bool credited = false;
      for (const auto& death : w.enemies.getDiedThisFrame()) {
        credited |= death.enemyId == id && death.killerId == expectKiller;
      }
      assert(credited);
    }
  }
  return dead;
}

void testControlCatchesIt() {
  assert(caughtBy([](World& w, Enemy& d) {
    w.combat.applyToEnemy(d, EffectType::Stunned, 1, B, 500.0f);
  }, B));
  assert(caughtBy([](World& w, Enemy& d) {
    w.combat.applyToEnemy(d, EffectType::Snared, 1, B, 500.0f);
  }, B));
  // Slow counts (a human's call, for now).
  assert(caughtBy([](World& w, Enemy& d) {
    w.combat.applyToEnemy(d, EffectType::Slow, 1, A, 500.0f);
  }, A));
  assert(caughtBy([](World& w, Enemy& d) {
    w.combat.knockUpEnemy(d, 600.0f);
  }, 0));
  // A real shove catches it; the hit's nudge does not.
  assert(caughtBy([](World& w, Enemy& d) {
    w.combat.damageEnemy(A, d, 10.0f, 0);
    w.enemies.pushEnemy(d, 1.0f, 0.0f, 90.0f, 170.0f);
  }, A));
  assert(!caughtBy([](World& w, Enemy& d) {
    w.enemies.pushEnemy(d, 1.0f, 0.0f, 12.0f, 120.0f);
  }, 0));
  std::cout << "  ok: a stun, snare, slow, knock-up or shove catches it; a "
               "nudge does not\n";
}

void testLetsGoWhenTheVictimFalls() {
  World w;
  uint32_t id = w.crewAndDiver();
  assert(w.until(id, Enemy::Dive::Latched,
                 T::DIVER_FIRST_MS + T::DIVER_TELEGRAPH_MS + T::DIVER_LEAP_MS + 500.0f));
  w.players[L].health = T::DIVER_SHRED_DAMAGE * 0.5f;
  w.run(T::DIVER_SHRED_MS + 100.0f);
  assert(w.players[L].isDead());
  assert(w.at(id).dive == Enemy::Dive::Stalk);
  assert(w.at(id).victimsDowned == 1);
  std::cout << "  ok: once its victim is down it slinks off to stalk again\n";
}

}  // namespace

// H4 (#126): the question multiplier hits the questions only, the Diver's
// fixed pounce and maul included; camp trash keeps its base damage.
float maulOverThreeShreds(float questionMult) {
  World w;
  w.enemies.setQuestionDamageMultiplier(questionMult);
  uint32_t id = w.crewAndDiver();
  assert(w.until(id, Enemy::Dive::Latched,
                 T::DIVER_FIRST_MS + T::DIVER_TELEGRAPH_MS + T::DIVER_LEAP_MS + 500.0f));
  float before = w.players[L].health;
  w.run(T::DIVER_SHRED_MS * 3.0f + 50.0f);
  return before - w.players[L].health;
}

void testQuestionDamageOnlyHitsQuestions() {
  World w;
  w.enemies.setQuestionDamageMultiplier(1.5f);
  uint32_t grunt = w.enemies.spawn(EnemyKind::VenoxaridGrunt, 0.0f, 0.0f);
  uint32_t jugg = w.enemies.spawn(EnemyKind::VenoxaridJuggernaut, 0.0f, 0.0f);
  const float gruntBase = Arena::enemyDef(EnemyKind::VenoxaridGrunt).damage;
  const float juggBase =
      Arena::enemyDef(EnemyKind::VenoxaridJuggernaut).damage;
  assert(std::fabs(w.at(grunt).damage - gruntBase) < 0.01f);
  assert(std::fabs(w.at(jugg).damage - juggBase * 1.5f) < 0.01f);
  // Changing it rescales live questions only.
  w.enemies.setQuestionDamageMultiplier(2.0f);
  assert(std::fabs(w.at(grunt).damage - gruntBase) < 0.01f);
  assert(std::fabs(w.at(jugg).damage - juggBase * 2.0f) < 0.01f);
  // The global multiplier still stacks on top.
  w.enemies.setDamageMultiplier(1.2f);
  assert(std::fabs(w.at(grunt).damage - gruntBase * 1.2f) < 0.01f);
  assert(std::fabs(w.at(jugg).damage - juggBase * 2.4f) < 0.01f);
  // The Diver's fixed maul scales too.
  const float plain = maulOverThreeShreds(1.0f);
  const float harder = maulOverThreeShreds(1.5f);
  assert(plain > 0.0f);
  assert(std::fabs(harder / plain - 1.5f) < 0.05f);
  std::cout << "  ok: question damage multiplier hits only the questions\n";
}

int main() {
  Logger::init();
  std::cout << "Diver (issue #107)\n";
  testImmune();
  testStalksAndMaulsTheLoneHero();
  testControlCatchesIt();
  testLetsGoWhenTheVictimFalls();
  testQuestionDamageOnlyHitsQuestions();
  std::cout << "All Diver tests passed\n";
  return 0;
}
