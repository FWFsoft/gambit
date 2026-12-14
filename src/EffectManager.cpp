#include "EffectManager.h"

#include "ArenaData.h"

#include <algorithm>
#include <cassert>
#include <cmath>
#include <random>

#include "Enemy.h"
#include "EnemySystem.h"
#include "GlobalModifiers.h"
#include "HealthLedger.h"
#include "Logger.h"
#include "Player.h"
#include "config/PlayerConfig.h"

EffectManager::EffectManager() : accumulatedTime(0.0f) {
  Logger::debug("EffectManager created");
}

void EffectManager::update(float deltaTime,
                           std::unordered_map<uint32_t, Player>& players,
                           std::unordered_map<uint32_t, Enemy>& enemies,
                           EnemySystem* enemySystem) {
  accumulatedTime += deltaTime;

  std::vector<const Player*> overminds;
  for (const auto& [id, player] : players) {
    if (player.isAlive() && player.characterId == Arena::CharacterId::Miles) {
      overminds.push_back(&player);
    }
  }

  // Update player effects. Iterate a snapshot of the ids: a tick can reach
  // back into this manager (clear, apply) and change the maps.
  std::vector<uint32_t> playerIds;
  playerIds.reserve(playerEffects.size());
  for (const auto& entry : playerEffects) playerIds.push_back(entry.first);
  for (uint32_t playerId : playerIds) {
    auto fxIt = playerEffects.find(playerId);
    if (fxIt == playerEffects.end()) continue;
    ActiveEffects& effects = fxIt->second;
    auto playerIt = players.find(playerId);
    if (playerIt != players.end()) {
      Player& player = playerIt->second;
      if (player.isDead()) {
        // The dead do not bleed or mend, and death ends a Stasis.
        effects.stasisMs = 0.0f;
        continue;
      }
      float mendRate = 1.0f;
      if (effects.hasEffect(EffectType::Mend)) {
        for (const Player* miles : overminds) {
          const float dx = miles->x - player.x;
          const float dy = miles->y - player.y;
          if (dx * dx + dy * dy <= 285.0f * 285.0f) {
            mendRate = 1.45f;
            break;
          }
        }
      }
      // Stitches' Flesh Wound: Wound never takes him below 1 health
      // (playtest: he bled himself to death on his own fuel).
      const float woundFloor =
          player.characterId == Arena::CharacterId::Stitches
              ? Arena::Tuning::FLESH_WOUND_FLOOR_HP
              : 0.0f;
      updateEntityEffects(playerId, false, effects, player.health,
                          player.maxHealth, deltaTime, player.x, player.y,
                          mendRate, woundFloor);

      // Check if player died from DoT
      if (player.health <= 0.0f && !player.isDead()) {
        player.health = 0.0f;
        Logger::debug("💀 Player " + std::to_string(playerId) +
                     " died from DoT");
      }
    }
  }

  // Update enemy effects
  std::vector<uint32_t> enemyIds;
  enemyIds.reserve(enemyEffects.size());
  for (const auto& entry : enemyEffects) enemyIds.push_back(entry.first);
  for (uint32_t enemyId : enemyIds) {
    auto fxIt = enemyEffects.find(enemyId);
    if (fxIt == enemyEffects.end()) continue;
    ActiveEffects& effects = fxIt->second;
    auto enemyIt = enemies.find(enemyId);
    if (enemyIt != enemies.end()) {
      Enemy& enemy = enemyIt->second;
      if (enemy.state == EnemyState::Dead) continue;
      // A Warden's prisoner carries the Warden's debuffs but is never hurt
      // by them (issue #108): only freeing it takes it off the chain.
      if (enemy.isPrisoner()) {
        float keep = enemy.health;
        updateEntityEffects(enemyId, true, effects, enemy.health,
                            enemy.maxHealth, deltaTime, enemy.x, enemy.y);
        enemy.health = keep;
        continue;
      }
      updateEntityEffects(enemyId, true, effects, enemy.health,
                          enemy.maxHealth, deltaTime, enemy.x, enemy.y);

      // Check if enemy died from DoT
      if (enemy.health <= 0.0f && enemy.state != EnemyState::Dead) {
        enemy.health = 0.0f;
        enemy.state = EnemyState::Dead;
        enemy.vx = 0.0f;
        enemy.vy = 0.0f;
        enemy.deathTime = accumulatedTime;
        enemy.deadMs = 0.0f;

        // Find Wound effect to credit the killer
        uint32_t killerId = 0;
        EffectInstance* woundEffect = effects.findEffect(EffectType::Wound);
        if (!woundEffect) woundEffect = effects.findEffect(EffectType::Poison);
        if (woundEffect) {
          killerId = woundEffect->sourceId;
        }
        if (killerId == 0) {
          killerId = enemy.lastHitBy;
        }

        Logger::debug("💀 Enemy " + std::to_string(enemyId) +
                     " died from DoT (killed by player " +
                     std::to_string(killerId) + ")");

        // Record death for broadcasting
        if (enemySystem) {
          enemySystem->recordDeath(enemyId, killerId);
        }
      }
    }
  }
}

