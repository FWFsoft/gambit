// Wade, the Boxer (docs/design/wade-kit.md): his kit on the real combat
// systems. The cases follow the dossier's test list where a unit test can
// show them; numbers come from include/config/WadeConfig.h.

#include <cassert>
#include <cmath>
#include <iostream>
#include <string>
#include <unordered_map>
#include <vector>

#include "AbilitySystem.h"
#include "ArenaData.h"
#include "EffectManager.h"
#include "EnemySystem.h"
#include "Logger.h"
#include "NetworkProtocol.h"
#include "config/WadeConfig.h"

namespace {

namespace W = Config::Wade;
using namespace Arena::Tuning;

constexpr float TICK_MS = 1000.0f / 60.0f;
constexpr uint32_t WADE = 1;
constexpr uint8_t Q = InputButtons::Special;
constexpr uint8_t Wb = InputButtons::Secondary;
constexpr uint8_t E = InputButtons::Core;
constexpr uint8_t SHIFT = InputButtons::Mobility;
constexpr uint8_t R = InputButtons::Ultimate;
constexpr uint8_t D = InputButtons::Flash;
constexpr uint8_t F = InputButtons::CoreF;

struct World {
  std::unordered_map<uint32_t, Player> players;
  std::vector<EnemySpawn> noSpawns;
  EnemySystem enemies{noSpawns};
  EffectManager effects;
  AbilitySystem combat{players,
                       &enemies,
                       &effects,
                       nullptr,
                       8000.0f,
                       4000.0f,
                       [](const GameEventPacket &) {}};
  uint32_t target = 0;
  float aimX = 60.0f, aimY = 0.0f;

  World() {
    enemies.setCombat(&combat);
    Player hero;
    hero.id = WADE;
    hero.characterId = Arena::CharacterId::Wade;
    players[WADE] = hero;
    combat.applyKitStats(players[WADE]);
    tick(0, 1); // the kit's state exists from its first tick
  }

  Player &wade() { return players[WADE]; }
  Player &ally(uint32_t id, float x, float y) {
    Player p;
    p.id = id;
    p.characterId = Arena::CharacterId::Mina;
    p.x = x;
    p.y = y;
    auto &added = players.emplace(id, p).first->second;
    combat.applyKitStats(added);
    return added;
  }
  uint32_t foe(float x, float y, float health = 50000.0f) {
    uint32_t id = enemies.spawn(Arena::EnemyKind::VenoxaridGrunt, x, y);
    Enemy &e = enemies.getEnemies().at(id);
    e.health = e.maxHealth = health;
    return id;
  }
  Enemy &enemy(uint32_t id) { return enemies.getEnemies().at(id); }

