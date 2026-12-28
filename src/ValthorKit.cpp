// Valthor, the Sovereign (Defender): docs/design/valthor-kit.md. Numbers in
// include/config/ValthorConfig.h.
//
// Q W E strike his target from three sources (Iron, Blood, Abyss) and each
// leaves a sigil orbiting him; he holds three. His domain is what makes him
// a tank: in it he takes far less damage and nothing moves him, outside it
// he takes hits like anyone else. Regent hands all of that to an ally.
//
// Not built yet, waiting on the list of ten spells: Invoke (F), Beacon (D),
// Scheme (Shift+E), Contingency (Shift+F) and The Whisper. The hit Aegis
// swallows is kept in State::power for the next spell, which is one of them.
//
// Kits are shared per character type, so his state lives in `state` by
// player id and is mirrored into the replicated fields (Arena::Tuning::
// VALTHOR_*).

#include <algorithm>
#include <cassert>
#include <cmath>
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

#include "AbilitySystem.h"
#include "EffectManager.h"
#include "EnemySystem.h"
#include "Ground.h"
#include "HealthLedger.h"
#include "config/ValthorConfig.h"

namespace {

namespace V = Config::Valthor;
using Arena::Tuning::ValthorSource;

class ValthorKit : public Kit {
 public:
  static constexpr int Q = 1, W = 2, E = 3, PORTAL = 5, AEGIS = 6, REGENT = 8,
                       SPARE = 12, DOMAIN_KEY = 13;
  static constexpr int SIGILS = Arena::Tuning::VALTHOR_SIGILS;

  struct State {
    ValthorSource sigils[SIGILS] = {};  // oldest first; None: empty
    float domainX = 0.0f, domainY = 0.0f;
    bool placed = false;
    uint32_t regent = 0;  // the ally who has the domain
    float regentMs = 0.0f;
    float aegisMs = 0.0f;
    float power = 0.0f;  // what Aegis swallowed, for his next spell
    bool spareUsed = false;
    float returnMs = 0.0f;  // his armor is empty; he is on his way back
    bool promiseSpent = false;
    uint32_t promised = 0;                        // the ally with a second life
    ValthorSource promise = ValthorSource::None;  // None with one of each
    uint32_t draining = 0;                        // back by Blood, and bleeding
    float drainMs = 0.0f;
  };

  bool canCast(AbilitySystem& sys, const Player& self, int slot) override {
    const State& s = state[self.id];
    if (s.returnMs > 0.0f) return false;
    if (slot == REGENT) return s.regent == 0 && pickAlly(sys, self) != nullptr;
    if (slot == SPARE) {
      return !s.promiseSpent && full(s) && pickAlly(sys, self) != nullptr;
    }
    if (slot == DOMAIN_KEY) return s.regent == 0;
    return true;
  }

  bool aimAtTarget(AbilitySystem& sys, const Player& self, int slot, float& x,
                   float& y) override {
    if (slot != Q && slot != W && slot != E) return false;
    const Enemy* enemy = pickEnemy(sys, self);
    if (!enemy) return false;
    x = enemy->x;
    y = enemy->y;
    return true;
  }

  void cast(AbilityContext& ctx, int slot) override {
    AbilitySystem& sys = ctx.sys;
    Player& self = ctx.self;
    State& s = state[self.id];
    switch (slot) {
      case 0:
        fist(sys, self);
        break;
      case Q:
        source(sys, self, s, ValthorSource::Iron);
        break;
      case W:
        source(sys, self, s, ValthorSource::Blood);
        break;
      case E:
        source(sys, self, s, ValthorSource::Abyss);
        break;
      case PORTAL:
        portal(sys, self, s);
        break;
      case AEGIS:
        s.aegisMs = V::AEGIS_MS;
        sys.fxRing(self.x, self.y, 46.0f, VfxTheme::Steel);
        break;
      case REGENT:
        crown(sys, self, s);
        break;
      case SPARE: {
        Player* ally = pickAlly(sys, self);
        assert(ally && "canCast let The Spare through without an ally");
        s.promised = ally->id;
        s.promise = mostly(s);
        s.promiseSpent = true;
        for (ValthorSource& sigil : s.sigils) sigil = ValthorSource::None;
        sys.noteCastTarget(self.id, ally->id);
        sys.fxTether(self.x, self.y, ally->x, ally->y, 350.0f,
                     theme(s.promise));
        sys.fxRing(ally->x, ally->y, 50.0f, theme(s.promise));
        break;
      }
      case DOMAIN_KEY:
        aimed(sys, self, V::DOMAIN_RANGE, s.domainX, s.domainY);
        sys.fxRing(s.domainX, s.domainY, V::DOMAIN_RADIUS, VfxTheme::Shadow);
        break;
      default:
        assert(false && "Valthor has no such button yet");
    }
    mirror(self, s);
  }

