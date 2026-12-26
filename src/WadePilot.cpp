#include "WadePilot.h"

#include <algorithm>
#include <cassert>
#include <cmath>
#include <iterator>

#include "ArenaData.h"
#include "CrewBrain.h"
#include "config/WadeConfig.h"

namespace {

namespace W = Config::Wade;
using Arena::Tuning::WadeCall;
using Punch = WadePilot::Punch;

constexpr uint8_t SHIFT = InputButtons::Mobility;
// Kit slots (include/ArenaData.h, the twelve-slot layout).
constexpr int sQ = 1, sW = 2, sE = 3, sSQ = 5, sSW = 6, sSE = 7, sR = 8,
              sD = 10, sF = 11, sGuard = 12, sSlip = 13, sCorner = 14;

// How long he waits to see a punch start its cooldown before he decides the
// server refused it (not enough gas, a lock).
constexpr float PENDING_MS = 120.0f;
// What counts as a tough target, worth body work and a liver shot. The
// instance's mobs run 1200 to 2800 health (a pack's grunts and casters at
// the low end, brutes and elites above 2400), then 5000+ for the big ones
// and bosses.
constexpr float TOUGH_HEALTH = 2400.0f;
// A target this big (or a boss, or four on the crew) is worth The Final
// Round.
constexpr float FINAL_ROUND_HEALTH = 5000.0f;
// A hit this close to landing is worth a slip: the window is 0.4 s, and a
// press takes a tick or two to arrive.
constexpr float SLIP_MIN_WINDUP_MS = 70.0f;
constexpr float SLIP_MAX_WINDUP_MS = 320.0f;
constexpr float GUARD_HOLD_MS = 2600.0f;
// Gas kept back for a Power Shot he means to throw (a proc waiting, or the
// momentum about to overcap).
constexpr float POWER_RESERVE = 25.0f;
// The finishers' overcap rules (first pass, not Noah's): momentum this near
// the top, Worn Down stacks with this little time left.
constexpr float OVERCAP_MOMENTUM = 90.0f;
constexpr float WORN_EXPIRING_MS = 1500.0f;
// The combination window, a little short of the kit's (1.2 s) so a press
// that arrives late still counts.
constexpr float COMBO_WINDOW_MS = 1100.0f;

float dist(float x0, float y0, float x1, float y1) {
  return std::sqrt((x1 - x0) * (x1 - x0) + (y1 - y0) * (y1 - y0));
}

// As CrewPilot's: what a pilot may swing at.
bool hostile(const Enemy& enemy) {
  if (enemy.type == Arena::EnemyKind::VenoxaridDiver &&
      enemy.dive != Enemy::Dive::Latched) {
    return false;
  }
  if (enemy.isPrisoner()) return false;
  if (enemy.bound) return false;
  if (enemy.egg) return false;
  return enemy.state != EnemyState::Dead && !Arena::isCivilian(enemy.type);
}

// As the server judges a press: the action lock holds every button.
bool slotReady(const Player& player, int slot) {
  const Arena::KitInfo* kit = Arena::kitInfo(player.characterId);
  const Arena::AbilityInfo* info =
      kit ? Arena::slotAbility(*kit, slot) : nullptr;
  return info && player.cooldownMs[slot] <= 0.0f &&
         player.actionLockMs <= 0.0f && (!info->onGcd || player.gcdMs <= 0.0f);
}

uint8_t keysFor(int slot) {
  switch (slot) {
    case sQ:
      return InputButtons::Special;
    case sW:
      return InputButtons::Secondary;
    case sE:
      return InputButtons::Core;
    case sSQ:
      return SHIFT | InputButtons::Special;
    case sSW:
      return SHIFT | InputButtons::Secondary;
    case sSE:
      return SHIFT | InputButtons::Core;
    case sR:
      return InputButtons::Ultimate;
    case sD:
      return InputButtons::Flash;
    case sF:
      return InputButtons::CoreF;
    case sGuard:
      return SHIFT | InputButtons::Ultimate;
    case sSlip:
      return SHIFT | InputButtons::Flash;
    case sCorner:
      return SHIFT | InputButtons::CoreF;
    default:
      return 0;
  }
}

int slotOf(Punch p) {
  switch (p) {
    case WadePilot::J:
      return sQ;
    case WadePilot::C:
      return sW;
    case WadePilot::H:
      return sE;
    case WadePilot::BJ:
      return sSQ;
    case WadePilot::BC:
      return sSW;
    case WadePilot::L:
      return sSE;
    default:
      return -1;
  }
}

bool isBody(Punch p) {
  return p == WadePilot::BJ || p == WadePilot::BC || p == WadePilot::L;
}

float reachOf(Punch p) {
  switch (p) {
    case WadePilot::J:
      return W::JAB_REACH;
    case WadePilot::C:
      return W::CROSS_REACH;
    case WadePilot::H:
      return W::HOOK_REACH;
    case WadePilot::BJ:
      return W::BODY_JAB_REACH;
    case WadePilot::BC:
      return W::BODY_CROSS_REACH;
    case WadePilot::L:
      return W::LIVER_REACH;
    default:
      return 0.0f;
  }
}

// The corner's calls as punch sequences: the same as the kit's (WadeKit.cpp
// callDef). A call is on his HUD, so the pilot may know what it names.
struct CallDef {
  std::array<Punch, 3> seq;
  int length;
};
CallDef callDef(WadeCall call) {
  switch (call) {
    case WadeCall::OneOneTwo:
      return {{WadePilot::J, WadePilot::J, WadePilot::C}, 3};
    case WadeCall::OneTwoThree:
      return {{WadePilot::J, WadePilot::C, WadePilot::H}, 3};
    case WadeCall::TwoThreeTwo:
      return {{WadePilot::C, WadePilot::H, WadePilot::C}, 3};
    case WadeCall::HeadBodyHead:
      return {{WadePilot::J, WadePilot::BJ, WadePilot::J}, 3};
    case WadeCall::BodyBody:
      return {{WadePilot::BJ, WadePilot::BC, WadePilot::None}, 2};
    case WadeCall::OneBodyBody:
      return {{WadePilot::J, WadePilot::BJ, WadePilot::BC}, 3};
    case WadeCall::TwoBodyTwo:
      return {{WadePilot::C, WadePilot::BJ, WadePilot::C}, 3};
    default:
      return {{WadePilot::None, WadePilot::None, WadePilot::None}, 0};
  }
}

// Gas a punch costs him now (the lean of the call).
float gasCost(Punch p, WadeCall call) {
  float g = 0.0f;
  switch (p) {
    case WadePilot::J:
      g = W::JAB_GAS * (call == WadeCall::OneTwoThree ? W::LEAN_JAB_GAS : 1.0f);
      break;
    case WadePilot::C:
      g = W::CROSS_GAS;
      break;
    case WadePilot::H:
      g = W::HOOK_GAS;
      break;
    case WadePilot::BJ:
      g = W::BODY_JAB_GAS;
      break;
    case WadePilot::BC:
      g = W::BODY_CROSS_GAS;
      break;
    case WadePilot::L:
      g = W::LIVER_GAS;
      break;
    default:
      break;
  }
  return g;
}

// Which call he takes on the stool (calls made here, for review). 1-2-3
// (cheap jabs, a wide hook) and 1-1-2 fit any fight; the body calls fit a
// tough target; 1H-1B-1H fishes for both buffs. 2-3-2 and 2-1B-2 still
// come last: that ranking was set while the Cross had a 2 s cooldown and
// they could not finish. The Cross has none now (Noah, Dec 23); the
// ranking is unchanged and left for review.
int callScore(WadeCall call, bool toughSeen) {
  switch (call) {
    case WadeCall::OneTwoThree:
      return 6;
    case WadeCall::OneOneTwo:
      return 5;
    case WadeCall::HeadBodyHead:
      return 4;
    case WadeCall::OneBodyBody:
      return toughSeen ? 7 : 4;
    case WadeCall::BodyBody:
      return toughSeen ? 8 : 3;
    case WadeCall::TwoThreeTwo:
      return 1;
    case WadeCall::TwoBodyTwo:
      return 0;
    default:
      return 0;
  }
}

const char* callName(WadeCall call) {
  switch (call) {
    case WadeCall::OneOneTwo:
      return "1-1-2";
    case WadeCall::OneTwoThree:
      return "1-2-3";
    case WadeCall::TwoThreeTwo:
      return "2-3-2";
    case WadeCall::HeadBodyHead:
      return "1H-1B-1H";
    case WadeCall::BodyBody:
      return "1B-2B";
    case WadeCall::OneBodyBody:
      return "1-1B-2B";
    case WadeCall::TwoBodyTwo:
      return "2-1B-2";
    default:
      return "none";
  }
}

// A combination as Noah writes it: 1 2 3, B for the body.
std::string seqName(const std::vector<Punch>& seq) {
  std::string out;
  for (Punch p : seq) {
    if (!out.empty()) out += "-";
    switch (p) {
      case WadePilot::J:
        out += "1";
        break;
      case WadePilot::C:
        out += "2";
        break;
      case WadePilot::H:
        out += "3";
        break;
      case WadePilot::BJ:
        out += "1B";
        break;
      case WadePilot::BC:
        out += "2B";
        break;
      default:
        out += "?";
        break;
    }
  }
  return out;
}

bool tough(const Enemy& e) { return e.maxHealth >= TOUGH_HEALTH || e.isBoss(); }

}  // namespace

