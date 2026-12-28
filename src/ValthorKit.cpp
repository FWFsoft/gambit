// Valthor, the Sovereign (Defender): docs/design/valthor-kit.md. Numbers in
// include/config/ValthorConfig.h.
//
// Q W E strike his target from three sources (Iron, Blood, Abyss) and each
// leaves a sigil orbiting him; he holds three. His domain is what makes him
// a tank: in it he takes far less damage and nothing moves him, outside it
// he takes hits like anyone else. Regent hands all of that to an ally.
//
// Invoke (F) crushes three sigils into one of ten spells
// (Arena::Tuning::valthorSpell). `perform` is the list: one case, one function
// a spell, so one can be swapped without touching the rest. Beacon (D) casts
// the last one again from a pylon, Scheme (Shift+E) and Contingency (Shift+F)
// hold one for later. Three spells are rituals: they run by themselves and
// grow, and every hit he takes shrinks them (struct Ritual).
//
// Kits are shared per character type, so his state lives in `state` by
// player id and is mirrored into the replicated fields (Arena::Tuning::
// VALTHOR_*).

#include <algorithm>
#include <cassert>
#include <cmath>
#include <iterator>
#include <map>
#include <memory>
#include <string>
#include <unordered_map>
#include <utility>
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
using Arena::Tuning::ValthorSpell;

class ValthorKit : public Kit {
public:
  static constexpr int Q = 1, W = 2, E = 3, PORTAL = 5, AEGIS = 6, SCHEME = 7,
                       REGENT = 8, BEACON = 10, INVOKE = 11, SPARE = 12,
                       DOMAIN_KEY = 13, CONTINGENCY = 14;
  static constexpr int SIGILS = Arena::Tuning::VALTHOR_SIGILS;

  // A spell kept for later, with The Whisper it was made under.
  struct Stored {
    ValthorSpell spell = ValthorSpell::None;
    ValthorSource whisper = ValthorSource::None;
  };
  struct Ritual {
    ValthorSpell spell = ValthorSpell::None;
    float size = 0.0f; // 0 to 1
    float leftMs = 0.0f;
    float tickMs = 0.0f;      // until it next acts
    float scale = 1.0f;       // Aegis, Usurp, or a Beacon's weaker copy
    uint32_t target = 0;      // Exsanguinate
    float x = 0.0f, y = 0.0f; // where it stands (his own: beside him)
    int slot = INVOKE;        // the button it is credited to
    bool regent = false;      // begun under a Regent (the sim compares)
    float ageMs = 0.0f, sizeMs = 0.0f, peak = 0.0f;
    bool on() const { return spell != ValthorSpell::None; }
    float strength() const {
      return scale * (V::RITUAL_FLOOR + (1.0f - V::RITUAL_FLOOR) * size * size);
    }
  };
  // One cast of a spell: from him, or from a Beacon.
  struct Casting {
    ValthorSpell spell = ValthorSpell::None;
    float x = 0.0f, y = 0.0f;
    float scale = 1.0f;
    int slot = INVOKE;
    bool beacon = false;
    Enemy *target = nullptr; // for the spells that need one
  };

  struct State {
    ValthorSource sigils[SIGILS] = {}; // oldest first; None: empty
    float domainX = 0.0f, domainY = 0.0f;
    bool placed = false;
    uint32_t regent = 0; // the ally who has the domain
    float regentMs = 0.0f;
    float aegisMs = 0.0f;
    // What Aegis swallowed and Usurp tore out, for his next spell.
    float power = 0.0f;
    bool spareUsed = false;
    float returnMs = 0.0f; // his armor is empty; he is on his way back
    bool promiseSpent = false;
    uint32_t promised = 0;                       // the ally with a second life
    ValthorSource promise = ValthorSource::None; // None with one of each
    uint32_t draining = 0;                       // back by Blood, and bleeding
    float drainMs = 0.0f;

    ValthorSpell last = ValthorSpell::None; // what a Beacon repeats
    float lastScale = 1.0f;
    Stored scheme, contingency;
    ValthorSource whisper = ValthorSource::None;
    float whisperMs = 0.0f;            // it goes quiet after this
    float whisperGapMs = 0.0f;         // fighting since the last one
    Ritual ritual;                     // his own, which hits shrink
    Ritual echo;                       // a Beacon's, which nothing can
    float blowsMs = 0.0f;              // All Blows Are Mine
    std::map<uint32_t, float> plated;  // Conscript: ally, ms left
    std::map<uint32_t, float> branded; // Tribute: enemy, ms left
    float brandHeal = 0.0f;
    std::vector<uint32_t> tied; // Bloodline
    float tiedMs = 0.0f, tiedShare = 0.0f;
    std::vector<uint32_t> kneeling; // Kneel: taunted when they rise
    float kneelMs = 0.0f;
    // Earned by the crew's hits, and paid together every SETTLE_MS.
    std::map<uint32_t, float> owedHeal, owedBlood;
    float settleMs = 0.0f;
    float herdMs = 0.0f; // a Regent draws whoever joins the fight

    // He fell: what he was performing falls with him.
    void drop() {
      ritual = echo = Ritual{};
      blowsMs = tiedMs = kneelMs = 0.0f;
      plated.clear();
      branded.clear();
      tied.clear();
      kneeling.clear();
      owedHeal.clear();
      owedBlood.clear();
    }
  };

  bool canCast(AbilitySystem &sys, const Player &self, int slot) override {
    const State &s = state[self.id];
    if (s.returnMs > 0.0f)
      return false;
    if (slot == REGENT)
      return s.regent == 0 && pickAlly(sys, self) != nullptr;
    if (slot == SPARE) {
      return !s.promiseSpent && full(s) && pickAlly(sys, self) != nullptr;
    }
    if (slot == DOMAIN_KEY)
      return s.regent == 0;
    if (slot == INVOKE)
      return full(s) && castable(sys, self, spellOf(s), V::SPELL_RANGE);
    if (slot == BEACON)
      return s.last != ValthorSpell::None;
    if (slot == SCHEME) {
      return s.scheme.spell == ValthorSpell::None
                 ? full(s)
                 : castable(sys, self, s.scheme.spell, V::SPELL_RANGE);
    }
    // Pressing it again with three sigils changes the plan.
    if (slot == CONTINGENCY)
      return full(s);
    return true;
  }

