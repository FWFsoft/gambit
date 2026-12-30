// Wade, the Boxer (Striker): docs/design/wade-kit.md. Numbers in
// include/config/WadeConfig.h.
//
// One rhythm: a round starts fresh, he fades as it runs long, and going to
// the corner ends it and resets him. Gas, fatigue and momentum all hang on
// that round clock.
//
// Kits are shared per character type, so his state lives in `state`, keyed
// by his player id, and is mirrored each tick into the replicated fields
// (Arena::Tuning::WADE_*): gas in resource, momentum + 100 in kitMeter,
// fatigue in kitX, the round in kitY, the corner's calls in propX, and what
// the mode is counting in propY.
//
// Noah's Dec 23 design: Liver Shot and Power Shot are finishers, off every
// combination; Jab, Cross, Body Jab and Body Cross roll procs that feed them;
// and the corner offers seven combos, each with its own reward on its last
// punch. Every number of it is a first pass, not Noah's (WadeConfig.h).

#include <algorithm>
#include <array>
#include <cassert>
#include <cmath>
#include <cstdio>
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

#include "AbilitySystem.h"
#include "EffectManager.h"
#include "EnemySystem.h"
#include "Ground.h"
#include "HealthLedger.h"
#include "config/WadeConfig.h"

namespace {

namespace W = Config::Wade;
using Arena::WadeMoment;
using Arena::Tuning::WadeCall;

float dist(float x0, float y0, float x1, float y1) {
  return std::sqrt((x1 - x0) * (x1 - x0) + (y1 - y0) * (y1 - y0));
}

// The punches, as a combination remembers them.
enum Punch : uint8_t { None = 0, J, C, H, BJ, BC, L };

bool isHead(Punch p) { return p == J || p == C || p == H; }

// A punch's name in the sim's kit counts (None: the Power Shot).
const char* punchKey(Punch p) {
  switch (p) {
    case J:
      return "jab";
    case C:
      return "cross";
    case H:
      return "hook";
    case BJ:
      return "bodyJab";
    case BC:
      return "bodyCross";
    case L:
      return "liver";
    default:
      return "power";
  }
}

// The corner's calls as punch sequences (Arena::Tuning::wadeCallDef, the
// table the client draws from). Punch and WadePunch share their values.
static_assert(J == static_cast<int>(Arena::Tuning::WadePunch::Jab) &&
              C == static_cast<int>(Arena::Tuning::WadePunch::Cross) &&
              H == static_cast<int>(Arena::Tuning::WadePunch::Hook) &&
              BJ == static_cast<int>(Arena::Tuning::WadePunch::BodyJab) &&
              BC == static_cast<int>(Arena::Tuning::WadePunch::BodyCross));
struct CallDef {
  std::array<Punch, 3> seq;
  int length;
};
CallDef callDef(WadeCall call) {
  const Arena::Tuning::WadeCallDef def = Arena::Tuning::wadeCallDef(call);
  CallDef out{{None, None, None}, def.length};
  for (int i = 0; i < 3; i++) out.seq[i] = static_cast<Punch>(def.seq[i]);
  return out;
}

// The name the sim's counters use for a call ("combo.completed.1-1-2").
const char* callKey(WadeCall call) {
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

// 1-1-2, 1H-1B-1H and 1-1B-2B: one family on the corner's offer.
bool inFamily(WadeCall call) {
  return call == WadeCall::OneOneTwo || call == WadeCall::HeadBodyHead ||
         call == WadeCall::OneBodyBody;
}

// Real boxing combinations: they pay a little momentum even when they are
// not the call. Mashing one punch is not one of them, and the finishers
// (Liver Shot, Power Shot) are in none.
const std::vector<std::vector<Punch>>& realCombos() {
  static const std::vector<std::vector<Punch>> combos = {
      {J, C}, {J, C, H}, {J, J, C}, {C, H, C}, {BJ, H}, {BC, H}, {BJ, C}};
  return combos;
}

bool endsWith(const std::vector<Punch>& seq, const Punch* tail, int n) {
  if (static_cast<int>(seq.size()) < n) return false;
  for (int i = 0; i < n; i++) {
    if (seq[seq.size() - n + i] != tail[i]) return false;
  }
  return true;
}

class WadeKit : public Kit {
 public:
  static constexpr int Q = 1, Wk = 2, E = 3, SQ = 5, SW = 6, SE = 7;
  static constexpr int ULT = 8, D = 10, F = 11, SR = 12, SD = 13, SF = 14;

  // How long the client is told that the call has just landed.
  static constexpr float CALL_DONE_SHOWN_MS = 500.0f;

  struct Worn {
    int stacks = 0;
    float untilMs = 0.0f;
  };

  struct State {
    // Planted (kitAnchored) from a punch's press to its contact. Not a dash
    // (forcedMs), so a key pressed during the wind-up is still buffered.
    float plantedMs = 0.0f;
    uint32_t pawCast = 0;  // the latest paw, so a newer one or a punch cancels it
    // A pressed punch's whole take, follow-through included. His auto (off
    // the GCD) waits for it, so it never cuts the animation off (Noah,
    // 2026-12-29: moves off the GCD do not animation cancel).
    float motionMs = 0.0f;
    float gas = W::GAS_MAX;
    float momentum = 0.0f;
    int round = 1;
    float roundClockMs = 0.0f;  // combat time this round
    float lastCombatMs = -1e9f;
    bool spent = false;    // after The Final Round, until the corner
    float finalMs = 0.0f;  // The Final Round left
    float bellMs = 0.0f;   // the speed burst after the bell
    // The combination in progress: the punches landed, in order. It has no
    // timer; it ends when it completes or he goes to the corner.
    std::vector<Punch> seq;
    // The corner's calls: three offered, one taken (0 none, 1-3).
    std::array<WadeCall, 3> offered{WadeCall::None, WadeCall::None,
                                    WadeCall::None};
    int taken = 0;
    std::unordered_map<uint32_t, Worn> worn;
    // Which enemies carry the mirror of it (showWorn).
    std::vector<uint32_t> wornShown;
    // Counts down after the call lands, so the client can flash it.
    float callDoneMs = 0.0f;
    uint32_t lastTarget = 0;  // the enemy he last punched
    // Procs waiting for their finisher (Arena::Tuning::WADE_PROC_* bits),
    // and the corner combos' buff stacks, until the corner.
    int procs = 0;
    int headStacks = 0, bodyStacks = 0;
    int stepCharges = W::STEP_CHARGES;
    float stepRechargeMs = 0.0f;
    float slipMs = 0.0f;
    float slippedMs = 0.0f;  // stopped on a slipped blow: nothing hits him
    float counterMs = 0.0f;
    bool rearHook = false;
    // Q W E's cooldowns as of the last tick: a call taken on the stool
    // leaves them as they were.
    std::array<float, 3> punchCooldown{};
    // On the stool.
    bool sitting = false;
    int ticksLeft = 0, ticksLanded = 0;
    float tickMs = 0.0f;
    // Guard.
    bool guarding = false;
    float soaked = 0.0f;
    uint32_t clinchOn = 0;
    // Beat the Count.
    bool down = false;
    float countMs = 0.0f;
    float countCooldownMs = 0.0f;
  };

  // ---- casts ----------------------------------------------------------------
  void cast(AbilityContext& ctx, int slot) override {
    AbilitySystem& sys = ctx.sys;
    Player& self = ctx.self;
    State& s = of(self);
    if (s.sitting && (slot == Q || slot == Wk || slot == E)) {
      // Taking a call is not a punch: the key's cooldown stays as it was.
      takeCall(sys, self, s, slot - Q + 1);
      self.cooldownMs[slot] = s.punchCooldown[slot - Q];
      self.castVariant = Arena::WadeForm::PickCall;
      return;
    }
    switch (slot) {
      case 0:
        paw(sys, self, s);
        break;
      case Q:
        punch(ctx, s, J);
        break;
      case Wk:
        punch(ctx, s, C);
        break;
      case E:
        hook(ctx, s);
        break;
      case SQ:
        punch(ctx, s, BJ);
        break;
      case SW:
        punch(ctx, s, BC);
        break;
      case SE:
        punch(ctx, s, L);
        break;
      case F:
        powerShot(sys, self, s, ctx.dirX, ctx.dirY);
        break;
      case D:
        step(ctx, s);
        break;
      case SD:
        slip(sys, self, s);
        break;
      case SF:
        sit(sys, self, s);
        break;
      case SR:
        releaseGuard(sys, self, s, ctx.dirX, ctx.dirY);
        break;
      case ULT:
        finalRound(sys, self, s);
        break;
      default:
        break;
    }
    // A tired fighter's punches come slower.
    if (slot != SR && slot != SF && slot != ULT && slot != SD) {
      const float slow = 1.0f - W::FATIGUE_SPEED_CUT * fatigue(s);
      self.cooldownMs[slot] /= slow;
    }
    // A punch's hit opens the next one (it cuts the follow-through off).
    const bool pressedPunch = slot == Q || slot == Wk || slot == E ||
                              slot == SQ || slot == SW || slot == SE ||
                              slot == F;
    if (pressedPunch) {
      const float toHitMs =
          Arena::wadeContactMs(self.castVariant, s.finalMs > 0.0f);
      assert(toHitMs > 0.0f);
      self.gcdMs = toHitMs;
      s.motionMs = Arena::wadePunchMs(self.castVariant, s.finalMs > 0.0f);
    }
    // The head and body forms of a punch share a cooldown, except the
    // Cross, which has none (Noah, Dec 23): the Body Cross keeps its own
    // and neither one touches the other's.
    // The Final Round (Noah, Dec 24): his cooldowns and GCD are halved.
    if (s.finalMs > 0.0f) {
      if (slot != ULT && slot != 0)
        self.cooldownMs[slot] *= W::FINAL_ROUND_COOLDOWN_SCALE;
      if (!pressedPunch) self.gcdMs *= W::FINAL_ROUND_GCD_SCALE;
    }
    const int pair = partner(slot);
    if (pair >= 0) self.cooldownMs[pair] = self.cooldownMs[slot];
  }

  float pressBufferMs() const override { return W::PRESS_BUFFER_MS; }

  // A punch faces its target, not the cursor.
  bool aimAtTarget(AbilitySystem& sys, const Player& self, int slot, float& x,
                   float& y) override {
    const State& s = of(self);
    const float reach = targetReach(slot);
    if (s.sitting || reach <= 0.0f) return false;
    const Enemy* target = punchTarget(sys, self, s, reach);
    if (!target) return false;
    x = target->x;
    y = target->y;
    return true;
  }

  bool canCast(AbilitySystem& sys, const Player& self, int slot) override {
    const State& s = of(self);
    if (!canPay(s, slot)) return false;
    // The auto waits for a pressed punch to finish its motion; it goes in the
    // same tick the next punch may, so it never cuts one off.
    if (slot == 0 && s.motionMs > 0.0f) return false;
    const float reach = targetReach(slot);
    if (s.sitting || reach <= 0.0f || punchTarget(sys, self, s, reach))
      return true;
    // Nobody to punch: say so, and spend nothing. The combination stands.
    GameEventPacket denied;
    denied.kind = GameEventKind::CannotCast;
    denied.sourceId = self.id;
    denied.x = self.x;
    denied.y = self.y;
    denied.param = static_cast<uint8_t>(slot);
    sys.emit(denied);
    sys.kitNote(self.id, "punch.noTarget");
    return false;
  }

  // Is he free to, and has he the gas, momentum or charge for it?
  static bool canPay(const State& s, int slot) {
    if (s.down) return false;
    if (s.sitting) return slot == Q || slot == Wk || slot == E;
    if (s.guarding && slot != D && slot != SR) return false;
    switch (slot) {
      case Q:
        return s.gas >= gasFor(s, J);
      case Wk:
        return s.gas >= gasFor(s, C);
      case E:
        return s.gas >= gasFor(s, H);
      case SQ:
        return s.gas >= gasFor(s, BJ);
      case SW:
        return s.gas >= gasFor(s, BC);
      case SE:
        return s.gas >= gasFor(s, L);
      case F:
        // The Cross's proc makes it free: no momentum to pay, so no gate.
        return (s.momentum >= W::ON_TOP ||
                (s.procs & Arena::Tuning::WADE_PROC_POWER_FREE)) &&
               s.gas >= W::POWER_GAS;
      case D:
        return s.stepCharges > 0 && s.gas >= W::STEP_GAS;
      default:
        return true;
    }
  }

  // On the stool, Q W E take a call whatever their cooldowns.
  bool canRecast(const Player& self, int slot) const override {
    const State* sp = peek(self);
    return sp && sp->sitting && (slot == Q || slot == Wk || slot == E);
  }

  bool castsDuringChannel(const Player& self, int channelSlot,
                          int slot) const override {
    (void)self;
    // Footwork moves the shell.
    return channelSlot == SR && slot == D;
  }

  // ---- Guard (held) ---------------------------------------------------------
  void chargeTick(AbilityContext& ctx, int slot, float dtMs) override {
    if (slot != SR) return;
    AbilitySystem& sys = ctx.sys;
    Player& self = ctx.self;
    State& s = of(self);
    if (!s.guarding) {
      s.guarding = true;
      s.soaked = 0.0f;
      self.castVariant = Arena::WadeForm::Guard;
    }
    // Up against one enemy (not a boss): a clinch.
    s.clinchOn = 0;
    Enemy* close = nullptr;
    int near = 0;
    sys.enemiesNear(self.x, self.y, W::CLINCH_REACH + 30.0f, [&](Enemy& enemy) {
      if (dist(self.x, self.y, enemy.x, enemy.y) - enemy.radius <=
          W::CLINCH_REACH) {
        near++;
        close = &enemy;
      }
    });
    if (near == 1 && close && !close->isBoss() &&
        close->type != Arena::EnemyKind::Boss) {
      s.clinchOn = close->id;
      sys.applyToEnemy(*close, EffectType::Grappled, 1, self.id, 250.0f);
      s.gas =
          std::min(W::GAS_MAX, s.gas + W::CLINCH_GAS_PER_S * dtMs / 1000.0f);
    } else {
      s.gas = std::max(0.0f, s.gas - W::GUARD_GAS_PER_S * dtMs / 1000.0f);
    }
    // Up to 3 s, or until the gas runs out: then he lets go.
    if (self.chargeMs >= W::GUARD_MAX_MS || s.gas <= 0.0f) {
      self.chargeSlot = -1;
      self.cooldownMs[SR] =
          W::GUARD_COOLDOWN_MS *
          (s.finalMs > 0.0f ? W::FINAL_ROUND_COOLDOWN_SCALE : 1.0f);
      releaseGuard(sys, self, s, ctx.dirX, ctx.dirY);
    }
  }

  // ---- damage in and out ------------------------------------------------
  float onTakeDamage(AbilitySystem& sys, Player& self, float damage,
                     uint32_t sourceEnemyId) override {
    State& s = of(self);
    if (s.down) return 0.0f;
    if (s.slippedMs > 0.0f && sourceEnemyId != 0) return 0.0f;
    if (s.slipMs > 0.0f && sourceEnemyId != 0) {
      // Slipped it: no damage, the cooldown back, the counter loaded.
      s.slipMs = 0.0f;
      s.slippedMs = W::SLIP_HOLD_MS;
      s.counterMs = W::COUNTER_WINDOW_MS + W::SLIP_HOLD_MS;
      self.cooldownMs[SD] = 0.0f;
      sys.noteGuardSlot(SD);
      sys.creditDodge(self, damage);
      sys.fxRing(self.x, self.y, 34.0f, VfxTheme::Steel, self.id,
                 moment(WadeMoment::Slipped));
      if (Enemy* from = sys.findEnemy(sourceEnemyId)) {
        sys.holdHit(self, *from, W::SLIP_HOLD_MS, false);
      }
      sys.kitNote(self.id, "slip.slipped");
      return 0.0f;
    }
    s.lastCombatMs = sys.nowMs();
    float taken = damage * (1.0f + W::FATIGUE_DAMAGE_TAKEN * fatigue(s));
    if (s.guarding && sourceEnemyId != 0) {
      if (Enemy* from = sys.findEnemy(sourceEnemyId)) {
        if (inFront(self, from->x, from->y)) {
          const float block = std::min(
              0.9f, (backFoot(s) ? W::GUARD_BLOCK_BACK_FOOT : W::GUARD_BLOCK) +
                        (call(s) == WadeCall::OneOneTwo ? W::LEAN_HANDS_UP_BLOCK
                                                        : 0.0f));
          const float soaked = taken * block;
          s.soaked += soaked;
          taken -= soaked;
          sys.noteGuardSlot(SR);
        }
      }
    }
    // Every 5% of his health a hit takes swings the momentum back.
    if (taken > 0.0f) {
      const float share = taken / std::max(1.0f, self.maxHealth);
      addMomentum(s, -W::MOMENTUM_HIT_PER_5PCT * (share / 0.05f));
    }
    // On the stool: each hit costs him the next tick.
    if (s.sitting && taken > 0.0f && s.ticksLeft > 0) {
      s.ticksLeft--;
      sys.kitNote(self.id, "corner.ticksLost");
    }
    return taken;
  }

  void onDealDamage(AbilitySystem& sys, Player& self, Enemy& enemy,
                    float damage, uint32_t flags) override {
    (void)damage;
    (void)flags;
    State& s = of(self);
    s.lastCombatMs = sys.nowMs();
    if (enemy.state == EnemyState::Dead || enemy.health <= 0.0f) {
      knockout(sys, self, s);
    }
  }

  // ---- Beat the Count -----------------------------------------------------
  bool onLethal(AbilitySystem& sys, Player& self) override {
    State& s = of(self);
    if (s.down) return true;  // already counting: nothing gets through
    if (s.countCooldownMs > 0.0f) return false;
    s.down = true;
    s.countMs = 0.0f;
    s.countCooldownMs = W::COUNT_COOLDOWN_MS;
    s.sitting = false;
    s.guarding = false;
    if (s.finalMs > 0.0f) sys.kitSpan(self.id, ULT, false, "knocked down");
    s.finalMs = 0.0f;
    self.chargeSlot = -1;
    self.intangibleMs = std::max(self.intangibleMs, W::COUNT_MS + 500.0f);
    self.hiddenMs = std::max(self.hiddenMs, W::COUNT_MS + 500.0f);
    self.forcedVx = self.forcedVy = 0.0f;
    sys.fxBurst(self.x, self.y, 70.0f, VfxTheme::Steel, self.id,
                moment(WadeMoment::Down));
    sys.kitNote(self.id, "count.knockdowns");
    sys.kitSpan(self.id, -1, true, "Beat the Count");
    return true;
  }

  // Twice as fast in The Final Round, the freeze of a hit included.
  float hitStopMs(const Player& self, float ms) const override {
    namespace F = Arena::WadeForm;
    switch (self.castVariant) {
      case F::Jab:
      case F::BodyJab:
        return W::JAB_HITSTOP_MS;
      case F::Cross:
      case F::BodyCross:
        return W::CROSS_HITSTOP_MS;
      case F::LeadHook:
      case F::RearHook:
        return W::HOOK_HITSTOP_MS;
      default:
        return ms;
    }
  }

  float hitStopSpeed(const Player& self) const override {
    const State* s = peek(self);
    return s && s->finalMs > 0.0f ? W::FINAL_ROUND_SPEED : 1.0f;
  }

  float speedMultiplier(const Player& self) const override {
    const State* sp = peek(self);
    if (!sp) return 1.0f;
    if (sp->down || sp->sitting) return 0.0f;
    float m = 1.0f;
    if (sp->guarding) m *= W::GUARD_SPEED;
    if (sp->bellMs > 0.0f) m *= W::BELL_SPEED;
    return m;
  }

  // ---- upkeep -------------------------------------------------------------
  void tick(AbilitySystem& sys, Player& self, float dtMs) override {
    State& s = of(self);
    const float now = sys.nowMs();
    const float secs = dtMs / 1000.0f;
    s.plantedMs = std::max(0.0f, s.plantedMs - dtMs);
    s.motionMs = std::max(0.0f, s.motionMs - dtMs);
    if (self.isDead()) {
      s.down = s.sitting = s.guarding = false;
      mirror(sys, self, s);
      return;
    }
    s.countCooldownMs = std::max(0.0f, s.countCooldownMs - dtMs);
    if (s.down) {
      sys.kitNote(self.id, "count.downSeconds", secs);
      countTick(sys, self, s, dtMs);
      mirror(sys, self, s);
      return;
    }
    if (self.chargeSlot != SR && s.guarding) s.guarding = false;

    // The round clock counts combat time only.
    const bool inCombat = now - s.lastCombatMs <= W::COMBAT_MS;
    if (inCombat && !s.sitting) {
      s.roundClockMs += dtMs;
      sys.kitNote(self.id, "round.combatSeconds", secs);
      sys.kitNote(self.id, "round.fatigueSeconds", fatigue(s) * secs);
    }
    if (s.finalMs > 0.0f && s.finalMs <= dtMs)
      sys.kitSpan(self.id, ULT, false, "ran out");
    s.finalMs = std::max(0.0f, s.finalMs - dtMs);
    s.bellMs = std::max(0.0f, s.bellMs - dtMs);
    s.slipMs = std::max(0.0f, s.slipMs - dtMs);
    s.slippedMs = std::max(0.0f, s.slippedMs - dtMs);
    s.counterMs = std::max(0.0f, s.counterMs - dtMs);

    // Gas.
    if (s.sitting) sys.kitNote(self.id, "corner.stoolSeconds", secs);
    if (s.gas >= W::GAS_MAX) sys.kitNote(self.id, "gas.fullSeconds", secs);
    if (!s.guarding && !s.sitting) {
      const float regen =
          W::GAS_REGEN * (1.0f - W::FATIGUE_GAS_REGEN_CUT * fatigue(s));
      s.gas = std::min(W::GAS_MAX, s.gas + regen * secs);
    }
    // Momentum drifts to the back foot as he tires.
    const float f = fatigue(s);
    if (f > 0.0f && inCombat) {
      const float drift =
          W::MOMENTUM_DRIFT_START +
          (W::MOMENTUM_DRIFT_FULL - W::MOMENTUM_DRIFT_START) * f;
      addMomentum(s, -drift * secs);
    }
    // Footwork charges come back one at a time.
    if (s.stepCharges < W::STEP_CHARGES) {
      s.stepRechargeMs -= dtMs;
      if (s.stepRechargeMs <= 0.0f) {
        s.stepCharges++;
        s.stepRechargeMs =
            s.stepCharges < W::STEP_CHARGES ? W::STEP_RECHARGE_MS : 0.0f;
      }
    }
    // Worn Down falls off.
    for (auto it = s.worn.begin(); it != s.worn.end();) {
      Enemy* e = sys.findEnemy(it->first);
      if (!e || e->state == EnemyState::Dead || it->second.untilMs <= now) {
        it = s.worn.erase(it);
      } else {
        ++it;
      }
    }
    if (s.sitting) stoolTick(sys, self, s, dtMs);

    for (int i = 0; i < 3; i++) s.punchCooldown[i] = self.cooldownMs[Q + i];
    sys.kitNote(self.id, "gas.seconds", s.gas * secs);
    if (onTop(s)) sys.kitNote(self.id, "momentum.onTopSeconds", secs);
    if (backFoot(s)) sys.kitNote(self.id, "momentum.backFootSeconds", secs);
    s.callDoneMs = std::max(0.0f, s.callDoneMs - dtMs);
    mirror(sys, self, s);
  }

  void tutorialSet(AbilitySystem& sys, Player& self, const std::string& what,
                   float value, uint32_t entity) override {
    (void)sys;
    (void)entity;
    State& s = of(self);
    if (what == "gas") {
      s.gas = value;
      return;
    }
    if (what == "momentum") {
      s.momentum = value;
      return;
    }
    if (what == "procs") {
      s.procs = static_cast<int>(value);
      return;
    }
    if (what == "counter") {
      s.counterMs = value;
      return;
    }
    if (what == "finalRound") {
      s.finalMs = value;
      return;
    }
    if (what == "call") {  // a call taken at the corner
      s.offered[0] = static_cast<WadeCall>(static_cast<int>(value));
      s.taken = 1;
      return;
    }
    if (what == "worn") {
      Worn& w = s.worn[entity];
      w.stacks = static_cast<int>(value);
      w.untilMs = sys.nowMs() + W::WORN_MS;
      s.lastTarget = entity;
      return;
    }
    assert(false && "unknown tutorial value");
  }

  void onRoundStart(Player& self) override {
    State fresh;
    // The next tick clears what the last round left on enemies.
    fresh.wornShown = std::move(of(self).wornShown);
    of(self) = std::move(fresh);
  }

 private:
  std::unordered_map<uint32_t, State> state;

  State& of(const Player& self) { return state[self.id]; }
  const State* peek(const Player& self) const {
    auto it = state.find(self.id);
    return it == state.end() ? nullptr : &it->second;
  }

  static int partner(int slot) {
    switch (slot) {
      case Q:
        return SQ;
      case SQ:
        return Q;
      case Wk:  // the Cross has no cooldown to share
      case SW:
        return -1;
      case E:
        return SE;
      case SE:
        return E;
      default:
        return -1;
    }
  }

  // ---- the systems ------------------------------------------------------
  static float fatigue(const State& s) {
    if (s.spent && s.finalMs <= 0.0f) return 1.0f;
    return std::clamp((s.roundClockMs - W::FATIGUE_START_MS) /
                          (W::FATIGUE_FULL_MS - W::FATIGUE_START_MS),
                      0.0f, 1.0f);
  }
  static bool onTop(const State& s) { return s.momentum >= W::ON_TOP; }
  static bool backFoot(const State& s) { return s.momentum <= W::BACK_FOOT; }
  static WadeCall call(const State& s) {
    return s.taken == 0 ? WadeCall::None : s.offered[s.taken - 1];
  }
  static void addMomentum(State& s, float amount) {
    s.momentum =
        std::clamp(s.momentum + amount, -W::MOMENTUM_MAX, W::MOMENTUM_MAX);
  }
  static float gasFor(const State& s, Punch p) {
    float g = 0.0f;
    switch (p) {
      case J:
        g = W::JAB_GAS;
        if (call(s) == WadeCall::OneTwoThree) g *= W::LEAN_JAB_GAS;
        break;
      case C:
        g = W::CROSS_GAS;
        break;
      case H:
        g = W::HOOK_GAS;
        break;
      case BJ:
        g = W::BODY_JAB_GAS;
        break;
      case BC:
        g = W::BODY_CROSS_GAS;
        break;
      case L:
        g = W::LIVER_GAS;
        break;
      default:
        break;
    }
    return g;
  }
  static bool inFront(const Player& self, float x, float y) {
    const float ax = self.aimX - self.x, ay = self.aimY - self.y;
    const float bx = x - self.x, by = y - self.y;
    return ax * bx + ay * by >= 0.0f;
  }

  // The reach of a targeted attack; 0 for what needs no target (Footwork,
  // Slip, Guard, the corner, The Final Round) and for the auto, which has its
  // own.
  static float targetReach(int slot) {
    switch (slot) {
      case Q:
        return W::JAB_REACH;
      case Wk:
        return W::CROSS_REACH;
      case E:
        return W::HOOK_REACH;
      case SQ:
        return W::BODY_JAB_REACH;
      case SW:
        return W::BODY_CROSS_REACH;
      case SE:
        return W::LIVER_REACH;
      case F:
        return W::POWER_REACH;
      default:
        return 0.0f;
    }
  }

  static bool punchable(const Enemy& enemy) {
    return enemy.state != EnemyState::Dead && enemy.health > 0.0f &&
           !Arena::isCivilian(enemy.type) && !enemy.isPrisoner();
  }

  // Who a punch goes to: the enemy under the cursor if he can reach it, else
  // the one he has selected (or is auto-attacking). With nobody selected: the
  // one nearest the cursor, else the last one he punched. Null when that
  // leaves nobody in reach; a selected enemy out of reach is never swapped
  // for another.
  static Enemy* punchTarget(AbilitySystem& sys, const Player& self,
                            const State& s, float reach) {
    auto reaches = [&](const Enemy& e) {
      return Ground::inCircle(self.x, self.y, reach, e.x, e.y, e.radius);
    };
    Enemy* best = nullptr;
    float bestD = W::TARGET_SNAP;
    for (auto& [id, enemy] : sys.enemySystem().getEnemies()) {
      if (!punchable(enemy) || !reaches(enemy)) continue;
      const float d =
          dist(self.aimX, self.aimY, enemy.x, enemy.y) - enemy.radius;
      if (d < bestD || (d == bestD && best && id < best->id)) {
        bestD = d;
        best = &enemy;
      }
    }
    if (best && bestD <= W::TARGET_HOVER) return best;
    const bool attacksEnemy =
        (self.controlFlags &
         (ControlFlags::TargetMirror | ControlFlags::TargetAlly)) == 0;
    for (uint32_t named :
         {self.selectedEnemyId, attacksEnemy ? self.attackTargetId : 0u}) {
      Enemy* enemy = named != 0 ? sys.findEnemy(named) : nullptr;
      if (enemy && punchable(*enemy)) return reaches(*enemy) ? enemy : nullptr;
    }
    if (best) return best;
    Enemy* last = s.lastTarget != 0 ? sys.findEnemy(s.lastTarget) : nullptr;
    return last && punchable(*last) && reaches(*last) ? last : nullptr;
  }

  // Would this punch, landing now, complete the corner's call?
  static bool completesCall(const State& s, Punch p) {
    const CallDef def = callDef(call(s));
    if (def.length == 0) return false;
    std::vector<Punch> seq = s.seq;
    seq.push_back(p);
    return endsWith(seq, def.seq.data(), def.length);
  }

  // A punch landed (or is about to): the combination it extends, whether it
  // completes the call, and the momentum it is worth. Returns the damage
  // multiplier for this punch. A finisher (Liver Shot, Power Shot) is in no
  // combination: it neither extends, breaks nor completes one, but it still
  // swings momentum and uses up a loaded counter.
  float land(AbilitySystem& sys, Player& self, State& s, Punch p,
             const Enemy& on, bool& calledDone, bool finisher = false) {
    calledDone = false;
    sys.kitNote(self.id, std::string("hit.") + punchKey(p));
    float mult = 1.0f;
    if (finisher) {
      const float swing =
          on.offBalanceMs > 0.0f ? W::MOMENTUM_OFF_BALANCE_MULT : 1.0f;
      addMomentum(s, W::MOMENTUM_PUNCH * swing);
      if (s.counterMs > 0.0f) {
        s.counterMs = 0.0f;
        mult *= W::COUNTER_DAMAGE;
        addMomentum(s, W::MOMENTUM_COUNTER * swing);
        sys.fxRing(self.x, self.y, 50.0f, VfxTheme::Fire, self.id,
                   moment(WadeMoment::Counter));
        sys.kitNote(self.id, "slip.counters");
      }
      return mult;
    }
    s.seq.push_back(p);
    if (s.seq.size() > 6) s.seq.erase(s.seq.begin());
    const float swing =
        on.offBalanceMs > 0.0f ? W::MOMENTUM_OFF_BALANCE_MULT : 1.0f;
    addMomentum(s, (p == C ? W::MOMENTUM_CROSS : W::MOMENTUM_PUNCH) * swing);
    if (s.counterMs > 0.0f) {
      s.counterMs = 0.0f;
      mult *= W::COUNTER_DAMAGE;
      addMomentum(s, W::MOMENTUM_COUNTER * swing);
      sys.fxRing(self.x, self.y, 50.0f, VfxTheme::Fire, self.id,
                 moment(WadeMoment::Counter));
      sys.kitNote(self.id, "slip.counters");
    }
    const CallDef def = callDef(call(s));
    if (def.length > 0 && endsWith(s.seq, def.seq.data(), def.length)) {
      calledDone = true;
      mult *= W::CALLED_COMBO_DAMAGE;
      addMomentum(s, W::MOMENTUM_CALLED_COMBO * swing);
      s.seq.clear();
      sys.fxRing(self.x, self.y, 70.0f, VfxTheme::Holy, self.id,
                 moment(WadeMoment::Called));
      sys.kitNote(self.id, "combo.called");
      comboReward(sys, self, s);
      return mult;
    }
    for (const auto& combo : realCombos()) {
      if (endsWith(s.seq, combo.data(), static_cast<int>(combo.size()))) {
        addMomentum(s, W::MOMENTUM_COMBO * swing);
        sys.kitNote(self.id, "combo.real");
        break;
      }
    }
    return mult;
  }

  float punchDamage(const State& s, Punch p, uint32_t enemyId,
                    float base) const {
    float dmg = base * (1.0f - W::FATIGUE_DAMAGE_CUT * fatigue(s));
    if (isHead(p) || p == None) {
      auto it = s.worn.find(enemyId);
      if (it != s.worn.end())
        dmg *= 1.0f + W::WORN_HEAD_BONUS * it->second.stacks;
    }
    return dmg;
  }

  void addWorn(AbilitySystem& sys, const Player& self, State& s, Enemy& enemy,
               int stacks) {
    Worn& w = s.worn[enemy.id];
    w.stacks = std::min(W::WORN_MAX, w.stacks + stacks);
    w.untilMs = sys.nowMs() + W::WORN_MS;
    sys.kitNote(self.id, "worn.applied", static_cast<float>(stacks));
  }

  // The Pawing Jab plays the jab's take and lands on its contact frame, on
  // the target the auto named. Moving (or another punch) before then cancels
  // it: no hit (Noah, 2026-12-29). He is not planted for it.
  void paw(AbilitySystem& sys, Player& self, State& s) {
    self.castVariant = Arena::WadeForm::Paw;
    // The auto is free and in no combination: it must not lock out the next
    // punch either (Noah, Dec 27).
    self.actionLockMs = 0.0f;
    const uint32_t selfId = self.id, aimedId = self.castTargetId;
    const float fromX = self.x, fromY = self.y;
    const uint32_t cast = ++s.pawCast;
    AbilitySystem* sp = &sys;
    sys.schedule(
        Arena::wadeContactMs(Arena::WadeForm::Jab, s.finalMs > 0.0f),
        [this, sp, selfId, aimedId, fromX, fromY, cast]() {
          Player* me = sp->findPlayer(selfId);
          if (!me || !me->isAlive()) return;
          State& st = of(*me);
          const bool moved = dist(me->x, me->y, fromX, fromY) > 1.0f;
          if (st.down || st.pawCast != cast || moved ||
              me->castVariant != Arena::WadeForm::Paw) {
            sp->kitNote(selfId, "cancel.paw");
            return;
          }
          landPaw(*sp, *me, st, aimedId);
        });
  }

  void landPaw(AbilitySystem& sys, Player& self, State& s, uint32_t aimedId) {
    Enemy* target = sys.findEnemy(aimedId);
    if (!target || target->state == EnemyState::Dead) {
      sys.kitNote(self.id, "whiff.paw");
      return;
    }
    sys.kitNote(self.id, "hit.paw");
    const float d = dist(self.x, self.y, target->x, target->y);
    const float dx = (target->x - self.x) / std::max(1.0f, d);
    const float dy = (target->y - self.y) / std::max(1.0f, d);
    sys.fxSlash(self.x, self.y, dx, dy, W::PAW_REACH, 40.0f, VfxTheme::Steel,
                self.id);
    // Nor may its hitstop hold the global cooldown: that delays his next punch
    // past the one pressed after it.
    const float held = self.hitStopMs;
    sys.damageEnemy(self.id, *target,
                    punchDamage(s, None, target->id, W::PAW_DAMAGE),
                    DamageFlag::Basic | DamageFlag::Melee);
    self.hitStopMs = held;
  }

  static uint8_t moment(WadeMoment m) { return static_cast<uint8_t>(m); }

  // The Liver Shot's second beat: he stops while the marks load into his
  // fist, then drives them in for `damage`, out through its back and into
  // whoever stands behind it. The blast comes even if the target died first.
  // The cone always blasts out, marks or none, and hits for a share of the
  // whole punch: what you see is what hits (Noah, 2026-12-29).
  void loadMarks(AbilitySystem& sys, Player& self, const State& s,
                 Enemy& target, int marks, float damage, float fist) {
    (void)s;
    AbilitySystem* sp = &sys;
    const uint32_t selfId = self.id, targetId = target.id;
    const float x = target.x, y = target.y;
    float dirX = x - self.x, dirY = y - self.y;
    const float far = std::hypot(dirX, dirY);
    dirX = far > 0.001f ? dirX / far : 1.0f;
    dirY = far > 0.001f ? dirY / far : 0.0f;
    [=]() {
      Player* me = sp->findPlayer(selfId);
      if (!me || !me->isAlive() || of(*me).down) return;
      // The same punch, so it sets nothing off a second time.
      const uint32_t flags = DamageFlag::Melee | DamageFlag::Proc;
      const float reach = W::LIVER_CONE_REACH + W::LIVER_CONE_MARK * marks;
      // The client draws this, where it hit: the shape you see is the area.
      sp->fxCone(x, y, dirX, dirY, reach, W::LIVER_CONE_DEGREES,
                 VfxTheme::Steel, selfId, moment(WadeMoment::LiverCone));
      std::vector<uint32_t> behind;
      sp->enemiesInCone(
          x, y, dirX, dirY, reach, W::LIVER_CONE_DEGREES * 0.5f, [&](Enemy& enemy) {
            // Whatever it covers, it hits, the same as his hooks (Noah).
            if (enemy.id != targetId && punchable(enemy))
              behind.push_back(enemy.id);
          });
      std::sort(behind.begin(), behind.end(), [&](uint32_t a, uint32_t b) {
        const Enemy* ea = sp->findEnemy(a);
        const Enemy* eb = sp->findEnemy(b);
        const float da = dist(x, y, ea->x, ea->y);
        const float db = dist(x, y, eb->x, eb->y);
        return da != db ? da < db : a < b;
      });
      // Everything the cone touches is hit: no cap (Noah).
      Enemy* still = sp->findEnemy(targetId);
      if (damage > 0.0f && still && still->state != EnemyState::Dead) {
        sp->damageEnemy(selfId, *still, damage, flags);
        sp->kitNote(selfId, "liver.drivenIn");
      }
      for (uint32_t id : behind) {
        Enemy* enemy = sp->findEnemy(id);
        if (!enemy || enemy->state == EnemyState::Dead) continue;
        const float hurt = (damage + fist) * W::LIVER_CONE_SHARE;
        sp->damageEnemy(selfId, *enemy, hurt, flags);
        // Every one it catches is hit, and shows it: a freeze like the
        // target's, and its own impact where it stands.
        if (Enemy* struck = sp->findEnemy(id)) {
          if (Player* wade = sp->findPlayer(selfId)) {
            sp->holdHit(*wade, *struck, sp->attackerHitStopMs(*wade, hurt));
          }
          sp->fxBurst(struck->x, struck->y, dist(x, y, struck->x, struck->y),
                      VfxTheme::Steel, selfId,
                      moment(WadeMoment::LiverConeHit));
        }
        sp->kitNote(selfId, "liver.coneHits");
      }
    }();
  }

  void punch(AbilityContext& ctx, State& s, Punch p) {
    AbilitySystem& sys = ctx.sys;
    Player& self = ctx.self;
    float reach = 0.0f, base = 0.0f;
    uint8_t form = 0;
    switch (p) {
      case J:
        reach = W::JAB_REACH, base = W::JAB_DAMAGE;
        form = Arena::WadeForm::Jab;
        break;
      case C:
        reach = W::CROSS_REACH, base = W::CROSS_DAMAGE;
        form = Arena::WadeForm::Cross;
        break;
      case BJ:
        reach = W::BODY_JAB_REACH, base = W::BODY_JAB_DAMAGE;
        form = Arena::WadeForm::BodyJab;
        break;
      case BC:
        reach = W::BODY_CROSS_REACH, base = W::BODY_CROSS_DAMAGE;
        form = Arena::WadeForm::BodyCross;
        break;
      case L:
        reach = W::LIVER_REACH, base = W::LIVER_DAMAGE;
        form = Arena::WadeForm::LiverShot;
        break;
      default:
        assert(false && "punch() throws the single-target punches");
        return;
    }
    Enemy* target = punchTarget(sys, self, s, reach);
    assert(target && "canCast let a punch through without a target");
    s.lastTarget = target->id;
    self.castVariant = form;
    sys.kitNote(self.id, "gas.spent", std::min(s.gas, gasFor(s, p)));
    s.gas = std::max(0.0f, s.gas - gasFor(s, p));
    if (p == J) s.stepCharges = std::min(W::STEP_CHARGES, s.stepCharges + 1);
    // The take winds up; the punch lands on its contact frame.
    const float dirX = ctx.dirX, dirY = ctx.dirY;
    const uint32_t selfId = self.id, aimedId = target->id;
    AbilitySystem* sp = &sys;
    windUp(self, s, form);
    if (p == L) {
      // He draws the marks out of it as he winds up (Noah, 2026-12-29): name
      // them now, so they fly into his fist before it lands.
      auto it = s.worn.find(target->id);
      const int marks = it == s.worn.end() ? 0 : it->second.stacks;
      if (marks > 0) {
        sys.fxBurst(target->x, target->y, static_cast<float>(marks),
                    VfxTheme::Steel, self.id, moment(WadeMoment::LiverLoad));
      }
    }
    sys.schedule(Arena::wadeContactMs(form, s.finalMs > 0.0f),
                 [this, sp, selfId, aimedId, p, reach, base, dirX, dirY]() {
                   Player* me = sp->findPlayer(selfId);
                   if (!me || !me->isAlive()) return;
                   State& st = of(*me);
                   if (st.down) return;
                   Enemy* target = sp->findEnemy(aimedId);
                   if (!target || !punchable(*target) ||
                       dist(me->x, me->y, target->x, target->y) >
                           reach * W::CONTACT_REACH_SLACK) {
                     sp->kitNote(selfId, "whiff.punch");
                     return;
                   }
                   landPunch(*sp, *me, st, p, *target, base, reach, dirX, dirY);
                 });
  }

  // He is planted while the take winds up: its feet don't move, so his
  // mustn't either.
  static void windUp(Player& self, State& s, uint8_t form) {
    const float ms = Arena::wadeContactMs(form, s.finalMs > 0.0f);
    assert(ms > 0.0f);
    s.plantedMs = std::max(s.plantedMs, ms);
    self.kitAnchored = true;
  }

  void landPunch(AbilitySystem& sys, Player& self, State& s, Punch p,
                 Enemy& aimed, float base, float reach, float dirX,
                 float dirY) {
    Enemy* target = &aimed;
    sys.fxSlash(self.x, self.y, dirX, dirY, reach,
                p == C || p == BC ? 36.0f : 50.0f, VfxTheme::Steel, self.id,
                p == C || p == BC);
    using namespace Arena::Tuning;
    bool called = false;
    const WadeCall theCall = call(s);
    const float mult = land(sys, self, s, p, *target, called, p == L);
    const float dmg = punchDamage(s, p, target->id, base);
    float marksDamage = 0.0f;
    int marks = 0;
    if (p == L) {
      auto it = s.worn.find(target->id);
      const int stacks = it == s.worn.end() ? 0 : it->second.stacks;
      float perStack = W::LIVER_PER_STACK;
      if (s.procs & WADE_PROC_LIVER_HARD) {
        perStack *= W::PROC_LIVER_STACK;
        s.procs &= ~WADE_PROC_LIVER_HARD;
        sys.kitNote(self.id, "proc.spent.bodyJab");
      }
      marks = stacks;
      marksDamage =
          perStack * stacks * (1.0f - W::FATIGUE_DAMAGE_CUT * fatigue(s));
      int left = 0;
      if (s.procs & WADE_PROC_LIVER_HALF) {
        left = stacks / 2;
        s.procs &= ~WADE_PROC_LIVER_HALF;
        sys.kitNote(self.id, "proc.spent.bodyCross");
      }
      if (it != s.worn.end()) {
        if (left > 0)
          it->second.stacks = left;  // they keep their timer
        else
          s.worn.erase(it);
      }
      sys.kitNote(self.id, "liver.stacksCashed", static_cast<float>(stacks));
      if (stacks == 0) sys.kitNote(self.id, "liver.empty");
      if (left > 0)
        sys.kitNote(self.id, "liver.stacksLeft", static_cast<float>(left));
      sys.applyToEnemy(*target, EffectType::Slow, W::LIVER_SLOW_STACKS, self.id,
                       W::LIVER_SLOW_MS);
    }
    // 2-3-2: the last cross executes, a share of its max and its missing
    // health on top (after the other multipliers, not scaled by them).
    float execute = 0.0f;
    if (called && theCall == WadeCall::TwoThreeTwo) {
      execute =
          std::min(W::COMBO_232_MAX_CAP,
                   W::COMBO_232_MAX_SHARE * target->maxHealth) +
          std::min(W::COMBO_232_MISSING_CAP,
                   W::COMBO_232_MISSING_SHARE *
                       std::max(0.0f, target->maxHealth - target->health));
      sys.kitNote(self.id, "combo.232.execute", execute);
    }
    const uint32_t targetId = target->id;
    sys.damageEnemy(self.id, *target, dmg * mult + execute, DamageFlag::Melee);
    Enemy* still = sys.findEnemy(targetId);
    if (still && p == L)  // dead or not: it blasts out through its back
      loadMarks(sys, self, s, *still, marks, marksDamage * mult, dmg * mult);
    if (still && still->state != EnemyState::Dead) {
      if (p == BJ) addWorn(sys, self, s, *still, W::BODY_JAB_WORN);
      if (p == BC) {
        int worn = W::BODY_CROSS_WORN;
        if (called && theCall == WadeCall::BodyBody) worn += W::COMBO_1B2B_WORN;
        addWorn(sys, self, s, *still, worn);
        sys.applyToEnemy(*still, EffectType::Slow, W::BODY_CROSS_SLOW_STACKS,
                         self.id, W::BODY_CROSS_SLOW_MS);
      }
    }
    rollProc(sys, self, s, p);
  }

  void hook(AbilityContext& ctx, State& s) {
    AbilitySystem& sys = ctx.sys;
    Player& self = ctx.self;
    const Enemy* target = punchTarget(sys, self, s, W::HOOK_REACH);
    assert(target && "canCast let a hook through without a target");
    const uint32_t targetId = target->id;
    s.lastTarget = targetId;
    s.rearHook = !s.rearHook;
    self.castVariant =
        s.rearHook ? Arena::WadeForm::RearHook : Arena::WadeForm::LeadHook;
    sys.kitNote(self.id, "gas.spent", std::min(s.gas, gasFor(s, H)));
    s.gas = std::max(0.0f, s.gas - gasFor(s, H));
    // The take winds up; the hook sweeps on its contact frame, through
    // whoever is in its arc then.
    const float dirX = ctx.dirX, dirY = ctx.dirY;
    const uint32_t selfId = self.id;
    AbilitySystem* sp = &sys;
    windUp(self, s, self.castVariant);
    sys.schedule(Arena::wadeContactMs(self.castVariant, s.finalMs > 0.0f),
                 [this, sp, selfId, targetId, dirX, dirY]() {
                   Player* me = sp->findPlayer(selfId);
                   if (!me || !me->isAlive()) return;
                   State& st = of(*me);
                   if (st.down) return;
                   sweepHook(*sp, *me, st, targetId, dirX, dirY);
                 });
  }

  void sweepHook(AbilitySystem& sys, Player& self, State& s, uint32_t aimedId,
                 float dirX, float dirY) {
    const Enemy* aimed = sys.findEnemy(aimedId);
    sys.fxSlash(self.x, self.y, dirX, dirY, W::HOOK_REACH, W::HOOK_ARC_DEGREES,
                VfxTheme::Steel, self.id, s.rearHook);
    // Out of reach or dead by now: the sweep finds whoever is in the arc.
    uint32_t targetId = 0;
    float targetX = self.x + dirX * W::HOOK_REACH * 0.6f;
    float targetY = self.y + dirY * W::HOOK_REACH * 0.6f;
    if (aimed && punchable(*aimed) &&
        dist(self.x, self.y, aimed->x, aimed->y) <=
            W::HOOK_REACH * W::CONTACT_REACH_SLACK) {
      targetId = aimedId;
      targetX = aimed->x;
      targetY = aimed->y;
    }
    // The target first, then whoever is in the arc in front of him or packed
    // around the target, the nearest to it first: up to five (ten on the
    // 1-2-3's last hook).
    std::vector<uint32_t> hit;
    sys.enemiesInCone(self.x, self.y, dirX, dirY, W::HOOK_REACH,
                      W::HOOK_ARC_DEGREES * 0.5f, [&](Enemy& enemy) {
                        if (enemy.id != targetId && punchable(enemy))
                          hit.push_back(enemy.id);
                      });
    sys.enemiesInCircle(
        targetX, targetY, W::HOOK_CLEAVE_RADIUS, [&](Enemy& enemy) {
          if (enemy.id != targetId && punchable(enemy) &&
              std::find(hit.begin(), hit.end(), enemy.id) == hit.end())
            hit.push_back(enemy.id);
        });
    std::sort(hit.begin(), hit.end(), [&](uint32_t a, uint32_t b) {
      const Enemy* ea = sys.findEnemy(a);
      const Enemy* eb = sys.findEnemy(b);
      const float da = dist(targetX, targetY, ea->x, ea->y);
      const float db = dist(targetX, targetY, eb->x, eb->y);
      return da != db ? da < db : a < b;
    });
    if (targetId != 0) hit.insert(hit.begin(), targetId);
    if (hit.empty()) {
      sys.kitNote(self.id, "whiff.hook");
      return;
    }
    const bool oneTwoThree =
        call(s) == WadeCall::OneTwoThree && completesCall(s, H);
    const int most =
        oneTwoThree ? W::COMBO_123_HOOK_TARGETS : W::HOOK_MAX_TARGETS;
    if (static_cast<int>(hit.size()) > most) {
      hit.resize(most);
    }
    bool called = false;
    float mult = land(sys, self, s, H, *sys.findEnemy(hit[0]), called);
    sys.kitNote(self.id, "hook.enemiesHit", static_cast<float>(hit.size()));
    if (called && oneTwoThree) {
      mult *= W::COMBO_123_HOOK_DAMAGE;
      sys.kitNote(self.id, "combo.123.hookTargets",
                  static_cast<float>(hit.size()));
    }
    for (uint32_t id : hit) {
      Enemy* enemy = sys.findEnemy(id);
      if (!enemy || enemy->state == EnemyState::Dead) continue;
      sys.damageEnemy(self.id, *enemy,
                      punchDamage(s, H, id, W::HOOK_DAMAGE) * mult,
                      DamageFlag::Melee);
    }
  }

  void powerShot(AbilitySystem& sys, Player& self, State& s, float dirX,
                 float dirY) {
    using namespace Arena::Tuning;
    const Enemy* aimed = punchTarget(sys, self, s, W::POWER_REACH);
    assert(aimed && "canCast let a Power Shot through without a target");
    const uint32_t targetId = aimed->id;
    s.lastTarget = targetId;
    bool harder = false;
    if (s.procs & WADE_PROC_POWER_FREE) {
      s.procs &= ~WADE_PROC_POWER_FREE;  // no momentum spent
      sys.kitNote(self.id, "proc.spent.cross");
    } else {
      addMomentum(s, -W::POWER_MOMENTUM);
    }
    if (s.procs & WADE_PROC_POWER_HARD) {
      s.procs &= ~WADE_PROC_POWER_HARD;
      harder = true;
      sys.kitNote(self.id, "proc.spent.jab");
    }
    sys.kitNote(self.id, "gas.spent", std::min(s.gas, W::POWER_GAS));
    s.gas = std::max(0.0f, s.gas - W::POWER_GAS);
    self.castVariant = Arena::WadeForm::Uppercut;
    // Planted for the wind-up.
    self.forcedVx = self.forcedVy = 0.0f;
    self.forcedGhost = false;
    const float windupMs =
        Arena::wadeContactMs(Arena::WadeForm::Uppercut, s.finalMs > 0.0f);
    self.forcedMs = std::max(self.forcedMs, windupMs);
    sys.fxTelegraphCone(self.x, self.y, dirX, dirY, W::POWER_REACH, 25.0f,
                        windupMs, self.id, moment(WadeMoment::PowerWindup));
    const uint32_t selfId = self.id;
    AbilitySystem* sp = &sys;
    const bool knockout = call(s) == WadeCall::TwoThreeTwo;
    sys.schedule(
        windupMs, [this, sp, selfId, targetId, dirX, dirY, knockout, harder]() {
          Player* me = sp->findPlayer(selfId);
          if (!me || !me->isAlive()) return;
          State& st = of(*me);
          if (st.down) return;
          // It lands on the enemy it was thrown at, unless that one died
          // during the wind-up.
          Enemy* target = sp->findEnemy(targetId);
          sp->fxSlash(me->x, me->y, dirX, dirY, W::POWER_REACH, 40.0f,
                      VfxTheme::Fire, me->id);
          if (!target || !punchable(*target)) {
            sp->kitNote(selfId, "whiff.power");
            return;
          }
          bool called = false;
          const float mult =
              land(*sp, *me, st, None, *target, called, /*finisher=*/true);
          float dmg = punchDamage(st, None, target->id, W::POWER_DAMAGE) * mult;
          if (knockout) dmg *= W::LEAN_KNOCKOUT_POWER;
          if (harder) dmg *= W::PROC_POWER_DAMAGE;
          sp->knockbackEnemy(*target, me->x, me->y, W::POWER_KNOCKBACK);
          sp->damageEnemy(selfId, *target, dmg, DamageFlag::Melee);
          if (Enemy* still = sp->findEnemy(targetId)) {
            if (st.finalMs > 0.0f)
              sp->holdHit(*me, *still, W::FINAL_POWER_HOLD_MS);
          }
          sp->kitNote(selfId, "power.landed");
        });
  }

  void step(AbilityContext& ctx, State& s) {
    AbilitySystem& sys = ctx.sys;
    Player& self = ctx.self;
    self.castVariant = Arena::WadeForm::Step;
    s.gas = std::max(0.0f, s.gas - W::STEP_GAS);
    if (s.stepCharges == W::STEP_CHARGES)
      s.stepRechargeMs = W::STEP_RECHARGE_MS;
    s.stepCharges--;
    const float d = dist(self.x, self.y, self.aimX, self.aimY);
    const float reach = std::min(W::STEP_DISTANCE, std::max(30.0f, d));
    const float ms =
        s.finalMs > 0.0f ? W::STEP_MS / W::FINAL_ROUND_SPEED : W::STEP_MS;
    sys.dashPlayer(self, ctx.dirX, ctx.dirY, reach, ms, false);
  }

  void slip(AbilitySystem& sys, Player& self, State& s) {
    self.castVariant = Arena::WadeForm::Slip;
    s.slipMs = backFoot(s) ? W::SLIP_BACK_FOOT_MS : W::SLIP_MS;
    sys.fxRing(self.x, self.y, 40.0f, VfxTheme::Steel, self.id,
               moment(WadeMoment::Slip));
  }

  void releaseGuard(AbilitySystem& sys, Player& self, State& s, float dirX,
                    float dirY) {
    if (!s.guarding) return;
    s.guarding = false;
    s.clinchOn = 0;
    self.castVariant = Arena::WadeForm::GuardRelease;
    const float dmg =
        std::min(W::GUARD_RELEASE_CAP,
                 W::GUARD_RELEASE_BASE + W::GUARD_RELEASE_SHARE * s.soaked);
    sys.kitNote(self.id, "guard.soaked", s.soaked);
    s.soaked = 0.0f;
    sys.fxCone(self.x, self.y, dirX, dirY, W::GUARD_RELEASE_REACH,
               W::GUARD_RELEASE_CONE_DEGREES, VfxTheme::Steel, self.id,
               moment(WadeMoment::GuardRelease));
    sys.enemiesInCone(
        self.x, self.y, dirX, dirY, W::GUARD_RELEASE_REACH,
        W::GUARD_RELEASE_CONE_DEGREES * 0.5f, [&](Enemy& enemy) {
          if (Arena::isCivilian(enemy.type) || enemy.isPrisoner()) {
            return;
          }
          sys.damageEnemy(self.id, enemy, dmg, DamageFlag::Melee);
        });
  }

  void sit(AbilitySystem& sys, Player& self, State& s) {
    self.castVariant = Arena::WadeForm::Sit;
    // The round he is ending: how long it ran, and how tired it left him.
    sys.kitNote(self.id, "round.secondsAtSit", s.roundClockMs / 1000.0f);
    sys.kitNote(self.id, "round.fatigueAtSit", fatigue(s));
    s.sitting = true;
    s.ticksLeft = W::CORNER_TICKS;
    s.ticksLanded = 0;
    s.tickMs = 0.0f;
    // Spent after The Final Round: as tired as a full round, until the
    // stool clears it a tick at a time.
    if (s.spent) {
      s.spent = false;
      s.roundClockMs = std::max(s.roundClockMs, W::FATIGUE_FULL_MS);
    }
    // The combos' buff stacks last until he sits.
    s.headStacks = s.bodyStacks = 0;
    offer(sys, self, s);
    s.taken = 0;
    sys.fxRing(self.x, self.y, 60.0f, VfxTheme::Neutral, self.id,
               moment(WadeMoment::Sit));
    sys.kitNote(self.id, "corner.sits");
    sys.kitSpan(self.id, SF, true, "on the stool");
  }

  void takeCall(AbilitySystem& sys, Player& self, State& s, int which) {
    assert(which >= 1 && which <= W::CALLS_OFFERED);
    s.taken = which;
    sys.fxRing(self.x, self.y, 30.0f, VfxTheme::Holy, self.id,
               moment(WadeMoment::PickCall));
  }

  void stoolTick(AbilitySystem& sys, Player& self, State& s, float dtMs) {
    s.tickMs += dtMs;
    while (s.tickMs >= W::CORNER_TICK_MS && s.ticksLeft > 0) {
      s.tickMs -= W::CORNER_TICK_MS;
      s.ticksLeft--;
      s.ticksLanded++;
      s.gas = std::min(W::GAS_MAX, s.gas + W::GAS_MAX / W::CORNER_TICKS);
      s.roundClockMs =
          std::max(0.0f, s.roundClockMs - W::FATIGUE_FULL_MS / W::CORNER_TICKS);
    }
    if (s.ticksLeft > 0) return;
    // The bell: a new round.
    s.sitting = false;
    s.momentum = 0.0f;
    s.round++;
    s.seq.clear();
    if (s.taken == 0) s.taken = 1;  // no pick: the corner's first call
    sys.kitNote(self.id, std::string("combo.picked.") + callKey(call(s)));
    s.bellMs = W::BELL_MS;
    sys.fxRing(self.x, self.y, 90.0f, VfxTheme::Holy, self.id,
               moment(WadeMoment::Bell));
    sys.kitNote(self.id, "corner.ticksLanded",
                static_cast<float>(s.ticksLanded));
    sys.kitSpan(self.id, SF, false, "the bell");
  }

  // Three of the seven combos, no two alike, loosely random. Once one of
  // the 1-1-2 family is drawn, the other two weigh a quarter as much for
  // the rest of this offer.
  void offer(AbilitySystem& sys, Player& self, State& s) {
    constexpr int N = static_cast<int>(WadeCall::Count) - 1;
    std::array<bool, N> drawn{};
    bool family = false;
    for (int i = 0; i < W::CALLS_OFFERED; i++) {
      std::array<float, N> weight{};
      float total = 0.0f;
      for (int c = 0; c < N; c++) {
        if (drawn[c]) continue;
        const WadeCall call = static_cast<WadeCall>(c + 1);
        weight[c] = W::OFFER_WEIGHT *
                    (family && inFamily(call) ? W::OFFER_FAMILY_DAMP : 1.0f);
        total += weight[c];
      }
      assert(total > 0.0f);
      float roll = sys.random01() * total;
      int pick = -1;
      for (int c = 0; c < N; c++) {
        if (weight[c] <= 0.0f) continue;
        pick = c;
        if (roll < weight[c]) break;
        roll -= weight[c];
      }
      assert(pick >= 0);
      drawn[pick] = true;
      s.offered[i] = static_cast<WadeCall>(pick + 1);
      family = family || inFamily(s.offered[i]);
      sys.kitNote(self.id,
                  std::string("combo.offered.") + callKey(s.offered[i]));
    }
  }

  // The call's own reward, on its last punch (the ones that do not depend
  // on what it hit; punch() and hook() add the rest).
  void comboReward(AbilitySystem& sys, Player& self, State& s) {
    const WadeCall c = call(s);
    s.callDoneMs = CALL_DONE_SHOWN_MS;
    sys.kitNote(self.id, std::string("combo.completed.") + callKey(c));
    if (c == WadeCall::OneOneTwo || c == WadeCall::HeadBodyHead) {
      if (s.headStacks < W::BUFF_MAX_STACKS) {
        s.headStacks++;
        sys.kitNote(self.id, "buff.headStacks");
      }
    }
    if (c == WadeCall::OneBodyBody || c == WadeCall::HeadBodyHead) {
      if (s.bodyStacks < W::BUFF_MAX_STACKS) {
        s.bodyStacks++;
        sys.kitNote(self.id, "buff.bodyStacks");
      }
    }
    if (c == WadeCall::TwoBodyTwo) {
      for (int slot : {SD, SR})
        self.cooldownMs[slot] =
            std::max(0.0f, self.cooldownMs[slot] - W::COMBO_21B2_COOLDOWN_MS);
    }
  }

  // A punch landed: its proc, if it has one. The buff stacks add to the
  // chance.
  void rollProc(AbilitySystem& sys, Player& self, State& s, Punch p) {
    using namespace Arena::Tuning;
    float chance = 0.0f;
    int bit = 0;
    const char* note = nullptr;
    switch (p) {
      case J:
        chance = W::PROC_JAB + W::BUFF_PROC_PER_STACK * s.headStacks;
        bit = WADE_PROC_POWER_HARD, note = "proc.jab";
        break;
      case C:
        chance = W::PROC_CROSS + W::BUFF_PROC_PER_STACK * s.headStacks;
        bit = WADE_PROC_POWER_FREE, note = "proc.cross";
        break;
      case BJ:
        chance = W::PROC_BODY_JAB + W::BUFF_PROC_PER_STACK * s.bodyStacks;
        bit = WADE_PROC_LIVER_HARD, note = "proc.bodyJab";
        break;
      case BC:
        chance = W::PROC_BODY_CROSS + W::BUFF_PROC_PER_STACK * s.bodyStacks;
        bit = WADE_PROC_LIVER_HALF, note = "proc.bodyCross";
        break;
      default:
        return;  // Hook and the finishers have none
    }
    if (sys.random01() >= chance) return;
    s.procs |= bit;
    if (p == J) self.cooldownMs[F] = 0.0f;  // Power Shot's cooldown reset
    if (p == BJ) {
      // Liver Shot's cooldown reset (it shares the Hook's).
      self.cooldownMs[SE] = 0.0f;
      self.cooldownMs[E] = 0.0f;
    }
    sys.fxRing(self.x, self.y, 44.0f,
               p == J || p == BJ ? VfxTheme::Holy : VfxTheme::Fire, self.id,
               moment(p == J || p == C ? WadeMoment::PowerReady
                                       : WadeMoment::LiverReady));
    sys.kitNote(self.id, note);
  }

  void finalRound(AbilitySystem& sys, Player& self, State& s) {
    self.castVariant = Arena::WadeForm::FinalRound;
    s.finalMs = W::FINAL_ROUND_MS;
    s.spent = true;  // when it ends: fully tired until the corner
    sys.fxBurst(self.x, self.y, 120.0f, VfxTheme::Holy, self.id,
                moment(WadeMoment::FinalRound));
    sys.kitNote(self.id, "finalRound.casts");
    sys.kitSpan(self.id, ULT, true, "The Final Round");
  }

  void knockout(AbilitySystem& sys, Player& self, State& s) {
    // Quiet and earned: a nod and a glove tap, and a little momentum.
    addMomentum(s, W::MOMENTUM_KO);
    sys.kitNote(self.id, "ko.count");
  }

  void countTick(AbilitySystem& sys, Player& self, State& s, float dtMs) {
    // If the whole party is down during the count, he stays down.
    int others = 0, standing = 0, near = 0;
    for (auto& [id, p] : sys.allPlayers()) {
      if (id == self.id || p.characterId == 0 || p.trainingDummy) continue;
      others++;
      if (p.isAlive()) {
        standing++;
        if (dist(self.x, self.y, p.x, p.y) <= W::COUNT_ALLY_REACH) near++;
      }
    }
    if (others > 0 && standing == 0) {
      s.down = false;
      HealthLedger::record(
          {self.id, HealthLedger::Cause::KitCost, self.health, 0, -1});
      self.health = 0.0f;
      self.deathSeen = true;
      self.intangibleMs = self.hiddenMs = 0.0f;
      sys.kitSpan(self.id, -1, false, "stayed down");
      return;
    }
    self.intangibleMs = std::max(self.intangibleMs, 200.0f);
    self.hiddenMs = std::max(self.hiddenMs, 200.0f);
    s.countMs += dtMs * (1.0f + W::COUNT_ALLY_SPEED * near);
    if (near > 0) sys.kitNote(self.id, "count.shoutedSeconds", dtMs / 1000.0f);
    if (s.countMs < W::COUNT_MS) return;
    // Up off the canvas.
    s.down = false;
    self.health = std::max(self.health, self.maxHealth * W::COUNT_RISE_HEALTH);
    s.gas = W::GAS_MAX;
    s.momentum = W::MOMENTUM_MAX;
    self.intangibleMs = W::COUNT_RISE_UNTOUCHABLE_MS;
    self.hiddenMs = 0.0f;
    self.castVariant = Arena::WadeForm::Rise;
    GameEventPacket rise;
    rise.kind = GameEventKind::AbilityCast;
    rise.sourceId = self.id;
    rise.x = rise.x2 = self.x;
    rise.y = rise.y2 = self.y;
    rise.value = 600.0f;
    rise.param = 0xFF;
    rise.extraId = Arena::WadeForm::Rise;
    sys.emit(rise);
    sys.fxBurst(self.x, self.y, 110.0f, VfxTheme::Holy, self.id,
                moment(WadeMoment::Rise));
    sys.kitNote(self.id, "count.beaten");
    sys.kitSpan(self.id, -1, false, "beat the count");
  }

  // The combination in progress, for the tracker under his feet.
  static uint16_t packCombo(const State& s) {
    using namespace Arena::Tuning;
    uint16_t bits = s.callDoneMs > 0.0f ? WADE_COMBO_DONE_BIT : 0;
    const int n = std::min<int>(WADE_COMBO_MAX, static_cast<int>(s.seq.size()));
    for (int i = 0; i < n; i++)
      bits |= static_cast<uint16_t>(s.seq[s.seq.size() - n + i] << (3 * i));
    return bits;
  }

  // Worn Down onto the enemies that carry it, so the client can show it.
  // With two Wades, an enemy shows the one with more stacks.
  static void showWorn(AbilitySystem& sys, const Player& self, State& s) {
    for (uint32_t id : s.wornShown) {
      Enemy* e = sys.findEnemy(id);
      if (!e || e->wornBy != self.id) continue;
      e->wornBy = 0;
      e->wornStacks = 0;
      e->wornLeftMs = 0.0f;
    }
    s.wornShown.clear();
    for (const auto& [id, w] : s.worn) {
      Enemy* e = sys.findEnemy(id);
      const float left = w.untilMs - sys.nowMs();
      if (!e || left <= 0.0f || w.stacks <= e->wornStacks) continue;
      e->wornBy = self.id;
      e->wornStacks = w.stacks;
      e->wornLeftMs = left;
      s.wornShown.push_back(id);
    }
  }

  void mirror(AbilitySystem& sys, Player& self, State& s) {
    self.kitDetail = packCombo(s);
    showWorn(sys, self, s);
    using namespace Arena::Tuning;
    self.resource =
        static_cast<uint8_t>(std::lround(std::clamp(s.gas, 0.0f, 100.0f)));
    self.kitMeter = static_cast<uint8_t>(
        std::lround(std::clamp(s.momentum + 100.0f, 0.0f, 200.0f)));
    self.kitX = fatigue(s);
    self.kitY = static_cast<float>(s.round);
    self.propX = wadePackHud(
        wadePackCalls(s.offered[0], s.offered[1], s.offered[2], s.taken),
        s.procs, s.headStacks, s.bodyStacks);
    if (s.down) {
      self.propY = s.countMs / W::COUNT_MS * 9.0f;
    } else if (s.sitting) {
      self.propY = static_cast<float>(s.ticksLeft);
    } else {
      // How much of the call he has landed so far.
      const CallDef def = callDef(call(s));
      int landed = 0;
      for (int n =
               std::min<int>(def.length - 1, static_cast<int>(s.seq.size()));
           n > 0; n--) {
        if (endsWith(s.seq, def.seq.data(), n)) {
          landed = n;
          break;
        }
      }
      self.propY = static_cast<float>(landed);
    }
    self.kitMode = static_cast<uint8_t>(
        (s.sitting ? WADE_SITTING_BIT : 0) | (s.down ? WADE_DOWN_BIT : 0) |
        (s.finalMs > 0.0f ? WADE_FINAL_BIT : 0) |
        (s.counterMs > 0.0f ? WADE_COUNTER_BIT : 0) |
        (s.guarding ? WADE_GUARD_BIT : 0) |
        (s.clinchOn != 0 ? WADE_CLINCH_BIT : 0) |
        (s.spent && s.finalMs <= 0.0f ? WADE_SPENT_BIT : 0) |
        (s.bellMs > 0.0f ? WADE_BELL_BIT : 0));
    // For the CPU pilot (server side): Footwork charges, and the slip's
    // counter window.
    self.kitCounter[0] = s.stepCharges;
    self.kitCounter[1] = s.headStacks;
    self.kitCounter[2] = s.bodyStacks;
    self.kitCounter[3] = s.procs;
    self.kitTimer[0] = s.counterMs;
    self.kitAnchored = s.down || s.sitting || s.plantedMs > 0.0f;
  }
};

}  // namespace

std::unique_ptr<Kit> makeWadeKit() { return std::make_unique<WadeKit>(); }
