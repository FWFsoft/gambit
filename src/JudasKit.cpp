// Judas, the Fallen Ronin (Striker): docs/design/JUDAS_DOSSIER.md. Numbers in
// include/config/JudasConfig.h.
//
// The Art of the Draw: a technique key starts a preparation, Q releases it.
// When Q comes decides the cut. Early or in the golden window it is the Owl
// blade, direct damage (the window also gives Mastery). After the window it
// is the Dark blade: Rot. Left to run out, it is the most Rot, a long
// sheathe, and on the click every wound on the enemies it struck pays out at
// once, whoever made it.
//
// Between techniques he strikes with the hilt or the sheathed sword.
//
// Kits are shared per character type, so his state lives in `state` by
// player id and is mirrored into the replicated fields (Arena::Tuning::
// JUDAS_*).

#include <algorithm>
#include <cassert>
#include <cmath>
#include <memory>
#include <unordered_map>
#include <vector>

#include "AbilitySystem.h"
#include "EffectManager.h"
#include "EnemySystem.h"
#include "Ground.h"
#include "config/JudasConfig.h"

namespace {

namespace J = Config::Judas;
using Arena::Tuning::JudasPhase;

constexpr uint32_t WOUND_FLAGS =
    DamageFlag::Dot | DamageFlag::Proc | DamageFlag::NoPoise;

class JudasKit : public Kit {
public:
  static constexpr int Q = 1, Wk = 2, E = 3, PARTING = 5, EIGHT = 6,
                       INHERIT = 7, ULT = 8, D = 10, F = 11, UNMOVED = 12,
                       DRIFT = 13, STILL = 14;

  enum class Draw : uint8_t { Early, Perfect, Late, Full, Parried };

  // One application of Rot. Each tick pays `perTick`; what it has left is
  // perTick * ticksLeft, so nothing is ever paid twice.
  struct Rot {
    float perTick = 0.0f;
    int ticksLeft = 0;
    float nextMs = J::ROT_TICK_MS;
    int slot = -1;
    uint32_t owner = 0; // an ally's, for a wound Inherit passed on
  };

  // Damage a wound still owes, and to whose name.
  struct Due {
    uint32_t enemyId, ownerId;
    int slot;
    float amount;
  };

  struct State {
    JudasPhase phase = JudasPhase::Idle;
    int slot = 0;           // the technique being prepared or sheathed
    float elapsedMs = 0.0f; // in this phase
    float castMs = 0.0f;
    float gcdEndsMs = 0.0f; // when the preparation's cooldown is over
    float dirX = 1.0f, dirY = 0.0f;
    uint32_t target = 0;
    int pulses = 0;
    std::vector<uint32_t> struck; // the click pays out these
    int mastery = 0;
    float masteryMs = 0.0f;
    int charges = J::PASSING_CHARGES;
    float rechargeMs = 0.0f;
    std::unordered_map<uint32_t, std::vector<Rot>> rot; // by enemy
    float pumpedMs = -1e9f; // the last time the Rot clock ran
    uint32_t mark = 0;      // Inherit
    float markMs = 0.0f;
    float soaked = 0.0f;  // Unmoved
    float stillMs = 0.0f; // Still Water's window
    bool parried = false; // caught one this tick
    bool sheathNext = false; // the auto: hilt first, then the sheath
    float partingMs = 0.0f, partingX = 1.0f, partingY = 0.0f;
  };