  // Aegis takes the whole hit, whatever its size, and is spent.
  float onTakeDamage(AbilitySystem& sys, Player& self, float damage,
                     uint32_t sourceEnemyId) override {
    State& s = state[self.id];
    if (damage <= 0.0f || sourceEnemyId == 0 || s.aegisMs <= 0.0f)
      return damage;
    s.aegisMs = 0.0f;
    s.power = damage;
    sys.noteGuardSlot(AEGIS);
    sys.fxBurst(self.x, self.y, 50.0f, VfxTheme::Steel);
    sys.kitNote(self.id, "aegis.swallowed", damage);
    return 0.0f;
  }

  // The Spare, his own: once, the armor falls empty and he steps out of a
  // portal in his domain.
  bool onLethal(AbilitySystem& sys, Player& self) override {
    State& s = state[self.id];
    if (s.returnMs > 0.0f) return true;
    if (s.spareUsed) return false;
    s.spareUsed = true;
    s.returnMs = V::RETURN_MS;
    self.health = 1.0f;
    self.intangibleMs = std::max(self.intangibleMs, V::RETURN_MS + 200.0f);
    self.hiddenMs = std::max(self.hiddenMs, V::RETURN_MS);
    self.kitAnchored = true;
    sys.fxBurst(self.x, self.y, 70.0f, VfxTheme::Steel);
    sys.kitNote(self.id, "spare.self");
    mirror(self, s);
    return true;
  }

  bool onAllyLethal(AbilitySystem& sys, Player& self, Player& ally) override {
    State& s = state[self.id];
    if (s.promised == 0 || s.promised != ally.id) return false;
    s.promised = 0;
    // From nothing: what they come back with is what he spent.
    const float most = ally.maxHealth;
    float shield = 0.0f;
    int empowered = 0;
    ally.health = 1.0f;
    switch (s.promise) {
      case ValthorSource::Iron:
        ally.health = V::IRON_HEALTH * most;
        shield = V::IRON_SHIELD * most;
        break;
      case ValthorSource::Blood:
        ally.health = most;
        s.draining = ally.id;
        s.drainMs = V::BLOOD_DRAIN_MS;
        break;
      case ValthorSource::Abyss:
        ally.health = V::ABYSS_HEALTH * most;
        empowered = V::ABYSS_EMPOWERED;
        break;
      case ValthorSource::None:
        ally.health = V::MIXED_HEALTH * most;
        shield = V::MIXED_SHIELD * most;
        empowered = V::MIXED_EMPOWERED;
        break;
    }
    AbilitySystem::CreditSlot credit(sys, self.id, SPARE);
    if (shield > 0.0f) sys.grantShield(ally, shield, V::IRON_SHIELD_MS);
    if (empowered > 0) {
      sys.applyToPlayer(ally, EffectType::Empowered, empowered, self.id,
                        V::ABYSS_EMPOWERED_MS);
    }
    ally.intangibleMs = std::max(ally.intangibleMs, V::SAVED_MS);
    sys.fxRing(ally.x, ally.y, 90.0f, theme(s.promise));
    sys.fxBurst(ally.x, ally.y, 60.0f, theme(s.promise));
    sys.kitNote(self.id, "spare.ally");
    mirror(self, s);
    return true;
  }