void EffectManager::applyEffect(uint32_t playerId, EffectType type,
                                uint8_t stacks, float durationMs,
                                uint32_t sourceId,
                                std::unordered_map<uint32_t, Player>& players,
                                bool refresh) {
  (void)players;  // Unused for now
  ActiveEffects& fx = playerEffects[playerId];
  const bool dot = type == EffectType::Wound || type == EffectType::Poison;
  const EffectInstance* had = dot ? fx.findEffect(type) : nullptr;
  const int before = had ? had->stacks : 0;
  applyEffectInternal(fx, type, stacks, durationMs, sourceId, true, refresh);
  if (dot && HealthLedger::stacksSink()) {
    const EffectInstance* now = fx.findEffect(type);
    HealthLedger::recordStacks({playerId, static_cast<int>(type), sourceId,
                                (now ? now->stacks : 0) - before, "applied"});
  }
}

void EffectManager::applyEffect(uint32_t enemyId, EffectType type,
                                uint8_t stacks, float durationMs,
                                uint32_t sourceId,
                                std::unordered_map<uint32_t, Enemy>& enemies) {
  (void)enemies;  // Unused for now
  applyEffectInternal(enemyEffects[enemyId], type, stacks, durationMs, sourceId,
                      false);
}

void EffectManager::cleanseDebuff(uint32_t playerId, EffectType type) {
  auto it = playerEffects.find(playerId);
  if (it != playerEffects.end()) {
    const EffectDefinition& def = EffectRegistry::get(type);
    if (def.category == EffectCategory::Debuff &&
        !it->second.hasEffect(EffectType::Doomed)) {
      it->second.removeEffect(type);
      Logger::debug("Cleansed debuff " + std::string(def.name) +
                    " from player " + std::to_string(playerId));
    }
  }
}

void EffectManager::purgeBuff(uint32_t playerId, EffectType type) {
  auto it = playerEffects.find(playerId);
  if (it != playerEffects.end()) {
    const EffectDefinition& def = EffectRegistry::get(type);
    if (def.category == EffectCategory::Buff &&
        !it->second.hasEffect(EffectType::Anchored)) {
      it->second.removeEffect(type);
      Logger::debug("Purged buff " + std::string(def.name) + " from player " +
                    std::to_string(playerId));
    }
  }
}

const ActiveEffects& EffectManager::getPlayerEffects(uint32_t playerId) const {
  static const ActiveEffects emptyEffects;
  auto it = playerEffects.find(playerId);
  return it != playerEffects.end() ? it->second : emptyEffects;
}

const ActiveEffects& EffectManager::getEnemyEffects(uint32_t enemyId) const {
  static const ActiveEffects emptyEffects;
  auto it = enemyEffects.find(enemyId);
  return it != enemyEffects.end() ? it->second : emptyEffects;
}

EffectManager::StatModifiers EffectManager::calculateModifiers(
    uint32_t playerId) const {
  return calculateModifiers(playerId, false);
}

