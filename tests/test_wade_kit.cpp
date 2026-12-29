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
                       [](const GameEventPacket&) {}};
  uint32_t target = 0;
  float aimX = 60.0f, aimY = 0.0f;

  World() {
    enemies.setCombat(&combat);
    Player hero;
    hero.id = WADE;
    hero.characterId = Arena::CharacterId::Wade;
    players[WADE] = hero;
    combat.applyKitStats(players[WADE]);
    tick(0, 1);  // the kit's state exists from its first tick
  }

  Player& wade() { return players[WADE]; }
  Player& ally(uint32_t id, float x, float y) {
    Player p;
    p.id = id;
    p.characterId = Arena::CharacterId::Mina;
    p.x = x;
    p.y = y;
    auto& added = players.emplace(id, p).first->second;
    combat.applyKitStats(added);
    return added;
  }
  uint32_t foe(float x, float y, float health = 50000.0f) {
    uint32_t id = enemies.spawn(Arena::EnemyKind::VenoxaridGrunt, x, y);
    Enemy& e = enemies.getEnemies().at(id);
    e.health = e.maxHealth = health;
    return id;
  }
  Enemy& enemy(uint32_t id) { return enemies.getEnemies().at(id); }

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
  void tap(uint8_t buttons) {
    tick(buttons, 1);
    tick(0, 1);
  }
  // A press, then the wind-up: a punch lands on its take's contact frame,
  // with him planted until then.
  void press(uint8_t buttons) {
    tap(buttons);
    const uint8_t resting = WADE_SITTING_BIT | WADE_DOWN_BIT;
    for (int i = 0;
         i < 90 && wade().kitAnchored && (wade().kitMode & resting) == 0; i++) {
      tick(0, 1);
    }
    tick(0, 1);  // the hit is dealt as the plant ends
  }
  // Every pressed ability is on the global cooldown: wait it out (it runs
  // on his action clock, which fatigue slows).
  void gcd() {
    while (wade().gcdMs > 0.0f || wade().actionLockMs > 0.0f) tick(0, 1);
  }
  float gas() { return wade().resource; }
  float momentum() { return wadeMomentum(wade().kitMeter); }
  float note(const std::string& key) {
    auto it = combat.ledgers().find(WADE);
    if (it == combat.ledgers().end()) return 0.0f;
    auto k = it->second.kit.find(key);
    return k == it->second.kit.end() ? 0.0f : k->second;
  }
  // Keeps him in combat without moving the momentum: a scratch from an
  // enemy far away is too small to swing it.
  void hitBy(uint32_t enemyId, float amount) {
    combat.damagePlayer(wade(), amount, enemyId);
  }
  // Sit until the corner offers `want` (the offer is random), take it and
  // sit the stool out. False if it never came.
  bool takeCall(WadeCall want) {
    for (int tries = 0; tries < 300; tries++) {
      wade().cooldownMs[14] = 0.0f;
      gcd();
      press(InputButtons::Mobility | InputButtons::CoreF);
      assert(wade().kitMode & WADE_SITTING_BIT);
      int slot = 0;
      for (int i = 0; i < 3; i++) {
        if (wadeOffered(wade().propX, i) == want) slot = i + 1;
      }
      if (slot != 0) press(slot == 1 ? Q : slot == 2 ? Wb : E);
      run(W::CORNER_TICKS * W::CORNER_TICK_MS + 100.0f);
      if (slot != 0) {
        assert(wadeCall(wade().propX) == want);
        run(W::BELL_MS + 100.0f);
        return true;
      }
    }
    return false;
  }
  int procs() { return wade().kitCounter[3]; }
  // Throw a punch (keys) with its cooldown waived, then wait out the GCD.
  void throwNow(uint8_t keys, int slot) {
    wade().cooldownMs[slot] = 0.0f;
    wade().resource = 100;
    press(keys);
    gcd();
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
  w.tap(Q);  // paid on the press, before the fist lands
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
  const Arena::KitInfo* kit = Arena::kitInfo(Arena::CharacterId::Wade);
  assert(kit);
  for (int slot = 1; slot < Arena::SLOT_COUNT; slot++) {
    const Arena::AbilityInfo* a = Arena::slotAbility(*kit, slot);
    if (a) assert(a->onGcd);
  }
  assert(!Arena::slotAbility(*kit, 0)->onGcd);

  World w;
  w.foe(60.0f, 0.0f);
  w.tap(Q);
  assert(w.wade().gcdMs > W::PRESS_BUFFER_MS);
  const float gasAfterJab = w.gas();
  // A cross pressed long before the jab lands does nothing at all.
  w.tap(Wb);
  assert(w.wade().queuedSlot < 0);
  // A liver shot pressed within the buffer of the hit is kept: it goes the
  // tick the jab lands (test_EarlyPressesAreKept).
  while (w.wade().gcdMs > W::PRESS_BUFFER_MS - 50.0f) w.tick(0, 1);
  w.tap(SHIFT | E);
  assert(w.wade().cooldownMs[3] == 0.0f);
  assert(w.gas() >= gasAfterJab);
  for (int i = 0; i < 240 && w.wade().cooldownMs[3] <= 0.0f; i++) w.tick(0, 1);
  assert(w.wade().cooldownMs[3] > 0.0f);
  // Once it is up, the cross goes (it has no cooldown of its own: the GCD
  // is all that paces it).
  w.gcd();
  const float gasBeforeCross = w.gas();
  w.press(Wb);
  assert(w.gas() < gasBeforeCross);
  assert(w.wade().gcdMs > 0.0f);
  assert(w.wade().cooldownMs[2] == 0.0f);
  std::cout << "  PressedAbilitiesShareTheGcd ok\n";
}

