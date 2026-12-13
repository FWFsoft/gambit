// H4 follow-ups (issue #126) on the real server systems:
// - the Bruiser grabs a hero who cannot stand firm and slams them after a
//   hold, unless a hero who stands firm shoulders in or the crew breaks it
//   with damage;
// - the shore search finds open ground beside the sea, only within reach,
//   and where there is none a pack never brings a Magnarok Burner.

#include <cassert>
#include <cmath>
#include <iostream>
#include <memory>
#include <random>
#include <unordered_map>
#include <vector>

#include "AbilitySystem.h"
#include "ArenaData.h"
#include "CollisionSystem.h"
#include "EffectManager.h"
#include "EnemySystem.h"
#include "Logger.h"
#include "QuestionMix.h"
#include "TerrainGrid.h"

namespace {

constexpr float TICK_MS = 1000.0f / 60.0f;
namespace T = Arena::Tuning;
using Arena::EnemyKind;
namespace C = Arena::CharacterId;

struct World {
  std::unordered_map<uint32_t, Player> players;
  std::vector<EnemySpawn> noSpawns;
  std::vector<CollisionShape> noShapes;
  TerrainGrid grid;
  std::unique_ptr<CollisionSystem> collision;
  EnemySystem enemies{noSpawns};
  EffectManager effects;
  std::unique_ptr<AbilitySystem> combat;

  // withWater: a map whose sea runs along y < -300 (and nowhere else).
  explicit World(bool withWater = false) {
    if (withWater) {
      grid.reset(160, 160, 64, 32);
      for (int ty = 0; ty < 160; ty++) {
        for (int tx = 0; tx < 160; tx++) grid.setCell(tx, ty, 4, 1, false);
      }
      grid.finish();
      for (int ty = 0; ty < 160; ty++) {
        for (int tx = 0; tx < 160; tx++) {
          float wx, wy;
          grid.cornerToWorld(tx + 0.5f, ty + 0.5f, wx, wy);
          if (wy < -300.0f) grid.setCell(tx, ty, 2, 0, true);
        }
      }
      grid.finish();
      collision = std::make_unique<CollisionSystem>(noShapes, &grid);
    }
    combat = std::make_unique<AbilitySystem>(
        players, &enemies, &effects, collision.get(), 8000.0f, 8000.0f,
        [](const GameEventPacket&) {});
    enemies.setCombat(combat.get());
  }
  Player& add(uint32_t id, uint32_t character, float x, float y) {
    Player p;
    p.id = id;
    p.characterId = character;
    p.health = p.maxHealth = 5000.0f;
    p.x = x;
    p.y = y;
    players[id] = p;
    return players[id];
  }
  Enemy& at(uint32_t id) {
    Enemy* e = enemies.find(id);
    assert(e);
    return *e;
  }
  void tick() {
    combat->update(TICK_MS);
    enemies.update(TICK_MS, players, &effects);
    effects.update(TICK_MS, players, enemies.getEnemies(), &enemies);
  }
  void run(float ms) {
    for (float t = 0.0f; t < ms; t += TICK_MS) tick();
  }
  int stacks(uint32_t playerId, EffectType type) {
    return effects.getPlayerEffects(playerId).getStacks(type);
  }
};

// Spawns a Bruiser next to a soft hero (Isaac) and runs until it grabs.
uint32_t bruiserGrabsIsaac(World& w) {
  w.add(2, C::Isaac, 60.0f, 0.0f);
  uint32_t b = w.enemies.spawn(EnemyKind::VenoxaridBruiser, 0.0f, 0.0f);
  w.at(b).cooldownMs = 0.0f;
  for (int i = 0; i < 400 && w.at(b).grabbedId == 0; i++) w.tick();
  assert(w.at(b).grabbedId == 2);
  return b;
}

// ---- Bruiser grab ----------------------------------------------------------

void test_BruiserGrabsThenSlams() {
  World w;
  uint32_t b = bruiserGrabsIsaac(w);
  Player& isaac = w.players[2];
  assert(w.stacks(2, EffectType::Stunned) > 0);
  const float beforeSlam = isaac.health;
  w.run(T::BRUISER_GRAB_MS + 100.0f);
  assert(w.at(b).grabbedId == 0);
  assert(w.at(b).bruiserSlams == 1);
  assert(isaac.health < beforeSlam);
  assert(w.stacks(2, EffectType::Wound) >= T::BRUISER_SLAM_WOUND);
  std::cout << "  the Bruiser grabs a soft target and slams them\n";
}

void test_DefenderBreaksTheGrab() {
  World w;
  uint32_t b = bruiserGrabsIsaac(w);
  w.add(1, C::Suds, -50.0f, 0.0f);  // the Defender shoulders in
  w.run(T::BRUISER_GRAB_MS + 100.0f);
  assert(w.at(b).bruiserGrabsBroken == 1);
  assert(w.at(b).bruiserSlams == 0);
  assert(w.stacks(2, EffectType::Stunned) == 0);
  std::cout << "  a Defender shouldering in breaks the grab\n";
}

void test_DamageBreaksTheGrab() {
  World w;
  uint32_t b = bruiserGrabsIsaac(w);
  w.at(b).health -= T::BRUISER_GRAB_BREAK_DAMAGE + 1.0f;
  w.tick();
  assert(w.at(b).grabbedId == 0 && w.at(b).bruiserGrabsBroken == 1);
  std::cout << "  enough damage breaks the grab\n";
}

// ---- Burner and water ------------------------------------------------------

// The shore search the director and the CPU Playmaker use: open ground next
// to the sea, and none where there is no water in reach.
void test_NearestShoreFindsTheWatersEdge() {
  World w(true);
  float sx = 0.0f, sy = 0.0f;
  assert(w.grid.nearestShore(0.0f, 200.0f, 900.0f, sx, sy));
  assert(sy > -300.0f - 40.0f && sy < -300.0f + 60.0f);  // just south of it
  assert(!w.grid.waterAt(sx, sy));
  assert(!w.grid.nearestShore(0.0f, 1500.0f, 900.0f, sx, sy));  // too far
  World dry;  // no terrain at all
  assert(!dry.grid.nearestShore(0.0f, 0.0f, 5000.0f, sx, sy));
  std::cout << "  the shore search finds the water's edge, only in reach\n";
}

// Where the director finds no water, a pack never brings a Burner.
void test_NoBurnerWithoutWater() {
  std::mt19937 rng(7);
  for (int i = 0; i < 4000; i++) {
    const int round = 1 + i % 3;
    EnemyKind k = Arena::pickQuestion(round, i % 2 == 0, EnemyKind::Count,
                                      EnemyKind::Count, rng,
                                      EnemyKind::MagnarokBurner);
    assert(k != EnemyKind::MagnarokBurner);
  }
  std::cout << "  no water in reach: the Burner is never picked\n";
}

}  // namespace

int main() {
  Logger::init();
  std::cout << "H4 follow-ups (#126): the Bruiser grab, the Burner and water\n";
  test_BruiserGrabsThenSlams();
  test_DefenderBreaksTheGrab();
  test_DamageBreaksTheGrab();
  test_NearestShoreFindsTheWatersEdge();
  test_NoBurnerWithoutWater();
  std::cout << "All H4 follow-up tests passed\n";
  return 0;
}