  bool aimAtTarget(AbilitySystem &sys, const Player &self, int slot, float &x,
                   float &y) override {
    const State &s = state[self.id];
    const ValthorSpell spell = slot == INVOKE   ? spellOf(s)
                               : slot == SCHEME ? s.scheme.spell
                                                : ValthorSpell::None;
    if (slot != Q && slot != W && slot != E && !needsEnemy(spell))
      return false;
    const Enemy *enemy = pickEnemy(
        sys, self,
        spell == ValthorSpell::None ? V::SOURCE_RANGE : V::SPELL_RANGE);
    if (!enemy)
      return false;
    x = enemy->x;
    y = enemy->y;
    return true;
  }

  void cast(AbilityContext &ctx, int slot) override {
    AbilitySystem &sys = ctx.sys;
    Player &self = ctx.self;
    State &s = state[self.id];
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
      Player *ally = pickAlly(sys, self);
      assert(ally && "canCast let The Spare through without an ally");
      s.promised = ally->id;
      s.promise = mostly(s);
      s.promiseSpent = true;
      for (ValthorSource &sigil : s.sigils)
        sigil = ValthorSource::None;
      sys.noteCastTarget(self.id, ally->id);
      sys.fxTether(self.x, self.y, ally->x, ally->y, 350.0f, theme(s.promise));
      sys.fxRing(ally->x, ally->y, 50.0f, theme(s.promise));
      break;
    }
    case DOMAIN_KEY:
      aimed(sys, self, V::DOMAIN_RANGE, s.domainX, s.domainY);
      sys.fxRing(s.domainX, s.domainY, V::DOMAIN_RADIUS, VfxTheme::Shadow);
      break;
    case INVOKE:
      invoke(sys, self, s, take(s), INVOKE);
      break;
    case SCHEME:
      if (s.scheme.spell == ValthorSpell::None) {
        s.scheme = take(s);
        self.cooldownMs[SCHEME] = 0.0f; // the release is what costs
        sys.fxRing(self.x, self.y, 40.0f, theme(s.scheme.spell));
      } else {
        const Stored stored = s.scheme;
        s.scheme = Stored{};
        invoke(sys, self, s, stored, SCHEME);
      }
      break;
    case CONTINGENCY:
      s.contingency = take(s);
      self.cooldownMs[CONTINGENCY] = 0.0f; // it costs when it fires
      sys.fxRing(self.x, self.y, 40.0f, theme(s.contingency.spell));
      break;
    case BEACON:
      beacon(sys, self, s);
      break;
    default:
      assert(false && "Valthor has no such button");
    }
    mirror(self, s);
  }

  // Aegis takes the whole hit, whatever its size, and is spent.
  float onTakeDamage(AbilitySystem &sys, Player &self, float damage,
                     uint32_t sourceEnemyId) override {
    State &s = state[self.id];
    if (damage <= 0.0f || sourceEnemyId == 0)
      return damage;
    if (s.aegisMs <= 0.0f) {
      if (self.intangibleMs <= 0.0f && s.ritual.on()) {
        s.ritual.size = std::max(0.0f, s.ritual.size - V::RITUAL_HIT);
        sys.kitNote(self.id, "ritual.hits");
      }
      return damage;
    }
    s.aegisMs = 0.0f;
    s.power += damage;
    sys.noteGuardSlot(AEGIS);
    sys.fxBurst(self.x, self.y, 50.0f, VfxTheme::Steel);
    sys.kitNote(self.id, "aegis.swallowed", damage);
    return 0.0f;
  }

  // The Spare, his own: once, the armor falls empty and he steps out of a
  // portal in his domain.
  bool onLethal(AbilitySystem &sys, Player &self) override {
    State &s = state[self.id];
    if (s.returnMs > 0.0f)
      return true;
    s.drop();
    if (s.spareUsed)
      return false;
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

  bool onAllyLethal(AbilitySystem &sys, Player &self, Player &ally) override {
    State &s = state[self.id];
    if (s.promised == 0 || s.promised != ally.id)
      return false;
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
    if (shield > 0.0f)
      sys.grantShield(ally, shield, V::IRON_SHIELD_MS);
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

  // All Blows Are Mine takes the whole hit; Conscript's plate mends whoever
  // wears it (him too).
  float onAllyAttacked(AbilitySystem &sys, Player &self, Player &ally,
                       Enemy &enemy, float damage) override {
    State &s = state[self.id];
    if (damage <= 0.0f || s.returnMs > 0.0f)
      return damage;
    // Two Valthors must not hand one hit back and forth.
    if (s.blowsMs > 0.0f && ally.id != self.id && !redirecting) {
      redirecting = true;
      sys.damagePlayer(self, damage, enemy.id, DamageFlag::Shared);
      redirecting = false;
      sys.noteGuardSlot(INVOKE);
      sys.kitNote(self.id, "blows.taken");
      return 0.0f;
    }
    if (s.plated.count(ally.id) && ally.shield > 0.0f)
      s.owedHeal[ally.id] += V::CONSCRIPT_HEAL;
    return damage;
  }

  // Everyone's direct hits: Tribute heals whoever hit the branded, Bloodline
  // carries part of it to the rest, and Dark Bargain takes its price.
  void onEnemyHit(AbilitySystem &sys, Player &self, Player &attacker,
                  Enemy &enemy, float damage) override {
    State &s = state[self.id];
    const bool isTied =
        s.tiedMs > 0.0f && std::count(s.tied.begin(), s.tied.end(), enemy.id);
    bool brand = s.branded.count(enemy.id) > 0;
    if (isTied) {
      for (uint32_t id : s.tied)
        brand = brand || s.branded.count(id) > 0;
      const float share =
          damage * s.tiedShare / static_cast<float>(s.tied.size() - 1);
      for (uint32_t id : s.tied) {
        if (id != enemy.id)
          s.owedBlood[id] += share;
      }
    }
    if (brand && attacker.isAlive())
      s.owedHeal[attacker.id] += s.brandHeal;
    for (const Ritual *deal : {&s.ritual, &s.echo}) {
      if (deal->spell != ValthorSpell::DarkBargain || !attacker.isAlive() ||
          std::hypot(attacker.x - self.x, attacker.y - self.y) >
              V::BARGAIN_RANGE)
        continue;
      const float before = attacker.health;
      const float floor =
          std::min(before, V::BARGAIN_STOPS_AT * attacker.maxHealth);
      attacker.health =
          std::max(floor, before - V::BARGAIN_COST * deal->strength());
      HealthLedger::record({attacker.id, HealthLedger::Cause::KitCost,
                            before - attacker.health, self.id, INVOKE});
      sys.kitNote(self.id, "bargain.cost", before - attacker.health);
    }
  }

  void tick(AbilitySystem &sys, Player &self, float dtMs) override {
    State &s = state[self.id];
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
    runSpells(sys, self, s, dtMs);

    if (s.regent != 0) {
      s.regentMs -= dtMs;
      Player *ally = sys.findPlayer(s.regent);
      if (s.regentMs <= 0.0f || !ally || ally->isDead() || self.isDead()) {
        s.regent = 0;
        s.regentMs = 0.0f;
        sys.fxRing(self.x, self.y, 60.0f, VfxTheme::Shadow);
      } else {
        s.domainX = ally->x;
        s.domainY = ally->y;
        shelter(self, *ally);
        s.herdMs -= dtMs;
        if (s.herdMs <= 0.0f)
          herd(sys, self, s);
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

  void onRoundStart(Player &self) override {
    state[self.id] = State{};
    mirror(self, state[self.id]);
  }

private:
  std::unordered_map<uint32_t, State> state;
  bool redirecting = false; // All Blows Are Mine is passing a hit on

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

  static VfxTheme theme(ValthorSpell spell) {
    return theme(Arena::Tuning::valthorMostly(spell));
  }

  static bool full(const State &s) {
    return s.sigils[0] != ValthorSource::None;
  }

  // The source at least two of the three sigils share; None for one of each.
  static ValthorSource mostly(const State &s) {
    assert(full(s));
    if (s.sigils[0] == s.sigils[1] || s.sigils[0] == s.sigils[2])
      return s.sigils[0];
    return s.sigils[1] == s.sigils[2] ? s.sigils[1] : ValthorSource::None;
  }

  // The domain's tank stats, for a moment: renewed every tick in it.
  static void shelter(const Player &self, Player &who) {
    who.shelterMs = 100.0f;
    who.shelterTaken = V::DOMAIN_TAKEN;
    who.shelterBy = self.id;
    who.shelterSlot = who.id == self.id ? DOMAIN_KEY : REGENT;
  }

  static bool alive(const Enemy &enemy) {
    return enemy.state != EnemyState::Dead && enemy.health > 0.0f &&
           !enemy.isPrisoner() && !Arena::isCivilian(enemy.type);
  }

  static bool fighting(AbilitySystem &sys, const Player &self) {
    for (const auto &[id, enemy] : sys.enemySystem().getEnemies()) {
      (void)id;
      if (alive(enemy) && enemy.targetPlayerId != 0 &&
          std::hypot(enemy.x - self.x, enemy.y - self.y) <= V::FIGHT_RANGE)
        return true;
    }
    return false;
  }

  // His target: the enemy under the cursor, else the one he has selected or
  // is attacking, else the nearest the cursor. In range only.
  static Enemy *pickEnemy(AbilitySystem &sys, const Player &self,
                          float range = V::SOURCE_RANGE) {
    const auto inRange = [&](const Enemy &enemy) {
      return alive(enemy) &&
             std::hypot(enemy.x - self.x, enemy.y - self.y) - enemy.radius <=
                 range;
    };
    Enemy *best = nullptr;
    float bestD = V::TARGET_SNAP;
    for (auto &[id, enemy] : sys.enemySystem().getEnemies()) {
      if (!inRange(enemy))
        continue;
      const float d =
          std::hypot(enemy.x - self.aimX, enemy.y - self.aimY) - enemy.radius;
      if (d < bestD || (d == bestD && best && id < best->id)) {
        bestD = d;
        best = &enemy;
      }
    }
    if (best && bestD <= V::TARGET_HOVER)
      return best;
    const bool attacksEnemy =
        (self.controlFlags &
         (ControlFlags::TargetMirror | ControlFlags::TargetAlly)) == 0;
    for (uint32_t named :
         {self.selectedEnemyId, attacksEnemy ? self.attackTargetId : 0u}) {
      Enemy *enemy = named != 0 ? sys.findEnemy(named) : nullptr;
      if (enemy && inRange(*enemy))
        return enemy;
    }
    return best;
  }

  // The crewmate under the cursor or selected. Never himself.
  static Player *pickAlly(AbilitySystem &sys, const Player &self) {
    const uint32_t id = self.hoverAllyId & ~HOVER_ALLY_SELECTED;
    Player *ally = id != 0 && id != self.id ? sys.findPlayer(id) : nullptr;
    if (!ally || ally->characterId == 0 || ally->isDead() ||
        std::hypot(ally->x - self.x, ally->y - self.y) > V::ALLY_RANGE)
      return nullptr;
    return ally;
  }

  // The spot under the cursor, no further than `range`.
  static void aimed(AbilitySystem &sys, const Player &self, float range,
                    float &x, float &y) {
    const float dx = self.aimX - self.x, dy = self.aimY - self.y;
    const float d = std::hypot(dx, dy);
    const float k = d > range ? range / d : 1.0f;
    x = self.x + dx * k;
    y = self.y + dy * k;
    sys.clampToWorld(x, y);
  }

  static void fist(AbilitySystem &sys, Player &self) {
    self.actionLockMs = 0.0f; // it must not swallow the next key
    Enemy *target = sys.findEnemy(self.castTargetId);
    if (!target || target->state == EnemyState::Dead)
      return;
    sys.fxBurst(target->x, target->y, 34.0f, VfxTheme::Steel);
    sys.damageEnemy(self.id, *target, V::FIST_DAMAGE,
                    DamageFlag::Basic | DamageFlag::Melee);
  }

  // Q W E. With nothing in reach the key still gives its sigil, so he can
  // prepare before a pull.
  static void source(AbilitySystem &sys, Player &self, State &s,
                     ValthorSource from) {
    for (int i = 0; i < SIGILS; i++) {
      // Oldest first, and packed to the end: a fourth pushes the first out.
      s.sigils[i] = i + 1 < SIGILS ? s.sigils[i + 1] : from;
    }
    Enemy *enemy = pickEnemy(sys, self);
    if (!enemy)
      return;
    const float x = enemy->x, y = enemy->y; // it may die of this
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

  static bool movable(const Enemy &enemy) {
    return !enemy.ccImmune && !enemy.bound && !enemy.egg &&
           Arena::enemyDef(enemy.type).tier != Arena::EnemyTier::Boss;
  }

  static void dropIntoDomain(AbilitySystem &sys, Player &self, const State &s,
                             Enemy &enemy, float offX, float offY) {
    float toX = s.domainX + offX, toY = s.domainY + offY;
    sys.clampToWorld(toX, toY);
    if (const CollisionSystem *solid = sys.collisionSystem())
      solid->pushOutOfTerrain(toX, toY, enemy.radius);
    enemy.x = toX;
    enemy.y = toY;
    sys.knockUpEnemy(enemy, V::PORTAL_FALL_MS);
    sys.enemySystem().addThreat(
        enemy.id, self.id, V::PORTAL_THREAT * sys.threatMultiplier(self), 0.0f);
  }

  // You Will Come to Me: everything on the portal drops into his domain,
  // spread as it stood. Bosses and anchors stay where they are.
  static void portal(AbilitySystem &sys, Player &self, State &s) {
    float x, y;
    aimed(sys, self, V::PORTAL_RANGE, x, y);
    sys.fxRing(x, y, V::DOMAIN_RADIUS, VfxTheme::Shadow);
    sys.fxRing(s.domainX, s.domainY, V::DOMAIN_RADIUS, VfxTheme::Shadow);
    int caught = 0;
    sys.enemiesInCircle(x, y, V::DOMAIN_RADIUS, [&](Enemy &enemy) {
      if (!alive(enemy) || !movable(enemy))
        return;
      // Two thirds of the spread: well inside, not on the edge.
      dropIntoDomain(sys, self, s, enemy, (enemy.x - x) * 0.66f,
                     (enemy.y - y) * 0.66f);
      caught++;
    });
    sys.kitNote(self.id, "portal.caught", static_cast<float>(caught));
  }

  // Regent: the ally has the domain, and everything in the fight on his
  // screen goes for them. Packs still asleep are left asleep.
  static void crown(AbilitySystem &sys, Player &self, State &s) {
    Player *ally = pickAlly(sys, self);
    assert(ally && "canCast let Regent through without an ally");
    s.regent = ally->id;
    s.regentMs = V::REGENT_MS;
    s.domainX = ally->x;
    s.domainY = ally->y;
    sys.noteCastTarget(self.id, ally->id);
    sys.fxTether(self.x, self.y, ally->x, ally->y, 450.0f, VfxTheme::Shadow);
    sys.fxRing(ally->x, ally->y, V::DOMAIN_RADIUS, VfxTheme::Shadow);
    herd(sys, self, s);
  }

  // Everything in the fight goes for the Regent, and whatever joins it later.
  static void herd(AbilitySystem &sys, Player &self, State &s) {
    assert(s.regent != 0 && s.regentMs > 0.0f);
    s.herdMs = V::SETTLE_MS;
    sys.enemiesNear(self.x, self.y, V::REGENT_SIGHT, [&](Enemy &enemy) {
      if (alive(enemy) && enemy.targetPlayerId != 0 &&
          !(enemy.tauntedBy == s.regent && enemy.tauntMs > 0.0f))
        sys.tauntEnemy(s.regent, enemy, s.regentMs);
    });
  }

  // ---- the ten spells ------------------------------------------------------

  static ValthorSpell spellOf(const State &s) {
    return Arena::Tuning::valthorSpell(s.sigils[0], s.sigils[1], s.sigils[2]);
  }
  static bool needsEnemy(ValthorSpell spell) {
    return spell == ValthorSpell::Summons ||
           spell == ValthorSpell::Exsanguinate ||
           spell == ValthorSpell::Tribute || spell == ValthorSpell::Bloodline ||
           spell == ValthorSpell::Usurp;
  }
  static bool castable(AbilitySystem &sys, const Player &self,
                       ValthorSpell spell, float range) {
    return !needsEnemy(spell) || pickEnemy(sys, self, range) != nullptr;
  }
  // The nearest enemy already fighting, for casts he does not aim himself.
  static Enemy *nearestFoe(AbilitySystem &sys, float x, float y, float range) {
    Enemy *best = nullptr;
    float bestD = range;
    for (auto &[id, enemy] : sys.enemySystem().getEnemies()) {
      if (!alive(enemy) || enemy.targetPlayerId == 0)
        continue;
      const float d = std::hypot(enemy.x - x, enemy.y - y) - enemy.radius;
      if (d < bestD || (d == bestD && best && id < best->id)) {
        bestD = d;
        best = &enemy;
      }
    }
    return best;
  }

  // Three sigils become a spell, and The Whisper goes with it if it fits
  // (Dark Bargain is made of all three, so it always does).
  static Stored take(State &s) {
    assert(full(s));
    Stored made;
    made.spell = spellOf(s);
    const ValthorSource mostlyOf = Arena::Tuning::valthorMostly(made.spell);
    if (s.whisper != ValthorSource::None &&
        (mostlyOf == s.whisper || mostlyOf == ValthorSource::None)) {
      made.whisper = s.whisper;
      s.whisper = ValthorSource::None;
      s.whisperGapMs = 0.0f;
    }
    for (ValthorSource &sigil : s.sigils)
      sigil = ValthorSource::None;
    return made;
  }

  // He casts one: from three sigils, from Scheme, or Contingency casts it.
  void invoke(AbilitySystem &sys, Player &self, State &s, const Stored &made,
              int slot) {
    Casting cast;
    cast.spell = made.spell;
    cast.slot = slot;
    cast.x = self.x;
    cast.y = self.y;
    if (needsEnemy(made.spell)) {
      cast.target = pickEnemy(sys, self, V::SPELL_RANGE);
      if (!cast.target && slot == CONTINGENCY)
        cast.target = nearestFoe(sys, self.x, self.y, V::SPELL_RANGE);
      if (!cast.target)
        return;
    }
    // Usurp adds to the power instead of spending it.
    if (made.spell != ValthorSpell::Usurp) {
      cast.scale = 1.0f + std::min(1.0f, s.power / V::POWER_FULL);
      s.power = 0.0f;
    }
    s.last = made.spell;
    s.lastScale = cast.scale;
    whisperOf(sys, self, made.whisper, cast.target);
    perform(sys, self, s, cast);
  }

  // The pylon: his last spell again, from where it stands.
  void beacon(AbilitySystem &sys, Player &self, State &s) {
    Casting cast;
    cast.spell = s.last;
    cast.slot = BEACON;
    cast.beacon = true;
    cast.scale = s.lastScale;
    aimed(sys, self, V::BEACON_RANGE, cast.x, cast.y);
    const bool ritual = Arena::Tuning::valthorIsRitual(s.last);
    AbilitySystem::Zone pylon;
    pylon.ownerId = self.id;
    pylon.x = cast.x;
    pylon.y = cast.y;
    pylon.radius = 46.0f;
    pylon.lifeMs = ritual ? ritualMs(s.last) : V::BEACON_STANDS_MS;
    pylon.theme = VfxTheme::Steel;
    pylon.variant = 2;
    sys.spawnZone(pylon);
    sys.fxLob(self.x, self.y, cast.x, cast.y, 30.0f, 200.0f, VfxTheme::Steel,
              0);
    sys.fxBurst(cast.x, cast.y, 60.0f, theme(s.last));
    if (needsEnemy(s.last)) {
      cast.target = nearestFoe(sys, cast.x, cast.y, V::BEACON_REACH);
      if (!cast.target)
        return;
    }
    perform(sys, self, s, cast);
  }

  // For the sim's notes.
  static const char *noteName(ValthorSpell spell) {
    static constexpr const char *NAMES[] = {
        "none",      "blows", "conscript", "summons", "exsanguinate", "tribute",
        "bloodline", "hand",  "kneel",     "usurp",   "bargain"};
    static_assert(std::size(NAMES) == Arena::Tuning::VALTHOR_SPELLS + 1);
    return NAMES[static_cast<int>(spell)];
  }

  // His spell as the player reads it, for the sim's ability timeline.
  static const char *spellName(ValthorSpell spell) {
    return Arena::valthorSpellText(static_cast<int>(spell)).name;
  }

  // The spells that deal damage note it under the button that cast them, so
  // the sim's charts can split Invoke's bar by spell. `dealt` includes
  // overkill; the charts count what the enemy had left, as the ledger does.
  static void notePart(AbilitySystem &sys, const Player &self, int slot,
                       ValthorSpell spell, float dealt, float healthBefore) {
    sys.kitNote(self.id,
                "part." + std::to_string(slot) + "." + spellName(spell),
                std::min(dealt, healthBefore));
  }

  void perform(AbilitySystem &sys, Player &self, State &s,
               const Casting &cast) {
    const std::string name = noteName(cast.spell);
    sys.kitNote(self.id, "cast." + name);
    sys.pressNote(self.id, cast.slot, spellName(cast.spell));
    switch (cast.spell) {
    case ValthorSpell::AllBlowsAreMine:
      s.blowsMs = std::max(s.blowsMs, V::BLOWS_MS * cast.scale);
      sys.fxRing(self.x, self.y, 120.0f, VfxTheme::Steel);
      for (auto &[id, ally] : sys.allPlayers()) {
        if (id != self.id && ally.characterId != 0 && ally.isAlive())
          sys.fxTether(ally.x, ally.y, self.x, self.y, 500.0f, VfxTheme::Steel);
      }
      break;
    case ValthorSpell::Conscript:
      conscript(sys, self, s, cast);
      break;
    case ValthorSpell::Summons:
      summon(sys, self, s, cast);
      break;
    case ValthorSpell::Tribute:
      s.branded[cast.target->id] = V::TRIBUTE_MS;
      s.brandHeal = V::TRIBUTE_HEAL * cast.scale;
      sys.fxBurst(cast.target->x, cast.target->y, 60.0f, VfxTheme::Blood);
      break;
    case ValthorSpell::Bloodline:
      bloodline(sys, self, s, cast);
      break;
    case ValthorSpell::Kneel:
      kneel(sys, self, s, cast);
      break;
    case ValthorSpell::Usurp:
      usurp(sys, self, s, cast);
      break;
    case ValthorSpell::Exsanguinate:
    case ValthorSpell::HandBelow:
    case ValthorSpell::DarkBargain:
      begin(sys, self, s, cast);
      break;
    case ValthorSpell::None:
      assert(false && "not a spell");
    }
  }

  static void conscript(AbilitySystem &sys, Player &self, State &s,
                        const Casting &cast) {
    // From a Beacon: whoever near it is worst off.
    Player *wearer = cast.beacon
                         ? mostHurt(sys, cast.x, cast.y, V::BEACON_REACH, 0)
                         : pickAlly(sys, self);
    if (!wearer)
      wearer = &self;
    s.plated[wearer->id] = V::CONSCRIPT_MS;
    sys.grantShield(*wearer, V::CONSCRIPT_SHIELD * cast.scale, V::CONSCRIPT_MS);
    if (wearer != &self) {
      sys.noteCastTarget(self.id, wearer->id);
      sys.fxTether(cast.x, cast.y, wearer->x, wearer->y, 300.0f,
                   VfxTheme::Steel);
    }
  }

  static void summon(AbilitySystem &sys, Player &self, const State &s,
                     const Casting &cast) {
    Enemy &enemy = *cast.target;
    sys.fxTether(enemy.x, enemy.y, s.domainX, s.domainY, 350.0f,
                 VfxTheme::Steel);
    if (sys.enemySystem().interrupt(enemy, self.id))
      sys.kitNote(self.id, "summons.interrupts");
    if (movable(enemy))
      dropIntoDomain(sys, self, s, enemy, 0.0f, 0.0f);
  }

  static void bloodline(AbilitySystem &sys, const Player &self, State &s,
                        const Casting &cast) {
    s.tied.assign(1, cast.target->id);
    s.tiedMs = V::BLOODLINE_MS;
    s.tiedShare = V::BLOODLINE_SHARE * cast.scale;
    std::vector<std::pair<float, uint32_t>> near;
    for (const auto &[id, enemy] : sys.enemySystem().getEnemies()) {
      const float d =
          std::hypot(enemy.x - cast.target->x, enemy.y - cast.target->y);
      if (id != cast.target->id && alive(enemy) && d <= V::BLOODLINE_RADIUS)
        near.push_back({d, id});
    }
    std::sort(near.begin(), near.end());
    for (const auto &[d, id] : near) {
      if (s.tied.size() < V::BLOODLINE_MOST)
        s.tied.push_back(id);
    }
    sys.kitNote(self.id, "bloodline.tied", static_cast<float>(s.tied.size()));
  }

  static void kneel(AbilitySystem &sys, Player &self, State &s,
                    const Casting &cast) {
    const float x = cast.beacon ? cast.x : s.domainX;
    const float y = cast.beacon ? cast.y : s.domainY;
    s.kneeling.clear();
    s.kneelMs = V::KNEEL_MS * cast.scale;
    sys.fxRing(x, y, V::DOMAIN_RADIUS, VfxTheme::Shadow);
    sys.enemiesInCircle(x, y, V::DOMAIN_RADIUS, [&](Enemy &enemy) {
      if (!alive(enemy))
        return;
      s.kneeling.push_back(enemy.id);
      sys.fxBurst(enemy.x, enemy.y, 34.0f, VfxTheme::Shadow);
      sys.applyToEnemy(enemy, EffectType::Stunned, 1, self.id, s.kneelMs);
    });
    sys.kitNote(self.id, "kneel.caught", static_cast<float>(s.kneeling.size()));
  }

  static void usurp(AbilitySystem &sys, Player &self, State &s,
                    const Casting &cast) {
    Enemy &enemy = *cast.target;
    int taken = enemy.frenzy;
    enemy.frenzy = 0;
    if (enemy.evolved)
      taken++;
    enemy.evolved = false;
    std::vector<EffectType> buffs;
    for (const EffectInstance &effect :
         sys.effects().getEnemyEffects(enemy.id).effects) {
      if (EffectRegistry::getCategory(effect.type) != EffectCategory::Buff)
        continue;
      buffs.push_back(effect.type);
      taken += std::max<int>(1, effect.stacks);
    }
    for (EffectType type : buffs)
      sys.effects().removeEffect(enemy.id, true, type);
    sys.fxTether(enemy.x, enemy.y, self.x, self.y, 400.0f, VfxTheme::Shadow);
    if (taken > 0) {
      s.power += V::USURP_POWER * static_cast<float>(taken);
      sys.kitNote(self.id, "usurp.stacks", static_cast<float>(taken));
      return;
    }
    sys.applyToEnemy(enemy, EffectType::Weakened, V::USURP_WEAKENED, self.id,
                     V::USURP_MS);
    sys.applyToPlayer(self, EffectType::Empowered, V::USURP_EMPOWERED, self.id,
                      V::USURP_MS);
  }

  // What The Whisper adds to the spell it was waiting for.
  static void whisperOf(AbilitySystem &sys, Player &self, ValthorSource source,
                        Enemy *target) {
    if (source == ValthorSource::None)
      return;
    sys.kitNote(self.id, "whisper.used");
    if (source == ValthorSource::Abyss) {
      if (!target)
        target = pickEnemy(sys, self, V::SPELL_RANGE);
      if (!target)
        return;
      sys.applyToEnemy(*target, EffectType::Snared, 1, self.id,
                       V::WHISPER_HOLD_MS);
      sys.applyToEnemy(*target, EffectType::Vulnerable, V::WHISPER_VULNERABLE,
                       self.id, V::WHISPER_VULNERABLE_MS);
      return;
    }
    for (auto &[id, ally] : sys.allPlayers()) {
      (void)id;
      if (ally.characterId == 0 || ally.isDead())
        continue;
      if (source == ValthorSource::Iron) {
        sys.grantShield(ally, V::WHISPER_SHIELD, V::WHISPER_SHIELD_MS);
      } else {
        sys.healPlayer(self.id, ally, V::WHISPER_HEAL, false);
      }
    }
  }

  // The living crewmate furthest from full, but for `except`; null when no
  // one in reach is hurt.
  static Player *mostHurt(AbilitySystem &sys, float x, float y, float range,
                          uint32_t except) {
    Player *worst = nullptr;
    float share = 1.0f;
    for (auto &[id, ally] : sys.allPlayers()) {
      if (id == except || ally.characterId == 0 || ally.isDead() ||
          std::hypot(ally.x - x, ally.y - y) > range)
        continue;
      const float at = ally.health / ally.maxHealth;
      if (at < share || (at == share && worst && id < worst->id)) {
        share = at;
        worst = &ally;
      }
    }
    return worst;
  }

  // ---- rituals
  // ---------------------------------------------------------------

  static float ritualMs(ValthorSpell spell) {
    assert(Arena::Tuning::valthorIsRitual(spell));
    return spell == ValthorSpell::HandBelow      ? V::HAND_MS
           : spell == ValthorSpell::Exsanguinate ? V::EXSANGUINATE_MS
                                                 : V::BARGAIN_MS;
  }

  static void begin(AbilitySystem &sys, Player &self, State &s,
                    const Casting &cast) {
    Ritual &r = cast.beacon ? s.echo : s.ritual;
    end(sys, self, r); // a new one takes the place of the old
    r.spell = cast.spell;
    r.leftMs = ritualMs(cast.spell);
    r.tickMs = V::RITUAL_TICK_MS;
    r.scale = cast.scale * (cast.beacon ? V::BEACON_RITUAL : 1.0f);
    r.target = cast.target ? cast.target->id : 0;
    r.x = cast.x;
    r.y = cast.y;
    r.slot = cast.slot;
    r.regent = s.regent != 0;
    sys.fxRing(cast.x, cast.y, 100.0f, theme(cast.spell));
  }

  // For the sim: how a ritual fared once a Regent had the danger, without
  // one, and by Beacon. One begun alone counts as alone until the Regent.
  static std::string kindOf(const Ritual &r) {
    const std::string how = r.slot == BEACON ? "beacon"
                            : r.regent       ? "regent"
                                             : "alone";
    return "ritual." + how + "." + noteName(r.spell) + ".";
  }

  static void end(AbilitySystem &sys, const Player &self, Ritual &r) {
    if (r.on() && r.ageMs > 0.0f) {
      const std::string kind = kindOf(r);
      sys.kitNote(self.id, kind + "count");
      sys.kitNote(self.id, kind + "peak", r.peak);
      sys.kitNote(self.id, kind + "seconds", r.ageMs / 1000.0f);
      sys.kitNote(self.id, kind + "size", r.sizeMs / 1000.0f);
      if (r.peak >= 0.999f)
        sys.kitNote(self.id, kind + "full");
    }
    r = Ritual{};
  }

  static void runRitual(AbilitySystem &sys, Player &self, State &s, Ritual &r,
                        float dtMs) {
    if (!r.on())
      return;
    r.leftMs -= dtMs;
    if (r.leftMs <= 0.0f) {
      end(sys, self, r);
      return;
    }
    const float rate =
        s.regent != 0 && r.slot != BEACON ? V::REGENT_GROWTH : 1.0f;
    r.size = std::min(1.0f, r.size + rate * dtMs / V::RITUAL_FULL_MS);
    r.peak = std::max(r.peak, r.size);
    r.ageMs += dtMs;
    r.sizeMs += r.size * dtMs;
    if (r.slot != BEACON) {
      r.x = self.x + (r.spell == ValthorSpell::HandBelow ? V::HAND_OFFSET : 0);
      r.y = self.y;
      // Handing over the hits after it began counts as well.
      if (s.regent != 0)
        r.regent = true;
    }
    r.tickMs -= dtMs;
    if (r.tickMs > 0.0f)
      return;
    AbilitySystem::CreditSlot credit(sys, self.id, r.slot);
    switch (r.spell) {
    case ValthorSpell::Exsanguinate:
      r.tickMs += V::RITUAL_TICK_MS;
      exsanguinate(sys, self, r);
      break;
    case ValthorSpell::HandBelow:
      r.tickMs += V::HAND_EVERY_MS;
      handBlow(sys, self, r);
      break;
    default:
      r.tickMs += V::RITUAL_TICK_MS;
      bargain(sys, self, r);
    }
  }

  static void exsanguinate(AbilitySystem &sys, Player &self, Ritual &r) {
    Enemy *enemy = sys.findEnemy(r.target);
    if (!enemy || !alive(*enemy) ||
        std::hypot(enemy->x - r.x, enemy->y - r.y) > V::EXSANGUINATE_RANGE) {
      end(sys, self, r);
      return;
    }
    const float before = enemy->health;
    const float missing = 1.0f - before / enemy->maxHealth;
    sys.fxTether(enemy->x, enemy->y, r.x, r.y, V::RITUAL_TICK_MS + 60.0f,
                 VfxTheme::Blood);
    const float dealt = sys.damageEnemy(
        self.id, *enemy,
        (V::EXSANGUINATE_DAMAGE + V::EXSANGUINATE_DYING * missing) *
            r.strength(),
        DamageFlag::Dot | DamageFlag::Proc | DamageFlag::NoPoise);
    notePart(sys, self, r.slot, r.spell, dealt, before);
    sys.kitNote(self.id, "damage.exsanguinate", dealt);
    sys.kitNote(self.id, kindOf(r) + "damage", dealt);
    const float life = dealt * V::EXSANGUINATE_HEAL;
    const float held = std::min(life, self.maxHealth - self.health);
    if (held > 0.0f)
      sys.healPlayer(self.id, self, held, false);
    if (life - held > 0.5f) {
      if (Player *ally =
              mostHurt(sys, self.x, self.y, V::BARGAIN_RANGE, self.id)) {
        sys.fxTether(self.x, self.y, ally->x, ally->y, 300.0f, VfxTheme::Blood);
        sys.healPlayer(self.id, *ally, life - held, false);
      }
    }
  }

  static void handBlow(AbilitySystem &sys, Player &self, Ritual &r) {
    Enemy *enemy =
        r.slot == BEACON ? nullptr : pickEnemy(sys, self, V::HAND_REACH);
    if (!enemy)
      enemy = nearestFoe(sys, r.x, r.y, V::HAND_REACH);
    if (!enemy)
      return;
    const float x = enemy->x, y = enemy->y;
    sys.fxTether(r.x, r.y, x, y, 220.0f, VfxTheme::Shadow);
    sys.fxBurst(x, y, 40.0f + 80.0f * r.size, VfxTheme::Shadow);
    sys.fxRing(x, y, 40.0f + 80.0f * r.size, VfxTheme::Steel);
    const float before = enemy->health;
    const float dealt =
        sys.damageEnemy(self.id, *enemy, V::HAND_DAMAGE * r.strength());
    notePart(sys, self, r.slot, r.spell, dealt, before);
    sys.kitNote(self.id, kindOf(r) + "blows");
    sys.kitNote(self.id, "damage.hand", dealt);
    sys.kitNote(self.id, kindOf(r) + "damage", dealt);
  }

  static void bargain(AbilitySystem &sys, Player &self, const Ritual &r) {
    const int stacks = std::clamp(
        static_cast<int>(std::lround(V::BARGAIN_EMPOWERED * r.strength())), 1,
        V::BARGAIN_EMPOWERED);
    for (auto &[id, ally] : sys.allPlayers()) {
      if (ally.characterId == 0 || ally.isDead() ||
          std::hypot(ally.x - r.x, ally.y - r.y) > V::BARGAIN_RANGE)
        continue;
      EffectInstance *on = sys.effects().mutableEffects(id, false).findEffect(
          EffectType::Empowered);
      const int now = on ? on->stacks : 0;
      if (now < stacks) {
        sys.applyToPlayer(ally, EffectType::Empowered, stacks - now, self.id,
                          V::RITUAL_TICK_MS * 2.0f);
      } else if (on->sourceId == self.id) {
        // Shrunk by a hit, or held: his stacks follow it down.
        on->stacks = static_cast<uint8_t>(stacks);
        on->remainingDuration =
            std::max(on->remainingDuration, V::RITUAL_TICK_MS * 2.0f);
      }
      sys.fxRing(ally.x, ally.y, 24.0f + 8.0f * static_cast<float>(stacks),
                 VfxTheme::Blood);
    }
  }

  // Everything his spells do on their own clock.
  void runSpells(AbilitySystem &sys, Player &self, State &s, float dtMs) {
    whisperTick(sys, self, s, dtMs);
    if (s.returnMs <= 0.0f && self.isAlive() &&
        s.contingency.spell != ValthorSpell::None &&
        self.health < V::CONTINGENCY_AT * self.maxHealth) {
      const Stored plan = s.contingency;
      // One that has no enemy to act on waits for one.
      if (!needsEnemy(plan.spell) ||
          nearestFoe(sys, self.x, self.y, V::SPELL_RANGE)) {
        s.contingency = Stored{};
        self.cooldownMs[CONTINGENCY] = V::CONTINGENCY_COOLDOWN_MS;
        AbilitySystem::CreditSlot credit(sys, self.id, CONTINGENCY);
        sys.kitNote(self.id, "contingency.fired");
        invoke(sys, self, s, plan, CONTINGENCY);
      }
    }
    runRitual(sys, self, s, s.ritual, dtMs);
    runRitual(sys, self, s, s.echo, dtMs);
    s.blowsMs = std::max(0.0f, s.blowsMs - dtMs);
    s.tiedMs = std::max(0.0f, s.tiedMs - dtMs);
    s.tied.erase(std::remove_if(s.tied.begin(), s.tied.end(),
                                [&](uint32_t id) {
                                  const Enemy *enemy = sys.findEnemy(id);
                                  return !enemy || !alive(*enemy);
                                }),
                 s.tied.end());
    if (s.tied.size() < 2)
      s.tiedMs = 0.0f;
    for (auto *marks : {&s.plated, &s.branded}) {
      for (auto it = marks->begin(); it != marks->end();) {
        it->second -= dtMs;
        it = it->second <= 0.0f ? marks->erase(it) : std::next(it);
      }
    }
    if (s.kneelMs > 0.0f) {
      s.kneelMs -= dtMs;
      if (s.kneelMs <= 0.0f) {
        const uint32_t holder = s.regent != 0 ? s.regent : self.id;
        for (uint32_t id : s.kneeling) {
          Enemy *enemy = sys.findEnemy(id);
          if (enemy && alive(*enemy))
            sys.tauntEnemy(holder, *enemy, V::KNEEL_TAUNT_MS);
        }
        s.kneeling.clear();
      }
    }
    s.settleMs -= dtMs;
    if (s.settleMs <= 0.0f)
      settle(sys, self, s);
  }

  static void settle(AbilitySystem &sys, Player &self, State &s) {
    s.settleMs = V::SETTLE_MS;
    AbilitySystem::CreditSlot credit(sys, self.id, INVOKE);
    const auto heals = std::exchange(s.owedHeal, {});
    const auto blood = std::exchange(s.owedBlood, {});
    for (const auto &[id, amount] : heals) {
      Player *ally = sys.findPlayer(id);
      if (ally && ally->isAlive())
        sys.kitNote(self.id, "heal.marks",
                    sys.healPlayer(self.id, *ally, amount, false));
    }
    for (const auto &[id, amount] : blood) {
      Enemy *enemy = sys.findEnemy(id);
      if (!enemy || !alive(*enemy) || amount <= 0.0f)
        continue;
      const float before = enemy->health;
      const float dealt = sys.damageEnemy(
          self.id, *enemy, amount,
          DamageFlag::Dot | DamageFlag::Proc | DamageFlag::NoPoise);
      notePart(sys, self, INVOKE, ValthorSpell::Bloodline, dealt, before);
      sys.kitNote(self.id, "damage.bloodline", dealt);
    }
    // Who is branded and who is tied, for everyone to see.
    for (const auto &[id, left] : s.branded) {
      const Enemy *enemy = sys.findEnemy(id);
      if (enemy && alive(*enemy) && std::fmod(left, 1000.0f) < V::SETTLE_MS)
        sys.fxRing(enemy->x, enemy->y, enemy->radius + 26.0f, VfxTheme::Blood);
    }
    if (s.tiedMs > 0.0f && std::fmod(s.tiedMs, 1000.0f) < V::SETTLE_MS) {
      const Enemy *from = sys.findEnemy(s.tied.front());
      for (size_t i = 1; from && i < s.tied.size(); i++) {
        if (const Enemy *to = sys.findEnemy(s.tied[i]))
          sys.fxTether(from->x, from->y, to->x, to->y, 700.0f, VfxTheme::Blood);
      }
    }
  }

  static void whisperTick(AbilitySystem &sys, Player &self, State &s,
                          float dtMs) {
    if (s.whisper != ValthorSource::None) {
      s.whisperMs -= dtMs;
      if (s.whisperMs > 0.0f)
        return;
      s.whisper = ValthorSource::None;
      s.whisperGapMs = 0.0f;
    }
    if (!fighting(sys, self))
      return;
    s.whisperGapMs += dtMs;
    if (s.whisperGapMs < V::WHISPER_EVERY_MS)
      return;
    s.whisper = static_cast<ValthorSource>(
        1 + std::min(2, static_cast<int>(sys.random01() * 3.0f)));
    s.whisperMs = V::WHISPER_HELD_MS;
  }

  // Back by Blood: their life runs out again unless a healer outruns it.
  static void drain(AbilitySystem &sys, Player &self, State &s, float dtMs) {
    if (s.draining == 0)
      return;
    Player *ally = sys.findPlayer(s.draining);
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

  static void mirror(Player &self, const State &s) {
    using namespace Arena::Tuning;
    self.kitMode = valthorPackSigils(s.sigils[0], s.sigils[1], s.sigils[2]);
    if (s.aegisMs > 0.0f)
      self.kitMode |= VALTHOR_AEGIS_BIT;
    if (s.returnMs > 0.0f)
      self.kitMode |= VALTHOR_RETURNING_BIT;
    self.kitMeter = static_cast<uint8_t>(std::min(255.0f, std::ceil(s.power)));
    self.kitX = s.domainX;
    self.kitY = s.domainY;
    self.propX = s.placed ? 1.0f + static_cast<float>(s.last) : 0.0f;
    self.resource = static_cast<uint8_t>(std::lround(s.ritual.size * 255.0f));
    self.propY = s.regentMs;
    self.linkId = s.regent;
    self.kitDetail = (s.spareUsed ? VALTHOR_SPARE_USED_BIT : 0) |
                     (s.promiseSpent ? VALTHOR_PROMISE_USED_BIT : 0) |
                     (s.promised != 0 ? VALTHOR_PROMISED_BIT : 0) |
                     valthorPackDetail(s.ritual.spell, s.whisper,
                                       s.scheme.spell, s.contingency.spell);
  }
};

} // namespace

std::unique_ptr<Kit> makeValthorKit() { return std::make_unique<ValthorKit>(); }
