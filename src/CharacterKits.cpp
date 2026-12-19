// Character kits. Each class implements one character from the "Character
// Concepts" design doc on top of AbilitySystem's helpers. Text for the HUD
// lives in ArenaData.cpp; numbers here are prototype tuning.
//
// Slots: 0 = LMB, 1 = RMB (hold), 2 = Q, 3 = LSHIFT.
// Per-player state lives in Player::kitTimer / kitCounter / kitTarget; each
// kit documents how it uses them.

#include <algorithm>
#include <cassert>
#include <cmath>
#include <functional>
#include <limits>
#include <memory>
#include <unordered_map>
#include <utility>
#include <vector>

#include "AbilitySystem.h"
#include "CollisionSystem.h"
#include "EffectManager.h"
#include "EnemySystem.h"
#include "HealthLedger.h"
#include "Infusions.h"
#include "Logger.h"

namespace {

using Arena::CharacterId::Gravon;
using Arena::CharacterId::Isaac;
using Arena::CharacterId::Jeff;
using Arena::CharacterId::Kade;
using Arena::CharacterId::Mina;
using Arena::CharacterId::Nolan;
using Arena::CharacterId::Nyx;
using Arena::CharacterId::Presidente;
using Arena::CharacterId::Suds;
using Arena::CharacterId::Volgore;
using Arena::CharacterId::Wade;
using Arena::CharacterId::Zephyr;

float dist(float x0, float y0, float x1, float y1) {
  float dx = x1 - x0;
  float dy = y1 - y0;
  return std::sqrt(dx * dx + dy * dy);
}

// Point `range` away from the player toward the cursor, or the cursor itself
// if it is closer than that.
void aimPoint(const AbilityContext& ctx, float range, float& outX,
              float& outY) {
  float d = dist(ctx.self.x, ctx.self.y, ctx.aimX, ctx.aimY);
  float reach = std::min(d, range);
  outX = ctx.self.x + ctx.dirX * reach;
  outY = ctx.self.y + ctx.dirY * reach;
  ctx.sys.clampToWorld(outX, outY);
}

Player* autoAttackAlly(AbilitySystem& sys, const Player& self) {
  if (!(self.controlFlags & ControlFlags::TargetAlly)) return nullptr;
  return sys.findPlayer(self.castTargetId);
}

// Try the requested point and nearby offsets so a carrier at a wall still
// gives the caster somewhere safe to stand.
bool blinkNear(AbilitySystem& sys, Player& self, float x, float y) {
  constexpr float radius = Arena::Tuning::PLAYER_RADIUS;
  constexpr float offsets[][2] = {{0, 0}, {1, 0},  {-1, 0}, {0, 1},  {0, -1},
                                  {1, 1}, {-1, 1}, {1, -1}, {-1, -1}};
  const auto* collision = sys.collisionSystem();
  for (float reach : {radius * 2.0f, radius * 4.0f}) {
    for (const auto& offset : offsets) {
      float tx = x + offset[0] * reach;
      float ty = y + offset[1] * reach;
      sys.clampToWorld(tx, ty);
      if (collision && !collision->isPositionValid(tx, ty, radius)) continue;
      sys.blinkPlayer(self, tx, ty);
      return true;
    }
  }
  return false;
}

void doubleStacks(AbilitySystem& sys, uint32_t entityId, bool isEnemy,
                  EffectType type) {
  ActiveEffects& fx = sys.effects().mutableEffects(entityId, isEnemy);
  if (EffectInstance* effect = fx.findEffect(type)) {
    int maxStacks = EffectRegistry::get(type).maxStacks;
    effect->stacks =
        static_cast<uint8_t>(std::min(effect->stacks * 2, maxStacks));
    effect->remainingDuration =
        std::max(effect->remainingDuration, EffectRegistry::get(type).baseDuration);
  }
}

// ===========================================================================
// Suds Sullivan, the Brew Brawler (Defender)
// ===========================================================================
class SudsKit : public Kit {
 public:
  // tauntMs > 0: the brew also taunts what it splashes (Round's On Me!).
  static void brewSplash(AbilitySystem& sys, uint32_t sudsId, float x, float y,
                         uint32_t flags, float tauntMs = 0.0f) {
    const float radius = 70.0f;
    sys.fxBurst(x, y, radius, VfxTheme::Brew);
    sys.enemiesInCircle(x, y, radius, [&](Enemy& enemy) {
      uint32_t enemyId = enemy.id;
      sys.damageEnemy(sudsId, enemy, 10.0f, flags);
      // Damage first, then the suds: the Guard is for the *next* hit.
      if (Enemy* still = sys.findEnemy(enemyId)) {
        sys.applyToEnemy(*still, EffectType::Guard, 3, sudsId);
        if (tauntMs > 0.0f) sys.tauntEnemy(sudsId, *still, tauntMs);
      }
    });
    sys.playersInCircle(x, y, radius, [&](Player& ally) {
      sys.applyToPlayer(ally, EffectType::Guard, 3, sudsId);
    });
  }

  static void tossBrew(AbilitySystem& sys, Player& self, float x, float y,
                       uint32_t flags, float tauntMs = 0.0f) {
    const float flightMs = BREW_FLIGHT_MS;
    sys.fxLob(self.x, self.y, x, y, 70.0f, flightMs, VfxTheme::Brew, 2);
    AbilitySystem* s = &sys;
    uint32_t sudsId = self.id;
    sys.schedule(flightMs, [s, sudsId, x, y, flags, tauntMs]() {
      brewSplash(*s, sudsId, x, y, flags, tauntMs);
    });
  }

  static constexpr float BREW_FLIGHT_MS = 300.0f;

  // The brew splashes where the target will be when it comes down.
  float attackTravelMs(float distance) const override {
    (void)distance;
    return BREW_FLIGHT_MS;
  }

  void cast(AbilityContext& ctx, int slot) override {
    AbilitySystem& sys = ctx.sys;
    Player& self = ctx.self;
    uint32_t selfId = self.id;

    if (slot == 0) {
      // Brew Toss
      float x, y;
      aimPoint(ctx, 420.0f, x, y);
      tossBrew(sys, self, x, y, DamageFlag::Basic);
    } else if (slot == 1) {
      // Frothy Cleanse
      float range = 170.0f + 130.0f * ctx.charge;
      float half = 35.0f + 10.0f * ctx.charge;
      float stunMs = 1200.0f + 800.0f * ctx.charge;
      sys.fxCone(self.x, self.y, ctx.dirX, ctx.dirY, range, half * 2.0f,
                 VfxTheme::Brew);
      sys.enemiesInCone(self.x, self.y, ctx.dirX, ctx.dirY, range, half,
                        [&](Enemy& enemy) {
                          uint32_t enemyId = enemy.id;
                          sys.effects().removeEffect(enemyId, true,
                                                     EffectType::Guard);
                          sys.effects().removeEffect(enemyId, true,
                                                     EffectType::Wound);
                          sys.applyToEnemy(enemy, EffectType::Stunned, 1,
                                           selfId, stunMs);
                          sys.damageEnemy(selfId, enemy, 8.0f);
                        });
      auto refresh = [&](Player& ally) {
        sys.creditCleanse(selfId, ally.id, EffectType::Wound);
        sys.effects().removeEffect(ally.id, false, EffectType::Wound);
        sys.effects().removeEffect(ally.id, false, EffectType::Guard);
        sys.applyToPlayer(ally, EffectType::Berserk, 1, selfId);
      };
      sys.playersInCone(self.x, self.y, ctx.dirX, ctx.dirY, range, half,
                        refresh);
    } else if (slot == 2) {
      // Round's On Me!
      float x, y;
      aimPoint(ctx, 420.0f, x, y);
      AbilitySystem* s = &sys;
      for (int i = 0; i < 6; i++) {
        float ox = sys.randomRange(-85.0f, 85.0f);
        float oy = sys.randomRange(-85.0f, 85.0f);
        if (i == 0) ox = oy = 0.0f;
        sys.schedule(i * 130.0f, [s, selfId, x, y, ox, oy]() {
          Player* suds = s->findPlayer(selfId);
          if (!suds || suds->isDead()) return;
          // The round is on Suds: everyone it splashes comes for him.
          tossBrew(*s, *suds, x + ox, y + oy, DamageFlag::None,
                   Arena::Tuning::DEFENDER_TAUNT_MS);
        });
      }
    } else if (slot == 3) {
      // What's In This Stuff?
      const float radius = 260.0f;
      sys.fxRing(self.x, self.y, radius, VfxTheme::Brew);
      sys.fxBurst(self.x, self.y, radius * 0.5f, VfxTheme::Brew);
      sys.enemiesInCircle(self.x, self.y, radius, [&](Enemy& enemy) {
        doubleStacks(sys, enemy.id, true, EffectType::Guard);
        doubleStacks(sys, enemy.id, true, EffectType::Wound);
        sys.applyToEnemy(enemy, EffectType::Weakened, 2, selfId);
      });
      sys.playersInCircle(self.x, self.y, radius, [&](Player& ally) {
        doubleStacks(sys, ally.id, false, EffectType::Guard);
        const EffectInstance* wound =
            sys.effects().getPlayerEffects(ally.id).findEffect(EffectType::Wound);
        const int before = wound ? wound->stacks : 0;
        doubleStacks(sys, ally.id, false, EffectType::Wound);
        HealthLedger::recordStacks(
            {ally.id, static_cast<int>(EffectType::Wound), selfId,
             (wound ? wound->stacks : 0) - before, "doubled"});
        sys.applyToPlayer(ally, EffectType::Fortified, 2, selfId);
      });
    }
  }

  // Frothy: lost Guard comes back as Wound.
  void onGuardLostNearby(AbilitySystem& sys, Player& self, bool targetIsEnemy,
                         uint32_t targetId, float prevented) override {
    int stacks = std::max(1, std::min(4, static_cast<int>(std::ceil(prevented / 6.0f))));
    if (targetIsEnemy) {
      if (Enemy* enemy = sys.findEnemy(targetId)) {
        sys.applyToEnemy(*enemy, EffectType::Wound, stacks, self.id);
      }
    } else if (Player* ally = sys.findPlayer(targetId)) {
      sys.applyToPlayer(*ally, EffectType::Wound, 1, self.id);
    }
  }
};

// ===========================================================================
// Gravon, the Undying Blade (Striker)
//
// Gravon is the sword; the man is its host. They have separate health. While
// the host stands, Player::health is the host's and the blade's waits in
// kitTimer[1]. When the host falls the player *becomes* the blade: health
// and maxHealth are the blade's, it lies where it fell (or rides an ally's
// back) and cannot move or act until the host rises again.
//
// The host is slow, and slower with the blade out. Any attack draws it; a
// few seconds without one and he puts it back on his back. The first swing
// is a one-handed heave (off his back, or up from where he was dragging it
// on the run); after that he swings it back and forth in both hands.
//
//   kitCounter[0]  GravonMode form (mirrored in kitMode's low nibble)
//   kitCounter[1]  host: ms he has been on the move since his last attack
//   kitCounter[2]  host flags: SWING_BACK (the next swing is a backhand),
//                  LANDING (Ravager's leap and recovery), FULL_SHOWN
//   kitCounter[3]  epoch: bumped on every form change, so delayed strikes
//                  from a past life do nothing
//   kitTimer[0]    host: time until he sheathes (0 = on his back);
//                  blade: time until the host rises
//   kitTimer[1]    the blade's health while the host stands
//   kitTimer[2]    Fury of the Blade time left
//   kitTimer[3]    host: time left in a swing (slowed) or the Ravager's
//                  landing (rooted); blade: pickup delay
//   kitTarget      the ally carrying the blade
//   propX, propY   where the host fell
//   kitX           the carrier's id, for clients
// ===========================================================================
class GravonKit : public Kit {
 public:
  static constexpr float BLADE_MAX_HEALTH = 120.0f;
  static constexpr float REVIVE_MS = 15000.0f;
  static constexpr float REVIVE_PER_KILL_MS = 1000.0f;
  static constexpr float REVIVE_HEALTH_FRACTION = 0.6f;
  static constexpr float PICKUP_RADIUS = 55.0f;
  static constexpr float PICKUP_DELAY_MS = 600.0f;

  // Moving with the blade out (dragging it), on top of the slow base speed.
  static constexpr float DRAWN_SPEED_MULT = 0.85f;
  static constexpr float SHEATHE_AFTER_MS = 4000.0f;
  static constexpr int RUN_OPENER_MS = 250;  // on the move this long: heave

  // Titan's Slash: one 180-degree horizontal arc in front of him. The
  // one-handed heaves wind up longer than the two-handed swings.
  static constexpr float HEAVE_WINDUP_MS = 420.0f;
  static constexpr float HEAVE_RUN_WINDUP_MS = 380.0f;
  static constexpr float SLASH_WINDUP_MS = 300.0f;
  static constexpr float SLASH_RECOVER_MS = 260.0f;
  static constexpr float HEAVE_DAMAGE = 46.0f;
  static constexpr float SLASH_DAMAGE = 38.0f;
  static constexpr float SLASH_RANGE = 135.0f;
  static constexpr float SLASH_HALF_ANGLE = 90.0f;
  static constexpr float SWING_SPEED_MULT = 0.35f;
  // The blade takes this long to cross the half-circle, centred on the
  // windup's end (the clip's impact frame). It meets each enemy in turn
  // and holds on each one (hitstop), so a crowd goes boom, boom, boom.
  static constexpr float SLASH_SWEEP_MS = 120.0f;

  // Ravager's Edge: he throws it over with his whole weight; once it is in
  // front of him it drags him a short lurch forward (LEAP over LEAP_MS)
  // and lands, and he spends the rest of LANDING_MS hauling it out of the
  // floor and back onto his shoulder, rooted.
  static constexpr float RAVAGER_REACH = 95.0f;
  static constexpr float RAVAGER_LEAP = 15.0f;
  static constexpr float RAVAGER_LEAP_MS = 300.0f;
  static constexpr float RAVAGER_LANDING_MS = 1200.0f;
  static constexpr float RAVAGER_RADIUS = 110.0f;
  static constexpr float RAVAGER_RADIUS_CHARGED = 50.0f;
  static constexpr float RAVAGER_DAMAGE = 35.0f;
  static constexpr float RAVAGER_DAMAGE_CHARGED = 115.0f;

  static constexpr float FURY_MS = 6000.0f;
  static constexpr float FURY_RUSH_REFUND_MS = 700.0f;

  static constexpr float RUSH_SLIDE = 190.0f;
  static constexpr float RUSH_SLIDE_MS = 170.0f;
  static constexpr float RUSH_BEAT_MS = 90.0f;  // the pause between the two
  static constexpr float RUSH_STAB_LUNGE = 45.0f;
  static constexpr float RUSH_STAB_MS = 70.0f;
  static constexpr float RUSH_STAB_REACH = 95.0f;
  static constexpr float RUSH_STAB_DAMAGE = 62.0f;

  // kitCounter[2] flags (host)
  static constexpr int SWING_BACK = 1 << 0;
  static constexpr int LANDING = 1 << 1;
  static constexpr int FULL_SHOWN = 1 << 2;

  // The host's body keeps the Hides slotted in his suit; the blade does not.
  static float hostMaxHealth(const Player& self) {
    const Arena::KitInfo* info = Arena::kitInfo(Gravon);
    assert(info && "Gravon has a kit");
    return info->maxHealth + Infusions::maxHealthBonus(self);
  }
  static float ravagerMaxChargeMs() {
    const Arena::KitInfo* info = Arena::kitInfo(Gravon);
    assert(info && "Gravon has a kit");
    return info->abilities[1].maxChargeMs;
  }
  static int form(const Player& self) { return self.kitCounter[0]; }
  static bool isBlade(const Player& self) {
    return form(self) != Arena::GravonMode::Host;
  }
  static bool isDrawn(const Player& self) {
    return !isBlade(self) && self.kitTimer[0] > 0.0f;
  }
  static bool isLanding(const Player& self) {
    return !isBlade(self) && (self.kitCounter[2] & LANDING) != 0;
  }

  bool canCast(AbilitySystem&, const Player& self, int) override {
    // A sword on the floor swings at nothing; a man pulling one out of the
    // floor cannot either.
    return !isBlade(self) && !isLanding(self);
  }

  float speedMultiplier(const Player& self) const override {
    if (isBlade(self)) return 1.0f;
    if (self.kitTimer[3] > 0.0f) return SWING_SPEED_MULT;
    return isDrawn(self) ? DRAWN_SPEED_MULT : 1.0f;
  }

  void chargeTick(AbilityContext& ctx, int slot, float) override {
    if (slot != 1) return;
    Player& self = ctx.self;
    self.kitAnchored = true;  // Ravager's Edge roots him while it builds
    draw(self);
    if (ctx.charge >= 1.0f && !(self.kitCounter[2] & FULL_SHOWN)) {
      self.kitCounter[2] |= FULL_SHOWN;
      ctx.sys.fxRing(self.x, self.y, 70.0f, VfxTheme::Blood);
    }
  }

  // Titan's Slash lands mid-sweep, after the wind-up of the swing he chose.
  float attackReleaseMs(const Player& self) const override {
    float windup = SLASH_WINDUP_MS;
    if (self.castVariant == Arena::GravonForm::SlashHeave) {
      windup = HEAVE_WINDUP_MS;
    } else if (self.castVariant == Arena::GravonForm::SlashHeaveRun) {
      windup = HEAVE_RUN_WINDUP_MS;
    }
    return windup - SLASH_SWEEP_MS * 0.5f;
  }

  // Cancelled before the blade came round: he is not stuck in the swing.
  void onAttackCancelled(AbilitySystem& sys, Player& self) override {
    (void)sys;
    if (!isBlade(self)) self.kitTimer[3] = 0.0f;
  }

  void cast(AbilityContext& ctx, int slot) override {
    AbilitySystem& sys = ctx.sys;
    Player& self = ctx.self;
    assert(!isBlade(self) && "canCast refuses in blade form");
    AbilitySystem* s = &sys;
    uint32_t selfId = self.id;
    int epoch = self.kitCounter[3];
    float dirX = ctx.dirX, dirY = ctx.dirY;
    bool wasDrawn = isDrawn(self);
    bool onTheRun = self.kitCounter[1] >= RUN_OPENER_MS;
    self.kitCounter[1] = 0;

    if (slot == 0) {
      // Titan's Slash. Which swing: heave it off his back, heave it up from
      // the drag, or swing it back and forth in both hands.
      float windup = SLASH_WINDUP_MS;
      float damage = SLASH_DAMAGE;
      if (!wasDrawn) {
        // Backhand off the back: it ends on his right, so a forehand next.
        self.castVariant = Arena::GravonForm::SlashHeave;
        windup = HEAVE_WINDUP_MS;
        damage = HEAVE_DAMAGE;
        self.kitCounter[2] &= ~SWING_BACK;
      } else if (onTheRun) {
        // Forehand up from behind: it ends on his left, so a backhand next.
        self.castVariant = Arena::GravonForm::SlashHeaveRun;
        windup = HEAVE_RUN_WINDUP_MS;
        damage = HEAVE_DAMAGE;
        self.kitCounter[2] |= SWING_BACK;
      } else {
        bool back = (self.kitCounter[2] & SWING_BACK) != 0;
        self.castVariant = back ? Arena::GravonForm::SlashBackhand
                                : Arena::GravonForm::SlashForehand;
        self.kitCounter[2] ^= SWING_BACK;
      }
      // A forehand (and the run heave) travels from his right to his
      // left; a backhand (and the heave off his back) from left to right.
      bool rightToLeft = self.castVariant == Arena::GravonForm::SlashForehand ||
                         self.castVariant == Arena::GravonForm::SlashHeaveRun;
      draw(self);
      self.actionLockMs =
          std::max(self.actionLockMs, windup + SLASH_RECOVER_MS);
      self.kitTimer[3] = windup + SLASH_RECOVER_MS;
      sys.schedule(windup - SLASH_SWEEP_MS * 0.5f,
                   [s, selfId, epoch, dirX, dirY, damage, rightToLeft]() {
        Player* me = strikingHost(*s, selfId, epoch);
        if (!me) return;
        s->fxSlash(me->x, me->y, dirX, dirY, SLASH_RANGE,
                   SLASH_HALF_ANGLE * 2.0f, VfxTheme::Shadow, selfId,
                   rightToLeft);
        auto sweep = std::make_shared<Sweep>();
        sweep->selfId = selfId;
        sweep->epoch = epoch;
        sweep->damage = damage;
        sweep->dirX = dirX;
        sweep->dirY = dirY;
        float x = me->x, y = me->y;
        // His right, facing (dirX, dirY) with y pointing down the screen.
        float rightX = -dirY, rightY = dirX;
        s->enemiesInCone(x, y, dirX, dirY, SLASH_RANGE, SLASH_HALF_ANGLE,
                         [&](Enemy& enemy) {
          float ex = enemy.x - x, ey = enemy.y - y;
          // -1 at his left .. +1 at his right.
          float side = std::atan2(ex * rightX + ey * rightY,
                                  ex * dirX + ey * dirY) /
                       (SLASH_HALF_ANGLE * kDegToRad);
          side = std::max(-1.0f, std::min(1.0f, side));
          float along = rightToLeft ? (1.0f - side) * 0.5f
                                    : (side + 1.0f) * 0.5f;
          sweep->targets.push_back({enemy.id, along});
        });
        std::stable_sort(sweep->targets.begin(), sweep->targets.end(),
                         [](const Sweep::Target& a, const Sweep::Target& b) {
                           return a.along < b.along;
                         });
        sweepNext(*s, sweep);
      });
    } else if (slot == 1) {
      // Ravager's Edge: everything goes into the blade. Its weight pulls
      // him over after it as it lands, and he has to heave it out again.
      float charge = ctx.charge;
      bool full = charge >= 0.98f;
      float radius = RAVAGER_RADIUS + RAVAGER_RADIUS_CHARGED * charge;
      float damage = RAVAGER_DAMAGE + RAVAGER_DAMAGE_CHARGED * charge;
      uint32_t flags = DamageFlag::Melee;
      if (full) {
        sys.applyToPlayer(self, EffectType::Sharpened, 1, selfId);
        flags |= DamageFlag::ForceCrit;
      }
      draw(self);
      self.castVariant = full ? Arena::GravonForm::RavagerFull : 0;
      self.kitCounter[2] = (self.kitCounter[2] & ~FULL_SHOWN) | LANDING;
      self.kitAnchored = true;
      self.kitTimer[3] = RAVAGER_LANDING_MS;
      self.actionLockMs = std::max(self.actionLockMs, RAVAGER_LANDING_MS);
      sys.dashPlayer(self, dirX, dirY, RAVAGER_LEAP, RAVAGER_LEAP_MS, false);
      // Where it will land: the point ahead of where the lurch ends.
      float x = self.x + dirX * (RAVAGER_LEAP + RAVAGER_REACH);
      float y = self.y + dirY * (RAVAGER_LEAP + RAVAGER_REACH);
      sys.clampToWorld(x, y);
      sys.fxTelegraphCircle(x, y, radius, RAVAGER_LEAP_MS, VfxTheme::Shadow);
      sys.schedule(RAVAGER_LEAP_MS,
                   [s, selfId, epoch, x, y, radius, damage, flags, full]() {
        if (!strikingHost(*s, selfId, epoch)) return;
        s->fxBurst(x, y, radius, full ? VfxTheme::Blood : VfxTheme::Shadow);
        s->fxRing(x, y, radius * 1.15f, VfxTheme::Shadow);
        s->enemiesInCircle(x, y, radius, [&](Enemy& enemy) {
          s->damageEnemy(selfId, enemy, damage, flags);
        });
      });
    } else if (slot == 2) {
      // Fury of the Blade
      draw(self);
      sys.applyToPlayer(self, EffectType::Empowered, 1, selfId, FURY_MS);
      sys.applyToPlayer(self, EffectType::Haste, 1, selfId, FURY_MS);
      self.kitTimer[2] = FURY_MS;
      sys.fxRing(self.x, self.y, 80.0f, VfxTheme::Shadow);
    } else if (slot == 3) {
      // Blade Rush, in two beats: the slide, a breath, then the stab.
      draw(self);
      float endX = self.x + dirX * RUSH_SLIDE;
      float endY = self.y + dirY * RUSH_SLIDE;
      sys.clampToWorld(endX, endY);
      sys.fxDashTrail(self.x, self.y, endX, endY, VfxTheme::Shadow);
      sys.dashPlayer(self, dirX, dirY, RUSH_SLIDE, RUSH_SLIDE_MS, true);
      self.actionLockMs = std::max(
          self.actionLockMs, RUSH_SLIDE_MS + RUSH_BEAT_MS + RUSH_STAB_MS + 120.0f);
      sys.schedule(RUSH_SLIDE_MS + RUSH_BEAT_MS,
                   [s, selfId, epoch, dirX, dirY]() {
                     Player* me = strikingHost(*s, selfId, epoch);
                     if (me) stab(*s, *me, dirX, dirY);
                   });
    }
  }

  // Titan's Slash in flight: who it will meet, in order, and how far
  // across the arc (0-1) it has travelled.
  struct Sweep {
    struct Target {
      uint32_t enemyId;
      float along;  // 0 where the blade starts .. 1 where it ends
    };
    uint32_t selfId = 0;
    int epoch = 0;
    float damage = 0.0f;
    float dirX = 1.0f, dirY = 0.0f;
    std::vector<Target> targets;
    size_t next = 0;
    float along = 0.0f;
  };
  static constexpr float kDegToRad = 3.14159265f / 180.0f;

  // Wait for the blade to reach the next enemy, strike it, hold, repeat.
  static void sweepNext(AbilitySystem& sys, std::shared_ptr<Sweep> sweep) {
    assert(sweep->next <= sweep->targets.size());
    if (sweep->next == sweep->targets.size()) return;
    const Sweep::Target& target = sweep->targets[sweep->next];
    assert(target.along >= sweep->along);
    float travelMs = (target.along - sweep->along) * SLASH_SWEEP_MS;
    AbilitySystem* s = &sys;
    auto strike = [s, sweep]() {
      Player* me = strikingHost(*s, sweep->selfId, sweep->epoch);
      if (!me) return;
      const Sweep::Target& t = sweep->targets[sweep->next];
      sweep->along = t.along;
      sweep->next++;
      float holdMs = 0.0f;
      Enemy* enemy = s->findEnemy(t.enemyId);
      // It may have stepped out of reach while the blade was held up.
      if (enemy && enemy->state != EnemyState::Dead &&
          dist(me->x, me->y, enemy->x, enemy->y) <=
              SLASH_RANGE + enemy->radius) {
        float x = me->x, y = me->y;
        s->damageEnemy(sweep->selfId, *enemy, sweep->damage,
                       DamageFlag::Basic | DamageFlag::Melee);
        if (Enemy* still = s->findEnemy(t.enemyId)) {
          s->knockbackEnemy(*still, x, y, 22.0f);
        }
        holdMs = me->hitStopMs;
        // The swing (and its slow) lasts as long as the blade was held.
        me->kitTimer[3] += holdMs;
      }
      if (sweep->next == sweep->targets.size()) return;
      if (holdMs > 0.0f) {
        s->schedule(holdMs, [s, sweep]() { sweepNext(*s, sweep); });
      } else {
        sweepNext(*s, sweep);
      }
    };
    if (travelMs <= 0.0f) {
      strike();
    } else {
      sys.schedule(travelMs, strike);
    }
  }

  // The blade is out (or stays out) for a while.
  static void draw(Player& self) {
    self.kitTimer[0] = SHEATHE_AFTER_MS;
  }

  // The second beat of Blade Rush: a short lunge and one deep thrust into
  // the first enemy on the line.
  static void stab(AbilitySystem& sys, Player& self, float dirX, float dirY) {
    draw(self);
    float reach = RUSH_STAB_LUNGE + RUSH_STAB_REACH;
    float tipX = self.x + dirX * reach;
    float tipY = self.y + dirY * reach;
    uint32_t firstId = 0;
    float firstDist = reach * 2.0f;
    sys.enemiesInLine(self.x, self.y, tipX, tipY, 30.0f, [&](Enemy& enemy) {
      float d = dist(self.x, self.y, enemy.x, enemy.y);
      if (d < firstDist) {
        firstDist = d;
        firstId = enemy.id;
      }
    });
    sys.fxBeam(self.x, self.y, tipX, tipY, 14.0f, 140.0f, VfxTheme::Blood);
    sys.dashPlayer(self, dirX, dirY, RUSH_STAB_LUNGE, RUSH_STAB_MS, true);

    // Clients play the thrust as its own clip (GravonForm::RushStab).
    GameEventPacket thrust;
    thrust.kind = GameEventKind::AbilityCast;
    thrust.sourceId = self.id;
    thrust.x = self.x;
    thrust.y = self.y;
    thrust.x2 = self.x + dirX * 200.0f;
    thrust.y2 = self.y + dirY * 200.0f;
    thrust.value = 260.0f;
    thrust.param = 3;
    thrust.extraId = Arena::GravonForm::RushStab;
    sys.emit(thrust);

    if (Enemy* first = sys.findEnemy(firstId)) {
      sys.damageEnemy(self.id, *first, RUSH_STAB_DAMAGE, DamageFlag::Melee);
    }
  }

  // The host, if he is still the same living man who started the swing.
  static Player* strikingHost(AbilitySystem& sys, uint32_t id, int epoch) {
    Player* me = sys.findPlayer(id);
    if (!me || me->isDead() || isBlade(*me) || me->kitCounter[3] != epoch) {
      return nullptr;
    }
    return me;
  }

  void onDealDamage(AbilitySystem& sys, Player& self, Enemy&, float,
                    uint32_t flags) override {
    if (flags & DamageFlag::Dot) return;
    const ActiveEffects& fx = sys.effects().getPlayerEffects(self.id);
    if (fx.hasEffect(EffectType::Empowered) || fx.hasEffect(EffectType::Haste)) {
      self.cooldownMs[3] = std::max(0.0f, self.cooldownMs[3] - FURY_RUSH_REFUND_MS);
    }
  }

  // Soulblade. The host falling exposes the blade; the blade breaking is
  // death.
  bool onLethal(AbilitySystem& sys, Player& self) override {
    if (isBlade(self)) {
      // The blade broke. He comes back (revived, or next round) as the host,
      // with the blade half mended.
      setForm(self, Arena::GravonMode::Host);
      self.maxHealth = hostMaxHealth(self);
      self.kitTimer[0] = 0.0f;
      self.kitTimer[1] = BLADE_MAX_HEALTH * 0.5f;
      self.kitTarget = 0;
      self.kitAnchored = false;
      return false;
    }
    float bladeHealth = self.kitTimer[1];
    assert(bladeHealth > 0.0f && "the blade outlives its host");
    setForm(self, Arena::GravonMode::Exposed);
    self.propX = self.x;
    self.propY = self.y;
    self.maxHealth = BLADE_MAX_HEALTH;
    self.health = bladeHealth;
    self.kitTimer[0] = REVIVE_MS;
    self.kitTimer[2] = 0.0f;
    self.kitTimer[3] = PICKUP_DELAY_MS;
    self.kitCounter[1] = 0;
    self.kitCounter[2] = 0;
    self.kitTarget = 0;
    self.kitAnchored = true;
    self.chargeSlot = -1;
    self.forcedMs = 0.0f;
    self.shield = 0.0f;
    self.shieldMs = 0.0f;
    self.shieldParts.clear();
    sys.effects().clearEntity(self.id, false);
    sys.fxBurst(self.x, self.y, 90.0f, VfxTheme::Shadow);
    return true;
  }

  void tick(AbilitySystem& sys, Player& self, float dtMs) override {
    if (!isBlade(self)) {
      tickHost(self, dtMs);
    } else {
      tickBlade(sys, self, dtMs);
    }
    uint8_t mode = static_cast<uint8_t>(form(self));
    if (self.kitTimer[2] > 0.0f) mode |= Arena::GravonMode::FuryBit;
    if (!isBlade(self) && self.chargeSlot == 1 &&
        self.chargeMs >= ravagerMaxChargeMs()) {
      mode |= Arena::GravonMode::ChargedBit;
    }
    if (isDrawn(self)) mode |= Arena::GravonMode::DrawnBit;
    self.kitMode = mode;
  }

  void onEnemyDiedNearby(AbilitySystem&, Player& self, const Enemy&) override {
    if (!isBlade(self)) return;
    self.kitTimer[0] = std::max(0.0f, self.kitTimer[0] - REVIVE_PER_KILL_MS);
  }

  void onRoundStart(Player& self) override {
    // Scratch state was just cleared, so he is the host again. If the round
    // turned over while he was the blade, give the host his body back.
    float hostMax = hostMaxHealth(self);
    if (self.maxHealth != hostMax) {
      self.maxHealth = hostMax;
      if (self.isAlive()) {
        const float before = self.health;
        self.health = hostMax * REVIVE_HEALTH_FRACTION;
        HealthLedger::record({self.id, HealthLedger::Cause::KitForm,
                              before - self.health, 0, -1});
      }
    }
    self.kitTimer[1] = BLADE_MAX_HEALTH;
  }

 private:
  static void setForm(Player& self, uint8_t next) {
    self.kitCounter[0] = next;
    self.kitCounter[3]++;
    self.kitMode = static_cast<uint8_t>((self.kitMode & 0xF0) | next);
  }

  static void tickHost(Player& self, float dtMs) {
    self.kitTimer[2] = std::max(0.0f, self.kitTimer[2] - dtMs);
    self.kitTimer[3] = std::max(0.0f, self.kitTimer[3] - dtMs);
    if (self.kitTimer[3] <= 0.0f) self.kitCounter[2] &= ~LANDING;
    if (self.chargeSlot == 1) {
      draw(self);  // the blade stays out while it builds
    } else {
      self.kitCounter[2] &= ~FULL_SHOWN;
      if (self.kitTimer[0] > 0.0f && self.kitTimer[3] <= 0.0f) {
        self.kitTimer[0] = std::max(0.0f, self.kitTimer[0] - dtMs);
        if (self.kitTimer[0] <= 0.0f) self.kitCounter[2] &= ~SWING_BACK;
      }
    }
    // Rooted while Ravager's Edge builds and while he pulls it back out.
    self.kitAnchored = self.chargeSlot == 1 || isLanding(self);
    // How long he has been on the move (a heave comes out of a run).
    bool moving = self.vx * self.vx + self.vy * self.vy > 20.0f * 20.0f;
    self.kitCounter[1] =
        moving ? std::min(self.kitCounter[1] + static_cast<int>(dtMs), 60000)
               : 0;
    self.kitX = 0.0f;
    // The meter is the blade's own health: what is left if the host falls.
    self.resource = static_cast<uint8_t>(
        std::clamp(255.0f * self.kitTimer[1] / BLADE_MAX_HEALTH, 0.0f, 255.0f));
  }

  void tickBlade(AbilitySystem& sys, Player& self, float dtMs) {
    self.kitAnchored = true;
    self.kitTimer[0] -= dtMs;
    if (self.kitTimer[0] <= 0.0f) {
      rise(sys, self);
      return;
    }
    self.resource = static_cast<uint8_t>(std::clamp(
        255.0f * (1.0f - self.kitTimer[0] / REVIVE_MS), 0.0f, 255.0f));

    if (form(self) == Arena::GravonMode::Carried) {
      Player* carrier = sys.findPlayer(self.kitTarget);
      if (!carrier || carrier->isDead() || carrier->characterId == 0) {
        // The carrier fell: the blade is on the floor again, where they were.
        setForm(self, Arena::GravonMode::Exposed);
        self.kitTarget = 0;
        self.kitTimer[3] = PICKUP_DELAY_MS;
        sys.fxBurst(self.x, self.y, 50.0f, VfxTheme::Shadow);
      } else {
        self.x = carrier->x;
        self.y = carrier->y;
        self.vx = self.vy = 0.0f;
        // On an ally's back nothing can reach it.
        self.intangibleMs = std::max(self.intangibleMs, 100.0f);
        self.hiddenMs = std::max(self.hiddenMs, 100.0f);
        self.kitX = static_cast<float>(carrier->id);
      }
      return;
    }

    // Exposed: the first ally to reach the blade takes it up.
    self.kitX = 0.0f;
    self.vx = self.vy = 0.0f;
    self.kitTimer[3] = std::max(0.0f, self.kitTimer[3] - dtMs);
    if (self.kitTimer[3] > 0.0f) return;
    Player* nearest = nullptr;
    float nearestDist = PICKUP_RADIUS;
    for (auto& [id, other] : sys.allPlayers()) {
      if (id == self.id || other.isDead() || other.characterId == 0) continue;
      if (other.characterId == Gravon && isBlade(other)) continue;
      float d = dist(self.x, self.y, other.x, other.y);
      if (d <= nearestDist) {
        nearestDist = d;
        nearest = &other;
      }
    }
    if (nearest) {
      setForm(self, Arena::GravonMode::Carried);
      self.kitTarget = nearest->id;
      self.kitX = static_cast<float>(nearest->id);
      sys.fxRing(self.x, self.y, 50.0f, VfxTheme::Shadow);
    }
  }

  // The delay is over: the host stands up where the blade is.
  void rise(AbilitySystem& sys, Player& self) {
    float bladeHealth = self.health;
    setForm(self, Arena::GravonMode::Host);
    self.kitTimer[0] = 0.0f;
    self.kitTimer[1] = bladeHealth;
    self.kitTimer[3] = 0.0f;
    self.kitTarget = 0;
    self.kitX = 0.0f;
    self.kitAnchored = false;
    self.maxHealth = hostMaxHealth(self);
    self.health = self.maxHealth * REVIVE_HEALTH_FRACTION;
    HealthLedger::record({self.id, HealthLedger::Cause::KitForm,
                          bladeHealth - self.health, 0, -1});
    self.intangibleMs = std::max(self.intangibleMs, 800.0f);
    // One tick of forced motion: clients must not predict over the jump.
    self.forcedVx = self.forcedVy = 0.0f;
    self.forcedMs = std::max(self.forcedMs, 50.0f);
    sys.effects().clearEntity(self.id, false);
    sys.fxRing(self.x, self.y, 120.0f, VfxTheme::Shadow);
    sys.fxBurst(self.x, self.y, 70.0f, VfxTheme::Blood);
  }
};

// ===========================================================================
// Isaac, the Beacon (Winger): the lantern healer (docs/design/ISAAC_KIT.md).
// Thick, slow heals; big saves on long cooldowns; a lantern that stores what
// he pours into it (overheal, heals cast on it, a Sanctuary or Last Light)
// until Kindle throws it open over everyone in its light.
//
// Kits are shared per character type, so his state lives in `state`, keyed
// by his player id. Replicated each tick: mana in resource, Light in propX,
// Devotion in propY, the lantern at kitX/kitY (linkId: who carries it, 0 on
// the ground), and the ISAAC_*_BIT flags in kitMode.
// ===========================================================================
class IsaacKit : public Kit {
 public:
  static constexpr int Q = 1, W = 2, E = 3, ULT = 8, D = 10, F = 11;
  static constexpr int SQ = 5, SW = 6, SE = 7, SR = 12, SD = 13, SF = 14;
  // The lantern's body, for hovering it as a heal's target.
  static constexpr float LANTERN_HOVER = 45.0f;
  static constexpr float BENEDICTION = 0.5f;    // of the target's health
  // A Benediction into the lantern stores a fixed 75 Light, a third of the
  // 225 it holds (a human, 2026-12-10; was half his health, 110).
  static constexpr float BENEDICTION_LANTERN_LIGHT = 75.0f;
  // Mending is a cleanse first (a human, 2026-12-08), and a lasting one
  // (2026-12-09): light that stays on the ally for 6 s. On landing and
  // every second after, it heals a little, purifies their debuffs (a Wound
  // put back by the next swing is taken off again) and gives Devotion.
  static constexpr float MEND_TICK = 0.02f;     // of their health, 11 pulses
  static constexpr float MEND_MS = 10000.0f;  // was 6 s (a human, 2026-12-10)
  static constexpr float MEND_PULSE_MS = 1000.0f;
  static constexpr float MEND_DEVOTION = 0.25f;  // per pulse
  static constexpr float MENDING = MEND_TICK;    // what a lantern stores
  // The lantern fights in a lull (a human, 2026-12-08): a Benediction cast
  // at it smites every enemy in its light, and Kindle's Light burns them
  // for a share of what it heals.
  static constexpr float LANTERN_SMITE = 25.0f;
  static constexpr float KINDLE_SMITE_SHARE = Arena::Tuning::ISAAC_KINDLE_SMITE_SHARE;
  static constexpr float HALLOW_TICK = 0.04f;   // per pulse, 5 pulses
  static constexpr float HALLOW_MS = 10000.0f;
  static constexpr float HALLOW_PULSE_MS = 2000.0f;
  static constexpr float GRACE_MS = 8000.0f;
  static constexpr float GRACE_CUT = 0.5f;
  static constexpr float DAWN_MS = 10000.0f;
  static constexpr float DAWN_SHARE = 0.3f;
  static constexpr float SANCTUARY_MS = 4000.0f;
  static constexpr float VOW_MS = 8000.0f;
  static constexpr float VOW_SHARE = 0.3f;
  static constexpr float INTERCESSION_MS = 4000.0f;
  static constexpr float HEAVY_HIT = 0.1f;      // of the ally's health
  // Mana (a human, 2026-12-09: waiting on mana is not a decision). Palm
  // pays more on an ally than on an enemy, so he weaves his autos into the
  // crew between casts; the saves that make him bleed for someone pay it
  // back as mana (Intercession's hit, Martyr's Vow's share).
  static constexpr float PALM_MANA_ALLY = 4.0f;
  static constexpr float PALM_MANA_ENEMY = 2.0f;
  static constexpr float PAIN_TO_MANA = 0.5f;  // of the damage he takes for them
  // Rekindle, his battle rez (a human, 2026-12-09: it replaces Ray of
  // Benevolence). His flavor: the lantern carries the soul. He can raise a
  // body he can reach, or one the lantern's light falls on (a carrier who
  // dies drops it where they fell), and the ally rises with what the
  // lantern holds: 40% of their health plus all its Light.
  static constexpr float REKINDLE_HEALTH = 0.4f;
  static constexpr float PALM_RANGE = 240.0f;
  static constexpr float LANTERN_REACH = Arena::Tuning::ISAAC_LANTERN_REACH;

  struct Hallow {
    uint32_t ally = 0;  // 0: the lantern
    float leftMs = 0.0f;
    float pulseMs = 0.0f;
  };
  struct State {
    bool fresh = true;
    float mana = Arena::Tuning::ISAAC_MANA_MAX;
    float combatMs = 0.0f;
    float light = 0.0f;
    float devotion = 0.0f;
    float dawnMs = 0.0f;
    uint32_t carrier = 0;   // who carries the lantern; 0: on the ground
    float lx = 0.0f, ly = 0.0f;
    bool lockLive = false;  // a heal's target, locked as the cast began
    uint32_t lockAlly = 0;  // 0 with lockLive: the lantern
    bool prayer = false;
    uint32_t graceAlly = 0;
    float graceMs = 0.0f;
    uint32_t vowAlly = 0;
    float vowMs = 0.0f;
    uint32_t interAlly = 0;
    float interMs = 0.0f;
    bool storedSanctuary = false;
    bool storedLastLight = false;
    bool storedCleanse = false;  // a Mending cast at the lantern
    uint32_t rezAlly = 0;        // Rekindle's body, locked as the cast began
    int hallowCharges = Arena::Tuning::ISAAC_HALLOW_CHARGES;
    float hallowRechargeMs = 0.0f;  // to the next charge, while one is out
    std::vector<Hallow> hallows;
    std::vector<Hallow> mends;  // Mending on an ally: same shape
    float fxMs = 0.0f;
    float castTotalMs = 0.0f;  // the cast in progress, for notes on landing
  };
  std::unordered_map<uint32_t, State> state;

  State& of(const Player& self) {
    State& s = state[self.id];
    if (s.fresh) {
      s.fresh = false;
      s.carrier = self.id;
    }
    return s;
  }

  static const char* slotHeal(int slot) {
    return slot == Q ? "Benediction" : slot == W ? "Mending" : slot == E ? "Hallowing" : "a heal";
  }
  static float cost(int slot) {
    switch (slot) {
      case Q: return 4.0f;    // the filler (a human, 2026-12-10)
      case W: return 10.0f;   // the expensive one: 10% of the pool
      case E: return 3.0f;
      case SW: return 8.0f;
      case SE: return 5.0f;
      case ULT: return 15.0f;
      case SF: return 5.0f;
      case SQ: return 20.0f;
      default: return 0.0f;
    }
  }

  // ---- the lantern --------------------------------------------------------
  void lanternAt(AbilitySystem& sys, State& s, float& x, float& y) {
    if (s.carrier != 0) {
      if (Player* p = sys.findPlayer(s.carrier); p && p->isAlive()) {
        x = p->x;
        y = p->y;
        return;
      }
      // Its bearer fell: it drops where they stood.
      if (Player* p = sys.findPlayer(s.carrier)) {
        s.lx = p->x;
        s.ly = p->y;
      }
      s.carrier = 0;
    }
    x = s.lx;
    y = s.ly;
  }
  static bool ally(const Player& p) {
    return p.isAlive() && p.characterId != 0;
  }

  // A heal's target near the cursor: an ally (himself too) within reach, or
  // the lantern when it stands on the ground. `lantern` says which.
  bool pick(AbilitySystem& sys, const Player& self, float aimX, float aimY,
            bool allowLantern, bool allowSelf, uint32_t& allyId,
            bool& lantern) {
    // Targeting (a human, 2026-12-09: hover-casting only on what is
    // actually hovered). In order: the crewmate whose body or crew frame is
    // under the cursor; the lantern, if the cursor is on it; the selected
    // crewmate; himself, where he may be the target. Never "the ally
    // nearest the cursor".
    State& s = of(self);
    allyId = 0;
    lantern = false;
    auto usable = [&](uint32_t id) {
      Player* p = sys.findPlayer(id);
      return p && ally(*p) && (allowSelf || p->id != self.id) &&
             dist(self.x, self.y, p->x, p->y) <= Arena::Tuning::ISAAC_HEAL_RANGE;
    };
    const bool selectedOnly = (self.hoverAllyId & HOVER_ALLY_SELECTED) != 0;
    const uint32_t hovered = self.hoverAllyId & ~HOVER_ALLY_SELECTED;
    if (hovered != 0 && !selectedOnly && usable(hovered)) {
      allyId = hovered;
      return true;
    }
    if (allowLantern && s.carrier == 0) {
      float lx, ly;
      lanternAt(sys, s, lx, ly);
      if (dist(self.x, self.y, lx, ly) <= Arena::Tuning::ISAAC_HEAL_RANGE &&
          dist(aimX, aimY, lx, ly) <= LANTERN_HOVER) {
        lantern = true;
        return true;
      }
    }
    if (hovered != 0 && usable(hovered)) {
      allyId = hovered;
      return true;
    }
    if (allowSelf && usable(self.id)) {
      allyId = self.id;
      return true;
    }
    return false;
  }

  // Light and Devotion gained, by source, and what the cap threw away
  // (kitNote "light.<why>", "light.lostAtCap"; the sim's play signals).
  void addLight(AbilitySystem& sys, uint32_t id, State& s, float amount,
                const char* why) {
    if (amount <= 0.0f) return;
    const float room = Arena::Tuning::ISAAC_LIGHT_MAX - s.light;
    const float kept = std::min(amount, std::max(0.0f, room));
    s.light += kept;
    sys.kitNote(id, std::string("light.") + why, kept);
    if (amount > kept) sys.kitNote(id, "light.lostAtCap", amount - kept);
  }
  void addMana(AbilitySystem& sys, uint32_t id, State& s, float amount,
               const char* why) {
    if (amount <= 0.0f) return;
    const float kept =
        std::min(amount, std::max(0.0f, Arena::Tuning::ISAAC_MANA_MAX - s.mana));
    s.mana += kept;
    sys.kitNote(id, std::string("mana.") + why, kept);
    if (amount > kept) sys.kitNote(id, "mana.lostAtCap", amount - kept);
  }
  void addDevotion(AbilitySystem& sys, uint32_t id, State& s, float amount,
                   const char* why) {
    if (amount <= 0.0f || s.dawnMs > 0.0f) return;  // Dawn holds it full
    const float room = Arena::Tuning::ISAAC_DEVOTION_MAX - s.devotion;
    const float kept = std::min(amount, std::max(0.0f, room));
    s.devotion += kept;
    sys.kitNote(id, std::string("devotion.") + why, kept);
    if (amount > kept) sys.kitNote(id, "devotion.lostAtCap", amount - kept);
  }
  // Answered Prayer resolved: a "span" on the sim's timeline from arming
  // to how it ended, and a count of each outcome.
  void endPrayer(AbilitySystem& sys, uint32_t id, State& s, const char* key,
                 const char* detail) {
    if (!s.prayer) return;
    s.prayer = false;
    sys.kitNote(id, std::string("prayer.") + key);
    sys.kitSpan(id, SD, false, detail);
  }
  static std::string heroName(const Player& p) {
    const Arena::KitInfo* k = Arena::kitInfo(p.characterId);
    return k ? k->name : "?";
  }
  static std::string pct(float f) {
    return std::to_string(static_cast<int>(std::lround(100.0f * f))) + "%";
  }
  static std::string num(float v) {
    char b[16];
    std::snprintf(b, sizeof b, v < 10.0f ? "%.1f" : "%.0f", v);
    return b;
  }

  // Every heal of his goes through here: what spills past full fills the
  // lantern (Beacon), and in Dawn the lantern's light shares it.
  float give(AbilitySystem& sys, Player& self, Player& target, float amount,
             bool feeds = true) {
    State& s = of(self);
    float applied = sys.healPlayer(self.id, target, amount);
    if (feeds) addLight(sys, self.id, s, std::max(0.0f, amount - applied), "overheal");
    if (feeds && s.dawnMs > 0.0f) {
      float lx, ly;
      lanternAt(sys, s, lx, ly);
      const uint32_t targetId = target.id;
      const float share = amount * DAWN_SHARE;
      sys.playersInCircle(lx, ly, Arena::Tuning::ISAAC_LANTERN_RADIUS,
                          [&](Player& p) {
                            if (p.id == targetId || !ally(p)) return;
                            sys.healPlayer(self.id, p, share, false, true);
                          });
    }
    return applied;
  }

  void sanctify(AbilitySystem& sys, Player& p) {
    const float before = p.shield;
    p.shield = std::max(p.shield, p.maxHealth * 3.0f);
    sys.creditShield(p, before);
    p.shieldMs = std::max(p.shieldMs, SANCTUARY_MS);
    p.shieldBy = sys.actor().playerId;
    p.shieldSlot = sys.actor().slot;
    sys.fxRing(p.x, p.y, 60.0f, VfxTheme::Holy);
    sys.fxBurst(p.x, p.y, 50.0f, VfxTheme::Holy);
  }

  // Rekindle's body: the hovered (or selected) crewmate, dead, not yet
  // Soul Spent, and in reach of him or lit by the lantern.
  bool rezReachable(AbilitySystem& sys, const Player& self, const Player& p) {
    if (p.id == self.id || !sys.canBattleRez(p)) return false;
    if (dist(self.x, self.y, p.x, p.y) <= Arena::Tuning::ISAAC_HEAL_RANGE) {
      return true;
    }
    State& s = of(self);
    float lx, ly;
    lanternAt(sys, s, lx, ly);
    return dist(lx, ly, p.x, p.y) <= Arena::Tuning::ISAAC_LANTERN_RADIUS &&
           dist(self.x, self.y, lx, ly) <=
               Arena::Tuning::ISAAC_LANTERN_REACH +
                   Arena::Tuning::ISAAC_LANTERN_RADIUS;
  }
  uint32_t pickRez(AbilitySystem& sys, const Player& self) {
    const uint32_t hovered = self.hoverAllyId & ~HOVER_ALLY_SELECTED;
    Player* p = hovered ? sys.findPlayer(hovered) : nullptr;
    return p && rezReachable(sys, self, *p) ? p->id : 0;
  }

  float lastingHealMs(const Player& self, uint32_t allyId) override {
    for (const Hallow& m : of(self).mends) {
      if (m.ally == allyId && m.leftMs > 0.0f) return m.leftMs;
    }
    return 0.0f;
  }

  // The lantern is in reach for a cast at it: wherever it is (on the
  // ground, his back or an ally), no further than his heal range.
  bool lanternInReach(AbilitySystem& sys, const Player& self) {
    State& s = of(self);
    float lx, ly;
    lanternAt(sys, s, lx, ly);
    return dist(self.x, self.y, lx, ly) <= Arena::Tuning::ISAAC_HEAL_RANGE;
  }

  // ---- targeting gates ----------------------------------------------------
  int castHaste(const Player&) const override { return 0; }

  void onCastStart(AbilitySystem& sys, Player& self, int slot) override {
    if (slot == SQ) {
      State& s = of(self);
      s.rezAlly = pickRez(sys, self);
      self.kitTarget = s.rezAlly;
      return;
    }
    if (slot != Q && slot != W && slot != E) return;
    State& s = of(self);
    uint32_t id;
    bool lantern;
    if (slot == W) {
      // Mending: always the lantern, wherever the cursor is.
      s.lockLive = lanternInReach(sys, self);
      s.lockAlly = 0;
    } else {
      s.lockLive = pick(sys, self, self.aimX, self.aimY, true, true, id, lantern);
      s.lockAlly = lantern ? 0 : id;
    }
    s.prayer = false;
    // Who the heal in progress is for (server scratch; the CPU reads it).
    self.kitTarget = s.lockLive ? s.lockAlly : 0;
  }
  void onCastStopped(AbilitySystem& sys, Player& self, int) override {
    State& s = of(self);
    s.lockLive = false;
    s.rezAlly = 0;
    endPrayer(sys, self.id, s, "stopped", "cast stopped: nothing armed");
    self.kitTarget = 0;
  }

  float castTimeScale(AbilitySystem&, const Player& self, int slot) override {
    if (slot != Q) return 1.0f;
    State& s = of(self);
    if (s.dawnMs > 0.0f) return 0.0f;
    float scale = 1.0f - s.devotion / Arena::Tuning::ISAAC_DEVOTION_MAX;
    if (s.lockLive && s.lockAlly != 0 && s.lockAlly == s.graceAlly &&
        s.graceMs > 0.0f) {
      scale *= GRACE_CUT;
    }
    return scale < 0.05f ? 0.0f : scale;
  }

  bool lockValid(AbilitySystem& sys, const Player& self) {
    State& s = of(self);
    if (!s.lockLive) return false;
    if (s.lockAlly == 0) return true;  // the lantern stays where it is
    Player* p = sys.findPlayer(s.lockAlly);
    return p && ally(*p) &&
           dist(self.x, self.y, p->x, p->y) <=
               Arena::Tuning::ISAAC_HEAL_RANGE + 120.0f;
  }

  bool canCast(AbilitySystem& sys, const Player& self, int slot) override {
    State& s = of(self);
    if (s.mana + 0.001f < cost(slot)) return false;
    uint32_t id;
    bool lantern;
    switch (slot) {
      case E:
        if (s.hallowCharges < 1) return false;
        return pick(sys, self, self.aimX, self.aimY, true, true, id, lantern);
      case W:
        // Mending goes only into the lantern, and once until a Kindle
        // spreads it (a human, 2026-12-10).
        if (s.lockLive) return lockValid(sys, self);
        return !s.storedCleanse && lanternInReach(sys, self);
      case Q:
        if (s.lockLive) return lockValid(sys, self);
        return pick(sys, self, self.aimX, self.aimY, true, true, id, lantern);
      case SW:
      case SR:
        if (!pick(sys, self, self.aimX, self.aimY, true, true, id, lantern)) {
          return false;
        }
        // One stored cooldown at a time.
        return !lantern || (!s.storedSanctuary && !s.storedLastLight);
      case SE:
      case SF:
        return pick(sys, self, self.aimX, self.aimY, false, false, id, lantern);
      case D:
        return s.light >= 1.0f || s.storedSanctuary || s.storedLastLight ||
               s.storedCleanse;
      case SD:
        return self.castSlot >= 0 && s.lockLive && s.lockAlly != 0 &&
               !s.prayer;
      case SQ: {
        // As the cast begins: someone to raise. As it lands: the same body,
        // still dead and still in reach (else it fizzles, nothing spent).
        if (s.rezAlly == 0) return pickRez(sys, self) != 0;
        Player* p = sys.findPlayer(s.rezAlly);
        return p && rezReachable(sys, self, *p);
      }
      default:
        return true;
    }
  }

  // ---- the heals ----------------------------------------------------------
  void landHeal(AbilitySystem& sys, Player& self, int slot) {
    State& s = of(self);
    const bool toLantern = s.lockAlly == 0;
    Player* target = toLantern ? nullptr : sys.findPlayer(s.lockAlly);
    s.lockLive = false;
    // An armed heal that lands by itself: the prayer was not needed.
    endPrayer(sys, self.id, s, "notNeeded", "not needed: the heal landed");
    if (!toLantern && !target) return;
    if (target) sys.noteCastTarget(self.id, target->id);
    s.mana = std::max(0.0f, s.mana - cost(slot));
    float lx, ly;
    lanternAt(sys, s, lx, ly);
    const float basis = toLantern ? self.maxHealth : target->maxHealth;
    const float tx = toLantern ? lx : target->x;
    const float ty = toLantern ? ly : target->y;
    switch (slot) {
      case Q: {
        // Benediction: half their health. Spends the Devotion.
        const float amount = BENEDICTION * basis;
        self.castVariant = 0;
        sys.fxBeam(tx, ty - 300.0f, tx, ty, 26.0f, 380.0f, VfxTheme::Holy);
        sys.fxBurst(tx, ty, 70.0f, VfxTheme::Holy);
        sys.kitNote(self.id, "benediction.count");
        sys.kitNote(self.id, "benediction.devotion", s.devotion);
        sys.kitNote(self.id, "benediction.castSeconds", s.castTotalMs / 1000.0f);
        if (toLantern) {
          sys.kitNote(self.id, "benediction.atLantern");
          addLight(sys, self.id, s, BENEDICTION_LANTERN_LIGHT, "stored");
          int smitten = 0;
          sys.enemiesInCircle(lx, ly, Arena::Tuning::ISAAC_LANTERN_RADIUS,
                              [&](Enemy& e) {
                                if (e.state == EnemyState::Dead) return;
                                smitten++;
                                sys.fxBurst(e.x, e.y, 30.0f, VfxTheme::Holy);
                                sys.damageEnemy(self.id, e, LANTERN_SMITE);
                              });
          sys.kitNote(self.id, "benediction.smitten", static_cast<float>(smitten));
        } else {
          if (s.graceAlly == target->id && s.graceMs > 0.0f) {
            sys.kitNote(self.id, "benediction.withGrace");
          }
          give(sys, self, *target, amount);
          if (s.graceAlly == target->id) s.graceMs = 0.0f;
        }
        if (s.dawnMs <= 0.0f) s.devotion = 0.0f;
        break;
      }
      case W: {
        // Mending: a quick heal and a cleanse; Grace for the Benediction.
        const float amount = MENDING * basis;
        sys.fxTether(self.x, self.y, tx, ty, 260.0f, VfxTheme::Holy);
        sys.fxBurst(tx, ty, 36.0f, VfxTheme::Holy);
        if (toLantern) {
          addLight(sys, self.id, s, amount, "stored");
          s.storedCleanse = true;  // Kindle cleanses everyone it reaches
          sys.kitNote(self.id, "mending.atLantern");
        } else {
          // The first pulse now; the rest each second (tick). A new
          // Mending on the same ally starts over.
          s.mends.erase(std::remove_if(s.mends.begin(), s.mends.end(),
                                       [&](const Hallow& o) { return o.ally == target->id; }),
                        s.mends.end());
          Hallow m;
          m.ally = target->id;
          m.leftMs = MEND_MS + 50.0f;
          m.pulseMs = MEND_PULSE_MS;
          s.mends.push_back(m);
          const int cleansed = sys.purifyDebuffs(self.id, target->id, false);
          sys.kitNote(self.id, cleansed > 0 ? "mending.cleansed" : "mending.nothingToCleanse");
          give(sys, self, *target, amount);
          addDevotion(sys, self.id, s, MEND_DEVOTION, "mending");
          s.graceAlly = target->id;
          s.graceMs = GRACE_MS;
          sys.fxRing(tx, ty, 34.0f, VfxTheme::Holy);
        }
        break;
      }
      case E: {
        // Hallowing: light that heals over 10 sec (one per ally).
        Hallow h;
        h.ally = toLantern ? 0 : target->id;
        h.leftMs = HALLOW_MS + 50.0f;  // five whole pulses
        h.pulseMs = HALLOW_PULSE_MS;
        s.hallows.erase(std::remove_if(s.hallows.begin(), s.hallows.end(),
                                       [&](const Hallow& o) {
                                         return o.ally == h.ally;
                                       }),
                        s.hallows.end());
        s.hallows.push_back(h);
        sys.fxRing(tx, ty, 56.0f, VfxTheme::Holy);
        break;
      }
      default:
        break;
    }
  }

  void cast(AbilityContext& ctx, int slot) override {
    AbilitySystem& sys = ctx.sys;
    Player& self = ctx.self;
    State& s = of(self);
    const uint32_t selfId = self.id;
    uint32_t id = 0;
    bool lantern = false;
    // What this press did and the state before it, for the sim's timeline
    // ("Benediction on Mina (41%), Devotion 3.4, 1.0 s cast | mana 60 ...").
    std::string what;
    const std::string before = "mana " + num(s.mana) + " · Devotion " +
                               num(s.devotion) + " · Light " + num(s.light);
    struct Note {
      AbilitySystem& sys;
      uint32_t id;
      int slot;
      std::string& what;
      const std::string& before;
      ~Note() {
        if (slot != 0)
          sys.pressNote(id, slot, what.empty() ? before : what + " | " + before);
      }
    } note{sys, selfId, slot, what, before};
    // Hallowing is instant: its target is picked now (a cast heal's was
    // locked when the cast began).
    if (slot == E) onCastStart(sys, self, E);
    if (slot == Q || slot == W || slot == E) {
      const Player* t = s.lockAlly ? sys.findPlayer(s.lockAlly) : nullptr;
      what = std::string(slotHeal(slot)) + (t ? " on " + heroName(*t) + " (" +
                                                   pct(t->health / std::max(1.0f, t->maxHealth)) + ")"
                                              : " into the lantern");
      if (slot == Q) {
        what += ", Devotion " + num(s.devotion) + ", " +
                num(s.castTotalMs / 1000.0f) + " s cast";
        if (t && s.graceAlly == t->id && s.graceMs > 0.0f) what += " (Grace)";
      }
    }

    switch (slot) {
      case 0: {
        // Palm of Light: an open-handed strike of light. On an ally, a
        // small heal. Wingers deal no base damage (ARCHETYPES.md): the hit
        // counts for infusions, and pays mana and Devotion.
        if (Player* a = autoAttackAlly(sys, self)) {
          give(sys, self, *a, 0.04f * a->maxHealth);
          sys.fxTether(self.x, self.y, a->x, a->y, 200.0f, VfxTheme::Holy);
          addMana(sys, selfId, s, PALM_MANA_ALLY, "palmAlly");
          return;
        }
        Enemy* t = sys.findEnemy(self.attackTargetId);
        if (!t || t->state == EnemyState::Dead ||
            dist(self.x, self.y, t->x, t->y) > PALM_RANGE + t->radius) {
          return;
        }
        sys.fxDashTrail(self.x, self.y, t->x, t->y, VfxTheme::Holy);
        sys.fxBurst(t->x, t->y, 26.0f, VfxTheme::Holy);
        sys.touchEnemy(selfId, *t, DamageFlag::Basic);
        addMana(sys, selfId, s, PALM_MANA_ENEMY, "palmEnemy");
        addDevotion(sys, selfId, s, 0.34f, "palm");
        s.combatMs = Arena::Tuning::ISAAC_COMBAT_MS;
        break;
      }
      case E:
        // Hallowing is instant (its target picked above, for the note):
        // it spends a charge (one comes back every 5 s, one at a time).
        if (!s.lockLive) break;
        if (--s.hallowCharges < Arena::Tuning::ISAAC_HALLOW_CHARGES &&
            s.hallowRechargeMs <= 0.0f) {
          s.hallowRechargeMs = Arena::Tuning::ISAAC_HALLOW_RECHARGE_MS;
        }
        landHeal(sys, self, slot);
        s.castTotalMs = 0.0f;
        break;
      case Q:
      case W:
        landHeal(sys, self, slot);
        s.castTotalMs = 0.0f;  // an instant heal next reads 0
        break;
      case SQ: {
        // Rekindle: the lantern's light raises a fallen crewmate.
        Player* t = s.rezAlly ? sys.findPlayer(s.rezAlly) : nullptr;
        s.rezAlly = 0;
        self.kitTarget = 0;
        if (!t || !rezReachable(sys, self, *t)) return;
        s.mana -= cost(SQ);
        const float light = s.light;
        s.light = 0.0f;
        float lx, ly;
        lanternAt(sys, s, lx, ly);
        sys.fxBeam(lx, ly, t->x, t->y, 22.0f, 420.0f, VfxTheme::Holy);
        sys.fxBeam(t->x, t->y - 320.0f, t->x, t->y, 30.0f, 500.0f,
                   VfxTheme::Holy);
        sys.battleRez(self, *t, REKINDLE_HEALTH * t->maxHealth + light);
        sys.noteCastTarget(selfId, t->id);
        sys.kitNote(selfId, "rekindle.light", light);
        what = "Rekindle on " + heroName(*t) + " (+" + num(light) +
               " Light, rises at " +
               pct(t->health / std::max(1.0f, t->maxHealth)) + ")";
        break;
      }
      case SW: {
        // Sanctuary: an ally takes no damage, or the lantern keeps it.
        if (!pick(sys, self, ctx.aimX, ctx.aimY, true, true, id, lantern)) {
          return;
        }
        s.mana -= cost(SW);
        if (lantern) {
          s.storedSanctuary = true;
          float lx, ly;
          lanternAt(sys, s, lx, ly);
          sys.fxRing(lx, ly, 50.0f, VfxTheme::Holy);
        } else if (Player* p = sys.findPlayer(id)) {
          sanctify(sys, *p);
          sys.noteCastTarget(self.id, id);
        }
        break;
      }
      case SE: {
        // Martyr's Vow: he takes a share of what hits them.
        if (!pick(sys, self, ctx.aimX, ctx.aimY, false, false, id, lantern)) {
          return;
        }
        s.mana -= cost(SE);
        s.vowAlly = id;
        s.vowMs = VOW_MS;
        sys.noteCastTarget(self.id, id);
        if (Player* p = sys.findPlayer(id)) {
          sys.fxTether(self.x, self.y, p->x, p->y, VOW_MS, VfxTheme::Holy);
        }
        break;
      }
      case ULT: {
        // Dawn: Devotion full and held; the lantern shares every heal.
        s.mana -= cost(ULT);
        s.dawnMs = DAWN_MS;
        s.devotion = Arena::Tuning::ISAAC_DEVOTION_MAX;
        sys.fxBurst(self.x, self.y, 140.0f, VfxTheme::Holy);
        sys.fxRing(self.x, self.y, 260.0f, VfxTheme::Holy);
        break;
      }
      case D: {
        // Kindle: throw the lantern open.
        float lx, ly;
        lanternAt(sys, s, lx, ly);
        const float light = s.light;
        const bool sanctuary = s.storedSanctuary;
        const bool lastLight = s.storedLastLight;
        const bool cleanse = s.storedCleanse;
        s.light = 0.0f;
        s.storedSanctuary = s.storedLastLight = s.storedCleanse = false;
        sys.kitNote(selfId, "kindle.count");
        sys.kitNote(selfId, "kindle.light", light);
        if (sanctuary) sys.kitNote(selfId, "kindle.sanctuary");
        if (lastLight) sys.kitNote(selfId, "kindle.lastLight");
        int reached = 0, cleansed = 0, smitten = 0;
        sys.fxBurst(lx, ly, 120.0f, VfxTheme::Holy);
        sys.fxRing(lx, ly, Arena::Tuning::ISAAC_LANTERN_RADIUS, VfxTheme::Holy);
        sys.playersInCircle(lx, ly, Arena::Tuning::ISAAC_LANTERN_RADIUS,
                            [&](Player& p) {
                              if (!ally(p)) return;
                              reached++;
                              if (lastLight) {
                                give(sys, self, p, p.maxHealth, false);
                              } else if (light > 0.0f) {
                                give(sys, self, p, light, false);
                              }
                              if (sanctuary) sanctify(sys, p);
                              if (cleanse) {
                                // A banked Mending spreads as Mending (a
                                // human, 2026-12-09): the same 6 s of light
                                // on each ally it reaches, purifying every
                                // second, as if cast on each of them.
                                cleansed += sys.purifyDebuffs(selfId, p.id, false);
                                s.mends.erase(std::remove_if(s.mends.begin(), s.mends.end(),
                                                             [&](const Hallow& o) {
                                                               return o.ally == p.id;
                                                             }),
                                              s.mends.end());
                                Hallow m;
                                m.ally = p.id;
                                m.leftMs = MEND_MS + 50.0f;
                                m.pulseMs = MEND_PULSE_MS;
                                s.mends.push_back(m);
                              }
                            });
        // The Light burns the enemies in it, too.
        if (light > 0.0f) {
          sys.enemiesInCircle(lx, ly, Arena::Tuning::ISAAC_LANTERN_RADIUS,
                              [&](Enemy& e) {
                                if (e.state == EnemyState::Dead) return;
                                smitten++;
                                sys.damageEnemy(selfId, e, KINDLE_SMITE_SHARE * light);
                              });
        }
        sys.kitNote(selfId, "kindle.allies", static_cast<float>(reached));
        if (cleanse) sys.kitNote(selfId, "kindle.cleansed", static_cast<float>(cleansed));
        sys.kitNote(selfId, "kindle.smitten", static_cast<float>(smitten));
        what = "Light " + num(light) + " to " + std::to_string(reached) +
               (reached == 1 ? " ally" : " allies") +
               (sanctuary ? ", stored Sanctuary" : "") +
               (lastLight ? ", stored Last Light" : "") +
               (cleanse ? ", cleansed " + std::to_string(cleansed) : "") +
               (smitten ? ", burned " + std::to_string(smitten) +
                              (smitten == 1 ? " enemy" : " enemies")
                        : "");
        break;
      }
      case F: {
        // Lantern: on the crewmate under the cursor (body or crew frame),
        // else on the ground there.
        Player* bearer = nullptr;
        if ((self.hoverAllyId & HOVER_ALLY_SELECTED) == 0 && self.hoverAllyId != 0) {
          Player* p = sys.findPlayer(self.hoverAllyId);
          if (p && ally(*p) && dist(self.x, self.y, p->x, p->y) <= LANTERN_REACH) bearer = p;
        }
        float fromX, fromY;
        lanternAt(sys, s, fromX, fromY);
        if (bearer) {
          s.carrier = bearer->id;
        } else {
          s.carrier = 0;
          aimPoint(ctx, LANTERN_REACH, s.lx, s.ly);
        }
        float lx, ly;
        lanternAt(sys, s, lx, ly);
        sys.fxDashTrail(fromX, fromY, lx, ly, VfxTheme::Holy);
        sys.fxRing(lx, ly, Arena::Tuning::ISAAC_LANTERN_RADIUS, VfxTheme::Holy);
        break;
      }
      case SR: {
        // Last Light: an ally to full at once, or the lantern keeps it.
        if (!pick(sys, self, ctx.aimX, ctx.aimY, true, true, id, lantern)) {
          return;
        }
        if (lantern) {
          s.storedLastLight = true;
          float lx, ly;
          lanternAt(sys, s, lx, ly);
          sys.fxBeam(lx, ly - 300.0f, lx, ly, 12.0f, 300.0f, VfxTheme::Holy);
        } else if (Player* p = sys.findPlayer(id)) {
          sys.fxBeam(p->x, p->y - 360.0f, p->x, p->y, 34.0f, 420.0f,
                     VfxTheme::Holy);
          give(sys, self, *p, p->maxHealth);
          sys.noteCastTarget(self.id, id);
        }
        break;
      }
      case SD: {
        // Answered Prayer: the heal being cast is armed.
        s.prayer = true;
        sys.kitNote(selfId, "prayer.armed");
        sys.kitSpan(selfId, SD, true);
        if (Player* p = sys.findPlayer(s.lockAlly)) {
          what = "armed " + std::string(slotHeal(self.castSlot)) + " on " +
                 heroName(*p) + " (" + pct(p->health / std::max(1.0f, p->maxHealth)) +
                 "), " + num(std::max(0.0f, self.castTotalMs - self.castMs) / 1000.0f) +
                 " s of cast left";
        }
        sys.noteCastTarget(self.id, s.lockAlly);
        if (Player* p = sys.findPlayer(s.lockAlly)) {
          sys.fxRing(p->x, p->y, 44.0f, VfxTheme::Holy);
        }
        break;
      }
      case SF: {
        // Intercession: leap to them; the next heavy hit is his.
        if (!pick(sys, self, ctx.aimX, ctx.aimY, false, false, id, lantern)) {
          return;
        }
        Player* p = sys.findPlayer(id);
        if (!p) return;
        s.mana -= cost(SF);
        float dx = p->x - self.x, dy = p->y - self.y;
        float dd = std::max(1.0f, std::sqrt(dx * dx + dy * dy));
        float go = std::max(0.0f, dd - 2.0f * Arena::Tuning::PLAYER_RADIUS);
        sys.fxDashTrail(self.x, self.y, p->x, p->y, VfxTheme::Holy);
        sys.dashPlayer(self, dx / dd, dy / dd, go, 220.0f, true);
        s.interAlly = id;
        s.interMs = INTERCESSION_MS;
        sys.noteCastTarget(self.id, id);
        sys.fxRing(p->x, p->y, 70.0f, VfxTheme::Holy);
        break;
      }
      default:
        break;
    }
  }

  // ---- saves ----------------------------------------------------------------
  // Answered Prayer: the armed heal lands before the blow, and they live.
  float prayerSave(AbilitySystem& sys, Player& self, Player& target,
                   float damage) {
    State& s = of(self);
    if (!s.prayer || !s.lockLive || s.lockAlly != target.id ||
        self.castSlot < 0) {
      return damage;
    }
    if (damage < target.health + target.shield) return damage;
    endPrayer(sys, self.id, s, "saved",
              ("saved " + heroName(target) + ": the heal landed at once").c_str());
    sys.fxBurst(target.x, target.y, 80.0f, VfxTheme::Holy);
    sys.finishCastNow(self);  // the heal lands now
    sys.noteGuardSlot(SD);
    return std::min(damage, std::max(0.0f, target.health + target.shield - 1.0f));
  }

  float onCreatureDamaged(AbilitySystem& sys, Player& self, bool isEnemy,
                          uint32_t targetId, float damage) override {
    if (isEnemy || self.isDead()) return damage;
    State& s = of(self);
    Player* target = sys.findPlayer(targetId);
    if (!target) return damage;
    // Intercession: the next heavy hit is his instead.
    if (s.interMs > 0.0f && s.interAlly == targetId &&
        damage >= HEAVY_HIT * target->maxHealth) {
      s.interMs = 0.0f;
      s.interAlly = 0;
      sys.fxTether(self.x, self.y, target->x, target->y, 300.0f,
                   VfxTheme::Holy);
      sys.damagePlayer(self, damage, 0, DamageFlag::Shared);
      sys.noteGuardSlot(SF);
      addMana(sys, self.id, s, damage * PAIN_TO_MANA, "intercession");
      return 0.0f;
    }
    // Martyr's Vow: he takes a share.
    if (s.vowMs > 0.0f && s.vowAlly == targetId) {
      const float share = damage * VOW_SHARE;
      sys.damagePlayer(self, share, 0, DamageFlag::Shared);
      sys.noteGuardSlot(SE);  // after: his own hit resets the note
      addMana(sys, self.id, s, share * PAIN_TO_MANA, "vow");
      damage -= share;
    }
    return prayerSave(sys, self, *target, damage);
  }

  float onTakeDamage(AbilitySystem& sys, Player& self, float damage,
                     uint32_t) override {
    of(self).combatMs = Arena::Tuning::ISAAC_COMBAT_MS;
    return prayerSave(sys, self, self, damage);
  }

  // ---- upkeep -------------------------------------------------------------
  void tick(AbilitySystem& sys, Player& self, float dtMs) override {
    using namespace Arena::Tuning;
    State& s = of(self);
    const float dt = dtMs / 1000.0f;
    s.combatMs = std::max(0.0f, s.combatMs - dtMs);
    const float regen =
        s.combatMs > 0.0f ? ISAAC_MANA_REGEN_COMBAT : ISAAC_MANA_REGEN_IDLE;
    s.mana = std::min(ISAAC_MANA_MAX, s.mana + regen * dt);
    if (s.dawnMs > 0.0f) {
      s.dawnMs = std::max(0.0f, s.dawnMs - dtMs);
      s.devotion = ISAAC_DEVOTION_MAX;
    }
    s.graceMs = std::max(0.0f, s.graceMs - dtMs);
    if (s.graceMs <= 0.0f) s.graceAlly = 0;
    s.vowMs = std::max(0.0f, s.vowMs - dtMs);
    if (s.hallowCharges < ISAAC_HALLOW_CHARGES) {
      s.hallowRechargeMs -= dtMs;
      if (s.hallowRechargeMs <= 0.0f) {
        s.hallowCharges++;
        s.hallowRechargeMs =
            s.hallowCharges < ISAAC_HALLOW_CHARGES ? ISAAC_HALLOW_RECHARGE_MS : 0.0f;
      }
    }
    s.interMs = std::max(0.0f, s.interMs - dtMs);
    if (self.castSlot < 0 && s.lockLive) s.lockLive = false;
    if (self.castSlot >= 0) s.castTotalMs = self.castTotalMs;
    if (!s.lockLive) self.kitTarget = 0;

    // Hallowing pulses: a hurt ally gives Devotion; a healthy one, or the
    // lantern, gives Light.
    AbilitySystem::CreditSlot hallowing(sys, self.id, E);
    for (Hallow& h : s.hallows) {
      h.leftMs -= dtMs;
      h.pulseMs -= dtMs;
      if (h.pulseMs > 0.0f) continue;
      h.pulseMs += HALLOW_PULSE_MS;
      if (h.ally == 0) {
        addLight(sys, self.id, s, HALLOW_TICK * self.maxHealth, "hallow");
        continue;
      }
      Player* p = sys.findPlayer(h.ally);
      if (!p || !ally(*p)) {
        h.leftMs = 0.0f;
        continue;
      }
      const bool hurt = p->health < p->maxHealth - 0.5f;
      give(sys, self, *p, HALLOW_TICK * p->maxHealth);
      if (hurt) addDevotion(sys, self.id, s, 0.5f, "hallow");
      sys.fxRing(p->x, p->y, 40.0f, VfxTheme::Holy);
    }
    s.hallows.erase(std::remove_if(s.hallows.begin(), s.hallows.end(),
                                   [](const Hallow& h) {
                                     return h.leftMs <= 0.0f;
                                   }),
                    s.hallows.end());

    // Mending pulses: heal, purify, Devotion.
    AbilitySystem::CreditSlot mending(sys, self.id, W);
    for (Hallow& m : s.mends) {
      m.leftMs -= dtMs;
      m.pulseMs -= dtMs;
      if (m.pulseMs > 0.0f) continue;
      m.pulseMs += MEND_PULSE_MS;
      Player* p = sys.findPlayer(m.ally);
      if (!p || !ally(*p)) {
        m.leftMs = 0.0f;
        continue;
      }
      const int cleansed = sys.purifyDebuffs(self.id, p->id, false);
      if (cleansed > 0) sys.kitNote(self.id, "mending.pulseCleansed", static_cast<float>(cleansed));
      give(sys, self, *p, MEND_TICK * p->maxHealth);
      addDevotion(sys, self.id, s, MEND_DEVOTION, "mending");
    }
    s.mends.erase(std::remove_if(s.mends.begin(), s.mends.end(),
                                 [](const Hallow& m) { return m.leftMs <= 0.0f; }),
                  s.mends.end());

    // Grace and the vows show on the ally now and then.
    s.fxMs -= dtMs;
    if (s.fxMs <= 0.0f) {
      s.fxMs = 900.0f;
      if (Player* p = sys.findPlayer(s.graceAlly); p && s.graceMs > 0.0f) {
        sys.fxRing(p->x, p->y, 26.0f, VfxTheme::Holy);
      }
      if (Player* p = sys.findPlayer(s.interAlly); p && s.interMs > 0.0f) {
        sys.fxRing(p->x, p->y, 62.0f, VfxTheme::Holy);
      }
    }

    float lx, ly;
    lanternAt(sys, s, lx, ly);
    self.resource = static_cast<uint8_t>(
        std::lround(std::clamp(s.mana, 0.0f, ISAAC_MANA_MAX)));
    self.propX = s.light;
    self.propY = s.devotion;
    self.kitX = lx;
    self.kitY = ly;
    self.linkId = s.carrier;
    self.kitMode = static_cast<uint8_t>(
        (s.storedSanctuary ? ISAAC_STORED_SANCTUARY_BIT : 0) |
        (s.storedLastLight ? ISAAC_STORED_LAST_LIGHT_BIT : 0) |
        (s.dawnMs > 0.0f ? ISAAC_DAWN_BIT : 0) |
        (s.prayer ? ISAAC_PRAYER_BIT : 0) |
        (s.storedCleanse ? ISAAC_STORED_CLEANSE_BIT : 0) |
        ((s.hallowCharges << ISAAC_HALLOW_SHIFT) & ISAAC_HALLOW_MASK));
  }

  void onRoundStart(Player& self) override {
    State fresh;
    fresh.fresh = false;
    fresh.carrier = self.id;
    state[self.id] = fresh;
  }
};

// ===========================================================================
// Kade, the Prism (Playmaker)
//   kitCounter[0..2]  his mirrors' zone ids, oldest first (0 = none)
//   kitTimer[0]       time left on Full Release
//   kitTimer[1]       time left spent after it
//   kitTimer[2]       Full Release's beam heading (radians)
//   kitTimer[3]       pulse clock for the barrier and the beam
//   kitTimer[4]       Refraction Wall: time until the next charge is back
//   kitCounter[3]     Refraction Wall charges spent (0 = all 3 ready)
//   resource          charges and recharge, mirrored (KadeMode::charges)
//   kitMode           Arena::KadeMode (Ready / Releasing / Spent)
//   kitX/kitY         Refraction Wall held: where the mirror is pinned
//   kitTimer[5]       this auto-attack's release (its wind-up)
// Mirrors are zones (variant KadeMode::MirrorZone) so every client sees and
// draws them; the barrier between them is drawn by the client from the
// same zones, and enforced here on the pulse.
// ===========================================================================
class KadeKit : public Kit {
 public:
  // Focused Blast: an optic beam from the visor along the aim. Reach,
  // width and push grow with the charge; a full charge also Stuns.
  static constexpr float BLAST_REACH_MIN = 200.0f;
  static constexpr float BLAST_REACH_MAX = 430.0f;
  static constexpr float BLAST_HALF_WIDTH_MIN = 16.0f;
  static constexpr float BLAST_HALF_WIDTH_MAX = 46.0f;
  static constexpr float BLAST_PUSH_MIN = 70.0f;
  static constexpr float BLAST_PUSH_MAX = 240.0f;
  static constexpr float BLAST_STUN_MS = 1000.0f;
  static constexpr float FULL_CHARGE = 0.999f;

  // Mirrors and Refraction Wall.
  // The mirror goes where his hand slaps the floor: he dashes to arm's
  // length of the pin.
  static constexpr float MIRROR_RANGE = 240.0f;
  static constexpr float SLAP_REACH = 46.0f;
  static constexpr float SLAP_DASH_MS = 150.0f;  // the "slap" clip's frame 3
  static constexpr float MIRROR_RADIUS = 26.0f;  // its footprint
  static constexpr float MIRROR_LIFE_MS = 1.0e9f;  // until replaced
  static constexpr float DEPLOY_DELAY_MS = 180.0f;  // just after the slap
  static constexpr float LINK_HALF_WIDTH = 22.0f;
  static constexpr float LINK_PUSH = 160.0f;
  static constexpr float BARRIER_HALF_WIDTH = 16.0f;
  static constexpr float BARRIER_PUSH = 120.0f;
  static constexpr float BARRIER_REHIT_MS = 900.0f;
  static constexpr float PULSE_MS = 100.0f;

  // Full Release.
  static constexpr float RELEASE_MS = 3000.0f;
  static constexpr float SPENT_MS = 1200.0f;
  static constexpr float RELEASE_RANGE = 620.0f;
  static constexpr float RELEASE_EXIT_MIN = 320.0f;  // past the last mirror
  static constexpr float RELEASE_HALF_WIDTH = 40.0f;
  static constexpr float RELEASE_CATCH = 36.0f;  // how close counts as a hit
  static constexpr float RELEASE_TURN_DEG_PER_S = 200.0f;
  static constexpr float RELEASE_STUN_MS = 800.0f;
  static constexpr float RELEASE_RESTUN_MS = 500.0f;
  static constexpr float RELEASE_MOVE_MULT = 0.3f;

  // Mirror Step.
  static constexpr float STEP_LAND_PAST = 34.0f;  // lands just through it

  // The auto-attack and its leap (Kalista-style).
  // The auto-attack: plant, blast, hop (Kalista-style).
  static constexpr float PLANT_MS = 200.0f;       // feet planted, then the shot
  static constexpr float HOP_DISTANCE = 110.0f;
  static constexpr float HOP_MS = 160.0f;
  static constexpr float DIRECT_STUN_MS = 300.0f;  // a shot straight at it
  static constexpr float MIRROR_STUN_MS = 500.0f;  // off a mirror he dropped
  static constexpr float BOUNCE_STUN_MS = 300.0f;  // off a mirror he aimed at
  // How far a shot carries on from a mirror; an enemy this near one of his
  // mirrors gets no new mirror. As long as his own reach (400 px), so
  // mirror then enemy is about twice it.
  static constexpr float MIRROR_REACH = Arena::Tuning::KADE_SHOT_RANGE;
  // Through a chain of mirrors (client stops at MIRROR_REACH; the server
  // allows this much more for a target that stepped).
  static constexpr float CHAIN_SLACK = 20.0f;
  static constexpr float CHAIN_STUN_MS = 300.0f;
  static constexpr float SHOT_WIDTH = 10.0f;
  static constexpr float SHOT_FX_MS = 380.0f;
  static constexpr float LEAP_DROP_PUSH = 50.0f;  // the mirror's slam
  static constexpr float LEAP_IN_SPEED = 1500.0f; // px/s leaping in to drop it

  struct Mirror {
    uint32_t id;
    float x, y;
  };

  // Live mirrors, oldest first. Drops ids whose zone has gone (round end).
  static std::vector<Mirror> mirrors(AbilitySystem& sys, Player& self) {
    std::vector<Mirror> out;
    int kept = 0;
    for (int i = 0; i < Arena::KadeMode::MAX_MIRRORS; i++) {
      uint32_t id = static_cast<uint32_t>(self.kitCounter[i]);
      const AbilitySystem::Zone* zone = id ? sys.findZone(id) : nullptr;
      if (!zone) continue;
      out.push_back({id, zone->x, zone->y});
      self.kitCounter[kept++] = static_cast<int>(id);
    }
    for (int i = kept; i < Arena::KadeMode::MAX_MIRRORS; i++) {
      self.kitCounter[i] = 0;
    }
    return out;
  }

  // Set a mirror down; at the limit the oldest one (other than `keep`)
  // goes. Returns the new mirror.
  static Mirror placeMirror(AbilitySystem& sys, Player& self, float x, float y,
                            float dirX, float dirY, uint32_t keep = 0) {
    std::vector<Mirror> live = mirrors(sys, self);
    if (static_cast<int>(live.size()) >= Arena::KadeMode::MAX_MIRRORS) {
      auto gone = live.begin();
      if (gone->id == keep) ++gone;
      sys.fxBurst(gone->x, gone->y, 30.0f, VfxTheme::Optic);
      sys.endZone(gone->id);
      live.erase(gone);
    }
    AbilitySystem::Zone zone;
    zone.ownerId = self.id;
    zone.x = x;
    zone.y = y;
    zone.radius = MIRROR_RADIUS;
    zone.lifeMs = MIRROR_LIFE_MS;
    zone.tickMs = MIRROR_LIFE_MS;
    zone.theme = VfxTheme::Optic;
    zone.variant = Arena::KadeMode::MirrorZone;
    zone.dirX = dirX;
    zone.dirY = dirY;
    uint32_t id = sys.spawnZone(zone);
    for (int i = 0; i < Arena::KadeMode::MAX_MIRRORS; i++) {
      self.kitCounter[i] =
          i < static_cast<int>(live.size()) ? static_cast<int>(live[i].id) : 0;
    }
    self.kitCounter[std::min<int>(static_cast<int>(live.size()),
                                  Arena::KadeMode::MAX_MIRRORS - 1)] =
        static_cast<int>(id);
    return {id, x, y};
  }

  // Push an enemy off a line, to the side it is on.
  static void pushOffLine(AbilitySystem& sys, Enemy& enemy, float x0, float y0,
                          float x1, float y1, float distance) {
    float lx = x1 - x0, ly = y1 - y0;
    float len2 = std::max(1.0f, lx * lx + ly * ly);
    float t = ((enemy.x - x0) * lx + (enemy.y - y0) * ly) / len2;
    t = std::max(0.0f, std::min(1.0f, t));
    float px = x0 + lx * t, py = y0 + ly * t;
    if (dist(px, py, enemy.x, enemy.y) < 1.0f) {
      // Dead on the line: push along its normal.
      float len = std::sqrt(len2);
      px = enemy.x + ly / len;
      py = enemy.y - lx / len;
    }
    sys.knockbackEnemy(enemy, px, py, distance);
  }

  // A beam's path: straight on until it strikes a mirror (any Kade's),
  // then straight out of that mirror's glass, and so on. Each mirror turns
  // it once. After a turn at least `minAfterTurn` of reach is left.
  struct Segment {
    float x0, y0, x1, y1;
  };
  static std::vector<Segment> tracePath(AbilitySystem& sys, float x, float y,
                                        float dx, float dy, float reach,
                                        float minAfterTurn) {
    std::vector<Segment> path;
    std::vector<uint32_t> used;
    for (int bounce = 0; bounce <= 8; bounce++) {
      const AbilitySystem::Zone* struck = nullptr;
      float best = reach;
      for (const AbilitySystem::Zone& zone : sys.allZones()) {
        if (zone.variant != Arena::KadeMode::MirrorZone || zone.lifeMs <= 0.0f) {
          continue;
        }
        if (std::find(used.begin(), used.end(), zone.id) != used.end()) continue;
        float t = (zone.x - x) * dx + (zone.y - y) * dy;
        // A mirror he is standing in does not catch the beam leaving him.
        float nearest = bounce == 0 ? MIRROR_RADIUS + 8.0f : 0.0f;
        if (t <= nearest || t >= best) continue;
        float off = std::fabs((zone.x - x) * dy - (zone.y - y) * dx);
        if (off <= RELEASE_CATCH) {
          best = t;
          struck = &zone;
        }
      }
      if (!struck) {
        float ex = x + dx * reach, ey = y + dy * reach;
        sys.clampToWorld(ex, ey);
        path.push_back({x, y, ex, ey});
        break;
      }
      path.push_back({x, y, struck->x, struck->y});
      used.push_back(struck->id);
      x = struck->x;
      y = struck->y;
      dx = struck->dirX;
      dy = struck->dirY;
      reach = std::max(minAfterTurn, reach - best);
    }
    return path;
  }

  bool canCast(AbilitySystem& sys, const Player& self, int slot) override {
    if (self.kitMode != Arena::KadeMode::Ready) return false;
    if (slot == 0) return true;  // the auto-attack shot
    if (slot == 3) {
      // Mirror Step needs a mirror to step to.
      for (int i = 0; i < Arena::KadeMode::MAX_MIRRORS; i++) {
        uint32_t id = static_cast<uint32_t>(self.kitCounter[i]);
        if (id && sys.findZone(id)) return true;
      }
      GameEventPacket denied;
      denied.kind = GameEventKind::CannotCast;
      denied.sourceId = self.id;
      denied.x = self.x;
      denied.y = self.y;
      denied.param = static_cast<uint8_t>(slot);
      sys.emit(denied);
      return false;
    }
    return slot >= 0 && slot <= 3;
  }

  // Attack-move (A, then LMB down): pin a Refraction Wall mirror at the
  // click. While LMB stays down the cursor turns its glass (the hologram
  // shows it: chargeSlot 0); letting go sets it (tick, placeHeldMirror)
  // and fires a shot off it. Needs a charge.
  void primaryPress(AbilityContext& ctx) override {
    Player& self = ctx.self;
    AbilitySystem& sys = ctx.sys;
    if (self.kitMode != Arena::KadeMode::Ready ||
        self.kitCounter[3] >= Arena::KadeMode::MAX_MIRRORS) {
      GameEventPacket denied;
      denied.kind = GameEventKind::CannotCast;
      denied.sourceId = self.id;
      denied.x = self.x;
      denied.y = self.y;
      denied.param = 0;
      sys.emit(denied);
      return;
    }
    aimPoint(ctx, MIRROR_RANGE, self.kitX, self.kitY);
    self.chargeSlot = 0;
    self.chargeMs = 0.0f;
  }

  // LMB let go while pinning: the mirror stands up, then a shot off it.
  void placeHeldMirror(AbilitySystem& sys, Player& self) {
    self.chargeSlot = -1;
    self.chargeMs = 0.0f;
    float dx = self.aimX - self.x, dy = self.aimY - self.y;
    float d = std::sqrt(dx * dx + dy * dy);
    AbilityContext ctx{sys,
                       self,
                       self.aimX,
                       self.aimY,
                       d > 0.001f ? dx / d : 1.0f,
                       d > 0.001f ? dy / d : 0.0f,
                       0.0f};
    // Tell clients (the slap clip and its sound), as a cast would.
    GameEventPacket cast;
    cast.kind = GameEventKind::AbilityCast;
    cast.sourceId = self.id;
    cast.x = self.x;
    cast.y = self.y;
    cast.x2 = self.kitX;
    cast.y2 = self.kitY;
    cast.value = 280.0f;
    cast.param = 0;
    sys.emit(cast);
    refractionWall(ctx);
    const uint32_t selfId = self.id;
    const float mx = self.kitX, my = self.kitY;
    AbilitySystem* s = &sys;
    // Then, as with his auto-attack: plant, blast the new mirror (on to
    // the nearest enemy in its reach), hop away from it.
    sys.schedule(DEPLOY_DELAY_MS + PLANT_MS, [s, selfId, mx, my]() {
      Player* me = s->findPlayer(selfId);
      if (!me || me->isDead()) return;
      for (const Mirror& m : mirrors(*s, *me)) {
        if (dist(m.x, m.y, mx, my) < 1.0f) {
          blastMirror(*s, *me, m, 0, MIRROR_STUN_MS);
          hop(*s, *me, m.x, m.y);
          return;
        }
      }
    });
  }

  // Kade's auto-attack (specs/autoattack-presidente-kade.md). The heart of
  // it is a ranged shot with a hop, like Kalista's: plant, blast, hop.
  //   - An enemy within reach of one of his mirrors, or no charge left:
  //     plant, blast it, hop.
  //   - An enemy no mirror reaches, with a charge: first leap in to it and
  //     slam a mirror down at its feet (knocking it back), then plant, blast
  //     the mirror (the shot ricochets into it, a longer stun), hop.
  //   - One of his mirrors (RMB on it): plant, blast the mirror; the shot
  //     goes on to the nearest enemy within the mirror's reach, so mirror
  //     then enemy is about twice his range.
  // A ground click during the wind-up sets which way he hops instead of
  // cancelling the attack; with none he hops back from what he shot.
  void autoShot(AbilityContext& ctx) {
    Player& self = ctx.self;
    AbilitySystem& sys = ctx.sys;
    self.castVariant = Arena::KadeMode::LeapShot;
    const uint32_t selfId = self.id;
    AbilitySystem* s = &sys;

    if (self.castTargetIsMirror) {
      const uint32_t mirrorId = self.castTargetId;
      self.kitTimer[5] = PLANT_MS;
      sys.schedule(PLANT_MS, [s, selfId, mirrorId]() {
        Player* me = s->findPlayer(selfId);
        const AbilitySystem::Zone* z = s->findZone(mirrorId);
        if (!me || me->isDead() || !z) return;
        Mirror m{z->id, z->x, z->y};
        blastMirror(*s, *me, m, 0, BOUNCE_STUN_MS);
        hop(*s, *me, m.x, m.y);
      });
      return;
    }

    Enemy* target = sys.findEnemy(self.castTargetId);
    if (!target) return;
    const uint32_t targetId = target->id;

    // Out of his direct reach: it was a chain of mirrors that reached it
    // (reachesBeyondRange). Plant, ricochet through them into it, hop.
    if (dist(self.x, self.y, target->x, target->y) >
        Arena::attackRange(self.characterId) + target->radius +
            Arena::Tuning::ATTACK_RANGE_SLACK) {
      self.kitTimer[5] = PLANT_MS;
      sys.schedule(PLANT_MS, [s, selfId, targetId]() {
        Player* me = s->findPlayer(selfId);
        Enemy* foe = s->findEnemy(targetId);
        if (!me || me->isDead() || !foe || foe->state == EnemyState::Dead) {
          return;
        }
        std::vector<Arena::KadeMode::ChainPoint> points;
        for (const Mirror& m : mirrors(*s, *me)) points.push_back({m.x, m.y});
        std::vector<int> path;
        if (!Arena::KadeMode::mirrorChain(me->x, me->y, foe->x, foe->y,
                                          foe->radius, points,
                                          MIRROR_REACH + CHAIN_SLACK, path)) {
          return;  // the chain broke during the wind-up (a mirror went)
        }
        float x = me->x, y = me->y;
        for (size_t k = 0; k < path.size(); k++) {
          const auto& p = points[static_cast<size_t>(path[k])];
          shotBeam(*s, x, y, p.x, p.y);
          s->fxBurst(p.x, p.y, 22.0f, VfxTheme::Optic);
          x = p.x;
          y = p.y;
        }
        shotBeam(*s, x, y, foe->x, foe->y);
        autoHit(*s, selfId, *foe, x, y, CHAIN_STUN_MS);
        const auto& first = points[static_cast<size_t>(path.front())];
        hop(*s, *me, first.x, first.y);
      });
      return;
    }

    bool reached = false;
    for (const Mirror& m : mirrors(sys, self)) {
      if (dist(m.x, m.y, target->x, target->y) <=
          MIRROR_REACH + target->radius) {
        reached = true;
        break;
      }
    }
    if (reached || self.kitCounter[3] >= Arena::KadeMode::MAX_MIRRORS) {
      // Plant, blast it, hop.
      self.kitTimer[5] = PLANT_MS;
      sys.schedule(PLANT_MS, [s, selfId, targetId]() {
        Player* me = s->findPlayer(selfId);
        Enemy* foe = s->findEnemy(targetId);
        if (!me || me->isDead()) return;
        float fx = me->x, fy = me->y;
        if (foe && foe->state != EnemyState::Dead) {
          fx = foe->x;
          fy = foe->y;
          shotBeam(*s, me->x, me->y, foe->x, foe->y);
          autoHit(*s, selfId, *foe, me->x, me->y, DIRECT_STUN_MS);
        }
        hop(*s, *me, fx, fy);
      });
      return;
    }

    // Leap in and slam a mirror at its feet, then plant, blast it, hop. A
    // long leap takes longer (LEAP_IN_SPEED); the slam waits for it.
    float dx = target->x - self.x, dy = target->y - self.y;
    float d = std::sqrt(dx * dx + dy * dy);
    float leapMs = 0.0f;
    if (d > SLAP_REACH + 1.0f) {
      leapMs = std::max(SLAP_DASH_MS, (d - SLAP_REACH) / LEAP_IN_SPEED * 1000.0f);
      sys.fxDashTrail(self.x, self.y, self.x + dx / d * (d - SLAP_REACH),
                      self.y + dy / d * (d - SLAP_REACH), VfxTheme::Optic);
      sys.dashPlayer(self, dx / d, dy / d, d - SLAP_REACH, leapMs, true);
    }
    const float slamMs = std::max(DEPLOY_DELAY_MS, leapMs + 30.0f);
    self.kitTimer[5] = slamMs + PLANT_MS;
    sys.schedule(slamMs, [s, selfId, targetId]() {
      Player* me = s->findPlayer(selfId);
      Enemy* foe = s->findEnemy(targetId);
      if (!me || me->isDead() || !foe) return;
      if (me->kitCounter[3] >= Arena::KadeMode::MAX_MIRRORS) return;
      if (me->kitCounter[3] == 0) me->kitTimer[4] = Arena::KadeMode::CHARGE_MS;
      me->kitCounter[3]++;
      float bx = me->x - foe->x, by = me->y - foe->y;
      float bd = std::max(1.0f, std::sqrt(bx * bx + by * by));
      placeMirror(*s, *me, foe->x, foe->y, bx / bd, by / bd);
      s->fxBurst(foe->x, foe->y, 26.0f, VfxTheme::Optic);
      s->fxRing(foe->x, foe->y, 46.0f, VfxTheme::Optic);
      s->knockbackEnemy(*foe, me->x, me->y, LEAP_DROP_PUSH);
    });
    sys.schedule(slamMs + PLANT_MS, [s, selfId, targetId]() {
      Player* me = s->findPlayer(selfId);
      if (!me || me->isDead()) return;
      std::vector<Mirror> live = mirrors(*s, *me);
      if (live.empty()) return;
      const Mirror m = live.back();  // the one just slammed
      blastMirror(*s, *me, m, targetId, MIRROR_STUN_MS);
      hop(*s, *me, m.x, m.y);
    });
  }

  // The shot, bright and long enough to read.
  static void shotBeam(AbilitySystem& sys, float x0, float y0, float x1,
                       float y1) {
    sys.fxBurst(x0, y0, 16.0f, VfxTheme::Optic);  // the muzzle
    sys.fxBeam(x0, y0, x1, y1, SHOT_WIDTH, SHOT_FX_MS, VfxTheme::Optic);
  }

  // Blast a mirror: the shot goes to it, then on to `preferId` if that
  // enemy is within the mirror's reach, else the nearest enemy within it.
  static void blastMirror(AbilitySystem& sys, Player& self, const Mirror& m,
                          uint32_t preferId, float stunMs) {
    shotBeam(sys, self.x, self.y, m.x, m.y);
    sys.fxBurst(m.x, m.y, 24.0f, VfxTheme::Optic);
    Enemy* best = nullptr;
    if (Enemy* preferred = preferId ? sys.findEnemy(preferId) : nullptr) {
      if (preferred->state != EnemyState::Dead &&
          dist(m.x, m.y, preferred->x, preferred->y) <=
              MIRROR_REACH + preferred->radius) {
        best = preferred;
      }
    }
    if (!best) {
      float bestD = MIRROR_REACH;
      sys.enemiesInCircle(m.x, m.y, MIRROR_REACH, [&](Enemy& enemy) {
        float d = dist(m.x, m.y, enemy.x, enemy.y) - enemy.radius;
        if (d < bestD) {
          bestD = d;
          best = &enemy;
        }
      });
    }
    if (!best) return;
    sys.fxBeam(m.x, m.y, best->x, best->y, SHOT_WIDTH, SHOT_FX_MS,
               VfxTheme::Optic);
    autoHit(sys, self.id, *best, m.x, m.y, stunMs);
  }

  // The hop after the shot: the way the last ground click during the
  // wind-up said (swingSteered), else straight back from (fromX, fromY).
  static void hop(AbilitySystem& sys, Player& self, float fromX, float fromY) {
    float hx = self.x - fromX, hy = self.y - fromY;
    float hd = std::sqrt(hx * hx + hy * hy);
    if (hd < 1.0f) {
      hx = -1.0f;
      hy = 0.0f;
    } else {
      hx /= hd;
      hy /= hd;
    }
    if (self.swingSteered) {
      hx = self.swingSteerX;
      hy = self.swingSteerY;
      self.swingSteered = false;
    }
    sys.fxDashTrail(self.x, self.y, self.x + hx * HOP_DISTANCE,
                    self.y + hy * HOP_DISTANCE, VfxTheme::Optic);
    sys.dashPlayer(self, hx, hy, HOP_DISTANCE, HOP_MS, true);
  }

  // Beyond his direct reach, a chain of his mirrors can carry the shot
  // (Arena::KadeMode::mirrorChain): then the enemy counts as in range.
  bool reachesBeyondRange(AbilitySystem& sys, const Player& self,
                          float targetX, float targetY,
                          float targetRadius) override {
    std::vector<Arena::KadeMode::ChainPoint> points;
    for (int i = 0; i < Arena::KadeMode::MAX_MIRRORS; i++) {
      uint32_t id = static_cast<uint32_t>(self.kitCounter[i]);
      if (const AbilitySystem::Zone* z = id ? sys.findZone(id) : nullptr) {
        points.push_back({z->x, z->y});
      }
    }
    std::vector<int> path;
    return Arena::KadeMode::mirrorChain(self.x, self.y, targetX, targetY,
                                        targetRadius, points,
                                        MIRROR_REACH + CHAIN_SLACK, path);
  }

  // A move click during the wind-up aims the hop instead of cancelling the
  // attack (AbilitySystem: Kit::swingSteeredByMoves).
  bool swingSteeredByMoves(const Player& self) const override {
    return self.kitTimer[5] > 0.0f;
  }

  float attackReleaseMs(const Player& self) const override {
    return self.kitTimer[5];
  }

  // The shot lands: pushed along it, a hit for infusions (Playmakers deal no
  // base damage, ARCHETYPES.md), and Stunned for `stunMs`.
  static void autoHit(AbilitySystem& sys, uint32_t selfId, Enemy& enemy,
                      float fromX, float fromY, float stunMs) {
    uint32_t id = enemy.id;
    sys.fxBurst(enemy.x, enemy.y, 26.0f, VfxTheme::Optic);
    sys.knockbackEnemy(enemy, fromX, fromY, BLAST_PUSH_MIN);
    sys.touchEnemy(selfId, enemy, DamageFlag::Basic);
    if (Enemy* still = sys.findEnemy(id)) {
      sys.applyToEnemy(*still, EffectType::Stunned, 1, selfId, stunMs);
    }
  }

  float speedMultiplier(const Player& self) const override {
    if (self.kitMode == Arena::KadeMode::Releasing) return RELEASE_MOVE_MULT;
    if (self.kitMode == Arena::KadeMode::Spent) return 0.0f;
    return 1.0f;
  }

  void onRoundStart(Player& self) override {
    self.kitMode = Arena::KadeMode::Ready;
    self.kitAnchored = false;
    self.kitCounter[3] = 0;
    self.kitTimer[4] = 0.0f;
  }

  void cast(AbilityContext& ctx, int slot) override {
    switch (slot) {
      case 0:
        autoShot(ctx);
        break;
      case 1:
        focusedBlast(ctx);
        break;
      case 2:
        fullRelease(ctx);
        break;
      case 3:
        mirrorStep(ctx);
        break;
      default:
        break;
    }
  }

  void tick(AbilitySystem& sys, Player& self, float dtMs) override {
    using namespace Arena::KadeMode;
    // Pinning a mirror: set it when LMB comes up.
    if (self.chargeSlot == 0 && (self.buttons & InputButtons::Primary) == 0 &&
        (self.pressedLatch & InputButtons::Primary) == 0) {
      placeHeldMirror(sys, self);
    }
    // Refraction Wall's charges come back one at a time.
    if (self.kitCounter[3] > 0) {
      self.kitTimer[4] -= dtMs;
      if (self.kitTimer[4] <= 0.0f) {
        self.kitCounter[3]--;
        self.kitTimer[4] = self.kitCounter[3] > 0 ? CHARGE_MS : 0.0f;
      }
    }
    {
      int ready = MAX_MIRRORS - self.kitCounter[3];
      float progress =
          self.kitCounter[3] > 0 ? 1.0f - self.kitTimer[4] / CHARGE_MS : 0.0f;
      self.resource = static_cast<uint8_t>(
          ready * 64 + static_cast<int>(std::max(0.0f, std::min(1.0f, progress)) * 63.0f));
    }
    self.kitTimer[3] += dtMs;
    bool pulse = self.kitTimer[3] >= PULSE_MS;
    if (pulse) self.kitTimer[3] -= PULSE_MS;

    if (self.kitMode == Releasing) {
      self.actionLockMs = std::max(self.actionLockMs, 60.0f);
      // The beam follows the cursor, at a turn rate a player can read.
      float want = std::atan2(self.aimY - self.y, self.aimX - self.x);
      float diff = want - self.kitTimer[2];
      while (diff > 3.14159265f) diff -= 6.2831853f;
      while (diff < -3.14159265f) diff += 6.2831853f;
      float step = RELEASE_TURN_DEG_PER_S * 3.14159265f / 180.0f * dtMs / 1000.0f;
      self.kitTimer[2] += std::max(-step, std::min(step, diff));
      if (pulse) releasePulse(sys, self);
      self.kitTimer[0] -= dtMs;
      if (self.kitTimer[0] <= 0.0f) {
        self.kitMode = Spent;
        self.kitTimer[1] = SPENT_MS;
        self.kitAnchored = true;
      }
    } else if (self.kitMode == Spent) {
      self.actionLockMs = std::max(self.actionLockMs, 60.0f);
      self.kitTimer[1] -= dtMs;
      if (self.kitTimer[1] <= 0.0f) {
        self.kitMode = Ready;
        self.kitAnchored = false;
      }
    }

    if (pulse) barrierPulse(sys, self);
  }

 private:
  // Barrier hits remembered per enemy (all Kades share the kit object, so
  // the key carries the owner).
  std::unordered_map<uint64_t, float> lastBarrierHit;
  std::unordered_map<uint64_t, float> lastReleaseHit;

  static uint64_t hitKey(uint32_t ownerId, uint32_t enemyId) {
    return (static_cast<uint64_t>(ownerId) << 32) | enemyId;
  }

  void focusedBlast(AbilityContext& ctx) {
    AbilitySystem& sys = ctx.sys;
    Player& self = ctx.self;
    const uint32_t selfId = self.id;
    const float c = std::max(0.0f, std::min(1.0f, ctx.charge));
    const bool full = c >= FULL_CHARGE;
    const float reach = BLAST_REACH_MIN + (BLAST_REACH_MAX - BLAST_REACH_MIN) * c;
    const float half =
        BLAST_HALF_WIDTH_MIN + (BLAST_HALF_WIDTH_MAX - BLAST_HALF_WIDTH_MIN) * c;
    const float push = BLAST_PUSH_MIN + (BLAST_PUSH_MAX - BLAST_PUSH_MIN) * c;
    const float dx = ctx.dirX, dy = ctx.dirY;
    float endX = self.x + dx * reach;
    float endY = self.y + dy * reach;
    sys.clampToWorld(endX, endY);

    (void)endX;
    (void)endY;
    if (full) sys.fxRing(self.x, self.y, 70.0f, VfxTheme::Optic);
    std::vector<uint32_t> hit;
    for (const Segment& seg :
         tracePath(sys, self.x, self.y, dx, dy, reach, BLAST_REACH_MIN)) {
      sys.fxBeam(seg.x0, seg.y0, seg.x1, seg.y1, half, 260.0f + 160.0f * c,
                 VfxTheme::Optic);
      float sl = std::max(1.0f, dist(seg.x0, seg.y0, seg.x1, seg.y1));
      float sx = (seg.x1 - seg.x0) / sl, sy = (seg.y1 - seg.y0) / sl;
    sys.enemiesInLine(seg.x0, seg.y0, seg.x1, seg.y1, half, [&](Enemy& enemy) {
      if (std::find(hit.begin(), hit.end(), enemy.id) != hit.end()) return;
      hit.push_back(enemy.id);
      // Pushed along the beam.
      sys.knockbackEnemy(enemy, enemy.x - sx * 10.0f, enemy.y - sy * 10.0f,
                         push);
      sys.fxBurst(enemy.x, enemy.y, 22.0f + 18.0f * c, VfxTheme::Optic);
      // Playmakers deal no base damage (ARCHETYPES.md); the blast still
      // counts as a hit for infusions.
      sys.touchEnemy(selfId, enemy, DamageFlag::Basic);
      if (full) {
        sys.applyToEnemy(enemy, EffectType::Stunned, 1, selfId, BLAST_STUN_MS);
      }
    });
    }
  }

  // LMB released: a short dash with his hand out, a slap on the floor, and
  // the mirror stands up where it was pinned, its glass the way the cursor
  // turned it; a beam leaps to it from his last mirror and stays as the
  // barrier.
  void refractionWall(AbilityContext& ctx) {
    AbilitySystem& sys = ctx.sys;
    const float tx = ctx.self.kitX, ty = ctx.self.kitY;
    // Spend a charge; the first one spent starts the recharge clock.
    if (ctx.self.kitCounter[3] == 0) ctx.self.kitTimer[4] = Arena::KadeMode::CHARGE_MS;
    ctx.self.kitCounter[3]++;
    float fx, fy;
    Arena::KadeMode::mirrorFacing(tx, ty, ctx.aimX, ctx.aimY, ctx.self.x,
                                  ctx.self.y, fx, fy);
    float dx = tx - ctx.self.x, dy = ty - ctx.self.y;
    float d = std::sqrt(dx * dx + dy * dy);
    if (d > SLAP_REACH + 1.0f) {
      float ex = ctx.self.x + dx / d * (d - SLAP_REACH);
      float ey = ctx.self.y + dy / d * (d - SLAP_REACH);
      sys.fxDashTrail(ctx.self.x, ctx.self.y, ex, ey, VfxTheme::Optic);
      sys.dashPlayer(ctx.self, dx / d, dy / d, d - SLAP_REACH, SLAP_DASH_MS,
                     false);
    }
    const uint32_t selfId = ctx.self.id;
    sys.schedule(DEPLOY_DELAY_MS, [&sys, selfId, tx, ty, fx, fy]() {
      Player* self = sys.findPlayer(selfId);
      if (!self || self->isDead()) return;
      std::vector<Mirror> before = mirrors(sys, *self);
      placeMirror(sys, *self, tx, ty, fx, fy);
      // The slap: a ring out of the floor where the mirror stands up.
      sys.fxBurst(tx, ty, 26.0f, VfxTheme::Optic);
      sys.fxRing(tx, ty, 46.0f, VfxTheme::Optic);
      if (before.empty()) return;
      const Mirror& prev = before.back();
      sys.fxBeam(prev.x, prev.y, tx, ty, LINK_HALF_WIDTH, 260.0f,
                 VfxTheme::Optic);
      sys.enemiesInLine(prev.x, prev.y, tx, ty, LINK_HALF_WIDTH,
                        [&](Enemy& enemy) {
                          pushOffLine(sys, enemy, prev.x, prev.y, tx, ty,
                                      LINK_PUSH);
                          sys.fxBurst(enemy.x, enemy.y, 24.0f, VfxTheme::Optic);
                          sys.touchEnemy(selfId, enemy, DamageFlag::Basic);
                        });
    });
  }

  // The barrier: consecutive mirrors (oldest to newest) are joined.
  void barrierPulse(AbilitySystem& sys, Player& self) {
    std::vector<Mirror> live = mirrors(sys, self);
    if (live.size() < 2) return;
    const float now = sys.nowMs();
    const uint32_t selfId = self.id;
    for (size_t i = 0; i + 1 < live.size(); i++) {
      const Mirror a = live[i], b = live[i + 1];
      sys.enemiesInLine(a.x, a.y, b.x, b.y, BARRIER_HALF_WIDTH,
                        [&](Enemy& enemy) {
                          float& last = lastBarrierHit[hitKey(selfId, enemy.id)];
                          if (last > 0.0f && now - last < BARRIER_REHIT_MS) return;
                          last = now;
                          pushOffLine(sys, enemy, a.x, a.y, b.x, b.y,
                                      BARRIER_PUSH);
                          sys.fxBurst(enemy.x, enemy.y, 20.0f, VfxTheme::Optic);
                          sys.applyToEnemy(enemy, EffectType::Expose, 1, selfId);
                          sys.touchEnemy(selfId, enemy);
                        });
    }
  }

  // Q: limiters off. The beam runs for RELEASE_MS, then he is spent.
  void fullRelease(AbilityContext& ctx) {
    Player& self = ctx.self;
    self.kitMode = Arena::KadeMode::Releasing;
    self.kitTimer[0] = RELEASE_MS;
    self.kitTimer[2] = std::atan2(ctx.dirY, ctx.dirX);
    self.kitTimer[3] = PULSE_MS;  // first pulse on the next tick
    ctx.sys.fxRing(self.x, self.y, 90.0f, VfxTheme::Optic);
  }

  void releasePulse(AbilitySystem& sys, Player& self) {
    const float now = sys.nowMs();
    const uint32_t selfId = self.id;
    for (const Segment& seg :
         tracePath(sys, self.x, self.y, std::cos(self.kitTimer[2]),
                   std::sin(self.kitTimer[2]), RELEASE_RANGE, RELEASE_EXIT_MIN)) {
      // Each pulse's beam outlives the pulse a little, so it reads as one.
      sys.fxBeam(seg.x0, seg.y0, seg.x1, seg.y1, RELEASE_HALF_WIDTH,
                 PULSE_MS * 1.8f, VfxTheme::Optic);
      sys.enemiesInLine(seg.x0, seg.y0, seg.x1, seg.y1, RELEASE_HALF_WIDTH,
                        [&](Enemy& enemy) {
                          float& last = lastReleaseHit[hitKey(selfId, enemy.id)];
                          if (last > 0.0f && now - last < RELEASE_RESTUN_MS) return;
                          last = now;
                          sys.applyToEnemy(enemy, EffectType::Stunned, 1, selfId,
                                           RELEASE_STUN_MS);
                          sys.touchEnemy(selfId, enemy);
                        });
    }
  }

  // LSHIFT: a mirror where he stands, and he comes out of the one nearest
  // the cursor.
  void mirrorStep(AbilityContext& ctx) {
    AbilitySystem& sys = ctx.sys;
    Player& self = ctx.self;
    std::vector<Mirror> live = mirrors(sys, self);
    if (live.empty()) return;
    const Mirror* target = &live.front();
    for (const Mirror& m : live) {
      if (dist(m.x, m.y, ctx.aimX, ctx.aimY) <
          dist(target->x, target->y, ctx.aimX, ctx.aimY)) {
        target = &m;
      }
    }
    const Mirror to = *target;
    const float fromX = self.x, fromY = self.y;
    float dx = to.x - fromX, dy = to.y - fromY;
    // The mirror he leaves faces the way he went.
    float fx, fy;
    Arena::KadeMode::mirrorFacing(fromX, fromY, to.x, to.y, fromX - dx,
                                  fromY - dy, fx, fy);
    placeMirror(sys, self, fromX, fromY, fx, fy, to.id);
    float d = std::sqrt(dx * dx + dy * dy);
    float landX = to.x, landY = to.y;
    if (d > 0.001f) {
      landX += dx / d * STEP_LAND_PAST;
      landY += dy / d * STEP_LAND_PAST;
    }
    sys.clampToWorld(landX, landY);
    sys.fxDashTrail(fromX, fromY, landX, landY, VfxTheme::Optic);
    sys.fxBurst(fromX, fromY, 34.0f, VfxTheme::Optic);
    sys.blinkPlayer(self, landX, landY);
    sys.fxBurst(landX, landY, 34.0f, VfxTheme::Optic);
  }
};

// ===========================================================================
// G3F-0427 "Jeff", the Recycler Bot (Striker)
//   kitTimer[0]   Thermal Disassembly heat, 0-HEAT_MAX
//   kitTimer[1]   ms since the beam last fired (cooling starts after a beat)
//   kitTimer[2]   overheat vent left (ms)
//   kitCounter[0] Resonance stacks, mirrored here for speedMultiplier
//   kitMode       Arena::JeffMode bits (treads, overheated)
//   resource      heat, 0-255, for the HUD and the gauge on his back
// Biomass: every enemy that dies leaves a pile (a zone of variant
// JeffMode::BiomassZone) while a Jeff is in the match. Any Jeff can vacuum
// any pile, so the whole team's kills feed him.
// ===========================================================================
class JeffKit : public Kit {
 public:
  // Passive, Biomass Reactor: per stack of Resonance.
  static constexpr float RESONANCE_SPEED = 0.03f;
  static constexpr float RESONANCE_DAMAGE = 0.05f;
  static constexpr float RESONANCE_MS = 20000.0f;  // refreshed by a harvest

  // LMB, Thermal Disassembly.
  static constexpr float BEAM_RANGE = 470.0f;
  static constexpr float BEAM_HALF_WIDTH = 14.0f;
  static constexpr float BEAM_DAMAGE = 12.0f;
  static constexpr float HEAT_MAX = 100.0f;
  static constexpr float HEAT_PER_SHOT = 7.0f;    // 15 shots, about 2.7s
  static constexpr float COOL_DELAY_MS = 300.0f;
  static constexpr float COOL_PER_S = 45.0f;
  static constexpr float VENT_MS = 1600.0f;       // the forced reload

  // RMB, Acquire Biomass.
  static constexpr float PILE_LIFE_MS = 12000.0f;
  static constexpr float PILE_RADIUS = 18.0f;
  static constexpr float EMPTY_HARVEST_COOLDOWN_MS = 250.0f;

  // Q, Reverse of Installation.
  static constexpr float BLAST_RANGE = 620.0f;
  static constexpr float BLAST_HALF_WIDTH = 46.0f;
  static constexpr float BLAST_DAMAGE = 40.0f;
  static constexpr float BLAST_DAMAGE_PER_STACK = 16.0f;
  static constexpr float BLAST_LOCK_MS = 380.0f;

  // LSHIFT, They See Me Rollin'.
  static constexpr int TREAD_HASTE = 2;
  static constexpr float TREAD_SPEED = 2.0f;  // double base run speed
  static constexpr float TREAD_HASTE_MS = 600.0f;

  static int resonance(AbilitySystem& sys, const Player& self) {
    return sys.effects().getPlayerEffects(self.id).getStacks(
        EffectType::Resonance);
  }

  bool canCast(AbilitySystem& sys, const Player& self, int slot) override {
    (void)sys;
    if (slot == 0) return !Arena::JeffMode::overheated(self.kitMode);
    // The vacuum is part of his legs: pressing it on treads stands him back
    // up (chargeTick), so it is never refused.
    return slot >= 0 && slot <= 3;
  }

  void chargeTick(AbilityContext& ctx, int slot, float dtMs) override {
    (void)dtMs;
    if (slot == 1 && Arena::JeffMode::treads(ctx.self.kitMode)) {
      standUp(ctx);
    }
  }

  float speedMultiplier(const Player& self) const override {
    float mult = 1.0f + RESONANCE_SPEED * static_cast<float>(self.kitCounter[0]);
    if (Arena::JeffMode::treads(self.kitMode)) mult *= TREAD_SPEED;
    return mult;
  }

  float damageDealtMultiplier(AbilitySystem& sys, const Player& self) override {
    return 1.0f + RESONANCE_DAMAGE * static_cast<float>(resonance(sys, self));
  }

  void onRoundStart(Player& self) override {
    self.kitMode = 0;
    self.kitTimer[0] = 0.0f;
    self.kitTimer[1] = 0.0f;
    self.kitTimer[2] = 0.0f;
    self.resource = 0;
  }

  void onEnemyDiedAnywhere(AbilitySystem& sys, Player& self,
                           const Enemy& enemy) override {
    (void)self;
    // One pile per death, however many Jeffs are playing.
    if (enemy.id == lastPileEnemy) return;
    lastPileEnemy = enemy.id;
    AbilitySystem::Zone pile;
    pile.ownerId = 0;
    pile.x = enemy.x;
    pile.y = enemy.y;
    pile.radius = PILE_RADIUS;
    pile.lifeMs = PILE_LIFE_MS;
    pile.tickMs = PILE_LIFE_MS;
    pile.theme = VfxTheme::Biomass;
    pile.variant = Arena::JeffMode::BiomassZone;
    sys.spawnZone(pile);
  }

  void cast(AbilityContext& ctx, int slot) override {
    switch (slot) {
      case 0:
        thermalDisassembly(ctx);
        break;
      case 1:
        acquireBiomass(ctx);
        break;
      case 2:
        reverseOfInstallation(ctx);
        break;
      case 3:
        rollOut(ctx);
        break;
      default:
        break;
    }
  }

  void tick(AbilitySystem& sys, Player& self, float dtMs) override {
    using namespace Arena::JeffMode;
    self.kitCounter[0] = resonance(sys, self);
    if (self.isDead()) {
      // He falls apart on his legs; the heat bleeds out.
      if (Arena::JeffMode::treads(self.kitMode)) dropTreadHaste(sys, self);
      self.kitMode = 0;
      self.kitTimer[0] = 0.0f;
      self.kitTimer[2] = 0.0f;
      self.resource = 0;
      return;
    }

    // Heat: venting is a full reload; otherwise it bleeds off once the
    // trigger has been let go for a beat.
    if (overheated(self.kitMode)) {
      self.kitTimer[2] -= dtMs;
      self.kitTimer[0] = HEAT_MAX * std::max(0.0f, self.kitTimer[2]) / VENT_MS;
      if (self.kitTimer[2] <= 0.0f) {
        self.kitTimer[0] = 0.0f;
        self.kitMode &= static_cast<uint8_t>(~OverheatBit);
      }
    } else {
      self.kitTimer[1] += dtMs;
      if (self.kitTimer[1] >= COOL_DELAY_MS) {
        self.kitTimer[0] =
            std::max(0.0f, self.kitTimer[0] - COOL_PER_S * dtMs / 1000.0f);
      }
    }
    self.resource = static_cast<uint8_t>(
        std::max(0.0f, std::min(1.0f, self.kitTimer[0] / HEAT_MAX)) * 255.0f);

    // On treads: hold +2 Haste for as long as he rolls.
    if (treads(self.kitMode)) {
      ActiveEffects& fx = sys.effects().mutableEffects(self.id, false);
      int haste = fx.getStacks(EffectType::Haste);
      if (haste < TREAD_HASTE) {
        sys.applyToPlayer(self, EffectType::Haste, TREAD_HASTE - haste,
                          self.id, TREAD_HASTE_MS);
      } else if (EffectInstance* h = fx.findEffect(EffectType::Haste)) {
        h->remainingDuration = std::max(h->remainingDuration, TREAD_HASTE_MS);
      }
    }
  }

 private:
  uint32_t lastPileEnemy = 0;

  // LMB: a hot cutting beam from the arm. It stops at the first enemy.
  void thermalDisassembly(AbilityContext& ctx) {
    AbilitySystem& sys = ctx.sys;
    Player& self = ctx.self;
    const float dx = ctx.dirX, dy = ctx.dirY;
    Enemy* first = nullptr;
    float best = BEAM_RANGE;
    float endX = self.x + dx * BEAM_RANGE, endY = self.y + dy * BEAM_RANGE;
    sys.clampToWorld(endX, endY);
    sys.enemiesInLine(self.x, self.y, endX, endY, BEAM_HALF_WIDTH,
                      [&](Enemy& enemy) {
                        float t = (enemy.x - self.x) * dx + (enemy.y - self.y) * dy;
                        if (t < best) {
                          best = t;
                          first = &enemy;
                        }
                      });
    if (first) {
      endX = self.x + dx * std::max(0.0f, best);
      endY = self.y + dy * std::max(0.0f, best);
    }
    sys.fxBeam(self.x, self.y, endX, endY, 5.0f, 110.0f, VfxTheme::Fire);
    if (first) {
      sys.fxBurst(first->x, first->y, 14.0f, VfxTheme::Fire);
      sys.damageEnemy(self.id, *first, BEAM_DAMAGE, DamageFlag::Basic);
    }
    self.kitTimer[1] = 0.0f;
    self.kitTimer[0] += HEAT_PER_SHOT;
    if (self.kitTimer[0] >= HEAT_MAX) {
      // Overheat: the vents blow and he has to reload.
      self.kitTimer[0] = HEAT_MAX;
      self.kitTimer[2] = VENT_MS;
      self.kitMode |= Arena::JeffMode::OverheatBit;
      sys.fxBurst(self.x, self.y, 40.0f, VfxTheme::Steel);
    }
  }

  // RMB released: everything rotting within reach is drawn into the tank.
  void acquireBiomass(AbilityContext& ctx) {
    AbilitySystem& sys = ctx.sys;
    Player& self = ctx.self;
    // A tap released before the first charge tick still leaves the treads.
    if (Arena::JeffMode::treads(self.kitMode)) standUp(ctx);
    const float radius = Arena::JeffMode::harvestRadius(ctx.charge);
    std::vector<uint32_t> piles;
    for (const AbilitySystem::Zone& zone : sys.allZones()) {
      if (zone.variant != Arena::JeffMode::BiomassZone || zone.lifeMs <= 0.0f) {
        continue;
      }
      if (dist(zone.x, zone.y, self.x, self.y) > radius + zone.radius) continue;
      piles.push_back(zone.id);
      sys.fxTether(zone.x, zone.y, self.x, self.y, 260.0f, VfxTheme::Biomass);
      sys.fxBurst(zone.x, zone.y, 20.0f, VfxTheme::Biomass);
    }
    sys.fxRing(self.x, self.y, radius, VfxTheme::Biomass);
    if (piles.empty()) {
      // Nothing to eat: most of the cooldown comes back.
      self.cooldownMs[1] = EMPTY_HARVEST_COOLDOWN_MS;
      return;
    }
    for (uint32_t id : piles) sys.endZone(id);
    int have = resonance(sys, self);
    int gain = std::min(static_cast<int>(piles.size()),
                        Arena::JeffMode::MAX_RESONANCE - have);
    if (gain > 0) {
      sys.applyToPlayer(self, EffectType::Resonance, gain, self.id, RESONANCE_MS);
    }
    // A harvest keeps the whole reactor warm, even at the cap.
    if (EffectInstance* r = sys.effects()
                                .mutableEffects(self.id, false)
                                .findEffect(EffectType::Resonance)) {
      r->remainingDuration = std::max(r->remainingDuration, RESONANCE_MS);
    }
    self.kitCounter[0] = resonance(sys, self);
    sys.fxBurst(self.x, self.y, 30.0f, VfxTheme::Biomass);
  }

  // Q: a wide, piercing beam of radiation. All Resonance goes into it.
  void reverseOfInstallation(AbilityContext& ctx) {
    AbilitySystem& sys = ctx.sys;
    Player& self = ctx.self;
    const int stacks = resonance(sys, self);
    if (stacks > 0) {
      // Discharged first, so the passive does not count them twice.
      sys.effects().removeEffect(self.id, false, EffectType::Resonance);
      sys.fxEffectVerb(EffectVerb::Detonate, EffectType::Resonance, self.id,
                       false, self.x, self.y, static_cast<float>(stacks), 0.0f);
    }
    self.kitCounter[0] = 0;
    self.castVariant = static_cast<uint8_t>(stacks);
    const float damage = BLAST_DAMAGE + BLAST_DAMAGE_PER_STACK * stacks;
    float endX = self.x + ctx.dirX * BLAST_RANGE;
    float endY = self.y + ctx.dirY * BLAST_RANGE;
    sys.clampToWorld(endX, endY);
    const float width = BLAST_HALF_WIDTH * (1.0f + 0.04f * stacks);
    sys.fxBeam(self.x, self.y, endX, endY, width, 420.0f + 30.0f * stacks,
               VfxTheme::Biomass);
    sys.fxRing(self.x, self.y, 60.0f + 6.0f * stacks, VfxTheme::Biomass);
    const uint32_t selfId = self.id;
    sys.enemiesInLine(self.x, self.y, endX, endY, width, [&](Enemy& enemy) {
      sys.fxBurst(enemy.x, enemy.y, 22.0f + 2.0f * stacks, VfxTheme::Biomass);
      sys.damageEnemy(selfId, enemy, damage);
    });
    self.actionLockMs = std::max(self.actionLockMs, BLAST_LOCK_MS);
  }

  // Treads back to legs, as if LSHIFT were pressed again.
  void standUp(AbilityContext& ctx) {
    assert(Arena::JeffMode::treads(ctx.self.kitMode));
    rollOut(ctx);
    assert(!Arena::JeffMode::treads(ctx.self.kitMode));
  }

  // LSHIFT: legs to treads and back.
  void rollOut(AbilityContext& ctx) {
    Player& self = ctx.self;
    self.kitMode ^= Arena::JeffMode::TreadsBit;
    const bool rolling = Arena::JeffMode::treads(self.kitMode);
    self.castVariant = rolling ? 1 : 0;
    ctx.sys.fxBurst(self.x, self.y, 36.0f, VfxTheme::Steel);
    if (rolling) {
      ctx.sys.applyToPlayer(self, EffectType::Haste, TREAD_HASTE, self.id,
                            TREAD_HASTE_MS);
    } else {
      dropTreadHaste(ctx.sys, self);
    }
  }

  // Legs again: the treads' Haste goes with them (other Haste stays).
  static void dropTreadHaste(AbilitySystem& sys, Player& self) {
    ActiveEffects& fx = sys.effects().mutableEffects(self.id, false);
    EffectInstance* haste = fx.findEffect(EffectType::Haste);
    if (!haste) return;
    if (haste->stacks <= TREAD_HASTE) {
      sys.effects().removeEffect(self.id, false, EffectType::Haste);
    } else {
      haste->stacks = static_cast<uint8_t>(haste->stacks - TREAD_HASTE);
    }
  }
};

// ===========================================================================
// Zephyr, the Galewalker (Playmaker): the first caster, and the twelve-slot
// kit in docs/design/ZEPHYR_KIT.md. A storm that builds: casts that charge
// Static, an instant that spends it for the crew's Tailwind, and burst
// windows (Storm Cell every 45 s, Hurricane every 90 s) that break whole
// packs. Between them he holds the priority target broken.
//   kitTimer[0]   mana (0 - ZEPHYR_MANA_MAX)
//   kitTimer[1]   in combat: time left (mana comes back slower)
//   kitTimer[2]   since the last Squall that gave Tailwind
//   kitTimer[3]   Tailwind's fade clock (a stack every TAILWIND_STEP_MS)
//   kitTimer[4]   Hurricane time left
//   kitTimer[5]   Calm Before the Storm time left
//   kitTimer[6]   Storm Front time left
//   kitTimer[7]   Storm Cell time left (0 while it waits on the Hurricane)
//   kitTimer[8]   Tailwind's refresh clock; kitTimer[9] the Hurricane's ring
//   kitCounter[0] Static (0 - ZEPHYR_STATIC_MAX)
//   kitCounter[1] Tailwind (0 - ZEPHYR_TAILWIND_MAX)
//   kitCounter[2] epoch: bumped every round (travelling squalls go quiet)
//   kitCounter[3] the enemy a Rising Gale is locked on while it casts
//   kitCounter[4] 1 once his breath is set up
//   kitTarget     the enemy carrying his Storm Cell (0 = none)
//   resource      mana, whole points
//   kitMode       Static, Tailwind, Hurricane and Storm Front (ArenaData.h)
//   kitX / kitY   Hurricane and Storm Front time left (ms); propX the Calm's
// ===========================================================================
class ZephyrKit : public Kit {
 public:
  // Slots (twelve-slot layout).
  static constexpr int Q = 1, W = 2, E = 3, ULT = 8, D = 10, F = 11;
  static constexpr int SQ = 5, SW = 6, SE = 7, SR = 12, SD = 13, SF = 14;
  static constexpr int STATIC_MAX = Arena::Tuning::ZEPHYR_STATIC_MAX;
  static constexpr int TAILWIND_MAX = Arena::Tuning::ZEPHYR_TAILWIND_MAX;
  static constexpr float GUST_SPEED = 640.0f;
  static constexpr float SPELL_RANGE = 400.0f;
  static constexpr float SNAP = 150.0f;           // cursor slack for a target
  static constexpr float SQUALL_SPEED = 450.0f;
  static constexpr float TAILWIND_RADIUS = 500.0f;
  static constexpr float TAILWIND_HOLD_MS = 10000.0f;
  static constexpr float TAILWIND_STEP_MS = 2000.0f;
  static constexpr float HURRICANE_MS = Arena::Tuning::ZEPHYR_HURRICANE_MS;
  static constexpr float HURRICANE_RADIUS = 450.0f;
  static constexpr float HURRICANE_PULL = 40.0f;  // px per second
  static constexpr float CELL_MS = Arena::Tuning::ZEPHYR_CELL_MS;
  static constexpr float CELL_RADIUS = 300.0f;
  static constexpr float CELL_STORE = 0.5f;       // of the poise it takes
  static constexpr float CALM_MS = Arena::Tuning::ZEPHYR_CALM_MS;
  static constexpr float FRONT_MS = 8000.0f;
  static constexpr float FRONT_MULT = 1.3f;
  static constexpr float THUNDERCLAP_RADIUS = 260.0f;
  static constexpr float UPDRAFT_RADIUS = 120.0f;
  static constexpr float BREATH_RANGE = 560.0f;
  static constexpr float BREATH_SNAP = 170.0f;

  // The gust flies to where the target will be.
  float attackTravelMs(float distance) const override {
    return distance / GUST_SPEED * 1000.0f;
  }

  static int staticOf(const Player& p) { return p.kitCounter[0]; }
  static bool raging(const Player& p) { return p.kitTimer[4] > 0.0f; }
  static bool front(const Player& p) { return p.kitTimer[6] > 0.0f; }
  // The Hurricane doubles his poise; the Storm Front adds to it.
  static float poiseMult(const Player& p) {
    return (raging(p) ? 2.0f : 1.0f) * (front(p) ? FRONT_MULT : 1.0f);
  }
  static float cost(const Player& self, int slot) {
    switch (slot) {
      // Mana is a light budget, not his game (a human's call, 2026-12-02):
      // a gale ramp roughly pays for itself; holding Thunderbolt does not.
      case Q:
        return staticOf(self) >= STATIC_MAX
                   ? 6.0f
                   : 2.0f + static_cast<float>(staticOf(self));
      case W: return 10.0f;
      case ULT: return 20.0f;
      case D: return 5.0f;
      case F: return 10.0f;
      case SW: return 10.0f;
      case SE: return 10.0f;
      case SD: return 5.0f;
      case SF: return 10.0f;
      default: return 0.0f;  // Squall, Stolen Breath, the Calm, the auto
    }
  }
  static bool affords(const Player& self, int slot) {
    return self.kitTimer[0] + 0.001f >= cost(self, slot);
  }
  static void spend(Player& self, int slot) {
    self.kitTimer[0] = std::max(0.0f, self.kitTimer[0] - cost(self, slot));
  }

  static bool foe(const Enemy& e) {
    return e.state != EnemyState::Dead && !Arena::isCivilian(e.type) &&
           !e.isPrisoner();
  }
  static bool immovable(const Enemy& e) {
    return e.type == Arena::EnemyKind::VenoxaridBehemoth ||
           e.type == Arena::EnemyKind::Boss || e.hardCast;
  }
  // His own poise (his damage carries none of its own).
  static bool shake(AbilitySystem& sys, const Player& self, Enemy& enemy,
                    float amount) {
    return sys.addPoise(self.id, enemy, amount * poiseMult(self));
  }
  static void hurt(AbilitySystem& sys, uint32_t selfId, Enemy& enemy,
                   float damage, uint32_t flags = DamageFlag::None) {
    sys.damageEnemy(selfId, enemy, damage, flags | DamageFlag::NoPoise);
  }
  static Player* me(AbilitySystem& sys, uint32_t id, int epoch) {
    Player* p = sys.findPlayer(id);
    if (!p || p->isDead() || p->kitCounter[2] != epoch) return nullptr;
    return p;
  }

  // A spell's target: the enemy under the cursor, else the one he is
  // attacking; within `range` of him.
  static Enemy* spellTarget(AbilitySystem& sys, const Player& self,
                            float aimX, float aimY, float range) {
    Enemy* best = nullptr;
    float bestD = 1e9f;
    for (auto& [id, enemy] : sys.enemySystem().getEnemies()) {
      if (!foe(enemy)) continue;
      if (dist(self.x, self.y, enemy.x, enemy.y) > range + enemy.radius) {
        continue;
      }
      float d = dist(aimX, aimY, enemy.x, enemy.y);
      if (d > SNAP + enemy.radius) continue;
      if (d < bestD) {
        bestD = d;
        best = &enemy;
      }
    }
    if (best) return best;
    Enemy* t = sys.findEnemy(self.attackTargetId);
    if (t && foe(*t) &&
        dist(self.x, self.y, t->x, t->y) <= range + t->radius) {
      return t;
    }
    return nullptr;
  }
  // Rising Gale's target: the one it locked on when the cast began.
  static Enemy* galeTarget(AbilitySystem& sys, const Player& self) {
    if (self.kitCounter[3] != 0) {
      Enemy* t = sys.findEnemy(static_cast<uint32_t>(self.kitCounter[3]));
      if (t && foe(*t) &&
          dist(self.x, self.y, t->x, t->y) <= SPELL_RANGE + 80.0f + t->radius) {
        return t;
      }
      return nullptr;
    }
    return spellTarget(sys, self, self.aimX, self.aimY, SPELL_RANGE);
  }
  // Stolen Breath's target: a casting enemy near the cursor first.
  static Enemy* breathTarget(AbilitySystem& sys, const Player& self,
                             float aimX, float aimY) {
    Enemy* best = nullptr;
    float bestScore = 1e9f;
    for (auto& [id, enemy] : sys.enemySystem().getEnemies()) {
      if (!foe(enemy)) continue;
      if (dist(self.x, self.y, enemy.x, enemy.y) > BREATH_RANGE) continue;
      float d = dist(aimX, aimY, enemy.x, enemy.y);
      if (d > BREATH_SNAP + enemy.radius) continue;
      float score = d - (enemy.channeling ? 1000.0f : 0.0f);
      if (score < bestScore) {
        bestScore = score;
        best = &enemy;
      }
    }
    return best;
  }
  // Slipstream's ally: the one nearest the cursor, within reach of him.
  static Player* slipTarget(AbilitySystem& sys, const Player& self,
                            float aimX, float aimY) {
    Player* best = nullptr;
    float bestD = 1e9f;
    for (auto& [id, ally] : sys.allPlayers()) {
      if (ally.id == self.id || ally.isDead() || ally.characterId == 0) {
        continue;
      }
      if (dist(self.x, self.y, ally.x, ally.y) > SPELL_RANGE) continue;
      float d = dist(aimX, aimY, ally.x, ally.y);
      if (d < bestD) {
        bestD = d;
        best = &ally;
      }
    }
    return best;
  }

  // ---- Tailwind: the crew's Haste -----------------------------------------
  // Allies near him hold at least his Tailwind in Haste (other Haste stays).
  static void holdHaste(AbilitySystem& sys, Player& ally, int level,
                        uint32_t by) {
    if (level <= 0) return;
    ActiveEffects& fx = sys.effects().mutableEffects(ally.id, false);
    EffectInstance* haste = fx.findEffect(EffectType::Haste);
    if (!haste) {
      sys.applyToPlayer(ally, EffectType::Haste, level, by, 700.0f);
      return;
    }
    if (haste->stacks < level) haste->stacks = static_cast<uint8_t>(level);
    haste->remainingDuration = std::max(haste->remainingDuration, 700.0f);
  }
  static void refreshTailwind(AbilitySystem& sys, Player& self) {
    const int level = self.kitCounter[1];
    sys.playersInCircle(self.x, self.y, TAILWIND_RADIUS, [&](Player& ally) {
      holdHaste(sys, ally, level, self.id);
    });
  }
  // A stack fades: allies above it come down one.
  static void fadeTailwind(AbilitySystem& sys, Player& self) {
    const int level = --self.kitCounter[1];
    sys.playersInCircle(self.x, self.y, TAILWIND_RADIUS, [&](Player& ally) {
      ActiveEffects& fx = sys.effects().mutableEffects(ally.id, false);
      EffectInstance* haste = fx.findEffect(EffectType::Haste);
      if (haste && haste->stacks > level) {
        if (haste->stacks <= 1) {
          sys.effects().removeEffect(ally.id, false, EffectType::Haste);
        } else {
          haste->stacks = static_cast<uint8_t>(haste->stacks - 1);
        }
      }
    });
  }

  // ---- Storm Cell -----------------------------------------------------------
  // The cell bursts outward from (x, y): every enemy it reaches but the one
  // that carried it takes the poise stored, all at once, and a shove.
  static void eruptAt(AbilitySystem& sys, const Player& self, float x, float y,
                      uint32_t carrierId, float stored) {
    AbilitySystem::CreditSlot credit(sys, self.id, F);  // Storm Cell
    sys.fxBurst(x, y, CELL_RADIUS * 0.55f, VfxTheme::Wind);
    sys.fxRing(x, y, CELL_RADIUS, VfxTheme::Wind);
    sys.fxRing(x, y, CELL_RADIUS * 0.6f, VfxTheme::Ice);
    const uint32_t selfId = self.id;
    sys.enemiesInCircle(x, y, CELL_RADIUS, [&](Enemy& enemy) {
      if (enemy.id == carrierId) return;
      if (!immovable(enemy)) sys.knockbackEnemy(enemy, x, y, 80.0f);
      hurt(sys, selfId, enemy, 0.4f * stored);
      if (Enemy* still = sys.findEnemy(enemy.id)) {
        sys.addPoise(selfId, *still, stored, false);
      }
    });
  }
  static void erupt(AbilitySystem& sys, Player& self) {
    Enemy* carrier = sys.findEnemy(self.kitTarget);
    self.kitTarget = 0;
    self.kitTimer[7] = 0.0f;
    if (!carrier) return;
    const float stored = carrier->stormStored;
    carrier->stormCellBy = 0;
    carrier->stormStored = 0.0f;
    carrier->stormWaitsOnHurricane = false;
    eruptAt(sys, self, carrier->x, carrier->y, carrier->id, stored);
  }

  // ---- the kit ------------------------------------------------------------
  int castHaste(const Player& self) const override { return staticOf(self); }

  void onCastStart(AbilitySystem& sys, Player& self, int slot) override {
    if (slot != Q) return;
    self.kitCounter[3] = 0;
    if (Enemy* t = spellTarget(sys, self, self.aimX, self.aimY, SPELL_RANGE)) {
      self.kitCounter[3] = static_cast<int>(t->id);
    }
  }
  void onCastStopped(AbilitySystem&, Player& self, int slot) override {
    if (slot == Q) self.kitCounter[3] = 0;
  }

  bool canCast(AbilitySystem& sys, const Player& self, int slot) override {
    if (!affords(self, slot)) return false;
    switch (slot) {
      case Q:
        return galeTarget(sys, self) != nullptr;
      case E:
        return staticOf(self) >= 1 &&
               spellTarget(sys, self, self.aimX, self.aimY, SPELL_RANGE) !=
                   nullptr;
      case F:
      case SW:
        return spellTarget(sys, self, self.aimX, self.aimY, SPELL_RANGE) !=
               nullptr;
      case SQ:
        return breathTarget(sys, self, self.aimX, self.aimY) != nullptr;
      case SD:
        return slipTarget(sys, self, self.aimX, self.aimY) != nullptr;
      default:
        return true;
    }
  }

  void cast(AbilityContext& ctx, int slot) override {
    AbilitySystem& sys = ctx.sys;
    Player& self = ctx.self;
    const uint32_t selfId = self.id;
    const int epoch = self.kitCounter[2];
    AbilitySystem* s = &sys;

    switch (slot) {
      case 0: {
        // Gust: a punch of compressed air at his target. No shove: the
        // pack stays where the Defender has it.
        AbilitySystem::Projectile gust;
        gust.ownerId = selfId;
        gust.x = self.x + ctx.dirX * 18.0f;
        gust.y = self.y + ctx.dirY * 18.0f;
        gust.vx = ctx.dirX * GUST_SPEED;
        gust.vy = ctx.dirY * GUST_SPEED;
        gust.radius = 22.0f;
        gust.lifeMs = 520.0f;
        gust.theme = VfxTheme::Wind;
        gust.sprite = 1;
        gust.onHitEnemy = [s, selfId, epoch](AbilitySystem::Projectile&,
                                             Enemy& enemy) {
          hurt(*s, selfId, enemy, 12.0f, DamageFlag::Basic);
          Player* z = me(*s, selfId, epoch);
          Enemy* still = s->findEnemy(enemy.id);
          if (z && still) shake(*s, *z, *still, 3.0f);
        };
        sys.spawnProjectile(gust);
        break;
      }
      case Q: {
        // Rising Gale, or at full Static, Thunderbolt.
        Enemy* t = galeTarget(sys, self);
        self.kitCounter[3] = 0;
        if (!t) return;
        spend(self, Q);
        const int st = staticOf(self);
        if (st >= STATIC_MAX) {
          // Thunderbolt: lightning from the sky, double a full gale's poise.
          self.castVariant = 1;
          sys.fxBeam(t->x, t->y - 340.0f, t->x, t->y, 10.0f, 260.0f,
                     VfxTheme::Ice);
          sys.fxBurst(t->x, t->y, 46.0f, VfxTheme::Ice);
          const uint32_t tid = t->id;
          hurt(sys, selfId, *t, 30.0f);
          if (Enemy* still = sys.findEnemy(tid)) shake(sys, self, *still, 50.0f);
        } else {
          sys.fxDashTrail(self.x, self.y, t->x, t->y, VfxTheme::Wind);
          sys.fxBurst(t->x, t->y, 26.0f + 6.0f * static_cast<float>(st),
                      VfxTheme::Wind);
          const uint32_t tid = t->id;
          hurt(sys, selfId, *t, 12.0f + 4.0f * static_cast<float>(st));
          if (Enemy* still = sys.findEnemy(tid)) {
            shake(sys, self, *still, 10.0f + 5.0f * static_cast<float>(st));
          }
          self.kitCounter[0] = st + 1;
        }
        break;
      }
      case W: {
        // Vortex: drag the pack together. A little poise, no Stun: it does
        // not spend a break nobody asked for.
        spend(self, W);
        float x, y;
        aimPoint(ctx, 460.0f, x, y);
        const float radius = 140.0f + 100.0f * ctx.charge;
        AbilitySystem::Zone swirl;
        swirl.ownerId = selfId;
        swirl.x = x;
        swirl.y = y;
        swirl.radius = radius;
        swirl.lifeMs = 700.0f;
        swirl.tickMs = 10000.0f;  // visual only
        swirl.theme = VfxTheme::Wind;
        swirl.variant = 2;
        sys.spawnZone(swirl);
        sys.enemiesInCircle(x, y, radius, [&](Enemy& enemy) {
          if (!immovable(enemy)) sys.pullEnemy(enemy, x, y, radius, 14.0f);
          const uint32_t id = enemy.id;
          hurt(sys, selfId, enemy, 10.0f);
          if (Enemy* still = sys.findEnemy(id)) shake(sys, self, *still, 10.0f);
        });
        break;
      }
      case E: {
        // Squall: spend the Static. A slow, heavy squall rolls at the
        // target and bursts over everything around it; the crew gets
        // Tailwind, a stack per two Static.
        Enemy* t = spellTarget(sys, self, ctx.aimX, ctx.aimY, SPELL_RANGE);
        if (!t) return;
        const int st = staticOf(self);
        self.kitCounter[0] = 0;
        const int gain = st / 2;
        if (gain > 0) {
          self.kitCounter[1] = std::min(TAILWIND_MAX, self.kitCounter[1] + gain);
          self.kitTimer[2] = 0.0f;
          self.kitTimer[3] = 0.0f;
          refreshTailwind(sys, self);
          sys.fxRing(self.x, self.y, 90.0f, VfxTheme::Wind);
        }
        // Aim where the target will be when it arrives.
        float d = std::max(1.0f, dist(self.x, self.y, t->x, t->y));
        float lead = d / SQUALL_SPEED;
        float ax = t->x + t->vx * lead, ay = t->y + t->vy * lead;
        float dx = ax - self.x, dy = ay - self.y;
        float dd = std::max(1.0f, std::sqrt(dx * dx + dy * dy));
        AbilitySystem::Projectile squall;
        squall.ownerId = selfId;
        squall.x = self.x + dx / dd * 20.0f;
        squall.y = self.y + dy / dd * 20.0f;
        squall.vx = dx / dd * SQUALL_SPEED;
        squall.vy = dy / dd * SQUALL_SPEED;
        squall.radius = 30.0f;
        squall.lifeMs = dd / SQUALL_SPEED * 1000.0f + 40.0f;
        squall.theme = VfxTheme::Wind;
        squall.sprite = 0;
        const uint32_t targetId = t->id;
        squall.onEnd = [s, selfId, epoch, st,
                        targetId](AbilitySystem::Projectile& p) {
          Player* z = me(*s, selfId, epoch);
          if (!z) return;
          const float radius = 100.0f + 20.0f * static_cast<float>(st);
          s->fxBurst(p.x, p.y, radius * 0.7f, VfxTheme::Wind);
          s->fxRing(p.x, p.y, radius, VfxTheme::Wind);
          s->enemiesInCircle(p.x, p.y, radius, [&](Enemy& enemy) {
            const uint32_t id = enemy.id;
            hurt(*s, selfId, enemy, 8.0f * static_cast<float>(st));
            if (Enemy* still = s->findEnemy(id)) {
              shake(*s, *z, *still,
                    10.0f * static_cast<float>(st) * (id == targetId ? 2.0f : 1.0f));
            }
          });
        };
        sys.spawnProjectile(squall);
        break;
      }
      case ULT: {
        // Hurricane: the channel is done. Full Static, and for 10 s the
        // pack drifts in toward him and his poise is doubled.
        spend(self, ULT);
        self.kitCounter[0] = STATIC_MAX;
        self.kitTimer[4] = HURRICANE_MS;
        self.kitTimer[9] = 0.0f;
        sys.fxBurst(self.x, self.y, 120.0f, VfxTheme::Wind);
        sys.fxRing(self.x, self.y, HURRICANE_RADIUS, VfxTheme::Wind);
        break;
      }
      case D: {
        // Tempest Dash: a long dash through enemies.
        spend(self, D);
        const float distance = 300.0f;
        float endX = self.x + ctx.dirX * distance;
        float endY = self.y + ctx.dirY * distance;
        sys.clampToWorld(endX, endY);
        sys.fxDashTrail(self.x, self.y, endX, endY, VfxTheme::Wind);
        sys.enemiesInLine(self.x, self.y, endX, endY, 30.0f, [&](Enemy& enemy) {
          hurt(sys, selfId, enemy, 10.0f);
        });
        sys.dashPlayer(self, ctx.dirX, ctx.dirY, distance, 180.0f, true);
        break;
      }
      case F: {
        // Storm Cell: seed it, refill the Static. Half the poise the target
        // takes is stored; when it erupts, everyone around takes all of it.
        Enemy* t = spellTarget(sys, self, ctx.aimX, ctx.aimY, SPELL_RANGE);
        if (!t) return;
        spend(self, F);
        if (self.kitTarget != 0) erupt(sys, self);
        t->stormCellBy = selfId;
        t->stormStored = 0.0f;
        t->stormWaitsOnHurricane = raging(self);
        self.kitTarget = t->id;
        self.kitTimer[7] = raging(self) ? 0.0f : CELL_MS;
        self.kitCounter[0] = STATIC_MAX;
        sys.fxRing(t->x, t->y, 70.0f, VfxTheme::Ice);
        sys.fxBurst(t->x, t->y, 34.0f, VfxTheme::Wind);
        break;
      }
      case SQ: {
        // Stolen Breath: the Interrupt, with a lockout.
        Enemy* target = breathTarget(sys, self, ctx.aimX, ctx.aimY);
        if (!target) return;
        sys.fxDashTrail(self.x, self.y, target->x, target->y, VfxTheme::Wind);
        sys.fxBurst(target->x, target->y, 40.0f, VfxTheme::Wind);
        sys.enemySystem().interrupt(*target, selfId);
        sys.applyToEnemy(*target, EffectType::Silenced, 1, selfId, 4000.0f);
        break;
      }
      case SW: {
        // Pressure Drop: the air collapses on one enemy.
        Enemy* t = spellTarget(sys, self, ctx.aimX, ctx.aimY, SPELL_RANGE);
        if (!t) return;
        spend(self, SW);
        sys.fxRing(t->x, t->y, 90.0f, VfxTheme::Wind);
        sys.fxBurst(t->x, t->y, 44.0f, VfxTheme::Wind);
        shake(sys, self, *t, 35.0f);
        break;
      }
      case SE: {
        // Thunderclap: lightning strikes him and throws back everything
        // near, the closer the harder.
        spend(self, SE);
        sys.fxBeam(self.x, self.y - 360.0f, self.x, self.y, 14.0f, 280.0f,
                   VfxTheme::Ice);
        sys.fxBurst(self.x, self.y, 90.0f, VfxTheme::Ice);
        sys.fxRing(self.x, self.y, THUNDERCLAP_RADIUS, VfxTheme::Ice);
        const float x = self.x, y = self.y;
        sys.enemiesInCircle(x, y, THUNDERCLAP_RADIUS, [&](Enemy& enemy) {
          const float k =
              1.0f - std::clamp(dist(x, y, enemy.x, enemy.y) /
                                    THUNDERCLAP_RADIUS, 0.0f, 1.0f);
          const uint32_t id = enemy.id;
          hurt(sys, selfId, enemy, 5.0f + 15.0f * k);
          Enemy* still = sys.findEnemy(id);
          if (!still) return;
          shake(sys, self, *still, 10.0f + 70.0f * k);
          if (!immovable(*still)) sys.knockbackEnemy(*still, x, y, 120.0f);
        });
        break;
      }
      case SR: {
        // Calm Before the Storm: breath returns faster and faster, then the
        // storm breaks (Storm Front).
        self.kitTimer[5] = CALM_MS;
        sys.fxRing(self.x, self.y, 70.0f, VfxTheme::Wind);
        break;
      }
      case SD: {
        // Slipstream: ride the wind to an ally; they get Tailwind and the
        // enemies around them are blown back.
        Player* ally = slipTarget(sys, self, ctx.aimX, ctx.aimY);
        if (!ally) return;
        spend(self, SD);
        float dx = ally->x - self.x, dy = ally->y - self.y;
        float dd = std::max(1.0f, std::sqrt(dx * dx + dy * dy));
        float go = std::max(0.0f, dd - 2.0f * Arena::Tuning::PLAYER_RADIUS);
        sys.fxDashTrail(self.x, self.y, ally->x, ally->y, VfxTheme::Wind);
        sys.dashPlayer(self, dx / dd, dy / dd, go, 200.0f, true);
        sys.applyToPlayer(*ally, EffectType::Haste, 2, selfId, 4000.0f);
        const float ax = ally->x, ay = ally->y;
        sys.fxRing(ax, ay, 120.0f, VfxTheme::Wind);
        sys.enemiesInCircle(ax, ay, 120.0f, [&](Enemy& enemy) {
          if (!immovable(enemy)) sys.knockbackEnemy(enemy, ax, ay, 100.0f);
        });
        break;
      }
      case SF: {
        // Updraft: a column of rising air throws them up; they land shaken.
        // Airborne turns on the Striker's opening without spending a break.
        spend(self, SF);
        float x, y;
        aimPoint(ctx, SPELL_RANGE, x, y);
        sys.fxBurst(x, y, UPDRAFT_RADIUS, VfxTheme::Wind);
        sys.fxRing(x, y, UPDRAFT_RADIUS + 20.0f, VfxTheme::Wind);
        const float landing = 15.0f * poiseMult(self);
        sys.enemiesInCircle(x, y, UPDRAFT_RADIUS, [&](Enemy& enemy) {
          if (immovable(enemy)) return;
          sys.knockUpEnemy(enemy, 1000.0f);
          const uint32_t id = enemy.id;
          s->schedule(1000.0f, [s, selfId, id, landing]() {
            if (Enemy* e = s->findEnemy(id)) s->addPoise(selfId, *e, landing);
          });
        });
        break;
      }
      default:
        break;
    }
  }

  void onDealDamage(AbilitySystem&, Player& self, Enemy&, float,
                    uint32_t) override {
    self.kitTimer[1] = Arena::Tuning::ZEPHYR_COMBAT_MS;
  }
  float onTakeDamage(AbilitySystem&, Player& self, float damage,
                     uint32_t) override {
    self.kitTimer[1] = Arena::Tuning::ZEPHYR_COMBAT_MS;
    return damage;
  }
  float damageDealtMultiplier(AbilitySystem&, const Player& self) override {
    return front(self) ? FRONT_MULT : 1.0f;
  }
  void onEnemyDiedAnywhere(AbilitySystem& sys, Player& self,
                           const Enemy& enemy) override {
    // The carrier died: the cell bursts where it fell.
    if (self.kitTarget == 0 || enemy.id != self.kitTarget) return;
    self.kitTarget = 0;
    self.kitTimer[7] = 0.0f;
    if (self.isDead()) return;
    eruptAt(sys, self, enemy.x, enemy.y, enemy.id, enemy.stormStored);
  }

  void tick(AbilitySystem& sys, Player& self, float dtMs) override {
    using namespace Arena::Tuning;
    if (self.kitCounter[4] == 0) {
      // Fresh in the world (before any round reset): a full breath.
      self.kitCounter[4] = 1;
      self.kitTimer[0] = ZEPHYR_MANA_MAX;
    }
    const float dt = dtMs / 1000.0f;
    self.kitTimer[1] = std::max(0.0f, self.kitTimer[1] - dtMs);
    // Breath.
    float regen = self.kitTimer[1] > 0.0f ? ZEPHYR_MANA_REGEN_COMBAT
                                          : ZEPHYR_MANA_REGEN_IDLE;
    if (self.kitTimer[5] > 0.0f) {
      // Calm Before the Storm: 3 a second, rising to 64 over its 3 s: a
      // full breath (about 100 mana; a human, 2026-12-07).
      const float u = 1.0f - self.kitTimer[5] / CALM_MS;
      regen = std::max(regen, 3.0f + 61.0f * u);
      self.kitTimer[5] -= dtMs;
      if (self.kitTimer[5] <= 0.0f) {
        self.kitTimer[5] = 0.0f;
        self.kitTimer[6] = FRONT_MS;  // the storm breaks
        sys.fxBurst(self.x, self.y, 80.0f, VfxTheme::Ice);
        sys.fxRing(self.x, self.y, 140.0f, VfxTheme::Ice);
      }
    }
    // The Hurricane is a breath too: high regeneration for its 15 s, so
    // the burn's Thunderbolts pay for themselves.
    if (raging(self)) regen = std::max(regen, ZEPHYR_HURRICANE_REGEN);
    self.kitTimer[0] = std::min(ZEPHYR_MANA_MAX, self.kitTimer[0] + regen * dt);
    self.kitTimer[6] = std::max(0.0f, self.kitTimer[6] - dtMs);

    // Tailwind: held on the crew near him; fades a stack at a time once
    // he stops spending Static.
    if (self.kitCounter[1] > 0) {
      self.kitTimer[2] += dtMs;
      if (self.kitTimer[2] > TAILWIND_HOLD_MS) {
        self.kitTimer[3] += dtMs;
        if (self.kitTimer[3] >= TAILWIND_STEP_MS) {
          self.kitTimer[3] -= TAILWIND_STEP_MS;
          fadeTailwind(sys, self);
        }
      }
      self.kitTimer[8] -= dtMs;
      if (self.kitTimer[8] <= 0.0f && self.kitCounter[1] > 0) {
        self.kitTimer[8] = 250.0f;
        refreshTailwind(sys, self);
      }
    }

    // The Hurricane: the pack drifts in toward him.
    if (self.kitTimer[4] > 0.0f) {
      self.kitTimer[4] -= dtMs;
      const float px = self.x, py = self.y;
      sys.enemiesInCircle(px, py, HURRICANE_RADIUS, [&](Enemy& enemy) {
        if (immovable(enemy) || enemy.knockMs > 0.0f) return;
        float dx = px - enemy.x, dy = py - enemy.y;
        float d = std::sqrt(dx * dx + dy * dy);
        if (d <= 50.0f + enemy.radius) return;
        float step = std::min(HURRICANE_PULL * dt, d - 50.0f - enemy.radius);
        // The pull never drags a pack through a shut door.
        if (const CollisionSystem* solid = sys.collisionSystem()) {
          if (solid->closedDoorOnPath(enemy.x, enemy.y, enemy.x + dx / d * step,
                                      enemy.y + dy / d * step, enemy.radius) < 1.0f) {
            return;
          }
        }
        enemy.x += dx / d * step;
        enemy.y += dy / d * step;
        sys.clampToWorld(enemy.x, enemy.y);
      });
      self.kitTimer[9] -= dtMs;
      if (self.kitTimer[9] <= 0.0f) {
        self.kitTimer[9] = 700.0f;
        sys.fxRing(px, py, HURRICANE_RADIUS, VfxTheme::Wind);
      }
      if (self.kitTimer[4] <= 0.0f) {
        self.kitTimer[4] = 0.0f;
        // It collapses: a cell placed in it erupts now.
        Enemy* carrier = sys.findEnemy(self.kitTarget);
        if (carrier && carrier->stormWaitsOnHurricane) erupt(sys, self);
      }
    }

    // Storm Cell on its own clock.
    if (self.kitTarget != 0) {
      Enemy* carrier = sys.findEnemy(self.kitTarget);
      if (!carrier || carrier->state == EnemyState::Dead) {
        self.kitTarget = 0;
        self.kitTimer[7] = 0.0f;
      } else if (!carrier->stormWaitsOnHurricane || !raging(self)) {
        self.kitTimer[7] -= dtMs;
        if (self.kitTimer[7] <= 0.0f) erupt(sys, self);
      }
    }

    self.resource = static_cast<uint8_t>(
        std::lround(std::clamp(self.kitTimer[0], 0.0f, ZEPHYR_MANA_MAX)));
    self.kitMode = static_cast<uint8_t>(
        (std::clamp(self.kitCounter[0], 0, STATIC_MAX) & ZEPHYR_STATIC_MASK) |
        ((std::clamp(self.kitCounter[1], 0, TAILWIND_MAX)
          << ZEPHYR_TAILWIND_SHIFT) & ZEPHYR_TAILWIND_MASK) |
        (raging(self) ? ZEPHYR_HURRICANE_BIT : 0) |
        (front(self) ? ZEPHYR_FRONT_BIT : 0));
    self.kitX = self.kitTimer[4];
    self.kitY = self.kitTimer[6];
    self.propX = self.kitTimer[5];
  }

  void onRoundStart(Player& self) override {
    self.kitTimer[0] = Arena::Tuning::ZEPHYR_MANA_MAX;
    self.kitCounter[0] = self.kitCounter[1] = self.kitCounter[3] = 0;
    self.kitCounter[4] = 1;
    self.kitCounter[2]++;  // squalls still in flight from before: quiet
    self.kitTarget = 0;
  }
};

// ===========================================================================
// Mina, the Professional (Striker): a C4 ball (docs/design/MINA_KIT.md).
// Kick sends it bouncing head to head and back to her feet, +1 Heat a head;
// pressed as it lands, the Kick is Perfect. She sets it off where it is with
// Detonate (an area), Penalty (one target) or Scatter Shot (five spots).
// Every ball move has a weaker form in the same motion when the ball is not
// at her feet: a mini ball, which never adds Heat.
//
// Kits are shared per character type, so her state lives in `state`, keyed
// by her player id. Replicated each tick (Arena::Tuning::MINA_*): the ball at
// kitX/kitY, the Big One at propX/propY, both Heats in resource, the mark in
// linkId, the ball's state and flags in kitMode.
// ===========================================================================
class MinaKit : public Kit {
 public:
  static constexpr int Q = 1, W = 2, E = 3, ULT = 8, D = 10, F = 11;
  static constexpr int SQ = 5, SW = 6, SE = 7, SR = 12, SD = 13, SF = 14;
  static constexpr int HEAT_MAX = Arena::Tuning::MINA_HEAT_MAX;
  // The ball's flight.
  static constexpr float FLY_SPEED = 950.0f;
  static constexpr float RETURN_SPEED = 1100.0f;
  static constexpr float RECALL_SPEED = 1500.0f;  // Call for It
  static constexpr float ZONE_SPEED = 1.4f;       // In the Zone
  static constexpr float KICK_RANGE = 560.0f;     // to the first head
  static constexpr float PICK_NEAR_CURSOR = 220.0f;
  static constexpr float BOUNCE_REACH = 300.0f;   // head to head
  static constexpr int KICK_HEADS = 3;
  // Kick and Boot Shot.
  static constexpr float KICK_DAMAGE = 12.0f;     // a head
  static constexpr float PERFECT_DAMAGE = 1.5f;
  static constexpr float PERFECT_EARLY_MS = 150.0f;  // before it lands
  static constexpr float PERFECT_LATE_MS = 200.0f;   // after
  static constexpr float BOOT_SPEED = 560.0f;     // the auto's mini ball
  static constexpr float MINI_AUTO_DAMAGE = 10.0f, MINI_AUTO_RADIUS = 40.0f;
  static constexpr float MINI_KICK_DAMAGE = 14.0f, MINI_KICK_RADIUS = 60.0f;
  // Cashing in.
  static constexpr float BLAST_DAMAGE = 20.0f;    // + BLAST_PER_HEAT x Heat
  static constexpr float BLAST_PER_HEAT = 10.0f;
  static constexpr float GOLAZO_REACH = 300.0f;   // allies Empowered at 10
  static constexpr float REFORM_MS = 1200.0f;     // a new ball, cold
  static constexpr float PENALTY_RANGE = 560.0f;
  // Penalty: an execute. Reads the ball's Heat, never spends it.
  static constexpr float PENALTY_DAMAGE = Arena::Tuning::MINA_PENALTY_DAMAGE;
  static constexpr float PENALTY_PER_HEAT =
      Arena::Tuning::MINA_PENALTY_PER_HEAT;
  static constexpr float EXECUTE_BELOW = Arena::Tuning::MINA_EXECUTE_BELOW;
  static constexpr float EXECUTE_MULT = Arena::Tuning::MINA_EXECUTE_MULT;
  // Penalty primes its target: the next blast of hers on it (Detonate or
  // the Big One) within PRIME_MS hits it x2.5 below 40%, else x1.5.
  static constexpr float PRIME_MS = 4000.0f;
  static constexpr float PRIME_MULT = 1.5f;
  // Scatter Shot: reads the ball's Heat, never spends it.
  static constexpr int SCATTER_BALLS = 5, SCATTER_MINIS = 3;
  static constexpr float SCATTER_DAMAGE = 10.0f;  // + SCATTER_PER_HEAT each
  static constexpr float SCATTER_PER_HEAT = 6.0f;
  static constexpr float SCATTER_RADIUS = 60.0f;
  static constexpr float SCATTER_REACH = 450.0f;
  // Stick, Bicycle Kick, Call for It.
  static constexpr float STICK_RANGE = 560.0f;
  static constexpr float MINI_STICKY_DAMAGE = 30.0f, MINI_STICKY_RADIUS = 70.0f;
  static constexpr float MINI_STICKY_MS = 1000.0f;
  static constexpr float BICYCLE_BACK = 160.0f;
  static constexpr float MINE_DAMAGE = 30.0f, MINE_RADIUS = 80.0f;
  static constexpr float MINE_TRIGGER = 50.0f, MINE_MS = 6000.0f;
  static constexpr float RECALL_DAMAGE = 15.0f;   // + 2 x Heat, on the way
  static constexpr float RECALL_HALF_WIDTH = 30.0f;
  // A ball stuck on by Stick: +1 Heat every STICK_HEAT_MS, and its blast
  // +STICK_RAMP a second, up to STICK_RAMP_MAX.
  static constexpr float STICK_HEAT_MS = 1500.0f;
  static constexpr float STICK_RAMP = 0.10f;
  static constexpr float STICK_RAMP_MAX = 0.60f;
  // Energy: Kick costs it, a Perfect Kick gives most of it back.
  static constexpr float ENERGY_MAX = 100.0f;
  static constexpr float ENERGY_REGEN = 12.0f;  // a second
  static constexpr float KICK_COST = 25.0f;
  static constexpr float PERFECT_REFUND = 15.0f;
  // The Big One.
  static constexpr float BIG_MS = 12000.0f;       // then it goes off itself
  static constexpr float BIG_HEAD_DAMAGE = 18.0f;  // a head, off the Big One
  static constexpr float BIG_DAMAGE = 40.0f;      // + BIG_PER_HEAT x its Heat
  static constexpr float BIG_PER_HEAT = 14.0f;
  static constexpr float BIG_HEAD_RADIUS = 40.0f;
  // Mark Your Man, In the Zone, Dive.
  static constexpr float MARK_RANGE = 700.0f;
  static constexpr float MARK_MS = 12000.0f;
  static constexpr float BOUNTY_REACH = 600.0f;
  static constexpr float ZONE_MS = 10000.0f;
  static constexpr float DIVE_MS = 1000.0f;
  static constexpr float STEP_REACH = 180.0f;

  // A ball's trip. Her own ball and the Big One (a second ball with its
  // own Heat) are both one of these.
  struct Ball {
    uint8_t ball = Arena::Tuning::MINA_BALL_FEET;
    int heat = 0;
    float bx = 0.0f, by = 0.0f;  // where it is, when not at her feet
    // A trip out: flying at an enemy (target), or at a spot (px, py) when
    // there was nobody to kick it at.
    uint32_t target = 0;
    float px = 0.0f, py = 0.0f;
    int headsLeft = 0;
    bool heats = true;   // Kick: every head +1 Heat; Boot Shot: none
    bool stick = false;  // Stick: it stays on the first head
    bool recall = false; // Call for It: it hits everything on the way back
    float headDamage = KICK_DAMAGE;
    float speed = FLY_SPEED;
    std::vector<uint32_t> hit;  // heads this trip
    uint32_t stuckOn = 0;
    float sinceHome = 1e9f;  // ms since it came back to her feet
    float goneMs = 0.0f;
    bool isBig = false;  // the Big One
    // Stick: riding builds Heat and ramps the blast (kept until it goes off).
    bool building = false;
    float rideMs = 0.0f;  // toward the next Heat
    float ramp = 0.0f;    // the blast's bonus, 0 to STICK_RAMP_MAX
  };
  // Her own ball is the State itself; the Big One is bigBall while `big`.
  struct State : Ball {
    bool big = false;
    Ball bigBall;
    float bigMs = 0.0f;
    // The rest.
    uint32_t mark = 0;
    float markMs = 0.0f;
    float zoneMs = 0.0f;
    float diveMs = 0.0f;
    uint32_t penaltyTarget = 0;
    float energy = ENERGY_MAX;
    uint32_t primed = 0;  // Penalty's target, until a blast of hers hits it
    float primedMs = 0.0f;
  };
  std::unordered_map<uint32_t, State> state;

  State& of(const Player& self) { return state[self.id]; }
  const State* peek(const Player& self) const {
    auto it = state.find(self.id);
    return it == state.end() ? nullptr : &it->second;
  }

  // The auto's mini ball goes to where the target will be.
  float attackTravelMs(float distance) const override {
    return distance / BOOT_SPEED * 1000.0f;
  }

  // ---- helpers --------------------------------------------------------------
  static bool atFeet(const Ball& b) {
    return b.ball == Arena::Tuning::MINA_BALL_FEET;
  }
  float window(const State& s) const {
    return s.zoneMs > 0.0f ? 2.0f : 1.0f;
  }
  float zoneSpeed(const State& s) const {
    return s.zoneMs > 0.0f ? ZONE_SPEED : 1.0f;
  }
  // A Kick now would be Perfect off this ball: it just landed, or is about
  // to.
  bool perfectNow(const Player& self, const State& s, const Ball& b) const {
    using namespace Arena::Tuning;
    if (b.ball == MINA_BALL_FEET) {
      return b.sinceHome <= PERFECT_LATE_MS * window(s);
    }
    if (b.ball == MINA_BALL_RETURNING) {
      const float speed =
          (b.recall ? RECALL_SPEED : RETURN_SPEED) * zoneSpeed(s);
      const float etaMs = dist(b.bx, b.by, self.x, self.y) / speed * 1000.0f;
      return etaMs <= PERFECT_EARLY_MS * window(s);
    }
    return false;
  }
  bool perfectNow(const Player& self, const State& s) const {
    return perfectNow(self, s, s);
  }
  // Hers to kick: at her feet, or landing this instant.
  bool hasBall(const Player& self, const State& s, const Ball& b) const {
    return atFeet(b) || perfectNow(self, s, b);
  }
  bool hasBall(const Player& self, const State& s) const {
    return hasBall(self, s, s);
  }
  // The Big One is out and hers to kick.
  bool hasBig(const Player& self, const State& s) const {
    return s.big && hasBall(self, s, s.bigBall);
  }
  static void ballPos(const Player& self, const Ball& b, float& x, float& y) {
    if (atFeet(b)) {
      x = self.x;
      y = self.y;
    } else {
      x = b.bx;
      y = b.by;
    }
  }
  // Heat onto a ball. Past 10 it is lost; the ledger counts both.
  void heatUp(AbilitySystem& sys, uint32_t minaId, Ball& b, int amount) {
    const int before = b.heat;
    b.heat = std::min(HEAT_MAX, b.heat + amount);
    const int lost = before + amount - b.heat;
    if (b.isBig) {
      sys.kitNote(minaId, "big.heatFromHeads",
                  static_cast<float>(b.heat - before));
      if (lost > 0)
        sys.kitNote(minaId, "big.heatLostAtCap", static_cast<float>(lost));
      return;
    }
    sys.kitNote(minaId, "heat.gained", static_cast<float>(b.heat - before));
    if (lost > 0)
      sys.kitNote(minaId, "heat.lostAtCap", static_cast<float>(lost));
  }
  // Heat onto the Big One from a blast near it; returns how much.
  int heatBig(AbilitySystem& sys, uint32_t minaId, State& s, float x, float y,
              float radius, int amount) {
    if (!s.big) return 0;
    const Player* mina = sys.findPlayer(minaId);
    if (!mina) return 0;
    float gx, gy;
    ballPos(*mina, s.bigBall, gx, gy);
    if (dist(x, y, gx, gy) > radius + BIG_HEAD_RADIUS) return 0;
    const int before = s.bigBall.heat;
    s.bigBall.heat = std::min(HEAT_MAX, s.bigBall.heat + amount);
    return s.bigBall.heat - before;
  }
  // The ball is spent; a new one forms at her feet, cold.
  // A ball for the sim's timeline: "flying, Heat 6, ramp 40%".
  static std::string ballText(const Ball& b) {
    static const char* where[] = {"feet",  "flying", "returning",
                                  "stuck", "ground", "re-forming"};
    std::string out =
        b.ball <= Arena::Tuning::MINA_BALL_GONE ? where[b.ball] : "?";
    if (b.ball != Arena::Tuning::MINA_BALL_GONE)
      out += ", Heat " + std::to_string(b.heat);
    if (b.ramp > 0.0f)
      out += ", ramp " +
             std::to_string(static_cast<int>(b.ramp * 100.0f + 0.5f)) + "%";
    return out;
  }
  void spend(State& s) {
    s.ball = Arena::Tuning::MINA_BALL_GONE;
    s.goneMs = REFORM_MS;
    s.heat = 0;
    s.ramp = 0.0f;
    s.building = false;
    s.rideMs = 0.0f;
    s.hit.clear();
    s.stuckOn = 0;
    s.recall = false;
  }
  static void home(Ball& b) {
    b.ball = Arena::Tuning::MINA_BALL_FEET;
    b.sinceHome = 0.0f;
    b.recall = false;
    b.hit.clear();
    b.stuckOn = 0;
  }

  static float distToSegment(float px, float py, float x0, float y0, float x1,
                             float y1) {
    const float vx = x1 - x0, vy = y1 - y0;
    const float len2 = vx * vx + vy * vy;
    float u = len2 > 0.0f ? ((px - x0) * vx + (py - y0) * vy) / len2 : 0.0f;
    u = std::clamp(u, 0.0f, 1.0f);
    return dist(px, py, x0 + vx * u, y0 + vy * u);
  }

  // An explosion of hers. Not the Goalie: one near her gives her Fortified.
  // One near the Big One heats it.
  // A Detonate or the Big One (cashIn) on Penalty's target sets off the
  // execute it primed.
  void blast(AbilitySystem& sys, uint32_t minaId, float x, float y,
             float radius, float damage, uint32_t flags, int bigHeat,
             const char* cashIn = nullptr) {
    sys.fxBurst(x, y, radius, VfxTheme::Fire);
    sys.fxRing(x, y, radius + 14.0f, VfxTheme::Fire);
    auto st = state.find(minaId);
    uint32_t primed = 0;
    if (cashIn && st != state.end() && st->second.primedMs > 0.0f)
      primed = st->second.primed;
    bool executed = false;
    // A blast that catches the primed target is an execute on everyone it
    // hits: every enemy in it below 40% takes x2.5 too.
    bool spread = false;
    if (primed != 0) {
      sys.enemiesInCircle(x, y, radius, [&](Enemy& enemy) {
        if (enemy.id == primed) spread = true;
      });
    }
    sys.enemiesInCircle(x, y, radius, [&](Enemy& enemy) {
      float d = damage;
      bool cashing = false;
      float mult = 1.0f;
      if (spread && enemy.id != primed &&
          enemy.health < EXECUTE_BELOW * enemy.maxHealth) {
        mult = EXECUTE_MULT;
        d *= mult;
        cashing = true;
        sys.kitNote(minaId, std::string("boost.") + cashIn + ".spread");
        sys.fxRing(enemy.x, enemy.y, enemy.radius + 20.0f, VfxTheme::Fire);
      } else if (primed != 0 && enemy.id == primed) {
        const bool low = enemy.health < EXECUTE_BELOW * enemy.maxHealth;
        mult = low ? EXECUTE_MULT : PRIME_MULT;
        d *= mult;
        executed = cashing = true;
        // How often the boost lands, in which form, and what it added.
        sys.kitNote(minaId, std::string("boost.") + cashIn +
                                (low ? ".execute" : ".primed"));
        sys.fxRing(enemy.x, enemy.y, enemy.radius + 30.0f, VfxTheme::Fire);
      }
      const uint32_t eid = enemy.id;
      const float applied =
          sys.damageEnemy(minaId, enemy, d, flags | DamageFlag::Explosion);
      if (cashing) {
        sys.kitNote(minaId, std::string("boost.") + cashIn + ".extra",
                    applied * (1.0f - 1.0f / mult));
        Enemy* after = sys.findEnemy(eid);
        if (!after || after->state == EnemyState::Dead || after->health <= 0.0f)
          sys.kitNote(minaId, eid == primed ? "penalty.primeKill"
                                            : "penalty.spreadKill");
      }
    });
    if (executed) {
      sys.kitNote(minaId, "penalty.primeCashed");
      st->second.primed = 0;
      st->second.primedMs = 0.0f;
    }
    if (Player* mina = sys.findPlayer(minaId)) {
      if (mina->isAlive() && dist(mina->x, mina->y, x, y) <= radius + 110.0f) {
        sys.applyToPlayer(*mina, EffectType::Fortified, 1, minaId);
      }
    }
    auto it = state.find(minaId);
    if (it != state.end() && bigHeat > 0) {
      const int added = heatBig(sys, minaId, it->second, x, y, radius, bigHeat);
      if (added > 0) {
        sys.kitNote(minaId, "big.heatFromBlasts", static_cast<float>(added));
      }
    }
  }
  void golazo(AbilitySystem& sys, uint32_t minaId, float x, float y,
              float radius) {
    sys.fxRing(x, y, radius + 60.0f, VfxTheme::Fire);
    sys.fxBurst(x, y, radius * 0.6f, VfxTheme::Fire);
    sys.playersInCircle(x, y, GOLAZO_REACH, [&](Player& p) {
      if (p.isAlive() && p.characterId != 0 && !p.trainingDummy) {
        sys.applyToPlayer(p, EffectType::Empowered, 1, minaId);
      }
    });
  }
  // Detonate: the ball goes off where it is, as big as its Heat.
  void detonate(AbilitySystem& sys, uint32_t minaId, float x, float y, int heat,
                float ramp) {
    using namespace Arena::Tuning;
    const float radius = MINA_BLAST_RADIUS + MINA_BLAST_RADIUS_PER_HEAT * heat;
    blast(sys, minaId, x, y, radius,
          (BLAST_DAMAGE + BLAST_PER_HEAT * heat) * (1.0f + ramp),
          DamageFlag::None, 2, "detonate");
    if (heat >= HEAT_MAX) golazo(sys, minaId, x, y, radius);
  }
  // R again, or its time is up: the Big One goes off wherever it is.
  void detonateBig(AbilitySystem& sys, uint32_t minaId, State& s,
                   bool timedOut) {
    using namespace Arena::Tuning;
    if (!s.big) return;
    const Player* mina = sys.findPlayer(minaId);
    if (!mina) return;
    AbilitySystem::CreditSlot credit(sys, minaId, ULT);  // the Big One
    const int heat = s.bigBall.heat;
    const float ramp = s.bigBall.ramp;
    sys.kitNote(minaId, timedOut ? "big.offByItself" : "big.offPressed");
    sys.kitNote(minaId, "big.heatAtOff", static_cast<float>(heat));
    if (heat >= HEAT_MAX) sys.kitNote(minaId, "big.golazo");
    float gx, gy;
    ballPos(*mina, s.bigBall, gx, gy);
    s.big = false;
    s.bigBall = Ball{};
    const float radius = MINA_BIG_RADIUS + MINA_BIG_RADIUS_PER_HEAT * heat;
    sys.fxBurst(gx, gy, radius * 0.7f, VfxTheme::Fire);
    blast(sys, minaId, gx, gy, radius,
          (BIG_DAMAGE + BIG_PER_HEAT * heat) * (1.0f + ramp), DamageFlag::None,
          0, "big");
    if (heat >= HEAT_MAX) golazo(sys, minaId, gx, gy, radius);
  }

  // A mini ball: it explodes in a small area on the first enemy it touches
  // (or where it runs out). Never any Heat.
  void miniBall(AbilitySystem& sys, const Player& self, float dirX, float dirY,
                float speed, float reach, float damage, float radius,
                uint32_t flags) {
    AbilitySystem::Projectile ball;
    ball.ownerId = self.id;
    ball.x = self.x + dirX * 16.0f;
    ball.y = self.y + dirY * 16.0f;
    ball.vx = dirX * speed;
    ball.vy = dirY * speed;
    ball.radius = 10.0f;
    ball.lifeMs = reach / speed * 1000.0f;
    ball.theme = VfxTheme::Fire;
    ball.sprite = 3;
    const uint32_t selfId = self.id;
    AbilitySystem* sp = &sys;
    ball.onEnd = [this, sp, selfId, damage, radius,
                  flags](AbilitySystem::Projectile& p) {
      blast(*sp, selfId, p.x, p.y, radius, damage, flags, 1);
    };
    sys.spawnProjectile(ball);
  }

  // The enemy nearest the cursor, near enough to it and to her.
  Enemy* pickNearCursor(AbilitySystem& sys, const Player& self, float x,
                        float y, float range, float nearCursor) {
    Enemy* best = nullptr;
    float bestD = nearCursor;
    sys.enemiesInCircle(self.x, self.y, range, [&](Enemy& e) {
      const float d = dist(x, y, e.x, e.y) - e.radius;
      if (d < bestD) {
        bestD = d;
        best = &e;
      }
    });
    return best;
  }

  // ---- the trip out -------------------------------------------------------
  // Send a ball from (x, y): at the enemy nearest the cursor, else at the
  // cursor.
  void launch(AbilitySystem& sys, Player& self, State& s, Ball& b, float x,
              float y, float aimX, float aimY, int heads, bool heats,
              float damage) {
    using namespace Arena::Tuning;
    b.ball = MINA_BALL_FLYING;
    b.bx = x;
    b.by = y;
    b.hit.clear();
    b.stuckOn = 0;
    b.recall = false;
    b.headsLeft = heads;
    b.heats = heats;
    b.stick = false;
    b.headDamage = damage;
    b.speed = FLY_SPEED * zoneSpeed(s);
    b.target = 0;
    Enemy* e =
        pickNearCursor(sys, self, aimX, aimY, KICK_RANGE, PICK_NEAR_CURSOR);
    if (e) {
      b.target = e->id;
    } else {
      float dx = aimX - self.x, dy = aimY - self.y;
      float d = std::sqrt(dx * dx + dy * dy);
      if (d < 1.0f) {
        dx = 1.0f;
        dy = 0.0f;
        d = 1.0f;
      }
      const float go = std::min(d, KICK_RANGE);
      b.px = self.x + dx / d * go;
      b.py = self.y + dy / d * go;
      sys.clampToWorld(b.px, b.py);
    }
  }

  // The next head: her mark first, then the nearest one it has not hit.
  void nextHead(AbilitySystem& sys, const State& s, Ball& b) {
    b.target = 0;
    auto fresh = [&](uint32_t id) {
      return std::find(b.hit.begin(), b.hit.end(), id) == b.hit.end();
    };
    if (s.mark && fresh(s.mark)) {
      Enemy* m = sys.findEnemy(s.mark);
      if (m && m->state != EnemyState::Dead &&
          dist(b.bx, b.by, m->x, m->y) <= BOUNCE_REACH + m->radius) {
        b.target = m->id;
        return;
      }
    }
    float bestD = BOUNCE_REACH;
    sys.enemiesInCircle(b.bx, b.by, BOUNCE_REACH + 40.0f, [&](Enemy& e) {
      if (!fresh(e.id)) return;
      const float d = dist(b.bx, b.by, e.x, e.y) - e.radius;
      if (d < bestD) {
        bestD = d;
        b.target = e.id;
      }
    });
  }

  void headHit(AbilitySystem& sys, Player& self, State& s, Ball& b) {
    using namespace Arena::Tuning;
    if (Enemy* e = sys.findEnemy(b.target)) {
      b.hit.push_back(e->id);
      if (b.isBig) sys.kitNote(self.id, "big.heads");
      if (b.heats) heatUp(sys, self.id, b, 1);
      sys.fxBurst(e->x, e->y, b.isBig ? 40.0f : (b.heats ? 30.0f : 20.0f),
                  VfxTheme::Fire);
      sys.damageEnemy(self.id, *e, b.headDamage, DamageFlag::None);
      if (b.stick) {
        b.ball = MINA_BALL_STUCK;
        b.stuckOn = e->id;
        b.building = true;  // Stick: it builds while it rides
        b.rideMs = 0.0f;
        return;
      }
    }
    b.headsLeft--;
    if (b.headsLeft > 0) {
      nextHead(sys, s, b);
      if (b.target != 0) return;
    }
    b.ball = MINA_BALL_RETURNING;
  }

  void fly(AbilitySystem& sys, Player& self, State& s, Ball& b, float dtMs) {
    using namespace Arena::Tuning;
    float tx = b.px, ty = b.py, reach = 12.0f;
    if (b.target != 0) {
      Enemy* e = sys.findEnemy(b.target);
      if (!e || e->state == EnemyState::Dead) {
        // Its head is gone: on to the next, or home.
        nextHead(sys, s, b);
        if (b.target == 0) b.ball = MINA_BALL_RETURNING;
        return;
      }
      tx = e->x;
      ty = e->y;
      reach = e->radius + 8.0f;
    }
    const float step = b.speed * dtMs / 1000.0f;
    const float d = dist(b.bx, b.by, tx, ty);
    if (d <= step + reach) {
      b.bx = tx;
      b.by = ty;
      if (b.target == 0) {
        b.ball = MINA_BALL_RETURNING;  // a kick at nobody: back it comes
        return;
      }
      headHit(sys, self, s, b);
      return;
    }
    b.bx += (tx - b.bx) / d * step;
    b.by += (ty - b.by) / d * step;
  }

  void comeBack(AbilitySystem& sys, Player& self, State& s, Ball& b,
                float dtMs) {
    const float speed = (b.recall ? RECALL_SPEED : RETURN_SPEED) * zoneSpeed(s);
    const float step = speed * dtMs / 1000.0f;
    const float d = dist(b.bx, b.by, self.x, self.y);
    float nx = self.x, ny = self.y;
    const bool arrived = d <= step + 20.0f;
    if (!arrived) {
      nx = b.bx + (self.x - b.bx) / d * step;
      ny = b.by + (self.y - b.by) / d * step;
    }
    if (b.recall) {
      // Call for It: everything on the way back is hit, once.
      std::vector<uint32_t> fresh;
      sys.enemiesInLine(b.bx, b.by, nx, ny, RECALL_HALF_WIDTH, [&](Enemy& e) {
        if (std::find(b.hit.begin(), b.hit.end(), e.id) == b.hit.end()) {
          fresh.push_back(e.id);
        }
      });
      for (uint32_t id : fresh) {
        b.hit.push_back(id);
        if (Enemy* e = sys.findEnemy(id)) {
          sys.fxBurst(e->x, e->y, 24.0f, VfxTheme::Fire);
          sys.damageEnemy(self.id, *e, RECALL_DAMAGE + 2.0f * b.heat,
                          DamageFlag::None);
          heatUp(sys, self.id, b, 1);  // Call for It builds: +1 a head
          sys.kitNote(self.id, "recall.heads");
        }
      }
    }
    b.bx = nx;
    b.by = ny;
    if (arrived) home(b);
  }

  static bool away(const Ball& b) {
    using namespace Arena::Tuning;
    return b.ball == MINA_BALL_FLYING || b.ball == MINA_BALL_STUCK ||
           b.ball == MINA_BALL_GROUND;
  }
  // A ball riding an enemy: it follows it; Stick's builds Heat and ramps.
  void ride(AbilitySystem& sys, Ball& b, uint32_t minaId, float dtMs) {
    using namespace Arena::Tuning;
    Enemy* e = sys.findEnemy(b.stuckOn);
    if (!e || e->state == EnemyState::Dead) {
      b.ball = MINA_BALL_GROUND;  // its rider fell: it drops there
      b.stuckOn = 0;
      b.building = false;
      return;
    }
    b.bx = e->x;
    b.by = e->y;
    if (!b.building) return;
    b.ramp = std::min(STICK_RAMP_MAX, b.ramp + STICK_RAMP * dtMs / 1000.0f);
    b.rideMs += dtMs;
    if (b.rideMs >= STICK_HEAT_MS) {
      b.rideMs -= STICK_HEAT_MS;
      heatUp(sys, minaId, b, 1);
      sys.kitNote(minaId, b.isBig ? "stick.bigHeat" : "stick.heat");
    }
  }

  // ---- gates --------------------------------------------------------------
  Enemy* penaltyPick(AbilitySystem& sys, const Player& self, float x, float y) {
    const State& s = of(self);
    if (s.mark) {
      Enemy* m = sys.findEnemy(s.mark);
      if (m && m->state != EnemyState::Dead &&
          dist(self.x, self.y, m->x, m->y) <= PENALTY_RANGE &&
          dist(x, y, m->x, m->y) <= PICK_NEAR_CURSOR + m->radius) {
        return m;
      }
    }
    Enemy* best = nullptr;
    float bestD = 1e9f;
    sys.enemiesInCircle(self.x, self.y, PENALTY_RANGE, [&](Enemy& e) {
      const float d = dist(x, y, e.x, e.y);
      if (d < bestD) {
        bestD = d;
        best = &e;
      }
    });
    return best;
  }

  bool canCast(AbilitySystem& sys, const Player& self, int slot) override {
    using namespace Arena::Tuning;
    State& s = of(self);
    switch (slot) {
      case Q:  // Kick costs energy
        return s.energy >= KICK_COST;
      case E:  // Detonate: there has to be a ball
        return s.ball != MINA_BALL_GONE;
      case SF:  // Call for It: a ball away from her
        return away(s) || (s.big && away(s.bigBall));
      case W:
        return pickNearCursor(sys, self, self.aimX, self.aimY, STICK_RANGE,
                              PICK_NEAR_CURSOR) != nullptr;
      case F:
        return pickNearCursor(sys, self, self.aimX, self.aimY, MARK_RANGE,
                              PICK_NEAR_CURSOR) != nullptr;
      case SQ:
        return penaltyPick(sys, self, self.aimX, self.aimY) != nullptr;
      default:
        return true;
    }
  }

  // R again: the Big One goes off.
  bool canRecast(const Player& self, int slot) const override {
    const State* s = peek(self);
    return slot == ULT && s && s->big;
  }

  void onCastStart(AbilitySystem& sys, Player& self, int slot) override {
    if (slot != SQ) return;
    Enemy* e = penaltyPick(sys, self, self.aimX, self.aimY);
    of(self).penaltyTarget = e ? e->id : 0;
  }

  // ---- the moves ----------------------------------------------------------
  void cast(AbilityContext& ctx, int slot) override {
    using namespace Arena::Tuning;
    AbilitySystem& sys = ctx.sys;
    Player& self = ctx.self;
    State& s = of(self);
    const uint32_t selfId = self.id;
    AbilitySystem* sp = &sys;
    // Which form she threw: 1 with the ball, 0 the mini form (the client
    // plays the same move either way; the event tells who saw what).
    self.castVariant = 0;
    // For the sim's timeline: what this press did (`what`) and the balls
    // as they were before it.
    std::string what;
    std::string before = "ball " + ballText(s);
    if (s.big) before += " · Big One " + ballText(s.bigBall);
    before += " · energy " + std::to_string(static_cast<int>(s.energy));
    struct Note {
      AbilitySystem& sys;
      uint32_t id;
      int slot;
      std::string& what;
      std::string& before;
      ~Note() {
        if (slot != 0)
          sys.pressNote(id, slot,
                        what.empty() ? before : what + " | " + before);
      }
    } note{sys, selfId, slot, what, before};

    switch (slot) {
      case 0: {
        // Boot Shot: always a mini ball. Her ball is left for her buttons
        // (Kick, Detonate, Penalty, Stick, Scatter Shot).
        sys.kitNote(selfId, "boot.mini");
        miniBall(sys, self, ctx.dirX, ctx.dirY, BOOT_SPEED, 480.0f,
                 MINI_AUTO_DAMAGE, MINI_AUTO_RADIUS, DamageFlag::Basic);
        break;
      }
      case Q: {
        // Kick: the ball bounces head to head, +1 Heat a head, and comes
        // back. Perfect (pressed as it lands): faster, one more head, +1
        // Heat, harder. The Big One goes first when it is hers to kick: it
        // hits harder and builds its own Heat. Without a ball, a mini ball.
        s.energy -= KICK_COST;
        const bool big = hasBig(self, s);
        if (big || hasBall(self, s)) {
          Ball& b = big ? s.bigBall : static_cast<Ball&>(s);
          const bool perfect = perfectNow(self, s, b);
          float x, y;
          ballPos(self, b, x, y);
          int heads = KICK_HEADS + (perfect ? 1 : 0) + (s.zoneMs > 0 ? 1 : 0);
          const float head = big ? BIG_HEAD_DAMAGE : KICK_DAMAGE;
          launch(sys, self, s, b, x, y, ctx.aimX, ctx.aimY, heads, true,
                 head * (perfect ? PERFECT_DAMAGE : 1.0f));
          self.castVariant = 1;
          const char* kind = perfect ? "perfect" : "ball";
          sys.kitNote(selfId, std::string(big ? "bigKick." : "kick.") + kind);
          what = std::string(big ? "the Big One" : "her ball") +
                 (perfect ? ", Perfect" : "") + ", " + std::to_string(heads) +
                 " heads";
          if (s.big && !big)
            sys.kitNote(selfId, std::string("bigUp.kick.") + kind);
          if (perfect) {
            self.castVariant = 2;
            s.energy = std::min(ENERGY_MAX, s.energy + PERFECT_REFUND);
            heatUp(sys, selfId, b, 1);
            b.speed *= 1.25f;
            sys.fxRing(self.x, self.y, 46.0f, VfxTheme::Fire);
          }
        } else {
          sys.kitNote(selfId, "kick.mini");
          what = "mini ball (no ball at her feet)";
          if (s.big) sys.kitNote(selfId, "bigUp.kick.mini");
          miniBall(sys, self, ctx.dirX, ctx.dirY, FLY_SPEED, KICK_RANGE,
                   MINI_KICK_DAMAGE, MINI_KICK_RADIUS, DamageFlag::None);
        }
        break;
      }
      case W: {
        // Stick: a ball flies to one enemy and rides it, building Heat
        // (slower than Kicks) and ramping its blast. The Big One first when
        // it is hers to kick. Without a ball, a mini sticky bomb.
        Enemy* e = pickNearCursor(sys, self, ctx.aimX, ctx.aimY, STICK_RANGE,
                                  PICK_NEAR_CURSOR);
        if (!e) break;
        const bool big = hasBig(self, s);
        const bool with = big || hasBall(self, s);
        sys.kitNote(selfId,
                    big ? "stick.big" : (with ? "stick.ball" : "stick.mini"));
        what = big ? "the Big One"
                   : (with ? "her ball"
                           : "mini sticky bomb (no ball at her feet)");
        if (with) {
          Ball& b = big ? s.bigBall : static_cast<Ball&>(s);
          float x, y;
          ballPos(self, b, x, y);
          launch(sys, self, s, b, x, y, e->x, e->y, 1, false, KICK_DAMAGE);
          b.target = e->id;
          b.stick = true;
          self.castVariant = 1;
        } else {
          const uint32_t eid = e->id;
          sys.fxDashTrail(self.x, self.y, e->x, e->y, VfxTheme::Fire);
          sys.fxTelegraphCircle(e->x, e->y, MINI_STICKY_RADIUS, MINI_STICKY_MS,
                                VfxTheme::Fire);
          const float lastX = e->x, lastY = e->y;
          sys.schedule(MINI_STICKY_MS, [this, sp, selfId, eid, lastX,
                                         lastY]() {
            Enemy* on = sp->findEnemy(eid);
            const bool alive = on && on->state != EnemyState::Dead;
            blast(*sp, selfId, alive ? on->x : lastX, alive ? on->y : lastY,
                  MINI_STICKY_RADIUS, MINI_STICKY_DAMAGE, DamageFlag::None, 1);
          });
        }
        break;
      }
      case E: {
        // Detonate: the ball goes off where it is. A new one forms, cold.
        float x, y;
        ballPos(self, s, x, y);
        sys.kitNote(selfId, "detonate.count");
        what = "her ball (" + ballText(s) + ")" +
               (s.primed != 0 && s.primedMs > 0.0f ? ", a target primed" : "");
        sys.kitNote(selfId, "detonate.heat", static_cast<float>(s.heat));
        if (s.heat >= HEAT_MAX) sys.kitNote(selfId, "detonate.golazo");
        if (atFeet(s)) sys.kitNote(selfId, "detonate.atFeet");
        if (s.ramp > 0.0f) sys.kitNote(selfId, "detonate.ramp", s.ramp);
        detonate(sys, selfId, x, y, s.heat, s.ramp);
        spend(s);
        break;
      }
      case ULT: {
        if (s.big) {
          what =
              "set off the Big One (" + ballText(s.bigBall) + ")" +
              (s.primed != 0 && s.primedMs > 0.0f ? ", a target primed" : "");
          detonateBig(sys, selfId, s, false);  // R again
          break;
        }
        // The Big One drops at her feet: a second ball with its own Heat.
        // Kick sends it like her ball; R again sets it off wherever it is.
        sys.kitNote(selfId, "big.placed");
        what = "dropped the Big One";
        s.big = true;
        s.bigBall = Ball{};
        s.bigBall.isBig = true;
        s.bigBall.sinceHome = 1e9f;  // no Perfect off the drop
        s.bigMs = BIG_MS;
        sys.fxRing(self.x, self.y, BIG_HEAD_RADIUS + 20.0f, VfxTheme::Fire);
        break;
      }
      case D: {
        // Step-over: a quick dash. Running over the ball takes it, and a
        // ball taken this way can be Kicked Perfect.
        float x, y;
        aimPoint(ctx, STEP_REACH, x, y);
        auto pickUp = [&](Ball& b) {
          if ((b.ball == MINA_BALL_GROUND || b.ball == MINA_BALL_RETURNING) &&
              distToSegment(b.bx, b.by, self.x, self.y, x, y) <= 70.0f) {
            sys.kitNote(selfId, "stepover.pickup");
            home(b);
          }
        };
        pickUp(s);
        if (s.big) pickUp(s.bigBall);
        sys.fxDashTrail(self.x, self.y, x, y, VfxTheme::Fire);
        sys.dashPlayer(self, ctx.dirX, ctx.dirY, dist(self.x, self.y, x, y),
                       150.0f, false);
        break;
      }
      case F: {
        // Mark Your Man: a bounty. Her ball goes to the mark first; when it
        // dies, the crew is paid.
        Enemy* e = pickNearCursor(sys, self, ctx.aimX, ctx.aimY, MARK_RANGE,
                                  PICK_NEAR_CURSOR);
        if (!e) break;
        s.mark = e->id;
        s.markMs = MARK_MS;
        sys.fxRing(e->x, e->y, e->radius + 24.0f, VfxTheme::Fire);
        break;
      }
      case SQ: {
        // Penalty: an execute. The ball's Heat into one enemy (x2.5 below
        // 40% health), and none of it spent. With the ball at her feet it
        // goes in and stays on the target, ready to Detonate; the target
        // is primed: her next blast on it is an execute too.
        Enemy* e = sys.findEnemy(s.penaltyTarget);
        if (!e || e->state == EnemyState::Dead ||
            dist(self.x, self.y, e->x, e->y) > PENALTY_RANGE + 80.0f) {
          e = penaltyPick(sys, self, ctx.aimX, ctx.aimY);
        }
        s.penaltyTarget = 0;
        if (!e) break;
        const int heat = s.ball != MINA_BALL_GONE ? s.heat : 0;
        float damage = PENALTY_DAMAGE + PENALTY_PER_HEAT * heat;
        const bool exec = e->health < EXECUTE_BELOW * e->maxHealth;
        if (exec) damage *= EXECUTE_MULT;
        sys.kitNote(selfId, exec ? "penalty.execute" : "penalty.plain");
        what = std::string(exec ? "execute" : "not an execute") +
               " (target at " +
               std::to_string(
                   static_cast<int>(100.0f * e->health / e->maxHealth)) +
               "%), Heat " + std::to_string(heat) +
               (hasBall(self, s) ? ", ball goes in" : ", ball away") +
               (e->id == s.mark ? ", on her mark" : "");
        sys.kitNote(selfId, "penalty.heat", static_cast<float>(heat));
        if (e->id == s.mark) sys.kitNote(selfId, "penalty.onMark");
        if (hasBall(self, s)) {
          s.ball = MINA_BALL_STUCK;  // in, and it stays on the target
          s.stuckOn = e->id;
          s.bx = e->x;
          s.by = e->y;
          s.hit.clear();
          s.recall = false;
          s.building = false;
          self.castVariant = 1;
        }
        s.primed = e->id;
        s.primedMs = PRIME_MS;
        sys.fxBeam(self.x, self.y, e->x, e->y, 14.0f, 200.0f, VfxTheme::Fire);
        sys.fxBurst(e->x, e->y, exec ? 70.0f : 40.0f, VfxTheme::Fire);
        const uint32_t eid = e->id;
        const float hpBefore = e->health;
        const float applied =
            sys.damageEnemy(selfId, *e, damage, DamageFlag::None);
        // Penalty's base damage past the target's last health (amps and
        // crits aside): what a better-timed Penalty would not waste.
        sys.kitNote(selfId, "penalty.damage", damage);
        if (damage > hpBefore)
          sys.kitNote(selfId, "penalty.overkill", damage - hpBefore);
        if (exec) {
          sys.kitNote(selfId, "boost.penalty.execute");
          sys.kitNote(selfId, "boost.penalty.extra",
                      applied * (1.0f - 1.0f / EXECUTE_MULT));
        }
        Enemy* after = sys.findEnemy(eid);
        if (!after || after->state == EnemyState::Dead || after->health <= 0.0f)
          sys.kitNote(selfId,
                      exec ? "penalty.executeKill" : "penalty.plainKill");
        break;
      }
      case SW: {
        // Bicycle Kick: she flips back. With the ball, it stays where she
        // stood, armed, its Heat kept; without, a mini mine that pops when
        // an enemy steps on it.
        const float x = self.x, y = self.y;
        sys.kitNote(selfId, hasBall(self, s) ? "bicycle.ball" : "bicycle.mini");
        what = hasBall(self, s) ? "her ball left armed"
                                : "mini mine (no ball at her feet)";
        if (hasBall(self, s)) {
          s.ball = MINA_BALL_GROUND;
          s.bx = x;
          s.by = y;
          s.hit.clear();
          s.recall = false;
          self.castVariant = 1;
          sys.fxRing(x, y, 30.0f, VfxTheme::Fire);
        } else {
          AbilitySystem::Zone mine;
          mine.ownerId = selfId;
          mine.x = x;
          mine.y = y;
          mine.radius = MINE_TRIGGER;
          mine.lifeMs = MINE_MS;
          mine.tickMs = 100.0f;
          mine.theme = VfxTheme::Fire;
          mine.variant = 1;
          auto fired = std::make_shared<bool>(false);
          mine.onEnemyTick = [this, sp, selfId, fired](AbilitySystem::Zone& z,
                                                       Enemy&) {
            if (*fired) return;
            *fired = true;
            blast(*sp, selfId, z.x, z.y, MINE_RADIUS, MINE_DAMAGE,
                  DamageFlag::None, 1);
            z.lifeMs = 0.0f;
          };
          sys.spawnZone(mine);
        }
        sys.dashPlayer(self, -ctx.dirX, -ctx.dirY, BICYCLE_BACK, 260.0f,
                       true);
        break;
      }
      case SE: {
        // Scatter Shot: five balls off hers, each scaled by its Heat, each
        // going off on the first enemy it meets. Its Heat is not spent.
        // With no ball (a new one forming), three minis.
        const bool with = s.ball != MINA_BALL_GONE;
        sys.kitNote(selfId, with ? "scatter.ball" : "scatter.mini");
        what = with ? "five balls, Heat " + std::to_string(s.heat)
                    : "three minis (ball re-forming)";
        if (with)
          sys.kitNote(selfId, "scatter.heat", static_cast<float>(s.heat));
        const int n = with ? SCATTER_BALLS : SCATTER_MINIS;
        const float damage = with ? SCATTER_DAMAGE + SCATTER_PER_HEAT * s.heat
                                  : MINI_KICK_DAMAGE;
        const float radius = with ? SCATTER_RADIUS : 45.0f;
        const float base = std::atan2(ctx.dirY, ctx.dirX);
        const float spread = 0.9f;  // the fan, radians
        for (int i = 0; i < n; i++) {
          const float a = base + spread * (static_cast<float>(i) /
                                               static_cast<float>(n - 1) -
                                           0.5f);
          miniBall(sys, self, std::cos(a), std::sin(a), FLY_SPEED,
                   SCATTER_REACH, damage, radius, DamageFlag::None);
        }
        if (with) self.castVariant = 1;
        break;
      }
      case SR: {
        // In the Zone: a faster ball, one more head a Kick, a wider window.
        s.zoneMs = ZONE_MS;
        sys.fxBurst(self.x, self.y, 90.0f, VfxTheme::Fire);
        sys.fxRing(self.x, self.y, 140.0f, VfxTheme::Fire);
        break;
      }
      case SD: {
        // Dive: she goes down. For a second nothing hurts her, and the pack
        // forgets her.
        s.diveMs = DIVE_MS;
        self.actionLockMs = std::max(self.actionLockMs, DIVE_MS * 0.8f);
        sys.dashPlayer(self, ctx.dirX, ctx.dirY, 50.0f, 200.0f, false);
        for (auto& [eid, e] : sys.enemySystem().getEnemies()) {
          for (Enemy::ThreatEntry& t : e.threatTable) {
            if (t.playerId == selfId) t.threat = 0.0f;
          }
          if (e.targetPlayerId == selfId) e.targetPlayerId = 0;
        }
        break;
      }
      case SF: {
        // Call for It: every ball of hers that is away comes straight back,
        // hitting everything on the way (+1 Heat a head), its Heat and
        // ramp kept. It lands with the Perfect window, like any return.
        sys.kitNote(selfId, "recall.count");
        auto call = [&](Ball& b) {
          if (!away(b)) return;
          b.ball = MINA_BALL_RETURNING;
          b.recall = true;
          b.stuckOn = 0;
          b.building = false;
          b.hit.clear();
          sys.fxDashTrail(b.bx, b.by, self.x, self.y, VfxTheme::Fire);
        };
        what = std::string(away(s) ? "her ball" : "") +
               (s.big && away(s.bigBall)
                    ? (away(s) ? " and the Big One" : "the Big One")
                    : "");
        if (what.empty()) what = "nothing away to call";
        call(s);
        if (s.big) call(s.bigBall);
        break;
      }
      default:
        break;
    }
  }

  // The bounty is paid: the crew close by Empowered, her ball +2 Heat.
  void onEnemyDiedAnywhere(AbilitySystem& sys, Player& self,
                           const Enemy& enemy) override {
    State& s = of(self);
    if (s.mark == 0 || enemy.id != s.mark) return;
    s.mark = 0;
    s.markMs = 0.0f;
    const uint32_t selfId = self.id;
    sys.fxRing(enemy.x, enemy.y, 80.0f, VfxTheme::Fire);
    sys.playersInCircle(enemy.x, enemy.y, BOUNTY_REACH, [&](Player& p) {
      if (p.isAlive() && p.characterId != 0 && !p.trainingDummy) {
        sys.applyToPlayer(p, EffectType::Empowered, 1, selfId);
      }
    });
    sys.kitNote(selfId, "mark.paid");
    if (s.ball != Arena::Tuning::MINA_BALL_GONE) heatUp(sys, selfId, s, 2);
  }

  float onTakeDamage(AbilitySystem& sys, Player& self, float damage,
                     uint32_t) override {
    if (of(self).diveMs <= 0.0f) return damage;
    sys.noteGuardSlot(SD);  // Dive, for the ledger
    return 0.0f;
  }

  // ---- upkeep -------------------------------------------------------------
  void tick(AbilitySystem& sys, Player& self, float dtMs) override {
    using namespace Arena::Tuning;
    State& s = of(self);
    s.zoneMs = std::max(0.0f, s.zoneMs - dtMs);
    s.energy = std::min(ENERGY_MAX, s.energy + ENERGY_REGEN * dtMs / 1000.0f);
    if (s.primedMs > 0.0f) {
      s.primedMs -= dtMs;
      if (s.primedMs <= 0.0f) s.primed = 0;
    }
    s.diveMs = std::max(0.0f, s.diveMs - dtMs);
    if (s.mark) {
      s.markMs -= dtMs;
      Enemy* m = sys.findEnemy(s.mark);
      if (s.markMs <= 0.0f || !m) s.mark = 0;
    }

    {
      // Where the ball spends its time, in seconds.
      static const char* where[] = {"ball.feet",  "ball.out",    "ball.back",
                                    "ball.stuck", "ball.ground", "ball.gone"};
      if (s.ball <= MINA_BALL_GONE)
        sys.kitNote(self.id, where[s.ball], dtMs / 1000.0f);
      if (s.big) sys.kitNote(self.id, "big.upSeconds", dtMs / 1000.0f);
    }
    switch (s.ball) {
      case MINA_BALL_FEET:
        s.sinceHome += dtMs;
        break;
      case MINA_BALL_FLYING: {
        // The ball's flight and return are the Kick's, for the ledger.
        AbilitySystem::CreditSlot credit(sys, self.id, Q);
        fly(sys, self, s, s, dtMs);
        break;
      }
      case MINA_BALL_RETURNING: {
        // Called back, its hits on the way are Call for It's.
        AbilitySystem::CreditSlot credit(sys, self.id, s.recall ? SF : Q);
        comeBack(sys, self, s, s, dtMs);
        break;
      }
      case MINA_BALL_STUCK:
        ride(sys, s, self.id, dtMs);
        break;
      case MINA_BALL_GONE:
        s.goneMs -= dtMs;
        if (s.goneMs <= 0.0f) {
          s.ball = MINA_BALL_FEET;
          s.sinceHome = 1e9f;  // a new ball: no Perfect from it
          s.heat = 0;
        }
        break;
      default:
        break;
    }

    if (s.big) {
      // The Big One: kicked like her ball, all of it credited to R.
      Ball& g = s.bigBall;
      AbilitySystem::CreditSlot credit(sys, self.id, ULT);
      if (g.ball == MINA_BALL_FEET) {
        g.sinceHome += dtMs;
      } else if (g.ball == MINA_BALL_FLYING) {
        fly(sys, self, s, g, dtMs);
      } else if (g.ball == MINA_BALL_RETURNING) {
        comeBack(sys, self, s, g, dtMs);
      } else if (g.ball == MINA_BALL_STUCK) {
        ride(sys, g, self.id, dtMs);
      }  // on the ground it waits for Call for It or a Step-over
      s.bigMs -= dtMs;
      if (s.bigMs <= 0.0f) detonateBig(sys, self.id, s, true);
    }

    float bx, by;
    ballPos(self, s, bx, by);
    self.kitX = bx;
    self.kitY = by;
    float gx = 0.0f, gy = 0.0f;
    if (s.big) ballPos(self, s.bigBall, gx, gy);
    self.propX = gx;
    self.propY = gy;
    self.resource = static_cast<uint8_t>(
        (s.heat & 0x0F) | ((s.big ? s.bigBall.heat & 0x0F : 0) << 4));
    self.linkId = s.mark;
    self.kitMeter = static_cast<uint8_t>(std::clamp(s.energy, 0.0f, 100.0f));
    // For the crew pilot (server side): the primed target, its window, and
    // each ball's ramp.
    self.kitTarget = s.primed;
    self.kitTimer[0] = s.primedMs;
    self.kitTimer[1] = s.ramp;
    self.kitTimer[2] = s.big ? s.bigBall.ramp : 0.0f;
    self.kitMode = static_cast<uint8_t>(
        (s.ball & MINA_BALL_MASK) |
        (perfectNow(self, s) ? MINA_PERFECT_BIT : 0) |
        (s.big ? MINA_BIG_BIT : 0) | (s.zoneMs > 0.0f ? MINA_ZONE_BIT : 0) |
        (s.diveMs > 0.0f ? MINA_DIVE_BIT : 0) |
        (s.big && perfectNow(self, s, s.bigBall) ? MINA_BIG_PERFECT_BIT : 0));
  }

  void onRoundStart(Player& self) override { state[self.id] = State{}; }
};

// ===========================================================================
// Volgore, the Berserker (Defender). The first twelve-slot kit
// (docs/design/VOLGORE_KIT.md). Pain into fury: missing health raises his
// damage, attack speed and Reach (how far the chain goes).
//   kitCounter[0] Fury (0-100)
//   kitCounter[1] enemies Gore set bleeding
//   kitCounter[2] Scar Tissue charges; kitCounter[3] 1 once set up
//   kitTimer[0]   Into the Red time left (R pressed)
//   kitTimer[1]   in the red (Death Refused): time left to fill the bar
//   kitTimer[2]   in the red: how much of the bar is filled (health)
//   kitTimer[3]   Gore: bleed time left; kitTimer[7] its Fury pulse clock
//   kitTimer[4]   Scar Tissue: time to the next charge
//   kitTimer[5]   Grit Your Teeth time left
//   kitTimer[6]   Take the Pain time left; kitTarget the ally
//   kitTimer[8]   a Blood Price or Chain Sweep in progress (he is slowed)
//   kitCounter[4] epoch: bumped every round, so strikes still travelling
//                 from a past one do nothing
//   resource      pain, 0-255 (his Reach for attackRange and the ring)
//   kitMode       Fury, plus VOLGORE_INTO_RED_BIT
//   kitX / kitY   in the red: the bar's fill (0-1) and time left (ms)
//   propX         Scar Tissue charges, for the HUD
// ===========================================================================
class VolgoreKit : public Kit {
 public:
  // Slots (twelve-slot layout).
  static constexpr int Q = 1, W = 2, E = 3, ULT = 8, D = 10, F = 11;
  static constexpr int SQ = 5, SW = 6, SE = 7, SR = 12, SD = 13, SF = 14;
  static constexpr int SCAR_CHARGES = 2;

  static bool inRed(const Player& self) { return self.kitTimer[1] > 0.0f; }
  static float redDepth(const Player& self) {
    return self.maxHealth * Arena::Tuning::VOLGORE_RED_DEPTH;
  }
  // 0 at full health, 1 near death; in the red, 1 plus how full the bar is.
  static float pain(const Player& self) {
    if (inRed(self)) {
      return 1.0f + std::min(1.0f, self.kitTimer[2] / redDepth(self));
    }
    return std::clamp(1.0f - self.health / std::max(1.0f, self.maxHealth),
                      0.0f, 1.0f);
  }
  static float passiveScale(const Player& self) {
    return self.kitTimer[0] > 0.0f ? Arena::Tuning::VOLGORE_INTO_RED_MULT
                                   : 1.0f;
  }
  static float reach(const Player& self) {
    return Arena::volgoreReach(self.resource);
  }
  static float attackSpeed(const Player& self) {
    return 1.0f + Arena::Tuning::VOLGORE_SPEED_PER_PAIN * pain(self) *
                      passiveScale(self);
  }

  // Blood Price, Chain Sweep and the Reaver's landing travel, the way
  // Gravon's slash does: the chain (or the shockwave) meets each enemy in
  // turn and holds on it for the hitstop, so a crowd goes thud, thud, thud.
  // The hold grows with the hit and shrinks with his attack speed
  // (hitStopSpeed), so the passive quickens it as he bleeds.
  static constexpr float Q_WINDUP_MS = 200.0f;   // blood_price clip, 10 fps
  static constexpr float Q_SWEEP_MS = 220.0f;
  static constexpr float Q_HALF_ARC = 60.0f;
  static constexpr float W_WINDUP_MS = 100.0f;   // sweep clip: the spin
  static constexpr float W_SWEEP_MS = 760.0f;
  static constexpr float SWING_SPEED_MULT = 0.5f;
  static constexpr float E_TAKEOFF_MS = 140.0f;  // leap clip, 12 fps
  static constexpr float E_AIR_MS = 290.0f;
  static constexpr float E_WAVE_MS = 240.0f;
  // The landing's shockwave: a straight strip rolling forward from him, the
  // way he leapt, out to his Reach plus this, this wide each side.
  static constexpr float E_WAVE_EXTRA = 60.0f;
  static constexpr float E_WAVE_HALF_WIDTH = 50.0f;
  static constexpr float E_FRONT_HEAL = 0.05f;   // of max health, on cast
  static constexpr float E_HEAL_PER_HIT = 0.02f; // + E_HEAL_PER_HIT_FURY * f
  static constexpr float E_HEAL_PER_HIT_FURY = 0.04f;
  static constexpr float kPi = 3.14159265f;

  struct Strike {
    struct Event {
      float along;       // 0 where it starts .. 1 where it ends
      uint32_t enemyId;  // 0: the next piece of the chain's trail
    };
    uint32_t selfId = 0;
    int epoch = 0;
    int slot = 0;           // Q, W or E: what a hit does
    float ms = 0.0f;        // start to end, not counting the holds
    bool fromSelf = true;   // range measured from him (Q, W) or (ox, oy)
    float ox = 0.0f, oy = 0.0f;
    float range = 0.0f;
    float damage = 0.0f;
    float threat = 0.0f;      // Chain Sweep
    float healPerHit = 0.0f;  // the Reaver's shockwave
    // The chain's trail: where it starts, how far it turns (radians; it
    // turns the way of increasing angle), and in how many pieces.
    float startAngle = 0.0f, arc = 0.0f, trailRadius = 0.0f;
    int trailPieces = 0;
    std::vector<Event> events;
    size_t next = 0;
    float along = 0.0f;
    int hits = 0;
  };

  static Player* striker(AbilitySystem& sys, uint32_t id, int epoch) {
    Player* me = sys.findPlayer(id);
    if (!me || me->isDead() || me->kitCounter[4] != epoch) return nullptr;
    return me;
  }

  // Where an enemy at (x, y) sits along an arc from `start` turning `arc`.
  static float alongArc(float cx, float cy, float x, float y, float start,
                        float arc) {
    float a = std::atan2(y - cy, x - cx) - start;
    while (a < 0.0f) a += 2.0f * kPi;
    while (a >= 2.0f * kPi) a -= 2.0f * kPi;
    return std::clamp(a / arc, 0.0f, 1.0f);
  }

  static void startStrike(AbilitySystem& sys, std::shared_ptr<Strike> st,
                          float delayMs) {
    for (int i = 0; i < st->trailPieces; i++) {
      st->events.push_back({static_cast<float>(i) / st->trailPieces, 0});
    }
    std::stable_sort(st->events.begin(), st->events.end(),
                     [](const Strike::Event& a, const Strike::Event& b) {
                       return a.along < b.along;
                     });
    AbilitySystem* s = &sys;
    if (delayMs <= 0.0f) {
      strikeNext(sys, st);
    } else {
      sys.schedule(delayMs, [s, st]() { strikeNext(*s, st); });
    }
  }

  // Travel to the next event, do it, hold if it was a hit, repeat.
  static void strikeNext(AbilitySystem& sys, std::shared_ptr<Strike> st) {
    assert(st->next <= st->events.size());
    if (st->next == st->events.size()) {
      if (Player* me = striker(sys, st->selfId, st->epoch)) finish(sys, *me, *st);
      return;
    }
    float travelMs =
        std::max(0.0f, st->events[st->next].along - st->along) * st->ms;
    AbilitySystem* s = &sys;
    auto step = [s, st]() {
      Player* me = striker(*s, st->selfId, st->epoch);
      if (!me) return;
      const Strike::Event ev = st->events[st->next];
      st->along = ev.along;
      st->next++;
      float holdMs = 0.0f;
      if (ev.enemyId == 0) {
        trailPiece(*s, *me, *st, ev.along);
      } else {
        holdMs = strikeHit(*s, *me, *st, ev.enemyId);
      }
      if (holdMs > 0.0f) {
        s->schedule(holdMs, [s, st]() { strikeNext(*s, st); });
      } else {
        strikeNext(*s, st);
      }
    };
    if (travelMs <= 0.0f) {
      step();
    } else {
      sys.schedule(travelMs, step);
    }
  }

  // One piece of the chain's trail, from `along` to the next piece. It is
  // drawn around him as he is now, and holds with his hitstop.
  static void trailPiece(AbilitySystem& sys, Player& me, const Strike& st,
                         float along) {
    const float piece = st.arc / st.trailPieces;
    const float mid = st.startAngle + st.arc * along + piece * 0.5f;
    sys.fxSlash(me.x, me.y, std::cos(mid), std::sin(mid), st.trailRadius,
                piece * 1.25f * 180.0f / kPi, VfxTheme::Blood, me.id, false,
                true);
  }

  static float strikeHit(AbilitySystem& sys, Player& me, Strike& st,
                         uint32_t enemyId) {
    Enemy* enemy = sys.findEnemy(enemyId);
    if (!enemy || enemy->state == EnemyState::Dead) return 0.0f;
    const float cx = st.fromSelf ? me.x : st.ox;
    const float cy = st.fromSelf ? me.y : st.oy;
    // It may have stepped out of reach while the chain was held up.
    if (dist(cx, cy, enemy->x, enemy->y) > st.range + enemy->radius) {
      return 0.0f;
    }
    sys.damageEnemy(st.selfId, *enemy, st.damage, DamageFlag::Melee);
    st.hits++;
    if (st.slot == W) {
      sys.enemySystem().addThreat(enemyId, st.selfId, st.threat, 0.0f);
    }
    if (st.slot == E && st.healPerHit > 0.0f) {
      sys.healPlayer(st.selfId, me, st.healPerHit, false);
    }
    const float holdMs = me.hitStopMs;
    // The swing (and its slow) lasts as long as the chain was held.
    if (me.kitTimer[8] > 0.0f) me.kitTimer[8] += holdMs;
    return holdMs;
  }

  static void finish(AbilitySystem&, Player& me, const Strike& st) {
    // Chain Sweep: each enemy it caught takes time off Chain Drag.
    if (st.slot == W) shorten(me, SQ, 500.0f * st.hits);
  }

  // Lock the other buttons (and slow him) while a swing plays out. Holds
  // stretch both: actionLockMs runs on the hitstop-paused clock.
  static void swing(Player& self, float totalMs, bool slowed) {
    self.actionLockMs = std::max(self.actionLockMs, totalMs);
    if (slowed) self.kitTimer[8] = std::max(self.kitTimer[8], totalMs);
  }

  // Reaver's Cleave's landing spot: his target if it is in leaping range,
  // else the enemy nearest the cursor.
  static Enemy* leapTarget(AbilitySystem& sys, const Player& self, float aimX,
                           float aimY) {
    const float r = 2.0f * reach(self) + 30.0f;
    if (Enemy* t = sys.findEnemy(self.attackTargetId)) {
      if (t->state != EnemyState::Dead &&
          dist(self.x, self.y, t->x, t->y) <= r + t->radius) {
        return t;
      }
    }
    return hookTarget(sys, self, aimX, aimY);
  }
  static void addFury(Player& self, int amount) {
    self.kitCounter[0] = std::clamp(self.kitCounter[0] + amount, 0,
                                    Arena::Tuning::VOLGORE_FURY_MAX);
  }
  // Health he spends. In the red, it fills the bar instead.
  static void bleed(Player& self, float amount) {
    if (inRed(self)) {
      self.kitTimer[2] += amount;
      return;
    }
    const float before = self.health;
    self.health = std::max(1.0f, self.health - amount);
    HealthLedger::record({self.id, HealthLedger::Cause::KitCost,
                          before - self.health, 0, -1});
  }
  static void shorten(Player& self, int slot, float ms) {
    self.cooldownMs[slot] = std::max(0.0f, self.cooldownMs[slot] - ms);
  }

  float speedMultiplier(const Player& self) const override {
    return self.kitTimer[8] > 0.0f ? SWING_SPEED_MULT : 1.0f;
  }
  // The hold scales with the ability's own damage (and Fury), but the
  // passive's extra damage does not lengthen it: only its speed counts, so
  // the more he bleeds the snappier every hit.
  float hitStopSpeed(const Player& self) const override {
    return attackSpeed(self) * passiveDamage(self);
  }

  static float passiveDamage(const Player& self) {
    return 1.0f + Arena::Tuning::VOLGORE_DAMAGE_PER_PAIN * pain(self) *
                      passiveScale(self);
  }
  float damageDealtMultiplier(AbilitySystem&, const Player& self) override {
    return passiveDamage(self);
  }

  void cast(AbilityContext& ctx, int slot) override {
    AbilitySystem& sys = ctx.sys;
    Player& self = ctx.self;
    const uint32_t selfId = self.id;
    const float r = reach(self);
    const float p = pain(self);

    switch (slot) {
      case 0: {
        // Chain Lash: the hook straight into his target, from a fixed range
        // (Reach is for the abilities), faster as he bleeds. No hold: it is
        // the steady rhythm under the rotation. Each one that lands builds
        // Fury.
        Enemy* target = sys.findEnemy(self.castTargetId);
        if (target && target->state != EnemyState::Dead) {
          float d = std::max(1.0f, dist(self.x, self.y, target->x, target->y));
          sys.fxSlash(self.x, self.y, ctx.dirX, ctx.dirY, d, 30.0f,
                      VfxTheme::Blood, self.id);
          float dealt = sys.damageEnemy(
              selfId, *target, 14.0f,
              DamageFlag::Basic | DamageFlag::Melee | DamageFlag::NoHitStop);
          if (dealt > 0.0f) addFury(self, Arena::Tuning::VOLGORE_AUTO_FURY);
        }
        self.cooldownMs[0] = std::max(220.0f, 900.0f / attackSpeed(self));
        break;
      }
      case Q: {
        // Blood Price: the builder and filler; it costs him health.
        // The chain carves the arc left to right and stops on each enemy.
        bleed(self, self.maxHealth * 0.08f);
        auto st = std::make_shared<Strike>();
        st->selfId = selfId;
        st->epoch = self.kitCounter[4];
        st->slot = Q;
        st->ms = Q_SWEEP_MS;
        st->range = r + 12.0f;
        st->damage = 26.0f;
        st->arc = 2.0f * Q_HALF_ARC * kPi / 180.0f;
        st->startAngle = std::atan2(ctx.dirY, ctx.dirX) - st->arc * 0.5f;
        st->trailRadius = r;
        st->trailPieces = 3;
        sys.enemiesInCone(self.x, self.y, ctx.dirX, ctx.dirY, r + 12.0f,
                          Q_HALF_ARC, [&](Enemy& enemy) {
                            st->events.push_back(
                                {alongArc(self.x, self.y, enemy.x, enemy.y,
                                          st->startAngle, st->arc),
                                 enemy.id});
                          });
        swing(self, Q_WINDUP_MS + Q_SWEEP_MS, true);
        startStrike(sys, st, Q_WINDUP_MS);
        addFury(self, 20);
        shorten(self, W, 1000.0f);
        break;
      }
      case W: {
        // Chain Sweep: the chain whirls once around him at full Reach,
        // from where he faces, and stops on each enemy it meets. Threat,
        // not a taunt.
        auto st = std::make_shared<Strike>();
        st->selfId = selfId;
        st->epoch = self.kitCounter[4];
        st->slot = W;
        st->ms = W_SWEEP_MS;
        st->range = r + 12.0f;
        st->damage = 20.0f;
        st->threat = (40.0f + 160.0f * std::min(1.0f, p)) *
                     sys.threatMultiplier(self);
        st->arc = 2.0f * kPi;
        st->startAngle = std::atan2(ctx.dirY, ctx.dirX);
        st->trailRadius = r;
        st->trailPieces = 8;
        sys.enemiesInCircle(self.x, self.y, r + 12.0f, [&](Enemy& enemy) {
          st->events.push_back({alongArc(self.x, self.y, enemy.x, enemy.y,
                                         st->startAngle, st->arc),
                                enemy.id});
        });
        swing(self, W_WINDUP_MS + W_SWEEP_MS, true);
        startStrike(sys, st, W_WINDUP_MS);
        addFury(self, 10);
        break;
      }
      case E: {
        // Reaver's Cleave: spend the Fury. A small heal up front, a leap
        // onto his target, and a shockwave rolling on in a line in front of
        // him (the way he leapt) that heals him for each enemy it hits.
        // Damage and the per-hit heal grow with Fury.
        Enemy* target = leapTarget(sys, self, ctx.aimX, ctx.aimY);
        if (!target) return;
        const int fury = self.kitCounter[0];
        self.kitCounter[0] = 0;
        const float f =
            fury / static_cast<float>(Arena::Tuning::VOLGORE_FURY_MAX);
        sys.healPlayer(selfId, self, self.maxHealth * E_FRONT_HEAL, false);
        sys.fxRing(self.x, self.y, 60.0f, VfxTheme::Heal);
        if (self.kitCounter[2] < SCAR_CHARGES) {
          self.kitTimer[4] = std::max(0.0f, self.kitTimer[4] - 100.0f * fury);
        }
        swing(self, E_TAKEOFF_MS + E_AIR_MS + E_WAVE_MS, false);
        const uint32_t targetId = target->id;
        const int epoch = self.kitCounter[4];
        const float damage = 20.0f + 0.8f * fury;
        float leapX = target->x - self.x, leapY = target->y - self.y;
        {
          float d = std::max(1.0f, std::sqrt(leapX * leapX + leapY * leapY));
          leapX /= d;
          leapY /= d;
        }
        const float heal =
            self.maxHealth * (E_HEAL_PER_HIT + E_HEAL_PER_HIT_FURY * f);
        AbilitySystem* s = &sys;
        sys.schedule(E_TAKEOFF_MS, [s, selfId, epoch, targetId]() {
          Player* me = striker(*s, selfId, epoch);
          Enemy* foe = s->findEnemy(targetId);
          if (!me || !foe) return;
          float dx = foe->x - me->x, dy = foe->y - me->y;
          float dd = std::max(1.0f, std::sqrt(dx * dx + dy * dy));
          float go = std::max(0.0f, dd - foe->radius -
                                        Arena::Tuning::PLAYER_RADIUS - 4.0f);
          s->dashPlayer(*me, dx / dd, dy / dd, go, E_AIR_MS, true);
        });
        sys.schedule(E_TAKEOFF_MS + E_AIR_MS,
                     [s, selfId, epoch, damage, heal, leapX, leapY]() {
          Player* me = striker(*s, selfId, epoch);
          if (!me) return;
          const float length = reach(*me) + E_WAVE_EXTRA;
          s->fxShockwave(me->x, me->y, leapX, leapY, length,
                         E_WAVE_HALF_WIDTH, 750.0f);
          auto st = std::make_shared<Strike>();
          st->selfId = selfId;
          st->epoch = epoch;
          st->slot = E;
          st->ms = E_WAVE_MS;
          st->fromSelf = false;
          st->ox = me->x;
          st->oy = me->y;
          st->range = length + E_WAVE_HALF_WIDTH;
          st->damage = damage;
          st->healPerHit = heal;
          // From a little behind his feet, so what he landed on is in it.
          const float bx = me->x - leapX * 20.0f, by = me->y - leapY * 20.0f;
          s->enemiesInLine(bx, by, me->x + leapX * length,
                           me->y + leapY * length, E_WAVE_HALF_WIDTH,
                           [&](Enemy& enemy) {
            float along = (enemy.x - me->x) * leapX + (enemy.y - me->y) * leapY;
            st->events.push_back({std::clamp(along / length, 0.0f, 1.0f),
                                  enemy.id});
          });
          startStrike(*s, st, 0.0f);
        });
        break;
      }
      case ULT: {
        // Into the Red: cash in the death save for power.
        self.kitTimer[0] = Arena::Tuning::VOLGORE_INTO_RED_MS;
        sys.fxRing(self.x, self.y, 120.0f, VfxTheme::Blood);
        sys.fxBurst(self.x, self.y, 90.0f, VfxTheme::Blood);
        break;
      }
      case D: {
        // Gore: the hooks tear a cone; Fury comes in while they bleed.
        int hit = 0;
        sys.fxCone(self.x, self.y, ctx.dirX, ctx.dirY, r + 12.0f, 90.0f,
                   VfxTheme::Blood);
        sys.enemiesInCone(self.x, self.y, ctx.dirX, ctx.dirY, r + 12.0f, 45.0f,
                          [&](Enemy& enemy) {
                            sys.applyToEnemy(enemy, EffectType::Wound, 2,
                                             selfId);
                            // Thrown quick to keep the bleeds up: no hold.
                            sys.damageEnemy(selfId, enemy, 10.0f,
                                            DamageFlag::Melee |
                                                DamageFlag::NoHitStop);
                            hit++;
                          });
        self.kitCounter[1] = hit;
        self.kitTimer[3] = hit > 0 ? 6000.0f : 0.0f;
        self.kitTimer[7] = 0.0f;
        break;
      }
      case F: {
        // Chain Hook: yank one enemy in, or haul himself to it. His taunt:
        // what he hooks is chained to him and fights him for a while.
        Enemy* target = hookTarget(sys, self, ctx.aimX, ctx.aimY);
        if (!target) return;
        sys.fxTether(self.x, self.y, target->x, target->y, 250.0f,
                     VfxTheme::Blood);
        sys.enemySystem().addThreat(target->id, selfId,
                                    150.0f * sys.threatMultiplier(self), 0.0f);
        sys.tauntEnemy(selfId, *target, Arena::Tuning::DEFENDER_TAUNT_MS);
        if (immovable(*target)) {
          float dx = target->x - self.x, dy = target->y - self.y;
          float dd = std::max(1.0f, std::sqrt(dx * dx + dy * dy));
          float go = std::max(0.0f, dd - target->radius -
                                        Arena::Tuning::PLAYER_RADIUS - 6.0f);
          sys.dashPlayer(self, dx / dd, dy / dd, go, 220.0f, true);
        } else {
          sys.pullEnemy(*target, self.x, self.y, 2.0f * r + 40.0f, 46.0f);
        }
        sys.damageEnemy(selfId, *target, 10.0f, DamageFlag::Melee);
        break;
      }
      case SQ: {
        // Chain Drag: a cone of chains drags everything in it to him.
        float sx = self.x, sy = self.y;
        sys.fxCone(self.x, self.y, ctx.dirX, ctx.dirY, 2.0f * r, 80.0f,
                   VfxTheme::Blood);
        sys.enemiesInCone(self.x, self.y, ctx.dirX, ctx.dirY, 2.0f * r, 40.0f,
                          [&](Enemy& enemy) {
                            if (!immovable(enemy)) {
                              sys.pullEnemy(enemy, sx, sy, 2.0f * r + 40.0f,
                                            46.0f);
                            }
                            sys.damageEnemy(selfId, enemy, 8.0f);
                          });
        break;
      }
      case SW: {
        // Scar Tissue: a charge; the shield grows with his missing health.
        float missing =
            inRed(self) ? self.maxHealth : self.maxHealth - self.health;
        sys.grantShield(self, 0.15f * self.maxHealth + 0.7f * missing,
                        6000.0f);
        sys.fxRing(self.x, self.y, 70.0f, VfxTheme::Blood);
        if (self.kitCounter[2] == SCAR_CHARGES) self.kitTimer[4] = 15000.0f;
        self.kitCounter[2]--;
        break;
      }
      case SE: {
        // Grit Your Teeth: 40% less damage; what it stops becomes Fury.
        self.kitTimer[5] = 3000.0f;
        sys.fxRing(self.x, self.y, 80.0f, VfxTheme::Blood);
        break;
      }
      case SR: {
        // Berserker's Howl: everything near turns on him; casters go quiet
        // and have to walk in.
        const float radius = 2.0f * r;
        sys.fxRing(self.x, self.y, radius, VfxTheme::Blood);
        sys.fxBurst(self.x, self.y, radius * 0.4f, VfxTheme::Blood);
        float threat = 200.0f * sys.threatMultiplier(self);
        sys.enemiesInCircle(self.x, self.y, radius, [&](Enemy& enemy) {
          sys.enemySystem().addThreat(enemy.id, selfId, threat, 0.0f);
          if (Arena::enemyDef(enemy.type).tier == Arena::EnemyTier::Caster) {
            sys.applyToEnemy(enemy, EffectType::Silenced, 1, selfId, 4000.0f);
          }
        });
        break;
      }
      case SD: {
        // Take the Pain: leap to an ally and take their hits for them.
        Player* ally = painTarget(sys, self, ctx.aimX, ctx.aimY);
        if (!ally) return;
        float dx = ally->x - self.x, dy = ally->y - self.y;
        float dd = std::max(1.0f, std::sqrt(dx * dx + dy * dy));
        float go = std::max(0.0f, dd - 2.0f * Arena::Tuning::PLAYER_RADIUS);
        sys.dashPlayer(self, dx / dd, dy / dd, go, 200.0f, true);
        sys.fxTether(self.x, self.y, ally->x, ally->y, 4000.0f,
                     VfxTheme::Blood);
        {
          // He lands beside them in a splash of molten blood.
          AbilitySystem* s = &sys;
          const int epoch = self.kitCounter[4];
          const float ux = dx / dd, uy = dy / dd;
          sys.schedule(200.0f, [s, selfId, epoch, ux, uy]() {
            if (Player* me = striker(*s, selfId, epoch)) {
              s->fxShockwave(me->x, me->y, ux, uy, 120.0f, 40.0f, 600.0f);
            }
          });
        }
        self.kitTarget = ally->id;
        self.kitTimer[6] = 4000.0f;
        break;
      }
      case SF: {
        // Open the Veins: go low on purpose; sweep and bleed come back.
        bleed(self, self.maxHealth * 0.25f);
        addFury(self, 50);
        self.cooldownMs[W] = 0.0f;
        self.cooldownMs[D] = 0.0f;
        sys.fxBurst(self.x, self.y, 70.0f, VfxTheme::Blood);
        break;
      }
      default:
        break;
    }
  }

  bool canCast(AbilitySystem& sys, const Player& self, int slot) override {
    if (slot == E) {
      return self.kitCounter[0] >= 40 &&
             leapTarget(sys, self, self.aimX, self.aimY) != nullptr;
    }
    if (slot == F) return hookTarget(sys, self, self.aimX, self.aimY) != nullptr;
    if (slot == SW) return self.kitCounter[2] > 0;
    if (slot == SD) return painTarget(sys, self, self.aimX, self.aimY) != nullptr;
    if (slot == ULT) return !inRed(self);
    return true;
  }

  float onTakeDamage(AbilitySystem& sys, Player& self, float damage,
                     uint32_t) override {
    if (self.kitTimer[5] <= 0.0f) return damage;
    sys.noteGuardSlot(SE);  // Grit Your Teeth, for the ledger
    // Grit Your Teeth: the pain he stops becomes Fury.
    float prevented = damage * 0.4f;
    addFury(self, static_cast<int>(std::lround(prevented * 0.5f)));
    return damage - prevented;
  }

  float onAllyAttacked(AbilitySystem& sys, Player& self, Player& ally,
                       Enemy& enemy, float damage) override {
    if (self.kitTimer[6] <= 0.0f || ally.id != self.kitTarget ||
        ally.id == self.id || self.isDead()) {
      return damage;
    }
    // Take the Pain: the hit lands on him instead.
    sys.damagePlayer(self, damage, enemy.id, DamageFlag::Melee);
    return 0.0f;
  }

  void onDealDamage(AbilitySystem& sys, Player& self, Enemy&, float damage,
                    uint32_t flags) override {
    // Into the Red: his strikes steal life (the only time they do).
    if (self.kitTimer[0] <= 0.0f || (flags & DamageFlag::Dot)) return;
    sys.healPlayer(self.id, self,
                   damage * Arena::Tuning::VOLGORE_INTO_RED_LIFESTEAL, false);
  }

  bool onLethal(AbilitySystem& sys, Player& self) override {
    if (inRed(self)) {
      // Pain fills the red bar instead of killing him.
      self.kitTimer[2] += 1.0f - self.health;
      return true;
    }
    if (self.cooldownMs[ULT] > 0.0f) return false;
    // Death Refused: into the red.
    const Arena::KitInfo* info = Arena::kitInfo(self.characterId);
    self.cooldownMs[ULT] = Arena::slotAbility(*info, ULT)->cooldownMs;
    self.kitTimer[1] = Arena::Tuning::VOLGORE_RED_MS;
    self.kitTimer[2] = 0.0f;
    self.kitTimer[0] = 0.0f;
    sys.fxRing(self.x, self.y, 140.0f, VfxTheme::Blood);
    sys.fxBurst(self.x, self.y, 110.0f, VfxTheme::Blood);
    return true;
  }

  void tick(AbilitySystem& sys, Player& self, float dtMs) override {
    if (self.kitCounter[3] == 0) {
      self.kitCounter[3] = 1;
      self.kitCounter[2] = SCAR_CHARGES;
    }
    for (int t : {0, 5, 6, 8}) {
      self.kitTimer[t] = std::max(0.0f, self.kitTimer[t] - dtMs);
    }
    // Gore: Fury while they bleed.
    if (self.kitTimer[3] > 0.0f) {
      self.kitTimer[3] -= dtMs;
      self.kitTimer[7] += dtMs;
      if (self.kitTimer[7] >= 1000.0f) {
        self.kitTimer[7] -= 1000.0f;
        addFury(self, 3 * self.kitCounter[1]);
      }
    }
    // Scar Tissue's charges come back one at a time.
    if (self.kitCounter[2] < SCAR_CHARGES) {
      self.kitTimer[4] -= dtMs;
      if (self.kitTimer[4] <= 0.0f) {
        self.kitCounter[2]++;
        self.kitTimer[4] = self.kitCounter[2] < SCAR_CHARGES ? 15000.0f : 0.0f;
      }
    }
    self.cooldownMs[SW] = self.kitCounter[2] > 0 ? 0.0f : self.kitTimer[4];
    self.propX = static_cast<float>(self.kitCounter[2]);
    if (inRed(self)) {
      // Anything that moved his health off 1 (a heal, a hit too small to be
      // lethal) went into the bar.
      self.kitTimer[2] += std::abs(self.health - 1.0f);
      HealthLedger::record({self.id, HealthLedger::Cause::KitCost,
                            self.health - 1.0f, 0, -1});
      self.health = 1.0f;
      self.kitTimer[1] -= dtMs;
      if (self.kitTimer[2] >= redDepth(self)) {
        self.kitTimer[1] = 0.0f;
        self.kitTimer[2] = 0.0f;
        self.health = self.maxHealth;
        sys.fxRing(self.x, self.y, 160.0f, VfxTheme::Heal);
      } else if (self.kitTimer[1] <= 0.0f) {
        self.kitTimer[1] = 0.0f;
        self.kitTimer[2] = 0.0f;
        HealthLedger::record({self.id, HealthLedger::Cause::KitCost,
                              self.health, 0, -1});
        self.health = 0.0f;
        self.deathSeen = true;
      }
    }
    const float p = std::min(1.0f, pain(self));
    self.resource = static_cast<uint8_t>(std::lround(p * 255.0f));
    self.kitMode = static_cast<uint8_t>(
        std::min(self.kitCounter[0], 127) |
        (self.kitTimer[0] > 0.0f ? Arena::Tuning::VOLGORE_INTO_RED_BIT : 0));
    self.kitX =
        inRed(self) ? std::min(1.0f, self.kitTimer[2] / redDepth(self)) : 0.0f;
    self.kitY = inRed(self) ? self.kitTimer[1] : 0.0f;
  }

  void onRoundStart(Player& self) override {
    self.kitCounter[0] = self.kitCounter[1] = 0;
    self.kitCounter[2] = SCAR_CHARGES;
    self.kitCounter[3] = 1;
    self.kitCounter[4]++;  // strikes still travelling from before: dropped
    for (float& t : self.kitTimer) t = 0.0f;
  }

 private:
  static bool immovable(const Enemy& enemy) {
    return enemy.type == Arena::EnemyKind::VenoxaridBehemoth ||
           enemy.type == Arena::EnemyKind::Boss || enemy.hardCast;
  }
  // Chain Hook's target: the enemy nearest the cursor, within twice his
  // Reach.
  static Enemy* hookTarget(AbilitySystem& sys, const Player& self, float aimX,
                           float aimY) {
    const float r = 2.0f * reach(self) + 30.0f;
    Enemy* best = nullptr;
    float bestD = 1e9f;
    for (auto& [id, enemy] : sys.enemySystem().getEnemies()) {
      if (enemy.state == EnemyState::Dead || Arena::isCivilian(enemy.type) ||
          enemy.isPrisoner()) {
        continue;
      }
      if (dist(self.x, self.y, enemy.x, enemy.y) > r + enemy.radius) continue;
      float d = dist(aimX, aimY, enemy.x, enemy.y);
      if (d > 150.0f + enemy.radius) continue;
      if (d < bestD) {
        bestD = d;
        best = &enemy;
      }
    }
    return best;
  }
  // Take the Pain's ally: the one nearest the cursor, within a leap.
  static Player* painTarget(AbilitySystem& sys, const Player& self,
                            float aimX, float aimY) {
    Player* ally = sys.nearestAlly(self, aimX, aimY, 160.0f, false);
    if (!ally || ally->isDead() ||
        dist(self.x, self.y, ally->x, ally->y) > 520.0f) {
      return nullptr;
    }
    return ally;
  }
};

// ===========================================================================
// Nolan, the Prodigy (Striker)
// Wade's hype foil: every move is a kick. He throws foes into the air and
// stacks Expose on them, and his Q and Shift only work on an airborne foe:
// sweep it up, teleport to where it lands, kick it back down.
//
// Passive (No guys, I don't need a passive either): knock-ups and
// knockbacks last longer for every stack of Expose on the target. Stacks
// are read before the hit, since the hit's damage consumes one.
// Kicks land on frame 2 of the forge's 24 fps clips.
// ===========================================================================
class NolanKit : public Kit {
 public:
  static constexpr float KICK_MS = 2000.0f / 24.0f;
  static constexpr float EXPOSE_SCALE = 0.35f;  // +35% per Expose stack

  // LMB: Lower Limb Devastation. A floor sweep, then a hop back.
  static constexpr float SWEEP_RANGE = 120.0f;
  static constexpr float SWEEP_HALF_ANGLE = 80.0f;
  static constexpr float SWEEP_DAMAGE = 16.0f;
  static constexpr float SWEEP_AIR_MS = 650.0f;
  static constexpr float HOP_AT_MS = 6000.0f / 24.0f;  // frame 6
  static constexpr float HOP_DISTANCE = 80.0f;
  static constexpr float HOP_MS = 120.0f;

  // RMB: Spinning Lotus Crane Tortoise Sky Splitter. Knockback all around.
  static constexpr float LOTUS_RADIUS = 150.0f;
  static constexpr float LOTUS_PUSH_MIN = 90.0f;
  static constexpr float LOTUS_PUSH_MAX = 260.0f;
  static constexpr float LOTUS_PUSH_MS = 170.0f;

  // Q: Sun Slaying Black-out Kick of the Demon God.
  static constexpr float BLACKOUT_REACH = 230.0f;
  static constexpr float BLACKOUT_DAMAGE = 48.0f;
  static constexpr float BLACKOUT_STUN_RADIUS = 140.0f;
  static constexpr float BLACKOUT_STUN_MS = 1400.0f;
  static constexpr float RESONANCE_MS = 8000.0f;

  // LSHIFT: Anime Shit. Teleport to where an airborne foe will land.
  static constexpr float BLINK_REACH = 520.0f;

  static float exposeScale(AbilitySystem& sys, const Enemy& enemy) {
    int stacks =
        sys.effects().getEnemyEffects(enemy.id).getStacks(EffectType::Expose);
    return 1.0f + EXPOSE_SCALE * static_cast<float>(stacks);
  }

  // The airborne foe nearest the cursor within reach of Nolan.
  static Enemy* airborneTarget(AbilitySystem& sys, const Player& self,
                               float reach) {
    Enemy* best = nullptr;
    float bestD = 1e9f;
    sys.enemiesInCircle(self.x, self.y, reach, [&](Enemy& enemy) {
      if (!enemy.airborne()) return;
      float d = dist(enemy.x, enemy.y, self.aimX, self.aimY);
      if (d < bestD) {
        bestD = d;
        best = &enemy;
      }
    });
    return best;
  }

  // Where an airborne foe comes down: the end of any knockback it is in.
  static void landingPoint(AbilitySystem& sys, const Enemy& enemy, float& x,
                           float& y) {
    float t = std::max(0.0f, enemy.knockMs) / 1000.0f;
    x = enemy.x + enemy.knockVx * t;
    y = enemy.y + enemy.knockVy * t;
    sys.clampToWorld(x, y);
  }

  // The sweep lands on frame 2 of its clip.
  float attackReleaseMs(const Player& self) const override {
    (void)self;
    return KICK_MS;
  }

  bool canCast(AbilitySystem& sys, const Player& self, int slot) override {
    if (slot != 2 && slot != 3) return true;
    float reach = slot == 2 ? BLACKOUT_REACH : BLINK_REACH;
    if (airborneTarget(sys, self, reach)) return true;
    // Nothing in the air: show his reach so the player learns it.
    sys.fxRing(self.x, self.y, reach, VfxTheme::Neutral);
    return false;
  }

  void cast(AbilityContext& ctx, int slot) override {
    switch (slot) {
      case 0:
        sweep(ctx);
        break;
      case 1:
        lotus(ctx);
        break;
      case 2:
        blackout(ctx);
        break;
      case 3:
        blink(ctx);
        break;
      default:
        assert(false && "Nolan has four kit slots");
    }
  }

 private:
  static void sweep(AbilityContext& ctx) {
    AbilitySystem* sys = &ctx.sys;
    const uint32_t id = ctx.self.id;
    const float x = ctx.self.x, y = ctx.self.y;
    const float dx = ctx.dirX, dy = ctx.dirY;
    sys->schedule(KICK_MS, [sys, id, x, y, dx, dy]() {
      Player* self = sys->findPlayer(id);
      if (!self || !self->isAlive()) return;
      sys->fxSlash(x, y, dx, dy, SWEEP_RANGE, SWEEP_HALF_ANGLE * 2.0f,
                   VfxTheme::Wind);
      sys->enemiesInCone(x, y, dx, dy, SWEEP_RANGE, SWEEP_HALF_ANGLE,
                         [&](Enemy& enemy) {
                           uint32_t foeId = enemy.id;
                           float scale = exposeScale(*sys, enemy);
                           sys->damageEnemy(id, enemy, SWEEP_DAMAGE,
                                            DamageFlag::Melee | DamageFlag::Basic);
                           Enemy* foe = sys->findEnemy(foeId);
                           if (!foe || foe->state == EnemyState::Dead) return;
                           sys->knockUpEnemy(*foe, SWEEP_AIR_MS * scale);
                           sys->applyToEnemy(*foe, EffectType::Expose, 1, id);
                         });
    });
    // The hop back, as the clip lands it.
    sys->schedule(HOP_AT_MS, [sys, id, dx, dy]() {
      Player* self = sys->findPlayer(id);
      if (!self || !self->isAlive()) return;
      sys->dashPlayer(*self, -dx, -dy, HOP_DISTANCE, HOP_MS, false);
    });
  }

  static void lotus(AbilityContext& ctx) {
    AbilitySystem* sys = &ctx.sys;
    const uint32_t id = ctx.self.id;
    const float x = ctx.self.x, y = ctx.self.y;
    const float push =
        LOTUS_PUSH_MIN + (LOTUS_PUSH_MAX - LOTUS_PUSH_MIN) * ctx.charge;
    sys->schedule(KICK_MS, [sys, id, x, y, push]() {
      Player* self = sys->findPlayer(id);
      if (!self || !self->isAlive()) return;
      sys->fxRing(x, y, LOTUS_RADIUS, VfxTheme::Wind);
      sys->enemiesInCircle(x, y, LOTUS_RADIUS, [&](Enemy& enemy) {
        float scale = exposeScale(*sys, enemy);
        float dx = enemy.x - x, dy = enemy.y - y;
        float d = std::sqrt(dx * dx + dy * dy);
        if (d < 0.01f) {
          dx = 1.0f;
          dy = 0.0f;
          d = 1.0f;
        }
        sys->enemySystem().pushEnemy(enemy, dx / d, dy / d, push * scale,
                                     LOTUS_PUSH_MS * scale);
        sys->noteDisplaced(enemy);
        sys->applyToEnemy(enemy, EffectType::Expose, 1, id);
      });
    });
  }

  static void blackout(AbilityContext& ctx) {
    AbilitySystem& sys = ctx.sys;
    Player& self = ctx.self;
    Enemy* target = airborneTarget(sys, self, BLACKOUT_REACH);
    assert(target && "canCast checked for an airborne target");
    // Step in beside it for the kick.
    float dx = target->x - self.x, dy = target->y - self.y;
    float d = std::sqrt(dx * dx + dy * dy);
    if (d > 70.0f) {
      sys.blinkPlayer(self, target->x - dx / d * 55.0f,
                      target->y - dy / d * 55.0f);
    }
    AbilitySystem* s = &sys;
    const uint32_t id = self.id, foeId = target->id;
    sys.schedule(KICK_MS, [s, id, foeId]() {
      Player* nolan = s->findPlayer(id);
      Enemy* foe = s->findEnemy(foeId);
      if (!nolan || !nolan->isAlive() || !foe) return;
      foe->airMs = 0.0f;  // driven into the ground
      foe->knockMs = 0.0f;
      const float x = foe->x, y = foe->y;
      s->fxBurst(x, y, BLACKOUT_STUN_RADIUS, VfxTheme::Wind);
      s->damageEnemy(id, *foe, BLACKOUT_DAMAGE, DamageFlag::Melee);
      s->enemiesInCircle(x, y, BLACKOUT_STUN_RADIUS, [&](Enemy& enemy) {
        s->applyToEnemy(enemy, EffectType::Stunned, 1, id, BLACKOUT_STUN_MS);
      });
      // When I win, we win: Wade gets Resonance for a long Roll.
      for (auto& [otherId, ally] : s->allPlayers()) {
        if (otherId == id || !ally.isAlive()) continue;
        if (ally.characterId != Arena::CharacterId::Wade) continue;
        int before = s->effects().getPlayerEffects(otherId).getStacks(
            EffectType::Resonance);
        s->applyToPlayer(ally, EffectType::Resonance, 1, id, RESONANCE_MS);
        int after = s->effects().getPlayerEffects(otherId).getStacks(
            EffectType::Resonance);
        if (after != before) {
          s->fxEffectVerb(EffectVerb::Apply, EffectType::Resonance, otherId,
                          false, ally.x, ally.y, static_cast<float>(before),
                          static_cast<float>(after), id, nolan->x, nolan->y);
        }
      }
    });
  }

  static void blink(AbilityContext& ctx) {
    AbilitySystem& sys = ctx.sys;
    Player& self = ctx.self;
    Enemy* target = airborneTarget(sys, self, BLINK_REACH);
    assert(target && "canCast checked for an airborne target");
    float lx, ly;
    landingPoint(sys, *target, lx, ly);
    // Arrive at the landing point, just short of the foe's body.
    float dx = lx - self.x, dy = ly - self.y;
    float d = std::sqrt(dx * dx + dy * dy);
    float gap = Arena::Tuning::PLAYER_RADIUS + target->radius;
    if (d > gap) {
      lx -= dx / d * gap;
      ly -= dy / d * gap;
    }
    sys.fxDashTrail(self.x, self.y, lx, ly, VfxTheme::Wind);
    sys.blinkPlayer(self, lx, ly);
    sys.applyToEnemy(*target, EffectType::Expose, 1, self.id);
  }
};

// ===========================================================================
// Wade, the Old Head (Striker)
//   kitCounter[0]  punches thrown in the current combination (0-2); the
//                  third grants Haste
//   kitCounter[1]  alternates the uppercut hand
//   kitCounter[2]  which combination he is throwing, plus 1 (0 = none yet)
//   kitTimer[0]    Slip window: struck while it runs, he counters
// Every cast sets Player::castVariant (Arena::WadeForm) so clients play the
// punch the server threw.
// ===========================================================================
class WadeKit : public Kit {
public:
  // Three-punch boxing combinations. Hands alternate, or the lead hand
  // doubles up (1-1-2, body hook into head hook); the rear hand never
  // throws twice in a row. The third punch is the one that grants Haste.
  static constexpr int COMBO_LENGTH = 3;
  static constexpr int COMBO_COUNT = 10;
  static constexpr uint8_t COMBOS[COMBO_COUNT][COMBO_LENGTH] = {
      {Arena::WadeForm::Jab, Arena::WadeForm::Cross,
       Arena::WadeForm::LeadHook}, // 1-2-3
      {Arena::WadeForm::Jab, Arena::WadeForm::Jab,
       Arena::WadeForm::Cross}, // 1-1-2
      {Arena::WadeForm::Jab, Arena::WadeForm::Cross,
       Arena::WadeForm::HookBody}, // 1-2-3b
      {Arena::WadeForm::Jab, Arena::WadeForm::CrossBody,
       Arena::WadeForm::LeadHook}, // 1-2b-3
      {Arena::WadeForm::Jab, Arena::WadeForm::LeadHook,
       Arena::WadeForm::Cross}, // 1-3-2
      {Arena::WadeForm::Jab, Arena::WadeForm::RearHook,
       Arena::WadeForm::LeadHook}, // 1-4-3
      {Arena::WadeForm::Cross, Arena::WadeForm::LeadHook,
       Arena::WadeForm::Cross}, // 2-3-2
      {Arena::WadeForm::Cross, Arena::WadeForm::LeadHook,
       Arena::WadeForm::RearHook}, // 2-3-4
      {Arena::WadeForm::LeadHook, Arena::WadeForm::Cross,
       Arena::WadeForm::LeadHook}, // 3-2-3
      {Arena::WadeForm::HookBody, Arena::WadeForm::LeadHook,
       Arena::WadeForm::Cross}, // 3b-3-2
  };

  static constexpr float SLIP_MS = 500.0f;
  // The haymaker lands this long after the slipped hit: long enough to
  // see him load it, short enough that it is still the answer to that hit.
  // Matches the impact frame of the forge's "haymaker" clip.
  static constexpr float HAYMAKER_WINDUP_MS = 210.0f;
  static constexpr float HAYMAKER_RANGE = 270.0f;
  static constexpr float ROLL_DISTANCE = 190.0f;
  static constexpr float ROLL_MS = 200.0f;
  static constexpr float RESONANCE_ROLL_DISTANCE = 430.0f;
  static constexpr float RESONANCE_ROLL_MS = 300.0f;

  void cast(AbilityContext &ctx, int slot) override {
    AbilitySystem &sys = ctx.sys;
    Player &self = ctx.self;
    uint32_t selfId = self.id;

    if (slot == 0) {
      // Simple Punches: the next punch of a combination picked at random.
      int step = self.kitCounter[0];
      assert(step >= 0 && step < COMBO_LENGTH);
      if (step == 0) {
        // Never the same combination twice in a row.
        int last = self.kitCounter[2] - 1; // -1 before his first punch
        int pick = static_cast<int>(sys.random01() * COMBO_COUNT);
        pick = std::max(0, std::min(COMBO_COUNT - 1, pick));
        if (pick == last)
          pick = (pick + 1) % COMBO_COUNT;
        self.kitCounter[2] = pick + 1;
      }
      int combo = self.kitCounter[2] - 1;
      assert(combo >= 0 && combo < COMBO_COUNT);
      uint8_t punch = COMBOS[combo][step];
      self.castVariant = punch;

      // Every punch hits the same; only the picture differs. Straights
      // draw a tight thrust, hooks a wide arc from that hand's side.
      const float range = 88.0f;
      bool hook = punch == Arena::WadeForm::LeadHook ||
                  punch == Arena::WadeForm::RearHook ||
                  punch == Arena::WadeForm::HookBody;
      float side = 0.0f;
      if (hook)
        side = punch == Arena::WadeForm::RearHook ? 0.35f : -0.35f;
      float dx = ctx.dirX - ctx.dirY * side;
      float dy = ctx.dirY + ctx.dirX * side;
      float d = std::sqrt(dx * dx + dy * dy);
      sys.fxSlash(self.x, self.y, dx / d, dy / d, range, hook ? 110.0f : 50.0f,
                  VfxTheme::Steel, self.id,
                  punch == Arena::WadeForm::RearHook);
      sys.enemiesInCone(
          self.x, self.y, ctx.dirX, ctx.dirY, range, 45.0f, [&](Enemy &enemy) {
            sys.damageEnemy(selfId, enemy, 15.0f,
                            DamageFlag::Basic | DamageFlag::Melee);
          });
      if (++self.kitCounter[0] >= COMBO_LENGTH) {
        self.kitCounter[0] = 0;
        sys.applyToPlayer(self, EffectType::Haste, 1, selfId);
        self.cooldownMs[3] = 0.0f;
      }
    } else if (slot == 1) {
      // Uppercuts (channel): 5, 6, 5, 6... The lead hand opens.
      const float range = 92.0f;
      bool rear = self.kitCounter[1] != 0;
      self.kitCounter[1] ^= 1;
      self.castVariant =
          rear ? Arena::WadeForm::RearUppercut : Arena::WadeForm::LeadUppercut;
      // Nudge the swing to the side of the hand that threw it.
      float side = rear ? 0.25f : -0.25f;
      float dx = ctx.dirX - ctx.dirY * side;
      float dy = ctx.dirY + ctx.dirX * side;
      float d = std::sqrt(dx * dx + dy * dy);
      sys.fxSlash(self.x, self.y, dx / d, dy / d, range, 60.0f,
                  VfxTheme::Steel, self.id);
      sys.enemiesInCone(
          self.x, self.y, ctx.dirX, ctx.dirY, range, 42.0f, [&](Enemy &enemy) {
            sys.damageEnemy(selfId, enemy, 13.0f, DamageFlag::Melee);
          });
    } else if (slot == 2) {
      // Slip: off the line with the rear hand chambered.
      self.castVariant = Arena::WadeForm::SlipChamber;
      self.kitTimer[0] = SLIP_MS;
      self.intangibleMs = std::max(self.intangibleMs, SLIP_MS);
      sys.fxRing(self.x, self.y, 46.0f, VfxTheme::Steel);
    } else if (slot == 3) {
      // Roll
      sys.effects().removeEffect(selfId, false, EffectType::Slow);
      sys.effects().removeEffect(selfId, false, EffectType::Snared);
      sys.effects().removeEffect(selfId, false, EffectType::Stunned);
      float distance = ROLL_DISTANCE;
      float durationMs = ROLL_MS;
      if (sys.effects().getPlayerEffects(selfId).hasEffect(
              EffectType::Resonance)) {
        // Discharge Resonance into the roll.
        sys.effects().removeEffect(selfId, false, EffectType::Resonance);
        distance = RESONANCE_ROLL_DISTANCE;
        durationMs = RESONANCE_ROLL_MS;
        self.castVariant = Arena::WadeForm::ResonanceRoll;
        sys.fxBurst(self.x, self.y, 70.0f, VfxTheme::Steel);
      }
      sys.fxDashTrail(self.x, self.y, self.x + ctx.dirX * distance,
                      self.y + ctx.dirY * distance, VfxTheme::Steel);
      sys.dashPlayer(self, ctx.dirX, ctx.dirY, distance, durationMs, true);
    }
  }

  // Uppercuts: a new hold always opens with the lead hand.
  void channelEnd(AbilitySystem &, Player &self, int slot) override {
    if (slot == 1)
      self.kitCounter[1] = 0;
  }

  // "Plants his feet": no walking while the uppercuts are going.
  float speedMultiplier(const Player &self) const override {
    return self.chargeSlot == 1 ? 0.0f : 1.0f;
  }

  void tick(AbilitySystem &, Player &self, float dtMs) override {
    self.kitTimer[0] = std::max(0.0f, self.kitTimer[0] - dtMs);
    self.resource = static_cast<uint8_t>(self.kitCounter[0] * 85);
  }

  // Slip: struck during the window, he slips it and answers with a haymaker
  // toward whoever threw it. The punch takes a beat to land; he stays
  // planted and untouchable until it does.
  float onTakeDamage(AbilitySystem &sys, Player &self, float damage,
                     uint32_t sourceEnemyId) override {
    if (self.kitTimer[0] <= 0.0f)
      return damage;
    self.kitTimer[0] = 0.0f;
    self.cooldownMs[2] = 0.0f;

    float dirX = 1.0f, dirY = 0.0f;
    if (Enemy *attacker = sys.findEnemy(sourceEnemyId)) {
      float d = dist(self.x, self.y, attacker->x, attacker->y);
      if (d > 0.001f) {
        dirX = (attacker->x - self.x) / d;
        dirY = (attacker->y - self.y) / d;
      }
    } else {
      float d = dist(self.x, self.y, self.aimX, self.aimY);
      if (d > 0.001f) {
        dirX = (self.aimX - self.x) / d;
        dirY = (self.aimY - self.y) / d;
      }
    }

    self.intangibleMs = std::max(self.intangibleMs, HAYMAKER_WINDUP_MS + 60.0f);
    self.chargeSlot = -1;
    self.forcedVx = self.forcedVy = 0.0f;
    self.forcedGhost = false;
    self.forcedMs = HAYMAKER_WINDUP_MS;

    // Tell clients: the slip landed, here comes the haymaker, that way.
    sys.fxRing(self.x, self.y, 30.0f, VfxTheme::Steel);
    GameEventPacket cast;
    cast.kind = GameEventKind::AbilityCast;
    cast.sourceId = self.id;
    cast.x = self.x;
    cast.y = self.y;
    cast.x2 = self.x + dirX * 100.0f;
    cast.y2 = self.y + dirY * 100.0f;
    cast.value = HAYMAKER_WINDUP_MS + 200.0f;
    cast.param = 2;
    cast.extraId = Arena::WadeForm::Haymaker;
    sys.emit(cast);

    uint32_t selfId = self.id;
    AbilitySystem *s = &sys;
    s->schedule(HAYMAKER_WINDUP_MS, [s, selfId, dirX, dirY]() {
      Player *wade = s->findPlayer(selfId);
      if (!wade || !wade->isAlive())
        return;
      float x = wade->x, y = wade->y;
      s->fxCone(x, y, dirX, dirY, HAYMAKER_RANGE, 60.0f, VfxTheme::Steel);
      s->fxBeam(x, y, x + dirX * HAYMAKER_RANGE, y + dirY * HAYMAKER_RANGE,
                26.0f, 220.0f, VfxTheme::Steel);
      s->enemiesInCone(
          x, y, dirX, dirY, HAYMAKER_RANGE, 30.0f, [&](Enemy &enemy) {
            s->knockbackEnemy(enemy, x, y, 120.0f);
            s->damageEnemy(selfId, enemy, 70.0f, DamageFlag::Melee);
          });
    });
    return 0.0f;
  }
};

// ===========================================================================
// El Presidente (Playmaker). specs/autoattack-presidente-kade.md.
//   kitTarget     the foe he is holding (0 = hands free)
//   kitTimer[0]   how much longer he can hold them
//   kitTimer[1]   Abrazo de Oso cooldown (separate from Grande Cajones)
//   kitTimer[2]   Pesado: current run speed
//   kitTimer[3]   Pesado: run heading (radians)
//   kitCounter[0] Pesado: running (1) or not (0)
//   kitMode       Arena::PresidenteMode bits, mirrored for clients
// Lucha Libre is his auto-attack: he walks up and locks the foe in a
// tie-up (both slowed). Holding a foe gives Resonance and every move its
// alternate form. Pesado is a Sion-style run on W; Látigo is an Irish whip.
// ===========================================================================
class PresidenteKit : public Kit {
 public:
  static constexpr float HOLD_MS = 3800.0f;
  static constexpr float LEAP_MS = 600.0f;   // matches the forge clips
  // El Splash de Rana (empty-handed): he lies flat after the belly-flop
  // and everything he landed on is knocked airborne for exactly as long.
  static constexpr float SPLASH_RECOVER_MS = 700.0f;  // matches the forge clip

  // Lucha Libre: the tie-up.
  static constexpr float GRAB_REACH = 70.0f;      // beyond the foe's edge
  static constexpr float TIE_UP_SPEED = 0.55f;    // both shuffle along
  static constexpr float TIE_UP_REACH = 30.0f;    // foe stands this far ahead

  // Látigo: a whirl, then the Irish whip.
  static constexpr float SPIN_MS = 240.0f;
  static constexpr float SPIN_RADIUS = 120.0f;
  static constexpr float SPIN_PUSH = 120.0f;
  static constexpr float SPIN_DAMAGE = 18.0f;
  static constexpr float WHIP_SPEED = 520.0f;     // px/s, running on its feet
  static constexpr float WHIP_MAX = Arena::Tuning::PRESIDENTE_THROW_RANGE;
  static constexpr float WHIP_PAST = 40.0f;       // runs a little past a spot
  static constexpr float WHIP_STUN_MS = 1200.0f;  // the first thing it hits
  static constexpr float WHIP_HIT_DAMAGE = 30.0f;
  static constexpr float FLIP_RADIUS = 90.0f;     // the flip's landing
  static constexpr float FLIP_AIR_MS = 700.0f;
  static constexpr float FLIP_DAMAGE = 28.0f;
  static constexpr float FLIP_SELF_DAMAGE = 35.0f;

  // Pesado: the run.
  static constexpr float RUN_START_SPEED = 230.0f;
  static constexpr float RUN_MAX_SPEED = 540.0f;
  static constexpr float RUN_RAMP_MS = 1300.0f;        // to full speed
  static constexpr float RUN_RAMP_CARRY_MS = 2400.0f;  // ...under a load
  static constexpr float RUN_PICKUP_KEEP = 0.6f;       // speed kept on pick-up
  static constexpr float RUN_TURN_DEG_PER_S = 150.0f;
  static constexpr float RUN_KNOCKUP_MS = 650.0f;
  static constexpr float RUN_HIT_DAMAGE = 14.0f;
  static constexpr float RUN_REHIT_MS = 800.0f;

  // Grande Cajones: the chop.
  static constexpr float CHOP_REACH = 120.0f;     // beyond the foe's edge
  static constexpr float CHOP_PICK = 70.0f;       // cursor this near a foe

  static Enemy* held(AbilitySystem& sys, Player& self) {
    if (self.kitTarget == 0) return nullptr;
    Enemy* e = sys.findEnemy(self.kitTarget);
    if (!e || e->state == EnemyState::Dead) return nullptr;
    // Freed some other way (he went down, the grapple wore off).
    if (!sys.effects().getEnemyEffects(e->id).hasEffect(EffectType::Grappled)) {
      return nullptr;
    }
    return e;
  }

  static bool grab(AbilitySystem& sys, Player& self, Enemy& enemy,
                   bool carried) {
    sys.applyToEnemy(enemy, EffectType::Grappled, 1, self.id, HOLD_MS + 500.0f);
    if (!sys.effects().getEnemyEffects(enemy.id).hasEffect(
            EffectType::Grappled)) {
      return false;  // too big to lift (the boss)
    }
    self.kitTarget = enemy.id;
    self.kitTimer[0] = HOLD_MS;
    enemy.knockMs = 0.0f;
    enemy.tiedUp = !carried;
    enemy.heldLow = carried;
    sys.applyToPlayer(self, EffectType::Resonance, 1, self.id, HOLD_MS + 500.0f);
    return true;
  }

  static void release(AbilitySystem& sys, Player& self) {
    if (Enemy* e = sys.findEnemy(self.kitTarget)) {
      sys.effects().removeEffect(e->id, true, EffectType::Grappled);
      e->heldLow = false;
      e->tiedUp = false;
    }
    sys.effects().removeEffect(self.id, false, EffectType::Resonance);
    self.kitTarget = 0;
    self.kitTimer[0] = 0.0f;
  }

  static bool running(const Player& self) { return self.kitCounter[0] != 0; }

  // Stop the run. `endChannel`: the run ends because of another move, so
  // the W channel ends too (without its Látigo).
  static void stopRun(Player& self, bool endChannel) {
    self.kitCounter[0] = 0;
    self.kitTimer[2] = 0.0f;
    self.kitAnchored = false;
    self.vx = self.vy = 0.0f;
    if (endChannel && self.chargeSlot == 1) {
      self.chargeSlot = -1;
      self.chargeMs = 0.0f;
    }
  }

  // Leap toward (x, y); `land` runs where he comes down.
  static void leap(AbilitySystem& sys, Player& self, float x, float y,
                   float durationMs, std::function<void(Player&)> land) {
    float dx = x - self.x, dy = y - self.y;
    float d = std::sqrt(dx * dx + dy * dy);
    if (d > 1.0f) {
      sys.dashPlayer(self, dx / d, dy / d, d, durationMs, true);
    } else {
      self.forcedVx = self.forcedVy = 0.0f;
      self.forcedMs = durationMs;
    }
    uint32_t id = self.id;
    AbilitySystem* s = &sys;
    s->schedule(durationMs, [s, id, land]() {
      if (Player* p = s->findPlayer(id)) {
        if (p->isAlive()) land(*p);
      }
    });
  }

  // airMs > 0: knock everything hit airborne for that long instead of
  // Stunning it.
  static void slam(AbilitySystem& sys, Player& self, float radius,
                   float damage, float stunMs, VfxTheme theme,
                   float airMs = 0.0f) {
    uint32_t id = self.id;
    uint32_t heldId = self.kitTarget;
    float cx = self.x, cy = self.y;
    sys.fxBurst(cx, cy, radius, theme);
    sys.fxRing(cx, cy, radius + 24.0f, theme);
    sys.enemiesInCircle(cx, cy, radius, [&](Enemy& enemy) {
      if (enemy.id == heldId) return;
      sys.damageEnemy(id, enemy, damage, DamageFlag::Explosion);
      if (Enemy* still = sys.findEnemy(enemy.id)) {
        if (airMs > 0.0f) {
          sys.knockUpEnemy(*still, airMs);
        } else {
          sys.applyToEnemy(*still, EffectType::Stunned, 1, id, stunMs);
        }
        sys.knockbackEnemy(*still, cx, cy, 40.0f);
      }
    });
  }

  // The thrown foe has stopped (it hit something, or reached the spot): it
  // flips forward and lands, knocking up everyone around it except
  // `struck`, the first thing it hit (Stunned already).
  static void whipLand(AbilitySystem& sys, uint32_t selfId, uint32_t foeId,
                       uint32_t struck) {
    Enemy* foe = sys.findEnemy(foeId);
    if (!foe || foe->state == EnemyState::Dead) return;
    foe->knockMs = 0.0f;
    float lx = foe->x, ly = foe->y;
    sys.fxBurst(lx, ly, FLIP_RADIUS, VfxTheme::Holy);
    sys.fxRing(lx, ly, FLIP_RADIUS + 20.0f, VfxTheme::Holy);
    sys.knockUpEnemy(*foe, FLIP_AIR_MS * 0.6f);  // the flip itself
    if (Enemy* f = sys.findEnemy(foeId)) {
      sys.damageEnemy(selfId, *f, FLIP_SELF_DAMAGE, DamageFlag::Explosion);
    }
    sys.enemiesInCircle(lx, ly, FLIP_RADIUS, [&](Enemy& other) {
      if (other.id == foeId || other.id == struck) return;
      uint32_t oid = other.id;
      sys.damageEnemy(selfId, other, FLIP_DAMAGE, DamageFlag::Explosion);
      if (Enemy* still = sys.findEnemy(oid)) {
        sys.knockUpEnemy(*still, FLIP_AIR_MS);
      }
    });
  }

  // One tick of the Irish whip: has the runner hit anything yet?
  static void whipStep(AbilitySystem* sys, uint32_t selfId, uint32_t foeId,
                       float msLeft) {
    Enemy* foe = sys->findEnemy(foeId);
    if (!foe || foe->state == EnemyState::Dead) return;
    Enemy* hit = nullptr;
    float best = 1e9f;
    sys->enemiesInCircle(foe->x, foe->y, foe->radius + 6.0f, [&](Enemy& other) {
      if (other.id == foeId) return;
      float d = dist(foe->x, foe->y, other.x, other.y);
      if (d < best) {
        best = d;
        hit = &other;
      }
    });
    if (hit) {
      uint32_t struck = hit->id;
      sys->damageEnemy(selfId, *hit, WHIP_HIT_DAMAGE, DamageFlag::Melee);
      if (Enemy* still = sys->findEnemy(struck)) {
        sys->applyToEnemy(*still, EffectType::Stunned, 1, selfId, WHIP_STUN_MS);
      }
      whipLand(*sys, selfId, foeId, struck);
      return;
    }
    if (msLeft <= 0.0f) {
      whipLand(*sys, selfId, foeId, 0);
      return;
    }
    const float tick = 1000.0f / 60.0f;
    sys->schedule(tick, [sys, selfId, foeId, msLeft, tick]() {
      whipStep(sys, selfId, foeId, msLeft - tick);
    });
  }

  // Látigo: whirl with the foe (knocking everyone near away), then whip it
  // toward (aimX, aimY). The spot is only a heading and a distance: it runs
  // until it hits something or has gone that far.
  static void latigo(AbilitySystem& sys, Player& self, float aimX,
                     float aimY) {
    Enemy* foe = held(sys, self);
    if (!foe) return;
    if (running(self)) stopRun(self, true);
    const uint32_t selfId = self.id, foeId = foe->id;
    float dx = aimX - self.x, dy = aimY - self.y;
    float d = std::sqrt(dx * dx + dy * dy);
    if (d < 1.0f) {
      float h = self.kitTimer[3];
      dx = std::cos(h);
      dy = std::sin(h);
      d = WHIP_MAX - WHIP_PAST;
    } else {
      dx /= d;
      dy /= d;
    }
    const float distance = std::min(WHIP_MAX, d + WHIP_PAST);
    self.castVariant = 1;  // Látigo (clients: the whirl, then the whip)
    sys.fxRing(self.x, self.y, SPIN_RADIUS, VfxTheme::Holy);
    sys.fxSlash(self.x, self.y, dx, dy, SPIN_RADIUS, 340.0f, VfxTheme::Holy,
                selfId);
    sys.enemiesInCircle(self.x, self.y, SPIN_RADIUS, [&](Enemy& enemy) {
      if (enemy.id == foeId) return;
      sys.knockbackEnemy(enemy, self.x, self.y, SPIN_PUSH);
      sys.damageEnemy(selfId, enemy, SPIN_DAMAGE);
    });
    self.kitTimer[0] = std::max(self.kitTimer[0], SPIN_MS + 100.0f);
    self.actionLockMs = std::max(self.actionLockMs, SPIN_MS);
    AbilitySystem* s = &sys;
    sys.schedule(SPIN_MS, [s, selfId, foeId, dx, dy, distance]() {
      Player* me = s->findPlayer(selfId);
      if (!me || me->kitTarget != foeId) return;
      Enemy* thrown = held(*s, *me);
      if (!thrown) return;
      release(*s, *me);
      thrown->x = me->x + dx * 30.0f;
      thrown->y = me->y + dy * 30.0f;
      float runMs = distance / WHIP_SPEED * 1000.0f;
      s->enemySystem().pushEnemy(*thrown, dx, dy, distance, runMs);
      s->noteDisplaced(*thrown);
      s->fxDashTrail(thrown->x, thrown->y, thrown->x + dx * distance,
                     thrown->y + dy * distance, VfxTheme::Holy);
      whipStep(s, selfId, foeId, runMs);
    });
  }

  // Grande Cajones' target: the enemy nearest the cursor, else the one he
  // is attacking, within reach.
  static Enemy* chopTarget(AbilitySystem& sys, const Player& self) {
    Enemy* best = nullptr;
    float bestD = CHOP_PICK;
    sys.enemiesInCircle(self.aimX, self.aimY, CHOP_PICK, [&](Enemy& enemy) {
      float d = dist(enemy.x, enemy.y, self.aimX, self.aimY) - enemy.radius;
      if (d < bestD && enemy.id != self.kitTarget) {
        bestD = d;
        best = &enemy;
      }
    });
    if (!best && self.attackTargetId != 0 &&
        (self.controlFlags & ControlFlags::TargetMirror) == 0) {
      best = sys.findEnemy(self.attackTargetId);
    }
    if (!best || best->state == EnemyState::Dead) return nullptr;
    if (dist(self.x, self.y, best->x, best->y) - best->radius > CHOP_REACH) {
      return nullptr;
    }
    return best;
  }

  bool canCast(AbilitySystem& sys, const Player& self, int slot) override {
    if (slot == 2 && self.kitTarget == 0 && !chopTarget(sys, self)) {
      // Nobody to chop: say so, and keep the cooldown.
      GameEventPacket denied;
      denied.kind = GameEventKind::CannotCast;
      denied.sourceId = self.id;
      denied.x = self.x;
      denied.y = self.y;
      denied.param = static_cast<uint8_t>(slot);
      sys.emit(denied);
      return false;
    }
    return true;
  }

  // Running, he can still throw (RMB, attack-move) and Rana Bomba.
  bool castsDuringChannel(const Player& self, int channelSlot,
                          int slot) const override {
    (void)self;
    return channelSlot == 1 && (slot == 0 || slot == 3);
  }

  // Látigo thrown outside an auto-attack's cast (attack-move, letting go
  // of W): tell clients, as a cast would, so it animates and sounds.
  static void announceLatigo(AbilitySystem& sys, Player& self, float aimX,
                             float aimY) {
    GameEventPacket cast;
    cast.kind = GameEventKind::AbilityCast;
    cast.sourceId = self.id;
    cast.x = self.x;
    cast.y = self.y;
    cast.x2 = aimX;
    cast.y2 = aimY;
    cast.value = 180.0f;
    cast.param = 0;
    cast.extraId = 1;
    sys.emit(cast);
  }

  // Attack-move while holding: throw the foe at the spot.
  void primaryPress(AbilityContext& ctx) override {
    if (!held(ctx.sys, ctx.self)) return;
    announceLatigo(ctx.sys, ctx.self, ctx.aimX, ctx.aimY);
    latigo(ctx.sys, ctx.self, ctx.aimX, ctx.aimY);
  }

  void cast(AbilityContext& ctx, int slot) override {
    AbilitySystem& sys = ctx.sys;
    Player& self = ctx.self;
    uint32_t selfId = self.id;
    Enemy* foe = held(sys, self);

    if (slot == 0) {
      if (foe) {
        // Látigo at the enemy he attacked.
        latigo(sys, self, ctx.aimX, ctx.aimY);
        return;
      }
      // Lucha Libre: lock the enemy he walked up to in a tie-up.
      Enemy* target = self.castTargetId && !self.castTargetIsMirror
                          ? sys.findEnemy(self.castTargetId)
                          : nullptr;
      if (target && dist(self.x, self.y, target->x, target->y) - target->radius >
                        GRAB_REACH) {
        target = nullptr;
      }
      sys.fxSlash(self.x, self.y, ctx.dirX, ctx.dirY, 100.0f, 90.0f,
                  VfxTheme::Holy, self.id);
      if (target) {
        uint32_t id = target->id;
        sys.damageEnemy(selfId, *target, 10.0f, DamageFlag::Basic |
                                                    DamageFlag::Melee);
        if (Enemy* still = sys.findEnemy(id)) grab(sys, self, *still, false);
      }
    } else if (slot == 1) {
      // Pesado: start the run (its steering is in tick). Holding a foe from
      // Lucha Libre, he picks them up first.
      if (foe) {
        foe->tiedUp = false;
        foe->heldLow = true;
      }
      self.kitCounter[0] = 1;
      self.kitTimer[2] = RUN_START_SPEED;
      self.kitTimer[3] = std::atan2(ctx.dirY, ctx.dirX);
      self.kitAnchored = true;
    } else if (slot == 2) {
      if (foe) {
        // Abrazo de Oso: three crushing squeezes, then drop them stunned.
        if (self.kitTimer[1] > 0.0f) return;
        self.kitTimer[1] = 7000.0f;
        self.cooldownMs[2] = std::max(0.0f, self.cooldownMs[2] - 9000.0f);
        self.kitTimer[0] = std::max(self.kitTimer[0], 1200.0f);
        foe->heldLow = true;  // brought up to chest height for the hug
        foe->tiedUp = false;
        AbilitySystem* s = &sys;
        for (int i = 0; i < 3; i++) {
          sys.schedule(180.0f + i * 230.0f, [s, selfId, i]() {
            Player* p = s->findPlayer(selfId);
            if (!p) return;
            Enemy* victim = held(*s, *p);
            if (!victim) return;
            uint32_t vid = victim->id;
            s->fxBurst(victim->x, victim->y, 34.0f, VfxTheme::Blood);
            s->damageEnemy(selfId, *victim, 24.0f, DamageFlag::Melee);
            if (i == 2) {
              if (Enemy* still = s->findEnemy(vid)) {
                release(*s, *p);
                s->applyToEnemy(*still, EffectType::Stunned, 1, selfId, 2000.0f);
              }
            }
          });
        }
        return;
      }
      // Grande Cajones: a chest chop that slaps the buffs off one enemy.
      Enemy* target = chopTarget(sys, self);
      if (!target) return;  // canCast refused it already
      float cdx = target->x - self.x, cdy = target->y - self.y;
      float cd = std::max(1.0f, std::sqrt(cdx * cdx + cdy * cdy));
      sys.fxSlash(self.x, self.y, cdx / cd, cdy / cd, cd + target->radius,
                  50.0f, VfxTheme::Holy, self.id);
      sys.fxBurst(target->x, target->y, 26.0f, VfxTheme::Holy);
      uint32_t tid = target->id;
      sys.effects().mutableEffects(tid, true).removeAllBuffs();
      sys.damageEnemy(selfId, *target, 12.0f, DamageFlag::Melee);
      if (Enemy* still = sys.findEnemy(tid)) {
        sys.applyToEnemy(*still, EffectType::Vulnerable, 2, selfId);
        sys.applyToEnemy(*still, EffectType::Weakened, 1, selfId);
      }
      sys.applyToPlayer(self, EffectType::Fortified, 2, selfId, 4000.0f);
    } else if (slot == 3) {
      if (running(self)) stopRun(self, true);
      // El Splash de Rana / Grande Rana Bomba: leap to the cursor.
      float x, y;
      aimPoint(ctx, 460.0f, x, y);
      bool carrying = foe != nullptr;
      float radius = carrying ? 150.0f : 110.0f;
      sys.fxTelegraphCircle(x, y, radius, LEAP_MS, VfxTheme::Holy);
      if (carrying) self.kitTimer[0] = std::max(self.kitTimer[0], LEAP_MS + 200.0f);
      leap(sys, self, x, y, LEAP_MS, [&sys, carrying, radius](Player& p) {
        slam(sys, p, radius, carrying ? 45.0f : 30.0f, carrying ? 900.0f : 600.0f,
             carrying ? VfxTheme::Fire : VfxTheme::Holy,
             carrying ? 0.0f : SPLASH_RECOVER_MS);
        if (!carrying) {
          // Flat on the floor: he cannot move or act until he is up.
          p.forcedVx = p.forcedVy = 0.0f;
          p.forcedMs = SPLASH_RECOVER_MS;
          return;
        }
        if (Enemy* victim = held(sys, p)) {
          uint32_t vid = victim->id;
          release(sys, p);
          if (Enemy* v = sys.findEnemy(vid)) {
            sys.damageEnemy(p.id, *v, 80.0f, DamageFlag::Explosion);
            if (Enemy* still = sys.findEnemy(vid)) {
              sys.applyToEnemy(*still, EffectType::Stunned, 1, p.id, 1500.0f);
            }
          }
        }
      });
    }
  }

  // W let go: the run ends; carrying, it ends in a Látigo straight ahead.
  void channelEnd(AbilitySystem& sys, Player& self, int slot) override {
    if (slot != 1) return;
    bool wasRunning = running(self);
    float h = self.kitTimer[3];
    stopRun(self, false);
    if (wasRunning && held(sys, self)) {
      float ax = self.x + std::cos(h) * (WHIP_MAX - WHIP_PAST);
      float ay = self.y + std::sin(h) * (WHIP_MAX - WHIP_PAST);
      announceLatigo(sys, self, ax, ay);
      latigo(sys, self, ax, ay);
    }
  }

  bool canRecast(const Player& self, int slot) const override {
    // Abrazo de Oso has its own cooldown, separate from Grande Cajones.
    return slot == 2 && self.kitTarget != 0 && self.kitTimer[1] <= 0.0f;
  }

  void tick(AbilitySystem& sys, Player& self, float dtMs) override {
    self.kitTimer[1] = std::max(0.0f, self.kitTimer[1] - dtMs);
    if (running(self) && (self.chargeSlot != 1 || self.isDead() ||
                          self.forcedMs > 0.0f)) {
      stopRun(self, false);  // interrupted (stunned, downed, knocked)
    }
    if (running(self)) run(sys, self, dtMs);

    Enemy* foe = held(sys, self);
    if (!foe) {
      if (self.kitTarget != 0) release(sys, self);
      self.resource = 0;
    } else {
      self.kitTimer[0] -= dtMs;
      if (self.kitTimer[0] <= 0.0f) {
        // They wriggle free.
        release(sys, self);
        self.resource = 0;
        foe = nullptr;
      }
    }
    uint8_t mode = 0;
    if (running(self)) mode |= Arena::PresidenteMode::Running;
    if (foe && foe->heldLow) mode |= Arena::PresidenteMode::Carrying;
    self.kitMode = mode;
    if (!foe) return;
    self.resource = 255;
    // Keep the foe in front: standing in the tie-up (facing the way he
    // walks, else the cursor), or carried at his chest on the run.
    float fx, fy;
    if (running(self)) {
      fx = std::cos(self.kitTimer[3]);
      fy = std::sin(self.kitTimer[3]);
    } else {
      float vx = self.vx, vy = self.vy;
      float sp = std::sqrt(vx * vx + vy * vy);
      float dx = self.aimX - self.x, dy = self.aimY - self.y;
      float d = std::sqrt(dx * dx + dy * dy);
      if (sp > 10.0f) {
        fx = vx / sp;
        fy = vy / sp;
      } else {
        fx = d > 1.0f ? dx / d : 0.0f;
        fy = d > 1.0f ? dy / d : 1.0f;
      }
    }
    float reach = foe->tiedUp ? TIE_UP_REACH : (foe->heldLow ? 26.0f : 14.0f);
    foe->x = self.x + fx * reach;
    foe->y = self.y + fy * reach + 2.0f;
    foe->vx = foe->vy = 0.0f;
    foe->knockMs = 0.0f;
  }

  float speedMultiplier(const Player& self) const override {
    return self.kitTarget != 0 ? TIE_UP_SPEED : 1.0f;
  }

  void onRoundStart(Player& self) override {
    self.kitTarget = 0;
    self.kitTimer[0] = self.kitTimer[1] = 0.0f;
    stopRun(self, true);
    self.kitMode = 0;
  }

 private:
  // When each enemy was last run through, per runner.
  std::unordered_map<uint64_t, float> lastRunHit;

  // One tick of Pesado: steer toward the cursor, speed up, move, and see
  // what he runs into.
  void run(AbilitySystem& sys, Player& self, float dtMs) {
    self.kitAnchored = true;
    Enemy* foe = held(sys, self);
    if (foe) {
      foe->tiedUp = false;
      foe->heldLow = true;
    }
    // Turn toward the cursor at a rate a player can read (Sion's run).
    float want = std::atan2(self.aimY - self.y, self.aimX - self.x);
    if (dist(self.x, self.y, self.aimX, self.aimY) > 8.0f) {
      float diff = want - self.kitTimer[3];
      while (diff > 3.14159265f) diff -= 6.2831853f;
      while (diff < -3.14159265f) diff += 6.2831853f;
      float step = RUN_TURN_DEG_PER_S * 3.14159265f / 180.0f * dtMs / 1000.0f;
      self.kitTimer[3] += std::max(-step, std::min(step, diff));
    }
    // Build up speed; slower under a load.
    float ramp = foe ? RUN_RAMP_CARRY_MS : RUN_RAMP_MS;
    float accel = (RUN_MAX_SPEED - RUN_START_SPEED) / ramp;
    self.kitTimer[2] = std::min(RUN_MAX_SPEED, self.kitTimer[2] + accel * dtMs);
    float speed = self.kitTimer[2];
    float hx = std::cos(self.kitTimer[3]), hy = std::sin(self.kitTimer[3]);
    float oldX = self.x, oldY = self.y;
    float newX = self.x + hx * speed * dtMs / 1000.0f;
    float newY = self.y + hy * speed * dtMs / 1000.0f;
    if (const CollisionSystem* c = sys.collisionSystem()) {
      c->checkMovement(oldX, oldY, newX, newY, Config::Player::RADIUS);
    }
    sys.clampToWorld(newX, newY);
    self.x = newX;
    self.y = newY;
    self.vx = hx * speed;
    self.vy = hy * speed;

    // Who is in the way.
    const float now = sys.nowMs();
    const uint32_t heldId = self.kitTarget;
    Enemy* first = nullptr;
    float firstD = 1e9f;
    sys.enemiesInCircle(self.x + hx * 12.0f, self.y + hy * 12.0f,
                        Arena::Tuning::PLAYER_RADIUS + 6.0f, [&](Enemy& e) {
      if (e.id == heldId) return;
      float d = dist(self.x, self.y, e.x, e.y);
      if (d < firstD) {
        firstD = d;
        first = &e;
      }
    });
    if (!first) return;
    if (!foe) {
      // Empty-handed: scoop up the first one (and lose some speed).
      uint32_t id = first->id;
      sys.damageEnemy(self.id, *first, RUN_HIT_DAMAGE, DamageFlag::Melee);
      if (Enemy* still = sys.findEnemy(id)) {
        if (grab(sys, self, *still, true)) self.kitTimer[2] *= RUN_PICKUP_KEEP;
      }
      return;
    }
    // Carrying: everyone in the way is knocked up, each once in a while.
    sys.enemiesInCircle(self.x + hx * 12.0f, self.y + hy * 12.0f,
                        Arena::Tuning::PLAYER_RADIUS + 6.0f, [&](Enemy& e) {
      if (e.id == heldId) return;
      uint64_t key = (static_cast<uint64_t>(self.id) << 32) | e.id;
      auto it = lastRunHit.find(key);
      if (it != lastRunHit.end() && now - it->second < RUN_REHIT_MS) return;
      lastRunHit[key] = now;
      uint32_t eid = e.id;
      sys.damageEnemy(self.id, e, RUN_HIT_DAMAGE, DamageFlag::Melee);
      if (Enemy* still = sys.findEnemy(eid)) {
        sys.knockUpEnemy(*still, RUN_KNOCKUP_MS);
        float side = ((still->x - self.x) * -hy + (still->y - self.y) * hx) >= 0
                         ? 1.0f : -1.0f;
        sys.knockbackEnemy(*still, self.x - hy * side * 10.0f,
                           self.y + hx * side * 10.0f, 50.0f);
      }
    });
  }
};

bool milesPossesses(AbilitySystem& sys, uint32_t targetId, bool isEnemy) {
  for (const auto& [id, hero] : sys.allPlayers()) {
    if (hero.characterId == Arena::CharacterId::Miles && hero.isAlive() &&
        hero.kitAnchored &&
        (isEnemy ? hero.kitTarget : hero.linkId) == targetId) {
      return true;
    }
  }
  return false;
}

// ===========================================================================
// Nyx, the Hive Mother (Playmaker)
// A woman made of nanites who carries an old CRT on her shoulder. She sends
// her swarm out to ride a foe (Silenced: +1 Dulled, +1 Weakened a second) or
// an ally (Focused: +1 Sharpened a second), and can become a swarm herself:
// she sets the CRT down, rides a target as a cloud, then streams back to the
// CRT and lifts it onto her shoulder again.
//
// Nyx needs more state than the kit scratch slots hold, so it lives here,
// keyed by player id. What clients draw is mirrored into Player::kitX/kitY
// (the swarm), propX/propY (the CRT) and kitMode (Arena::NyxMode).
//
// ===========================================================================
class NyxKit : public Kit {
 public:
  // The swarm (LMB, passive)
  static constexpr float SWARM_REACH = 560.0f;   // how far LMB sends it
  static constexpr float SWARM_SPEED = 900.0f;   // px/s
  static constexpr float SWARM_RADIUS = 60.0f;   // enemies inside gain Slow
  static constexpr float SWARM_PICK = 70.0f;     // cursor to body, to attach
  static constexpr float SWARM_LEASH = 760.0f;   // farther from Nyx: it returns
  static constexpr float PULSE_MS = 1000.0f;     // stacks once a second
  static constexpr float HOLD_MS = 1400.0f;      // Silenced/Focused while held
  static constexpr float HOME_DIST = 24.0f;      // closer counts as with Nyx
  // Plague Bringer (RMB)
  static constexpr float PLAGUE_RADIUS_MIN = 150.0f;
  static constexpr float PLAGUE_RADIUS_MAX = 260.0f;
  static constexpr int CONTAMINATE_COUNT = 3;
  // Become the Swarm (Shift)
  static constexpr float FORM_REACH = 460.0f;
  static constexpr float DROP_MS = 280.0f;       // setting the CRT down
  static constexpr float CLOUD_SPEED = 1500.0f;  // px/s as a cloud
  static constexpr float REFORM_MS = 450.0f;     // lifting the CRT back up
  static constexpr float SHARE = 0.5f;           // of damage to her ride

  struct State {
    // The swarm
    uint8_t swarm = Arena::NyxMode::SwarmHome;
    float sx = 0.0f, sy = 0.0f;        // where it is
    float destX = 0.0f, destY = 0.0f;  // where it is flying (a point)
    uint32_t swarmTarget = 0;          // who it flies to or rides
    bool swarmOnEnemy = false;
    float swarmPulse = 0.0f;
    std::vector<uint32_t> inside;  // enemies inside it now (Slow on entry)
    // Nyx herself
    uint8_t self = Arena::NyxMode::Body;
    uint32_t rideTarget = 0;
    bool rideOnEnemy = false;
    float ridePulse = 0.0f;
    float timerMs = 0.0f;  // Dropping / Reforming
    float crtX = 0.0f, crtY = 0.0f;
  };

  void cast(AbilityContext& ctx, int slot) override {
    switch (slot) {
      case 0:
        sendSwarm(ctx);
        break;
      case 1:
        plagueBringer(ctx);
        break;
      case 2:
        naniteCloud(ctx);
        break;
      case 3:
        becomeSwarm(ctx);
        break;
      default:
        assert(false && "Nyx has four kit slots");
    }
  }

  bool canCast(AbilitySystem& sys, const Player& self, int slot) override {
    const State* s = find(self.id);
    uint8_t form = s ? s->self : Arena::NyxMode::Body;
    // Mid-transformation she is neither a body nor a swarm: no casting.
    if (form == Arena::NyxMode::Dropping || form == Arena::NyxMode::Homing ||
        form == Arena::NyxMode::Reforming) {
      return false;
    }
    if (slot == 2) {
      if (s && (riding(*s) || swarmAttached(*s))) return true;
      sys.fxRing(self.x, self.y, 60.0f, VfxTheme::Neutral);
      return false;
    }
    if (slot == 3) {
      if (form != Arena::NyxMode::Body) return true;  // detach
      bool enemy = false;
      if (pickTarget(sys, self, self.aimX, self.aimY, FORM_REACH, enemy)) {
        return true;
      }
      sys.fxRing(self.x, self.y, FORM_REACH, VfxTheme::Neutral);
      return false;
    }
    return true;
  }

  bool canRecast(const Player& self, int slot) const override {
    if (slot != 3) return false;
    const State* s = find(self.id);
    return s && (s->self == Arena::NyxMode::Flying || riding(*s));
  }

  void tick(AbilitySystem& sys, Player& self, float dtMs) override {
    State& s = state(self);
    tickSelf(sys, self, s, dtMs);
    tickSwarm(sys, self, s, dtMs);
    mirror(self, s);
  }

  // Riding a target, she cannot be hit herself; she takes her share of what
  // hits the target instead (onCreatureDamaged).
  float onTakeDamage(AbilitySystem&, Player& self, float damage,
                     uint32_t) override {
    const State* s = find(self.id);
    if (s && riding(*s) && !takingShare) return 0.0f;
    return damage;
  }

  float onCreatureDamaged(AbilitySystem& sys, Player& self, bool isEnemy,
                          uint32_t targetId, float damage) override {
    const State* s = find(self.id);
    if (!s || !riding(*s) || s->rideTarget != targetId ||
        s->rideOnEnemy != isEnemy) {
      return damage;
    }
    float share = damage * SHARE;
    takingShare = true;
    sys.damagePlayer(self, share, 0, DamageFlag::Proc);
    takingShare = false;
    // An ally is spared her share; a foe still takes all of it.
    return isEnemy ? damage : damage - share;
  }

  // She falls beside her CRT, whatever she was riding.
  bool onLethal(AbilitySystem&, Player& self) override {
    State& s = state(self);
    if (s.self != Arena::NyxMode::Body) {
      self.x = s.crtX;
      self.y = s.crtY;
    }
    s.self = Arena::NyxMode::Body;
    s.rideTarget = 0;
    s.swarm = Arena::NyxMode::SwarmHome;
    s.swarmTarget = 0;
    self.kitAnchored = false;
    mirror(self, s);
    return false;
  }

  // All abilities radiate from Nyx and from her swarm, core ones included:
  // an area core goes off again where the swarm is.
  void onCoreCast(AbilityContext& ctx) override {
    Player& self = ctx.self;
    const State* s = find(self.id);
    if (!s || !swarmAway(*s, self)) return;
    // The same offset from the swarm as the cast has from Nyx.
    float cx = 0.0f, cy = 0.0f;
    Infusions::coreCentre(self, ctx.aimX, ctx.aimY, cx, cy);
    AbilityContext echo = ctx;
    echo.aimX = s->sx + (cx - self.x);
    echo.aimY = s->sy + (cy - self.y);
    float x = self.x, y = self.y;
    self.x = s->sx;
    self.y = s->sy;
    Infusions::castCore(echo, true);
    self.x = x;
    self.y = y;
  }

  void onRoundStart(Player& self) override { states.erase(self.id); }

 private:
  std::unordered_map<uint32_t, State> states;
  bool takingShare = false;

  const State* find(uint32_t id) const {
    auto it = states.find(id);
    return it == states.end() ? nullptr : &it->second;
  }

  State& state(Player& self) {
    auto it = states.find(self.id);
    if (it == states.end()) {
      State fresh;
      fresh.sx = self.x;
      fresh.sy = self.y;
      it = states.emplace(self.id, fresh).first;
    }
    return it->second;
  }

  static bool riding(const State& s) {
    return s.self == Arena::NyxMode::OnEnemy || s.self == Arena::NyxMode::OnAlly;
  }
  static bool swarmAttached(const State& s) {
    return s.swarm == Arena::NyxMode::SwarmOnEnemy ||
           s.swarm == Arena::NyxMode::SwarmOnAlly;
  }
  static bool swarmAway(const State& s, const Player& self) {
    return s.swarm != Arena::NyxMode::SwarmHome &&
           dist(s.sx, s.sy, self.x, self.y) > HOME_DIST;
  }

  // The enemy or ally (not Nyx) whose body is nearest (x, y), within
  // SWARM_PICK of it and `reach` of Nyx. Returns its id; 0 for none.
  static uint32_t pickTarget(AbilitySystem& sys, const Player& self, float x,
                             float y, float reach, bool& isEnemy) {
    uint32_t best = 0;
    float bestD = 1e9f;
    sys.enemiesInCircle(x, y, SWARM_PICK + 80.0f, [&](Enemy& enemy) {
      float d = dist(enemy.x, enemy.y, x, y) - enemy.radius;
      if (d > SWARM_PICK || d >= bestD) return;
      if (dist(enemy.x, enemy.y, self.x, self.y) > reach + enemy.radius) return;
      best = enemy.id;
      bestD = d;
      isEnemy = true;
    });
    for (auto& [id, ally] : sys.allPlayers()) {
      if (id == self.id || !ally.isAlive() || ally.characterId == 0) continue;
      float d = dist(ally.x, ally.y, x, y) - Arena::Tuning::PLAYER_RADIUS;
      if (d > SWARM_PICK || d >= bestD) continue;
      if (dist(ally.x, ally.y, self.x, self.y) > reach) continue;
      best = id;
      bestD = d;
      isEnemy = false;
    }
    return best;
  }

  // Where a creature stands; false if it is gone or dead.
  static bool bodyAt(AbilitySystem& sys, uint32_t id, bool isEnemy, float& x,
                     float& y) {
    if (isEnemy) {
      Enemy* enemy = sys.findEnemy(id);
      if (!enemy || enemy->state == EnemyState::Dead) return false;
      x = enemy->x;
      y = enemy->y;
      return true;
    }
    Player* ally = sys.findPlayer(id);
    if (!ally || !ally->isAlive()) return false;
    x = ally->x;
    y = ally->y;
    return true;
  }

  // Step (x, y) toward (tx, ty); true on arrival.
  static bool moveToward(float& x, float& y, float tx, float ty, float speed,
                         float dtMs) {
    float d = dist(x, y, tx, ty);
    float step = speed * dtMs / 1000.0f;
    if (d <= step) {
      x = tx;
      y = ty;
      return true;
    }
    x += (tx - x) / d * step;
    y += (ty - y) / d * step;
    return false;
  }

  // Hive Mother on one host. Once a second: Silenced (enemy) or Focused
  // (ally), whose own secondaries add the Dulled and Weakened or the
  // Sharpened. False once the host has been cleansed or purged of it,
  // which sends the swarm home.
  static bool holdHost(AbilitySystem& sys, uint32_t nyxId, uint32_t hostId,
                       bool isEnemy, float& pulse, float dtMs) {
    EffectType hold = isEnemy ? EffectType::Silenced : EffectType::Focused;
    pulse += dtMs;
    if (pulse >= PULSE_MS) {
      pulse -= PULSE_MS;
      ActiveEffects& fx = sys.effects().mutableEffects(hostId, isEnemy);
      const EffectInstance* had = fx.findEffect(hold);
      float before = had ? had->remainingDuration : 0.0f;
      if (isEnemy) {
        if (Enemy* enemy = sys.findEnemy(hostId)) {
          sys.applyToEnemy(*enemy, hold, 1, nyxId, HOLD_MS);
        }
      } else if (Player* ally = sys.findPlayer(hostId)) {
        sys.applyToPlayer(*ally, hold, 1, nyxId, HOLD_MS);
      }
      // Silenced and Focused extend on reapply; the swarm only holds them,
      // it does not bank time.
      ActiveEffects& after = sys.effects().mutableEffects(hostId, isEnemy);
      if (EffectInstance* held = after.findEffect(hold)) {
        held->remainingDuration = std::max(before, HOLD_MS);
      }
    }
    return sys.effects().mutableEffects(hostId, isEnemy).hasEffect(hold);
  }

  // ---- Nyx herself ---------------------------------------------------------

  void tickSelf(AbilitySystem& sys, Player& self, State& s, float dtMs) {
    using namespace Arena::NyxMode;
    switch (s.self) {
      case Body:
        break;
      case Dropping:
        s.timerMs -= dtMs;
        if (s.timerMs <= 0.0f) {
          s.self = Flying;
          sys.fxBurst(self.x, self.y, 70.0f, VfxTheme::Nanite);
        }
        break;
      case Flying: {
        float tx, ty;
        if (!bodyAt(sys, s.rideTarget, s.rideOnEnemy, tx, ty)) {
          startHoming(s);
          break;
        }
        if (moveToward(self.x, self.y, tx, ty, CLOUD_SPEED, dtMs)) {
          s.self = s.rideOnEnemy ? OnEnemy : OnAlly;
          s.ridePulse = PULSE_MS;  // takes hold at once
        }
        break;
      }
      case OnEnemy:
      case OnAlly: {
        float tx, ty;
        if (!bodyAt(sys, s.rideTarget, s.rideOnEnemy, tx, ty) ||
            !holdHost(sys, self.id, s.rideTarget, s.rideOnEnemy, s.ridePulse,
                      dtMs)) {
          startHoming(s);
          break;
        }
        self.x = tx;
        self.y = ty;
        break;
      }
      case Homing:
        if (moveToward(self.x, self.y, s.crtX, s.crtY, CLOUD_SPEED, dtMs)) {
          s.self = Reforming;
          s.timerMs = REFORM_MS;
          sys.fxBurst(self.x, self.y, 60.0f, VfxTheme::Nanite);
        }
        break;
      case Reforming:
        s.timerMs -= dtMs;
        if (s.timerMs <= 0.0f) s.self = Body;
        break;
      default:
        assert(false && "unknown Nyx form");
    }

    self.kitAnchored = s.self != Body;
    if (s.self != Body) self.vx = self.vy = 0.0f;
    if (s.self == Dropping || s.self == Homing || s.self == Reforming) {
      self.chargeSlot = -1;  // a held Plague Bringer is lost
    }
    // A cloud is not a target. In transit she cannot be touched at all;
    // riding, she takes her share of the host's damage.
    bool cloud = s.self == Flying || s.self == Homing || riding(s);
    if (cloud) self.hiddenMs = std::max(self.hiddenMs, 100.0f);
    if (s.self == Flying || s.self == Homing) {
      self.intangibleMs = std::max(self.intangibleMs, 100.0f);
    }
  }

  static void startHoming(State& s) {
    s.self = Arena::NyxMode::Homing;
    s.rideTarget = 0;
  }

  void becomeSwarm(AbilityContext& ctx) {
    using namespace Arena::NyxMode;
    AbilitySystem& sys = ctx.sys;
    Player& self = ctx.self;
    State& s = state(self);
    if (s.self == Flying || riding(s)) {
      startHoming(s);
      sys.fxBurst(self.x, self.y, 50.0f, VfxTheme::Nanite);
      return;
    }
    assert(s.self == Body && "canCast refuses mid-transformation");
    bool enemy = false;
    uint32_t target = pickTarget(sys, self, ctx.aimX, ctx.aimY, FORM_REACH, enemy);
    assert(target != 0 && "canCast checked for a target");
    s.self = Dropping;
    s.timerMs = DROP_MS;
    s.rideTarget = target;
    s.rideOnEnemy = enemy;
    s.crtX = self.x;
    s.crtY = self.y;
    self.kitAnchored = true;
    float tx = 0.0f, ty = 0.0f;
    if (bodyAt(sys, target, enemy, tx, ty)) {
      sys.fxTether(self.x, self.y, tx, ty, DROP_MS + 200.0f, VfxTheme::Nanite);
    }
  }

  // ---- the swarm -----------------------------------------------------------

  void tickSwarm(AbilitySystem& sys, Player& self, State& s, float dtMs) {
    using namespace Arena::NyxMode;
    // Too far from Nyx (even as a cloud, she is its anchor): it comes home.
    if (s.swarm != SwarmHome && s.swarm != SwarmReturning &&
        dist(s.sx, s.sy, self.x, self.y) > SWARM_LEASH) {
      s.swarm = SwarmReturning;
      s.swarmTarget = 0;
    }
    switch (s.swarm) {
      case SwarmHome:
        s.sx = self.x;
        s.sy = self.y;
        break;
      case SwarmFlying: {
        float tx = s.destX, ty = s.destY;
        if (s.swarmTarget != 0 &&
            !bodyAt(sys, s.swarmTarget, s.swarmOnEnemy, tx, ty)) {
          // The host is gone: hang where the swarm got to.
          s.swarmTarget = 0;
          s.swarm = SwarmParked;
          break;
        }
        if (moveToward(s.sx, s.sy, tx, ty, SWARM_SPEED, dtMs)) {
          if (s.swarmTarget != 0) {
            s.swarm = s.swarmOnEnemy ? SwarmOnEnemy : SwarmOnAlly;
            s.swarmPulse = PULSE_MS;  // takes hold at once
          } else {
            s.swarm = SwarmParked;
          }
        }
        break;
      }
      case SwarmParked:
        break;
      case SwarmOnEnemy:
      case SwarmOnAlly: {
        float tx, ty;
        if (!bodyAt(sys, s.swarmTarget, s.swarmOnEnemy, tx, ty) ||
            !holdHost(sys, self.id, s.swarmTarget, s.swarmOnEnemy,
                      s.swarmPulse, dtMs)) {
          s.swarm = SwarmReturning;
          s.swarmTarget = 0;
          break;
        }
        s.sx = tx;
        s.sy = ty;
        break;
      }
      case SwarmReturning:
        if (moveToward(s.sx, s.sy, self.x, self.y, SWARM_SPEED * 1.3f, dtMs)) {
          s.swarm = SwarmHome;
        }
        break;
      default:
        assert(false && "unknown swarm mode");
    }

    // Enemies passing through the swarm gain +1 Slow, once per pass.
    std::vector<uint32_t> nowInside;
    if (s.swarm != SwarmHome) {
      sys.enemiesInCircle(s.sx, s.sy, SWARM_RADIUS, [&](Enemy& enemy) {
        nowInside.push_back(enemy.id);
        if (std::find(s.inside.begin(), s.inside.end(), enemy.id) ==
            s.inside.end()) {
          sys.applyToEnemy(enemy, EffectType::Slow, 1, self.id);
        }
      });
    }
    s.inside = std::move(nowInside);
  }

  void sendSwarm(AbilityContext& ctx) {
    using namespace Arena::NyxMode;
    AbilitySystem& sys = ctx.sys;
    Player& self = ctx.self;
    State& s = state(self);
    bool enemy = false;
    uint32_t target =
        pickTarget(sys, self, ctx.aimX, ctx.aimY, SWARM_REACH, enemy);
    if (s.swarm == SwarmHome) {
      s.sx = self.x;
      s.sy = self.y;
    }
    s.swarm = SwarmFlying;
    s.swarmTarget = target;
    s.swarmOnEnemy = enemy;
    aimPoint(ctx, SWARM_REACH, s.destX, s.destY);
  }

  // ---- RMB and Q -----------------------------------------------------------

  // Every enemy and ally within `radius` of Nyx or of her swarm, once each.
  void inWave(AbilitySystem& sys, const Player& self, const State& s,
              float radius, std::vector<uint32_t>& foes,
              std::vector<uint32_t>& friends) {
    auto add = [](std::vector<uint32_t>& v, uint32_t id) {
      if (std::find(v.begin(), v.end(), id) == v.end()) v.push_back(id);
    };
    std::vector<std::pair<float, float>> origins = {{self.x, self.y}};
    if (swarmAway(s, self)) origins.push_back({s.sx, s.sy});
    for (const auto& [x, y] : origins) {
      sys.fxRing(x, y, radius, VfxTheme::Nanite);
      sys.fxBurst(x, y, radius * 0.45f, VfxTheme::Nanite);
      sys.enemiesInCircle(x, y, radius, [&](Enemy& e) { add(foes, e.id); });
      sys.playersInCircle(x, y, radius, [&](Player& p) { add(friends, p.id); });
    }
  }

  void plagueBringer(AbilityContext& ctx) {
    AbilitySystem& sys = ctx.sys;
    Player& self = ctx.self;
    State& s = state(self);
    float radius = PLAGUE_RADIUS_MIN +
                   (PLAGUE_RADIUS_MAX - PLAGUE_RADIUS_MIN) * ctx.charge;
    std::vector<uint32_t> foes, friends;
    inWave(sys, self, s, radius, foes, friends);

    for (uint32_t id : foes) {
      if (Enemy* enemy = sys.findEnemy(id)) {
        sys.applyToEnemy(*enemy, EffectType::Weakened, 2, self.id);
      }
    }
    for (uint32_t id : friends) {
      if (Player* ally = sys.findPlayer(id)) {
        sys.applyToPlayer(*ally, EffectType::Empowered, 1, self.id);
      }
    }

    // Contaminate: the swarms' hosts pass their worst debuffs to every
    // enemy the wave hit. A foe keeps its own; an ally is rid of them.
    if (swarmAttached(s) &&
        !milesPossesses(sys, s.swarmTarget, s.swarmOnEnemy)) {
      contaminate(sys, self, s.swarmTarget, s.swarmOnEnemy, foes);
    }
    if (riding(s) && !milesPossesses(sys, s.rideTarget, s.rideOnEnemy) &&
        !(swarmAttached(s) && s.swarmTarget == s.rideTarget &&
          s.swarmOnEnemy == s.rideOnEnemy)) {
      contaminate(sys, self, s.rideTarget, s.rideOnEnemy, foes);
    }

    for (uint32_t id : foes) {
      if (milesPossesses(sys, id, true))
        contaminate(sys, self, id, true, foes, true);
    }
    for (uint32_t id : friends) {
      if (milesPossesses(sys, id, false))
        contaminate(sys, self, id, false, foes, true);
    }
  }

  static void contaminate(AbilitySystem& sys, const Player& self,
                          uint32_t hostId, bool hostIsEnemy,
                          const std::vector<uint32_t>& foes, bool all = false) {
    float hx, hy;
    if (!bodyAt(sys, hostId, hostIsEnemy, hx, hy)) return;
    std::vector<EffectInstance> debuffs;
    for (const EffectInstance& e :
         sys.effects().mutableEffects(hostId, hostIsEnemy).effects) {
      if (EffectRegistry::getCategory(e.type) == EffectCategory::Debuff) {
        debuffs.push_back(e);
      }
    }
    std::stable_sort(debuffs.begin(), debuffs.end(),
                     [](const EffectInstance& a, const EffectInstance& b) {
                       return a.stacks > b.stacks;
                     });
    if (!all && debuffs.size() > CONTAMINATE_COUNT)
      debuffs.resize(CONTAMINATE_COUNT);

    for (const EffectInstance& debuff : debuffs) {
      for (uint32_t id : foes) {
        if (hostIsEnemy && id == hostId) continue;
        Enemy* enemy = sys.findEnemy(id);
        if (!enemy) continue;
        int before = sys.effects().getEnemyEffects(id).getStacks(debuff.type);
        sys.applyToEnemy(*enemy, debuff.type, debuff.stacks, self.id);
        int after = sys.effects().getEnemyEffects(id).getStacks(debuff.type);
        if (after != before) {
          sys.fxEffectVerb(EffectVerb::Spread, debuff.type, id, true, enemy->x,
                           enemy->y, static_cast<float>(before),
                           static_cast<float>(after), hostId, hx, hy);
        }
      }
      if (!hostIsEnemy) sys.effects().removeEffect(hostId, false, debuff.type);
    }
  }

  void naniteCloud(AbilityContext& ctx) {
    AbilitySystem& sys = ctx.sys;
    Player& self = ctx.self;
    State& s = state(self);
    auto cloud = [&](uint32_t id, bool isEnemy) {
      if (isEnemy) {
        if (Enemy* enemy = sys.findEnemy(id)) {
          sys.applyToEnemy(*enemy, EffectType::Marked, 1, self.id);
          if (milesPossesses(sys, id, true)) {
            sys.applyToEnemy(*enemy, EffectType::Stunned, 1, self.id, 1000.0f);
          }
          sys.fxBurst(enemy->x, enemy->y, 55.0f, VfxTheme::Nanite);
        }
      } else if (Player* ally = sys.findPlayer(id)) {
        sys.applyToPlayer(*ally, EffectType::Stealth, 1, self.id);
        sys.fxBurst(ally->x, ally->y, 55.0f, VfxTheme::Nanite);
      }
    };
    if (swarmAttached(s)) cloud(s.swarmTarget, s.swarmOnEnemy);
    if (riding(s) && (s.rideTarget != s.swarmTarget || !swarmAttached(s))) {
      cloud(s.rideTarget, s.rideOnEnemy);
    }
  }

  static void mirror(Player& self, const State& s) {
    self.kitX = s.sx;
    self.kitY = s.sy;
    bool crtDown = s.self != Arena::NyxMode::Body;
    self.propX = crtDown ? s.crtX : 0.0f;
    self.propY = crtDown ? s.crtY : 0.0f;
    self.kitMode = Arena::NyxMode::pack(s.swarm, s.self);
    // The HUD meter: full while a swarm (or Nyx) rides someone.
    self.resource = swarmAttached(s) || riding(s) ? 255 : 0;
  }
};

using Effect = EffectType;

Player* aimedAlly(const AbilityContext& ctx, float range, bool includeSelf) {
  Player* ally =
      ctx.sys.nearestAlly(ctx.self, ctx.aimX, ctx.aimY, 75.0f, includeSelf);
  if (ally && dist(ctx.self.x, ctx.self.y, ally->x, ally->y) <= range)
    return ally;
  return includeSelf ? &ctx.self : nullptr;
}

Player* lowestAlly(AbilitySystem& sys, float x, float y, float radius,
                   uint32_t excluded = 0) {
  Player* lowest = nullptr;
  sys.playersInCircle(x, y, radius, [&](Player& ally) {
    if (ally.id != excluded &&
        (!lowest ||
         ally.health / ally.maxHealth < lowest->health / lowest->maxHealth)) {
      lowest = &ally;
    }
  });
  return lowest;
}

class FaganKit : public Kit {
  using Relic = Arena::FaganRelic;

 public:
  bool castsDuringChannel(const Player& self, int channel,
                          int slot) const override {
    return channel == 1 && (slot == 0 || slot == 2 || slot == 3);
  }

  bool canCast(AbilitySystem&, const Player& self, int slot) override {
    if (self.chargeSlot == 1 && (slot == 2 || slot == 3)) {
      const auto choice = slot == 2 ? Relic::Horn : Relic::LivingMetal;
      return selected(self) != choice && self.kitTimer[slot - 1] <= 0.0f;
    }
    return !(slot == 0 && self.chargeSlot == 1) &&
           (slot != 2 || selected(self) != Relic::None);
  }

  bool canRecast(const Player& self, int slot) const override {
    return (slot == 2 || slot == 3) && self.chargeSlot == 1;
  }

  void primaryPress(AbilityContext& ctx) override {
    if (ctx.self.chargeSlot == 1 && selected(ctx.self) != Relic::TimeCrystal &&
        ctx.self.kitTimer[0] <= 0.0f) {
      equip(ctx, Relic::TimeCrystal);
      ctx.self.chargeSlot = -1;
      ctx.self.cooldownMs[1] = 0.0f;
    }
  }

  void chargeTick(AbilityContext& ctx, int, float) override {
    if ((ctx.self.buttons & InputButtons::Primary) &&
        !(ctx.self.prevButtons & InputButtons::Primary))
      primaryPress(ctx);
  }

  void tick(AbilitySystem&, Player& self, float dtMs) override {
    for (int relic = 0; relic < 3; ++relic) {
      self.kitTimer[relic] = std::max(0.0f, self.kitTimer[relic] - dtMs);
    }
  }

  float speedMultiplier(const Player& self) const override {
    if (selected(self) == Relic::Horn) return 0.73f;
    if (selected(self) == Relic::LivingMetal) return 0.88f;
    return 1.0f;
  }

  float onTakeDamage(AbilitySystem&, Player& self, float damage,
                     uint32_t) override {
    return selected(self) == Relic::Horn ? damage * 0.75f : damage;
  }

  void cast(AbilityContext& ctx, int slot) override {
    auto& sys = ctx.sys;
    auto& self = ctx.self;
    const Relic relic = selected(self);
    if (slot == 1) {
      if (relic == Relic::None) {
        if (self.kitTimer[0] <= 0.0f) equip(ctx, Relic::TimeCrystal);
      } else {
        relicCharge(ctx, relic);
        self.cooldownMs[1] = 4500.0f;
      }
      return;
    }
    if (self.chargeSlot == 1 && (slot == 2 || slot == 3)) {
      equip(ctx, slot == 2 ? Relic::Horn : Relic::LivingMetal);
      self.chargeSlot = -1;
      self.cooldownMs[slot] = 0.0f;
      return;
    }
    if (slot == 2) {
      if (relic != Relic::None) releaseRelic(ctx, relic);
      return;
    }

    const bool basic = slot == 0;
    const uint32_t flags = basic ? DamageFlag::Basic : DamageFlag::None;
    const float range =
        basic ? (relic == Relic::LivingMetal ? 210.0f : 145.0f) : 260.0f;
    sys.fxCone(self.x, self.y, ctx.dirX, ctx.dirY, range, 65.0f, theme(relic));
    if (basic && relic == Relic::TimeCrystal) {
      auto* ally = autoAttackAlly(sys, self);
      if (ally) {
        sys.healPlayer(self.id, *ally, 13.0f);
        sys.applyToPlayer(*ally, Effect::Mend, 1, self.id);
        return;
      }
      if (auto* ally = lowestAlly(sys, self.x, self.y, 185.0f)) {
        sys.healPlayer(self.id, *ally, 13.0f);
        sys.applyToPlayer(*ally, Effect::Mend, 1, self.id);
      }
    }
    sys.enemiesInCone(
        self.x, self.y, ctx.dirX, ctx.dirY, range, 32.5f, [&](Enemy& enemy) {
          if (relic == Relic::LivingMetal) {
            sys.applyToEnemy(enemy, Effect::Wound, 1, self.id);
            sys.damageEnemy(self.id, enemy, basic ? 29.0f : 26.0f, flags);
          } else if (relic == Relic::Horn && basic) {
            sys.applyToEnemy(enemy, Effect::Dulled, 1, self.id);
            if (sys.effects().getEnemyEffects(enemy.id).hasEffect(
                    Effect::Confused)) {
              sys.applyToEnemy(enemy, Effect::Stunned, 1, self.id, 850.0f);
            }
            sys.damageEnemy(self.id, enemy, 9.0f, flags | DamageFlag::Melee);
          } else {
            if (relic != Relic::TimeCrystal || !basic) {
              sys.applyToEnemy(enemy, Effect::Expose, 1, self.id);
            }
            if (!basic) {
              sys.applyToEnemy(
                  enemy, relic == Relic::Horn ? Effect::Confused : Effect::Slow,
                  1, self.id);
            }
            if (!basic && relic == Relic::None) {
              sys.applyToEnemy(enemy, Effect::Stunned, 1, self.id, 850.0f);
            }
            sys.touchEnemy(self.id, enemy, flags);
          }
        });
  }

 private:
  static Relic selected(const Player& self) {
    return static_cast<Relic>(self.resource);
  }

  static VfxTheme theme(Relic relic) {
    switch (relic) {
      case Relic::TimeCrystal:
        return VfxTheme::Heal;
      case Relic::Horn:
        return VfxTheme::Wind;
      case Relic::LivingMetal:
        return VfxTheme::Steel;
      default:
        return VfxTheme::Psychic;
    }
  }

  static void equip(AbilityContext& ctx, Relic relic) {
    const Relic previous = selected(ctx.self);
    if (previous != Relic::None) {
      ctx.self.kitTimer[static_cast<uint8_t>(previous) - 1] = 8000.0f;
    }
    ctx.self.resource = static_cast<uint8_t>(relic);
    ctx.sys.fxBurst(ctx.self.x, ctx.self.y, 65.0f, theme(relic));
  }

  static void relicCharge(AbilityContext& ctx, Relic relic) {
    auto& sys = ctx.sys;
    auto& self = ctx.self;
    if (relic == Relic::LivingMetal) {
      const float reach = 240.0f + 175.0f * ctx.charge;
      const float x = self.x + ctx.dirX * reach;
      const float y = self.y + ctx.dirY * reach;
      sys.fxBeam(self.x, self.y, x, y, 50.0f, 240.0f, theme(relic));
      sys.enemiesInLine(self.x, self.y, x, y, 25.0f, [&](Enemy& enemy) {
        sys.damageEnemy(self.id, enemy, 24.0f + 38.0f * ctx.charge);
      });
      return;
    }
    const float radius = 100.0f + 135.0f * ctx.charge;
    sys.fxRing(self.x, self.y, radius, theme(relic));
    sys.playersInCircle(self.x, self.y, radius, [&](Player& ally) {
      if (relic == Relic::TimeCrystal) {
        sys.healPlayer(self.id, ally, 14.0f + 19.0f * ctx.charge);
        sys.applyToPlayer(ally, Effect::Mend, 2, self.id);
      } else {
        sys.applyToPlayer(ally, Effect::Fortified, 2, self.id);
        sys.grantShield(ally, 12.0f + 14.0f * ctx.charge, 2700.0f);
      }
    });
    if (relic == Relic::Horn) {
      sys.enemiesInCircle(self.x, self.y, radius, [&](Enemy& enemy) {
        sys.applyToEnemy(enemy, Effect::Slow, 2, self.id);
        sys.touchEnemy(self.id, enemy);
      });
    }
  }

  static void releaseRelic(AbilityContext& ctx, Relic relic) {
    auto& sys = ctx.sys;
    auto& self = ctx.self;
    if (relic == Relic::TimeCrystal) {
      sys.fxRing(self.x, self.y, 220.0f, theme(relic));
      sys.playersInCircle(self.x, self.y, 220.0f, [&](Player& ally) {
        sys.applyToPlayer(ally, Effect::Haste, 2, self.id);
        sys.applyToPlayer(ally, Effect::Unbounded, 1, self.id, 1800.0f);
      });
    } else if (relic == Relic::Horn) {
      const float x = self.x + ctx.dirX * 320.0f;
      const float y = self.y + ctx.dirY * 320.0f;
      sys.fxBeam(self.x, self.y, x, y, 115.0f, 400.0f, theme(relic));
      sys.enemiesInLine(self.x, self.y, x, y, 60.0f, [&](Enemy& enemy) {
        sys.tauntEnemy(self.id, enemy, Arena::Tuning::DEFENDER_TAUNT_MS);
        sys.damageEnemy(self.id, enemy, 17.0f);
      });
      sys.applyToPlayer(self, Effect::Guard, 3, self.id);
    } else {
      float x, y;
      aimPoint(ctx, 360.0f, x, y);
      sys.fxBurst(x, y, 105.0f, theme(relic));
      sys.enemiesInCircle(x, y, 105.0f, [&](Enemy& enemy) {
        sys.applyToEnemy(enemy, Effect::Wound, 3, self.id);
        sys.damageEnemy(self.id, enemy, 40.0f);
      });
    }
    self.kitTimer[static_cast<uint8_t>(relic) - 1] = 8000.0f;
    self.cooldownMs[1] = 0.0f;
    self.resource = 0;
  }
};

class ValthorKit : public Kit {
 public:
  void tick(AbilitySystem& sys, Player& self, float dtMs) override {
    self.kitTimer[0] = std::max(0.0f, self.kitTimer[0] - dtMs);
    if (const auto* domain = sys.findZone(self.kitTarget)) {
      sys.enemiesInCircle(
          domain->x, domain->y, domain->radius,
          [&](Enemy& enemy) { sys.tauntEnemy(self.id, enemy, 250.0f); });
    }
    if (self.kitTimer[0] > 0.0f && self.kitTimer[1] > 0.0f) {
      const float step = std::min(self.kitTimer[3], dtMs * 0.55f);
      self.propX += self.kitX * step;
      self.propY += self.kitY * step;
      self.kitTimer[3] -= step;
    } else {
      self.kitMode = 0;
    }
    if (sys.effects().getPlayerEffects(self.id).hasEffect(Effect::Vulnerable)) {
      sys.effects().removeEffect(self.id, false, Effect::Vulnerable);
      sys.applyToPlayer(self, Effect::Fortified, 1, self.id);
    }
  }

  float onAllyAttacked(AbilitySystem& sys, Player& self, Player& ally,
                       Enemy& attacker, float damage) override {
    const auto* domain = sys.findZone(self.kitTarget);
    if (domain &&
        dist(domain->x, domain->y, ally.x, ally.y) <= domain->radius) {
      sys.applyToEnemy(attacker, Effect::Vulnerable, 1, self.id);
    }

    if (damage <= 0.0f || self.kitTimer[0] <= 0.0f ||
        self.kitTimer[1] <= 0.0f) {
      return damage;
    }
    // Intercept attacks that cross the shield plane from its front.
    const float x = attacker.x - self.propX, y = attacker.y - self.propY;
    const float tx = ally.x - self.propX, ty = ally.y - self.propY;
    const float from = x * self.kitX + y * self.kitY;
    const float to = tx * self.kitX + ty * self.kitY;
    if (from <= 0.0f || to > 0.0f) return damage;
    const float t = from / (from - to);
    const float impactX = x + (tx - x) * t;
    const float impactY = y + (ty - y) * t;
    if (std::hypot(impactX, impactY) > self.kitTimer[2]) return damage;

    float absorbed = std::min(damage, self.kitTimer[1]);
    self.kitTimer[1] -= absorbed;
    sys.damageEnemy(self.id, attacker, absorbed * 0.25f, DamageFlag::Proc);
    return damage - absorbed;
  }

  void cast(AbilityContext& ctx, int slot) override {
    AbilitySystem& sys = ctx.sys;
    Player& self = ctx.self;
    const float dx = ctx.dirX;
    const float dy = ctx.dirY;
    const float charge = ctx.charge;
    if (slot == 0) {
      float x, y;
      aimPoint(ctx, 530.0f, x, y);
      if (const auto* target = sys.findEnemy(self.castTargetId)) {
        x = target->x;
        y = target->y;
      }
      sys.fxBurst(x, y, 85.0f, VfxTheme::Steel);
      sys.enemiesInCircle(x, y, 85.0f, [&](Enemy& enemy) {
        sys.damageEnemy(self.id, enemy, 10.0f, DamageFlag::Basic);
      });
      sys.playersInCircle(x, y, 120.0f, [&](Player& ally) {
        sys.grantShield(ally, 10.0f, 1500.0f);
      });
      sys.grantShield(self, 10.0f, 1500.0f);
    } else if (slot == 1) {
      float radius = 125.0f + charge * 130.0f;
      self.kitTimer[0] = 2300.0f;
      self.kitTimer[1] = 24.0f + 48.0f * charge;
      self.kitTimer[2] = radius * 0.5f;
      self.kitX = dx;
      self.kitY = dy;
      self.propX = self.x + dx * 42.0f;
      self.propY = self.y + dy * 42.0f;
      sys.fxCone(self.x, self.y, dx, dy, radius, 105.0f, VfxTheme::Steel);
      self.kitMode = 1;
      self.resource = static_cast<uint8_t>(radius);
      self.kitTimer[3] = 140.0f + 75.0f * charge;
      if (const auto* domain = sys.findZone(self.kitTarget)) {
        const float x = self.x - domain->x;
        const float y = self.y - domain->y;
        const float depth = domain->radius * domain->radius - x * x - y * y;
        if (depth >= 0.0f) {
          const float projection = x * dx + y * dy;
          const float edge =
              std::sqrt(projection * projection + depth) - projection;
          const float start = std::min(edge, 42.0f);
          self.propX = self.x + dx * start;
          self.propY = self.y + dy * start;
          self.kitTimer[3] = edge - start;
        }
      }
      sys.enemiesInCone(
          self.x, self.y, dx, dy, radius, 52.5f, [&](Enemy& enemy) {
            sys.knockbackEnemy(enemy, self.x, self.y, 55.0f + 65.0f * charge);
          });
    } else if (slot == 2) {
      sys.endZone(self.kitTarget);
      AbilitySystem::Zone domain;
      domain.ownerId = self.id;
      aimPoint(ctx, 650.0f, domain.x, domain.y);
      domain.radius = 475.0f;
      domain.lifeMs = std::numeric_limits<float>::infinity();
      domain.tickMs = 1000.0f;
      domain.theme = VfxTheme::Steel;
      domain.variant = 2;
      auto* system = &sys;
      domain.onPlayerTick = [system](AbilitySystem::Zone& zone, Player& ally) {
        if (ally.id != zone.ownerId ||
            ally.characterId != Arena::CharacterId::Valthor)
          return;
        system->applyToPlayer(ally, Effect::Fortified, 1, zone.ownerId);
        system->applyToPlayer(ally, Effect::Mend, 1, zone.ownerId);
      };
      self.kitTarget = sys.spawnZone(std::move(domain));
    } else {
      const auto* domain = sys.findZone(self.kitTarget);
      for (auto& [id, enemy] : sys.enemySystem().getEnemies()) {
        if ((domain &&
             dist(domain->x, domain->y, enemy.x, enemy.y) <= domain->radius) ||
            sys.effects().getEnemyEffects(id).hasEffect(Effect::Vulnerable)) {
          sys.applyToEnemy(enemy, Effect::Stunned, 1, self.id, 1300.0f);
        }
      }
      sys.fxRing(self.x, self.y, 200.0f, VfxTheme::Steel);
    }
  }
};

class MordrynKit : public Kit {
  static constexpr float DEMON_MS = 16000.0f;

  static void gainRage(Player& self, float amount) {
    if (self.kitTimer[1] > 0.0f) return;
    self.kitTimer[0] = std::min(100.0f, self.kitTimer[0] + amount);
    if (self.kitTimer[0] >= 100.0f) self.kitTimer[1] = DEMON_MS;
  }

 public:
  void tick(AbilitySystem& sys, Player& self, float dtMs) override {
    if (self.kitTimer[1] > 0.0f && self.kitMode == 0) {
      self.kitMode = 1;
      sys.fxBurst(self.x, self.y, 165.0f, VfxTheme::Fire);
      sys.fxRing(self.x, self.y, 205.0f, VfxTheme::Shadow);
      sys.enemiesInCircle(self.x, self.y, 165.0f, [&](Enemy& enemy) {
        sys.damageEnemy(self.id, enemy, 28.0f, DamageFlag::Proc);
      });
    }
    self.kitTimer[1] = std::max(0.0f, self.kitTimer[1] - dtMs);
    if (self.kitTimer[1] == 0.0f && self.kitMode != 0) {
      self.kitTimer[0] = 0.0f;
      self.kitMode = 0;
    }
    self.resource = self.kitTimer[1] > 0.0f
                        ? 255
                        : static_cast<uint8_t>(self.kitTimer[0] * 2.54f);
  }

  float onTakeDamage(AbilitySystem&, Player& self, float damage,
                     uint32_t) override {
    gainRage(self, damage * (self.shield > 0.0f ? 0.65f : 0.35f));
    return damage;
  }

  void onDealDamage(AbilitySystem& sys, Player& self, Enemy& enemy,
                    float damage, uint32_t flags) override {
    if ((flags & DamageFlag::Basic) && self.kitTimer[1] <= 0.0f &&
        enemy.health <= 0.0f) {
      sys.applyToPlayer(self, Effect::Stealth, 1, self.id);
    }
    if (self.kitTimer[1] > 0.0f &&
        sys.effects().getPlayerEffects(self.id).hasEffect(Effect::Haste)) {
      self.kitTimer[1] = std::min(DEMON_MS, self.kitTimer[1] + 135.0f);
    } else {
      gainRage(self, damage * 0.4f);
    }
  }

  bool canCast(AbilitySystem& sys, const Player& self, int slot) override {
    return slot != 3 || self.kitTimer[1] > 0.0f ||
           assaultTarget(sys, self, self.aimX, self.aimY);
  }

  void cast(AbilityContext& ctx, int slot) override {
    AbilitySystem& sys = ctx.sys;
    Player& self = ctx.self;
    const float dx = ctx.dirX;
    const float dy = ctx.dirY;
    const float charge = ctx.charge;
    bool demon = self.kitTimer[1] > 0.0f;
    auto theme = demon ? VfxTheme::Fire : VfxTheme::Shadow;
    if (slot == 0 || (slot == 1 && !demon)) {
      float range =
          slot == 0 ? (demon ? 168.0f : 125.0f) : 150.0f + 130.0f * charge;
      float half = slot == 0 ? (demon ? 60.0f : 33.0f) : 30.0f + 27.0f * charge;
      float power =
          slot == 0 ? (demon ? 38.0f : 24.0f) : 26.0f + 36.0f * charge;
      sys.fxSlash(self.x, self.y, dx, dy, range, half * 2.0f, theme, self.id);
      sys.enemiesInCone(self.x, self.y, dx, dy, range, half, [&](Enemy& enemy) {
        auto flags = DamageFlag::Melee |
                     (slot == 0 ? DamageFlag::Basic : DamageFlag::None);
        sys.damageEnemy(self.id, enemy, power, flags);
      });
    } else if (slot == 1) {
      float radius = 105.0f + 140.0f * charge;
      sys.fxBurst(self.x, self.y, radius, theme);
      sys.enemiesInCircle(self.x, self.y, radius, [&](Enemy& enemy) {
        sys.damageEnemy(self.id, enemy, 33.0f + 40.0f * charge);
      });
    } else if (slot == 2) {
      if (demon)
        sys.applyToPlayer(self, Effect::Haste, 2, self.id);
      else
        sys.grantShield(self, 47.0f, 3500.0f);
      sys.fxRing(self.x, self.y, 85.0f, theme);
    } else {
      float x = self.x + dx * 410.0f;
      float y = self.y + dy * 410.0f;
      if (!demon) {
        const auto* enemy = assaultTarget(sys, self, ctx.aimX, ctx.aimY);
        if (!enemy) return;
        x = enemy->x;
        y = enemy->y;
      }
      sys.clampToWorld(x, y);
      float distance = dist(self.x, self.y, x, y);
      float travel =
          demon ? std::min(145.0f, distance) : std::max(0.0f, distance - 35.0f);
      if (travel > 0.0f) {
        sys.dashPlayer(self, (x - self.x) / distance, (y - self.y) / distance,
                       travel, 200.0f, true);
      }
      sys.fxBeam(self.x, self.y, x, y, 52.0f, 230.0f, theme);
      sys.enemiesInLine(self.x, self.y, x, y, 30.0f, [&](Enemy& enemy) {
        sys.damageEnemy(self.id, enemy, demon ? 57.0f : 34.0f);
        if (!demon) gainRage(self, 4.0f);
      });
    }
  }

 private:
  static Enemy* assaultTarget(AbilitySystem& sys, const Player& self, float x,
                              float y) {
    auto* enemy = sys.nearestEnemy(x, y, 90.0f);
    if (!enemy || dist(self.x, self.y, enemy->x, enemy->y) > 285.0f)
      return nullptr;
    return enemy;
  }
};

class ElianaKit : public Kit {
 public:
  void onEnemyHit(AbilitySystem& sys, Player& self, Player&, Enemy& enemy,
                  float damage) override {
    if (dist(self.x, self.y, enemy.x, enemy.y) > 325.0f ||
        !sys.effects().getEnemyEffects(enemy.id).hasEffect(Effect::Weakened))
      return;
    float amount = damage * 0.25f;
    float overflow = amount - sys.healPlayer(self.id, self, amount);
    if (overflow <= 0.0f) return;
    float missing = 0.0f;
    sys.playersInCircle(self.x, self.y, 250.0f, [&](Player& ally) {
      if (ally.id != self.id) missing += ally.maxHealth - ally.health;
    });
    if (missing <= 0.0f) return;
    float fraction = std::min(1.0f, overflow / missing);
    sys.playersInCircle(self.x, self.y, 250.0f, [&](Player& ally) {
      if (ally.id != self.id) {
        sys.healPlayer(self.id, ally,
                       (ally.maxHealth - ally.health) * fraction);
      }
    });
  }

  bool canRecast(const Player& self, int slot) const override {
    return slot == 3 && self.kitTarget != 0;
  }

  void tick(AbilitySystem& sys, Player& self, float dtMs) override {
    if (!self.kitTarget) return;
    if (self.linkId) {
      if (auto* ally = sys.findPlayer(self.linkId); ally && ally->isAlive()) {
        self.propX = ally->x;
        self.propY = ally->y;
        if (self.kitTimer[1] <= 0.0f) {
          sys.applyToPlayer(*ally, Effect::Haste, 3, self.id, 1000.0f);
          self.kitTimer[1] = 1100.0f;
        }
        self.kitTimer[1] -= dtMs;
        return;
      }
      self.linkId = 0;
      placeTotem(sys, self);
      return;
    }
    if (!sys.findZone(self.kitTarget)) {
      self.kitTarget = 0;
      return;
    }
    if (auto* ally =
            sys.nearestAlly(self, self.propX, self.propY, 62.0f, false)) {
      self.linkId = ally->id;
      self.kitTimer[1] = 0.0f;
      sys.endZone(self.kitTarget);
    }
  }

  void cast(AbilityContext& ctx, int slot) override {
    AbilitySystem& sys = ctx.sys;
    Player& self = ctx.self;
    const float charge = ctx.charge;
    if (slot == 0) {
      if (Player* ally = autoAttackAlly(sys, self)) {
        sys.healPlayer(self.id, *ally, 12.0f);
        sys.fxBurst(ally->x, ally->y, 50.0f, VfxTheme::Heal);
        return;
      }
      float x, y;
      aimPoint(ctx, 300.0f, x, y);
      sys.fxBurst(x, y, 72.0f, VfxTheme::Psychic);
      sys.enemiesInCircle(x, y, 72.0f, [&](Enemy& enemy) {
        sys.applyToEnemy(enemy, Effect::Weakened, 1, self.id);
        sys.touchEnemy(self.id, enemy, DamageFlag::Basic);
      });
    } else if (slot == 1) {
      float radius = 110.0f + 155.0f * charge;
      sys.fxRing(self.x, self.y, radius, VfxTheme::Psychic);
      sys.playersInCircle(self.x, self.y, radius, [&](Player& ally) {
        sys.applyToPlayer(ally, Effect::Anchored, 1, self.id);
        sys.applyToPlayer(ally, Effect::Empowered, 1, self.id);
      });
      sys.enemiesInCircle(self.x, self.y, radius, [&](Enemy& enemy) {
        sys.applyToEnemy(enemy, Effect::Vulnerable, 1, self.id);
        sys.touchEnemy(self.id, enemy);
      });
    } else if (slot == 2) {
      float x, y;
      aimPoint(ctx, 420.0f, x, y);
      if (auto* enemy = sys.nearestEnemy(x, y, 95.0f)) {
        sys.corruptBuffs(self.id, enemy->id, true, false);
        auto effects = sys.effects().getEnemyEffects(enemy->id).effects;
        for (const auto& effect : effects) {
          if (EffectRegistry::getCategory(effect.type) ==
                  EffectCategory::Debuff &&
              effect.type != Effect::Poison && effect.type != Effect::Wound) {
            sys.spreadEffect(*enemy, effect.type, 180.0f);
          }
        }
        sys.fxBurst(enemy->x, enemy->y, 180.0f, VfxTheme::Psychic);
        sys.touchEnemy(self.id, *enemy);
      }
    } else if (self.kitTarget) {
      auto* currentCarrier = sys.findPlayer(self.linkId);
      const float x = currentCarrier && currentCarrier->isAlive()
                          ? currentCarrier->x
                          : self.propX;
      const float y = currentCarrier && currentCarrier->isAlive()
                          ? currentCarrier->y
                          : self.propY;
      if (!blinkNear(sys, self, x, y)) return;
      sys.endZone(self.kitTarget);
      if (auto* carrier = sys.findPlayer(self.linkId)) {
        const auto* haste = sys.effects()
                                .getPlayerEffects(carrier->id)
                                .findEffect(Effect::Haste);
        if (haste && haste->sourceId == self.id) {
          sys.effects().removeEffect(carrier->id, false, Effect::Haste);
        }
      }
      self.kitTarget = self.linkId = 0;
      self.cooldownMs[3] = 0.0f;
    } else {
      aimPoint(ctx, 520.0f, self.propX, self.propY);
      placeTotem(sys, self);
    }
  }

 private:
  static void placeTotem(AbilitySystem& sys, Player& self) {
    AbilitySystem::Zone totem;
    totem.ownerId = self.id;
    totem.x = self.propX;
    totem.y = self.propY;
    totem.radius = 62.0f;
    totem.lifeMs = std::numeric_limits<float>::infinity();
    totem.theme = VfxTheme::Heal;
    totem.variant = 2;
    self.kitTarget = sys.spawnZone(std::move(totem));
  }
};

class NamoraKit : public Kit {
 public:
  void cast(AbilityContext& ctx, int slot) override {
    AbilitySystem& sys = ctx.sys;
    Player& self = ctx.self;
    const float dx = ctx.dirX;
    const float dy = ctx.dirY;
    const float charge = ctx.charge;
    const bool open = self.resource != 0;
    if (slot == 0) {
      float range = open ? 350.0f : 122.0f;
      sys.fxCone(self.x, self.y, dx, dy, range, 60.0f, VfxTheme::Wind);
      Enemy* enemy = sys.findEnemy(self.castTargetId);
      if (!enemy) return;
      if (!open) sys.applyToEnemy(*enemy, Effect::Vulnerable, 1, self.id);
      if (dist(self.x, self.y, enemy->x, enemy->y) <= 125.0f + enemy->radius) {
        int nearby = sys.countEnemies(self.x, self.y, 160.0f,
                                      [](const Enemy&) { return true; });
        sys.applyToPlayer(self, Effect::Guard, std::min(nearby, 4), self.id);
      }
      sys.damageEnemy(
          self.id, *enemy, 11.0f,
          DamageFlag::Basic | (open ? DamageFlag::None : DamageFlag::Melee));
    } else if (slot == 1) {
      float radius = 140.0f + 110.0f * charge;
      self.cooldownMs[2] = 0.0f;
      self.resource = open ? 0 : 255;
      sys.fxRing(self.x, self.y, radius, VfxTheme::Wind);
      sys.enemiesInCircle(self.x, self.y, radius, [&](Enemy& enemy) {
        if (open) {
          sys.pullEnemy(enemy, self.x, self.y, 100.0f + charge * 60.0f, 55.0f);
          if (charge >= 1.0f)
            sys.applyToPlayer(self, Effect::Guard, 1, self.id);
        } else {
          sys.knockbackEnemy(enemy, self.x, self.y, 95.0f + charge * 65.0f);
          if (charge >= 1.0f) {
            int stacks = sys.effects().getEnemyEffects(enemy.id).getStacks(
                Effect::Empowered);
            sys.effects().removeEffect(enemy.id, true, Effect::Empowered);
            sys.applyToEnemy(enemy, Effect::Weakened, stacks, self.id);
          }
        }
        sys.touchEnemy(self.id, enemy);
      });
      if (!open && charge >= 1.0f) {
        sys.playersInCircle(self.x, self.y, radius, [&](Player& ally) {
          int stacks = sys.effects().getPlayerEffects(ally.id).getStacks(
              Effect::Vulnerable);
          sys.effects().removeEffect(ally.id, false, Effect::Vulnerable);
          sys.applyToPlayer(ally, Effect::Fortified, stacks, self.id);
        });
      }
    } else if (slot == 2) {
      if (open) {
        float x = self.x + dx * 350.0f, y = self.y + dy * 350.0f;
        sys.fxBeam(self.x, self.y, x, y, 65.0f, 250.0f, VfxTheme::Wind);
        sys.enemiesInLine(self.x, self.y, x, y, 35.0f, [&](Enemy& enemy) {
          sys.applyToEnemy(enemy, Effect::Vulnerable, 1, self.id);
          sys.damageEnemy(self.id, enemy, 17.0f);
        });
      } else {
        sys.fxRing(self.x, self.y, 155.0f, VfxTheme::Wind);
        sys.enemiesInCircle(self.x, self.y, 155.0f, [&](Enemy& enemy) {
          const auto& effects = sys.effects().getEnemyEffects(enemy.id);
          if (effects.hasEffect(Effect::Vulnerable)) {
            sys.applyToEnemy(enemy, Effect::Stunned, 1, self.id, 1000.0f);
          }
          sys.damageEnemy(self.id, enemy,
                          effects.hasEffect(Effect::Berserk) ? 35.0f : 17.0f);
        });
      }
    } else if (auto* ally = lowestAlly(sys, self.x, self.y, 340.0f, self.id)) {
      int stacks =
          sys.effects().getPlayerEffects(self.id).getStacks(Effect::Guard);
      if (stacks <= 0) return;
      int before =
          sys.effects().getPlayerEffects(ally->id).getStacks(Effect::Guard);
      sys.applyFrom(self, *ally, Effect::Guard, stacks);
      int after =
          sys.effects().getPlayerEffects(ally->id).getStacks(Effect::Guard);
      if (after > before) {
        sys.effects().removeEffect(self.id, false, Effect::Guard);
        sys.applyToPlayer(self, Effect::Guard, stacks - (after - before),
                          self.id);
      }
    }
  }
};

class StitchesKit : public Kit {
  static float healing(AbilitySystem& sys, Player& self, float base) {
    return base *
           (1.0f + 0.12f * sys.effects().getPlayerEffects(self.id).getStacks(
                               Effect::Wound));
  }

 public:
  void cast(AbilityContext& ctx, int slot) override {
    AbilitySystem& sys = ctx.sys;
    Player& self = ctx.self;
    const float dx = ctx.dirX;
    const float dy = ctx.dirY;
    const float charge = ctx.charge;
    if (slot == 0) {
      if (Player* ally = autoAttackAlly(sys, self)) {
        sys.healPlayer(self.id, *ally, healing(sys, self, 17.0f));
        if (ally->id == self.id &&
            sys.effects().getPlayerEffects(self.id).getStacks(Effect::Wound) <
                Arena::Tuning::STITCHES_SHRUG_OFF_WOUND_CAP)
          sys.applyToPlayer(self, Effect::Wound, 1, self.id);
        sys.fxBurst(ally->x, ally->y, 45.0f, VfxTheme::Heal);
        return;
      }
      float amount = sys.healPlayer(self.id, self, healing(sys, self, 17.0f));
      // Shrug Off stops adding Wound at 3 stacks, where its heal and the
      // bleed roughly cancel; past that it bled him to death (playtest).
      if (amount > 0.0f &&
          sys.effects().getPlayerEffects(self.id).getStacks(Effect::Wound) <
              Arena::Tuning::STITCHES_SHRUG_OFF_WOUND_CAP)
        sys.applyToPlayer(self, Effect::Wound, 1, self.id);
      if (auto* enemy = sys.findEnemy(self.castTargetId)) {
        sys.fxSlash(self.x, self.y, dx, dy, 115.0f, 62.0f, VfxTheme::Blood,
                    self.id);
        sys.touchEnemy(self.id, *enemy, DamageFlag::Basic);
      }
    } else if (slot == 1) {
      Player* ally = aimedAlly(ctx, 170.0f + 390.0f * charge, true);
      if (ally->id != self.id) {
        float x = ally->x - self.x, y = ally->y - self.y;
        float distance = std::hypot(x, y);
        if (distance > 36.0f) {
          sys.dashPlayer(self, x / distance, y / distance, distance - 30.0f,
                         225.0f, true);
        }
      }
      float amount = healing(sys, self, 23.0f + 42.0f * charge);
      auto* system = &sys;
      auto patch = [system, caster = self.id, target = ally->id, amount,
                    full = charge >= 1.0f]() {
        auto* stitches = system->findPlayer(caster);
        auto* patient = system->findPlayer(target);
        if (!stitches || stitches->isDead() ||
            stitches->characterId != Arena::CharacterId::Stitches || !patient ||
            patient->isDead())
          return;
        if (dist(stitches->x, stitches->y, patient->x, patient->y) > 115.0f &&
            !blinkNear(*system, *stitches, patient->x, patient->y))
          return;
        system->healPlayer(caster, *patient, amount);
        // The injury belongs to the patch itself, including on a full-health
        // ally.
        system->applyToPlayer(*patient, Effect::Wound,
                              static_cast<int>(std::ceil(amount / 48.0f)),
                              caster);
        if (full) system->healPlayer(caster, *patient, 18.0f);
        system->fxBurst(patient->x, patient->y, 66.0f, VfxTheme::Heal);
      };
      if (ally->id == self.id)
        patch();
      else
        sys.schedule(225.0f, std::move(patch));
    } else if (slot == 2) {
      if (auto* ally = aimedAlly(ctx, 360.0f, false)) {
        namespace T = Arena::Tuning;
        int moved = 0;
        if (const auto* wound =
                sys.effects().getPlayerEffects(ally->id).findEffect(
                    Effect::Wound)) {
          EffectInstance copied = *wound;
          // He takes Wound only up to LET_ME_SEE_THAT_WOUND_CAP on himself;
          // the rest stays on the patient (playtest: taking a whole stack
          // bled him out).
          const int mine =
              sys.effects().getPlayerEffects(self.id).getStacks(Effect::Wound);
          moved = std::clamp(T::LET_ME_SEE_THAT_WOUND_CAP - mine, 0,
                             static_cast<int>(copied.stacks));
          if (moved > 0) {
            sys.applyToPlayer(self, Effect::Wound, moved, self.id,
                              copied.remainingDuration);
            sys.creditCleanse(self.id, ally->id, Effect::Wound, moved);
            sys.effects().removeEffect(ally->id, false, Effect::Wound);
            const int rest = copied.stacks - moved;
            if (rest > 0)
              sys.applyToPlayer(*ally, Effect::Wound, rest, copied.sourceId,
                                copied.remainingDuration);
            sys.fxTether(self.x, self.y, ally->x, ally->y, 350.0f,
                         VfxTheme::Blood);
          }
        }
        // 10 per stack moved, at least 20, so it is never wasted (a human
        // asked for more healing, 2026-11-29).
        sys.healPlayer(self.id, *ally,
                       healing(sys, self,
                               std::max(T::LET_ME_SEE_THAT_MIN_HEAL,
                                        T::LET_ME_SEE_THAT_HEAL_PER_STACK *
                                            static_cast<float>(moved))));
        sys.fxBurst(ally->x, ally->y, 45.0f, VfxTheme::Heal);
      }
    } else {
      int wounds =
          sys.effects().getPlayerEffects(self.id).getStacks(Effect::Wound);
      sys.applyToPlayer(self, Effect::Haste, wounds, self.id);
      sys.fxRing(self.x, self.y, 80.0f, VfxTheme::Blood);
    }
  }
};

class LilithKit : public Kit {
 public:
  void onEnemyHit(AbilitySystem& sys, Player& self, Player& attacker,
                  Enemy& enemy, float) override {
    if (self.linkId == attacker.id) {
      sys.applyToEnemy(enemy, Effect::Weakened, 1, self.id);
    }
    if (dist(self.x, self.y, attacker.x, attacker.y) > 280.0f) return;
    const auto& effects = sys.effects().getEnemyEffects(enemy.id).effects;
    if (std::any_of(effects.begin(), effects.end(),
                    [](const EffectInstance& effect) {
                      return EffectRegistry::getCategory(effect.type) ==
                             EffectCategory::Debuff;
                    })) {
      sys.applyToPlayer(attacker, Effect::Mend, 1, self.id);
    }
  }

  void onAllyHealed(AbilitySystem& sys, Player& self, Player& target,
                    float amount) override {
    if (!self.linkId) return;
    if (target.id == self.linkId) {
      sys.healPlayer(self.id, self, amount * 0.5f, false, true);
    } else if (target.id == self.id) {
      if (auto* ally = sys.findPlayer(self.linkId)) {
        sys.healPlayer(self.id, *ally, amount * 0.5f, false, true);
      }
    }
  }

  bool canRecast(const Player& self, int slot) const override {
    return slot == 2 && self.linkId != 0;
  }

  float speedMultiplier(const Player& self) const override {
    return self.kitTimer[1] > 0.0f ? 1.55f : 1.0f;
  }

  void tick(AbilitySystem& sys, Player& self, float dtMs) override {
    if (self.linkId) {
      auto* ally = sys.findPlayer(self.linkId);
      self.kitTimer[0] -= dtMs;
      if (self.kitTimer[0] <= 0.0f || !ally || ally->isDead()) self.linkId = 0;
    }
    if (self.kitTimer[1] <= 0.0f) return;
    self.kitTimer[1] -= dtMs;
    if (self.kitTimer[1] <= 0.0f) {
      sys.fxRing(self.x, self.y, 170.0f, VfxTheme::Shadow);
      sys.playersInCircle(self.x, self.y, 170.0f, [&](Player& ally) {
        sys.applyToPlayer(ally, Effect::Mend, 1, self.id);
      });
      return;
    }
    self.kitTimer[2] -= dtMs;
    if (self.kitTimer[2] > 0.0f) return;
    self.kitTimer[2] = 250.0f;
    AbilitySystem::Zone trail;
    trail.ownerId = self.id;
    trail.x = self.x;
    trail.y = self.y;
    trail.radius = 57.0f;
    trail.lifeMs = 950.0f;
    trail.theme = VfxTheme::Shadow;
    auto* system = &sys;
    trail.onPlayerTick = [system](AbilitySystem::Zone& zone, Player& ally) {
      if (ally.id != zone.ownerId)
        system->applyToPlayer(ally, Effect::Stealth, 1, zone.ownerId, 900.0f);
    };
    trail.onEnemyTick = [system](AbilitySystem::Zone& zone, Enemy& enemy) {
      system->applyToEnemy(enemy, Effect::Slow, 1, zone.ownerId, 900.0f);
    };
    sys.spawnZone(std::move(trail));
  }

  void cast(AbilityContext& ctx, int slot) override {
    AbilitySystem& sys = ctx.sys;
    Player& self = ctx.self;
    const float dx = ctx.dirX;
    const float dy = ctx.dirY;
    const float charge = ctx.charge;
    if (slot == 0) {
      if (Player* ally = autoAttackAlly(sys, self)) {
        sys.healPlayer(self.id, *ally, 17.0f);
        sys.fxCone(self.x, self.y, dx, dy, 265.0f, 86.0f, VfxTheme::Shadow);
        return;
      }
      constexpr float range = 265.0f;
      Player* patient = &self;
      sys.playersInCone(self.x, self.y, dx, dy, range, 43.0f,
                        [&](Player& ally) {
                          if (ally.health / ally.maxHealth <
                              patient->health / patient->maxHealth)
                            patient = &ally;
                        });
      sys.fxCone(self.x, self.y, dx, dy, range, 86.0f, VfxTheme::Shadow);
      sys.healPlayer(self.id, *patient, 17.0f);
      sys.enemiesInCone(
          self.x, self.y, dx, dy, range, 43.0f, [&](Enemy& enemy) {
            sys.applyToEnemy(enemy, Effect::Vulnerable, 1, self.id);
            if (auto* partner = sys.findPlayer(self.linkId);
                partner && partner->isAlive()) {
              sys.applyToPlayer(*partner, Effect::Empowered, 1, self.id);
            }
            sys.touchEnemy(self.id, enemy, DamageFlag::Basic);
          });
    } else if (slot == 1) {
      float radius = 110.0f + 160.0f * charge;
      sys.fxRing(self.x, self.y, radius, VfxTheme::Shadow);
      sys.playersInCircle(self.x, self.y, radius, [&](Player& ally) {
        sys.applyToPlayer(ally, Effect::Mend, 2, self.id);
        sys.applyToPlayer(ally, Effect::Blessed, 1, self.id);
      });
      sys.enemiesInCircle(self.x, self.y, radius, [&](Enemy& enemy) {
        sys.applyToEnemy(enemy, Effect::Weakened, 2, self.id);
        sys.applyToEnemy(enemy, Effect::Cursed, 1, self.id);
        sys.touchEnemy(self.id, enemy);
      });
    } else if (slot == 2) {
      if (self.linkId) {
        if (auto* partner = sys.findPlayer(self.linkId)) {
          sys.fxTether(self.x, self.y, partner->x, partner->y, 500.0f,
                       VfxTheme::Shadow);
          sys.enemiesInLine(self.x, self.y, partner->x, partner->y, 36.0f,
                            [&](Enemy& enemy) {
                              sys.corruptBuffs(self.id, enemy.id, true, false);
                              sys.touchEnemy(self.id, enemy);
                            });
        }
        self.linkId = 0;
      } else if (auto* ally = aimedAlly(ctx, 380.0f, false)) {
        self.linkId = ally->id;
        self.kitTimer[0] = 8000.0f;
      }
    } else {
      self.kitTimer[1] = self.hiddenMs = self.intangibleMs = 1800.0f;
      self.kitTimer[2] = 0.0f;
    }
  }
};

class MilesKit : public Kit {
  static void copyEffects(AbilitySystem& sys, Player& self, Player& from,
                          Player& to) {
    bool resonant =
        sys.effects().getPlayerEffects(self.id).hasEffect(Effect::Resonance);
    auto effects = sys.effects().getPlayerEffects(from.id).effects;
    for (const auto& effect : effects) {
      if (effect.type == Effect::Mend ||
          (resonant && effect.type != Effect::Resonance)) {
        sys.applyToPlayer(to, effect.type, effect.stacks, self.id,
                          effect.remainingDuration);
      }
    }
    if (resonant) sys.effects().removeEffect(self.id, false, Effect::Resonance);
  }

  static void exitHost(AbilitySystem& sys, Player& self) {
    if (self.linkId) {
      if (auto* ally = sys.findPlayer(self.linkId); ally && ally->isAlive()) {
        copyEffects(sys, self, *ally, self);
      }
    }
    const auto* collision = sys.collisionSystem();
    if (collision && !collision->isPositionValid(
                         self.x, self.y, Arena::Tuning::PLAYER_RADIUS)) {
      sys.blinkPlayer(self, self.propX, self.propY);
    }
    self.kitAnchored = false;
    self.hiddenMs = 0.0f;
    self.kitTarget = self.linkId = 0;
    self.kitMode = 0;
    self.cooldownMs[0] = 1250.0f;
  }

  static void enterHost(AbilitySystem& sys, Player& self, float x, float y) {
    self.propX = self.x;
    self.propY = self.y;
    self.kitMode = 1;
    self.kitTimer[1] = 0.0f;
    self.kitAnchored = true;
    self.hiddenMs = 100.0f;
    sys.fxTether(self.x, self.y, x, y, 280.0f, VfxTheme::Nanite);
  }

 public:
  bool canCast(AbilitySystem&, const Player& self, int slot) override {
    return slot != 0 || self.kitMode == 0;
  }

  void primaryPress(AbilityContext& ctx) override {
    if (ctx.self.kitMode != 0) exitHost(ctx.sys, ctx.self);
  }

  void tick(AbilitySystem& sys, Player& self, float dtMs) override {
    if (self.kitMode == 0) return;
    self.hiddenMs = 100.0f;
    auto* ally = sys.findPlayer(self.linkId);
    auto* enemy = sys.findEnemy(self.kitTarget);
    if (!(ally && ally->isAlive() && ally->characterId) &&
        !(enemy && enemy->state != EnemyState::Dead)) {
      exitHost(sys, self);
      return;
    }
    self.x = ally ? ally->x : enemy->x;
    self.y = ally ? ally->y : enemy->y;
    self.kitTimer[1] -= dtMs;
    if (self.kitTimer[1] > 0.0f) return;
    self.kitTimer[1] = 1000.0f;
    if (enemy) {
      sys.applyToEnemy(*enemy, Effect::Confused, 1, self.id, 1100.0f);
      return;
    }
    sys.healPlayer(self.id, *ally, 6.0f);
    sys.applyToPlayer(*ally, Effect::Mend, 1, self.id);
    auto effects = sys.effects().getPlayerEffects(ally->id).effects;
    auto debuff = std::find_if(
        effects.begin(), effects.end(), [](const EffectInstance& effect) {
          return EffectRegistry::getCategory(effect.type) ==
                 EffectCategory::Debuff;
        });
    if (debuff != effects.end()) {
      sys.creditCleanse(self.id, ally->id, debuff->type);
      sys.effects().removeEffect(ally->id, false, debuff->type);
    }
  }

  void cast(AbilityContext& ctx, int slot) override {
    AbilitySystem& sys = ctx.sys;
    Player& self = ctx.self;
    const float charge = ctx.charge;
    if (slot == 0) {
      if (auto* ally = autoAttackAlly(sys, self)) {
        if (ally->id == self.id || ally->kitAnchored) return;
        copyEffects(sys, self, self, *ally);
        self.linkId = ally->id;
        enterHost(sys, self, ally->x, ally->y);
      } else if (auto* enemy = sys.findEnemy(self.castTargetId)) {
        self.kitTarget = enemy->id;
        enterHost(sys, self, enemy->x, enemy->y);
        sys.applyToEnemy(*enemy, Effect::Confused, 1, self.id, 1800.0f);
        sys.touchEnemy(self.id, *enemy, DamageFlag::Basic);
      }
    } else if (slot == 1) {
      auto* ally = aimedAlly(ctx, 480.0f, true);
      int stacks = 1 + static_cast<int>(charge * 4.0f);
      sys.applyFrom(self, *ally, Effect::Haste, stacks);
      sys.applyFrom(self, *ally, Effect::Mend, stacks);
      sys.healPlayer(self.id, *ally, 4.0f * stacks);
    } else if (slot == 2) {
      auto* ally = aimedAlly(ctx, 480.0f, true);
      sys.applyToPlayer(self, Effect::Resonance, 1, self.id);
      doubleStacks(sys, ally->id, false, Effect::Mend);
      doubleStacks(sys, ally->id, false, Effect::Haste);
      sys.fxTether(self.x, self.y, ally->x, ally->y, 400.0f, VfxTheme::Nanite);
    } else if (auto* ally = sys.nearestAlly(
                   self, ctx.aimX, ctx.aimY,
                   std::numeric_limits<float>::infinity(), false)) {
      if (self.kitMode != 0) exitHost(sys, self);
      constexpr float gap = 2.0f * Arena::Tuning::PLAYER_RADIUS + 4.0f;
      const float angle = std::atan2(self.y - ally->y, self.x - ally->x);
      const auto* collision = sys.collisionSystem();
      for (float turn : {0.0f, 90.0f, -90.0f, 180.0f}) {
        float x = ally->x + gap * std::cos(angle + turn * 0.01745329252f);
        float y = ally->y + gap * std::sin(angle + turn * 0.01745329252f);
        sys.clampToWorld(x, y);
        if (!collision ||
            collision->isPositionValid(x, y, Arena::Tuning::PLAYER_RADIUS)) {
          sys.blinkPlayer(self, x, y);
          break;
        }
      }
    }
  }

  bool onLethal(AbilitySystem& sys, Player& self) override {
    if (self.kitMode != 0) exitHost(sys, self);
    return false;
  }
};

}  // namespace

std::unique_ptr<Kit> makeKit(uint32_t characterId) {
  switch (characterId) {
    case Suds:
      return std::make_unique<SudsKit>();
    case Gravon:
      return std::make_unique<GravonKit>();
    case Isaac:
      return std::make_unique<IsaacKit>();
    case Zephyr:
      return std::make_unique<ZephyrKit>();
    case Kade:
      return std::make_unique<KadeKit>();
    case Jeff:
      return std::make_unique<JeffKit>();
    case Mina:
      return std::make_unique<MinaKit>();
    case Volgore:
      return std::make_unique<VolgoreKit>();
    case Nolan:
      return std::make_unique<NolanKit>();
    case Nyx:
      return std::make_unique<NyxKit>();
    case Wade:
      return std::make_unique<WadeKit>();
    case Presidente:
      return std::make_unique<PresidenteKit>();
    case Arena::CharacterId::Fagan:
      return std::make_unique<FaganKit>();
    case Arena::CharacterId::Valthor:
      return std::make_unique<ValthorKit>();
    case Arena::CharacterId::Mordryn:
      return std::make_unique<MordrynKit>();
    case Arena::CharacterId::Eliana:
      return std::make_unique<ElianaKit>();
    case Arena::CharacterId::Namora:
      return std::make_unique<NamoraKit>();
    case Arena::CharacterId::Stitches:
      return std::make_unique<StitchesKit>();
    case Arena::CharacterId::Lilith:
      return std::make_unique<LilithKit>();
    case Arena::CharacterId::Miles:
      return std::make_unique<MilesKit>();
    default:
      return nullptr;
  }
}