  void cast(AbilityContext &ctx, int slot) override {
    AbilitySystem &sys = ctx.sys;
    Player &self = ctx.self;
    State &s = state[self.id];
    if (slot == 0) {
      hilt(sys, self, s);
      return;
    }
    if (slot == INHERIT) {
      const Enemy *enemy = pick(sys, self, slot);
      assert(enemy && "canCast let Inherit through without a target");
      s.mark = enemy->id;
      s.markMs = J::INHERIT_MARK_MS;
      sys.fxRing(enemy->x, enemy->y, 34.0f, VfxTheme::Blood);
      return;
    }
    if (slot == UNMOVED) {
      s.phase = JudasPhase::Unmoved;
      s.slot = UNMOVED;
      s.elapsedMs = 0.0f;
      s.soaked = 0.0f;
      sys.fxRing(self.x, self.y, 44.0f, VfxTheme::Steel);
      return;
    }
    if (slot == DRIFT) {
      const float d = std::hypot(self.aimX - self.x, self.aimY - self.y);
      sys.dashPlayer(self, ctx.dirX, ctx.dirY, std::min(d, J::DRIFT_DISTANCE),
                     J::DRIFT_MS, true);
      return;
    }
    if (slot == STILL) {
      s.stillMs = J::STILL_WINDOW_MS;
      sys.fxRing(self.x, self.y, 38.0f, VfxTheme::Ice);
      return;
    }
    // Shift may still be down from the technique: Shift+Q releases too.
    if (slot == PARTING && s.phase == JudasPhase::Preparing) {
      if (self.cooldownMs[PARTING] >= J::PARTING_COOLDOWN_MS)
        self.cooldownMs[PARTING] = 0.0f; // it was ready, and still is
      slot = Q;
    }
    if (slot == Q) {
      if (s.phase == JudasPhase::Preparing) {
        // The release has no cooldown of its own: the preparation's runs on.
        self.gcdMs = std::max(0.0f, s.gcdEndsMs - sys.nowMs());
        self.actionLockMs = 0.0f;
        release(sys, self, s, drawAt(s));
      } else {
        draw(ctx, s);
      }
      return;
    }
    self.gcdMs = J::GCD_MS;
    if (slot == ULT) {
      s.phase = JudasPhase::Silence;
      s.slot = ULT;
      s.elapsedMs = 0.0f;
      s.pulses = 0;
      s.struck.clear();
      sys.kitSpan(self.id, ULT, true, "Moment of Silence");
      pulse(sys, self, s);
      return;
    }
    // Cooldowns and charges are spent by the strike, not the preparation.
    self.cooldownMs[slot] = 0.0f;
    // No lock either: a Drift or a parry right after the start must go off.
    self.actionLockMs = 0.0f;
    s.phase = JudasPhase::Preparing;
    s.slot = slot;
    s.elapsedMs = 0.0f;
    s.castMs = castTime(slot);
    s.gcdEndsMs = sys.nowMs() + J::GCD_MS;
    s.dirX = ctx.dirX;
    s.dirY = ctx.dirY;
    s.target = 0;
    if (needsTarget(slot)) {
      const Enemy *enemy = pick(sys, self, slot);
      assert(enemy && "canCast let a targeted technique through without one");
      s.target = enemy->id;
    }
  }

  bool canCast(AbilitySystem &sys, const Player &self, int slot) override {
    const State &s = state[self.id];
    if (slot == 0)
      return s.phase == JudasPhase::Idle; // never over a preparation
    if (slot == DRIFT)
      return self.forcedMs <= 0.0f && s.phase != JudasPhase::Silence &&
             s.phase != JudasPhase::Unmoved;
    if (slot == INHERIT)
      return s.phase != JudasPhase::Unmoved &&
             pick(sys, self, slot) != nullptr;
    if (slot == STILL)
      return s.phase == JudasPhase::Preparing;
    if (s.phase == JudasPhase::Preparing)
      return slot == Q || slot == PARTING;
    if (s.phase != JudasPhase::Idle)
      return false;
    if (slot == D && s.charges <= 0)
      return false;
    return !needsTarget(slot) || pick(sys, self, slot) != nullptr;
  }

  // Q releases whatever the global cooldown says.
  bool canRecast(const Player &self, int slot) const override {
    auto it = state.find(self.id);
    return (slot == Q || slot == PARTING) && it != state.end() &&
           it->second.phase == JudasPhase::Preparing;
  }

  float speedMultiplier(const Player &self) const override {
    auto it = state.find(self.id);
    if (it == state.end() || it->second.phase == JudasPhase::Idle)
      return 1.0f;
    return it->second.phase == JudasPhase::Unmoved ? 0.0f : J::PREP_MOVE;
  }

  float onTakeDamage(AbilitySystem &sys, Player &self, float damage,
                     uint32_t sourceEnemyId) override {
    State &s = state[self.id];
    if (damage <= 0.0f || sourceEnemyId == 0)
      return damage;
    if (s.phase == JudasPhase::Preparing && s.stillMs > 0.0f) {
      // The answer waits for his next tick: this may be the middle of an
      // enemy's swing. Whatever else lands before then is parried with it.
      s.parried = true;
      sys.noteGuardSlot(STILL);
      return 0.0f;
    }
    if (s.phase == JudasPhase::Unmoved) {
      s.soaked += damage;
      sys.noteGuardSlot(UNMOVED);
      return damage * J::UNMOVED_TAKEN;
    }
    return damage;
  }

  // The marked enemy's wounds go to those around it. It is called while the
  // wounds are still on it, and they go with it right after.
  void onEnemyDying(AbilitySystem &sys, Player &self,
                    const Enemy &enemy) override {
    State &s = state[self.id];
    if (s.mark != enemy.id)
      return;
    s.mark = 0;
    std::vector<Due> left;
    collect(sys, s, enemy.id, left);
    inherit(sys, self, s, enemy.id, enemy.x, enemy.y, left);
  }