int WadePilot::wornOn(uint32_t enemyId) const {
  auto it = worn.find(enemyId);
  return it == worn.end() || it->second.untilMs <= nowMs ? 0
                                                         : it->second.stacks;
}

void WadePilot::clearPlan() {
  planSeq.clear();
  planIdx = 0;
  planIsCall = false;
}

void WadePilot::dropPlan(Drop drop) {
  if (planIdx > 0) {
    (planIsCall ? counts.callDrops
                : counts.comboDrops)[static_cast<size_t>(drop)]++;
  }
  clearPlan();
}

const char* WadePilot::whyName(Why why) {
  static const char* names[] = {
      "punching", "recovering", "defending", "moving", "outOfRange", "noTarget",
      "cooldown", "gasEmpty",   "gasSaving", "stool",  "canvas",     "other"};
  static_assert(std::size(names) == static_cast<size_t>(Why::Count));
  assert(why < Why::Count);
  return names[static_cast<size_t>(why)];
}

const char* WadePilot::dropName(Drop drop) {
  static const char* names[] = {"refused", "broken", "gas",   "tooSlow",
                                "counter", "power",  "liver", "hook",
                                "guard",   "corner"};
  static_assert(std::size(names) == static_cast<size_t>(Drop::Count));
  assert(drop < Drop::Count);
  return names[static_cast<size_t>(drop)];
}