EffectManager::StatModifiers EffectManager::calculateModifiers(
    uint32_t entityId, bool isEnemy) const {
  StatModifiers mods;

  const ActiveEffects& effects =
      isEnemy ? getEnemyEffects(entityId) : getPlayerEffects(entityId);

  // Movement speed modifiers
  mods.movementSpeedMultiplier = 1.0f;
  mods.movementSpeedMultiplier -=
      effects.getStacks(EffectType::Slow) *
      EffectRegistry::get(EffectType::Slow).baseIntensity;
  mods.movementSpeedMultiplier +=
      effects.getStacks(EffectType::Haste) *
      EffectRegistry::get(EffectType::Haste).baseIntensity;

  // Damage dealt modifiers
  mods.damageDealtMultiplier = 1.0f;
  mods.damageDealtMultiplier -=
      effects.getStacks(EffectType::Weakened) *
      EffectRegistry::get(EffectType::Weakened).baseIntensity;
  mods.damageDealtMultiplier +=
      effects.getStacks(EffectType::Empowered) *
      EffectRegistry::get(EffectType::Empowered).baseIntensity;

  // Damage taken modifiers (Vulnerable/Fortified, NOT Expose/Guard)
  mods.damageTakenMultiplier = 1.0f;
  mods.damageTakenMultiplier +=
      effects.getStacks(EffectType::Vulnerable) *
      EffectRegistry::get(EffectType::Vulnerable).baseIntensity;
  mods.damageTakenMultiplier -=
      effects.getStacks(EffectType::Fortified) *
      EffectRegistry::get(EffectType::Fortified).baseIntensity;

  // Clamp to reasonable values
  mods.movementSpeedMultiplier = std::max(0.0f, mods.movementSpeedMultiplier);
  mods.damageDealtMultiplier = std::max(0.0f, mods.damageDealtMultiplier);
  mods.damageTakenMultiplier = std::max(0.0f, mods.damageTakenMultiplier);

  // Movement flags
  mods.canMove = !effects.hasEffect(EffectType::Stunned) &&
                 !effects.hasEffect(EffectType::Snared) &&
                 !effects.hasEffect(EffectType::Grappled);

  // A grappled creature is helpless in its captor's arms.
  mods.canAct = !effects.hasEffect(EffectType::Stunned) &&
                !effects.hasEffect(EffectType::Grappled);

  mods.canUseAbilities = !effects.hasEffect(EffectType::Silenced);

  return mods;
}

EffectManager::ConsumeResult EffectManager::consumeOnDamage(
    uint32_t targetId, bool isEnemy, float& incomingDamage) {
  ConsumeResult result;
  ActiveEffects* effects =
      isEnemy ? &enemyEffects[targetId] : &playerEffects[targetId];

  // Guard reduces damage (consumed on use)
  if (EffectInstance* guard = effects->findEffect(EffectType::Guard)) {
    float reductionPerStack =
        EffectRegistry::get(EffectType::Guard).baseIntensity;
    float totalReduction =
        std::min(0.9f, reductionPerStack * guard->stacks);
    result.guardPrevented = incomingDamage * totalReduction;
    result.guardSourceId = guard->sourceId;
    incomingDamage *= (1.0f - totalReduction);

    // Consume one stack
    if (guard->stacks > 1) {
      guard->stacks--;
    } else {
      effects->removeEffect(EffectType::Guard);
    }

    Logger::debug("Guard consumed, damage reduced by " +
                  std::to_string(totalReduction * 100.0f) + "%");
  }

  // Expose increases damage (consumed on use)
  if (EffectInstance* expose = effects->findEffect(EffectType::Expose)) {
    float increasePerStack =
        EffectRegistry::get(EffectType::Expose).baseIntensity;
    float totalIncrease = increasePerStack * expose->stacks;
    result.exposeAdded = incomingDamage * totalIncrease;
    incomingDamage *= (1.0f + totalIncrease);

    // Consume one stack
    if (expose->stacks > 1) {
      expose->stacks--;
    } else {
      effects->removeEffect(EffectType::Expose);
    }

    Logger::debug("Expose consumed, damage increased by " +
                  std::to_string(totalIncrease * 100.0f) + "%");
  }

  // Apply Vulnerable/Fortified (NOT consumed - applied via calculateModifiers)
  auto mods = calculateModifiers(targetId, isEnemy);
  incomingDamage *= mods.damageTakenMultiplier;
  return result;
}