// The head and body forms of a punch share a cooldown, except the Cross,
// which has none (Noah, Dec 23): the Body Cross keeps its own.
void test_HeadAndBodyShareACooldown() {
  World w;
  w.foe(60.0f, 0.0f);
  w.press(SHIFT | E);
  assert(w.wade().cooldownMs[3] > 0.0f && w.wade().cooldownMs[7] > 0.0f);
  assert(w.wade().cooldownMs[3] == w.wade().cooldownMs[7]);
  // The Cross: no cooldown, and it leaves the Body Cross's alone.
  w.gcd();
  w.press(Wb);
  assert(w.wade().cooldownMs[2] == 0.0f && w.wade().cooldownMs[6] == 0.0f);
  w.gcd();
  w.press(SHIFT | Wb);
  assert(w.wade().cooldownMs[6] > 0.0f);
  assert(w.wade().cooldownMs[2] == 0.0f);  // the Body Cross does not lock it
  const float bodyLeft = w.wade().cooldownMs[6];
  w.gcd();
  w.press(Wb);
  // The Cross neither resets nor extends it (it may have run out inside the
  // Body Cross's own take).
  assert(w.wade().cooldownMs[6] < bodyLeft);
  std::cout << "  HeadAndBodyShareACooldown ok\n";
}

// 2-3-2 and 2-1B-2 throw the Cross twice in three punches. With no Cross
// cooldown they finish on plain presses one GCD apart: no cooldown waived,
// no Footwork step.
void test_TwoCrossCombosFinish() {
  {
    World w;
    uint32_t foe = w.foe(60.0f, 0.0f, 1.0e6f);
    assert(w.takeCall(WadeCall::TwoThreeTwo));
    const int steps = w.wade().kitCounter[0];
    const float before = w.enemy(foe).health;
    w.gcd();
    w.press(Wb);
    w.gcd();
    w.press(E);
    w.gcd();
    w.press(Wb);
    w.gcd();
    assert(w.wade().kitCounter[0] == steps);  // no step taken
    assert(w.note("combo.completed.2-3-2") == 1.0f);
    assert(w.note("combo.232.execute") > 0.0f);
    assert(w.enemy(foe).health < before);
  }
  {
    World w;
    w.foe(60.0f, 0.0f, 1.0e6f);
    assert(w.takeCall(WadeCall::TwoBodyTwo));
    w.gcd();
    w.press(Wb);
    w.gcd();
    w.press(SHIFT | Q);
    w.gcd();
    w.wade().cooldownMs[13] = w.wade().cooldownMs[12] = 5000.0f;
    w.press(Wb);
    w.gcd();
    assert(w.note("combo.completed.2-1B-2") == 1.0f);
    assert(w.wade().cooldownMs[13] <
           5000.0f - W::COMBO_21B2_COOLDOWN_MS + 100.0f);
  }
  std::cout << "  TwoCrossCombosFinish ok\n";
}

// Every punch needs a target (Noah, Dec 27): with nobody in reach the press is
// refused, free, and the combination stands. What is not a punch still goes.
void test_PunchesNeedATarget() {
  World w;
  w.foe(400.0f, 0.0f);  // there, but far out of reach
  w.aimX = 400.0f;
  const float momentum = w.momentum();
  for (uint8_t keys :
       {Q, Wb, E, static_cast<uint8_t>(SHIFT | Q),
        static_cast<uint8_t>(SHIFT | Wb), static_cast<uint8_t>(SHIFT | E)}) {
    w.press(keys);
    assert(w.gas() == 100.0f && w.momentum() == momentum);
    assert(w.wade().gcdMs == 0.0f);
  }
  assert(w.note("punch.noTarget") == 6.0f);
  // Power Shot: on top, and still nothing to hit.
  {
    World p;
    p.foe(60.0f, 0.0f);
    for (int i = 0; i < 40 && p.momentum() < W::ON_TOP; i++) p.throwNow(Wb, 2);
    p.aimX = 400.0f;
    p.wade().x -= 400.0f;
    const float before = p.momentum();
    p.press(F);
    assert(p.momentum() == before && p.wade().gcdMs == 0.0f);
    // Slip, Footwork, the ultimate and the corner go without one.
    for (uint8_t keys : {static_cast<uint8_t>(SHIFT | D), D, R,
                         static_cast<uint8_t>(SHIFT | F)}) {
      p.press(keys);
      assert(p.wade().gcdMs > 0.0f);
      p.run(700.0f);
    }
    assert(p.wade().kitMode & WADE_SITTING_BIT);
  }
  // Guard too.
  World g;
  g.tick(SHIFT | R, 3);
  assert(g.wade().kitMode & WADE_GUARD_BIT);
  std::cout << "  PunchesNeedATarget ok\n";
}

// Which enemy: the one under the cursor, else the selected one wherever the
// cursor is; a selected one out of reach is not swapped for another.
void test_PunchPicksItsTarget() {
  auto hurt = [](World& w, uint32_t id) {
    return w.enemy(id).health < w.enemy(id).maxHealth;
  };
  {
    World w;
    const uint32_t right = w.foe(60.0f, 0.0f), left = w.foe(-60.0f, 0.0f);
    w.wade().selectedEnemyId = left;
    w.aimX = 500.0f;  // the cursor points the other way, at nobody
    w.press(Q);
    assert(hurt(w, left) && !hurt(w, right));
    assert(w.wade().aimX == 500.0f);  // the cursor is given back
    w.gcd();
    w.aimX = 60.0f;  // on a body: that one, over the selected one
    w.press(Wb);
    assert(hurt(w, right));
  }
  {
    World w;
    const uint32_t near = w.foe(60.0f, 0.0f), far = w.foe(400.0f, 0.0f);
    w.wade().selectedEnemyId = far;
    w.aimX = 0.0f;
    w.aimY = 300.0f;
    w.press(Q);
    assert(!hurt(w, near) && !hurt(w, far));
    assert(w.note("punch.noTarget") == 1.0f);
  }
  std::cout << "  PunchPicksItsTarget ok\n";
}

