#pragma once

#include <cstdint>
#include <functional>
#include <unordered_map>

#include "Effect.h"
#include "EffectInstance.h"

// Forward declarations
struct Player;
struct Enemy;
class EnemySystem;

// Server-authoritative effect manager
class EffectManager {
 public:
  EffectManager();

  // Stat modifiers calculated from active effects
  struct StatModifiers {
    float movementSpeedMultiplier;  // 1.0 = normal speed
    float damageDealtMultiplier;    // 1.0 = normal damage
    float damageTakenMultiplier;    // 1.0 = normal damage taken
    bool canMove;                   // Can the entity move?
    bool canUseAbilities;  // Can the entity use abilities? (not silenced)
    bool canAct;           // Can the entity act at all? (not stunned)

    StatModifiers()
        : movementSpeedMultiplier(1.0f),
          damageDealtMultiplier(1.0f),
          damageTakenMultiplier(1.0f),
          canMove(true),
          canUseAbilities(true),
          canAct(true) {}
  };

  void setPlayerHealingEnabled(bool enabled) { playerHealingEnabled = enabled; }

  // Update all active effects (tick durations, apply DoT/HoT)
  void update(float deltaTime, std::unordered_map<uint32_t, Player>& players,
              std::unordered_map<uint32_t, Enemy>& enemies,
              EnemySystem* enemySystem = nullptr);

  // Apply effect to player
  // refresh = false: new stacks join an existing instance without resetting
  // its timer (enemy Wound, issue #126).
  void applyEffect(uint32_t playerId, EffectType type, uint8_t stacks,
                   float durationMs, uint32_t sourceId,
                   std::unordered_map<uint32_t, Player>& players,
                   bool refresh = true);

  // Apply effect to enemy
  void applyEffect(uint32_t enemyId, EffectType type, uint8_t stacks,
                   float durationMs, uint32_t sourceId,
                   std::unordered_map<uint32_t, Enemy>& enemies);

  // Cleanse debuff from player (remove specific debuff)
  void cleanseDebuff(uint32_t playerId, EffectType type);

  // Purge buffs from player (remove specific buff)
  void purgeBuff(uint32_t playerId, EffectType type);

  // Get active effects for an entity (for network synchronization)
  const ActiveEffects& getPlayerEffects(uint32_t playerId) const;
  const ActiveEffects& getEnemyEffects(uint32_t enemyId) const;

  // Calculate stat modifiers from active effects
  StatModifiers calculateModifiers(uint32_t playerId) const;
  StatModifiers calculateModifiers(uint32_t enemyId, bool isEnemy) const;

  struct ConsumeResult {
    float guardPrevented = 0.0f;  // damage a Guard stack soaked
    uint32_t guardSourceId = 0;   // who applied that Guard
    float exposeAdded = 0.0f;     // damage an Expose stack added
  };

  // Consume Expose/Guard stacks when damage is taken
  // Modifies incomingDamage based on active effects
  ConsumeResult consumeOnDamage(uint32_t targetId, bool isEnemy,
                                float& incomingDamage);

  // Remove an effect outright (no category check).
  void removeEffect(uint32_t entityId, bool isEnemy, EffectType type);
  // Direct access for abilities that manipulate stacks (double, corrupt...).
  ActiveEffects& mutableEffects(uint32_t entityId, bool isEnemy);
  // Forget an entity entirely (death, round reset).
  void clearEntity(uint32_t entityId, bool isEnemy);
  void clearAllEnemies() { enemyEffects.clear(); }

  // Called for every Wound/Mend tick so the server can show numbers and
  // credit the source.
  struct DotTick {
    uint32_t entityId;
    bool isEnemy;
    bool isHeal;
    float amount;
    float x, y;
    uint32_t sourceId;
  };
  void setDotCallback(std::function<void(const DotTick&)> callback) {
    dotCallback = std::move(callback);
  }
  // Wound and Poison ticks on a player: when set, the owner deals them as
  // damage (shields, guards, saves) and returns the health actually lost.
  // Unset, a tick takes health directly.
  using PlayerDotHandler = std::function<float(
      uint32_t playerId, float amount, uint32_t sourceId, EffectType type)>;
  // The ledger bucket (ability slot) a hero's new effect is credited to,
  // for the sim's metrics; set by AbilitySystem.
  using CreditSlotFn = std::function<int(uint32_t sourceId)>;
  void setCreditSlotFn(CreditSlotFn fn) { creditSlotFn = std::move(fn); }
  void setPlayerDotHandler(PlayerDotHandler handler) {
    playerDotHandler = std::move(handler);
  }

 private:
  bool playerHealingEnabled = true;
  // Active effects per entity
  std::unordered_map<uint32_t, ActiveEffects> playerEffects;
  std::unordered_map<uint32_t, ActiveEffects> enemyEffects;

  // Accumulated time for DoT/HoT ticking
  float accumulatedTime;

  // update() is re-entrant by design: a DoT tick goes through the owner's
  // damage path, which can kill the hero and ask a kit to react
  // (Gravon's blade form clears the hero's effects). While an entity is
  // being updated, clearEntity() empties its effects in place instead of
  // erasing the map node under the loop.
  bool updating = false;
  bool clearedDuringUpdate = false;

  // Internal helper methods
  void applyEffectInternal(ActiveEffects& activeEffects, EffectType type,
                           uint8_t stacks, float durationMs, uint32_t sourceId,
                           bool isPlayer, bool refresh = true);

  void updateEntityEffects(uint32_t entityId, bool isEnemy,
                           ActiveEffects& activeEffects, float& health,
                           float maxHealth, float deltaTime, float entityX,
                           float entityY, float mendRate = 1.0f,
                           float woundFloor = 0.0f);
  std::function<void(const DotTick&)> dotCallback;
  PlayerDotHandler playerDotHandler;
  CreditSlotFn creditSlotFn;
  // How much a Wound or Poison tick deals now (0 between ticks).
  float dueTick(EffectInstance& instance, float deltaTime);

  bool canApplyEffect(const ActiveEffects& activeEffects,
                      EffectType type) const;

  void handleOppositeEffect(ActiveEffects& activeEffects, EffectType newType);

  void applySecondaryEffects(ActiveEffects& activeEffects,
                             EffectType primaryType, uint32_t sourceId,
                             bool isPlayer);

  // DoT/HoT tick logic (for Wound and Mend)
  // Returns the amount applied this call (0 when no tick fired).
  float tickWoundMend(EffectInstance& instance, float deltaTime, float& health,
                      float maxHealth, float entityX, float entityY);
};