  void tick(AbilitySystem &sys, Player &self, float dtMs) override {
    State &s = state[self.id];
    if (s.mastery > 0) {
      s.masteryMs -= dtMs;
      if (s.masteryMs <= 0.0f) {
        s.mastery--;
        s.masteryMs = J::MASTERY_DECAY_MS;
      }
      sys.kitNote(self.id, "mastery.stackSeconds", s.mastery * dtMs / 1000.0f);
    }
    if (s.charges < J::PASSING_CHARGES) {
      s.rechargeMs -= dtMs;
      if (s.rechargeMs <= 0.0f) {
        s.charges++;
        s.rechargeMs = J::PASSING_RECHARGE_MS;
      }
    }

    if (s.mark != 0) {
      s.markMs -= dtMs;
      // A dead one keeps its mark: Rot can kill before this runs, and
      // onEnemyDying, which needs the mark, comes later in the same tick.
      if (s.markMs <= 0.0f || !sys.findEnemy(s.mark))
        s.mark = 0;
    }
    if (s.partingMs > 0.0f) {
      s.partingMs -= dtMs;
      cutShots(sys, self, s);
    }

    // Hard control drops a preparation, and stops R for good. The sheathe
    // after a full cast goes on: that strike has landed.
    const auto mods = sys.effects().calculateModifiers(self.id, false);
    if (!mods.canAct || !mods.canUseAbilities) {
      if (s.phase == JudasPhase::Preparing) {
        sys.kitNote(self.id, "draw.interrupted");
        toIdle(s);
      } else if (s.phase == JudasPhase::Silence) {
        sys.kitSpan(self.id, ULT, false, "interrupted");
        toIdle(s);
      } else if (s.phase == JudasPhase::Unmoved) {
        toIdle(s);
      }
    }
    if (s.parried) {
      s.parried = false;
      if (s.phase == JudasPhase::Preparing) {
        sys.kitNote(self.id, "still.parried");
        sys.fxRing(self.x, self.y, 60.0f, VfxTheme::Ice);
        // At least what a golden draw is worth, however early it came.
        s.elapsedMs = std::max(s.elapsedMs, J::WINDOW_START * s.castMs);
        release(sys, self, s, Draw::Parried);
        gainMastery(sys, self, s);
      }
    }
    s.stillMs = s.phase == JudasPhase::Preparing
                    ? std::max(0.0f, s.stillMs - dtMs)
                    : 0.0f;

    s.elapsedMs += dtMs;
    switch (s.phase) {
    case JudasPhase::Idle:
      break;
    case JudasPhase::Preparing:
      if (s.elapsedMs >= s.castMs)
        release(sys, self, s, Draw::Full);
      break;
    case JudasPhase::Sheathing:
      if (s.elapsedMs >= J::SHEATHE_MS)
        click(sys, self, s);
      break;
    case JudasPhase::Unmoved:
      if (self.forcedMs > 0.0f) {
        toIdle(s); // moved after all
      } else if (s.elapsedMs >= J::UNMOVED_MS) {
        answer(sys, self, s);
      }
      break;
    case JudasPhase::Silence:
      while (s.pulses < J::SILENCE_PULSES &&
             s.elapsedMs >= s.pulses * J::SILENCE_PULSE_MS)
        pulse(sys, self, s);
      if (s.elapsedMs >= J::SILENCE_MS) {
        sys.kitSpan(self.id, ULT, false, "the click");
        click(sys, self, s);
      }
      break;
    }
    mirror(self, s);
  }

  // Death takes the click with it. Rot already on them stays.
  bool onLethal(AbilitySystem &sys, Player &self) override {
    State &s = state[self.id];
    if (s.phase == JudasPhase::Silence)
      sys.kitSpan(self.id, ULT, false, "died");
    toIdle(s);
    s.mastery = 0;
    mirror(self, s);
    return false;
  }

  void tutorialSet(AbilitySystem& sys, Player& self, const std::string& what,
                   float value, uint32_t entity) override {
    (void)sys;
    (void)entity;
    State& s = state[self.id];
    if (what == "charges") {
      s.charges = static_cast<int>(value);
      return;
    }
    if (what == "mastery") {
      s.mastery = static_cast<int>(value);
      s.masteryMs = J::MASTERY_DECAY_MS;
      return;
    }
    if (what == "rot") {  // wounds on this enemy, `value` damage in all
      Enemy* e = sys.findEnemy(entity);
      assert(e);
      addRot(sys, self, s, *e, value, Q);
      return;
    }
    assert(false && "unknown tutorial value");
  }

  void onRoundStart(Player &self) override {
    state[self.id] = State{};
    mirror(self, state[self.id]);
  }

private:
  std::unordered_map<uint32_t, State> state;

  static bool needsTarget(int slot) {
    return slot == E || slot == D || slot == INHERIT;
  }

  static float castTime(int slot) {
    switch (slot) {
    case Wk:
      return J::CRESCENT_CAST_MS;
    case E:
      return J::CROSSCUT_CAST_MS;
    case F:
      return J::SEVER_CAST_MS;
    case D:
      return J::PASSING_CAST_MS;
    case PARTING:
      return J::PARTING_CAST_MS;
    case EIGHT:
      return J::EIGHT_CAST_MS;
    default:
      assert(false && "not a prepared technique");
      return 1.0f;
    }
  }

  static float windowEnd(const State &s) {
    return J::WINDOW_START * s.castMs + J::WINDOW_MS;
  }

