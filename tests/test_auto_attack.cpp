// Auto-attacks (issue #88, C1) on the real combat systems, and the click
// orders (C2) that steer into them. League of Legends is the baseline: an
// attack locks onto a target and repeats until cancelled; before its release
// point it can be cancelled without spending it; classic controls may move
// right after the release, modern controls stay planted until it ends.

#include <cassert>
#include <cmath>
#include <iostream>
#include <unordered_map>
#include <vector>

#include "AbilitySystem.h"
#include "ArenaData.h"
#include "ClickOrders.h"
#include "EffectManager.h"
#include "EnemySystem.h"
#include "Logger.h"

namespace {

constexpr float TICK_MS = 1000.0f / 60.0f;
constexpr uint32_t HERO_ID = 1;

struct World {
  std::unordered_map<uint32_t, Player> players;
  std::vector<EnemySpawn> noSpawns;
  EnemySystem enemies{noSpawns};
  EffectManager effects;
  std::vector<GameEventPacket> events;
  AbilitySystem combat{
      players,
      &enemies,
      &effects,
      nullptr,
      8000.0f,
      4000.0f,
      [this](const GameEventPacket &p) { events.push_back(p); }};
  uint32_t target = 0;
  uint8_t controlFlags = 0;

  explicit World(uint32_t characterId) {
    enemies.setCombat(&combat);
    Player hero;
    hero.id = HERO_ID;
    hero.characterId = characterId;
    hero.x = 0.0f;
    hero.y = 0.0f;
    players[HERO_ID] = hero;
    combat.applyKitStats(players[HERO_ID]);
  }

  Player &hero() { return players[HERO_ID]; }

  uint32_t foe(float x, float y) {
    uint32_t id = enemies.spawn(Arena::EnemyKind::VenoxaridGrunt, x, y);
    Enemy &e = enemies.getEnemies().at(id);
    e.health = e.maxHealth = 5000.0f;
    return id;
  }
  Enemy &enemy(uint32_t id) { return enemies.getEnemies().at(id); }
  float lost(uint32_t id) { return 5000.0f - enemy(id).health; }

  // Only the combat system ticks: enemies stand where they were put. The
  // cursor sits off to the side, so a swing aimed anywhere but at the
  // target would show.
  void run(float ms) {
    for (float t = 0.0f; t < ms; t += TICK_MS) {
      combat.setInput(hero(), 0, 0.0f, -300.0f);
      combat.setAttackOrder(hero(), target, controlFlags);
      combat.update(TICK_MS);
    }
  }