// A punch pressed: did it start its cooldown? Then it was thrown.
void WadePilot::resolvePending(
    const Player& me, const std::unordered_map<uint32_t, Enemy>& enemies) {
  if (pendingSlot < 0) return;
  // A punch went if its key started cooling, the action lock took hold, or
  // the GCD started (he presses only with the GCD clear). The Cross has no
  // cooldown of its own, so only the GCD shows it went.
  const bool started = me.cooldownMs[pendingSlot] > 0.0f ||
                       me.actionLockMs > 0.0f || me.gcdMs > 0.0f;
  if (!started) {
    if (nowMs - pendingMs > PENDING_MS) {
      pendingSlot = -1;  // refused
      counts.refused++;
      if (planIdx > 0) dropPlan(Drop::Refused);
    }
    return;
  }
  const Punch p = pendingPunch;
  counts.thrown++;
  // He presses only with the GCD clear, so a GCD running means the server
  // took it; with no cooldown and no GCD only the action lock (the free
  // jab's) can have started.
  if (me.cooldownMs[pendingSlot] <= 0.0f && me.gcdMs <= 0.0f)
    counts.miscounted++;
  history.push_back(p);
  if (history.size() > 64) history.erase(history.begin());
  if (p == L) {
    // A finisher: in no combination, so the plan carries on. With the Body
    // Cross's proc, half the stacks stay behind.
    auto it = worn.find(pendingTarget);
    if (it != worn.end()) {
      if (pendingProcs & Arena::Tuning::WADE_PROC_LIVER_HALF)
        it->second.stacks /= 2;
      else
        it->second.stacks = 0;
      if (it->second.stacks == 0) worn.erase(it);
    }
    pendingSlot = -1;
    return;
  }
  // The last punch of a called 1B-2B: two more stacks.
  const bool lastOfCall = planIsCall && planIdx + 1 == planSeq.size() &&
                          planIdx < planSeq.size() && planSeq[planIdx] == p;
  if ((p == BJ || p == BC) && enemies.count(pendingTarget)) {
    Worn& w = worn[pendingTarget];
    if (w.untilMs <= nowMs) w.stacks = 0;
    int add = p == BJ ? W::BODY_JAB_WORN : W::BODY_CROSS_WORN;
    if (p == BC && lastOfCall &&
        Arena::Tuning::wadeCall(me.propX) == WadeCall::BodyBody)
      add += W::COMBO_1B2B_WORN;
    w.stacks = std::min(W::WORN_MAX, w.stacks + add);
    w.untilMs = nowMs + W::WORN_MS;
  }
  if (!planSeq.empty() && planIdx < planSeq.size() && planSeq[planIdx] == p) {
    if (planIdx == 0) (planIsCall ? counts.callsTried : counts.combosTried)++;
    planIdx++;
    planLastMs = nowMs;
    planWindowMs = nowMs + COMBO_WINDOW_MS;
    if (planIdx >= planSeq.size()) {
      (planIsCall ? counts.callsDone : counts.combosDone)++;
      clearPlan();
    }
  } else if (!planSeq.empty()) {
    dropPlan(
        Drop::Broken);  // something else was thrown: the combination is broken
  }
  pendingSlot = -1;
}

