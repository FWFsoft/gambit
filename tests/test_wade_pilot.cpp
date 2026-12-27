// Wade's CPU pilot (WadePilot): its main decisions, on a bare Player and a
// few Enemy structs. A small rig stands in for the server: it ticks the
// cooldowns and gas, and applies the press the pilot sent (what the kit
// does with it is test_wade_kit's business).
#undef NDEBUG
#include <cassert>
#include <cmath>
#include <iostream>
#include <set>
#include <unordered_map>
#include <vector>

#include "ArenaData.h"
#include "WadePilot.h"
#include "config/WadeConfig.h"

namespace {

namespace W = Config::Wade;
using namespace Arena::Tuning;
using P = WadePilot::Punch;

constexpr float TICK_MS = 1000.0f / 60.0f;
constexpr uint32_t ME = 1;
constexpr int sQ = 1, sW = 2, sE = 3, sSQ = 5, sSW = 6, sSE = 7, sR = 8,
              sD = 10, sF = 11, sGuard = 12, sSlip = 13, sCorner = 14;

struct Rig {
  WadePilot pilot;
  WadePilot::Sense sense;
  Player me;
  std::unordered_map<uint32_t, Enemy> enemies;
  std::vector<int> pressed;        // the slots pressed, in order
  std::vector<std::string> rules;  // the rule the pilot named for each
  std::vector<float> pressedAt;
  float nowMs = 0.0f;
  ClientInputPacket last;
  uint8_t heldBefore = 0;
  float gasF = 100.0f;  // the gas, unrounded
  void setGas(float g) {
    gasF = g;
    me.resource = static_cast<uint8_t>(std::lround(g));
  }

  Rig() {
    me.id = ME;
    me.characterId = Arena::CharacterId::Wade;
    me.health = me.maxHealth = 250.0f;
    me.x = me.y = 0.0f;
    setGas(100.0f);
    me.kitMeter = 100;  // momentum 0
    me.kitCounter[0] = 2;
    sense.lull = false;
  }

  Enemy& foe(uint32_t id, float x, float y, float hp = 200.0f) {
    Enemy e;
    e.id = id;
    e.type = Arena::EnemyKind::VenoxaridGrunt;
    e.x = x;
    e.y = y;
    e.radius = 14.0f;
    e.health = e.maxHealth = hp;
    e.state = EnemyState::Chase;
    e.targetPlayerId = 99;  // on a crewmate
    enemies[id] = e;
    return enemies[id];
  }
  void setCalls(WadeCall a, WadeCall b, WadeCall c, int taken) {
    me.propX = wadePackCalls(a, b, c, taken);
  }
  void setMomentum(float m) {
    me.kitMeter = static_cast<uint8_t>(std::lround(m + 100.0f));
  }
  float momentum() const { return wadeMomentum(me.kitMeter); }

  // What a press does to the cooldowns and the gas.
  void fire(int slot) {
    auto setCd = [&](int s, float ms) { me.cooldownMs[s] = ms; };
    auto gasCost = [&](float g) { setGas(std::max(0.0f, gasF - g)); };
    // The rig holds the GCD for one tick only: enough for the pilot to see
    // the press went (the Cross has no cooldown to show it), short enough
    // to keep these tests' timings. The kit tests run the real GCD.
    if (slot != 0) me.gcdMs = 1.5f * TICK_MS;
    if ((me.kitMode & WADE_SITTING_BIT) &&
        (slot == sQ || slot == sW || slot == sE)) {
      // On the stool a punch key takes that call.
      me.propX =
          wadePackCalls(wadeOffered(me.propX, 0), wadeOffered(me.propX, 1),
                        wadeOffered(me.propX, 2), slot);
      return;
    }
    switch (slot) {
      case sQ:
      case sSQ:
        setCd(sQ, W::JAB_LOCKOUT_MS);
        setCd(sSQ, W::JAB_LOCKOUT_MS);
        gasCost(W::JAB_GAS);
        break;
      case sW:
      case sSW:
        // The Cross has no cooldown; the Body Cross keeps its own, and
        // neither touches the other's.
        setCd(slot,
              slot == sW ? W::CROSS_COOLDOWN_MS : W::BODY_CROSS_COOLDOWN_MS);
        gasCost(W::CROSS_GAS);
        break;
      case sE:
      case sSE:
        setCd(sE, W::HOOK_COOLDOWN_MS);
        setCd(sSE, W::HOOK_COOLDOWN_MS);
        gasCost(slot == sE ? W::HOOK_GAS : W::LIVER_GAS);
        break;
      case sF:
        setCd(sF, W::POWER_COOLDOWN_MS);
        gasCost(W::POWER_GAS);
        if (!(me.kitCounter[3] & WADE_PROC_POWER_FREE))
          setMomentum(momentum() - W::POWER_MOMENTUM);
        me.kitCounter[3] &= ~(WADE_PROC_POWER_FREE | WADE_PROC_POWER_HARD);
        break;
      case sD:
        me.kitCounter[0]--;
        break;
      case sSlip:
        setCd(sSlip, W::SLIP_COOLDOWN_MS);
        break;
      case sGuard:
        setCd(sGuard, W::GUARD_COOLDOWN_MS);
        me.kitMode |= WADE_GUARD_BIT;
        me.chargeSlot = sGuard;
        break;
      case sR:
        setCd(sR, W::FINAL_ROUND_COOLDOWN_MS);
        me.kitMode |= WADE_FINAL_BIT;
        break;
      case sCorner:
        setCd(sCorner, W::CORNER_COOLDOWN_MS);
        me.kitMode |= WADE_SITTING_BIT;
        me.propX = wadePackCalls(WadeCall::OneOneTwo, WadeCall::BodyBody,
                                 WadeCall::TwoThreeTwo, 0);
        break;
      default:
        break;
    }
  }

