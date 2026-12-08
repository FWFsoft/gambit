#pragma once

// Where the crew's health goes (H4 follow-up, #126). Every place that takes
// health from a hero reports the health it actually took (after shields)
// with a cause. Nothing in the game reads this: ArenaSim sets a sink and
// sums it, and with no sink set record() does nothing.

#include <cstdint>
#include <functional>

namespace HealthLedger {

enum class Cause : uint8_t {
  EnemyHit,        // a hit from an enemy still on the field (detail: kind)
  EnemyHitOrphan,  // a shot or blast landing after its enemy died or left
  EnemyHazard,     // an enemy's lingering ground or aura damage (detail: kind)
  ZoneDamage,      // outside the finale's shield
  Shared,          // a crewmate's hit passed on to this hero
  EffectDot,       // Wound or Poison ticking (detail: EffectType)
  DeferredHits,    // Slow Burn paying out hits it held back
  KitCost,         // health a kit spends on purpose (Volgore's bleed)
  KitForm,         // a kit changing bodies (Gravon's blade and host)
  Other,           // any other damagePlayer call (lab tools)
  Count
};

inline const char* causeName(Cause cause) {
  switch (cause) {
    case Cause::EnemyHit: return "enemy hits";
    case Cause::EnemyHitOrphan: return "hits after the enemy died";
    case Cause::EnemyHazard: return "enemy hazards (ground, aura)";
    case Cause::ZoneDamage: return "outside the finale shield";
    case Cause::Shared: return "shared from a crewmate";
    case Cause::EffectDot: return "Wound / Poison ticks";
    case Cause::DeferredHits: return "Slow Burn (held-back hits)";
    case Cause::KitCost: return "kit health costs";
    case Cause::KitForm: return "kit body swaps";
    case Cause::Other: return "other";
    case Cause::Count: break;
  }
  return "?";
}

struct Entry {
  uint32_t playerId = 0;
  Cause cause = Cause::Other;
  float amount = 0.0f;   // health actually lost
  uint32_t sourceId = 0;  // enemy id; for EffectDot whoever applied it
  int detail = -1;        // EnemyKind (hits) or EffectType (EffectDot)
};

using Sink = std::function<void(const Entry&)>;

inline Sink& sink() {
  static Sink current;
  return current;
}

inline void record(const Entry& entry) {
  if (entry.amount > 0.0f && sink()) sink()(entry);
}

// Wound and Poison stacks added to a hero, and by whom. A Wound instance
// keeps the id of whoever opened it, so its ticks alone cannot say who
// stacked it up; ArenaSim splits each tick by these.
struct Stacks {
  uint32_t playerId = 0;
  int effect = -1;        // EffectType
  uint32_t sourceId = 0;  // enemy or hero id; 0 for the world
  int added = 0;
  const char* via = "applied";  // "applied", "doubled" or "amplified"
};

using StacksSink = std::function<void(const Stacks&)>;

inline StacksSink& stacksSink() {
  static StacksSink current;
  return current;
}

inline void recordStacks(const Stacks& stacks) {
  if (stacks.added > 0 && stacksSink()) stacksSink()(stacks);
}

// Tags damagePlayer calls made inside it with a cause it cannot work out
// from its arguments (the finale's zone).
inline Cause*& overrideSlot() {
  static Cause* slot = nullptr;
  return slot;
}

// The detail to go with it (-1: work it out as usual).
inline int& overrideDetail() {
  static int detail = -1;
  return detail;
}

class Scope {
 public:
  explicit Scope(Cause cause, int detail = -1)
      : cause(cause), previous(overrideSlot()),
        previousDetail(overrideDetail()) {
    overrideSlot() = &this->cause;
    overrideDetail() = detail;
  }
  ~Scope() {
    overrideSlot() = previous;
    overrideDetail() = previousDetail;
  }
  Scope(const Scope&) = delete;
  Scope& operator=(const Scope&) = delete;

 private:
  Cause cause;
  Cause* previous;
  int previousDetail;
};

}  // namespace HealthLedger