  static Draw drawAt(const State &s) {
    if (s.elapsedMs < J::WINDOW_START * s.castMs)
      return Draw::Early;
    return s.elapsedMs < windowEnd(s) ? Draw::Perfect : Draw::Late;
  }

  static float mastery(const State &s) {
    return 1.0f + J::MASTERY_DAMAGE * s.mastery;
  }

  static void toIdle(State &s) {
    s.phase = JudasPhase::Idle;
    s.elapsedMs = 0.0f;
    s.target = 0;
    s.struck.clear();
  }

  static float reach(int slot) {
    return slot == D         ? J::PASSING_RANGE
           : slot == INHERIT ? J::INHERIT_RANGE
                             : J::CROSSCUT_RANGE;
  }

  // The enemy nearest the cursor that the technique can reach.
  static const Enemy *pick(AbilitySystem &sys, const Player &self, int slot) {
    const Enemy *best = nullptr;
    float bestD = J::TARGET_PICK;
    for (const auto &[id, enemy] : sys.enemySystem().getEnemies()) {
      (void)id;
      if (enemy.state == EnemyState::Dead || enemy.health <= 0.0f)
        continue;
      if (std::hypot(enemy.x - self.x, enemy.y - self.y) - enemy.radius >
          reach(slot))
        continue;
      const float d =
          std::hypot(enemy.x - self.aimX, enemy.y - self.aimY) - enemy.radius;
      if (d < bestD || (d == bestD && best && enemy.id < best->id)) {
        bestD = d;
        best = &enemy;
      }
    }
    return best;
  }

  // ---- strikes --------------------------------------------------------------
  // The auto attack lands at once on the target it was aimed at. Hilt and
  // sheathed sword take turns (castVariant 0 and 1); the damage is the same.
  static void hilt(AbilitySystem &sys, Player &self, State &s) {
    self.actionLockMs = 0.0f; // it must not swallow the next technique
    s.sheathNext = !s.sheathNext;
    self.castVariant = s.sheathNext ? 0 : 1;
    Enemy *target = sys.findEnemy(self.castTargetId);
    if (!target || target->state == EnemyState::Dead)
      return;
    const float dx = target->x - self.x, dy = target->y - self.y;
    const float d = std::max(1.0f, std::hypot(dx, dy));
    sys.fxSlash(self.x, self.y, dx / d, dy / d, J::HILT_REACH, 40.0f,
                VfxTheme::Steel, self.id, self.castVariant == 1);
    sys.damageEnemy(self.id, *target, J::HILT_DAMAGE,
                    DamageFlag::Basic | DamageFlag::Melee);
  }

  void draw(AbilityContext &ctx, State &s) {
    AbilitySystem &sys = ctx.sys;
    Player &self = ctx.self;
    self.gcdMs = J::GCD_MS;
    const Ground::Vec far = Ground::along(ctx.dirX, ctx.dirY, J::DRAW_RANGE);
    const float x1 = self.x + far.x, y1 = self.y + far.y;
    sys.fxBeam(self.x, self.y, x1, y1, J::DRAW_HALF_WIDTH, 120.0f,
               VfxTheme::Steel);
    const float damage = J::DRAW_DAMAGE * mastery(s);
    sys.enemiesInLine(self.x, self.y, x1, y1, J::DRAW_HALF_WIDTH,
                      [&](Enemy &enemy) {
                        sys.damageEnemy(self.id, enemy, damage);
                      });
    sys.kitNote(self.id, "draw.standalone");
  }