  void tick(const Enemy* target) {
    // Time passes: cooldowns run down, gas comes back.
    for (float& cd : me.cooldownMs) cd = std::max(0.0f, cd - TICK_MS);
    me.gcdMs = std::max(0.0f, me.gcdMs - TICK_MS);
    if (!(me.kitMode & (WADE_GUARD_BIT | WADE_SITTING_BIT))) {
      setGas(std::min(100.0f, gasF + W::GAS_REGEN * TICK_MS / 1000.0f));
    }
    for (auto& [id, e] : enemies)
      e.windupMs = std::max(0.0f, e.windupMs - TICK_MS);
    ClientInputPacket in;
    me.buttons = heldBefore;
    pilot.decide(me, enemies, target, sense, TICK_MS, in);
    last = in;
    nowMs += TICK_MS;
    const uint8_t fresh = in.buttons & ~heldBefore;
    if (in.buttons != 0 && fresh != 0) {
      const int slot = pilot.lastSlot();
      pressed.push_back(slot);
      pressedAt.push_back(nowMs);
      assert(pilot.pressedNow());
      rules.push_back(pilot.lastRule());
      fire(slot);
    }
    // Guard is held: release when the pilot stops sending it.
    if ((me.kitMode & WADE_GUARD_BIT) && in.buttons == 0) {
      me.kitMode &= ~WADE_GUARD_BIT;
      me.chargeSlot = -1;
    }
    heldBefore = in.buttons;
  }
  void run(float ms, const Enemy* target) {
    for (float t = 0.0f; t < ms; t += TICK_MS) tick(target);
  }
  bool pressedSlot(int slot) const {
    for (int s : pressed)
      if (s == slot) return true;
    return false;
  }
  int count(int slot) const {
    int n = 0;
    for (int s : pressed)
      if (s == slot) n++;
    return n;
  }
};

bool isPunch(int s) {
  return s == sQ || s == sW || s == sE || s == sSQ || s == sSW || s == sSE;
}

// Throws real combinations: never one key over and over.
void test_ComboNotMash() {
  Rig r;
  Enemy& t = r.foe(10, 70.0f, 0.0f, 1500.0f);
  r.run(20000.0f, &t);
  std::vector<int> punches;
  for (int s : r.pressed)
    if (isPunch(s)) punches.push_back(s);
  assert(punches.size() >= 12);
  std::set<int> kinds(punches.begin(), punches.end());
  assert(kinds.size() >= 2 && "more than one key");
  // No run of three of the same punch (1-1-2 has two jabs).
  for (size_t i = 2; i < punches.size(); i++) {
    assert(!(punches[i] == punches[i - 1] && punches[i] == punches[i - 2]));
  }
  // A jab is followed by a cross: the 1-2.
  bool oneTwo = false;
  for (size_t i = 1; i < punches.size(); i++) {
    if (punches[i - 1] == sQ && punches[i] == sW) oneTwo = true;
  }
  assert(oneTwo);
  std::cout << "  ok: throws combinations, not one key\n";
}

// With a call on the card he throws it, in order.
void test_ThrowsTheCall() {
  Rig r;
  r.setCalls(WadeCall::OneOneTwo, WadeCall::BodyBody, WadeCall::TwoThreeTwo, 1);
  Enemy& t = r.foe(10, 70.0f, 0.0f, 1500.0f);
  r.run(4000.0f, &t);
  std::vector<int> punches;
  for (int s : r.pressed)
    if (isPunch(s)) punches.push_back(s);
  assert(punches.size() >= 3);
  // The first three: 1-1-2.
  assert(punches[0] == sQ && punches[1] == sQ && punches[2] == sW);
  // The same call again once the cross is back.
  bool again = false;
  for (size_t i = 3; i + 2 < punches.size(); i++) {
    if (punches[i] == sQ && punches[i + 1] == sQ && punches[i + 2] == sW)
      again = true;
  }
  assert(again);
  std::cout << "  ok: throws the corner's call, 1-1-2, in order\n";
}

// The Power Shot is a finisher: only on a proc, with a counter loaded, or
// against overcapping the momentum, and each press names its rule.
void test_PowerShotOnlyByItsRules() {
  // On top, nothing to cash in: no Power Shot, only the call.
  Rig r;
  r.setCalls(WadeCall::OneOneTwo, WadeCall::BodyBody, WadeCall::TwoThreeTwo, 1);
  Enemy& t = r.foe(10, 70.0f, 0.0f, 1500.0f);
  r.setMomentum(60.0f);
  r.run(2000.0f, &t);
  assert(!r.pressedSlot(sF));
  // Near the top: cash it in before it overcaps.
  Rig over;
  Enemy& t2 = over.foe(10, 70.0f, 0.0f, 1500.0f);
  over.setMomentum(95.0f);
  over.tick(&t2);
  assert(over.pressedSlot(sF));
  assert(over.pilot.lastRule() == "finisher: overcap (momentum)");
  // The Jab's proc, on top: fire it.
  Rig proc;
  Enemy& t3 = proc.foe(10, 70.0f, 0.0f, 1500.0f);
  proc.setMomentum(50.0f);
  proc.me.kitCounter[3] = WADE_PROC_POWER_HARD;
  proc.tick(&t3);
  assert(proc.pressedSlot(sF));
  assert(proc.pilot.lastRule() == "finisher: proc");
  // The Cross's proc: free, so even off the top.
  Rig free;
  Enemy& t4 = free.foe(10, 70.0f, 0.0f, 1500.0f);
  free.setMomentum(0.0f);
  free.me.kitCounter[3] = WADE_PROC_POWER_FREE;
  free.tick(&t4);
  assert(free.pressedSlot(sF));
  assert(free.momentum() == 0.0f);
  // The Jab's proc off the top: it waits.
  Rig wait;
  Enemy& t5 = wait.foe(10, 70.0f, 0.0f, 1500.0f);
  wait.setMomentum(10.0f);
  wait.me.kitCounter[3] = WADE_PROC_POWER_HARD;
  wait.run(1000.0f, &t5);
  assert(!wait.pressedSlot(sF));
  std::cout << "  ok: Power Shot only by its finisher rules\n";
}

// In The Final Round (a damage window, Noah, Dec 24) he spends momentum
// on top rather than banking it; out of it, on top alone is not enough.
void test_FinalRoundSpendsMomentum() {
  Rig r;
  Enemy& t = r.foe(10, 70.0f, 0.0f, 1500.0f);
  r.setMomentum(50.0f);
  r.me.kitMode |= WADE_FINAL_BIT;
  r.tick(&t);
  assert(r.pressedSlot(sF));
  assert(r.pilot.lastRule() == "finisher: final round, spend the momentum");
  // Below the top, even in the window: no Power Shot.
  Rig low;
  Enemy& t2 = low.foe(10, 70.0f, 0.0f, 1500.0f);
  low.setMomentum(10.0f);
  low.me.kitMode |= WADE_FINAL_BIT;
  low.run(1000.0f, &t2);
  assert(!low.pressedSlot(sF));
  std::cout << "  ok: The Final Round spends the momentum down\n";
}

// The Liver Shot is a finisher too: a proc fires it on any stacks; without
// one it waits for five, or for the stacks to be wasted.
void test_LiverShotOnlyByItsRules() {
  // 1-1B-2B leaves three stacks: no overcap, so only the proc can fire it.
  Rig r;
  r.setCalls(WadeCall::OneBodyBody, WadeCall::OneOneTwo, WadeCall::OneTwoThree,
             1);
  Enemy& t = r.foe(10, 70.0f, 0.0f, 3000.0f);
  r.tick(&t);  // the jab
  assert(r.count(sQ) == 1 && r.count(sSE) == 0);
  assert(r.rules.back() == "combo: 1-1B-2B (the call)");
  // The Body Cross's proc comes up mid-call: it waits for the call to finish
  // (a finisher is in no combination), then cashes the stacks in.
  r.me.kitCounter[3] = WADE_PROC_LIVER_HALF;
  r.run(1500.0f, &r.enemies[10]);
  int liver = -1;
  for (size_t i = 0; i < r.pressed.size(); i++) {
    if (r.pressed[i] == sSE) {
      liver = static_cast<int>(i);
      break;
    }
  }
  assert(liver == 3 && r.pressed[1] == sSQ && r.pressed[2] == sSW);
  assert(r.rules[liver] == "finisher: proc");
  for (const std::string& rule : r.rules) assert(!rule.empty());

  // 1B-2B ends on five stacks: the next body jab would waste one, so the
  // overcap rule fires first.
  Rig o;
  o.setCalls(WadeCall::BodyBody, WadeCall::OneOneTwo, WadeCall::OneTwoThree, 1);
  Enemy& t2 = o.foe(10, 70.0f, 0.0f, 3000.0f);
  o.run(1500.0f, &t2);
  bool piled = false;
  for (size_t i = 0; i < o.pressed.size(); i++) {
    if (o.pressed[i] == sSE) {
      assert(o.rules[i] == "finisher: overcap (stacks piling up)");
      piled = true;
    }
  }
  assert(piled);
  std::cout << "  ok: Liver Shot only by its finisher rules\n";
}

// On the stool he still ranks 2-3-2 and 2-1B-2 last (a ranking set while
// the Cross had a cooldown; left as it was, for review).
void test_StoolAvoidsTwoCrosses() {
  Rig r;
  r.me.kitMode = WADE_SITTING_BIT;
  r.setCalls(WadeCall::TwoThreeTwo, WadeCall::TwoBodyTwo, WadeCall::OneTwoThree,
             0);
  r.tick(nullptr);
  assert(r.pressedSlot(sE));
  assert(r.pilot.lastRule() == "stool: take 1-2-3");
  std::cout << "  ok: takes a call he can land\n";
}

// With 2-3-2 or 2-1B-2 as the call he throws all of it: the Cross has no
// cooldown.
void test_ThrowsTheTwoCrossCalls() {
  struct Case {
    WadeCall call;
    int seq[3];
  };
  const Case cases[] = {{WadeCall::TwoThreeTwo, {sW, sE, sW}},
                        {WadeCall::TwoBodyTwo, {sW, sSQ, sW}}};
  for (const Case& c : cases) {
    Rig r;
    r.setCalls(WadeCall::OneOneTwo, WadeCall::BodyBody, c.call, 3);
    Enemy& t = r.foe(10, 70.0f, 0.0f, 1500.0f);
    r.run(3000.0f, &t);
    std::vector<int> punches;
    for (size_t i = 0; i < r.pressed.size(); i++)
      if (isPunch(r.pressed[i])) punches.push_back(r.pressed[i]);
    assert(punches.size() >= 3);
    for (int i = 0; i < 3; i++) assert(punches[i] == c.seq[i]);
  }
  std::cout << "  ok: throws 2-3-2 and 2-1B-2 through\n";
}

// Parked where the Jab reaches and the Cross does not: he walks in for it and
// finishes, instead of standing there with the combination half thrown.
void test_WalksInForTheNextPunch() {
  Rig r;
  r.setCalls(WadeCall::OneTwoThree, WadeCall::BodyBody, WadeCall::TwoBodyTwo,
             1);
  Enemy& t = r.foe(10, 14.0f + 98.0f, 0.0f, 1500.0f);
  for (int i = 0; i < 180; i++) {
    r.tick(&t);
    r.me.x += r.last.moveX / 127.0f * 4.0f;  // his walk
  }
  std::vector<int> punches;
  for (int slot : r.pressed)
    if (isPunch(slot)) punches.push_back(slot);
  assert(punches.size() >= 3);
  assert(punches[0] == sQ && punches[1] == sW && punches[2] == sE);
  // Above it on the screen, out of reach of every punch: he still walks in.
  Rig above;
  Enemy& low = above.foe(10, 0.0f, 85.0f, 1500.0f);
  above.me.kitCounter[0] = 0;  // no steps
  above.tick(&low);
  assert(above.last.moveY > 0 && above.pressed.empty());
  // Not while he is walking out of something.
  Rig out;
  out.setCalls(WadeCall::TwoThreeTwo, WadeCall::BodyBody, WadeCall::TwoBodyTwo,
               1);
  Enemy& far = out.foe(10, 14.0f + 98.0f, 0.0f, 1500.0f);
  out.sense.leaving = true;
  out.tick(&far);
  assert(out.last.moveX == 0);
  std::cout << "  ok: walks in for the next punch\n";
}

// The corner: between pulls when the party waits, never with something on him.
void test_CornerOnlyWhenSafe() {
  Rig lull;
  lull.sense.lull = true;
  lull.run(500.0f, nullptr);  // no call yet: worth a round
  assert(lull.pressedSlot(sCorner));

  // Fresh, with a call and a full tank: not worth it.
  Rig fresh;
  fresh.sense.lull = true;
  fresh.setCalls(WadeCall::OneOneTwo, WadeCall::BodyBody, WadeCall::TwoThreeTwo,
                 1);
  fresh.run(500.0f, nullptr);
  assert(!fresh.pressedSlot(sCorner));

  // Worn out, but a grunt is on him: no stool.
  Rig busy;
  busy.sense.lull = true;
  busy.me.kitX = 0.9f;
  busy.setGas(5.0f);
  busy.setCalls(WadeCall::OneOneTwo, WadeCall::BodyBody, WadeCall::TwoThreeTwo,
                1);
  Enemy& g = busy.foe(10, 60.0f, 0.0f);
  g.targetPlayerId = ME;
  busy.run(500.0f, &g);
  assert(!busy.pressedSlot(sCorner));

  // The party waits and he is tired: sit.
  Rig tired;
  tired.sense.lull = true;
  tired.me.kitX = 0.5f;
  tired.setCalls(WadeCall::OneOneTwo, WadeCall::BodyBody, WadeCall::TwoThreeTwo,
                 1);
  tired.run(500.0f, nullptr);
  assert(tired.pressedSlot(sCorner));

  // The party is on the move (no lull): he walks.
  Rig walking;
  walking.sense.lull = false;
  walking.run(500.0f, nullptr);
  assert(!walking.pressedSlot(sCorner));
  std::cout << "  ok: corner only when it is safe and worth it\n";
}

// On the stool: take one of the three calls, once; on the canvas: nothing.
void test_StoolAndCanvas() {
  Rig r;
  r.sense.lull = true;
  r.run(300.0f, nullptr);
  assert(r.pressedSlot(sCorner));
  r.run(2000.0f, nullptr);
  int picks = 0, picked = -1;
  bool afterCorner = false;
  for (int s : r.pressed) {
    if (s == sCorner)
      afterCorner = true;
    else if (afterCorner && (s == sQ || s == sW || s == sE)) {
      picks++;
      picked = s;
    }
  }
  assert(picks == 1);
  // 1-1-2 (the first of the three offered) over the body call and the
  // knockout call, with no tough target seen.
  assert(picked == sQ);

  Rig down;
  down.me.kitMode = WADE_DOWN_BIT;
  down.me.moveSpeed = 1.0f;
  Enemy& t = down.foe(10, 60.0f, 0.0f);
  down.run(1000.0f, &t);
  assert(down.pressed.empty());
  std::cout
      << "  ok: picks one call on the stool; presses nothing on the canvas\n";
}

// Slips a telegraphed swing, then counters with the strong punch.
void test_SlipThenCounter() {
  Rig r;
  r.setCalls(WadeCall::OneOneTwo, WadeCall::BodyBody, WadeCall::TwoThreeTwo, 1);
  Enemy& t = r.foe(10, 70.0f, 0.0f, 1500.0f);
  t.targetPlayerId = ME;
  t.state = EnemyState::Attack;
  t.windupTotalMs = 900.0f;
  t.windupMs = 900.0f;
  // 600 ms before it lands: not yet.
  t.windupMs = 600.0f;
  r.tick(&t);
  assert(!r.pressedSlot(sSlip));
  // Close to landing: slip (the GCD of whatever he threw is up by then).
  r.enemies[10].windupMs = 250.0f;
  r.me.gcdMs = 0.0f;
  r.tick(&r.enemies[10]);
  assert(r.pressedSlot(sSlip));
  // Slipped: the counter is loaded. On top, it goes on a Power Shot (max
  // damage), once the combination in hand is done (a finisher is in none).
  r.me.kitMode |= WADE_COUNTER_BIT;
  r.enemies[10].state = EnemyState::Chase;
  r.enemies[10].windupMs = 0.0f;
  r.setMomentum(50.0f);
  r.pressed.clear();
  r.rules.clear();
  r.run(1500.0f, &r.enemies[10]);
  bool countered = false;
  for (size_t i = 0; i < r.pressed.size() && !countered; i++) {
    if (r.pressed[i] != sF) continue;
    assert(r.rules[i] == "finisher: max damage (counter loaded)");
    countered = true;
  }
  assert(countered);

  // With the slip cooling he does not press it.
  Rig cooling;
  Enemy& u = cooling.foe(10, 70.0f, 0.0f, 1.0e6f);
  u.targetPlayerId = ME;
  u.state = EnemyState::Attack;
  u.windupTotalMs = 900.0f;
  u.windupMs = 250.0f;
  cooling.me.cooldownMs[sSlip] = 5000.0f;
  cooling.tick(&u);
  assert(!cooling.pressedSlot(sSlip));

  // A slow novice does not react.
  Rig novice;
  novice.sense.tactics = false;
  Enemy& v = novice.foe(10, 70.0f, 0.0f, 1.0e6f);
  v.targetPlayerId = ME;
  v.state = EnemyState::Attack;
  v.windupTotalMs = 900.0f;
  v.windupMs = 250.0f;
  novice.tick(&v);
  assert(!novice.pressedSlot(sSlip));
  std::cout << "  ok: slips a swing about to land, counters with the cross\n";
}

// Body work on a tough target stacks Worn Down, then the liver shot cashes it.
void test_LiverShotAfterStacks() {
  Rig r;
  Enemy& t = r.foe(10, 70.0f, 0.0f, 3000.0f);
  r.run(6000.0f, &t);
  int firstLiver = -1;
  for (size_t i = 0; i < r.pressed.size(); i++) {
    if (r.pressed[i] == sSE) {
      firstLiver = static_cast<int>(i);
      break;
    }
  }
  assert(firstLiver > 0);
  int body = 0;
  for (int i = 0; i < firstLiver; i++) {
    if (r.pressed[i] == sSQ || r.pressed[i] == sSW) body++;
  }
  assert(body >= 2 && "stacks before the liver shot");
  // A trash mob gets no body work.
  Rig trash;
  Enemy& g = trash.foe(10, 70.0f, 0.0f, 1200.0f);
  trash.run(3000.0f, &g);
  assert(trash.count(sSQ) + trash.count(sSW) + trash.count(sSE) == 0);
  std::cout
      << "  ok: body shots stack Worn Down, then the liver shot cashes in\n";
}

// Several in the arc: a hook, swung at the pack.
void test_HookForThePack() {
  Rig r;
  Enemy& a = r.foe(10, 70.0f, 0.0f);
  r.foe(11, 70.0f, 30.0f);
  r.foe(12, 60.0f, -30.0f);
  r.tick(&a);
  r.tick(&a);
  assert(r.pressedSlot(sE));
  Rig lone;
  Enemy& b = lone.foe(10, 70.0f, 0.0f, 1500.0f);
  lone.run(3000.0f, &b);
  assert(lone.count(sE) == 0 || lone.count(sE) < lone.count(sQ));
  std::cout << "  ok: hooks when the pack is in the arc\n";
}

// A barrage: guard, hold while it lands, let go after.
void test_GuardAgainstABarrage() {
  Rig r;
  Enemy& a = r.foe(10, 60.0f, 0.0f, 1.0e6f);
  Enemy& b = r.foe(11, 60.0f, 40.0f, 1.0e6f);
  Enemy& c = r.foe(12, 60.0f, -40.0f, 1.0e6f);
  for (Enemy* e : {&a, &b, &c}) {
    e->targetPlayerId = ME;
    e->state = EnemyState::Attack;
    e->windupTotalMs = 900.0f;
    e->windupMs = 500.0f;
  }
  r.tick(&a);
  assert(r.pressedSlot(sGuard));
  // Held while they swing.
  for (int i = 0; i < 20; i++) {
    for (auto& [id, e] : r.enemies) e.windupMs = 400.0f;
    r.tick(&a);
    assert(r.last.buttons != 0);
  }
  // They are done: he lets go.
  for (auto& [id, e] : r.enemies) {
    e.state = EnemyState::Chase;
    e.windupMs = 0.0f;
  }
  r.run(800.0f, &a);
  assert(!(r.me.kitMode & WADE_GUARD_BIT));
  std::cout << "  ok: guards a barrage, holds, lets go\n";
}

// The Final Round on a boss, not on trash.
void test_FinalRoundOnABoss() {
  Rig r;
  Enemy& boss = r.foe(10, 70.0f, 0.0f, 20000.0f);
  boss.mob = Arena::InstanceMob::BroodOverlord;
  r.run(500.0f, &boss);
  assert(r.pressedSlot(sR));
  Rig trash;
  Enemy& g = trash.foe(10, 70.0f, 0.0f, 1200.0f);
  trash.run(2000.0f, &g);
  assert(!trash.pressedSlot(sR));
  std::cout << "  ok: The Final Round on a boss only\n";
}

// Footwork to leave a telegraph.
void test_StepsOutOfDanger() {
  Rig r;
  Enemy& t = r.foe(10, 70.0f, 0.0f, 1.0e6f);
  r.sense.leaving = true;
  r.sense.leaveX = -200.0f;
  r.sense.leaveY = 0.0f;
  r.tick(&t);
  assert(r.pressedSlot(sD));
  assert(r.last.aimX < 0.0f);
  std::cout << "  ok: Footwork out of danger, toward the way out\n";
}

// The log: every tick has one reason, and every press is answered.
void test_LogAddsUp() {
  using Why = WadePilot::Why;
  auto ms = [](const Rig& r, Why why) {
    return r.pilot.log().whyMs[static_cast<size_t>(why)];
  };
  Rig r;
  r.setCalls(WadeCall::OneOneTwo, WadeCall::BodyBody, WadeCall::TwoThreeTwo, 1);
  Enemy& t = r.foe(10, 70.0f, 0.0f, 1500.0f);
  r.run(6000.0f, &t);
  const WadePilot::Log& log = r.pilot.log();
  float total = 0.0f;
  for (float v : log.whyMs) total += v;
  assert(std::abs(total - r.nowMs) < 1.0f);
  assert(ms(r, Why::Punching) > 0.0f && ms(r, Why::OutOfRange) == 0.0f);
  assert(log.presses > 0 && log.refused == 0 && log.miscounted == 0);
  assert(log.presses - log.thrown <= 1);  // the last may be unanswered
  assert(log.callsTried >= 1 && log.callsDone >= 1);
  assert(log.callsDone <= log.callsTried);
  // Too far away, on the stool: each has its own reason.
  Rig far;
  Enemy& away = far.foe(10, 600.0f, 0.0f, 1500.0f);
  far.me.kitCounter[0] = 0;
  far.run(1000.0f, &away);
  assert(ms(far, Why::OutOfRange) > 900.0f);
  Rig stool;
  Enemy& near = stool.foe(10, 70.0f, 0.0f, 1500.0f);
  stool.me.kitMode |= WADE_SITTING_BIT;
  stool.run(1000.0f, &near);
  assert(ms(stool, Why::Stool) > 900.0f);
  std::cout << "  ok: the log adds up\n";
}

}  // namespace

int main() {
  std::cout << "Wade pilot tests\n";
  test_ComboNotMash();
  test_ThrowsTheCall();
  test_PowerShotOnlyByItsRules();
  test_LiverShotOnlyByItsRules();
  test_StoolAvoidsTwoCrosses();
  test_ThrowsTheTwoCrossCalls();
  test_WalksInForTheNextPunch();
  test_CornerOnlyWhenSafe();
  test_StoolAndCanvas();
  test_SlipThenCounter();
  test_LiverShotAfterStacks();
  test_HookForThePack();
  test_GuardAgainstABarrage();
  test_FinalRoundOnABoss();
  test_FinalRoundSpendsMomentum();
  test_StepsOutOfDanger();
  test_LogAddsUp();
  std::cout << "All Wade pilot tests passed\n";
  return 0;
}
