// Setup credit and plays (issue #120, specs/infusion-builds.md "Playmaker
// feel"): crew damage on an enemy a Playmaker controlled or moved in the
// last 3 s also scores for the Playmaker, and one ability use that catches
// 3 or more enemies within 3.5 s is a play (PLAY MADE).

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

// S: a Striker. P: a Playmaker (Zephyr).
constexpr uint32_t S = 1, P = 2;

struct World {
  std::unordered_map<uint32_t, Player> players;
  std::vector<EnemySpawn> noSpawns;
  EnemySystem enemies{noSpawns};
  EffectManager effects;
  std::vector<GameEventPacket> events;
  AbilitySystem combat;

  World()
      : combat(players, &enemies, &effects, nullptr, 8000.0f, 8000.0f,
               [this](const GameEventPacket& e) { events.push_back(e); }) {
    enemies.setCombat(&combat);
    add(S, C::Gravon, -200.0f, 0.0f);
    add(P, C::Zephyr, 0.0f, 0.0f);
  }
  void add(uint32_t id, uint32_t character, float x, float y) {
    Player p;
    p.id = id;
    p.characterId = character;
    p.health = p.maxHealth = 100000.0f;
    p.godMode = true;
    p.x = x;
    p.y = y;
    players[id] = p;
  }
  Enemy& at(uint32_t id) {
    Enemy* e = enemies.find(id);
    assert(e);
    return *e;
  }
  uint32_t grunt(float x, float y) {
    uint32_t id = enemies.spawn(EnemyKind::VenoxaridGrunt, x, y);
    at(id).health = at(id).maxHealth = 1e7f;
    at(id).passive = true;
    return id;
  }
  void run(float ms) {
    for (float t = 0.0f; t < ms; t += TICK_MS) {
      combat.update(TICK_MS);
      enemies.update(TICK_MS, players, &effects);
    }
  }
  void press(uint32_t id, uint8_t buttons, float aimX, float aimY, float ms) {
    for (float t = 0.0f; t < ms; t += TICK_MS) {
      combat.setInput(players[id], buttons, aimX, aimY);
      combat.update(TICK_MS);
      enemies.update(TICK_MS, players, &effects);
    }
  }
  int playsMade() const {
    int n = 0;
    for (const GameEventPacket& e : events) {
      if (e.kind == GameEventKind::PlayMade) n++;
    }
    return n;
  }
  const GameEventPacket* lastPlay() const {
    for (auto it = events.rbegin(); it != events.rend(); ++it) {
      if (it->kind == GameEventKind::PlayMade) return &*it;
    }
    return nullptr;
  }
};

void testCreditInsideTheWindowOnly() {
  World w;
  uint32_t e = w.grunt(300.0f, 0.0f);
  w.combat.applyToEnemy(w.at(e), EffectType::Stunned, 1, P, 1000.0f);
  assert(w.at(e).setupBy == P);

  // The Striker's hit scores for the Playmaker too, at the set share.
  float applied = w.combat.damageEnemy(S, w.at(e), 100.0f);
  assert(applied > 0.0f);
  const Player& maker = w.players[P];
  float expected = applied * 0.12f * T::SETUP_CREDIT_SHARE;
  assert(std::fabs(maker.setupPoints - expected) < 0.01f);
  assert(std::fabs(w.combat.tallies().at(P).setupDamage - applied) < 0.01f);

  // The Playmaker's own hits are not setup credit.
  float before = maker.setupPoints;
  w.combat.damageEnemy(P, w.at(e), 100.0f);
  assert(maker.setupPoints == before);

  // Past the window: no more credit.
  w.run(T::SETUP_WINDOW_MS + 100.0f);
  w.combat.damageEnemy(S, w.at(e), 100.0f);
  assert(maker.setupPoints == before);
  std::cout << "  ok: crew damage inside 3 s credits the Playmaker, after "
               "it does not\n";
}

void testOnlyPlaymakersEarnIt() {
  World w;
  uint32_t e = w.grunt(300.0f, 0.0f);
  w.combat.applyToEnemy(w.at(e), EffectType::Stunned, 1, S, 1000.0f);
  assert(w.at(e).setupBy == 0);
  // A soft Slow is not a setup either.
  w.combat.applyToEnemy(w.at(e), EffectType::Slow, 1, P, 1000.0f);
  assert(w.at(e).setupBy == 0);
  std::cout << "  ok: only a Playmaker's control counts, and Slow does not\n";
}

// Zephyr's Eye of the Storm (RMB) pulls everything around the aim point
// in, then stuns it: one ability use.
int pullPlay(int grunts) {
  World w;
  const float ax = 300.0f, ay = 0.0f;
  for (int i = 0; i < grunts; i++) {
    float angle = 6.2832f * i / grunts;
    w.grunt(ax + 80.0f * std::cos(angle), ay + 80.0f * std::sin(angle));
  }
  w.press(P, InputButtons::Secondary, ax, ay, 100.0f);
  w.press(P, 0, ax, ay, 50.0f);
  // Someone cashes it in.
  for (auto& [id, enemy] : w.enemies.getEnemies()) {
    w.combat.damageEnemy(S, enemy, 50.0f);
  }
  assert(w.playsMade() == 0);  // the window is still open
  w.run(T::PLAY_WINDOW_MS + 100.0f);
  int made = w.playsMade();
  if (made > 0) {
    const GameEventPacket* play = w.lastPlay();
    assert(play->sourceId == P);
    assert(play->param == grunts);
    assert(play->value > 0.0f);  // the crew's damage on them
    assert(w.players[P].playsMade == 1);
    assert(w.players[P].setupPoints > 0.0f);
  }
  return made;
}

void testPlayMadeAtThree() {
  assert(pullPlay(3) == 1);
  assert(pullPlay(2) == 0);
  std::cout << "  ok: PLAY MADE at 3 caught by one ability use, not at 2\n";
}

void testTwoUsesAreTwoPlays() {
  // Two enemies from one use and one from the next are not a play.
  World w;
  uint32_t a = w.grunt(300.0f, 0.0f), b = w.grunt(320.0f, 40.0f),
           c = w.grunt(-300.0f, 0.0f);
  w.combat.noteSetup(P, w.at(a));
  w.combat.noteSetup(P, w.at(b));
  w.players[P].playCast++;  // the next ability use
  w.combat.noteSetup(P, w.at(c));
  w.run(T::PLAY_WINDOW_MS + 100.0f);
  assert(w.playsMade() == 0);
  std::cout << "  ok: catches from two ability uses do not add up\n";
}

}  // namespace

int main() {
  Logger::init();
  std::cout << "Setup credit and plays (issue #120)\n";
  testCreditInsideTheWindowOnly();
  testOnlyPlaymakersEarnIt();
  testPlayMadeAtThree();
  testTwoUsesAreTwoPlays();
  std::cout << "All setup credit tests passed\n";
  return 0;
}