  void release(AbilitySystem &sys, Player &self, State &s, Draw how) {
    const int slot = s.slot;
    AbilitySystem::CreditSlot credit(sys, self.id, slot);
    const float share = std::clamp(s.elapsedMs / s.castMs, 0.0f, 1.0f);
    const float charge = J::CHARGE_MIN + J::CHARGE_GAIN * share;

    if (needsTarget(slot)) {
      const Enemy *enemy = sys.findEnemy(s.target);
      if (!enemy || enemy->state == EnemyState::Dead ||
          std::hypot(enemy->x - self.x, enemy->y - self.y) - enemy->radius >
              reach(slot) + J::TARGET_SLACK) {
        // Nothing there to cut: no strike, nothing spent but the time.
        sys.kitNote(self.id, "draw.fizzled");
        toIdle(s);
        return;
      }
      const float d = std::hypot(enemy->x - self.x, enemy->y - self.y);
      if (d > 0.001f) {
        s.dirX = (enemy->x - self.x) / d;
        s.dirY = (enemy->y - self.y) / d;
      }
    }

    static const char *const notes[] = {"draw.early", "draw.perfect",
                                        "draw.late", "draw.full", "draw.parried"};
    sys.kitNote(self.id, notes[static_cast<int>(how)]);
    s.struck.clear();
    s.elapsedMs = 0.0f;
    s.phase = how == Draw::Full ? JudasPhase::Sheathing : JudasPhase::Idle;

    const VfxTheme theme =
        isDark(how) ? VfxTheme::Blood : VfxTheme::Steel;
    switch (slot) {
    case Wk: {
      const Ground::Vec far = Ground::along(s.dirX, s.dirY, J::CRESCENT_RANGE);
      const float x1 = self.x + far.x, y1 = self.y + far.y;
      sys.fxSlash(self.x, self.y, s.dirX, s.dirY, J::CRESCENT_RANGE, 40.0f,
                  theme, self.id);
      strike(sys, self, s, slot, how, line(sys, self.x, self.y, x1, y1,
                                     J::CRESCENT_HALF_WIDTH),
             J::CRESCENT_DAMAGE * charge, 1.0f);
      break;
    }
    case E: {
      self.cooldownMs[E] = J::CROSSCUT_COOLDOWN_MS;
      Enemy *enemy = sys.findEnemy(s.target);
      // Deeper first, then the cut: its own Rot is not extended by itself.
      extend(sys, self, s, *enemy, J::CROSSCUT_EXTEND_MS);
      sys.fxSlash(enemy->x, enemy->y, s.dirX, s.dirY, 60.0f, 120.0f, theme,
                  self.id);
      strike(sys, self, s, slot, how, {enemy->id}, J::CROSSCUT_DAMAGE * charge,
             1.0f);
      break;
    }
    case F: {
      self.cooldownMs[F] = J::SEVER_COOLDOWN_MS;
      const Ground::Vec far = Ground::along(s.dirX, s.dirY, J::SEVER_RANGE);
      const float x1 = self.x + far.x, y1 = self.y + far.y;
      sys.fxBeam(self.x, self.y, x1, y1, J::SEVER_HALF_WIDTH, 220.0f, theme);
      strike(sys, self, s, slot, how,
             line(sys, self.x, self.y, x1, y1, J::SEVER_HALF_WIDTH),
             J::SEVER_DAMAGE * charge, J::SEVER_BEHIND);
      break;
    }
    case D: {
      if (s.charges == J::PASSING_CHARGES)
        s.rechargeMs = J::PASSING_RECHARGE_MS;
      assert(s.charges > 0);
      s.charges--;
      const float x0 = self.x, y0 = self.y;
      sys.dashPlayer(self, s.dirX, s.dirY, J::PASSING_DISTANCE,
                     J::PASSING_DASH_MS, true);
      // The cut lands where he actually passed: a wall ends both.
      const uint32_t id = self.id;
      sys.schedule(J::PASSING_DASH_MS + 1.0f, [this, &sys, id, x0, y0, how,
                                               charge, theme] {
        Player *me = sys.findPlayer(id);
        if (!me || !me->isAlive())
          return;
        State &now = state[id];
        AbilitySystem::CreditSlot passing(sys, id, D);
        sys.fxDashTrail(x0, y0, me->x, me->y, theme);
        strike(sys, *me, now, D, how,
               line(sys, x0, y0, me->x, me->y, J::PASSING_HALF_WIDTH),
               J::PASSING_DAMAGE * charge, 1.0f);
      });
      break;
    }
    case PARTING: {
      self.cooldownMs[PARTING] = J::PARTING_COOLDOWN_MS;
      sys.fxSlash(self.x, self.y, s.dirX, s.dirY, J::PARTING_RANGE,
                  2.0f * J::PARTING_HALF_DEG,
                  theme, self.id);
      s.partingMs = J::PARTING_LINGER_MS;
      s.partingX = s.dirX;
      s.partingY = s.dirY;
      cutShots(sys, self, s);
      std::vector<uint32_t> ids;
      sys.enemiesInCone(self.x, self.y, s.dirX, s.dirY, J::PARTING_RANGE,
                        J::PARTING_HALF_DEG,
                        [&](Enemy &enemy) { ids.push_back(enemy.id); });
      std::sort(ids.begin(), ids.end());
      strike(sys, self, s, slot, how, ids, J::PARTING_DAMAGE * charge, 1.0f);
      break;
    }
    case EIGHT: {
      self.cooldownMs[EIGHT] = J::EIGHT_COOLDOWN_MS;
      sys.fxSlash(self.x, self.y, s.dirX, s.dirY, J::EIGHT_RADIUS, 360.0f,
                  theme, self.id);
      std::vector<uint32_t> ids;
      sys.enemiesInCircle(self.x, self.y, J::EIGHT_RADIUS,
                          [&](Enemy &enemy) { ids.push_back(enemy.id); });
      std::sort(ids.begin(), ids.end());
      strike(sys, self, s, slot, how, ids, J::EIGHT_DAMAGE * charge, 1.0f);
      break;
    }
    default:
      assert(false && "released something that is not a technique");
    }
  }

