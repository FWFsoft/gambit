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

#include "AbilitySystem.h"
#include "CollisionSystem.h"
#include "CrewBrain.h"
#include "EffectManager.h"
#include "EnemySystem.h"
#include "Ground.h"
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
  return !Ground::inCircle(e.tell.x, e.tell.y, e.tell.radius, x, y,
                           Arena::Tuning::PLAYER_RADIUS);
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
  float x = 0.0f, y = 0.0f;  // the goal: where it stands
  assert(!w.brain.dodge(w.me(), w.enemies, x, y));
  std::cout << "  ok: not before a reaction's time\n";
}

void testBasicSwingsAndHopelessOnesAreTaken() {
  World w;
  w.windingUp(100.0f, 900.0f, 500.0f, true);
  float x = 0.0f, y = 0.0f;  // the goal: where it stands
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
  w.windingUp(100.0f, 1800.0f, 1150.0f, false);
  w.me().castSlot = 2;
  w.me().castTotalMs = 1000.0f;
  w.me().castMs = 900.0f;  // 100 ms left: finish, then walk
  float x = 0.0f, y = 0.0f;  // the goal: where it stands
  assert(!w.brain.dodge(w.me(), w.enemies, x, y));
  assert(w.brain.dodging(ME));  // but start nothing new
  w.me().castMs = 0.0f;         // a whole second left: walk now (it cancels)
  assert(w.brain.dodge(w.me(), w.enemies, x, y));
  std::cout << "  ok: a cast is finished only when there is time\n";
}

// MILES' open terminal roots him (speed 0): it closes on one key, so it is
// not a reason to stand in it.
void testTypingIsNoReasonToStay() {
  World w;
  w.windingUp(100.0f, 1300.0f, 1000.0f, false);
  w.me().characterId = Arena::CharacterId::Miles;
  w.me().kitMode = Arena::MilesMode::TypingBit;
  w.me().speedMult = 0.0f;
  float x = 0.0f, y = 0.0f;
  assert(w.brain.dodge(w.me(), w.enemies, x, y));
  std::cout << "  ok: typing is no reason to stand in it\n";
}

void testNothingToDodge() {
  World w;
  w.windingUp(100.0f, 1800.0f, 1200.0f, false);
  w.enemies[FOE].tell.x += 600.0f;  // it lands somewhere else
  float x = 0.0f, y = 0.0f;  // the goal: where it stands
  assert(!w.brain.dodge(w.me(), w.enemies, x, y));
  assert(!w.brain.dodging(ME));
  std::cout << "  ok: nothing to step out of\n";
}

}  // namespace

// A boss's extra telegraphs (the Iron Juggernaut's Rivet Spray cones and
// Oil Slick line live in Enemy::boss.tells, not in `tell`) are dodged too.
void testBossTellsAreDodged() {
  World w;
  Enemy e;
  e.id = FOE;
  e.mob = Arena::InstanceMob::IronJuggernaut;
  e.x = w.me().x - 300.0f;
  e.y = w.me().y;
  e.health = e.maxHealth = 20000.0f;
  e.state = EnemyState::Chase;
  Enemy::Boss::Tell t;
  t.kind = 2;  // Oil Slick: a narrow line from the boss through the hero
  t.totalMs = 1600.0f;
  t.windupMs = 1200.0f;
  t.shape.active = true;
  t.shape.cone = true;
  t.shape.x = e.x;
  t.shape.y = e.y;
  t.shape.dirX = 1.0f;
  t.shape.dirY = 0.0f;
  t.shape.radius = 1200.0f;
  t.shape.halfAngleDeg = 7.0f;
  e.boss.tells.push_back(t);
  w.enemies[FOE] = e;
  float x = 0.0f, y = 0.0f;
  assert(w.brain.dodge(w.me(), w.enemies, x, y));
  assert(std::fabs(y - w.me().y) > 30.0f);  // stepped off the line
  // Too fresh to have reacted to: not yet.
  w.enemies[FOE].boss.tells[0].windupMs = 1500.0f;
  World w2;
  w2.enemies[FOE] = w.enemies[FOE];
  x = y = 0.0f;
  assert(!w2.brain.dodge(w2.me(), w2.enemies, x, y));
  std::cout << "  ok: a boss's extra telegraphs are dodged, after a reaction\n";
}

// The crew judges a telegraph exactly as the server's hit test does: at every
// spot on a grid round it, "I must step out" and "it would hit me" agree.
void testAgreesWithTheServer() {
  std::vector<EnemySpawn> none;
  EnemySystem foes{none};
  EffectManager effects;
  int inside = 0, outside = 0;
  for (int shape = 0; shape < 3; shape++) {  // a circle, a cone right, one up
    World w;
    Player& me = w.me();
    AbilitySystem combat(w.players, &foes, &effects, nullptr, 4000.0f, 4000.0f,
                         [](const GameEventPacket&) {});
    for (float x = -170.0f; x <= 170.0f; x += 17.0f) {
      for (float y = -170.0f; y <= 170.0f; y += 17.0f) {
        me.x = me.y = 0.0f;
        Enemy& e = w.windingUp(120.0f, 3000.0f, 2400.0f, false);
        e.tell.cone = shape > 0;
        e.tell.dirX = shape == 1 ? 1.0f : 0.0f;
        e.tell.dirY = shape == 1 ? 0.0f : -1.0f;
        e.tell.halfAngleDeg = 30.0f;
        me.x = x;
        me.y = y;
        bool hit = false;
        auto on = [&](Player&) { hit = true; };
        if (e.tell.cone) {
          combat.playersInCone(0.0f, 0.0f, e.tell.dirX, e.tell.dirY, 120.0f,
                               30.0f, on);
        } else {
          combat.playersInCircle(0.0f, 0.0f, 120.0f, on);
        }
        float gx = x, gy = y;
        w.brain.dodge(me, w.enemies, gx, gy);
        assert(w.brain.dodging(ME) == hit);
        (hit ? inside : outside)++;
      }
    }
  }
  assert(inside > 100 && outside > 100);
  std::cout << "  ok: the crew and the server agree on " << inside
            << " spots inside and " << outside << " outside\n";
}

int main() {
  Logger::init();
  std::cout << "Crew dodge\n";
  testStepsOutOfAMechanic();
  testWaitsAReaction();
  testBasicSwingsAndHopelessOnesAreTaken();
  testFinishesACastWhenThereIsTime();
  testTypingIsNoReasonToStay();
  testNothingToDodge();
  testBossTellsAreDodged();
  testAgreesWithTheServer();
  std::cout << "All crew dodge tests passed\n";
  return 0;
}