// The Hook hits its target, then cleaves in front of him toward it and
// through the pack around it: not behind him, and not where the cursor
// happens to point.
void test_HookHitsItsTargetThenCleaves() {
  World w;
  const uint32_t target = w.foe(-60.0f, 0.0f);
  const uint32_t beside = w.foe(-55.0f, 20.0f);
  const uint32_t behind = w.foe(60.0f, 0.0f);
  w.wade().selectedEnemyId = target;
  w.aimX = 0.0f;
  w.aimY = 400.0f;
  w.press(E);
  assert(w.enemy(target).health < w.enemy(target).maxHealth);
  assert(w.enemy(beside).health < w.enemy(beside).maxHealth);
  assert(w.enemy(behind).health == w.enemy(behind).maxHealth);
  assert(w.note("hook.enemiesHit") == 2.0f);
  // At arm's length the ones behind his target are still in it.
  World r;
  r.wade().selectedEnemyId = r.foe(80.0f, 0.0f);
  const uint32_t past = r.foe(80.0f + W::HOOK_CLEAVE_RADIUS - 10.0f, 0.0f);
  const uint32_t away = r.foe(80.0f + W::HOOK_CLEAVE_RADIUS + 60.0f, 0.0f);
  r.press(E);
  assert(r.enemy(past).health < r.enemy(past).maxHealth);
  assert(r.enemy(away).health == r.enemy(away).maxHealth);
  // More than five in the arc: the target is always one of the five.
  World p;
  const uint32_t last = p.foe(80.0f, 0.0f);
  for (int i = 0; i < 7; i++) p.foe(30.0f + i, 0.0f);
  p.wade().selectedEnemyId = last;
  p.aimX = -500.0f;
  p.press(E);
  assert(p.enemy(last).health < p.enemy(last).maxHealth);
  assert(p.note("hook.enemiesHit") == static_cast<float>(W::HOOK_MAX_TARGETS));
  std::cout << "  HookHitsItsTargetThenCleaves ok\n";
}

// Only pressed punches count toward a combination (Noah, Dec 27): the auto
// runs all the way through 1-2-3 and it still completes, whatever moment of
// the auto's swing each key is pressed at. 1-1-2 and 1-2-1 do not complete it.
void test_AutosNeverTouchACombo() {
  int autos = 0;
  // Presses about a take apart (the jab's is 1.4 s): early, on time, late.
  for (int gap : {80, 90, 110})
    for (int offset = 0; offset < 50; offset++) {
      World w;
      const uint32_t foe = w.foe(60.0f, 0.0f, 1.0e6f);
      assert(w.takeCall(WadeCall::OneTwoThree));
      w.target = foe;  // the auto is on from here
      w.tick(0, 1 + offset);
      const float from = w.note("hit.paw");
      for (uint8_t key : {Q, Wb, E}) {
        w.press(key);
        w.tick(0, gap);  // one press each
      }
      w.tick(0, 150);  // the last one may still be waiting for the GCD
      if (w.note("hit.paw") > from) autos++;
      assert(w.note("combo.completed.1-2-3") == 1.0f);
    }
  assert(autos == 150);
  for (int wrong = 0; wrong < 2; wrong++) {
    World w;
    w.target = w.foe(60.0f, 0.0f, 1.0e6f);
    assert(w.takeCall(WadeCall::OneTwoThree));
    for (uint8_t key : {Q, wrong == 0 ? Q : Wb, wrong == 0 ? Wb : Q}) {
      w.press(key);
      w.gcd();  // each one thrown, none replacing a buffered one
    }
    assert(w.note("combo.called") == 0.0f);
  }
  std::cout << "  AutosNeverTouchACombo ok\n";
}

// A combination has no timer (Noah, Dec 27): the punches in order are enough,
// however long he takes. Out of order is still not one.
void test_ACombinationHasNoTimer() {
  for (int order = 0; order < 3; order++) {
    World w;
    w.target = w.foe(60.0f, 0.0f, 1.0e6f);
    assert(w.takeCall(WadeCall::OneTwoThree));
    const uint8_t keys[3][3] = {{Q, Wb, E}, {Q, Q, Wb}, {Q, Wb, Q}};
    for (int i = 0; i < 3; i++) {
      w.press(keys[order][i]);
      w.run(10000.0f);
    }
    assert(w.note("combo.completed.1-2-3") == (order == 0 ? 1.0f : 0.0f));
  }
  std::cout << "  ACombinationHasNoTimer ok\n";
}

// A key pressed within PRESS_BUFFER_MS of the GCD's end is kept and thrown
// when it can be, so a quick rhythm does not lose a punch out of the middle.
// The newest press wins.
void test_EarlyPressesAreKept() {
  for (int gap : {10, 20, 30, 36}) {  // ticks between presses: 0.2 to 0.6 s
    World w;
    w.foe(60.0f, 0.0f, 1.0e6f);
    assert(w.takeCall(WadeCall::OneTwoThree));
    w.press(Q);
    w.tick(0, gap);
    w.press(Wb);
    while (w.note("hit.cross") == 0.0f) w.tick(0, 1);
    w.tick(0, gap);
    w.press(E);
    w.gcd();
    w.gcd();
    w.tick(0, 5);
    assert(w.note("combo.completed.1-2-3") == 1.0f);
  }
  World w;
  w.foe(60.0f, 0.0f, 1.0e6f);
  w.tap(Q);
  while (w.wade().gcdMs > W::PRESS_BUFFER_MS - 50.0f) w.tick(0, 1);
  w.tap(Wb);
  w.tap(E);  // the newest press wins
  w.run(W::JAB_TAKE.ms() + W::HOOK_TAKE.contactMs() + 300.0f);
  assert(w.note("hit.cross") == 0.0f && w.note("hit.hook") == 1.0f);
  std::cout << "  EarlyPressesAreKept ok\n";
}