  // Who a cut along this line meets, nearest first.
  static std::vector<uint32_t> line(AbilitySystem &sys, float x0, float y0,
                                    float x1, float y1, float halfWidth) {
    std::vector<std::pair<float, uint32_t>> met;
    const float dx = x1 - x0, dy = y1 - y0;
    sys.enemiesInLine(x0, y0, x1, y1, halfWidth, [&](Enemy &enemy) {
      met.push_back({(enemy.x - x0) * dx + (enemy.y - y0) * dy, enemy.id});
    });
    std::sort(met.begin(), met.end());
    std::vector<uint32_t> ids;
    for (const auto &m : met)
      ids.push_back(m.second);
    return ids;
  }

  // `behind`: the share everyone after the first enemy takes.
  void strike(AbilitySystem &sys, Player &self, State &s, int slot, Draw how,
              const std::vector<uint32_t> &ids, float damage, float behind) {
    const float full = damage * mastery(s);
    bool hit = false;
    for (size_t i = 0; i < ids.size(); i++) {
      Enemy *enemy = sys.findEnemy(ids[i]);
      if (!enemy || enemy->state == EnemyState::Dead)
        continue;
      hit = true;
      const float amount = i == 0 ? full : full * behind;
      if (isDark(how))
        addRot(sys, self, s, *enemy, amount, slot);
      else
        sys.damageEnemy(self.id, *enemy, amount);
      if (how == Draw::Full)
        s.struck.push_back(ids[i]);
    }
    if (hit && how == Draw::Perfect) {
      // One stack for the technique, however many it cut.
      gainMastery(sys, self, s);
    }
  }

  static bool isDark(Draw how) {
    return how == Draw::Late || how == Draw::Full;
  }

  static void gainMastery(AbilitySystem &sys, Player &self, State &s) {
    s.mastery = std::min(s.mastery + 1, J::MASTERY_MAX);
    s.masteryMs = J::MASTERY_DECAY_MS;
    sys.fxRing(self.x, self.y, 40.0f, VfxTheme::Holy);
  }

  static void cutShots(AbilitySystem &sys, Player &self, State &s) {
    const int cut =
        sys.destroyEnemyProjectiles(self.x, self.y, J::PARTING_RANGE,
                                    s.partingX, s.partingY,
                                    J::PARTING_HALF_DEG);
    if (cut > 0)
      sys.kitNote(self.id, "parting.cut", static_cast<float>(cut));
  }

  // Unmoved is over: he gives it back, with the Owl blade.
  void answer(AbilitySystem &sys, Player &self, State &s) {
    AbilitySystem::CreditSlot credit(sys, self.id, UNMOVED);
    const float damage =
        std::min(J::UNMOVED_CAP,
                 J::UNMOVED_BASE + J::UNMOVED_SHARE * s.soaked) *
        mastery(s);
    sys.kitNote(self.id, "unmoved.soaked", s.soaked);
    toIdle(s);
    sys.fxRing(self.x, self.y, J::UNMOVED_RADIUS, VfxTheme::Steel);
    sys.enemiesInCircle(self.x, self.y, J::UNMOVED_RADIUS, [&](Enemy &enemy) {
      sys.damageEnemy(self.id, enemy, damage);
    });
  }

  void pulse(AbilitySystem &sys, Player &self, State &s) {
    AbilitySystem::CreditSlot credit(sys, self.id, ULT);
    s.pulses++;
    sys.fxRing(self.x, self.y, J::SILENCE_RADIUS, VfxTheme::Blood);
    sys.enemiesInCircle(self.x, self.y, J::SILENCE_RADIUS, [&](Enemy &enemy) {
      extend(sys, self, s, enemy, J::SILENCE_EXTEND_MS);
      addRot(sys, self, s, enemy, J::SILENCE_DAMAGE * mastery(s), ULT);
      if (std::find(s.struck.begin(), s.struck.end(), enemy.id) ==
          s.struck.end())
        s.struck.push_back(enemy.id);
    });
  }

  // ---- wounds ---------------------------------------------------------------
  void addRot(AbilitySystem &sys, Player &self, State &s, Enemy &enemy,
              float total, int slot) {
    if (enemy.isPrisoner() || total <= 0.0f)
      return;
    Rot rot;
    rot.ticksLeft = static_cast<int>(J::ROT_MS / J::ROT_TICK_MS);
    rot.perTick = total / static_cast<float>(rot.ticksLeft);
    rot.slot = slot;
    rot.owner = self.id;
    hold(sys, self.id, s, enemy.id, rot);
  }

  void hold(AbilitySystem &sys, uint32_t selfId, State &s, uint32_t enemyId,
            const Rot &rot) {
    s.rot[enemyId].push_back(rot);
    // Its clock is a timer, not tick(): Rot outlives him. A new round drops
    // timers, so a clock that has gone quiet is started again.
    if (sys.nowMs() - s.pumpedMs > 500.0f) {
      s.pumpedMs = sys.nowMs();
      pumpLater(sys, selfId);
    }
  }

  static constexpr float PUMP_MS = 100.0f;