void EffectManager::removeEffect(uint32_t entityId, bool isEnemy,
                                 EffectType type) {
  auto& map = isEnemy ? enemyEffects : playerEffects;
  auto it = map.find(entityId);
  if (it != map.end()) it->second.removeEffect(type);
}

ActiveEffects& EffectManager::mutableEffects(uint32_t entityId, bool isEnemy) {
  return isEnemy ? enemyEffects[entityId] : playerEffects[entityId];
}

void EffectManager::clearEntity(uint32_t entityId, bool isEnemy) {
  if (updating) {
    auto& map = isEnemy ? enemyEffects : playerEffects;
    auto it = map.find(entityId);
    if (it != map.end()) {
      it->second.effects.clear();
      it->second.stasisMs = 0.0f;
      clearedDuringUpdate = true;
    }
    return;
  }
  if (isEnemy) {
    enemyEffects.erase(entityId);
  } else {
    playerEffects.erase(entityId);
  }
}

// Internal implementation

void EffectManager::applyEffectInternal(ActiveEffects& activeEffects,
                                        EffectType type, uint8_t stacks,
                                        float durationMs, uint32_t sourceId,
                                        bool isPlayer, bool refresh) {
  const EffectDefinition& def = EffectRegistry::get(type);

  // Check if effect can be applied (immunities)
  if (!canApplyEffect(activeEffects, type)) {
    Logger::debug("Cannot apply effect " + std::string(def.name) +
                  " (immune or blocked)");
    return;
  }

  // Handle opposite effects (cancel each other)
  handleOppositeEffect(activeEffects, type);

  // Find existing instance of this effect
  EffectInstance* existing = activeEffects.findEffect(type);

  // Apply global modifiers (placeholder for objectives system)
  float modifiedDuration =
      durationMs * GlobalModifiers::instance().getDurationMultiplier(type);

  if (existing) {
    // Effect already exists - apply stacking behavior
    switch (def.stackBehavior) {
      case StackBehavior::Stacks:
        // Add stacks (up to max), refresh all durations unless asked not to
        // (then the new stacks run out with the ones already there).
        existing->stacks = static_cast<uint8_t>(std::min(
            static_cast<int>(existing->stacks) + static_cast<int>(stacks),
            static_cast<int>(def.maxStacks)));
        if (refresh) existing->remainingDuration = modifiedDuration;
        Logger::debug("Stacked effect " + std::string(def.name) + " to " +
                      std::to_string(existing->stacks) + " stacks");
        break;

      case StackBehavior::Extends:
        // Add to duration
        existing->remainingDuration += modifiedDuration;
        Logger::debug("Extended effect " + std::string(def.name) +
                      " duration to " +
                      std::to_string(existing->remainingDuration) + "ms");
        break;

      case StackBehavior::Overrides:
        // Reset duration
        existing->remainingDuration = modifiedDuration;
        Logger::debug("Overrode effect " + std::string(def.name) + " duration");
        break;
    }
  } else {
    // New effect
    EffectInstance instance(type, stacks, modifiedDuration, sourceId);
    activeEffects.effects.push_back(instance);
    existing = &activeEffects.effects.back();
    Logger::debug("✨ Applied new effect " + std::string(def.name) + " with " +
                 std::to_string(stacks) + " stacks, duration " +
                 std::to_string(modifiedDuration) + "ms");
  }

  if (sourceId != 0) {
    existing->creditId = sourceId;
    existing->creditSlot =
        static_cast<int8_t>(creditSlotFn ? creditSlotFn(sourceId) : -1);
  }

  // Apply secondary effects
  applySecondaryEffects(activeEffects, type, sourceId, isPlayer);
}

