// The crew steps out of telegraphs (CrewBrain::dodge): out of an enemy
// mechanic winding up on them, once it has shown for a reaction's time and
// only if they can get clear before it lands; never for a basic swing;
// a cast under way is finished first when there is time.
#undef NDEBUG
#include <cassert>
#include <cmath>
#include <iostream>
#include <unordered_map>
#include <vector>

#include "CollisionSystem.h"
#include "CrewBrain.h"
#include "Logger.h"

namespace {

constexpr uint32_t ME = 7;
constexpr uint32_t FOE = 900;

struct World {
  std::vector<CollisionShape> shapes;
  CollisionSystem collision{shapes};
  CrewBrain brain{&collision, 4000.0f, 4000.0f, "assets/ai/crew"};
  CrewBrain::Players players;
  CrewBrain::Enemies enemies;

  World() {
    brain.navigation().setFocus(0.0f, 0.0f,
                                1500.0f);  // the world is centred on 0
    bool baked = false;
    for (int i = 0; i < 5 && !baked; i++)
      baked = brain.navigation().refresh(1100.0f);
    assert(baked && "no navmesh on an open floor");
    Player p;
    p.id = ME;
    p.characterId = Arena::CharacterId::Zephyr;
    p.health = p.maxHealth = 200.0f;
    p.x = 0.0f;
    p.y = 0.0f;
    players[ME] = p;
  }
  Player& me() { return players[ME]; }
  // An enemy 80 px off winding up a circle on the hero.
  Enemy& windingUp(float radius, float totalMs, float leftMs, bool basic) {
    Enemy e;
    e.id = FOE;
    e.x = me().x + 80.0f;
    e.y = me().y;
    e.health = e.maxHealth = 500.0f;
    e.state = EnemyState::Attack;
    e.targetPlayerId = ME;
    e.windupTotalMs = totalMs;
    e.windupMs = leftMs;
    e.tell.active = true;
    e.tell.basic = basic;
    e.tell.x = me().x;
    e.tell.y = me().y;
    e.tell.radius = radius;
    enemies[FOE] = e;
    return enemies[FOE];
  }
};

bool clearOf(float x, float y, const Enemy& e) {
  return std::hypot(x - e.tell.x, y - e.tell.y) >
         e.tell.radius + Arena::Tuning::PLAYER_RADIUS;
}

void testStepsOutOfAMechanic() {
  World w;
  const Enemy& e = w.windingUp(100.0f, 1800.0f, 1200.0f, false);
  float x = 0.0f, y = 0.0f;
  assert(w.brain.dodge(w.me(), w.enemies, x, y));
  assert(w.brain.dodging(ME));
  assert(clearOf(x, y, e));
  assert(std::hypot(x - w.me().x, y - w.me().y) <= CrewBrain::DODGE_MAX_STEP);
  std::cout << "  ok: steps out of a mechanic, to a spot clear of it\n";
}

void testWaitsAReaction() {
  World w;
  w.windingUp(100.0f, 1800.0f, 1800.0f - 100.0f, false);  // shown 100 ms
  float x, y;
  assert(!w.brain.dodge(w.me(), w.enemies, x, y));
  std::cout << "  ok: not before a reaction's time\n";
}

void testBasicSwingsAndHopelessOnesAreTaken() {
  World w;
  w.windingUp(100.0f, 900.0f, 500.0f, true);
  float x, y;
  assert(!w.brain.dodge(w.me(), w.enemies, x, y));
  // Too little warning left to walk 116 px.
  w.windingUp(100.0f, 1800.0f, 120.0f, false);
  assert(!w.brain.dodge(w.me(), w.enemies, x, y));
  // Too big to leave within the step (Blood Toll's 900).
  w.windingUp(900.0f, 1500.0f, 1100.0f, false);
  assert(!w.brain.dodge(w.me(), w.enemies, x, y));
  std::cout << "  ok: basic swings, too-late and too-big ones are taken\n";
}

void testFinishesACastWhenThereIsTime() {
  World w;
  w.windingUp(100.0f, 1800.0f, 1400.0f, false);
  w.me().castSlot = 2;
  w.me().castTotalMs = 1000.0f;
  w.me().castMs = 900.0f;  // 100 ms left: finish, then walk
  float x, y;
  assert(!w.brain.dodge(w.me(), w.enemies, x, y));
  assert(w.brain.dodging(ME));  // but start nothing new
  w.me().castMs = 0.0f;         // a whole second left: walk now (it cancels)
  assert(w.brain.dodge(w.me(), w.enemies, x, y));
  std::cout << "  ok: a cast is finished only when there is time\n";
}

void testNothingToDodge() {
  World w;
  w.windingUp(100.0f, 1800.0f, 1200.0f, false);
  w.enemies[FOE].tell.x += 600.0f;  // it lands somewhere else
  float x, y;
  assert(!w.brain.dodge(w.me(), w.enemies, x, y));
  assert(!w.brain.dodging(ME));
  std::cout << "  ok: nothing to step out of\n";
}

}  // namespace

int main() {
  Logger::init();
  std::cout << "Crew dodge\n";
  testStepsOutOfAMechanic();
  testWaitsAReaction();
  testBasicSwingsAndHopelessOnesAreTaken();
  testFinishesACastWhenThereIsTime();
  testNothingToDodge();
  std::cout << "All crew dodge tests passed\n";
  return 0;
}