  void pumpLater(AbilitySystem &sys, uint32_t id) {
    sys.schedule(PUMP_MS, [this, &sys, id] { pump(sys, id); });
  }

  void pump(AbilitySystem &sys, uint32_t id) {
    State &s = state[id];
    const float dtMs = sys.nowMs() - s.pumpedMs;
    s.pumpedMs = sys.nowMs();
    // A tick can kill, and a death can reach back in here: walk a copy of
    // the ids and look each one up again.
    std::vector<uint32_t> ids;
    for (const auto &entry : s.rot)
      ids.push_back(entry.first);
    std::sort(ids.begin(), ids.end());
    for (uint32_t enemyId : ids) {
      Enemy *enemy = sys.findEnemy(enemyId);
      if (!enemy || enemy->state == EnemyState::Dead) {
        s.rot.erase(enemyId);
        continue;
      }
      std::vector<Due> due;
      auto &rots = s.rot[enemyId];
      for (Rot &rot : rots) {
        rot.nextMs -= dtMs;
        while (rot.nextMs <= 0.0f && rot.ticksLeft > 0) {
          rot.nextMs += J::ROT_TICK_MS;
          rot.ticksLeft--;
          due.push_back({enemyId, rot.owner, rot.slot, rot.perTick});
        }
      }
      rots.erase(std::remove_if(rots.begin(), rots.end(),
                                [](const Rot &r) { return r.ticksLeft <= 0; }),
                 rots.end());
      if (rots.empty())
        s.rot.erase(enemyId);
      for (const Due &tick : due)
        pay(sys, tick.ownerId, enemyId, tick.slot, tick.amount);
    }
    if (s.rot.empty()) {
      s.pumpedMs = -1e9f;
    } else {
      pumpLater(sys, id);
    }
  }

  static float pay(AbilitySystem &sys, uint32_t ownerId, uint32_t enemyId,
                   int slot, float amount) {
    Enemy *enemy = sys.findEnemy(enemyId);
    if (!enemy || enemy->state == EnemyState::Dead || amount <= 0.0f)
      return 0.0f;
    AbilitySystem::CreditSlot credit(sys, ownerId, slot);
    return sys.damageEnemy(ownerId, *enemy, amount, WOUND_FLAGS);
  }

  // Adds real ticks to every wound on `enemy`, up to the cap.
  void extend(AbilitySystem &sys, Player &self, State &s, Enemy &enemy,
              float extraMs) {
    auto it = s.rot.find(enemy.id);
    if (it != s.rot.end()) {
      const int most =
          static_cast<int>((J::ROT_MS + J::EXTEND_CAP_MS) / J::ROT_TICK_MS);
      const int extra = static_cast<int>(extraMs / J::ROT_TICK_MS);
      for (Rot &rot : it->second)
        rot.ticksLeft = std::max(rot.ticksLeft,
                                 std::min(rot.ticksLeft + extra, most));
    }
    ActiveEffects &fx = sys.effects().mutableEffects(enemy.id, true);
    for (EffectType type : {EffectType::Wound, EffectType::Poison}) {
      EffectInstance *e = fx.findEffect(type);
      if (!e)
        continue;
      const float most =
          EffectRegistry::get(type).baseDuration + J::EXTEND_CAP_MS;
      const float after = std::max(
          e->remainingDuration, std::min(e->remainingDuration + extraMs, most));
      sys.kitNote(self.id, "wounds.extendedSeconds",
                  (after - e->remainingDuration) / 1000.0f);
      e->remainingDuration = after;
    }
  }

  // What an effect still has to deal: its remaining whole ticks. One that
  // would land on the very end never does (EffectManager expires it first).
  static float left(const EffectInstance &e) {
    const float ticks =
        std::ceil((e.lastTickTime + e.remainingDuration) / 1000.0f) - 1.0f;
    return std::max(0.0f, ticks) *
           EffectRegistry::get(e.type).baseIntensity * e.stacks;
  }

  // Takes every wound off an enemy and says what each still owed.
  static void collect(AbilitySystem &sys, State &s, uint32_t enemyId,
                      std::vector<Due> &due) {
    auto it = s.rot.find(enemyId);
    if (it != s.rot.end()) {
      for (const Rot &rot : it->second)
        due.push_back({enemyId, rot.owner, rot.slot,
                       rot.perTick * static_cast<float>(rot.ticksLeft)});
      s.rot.erase(it);
    }
    ActiveEffects &fx = sys.effects().mutableEffects(enemyId, true);
    for (EffectType type : {EffectType::Wound, EffectType::Poison}) {
      const EffectInstance *e = fx.findEffect(type);
      if (!e)
        continue;
      due.push_back({enemyId, e->sourceId, e->creditSlot, left(*e)});
      fx.removeEffect(type);
    }
  }