  void tick(AbilitySystem& sys, Player& self, float dtMs) override {
    State& s = state[self.id];
    if (s.returnMs > 0.0f) {
      s.returnMs -= dtMs;
      if (s.returnMs <= 0.0f) {
        s.returnMs = 0.0f;
        sys.blinkPlayer(self, s.domainX, s.domainY);
        self.health = V::RETURN_HEALTH * self.maxHealth;
        sys.fxRing(self.x, self.y, 80.0f, VfxTheme::Shadow);
        sys.fxBurst(self.x, self.y, 60.0f, VfxTheme::Shadow);
      }
    }
    self.kitAnchored = s.returnMs > 0.0f;
    s.aegisMs = std::max(0.0f, s.aegisMs - dtMs);
    drain(sys, self, s, dtMs);

    if (s.regent != 0) {
      s.regentMs -= dtMs;
      Player* ally = sys.findPlayer(s.regent);
      if (s.regentMs <= 0.0f || !ally || ally->isDead() || self.isDead()) {
        s.regent = 0;
        s.regentMs = 0.0f;
        sys.fxRing(self.x, self.y, 60.0f, VfxTheme::Shadow);
      } else {
        s.domainX = ally->x;
        s.domainY = ally->y;
        shelter(self, *ally);
      }
    } else if (self.isAlive() && s.returnMs <= 0.0f) {
      if (!s.placed || !fighting(sys, self)) {
        s.domainX = self.x;
        s.domainY = self.y;
        s.placed = true;
      }
      if (Ground::dist(s.domainX, s.domainY, self.x, self.y) <=
          V::DOMAIN_RADIUS) {
        shelter(self, self);
      }
    }
    mirror(self, s);
  }

  void onRoundStart(Player& self) override {
    state[self.id] = State{};
    mirror(self, state[self.id]);
  }

 private:
  std::unordered_map<uint32_t, State> state;

  static VfxTheme theme(ValthorSource source) {
    switch (source) {
      case ValthorSource::Iron:
        return VfxTheme::Steel;
      case ValthorSource::Blood:
        return VfxTheme::Blood;
      default:
        return VfxTheme::Shadow;
    }
  }

  static bool full(const State& s) {
    return s.sigils[0] != ValthorSource::None;
  }

  // The source at least two of the three sigils share; None for one of each.
  static ValthorSource mostly(const State& s) {
    assert(full(s));
    if (s.sigils[0] == s.sigils[1] || s.sigils[0] == s.sigils[2])
      return s.sigils[0];
    return s.sigils[1] == s.sigils[2] ? s.sigils[1] : ValthorSource::None;
  }

  // The domain's tank stats, for a moment: renewed every tick in it.
  static void shelter(const Player& self, Player& who) {
    who.shelterMs = 100.0f;
    who.shelterTaken = V::DOMAIN_TAKEN;
    who.shelterBy = self.id;
    who.shelterSlot = who.id == self.id ? DOMAIN_KEY : REGENT;
  }

  static bool alive(const Enemy& enemy) {
    return enemy.state != EnemyState::Dead && enemy.health > 0.0f &&
           !enemy.isPrisoner() && !Arena::isCivilian(enemy.type);
  }

  static bool fighting(AbilitySystem& sys, const Player& self) {
    for (const auto& [id, enemy] : sys.enemySystem().getEnemies()) {
      (void)id;
      if (alive(enemy) && enemy.targetPlayerId != 0 &&
          std::hypot(enemy.x - self.x, enemy.y - self.y) <= V::FIGHT_RANGE)
        return true;
    }
    return false;
  }

  // His target, for Q W E: the enemy under the cursor, else the one he has
  // selected or is attacking, else the nearest the cursor. In range only.
  static Enemy* pickEnemy(AbilitySystem& sys, const Player& self) {
    const auto inRange = [&](const Enemy& enemy) {
      return alive(enemy) &&
             std::hypot(enemy.x - self.x, enemy.y - self.y) - enemy.radius <=
                 V::SOURCE_RANGE;
    };
    Enemy* best = nullptr;
    float bestD = V::TARGET_SNAP;
    for (auto& [id, enemy] : sys.enemySystem().getEnemies()) {
      if (!inRange(enemy)) continue;
      const float d =
          std::hypot(enemy.x - self.aimX, enemy.y - self.aimY) - enemy.radius;
      if (d < bestD || (d == bestD && best && id < best->id)) {
        bestD = d;
        best = &enemy;
      }
    }
    if (best && bestD <= V::TARGET_HOVER) return best;
    const bool attacksEnemy =
        (self.controlFlags &
         (ControlFlags::TargetMirror | ControlFlags::TargetAlly)) == 0;
    for (uint32_t named :
         {self.selectedEnemyId, attacksEnemy ? self.attackTargetId : 0u}) {
      Enemy* enemy = named != 0 ? sys.findEnemy(named) : nullptr;
      if (enemy && inRange(*enemy)) return enemy;
    }
    return best;
  }