// The corner: three calls, one taken with Q/W/E; the bell ends the round,
// resets the momentum, refills the gas and gives a burst of speed.
void test_CornerEndsTheRound() {
  World w;
  w.foe(60.0f, 0.0f);
  w.press(Q);
  w.gcd();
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
  w.press(Wb);  // take the second call
  assert(wadeTaken(w.wade().propX) == 2);
  w.run(W::CORNER_TICKS * W::CORNER_TICK_MS + 100.0f);
  assert(!(w.wade().kitMode & WADE_SITTING_BIT));
  assert(w.wade().kitY == 2.0f);  // round 2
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
  assert(w.wade().kitMode & WADE_SITTING_BIT);  // still on the stool
  w.run(W::CORNER_TICKS * W::CORNER_TICK_MS - 1000.0f - 600.0f + 200.0f);
  assert(!(w.wade().kitMode & WADE_SITTING_BIT));  // 2 ticks sooner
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
      if (wadeOffered(w.wade().propX, i) == WadeCall::OneOneTwo) slot = i + 1;
    }
    if (slot == 0) continue;
    w.press(slot == 1 ? Q : slot == 2 ? Wb : E);
    w.run(W::CORNER_TICKS * W::CORNER_TICK_MS + 100.0f);
    assert(wadeCall(w.wade().propX) == WadeCall::OneOneTwo);
    w.run(3000.0f);  // the bell's burst ends
    w.press(Q);
    w.gcd();
    w.press(Q);
    w.gcd();
    assert(w.wade().propY == 2.0f);  // two of the call landed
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

// Worn Down: body shots stack it, the Liver Shot cashes it in (125 + 75 a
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
    w.run(2100.0f);  // slows off, gas back
    const float before = w.enemy(foe).health;
    w.wade().cooldownMs[7] = 0.0f;
    w.press(SHIFT | E);
    // One beat: the marks flew in during the wind-up, so the fist and the
    // marks land together.
    w.run(2.0f * TICK_MS);
    assert(w.note("liver.drivenIn") == (stacks > 0 ? 1.0f : 0.0f));
    const float dealt = before - w.enemy(foe).health;
    const float expect = W::LIVER_DAMAGE + W::LIVER_PER_STACK * stacks;
    // Crits and armour aside, the stacks show in the hit.
    assert(dealt >= expect * 0.6f && dealt <= expect * 2.5f);
    assert(w.note("liver.stacksCashed") == static_cast<float>(stacks));
    assert(w.note("liver.empty") == (stacks == 0 ? 1.0f : 0.0f));
  }
  // It bursts out of its back with the fist: whoever is behind it takes half
  // of the whole punch, whoever is beside him takes none. Marks or none.
  for (int stacks : {0, 2}) {
    World w;
    uint32_t foe = w.foe(60.0f, 0.0f);
    if (stacks > 0) {
      w.press(SHIFT | Wb);
      w.gcd();
    }
    uint32_t behind = w.foe(200.0f, 0.0f);
    uint32_t beside = w.foe(0.0f, 80.0f);
    const float back = w.enemy(behind).health, side = w.enemy(beside).health;
    w.wade().cooldownMs[7] = 0.0f;
    w.press(SHIFT | E);
    w.run(2.0f * TICK_MS);
    assert(w.note("liver.coneHits") == 1.0f);
    const float hurt = back - w.enemy(behind).health;
    const float half =
        (W::LIVER_DAMAGE + stacks * W::LIVER_PER_STACK) * W::LIVER_CONE_SHARE;
    assert(hurt >= half * 0.5f && hurt <= half * 2.5f);
    assert(w.enemy(beside).health == side);
    assert(w.enemy(foe).health > 0.0f);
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
  w.target = w.foe(60.0f, 0.0f);  // he paws at it: in combat, no momentum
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
  for (uint32_t seed = 1;; seed++) {
    assert(seed < 100);
    World w;
    w.combat.reseed(seed);
    uint32_t foe = w.foe(60.0f, 0.0f);
    w.press(F);
    w.run(400.0f);
    assert(w.note("power.landed") == 0.0f);
    // Build it: crosses and jabs.
    for (int i = 0; i < 12 && w.momentum() < W::ON_TOP; i++) {
      w.press(Wb);
      w.gcd();
      w.press(Q);
      w.gcd();
      w.wade().resource = 100;
    }
    assert(w.momentum() >= W::ON_TOP);
    // A proc would make it free or harder: this case is the plain shot.
    if (w.procs() != 0) continue;
    const float m = w.momentum();
    const float before = w.enemy(foe).health;
    w.press(F);
    w.run(W::POWER_WINDUP_MS + 100.0f);
    assert(w.note("power.landed") == 1.0f);
    assert(w.momentum() < m - W::POWER_MOMENTUM + 10.0f);
    assert(before - w.enemy(foe).health >= W::POWER_DAMAGE * 0.6f);
    break;
  }
  std::cout << "  PowerShotNeedsMomentum ok\n";
}

// ---- Noah's Dec 23 design: procs, finishers, corner combos -----------------

// Each proc fires at about its chance; the Hook never procs.
void test_ProcRates() {
  World w;
  uint32_t foe = w.foe(60.0f, 0.0f, 1.0e7f);
  // Rolls only on a punch that lands: count the ones that took health off
  // (a gassed punch never leaves the corner of his mouth).
  auto landed = [&](uint8_t keys, int slot, int n) {
    int hits = 0;
    for (int i = 0; i < n; i++) {
      const float before = w.enemy(foe).health;
      w.throwNow(keys, slot);
      if (w.enemy(foe).health < before) hits++;
      w.run(1200.0f);  // breathe: gas comes back
    }
    return hits;
  };
  const int jabs = landed(Q, 1, 400);
  assert(jabs >= 200);
  const float jab = w.note("proc.jab") / jabs;
  assert(jab > W::PROC_JAB - 0.06f && jab < W::PROC_JAB + 0.06f);
  const int crosses = landed(Wb, 2, 400);
  assert(crosses >= 200);
  const float cross = w.note("proc.cross") / crosses;
  assert(cross > W::PROC_CROSS - 0.06f && cross < W::PROC_CROSS + 0.06f);
  const float before = w.note("proc.jab") + w.note("proc.cross");
  landed(E, 3, 100);
  assert(w.note("proc.jab") + w.note("proc.cross") == before);  // hooks: none
  assert(w.note("proc.bodyJab") == 0.0f && w.note("proc.bodyCross") == 0.0f);
  std::cout << "  ProcRates ok (jab " << jab << ", cross " << cross << ")\n";
}