  // Splits what is owed among the nearest enemies to (x, y), as wounds that
  // tick for their old owners. The sum stays the same, and it is not marked
  // again, so it cannot spread twice.
  void inherit(AbilitySystem &sys, Player &self, State &s, uint32_t fromId,
               float x, float y, const std::vector<Due> &due) {
    if (due.empty())
      return;
    std::vector<std::pair<float, uint32_t>> heirs;
    sys.enemiesInCircle(x, y, J::INHERIT_SPREAD, [&](Enemy &enemy) {
      if (enemy.id != fromId && !enemy.isPrisoner())
        heirs.push_back({std::hypot(enemy.x - x, enemy.y - y), enemy.id});
    });
    if (heirs.empty())
      return;
    std::sort(heirs.begin(), heirs.end());
    if (heirs.size() > static_cast<size_t>(J::INHERIT_MOST))
      heirs.resize(J::INHERIT_MOST);
    float passed = 0.0f;
    for (const Due &d : due) {
      if (d.amount <= 0.0f)
        continue;
      Rot rot;
      rot.ticksLeft = static_cast<int>(J::ROT_MS / J::ROT_TICK_MS);
      rot.perTick = d.amount / static_cast<float>(rot.ticksLeft * heirs.size());
      rot.slot = d.slot;
      rot.owner = d.ownerId;
      for (const auto &heir : heirs)
        hold(sys, self.id, s, heir.second, rot);
      passed += d.amount;
    }
    for (const auto &heir : heirs) {
      if (const Enemy *enemy = sys.findEnemy(heir.second))
        sys.fxBeam(x, y, enemy->x, enemy->y, 6.0f, 260.0f, VfxTheme::Blood);
    }
    sys.kitNote(self.id, "inherit.passed", passed);
  }

  // The blade is home: every wound on the enemies it struck pays what it
  // had left, once, to whoever made it.
  void click(AbilitySystem &sys, Player &self, State &s) {
    std::vector<Due> due;
    const std::vector<uint32_t> struck = s.struck;
    toIdle(s);
    // Take every wound off first. A death or a proc while they pay out
    // cannot pay one twice, and a wound made by the payout stays.
    for (uint32_t enemyId : struck) {
      const Enemy *enemy = sys.findEnemy(enemyId);
      if (enemy && enemy->state != EnemyState::Dead)
        collect(sys, s, enemyId, due);
    }
    sys.fxRing(self.x, self.y, 60.0f, VfxTheme::Steel);
    float own = 0.0f, allies = 0.0f;
    // The marked enemy can die on its first wound: the rest are passed on.
    const uint32_t marked = s.mark;
    float markX = 0.0f, markY = 0.0f;
    if (const Enemy *enemy = marked ? sys.findEnemy(marked) : nullptr) {
      markX = enemy->x;
      markY = enemy->y;
    }
    std::vector<Due> unpaid;
    for (const Due &d : due) {
      if (marked != 0 && d.enemyId == marked) {
        const Enemy *enemy = sys.findEnemy(marked);
        if (!enemy || enemy->state == EnemyState::Dead) {
          unpaid.push_back(d);
          continue;
        }
      }
      const float dealt = pay(sys, d.ownerId, d.enemyId, d.slot, d.amount);
      (d.ownerId == self.id ? own : allies) += dealt;
      if (dealt > 0.0f) {
        if (const Enemy *enemy = sys.findEnemy(d.enemyId))
          sys.fxBurst(enemy->x, enemy->y, 50.0f, VfxTheme::Blood);
      }
    }
    inherit(sys, self, s, marked, markX, markY, unpaid);
    // Brought forward, not dealt by him: the owners' damage counts it.
    sys.kitNote(self.id, "accelerated.own", own);
    sys.kitNote(self.id, "accelerated.allies", allies);
    sys.kitNote(self.id, "accelerated.clicks");
  }

  void mirror(Player &self, const State &s) {
    self.resource = static_cast<uint8_t>(s.mastery);
    self.kitMode = Arena::Tuning::judasMode(s.phase, s.slot);
    float whole = 0.0f;
    if (s.phase == JudasPhase::Preparing)
      whole = s.castMs;
    else if (s.phase == JudasPhase::Sheathing)
      whole = J::SHEATHE_MS;
    else if (s.phase == JudasPhase::Silence)
      whole = J::SILENCE_MS;
    else if (s.phase == JudasPhase::Unmoved)
      whole = J::UNMOVED_MS;
    self.kitMeter = whole <= 0.0f
                        ? 0
                        : static_cast<uint8_t>(std::lround(
                              std::clamp(s.elapsedMs / whole, 0.0f, 1.0f) *
                              200.0f));
    self.kitX = s.phase == JudasPhase::Preparing ? J::WINDOW_START : 0.0f;
    self.kitY =
        s.phase == JudasPhase::Preparing ? windowEnd(s) / s.castMs : 0.0f;
    self.propX = s.mastery > 0 ? s.masteryMs : 0.0f;
    self.propY = static_cast<float>(s.charges);
  }
};

} // namespace

std::unique_ptr<Kit> makeJudasKit() { return std::make_unique<JudasKit>(); }
