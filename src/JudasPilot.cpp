#include "JudasPilot.h"

#include <cassert>
#include <cmath>

#include "ArenaData.h"
#include "Ground.h"
#include "config/JudasConfig.h"

namespace {

namespace J = Config::Judas;
using Arena::Tuning::JudasPhase;

constexpr int sQ = 1, sW = 2, sE = 3, sEight = 6, sInherit = 7, sR = 8,
              sD = 10, sF = 11, sUnmoved = 12, sStill = 14;
constexpr uint8_t SHIFT = InputButtons::Mobility;
constexpr uint8_t ALL_KEYS =
    InputButtons::Special | InputButtons::Secondary | InputButtons::Core |
    InputButtons::Ultimate | InputButtons::Flash | InputButtons::CoreF |
    InputButtons::Mobility;

// Worth the long casts and the ultimate.
constexpr float TOUGH_HEALTH = 2400.0f;
constexpr float ULT_HEALTH = 5000.0f;
constexpr int ULT_CROWD = 4;
// Draw this far into the bar for a late cut, just short of a full one.
constexpr float LATE_AT = 0.92f;

uint8_t keyFor(int slot) {
  switch (slot) {
  case sQ:
    return InputButtons::Special;
  case sW:
    return InputButtons::Secondary;
  case sE:
    return InputButtons::Core;
  case sR:
    return InputButtons::Ultimate;
  case sD:
    return InputButtons::Flash;
  case sF:
    return InputButtons::CoreF;
  case sEight:
    return SHIFT | InputButtons::Secondary;
  case sInherit:
    return SHIFT | InputButtons::Core;
  case sUnmoved:
    return SHIFT | InputButtons::Ultimate;
  case sStill:
    return SHIFT | InputButtons::CoreF;
  default:
    assert(false && "Judas has no such button");
    return 0;
  }
}

// A swing at him about to land: long enough off for the press to arrive.
bool swingLanding(const Player &me, const Enemy &enemy) {
  return enemy.state != EnemyState::Dead && enemy.windupMs >= 70.0f &&
         enemy.windupMs <= 320.0f && enemy.targetPlayerId == me.id;
}

// Crowds this big are worth a cut all round.
constexpr int EIGHT_CROWD = 3;

} // namespace

void JudasPilot::press(const Player &me, ClientInputPacket &input, int which,
                       const char *why) {
  const uint8_t key = keyFor(which);
  if (me.buttons & key & ~SHIFT)
    return; // still down from the last press: let it go first
  input.buttons |= key;
  rule = why;
  slot = which;
  pressed = true;
}

void JudasPilot::decide(const Player &me,
                        const std::unordered_map<uint32_t, Enemy> &enemies,
                        const Enemy *target, bool leaving, uint32_t bossId,
                        ClientInputPacket &input) {
  pressed = false;
  input.buttons &= static_cast<uint8_t>(~ALL_KEYS);
  if (target) {
    input.aimX = target->x;
    input.aimY = target->y;
  }
  const JudasPhase phase = Arena::Tuning::judasPhase(me.kitMode);
  if (phase == JudasPhase::Preparing) {
    if (me.cooldownMs[sStill] <= 0.0f) {
      for (const auto &[id, enemy] : enemies) {
        (void)id;
        if (swingLanding(me, enemy)) {
          press(me, input, sStill, "still water: a swing about to land");
          return;
        }
      }
    }
    const float at = me.kitMeter / 200.0f;
    // A hair inside the window: the press takes a tick to arrive.
    if (plan == Plan::Gold && at >= me.kitX + 0.02f)
      press(me, input, sQ, "draw: golden");
    else if (plan == Plan::Late && at >= LATE_AT)
      press(me, input, sQ, "draw: late");
    return;
  }
  if (phase != JudasPhase::Idle || !target || me.gcdMs > 0.0f ||
      me.actionLockMs > 0.0f)
    return;

  const float gap =
      std::hypot(target->x - me.x, target->y - me.y) - target->radius;
  // The cuts lie on the ground; what picks one enemy measures straight to it.
  const float ground =
      Ground::gap(me.x, me.y, target->x, target->y, target->radius);
  const bool boss = bossId != 0 && target->id == bossId;
  int near = 0, close = 0, swings = 0;
  for (const auto &[id, enemy] : enemies) {
    (void)id;
    if (enemy.state != EnemyState::Dead && !enemy.isPrisoner() && !enemy.egg &&
        !enemy.bound &&
        Ground::dist(me.x, me.y, enemy.x, enemy.y) <= J::SILENCE_RADIUS) {
      near++;
      if (Ground::dist(me.x, me.y, enemy.x, enemy.y) <= J::EIGHT_RADIUS)
        close++;
      if (swingLanding(me, enemy))
        swings++;
    }
  }
  const auto ready = [&](int which) { return me.cooldownMs[which] <= 0.0f; };

  if (!leaving && ready(sUnmoved) &&
      (swings >= 2 || (swings >= 1 && me.health < me.maxHealth * 0.5f))) {
    press(me, input, sUnmoved, "unmoved: hits coming");
    return;
  }
  if (ready(sInherit) && near >= 2 && gap <= J::INHERIT_RANGE * 0.9f &&
      target->health >= J::DRAW_DAMAGE * 4.0f) {
    press(me, input, sInherit, "inherit: others near it");
    return;
  }
  if (!leaving && ready(sR) && ground <= J::SILENCE_RADIUS * 0.6f &&
      (boss || target->health >= ULT_HEALTH || near >= ULT_CROWD)) {
    press(me, input, sR, "silence: boss or crowd");
    return;
  }
  if (target->health <= J::DRAW_DAMAGE * 1.5f && ground <= J::DRAW_RANGE) {
    press(me, input, sQ, "draw: finish");
    return;
  }
  if (!leaving && ready(sEight) && close >= EIGHT_CROWD) {
    plan = Plan::Full;
    press(me, input, sEight, "eight: cash in the crowd");
    return;
  }
  if (ready(sF) && ground <= J::SEVER_RANGE * 0.8f &&
      (boss || target->health >= TOUGH_HEALTH)) {
    plan = Plan::Full;
    press(me, input, sF, "sever: cash in");
    return;
  }
  if (ready(sE) && gap <= J::CROSSCUT_RANGE * 0.9f) {
    plan = Plan::Gold;
    press(me, input, sE, "crosscut: gold");
    return;
  }
  // Keep one charge back, and never dash while walking out of something.
  if (!leaving && me.propY >= 2.0f && gap <= J::PASSING_RANGE * 0.8f) {
    plan = Plan::Gold;
    press(me, input, sD, "passing cut: gold");
    return;
  }
  if (ground <= J::CRESCENT_RANGE * 0.8f) {
    plan = lateNext ? Plan::Late : Plan::Gold;
    lateNext = !lateNext;
    press(me, input, sW, plan == Plan::Late ? "crescent: late"
                                            : "crescent: gold");
  }
}