void WadePilot::decide(const Player& me,
                       const std::unordered_map<uint32_t, Enemy>& enemies,
                       const Enemy* target, const Sense& sense, float dtMs,
                       ClientInputPacket& input) {
  nowMs += dtMs;
  pressedThisTick = false;
  resolvePending(me, enemies);
  why = Why::Other;
  choose(me, enemies, target, sense, input);
  counts.whyMs[static_cast<size_t>(why)] += dtMs;
}

void WadePilot::choose(const Player& me,
                       const std::unordered_map<uint32_t, Enemy>& enemies,
                       const Enemy* target, const Sense& sense,
                       ClientInputPacket& input) {
  using namespace Arena::Tuning;
  input.buttons = 0;

  const uint8_t mode = me.kitMode;
  const bool down = (mode & WADE_DOWN_BIT) != 0;
  const bool sitting = (mode & WADE_SITTING_BIT) != 0;
  const bool final = (mode & WADE_FINAL_BIT) != 0;
  const bool counter = (mode & WADE_COUNTER_BIT) != 0;
  const bool guarding = (mode & WADE_GUARD_BIT) != 0 || me.chargeSlot == sGuard;
  const bool spent = (mode & WADE_SPENT_BIT) != 0;
  const float gas = static_cast<float>(me.resource);
  const float momentum = wadeMomentum(me.kitMeter);
  const float fatigue = me.kitX;
  const int steps = me.kitCounter[0];
  const WadeCall call = wadeCall(me.propX);
  const bool onTop = momentum >= W::ON_TOP;
  const float hp = me.health / std::max(1.0f, me.maxHealth);
  const bool tactics = sense.tactics;

  const int procs = me.kitCounter[3];
  // Every press names its rule, for the sim's timeline.
  auto press = [&](int slot, const std::string& rule) {
    const uint8_t keys = Crew::pressKeys(me, keysFor(slot));
    input.buttons = keys;
    if (keys != 0) {
      lastSlotPressed = slot;
      lastRuleName = rule;
      pressedThisTick = true;
    }
    return keys != 0;
  };
  auto aimAt = [&](float x, float y) {
    input.aimX = x;
    input.aimY = y;
  };
  if (target) aimAt(target->x, target->y);

  // On the canvas: the ref is counting. Nothing to press, nowhere to go.
  if (down) {
    why = Why::Canvas;
    input.moveX = input.moveY = 0;
    dropPlan(Drop::Corner);
    guardHold = false;
    return;
  }
  // On the stool: take a call, then sit it out.
  if (sitting) {
    why = Why::Stool;
    input.moveX = input.moveY = 0;
    dropPlan(Drop::Corner);
    guardHold = false;
    if (wadeCall(me.propX) == WadeCall::None && tactics) {
      const bool toughSeen = nowMs - toughSeenMs <= 25000.0f;
      int best = 0, bestScore = -1;
      for (int i = 0; i < W::CALLS_OFFERED; i++) {
        const int s = callScore(wadeOffered(me.propX, i), toughSeen);
        if (s > bestScore) {
          bestScore = s;
          best = i;
        }
      }
      press(
          best == 0   ? sQ
          : best == 1 ? sW
                      : sE,
          std::string("stool: take ") + callName(wadeOffered(me.propX, best)));
    }
    return;
  }

  // The scene, as he sees it.
  std::vector<const Enemy*> foes;
  std::vector<const Enemy*> threats;  // winding up a swing on him
  bool chasedOrHit = false;           // anything on him within 400
  int aggroNear = 0;                  // anything on anyone within 700
  int packOnMe = 0;
  for (const auto& [id, e] : enemies) {
    if (!hostile(e)) continue;
    const float d = dist(me.x, me.y, e.x, e.y);
    const float edge = d - e.radius;
    if (edge <= 700.0f) foes.push_back(&e);
    if (e.targetPlayerId != 0 && d <= 700.0f) aggroNear++;
    if (e.targetPlayerId == me.id && edge <= 400.0f) chasedOrHit = true;
    if (e.targetPlayerId == me.id && edge <= 260.0f &&
        e.state == EnemyState::Attack) {
      threats.push_back(&e);
    }
    if (edge <= 120.0f) packOnMe++;
  }
  if (!threats.empty()) lastThreatMs = nowMs;
  if (target && tough(*target)) toughSeenMs = nowMs;
  const float tEdge =
      target ? dist(me.x, me.y, target->x, target->y) - target->radius : 1e9f;
  const bool pending = pendingSlot >= 0;

  // ---- Guard: held while a barrage lands; letting go unloads it ----------
  if (guardHold) {
    why = Why::Defending;
    const bool on = guarding || nowMs - guardStartMs < 250.0f;
    const bool threatened = !threats.empty() || nowMs - lastThreatMs < 350.0f;
    if (on && threatened && nowMs - guardStartMs < GUARD_HOLD_MS) {
      input.buttons = keysFor(sGuard);
      const Enemy* at = threats.empty() ? target : threats.front();
      if (at) aimAt(at->x, at->y);
      return;
    }
    guardHold = false;  // let go: the counter haymaker
    if (!threats.empty()) aimAt(threats.front()->x, threats.front()->y);
    return;
  }

  // ---- Reactions, off the plan ------------------------------------------
  if (tactics && !pending) {
    // Out of a telegraph: a step the way the walk is going, on top of it.
    if (sense.leaving && steps > 0 && gas >= W::STEP_GAS &&
        nowMs >= stepLockUntilMs && slotReady(me, sD) &&
        dist(me.x, me.y, sense.leaveX, sense.leaveY) > 50.0f) {
      why = Why::Moving;
      aimAt(sense.leaveX, sense.leaveY);
      if (press(sD, "footwork: out of a telegraph")) {
        stepLockUntilMs = nowMs + 450.0f;
        extendWindow();
      }
      return;
    }
    // A barrage (several on him) or a heavy blow with the slip cooling:
    // shell up. Not while there is nothing to shell against.
    int soon = 0;
    bool heavy = false;
    bool bigThreat = false;  // a hit from something that hits hard
    for (const Enemy* t : threats) {
      if (t->windupMs <= 600.0f) {
        soon++;
        if (tough(*t)) bigThreat = true;
      }
      if (t->heavyBlow || t->isBoss()) heavy = true;
    }
    const bool slipReady = slotReady(me, sSlip) && nowMs >= slipLockUntilMs;
    if (soon > 0 && slotReady(me, sGuard) && gas >= 1.0f &&
        nowMs >= pressLockUntilMs &&
        (soon >= 3 || (soon >= 2 && hp < 0.6f) || (heavy && !slipReady) ||
         (!slipReady && (hp < 0.6f || bigThreat)))) {
      why = Why::Defending;
      aimAt(threats.front()->x, threats.front()->y);
      if (press(sGuard, "guard: a barrage or a big hit")) {
        guardHold = true;
        guardStartMs = nowMs;
        dropPlan(Drop::Guard);
      }
      return;
    }
    // A swing about to land: slip it, and the next punch is a counter.
    if (slipReady && !counter) {
      for (const Enemy* t : threats) {
        if (t->windupMs >= SLIP_MIN_WINDUP_MS &&
            t->windupMs <= SLIP_MAX_WINDUP_MS) {
          why = Why::Defending;
          if (press(sSlip, "slip: a swing about to land"))
            slipLockUntilMs = nowMs + 500.0f;
          return;
        }
      }
    }
  }

  // ---- The corner --------------------------------------------------------
  if (tactics && !pending && slotReady(me, sCorner) &&
      nowMs >= pressLockUntilMs) {
    bool sit = false;
    const char* rule = "";
    const bool engaged =
        aggroNear > 0 || (target && target->targetPlayerId != 0);
    if (!engaged) {
      // Between pulls, with the party waiting for the tank: reset the
      // round, and take a call (he starts with none).
      const bool worth =
          wadeTaken(me.propX) == 0 || fatigue >= 0.25f || gas < 50.0f || spent;
      sit = sense.lull && worth;
      rule = "corner: between pulls";
    } else {
      // In a fight: only when he is spent or empty and nothing is on him.
      const bool bad = spent || (fatigue >= 0.7f && gas < 30.0f) ||
                       (fatigue >= 0.4f && gas < 12.0f);
      sit = bad && !chasedOrHit && threats.empty() && !sense.leaving;
      rule = "corner: spent or empty, nothing on him";
    }
    if (sit) {
      why = Why::Stool;
      if (press(sCorner, rule)) pressLockUntilMs = nowMs + 400.0f;
      dropPlan(Drop::Corner);
      return;
    }
  }

  if (!target || pending) {
    why = target ? Why::Recovering : Why::NoTarget;
    return;
  }

  // ---- Offence -----------------------------------------------------------
  const Enemy& t = *target;
  const bool isTough = tough(t);
  const bool bossy = t.isBoss() || t.id == sense.bossId;
  auto reachOK = [&](Punch p) { return tEdge <= reachOf(p) - 6.0f; };
  auto canThrow = [&](Punch p) {
    return slotReady(me, slotOf(p)) && gas >= gasCost(p, call);
  };
  // In reach with nothing pressed: short of `need` gas (can he pay for even
  // the punch `next`?), locked, or waiting on a cooldown.
  auto idleWhy = [&](Punch next, float need) {
    if (gas < gasCost(next, call)) return Why::GasEmpty;
    if (gas < need) return Why::GasSaving;
    if (me.actionLockMs > 0.0f) return Why::Recovering;
    if (!reachOK(next)) return Why::OutOfRange;
    return Why::Cooldown;
  };
  auto throwAt = [&](Punch p, float ax, float ay, const std::string& rule) {
    aimAt(ax, ay);
    if (!press(slotOf(p), rule)) return false;
    why = Why::Punching;
    counts.presses++;
    pendingSlot = slotOf(p);
    pendingPunch = p;
    pendingTarget = t.id;
    pendingMs = nowMs;
    pendingProcs = procs;
    return true;
  };

  // Too far to punch: step in if the gap is wide and he has charges, else
  // let the walk close it (the free jab keeps going meanwhile).
  if (tEdge > 112.0f) {
    why = sense.leaving ? Why::Moving : Why::OutOfRange;
    if (tactics && tEdge > 150.0f && tEdge < 450.0f && steps >= 2 &&
        gas >= 30.0f && nowMs >= stepLockUntilMs && slotReady(me, sD) &&
        t.targetPlayerId != 0 && !sense.leaving) {
      const float reach = std::min(110.0f, tEdge - 40.0f);
      const float d = std::max(1.0f, dist(me.x, me.y, t.x, t.y));
      aimAt(me.x + (t.x - me.x) / d * reach, me.y + (t.y - me.y) / d * reach);
      if (press(sD, "footwork: close the gap"))
        stepLockUntilMs = nowMs + 450.0f;
    }
    return;
  }

  // The Final Round, a damage window (Noah, Dec 24: halved cooldowns and
  // GCD, so the same rotation twice as fast): on a boss, a big target, or a
  // pack of four or more on the crew, never while spent.
  int packNear = 0;
  for (const Enemy* e : foes) {
    if (e->targetPlayerId != 0 && dist(me.x, me.y, e->x, e->y) <= 350.0f)
      packNear++;
  }
  if (tactics && !final && !spent && slotReady(me, sR) &&
      nowMs >= pressLockUntilMs && tEdge <= 100.0f &&
      (bossy || packNear >= 4 || t.maxHealth >= FINAL_ROUND_HEALTH)) {
    if (press(sR,
              "final round: a damage window (boss, big pack or big target)"))
      pressLockUntilMs = nowMs + 400.0f;
    return;
  }

  // Who is in a hook's arc, and which way to swing it.
  int hookCount = 0;
  float hookX = t.x, hookY = t.y;
  for (const Enemy* f : foes) {
    const float fd = std::max(1.0f, dist(me.x, me.y, f->x, f->y));
    if (fd - f->radius > W::HOOK_REACH - 6.0f) continue;
    const float dx = (f->x - me.x) / fd, dy = (f->y - me.y) / fd;
    int count = 0;
    for (const Enemy* g : foes) {
      const float gd = std::max(1.0f, dist(me.x, me.y, g->x, g->y));
      if (gd - g->radius > W::HOOK_REACH - 6.0f) continue;
      const float cosA = ((g->x - me.x) * dx + (g->y - me.y) * dy) / gd;
      const float angle =
          std::acos(std::clamp(cosA, -1.0f, 1.0f)) - std::atan2(g->radius, gd);
      if (angle <= W::HOOK_ARC_DEGREES * 0.5f * 3.14159265f / 180.0f) count++;
    }
    if (count > hookCount) {
      hookCount = count;
      hookX = f->x;
      hookY = f->y;
    }
  }

  const int worn_ = wornOn(t.id);
  const bool midPlan = !planSeq.empty() && planIdx > 0 && nowMs <= planWindowMs;
  const std::string planName = seqName(planSeq);

  // ---- The finishers: only on a proc, for max damage, or against
  // overcapping (Noah, Dec 23). In the middle of a combination only the
  // overcap rules for stacks fire; the rest wait for it to finish.
  using Arena::Tuning::WADE_PROC_LIVER_HALF;
  using Arena::Tuning::WADE_PROC_LIVER_HARD;
  using Arena::Tuning::WADE_PROC_POWER_FREE;
  using Arena::Tuning::WADE_PROC_POWER_HARD;
  const bool freeShot = (procs & WADE_PROC_POWER_FREE) != 0;
  const bool powerProc =
      (procs & (WADE_PROC_POWER_HARD | WADE_PROC_POWER_FREE)) != 0;
  const bool powerOK = (onTop || freeShot) && slotReady(me, sF) &&
                       gas >= W::POWER_GAS && tEdge <= W::POWER_REACH - 6.0f;
  if (powerOK && !midPlan) {
    const char* rule = nullptr;
    if (powerProc && (onTop || freeShot))
      rule = "finisher: proc";
    else if (counter && onTop)
      rule = "finisher: max damage (counter loaded)";
    else if (momentum >= OVERCAP_MOMENTUM)
      rule = "finisher: overcap (momentum)";
    else if (final && onTop)
      // In the window the Power Shot is back in 3 s: spend the momentum
      // down rather than bank it.
      rule = "finisher: final round, spend the momentum";
    if (rule) {
      aimAt(t.x, t.y);
      if (press(sF, rule)) {
        why = Why::Punching;
        counts.presses++;
        pressLockUntilMs = nowMs + 300.0f;
      }
      return;
    }
  }
  float wornLeft = 0.0f;
  {
    auto it = worn.find(t.id);
    if (it != worn.end()) wornLeft = it->second.untilMs - nowMs;
  }
  // What the call's next body shot would put on: more than the cap wastes
  // stacks.
  int nextAdds = 0;
  {
    // One CallDef: each callDef() call returns its own array, so taking
    // begin() from one and begin() + length from another made a garbage
    // range (std::length_error from the vector constructor).
    const CallDef def = callDef(call);
    assert(def.length >= 0 && def.length <= static_cast<int>(def.seq.size()));
    const std::vector<Punch> callSeq(def.seq.begin(),
                                     def.seq.begin() + def.length);
    const std::vector<Punch>& seq = midPlan ? planSeq : callSeq;
    const size_t at = midPlan ? planIdx : 0;
    if (at < seq.size()) {
      if (seq[at] == BJ) nextAdds = W::BODY_JAB_WORN;
      if (seq[at] == BC) {
        nextAdds = W::BODY_CROSS_WORN;
        if (call == WadeCall::BodyBody && at + 1 == seq.size())
          nextAdds += W::COMBO_1B2B_WORN;
      }
    }
  }
  if (canThrow(L) && reachOK(L) && worn_ > 0) {
    const bool liverProc =
        (procs & (WADE_PROC_LIVER_HARD | WADE_PROC_LIVER_HALF)) != 0;
    const char* rule = nullptr;
    if (wornLeft < WORN_EXPIRING_MS)
      rule = "finisher: overcap (stacks expiring)";
    else if (nextAdds > 0 && worn_ + nextAdds > W::WORN_MAX)
      rule = "finisher: overcap (stacks piling up)";
    else if (!midPlan && liverProc)
      rule = "finisher: proc";
    else if (!midPlan && worn_ >= W::WORN_MAX)
      rule = "finisher: max damage (5 stacks)";
    if (rule) {
      throwAt(L, t.x, t.y, rule);
      return;
    }
  }
  // The pack is in the arc: a hook.
  if (hookCount >= 3 || (hookCount >= 2 && gas >= 70.0f)) {
    if (canThrow(H) && !(planIdx > 0 && planIsCall && planSeq[planIdx] != H)) {
      const bool next =
          planIdx > 0 && planIdx < planSeq.size() && planSeq[planIdx] == H;
      if (!next) dropPlan(Drop::Hook);
      throwAt(H, hookX, hookY,
              next ? "combo: " + planName : "hook: the pack in the arc");
      return;
    }
  }

  // ---- A combination ------------------------------------------------------
  if (!tactics) {
    // A novice: the odd jab or cross when he can, no plan.
    why = idleWhy(J, 60.0f);
    if (canThrow(C) && reachOK(C) && gas >= 40.0f)
      throwAt(C, t.x, t.y, "novice: a cross");
    else if (canThrow(J) && reachOK(J) && gas >= 60.0f)
      throwAt(J, t.x, t.y, "novice: a jab");
    return;
  }
  if (planIdx > 0 && nowMs > planWindowMs) dropPlan(Drop::TooSlow);
  if (!planSeq.empty() && planIdx > 0) {
    // In the middle of one: the next punch, or a step to keep it alive.
    const Punch next = planSeq[planIdx];
    const int slot = slotOf(next);
    const float cd = me.cooldownMs[slot];
    const float windowLeft = planWindowMs - nowMs;
    why = idleWhy(next, 0.0f);
    const std::string rule =
        "combo: " + planName + (planIsCall ? " (the call)" : " (no call yet)");
    if (canThrow(next) && reachOK(next)) {
      if (next == H)
        throwAt(H, hookCount > 0 ? hookX : t.x, hookCount > 0 ? hookY : t.y,
                rule);
      else
        throwAt(next, t.x, t.y, rule);
    } else if (gas >= gasCost(next, call) && cd > 0.0f &&
               cd <= windowLeft - 50.0f) {
      // Cooling, and it will be ready inside the window: wait for it.
    } else if (gas >= gasCost(next, call) && cd > 0.0f && steps > 0 &&
               nowMs >= stepLockUntilMs && windowLeft <= 300.0f &&
               cd <= windowLeft + 450.0f && slotReady(me, sD)) {
      // Footwork between punches keeps the combination alive.
      const float d = std::max(1.0f, dist(me.x, me.y, t.x, t.y));
      aimAt(me.x + (t.x - me.x) / d * 35.0f, me.y + (t.y - me.y) / d * 35.0f);
      if (press(sD, "footwork: keep the combo alive")) {
        stepLockUntilMs = nowMs + 450.0f;
        extendWindow();
      }
    } else if (windowLeft <= 0.0f || cd > windowLeft + 450.0f ||
               gas < gasCost(next, call)) {
      dropPlan(gas < gasCost(next, call) ? Drop::Gas : Drop::TooSlow);
    }
    return;
  }

  // Start one. The corner's call is the filler; before the first corner (no
  // call yet), a real combination. Neither has a finisher in it.
  std::vector<Punch> seq;
  bool isCall = false;
  const CallDef def = callDef(call);
  if (def.length > 0) {
    seq.assign(def.seq.begin(), def.seq.begin() + def.length);
    isCall = true;
  }
  if (seq.empty()) {
    if (isTough)
      seq = {BJ, BC};
    else if (packOnMe >= 2)
      seq = {J, C, H};
    else
      seq = (defaultRotation++ % 2 == 0) ? std::vector<Punch>{J, C}
                                         : std::vector<Punch>{J, J, C};
  }
  // Can he throw all of it? Gas for every punch (and the Power Shot kept
  // back while on top); the later punches' cooldowns ready by the time he
  // gets to them.
  float need = 0.0f;
  bool ok = true;
  for (size_t i = 0; i < seq.size(); i++) {
    need += gasCost(seq[i], call);
    const int slot = slotOf(seq[i]);
    const float cd = me.cooldownMs[slot];
    if (i == 0 ? !(canThrow(seq[i]) && reachOK(seq[i]))
               : cd > static_cast<float>(i) * 450.0f + 150.0f) {
      ok = false;
    }
  }
  // Gas kept back for a Power Shot he means to throw soon.
  const bool powerSoon = (powerProc && (onTop || freeShot)) ||
                         (final && onTop) || momentum >= OVERCAP_MOMENTUM;
  const float reserve =
      (powerSoon && me.cooldownMs[sF] < 2500.0f) ? POWER_RESERVE : 0.0f;
  if (!ok || gas < need + reserve) {  // the free jab does the work
    why = idleWhy(seq[0], need + reserve);
    return;
  }
  // The plan counts from the first punch seen thrown (resolvePending); if
  // the press is refused it is cleared there.
  planSeq = seq;
  planIdx = 0;
  planIsCall = isCall;
  planWindowMs = nowMs + COMBO_WINDOW_MS;
  const Punch first = seq[0];
  const std::string rule =
      "combo: " + seqName(seq) + (isCall ? " (the call)" : " (no call yet)");
  const bool sent = first == H ? throwAt(H, hookCount > 0 ? hookX : t.x,
                                         hookCount > 0 ? hookY : t.y, rule)
                               : throwAt(first, t.x, t.y, rule);
  if (!sent) clearPlan();
}

void WadePilot::extendWindow() {
  // A step keeps the combination alive: a punch within 0.4 s of it counts.
  planWindowMs = std::max(planWindowMs,
                          nowMs + W::STEP_MS + W::COMBO_STEP_GRACE_MS - 50.0f);
}