// The procs and buff stacks ride in propX for the HUD, beside the calls.
void test_HudPacking() {
  const float calls = wadePackCalls(WadeCall::OneOneTwo, WadeCall::BodyBody,
                                    WadeCall::TwoBodyTwo, 2);
  const float p =
      wadePackHud(calls, WADE_PROC_POWER_FREE | WADE_PROC_LIVER_HALF, 5, 3);
  assert(wadeHudProcs(p) == (WADE_PROC_POWER_FREE | WADE_PROC_LIVER_HALF));
  assert(wadeHudHeadStacks(p) == 5 && wadeHudBodyStacks(p) == 3);
  assert(wadeTaken(p) == 2 && wadeOffered(p, 1) == WadeCall::BodyBody);
  assert(wadeCall(p) == WadeCall::BodyBody);
  std::cout << "  HudPacking ok\n";
}

// The Jab's proc resets the Power Shot's cooldown and makes the next one
// harder; the Cross's makes the next one free, even off the top.
void test_PowerShotProcs() {
  {
    World w;
    w.foe(60.0f, 0.0f);
    w.wade().cooldownMs[11] = 5000.0f;
    for (int i = 0; i < 200 && !(w.procs() & WADE_PROC_POWER_HARD); i++)
      w.throwNow(Q, 1);
    assert(w.procs() & WADE_PROC_POWER_HARD);
    assert(w.wade().cooldownMs[11] == 0.0f);
    // The HUD reads the proc from the replicated propX.
    assert(wadeHudProcs(w.wade().propX) & WADE_PROC_POWER_HARD);
  }
  {
    World w;
    uint32_t foe = w.foe(60.0f, 0.0f);
    for (int i = 0; i < 200 && !(w.procs() & WADE_PROC_POWER_FREE); i++) {
      w.throwNow(Wb, 2);
      w.wade().kitMeter = 100;  // keep the momentum even
    }
    assert(w.procs() & WADE_PROC_POWER_FREE);
    // Not on top: still goes, and spends no momentum.
    w.run(500.0f);
    const float m = w.momentum();
    assert(m < W::ON_TOP);
    const float before = w.enemy(foe).health;
    w.wade().cooldownMs[11] = 0.0f;
    w.press(F);
    w.run(W::POWER_WINDUP_MS + 100.0f);
    assert(w.note("power.landed") == 1.0f);
    assert(w.note("proc.spent.cross") == 1.0f);
    assert(!(w.procs() & WADE_PROC_POWER_FREE));
    assert(w.momentum() >= m - 0.5f);
    assert(before - w.enemy(foe).health >= W::POWER_DAMAGE * 0.6f);
  }
  std::cout << "  PowerShotProcs ok\n";
}

// The Body Jab's proc resets the Liver Shot's cooldown and makes each stack
// count harder; the Body Cross's leaves half the stacks behind.
void test_LiverShotProcs() {
  {
    World w;
    w.foe(60.0f, 0.0f);
    for (int i = 0; i < 200 && !(w.procs() & WADE_PROC_LIVER_HARD); i++) {
      w.wade().cooldownMs[7] = w.wade().cooldownMs[3] = 5000.0f;
      w.throwNow(SHIFT | Q, 5);
    }
    assert(w.procs() & WADE_PROC_LIVER_HARD);
    assert(w.wade().cooldownMs[7] == 0.0f && w.wade().cooldownMs[3] == 0.0f);
    w.throwNow(SHIFT | E, 7);
    assert(w.note("proc.spent.bodyJab") == 1.0f);
    assert(!(w.procs() & WADE_PROC_LIVER_HARD));
  }
  {
    World w;
    w.foe(60.0f, 0.0f);
    for (int i = 0; i < 200 && !(w.procs() & WADE_PROC_LIVER_HALF); i++)
      w.throwNow(SHIFT | Wb, 6);
    assert(w.procs() & WADE_PROC_LIVER_HALF);
    // Five stacks on: half, rounded down, stay behind.
    w.throwNow(SHIFT | Wb, 6);
    w.throwNow(SHIFT | Wb, 6);
    w.throwNow(SHIFT | E, 7);
    assert(w.note("liver.stacksCashed") == static_cast<float>(W::WORN_MAX));
    assert(w.note("liver.stacksLeft") == static_cast<float>(W::WORN_MAX / 2));
    w.throwNow(SHIFT | E, 7);
    assert(w.note("liver.stacksCashed") ==
           static_cast<float>(W::WORN_MAX + W::WORN_MAX / 2));
  }
  std::cout << "  LiverShotProcs ok\n";
}

// A finisher is in no combination: two jabs of 1-1-2, then a Liver Shot,
// and the call still stands at two landed.
void test_FinishersAreInNoCombo() {
  World w;
  w.foe(60.0f, 0.0f);
  assert(w.takeCall(WadeCall::OneOneTwo));
  w.press(Q);
  w.gcd();
  w.press(Q);
  assert(w.wade().propY == 2.0f);
  w.gcd();
  w.press(SHIFT | E);
  w.tick(0, 1);
  assert(w.wade().propY == 2.0f);
  assert(w.note("combo.real") == 0.0f);
  std::cout << "  FinishersAreInNoCombo ok\n";
}