void EffectManager::updateEntityEffects(uint32_t entityId, bool isEnemy,
                                        ActiveEffects& activeEffects,
                                        float& health, float maxHealth,
                                        float deltaTime, float entityX,
                                        float entityY, float mendRate,
                                        float woundFloor) {
  std::vector<EffectType> expiredEffects;
  bool stasis = activeEffects.stasisMs > 0.0f;
  if (stasis) {
    activeEffects.stasisMs = std::max(0.0f, activeEffects.stasisMs - deltaTime);
  }

  updating = true;
  clearedDuringUpdate = false;
  // Index loop: a tick may clear or add effects on this entity.
  for (size_t i = 0; i < activeEffects.effects.size(); ++i) {
    EffectInstance& effect = activeEffects.effects[i];
    // Skip consume-on-use effects (they don't tick duration)
    if (effect.isConsumeOnUse()) {
      continue;
    }

    const float elapsed =
        effect.type == EffectType::Mend ? deltaTime * mendRate : deltaTime;
    const bool frozen = stasis && effect.type != EffectType::Doomed &&
                        effect.type != EffectType::Anchored &&
                        EffectRegistry::getCategory(effect.type) ==
                            activeEffects.stasisCategory;
    if (!frozen) effect.remainingDuration -= elapsed;

    if (effect.isExpired()) {
      expiredEffects.push_back(effect.type);
      continue;
    }

    if (!playerHealingEnabled && !isEnemy && effect.type == EffectType::Mend) {
      continue;
    }

    // A hero's Wound or Poison goes through the owner's damage path.
    if (!isEnemy && playerDotHandler && woundFloor <= 0.0f &&
        (effect.type == EffectType::Wound ||
         effect.type == EffectType::Poison)) {
      const float due = dueTick(effect, elapsed);
      if (due <= 0.0f) continue;
      const uint32_t sourceId = effect.sourceId;
      const EffectType tickType = effect.type;
      const float applied = playerDotHandler(entityId, due, sourceId, tickType);
      // `effect` may be gone now (the handler can clear this entity).
      if (applied > 0.0f && dotCallback) {
        dotCallback({entityId, isEnemy, false, applied, entityX, entityY,
                     sourceId});
      }
      if (clearedDuringUpdate) break;
      continue;
    }

    // Apply Wound/Mend DoT/HoT
    if (effect.type == EffectType::Wound || effect.type == EffectType::Mend ||
        effect.type == EffectType::Poison) {
      const float before = health;
      float applied =
          tickWoundMend(effect, elapsed, health, maxHealth, entityX, entityY);
      // Wound alone cannot take this entity below woundFloor (Stitches'
      // Flesh Wound: his fuel never downs him; enemies still can).
      if (effect.type == EffectType::Wound && health < woundFloor) {
        health = std::min(before, woundFloor);
        applied = std::max(0.0f, before - health);
      }
      if (applied > 0.0f && !isEnemy && effect.type != EffectType::Mend) {
        HealthLedger::Entry loss;
        loss.playerId = entityId;
        loss.cause = HealthLedger::Cause::EffectDot;
        loss.amount = applied;
        loss.sourceId = effect.sourceId;
        loss.detail = static_cast<int>(effect.type);
        HealthLedger::record(loss);
      }
      if (applied > 0.0f && dotCallback) {
        dotCallback({entityId, isEnemy, effect.type == EffectType::Mend,
                     applied, entityX, entityY, effect.sourceId});
      }
    }
  }

  updating = false;
  if (clearedDuringUpdate) {
    clearedDuringUpdate = false;
    return;  // nothing left to expire
  }

  // Remove expired effects
  for (EffectType expiredType : expiredEffects) {
    activeEffects.removeEffect(expiredType);
    Logger::debug("⏱️  Effect " +
                 std::string(EffectRegistry::getName(expiredType)) +
                 " expired on entity " + std::to_string(entityId));
  }
}