  // The crewmate under the cursor or selected. Never himself.
  static Player* pickAlly(AbilitySystem& sys, const Player& self) {
    const uint32_t id = self.hoverAllyId & ~HOVER_ALLY_SELECTED;
    Player* ally = id != 0 && id != self.id ? sys.findPlayer(id) : nullptr;
    if (!ally || ally->characterId == 0 || ally->isDead() ||
        std::hypot(ally->x - self.x, ally->y - self.y) > V::ALLY_RANGE)
      return nullptr;
    return ally;
  }

  // The spot under the cursor, no further than `range`.
  static void aimed(AbilitySystem& sys, const Player& self, float range,
                    float& x, float& y) {
    const float dx = self.aimX - self.x, dy = self.aimY - self.y;
    const float d = std::hypot(dx, dy);
    const float k = d > range ? range / d : 1.0f;
    x = self.x + dx * k;
    y = self.y + dy * k;
    sys.clampToWorld(x, y);
  }

  static void fist(AbilitySystem& sys, Player& self) {
    self.actionLockMs = 0.0f;  // it must not swallow the next key
    Enemy* target = sys.findEnemy(self.castTargetId);
    if (!target || target->state == EnemyState::Dead) return;
    sys.fxBurst(target->x, target->y, 34.0f, VfxTheme::Steel);
    sys.damageEnemy(self.id, *target, V::FIST_DAMAGE,
                    DamageFlag::Basic | DamageFlag::Melee);
  }

  // Q W E. With nothing in reach the key still gives its sigil, so he can
  // prepare before a pull.
  static void source(AbilitySystem& sys, Player& self, State& s,
                     ValthorSource from) {
    for (int i = 0; i < SIGILS; i++) {
      // Oldest first, and packed to the end: a fourth pushes the first out.
      s.sigils[i] = i + 1 < SIGILS ? s.sigils[i + 1] : from;
    }
    Enemy* enemy = pickEnemy(sys, self);
    if (!enemy) return;
    const float x = enemy->x, y = enemy->y;  // it may die of this
    switch (from) {
      case ValthorSource::Iron:
        sys.fxBeam(self.x, self.y, x, y, 20.0f, 160.0f, VfxTheme::Steel);
        sys.fxBurst(x, y, 44.0f, VfxTheme::Steel);
        sys.damageEnemy(self.id, *enemy, V::IRON_DAMAGE);
        break;
      case ValthorSource::Blood:
        sys.fxTether(x, y, self.x, self.y, 380.0f, VfxTheme::Blood);
        if (sys.damageEnemy(self.id, *enemy, V::BLOOD_DAMAGE) > 0.0f)
          sys.healPlayer(self.id, self, V::BLOOD_HEAL, false);
        break;
      case ValthorSource::Abyss:
        sys.fxBeam(self.x, self.y, x, y, 11.0f, 260.0f, VfxTheme::Shadow);
        sys.fxRing(x, y, 36.0f, VfxTheme::Shadow);
        sys.damageEnemy(self.id, *enemy, V::ABYSS_DAMAGE);
        break;
      case ValthorSource::None:
        assert(false && "not a source");
    }
  }