// What the client is told for the tracker round him: the last punches
// landed, the call landing, and Worn Down on the enemy.
void test_TrackerMirror() {
  // Before any call: the punches as they land, the oldest dropped.
  World w;
  const uint32_t foe = w.foe(60.0f, 0.0f);
  assert(w.wade().kitDetail == 0);
  w.press(Q);
  assert(wadeComboPunch(w.wade().kitDetail, 0) == WadePunch::Jab);
  assert(wadeComboPunch(w.wade().kitDetail, 1) == WadePunch::None);
  w.gcd();
  w.press(Wb);
  assert(wadeComboPunch(w.wade().kitDetail, 1) == WadePunch::Cross);
  w.gcd();

  // Worn Down reaches the enemy, and runs out there too.
  assert(w.enemy(foe).wornStacks == 0);
  w.press(SHIFT | Q);
  assert(w.enemy(foe).wornStacks == 1 && w.enemy(foe).wornBy == WADE);
  w.gcd();
  w.press(SHIFT | Wb);
  assert(w.enemy(foe).wornStacks == 3);
  const uint8_t net =
      wadePackWorn(w.enemy(foe).wornStacks, w.enemy(foe).wornLeftMs);
  assert(wadeWornStacks(net) == 3);
  assert(wadeWornLeftMs(net) > W::WORN_MS - 600.0f);
  w.run(W::WORN_MS + 50.0f);
  assert(w.enemy(foe).wornStacks == 0 && w.enemy(foe).wornBy == 0);
  // The Liver Shot takes it off at once.
  w.press(SHIFT | Q);
  w.gcd();
  assert(w.enemy(foe).wornStacks == 1);
  w.press(SHIFT | E);
  assert(w.enemy(foe).wornStacks <= 1);  // a proc may leave some behind
  assert(wadePackWorn(0, 5000.0f) == 0 && wadePackWorn(3, 0.0f) == 0);

  // The call landing is flagged, then cleared.
  World c;
  c.foe(60.0f, 0.0f);
  assert(c.takeCall(WadeCall::OneOneTwo));
  c.press(Q);
  c.gcd();
  c.press(Q);
  c.gcd();
  assert((c.wade().kitDetail & WADE_COMBO_DONE_BIT) == 0);
  c.press(Wb);
  assert(c.wade().kitDetail & WADE_COMBO_DONE_BIT);
  c.run(600.0f);
  assert((c.wade().kitDetail & WADE_COMBO_DONE_BIT) == 0);
  std::cout << "  TrackerMirror ok\n";
}

// Each corner combo pays its own reward on its last punch.
void test_ComboRewards() {
  // 1-1-2: a head buff stack, until the corner.
  {
    World w;
    w.foe(60.0f, 0.0f);
    assert(w.takeCall(WadeCall::OneOneTwo));
    w.throwNow(Q, 1);
    w.throwNow(Q, 1);
    w.throwNow(Wb, 2);
    assert(w.note("combo.completed.1-1-2") == 1.0f);
    assert(w.wade().kitCounter[1] == 1 && w.wade().kitCounter[2] == 0);
    w.wade().cooldownMs[14] = 0.0f;
    w.press(SHIFT | F);
    w.tick(0, 1);
    assert(w.wade().kitCounter[1] == 0);
  }
  // 1H-1B-1H: one of each.
  {
    World w;
    w.foe(60.0f, 0.0f);
    assert(w.takeCall(WadeCall::HeadBodyHead));
    w.throwNow(Q, 1);
    w.throwNow(SHIFT | Q, 5);
    w.throwNow(Q, 1);
    assert(w.note("combo.completed.1H-1B-1H") == 1.0f);
    assert(w.wade().kitCounter[1] == 1 && w.wade().kitCounter[2] == 1);
  }
  // 1-1B-2B: a body buff stack; five at most.
  {
    World w;
    w.foe(60.0f, 0.0f);
    assert(w.takeCall(WadeCall::OneBodyBody));
    for (int i = 0; i < W::BUFF_MAX_STACKS + 2; i++) {
      // Get the gas back: punches that cancel on the hit outpace its refill
      // (the gas is a balance question for later, 2026-12-29).
      w.run(1500.0f);
      w.throwNow(Q, 1);
      w.throwNow(SHIFT | Q, 5);
      w.throwNow(SHIFT | Wb, 6);
    }
    assert(w.note("combo.completed.1-1B-2B") ==
           static_cast<float>(W::BUFF_MAX_STACKS + 2));
    assert(w.wade().kitCounter[2] == W::BUFF_MAX_STACKS);
  }
  // 1B-2B: two extra Worn Down (1 + 2 + 2 = 5).
  {
    World w;
    w.foe(60.0f, 0.0f);
    assert(w.takeCall(WadeCall::BodyBody));
    w.throwNow(SHIFT | Q, 5);
    w.throwNow(SHIFT | Wb, 6);
    assert(w.note("combo.completed.1B-2B") == 1.0f);
    assert(w.note("worn.applied") ==
           static_cast<float>(W::BODY_JAB_WORN + W::BODY_CROSS_WORN +
                              W::COMBO_1B2B_WORN));
  }
  // 1-2-3: the last hook reaches ten.
  {
    World w;
    for (int i = 0; i < 8; i++) w.foe(55.0f, -42.0f + 12.0f * i);
    assert(w.takeCall(WadeCall::OneTwoThree));
    w.throwNow(Q, 1);
    w.throwNow(Wb, 2);
    w.throwNow(E, 3);
    assert(w.note("combo.completed.1-2-3") == 1.0f);
    assert(w.note("combo.123.hookTargets") == 8.0f);
  }
  // 2-3-2: the last cross adds an execute.
  {
    World w;
    uint32_t foe = w.foe(60.0f, 0.0f, 2000.0f);
    assert(w.takeCall(WadeCall::TwoThreeTwo));
    w.enemy(foe).health = 600.0f;  // 1400 missing
    w.throwNow(Wb, 2);
    w.throwNow(E, 3);
    w.throwNow(Wb, 2);
    assert(w.note("combo.completed.2-3-2") == 1.0f);
    const float execute = w.note("combo.232.execute");
    // 3% of 2000 = 60, plus 8% of (1400 + the two punches), under both caps.
    assert(execute >= 60.0f + 112.0f - 1.0f &&
           execute <= 60.0f + W::COMBO_232_MISSING_CAP + 0.01f);
  }
  // 2-1B-2: 3 s off Slip's and Guard's cooldowns.
  {
    World w;
    w.foe(60.0f, 0.0f);
    assert(w.takeCall(WadeCall::TwoBodyTwo));
    w.throwNow(Wb, 2);
    w.throwNow(SHIFT | Q, 5);
    w.wade().cooldownMs[13] = w.wade().cooldownMs[12] = 5000.0f;
    w.throwNow(Wb, 2);
    assert(w.note("combo.completed.2-1B-2") == 1.0f);
    assert(w.wade().cooldownMs[13] <
           5000.0f - W::COMBO_21B2_COOLDOWN_MS + 100.0f);
    assert(w.wade().cooldownMs[12] <
           5000.0f - W::COMBO_21B2_COOLDOWN_MS + 100.0f);
  }
  std::cout << "  ComboRewards ok\n";
}