bool EffectManager::canApplyEffect(const ActiveEffects& activeEffects,
                                   EffectType type) const {
  const EffectDefinition& def = EffectRegistry::get(type);

  // Blessed blocks all debuffs
  if (def.category == EffectCategory::Debuff &&
      activeEffects.hasEffect(EffectType::Blessed)) {
    return false;
  }

  // Cursed blocks all buffs
  if (def.category == EffectCategory::Buff &&
      activeEffects.hasEffect(EffectType::Cursed)) {
    return false;
  }

  // Specific immunities
  if (type == EffectType::Stunned &&
      activeEffects.hasEffect(EffectType::Berserk)) {
    return false;
  }

  if ((type == EffectType::Slow || type == EffectType::Snared) &&
      activeEffects.hasEffect(EffectType::Unbounded)) {
    return false;
  }

  if ((type == EffectType::Slow || type == EffectType::Grappled) &&
      activeEffects.hasEffect(EffectType::Freed)) {
    return false;
  }

  if (type == EffectType::Confused &&
      activeEffects.hasEffect(EffectType::Focused)) {
    return false;
  }

  if (type == EffectType::Silenced &&
      activeEffects.hasEffect(EffectType::Inspired)) {
    return false;
  }

  return true;
}

void EffectManager::handleOppositeEffect(ActiveEffects& activeEffects,
                                         EffectType newType) {
  EffectType opposite = EffectRegistry::getOpposite(newType);

  if (opposite != newType && activeEffects.hasEffect(opposite)) {
    EffectInstance* oppositeEffect = activeEffects.findEffect(opposite);

    if (oppositeEffect) {
      // Remove one stack of opposite effect
      if (oppositeEffect->stacks > 1) {
        oppositeEffect->stacks--;
        Logger::debug("Removed 1 stack of opposite effect " +
                      std::string(EffectRegistry::getName(opposite)));
      } else {
        activeEffects.removeEffect(opposite);
        Logger::debug("Removed opposite effect " +
                      std::string(EffectRegistry::getName(opposite)));
      }
    }
  }
}

void EffectManager::applySecondaryEffects(ActiveEffects& activeEffects,
                                          EffectType primaryType,
                                          uint32_t sourceId, bool isPlayer) {
  const EffectDefinition& def = EffectRegistry::get(primaryType);

  for (uint8_t i = 0; i < def.secondaryEffectCount; i++) {
    const SecondaryEffect& secondary = def.secondaryEffects[i];
    const EffectDefinition& secondaryDef = EffectRegistry::get(secondary.type);

    // Apply secondary effect recursively (respects immunities)
    applyEffectInternal(activeEffects, secondary.type, secondary.stacks,
                        secondaryDef.baseDuration, sourceId, isPlayer);

    Logger::debug("Applied secondary effect " + std::string(secondaryDef.name) +
                  " from " + std::string(def.name));
  }
}

float EffectManager::dueTick(EffectInstance& instance, float deltaTime) {
  constexpr float TICK_INTERVAL = 1000.0f;  // as tickWoundMend
  instance.lastTickTime += deltaTime;
  if (instance.lastTickTime < TICK_INTERVAL) return 0.0f;
  instance.lastTickTime -= TICK_INTERVAL;
  return EffectRegistry::get(instance.type).baseIntensity * instance.stacks;
}

float EffectManager::tickWoundMend(EffectInstance& instance, float deltaTime,
                                   float& health, float maxHealth,
                                   float entityX, float entityY) {
  (void)entityX;
  (void)entityY;
  float applied = 0.0f;
  constexpr float TICK_INTERVAL = 1000.0f;  // 1 second per tick

  instance.lastTickTime += deltaTime;

  if (instance.lastTickTime >= TICK_INTERVAL) {
    instance.lastTickTime -= TICK_INTERVAL;

    const EffectDefinition& def = EffectRegistry::get(instance.type);
    float valuePerStack = def.baseIntensity;
    float totalValue = valuePerStack * instance.stacks;

    if (instance.type == EffectType::Wound ||
        instance.type == EffectType::Poison) {
      applied = std::min(health, totalValue);
      health -= totalValue;
      health = std::max(0.0f, health);
      Logger::debug("💉 Wound ticked for " + std::to_string(totalValue) +
                   " damage");
    } else {  // Mend
      applied = std::min(maxHealth - health, totalValue);
      health += totalValue;
      health = std::min(maxHealth, health);
      Logger::debug("💚 Mend ticked for " + std::to_string(totalValue) +
                   " healing");
    }
  }
  return applied;
}