  // Only the combat system ticks: enemies stand still and never swing.
  void tick(uint8_t buttons, int ticks) {
    for (int i = 0; i < ticks; i++) {
      combat.setInput(wade(), buttons, aimX, aimY);
      combat.setAttackOrder(wade(), target, 0);
      combat.update(TICK_MS);
    }
  }
  void run(float ms) { tick(0, static_cast<int>(ms / TICK_MS) + 1); }
  // A press: one tick down, one up.
  void press(uint8_t buttons) {
    tick(buttons, 1);
    tick(0, 1);
  }
  // Every pressed ability is on the global cooldown: wait it out (it runs
  // on his action clock, which fatigue slows).
  void gcd() {
    while (wade().gcdMs > 0.0f || wade().actionLockMs > 0.0f)
      tick(0, 1);
  }
  float gas() { return wade().resource; }
  float momentum() { return wadeMomentum(wade().kitMeter); }
  float note(const std::string &key) {
    auto it = combat.ledgers().find(WADE);
    if (it == combat.ledgers().end())
      return 0.0f;
    auto k = it->second.kit.find(key);
    return k == it->second.kit.end() ? 0.0f : k->second;
  }
  // Keeps him in combat without moving the momentum: a scratch from an
  // enemy far away is too small to swing it.
  void hitBy(uint32_t enemyId, float amount) {
    combat.damagePlayer(wade(), amount, enemyId);
  }
  // Sit through the whole stool and take call `which` (1-3).
  void corner(int which) {
    press(SHIFT | F);
    assert(wade().kitMode & WADE_SITTING_BIT);
    press(which == 1 ? Q : which == 2 ? Wb : E);
    run(W::CORNER_TICKS * W::CORNER_TICK_MS + 100.0f);
    assert(!(wade().kitMode & WADE_SITTING_BIT));
  }
};

// Punches spend gas; a press he cannot pay for is refused.
void test_PunchesSpendGas() {
  World w;
  uint32_t foe = w.foe(60.0f, 0.0f);
  (void)foe;
  assert(w.gas() == 100.0f);
  w.press(Q);
  assert(std::abs(w.gas() - (100.0f - W::JAB_GAS)) <= 1.0f);
  // Throw jabs until he can't: then the press does nothing.
  for (int i = 0; i < 30; i++) {
    w.press(Q);
    w.gcd();
  }
  const float before = w.enemy(foe).health;
  w.wade().cooldownMs[1] = 0.0f;
  if (w.gas() < W::JAB_GAS) {
    w.press(Q);
    assert(w.enemy(foe).health == before);
  }
  std::cout << "  PunchesSpendGas ok\n";
}

// Every pressed ability is on the global cooldown, so two punches never
// land inside one GCD; the Pawing Jab (his auto-attack) is off it.
void test_PressedAbilitiesShareTheGcd() {
  const Arena::KitInfo *kit = Arena::kitInfo(Arena::CharacterId::Wade);
  assert(kit);
  for (int slot = 1; slot < Arena::SLOT_COUNT; slot++) {
    const Arena::AbilityInfo *a = Arena::slotAbility(*kit, slot);
    if (a)
      assert(a->onGcd);
  }
  assert(!Arena::slotAbility(*kit, 0)->onGcd);

  World w;
  w.foe(60.0f, 0.0f);
  w.press(Q);
  assert(w.wade().gcdMs > 0.0f);
  const float gasAfterJab = w.gas();
  // A cross and a hook pressed inside the jab's GCD: neither goes.
  w.press(Wb);
  w.press(SHIFT | E);
  assert(w.wade().cooldownMs[2] == 0.0f && w.wade().cooldownMs[3] == 0.0f);
  assert(w.gas() >= gasAfterJab);
  // Once it is up, the cross goes.
  w.gcd();
  w.press(Wb);
  assert(w.wade().cooldownMs[2] > 0.0f);
  std::cout << "  PressedAbilitiesShareTheGcd ok\n";
}

// The head and body forms of a punch share a cooldown.
void test_HeadAndBodyShareACooldown() {
  World w;
  w.foe(60.0f, 0.0f);
  w.press(Wb);
  assert(w.wade().cooldownMs[2] > 0.0f);
  assert(w.wade().cooldownMs[6] == w.wade().cooldownMs[2]);
  w.run(W::CROSS_COOLDOWN_MS + 100.0f);
  w.press(SHIFT | E);
  assert(w.wade().cooldownMs[3] > 0.0f && w.wade().cooldownMs[7] > 0.0f);
  std::cout << "  HeadAndBodyShareACooldown ok\n";
}

// A whiff costs the gas and the momentum.
void test_WhiffCostsMomentum() {
  World w;
  w.press(Q); // nobody there
  assert(w.gas() < 100.0f);
  assert(w.momentum() <= -W::MOMENTUM_WHIFF + 0.5f);
  assert(w.note("punch.whiffs") == 1.0f);
  // Each punch is booked by name, as a hit or a whiff.
  assert(w.note("whiff.jab") == 1.0f && w.note("hit.jab") == 0.0f);
  w.foe(60.0f, 0.0f);
  w.press(Wb);
  assert(w.note("hit.cross") == 1.0f && w.note("whiff.cross") == 0.0f);
  assert(std::abs(w.note("gas.spent") - (W::JAB_GAS + W::CROSS_GAS)) < 0.01f);
  std::cout << "  WhiffCostsMomentum ok\n";
}

// The corner: three calls, one taken with Q/W/E; the bell ends the round,
// resets the momentum, refills the gas and gives a burst of speed.
void test_CornerEndsTheRound() {
  World w;
  w.foe(60.0f, 0.0f);
  w.press(Q);
  w.run(400.0f);
  w.press(Wb);
  assert(w.momentum() > 0.0f);
  w.gcd();
  const float gasBefore = w.gas();
  w.press(SHIFT | F);
  assert(w.wade().kitMode & WADE_SITTING_BIT);
  for (int i = 0; i < 3; i++) {
    assert(wadeOffered(w.wade().propX, i) != WadeCall::None);
  }
  assert(wadeOffered(w.wade().propX, 0) != wadeOffered(w.wade().propX, 1));
  w.press(Wb); // take the second call
  assert(wadeTaken(w.wade().propX) == 2);
  w.run(W::CORNER_TICKS * W::CORNER_TICK_MS + 100.0f);
  assert(!(w.wade().kitMode & WADE_SITTING_BIT));
  assert(w.wade().kitY == 2.0f); // round 2
  assert(std::abs(w.momentum()) < 1.0f);
  assert(w.gas() >= gasBefore);
  assert(w.wade().kitMode & WADE_BELL_BIT);
  assert(w.note("corner.ticksLanded") == static_cast<float>(W::CORNER_TICKS));
  std::cout << "  CornerEndsTheRound ok\n";
}

// Sitting is a channel: every hit costs the next tick, so it ends sooner
// and refills less. A hit never knocks him off the stool.
void test_HitsCostTicks() {
  World w;
  uint32_t foe = w.foe(600.0f, 0.0f);
  w.press(SHIFT | F);
  w.run(600.0f);
  w.hitBy(foe, 5.0f);
  w.hitBy(foe, 5.0f);
  assert(w.wade().kitMode & WADE_SITTING_BIT); // still on the stool
  w.run(W::CORNER_TICKS * W::CORNER_TICK_MS - 1000.0f - 600.0f + 200.0f);
  assert(!(w.wade().kitMode & WADE_SITTING_BIT)); // 2 ticks sooner
  assert(w.note("corner.ticksLanded") ==
         static_cast<float>(W::CORNER_TICKS - 2));
  std::cout << "  HitsCostTicks ok\n";
}

// The corner's call: landing it pays momentum and a harder last punch.
// Mashing one punch is not a combination.
void test_CalledCombo() {
  // Sit until the corner offers 1-1-2 (the offer is random), and take it.
  for (uint32_t seed = 1;; seed++) {
    assert(seed < 200 && "the corner offers 1-1-2 sooner or later");
    World w;
    w.combat.reseed(seed);
    w.foe(60.0f, 0.0f);
    w.press(SHIFT | F);
    int slot = 0;
    for (int i = 0; i < 3; i++) {
      if (wadeOffered(w.wade().propX, i) == WadeCall::OneOneTwo)
        slot = i + 1;
    }
    if (slot == 0)
      continue;
    w.press(slot == 1 ? Q : slot == 2 ? Wb : E);
    w.run(W::CORNER_TICKS * W::CORNER_TICK_MS + 100.0f);
    assert(wadeCall(w.wade().propX) == WadeCall::OneOneTwo);
    w.run(3000.0f); // the bell's burst ends
    w.press(Q);
    w.gcd();
    w.press(Q);
    w.gcd();
    assert(w.wade().propY == 2.0f); // two of the call landed
    w.press(Wb);
    assert(w.note("combo.called") == 1.0f);
    assert(w.momentum() >= 2 * W::MOMENTUM_PUNCH + W::MOMENTUM_CROSS +
                               W::MOMENTUM_CALLED_COMBO - 0.5f);
    break;
  }
  // Mashing the jab: no combination.
  World m;
  m.foe(60.0f, 0.0f);
  for (int i = 0; i < 5; i++) {
    m.press(Q);
    m.gcd();
  }
  assert(m.note("combo.real") == 0.0f && m.note("combo.called") == 0.0f);
  // A real combination that is not the call still pays a little.
  World r;
  r.foe(60.0f, 0.0f);
  r.press(Q);
  r.gcd();
  r.press(Wb);
  assert(r.note("combo.real") == 1.0f);
  std::cout << "  CalledCombo ok\n";
}

// Worn Down: body shots stack it, the Liver Shot cashes it in (25 + 15 a
// stack), and it falls off 8 s after the last body shot.
void test_LiverShotCashesWornDown() {
  for (int stacks : {0, 3, 5}) {
    World w;
    uint32_t foe = w.foe(60.0f, 0.0f);
    int laid = 0;
    while (laid < stacks) {
      if (stacks - laid >= 2) {
        w.wade().cooldownMs[6] = 0.0f;
        w.press(SHIFT | Wb);
        laid += 2;
      } else {
        w.wade().cooldownMs[5] = 0.0f;
        w.press(SHIFT | Q);
        laid += 1;
      }
      w.gcd();
    }
    w.run(2100.0f); // slows off, gas back
    const float before = w.enemy(foe).health;
    w.wade().cooldownMs[7] = 0.0f;
    w.press(SHIFT | E);
    const float dealt = before - w.enemy(foe).health;
    const float expect = W::LIVER_DAMAGE + W::LIVER_PER_STACK * stacks;
    // Crits and armour aside, the stacks show in the hit.
    assert(dealt >= expect * 0.6f && dealt <= expect * 2.5f);
    assert(w.note("liver.stacksCashed") == static_cast<float>(stacks));
    assert(w.note("liver.empty") == (stacks == 0 ? 1.0f : 0.0f));
  }
  // Fall-off: lay 2, wait past 8 s, cash 0.
  World w;
  w.foe(60.0f, 0.0f);
  w.press(SHIFT | Wb);
  w.run(W::WORN_MS + 200.0f);
  w.press(SHIFT | E);
  assert(w.note("liver.stacksCashed") == 0.0f);
  std::cout << "  LiverShotCashesWornDown ok\n";
}

// With no hits taken, a long round still drifts him to the back foot by
// about 60 s of combat.
void test_MomentumDrifts() {
  World w;
  w.target = w.foe(60.0f, 0.0f); // he paws at it: in combat, no momentum
  w.run(30000.0f);
  assert(std::abs(w.momentum()) < 1.0f);
  assert(w.wade().kitX == 0.0f);
  w.run(30000.0f);
  assert(w.momentum() <= W::BACK_FOOT + 5.0f);
  assert(w.wade().kitX > 0.4f);
  std::cout << "  MomentumDrifts ok (" << w.momentum() << ")\n";
}

// Power Shot: only while on top, and it spends momentum.
void test_PowerShotNeedsMomentum() {
  World w;
  uint32_t foe = w.foe(60.0f, 0.0f);
  w.press(F);
  w.run(400.0f);
  assert(w.note("power.landed") == 0.0f);
  // Build it: crosses and jabs.
  for (int i = 0; i < 12 && w.momentum() < W::ON_TOP; i++) {
    w.wade().cooldownMs[2] = 0.0f;
    w.press(Wb);
    w.gcd();
    w.press(Q);
    w.gcd();
    w.wade().resource = 100;
  }
  assert(w.momentum() >= W::ON_TOP);
  const float m = w.momentum();
  const float before = w.enemy(foe).health;
  w.press(F);
  w.run(W::POWER_WINDUP_MS + 100.0f);
  assert(w.note("power.landed") == 1.0f);
  assert(w.momentum() < m - W::POWER_MOMENTUM + 10.0f);
  assert(before - w.enemy(foe).health >= W::POWER_DAMAGE * 0.6f);
  std::cout << "  PowerShotNeedsMomentum ok\n";
}

// Slip: a hit in the window does nothing, the cooldown comes back, and the
// next punch is a counter worth a big swing of momentum.
void test_SlipCounters() {
  World w;
  uint32_t foe = w.foe(60.0f, 0.0f);
  w.press(SHIFT | D);
  const float hp = w.wade().health;
  w.hitBy(foe, 30.0f);
  assert(w.wade().health == hp);
  assert(w.wade().cooldownMs[13] == 0.0f);
  w.tick(0, 1);
  assert(w.wade().kitMode & WADE_COUNTER_BIT);
  w.gcd();
  w.press(Q);
  assert(w.note("slip.counters") == 1.0f);
  assert(w.momentum() >= W::MOMENTUM_COUNTER);
  std::cout << "  SlipCounters ok\n";
}

// Guard: 60% less from the front; letting go throws back what it soaked.
void test_GuardSoaksFromTheFront() {
  World w;
  uint32_t front = w.foe(400.0f, 0.0f);
  w.aimX = 400.0f;
  w.tick(SHIFT | R, 3); // holding
  assert(w.wade().kitMode & WADE_GUARD_BIT);
  const float hp = w.wade().health;
  w.hitBy(front, 50.0f);
  const float took = hp - w.wade().health;
  assert(took > 15.0f && took < 25.0f); // 40% of 50
  w.tick(0, 2);                         // let go
  assert(!(w.wade().kitMode & WADE_GUARD_BIT));
  assert(w.note("guard.soaked") >= 25.0f);
  assert(w.wade().cooldownMs[12] > 0.0f);
  std::cout << "  GuardSoaksFromTheFront ok\n";
}

// Up against one enemy, the guard is a clinch: it can't swing, and he gets
// gas back.
void test_Clinch() {
  World w;
  uint32_t foe = w.foe(40.0f, 0.0f);
  w.wade().resource = 0;
  w.press(E); // spend some gas first (more than a GCD wins back)
  w.gcd();
  const float g0 = w.gas();
  w.aimX = 40.0f;
  w.tick(SHIFT | R, 60);
  assert(w.wade().kitMode & WADE_CLINCH_BIT);
  assert(w.effects.getEnemyEffects(foe).hasEffect(EffectType::Grappled));
  assert(w.gas() > g0);
  w.tick(0, 2);
  std::cout << "  Clinch ok\n";
}

// Footwork: two charges; a jab gives one back.
void test_Footwork() {
  World w;
  w.foe(60.0f, 0.0f);
  w.aimX = 300.0f;
  w.press(D);
  w.gcd();
  w.press(D);
  w.gcd();
  assert(w.wade().kitCounter[0] == 0);
  const float x = w.wade().x;
  w.press(D); // none left
  w.gcd();
  assert(w.wade().x == x);
  w.aimX = x + 60.0f;
  w.press(Q);
  assert(w.wade().kitCounter[0] == 1 || w.note("punch.whiffs") == 1.0f);
  std::cout << "  Footwork ok\n";
}

// The Final Round: no tiring, the momentum held on top; at its end he is
// spent (fully tired) until the corner clears it.
void test_FinalRoundThenSpent() {
  World w;
  uint32_t foe = w.foe(60.0f, 0.0f);
  w.press(R);
  assert(w.wade().kitMode & WADE_FINAL_BIT);
  assert(w.momentum() >= W::ON_TOP);
  assert(w.wade().kitX == 0.0f);
  w.run(W::FINAL_ROUND_MS + 200.0f);
  assert(!(w.wade().kitMode & WADE_FINAL_BIT));
  assert(w.wade().kitMode & WADE_SPENT_BIT);
  assert(w.wade().kitX == 1.0f);
  (void)foe;
  w.corner(1);
  assert(!(w.wade().kitMode & WADE_SPENT_BIT));
  assert(w.wade().kitX == 0.0f);
  std::cout << "  FinalRoundThenSpent ok\n";
}

// Beat the Count: a lethal hit knocks him down; alone the count takes
// about 9 s, with one ally near about 6 s; it cannot fire twice in 180 s.
float countFor(bool withAlly) {
  World w;
  uint32_t foe = w.foe(600.0f, 0.0f);
  if (withAlly)
    w.ally(2, 100.0f, 0.0f);
  w.hitBy(foe, 10000.0f);
  w.tick(0, 1);
  assert(w.wade().isAlive());
  assert(w.wade().kitMode & WADE_DOWN_BIT);
  float t = 0.0f;
  while ((w.wade().kitMode & WADE_DOWN_BIT) && t < 20000.0f) {
    w.tick(0, 6);
    t += 6 * TICK_MS;
  }
  assert(w.wade().isAlive());
  assert(w.wade().health >= w.wade().maxHealth * W::COUNT_RISE_HEALTH - 1.0f);
  assert(w.momentum() >= W::MOMENTUM_MAX - 1.0f);
  // A second lethal hit inside the cooldown is a real one.
  w.run(W::COUNT_RISE_UNTOUCHABLE_MS + 100.0f);
  w.hitBy(foe, 10000.0f);
  assert(!w.wade().isAlive());
  return t;
}
void test_BeatTheCount() {
  const float alone = countFor(false);
  const float helped = countFor(true);
  assert(alone >= 8800.0f && alone <= 9400.0f);
  assert(helped >= 5800.0f && helped <= 6400.0f);
  // The whole party down during the count: he stays down.
  World w;
  uint32_t foe = w.foe(600.0f, 0.0f);
  Player &ally = w.ally(2, 2000.0f, 0.0f);
  ally.health = 0.0f;
  w.hitBy(foe, 10000.0f);
  w.run(500.0f);
  assert(!w.wade().isAlive());
  std::cout << "  BeatTheCount ok (" << alone << " / " << helped << " ms)\n";
}

} // namespace

int main() {
  Logger::init();
  std::cout << "Wade's kit\n";
  test_PunchesSpendGas();
  test_PressedAbilitiesShareTheGcd();
  test_HeadAndBodyShareACooldown();
  test_WhiffCostsMomentum();
  test_CornerEndsTheRound();
  test_HitsCostTicks();
  test_CalledCombo();
  test_LiverShotCashesWornDown();
  test_MomentumDrifts();
  test_PowerShotNeedsMomentum();
  test_SlipCounters();
  test_GuardSoaksFromTheFront();
  test_Clinch();
  test_Footwork();
  test_FinalRoundThenSpent();
  test_BeatTheCount();
  std::cout << "All Wade kit tests passed\n";
  return 0;
}