// The offer: three of the seven, no two alike; the 1-1-2 family rarely
// shows two of its three together.
void test_OfferDampsTheFamily() {
  World w;
  const int sits = 400;
  int twoOfFamily = 0;
  std::unordered_map<int, int> seen;
  for (int i = 0; i < sits; i++) {
    w.wade().cooldownMs[14] = 0.0f;
    w.gcd();
    w.press(SHIFT | F);
    int family = 0;
    for (int k = 0; k < 3; k++) {
      const WadeCall c = wadeOffered(w.wade().propX, k);
      assert(c != WadeCall::None);
      for (int j = 0; j < k; j++) assert(wadeOffered(w.wade().propX, j) != c);
      seen[static_cast<int>(c)]++;
      if (c == WadeCall::OneOneTwo || c == WadeCall::HeadBodyHead ||
          c == WadeCall::OneBodyBody)
        family++;
    }
    if (family >= 2) twoOfFamily++;
    w.run(W::CORNER_TICKS * W::CORNER_TICK_MS + 100.0f);
  }
  assert(seen.size() == 7);  // every combo comes up
  // Undamped it would be 13/35 (37%) of offers; damped, about 15%.
  const float share = static_cast<float>(twoOfFamily) / sits;
  assert(share < 0.25f);
  std::cout << "  OfferDampsTheFamily ok (" << share * 100.0f << "%)\n";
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
  // Both stop so it can be seen, and nothing hits him until it lets go.
  assert(w.wade().hitStopMs == W::SLIP_HOLD_MS);
  assert(w.enemy(foe).hitStopMs == W::SLIP_HOLD_MS);
  w.run(W::SLIP_HOLD_MS * 0.5f);
  w.hitBy(foe, 30.0f);
  assert(w.wade().health >= hp);
  w.run(W::SLIP_HOLD_MS * 0.5f + 2.0f * TICK_MS);
  assert(w.wade().hitStopMs == 0.0f);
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
  w.tick(SHIFT | R, 3);  // holding
  assert(w.wade().kitMode & WADE_GUARD_BIT);
  const float hp = w.wade().health;
  w.hitBy(front, 50.0f);
  const float took = hp - w.wade().health;
  assert(took > 15.0f && took < 25.0f);  // 40% of 50
  w.tick(0, 2);                          // let go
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
  w.press(E);  // spend some gas first: measured as the hook lands
  const float g0 = w.gas();
  assert(g0 < W::GAS_MAX);
  w.gcd();  // the guard waits for the hook's take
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
  w.foe(300.0f, 0.0f);
  w.aimX = 300.0f;
  w.press(D);
  w.gcd();
  w.press(D);
  w.gcd();
  assert(w.wade().kitCounter[0] == 0);
  const float x = w.wade().x;
  w.press(D);  // none left
  w.gcd();
  assert(w.wade().x == x);
  w.press(Q);
  assert(w.wade().kitCounter[0] == 1);
  std::cout << "  Footwork ok\n";
}

// The Final Round (Noah, Dec 24): for 12 s his cooldowns and his GCD are
// halved, and nothing else: no momentum held, full gas costs, no free
// Power Shot. R's own cooldown is not halved. At its end he is spent
// (fully tired) until the corner clears it.
void test_FinalRoundThenSpent() {
  World w;
  uint32_t foe = w.foe(60.0f, 0.0f);
  const float momentumBefore = w.momentum();
  w.press(R);
  assert(w.wade().kitMode & WADE_FINAL_BIT);
  assert(w.wade().cooldownMs[8] > W::FINAL_ROUND_COOLDOWN_MS - 1000.0f);
  assert(w.wade().gcdMs <= Arena::GLOBAL_COOLDOWN_MS * 0.5f);
  assert(w.momentum() == momentumBefore);  // not lifted on top
  w.gcd();
  // A hook: half its 1.5 s cooldown, and the Liver Shot it shares with.
  const float gasBefore = w.gas();
  w.tap(E);  // read on the press
  assert(w.wade().gcdMs > 0.0f);
  // The GCD is the hook's take, played at twice the speed.
  assert(w.wade().gcdMs <= W::HOOK_TAKE.ms() / W::FINAL_ROUND_SPEED);
  assert(w.wade().cooldownMs[3] <= W::HOOK_COOLDOWN_MS * 0.5f);
  assert(w.wade().cooldownMs[3] > W::HOOK_COOLDOWN_MS * 0.5f - 100.0f);
  assert(w.wade().cooldownMs[7] == w.wade().cooldownMs[3]);
  assert(std::abs(gasBefore - w.gas() - W::HOOK_GAS) <= 1.0f);  // full cost
  w.run(W::FINAL_ROUND_MS + 200.0f);
  assert(!(w.wade().kitMode & WADE_FINAL_BIT));
  assert(w.wade().kitMode & WADE_SPENT_BIT);
  assert(w.wade().kitX == 1.0f);
  // Out of it, cooldowns are full again.
  w.wade().resource = 100;
  w.wade().cooldownMs[3] = 0.0f;
  w.press(E);
  assert(w.wade().cooldownMs[3] > W::HOOK_COOLDOWN_MS * 0.5f);
  w.gcd();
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
  if (withAlly) w.ally(2, 100.0f, 0.0f);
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
  Player& ally = w.ally(2, 2000.0f, 0.0f);
  ally.health = 0.0f;
  w.hitBy(foe, 10000.0f);
  w.run(500.0f);
  assert(!w.wade().isAlive());
  std::cout << "  BeatTheCount ok (" << alone << " / " << helped << " ms)\n";
}

}  // namespace