  // You Will Come to Me: everything on the portal drops into his domain,
  // spread as it stood. Bosses and anchors stay where they are.
  static void portal(AbilitySystem& sys, Player& self, State& s) {
    float x, y;
    aimed(sys, self, V::PORTAL_RANGE, x, y);
    sys.fxRing(x, y, V::DOMAIN_RADIUS, VfxTheme::Shadow);
    sys.fxRing(s.domainX, s.domainY, V::DOMAIN_RADIUS, VfxTheme::Shadow);
    int caught = 0;
    sys.enemiesInCircle(x, y, V::DOMAIN_RADIUS, [&](Enemy& enemy) {
      if (!alive(enemy) || enemy.ccImmune || enemy.bound || enemy.egg ||
          Arena::enemyDef(enemy.type).tier == Arena::EnemyTier::Boss)
        return;
      // Two thirds of the spread: well inside, not on the edge.
      float toX = s.domainX + (enemy.x - x) * 0.66f;
      float toY = s.domainY + (enemy.y - y) * 0.66f;
      sys.clampToWorld(toX, toY);
      if (const CollisionSystem* solid = sys.collisionSystem())
        solid->pushOutOfTerrain(toX, toY, enemy.radius);
      enemy.x = toX;
      enemy.y = toY;
      sys.knockUpEnemy(enemy, V::PORTAL_FALL_MS);
      sys.enemySystem().addThreat(enemy.id, self.id,
                                  V::PORTAL_THREAT * sys.threatMultiplier(self),
                                  0.0f);
      caught++;
    });
    sys.kitNote(self.id, "portal.caught", static_cast<float>(caught));
  }

  // Regent: the ally has the domain, and everything in the fight on his
  // screen goes for them. Packs still asleep are left asleep.
  static void crown(AbilitySystem& sys, Player& self, State& s) {
    Player* ally = pickAlly(sys, self);
    assert(ally && "canCast let Regent through without an ally");
    s.regent = ally->id;
    s.regentMs = V::REGENT_MS;
    s.domainX = ally->x;
    s.domainY = ally->y;
    sys.noteCastTarget(self.id, ally->id);
    sys.fxTether(self.x, self.y, ally->x, ally->y, 450.0f, VfxTheme::Shadow);
    sys.fxRing(ally->x, ally->y, V::DOMAIN_RADIUS, VfxTheme::Shadow);
    const uint32_t allyId = ally->id;
    sys.enemiesNear(self.x, self.y, V::REGENT_SIGHT, [&](Enemy& enemy) {
      if (alive(enemy) && enemy.targetPlayerId != 0)
        sys.tauntEnemy(allyId, enemy, V::REGENT_MS);
    });
  }

  // Back by Blood: their life runs out again unless a healer outruns it.
  static void drain(AbilitySystem& sys, Player& self, State& s, float dtMs) {
    if (s.draining == 0) return;
    Player* ally = sys.findPlayer(s.draining);
    s.drainMs -= dtMs;
    if (!ally || ally->isDead() || s.drainMs <= 0.0f) {
      s.draining = 0;
      return;
    }
    const float before = ally->health;
    ally->health = std::max(
        0.0f, before - V::BLOOD_DRAIN_PER_S * ally->maxHealth * dtMs / 1000.0f);
    HealthLedger::record({ally->id, HealthLedger::Cause::KitCost,
                          before - ally->health, self.id, SPARE});
  }

  static void mirror(Player& self, const State& s) {
    using namespace Arena::Tuning;
    self.kitMode = valthorPackSigils(s.sigils[0], s.sigils[1], s.sigils[2]);
    if (s.aegisMs > 0.0f) self.kitMode |= VALTHOR_AEGIS_BIT;
    if (s.returnMs > 0.0f) self.kitMode |= VALTHOR_RETURNING_BIT;
    self.kitMeter = static_cast<uint8_t>(std::min(255.0f, std::ceil(s.power)));
    self.kitX = s.domainX;
    self.kitY = s.domainY;
    self.propX = s.placed ? V::DOMAIN_RADIUS : 0.0f;
    self.propY = s.regentMs;
    self.linkId = s.regent;
    self.kitDetail = (s.spareUsed ? VALTHOR_SPARE_USED_BIT : 0) |
                     (s.promiseSpent ? VALTHOR_PROMISE_USED_BIT : 0) |
                     (s.promised != 0 ? VALTHOR_PROMISED_BIT : 0);
  }
};

}  // namespace

std::unique_ptr<Kit> makeValthorKit() { return std::make_unique<ValthorKit>(); }