  int count(GameEventKind kind, int slot = -1) const {
    int n = 0;
    for (const GameEventPacket &p : events) {
      if (p.kind == kind && p.sourceId == HERO_ID &&
          (slot < 0 || p.param == slot)) {
        n++;
      }
    }
    return n;
  }
  int swings() const { return count(GameEventKind::AbilityCast, 0); }
};

// Wade's punch lands at once: it swings as soon as he names a target in
// range, aims at the target (not the cursor), repeats on its cooldown and
// stops when the target is cleared.
void test_InstantAttack_RepeatsUntilCleared() {
  World w(Arena::CharacterId::Wade);
  uint32_t foe = w.foe(60.0f, 0.0f);
  w.run(100.0f);
  assert(w.swings() == 0); // nothing named, nothing thrown

  w.target = foe;
  w.run(TICK_MS);
  assert(w.swings() == 1);
  assert(w.lost(foe) > 0.0f);
  const GameEventPacket *cast = nullptr;
  for (const GameEventPacket &p : w.events) {
    if (p.kind == GameEventKind::AbilityCast)
      cast = &p;
  }
  assert(cast && cast->x2 > 50.0f && std::abs(cast->y2) < 1.0f);
  // The cursor is given back to the other abilities.
  assert(w.hero().aimY == -300.0f);

  w.run(3000.0f);
  int streak = w.swings();
  assert(streak >= 4); // it repeats without another press

  w.target = 0;
  w.run(2000.0f);
  assert(w.swings() == streak);
  assert(w.count(GameEventKind::AttackCancelled) == 0);
}

// Out of reach, nothing is thrown; the server allows a little slack beyond
// the range for a client that saw the target late.
void test_RangeIsChecked_WithSlack() {
  World w(Arena::CharacterId::Wade);
  const float range = Arena::attackRange(Arena::CharacterId::Wade);
  const float radius = 12.0f; // VenoxaridGrunt
  uint32_t far =
      w.foe(range + radius + Arena::Tuning::ATTACK_RANGE_SLACK + 20.0f, 0.0f);
  w.target = far;
  w.run(500.0f);
  assert(w.swings() == 0);

  World near(Arena::CharacterId::Wade);
  uint32_t edge =
      near.foe(range + radius + Arena::Tuning::ATTACK_RANGE_SLACK - 5.0f, 0.0f);
  near.target = edge;
  near.run(TICK_MS);
  assert(near.swings() == 1);
}

// Nolan's sweep lands on frame 2 of its clip: a wind-up. Clearing the
// target before then cancels it: no hit, no hop, the attack is not spent,
// and clients are told.
void test_WindUp_CancelBeforeReleaseRefunds() {
  World w(Arena::CharacterId::Nolan);
  uint32_t foe = w.foe(70.0f, 0.0f);
  w.target = foe;
  w.run(TICK_MS);
  assert(w.swings() == 1);
  assert(w.hero().swingReleaseMs > 0.0f);
  assert(w.hero().cooldownMs[0] > 0.0f);
  assert(w.lost(foe) == 0.0f);

  w.target = 0; // a move order elsewhere
  w.run(TICK_MS);
  assert(w.count(GameEventKind::AttackCancelled) == 1);
  assert(w.hero().swingReleaseMs == 0.0f);
  assert(w.hero().cooldownMs[0] == 0.0f);
  w.run(600.0f);
  assert(w.lost(foe) == 0.0f);         // the kick never landed
  assert(std::abs(w.hero().x) < 1.0f); // and he never hopped

  // Not spent: naming it again swings at once.
  w.target = foe;
  w.run(TICK_MS);
  assert(w.swings() == 2);
}

// After the release the hit has landed; changing the target then is free
// (that is the animation cancel) and the hit stays.
void test_WindUp_AfterReleaseTheHitStands() {
  World w(Arena::CharacterId::Nolan);
  uint32_t foe = w.foe(70.0f, 0.0f);
  w.target = foe;
  w.run(150.0f); // past the 83 ms release
  assert(w.lost(foe) > 0.0f);
  assert(w.hero().swingReleaseMs == 0.0f);
  w.target = 0;
  w.run(TICK_MS);
  assert(w.count(GameEventKind::AttackCancelled) == 0);
  assert(w.lost(foe) > 0.0f);
}

// cancelSwing is what a classic move order calls (ServerGameState): the
// same refund as clearing the target.
void test_CancelSwing_IsTheMoveOrder() {
  World w(Arena::CharacterId::Gravon);
  uint32_t foe = w.foe(90.0f, 0.0f);
  w.target = foe;
  w.run(TICK_MS);
  assert(w.swings() == 1 && w.hero().swingReleaseMs > 200.0f);
  assert(w.combat.cancelSwing(w.hero()));
  assert(!w.combat.cancelSwing(w.hero())); // nothing left to cancel
  assert(w.hero().cooldownMs[0] == 0.0f);
  assert(w.hero().kitTimer[3] == 0.0f); // not stuck crawling in the swing
  w.target = 0;
  w.run(800.0f);
  assert(w.lost(foe) == 0.0f);
}

// A stun before the release interrupts the swing the same way.
void test_StunBeforeReleaseCancels() {
  World w(Arena::CharacterId::Gravon);
  uint32_t foe = w.foe(90.0f, 0.0f);
  w.target = foe;
  w.run(TICK_MS);
  assert(w.hero().swingReleaseMs > 0.0f);
  w.combat.applyToPlayer(w.hero(), EffectType::Stunned, 1, 0, 300.0f);
  w.run(TICK_MS);
  assert(w.count(GameEventKind::AttackCancelled) == 1);
  w.target = 0;
  w.run(800.0f);
  assert(w.lost(foe) == 0.0f);
}

// Modern controls: planted from the start of the swing until its follow-
// through ends (speedMult 0, which client prediction uses too). Classic
// controls never are.
void test_ModernControls_RootUntilTheSwingEnds() {
  World modern(Arena::CharacterId::Nolan);
  modern.controlFlags = ControlFlags::Modern;
  modern.target = modern.foe(70.0f, 0.0f);
  modern.run(TICK_MS * 2);
  assert(modern.hero().speedMult == 0.0f);
  const float swingMs =
      2000.0f / 24.0f + Arena::Tuning::ATTACK_FOLLOW_THROUGH_MS;
  modern.target = 0; // modern swings are not cancelled by letting go
  modern.run(swingMs + 50.0f);
  assert(modern.hero().speedMult > 0.0f);

  World classic(Arena::CharacterId::Nolan);
  classic.target = classic.foe(70.0f, 0.0f);
  classic.run(TICK_MS * 2);
  assert(classic.hero().speedMult > 0.0f);
}

// Shots aim where a moving target will be when they get there.
void test_Shots_LeadAMovingTarget() {
  World w(Arena::CharacterId::Mina);
  uint32_t foe = w.foe(300.0f, 0.0f);
  w.enemy(foe).vx = 0.0f;
  w.enemy(foe).vy = 120.0f; // walking down the screen
  w.target = foe;
  w.run(TICK_MS);
  const GameEventPacket *cast = nullptr;
  for (const GameEventPacket &p : w.events) {
    if (p.kind == GameEventKind::AbilityCast)
      cast = &p;
  }
  assert(cast);
  // 300 px at 560 px/s is about half a second: ~64 px of lead.
  assert(cast->y2 > 40.0f && cast->y2 < 90.0f);
}

// Kade, El Presidente and Nyx keep their pressed LMB until issue #101.
void test_UnconvertedKitsKeepThePressedLmb() {
  assert(!Arena::hasAutoAttack(Arena::CharacterId::Kade));
  assert(!Arena::hasAutoAttack(Arena::CharacterId::Presidente));
  assert(!Arena::hasAutoAttack(Arena::CharacterId::Nyx));
  for (uint32_t id : {Arena::CharacterId::Suds, Arena::CharacterId::Gravon,
                      Arena::CharacterId::Isaac, Arena::CharacterId::Jeff,
                      Arena::CharacterId::Zephyr, Arena::CharacterId::Mina,
                      Arena::CharacterId::Volgore, Arena::CharacterId::Nolan,
                      Arena::CharacterId::Wade}) {
    assert(Arena::hasAutoAttack(id));
  }
}

// ---- click orders ---------------------------------------------------------

void test_Orders_MoveArrivesAndEnds() {
  Orders::Order order = Orders::moveTo(100.0f, 0.0f);
  std::vector<Orders::Foe> none;
  float x = 0.0f;
  for (int i = 0; i < 100 && order.kind != Orders::Kind::None; i++) {
    Orders::Steer s = Orders::step(order, x, 0.0f, 80.0f, none);
    assert(s.attackTargetId == 0);
    x += s.dirX * 4.0f;
  }
  assert(order.kind == Orders::Kind::None);
  assert(std::abs(x - 100.0f) <= Orders::ARRIVE_DISTANCE);
}

void test_Orders_AttackChasesThenStandsAndNamesTheTarget() {
  std::vector<Orders::Foe> foes = {{7, 200.0f, 0.0f, 12.0f}};
  Orders::Order order = Orders::attack(7);
  const float range = 80.0f;
  float x = 0.0f;
  // Out of range: walk at it without naming it (no swing mid-stride).
  Orders::Steer s = Orders::step(order, x, 0.0f, range, foes);
  assert(s.dirX > 0.99f && s.attackTargetId == 0);
  while (s.moving()) {
    x += s.dirX * 4.0f;
    s = Orders::step(order, x, 0.0f, range, foes);
  }
  // In range: stand and name it.
  assert(s.attackTargetId == 7);
  float gap = 200.0f - x - 12.0f;
  assert(gap <= range - Arena::Tuning::ATTACK_RANGE_MARGIN);
  // A small step back by the target does not break the streak...
  foes[0].x += Arena::Tuning::ATTACK_RANGE_MARGIN * 0.5f;
  s = Orders::step(order, x, 0.0f, range, foes);
  assert(!s.moving() && s.attackTargetId == 7);
  // ...leaving the range does.
  foes[0].x += Arena::Tuning::ATTACK_RANGE_MARGIN * 2.0f;
  s = Orders::step(order, x, 0.0f, range, foes);
  assert(s.moving() && s.attackTargetId == 0);
  // Dead or gone: the order ends.
  foes.clear();
  s = Orders::step(order, x, 0.0f, range, foes);
  assert(!s.moving() && order.kind == Orders::Kind::None);
}

void test_Orders_AttackMovePicksUpFoesOnTheWay() {
  const float range = 80.0f;
  std::vector<Orders::Foe> foes = {{3, 300.0f, 150.0f, 12.0f}};
  Orders::Order order = Orders::attackMoveTo(600.0f, 0.0f);
  float x = 0.0f;
  Orders::Steer s = Orders::step(order, x, 0.0f, range, foes);
  assert(s.dirX > 0.99f && order.targetId == 0); // nobody in reach yet
  int engagedAt = -1;
  for (int i = 0; i < 200; i++) {
    x += s.dirX * 4.0f;
    s = Orders::step(order, x, 0.0f, range, foes);
    if (order.targetId == 3) {
      engagedAt = i;
      break;
    }
  }
  assert(engagedAt >= 0);
  assert(s.dirY > 0.0f); // turned toward it
  // Killed: carry on to the destination.
  foes.clear();
  s = Orders::step(order, x, 0.0f, range, foes);
  assert(order.kind == Orders::Kind::AttackMove && order.targetId == 0);
  assert(s.dirX > 0.99f);
}

void test_Orders_StuckWalkIsDropped() {
  Orders::Order order = Orders::moveTo(500.0f, 0.0f);
  std::vector<Orders::Foe> none;
  int ticks = 0;
  while (order.kind != Orders::Kind::None && ticks < 200) {
    Orders::step(order, 0.0f, 0.0f, 80.0f, none); // a rock: no progress
    ticks++;
  }
  assert(order.kind == Orders::Kind::None);
  assert(ticks <= Orders::STALL_TICKS + 2);
}

void test_Orders_FoePicking() {
  std::vector<Orders::Foe> foes = {{1, 0.0f, 0.0f, 12.0f},
                                   {2, 100.0f, 0.0f, 30.0f}};
  assert(Orders::foeAt(foes, 5.0f, 5.0f) == 1);
  assert(Orders::foeAt(foes, 70.0f + 1.0f, 0.0f) == 2); // on the big one's edge
  assert(Orders::foeAt(foes, 50.0f, 200.0f) == 0);
  assert(Orders::nearestFoe(foes, 60.0f, 0.0f, 50.0f) == 2);
  assert(Orders::nearestFoe(foes, 500.0f, 0.0f, 50.0f) == 0);
}

// Tab: nearest first, then outward, wrapping; only within reach.
void test_Orders_TabCyclesByDistance() {
  std::vector<Orders::Foe> foes = {{1, 300.0f, 0.0f, 12.0f},
                                   {2, 100.0f, 0.0f, 12.0f},
                                   {3, 200.0f, 0.0f, 12.0f},
                                   {4, 5000.0f, 0.0f, 12.0f}};
  const float reach = 700.0f;
  uint32_t t = Orders::cycleFoe(foes, 0.0f, 0.0f, 0, reach);
  assert(t == 2);
  t = Orders::cycleFoe(foes, 0.0f, 0.0f, t, reach);
  assert(t == 3);
  t = Orders::cycleFoe(foes, 0.0f, 0.0f, t, reach);
  assert(t == 1);
  t = Orders::cycleFoe(foes, 0.0f, 0.0f, t, reach);
  assert(t == 2); // wrapped; 4 is out of reach
  std::vector<Orders::Foe> none;
  assert(Orders::cycleFoe(none, 0.0f, 0.0f, 2, reach) == 0);
}

// Through its own wind-up the hero stands and keeps the target named, even
// if it stepped out of reach; a fresh move order is never held.
void test_Orders_HoldThroughTheWindUp() {
  std::vector<Orders::Foe> foes = {{9, 300.0f, 0.0f, 12.0f}};
  Orders::Order order = Orders::attack(9);
  Orders::Steer s = Orders::step(order, 0.0f, 0.0f, 80.0f, foes);
  assert(s.moving() && s.attackTargetId == 0); // would chase
  Orders::holdForSwing(order, s);
  assert(!s.moving() && s.attackTargetId == 9);

  Orders::Order walk = Orders::moveTo(500.0f, 0.0f);
  s = Orders::step(walk, 0.0f, 0.0f, 80.0f, foes);
  Orders::holdForSwing(walk, s);
  assert(s.moving() && s.attackTargetId == 0);
}

// A wall from y = -200 to 200 at x = 100..140 between the hero and the
// goal: the path goes round its end, and every leg is walkable.
bool wallBlocked(float x, float y) {
  const float r = 20.0f;
  return x + r > 100.0f && x - r < 140.0f && y + r > -200.0f && y - r < 200.0f;
}

void test_Path_GoesAroundAWall() {
  Path::BlockedFn blocked = wallBlocked;
  std::vector<Path::Point> path = Path::find(0.0f, 0.0f, 300.0f, 0.0f, blocked);
  assert(!path.empty());
  assert(std::abs(path.back().x - 300.0f) < 1.0f &&
         std::abs(path.back().y) < 1.0f);
  float x = 0.0f, y = 0.0f;
  bool rounded = false;
  for (const Path::Point &p : path) {
    assert(Path::clearLine(x, y, p.x, p.y, blocked));
    if (std::abs(p.y) > 200.0f) rounded = true;
    x = p.x;
    y = p.y;
  }
  assert(rounded);
  // Pulled tight: a couple of corners, not a staircase of cells.
  assert(path.size() <= 4);

  // A clear line is a single leg straight to the goal.
  std::vector<Path::Point> straight =
      Path::find(0.0f, 300.0f, 300.0f, 300.0f, blocked);
  assert(straight.size() == 1);
}

// Clicking on something solid walks to the nearest open ground instead.
void test_Path_UnreachableGoalGetsAsCloseAsItCan() {
  Path::BlockedFn blocked = wallBlocked;
  std::vector<Path::Point> path = Path::find(0.0f, 0.0f, 120.0f, 0.0f, blocked);
  assert(!path.empty());
  assert(!blocked(path.back().x, path.back().y));
  assert(Orders::distance(path.back().x, path.back().y, 120.0f, 0.0f) < 70.0f);
}

// A move order with collision walks round the wall and arrives, through
// the same steering a player's click uses.
void test_Orders_MoveWalksAroundAWall() {
  Path::BlockedFn blocked = wallBlocked;
  Orders::Order order = Orders::moveTo(300.0f, 0.0f);
  std::vector<Orders::Foe> none;
  float x = 0.0f, y = 0.0f;
  int ticks = 0;
  while (order.kind != Orders::Kind::None && ticks < 2000) {
    Orders::Steer s = Orders::step(order, x, y, 80.0f, none, &blocked);
    float nx = x + s.dirX * 4.0f, ny = y + s.dirY * 4.0f;
    assert(!blocked(nx, ny));  // it never walks into the wall
    x = nx;
    y = ny;
    ticks++;
  }
  assert(Orders::distance(x, y, 300.0f, 0.0f) <= Orders::ARRIVE_DISTANCE + 4.0f);
}

// A click on the body counts, not just at the feet: the cursor's ground
// point is above the feet (the screen's up) when you click a chest.
void test_Orders_BodyPicking() {
  std::vector<Orders::Foe> foes = {{1, 0.0f, 0.0f, 12.0f}};
  assert(Orders::pickFoe(foes, 0.0f, 0.0f) == 1);     // feet
  assert(Orders::pickFoe(foes, 4.0f, -35.0f) == 1);   // chest
  assert(Orders::pickFoe(foes, 0.0f, -60.0f) == 1);   // head
  assert(Orders::pickFoe(foes, 30.0f, -20.0f) == 1);  // just beside: generous
  // Between outstretched arms, at the corner of its box: still it.
  assert(Orders::pickFoe(foes, 45.0f, -75.0f) == 1);
  assert(Orders::pickFoe(foes, 0.0f, -110.0f) == 0);  // well above it
  assert(Orders::pickFoe(foes, 90.0f, 0.0f) == 0);    // well beside it
  // Two side by side: the nearer body wins.
  foes.push_back({2, 40.0f, 0.0f, 12.0f});
  assert(Orders::pickFoe(foes, 34.0f, -25.0f) == 2);
}

// RMB on an enemy, it dies: you stop where you are.
void test_Orders_AttackEndsWhenTheTargetDies() {
  std::vector<Orders::Foe> foes = {{5, 400.0f, 0.0f, 12.0f}};
  Orders::Order order = Orders::attack(5);
  Orders::Steer s = Orders::step(order, 0.0f, 0.0f, 80.0f, foes);
  assert(s.moving());
  foes.clear();  // killed by someone else on the way
  s = Orders::step(order, 40.0f, 0.0f, 80.0f, foes);
  assert(!s.moving() && order.kind == Orders::Kind::None);
}

} // namespace

int main() {
  Logger::init();
  test_InstantAttack_RepeatsUntilCleared();
  test_RangeIsChecked_WithSlack();
  test_WindUp_CancelBeforeReleaseRefunds();
  test_WindUp_AfterReleaseTheHitStands();
  test_CancelSwing_IsTheMoveOrder();
  test_StunBeforeReleaseCancels();
  test_ModernControls_RootUntilTheSwingEnds();
  test_Shots_LeadAMovingTarget();
  test_UnconvertedKitsKeepThePressedLmb();
  test_Orders_MoveArrivesAndEnds();
  test_Orders_AttackChasesThenStandsAndNamesTheTarget();
  test_Orders_AttackMovePicksUpFoesOnTheWay();
  test_Orders_StuckWalkIsDropped();
  test_Orders_FoePicking();
  test_Orders_TabCyclesByDistance();
  test_Orders_HoldThroughTheWindUp();
  test_Path_GoesAroundAWall();
  test_Path_UnreachableGoalGetsAsCloseAsItCan();
  test_Orders_MoveWalksAroundAWall();
  test_Orders_BodyPicking();
  test_Orders_AttackEndsWhenTheTargetDies();
  std::cout << "Auto-attack tests passed" << std::endl;
  return 0;
}