// A punch holds him until it lands: no key goes sooner, and the next goes
// the moment it hits, cutting the follow-through. Light hands are faster.
void test_EachPunchLastsAsLongAsItsMotion() {
  struct Case {
    uint8_t buttons;
    uint8_t form;
    float ms;
  };
  for (const Case& c :
       {Case{Q, Arena::WadeForm::Jab, W::JAB_TAKE.ms()},
        Case{Wb, Arena::WadeForm::Cross, W::CROSS_TAKE.ms()},
        Case{E, Arena::WadeForm::RearHook, W::HOOK_TAKE.ms()},
        Case{SHIFT | Q, Arena::WadeForm::BodyJab, W::BODY_JAB_TAKE.ms()},
        Case{SHIFT | Wb, Arena::WadeForm::BodyCross, W::BODY_CROSS_TAKE.ms()},
        Case{SHIFT | E, Arena::WadeForm::LiverShot, W::LIVER_TAKE.ms()}}) {
    assert(Arena::wadePunchMs(c.form, false) == c.ms);
    assert(Arena::wadePunchMs(c.form, true) == c.ms / W::FINAL_ROUND_SPEED);
    assert(c.ms <= Arena::GCD_LONGEST_MS);
    World w;
    w.foe(60.0f, 0.0f);
    w.tick(c.buttons, 1);
    // The hit opens the next punch (cancel on the hit, 2026-12-29).
    assert(w.wade().gcdMs == Arena::wadeContactMs(c.form, false));
  }
  // The jab is the quickest hand.
  assert(W::JAB_TAKE.contactMs() <= W::CROSS_TAKE.contactMs());
  // The auto-attack never holds his keys.
  assert(Arena::wadePunchMs(Arena::WadeForm::Paw, false) == 0.0f);
  // Nor does it cut a punch off: it waits for the motion to end, then goes.
  World w;
  w.target = w.foe(60.0f, 0.0f);
  w.run(100.0f);
  w.gcd();
  w.wade().resource = 100;
  w.press(E);
  w.wade().cooldownMs[0] = 0.0f;  // the auto is due
  // His auto is off the GCD: it waits for the whole take, so it never cuts
  // the animation off (2026-12-29).
  for (float ms = 0.0f; ms < W::HOOK_TAKE.ms() - W::HOOK_TAKE.contactMs() -
                                 2.0f * TICK_MS;
       ms += TICK_MS) {
    assert(w.wade().castVariant != Arena::WadeForm::Paw);
    w.tick(0, 1);
  }
  w.tick(0, 4);
  assert(w.wade().castVariant == Arena::WadeForm::Paw);
  std::cout << "  EachPunchLastsAsLongAsItsMotion ok\n";
}

// The Final Round is his whole rotation at twice the speed, the freeze of each
// hit included. His two cash-ins are the exception: fast hands, then a dead
// stop on contact longer than normal. (Since a hit opens the next punch,
// 2026-12-29, the stop can make the whole cash-in a little longer.)
void test_FinalRoundTempo() {
  // From the key to the next key, in ms.
  auto length = [](uint8_t keys, bool finalRound) {
    World w;
    w.foe(60.0f, 0.0f);
    if (finalRound) {
      w.press(R);
      w.gcd();
    }
    if (keys == F) {
      // The Power Shot spends momentum: win some first.
      while (w.momentum() < W::POWER_MOMENTUM) w.throwNow(Wb, 2);
      assert(((w.wade().kitMode & WADE_FINAL_BIT) != 0) == finalRound);
    }
    w.run(4000.0f);  // the gas back
    for (float& cooldown : w.wade().cooldownMs) cooldown = 0.0f;
    w.tick(keys, 1);
    int ticks = 1;
    while (w.wade().gcdMs > 0.0f) {
      w.tick(0, 1);
      ticks++;
    }
    return ticks * TICK_MS;
  };
  for (uint8_t keys : {static_cast<uint8_t>(Q), static_cast<uint8_t>(Wb),
                       static_cast<uint8_t>(E), static_cast<uint8_t>(SHIFT | Q),
                       static_cast<uint8_t>(SHIFT | Wb)}) {
    const float ratio = length(keys, true) / length(keys, false);
    assert(ratio > 0.42f && ratio < 0.58f);
  }
  for (uint8_t keys :
       {static_cast<uint8_t>(SHIFT | E), static_cast<uint8_t>(F)}) {
    const float normal = length(keys, false), fast = length(keys, true);
    std::cout << "    cash-in: " << normal << " ms, in The Final Round " << fast
              << " ms" << std::endl;
    const uint8_t form =
        keys == F ? Arena::WadeForm::Uppercut : Arena::WadeForm::LiverShot;
    const float stopNormal = normal - Arena::wadeContactMs(form, false);
    const float stopFast = fast - Arena::wadeContactMs(form, true);
    assert(stopFast > stopNormal);
  }
  // A key pressed during the longest stop is still kept.
  World w;
  w.foe(60.0f, 0.0f);
  w.press(R);
  w.gcd();
  w.press(SHIFT | E);
  while (w.note("hit.liver") == 0.0f) w.tick(0, 1);  // into the stop
  w.press(Wb);
  w.gcd();
  w.tick(0, 2);
  w.gcd();  // the cross's own take, to its contact
  assert(w.note("hit.cross") == 1.0f);
  std::cout << "  FinalRoundTempo ok\n";
}

int main() {
  Logger::init();
  std::cout << "Wade's kit\n";
  test_FinalRoundTempo();
  test_EachPunchLastsAsLongAsItsMotion();
  test_PunchesSpendGas();
  test_PressedAbilitiesShareTheGcd();
  test_HeadAndBodyShareACooldown();
  test_TwoCrossCombosFinish();
  test_PunchesNeedATarget();
  test_PunchPicksItsTarget();
  test_HookHitsItsTargetThenCleaves();
  test_AutosNeverTouchACombo();
  test_ACombinationHasNoTimer();
  test_EarlyPressesAreKept();
  test_CornerEndsTheRound();
  test_HitsCostTicks();
  test_CalledCombo();
  test_LiverShotCashesWornDown();
  test_MomentumDrifts();
  test_PowerShotNeedsMomentum();
  test_ProcRates();
  test_HudPacking();
  test_PowerShotProcs();
  test_LiverShotProcs();
  test_FinishersAreInNoCombo();
  test_TrackerMirror();
  test_ComboRewards();
  test_OfferDampsTheFamily();
  test_SlipCounters();
  test_GuardSoaksFromTheFront();
  test_Clinch();
  test_Footwork();
  test_FinalRoundThenSpent();
  test_BeatTheCount();
  std::cout << "All Wade kit tests passed\n";
  return 0;
}
